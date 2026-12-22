/* lathe_finish.h - Mastercam 2017 Lathe Finish (opcode 61 = 0x3d, mclathe.dll CLFinishTp) for the simple case of
 * ../formats/lathe_finish.md section 10, regenerated from its operation record and chains. Pure: no McamFile, no globals.
 * UNVERIFIED: no lathe part with stored NCI was available when this was written (formats/status_2026-11-23.md, lathe section);
 * everything it does is read from mclathe.dll code and checked only against its own rules (tools/tests/lathe_finish_test.sh). */
#ifndef LATHE_FINISH_H
#define LATHE_FINISH_H
#include <stddef.h>
#include <stdint.h>
#include "mcce_ctour.h"

/* one NCI move in the contour frame of the op's view (Top here): x = lathe Z, y = lathe X (radius). rapid 1 = G0, else G1 (arc = 0) or
   G2 / G3 (arc = 1, centre cx / cy, cw = clockwise in that frame) at feed (the NCI feed: negative = per revolution); ctf = the
   contour flags (1 = the pass's 2nd record, 2 = its last) */
typedef struct { int rapid; double x, y, feed; int ctf; int arc; double cx, cy; int cw;
                 int nci; double v[4]; int16_t ids[20]; int src; int ep; int blk; int aft; } LfinMove;   /* src: lathe_rapid.c's clearance pass: which move / record it came from (1 ..), 0 = added; ep = 1: a Finish's
                                   move to an entry point (wr_lin_move's own, before enter_contour); blk != 0: the engine wrote a section-start block
                                   CLNciFmt::lwr_sof_opcode 0x1800c0960(op, machine, BLK, first = 1) just before this move (Groove's finish cuts:
                                   CLGrooveTp::finish_one_cut 0x180063f90, BLK = 0x3d; the block's overrides are the op's own: nci_write.c); aft != 0: records the engine
                                   writes right after this move (200 = the thread cycle's 200 / 201: CLNciFmt::wr_thread_cycle 0x1800c2c50, CamOp.lthr_rec;
                                   81 = the drill cycle's 82 / 81: CLNciFmt::wr_ldrill_cycle 0x1800c2150, CamOp.ldrl_hz), -1 = a displayed line only (draw_llin_move: no record) */
/* nci != 0: not a move but another NCI record the engine writes between the moves (Lathe Cutoff, lathe_cutoff.c): 1025 = canned text (ids,
   bnci_wr_l1025), 4 = the spindle change (bnci_wr_l4: v = 0, speed, direction, radius), 1009 = a dwell (CLNciFmt::wr_dwell_ss: v = time, unit,
   limit, y). The lathe NCI is not written by this app (nci_write.c P4): the callers skip them when they make the toolpath's moves */

/* one chain in the contour frame: lines / arcs in travel order (McceEnt: 'L' x1 y1 x2 y2, 'A' cx cy r sa sw), the point entities in front of
   it (its entry points) */
typedef struct { const McceEnt *e; int n; const double (*entry)[2]; int nentry; } LfinChain;

typedef struct {
    const uint8_t *rec; uint32_t rn;   /* the OP_ID record (ent: op = rec + 0x68), 0x2938 bytes (2017 layout) */
    const LfinChain *ch; int nch;
    const double (*exitp)[2]; int nexit;   /* the point entities after the last chain */
    double tol;                        /* the system tolerance (tol_exref) */
    double nc_tol;                     /* the NC tolerance (nc_tol_exref: lthcc1) */
    void (*cut)(void *ctx, const LfinMove *mv, int have_prev, double px, double py);   /* the components (as LroIn): the stock cut by each record .. */
    int (*rapid)(void *ctx, double fx, double fy, double *tx, double *ty, double o[3][2], int *picked, char *err, size_t errn);   /* .. and lathe_touch_rapid_pts;
                                          NULL = not there: the rapids between the passes / chains are made without CalcRapidPts */
    void *tctx;
} LfinIn;

/* 1 = moves made (*out malloc'd, *nout; warn = a note the caller should show, "" none), 0 = refused / failed with err filled */
int lathe_finish_gen(const LfinIn *in, LfinMove **out, int *nout, char *err, size_t errn, char *warn, size_t warnn);


/* Lathe Cutoff (opcode 67 = 0x43, CLCutoffTp::bnci_lcutoff 0x180020560 / make_cutoff_toolpath, formats/lathe_groove_cutoff.md 2.9, lathe.md 15.6): one cut
   point (world x = Z, y = X); the end shapes, lead in / out vectors, the retract; no clearance cut / peck / canned text / feed change (refused), cutter
   compensation in computer. The plain cut checked against TUTORIAL #1 TURNING TOOLPATHS.mcam op 16 (lathe_cutoff_test.sh); the end shapes UNVERIFIED. */
typedef struct { const uint8_t *rec; uint32_t rn; double px, py; double tol, nc_tol; int metric; } LcoIn;   /* metric = IsMetric() */
int lathe_cutoff_gen(const LcoIn *in, LfinMove **out, int *nout, char *err, size_t errn);


/* Lathe Rough (opcode 60 = 0x3c, CLRoughTp::bnci_lrough 0x180126a80): one-way OD / ID rough, equal steps + overlap (formats/lathe.md 5, lathe_rough_*.md).
   part / stock = chains as lines / arcs in travel order (stock optional: nstock = 0). UNVERIFIED against Mastercam output (see above). */
typedef struct { const uint8_t *rec; uint32_t rn; const McceEnt *part; int npart; const McceEnt *stock; int nstock; double tol, nc_tol;
                 const struct LroBdry *bdry; const char *bdry_err; double min_arc;   /* min_arc = min_arc_length; it and the rest: Canned Rough only */
                 void (*cut)(void *ctx, const LfinMove *mv, int have_prev, double px, double py);   /* lathe_touch_cut (NULL: no components) */
                 int (*rapid)(void *ctx, double fx, double fy, double *tx, double *ty, double o[3][2], int *picked, char *err, size_t errn);   /* lathe_touch_rapid_pts */
                 void *tctx; int metric; } LroIn;   /* rough: cut / rapid / tctx / metric are for the remaining-stock mode (its second and later areas) */
/* CLChainAndCtour::OptimizeCompInControl 0x180014d60 past its type test (compType 1): the contour offset by D to one side and back (no-op below TOL) */
int lathe_opt_comp(void *ct, int side, double d, double tol, char *err, size_t errn);   /* CT = an LtcCt *; 1, -1 = refused (ERR) */
/* for op +0xb68 without a chained stock (OuterBdryCtour, lathe_appbdry.h LabIn): the op's component polygons and tool facts; NULL: refused with bdry_err */
struct LbClass;
typedef struct LroBdry { struct LbClass *bc; int spindle, top, orient, od_tool; } LroBdry;
int lathe_rough_gen(const LroIn *in, LfinMove **out, int *nout, char *err, size_t errn, char *warn, size_t warnn);
/* Lathe Canned Rough (opcode 202 = 0xca, CLCanRoughTp::bnci_lcanrgh 0x18011bb20; formats/lathe_canned_rough.md): out = the rough passes of the cycle,
   prof = the profile section (gcode 201, hidden in Mastercam's backplot) */
int lathe_canrough_gen(const LroIn *in, LfinMove **out, int *nout, LfinMove **prof, int *nprof, char *err, size_t errn);


/* Lathe Drill (opcode 64 = 0x40, CLDrillTp::bnci_ldrill 0x18002aa30): the motion bnci_ldrill / wr_ldrill_cycle draw (formats/lathe_thread_drill.md 2): a rapid to
   (Zc, X), the rapid Zc -> Zr, the feed Zr -> depth. The canned cycle (records 82 / 81) and its peck / dwell are the post's and not written here. UNVERIFIED. */
typedef struct { const uint8_t *rec; uint32_t rn; double px, py, pz; double tol; } LdrIn;
int lathe_drill_gen(const LdrIn *in, LfinMove **out, int *nout, char *err, size_t errn);

/* lnw_ee_vec for the callers without lathe_nci.h's point type (lathe_face.c): v[0] = dZ, v[1] = dX */
int lathe_ee_vec(const uint8_t *op, uint32_t block, double tol, double v[2], const char **why);
#endif
