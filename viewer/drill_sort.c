/* Drill point sorting (drill_sort.h, formats/drill_sort.md). Every rule cites decomp/mcmill_all.c (Mastercam 2017 mcmill.dll). */
#include "drill_sort.h"
#include <math.h>
#include <string.h>

static const char *const NAMES[DSORT_MAX + 1] = { "Off",                                   /* 2276 */
    "X+  Y+", "X+  Y-", "X-  Y+", "X-  Y-", "X ZIG+  Y+", "X ZIG+  Y-", "X ZIG-  Y+", "X ZIG-  Y-",   /* 2227 .. 2234 */
    "Y+  X+", "Y+  X-", "Y-  X+", "Y-  X-", "Y ZIG+  X+", "Y ZIG+  X-", "Y ZIG-  X+", "Y ZIG-  X-",   /* 2235 .. 2242 */
    "Point to Point",                                                             /* 2243 */
    "CW  R-", "CW  R+", "CW ZIG  R-", "CW ZIG  R+", "CCW  R-", "CCW  R+", "CCW ZIG  R-", "CCW ZIG  R+",   /* 2244 .. 2251 */
    "R ZIG-  CW", "R ZIG+  CW", "R ZIG-  CCW", "R ZIG+  CCW",                      /* 2252 .. 2255 */
    "CW  Z-", "CW  Z+", "CW ZIG  Z-", "CW ZIG  Z+", "CCW  Z-", "CCW  Z+", "CCW ZIG  Z-", "CCW ZIG  Z+",   /* 2256 .. 2263 */
    "Z-  CW", "Z+  CW", "Z-  CCW", "Z+  CCW", "Z ZIG-  CW", "Z ZIG+  CW", "Z ZIG-  CCW", "Z ZIG+  CCW" };   /* 2264 .. 2271 */
const char *drill_sort_name(int m) { return m >= 0 && m <= DSORT_MAX ? NAMES[m] : 0; }

/* CPtSort FUN_1801f3f70 (button id -> method) / FUN_1801f4040 (method -> button id): ids 1515.. in template order */
static const int BTN_METHOD[17] = { 1, 5, 9, 13, 2, 6, 11, 15, 3, 7, 10, 14, 4, 8, 12, 16, 17 };
int drill_sort_button_method(int i) { return i >= 0 && i < 17 ? BTN_METHOD[i] : -1; }
int drill_sort_method_button(int m) { for (int i = 0; i < 17; i++) if (BTN_METHOD[i] == m) return i; return -1; }

/* CPtSortRot FUN_1801f5e60 (ids 1594 .. 1605) / CPtSortCr FUN_1801f4f90 (ids 1607 .. 1622) */
int drill_sort_rot_method(int id) {
    static const int M[12] = { 18, 22, 26, 19, 23, 27, 20, 24, 28, 21, 25, 29 };
    return id >= 1594 && id <= 1605 ? M[id - 1594] : 0;
}
int drill_sort_cross_method(int id) {
    static const int M[16] = { 30, 32, 33, 34, 35, 45, 41, 44, 43, 42, 39, 31, 36, 37, 38, 40 };
    return id >= 1607 && id <= 1622 ? M[id - 1607] : 0;
}
int drill_sort_needs_start(int m) { return m == DSORT_P2P || (m >= DSORT_CROSS && m <= DSORT_MAX); }
int drill_sort_frame(int m) { return m == DSORT_P2P ? 2 : m >= DSORT_CROSS && m <= DSORT_MAX ? 1 : 0; }

/* FUN_180076d20 l.79950..: the method's axis codes (1 +X, -1 -X, 2 +Y, -2 -Y): MOVE = the axis along a row (uVar6),
   ROW = the axis the rows are ordered by (uVar4) */
static int axes(int m, int *move, int *row) {
    switch (m) {
    case 1: case 5: case 18: case 20: case 31: case 33:   *move = 1;  *row = 2;  return 1;
    case 2: case 6: case 19: case 21: case 35: case 37:   *move = 1;  *row = -2; return 1;
    case 3: case 7: case 22: case 24: case 30: case 32:   *move = -1; *row = 2;  return 1;
    case 4: case 8: case 23: case 25: case 34: case 36:   *move = -1; *row = -2; return 1;
    case 9: case 13: case 26: case 39: case 43:           *move = 2;  *row = 1;  return 1;
    case 10: case 14: case 28: case 38: case 42:          *move = 2;  *row = -1; return 1;
    case 11: case 15: case 27: case 41: case 45:          *move = -2; *row = 1;  return 1;
    case 12: case 16: case 29: case 40: case 44:          *move = -2; *row = -1; return 1;
    }
    return 0;
}
static double coord(const DsPt *p, int code) { int a = code < 0 ? -code : code; return a == 3 ? p->z : a == 2 ? p->y : p->x; }
static int sgn(int v) { return v > 0 ? 1 : v < 0 ? -1 : 0; }

#define TWO_PI 6.283185307179586

/* drill_pt_angle_rot @18006d100: P's angle about C from the start angle A0; clockwise (ROW 1, or ROW +-2 with MOVE 1) it runs in
   (-2 pi, 0], else in [0, 2 pi); a point within tol_exref of C in X and Y gives 0 */
static double angle_rot(const DsPt *p, const double c[2], int row, int move, double a0, double tol) {
    int cw = row == 1 ? 1 : row == -1 ? 0 : move == 1;
    double x = p->x - c[0], y = p->y - c[1], a;
    if (!(tol <= fabs(x) || tol <= fabs(y))) return 0;
    if (1e-12 <= x * x + y * y) { a = atan2(y, x); if (a < 0) a += TWO_PI; } else a = 0;
    a -= a0;
    if (cw) { a = -a; if (a > 0) a -= TWO_PI; }
    else if (a < 0) a += TWO_PI;
    return a;
}
static double radius_at(const DsPt *p, const double c[2]) { return sqrt((c[1] - p->y) * (c[1] - p->y) + (c[0] - p->x) * (c[0] - p->x)); }

/* drill_pt_angle_cross @18006d020: the point's angle about the X / Y / Z axis (AXIS 0 / 1 / 2); DIR > 0: turned up past REF + tol (the
   start itself comes out a turn higher), DIR < 0: past REF - tol, 0: as atan2 gives it */
static double angle_cross(const double q[3], int axis, double ref, int dir, double tol) {
    double x = axis == 0 ? q[1] : axis == 1 ? -q[0] : q[0], y = axis == 0 || axis == 1 ? q[2] : q[1], a = atan2(y, x);
    if (dir > 0) while (a < ref + tol) a += TWO_PI;
    else if (dir < 0) while (a < ref - tol) a += TWO_PI;
    return a;
}
static double pt_cross(const DsPt *p, int axis, double ref, int dir, double tol) { double q[3] = { p->x, p->y, p->z }; return angle_cross(q, axis, ref, dir, tol); }
static double along(const DsPt *p, int axis) { return axis == 2 ? p->z : axis == 1 ? p->y : p->x; }

/* one sort's comparator: K1 = ROW, K2 = MOVE, the options, the cross sort's start angle and direction */
typedef struct { int k1, k2; const DsOpt *o; double tol, ref; int dir; } Cmp;

/* FUN_18006bf80 (rotary; about the op's origin, not CENTER): ROW +-1 orders by the angle, points within tol_exref of one angle by the
   radius (MOVE -2 outwards, else inwards); ROW +-2 by the radius (-2 outwards, 2 inwards), equal radii by the angle */
static int after_rot(const DsPt *a, const DsPt *b, const Cmp *c) {
    static const double O[2] = { 0, 0 };
    double ta = angle_rot(a, O, c->k1, c->k2, c->o->angle, c->tol), tb = angle_rot(b, O, c->k1, c->k2, c->o->angle, c->tol);
    double ra = radius_at(a, O), rb = radius_at(b, O);
    if (c->k1 == 1 || c->k1 == -1) { if (fabs(ta - tb) < c->tol) return c->k2 == -2 ? ra > rb : rb > ra; }
    else if (c->tol <= fabs(ra - rb)) return c->k1 == -2 ? ra > rb : rb > ra;
    return ta > tb;
}
/* FUN_18006bde0 (cross): ROW +-2 orders by the angle about the axis (2 falling, -2 rising), points within tol_exref of one angle along the
   axis (MOVE 1 rising, else falling); ROW +-1 along the axis (1 rising, -1 falling), equal ones by the angle (MOVE 2 falling, else rising) */
static int after_cross(const DsPt *a, const DsPt *b, const Cmp *c) {
    double ta = pt_cross(a, c->o->axis, c->ref, c->dir, c->tol), tb = pt_cross(b, c->o->axis, c->ref, c->dir, c->tol);
    double za = along(a, c->o->axis), zb = along(b, c->o->axis);
    if (c->k1 == 2 || c->k1 == -2) {
        if (fabs(ta - tb) < c->tol) return c->k2 == 1 ? za > zb : zb > za;
        return c->k1 == 2 ? tb > ta : ta > tb;
    }
    if (c->tol <= fabs(za - zb)) return c->k1 == 1 ? za > zb : zb > za;
    return c->k2 == 2 ? tb > ta : ta > tb;
}

/* FUN_18006bc30: "A after B": key K1 first - when the two differ by tol_exref or more, sign(K1) * (a - b) > 0; within
   tol_exref the second key K2 decides the same way (K2 = 0: not after) */
static int after(const DsPt *a, const DsPt *b, const Cmp *c) {
    int k1 = c->k1, k2 = c->k2, m = c->o->method; double tol = c->tol;
    if (m >= DSORT_ROT && m < DSORT_CROSS) return after_rot(a, b, c);      /* FUN_18006db40: 0x12 .. 0x1d / 0x1e .. 0x2d / else */
    if (m >= DSORT_CROSS) return after_cross(a, b, c);
    double d = coord(a, k1) - coord(b, k1);
    if (fabs(d) >= tol) return sgn(k1) * d > 0;
    if (!k2) return 0;
    return sgn(k2) * (coord(a, k2) - coord(b, k2)) > 0;
}

/* FUN_18006db40: where point Q goes among the sorted P[0..hi] (binary insertion) */
static int insert_pos(const DsPt *p, int hi, const DsPt *q, const Cmp *c) {
    if (!after(q, &p[0], c)) return 0;          /* not after the first: in front */
    if (after(q, &p[hi], c)) return hi + 1;     /* after the last: at the end */
    int lo = 0;
    for (;;) {
        if (hi - lo == 1) return hi;
        int mid = (lo + hi) / 2;
        if (after(q, &p[mid], c)) lo = mid; else hi = mid;
    }
}

static void reverse(DsPt *p, int a, int b) { for (; a < b; a++, b--) { DsPt t = p[a]; p[a] = p[b]; p[b] = t; } }   /* FUN_180076340 */

static double raw_dist(const DsPt *p, const DsPt *a) { double x = p->w[0] - a->w[0], y = p->w[1] - a->w[1], z = p->w[2] - a->w[2]; return sqrt(y * y + x * x + z * z); }

/* FUN_180077ba0: the zigzag pass after the sort - rows = runs whose ROW coordinate stays within tol_exref of the run's first
   point (a step of more than tol_exref starts a new row); a row of 2+ points after the first row is reversed when its last
   point is strictly nearer (3D) to the previous row's last point than its first point is */
static void zigzag(DsPt *p, int n, int row, double tol) {
    if (n < 2) return;
    double ref = coord(&p[0], row);
    int prev_end = -1, start = 0;
    for (int i = 1; i < n; i++) {
        double k = coord(&p[i], row);
        double d = fabs(k - ref);
        int end;
        if (d >= tol && d != tol) end = i - 1;            /* a new row starts at i: the row [start, i-1] is complete */
        else if (i == n - 1) end = i;                     /* the last point closes its row */
        else continue;
        ref = k;
        if (prev_end >= 0 && start < end) {
            double ds = raw_dist(&p[start], &p[prev_end]), de = raw_dist(&p[end], &p[prev_end]);   /* TP +0x98 as stored (l.80708-80722) */
            if (de < ds) reverse(p, start, end);
        }
        prev_end = end; start = i;
    }
}

/* FUN_180078490 (rotary 20, 21, 24 .. 29) / FUN_180077fd0 (cross 32, 33, 36, 37, 42 .. 45): the same walk as FUN_180077ba0 with the row's
   key = the angle or the radius / axis coordinate, and a row reversed when its last point's OTHER value is strictly nearer to the previous
   row's last point's than its first point's. The rotary one measures about CENTER */
static double polar_key(const DsPt *p, const Cmp *c, int other) {
    int rot = c->o->method < DSORT_CROSS, by_angle = (rot ? c->k1 == 1 || c->k1 == -1 : c->k1 == 2 || c->k1 == -2) != other;
    if (rot) return by_angle ? angle_rot(p, c->o->center, c->k1, c->k2, c->o->angle, c->tol) : radius_at(p, c->o->center);
    return by_angle ? pt_cross(p, c->o->axis, c->ref, c->dir, c->tol) : along(p, c->o->axis);
}
static void zigzag_polar(DsPt *p, int n, const Cmp *c) {
    if (n < 2) return;
    double ref = polar_key(&p[0], c, 0);
    int prev_end = -1, start = 0;
    for (int i = 1; i < n; i++) {
        double k = polar_key(&p[i], c, 0);
        int end;
        if (fabs(k - ref) > c->tol) end = i - 1;
        else if (i == n - 1) end = i;
        else continue;
        if (prev_end >= 0 && start < end) {
            double v = polar_key(&p[prev_end], c, 1);
            if (fabs(v - polar_key(&p[end], c, 1)) < fabs(v - polar_key(&p[start], c, 1))) reverse(p, start, end);
        }
        ref = k; prev_end = end; start = i;
    }
}

int drill_sort_point_at(const DsPt *p, int n, const double q[3], double tol) {
    for (int i = 0; i < n; i++) {
        double dx = p[i].x - q[0], dy = p[i].y - q[1], dz = p[i].z - q[2];
        if (sqrt(dx * dx + dy * dy + dz * dz) < tol) return i;
    }
    return -1;
}

int drill_sort_run(DsPt *p, int n, const DsOpt *o, double tol) {
    Cmp c = { 0, 0, o, tol, 0, 0 };
    if (o->method == DSORT_P2P) { drill_sort_p2p(p, n, o->start); return 0; }
    if (!axes(o->method, &c.k2, &c.k1)) return -1;
    if (o->method >= DSORT_CROSS) {
        c.ref = angle_cross(o->start, o->axis, 0, 0, tol);
        c.dir = c.k1 == 2 || c.k1 == -2 ? c.k1 : c.k2;
    }
    /* FUN_180077970: point i (1..n-1) moves to its place among 0..i-1 (FUN_18006db40 with K1 = ROW, K2 = MOVE; FUN_180071520) */
    for (int i = 1; i < n; i++) {
        int pos = insert_pos(p, i - 1, &p[i], &c);
        if (pos < i) { DsPt q = p[i]; memmove(&p[pos + 1], &p[pos], (size_t)(i - pos) * sizeof *p); p[pos] = q; }
    }
    switch (o->method) {                                                   /* FUN_180076d20's second switch */
    case 5: case 6: case 7: case 8: case 13: case 14: case 15: case 16: zigzag(p, n, c.k1, tol); break;
    case 20: case 21: case 24: case 25: case 26: case 27: case 28: case 29:
    case 32: case 33: case 36: case 37: case 42: case 43: case 44: case 45: zigzag_polar(p, n, &c); break;
    }
    return 0;
}
int drill_sort_2d(DsPt *p, int n, int method, double tol) {
    DsOpt o; memset(&o, 0, sizeof o); o.method = method;
    return method >= 1 && method <= 16 ? drill_sort_run(p, n, &o, tol) : -1;
}

void drill_sort_p2p(DsPt *p, int n, const double start[3]) {
    /* FUN_180077480: from the start point, again and again the nearest point not taken yet (strictly nearer than the best so
       far, from 1e38: ties keep the earlier point) */
    double c[3] = { start[0], start[1], start[2] };
    for (int i = 0; i < n; i++) {
        int best = -1; double bd = 1e38;
        for (int j = i; j < n; j++) {
            double dx = c[0] - p[j].x, dy = c[1] - p[j].y, dz = c[2] - p[j].z, d = sqrt(dy * dy + dx * dx + dz * dz);
            if (d < bd) { bd = d; best = j; }
        }
        if (best < 0) return;
        DsPt q = p[best]; memmove(&p[i + 1], &p[i], (size_t)(best - i) * sizeof *p); p[i] = q;   /* keep the rest in order */
        c[0] = q.x; c[1] = q.y; c[2] = q.z;
    }
}

int drill_dup_point(const DsPt *l, int n, const DsPt *q, double tol) {
    for (int i = 0; i < n; i++) if (sqrt((q->y - l[i].y) * (q->y - l[i].y) + (q->x - l[i].x) * (q->x - l[i].x)) < tol) return 1;
    return 0;
}

int drill_depth_filter(const DsPt *p, const double *wz, const int *kind, int n, int mode, double tol, char *del) {
    int nd = 0;
    memset(del, 0, (size_t)n);
    if (mode != 1 && mode != 2) return 0;
    for (int i = 0; i < n; i++) for (int j = i + 1; j < n; j++) {
        if (kind[j] != 1) continue;
        double dx = p[j].x - p[i].x, dy = p[j].y - p[i].y;
        if (!(sqrt(dy * dy + dx * dx) < tol)) continue;
        int k = (mode == 1 ? wz[j] <= wz[i] : wz[i] <= wz[j]) ? i : j;
        if (!del[k]) { del[k] = 1; nd++; }
        break;
    }
    return nd;
}
