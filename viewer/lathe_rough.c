/* lathe_rough.c - Mastercam 2017 Lathe Rough (opcode 60 = 0x3c): CLRoughTp::bnci_lrough 0x180126a80 and what it calls, for the target case of
 * formats/lathe_rough_geometry.md / lathe_rough_passes.md / lathe_rough_rest.md: OD or ID (prm +0 = 0 / 1), one way, equal steps + overlap, no tilt,
 * no semi finish / chip break / tool inspection / pinch turn, cutter compensation off (op +0x568 = 4) or in the computer (0, since 2026-11-27:
 * lathe_toolcomp.c), a part chain and an optional stock chain of lines and arcs, no entry / exit points, rough angle 0. Every rule names its function.
 * Also here: the stock from the op's stock polygon (op +0xb68 = 1: lathe_appbdry.c lab_rough_outer_bdry), the lower turret's tool plane, and Lathe Canned
 * Rough (opcode 202, lathe_canrough_gen at the end; formats/lathe_canned_rough.md).
 * Checked against stored NCI (tools/tests/lathe_stored_test.sh, formats/lathe_oracle.md). Compensation off has no stored op to compare with.
 *
 * Frames: the op's view (Top): contour x = lathe Z, y = lathe X (radius). Passes are cut in the "cut frame" (the contour rotated by -a, a = SetAbsRoughingAngle:
 * 0 or pi here): horizontal lines y = depth stepped downwards; the pass buffer and the NCI moves are in the world frame.
 * Refused (message): everything the notes list as NOT DECODED, a stock that is not unimodal in y: remove_stock_undercuts, formats/lathe_rough_rest.md 9). apply_maximum_plunge_angle runs on the part
 * (lathe_plunge.c, 2026-11-26). Not made (warning): the start / end-of-operation rapids (formats/lathe_nci_records.md 4). */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "lathe_finish.h"
#include "lathe_plunge.h"
#include "lathe_nci.h"
#include "lathe_toolcomp.h"
#include "lathe_appbdry.h"
#include "lathe_bdry.h"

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
    int any_sec, bridge; double endx, endy, brx, bry;                  /* +0x26b / +0x26a, the last section's end +0x280, the link point +0x290 (cut frame) */
    const LroIn *arm;                  /* Canned Rough: the next pass start is an armed rapid (can_rapid) */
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
static int find_cut_points(R *r, int s, double h, IL *l, Inter *c0, Inter *c1) {                       /* FindCutPoints 0x1801f2a90 */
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
    if (found && c1->t == 'C' && ltc_cc_in_computer(rd16(r->rec, 0x568))) {   /* one way (this +0x90 = 0): the end on the stock becomes the last hit of the
                                                                                stock moved by the tool radius (type 'S'), unless that lies on the other side
                                                                                of the start (0x1801f3045..0x1801f32a9); the start's twin is zigzag only */
        IL J = { 0 }; hline_inters(r, &r->S, h, 'S', &J);
        if (J.n > 0) { double q = J.a[J.n].x; if ((c0->x < c1->x && c0->x <= q) || (c0->x > c1->x && q <= c0->x) || c0->x == c1->x) *c1 = J.a[J.n]; }
        free(J.a);
        if (dist(c1->x, c1->y, c0->x, c0->y) < tol) found = 0;
    }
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
    if (k != n) { if (!find_inters(r, D, &L)) FAILH(D); cutF = find_cut_points(r, s, D, &L, &cs, &ce); }   /* 3.2 */
    else cutF = 1;                                                                           /* (RoughOnePass 0x1801f4720: only for the last record) */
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
static int can_rapid(const LroIn *in, W *w, P2 to, int *picked, char *err, size_t errn);
static int write_pass_body(R *r, char *err, size_t errn);
static int write_pass(R *r, char *err, size_t errn) {
    const double tol = r->tol; const uint8_t *R_ = r->rec;
    if (r->ncl <= 1) return 1;                                                               /* nothing is written */
    if (r->any_sec && r->bridge && dist(r->cl[1].x, r->cl[1].y, r->endx, r->endy) > tol) {    /* RoughOnePass: the lift at the start of a later section */
        double wx, wy; toworld(r, r->brx, r->bry, &wx, &wy);
        lnw_wr_lin(&r->w, 0, (P2){ wx - rdd(R_, 0x4e8), wy - rdd(R_, 0x4f0) }, 0, 0);
    }
    r->bridge = 0;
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
/* p2Equal 0x1800ee380 (as lathe_bdry.c) */
static int p2eq(double ax, double ay, double bx, double by, double t) {
    double dx = ax - bx;
    if (dx <= t && (-t < dx || -t == dx)) { double dy = ay - by; if (dy <= t && (-t < dy || -t == dy)) return dy * dy + dx * dx < t * t; }
    return 0;
}
/* RotatePt mccore (lathe_appbdry.c rot_about) */
static void rot_pt(double px, double py, double cx, double cy, double a, double *x, double *y) {
    double dx = px - cx, dy = py - cy, co = cos(a), si = sin(a);
    *x = dx * co + cx - dy * si; *y = dx * si + cy + dy * co;
}
/* CLRoughTp::ExtendBufferedPassStart 0x1801f1c50 (mclathe_all.c l.351801): skipped when the pass starts on the part (this +0x268), prm +0x30 (op
   +0x11f0) is set or prm +0x1b0 (op +0x1370) < tol. Record 0 (the start, an 'L' ctour_rec of its point) and record 1: the tangent
   TOOLPATHOPCLASS::CalcTanVector 0x1801d99a0 (param 1: at the start), the point CLChainAndCtour::calc_ext_pt 0x180016dc0 (entry, op +0x568 /
   +0x56a, at the start); the same as record 0 (p2Equal tol): calc_ext_pt_cutdir 0x180017040 (prm +0 dir, prm +0x28), the same again: unchanged.
   Record 1 a line: record 0 moves there; an arc: an 'L' record of that point is put in front (FUN_1801f3f80 InsertAt 0: gcode 1, feed op +0x310,
   flag 0 / code 0 - as BufferMoveLinear's records but for the flag) */
static int ext_pass_start(R *r) {
    const uint8_t *R_ = r->rec; const double tol = r->tol, len = rdd(R_, 0x1370);
    if (r->start_on_part || rdb(R_, 0x11f0) || (len <= tol && tol != len)) return 1;
    if (r->npb < 2) return 0;
    const PB *a = &r->pb[0], *b = &r->pb[1];
    double tx = 0, ty = 0;
    if (b->t == 'L') { tx = b->x - a->x; ty = b->y - a->y; }
    else if (b->t == 'A') { double ang = b->cw ? -1.570796326794896 : 1.570796326794896; rot_pt(a->x - b->cx, a->y - b->cy, 0, 0, ang, &tx, &ty); }
    double ox = a->x, oy = a->y;                                       /* calc_ext_pt: param_8 1 -> the element = record 1, from record 0 */
    if (tol <= len) {
        if (b->t == 'A') {
            int cc = rd16(R_, 0x568), side = rdb(R_, 0x56a);
            if (cc != 4 && !(side == 0 && b->cw) && !(side == 1 && !b->cw)) {
                double A[5];
                if (ltc_constr_ns_arc(&a->x, &b->x, &b->cx, b->cw, tol, tol, A)) {
                    double sw = (A[4] == 0.0 ? 0.0 : 0.0 <= A[4] ? 1.0 : -1.0) * (len / A[2]) + A[4];
                    if (3.141592653589793 <= fabs(sw) && fabs(sw) != 3.141592653589793) sw = (sw == 0.0 ? 0.0 : 0.0 <= sw ? 1.0 : -1.0) * 3.141592653589793;
                    rot_pt(b->x, b->y, b->cx, b->cy, -sw, &ox, &oy);
                }
            }
        } else {
            double l = sqrt(tx * tx + ty * ty);
            if (tol < l) { double k = len / l; k = -k; double ny = ty * k + a->y; ox = tx * k + a->x; oy = ny; }
        }
    }
    if (p2eq(a->x, a->y, ox, oy, tol)) {                               /* calc_ext_pt_cutdir */
        double dx = b->x - a->x, dy = b->y - a->y, th = rdd(R_, 0x11e8);
        if (rd16(R_, 0x11c0) < 2) {
            if (fabs(dx - 0.0) <= fabs(tol) && fabs(tol) != fabs(dx - 0.0) && b->t == 'A') {
                double A[5];
                if (ltc_constr_ns_arc(&a->x, &b->x, &b->cx, b->cw, tol, tol, A)) { double ang = 0.5 * A[4] + A[3]; dx = cos(ang) * A[2] + A[0] - b->cx; }
            }
            if (0.0 < dx) th = th + 3.141592653589793;
        } else {
            if (fabs(dy - 0.0) <= fabs(tol) && fabs(tol) != fabs(dy - 0.0) && b->t == 'A') {
                double A[5];
                if (ltc_constr_ns_arc(&a->x, &b->x, &b->cx, b->cw, tol, tol, A)) { double ang = 0.5 * A[4] + A[3]; dy = sin(ang) * A[2] + A[1] - b->cy; }
            }
            th = 0.0 < dy ? th + 4.71238898038469 : th + 1.570796326794896;
        }
        ox = cos(th) * len + a->x; oy = sin(th) * len + a->y;           /* RThetaToXY */
        if (p2eq(a->x, a->y, ox, oy, tol)) return 1;
    }
    if (b->t == 'L') { r->pb[0].x = ox; r->pb[0].y = oy; return 1; }
    if (b->t != 'A') return 0;                                         /* _MCAssert l.0x609 */
    PB n = { 'L', ox, oy, 0, 0, 0, rdd(R_, 0x310), 0 };
    pb_add(r, n); memmove(&r->pb[1], &r->pb[0], (size_t)(r->npb - 1) * sizeof *r->pb); r->pb[0] = n;
    return 1;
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
    if (!ext_pass_start(r)) { snprintf(err, errn, "Lathe Rough: the pass start extension (ExtendBufferedPassStart) failed"); return 0; }
    /* enter_contour 0x18003f7d0 */
    P2 p1 = { r->pb[0].x, r->pb[0].y }, p2 = p1; int have2 = 0; double t = 0;
    for (int i = 1; i < r->npb; i++) if (dist(r->pb[i].x, r->pb[i].y, p1.x, p1.y) > tol) { p2 = (P2){ r->pb[i].x, r->pb[i].y }; have2 = 1; t = r->pb[i].t == 'L' ? dist(p2.x, p2.y, p1.x, p1.y) : dist(p1.x, p1.y, r->pb[i].cx, r->pb[i].cy); break; }
    (void)have2;
    int lead = rdb(R_, 0x888);
    double vx = rdd(R_, 0x1218), vy = rdd(R_, 0x1220);
    int bvec = lead && (rdb(R_, 0x1218 + 0x38) || rdb(R_, 0x1218 + 0x39) || rdb(R_, 0x1218 + 0x48));
    int hasv = bvec && hypot(vx, vy) >= tol && t >= tol;
    int picked = 0;                                      /* fmt +0x293e = 1 (a picked point was written): feed moves on to the contour */
    if (r->arm) { P2 t1 = hasv ? (P2){ p1.x - vx, p1.y - vy } : p1; const LroIn *in = r->arm; r->arm = NULL; if (!can_rapid(in, &r->w, t1, &picked, err, errn)) return 0; }
    if (hasv) {
        double f = rdb(R_, 0x1218 + 0x58) == 0x53 ? r->ofeed : (rdb(R_, 0x1218 + 0x58) == 0x52 ? -fabs(rdd(R_, 0x1218 + 0x50)) : fabs(rdd(R_, 0x1218 + 0x50)));
        lnw_wr_lin(&r->w, picked, (P2){ p1.x - vx, p1.y - vy }, picked ? f : 0, 0);
        lnw_wr_lin(&r->w, rdb(R_, 0x1218 + 0x49) ? -1 : 1, p1, f, 0x100);   /* the lead line: this +0x18 = 0x100 (enter_contour, sVar4 > 0; as lathe_finish.c); code 0xffff (no corner) / 1; not changed by a picked point: wr_lin_move's own add_rapid_from_prev_pt has reset +0x293e */
    } else lnw_wr_lin(&r->w, picked, p1, picked ? r->ofeed : 0, 0);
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
        lnw_wr_lin(&r->w, g, (P2){ q2.x + ox, q2.y + oy }, f, 0x100);   /* exit_contour: *pCVar1 = 0x100 for the lead line */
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

/* ------------------------------------------------------------------------------------------------------------------------------ remaining stock */
/* prm +0x2e8 with op +0xb68 = 1 (this +0x120): CRoughTpGeometry::FindOverlapAreas 0x1801ecff0 and its callees (formats/lathe_rough_rest.md 12). The part
   (offset by the stock to leave) and the stock are split at their crossings; each piece between two shared vertices with material on the part's free side
   is an area of its own */
typedef struct { int p0, p1, s0, s1; double area, dy, dx; } OneArea;   /* part vertices first .. last, stock vertices first .. last */
typedef struct { OneArea *a; int n; } AreaL;
#define CT_CAP 2000                                                    /* InitVariables 0x1801ed8b0 */
static void area_add(AreaL *l, int p0, int p1, int s0, int s1) { l->a = realloc(l->a, (size_t)(l->n + 1) * sizeof(OneArea)); l->a[l->n++] = (OneArea){ p0, p1, s0, s1, 0, 0, 0 }; }
/* proj_pt_ln_3d's t / DistanceTo's distance to the infinite line */
static double line_t(const double L[4], double x, double y) { double dx = L[2] - L[0], dy = L[3] - L[1]; return ((x - L[0]) * dx + (y - L[1]) * dy) / (dx * dx + dy * dy); }
static double line_dist(const double L[4], double x, double y) { double t = line_t(L, x, y); return dist(L[0] + t * (L[2] - L[0]), L[1] + t * (L[3] - L[1]), x, y); }
typedef struct { double x, y, a, b; } LLPt;                            /* CIntersectionPoint: the point, TThis, TOther */
static void ll_save(LLPt *v, int *n, double x, double y, double a, double b, double dt) {   /* 0x1800295f0 / 0x180029640: not twice (operator== 0x180029400) */
    for (int i = 0; i < *n; i++) if (dist(x, y, v[i].x, v[i].y) < dt && fabs(a - v[i].a) < 1e-8 && fabs(b - v[i].b) < 1e-8) return;
    v[(*n)++] = (LLPt){ x, y, a, b };
}
/* CLChainAndCtour::LineLineIntersect 0x1800147c0 over C3dLine::LineIntersect (mcmachinedef 0x18002acc0) / SaveColinearIntPts 0x18002b980. g_sysTol 1e-8;
   g_distTol is taken as the system tolerance. Only the codes that the callers act on carry points: 0 (X, p0, p1), -2 / -3 (two points) */
static int line_line(const double A[4], const double B[4], double X[4], double p[4], double tol) {
    double la = dist(A[0], A[1], A[2], A[3]), lb = dist(B[0], B[1], B[2], B[3]);
    if (la < tol || lb < tol) return -5;
    if ((dist(A[0], A[1], B[0], B[1]) < tol && dist(A[2], A[3], B[2], B[3]) < tol) || (dist(A[0], A[1], B[2], B[3]) < tol && dist(A[2], A[3], B[0], B[1]) < tol)) return -4;
    const double *L = lb <= la ? A : B, *Q = lb <= la ? B : A;
    double d0 = line_dist(L, Q[0], Q[1]), d1 = line_dist(L, Q[2], Q[3]), ax = A[2] - A[0], ay = A[3] - A[1], bx = B[2] - B[0], by = B[3] - B[1];
    if (fabs(d0 - d1) < 1e-8) {
        if (fabs(d0) < tol) {                                          /* colinear */
            LLPt v[4]; int n = 0, it = 0, io = 0; double t, u;
            t = line_t(B, A[0], A[1]); ll_save(v, &n, B[0] + t * bx, B[1] + t * by, 0, t, tol);
            t = line_t(B, A[2], A[3]); ll_save(v, &n, B[0] + t * bx, B[1] + t * by, 1, t, tol);
            u = line_t(A, B[0], B[1]); ll_save(v, &n, A[0] + u * ax, A[1] + u * ay, u, 0, tol);
            u = line_t(A, B[2], B[3]); ll_save(v, &n, A[0] + u * ax, A[1] + u * ay, u, 1, tol);
            for (int i = 0; i < n; i++) {
                if (!(fabs(v[i].a - 1) < 1e-8 || fabs(v[i].a) < 1e-8) && 0 < v[i].a && v[i].a < 1) it++;
                if (!(fabs(v[i].b - 1) < 1e-8 || fabs(v[i].b) < 1e-8) && 0 < v[i].b && v[i].b < 1) io++;
            }
            int type = 4;
            if (n == 2) type = 1; else if (n == 3) { if (it != 1 || io != 0) type = io == 1 && it == 0 ? 5 : 3; }
            else if (n == 4) { if (it < 2) type = io < 2 ? (it || io ? 6 : 3) : 5; } else type = 8;
            if (type == 1) return -4;
            if (type == 3) return 4;
            if (type == 8) return 3;
            const LLPt *q1 = &v[0], *q2 = &v[1];
            if (type == 6) {                                           /* (index 1 when neither t is in range: an assert, then used) */
                q1 = v[0].b <= -1e-7 || 1.0000001 <= v[0].b ? &v[1] : &v[0];
                q2 = v[2].a <= -1e-7 || 1.0000001 <= v[2].a ? &v[3] : &v[2];
                double e1 = dist(A[0], A[1], q1->x, q1->y), e2 = dist(A[0], A[1], v[1].x, v[1].y);   /* (point 1 is measured, whichever q2 is) */
                if (e2 <= e1) { const LLPt *s = q1; q1 = q2; q2 = s; }
            } else if (dist(A[0], A[1], v[1].x, v[1].y) <= dist(A[0], A[1], v[0].x, v[0].y)) { q1 = &v[1]; q2 = &v[0]; }
            X[0] = q1->x; X[1] = q1->y; X[2] = q2->x; X[3] = q2->y; p[0] = q1->a; p[1] = q1->b; p[2] = q2->a; p[3] = q2->b;
            return type == 4 ? -1 : type == 5 ? -2 : -3;
        }
        if (fabs(ax * bx + ay * by) > 2e-7) return 2;                  /* (the dot product, as written) */
    }
    /* ll_ints_3d (mccore 0x1804b3af0, lp_ints 0x1804b3ed0) with z = 0 */
    double cz = by * ax - ay * bx, nb[2] = { -cz * by, cz * bx }, na[2] = { -cz * ay, cz * ax }, e1 = nb[1] * ay + nb[0] * ax, e2 = na[1] * by + na[0] * bx;
    if (fabs(e1) < tol * tol && (hypot(nb[0], nb[1]) == 0 || fabs(e1) / (la * hypot(nb[0], nb[1])) < tol)) return 3;
    if (fabs(e2) < tol * tol && (hypot(na[0], na[1]) == 0 || fabs(e2) / (lb * hypot(na[0], na[1])) < tol)) return 3;
    double t = (nb[0] * (B[0] - A[0]) + nb[1] * (B[1] - A[1])) / e1, u = (na[0] * (A[0] - B[0]) + na[1] * (A[1] - B[1])) / e2;
    double x1 = ax * t + A[0], y1 = ay * t + A[1], x2 = bx * u + B[0], y2 = by * u + B[1];
    if (!(dist(x1, y1, x2, y2) < tol)) return 3;
    X[0] = x1; X[1] = y1; p[0] = line_t(A, x1, y1); p[1] = line_t(B, x2, y2);
    return 0;
}
#define INR(t) (-1e-7 <= (t) && (t) <= 1.0000001)
static int ct_split(Ct *c, int k, double x, double y) {                /* insert_ctour_rec 0x1800186e0 + the callers' overwrite of its end point */
    if (c->n == CT_CAP - 1) return 0;
    ct_ins(c, k, c->r[k]); c->r[k].x = x; c->r[k].y = y; return 1;
}
static int rec_arc(const Rec *a, const Rec *b, double tol, double nc, double A[5]) {   /* constr_ns_arc of a record */
    double s[2] = { a->x, a->y }, e[2] = { b->x, b->y }, c[2] = { b->cx, b->cy }; return ltc_constr_ns_arc(s, e, c, b->cw, nc, tol, A);
}
/* the records of A cut at their crossings with B's record I: IntersectionLineCtour 0x1800136e0 / IntersectionArcCtour 0x1800124e0 */
static int inters_rec_ctour(LbClass *bc, const Rec *ba, const Rec *bb, Ct *c, double tol, double nc) {
    double LB[4] = { ba->x, ba->y, bb->x, bb->y }, AB[5]; int barc = bb->t == 'A';
    if (!barc && dist(LB[0], LB[1], LB[2], LB[3]) < tol) return 1;
    if (barc && !rec_arc(ba, bb, tol, nc, AB)) return 1;   /* (assert 0xd25, skipped) */
    for (int i = 2; i <= c->n; i++) {
        const Rec s = c->r[i - 1], e = c->r[i]; double S2[4] = { s.x, s.y, e.x, e.y }, AC[5], X[4] = { 0 }, p[4] = { 0 }; int np = 0, odd = 0;
        if (e.t == 'L') {
            if (dist(s.x, s.y, e.x, e.y) < tol) continue;
            if (!barc) { int k = line_line(LB, S2, X, p, tol); if (k == 0) np = 1; else if (k == -2 || k == -3) { np = 2; odd = 1; } }
            else { int k = lb_line_arc_ints(bc, S2, AB, X, p, tol); if (k == 1 || k == -1) np = 1; else if (k == 2) np = 2; }
        } else {
            if (!rec_arc(&s, &e, tol, nc, AC)) continue;                   /* (assert, the record skipped) */
            if (!barc) { int k = lb_line_arc_ints(bc, LB, AC, X, p, tol); if (k == 1 || k == -1) np = 1; else if (k == 2) np = 2; }
            else { int cnt = 0; char conc = 0; int k = lb_arc_arc_ints(bc, AB, AC, X, p, &cnt, &conc, tol); if (!conc) np = k == 5 ? 1 : k == 6 ? 2 : 0; }
        }
        if (!np) continue;
        int far1 = dist(X[0], X[1], s.x, s.y) > tol && dist(X[0], X[1], e.x, e.y) > tol, far2 = np == 2 && dist(X[2], X[3], s.x, s.y) > tol && dist(X[2], X[3], e.x, e.y) > tol;
        /* two lines: X1 goes with p0 and p2, X2 with p1 and p3 (disassembly 0x180013a7b .. 0x180013e6f), everywhere else p0, p1 / p2, p3 */
        int in1 = odd ? INR(p[0]) && INR(p[2]) : INR(p[0]) && INR(p[1]), in2 = np == 2 && (odd ? INR(p[1]) && INR(p[3]) : INR(p[2]) && INR(p[3]));
        if (np == 2 && in1 && in2 && far1 && far2) {
            int f = dist(X[0], X[1], s.x, s.y) <= dist(X[2], X[3], s.x, s.y) ? 0 : 2;
            if (!ct_split(c, i, X[f], X[f + 1]) || !ct_split(c, i + 1, X[2 - f], X[3 - f])) return 0;
            i++; continue;
        }
        int first = 0;
        if (in1 && far1) { if (!ct_split(c, i, X[0], X[1])) return 0; first = 1; }
        if (np == 2) {
            if (!odd && (dist(X[2], X[3], s.x, s.y) < tol || dist(X[2], X[3], e.x, e.y) < tol)) continue;
            if (in2 && far2) { if (!ct_split(c, i + first, X[2], X[3])) return 0; i += first; }
        }
    }
    return 1;
}
static int inters_ct_ct(LbClass *bc, Ct *c, Ct *b, double tol, double nc) {         /* IntersectionCtourCtour 0x180013450 */
    ct_delete_coincident(b, tol);
    for (int i = 2; i <= b->n; i++) { ct_delete_coincident(c, tol); if (c->n + 2 == CT_CAP || !inters_rec_ctour(bc, &b->r[i - 1], &b->r[i], c, tol, nc)) return 0; }
    return 1;
}
static void find_tan(const Rec *a, const Rec *b, int at_start, double v[2]) {   /* FindTangentVector 0x180011950 */
    if (b->t == 'L') { v[0] = b->x - a->x; v[1] = b->y - a->y; return; }
    double qx = (at_start ? a->x : b->x) - b->cx, qy = (at_start ? a->y : b->y) - b->cy;
    v[0] = b->cw ? qy : -qy; v[1] = b->cw ? -qx : qx;
}
static void first_tan(const Ct *c, const Ct *fb, int k0, int kn, double v[2]) {   /* the first direction from vertex K0 that is not (nearly) nothing; FB: the contour of the later ones */
    find_tan(&c->r[k0], &c->r[k0 + 1], 1, v);
    if (hypot(v[0], v[1]) < 0.001) for (int k = k0 + 1; k < kn; k++) { find_tan(&fb->r[k], &fb->r[k + 1], 1, v); if (hypot(v[0], v[1]) >= 0.005) break; }
}
static int air_forward(const Ct *P, const Ct *S, int ip, int js, int side) {    /* CheckCompDirectionForward 0x1801eb510 */
    double p[2], s[2]; first_tan(P, P, ip, P->n, p); first_tan(S, S, js, S->n, s);
    double c = p[0] * s[1] - p[1] * s[0];
    if (fabs(c) < 1e-6) {
        if (S->r[js + 1].t != 'A') return 0;
        find_tan(&S->r[js], &S->r[js + 1], 0, s); c = p[0] * s[1] - p[1] * s[0];
        if (fabs(c) < 1e-6) return 0;
    }
    return side == 0 ? c < 0 : c > 0;
}
static int air_reverse(const Ct *P, const Ct *S, int ip, int js, int side) {    /* CheckCompDirectionReverse 0x1801eb8f0 */
    Ct a, b; ct_copy(&a, P); a.n = ip; ct_copy(&b, S); b.n = js; a.r[1].t = b.r[1].t = 'L'; ct_reverse(&a); ct_reverse(&b);
    double p[2], s[2]; first_tan(&a, &a, 1, a.n, p); first_tan(&b, S, 1, b.n, s);   /* the later stock records are read from the contour itself, as written */
    ct_free(&a); ct_free(&b);
    double c = p[0] * s[1] - p[1] * s[0];
    return fabs(c) >= 1e-6 && (side == 1 ? c < 0 : c > 0);
}
static int find_next_area(const Ct *P, const Ct *S, AreaL *l, int *a, int *b, int ends, double tol) {   /* FindNextOverlapArea 0x1801ecb20; 1 = done */
    int i = *a, s0 = *b;
    for (;;) {
        if (i >= P->n || *b >= S->n) return 1;
        *a = i + 1; ++*b;
        const Rec *p = &P->r[*a], *s = &S->r[*b];
        if (dist(s->x, s->y, p->x, p->y) >= tol || p->t == 'A' || s->t == 'A') break;
        s0 = *b; i = *a;
    }
    for (int ip = *a; ip <= P->n; ip++) for (int js = *b; js <= S->n; js++) if (dist(S->r[js].x, S->r[js].y, P->r[ip].x, P->r[ip].y) < tol) {
        area_add(l, i, ip, s0, js); *a = ip; *b = js; return 0;
    }
    if (ends && i < P->n && s0 < S->n) { area_add(l, i, P->n, s0, S->n); *a = P->n; *b = S->n; }
    return 0;
}
static int ct_to_pts(const Ct *c, double tol, double nc, double (**v)[2], int *n) {   /* CtourToPts 0x1800112a0 */
    if (c->n < 2) return 1;
#define PT(X, Y) do { *v = realloc(*v, (size_t)(*n + 1) * sizeof **v); (*v)[*n][0] = (X); (*v)[(*n)++][1] = (Y); } while (0)
    PT(c->r[1].x, c->r[1].y);
    for (int i = 2; i <= c->n; i++) {
        const Rec *s = &c->r[i - 1], *e = &c->r[i];
        if (e->t == 'L') { PT(e->x, e->y); continue; }
        double A[5]; if (!rec_arc(s, e, tol, nc, A)) return 0;
        double d = sqrt(0.016 / A[2]), t = 0; int k = fabs(d) <= 1e-6 ? 1 : (int16_t)round(fabs(A[4] / d)); if (k < 1) k = 1;
        for (int q = 0; q < k; q++) { t += A[4] / k; PT(e->cx + A[2] * cos(A[3] + t), e->cy + A[2] * sin(A[3] + t)); }
    }
#undef PT
    return 1;
}
static void ct_range2(const Ct *c, const Ct *d, double v[4]) {         /* find_2_ctour_range: xmax xmin ymax ymin (D with fewer than 2 records: C alone) */
    ct_range(c, &v[0], &v[1], &v[2], &v[3]);
    if (d->n >= 2) { double a, b, e, f; ct_range(d, &a, &b, &e, &f); if (a > v[0]) v[0] = a; if (b < v[1]) v[1] = b; if (e > v[2]) v[2] = e; if (f < v[3]) v[3] = f; }
}
static void ct_piece(Ct *d, const Ct *s, int a, int b) { ct_init(d, b - a + 8); for (int i = a; i <= b; i++) ct_add(d, s->r[i]); d->r[1].t = 'L'; }   /* copy_ctour from record A, record 1 'L' */
/* P = the part, offset; S = the stock; RP / RS their raw contours. 1, or 0 = Mastercam's failure (ERR) */
static int find_overlap_areas(const R *r, Ct *P, Ct *S, const Ct *RP, const Ct *RS, int metric, AreaL *l, char *err, size_t errn) {
    const double tol = r->tol, nc = r->nc; int side = r->side;
    LbClass *bc = malloc(sizeof *bc); lb_init(bc, metric, tol, 0.0); int ik = inters_ct_ct(bc, P, S, tol, nc) && inters_ct_ct(bc, S, P, tol, nc); lb_free(bc); free(bc);
    if (!ik) { snprintf(err, errn, "Lathe Rough: the part and the stock could not be intersected (IntersectionCtourCtour)"); return 0; }
    ct_delete_coincident(P, tol); ct_delete_coincident(S, tol);
    int starts = dist(RS->r[1].x, RS->r[1].y, RP->r[1].x, RP->r[1].y) < tol, ends = dist(RS->r[RS->n].x, RS->r[RS->n].y, RP->r[RP->n].x, RP->r[RP->n].y) < tol;
    int a = 0, b = 0, done = 0;                                        /* FindFirstOverlapArea 0x1801ec770 (the last vertices are not looked at) */
    for (int ip = 1; ip < P->n && !a; ip++) for (int js = 1; js < S->n && !a; js++) if (dist(S->r[js].x, S->r[js].y, P->r[ip].x, P->r[ip].y) < tol) { a = ip; b = js; }
    if (!a) {
        done = 1;
        if (starts && ends) {
            Ct t; ct_copy(&t, P); ct_ins(&t, 1, P->r[1]); t.r[1].x = S->r[1].x; t.r[1].y = S->r[1].y;
            if (!air_forward(&t, S, 1, 1, side)) area_add(l, 1, P->n, 1, S->n);
            ct_free(&t);
        }
    } else if (a > 1 && b > 1 && starts) { if (!air_reverse(P, S, a, b, side)) area_add(l, 1, a, 1, b); }
    else done = find_next_area(P, S, l, &a, &b, ends, tol);
    for (int k = 0; !done; k++) { if (k > 9999) { snprintf(err, errn, "Lathe Rough: the remaining areas do not end (assert 0x4ee)"); return 0; } done = find_next_area(P, S, l, &a, &b, ends, tol); }
    /* RemoveAreasOfNoStock 0x1801eda90: FindAllSurfaceAreas 0x1801ec350 in the cut frame, the limits by IsMetric */
    double thr = metric ? 0.025 : 0.001; int m = 0;
    for (int i = 0; i < l->n; i++) {
        OneArea *q = &l->a[i]; Ct p, s; ct_piece(&p, P, q->p0, q->p1); ct_piece(&s, S, q->s0, q->s1); ct_rot(&p, r->ac, -r->as); ct_rot(&s, r->ac, -r->as);
        double (*v)[2] = NULL, w[4], sum = 0; int nv = 0, ok; ct_range2(&p, &s, w);
        ok = ct_to_pts(&p, tol, nc, &v, &nv); ct_reverse(&s); ok = ok && ct_to_pts(&s, tol, nc, &v, &nv); ct_free(&p); ct_free(&s);
        if (!ok) { free(v); snprintf(err, errn, "Lathe Rough: an arc of a remaining area could not be made (CtourToPts)"); return 0; }
        for (int k = 1; k + 1 < nv; k++) sum += ((v[k + 1][1] - v[0][1]) * (v[k][0] - v[0][0]) - (v[k][1] - v[0][1]) * (v[k + 1][0] - v[0][0])) / 2;   /* PolylineArea2D 0x180014e60 */
        free(v); q->area = fabs(sum); q->dx = w[0] - w[1]; q->dy = w[2] - w[3];
        if (getenv("LATHE_ROUGH_DEBUG")) fprintf(stderr, "area %d: part %d..%d stock %d..%d area %.6f dy %.6f dx %.6f air %d\n", i, q->p0, q->p1, q->s0, q->s1, q->area, q->dy, q->dx, air_forward(P, S, q->p0, q->s0, side));   /* ours */
        if (q->area < thr || q->dy < thr || q->dx < thr) continue;
        if (air_forward(P, S, q->p0, q->s0, side)) continue;           /* RemoveAreasOfAir 0x1801ed950 */
        l->a[m++] = *q;
    }
    l->n = m;
    return 1;
}

/* one pass of bnci_lrough's area loop (0x180126a80): CompBoundaries 0x1801fa550 on the part PC and the stock SC (copies are made), RoughArea 0x1802016b0.
   rawS / rawE: the raw part's ends, in the remaining-stock mode (REST) the area's. ERR filled on 0 */
static int rough_area(R *r, const LroIn *in, const Ct *Pc, const Ct *Sc, double rawSx, double rawSy, double rawEx, double rawEy, int rest, char *err, size_t errn) {
    const uint8_t *Rc = r->rec; const double tol = r->tol; const int comp = ltc_cc_in_computer(rd16(Rc, 0x568)); Depth *dep = NULL; int ok = 0;
#define AREF(...) do { snprintf(err, errn, __VA_ARGS__); goto done; } while (0)
    /* bnci_lrough: world min / max of part + stock, top in the cut frame */
    double wxa, wxi, wya, wyi; ct_range(Pc, &wxa, &wxi, &wya, &wyi);
    if (Sc->n >= 2) { double a, b, c, d; ct_range(Sc, &a, &b, &c, &d); if (a > wxa) wxa = a; if (b < wxi) wxi = b; if (c > wya) wya = c; if (d < wyi) wyi = d; }
    double toph;
    { Ct t; ct_copy(&t, Pc); ct_rot(&t, r->ac, -r->as); double a, b, c, d; ct_range(&t, &a, &b, &c, &d); toph = c; ct_free(&t);
      if (Sc->n >= 2) { ct_copy(&t, Sc); ct_rot(&t, r->ac, -r->as); ct_range(&t, &a, &b, &c, &d); if (c > toph) toph = c; ct_free(&t); } }
    /* CompBoundaries 0x1801fa550 (cc off: r = 0) */
    ct_free(&r->P); ct_free(&r->S); ct_free(&r->K); ct_copy(&r->P, Pc); ct_copy(&r->S, Sc); ct_init(&r->K, 8);
    if (r->S.n > 0) {
        if (dist(r->P.r[r->P.n].x, r->P.r[r->P.n].y, r->S.r[1].x, r->S.r[1].y) < tol || dist(r->P.r[1].x, r->P.r[1].y, r->S.r[r->S.n].x, r->S.r[r->S.n].y) < tol) ct_reverse(&r->S);
        { Ct t; ct_copy(&t, &r->S); ct_rot(&t, r->ac, -r->as); ct_break_q(&t); int ok = monotone_or_unimodal(&t, tol); ct_free(&t);
          if (!ok) AREF("Lathe Rough: the stock is not unimodal in y in the cut frame (remove_stock_undercuts could edit it: NOT PORTED)"); }
        ct_free(&r->K); ct_copy(&r->K, &r->S);
    }
    if (r->K.n > 0) { ct_rot(&r->K, r->ac, -r->as); adjust_stock_ct(&r->K, tol); ct_rot(&r->K, r->ac, r->as); }
    /* CompBoundaries 0x1801fa550 (formats/lathe_rough_geometry.md 3.2; cc in the computer: formats/lathe_toolcomp.md 16):
       1. r = ltool +8 (op +0x4c0) when cc_in_computer, else 0; 2. the first / last element types of P before the offset */
    double rcomp = comp ? r->nose : 0.0;
    int firstArc = r->P.n >= 2 && r->P.r[2].t == 'A', lastArc = r->P.r[r->P.n].t == 'A';
    /* 4. the stock copy K: AdjustStockCtour (above), lthcc1(K, ..., op +0x568, op +0x56a, 'R', prm +0 < 2 ? -1.0 : 1.0) (CompBoundaries l.357591) */
    if (r->K.n > 0 && ltc_lthcc1(&r->K, Rc + 0x68, 'R', r->dir < 2 ? -1.0 : 1.0, tol, in->nc_tol, err, errn) < 0) goto done;
    /* 6. lthcc0(op, 'R', P, 1, n, arcs, r, prm +0x38, prm +0x40, op +0x56a, 0, 1, m > 0, -a, (0, 0)); then for K the same with (0, 0, 0). The angle
       -a = -(this +0x108), a = SetAbsRoughingAngle's (0 or pi here). Since 2026-11-27 for cc off too: the earlier stand-in (offset_ct, the mccore
       engine ccomp_pock that LatheCutterComp0 tries only after OffsetCtourInfo fails in mode 'R') is no longer used */
    {
        double sX = rest ? 0.0 : rdd(Rc, 0x11f8), sZ = rest ? 0.0 : rdd(Rc, 0x1200), ang = r->ac < 0 ? -PI : -0.0;
        int k = ltc_lthcc0(&r->P, Rc + 0x68, 'R', rcomp, sX, sZ, r->side, 1, r->S.n > 0, ang, tol, r->nc, NULL, NULL, err, errn);
        if (k < 0) goto done;
        if (k == 0) AREF("Lathe Rough: the part offset failed (lthcc0 ok = 0: CompBoundaries fails, assert 0x286)");
        if (r->K.n > 0) {
            k = ltc_lthcc0(&r->K, Rc + 0x68, 'R', rcomp, sX, sZ, r->side, 0, 0, ang, tol, r->nc, NULL, NULL, err, errn);
            if (k < 0) goto done;
            if (k == 0) AREF("Lathe Rough: the stock offset failed (lthcc0 ok = 0)");
        }
    }
    /* 7. lthcc2_rough(P, n, op, tool, this[0x112] = 'D' / 'U', rawStart, rawEnd, first element an arc, last element an arc) */
    { double ls[2] = { rawSx, rawSy }, le[2] = { rawEx, rawEy }; ltc_lthcc2_rough(&r->P, Rc + 0x68, r->sidec, ls, le, firstArc, lastArc, tol); }
    /* 8. the trims to max(raw start / end y in the cut frame, top) + r */
    { ct_rot(&r->P, r->ac, -r->as); double sx, sy; tocut(r, rawSx, rawSy, &sx, &sy); double ex_, ey_; tocut(r, rawEx, rawEy, &ex_, &ey_);
      trim_start_down(&r->P, fmax(sy, toph) + rcomp, tol); trim_end_down(&r->P, fmax(ey_, toph) + rcomp, tol); ct_rot(&r->P, r->ac, r->as); (void)sx; (void)ex_; }
    /* 9. the raw stock S moved by r across the axis (xlate_lctour): dir 0 (0, +r) when the comp part lies above the axis (|ymin| < |ymax|; flat: ymax > 0),
       else (0, -r); dir 1 the opposite */
    if (r->S.n > 0 && rcomp != 0.0) {
        double xa, xi, ya, yi; ct_range(&r->P, &xa, &xi, &ya, &yi);
        int above = fabs(ya - yi) >= 1e-12 ? fabs(yi) < fabs(ya) : ya > 0;
        double vy = (r->dir == 0) == above ? rcomp : -rcomp;
        for (int i = 1; i <= r->S.n; i++) { r->S.r[i].y += vy; r->S.r[i].cy += vy; }
    }
    if (r->P.n < 2) AREF("Lathe Rough: the trimmed part has fewer than two records (CompBoundaries assert 0x2f2)");
    if (getenv("LATHE_ROUGH_DEBUG"))                                   /* ours (debug): the compensated, trimmed part */
        for (int i = 1; i <= r->P.n; i++) fprintf(stderr, "P %d %c %.9f %.9f c %.9f %.9f cw %d\n", i, r->P.r[i].t, r->P.r[i].x, r->P.r[i].y, r->P.r[i].cx, r->P.r[i].cy, r->P.r[i].cw);
    /* the implied boundary: HandleImpliedStockBoundaries 0x1801fb050, enable = 0 */
    { int startRun = rawSx <= rawEx; double ax = startRun ? wxi : wxa, ay = r->P.r[1].y, ax_c, ay_c, bx_c, by_c; tocut(r, ax, ay, &ax_c, &ay_c); tocut(r, r->P.r[r->P.n].x, r->P.r[r->P.n].y, &bx_c, &by_c);
      int startRun2 = ax_c <= bx_c; r->Ax = startRun2 ? ax_c - r->nose : ax_c + r->nose; r->Bx = bx_c; }
    ct_rot(&r->P, r->ac, -r->as); if (r->K.n > 0) { ct_rot(&r->S, r->ac, -r->as); ct_rot(&r->K, r->ac, -r->as); }
    ct_break_q(&r->P); if (r->K.n > 0) { ct_break_q(&r->S); ct_break_q(&r->K); trim_k_start(&r->K, r->P.r[1].x, r->P.r[1].y, tol); trim_k_end(&r->K, r->P.r[r->P.n].x, r->P.r[r->P.n].y, tol); }
    if (r->K.n < 2) { ct_free(&r->K); ct_init(&r->K, 8); }
    /* RoughArea 0x1802016b0 */
    free(r->sec); free(r->map); r->sec = NULL; r->map = NULL; r->nhl = 0;
    find_sections(r);
    { double xa, xi, ya, yi; ct_range(&r->P, &xa, &xi, &ya, &yi); r->top = ya;
      if (r->K.n > 0) { double a, b, c, d; ct_range(&r->S, &a, &b, &c, &d);
          if (!rest) { if (r->top + tol < c) r->top = c; } else { if (r->top < c) r->top = c; ct_range(&r->K, &a, &b, &c, &d); if (r->top < c) r->top = c; } } }
    for (int i = 2; i <= r->P.n; i++) if (r->P.r[i].t == 'L' && dist(r->P.r[i].x, r->P.r[i].y, r->P.r[i - 1].x, r->P.r[i - 1].y) > tol && fabs(r->P.r[i].y - r->P.r[i - 1].y) < tol) {
        r->hl = realloc(r->hl, (size_t)(r->nhl + 2) * sizeof(HL)); r->hl[++r->nhl] = (HL){ 0, i }; }
    r->fw = 1; r->sec[1].maxy = r->top;
    /* RoughOneSection 0x180201ff0 for section 1, then for every later one that does not rise. With the overlap on, the critical depths of
       GetSectionCriticalDepthsOneWay (and its remove_stock_undercuts) only give a section's top and bottom */
    for (int s = 1; s <= r->nsec; ) {
        Inter start = { r->P.r[1].x, r->P.r[1].y, 'P', 1, 1 };
        if (s > 1) { start = sec_end(r, s - 1); start.sec++; }
        r->start_on_part = s > 1;                                      /* this +0x268 */
        free(dep); dep = NULL;
        int nd = cut_depths(r, r->sec[s].maxy, r->sec[s].miny, &dep), q = s;
        while (!r->sec[q].rising && q < r->nsec) q++;                  /* RoughOneSection's last argument */
        for (int k = 1; k <= nd; k++) {
            if (!one_pass(r, k, nd, dep[k - 1].e, dep[k - 1].d, dep[k - 1].x, s, &start, err, errn)) goto done;
            if (!write_pass(r, err, errn)) goto done;
        }
        double wx = 0, wy = 0; if (r->w.have_prev) tocut(r, r->w.prev.x, r->w.prev.y, &wx, &wy);
        r->any_sec = 1; r->endx = wx; r->endy = wy;                    /* +0x26b, +0x280 = the last written point (+0x248) */
        while (++s <= r->nsec && r->sec[s].rising) ;
        if (s > r->nsec) break;
        /* the link to it: get_prev_pt 0x1801f8840 (the point with the tool's shift taken off), up to the end of section Q or the point, a quarter depth higher */
        if (r->w.have_prev) tocut(r, r->w.prev.x + rdd(Rc, 0x4e8), r->w.prev.y + rdd(Rc, 0x4f0), &wx, &wy);
        r->brx = wx; r->bry = fmax(r->sec[q].ey, wy) + 0.25 * r->doc; r->bridge = 1;
    }
    /* add_end_cut_position: bit 2 on the last written move */
    if (r->w.n > 0) r->w.m[r->w.n - 1].ctf |= 2;
    ok = 1;
done:
    free(dep);
    return ok;
#undef AREF
}

int lathe_rough_gen(const LroIn *in, LfinMove **out, int *nout, char *err, size_t errn, char *warn, size_t warnn) {
    *out = NULL; *nout = 0; if (warnn) warn[0] = 0;
    const uint8_t *Rc = in->rec; const double tol = in->tol;
    R r; memset(&r, 0, sizeof r); Ct Praw = { 0 }, Sraw = { 0 }, Pc = { 0 }, Sc = { 0 }; int rc = 0, lower = 0;
#define REF(...) do { snprintf(err, errn, __VA_ARGS__); goto fail; } while (0)
    if (!Rc || in->rn != 0x2938) REF("Lathe Rough: the operation record is not the 2017 layout (0x2938 bytes); other layouts are NOT DECODED");
    if (rd16(Rc, 4) != 0x3c) REF("Lathe Rough: not a Lathe Rough record (opcode %d)", rd16(Rc, 4));
    if (in->npart < 1) REF("Lathe Rough: the operation has no part chain");
    r.dir = rd16(Rc, 0x11c0); r.doc = rdd(Rc, 0x11c8); r.ov = rdd(Rc, 0x11d8); r.minc = rdd(Rc, 0x1390); r.pfeed = rdd(Rc, 0x1210); r.ofeed = rdd(Rc, 0x310);
    r.side = rdb(Rc, 0x56a); r.noplunge = rdb(Rc, 0x1378); r.rec = Rc; r.tol = tol; r.nc = in->nc_tol; r.nose = rdd(Rc, 0x4c0); g_brk_tol = tol; g_brk_nc = in->nc_tol;
    if (r.dir != 0 && r.dir != 1) REF("Lathe Rough: direction %d (face roughing, the cut frame rotated by +-pi/2) is NOT PORTED", r.dir);
    int cc = rd16(Rc, 0x568);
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
    const int rest = rdb(Rc, 0xb68) == 1 && rdb(Rc, 0x14a8) == 1;        /* this +0x120: remaining stock */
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
    if (rdb(Rc, 0xb68) && in->nstock < 2 && !in->bdry) REF("Lathe Rough: the stock from the op's stock polygon (op +0xb68): %s", in->bdry_err ? in->bdry_err : "the stock polygons are not loaded");
    if (rdb(Rc, 0x888)) {
        for (int b = 0; b < 2; b++) { uint32_t base = b ? 0x12b8 : 0x1218;
            if (rdb(Rc, base + 0x39) || rdb(Rc, base + 0x4a) || rdb(Rc, base + 0x59)) REF("Lathe Rough: the %s vector is an arc / tangent / perpendicular / automatic (CalcEEPoints, calc_arc_pts): NOT DECODED", b ? "lead-out" : "lead-in");
            int ft = rdb(Rc, base + 0x58); if (ft != 0x53 && ft != 0x52 && ft != 0x4d) REF("Lathe Rough: the %s feed type %d is not S / R / M", b ? "lead-out" : "lead-in", ft); }
    }
    {   /* the op's view / tool plane (as lathe_face.c) */
        static const double TP[9] = { 0, 1, 0, 0, 0, 1, 1, 0, 0 }, TL[9] = { 0, -1, 0, 0, 0, -1, 1, 0, 0 }, ID[9] = { 1, 0, 0, 0, 1, 0, 0, 0, 1 };
        int okv = rda16(Rc, 0x738 + 2) == 1, up = 1, lo = 1;
        for (int k = 0; k < 9; k++) { if (rda(Rc, 0x738 + 8 + 8 * k) != ID[k]) okv = 0; double b = rda(Rc, 0x5d8 + 8 + 8 * k); if (b != TP[k]) up = 0; if (b != TL[k]) lo = 0; }
        if (!up && !lo) okv = 0;                                       /* TL: the lower turret's plane (lathe X = -view y): the moves are turned at the end */
        lower = lo;
        /* origins as in lathe_finish.c: the view's stays in the contour (only its X, world y, would matter: RemoveWCSOriginFromY), the tool plane's
           enters the NCI only */
        if (rda(Rc, 0x738 + 0x58) != 0) okv = 0;
        if (!okv) REF("Lathe Rough: the op's view / tool plane are not the ones measured (the Top view with no X origin, a lathe tool plane with the rows (0,1,0) (0,0,1) (1,0,0) or the lower turret's (0,-1,0) (0,0,-1) (1,0,0)); others are NOT PORTED");
    }
    if (rdd(Rc, 0x4c0) < 0) REF("Lathe Rough: a negative nose radius");
    r.w.tol = tol; r.w.rec = Rc; r.w.dir = r.dir; r.w.ttype = rd16(Rc, 0x4b8);
    ct_from_ents(&Praw, in->part, in->npart); if (in->nstock >= 2) ct_from_ents(&Sraw, in->stock, in->nstock);
    /* CRoughTpGeometry::GetAllGeometry 0x1801ed430 (formats/lathe_rough_rest.md 13.2): op +0xb68 without a chained stock -> OuterBdryCtour (its part
       contour with the lead block's extensions only), then build_lctour's AdjustCtourRec with the boundary lines it left; the contour becomes the
       stock when op +0xb68 == 1; NULL: no stock */
    { LabLines ln = { -1.0, 0.0, -1.0, 0.0 };
      if (rdb(Rc, 0xb68) && in->nstock < 2) {
        Ct p0 = { 0 }, so = { 0 }; uint8_t *op2 = malloc(in->rn - 0x68); memcpy(op2, Rc + 0x68, in->rn - 0x68); char e1[300] = "";
        ct_copy(&p0, &Praw); lab_adjust_ctour_ee(&p0, Rc + 0x68, 0x1218, r.side, NULL, tol);
        LabIn bi = { in->bdry->bc, op2, in->bdry->spindle, in->bdry->top, in->bdry->orient, in->bdry->od_tool, { rda(Rc, 0x738 + 0x50), rda(Rc, 0x738 + 0x58) }, tol };
        int rb = lab_rough_outer_bdry(&bi, &p0, &so, &ln, e1, sizeof e1);
        ct_free(&p0); free(op2);
        if (rb < 0) { ct_free(&so); REF("Lathe Rough: %s", e1); }
        if (rb == 1 && rdb(Rc, 0xb68) == 1) { ct_free(&Sraw); Sraw = so; } else ct_free(&so);
        if (getenv("LATHE_ROUGH_DEBUG")) {                             /* ours (debug) */
            fprintf(stderr, "OuterBdryCtour %d: entry %.9g len %.9g exit %.9g len %.9g\n", rb, ln.entry_ang, ln.entry_len, ln.exit_ang, ln.exit_len);
            for (int i = 1; i <= Sraw.n; i++) fprintf(stderr, "S %d %c %.9f %.9f\n", i, Sraw.r[i].t, Sraw.r[i].x, Sraw.r[i].y);
        }
      }
      lab_adjust_ctour_ee(&Praw, Rc + 0x68, 0x1218, r.side, &ln, tol); }
    /* SetAbsRoughingAngle 0x1801edd40 */
    { double xa, xi, ya, yi; ct_range(&Praw, &xa, &xi, &ya, &yi);
      int above = fabs(ya - yi) >= 1e-12 ? fabs(yi) < fabs(ya) : ya > 0;
      int flip = r.dir == 0 ? !above : above;                                                  /* a = angle + pi: 'U' */
      /* CRoughTpGeometry::GetAllGeometry 0x1801ed430 (mclathe_all.c l.348306-348314): the angle's cos / sin through the CRT - with the
         angle 0 + pi (3.141592653589793) sin is 1.2246467991473532e-16, not 0 (the rough's last-ulp Z noise of the stored passes) */
      double a_ = flip ? 0.0 + 3.141592653589793 : 0.0;
      r.ac = cos(a_); r.as = sin(a_); r.sidec = flip ? 'U' : 'D'; }
    /* CompPart / CompStock / FindRemainingStock */
    {   /* CompPart 0x1801ebd30: the comp part is the raw part after apply_maximum_plunge_angle (prm +0x198 = op +0x1358, the front angle op +0x1480 and its
           off byte op +0x1488, direction prm +0); lthcc1 follows only for compensation in the computer (refused above) */
        McceEnt *E = NULL, *E0 = NULL; int n0 = ltc_to_ents(&Praw, &E0);
        int En = lathe_plunge_remove(E0, n0, Rc + 0x68, 0x1358, rdd(Rc, 0x1480), rdb(Rc, 0x1488), r.dir, tol, &E);
        free(E0);
        if (En < 1) { free(E); REF("Lathe Rough: nothing of the part chain is left after the plunge / undercut removal"); }
        /* then lthcc1(part, n, tool, op +0x568, op +0x56a, 'R', 0.0) (CompPart l.347359; lathe_toolcomp.c ltc_lthcc1) */
        ct_from_ents(&Pc, E, En); free(E);
        if (ltc_lthcc1(&Pc, Rc + 0x68, 'R', 0.0, tol, in->nc_tol, err, errn) < 0) goto fail;
    }
    if (Sraw.n >= 2) ct_copy(&Sc, &Sraw); else ct_init(&Sc, 8);
    if (rest && Sc.n >= 2 && lathe_opt_comp(&Sc, r.side, r.nose, tol, err, errn) < 0) goto fail;   /* CompStock 0x1801ebf60, in this mode always */
    if (Sc.n >= 2) { ct_rot(&Sc, r.ac, -r.as); ct_break_q(&Sc); ct_rot(&Sc, r.ac, r.as); }
    ct_delete_coincident(&Pc, tol); if (Sc.n >= 2) ct_delete_coincident(&Sc, tol);
    if (Pc.n < 2) REF("Lathe Rough: the part chain has fewer than two records");
    AreaL al = { 0 };
    if (rest) {
        /* CompPart in this mode: lthcc0 with r = 0 and the stock to leave, flags 0 (CompBoundaries then offsets by r alone); FindRemainingStock */
        if (Sc.n < 2) REF("Lathe Rough: remaining stock: there is no stock to look for");
        int k = ltc_lthcc0(&Pc, Rc + 0x68, 'R', 0.0, rdd(Rc, 0x11f8), rdd(Rc, 0x1200), r.side, 1, 0, r.ac < 0 ? -PI : -0.0, tol, r.nc, NULL, NULL, err, errn);
        if (k < 0) goto fail;
        if (k == 0) REF("Lathe Rough: the part offset failed (CompPart: lthcc0 ok = 0)");
        ct_delete_coincident(&Pc, tol);
        if (!find_overlap_areas(&r, &Pc, &Sc, &Praw, &Sraw, in->metric, &al, err, errn)) { free(al.a); goto fail; }
        if (!al.n) REF("Lathe Rough: no stock is left to remove (Mastercam's warning 25616: the operation gets no toolpath)");
        for (int i = 0; i < al.n; i++) {
            Ct p, q; ct_piece(&p, &Pc, al.a[i].p0, al.a[i].p1); ct_piece(&q, &Sc, al.a[i].s0, al.a[i].s1); if (q.n < 2) q.n = 0;
            if (i && !in->rapid) { snprintf(err, errn, "Lathe Rough: remaining stock in %d areas: the approach to the next one needs the machine group's components (CalcRapidPts)", al.n); k = 0; }
            else { if (i) r.arm = in; k = rough_area(&r, in, &p, &q, p.r[1].x, p.r[1].y, p.r[p.n].x, p.r[p.n].y, 1, err, errn); }
            ct_free(&p); ct_free(&q);
            if (!k) { free(al.a); goto fail; }
        }
        free(al.a);
    } else if (!rough_area(&r, in, &Pc, &Sc, Praw.r[1].x, Praw.r[1].y, Praw.r[Praw.n].x, Praw.r[Praw.n].y, 0, err, errn)) goto fail;
    /* formats/lathe_oracle.md (2026-11-27): the cut moves of 3 stored ops match; the start / end-of-operation rapids are not made */
    if (warnn) snprintf(warn, warnn, "Lathe Rough: the start / end-of-operation rapids are not made (add_rapid_from_prev_pt from the previous operation's end; WriteHomePosPts / SendLToolHome with components: NOT DECODED)");
    if (lower) for (int i = 0; i < r.w.n; i++) {                       /* XY_to_lathe 0x1800ee0e0, the view frame -> the NCI's (as lathe_groove.c) */
        LfinMove *m = &r.w.m[i]; m->y = -m->y; if (m->arc) { m->cy = -m->cy; m->cw = !m->cw; } }
    lnw_ctour_flags(r.w.m, 0, r.w.n);                                  /* CLRoughTp::bnci_lrough 0x180126a80: AddCtourFlagsLathe(before the roughing, after SendLToolHome) */
    *out = r.w.m; *nout = r.w.n; r.w.m = NULL; rc = 1;
fail:
    ct_free(&Praw); ct_free(&Sraw); ct_free(&Pc); ct_free(&Sc); ct_free(&r.P); ct_free(&r.S); ct_free(&r.K);
    free(r.sec); free(r.map); free(r.hl); free(r.cl); free(r.pb); free(r.w.m);
    return rc;
#undef REF
}

/* ------------------------------------------------------------------------------------------------------------------------------ Lathe Canned Rough */
/* CLCanRoughTp::bnci_lcanrgh 0x18011bb20 (opcode 202 = 0xca, G71 / G72): the stored toolpath is the rough passes the control's cycle makes (section 1,
   this app's moves) and the profile of the cycle (section 2, gcode 201, hidden: 1040 .. 1041). Functions: find_canned_profile 0x1801ceb80,
   find_canned_stock_corner 0x1801cf710, find_canned_retract_direction 0x1801cf5e0, write_canned_stock_corner 0x1801d1720, do_rough_passes 0x18011c900
   (make_rgh_op_prm 0x18011d410, SetAbsRoughingAngle 0x18011b7c0, stock_to_leave_shift 0x1800b1340, RoughArea 0x1802016b0 with this +0x518 = 1 /
   +0x519 = 1), do_semi_finish_pass 0x18011cfc0, write_canned_profile 0x1801d12a0 (formats/lathe_canned_rough.md) */
static void wdd(uint8_t *r, uint32_t o, double v) { memcpy(r + OPB + o, &v, 8); }
static void wd16(uint8_t *r, uint32_t o, int v) { int16_t x = (int16_t)v; memcpy(r + OPB + o, &x, 2); }
static int can_retract_dir(int tt, double *dz, double *dx) {            /* find_canned_retract_direction: +x = Z, +y = X */
    switch (tt) {
    case 1: case 5: *dz = 1; *dx = 1; return 1;
    case 2: case 6: *dz = -1; *dx = 1; return 1;
    case 3: case 7: *dz = -1; *dx = -1; return 1;
    case 4: case 8: *dz = 1; *dx = -1; return 1;
    }
    return 0;                                                          /* (an assert, then 1 / 1) */
}
/* FitLine 0x180011a40: the records between i0 and i1 lie within TOL of the line rec i0 - rec i1 */
static int fit_line(double tol, const Ct *c, int i0, int i1) {
    if (i1 - i0 < 2) return 1;
    const Rec *a = &c->r[i0], *b = &c->r[i1]; double dx = b->x - a->x, dy = b->y - a->y, l = sqrt(dx * dx + dy * dy), m = 0;
    if (l == 0.0) dx = dy = 0; else { dx /= l; dy /= l; }
    for (int i = i0 + 1; i < i1; i++) {
        const Rec *q = &c->r[i]; double ux = q->x - a->x, uy = q->y - a->y, d1 = sqrt(ux * ux + uy * uy), d2 = dist(q->x, q->y, b->x, b->y);
        if (d1 <= d2) d1 = d2;
        double e = d1 <= l ? 0.0 : (d1 - l) * 2.0, v = fabs(ux * dy - uy * dx);
        if (v <= e) v = e;
        if (m < v) m = v;
        if (tol < m) return 0;
    }
    return 1;
}
static void ct_delete_collinear(Ct *c, double tol) {                   /* delete_ctour_collinear_pts 0x180017470 */
    int a = 1, b = 2, k = 2;                                           /* iVar2, iVar5, iVar4 */
    for (;;) {
        if (k == c->n) {
            if (c->r[k].t == 'L' && fit_line(tol, c, a, k)) { while (k--, a < k) ct_del(c, k); return; }
            for (k -= 2; a < k; k--) ct_del(c, k);
            return;
        }
        if (c->n <= k) return;                                         /* (assert 0x897) */
        if (c->r[k].t == 'L') {
            if (fit_line(tol, c, a, k)) { k++; continue; }
            for (k -= 2; a < k; k--) ct_del(c, k);
            a++; b++; k = b; continue;
        }
        for (int i = k - 2; a < i; i--) ct_del(c, i);
        if (k - a < 3) { a++; b++; k = b; continue; }
        a += 2; b += 2; k = b;
    }
}
static void can_profile_ends(Ct *c, const uint8_t *R_, int dir, int comp, double dz, double dx, double tol) {   /* find_canned_profile l.(0x122a) */
    double r = comp ? rdd(R_, 0x4c0) : 0.0, nose = rdd(R_, 0x4c0), eX = rdd(R_, 0x1368), eZ = rdd(R_, 0x1370);
    Rec *q; int n;
    int first = dir < 2 ? (tol < eZ || tol < nose) : (tol < eX || tol < nose), last = dir < 2 ? (tol < eX || tol < nose) : (tol < eZ || tol < nose);
    if (first) {                                                       /* a line in front: along Z (dir 0 / 1) or X (2 / 3) by the retract direction */
        ct_ins(c, 1, c->r[1]); q = c->r; q[1].t = 'L';
        if (dir < 2) { q[1].x = (r + eZ) * dz + q[2].x; q[1].y = q[2].y; if (q[3].t == 'L' && fabs(q[2].y - q[1].y) < tol && fabs(q[2].y - q[3].y) < tol) ct_del(c, 2); }
        else { q[1].x = q[2].x; q[1].y = (r + eX) * dx + q[2].y; if (q[3].t == 'L' && fabs(q[1].x - q[2].x) < tol && fabs(q[2].x - q[3].x) < tol) ct_del(c, 2); }
    }
    if (last) {
        ct_ins(c, c->n, c->r[c->n]); n = c->n; q = c->r; q[n].t = 'L'; q[n].cx = q[n].cy = 0; q[n].cw = 0;
        if (dir < 2) { q[n].x = q[n - 1].x; q[n].y = (r + eX) * dx + q[n - 1].y; if (q[n - 2].t == 'L' && fabs(q[n].x - q[n - 1].x) < tol && fabs(q[n - 1].x - q[n - 2].x) < tol) ct_del(c, n - 1); }
        else { q[n].x = (r + eZ) * dz + q[n - 1].x; q[n].y = q[n - 1].y; if (q[n - 2].t == 'L' && fabs(q[n].y - q[n - 1].y) < tol && fabs(q[n - 1].y - q[n - 2].y) < tol) ct_del(c, n - 1); }
    }
}
static int can_stock_corner(const Ct *c, int tt, P2 *o) {              /* find_canned_stock_corner */
    if (c->n < 2) return 0;
    double xa, xi, ya, yi; ct_range(c, &xa, &xi, &ya, &yi);
    double dx = c->r[c->n].x - c->r[1].x, dy = c->r[c->n].y - c->r[1].y, a = 0;
    if (dy * dy + dx * dx >= 1e-12) { a = atan2(dy, dx); if (a < 0) a += 2 * PI; }
    if ((0.0 <= a && a <= 1.570796326794896) || (3.141592653589793 <= a && a <= 4.71238898038469)) *o = tt == 1 || tt == 2 || tt == 6 || tt == 7 ? (P2){ xi, ya } : (P2){ xa, yi };
    else *o = tt >= 0 && tt < 9 && ((0x126 >> tt) & 1) ? (P2){ xa, ya } : (P2){ xi, yi };
    return 1;
}
/* write_canned_stock_corner: a G0 (flag 0x2000) to the corner, written even when the tool is there already */
static void can_corner(W *w, P2 c) {
    if (w->have_prev && hypot(w->prev.x - c.x, w->prev.y - c.y) < w->tol) w->have_prev = 0;
    lnw_wr_lin(w, 0, c, 0, 0); w->m[w->n - 1].ctf = 0x2000;
}
/* an armed rapid (CLNciFmt +0x2940 = 1: set by RoughArea and again by do_semi_finish_pass before their first move, taken back by the first
   add_rapid_from_prev_pt 0x1800bdc90): prev_nc_pt is the stock corner, not the home point -> add_rapid_pts 0x1800be1a0 to the move's target
   (CalcRapidPts on the stock as cut so far), the corners with flag 0x200 */
static int can_rapid(const LroIn *in, W *w, P2 to, int *picked, char *err, size_t errn) {
    *picked = 0;
    if (!w->have_prev) return 1;                                       /* add_rapid_pts: prev_nc_pt 1e38 -> returns */
    if (!in->rapid) { snprintf(err, errn, "Lathe Canned Rough: the machine group's components are not available (CalcRapidPts)"); return 0; }
    double o[3][2]; char e[300] = "";
    int n = in->rapid(in->tctx, w->prev.x, w->prev.y, &to.x, &to.y, o, picked, e, sizeof e);
    if (n == -3) { snprintf(err, errn, "Lathe Canned Rough: %s", e); return 0; }
    if (n == -4) { snprintf(err, errn, "Lathe Canned Rough: %s", e); return 0; }   /* Quit Toolpath */
    for (int i = 0; i < n; i++) lnw_wr_lin(w, 0, (P2){ o[i][0], o[i][1] }, 0, 0x200);
    return 1;
}
int lathe_canrough_gen(const LroIn *in, LfinMove **out, int *nout, LfinMove **prof, int *nprof, char *err, size_t errn) {
    *out = *prof = NULL; *nout = *nprof = 0;
    const uint8_t *Rc = in->rec; const double tol = in->tol; uint8_t *R2 = NULL;
    R r; memset(&r, 0, sizeof r); Ct P = { 0 }; W wp; memset(&wp, 0, sizeof wp); Depth *dep = NULL; int rc = 0;
#define REF(...) do { snprintf(err, errn, __VA_ARGS__); goto fail; } while (0)
    if (!Rc || in->rn != 0x2938) REF("Lathe Canned Rough: the operation record is not the 2017 layout (0x2938 bytes)");
    if (rd16(Rc, 4) != 0xca) REF("Lathe Canned Rough: not a Canned Rough record (opcode %d)", rd16(Rc, 4));
    if (in->npart < 1) REF("Lathe Canned Rough: the operation has no chain");
    int cc = rd16(Rc, 0x568), comp = ltc_cc_in_computer(cc), dir = rd16(Rc, 0x11c2), side = rdb(Rc, 0x56a), tt = rd16(Rc, 0x4b8); double dz, dx;
    if (cc != 4 && cc != 0) REF("Lathe Canned Rough: compensation type %d (1 in control: G41 / G42 words, write_canned_corner_approach; 2 / 3 wear) is NOT PORTED; ported: computer (0), off (4)", cc);
    if (dir < 0 || dir > 3) REF("Lathe Canned Rough: direction %d", dir);
    if (!can_retract_dir(tt, &dz, &dx)) REF("Lathe Canned Rough: tool type %d has no retract direction (find_canned_retract_direction asserts)", tt);
    if (rdb(Rc, 0xb68)) REF("Lathe Canned Rough: stock from the op's stock polygon (op +0xb68: OuterBdryCtour for opcode 202) is NOT PORTED");
    if (rdd(Rc, 0x1330) > tol) REF("Lathe Canned Rough: entry extension op +0x1330 (enter_contour's calc_ext_pt for the profile) is NOT PORTED");
    if (rdb(Rc, 0x888) && (rdb(Rc, 0x1241) || rdb(Rc, 0x12e1))) REF("Lathe Canned Rough: an automatic lead vector (op +0x1241 / +0x12e1: CalcEEPoints) is NOT DECODED");
    if (rdb(Rc, 0x32e)) REF("Lathe Canned Rough: surface-speed feed (op +0x32e: feedrate_from_surface_finish) is NOT DECODED");
    {   /* the planes, as lathe_rough_gen */
        static const double TP[9] = { 0, 1, 0, 0, 0, 1, 1, 0, 0 }, ID[9] = { 1, 0, 0, 0, 1, 0, 0, 0, 1 }; int okv = rda16(Rc, 0x738 + 2) == 1;
        for (int k = 0; k < 9; k++) { if (rda(Rc, 0x738 + 8 + 8 * k) != ID[k]) okv = 0; if (rda(Rc, 0x5d8 + 8 + 8 * k) != TP[k]) okv = 0; }
        if (rda(Rc, 0x738 + 0x58) != 0) okv = 0;
        if (!okv) REF("Lathe Canned Rough: the op's view / tool plane are not the ones measured (Top view with no X origin, the lathe tool plane); others are NOT PORTED");
    }
    g_brk_tol = tol; g_brk_nc = in->nc_tol;
    /* ---- find_canned_profile: build_lctour's AdjustCtourRec with the lead block op +0x11e8, the two end lines, the plunge removal (op +0x1338, angle
       +0x1358, off +0x1360, direction), lthcc1 'R', lthcc0 'R' by the nose radius (cc in the computer), - the tool point, the clean-up */
    ct_from_ents(&P, in->part, in->npart);
    lab_adjust_ctour_ee(&P, Rc + OPB, 0x11e8, side, NULL, tol);
    if (P.n < 2) REF("Lathe Canned Rough: nothing is left of the chain after the lead in / out shortening");
    can_profile_ends(&P, Rc, dir, comp, dz, dx, tol);
    {   McceEnt *E = NULL, *E0 = NULL; int n0 = ltc_to_ents(&P, &E0);
        int En = lathe_plunge_remove(E0, n0, Rc + OPB, 0x1338, rdd(Rc, 0x1358), rdb(Rc, 0x1360), dir, tol, &E); free(E0);
        if (En < 1) { free(E); REF("Lathe Canned Rough: nothing of the chain is left after the plunge / undercut removal"); }
        ct_free(&P); ct_from_ents(&P, E, En); free(E); }
    if (ltc_lthcc1(&P, Rc + OPB, 'R', 0.0, tol, in->nc_tol, err, errn) < 0) goto fail;
    {   int k = ltc_lthcc0(&P, Rc + OPB, 'R', comp ? rdd(Rc, 0x4c0) : 0.0, 0.0, 0.0, side, 0, 0, 0.0, tol, in->nc_tol, NULL, NULL, err, errn);
        if (k < 0) goto fail;
        if (k == 0) REF("Lathe Canned Rough: the profile offset failed (lthcc0 ok = 0)"); }
    if (comp) for (int i = 1; i <= P.n; i++) { P.r[i].x -= rdd(Rc, 0x4e8); P.r[i].cx -= rdd(Rc, 0x4e8); P.r[i].y -= rdd(Rc, 0x4f0); P.r[i].cy -= rdd(Rc, 0x4f0); }
    ct_delete_coincident(&P, tol);
    for (int i = 2; i <= P.n; i++) if (P.r[i].t == 'A') {               /* short_arcs_to_lines(min_arc_length) 0x180019170 */
        const Rec *a = &P.r[i - 1]; Rec *b = &P.r[i];
        if (fabs(arc_sweep(a->x, a->y, b->x, b->y, b->cx, b->cy, b->cw) * dist(a->x, a->y, b->cx, b->cy)) < in->min_arc) b->t = 'L'; }
    ct_delete_collinear(&P, 0.0001);
    if (P.n < 2) REF("Lathe Canned Rough: the profile is empty");
    P2 corner; if (!can_stock_corner(&P, tt, &corner)) REF("Lathe Canned Rough: no stock corner");
    /* ---- make_rgh_op_prm: the op as a Rough (opcode 0x3c) */
    R2 = malloc(in->rn); memcpy(R2, Rc, in->rn);
    if (rdd(Rc, 0x1328) > tol && rdb(Rc, 0x888) == 0) {                /* bnci_lcanrgh: no lead in / out but a retract amount: the blocks' defaults */
        R2[OPB + 0x888] = 1; wd16(R2, 0x12d0, 0x100);
        static const uint16_t zb[] = { 0x1230, 0x1241, 0x12c0, 0x12d2, 0x12e1 }; for (int i = 0; i < 5; i++) R2[OPB + zb[i]] = 0;
    }
    wd16(R2, 4, 0x3c); wd16(R2, 0x11c0, dir); wdd(R2, 0x11c8, rdd(Rc, 0x11c8)); wdd(R2, 0x11d8, 0);
    double sX = rdd(Rc, 0x11d0), sZ = rdd(Rc, 0x11d8); wdd(R2, 0x11f8, sX); wdd(R2, 0x1200, sZ); wdd(R2, 0x1210, rdd(Rc, 0x310));
    { uint8_t lead[0x140]; memcpy(lead, R2 + OPB + 0x11e8, sizeof lead); memcpy(R2 + OPB + 0x1218, lead, sizeof lead); }
    wdd(R2, 0x1370, 0); wdd(R2, 0x1390, 0); R2[OPB + 0x11d0] = 0; wd16(R2, 0x1378, 1); wd16(R2, 0x11e0, 0); wdd(R2, 0x11e8, 0); R2[OPB + 0x11f0] = 0;
    wd16(R2, 0x1250, 0); wd16(R2, 0x12f0, 1); wdd(R2, 0x1218, 0); wdd(R2, 0x1220, 0); R2[OPB + 0x1302] = 0;
    wdd(R2, 0x12b8, dz * rdd(Rc, 0x1328)); wdd(R2, 0x12c0, dx * rdd(Rc, 0x1328));
    /* ---- do_rough_passes */
    r.rec = R2; r.tol = tol; r.nc = in->nc_tol; r.nose = rdd(Rc, 0x4c0); r.dir = dir; r.side = side; r.doc = rdd(Rc, 0x11c8); r.ofeed = rdd(Rc, 0x310); r.pfeed = r.ofeed; r.noplunge = 1;
    r.w.cut = in->cut; r.w.cctx = in->tctx; r.arm = in; r.w.tol = tol; r.w.rec = R2; r.w.dir = dir; r.w.ttype = tt;
    ct_copy(&r.P, &P); ct_init(&r.S, 8); ct_init(&r.K, 8);
    if (dir >= 2) { r.ac = 0; r.as = dir == 2 ? -1 : 1; r.sidec = dir == 2 ? 'L' : 'R'; }   /* SetAbsRoughingAngle: the angle -+pi/2 */
    else { double xa, xi, ya, yi; ct_range(&r.P, &xa, &xi, &ya, &yi); int above = fabs(ya - yi) >= 1e-12 ? fabs(yi) < fabs(ya) : ya >= 0;
           int flip = dir == 0 ? !above : above; r.ac = flip ? -1 : 1; r.sidec = flip ? 'U' : 'D'; }
    {   /* stock_to_leave_shift(op' +0x11f8 = X, +0x1200 = Z, side): only without an undercut (checked below) */
        double vx = (r.P.r[r.P.n].y <= r.P.r[1].y ? -1.0 : 1.0) * sZ, vy = (r.P.r[r.P.n].x <= r.P.r[1].x ? -1.0 : 1.0) * sX;
        if (side == 1) vy = -vy; else vx = -vx;
        if (comp) { vx += rdd(Rc, 0x4e8); vy += rdd(Rc, 0x4f0); }      /* xlate_lctour by the tool point */
        for (int i = 1; i <= r.P.n; i++) { r.P.r[i].x += vx; r.P.r[i].cx += vx; r.P.r[i].y += vy; r.P.r[i].cy += vy; } }
    ct_rot(&r.P, r.ac, -r.as);
    r.Ax = r.P.r[1].x; r.Bx = r.P.r[r.P.n].x;                          /* SetImpliedBoundary 0x18011b9d0: HandleImpliedStockBoundaries enable = 1 */
    ct_break_q(&r.P);
    find_sections(&r);
    if (r.nsec != 1) REF("Lathe Canned Rough: the profile has %d sections in the cut direction (ctour_has_undercut: pattern type II, this +0x528 = 1; the section bridge) - NOT PORTED", r.nsec);
    { double xa, xi, ya, yi; ct_range(&r.P, &xa, &xi, &ya, &yi); r.top = ya; }
    for (int i = 2; i <= r.P.n; i++) if (r.P.r[i].t == 'L' && dist(r.P.r[i].x, r.P.r[i].y, r.P.r[i - 1].x, r.P.r[i - 1].y) > tol && fabs(r.P.r[i].y - r.P.r[i - 1].y) < tol) {
        r.hl = realloc(r.hl, (size_t)(r.nhl + 2) * sizeof(HL)); r.hl[++r.nhl] = (HL){ 0, i }; }
    can_corner(&r.w, corner);
    r.fw = 1; r.sec[1].maxy = r.top;
    if (r.doc < tol) REF("Lathe Canned Rough: no depth of cut");
    /* FindSectionCutDepths (this +0x518) -> set_steps_between_depths without equal steps / overlap (prm +0x10 = +0x20 = 0): full steps, the rest in the
       last one; RoughOneSection (this +0x519) leaves out the last depth: do_semi_finish_pass cuts it along the profile */
    {   double top = r.sec[1].maxy, span = top - r.sec[1].miny, rem; int nn = (int)(span / r.doc), nd = 0; dep = malloc(sizeof *dep * (size_t)(nn + 3));
        double step = r.doc; rem = span - nn * r.doc;
        int total = nn;
        if (r.doc < span) {
            if (rem >= tol) { if (rem <= 2 * tol) { total = nn + 1; step = span / total; } else total = nn + 1; }
            double prev = top; for (int k = 0; k < total; k++) { double cut = k == nn && step == r.doc ? r.sec[1].miny : prev - step; dep[nd++] = (Depth){ prev, cut, cut }; prev = cut; }
        } else dep[nd++] = (Depth){ top, r.sec[1].miny, r.sec[1].miny };
        Inter start = { r.P.r[1].x, r.P.r[1].y, 'P', 1, 1 };
        for (int k = 1; k < nd; k++) {
            if (!one_pass(&r, k, nd, dep[k - 1].e, dep[k - 1].d, dep[k - 1].x, 1, &start, err, errn)) goto fail;
            if (!write_pass(&r, err, errn)) goto fail;
        }
    }
    if (r.w.n > 0 && !r.w.m[r.w.n - 1].rapid) r.w.m[r.w.n - 1].ctf |= 2;   /* add_end_cut_position */
    ct_rot(&r.P, r.ac, r.as);
    {   /* do_semi_finish_pass: the shifted profile from the tool point, with the rough op's entry / exit vectors */
        double tx = comp ? rdd(Rc, 0x4e8) : 0, ty = comp ? rdd(Rc, 0x4f0) : 0; int n = r.P.n; const uint8_t *R_ = R2;
        int pk = 0; if (!can_rapid(in, &r.w, (P2){ r.P.r[1].x - tx, r.P.r[1].y - ty }, &pk, err, errn)) goto fail;
        lnw_wr_lin(&r.w, pk, (P2){ r.P.r[1].x - tx, r.P.r[1].y - ty }, pk ? r.ofeed : 0, 0);   /* (after a picked point: a feed move, enter_contour) */
        for (int i = 2; i <= n; i++) { const Rec *q = &r.P.r[i]; int ctf = (i == 2 ? 1 : 0) | (i == n ? 2 : 0);
            if (q->t == 'L') lnw_wr_lin(&r.w, 1, (P2){ q->x - tx, q->y - ty }, r.ofeed, ctf);
            else lnw_wr_arc(&r.w, (P2){ q->x - tx, q->y - ty }, (P2){ q->cx - tx, q->cy - ty }, q->cw, r.ofeed, ctf); }
        P2 v = { rdd(R_, 0x12b8), rdd(R_, 0x12c0) };                   /* exit_contour 0x180040080 (as write_pass_body) */
        if (rdb(R_, 0x888) && hypot(v.x, v.y) >= tol) {
            int ft = rdb(R_, 0x12b8 + 0x58); double f = ft == 0x53 ? r.ofeed : ft == 0x52 ? -fabs(rdd(R_, 0x12b8 + 0x50)) : fabs(rdd(R_, 0x12b8 + 0x50));
            lnw_wr_lin(&r.w, rdb(R_, 0x12b8 + 0x49) ? -1 : 1, (P2){ r.P.r[n].x - tx + v.x, r.P.r[n].y - ty + v.y }, f, 0x100); }
    }
    can_corner(&r.w, corner);
    /* ---- write_canned_profile: the records after 999 (gcode 201): the start (written again after the 1018), the profile's elements */
    wp.tol = tol; wp.rec = Rc; wp.dir = dir; wp.ttype = tt;
    for (int k = 0; k < 2; k++) { wp.have_prev = 0; lnw_wr_lin(&wp, 0, (P2){ P.r[1].x, P.r[1].y }, 0, 0); }
    for (int i = 2; i <= P.n; i++) { const Rec *q = &P.r[i]; int ctf = (i == 2 ? 1 : 0) | (i == P.n ? 2 : 0);
        if (q->t == 'L') lnw_wr_lin(&wp, 1, (P2){ q->x, q->y }, r.ofeed, ctf);
        else lnw_wr_arc(&wp, (P2){ q->x, q->y }, (P2){ q->cx, q->cy }, q->cw, r.ofeed, ctf); }
    lnw_ctour_flags(r.w.m, 0, r.w.n);       /* CLCanRoughTp::bnci_lcanrgh 0x18011bb20: AddCtourFlagsLathe(before lwr_sof, after SendLToolHome) (decomp l.194552) */
    lnw_ctour_flags(wp.m, 0, wp.n);         /* write_canned_profile 0x1801d12a0: AddCtourFlagsLathe(the 999's position, after the 1019) */
    *out = r.w.m; *nout = r.w.n; r.w.m = NULL; *prof = wp.m; *nprof = wp.n; wp.m = NULL; rc = 1;
fail:
    ct_free(&P); ct_free(&r.P); ct_free(&r.S); ct_free(&r.K); free(R2); free(wp.m);
    free(r.sec); free(r.map); free(r.hl); free(r.cl); free(r.pb); free(dep); free(r.w.m);
    return rc;
#undef REF
}
