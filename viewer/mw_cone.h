/* mw_cone.h - port of ModuleWorks' shaft cone sweeper (Verifier mwvConeSweeper, vtable @180a9b9e0; faces from
 * mwvSIConeSideProjection.cpp) cutting the 3-axis nail field: the cone between the flute and a wider shoulder (mwverifier.dll
 * 2016.04, Mastercam 2017 Verify; formats/mw_engine.md 10.ag, 10.al, 10.am, 10.an). Tool axis +Z only. What is ported: linear
 * moves (in the plane, vertical, ramps), chained (the turn path) or not, upright cones (the wider end on top) and inverted ones
 * (the wider end at the bottom: the cone's axis reversed, formats/mw_engine.md 10.av), as they are or
 * collision-checked (the factory's shrunk cone, mw_cone_check). The intersector around it (box, snap, chains, arcs' chords): mw_cut.c
 * MW_ONESIDE. */
#ifndef MW_CONE_H
#define MW_CONE_H
#include "mw_cut.h"

/* the move as the sweeper gets it (mwvSIVectorDirections.cpp, @18048a180; the flags @18054df20) */
typedef struct {
    float d[3], dxy[2];              /* +0: v / |v| (@180489e40), +0xc / +0x10 its x, y over sqrtf(y^2 + x^2) ((0, 0) when vertical) */
    int fy, fx, vert, fz, zpos;      /* +0x14 .. +0x18 (@18048afb0: |y|, |x| <= 1e-6, both, |z| <= 1e-5, z > 0) */
    float v[3], len;                 /* +0x1c the vector (a component zeroed when its direction flag is set), +0x28 |v| */
    float a[3], axy[2];              /* +0x2c the tool axis' direction */
    int afy, afx, avert, afz, azpos; /* +0x40 .. +0x44 */
    int par, perp, up;               /* +0x48 d parallel to the axis, +0x49 perpendicular, +0x4a d . a > 0 */
} MwConeMove;

typedef struct MwCone {
    MwField *f;
    float rb, zb, rt, zt, h;     /* the cone: radius rb at zb above the tip, rt at zt = zb + h (the solid's bottom / top; a face's
                                    top point is its bottom point + h, @18054a250) */
    float k, c, apex, sn, cs;    /* the cone face's +0x5c slope dr / dz, +0x90 its square, +0x58 bottom -> apex, +0x60 / +0x64 */
    int inv;                     /* +0: the mwvCone is inverted (rt < rb, @1805c6240): the small end on top, the axis flipped */
    float cz, sr, lr;            /* the mwvCone's axis z (+0x24: 1, or -1 when @18053d8a0 reverses it for an inverted cone), its
                                    +0x48 / +0x4c radii: sr at its bottom point +4 (the solid's bottom, or its top when inverted),
                                    lr at its top point +0x10 */
    int pending;                 /* +0x1e2c: a move since the last start / finish (slot 2 takes the turn path; slot 4 stamps the end) */
    float pend_p[3];             /* where the last move ended (field coordinates) */
    MwConeMove pend_mv;          /* the last move as the sweeper keeps it (+0x1e30) */
    MwMoveIds pend_ids;          /* the last move's ids: also the face writer's (+0x1f0) until a move that does not continue it */
    int cont, has_last;          /* cont: the caller's move starts where the last one ended (mw_cut.c oneside_linear's !newc);
                                    has_last: pend_ids holds a move's */
    float rb0, zb0, rt0, h0;      /* the solid as given (mw_cone_check shrinks it) */
    int chk; float ctol;          /* collision-checked with tolerance ctol (mw_cone_check) */
    int rg[4];                   /* the scanner's range (the face writer's +0x48 .. +0x54): nails [rg0, rg1) x [rg2, rg3); the
                                    rasterizers clip their rows and columns to it (@1804fde70). The intersector's (mw_cut.c
                                    oneside_range, per move); the field until then */
    int changed, bad;            /* bad: a face the port does not handle was met (the move returns -1) */
    /* the cylinder sweeper (mwvCylinderSweeper, vtable @180a9b568, constructor @180532670; the general intersectors' "Sweeper:
     * cylinder (r, distToTip, height)"): rb = rt, no cone face. Its two disks (@1805304c0: +0x170 the bottom one at 0, +0x588 the
     * top one at h) are drawn only while exposed (+0x171 / +0x589, set by slots 5 / 6 @180549ef0 / @18054a0b0 from the profile
     * walker @18054bf90: 1 when no sweeper of the part meets it there) */
    int cyl, bexp, texp, gen;    /* bexp / texp: the disks exposed (1 unless the walker says a sweeper meets them); gen: a general intersector's (its arcs offset the radii) */
    int hasx; double xb, xt;     /* the walker's contour x of the lower / upper end (doubles; the arcs' OffsetProfileAlongX adds to them, mw_tool_walk) */
} MwCone;

/* the cone sweeper (mwvSISweepersFactory "Sweeper: cone (botR, topR, distToTip, height)", the sweeper constructor @180530d70) of a
 * cone solid of the 3-axis factory @180339130: radius rb at zb above the tip, rt at zb + h (h > 0). A solid with rt < rb makes an
 * inverted mwvCone (@1805c6240 +0 set), placed with its axis reversed (@18053d8a0 / @18054a250: its bottom point the solid's top). */
void mw_cone_init(MwCone *c, MwField *f, float rb, float zb, float rt, float h);   /* H: the solid's height (+0x22, as given) */
/* the cylinder sweeper @180532670 (radius R, from ZB above the tip, H high); BEXP / TEXP: its bottom / top disk exposed (slots 5 / 6).
 * Tool axis +Z: its side faces are vertical and draw nothing (@180549470 skips the side cap swept along the axis, @180549d10 the
 * side planes with |n z| <= 1e-5); what it draws is its bottom disk (the top one faces up: drawn with the axis reversed, never for +Z) */
void mw_cyl_sweeper_init(MwCone *c, MwField *f, float r, float zb, float h, int bexp, int texp);
/* N = the solid O was made of (not shrunk, nothing pending): the sweeper of another intersector of the same solid */
void mw_cone_copy(MwCone *n, const MwCone *o);
/* the solid collision-checked with tolerance TOL, CT the trace key's tolerance (lines 0, an arc's chords the CircleInterpolation's):
 * the factory's shrunk cone (@180339130 l.284-414); -1: the solid is skipped ("Cone with zero height or diameter") */
int mw_cone_check(MwCone *c, float tol, float ct);
/* The sweeper's slots as the 3-axis intersector mwvSolidIntersectorOneSide (vtable @180a97eb0; mw_cut.c MW_ONESIDE) calls them:
 * slot 1 @18053d9e0 (a new chain of moves: +0x1e2c cleared, nothing drawn); slots 2 @1805405b0 and 3 @180542df0 for a linear move
 * of the tip from s to e (world; the ids: the move's, slot 2 of a continuing move draws with the last move's); slot 4 @18053f300
 * (stamp the pending end face). mw_cone_move returns 1 if a nail changed, 0 if not, -1 for a move the port does not handle. */
void mw_cone_start(MwCone *c);
int mw_cone_move(MwCone *c, const float s[3], const float e[3], MwMoveIds ids);
/* PH 1: slot 2 alone, 2: slot 3 alone (then the move is pending), 3: both (the OneSide intersector with several sweepers runs all
 * slots 2, then all slots 3: @1804bc150) */
int mw_cone_move_ph(MwCone *c, const float s[3], const float e[3], MwMoveIds ids, int ph);
void mw_cone_finish(MwCone *c);
/* what mw_cone_finish would change now, without changing anything: FN gets each nail and its new height (verify.c's bridge) */
void mw_cone_peek(MwCone *c, void (*fn)(void *u, int ix, int iy, float h), void *u);

#endif
