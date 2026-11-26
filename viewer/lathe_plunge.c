/* lathe_plunge - see lathe_plunge.h. Ported from the decode in formats/lathe_plunge_lthcc1.md (mclathe.dll, addresses below); checked against toolpaths
 * Mastercam stored (tools/tests/lathe_oracle.py) and in closed form (tools/tests/lathe_plunge_test.sh). */
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "lathe_plunge.h"

/* a contour record: record 1 is the start point, record k >= 2 the end of element k - 1 */
typedef struct { double x, y, cx, cy; int cw; char t; char split; } Rec;
typedef struct { Rec *r; int n, cap; double tol; } Ct;      /* r[1 .. n] */

static double norm2pi(double a) { a = fmod(a, 2 * M_PI); return a < 0 ? a + 2 * M_PI : a; }
static int grow(Ct *c, int need) {
    if (need + 2 <= c->cap) return 1;
    int cap = 2 * need + 16; Rec *r = realloc(c->r, (size_t)cap * sizeof *r); if (!r) return 0;
    c->r = r; c->cap = cap; return 1;
}
static int from_ents(Ct *c, const McceEnt *e, int n, double tol) {
    memset(c, 0, sizeof *c); c->tol = tol;
    if (n < 1 || !grow(c, n + 1)) return 0;
    for (int i = 0; i < n; i++) {
        Rec a; memset(&a, 0, sizeof a);
        if (e[i].id == 'L') {
            if (i == 0) { Rec s = { e[0].a[0], e[0].a[1], 0, 0, 0, 'L', 0 }; c->r[1] = s; }
            a.x = e[i].a[2]; a.y = e[i].a[3]; a.t = 'L';
        } else {
            double cx = e[i].a[0], cy = e[i].a[1], r = e[i].a[2], a0 = e[i].a[3], sw = e[i].a[4];
            if (i == 0) { Rec s = { cx + r * cos(a0), cy + r * sin(a0), 0, 0, 0, 'L', 0 }; c->r[1] = s; }
            a.x = cx + r * cos(a0 + sw); a.y = cy + r * sin(a0 + sw); a.cx = cx; a.cy = cy; a.cw = sw < 0; a.t = 'A';
        }
        c->r[i + 2] = a;
    }
    c->n = n + 1; return 1;
}
/* the signed sweep of element j (record j - 1 -> record j), an arc */
static double sweep_of(const Ct *c, int j) {
    const Rec *p = &c->r[j - 1], *q = &c->r[j];
    double a0 = atan2(p->y - q->cy, p->x - q->cx), a1 = atan2(q->y - q->cy, q->x - q->cx), sw = a1 - a0;
    if (q->cw) { while (sw >= -1e-12) sw -= 2 * M_PI; while (sw < -2 * M_PI - 1e-12) sw += 2 * M_PI; }
    else { while (sw <= 1e-12) sw += 2 * M_PI; while (sw > 2 * M_PI + 1e-12) sw -= 2 * M_PI; }
    return sw;
}
static int to_ents(const Ct *c, McceEnt **out) {
    McceEnt *e = calloc((size_t)(c->n > 1 ? c->n - 1 : 1), sizeof *e); int n = 0;
    if (!e) return -1;
    for (int j = 2; j <= c->n; j++) {
        const Rec *p = &c->r[j - 1], *q = &c->r[j];
        if (q->t == 'L') {
            if (hypot(q->x - p->x, q->y - p->y) < 1e-12) continue;
            e[n].id = 'L'; e[n].a[0] = p->x; e[n].a[1] = p->y; e[n].a[2] = q->x; e[n].a[3] = q->y; n++;
        } else {
            double r = hypot(q->x - q->cx, q->y - q->cy), a0 = atan2(p->y - q->cy, p->x - q->cx);
            if (hypot(q->x - p->x, q->y - p->y) < 1e-12) continue;
            e[n].id = 'A'; e[n].a[0] = q->cx; e[n].a[1] = q->cy; e[n].a[2] = r; e[n].a[3] = a0; e[n].a[4] = sweep_of(c, j); n++;
        }
    }
    *out = e; return n;
}

/* rotate_lctour 0x1800190f0: every point and arc centre turned by `a` about the origin */
static void rotate(Ct *c, double a) {
    double cs = cos(a), sn = sin(a);
    for (int i = 1; i <= c->n; i++) {
        Rec *r = &c->r[i]; double x = r->x, y = r->y, u = r->cx, v = r->cy;
        r->x = x * cs - y * sn; r->y = y * cs + x * sn; r->cx = u * cs - v * sn; r->cy = v * cs + u * sn;
    }
}
static void mirror_x(Ct *c) { for (int i = 1; i <= c->n; i++) { c->r[i].x = -c->r[i].x; c->r[i].cx = -c->r[i].cx; if (c->r[i].t == 'A') c->r[i].cw = !c->r[i].cw; } }
/* lreverse_ctour 0x180018a50: the record order reversed; each element keeps its type and centre, an arc's direction inverted */
static int reverse(Ct *c) {
    Rec *o = malloc((size_t)(c->n + 2) * sizeof *o); if (!o) return 0;
    memcpy(o, c->r, (size_t)(c->n + 1) * sizeof *o);
    for (int i = 1; i <= c->n; i++) {
        Rec p = o[c->n + 1 - i];                          /* the point */
        Rec q; memset(&q, 0, sizeof q); q.x = p.x; q.y = p.y; q.split = p.split; q.t = 'L';
        if (i >= 2) { const Rec *el = &o[c->n + 2 - i]; q.t = el->t; q.cx = el->cx; q.cy = el->cy; q.cw = el->t == 'A' ? !el->cw : 0; }
        c->r[i] = q;
    }
    free(o); return 1;
}
/* break_ctour_arcs_q: every arc split at the quadrant points of the current frame */
static int break_quadrants(Ct *c) {
    for (int j = 2; j <= c->n; j++) {
        if (c->r[j].t != 'A') continue;
        double r = hypot(c->r[j].x - c->r[j].cx, c->r[j].y - c->r[j].cy); if (r < 1e-12) continue;
        double a0 = atan2(c->r[j - 1].y - c->r[j].cy, c->r[j - 1].x - c->r[j].cx), sw = sweep_of(c, j), best = 1e9;
        for (int k = 0; k < 4; k++) {                      /* the first quadrant point strictly inside, in the direction of travel */
            double d = norm2pi(sw < 0 ? a0 - k * M_PI / 2 : k * M_PI / 2 - a0);
            if (r * d > c->tol && r * (fabs(sw) - d) > c->tol && d < best) best = d;
        }
        if (best > 1e8) continue;
        if (!grow(c, c->n + 1)) return 0;
        memmove(&c->r[j + 1], &c->r[j], (size_t)(c->n - j + 1) * sizeof *c->r); c->n++;
        double a = a0 + (sw < 0 ? -best : best);
        c->r[j].x = c->r[j].cx + r * cos(a); c->r[j].y = c->r[j].cy + r * sin(a); c->r[j].split = 1;
        /* the loop's next j is the rest of the arc, split again if it passes another quadrant point */
    }
    return 1;
}
/* rejoin_ctour_arcs: the pieces of an arc that the edit left whole become one record again */
static void rejoin(Ct *c) {
    for (int i = 2; i < c->n; ) {
        Rec *a = &c->r[i], *b = &c->r[i + 1];
        if (a->split && a->t == 'A' && b->t == 'A' && a->cw == b->cw && fabs(a->cx - b->cx) < 1e-9 && fabs(a->cy - b->cy) < 1e-9) {
            memmove(&c->r[i], &c->r[i + 1], (size_t)(c->n - i) * sizeof *c->r); c->n--;
        } else i++;
    }
    for (int i = 1; i <= c->n; i++) c->r[i].split = 0;
}
static void range(const Ct *c, double *xmax, double *xmin, double *ymax, double *ymin) {   /* find_ctour_range 0x180017b00: the arcs' extremes included */
    *xmax = *xmin = c->r[1].x; *ymax = *ymin = c->r[1].y;
    for (int j = 2; j <= c->n; j++) {
        const Rec *q = &c->r[j];
        if (q->x > *xmax) *xmax = q->x; if (q->x < *xmin) *xmin = q->x; if (q->y > *ymax) *ymax = q->y; if (q->y < *ymin) *ymin = q->y;
        if (q->t != 'A') continue;
        double r = hypot(q->x - q->cx, q->y - q->cy), a0 = atan2(c->r[j - 1].y - q->cy, c->r[j - 1].x - q->cx), sw = sweep_of(c, j);
        for (int k = 0; k < 4; k++) {
            if (norm2pi(sw < 0 ? a0 - k * M_PI / 2 : k * M_PI / 2 - a0) > fabs(sw)) continue;
            double x = q->cx + r * cos(k * M_PI / 2), y = q->cy + r * sin(k * M_PI / 2);
            if (x > *xmax) *xmax = x; if (x < *xmin) *xmin = x; if (y > *ymax) *ymax = y; if (y < *ymin) *ymin = y;
        }
    }
}
/* get_angle_ctour_move 0x180017e60: the tangent of element j (record j - 1 -> j) at its end (at_end) or start, in [0, 2 pi) */
static double move_angle(const Ct *c, int j, int at_end) {
    const Rec *p = &c->r[j - 1], *q = &c->r[j]; double vx, vy;
    if (q->t == 'A') {
        const Rec *s = at_end ? q : p; double rx = s->x - q->cx, ry = s->y - q->cy;
        if (q->cw) { vx = ry; vy = -rx; } else { vx = -ry; vy = rx; }
    } else { vx = q->x - p->x; vy = q->y - p->y; }
    return hypot(vx, vy) < 1e-6 ? 0 : norm2pi(atan2(vy, vx));
}
/* get_angle_between_ctour_moves 0x180017d60: the turn at record b, positive counter-clockwise */
static double turn_at(const Ct *c, int b) {
    double in = move_angle(c, b, 1), out = move_angle(c, b + 1, 0);
    int zi = in < 1e-6 || 2 * M_PI - in < 1e-6, zo = out < 1e-6 || 2 * M_PI - out < 1e-6;
    if (zi && zo) return 0;
    if (zi) return out > M_PI ? out - 2 * M_PI : out;
    if (zo) return in > M_PI ? 2 * M_PI - in : -in;
    return out - in;
}
/* find_end_of_undercut_forward 0x1800b3080 (toward -x): the first element after j that meets the level y of record j - 1 left of it: the point and its record */
static int find_end(const Ct *c, int j, double *px, double *py, int *end) {
    double Y = c->r[j - 1].y, X = c->r[j - 1].x, tol = c->tol;
    for (int k = j + 1; k <= c->n; k++) {
        const Rec *p = &c->r[k - 1], *q = &c->r[k];
        if (q->t == 'L') {
            if (fabs(q->y - p->y) < tol) continue;
            double t = (Y - p->y) / (q->y - p->y), L = hypot(q->x - p->x, q->y - p->y);
            if (t < -tol / L || t > 1 + tol / L) continue;
            double x = p->x + t * (q->x - p->x);
            if (x > X + tol || x < -10000 - tol) continue;
            *px = x; *py = Y; *end = k; return 1;
        } else {
            double r = hypot(q->x - q->cx, q->y - q->cy), dy = Y - q->cy;
            if (fabs(dy) > r + tol) continue;
            double h = sqrt(fmax(0, r * r - dy * dy)), a0 = atan2(p->y - q->cy, p->x - q->cx), sw = sweep_of(c, k);
            int found = 0;
            for (int s = 0; s < 2; s++) {                  /* two hits: the second wins when both lie on the arc and the ray (a quadrant piece has one) */
                double x = q->cx + (s ? h : -h), a = atan2(dy, x - q->cx), d = norm2pi(sw < 0 ? a0 - a : a - a0);
                if (r * d > r * fabs(sw) + tol && r * (2 * M_PI - d) > tol) continue;
                if (x > X + tol || x < -10000 - tol) continue;
                *px = x; *py = Y; *end = k; found = 1;
            }
            if (found) return 1;
        }
    }
    return 0;
}
/* remove_stock_undercuts_right_to_left 0x1800b3b80: along the scan path (the record order when f, else reversed) every downward step whose level is met
   again further left is replaced by the flat line at that level */
static int r2l(int sentinel, Ct *c, int f) {
    if (!break_quadrants(c)) return 0;
    if (!f && !reverse(c)) return 0;
    if (sentinel) { if (!grow(c, c->n + 1)) return 0; c->n++; Rec s = { c->r[c->n - 1].x, 1000.0, 0, 0, 0, 'L', 0 }; c->r[c->n] = s; }
    int can = 1, prev_left = 1; double tol = c->tol;
    for (int j = 2; j <= c->n; j++) {
        int non_desc = c->r[j - 1].y - tol <= c->r[j].y;
        double dx = c->r[j].x - c->r[j - 1].x;
        int left = fabs(dx) >= tol ? c->r[j].x < c->r[j - 1].x : non_desc ? 1 : 0;
        int cand = 0;
        if (non_desc) can = 1;
        else if (left) {
            if (j == 2) cand = 1;
            else if (can) { if (prev_left || turn_at(c, j - 1) >= 0) cand = 1; else can = 0; }
        } else {
            if (j == 2 || (can && prev_left && turn_at(c, j - 1) >= 0)) cand = 1;
            else { can = 0; left = 0; }
        }
        if (cand) {
            double px, py; int end;
            if (find_end(c, j, &px, &py, &end)) {          /* RemoveLatheCtourUndercutForward 0x1800b2a30 */
                int shift = end - j;
                if (!(hypot(px - c->r[end].x, py - c->r[end].y) < tol)) shift--;
                if (shift > 0) { memmove(&c->r[j + 1], &c->r[j + 1 + shift], (size_t)(c->n - j - shift) * sizeof *c->r); c->n -= shift; }
                c->r[j].x = px; c->r[j].y = py; c->r[j].t = 'L'; c->r[j].split = 0;
            }
            left = prev_left;
        }
        prev_left = left;
    }
    if (sentinel && c->n > 1 && c->r[c->n].y == 1000.0) c->n--;
    if (!f && !reverse(c)) return 0;
    rejoin(c);
    return 1;
}
static int l2r(int sentinel, Ct *c, int f) { mirror_x(c); int ok = r2l(sentinel, c, !f); mirror_x(c); return ok; }
/* both end points at the frame's top: the contour is the line between them (4.1) */
static int flat_line(Ct *c, double ymax) {
    if (!(fabs(c->r[1].y - ymax) < c->tol && fabs(c->r[c->n].y - ymax) < c->tol)) return 0;
    Rec q = { c->r[c->n].x, c->r[1].y, 0, 0, 0, 'L', 0 }; c->r[2] = q; c->n = 2; return 1;
}

enum { PL_PLUNGE, PL_UNDERCUT, PL_BACK, PL_FRONT };
static double rdd(const uint8_t *p) { double v; memcpy(&v, p, 8); return v; }
#define TOOL 0x4b8                                          /* the operation's ltool record: +0 orientation, +0x10 width, +0x18 height, +0x20 / +0x28 angles */
/* RemoveLatheCtourPlunge 0x1800b1d90, Undercut 0x1800b2000, BackPlungeAngle 0x1800b13d0, FrontPlungeAngle 0x1800b1880 */
static int remove_one(Ct *c, int which, const uint8_t *op, double e0, int dir) {
    double tol = c->tol;
    {   /* is_ctour_negative 0x180018800: a contour below the centre line swaps the directions 0 and 1 */
        double a, b, y1, y0; range(c, &a, &b, &y1, &y0);
        int neg = (fabs(y1 - y0) < 1e-12 && y1 < 0) || fabs(y1) < fabs(y0);
        if (neg && (dir == 0 || dir == 1)) dir = !dir;
    }
    double a1 = dir == 2 ? -M_PI / 2 : dir == 3 ? M_PI / 2 : dir == 0 ? 0 : M_PI;   /* find_absolute_angle1 */
    double a2 = dir == 2 ? M_PI / 2 : dir == 3 ? -M_PI / 2 : dir == 0 ? 0 : M_PI;   /* find_absolute_angle2 */
    double xmax, xmin, ymax, ymin;
    rotate(c, -a1); range(c, &xmax, &xmin, &ymax, &ymin);                           /* the cut frame */
    if (xmax - xmin < 1e-12) { rotate(c, a1); return 1; }
    int left = c->r[c->n].x < c->r[1].x;
    if (which == PL_PLUNGE) {
        int ok = 1;
        if (!flat_line(c, ymax)) ok = c->r[c->n].x < c->r[1].x ? r2l(1, c, 1) : l2r(1, c, 0);
        rotate(c, a1); return ok;
    }
    rotate(c, a1);
    unsigned o = (unsigned)(op[TOOL] | op[TOOL + 1] << 8);
    double phi; int use_r2l;
    if (which == PL_UNDERCUT) {
        unsigned t = (uint16_t)(o - (dir == 1 ? 4u : dir == 3 ? 2u : 1u));
        int z = (t & 0xfffb) == 0;
        if (dir == 1 || dir == 2) { phi = z ? a2 - M_PI / 2 : a2 + M_PI / 2; use_r2l = z; }
        else { phi = z ? a2 + M_PI / 2 : a2 - M_PI / 2; use_r2l = !z; }
    } else {
        double W = rdd(op + TOOL + 0x10), H = rdd(op + TOOL + 0x18), A20 = rdd(op + TOOL + 0x20), A28 = rdd(op + TOOL + 0x28);
        int M = o == 1 || o == 3 || o == 6 || o == 8;
        int side = dir < 2 ? o < 5 : o > 4;
        if (side) {
            if (W <= 1e-12) return 1;
            double A = M ? (left ? A20 : M_PI - A28) : (left ? M_PI - A28 : A20);
            phi = a2 - fmax(0, A - e0); use_r2l = 1;
        } else {
            if (H <= 1e-12) return 1;
            if (M && left) { phi = a2 - (fmax(A20 - e0, -M_PI / 2) + M_PI / 2); use_r2l = 1; }
            else if (M) { phi = a2 + fmax(0, M_PI / 2 - A28 - e0); use_r2l = 0; }
            else if (left) { phi = a2 - fmax(0, M_PI / 2 - A28 - e0); use_r2l = 1; }
            else { phi = a2 + fmax(A20 - e0, -M_PI / 2) + M_PI / 2; use_r2l = 0; }
        }
    }
    (void)tol;
    rotate(c, phi); range(c, &xmax, &xmin, &ymax, &ymin);
    int ok = 1;
    if (!flat_line(c, ymax)) ok = use_r2l ? r2l(1, c, left) : l2r(1, c, left);
    rotate(c, -phi);
    return ok;
}

int lathe_plunge_remove(const McceEnt *e, int n, const uint8_t *op, uint32_t prm, double front_angle, int front_off, int dir, double tol, McceEnt **out) {
    Ct c; *out = NULL;
    if (!from_ents(&c, e, n, tol)) return -1;
    int s = op[prm + 0x10], back_off = op[prm + 0x11];    /* 0 none allowed, 1 all, 2 OD only (undercuts removed), 3 face only (plunges removed) */
    double e_back = rdd(op + prm + 8);
    int ok = 1;
    if (s != 1 && s != 2) ok = remove_one(&c, PL_PLUNGE, op, 0, dir);
    if (ok && s != 1 && s != 3) ok = remove_one(&c, PL_UNDERCUT, op, 0, dir);
    if (ok && (s == 1 || s == 2 || s == 3)) {              /* the second block (2.): the tool's relief angles; selection 0 returns before it */
        if (!back_off) ok = remove_one(&c, PL_BACK, op, e_back, dir);
        if (ok && !front_off) { ok = reverse(&c) && remove_one(&c, PL_FRONT, op, front_angle, dir) && reverse(&c); }
    }
    int r = ok ? to_ents(&c, out) : -1;
    free(c.r); return r;
}

/* lthcc1's gates and test_if_backside 0x1800b64c0 (formats/lathe_plunge_lthcc1.md 5.1 / 5.2) */
int lathe_backside(const McceEnt *e, int n, const uint8_t *op, double tol) {
    int cc = (int16_t)(op[0x568] | op[0x569] << 8);
    if (!(cc == 0 || cc == 2 || cc == 3) || !op[TOOL + 0x60] || n < 1) return 0;
    Ct c; if (!from_ents(&c, e, n, tol)) return 1;
    unsigned o = (unsigned)(op[TOOL] | op[TOOL + 1] << 8); int side = op[0x56a], back = op[TOOL + 0x61];
    double F[2] = { rdd(op + TOOL + 0x40), rdd(op + TOOL + 0x48) }, B[2] = { rdd(op + TOOL + 0x50), rdd(op + TOOL + 0x58) };
    double nose = rdd(op + TOOL + 0x28), a = rdd(op + TOOL + 0x20);
    /* break_arcs_tool_a 0x1800b4750: each arc split where its tangent is parallel to an edge (once per edge) */
    for (int pass = 0; pass < 1 + back; pass++) {
        double th = atan2(pass ? B[1] : F[1], pass ? B[0] : F[0]);
        for (int j = 2; j <= c.n; j++) {
            if (c.r[j].t != 'A') continue;
            double r = hypot(c.r[j].x - c.r[j].cx, c.r[j].y - c.r[j].cy), a0 = atan2(c.r[j - 1].y - c.r[j].cy, c.r[j - 1].x - c.r[j].cx), sw = sweep_of(&c, j);
            for (int k = 0; k < 2; k++) {
                double at = th + (k ? M_PI / 2 : -M_PI / 2), d = norm2pi(sw < 0 ? a0 - at : at - a0);
                if (!(r * d > tol && r * (fabs(sw) - d) > tol)) continue;
                if (!grow(&c, c.n + 1)) { free(c.r); return 1; }
                memmove(&c.r[j + 1], &c.r[j], (size_t)(c.n - j + 1) * sizeof *c.r); c.n++;
                c.r[j].x = c.r[j].cx + r * cos(at); c.r[j].y = c.r[j].cy + r * sin(at);
                j++; break;
            }
        }
    }
    double dx = c.r[c.n].x - c.r[1].x, dy = c.r[c.n].y - c.r[1].y, proj = o < 5 ? dx * F[0] : dy * F[1];
    int flipped = o == 2 || o == 4 || o == 5 || o == 7;
    int rev = fabs(proj) >= tol * tol ? proj < 0 : (flipped ? side == 1 : side != 1);
    if (rev && !reverse(&c)) { free(c.r); return 1; }
    int dirflag = (o == 1 || o == 3 || o == 6 || o == 8) ? (side == 1 ? rev : side == 0 ? !rev : 1) : (side == 1 ? !rev : side == 0 ? rev : 1);
    int any = 0;
    for (int j = 2; j <= c.n && !any; j++) {
        double vx = c.r[j].x - c.r[j - 1].x, vy = c.r[j].y - c.r[j - 1].y;
        if (!dirflag) { /* v = P - Q */ } else { vx = -vx; vy = -vy; }
        /* test_if_backside: dirFlag 0: v = P - Q, else v = Q - P (P = record j, Q = record j - 1) */
        if (fabs(vx) < tol) vx = 0; if (fabs(vy) < tol) vy = 0;
        double cf = vy * F[0] - vx * F[1]; int front = 0, bk = 0;
        if (fabs(cf) >= 1e-12) front = flipped ? cf <= 1e-12 : cf > 1e-12;
        if (back) { double cb = vy * B[0] - vx * B[1]; if (fabs(cb) >= 1e-12) bk = flipped ? cb <= 1e-12 : cb > 1e-12; }
        if (front && bk) {
            if (nose > M_PI / 2) front = 0;
            else {
                double ang = vx * vx + vy * vy < 1e-12 ? 0 : norm2pi(atan2(vy, vx));
                int clear_back;                              /* by the orientation's window */
                switch (o) {
                case 2: clear_back = ang <= M_PI - a - tol || ang >= M_PI + tol; break;
                case 3: clear_back = ang <= M_PI - tol || ang >= a + M_PI + tol; break;
                case 4: if (ang < tol) ang = 2 * M_PI; clear_back = ang <= 2 * M_PI - a - tol || ang >= 2 * M_PI + tol; break;
                case 5: clear_back = ang <= M_PI / 2 - a - tol || ang >= M_PI / 2 + tol; break;
                case 6: clear_back = ang <= M_PI / 2 - tol || ang >= a + M_PI / 2 + tol; break;
                case 7: clear_back = ang <= 3 * M_PI / 2 - a - tol || ang >= 3 * M_PI / 2 + tol; break;
                case 8: clear_back = ang <= 3 * M_PI / 2 - tol || ang >= a + 3 * M_PI / 2 + tol; break;
                default: if (ang > 2 * M_PI - tol) ang = 0; clear_back = !(ang < a); break;
                }
                if (clear_back) bk = 0; else front = 0;
            }
        }
        any = front || bk;
    }
    free(c.r); return any;
}
