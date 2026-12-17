/* probe_moves.c - Renishaw statement toolpaths + mcprobe's NCI conversion (formats/probe_moves.md; header probe_moves.h).
 *
 * Citations: "prg FUN_x" = PP_prgProgram.dll 2.1.0.26 (Ghidra dump ~/mastercam-re/work/probe/dump/PP_prgProgram_all.c, objdump
 * work/probe/props/prg.asm where Ghidra drops arguments); "mcprobe l.N" = work/probe/dump/mcprobe_all.c line N. Floating-point
 * expressions keep the order of the decompiled code. */
#include "probe_moves.h"

#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ------------------------------------------------------------------------------------------------ helpers */
const PmvProp *pmv_prop(const PmvStmt *st, uint32_t id)
{
    for (int i = 0; st && i < st->nprops; i++)
        if (st->props[i].id == id) return &st->props[i];
    return NULL;
}
static double pnum(const PmvStmt *st, uint32_t id, double dflt) { const PmvProp *p = pmv_prop(st, id); return p ? p->num : dflt; }
static long long pint(const PmvStmt *st, uint32_t id, long long dflt) { const PmvProp *p = pmv_prop(st, id); return p ? p->ival : dflt; }
static void ppos(const PmvStmt *st, uint32_t id, double v[3])
{
    const PmvProp *p = pmv_prop(st, id);
    v[0] = p ? p->v[0] : 0; v[1] = p ? p->v[1] : 0; v[2] = p ? p->v[2] : 0;
}

static void fail(char *err, size_t errn, const char *fmt, ...)
{
    if (!err || !errn) return;
    va_list a; va_start(a, fmt); vsnprintf(err, errn, fmt, a); va_end(a);
}

static void emit(PmvRecs *o, int kind, uint32_t sid, double x, double y, double z)
{
    if (o->n == o->cap) { o->cap = o->cap ? o->cap * 2 : 64; o->r = realloc(o->r, sizeof(PmvRec) * o->cap); }
    PmvRec *r = &o->r[o->n++];
    r->kind = kind; r->sid = sid; r->xyz[0] = x; r->xyz[1] = y; r->xyz[2] = z;
}

/* a property's error (FUN_180043010 / FUN_1800430f0) or warning (FUN_1800431f0); a computed property (SetDouble +0x100 / SetPosition +0x110) */
static void iss(const PmvConfig *c, const PmvStmt *st, uint32_t prop, int warning, int32_t msg, const char *fmt, ...)
{
    if (!c || !c->sink || !c->sink->issue) return;
    va_list a; va_start(a, fmt); c->sink->issue(c->sink->u, st->id, prop, warning, msg, fmt, a); va_end(a);
}
static void val1(const PmvConfig *c, const PmvStmt *st, uint32_t prop, double v)
{
    if (c && c->sink && c->sink->value) c->sink->value(c->sink->u, st->id, prop, &v, 1);
}
static void val3(const PmvConfig *c, const PmvStmt *st, uint32_t prop, const double v[3])
{
    if (c && c->sink && c->sink->value) c->sink->value(c->sink->u, st->id, prop, v, 3);
}
/* FUN_180049370(a, b, only the first): "%s too close to %s" */
static void iss_close(const PmvConfig *c, const PmvStmt *st, uint32_t a, uint32_t b, int first_only)
{
    iss(c, st, a, 0, 0x247, "pp", a, b);
    if (!first_only) iss(c, st, b, 0, 0x247, "pp", a, b);
}

/* prg FUN_180104e70: |v| = sqrt(y^2 + x^2 + z^2) (that order); FUN_180104ef0 divides by it when non-zero */
static double vlen(const double v[3]) { return sqrt(v[1] * v[1] + v[0] * v[0] + v[2] * v[2]); }
static void vnorm(double v[3]) { double l = vlen(v); if (l != 0.0) { v[0] = v[0] / l; v[1] = v[1] / l; v[2] = v[2] / l; } }

/* prg FUN_1801030f0: points equal within DAT_18044af70 = 1e-4 (static initializer 0x18030a430 / 0x18030a470: 1 / 10^4) */
static int pt_equal(const double a[3], const double b[3])
{
    const double tol = 1e-4;
    for (int i = 0; i < 3; i++) {
        double d = fabs(a[i] - b[i]);
        if (!(1e-11 <= fabs(d - tol) && d < tol)) return 0;
    }
    return 1;
}

/* ------------------------------------------------------------------------------------------------ CprgMeasuredStatement */
/* The fields of CprgMeasuredStatement (ctor prg FUN_1801349e0) the moves read */
typedef struct Meas {
    uint32_t sid;
    double a;           /* +0x280 [0x50] standoff        = parent Cycle prop 1 */
    double d;           /* +0x288 [0x51] safety plane    = Cycle prop 8 */
    double b;           /* +0x290 [0x52] overtravel      = Cycle prop 3 / 0 / -0.1 by usage */
    double c;           /* +0x298 [0x53] backoff         = Cycle prop 2 */
    double r;           /* +0x2a0 [0x54] tip nominal radius (IpdbProbe::GetNominalRadius of Cycle props 9 / 0xa) */
    double rr;          /* +0x2a8 [0x55] = [0x54] (scanning calibrated radius only when the tip calibration type has 0x10 and the
                           cycle's parent type check FUN_18004deb0 says so - NOT exercised: the stored DB tip line has 0 there) */
    int t2b0, t2b4;     /* +0x2b0 / +0x2b4: set by the class's property reader */
    int premove;        /* +0x2c8 = feature prop 0x82 != 1 (FUN_180136b20) */
    int retract;        /* +0x2c9 = feature prop 0x83 != 1 */
} Meas;

/* prg FUN_180136b20 (prgMeasuredStatement.cpp) with ToolpathUsage = usage: the parent Cycle's values. Returns 0 when the cycle or
   the tip is missing (the code's FUN_18004deb0 / GetNominalRadius failure - then GenerateToolPath writes nothing). */
static int meas_load(Meas *m, const PmvStmt *st, const PmvStmt *cycle, const PmvConfig *cfg, int usage)
{
    memset(m, 0, sizeof *m);
    m->sid = st->id;
    if (!cycle) return 0;
    long long tip = pint(cycle, 0xa, -1);
    int found = 0;
    for (int i = 0; i < cfg->ntips; i++)
        if (cfg->tips[i].id == tip) { m->r = cfg->tips[i].radius; found = 1; }
    if (!found) return 0;
    m->rr = m->r;
    m->a = pnum(cycle, 1, 0);
    /* backoff: the Cycle's property update (CprgInspectionCycleStatement vtable 0x18035a918 slot 55 = prg FUN_1801e0820; runs on load
       like the Circle's, formats/probe_moves.md 2) sets prop 2 = prop 1 for property 1 / 0x80 when the statement's +0x6c >= 5
       (+0x6c NOT DECODED; Wine: a stored backoff 1 with standoff 5 backs off at 5) - so the stored prop 2 is not used */
    m->c = m->a;
    if (usage == 0) m->b = pnum(cycle, 3, 0);
    else if (usage == 1) m->b = 0;
    else if (usage == 2) { m->b = -0.1; if (cfg->inch) m->b = m->b / 25.4; }   /* -0x4046666666666666 = -0.1 */
    m->d = pnum(cycle, 8, 0);
    if ((st->type & 0x1f000000) == 0x10000000) {
        m->premove = pint(st, 0x82, 1) != 1;
        m->retract = pint(st, 0x83, 1) != 1;
    } else {
        m->premove = m->retract = 1;                                              /* ctor: +0x2c8 = 0x101 */
    }
    return 1;
}

/* prg FUN_180134b30: pre-moves in the safety plane (+0x2c8): kind 2 (z = safety plane), kind 1 at P + (rad + a) d, z = safety */
static void m_premove(const Meas *m, PmvRecs *o, const double P[3], const double dv[3], double rad)
{
    if (!m->premove) return;
    emit(o, PMV_SAFETY, m->sid, 0, 0, m->d);
    double s = rad + m->a;
    emit(o, PMV_POSITION, m->sid, s * dv[0] + P[0], s * dv[1] + P[1], m->d);
}

/* prg FUN_180134ff0: protected positioning to P + (rad + a) d, z - rad; kind 4 (7 when +0x2b0 == 1) */
static void m_protected(const Meas *m, PmvRecs *o, const double P[3], const double dv[3], double rad)
{
    double s = rad + m->a;
    emit(o, m->t2b0 == 1 ? PMV_PROTECTED7 : PMV_PROTECTED, m->sid, s * dv[0] + P[0], s * dv[1] + P[1], (s * dv[2] + P[2]) - rad);
}

/* prg FUN_180135ad0: the measure move, kind 6 to P - (b - rad) d, z - rad (start P + (rad + a) d, touch P + rad d at +0x110 /
   +0x140); then, when +0x2b0 == 2 or +0x2b4 == 3, FUN_180135190: backoff kind 8 to P + (rad + c) d, z - rad */
static void m_measure(const Meas *m, PmvRecs *o, const double P[3], const double dv[3], double rad)
{
    double s = m->b - rad;
    emit(o, PMV_MEASURE, m->sid, P[0] - dv[0] * s, P[1] - dv[1] * s, (P[2] - dv[2] * s) - rad);
    if (m->t2b0 == 2 || m->t2b4 == 3) {
        double t = rad + m->c;
        emit(o, PMV_BACKOFF, m->sid, t * dv[0] + P[0], t * dv[1] + P[1], (t * dv[2] + P[2]) - rad);
    }
}

/* prg FUN_180136110 (CprgMeasuredStatement::RetractMove): +0x2c9 -> kind 2 to the safety plane; else, given a retract height,
   kind 3 to (0, 0, h) (FUN_18003d150 with the point {0, 0, *h}) */
static void m_retract(const Meas *m, PmvRecs *o, const double *h)
{
    if (m->retract) emit(o, PMV_SAFETY, m->sid, 0, 0, m->d);
    else if (h) emit(o, PMV_RETRACT, m->sid, 0, 0, *h);
}

static int r_gt(double a, double b, int p);
static int r_lt(double a, double b, int p);
static int r_le(double a, double b, int p);
static int r_eq(double a, double b, int mode, int inch);
static double angle_deg(const double u[3], const double v[3]);
static double ccw_deg(const double a[3], const double b[3]);

/* FUN_180050480: property PROP's value below 0 -> error 0x242; 1 = in error */
static int neg_err(const PmvConfig *c, const PmvStmt *st, uint32_t prop, double v)
{
    if (!r_lt(v, 0.0, 4 + (c->inch != 0))) return 0;
    iss(c, st, prop, 0, 0x242, "p", prop); return 1;
}
/* FUN_1800505a0: an int property outside LO .. HI -> error 0x2a1 */
static int range_err(const PmvConfig *c, const PmvStmt *st, uint32_t prop, long long v, int lo, int hi)
{
    if (v >= lo && v <= hi) return 0;
    iss(c, st, prop, 0, 0x2a1, "pdd", prop, lo, hi); return 1;
}
/* FUN_180050770: an angle outside LO .. HI -> error 0x241 */
static int angle_err(const PmvConfig *c, const PmvStmt *st, uint32_t prop, double v, double lo, double hi)
{
    if (!r_lt(v, lo, 4) && !r_gt(v, hi, 4)) return 0;
    iss(c, st, prop, 0, 0x241, "paa", prop, lo, hi); return 1;
}

/* ------------------------------------------------------------------------------------------------ Point (0x10010000) */
/* CprgMeasuredPoint: GenerateToolPath = vtable 0x1803401b8 slot 9 = prg FUN_180132350; property reader slot 101 FUN_180130b90 */
static int gen_point(const PmvStmt *st, const PmvStmt *cycle, const PmvConfig *cfg, int usage, PmvRecs *o, char *err, size_t errn)
{
    Meas m;
    if (!meas_load(&m, st, cycle, cfg, usage)) return 0;
    m.t2b0 = 2;                                         /* FUN_180130b90: +0x2b0 = 2 */
    double P1[3], P2[3], v[3], dv[3];
    ppos(st, 7, P1);                                    /* [0x61..0x63] position P1 */
    ppos(st, 8, P2);                                    /* [0x64..0x66] approach point P2 */
    double s = pint(st, 5, 1) == 2 ? pnum(st, 6, 0) : 0.0;   /* [0x5a] stock allowance: prop 6 when prop 5 == 2 */
    (void)err; (void)errn;
    if (pt_equal(P2, P1)) { iss_close(cfg, st, 8, 7, 1); return 0; }
    double e0 = P2[0] - P1[0], e1 = P2[1] - P1[1], e2 = P2[2] - P1[2];
    v[0] = -e0; v[1] = -e1; v[2] = -e2;                 /* [0x13..0x15] probing vector = -(P2 - P1), normalised */
    vnorm(v);
    for (int i = 0; i < 3; i++) P1[i] = P1[i] - s * v[i];
    for (int i = 0; i < 3; i++) P2[i] = P2[i] - s * v[i];
    val3(cfg, st, 1, P1); val3(cfg, st, 2, P2);
    double ev[3] = { e0, e1, e2 };
    if (r_gt(v[2], 0, 4 + (cfg->inch != 0))) {          /* probed from below: the angle of P1 -> P2 to +Z over 105 = an undercut */
        static const double zax[3] = { 0, 0, 1 };
        if (r_gt(angle_deg(zax, ev) - 90.0, 15.0, 4)) { /* program +0x484 == 0 (the undercut option, 0x274 a warning when set: not reached by mcprobe) */
            iss(cfg, st, 8, 0, 0x558, ""); return 0;
        }
        iss(cfg, st, 8, 1, 0x563, "");
    }
    double L = vlen(ev);                                /* FUN_180104e70(&local_1d8) = |P2 - P1| before the stock shift */
    for (int i = 0; i < 3; i++) dv[i] = -v[i];
    if (L <= m.a + m.r) {
        m_premove(&m, o, P1, dv, m.rr);
    } else {
        static const double zero[3] = { 0, 0, 0 };
        double a = m.a; m.a = 0;
        m_premove(&m, o, P2, zero, m.rr);
        m_protected(&m, o, P2, zero, m.rr);
        m.a = a;
    }
    m_protected(&m, o, P1, dv, m.rr);
    m_measure(&m, o, P1, dv, m.rr);
    m_retract(&m, o, NULL);
    return 0;
}

/* ------------------------------------------------------------------------------------------------ compare helpers */
/* 10^p and 10^-p as the code builds them (square-and-multiply of 10.0, then 1 / x) */
static double pow10i(int p) { double r = 1.0, b = 10.0; unsigned u = (unsigned)p; for (;;) { if (u & 1) r *= b; u >>= 1; if (!u) break; b *= b; } return r; }
/* prg FUN_1800405d0: round to p decimals, half away from zero */
static double rnd(double x, int p)
{
    double up = pow10i(p), dn = 1.0 / pow10i(p);
    return x < 0.0 ? ceil(up * x - 0.5) * dn : floor(up * x + 0.5) * dn;
}
static int r_gt(double a, double b, int p) { return (1.0 / pow10i(p)) * 0.5 < rnd(a, p) - rnd(b, p); }       /* FUN_1800406b0 */
static int r_lt(double a, double b, int p) { return rnd(a, p) - rnd(b, p) < -((1.0 / pow10i(p)) * 0.5); }    /* FUN_180040760 */
/* prg FUN_1800408b0(a, b, mode, inch): equal after rounding (mode 1: 4 decimals, 3: 6, else 4 / 5 inch) */
static int r_eq(double a, double b, int mode, int inch)
{
    int p = mode == 1 ? 4 : mode == 3 ? 6 : 4 + (inch != 0);
    double h = (1.0 / pow10i(p)) * 0.5, d = fabs(rnd(a, p) - rnd(b, p));
    if (1e-11 <= fabs(d - h)) return d < h;
    return 0;
}
static void cross(const double u[3], const double v[3], double o[3])   /* OOMaths CMaVector::operator*(CMaVector) (FUN_180200be0) */
{
    double x = u[1] * v[2] - u[2] * v[1], y = u[2] * v[0] - u[0] * v[2], z = u[0] * v[1] - u[1] * v[0];
    o[0] = x; o[1] = y; o[2] = z;
}
static void unit_ab(const double a[3], const double b[3], double o[3])  /* FUN_180200d80: CMaVector(b - a).Normalise() */
{
    o[0] = b[0] - a[0]; o[1] = b[1] - a[1]; o[2] = b[2] - a[2];
    vnorm(o);
}
static double angle_deg(const double u[3], const double v[3])           /* FUN_180200e40 = OOMaths CMaVector::AngleWith (degrees) */
{
    double c = (u[0] * v[0] + u[1] * v[1] + u[2] * v[2]) / sqrt((u[0] * u[0] + u[1] * u[1] + u[2] * u[2]) * (v[0] * v[0] + v[1] * v[1] + v[2] * v[2]));
    if (c > 1) c = 1;
    if (c < -1) c = -1;
    return acos(c) * 180.0 / 3.141592653589793;
}

/* ------------------------------------------------------------------------------------------------ Plane (0x10040000) */
/* prg FUN_180127d60: measure (as FUN_180135ad0: kind 6 + backoff) then, when |h| >= 1e-4, kind 3 to P + (rad + a) d, z - rad + h */
static void pl_measure_retract(const Meas *m, PmvRecs *o, const double P[3], const double dv[3], double rad, double h)
{
    m_measure(m, o, P, dv, rad);
    if (fabs(h) >= 1e-4) {
        double s = rad + m->a;
        emit(o, PMV_RETRACT, m->sid, s * dv[0] + P[0], s * dv[1] + P[1], ((s * dv[2] + P[2]) - rad) + h);
    }
}
/* prg FUN_1801280f0: q = P + (rad + a) d, z - rad; when |h| >= 1e-4 kind 4 to (q.x, q.y, q.z + h); then kind 4 (7) to q */
static void pl_position_via(const Meas *m, PmvRecs *o, const double P[3], const double dv[3], double rad, double h)
{
    double s = rad + m->a, q[3] = { s * dv[0] + P[0], s * dv[1] + P[1], (s * dv[2] + P[2]) - rad };
    if (fabs(h) >= 1e-4) emit(o, PMV_PROTECTED, m->sid, q[0], q[1], q[2] + h);
    emit(o, m->t2b0 == 1 ? PMV_PROTECTED7 : PMV_PROTECTED, m->sid, q[0], q[1], q[2]);
}

/* prg FUN_18004a4d0(a, b, p): a >= b after rounding to p decimals (a - b > h, or |a - b| < h; h = 0.5 * 10^-p) */
static int r_ge(double a, double b, int p)
{
    double h = (1.0 / pow10i(p)) * 0.5, d = rnd(a, p) - rnd(b, p);
    if (d <= h) { double ad = fabs(d); if (fabs(ad - h) < 1e-11 || h <= ad) return 0; }
    return 1;
}
/* prg FUN_18004a620(a, b, p): a <= b after rounding */
static int r_le(double a, double b, int p)
{
    double h = (1.0 / pow10i(p)) * 0.5, d = rnd(a, p) - rnd(b, p);
    if (-h <= d) { double ad = fabs(d); if (fabs(ad - h) < 1e-11 || h <= ad) return 0; }
    return 1;
}
/* prg FUN_180202be0(A, B, C): C on the line A-B: OOMaths CMaPoint::DistanceTo(CMaLine(A, B)) < 1e-4 (DAT_18044af70) */
static int collinear(const double A[3], const double B[3], const double C[3])
{
    double u[3], w[3] = { C[0] - A[0], C[1] - A[1], C[2] - A[2] }, x[3];
    unit_ab(A, B, u);
    cross(w, u, x);
    double d = fabs(vlen(x) - 0.0);
    return !(fabs(d - 1e-4) < 1e-11 || 1e-4 <= d);
}
/* prg FUN_180201330(a, b, c, tol): |unit(a - b) - unit(c - b)| <= tol - 1e-4: a and c in the same direction from b */
static int same_dir(const double a[3], const double b[3], const double c[3], double tol)
{
    double u[3], w[3];
    unit_ab(b, c, u); unit_ab(b, a, w);
    double d[3] = { w[0] - u[0], w[1] - u[1], w[2] - u[2] }, t = tol - vlen(d);
    return 1e-4 - t < 1e-11 || 1e-4 <= t;
}
/* segments p0-p1 / q0-q1 meet (closest distance < 1e-9). NOT a decoded function: only the gate in front of OOMaths
   CMaCompositeCurve::IsSelfIntersecting / CMaLineSegment::IntersectWith (FUN_18012d420), whose result we do not model */
static int seg_meet(const double p0[3], const double p1[3], const double q0[3], const double q1[3])
{
    double d1[3], d2[3], r[3];
    for (int i = 0; i < 3; i++) { d1[i] = p1[i] - p0[i]; d2[i] = q1[i] - q0[i]; r[i] = p0[i] - q0[i]; }
    double a = d1[0] * d1[0] + d1[1] * d1[1] + d1[2] * d1[2], e = d2[0] * d2[0] + d2[1] * d2[1] + d2[2] * d2[2];
    double b = d1[0] * d2[0] + d1[1] * d2[1] + d1[2] * d2[2], c = d1[0] * r[0] + d1[1] * r[1] + d1[2] * r[2];
    double f = d2[0] * r[0] + d2[1] * r[1] + d2[2] * r[2], den = a * e - b * b, s, t;
    s = den > 1e-300 ? (b * f - c * e) / den : 0.0;
    if (s < 0) s = 0;
    if (s > 1) s = 1;
    t = (b * s + f) / e;
    if (t < 0) { t = 0; s = -c / a; } else if (t > 1) { t = 1; s = (b - c) / a; }
    if (s < 0) s = 0;
    if (s > 1) s = 1;
    double m = 0;
    for (int i = 0; i < 3; i++) { double g = (p0[i] + s * d1[i]) - (q0[i] + t * d2[i]); m += g * g; }
    return sqrt(m) < 1e-9;
}
/* prg FUN_180135460(A, B, i, n): ((B - A) / (n - 1)) * i + A */
static void lerp_n(const double A[3], const double B[3], int i, int n, double o[3])
{
    for (int k = 0; k < 3; k++) o[k] = ((B[k] - A[k]) / (double)(n - 1)) * (double)i + A[k];
}

/* the per-point sequence shared by FUN_18012eac0 (grid) / FUN_18012a340 (circular): point k of N, radius rad */
static void pl_point(Meas *m, PmvRecs *o, const double P[3], const double n[3], double rad, int k, int N, int use_h, double h,
                     int *saved)
{
    if (k == 0) { *saved = m->t2b0; m->t2b0 = 2; }
    if (use_h == 2 && k != 0) pl_position_via(m, o, P, n, rad, h);        /* FUN_1801280f0 */
    else m_protected(m, o, P, n, rad);                                     /* FUN_180134ff0 */
    if (k == 0) m->t2b0 = *saved;
    if (k == N - 1) m->t2b0 = 2;
    if (use_h == 2) pl_measure_retract(m, o, P, n, rad, h);                /* FUN_180127d60 */
    else m_measure(m, o, P, n, rad);                                       /* FUN_180135ad0 */
}

/* OOMaths CMaPlane::Fit(CMaPointArray) (0x1800aa130), >= 4 points: deviations from CMaPointArray::MeanPoint in an n x 3 matrix,
   CMaMatrix::SVD, normal = the right singular vector (V column) of the first smallest singular value, then
   CMaVector::SymmetricAxis(MaGetTol, 1): components with |c| < tol -> 0, then the largest |component| made positive.
   Ported as the smallest-eigenvalue eigenvector of the 3 x 3 scatter matrix (cyclic Jacobi): the same direction to rounding.
   MaGetTol (thread-local) is not read: a component in (1e-12, 1e-5) -> -1 (NOT DECODED), < 1e-12 -> 0. */
static int plane_fit_ls(const double (*Q)[3], int nq, double nrm[3])
{
    double mu[3] = { 0, 0, 0 }, A[3][3] = { { 0 } }, V[3][3] = { { 1, 0, 0 }, { 0, 1, 0 }, { 0, 0, 1 } };
    for (int i = 0; i < nq; i++) for (int k = 0; k < 3; k++) mu[k] += Q[i][k];
    for (int k = 0; k < 3; k++) mu[k] /= (double)nq;
    for (int i = 0; i < nq; i++)
        for (int r = 0; r < 3; r++) for (int c = 0; c < 3; c++) A[r][c] += (Q[i][r] - mu[r]) * (Q[i][c] - mu[c]);
    for (int sweep = 0; sweep < 60; sweep++) {
        double off = fabs(A[0][1]) + fabs(A[0][2]) + fabs(A[1][2]);
        if (off < 1e-300) break;
        for (int p = 0; p < 2; p++) for (int q = p + 1; q < 3; q++) {
            if (fabs(A[p][q]) < 1e-300) continue;
            double th = (A[q][q] - A[p][p]) / (2.0 * A[p][q]);
            double t = (th >= 0 ? 1.0 : -1.0) / (fabs(th) + sqrt(th * th + 1.0)), c = 1.0 / sqrt(t * t + 1.0), s = t * c;
            for (int k = 0; k < 3; k++) {               /* A <- J^T A J, V <- V J */
                double akp = A[k][p], akq = A[k][q];
                A[k][p] = c * akp - s * akq; A[k][q] = s * akp + c * akq;
            }
            for (int k = 0; k < 3; k++) {
                double apk = A[p][k], aqk = A[q][k];
                A[p][k] = c * apk - s * aqk; A[q][k] = s * apk + c * aqk;
            }
            for (int k = 0; k < 3; k++) {
                double vkp = V[k][p], vkq = V[k][q];
                V[k][p] = c * vkp - s * vkq; V[k][q] = s * vkp + c * vkq;
            }
        }
    }
    int mi = 0;
    for (int k = 1; k < 3; k++) if (A[k][k] < A[mi][mi]) mi = k;
    for (int k = 0; k < 3; k++) nrm[k] = V[k][mi];
    vnorm(nrm);
    int big = 0; double bv = 0;
    for (int k = 0; k < 3; k++) {
        double a = fabs(nrm[k]);
        if (a < 1e-12) { nrm[k] = 0; continue; }
        if (a < 1e-5) return -1;
        if (a > bv) { bv = a; big = k; }
    }
    if (nrm[big] < 0) for (int k = 0; k < 3; k++) nrm[k] = -nrm[k];
    return 0;
}

/* FUN_18012d420 + FUN_18012eac0 normal. The fit points are P1, P2, P3 and (P4.x, P4.y, P3.z): d420 builds the 4th CMaPoint from
   [0x7d], [0x7e], [0x7c] (decompile + asm). Fit type 1 = CMaPlane::Fit; 2 = FitMinZone: only when the 4 fit points are
   coplanar (1e-9; then every fit is that plane), else -1. Then n.z < 0 -> -n (FUN_180040760, p), the probing-direction axis
   flip (angle > 90, FUN_1800406b0 4 decimals), normalised. */
static int grid_normal(const double P[4][3], long long dir, long long fit, int p, double n[3])
{
    double Q[4][3];
    memcpy(Q, P, sizeof Q);
    Q[3][2] = P[2][2];
    if (fit == 2) {
        double a[3], b[3], c[3];
        unit_ab(Q[0], Q[1], a); unit_ab(Q[0], Q[2], b); cross(a, b, c); vnorm(c);
        if (fabs((Q[3][0] - Q[0][0]) * c[0] + (Q[3][1] - Q[0][1]) * c[1] + (Q[3][2] - Q[0][2]) * c[2]) > 1e-9) return -1;
    }
    if (plane_fit_ls((const double (*)[3])Q, 4, n) < 0) return -1;
    static const double ax[5][3] = { { 0, 0, 0 }, { -1, 0, 0 }, { 1, 0, 0 }, { 0, -1, 0 }, { 0, 1, 0 } };
    if (r_lt(n[2], 0, p)) for (int i = 0; i < 3; i++) n[i] = -n[i];
    double ang = (dir >= 1 && dir <= 4) ? angle_deg(n, ax[dir]) : 0.0;
    if (r_gt(ang, 90.0, 4)) for (int i = 0; i < 3; i++) n[i] = -n[i];
    vnorm(n);
    return 0;
}

/* OOMaths CMaVector::OrthonormalX: e = unit axis of the smallest |component| (index (|y| <= |x|), then 2 when |z| <= it),
   X = normalise(e x n) (CMaVector::operator* = this x arg, asm 0x1800a0bfc: this = e, arg = n) */
static void orthonormal_x(const double n[3], double X[3])
{
    double a[3] = { fabs(n[0]), fabs(n[1]), fabs(n[2]) }, e[3] = { 0, 0, 0 };
    int i = a[1] <= a[0];
    if (a[2] <= a[i]) i = 2;
    e[i] = 1.0;
    cross(e, n, X); vnorm(X);
}

/* CprgMeasuredPlane: GenerateToolPath slot 9 = prg FUN_1801306f0, properties FUN_18012cb30 (slot 101); measurement type
   1 FUN_18012b610 (three points), 2 FUN_18012eac0 (grid, validation FUN_18012d420), 3 FUN_18012a340 (circular) */
typedef struct PlaneGeo { int ok; double n[3], c[3]; } PlaneGeo;   /* +0x428 the normal (prop 0x10), +0x440 the centre (prop 0x11) */
static void plane_geo(PlaneGeo *g, const double n[3], const double (*P)[3], int np)
{
    if (!g) return;
    g->ok = 1;
    for (int k = 0; k < 3; k++) {
        g->n[k] = n[k]; g->c[k] = 0;
        for (int i = 0; i < np; i++) g->c[k] += P[i][k];
        g->c[k] = np == 4 ? g->c[k] * 0.25 : g->c[k] / (double)np;
    }
}
static int gen_plane(const PmvStmt *st, const PmvStmt *cycle, const PmvConfig *cfg, int usage, PmvRecs *o, PlaneGeo *geo, char *err, size_t errn)
{
    Meas m;
    if (!meas_load(&m, st, cycle, cfg, usage) && !geo) return 0;   /* GEO: the geometry alone, no probe needed */
    int p = 4 + (cfg->inch != 0);                       /* FUN_180049540: unit mode 1 -> 0, 2 -> 1; precision 4 / 5 */
    /* ---- FUN_18012cb30 (any failure: status 0 -> GenerateToolPath writes nothing) */
    long long mtype = pint(st, 5, 0);                   /* +0x40c measurement type */
    long long dir = pint(st, 0x13, 0);                  /* [0x8b] probing direction */
    m.t2b0 = (int)pint(st, 6, 0); m.t2b4 = 0;           /* [0x56] = prop 6 */
    long long use_h = 1; double h = 0;                  /* [0x8d] = 1, [0x8c] = 0 */
    int ok = 1;
    if (mtype >= 1 && mtype <= 3 && m.t2b0 == 2) {
        use_h = pint(st, 0x15, 1);                      /* prop 0x15 Use Retract Height (2 = on) */
        if (use_h == 2) { h = pnum(st, 0x16, 0); if (neg_err(cfg, st, 0x16, h)) ok = 0; }   /* prop 0x16 h; FUN_180050480: h < 0 */
    }
    int n1 = 0, n2 = 0, npts = 3; double cd = 0, R = 0, edge = 0;
    if (mtype == 2) {
        n1 = (int)pint(st, 8, 0); n2 = (int)pint(st, 9, 0);   /* [0x80] / +0x404 */
        if (n1 <= 1) { ok = 0; iss(cfg, st, 8, 0, 0x292, "pd", 8, 1); }   /* FUN_180050f80(value, min 1): value <= 1 -> error */
        if (n2 <= 1) { ok = 0; iss(cfg, st, 9, 0, 0x292, "pd", 9, 1); }
        if (ok) {
            int q2 = 1000 / n2, q1 = 1000 / n1;         /* the 1000-point limit (messages 0x80b / 0x2a1 / 0x53c) */
            if (q2 < n1 && q2 > 1) { ok = 0; if (q2 == 2) iss(cfg, st, 8, 0, 0x80b, "pdS", 8, q2, 0x376); else iss(cfg, st, 8, 0, 0x2a1, "pddS", 8, 2, q2, 0x376); }
            if (q1 < n2 && q1 > 1) { ok = 0; if (q1 == 2) iss(cfg, st, 9, 0, 0x80b, "pdS", 9, q1, 0x376); else iss(cfg, st, 9, 0, 0x2a1, "pddS", 9, 2, q1, 0x376); }
            if (q2 < 2 && q1 < 2) { ok = 0; iss(cfg, st, 8, 0, 0x53c, "d", 1000); iss(cfg, st, 9, 0, 0x53c, "d", 1000); }
        }
        if (!pmv_prop(st, 7)) ok = 0;                   /* prop 7 corner distance [0x82] (read failure -> error) */
        cd = pnum(st, 7, 0);
        if (neg_err(cfg, st, 7, cd)) ok = 0;
        npts = n1 * n2;
    } else if (mtype == 3) {
        R = pnum(st, 0xa, 0);                           /* [0x83] grid radius; FUN_180050970: R <= 0 -> error */
        if (r_le(R, 0, p)) { ok = 0; iss(cfg, st, 0xa, 0, 0x292, "pl", 0xa, 0.0); }
        edge = pnum(st, 0x21, 0);                       /* [0x8e] edge distance; >= R -> error 0x81d */
        if (r_ge(edge, R, p)) { ok = 0; iss(cfg, st, 0x21, 0, 0x81d, "l", R); }
        npts = (int)pint(st, 0x14, 0);                  /* [0x67] points; FUN_1800505a0 range 3..100 */
        if (range_err(cfg, st, 0x14, npts, 3, 100)) ok = 0;
        switch (pint(st, 0xf, 0)) {                     /* prop 0xf -> +0x2b0 / +0x2b4 */
            case 0: m.t2b0 = 0; m.t2b4 = 0; break;
            case 1: m.t2b0 = 1; m.t2b4 = 1; break;
            case 2: m.t2b0 = 2; m.t2b4 = 2; break;
            case 3: m.t2b0 = 0; m.t2b4 = 3; break;
            default: fail(err, errn, "Plane %u: prop 0xf = %lld (assert prgMeasuredPlane.cpp 0xb3)", st->id, pint(st, 0xf, 0)); return -1;
        }
    } else if (mtype != 1) {
        fail(err, errn, "Plane %u: measurement type %lld (assert prgMeasuredPlane.cpp 0x113)", st->id, mtype); return -1;
    }
    double s = pint(st, 0x22, 1) == 2 ? pnum(st, 0x23, 0) : 0.0;   /* [0x5a] stock allowance */
    if (!ok) return 0;

    double P[4][3];
    ppos(st, 0x24, P[0]); ppos(st, 0x25, P[1]); ppos(st, 0x26, P[2]); ppos(st, 0x27, P[3]);

    if (mtype == 1) {                                   /* ---- FUN_18012b610 */
        double *P1 = P[0], *P2 = P[1], *P3 = P[2], u[3], v[3], n[3];
        if (pt_equal(P1, P2)) { iss_close(cfg, st, 0x24, 0x25, 0); return 0; }
        if (pt_equal(P1, P3)) { iss_close(cfg, st, 0x24, 0x26, 0); return 0; }
        if (pt_equal(P2, P3)) { iss_close(cfg, st, 0x25, 0x26, 0); return 0; }
        if (collinear(P1, P2, P3)) {                    /* FUN_180202be0(P1, P2, P3) -> error, no path */
            for (uint32_t k = 0x24; k <= 0x26; k++) iss(cfg, st, k, 0, 0x253, "");
            return 0;
        }
        unit_ab(P2, P1, u); unit_ab(P2, P3, v);
        cross(u, v, n); vnorm(n);
        static const double zax[3] = { 0, 0, 1 };
        int flip;
        if (angle_deg(zax, n) > 105.0) flip = 1;
        else switch (dir) {
            case 1: flip = r_gt(n[0], 0, p); break;
            case 2: flip = r_lt(n[0], 0, p); break;
            case 3: flip = r_gt(n[1], 0, p); break;
            case 4: flip = r_lt(n[1], 0, p); break;
            case 5: flip = r_lt(n[2], 0, p); break;
            default: flip = 0;
        }
        if (flip) { n[0] = -n[0]; n[1] = -n[1]; n[2] = -n[2]; }
        if (r_lt(n[2], 0, p)) iss(cfg, st, 0x13, 1, 0x563, "");
        for (int i = 0; i < 3; i++) { P1[i] += s * n[i]; P2[i] += s * n[i]; P3[i] += s * n[i]; }
        m_premove(&m, o, P1, n, m.rr);
        int t = m.t2b0; m.t2b0 = 2;
        m_protected(&m, o, P1, n, m.rr);
        m.t2b0 = t;
        if (use_h == 2) {
            pl_measure_retract(&m, o, P1, n, m.rr, h);
            pl_position_via(&m, o, P2, n, m.rr, h);
            pl_measure_retract(&m, o, P2, n, m.rr, h);
            pl_position_via(&m, o, P3, n, m.rr, h);
        } else {                                        /* b610 else branch (re-read): ad0 P1, ff0 P2, ad0 P2, ff0 P3 */
            m_measure(&m, o, P1, n, m.rr);
            m_protected(&m, o, P2, n, m.rr);
            m_measure(&m, o, P2, n, m.rr);
            m_protected(&m, o, P3, n, m.rr);
        }
        t = m.t2b0; m.t2b0 = 2;
        m_measure(&m, o, P3, n, m.rr);                  /* FUN_180135ad0 (no retract-height step, both branches) */
        m.t2b0 = t;
        m_retract(&m, o, NULL);
        plane_geo(geo, n, P, 3);
        return 0;
    }

    if (mtype == 2) {                                   /* ---- FUN_18012d420 validation, then FUN_18012eac0 */
        for (int i = 0; i < 4; i++) for (int j = i + 1; j < 4; j++) if (pt_equal(P[i], P[j])) { iss_close(cfg, st, 0x24 + (uint32_t)i, 0x24 + (uint32_t)j, 0); return 0; }
        static const int sd[8][3] = { { 1, 0, 3 }, { 2, 0, 3 }, { 2, 0, 1 }, { 3, 0, 1 }, { 0, 1, 2 }, { 3, 1, 2 }, { 0, 2, 3 }, { 1, 2, 3 } };
        for (int k = 0; k < 8; k++)                     /* tolerance 0.01 (the 0.01 / 25.4 branch tests FUN_180049540 == 2: never) */
            if (same_dir(P[sd[k][0]], P[sd[k][1]], P[sd[k][2]], 0.01)) {
                for (int i = 0; i < 3; i++) iss(cfg, st, 0x24 + (uint32_t)sd[k][i], 0, 0x253, "");
                return 0;
            }
        if (seg_meet(P[0], P[1], P[2], P[3]) || seg_meet(P[1], P[2], P[3], P[0])) {
            fail(err, errn, "Plane %u: grid corners self-intersecting (OOMaths IsSelfIntersecting reorder) NOT DECODED", st->id);
            return -1;
        }
        long long fit = pint(st, 0xb, 0);               /* [0x81] fit type: 1 CMaPlane::Fit, 2 FitMinZone */
        if (fit != 1 && fit != 2) { fail(err, errn, "Plane %u: fit type %lld (prgMathsPlane 'Invalid fit type')", st->id, fit); return -1; }
        {   /* FUN_18012c190: P4 within 0.001 of the plane P1 P2 P3 (normal unit(P2-P1) x unit(P3-P1), |n| >= 1e-4) */
            double a[3], b[3], c[3];
            unit_ab(P[0], P[1], a); unit_ab(P[0], P[2], b); cross(a, b, c);
            double l = vlen(c);
            if (!(fabs(l - 1e-4) < 1e-11 || 1e-4 <= l)) return 0;
            vnorm(c);
            double dd = fabs((P[3][0] - P[0][0]) * c[0] + (P[3][1] - P[0][1]) * c[1] + (P[3][2] - P[0][2]) * c[2]);
            if (r_gt(dd, 0.001, p)) return 0;
        }
        double n[3];
        if (grid_normal(P, dir, fit, p, n) < 0) {
            fail(err, errn, "Plane %u: grid normal (FitMinZone of non-coplanar points / SymmetricAxis tolerance) NOT DECODED", st->id);
            return -1;
        }
        {   /* FUN_18012c9f0: shortest side; corner distance < 0 or >= half of it -> error 0x2a4 */
            double sides[4], mn;
            for (int i = 0; i < 4; i++) sides[i] = vlen((double[3]){ P[(i + 1) & 3][0] - P[i][0], P[(i + 1) & 3][1] - P[i][1], P[(i + 1) & 3][2] - P[i][2] });
            mn = sides[0];
            for (int i = 0; i < 4; i++) if (r_lt(sides[i], mn, p)) mn = sides[i];
            if (r_lt(cd, 0, p) || r_ge(cd, mn * 0.5, p)) return 0;
        }
        for (int i = 0; i < 4; i++) for (int k = 0; k < 3; k++) P[i][k] = s * n[k] + P[i][k];
        double u[3], w[3], A[3], B[3], C[3], D[3];
        unit_ab(P[0], P[1], u);                         /* u = unit(P2 - P1), w = unit(P4 - P1) */
        unit_ab(P[0], P[3], w);
        for (int k = 0; k < 3; k++) {
            A[k] = cd * u[k] + P[0][k] + cd * w[k];      /* FUN_180135370(P1, u, d, w, d) */
            B[k] = (P[1][k] - cd * u[k]) + cd * w[k];    /* FUN_1801353e0(P2, u, d, w, d) */
        }
        if (pt_equal(A, B)) { iss(cfg, st, 0x24, 0, 0x248, ""); iss(cfg, st, 0x25, 0, 0x248, ""); iss(cfg, st, 7, 0, 0x248, ""); return 0; }
        for (int k = 0; k < 3; k++) {
            C[k] = cd * u[k] + P[3][k] + cd * -w[k];     /* FUN_180135370(P4, u, d, -w, d) */
            D[k] = (P[2][k] - cd * u[k]) + cd * -w[k];   /* FUN_1801353e0(P3, u, d, -w, d) */
        }
        if (pt_equal(C, D)) { iss(cfg, st, 0x26, 0, 0x248, ""); iss(cfg, st, 0x27, 0, 0x248, ""); iss(cfg, st, 7, 0, 0x248, ""); return 0; }
        double (*F)[3] = malloc(sizeof(double[3]) * n1), (*G)[3] = malloc(sizeof(double[3]) * n1);
        for (int i = 0; i < n1; i++) { lerp_n(A, B, i, n1, F[i]); lerp_n(C, D, i, n1, G[i]); }
        m_premove(&m, o, A, n, m.rr);                   /* FUN_180134b30(A, n, r) */
        int saved = m.t2b0, N = n1 * n2;
        for (int i = 0; i < n1; i++) {                  /* rows alternate: F[i] -> G[i], then G[i] -> F[i] */
            const double *st0 = (i & 1) ? G[i] : F[i], *en = (i & 1) ? F[i] : G[i];
            for (int j = 0; j < n2; j++) {
                double Q[3];
                lerp_n(st0, en, j, n2, Q);
                pl_point(&m, o, Q, n, m.rr, i * n2 + j, N, (int)use_h, h, &saved);
            }
            m.t2b0 = saved;                             /* end of row: [0x56] = the value saved at point 0 */
        }
        free(F); free(G);
        m_retract(&m, o, NULL);                         /* FUN_180136110(.., 0) */
        plane_geo(geo, n, P, 4);
        return 0;
    }

    /* ---- mtype 3: FUN_18012a340 */
    /* gate: P1 == P2 && [0x56] != 0 && [0x84] != 3 -> error ([0x84] is reset to 2 at the end of FUN_18012cb30) */
    if (pt_equal(P[0], P[1])) {
        if (m.t2b0 != 0) { iss_close(cfg, st, 0x24, 0x25, 0); return 0; }
        fail(err, errn, "Plane %u: circular plane with centre = normal point and [0x56] 0 (zero normal) NOT DECODED", st->id);
        return -1;
    }
    double n[3], X[3], Y[3];
    unit_ab(P[0], P[1], n);                             /* [0x13] = unit(P2 - P1) (FUN_180200d80) */
    for (int k = 0; k < 3; k++) { P[0][k] = s * n[k] + P[0][k]; P[1][k] = s * n[k] + P[1][k]; }
    double rho = R - edge;                              /* CMaCircle(R - e, P1, n) */
    if (rho <= 0.0) { fail(err, errn, "Plane %u: circle radius <= 0 (CMaCircle throws) NOT DECODED", st->id); return -1; }
    orthonormal_x(n, X);
    cross(n, X, Y);                                     /* CMaNonLinearGeometry::GetTransformation: Y = Z x X (asm 0x180097443) */
    /* CMaCircle::ToPointArray(N + 1) -> ToPolyline: step 2 pi / N, (rho, 0) rotated by (c, s); the snaps (|c| ~ 1 -> s = 0,
       |s| ~ 1 -> c = 0, |c - s| < MaGetTol -> both their mean) change only N = 4 / 8 by < 1e-15 */
    double th = 6.283185307179586 / (double)npts, c = cos(th), sn = sin(th);
    if (npts == 4) c = 0.0;
    else if (npts == 8) { c = (c + sn) * 0.5; sn = c; }
    double (*Q)[3] = calloc((size_t)npts, sizeof(double[3])), x = rho, y = 0.0;
    for (int k = 0; k < npts; k++) {
        if (k > 0) { double nx = x * c - y * sn; y = y * c + x * sn; x = nx; }
        for (int i = 0; i < 3; i++) Q[k][i] = P[0][i] + x * X[i] + y * Y[i];
    }
    m_premove(&m, o, Q[0], n, m.rr);                    /* FUN_180134b30(Q0, n, r) */
    int saved = m.t2b0;
    for (int k = 0; k < npts; k++)                      /* radius 0 in the point moves (asm: xmm8 = 0 at 0x18012a48f) */
        pl_point(&m, o, Q[k], n, 0.0, k, npts, (int)use_h, h, &saved);
    m.t2b0 = saved;
    free(Q);
    m_retract(&m, o, NULL);
    plane_geo(geo, n, P, 1);
    return 0;
}

/* ------------------------------------------------------------------------------------------------ Circle (0x10030000) */
typedef struct Arc { double c[3]; int inside; double depth; long long use_rh; double start, end; int n; double D;
                     int type, sense; double u1[3], u2[3]; } Arc;      /* arcs (type 2 / 3): +0x380 sense 1 clockwise, 2 counter-clockwise; [0x80] / [0x83] */

/* prg FUN_180115680 (measurement type 1): point i and its retract direction (FUN_180135520, z 0) */
static void arc_point_at(const Arc *A, double ang, double P[3], double dv[3])
{
    double sn = sin(ang), cs = cos(ang);
    if (A->inside == 1) { dv[0] = -cs; dv[1] = -sn; } else { dv[0] = cs; dv[1] = sn; }
    dv[2] = 0;
    double R = A->D * 0.5;
    P[0] = R * cs + A->c[0]; P[1] = R * sn + A->c[1]; P[2] = A->c[2] + A->depth;
}
static void arc_point(const Arc *A, int i, int inch, double P[3], double dv[3])
{
    int n = A->n;
    if (A->type != 1) {                                 /* FUN_18010f930: equal steps from the start point to the end point */
        double d = ccw_deg(A->u1, A->u2);
        if (A->sense == 1) d = d > 0 ? -(360.0 - d) : 0.0;
        arc_point_at(A, (((double)i * (d / (double)(n - 1)) + A->start) / 180.0) * 3.141592653589793, P, dv);
        return;
    }
    double step = 0.0, st = A->start, en = A->end;
    if (r_eq(st, en, 0, inch)) step = 360.0 / (double)n;
    if (r_eq(en - st, 360.0, 0, inch)) n = n + 1;
    if (st < en) step = (en - st) / (double)(n - 1);
    if (en < st) step = (360.0 - (st - en)) / (double)(n - 1);
    double ang = (double)i * step + st;
    if (r_gt(ang, 180.0, 4)) ang = ang - 360.0;
    arc_point_at(A, (ang / 180.0) * 3.141592653589793, P, dv);
}

/* prg FUN_180134da0: positioning at the retract height: kind 4 to (P + (rad + a) d).xy, z = P.z + max(hrel, (rad + a) d.z), then
   the protected move (kind 4, 7 when +0x2b0 == 1) to P + (rad + a) d, z - rad */
static void m_rh_position(const Meas *m, PmvRecs *o, const double P[3], const double dv[3], double rad, double hrel)
{
    double s = rad + m->a, z = s * dv[2];
    if (hrel < z) hrel = z;
    emit(o, PMV_PROTECTED, m->sid, s * dv[0] + P[0], s * dv[1] + P[1], hrel + P[2]);
    m_protected(m, o, P, dv, rad);
}

/* prg FUN_1801376c0 (toolpath type 3, point i > 0): the move from point i - 1 to point i around the arc at the standoff.
   NOT DECODED for touch-trigger probes (CMaCircularArc::ToPolyline loop, OOMaths) - see arc_move below. */
static int arc_move(Meas *m, const Arc *A, PmvRecs *o, int i, int inch, int probe_type, double hrel, char *err, size_t errn);

static void m_measure_retract(const Meas *m, PmvRecs *o, const double P[3], const double dv[3], double rad, double hrel);

/* prg FUN_1801159d0 (measurement type 1). hrel = [100] retract height - [0x68] depth when [0x6d] == 2 (FUN_180118fe0 /
   FUN_1801183b0), else 0 */
static int arc_point_moves(Meas *m, const Arc *A, PmvRecs *o, int i, int inch, int probe_type, double hrel, char *err, size_t errn)
{
    double P[3], dv[3];
    arc_point(A, i, inch, P, dv);
    int save = m->t2b0;
    if (i == 0) m->t2b0 = 2;
    if (m->t2b4 == 3 && i != 0) {                       /* param_3 = 0 from both callers */
        if (arc_move(m, A, o, i, inch, probe_type, hrel, err, errn) < 0) return -1;
    } else if (A->use_rh == 2 && i != 0) m_rh_position(m, o, P, dv, m->rr, hrel);
    else m_protected(m, o, P, dv, m->rr);
    if (i == 0) m->t2b0 = save;
    int last = A->n - 1;
    if (i == last) { save = m->t2b0; m->t2b0 = 2; }
    if (A->use_rh == 2 && i != last) m_measure_retract(m, o, P, dv, m->rr, hrel);
    else m_measure(m, o, P, dv, m->rr);
    if (i == last) m->t2b0 = save;
    return 0;
}


/* ---- OOMaths (OOMaths_vc2010.dll, Ghidra dump work/probe/ghoom/OOMaths_all.c) for the toolpath type 3 arc move, in the plane of
   the arcs (both arcs lie at out.z with normal +Z: CMaCircularArc(centre, start, end, sense) 0x180076f40 builds a CMaCircle of
   radius (|start - c| + |end - c|) / 2 about the static vector DAT_18015bc00 = (0, 0, 1)). Sense 1 (prg passes +0x380 == 2) = from
   start to end with increasing parameter (ToPolyline 0x18007c560: end parameter += 2 pi when <= start). */
typedef struct OArc { double c[2], r, t0, t1; } OArc;      /* t1 > t0, t1 - t0 <= 2 pi */

static OArc oarc(const double c[3], const double s[3], const double e[3])
{
    OArc a;
    a.c[0] = c[0]; a.c[1] = c[1];
    a.r = (hypot(s[0] - c[0], s[1] - c[1]) + hypot(e[0] - c[0], e[1] - c[1])) * 0.5;
    a.t0 = atan2(s[1] - c[1], s[0] - c[0]);
    a.t1 = atan2(e[1] - c[1], e[0] - c[0]);
    if (a.t1 <= a.t0) a.t1 += 2 * M_PI;
    return a;
}

/* GetParameter in range (CMaCircularArc::DistanceTo(CMaPoint) 0x18007a6d0: t or t + 2 pi within [start, end]) */
static int oarc_in(const OArc *a, double x, double y)
{
    double t = atan2(y - a->c[1], x - a->c[0]);
    return (a->t0 <= t && t <= a->t1) || (a->t0 <= t + 2 * M_PI && t + 2 * M_PI <= a->t1);
}

/* CMaCircularArc::DistanceTo(CMaPoint) 0x18007a6d0: the circle point on the ray centre -> p when inside the arc's range, else the
   nearer end point */
static double oarc_pt(const OArc *a, double x, double y)
{
    double dx = x - a->c[0], dy = y - a->c[1], l = hypot(dx, dy);
    if (l < 1e-4) return a->r;                          /* point at the centre: the start point (vtable +0x38), distance r */
    double qx = a->c[0] + dx / l * a->r, qy = a->c[1] + dy / l * a->r;
    if (oarc_in(a, qx, qy)) return hypot(qx - x, qy - y);
    double d0 = hypot(a->c[0] + a->r * cos(a->t0) - x, a->c[1] + a->r * sin(a->t0) - y);
    double d1 = hypot(a->c[0] + a->r * cos(a->t1) - x, a->c[1] + a->r * sin(a->t1) - y);
    return d1 <= d0 ? d1 : d0;
}

/* CMaLineSegment::DistanceTo(CMaPoint): closest point of segment ab to p */
static double seg_pt(const double a[2], const double b[2], double x, double y, double q[2])
{
    double ux = b[0] - a[0], uy = b[1] - a[1], l2 = ux * ux + uy * uy, t = 0;
    if (l2 > 0) t = ((x - a[0]) * ux + (y - a[1]) * uy) / l2;
    if (t < 0) t = 0;
    if (t > 1) t = 1;
    q[0] = a[0] + t * ux; q[1] = a[1] + t * uy;
    return hypot(q[0] - x, q[1] - y);
}

/* CMaCircularArc::IntersectWith(CMaLineSegment, ..., 1): the segment meets the arc */
static int oarc_hits(const OArc *a, const double p[2], const double q[2])
{
    double fx = p[0] - a->c[0], fy = p[1] - a->c[1], ux = q[0] - p[0], uy = q[1] - p[1];
    double A = ux * ux + uy * uy, B = 2 * (fx * ux + fy * uy), C = fx * fx + fy * fy - a->r * a->r;
    if (A <= 0) return 0;
    double D = B * B - 4 * A * C;
    if (D < 0) return 0;
    for (int k = 0; k < 2; k++) {
        double t = (-B + (k ? 1 : -1) * sqrt(D)) / (2 * A);
        if (t >= 0 && t <= 1 && oarc_in(a, p[0] + t * ux, p[1] + t * uy)) return 1;
    }
    return 0;
}

/* CMaCircularArc::DistanceTo(CMaLineSegment) 0x18007add0 (coplanar): 0 when they meet; else when the segment's closest point Q to the
   centre is not the centre and the segment centre -> Q meets the arc: that distance; else the least of arc - segment ends and
   segment - arc ends */
static double oarc_seg(const OArc *a, const double p[2], const double q[2])
{
    if (oarc_hits(a, p, q)) return 0.0;
    double Q[2], c[2] = { a->c[0], a->c[1] };
    seg_pt(p, q, c[0], c[1], Q);
    if (fabs(Q[0] - c[0]) >= 1e-4 || fabs(Q[1] - c[1]) >= 1e-4) {
        double l = hypot(Q[0] - c[0], Q[1] - c[1]);
        if (l >= a->r) {
            double X[2] = { c[0] + (Q[0] - c[0]) / l * a->r, c[1] + (Q[1] - c[1]) / l * a->r };
            if (oarc_in(a, X[0], X[1])) return l - a->r;
        }
    }
    double tmp[2], d = oarc_pt(a, p[0], p[1]), e = oarc_pt(a, q[0], q[1]);
    if (e < d) d = e;
    e = seg_pt(p, q, a->c[0] + a->r * cos(a->t0), a->c[1] + a->r * sin(a->t0), tmp);
    if (e < d) d = e;
    e = seg_pt(p, q, a->c[0] + a->r * cos(a->t1), a->c[1] + a->r * sin(a->t1), tmp);
    if (e < d) d = e;
    return d;
}

/* CMaCircularArc::ToPolyline(n) 0x18007c560: n points, equal parameter steps from start to end (incremental rotation) */
static void oarc_poly(const OArc *a, int n, double (*pts)[2])
{
    double st = (a->t1 - a->t0) / (double)(n - 1), cs = cos(st), sn = sin(st);
    double x = a->r * cos(a->t0), y = a->r * sin(a->t0);
    pts[0][0] = x; pts[0][1] = y;
    for (int k = 1; k < n - 1; k++) { double nx = x * cs - y * sn; y = y * cs + x * sn; x = nx; pts[k][0] = x; pts[k][1] = y; }
    pts[n - 1][0] = a->r * cos(a->t1); pts[n - 1][1] = a->r * sin(a->t1);
    for (int k = 0; k < n; k++) { pts[k][0] += a->c[0]; pts[k][1] += a->c[1]; }
}

/* FUN_1801376c0 touch-trigger branch: arc1 = standoff arc prev -> out, arc2 = the circle arc P_{i-1} -> P_i (at out.z); n = 2, 3,
   ... until CMaPolyline::DistanceTo(arc2) 0x18007fb10 > 0.8 a |d.xy| + |d.xy| rad (FUN_1800406b0, 4 / 5 decimals) and the first
   segment's mid point is within 1.2 a |d.xy| + |d.xy| rad - 1e-4 of arc2; then kind 4 to polyline points 1 .. n - 1 (FUN_18003d150) */
static int arc_polyline(Meas *m, const Arc *A, PmvRecs *o, const double P[3], const double dv[3], const double Pp[3],
                        const double dp[3], const double out[3], const double prev[3], const double cz[3], int inch,
                        char *err, size_t errn)
{
    (void)dp;
    double p2[3] = { Pp[0], Pp[1], out[2] }, p3[3] = { P[0], P[1], out[2] };
    int cw = A->type != 1 && A->sense == 1;             /* clockwise: the arc from the end, its points backwards */
    OArc a1 = cw ? oarc(cz, out, prev) : oarc(cz, prev, out), a2 = cw ? oarc(cz, p3, p2) : oarc(cz, p2, p3);
    double dl = sqrt(dv[0] * dv[0] + dv[1] * dv[1]), rad = m->rr;
    double lo = dl * m->a * 0.8 + dl * rad, hi = dl * m->a * 1.2 + dl * rad;
    for (int n = 2; n <= 100000; n++) {
        double (*pts)[2] = malloc(sizeof(double[2]) * n);
        oarc_poly(&a1, n, pts);
        if (cw) for (int i = 0, j = n - 1; i < j; i++, j--) for (int q = 0; q < 2; q++) { double t = pts[i][q]; pts[i][q] = pts[j][q]; pts[j][q] = t; }
        double d = 1e300;
        for (int k = 1; k < n; k++) {
            double e = oarc_seg(&a2, pts[k - 1], pts[k]);
            if (e < d) { d = e; if (fabs(e) < 1e-4) break; }
        }
        int c5 = r_gt(d, lo, 4 + (inch != 0));
        double d2 = oarc_pt(&a2, (pts[0][0] + pts[1][0]) / 2.0, (pts[0][1] + pts[1][1]) / 2.0);
        double e = hi - d2;
        int b4 = !(1e-11 <= 1e-4 - e && e < 1e-4);
        if (c5 && b4) {
            for (int k = 1; k < n; k++) emit(o, PMV_PROTECTED, m->sid, pts[k][0], pts[k][1], out[2]);
            free(pts);
            return 0;
        }
        free(pts);
    }
    fail(err, errn, "Circle %u: arc move polyline did not converge", m->sid);
    return -1;
}

/* prg FUN_1801376c0, called by FUN_1801159d0 for toolpath type 3 and i != 0 in place of the protected move. With s = rad + a:
   out = P_i + s d_i (z: P_i.z + s d_i.z - rad), prev = (P_{i-1} + s d_{i-1}).xy at out.z, centre' = (centre.xy, out.z).
   When out != prev and prev != centre' (FUN_1801030f0 tolerance): ProbeType == 1 (scanning; FUN_1801363a0 -> FUN_18004deb0 ->
   IpdbProbe slot 5) -> one kind 5 record (FUN_180043a40: +0x110 prev, +0x128 out, +0x140 centre', +0x158 arc mid point, +0x170
   (0, 0, 1), +0x108 = +0x380 = 2) - mcprobe writes G1 "12" to out; other probes -> kind 4 points along the standoff arc
   (OOMaths polyline). Else nothing. */
static int arc_move(Meas *m, const Arc *A, PmvRecs *o, int i, int inch, int probe_type, double hrel, char *err, size_t errn)
{
    (void)hrel;
    double P[3], dv[3], Pp[3], dp[3];
    arc_point(A, i, inch, P, dv);
    arc_point(A, i - 1, inch, Pp, dp);
    double rad = m->rr, s = rad + m->a;
    double out[3] = { s * dv[0] + P[0], s * dv[1] + P[1], (s * dv[2] + P[2]) - rad };
    double prev[3] = { s * dp[0] + Pp[0], s * dp[1] + Pp[1], out[2] };
    double cz[3] = { A->c[0], A->c[1], out[2] };
    if (pt_equal(out, prev) || pt_equal(prev, cz)) return 0;
    if (probe_type < 0) { fail(err, errn, "circle toolpath type 3: the Cycle's probe among %d database probes is NOT DECODED", -probe_type); return -1; }
    if (probe_type == 1) { emit(o, PMV_KIND5, m->sid, out[0], out[1], out[2]); return 0; }
    return arc_polyline(m, A, o, P, dv, Pp, dp, out, prev, cz, inch, err, errn);
}

static void rot_z(const double v[3], double deg, double o[3]);
/* FUN_180118fe0 angle normalisation, C = 1e-4: start <= end <= start + 360 */
static void arc_norm(double *start, double *end)
{
    for (;;) { double d = *start - *end; if (1e-4 - d >= 1e-11 && d < 1e-4) break; *start -= 360.0; }
    for (;;) {
        double d = (*end - *start) - 360.0;
        if (1e-4 - d >= 1e-11 && d < 1e-4 && (fabs(fabs(d) - 1e-4) < 1e-11 || 1e-4 <= fabs(d))) break;
        *end -= 360.0;
    }
}

/* an arc: measurement type 2 (centre, radius and two angles) and 3 (centre and two points): the same slot 9 FUN_180118fe0, properties
   FUN_1801177b0, checks FUN_180118780 and FUN_180115380 */
static int gen_arc1(const PmvStmt *st, const PmvStmt *cycle, const PmvConfig *cfg, const Meas *m0, int type, double va[3], PmvRecs *o, char *err, size_t errn)
{
    Meas m = *m0; Arc A; (void)cycle;
    int p = 4 + (cfg->inch != 0), bad = 0, son = pint(st, 0x20, 1) == 2, dir = (int)pint(st, 0xb, 0), tdir = (int)pint(st, 0x14, 0), tt = (int)pint(st, 0x15, 0);
    double s = son ? pnum(st, 0x21, 0) : 0.0, R = pnum(st, 0x22, 0), l1 = pnum(st, 0xa, 0), l2 = pnum(st, 0x16, 0), P1[3], P2[3];
    static const double X[3] = { 1, 0, 0 };
    ppos(st, 2, A.c); ppos(st, 0xd, P1); ppos(st, 0xe, P2);
    A.type = type; A.inside = (int)pint(st, 0xc, 1); A.depth = pnum(st, 8, 0); A.use_rh = pint(st, 0x1e, 1); A.n = (int)pint(st, 6, 3);
    if (pmv_prop(st, 7) && !pmv_prop(st, 7)->hidden) bad |= neg_err(cfg, st, 7, pnum(st, 7, 0));
    if (type == 3) { A.start = 0; A.end = 180.0; }
    else {
        A.start = pnum(st, 0x1c, 0); A.end = pnum(st, 0x1d, 0);
        bad |= angle_err(cfg, st, 0x1c, A.start, -180.0, 360.0); bad |= angle_err(cfg, st, 0x1d, A.end, -180.0, 360.0);
        if (r_eq(A.end + 360.0, A.start, 1, cfg->inch)) { bad = 1; iss(cfg, st, 3, 0, 0x243, ""); iss(cfg, st, 4, 0, 0x243, ""); }
    }
    if (r_lt(l1, -m.r, p)) { bad = 1; iss(cfg, st, 0xa, 0, 0x2a8, "l", -m.r); }
    if (r_lt(l2, -m.r, p)) { bad = 1; iss(cfg, st, 0x16, 0, 0x2a8, "l", -m.r); }
    /* toolpath type 0x15 ([900]): 1 -> [0x56] 1, 2 / 4 -> 2, 3 -> +0x2b4 3; 1 and 3 without a retract height; 4 = 3 points */
    m.t2b0 = tt == 1 ? 1 : tt == 2 || tt == 4 ? 2 : 0; m.t2b4 = tt == 4 ? 2 : tt;
    if (tt == 1 || tt == 3) A.use_rh = 1;
    if (tt == 4) A.n = 3; else bad |= range_err(cfg, st, 6, A.n, 3, 1000);
    if (bad) return 0;
    arc_norm(&A.start, &A.end);
    if (type == 2) {
        double d = fabs(A.start - A.end);
        if (r_eq(d, 360.0, 0, cfg->inch) || r_eq(d, 0, 0, cfg->inch)) { iss(cfg, st, 0x1c, 0, 0x278, ""); iss(cfg, st, 0x1d, 0, 0x278, ""); }
        double e[3];
        rot_z(X, A.start, e); for (int i = 0; i < 3; i++) P1[i] = R * e[i] + A.c[i];
        rot_z(X, A.end, e); for (int i = 0; i < 3; i++) P2[i] = R * e[i] + A.c[i];
        val3(cfg, st, 0xd, P1); val3(cfg, st, 0xe, P2);
    } else {                                            /* FUN_180118780 */
        if (pt_equal(A.c, P1)) { iss_close(cfg, st, 2, 0xd, 0); return 0; }
        if (pt_equal(A.c, P2)) { iss_close(cfg, st, 2, 0xe, 0); return 0; }
        if (pt_equal(P1, P2)) { iss_close(cfg, st, 0xd, 0xe, 0); return 0; }
    }
    double e1[3], e2[3];
    for (int i = 0; i < 3; i++) { e1[i] = P1[i] - A.c[i]; e2[i] = P2[i] - A.c[i]; }
    double r1 = vlen(e1), r2 = vlen(e2);
    if (r_gt(fabs(r1 - r2), cfg->inch ? 0x1.9cd34019cd341p-12 : 0.01, p)) { iss(cfg, st, 0xd, 0, 0x20e, ""); iss(cfg, st, 0xe, 0, 0x20e, ""); iss(cfg, st, 2, 0, 0x20e, ""); return 0; }
    R = (r2 + r1) * 0.5;
    double Rs = A.inside == 2 ? R + s : R - s, t0 = r_gt(m.a, m.c, p) ? m.a : m.c, t = A.inside == 1 ? (m.r * 2.0 + t0) * 0.5 + s : son ? -R : 0.0;
    va[0] = R; val1(cfg, st, 1, Rs); val1(cfg, st, 9, Rs * 2.0); val1(cfg, st, 0x22, R); val1(cfg, st, 0x23, R * 2.0);
    if (A.inside != 1 && r_ge(s, R, p) && pmv_prop(st, 0x21) && !pmv_prop(st, 0x21)->hidden) iss(cfg, st, 0x21, 0, 0x2b6, "pl", 0x21, R);
    if (r_le(R, t, p)) { iss(cfg, st, 0x22, 0, son ? 0x83c : 0x2e0, "pl", 0x22, t); iss(cfg, st, 0x21, 0, son ? 0x83c : 0x2e0, "pl", 0x22, t); return 0; }
    t = A.inside == 1 ? (m.r * 2.0 + t0) * 0.5 : 0.0;
    if (!r_gt(R, t, p)) { static const uint32_t q[3] = { 0xd, 0xe, 2 }; for (int i = 0; i < 3; i++) iss(cfg, st, q[i], 0, 0x2a5, "pppl", 0xd, 0xe, 2, t); return 0; }
    /* FUN_180115380: the three in one plane Z */
    const double *q[3] = { A.c, P1, P2 }; static const uint32_t qi[3] = { 2, 0xd, 0xe };
    for (int i = 0; i < 3; i++) for (int j = i + 1; j < 3; j++) if (!r_eq(q[i][2], q[j][2], 0, cfg->inch)) {
        iss(cfg, st, qi[i], 0, 0x25f, "pp", (int)qi[i], (int)qi[j]); iss(cfg, st, qi[j], 0, 0x25f, "pp", (int)qi[i], (int)qi[j]); return 0; }
    double circ = R * 6.283185307179586;
    if (!r_gt(circ, 0.0, p)) return 0;
    double a1 = ((m.rr + l1) / circ) * 360.0, a2 = ((m.rr + l2) / circ) * 360.0;
    if (type == 3) {
        unit_ab(A.c, P1, e1); unit_ab(A.c, P2, e2);
        A.start = ccw_deg(X, e1); A.end = ccw_deg(X, e2);
        va[1] = A.start; va[2] = A.end; val1(cfg, st, 3, A.start); val1(cfg, st, 4, A.end);
    }
    double b1 = dir == 2 ? a1 + A.start : A.start - a1, b2 = dir == 2 ? A.end - a2 : a2 + A.end, d;
    if (r_gt(A.end, A.start, 4)) { d = A.end - A.start; if (dir != 2) d = 360.0 - d; }
    else { d = A.start - A.end; if (dir == 2) d = 360.0 - d; }
    d = (d / 360.0) * circ;
    if (r_gt(l1, d, p)) { iss(cfg, st, 0xa, 0, 0x295, "l", d); return 0; }
    if (r_gt(l2, d, p)) { iss(cfg, st, 0x16, 0, 0x281, "l", d); return 0; }
    if (r_gt(m.r * 2.0 + l2 + l1, d, p)) { iss(cfg, st, 0xa, 0, 0x541, ""); iss(cfg, st, 0x16, 0, 0x541, ""); return 0; }
    A.start = b1; A.end = b2;
    if (r_gt(fabs(b2 - b1), 360.0, 4)) { iss(cfg, st, 0xa, 0, 0x1c4, "l", m.r); iss(cfg, st, 0x16, 0, 0x1c4, "l", m.r); return 0; }
    if (tdir == 2) { A.start = b2; A.end = b1; }
    A.sense = (dir == 1 ? tdir != 1 : tdir == 1) + 1;
    if (tt == 4) val1(cfg, st, 6, 3);       /* 180118fe0: Macro 3 Point */
    for (int i = 0; i < 2; i++) { double g = (i ? A.end : A.start) / 180.0 * 3.141592653589793, *u = i ? A.u2 : A.u1; u[0] = cos(g); u[1] = sin(g); u[2] = 0; }
    A.D = Rs * 2.0;
    double hrel = A.use_rh == 2 ? pnum(st, 7, 0) - A.depth : 0.0, P[3], dv[3];
    if (m.t2b4 == 3 && A.inside == 1 && R <= m.a + m.rr) { m.t2b4 = 2; m.t2b0 = 2; }
    arc_point(&A, 0, cfg->inch, P, dv);
    m_premove(&m, o, P, dv, m.rr);
    for (int i = 0; i < A.n; i++)
        if (arc_point_moves(&m, &A, o, i, cfg->inch, cfg->probe_type, hrel, err, errn) < 0) return -1;
    m_retract(&m, o, NULL);
    return 0;
}

static int gen_arc(const PmvStmt *st, const PmvStmt *cycle, const PmvConfig *cfg, const Meas *m, int type, PmvRecs *o, char *err, size_t errn)
{
    double va[3] = { pnum(st, 0x22, 0), pnum(st, type == 2 ? 0x1c : 3, 0), pnum(st, type == 2 ? 0x1d : 4, 0) };
    int rc = gen_arc1(st, cycle, cfg, m, type, va, o, err, errn);
    /* the validator's warning of a measured range below 180 degrees: FUN_1801161e0 (type 2), FUN_180115dc0 (type 3) */
    static const uint32_t W[2][5] = { { 0x1c, 0x1d, 0xa, 0x16, 0 }, { 0xd, 0xe, 2, 0xa, 0x16 } };
    double a = va[1], b = va[2], k = r_gt(va[0], 0, 4 + (cfg->inch != 0)) ? 360.0 / (va[0] * 6.283185307179586) : 0, C[3], P[3], Q[3];
    if (type == 2) arc_norm(&a, &b);
    else {
        ppos(st, 2, C); ppos(st, 0xd, P); ppos(st, 0xe, Q);
        if ((fabs(P[0] - C[0]) < 1e-4 && fabs(P[1] - C[1]) < 1e-4) || (fabs(Q[0] - C[0]) < 1e-4 && fabs(Q[1] - C[1]) < 1e-4)) return rc;
    }
    double d = b > a ? b - a : 360.0 - (a - b);
    if (pint(st, 0xb, 0) != 2) d = 360.0 - d;
    d -= pnum(st, 0xa, 0) * k + pnum(st, 0x16, 0) * k;
    if (180.0 - d >= 1e-4 - 1e-11) for (int i = 0; i < 5 && W[type - 2][i]; i++) iss(cfg, st, W[type - 2][i], 1, 0x550, "a", 180.0);
    return rc;
}

/* CprgMeasuredArc: GenerateToolPath slot 9 = prg FUN_180118fe0, properties FUN_1801177b0 */
static int gen_circle(const PmvStmt *st, const PmvStmt *cycle, const PmvConfig *cfg, int usage, PmvRecs *o, char *err, size_t errn)
{
    Meas m;
    if (!meas_load(&m, st, cycle, cfg, usage)) return 0;
    long long mt = pint(st, 0xf, 0);
    if (mt == 2 || mt == 3) return gen_arc(st, cycle, cfg, &m, (int)mt, o, err, errn);
    if (mt != 1) { fail(err, errn, "Circle %u: measurement type %lld (FUN_1801167f0) NOT DECODED", st->id, mt); return -1; }
    double s = pint(st, 0x20, 1) == 2 ? pnum(st, 0x21, 0) : 0.0;    /* [0x5a] */
    Arc A; A.type = 1; A.sense = 2;
    ppos(st, 2, A.c);                                   /* +0x350 centre */
    A.inside = (int)pint(st, 0xc, 1);                   /* +0x37c 1 inside */
    A.depth = pnum(st, 8, 0);                           /* +0x340 */
    A.use_rh = pint(st, 0x1e, 1);                       /* [0x6d] */
    A.start = pnum(st, 3, 0); A.end = pnum(st, 4, 0);   /* [0x62] / [0x61] */
    A.n = (int)pint(st, 6, 3);                          /* [0x69] */
    A.D = pnum(st, 0x23, 0);                            /* +0x328 */
    double R0 = A.D * 0.5;                              /* [99], before the stock change */
    /* FUN_1801177b0's checks in its order */
    int p = 4 + (cfg->inch != 0), bad = 0, son = pint(st, 0x20, 1) == 2;
    if (pmv_prop(st, 7) && !pmv_prop(st, 7)->hidden) bad |= neg_err(cfg, st, 7, pnum(st, 7, 0));
    if (A.inside == 1) {
        double t = (r_gt(m.a, m.c, p) ? m.r * 2.0 + m.a : m.r * 2.0 + m.c) + s * 2.0;
        if (r_le(A.D, t, p)) for (int k = 0; k < 2; k++) { bad = 1; iss(cfg, st, k ? 0x21 : 0x23, 0, son ? 0x83c : 0x2e0, "pl", 0x23, t); }
    } else {
        double t = son ? -(A.D * 0.5) : 0.0;
        const PmvProp *q;
        if (r_le(A.D, t, p) && (q = pmv_prop(st, 0x23)) && !q->hidden) { bad = 1; iss(cfg, st, 0x23, 0, 0x292, "pl", 0x23, t); }
        if (r_le(s, t, p) && (q = pmv_prop(st, 0x21)) && !q->hidden) { bad = 1; iss(cfg, st, 0x21, 0, 0x292, "pl", 0x21, t); }
    }
    {   /* the validator FUN_1801149d0: an arc of less than 180 degrees */
        double a1 = A.start, a2 = A.end; arc_norm(&a1, &a2);
        double arc = fabs(a2 - a1);
        if (arc >= 1e-4 - 1e-11 && 180.0 - arc >= 1e-4 - 1e-11) { iss(cfg, st, 3, 1, 0x550, "a", 180.0); iss(cfg, st, 4, 1, 0x550, "a", 180.0); }
    }
    bad |= angle_err(cfg, st, 3, A.start, -180.0, 360.0);
    bad |= angle_err(cfg, st, 4, A.end, -180.0, 360.0);
    if (r_eq(A.end + 360.0, A.start, 1, cfg->inch)) { bad = 1; iss(cfg, st, 3, 0, 0x243, ""); iss(cfg, st, 4, 0, 0x243, ""); }
    int tt = (int)pint(st, 5, 0);                       /* +0x2b4 toolpath type */
    /* CprgMeasuredArc vtable slot 55 = prg FUN_180114c00 (the property update run on load / change): measurement type 1 and outside
       (prop 0xc == 2) -> toolpath type item 1 disabled, a stored 1 set to 2 (enum slot 0x80; +0x430 = 2). Wine oracle c_out_tt1:
       the saved program has prop 5 = 2. */
    if (A.inside == 2 && tt == 1) tt = 2;
    m.t2b4 = tt;
    m.t2b0 = tt == 1 ? 1 : (tt == 2 || tt == 4 || tt == 5) ? 2 : 0;
    if ((tt == 4 || tt == 5) && A.inside == 2) A.use_rh = 2;
    if (tt == 3 || tt == 1) A.use_rh = 1;
    if (tt == 4) A.n = 3;
    else if (tt == 5) A.n = 4;
    if (tt != 4 && tt != 5) bad |= range_err(cfg, st, 6, A.n, 3, 1000);
    double R22 = A.D * 0.5;
    A.D = A.inside == 1 ? A.D - 2 * s : A.D + 2 * s;
    if (bad) return 0;
    val1(cfg, st, 0x22, R22);
    val1(cfg, st, 9, A.D); val1(cfg, st, 1, A.D * 0.5);
    arc_norm(&A.start, &A.end);
    if (!r_gt(R0 * 6.283185307179586, 0.0, 4 + (cfg->inch != 0))) return 0;   /* circumference [99] * 2 pi must be > 0 */
    /* [100] retract height (prop 7) - [0x68] depth when [0x6d] == 2 (FUN_180118fe0 after the angle checks; FUN_1801183b0 the same) */
    double hrel = A.use_rh == 2 ? pnum(st, 7, 0) - A.depth : 0.0;
    double P[3], dv[3];
    if (tt == 5) {                                      /* FUN_1801183b0: 4 points, start = end = 0, order 0, 2, 1, 3 */
        static const int ord[4] = { 0, 2, 1, 3 };
        A.start = A.end = 0;
        arc_point(&A, 0, cfg->inch, P, dv);
        m_premove(&m, o, P, dv, m.rr);
        for (int k = 0; k < 4; k++)
            if (arc_point_moves(&m, &A, o, ord[k], cfg->inch, cfg->probe_type, hrel, err, errn) < 0) return -1;
        m_retract(&m, o, NULL);
        return 0;
    }
    if (tt == 3 && A.inside == 1 && R0 <= m.a + m.rr) { m.t2b4 = 2; m.t2b0 = 2; }
    arc_point(&A, 0, cfg->inch, P, dv);
    m_premove(&m, o, P, dv, m.rr);
    for (int i = 0; i < A.n; i++)
        if (arc_point_moves(&m, &A, o, i, cfg->inch, cfg->probe_type, hrel, err, errn) < 0) return -1;
    m_retract(&m, o, NULL);
    return 0;
}

/* ------------------------------------------------------------------------------------------------ Web / Pocket, Side, End */
/* CprgMeasuredWebPocket GenerateToolPath slot 9 = prg FUN_18013ca70 (properties FUN_18013bc60) writes no record: when it has exactly
   4 children it sets their properties (Side 1, Side 2, End 3, End 4 in child order) and they write the moves when the recursion
   reaches them: Side slot 9 FUN_180133bf0 (props FUN_1801331e0), End slot 9 FUN_18011b040 (props FUN_18011add0). The children's
   own stored properties are not read for these values, so the Web / Pocket's are derived here. */
typedef struct WP {
    double P1[3], P2[3], v[3], w, depth, rh, l1, l2;
    int inout, ends, ttype, npts, premove, retract;
    long long use_rh;
} WP;

static int wp_derive(const PmvStmt *wp, WP *o)
{
    double s = pint(wp, 0x1f, 1) == 2 ? pnum(wp, 0x20, 0) : 0.0;  /* [0x5a] */
    ppos(wp, 0x21, o->P1); ppos(wp, 0x22, o->P2);      /* [0x61..] / [0x64..] */
    o->inout = (int)pint(wp, 0x13, 1);                  /* [0x6e] 1 inside (pocket), 2 outside (web) */
    o->w = pnum(wp, 0x23, 0);                           /* [0x68] */
    o->w = o->inout == 1 ? o->w - 2 * s : o->w + 2 * s;
    o->use_rh = o->inout == 2 ? 2 : pint(wp, 0x16, 1);  /* [0x6d]; outside forces 2 */
    o->ends = (int)pint(wp, 0x12, 1);                   /* +0x36c measure ends */
    if (o->ends == 2) {                                 /* P1 / P2 shifted by s along P1 -> P2 */
        double u[3]; unit_ab(o->P1, o->P2, u);
        double k = o->inout == 1 ? s : -s;
        for (int i = 0; i < 3; i++) { o->P1[i] += k * u[i]; o->P2[i] -= k * u[i]; }
    }
    double e[3]; static const double mz[3] = { 0, 0, -1 };
    unit_ab(o->P1, o->P2, e);
    cross(e, mz, o->v);                                 /* [0x13..0x15] */
    o->depth = pnum(wp, 3, 0);                          /* [0x67] */
    o->ttype = (int)pint(wp, 4, 0);                     /* [0x56] toolpath type */
    o->npts = (int)pint(wp, 5, 0);                      /* [0x6c] points per side */
    o->l1 = pnum(wp, 7, 0); o->l2 = pnum(wp, 8, 0);     /* [0x69] / [0x6a] clearances */
    o->rh = pnum(wp, 0xa, 0);                           /* [0x6b] retract height */
    o->premove = pint(wp, 0x82, 1) != 1;
    o->retract = pint(wp, 0x83, 1) != 1;
    return 0;
}

/* The Web / Pocket's property reader prg FUN_18013bc60 (work/probe/dump/PP_prgProgram_all.c; its GenerateToolPath FUN_18013ca70
   runs FUN_180137200 and FUN_180136b20 = meas_load first, then the reader; reader failure = FUN_18013ca70 returns, no record and the
   children's properties are not set). The checks, in the reader's order; each one that fails leaves an error on the properties named
   (FUN_1800430f0 / FUN_180043010 / FUN_180049370(.., 0) = both; FUN_180050970 / FUN_180050480 range checks):
   1. props 0x84 == 2 && 0x85 == 1 && 0x12 == 2 -> error 0x843 on 0x12, return 0;
   2. P1.z != P2.z (FUN_1800408b0 mode 0) -> error 0x25f on 0x21 and 0x22, return 0;
   3. FUN_1801381a0 (prop 3) / FUN_1800505a0 (prop 5, range 2 .. 1000): NOT PORTED (np < 2 is caught in gen_side);
   4. inside (0x13 == 1): t = (a > c ? a : c) + 2 r (Meas [0x50] / [0x53] / [0x54], FUN_1800406b0 = r_gt); w - 2 s <= t
      (FUN_18004a620 = r_le) -> error 0x2e0 / 0x83c on 0x23; outside: FUN_180050970(0x23, 0, w) = w <= 0 -> error on 0x23;
   5. measure ends (0x12 == 2) with P1 / P2 moved by s (wp_derive): l1 + l2 > |P2 - P1| (FUN_1800406b0; FUN_180129d50 = the distance)
      -> error 0x2b6 on 7 and 8 (no return); FUN_180050480(7 / 8, clearance) = clearance < 0 (FUN_180040760 = r_lt) -> error on 7 / 8;
   6. inside: |P2 - P1| < t (FUN_1802011e0 = CMaVector(P2 - P1).Magnitude, FUN_180040760) -> error 0x81c on 0x21 and 0x22;
      outside: |P2 - P1| < 0.01 (0x3f847ae147ae147b; GetUnitMode (FUN_18003f320) == 2, inch: 0x3f39cd34019cd341) -> FUN_180049370 on
      0x21 and 0x22, return 0.
   Precision p = 4 / 5 (FUN_180049540, inch). An error counts (FUN_18004c6c0) only on a VISIBLE property (+0xe0).
   Returns 0 = no ported check fails, 1 = one fails with its error on a visible property, -1 = errors on hidden properties only
   (not collected: NOT DECODED what the children then do), -2 = meas_load fails (the reader does not run: no error). */
static int wp_errors(const PmvStmt *wp, const PmvStmt *cycle, const PmvConfig *cfg0, int usage, int report)
{
    PmvConfig c1 = *cfg0, *cfg = &c1; if (!report) c1.sink = NULL;      /* the messages once: at the Web / Pocket itself */
    int p = 4 + (cfg->inch != 0), hid = 0, nv = 0;
    const PmvProp *q;
#define WP_ERR(id, ...) do { if ((q = pmv_prop(wp, (id))) && !q->hidden) { nv++; iss(cfg, wp, (id), 0, __VA_ARGS__); } else hid = 1; } while (0)
    Meas m;
    if (!meas_load(&m, wp, cycle, cfg, usage)) return -2;
    if (pint(wp, 0x84, 0) == 2 && pint(wp, 0x85, 0) == 1 && pint(wp, 0x12, 0) == 2) { WP_ERR(0x12, 0x843, ""); return nv ? 1 : -1; }
    double P1[3] = { 0, 0, 0 }, P2[3] = { 0, 0, 0 };
    ppos(wp, 0x21, P1); ppos(wp, 0x22, P2);
    if (!r_eq(P1[2], P2[2], 0, cfg->inch)) {
        WP_ERR(0x21, 0x25f, "pp", 0x21, 0x22); WP_ERR(0x22, 0x25f, "pp", 0x21, 0x22); return nv ? 1 : -1; }
    WP w; wp_derive(wp, &w);
    int son = pint(wp, 0x1f, 1) == 2;
    double s = pint(wp, 0x1f, 1) == 2 ? pnum(wp, 0x20, 0) : 0.0, w0 = pnum(wp, 0x23, 0);
    double t = (r_gt(m.a, m.c, p) ? m.a : m.c) + 2.0 * m.r;
    if (w.inout == 1) {
        if (r_le(w0 - 2.0 * s, t, p)) {
            WP_ERR(0x23, son ? 0x83c : 0x2e0, "pl", 0x23, s * 2.0 + t);
            if ((q = pmv_prop(wp, 0x20)) && !q->hidden && r_ge(s, w0 * 0.5, p)) iss(cfg, wp, 0x20, 0, 0x2b6, "pl", 0x20, w0 * 0.5);
        }
    } else {
        double lo = son ? -(w0 * 0.5) : 0.0;
        if (r_le(w0, 0.0, p)) WP_ERR(0x23, 0x292, "pl", 0x23, 0.0);
        if ((q = pmv_prop(wp, 0x20)) && !q->hidden && r_le(s, lo, p)) WP_ERR(0x20, 0x292, "pl", 0x20, lo);
    }
    double d = sqrt((w.P2[0] - w.P1[0]) * (w.P2[0] - w.P1[0]) + (w.P2[1] - w.P1[1]) * (w.P2[1] - w.P1[1]) +
                    (w.P2[2] - w.P1[2]) * (w.P2[2] - w.P1[2]));
    if (w.ends == 2 && r_gt(w.l1 + w.l2, d, p)) { WP_ERR(7, 0x2b6, "PN", 7, 8, 0x10, d); WP_ERR(8, 0x2b6, "PN", 7, 8, 0x10, d); }
    if (r_lt(w.l1, 0.0, p)) WP_ERR(7, 0x242, "p", 7);
    if (r_lt(w.l2, 0.0, p)) WP_ERR(8, 0x242, "p", 8);
    if (w.inout == 1 ? r_lt(d, t, p) : 0) { WP_ERR(0x21, 0x81c, "l", t); WP_ERR(0x22, 0x81c, "l", t); }
    if (w.inout != 1 && r_lt(d, cfg->inch ? 0x1.9cd34019cd341p-12 : 0.01, p)) { WP_ERR(0x21, 0x247, "pp", 0x21, 0x22); WP_ERR(0x22, 0x247, "pp", 0x21, 0x22); }
#undef WP_ERR
    if (!nv && !hid) {
        double mid[3]; for (int i = 0; i < 3; i++) mid[i] = (w.P1[i] + w.P2[i]) * 0.5;
        val3(cfg, wp, 1, w.P1); val3(cfg, wp, 2, w.P2); val3(cfg, wp, 0x17, mid); val1(cfg, wp, 6, w.w); val1(cfg, wp, 0x10, d);
    }
    return nv ? 1 : hid ? -1 : 0;
}


/* prg FUN_180135da0: measure (as FUN_180135ad0), then kind 3 to (P + (rad + a) d).xy, z = P.z + max((rad + a) d.z, hrel) */
static void m_measure_retract(const Meas *m, PmvRecs *o, const double P[3], const double dv[3], double rad, double hrel)
{
    m_measure(m, o, P, dv, rad);
    double s = rad + m->a, z = s * dv[2];
    if (z <= hrel) z = hrel;
    emit(o, PMV_RETRACT, m->sid, s * dv[0] + P[0], s * dv[1] + P[1], z + P[2]);
}

/* Side: GenerateToolPath slot 9 = prg FUN_180133bf0 */
static int gen_side(const PmvStmt *st, const PmvStmt *wps, int idx, const PmvStmt *cycle, const PmvConfig *cfg, int usage, PmvRecs *o)
{
    WP w; wp_derive(wps, &w);
    Meas m;
    if (!meas_load(&m, st, cycle, cfg, usage)) return 0;
    m.premove = idx == 1 ? w.premove : 0;               /* Side 1 prop 0x82 = the Web / Pocket's; Side 2 1 */
    m.retract = idx == 2 && w.ends == 1 && w.retract;   /* Side 1 prop 0x83 = 1; Side 2 = (ends == 1 ? retract : 1) */
    double r = m.rr, A0[3], B0[3], A[3], B[3], u[3], n[3], dv[3];
    double hw = w.w * 0.5;
    for (int i = 0; i < 3; i++) {                       /* side props 1 / 2 = P1 / P2 +- w/2 v (FUN_18013ca70) */
        A0[i] = w.P1[i] + (idx == 1 ? hw : -hw) * w.v[i];
        B0[i] = w.P2[i] + (idx == 1 ? hw : -hw) * w.v[i];
    }
    if (idx == 1) {
        unit_ab(A0, B0, u);
        for (int i = 0; i < 3; i++) { A[i] = A0[i] + (r + w.l1) * u[i]; B[i] = B0[i] - (r + w.l2) * u[i]; }
    } else {
        unit_ab(B0, A0, u);
        for (int i = 0; i < 3; i++) { A[i] = B0[i] + (r + w.l2) * u[i]; B[i] = A0[i] - (r + w.l1) * u[i]; }
    }
    A[2] += w.depth; B[2] += w.depth;
    double ax[3] = { 0, 0, w.inout == 1 ? -1.0 : 1.0 };
    cross(u, ax, n);                                    /* [0x13..0x15] probing vector */
    for (int i = 0; i < 3; i++) dv[i] = -n[i];
    long long use_rh = w.use_rh;
    double rh = use_rh == 1 ? 0.0 : w.rh;
    int np = w.npts;
    if (np < 2) return 0;                               /* n == 1: division by zero in FUN_180135460 (range 2..1000 checked) */
    double p0[3], pi[3];
    for (int k = 0; k < 3; k++) p0[k] = ((B[k] - A[k]) / (double)(np - 1)) * 0.0 + A[k];   /* FUN_180135460 */
    if (idx == 1) m_premove(&m, o, p0, dv, r);
    else if (use_rh == 2) {
        double s = r + m.a;
        emit(o, PMV_PROTECTED, m.sid, s * dv[0] + p0[0], s * dv[1] + p0[1], (rh - w.depth) + (s * dv[2] + p0[2]));
    }
    m.t2b4 = 0;
    int t = w.ttype;
    m.t2b0 = 2;
    for (int i = 0; i < np; i++) {
        for (int k = 0; k < 3; k++) pi[k] = ((B[k] - A[k]) / (double)(np - 1)) * (double)i + A[k];
        m_protected(&m, o, pi, dv, r);
        if (i == 0) m.t2b0 = t;
        if (i == np - 1) m.t2b0 = 2;
        if (use_rh == 2 && i == np - 1) m_measure_retract(&m, o, pi, dv, r, rh - w.depth);
        else m_measure(&m, o, pi, dv, r);
    }
    m.t2b0 = t;
    if (m.retract) m_retract(&m, o, NULL);
    return 0;
}

/* End: GenerateToolPath slot 9 = prg FUN_18011b040 (no path unless the Web / Pocket measures its ends) */
static int gen_end(const PmvStmt *st, const PmvStmt *wps, int idx, const PmvStmt *cycle, const PmvConfig *cfg, int usage, PmvRecs *o)
{
    WP w; wp_derive(wps, &w);
    if (w.ends != 2) return 0;
    Meas m;
    if (!meas_load(&m, st, cycle, cfg, usage)) return 0;
    m.premove = 0;                                      /* End props 0x82 = 1 */
    m.retract = idx == 2 && w.retract;                  /* End 3 0x83 = 1; End 4 = the Web / Pocket's; FUN_18011b040 retracts only when the End is its parent's last child (CList tail, FUN_1800d0530 / FUN_1800d0550) */
    double r = m.rr, u[3], Pd[3];
    const double *P = idx == 1 ? w.P1 : w.P2;           /* End prop 1 = P1 / P2 (the [0x61] == 0 branch) */
    if ((w.inout == 1 && idx == 2) || (w.inout == 2 && idx == 1)) for (int i = 0; i < 3; i++) u[i] = w.P1[i] - w.P2[i];
    else for (int i = 0; i < 3; i++) u[i] = w.P2[i] - w.P1[i];
    vnorm(u);                                           /* retract direction; [0x13] = -u */
    m.t2b0 = 2; m.t2b4 = 0;
    Pd[0] = P[0]; Pd[1] = P[1]; Pd[2] = P[2] + w.depth;
    long long use_rh = w.use_rh;
    double rh = use_rh != 1 ? w.rh : 0.0;
    if (use_rh == 2) {
        double hrel = rh - w.depth, s = r + m.a, z = s * u[2];
        if (hrel < z) hrel = z;                         /* FUN_180134da0 */
        emit(o, PMV_PROTECTED, m.sid, s * u[0] + Pd[0], s * u[1] + Pd[1], hrel + Pd[2]);
        emit(o, m.t2b0 == 1 ? PMV_PROTECTED7 : PMV_PROTECTED, m.sid, s * u[0] + Pd[0], s * u[1] + Pd[1], (s * u[2] + Pd[2]) - r);
        m_measure_retract(&m, o, Pd, u, r, rh - w.depth);
    } else {
        m_protected(&m, o, Pd, u, r);
        m_measure(&m, o, Pd, u, r);
    }
    if (m.retract) m_retract(&m, o, NULL);
    return 0;
}

int pmv_plane_geo(const PmvStmt *st, int inch, double n[3], double c[3], char *err, size_t errn)
{
    PmvConfig cfg = { NULL, 0, inch, 0, NULL }; PmvRecs o = { 0 }; PlaneGeo g = { 0 };
    int rc = gen_plane(st, NULL, &cfg, 0, &o, &g, err, errn);
    free(o.r);
    if (rc < 0) return -1;
    if (g.ok) { memcpy(n, g.n, sizeof g.n); memcpy(c, g.c, sizeof g.c); }
    return g.ok;
}

/* ------------------------------------------------------------------------------------------------ Line (0x10020000) */
/* CprgMeasuredLine GenerateToolPath slot 9 = prg FUN_180123110, properties FUN_180120bc0, measurement type 1 (two points) FUN_1801210f0,
   2 (point and direction) FUN_180122900, 3 refused; the moves FUN_18011c6f0 */
static int gen_line(const PmvStmt *st, const PmvStmt *cycle, const PmvConfig *cfg, int usage, PmvRecs *o)
{
    Meas m;
    if (!meas_load(&m, st, cycle, cfg, usage)) return 0;
    int p = 4 + (cfg->inch != 0), bad = 0, type = (int)pint(st, 0xc, 1);
    if (type == 3) { iss(cfg, st, 0xc, 0, 0x3ac, ""); return 0; }
    double P1[3], P2[3], D[3] = { 0, 0, 0 };
    ppos(st, 0x24, P1); ppos(st, 0x25, P2);
    double l1 = pnum(st, 3, 0), l2 = pnum(st, type == 2 ? 5 : 4, 0), ang = pnum(st, 9, 0);
    int dir = (int)pint(st, 0xb, 0), n = (int)pint(st, 7, 0);
    double d = pnum(st, dir == 5 ? 6 : 0x11, 0), s = pint(st, 0x22, 1) == 2 ? pnum(st, 0x23, 0) : 0.0;
    m.t2b0 = (int)pint(st, 8, 0);
    switch (dir) { case 1: D[0] = 1; break; case 2: D[0] = -1; break; case 3: D[1] = 1; break; case 4: D[1] = -1; break; case 5: D[2] = -1; break; }
    /* FUN_180120bc0 */
    if (r_lt(l1, -m.r, p)) { bad = 1; iss(cfg, st, 3, 0, 0x2a8, "l", -m.r); }
    if (type == 2) bad |= neg_err(cfg, st, 5, l2);
    else {
        if (r_lt(l2, -m.r, p)) { bad = 1; iss(cfg, st, 4, 0, 0x2a8, "l", -m.r); }
        if (pt_equal(P1, P2)) { bad = 1; iss(cfg, st, 0x24, 0, 0x243, ""); iss(cfg, st, 0x25, 0, 0x243, ""); }
    }
    bad |= range_err(cfg, st, 7, n, 2, 1000);
    if (type == 2) bad |= angle_err(cfg, st, 9, ang, -360.0, 360.0);
    if (bad) return 0;
    double u[3], w[3], c[3], v[3], nn[3], A[3], B[3], mid[3];
    if (type == 2) {
        if (r_ge(l1, l2, p)) { static const uint32_t e[3] = { 4, 3, 5 }; for (int k = 0; k < 3; k++) iss(cfg, st, e[k], 0, 0x252, "nn", 0x157, 0x1e8); return 0; }
        double t = ang * 0.017453292519943295; u[0] = cos(t); u[1] = sin(t); u[2] = 0;      /* (1, 0, 0) rotated about Z (FUN_180201110) */
        memcpy(w, u, sizeof w);
    } else {
        double e[3] = { P2[0] - P1[0], P2[1] - P1[1], P2[2] - P1[2] };
        if (r_lt(vlen(e) - (m.r * 2.0 + l1 + l2), 0.0, p)) {
            static const uint32_t q[5] = { 0x24, 0x25, 3, 5, 4 }; for (int k = 0; k < 5; k++) iss(cfg, st, q[k], 0, 0x2a2, "");
            return 0;
        }
        unit_ab(P1, P2, u);
        if (r_eq(u[0], 0, 0, cfg->inch) && r_eq(u[1], 0, 0, cfg->inch)) { iss(cfg, st, 0xc, 0, 0x26f, ""); return 0; }
        memcpy(w, u, sizeof w);
        if (dir != 5) { w[2] = 0; vnorm(w); }
    }
    if (r_eq(fabs(D[0] * w[0] + D[1] * w[1] + D[2] * w[2]), 1.0, 0, cfg->inch)) { iss(cfg, st, 0xb, 0, 0x240, ""); return 0; }
    cross(w, D, c); cross(w, c, v); vnorm(v);
    for (int i = 0; i < 3; i++) v[i] = -v[i];           /* [0x13..0x15] the probing vector */
    memcpy(nn, c, sizeof nn);
    if (c[2] > 0) for (int i = 0; i < 3; i++) nn[i] = -nn[i];
    vnorm(nn);                                          /* [0x71..0x73] the depth direction */
    for (int i = 0; i < 3; i++) { P1[i] -= s * v[i]; if (type != 2) P2[i] -= s * v[i]; }
    for (int i = 0; i < 3; i++) {
        A[i] = (m.rr + l1) * u[i] + P1[i] - d * nn[i];
        B[i] = type == 2 ? (l2 - m.rr) * u[i] + P1[i] - d * nn[i] : P2[i] - (m.rr + l2) * u[i] - d * nn[i];
        if (type == 2) P2[i] = l2 * u[i] + P1[i];
        mid[i] = (P1[i] + P2[i]) * 0.5;
    }
    static const double X[3] = { 1, 0, 0 }; double h[3] = { u[0], u[1], 0 };
    if (type != 2 && vlen(h) > 0) { vnorm(h); val1(cfg, st, 9, ccw_deg(X, h)); }      /* the line's angle in the plane */
    val3(cfg, st, 1, P1); val3(cfg, st, 2, P2); val3(cfg, st, 0x14, mid); val3(cfg, st, PMV_LINE_VECTOR, v); val3(cfg, st, PMV_LINE_NORMAL, nn);
    if (type != 2 && pint(st, 0xa, 1) == 2) for (int i = 0; i < 3; i++) { double t = A[i]; A[i] = B[i]; B[i] = t; }
    /* FUN_18011c6f0 */
    if (pt_equal(A, B)) { for (uint32_t k = 3; k <= 5; k++) iss(cfg, st, k, 0, 0x248, ""); return 0; }
    double dv[3] = { -v[0], -v[1], -v[2] }, P[3]; int t = m.t2b0;
    m_premove(&m, o, A, dv, m.rr);
    m.t2b0 = 2;
    for (int i = 0; i < n; i++) {
        lerp_n(A, B, i, n, P);
        m_protected(&m, o, P, dv, m.rr);
        if (i == 0) m.t2b0 = t;
        if (i == n - 1) m.t2b0 = 2;
        m_measure(&m, o, P, dv, m.rr);
    }
    m.t2b0 = t;
    m_retract(&m, o, NULL);
    if (r_lt(v[2], 0, p) && !r_eq(v[2], -1.0, 0, cfg->inch)) iss(cfg, st, 0, 0, 0x59c, "");
    return 0;
}

/* ------------------------------------------------------------------------------------------------ 2D Corner (0x10050000) */
static void rot_z(const double v[3], double deg, double o[3])           /* FUN_180201110: CMaVector::Rotate(deg, 2) */
{
    double t = deg * 0.017453292519943295, c = cos(t), s = sin(t), x = v[0] * c - v[1] * s, y = v[0] * s + v[1] * c;
    o[0] = x; o[1] = y; o[2] = v[2];
}
static double ccw_deg(const double a[3], const double b[3])             /* FUN_180200ed0 about +Z: the angle a -> b, 0 .. 360 */
{
    double t = atan2(a[0] * b[1] - a[1] * b[0], a[0] * b[0] + a[1] * b[1]) * 57.29577951308232;
    return t < 0 ? t + 360.0 : t;
}
/* FUN_1801074d0: in an internal corner under 90 degrees the standoff position POS must be on the side of the first edge's end E and at least a tip radius
   from the other edge (P -> F). 0 = not (error 0x37e on PROP) */
static int corner_reach(const PmvStmt *st, const PmvConfig *cfg, const Meas *m, int internal, double angle, const double P[3], const double E[3],
                        const double pos[3], const double F[3], uint32_t prop)
{
    int p = 4 + (cfg->inch != 0);
    if (!internal || !r_lt(angle, 90.0, 4)) return 1;
    double d0 = F[0] - P[0], d1 = F[1] - P[1], sd = (pos[1] - P[1]) * d0 - d1 * (pos[0] - P[0]);
    double es = d1 * (E[0] - P[0]) - (E[1] - P[1]) * d0, l = sqrt(d0 * d0 + d1 * d1 + (F[2] - P[2]) * (F[2] - P[2]));
    int ok = r_ge(es, 0, p) ? r_le(sd, 0, p) : r_ge(sd, 0, p);
    if (ok && l != 0 && fabs(sd) / l < m->r) ok = 0;    /* FUN_180202ee0: the distance at P's height (the edges are level) */
    if (!ok) iss(cfg, st, prop, 0, 0x37e, "");
    return ok;
}
/* FUN_180107a20 (TWO = 1) / FUN_180107ca0: the first and last measured point on an edge of length L */
static int edge_err(const PmvStmt *st, const PmvConfig *cfg, const Meas *m, uint32_t pa, uint32_t pb, double L, int two)
{
    int p = 4 + (cfg->inch != 0); double a = pnum(st, pa, 0), b = two ? pnum(st, pb, 0) : 0;
    if (r_lt(m->r + a, 0, p)) { iss(cfg, st, pa, 0, 0x7e7, ""); return 1; }
    if (two && r_lt(m->r + b, 0, p)) { iss(cfg, st, pb, 0, 0x7e7, ""); return 1; }
    if (r_ge(m->r + a, two ? L : L - m->r, p)) { iss(cfg, st, pa, 0, 0x2ae, ""); return 1; }
    if (two && r_ge(m->r + b, (L - a) - m->r, p)) { iss(cfg, st, pb, 0, 0x2af, ""); return 1; }
    return 0;
}
/* CprgMeasured2DCorner GenerateToolPath slot 9 = prg FUN_180109680, properties FUN_1801093f0 (measurement type prop 0xe: 1 three points
   FUN_180107e20, 2 corner + angles FUN_180108890, 3 two points + angle FUN_180108d00), the edges FUN_1801063f0 */
static int gen_corner2(const PmvStmt *st, const PmvStmt *cycle, const PmvConfig *cfg, int usage, PmvRecs *o, char *err, size_t errn)
{
    Meas m;
    if (!meas_load(&m, st, cycle, cfg, usage)) return 0;
    int p = 4 + (cfg->inch != 0), n = (int)pint(st, 0xd, 0), internal = pint(st, 0xb, 1) == 2, cdir = (int)pint(st, 0x19, 0), mt = (int)pint(st, 0xe, 0);
    long long use_rh = pint(st, 0x1e, 1);
    double rh = pnum(st, 0x17, 0), depth = pnum(st, 6, 0), s = pint(st, 0x1f, 1) == 2 ? pnum(st, 0x20, 0) : 0.0;
    m.t2b0 = (int)pint(st, 0xc, 0); m.t2b4 = 0;
    if (m.t2b0 == 1) use_rh = 1;
    if (range_err(cfg, st, 0xd, n, 2, 1000)) return 0;
    int bad = 0;
    if (internal) use_rh = 1; else bad = neg_err(cfg, st, 0x17, rh) && pmv_prop(st, 0x17) && !pmv_prop(st, 0x17)->hidden;
    double P[3], P2[3], P3[3], ang, an5; static const double X[3] = { 1, 0, 0 };
    double l[4] = { pnum(st, 7, 0), pnum(st, 8, 0), pnum(st, 9, 0), pnum(st, 0xa, 0) };     /* [0x80] .. [0x83] */
    ppos(st, 0x21, P); ppos(st, 0x22, P2); ppos(st, 0x23, P3);
    if (mt == 1) {
        const double *q[3] = { P, P2, P3 };
        for (int i = 0; i < 3; i++) for (int j = i + 1; j < 3; j++) if (pt_equal(q[i], q[j])) {
            iss(cfg, st, 0x21 + (uint32_t)i, 0, 0x2a2, ""); iss(cfg, st, 0x21 + (uint32_t)j, 0, 0x2a2, ""); return 0; }
        if (collinear(P2, P3, P)) { iss(cfg, st, 0x21, 0, 0x254, "ppp", 0x21, 0x22, 0x23); return 0; }
        for (int i = 0; i < 3; i++) for (int j = i + 1; j < 3; j++) if (!r_eq(q[i][2], q[j][2], 0, cfg->inch)) {
            iss(cfg, st, 0x21 + (uint32_t)i, 0, 0x25f, "pp", 0x21 + i, 0x21 + j); iss(cfg, st, 0x21 + (uint32_t)j, 0, 0x25f, "pp", 0x21 + i, 0x21 + j); return 0; }
        double e[3], f[3]; for (int i = 0; i < 3; i++) { e[i] = P2[i] - P[i]; f[i] = P3[i] - P[i]; }
        if (edge_err(st, cfg, &m, 7, 9, vlen(e), 1) || edge_err(st, cfg, &m, 8, 0xa, vlen(f), 1)) return 0;
        an5 = ccw_deg(X, r_gt(ccw_deg(e, f), 180.0, 4) ? f : e); val1(cfg, st, 5, an5); val1(cfg, st, 4, angle_deg(e, f));
    } else if (mt == 2) {
        ang = pnum(st, 4, 0); an5 = pnum(st, 5, 0);
        if (r_eq(ang, 0, 1, cfg->inch)) { iss(cfg, st, 4, 0, 0x2c3, "p", 4); return 0; }
        bad |= angle_err(cfg, st, 4, ang, 0.1, 180.0);
        if (r_le(an5, -180.0, 4)) { iss(cfg, st, 5, 0, 0x292, "pa", 5, -180.0); bad = 1; }
        else if (r_ge(an5, 360.0, 4)) { iss(cfg, st, 5, 0, 0x2b6, "pa", 5, 360.0); bad = 1; }
        double L1 = pnum(st, 0x1c, 0), L2 = pnum(st, 0x1d, 0), a[3], b[3];
        if (edge_err(st, cfg, &m, 7, 0, L1, 0) || edge_err(st, cfg, &m, 8, 0, L2, 0)) return 0;
        rot_z(X, an5, a); rot_z(a, ang, b);
        for (int i = 0; i < 3; i++) { P2[i] = L1 * a[i] + P[i]; P3[i] = L2 * b[i] + P[i]; }
        l[2] = l[3] = 0;                                /* [0x82] / [0x83] are not read here */
    } else if (mt == 3) {
        if (pt_equal(P, P2)) { iss(cfg, st, 0x21, 0, 0x2a2, ""); iss(cfg, st, 0x22, 0, 0x2a2, ""); return 0; }
        if (fabs(P[2] - P2[2]) >= 1e-4) { iss(cfg, st, 0x21, 0, 0x25f, "pp", 0x21, 0x22); iss(cfg, st, 0x22, 0, 0x25f, "pp", 0x21, 0x22); return 0; }
        ang = pnum(st, 4, 0); bad |= angle_err(cfg, st, 4, ang, 0.0, 180.0);
        double a[3], b[3], e[3]; unit_ab(P, P2, a); rot_z(a, ang, b); vnorm(b);
        for (int i = 0; i < 3; i++) { P3[i] = pnum(st, 0x1d, 0) * b[i] + P[i]; e[i] = P2[i] - P[i]; }
        if (edge_err(st, cfg, &m, 7, 9, vlen(e), 1) || edge_err(st, cfg, &m, 8, 0, pnum(st, 0x1d, 0), 0)) return 0;
        l[3] = 0; an5 = ccw_deg(X, e); val1(cfg, st, 5, an5);
    } else { fail(err, errn, "2D Corner %u: measurement type %d", st->id, mt); return -1; }
    if (bad) return 0;
    /* FUN_1801063f0 */
    double e1[3], e2[3], U[3] = { 0, 0, -1 }, PA[3], PB[3], D1[3], D2[3], A1[3], B1[3], A2[3], B2[3], W[3];
    unit_ab(P, P2, e1); unit_ab(P, P3, e2);
    ang = angle_deg(e1, e2);
    int keep = r_gt(ccw_deg(e1, e2), 180.0, 4) ? cdir != 1 : cdir == 1;                /* bVar1: the first edge is P2's */
    if (cdir != 1) U[2] = 1;
    if (keep) { memcpy(PA, P2, sizeof PA); memcpy(PB, P3, sizeof PB); }
    else { double t = l[0]; memcpy(PA, P3, sizeof PA); memcpy(PB, P2, sizeof PB); l[0] = l[1]; l[1] = t; t = l[2]; l[2] = l[3]; l[3] = t; }
    if (internal) U[2] = -U[2];
    unit_ab(PA, P, e1); cross(e1, U, D1);
    unit_ab(P, PB, e2); cross(e2, U, D2);
    for (int i = 0; i < 3; i++) {
        double z = i == 2 ? depth : 0.0;
        A1[i] = (m.rr + l[2]) * e1[i] + PA[i] + z + s * D1[i]; B1[i] = P[i] - (m.rr + l[0]) * e1[i] + z + s * D1[i];
        A2[i] = (m.rr + l[1]) * e2[i] + P[i] + z + s * D2[i];  B2[i] = PB[i] - (m.rr + l[3]) * e2[i] + z + s * D2[i];
    }
    if (r_eq(ang, 0, 1, cfg->inch)) { iss(cfg, st, 4, 0, 0x292, "pa", 4, 0.0); return 0; }
    double half = 90.0 - ang * 0.5; if (cdir == 1) half = -half;
    rot_z(D1, half, W); vnorm(W);
    double k = 1.0 / cos(half * 0.017453292519943295);
    for (int i = 0; i < 3; i++) P[i] = k * s * W[i] + P[i];
    val3(cfg, st, 0x18, P);
    if (mt == 2) { val3(cfg, st, 0x22, P2); val3(cfg, st, 0x23, P3); }  /* FUN_180108890 */
    if (mt != 1) val1(cfg, st, 4, ang);
    if (pt_equal(A1, B1)) { static const uint32_t q[5] = { 0x21, 0x22, 0xa, 8, 0x1d }; for (int i = 0; i < 5; i++) iss(cfg, st, q[i], 0, 0x248, ""); return 0; }
    if (pt_equal(A2, B2)) { static const uint32_t q[5] = { 0x21, 0x22, 9, 7, 0x1c }; for (int i = 0; i < 5; i++) iss(cfg, st, q[i], 0, 0x248, ""); return 0; }
    if (pt_equal(e1, e2)) {
        if (mt == 1) for (uint32_t i = 0x21; i <= 0x23; i++) iss(cfg, st, i, 0, 0x248, "");
        else if (mt == 2) iss(cfg, st, 4, 0, 0x248, "");
        return 0;
    }
    (void)p;
    /* FUN_180109680 */
    int t = m.t2b0; double hrel = rh - depth, sd = m.rr + m.a, Q[3], pos[3];
    m_premove(&m, o, A1, D1, m.rr);
    for (int i = 0; i < n; i++) {
        lerp_n(A1, B1, i, n, Q);
        if (i == 0) m.t2b0 = 2;
        m_protected(&m, o, Q, D1, m.rr);
        if (i == 0) m.t2b0 = t;
        for (int j = 0; j < 3; j++) pos[j] = sd * D1[j] + Q[j];
        if (i == n - 1 && !corner_reach(st, cfg, &m, internal, ang, P, PA, pos, PB, 8)) return 0;   /* the moves so far stay (oracle sel2/stock) */
        if (i == n - 1 && use_rh == 2) m_measure_retract(&m, o, Q, D1, m.rr, hrel);
        else m_measure(&m, o, Q, D1, m.rr);
    }
    m.t2b0 = t;
    if (!internal && use_rh == 1) {                     /* around the outside of the corner */
        double z = (P[2] + depth) - m.rr, r = 90.0 - ang + ang * 0.5;
        if (r_lt(ang, 60.0, 4)) emit(o, PMV_PROTECTED, m.sid, sd * D1[0] + P[0], sd * D1[1] + P[1], z);
        rot_z(D1, cdir == 1 ? -r : r, W);
        emit(o, PMV_PROTECTED, m.sid, W[0] * sd + P[0], W[1] * sd + P[1], z);
        if (r_lt(ang, 60.0, 4)) emit(o, PMV_PROTECTED, m.sid, sd * D2[0] + P[0], sd * D2[1] + P[1], z);
    }
    for (int i = 0; i < n; i++) {
        lerp_n(A2, B2, i, n, Q);
        if (i == 0 && use_rh == 2) m_rh_position(&m, o, Q, D2, m.rr, hrel);
        else m_protected(&m, o, Q, D2, m.rr);
        if (i == n - 1) m.t2b0 = 2;
        for (int j = 0; j < 3; j++) pos[j] = sd * D2[j] + Q[j];
        if (i == 0 && !corner_reach(st, cfg, &m, internal, ang, P, PB, pos, PA, 7)) return 0;
        m_measure(&m, o, Q, D2, m.rr);
    }
    m_retract(&m, o, NULL);
    return 0;
}

/* ------------------------------------------------------------------------------------------------ 3D Corner (0x10060000) */
/* CprgMeasured3DCorner GenerateToolPath slot 9 = prg FUN_18010ec40, properties FUN_18010dcc0; measurement type (prop 9) 1 three points
   FUN_18010e320, 2 corner + distances FUN_18010b5b0 */
static int gen_corner3(const PmvStmt *st, const PmvStmt *cycle, const PmvConfig *cfg, int usage, PmvRecs *o, char *err, size_t errn)
{
    Meas m;
    if (!meas_load(&m, st, cycle, cfg, usage)) return 0;
    int p = 4 + (cfg->inch != 0), mt = (int)pint(st, 9, 0), ext = pint(st, 5, 1) == 1, bad = 0, t;
    double P1[3], P2[3], P3[3], rh = pnum(st, 4, 0), c = pnum(st, 7, 0), d = pnum(st, 8, 0);
    ppos(st, 0x12, P1); ppos(st, 2, P2); ppos(st, 3, P3);
    m.t2b0 = (int)pint(st, 6, 0); m.t2b4 = 0; t = m.t2b0;
    if (ext) bad |= neg_err(cfg, st, 4, rh);
    if (mt == 2) {
        bad |= neg_err(cfg, st, 7, c);
        if (!ext && r_lt(c, m.r, p)) { bad = 1; iss(cfg, st, 7, 0, 0x804, "pl", 7, m.r); }
        bad |= neg_err(cfg, st, 8, d);
        if (r_gt(m.r, d, p)) { bad = 1; iss(cfg, st, 8, 0, 0x804, "pl", 8, m.r); }
    }
    if (bad) return 0;
    static const double up[3] = { 0, 0, 1 };
    if (mt == 1) {                                      /* FUN_18010e320; the directions FUN_18010e020 */
        if (pt_equal(P1, P2)) { iss_close(cfg, st, 0x12, 2, 0); return 0; }
        if (pt_equal(P1, P3)) { iss_close(cfg, st, 0x12, 3, 0); return 0; }
        if (pt_equal(P2, P3)) { iss_close(cfg, st, 2, 3, 0); return 0; }
        double ux = 0, uy = 0, h1 = (P3[2] - P1[2]) + rh, h2 = (P3[2] - P2[2]) + rh, h3 = rh - (m.rr + m.a);
        int lx = r_lt(P1[0], P2[0], p), gx = r_gt(P1[0], P2[0], p), ly = r_lt(P1[1], P2[1], p), gy = r_gt(P1[1], P2[1], p);
        if ((lx || gx) && (ly || gy)) { ux = lx ? -1 : 1; uy = ly ? 1 : -1; }
        if (!ext) { ux = -ux; uy = -uy; }
        double d1[3] = { ux, 0, 0 }, d2[3] = { 0, uy, 0 }, K[3] = { P3[0], P2[1], P1[2] };   /* prop 0xb = ([0x67], [0x65], [0x63]) */
        val3(cfg, st, 0xb, K);
        m_premove(&m, o, P1, d1, m.rr);
        m.t2b0 = 2;
        if (ext) {
            m_rh_position(&m, o, P1, d1, m.rr, h1);
            m.t2b0 = t;
            m_measure_retract(&m, o, P1, d1, m.rr, h1);
            m_rh_position(&m, o, P3, up, m.rr, h3);
            m_measure_retract(&m, o, P3, up, m.rr, h3);
            m_rh_position(&m, o, P2, d2, m.rr, h2);
            m_measure_retract(&m, o, P2, d2, m.rr, h2);
        } else {
            m_protected(&m, o, P1, d1, m.rr);
            m.t2b0 = t;
            m_measure(&m, o, P1, d1, m.rr);
            m_protected(&m, o, P2, d2, m.rr);
            m_measure(&m, o, P2, d2, m.rr);
            m_protected(&m, o, P3, up, m.rr);
            m.t2b0 = 2;
            m_measure(&m, o, P3, up, m.rr);
            m.t2b0 = t;
        }
        m_retract(&m, o, NULL);
        return 0;
    }
    if (mt != 2) { fail(err, errn, "3D Corner %u: measurement type %d (assert prgMeasured3DCorner.cpp 0xf2)", st->id, mt); return -1; }
    int q = (int)pint(st, 0xc, 0), son = pint(st, 0xe, 1) == 2;
    double sx = q == 1 || q == 4 ? 1 : q == 2 || q == 3 ? -1 : 0, sy = q == 1 || q == 2 ? 1 : q == 3 || q == 4 ? -1 : 0;
    double s1 = son ? pnum(st, 0xf, 0) : 0, s2 = son ? pnum(st, 0x10, 0) : 0, s3 = son ? pnum(st, 0x11, 0) : 0, zs = ext ? -1.0 : 1.0;
    if (!ext) { s1 = -s1; s2 = -s2; }
    double K[3] = { P1[0] - sx * s1, P1[1] - sy * s2, P1[2] + s3 };
    val3(cfg, st, 1, K); val3(cfg, st, 0xb, K);
    double a[3] = { P1[0] - sx * s1, c * sy + P1[1], P1[2] + d * zs }, b[3] = { c * sx + P1[0], c * sy + P1[1], P1[2] + s3 };
    double e[3] = { c * sx + P1[0], P1[1] - sy * s2, P1[2] + d * zs };
    if (pt_equal(a, b) || pt_equal(a, e) || pt_equal(b, e)) { iss(cfg, st, 0x12, 0, 0x248, ""); iss(cfg, st, 7, 0, 0x248, ""); iss(cfg, st, 8, 0, 0x248, ""); return 0; }
    double dx[3] = { ext ? -sx : sx, 0, 0 }, dy[3] = { 0, ext ? -sy : sy, 0 };
    m_premove(&m, o, a, dx, m.rr);
    m.t2b0 = 2;
    m_protected(&m, o, a, dx, m.rr);
    m.t2b0 = t;
    if (ext) {
        double r = rh <= m.a ? m.a : rh, h = (b[2] - a[2]) + r;
        m_measure_retract(&m, o, a, dx, m.rr, h);
        m_rh_position(&m, o, b, up, 0.0, r);
        m_measure_retract(&m, o, b, up, 0.0, r);
        m_rh_position(&m, o, e, dy, m.rr, h);
        m_measure(&m, o, e, dy, m.rr);
    } else {
        m_measure(&m, o, a, dx, m.rr);
        m_protected(&m, o, b, up, m.rr);
        m_measure(&m, o, b, up, m.rr);
        m_protected(&m, o, e, dy, m.rr);
        m.t2b0 = 2;
        m_measure(&m, o, e, dy, m.rr);
        m.t2b0 = t;
    }
    m_retract(&m, o, NULL);
    return 0;
}

/* ------------------------------------------------------------------------------------------------ PCD (0x10080000) */
/* FUN_180135540: point I of N steps from START to END (degrees) on the circle C / R, DEPTH below; D towards the centre */
static void pcd_point(int i, int n, double start, double end, double R, const double C[3], double depth, double P[3], double d[3])
{
    double a = ((((end - start) / (double)n) * (double)i + start) / 180.0) * 3.141592653589793, sn = sin(a), cs = cos(a);
    d[0] = -cs; d[1] = -sn; d[2] = 0;
    P[0] = cs * R + C[0]; P[1] = sn * R + C[1]; P[2] = C[2] - depth;
}
/* CprgMeasuredPCD GenerateToolPath slot 9 = prg FUN_180126710, properties FUN_180126010, one point FUN_1801246a0 */
static int gen_pcd(const PmvStmt *st, const PmvStmt *cycle, const PmvConfig *cfg, int usage, PmvRecs *o, char *err, size_t errn)
{
    Meas m;
    if (!meas_load(&m, st, cycle, cfg, usage)) return 0;
    int p = 4 + (cfg->inch != 0), bad = 0, son = pint(st, 0x12, 1) == 2, holes = (int)pint(st, 3, 0), tt = (int)pint(st, 0xa, 0), n = (int)pint(st, 9, 0);
    double C[3], R = pnum(st, 2, 0), D = pnum(st, 0x14, 0), s = son ? pnum(st, 0x13, 0) : 0.0, a0 = pnum(st, 5, 0), a1 = pnum(st, 6, 0);
    double rh = pnum(st, 7, 0), depth = pnum(st, 8, 0);
    ppos(st, 1, C);
    bad |= neg_err(cfg, st, 2, R); bad |= neg_err(cfg, st, 0x14, D);
    if (r_le(R, D * 0.5, p)) { bad = 1; iss(cfg, st, 0x14, 0, 0x252, "pq", 2, 0x14); iss(cfg, st, 2, 0, 0x252, "pq", 2, 0x14); }
    double lim = m.r * 2.0 + m.a + s * 2.0;
    if (r_le(D, lim, p)) {
        bad = 1;
        if (son) { iss(cfg, st, 0x14, 0, 0x83c, "pl", 0x14, lim); iss(cfg, st, 0x13, 0, 0x83c, "pl", 0x14, lim); }
        else iss(cfg, st, 0x14, 0, 0x2a3, "pl", 0x14, lim);
    }
    D = D - s * 2.0;
    bad |= angle_err(cfg, st, 5, a0, -360.0, 360.0); bad |= angle_err(cfg, st, 6, a1, -360.0, 360.0);
    if (r_le(a1, a0, 4)) { bad = 1; iss(cfg, st, 6, 0, 0x292, "pa", 6, a0); }
    bad |= angle_err(cfg, st, 5, a0, 0.0, a1);
    bad |= neg_err(cfg, st, 7, rh);
    m.t2b0 = tt == 1 ? 1 : tt == 2 || tt == 4 || tt == 5 ? 2 : 0; m.t2b4 = tt == 4 || tt == 5 ? 2 : tt;     /* 3: +0x2b0 keeps the ctor's value, 0 */
    if (tt == 4 || tt == 5) { n = tt - 1; holes = 3; }
    else bad |= range_err(cfg, st, 9, n, 3, 1000);
    bad |= range_err(cfg, st, 3, holes, 3, 100);
    if (bad) return 0;
    val1(cfg, st, 4, D);
    double H[3], P[3], d[3]; int t = m.t2b0;
    pcd_point(0, holes, a0, a1, R, C, 0.0, H, d);
    pcd_point(0, n, 0.0, 360.0, D * 0.5, H, 0.0, P, d);
    m_premove(&m, o, P, d, m.rr);
    for (int h = 0; h < holes; h++) {
        pcd_point(h, holes - 1, a0, a1, R, C, 0.0, H, d);
        Arc A = { { H[0], H[1], H[2] }, 1, depth, 2, 0.0, 0.0, n, D, 1, 2, { 0 }, { 0 } };                      /* the hole as a Circle, for FUN_1801376c0 */
        static const int ord5[4] = { 0, 2, 1, 3 };
        for (int k = 0; k < n; k++) {                   /* FUN_1801246a0 */
            int i = tt == 5 ? ord5[k] : k;
            pcd_point(i, n, 0.0, 360.0, D * 0.5, H, -depth, P, d);
            if (i == 0) {
                m.t2b0 = 2;
                if (h == 0) m_protected(&m, o, P, d, m.rr);
                else m_rh_position(&m, o, P, d, m.rr, rh - depth);
                m.t2b0 = t;
            } else if (tt == 3) { if (arc_move(&m, &A, o, i, cfg->inch, cfg->probe_type, rh - depth, err, errn) < 0) return -1; }
            else m_protected(&m, o, P, d, m.rr);
            if (i == n - 1) { m.t2b0 = 2; m_measure_retract(&m, o, P, d, m.rr, rh - depth); }
            else m_measure(&m, o, P, d, m.rr);
            m.t2b0 = t;
        }
    }
    m_retract(&m, o, NULL);
    return 0;
}

/* ------------------------------------------------------------------------------------------------ Calibration (0x14000000) */
/* CprgSpindleProbeQualStatement and its children, for a touch trigger probe in macro mode (prop 0x12 System Type 1). The scanning probe's
   and the CNC plug-in's branches (FUN_180164cd0, 180163fb0, 180168720, 18015e400, 180169080, 18016cbc0) are NOT DECODED: refused. */
typedef struct Calib { Meas m; int art, cal, loc, inside, rh; double P[3], P2[3], R, depth, h; } Calib;
static int has(int v, const char *set) { return v > 0 && v < 10 && strchr(set, '0' + v) != NULL; }

/* FUN_180170290: the Calibration's values for a child (FIND = the Artefact Find's own standoff 0x1e). CHECK: with the errors. 1 ok, 0 in error,
   -1 refused */
static int calib_load(Calib *q, const PmvStmt *c, uint32_t sid, int find, const PmvConfig *cfg, int usage, int check, char *err, size_t errn)
{
    memset(q, 0, sizeof *q); Meas *m = &q->m; int p = 4 + (cfg->inch != 0), bad = 0;
    m->sid = sid; m->premove = m->retract = 1; m->t2b0 = 2;
    q->art = (int)pint(c, 5, 2); q->cal = (int)pint(c, 9, 5); q->loc = (int)pint(c, 0x14, 3);
    if (cfg->probe_type == 1 || cfg->probe_type < 0) { fail(err, errn, "Calibration %u: a scanning probe / several probes in the database NOT DECODED", c->id); return -1; }
    if (pint(c, 0x12, 1) != 1) { fail(err, errn, "Calibration %u: System Type CNC plug-in NOT DECODED", c->id); return -1; }
    if (cfg->ntips > 1) { fail(err, errn, "Calibration %u: the Probe Tip among %d database tips (FUN_18004deb0) NOT DECODED", c->id, cfg->ntips); return -1; }
    if (cfg->ntips < 1) { if (check) iss(cfg, c, 0x1d, 0, 0x564, ""); return 0; }
    m->r = m->rr = cfg->tips[0].radius;
    int ring = q->art == 1 || q->art == 2;
    q->inside = ring && pint(c, 7, 1) == 1;
    m->d = pnum(c, 4, 0);
    int own = find && q->loc == 1;
    m->a = m->c = pnum(c, own ? 0x1e : 0xc, 0);
    m->b = usage == 1 ? 0 : usage == 2 ? (cfg->inch ? -0.1 / 25.4 : -0.1) : pnum(c, own ? 0x1f : 0xd, 0);
    if (usage == 0 && r_le(m->b, 0, p)) { bad = 1; if (check) iss(cfg, c, 0xd, 0, 0x292, "pl", 0xd, 0.0); }
    if (r_le(m->a, 0, p)) { bad = 1; if (check) iss(cfg, c, 0xc, 0, 0x292, "pl", 0xc, 0.0); }
    ppos(c, 0x13, q->P); ppos(c, 0x1a, q->P2);
    if (q->art != 4) {
        double D = pnum(c, 6, 0), lim = q->inside ? m->r * 2.0 + m->a : 0.0;
        if (r_le(D, lim, p) && pmv_prop(c, 6) && !pmv_prop(c, 6)->hidden) { bad = 1; if (check) iss(cfg, c, 6, 0, 0x292, "pl", 6, lim); }
        q->R = D * 0.5;
    }
    if (pmv_prop(c, 0xe) && !pmv_prop(c, 0xe)->hidden) q->depth = pnum(c, 0xe, 0);     /* 0x2b9, deeper than the stylus: not checked, as in the features */
    q->rh = ring && has(q->cal, "23456") && pint(c, 0xf, 1) == 2;
    q->h = pnum(c, 0x10, 0);
    if (q->rh && r_lt(q->h, 0, p)) { bad = 1; if (check) iss(cfg, c, 0x10, 0, 0x242, "p", 0x10); }
    return !bad;
}
/* FUN_18016d910: point I of N on the artefact and the direction to the probe */
static void calib_point(const Calib *q, int i, int n, double P[3], double dv[3])
{
    double t = (360.0 / (double)n) * (double)i * 0.017453292519943295, sn = sin(t), cs = cos(t);
    double v[3] = { -cs, -sn, 0 }; vnorm(v);
    for (int k = 0; k < 3; k++) dv[k] = q->inside ? v[k] : -v[k];
    P[0] = cs * q->R + q->P[0]; P[1] = sn * q->R + q->P[1]; P[2] = q->depth + q->P[2];
}
static void calib_touch(const Calib *q, PmvRecs *o, const double P[3], const double dv[3]) { m_protected(&q->m, o, P, dv, q->m.rr); m_measure(&q->m, o, P, dv, q->m.rr); }

static int gen_calib_child(const PmvStmt *st, const PmvStmt *c, const PmvConfig *cfg, int usage, PmvRecs *o, char *err, size_t errn)
{
    Calib q; if (pint(st, 0x87, 1) != 1) return 0;              /* not part of this calibration (FUN_180173990) */
    int rc = calib_load(&q, c, st->id, st->type == 0x14010000, cfg, usage, 0, err, errn); if (rc <= 0) return rc;
    Meas *m = &q.m; double P[3], dv[3], s = m->rr + m->a;
    if (st->type == 0x14020000) {                               /* Offsets FUN_180162250: 0, 180, 90, 270 degrees; twice when the artefact was probed */
        static const int ord[4] = { 0, 2, 1, 3 };
        int up = 1; double z = q.h + q.P[2];
        if (q.art == 3) z = q.R * 1.1 + q.P[2]; else if (!q.rh) { if (q.inside) up = 0; else z = m->d; }
        emit(o, PMV_SAFETY, m->sid, 0, 0, m->d); emit(o, PMV_POSITION, m->sid, q.P[0], q.P[1], m->d);
        for (int k = 0; k <= (q.loc == 1); k++) for (int i = 0; i < 4; i++) {
            calib_point(&q, ord[i], 4, P, dv); double x = s * dv[0] + P[0], y = s * dv[1] + P[1];
            if (!k && !i) emit(o, PMV_POSITION, m->sid, x, y, m->d); else if (up) emit(o, PMV_PROTECTED, m->sid, x, y, z);
            calib_touch(&q, o, P, dv);
            if (up) emit(o, PMV_RETRACT, m->sid, x, y, z);
        }
        emit(o, PMV_SAFETY, m->sid, 0, 0, m->d);
    } else if (st->type == 0x14030000) {                        /* Radius FUN_180165a60: 12 points */
        for (int i = 0; i < 12; i++) {
            calib_point(&q, i, 12, P, dv); double x = s * dv[0] + P[0], y = s * dv[1] + P[1], z = q.h + q.P[2];
            if (!i) emit(o, PMV_POSITION, m->sid, x, y, m->d); else if (q.rh) emit(o, PMV_PROTECTED, m->sid, x, y, z);
            calib_touch(&q, o, P, dv);
            if (q.rh) emit(o, PMV_RETRACT, m->sid, x, y, z);
        }
        emit(o, PMV_SAFETY, m->sid, 0, 0, m->d);
    } else if (st->type == 0x14040000) {                        /* Length FUN_1801608e0: the top twice with a touch trigger probe */
        static const double up[3] = { 0, 0, 1 };
        memcpy(P, q.art == 3 ? q.P : q.P2, sizeof P); if (q.art == 3) P[2] = q.R + P[2];
        m_premove(m, o, P, up, 0); m_protected(m, o, P, up, m->rr); m_measure(m, o, P, up, m->rr); m_measure(m, o, P, up, m->rr);
        m_retract(m, o, NULL);
    } else if (st->type == 0x14010000 && q.loc == 1) {          /* Artefact Find FUN_18015e8b0 + 18015d4d0: 3 points */
        Arc A = { { q.P[0], q.P[1], q.P[2] }, q.inside ? 1 : 2, q.depth, q.rh ? 2 : 1, 0.0, 0.0, 3, q.R * 2.0, 1, 2, { 0 }, { 0 } };
        m->t2b4 = !q.inside && !q.rh ? 3 : 2;
        calib_point(&q, 0, 3, P, dv); m_premove(m, o, P, dv, m->rr);
        for (int i = 0; i < 3; i++) {
            calib_point(&q, i, 3, P, dv);
            if (m->t2b4 == 3 && i) { if (arc_move(m, &A, o, i, cfg->inch, cfg->probe_type, 0, err, errn) < 0) return -1; }
            else if (!q.rh || !i) m_protected(m, o, P, dv, m->rr); else m_rh_position(m, o, P, dv, m->rr, q.h - q.depth);
            if (q.rh) m_measure_retract(m, o, P, dv, m->rr, q.h - q.depth); else m_measure(m, o, P, dv, m->rr);
        }
    }                                                           /* no retract: the Offsets start with one */
    return 0;
}
/* the Calibration's validator FUN_1801746d0 (the part of a touch trigger probe in macro mode) and the children's (180161b60, 18015fd60) */
static int calib_check(const PmvStmt *st, const PmvStmt *c, const PmvConfig *cfg, char *err, size_t errn)
{
    Calib q; int p = 4 + (cfg->inch != 0), top = st->type == 0x14000000;
    if (!top && pint(st, 0x87, 1) != 1) return 0;
    int rc = calib_load(&q, c, st->id, 0, cfg, 0, top, err, errn); if (rc < 0) return -1;
    double z = q.P[2] + q.depth;
    if (st->type == 0x14040000 && r_gt((q.art == 3 ? q.P[2] + q.R : q.P2[2]) + q.m.a, q.m.d, p)) iss(cfg, st, 1, 1, 0x54e, "");
    if (st->type == 0x14010000) { if (r_gt(z, q.m.d, p)) iss(cfg, st, 4, 1, 0x54e, ""); if (q.art == 3 && q.loc == 1) iss(cfg, st, 4, 1, 0x9cc, ""); }
    if (!top || !rc) return 0;
    static const int32_t part[7] = { 0, 0x365, 0x366, 0x364, 0x29d, 0, 0x545 };         /* what is left uncalibrated */
    if (q.cal >= 1 && q.cal <= 6 && part[q.cal]) iss(cfg, st, 0, 1, part[q.cal], "");
    double lo = cfg->inch ? 0x1.e3c78ff1e3c78p-4 : 3.0, hi = cfg->inch ? ceil(39.37007874015748) : 1000.0, t = q.P[2];
    if (r_ge(q.R * 2.0, hi, p) && pmv_prop(c, 6) && !pmv_prop(c, 6)->hidden) iss(cfg, c, 6, 0, 0x2b6, "pl", 6, hi);
    if (q.art < 3) { if (has(q.cal, "154") && r_gt(q.P2[2], t, p)) t = q.P2[2]; } else t = q.art == 3 ? q.R + q.P[2] : q.P2[2];
    if (r_le(q.m.d, t, p)) iss(cfg, c, 4, 0, 0x292, "pl", 4, t);
    static const uint32_t L[4] = { 0xc, 0xd, 0x1e, 0x1f };
    for (int i = 0; i < (q.loc == 1 ? 4 : 2); i++) { double v = pnum(c, L[i], 0);
        if (pmv_prop(c, L[i]) && !pmv_prop(c, L[i])->hidden && (r_lt(v, lo, p) || r_gt(v, hi, p))) iss(cfg, c, L[i], 0, 0x241, "pll", L[i], lo, hi); }
    if (q.art != 4 && r_gt(z, q.m.d, p)) { iss(cfg, c, 0x13, 1, 0x54e, ""); iss(cfg, c, 0xe, 1, 0x54e, ""); iss(cfg, c, 4, 1, 0x54e, ""); }
    if (has(q.cal, "154") && r_gt(q.P2[2] + q.depth, q.m.d, p)) { iss(cfg, c, 0x1a, 1, 0x54e, ""); iss(cfg, c, 4, 1, 0x54e, ""); iss(cfg, c, 0xe, 1, 0x54e, ""); }
    return 0;
}

/* FUN_1800517c0(POS, DEPTH, V): the measured position (+ the inspection depth property, 0 = none) at or above the Cycle's safety plane -> warning 0x54e;
   the standoff position V away from it -> 0x93d */
static void safety_check(const PmvConfig *cfg, const PmvStmt *st, const PmvStmt *cycle, uint32_t pos, uint32_t depth, const double *v)
{
    if (!cycle || !pmv_prop(cycle, 8)) return;
    int p = 4 + (cfg->inch != 0); double P[3], sp = pnum(cycle, 8, 0); ppos(st, pos, P);
    double z = P[2] + (depth ? pnum(st, depth, 0) : 0.0);
    if (r_ge(z, sp, p)) { iss(cfg, st, pos, 1, 0x54e, ""); if (depth) iss(cfg, st, depth, 1, 0x54e, ""); }
    else if (v && r_ge(z - pnum(cycle, 1, 0) * v[2], sp, p)) iss(cfg, st, pos, 1, 0x93d, "");
}

/* ------------------------------------------------------------------------------------------------ dispatch */
int pmv_statement_path(const PmvStmt *st, const PmvStmt *parent, const PmvStmt *cycle, const PmvConfig *cfg, int usage,
                       PmvRecs *out, char *err, size_t errn)
{
    switch (st->type) {
    case 0x10010000: return gen_point(st, cycle, cfg, usage, out, err, errn);
    case 0x10020000: return gen_line(st, cycle, cfg, usage, out);
    case 0x10050000: return gen_corner2(st, cycle, cfg, usage, out, err, errn);
    case 0x10060000: return gen_corner3(st, cycle, cfg, usage, out, err, errn);
    case 0x10080000: return gen_pcd(st, cycle, cfg, usage, out, err, errn);
    case 0x10030000: return gen_circle(st, cycle, cfg, usage, out, err, errn);
    case 0x10040000: return gen_plane(st, cycle, cfg, usage, out, NULL, err, errn);
    case 0x14000000: case 0x14050000: case 0x14060000:  /* FUN_180172bf0: 0x1a, 0x1c, 0x1f, 0x20, 0x1d, 0x3c, 0x1b; Zero Point / Scanning: a scanning probe's */
        return 0;
    case 0x14010000: case 0x14020000: case 0x14030000: case 0x14040000:
        if (!parent || parent->type != 0x14000000) { fail(err, errn, "statement %u: a calibration step outside a Calibration", st->id); return -1; }
        return gen_calib_child(st, parent, cfg, usage, out, err, errn);
    case 0x10070000:
        if (st->nkids != 4) { fail(err, errn, "WebPocket %u: %d children (only 4 decoded)", st->id, st->nkids); return -1; }
        switch (wp_errors(st, cycle, cfg, usage, 1)) {
        case 0: return 0;                               /* valid: the children write the moves (FUN_18013ca70 sets their properties) */
        case -2: return 0;                              /* FUN_180136b20 fails: FUN_18013ca70 returns before the reader */
        case 1: return 0;                               /* FUN_18013bc60 fails: FUN_18013ca70 returns, no record; the error is collected */
        default:
            fail(err, errn, "WebPocket %u: invalid values with the error on hidden properties only (not collected by FUN_18004c6c0: "
                 "the children would generate from their own stored properties) NOT DECODED", st->id);
            return -1;
        }
    case 0x10090000: case 0x100A0000: {
        int k = parent && parent->type == 0x10070000 && parent->nkids == 4 ? (int)(st - parent->kids) : -1;
        if (k < 0 || k > 3 || (st->type == 0x10090000) != (k < 2)) {
            fail(err, errn, "statement %u: Side / End outside a 4-child Web / Pocket NOT DECODED", st->id); return -1;
        }
        int blk = wp_errors(parent, cycle, cfg, usage, 0);
        if (blk == 1) return 0;                         /* the parent's error list is not empty: FUN_180133bf0 / FUN_18011b040 return 0 */
        if (blk == -1) { fail(err, errn, "statement %u: its Web / Pocket's invalid values are on hidden properties NOT DECODED", st->id); return -1; }
        return st->type == 0x10090000 ? gen_side(st, parent, k + 1, cycle, cfg, usage, out)
                                      : gen_end(st, parent, k - 1, cycle, cfg, usage, out);
    }
    /* types whose GenerateToolPath writes no move record (only kinds >= 0x10: markers, CS / probe changes, warnings):
       Cycle 0x12010000 FUN_1801e00b0 (0x1a, 0x1c, 0x23, 0x20, 0x1d, 0x27, 0x1b); Update 0x12030000 FUN_1801ee910 (0x1a, 0x10 / 0x11 /
       0x18 / 0x19, 0x2a, 0x1b); GCodeBlock 0x12050000 FUN_1801de690 (0x1a, 0x21, 0x1b); Report 0x12060000 / Reference 0x12070000 /
       If 0x13000000 / Goto 0x13070000 FUN_18015b3d0 (0x1a, 0x1b); Then 0x13010000 FUN_18015c780 (0x1a, 0x2a, 0x1b); Else 0x13020000
       / Label 0x13080000 FUN_1801db380 (nothing); For 0x13040000, Print 0x12080000, Save 0x12090000 FUN_1801db380 (nothing); ElseIf
       0x13030000 FUN_180159b90 (0x1a, 0x2a, 0x1b); NCBlock 0x12040000 FUN_1801eff50 (0x1a, 0x24, 0x1b); Position Reference 0x120C0000
       FUN_18015b3d0; Reference 0x120D0000 FUN_1801f3ca0 (0x1a, 0x1b); the constructed Point FUN_18014cf50 / Line / Circle / Plane
       FUN_180158420 (0x1a, FUN_180157a00 0x40, FUN_180055020 0x2a, 0x1b; formats/probe_statements.md 1) */
    case 0x12010000: case 0x12030000: case 0x12050000: case 0x12060000: case 0x12070000:
    case 0x13000000: case 0x13010000: case 0x13020000: case 0x13070000: case 0x13080000:
    case 0x13030000: case 0x13040000: case 0x12040000: case 0x12080000: case 0x12090000: case 0x120C0000: case 0x120D0000:
    case 0x11010000: case 0x11020000: case 0x11030000: case 0x11040000:
        return 0;
    }
    fail(err, errn, "statement %u type %08X: GenerateToolPath NOT DECODED", st->id, st->type);
    return -1;
}

int pmv_validate(const PmvStmt *st, const PmvStmt *parent, const PmvStmt *cycle, const PmvConfig *cfg, char *err, size_t errn)
{
    PmvRecs o = { 0 }; double P[3], Q[3], v[3], n[3], c[3];
    if (st->type >> 24 == 0x14) {
        if (st->type != 0x14000000 && (!parent || parent->type != 0x14000000)) return 0;
        return calib_check(st, st->type == 0x14000000 ? st : parent, cfg, err, errn);
    }
    if (st->type == 0x10090000 || st->type == 0x100A0000) return 0;
    int rc = pmv_statement_path(st, parent, cycle, cfg, 0, &o, err, errn), made = o.n > 0;
    free(o.r);
    if (rc < 0) return rc;
    switch (st->type) {
    case 0x10010000:
        ppos(st, 7, P); ppos(st, 8, Q); for (int i = 0; i < 3; i++) v[i] = P[i] - Q[i];
        vnorm(v); safety_check(cfg, st, cycle, 7, 0, v); break;
    case 0x10020000: if (made) { uint32_t d = pint(st, 0xb, 0) == 5 ? 6 : 0x11; safety_check(cfg, st, cycle, 0x24, d, NULL); safety_check(cfg, st, cycle, 0x25, d, NULL); } break;
    case 0x10030000: safety_check(cfg, st, cycle, 2, 8, NULL); break;
    case 0x10040000:
        if (pmv_plane_geo(st, cfg->inch, n, c, err, errn) > 0) { val3(cfg, st, 0x10, n); val3(cfg, st, 0x11, c); }
        else n[0] = n[1] = n[2] = 0;
        for (int i = 0; i < 3; i++) v[i] = -n[i];
        for (uint32_t k = 0x24; k <= 0x27; k++) if (pmv_prop(st, k) && !pmv_prop(st, k)->hidden) safety_check(cfg, st, cycle, k, 0, v);
        break;
    case 0x10050000: for (uint32_t k = 0x21; k <= 0x23; k++) safety_check(cfg, st, cycle, k, 6, NULL); break;
    case 0x10060000: v[0] = v[1] = 0; v[2] = -1; safety_check(cfg, st, cycle, 0x12, 0, v); safety_check(cfg, st, cycle, 2, 0, NULL); safety_check(cfg, st, cycle, 3, 0, NULL); break;
    case 0x10070000: safety_check(cfg, st, cycle, 0x21, 3, NULL); safety_check(cfg, st, cycle, 0x22, 3, NULL); break;
    case 0x10080000: safety_check(cfg, st, cycle, 1, 8, NULL); break;
    }
    return 0;
}

typedef struct Walk { const PmvConfig *cfg; PmvRecs recs; char *err; size_t errn; } Walk;

/* mcprobe GenerateStatementToolpathRecursive (0x180014f70, l.13894): GenerateToolPath(usage 2) of the statement into one stream,
   then the children (IprgProgram::GetNextStatement +0xd8 with iteration 1), each its own stream. A stream's records are handed to
   AddToolpathToMastercam right away; here they are collected with a stream marker (kind 0). */
static int walk(Walk *w, const PmvStmt *st, const PmvStmt *parent, const PmvStmt *cycle)
{
    if (st->type == 0x12010000) cycle = st;            /* GetParentStatement(id, 2): the Cycle that holds the feature */
    emit(&w->recs, 0, st->id, 0, 0, 0);
    if (pmv_statement_path(st, parent, cycle, w->cfg, 2, &w->recs, w->err, w->errn) < 0) return -1;
    for (int i = 0; i < st->nkids; i++)
        if (walk(w, &st->kids[i], st, cycle) < 0) return -1;
    return 0;
}

static void push_move(PmvMove **mv, int *n, int *cap, int g, double x, double y, double z, double feed)
{
    if (*n == *cap) { *cap = *cap ? *cap * 2 : 64; *mv = realloc(*mv, sizeof(PmvMove) * *cap); }
    PmvMove *m = &(*mv)[(*n)++];
    m->g = g; m->xyz[0] = x; m->xyz[1] = y; m->xyz[2] = z; m->feed = feed;
}

int pmv_op_moves(const PmvStmt *top, int ntop, const PmvConfig *cfg, const double home[3], PmvMove **mv, int *nmv,
                 char *err, size_t errn)
{
    return pmv_op_moves2(top, ntop, cfg, home, mv, nmv, NULL, err, errn);
}

int pmv_op_moves2(const PmvStmt *top, int ntop, const PmvConfig *cfg, const double home[3], PmvMove **mv, int *nmv,
                  int *nopath, char *err, size_t errn)
{
    if (nopath) *nopath = 0;
    Walk w = { cfg, { 0 }, err, errn };
    *mv = NULL; *nmv = 0;
    if (err && errn) err[0] = 0;
    for (int i = 0; i < ntop; i++)                      /* make_path l.18974: top-level statements, GetNextStatement(-2, prev) */
        if (walk(&w, &top[i], NULL, NULL) < 0) { free(w.recs.r); return -1; }
    /* AddToolpathToMastercam (mcprobe 0x180012bc0, l.12801): SToolGenInfo = {first 1, x 0, y 0, z 0xc16312cfe0000000} (make_path) */
    int first = 1, cap = 0;
    double cur[3] = { 0, 0, -9999999.0 };
    for (int s = 0; s < w.recs.n; s++) {
        if (w.recs.r[s].kind != 0) continue;
        int e = s + 1;
        while (e < w.recs.n && w.recs.r[e].kind != 0) e++;
        if (first)                                       /* pre-scan of the stream: the first kind 1 or 3..8 is the start */
            for (int k = s + 1; k < e; k++) {
                int kd = w.recs.r[k].kind;
                if (kd == 1 || (unsigned)(kd - 3) < 6) { memcpy(cur, w.recs.r[k].xyz, sizeof cur); break; }
            }
        for (int k = s + 1; k < e; k++) {
            const PmvRec *r = &w.recs.r[k];
            switch (r->kind) {
            case 1: case 3:                              /* rise first (G0 at the current xy) when the point is higher */
                if (cur[2] <= r->xyz[2] && r->xyz[2] != cur[2]) {
                    cur[2] = r->xyz[2]; first = 0;
                    push_move(mv, nmv, &cap, 0, cur[0], cur[1], cur[2], -2.0);
                }
                cur[0] = r->xyz[0]; cur[1] = r->xyz[1]; first = 0;   /* z keeps the current one */
                push_move(mv, nmv, &cap, 1, cur[0], cur[1], cur[2], 10.0);
                break;
            case 2:                                      /* only z, rapid */
                cur[2] = r->xyz[2]; first = 0;
                push_move(mv, nmv, &cap, 0, cur[0], cur[1], cur[2], -2.0);
                break;
            case 4: case 5: case 6: case 7: case 8:
                memcpy(cur, r->xyz, sizeof cur); first = 0;
                push_move(mv, nmv, &cap, 1, cur[0], cur[1], cur[2], r->kind == 5 ? 12.0 : 11.0);
                break;
            }
        }
    }
    free(w.recs.r);
    if (first) {                                         /* make_path l.19080-19087: no path -> 1040, header, one rapid, 1041 */
        push_move(mv, nmv, &cap, 0, home[0], home[1], home[2], -2.0);
        if (nopath) *nopath = 1;
    }
    return 0;
}
