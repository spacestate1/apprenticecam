/* mx_curve5ax_pipe - mcmultiax.dll's shared classic multiaxis pipeline FUN_180045ff0 @180045ff0 (mx l.43264-43770) for the branch
 * decoded here (formats/mx_curve5ax.md 9): one pass of one chain, no surfaces (the gouge passes FUN_18001b2e0 / FUN_1800170e0 are not
 * reached), 5-axis output, the old-style links of FUN_180040b70 with the safety zone, the reference points and the closed-curve lead off.
 * Every other op setting is refused (NOT DECODED) by mx_c5_pipe, naming the field and the function that reads it.
 * Checked against the DLL itself: tools/peloader --c5full runs FUN_180054440 + FUN_180045ff0 and prints FUN_180045ff0's input and every
 * wr_five_axis record; tools/tests/mx_curve5ax_test.sh "pipe" runs this port on the DLL's input and compares the records bit for bit.
 * Citations: "mx l.N" = ~/mastercam-re/work/mx/dump/mcmultiax_all.c line N. Op offsets "op +X" (record offset = X + 0x68). */
#include "mx_curve5ax.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static double rdd(const uint8_t *r, uint32_t off) { double v; memcpy(&v, r + off, 8); return v; }
static int32_t rd32(const uint8_t *r, uint32_t off) { int32_t v; memcpy(&v, r + off, 4); return v; }
static int16_t rd16(const uint8_t *r, uint32_t off) { int16_t v; memcpy(&v, r + off, 2); return v; }
#define OP(o) ((uint32_t)(o) + 0x68u)

/* the BnciRec fields used (0x228 bytes, type 0xb): +0x18 tip, +0x30 axis point, +0x48 feed, +0x50 code, +0x52 kind / flags, +0x58 u */
typedef struct { MxC5Rec r; int prev, next, alive; } Node;
typedef struct { Node *v; int n, cap, head; } List;

static int push(List *L, const MxC5Rec *r) {
    if (L->n == L->cap) { int c = L->cap ? 2 * L->cap : 256; Node *v = realloc(L->v, sizeof *v * (size_t)c); if (!v) return -1; L->v = v; L->cap = c; }
    Node *e = &L->v[L->n]; e->r = *r; e->prev = e->next = -1; e->alive = 1;
    return L->n++;
}
static void link_after(List *L, int at, int k) {   /* FUN_18001e210 (mx l.18294): the copy goes after (+0x218) */
    int nx = L->v[at].next; L->v[k].prev = at; L->v[k].next = nx; L->v[at].next = k; if (nx >= 0) L->v[nx].prev = k;
}
static void link_before(List *L, int at, int k) {  /* FUN_18001f330: the copy goes before (+0x220) */
    int pv = L->v[at].prev; L->v[k].next = at; L->v[k].prev = pv; L->v[at].prev = k; if (pv >= 0) L->v[pv].next = k; else L->head = k;
}
static void unlink_rec(List *L, int k) {           /* FUN_18001e600 (mx l.18507-18534) */
    int pv = L->v[k].prev, nx = L->v[k].next;
    if (pv >= 0) L->v[pv].next = nx; else L->head = nx;
    if (nx >= 0) L->v[nx].prev = pv;
    L->v[k].alive = 0;
}

/* FUN_18001ede0: a coordinate within tol of 0 -> 0 (in place) */
static void snap0(double p[3], double tol) { for (int k = 0; k < 3; k++) if (fabs(p[k] - 0.0) < fabs(tol)) p[k] = 0.0; }
/* pt_equal (mccore @180018c90): |dx|, |dy|, |dz| < tol */
static int pt_eq(const double a[3], const double b[3], double tol) {
    return fabs(a[0] - b[0]) < tol && fabs(a[1] - b[1]) < tol && fabs(a[2] - b[2]) < tol;
}

/* FUN_18001e020 (mx l.18233-18291, after) / FUN_18001f140 (mx l.19005-19060, before): a copy of rec at, code / feed set, moved by d along
   mode 1 = unit(u, +0x58: sqrt(x x + y y + z z)) or mode 2 = unit(axis point - tip: sqrt(y y + x x + z z)); tip and axis point moved */
static int offset_copy(List *L, int at, int after, double d, int mode, int code, double feed) {
    MxC5Rec r = L->v[at].r; double n[3];
    if (mode == 1) {
        double x = r.u[0], y = r.u[1], z = r.u[2], l = sqrt(x * x + y * y + z * z);
        if (l == 0.0) n[0] = n[1] = n[2] = 0.0; else { n[0] = x / l; n[1] = y / l; n[2] = z / l; }
    } else {
        double y = r.axp[1] - r.tip[1], x = r.axp[0] - r.tip[0], z = r.axp[2] - r.tip[2], l = sqrt(y * y + x * x + z * z);
        if (l == 0.0) n[0] = n[1] = n[2] = 0.0; else { n[0] = x / l; n[1] = y / l; n[2] = z / l; }
    }
    r.code = code; r.feed = feed;
    for (int k = 0; k < 3; k++) { r.tip[k] = n[k] * d + r.tip[k]; r.axp[k] = n[k] * d + r.axp[k]; }
    r.kind = 0;   /* the callers: +0x52 = 0 (mx l.39830 / l.39842 / l.39950 / l.39969) */
    int k = push(L, &r); if (k < 0) return -1;
    if (after) link_after(L, at, k); else link_before(L, at, k);
    return k;
}

int mx_c5_pipe(const uint8_t *rec, uint32_t n, const MxC5Pts *pts, double tol, MxC5Recs *out, char *err, int errn) {
    memset(out, 0, sizeof *out);
    if (!rec || n < MX_C5_REC_MIN) { snprintf(err, (size_t)errn, "not a 2017 Multiaxis Curve record"); return 0; }
    if (rd16(rec, OP(4)) != MX_C5_OPCODE) { snprintf(err, (size_t)errn, "opcode %d (op +4) is not 0x1d", rd16(rec, OP(4))); return 0; }
    /* the settings the decoded branch needs; each other value takes code NOT DECODED here */
    static const struct { uint32_t off; int sz; const char *why; } gate[] = {
        { 0x136c, 2, "op +0x136c (FUN_180045ff0 l.43467-43535: the surface gouge passes)" },
        { 0x1398, 1, "op +0x1398 (FUN_180045ff0 l.43433: FUN_1800439f0)" },
        { 0x13b0, 1, "op +0x13b0 (FUN_180045ff0 l.43433: FUN_1800439f0)" },
        { 0x13c8, 1, "op +0x13c8 (FUN_180045ff0 l.43433: FUN_1800439f0)" },
        { 0x13e0, 4, "op +0x13e0 (FUN_1800377f0 l.34035 -> FUN_180037c80 param_9: FUN_18003ba90 limits)" },
        { 0x13e9, 1, "op +0x13e9 (FUN_180045ff0 l.43512: FUN_180044710 / FUN_18000cfc0)" },
        { 0x14d0, 1, "op +0x14d0 (FUN_180045ff0 l.43503-43511 -> FUN_180043f40 l.43686)" },
        { 0x1374, 1, "op +0x1374 (FUN_180045aa0 -> the second output list, l.43725-43748)" },
        { 0x14a8, 1, "op +0x14a8 (FUN_1800404b0 l.39309-39322: the closed-curve lead)" },
        { 0x14e8, 1, "op +0x14e8 (GetSafetyZone @180025b60: the safety zone, adjust2safezone l.28880-28884 / FUN_180021f50)" },
        { 0x150, 1, "op +0x150 (checkrefpt l.29118-29128: the approach reference point)" },
        { 0x292, 1, "op +0x292 (checkrefpt: the retract reference point)" },
        { 0x888, 1, "op +0x888 (FUN_180040b70 l.39807: the new-style links FUN_180009020)" },
        { 0x2b1, 1, "op +0x2b1 (FUN_180040b70 l.39772 / l.39883 / l.39906)" },
    };
    for (size_t g = 0; g < sizeof gate / sizeof gate[0]; g++) {
        int v = gate[g].sz == 1 ? rec[OP(gate[g].off)] : gate[g].sz == 2 ? rd16(rec, OP(gate[g].off)) : rd32(rec, OP(gate[g].off));
        if (v) { snprintf(err, (size_t)errn, "%s = %d: NOT DECODED", gate[g].why, v); return 0; }
    }
    if (rd32(rec, OP(0x12f8)) != MX_C5_OUT_5AX) { snprintf(err, (size_t)errn, "output format op +0x12f8 = %d: only 5-axis decoded (FUN_180037c80 4-axis branch / FUN_1800195f0 NOT DECODED)", rd32(rec, OP(0x12f8))); return 0; }
    if (!rec[OP(0x11d1)]) { snprintf(err, (size_t)errn, "op +0x11d1 = 0 (FUN_180045ff0 l.43690-43716: tip moved by op +0x2f0): NOT DECODED"); return 0; }
    double clr = rdd(rec, OP(0x108)), retr = rdd(rec, OP(0x118)), fp = rdd(rec, OP(0x128));
    int clr_on = rec[OP(0x111)], retr_on = rec[OP(0x121)], inc141 = rec[OP(0x141)];
    if (!inc141) {
        snprintf(err, (size_t)errn, "links: op +0x141 = 0 (FUN_180040b70 l.39941-39943 / l.39974-40033: the retract without it) NOT DECODED");
        return 0;
    }
    if (!pts || pts->n < 2) { snprintf(err, (size_t)errn, "fewer than 2 points"); return 0; }
    double feed = rdd(rec, OP(0x310)), plunge = rdd(rec, OP(0x318));   /* init_feedrate / plunge_rate (mccore make_tool_shape: tool block op +0x2e0 + 0x30 / + 0x38) */
    double ddup = rdd(rec, OP(0x1328));                                 /* FUN_18001feb0 (mx l.19527-19529): opcode 0x1d -> op +0x1328 */

    List L = { 0 }; L.head = -1;
    /* FUN_180045e20 (mx l.43181-43261), one segment [0, n): code 12 first, 22, 32 at the segment end (= the last point); a tip pt_equal to
       the previous kept one is left out unless the segment end or a 12 is pending. FUN_180018370 (mx l.14130-14208): tip and axis point
       snapped (FUN_18001ede0, in place, so the next comparison uses the snapped tip), u = (axp - tip) / sqrt(x x + y y + z z) */
    int code = 12, last = -1, first = 1; double prev[3] = { 0, 0, 0 };
    for (int i = 0; i < pts->n; i++) {
        double tip[3], axp[3]; memcpy(tip, pts->p[i].tip, 24); memcpy(axp, pts->p[i].axp, 24);
        int segend = i == pts->n - 1;
        if (first || !pt_eq(prev, tip, tol) || segend || code == 12) {
            if (segend) code = 32;
            snap0(tip, tol); snap0(axp, tol);
            MxC5Rec r = { 0 }; r.code = code; r.kind = 0; r.feed = feed;
            memcpy(r.tip, tip, 24); memcpy(r.axp, axp, 24);
            double x = axp[0] - tip[0], y = axp[1] - tip[1], z = axp[2] - tip[2], l = sqrt(x * x + y * y + z * z);
            if (l == 0.0) r.u[0] = r.u[1] = r.u[2] = 0.0; else { r.u[0] = x / l; r.u[1] = y / l; r.u[2] = z / l; }
            int k = push(&L, &r); if (k < 0) { free(L.v); snprintf(err, (size_t)errn, "out of memory"); return 0; }
            if (last >= 0) link_after(&L, last, k); else L.head = k;
            last = k; code = segend ? 12 : 22;
        }
        memcpy(prev, tip, 24); first = 0;
    }
    /* FUN_180019720(list, pts, 5, 0) (mx l.14905-15134): a 1x record alone or followed by a 1x one is removed (l.14945-14983; not reached
       on one pass: refused); then a record whose tip and axis point are both closer than op +0x1328 to the previous kept one: a 3x after a
       2x / 1x gives the previous its code and kind (l.15106-15113), a 1x is kept, any other is removed (l.15116-15118) */
    {
        int h = L.head;
        if (L.v[h].next < 0 || L.v[L.v[h].next].r.code / 10 == 1) { free(L.v); snprintf(err, (size_t)errn, "FUN_180019720 l.14945-14983 (a lone / repeated 1x record): NOT DECODED"); return 0; }
        int pv = h;
        for (int k = L.v[h].next; k >= 0;) {
            int nx = L.v[k].next; const MxC5Rec *a = &L.v[k].r, *b = &L.v[pv].r;
            double dt = sqrt((a->tip[1] - b->tip[1]) * (a->tip[1] - b->tip[1]) + (a->tip[0] - b->tip[0]) * (a->tip[0] - b->tip[0]) + (a->tip[2] - b->tip[2]) * (a->tip[2] - b->tip[2]));
            double da = sqrt((a->axp[1] - b->axp[1]) * (a->axp[1] - b->axp[1]) + (a->axp[0] - b->axp[0]) * (a->axp[0] - b->axp[0]) + (a->axp[2] - b->axp[2]) * (a->axp[2] - b->axp[2]));
            if (ddup <= dt || ddup <= da) { pv = k; k = nx; continue; }
            int s2 = a->code / 10, s1 = b->code / 10;
            if ((s1 == 2 || (s1 == 1 && s2 == 3)) && s2 == 3) { L.v[pv].r.code = a->code; L.v[pv].r.kind = a->kind; unlink_rec(&L, k); }
            else if (s2 == 1) pv = k;
            else unlink_rec(&L, k);
            k = nx;
        }
    }
    /* FUN_1800377f0(list, out == 2, op +0x1378, NULL, n, 0, 1) (mx l.43428, l.34033-34043: opcode 0x1d -> param_9 = op +0x13e0 = 0,
       param_10 = param_11 = 0) -> FUN_180037c80 per record with param_4 = 1, param_5 = 1 (5-axis): v = axp - tip, n = v / sqrt(y y + x x + z z)
       (l.34506-34517), n again by FUN_180005ca0 (l.34985), then axp = |axp - tip| (sqrt(x x + y y + z z)) x n + tip (l.34996-35021); tip
       and u unchanged. (The +0x1f0 sums of FUN_18003b3d0 are not used on this branch.) */
    for (int k = L.head; k >= 0; k = L.v[k].next) {
        MxC5Rec *r = &L.v[k].r;
        double x = r->axp[0] - r->tip[0], y = r->axp[1] - r->tip[1], z = r->axp[2] - r->tip[2], n1[3], s = sqrt(y * y + x * x + z * z);
        if (s == 0.0) n1[0] = n1[1] = n1[2] = 0.0; else { n1[0] = x / s; n1[1] = y / s; n1[2] = z / s; }
        double s2 = sqrt(n1[0] * n1[0] + n1[1] * n1[1] + n1[2] * n1[2]);
        if (s2 != 0.0) { n1[0] /= s2; n1[1] /= s2; n1[2] /= s2; } else n1[0] = n1[1] = n1[2] = 0.0;
        double len = sqrt(x * x + y * y + z * z);
        for (int q = 0; q < 3; q++) r->axp[q] = len * n1[q] + r->tip[q];
    }
    /* FUN_180040b70 (mx l.39577-40413) with param_3..param_11 = 0,0,1,0,0,1,1,1,1 (FUN_180045ff0 l.43643), op +0x888 = 0; clearance
       op +0x108 (on: op +0x111), retract op +0x118 (on: op +0x121), feed plane fp = op +0x128; copies made by FUN_18001f140 (before) /
       FUN_18001e020 (after), feed -2 (rapid), kind 0.
       The first output 1x record c1 (l.39801-39893), link code 1x + 30 (l.39805):
         |fp| <= tol (l.39809-39826): clearance on -> a copy before c1 at clr along axp - tip (l.39811); retract on -> a copy before the
           first one at retr (l.39819), which is "p2"; else p2 = c1;
         |fp| > tol (l.39829-39853): p2 = a copy before c1 at fp along u (l.39829); then before p2 a copy at clr - fp (clearance on,
           l.39845) / retr - fp (retract on, l.39839) along axp - tip; neither: a copy after p2 at 0 along u (l.39835);
         p2 kind |= 0x4000 (l.39856); c1 kind |= 1 (l.39877); c1 feed = op +0x318 (plunge, l.39879) when a link was added
         (bVar20: set at l.39816 / l.39853, not on the l.39835 path).
       The last 3x record c3 with output (l.39782-39787, l.39897-40033), link code 3x + 20 (l.39917): kind = 2 (l.39918); with op +0x141
       set (l.39941-39943): |fp| > 0 -> a copy after c3 at fp along u (l.39947), its kind 0; then after the last one a copy at clr - fp
       (clearance on, l.39963) / retr - fp (retract on, l.39959) along axp - tip (l.39966); the record after c3 (or c3 itself when fp = 0)
       kind |= 0x8000 (l.39955 pBVar24, l.40032).
       adjust2safezone (l.28880-28884) / checkrefpt (l.29118-29128) / FUN_180021f50: nothing with the safety zone (op +0x14e8) and the
       reference points (op +0x150 / +0x292) off. */
    {
        int c1 = L.head, c3 = -1;
        for (int k = L.head; k >= 0; k = L.v[k].next) if (L.v[k].r.code >= 30) c3 = k;
        if (L.v[c1].r.code / 10 != 1 || c3 < 0) { free(L.v); snprintf(err, (size_t)errn, "no 1x / 3x record"); return 0; }
        int lc1 = L.v[c1].r.code + 30, lc3 = L.v[c3].r.code + 20, p2 = c1, linked = 0, bad = 0;
        if (fabs(fp) <= tol) {
            int cur = c1;
            if (clr_on) { cur = offset_copy(&L, c1, 0, clr, 2, lc1, -2.0); linked = 1; bad |= cur < 0; }
            if (retr_on && !bad) { p2 = offset_copy(&L, cur, 0, retr, 2, lc1, -2.0); linked = 1; bad |= p2 < 0; }
        } else {
            p2 = offset_copy(&L, c1, 0, fp, 1, lc1, -2.0); bad |= p2 < 0;
            if (!bad) {
                if (clr_on) { bad |= offset_copy(&L, p2, 0, clr - fp, 2, lc1, -2.0) < 0; linked = 1; }
                else if (retr_on) { bad |= offset_copy(&L, p2, 0, retr - fp, 2, lc1, -2.0) < 0; linked = 1; }
                else bad |= offset_copy(&L, p2, 1, 0.0, 1, lc1, -2.0) < 0;
            }
        }
        if (!bad) {
            L.v[p2].r.kind = (int16_t)(L.v[p2].r.kind | 0x4000);
            L.v[c1].r.kind |= 1;
            if (linked) L.v[c1].r.feed = plunge;
            L.v[c3].r.kind = 2;
            int cur = c3; double d39 = 0.0;
            if (0.0 <= fabs(fp) && fabs(fp) != 0.0) { cur = offset_copy(&L, c3, 1, fp, 1, lc3, -2.0); d39 = fp; bad |= cur < 0; }
            if (!bad) {
                int pb = cur;
                if (clr_on) bad |= offset_copy(&L, cur, 1, clr - d39, 2, lc3, -2.0) < 0;
                else if (retr_on) bad |= offset_copy(&L, cur, 1, retr - d39, 2, lc3, -2.0) < 0;
                L.v[pb].r.kind = (int16_t)(L.v[pb].r.kind | 0x8000);
            }
        }
        if (bad) { free(L.v); snprintf(err, (size_t)errn, "out of memory"); return 0; }
    }
    /* FUN_1800185d0 / FUN_18001ed40: every record with output on (+0x208 > 0: all here) written in order (wr_five_axis) */
    for (int k = L.head; k >= 0; k = L.v[k].next) out->n++;
    out->r = malloc(sizeof *out->r * (size_t)(out->n ? out->n : 1));
    if (!out->r) { free(L.v); out->n = 0; snprintf(err, (size_t)errn, "out of memory"); return 0; }
    int j = 0; for (int k = L.head; k >= 0; k = L.v[k].next) out->r[j++] = L.v[k].r;
    free(L.v);
    return 1;
}
void mx_c5_recs_free(MxC5Recs *o) { free(o->r); o->r = NULL; o->n = 0; }
