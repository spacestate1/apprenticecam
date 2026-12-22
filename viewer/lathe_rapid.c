/* lathe_rapid.c - Mastercam 2017 lathe start / end-of-operation rapids with components defined (lathe_rapid.h).
 * Sources (local dumps, decomp/ is git-ignored): decomp/mclathe_all.c (mclathe.dll), decomp/mccore_lrapid.c (mccore.dll op predicates),
 * decomp/mdef_lrapid.c / decomp/mdef_toolchgpos.c (mcmachinedef.dll: OpActiveSpindle, RemoveWCSOriginFromPt, lathe_to_XY,
 * GetToolChgPos). Every function names the one it ports; "l.N" = the line of decomp/mclathe_all.c. Spec: ../formats/lathe_nci_records.md
 * 4.7 / 4.8. Contour frame: p_2d (x, y) = (lathe Z, lathe X), as the lathe engines (lathe_finish.h).
 *
 * Global state of Mastercam's that these functions share (prev_nc_pt, prev_tool_n, prev_turret, the TOOLPATHOPCLASS / CLNciFmt fields)
 * lives in Lr (one per call of lathe_rapid_apply). */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include "lathe_rapid.h"
#include "lathe_thread.h"
#define LATHE_STOCK_MCAM
#include "lathe_stock.h"   /* lathe_active_group (GetActiveLatheGroup 0x1801c4000) */
#include "lathe_bdry.h"
#include "lathe_toolgeo.h"
#include "lathe_axis.h"
#include "mcam_saveops.h"

#define BIG 1e30            /* 0x46293e5939a08cea */
#define NOPT 1e38           /* the "no previous point" sentinel (add_rapid_pts 0x1800be1a0, CheckNullToolChange) */

static double rdd(const uint8_t *p) { double v; memcpy(&v, p, 8); return v; }
static int32_t rd32(const uint8_t *p) { int32_t v; memcpy(&v, p, 4); return v; }
static int16_t rd16(const uint8_t *p) { int16_t v; memcpy(&v, p, 2); return v; }

/* bCompBdrys2_exref (FUN_1800c8da0 0x1800c8da0, l.137290): 0 .. 11; bCompBdrys_exref {0, 2, 4, 6, 8, 10} */
static const int bCompBdrys[6] = { 0, 2, 4, 6, 8, 10 };

typedef struct { double x, y; } P;

typedef struct Lr {
    LbClass bc;                     /* pvBdryMgr (TOOLPATHOPCLASS +8 = LATHETOOLCLASS +0xa50 = LATHEPROJECTCLASS +0: InitClassPtrs) */
    /* LATHETOOLCLASS (TOOLPATHOPCLASS +0x18 = pvLatheTool) */
    int top;                        /* TopTurret 0x18015cd80 */
    int orient;                     /* Orient(0, 1, 0) 0x180153db0 */
    double b78, b80;                /* the tool's clearances (SetToolClearanceValues) */
    /* TOOLPATHOPCLASS (pvTCAMgr) */
    double t160, t1b8;              /* InitTolerances 0x1801dd700 */
    uint8_t f168, f169, f16a, f16b, f16c, f16d, f250;
    uint8_t f242;                   /* TOOLPATHOPCLASS +0x242 (ctor +0x240 = 0x10000 -> 1; SetCutoffState 0x1801df290; ToolDiffLinArc: 1) */
    int ttype;                      /* LATHETOOLCLASS::ToolType(1, 0) */
    int idtool;                     /* LATHETOOLCLASS::IDTool(1) 0x18014ffb0 (a Thread's OpType) */
    int16_t npts; P pts[8];         /* +0x240 / +0x1c0 (the ctor memsets 0x80 bytes: 8 points) */
    /* the op (cur_op) and the project */
    const uint8_t *op; int opcode;
    int spindle;                    /* OpActiveSpindle(NULL) 0x1800f7b50 */
    int comps;                      /* LATHEPROJECTCLASS::ComponentsDefined 0x18010c570 */
    int metric;                     /* IsMetric() */
    int home_in;                    /* CalcHomePosPts' B2InB1(0x16, 0x13): the swept outline meets the stock / chuck box */
    int end_refused;                /* the end-of-op moves were not made (err holds why); the start ones were */
    int x4;                         /* LATHEPROJECTCLASS +0x1c ("Use X4 lathe tool collision method", InitClassPtrs 0x18010e710) */
    double tol;                     /* tol_exref */
    P org;                          /* RemoveWCSOriginFromPt's origin: world_to_view(op view +0x50, view +2) */
    /* CLNciFmt / globals */
    P prev_nc_pt;
    int prev_tool_n, prev_tofs_n, previous_op_idn; uint8_t prev_turret;
    int last_tc;                    /* CLNciFmt +0x292e == 0x3ea .. (1000 .. 1002: the last record is the tool change) */
    int f292b;                      /* CLNciFmt +0x292b = op +0x150 (init_prev_lathe_prms: the start reference point is still to come) */
    LfinMove *out; int nout, cap;   /* the records written (gr_lin_move) */
    char err[400]; int refused;
    int ncrash, crash_k, crash_g; P crash_p;   /* moves that cut a component (PostToolCrashPrompt): how many, the first one's polygon / G / end point */
    int quiet;                                  /* ours: an LrTouch cuts the moves as the generator makes them; lathe_rapid_apply goes over all of them and asks */
    int picked;                                 /* CLNciFmt +0x293e == 1: a point the user picked was written */
} Lr;
static int tool_diff_lin_arc(Lr *r, int gcode, LbEnt *E);

static void refuse(Lr *r, const char *msg) { if (!r->refused) { r->refused = 1; snprintf(r->err, sizeof r->err, "%s", msg); } }
static int bad(Lr *r) {
    if (r->refused) return 1;
    if (r->bc.not_ported) { refuse(r, r->bc.not_ported); return 1; }
    return 0;
}
static int16_t ystat(Lr *r, int k) { return lb_ystatus(&r->bc, k); }
static double S(Lr *r) { return lb_math_scale(&r->bc); }   /* BOUNDARYCLASS::MathScale 0x180038ce0 */
static void xlate(Lr *r, int a, int b, double x, double y) { double v[2] = { x, y }; lb_translate(&r->bc, a, b, v); }
static void stretch(Lr *r, int a, int b, double x, double y) {
    double v[2] = { x, y }; int k = lb_stretch(&r->bc, a, b, v, 1);
    if (getenv("LATHE_RAPID_DEBUG") && !k) fprintf(stderr, "  Stretch(%#x -> %#x, %.3f %.3f) returned 0 (n src %d)\n", a, b, x, y, r->bc.p[a].n);   /* ours (debug) */
}

static int is_top(uint8_t t) { return ((uint8_t)(t - 1) & 0xfc) == 0 && t != 2; }   /* is_turret_top 0x1800344b0 (mccore) */
/* p2Equal 0x1800ee380 (mcmachinedef) */
static int p2eq(P a, P b, double t) { return hypot(a.x - b.x, a.y - b.y) < t; }

/* RemoveWCSOriginFromPt 0x1800edcc0 / AddWCSOriginToPt 0x1800ed6c0: p -/+ world_to_view(op +0x6d0 +0x50, view +2) */
static P rem_org(const Lr *r, P p) { return (P){ p.x - r->org.x, p.y - r->org.y }; }
static P add_org(const Lr *r, P p) { return (P){ p.x + r->org.x, p.y + r->org.y }; }

/* ---------------------------------------------------------------------------------------------------------------------------------
 * LATHEPROJECTCLASS::OpType 0x18010f9c0 / OpTypeFromCutDir 0x18010fcc0 (0 OD, 1 ID, 2 / 3 face directions) */
static int optype_from_cut_dir(Lr *r, int p1, int16_t d) {
    if (p1) { if (d != 1) { if (d == 2) return 2; if (d == 3) return 3; return 0; } return 1; }
    if (d == 1) return 1;
    int o = r->orient;
    if (d == 2) {
        if (!r->top) return o == 1 ? 1 : o == 4 ? 0 : o == 5 ? 1 : 0;
        return o == 1 ? 0 : o == 4 ? 1 : o == 5 ? 0 : o - 8 == 0;
    }
    if (d != 3) return 0;
    if (!r->top) return o == 2 ? 1 : o == 3 ? 0 : o == 6 ? 1 : 0;
    return o == 2 ? 0 : o == 3 ? 1 : o == 6 ? 0 : o - 7 == 0;
}
/* LATHEPROJECTCLASS::OpTypeFromGrooveAngle 0x18010fdf0 (A = the groove angle, degrees): outside (-135, -45) by tol: A in [45, 135] (tol) ->
   TopTurret == 0; else P1: -45 < A < 45 -> 2, else 3; !P1: top -> Orient(0, 1, 0) in {1, 2, 5, 6} ? 0 : 1, bottom -> the opposite.
   Inside (-135, -45): TopTurret != 0 */
static int optype_from_groove_angle(const Lr *r, int p1, double a) {
    double t = fabs(r->tol);
    if ((t <= fabs(a - -135.0) && a <= -135.0) || (t <= fabs(a - -45.0) && -45.0 <= a)) {
        if ((fabs(a - 45.0) < t || 45.0 < a) && (fabs(a - 135.0) < t || a < 135.0)) return r->top == 0;
        if (p1) return (-45.0 < a && a < 45.0) ? 2 : 3;
        int o = r->orient, in1256 = o == 1 || o == 2 || o == 5 || o == 6;
        return r->top ? !in1256 : in1256;
    }
    return r->top != 0;
}
static int optype(Lr *r, int p1) {
    if (r->x4) { refuse(r, "lathe rapids: the X4 lathe tool collision method (registry, LATHEPROJECTCLASS +0x1c) - OpType's tool branch NOT PORTED"); return 0; }
    switch (r->opcode) {
    case 0x3c: case 0x47: case 0x48: case 0xd2: return optype_from_cut_dir(r, p1, rd16(r->op + 0x11c0));
    case 0x3d: case 0xd3: return optype_from_cut_dir(r, p1, rd16(r->op + 0x1348));
    case 0x40: return 1;
    case 0xca: return optype_from_cut_dir(r, p1, rd16(r->op + 0x11c2));
    case 0x42: return r->op[0x1210] != 0;
    case 0x43: return 0;
    case 0x3e: case 0x44: case 0xd0: case 0xd4: { double a; memcpy(&a, r->op + 0x11f0, 8); return optype_from_groove_angle(r, p1, a); }
    case 0xe0: case 0xe1: { double a; memcpy(&a, r->op + 0x11d8, 8); return optype_from_groove_angle(r, p1, a); }
    case 0x3f: if (r->ttype == 1) return r->idtool != 0; break;
    case 0xc9: refuse(r, "lathe rapids: LATHEPROJECTCLASS::OpType for a Canned Finish NOT PORTED"); return 0;
    default: break;
    }
    /* the tool's own (switchD_18010fa1f_caseD_41): a drill 1 (a custom tool, '6', is refused before); else by ToolOrient */
    if (r->ttype == 4) return 1;
    int o = r->orient;
    return r->top ? !(o == 1 || o == 2 || o == 5 || o == 6) : !(o == 3 || o == 4 || o == 7 || o == 8);
}

/* CLNciFmt::GetPlungeDirection 0x1800bcb30 (the opcodes of the ported lathe engines) */
static int plunge_dir(Lr *r, double y0, double y1) {
    const uint8_t *op = r->op; int16_t s = -1, tt = rd16(op + 0x4b8);
    switch (r->opcode) {
    case 0x3c: case 0x3d: case 0x47: case 0x48: case 0xca: case 0xd2: case 0xd3:
        s = (r->opcode == 0x3d || r->opcode == 0xd3) ? rd16(op + 0x1348) : r->opcode == 0xca ? rd16(op + 0x11c2) : rd16(op + 0x11c0);
        if (s == 0 || s == 1) {
            if ((uint16_t)(tt - 1) < 2) return 1;
            if ((uint16_t)(tt - 3) > 1) {
                double a = y0 - r->org.y, b = y1 - r->org.y;   /* RemoveWCSOriginFromY 0x1800edd40 */
                if (s == 0) return fabs(a) <= fabs(b) ? (0.0 < b) : (0.0 < a);
                return fabs(a) <= fabs(b) ? (b <= 0.0) : (a <= 0.0);
            }
            return 0;
        }
        if (s == 2) return 2;
        if (s == 3) return 3;
        refuse(r, "lathe rapids: GetPlungeDirection: cut direction out of range (assert 0xac1)"); return -1;
    case 0x40: return (op[0x541] != 0) + 2;
    case 0x43: { int t = op[0x540]; return t == 1 || t == 3 || t == 4; }   /* Cutoff: is_turret_top(op +0x540) (mccore 0x1800344b0: 1 / 3 / 4 top) != 0 */
    case 0x3e: case 0x44: case 0xd0: case 0xd4: {   /* the groove angle op +0x11f0, then the tool orientation (as lathe_groove.c groove_plunge_dir) */
        double a; memcpy(&a, op + 0x11f0, 8); double t = r->tol;
        if (fabs(a - -90.0) < t) return 0;
        if (fabs(a - 90.0) < t) return 1;
        if (fabs(a) < t) return 2;
        if (fabs(a - 180.0) < t) return 3;
        switch (tt) { case 1: case 2: return 1; case 3: case 4: return 0; case 5: case 8: return 2; case 6: case 7: return 3; default: break; }
        refuse(r, "lathe rapids: GetPlungeDirection: tool orientation out of range (assert 0xb00)"); return -1;
    }
    default: break;
    }
    refuse(r, "lathe rapids: GetPlungeDirection for this opcode (face: CFaceTpGeometry::GetOpStockFace; groove / thread / cutoff) NOT PORTED");
    return -1;
}

/* TOOLPATHOPCLASS::BreakRapidMove 0x1801d7a80 (op = cur_op) */
static int break_rapid_move(Lr *r, P f, P t, P *o) {
    double fy = f.y, ty = t.y, tx = t.x, fx = f.x;
    if (fabs(fy - ty) < fabs(r->tol) || fabs(fx - tx) < fabs(r->tol) || p2eq(f, t, r->t1b8) || fabs(f.x - t.x) < fabs(r->t1b8 * 2.0)) return 0;
    int d = plunge_dir(r, fy, ty), b;   /* b: 1 = (fx, ty) (LAB_1801d7c43), 0 = (tx, fy) */
    if (r->refused) return 0;
    if (d == 0) b = ty < fy || ty == fy;
    else if (d == 1) b = fy < ty;
    else if (d == 2) b = tx < fx || tx == fx;
    else if (d == 3) b = fx < tx;
    else {
        int top = is_top(r->op[0x540]);
        int ot = optype(r, 0); if (r->refused) return 0;
        int c = (top && ot == 0) || (!top && ot == 1);
        b = ty <= fy ? !c : c;                                   /* ty <= fy: c -> LAB_1801d7bd0 (tx, fy); else c -> LAB_1801d7c43 (fx, ty) */
    }
    *o = b ? (P){ fx, ty } : (P){ tx, fy };
    return 1;
}

/* TOOLPATHOPCLASS::RapidPointClear 0x1801df0c0: polygon 0x13 meets none of the components bCompBdrys2[0 .. 11] */
static int rapid_point_clear(Lr *r) {
    int i = 0;
    for (int u = 0; u < 12; u++) { if (i != 0) break; i = lb_b2_in_b1(&r->bc, u, 0x13); }
    return i == 0;
}

/* TOOLPATHOPCLASS::CheckMoveNoCut 0x1801d9a70 */
static int check_move_no_cut(Lr *r, P a, P b) {
    if (p2eq(a, b, r->t1b8)) return 1;
    double s = S(r);
    xlate(r, (r->top == 0) + 0xc, 0x12, s * a.x, s * a.y);
    double s2 = S(r);
    stretch(r, 0x12, 0x13, (b.x - a.x) * s2, (b.y - a.y) * s2);
    return rapid_point_clear(r) == 1;
}

/* TOOLPATHOPCLASS::QuickTestRapidMoveOdId 0x1801de230 (types 0 / 1 / 2 / 3; *o = the corner when the two legs are clear) */
static int qt_leg(Lr *r, int poly, double ax, double ay, double bx, double by) {
    /* the l.339207-339214 pattern: v = (ax, ay) * scale -> Translate(poly, 0x12); Stretch(0x12, 0x13, scale * (bx, by) - v); RapidPointClear */
    double s = S(r), vx = ax * s, vy = ay * s;
    double s2 = S(r);
    xlate(r, poly, 0x12, vx, vy);
    stretch(r, 0x12, 0x13, s2 * bx - vx, s2 * by - vy);
    if (getenv("LATHE_RAPID_DEBUG")) {   /* ours (debug) */
        const LbPoly *q = &r->bc.p[0x13];
        fprintf(stderr, "  leg poly %#x (%.5f %.5f) -> (%.5f %.5f): 0x13 n %d box (%.1f %.1f)-(%.1f %.1f) hits", poly, ax, ay, bx, by, q->n, q->minx, q->miny, q->maxx, q->maxy);
        for (int k = 0; k < 12; k++) if (lb_b2_in_b1(&r->bc, k, 0x13)) fprintf(stderr, " %d", k);
        fprintf(stderr, "\n");
        if (getenv("LATHE_RAPID_DEBUG")[0] == '2')
            for (int k = 0; k < 0x14; k++) { const LbPoly *pp = &r->bc.p[k]; if (pp->n <= 0) continue;
                for (int i = 0; i < pp->n; i++) fprintf(stderr, "    poly %#x %d t%d (%.3f %.3f)-(%.3f %.3f)\n", k, i, pp->e[i].type, pp->e[i].s[0], pp->e[i].s[1], pp->e[i].e[0], pp->e[i].e[1]); }
    }
    return rapid_point_clear(r);
}
static int quick_test_od_id(Lr *r, int type, P f, P t, P *o) {
    *o = (P){ BIG, BIG };
    double dx = fabs(f.x - t.x);
    if (dx < fabs(r->t1b8 * 2.0)) return 0;
    int p7; double off;
    if (r->f250 == 0 || dx < fabs(r->b80 * 2.0)) { p7 = (r->top == 0) + 0xc; off = 0; }
    else if (fabs(r->b78 * 2.0) <= dx) { p7 = (r->top == 0) + 0xe; off = r->b78; }
    else { p7 = (r->top == 0) + 0x10; off = r->b80; }
    int p6 = (r->top == 0) + 0xc, ok = 0;
    double fy = f.y, ty = t.y;
    if (fabs(fy - ty) < fabs(r->tol)) {                         /* a Z move */
        double ax = f.x, bx = t.x;
        if (bx <= ax) { bx += off; ax -= off; } else { ax += off; bx -= off; }
        ok = qt_leg(r, p7, ax, fy, bx, ty);
        return ok == 1;
    }
    int xfirst;                                                  /* LAB_1801de4d7 (X leg first) / LAB_1801de539 (Z leg first) */
    if (type == 2) xfirst = t.x < f.x || t.x == f.x;
    else if (type == 3) xfirst = f.x <= t.x && t.x != f.x;
    else if (fy < ty) xfirst = (r->top && type == 0) || (!r->top && type == 1);
    else if (fy <= ty) return 0;                                 /* (unreached: |dy| >= tol) */
    else xfirst = !((r->top && type == 0) || (!r->top && type == 1));
    if (xfirst) {
        double x = f.x; x = t.x <= x ? x - r->t1b8 : x + r->t1b8;
        if (!qt_leg(r, p6, x, f.y, x, t.y)) return 0;           /* the X leg at the start Z, tool outline 0xc */
        double ax = f.x, bx = t.x;
        if (bx <= ax) { ax -= off; bx += off; } else { ax += off; bx -= off; }
        ok = qt_leg(r, p7, ax, t.y, bx, t.y);                    /* the Z leg at the target X */
        if (ok) *o = (P){ f.x, t.y };
    } else {
        double ax = f.x, bx = t.x;
        if (bx <= ax) { ax -= off; bx += off; } else { ax += off; bx -= off; }
        if (!qt_leg(r, p7, ax, f.y, bx, f.y)) return 0;         /* the Z leg at the start X */
        double x = t.x; x = (x < f.x || x == f.x) ? x + r->t1b8 : x - r->t1b8;
        ok = qt_leg(r, p6, x, f.y, x, t.y);                      /* the X leg at the target Z */
        if (ok) *o = (P){ t.x, f.y };
    }
    return ok == 1;
}
/* TOOLPATHOPCLASS::QuickTestRapidMoveRhLh 0x1801de890 (types 2 / 3: the roles of x and y of QuickTestRapidMoveOdId swapped; l.339342-339554) */
static int quick_test_rh_lh(Lr *r, int type, P f, P t, P *o) {
    *o = (P){ BIG, BIG };
    double dy = fabs(f.y - t.y);
    if (dy < fabs(r->t1b8 * 2.0)) return 0;
    int p7; double off;
    if (r->f250 == 0) { p7 = (r->top == 0) + 0xc; off = 0; }
    else {
        double d2 = r->b80 * 2.0, dx = fabs(f.x - t.x);
        if ((dx <= fabs(d2) && fabs(d2) != dx) || (dy <= fabs(d2) && fabs(d2) != dy)) { p7 = (r->top == 0) + 0xc; off = 0; }
        else if (fabs(r->b78 * 2.0) <= dy) { p7 = (r->top == 0) + 0xe; off = r->b78; }
        else { p7 = (r->top == 0) + 0x10; off = r->b80; }
    }
    int p6 = (r->top == 0) + 0xc, ok;
    double fx = f.x, tx = t.x;
    if (fabs(fx - tx) < fabs(r->tol)) {                          /* an X move: one X leg, shortened by the offset at both ends */
        double ay = f.y, by = t.y;
        if (by <= ay) { by += off; ay -= off; } else { ay += off; by -= off; }
        return qt_leg(r, p7, fx, ay, tx, by) == 1;
    }
    double x;
    if (type == 3) {
        if (fx <= tx) { if (tx <= fx) return 0; x = fx + r->t1b8; goto xfirst; }
        goto zfirst;
    }
    if (type != 2) return 0;
    if (fx < tx) goto zfirst;
    if (fx <= tx) return 0;
    x = fx - r->t1b8;
xfirst:                                                          /* LAB_1801decdc: the X leg (polygon p7) at x, then the Z leg (outline) */
    if (!qt_leg(r, p7, x, f.y, x, t.y)) return 0;
    {
        double y;
        if (type == 3) y = f.y <= t.y ? r->t1b8 + t.y : t.y - r->t1b8;
        else y = (f.y <= t.y && t.y != f.y) ? t.y - r->t1b8 : r->t1b8 + t.y;
        ok = qt_leg(r, p6, f.x, y, t.x, y);
        if (ok) *o = (P){ f.x, t.y };
        return ok == 1;
    }
zfirst:                                                          /* LAB_1801deb2c: the Z leg (the outline p6, shortened by p7's offset), then the X leg (p7) */
    {
        double ax = fx, bx = tx;
        if (bx <= ax) { ax -= off; bx += off; } else { ax += off; bx -= off; }
        if (!qt_leg(r, p6, ax, f.y, bx, f.y)) return 0;
        double ay = f.y, by = t.y;
        if (by <= ay) { ay -= off; by += off; } else { ay += off; by -= off; }
        ok = qt_leg(r, p7, t.x, ay, t.x, by);
        if (ok) *o = (P){ t.x, f.y };
        return ok == 1;
    }
}
static int quick_test(Lr *r, int type, P f, P t, P *o) {       /* QuickTestRapidMove 0x1801de200 */
    if (type > 1) return quick_test_rh_lh(r, type, f, t, o);
    return quick_test_od_id(r, type, f, t, o);
}

/* TOOLPATHOPCLASS::GetODYCoord 0x1801dc4e0 / GetIDYCoord 0x1801dbb40 (*y in scaled units until the last step) */
static int get_od_y(Lr *r, P a, P b, double *y) {
    double d = r->t1b8, ax = a.x, bx = b.x, hi = ax;
    if (fabs(ax - bx) < fabs(d * 2.0)) d = fabs(ax - bx) / 3.0;
    if (ax < bx) { hi = bx; bx = ax; }
    double y7 = S(r) * a.y, y8 = S(r) * b.y, x9 = (bx + d) * S(r), x10 = (hi - d) * S(r);
    double c = S(r) * r->t160, res = 0, lr8 = 0;
    int ok6 = 1;
    if (r->top == 0) {
        *y = BIG;
        for (int k = 0, j = 0; k < 0xb; k += 2, j += 2) {
            if (!lb_polygon_defined(&r->bc, j)) continue;
            int q = ystat(r, j) == 1 ? k + 1 : k;
            if (lb_get_min_y2(&r->bc, q, x9, x10, &lr8, 1)) *y = *y <= lr8 ? *y : lr8;
        }
        if (fabs(r->tol) <= fabs(*y - BIG)) {
            xlate(r, 0xf, 0x12, x9, 0.0); stretch(r, 0x12, 0x13, x10 - x9, 0.0);
            double m = 0; if (lb_get_max_y2(&r->bc, 0x13, x9, x10, &m, 1)) res = m;
            double v = *y;
            if (v <= y7 + c + res && v <= y8 + c + res) { *y = v - (res + c); goto out; }
            ok6 = y8 < y7;
            goto l937;
        }
    } else {
        *y = -BIG;
        for (int k = 0, j = 0; k < 0xb; k += 2, j += 2) {
            if (!lb_polygon_defined(&r->bc, j)) continue;
            int q = ystat(r, j) != 1 ? k + 1 : k;
            if (lb_get_max_y2(&r->bc, q, x9, x10, &lr8, 1)) *y = lr8 <= *y ? *y : lr8;
        }
        if (fabs(r->tol) <= fabs(*y - -BIG)) {
            xlate(r, 0xe, 0x12, x9, 0.0); stretch(r, 0x12, 0x13, x10 - x9, 0.0);
            double m = 0; if (lb_get_min_y2(&r->bc, 0x13, x9, x10, &m, 1)) res = m;
            double v = *y;
            if ((y7 - c) + res <= v && (y8 - c) + res <= v) { *y = v - (res - c); goto out; }
            ok6 = y7 < y8;
        l937:
            *y = (ok6 || y7 == y8) ? y8 : y7;
        } else *y = BIG;
    }
    ok6 = 0;
out:
    if (fabs(r->tol) <= fabs(fabs(*y) - BIG)) *y = *y / S(r);
    return ok6;
}
static int get_id_y(Lr *r, P a, P b, double *y) {
    double d = r->t1b8, ax = a.x, bx = b.x, hi, lo_y, hi_y;
    if (fabs(ax - bx) < fabs(d * 2.0)) d = fabs(ax - bx) / 3.0;
    if (bx <= ax) { hi = ax; lo_y = b.y; hi_y = a.y; } else { hi = bx; lo_y = a.y; hi_y = b.y; bx = ax; }
    double x13 = hi - d, tx = bx + d;
    double y7 = S(r) * a.y, y8 = S(r) * b.y;
    tx = tx * S(r); lo_y = lo_y * S(r);
    double s10 = S(r), s11 = S(r);
    double x9 = (bx + d) * S(r), x14 = x13 * S(r), c = S(r) * r->t160;
    xlate(r, (r->top == 0) + 0xc, 0x12, tx, lo_y);
    stretch(r, 0x12, 0x13, s10 * x13 - tx, hi_y * s11 - lo_y);
    int ok6 = 1; double res = 0, lr8 = 0;
    if (r->top == 0) {
        *y = -BIG;
        for (int k = 0, j = 0; k < 0xb; k += 2, j += 2) {
            if (!lb_polygon_defined(&r->bc, j)) continue;
            int q = ystat(r, j) == 1 ? k + 1 : k;
            lb_copy_geo(&r->bc, q, 0x14);
            if (!lb_get_max_id_rapid_y(&r->bc, r->top, 0x14, 0x13, 0.0, &lr8, 1)) *y = -BIG;
            else *y = lr8 <= *y ? *y : lr8;
        }
        if (fabs(r->tol) <= fabs(*y - -BIG)) {
            xlate(r, 0xf, 0x12, x9, 0.0); stretch(r, 0x12, 0x13, x14 - x9, 0.0);
            double m = 0; if (lb_get_min_y2(&r->bc, 0x13, x9, x14, &m, 1)) res = m;
            double v = *y;
            if ((y7 - c) + res <= v && (y8 - c) + res <= v) { *y = v - (res - c); goto out; }
            ok6 = y7 < y8;
            goto l0db;
        }
        *y = BIG;
    } else {
        *y = BIG;
        for (int k = 0, j = 0; k < 0xb; k += 2, j += 2) {
            if (!lb_polygon_defined(&r->bc, j)) continue;
            int q = ystat(r, j) != 1 ? k + 1 : k;
            lb_copy_geo(&r->bc, q, 0x14);
            if (!lb_get_min_id_rapid_y(&r->bc, r->top, 0x14, 0x13, 0.0, &lr8, 1)) *y = -BIG;
            else *y = *y <= lr8 ? *y : lr8;
        }
        if (fabs(r->tol) <= fabs(*y - BIG)) {
            if (fabs(*y - -BIG) < fabs(r->tol)) goto out;
            xlate(r, 0xe, 0x12, x9, 0.0); stretch(r, 0x12, 0x13, x14 - x9, 0.0);
            double m = 0; if (lb_get_max_y2(&r->bc, 0x13, x9, x14, &m, 1)) res = m;
            double v = *y;
            if (v <= y7 + c + res && v <= y8 + c + res) { *y = v - (res + c); goto out; }
            ok6 = y8 < y7;
        l0db:
            *y = (ok6 || y8 == y7) ? y8 : y7;
        }
    }
    ok6 = 0;
out:
    if (fabs(r->tol) <= fabs(fabs(*y) - BIG)) *y = *y / S(r);
    return ok6;
}
/* TOOLPATHOPCLASS::GetYCoord 0x1801dd3a0 */
static int get_y_coord(Lr *r, int type, P a, P b, double *y, int *clr) {
    int v = type == 0 ? get_od_y(r, a, b, y) : get_id_y(r, a, b, y);
    *clr = fabs(r->tol) <= fabs(*y - -BIG);
    if (*clr && fabs(r->tol) <= fabs(*y - BIG)) {
        double s6 = S(r), ax = a.x, s7 = S(r), bx = b.x, s8 = S(r), yy = *y;
        *clr = 0;
        xlate(r, (r->top == 0) + 0x10, 0x12, s6 * ax, s8 * yy);
        stretch(r, 0x12, 0x13, s7 * bx - s6 * ax, 0.0);
        *clr = rapid_point_clear(r);
        if (*clr && fabs(r->t160) <= fabs(*y - a.y)) {
            double lx = S(r) * a.x, ly = a.y;
            ly = *y <= ly ? ly - r->t160 : ly + r->t160;
            ly = ly * S(r);
            xlate(r, (r->top == 0) + 0xc, 0x12, lx, ly);
            stretch(r, 0x12, 0x13, 0.0, s8 * yy - ly);
            *clr = rapid_point_clear(r);
        }
    }
    return v == 1;
}

/* TOOLPATHOPCLASS::CheckRapidMove 0x1801d9d40. The stretch vector: the decompile re-stores local_e8 = (to - from) after the "-= d"
   (l.336285: local_e8 = dVar6), so the leg is swept by the full move from the shifted start */
static int check_rapid_move(Lr *r, P a, P b) {
    int s14 = 4, clr;
    double ex = b.x - a.x, ey = b.y - a.y, c8 = ex, c0 = ey;
    if (p2eq(a, b, r->t1b8 * 2.0 + r->b80)) return 1;
    double d3 = r->b80 + r->t1b8, len = sqrt(ey * ey + ex * ex);
    double d5 = ex * (d3 / len), d4 = ey * (d3 / len), d1 = d5 - 0.0, tl = fabs(r->tol);
    if ((fabs(d1) <= tl && tl != fabs(d1)) || (fabs(d4 - 0.0) <= tl && tl != fabs(d4 - 0.0))) s14 = 1;
    do {
        double px = a.x + d5, py = a.y + d4;
        if (s14 == 2) { if (fabs(r->tol) < fabs(d1) || fabs(r->tol) == fabs(d1)) py = d3 + py; else px = d3 + px; }
        else if (s14 == 3) { if (fabs(r->tol) < fabs(d1) || fabs(r->tol) == fabs(d1)) py = py - d3; else px = px - d3; }
        ex = c8; ey = c0;
        px = S(r) * px; py = S(r) * py; ex = S(r) * ex; ey = S(r) * ey;
        xlate(r, (r->top == 0) + 0x10, 0x12, px, py);
        stretch(r, 0x12, 0x13, ex, ey);
        clr = rapid_point_clear(r);
        s14++;
    } while (clr == 0 && s14 < 4);
    return clr;
}

/* TOOLPATHOPCLASS::CalcRapidPtsOdId 0x1801d8fa0 */
static int orient_type(Lr *r) { int o = r->orient; return (o == 1 || o == 4 || o == 5 || o == 8) ? 2 : 3; }
static int calc_rapid_pts_od_id(Lr *r, P f, P t, int type, P *o4, P *o5) {
    int b14 = type == 0;
    double dy = fabs(f.y - t.y), tl = fabs(r->tol);
    *o4 = (P){ BIG, BIG }; *o5 = (P){ BIG, BIG };
    int s9 = 0;
    if (quick_test(r, type, f, t, o4)) {
        P keep = *o4;
        if (bad(r)) return 0;
        if (quick_test(r, b14, f, t, o4)) {
            if (bad(r)) return 0;
            s9 = break_rapid_move(r, f, t, o4);
            if (s9 < 1) return s9;
            return tl < dy || tl == dy;
        }
        *o4 = keep;
        return tl < dy || tl == dy;
    }
    if (bad(r)) return 0;
    if (tl < dy || tl == dy) {
        int ot = optype(r, 1); if (bad(r)) return 0;
        if (type != ot) goto l9122;
        if (!quick_test(r, b14, f, t, o4)) goto l9122;
        if (bad(r)) return 0;
        return tl < dy || tl == dy;
    }
l9122:
    if (bad(r)) return 0;
    if (quick_test(r, orient_type(r), f, t, o4)) { if (bad(r)) return 0; return tl < dy || tl == dy; }
    if (bad(r)) return 0;
    {
        uint8_t keep250 = r->f250; r->f250 = 0;
        int qok = quick_test(r, orient_type(r), f, t, o4);
        r->f250 = keep250;
        if (bad(r)) return 0;
        if (qok) return tl < dy || tl == dy;
    }
    {
        double y60 = 0.0, y68 = 0.0; int u13, clr = 0, have = 0; double ysel = 0;
        int b6 = get_y_coord(r, type, f, t, &y60, &clr);
        if (bad(r)) return 0;
        u13 = clr;
        int ot = 0;
        if (clr == 0) { ot = optype(r, 1); if (bad(r)) return 0; }
        if (clr == 0 && type == ot) {
            int b8 = get_y_coord(r, b14, f, t, &y68, &clr);
            if (bad(r)) return 0;
            u13 = clr;
            if (clr == 0) { ysel = y60; have = 1; goto l92fc_b6; }
            type = b14;
            if (b8) { ysel = y68; b6 = 1; have = 1; goto l92fc; }
            goto l9344;
        }
        ysel = y60; have = 1;
    l92fc_b6:
    l92fc:
        (void)have;
        if (b6 == 0) goto l9344;
        *o4 = (P){ f.x, ysel };
        *o5 = (P){ t.x, ysel };
        s9 = u13 != 0 ? 2 : -1;
        if (s9 != 1) goto l941a;
    l93f0:
        s9 = check_rapid_move(r, f, *o4) ? 1 : -1;
        goto l941a;
    l9344:
        {
            double d1 = f.y, d2 = t.y;
            if (tl < fabs(d1 - d2) || tl == fabs(d1 - d2)) {
                int corner_xfirst;      /* 1: (f.x, t.y) LAB_1801d939c; 0: (t.x? no: (f.x?..)) see below */
                if (d2 <= d1) {
                    if (d1 <= d2) goto l941a;
                    if (r->top && type == 0) corner_xfirst = 1;
                    else if (r->top || type != 1) corner_xfirst = 0;
                    else corner_xfirst = 1;
                } else {
                    if ((!r->top || type != 0) && (r->top || type != 1)) corner_xfirst = 1;
                    else corner_xfirst = 0;
                }
                /* LAB_1801d939c: (y = f.y? ) -- as decompiled: uVar15/16 = param_1 +8 (f.y), uVar12 = param_2 +0 (t.x) -> (t.x, f.y);
                   LAB_1801d93db: uVar12 = param_1 +0 (f.x), uVar15/16 = param_2 +8 (t.y) -> (f.x, t.y) */
                *o4 = corner_xfirst ? (P){ t.x, f.y } : (P){ f.x, t.y };
                goto l93f0;
            }
        }
    l941a:
        {
            P q = { 0, 0 };
            if (s9 == 0) q = f; else if (s9 == 1) q = *o4; else if (s9 == 2) q = *o5;
            if (s9 == -1) return -1;
            return check_rapid_move(r, q, t) ? s9 : -1;
        }
    }
}

/* TOOLPATHOPCLASS::GetRightXCoord 0x1801dc9d0 (RIGHT 1) / GetLeftXCoord 0x1801dc1a0: the lathe Z of an X leg clear of the active spindle's stock
   (bCompBdrys2[0 / 1], [2 / 3] for the other spindle) between the two heights; *x in scaled units until the last step */
static int get_side_x(Lr *r, int right, P a, P b, double *x) {
    double d = r->t1b8, lo = b.y, hi = a.y;
    if (fabs(a.y - b.y) < fabs(d * 2.0)) d = fabs(a.y - b.y) / 3.0;
    if (a.y < b.y) { hi = b.y; lo = a.y; }
    double x7 = S(r) * a.x, x8 = S(r) * b.x, y9 = (lo + d) * S(r), y10 = (hi - d) * S(r);
    *x = right ? -BIG : BIG;
    int k = r->spindle ? 2 : 0, ok = 1; double v = 0, res = 0;
    if (r->top == 0 ? ystat(r, k) == 1 : ystat(r, k) != 1) k++;
    if (right ? lb_get_max_x2(&r->bc, k, y9, y10, &v, 1) : lb_get_min_x2(&r->bc, k, y9, y10, &v, 1)) *x = right ? fmax(v, *x) : fmin(v, *x);
    if (fabs(r->tol) <= fabs(*x - (right ? -BIG : BIG))) {
        xlate(r, r->top == 0 ? 0xf : 0xe, 0x12, 0.0, y9);
        stretch(r, 0x12, 0x13, 0.0, y10 - y9);
        if (!(right ? lb_get_min_x2(&r->bc, 0x13, y9, y10, &res, 1) : lb_get_max_x2(&r->bc, 0x13, y9, y10, &res, 1))) res = 0.0;
        double c = S(r) * r->t160, w = *x;
        if (right) {
            if (x7 - c + res <= w && x8 - c + res <= w) { *x = w - (res - c); goto out; }
            *x = x7 <= x8 ? x8 : x7;
        } else {
            if (w <= x7 + c + res && w <= x8 + c + res) { *x = w - (c + res); goto out; }
            *x = x8 <= x7 ? x8 : x7;
        }
    } else *x = BIG;
    ok = 0;
out:
    if (fabs(r->tol) <= fabs(fabs(*x) - BIG)) *x = *x / S(r);
    return ok;
}
/* TOOLPATHOPCLASS::GetXCoord 0x1801dd0d0 (GetYCoord with x and y swapped) */
static int get_x_coord(Lr *r, int type, P a, P b, double *x, int *clr) {
    int v = get_side_x(r, type == 2, a, b, x);
    *clr = fabs(r->tol) <= fabs(*x - -BIG);
    if (*clr && fabs(r->tol) <= fabs(*x - BIG)) {
        double ya = S(r) * a.y, yb = S(r) * b.y, xx = S(r) * *x;
        xlate(r, (r->top == 0) + 0x10, 0x12, xx, ya);
        stretch(r, 0x12, 0x13, 0.0, yb - ya);
        *clr = rapid_point_clear(r);
        if (*clr && fabs(r->t160) <= fabs(*x - a.x)) {
            double lx = (*x <= a.x ? a.x - r->t160 : a.x + r->t160) * S(r);
            xlate(r, (r->top == 0) + 0xc, 0x12, lx, S(r) * a.y);
            stretch(r, 0x12, 0x13, xx - lx, 0.0);
            *clr = rapid_point_clear(r);
        }
    }
    return v;
}
/* TOOLPATHOPCLASS::CalcRapidPtsRhLh 0x1801d94c0 (types 2 / 3: CalcRapidPtsOdId with x and y swapped, the orientation choice between types 0 / 1) */
static int calc_rapid_pts_rh_lh(Lr *r, P f, P t, int type, P *o4, P *o5) {
    int other = (type == 2) + 2, s9 = 0, far_ = fabs(r->tol) <= fabs(f.x - t.x);
    *o4 = (P){ BIG, BIG }; *o5 = (P){ BIG, BIG };
    if (quick_test(r, type, f, t, o4)) {
        P keep = *o4;
        if (quick_test(r, other, f, t, o4)) {
            if (bad(r)) return 0;
            s9 = break_rapid_move(r, f, t, o4);
            return s9 < 1 ? s9 : far_;
        }
        *o4 = keep;
        return far_;
    }
    if (bad(r)) return 0;
    if (far_) {
        int ot = optype(r, 1); if (bad(r)) return 0;
        if (type == ot && quick_test(r, other, f, t, o4)) return far_;
    }
    {
        int o = r->orient, ty = (o == 1 || o == 2 || o == 5 || o == 6) ? 0 : 1;
        if (quick_test(r, ty, f, t, o4)) return far_;
        uint8_t keep250 = r->f250; r->f250 = 0;
        int q = quick_test(r, ty, f, t, o4);
        r->f250 = keep250;
        if (bad(r)) return 0;
        if (q) return far_;
    }
    double x60 = 0, x68 = 0, sel; int clr = 0;
    int b6 = get_x_coord(r, type, f, t, &x60, &clr);
    if (bad(r)) return 0;
    sel = x60;
    if (clr == 0) {
        int ot = optype(r, 1); if (bad(r)) return 0;
        if (type == ot) {
            int b8 = get_x_coord(r, other, f, t, &x68, &clr);
            if (bad(r)) return 0;
            if (clr) { type = other; b6 = b8; sel = x68; }
        }
    }
    if (b6) {
        *o4 = (P){ sel, f.y }; *o5 = (P){ sel, t.y };
        s9 = clr ? 2 : -1;
    } else if (far_ && f.x != t.x) {
        int keepx = t.x < f.x ? type == 2 : type != 2;        /* (f.x, t.y), else (t.x, f.y) */
        *o4 = keepx ? (P){ f.x, t.y } : (P){ t.x, f.y };
        s9 = check_rapid_move(r, f, *o4) ? 1 : -1;
    }
    if (s9 == -1) return -1;
    return check_rapid_move(r, s9 == 0 ? f : s9 == 1 ? *o4 : *o5, t) ? s9 : -1;
}

/* TOOLPATHOPCLASS::CalcRapidPts 0x1801d8dd0 (and the 4-argument overload 0x1801d8d60: type = OpType(true)) */
static int calc_rapid_pts(Lr *r, P f, P t, int type, P *o4, P *o5) {
    if (!r->comps) return break_rapid_move(r, f, t, o4);       /* ComponentsDefined 0x18010c570 == 0 */
    int top = r->top, i;
    if (!top) { if (!lb_polygon_defined(&r->bc, 0xd) || !lb_polygon_defined(&r->bc, 0xf)) return 0; i = lb_polygon_defined(&r->bc, 0x11); }
    else { if (!lb_polygon_defined(&r->bc, 0xc) || !lb_polygon_defined(&r->bc, 0xe)) return 0; i = lb_polygon_defined(&r->bc, 0x10); }
    if (i == 0 || p2eq(f, t, r->t1b8)) return 0;
    if (!((fabs(r->t1b8 * 2.0) <= fabs(f.y - t.y) && fabs(r->t1b8 * 2.0) <= fabs(f.x - t.x)) || !check_move_no_cut(r, f, t))) return 0;
    if (bad(r)) return 0;
    if (type < 2) return calc_rapid_pts_od_id(r, f, t, type, o4, o5);
    int s = calc_rapid_pts_rh_lh(r, f, t, type, o4, o5);
    if (s != -1 || bad(r)) return s;
    int ot = optype(r, 0); if (bad(r)) return 0;               /* no way with the face direction: OpType(false) */
    return calc_rapid_pts_od_id(r, f, t, ot, o4, o5);
}
static int calc_rapid_pts4(Lr *r, P f, P t, P *o4, P *o5) {
    int ty = optype(r, 1); if (bad(r)) return 0;
    return calc_rapid_pts(r, f, t, ty, o4, o5);
}

/* ---------------------------------------------------------------------------------------------------------------------------------
 * home position moves */

/* TOOLPATHOPCLASS::GetCurBoundaries 0x1801dba50 */
static int get_cur_boundaries(Lr *r) {
    r->f16a = 0xff; r->f16b = 0xff; r->f16c = 0xff;
    if (r->spindle == 0 && lb_polygon_defined(&r->bc, 0)) {
        r->f16a = ystat(r, 0) != 1;
        if (!lb_polygon_defined(&r->bc, 4)) return 1;
        r->f16b = (ystat(r, 4) != 1) + 4;
        return 1;
    }
    if (lb_polygon_defined(&r->bc, 2)) {
        r->f16a = (ystat(r, 2) != 1) + 2;
        if (lb_polygon_defined(&r->bc, 6)) r->f16b = (ystat(r, 6) != 1) + 6;
        return 1;
    }
    return 0;
}
/* TOOLPATHOPCLASS::MakeExtentBdry 0x1801dd9b0: polygon 0x16 = the box around the current stock / chuck widened by b78 */
static int make_extent_bdry(Lr *r) {
    double mnx = BIG, mxx = -BIG, mxy = -BIG; int any = 0;
    uint8_t k[3] = { r->f16a, r->f16b, r->f16c };
    for (int i = 0; i < 3; i++) {
        if (k[i] == 0xff) continue;
        double v = lb_min_x(&r->bc, k[i], 1); if (v <= mnx && mnx != v) mnx = v;
        v = lb_max_x(&r->bc, k[i], 1); if (mxx <= v && v != mxx) mxx = v;
        v = lb_max_y(&r->bc, k[i], 1); if (mxy <= v && v != mxy) mxy = v;
        any = 1;
    }
    if (!any) return 0;
    double c = S(r) * r->b78;
    double p1[2] = { mnx - c, -(mxy + c) }, p2[2] = { c + mxx, mxy + c };
    return lb_get_from_2pts(&r->bc, 0x16, p1, p2);
}
static int push_pt(Lr *r, P p);
/* LATHEPROJECTCLASS::BackBoringBar 0x18010b550(K = the tool polygon): tool type 3 whose outline goes further to the cutting side than to the shank's */
static int back_boring_bar(Lr *r, int k) {
    if (r->ttype != 3) return 0;
    int o = r->orient, g = o == 1 || o == 4 || o == 5 || o == 8;
    double a = g ? lb_max_x(&r->bc, k, 1) : lb_min_x(&r->bc, k, 1), b = g ? lb_min_x(&r->bc, k, 1) : lb_max_x(&r->bc, k, 1);
    return fabs(a) < fabs(b);
}
/* LATHEPROJECTCLASS::ToolOrientBB 0x180111a60 */
static int tool_orient_bb(Lr *r) {
    static const uint8_t f[9] = { 7, 2, 1, 4, 3, 6, 5, 8, 7 };
    int o = r->orient;
    return back_boring_bar(r, (r->top == 0) + 0xc) ? f[o >= 1 && o <= 7 ? o : 0] : o;
}
/* TOOLPATHOPCLASS::ComputeWeirdIDCase 0x1801da260(a, b in / out): an ID tool whose way out along Z (from B to the side it entered, 1 / 4 / 5 / 8: +Z) runs
   over a shoulder of the stock (f16a) or the chuck (f16b): B is first moved in Z clear of it, the corners of that rapid and the new B become points.
   0 = no way */
static int compute_weird_id_case(Lr *r, P a, P *b) {
    double v[2] = { S(r) * b->x, S(r) * fabs(b->y) }, d0; int top = r->top, use_b = 0, under = 1;
    P from = *b;
    int o = tool_orient_bb(r), ot = optype(r, 0); if (bad(r)) return 1;
    if (ot != 1) { static const uint8_t f[9] = { 5, 4, 3, 2, 1, 8, 7, 6, 5 }; o = f[o >= 1 && o <= 7 ? o : 0]; }   /* the mirror in Z */
    double ax = S(r) * a.x, bx = S(r) * b->x, clr = S(r) * r->b78;                            /* this +0x160 = the clearance +0xb78 */
    int plus = o == 1 || o == 4 || o == 5 || o == 8;
    if (plus) { if (lb_max_x(&r->bc, 0x16, 1) <= ax) return 1; if (lb_max_x(&r->bc, 0x16, 1) <= bx) return 1; }
    else { if (ax <= lb_min_x(&r->bc, 0x16, 1)) return 1; if (bx <= lb_min_x(&r->bc, 0x16, 1)) return 1; }
    if (r->f16b != 0xff) {
        int k = r->f168; if (!top) { lb_mirror(&r->bc, k, 0x14, 0); k = 0x14; }
        lb_translate(&r->bc, k, 0x12, v); use_b = 1;
        int in = plus ? lb_min_x(&r->bc, r->f16b, 1) <= lb_max_x(&r->bc, 0x12, 1) : lb_min_x(&r->bc, 0x12, 1) <= lb_max_x(&r->bc, r->f16b, 1);
        if (!(in && lb_min_y(&r->bc, 0x12, 1) <= lb_max_y(&r->bc, r->f16b, 1))) use_b = 0;
    }
    if (!top) { lb_mirror(&r->bc, r->f169, 0x14, 0); lb_translate(&r->bc, 0x14, 0x12, v); lb_mirror(&r->bc, r->f168, 0x14, 0); lb_translate(&r->bc, 0x14, 0x15, v); }
    else { lb_translate(&r->bc, r->f169, 0x12, v); lb_translate(&r->bc, r->f168, 0x15, v); }
    uint8_t ks[2] = { r->f16a, r->f16b };
    for (int i = 0; i < 2 && (i == 0 || use_b); i++) {
        if (lb_get_min_y2(&r->bc, ks[i], lb_min_x(&r->bc, 0x15, 1), lb_max_x(&r->bc, 0x15, 1), &d0, 1)) under = d0 < lb_min_y(&r->bc, 0x15, 1);
        if (!under) return 1;
    }
    double x0 = plus ? lb_min_x(&r->bc, 0x15, 1) : lb_max_x(&r->bc, 0x15, 1), y0 = lb_min_y(&r->bc, 0x12, 1), lim[2] = { x0, 0 };
    for (int i = 0; i < 2 && (i == 0 || use_b); i++) {
        int k = ks[i];
        if (plus) {
            if (lb_min_x(&r->bc, 0x15, 1) < lb_min_x(&r->bc, k, 1) && lb_min_x(&r->bc, k, 1) < lb_max_x(&r->bc, 0x15, 1) && lim[0] < lb_max_x(&r->bc, k, 1)) { lim[0] = lb_max_x(&r->bc, k, 1); continue; }
        } else if (lb_max_x(&r->bc, k, 1) < lb_max_x(&r->bc, 0x15, 1) && lb_min_x(&r->bc, 0x15, 1) < lb_max_x(&r->bc, k, 1) && lb_min_x(&r->bc, k, 1) < lim[0]) { lim[0] = lb_min_x(&r->bc, k, 1); continue; }
        lb_xy_lim_on_interval(&r->bc, k, o, r->spindle, top, x0, y0, lb_max_y(&r->bc, k, 1), lim);
    }
    if (getenv("LATHE_RAPID_DEBUG")) fprintf(stderr, "  ComputeWeirdIDCase: orient %d chuck %d x %.4f -> %.4f\n", o, use_b, x0, lim[0]);   /* ours (debug) */
    if (fabs(lim[0] - x0) < fabs(r->tol)) return 1;
    double nx = plus ? lim[0] + clr - lb_min_x(&r->bc, 0x12, 1) : lim[0] - clr - lb_max_x(&r->bc, 0x12, 1);
    b->x = nx / S(r) + b->x;
    P o4, o5; int n = calc_rapid_pts(r, from, *b, 1, &o4, &o5); if (bad(r)) return 1;
    if (n > 0 && !push_pt(r, o4)) return 1;
    if (n > 1 && !push_pt(r, o5)) return 1;
    if (n == -1) return 0;
    push_pt(r, *b);
    return 1;
}
/* TOOLPATHOPCLASS::GetVirtualPoint 0x1801dcd20 (B: moved by ComputeWeirdIDCase) */
static int get_virtual_point(Lr *r, P a, P *bp, P *o) {
    int i2 = 1; double v8 = 0; P b = *bp;
    if (r->f16d == 0) {
        if (r->top == 0) o->y = a.y <= b.y ? b.y : a.y;
        else o->y = b.y <= a.y ? b.y : a.y;
    } else {
        i2 = compute_weird_id_case(r, a, bp); b = *bp; if (bad(r)) return 0;
        if (i2 == 0) return 0;
        double y = a.y;
        if (!r->top) {
            if (!(lb_max_y(&r->bc, 0x12, 1) < lb_min_y(&r->bc, 0x16, 1))) { y = (lb_min_y(&r->bc, 0x16, 1) - lb_max_y(&r->bc, r->f169, 1)) / S(r); if (y < a.y) y = a.y; o->y = b.y <= y ? b.y : y; }
            else o->y = a.y <= b.y ? b.y : a.y;
        } else {
            if (!(lb_max_y(&r->bc, 0x16, 1) < lb_min_y(&r->bc, 0x12, 1))) { y = (lb_max_y(&r->bc, 0x16, 1) - lb_min_y(&r->bc, r->f169, 1)) / S(r); if (a.y < y) y = a.y; o->y = y <= b.y ? b.y : y; }
            else o->y = b.y <= a.y ? b.y : a.y;
        }
    }
    double x = S(r) * a.x;
    if (x < lb_min_x(&r->bc, 0x16, 1) || lb_max_x(&r->bc, 0x16, 1) < x) {
        double u, w;
        if (lb_min_x(&r->bc, 0x16, 1) <= x) { u = lb_max_x(&r->bc, 0x16, 1); w = lb_min_x(&r->bc, r->f168, 1); }
        else { u = lb_min_x(&r->bc, 0x16, 1); w = lb_max_x(&r->bc, r->f168, 1); }
        o->x = (u - w) / S(r);
    } else o->x = a.x;
    /* LATHEPROJECTCLASS::TailstockDefined 0x180111640 = COMPONENTCLASS::Defined (project +0x40: polygons 8 / 9 and 0x23 / 0x24) */
    int tail = lb_polygon_defined(&r->bc, 8) && lb_polygon_defined(&r->bc, 9) && lb_polygon_defined(&r->bc, 8 + 0x1b) && lb_polygon_defined(&r->bc, 9 + 0x1b);
    if (tail && r->f16d == 0) {                /* the point over the tailstock center: y at least 1.1 x b78 off it (its mirror 9 for a lower turret) */
        double m = S(r) * o->x;
        if (lb_min_x(&r->bc, 8, 1) <= m && m <= lb_max_x(&r->bc, 8, 1)) {
            if (!r->top) { lb_get_min_y2(&r->bc, 9, m, m, &v8, 1); double y = v8 / S(r) - r->b78 * 1.1; o->y = o->y <= y ? o->y : y; }
            else { lb_get_max_y2(&r->bc, 8, m, m, &v8, 1); double y = v8 / S(r) + r->b78 * 1.1; o->y = y <= o->y ? o->y : y; }
        }
    }
    return i2;
}
/* TOOLPATHOPCLASS::RapidAroundOtherSpindle 0x1801deee0 */
static void rapid_around_other_spindle(Lr *r, P a, P b) {
    int u9 = r->spindle == 0 ? 2 : 0, u5 = r->spindle == 0 ? 6 : 4;
    if (!lb_polygon_defined(&r->bc, u9) && !lb_polygon_defined(&r->bc, u5) && !lb_polygon_defined(&r->bc, 8)) return;
    double s4 = S(r), sx = S(r) * b.x, sy = S(r) * b.y;
    xlate(r, r->f168, 0x12, sx, sy);
    stretch(r, 0x12, 0x13, s4 * a.x - sx, s4 * a.y - sy);
    if (rapid_point_clear(r) == 0) {
        P p48, p38; int n = calc_rapid_pts4(r, b, a, &p48, &p38);
        if (bad(r)) return;
        if (n > 0) { if (r->npts >= 8) { refuse(r, "lathe rapids: more than 8 home points"); return; } r->pts[r->npts++] = p48; }
        if (n > 1) { if (r->npts >= 8) { refuse(r, "lathe rapids: more than 8 home points"); return; } r->pts[r->npts++] = p38; }
    }
}
static int push_pt(Lr *r, P p) { if (r->npts >= 8) { refuse(r, "lathe rapids: more than 8 home points (TOOLPATHOPCLASS +0x1c0 holds 8)"); return 0; } r->pts[r->npts++] = p; return 1; }

/* TOOLPATHOPCLASS::CalcHomePosPts 0x1801d84f0 (home = param_1, target = param_2) */
static int calc_home_pos_pts(Lr *r, P *home_io, P *tgt_io) {
    P keep = *tgt_io, a8, e8, d8 = { 0, 0 }, c8 = { 0, 0 }, b8 = { 0, 0 };
    r->npts = 0; r->home_in = 0;
    a8 = rem_org(r, *home_io); e8 = rem_org(r, *tgt_io);
    r->f168 = (r->top == 0) + 0xc; r->f169 = (r->top == 0) + 0xe;
    r->f16d = (uint8_t)optype(r, 0); if (bad(r)) return -1;
    if (!lb_polygon_defined(&r->bc, r->f168) || !lb_polygon_defined(&r->bc, r->f169)) return -1;
    if (!get_cur_boundaries(r)) return 0;
    int s7 = r->top ? 1 : -1, tv = r->f16a, s6;
    if (tv == 0) { s6 = ystat(r, 0); if (s6 == s7) tv = 0; else { lb_mirror(&r->bc, 0, 1, 0); tv = 1; } }
    else if (tv == 1) { s6 = ystat(r, 1); if (s6 == s7) tv = 1; else { lb_mirror(&r->bc, 1, 0, 0); tv = 0; } }
    else if (tv == 2) { s6 = ystat(r, 2); if (s6 == s7) tv = 2; else { lb_mirror(&r->bc, 2, 3, 0); tv = 3; } }
    else if (tv == 3) { s6 = ystat(r, 3); if (s6 == s7) tv = 3; else { lb_mirror(&r->bc, 3, 2, 0); tv = 2; } }
    else { refuse(r, "lathe rapids: CalcHomePosPts assert 0x1371 (no current stock)"); return -1; }
    if (ystat(r, tv) != s7) { refuse(r, "lathe rapids: CalcHomePosPts assert 0x1376"); return -1; }
    if (!make_extent_bdry(r)) return -1;
    if (bad(r)) return -1;
    double s1 = S(r), s2 = S(r), vx = e8.x * s2, vy = e8.y * s2;
    xlate(r, r->f168, 0x12, vx, vy);
    stretch(r, 0x12, 0x13, a8.x * s1 - vx, a8.y * s1 - vy);
    P e98 = e8;
    if (getenv("LATHE_RAPID_DEBUG")) {   /* ours (debug) */
        const LbPoly *q = &r->bc.p[0x16], *w = &r->bc.p[0x13];
        fprintf(stderr, "CalcHomePosPts home (%.5f %.5f) target (%.5f %.5f) f16a %d f16b %d tv %d box16 (%.1f %.1f)-(%.1f %.1f) swept (%.1f %.1f)-(%.1f %.1f) in %d\n",
                a8.x, a8.y, e8.x, e8.y, r->f16a, r->f16b, tv, q->minx, q->miny, q->maxx, q->maxy, w->minx, w->miny, w->maxx, w->maxy, lb_b2_in_b1(&r->bc, 0x16, 0x13));
    }
    r->home_in = lb_b2_in_b1(&r->bc, 0x16, 0x13);
    if (r->home_in) {
        int i8 = lb_b2_in_b1(&r->bc, tv, 0x13), b3 = 0, i9, sv;
        if (bad(r)) return -1;
        i9 = get_virtual_point(r, a8, &e8, &d8); if (bad(r)) return -1;
        if (i9 == 0) {
            e8 = e98; r->f16d = r->f16d == 0;
            i9 = get_virtual_point(r, a8, &e8, &d8); if (bad(r)) return -1;
            if (i9 != 0) { sv = calc_rapid_pts(r, e8, d8, r->f16d, &c8, &b8); if (bad(r)) return -1; goto lab0; }
            goto lab_m1;
        }
        sv = calc_rapid_pts(r, e8, d8, r->f16d, &c8, &b8); if (bad(r)) return -1;
        if (sv != -1 && (sv != 0 || i8 == 0)) goto lab0;
        e8 = e98; r->f16d = r->f16d == 0;
        i9 = get_virtual_point(r, a8, &e8, &d8); if (bad(r)) return -1;
        if (i9 == 0) goto lab_m1;
        sv = calc_rapid_pts(r, e8, d8, r->f16d, &c8, &b8); if (bad(r)) return -1;
        if (sv == 0) {
            double u = r->spindle == 0 ? lb_max_x(&r->bc, 0x16, 1) : lb_min_x(&r->bc, 0x16, 1);
            d8.x = u / S(r); d8.y = e8.y;
            sv = calc_rapid_pts(r, a8, d8, r->f16d, &c8, &b8); if (bad(r)) return -1;
            if (sv == 1) { b3 = 1; sv = 2; b8 = c8; c8 = d8; goto lab0; }
            goto lab9d9;
        }
        if (sv == -1) goto lab9d9;
        goto lab_b1c;
    lab9d9:
        r->f16d = (uint8_t)optype(r, 0); if (bad(r)) return -1;
        sv = calc_rapid_pts(r, e8, a8, r->f16d, &c8, &b8); if (bad(r)) return -1;
        if (sv != 0 && sv != -1) goto lab_b1c;
        { int ot = optype(r, 0); if (bad(r)) return -1; r->f16d = ot == 0;
          sv = calc_rapid_pts(r, e8, a8, ot == 0, &c8, &b8); if (bad(r)) return -1; }
        if (sv != 0) goto lab_a66;
    lab_a6c:
        r->f16d = (uint8_t)optype(r, 1); if (bad(r)) return -1;
        sv = calc_rapid_pts(r, e8, a8, r->f16d, &c8, &b8); if (bad(r)) return -1;
        if (sv == 0) goto lab_m1;
        goto lab0;
    lab_b1c:
        if (sv == 0) { if (i8 != 0) goto lab_a6c; }
        else {
        lab_a66:
            if (sv == -1) goto lab_a6c;
        }
        goto lab0;
    lab_m1:
        sv = -1;
    lab0:
        if (getenv("LATHE_RAPID_DEBUG"))   /* ours (debug) */
            fprintf(stderr, "  CalcHomePosPts: i8 %d i9 %d b3 %d sv %d f16d %d e8 (%.5f %.5f) d8 (%.5f %.5f) c8 (%.5f %.5f) b8 (%.5f %.5f)\n", i8, i9, b3, sv, r->f16d, e8.x, e8.y, d8.x, d8.y, c8.x, c8.y, b8.x, b8.y);
        if (r->f16d == 0 && sv == 2) {
            if (!b3 && ((r->top && b8.y < home_io->y) || (!r->top && home_io->y <= b8.y && b8.y != home_io->y))) sv = 1;
            if (!push_pt(r, c8)) return -1;
            if (sv > 1 && !push_pt(r, b8)) return -1;
        } else if (sv == -1) r->npts = -1;
        else if (sv != 0) {
            if (sv > 0 && !push_pt(r, c8)) return -1;
            if (sv > 1 && !push_pt(r, b8)) return -1;
        } else if ((r->f16d == 1 && fabs(d8.y - e8.y) <= fabs(r->tol) && fabs(r->tol) != fabs(d8.y - e8.y)) ||
                   (i8 != 0 && i9 != 0 && !p2eq(d8, e8, r->tol))) {
            if (!push_pt(r, d8)) return -1;
        }
    }
    if (r->npts == 0) rapid_around_other_spindle(r, a8, e8);
    else if (r->npts > 0) rapid_around_other_spindle(r, a8, r->pts[r->npts - 1]);
    if (bad(r)) return -1;
    for (int i = 0; i < r->npts; i++) r->pts[i] = add_org(r, r->pts[i]);
    if (!p2eq(keep, *tgt_io, r->tol)) *tgt_io = add_org(r, *tgt_io);
    return r->npts;
}

/* CLNciFmt::gr_lin_move 0x1800bf810 for a G0 record (prev_nc_pt snap within tol / 10, skipped when shorter than tol unless the last
   record is the tool change) */
static void update_boundaries_linear(Lr *r, int gcode, P a, P b);
static void gr_lin(Lr *r, P p, int flags) {
    double d = (p.x - r->prev_nc_pt.x) - 0.0;
    if (fabs(d) <= fabs(r->tol / 10.0) && fabs(r->tol / 10.0) != fabs(d)) p.x = r->prev_nc_pt.x;
    d = (p.y - r->prev_nc_pt.y) - 0.0;
    if (fabs(d) <= fabs(r->tol / 10.0) && fabs(r->tol / 10.0) != fabs(d)) p.y = r->prev_nc_pt.y;
    if (!r->last_tc && !(r->tol <= hypot(p.x - r->prev_nc_pt.x, p.y - r->prev_nc_pt.y))) return;
    update_boundaries_linear(r, 0, r->prev_nc_pt, p);                   /* gr_lin_move: the update before the record is written */
    if (r->nout == r->cap) { r->cap = r->cap ? 2 * r->cap : 8; r->out = realloc(r->out, (size_t)r->cap * sizeof *r->out); }
    r->out[r->nout++] = (LfinMove){ 1, p.x, p.y, 0, flags, 0, 0, 0, 0, 0, { 0 }, { 0 } };   /* FLAGS = the record's contour flags (+0x40) */
    r->prev_nc_pt = p; r->last_tc = 0;
}

static int lr_ask(Lr *r, int kind, const char *cap, const char *text, P from, P to, P *pick);
/* TOOLPATHOPCLASS::GetClearInitPoint 0x1801db500(p, TEST = param_2, *at_home = param_3): the tool outline this[0x168] at P clear of the components ->
   Select (0x464) and P; not clear (or TEST 0 the first time round): the question (FUN_18000b3c0). Select New Point -> the pick, tested again, P = the
   pick and *at_home = 0; Ignore -> 0x4c8 (P as it is now); Quit -> 0x52c, P kept */
static int get_clear_init_point(Lr *r, P *p, int test, int *at_home) {
    P e = rem_org(r, *p), q; double s = S(r); int picked = 0;
    *at_home = 1;
    for (;; test = 1) {
        if (test) {
            xlate(r, r->f168, 0x13, s * e.x, s * e.y);
            if (bad(r)) return 0;
            if (rapid_point_clear(r)) { *p = add_org(r, e); if (picked) *at_home = 0; return LATHE_ASK_SELECT; }
            if (bad(r)) return 0;
        }
        P at = add_org(r, e);
        int a = lr_ask(r, LATHE_ASK_CLEARANCE, "Tool Clearance Violation", "Rapid move violates tool clearance boundary!", at, at, &q);
        if (a == LATHE_ASK_QUIT) return LATHE_ASK_QUIT;
        if (a != LATHE_ASK_SELECT) { *p = at; if (picked) *at_home = 0; return a == LATHE_ASK_IGNORE ? LATHE_ASK_IGNORE : LATHE_ASK_SELECT; }
        e = rem_org(r, q); picked = 1;
    }
}

/* TOOLPATHOPCLASS::WriteHomePosPts 0x1801e0f90 (op = cur_op, write = param_2, *at_home = param_5) */
/* calc_lathe_ref_pt 0x180115c10(op, start, p, &out): out = p; start (and op +0x150): w = world_to_view(op +0x158, view op +0x6d2), RemoveWCSOriginFromPt3D
   (view op +0x6d0) when op +0x2b0 bit 0x01; bit 0x02 -> out.x = w.x (+ p.x with bit 0x01), bit 0x04 -> out.y = w.y (+ p.y with bit 0x01). Else (op
   +0x292): op +0x298 the same way with bits 0x20 / 0x40, incremental with bit 0x10 (the origin removal is still bit 0x01). The view is Top
   (checked by the caller: world_to_view = the identity). Returns whether a coordinate was set */
static int calc_lathe_ref_pt(Lr *r, const uint8_t *op, int start, P p, P *out) {
    *out = p;
    uint32_t fl = (uint32_t)rd32(op + 0x2b0); int set = 0; double wx, wy;
    if (start && op[0x150]) {
        wx = rdd(op + 0x158); wy = rdd(op + 0x160);
        if (op[0x2b0] & 1) { wx -= r->org.x; wy -= r->org.y; }
        if (fl & 2) { set = 1; if (fl & 1) wx += out->x; out->x = wx; }
        if (!(fl & 4)) return set;
        if (fl & 1) wy += out->y;
        out->y = wy; return 1;
    }
    if (!op[0x292]) return 0;
    wx = rdd(op + 0x298); wy = rdd(op + 0x2a0);
    if (op[0x2b0] & 1) { wx -= r->org.x; wy -= r->org.y; }
    if (fl & 0x20) { set = 1; if (fl & 0x10) wx += out->x; out->x = wx; }
    if (!(fl & 0x40)) return set;
    if (fl & 0x10) wy += out->y;
    out->y = wy; return 1;
}
/* CLNciFmt::add_rapid_pts 0x1800be1a0(op, from, to) as the start path below uses it: CalcRapidPts' corners with flag 0x200. 0 = refused (r->err) */
static int add_rapid_pts_o(Lr *r, P from, P *to, P o[3]);
static int add_rapid_pts(Lr *r, P from, P *to) {
    if (from.x == NOPT || from.y == NOPT) return 1;
    P o[3]; int n = add_rapid_pts_o(r, from, to, o);
    if (n < 0) return 0;
    for (int i = 0; i < n; i++) { gr_lin(r, o[i], 0x200); if (bad(r)) return 0; }
    return 1;
}
static int lr_ask(Lr *r, int kind, const char *cap, const char *text, P from, P to, P *pick);
static int not_big(const Lr *r, double v) { return !(fabs(fabs(v) - BIG) < fabs(r->tol)); }     /* |v| is not the 1e30 of an output left alone */
/* add_rapid_pts' points (up to 3, flag 0x200; nothing written) -> their count, -1 = refused / quit. FUN_1801147c0 0x1801147c0 (CalcRapidPts = -1):
   the tool at FROM itself clear of the components (FUN_180115be0: ToolDiffLin(0, from, from) < 0), else no question and -1 stays; then the question
   with the move drawn from the last corner found to the target; Select New Point -> the picked point, CalcRapidPts(from, pick); -1 again: the
   question again, its line now from the corner found to the pick, and the target itself overwritten with that corner (param_3); 1 / 2 -> the corners,
   then the pick. Ignore -> -1 stays. The caller: 0 / 1 / 2 -> the corners, and unless opcode 0x40 / 0x41 (the target becomes the pick) one more G0 to
   the pick (+0x293e = 1); -1 -> the corners that were found, though they do not clear */
static int add_rapid_pts_o(Lr *r, P from, P *to, P o[3]) {
    P a = rem_org(r, from), b = rem_org(r, *to), o1 = { BIG, BIG }, o2 = { BIG, BIG }; int n = 0;
    r->picked = 0;
    int s = calc_rapid_pts4(r, a, b, &o1, &o2);
    if (bad(r)) return -1;
    o1 = add_org(r, o1); o2 = add_org(r, o2);
    if (s == -1) {
        P pick = *to, via = o2, end = *to, p;
        if (!not_big(r, via.x)) via = o1;
        if (!not_big(r, via.x)) via = from;
        LbEnt E; memset(&E, 0, sizeof E); E.type = 2; E.s[0] = E.e[0] = from.x; E.s[1] = E.e[1] = from.y;
        int k = tool_diff_lin_arc(r, 0, &E); if (bad(r)) return -1;
        while (k < 0 && s == -1) {
            int q = lr_ask(r, LATHE_ASK_CLEARANCE, "Tool Clearance Violation", "Rapid move violates tool clearance boundary!", via, end, &p);
            if (q == LATHE_ASK_QUIT) return -1;
            if (q != LATHE_ASK_SELECT) break;             /* Ignore Warning, or the pick given up */
            b = rem_org(r, p);
            P c1 = { BIG, BIG }, c2 = { BIG, BIG };
            s = calc_rapid_pts4(r, a, b, &c1, &c2); if (bad(r)) return -1;
            o1 = c1; o2 = c2;
            if (s == -1) {
                via = c2; if (!not_big(r, via.x)) via = c1;
                if (!not_big(r, via.x)) via = from;
                via = add_org(r, via); end = p; *to = via;
            } else if (s > 0) { o1 = add_org(r, c1); if (s > 1) o2 = add_org(r, c2); pick = p; }
        }
        if (s >= 0) {
            if ((uint16_t)(r->opcode - 0x40) > 1) {
                if (s > 0) o[n++] = o1;
                if (s > 1) o[n++] = o2;
                o[n++] = pick; r->picked = 1; return n;
            }
            *to = pick;
        } else {
            if (not_big(r, o1.x) && not_big(r, o1.y)) o[n++] = o1;
            if (not_big(r, o2.x) && not_big(r, o2.y)) o[n++] = o2;
            return n;
        }
    }
    if (s > 0) o[n++] = o1;
    if (s > 1) o[n++] = o2;
    return n;
}
static int write_home_pos_pts(Lr *r, int write, P *home, P *from, int *at_home) {
    int c1 = *at_home, s2 = 0, u4 = 0;
    r->npts = 0;
    if (!get_cur_boundaries(r) || r->op[0xb3c] == 0) return 1;
    P p58 = *from;
    r->f168 = (r->top == 0) + 0xc;
    if (c1 == 0) {
        s2 = calc_home_pos_pts(r, home, &p58); if (bad(r)) return 0;
        u4 = s2 != -1;
        if (s2 == -1) return 0;
    } else {
        int test = 1;
        do {
            int i3 = get_clear_init_point(r, &p58, test, at_home); if (bad(r)) return 0;
            test = 0;                                    /* the second time the question comes at once (param_2 = 0) */
            if (i3 != LATHE_ASK_SELECT) {
                if (i3 != LATHE_ASK_IGNORE) return 0;
                s2 = calc_home_pos_pts(r, home, &p58); if (bad(r)) return 0;
                if (s2 == -1) s2 = 0;
                u4 = 1; *at_home = s2 == 0;
                break;
            }
            s2 = calc_home_pos_pts(r, home, &p58); if (bad(r)) return 0;
            u4 = s2 != -1;
        } while (s2 == -1);
    }
    if (s2 > 0 && write) {
        int step = 1, k = 0;
        if (c1) { step = -1; k = r->npts - 1; }
        for (int i = 0; i < r->npts; i++, k += step) gr_lin(r, r->pts[k], c1 ? 0x1000 : 0x800);
        u4 = 1;
    }
    if (u4 == 0) return 0;
    if (c1 && *at_home == 0 && (uint16_t)(r->opcode - 0x40) > 1) {
        if (!write) { if (!push_pt(r, p58)) return 0; }
        else gr_lin(r, p58, 0x1000);
    }
    if (c1) *from = p58;
    return u4;
}

/* ---------------------------------------------------------------------------------------------------------------------------------
 * the op, the previous op, the components */

static int op_is_lathe(int c) { return (uint16_t)(c - 0x3c) < 0xd || (uint16_t)(c - 0xc9) < 0x24; }   /* op_is_lathe 0x1800c6060 */
/* op_is_lathe_misc_no_tool 0x1800c60b0 */
static int op_is_lathe_misc_no_tool(const uint8_t *op, int c) {
    if (c < 0xd6) return 0;
    if (c < 0xd8) return 1;
    if (c == 0xd8) return op[0x1224] == 0;
    return (unsigned)(c - 0xd9) < 3;
}
/* op_is_notool(c, 1) 0x1800c6c60 = op_is_oldnci 0x1800c6dd0 || op_is_solid_ctrl 0x1800c7000 || the no-tool opcode list. -1 = cannot tell
   (op_is_oldnci's op_is_msurf / op_is_chook tests are not read: an opcode outside its list) */
static int op_is_notool(int c) {
    static const int oldnci0[] = { 1, 2, 3, 4, 0x11, 0x12, 0x13, 0x15, 0x16, 0x18, 0x19, 0x1a, 0x1b, 0x1c, 0x1d, 0x30, 0x33, 0x34, 0x35, 0x37, 0x38, 0x39,
        0x3c, 0x3d, 0x3e, 0x3f, 0x40, 0x41, 0x42, 0x43, 0x44, 0x47, 0x48, 0x4a, 0x4b, 0x4c, 0x4d, 0x4e, 0x4f, 0x50, 0x51, 0x53, 100, 0x65, 0x66, 0x67, 0x68,
        0x69, 0x6a, 0x6c, 0x6e, 0x6f, 0x70, 0x82, 0x85, 0x86, 0x87, 0x88, 0x89, 0x8a, 0x8b, 0x96, 0x9a, 0xc9, 0xca, 0xce, 0xd0, 0xd2, 0xd3, 0xd4, 0xd6, 0xd7,
        0xd8, 0xd9, 0xda, 0xdb, 0xdc, 0xe0, 0xe1, 0xe6, 0xe7, 0xe8, 0xe9, 0xea, 0xeb, 0xec, 0x132 };
    static const int notool[] = { 0, 4, 0x11, 0x1e, 0x1f, 0x20, 0x21, 0x22, 0x23, 0x2f, 0x4a, 0x4b, 0x4c, 0x4d, 0x4e, 0x4f, 0x50, 0x51, 0x52, 0x53, 0x67,
        0x6c, 0x8b, 0x9a, 0xd6, 0xd7, 0xd9, 0xda, 0xdb, 0xe6, 0xe8, 0xe9, 0xea, 0xeb, 0xec };
    int inl = 0;
    for (size_t i = 0; i < sizeof oldnci0 / sizeof *oldnci0; i++) if (oldnci0[i] == c) inl = 1;
    if (!inl) return -1;
    if (c == 0x68 || (unsigned)(c - 0x88) < 3) return 1;
    for (size_t i = 0; i < sizeof notool / sizeof *notool; i++) if (notool[i] == c) return 1;
    return 0;
}

typedef struct { const McamFile *f; const Op **list; int nl; int idx; int32_t grp; } Ops;
static int cmp_seq(const void *a, const void *b) {
    const Op *x = *(const Op *const *)a, *y = *(const Op *const *)b;
    return x->seq != y->seq ? (x->seq < y->seq ? -1 : 1) : (x < y ? -1 : x > y);
}
static const uint8_t *opr(const Op *o) { return o->raw && o->raw_n >= 0x68 + 0x1400 ? o->raw + 0x68 : NULL; }

/* CLNciFmt::get_lhome_pos_sys 0x1800bf540 */
/* CLNciFmt::get_lhome_pos_sys 0x1800bf540 (formats/lathe_nci_records.md 4.4): op[0x868] 1 = world_to_view(op +0x870 as p_3d, view op +0x6d2),
   2 = the tool's GetHomePos (not ported), else CCNCMachine::GetToolChgPos + AddWCSOriginToPt3D(view op +0x6d0) */
static int home_pos3(Lr *r, const McamFile *f, int32_t grp, const uint8_t *op, double h[3]) {
    h[0] = rdd(op + 0x870); h[1] = rdd(op + 0x878); h[2] = rdd(op + 0x880);
    if (op[0x868] == 1) { if (rd16(op + 0x6d2) != 1) { refuse(r, "lathe rapids: home position in a view other than Top (world_to_view) NOT PORTED"); return 0; } return 1; }
    if (op[0x868] == 2) { refuse(r, "lathe rapids: the home position from the tool (LATHETOOLCLASS::GetHomePos) NOT PORTED"); return 0; }
    /* CCNCMachine::GetToolChgPos(machine, op, out, 2, NULL) (lathe_axis.c la_tool_chg_pos) + AddWCSOriginToPt3D (view op +0x6d0) */
    double o[3]; char e2[200];
    if (!la_tool_chg_pos(f, grp, rd32(op + 0x11bc), mcam_is_metric(f), o, e2, sizeof e2)) { char m2[300]; snprintf(m2, sizeof m2, "lathe rapids: GetToolChgPos: %s", e2); refuse(r, m2); return 0; }
    for (int k = 0; k < 3; k++) h[k] = o[k] + rdd(op + 0x6d0 + 0x50 + 8 * k);
    return 1;
}
static int home_pos(Lr *r, const McamFile *f, int32_t grp, const uint8_t *op, P *h) {
    double v[3]; if (!home_pos3(r, f, grp, op, v)) return 0;
    *h = (P){ v[0], v[1] };
    return 1;
}
/* CLNciFmt::get_lhome_pos_nci 0x1800bf4d0: wcs_to_lathe(get_lhome_pos_sys, A = op +0x6d0, B = op +0x570, false) = R_B (R_A^T p - B.origin)
   (formats/lathe_nci_records.md 1.1; the rows of A: op +0x6d8, of B: op +0x578, B's origin op +0x5c0) - the home of the lathe 1002 (+0x70) */
int lr_home_nci(const McamFile *f, int32_t grp, const uint8_t *op, double out[3], char *err, size_t errn) {
    Lr *r = calloc(1, sizeof *r); if (!r) { snprintf(err, errn, "out of memory"); return 0; }
    double p[3]; int ok = home_pos3(r, f, grp, op, p);
    if (!ok) snprintf(err, errn, "%s", r->err);
    free(r);
    if (!ok) return 0;
    double A[9], B[9], w[3];
    for (int k = 0; k < 9; k++) { A[k] = rdd(op + 0x6d8 + 8 * k); B[k] = rdd(op + 0x578 + 8 * k); }
    for (int c = 0; c < 3; c++) w[c] = A[c] * p[0] + A[3 + c] * p[1] + A[6 + c] * p[2] - rdd(op + 0x5c0 + 8 * c);
    for (int k = 0; k < 3; k++) out[k] = B[3 * k] * w[0] + B[3 * k + 1] * w[1] + B[3 * k + 2] * w[2];
    return 1;
}

/* FUN_1801140f0 0x1801140f0: the last point of op ID's stored NCI section (records 0 / 1 / 2 / 3 / 81 / 1000 .. 1002 / 902 / 200 / 201) */
static int prev_op_end_pt(Lr *r, const McamFile *f, const Op *po, P *pt) {
    const uint8_t *op = opr(po);
    if (!op) { refuse(r, "lathe rapids: the previous operation's record is missing"); return 0; }
    if (po->lf_raw) {                                          /* regenerated here (its NCI is not in the part yet): the last point of its moves */
        if (po->lf_nm < 1) { refuse(r, "lathe rapids: the previous operation has no toolpath"); return 0; }
        *pt = (P){ po->lf_end[0], po->lf_end[1] }; return 1; }
    if (op[0x94] != 0) { refuse(r, "lathe rapids: the previous operation's op +0x94 is set (FUN_1801140f0 reads nothing then; prev_nc_pt is left as it was: NOT DECODED)"); return 0; }
    if (rd16(op + 0x6d2) != 1) { refuse(r, "lathe rapids: the previous operation's view is not Top (world_to_view / lathe_to_XY) NOT PORTED"); return 0; }
    *pt = (P){ rdd(op + 0x870), rdd(op + 0x878) };            /* world_to_view(op +0x870, view op +0x6d2) */
    uint8_t *sec = NULL; size_t n = 0;
    int idx = (int)(po - f->ops);
    if (!mcam_op_nci_section(f, idx, &sec, &n)) { refuse(r, "lathe rapids: the previous operation has no stored NCI (FUN_1801140f0 reads the NCI file)"); return 0; }
    /* lathe_to_XY 0x1800ee240 = lathe_to_wcs 0x1800ee270 (param_5 false): view_to_world(p, tool plane op +0x570: p . rows) + the tool plane's
       origin (op +0x5c0), then world_to_view(view op +0x6d2: Top); the view's origin (op +0x720) is not read */
    double B[9], bo[3]; for (int k = 0; k < 9; k++) B[k] = rdd(op + 0x570 + 8 + 8 * k);
    for (int k = 0; k < 3; k++) bo[k] = rdd(op + 0x5c0 + 8 * k);
    #define LXY(X, Y, Z) ((P){ (X) * B[0] + (Y) * B[3] + (Z) * B[6] + bo[0], (X) * B[1] + (Y) * B[4] + (Z) * B[7] + bo[1] })
    size_t off = 0; int sos = 0, got = 0; double lead = 0; P fst = { 0, 0 };
    while (off + 2 <= n) {
        uint16_t sz = (uint16_t)(sec[off] | sec[off + 1] << 8);
        if (sz < 2 || off + 2 + sz > n) break;
        const uint8_t *q = sec + off + 2; int16_t g = rd16(q);
        uint8_t b[0x370]; memset(b, 0, sizeof b); memcpy(b, q, sz < sizeof b ? sz : sizeof b);
        off += 2u + sz;
        if (!sos) { if (g == -2) sos = 1; continue; }            /* bnci_read_sos */
        if (g == -3) break;
        if (g == 0x410) { free(sec); refuse(r, "lathe rapids: a 0x410 record in the previous operation's NCI (bnci_read_ignore_end) NOT PORTED"); return 0; }
        if (g == 0 || g == 1) { *pt = LXY(rdd(b + 0x20), rdd(b + 0x28), rdd(b + 0x30)); got = 1; }
        else if (g == 2 || g == 3) { *pt = LXY(rdd(b + 0x20), rdd(b + 0x30), rdd(b + 0x28)); got = 1; }   /* (X, Z, -Y): swapped as GetLastOpToolPt 0x18020a2b0 does (+0x20, +0x30, +0x28), the sign of Y as stored */
        else if (g == 0x51) { *pt = LXY(rdd(b + 0x88), rdd(b + 0x90), rdd(b + 0x98)); got = 1; }
        else if (g == 200) lead = rdd(b + 0x38);
        else if (g == 201) {                                      /* the thread cycle's return point: latheZ_to_wcsX 0x1800ee200 / latheX_to_wcsY 0x1800ee1c0 */
            double dz = rdd(b + 0x28) - rdd(b + 0x30), dx = rdd(b + 0x18) - rdd(b + 0x20);
            double u = rdd(b + 0x50) * (dz == 0 ? 0 : dz < 0 ? -1 : 1) + rdd(b + 0x28), v = lead * (dx == 0 ? 0 : dx < 0 ? -1 : 1) + rdd(b + 0x18);
            if (b[0x6a]) { double t = u; u = v; v = t; }          /* +0x6a == 0: Z from +0x28 / +0x50, X from +0x18 / the 200 record's +0x38; else the other way */
            *pt = (P){ LXY(0, 0, u).x, LXY(v, 0, 0).y }; got = 1;
        }
        else if (g == 0x386) { *pt = (P){ rdd(b + 0x28) + fst.x - rdd(b + 0x20), fst.y }; got = 1; }
        else if ((unsigned)(g - 1000) <= 2) { *pt = (P){ rdd(op + 0x870), rdd(op + 0x878) }; fst = LXY(rdd(b + 0x58), rdd(b + 0x60), rdd(b + 0x68)); got = 1; }
    }
    #undef LXY
    free(sec);
    if (!sos) { refuse(r, "lathe rapids: the previous operation's NCI section has no start record"); return 0; }
    (void)got;
    return 1;
}

/* LATHEPROJECTCLASS::GetPrvOpBdrys 0x18010dc40 -> GetPrvOpBdrysOpIdn 0x18010deb0 -> GetComponentsFromDb 0x18010d120 */
static const struct McLbdry *lbdry_by_id(const McamFile *f, int32_t idn) {
    for (int i = 0; i < f->nlbdry; i++) if (f->lbdry[i].idn == idn) return &f->lbdry[i];
    return NULL;
}
/* OWN: GetComponentsFromDb(op, 0) itself (the op's own after-operation boundaries), else GetPrvOpBdrys */
static int load_components(Lr *r, const McamFile *f, const Ops *L, int32_t grp_comp[6], int own) {
    /* the active lathe group's ops from the last to the first: after the op itself, the first with lathe boundaries
       (OpHasLatheBoundaries 0x18010f890: op +0xb40 / +0xb44); a Stock Model op with lathe stock (0x8b) is refused */
    int passed = L->idx >= L->nl; const uint8_t *src = NULL;   /* (a new op, idx = nl: every op of the list is before it) */
    for (int i = L->nl - 1; i >= 0 && !src; i--) {
        const Op *o = L->list[i]; const uint8_t *op = opr(o);
        if (i == L->idx) { passed = 1; continue; }
        if (op && la_machine_group_of(f, rd32(op + 0x28c)) != L->grp) continue;   /* GetOpsInGroup(active lathe group, 1) */
        if (!passed || !op) continue;
        if (o->opcode == 0x8b) { refuse(r, "lathe rapids: a Stock Model op before the op (IsStockModelOpWithLatheStock) NOT PORTED"); return 0; }
        if (rd32(op + 0xb40) || rd32(op + 0xb44)) src = op;
    }
    if (own) src = opr(L->list[L->idx]);
    int32_t id[6];
    if (src) { id[0] = rd32(src + 0xb40); id[1] = rd32(src + 0xb44); id[2] = rd32(src + 0xb48); id[3] = rd32(src + 0xb4c); id[4] = rd32(src + 0xb50); id[5] = rd32(src + 0xb84); }
    else memcpy(id, grp_comp, sizeof id);
    static const uint8_t mir[6] = { 1, 3, 5, 7, 9, 11 };       /* local_60 "\x01\x03\x05\a\t\v" */
    for (int k = 0; k < 6; k++) {
        if (!id[k]) continue;
        const struct McLbdry *b = lbdry_by_id(f, id[k]);
        if (!b) continue;                                       /* get_lbdry_ent fails -> the id is cleared */
        int c = bCompBdrys[k];
        lb_get_from_lbdry(&r->bc, c, b->rec, b->n);
        lb_endpts_ok(&r->bc, c, 0);
        lb_start_bdry_at_xy_limit(&r->bc, c, 0, 1);
        lb_mirror(&r->bc, c, mir[k], 0);
        lb_scale(&r->bc, c, c + 0x1b, 1.0 / S(r));
        lb_mirror(&r->bc, c + 0x1b, mir[k] + 0x1b, 0);
        if (!lb_valid(&r->bc, c)) { lb_invalidate(&r->bc, mir[k]); lb_invalidate(&r->bc, c + 0x1b); lb_invalidate(&r->bc, mir[k] + 0x1b); }
        else { lb_validate(&r->bc, mir[k]); lb_validate(&r->bc, c + 0x1b); lb_validate(&r->bc, mir[k] + 0x1b); }
        if (bad(r)) return 0;
    }
    return 1;
}

/* the hooks LATHETOOLCLASS::MakeEntList needs (lathe_toolgeo.h): BOUNDARYCLASS's free functions on the class in use */
static LbClass *g_lr_bc;
static char hook_outer(int16_t orient, LbEnt **e, int32_t *n) { return lb_find_outer_boundary(g_lr_bc, orient, e, n); }
static LbEnt *hook_qarcs(const LbEnt *e, int32_t *n) { return lb_quadrant_bdry_arcs(g_lr_bc, e, n); }

/* ---------------------------------------------------------------------------------------------------------------------------------
 * the stock cut while the op is written (user decision Q-LR1): CLNciFmt::update_boundaries_linear 0x1800c14d0 / update_boundaries_arc
 * 0x1800c1280 after every gr_lin_move / arc record -> TOOLPATHOPCLASS::ToolDiffRapid 0x1801e0bf0 / ToolDiffLin 0x1801e0300 / ToolDiffArc
 * 0x1801e0220 -> ToolDiffLinArc 0x1801e03a0 (l.340363-340680). update_lbdrys_for_op = op[0xb3c] (mccore's regeneration FUN_1801047d0,
 * decomp/xformop/xform_assoc.c l.25249: param_1 + 0xbcc with the op at param_1 + 0x90); 0 -> ToolDiffLinArc returns -1 at once (and
 * GetCurOpBdrys loads the op's own boundaries - not ported: refused). Return: -2 nothing met, -1 only the stock being cut, >= 0 the
 * component the tool crashes into (PostToolCrashPrompt: crash() below). */

/* TOOLPATHOPCLASS::SetCutoffState 0x1801df290 (gr_lin_move / gr_arc_move before the update) */
static void set_cutoff_state(Lr *r, int gcode) {
    r->f242 = 1;
    if (gcode == 0) return;
    switch (r->opcode) {
    case 0x3d: case 0x3e: case 0x43: case 0x44: case 0xdd: r->f242 = r->op[0xb80]; return;
    case 0x42: {                               /* the spindle op +0x541 0 with a left hand tool, 1 with another: 0 (LATHETOOLCLASS::LHTool 0x180150bf0: Orient(0, 1, 0) 2, 3, 6, 7) */
        int lh = r->orient == 2 || r->orient == 3 || r->orient == 6 || r->orient == 7, sp = r->op[0x541];
        if ((sp == 0 && lh) || (sp == 1 && !lh)) r->f242 = 0;
        return; }
    default: return;
    }
}
/* ToolDiffLinArc 0x1801e03a0: E = the move (type 2 line: s, e; type 4 arc), in world units with the WCS origin */
static int tool_diff_lin_arc(Lr *r, int gcode, LbEnt *E) {
    uint32_t l98[12]; uint32_t u19 = 0xfffffffeu;
    for (int k = 0; k < 12; k++) l98[k] = (uint32_t)k;                    /* bCompBdrys2 */
    if (gcode != 0) {
        int b20 = -1;
        if (r->spindle == 0) {
            l98[0] = l98[1] = 0xffffffffu;
            if (r->f242 == 2) l98[2] = l98[3] = 0xffffffffu;
            int ot = optype(r, 0); if (bad(r)) return -2;
            if (ot == 1 && r->ttype != 4) { int16_t ys = ystat(r, 0); b20 = ((r->top == 0 || ys != 1) && (r->top != 0 || ys != -1)) ? 0 : 1; }
        } else {
            l98[2] = l98[3] = 0xffffffffu;
            if (r->f242 == 2) l98[0] = l98[1] = 0xffffffffu;
            int ot = optype(r, 0); if (bad(r)) return -2;
            if (ot == 1 && r->ttype != 4) { int16_t ys = ystat(r, 2); b20 = ((r->top == 0 || ys != 1) && (r->top != 0 || ys != -1)) ? 2 : 3; }
        }
        if (b20 >= 0) l98[b20] = (uint32_t)b20;
    }
    P f0 = rem_org(r, (P){ E->s[0], E->s[1] }), e0 = rem_org(r, (P){ E->e[0], E->e[1] }), c0 = { 0, 0 };
    if (gcode > 1) c0 = rem_org(r, (P){ E->c[0], E->c[1] });
    double s5 = S(r);
    double vx = f0.x * s5, vy = f0.y * s5;
    xlate(r, (r->top == 0) + 0xc, 0x12, vx, vy);
    if (gcode < 2) {
        double dx = e0.x - f0.x, dy = e0.y - f0.y;
        double d6 = (r->tol * 0.1) / S(r);
        if (fabs(dx - 0.0) <= fabs(d6) && fabs(d6) != fabs(dx - 0.0)) dx = 0.0;
        if (fabs(dy - 0.0) <= fabs(d6) && fabs(d6) != fabs(dy - 0.0)) dy = 0.0;
        double s = S(r);
        stretch(r, 0x12, 0x13, dx * s, dy * s);
    } else {
        double s = S(r);
        E->s[0] = f0.x * s; E->s[1] = f0.y * s; E->s[2] = 0.0;
        s = S(r); E->e[0] = e0.x * s; E->e[1] = e0.y * s; E->e[2] = 0.0;
        s = S(r); E->c[0] = c0.x * s; E->c[1] = c0.y * s; E->c[2] = 0.0;
        s = S(r); E->r = s * E->r;
        lb_arc_stretch(&r->bc, 0x12, 0x13, E, 1);
    }
    lb_copy_geo(&r->bc, 0x13, 0x14);
    if (bad(r)) return -2;
    for (int k = 0; k < 12; k += 2) {
        if (!lb_polygon_defined(&r->bc, k)) continue;
        int16_t ys = ystat(r, k);
        int b10, b14;
        if ((r->top == 0 || ys != 1) && (r->top != 0 || ys != -1)) { b10 = k + 1; b14 = k; } else { b14 = k + 1; b10 = k; }
        if (b10 > 0xb) b10 = 0xb;
        if (b14 > 0xb) b14 = 0xb;
        int c2 = b10, c3 = b14;                                         /* bCompBdrys2[b10] / [b14] */
        int mine = r->spindle == 0 ? ((r->f242 == 0 && c2 < 2) || (r->f242 == 2 && (unsigned)(c2 - 2) < 2))
                                   : ((r->f242 == 0 && (unsigned)(c2 - 2) < 2) || (r->f242 == 2 && c2 < 2));
        if (mine) {
            r->bc.cur_op_541 = r->spindle == 0 ? 1 : 0;                 /* cur_op +0x541 swapped around the call */
            lb_start_bdry_at_xy_limit(&r->bc, c2, 0, 1);
            r->bc.cur_op_541 = r->spindle == 0 ? 0 : 1;
        } else if (c2 < 4) {
            int ot = optype(r, 0); if (bad(r)) return -2;
            lb_start_bdry_at_xy_limit(&r->bc, c2, (char)ot, r->op[0x540]);
        }
        lb_diff_b1b2(&r->bc, c2, 0x13);
        lb_copy_geo(&r->bc, 0x14, 0x13);
        int b8;
        if (lb_b2_cut_b1(&r->bc) == 0) b8 = 0;
        else {
            if ((uint32_t)c2 == l98[b10]) { if (u19 > 0x7fffffffu) { u19 = (uint32_t)c2; } }
            else if (u19 > 0x7fffffffu) u19 = 0xffffffffu;
            b8 = 1;
        }
        lb_mirror(&r->bc, c2, c3, 0);
        lb_diff_b1b2(&r->bc, c3, 0x13);
        if (mine) {
            if (r->spindle == 0) { lb_start_bdry_at_xy_limit(&r->bc, 0, 0, 1); lb_start_bdry_at_xy_limit(&r->bc, 1, 0, 1); }
            else { lb_start_bdry_at_xy_limit(&r->bc, 2, 0, 1); lb_start_bdry_at_xy_limit(&r->bc, 3, 0, 1); }
        }
        if (lb_b2_cut_b1(&r->bc) == 0) { if (!b8) { if (bad(r)) return -2; continue; } }
        else {
            if ((uint32_t)c3 == l98[b14]) { if (u19 > 0x7fffffffu) u19 = (uint32_t)c3; }
            else if (u19 > 0x7fffffffu) u19 = 0xffffffffu;
            lb_mirror(&r->bc, c3, c2, 0);
        }
        lb_scale(&r->bc, c2, c2 + 0x1b, 1.0 / S(r));
        lb_mirror(&r->bc, c2 + 0x1b, c3 + 0x1b, 0);
        if (bad(r)) return -2;
    }
    r->f242 = 1;
    return (int)u19;
}
/* TOOLPATHOPCLASS::ToolTouchesComponent 0x1801e0d60 */
static int tool_touches_component(Lr *r, P p) {
    P q = rem_org(r, p); double s = S(r);
    xlate(r, (r->top == 0) + 0xc, 0x12, q.x * s, s * q.y);
    for (int u = 0; u < 10; u++) if (lb_b2_touches_b1(&r->bc, 0x12, u)) return u;
    return -2;
}
/* ---- the questions (lathe_rapid.h LatheAsk) */
int (*lathe_ask_fn)(LatheAsk *q); __thread int lathe_quit;
typedef struct { double (*s)[4]; int n, cap; } Segs;
static void seg_add(Segs *g, double x0, double y0, double x1, double y1) {
    if (g->n == g->cap) { g->cap = g->cap ? 2 * g->cap : 64; g->s = realloc(g->s, sizeof *g->s * (size_t)g->cap); }
    double *q = g->s[g->n++]; q[0] = x0; q[1] = y0; q[2] = x1; q[3] = y1;
}
static void seg_poly(Lr *r, Segs *g, int k, double dx, double dy) {   /* polygon K / MathScale, moved: arcs as chords (ours: for the picture only) */
    double u = 1.0 / S(r);
    for (int i = 0; i < r->bc.p[k].n; i++) {
        const LbEnt *e = &r->bc.p[k].e[i];
        if (e->type == 2) { seg_add(g, e->s[0] * u + dx, e->s[1] * u + dy, e->e[0] * u + dx, e->e[1] * u + dy); continue; }
        int n = 2 + (int)(fabs(e->sw) / 0.2); double x = e->s[0], y = e->s[1];
        for (int j = 1; j <= n; j++) { double t = e->sa + e->sw * j / n, X = e->c[0] + e->r * cos(t), Y = e->c[1] + e->r * sin(t);
            seg_add(g, x * u + dx, y * u + dy, X * u + dx, Y * u + dy); x = X; y = Y; }
    }
}
/* SWEPT: polygon 0x13, what the move sweeps (FUN_18000b8e0 draws it and the tool at both points) */
static int lr_ask(Lr *r, int kind, const char *cap, const char *text, P from, P to, P *pick) {
    LatheAsk q; memset(&q, 0, sizeof q); Segs g = { 0 };
    if (r->quiet && kind != LATHE_ASK_CLEARANCE) return 1;
    q.kind = kind; q.caption = cap; q.text = text; q.from[0] = from.x; q.from[1] = from.y; q.to[0] = to.x; q.to[1] = to.y;
    int a = kind == LATHE_ASK_CLEARANCE ? LATHE_ASK_QUIT : 1;   /* the testing system's answers */
    if (lathe_ask_fn) {
        int t = (r->top == 0) + 0xc; P f = rem_org(r, from), e = rem_org(r, to), o = add_org(r, (P){ 0, 0 });
        if (kind != LATHE_ASK_CLEARANCE || from.x != to.x || from.y != to.y) seg_poly(r, &g, t, e.x + o.x, e.y + o.y);
        if (kind != LATHE_ASK_CLEARANCE || from.x == to.x) seg_poly(r, &g, t, f.x + o.x, f.y + o.y);
        if (kind == LATHE_ASK_COLLISION || kind == LATHE_ASK_WARNING) seg_poly(r, &g, 0x13, o.x, o.y);
        q.seg = (const double (*)[4])g.s; q.nseg = g.n;
        a = lathe_ask_fn(&q);
    }
    free(g.s);
    if (kind == LATHE_ASK_WARNING) a = 0;
    if ((kind != LATHE_ASK_CLEARANCE && kind != LATHE_ASK_NOTE && !a) || (kind == LATHE_ASK_CLEARANCE && a == LATHE_ASK_QUIT)) {
        lathe_quit = kind;
        char m[300]; snprintf(m, sizeof m, "stopped: %s", text); for (char *c = m; *c; c++) if (*c == '\n') *c = ' ';
        refuse(r, m);
    }
    if (pick) *pick = (P){ q.pick[0], q.pick[1] };
    return a;
}
/* TOOLPATHOPCLASS::PostToolCrashPrompt 0x1801ddd60 (K = the component polygon the move A -> B cuts): the stock of the other spindle (polygon 0 / 1 with op
   +0x541 = 1, 2 / 3 with op +0x541 = 0) -> PostToolCrashWarning 0x1801ddee0, returns 0; else FUN_18000b8e0's question with the component's text
   (0x1801ddec4: 0x2bd stocks, 0x2be chucks, 0x2bf tailstock, 0x2c0 steady rest): OK goes on (the record is written, the stock stays as cut), Cancel stops
   the toolpath. this +0x251 ("repositioned" texts 697 .. 700) is never set in the decompiled code: not ported */
static void crash(Lr *r, int k, int gcode, P a, P b) {
    static const char *const txt[6] = { "Tool collision with stock! Continue writing toolpath?", "Tool collision with stock! Continue writing toolpath?",
        "Tool collision with chuck! Continue writing toolpath?", "Tool collision with chuck! Continue writing toolpath?",
        "Tool collision with tailstock! Continue writing toolpath?", "Tool collision with steady rest! Continue writing toolpath?" };   /* mclatheres 701 .. 704 */
    int u = k / 2;
    if (!r->ncrash++) { r->crash_k = k; r->crash_g = gcode; r->crash_p = b; }
    if (u > 5) return;
    if (u == 0 && r->op[0x541] == 1) lr_ask(r, LATHE_ASK_WARNING, "Warning", "Tool collision with stock in the left spindle. This tool is programmed to cut stock in the right spindle.\nChange the axis combination and regenerate the toolpath.", a, b, NULL);   /* 737 */
    else if (u == 1 && r->op[0x541] == 0) lr_ask(r, LATHE_ASK_WARNING, "Warning", "Tool collision with stock in the right spindle. This tool is programmed to cut stock in the left spindle.\nChange the axis combination and regenerate the toolpath.", a, b, NULL);   /* 738 */
    else lr_ask(r, LATHE_ASK_COLLISION, "Tool Collision", txt[u], a, b, NULL);
}
static void crash_debug(Lr *r, int k, int gcode, P a, P b) {              /* ours (debug) */
    if (!getenv("LATHE_RAPID_DEBUG")) return;
    fprintf(stderr, "crash: G%d (%.6f %.6f) -> (%.6f %.6f) component %d, top %d spindle %d f242 %d\n", gcode, a.x, a.y, b.x, b.y, k, r->top, r->spindle, r->f242);
    if (getenv("LATHE_RAPID_DEBUG")[0] != '5') return;
    const LbPoly *t = &r->bc.p[0x13]; int ks[3] = { k, k ^ 1, 0x13 };
    for (int q = 0; q < 3; q++) for (int i = 0; i < r->bc.p[ks[q]].n; i++) { const LbEnt *e = &r->bc.p[ks[q]].e[i];
        if (fmin(e->s[0], e->e[0]) <= t->maxx + 10 && fmax(e->s[0], e->e[0]) >= t->minx - 10 && fmin(e->s[1], e->e[1]) <= t->maxy + 10 && fmax(e->s[1], e->e[1]) >= t->miny - 1000)
            fprintf(stderr, "  poly %#x %d t%d (%.6f %.6f)-(%.6f %.6f)\n", ks[q], i, e->type, e->s[0], e->s[1], e->e[0], e->e[1]); }
}
/* CLNciFmt::update_boundaries_linear 0x1800c14d0 (GCODE 0 rapid, 1 feed; A = prev_nc_pt, B = the new point: ApplyToolShiftToLinMove with the
   shift vector lwr_sof resets, ResetToolShiftVector) */
static void update_boundaries_linear(Lr *r, int gcode, P a, P b) {
    if (a.x == NOPT || a.y == NOPT) return;
    if (!r->comps || r->op[0xb3c] == 0) return;
    set_cutoff_state(r, gcode); if (bad(r)) return;
    P p = a;
    if (gcode == 0) {
        double c = r->metric ? 0.05 : 0.002;                            /* 0x3fa999999999999a / 0x3f60624dd2f1a9fc */
        double dx = b.x - a.x, dy = b.y - a.y, d = sqrt(dx * dx + dy * dy);
        if (d < c || d == c) return;
        d = c / d; p = (P){ a.x + dx * d, a.y + dy * d };
    }
    LbEnt E; memset(&E, 0, sizeof E); E.type = 2;                       /* ToolDiffLin: memset 0x78, type 2, V2ToV3 */
    E.s[0] = p.x; E.s[1] = p.y; E.e[0] = b.x; E.e[1] = b.y;
    int k = tool_diff_lin_arc(r, gcode == 0 ? 0 : 1, &E);
    if (bad(r)) return;
    if (gcode == 0 && (uint32_t)k > 0x7fffffffu && r->f250) k = tool_touches_component(r, b);   /* ToolDiffRapid */
    if (bad(r)) return;
    if (k >= 0) { crash_debug(r, k, gcode, p, b); crash(r, k, gcode, a, b); }
}
/* CLNciFmt::update_boundaries_arc 0x1800c1280 -> ToolDiffArc 0x1801e0220 (GCODE 2 CW / 3 CCW) */
static void update_boundaries_arc(Lr *r, int gcode, P a, P b, P c) {
    if (a.x == NOPT || a.y == NOPT) return;
    if (!r->comps || r->op[0xb3c] == 0) return;
    set_cutoff_state(r, gcode); if (bad(r)) return;
    double pa[2] = { a.x, a.y }, pb[2] = { b.x, b.y }, pc[2] = { c.x, c.y };
    LbEnt E;
    if (!lb_pts_to_arc_ent(&r->bc, pa, pb, pc, gcode == 2, &E)) return;  /* ToolDiffArc -2 */
    int k = tool_diff_lin_arc(r, gcode, &E);
    if (bad(r)) return;
    if (k >= 0) crash(r, k, gcode, a, b);
}

/* ---------------------------------------------------------------------------------------------------------------------------------
 * lathe_rapid_apply */
/* the moves' frame: the generators hand over NCI-frame moves (x = lathe Z, y = lathe X: XY_to_lathe with the op's tool plane, rows op +0x570
   +8 .. ; lathe_groove.c's last step), while CLNciFmt's add_rapid_from_prev_pt / update_boundaries_* / SendLToolHome work on prev_nc_pt, a
   view-frame point (the NCI writer turns each record by XY_to_lathe). For the measured upper-turret plane (rows (0,1,0) (0,0,1) (1,0,0)) both
   frames agree; a lower-turret plane (row 1 = (0,-1,0): lathe X = -view y, TUTORIAL #1 op 4) does not. NCI = M view with M = ((B6 B7) (B0 B1));
   M a signed permutation (else refused), so view = M^T NCI. DIR 0: NCI -> view, 1: view -> NCI. (2026-12-02: found when the grooving tool's
   outline made the component tests reachable - the tool at the NCI point +1.275 met the stock, at the view point -1.275 it does not.) */
static int lr_plane(const uint8_t *op, double M[4]) {
    double B[9]; for (int k = 0; k < 9; k++) B[k] = rdd(op + 0x570 + 8 + 8 * k);
    M[0] = B[6]; M[1] = B[7]; M[2] = B[0]; M[3] = B[1];
    if (B[3] != 0 || B[4] != 0 || fabs(B[5]) != 1 || B[2] != 0 || B[8] != 0) return 0;
    for (int k = 0; k < 4; k++) if (M[k] != 0 && fabs(M[k]) != 1) return 0;
    return fabs(M[0] * M[3] - M[1] * M[2]) == 1;
}
static void lr_frame(const double M[4], LfinMove *m, int n, int dir) {
    int flip = M[0] * M[3] - M[1] * M[2] < 0;
    for (int i = 0; i < n; i++) {
        double x = m[i].x, y = m[i].y, cx = m[i].cx, cy = m[i].cy;
        if (dir == 0) { m[i].x = M[0] * x + M[2] * y; m[i].y = M[1] * x + M[3] * y; m[i].cx = M[0] * cx + M[2] * cy; m[i].cy = M[1] * cx + M[3] * cy; }
        else { m[i].x = M[0] * x + M[1] * y; m[i].y = M[2] * x + M[3] * y; m[i].cx = M[0] * cx + M[1] * cy; m[i].cy = M[2] * cx + M[3] * cy; }
        if (m[i].arc && flip) m[i].cw = !m[i].cw;
    }
}
static int lathe_rapid_apply_view(const McamFile *f, const Op *fo, const uint8_t *rec, uint32_t n, LfinMove **m, int *nm, char *err, size_t errn);
/* FixClearanceCFlags 0x209b40 -> CTpLatheClearance::FixClearanceCFlags 0x180209bf0 (decomp/mclathe_all.c l.367157), run on every lathe op right
   after it is made (mccore FUN_180103fb0, decomp/mccore_filter.c l.3710: op_is_lathe -> AddToolInspectionComment -> FixClearanceCFlags) - so
   before any clearance pass (AdjustLatheClearanceMoves runs later, at Backplot / post: its approach / retract runs keep their own flags; tien.mcam
   op 15: the generation's G0 after the 0x200 corner gets 0x400 here, the pass then takes the corner out). Not for opcodes 0x3f..0x41 / 0x43.
   From the record after the first tool point (GetFirstOpToolPt 0x18020a030: the first 0..3 record; every move here is one) up to, not
   including, the last (GetLastOpToolPt 0x18020a2b0): each G0 whose flag word is 0 or has 0x200 / 0x1000 / 0x800 loses those three bits and
   gains 0x400. (Was applied by the NCI writer, after the pass.) */
void lathe_fix_clearance_cflags(LfinMove *m, int nm, int opcode) {
    if (nm < 2 || (opcode >= 0x3f && opcode <= 0x41) || opcode == 0x43) return;
    for (int i = 1; i < nm - 1; i++) {
        int16_t ctf = (int16_t)m[i].ctf;
        if (m[i].rapid && !m[i].arc && (ctf == 0 || (ctf & 0x1a00))) m[i].ctf = (int16_t)((ctf & ~0x1a00) | 0x400);
    }
}
int lathe_rapid_apply(const McamFile *f, const Op *fo, const uint8_t *rec, uint32_t n, LfinMove **m, int *nm, char *err, size_t errn) {
    double M[4];
    if (n < 0x2938 || *nm < 1) { snprintf(err, errn, "lathe rapids: no moves / short record"); return 0; }
    if (!lr_plane(rec + 0x68, M)) { snprintf(err, errn, "lathe rapids: the op's tool plane is not a lathe plane with signed unit axes (XY_to_lathe / lathe_to_XY for it NOT PORTED)"); return 0; }
    lr_frame(M, *m, *nm, 0);
    int rc = lathe_rapid_apply_view(f, fo, rec, n, m, nm, err, errn);
    lr_frame(M, *m, *nm, 1);
    return rc;
}
/* GetXlateVector for ltg_make: lathe_tool.c lt_tool_xlate_vector on the op's tool */
typedef struct { const uint8_t *b; uint32_t n; const LtCtx *cx; } LrX;
static int lr_xlate(void *ctx, double v[2], char *err, size_t errn) { const LrX *x = ctx; return lt_tool_xlate_vector(x->b, x->n, x->cx, v, err, errn); }
/* the op's tool outline (polygons 0xc / 0xd and the clearance ones) and what the engines read of the tool, in R: MakeLToolGeo 0x1801c1400 / CheckToolChange's
   MakeGeo + DefineToolBoundary. 0 = refused (ERR) */
static int lr_tool(Lr *r, const McamFile *f, const struct McGrpLathe *g, const uint8_t *op, uint32_t n, char *err, size_t errn) {
    int metric = r->metric;
    /* the op's tool (user decision Q-LR4, decoded 2026-11-28): MakeLToolGeo -> LATHETOOLCLASS::SetInfo(NULL, op +0x544) ->
       GetInternalToolSystem() vtable +0x20 = ToolSystem FUN_180a9b440 (mccore, vftable 0x180e600b8; decomp/mccore_toolsys_get.c):
       vtable +0x210 = FUN_180a9b8a0 (decomp/mccore_toolsys_id.c) -> the part's tool manager (vtable +0x1c8) TlMgr::LatheIDBySlot
       0x1807427d0 (decomp/mccore_tlmgr_slot.c): the first of GetLatheTools whose TlObject::GetSlot equals the slot -> its TlID (none:
       the null id); FUN_180a93840 finds that id in the tool map and takes it only when it is a TlToolLathe (RTTI cast), copying its
       LATHETOOL. The part's lathe tools are its LTL records, slot = LATHETOOL +0 (lathe_tool.h LtInfo.slot) */
    const struct McLtl *tl = NULL;
    for (int i = 0; i < f->nltl; i++) if (f->ltl[i].n >= 4 && rd32(f->ltl[i].body) == rd32(op + 0x544)) { tl = &f->ltl[i]; break; }
    if (!tl) { snprintf(err, errn, "the op's tool (slot %d) is not in the part", rd32(op + 0x544)); return 0; }
    double grp2[2] = { 0, 0 }; memcpy(&grp2[0], g->g1698, 8); memcpy(&grp2[1], g->g16a0, 8);
    LtgIn in; memset(&in, 0, sizeof in);
    in.body = tl->body; in.body_n = tl->n; if (tl->n > 0x1f0 && (tl->body[0x1f0] == 4 || tl->body[0x1f0] == 1)) in.more = 1;   /* a drill (MakeDrillingToolGeo), a threading tool (THDINSERTCLASS::MakeGeo): millturn ops 3 / 14 leave the stored stock */
    in.op = op; in.op_n = n - 0x68;
    { char e3[200]; int b = 0;      /* Cnc::Tool::TurningOpUsesBAxis 0x1801780f0 (lathe_axis.c la_combo_b_axis) */
      if (!la_combo_b_axis(f, g->id, rd32(op + 0x11bc), &b, e3, sizeof e3)) { snprintf(err, errn, "TurningOpUsesBAxis: %s", e3); return 0; }
      in.b_axis = b; }
    in.group = grp2; in.metric = metric; in.tol = r->tol;
    /* user decision Q-LR2: lathe_cfg_holder_color / lathe_cfg_insert_down_color / lathe_cfg_insert_up_color = config items 5014 / 5016 /
       5018 (0x1396 / 0x1398 / 0x139a: mccore FUN_1801d3400's FUN_1801d0d20 calls, decomp/mccore_sldchain_misc.c l.25-27), read from the
       configuration the app loads (mcam_saveops.c mcam_config_value: mcamxm.config for a metric part, mcamx.config inch). An item that is
       missing keeps Mastercam's default from mccore FUN_1803ba970 (decomp/xform/mccore_xf_colors_join.c l.432-434): 't' = 116,
       0x8a = 138, 0xe = 14 */
    { static const int key[3] = { 5014, 5016, 5018 }, dflt[3] = { 116, 138, 14 }; int v[3];
      for (int k = 0; k < 3; k++) { char b[64]; mcam_config_value(metric, key[k], b, sizeof b); char *e = NULL; long x = strtol(b, &e, 10);
          v[k] = (b[0] && e && e != b && x >= 0 && x <= 255) ? (int)x : dflt[k]; }
      in.holder_color = (uint8_t)v[0]; in.insert_down_color = (uint8_t)v[1]; in.insert_up_color = (uint8_t)v[2]; }
    g_lr_bc = &r->bc; in.find_outer_boundary = hook_outer; in.quadrant_bdry_arcs = hook_qarcs;
    /* the tool context of lathe_tool.c (SetOpAngles from the op: la_lt_ctx_angles, as CLtlPgCmn::GetToolProperty) for ModifyToolOrientAutomatic
       and GetXlateVector */
    LtCtx lcx; memset(&lcx, 0, sizeof lcx); lcx.metric = metric; lcx.tol = r->tol; lcx.op_flip = op[0x2b3]; lcx.op_axis_combo = rd32(op + 0x11bc);
    { char e4[200]; if (!la_lt_ctx_angles(f, g->id, op, tl->body, tl->n, &lcx, e4, sizeof e4)) { snprintf(err, errn, "the tool context: %s", e4); return 0; } }
    LrX xc = { tl->body, tl->n, &lcx };
    in.have_ctx = 1; in.auto_grp = lcx.auto_grp; in.xlate = lr_xlate; in.xctx = &xc;
    LtgTool t; memset(&t, 0, sizeof t);
    int okt = ltg_make(&in, &t);
    if (!okt) { snprintf(err, errn, "the tool outline: %s", t.err); ltg_free(&t); return 0; }
    if (!ltg_define_boundary(&r->bc, &t) || r->bc.not_ported) { snprintf(err, errn, "DefineToolBoundary failed%s%s", r->bc.not_ported ? ": " : "", r->bc.not_ported ? r->bc.not_ported : ""); ltg_free(&t); return 0; }
    r->top = t.top; r->orient = t.orient; r->b78 = t.clear1; r->b80 = t.clear2; r->ttype = t.type; ltg_free(&t);
    r->idtool = 0; if (r->opcode == 0x3f && !lt_id_tool(tl->body, tl->n, &lcx, 1, &r->idtool)) { snprintf(err, errn, "lathe rapids: LATHETOOLCLASS::IDTool of the tool"); return 0; }
    return 1;
}
/* the op, the components (OWN: the op's own after-operation boundaries, else the previous op's: load_components), the tool outline and its
   clearances in R; the op list in *LO (its .list to be freed). 0 = refused (ERR) */
static int lr_open(Lr *r, const McamFile *f, const Op *fo, const uint8_t *rec, uint32_t n, int own, Ops *LO, const struct McGrpLathe **go, char *err, size_t errn) {
    int rc = 0; Ops L = { f, NULL, 0, -1, 0 };
    const uint8_t *op = rec + 0x68;
    r->op = op; r->opcode = rd16(op + 4);
    int metric = mcam_is_metric(f); r->metric = metric;
    r->tol = mc_systol_units(metric)->tol;
    /* TOOLPATHOPCLASS ctor 0x1801d7380 / InitTolerances 0x1801dd700 */
    r->t1b8 = metric ? 0.001 : 1e-4; r->t160 = metric ? 0.05 : 0.002; r->f250 = 1; r->f242 = 1;
    if (rd16(op + 0x6d2) != 1) { snprintf(err, errn, "lathe rapids: the op's view is not Top (RemoveWCSOriginFromPt / world_to_view NOT PORTED)"); goto done; }
    r->org = (P){ rdd(op + 0x6d0 + 0x50), rdd(op + 0x6d0 + 0x58) };   /* world_to_view(origin, Top) = origin */
    r->x4 = 0;   /* LATHEPROJECTCLASS::InitClassPtrs 0x18010e710: registry ...\\Configurations\\Variables\\Toolpaths "Use X4 lathe tool collision method";
                    the key is absent from the user's hive (NTUSER.DAT, read 2026-11-28): GetDWordValue fails -> 0 */
    { const McSysTol *st = mc_systol_units(metric);
      lb_init(&r->bc, metric, r->tol, st->curve_chord_dev);
      r->bc.nc_tol = st->nc_tol; r->bc.min_arc_length = st->min_arc_length;   /* mccore nc_tol / min_arc_length (config 1008 / 1003) */
      r->bc.cur_op_541 = op[0x541];                                             /* cur_op +0x541 */
      r->bc.wcs_x = 0; r->bc.wcs_y = 0; }                                        /* BOUNDARYCLASS +0x1340 / +0x1348: InitData's 0 */
    /* the active lathe machine group (lathe_stock.c lathe_active_group: GetActiveLatheGroup 0x1801c4000, types 1 / 6) */
    char ge[200];
    const struct McGrpLathe *g = lathe_active_group(f, ge, sizeof ge);
    if (!g) { snprintf(err, errn, "lathe rapids: %s", ge); goto done; }
    *go = g;
    L.grp = g->id;
    /* the main op list in Operations Manager order */
    L.list = malloc(sizeof *L.list * (size_t)(f->nops + 1));
    for (int i = 0; i < f->nops; i++) if (opr(&f->ops[i])) L.list[L.nl++] = &f->ops[i];
    qsort(L.list, (size_t)L.nl, sizeof *L.list, cmp_seq);
    for (int i = 0; i < L.nl; i++) if (L.list[i] == fo) L.idx = i;
    if (L.idx < 0) { snprintf(err, errn, "lathe rapids: the op is not in the op list"); goto done; }
    /* OpActiveSpindle(NULL) 0x1800f7b50 = CCNCMachine::ActiveSpindle(PartGroup of the op's axis combination op +0x11bc) != 0 */
    { int sp = 0; char e2[200];
      if (!la_combo_spindle(f, g->id, rd32(op + 0x11bc), &sp, e2, sizeof e2)) { snprintf(err, errn, "lathe rapids: OpActiveSpindle: %s", e2); goto done; }
      r->spindle = sp != 0; }
    /* GetPrvOpBdrys(op) (lathe_toolpaths_start 0x18019fe10 / CTpLatheClearance::AddApproachFromPrev 0x180208180) */
    if (!load_components(r, f, &L, (int32_t *)g->comp, own)) { snprintf(err, errn, "%s", r->err); goto done; }
    for (int k = 0; k < 6; k++) if (lb_polygon_defined(&r->bc, bCompBdrys[k])) r->comps = 1;   /* ComponentsDefined 0x18010c570 */
    /* the tool: MakeLToolGeo 0x1801c1400 / CheckToolChange's MakeGeo + DefineToolBoundary (only the component branches read it) */
    if (r->comps) {
        char e3[300]; if (!lr_tool(r, f, g, op, n, e3, sizeof e3)) { snprintf(err, errn, "lathe rapids: %s", e3); goto done; }
    }
    rc = 1;
done:
    *LO = L;
    return rc;
}
static int clearance_pass(const McamFile *f, const Op *fo, const uint8_t *rec, uint32_t n, LfinMove **m, int *nm, char *err, size_t errn);
/* the generator's first record after a question of the start rapids was answered with a point (TGT = the target add_rapid_from_prev_pt 0x1800bdc90 leaves in
   param_4). A first record of CLEntryExit::enter_contour 0x18003f7d0 (Rough 0x3c, Finish 0x3d without entry points, Face 0x42, the Cutoff 0x43 without its
   clearance cut, op +0x13b0) keeps its own target (the function hands a copy on) and, with +0x293e = 1, goes there as a feed move: with a lead (op +0x888 and
   prm_lathe_ee_vec +0x38 / +0x39 / +0x48) at the lead's feed (+0x58 'S' = op +0x310, 'R' per revolution, else +0x50), without at op +0x310. Only this
   move: wr_lin_move's own add_rapid_from_prev_pt resets +0x293e to 0xffff before the next. Any other first record is wr_lin_move's 0x1800c27c0, which
   writes the G0 to the replaced target - also a Finish's move to its first entry point (CutOnePass 0x180054430), where the target is the entry point in the
   chain's own list: lathe_entry_moved, the caller makes the moves after it again */
__thread int lathe_entry_moved; __thread double lathe_entry_pt[2];
static int first_after_question(Lr *r, const uint8_t *op, LfinMove **m, int *nm, P tgt, char *err, size_t errn) {
    LfinMove *a = *m; int c = r->opcode; (void)nm;
    if (!a[0].ep && (c == 0x3c || c == 0x3d || c == 0x42 || (c == 0x43 && !op[0x13b0]))) {
        if (!r->picked) return 1;
        if (!a[0].rapid || a[0].arc) { snprintf(err, errn, "lathe rapids: a picked start point before a first record that is not enter_contour's rapid is NOT PORTED"); return 0; }
        const uint8_t *e = op + (c == 0x3c ? 0x1218 : c == 0x3d ? 0x11e8 : c == 0x42 ? 0x1218 : 0x1270);   /* the op's lead in: lathe_rough.c, lathe_finish.c, lathe_face.c PRM + 0x58 */
        int lead = op[0x888] && (e[0x38] || e[0x39] || e[0x48]);
        a[0].rapid = 0; a[0].feed = !lead || e[0x58] == 'S' ? rdd(op + 0x310) : e[0x58] == 'R' ? -fabs(rdd(e + 0x50)) : fabs(rdd(e + 0x50));
        return 1;
    }
    if (a[0].x == tgt.x && a[0].y == tgt.y) return 1;
    if (!a[0].rapid || a[0].arc) { snprintf(err, errn, "lathe rapids: a replaced target for a first record that is not a rapid is NOT PORTED"); return 0; }
    if (a[0].ep) { lathe_entry_moved = 1; lathe_entry_pt[0] = tgt.x; lathe_entry_pt[1] = tgt.y; }
    a[0].x = tgt.x; a[0].y = tgt.y;
    return 1;
}
/* a Thread's passes cut from the components (wr_thread_cycle 0x1800c2c50: lathe_thread.c lathe_thread_cuts), between the move to the thread start and the
   end of the operation; prev_nc_pt stays at the start */
static void thread_replay(Lr *r, const uint8_t *rec, uint32_t n) {
    LthIn in = { rec, n, r->tol }; LfinMove *m = NULL; int nm = 0; Lthr200 a; Lthr201 b; char e[200]; double (*s)[4] = NULL;
    if (!r->comps || bad(r)) return;
    if (!lathe_thread_gen(&in, &m, &nm, &a, &b, e, sizeof e)) return;   /* (the caller has its moves, so this does not fail) */
    free(m);
    int k = lathe_thread_cuts(&a, &b, r->b80, r->tol, &s);
    for (int i = 0; i < k && !bad(r); i++) update_boundaries_linear(r, 1, (P){ s[i][0], s[i][1] }, (P){ s[i][2], s[i][3] });
    free(s);
}
static int lathe_rapid_apply_view(const McamFile *f, const Op *fo, const uint8_t *rec, uint32_t n, LfinMove **m, int *nm, char *err, size_t errn) {
    Lr *r = calloc(1, sizeof *r); int rc = 0;
    Ops L = { f, NULL, 0, -1, 0 }; const struct McGrpLathe *g = NULL;
    if (errn) err[0] = 0;
    const uint8_t *op = rec + 0x68;
    if (n < 0x2938 || *nm < 1) { snprintf(err, errn, "lathe rapids: no moves / short record"); free(r); return 0; }
    if (!lr_open(r, f, fo, rec, n, 0, &L, &g, err, errn)) goto done;
    /* ---- start: CLNciFmt::init_prev_lathe_prms 0x1800bfcb0: fmt +0x292b = op +0x150 (the start reference point, add_rapid_from_prev_pt) */
    r->f292b = op[0x150] != 0;
    P home; if (!home_pos(r, f, g->id, op, &home)) { snprintf(err, errn, "%s", r->err); goto done; }
    r->prev_tool_n = -1; r->prev_tofs_n = -1; r->previous_op_idn = 0x7fffffff; r->prev_turret = 0;
    {
        const Op *po = NULL; const uint8_t *pp = NULL;
        for (int i = L.idx - 1; i >= 0; i--) {
            const Op *o = L.list[i]; const uint8_t *q = opr(o); int c = o->opcode;
            po = o; pp = q;
            if (c == 0xec) { snprintf(err, errn, "lathe rapids: init_prev_lathe_prms: an opcode 0xec op (axis combination tool groups) NOT PORTED"); goto done; }
            if (op_is_lathe_misc_no_tool(q, c)) continue;
            uint16_t u = (uint16_t)(c - 0xe6);
            if (u <= 5 && ((0x29u >> u) & 1)) continue;
            int nt = op_is_notool(c);
            if (nt < 0) { snprintf(err, errn, "lathe rapids: init_prev_lathe_prms: op_is_notool(%d) needs op_is_msurf / op_is_chook (not read)", c); goto done; }
            if (nt) continue;
            break;
        }
        int found = 0;
        if (po && pp) {
            /* OMgetOpMachineGroup: the machine group of each op (op +0x28c group -> la_machine_group_of) */
            int32_t mg = la_machine_group_of(f, rd32(op + 0x28c)), pg = la_machine_group_of(f, rd32(pp + 0x28c));
            if (pg == mg) {
                found = 1;
                r->prev_tool_n = rd32(pp + 0x2e0); r->prev_tofs_n = rd32(pp + 0x30c); r->previous_op_idn = po->id; r->prev_turret = pp[0x540];
                int samehome = 0;
                if (rd32(pp + 0x2e0) == rd32(op + 0x2e0) && (pp[0x541] != op[0x541] || pp[0x540] != op[0x540])) {
                    r->prev_tool_n = -1; r->prev_tofs_n = -1; r->previous_op_idn = 0x7fffffff; samehome = 1;
                }
                (void)samehome;
                /* lwr_tc 0x1800c0cb0 */
                int tc = r->prev_tool_n != rd32(op + 0x2e0) || op[0x289] != 0 || r->prev_turret != op[0x540];
                if (!tc && op_is_lathe(po->opcode)) { if (!prev_op_end_pt(r, f, po, &r->prev_nc_pt)) { snprintf(err, errn, "%s", r->err); goto done; } }
                else r->prev_nc_pt = home;
            }
        }
        if (!found) { r->prev_tool_n = -1; r->prev_tofs_n = -1; r->previous_op_idn = 0x7fffffff; r->prev_nc_pt = home; }
    }
    /* ---- CLNciFmt::add_rapid_from_prev_pt 0x1800bdc90 before the first move (the 1002 was just written: fmt +0x292e = 0x3ea) */
    r->last_tc = 1;
    {
        P from = r->prev_nc_pt, tgt = { (*m)[0].x, (*m)[0].y };
        int at_home = hypot(home.y - from.y, home.x - from.x) < r->tol;   /* flag 0x1000 vs 0x200 */
        if (!at_home) {
            /* LAB_1800bdfaa: fmt +0x292b (the start reference point): ref = calc_lathe_ref_pt(op, 1, target); add_rapid_pts(prev_nc_pt, ref),
               +0x292b = 0, gr_lin_move G0 to ref (flags 0); then add_rapid_pts(prev_nc_pt, target) */
            if (r->f292b) {
                P ref; calc_lathe_ref_pt(r, op, 1, tgt, &ref);
                if (hypot(r->prev_nc_pt.y - ref.y, r->prev_nc_pt.x - ref.x) < r->tol) { snprintf(err, errn, "lathe rapids: the start reference point at the previous point (add_rapid_to_tool_change / bnci_wr_llin of add_rapid_from_prev_pt) NOT PORTED"); goto done; }
                if (!add_rapid_pts(r, r->prev_nc_pt, &ref)) { snprintf(err, errn, "%s", r->err); goto done; }
                r->f292b = 0;
                gr_lin(r, ref, 0);
                from = r->prev_nc_pt;
            }
            /* add_rapid_pts 0x1800be1a0 (from = prev_nc_pt) */
            if (!add_rapid_pts(r, from, &tgt)) { snprintf(err, errn, "%s", r->err); goto done; }
        } else {
            /* op[0xb3c] && ToolIntersectsComponent 0x1801e0c40 != -2 -> warning 0x194a.., ok = 0 */
            if (op[0xb3c] && r->comps) {
                P e = rem_org(r, tgt); double s = S(r);
                xlate(r, (r->top == 0) + 0xc, 0x12, e.x * s, s * e.y);
                int hit = -2;
                for (int u = 0; u < 10 && hit == -2; u++) if (lb_b2_in_b1(&r->bc, 0x12, u)) hit = u;
                if (getenv("LATHE_RAPID_DEBUG") && getenv("LATHE_RAPID_DEBUG")[0] == '3')   /* ours (debug) */
                    for (int k = 0; k < 0x13; k += (k == 0 ? 0x12 : 1)) for (int i = 0; i < r->bc.p[k].n; i++)
                        fprintf(stderr, "  first pt (%.4f %.4f) poly %#x %d t%d (%.4f %.4f)-(%.4f %.4f)\n", e.x, e.y, k, i, r->bc.p[k].e[i].type, r->bc.p[k].e[i].s[0], r->bc.p[k].e[i].s[1], r->bc.p[k].e[i].e[0], r->bc.p[k].e[i].e[1]);
                if (bad(r)) { snprintf(err, errn, "%s", r->err); goto done; }
                if (hit != -2) { snprintf(err, errn, "lathe rapids: the tool at the first point intersects component polygon %d (Mastercam warns 0x194a .. 0x194d and stops)", hit); goto done; }
            }
            int ah = 1;
            /* the target of WriteHomePosPts: the start reference point (fmt +0x292b and op +0x150: calc_lathe_ref_pt(op, 1, target)), else the target */
            P ref = tgt; if (r->f292b && op[0x150]) calc_lathe_ref_pt(r, op, 1, tgt, &ref);
            int ok = write_home_pos_pts(r, 1, &home, &ref, &ah);
            if (bad(r) || !ok) { snprintf(err, errn, "%s", r->refused ? r->err : "lathe rapids: WriteHomePosPts failed"); goto done; }
            /* with +0x292b: gr_lin_move G0 to ref (flags 0), +0x292b = 0, prev := ref, LAB_1800bdfaa -> add_rapid_pts(ref, target) */
            if (r->f292b) {
                gr_lin(r, ref, 0); r->f292b = 0;
                if (!add_rapid_pts(r, r->prev_nc_pt, &tgt)) { snprintf(err, errn, "%s", r->err); goto done; }
            } else if (!ah) { tgt = ref; r->picked = 1; }       /* *param_4 = the picked point, +0x293e = 1 */
        }
        if (bad(r)) { snprintf(err, errn, "%s", r->err); goto done; }
        if (!first_after_question(r, op, m, nm, tgt, err, errn)) goto done;
    }

    int nstart = r->nout;
    /* the caller's first move: gr_lin_move skips it when shorter than tol after a written start record */
    int skip0 = 0;
    if (nstart > 0 && (*m)[0].rapid && !(*m)[0].arc && !(r->tol <= hypot((*m)[0].x - r->prev_nc_pt.x, (*m)[0].y - r->prev_nc_pt.y))) skip0 = 1;
    /* the generators wrote their first move without a previous point; after a start record wr_lin_move 0x1800c27c0 would break a G0
       that moves in both axes (GetPlungeDirection, lathe_nci.h lnw_wr_lin): not modelled here, so refused */
    if (nstart > 0 && !skip0 && (*m)[0].rapid && fabs((*m)[0].x - r->prev_nc_pt.x) >= fabs(r->tol) && fabs((*m)[0].y - r->prev_nc_pt.y) >= fabs(r->tol)) {
        snprintf(err, errn, "lathe rapids: the first move after the start rapid moves in Z and X (wr_lin_move's corner from the start point: not modelled)"); goto done; }
    /* ---- the op's own records: every gr_lin_move / arc record cuts the stock (update_boundaries_linear / _arc) */
    if (r->comps && op[0xb3c] == 0) { snprintf(err, errn, "lathe rapids: op +0xb3c = 0 (update_lbdrys_for_op off: GetCurOpBdrys loads the op's own boundaries) NOT PORTED"); goto done; }
    {
        P prev = r->prev_nc_pt;
        if (getenv("LATHE_RAPID_DEBUG")) fprintf(stderr, "replay: before n %d %d %d %d\n", r->bc.p[0].n, r->bc.p[1].n, r->bc.p[2].n, r->bc.p[3].n);   /* ours (debug) */
        for (int i = skip0; i < *nm && !r->refused; i++) {
            const LfinMove *mv = &(*m)[i]; P e = { mv->x, mv->y };
            if (r->opcode == 0x40 && !mv->rapid && !mv->arc) {
                /* wr_ldrill_cycle 0x1800c2150: a depth on the stock's extreme x at y 0 (GetMinX of polygon 0; op +0x541: GetMaxX of polygon 2) is cut
                   1e-7 past it; the record keeps the depth */
                double v; int rt = op[0x541] != 0;
                if (rt ? lb_get_max_x2(&r->bc, 2, 0.0, 0.0, &v, 1) : lb_get_min_x2(&r->bc, 0, 0.0, 0.0, &v, 1)) { double dd = v / lb_math_scale(&r->bc) - e.x; if (fabs(dd) <= 1e-07 && fabs(dd) != 1e-07) e.x += rt ? 1e-07 : -1e-07; }
            }
            if (mv->arc) update_boundaries_arc(r, mv->cw ? 2 : 3, prev, e, (P){ mv->cx, mv->cy });
            else update_boundaries_linear(r, mv->rapid ? 0 : 1, prev, e);
            prev = e;
        }
        if (r->opcode == 0x3f) thread_replay(r, rec, n);
        if (getenv("LATHE_RAPID_DEBUG")) {   /* ours (debug) */
            fprintf(stderr, "replay: after n %d %d %d %d\n", r->bc.p[0].n, r->bc.p[1].n, r->bc.p[2].n, r->bc.p[3].n);
            if (getenv("LATHE_RAPID_DEBUG")[0] == '3') for (int k = 0; k < 4; k++) for (int i = 0; i < r->bc.p[k].n; i++)
                fprintf(stderr, "  stock %d %d t%d (%.3f %.3f)-(%.3f %.3f)\n", k, i, r->bc.p[k].e[i].type, r->bc.p[k].e[i].s[0], r->bc.p[k].e[i].s[1], r->bc.p[k].e[i].e[0], r->bc.p[k].e[i].e[1]);
        }
        if (bad(r)) { snprintf(err, errn, "%s", r->err); goto done; }
    }
    /* ---- end: SendLToolHome 0x180114f90 after the last move (op +0x292 = 0: no end reference point) */
    {
        const LfinMove *lm = &(*m)[*nm - 1];
        r->prev_nc_pt = (P){ lm->x, lm->y }; r->last_tc = 0;
        if (r->opcode == 0x40) r->prev_nc_pt = (P){ (*m)[0].x, (*m)[0].y };   /* wr_ldrill_cycle's end: prev_nc_pt = the cycle's clearance point */
        if (r->opcode == 0x43 && rd16(op + 0x11d8) == 0) goto end_done;
        P h2; if (!home_pos(r, f, g->id, op, &h2)) { snprintf(err, errn, "%s", r->err); r->end_refused = 1; goto end_done; }
        if (op[0x292]) {
            /* the end reference point: calc_lathe_ref_pt(op, 0, prev_nc_pt), fmt +0x2940 = 1, wr_lin_move G0 (flags 0). wr_lin_move: not written
               within tol of prev_nc_pt; add_rapid_from_prev_pt with +0x2940: prev_nc_pt not at the home position (0x200) -> LAB_1800bdfaa
               (+0x292b is 0 by now) -> add_rapid_pts(prev_nc_pt, ref); then the G0 (a G0 moving in both axes is split by GetPlungeDirection:
               not modelled here, refused) */
            P ref; calc_lathe_ref_pt(r, op, 0, r->prev_nc_pt, &ref);
            if (r->last_tc || !(hypot(ref.y - r->prev_nc_pt.y, ref.x - r->prev_nc_pt.x) < r->tol)) {
                if (hypot(h2.y - r->prev_nc_pt.y, h2.x - r->prev_nc_pt.x) < r->tol) { snprintf(err, errn, "lathe rapids: the end reference point from the home position (add_rapid_from_prev_pt's WriteHomePosPts branch at the end) NOT PORTED"); r->end_refused = 1; goto end_done; }
                if (!add_rapid_pts(r, r->prev_nc_pt, &ref)) { snprintf(err, errn, "%s (the end reference point)", r->err); r->end_refused = 1; goto end_done; }
                if (fabs(r->prev_nc_pt.y - ref.y) >= fabs(r->tol) && fabs(r->prev_nc_pt.x - ref.x) >= fabs(r->tol)) { snprintf(err, errn, "lathe rapids: the G0 to the end reference point moves in Z and X (wr_lin_move's GetPlungeDirection corner: not modelled)"); r->end_refused = 1; goto end_done; }
                gr_lin(r, ref, 0);
            }
        }
        if (!r->comps) goto end_done;                            /* ComponentsDefined == 0 -> return 1 */
        P from = r->prev_nc_pt; int ah = 0, n0 = r->nout;
        /* SendLToolHome's loop: WriteHomePosPts from FROM; no way -> FUN_180113f20 0x180113f20's question with the tool at B8 (the last point, then the
           picks). Select -> from the pick; Ignore -> post_warning 4735, the points found so far; Quit -> stops */
        int a6 = LATHE_ASK_IGNORE, ok = 0; P b8 = from;
        while (!ok) {
            ok = write_home_pos_pts(r, 0, &h2, &from, &ah);
            if (bad(r)) { snprintf(err, errn, "%s (the end-of-operation moves; the start ones are made)", r->err); r->end_refused = 1; goto end_done; }
            if (ok) break;
            P pk; a6 = lr_ask(r, LATHE_ASK_CLEARANCE, "Tool Clearance Violation", "Rapid move violates tool clearance boundary!", b8, b8, &pk);
            if (a6 == LATHE_ASK_QUIT) { snprintf(err, errn, "%s", r->err); r->end_refused = 1; goto end_done; }
            if (a6 == LATHE_ASK_SELECT_NONE) a6 = LATHE_ASK_SELECT; else if (a6 == LATHE_ASK_SELECT) b8 = pk;   /* (a pick given up: 0x464 with the point kept, asked again) */
            if (a6 == LATHE_ASK_SELECT) { from = b8; continue; }
            lr_ask(r, LATHE_ASK_NOTE, "Warning", "Tool collision check will not be performed on move to home position!", b8, b8, NULL);   /* 4735 */
            ok = 1;
        }
        if (a6 == LATHE_ASK_SELECT || !(hypot(r->prev_nc_pt.y - from.y, r->prev_nc_pt.x - from.x) < r->tol)) gr_lin(r, b8, 0x400);
        (void)n0;   /* the polygons are the stock as cut by the records above (update_boundaries_linear / _arc), as in Mastercam */
        /* then the collected points, flag 0x800 (param_3 = 0) */
        for (int i = 0; i < r->npts; i++) gr_lin(r, r->pts[i], 0x800);
        /* FUN_180166910(&last, .., 1): NOT READ - by name / use the tool's last position for the next op */
    }
end_done:;
    {
        int nend = r->nout - nstart, nn = nstart + (*nm - skip0) + nend;
        LfinMove *o = malloc(sizeof *o * (size_t)(nn > 0 ? nn : 1)), *src = *m;
        if (nstart > 0) memcpy(o, r->out, sizeof *o * (size_t)nstart);   /* FUZZ-F17: the copies only with a count (r->out / *m NULL when empty) */
        if (*nm - skip0 > 0) memcpy(o + nstart, src + skip0, sizeof *o * (size_t)(*nm - skip0));
        if (nend > 0) memcpy(o + nstart + (*nm - skip0), r->out + nstart, sizeof *o * (size_t)nend);
        free(*m); *m = o; *nm = nn;
    }
    if (bad(r) && !err[0]) snprintf(err, errn, "%s", r->err);                          /* (a question of the end moves' own records answered with Cancel) */
    if (r->ncrash && !err[0] && !lathe_ask_fn)
        snprintf(err, errn, "tool collision: the G%d to Z %.4f X %.4f runs the tool into %s (%d such move%s). Mastercam asks here whether to go on; nobody to ask: the toolpath is made as after OK",
                 r->crash_g, r->crash_p.x, r->crash_p.y, r->crash_k < 4 ? "the stock" : "a component (chuck / tailstock / steady rest)", r->ncrash, r->ncrash == 1 ? "" : "s");
    rc = 1;
    lathe_fix_clearance_cflags(*m, *nm, r->opcode);               /* the op is made (FixClearanceCFlags), then the pass */
    if (!r->end_refused) {   /* the clearance pass on the generated records; refused: they stay, ERR = why (the op's warning) */
        int k = *nm; LfinMove *c = malloc(sizeof *c * (size_t)k); memcpy(c, *m, sizeof *c * (size_t)k);
        if (!clearance_pass(f, fo, rec, n, m, nm, err, errn)) { free(*m); *m = c; *nm = k; } else free(c);
    }
done:
    lb_free(&r->bc);
    free(L.list); free(r->out); free(r);
    return rc;
}

/* ---------------------------------------------------------------------------------------------------------------------------------
 * the clearance pass: AdjustLatheClearanceMoves 0x180208b90 -> CTpLatheClearance (TpLatheClearance.cpp), formats/lathe_nci_records.md 4.9 */

/* op_is_notool(c, 0) 0x1800c6c60 (op_is_solid_ctrl 0x1800c7000 = 0x68, 0x88 .. 0x8a as op_is_notool above) */
static int op_is_notool0(int c) {
    static const int notool[] = { 0, 4, 0x11, 0x1e, 0x1f, 0x20, 0x21, 0x22, 0x23, 0x2f, 0x4a, 0x4b, 0x4c, 0x4d, 0x4e, 0x4f, 0x50, 0x51, 0x52, 0x53, 0x67,
        0x6c, 0x8b, 0x9a, 0xd6, 0xd7, 0xd9, 0xda, 0xdb, 0xe6, 0xe8, 0xe9, 0xea, 0xeb, 0xec };
    if (c == 0x68 || (unsigned)(c - 0x88) < 3) return 1;
    for (size_t i = 0; i < sizeof notool / sizeof *notool; i++) if (notool[i] == c) return 1;
    return 0;
}
static int op_is_mt_misc_no_tool(int c) { return c == 0xe6 || (unsigned)(c - 0xe8) < 5; }   /* 0x1800c6550 */
/* SetForceToolChangeStatus 0x18020b470 for list entry I: CompareStruct +0x129 */
static int force_tool_change(const McamFile *f, const Op *const *l, int i) {
    const uint8_t *a = opr(l[i]); int32_t mg = la_machine_group_of(f, rd32(a + 0x28c));
    if (a[0x289]) return 1;
    for (int j = i - 1, misc = -1; j >= 0; j--) {
        const uint8_t *b = opr(l[j]); int c = l[j]->opcode;
        if (la_machine_group_of(f, rd32(b + 0x28c)) != mg) continue;
        if (op_is_lathe_misc_no_tool(b, c) || op_is_mt_misc_no_tool(c)) { if (misc == -1) misc = j; continue; }
        int same = rd32(a + 0x2e0) == rd32(b + 0x2e0), tur = a[0x540] == b[0x540];
        if (!same) { if (tur) return 0; continue; }
        if (!tur) continue;
        return !(a[0x541] == b[0x541] && misc == -1);
    }
    return 0;
}
/* FindLatheToolChanges 0x1802093c0 (FillCompareStruct 0x180209270, CompareOpsTC 0x180208d20) on the N selected ops L: the approach (1 from
   home, 2 from the previous op, 3 suppressed) and retract (4 to home, 5 to the next op, 6 suppressed) of each; 0 = left alone */
static void find_tool_changes(const McamFile *f, const Op *const *l, const unsigned char *dirty, int n, int *ap, int *re) {
    int last = -1;
    for (int i = 0; i < n; i++) ap[i] = re[i] = 0;
    for (int i = 0; i < n; i++) {
        const uint8_t *a = opr(l[i]); int c = l[i]->opcode;
        if ((dirty && dirty[i]) || op_is_notool0(c) || op_is_lathe_misc_no_tool(a, c)) continue;   /* (op +0xe8 = 0 by the list; DIRTY NULL: every op as regenerated) */
        if (last < 0) { ap[i] = 1; last = i; continue; }
        const uint8_t *p = opr(l[last]); int change = 1;
        if (op_is_lathe(c) && op_is_lathe(l[last]->opcode) && la_machine_group_of(f, rd32(a + 0x28c)) == la_machine_group_of(f, rd32(p + 0x28c)) &&
            a[0x11b8] == p[0x11b8] && strncasecmp((const char *)a + 0x170, (const char *)p + 0x170, 0x103) == 0 && !force_tool_change(f, l, i) &&
            rd32(a + 0x2e0) == rd32(p + 0x2e0) && (rd32(a + 0x544) == rd32(p + 0x544) || is_top(a[0x540]) == is_top(p[0x540]))) change = 0;
        int supp = p[0xb92] != 0;
        if (!change) { re[last] = 5 + supp; ap[i] = 2 + supp; }
        else { re[last] = supp ? 6 : 4; ap[i] = 1; }
        last = i;
    }
    if (last >= 0) re[last] = opr(l[last])[0xb92] ? 6 : 4;
}
#define RAPID0(v) ((v).rapid && !(v).arc && !(v).nci)
static void mv_del(LfinMove *m, int *n, int a, int b) { memmove(m + a, m + b + 1, sizeof *m * (size_t)(*n - b - 1)); *n -= b - a + 1; }   /* DeleteOpBnciBlock */
/* StripApproachFromHomeMoves 0x18020b890 (FL 0x1000) / StripApproachFromPrevMoves 0x18020bb40 (0x200): the run of G0 records with the flag at
   the op's first motion record */
static void strip_approach(LfinMove *m, int *n, int fl) {
    int a = 0; while (a < *n && m[a].nci) a++;
    if (a == *n || !RAPID0(m[a]) || !(m[a].ctf & fl)) return;
    int b = a; while (b + 1 < *n && RAPID0(m[b + 1]) && (m[b + 1].ctf & fl)) b++;
    mv_del(m, n, a, b);
}
/* StripRetractClearanceMoves 0x18020bdf0: the first run of G0 records with flag 0x800 */
static void strip_retract(LfinMove *m, int *n) {
    int a = 0; while (a < *n && !(RAPID0(m[a]) && (m[a].ctf & 0x800))) a++;
    if (a == *n) return;
    int b = a; while (b + 1 < *n && RAPID0(m[b + 1]) && (m[b + 1].ctf & 0x800)) b++;
    mv_del(m, n, a, b);
}
/* FixApproachCFlags 0x180209810: the first run of G0 records with 0x1000 / 0x200 followed by a cut: its last record's flags 0 */
static void fix_approach_cflags(LfinMove *m, int n) {
    int last = -1;
    for (int i = 0; i < n; i++) {
        if (m[i].nci) continue;
        if (RAPID0(m[i])) { if (m[i].ctf & 0x1200) last = i; else if (last >= 0) return; }
        else { if (last >= 0) m[last].ctf = 0; return; }
    }
}
static void mv_ins(LfinMove **m, int *n, int at, const P *p, int np, int fl) {   /* bnci_wr_llin records (no gr_lin_move: none is skipped) */
    if (np < 1) return;
    LfinMove *o = malloc(sizeof *o * (size_t)(*n + np));
    memcpy(o, *m, sizeof *o * (size_t)at); memcpy(o + at + np, *m + at, sizeof *o * (size_t)(*n - at));
    for (int i = 0; i < np; i++) o[at + i] = (LfinMove){ 1, p[i].x, p[i].y, 0, fl, 0, 0, 0, 0, 0, { 0 }, { 0 } };
    free(*m); *m = o; *n += np;
}
/* Mastercam runs the pass in Backplot (COpMgrTree::BackplotSelected 0x180352030, after the dirty operations warning), in the batch post (mcmill
   CBatch::PostSelOps 0x180023500) and for the setup sheet (mccore setup_sheet 0x180341050) - not in Verify (COpMgrTree::VerifySelected 0x180368c80), not
   when an op is computed - on the ops that are selected in the Operations Manager (op +0x95; CTpLatheClearance::AdjustLatheClearanceMoves 0x180208c00 takes
   the others out) and posted (op +0xe8 = 0), and writes the result into the ops' stored NCI (lathe_clearance_ops below). lathe_clearance_at_gen (ours,
   cam_cli's 1): also after the generation, for an op the part stores as selected - its stored NCI, which the checks compare with, went through a Backplot.
   The app sets 0. LATHE_CLEARANCE_SELECT = an op id (ours, for tools/tests/lathe_oracle.py): the pass with only that op selected */
int lathe_clearance_at_gen = 1;
static int op_selected(const Op *o) {
    const char *e = getenv("LATHE_CLEARANCE_SELECT"); const uint8_t *q = opr(o);
    if (!q || q[0xe8]) return 0;
    return e && e[0] ? atoi(e) == o->id : q[0x95] != 0;
}
static int clearance_one(const McamFile *f, const Op *const *l, int me, const int *ap, const int *re, const uint8_t *rec, uint32_t n, LfinMove **m, int *nm, char *err, size_t errn);
static int clearance_pass(const McamFile *f, const Op *fo, const uint8_t *rec, uint32_t n, LfinMove **m, int *nm, char *err, size_t errn) {
    if (!lathe_clearance_at_gen || !op_selected(fo)) return 1;
    const Op **l = malloc(sizeof *l * (size_t)(f->nops + 1)); int nl = 0, me = -1;
    for (int i = 0; i < f->nops; i++) if (op_selected(&f->ops[i])) l[nl++] = &f->ops[i];
    qsort(l, (size_t)nl, sizeof *l, cmp_seq);                 /* SortOperations(6) */
    int *ap = malloc(sizeof *ap * 2 * (size_t)(nl + 1)), *re = ap + nl + 1;
    find_tool_changes(f, l, NULL, nl, ap, re);
    for (int i = 0; i < nl; i++) if (l[i] == fo) me = i;
    int rc = clearance_one(f, l, me, ap, re, rec, n, m, nm, err, errn);
    free(ap); free(l);
    return rc;
}
/* UpdateClearanceMoves 0x18020c310 for the list entry ME: *M / *NM its records (the op's view frame) */
static int clearance_one(const McamFile *f, const Op *const *l, int me, const int *ap, const int *re, const uint8_t *rec, uint32_t n, LfinMove **m, int *nm, char *err, size_t errn) {
    const Op *fo = me < 0 ? NULL : l[me]; int rc = 0;
    Lr *r = calloc(1, sizeof *r); Ops L = { f, NULL, 0, -1, 0 }; const struct McGrpLathe *g = NULL; const uint8_t *op = rec + 0x68;
    if (me < 0 || !op_is_lathe(fo->opcode) || (!ap[me] && !re[me])) { rc = 1; goto done; }
    if (getenv("LATHE_RAPID_DEBUG")) fprintf(stderr, "clearance pass: op %d approach %d retract %d\n", fo->id, ap[me], re[me]);   /* ours (debug) */
    if (ap[me] && re[me]) fix_approach_cflags(*m, *nm);
    if (ap[me]) { strip_approach(*m, nm, 0x1000); strip_approach(*m, nm, 0x200); }
    if (ap[me] == 1 || ap[me] == 2) {
        int at = 0; while (at < *nm && (*m)[at].nci) at++;     /* GetFirstOpToolPt 0x18020a030 */
        if (at == *nm) { snprintf(err, errn, "lathe clearance pass: no first tool point"); goto done; }
        P first = { (*m)[at].x, (*m)[at].y }, home, o[8]; int no = 0;
        if (!lr_open(r, f, fo, rec, n, 0, &L, &g, err, errn)) goto done;
        if (ap[me] == 1) {                                      /* AddApproachFromHome 0x180207cb0 */
            if (!home_pos(r, f, g->id, op, &home)) { snprintf(err, errn, "%s", r->err); goto done; }
            int k = calc_home_pos_pts(r, &home, &first); if (bad(r)) { snprintf(err, errn, "%s (AddApproachFromHome)", r->err); goto done; }
            for (int i = k - 1; i >= 0; i--) o[no++] = r->pts[i];
            mv_ins(m, nm, at, o, no, 0x1000);
        } else {                                                /* AddApproachFromPrev 0x180208180 from GetPrevOpToApproachFrom 0x18020a8c0 */
            int j = me - 1; while (j >= 0 && re[j] == 0) j--;
            P last, a, b, o1, o2;
            if (j < 0 || re[j] != 5) { snprintf(err, errn, "lathe clearance pass: GetPrevOpToApproachFrom finds no op to approach from (assert 0x9bb)"); goto done; }
            if (!prev_op_end_pt(r, f, l[j], &last)) { snprintf(err, errn, "%s (AddApproachFromPrev)", r->err); goto done; }
            a = rem_org(r, last); b = rem_org(r, first);
            int k = calc_rapid_pts4(r, a, b, &o1, &o2); if (bad(r)) { snprintf(err, errn, "%s (AddApproachFromPrev)", r->err); goto done; }
            if (k > 0) o[no++] = add_org(r, o1);
            if (k > 1) o[no++] = add_org(r, o2);
            mv_ins(m, nm, at, o, no, 0x200);
        }
        lb_free(&r->bc); free(L.list); L.list = NULL; free(r->out); memset(r, 0, sizeof *r);
    }
    if (re[me]) strip_retract(*m, nm);
    if (re[me] == 4 && !(fo->opcode == 0x43 && rd16(op + 0x11d8) == 0)) {   /* AddRetractToHome 0x1802086b0 */
        int at = *nm - 1; while (at >= 0 && (*m)[at].nci) at--;             /* GetLastOpToolPt 0x18020a2b0 */
        if (at < 0) { snprintf(err, errn, "lathe clearance pass: no last tool point"); goto done; }
        if (fo->opcode == 0x40 && !(*m)[at].rapid) {       /* the cycle as its moves (clearance, reference height, depth): GetLastOpToolPt reads record 81's +0x88 .. +0x98, the clearance point (a stored record has it as its point) */
            for (int k = 0; k < 2 && at > 0 && RAPID0((*m)[at - 1]) && !((*m)[at - 1].ctf & 0x1200); k++) at--; }
        P last = { (*m)[at].x, (*m)[at].y }, home; int ah = 0;
        if (!lr_open(r, f, fo, rec, n, 1, &L, &g, err, errn)) goto done;
        if (!home_pos(r, f, g->id, op, &home)) { snprintf(err, errn, "%s", r->err); goto done; }
        (void)write_home_pos_pts(r, 0, &home, &last, &ah);
        if (bad(r)) { snprintf(err, errn, "%s (AddRetractToHome)", r->err); goto done; }
        while (at + 1 < *nm && !(*m)[at + 1].nci) at++;
        mv_ins(m, nm, at + 1, r->pts, r->npts, 0x800);
    }
    rc = 1;
done:
    lb_free(&r->bc); free(L.list); free(r->out); free(r);
    return rc;
}

/* ---- the pass on the ops' own NCI (stored sections, or the moves of ops computed here) */
/* a stored section as a list: every record one entry, src = its number (1 ..). Records without a tool point: nci = 1 (1000 .. 1002: nci = 2); a point:
   the end point as FUN_1801140f0 (prev_op_end_pt) reads it, in the NCI frame (x = lathe Z, y = lathe X). *OFF = the records' offsets (+ the end) */
static int sec_parse(const uint8_t *sec, size_t n, LfinMove **out, int *nout, size_t **offs, char *err, size_t errn) {
    int cap = 0, k = 0; LfinMove *o = NULL; size_t *of = NULL, off = 0; double lead = 0, fz = 0, fx = 0; int sos = 0, eos = 0;
    while (off + 2 <= n && !eos) {
        uint16_t sz = (uint16_t)(sec[off] | sec[off + 1] << 8);
        if (sz < 2 || off + 2 + sz > n) break;
        uint8_t b[0x370]; memset(b, 0, sizeof b); memcpy(b, sec + off + 2, sz < sizeof b ? sz : sizeof b); int16_t g = rd16(b);
        if (k + 2 > cap) { cap = cap ? 2 * cap : 256; o = realloc(o, sizeof *o * (size_t)cap); of = realloc(of, sizeof *of * (size_t)cap); }
        LfinMove v; memset(&v, 0, sizeof v); v.src = k + 1; v.nci = 1;
        if (g == -2) sos = 1;
        else if (g == -3) eos = 1;
        else if (g == 0x410) { snprintf(err, errn, "a 0x410 record (bnci_read_ignore_end) is NOT PORTED"); free(o); free(of); return 0; }
        else if (g == 0 || g == 1) { v.nci = 0; v.rapid = g == 0; v.x = rdd(b + 0x30); v.y = rdd(b + 0x20); v.feed = rdd(b + 0x38); v.ctf = rd16(b + 0x40); }
        else if (g == 2 || g == 3) { v.nci = 0; v.arc = 1; v.cw = g == 2; v.x = rdd(b + 0x28); v.y = rdd(b + 0x20); }
        else if (g == 0x51) { v.nci = 0; v.x = rdd(b + 0x98); v.y = rdd(b + 0x88); }
        else if (g == 200) lead = rdd(b + 0x38);
        else if (g == 201) {
            double dz = rdd(b + 0x28) - rdd(b + 0x30), dx = rdd(b + 0x18) - rdd(b + 0x20);
            double u = rdd(b + 0x50) * (dz == 0 ? 0 : dz < 0 ? -1 : 1) + rdd(b + 0x28), w = lead * (dx == 0 ? 0 : dx < 0 ? -1 : 1) + rdd(b + 0x18);
            v.nci = 0; v.x = b[0x6a] ? w : u; v.y = b[0x6a] ? u : w;
        }
        else if (g == 0x386) { v.nci = 0; v.x = rdd(b + 0x28) + fz - rdd(b + 0x20); v.y = fx; }
        else if ((unsigned)(g - 1000) <= 2) { v.nci = 2; fz = rdd(b + 0x68); fx = rdd(b + 0x58); }
        o[k] = v; of[k++] = off; off += 2u + sz;
    }
    if (!sos || !eos) { snprintf(err, errn, "the stored NCI section is not complete"); free(o); free(of); return 0; }
    of[k] = off; *out = o; *nout = k; *offs = of;
    return 1;
}
static void put16(uint8_t *p, int v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }
/* the section of the changed list: the kept records as they are, an added G0 as a copy of one of the op's own G0 records (bnci_wr_llin writes them alike:
   only the point +0x20 and the flags +0x40 differ; +0x10 is the save's file offset); TC = UpdateToolChangeRapid 0x18020c600: the first 1000 .. 1002
   record's point +0x58 = the first tool point's */
static uint8_t *sec_build(const uint8_t *sec, const size_t *of, const LfinMove *old, int nold, const LfinMove *m, int nm, int tc, size_t *nout, char *err, size_t errn) {
    const uint8_t *g0 = NULL; size_t g0n = 0, at = 0, cap = 0; uint8_t *o = NULL, *chg = NULL; int done = !tc;
    for (int i = 0; i < nold && !g0; i++) if (!old[i].nci && old[i].rapid) { g0 = sec + of[i]; g0n = of[i + 1] - of[i]; }
    for (int i = 0; i < nm; i++) {
        const uint8_t *s = m[i].src ? sec + of[m[i].src - 1] : g0; size_t sn = m[i].src ? of[m[i].src] - of[m[i].src - 1] : g0n;
        if (!s || sn < 2 + 0x42) { if (!m[i].src) { snprintf(err, errn, "no G0 record of the op to make a new one from"); free(o); return NULL; } }
        if (at + sn > cap) { size_t d = chg ? (size_t)(chg - o) : 0; cap = 2 * (at + sn) + 4096; o = realloc(o, cap); if (chg) chg = o + d; }
        memcpy(o + at, s, sn); uint8_t *b = o + at + 2;
        if (!m[i].src) { double v[3] = { m[i].y, 0, m[i].x }; memcpy(b + 0x20, v, 24); }
        if (!m[i].nci && m[i].rapid) put16(b + 0x40, m[i].ctf);
        if (m[i].nci == 2 && !chg && !done) chg = b;
        if (chg && !done && !m[i].nci) {
            int g = rd16(b); double v[3]; done = 1;
            if (g == 0 || g == 1) memcpy(v, b + 0x20, 24);
            else if (g == 2 || g == 3) { memcpy(&v[0], b + 0x20, 8); memcpy(&v[1], b + 0x30, 8); memcpy(&v[2], b + 0x28, 8); }
            else if (g == 0x51) memcpy(v, b + 0x88, 24);
            else { snprintf(err, errn, "the first tool point is no move (assert 0x932)"); free(o); return NULL; }
            memcpy(chg + 0x58, v, 24);
        }
        at += sn;
    }
    *nout = at;
    return o;
}
int lathe_clearance_ops(const McamFile *f, const unsigned char *sel, const unsigned char *dirty, LatheClrIo *io) {
    const Op **l = malloc(sizeof *l * (size_t)(f->nops + 1)); int nl = 0, done = 0;
    for (int i = 0; i < f->nops; i++) if (sel[i] && opr(&f->ops[i]) && f->ops[i].raw_n >= 0x2938 && !opr(&f->ops[i])[0xe8]) l[nl++] = &f->ops[i];
    qsort(l, (size_t)nl, sizeof *l, cmp_seq);
    unsigned char *d = calloc((size_t)nl + 1, 1); for (int i = 0; i < nl; i++) d[i] = dirty[l[i] - f->ops];
    int *ap = malloc(sizeof *ap * 2 * (size_t)(nl + 1)), *re = ap + nl + 1;
    find_tool_changes(f, l, d, nl, ap, re);
    for (int me = 0; me < nl; me++) {
        const Op *o = l[me]; int idx = (int)(o - f->ops); char err[300] = ""; double M[4];
        if (d[me] || !op_is_lathe(o->opcode) || op_is_notool0(o->opcode) || op_is_lathe_misc_no_tool(opr(o), o->opcode) || (!ap[me] && !re[me])) continue;
        LfinMove *m = NULL, *old = NULL; int nm = 0, nold = 0; uint8_t *sec = NULL, *ns = NULL; size_t sn = 0, nn = 0, *of = NULL; int ok = 0;
        const uint8_t *pl = opr(o) + 0x5c0;                        /* the tool plane's origin */
        if (!lr_plane(opr(o), M)) { snprintf(err, sizeof err, "the tool plane is not a lathe plane with signed unit axes"); goto next; }
        if (rdd(pl) != 0 || rdd(pl + 8) != 0 || rdd(pl + 16) != 0) { snprintf(err, sizeof err, "a tool plane with an origin is NOT PORTED here"); goto next; }
        int mine = io->get(io, idx, &m, &nm, err, sizeof err);
        if (mine < 0) goto next;
        if (!mine) {
            if (!mcam_op_nci_section(f, idx, &sec, &sn)) { snprintf(err, sizeof err, "no stored NCI"); goto next; }
            if (!sec_parse(sec, sn, &old, &nold, &of, err, sizeof err)) goto next;
            nm = nold; m = malloc(sizeof *m * (size_t)(nm + 1)); memcpy(m, old, sizeof *m * (size_t)nm);
        } else for (int i = 0; i < nm; i++) m[i].src = i + 1;
        lr_frame(M, m, nm, 0);
        ok = clearance_one(f, l, me, ap, re, o->raw, o->raw_n, &m, &nm, err, sizeof err);
        lr_frame(M, m, nm, 1);
        if (ok && !mine) { ns = sec_build(sec, of, old, nold, m, nm, ap[me] != 0, &nn, err, sizeof err); ok = ns != NULL; }
        if (ok) { int same = !mine && nn == sn && !memcmp(ns, sec, sn);
            io->put(io, idx, m, nm, same ? NULL : ns, nn); if (same) free(ns); done++; }
    next:
        if (!ok) io->failed(io, idx, err);
        free(m); free(old); free(of); free(sec);
    }
    free(ap); free(d); free(l);
    return done;
}

/* the groove's ToolTouchesComponent (lathe_rapid.h LrTouch): the components and the tool outline as lathe_rapid_apply loads them */
struct LrTouch { Lr r; int comps; int32_t grp; };
LrTouch *lathe_touch_open(const McamFile *f, const Op *fo, const uint8_t *rec, uint32_t n, int want_tool, char *err, size_t errn) {
    LrTouch *T = calloc(1, sizeof *T); Lr *r = &T->r; int ok = 0;
    Ops L = { f, NULL, 0, -1, 0 };
    const uint8_t *op = rec + 0x68;
    if (errn) err[0] = 0;
    int metric = mcam_is_metric(f);
    r->metric = metric; r->op = op; r->opcode = rd16(op + 4); r->tol = mc_systol_units(metric)->tol; r->quiet = 1;
    r->t1b8 = metric ? 0.001 : 1e-4; r->t160 = metric ? 0.05 : 0.002; r->f250 = 1;
    { const McSysTol *st = mc_systol_units(metric);
      lb_init(&r->bc, metric, r->tol, st->curve_chord_dev);
      r->bc.nc_tol = st->nc_tol; r->bc.min_arc_length = st->min_arc_length; r->bc.cur_op_541 = op[0x541]; r->bc.wcs_x = 0; r->bc.wcs_y = 0; }
    if (rd16(op + 0x6d2) != 1) { snprintf(err, errn, "the op's view is not Top"); goto out; }
    r->org = (P){ rdd(op + 0x6d0 + 0x50), rdd(op + 0x6d0 + 0x58) };
    char ge[200];
    const struct McGrpLathe *g = lathe_active_group(f, ge, sizeof ge);   /* GetActiveLatheGroup 0x1801c4000 (types 1 / 6) */
    if (!g) { snprintf(err, errn, "%s", ge); goto out; }
    L.grp = g->id; T->grp = g->id;
    { int sp = 0; char e2[200];   /* OpActiveSpindle(NULL) 0x1800f7b50 (as lathe_rapid_apply) */
      if (!la_combo_spindle(f, g->id, rd32(op + 0x11bc), &sp, e2, sizeof e2)) { snprintf(err, errn, "OpActiveSpindle: %s", e2); goto out; }
      r->spindle = sp != 0; }
    L.list = malloc(sizeof *L.list * (size_t)(f->nops + 1));
    for (int i = 0; i < f->nops; i++) if (opr(&f->ops[i])) L.list[L.nl++] = &f->ops[i];
    qsort(L.list, (size_t)L.nl, sizeof *L.list, cmp_seq);
    if (!fo) L.idx = L.nl;                                     /* a new op (FO NULL): appended after every stored op (as lathe_op_stock(f, 0, ..)) */
    else for (int i = 0; i < L.nl; i++) if (L.list[i] == fo) L.idx = i;
    if (L.idx < 0) { snprintf(err, errn, "the op is not in the op list"); goto out; }
    if (!load_components(r, f, &L, (int32_t *)g->comp, 0)) { snprintf(err, errn, "%s", r->err); goto out; }
    for (int k = 0; k < 6; k++) if (lb_polygon_defined(&r->bc, bCompBdrys[k])) T->comps = r->comps = 1;   /* ComponentsDefined 0x18010c570 */
    if (T->comps && want_tool) {   /* the tool outline (polygons 0xc / 0xd), as lathe_rapid_apply (WANT_TOOL 0: the components only, CAppBdry) */
        if (!lr_tool(r, f, g, op, n, err, errn)) goto out;
    }
    ok = 1;
out:
    free(L.list);
    if (!ok) { lb_free(&r->bc); free(T); return NULL; }
    return T;
}
int lathe_touch_comps(const LrTouch *T) { return T->comps; }
LbClass *lathe_touch_bdry(LrTouch *T) { return &T->r.bc; }
int32_t lathe_touch_group(const LrTouch *T) { return T->grp; }
/* TOOLPATHOPCLASS::ToolTouchesComponent 0x1801e0d60(p): the tool polygon ((TopTurret == 0) + 0xc) translated to RemoveWCSOriginFromPt(p) * MathScale
   as polygon 0x12, then B2TouchesB1(0x12, bCompBdrys2[k]) for k = 0 .. 9: the first that touches, else -2 */
int lathe_touch_test(LrTouch *T, double x, double y) {
    Lr *r = &T->r;
    P e = rem_org(r, (P){ x, y }); double s = S(r);
    xlate(r, (r->top == 0) + 0xc, 0x12, e.x * s, s * e.y);
    if (getenv("LATHE_RAPID_DEBUG") && getenv("LATHE_RAPID_DEBUG")[0] == '4') {   /* ours (debug): the touch tests with the polygons near the tool */
        const LbPoly *t = &r->bc.p[0x12]; fprintf(stderr, "touch test (%.5f %.5f) bad %d:", x, y, bad(r));
        for (int u = 0; u < 10; u++) if (lb_b2_touches_b1(&r->bc, 0x12, u)) fprintf(stderr, " %d", u);
        fprintf(stderr, "\n");
        for (int k = 0; k <= 0x12; k += (k == 1 ? 0x11 : 1)) for (int i = 0; i < r->bc.p[k].n; i++) { const LbEnt *e = &r->bc.p[k].e[i];
            if (fmin(e->s[0], e->e[0]) <= t->maxx + 1 && fmax(e->s[0], e->e[0]) >= t->minx - 1 && fmin(e->s[1], e->e[1]) <= t->miny + 4000 && fmax(e->s[1], e->e[1]) >= t->miny - 1000)
                fprintf(stderr, "  poly %#x %d t%d (%.6f %.6f)-(%.6f %.6f)\n", k, i, e->type, e->s[0], e->s[1], e->e[0], e->e[1]); }
    }
    if (getenv("LATHE_RAPID_DEBUG") && bad(r)) fprintf(stderr, "touch: refused: %s\n", r->err);
    for (int u = 0; u < 10; u++) if (lb_b2_touches_b1(&r->bc, 0x12, u)) return u;
    return bad(r) ? -3 : -2;
}
/* the stock cut by a record as it is written (CLNciFmt::update_boundaries_linear / _arc; lathe_nci.h W.cut), so the next lathe_touch_* sees it.
   A crash (a question in Mastercam) goes on as crash() says */
void lathe_touch_cut(void *ctx, const LfinMove *mv, int have_prev, double px, double py) {
    LrTouch *T = ctx; Lr *r = &T->r; P a = { px, py }, b = { mv->x, mv->y };
    if (!T->comps || !have_prev || bad(r)) return;
    if (mv->arc) update_boundaries_arc(r, mv->cw ? 2 : 3, a, b, (P){ mv->cx, mv->cy });
    else update_boundaries_linear(r, mv->rapid ? 0 : 1, a, b);
}
/* CLNciFmt::add_rapid_pts 0x1800be1a0's CalcRapidPts step (formats/lathe_nci_records.md 4.6): RemoveWCSOriginFromPt on both points,
   TOOLPATHOPCLASS::CalcRapidPts 0x1801d8dd0 (OpType(1); CalcRapidPtsOdId with components, BreakRapidMove without), AddWCSOriginToPt on the two
   outputs; -1 = no clear corner: FUN_1801147c0's question (add_rapid_pts_o). Returns as lathe_rapid.h says */
int lathe_touch_rapid_pts(LrTouch *T, double fx, double fy, double *tx, double *ty, double o[3][2], int *picked, char *err, size_t errn) {
    Lr *r = &T->r;
    if (T->comps && !lb_polygon_defined(&r->bc, (r->top == 0) + 0xc)) { snprintf(err, errn, "lathe rapids: CalcRapidPts with components needs the tool outline (not loaded)"); return -3; }
    P to = { *tx, *ty }, q[3]; int n = add_rapid_pts_o(r, (P){ fx, fy }, &to, q);
    if (n < 0) { snprintf(err, errn, "%s", r->err); return lathe_quit ? -4 : -3; }
    for (int i = 0; i < n; i++) { o[i][0] = q[i].x; o[i][1] = q[i].y; }
    *tx = to.x; *ty = to.y; *picked = r->picked;
    return n;
}
/* CLatheToolpath::check_backoff_collision 0x1801ce1e0, its components part (ComponentsDefined != 0): the tool polygon (TopTurret == 0) + 0xc and
   the stock polygon u4 = spindle 0: (YStatus(0) == 1) ^ !top ... (top: YStatus(0) != 1, bottom: == 1), spindle 1: 2 + the same with polygon 2; either
   undefined -> 1 (clear). Else P (the groove frame) turned by ANG degrees (RotatePt about 0), RemoveWCSOriginFromPt, * MathScale, + RThetaToXY(2 tol,
   ang) * MathScale -> Translate(tool, 0x12); Stretch(0x12, 0x13, RThetaToXY(D, ang) * MathScale, 1); 1 = clear (B2TouchesB1(0x13, u4) == 0) */
int lathe_touch_backoff_clear(LrTouch *T, double px, double py, double ang, double d) {
    Lr *r = &T->r;
    if (!T->comps) return 1;
    int u8 = (r->top == 0) + 0xc, u4;
    if (r->spindle == 0) u4 = r->top == 0 ? lb_ystatus(&r->bc, 0) == 1 : lb_ystatus(&r->bc, 0) != 1;
    else u4 = (r->top == 0 ? lb_ystatus(&r->bc, 2) == 1 : lb_ystatus(&r->bc, 2) != 1) + 2;
    if (!lb_polygon_defined(&r->bc, u8) || !lb_polygon_defined(&r->bc, u4)) return 1;
    double a = ang * 0.01745329251994329, c = cos(a), sn = sin(a);
    P v = rem_org(r, (P){ px * c - py * sn, px * sn + py * c });
    double s = S(r), t2 = r->tol * 2.0;
    xlate(r, u8, 0x12, v.x * s + t2 * c * s, v.y * s + t2 * sn * s);
    stretch(r, 0x12, 0x13, d * c * s, d * sn * s);
    return !lb_b2_touches_b1(&r->bc, 0x13, u4);
}
/* CLatheToolpath::CheckGrooveBackoffMove 0x1801cbde0(p): ComponentsDefined 0 -> 1; else Translate(the tool polygon, 0x13, p * MathScale) - p as
   given (the view frame; no RemoveWCSOriginFromPt there) - and TOOLPATHOPCLASS::RapidPointClear */
int lathe_touch_backoff_move_clear(LrTouch *T, double x, double y) {
    Lr *r = &T->r;
    if (!T->comps) return 1;
    double s = S(r);
    xlate(r, (r->top == 0) + 0xc, 0x13, s * x, s * y);
    return rapid_point_clear(r);
}
int lathe_touch_replay(LrTouch *T, const uint8_t *rec, const LfinMove *m, int nm, char *err, size_t errn) {
    double M[4]; if (!lr_plane(rec + 0x68, M)) { snprintf(err, errn, "the op's tool plane is not a lathe plane with signed unit axes"); return 0; }
    Lr *r = &T->r;
    if (r->opcode == 0x43 && r->op[0xb80] == 2) {   /* CLCutoffTp::make_cutoff_toolpath 0x1800220e0: the stock also goes to the other spindle */
        int own = r->op[0x541] == 0 ? 0 : 2, from = lb_polygon_defined(&r->bc, own) ? own : 2 - own, to = 2 - from;
        if (r->op[0x541] < 2) { lb_copy_geo(&r->bc, from, to); lb_copy_geo(&r->bc, from + 1, to + 1); }
    }
    LfinMove *v = malloc(sizeof *v * (size_t)(nm + 1)); memcpy(v, m, sizeof *v * (size_t)nm); lr_frame(M, v, nm, 0);
    int th = 0; if (r->opcode == 0x3f) for (int i = 0; i < nm; i++) if (!(v[i].ctf & 0x800)) th = i;   /* a Thread: its passes after the move to the thread start */
    if (r->opcode == 0x3f && !th) thread_replay(r, rec, 0x2938);
    for (int i = 1; i < nm && !bad(&T->r); i++) { lathe_touch_cut(T, &v[i], 1, v[i - 1].x, v[i - 1].y); if (th && i == th) thread_replay(r, rec, 0x2938); }
    free(v);
    if (bad(&T->r)) { snprintf(err, errn, "%s", T->r.err); return 0; }
    return 1;
}
void lathe_touch_close(LrTouch *T) { if (!T) return; lb_free(&T->r.bc); free(T); }

