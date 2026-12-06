/* Drill point sorting (drill_sort.h, formats/drill_sort.md). Every rule cites decomp/mcmill_all.c (Mastercam 2017 mcmill.dll). */
#include "drill_sort.h"
#include <math.h>
#include <string.h>

static const char *const NAMES[18] = { "Off",                                   /* 2276 */
    "X+  Y+", "X+  Y-", "X-  Y+", "X-  Y-", "X ZIG+  Y+", "X ZIG+  Y-", "X ZIG-  Y+", "X ZIG-  Y-",   /* 2227 .. 2234 */
    "Y+  X+", "Y+  X-", "Y-  X+", "Y-  X-", "Y ZIG+  X+", "Y ZIG+  X-", "Y ZIG-  X+", "Y ZIG-  X-",   /* 2235 .. 2242 */
    "Point to Point" };                                                           /* 2243 */
const char *drill_sort_name(int m) { return m >= 0 && m <= DSORT_MAX2D ? NAMES[m] : 0; }

/* CPtSort FUN_1801f3f70 (button id -> method) / FUN_1801f4040 (method -> button id): ids 1515.. in template order */
static const int BTN_METHOD[17] = { 1, 5, 9, 13, 2, 6, 11, 15, 3, 7, 10, 14, 4, 8, 12, 16, 17 };
int drill_sort_button_method(int i) { return i >= 0 && i < 17 ? BTN_METHOD[i] : -1; }
int drill_sort_method_button(int m) { for (int i = 0; i < 17; i++) if (BTN_METHOD[i] == m) return i; return -1; }

/* FUN_180076d20 l.79950..: the method's axis codes (1 +X, -1 -X, 2 +Y, -2 -Y): MOVE = the axis along a row (uVar6),
   ROW = the axis the rows are ordered by (uVar4) */
static int axes(int m, int *move, int *row) {
    switch (m) {
    case 1: case 5:   *move = 1;  *row = 2;  return 1;
    case 2: case 6:   *move = 1;  *row = -2; return 1;
    case 3: case 7:   *move = -1; *row = 2;  return 1;
    case 4: case 8:   *move = -1; *row = -2; return 1;
    case 9: case 13:  *move = 2;  *row = 1;  return 1;
    case 10: case 14: *move = 2;  *row = -1; return 1;
    case 11: case 15: *move = -2; *row = 1;  return 1;
    case 12: case 16: *move = -2; *row = -1; return 1;
    }
    return 0;
}
static double coord(const DsPt *p, int code) { int a = code < 0 ? -code : code; return a == 3 ? p->z : a == 2 ? p->y : p->x; }
static int sgn(int v) { return v > 0 ? 1 : v < 0 ? -1 : 0; }

/* FUN_18006bc30: "A after B": key K1 first - when the two differ by tol_exref or more, sign(K1) * (a - b) > 0; within
   tol_exref the second key K2 decides the same way (K2 = 0: not after) */
static int after(const DsPt *a, const DsPt *b, int k1, int k2, double tol) {
    double d = coord(a, k1) - coord(b, k1);
    if (fabs(d) >= tol) return sgn(k1) * d > 0;
    if (!k2) return 0;
    return sgn(k2) * (coord(a, k2) - coord(b, k2)) > 0;
}

/* FUN_18006db40: where point Q goes among the sorted P[0..hi] (binary insertion) */
static int insert_pos(const DsPt *p, int hi, const DsPt *q, int k1, int k2, double tol) {
    if (!after(q, &p[0], k1, k2, tol)) return 0;          /* not after the first: in front */
    if (after(q, &p[hi], k1, k2, tol)) return hi + 1;     /* after the last: at the end */
    int lo = 0;
    for (;;) {
        if (hi - lo == 1) return hi;
        int mid = (lo + hi) / 2;
        if (after(q, &p[mid], k1, k2, tol)) lo = mid; else hi = mid;
    }
}

static void reverse(DsPt *p, int a, int b) { for (; a < b; a++, b--) { DsPt t = p[a]; p[a] = p[b]; p[b] = t; } }   /* FUN_180076340 */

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
            const DsPt *a = &p[prev_end];
            double ds = sqrt((p[start].x - a->x) * (p[start].x - a->x) + (p[start].y - a->y) * (p[start].y - a->y) + (p[start].z - a->z) * (p[start].z - a->z));
            double de = sqrt((p[end].x - a->x) * (p[end].x - a->x) + (p[end].y - a->y) * (p[end].y - a->y) + (p[end].z - a->z) * (p[end].z - a->z));
            if (de < ds) reverse(p, start, end);
        }
        prev_end = end; start = i;
    }
}

int drill_sort_2d(DsPt *p, int n, int method, double tol) {
    int move, row;
    if (!axes(method, &move, &row)) return -1;
    /* FUN_180077970: point i (1..n-1) moves to its place among 0..i-1 (FUN_18006db40 with K1 = ROW, K2 = MOVE; FUN_180071520) */
    for (int i = 1; i < n; i++) {
        int pos = insert_pos(p, i - 1, &p[i], row, move, tol);
        if (pos < i) { DsPt q = p[i]; memmove(&p[pos + 1], &p[pos], (size_t)(i - pos) * sizeof *p); p[pos] = q; }
    }
    if ((method >= 5 && method <= 8) || (method >= 13 && method <= 16)) zigzag(p, n, row, tol);   /* FUN_180076d20: zig methods */
    return 0;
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
