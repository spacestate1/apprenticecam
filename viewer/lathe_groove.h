/* lathe_groove.h - Mastercam 2017 Lathe Groove (opcode 62 = 0x3e) and its chain variant (68 = 0x44): mclathe.dll CLGrooveTp
 * (GrvRoughTp.cpp: bnci_lgroove / bnci_plunge_rough_single, groove_nc and the plunge-line code; CLFinGrvTp / finish_chain_grv for the
 * finish), regenerated from the op record and its chain. Spec: ../formats/lathe_groove_cutoff.md 1 and 3 (every rule cites its function
 * + address). Pure: no McamFile, no globals.
 * Output frame: the NCI's (x = lathe Z, y = lathe X), the view-frame moves turned by XY_to_lathe (formats/lathe_nci_records.md 1.1)
 * with the op's view and tool plane. */
#ifndef LATHE_GROOVE_H
#define LATHE_GROOVE_H
#include <stddef.h>
#include <stdint.h>
#include "mcce_ctour.h"
#include "lathe_finish.h"

typedef struct {
    const uint8_t *rec; uint32_t rn;   /* the OP_ID record (ent: op = rec + 0x68), 0x2938 bytes (2017 layout) */
    const McceEnt *e; int ne;          /* opcode 0x44: the groove chain (lines / arcs in travel order, the op's view coordinates) */
    const double (*pts)[3]; int npts;  /* opcode 0x3e: the groove points (world; NOT PORTED yet) */
    int (*touch)(void *ctx, double x, double y);   /* TOOLPATHOPCLASS::ToolTouchesComponent at a view point: -2 = none, -3 = refused;
                                                       NULL = no components defined (ComponentsDefined 0: never touches) */
    void *tctx;
    int (*rapid)(void *ctx, double fx, double fy, double *tx, double *ty, double o[3][2], int *picked, char *err, size_t errn);   /* add_rapid_pts' CalcRapidPts with
                                                       components (lathe_touch_rapid_pts; NULL with touch NULL) */
    void (*cut)(void *ctx, const LfinMove *mv, int have_prev, double px, double py);   /* the stock cut by every record written (lathe_touch_cut) */
    int (*backoff)(void *ctx, double px, double py, double ang, double d);   /* check_backoff_collision's component test (1 = clear) */
    int (*backoff_move)(void *ctx, double x, double y);                     /* CheckGrooveBackoffMove (1 = clear) */
    const char *touch_err;             /* the components could not be loaded (why): refused where they are needed */
    double tol, nc_tol, chord_dev;     /* tol_exref / nc_tol_exref / curve_chord_dev (BOUNDARYCLASS InitTolerances) */
    int metric;                        /* IsMetric (add_collision_avoidance_moves' minimum step) */
    /* "Use stock for outer boundary" (op +0xb68: GrvOuterBdryCtour, lathe_appbdry.c): the component polygons the op sees (GetPrvOpBdrys) and the
       tool / machine facts CAppBdry::InitVars reads; bdry NULL = they could not be loaded (bdry_err: why) - refused when op +0xb68 is set */
    struct LbClass *bdry; const char *bdry_err;
    int spindle, top, orient, od_tool; /* OpActiveSpindle != 0, is_turret_top(ActiveTurret), Orient(0, 1, 0), ODTool(1) */
} LgrIn;

/* 1 = moves made (*out malloc'd, *nout, NCI frame), 0 = refused / failed (err) */
int lathe_groove_gen(const LgrIn *in, LfinMove **out, int *nout, char *err, size_t errn);
#endif
