/* mx_rotary4 - Multiaxis Rotary 4-Axis (opcode 46): op parameters, NCI g 11 record, axial NCI writer; regeneration refused.
 * formats/mx_rotary4.md. Citation key: "ms l.N" = decomp/mcmsurf_all.c line N (main checkout, not in git); "mx" = mcmultiax.dll
 * (~/mastercam-re/work/mx/dump/mcmultiax_all.c); "core" = mccore.dll (~/mastercam-re/work/mx/dump/core_wr5ax.c). */
#include "mx_rotary4.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static double rd(const uint8_t *r, uint32_t o) { double v; memcpy(&v, r + o, 8); return v; }
static int r16(const uint8_t *r, uint32_t o) { int16_t v; memcpy(&v, r + o, 2); return v; }
static void wd(uint8_t *r, uint32_t o, double v) { memcpy(r + o, &v, 8); }
static void w16(uint8_t *r, uint32_t o, int v) { int16_t s = (int16_t)v; memcpy(r + o, &s, 2); }
#define OP 0x68   /* record = op + 0x68 */

int mx_r4_params(const uint8_t *rec, uint32_t n, MxR4Params *p, char *err, int errn) {
    memset(p, 0, sizeof *p);
    if (!rec || n < MX_R4_REC_MIN || r16(rec, OP + 4) != MX_R4_OPCODE) {
        snprintf(err, errn, "Rotary 4-Axis: not a 2017 op record of opcode 46 (record %u bytes)", n); return 0; }
    p->pattern = rec[OP + 0x139a] != 0;                 /* ms l.340342 (msurf_map), l.197751 (FUN_18012a960), l.199473 (FUN_18012e440) */
    p->through_pt = rec[OP + 0x1368];                   /* ms l.340327 msurf_prompt_st_pt */
    p->cut_method = r16(rec, OP + 0x136a);              /* ms l.340328 */
    p->climb_off = rec[OP + 0x136c];                    /* ms l.340331 rough_climb = (op +0x136c == 0) */
    p->angle_deg = rd(rec, OP + 0x1370);                /* ms l.340335 */
    p->damp_len = rd(rec, OP + 0x1378);                 /* ms l.340336 */
    p->rot_axis = r16(rec, OP + 0x1398);                /* ms l.197049 FUN_180129b40: FUN_18022c7e0(op +0x1398, Cplane) */
    p->step_deg = rd(rec, OP + 0x13a0);                 /* ms l.340352-340354 (axial only) */
    p->start_deg = rd(rec, OP + 0x13a8);
    p->sweep_deg = rd(rec, OP + 0x13b0);
    p->axis_len = rd(rec, OP + 0x13b8);                 /* ms l.460055-460057, l.460186; l.437292 */
    p->chord_dev = rd(rec, OP + 0x11d8) * 0.3;          /* ms l.340325 */
    p->comp_to_tip = rec[OP + 0x11d1];                  /* ms l.340016 */
    p->tool_dia = rd(rec, OP + 0x2e8); p->tool_r = rd(rec, OP + 0x2f0);
    p->clr = rd(rec, OP + 0x108); p->clr_on = rec[OP + 0x111];       /* FUN_1802cd040 ms l.462812-462830 */
    p->retr = rd(rec, OP + 0x118); p->retr_on = rec[OP + 0x121];
    p->fplane = rd(rec, OP + 0x128);
    p->rapid_retract = rec[OP + 0x141];
    p->feed = rd(rec, OP + 0x310); p->plunge = rd(rec, OP + 0x318); p->retract_feed = rd(rec, OP + 0x320);
    return 1;
}

/* wr_five_axis @1808ce0a0 (core l.200-215): sVar10 = 1 for codes 10..19, 2 for 30..39, else 0 (codes 20..29 included: the first test
   `9 < (ushort)(code - 10)` keeps 1 only for 10..19); +0x52 = 0 when param_6 == -1, sVar10 when param_6 == 0, else param_6. */
int mx_r4_kind(int code, int param6) {
    int s10 = 1;
    if ((uint16_t)(code - 10) > 9) s10 = (uint16_t)(code - 0x1e) < 10 ? 2 : 0;
    if (param6 == -1) return 0;
    return param6 != 0 ? param6 : s10;
}

/* bnci_wr_5ax @180090f40 (core l.3-85): memset 0x370, +0 = 11, +4 = cur_op, +0xc = FUN_18007bc90(..) (the record flag, not modelled
   here: stays 0), +0x18 tip, +0x30 axis point, +0x48 feed, +0x50 code, +0x52 kind, +0x58 axis vector. +0x10 / +0x14 (file offset /
   size) are bnci_write_to_disk's. */
void mx_r4_encode(const MxR4Move *m, int32_t opid, uint8_t rec[MX_R4_NCI_N]) {
    memset(rec, 0, MX_R4_NCI_N);
    w16(rec, 0, 11); memcpy(rec + 4, &opid, 4);
    for (int k = 0; k < 3; k++) { wd(rec, 0x18 + 8 * k, m->tip[k]); wd(rec, 0x30 + 8 * k, m->axp[k]); wd(rec, 0x58 + 8 * k, m->u[k]); }
    wd(rec, 0x48, m->feed); w16(rec, 0x50, m->code); w16(rec, 0x52, m->kind);
}
int mx_r4_decode(const uint8_t *rec, size_t n, MxR4Move *m) {
    uint8_t b[MX_R4_NCI_N]; memset(b, 0, sizeof b); memcpy(b, rec, n < sizeof b ? n : sizeof b);   /* bnci_read_from_disk zero-fills */
    if (r16(b, 0) != 11) return 0;
    for (int k = 0; k < 3; k++) { m->tip[k] = rd(b, 0x18 + 8 * k); m->axp[k] = rd(b, 0x30 + 8 * k); m->u[k] = rd(b, 0x58 + 8 * k); }
    m->feed = rd(b, 0x48); m->code = r16(b, 0x50); m->kind = r16(b, 0x52);
    return 1;
}

static int out_push(MxR4Out *o, const MxR4Move *m) {
    if (o->n == o->cap) { int c = o->cap ? 2 * o->cap : 256; MxR4Move *q = realloc(o->m, sizeof *q * (size_t)c); if (!q) return 0; o->m = q; o->cap = c; }
    o->m[o->n++] = *m; return 1;
}
void mx_r4_out_free(MxR4Out *o) { free(o->m); memset(o, 0, sizeof *o); }

/* FUN_18002dcd0 (ms l.~31700, also mx): v / |v|, zero vector when |v| == 0 */
static void unit(double v[3]) {
    double l = sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
    if (l == 0.0) { v[0] = v[1] = v[2] = 0.0; } else { v[0] = v[0] / l; v[1] = v[1] / l; v[2] = v[2] / l; }
}

/* wr_five_axis: Tplane = Top / no active origin only (world_to_view with view 1 is then the identity; core l.165-185) */
static int wr5(MxR4Out *o, const double tip[3], const double axp[3], double feed, int code, int param6, const double u[3]) {
    MxR4Move m; memcpy(m.tip, tip, sizeof m.tip); memcpy(m.axp, axp, sizeof m.axp); memcpy(m.u, u, sizeof m.u);
    m.feed = feed; m.code = code; m.kind = mx_r4_kind(code, param6);
    return out_push(o, &m);
}

/* FUN_1802cd040's held point (param_7: +0 valid, +1 first, +8 tip, +0x20 axis point, +0x38 feed, +0x40 code) */
typedef struct { int valid, first; double tip[3], axp[3], feed; int code; } Held;

/* FUN_1802cd040 @1802cd040 (ms l.462767-462985): writes the HELD point with its links; stores the new one unless FINAL. */
static int axial_wr(const MxR4Params *P, double tol, int *first, int final, const double tip[3], const double axp[3], double feed,
                    int code, Held *h, MxR4Out *o) {
    if (!h->valid) goto store;                                           /* l.462810-462813 (*param_9 = 1) */
    double u[3]; int have_u = 0;
#define DIR() do { if (!have_u) { for (int k_ = 0; k_ < 3; k_++) u[k_] = h->axp[k_] - h->tip[k_]; unit(u); have_u = 1; } } while (0)
    int s8 = h->code, p120 = -1, s126 = 0, s124 = 0, b3 = 0, b4 = 0, s7, s6;
    double f15 = h->feed;                                                /* uVar15/16 (l.462817) */
    int f14_neg2 = 1;                                                    /* uVar14 = 0xc0000000: -2.0 (l.462818) */
    double d4 = 0;                                                       /* uVar12/13 */
    double e8[3], d0[3], a0[3], b8[3];
    if ((uint16_t)(s8 - 0xb) < 2) {                                      /* l.462819: codes 11 / 12, the first point of a pass */
        p120 = 0;
        if (P->clr_on || P->retr_on) {
            double d = 0;
            if (!h->first) { if (!P->retr_on) p120 = -1; else d = P->retr; }
            else if (!P->clr_on) { if (P->retr_on) d = P->retr; }
            else d = P->clr;
            if (tol <= d && d != tol) {                                  /* l.462840: the clearance / retract rapid along the axis */
                DIR();
                for (int k = 0; k < 3; k++) { double t = u[k] * d; e8[k] = t + h->tip[k]; d0[k] = t + h->axp[k]; }
                if (!wr5(o, e8, d0, -2.0, s8 + 0x1e, 0, u)) return 0;
                s8 = h->code;
            }
        }
        double d9 = P->fplane;                                           /* l.462868: the feed plane rapid */
        if (tol <= fabs(d9) && fabs(d9) != tol && (P->retr_on || h->first)) {
            DIR();
            for (int k = 0; k < 3; k++) { double t = u[k] * d9; e8[k] = t + h->tip[k]; d0[k] = t + h->axp[k]; }
            if (!wr5(o, e8, d0, -2.0, s8 + 0x1e, 0, u)) return 0;
            s8 = h->code;
        }
        f15 = P->plunge;                                                 /* l.462897: op +0x318 */
    }
    s6 = s8;
    if (!final && (uint16_t)(s8 - 0x1f) > 1) {                           /* l.462901: not a last point (31 / 32) */
        s7 = s6; f14_neg2 = 0; s8 = s126;
    } else {
        double d9 = P->fplane;
        if (((!P->rapid_retract && P->retr_on) || final) && tol <= fabs(d9) && fabs(d9) != tol) {   /* l.462909: feed-plane exit point */
            DIR();
            s6 = s8 - 10; b3 = 1;
            for (int k = 0; k < 3; k++) { double t = u[k] * d9; e8[k] = t + h->tip[k]; d0[k] = t + h->axp[k]; }
            s126 = s8;
        }
        if (!P->clr_on && !P->retr_on) { s7 = s6; f14_neg2 = 0; s8 = s126; goto lab; }   /* l.462936 */
        b4 = 1; p120 = 0;
        if (!final) { if (!P->retr_on) { b4 = 0; p120 = -1; } else d4 = P->retr; }
        else if (!P->clr_on) { if (P->retr_on) d4 = P->retr; }
        else d4 = P->clr;
        DIR();
        s124 = s8 + 10; s7 = s8 - 10;                                     /* l.462962-462963 */
        for (int k = 0; k < 3; k++) { double t = u[k] * d4; a0[k] = t + h->tip[k]; b8[k] = t + h->axp[k]; }
        s6 = s8;                                                          /* uVar13 = uVar14 (still 0xc0000000) */
        if (!b3) { s7 = s6; s8 = s126; }                                 /* goto LAB_1802cd73c: uVar14 = uVar13 = 0xc0000000 */
    }
lab:
    DIR();
    if (!wr5(o, h->tip, h->axp, f15, s7, p120, u)) return 0;              /* l.462990 */
    if (b3 && !wr5(o, e8, d0, P->retract_feed, s8, 0, u)) return 0;       /* l.462996 op +0x320 */
    if (b4 && !wr5(o, a0, b8, f14_neg2 ? -2.0 : 0.0, s124, 0, u)) return 0;   /* l.463003-463010 */
#undef DIR
store:
    if (!final) {                                                         /* l.463014-463030 */
        h->valid = 1; h->first = *first; *first = 0;
        memcpy(h->tip, tip, sizeof h->tip); memcpy(h->axp, axp, sizeof h->axp); h->feed = feed; h->code = code;
    }
    return 1;
}

/* FUN_1802c7ca0 @1802c7ca0 (ms l.459965-460265) over a flow stream. */
int mx_r4_axial_write(const MxR4Params *P, int axial_flag, const MxR4Flow *F, int nf, double short_gap, double tol,
                      MxR4Out *o, char *err, int errn) {
    int param_1 = axial_flag ? 4 : 3;                    /* FUN_1802ca9d0 l.461653: (param_7 != 0) + 3 */
    double L = P->axis_len;
    if (L <= 0.001) L = P->tool_dia * 0.5;              /* l.460054-460058 (opcode 0x2e) */
    Held h; memset(&h, 0, sizeof h);
    int first = 1, b7 = 0, b5 = 0, code = 0, i = 0, ok = 1, mk = -100;
    double cur[3] = { 0, 0, 0 }, prev[3] = { 0, 0, 0 }, dirp[3] = { 0, 0, 0 };
#define RD(dst, mm_) (i < nf ? (memcpy((dst), F[i].p, 24), (mm_) = F[i].m, i++, 1) : 0)
    do {
        int b4 = 1;
        do {
            if (!RD(cur, mk)) { ok = 0; goto done; }
            switch (mk) {
            case -100: memcpy(cur, prev, sizeof cur); break;
            case -4: case 0: {
                code = param_1 == 3 ? 1 : param_1 == 4 ? 2 : 3;   /* l.460079-460088 */
                if (b4 || b7) code += 10;
                else {
                    int save = i, m2 = 0, rok; double nx[3], dummy[3];
                    rok = RD(dummy, m2);                       /* this point's direction point */
                    if (rok) rok = RD(nx, m2);                 /* the record after it */
                    if (rok && m2 == -1) {
                        /* the short-gap test l.460096-460151 (bVar5 = gap <= msurf_max_short_gap; msurf_max_short_gap for opcode 0x2e with
                           op +0x1220 set = msurf_slice_dist x pct, msurf_slice_dist not set by msurf_map's case 0x2e: NOT DECODED) */
                        snprintf(err, errn, "Rotary axial writer: a gap marker (-1) inside a pass - the short-gap test (FUN_1802c7ca0 l.460096-460151) is NOT PORTED");
                        return 0;
                    }
                    i = save;
                    if (!rok || (m2 != 0 && (m2 != -1 || !b5))) code += 0x1e; else code += 0x14;
                }
                if (!RD(dirp, mk)) { ok = 0; goto done; }       /* l.460160: the direction point (its marker drives the loop) */
                double u[3] = { dirp[0] - cur[0], dirp[1] - cur[1], dirp[2] - cur[2] }, axp[3];
                double l = sqrt(u[1] * u[1] + u[0] * u[0] + u[2] * u[2]);     /* l.460170-460185 (inline, not FUN_18002dcd0) */
                if (l == 0.0) u[0] = u[1] = u[2] = 0.0; else { u[0] /= l; u[1] /= l; u[2] /= l; }
                for (int k = 0; k < 3; k++) axp[k] = u[k] * L + cur[k];
                if (!axial_wr(P, tol, &first, 0, cur, axp, P->feed, code, &h, o)) { snprintf(err, errn, "out of memory"); return 0; }
                b7 = 0; b4 = 0;
                break; }
            case -3: b7 = 1; memcpy(cur, prev, sizeof cur); break;
            case -2: b4 = 1; b7 = 1; break;
            case -1: b7 = !b5; b5 = 0; break;
            }
            memcpy(prev, cur, sizeof prev);
        } while (ok && (mk == 0 || mk == -4 || mk == -3 || mk == -1));
    } while (mk > -100 && ok);
    {   /* l.460238-460254: the final flush with the last direction point */
        double u[3] = { dirp[0] - cur[0], dirp[1] - cur[1], dirp[2] - cur[2] }, axp[3];
        unit(u);
        for (int k = 0; k < 3; k++) axp[k] = u[k] * L + cur[k];
        if (!axial_wr(P, tol, &first, 1, cur, axp, P->feed, code, &h, o)) { snprintf(err, errn, "out of memory"); return 0; }
    }
done:
#undef RD
    (void)short_gap;
    return 1;
}

int mx_r4_regen(const uint8_t *rec, uint32_t n, char *err, int errn) {
    MxR4Params p;
    if (!mx_r4_params(rec, n, &p, err, errn)) return 0;
    if (p.pattern == MX_R4_AXIAL)
        snprintf(err, errn, "Rotary 4-Axis (axial cut): the cut points are NOT PORTED - mcmsurf FUN_1801296d0 -> FUN_1802c86a0 (XSurfPly.cpp, "
                 "the tmpmm2 machine model) -> flow.tmp; only the NCI writer after it is ported (formats/mx_rotary4.md)");
    else
        snprintf(err, errn, "Rotary 4-Axis (around): the cut points are NOT PORTED - mcmsurf FUN_1802a14e0 / FUN_1802a0710 (the classic "
                 "surface z-level engine) -> FUN_18035d150 rotary mapping%s (formats/mx_rotary4.md)",
                 p.damp_len > 0 ? ", dampening FUN_180336490" : p.through_pt ? ", through a point FUN_1802a0430" : "");
    return 0;
}
