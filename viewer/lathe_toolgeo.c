/* lathe_toolgeo.c - Mastercam 2017 lathe tool outline (insert + holder): Cnc::Tool::MakeLToolGeo 0x1801c1400 and
 * LATHETOOLCLASS::MakeGeo 0x180184c70 / DefineToolBoundary 0x18017ca50 (mclathe.dll). See lathe_toolgeo.h.
 * Sources: decomp/mclathe_all.c (mclathe), ~/mastercam-re/work/lathe/mdef/mdef_all.c (mcmachinedef: fillet_line_line_2d,
 * chamfer_ln_2d, reverse_lines, RotatePt, RThetaToXY, PtOnLine, p2Equal, V2ToV3, AllocBdryEntMemNormal), decomp/mccore_inters.c
 * (mccore l_ints, t_on_line, restrict_angle), decomp/mccore_lathecc.c (mccore l_offset, constr_ns_arc, constr_arc_new, Equal),
 * decomp/systypes_ints.c (systypes l_hv_ints), decomp/mdef_bdry_sys.c (systypes proj_pt_ln), decomp/mdef_bdry_core.c (mccore
 * arc_2d_to_3d). Every double literal is the decompile's (Ghidra prints the shortest round-trip form; the ones checked against the
 * dll's .rdata match, e.g. 1.570796326794896 = 0x3ff921fb54442d15, not pi / 2).
 *
 * The classes are kept as byte images with the decompile's offsets: LATHETOOLCLASS (Lt.m, this+8 = the LATHETOOL body),
 * GTBINSERTCLASS (Ins.m, +8 = the insert info = body +0xa8, 0x1f0 bytes), HOLDERCLASS (Hld.m, +8 = the holder info = body +0x318,
 * 0x150 bytes): SetInfo 0x180158390 (tool types 0 / 3). The class pointers this+0xaf0 / +0xb00 and HOLDERCLASS +0x6b8 / +0x6c0
 * (the GTB insert: SetInsertPtrs 0x159040, SetGenTurningPrm) are the Lt.ins / Lt.hld / Hld.ins pointers. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "lathe_toolgeo.h"

typedef double __attribute__((may_alias)) f64a;
typedef int32_t __attribute__((may_alias)) i32a;
typedef int16_t __attribute__((may_alias)) i16a;

#define D(p, o) (*(f64a *)((p)->m + (o)))
#define I(p, o) (*(i32a *)((p)->m + (o)))
#define S(p, o) (*(i16a *)((p)->m + (o)))
#define B(p, o) ((p)->m[(o)])
#define PD(p, o) ((double *)(void *)((p)->m + (o)))

static double hexd(uint64_t u) { double d; memcpy(&d, &u, 8); return d; }

typedef struct Ins { _Alignas(16) uint8_t m[0x9a8]; } Ins;        /* GTBINSERTCLASS (Ordinal_1480(0x9a8), LATHETOOLCLASS ctor) */
typedef struct Hld { _Alignas(16) uint8_t m[0x720]; Ins *ins; } Hld;   /* HOLDERCLASS (Ordinal_1480(0x720)) */
typedef struct Lt {
    _Alignas(16) uint8_t m[0xbe8];
    Ins *ins; Hld *hld;
    LbEnt *b08, *b10, *b18, *b20;          /* +0xb08 / +0xb10 / +0xb18 / +0xb20 */
    const LtgIn *in;
    int metric; double tol;
    char *err; size_t errn;
    int bad;                               /* a helper met something not decoded (err set) */
} Lt;

#define ERR(t, ...) do { if (!(t)->bad) snprintf((t)->err, (t)->errn, __VA_ARGS__); (t)->bad = 1; } while (0)

/* ================================================================== mcmachinedef / mccore / systypes helpers */
/* RotatePt mcmachinedef 0x1800edd70 */
static void rotate_pt(const double *p, const double *c, double a, double *o) {
    double d1 = p[1], d2 = c[1], d3 = p[0], d4 = c[0], d5 = cos(a), d6 = sin(a);
    double x = ((d3 - d4) * d5 + c[0]) - (d1 - d2) * d6;
    double y = (d3 - d4) * d6 + c[1] + (d1 - d2) * d5;
    o[0] = x; o[1] = y;
}
/* RThetaToXY mcmachinedef 0x1800edbf0 */
static void rtheta_to_xy(const double *p, double r, double a, double *o) {
    double x = cos(a) * r + p[0];
    double y = sin(a) * r + p[1];
    o[0] = x; o[1] = y;
}
/* PtOnLine mcmachinedef 0x1800edbb0 */
static void pt_on_line(const double *p1, const double *p2, double t, double *o) {
    double x = (p2[0] - p1[0]) * t + p1[0];
    double y = (p2[1] - p1[1]) * t + p1[1];
    o[0] = x; o[1] = y;
}
/* p2Equal mcmachinedef 0x1800ee380 */
static int p2_equal(const double *a, const double *b, double t) {
    double d2 = a[0] - b[0];
    if (d2 <= t && (-t < d2 || -t == d2)) {
        double d1 = a[1] - b[1];
        if (d1 <= t && (-t < d1 || -t == d1)) return d1 * d1 + d2 * d2 < t * t;
    }
    return 0;
}
/* V2ToV3 mcmachinedef 0x1800edf80 */
static void v2_to_v3(const double *p, double z, double *o) { double x = p[0], y = p[1]; o[2] = z; o[0] = x; o[1] = y; }
/* restrict_angle mccore 0x1804b4440 */
static void restrict_angle(double lo, double hi, double *a) {
    double d = *a;
    if (hi < d) { do d = d + -6.283185307179586; while (hi < d); *a = d; }
    d = *a;
    if (d < lo) { do d = d + 6.283185307179586; while (d < lo); *a = d; }
}
/* Equal mccore 0x1804b3230 (mccore tol) */
static int equal_p(const double *a, const double *b, double tol) {
    double d2 = b[0] - a[0];
    if (d2 <= tol && (-tol < d2 || -tol == d2)) {
        double d1 = b[1] - a[1];
        if (d1 <= tol && (-tol < d1 || -tol == d1)) return d1 * d1 + d2 * d2 < tol * tol;
    }
    return 0;
}
/* proj_pt_ln systypes 0x180002780 */
static void proj_pt_ln(const double *p, const double *l, double *o, double *t, int *ok) {
    double d3 = l[2] - l[0], d4 = l[3] - l[1], d2 = d4 * d4 + d3 * d3;
    if (d2 == 0.0) { *ok = 0; return; }
    d2 = ((p[1] - l[1]) * d4 + (p[0] - l[0]) * d3) / d2;
    *t = d2;
    double y = (1.0 - d2) * l[1] + d2 * l[3];
    double x = (1.0 - d2) * l[0] + d2 * l[2];
    o[0] = x; o[1] = y; *ok = 1;
}
/* t_on_line mccore 0x1804b48a0 */
static void t_on_line(double *t, const double *p, const double *l, double tol) {
    double d2 = l[2] - l[0], d1 = l[3] - l[1], d3 = d1 * d1 + d2 * d2;
    if (tol * tol < d3) { *t = (d1 * (p[1] - l[1]) + d2 * (p[0] - l[0])) / d3; return; }
    *t = 0.0;
}
/* l_hv_ints systypes 0x180002330: K 1 = H horizontal, 2 = vertical; TH / TO the parameters on H / O */
static int l_hv_ints(int k, const double *h, const double *o, double *pt, double *th, double *to) {
    double d1, d2, a, b, d6, d7;
    if (k == 2) { d1 = h[3]; d2 = h[1]; } else { d1 = h[2]; d2 = h[0]; }
    if (fabs(d1 - d2) < 1e-12) return 0;
    if (k == 1) { a = o[3]; b = o[1]; } else { a = o[2]; b = o[0]; }
    d7 = a - b;
    if (1e-12 <= fabs(d7)) {
        if (k == 2) { a = o[3]; b = o[1]; } else { a = o[2]; b = o[0]; }
        d6 = sqrt((a - b) * (a - b) + d7 * d7);
        if (1e-12 <= d6 && 1.5e-10 <= fabs(d7 / d6)) {
            double hp, op;
            if (k == 1) { hp = h[1]; op = o[1]; } else { hp = h[0]; op = o[0]; }
            d7 = (hp - op) / d7;
            *to = d7;
            pt[0] = (o[2] - o[0]) * d7 + o[0];
            pt[1] = (o[3] - o[1]) * *to + o[1];
            double q = k == 2 ? pt[1] : pt[0], h0 = k == 2 ? h[1] : h[0];
            *th = (q - h0) / (d1 - d2);
            return 1;
        }
    }
    return 0;
}
/* l_ints mccore 0x1804b3480: the infinite lines L1 / L2 */
static void l_ints(const double *l1, const double *l2, double *pt, double *t1, double *t2, int *ok, double tol) {
    double d17 = l1[3] - l1[1], d22 = l1[2] - l1[0], d19 = d17 * d17 + d22 * d22;
    if (!(1e-24 <= d19)) { *ok = 0; return; }
    if (!(1e-24 <= (d22 * d22) / d19)) { *ok = l_hv_ints(2, l1, l2, pt, t1, t2); return; }
    if (!(1e-24 <= (d17 * d17) / d19)) { *ok = l_hv_ints(1, l1, l2, pt, t1, t2); return; }
    double y0 = l2[1], y1 = l2[3], x0 = l2[0];
    double d4 = l2[2] - x0, d15 = y1 - y0;
    d4 = d4 * d4; d15 = d15 * d15;
    double d20 = d15 + d4;
    if (!(1e-24 <= d20)) { *ok = 0; return; }
    if (!(1e-24 <= d4 / d20)) { *ok = l_hv_ints(2, l2, l1, pt, t2, t1); return; }
    if (!(1e-24 <= d15 / d20)) { *ok = l_hv_ints(1, l2, l1, pt, t2, t1); return; }
    double d5 = x0 - l1[0], d18 = tol * tol, d21 = x0 - l2[2];
    d4 = l1[1];
    *ok = 1;
    double d1 = y0 - y1;
    d20 = d1 * d22 - d21 * d17;
    d15 = d5 * d1 - (y0 - d4) * d21;
    double d16 = d1 * d17 + d21 * d22;
    int eq, lt;
    if (d18 < fabs(d16) || d18 == fabs(d16)) { eq = tol == fabs(d20 / d16); lt = tol < fabs(d20 / d16); }
    else { eq = d18 == fabs(d20); lt = d18 < fabs(d20); }
    if (lt || eq) {
        d15 = d15 / d20;
        *t1 = d15;
        double px = d22 * d15, py = d17 * d15;
        pt[0] = l1[0] + px; pt[1] = py + l1[1];
        *t2 = ((y0 - d4) * d22 - d5 * d17) / d20;
        return;
    }
    *ok = 0;
    double dd = sqrt(d21 * d21 + d1 * d1);
    if (tol < fabs(dd)) {
        d15 = d15 / dd;
        int c = fabs(d15) <= tol && tol != fabs(d15);
        *ok = c;
        if (c) {                                   /* collinear: the nearest pair of end points (local_d8[0..3] = L2, [4..7] = L1) */
            double A[8] = { l2[0], l2[1], l2[2], l2[3], l1[0], l1[1], l1[2], l1[3] };
            double best = hexd(0x47d2ced32a16a1b1ULL);   /* 1e38 */
            int s9 = 1, s8 = 1;
            for (int s10 = 0; s10 < 2; s10++) {
                double bx = A[4 + s10 * 2], by = A[4 + s10 * 2 + 1];
                for (int s7 = 0; s7 < 2; s7++) {
                    double q = sqrt((A[s7 * 2 + 1] - by) * (A[s7 * 2 + 1] - by) + (A[s7 * 2] - bx) * (A[s7 * 2] - bx));
                    if (q <= best && best != q) { best = q; s8 = s7; s9 = s10; }
                }
            }
            double y = (A[s8 * 2 + 1] + A[s9 * 2 + 5]) * 0.5;
            double x = (A[s8 * 2] + A[s9 * 2 + 4]) * 0.5;
            pt[0] = x; pt[1] = y;
            t_on_line(t1, pt, l1, tol);
            t_on_line(t2, pt, l2, tol);
        }
    }
}
/* l_offset mccore 0x1804b3980: L moved by D towards P */
static void l_offset(Lt *t, const double *l, double d, const double *p, double *o, int *ok) {
    double f[2], tt; int pok;
    proj_pt_ln(p, l, f, &tt, &pok);
    if (!pok) { ERR(t, "lathe tool geometry: l_offset 0x1804b3980 on a zero-length line (proj_pt_ln leaves the foot unset) NOT DECODED"); *ok = 0; return; }
    int e = equal_p(f, p, t->tol);
    *ok = e;
    if (e) { *ok = 0; return; }
    double d1 = p[0] - f[0], d2 = p[1] - f[1], d5 = sqrt(d1 * d1 + d2 * d2), d6 = 0.0;
    if (d5 == 0.0) d1 = 0.0; else { d1 = d1 / d5; d6 = d2 / d5; }
    o[0] = d1 * d + l[0];
    o[1] = d6 * d + l[1];
    o[2] = d1 * d + l[2];
    o[3] = d6 * d + l[3];
    *ok = 1;
}
/* constr_arc_new mccore 0x1804b5830; arc = { cx, cy, r, start angle, sweep } */
static void constr_arc_new(const double *p1, const double *p2, const double *c, int cw, double tolp, double *arc, int *ok, double tol) {
    const double *s = cw ? p2 : p1, *e = cw ? p1 : p2;
    double sx = s[0], sy = s[1], ex = e[0], ey = e[1];
    double d1 = sx - c[0], Y = ey - c[1], d2 = sy - c[1], X = ex - c[0];
    double X00 = d1 * d1 + d2 * d2, d3 = sqrt(X00), X01 = X * X + Y * Y, d4 = sqrt(X01);
    if (fabs(d3 - d4) < tolp || fabs(d3 - d4) == tolp) {
        double dy = ey - sy, dx = ex - sx;
        d4 = sqrt(dy * dy + dx * dx);
        double a0, sw;
        if (tol <= d4) {
            if (1e-12 <= X00) { a0 = atan2(d2, d1); if (a0 < 0.0) a0 = a0 + 6.283185307179586; } else a0 = 0.0;
            sw = 0.0;
            if (1e-12 <= X01) { sw = atan2(Y, X); if (sw < 0.0) sw = sw + 6.283185307179586; }
            for (sw = sw - a0; sw <= 1e-08; sw = sw + 6.283185307179586) { }
        } else { sw = 6.283185307179586; a0 = 0.0; }
        arc[0] = c[0]; arc[1] = c[1]; arc[3] = a0; arc[2] = d3; arc[4] = sw;
        *ok = 1;
    } else *ok = 0;
}
/* constr_ns_arc mccore 0x1804b5c00 */
static void constr_ns_arc(const double *p1, const double *p2, const double *c, int cw, double tolp, double *arc, int *ok, double tol) {
    constr_arc_new(p1, p2, c, cw, tolp, arc, ok, tol);
    double d = arc[4];
    if (6.283185307179586 < d) { *ok = 0; return; }
    if (cw && *ok) { arc[3] = d + arc[3]; arc[4] = -d; }
}
/* reverse_ln 0x1800eb960 / reverse_lines 0x1800eb920 (mcmachinedef) */
static void reverse_ln(double *l) { double a = l[0], b = l[1]; l[0] = l[2]; l[1] = l[3]; l[2] = a; l[3] = b; }
static void reverse_lines(double *l1, double *l2, int r1, int r2) { if (r1) reverse_ln(l1); if (r2) reverse_ln(l2); }
/* fillet_line_line_2d mcmachinedef 0x1800eb0a0 */
static void fillet_line_line_2d(Lt *t, double *l1, double *l2, double *arc, double r, int r1, int r2, int *ok) {
    double tol = t->tol, s1[4], s2[4], q[2], cen[2], a0[4], c0[4], tt, uu; int k;
    *ok = 0;
    memcpy(s1, l1, sizeof s1); memcpy(s2, l2, sizeof s2);
    memset(arc, 0, 5 * sizeof(double));
    if (tol <= r && (l_ints(l1, l2, q, &tt, &uu, &k, tol), k)) {
        reverse_lines(l1, l2, r1, r2);
        l_offset(t, l1, r, l2, a0, &k);
        if (k) l_offset(t, l2, r, l1, c0, &k);
        if (k) l_ints(a0, c0, cen, &tt, &uu, &k, tol);
        if (k) proj_pt_ln(cen, l1, q, &tt, &k);
        if (k && 0.0 <= tt) {
            l1[2] = q[0]; l1[3] = q[1];
            proj_pt_ln(cen, l2, q, &uu, &k);
            if (k && 0.0 <= uu) {
                l2[2] = q[0]; l2[3] = q[1];
                double v100 = l1[2] - cen[0], vf8 = l1[3] - cen[1], vf0 = l2[2] - cen[0], ve8 = l2[3] - cen[1];
                int cw = ve8 * v100 - vf8 * vf0 <= 0.0;
                int ok2;
                constr_ns_arc(&l1[2], &l2[2], cen, cw, tol, arc, &ok2, tol);
                *ok = ok2;
                reverse_lines(l1, l2, r1, r2);
                return;
            }
        }
        memcpy(l1, s1, sizeof s1); memcpy(l2, s2, sizeof s2);
    }
}
/* chamfer_ln_2d mcmachinedef 0x1800e9b00 */
static void chamfer_ln_2d(double tol, double *l1, double *l2, double *o, double d1, double d2, int r1, int r2, int *ok) {
    *ok = 0;
    reverse_lines(l1, l2, r1, r2);
    o[0] = l1[2]; o[1] = l1[3]; o[2] = l2[2]; o[3] = l2[3];
    if ((fabs(tol) < fabs(d1 - 0.0) || fabs(tol) == fabs(d1 - 0.0)) && (fabs(tol) < fabs(d2 - 0.0) || fabs(tol) == fabs(d2 - 0.0))) {
        double a = sqrt((l1[3] - l1[1]) * (l1[3] - l1[1]) + (l1[2] - l1[0]) * (l1[2] - l1[0]));
        double b = sqrt((l2[3] - l2[1]) * (l2[3] - l2[1]) + (l2[2] - l2[0]) * (l2[2] - l2[0]));
        if (tol <= a && tol <= b && d1 / a <= 1.0 && d2 / b <= 1.0) {
            double p[2];
            pt_on_line(&l1[2], &l1[0], d1 / a, p);
            l1[2] = p[0]; l1[3] = p[1]; o[0] = p[0]; o[1] = p[1];
            pt_on_line(&l2[2], &l2[0], d2 / b, p);
            l2[2] = p[0]; l2[3] = p[1]; o[2] = p[0]; o[3] = p[1];
            reverse_lines(l1, l2, r1, r2);
            *ok = 1;
            return;
        }
    }
    reverse_lines(l1, l2, r1, r2);
}
/* arc_2d_to_3d mccore 0x180012ae0 -> arc_ep_3d (Mastercam.dll 0x18032d730 -> systypes 0x180001210 with mcViews[view] + 8): view 1
   (the Top view; its matrix is the identity: formats/lathe_nci_records.md 1017 "mcViews[1] (the Top view)", viewer/ifk/ifk_arcfit.c).
   A = the a_3d at tp_ent +0x10: +0 start, +0x18 end, +0x30 centre, +0x48 r, +0x50 sa, +0x58 sweep, +0x60 view */
static void arc_2d_to_3d(LbEnt *e, int16_t view, double z, const double *a2) {
    static const double M[9] = { 1, 0, 0, 0, 1, 0, 0, 0, 1 };
    memcpy(e->f70, &view, 2);
    e->c[0] = a2[0]; e->c[1] = a2[1]; e->c[2] = z;
    e->r = a2[2]; e->sa = a2[3]; e->sw = a2[4];
    double sa = e->sa, r = e->r, end = e->sw + sa;
    double c1 = cos(sa), x1 = c1 * r + e->c[0], s1 = sin(sa), y1 = s1 * r + e->c[1];
    double c2 = cos(end), x2 = c2 * r + e->c[0], s2 = sin(end), y2 = s2 * r + e->c[1];
    double zz = e->c[2];
    e->s[0] = y1 * M[3] + x1 * M[0] + zz * M[6];
    e->s[1] = y1 * M[4] + x1 * M[1] + zz * M[7];
    e->s[2] = x1 * M[2] + y1 * M[5] + zz * M[8];
    e->e[0] = y2 * M[3] + x2 * M[0] + zz * M[6];
    e->e[1] = y2 * M[4] + x2 * M[1] + zz * M[7];
    e->e[2] = x2 * M[2] + y2 * M[5] + zz * M[8];
}

/* ================================================================== INSERTCLASS / GTBINSERTCLASS (Ins) */
#define IN_EDGE(n, k) PD(n, 0x538 + (k) * 0x20)     /* Edge 0x18017cfa0: l_2d */
#define IN_RAD(n, k) PD(n, 0x7b8 + (k) * 0x28)      /* Rad 0x18018ca30: a_2d (cx, cy, r, sa, sw) */
#define IN_NE(n) S(n, 0x948)                         /* NumEdges 0x18018c8d0 */
#define IN_NR(n) S(n, 0x94a)                         /* NumRads 0x18018c8e0 */
static int ins_metric(Ins *n) { return I(n, 0x148); }                                 /* INSERTCLASS::Metric 0x180152a20 */
static int ins_type(Ins *n) { return B(n, 0x150); }                                   /* INSERTCLASS::Type 0x18015ceb0 */
static double ins_cr(Ins *n, int m) { double d = D(n, 0x88); return m ? d * 25.4 : d; }   /* CornerRad(char) 0x18014dcc0 */
static double ins_cr0(Ins *n) { double d = D(n, 0x88); return I(n, 0x148) ? d * 25.4 : d; }   /* CornerRad() 0x18014dce0 */
static double ins_ic(Ins *n, int m) { double d = D(n, 0x60); return m ? d * 25.4 : d; }   /* ICDiameter(char) 0x18014ff60 */
static double ins_ic0(Ins *n) { double d = D(n, 0x60); return I(n, 0x148) ? d * 25.4 : d; }   /* ICDiameter() 0x18014ff80 */
static double ins_len(Ins *n, int m) { double d = D(n, 0x70); return m ? d * 25.4 : d; }  /* Length(char) 0x180150d60 */
static double ins_len0(Ins *n) { double d = D(n, 0x70); return I(n, 0x148) ? d * 25.4 : d; }   /* Length() 0x180150d80 */
/* INSERTCLASS::Shape 0x18015c8c0 (the index at +0x58 checked >= 0 by ltg_make before) */
static char ins_shape(Ins *n) {
    int ty = ins_type(n);
    if (ty == 1) return 'T';
    if (ty == 4) return 'D';
    int len = (int)strnlen((const char *)n->m + 8, 0x50);
    if (I(n, 0x58) < len) return (char)n->m[I(n, 0x58) + 8];
    return 'Z';
}

/* GTBINSERTCLASS::CheckPrm 0x18017c760 */
static int gtb_check_prm(Lt *t, Ins *n) {
    if (I(n, 0x58) < 0) return 0;                          /* ShapeIndex 0x18015c930 */
    char c = ins_shape(n);
    if (c != 'A' && c != 'B' && c != 'K' && c != 'L') {
        double d = ins_ic(n, t->metric);
        return t->tol <= d && d != t->tol;
    }
    double d = ins_len(n, t->metric);
    if (t->tol <= d && d != t->tol) {
        d = D(n, 0x78); if (t->metric) d = d * 25.4;       /* INSERTCLASS::Width(char) 0x18015d660 */
        if (t->tol <= d && d != t->tol) return 1;
    }
    return 0;
}
/* GTBINSERTCLASS::MakeDiamond 0x180181af0 */
static void gtb_make_diamond(Lt *t, Ins *n) {
    IN_NE(n) = 4;
    char c = ins_shape(n);
    uint64_t h;
    if (c == 'C') h = B(n, 0x9a0) == 0 ? 0x3fe657184ae74485ULL : 0x3febecde5da115a6ULL;   /* 0.6981317007977316 / 0.8726646259971644 */
    else if (c == 'D') h = 0x3fdeb7c166fdfe37ULL;          /* 0.47996554429844046 */
    else if (c == 'E') h = 0x3fe4f1a6c638d03cULL;          /* 0.6544984694978733 */
    else if (c == 'M') h = 0x3fe80406ea1f0342ULL;          /* 0.7504915783575614 */
    else if (c == 'V') h = 0x3fd38c35418a5bf4ULL;          /* 0.30543261909900754 */
    else h = 0;
    double a = hexd(h), d1;
    if (ins_metric(n) == 0) {
        d1 = ins_ic(n, t->metric);
        double d2 = tan(a);
        d1 = (d1 * 0.5) / d2 + d2 * d1 * 0.5;
    } else d1 = ins_len(n, t->metric);
    double *e = IN_EDGE(n, 0);
    e[0] = D(n, 0x950); e[1] = D(n, 0x958);
    rtheta_to_xy(&e[0], d1, 1.570796326794896 - a, &e[2]);
    e[4] = e[2]; e[5] = e[3];
    rtheta_to_xy(&e[4], d1, a + 1.570796326794896, &e[6]);
    e[8] = e[6]; e[9] = e[7];
    rtheta_to_xy(&e[8], d1, 4.712388980384689 - a, &e[10]);
    e[12] = e[10]; e[13] = e[11];
    e[14] = e[0]; e[15] = e[1];
    double r = I(n, 0x968) == 0 ? (a - 1.570796326794896) + D(n, 0x960) : D(n, 0x960) - a;
    double *pp = &e[2];                                    /* ppVar6 = this + 0x548 */
    for (int s = 0; s < 3; s++) {
        rotate_pt(pp, PD(n, 0x950), r, IN_EDGE(n, s + 1));
        pp[0] = pp[2]; pp[1] = pp[3];
        pp += 4;
    }
}
#define MORE(t) ((t)->in && (t)->in->more)
/* GTBINSERTCLASS::MakeRegularPolygon 0x180187ef0 (NumEdges set by MakeLines: T 3, S 4, P 5, H 6, O 8) */
static void gtb_make_polygon(Lt *t, Ins *n) {
    int ne = IN_NE(n);
    double st = 6.283185307179586 / (double)ne, a = 3.141592653589793 - st, L;
    if (ins_metric(n) == 0) L = ins_ic(n, t->metric) * tan(st * 0.5); else L = ins_len(n, t->metric);
    IN_EDGE(n, 0)[0] = D(n, 0x950); IN_EDGE(n, 0)[1] = D(n, 0x958);
    if (ne < 5) a = I(n, 0x968) == 0 ? D(n, 0x960) : (1.570796326794896 - a) + D(n, 0x960);
    else a = st * 0.5;
    for (int s = 0; s < ne - 1; s++) {
        double *e = IN_EDGE(n, s), q[2] = { L + e[0], e[1] };
        rotate_pt(q, &e[0], a, &e[2]);
        a = a + st;
        e[4] = e[2]; e[5] = e[3];
        restrict_angle(0.0, 6.283185307179586, &a);
    }
    IN_EDGE(n, ne - 1)[2] = D(n, 0x950); IN_EDGE(n, ne - 1)[3] = D(n, 0x958);
}
static void gtb_turn_edges(Ins *n, int ne, double a) {      /* the rotation loop at the end of MakeParallelogram / MakeTrigon */
    for (int s = 0; s < ne; s++) { double *e = IN_EDGE(n, s), q[2]; rotate_pt(&e[0], PD(n, 0x950), a, q); e[0] = q[0]; e[1] = q[1]; rotate_pt(&e[2], PD(n, 0x950), a, q); e[2] = q[0]; e[3] = q[1]; }
}
/* GTBINSERTCLASS::MakeParallelogram 0x180187cc0 */
static void gtb_make_parallelogram(Lt *t, Ins *n) {
    IN_NE(n) = 4;
    char c = ins_shape(n);
    double a = hexd(c == 'A' ? 0x3ff7bc89cf95b8cdULL : c == 'B' ? 0x3ff6e6127ff9d96eULL : c == 'K' ? 0x3feeb7c166fdfe37ULL : c == 'L' ? 0x3ff921fb54442d15ULL : 0);
    double W = D(n, 0x78), L = ins_len(n, t->metric); if (t->metric) W = W * 25.4;
    double *e = IN_EDGE(n, 0);
    e[0] = D(n, 0x950); e[1] = D(n, 0x958);
    e[2] = W + e[0]; e[3] = c == 'L' ? e[1] : W / tan(a) + e[1];
    e[4] = e[2]; e[5] = e[3]; e[6] = e[2]; e[7] = L + e[3];
    e[8] = e[6]; e[9] = e[7]; e[10] = e[0]; e[11] = L + e[1];
    e[12] = e[10]; e[13] = e[11]; e[14] = e[0]; e[15] = e[1];
    gtb_turn_edges(n, 4, I(n, 0x968) == 0 ? (a + D(n, 0x960)) - 1.570796326794896 : D(n, 0x960));
}
/* GTBINSERTCLASS::MakeTrigon 0x18018bab0 */
static void gtb_make_trigon(Lt *t, Ins *n) {
    static const double dg[6] = { 50.0, 70.0, 170.0, 190.0, 290.0, 310.0 };
    IN_NE(n) = 6;
    double L = ins_metric(n) == 0 ? (ins_ic(n, t->metric) * 0.8660254037844) / 1.2660444431188902 : ins_len(n, t->metric);
    double *e = IN_EDGE(n, 0);
    e[0] = D(n, 0x950); e[1] = D(n, 0x958);
    for (int s = 0; s < 6; s++) { e = IN_EDGE(n, s); rtheta_to_xy(&e[0], L, dg[s] * 0.01745329251994329, &e[2]); e[4] = e[2]; e[5] = e[3]; }
    gtb_turn_edges(n, 6, I(n, 0x968) == 0 ? D(n, 0x960) - 0.8726646259971644 : D(n, 0x960) - 0.6981317007977316);
}
/* GTBINSERTCLASS::MakeLines 0x180187430 (shapes other than the diamonds: only with LtgIn.more) */
static int gtb_make_lines(Lt *t, Ins *n) {
    IN_NE(n) = 0;
    char c = ins_shape(n);
    if (MORE(t)) {
        int ne = c == 'T' ? 3 : c == 'S' ? 4 : c == 'P' ? 5 : c == 'H' ? 6 : c == 'O' ? 8 : 0;
        if (ne) { IN_NE(n) = ne; gtb_make_polygon(t, n); return 1; }
        if (strchr("ABKL", c)) { gtb_make_parallelogram(t, n); return 1; }
        if (c == 'W') { gtb_make_trigon(t, n); return 1; }
        if (c == 'R') return 1;                            /* no edges: MakeArcs makes the circle */
    }
    if (c == 'T' || c == 'S' || c == 'P' || c == 'H' || c == 'O') { ERR(t, "lathe tool: insert shape %c (GTBINSERTCLASS::MakeRegularPolygon 0x180187ef0) NOT PORTED", c); return 0; }
    if (strchr("ABKL", c)) { ERR(t, "lathe tool: insert shape %c (GTBINSERTCLASS::MakeParallelogram 0x180187cc0) NOT PORTED", c); return 0; }
    if (strchr("CDEMV", c)) { gtb_make_diamond(t, n); return 1; }
    if (c == 'W') { ERR(t, "lathe tool: insert shape W (GTBINSERTCLASS::MakeTrigon 0x18018bab0) NOT PORTED"); return 0; }
    ERR(t, "lathe tool: insert shape %c (GTBINSERTCLASS::MakeLines 0x180187430 makes no edges; MakeArcs' round insert) NOT PORTED", c);
    return 0;
}
/* GTBINSERTCLASS::MakeArcs 0x180180230 (the round insert: a circle of IC / 2 about the origin; the edge-corner fillets) */
static void gtb_make_arcs(Lt *t, Ins *n) {
    int ok;
    if (IN_NE(n) < 3) {
        if (ins_shape(n) == 'R') {
            double *a = IN_RAD(n, 0), r = ins_ic(n, t->metric) * 0.5;
            a[0] = a[1] = 0; a[2] = r < t->tol ? t->tol : r; a[3] = 0; a[4] = 6.283185307179586;
            IN_NR(n) = 1;
        }
        return;
    }
    IN_NR(n) = 0;
    for (int s = 1; s < IN_NE(n); s++) {
        fillet_line_line_2d(t, IN_EDGE(n, s - 1), IN_EDGE(n, s), IN_RAD(n, s - 1), ins_cr(n, t->metric), 0, 1, &ok);
        if (ok) IN_NR(n) = IN_NR(n) + 1;
    }
    int s = IN_NE(n);
    fillet_line_line_2d(t, IN_EDGE(n, s - 1), IN_EDGE(n, 0), IN_RAD(n, s - 1), ins_cr(n, t->metric), 0, 1, &ok);
    if (ok) IN_NR(n) = IN_NR(n) + 1;
}
/* GTBINSERTCLASS::TranslateInsert 0x180190220 */
static void gtb_translate(Lt *t, Ins *n, const double *p) {
    double v[2] = { 0, 0 }, z[2] = { 0, 0 };
    if (strchr("PHO", ins_shape(n))) {
        v[0] = p[0];
        if (0 < IN_NR(n)) { const double *a = IN_RAD(n, IN_NR(n) - 1); v[1] = a[2] - a[1]; }
    } else if (0 < IN_NR(n)) {                                    /* FUN_180007190: P - the last arc's centre */
        const double *a = IN_RAD(n, IN_NR(n) - 1);
        double x = p[0] - a[0], y = p[1] - a[1];
        v[0] = x; v[1] = y;
    }
    if (p2_equal(v, z, t->tol)) return;
    for (int k = 0; k < IN_NE(n); k++) {                   /* FUN_180004910: v + q */
        double *e = IN_EDGE(n, k);
        e[0] = v[0] + e[0]; e[1] = v[1] + e[1];
        e[2] = v[0] + e[2]; e[3] = v[1] + e[3];
    }
    for (int k = 0; k < IN_NR(n); k++) { double *a = IN_RAD(n, k); a[0] = v[0] + a[0]; a[1] = v[1] + a[1]; }
}
/* GTBINSERTCLASS::MakeGeo 0x180184990 */
static int gtb_make_geo(Lt *t, Ins *n, const double *p, double ang, int flag) {
    I(n, 0x948) = 0;                                       /* undefined4 write: NumEdges and NumRads */
    int ok = gtb_check_prm(t, n);
    if (ok) {
        D(n, 0x958) = 0; D(n, 0x950) = 0;
        restrict_angle(0.0, 6.283185307179586, &ang);
        I(n, 0x968) = flag;
        D(n, 0x960) = ang;
        if (!gtb_make_lines(t, n)) return 0;
        gtb_make_arcs(t, n);
        if (t->bad) return 0;
        int r = ok, s = 0;
        while (s < IN_NE(n)) {
            double *e = IN_EDGE(n, s);
            if (p2_equal(&e[0], &e[2], t->tol)) { r = 0; break; }
            s++;
        }
        ok = r;
        gtb_translate(t, n, p);
        if (ok && 0 < IN_NE(n)) {                          /* +0x980 / +0x988: the first / last edge angles (degrees) */
            double d6 = fabs(D(n, 0x548) - D(n, 0x538));
            if (d6 < t->tol || d6 == t->tol) d6 = 90.0;
            else d6 = atan(fabs(D(n, 0x550) - D(n, 0x540)) / d6) * 57.29577951308233;
            D(n, 0x980) = d6;
            int k = IN_NE(n);
            d6 = D(n, k * 0x20 + 0x518) - D(n, k * 0x20 + 0x528);
            if (fabs(d6 - 0.0) < fabs(t->tol)) d6 = 0.0;
            double dy = fabs(D(n, (k + 0x29) * 0x20) - D(n, k * 0x20 + 0x530));
            if (t->tol < dy) {
                double d7 = atan(fabs(d6) / dy);
                D(n, 0x988) = d7 * 57.29577951308233;
                if (d6 <= 0.0) return ok;
                D(n, 0x988) = d7 * 57.29577951308233 * -1.0;
                return ok;
            }
            D(n, 0x988) = 90.0;
            return ok;
        }
    }
    D(n, 0x980) = 0; D(n, 0x988) = 0;
    return ok;
}

/* ================================================================== HOLDERCLASS (Hld) */
#define HE(h, k) PD(h, 0x498 + (k) * 0x20)          /* HOLDERCLASS::Edge 0x18017cf70 (k may be NumEdges: the edge being built) */
#define HN(h) S(h, 0x698)                            /* NumEdges 0x18018c8c0 */
static int h_type(Hld *h) { return B(h, 8); }                                        /* ToolType 0x18015cd20 */
static char h_shape(Hld *h) { uint32_t i = (uint32_t)I(h, 0x68); return i < 0x50 ? (char)h->m[i + 9] : 0; }   /* Shape 0x18015c8a0 */
static int h_met(Hld *h) { return I(h, 0x11c); }                                     /* Metric 0x180152a10 */
static double h_len(Hld *h, int m) { double d = D(h, 0x70); if (m) d = d * 25.4; if (B(h, 0x71c)) d = d * 0.5; return d; }   /* Length 0x180150d00 */
static double h_wid(Hld *h, int m) { double d = D(h, 0x78); return m ? d * 25.4 : d; }      /* Width 0x18015d620 */
static double h_shank(Hld *h, int m) { double d = D(h, 0x80); return m ? d * 25.4 : d; }    /* ShankWd 0x18015c860 */
static double h_shank0(Hld *h) { double d = D(h, 0x80); return h_met(h) ? d * 25.4 : d; }   /* ShankWd() 0x18015c880 */
static double h_headlen(Hld *h, int m) { double d = D(h, 0x90); return m ? d * 25.4 : d; }  /* HeadLen 0x18014fc30 */
static double h_chamfwd(Hld *h, int m) { double d = D(h, 0xa0); return m ? d * 25.4 : d; }  /* ChamfWd 0x18014db70 */
static double h_chamfht(Hld *h, int m) { double d = D(h, 0xa8); return m ? d * 25.4 : d; }  /* ChamfHt 0x18014db30 */
static double h_endce(Hld *h, int rad) { double d = D(h, 0xb0); return rad ? d * 0.01745329251994329 : d; }   /* EndCE 0x18014e130 */
static double h_sidece(Hld *h, int rad) { double d = D(h, 0xb8); return rad ? d * 0.01745329251994329 : d; }  /* SideCE 0x18015c980 */
/* the setters: SetChamfHt 0x180157190, SetChamfWd 0x1801571f0, SetHeadLen 0x180158040, SetWidth 0x18015c570 (holder units),
   SetEndCE 0x180157780, SetSideCE 0x18015a7a0 */
static void h_set(Lt *t, Hld *h, int off, double v, int units, int f714) {
    if (units && h_met(h) != 0) v = v / 25.4;
    if (fabs(t->tol) <= fabs(D(h, off) - v)) { D(h, off) = v; I(h, 0x120) = 1; if (f714) I(h, 0x714) = 1; }
}
#define SET_CHAMFHT(v) h_set(t, h, 0xa8, (v), 1, 0)
#define SET_CHAMFWD(v) h_set(t, h, 0xa0, (v), 1, 0)
#define SET_HEADLEN(v) h_set(t, h, 0x90, (v), 1, 1)
#define SET_WIDTH(v) h_set(t, h, 0x78, (v), 1, 1)
#define SET_ENDCE(v) h_set(t, h, 0xb0, (v), 0, 1)
#define SET_SIDECE(v) h_set(t, h, 0xb8, (v), 0, 1)

/* HOLDERCLASS::CheckPrm 0x18017c840 */
static int h_check_prm(Lt *t, Hld *h) {
    double d = h_wid(h, t->metric);
    if (t->tol <= d) { d = h_len(h, t->metric); if (t->tol <= d) return 1; }
    return 0;
}
/* HOLDERCLASS::SetGenTurningPrm 0x18018f570 */
static void h_set_gen_turning(Lt *t, Hld *h) {
    B(h, 0x6b0) = (uint8_t)ins_shape(h->ins);
    char c = h_shape(h), is = (char)B(h, 0x6b0);
    switch (c) {
    case 'A': SET_SIDECE(0.0); SET_CHAMFWD(0.0); SET_CHAMFHT(0.0); return;
    case 'B': SET_SIDECE(15.0); SET_CHAMFWD(0.0); SET_CHAMFHT(0.0); return;
    case 'C': SET_SIDECE(0.0); SET_ENDCE(0.0); return;
    case 'D': SET_SIDECE(45.0); SET_CHAMFWD(0.0); SET_CHAMFHT(0.0); SET_WIDTH(h_shank0(h)); return;
    case 'E': SET_SIDECE(30.0); SET_ENDCE(60.0); SET_CHAMFWD(0.0); SET_CHAMFHT(0.0); SET_WIDTH(h_shank0(h)); return;
    case 'F': SET_SIDECE(is == 'C' ? -10.0 : is == 'M' ? -4.0 : 0.0); SET_ENDCE(0.0); return;
    case 'G': SET_SIDECE(0.0); SET_CHAMFWD(0.0); SET_CHAMFHT(0.0); return;
    case 'J': SET_SIDECE(-3.0); SET_CHAMFWD(0.0); SET_CHAMFHT(0.0); return;
    case 'K': SET_SIDECE(is == 'C' ? -5.0 : is == 'S' ? -15.0 : 0.0); SET_ENDCE(-15.0); return;
    case 'L': SET_SIDECE(-5.0); SET_ENDCE(5.0); return;
    case 'M': SET_SIDECE(40.0); SET_CHAMFWD(0.0); SET_CHAMFHT(0.0); SET_WIDTH(h_shank0(h)); return;
    case 'N': SET_SIDECE(27.5); SET_ENDCE(62.5); SET_CHAMFWD(0.0); SET_CHAMFHT(0.0); SET_WIDTH(h_shank0(h)); return;
    case 'Q': SET_SIDECE(0.0); SET_ENDCE(17.5); SET_CHAMFWD(0.0); SET_CHAMFHT(0.0); return;
    case 'R': SET_SIDECE(15.0); SET_ENDCE(is == 'C' ? 5.0 : is == 'S' ? 15.0 : 18.0); SET_CHAMFWD(0.0); SET_CHAMFHT(0.0); return;
    case 'S': SET_SIDECE(45.0); SET_CHAMFWD(0.0); SET_CHAMFHT(0.0); return;
    case 'T': SET_SIDECE(30.0); SET_CHAMFWD(0.0); SET_CHAMFHT(0.0); return;
    case 'U': SET_SIDECE(is == 'D' ? -32.0 : is == 'V' ? -52.0 : 0.0); SET_ENDCE(3.0); return;
    case 'V': SET_SIDECE(17.5); SET_ENDCE(72.5); SET_CHAMFWD(0.0); SET_CHAMFHT(0.0); SET_WIDTH(h_shank0(h)); return;
    case 'W': SET_SIDECE(0.0); SET_ENDCE(30.0); SET_CHAMFWD(0.0); SET_CHAMFHT(0.0); return;
    case 'Y': SET_SIDECE(is == 'C' ? -15.0 : is == 'S' ? -5.0 : 0.0); SET_ENDCE(-5.0); return;
    default: return;
    }
}
/* HOLDERCLASS::CalcSideCE 0x18017c1a0 */
static void h_calc_side_ce(Lt *t, Hld *h) {
    double v;
    switch ((char)B(h, 0x6b0)) {
    case 'A': v = 85.0; break;
    case 'B': v = 82.0; break;
    case 'C': case 'W': v = 80.0; break;
    case 'D': case 'K': v = 55.0; break;
    case 'E': v = 75.0; break;
    case 'L': case 'S': v = 90.0; break;
    case 'M': v = 86.0; break;
    case 'T': v = 60.0; break;
    case 'V': v = 35.0; break;
    default: SET_SIDECE(0.0); return;
    }
    SET_SIDECE((h_endce(h, 0) + v) - 90.0);
}
/* HOLDERCLASS::SetBoringPrm 0x18018e660 */
static void h_set_boring(Lt *t, Hld *h) {
    B(h, 0x6b0) = (uint8_t)ins_shape(h->ins);
    SET_CHAMFWD(h_shank0(h) * 0.5);
    SET_CHAMFHT(h_shank0(h) * 0.5);
    SET_HEADLEN(h_shank0(h));
    char c = h_shape(h);
    double d;
    if (c == 'F') d = 0.0;
    else if (c == 'G') { SET_SIDECE(0.0); SET_ENDCE(0.0); return; }
    else if (c == 'K') { SET_ENDCE(-15.0); h_calc_side_ce(t, h); return; }
    else if (c == 'L') d = 5.0;
    else if (c == 'P') { SET_ENDCE(-27.5); h_calc_side_ce(t, h); return; }
    else if (c == 'Q') { SET_ENDCE(17.5); h_calc_side_ce(t, h); return; }
    else if (c == 'U') d = 3.0;
    else { if (c == 'X') { SET_SIDECE(-95.0); SET_ENDCE(-60.0); } return; }
    SET_ENDCE(d);
    if (B(h, 0x6b0) == 'T') { SET_SIDECE(0.0); return; }
    h_calc_side_ce(t, h);
}
/* ---- THDINSERTCLASS: the THDINSERT info = INSERTCLASS +0x158 (the ctor 0x14c000 keeps it at +0x998, as GRVINSERTCLASS) */
static int thd_style(Ins *n) { return I(n, 0x158); }                                  /* Style 0x15ca80: +0 */
static int thd_type(Ins *n) { return I(n, 0x15c); }                                   /* ThdType 0x15cba0: +4 */
static double thd_len(Ins *n, int o, int m) { double d = D(n, 0x158 + o); return m ? d * 25.4 : d; }
#define THD_PTLOC 0x18      /* PointLoc 0x1543d0 */
#define THD_HEIGHT 0x20     /* Height 0x14fd10 */
#define THD_FLAT 0x28       /* FlatWidth 0x14e590 */
/* HOLDERCLASS::CalcInitPoint 0x18017b560: types 0 / 3 with an insert not R / P / H / O: the point itself; the rest only with LtgIn.more */
static void h_calc_init_point(Lt *t, Hld *h, const double *p) {
    int ty = h_type(h), m = t->metric; char c = h_shape(h), is = (char)B(h, 0x6b0);
    if (MORE(t) && ty == 1) {
        Ins *n = h->ins;
        if (thd_style(n) != 1) {
            D(h, 0x6a0) = D(n, 0x970); D(h, 0x6a8) = D(n, 0x978);                     /* GetHolderInitPt */
            if (c != 'i') return;
            double q[2] = { D(h, 0x6a0) * -1.0, h_wid(h, m) - h_shank(h, m) * 0.5 }, z[2] = { 0, 0 };
            rotate_pt(q, z, -1.570796326794896, PD(h, 0x6a0));
            return;
        }
        double w = 0, a, b, cr = 0; int tt = thd_type(n);
        if (tt < 5) { cr = ins_cr(n, m); a = b = hexd(0x3fe0c152382d7364ULL); }
        else if (tt == 7) { w = thd_len(n, THD_FLAT, m) * 0.5; a = hexd(0x3fbf46bb9c109320ULL); b = hexd(0x3fe921fb54442d15ULL); }
        else { w = thd_len(n, THD_FLAT, m) * 0.5; a = b = hexd(0x3fd03258031ade7aULL); }
        double W = D(n, 0x78), pl = thd_len(n, THD_PTLOC, m); if (m) W = W * 25.4;
        D(h, 0x6a0) = -w - (W - pl);
        double y = (W - pl) / tan(a), y2 = y;
        if (tt == 1 || tt == 3 || tt == 7) y2 = (pl - w) / tan(b);
        if (y <= y2) y = y2;
        D(h, 0x6a8) = (y + (m ? 3.0 : 0.125)) - cr;
        if (c == 'I') { D(h, 0x6a0) = h_wid(h, m) - h_shank(h, m); D(h, 0x6a8) = -(W - pl) - w; return; }
        if (c == 'A') { D(h, 0x6a0) = h_wid(h, m) - h_shank(h, m) * 0.5; D(h, 0x6a8) = -(W - pl) - w; }
        return;
    }
    if (MORE(t) && (ty == 0 || ty == 3) && is && strchr("RPHO", is)) {
        if ((ty == 0 && !strchr("AG", c)) || ty == 3) {   /* (the offset / straight holders a / b are refused before) */
            double d = (ins_ic(h->ins, m) * 0.5 - (m ? 0.5 : 0.015625)) * 0.7071067811865;
            D(h, 0x6a0) = p[0] - d; D(h, 0x6a8) = p[1] - d;
            return;
        }
        if (is == 'R' && c == 'A') {
            double k = h_wid(h, m) - h_shank(h, m), r = ins_cr(h->ins, m);
            D(h, 0x6a0) = (p[0] - r) + k; D(h, 0x6a8) = (p[1] - r) + k;
            return;
        }
        if (is == 'R' && c == 'G') {
            double r = ins_cr(h->ins, m) - (m ? 0.5 : 0.015625); if (r < 0.0) r = 0.0;
            D(h, 0x6a0) = p[0] - r * 0.7071067811865; D(h, 0x6a8) = p[1] - r * 0.7071067811865;
            return;
        }
    }
    D(h, 0x6a0) = p[0]; D(h, 0x6a8) = p[1];
}
/* HOLDERCLASS::SetThreadingPrm 0x18018fdd0 (+0x6b0 is not written: the holder object's earlier value; 0 here) */
static void h_set_threading(Lt *t, Hld *h) {
    char c = h_shape(h);
    SET_SIDECE(0.0); SET_ENDCE(0.0);
    if (strchr("Cc", c)) SET_WIDTH(h_shank0(h));
    if (!strchr("CFcf", c)) SET_HEADLEN(h_shank0(h));
    if (strchr("Ii", c)) { SET_CHAMFWD(h_shank0(h) * 0.125); SET_CHAMFHT(h_shank0(h) * 0.25); }
}
/* SetSideCELgth 0x18018fa80 */
static void h_set_side_ce_lgth(Lt *t, Hld *h) {
    int ty = h_type(h);
    if (ty == 0) {
        if (B(h, 0x6b0) != 'R') {
            double d4; char c = h_shape(h);
            if (c == 'B') d4 = fabs(h_shank(h, t->metric) - h_wid(h, t->metric));
            else if (c != 'D' && c != 'E' && c != 'M' && c != 'N' && c != 'V') {
                const double *l = IN_EDGE(h->ins, 1);
                D(h, 0x700) = sqrt((l[3] - l[1]) * (l[3] - l[1]) + (l[2] - l[0]) * (l[2] - l[0]));
                return;
            } else d4 = h_wid(h, t->metric) * 0.5;
            D(h, 0x700) = d4 / sin(h_sidece(h, 1));
            return;
        }
    } else if (ty == 3) {
        if (h_shape(h) != 'G') {
            const double *l = IN_EDGE(h->ins, 1);
            D(h, 0x700) = sqrt((l[2] - l[0]) * (l[2] - l[0]) + (l[3] - l[1]) * (l[3] - l[1]));
            return;
        }
    }
    D(h, 0x700) = 0;
}
/* SetEndCELgth 0x18018f4f0 */
static void h_set_end_ce_lgth(Hld *h) {
    int ty = h_type(h);
    if ((ty == 0 || ty == 3) && B(h, 0x6b0) != 'R') {
        const double *l = IN_EDGE(h->ins, 0);
        D(h, 0x708) = sqrt((l[2] - l[0]) * (l[2] - l[0]) + (l[3] - l[1]) * (l[3] - l[1]));
        return;
    }
    D(h, 0x708) = 0;
}
/* MakeGTBSideCELine 0x1801836d0 */
static void h_side_ce_line(Lt *t, Hld *h) {
    double d4 = h_headlen(h, t->metric), d6 = D(h, 0x6a8);
    double *e = HE(h, 0);
    e[0] = D(h, 0x6a0); e[1] = D(h, 0x6a8);
    int ty = h_type(h); const char *pc = NULL;
    if (ty == 0) pc = strchr("BDEKMNRSTUV", h_shape(h));
    else if (ty == 3) pc = strchr("FKLPQU", h_shape(h));
    if (pc) rtheta_to_xy(&e[0], D(h, 0x700), h_sidece(h, 1) + 1.570796326794896, &e[2]);
    else {
        double d5 = tan(h_sidece(h, 1));
        e[2] = e[0] - d5 * (d4 - d6);
        e[3] = (d4 - d6) + e[1];
    }
    HN(h) = HN(h) + 1;
}
/* MakeGTBLSLine 0x180183010 */
static void h_ls_line(Lt *t, Hld *h) {
    double d1 = h_headlen(h, t->metric);
    if (fabs(t->tol) < fabs(D(h, 0x4b0) - d1) || fabs(t->tol) == fabs(D(h, 0x4b0) - d1)) {
        D(h, 0x4b8) = D(h, 0x4a8); D(h, 0x4c0) = D(h, 0x4b0);
        d1 = h_headlen(h, t->metric);
        D(h, 0x4c8) = D(h, 0x4a8); D(h, 0x4d0) = d1;
        HN(h) = HN(h) + 1;
    }
}
/* MakeGTBEndLine 0x1801828a0 */
static void h_end_line(Lt *t, Hld *h) {
    int n = HN(h);
    double d5 = 0.0;
    HE(h, n)[0] = HE(h, n - 1)[2]; HE(h, n)[1] = HE(h, n - 1)[3];
    int ty = h_type(h);
    if (ty == 1 || B(h, 0x6b0) != 'R') { if (ty != 1) d5 = ins_cr(h->ins, t->metric); }
    else { const double *a = IN_RAD(h->ins, 0); d5 = fabs((D(h, 0x6a0) - a[0]) + a[2]); }
    if (ty == 0) {
        char c = h_shape(h);
        if (strchr("DEMNV", c)) d5 = h_wid(h, t->metric) * 0.5;
        else if (!strchr("BRST", c)) d5 = h_wid(h, t->metric) - d5;
        else d5 = h_wid(h, t->metric);
    } else if (ty == 3) {
        double d2 = h_shank(h, t->metric), d3 = h_wid(h, t->metric);
        d5 = (d3 + d2 * 0.5) - d5;
        d2 = D(h, 0x6a0);
        d3 = h_sidece(h, 0);
        if (fabs(t->tol) < fabs(d3 - 0.0) || fabs(t->tol) == fabs(d3 - 0.0)) {
            d3 = HE(h, HN(h))[0];
            double d4 = h_shank(h, t->metric);
            if ((d5 + d2) - d3 < d4) {
                HE(h, HN(h))[0] = (d5 + d2) - h_shank(h, t->metric);
                if (0 < HN(h)) { HE(h, HN(h) - 1)[2] = HE(h, HN(h))[0]; HE(h, HN(h) - 1)[0] = HE(h, HN(h))[0]; }
                if (1 < HN(h)) {
                    double q[2], s, u; int ok;
                    l_ints(HE(h, HN(h) - 2), HE(h, HN(h) - 1), q, &s, &u, &ok, t->tol);
                    if (ok) { HE(h, HN(h) - 2)[2] = q[0]; HE(h, HN(h) - 2)[3] = q[1]; HE(h, HN(h) - 1)[0] = q[0]; HE(h, HN(h) - 1)[1] = q[1]; }
                }
            }
        }
    } else if (ty == 1) d5 = strchr("IAi", h_shape(h)) ? h_shank(h, t->metric) : h_wid(h, t->metric);
    else d5 = 0.0;                                         /* types 2 / 4 do not reach here */
    n = HN(h);
    HE(h, n)[2] = d5 + D(h, 0x6a0);
    HE(h, n)[3] = HE(h, n - 1)[3];
    D(h, 0x6f0) = HE(h, n)[0]; D(h, 0x6f8) = HE(h, n)[1];
    D(h, 0x6e0) = HE(h, n)[2]; D(h, 0x6e8) = HE(h, n)[3];
    HN(h) = HN(h) + 1;
}
/* MakeGTBLSChamfer 0x180182e70 */
static void h_ls_chamfer(Lt *t, Hld *h) {
    double d2 = 0.0, d3;
    int ty = h_type(h), go = 0;
    if (ty == 0) {
        if (h_shape(h) == 'Q') { const double *e = HE(h, HN(h) - 1); d3 = e[2] - e[0]; d2 = e[3] - e[1]; go = 1; }
    } else if (ty == 3) { const double *e = HE(h, HN(h) - 1); d2 = e[2] - e[0]; d3 = e[3] - e[1]; go = 1; }
    if (go) d2 = sqrt(d2 * d2 + d3 * d3) - h_shank(h, t->metric);
    double o[4]; int ok;
    chamfer_ln_2d(t->tol, HE(h, HN(h) - 2), HE(h, HN(h) - 1), o, d2, d2, 0, 1, &ok);
    if (ok) {
        int n = HN(h);
        memcpy(HE(h, n), HE(h, n - 1), 4 * sizeof(double));
        memcpy(HE(h, n - 1), o, 4 * sizeof(double));
        HN(h) = HN(h) + 1;
    }
}
/* MakeGTBRSLine 0x180183230 */
static void h_rs_line(Hld *h) {
    int n = HN(h);
    HE(h, n)[0] = HE(h, n - 1)[2]; HE(h, n)[1] = HE(h, n - 1)[3];
    B(h, 0x710) = 0;
    char c = h_shape(h);
    if (h_type(h) == 0 && (c == 'K' || c == 'Y')) B(h, 0x710) = 1;
    if (h_type(h) == 3 && (c == 'K' || c == 'P')) B(h, 0x710) = 1;
    double d4;
    if (B(h, 0x710) == 0) {
        double d3 = HE(h, HN(h))[0], d1 = D(h, 0x6a0);
        d4 = tan(h_endce(h, 1));
        d4 = d4 * (d3 - d1);
    } else d4 = sin(h_endce(h, 1)) * D(h, 0x708);
    double *e = HE(h, HN(h));
    e[3] = d4 + D(h, 0x6a8);
    e[2] = e[0];
    HN(h) = HN(h) + 1;
}
/* MakeGTBHorizLine 0x180182de0 */
static void h_horiz_line(Lt *t, Hld *h) {
    (void)t;
    if (B(h, 0x710) == 0) return;
    int n = HN(h);
    HE(h, n)[0] = HE(h, n - 1)[2]; HE(h, n)[1] = HE(h, n - 1)[3];
    double d3 = cos(h_endce(h, 1));
    double y = HE(h, n)[1];
    HE(h, n)[2] = d3 * D(h, 0x708) + D(h, 0x6a0);
    HE(h, n)[3] = y;
    HN(h) = HN(h) + 1;
}
/* MakeGTBEndCELine 0x180182850 */
static void h_end_ce_line(Hld *h) {
    int n = HN(h);
    HE(h, n)[0] = HE(h, n - 1)[2]; HE(h, n)[1] = HE(h, n - 1)[3];
    HE(h, n)[2] = D(h, 0x6a0); HE(h, n)[3] = D(h, 0x6a8);
    HN(h) = HN(h) + 1;
}
/* MakeGTBRSChamfer 0x1801830a0 */
static void h_rs_chamfer(Lt *t, Hld *h) {
    int f = B(h, 0x710) != 0, n = HN(h), s9 = f + 1;
    double wd = h_chamfwd(h, t->metric), ht = h_chamfht(h, t->metric), o[4]; int ok;
    chamfer_ln_2d(t->tol, HE(h, n - (f + 2)), HE(h, n - s9), o, ht, wd, 0, 1, &ok);
    if (ok) {
        n = HN(h);
        memcpy(HE(h, n), HE(h, n - 1), 4 * sizeof(double));
        if (B(h, 0x710)) memcpy(HE(h, n - 1), HE(h, n - 2), 4 * sizeof(double));
        memcpy(HE(h, HN(h) - s9), o, 4 * sizeof(double));
        HN(h) = HN(h) + 1;
    }
}
/* MakeGTBShank 0x180183350 */
static void h_shank_lines(Lt *t, Hld *h) {
    double d12 = h_len(h, t->metric);
    int n = HN(h);
    HE(h, n)[0] = D(h, 0x6e0); HE(h, n)[1] = D(h, 0x6e8);
    double x = D(h, 0x6e0);
    HE(h, n)[3] = d12; HE(h, n)[2] = x;
    HN(h) = HN(h) + 1;
    d12 = h_shank(h, t->metric);
    n = HN(h);
    HE(h, n)[0] = HE(h, n - 1)[2]; HE(h, n)[1] = HE(h, n - 1)[3];
    double y = HE(h, n)[1];
    HE(h, n)[2] = HE(h, n)[0] - d12;
    HE(h, n)[3] = y;
    if (B(h, 0x71c)) {                                     /* the trimmed length (SetTrimLength: MakeGeo(param 1) only) */
        n = HN(h);
        double d13 = d12 * 0.1, d2 = HE(h, n - 1)[3];
        HE(h, n)[3] = d2;
        double d14 = HE(h, n - 1)[2] - d12 * 0.5, d11 = d13 + d14;
        d14 = d14 - d13;
        HE(h, n)[2] = d11;
        HN(h) = HN(h) + 1; n = HN(h);
        HE(h, n)[0] = HE(h, n - 1)[2]; HE(h, n)[1] = HE(h, n - 1)[3];
        HE(h, n)[2] = d11 - d13 * 0.5; HE(h, n)[3] = d2 - d13;
        HN(h) = HN(h) + 1; n = HN(h);
        HE(h, n)[0] = HE(h, n - 1)[2]; HE(h, n)[1] = HE(h, n - 1)[3];
        HE(h, n)[3] = d13 + d2; HE(h, n)[2] = d14 + d13 * 0.5;
        HN(h) = HN(h) + 1; n = HN(h);
        HE(h, n)[0] = HE(h, n - 1)[2]; HE(h, n)[1] = HE(h, n - 1)[3];
        HE(h, n)[3] = d2; HE(h, n)[2] = d14;
        HN(h) = HN(h) + 1; n = HN(h);
        HE(h, n)[0] = HE(h, n - 1)[2]; HE(h, n)[1] = HE(h, n - 1)[3];
        d11 = D(h, 0x6e0);
        HE(h, n)[3] = d2; HE(h, n)[2] = d11 - d12;
    }
    HN(h) = HN(h) + 1;
    n = HN(h);
    HE(h, n)[0] = HE(h, n - 1)[2]; HE(h, n)[1] = HE(h, n - 1)[3];
    HE(h, n)[3] = D(h, 0x6e8);
    HE(h, n)[2] = HE(h, n)[0];
    HN(h) = HN(h) + 1;
    n = HN(h);
    double ex = HE(h, n - 1)[2];
    if (ex < D(h, 0x6f0)) {
        double d = fabs(D(h, 0x6f0) - ex);
        if (fabs(t->tol) < d || fabs(t->tol) == d) {
            HE(h, n)[0] = HE(h, n - 1)[2]; HE(h, n)[1] = HE(h, n - 1)[3];
            HE(h, n)[2] = D(h, 0x6f0); HE(h, n)[3] = D(h, 0x6f8);
            HN(h) = HN(h) + 1;
        }
    }
}
/* HOLDERCLASS::MakeGTBHolder 0x180182cc0 (the offset / straight / back-boring holders refused before) */
static void h_make_gtb_holder(Lt *t, Hld *h) {
    h_set_side_ce_lgth(t, h);
    h_set_end_ce_lgth(h);
    h_side_ce_line(t, h);
    h_ls_line(t, h);
    h_end_line(t, h);
    h_ls_chamfer(t, h);
    h_rs_line(h);
    h_horiz_line(t, h);
    h_end_ce_line(h);
    h_rs_chamfer(t, h);
    h_shank_lines(t, h);
    for (int s = 0; s < HN(h); s++) {
        const double *e = HE(h, s);
        if (p2_equal(&e[0], &e[2], t->tol)) { HN(h) = 0; return; }
    }
}
/* ================================================================== grooving tools (tool type 2), ported 2026-12-02
   GRVINSERTCLASS: the GRVINSERT info = INSERTCLASS +0x158 (GrvPtr 0x14fa90; the GRVINSERTCLASS ctor 0x14b3e0 keeps it at +0x998) = the
   LATHETOOL body +0xa8 +0x150 (SetInfo 0x180158390's case 2 copies body +0xa8 .. +0x298 into the insert info, as for types 0 / 3) */
static double grv_cutlgth(Ins *n, int m) { double d = D(n, 0x158); return m ? d * 25.4 : d; }   /* CutLgth(char) 0x14dd10: GRV +0 */
static double grv_shankwd(Ins *n, int m) { double d = D(n, 0x160); return m ? d * 25.4 : d; }   /* ShankWd(char) 0x15c810: GRV +8 */
static double grv_angle(Ins *n) { return D(n, 0x178); }                                          /* Angle 0x14c2e0: GRV +0x20 (degrees) */
static double ins_wid(Ins *n, int m) { double d = D(n, 0x78); return m ? d * 25.4 : d; }        /* INSERTCLASS::Width(char) 0x18015d660 */
static void ins_set_holder_init_pt(Ins *n, const double *p) { D(n, 0x970) = p[0]; D(n, 0x978) = p[1]; }   /* SetHolderInitPt 0x18018f9c0 */
/* GRVINSERTCLASS::MakeSvk5NRGeo 0x180188f60 (shapes n / r: MakeGeo passes only "nrpu" to MakeSvkGeo 0x180189a10) */
static int grv_make_svk5nr(Lt *t, Ins *n) {
    double tol = t->tol;
    int m = t->metric, ok;
    IN_NE(n) = 0; IN_NR(n) = 0;                            /* the undefined4 write at +0x948 */
    double L = ins_len(n, m), CL = grv_cutlgth(n, m), W = ins_wid(n, m), SW = grv_shankwd(n, m), CR = ins_cr(n, m);
    double ang = grv_angle(n) * 0.01745329251994329;
    double s2 = sin(0.03490658503988658), t2 = tan(0.03490658503988658);
    double r18 = ((CL - CR) - s2 * CR) * t2;
    double W2 = W - CR * 2.0;
    double d11 = tan(ang) * W2;
    double d10 = ((CL - d11) - CR) - s2 * CR;
    double r10 = t2 * d10;
    double r20 = cos(0.03490658503988658) * CR;
    double d5 = ((r20 * 2.0 + W2) - r18) - r10, d13;
    if (SW <= d5) {
        d13 = (d5 - SW) * 0.5;
        double c = cos(1.6057029118347825);
        d13 = sqrt(d13 * 2.0 * d13 * (1.0 - c));
        d13 = d13 * (sin(0.8028514559173918) / sin(1.5358897417550095));
    } else { d13 = 0.0; SW = d5; }
    double *P = PD(n, 0x950);
    double q138[2] = { W2 + P[0], d11 + P[1] };
    if (tol <= CR && CR != tol) {
        double *a0 = IN_RAD(n, 0), *a1 = IN_RAD(n, 1);
        a0[2] = CR; a0[3] = hexd(0x4008da7e39bae2a3ULL); a0[0] = P[0]; a0[1] = P[1]; a0[4] = ang + 1.6057029118347825;
        a1[2] = CR; a1[0] = q138[0]; a1[1] = q138[1]; a1[4] = 1.6057029118347825 - ang; a1[3] = ang + 4.712388980384689;
        IN_NR(n) = 2;
    }
    double *e = IN_EDGE(n, 0);
    if (CR < tol || CR == tol) { e[0] = P[0]; e[1] = P[1]; }
    else rtheta_to_xy(P, CR, ang + 4.712388980384689, &e[0]);
    e[2] = W2 + e[0]; e[3] = d11 + e[1];
    IN_NE(n) = IN_NE(n) + 1;
    e = IN_EDGE(n, IN_NE(n));
    if (CR < tol || CR == tol) { e[0] = q138[0]; e[1] = q138[1]; }
    else rtheta_to_xy(q138, CR, 0.03490658503988658, &e[0]);
    e[2] = e[0] - r10; e[3] = d10 + e[1];
    IN_NE(n) = IN_NE(n) + 1;
    e = IN_EDGE(n, IN_NE(n));
    e[0] = IN_EDGE(n, IN_NE(n) - 1)[2]; e[1] = IN_EDGE(n, IN_NE(n) - 1)[3];
    e[2] = (P[0] - r20) + r18; e[3] = e[1];
    double f8[4]; memcpy(f8, e, sizeof f8);                /* local_f8 .. uStack_e0: this edge before the fillets */
    if (tol <= d13 && d13 != tol) {
        fillet_line_line_2d(t, IN_EDGE(n, IN_NE(n) - 1), e, IN_RAD(n, IN_NR(n)), d13, 0, 1, &ok);
        if (ok) IN_NR(n) = IN_NR(n) + 1;
    }
    double q128[2] = { e[0], e[1] }, q118[2] = { e[0], (P[1] - CR) + L };
    if (!p2_equal(q128, q118, tol)) {
        e = IN_EDGE(n, IN_NE(n));
        e[0] = q128[0]; e[1] = q128[1]; e[2] = q118[0]; e[3] = q118[1];
        IN_NE(n) = IN_NE(n) + 1;
        e = IN_EDGE(n, IN_NE(n));
        e[0] = IN_EDGE(n, IN_NE(n) - 1)[2]; e[1] = IN_EDGE(n, IN_NE(n) - 1)[3];
        e[2] = e[0] - SW; e[3] = (P[1] - r20) + L;
        IN_NE(n) = IN_NE(n) + 1;
        e = IN_EDGE(n, IN_NE(n));
        e[0] = IN_EDGE(n, IN_NE(n) - 1)[2]; e[1] = IN_EDGE(n, IN_NE(n) - 1)[3];
        e[3] = f8[1]; e[2] = e[0];
    }
    IN_NE(n) = IN_NE(n) + 1;
    e = IN_EDGE(n, IN_NE(n));
    e[0] = f8[2]; e[1] = f8[3];
    if (CR < tol || CR == tol) { e[2] = P[0]; e[3] = P[1]; }
    else rtheta_to_xy(P, CR, 3.1066860685499065, &e[2]);
    double hp[2];
    ok = 0;
    if (tol <= d13 && d13 != tol) fillet_line_line_2d(t, f8, e, IN_RAD(n, IN_NR(n)), d13, 0, 1, &ok);
    if (!ok) { hp[0] = e[0]; hp[1] = e[1]; }
    else { IN_NR(n) = IN_NR(n) + 1; hp[0] = f8[2]; hp[1] = f8[3]; }
    IN_NE(n) = IN_NE(n) + 1;
    ins_set_holder_init_pt(n, hp);
    if (t->bad) return 0;
    for (int s = 0; s < IN_NE(n); s++) { double *x = IN_EDGE(n, s); if (p2_equal(&x[0], &x[2], tol)) return 0; }
    for (int s = 0; s < IN_NE(n); s++) { double *x = IN_EDGE(n, s); x[0] = x[0] * -1.0; x[2] = x[2] * -1.0; }
    for (int s = 0; s < IN_NR(n); s++) {
        double *a = IN_RAD(n, s);
        a[0] = a[0] * -1.0;
        a[3] = 3.141592653589793 - a[3];
        restrict_angle(0.0, 6.283185307179586, &a[3]);
        a[4] = a[4] * -1.0;
    }
    double rx, ry;
    if (CR < tol || CR == tol) { rx = D(n, 0x548); ry = D(n, 0x550); }
    else { rx = D(n, 0x7e0); ry = D(n, 0x7e8); }
    double dy = P[1] - ry, dx = P[0] - rx;
    for (int s = 0; s < IN_NE(n); s++) { double *x = IN_EDGE(n, s); x[0] = dx + x[0]; x[1] = dy + x[1]; x[2] = dx + x[2]; x[3] = dy + x[3]; }
    for (int s = 0; s < IN_NR(n); s++) { double *a = IN_RAD(n, s); a[0] = dx + a[0]; a[1] = dy + a[1]; }
    return 1;
}
/* GRVINSERTCLASS::MakeGeo 0x180184940: shape in "nrpu" -> MakeSvkGeo 0x180189a10 (n / r: MakeSvk5NRGeo; p: MakeSvk4PGeo 0x180188950;
   u: MakeSvk4UGeo 0x180188c00), else MakeTNGeo */
static int grv_make_geo(Lt *t, Ins *n, const double *p) {
    D(n, 0x950) = p[0]; D(n, 0x958) = p[1];
    char c = ins_shape(n);
    if (c == 'n' || c == 'r') return grv_make_svk5nr(t, n);
    if (c == 'p' || c == 'u') { ERR(t, "lathe tool: grooving insert %c (GRVINSERTCLASS::MakeSvk4%cGeo %s) NOT PORTED", c, c == 'p' ? 'P' : 'U', c == 'p' ? "0x180188950" : "0x180188c00"); return 0; }
    ERR(t, "lathe tool: grooving insert %c (GRVINSERTCLASS::MakeTNGeo 0x18018a1e0) NOT PORTED", c);
    return 0;
}
/* HOLDERCLASS::SetGroovingPrm 0x18018f980 (+0x6b8 := +0x6d0: Hld.ins is the grooving insert already) */
static void h_set_grooving(Lt *t, Hld *h) { SET_ENDCE(0.0); SET_CHAMFWD(0.0); SET_CHAMFHT(0.0); }
static double h_headwd(Hld *h, int m) { double d = D(h, 0x98); return m ? d * 25.4 : d; }   /* HeadWd(char) 0x18014fc70 */
/* HOLDERCLASS::MakeOffsetGroovingHolder 0x180187530 */
static void h_offset_grooving(Lt *t, Hld *h) {
    double tol = t->tol, atol = fabs(t->tol);
    int m = t->metric;
    Ins *n = h->ins;
    double x0 = D(n, 0x970), y0 = D(n, 0x978);            /* INSERTCLASS::GetHolderInitPt 0x17e970 */
    double d4 = strchr("nrpu", ins_shape(n)) ? x0 - (h_headwd(h, m) - grv_shankwd(n, m)) * 0.5 : x0;
    double d5 = h_len(h, m) - y0;
    if (fabs(D(h, 0x6a8) - 0.0) < atol) d5 = d5 - ins_cr(n, m);
    double d6 = h_headlen(h, m), d24 = h_shank(h, m), d7 = h_headwd(h, m), d8 = h_sidece(h, 1), d10 = 0.0, d11, d27;
    if (I(n, 0x58) == 5) d10 = tan(grv_angle(n) * 0.01745329251994329) * (ins_wid(n, m) - ins_cr(n, m) * 2.0);   /* ShapeIndex 5 */
    double d9 = d8 - 1.570796326794896;
    if (atol < fabs(d9) || atol == fabs(d9)) { d11 = d24 - d7; d27 = tan(d8) * d11; }
    else { d27 = 1e+30; d11 = 0.0; }
    int b12 = 1;
    double d26 = d27 + d6, d25 = d6;
    if (d26 < d5) d25 = d26;
    d25 = d25 - d10;
    double *e = HE(h, 0);
    e[0] = d4; e[1] = y0; e[2] = d4; e[3] = d25;
    if (atol < fabs(y0 - d6) || atol == fabs(y0 - d6)) HN(h) = HN(h) + 1;
    else { b12 = 0; if (atol < fabs(D(h, 0x4a0) - d25) || atol == fabs(D(h, 0x4a0) - d25)) HN(h) = HN(h) + 1; }
    d8 = d8 - 0.0;
    e = HE(h, HN(h)); e[2] = d4; e[0] = d4; e[1] = d25; e[3] = y0 + d5;
    HN(h) = HN(h) + 1;
    e = HE(h, HN(h)); e[0] = HE(h, HN(h) - 1)[2]; e[1] = HE(h, HN(h) - 1)[3];
    e[2] = d4 + d24; e[3] = y0 + d5;
    HN(h) = HN(h) + 1;
    e = HE(h, HN(h)); e[0] = HE(h, HN(h) - 1)[2]; e[1] = HE(h, HN(h) - 1)[3];
    e[2] = e[0]; e[3] = d25;
    HN(h) = HN(h) + 1;
    if (atol < fabs(d8) || atol == fabs(d8)) {
        e = HE(h, HN(h)); e[0] = HE(h, HN(h) - 1)[2]; e[1] = HE(h, HN(h) - 1)[3];
        e[2] = D(h, 0x4a8); e[3] = D(h, 0x4b0);
        HN(h) = HN(h) + 1;
    }
    if (d26 < d5) {
        int st = atol < fabs(d8) || atol == fabs(d8);       /* the previous edge's start, else its end */
        double sx = HE(h, HN(h) - 1)[st ? 0 : 2], sy = HE(h, HN(h) - 1)[st ? 1 : 3];
        e = HE(h, HN(h)); e[0] = sx; e[1] = sy;
        e[2] = e[0] - d11; e[3] = e[1] - d27;
        HN(h) = HN(h) + 1;
        d24 = d7;
    }
    if (fabs(d8) <= atol && atol != fabs(d8)) {
        e = HE(h, HN(h)); e[0] = HE(h, HN(h) - 1)[2]; e[1] = HE(h, HN(h) - 1)[3];
        e[2] = D(h, 0x4a8); e[3] = d25;
        HN(h) = HN(h) + 1;
    }
    if (b12) {
        int st = (fabs(d8) <= atol && atol != fabs(d8)) || (fabs(d9) <= atol && atol != fabs(d9));
        double sx = HE(h, HN(h) - 1)[st ? 0 : 2], sy = HE(h, HN(h) - 1)[st ? 1 : 3];
        e = HE(h, HN(h)); e[0] = sx; e[1] = sy;
        if (y0 < e[1] || y0 == e[1]) { e[2] = d4 + d24; e[3] = y0 - d10; }
        else { e[2] = d4; e[3] = e[1]; }
        HN(h) = HN(h) + 1;
    }
    double px = HE(h, HN(h) - 1)[2], py = HE(h, HN(h) - 1)[3];
    if (atol < fabs(px - d4) || atol == fabs(px - d4) || atol < fabs(py - y0) || atol == fabs(py - y0)) {
        e = HE(h, HN(h)); e[0] = px; e[1] = py; e[2] = d4; e[3] = y0 - d10;
        HN(h) = HN(h) + 1;
        if (tol <= d10 && d10 != tol) {
            e = HE(h, HN(h)); e[0] = HE(h, HN(h) - 1)[2]; e[1] = HE(h, HN(h) - 1)[3]; e[2] = d4; e[3] = y0;
            HN(h) = HN(h) + 1;
        }
    }
}
/* HOLDERCLASS::MakeStraightGroovingHolder 0x180188100 */
static void h_straight_grooving(Lt *t, Hld *h) {
    double atol = fabs(t->tol); int m = t->metric; Ins *n = h->ins;
    double x0 = D(n, 0x970), y0 = D(n, 0x978);            /* INSERTCLASS::GetHolderInitPt */
    double d5 = strchr("nrpu", ins_shape(n)) ? x0 - (h_headwd(h, m) - grv_shankwd(n, m)) * 0.5 : x0;
    double d6 = h_len(h, m) - y0;
    if (fabs(D(h, 0x6a8) - 0.0) < atol) d6 = d6 - ins_cr(n, m);
    double d7 = h_headlen(h, m), d8 = h_shank(h, m), d9 = h_headwd(h, m), d10 = h_sidece(h, 1), d12 = 0.0, d13, d27, *e;
    if (I(n, 0x58) == 5) d12 = tan(grv_angle(n) * 0.01745329251994329) * (ins_wid(n, m) - ins_cr(n, m) * 2.0);
    double d11 = d10 - 1.570796326794896;
    if (atol <= fabs(d11)) { d13 = (d8 - d9) * 0.5; d27 = tan(d10) * d13; } else { d27 = 1e+30; d13 = 0.0; }
    int b14 = 1; double d26 = d7 - d12, hw;
    e = HE(h, 0); e[0] = d5; e[1] = y0; e[2] = d5; e[3] = d26;
    if (atol <= fabs(y0 - d7)) HN(h) = HN(h) + 1;
    else { b14 = 0; if (atol <= fabs(e[1] - d26)) HN(h) = HN(h) + 1; }
    int tapered = d27 + d7 < d6;
    if (!tapered) hw = d8;
    else {
        hw = d9;
        e = HE(h, HN(h)); e[0] = d5; e[1] = d26; e[2] = e[0] - d13; e[3] = d27 + e[1];
        HN(h) = HN(h) + 1;
    }
    e = HE(h, HN(h));
    if (HN(h) == 0) { e[0] = d5; e[1] = d26; } else { e[0] = e[-2]; e[1] = e[-1]; }
    e[2] = e[0]; e[3] = y0 + d6;
    int s2 = HN(h);
    HN(h) = HN(h) + 1;
    e = HE(h, HN(h)); e[0] = e[-2]; e[1] = e[-1]; e[2] = (d5 + d8) - d13; e[3] = y0 + d6;
    HN(h) = HN(h) + 1;
    e = HE(h, HN(h)); e[0] = e[-2]; e[1] = e[-1]; e[2] = e[0]; e[3] = HE(h, HN(h) - 2)[1];   /* +0x460 + 32 n: edge n - 2's start y */
    HN(h) = HN(h) + 1;
    d10 = d10 - 0.0;
    if (atol <= fabs(d10)) {
        e = HE(h, HN(h)); e[0] = e[-2]; e[1] = e[-1]; e[2] = HE(h, s2)[0]; e[3] = HE(h, s2)[1];
        HN(h) = HN(h) + 1;
    }
    if (tapered) {
        e = HE(h, HN(h));
        if (atol <= fabs(d10)) { e[0] = e[-4]; e[1] = e[-3]; } else { e[0] = e[-2]; e[1] = e[-1]; }
        e[2] = e[0] - d13; e[3] = e[1] - d27;
        HN(h) = HN(h) + 1;
    }
    if (fabs(d10) < atol) {
        e = HE(h, HN(h)); e[0] = e[-2]; e[1] = e[-1]; e[2] = HE(h, 0)[2]; e[3] = d26;
        HN(h) = HN(h) + 1;
    }
    if (b14) {
        e = HE(h, HN(h));
        if (fabs(d10) < atol || fabs(d11) < atol) { e[0] = e[-4]; e[1] = e[-3]; } else { e[0] = e[-2]; e[1] = e[-1]; }
        if (y0 <= e[1]) { e[2] = d5 + hw; e[3] = y0 - d12; } else { e[2] = d5; e[3] = e[1]; }
        HN(h) = HN(h) + 1;
    }
    e = HE(h, HN(h));
    if (atol <= fabs(e[-2] - d5) || atol <= fabs(e[-1] - y0)) {
        e[0] = e[-2]; e[1] = e[-1]; e[2] = d5; e[3] = y0 - d12;
        HN(h) = HN(h) + 1;
        if (t->tol <= d12 && d12 != t->tol) {
            e = HE(h, HN(h)); e[0] = e[-2]; e[1] = e[-1]; e[2] = d5; e[3] = y0;
            HN(h) = HN(h) + 1;
        }
    }
}
/* HOLDERCLASS::MakeGroovingHolder 0x180185cf0 (Offset 'O', with LtgIn.more Straight 'S'; ID-Face 'I' 'F' refused by ltg_make) */
static void h_make_grooving_holder(Lt *t, Hld *h) {
    HN(h) = 0;
    if (h_shape(h) == 'O') h_offset_grooving(t, h);
    else if (h_shape(h) == 'S') h_straight_grooving(t, h);
    for (int s = 0; s < HN(h); s++) { const double *e = HE(h, s); if (p2_equal(&e[0], &e[2], t->tol)) { HN(h) = 0; return; } }
}
/* HOLDERCLASS::MakeDrillingHolder 0x180181d40 */
static void h_drilling_holder(Lt *t, Hld *h) {
    int m = t->metric; double L = h_len(h, m), hl = h_headlen(h, m), ch = h_chamfht(h, m), hw = h_headwd(h, m), cw = h_chamfwd(h, m), *e;
    HN(h) = 0;
    double y = L - hl, x = hw * -0.5;
    D(h, 0x6a8) = y; D(h, 0x6a0) = x;
    e = HE(h, 0); e[0] = cw + x; e[1] = y; e[2] = x; e[3] = ch + y;
    if (!p2_equal(&e[0], &e[2], t->tol)) HN(h) = HN(h) + 1;
    e = HE(h, HN(h)); e[0] = x; e[1] = ch + y; e[2] = x; e[3] = hl + y; HN(h) = HN(h) + 1;
    e = HE(h, HN(h)); e[0] = e[-2]; e[1] = e[-1]; e[2] = hw + x; e[3] = hl + y; HN(h) = HN(h) + 1;
    e = HE(h, HN(h)); e[0] = e[-2]; e[1] = e[-1]; e[2] = hw + x; e[3] = ch + y; HN(h) = HN(h) + 1;
    e = HE(h, HN(h)); e[0] = e[-2]; e[1] = e[-1]; e[2] = (hw + x) - cw; e[3] = y;
    if (!p2_equal(&e[0], &e[2], t->tol)) HN(h) = HN(h) + 1;
    e = HE(h, HN(h)); e[0] = e[-2]; e[1] = e[-1]; e[2] = HE(h, 0)[0]; e[3] = HE(h, 0)[1]; HN(h) = HN(h) + 1;
    for (int s = 0; s < HN(h); s++) { e = HE(h, s); if (p2_equal(&e[0], &e[2], t->tol)) { HN(h) = 0; return; } }
}
/* HOLDERCLASS::MakeGeo 0x180184be0 (types 0 / 1 / 3: MakeGTBHolder; 2: MakeGroovingHolder; 4: MakeDrillingHolder; CalcInitPoint
   0x18017b560 for type 2 = P, LAB_18017bdb3; for type 4 a point MakeDrillingHolder writes over) */
static int h_make_geo(Lt *t, Hld *h, const double *p) {
    HN(h) = 0;
    h_calc_init_point(t, h, p);
    if (h_type(h) == 4) { h_drilling_holder(t, h); return 1; }
    if (h_type(h) == 2) h_make_grooving_holder(t, h);
    else h_make_gtb_holder(t, h);
    return 1;
}

/* ================================================================== LATHETOOLCLASS (Lt) */
static int lt_type(Lt *t) { return B(t, 0x760) ? 5 : B(t, 0x1f8); }                  /* ToolType 0x18015cd60 */
static int lt_top(Lt *t) { int v = B(t, 0x761); return v == 1 || v == 3 || v == 4; }    /* TopTurret 0x18015cd80: is_turret_top mccore 0x1800344b0 */
static int lt_comp(Lt *t) { if (I(t, 0x848) == 0) I(t, 0x848) = 2; return I(t, 0x848); }   /* CompStatus 0x18014dc90 */
static char lt_hshape(Lt *t) { return (char)t->m[I(t, 0x380) + 0x321]; }               /* this[this+0x380 + 0x321] (Orient) */

static const short tbl_inv[9] = { 1, 3, 4, 1, 2, 7, 8, 5, 6 };      /* DAT_18030fc58 (read from the dll) */
static const short tbl_cw[9] = { 1, 2, 1, 4, 3, 6, 5, 8, 7 };       /* DAT_18030fc70 */
static const short tbl_sp[9] = { 1, 2, 1, 4, 3, 6, 5, 8, 7 };       /* DAT_18030fc88 */
static short tbl(const short *tb, int k, Lt *t, const char *nm) {
    if (k < 0 || k > 8) { ERR(t, "lathe tool: orientation %d out of the %s table (ModifyToolOrientWithUserDefinedQuadrant 0x1801531f0) NOT DECODED", k, nm); return (short)k; }
    return tb[k];
}
/* ToolQuadrantToOrientMap (FUN_18028a750 ctor -> FUN_18028ad30 InitMap(orientation o), a hash map quadrant -> { o, orientation
   (+0x1a, GetToolOrientationByQuadrant FUN_18028abf0), offset angle in degrees (+0x20, OffsetAngle FUN_18028b830) }). Key 0 =
   { o, o, 0.0 }; keys 1 .. 4 per o as InitMap writes them (0x4056800000000000 = 90, 0x4066800000000000 = 180, 0xc0568.. = -90,
   0xc0668.. = -180). InitMap clamps o to 1 .. 8; both lookups clamp the quadrant to 4 */
static const struct { short o; double a; } qmap[9][4] = {
    { { 0, 0 }, { 0, 0 }, { 0, 0 }, { 0, 0 } },
    { { 1, 0.0 }, { 6, -90.0 }, { 3, 180.0 }, { 8, 90.0 } },      /* o 1 */
    { { 5, 90.0 }, { 2, 0.0 }, { 7, -90.0 }, { 4, 180.0 } },      /* o 2 */
    { { 1, 180.0 }, { 6, 90.0 }, { 3, 0.0 }, { 8, -90.0 } },      /* o 3 */
    { { 5, -90.0 }, { 2, 180.0 }, { 7, 90.0 }, { 4, 0.0 } },      /* o 4 */
    { { 5, 0.0 }, { 2, -90.0 }, { 7, -180.0 }, { 4, 90.0 } },     /* o 5 */
    { { 1, 90.0 }, { 6, 0.0 }, { 3, -90.0 }, { 8, 180.0 } },      /* o 6 */
    { { 5, 180.0 }, { 2, 90.0 }, { 7, 0.0 }, { 4, -90.0 } },      /* o 7 */
    { { 1, -90.0 }, { 6, -180.0 }, { 3, 90.0 }, { 8, 0.0 } },     /* o 8 */
};
static int qclamp_o(int o) { return o < 1 ? 1 : 8 < o ? 8 : o; }
static short qmap_orient(int o, int q) { o = qclamp_o(o); if (4 < q) q = 4; return q == 0 ? (short)o : qmap[o][q - 1].o; }
static double qmap_angle(int o, int q) { o = qclamp_o(o); if (4 < q) q = 4; return q == 0 ? 0.0 : qmap[o][q - 1].a; }

/* LATHETOOLCLASS::Orient 0x180153db0 (P3 = param_3: ModifyOrient 0x180152a50) */
static short lt_orient3(Lt *t, int p1, int p2, int p3) {
    int L = I(t, 0x42c) != 0, V = I(t, 0x430) != 0, ty = lt_type(t);
    unsigned char hc = (unsigned char)lt_hshape(t);
    short o = 1;
    if (ty == 5) { ERR(t, "lathe tool: custom tool (CUSTOMLTOOLCLASS::TurretOrient) NOT PORTED"); return 1; }
    if (!lt_top(t)) {
        int grv = 0;
        if (ty == 1) grv = !((((unsigned)(signed char)hc + 0xbfU) & 0xd7) != 0 || hc == 'a');
        if (ty == 2) grv = hc == 'I' || hc == 'F';
        if ((ty == 1 || ty == 2) && grv) o = V ? (short)(6 - L) : (short)(L + 1);   /* LAB_180153f90 */
        else if (ty <= 2) o = V ? (short)(4 - L) : (short)(L + 7);
        else if (ty == 3) {
            if (!V) o = hc == 'X' ? (short)(6 - L) : (short)(L + 5);
            else o = hc == 'X' ? (short)(L + 1) : (short)(2 - L);
            if (p1 && 4 < o) o = o - 4;
        } else if (ty == 4) o = V ? 4 : 8;
        else o = 4;
    } else {
        int grv = 0;
        if (ty == 1) grv = !((((unsigned)(signed char)hc + 0xbfU) & 0xd7) != 0 || hc == 'a');
        if (ty == 2) grv = hc == 'I' || hc == 'F';
        if ((ty == 1 || ty == 2) && grv) o = V ? (short)(L + 7) : (short)(4 - L);   /* LAB_180153e49 */
        else if (ty <= 2) o = V ? (short)(L + 1) : (short)(6 - L);
        else if (ty == 3) {
            if (!V) { o = hc == 'X' ? (short)(L + 7) : (short)(8 - L); if (p1) o = o - 4; }
            else o = hc != 'X' ? (short)(L + 3) : (short)(4 - L);
        } else if (ty == 4) o = V ? 1 : 5;
        else o = 1;
    }
    /* ModifyOrient 0x180152a50: param_5 (= Orient's param_3) selects ModifyToolOrientAutomatic 0x180152a90, else
       ModifyToolOrientWithUserDefinedQuadrant 0x1801531f0 (o, p1, 0, p2). Both start with the same three tables (the automatic one's
       locals local_80 / local_68 / local_98 hold the values of DAT_18030fc58 / fc70 / fc88) */
    if (B(t, 0x770)) o = tbl(tbl_inv, o, t, "Inverted");                  /* Inverted 0x150bc0 */
    if (I(t, 0x808) == 0) o = tbl(tbl_cw, o, t, "IsCCW");                 /* IsCCW 0x150bd0 (type 5 refused) */
    if (B(t, 0x762)) o = tbl(tbl_sp, o, t, "ActiveSpindle");              /* ActiveSpindle 0x14c2c0 */
    /* UpdateOrientFromOrientAngle 0x18015d360 (o, P1, 0): |+0xbd0| > 90 -> CanForceTurningOrient 0x18014da80 && P1 ? the first table : the
       second (custom tools, type 5, are refused above); as lathe_tool.c orient_s */
    if (90.0 < fabs(D(t, 0xbd0)) && o >= 1 && o <= 8) {
        static const short forced[9] = { 0, 4, 3, 2, 1, 6, 5, 8, 7 }, plain[9] = { 0, 2, 1, 4, 3, 8, 7, 6, 5 };
        int can = ty == 3 || (ty == 1 && (hc == 'A' || hc == 'i' || hc == 'I')) || (ty == 2 && (hc == 'I' || hc == 'F'));
        o = can && p1 ? forced[o] : plain[o];
    }
    if (p3) {
        /* ModifyToolOrientAutomatic 0x180152a90 (2026-12-03): a0 = +0xbc8 + +0x768; the machine group's axis combination +0xbdc, its tool
           group (GroupByClass(2)): none -> o as it is (no machine group at all: the _MCAssert path, also o). Then with |tol| <= |a0|:
           bVar2 = !(MatchParams(2, 0x3e9) || MatchParams(2, 0x3eb)); a0 in radians, restrict_angle(0, 2 pi), snapped to 0 / pi/2 / pi /
           3pi/2 within tol; the orientation turned by the switch below. Then +0xbe0 set: the spindle table (local_98) */
        double a0 = D(t, 0xbc8) + D(t, 0x768);
        if (!t->in || !t->in->have_ctx) {
            if (fabs(t->tol) <= fabs(a0 - 0.0)) { ERR(t, "lathe tool: ModifyToolOrientAutomatic 0x180152a90 with a turret / B angle (machine axis combination) NOT PORTED"); return o; }
            if (B(t, 0xbe0) != 0) { ERR(t, "lathe tool: ModifyToolOrientAutomatic 0x180152a90 with +0xbe0 set (machine axis combination) NOT PORTED"); return o; }
            return o;
        }
        if (t->in->auto_grp == 0) return o;                                   /* lathe_axis.c la_tool_auto_orient: 1 = matched, 2 = not */
        int b2 = t->in->auto_grp == 2; short s8 = o;
        if (fabs(t->tol) <= fabs(a0 - 0.0)) {
            const double H = 1.570796326794896, PI_ = 3.141592653589793, H3 = 4.71238898038469, tl = fabs(t->tol);
            double a = a0 * 0.01745329251994329;
            { double d = a; if (6.283185307179586 < d) { do d += -6.283185307179586; while (6.283185307179586 < d); a = d; }   /* restrict_angle (mccore 0x1804b4440) */
              d = a; if (d < 0.0) { do d += 6.283185307179586; while (d < 0.0); a = d; } }
            if (fabs(a - 0.0) < tl || fabs(a - 6.283185307179586) < tl) a = 0.0;
            else if (fabs(a - H) < tl) a = H;
            else if (fabs(a - PI_) < tl) a = PI_;
            else if (fabs(a - H3) < tl) a = H3;
            /* cases 1..4: [pi/2, pi) -> A, pi (within tol) -> B, (pi, 3pi/2] -> C, else unchanged */
            static const short A4[4][3] = { { 6, 3, 8 }, { 7, 4, 5 }, { 8, 1, 6 }, { 5, 2, 7 } };
            /* cases 5..8: pattern 1 = [pi/2, pi) -> u, [pi, 3pi/2) -> v, 3pi/2 (within tol) -> w; pattern 2 = pi/2 (within tol) -> u,
               (pi/2, pi] -> v, (pi, 3pi/2] -> w; pattern 1 for 5 / 8 with bVar2 and for 6 / 7 without */
            static const short A8[4][3] = { { 2, 7, 4 }, { 3, 8, 1 }, { 4, 5, 2 }, { 1, 6, 3 } };
            if (o >= 1 && o <= 4) {
                const short *v = A4[o - 1];
                if (a < H || PI_ <= a) { if (tl <= fabs(a - PI_)) { if (PI_ < a && a <= H3) s8 = v[2]; } else s8 = v[1]; }
                else s8 = v[0];
            } else if (o >= 5 && o <= 8) {
                const short *v = A8[o - 5];
                int p1 = (o == 5 || o == 8) ? b2 : !b2;
                if (p1) {
                    if (a < H || PI_ <= a) { if (a < PI_ || H3 <= a) { if (fabs(a - H3) < tl) s8 = v[2]; } else s8 = v[1]; }
                    else s8 = v[0];
                } else {
                    if (tl <= fabs(a - H)) { if (a <= H || PI_ < a) { if (PI_ < a && a <= H3) s8 = v[2]; } else s8 = v[1]; }
                    else s8 = v[0];
                }
            }
        }
        if (B(t, 0xbe0) == 0) return s8;
        if (7 < (unsigned short)(s8 - 1)) { ERR(t, "lathe tool: ModifyToolOrientAutomatic 0x180152a90 assert (orientation %d not 1..8)", s8); return s8; }
        return tbl(tbl_sp, s8, t, "ActiveSpindle");                         /* local_98 */
    }
    if (I(t, 0xbdc) != 0 && p2) {
        short s3 = o;
        if (B(t, 0xbd8) != 0) s3 = qmap_orient(o, B(t, 0xbd8));   /* FUN_18028a750 / FUN_18028abf0 (GetToolOrientationByQuadrant) */
        if (7 < (unsigned short)(s3 - 1)) ERR(t, "lathe tool: quadrant orientation %d out of 1..8 (ModifyToolOrientWithUserDefinedQuadrant 0x1801531f0 assert)", s3);
        o = s3;
        if (B(t, 0xbe0) != 0 && (unsigned short)(s3 - 1) < 8) o = tbl(tbl_sp, s3, t, "flip");
    }
    return o;
}
static short lt_orient(Lt *t, int p1, int p2) { return lt_orient3(t, p1, p2, 0); }
/* QuadrantFromOrientation 0x180154450: Orient(1, 1, 1) */
static uint8_t lt_quadrant_from_orient(Lt *t) {
    switch (lt_orient3(t, 1, 1, 1)) {
    case 1: case 5: return 1;
    case 2: case 6: return 2;
    case 3: case 7: return 3;
    case 4: case 8: return 4;
    default: ERR(t, "lathe tool: QuadrantFromOrientation 0x180154450 assert (orientation not 1..8)"); return 0;
    }
}
static int lt_ins_met_flag(Lt *t) { return I(t, 0x1f0); }   /* SetToolCenter / GetToolCenter: this+0x1f0 = the insert's Metric (type 5 refused) */
/* SetToolCenter 0x18015abf0 (threading tools: one of the two is 0, by the holder) */
static void lt_set_center(Lt *t, const double *p0) {
    double p[2] = { p0[0], p0[1] };
    if (lt_type(t) == 1 && t->hld) { char c = h_shape(t->hld); if (c == 'I' || (strchr("CFcf", c) && I(t->hld, 0x118) == 0)) p[1] = 0; else p[0] = 0; }   /* HOLDERCLASS::Vertical: holder info +0x110 */
    if (lt_ins_met_flag(t) != 0) { double x = p[0] * 0.03937007874015748, y = p[1] * 0.03937007874015748; D(t, 0x838) = x; D(t, 0x840) = y; return; }
    D(t, 0x838) = p[0]; D(t, 0x840) = p[1];
}
/* GetToolCenter() 0x18014eec0 */
static void lt_get_center0(Lt *t, double *p) {
    if (lt_ins_met_flag(t) != 0) { p[0] = D(t, 0x838) * 25.4; p[1] = D(t, 0x840) * 25.4; return; }
    p[0] = D(t, 0x838); p[1] = D(t, 0x840);
}
/* GetToolCenter(p, char) 0x18014ef40 */
static void lt_get_center(Lt *t, double *p, int m) {
    if (m) { p[0] = D(t, 0x838) * 25.4; p[1] = D(t, 0x840) * 25.4; return; }
    p[0] = D(t, 0x838); p[1] = D(t, 0x840);
}
/* CalcToolCenter 0x18014d0f0 (types 0 / 2 / 3) */
static void lt_calc_center(Lt *t) {
    double c[2] = { 0, 0 };
    int comp = I(t, 0x848);                                /* CenterComp / TwoPtComp / LTipComp read +0x848 directly */
    if (comp != 1) {
        Ins *n = t->ins;
        double a = ins_cr0(n), r = a, ic = 0.0, d5 = 0.0;
        char sh = ins_shape(n);
        int grv = lt_type(t) == 2;
        /* type 2 (2026-12-02): a = LTipComp ? (Shape in "RVPrpu" ? 0 : CornerRad - Width() / 2 (INSERTCLASS::Width 0x18015d680)) :
           CornerRad; r = CornerRad; then the same orientation / quadrant switch */
        if (lt_type(t) == 1) a = thd_type(n) == 5 || thd_type(n) == 6 ? (I(n, 0x148) ? thd_len(n, THD_FLAT, 1) : thd_len(n, THD_FLAT, 0)) * -0.5 : 0.0;   /* THDINSERTCLASS::FlatWidth() */
        else if (lt_type(t) == 4) a = r = 0.0;
        else if (grv) { if (comp == 4) a = strchr("RVPrpu", sh) ? 0.0 : ins_cr0(n) - (I(n, 0x148) ? D(n, 0x78) * 25.4 : D(n, 0x78)) * 0.5; }
        else if (strchr("PHO", sh) && comp == 3) {
            double k = sh == 'P' ? 5.0 : sh == 'H' ? 6.0 : 8.0;
            ic = ins_ic0(n);
            if (ins_metric(n) == 0) { d5 = tan((6.283185307179586 / k) * 0.5); d5 = d5 * ic; }
            else d5 = ins_len0(n);
        }
        sh = ins_shape(n);
        if (grv) { }
        else if (sh == 'P' && comp == 3) {
            double s = sin(0.9424777960769376), d6 = ic * 0.5, d4 = 1.0 / s - 1.0, cc = cos(0.3141592653589792);
            a = cc * (((d4 * d6 + d6) - d4 * a) - a) + a;
        } else if (sh == 'H' && comp == 3) a = ic * 0.5;
        else if (sh == 'O' && comp == 3) {
            double q = sqrt(d5 * d5 + ic * ic), s = sin(1.178097245096172);
            a = q * 0.5 - (1.0 / s - 1.0) * a;
        }
        if (comp == 4 && !grv && lt_type(t) != 1) a = 0.0;
        switch (lt_orient(t, 1, 1)) {
        case 1: c[0] = a; c[1] = r; break;
        case 2: c[0] = -a; c[1] = r; break;
        case 3: c[0] = -a; c[1] = -r; break;
        case 4: c[0] = a; c[1] = -r; break;
        case 5: c[0] = r; c[1] = a; break;
        case 6: c[0] = -r; c[1] = a; break;
        case 7: c[0] = -r; c[1] = -a; break;
        default: c[0] = r; c[1] = -a; break;
        }
        /* the quadrant +0xbd8 (B axis) replaces it (each case calls Orient(1, 1, 0) again) */
        switch (B(t, 0xbd8)) {
        case 1: if (4 < lt_orient(t, 1, 1)) { c[0] = r; c[1] = a; } else { c[0] = a; c[1] = r; } break;
        case 2: if (4 < lt_orient(t, 1, 1)) { c[0] = -r; c[1] = a; } else { a = -a; c[0] = a; c[1] = r; } break;
        case 3: { short o = lt_orient(t, 1, 1); r = -r; a = -a; if (4 < o) { c[0] = r; c[1] = a; } else { c[0] = a; c[1] = r; } } break;
        case 4: if (4 < lt_orient(t, 1, 1)) { c[0] = r; c[1] = -a; } else { r = -r; c[0] = a; c[1] = r; } break;
        default: break;
        }
    }
    lt_set_center(t, c);
}
/* TurretAngle(1, 1) 0x18015cda0: +0x768 + +0xbc8 + ToolQuadrantToOrientMap(Orient(1, 0, 0)).OffsetAngle(+0xbd8) (FUN_18028b830) */
static double lt_turret_angle(Lt *t) {
    double d1 = D(t, 0x768), d2 = D(t, 0xbc8);
    short o = lt_orient(t, 1, 0);
    double d3 = qmap_angle(o, B(t, 0xbd8));
    double d = d1 + d2 + d3;
    return d * 0.01745329251994329;
}

/* Get_ltool_rec 0x18014f920: the tool centre (rec +0x30) and the side effects on +0x838. The rec's radius / width / height / angles
   and FUN_1801c20e0 / FUN_1801c2290 (the edge points, rec +0x40 .. +0x61) are read only by Rotate_ltool_rec / GetXlateVector's
   two-point branch (refused), so they are not computed. */
static void lt_get_ltool_rec_center(Lt *t, double *c30) {
    double save[2];
    if (B(t, 0xbd8) != 0 && B(t, 0xbd9) == 0) B(t, 0xbd8) = lt_quadrant_from_orient(t);
    (void)lt_orient(t, lt_type(t) != 3, 1);
    lt_get_center0(t, save);
    lt_calc_center(t);
    lt_get_center(t, c30, t->metric);
    lt_set_center(t, save);
}
/* GetXlateVector 0x18017fe80 (CompStatus 3 refused) */
static void lt_xlate_vector(Lt *t, double *v) {
    double c[2];
    lt_calc_center(t);
    lt_get_ltool_rec_center(t, c);
    /* Rotate_ltool_rec 0x180154c00 changes only the local rec */
    if (lt_comp(t) == 3) {
        /* the two-point branch: lathe_tool.c lt_xlate_vector (the same LATHETOOLCLASS functions over the op's SetOpAngles state, LtgIn.ltctx) */
        char e2[200] = "";
        if (!t->in || !t->in->have_ctx || !t->in->xlate) { ERR(t, "lathe tool: two-point compensation (GetXlateVector 0x18017fe80 / Rotate_ltool_rec) NOT PORTED"); v[0] = v[1] = 0; return; }
        if (!t->in->xlate(t->in->xctx, v, e2, sizeof e2)) { ERR(t, "%s", e2); v[0] = v[1] = 0; }
        return;
    }
    v[1] = 0; v[0] = 0;
}
/* XFormTlLine 0x1801907b0 */
static void xform_line(const double *piv, double a, const double *v, LbEnt *e) {
    double q[2], r[2];
    q[0] = e->s[0]; q[1] = e->s[1];
    rotate_pt(q, piv, a, r);
    double p[2] = { r[0] + v[0], r[1] + v[1] };
    v2_to_v3(p, 0.0, e->s);
    q[0] = e->e[0]; q[1] = e->e[1];
    rotate_pt(q, piv, a, r);
    p[0] = r[0] + v[0]; p[1] = r[1] + v[1];
    v2_to_v3(p, 0.0, e->e);
}
/* XFormTlArc 0x1801905f0 */
static void xform_arc(const double *piv, double a, const double *v, LbEnt *e) {
    double q[2], r[2], p[2];
    q[0] = e->c[0]; q[1] = e->c[1];
    rotate_pt(q, piv, a, r); p[0] = r[0] + v[0]; p[1] = r[1] + v[1]; v2_to_v3(p, 0.0, e->c);
    q[0] = e->s[0]; q[1] = e->s[1];
    rotate_pt(q, piv, a, r); p[0] = r[0] + v[0]; p[1] = r[1] + v[1]; v2_to_v3(p, 0.0, e->s);
    q[0] = e->e[0]; q[1] = e->e[1];
    rotate_pt(q, piv, a, r); p[0] = r[0] + v[0]; p[1] = r[1] + v[1]; v2_to_v3(p, 0.0, e->e);
    e->sa = a + e->sa;
    restrict_angle(0.0, 6.283185307179586, &e->sa);
}
/* PositionGeo 0x18018c900 */
static void lt_position_geo(Lt *t) {
    if (!t->b08 || I(t, 0xb60) <= 0) return;
    double c30[2], piv[2], v[2], a = 0.0;
    lt_get_ltool_rec_center(t, c30);
    if ((I(t, 0x848) & ~2) == 0) { piv[0] = c30[0]; piv[1] = c30[1]; }      /* SharpCornerComp 0x18015c940 */
    else { piv[0] = 0; piv[1] = 0; }
    lt_xlate_vector(t, v);
    if (t->bad) return;
    if (I(t, 0xa64) != 0) a = lt_turret_angle(t);
    for (int s = 0; s < I(t, 0xb60); s++) {
        LbEnt *e = &t->b08[s];
        if (e->type == 2) xform_line(piv, a, v, e); else xform_arc(piv, a, v, e);
    }
}
/* GetMappedOrient 0x18017ea10 (types 0 / 3, holder not X: Orient(type != 3, 1, 0) as is) */
static short lt_mapped_orient(Lt *t) { return lt_orient(t, lt_type(t) != 3, 1); }
/* MirrorLine 0x18018c7e0 (disassembly: P3 != 0 negates x, 0 negates y) */
static void mirror_line(const double *l, LbEnt *e, int p3) {
    v2_to_v3(&l[0], 0.0, e->s); v2_to_v3(&l[2], 0.0, e->e);
    int k = p3 ? 0 : 1;
    e->s[k] = e->s[k] * -1.0; e->e[k] = e->e[k] * -1.0;
}
/* RotateLine 0x18018d5c0 */
static void rotate_line(const double *l, LbEnt *e, double a) {
    double z[2] = { 0, 0 }, r[2];
    rotate_pt(&l[0], z, a, r); v2_to_v3(r, 0.0, e->s);
    rotate_pt(&l[2], z, a, r); v2_to_v3(r, 0.0, e->e);
}
/* MapTlLine 0x18018c650 */
static void map_line(Lt *t, const double *l, LbEnt *e) {
    short o = lt_mapped_orient(t);
    memset(e->s, 0, sizeof e->s); memset(e->e, 0, sizeof e->e);
    double a, l2[4]; LbEnt tmp;
    const double *src = l;
    switch (o) {
    case 1: v2_to_v3(&l[0], 0.0, e->s); v2_to_v3(&l[2], 0.0, e->e); return;
    case 2: mirror_line(l, e, 1); return;
    case 3: a = 3.141592653589793; break;
    case 4: mirror_line(l, e, 0); return;
    case 5: mirror_line(l, &tmp, 0); l2[0] = tmp.s[0]; l2[1] = tmp.s[1]; l2[2] = tmp.e[0]; l2[3] = tmp.e[1]; src = l2; a = 1.570796326794896; break;
    case 6: a = 1.570796326794896; break;
    case 7: mirror_line(l, &tmp, 0); l2[0] = tmp.s[0]; l2[1] = tmp.s[1]; l2[2] = tmp.e[0]; l2[3] = tmp.e[1]; src = l2; a = -1.570796326794896; break;
    case 8: a = -1.570796326794896; break;
    default: return;
    }
    rotate_line(src, e, a);
}
/* MirrorPoint 0x18018c890 */
static void mirror_point(const double *p, double *o, int p3) { o[0] = p[0]; o[1] = p[1]; if (p3) o[0] = o[0] * -1.0; else o[1] = o[1] * -1.0; }
/* MapTlArc 0x18018c3d0 */
static void map_arc(Lt *t, const double *a2, LbEnt *e) {
    short o = lt_mapped_orient(t);
    double a[5] = { a2[0], a2[1], a2[2], a2[3], a2[4] }, z[2] = { 0, 0 }, q[2], d1, K;
    switch (o) {
    case 2: mirror_point(a, q, 1); a[0] = q[0]; a[1] = q[1]; a[4] = a[4] * -1.0; d1 = 3.141592653589793 - a[3]; break;
    case 3: rotate_pt(a, z, 3.141592653589793, q); a[0] = q[0]; a[1] = q[1]; d1 = a[3] + 3.141592653589793; break;
    case 4: mirror_point(a, q, 0); a[0] = q[0]; a[1] = q[1]; d1 = a[4] * -1.0; a[4] = d1; a[3] = a[3] * -1.0; goto out;   /* no restrict_angle */
    case 5: K = hexd(0x3ff921fb54442d15ULL); goto c511;
    case 7: K = hexd(0xbff921fb54442d15ULL);
    c511: mirror_point(a, q, 0); a[0] = q[0]; a[1] = q[1]; d1 = a[4] * -1.0; a[4] = d1; a[3] = a[3] * -1.0;
        rotate_pt(a, z, K, q); a[0] = q[0]; a[1] = q[1]; d1 = a[3] + K; break;
    case 6: rotate_pt(a, z, 1.570796326794896, q); a[0] = q[0]; a[1] = q[1]; d1 = a[3] + 1.570796326794896; break;
    case 8: rotate_pt(a, z, -1.570796326794896, q); a[0] = q[0]; a[1] = q[1]; d1 = a[3] + -1.570796326794896; break;
    default: goto out;
    }
    a[3] = d1;
    restrict_angle(0.0, 6.283185307179586, &a[3]);
out:
    arc_2d_to_3d(e, 1, 0.0, a);
}
/* InsertUp 0x1801801a0 */
static int lt_insert_up(Lt *t) {
    int b, ccw = I(t, 0x808);
    if (!lt_top(t)) { if (B(t, 0x762) == 0) b = ccw != 0; else b = ccw == 0; }
    else { if (B(t, 0x762) != 0) b = ccw != 0; else b = ccw == 0; }
    if (90.0 < fabs(D(t, 0xbd0))) b = !b;
    if (B(t, 0xbe0) != 0) b = !b;
    return b;
}
/* MakeLToolEnts 0x180186ec0 */
static int lt_make_ents(Lt *t) {
    Ins *n = t->ins; Hld *h = t->hld;
    int s5 = HN(h) + IN_NE(n) + IN_NR(n);
    if (s5 < 1) { ERR(t, "lathe tool: no holder / insert edges (MakeLToolEnts 0x180186ec0, post_warning 0x1288)"); return 0; }
    free(t->b08); t->b08 = NULL; I(t, 0xb60) = 0;          /* FreeToolEnts(1, 1) */
    t->b08 = calloc((size_t)s5 + 1, sizeof(LbEnt));       /* AllocBdryEntMemNormal(n + 1) + memset */
    if (!t->b08) { ERR(t, "lathe tool: out of memory"); return 0; }
    uint8_t ci = lt_insert_up(t) ? t->in->insert_up_color : t->in->insert_down_color;
    for (int s = 0; s < HN(h); s++) {
        LbEnt *e = &t->b08[I(t, 0xb60)];
        e->type = 2; e->f04[0] = t->in->holder_color; e->f04[1] = 3; e->f04[2] = 2;
        map_line(t, HE(h, s), e);
        I(t, 0xb60) = I(t, 0xb60) + 1;
    }
    for (int s = 0; s < IN_NE(n); s++) {
        LbEnt *e = &t->b08[I(t, 0xb60)];
        e->type = 2; e->f04[0] = ci; e->f04[1] = 1; e->f04[2] = 1;
        map_line(t, IN_EDGE(n, s), e);
        I(t, 0xb60) = I(t, 0xb60) + 1;
    }
    for (int s = 0; s < IN_NR(n); s++) {
        LbEnt *e = &t->b08[I(t, 0xb60)];
        e->type = 4; e->f04[0] = ci; e->f04[1] = 1; e->f04[2] = 1;
        map_arc(t, IN_RAD(n, s), e);
        I(t, 0xb60) = I(t, 0xb60) + 1;
    }
    return !t->bad;
}
/* FUN_1801b8fb0: the colours of the list (P3 / P4) and how many (P5) */
static void colour_classes(Lt *t, const LbEnt *e, int n, uint8_t *p3, uint8_t *p4, short *p5) {
    uint8_t U = t->in->insert_up_color, Dn = t->in->insert_down_color, H = t->in->holder_color, c5, c7 = 0xff;
    int b2 = 0, b3 = 0, b4 = 0;
    *p5 = 0; *p3 = 0; *p4 = 0;
    for (int k = 0; k < n; k++) {
        if (b2 && b3 && b4) break;
        uint8_t c = e[k].f04[0];
        if (c == U) { if (!b2) { b2 = 1; *p5 = *p5 + 1; } }
        else if (c == Dn) { if (!b3) { b3 = 1; *p5 = *p5 + 1; } }
        else if (c == H && !b4) { b4 = 1; *p5 = *p5 + 1; }
    }
    short s1 = *p5;
    if (s1 == 1) c5 = b2 ? U : b3 ? Dn : H;
    else if (s1 == 2) {
        uint8_t pc = H;
        if (b2) { c5 = U; if (b3) pc = Dn; } else c5 = Dn;
        c7 = pc;
        *p3 = c5; *p4 = c7; return;
    } else if (s1 == 3) { c5 = U; c7 = H; *p5 = 2; *p3 = c5; *p4 = c7; return; }
    else { c5 = e[0].f04[0]; *p5 = 1; }
    for (int k = 0; k < n && *p5 < 3; k++) {
        if (*p5 == 1) { if (e[k].f04[0] == c5) continue; *p5 = 2; c7 = e[k].f04[0]; }
        else if (e[k].f04[0] != c5 && e[k].f04[0] != c7) *p5 = 3;
    }
    *p3 = c5; *p4 = c7;
}
/* FUN_1801b8670 -> +0xb72 (insert colour) / +0xb73 (holder colour) */
static void colour_pick(Lt *t, const LbEnt *e, int n, uint8_t *p3, uint8_t *p4, short *p5) {
    *p5 = 0;
    colour_classes(t, e, n, p3, p4, p5);
    if (*p5 != 2) return;
    uint8_t c = *p3;
    if (c == t->in->holder_color) { *p3 = *p4; *p4 = c; return; }
    if (c == t->in->insert_up_color || c == t->in->insert_down_color) return;
    ERR(t, "lathe tool: entity colours not the lathe config's (FUN_1801b8670's extents comparison FUN_1801b83b0) NOT PORTED");
}
/* MakeEntList 0x1801826d0 */
static int lt_make_ent_list(Lt *t, const LbEnt *src, int n, uint8_t col, int outer, LbEnt **dst) {
    free(*dst); *dst = NULL;
    int cnt = 0;
    for (int k = 0; k < n; k++) if (src[k].f04[0] == col) cnt++;
    if (cnt == 0) return 0;
    LbEnt *l = calloc((size_t)cnt + 1, sizeof(LbEnt));
    if (!l) return 0;
    int32_t m = 0;
    for (int k = 0; k < n; k++) if (src[k].f04[0] == col) l[m++] = src[k];
    if (!outer) { *dst = l; return m; }
    if (!t->in->find_outer_boundary || !t->in->quadrant_bdry_arcs) {
        ERR(t, "lathe tool: MakeEntList 0x1801826d0 needs FindOuterBoundary 0x180157a00 / QuadrantBdryArcs 0x1801586f0 (not exported by lathe_bdry.h: LtgIn hooks unset) NOT PORTED");
        free(l); return 0;
    }
    if (t->in->find_outer_boundary(lt_orient(t, 0, 1), &l, &m)) *dst = t->in->quadrant_bdry_arcs(l, &m);
    free(l);
    if (!*dst) return 0;
    return m;
}
/* MakeInsertnHolderTPEnts 0x180186630, up to DefineToolBoundary */
static int lt_insert_holder_tp_ents(Lt *t, LtgTool *o) {
    if (!t->b08 || I(t, 0xb60) < 3) return 0;
    short k; uint8_t c72, c73;
    colour_pick(t, t->b08, I(t, 0xb60), &c72, &c73, &k);
    if (t->bad) return 0;
    B(t, 0xb72) = c72; B(t, 0xb73) = c73;
    /* FindInsertTPEnts 0x18017d320 */
    free(t->b10); t->b10 = NULL; I(t, 0xb64) = 0;
    if (t->b08 && 2 < I(t, 0xb60)) I(t, 0xb64) = lt_make_ent_list(t, t->b08, I(t, 0xb60), c72, 1, &t->b10);
    int u6 = t->b10 && 0 < I(t, 0xb64);
    if (t->bad) return 0;
    if (!u6) ERR(t, "lathe tool: no insert boundary (FindInsertTPEnts 0x18017d320, post_warning 0x1284)");
    /* FindHolderTPEnts 0x18017d260 */
    free(t->b18); t->b18 = NULL; I(t, 0xb6c) = 0; free(t->b20); t->b20 = NULL; I(t, 0xb68) = 0;
    if (t->b08 && 2 < I(t, 0xb60)) {
        I(t, 0xb68) = lt_make_ent_list(t, t->b08, I(t, 0xb60), c73, 0, &t->b20);
        I(t, 0xb6c) = lt_make_ent_list(t, t->b20, I(t, 0xb68), c73, 1, &t->b18);
    }
    int u7 = t->b18 && 0 < I(t, 0xb6c);
    if (t->bad) return 0;
    if (!u7) ERR(t, "lathe tool: no holder boundary (FindHolderTPEnts 0x18017d260, post_warning 0x1285)");
    free(t->b08); t->b08 = NULL; I(t, 0xb60) = 0;          /* FreeToolEnts(0, 0) */
    if (!(u6 & u7)) return 0;
    int n = I(t, 0xb64) + I(t, 0xb6c);
    t->b08 = malloc(((size_t)n + 1) * sizeof(LbEnt));
    if (!t->b08) return 0;
    memcpy(t->b08, t->b10, (size_t)I(t, 0xb64) * sizeof(LbEnt));
    memcpy(t->b08 + I(t, 0xb64), t->b18, (size_t)I(t, 0xb6c) * sizeof(LbEnt));
    I(t, 0xb60) = n;
    o->n_insert = I(t, 0xb64); o->n_holder = I(t, 0xb6c);
    return 1;
}
/* INSERTCLASS::Xform 0x1801908d0 with an angle other than 0: mirrored in x, then turned about the origin */
static void ins_xform(Ins *n, double a) {
    double z[2] = { 0, 0 }, q[2];
    for (int s = 0; s < IN_NE(n); s++) { double *e = IN_EDGE(n, s); e[0] = -e[0]; e[2] = -e[2]; rotate_pt(&e[0], z, a, q); e[0] = q[0]; e[1] = q[1]; rotate_pt(&e[2], z, a, q); e[2] = q[0]; e[3] = q[1]; }
    for (int s = 0; s < IN_NR(n); s++) {
        double *r = IN_RAD(n, s);
        r[0] = -r[0]; r[4] = -r[4]; r[3] = 3.141592653589793 - r[3];
        rotate_pt(r, z, a, q); r[0] = q[0]; r[1] = q[1]; r[3] = a + r[3]; restrict_angle(0.0, 6.283185307179586, &r[3]);
    }
}
static void thd_next(Ins *n) { double *e = IN_EDGE(n, IN_NE(n)); e[0] = e[-2]; e[1] = e[-1]; }   /* the edge being built starts where the last one ends */
static void thd_fillet(Lt *t, Ins *n, int a, int b, double r) { int ok; fillet_line_line_2d(t, IN_EDGE(n, a), IN_EDGE(n, b), IN_RAD(n, IN_NR(n)), r, 0, 1, &ok); if (ok) IN_NR(n) = IN_NR(n) + 1; }
static int ins_edges_ok(Lt *t, Ins *n) { for (int s = 0; s < IN_NE(n); s++) { double *e = IN_EDGE(n, s); if (p2_equal(&e[0], &e[2], t->tol)) return 0; } return 1; }
/* THDINSERTCLASS::MakeLTGeo 0x180186920 with CalcLT60DegParams 0x17be00 / CalcLTAcmeParams 0x17bf90: the laydown insert, one point turned
   twice by 120 degrees about the insert's centre */
static int thd_make_lt(Lt *t, Ins *n) {
    int m = t->metric, tt = thd_type(n), acme = tt == 5 || tt == 6;
    double H = thd_len(n, THD_HEIGHT, m), ic = ins_ic(n, m), cr = ins_cr(n, m), L1, L2, ang, ctr[2], hp[2], *e;
    IN_NE(n) = 0; IN_NR(n) = 0;
    if (acme) {
        double fw = thd_len(n, THD_FLAT, m), d7 = fw * 0.5, d6 = d7 * 3.866713094899, d8 = d6 + H, d1 = d7 * 0.5773502691896 + d8;
        ctr[0] = (ic * 1.732050807569) / 3.464101615138 - d7;
        ctr[1] = (ic * 1.732050807569 * 0.5 - d1) + H;
        double d5 = d8 * 2.0 * 0.2586175843559;
        D(n, 0x950) = fw * -0.5; D(n, 0x958) = 0;
        L1 = sqrt(d5 * d5 * 0.25 + d8 * d8) - sqrt(fw * fw * 0.25 + d6 * d6);
        L2 = d1 * 1.732050807569 - d5; ang = 0.2530727415391777;
        hp[0] = d5 * -0.5; hp[1] = (m ? 1.0 : 0.03125) + H;
        e = IN_EDGE(n, 1); e[0] = D(n, 0x950); e[1] = D(n, 0x958); rtheta_to_xy(&e[0], fw, 0.0, &e[2]);
        IN_NE(n) = IN_NE(n) + 1;
    } else {
        double d1 = H * 2.0 * 0.5773502691896, d6 = (H / 0.8660254037844) / 0.8660254037844;
        ctr[0] = (ic * 1.732050807569) / 3.464101615138 - d1 * 0.5;
        ctr[1] = (ic * 1.732050807569 * 0.5 - d6) + (H - cr);
        D(n, 0x950) = 0; D(n, 0x958) = -cr;
        L1 = H / 0.8660254037844; L2 = d6 * 1.732050807569 - d1; ang = 0.5235987755982987;
        hp[0] = d1 * -0.5; hp[1] = (H - cr) + (m ? 1.0 : 0.03125);
    }
    ins_set_holder_init_pt(n, hp);
    e = IN_EDGE(n, 0); e[2] = D(n, 0x950); e[3] = D(n, 0x958); rtheta_to_xy(&e[2], L1, ang + 1.570796326794896, &e[0]);
    IN_NE(n) = IN_NE(n) + 1;
    if (acme) thd_fillet(t, n, 0, 1, cr);
    int k = IN_NE(n); thd_next(n); e = IN_EDGE(n, k); rtheta_to_xy(&e[0], L1, 1.570796326794896 - ang, &e[2]);
    thd_fillet(t, n, k - 1, k, cr);
    IN_NE(n) = IN_NE(n) + 1;
    thd_next(n); e = IN_EDGE(n, IN_NE(n)); rtheta_to_xy(&e[0], L2, 0.0, &e[2]);
    IN_NE(n) = IN_NE(n) + 1;
    int ne = IN_NE(n), nr = IN_NR(n);
    for (int q = 0; q < 2; q++) {
        double a = (q ? 240.0 : 120.0) * 0.01745329251994329;
        for (int s = 0; s < ne; s++) {
            double w[2]; rotate_pt(IN_EDGE(n, s), ctr, a, w);
            if (s == 0) { thd_next(n); e = IN_EDGE(n, IN_NE(n)); e[2] = w[0]; e[3] = w[1]; IN_NE(n) = IN_NE(n) + 1; }
            e = IN_EDGE(n, IN_NE(n)); e[0] = w[0]; e[1] = w[1]; rotate_pt(IN_EDGE(n, s) + 2, ctr, a, &e[2]);
            IN_NE(n) = IN_NE(n) + 1;
        }
        for (int s = 0; s < nr; s++) {
            const double *r = IN_RAD(n, s); double *o = IN_RAD(n, IN_NR(n));
            rotate_pt(r, ctr, a, o); o[2] = r[2]; o[4] = r[4]; o[3] = a + r[3]; restrict_angle(0.0, 6.283185307179586, &o[3]);
            IN_NR(n) = IN_NR(n) + 1;
        }
    }
    thd_next(n); e = IN_EDGE(n, IN_NE(n)); e[2] = IN_EDGE(n, 0)[0]; e[3] = IN_EDGE(n, 0)[1];
    IN_NE(n) = IN_NE(n) + 1;
    return ins_edges_ok(t, n);
}
/* THDINSERTCLASS::MakeTNGeo 0x18018a250: the top notch insert */
static int thd_make_tn(Lt *t, Ins *n) {
    int m = t->metric, tt = thd_type(n); double cr0 = 0, fw = 0, a, b, *e;
    IN_NE(n) = 0; IN_NR(n) = 0;
    if (tt == 5 || tt == 6) { fw = thd_len(n, THD_FLAT, m); a = b = hexd(0x3fd03258031ade7aULL); }
    else if (tt == 7) { fw = thd_len(n, THD_FLAT, m); a = hexd(0x3fbf46bb9c109320ULL); b = hexd(0x3fe921fb54442d15ULL); }
    else { cr0 = ins_cr(n, m); a = b = hexd(0x3fe0c152382d7364ULL); }
    D(n, 0x958) = -cr0; D(n, 0x950) = fw * -0.5;
    double W = ins_wid(n, m), L = ins_len(n, m) + cr0 * 2.0, pl = thd_len(n, THD_PTLOC, m), cr = ins_cr(n, m), d10 = W - pl;
    double tb = tan(b), d9 = d10 / tan(a);                 /* dVar8 = tan(a) is kept for the first case below */
    e = IN_EDGE(n, 0); e[0] = D(n, 0x950); e[1] = D(n, 0x958); e[2] = e[0] - d10; e[3] = d9 + e[1];
    IN_NE(n) = IN_NE(n) + 1;
    thd_next(n); e = IN_EDGE(n, IN_NE(n)); e[2] = e[0]; e[3] = (L - d9 * 2.0) + e[1]; IN_NE(n) = IN_NE(n) + 1;
    thd_next(n); e = IN_EDGE(n, IN_NE(n)); e[2] = D(n, 0x950); e[3] = L + D(n, 0x958); IN_NE(n) = IN_NE(n) + 1;
    thd_next(n);
    int full = tt == 2 || tt == 4 || tt == 5 || tt == 6, k;
    if (tt >= 1 && tt <= 7) {
        if (tt >= 5) {
            k = IN_NE(n); e = IN_EDGE(n, k); e[2] = fw + e[0]; e[3] = e[1];
            thd_fillet(t, n, k - 1, k, cr); IN_NE(n) = IN_NE(n) + 1;
            thd_next(n);
        }
        k = IN_NE(n); e = IN_EDGE(n, k);
        if (tt == 1 || tt == 3) { d9 = pl / tan(a); e[2] = pl + e[0]; e[3] = e[1] - d9; }
        else if (tt == 7) { double q = pl - fw; d9 = q / tb; e[2] = q + e[0]; e[3] = e[1] - d9; }
        else { e[2] = d10 + e[0]; e[3] = IN_EDGE(n, k - (tt == 2 || tt == 4 ? 1 : 2))[1]; }   /* +0x20 (n + 0x29 / 0x28): the start y of edge n - 1 / n - 2 */
        thd_fillet(t, n, k - 1, k, cr); IN_NE(n) = IN_NE(n) + 1;
    }
    if (full) { thd_next(n); e = IN_EDGE(n, IN_NE(n)); e[2] = W + IN_EDGE(n, 0)[2]; e[3] = e[1]; if (!p2_equal(&e[0], &e[2], t->tol)) IN_NE(n) = IN_NE(n) + 1; }
    thd_next(n); e = IN_EDGE(n, IN_NE(n)); e[3] = d9 + D(n, 0x958); e[2] = e[0]; IN_NE(n) = IN_NE(n) + 1;
    if (full) { thd_next(n); k = IN_NE(n); e = IN_EDGE(n, k); e[2] = IN_EDGE(n, k - 2)[0]; e[3] = e[1]; if (!p2_equal(&e[0], &e[2], t->tol)) IN_NE(n) = IN_NE(n) + 1; }
    thd_next(n); k = IN_NE(n); e = IN_EDGE(n, k);
    if (tt >= 1 && tt <= 4) { e[2] = D(n, 0x950); e[3] = D(n, 0x958); IN_NE(n) = IN_NE(n) + 1; }
    else {
        e[2] = fw + D(n, 0x950); e[3] = D(n, 0x958); IN_NE(n) = IN_NE(n) + 1;
        thd_next(n); k = IN_NE(n); e = IN_EDGE(n, k); e[2] = D(n, 0x950); e[3] = D(n, 0x958);
        thd_fillet(t, n, k - 1, k, cr); IN_NE(n) = IN_NE(n) + 1;
    }
    thd_fillet(t, n, IN_NE(n) - 1, 0, cr);
    return ins_edges_ok(t, n);
}

/* MakeGTBToolGeo 0x1801837f0 (types 0 / 3, with LtgIn.more 1) */
static int lt_make_gtb_tool_geo(Lt *t) {
    double p[2], d1;
    lt_get_center(t, p, t->metric);
    int comp = lt_comp(t);
    if (comp == 4 || strchr("RPHO", ins_shape(t->ins))) {
        short o = lt_orient(t, 1, 1);
        d1 = p[0];
        if (4 < o) { d1 = p[1]; p[1] = p[0]; }
    } else d1 = p[0];
    p[1] = fabs(p[1]); p[0] = fabs(d1);
    int ty = lt_type(t);
    Hld *h = t->hld;
    if (!h_check_prm(t, h)) { ERR(t, "lathe tool: holder width / length below tol (HOLDERCLASS::CheckPrm 0x18017c840)"); return 0; }
    if (ty == 1) {
        h_set_threading(t, h);
        int ok = thd_style(t->ins) == 1 ? thd_make_tn(t, t->ins) : thd_make_lt(t, t->ins);   /* THDINSERTCLASS::MakeGeo 0x180185690 */
        if (!ok || t->bad) { if (!t->bad) ERR(t, "lathe tool: threading insert geometry failed (THDINSERTCLASS::MakeGeo 0x180185690)"); return 0; }
        if (strchr("IAi", h_shape(h))) ins_xform(t->ins, -1.570796326794896);   /* RotateInsert 0x18018d520 */
        return h_make_geo(t, h, p);
    }
    if (ty == 0) h_set_gen_turning(t, h); else h_set_boring(t, h);   /* SetPrm 0x18018f9f0 */
    double ang; int flag;
    if (ty == 0) {
        if (strchr("ABDEGJLMNRSTV", h_shape(h))) { flag = 1; ang = h_sidece(h, 1); }
        else { ang = h_endce(h, 1); flag = 0; }
    } else { ang = h_endce(h, 1); flag = 0; }      /* type 3: holder X refused before */
    B(t->ins, 0x9a0) = ty == 0 && strchr("RK", h_shape(h)) ? 1 : 0;   /* Set50DegC 0x18018e5d0 */
    if (!gtb_make_geo(t, t->ins, p, ang, flag)) { if (!t->bad) ERR(t, "lathe tool: insert geometry failed (GTBINSERTCLASS::MakeGeo 0x180184990)"); return 0; }
    /* RotateInsert 0x18018d520: INSERTCLASS::Xform(0.0) 0x1801908d0 for types 0 / 3 does nothing (|tol| < |0 - 0| is false) */
    return h_make_geo(t, h, p);
}

/* MakeGroovingToolGeo 0x180185db0 (type 2): the tool centre GetToolCenter(IsMetric()) mapped by Orient(1, 1, 0) (1: (x, y); 2: (-x, y);
   3: (-x, -y); 4: (x, -y); 5: (y, x); 6: (y, -x); 7: (-y, -x); 8: (-y, x); other: as 1 - the decompile's CONCAT44 halves), then
   HOLDERCLASS::CheckPrm / SetPrm (SetGroovingPrm), GRVINSERTCLASS::MakeGeo, RotateInsert 0x18018d520 (type 2: holder I / F ->
   INSERTCLASS::Xform(-pi / 2), else Xform(0.0), which does nothing: |tol| <= |0 - 0| is false) and HOLDERCLASS::MakeGeo */
static int lt_make_grooving_tool_geo(Lt *t) {
    double c[2], p[2];
    lt_get_center(t, c, t->metric);
    switch (lt_orient(t, 1, 1)) {
    case 2: p[0] = -c[0]; p[1] = c[1]; break;
    case 3: p[0] = -c[0]; p[1] = -c[1]; break;
    case 4: p[0] = c[0]; p[1] = -c[1]; break;
    case 5: p[0] = c[1]; p[1] = c[0]; break;
    case 6: p[0] = c[1]; p[1] = -c[0]; break;
    case 7: p[0] = -c[1]; p[1] = -c[0]; break;
    case 8: p[0] = -c[1]; p[1] = c[0]; break;
    default: p[0] = c[0]; p[1] = c[1]; break;
    }
    if (t->bad) return 0;
    Hld *h = t->hld;
    if (!h_check_prm(t, h)) { ERR(t, "lathe tool: holder width / length below tol (HOLDERCLASS::CheckPrm 0x18017c840)"); return 0; }
    h_set_grooving(t, h);
    if (!grv_make_geo(t, t->ins, p)) { if (!t->bad) ERR(t, "lathe tool: grooving insert geometry failed (GRVINSERTCLASS::MakeGeo 0x180184940)"); return 0; }
    return h_make_geo(t, h, p);
}

/* ---- drills (type 4): LDRILLTOOLCLASS, the LDRILLPRM at INSERTCLASS +0x158 (GetDrillPrm 0x14e790: +0 type, +8 diameter, +0x10 shank
   diameter, +0x18 tip angle, +0x20 flute length, +0x28 cutting length, +0x40 chamfer height, +0x48 tip diameter, +0x50 tip length,
   +0x58 shoulder angle, +0x60 pitch, +0x68 tap type) */
static double drl_len(Ins *n, int o, int m) { double d = D(n, 0x158 + o); return m ? d * 25.4 : d; }
typedef struct { double *e; int n; double tol, x, y; } DrP;
static void dr_to(DrP *d, double x, double y) {             /* the next edge of the half outline, left out when it has no length */
    double *e = d->e + 4 * d->n;
    e[0] = d->x; e[1] = d->y; e[2] = x; e[3] = y;
    double l = sqrt((y - e[1]) * (y - e[1]) + (x - e[0]) * (x - e[0]));
    if (d->tol <= l && l != d->tol) { d->n++; d->x = x; d->y = y; }
}
static double dr_tip(Lt *t, double a) { double g = (3.141592653589793 - a) * 0.5; return 1.570796326794896 - t->tol < g ? 0.0 : g; }
/* LDRILLTOOLCLASS::MakeGeo 0x180184e90: half outlines FUN_180163830 (1 / 3 drill, spot drill), FUN_180163130 (2), FUN_180163510 (4),
   FUN_180163aa0 (5 end mill with a corner radius), FUN_180163d30 (6 chamfered), FUN_180163f70 (7 / 8 tap); then their mirror images and the
   line across the end of the flutes */
static int drl_make_geo(Lt *t, Ins *n) {
    int m = t->metric, ty = B(n, 0x158); double tol = t->tol;
    double R = drl_len(n, 8, m) * 0.5, S = drl_len(n, 0x10, m) * 0.5, L = ins_len(n, m), CL = drl_len(n, 0x28, m);
    double tip = D(n, 0x158 + 0x18) * 0.01745329251994329; if (fabs(tip - 3.141592653589793) < fabs(tol)) tip = 0.0;
    IN_NE(n) = 0; IN_NR(n) = 0;
    DrP d = { IN_EDGE(n, 0), 0, tol, 0, 0 };
    int bad = R < tol || S < tol || CL < tol || L < CL;
    switch (ty) {
    case 1: case 3: {
        if (bad) return 0;
        double g = dr_tip(t, tip), y = (R / cos(g)) * sin(g);
        double *e = d.e; e[0] = e[1] = 0; e[2] = R; e[3] = y; d.n = 1; d.x = R; d.y = y;
        dr_to(&d, R, CL); dr_to(&d, S, CL); dr_to(&d, S, L); dr_to(&d, 0, L);
        break; }
    case 2: {
        double tr = drl_len(n, 0x48, m) * 0.5, tl = drl_len(n, 0x50, m), sh = D(n, 0x158 + 0x58) * 0.01745329251994329;
        if (bad || tr < tol || R < tr || tl < tol) return 0;
        double g = dr_tip(t, tip), y = (tr / cos(g)) * sin(g), q = dr_tip(t, sh);
        if (tl < y) return 0;
        double *e = d.e; e[0] = e[1] = 0; e[2] = tr; e[3] = y; d.n = 1; d.x = tr; d.y = y;
        dr_to(&d, tr, tl); dr_to(&d, R, tan(q) * (R - tr) + tl); dr_to(&d, R, CL); dr_to(&d, S, CL); dr_to(&d, S, L); dr_to(&d, 0, L);
        break; }
    case 4: {
        double tr = drl_len(n, 0x48, m) * 0.5, tl = drl_len(n, 0x50, m), ch = drl_len(n, 0x40, m);
        if (bad || tl < ch || tr < ch) return 0;
        double *e = d.e; e[0] = e[1] = 0; e[2] = tr - ch; e[3] = 0; d.n = 1; d.x = e[2]; d.y = 0;
        if (tol <= ch && ch != tol) { e += 4; e[0] = d.x; e[1] = 0; e[2] = tr; e[3] = ch; d.n = 2; d.x = tr; d.y = ch; }
        dr_to(&d, tr, tl); dr_to(&d, R, tl); dr_to(&d, R, CL); dr_to(&d, S, CL); dr_to(&d, S, L); dr_to(&d, 0, L);
        break; }
    case 5: {
        double cr = ins_cr(n, m), x = R - cr;
        if (bad || tol + R < cr) return 0;
        if (fabs(tol) <= fabs(x)) { double *e = d.e; e[0] = e[1] = 0; e[2] = x; e[3] = 0; d.n = 1; }
        double *a = IN_RAD(n, 0);
        if (cr <= tol) a[2] = a[3] = a[4] = 0; else { a[0] = x; a[1] = cr; a[2] = cr; a[3] = 4.712388980384689; a[4] = 1.570796326794896; }
        d.x = R; d.y = cr; dr_to(&d, R, CL); dr_to(&d, S, CL); dr_to(&d, S, L); dr_to(&d, 0, L);
        IN_NR(n) = tol <= a[2] && a[2] != tol;
        break; }
    case 6: {
        double ch = drl_len(n, 0x40, m);
        if (bad || R < ch) return 0;
        double *e = d.e; e[0] = e[1] = 0; e[2] = R - ch; e[3] = 0; d.n = 1; d.x = e[2]; d.y = 0;
        if (tol <= ch && ch != tol) { e += 4; e[0] = d.x; e[1] = 0; e[2] = R; e[3] = ch; d.n = 2; d.x = R; d.y = ch; }
        dr_to(&d, R, CL); dr_to(&d, S, CL); dr_to(&d, S, L); dr_to(&d, 0, L);
        break; }
    case 7: case 8: {
        double p = D(n, 0x158 + 0x60); if (m) p = p * 25.4;
        if (bad) return 0;
        double r = R - p * (m ? 0.6855 : 0.5413); int tt = B(n, 0x158 + 0x68), k = tt == 1 ? 6 : tt == 2 ? 3 : 0;
        if (r < tol) return 0;
        double g = dr_tip(t, tip), q = (double)k * p, *e = d.e;
        e[0] = e[1] = 0; e[2] = k ? r : R; e[3] = sin(g) * (r / cos(g)); d.n = 1; d.x = e[2]; d.y = e[3];
        if (tol <= q && q != tol) { e += 4; e[0] = d.x; e[1] = d.y; e[2] = R; e[3] = q; d.n = 2; d.x = R; d.y = q; }
        dr_to(&d, R, CL); dr_to(&d, S, CL); dr_to(&d, S, L); dr_to(&d, 0, L);
        break; }
    default: ERR(t, "lathe tool: drill type %d (LDRILLTOOLCLASS::MakeGeo 0x180184e90 makes no outline)", ty); return 0;
    }
    int k = d.n;
    for (int s = 0; s < k; s++) { const double *a = IN_EDGE(n, s); double *b = IN_EDGE(n, k + s); b[0] = -a[0]; b[1] = a[1]; b[2] = -a[2]; b[3] = a[3]; }
    k *= 2;
    if (ty != 4) { double *e = IN_EDGE(n, k), f = drl_len(n, 0x20, m); e[0] = -R; e[1] = f; e[2] = R; e[3] = f; k++; }
    IN_NE(n) = k;
    if (IN_NR(n) > 0) { const double *a = IN_RAD(n, 0); double *b = IN_RAD(n, 1); b[0] = -a[0]; b[1] = a[1]; b[2] = a[2]; b[3] = 3.141592653589793 - a[3]; b[4] = -a[4]; IN_NR(n) = 2; }
    return k > 0;
}
/* MakeDrillingToolGeo 0x180182530 */
static int lt_make_drilling_tool_geo(Lt *t) {
    Hld *h = t->hld; double z[2] = { 0, 0 };
    { double w = D(h, 0x98); if (h_met(h)) w = w * 25.4; SET_WIDTH(w); }      /* SetWidth(HeadWd()) */
    if (!h_check_prm(t, h)) { ERR(t, "lathe tool: holder width / length below tol (HOLDERCLASS::CheckPrm 0x18017c840)"); return 0; }
    if (!drl_make_geo(t, t->ins)) { if (!t->bad) ERR(t, "lathe tool: drill geometry failed (LDRILLTOOLCLASS::MakeGeo 0x180184e90)"); return 0; }
    return h_make_geo(t, h, z);
}

/* SetToolClearanceValues(double, double) 0x18015acd0 */
static void lt_set_clear(Lt *t, double a, double b) {
    double m = t->metric ? 0.02 : 0.001;
    if (m - 1e-12 <= a) D(t, 0xb78) = a;
    if (m - 1e-12 <= b) D(t, 0xb80) = b;
}

static int32_t rd_i32(const uint8_t *p, uint32_t o) { int32_t v; memcpy(&v, p + o, 4); return v; }
static double rd_f64(const uint8_t *p, uint32_t o) { double v; memcpy(&v, p + o, 8); return v; }

void ltg_free(LtgTool *o) { if (!o) return; free(o->ents); free(o->raw); o->ents = o->raw = NULL; o->n = o->nraw = 0; }

/* MakeLToolGeo 0x1801c1400 */
int ltg_make(const LtgIn *in, LtgTool *o) {
    memset(o, 0, sizeof *o);
    Lt *t = calloc(1, sizeof *t); Ins *ins = calloc(1, sizeof *ins); Hld *hld = calloc(1, sizeof *hld);
    int rc = 0;
    if (!t || !ins || !hld) { snprintf(o->err, sizeof o->err, "lathe tool: out of memory"); goto done; }
    t->err = o->err; t->errn = sizeof o->err; t->in = in; t->metric = in->metric; t->tol = in->tol;
    t->ins = ins; t->hld = hld; hld->ins = ins;
    o->metric = in->metric;
    if (!in->body || in->body_n < 0xa48 || !in->op || in->op_n < 0x11c0) { ERR(t, "lathe tool: tool body / op record too short"); goto done; }
    /* constructor state (LATHETOOLCLASS 0x18014b8d0, HOLDERCLASS 0x18014b690) */
    I(t, 0xa64) = in->no_rotation ? 0 : 1;
    D(t, 0xb78) = in->have_prev ? in->prev_b78 : in->metric ? 0.04 : 0.002;   /* 0x3fa47ae147ae147b / 0x3f60624dd2f1a9fc */
    D(t, 0xb80) = in->have_prev ? in->prev_b80 : in->metric ? 0.02 : 0.001;   /* 0x3f947ae147ae147b / 0x3f50624dd2f1a9fc */
    I(hld, 0x718) = -1;
    /* SetInfo 0x180158390 (param_2 = op +0x544, the tool system's tool with that slot = this body) */
    if (rd_i32(in->op, 0x544) != rd_i32(in->body, 0)) { ERR(t, "lathe tool: the op's tool slot (op +0x544 = %d) is not this tool's (body +0 = %d)", rd_i32(in->op, 0x544), rd_i32(in->body, 0)); goto done; }
    memcpy(t->m + 8, in->body, 0xa48);
    int ty = lt_type(t);
    o->type = ty;
    if (ty != 0 && ty != 2 && ty != 3 && !(in->more && (ty == 1 || ty == 4))) {
        static const char *nm[] = { "", "threading (THDINSERTCLASS)", "grooving (MakeGroovingToolGeo)", "", "drilling (MakeDrillingToolGeo)", "custom (MakeCustomToolGeo)" };
        ERR(t, "lathe tool: tool type %d %s NOT PORTED", ty, ty <= 5 ? nm[ty] : ""); goto done;
    }
    memcpy(ins->m + 8, t->m + 0xb0, 0x1f0);              /* INSERTCLASS::InfoPtr 0x1801501a0: 3 * 0x80 + 0x70 bytes */
    memcpy(hld->m + 8, t->m + 0x320, 0x150);             /* HOLDERCLASS::InfoPtr 0x180150190: 2 * 0x80 + 0x50 bytes */
    /* INSERTCLASS::Shape 0x18015c8c0 returns 'T' / 'D' for insert types 1 / 4 before it reads the index: only the other types read the name at it */
    if (I(ins, 0x58) < 0 && ins_type(ins) != 1 && ins_type(ins) != 4) { ERR(t, "lathe tool: insert shape index %d < 0, insert type %d (INSERTCLASS::Shape 0x18015c8c0 reads before the string) NOT DECODED", I(ins, 0x58), ins_type(ins)); goto done; }
    if (B(t, 0x6d2) == 6) { ERR(t, "lathe tool: this+0x6d2 = 6 (MakeGeo: CUSTOMLTOOLCLASS::SetOrient branch) NOT PORTED"); goto done; }
    {
        char hs = h_shape(hld), is = ins_shape(ins);
        if (ty == 0 && (hs == 'a' || hs == 'b')) { ERR(t, "lathe tool: holder %c (MakeGTOffsetHolder / MakeGTStraightHolder) NOT PORTED", hs); goto done; }
        if (ty == 3 && hs == 'X') { ERR(t, "lathe tool: back-boring holder X (MakeBackBoreHolder) NOT PORTED"); goto done; }
        if (ty == 2 && hs != 'O' && !(in->more && hs == 'S')) { ERR(t, "lathe tool: grooving holder %c (HOLDERCLASS::%s) NOT PORTED", hs, hs == 'S' ? "MakeStraightGroovingHolder 0x180188100" : (hs == 'I' || hs == 'F') ? "MakeIDFaceGroovingHolder 0x180185f50 + RotateInsert's Xform(-pi / 2)" : "MakeGroovingHolder: no holder edges"); goto done; }
        if (!in->more && ty != 2 && strchr("RPHO", is)) { ERR(t, "lathe tool: insert %c (HOLDERCLASS::CalcInitPoint 0x18017b560 R / P / H / O branch, MakeRegularPolygon) NOT PORTED", is); goto done; }
    }
    /* SetLToolAngles 0x180177e10 = SetOpAngles 0x180159950 */
    if (in->b_axis) {                                      /* TurningOpUsesBAxis */
        B(t, 0xbe0) = in->prev_be0;                        /* the value an earlier SetOpAngles left (constructor: 0) */
        D(t, 0xbc8) = rd_f64(in->op, 0x520);
        D(t, 0xbd0) = rd_f64(in->op, 0x528);
        B(t, 0xbd9) = in->op[0x531];
        if (B(t, 0xbd9) == 0) {
            uint8_t q = lt_quadrant_from_orient(t);        /* Orient(1, 1, 1): the automatic modification, before +0xbe0 = 0 */
            B(t, 0xbe0) = 0;
            B(t, 0xbd8) = q;
        } else { B(t, 0xbe0) = 0; B(t, 0xbd8) = in->op[0x530]; }
        if (t->bad) goto done;
    } else {
        D(t, 0xbc8) = 0; D(t, 0xbd0) = 0; S(t, 0xbd8) = 0;
        B(t, 0xbe0) = in->op[0x2b3];
    }
    I(t, 0xbdc) = rd_i32(in->op, 0x11bc);
    D(t, 0xbb8) = rd_f64(in->op, 0x4e8); D(t, 0xbc0) = rd_f64(in->op, 0x4f0);
    lt_calc_center(t);
    if (t->bad) goto done;
    if (fabs(in->tol) <= fabs(D(t, 0xbd0) - 0.0)) lt_set_center(t, PD(t, 0xbb8));
    /* SetToolClearanceValues(operation *) 0x18015ade0 */
    if (in->op[0xb69] == 0) {
        if (!in->group) lt_set_clear(t, in->metric ? 1.25 : 0.05, in->metric ? 0.25 : 0.01);
        else lt_set_clear(t, in->group[0], in->group[1]);
    } else lt_set_clear(t, rd_f64(in->op, 0xb70), rd_f64(in->op, 0xb78));
    /* LATHETOOLCLASS::MakeGeo 0x180184c70 (param_1 = 0; +0xab2 = 0) */
    free(t->b08); t->b08 = NULL; I(t, 0xb60) = 0;          /* FreeToolEnts(1, 1) */
    if (ty == 2) { if (!lt_make_grooving_tool_geo(t)) { if (!t->bad) ERR(t, "lathe tool: MakeGroovingToolGeo 0x180185db0 failed"); goto done; } }
    else if (ty == 4) { if (!lt_make_drilling_tool_geo(t)) { if (!t->bad) ERR(t, "lathe tool: MakeDrillingToolGeo 0x180182530 failed"); goto done; } }
    else if (!lt_make_gtb_tool_geo(t)) { if (!t->bad) ERR(t, "lathe tool: MakeGTBToolGeo 0x1801837f0 failed"); goto done; }
    if (!lt_make_ents(t)) goto done;
    if (I(t, 0xa64) != 0 || fabs(lt_turret_angle(t) - 0.0) < fabs(in->tol)) lt_position_geo(t);
    if (t->bad) goto done;
    memcpy(o->cls, t->m + 8, 0xa48); memcpy(o->cls + 0xa8, ins->m + 8, 0x1f0); memcpy(o->cls + 0x318, hld->m + 8, 0x150);
    o->hld_trim = B(hld, 0x71c); o->have_cls = 1;
    o->nraw = I(t, 0xb60);
    o->raw = malloc(((size_t)o->nraw + 1) * sizeof(LbEnt));
    if (o->raw) memcpy(o->raw, t->b08, (size_t)o->nraw * sizeof(LbEnt));
    if (!lt_insert_holder_tp_ents(t, o)) { if (!t->bad) ERR(t, "lathe tool: MakeInsertnHolderTPEnts 0x180186630 failed"); goto done; }
    o->ents = t->b08; o->n = I(t, 0xb60); t->b08 = NULL;
    rc = 1;
done:
    if (t) {
        o->clear1 = D(t, 0xb78); o->clear2 = D(t, 0xb80);
        o->top = lt_top(t);
        if (o->type <= 4) { o->orient = lt_orient(t, 0, 1); o->orient11 = lt_orient(t, 1, 1); }   /* ERR keeps the first message */
        o->center[0] = D(t, 0x838); o->center[1] = D(t, 0x840);
        lt_get_center(t, o->center_part, in->metric);
        o->col_insert = B(t, 0xb72); o->col_holder = B(t, 0xb73);
        o->comp = I(t, 0x848);
        if (t->bad) rc = 0;
        free(t->b08); free(t->b10); free(t->b18); free(t->b20);
    }
    free(t); free(ins); free(hld);
    return rc;
}

/* DefineToolBoundary 0x18017ca50 */
int ltg_define_boundary(LbClass *c, LtgTool *t) {
    uint8_t u7 = (uint8_t)((t->top == 0) + 0xc), u5 = (uint8_t)((t->top == 0) + 0xe), u6 = (uint8_t)((t->top == 0) + 0x10);
    if (!t->ents || t->n <= 0) return 0;
    if (!lb_get_from_bdry_ents(c, 0x16, t->ents, t->n, t->orient)) return 0;
    lb_scale(c, 0x16, u7, lb_math_scale(c));
    lb_quadrant_arcs(c, u7);
    lb_endpts_ok(c, u7, 1);
    double d; uint64_t u;
    if (!t->metric) { d = 0.001; u = 0x3f50624dd2f1a9fcULL; } else { d = 0.02; u = 0x3f947ae147ae147bULL; }
    if (t->clear1 <= d && d != t->clear1) t->clear1 = hexd(u);
    if (t->clear2 <= d && d != t->clear2) t->clear2 = hexd(u);
    int r = lb_offset_ctour(c, u7, u5, lb_math_scale(c) * t->clear1);
    if (r != 0 && lb_endpts_ok(c, u5, 1) != 0) {
        r = lb_offset_ctour(c, u7, u6, lb_math_scale(c) * t->clear2);
        if (r != 0) { char k = lb_endpts_ok(c, u6, 1); return c->not_ported ? 0 : (int)k; }
    }
    return 0;
}

/* the infinite-line intersection l_ints (mccore 0x1804b3480) for other callers (core_ui cui_anmeas.c): 1 = found */
int mc_l_ints(const double *l1, const double *l2, double *pt, double *t1, double *t2, double tol) { int ok = 0; l_ints(l1, l2, pt, t1, t2, &ok, tol); return ok; }
