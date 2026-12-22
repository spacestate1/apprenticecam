/* mw_cut.h - port of ModuleWorks' solid intersectors cutting the 3-axis nail field (mwverifier.dll 2016.04; Mastercam 2017
 * Verify; decision SIM-MW1, formats/mw_engine.md 10). Used by Verify unless MCAM_MW_ENGINE=0 (mw_engine_enabled). Tool axis +Z only. */
#ifndef MW_CUT_H
#define MW_CUT_H
#include "mw_field.h"

/* The move's ids (slot 1's param_4: move number, tool index, two mark bytes (@1804d2330 writes them into the nail); and what the
 * move history (MwTrace, mw_field.h) keeps of the move for the display: the operation (SetOperation) and the SetTool id */
typedef struct { int32_t move; int32_t tool; uint8_t mark_a, mark_b; int32_t op, tool_id; } MwMoveIds;

/* A ball intersector's row mask (+0x5e8 .. +0x600: four pointers): two "open" bytes, then the rows' b intervals {lo, hi, hole
 * lo, hole hi} from FIRST on (@1804cff90 writes them, @1804c9b80 reads them) */
typedef struct { uint8_t open_lo, open_hi; float (*rows)[4]; int n, first, cap; } MwMask;
/* MW_ONESIDE: a cone solid's intersector, mwvSolidIntersectorOneSide (vtable @180a97eb0, made by @1804bbcc0): its sweepers (+0xa8,
 * added by @180339040; the factory gives it one, the cone, mw_cone.c) run per move (@18048bdd0 -> @18048ba40 -> @1804bc150) */
/* A bull intersector's row (0x18 bytes: {lo, hi, hole lo, hole hi} and a std::list of further intervals, +0x10; NULL = none):
 * the pieces are [lo, hole lo], [hole hi, hi] (or [lo, hi] without a hole), then the list's, in order (@1805c39e0 / @1805c4060 /
 * @1805c3ab0) */
#define MW_IVL_MAX 16
typedef struct { float v[4]; int has, n; float l[MW_IVL_MAX][2]; } MwIvl;
typedef struct { uint8_t open_lo, open_hi; MwIvl *rows; int n, first, cap; } MwBMask;
typedef struct MwBullGeo MwBullGeo;
enum { MW_FLAT = 0, MW_BALL = 1, MW_ONESIDE = 2, MW_BULL = 3 };
#define MW_MAXSW 64   /* (a tap's polygonized corner: one cone per chord, mw_tap_segs) */
struct MwCone;

/* One mwvSolidCylinderIntersector (vtable @180a99110) and the state mwvSolidIntersector keeps between moves. */
typedef struct MwCyl {
    MwField *f;
    float r, r2;                 /* +0x5b0 / +0x5b4 */
    float zoff;                  /* +0x5c4: the part's offset along the tool axis */
    int has_prev;                /* +0x4f9 */
    float prev_end[3];           /* +0x4fc .. +0x504 */
    int pending;                 /* +0x4f8 (param_1[0x9f]): a move whose end disk may still be stamped */
    int down;                    /* +0x5e0: the last move did not go up (dz <= 0) */
    int swap;                    /* +0x5a8: the last move's view */
    float rec[0x23];             /* the segment record at +0x508 (@1805beb40) */
    MwMoveIds cur, prev, view;   /* +0x5d4, +0x5c8, and what the views hold at +0x40 (@1805bf3a0 / @1805bf3f0) */
    int changed;                 /* the views' +0x2c bytes (cleared by slot 1, read for its result) */
    int kind;                    /* MW_FLAT: mwvSolidCylinderIntersector; MW_BALL: mwvSolidBallIntersector (vtable @180a99040) */
    int bcur;                    /* ball: +0x5e0, which pair of masks the move writes */
    MwMask mask[4];              /* ball: A0 A1 B0 B1 (+0x5e8 / +0x5f0 / +0x5f8 / +0x600) */
    /* the intersector the arcs' chords go to: the engine keeps one per key (@18032e030; the key holds the segment's tolerance,
     * 0 for a linear move and the CircleInterpolation's for an arc's chords, @1800ff580), so lines and arcs keep separate
     * pending end stamps. Made by mw_cyl_arc; mw_cyl_finish / mw_cyl_peek / mw_cyl_free handle it too. */
    float snap_end[3]; int snap_has;   /* @180329060: the last move's end (snapped) */
    /* the arcs' intersector snaps in its line intersector's map (SNAP_OWNER): the map @180269ec0(+0x20, the element record +0x50) is
     * keyed by the element's uniqueId (+0x44), not by the trace's tolerance (gdb: the line after an arc starts at the arc's last chord
     * end, x 82.798996 for 82.7990036, and the following lines keep it; formats/mw_engine.md 10.aq) */
    struct MwCyl *snap_owner;
    struct MwCyl *arc;
    int arc_older;               /* the arcs' intersector was made before the lines' one (see mw_cyl_finish) */
    int chords;                  /* this is an arc intersector: its moves are an arc's chords (the history keeps the arc) */
    float len;                   /* the cutter part's length (revolved profile data +0x24): the move box's height (move_box) */
    float chord_tol;             /* the trace key's tolerance (0 for lines, the CircleInterpolation's for an arc's chords) */
    /* MW_ONESIDE: the sweepers (+0xa8 .. +0xb0; mw_cone.c). The OneSide state: pending (+0xd0: a move since the last finish),
     * has_prev / prev_end (+0xd1 / +0xd4 ..: where the last move ended, for the chain test of @18048bdd0) */
    struct MwCone *sw[MW_MAXSW]; int nsw;
    /* the element's box (@1800fa600 from the element's profile data, gdb at @1800ff8b0: one box for all the element's solids):
     * bset: bz / blen replace zoff / len in the move box (box_r its radius). el_sec: a later solid of the same element (the
     * element's checks before its intersectors, @180269370, run once per move: for its first solid) */
    int bset, el_sec; float bz, blen;
    int arc_num; float ubox[6], mbox[6];  /* chords: the arc's history number (-1: none yet) and the union of the chords' boxes (the
                                    move boxes; the result boxes, mark_box) */
    /* one element of a tool with several (MwTool below): the element's profile data the move box is made of (@1800fa600: +0x20
     * diameter / 2, 0 = r), the move number given by the caller (num_fixed: ids.move is the move's, no history entry is written
     * here), whether the last move's box reached the workpiece (boxed) and when this intersector was made (born, from *born_ctr) */
    float box_r;
    int num_fixed, boxed, born, *born_ctr;
    float last_sp[3], last_ep[3];   /* the last linear move's trace after the snap */
    /* collision checking (mwvToolElementBehavior +1, formats/mw_engine.md 10.aj): the element runs @18007f480 ("Simulate collision")
     * instead of @18007fed0: its record (@1802b6970) has +0x92 = 1 and +0x94 = ntol = -max(ctol, 1.001 x the trace key's tolerance)
     * (@1802b6ba0); its intersector is the profile's solid shrunk by the factory (@180339130, cylinder: offset max(-0.495 h,
     * -0.99 r, ntol)); r0 / zoff0 / len are the profile data (+0x20 / 2, +0x28, +0x24) the move box is made of. pre: the engine's
     * map of intersectors stamped before a checked element's move (@180269370 -> @18032ddd0, slot 2 of each). */
    int chk; float ctol, ntol, r0, zoff0;
    void (*pre)(void *u); void *pre_u;
    MwMoveIds arc_ids;              /* mw_cyl_arc: the ids its chords get */
    /* rapid mode (SetRapidMode slot 150; @1800809d0 with the move's +0x54 set, formats/mw_engine.md 10.au): the element's other
     * intersectors, made by the factory for their own keys: RA the split's cut part (@18007fed0 with param_8 0: record +0x93 = 1, so
     * @1805bf440 stamps its end after every move: F93), RB the collision part (@18007f480: the solid shrunk by RBT, the rapid
     * tolerance of @1802b6ba0; its record's +0xa0 (rapid) set, so it too is stamped after every move: RREC) */
    struct MwCyl *ra, *rb[2]; float rbt[2]; int nrb, f93, rrec;
    /* MW_BULL (mwvSolidTorusIntersector, vtable @180a99848): +0x5b8 rc, +0x5bc rc^2, +0x5e0 R - rc, +0x5e4 its square; the masks
     * A0 A1 B0 B1 (+0x5f0 .. +0x608), the pair the move writes +0x5e8 (bcur) */
    float rc, rc2, ri, ri2, rc0;
    MwBMask bm[4];
    struct MwBullGeo *bg;        /* the 3D move's polygon, profile cache and outline (+0x610 .. +0x6a8; mw_cut.c) */
    int dropped;                 /* a shrunk solid the factory drops ("Cylinder with height .. dropped!" / "Cone with zero height or diameter"): no intersector */
    double *wseg; int nwseg;     /* the profile walker's segments (x0 y0 x1 y1 doubles, mw_tool_walk): the contour the general factory's shrink offsets (mw_gen_offset) */
} MwCyl;

void mw_cyl_init(MwCyl *c, MwField *f, float radius);   /* then set c->len (the cutter part's length; Mastercam's flute length) */
/* the element is collision-checked with tolerance TOL (its zoff / len set): its line intersector shrunk as the factory does.
 * Returns -1 when the shrunk solid is not ported (a ball, a height dropped). */
int mw_cyl_check(MwCyl *c, float tol);
void mw_ball_init(MwCyl *c, MwField *f, float radius);   /* the ball end mill of that radius */
void mw_bull_init(MwCyl *c, MwField *f, float radius, float corner);   /* the bull end mill (radius, corner radius) */
void mw_cyl_free(MwCyl *c);                               /* the ball's masks */
/* mwvSolidIntersector slot 1 (@1805bf440) for a linear move of the tool tip from s to e (world coordinates). ids = the move's
 * (Verifier: move number from 0, tool index 1, marks 1 / 0). Returns 1 if a nail changed, 0 if not, -1 for a kernel not ported
 * yet (the move is then not cut). */
int mw_cyl_linear(MwCyl *c, const float s[3], const float e[3], MwMoveIds ids);   /* ids.move: ignored, the port numbers the move */
/* slot 2 (@1805beda0): stamp what is pending (the engine does this before the stock is read). */
void mw_cyl_finish(MwCyl *c);
/* CircularSweepCut (slot 155): the arc from S about CENTRE / NORMAL by SWEEP degrees (sign = direction), height change DH and
 * radius change DR, cut as chords of the engine's CircleInterpolation (@180252540) through mw_cyl_linear. Returns as it. */
int mw_cyl_arc(MwCyl *c, const float s[3], const float centre[3], const float normal[3], float sweep, float dh, float dr,
               MwMoveIds ids);

/* The heights slot 2 would give now, without changing the engine's state: FN gets each nail (ix, iy) the pending end-disk
 * stamp would lower and its new height (above z0). For a caller that reads the stock between moves (verify.c's bridge). */
void mw_cyl_peek(MwCyl *c, void (*fn)(void *u, int ix, int iy, float h), void *u);

/* A tool of several elements (mwvMoveSimulation, formats/mw_engine.md 10.ah): the cutting edge (flute), the non-cutting edge (shaft),
 * the arbor and the holder, each its own intersector (the factory @180339130 makes one per element type 1..4 the first time the
 * element's move box reaches the workpiece). Per move (@180080350): the elements in the tool's order, reversed (@18007f120) unless
 * the move drills along the tool axis (IsDrillingAlongOrientation @1802504d0); each element runs @1800ff580 (its own box test, snap,
 * intersector); the move has one history number. Tool axis +Z. */
enum { MW_EL_FLUTE = 1, MW_EL_SHAFT = 2, MW_EL_ARBOR = 3, MW_EL_HOLDER = 4 };
#define MW_TOOL_MAXEL 16
typedef struct {
    MwField *f;
    int n; MwCyl el[MW_TOOL_MAXEL]; int type[MW_TOOL_MAXEL];   /* in the tool's order (flute first); an element of several solids
                                                                   (the factory's intersectors, one per solid kept): one each */
    int grp[MW_TOOL_MAXEL];            /* the element the entry belongs to (its solids in the factory's order, bottom first) */
    int cuts[MW_TOOL_MAXEL];           /* the element removes material (else only the move filter sees it) */
    int coll;                          /* the last move's VerifierUtil::VerificationResult: 1 << (type - 1) for each collision-checked
                                          element that touched the stock (1 flute, 2 shaft, 4 arbor, 8 holder) */
    int born_ctr;
    /* rapid mode (mw_tool_rapid; formats/mw_engine.md 10.au). etol: the elements' collision tolerances (@1802b6d60's block +0 ..
     * +0xc; SetCollisionTolerance slot 99 sets the four, 101 .. 107 one; the engine's default: the stock box's largest side x 1e-4, rbox);
     * rtol / rmin: the block's +0x10 (the rapid tolerance, the side x 1e-6) and +0x18 (the box's largest coordinate x 1e-5); rlen: the
     * split length (the context's +0x20: the larger of rbox and the CollisionTolerance), reps: the context's +0x2c (= rtol);
     * rsup: mwvToolBehavior's rapidCollisionReportSuppressed per element (Mastercam's 0 1 1 0). The
     * split's state per element (@1802b1d30's map +0x30, keyed by the element's uniqueId): the rapids' length so far, the last end. */
    int rapid; float etol[5], rtol, rmin, rlen, reps, rbox; int rsup[5];
    float racc[MW_TOOL_MAXEL], rend[MW_TOOL_MAXEL][3]; int rhas[MW_TOOL_MAXEL];
} MwTool;
void mw_tool_init(MwTool *t, MwField *f);
/* SetRapidMode (slot 150): the moves from now on are rapids (Mastercam sets it per move from IsRapidMove) */
void mw_tool_rapid(MwTool *t, int on);
/* SetCollisionTolerance (TYPE 0, slot 99: the four elements and the rapids' split length) / the element TYPE's (101 .. 107) */
void mw_tool_set_tol(MwTool *t, int type, float tol);
/* add an element of TYPE: KIND MW_FLAT / MW_BALL, cutting radius R, offset ZOFF above the tip, length LEN, the move box's radius
 * BOX_R (0 = R), CUTS: it removes material (else it only counts in the move filter). The nails it lowers carry its type as the
 * tool index (@1804d2330: + tool - 1). */
MwCyl *mw_tool_add(MwTool *t, int type, int kind, float r, float zoff, float len, float box_r, int cuts);
/* as mw_tool_add, a bull's torus (radius R, corner RC) */
MwCyl *mw_tool_add_bull(MwTool *t, int type, float r, float rc, float zoff, float len, float box_r, int cuts);
void mw_tool_free(MwTool *t);
int mw_tool_check(MwTool *t, int i, float tol);   /* element I collision-checked (mw_cyl_check); -1: not ported */
/* a solid of the element added last (the factory's next intersector of it): a cylinder (KIND MW_FLAT / MW_BALL), or a cone from
 * radius RB at ZB to RT, H high (the solid's height as the factory has it; an MW_ONESIDE intersector with one mw_cone.c sweeper; NULL when it cannot be made) */
MwCyl *mw_tool_add_solid(MwTool *t, int kind, float r, float zoff, float len, int cuts);
MwCyl *mw_tool_add_cone(MwTool *t, int type, int new_el, float rb, float zb, float rt, float h, int cuts);
/* the general intersectors' elements (mw_engine.md 10.aq): a cylinder sweeper (radius R from ZB, H high; BEXP / TEXP its disks
 * exposed) in a OneSide intersector, or one without sweepers */
MwCyl *mw_tool_add_cylsw(MwTool *t, int type, int new_el, float r, float zb, float h, int bexp, int texp, int cuts);
MwCyl *mw_tool_add_empty(MwTool *t, int type, float r, float zb, float h, int cuts);
MwCyl *mw_tool_add_conesw(MwTool *t, int type, float rb, float zb, float rt, float h, int bexp, int texp, int cuts);
int mw_sw_tiny(float h, float rb, float rt);
int mw_sw_disk(float h, float rb, float rt);   /* the walker's disk (@1805c43c0): no sweeper for walker type 0 */   /* the walker's segment too small for a sweeper (@1805c4590) */
int mw_tool_push_sw(MwTool *t, int cyl, float rb, float zb, float rt, float h, int bexp, int texp);   /* -1: no room / not a OneSide */
/* cadcam's own trig (radians: sin @1806cea50, cos @1806ce900, tan @1806cecc0; degrees with the exact quadrant zeros: cos @1806ce7c0,
 * sin @1806ce870) */
double mw_sin(double x);
double mw_cos(double x);
double mw_tan(double x);
double mw_cosd(double deg);
double mw_sind(double deg);
/* the tap's flute contour (mwTapRHApproximation<double> @180813680) as the general intersectors' walker sees it: segments (x0 y0 x1
 * y1 each, from the tip up), the corner's arc polygonized with TOL (@180610690). Returns the count, -1 when MAX is too small. */
int mw_tap_segs(double dia, double flute, double tip, double corner, double tol, double *seg, int max);
/* the general chamfer mill's flute contour (mwChamferMillApproximation @1808035f0): 3 segments, -1 for a corner */
int mw_cham_segs(double dia, double tip, double angle, double corner, double flute, double *seg, int max);
/* the profile walker @18054bf90 (walker type 0, the one-sided intersectors) on segments: the sweepers of one new element of TYPE;
 * returns how many it made (0: none, the element not added), -1 on no room */
int mw_tool_walk(MwTool *t, int type, const double *seg, int n, int cuts);
int mw_gen_offset(const double *seg, int ns, float ntol, double *out, int max);
/* the element added last: its box (the profile data: radius R, from Z above the tip, LEN high) for all its solids */
void mw_tool_elbox(MwTool *t, float r, float z, float len);
/* as mw_cyl_linear / mw_cyl_arc for every element; RC_EL[type] (if given, 5 ints) gets each element's own result */
/* 1 when the element of TYPE's own move box (the filter's, for it alone) reaches the workpiece's box */
int mw_tool_reaches(MwTool *t, int type, const float s[3], const float e[3]);
int mw_tool_linear(MwTool *t, const float s[3], const float e[3], MwMoveIds ids, int *rc_el);
int mw_tool_arc(MwTool *t, const float s[3], const float centre[3], const float normal[3], float sweep, float dh, float dr,
                MwMoveIds ids, int *rc_el);
void mw_tool_finish(MwTool *t);
void mw_tool_peek(MwTool *t, void (*fn)(void *u, int ix, int iy, float h), void *u);

/* The holder as Mastercam's Verify builds it (formats/mw_engine.md 10.ai), from the profile points (radius, height; RZ, N pairs) of the
 * holder message (mcverify FUN_180015bb0, Offset 0): machsim @18019cd40 (consecutive points within 1e-24 squared dropped), @18083d0c0
 * (reversed when the first y is above the last; a last segment with |dy| <= 1e-12 dropped; shifted along y by -(the end of smaller
 * |y|) when neither end's |y| is below 1e-6), the tool conversion @180837a90 -> @18083cca0 / @18083ce80 (FLAG 1: + LEN along y; 0:
 * - the lowest y) / @18083ecb0 (x - the lowest x when that is negative). The engine stacks the result from BASE (the tool's length
 * plus the arbor's height: factory log "3x-Holder Cylinder ... DistToTip:80" for a 50 tool and a 30 arbor) and the 3-axis factory
 * @180339130 makes a cylinder of each vertical segment, a cone of each slanted one, nothing of a horizontal one, and skips a solid no
 * wider than the widest kept before it in the element (+ 1e-6, l.844). Fills OUT (r, z from, height) with the cylinders and returns
 * their count; -1 when a cone is kept (cones of the holder: not ported), the profile starts above 0 (the engine then uses its general
 * intersectors, "The tool part profile must start at Y less or equal to 0": not ported), it goes down, or there are more than MAX. */
typedef struct { float r, z, h; } MwHolderCyl;
/* a solid of the 3-axis factory @180339130 from one segment of a tool part's profile: radius rb at z, rt at z + h (rb == rt: a
 * cylinder, else a cone) */
typedef struct { float rb, rt, z, h; } MwSolid;
int mw_tool_add_holder_gen(MwTool *t, const MwSolid *hs, int n, const float eb[3], int cuts);   /* the holder's sweepers (general intersectors) */
/* the factory's solids of a profile (X, Y; M points from the bottom; Y from the tip, plus BASE): a vertical segment a cylinder, a
 * slanted one a cone, a horizontal one nothing; a solid kept only when its wider end is wider than the widest kept before it in
 * the element (+ 1e-6, l.844). Returns the count; -1 when the profile starts above 0 (the general intersectors: not ported), goes
 * down, or there are more than MAX. */
int mw_profile_solids(const double *x, const double *y, int m, double base, MwSolid *out, int max);
/* a tool from its profile (cadcam::mwGenericRevolvedTool: Mastercam's thread mill, machsim @1808357b0 case 0x17 / 0x18): the
 * profile's lines (SEG x0 y0 x1 y1, N, from the tip up) split at the cutting length FL, the length LEN and TruePhysicalLength TPL
 * into the cutting edge, the non-cutting edge and the arbor, each part's solids as mw_profile_solids, each element's box its profile
 * data; CUTS[type] (5) removes material. Returns the elements made, -1 for a part the port does not make. */
int mw_tool_add_profile(MwTool *t, const double *seg, int n, double fl, double len, double tpl, double x, int hold, const int cuts[5]);
/* as mw_holder_cyls, the holder's solids, cones included; EB (r, z, len) the element's box (the profile's radius, bottom, height) */
int mw_holder_solids(const double *rz, int n, int flag, double len, double base, MwSolid *out, int max, float eb[3]);
/* The holder message's points (radius, height; RZ pairs, at most MAX) from an ASSOC 31 record's N sections {a, b, h} (mcam_holder.h):
 * mcverify FUN_1800065d0 (called by the sender FUN_18003e4d0): n + 3 points plus one where a section's bottom diameter differs from the
 * next one's top (compared halved); from the last section: (0, 0), (b/2, 0), (a/2, h); then each earlier one (b/2, Z) at such a step and
 * (a/2, Z + h); first (0, Z). Returns the count, -1 when N < 1 or more than MAX. */
int mw_holder_profile(const double *sec, int n, double *rz, int max);
int mw_holder_cyls(const double *rz, int n, int flag, double len, double base, MwHolderCyl *out, int max);

#endif
