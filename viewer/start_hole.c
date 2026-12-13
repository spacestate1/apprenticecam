/* start_hole - mccore bnci_create_zfeed_arcs @1801303f0 (Start Hole's arc walk), ported line by line from its Ghidra decompile
 * (DumpDecomp of ~/mastercam-re/ghidra_core mccore, "bnci_create_zfeed_arcs" depth 2; the call arguments read from its disassembly,
 * objdump 0x180130b94-0x180130bb8 and 0x180130e83-0x180130ea9). Cited as [Z l.N] = line N of that function's listing as dumped
 * (formats/ops_2d_misc.md 3.5 has the walk in words). Helpers: bnci_find_line @1801324c0, FUN_1801327c0 (the previous line),
 * FUN_18013a970 (a move at the previous move's X Y), FUN_18013a8a0 / FUN_18013a8d0 (gcode classes), bnci_get_pt @1800865c0, op_is_drill
 * @1800c5e80, op_is_mill @1800c6150, op_is_router @1800c6fe0. Not ported, not needed for the arcs: op_to_wpt (record [3..5], world
 * coordinates, never read again), the progress dialog, the colour-4 selection (set_clr_sel_bits / store_ent's mask: the caller's). */
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "start_hole.h"

#define RS 0x370
static int16_t gh(const uint8_t *r, int o) { int16_t v; memcpy(&v, r + o, 2); return v; }
static int32_t gi(const uint8_t *r, int o) { int32_t v; memcpy(&v, r + o, 4); return v; }
static double gd(const uint8_t *r, int o) { double v; memcpy(&v, r + o, 8); return v; }
#define L(i) (nci + (size_t)(i) * RS)

uint8_t *sh_section_records(const uint8_t *sec, size_t len, int *n) {
    *n = 0; if (len < 4 || gh(sec, 2) != -2) return NULL;
    size_t p = 2u + (size_t)(sec[0] | sec[1] << 8); int cap = 64; uint8_t *a = malloc((size_t)cap * RS);
    while (p + 2 <= len) {
        uint16_t sz = (uint16_t)(sec[p] | sec[p + 1] << 8); if (!sz || p + 2 + sz > len) break;
        int16_t g = gh(sec + p + 2, 0);
        if (g == -3) break;
        if (g != 1018 && g != 1019) {                     /* p9 = 1: no subprogram records (bnci_read_section, as nci_reverse.c) */
            if (*n == cap) { cap *= 2; a = realloc(a, (size_t)cap * RS); }
            memset(a + (size_t)*n * RS, 0, RS); memcpy(a + (size_t)*n * RS, sec + p + 2, sz < RS ? sz : RS); (*n)++; }
        p += 2u + sz;
    }
    return a;
}

static int op_is_drill(int16_t c) { return ((uint16_t)c < 0x3a && (0x380000010000004ull >> (c & 0x3f) & 1)) || c == 0x132; }   /* @1800c5e80 */
static int op_is_mill(int16_t c) {                       /* @1800c6150, with op_is_mw_multiax @1800c67c0: (c - 0x1b8) < 0x28 */
    return !((uint16_t)c > 0x39 && (uint16_t)(c - 100) > 100 && c != 0x1a0) || (uint16_t)(c - 0x1b8) < 0x28; }
static int op_is_router(int16_t c) { return c == 0x132; }
/* bnci_find_line(nci, n, from, gcode, p5 = 0, BACK) @1801324c0 */
static int find_line(const uint8_t *nci, int n, int from, int g, int back) {
    if (from < 0) return -1;
    if (!back) { for (int i = from; i < n; i++) if (gh(L(i), 0) == g) return i; return -1; }
    for (int i = from; i >= 0; i--) if (gh(L(i), 0) == g) return i;
    return -1;
}
static int skip_g(int16_t g) { unsigned u = (unsigned)(g - 0x3ed); return u < 0x33 && (0x400000020000full >> u & 1); }   /* FUN_18013a8a0: 1005-1008, 1022, 1055 */
static int motion_g(int16_t g) {                         /* FUN_18013a8d0 */
    switch (g) { case 0: case 1: case 2: case 3: case 0xb: case 0x14: case 0x15: case 0x16: case 0x17: case 0x1e: case 0x1f: case 0x20: case 0x21:
    case 0x51: case 0x52: case 0x53: case 100: return 1; }
    return 0;
}
/* FUN_1801327c0(nci, n, i, from, motion, &idx, copy): the last line before I (down to FROM) not of skip_g, a motion line with MOTION */
static int prev_line(const uint8_t *nci, int n, int i, int from, int motion) {
    if (i == 0) return -1;
    if (n < i) i = n;
    for (i--; i >= from; i--) { int16_t g = gh(L(i), 0); if (!skip_g(g) && (!motion || motion_g(g))) return i; if (i == 0) return -1; }
    return -1;
}
/* bnci_get_pt @1800865c0 (GetProdEnableBits() & 0x10 = 0) */
static int get_pt(const uint8_t *r, double p[3]) {
    int16_t g = gh(r, 0); int o;
    switch (g) {
    case 0x3ea: o = 0x50; break;
    case 0: case 1: case 2: case 3: case 0x14: case 0x15: case 0x1e: case 0x1f: case 0x51: case 100: o = 0x20; break;
    case 0xb: case 0x53: case 0x3eb: o = 0x18; break;
    case 0x16: case 0x17: case 0x20: case 0x21: p[0] = gd(r, 0x20); p[1] = gd(r, 0x28); p[2] = gd(r, 0x40); return 1;
    case 0x3f5: o = 0x38; break;
    case 0x3f8: o = 0x28; break;
    default: return 0;
    }
    p[0] = gd(r, o); p[1] = gd(r, o + 8); p[2] = gd(r, o + 16); return 1;
}
/* FUN_18013a970(nci, n, i, &up, &z, &found): 1 = line I is a move (gcode 0 / 1) at the X Y of the line before it (< tol; UP = that line
   lower), or a gcode 100; FOUND = there is a line before it */
static int same_xy(const uint8_t *nci, int n, int i, double tol, int *up, int *found) {
    *found = 0; *up = 0;
    if (n <= i) return 0;
    int pv = prev_line(nci, n, i, 0, 0);
    if (pv < 0) return 0;
    *found = 1;
    int16_t g = gh(L(i), 0);
    if (i != 0 && g >= 0) {
        if (g < 2) { double c[3], q[3];
            if (get_pt(L(i), c) && get_pt(L(pv), q) && sqrt((q[1] - c[1]) * (q[1] - c[1]) + (q[0] - c[0]) * (q[0] - c[0]) + 0.0) < tol) { *up = q[2] < c[2]; return 1; } }
        else if (g == 100) return 1;
    }
    return 0;
}

typedef struct { double d[16]; int16_t view; uint8_t del, pair, raise, retrec, pad[2]; } Rec;   /* 0x88 bytes: +0x80 view, +0x82 .. +0x85 */
_Static_assert(sizeof(Rec) == 0x88, "Rec");

int sh_zfeed_arcs(const ShOp *ops, int nops, int mode, double extra_r, double extra_dep, double tol, const ShViews *vw, ShArc **out) {
    *out = NULL;
    int made = 0, acap = 0;                              /* local_2f04 */
    int view = 0; unsigned opc = 0xffffffffu;           /* local_2f3c[0], local_2f08 [Z l.149-150]: kept from op to op */
    double orgv[3] = { 0, 0, 0 }, cur[3] = { 0, 0, 0 }, clr[3] = { 0, 0, 0 }, ret[3] = { 0, 0, 0 }, pt[3] = { 0, 0, 0 }, dia = 0;   /* l.151-169 */
    Rec *R = NULL; int cap = 0, cnt = 0, nrec = 0;      /* local_2e98, local_2f20, local_2f38, local_2f10 */
    for (int oi = 0; oi < nops; oi++) {
        const ShOp *o = &ops[oi];
        if (o->missing) continue;
        if (!op_is_mill((int16_t)o->opcode) && !op_is_router((int16_t)o->opcode)) continue;   /* l.200-204 */
        if (o->dirty) continue;                          /* op +0x94 l.205 */
        if (o->fail) return made;                        /* bnci_read_section not ok: l.210-223 */
        if (!o->nci) continue;
        const uint8_t *nci = o->nci; int n = o->n;
        int pass = 0, pid = 0, clr_abs = 0, ret_abs = 0;  /* local_2f44, local_2f1c, local_2f3f, local_2f34 (l.226-229) */
        if (!o->clr_inc && o->clr_on) { clr_abs = 1; clr[2] = orgv[2] + o->clr; } else clr[2] = 1e38;   /* l.230-240 */
        if (!o->ret_inc) { ret_abs = 1; ret[2] = orgv[2] + o->ret; } else ret[2] = 1e38;                 /* l.241-251 */
        int blk = 0, tc = 0;                             /* local_2f3e, local_2f40 */
        int wi = nrec;                                   /* pdVar14 = local_2f10 * 0x88 (l.257) */
        for (int i = 0; i < n; i++) {
            int16_t g = gh(L(i), 0);
            if (g == 0x410) { blk = 1; continue; }       /* 1040 .. 1041: left out (l.263-270) */
            if (g == 0x411) blk = 0; else if (blk) continue;
            int go = 0;
            if (g == 0x3f3 || !tc) {                     /* l.271-273, l.331 */
                if (g == 0x3f3) tc = 0;
                if ((uint16_t)(g - 1000) < 3) {          /* a tool change line (l.274-327) */
                    tc = 1;
                    int k = find_line(nci, n, i, 0x3f8, 1);
                    uint16_t u = k < 0 ? (uint16_t)o->opcode : (uint16_t)gh(L(k), 0x1e);
                    opc = u;
                    if (u != 0xffff) {
                        view = 1;
                        k = find_line(nci, n, i, 0x3f6, 1);
                        double m[9]; if (k < 0) memcpy(m, o->m, sizeof m); else for (int j = 0; j < 9; j++) m[j] = gd(L(k), 0x18 + 8 * j);
                        view = vw->find_view(vw->u, m);
                        k = find_line(nci, n, i, 0x3f5, 1);
                        if (k < 0) vw->w2v(vw->u, o->org, view, orgv);
                        else { for (int j = 0; j < 3; j++) orgv[j] = gd(L(k), 0x38 + 8 * j); }   /* (view_to_world of it: the world origin, not read) */
                        k = find_line(nci, n, i, 0x4e24, 1);
                        dia = k < 0 ? o->dia : gd(L(k), 0x28);
                        if (tol <= dia) go = 1;
                    }
                }
            } else go = 1;
            if (!go) continue;
            /* LAB_180130ad9 (l.332-457) */
            if (g == 0x3f8) { opc = (uint16_t)gh(L(i), 0x1e); if (pid != gi(L(i), 0x18)) { pass = 0; pid = gi(L(i), 0x18); } }
            if (op_is_drill((int16_t)opc)) continue;
            if (pass == 0 && (uint16_t)(g - 1000) < 3) {   /* the clearance point: the tool change line's X Y (l.342-353) */
                pass = 1;
                if (!clr_abs) clr[2] = gd(L(i), 0x60);
                cur[0] = gd(L(i), 0x50); cur[1] = gd(L(i), 0x58); cur[2] = clr[2];
                clr[2] += orgv[2]; clr[1] = gd(L(i), 0x58) + orgv[1]; clr[0] = gd(L(i), 0x50) + orgv[0];
            }
            int up, found, hit = same_xy(nci, n, i, tol, &up, &found);
            if (!found || !hit) continue;
            if (!up) {
                double x = ret[0], y = ret[1];
                if (pass == 1 && g == 0) {               /* a rapid down before the first plunge of the pass: the retract (l.359-385) */
                    if (get_pt(L(i), pt)) {
                        cur[2] = pt[2] + orgv[2]; cur[1] = pt[1] + orgv[1]; cur[0] = pt[0] + orgv[0];
                        x = cur[0]; y = cur[1];
                        if (!ret_abs) { x = ret[0]; y = ret[1];
                            if (cur[2] < ret[2]) { ret[0] = cur[0]; ret[1] = cur[1]; ret[2] = cur[2]; x = ret[0]; y = ret[1]; } }
                    }
                }
                ret[1] = y; ret[0] = x;
                if (g == 1) {                            /* a feed plunge: one record (l.386-439) */
                    pass++; cnt++; nrec++;
                    if (cap <= cnt) { cap += 50; R = realloc(R, (size_t)cap * sizeof *R); memset(R + cap - 50, 0, 50 * sizeof *R); }
                    Rec *r = &R[wi];
                    r->d[0] = gd(L(i), 0x20) + orgv[0]; r->d[1] = gd(L(i), 0x28) + orgv[1]; r->d[2] = gd(L(i), 0x30) + orgv[2];
                    r->d[6] = r->d[0]; r->d[7] = r->d[1]; r->d[8] = r->d[2];
                    r->d[15] = dia * 0.5 + extra_r; r->view = (int16_t)view;
                    int pv = prev_line(nci, n, i, 0, 1);
                    if (pv >= 0) { double q[3]; if (get_pt(L(pv), q)) memcpy(&r->d[6], q, sizeof q); }   /* the feed's start, as stored (no origin) */
                    if (fabs(tol) <= fabs(clr[2] - 1e38)) { r->d[9] = clr[0]; r->d[10] = clr[1]; r->d[11] = clr[2]; }
                    if (fabs(tol) <= fabs(ret[2] - 1e38)) { r->d[12] = ret[0]; r->d[13] = ret[1]; r->d[14] = ret[2]; }
                    wi++;
                }
            } else if (!clr_abs) {                       /* a move up: the highest one is the clearance (l.441-454) */
                if (get_pt(L(i), pt)) {
                    cur[2] = pt[2] + orgv[2]; cur[1] = pt[1] + orgv[1]; cur[0] = pt[0] + orgv[0];
                    if (clr[2] < cur[2]) clr[2] = cur[2]; }
            }
        }
        if (!R) continue;
        /* pass 2 (l.469-577): a record with a retract Z gets a copy at that Z, unless another record is at its place / view / radius */
        int n0 = cnt, ap = nrec;
        for (int i = 0; i < n0; i++) {
            if (!(fabs(tol) <= fabs(R[i].d[14] - 1e38))) continue;
            int skip = 0;
            for (int j = 0; j < n0 && !skip; j++) {
                if (j == i) continue;
                double d = sqrt((R[j].d[0] - R[i].d[0]) * (R[j].d[0] - R[i].d[0]) + (R[j].d[1] - R[i].d[1]) * (R[j].d[1] - R[i].d[1]));
                if (d < tol && R[j].view == R[i].view && fabs(R[j].d[15] - R[i].d[15]) < fabs(tol)) skip = 1;   /* (its z test l.498-500 ends true either way) */
            }
            if (skip) continue;
            cnt++; nrec++;
            if (cap <= cnt) { cap += 50; R = realloc(R, (size_t)cap * sizeof *R); memset(R + cap - 50, 0, 50 * sizeof *R); }
            R[ap] = R[i]; R[ap].d[2] = R[i].d[14]; R[ap].retrec = 1; ap++;
        }
        /* pass 3 (l.578-781): records of one place / view / radius */
        for (int i = 0; i < cnt; i++) {
            Rec *lo = NULL, *hi = NULL;
            for (int j = 0; j < nrec; j++) {
                if (i == j || R[j].del || R[j].pair || !(fabs(R[i].d[15] - R[j].d[15]) < fabs(tol))) continue;
                if (R[i].view != R[j].view) continue;
                double d = sqrt((R[j].d[0] - R[i].d[0]) * (R[j].d[0] - R[i].d[0]) + (R[j].d[1] - R[i].d[1]) * (R[j].d[1] - R[i].d[1]));
                if (tol <= d) continue;
                if (mode == 0) { if (R[i].d[2] <= R[j].d[2]) R[j].del = 1; else R[i].del = 1; }
                else if (mode == 1) { if (R[j].d[2] <= R[i].d[2]) R[j].del = 1; else R[i].del = 1; }
                else if (mode == 2) { lo = R[i].d[2] <= R[j].d[2] ? &R[i] : &R[j]; hi = R[j].d[2] <= R[i].d[2] ? &R[i] : &R[j]; }
            }
            if (hi && lo) {
                lo->pair = 1; hi->pair = 1;
                for (int k = 0; k < nrec; k++) {
                    Rec *r = &R[k];
                    if (r->del) continue;
                    if (r == hi) hi->raise = 1;
                    else if (r == lo) { if (!lo->retrec) lo->d[2] += extra_dep; }
                    else if (fabs(hi->d[15] - r->d[15]) < fabs(tol) && hi->view == r->view
                             && sqrt((r->d[1] - hi->d[1]) * (r->d[1] - hi->d[1]) + (r->d[0] - hi->d[0]) * (r->d[0] - hi->d[0])) <= tol) r->del = 1;
                }
            }
        }
        /* the arcs (l.785-823): full arcs, the raised one not below its feed start's Z; store_ent then ent +0x40 / +0x44 */
        for (int i = 0; i < cnt; i++) {
            Rec *r = &R[i]; if (r->del) continue;
            if (made == acap) { acap = acap ? acap * 2 : 16; *out = realloc(*out, (size_t)acap * sizeof **out); }
            ShArc *a = &(*out)[made++];
            a->c[0] = r->d[0]; a->c[1] = r->d[1]; a->c[2] = r->d[2]; a->r = r->d[15]; a->view = r->view;
            if (r->raise && a->c[2] < r->d[8]) a->c[2] = r->d[8];
            a->zclr = (float)r->d[11]; a->zret = (float)r->d[14];
        }
        free(R); R = NULL; cnt = 0; nrec = 0; cap = 0;   /* l.824-829 (local_2f20 = 0 at LAB_18013196e) */
    }
    return made;
}
