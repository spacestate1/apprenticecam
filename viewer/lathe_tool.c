/* lathe_tool.c - Mastercam 2017 lathe tools: LATHETOOLCLASS::Make_op_tool 0x180152060 (mclathe.dll) for the part's LTL_ID
 * records, and the LATHETOOLCLASS getters it calls. Source: ~/mastercam-re/work/lathe/dump/mclathe_all.c (mclathe.dll),
 * work/lathe/mdef/mdef_all.c (mcmachinedef.dll: RotatePt 0x1800edd70, dRound 0x1800ee160). Spec: ../formats/lathe.md 8.
 * Oracle: tools/tests/lathe_tool_test.sh (the stored lathe ops' op_tool_info).
 *
 * Layout: LATHETOOLCLASS::SetInfo 0x180158390 copies the LATHETOOL record (ent +0x68, 0xa48 bytes) to this+8, so the class
 * field this+X = body +(X - 8); for tool types 0 / 3 it copies body +0xa8 (this+0xb0) into the INSERTCLASS at this+0xad8
 * (INSERTCLASS::InfoPtr 0x1801501a0 = INSERTCLASS +8; this+0xaf0 = that insert), and body +0x318 (this+0x320) into the
 * HOLDERCLASS at this+0xb00 (HOLDERCLASS::InfoPtr 0x180150190 = +8). Units: the record holds inches; the getters' metric
 * argument (IsMetric(): the part's units) multiplies lengths by 25.4.
 *
 * Drills (type 4, LDRILLTOOLCLASS at this+0xaf8): Make_op_tool's drill branch (2026-11-28, branch lathe-new-drill; formats/lathe.md
 * 14.4); taps (DrillType > 6: Pitch / NumThreads) refused.
 * Thread tools (type 1, THDINSERTCLASS at this+0xae0, 2026-11-28, branch lathe-thread): Orient's type-1 rule, CalcToolCenter's type-1 branch
 * (ThdType 5 / 6: -FlatWidth / 2) and Make_op_tool's +0x18 pitch (IsMetric ? Pitch : 1 / Pitch = threads per inch); THDINSERT = INSERTCLASS::ThdPtr
 * 0x18015cb90 = INSERTCLASS +0x158 (SetInfo case 1 copies body +0xa8 to INSERTCLASS +8: body +0x1f8, B_THD below).
 * Refused (NOT DECODED): custom tools (type 5: CUSTOMLTOOLCLASS), B-axis ops
 * (TurningOpUsesBAxis: the machine definition's axis combination). */
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "lathe_tool.h"

#define PI 3.141592653589793
#define DEG 0.01745329251994329

static double bd(const uint8_t *b, uint32_t o) { double v; memcpy(&v, b + o, 8); return v; }
static int32_t bi(const uint8_t *b, uint32_t o) { int32_t v; memcpy(&v, b + o, 4); return v; }
static int bs(const uint8_t *b, uint32_t o) { int16_t v; memcpy(&v, b + o, 2); return v; }
static void wd(uint8_t *o, uint32_t at, double v) { memcpy(o + at, &v, 8); }
static void wi(uint8_t *o, uint32_t at, int32_t v) { memcpy(o + at, &v, 4); }
static void ws(uint8_t *o, uint32_t at, int16_t v) { memcpy(o + at, &v, 2); }

/* body offsets = LATHETOOLCLASS this+X - 8 */
#define B_SLOT 0x0          /* Slot 0x18015c9a0 (this+8) */
#define B_NAME 0x4          /* this+0xc (Make_op_tool strcpy0 0x78) */
#define B_INS 0xa8          /* the insert info (this+0xb0) */
#define B_INS_SHAPEI (B_INS + 0x50)   /* INSERTCLASS +0x58: the shape index (INSERTCLASS::Shape 0x18015c8c0) */
#define B_INS_IC (B_INS + 0x58)       /* INSERTCLASS +0x60: ICDiameter 0x14ff80 */
#define B_INS_LEN (B_INS + 0x68)      /* +0x70: Length 0x150d80 */
#define B_INS_CR (B_INS + 0x80)       /* +0x88: CornerRad 0x18014dcc0 / 0x14dce0 */
#define B_INS_MET (B_INS + 0x140)     /* +0x148: INSERTCLASS::Metric 0x152a20 (= this+0x1f0) */
#define B_TYPE (B_INS + 0x148)        /* this+0x1f8: ToolType 0x18015cd60 / INSERTCLASS::Type 0x18015ceb0 (+0x150) */
#define B_HLD 0x318         /* the holder info (this+0x320) */
#define B_HLD_SHAPEI (B_HLD + 0x60)   /* this+0x380 (HOLDERCLASS +0x68) */
#define B_HLD_L (B_HLD + 0x10c)       /* this+0x42c (Orient) */
#define B_HLD_V (B_HLD + 0x110)       /* this+0x430 (HOLDERCLASS::Vertical 0x15d610 +0x118) */
#define B_CUSTOM 0x758      /* this+0x760: custom tool (ToolType -> 5) */
#define B_TURRET 0x759      /* ActiveTurret 0x18014c2d0 */
#define B_SPINDLE 0x75a     /* ActiveSpindle 0x18014c2c0 */
#define B_TANG 0x760        /* this+0x768: the turret angle, degrees (TurretAngle 0x18015cda0) */
#define B_INV 0x768         /* Inverted 0x150bc0 */
#define B_TNUM 0x76c        /* ToolNum 0x18015ccc0 */
#define B_TOFS 0x770        /* ToolOfs(0) 0x18015ccd0 */
#define B_FAST 0x788        /* GetFastFR 0x18014e8a0: value (inch), +8 'R' per rev / else 'M' */
#define B_SLOW 0x7b8        /* GetSlowFR 0x18014ede0 */
#define B_RPM 0x7e8         /* SpdlSpeed 0x18015c9b0 (int) */
#define B_CSS 0x7ec         /* CSS 0x18014c300 */
#define B_CCW 0x800         /* IsCCW 0x150bd0 */
#define B_COOL 0x804        /* Coolant 0x14dcb0 (short) */
#define B_A1 0x810          /* this+0x818, degrees (Get_ltool_rec +0x20) */
#define B_A2 0x818          /* this+0x820 (Get_ltool_rec +0x28) */
#define B_W 0x820           /* Width 0x15d6a0 */
#define B_H 0x828           /* Height 0x14fcb0 */
#define B_COMP 0x840        /* this+0x848: CompStatus 0x14dc90 (0 -> 2), CenterComp 1, TwoPtComp 3, LTipComp 4, SharpCornerComp (v & ~2) == 0 */
#define B_STATION 0x9d8     /* ToolStation 0x18015cd10 */
/* LDRILLTOOL (LDRILLTOOLCLASS +0x998 = INSERTCLASS::DrillPtr 0x18014e0f0 = INSERTCLASS +0x158; SetInfo 0x180158390 case 4 copies body
   +0xa8 to INSERTCLASS +8, so LDRILLTOOL = body +0xa8 + 0x150): +0 DrillType 0x18014e100 (u8), +8 Diameter 0x18014e090 (x 25.4 for
   IsMetric), +0x18 TipAngle 0x18015cc00 (degrees), +0x38 NumFlutes 0x180153500 (i32), +0x60 Pitch / NumThreads (taps, not ported).
   Measured: millturn.mcam_8 slot 310 DrillType 5 dia 0.656 tip 118, slot 40 DrillType 3 dia 0.75 tip 90 (its ops 3 / 14: op +0x2e8 / +0x300) */
#define B_DRL (B_INS + 0x150)
/* THDINSERT (THDINSERTCLASS +0x998 = INSERTCLASS::ThdPtr 0x18015cb90 = INSERTCLASS +0x158, the same body bytes as LDRILLTOOL): +4 ThdType 0x18015cba0
   (i32), +8 External 0x18014e1a0 (i32), +0x10 Pitch 0x1801542d0 (inch; x 25.4 for the metric argument; < tol -> 1.0), +0x28 FlatWidth 0x18014e570,
   +0x30 FirstDOC 0x18014e520, +0x38 LastDOC 0x180150cb0, +0x40 FinPassAllowance 0x18014e290, +0x48 Pulloff 0x180154400 (lengths inch, x 25.4 for
   the metric argument; the no-argument forms by INSERTCLASS::Metric), +0x50 NSpringCuts 0x180153390 (i16) */
#define B_THD B_DRL

/* op_tool_info offsets (Make_op_tool) */
#define T_LT 0x1d8          /* the ltool_rec */

typedef struct { double x, y; } P2;
/* ltool_rec (Get_ltool_rec 0x18014f920): +0 i16 orientation, +8 radius, +0x10 width, +0x18 height, +0x20 / +0x28 the two
   insert angles (rad), +0x30 the tool centre, +0x40 / +0x50 the two edge points, +0x60 / +0x61 their flags */
typedef struct { int orient; double r, w, h, a1, a2; P2 c, pa, pb; int fa, fb; } Ltr;

/* dRound (mcmachinedef 0x1800ee160): modf; |fraction| > 0.5 rounds away from zero, else truncates */
static int d_round(double v) { double ip; double fr = modf(v, &ip); if (fabs(fr) > 0.5) { if (v > 0) return (int)(v + 1.0); v -= 1.0; } return (int)v; }
/* restrict_angle (mccore 0x1804b4440): subtract 2 pi while above HI, add 2 pi while below LO */
static void restrict_angle(double lo, double hi, double *a) { while (hi < *a) *a -= 2 * PI; while (*a < lo) *a += 2 * PI; }
/* RotatePt (mcmachinedef 0x1800edd70): P about C by A */
static P2 rotate_pt(P2 p, P2 c, double a) {
    double cs = cos(a), sn = sin(a); P2 r;
    r.x = ((p.x - c.x) * cs + c.x) - (p.y - c.y) * sn; r.y = (p.x - c.x) * sn + c.y + (p.y - c.y) * cs; return r;
}
/* is_turret_top (mccore 0x1800344b0, lathe.md 6): turrets 1, 3, 4 are top */
static int turret_top(int t) { return t == 1 || t == 3 || t == 4; }
static int tool_type(const uint8_t *b) { return b[B_CUSTOM] ? 5 : b[B_TYPE]; }

/* the LATHETOOLCLASS fields SetOpAngles 0x180159950 writes from the op (CLtlPgCmn::GetToolProperty: SetLToolAngles before Make_op_tool):
   +0xbc8 / +0xbd0 the B-axis angles (degrees), +0xbd8 the quadrant (byte), +0xbd9 the quadrant-was-set flag, +0xbdc the axis
   combination, +0xbe0 the spindle flip */
typedef struct { double bc8, bd0; int bd8, bd9, be0; int32_t bdc; } Ls;

/* ToolQuadrantToOrientMap (FUN_18028a750 ctor -> FUN_18028ad30 InitMap(o), mclathe_all.c l.462823-463260): quadrant 1..4 -> { orientation
   (GetToolOrientationByQuadrant FUN_18028abf0), offset angle in degrees (OffsetAngle FUN_18028b830) }; key 0 = { o, 0 }. InitMap clamps
   o to 1..8, both lookups clamp the quadrant to 4 (0x4056800000000000 = 90, 0x4066800000000000 = 180, 0xc0568.. = -90, 0xc0668.. = -180;
   o 1 key 4 = the shared tail LAB_18028af28: 90). The same table as lathe_toolgeo.c's qmap. */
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
static int qmap_orient(int o, int q) { o = qclamp_o(o); if (4 < q) q = 4; return q == 0 ? o : qmap[o][q - 1].o; }
static double qmap_angle(int o, int q) { o = qclamp_o(o); if (4 < q) q = 4; return q == 0 ? 0.0 : qmap[o][q - 1].a; }

/* LATHETOOLCLASS::CanForceTurningOrient 0x18014da80: thread (1) holder A / i / I, groove (2) holder I / F, boring bar (3) -> 1; others 0
   (custom tools never reach here) */
static int can_force_turning(const uint8_t *b) {
    int ty = tool_type(b), H = b[B_HLD + 1 + bi(b, B_HLD_SHAPEI)];
    if (ty == 1) return H == 'A' || H == 'i' || H == 'I';
    if (ty == 2) return H == 'I' || H == 'F';
    return ty == 3;
}

/* LATHETOOLCLASS::Orient 0x180153db0 (P1, P2, P3) -> ModifyOrient 0x180152a50 (o, P1, 0, P2, P3): P3 selects ModifyToolOrientAutomatic
   0x180152a90, else ModifyToolOrientWithUserDefinedQuadrant 0x1801531f0. Tool types 0 / 1 / 2 / 3 / 4 (5 never reaches here). */
static const short tbl_inv[9] = { 1, 3, 4, 1, 2, 7, 8, 5, 6 };     /* DAT_18030fc58 (the automatic one's local_80) */
static const short tbl_cw[9] = { 1, 2, 1, 4, 3, 6, 5, 8, 7 };      /* DAT_18030fc70 (local_68) */
static const short tbl_sp[9] = { 1, 2, 1, 4, 3, 6, 5, 8, 7 };      /* DAT_18030fc88 (local_98) */
static int orient_s(const uint8_t *b, const LtCtx *cx, const Ls *s, int p1, int p2, int p3) {
    int ty = tool_type(b), H = b[B_HLD + 1 + bi(b, B_HLD_SHAPEI)], L = bi(b, B_HLD_L) != 0, V = bi(b, B_HLD_V) != 0, o = 1;
    int grooveIF = (H == 'I' || H == 'F');
    /* Orient 0x180153db0 case 1 (thread): ((char)H + 0xbf) & 0xd7 == 0 and H != 'a' (H = 'A' / 'I' / 'i') -> the groove I / F branch, else type 0's */
    int thdA = ty == 1 && ((((unsigned)(int8_t)H + 0xbfu) & 0xd7u) == 0) && H != 'a';
    if (ty == 1) { ty = thdA ? 2 : 0; grooveIF = thdA; }
    if (!turret_top(b[B_TURRET])) {
        if (ty == 2 && grooveIF) o = V ? 6 - L : L + 1;                  /* LAB_180153f90 */
        else if (ty == 0 || ty == 2) o = V ? 4 - L : L + 7;
        else if (ty == 3) { if (!V) o = H == 'X' ? 6 - L : L + 5; else o = H == 'X' ? L + 1 : 2 - L; if (p1 && 4 < o) o -= 4; }
        else if (ty == 4) o = V ? 4 : 8;
        else o = 4;
    } else {
        if (ty == 2 && grooveIF) o = V ? L + 7 : 4 - L;                  /* LAB_180153e49 */
        else if (ty == 0 || ty == 2) o = V ? L + 1 : 6 - L;
        else if (ty == 3) { if (!V) { o = H == 'X' ? L + 7 : 8 - L; if (p1) o -= 4; } else o = H != 'X' ? L + 3 : 4 - L; }
        else if (ty == 4) o = V ? 1 : 5;
        else o = 1;
    }
    /* both modifiers start alike: Inverted, IsCCW == 0, ActiveSpindle (the tables above) */
    if (b[B_INV]) o = tbl_inv[o];
    if (!bi(b, B_CCW)) o = tbl_cw[o];
    if (b[B_SPINDLE]) o = tbl_sp[o];
    /* UpdateOrientFromOrientAngle 0x18015d360 (o, P1, 0): |+0xbd0| > 90 -> CanForceTurningOrient && P1 ? 1->4 2->3 3->2 4->1 5->6 6->5 7->8
       8->7 : 1->2 2->1 3->4 4->3 5->8 6->7 7->6 8->5 */
    if (90.0 < fabs(s->bd0) && o >= 1 && o <= 8) {
        static const short forced[9] = { 0, 4, 3, 2, 1, 6, 5, 8, 7 }, plain[9] = { 0, 2, 1, 4, 3, 8, 7, 6, 5 };
        o = (can_force_turning(b) && p1) ? forced[o] : plain[o];
    }
    if (p3) {
        /* ModifyToolOrientAutomatic 0x180152a90: the machine group (LToolMachineGroup(+0x9e4) or OMgetActiveMachineGroup), its machine,
           AxisCombinationFromID(+0xbdc, 0), GroupByClass(2): any missing -> o (LtCtx.auto_grp 0). a0 = +0xbc8 + +0x768 (degrees); when
           |tol| <= |a0|: bVar2 = !(MatchParams(2, 0x3e9) || MatchParams(2, 0x3eb)), a0 in radians restricted to [0, 2 pi] and snapped to
           0 / pi/2 / pi / 3pi/2 within tol, then the switch below; last the +0xbe0 flip (DAT_18030fc88) */
        if (cx->auto_grp == 0) return o;
        double a0 = s->bc8 + bd(b, B_TANG), t = fabs(cx->tol); int s8 = o, bv2 = cx->auto_grp == 2;
        const double H1 = 1.570796326794896, H2 = 3.141592653589793, H3 = 4.71238898038469;
        if (t <= fabs(a0 - 0.0)) {
            a0 *= 0.01745329251994329; restrict_angle(0.0, 6.283185307179586, &a0);
            if (fabs(a0 - 0.0) < t || fabs(a0 - 6.283185307179586) < t) a0 = 0.0;
            else if (fabs(a0 - H1) < t) a0 = H1;
            else if (fabs(a0 - H2) < t) a0 = H2;
            else if (fabs(a0 - H3) < t) a0 = H3;
            /* cases 1..4: [pi/2, pi) -> A; == pi (within tol) -> B; (pi, 3pi/2] -> C */
            static const short A4[5] = { 0, 6, 7, 8, 5 }, B4[5] = { 0, 3, 4, 1, 2 }, C4[5] = { 0, 8, 5, 6, 7 };
            /* cases 5..8, "first" tests: [pi/2, pi) -> P, [pi, 3pi/2) -> Q, == 3pi/2 -> R; "second" tests: == pi/2 -> P, (pi/2, pi] -> Q,
               (pi, 3pi/2] -> R. 5 / 8 take the first with bVar2, 6 / 7 the first without */
            static const short P8[9] = { 0, 0, 0, 0, 0, 2, 3, 4, 1 }, Q8[9] = { 0, 0, 0, 0, 0, 7, 8, 5, 6 }, R8[9] = { 0, 0, 0, 0, 0, 4, 1, 2, 3 };
            if (o >= 1 && o <= 4) {
                if (H1 <= a0 && a0 < H2) s8 = A4[o];
                else if (fabs(a0 - H2) < t) s8 = B4[o];
                else if (H2 < a0 && a0 <= H3) s8 = C4[o];
            } else if (o >= 5 && o <= 8) {
                int first = (o == 5 || o == 8) ? bv2 : !bv2;
                if (first) {
                    if (H1 <= a0 && a0 < H2) s8 = P8[o];
                    else if (H2 <= a0 && a0 < H3) s8 = Q8[o];
                    else if (fabs(a0 - H3) < t) s8 = R8[o];
                } else {
                    if (fabs(a0 - H1) < t) s8 = P8[o];
                    else if (H1 < a0 && a0 <= H2) s8 = Q8[o];
                    else if (H2 < a0 && a0 <= H3) s8 = R8[o];
                }
            }
        }
        if (s->be0 && s8 >= 1 && s8 <= 8) s8 = tbl_sp[s8];
        return s8;
    }
    /* ModifyToolOrientWithUserDefinedQuadrant (P2 = its param_4): +0xbdc != 0 and P2 -> the quadrant +0xbd8's orientation
       (ToolQuadrantToOrientMap(o).GetToolOrientationByQuadrant(+0xbd8); +0xbd8 0 keeps o), then the +0xbe0 flip */
    if (s->bdc != 0 && p2) {
        int s3 = s->bd8 ? qmap_orient(o, s->bd8) : o;
        o = s3;
        if (s->be0 && s3 >= 1 && s3 <= 8) o = tbl_sp[s3];
    }
    return o;
}
/* QuadrantFromOrientation 0x180154450: Orient(1, 1, 1) 1 / 5 -> 1, 2 / 6 -> 2, 3 / 7 -> 3, 4 / 8 -> 4 (else the assert's 0) */
static int quadrant_from_orient(const uint8_t *b, const LtCtx *cx, const Ls *s) {
    switch (orient_s(b, cx, s, 1, 1, 1)) {
    case 1: case 5: return 1;
    case 2: case 6: return 2;
    case 3: case 7: return 3;
    case 4: case 8: return 4;
    default: return 0;
    }
}
/* SetOpAngles 0x180159950 (operation &): TurningOpUsesBAxis (LtCtx.b_axis) -> +0xbc8 = op +0x520, +0xbd0 = op +0x528, +0xbd9 = op +0x531;
   +0xbd9 0 -> +0xbd8 = QuadrantFromOrientation (with the +0xbe0 an earlier call left, LtCtx.prev_be0), else op +0x530; +0xbe0 = 0. Not B
   axis: +0xbc8 = +0xbd0 = 0, the two bytes +0xbd8 / +0xbd9 = 0, +0xbe0 = op +0x2b3. Both: +0xbdc = op +0x11bc. (QuadrantFromOrientation
   runs before +0xbdc is written, on the combination an earlier call left; Get_ltool_rec recomputes the quadrant with the op's, so the op's
   is used for both here.) */
static Ls set_op_angles(const uint8_t *b, const LtCtx *cx) {
    Ls s; memset(&s, 0, sizeof s);
    s.bdc = cx->op_axis_combo;
    if (cx->b_axis) {
        s.bc8 = cx->op_520; s.bd0 = cx->op_528; s.bd9 = cx->op_531; s.be0 = cx->prev_be0;
        s.bd8 = s.bd9 == 0 ? quadrant_from_orient(b, cx, &s) : cx->op_530;
        s.be0 = 0;
    } else s.be0 = cx->op_flip;
    return s;
}
static int orient(const uint8_t *b, const LtCtx *cx, int p1, int p2) { Ls s = set_op_angles(b, cx); return orient_s(b, cx, &s, p1, p2, 0); }

/* LATHETOOLCLASS::CalcToolCenter 0x18014d0f0 (types 0 / 1 / 2 / 3 / 4); inches */
static int calc_tool_center(const uint8_t *b, const LtCtx *cx, const Ls *s, P2 *c, char *err, size_t errn) {
    int comp = bi(b, B_COMP), ty = tool_type(b);
    double cr = bd(b, B_INS_CR) * (bi(b, B_INS_MET) ? 25.4 : 1.0);      /* INSERTCLASS::CornerRad() (insert units) */
    double a = 0, rr = 0;
    c->x = c->y = 0;
    if (comp == 1) return 1;                               /* CenterComp: (0, 0) */
    if (ty == 0 || ty == 3) {
        a = cr; rr = cr;
        int ishape = 0; {                                  /* INSERTCLASS::Shape 0x18015c8c0 (insert types 1 'T', 4 'D' do not occur for 0 / 3) */
            int idx = bi(b, B_INS_SHAPEI), len = (int)strnlen((const char *)b + B_INS + 1, 0x40);
            ishape = idx < len ? b[B_INS + 1 + idx] : 'Z';
        }
        if (comp == 3 && (ishape == 'P' || ishape == 'H' || ishape == 'O')) {
            snprintf(err, errn, "two-point tool compensation with this insert shape is not supported yet"); return 0;   /* P / H / O insert, CalcToolCenter 0x18014d0f0 NOT PORTED */
        }
        if (comp == 4) a = 0;                              /* LTipComp */
    } else if (ty == 2) {
        if (comp != 4) a = cr;
        else { snprintf(err, errn, "a groove tool with this compensation point is not supported yet"); return 0; }   /* lead-tip compensation, CalcToolCenter 0x18014d0f0 NOT PORTED */
        rr = cr;
    } else if (ty == 1) {                                  /* THDINSERTCLASS::ThdType 5 / 6: FlatWidth() * -0.5, else 0; rr = CornerRad() */
        int tt = bi(b, B_THD + 4);
        a = (tt == 5 || tt == 6) ? bd(b, B_THD + 0x28) * (bi(b, B_INS_MET) ? 25.4 : 1.0) * -0.5 : 0.0;
        rr = cr;
    } else if (ty == 4) {
        a = 0; rr = 0;                                     /* CalcToolCenter: no branch for type 4 - the centre offsets stay 0 */
    } else { snprintf(err, errn, "lathe tools of type %d are not supported yet", ty); return 0; }
    switch (orient_s(b, cx, s, 1, 1, 0)) {
    case 1: c->x = a; c->y = rr; break;
    case 2: c->x = -a; c->y = rr; break;
    case 3: c->x = -a; c->y = -rr; break;
    case 4: c->x = a; c->y = -rr; break;
    case 5: c->x = rr; c->y = a; break;
    case 6: c->x = -rr; c->y = a; break;
    case 7: c->x = -rr; c->y = -a; break;
    default: c->x = rr; c->y = -a; break;
    }
    /* then the quadrant +0xbd8 (B axis) replaces it, each case by Orient(1, 1, 0) > 4 (CalcToolCenter's tail, LAB_18014d617) */
    {
        int o = orient_s(b, cx, s, 1, 1, 0);
        switch (s->bd8) {
        case 1: if (4 < o) { c->x = rr; c->y = a; } else { c->x = a; c->y = rr; } break;
        case 2: if (4 < o) { c->x = -rr; c->y = a; } else { c->x = -a; c->y = rr; } break;
        case 3: if (4 < o) { c->x = -rr; c->y = -a; } else { c->x = -a; c->y = -rr; } break;
        case 4: if (4 < o) { c->x = rr; c->y = -a; } else { c->x = a; c->y = -rr; } break;
        default: break;
        }
    }
    /* SetToolCenter 0x18015abf0 stores c / 25.4 for a metric insert and GetToolCenter multiplies back: inches here */
    if (bi(b, B_INS_MET)) { c->x /= 25.4; c->y /= 25.4; }
    return 1;
}

/* FUN_1801c20e0 / FUN_1801c2290: the two edge points from the width / height and the insert angles */
static const double eb[9] = { 0, 0, PI, PI, 0, 1.570796326794896, 1.570796326794896, 4.71238898038469, 4.71238898038469 };
static const double es[9] = { 0, 1, -1, 1, -1, -1, 1, -1, 1 };
static int clamp18(int o) { return o < 1 ? 1 : 8 < o ? 8 : o; }
static void edge_a(Ltr *t, double tol) {               /* FUN_1801c20e0 */
    int s = clamp18(t->orient);
    double ang = es[s] * t->a1 + eb[s], cs = cos(ang), sn = sin(ang), w = t->w - t->r * 2.0;
    double den = fabs(t->orient < 5 ? cs : sn);            /* the divisor's sign bit cleared (& 0x7fffffff) */
    if (den < 1e-6) den = 1.0;
    if (w <= tol) { t->fa = 0; return; }
    t->fa = 1; t->pa.y = w * -(sn / den); t->pa.x = w * -(cs / den);
}
static void edge_b(Ltr *t, double tol) {               /* FUN_1801c2290 */
    if (t->h == 0.0 || t->a2 < t->a1) { t->fb = 0; return; }
    int s = clamp18(t->orient);
    double ang = t->a2 * es[s] + eb[s], cs = cos(ang), sn = sin(ang), h = t->h - t->r * 2.0;
    double den = fabs(t->orient < 5 ? sn : cs);            /* the divisor's sign bit cleared */
    if (den < 1e-6) den = 1.0;
    if (h <= tol) { t->fb = 0; return; }
    t->fb = 1; t->pb.y = h * -(sn / den); t->pb.x = h * -(cs / den);
}

/* Get_ltool_rec 0x18014f920: +0xbd8 != 0 and +0xbd9 == 0 -> +0xbd8 = QuadrantFromOrientation first (S updated) */
static int get_ltool_rec(const uint8_t *b, const LtCtx *cx, Ls *s, Ltr *t, char *err, size_t errn) {
    double m = cx->metric ? 25.4 : 1.0; int ty = tool_type(b);
    memset(t, 0, sizeof *t);
    if (s->bd8 != 0 && s->bd9 == 0) s->bd8 = quadrant_from_orient(b, cx, s);
    t->orient = orient_s(b, cx, s, ty != 3, 1, 0);
    t->r = ty == 4 ? bd(b, B_DRL + 8) * m * 0.5            /* type 4: LDRILLTOOLCLASS::Diameter(IsMetric()) * 0.5 */
                   : bd(b, B_INS_CR) * m;                  /* INSERTCLASS::CornerRad(IsMetric()) (types 0 / 2 / 3) */
    t->w = bd(b, B_W) * m; t->h = bd(b, B_H) * m;
    t->a1 = bd(b, B_A1) * DEG; t->a2 = bd(b, B_A2) * DEG;
    P2 c; if (!calc_tool_center(b, cx, s, &c, err, errn)) return 0;
    t->c.x = c.x * m; t->c.y = c.y * m;                     /* GetToolCenter(IsMetric()) 0x18014ef40 */
    edge_a(t, cx->tol); edge_b(t, cx->tol);
    return 1;
}

/* TurretAngle(1, 1) 0x18015cda0: (+0x768 + +0xbc8 + ToolQuadrantToOrientMap(Orient(1, 0, 0)).OffsetAngle(+0xbd8) (FUN_18028b830)) in
   radians */
static double turret_angle(const uint8_t *b, const LtCtx *cx, const Ls *s) {
    return (bd(b, B_TANG) + s->bc8 + qmap_angle(orient_s(b, cx, s, 1, 0, 0), s->bd8)) * DEG;
}

/* Rotate_ltool_rec 0x180154c00 */
static void rotate_ltool_rec(const uint8_t *b, const LtCtx *cx, const Ls *s, Ltr *t) {
    double ta = turret_angle(b, cx, s);
    P2 piv = { 0, 0 }, qa = { 0, 0 }, qb = { 0, 0 };
    int comp = bi(b, B_COMP);
    if ((comp & ~2) == 0) piv = t->c;                      /* SharpCornerComp 0x15c940 */
    int bit = t->orient >= 0 && t->orient < 8 && ((0xb4u >> t->orient) & 1);   /* orientations 2, 4, 5, 7 */
    if (t->fa) {
        P2 d = { t->c.x - t->pa.x, t->c.y - t->pa.y }; qa = rotate_pt(d, piv, ta);
        t->a1 = bit ? t->a1 - ta : ta + t->a1; restrict_angle(-PI, PI, &t->a1);
    }
    if (t->fb) {
        P2 d = { t->c.x - t->pb.x, t->c.y - t->pb.y }; qb = rotate_pt(d, piv, ta);
        t->a2 = bit ? t->a2 - ta : ta + t->a2; restrict_angle(-PI, PI, &t->a2);
    }
    t->c = rotate_pt(t->c, piv, ta);
    if (t->fa) { t->pa.x = t->c.x - qa.x; t->pa.y = t->c.y - qa.y; t->w = fabs(t->orient < 5 ? t->pa.x : t->pa.y) + t->r * 2.0; }
    if (t->fb) { t->pb.x = t->c.x - qb.x; t->pb.y = t->c.y - qb.y; t->h = fabs(t->orient < 5 ? t->pb.y : t->pb.x) + t->r * 2.0; }
}

/* GetXlateVector 0x18017fe80: CompStatus 3 (two-point) -> minus the corner of the rotated tool's box (the centre and the two
   edge points, each grown by the radius) picked by Orient(1, 1, 0); else (0, 0) */
static int xlate_vector(const uint8_t *b, const LtCtx *cx, Ls *s, P2 *v, char *err, size_t errn) {
    v->x = v->y = 0;
    int comp = bi(b, B_COMP); if (comp == 0) comp = 2;
    if (comp != 3) return 1;
    Ltr t; if (!get_ltool_rec(b, cx, s, &t, err, errn)) return 0;
    rotate_ltool_rec(b, cx, s, &t);
    P2 p[3] = { t.c, t.fa ? (P2){ t.c.x - t.pa.x, t.c.y - t.pa.y } : t.c, t.fb ? (P2){ t.c.x - t.pb.x, t.c.y - t.pb.y } : t.c };
    double mnx = 1e30, mny = 1e30, mxx = -1e30, mxy = -1e30;
    for (int k = 0; k < 3; k++) {
        if (p[k].x - t.r < mnx) mnx = p[k].x - t.r;
        if (mxx < p[k].x + t.r) mxx = p[k].x + t.r;
        if (p[k].y - t.r < mny) mny = p[k].y - t.r;
        if (mxy < p[k].y + t.r) mxy = p[k].y + t.r;
    }
    switch (orient_s(b, cx, s, 1, 1, 0)) {
    case 2: case 6: v->x = -mxx; v->y = -mny; break;
    case 3: case 7: v->x = -mxx; v->y = -mxy; break;
    case 4: case 8: v->x = -mnx; v->y = -mxy; break;
    default: v->x = -mnx; v->y = -mny; break;
    }
    return 1;
}

int lt_tool_xlate_vector(const uint8_t *b, uint32_t n, const LtCtx *cx, double v[2], char *err, size_t errn) {
    v[0] = v[1] = 0;
    if (!b || n < LT_BODY_SIZE) { snprintf(err, errn, "lathe tool: record shorter than 0x%x bytes", LT_BODY_SIZE); return 0; }
    Ls s = set_op_angles(b, cx); P2 xv;
    if (!xlate_vector(b, cx, &s, &xv, err, errn)) return 0;
    v[0] = xv.x; v[1] = xv.y; return 1;
}
int lt_make_op_tool(const uint8_t *b, uint32_t n, const LtCtx *cx, uint8_t *o, char *err, size_t errn) {
    if (!b || n < LT_BODY_SIZE) { snprintf(err, errn, "lathe tool: record shorter than 0x%x bytes", LT_BODY_SIZE); return 0; }
    int ty = tool_type(b);
    if (ty == 5) { snprintf(err, errn, "custom lathe tools are not supported here yet"); return 0; }   /* CUSTOMLTOOLCLASS NOT DECODED */
    if (ty == 4 && b[B_DRL] > 6) { snprintf(err, errn, "taps (drill type %d) are not supported here yet", b[B_DRL]); return 0; }   /* DrillType > 6: Make_op_tool's Pitch / NumThreads branch NOT PORTED */
    if (ty != 0 && ty != 1 && ty != 4 && ty != 2 && ty != 3) { snprintf(err, errn, "lathe tool: tool type %d unknown", ty); return 0; }
    int met = cx->metric != 0; double m = met ? 25.4 : 1.0;
    memset(o, 0, LT_OPTOOL_SIZE); wi(o, 0x268, (int32_t)cx->keep_268);       /* memset 0x288, +0x268 kept */
    ws(o, 4, (int16_t)ty);                                 /* ToolType(0, 1): not custom -> body +0x1f0 */
    wi(o, 0x264, bi(b, B_SLOT)); wi(o, 0x25c, bi(b, B_STATION)); wi(o, 0, bi(b, B_TNUM)); wi(o, 0x2c, bi(b, B_TOFS));
    ws(o, 0x50, (int16_t)bs(b, B_COOL));
    o[0x258] = (uint8_t)met;
    wi(o, 0x270, 0x100);
    if (cx->machine_group) wi(o, 0x274, cx->machine_group);
    o[0x260] = b[B_TURRET]; o[0x261] = b[B_SPINDLE];
    int rpm = (met && bi(b, B_CSS)) ? d_round(bi(b, B_RPM) * 0.3048) : d_round(bi(b, B_RPM));   /* SpdlSpeed(IsMetric()) */
    wi(o, 0x48, bi(b, B_CCW) ? rpm : -rpm);
    o[0x4d] = (uint8_t)bi(b, B_CSS);
    double ff = bd(b, B_FAST) * m, sf = bd(b, B_SLOW) * m;   /* GetFastFR / GetSlowFR: 'R' -> negated */
    wd(o, 0x30, b[B_FAST + 8] == 'R' ? -ff : ff); wd(o, 0x38, b[B_SLOW + 8] == 'R' ? -sf : sf);
    memcpy(o + 0x56, b + B_NAME, 0x77); o[0x56 + 0x77] = 0;  /* strcpy0(.., 0x78) */
    Ls s = set_op_angles(b, cx);                           /* SetLToolAngles (the caller's, before Make_op_tool) */
    Ltr t; if (!get_ltool_rec(b, cx, &s, &t, err, errn)) return 0;
    rotate_ltool_rec(b, cx, &s, &t);
    P2 xv; if (!xlate_vector(b, cx, &s, &xv, err, errn)) return 0;   /* Xlate_t_center 0x18015dce0 */
    t.c.x += xv.x; t.c.y += xv.y;
    uint8_t *L = o + T_LT;
    ws(L, 0, (int16_t)t.orient); wd(L, 8, t.r); wd(L, 0x10, t.w); wd(L, 0x18, t.h); wd(L, 0x20, t.a1); wd(L, 0x28, t.a2);
    wd(L, 0x30, t.c.x); wd(L, 0x38, t.c.y);
    if (t.fa) { wd(L, 0x40, t.pa.x); wd(L, 0x48, t.pa.y); }
    if (t.fb) { wd(L, 0x50, t.pb.x); wd(L, 0x58, t.pb.y); }
    L[0x60] = (uint8_t)t.fa; L[0x61] = (uint8_t)t.fb;
    if (ty != 4) {                                         /* ToolType(1, 0) != 4: +0x10 = the ltool_rec's radius (+0x1e0) */
        wd(o, 0x10, t.r);
        if (ty == 1) {                                     /* thread: +0x18 = IsMetric ? Pitch(1) : 1 / Pitch(0) (Pitch < tol -> 1.0) */
            double pi = bd(b, B_THD + 0x10) * m; if (pi < cx->tol) pi = 1.0;
            wd(o, 0x18, met ? pi : 1.0 / pi);
        }
        return 1;
    }
    /* Make_op_tool 0x180152060, ToolType(1, 0) == 4: +8 = Diameter(IsMetric()); +0x10 = DrillType 5 ? INSERTCLASS::CornerRad(IsMetric()) of
       the drill's INSERTCLASS : 0; +6 = |+0x10| < tol ? 0 : |+0x10 - dia / 2| < tol ? 2 : 1; +0x52 = NumFlutes; +0x20 = TipAngle(0) (deg) */
    double dia = bd(b, B_DRL + 8) * m, r10 = b[B_DRL] == 5 ? bd(b, B_INS_CR) * m : 0.0;
    wd(o, 8, dia); wd(o, 0x10, r10);
    ws(o, 6, (int16_t)(fabs(r10 - 0.0) < fabs(cx->tol) ? 0 : fabs(r10 - dia * 0.5) < fabs(cx->tol) ? 2 : 1));
    ws(o, 0x52, (int16_t)bi(b, B_DRL + 0x38));
    wd(o, 0x20, bd(b, B_DRL + 0x18));
    return 1;
}

int lt_info(const uint8_t *b, uint32_t n, LtInfo *o) {
    memset(o, 0, sizeof *o);
    if (!b || n < LT_BODY_SIZE) return 0;
    o->slot = bi(b, B_SLOT); o->tool_num = bi(b, B_TNUM); o->station = bi(b, B_STATION); o->offset = bi(b, B_TOFS);
    o->type = tool_type(b); o->turret = b[B_TURRET]; o->spindle = b[B_SPINDLE]; o->nose_r = o->type == 4 ? 0.0 : bd(b, B_INS_CR);
    o->group = bi(b, 0x9dc);
    memcpy(o->name, b + B_NAME, 0x78); o->name[0x78] = 0;
    return 1;
}

/* ToolPrmBase::ToolOrientChanged 0x1801b5960 (FacePgPrm::UpdateCtrlData 0x1801b5d10 after SetLToolAngles): PREV = PrvTool (the op's
   op_tool_info before the pick: ToolPrmBase::SetPrvTool in CLtlPgCmn::GetToolProperty); FIRST_CALL = this[0x30] still 0.
   prev slot (+0x264) 0 -> 1; else NEW = Make_op_tool; not the first call: (slot differs or (|prev +0x240 - LATHETOOLCLASS +0xbc8|
   < tol and |prev +0x248 - +0xbd0| < tol and prev +0x250 (0 when prev +0x251 is 0) == (+0xbd9 ? +0xbd8 : 0))) -> the ltool
   orientations (+0x1d8) differ; otherwise 1. The first call: 1. (+0xbc8 .. +0xbd9: SetOpAngles' state as Make_op_tool left it, lt_op_angles.) */
int lt_orient_changed(const uint8_t *prev, const uint8_t *b, uint32_t n, const LtCtx *cx, int first_call, char *err, size_t errn) {
    int32_t ps; memcpy(&ps, prev + 0x264, 4);
    if (ps == 0) return 1;
    uint8_t nw[LT_OPTOOL_SIZE];
    if (!lt_make_op_tool(b, n, cx, nw, err, errn)) return -1;
    if (first_call) return 1;
    int32_t ns; memcpy(&ns, nw + 0x264, 4);
    double c8 = 0, d0 = 0; int q8 = 0, q9 = 0; lt_op_angles(b, n, cx, &c8, &d0, &q8, &q9);
    double a0 = bd(prev, 0x240), a1 = bd(prev, 0x248); int q = prev[0x251] ? prev[0x250] : 0;
    if (ps != ns || (fabs(a0 - c8) < cx->tol && fabs(a1 - d0) < cx->tol && q == (q9 ? q8 : 0))) return bs(prev, 0x1d8) != bs(nw, 0x1d8);
    return 1;
}

/* LATHETOOLCLASS::LHTool 0x180150bf0: Orient(0, 1, 0) is 2, 3, 6 or 7 */
static int lh_tool(const uint8_t *b, const LtCtx *cx) { int o = orient(b, cx, 0, 1); return o == 2 || o == 3 || o == 6 || o == 7; }

/* FacePgPrm::SetDefaultCC 0x1801b5460 (the Face page's comp direction combo, op +0x56a): v = (op +0x1210 != 0) for a right-hand
   tool on the top turret or a left-hand tool on the bottom one, else (op +0x1210 == 0); only when the combo index (*CUR_INDEX) < 2:
   *CUR_INDEX = v, op +0x56a = v. Returns 1 when written. (Its SetOpAngles(cur_op) is undone at the end: no state change.) */
int lt_face_default_cc(const uint8_t *b, uint32_t n, const LtCtx *cx, int away_from_center, int *cur_index, int *op56a) {
    if (!b || n < LT_BODY_SIZE || tool_type(b) == 5) return 0;     /* Orient of a custom tool: CUSTOMLTOOLCLASS NOT DECODED */
    int lh = lh_tool(b, cx), top = turret_top(b[B_TURRET]);
    int v = (lh ? !top : top) ? (away_from_center != 0) : (away_from_center == 0);
    if (*cur_index >= 2) return 0;
    *cur_index = v; *op56a = v;
    return 1;
}

/* LATHETOOLCLASS::IDTool 0x18014ffb0 (PARAM = its char argument): ToolType(1, 0) 4 (drill) -> 1; bottom turret: Orient(1, 1, 0) 1 / 2, or
   with PARAM Orient(0, 1, 0) 5 / 6; top turret: Orient(1, 1, 0) 3 / 4, or with PARAM Orient(0, 1, 0) 7 / 8. Custom tools: 0 = refused */
int lt_id_tool(const uint8_t *b, uint32_t n, const LtCtx *cx, int param, int *out) {
    if (!b || n < LT_BODY_SIZE || tool_type(b) == 5) return 0;      /* Orient of a custom tool: CUSTOMLTOOLCLASS NOT DECODED */
    if (tool_type(b) == 4) { *out = 1; return 1; }
    int o = orient(b, cx, 1, 1), o2 = orient(b, cx, 0, 1);
    if (!turret_top(b[B_TURRET])) *out = o == 1 || o == 2 || (param && (o2 == 5 || o2 == 6));
    else *out = o == 3 || o == 4 || (param && (o2 == 7 || o2 == 8));
    return 1;
}
/* ToolPrmBase::DefaultCCFromCutDir 0x1801b34b0 (CUTDIR = the finish direction index, op +0x1348): o = Orient(1, 1, 0); cutdir 0 / 1 ->
   1 for o 1 / 3 / 5 / 7, 0 for 2 / 4 / 6 / 8; cutdir 2 -> ((o - 1) & ~5) != 0; cutdir 3 -> ((o - 1) & ~5) == 0; anything else 4.
   0 = refused (custom tool) */
int lt_default_cc_from_cutdir(const uint8_t *b, uint32_t n, const LtCtx *cx, int cutdir, int *out) {
    if (!b || n < LT_BODY_SIZE || tool_type(b) == 5) return 0;
    int o = orient(b, cx, 1, 1);
    *out = 4;
    if (cutdir >= 0 && cutdir < 2) { if (o >= 1 && o <= 8) *out = (o & 1) ? 1 : 0; }
    else if (cutdir == 2) *out = (((unsigned)(o - 1)) & ~5u) != 0;
    else if (cutdir == 3) *out = (((unsigned)(o - 1)) & ~5u) == 0;
    return 1;
}
/* Orient(1, 1, 0) and TopTurret (ThreadShapePgPrm::UpdateCtrlData 0x1801b6250). 0 = refused (custom tool) */
int lt_orient_top(const uint8_t *b, uint32_t n, const LtCtx *cx, int *o, int *top) {
    if (!b || n < LT_BODY_SIZE || tool_type(b) == 5) return 0;
    *o = orient(b, cx, 1, 1); *top = turret_top(b[B_TURRET]);
    return 1;
}
/* GrooveShapePgPrm::CalcGrooveAngle 0x1801b32b0 on the angle *A (degrees): Orient(1, 1, 0) 1 / 2 -> 90, 3 / 4 -> -90, 5 / 8 -> 0, 6 / 7 -> 180,
   other: unchanged; then (ADD_TURRET: not OpIsEasy / OpIsCanned) + TurretAngle(0, 1) = +0x768 in degrees (its +0xbc8 / OffsetAngle terms 0, as
   turret_angle); wrapped: below -180 -> +360 until >= -180, above 180 -> -360. 0 = a custom tool (Orient not ported for it) */
int lt_groove_angle(const uint8_t *b, uint32_t n, const LtCtx *cx, int add_turret, double *a) {
    if (!b || n < LT_BODY_SIZE || tool_type(b) == 5) return 0;
    switch (orient(b, cx, 1, 1)) {
    case 1: case 2: *a = 90.0; break;
    case 3: case 4: *a = -90.0; break;
    case 5: case 8: *a = 0.0; break;
    case 6: case 7: *a = 180.0; break;
    default: break;
    }
    if (add_turret) *a += bd(b, B_TANG);
    if (*a <= -180.0 && *a != -180.0) do *a += 360.0; while (*a < -180.0);
    while (180.0 < *a) *a -= 360.0;
    return 1;
}
/* ToolType() as EnableControls / UpdateCutParams read it (5 = custom, else body +0x1f0) */
/* LATHETOOLCLASS::ODTool 0x180153810 (PARAM): ToolType(1, 0) == 4 -> 0; TopTurret == 0: Orient(1, 1, 0) 3 / 4 -> 1, else (PARAM) Orient(0, 1, 0)
   7 / 8; top: Orient(1, 1, 0) 1 / 2 -> 1, else (PARAM) Orient(0, 1, 0) 5 / 6. Also Orient(P1, 1, 0) itself. 0 = refused (custom tool) */
int lt_od_tool(const uint8_t *b, uint32_t n, const LtCtx *cx, int param, int *out) {
    if (!b || n < LT_BODY_SIZE || tool_type(b) == 5) return 0;
    *out = 0;
    if (tool_type(b) == 4) return 1;
    int o = orient(b, cx, 1, 1), o2 = orient(b, cx, 0, 1);
    if (!turret_top(b[B_TURRET])) *out = o == 3 || o == 4 || (param && (o2 == 7 || o2 == 8));
    else *out = o == 1 || o == 2 || (param && (o2 == 5 || o2 == 6));
    return 1;
}
int lt_orient(const uint8_t *b, uint32_t n, const LtCtx *cx, int p1, int *o) {
    if (!b || n < LT_BODY_SIZE || tool_type(b) == 5) return 0;
    *o = orient(b, cx, p1, 1); return 1;
}
int lt_turret_top(const uint8_t *b, uint32_t n) { return (!b || n < LT_BODY_SIZE) ? 0 : turret_top(b[B_TURRET]); }   /* is_turret_top(ActiveTurret 0x18014c2d0) */
int lt_tool_type(const uint8_t *b, uint32_t n) { return (!b || n < LT_BODY_SIZE) ? -1 : tool_type(b); }

/* IntelliSetEEVector 0x1801b4860 (ToolPrmBase::SetEEVectors 0x1801b56e0: WHICH 0 = op +0x1218, 1 = op +0x1288; skipped when the op
   is canned (OpIsCanned) or OKToUpdate 0x1801b5140 fails: op +0x531 != 0). |V| < tol -> unchanged. Opcodes 0x3e / 0xd0 / 0x44 / 0xd4
   (groove) remap the orientation by op +0x1431 (below; scale 1). Others (Face 0x42): scale = WHICH ? -1 : 1; the signs
   by Orient(1, 1, 0): 1 / 5 (-|x|, -|y|), 2 / 6 (|x|, -|y|), 3 / 7 (|x|, |y|), else (-|x|, |y|); times scale; |x| or |y| < tol -> 0. */
int lt_intelli_ee_vector(const uint8_t *b, uint32_t n, const LtCtx *cx, int opcode, int which, double v[2]) {
    if (!b || n < LT_BODY_SIZE || tool_type(b) == 5) return 0;
    if (sqrt(v[0] * v[0] + v[1] * v[1]) < cx->tol) return 1;
    int o = orient(b, cx, 1, 1); double s = which ? -1.0 : 1.0;
    if (opcode == 0x3e || opcode == 0xd0 || opcode == 0x44 || opcode == 0xd4) {
        /* the groove branch (decomp IntelliSetEEVector 0x1801b4860): k = cur_op +0x1431 (LtCtx.grv_dir) * 10 + WHICH; k 0 / 11: Orient 1 -> 2,
           3 -> 4, 8 -> 5, 6 -> 7; k 1 / 10: 2 -> 1, 4 -> 3, 5 -> 8, 7 -> 6; scale 1 (2026-12-02, formats/lathe_groove_new.md) */
        int k = cx->grv_dir * 10 + which; s = 1.0;
        if (k == 0 || k == 11) o = o == 1 ? 2 : o == 3 ? 4 : o == 8 ? 5 : o == 6 ? 7 : o;
        else if (k == 1 || k == 10) o = o == 2 ? 1 : o == 4 ? 3 : o == 5 ? 8 : o == 7 ? 6 : o;
    }
    double x = fabs(v[0]), y = fabs(v[1]);
    switch (o) {
    case 1: case 5: x = -x; y = -y; break;
    case 2: case 6: y = -y; break;
    case 3: case 7: break;
    default: x = -x; break;
    }
    x *= s; y *= s;
    if (fabs(x) < cx->tol) x = 0.0;
    if (fabs(y) < cx->tol) y = 0.0;
    v[0] = x; v[1] = y;
    return 1;
}

/* LATHETOOLCLASS::CalcFeedSpeed 0x18014c540 (mclathe.dll; formats/lathe.md 11) for the picked tool BODY (this + 8, edited in place: the tool object
   Mastercam changes) from the part's material record MAT (struct material, the 0x3a0-byte layout), the op's OPCODE: SetCSS, the spindle speed
   (CSS = base x tool-material speed % x the op class's CSS % x the tool's PctMatlCSS %, converted between the material's and the tool's units),
   SetFastFR (feed per rev = base x tool-material feed % x the op class's feed % x PctMatlFdRev %, / 25.4 when the material's and the tool's units
   differ, and the tool's own / 25.4), and for the rough opcodes SetSlowFR (NOT STORED here: the slow feed is not read by any port). Refused (ERR):
   a drill tool (LDRILLTOOLCLASS at this + 0xaf8: its DrillType / Diameter / Pitch offsets are NOT DECODED), the thread op 0x3f (reads the op's
   +0x11d8) and the drill op 0x40. Tool body offsets (lathe.md 11): rpm +0x7e8, CSS +0x7ec, fast feed +0x788 / mode +0x790, PctMatlCSS +0x7f0,
   PctMatlFdRev +0x7f8, Metric +0x808, insert MatlIndex +0x1e4, changed flag +0x844. 1 = done. */
int lt_calc_feed_speed(uint8_t *b, uint32_t n, const uint8_t *m, uint32_t mn, int opcode, double tol, char *err, size_t errn) {
    if (!b || n < LT_BODY_SIZE || !m || mn < 0x3a0) { snprintf(err, errn, "no material record of the 0x3a0 layout"); return 0; }
    int t = tool_type(b);
    if (t == 4) { snprintf(err, errn, "feeds and speeds from the material are not supported for drills yet"); return 0; }   /* LDRILLTOOLCLASS fields NOT DECODED */
    if (opcode == 0x3f || opcode == 0x40) { snprintf(err, errn, "feeds and speeds from the material are not supported for this operation (0x%x) yet", opcode); return 0; }   /* thread: the op's +0x11d8; drill: NOT DECODED */
    uint32_t ix; memcpy(&ix, b + 0x1e4, 4); int i = ix > 5 ? 0 : (int)ix;
    double base_css = bd(m, 0x238), base_fr = bd(m, 0x268);
    int metric_mat = (int16_t)(m[0xc8] | (m[0xc9] << 8)) != 0;
    int tool_metric = bi(b, 0x808) != 0;
    double sp = 100, fp = 100;
    if (m[0x2d0 + i]) { sp = bd(m, 0x2e0 + 8 * i); if (t != 1) fp = bd(m, 0x310 + 8 * i); }
    sp /= 100; fp /= 100;
    double css_pct, op_fp, slow = 0; (void)slow;
    switch (opcode) {
    case 0x3c: case 0xca: case 0xcb: case 0xd2: css_pct = bd(m, 0x248); op_fp = t == 3 ? bd(m, 0x288) : bd(m, 0x270); break;
    case 0x3e: case 0x43: case 0x44: case 0xd0: case 0xd1: case 0xd4: css_pct = bd(m, 0x258); op_fp = bd(m, 0x2a8); break;
    case 0x42: case 0xcc: case 0xcd: css_pct = bd(m, 0x250); op_fp = bd(m, 0x2a0); break;
    default: css_pct = bd(m, 0x250); op_fp = (t == 3 || t == '5') ? bd(m, 0x298) : bd(m, 0x280);
    }
    css_pct /= 100; op_fp /= 100;
    double pct_css = bd(b, 0x7f0), pct_fd = bd(b, 0x7f8) / 100;
    /* SetCSS */
    if (bi(b, 0x7ec) == 0) { int one = 1; memcpy(b + 0x7ec, &one, 4); one = 1; memcpy(b + 0x844, &one, 4); }
    double css = base_css * sp * css_pct * (pct_css / 100);
    long l = metric_mat ? (long)(tool_metric ? css : css / 0.3048) : (long)(tool_metric ? css * 0.3048 : css);
    /* SetSpdlSpeed 0x15a890: a metric tool in CSS stores ft/min */
    double sv = (tool_metric && bi(b, 0x7ec)) ? (double)l / 0.3048 : (double)l;
    int rv = (int)floor(sv + 0.5);   /* dRound */
    if (rv >= 0 && rv != bi(b, 0x7e8)) { memcpy(b + 0x7e8, &rv, 4); int one = 1; memcpy(b + 0x844, &one, 4); }
    /* the feed: mode 'R' (per rev) */
    double fr = base_fr * fp * op_fp * pct_fd;
    if (metric_mat ? !tool_metric : tool_metric) fr /= 25.4;
    double sf = tool_metric ? fr / 25.4 : fr;   /* SetFastFR 0x157880 */
    if (fabs(bd(b, 0x788) - sf) >= fabs(tol)) { memcpy(b + 0x788, &sf, 8); int one = 1; memcpy(b + 0x844, &one, 4); }
    if (b[0x790] != 'R') { b[0x790] = 'R'; int one = 1; memcpy(b + 0x844, &one, 4); }
    return 1;
}

/* CLtlPgCmn::GetToolProperty 0x1801ab7f0 after Make_op_tool: op +0x520 / +0x528 / +0x530 / +0x531 = pclsLTool +0xbc8 / +0xbd0 / +0xbd8 /
   +0xbd9, as SetLToolAngles (SetOpAngles) and Make_op_tool's Get_ltool_rec (the quadrant recomputed) left them. (Its later RotAxComp(3 / 9)
   test zeroes +0x520 / +0x528 / +0x530 for a combination without one - the caller's.) 0 = refused (custom tool) */
int lt_op_angles(const uint8_t *b, uint32_t n, const LtCtx *cx, double *a520, double *a528, int *q530, int *f531) {
    if (!b || n < LT_BODY_SIZE || tool_type(b) == 5) return 0;
    Ls s = set_op_angles(b, cx);
    if (s.bd8 != 0 && s.bd9 == 0) s.bd8 = quadrant_from_orient(b, cx, &s);
    *a520 = s.bc8; *a528 = s.bd0; *q530 = s.bd8; *f531 = s.bd9;
    return 1;
}

/* ================================================================== the tool's NCI records (POST-LNCI; formats/lathe_nci_records.md 2.5.1)
   LATHETOOLCLASS::SetBNciInfo 0x180156570 (mclathe_all.c l.236685; called by Cnc::Tool::WriteLToolInfoToNci 0x18015d6f0 with pclsLTool, whose
   SetInfo 0x180158390 copied the LATHETOOL body to this+8). Class offsets -> body: LATHETOOLCLASS this+X = body+X-8; its INSERTCLASS
   (this+0xaf0 / the GTB +0xad8 / THD +0xae0 / GRV +0xae8 / LDRILL +0xaf8 views of it) +X = body+0xa0+X, the insert subclasses' +0x998 record
   (INSERTCLASS +0x158) +X = body+0x1f8+X; HOLDERCLASS (this+0xb00) +X = body+0x310+X. */
#define TC(o) ((o) - 8)                 /* LATHETOOLCLASS */
#define IC(o) (0xa0 + (o))              /* INSERTCLASS */
#define SC(o) (0x1f8 + (o))             /* the GTB / THD / GRV / LDRILL record (INSERTCLASS +0x998 -> +0x158) */
#define HC(o) (0x310 + (o))             /* HOLDERCLASS */
static double m25(double v, int m) { return m ? v * 25.4 : v; }
/* _mbsnbcpy_s(dst, 0x78, src, count) of a name, after StripAllSpaces of a 0x50 copy found it non-empty; else DEF (SetBNci20002 0x180155970 "NONE",
   SetBNci20103 0x180155c60 / SetBNci20110 0x180156330 DAT_18030f9e0 = "NONE"): the UNSTRIPPED name is copied */
static void name_or(uint8_t *dst, const uint8_t *src, size_t srcmax, const char *def) {
    int any = 0; for (size_t i = 0; i < srcmax && i < 0x4f && src[i]; i++) if (src[i] != ' ') { any = 1; break; }
    size_t k = 0;
    if (!any) { while (def[k]) { dst[k] = (uint8_t)def[k]; k++; } }
    else while (k < 0x77 && k < srcmax && src[k]) { dst[k] = src[k]; k++; }
    dst[k] = 0;
}
static char ins_shape(const uint8_t *b) {                       /* INSERTCLASS::Shape 0x18015c8c0 */
    int ty = b[IC(0x150)];
    if (ty == 1) return 'T';
    if (ty == 4) return 'D';
    int len = 0; while (len < 0x50 && b[IC(8) + len]) len++;
    int i = bi(b, IC(0x58));
    return i < len ? (char)b[IC(8) + i] : 'Z';
}
static void gen_prm(const uint8_t *b, uint8_t *p) {             /* INSERTCLASS::SetBNciGenPrm 0x180156520 */
    p[0] = (uint8_t)ins_shape(b);
    uint32_t mi = (uint32_t)bi(b, IC(0x144)); if (5 < mi) mi = 0;   /* MatlIndex 0x1801529c0 (> 5: assert, 0) */
    ws(p, 0x28, (int16_t)mi);
    ws(p, 0x2a, (int16_t)b[IC(0x150)]);                          /* Type 0x18015ceb0 */
    p[0x2c] = (uint8_t)bi(b, IC(0x148));                         /* Metric 0x180152a20 */
}
int lt_bnci_records(const uint8_t *body0, uint32_t n, int hld_trim, const LtCtx *cx, int32_t op_id, int32_t r8, const char *tool_prefix,
                    uint8_t rec[LT_BNCI_N][LT_BNCI_REC], char *err, size_t errn) {
    if (!body0 || n < LT_BODY_SIZE) { snprintf(err, errn, "no lathe tool body"); return 0; }
    if (tool_type(body0) == 5) { snprintf(err, errn, "a custom lathe tool (CUSTOMLTOOLCLASS: its 20103 .. 20112 sources) is NOT DECODED"); return 0; }
    uint8_t b[LT_BODY_SIZE]; memcpy(b, body0, LT_BODY_SIZE);   /* LDRILLTOOLCLASS::Pitch and HOLDERCLASS::Set* write the class; ours a copy */
    static const int16_t code[LT_BNCI_N] = { 20001, 20002, 20100, 20101, 20102, 20103, 20104, 20105, 20106, 20107, 20108, 20109, 20110, 20111, 20112 };
    int ty = tool_type(b);                                       /* ToolType() 0x18015cd60 (and ToolType(0, 1) 0x18015cd30: the same for 0 .. 4) */
    int tm = bi(b, TC(0x810)), im = bi(b, IC(0x148)), hm = bi(b, HC(0x11c));   /* Metric: LATHETOOLCLASS / INSERTCLASS / HOLDERCLASS */
    for (int k = 0; k < LT_BNCI_N; k++) {
        uint8_t *r = rec[k]; memset(r, 0, LT_BNCI_REC);
        ws(r, 0, code[k]); wi(r, 4, op_id); wi(r, 8, r8); wi(r, 0xc, 1);
    }
    uint8_t *p;
    /* 20001 SetBNci20001 0x180155940: Name() (this+0xc, leading / trailing spaces stripped), 0x78 */
    p = rec[0] + 0x18; {
        const uint8_t *s = b + TC(0xc); size_t a = 0, e = 0; while (e < 0x78 && s[e]) e++;
        while (a < e && s[a] == ' ') a++;
        while (e > a && s[e - 1] == ' ') e--;
        size_t m = e - a; if (m > 0x77) m = 0x77; memcpy(p, s + a, m); p[m] = 0;
    }
    /* 20002 SetBNci20002 0x180155970: MfgCode (this+0x5c) or "NONE" */
    name_or(rec[1] + 0x18, b + TC(0x5c), 0x50, "NONE");
    /* 20100 SetBNci20100 0x180155a20 (after SetOpAngles(op)): Slot, ToolType(0, 1), ActiveTurret, ActiveSpindle, ToolNum, ToolOfs(long *);
       TurretAngle(0, 1) 0x18015cda0 with ClearOpAngles 0x18014dc10 (+0xbc8 = 0, quadrant +0xbd8 = 0: OffsetAngle of key 0 = 0) = this+0x768 degrees */
    p = rec[2] + 0x18;
    wi(p, 0, bi(b, B_SLOT)); p[4] = (uint8_t)ty; p[5] = b[B_TURRET]; p[6] = b[B_SPINDLE];
    wd(p, 8, bd(b, TC(0x768)));
    wi(p, 0x10, bi(b, TC(0x774))); wi(p, 0x14, bi(b, TC(0x778))); wi(p, 0x18, bi(b, TC(0x77c)));
    /* 20101 SetBNci20101 0x180155b40 */
    p = rec[3] + 0x18;
    wd(p, 0, m25(bd(b, TC(0x790)), tm)); p[8] = b[TC(0x798)] == 'R' ? 'R' : 'M';        /* GetFastFR 0x18014e860 */
    wd(p, 0x10, m25(bd(b, TC(0x7c0)), tm)); p[0x18] = b[TC(0x7c8)] == 'R' ? 'R' : 'M';  /* GetSlowFR 0x18014eda0 */
    {   int css = bi(b, TC(0x7f4)), rpm = bi(b, TC(0x7f0));                              /* SpdlSpeed() 0x18015c9f0 */
        wi(p, 0x1c, (tm && css) ? d_round((double)rpm * 0.3048) : d_round((double)rpm));
        p[0x20] = (uint8_t)css; }
    wd(p, 0x28, bd(b, TC(0x7f8))); wd(p, 0x30, bd(b, TC(0x800)));                         /* PctMatlCSS / PctMatlFdRev */
    p[0x38] = (uint8_t)bi(b, TC(0x808)); ws(p, 0x3a, (int16_t)bs(b, TC(0x80c))); p[0x3c] = (uint8_t)tm;   /* IsCCW, Coolant, Metric */
    /* 20102 SetBNci20102 0x180155bf0: Orient(0, 1, 0) (the op's angles from SetOpAngles in CX), GetAngles, Width(), Height(), GetToolCenter(),
       CenterComp */
    p = rec[4] + 0x18;
    ws(p, 0, (int16_t)orient(b, cx, 0, 1));
    wd(p, 8, bd(b, TC(0x818))); wd(p, 0x10, bd(b, TC(0x820)));
    wd(p, 0x18, m25(bd(b, TC(0x828)), tm)); wd(p, 0x20, m25(bd(b, TC(0x830)), tm));
    {   int cm = bi(b, TC(0x1f0));                                /* GetToolCenter() 0x18014eec0: not custom -> this+0x1f0 (= INSERTCLASS::Metric) */
        wd(p, 0x28, m25(bd(b, TC(0x838)), cm)); wd(p, 0x30, m25(bd(b, TC(0x840)), cm)); }
    p[0x38] = bi(b, TC(0x848)) == 1;                              /* CenterComp 0x18014db20 */
    /* 20103 INSERTCLASS::SetBNci20103 0x180155c60: the insert's name (+0xa4) or "NONE" */
    name_or(rec[5] + 0x18, b + IC(0xa4), 0x50, "NONE");
    /* 20104 by ToolType(): 0 / 3 GTBINSERTCLASS 0x180155d60, 1 THD 0x180155e10, 2 GRV 0x180155d10, 4 LDRILL 0x180155dc0 */
    p = rec[6] + 0x18; {
        gen_prm(b, p);
        double ic = m25(bd(b, IC(0x60)), im), len = m25(bd(b, IC(0x70)), im);           /* ICDiameter() / Length() */
        int style = bi(b, SC(0));                                                         /* THDINSERTCLASS::Style 0x18015ca80 */
        wd(p, 8, ty == 0 || ty == 3 ? ic : ty == 1 ? (style == 2 ? ic : 0.0) : 0.0);
        wd(p, 0x10, ty == 1 ? (style == 1 ? len : 0.0) : len);
        wd(p, 0x18, m25(bd(b, IC(0x88)), im));                                            /* CornerRad() */
        wd(p, 0x20, m25(bd(b, IC(0x98)), im));                                            /* Thickness() */
    }
    /* 20105 GTBINSERTCLASS::SetBNci20105 0x180155ea0 (flag 0) for ToolType(0, 1) 0 / 3; written empty otherwise */
    if (ty == 0 || ty == 3) {
        p = rec[7] + 0x18;
        p[0] = b[SC(bi(b, SC(0x50)))];                                                    /* XSection 0x18015dcc0 */
        wd(p, 8, bd(b, SC(0x58)));                                                        /* ReliefAngle */
        wd(p, 0x10, m25(bd(b, SC(0x68)), im)); wd(p, 0x18, m25(bd(b, SC(0x70)), im));    /* RghDOC / FinDOC */
        wd(p, 0x20, m25(bd(b, SC(0x78)), im)); wd(p, 0x28, m25(bd(b, SC(0x80)), im));    /* OverlapAmt / Retr */
        wd(p, 0x30, m25(bd(b, SC(0x88)), im));                                            /* XOvercut */
    }
    /* 20106 THDINSERTCLASS::SetBNci20106 0x180155f30 (flag 0) for 1 */
    if (ty == 1) {
        p = rec[8] + 0x18; int style = bi(b, SC(0));
        wi(p, 0, style); wi(p, 4, (int16_t)bi(b, SC(4))); p[8] = (uint8_t)bi(b, SC(8));   /* Style, ThdType, External */
        double pitch = m25(bd(b, SC(0x10)), im); if (pitch < cx->tol) pitch = 1.0;       /* Pitch() 0x180154310 */
        wd(p, 0x10, pitch);
        wd(p, 0x18, style == 1 ? m25(bd(b, SC(0x18)), im) : 0.0);                        /* PointLoc */
        wd(p, 0x20, m25(bd(b, SC(0x20)), im)); wd(p, 0x28, m25(bd(b, SC(0x28)), im));    /* Height / FlatWidth */
        wd(p, 0x30, m25(bd(b, SC(0x30)), im)); wd(p, 0x38, m25(bd(b, SC(0x38)), im));    /* FirstDOC / LastDOC */
        wd(p, 0x40, m25(bd(b, SC(0x40)), im)); wd(p, 0x48, m25(bd(b, SC(0x48)), im));    /* FinPassAllowance / Pulloff */
        ws(p, 0x50, (int16_t)bs(b, SC(0x50)));                                            /* NSpringCuts */
    }
    /* 20107 GRVINSERTCLASS::SetBNci20107 0x180156020 (flag 0) for 2 */
    if (ty == 2) {
        p = rec[9] + 0x18; char sh = ins_shape(b);
        wd(p, 0, m25(bd(b, SC(0)), im)); wd(p, 8, m25(bd(b, SC(8)), im)); wd(p, 0x10, m25(bd(b, SC(0x10)), im));   /* CutLgth / ShankWd / EndLgth */
        wd(p, 0x18, sh == 'P' ? m25(bd(b, SC(0x18)), im) : 0.0);                          /* PointLoc */
        wd(p, 0x20, sh == 'V' ? bd(b, SC(0x20)) : 0.0);                                   /* Angle */
        wd(p, 0x28, m25(bd(b, SC(0x28)), im)); wd(p, 0x30, m25(bd(b, SC(0x30)), im));    /* RghDOC / FinDOC */
        wd(p, 0x38, m25(bd(b, SC(0x38)), im)); wd(p, 0x40, bd(b, SC(0x40)));             /* StockClr / BackoffPct */
    }
    /* 20108 / 20109 LDRILLTOOLCLASS::SetBNci20108 0x180156100 (flag 0) / SetBNci20109 0x1801562c0 for 4 */
    if (ty == 4) {
        p = rec[10] + 0x18; int dt = b[SC(0)];
        p[0] = (uint8_t)dt; wd(p, 8, m25(bd(b, SC(8)), im)); wd(p, 0x10, m25(bd(b, SC(0x10)), im));   /* DrillType, Diameter, ShankDia */
        if (dt != 4 && dt != 5 && dt != 6) wd(p, 0x18, bd(b, SC(0x18)));                 /* TipAngle(0) */
        wd(p, 0x20, m25(bd(b, SC(0x20)), im)); wd(p, 0x28, m25(bd(b, SC(0x28)), im));    /* FluteLgth / CutLgth */
        wd(p, 0x30, bd(b, SC(0x30))); wi(p, 0x38, (int16_t)bi(b, SC(0x38)));             /* FluteAng(0), NumFlutes */
        if (dt == 6 || dt == 7 || dt == 8) wd(p, 0x40, m25(bd(b, SC(0x40)), im));        /* ChamferHt */
        if (dt == 2 || dt == 4) { wd(p, 0x48, m25(bd(b, SC(0x48)), im)); wd(p, 0x50, m25(bd(b, SC(0x50)), im)); }   /* TipDia / TipLgth */
        wd(p, 0x58, dt == 2 ? bd(b, SC(0x58)) : 0.0);                                     /* ShoulderAng(0) */
        if (dt == 7 || dt == 8) {
            double pt = bd(b, SC(0x60)); if (!(cx->tol <= fabs(pt - 0.0))) pt = cx->tol;  /* Pitch() 0x180154260: |v| < tol -> tol (written back) */
            wd(p, 0x60, m25(pt, im)); p[0x68] = b[SC(0x68)];                              /* TapType */
        }
        p = rec[11] + 0x18;
        p[0] = b[SC(0x98)];                                                                /* Cycle */
        wd(p, 8, m25(bd(b, SC(0x70)), im)); wd(p, 0x10, m25(bd(b, SC(0x78)), im));       /* Peck1 / Peck2 */
        wd(p, 0x18, m25(bd(b, SC(0x80)), im)); wd(p, 0x20, m25(bd(b, SC(0x88)), im));    /* PeckClr / Retr */
        wd(p, 0x28, bd(b, SC(0x90)));                                                     /* Dwell */
    }
    /* 20110 HOLDERCLASS::SetBNci20110 0x180156330: the holder's name (+0xc0) or "NONE" */
    name_or(rec[12] + 0x18, b + HC(0xc0), 0x50, "NONE");
    /* 20111 HOLDERCLASS::SetBNci20111 0x1801563e0; ToolType 4 first SetWidth / SetShankHt / SetShankWd(0) (0x18015c570 / 0x18015a460 /
       0x18015a550: stored when |old - 0| >= tol) and SetRoundShank 0x18015a3b0 (+0x110 = 1) */
    if (ty == 4) {
        if (cx->tol <= fabs(bd(b, HC(0x78)))) wd(b, HC(0x78), 0.0);
        if (cx->tol <= fabs(bd(b, HC(0x88)))) wd(b, HC(0x88), 0.0);
        if (cx->tol <= fabs(bd(b, HC(0x80)))) wd(b, HC(0x80), 0.0);
        wi(b, HC(0x110), 1);
    }
    p = rec[13] + 0x18; {
        uint32_t si = (uint32_t)bi(b, HC(0x68));
        p[0] = si < 0x50 ? b[HC(9) + si] : 0;                                              /* Shape 0x18015c8a0 */
        double len = m25(bd(b, HC(0x70)), hm); if (hld_trim) len *= 0.5;                   /* Length() 0x180150d30 (+0x71c) */
        wd(p, 8, len);
        wd(p, 0x10, m25(bd(b, HC(0x78)), hm)); wd(p, 0x18, m25(bd(b, HC(0x80)), hm));    /* Width / ShankWd */
        wd(p, 0x20, m25(bd(b, HC(0x88)), hm)); wd(p, 0x28, m25(bd(b, HC(0x90)), hm));    /* ShankHt / HeadLen */
        wd(p, 0x30, m25(bd(b, HC(0x98)), hm)); wd(p, 0x38, m25(bd(b, HC(0xa0)), hm));    /* HeadWd / ChamfWd */
        wd(p, 0x40, m25(bd(b, HC(0xa8)), hm));                                            /* ChamfHt */
        wd(p, 0x48, bd(b, HC(0xb0))); wd(p, 0x50, bd(b, HC(0xb8)));                      /* EndCE(0) / SideCE(0) (degrees) */
        p[0x58] = (uint8_t)bi(b, HC(0x110)); p[0x59] = (uint8_t)bi(b, HC(0x114));         /* RoundShank / LH */
        p[0x5a] = (uint8_t)bi(b, HC(0x118)); p[0x5b] = (uint8_t)hm;                       /* Vertical / Metric */
    }
    /* 20112: not custom -> ToolPrefix(NULL) (a CString of mastercam.dll: the lathe tool folder) + "NONE", 0x103 */
    {   p = rec[14] + 0x18; size_t k = 0;
        for (const char *s = tool_prefix ? tool_prefix : ""; *s && k < 0x102; s++) p[k++] = (uint8_t)*s;
        for (const char *s = "NONE"; *s && k < 0x102; s++) p[k++] = (uint8_t)*s;
        p[k] = 0; }
    return LT_BNCI_N;
}

/* ToolPrefix(NULL) - lathe_tool.h */
int lt_tool_prefix(const char *toollib, const char *mcamdir, char *out, size_t n, char *err, size_t errn) {
    if (!toollib || !toollib[0]) { snprintf(err, errn, "the machine has no tool library (ToolPrefix with no machine: CSystemProductFile::FullPath(toolLib) is NOT PORTED)"); return 0; }
    char t[0x400];
    if (!strncmp(toollib, "%MCAMDIR%", 9)) {                      /* TokenToPath(buf, 0, 0, 3), mastercam.dll 0x180161300 */
        if (!mcamdir || !mcamdir[0]) { snprintf(err, errn, "the tool library %s needs %%MCAMDIR%% (the shared Mastercam folder), not set", toollib); return 0; }
        snprintf(t, sizeof t, "%s%s", mcamdir, toollib + 9);
    } else snprintf(t, sizeof t, "%s", toollib);
    char *bs = strrchr(t, '\\');                                  /* reduce_filename: the folder part */
    if (!bs) { snprintf(err, errn, "the tool library %s has no folder", t); return 0; }
    bs[1] = 0;
    if (strlen(t) + 1 > n) { snprintf(err, errn, "the tool folder is too long"); return 0; }
    memcpy(out, t, strlen(t) + 1); return 1;
}
