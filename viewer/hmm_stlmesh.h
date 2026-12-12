/* hmm_stlmesh.h - how mchmm.dll's Database Loader (plan 0x1421) turns an ASCII STL into the triangles its weave drops the tool on
 * (formats/area_mill.md 11.37). "dis" = objdump -d of mchmm.dll; Ghidra DecompAt dumps of the functions named (ghidra_hmm, scratch, not kept).
 *
 *  1. The text (FUN_180456540 -> FUN_180456b90 -> FUN_180456ce0 "solid" -> FUN_180456e10 "facet [normal n n n] outer loop" -> FUN_180457010
 *     "vertex x y z", the normal read and dropped): each number by FUN_180110480 (hsm_num) - McHmm's own parser, NOT strtod: the integer and the
 *     fraction digits each summed as doubles (d = digit + d * 10), the fraction divided by FUN_1802e6740 (10^n: the table at 18074b9b0 for
 *     -10..20 - read from the DLL, each the correctly rounded power - else square-and-multiply, 1 / x for n < 0), both negated by a leading '-',
 *     added (int + frac), then times 10^e after an exponent mark (CSTLRecordPtr vftable slot 3 = 1800d83a0: 'D' 'E' 'd' 'e'; FUN_180110330 the
 *     integer exponent). So "2.75674" reads 2.7567399999999997 (strtod: 2.7567400000000002).
 *  2. FUN_1804e7360 (one CTessRawSurface per solid; at most 0x177000 vertex records = 512000 triangles per chunk) -> FUN_1804e7ad0:
 *     the vertex records (x, y, z, record index) sorted (FUN_1804e99b0 = MSVC std::sort, x then y then z, FUN_1800082c0 = exact ==) and welded
 *     (a record equal to the previous one in all three takes its vertex); per triangle the sorted index triple (FUN_18013b7b0), status 0
 *     (degenerate: two indices equal) else 2; the triangles sorted by the triple (FUN_1804e9af0, std::sort) and each one equal to its
 *     predecessor marked 1 (duplicate); the edges (v0 v1), (v1 v2), (v2 v0) of the status-2 triangles as (lo, hi, triangle, lo-first ? 0 : 1)
 *     sorted by (lo, hi) (FUN_18047a0a0, std::sort) and paired: the first two of a run are neighbours (first free of 3 slots each, with
 *     "same direction" = the flags equal), the rest status 6 (non-manifold, "Non combinatoric edge found!!!"); the orientation, triangle by
 *     triangle in file order: an unvisited one (status 2) becomes 3 (kept) and its neighbours go on a stack (LIFO); a popped one takes 3 / 4
 *     (flipped) / 5 (mixed) from its visited neighbours and pushes its own; then every status 3 triangle as (v0 v1 v2) and every 4 as
 *     (v0 v2 v1) through the strip / fan encoder FUN_18005e080 / FUN_18005e150 / FUN_18005e5a0, and every 5 / 6 with three new vertices
 *     (copies) after them.
 *  3. The encoder's stream (the index | type << 24: 1 triangles, 2 strip, 3 fan) is what the weave reads: FUN_1801fcfe0 (decomp/hst3d_boxset.c
 *     l.13774) decodes it - type 1 every third index (i-2 i-1 i), strip (i-2 i-1 i) at odd counts and (i-1 i-2 i) at even, fan (first i-1 i) -
 *     and FUN_180208330's parallel_for (lambda FUN_18021dd50, one thread under the harness: in order) calls FUN_1801295b0 per triangle.
 * So the weave sees McHmm's triangles in McHmm's order and vertex order; with the covered test of FUN_180130b40 the order decides which of two
 * touching triangles records an interval end (11.37). The std::sort port (hsm_sort) is MSVC's (dis 18047a0a0: introsort, ideal = n, ideal / 2 +
 * ideal / 4 per level, 32-element insertion sort FUN_18047ab60, ninther above 40 FUN_18047a820 / med3 FUN_18047aca0, partition FUN_18047a1e0,
 * heap FUN_18047a900 / 18047aab0) - unstable, so it decides which duplicate survives and which non-manifold triangles become 6.
 * Checked against the DLL (tools/tests/stlmesh_oracle.sh: HMM_TRACE=1801295b0:v, every triangle the weave gets): 7 Area Clearance models and
 * random meshes with flips, shuffles, degenerates, duplicates, fins and Moebius strips - identical (11.37).
 * NOT DECODED (refused, hsm_read returns -1): binary STL (FUN_180456440 / FUN_180457340), several solids in one file, more than 512000 triangles. */
#ifndef HMM_STLMESH_H
#define HMM_STLMESH_H
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

/* FUN_1802e6740 */
static double hsm_pow10(int n) {
    if (n < -0x133) return 0.0;
    if ((unsigned)(n + 10) < 0x1f) { static const double t[31] = { 1e-10, 1e-9, 1e-8, 1e-7, 1e-6, 1e-5, 1e-4, 1e-3, 1e-2, 1e-1, 1e0, 1e1, 1e2, 1e3,
        1e4, 1e5, 1e6, 1e7, 1e8, 1e9, 1e10, 1e11, 1e12, 1e13, 1e14, 1e15, 1e16, 1e17, 1e18, 1e19, 1e20 }; return t[n + 10]; }   /* DAT_18074b9b0 */
    double d = 10.0, r = 1.0; unsigned u = n < 0 ? (unsigned)-n : (unsigned)n;
    for (;;) { if (u & 1) r = r * d; u >>= 1; if (!u) break; d = d * d; }
    return n < 0 ? 1.0 / r : r;
}
/* FUN_180110480 on one token (ends at NUL / tab / LF / CR / space: CSTLRecordPtr slot 2 = 1804561c0); 0 = not a number */
static int hsm_num(const char *s, double *out) {
    double d = 0.0, f = 0.0; int sg = 0, i = 0;
    #define HSM_END(c) ((c) == 0 || (c) == '\t' || (c) == '\n' || (c) == '\r' || (c) == ' ')
    #define HSM_EXP(c) ((c) == 'D' || (c) == 'E' || (c) == 'd' || (c) == 'e')
    for (; !HSM_END(s[i]); i++) {
        char c = s[i];
        if (isdigit((unsigned char)c)) d = (double)(c - '0') + d * 10.0;
        else if (c == '-' && sg == 0 && d == 0.0) sg = -1;
        else if (c == '+' && sg == 0 && d == 0.0) sg = 1;
        else if (c == '.' || HSM_EXP(c)) break;
        else return 0;
    }
    if (sg == -1) d = -d;
    if (s[i] == '.') {
        int n = 0;
        for (i++; !HSM_END(s[i]); i++) { if (!isdigit((unsigned char)s[i])) { if (!HSM_EXP(s[i])) return 0; break; } n++; f = (double)(s[i] - '0') + f * 10.0; }
        f = f / hsm_pow10(n);
    }
    if (sg == -1) f = -f;
    f = d + f;
    if (HSM_EXP(s[i])) {   /* FUN_180110330 */
        int e = 0, es = 0;
        for (i++; !HSM_END(s[i]); i++) {
            char c = s[i];
            if (isdigit((unsigned char)c)) e = e * 10 - '0' + c;
            else if (c == '-' && e == 0 && es == 0) es = -1;
            else if (c == '+' && e == 0 && es == 0) es = 1;
            else return 0;
        }
        if (es == -1) e = -e;
        f = hsm_pow10(e) * f;
    }
    #undef HSM_END
    #undef HSM_EXP
    *out = f; return 1;
}
/* the ASCII STL as the loader reads it: soup = 9 doubles per triangle in file order. 1 ok, 0 unreadable, -1 NOT DECODED (binary, several solids, too big) */
static int hsm_read(const char *path, double **soup, int *nt) {
    FILE *fi = fopen(path, "r"); if (!fi) return 0;
    char ln[1024]; int nv = 0, cap = 0, solids = 0, first = 1, rc = 1; double *t = NULL;
    while (fgets(ln, sizeof ln, fi)) {
        char *p = ln; while (*p == ' ' || *p == '\t') p++;
        if (first) { first = 0; if (strncmp(p, "solid", 5)) { rc = -1; break; } }
        if (!strncmp(p, "solid", 5)) { if (++solids > 1) { rc = -1; break; } continue; }
        if (strncmp(p, "vertex", 6)) continue;
        p += 6; double v[3];
        for (int k = 0; k < 3; k++) { while (*p == ' ' || *p == '\t') p++; if (!hsm_num(p, &v[k])) { rc = 0; break; } while (*p && *p != ' ' && *p != '\t' && *p != '\n' && *p != '\r') p++; }
        if (!rc) break;
        if (nv == cap) { cap = cap ? 2 * cap : 768; t = realloc(t, sizeof(double) * 3 * cap); }
        memcpy(t + 3 * nv, v, sizeof v); nv++;
    }
    fclose(fi);
    if (rc == 1 && (nv < 3 || nv % 3)) rc = 0;
    if (rc == 1 && nv > 0x177000) rc = -1;   /* FUN_1804e7360's chunks: NOT DECODED */
    if (rc != 1) { free(t); return rc; }
    *soup = t; *nt = nv / 3; return 1;
}

/* the .raw model (FUN_1801b4b80's text, mcmill.dll: "Surface n" then "x y z x y z x y z" per triangle): the Database Loader reads it as file type 7
   (FUN_1803470b0 -> FUN_180454cd0 / FUN_180454e70; their bodies NOT read). DLL oracle (area_mill.md 11.38): one FUN_1804e7ad0 per Surface block, the
   blocks reach the weave in file order, and the numbers read as hsm_num (a %f file where hsm_num and strtod differ in 28 values: hsm_num matches).
   soup as hsm_read, ns blocks, block k = triangles [st[k], st[k + 1]). 1 ok, 0 unreadable, -1 more than 512000 triangles in a block */
static int hsm_read_raw(const char *path, double **soup, int *nt, int **st, int *ns) {
    FILE *fi = fopen(path, "r"); if (!fi) return 0;
    char ln[1024]; int nv = 0, cap = 0, n = 0, cs = 0, rc = 1; double *t = NULL; int *b = NULL;
    while (fgets(ln, sizeof ln, fi)) {
        char *p = ln; while (*p == ' ' || *p == '\t') p++;
        if (!strncmp(p, "Surface", 7)) { if (n + 2 > cs) { cs = cs ? 2 * cs : 16; b = realloc(b, sizeof(int) * cs); } b[n++] = nv / 3; continue; }
        double v[9]; int k = 0;
        for (; k < 9; k++) { while (*p == ' ' || *p == '\t') p++; if (!*p || *p == '\n' || *p == '\r') break; if (!hsm_num(p, &v[k])) { rc = 0; break; } while (*p && *p != ' ' && *p != '\t' && *p != '\n' && *p != '\r') p++; }
        if (!rc) break;
        if (k == 0) continue;
        if (k != 9 || !n) { rc = 0; break; }
        if (nv + 3 > cap) { cap = cap ? 2 * cap : 768; t = realloc(t, sizeof(double) * 3 * cap); }
        memcpy(t + 3 * nv, v, sizeof v); nv += 3;
    }
    fclose(fi);
    if (rc == 1 && !n) rc = 0;
    if (rc == 1) { b[n] = nv / 3; for (int k = 0; k < n; k++) if (3 * (b[k + 1] - b[k]) > 0x177000) rc = -1; }
    if (rc != 1) { free(t); free(b); return rc; }
    *soup = t; *nt = nv / 3; *st = b; *ns = n; return 1;
}

/* MSVC std::sort (see the head comment), on n elements of sz bytes */
typedef int (*HsmLt)(const void *, const void *);
typedef struct { char *a; size_t sz; HsmLt lt; char tmp[64], val[64]; } HsmS;
#define HSM_E(S, i) ((S)->a + (size_t)(i) * (S)->sz)
static void hsm_swp(HsmS *S, long i, long j) { memcpy(S->tmp, HSM_E(S, i), S->sz); memcpy(HSM_E(S, i), HSM_E(S, j), S->sz); memcpy(HSM_E(S, j), S->tmp, S->sz); }
static int hsm_lt(HsmS *S, long i, long j) { return S->lt(HSM_E(S, i), HSM_E(S, j)); }
static void hsm_med3(HsmS *S, long i, long j, long k) {   /* FUN_18047aca0 */
    if (hsm_lt(S, j, i)) hsm_swp(S, i, j);
    if (hsm_lt(S, k, j)) { hsm_swp(S, j, k); if (hsm_lt(S, j, i)) hsm_swp(S, i, j); }
}
static void hsm_part(HsmS *S, long f, long l, long *m0, long *m1) {   /* FUN_18047a1e0 + FUN_18047a820 */
    long m = f + (l - f) / 2, n = l - 1 - f;
    if (n < 0x29) hsm_med3(S, f, m, l - 1);
    else { long st = (n + 1) >> 3; hsm_med3(S, f, f + st, f + 2 * st); hsm_med3(S, m - st, m, m + st); hsm_med3(S, l - 1 - 2 * st, l - 1 - st, l - 1); hsm_med3(S, f + st, m, l - 1 - st); }
    long pf = m, pl = pf + 1;
    while (f < pf && !hsm_lt(S, pf - 1, pf) && !hsm_lt(S, pf, pf - 1)) pf--;
    while (pl < l && !hsm_lt(S, pl, pf) && !hsm_lt(S, pf, pl)) pl++;
    long gf = pl, gl = pf;
    for (;;) {
        for (; gf < l; gf++) {
            if (hsm_lt(S, pf, gf)) continue;
            if (hsm_lt(S, gf, pf)) break;
            if (pl != gf) hsm_swp(S, pl, gf);
            pl++;
        }
        for (; f < gl; gl--) {
            if (hsm_lt(S, gl - 1, pf)) continue;
            if (hsm_lt(S, pf, gl - 1)) break;
            if (--pf != gl - 1) hsm_swp(S, pf, gl - 1);
        }
        if (gl == f && gf == l) { *m0 = pf; *m1 = pl; return; }
        if (gl == f) { if (pl != gf) hsm_swp(S, pf, pl); pl++; hsm_swp(S, pf, gf); pf++; gf++; }
        else if (gf == l) { if (--gl != --pf) hsm_swp(S, gl, pf); hsm_swp(S, pf, --pl); }
        else hsm_swp(S, gf++, --gl);
    }
}
static void hsm_isort(HsmS *S, long f, long l) {   /* FUN_18047ab60 */
    for (long nx = f + 1; nx < l; nx++) {
        memcpy(S->val, HSM_E(S, nx), S->sz);
        if (S->lt(S->val, HSM_E(S, f))) { memmove(HSM_E(S, f + 1), HSM_E(S, f), (size_t)(nx - f) * S->sz); memcpy(HSM_E(S, f), S->val, S->sz); }
        else { long h = nx; while (S->lt(S->val, HSM_E(S, h - 1))) { memcpy(HSM_E(S, h), HSM_E(S, h - 1), S->sz); h--; } memcpy(HSM_E(S, h), S->val, S->sz); }
    }
}
static void hsm_adjust(HsmS *S, long f, long hole, long bot, const char *v) {   /* FUN_18047a900's sift + push (FUN_18047ad40) */
    long top = hole, i = 2 * hole + 2;
    while (i < bot) { if (hsm_lt(S, f + i, f + i - 1)) i--; memcpy(HSM_E(S, f + hole), HSM_E(S, f + i), S->sz); hole = i; i = 2 * i + 2; }
    if (i == bot) { memcpy(HSM_E(S, f + hole), HSM_E(S, f + bot - 1), S->sz); hole = bot - 1; }
    while (top < hole) { long p = (hole - 1) / 2; if (!S->lt(HSM_E(S, f + p), v)) break; memcpy(HSM_E(S, f + hole), HSM_E(S, f + p), S->sz); hole = p; }
    memcpy(HSM_E(S, f + hole), v, S->sz);
}
static void hsm_hsort(HsmS *S, long f, long l) {   /* FUN_18047a900 + FUN_18047aab0 */
    char v[64]; long n = l - f;
    for (long h = n / 2 - 1; h >= 0; h--) { memcpy(v, HSM_E(S, f + h), S->sz); hsm_adjust(S, f, h, n, v); }
    for (; l - f > 1; l--) { memcpy(v, HSM_E(S, l - 1), S->sz); memcpy(HSM_E(S, l - 1), HSM_E(S, f), S->sz); hsm_adjust(S, f, 0, l - 1 - f, v); }
}
static void hsm_sort1(HsmS *S, long f, long l, long ideal) {   /* FUN_18047a0a0 */
    for (;;) {
        long n = l - f;
        if (n < 0x21) { if (n > 1) hsm_isort(S, f, l); return; }
        if (ideal < 1) { hsm_hsort(S, f, l); return; }
        long m0, m1; hsm_part(S, f, l, &m0, &m1);
        ideal = ideal / 2 + (ideal / 2) / 2;
        if (m0 - f < l - m1) { hsm_sort1(S, f, m0, ideal); f = m1; }
        else { hsm_sort1(S, m1, l, ideal); l = m0; }
    }
}
static void hsm_sort(void *a, long n, size_t sz, HsmLt lt) { HsmS S; S.a = a; S.sz = sz; S.lt = lt; hsm_sort1(&S, 0, n, n); }
#undef HSM_E

typedef struct { double x, y, z; int i; } HsmRec;
typedef struct { int v[3], s[3], st, nb[3]; char fl[3]; } HsmTri;
typedef struct { long lo, hi, t; char f; } HsmEdge;
static int hsm_lt_rec(const void *a, const void *b) { const HsmRec *p = a, *q = b;   /* FUN_1804eaa00 */
    return p->x < q->x || (p->x == q->x && (p->y < q->y || (p->y == q->y && p->z < q->z))); }
static _Thread_local const HsmTri *hsm_tt;
static int hsm_lt_tri(const void *a, const void *b) { const int *p = hsm_tt[*(const int *)a].s, *q = hsm_tt[*(const int *)b].s;   /* FUN_1804eaf50 */
    return p[0] < q[0] || (p[0] == q[0] && (p[1] < q[1] || (p[1] == q[1] && p[2] < q[2]))); }
static int hsm_lt_edge(const void *a, const void *b) { const HsmEdge *p = a, *q = b;   /* FUN_18047ab60 */
    return (unsigned long)p->lo < (unsigned long)q->lo || (p->lo == q->lo && (unsigned long)p->hi < (unsigned long)q->hi); }

/* the encoder FUN_18005e150 / 18005e080 / 18005e5a0: state +0x24, parity +0x28, "try the flipped orders" +0x20 = 1 (FUN_1804e7ad0) */
typedef struct { unsigned *out; int no, co; unsigned *v; int n, cv; int st, par; } HsmEnc;
static void hsm_push(unsigned **a, int *n, int *c, unsigned x) { if (*n == *c) { *c = *c ? 2 * *c : 64; *a = realloc(*a, sizeof(unsigned) * *c); } (*a)[(*n)++] = x; }
static void hsm_ins(HsmEnc *E, int at, unsigned x) { hsm_push(&E->v, &E->n, &E->cv, 0); memmove(E->v + at + 1, E->v + at, sizeof(unsigned) * (E->n - 1 - at)); E->v[at] = x; }
static int hsm_e150(HsmEnc *E, unsigned p2, unsigned p3, unsigned p4) {
    unsigned r10 = E->par ? p3 : p2, r11 = E->par ? p2 : p3, r20 = p4, *v = E->v, t; int n = E->n;
    switch (E->st) {
    case 0: hsm_push(&E->v, &E->n, &E->cv, r10); hsm_push(&E->v, &E->n, &E->cv, r11); hsm_push(&E->v, &E->n, &E->cv, r20); E->st = 1; return 1;
    case 1:
        if (v[0] == r11 && v[1] == r10) { hsm_ins(E, 1, r20); E->st = 2; return 1; }
        if (v[1] == r11 && v[2] == r10) { t = v[0]; v[0] = v[1]; v[1] = v[2]; v[2] = t; hsm_ins(E, 1, r20); E->st = 2; return 1; }
        if (v[2] == r11 && v[0] == r10) { hsm_push(&E->v, &E->n, &E->cv, r20); E->st = 2; return 1; }
        return 0;
    case 2:
        if (v[0] == r11 && v[1] == r10) { hsm_ins(E, 1, r20); E->st = 3; return 1; }
        if (v[1] == r11 && v[2] == r10) { t = v[0]; v[0] = v[2]; v[2] = t; t = v[1]; v[1] = v[3]; v[3] = t; hsm_push(&E->v, &E->n, &E->cv, r20); E->st = 3; return 1; }
        if (v[2] == r11 && v[3] == r10) { t = v[0]; v[0] = v[2]; v[2] = t; t = v[1]; v[1] = v[3]; v[3] = t; hsm_ins(E, 1, r20); E->st = 3; return 1; }
        if (v[3] == r11 && v[0] == r10) { hsm_push(&E->v, &E->n, &E->cv, r20); E->st = 3; return 1; }
        return 0;
    case 3:
        if (v[0] == r11 && v[1] == r10) { hsm_ins(E, 1, r20); E->st = 4; return 1; }
        if (v[1] == r11 && v[2] == r10) { hsm_ins(E, 3, v[0]); E->v[0] = p4; E->st = 5; E->par = !E->par; return 1; }
        if (v[3] == r11 && v[4] == r10) { hsm_ins(E, 3, v[0]); memmove(E->v, E->v + 1, sizeof(unsigned) * (E->n - 1)); E->n--; hsm_push(&E->v, &E->n, &E->cv, r20); E->st = 5; return 1; }
        if (v[4] == r11 && v[0] == r10) { hsm_push(&E->v, &E->n, &E->cv, r20); E->st = 4; return 1; }
        return 0;
    case 4:
        if (v[0] == r11 && v[1] == r10) { hsm_ins(E, 1, r20); return 1; }
        if (v[n - 1] == r11 && v[0] == r10) { hsm_push(&E->v, &E->n, &E->cv, r20); return 1; }
        return 0;
    case 5: {
        if (v[0] == r11 && v[1] == r10) { hsm_ins(E, 0, r20); E->par = !E->par; return 1; }
        int dx = n - 1, r8 = n - 2; if ((n - 1) & 1) { dx = n - 2; r8 = n - 1; }
        if (v[r8] == r11 && v[dx] == r10) { hsm_push(&E->v, &E->n, &E->cv, r20); return 1; }
        return 0; }
    }
    return 0;
}
static void hsm_flush(HsmEnc *E) {   /* FUN_18005e5a0 */
    unsigned *v = E->v; int n = E->n;
    #define HSM_O(x) hsm_push(&E->out, &E->no, &E->co, (x))
    if (E->st == 1) { HSM_O(v[0] | 0x1000000u); HSM_O(v[1]); HSM_O(v[2]); }
    else if (E->st >= 2 && E->st <= 4) { HSM_O(v[0] | 0x3000000u); for (int k = 1; k < n; k++) HSM_O(v[k]); }
    else if (E->st == 5) {
        if (!E->par) { HSM_O(v[0] | 0x2000000u); for (int k = 1; k < n; k++) HSM_O(v[k]); }
        else {
            if (!(n & 1)) { HSM_O(v[0] | 0x1000000u); HSM_O(v[2]); HSM_O(v[1]); HSM_O(v[1] | 0x2000000u); for (int k = 2; k < n; k++) HSM_O(v[k]); }
            else { HSM_O(v[n - 1] | 0x2000000u); for (int k = n - 2; k >= 0; k--) HSM_O(v[k]); }
            E->par = 0;
        }
    }
    #undef HSM_O
    E->n = 0; E->st = 0;
}
static void hsm_add(HsmEnc *E, unsigned a, unsigned b, unsigned c) {   /* FUN_18005e080 */
    if (hsm_e150(E, a, b, c) || hsm_e150(E, b, c, a) || hsm_e150(E, c, a, b)) return;
    if (hsm_e150(E, b, a, c) || hsm_e150(E, c, b, a) || hsm_e150(E, a, c, b)) return;
    hsm_flush(E); hsm_e150(E, a, b, c);
}

static void hsm_build(const double *soup, int nt, double **out, int *nout);
/* every Surface block of a .raw built on its own (hsm_read_raw), the triangles concatenated in block order */
static void hsm_build_raw(const double *soup, const int *st, int ns, double **out, int *nout) {
    double *o = NULL; int no = 0;
    for (int k = 0; k < ns; k++) { double *q; int nq; hsm_build(soup + 9 * st[k], st[k + 1] - st[k], &q, &nq);
        o = realloc(o, sizeof(double) * 9 * (no + nq + 1)); memcpy(o + 9 * no, q, sizeof(double) * 9 * nq); no += nq; free(q); }
    *out = o ? o : malloc(sizeof(double) * 9); *nout = no;
}
/* soup (nt triangles, file order) -> *out (*nout triangles, 9 doubles each) as FUN_1801fcfe0 hands them to FUN_1801295b0 */
static void hsm_build(const double *soup, int nt, double **out, int *nout) {
    int nr = 3 * nt, nV = 0, capV = 3 * nt + 16;
    HsmRec *R = malloc(sizeof(HsmRec) * (nr ? nr : 1));
    for (int i = 0; i < nr; i++) { R[i].x = soup[3 * i]; R[i].y = soup[3 * i + 1]; R[i].z = soup[3 * i + 2]; R[i].i = i; }
    hsm_sort(R, nr, sizeof(HsmRec), hsm_lt_rec);
    double *V = malloc(sizeof(double) * 3 * capV); int *vi = malloc(sizeof(int) * (nr ? nr : 1));
    for (int k = 0; k < nr; k++) {
        if (k == 0 || !(R[k - 1].x == R[k].x) || !(R[k - 1].y == R[k].y) || !(R[k - 1].z == R[k].z)) { V[3 * nV] = R[k].x; V[3 * nV + 1] = R[k].y; V[3 * nV + 2] = R[k].z; nV++; }
        vi[R[k].i] = nV - 1;
    }
    size_t ntz = nt > 0 ? (size_t)nt : 1;
    HsmTri *T = calloc(ntz, sizeof(HsmTri)); int *P = malloc(sizeof(int) * ntz);
    for (int t = 0; t < nt; t++) {
        HsmTri *q = &T[t]; for (int k = 0; k < 3; k++) { q->v[k] = vi[3 * t + k]; q->s[k] = q->v[k]; q->nb[k] = -1; }
        for (int a = 1; a < 3; a++) for (int b = a; b > 0 && q->s[b] < q->s[b - 1]; b--) { int x = q->s[b]; q->s[b] = q->s[b - 1]; q->s[b - 1] = x; }   /* FUN_18013b7b0 on 3 */
        q->st = (q->v[0] == q->v[1] || q->v[0] == q->v[2] || q->v[1] == q->v[2]) ? 0 : 2;
        P[t] = t;
    }
    hsm_tt = T; hsm_sort(P, nt, sizeof(int), hsm_lt_tri); hsm_tt = NULL;
    for (int i = 1; i < nt; i++) if (!memcmp(T[P[i - 1]].s, T[P[i]].s, sizeof(int) * 3)) T[P[i]].st = 1;
    HsmEdge *E = malloc(sizeof(HsmEdge) * (nr ? nr : 1)); int ne = 0;
    for (int t = 0; t < nt; t++) if (T[t].st == 2) for (int k = 0; k < 3; k++) {
        long p = T[t].v[k], q = T[t].v[(k + 1) % 3];
        E[ne].t = t; if (p < q) { E[ne].lo = p; E[ne].hi = q; E[ne].f = 0; } else { E[ne].lo = q; E[ne].hi = p; E[ne].f = 1; } ne++; }
    hsm_sort(E, ne, sizeof(HsmEdge), hsm_lt_edge);
    for (int i = 0; i < ne - 1; ) {
        if (E[i].lo == E[i + 1].lo && E[i].hi == E[i + 1].hi) {
            char same = E[i].f == E[i + 1].f;
            for (int s = 0; s < 2; s++) { HsmTri *q = &T[E[i + s].t]; for (int k = 0; k < 3; k++) if (q->nb[k] == -1) { q->nb[k] = (int)E[i + 1 - s].t; q->fl[k] = same; break; } }
            int i0 = i; i += 2;
            while (i < ne && E[i].lo == E[i0].lo && E[i].hi == E[i0].hi) { T[E[i].t].st = 6; i++; }   /* "Non combinatoric edge found!!!" */
        } else i++;
    }
    int *stk = malloc(sizeof(int) * (3 * nt + 3)); int ns;
    for (int t = 0; t < nt; t++) {
        if (T[t].st != 2) continue;
        T[t].st = 3; ns = 0;
        for (int k = 0; k < 3; k++) if (T[t].nb[k] != -1 && T[T[t].nb[k]].st == 2) stk[ns++] = T[t].nb[k];
        while (ns) {
            HsmTri *u = &T[stk[--ns]]; if (u->st != 2) continue;
            unsigned m = 0;
            for (int k = 0; k < 3; k++) { if (u->nb[k] == -1) continue; int s = T[u->nb[k]].st;
                if (s == 3) m |= u->fl[k] ? 1u : 0x10u; else if (s == 4) m |= u->fl[k] ? 0x10u : 1u; }
            u->st = m == 0x10 ? 3 : m == 1 ? 4 : 5;
            for (int k = 0; k < 3; k++) if (u->nb[k] != -1 && T[u->nb[k]].st == 2) stk[ns++] = u->nb[k];
        }
    }
    HsmEnc En; memset(&En, 0, sizeof En);
    for (int t = 0; t < nt; t++) { if (T[t].st == 3) hsm_add(&En, T[t].v[0], T[t].v[1], T[t].v[2]); else if (T[t].st == 4) hsm_add(&En, T[t].v[0], T[t].v[2], T[t].v[1]); }
    for (int t = 0; t < nt; t++) if (T[t].st == 5 || T[t].st == 6) {
        if (nV + 3 > capV) { capV = 2 * capV + 3; V = realloc(V, sizeof(double) * 3 * capV); }
        for (int k = 0; k < 3; k++) memcpy(V + 3 * (nV + k), V + 3 * T[t].v[k], sizeof(double) * 3);
        hsm_add(&En, nV, nV + 1, nV + 2); nV += 3;
    }
    hsm_flush(&En);
    /* FUN_1801fcfe0: the stream as triangles */
    double *o = malloc(sizeof(double) * 9 * (nt ? nt : 1)); int no = 0, cap = nt ? nt : 1;
    unsigned tag = 0, cnt = 0, first = 0, pp = 0, p = 0;
    for (int k = 0; k < En.no; k++) {
        unsigned w = En.out[k], x = w & 0xffffffu, tri[3]; int has = 0;
        if (w & 0xff000000u) { tag = w & 0xff000000u; cnt = 0; }
        if (cnt == 0) first = x;
        cnt++;
        if (tag == 0x1000000u || tag == 0x4000000u) { if (cnt % 3 == 0) { tri[0] = pp; tri[1] = p; tri[2] = x; has = 1; } }
        else if (tag == 0x2000000u) { if (cnt > 2) { if (cnt & 1) { tri[0] = pp; tri[1] = p; } else { tri[0] = p; tri[1] = pp; } tri[2] = x; has = 1; } }
        else if (tag == 0x3000000u) { if (cnt > 2) { tri[0] = first; tri[1] = p; tri[2] = x; has = 1; } }
        if (has) { if (no == cap) { cap *= 2; o = realloc(o, sizeof(double) * 9 * cap); } for (int j = 0; j < 3; j++) memcpy(o + 9 * no + 3 * j, V + 3 * tri[j], sizeof(double) * 3); no++; }
        pp = p; p = x;
    }
    free(R); free(V); free(vi); free(T); free(P); free(E); free(stk); free(En.out); free(En.v);
    *out = o; *nout = no;
}
#endif
