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
                 int nci; double v[4]; int16_t ids[20]; } LfinMove;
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
typedef struct { const uint8_t *rec; uint32_t rn; const McceEnt *part; int npart; const McceEnt *stock; int nstock; double tol, nc_tol; } LroIn;
int lathe_rough_gen(const LroIn *in, LfinMove **out, int *nout, char *err, size_t errn, char *warn, size_t warnn);


/* Lathe Drill (opcode 64 = 0x40, CLDrillTp::bnci_ldrill 0x18002aa30): the motion bnci_ldrill / wr_ldrill_cycle draw (formats/lathe_thread_drill.md 2): a rapid to
   (Zc, X), the rapid Zc -> Zr, the feed Zr -> depth. The canned cycle (records 82 / 81) and its peck / dwell are the post's and not written here. UNVERIFIED. */
typedef struct { const uint8_t *rec; uint32_t rn; double px, py, pz; double tol; } LdrIn;
int lathe_drill_gen(const LdrIn *in, LfinMove **out, int *nout, char *err, size_t errn);

/* lnw_ee_vec for the callers without lathe_nci.h's point type (lathe_face.c): v[0] = dZ, v[1] = dX */
int lathe_ee_vec(const uint8_t *op, uint32_t block, double tol, double v[2], const char **why);
#endif
