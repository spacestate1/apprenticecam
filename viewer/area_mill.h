/* area_mill - 2D High Speed "Area Mill" (op 134, style 0x1228 = 1): the decoded mcmill / mccore / mckernel side.
 *
 * Spec: ../formats/area_mill.md. Mastercam does NOT compute the Area Mill pattern in mcmill or mcce: mcmill writes the
 * region as layered boundaries ("areaclear2b" file), turns them into a triangle model ("tmpCoreMill*.raw") and calls
 * mccore run_mchutl_coreareamill -> mckernel TP2DHSTCoreAreaMill::Compute, which builds an NCG "Machining Passes"
 * macro and runs it in McHmm.dll (CNCGDCInterface::RunMacro). McHmm's Area Clearance pass positions are decoded
 * (formats/area_mill.md 11) and ported below (area_mill_passes, used by cam2d_area.c); Core Roughing and McHmm's
 * linker are NOT DECODED.
 *
 * What is ported here: the parameter plumbing from the op record to the NCG macro (plan choice + every parameter
 * name / value mckernel writes), and the arc tessellation mcmill applies to the region boundaries. */
#ifndef AREA_MILL_H
#define AREA_MILL_H
#include <stdint.h>
#include "offset.h"

typedef struct {
    const char *name;     /* NCG macro parameter name (mckernel string) */
    double value;         /* value as written to the macro (already x unit scale: mm) */
    char kind;            /* 'd' double, 'b' bool, 'i' int */
} AreaMillParam;

typedef struct {
    int mode;             /* hmmCoreAreaMillDat +0x84: 0 Core Roughing, 1 Area Clearance, 4 with trim boundaries,
                             5 Horizontal (island tops) */
    const char *passes_plan, *linking_plan;  /* NCG plan comments as mckernel FUN_18006bd90 writes them */
    int passes_id, linking_id, edit_to_boundaries;   /* plan type ids; mode 4: + "Edit Passes to Boundaries" 0x1416 */
    double tol;           /* CHST2DProcess +0x48 = record 0x1288 (default 0.001 in / 0.025 mm) = StepMachTolerance */
    double scale;         /* macro unit factor: 25.4 inch, 1.0 metric */
    int n;
    AreaMillParam p[48];
    int expansion_not_decoded;   /* mode 0: CoreRoughingExpansionX/Y come from the layer boxes (FUN_1802a9c60, area_mill_core_expansion):
                                    the 1.0 / 1.0 written here are placeholders (the record has no layers) */
} AreaMillMacro;

/* Build the macro parameters for one depth of an Area Mill op.
 *   rec, n      : the op record (record offsets, formats/mcmill_2d_engines.md 0.1)
 *   metric      : part units (MCSystemContext +8 = IsMetric)
 *   sys_tol     : MCSystemContext +0x10 = system tol (cam2d_ops.c uses 5e-5)
 *   horizontal  : 1 for the island-top pass (PackageSomething second vtable[1] call, in_stack_28 = 0), else 0
 *   step_dz     : in_stack_30 - in_stack_38 of CHST2DStandard vtable[1] (FUN_18029d3e0); the caller's values are
 *                 XMM registers not decoded (formats/area_mill.md 7) - pass 0 to get the record part only
 * Returns 1, or 0 if the record is too short / not op 134 style 1. */
int area_mill_macro(const uint8_t *rec, uint32_t n, int metric, double sys_tol, int horizontal, double step_dz,
                    AreaMillMacro *out);

/* value of a macro parameter by name (as written, x unit scale), or def when the macro does not write it */
double area_mill_param(const AreaMillMacro *m, const char *name, double def);

/* chords mcmill uses for one boundary arc (FUN_1802a1670 l.459503-459516): radius r, sweep (radians, > 0), tol */
int area_mill_arc_segments(double r, double sweep, double tol);

/* the arc sweep / direction rule FUN_18029caf0 (angles a0 -> a1, cw flag): returns the sweep (>= 0), *dir = +1 / -1 */
double area_mill_arc_sweep(int cw, double a0, double a1, double *dir);

/* mode 0: CoreRoughingExpansionX / Y from the layer boxes (FUN_1802a9c60 / FUN_1802a9d80 / FUN_1802a9e80, formats/area_mill.md 5).
   box[i] = { xmin, ymin, xmax, ymax } of layer i, floor_idx = the machining region's layer (the last one); D = record 0x350,
   step_min / step_max = records 0x1590 / 0x1598 as stored; tol_exref = the system tolerance */
void area_mill_core_expansion(const double (*box)[4], int n, int floor_idx, double D, double step_min, double step_max,
                              double tol_exref, double *ex, double *ey);
#endif

/* ---- McHmm Area Clearance passes (formats/area_mill.md 11.3) ----
 * T0 = the tool region (machining region shrunk by tool radius + stock), non-zero CPaths.
 * Positions (decoded, McHmm voronoi\xoipositionoffsets.cpp FUN_180555960): from the boundary (t = 0), each next pass
 * is where the medial axis, followed for E = RadExtra (MaxOffset - MinOffset) from the point S = MinOffset beyond
 * the previous pass, has climbed to; the smallest climb over the axis branches of the region decides. A pass is the
 * offset of T0 by t (the iso-clearance loop). The medial axis is taken on a clearance grid of spacing h (our
 * approximation of McHmm's exact Voronoi diagram; standard semantics: distance to the boundary).
 * Output order: inner passes first. The chain structure (formats/area_mill.md 11.13 item 5, FUN_180555960 -> FUN_18026dde0): `below` = the id
 * of the pass this one is a prerequisite of (the previous pass of its chain, the parent chain's last pass after a split, the boundary pass
 * t = 0 for a component's first chain), -1 none; ids unique per call (rule 3's group passes: -1, not recorded). */
typedef struct { CPaths loops; double t; int id, below; int *xbelow, nxbelow; int lev;
    double rdia;             /* gen_horizarea: the diameter of the pass' region (Skip pockets smaller than) */
} AreaMillPass; /* lev: the caller's level index (Horizontal Area: the flat), kept by am_order */    /* loops: outer (CCW) + its holes (CW) */
/* xbelow / nxbelow: further passes this one is a prerequisite of (a FUN_180555960 chain into a merge node leaves its list with every
   chain that arrived: hv_passes' spec lists, formats/area_mill.md 11.30); NULL / 0 for the grid passes */
typedef struct { AreaMillPass *p; int n, cap; } AreaMillPasses;
int area_mill_passes(const CPaths *T0, double first_step, double step, double extra, double tau, double arc_tol, double unit,
                     AreaMillPasses *out);   /* unit = part units per mm (McHmm works in mm) */
/* the same with rule 3 (formats/area_mill.md 11.3 item 3): a chain per boundary loop (outer, islands) until their fronts merge, then
   one chain from the smaller stored radius. Used by the Core Roughing geometry (cam2d_area.c); the Area Clearance / Area Roughing ports
   still call area_mill_passes (one chain per component: their island handling NOT PORTED, formats/area_mill.md 11.5) */
int area_mill_passes_loops(const CPaths *T0, double first_step, double step, double extra, double tau, double arc_tol, double unit,
                           AreaMillPasses *out);
/* Area Clearance (cam2d_area.c): rule 3 with each boundary loop its own t = 0 pass and the chains' prerequisites (formats/area_mill.md 11.22) */
int area_mill_passes_chains(const CPaths *T0, double first_step, double step, double extra, double tau, double arc_tol, double unit,
                            AreaMillPasses *out);
void area_mill_passes_free(AreaMillPasses *ps);
/* McHmm "MeasureCurveDiameter" (FUN_18004cf60 / FUN_18004cb90): the largest distance between two points of a curve */
double area_mill_curve_diameter(const CPath *c);
/* FUN_1801af630: the pass a profile ramp runs on for entering pass `target` at (sx, sy) (formats/area_mill.md 11.29); P in *px / *py */
void area_mill_span_near(const CPath *c, int k, const int *ai, const double *arcc, double qx, double qy, double *x, double *y);
int area_mill_ramp_pick_ai(const CPath *const *cand, const int *const *cai, const double *arcc, int n, int target, int from, double sx, double sy, double mindia, double maxd,
                           int (*link)(void *ctx, int i, double px, double py), void *ctx, double *px, double *py);
int area_mill_ramp_pick(const CPath *const *cand, int n, int target, int from, double sx, double sy, double mindia, double maxd,
                        int (*link)(void *ctx, int i, double px, double py), void *ctx, double *px, double *py);
