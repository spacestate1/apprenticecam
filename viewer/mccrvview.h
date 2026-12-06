/* mccrvview.h - Trim to Curves' model-space curves and extruded-curve surfaces (mccore.dll MaLine / MaCompositeCurve / MaTabcylSurf and the
 * transforms of MaCurve::Evaluate), viewer/mccrvview.c; formats/surfaces_trim_decode.md section 4. */
#ifndef MCCRVVIEW_H
#define MCCRVVIEW_H
#include "mcsrfint.h"
#ifdef __cplusplus
extern "C" {
#endif
typedef struct MvCrv {
    int type;                 /* CurveType (vtable +0x10): MV_LINE, MV_COMP (7) */
    int rev;                  /* MaCurve +0x20: reversed (MaCurve::Reverse 0x1804086e0) */
    double t0, t1, dt;        /* +0x28 +0x30 +0x38 (SetMinMaxParams) */
    int xf; double M[16];     /* +0x22 / +0x88: the 4x4 transform (SetTransform 0x180408ad0) */
    double a[3], b[3];        /* MaLine +0x128 / +0x140 */
    int n; struct MvCrv **c; char *sense; double *U;   /* MaCompositeCurve +0x128 the count, +0x158 the curves, +0x140 the senses, +0x148 the u list */
    int metric;
    int nh; double *hu, (*hp)[3]; int hasbox; double box[6];   /* +0x50 the hunting points, +0x48 the box (dropped by SetDirty) */
} MvCrv;
enum { MV_LINE = 1, MV_COMP = 7 };
/* a chain's curve as trim_surfs_to_curves 0x1805686b0 hands it on (MaCompositeCurve(CHAIN *) 0x1803e5470 -> GenCurveFromChain 0x1803e76a0):
   only lines (MaLine(p_3d, p_3d)); sense[i] = 1 for an entity the chain runs backwards */
typedef struct { int n; const double (*a)[3], (*b)[3]; const char *sense; } MvChainIn;
MvCrv *mv_line(const double *a, const double *b, int metric);
MvCrv *mv_chain(const MvChainIn *ch, int metric);
void mv_eval(MvCrv *c, int order, double t, double *o);          /* MaCurve::Evaluate 0x180400b00: o[0..2] P, [3..5] D1, [6..8] D2, [9..11] D3 */
void mv_free(MvCrv *c);
/* MaTabcylSurf (ctor 0x1804b28f0): the curve swept along dir (normalised) by v * ext, u = the curve's parameter, v 0 .. 1 */
typedef struct MvTab { double ext, dir[3]; MvCrv *c; } MvTab;   /* +0x90 the length (negative: along -dir), +0x98 the direction, +0xb0 the curve (owned) */
ISrf *mv_tabcyl(MvCrv *c, const double *dir, double ext, int metric);
void mv_tab_eval(const ISrf *s, int order, double u, double v, double *E);   /* MaTabcylSurf::EvaluateSrf 0x1804b2b60 */
void mv_tab_free(ISrf *s);
/* MaTrimSurfToCurvesByView::GenTabcylSrfs 0x1804c94a0: the drive curves (moved past the part surfaces' box along the view when needed) as tabcyl
   surfaces; returns the count, *flip = 1 when a curve was left out (IsPointInView / IsCurveFlippingInView: mccoreres 489) */
int mv_gen_tabcyls(ISrf **parts, int nparts, MvCrv **drive, int ndrive, const double *view, int metric, ISrf ***out, int *flip);
/* MaTrimSurfToCurvesByView::AnalyzeCrvForMinMaxStepSize 0x1804c8e10 */
void mv_step_sizes(MvCrv *c, int metric, double *minstep, double *maxstep);
/* the unit checks against the DLL (tools/peloader --crvev, mccore_trimcrv.c) */
void mv_mirror43(const double *nrm, const double *P, double *out);   /* MirrorMatrix4x3 0x1808ec520 */
#ifdef __cplusplus
}
#endif
#endif
