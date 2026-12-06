/* mcsrftrim.h - Mastercam's face trimming core (mccore.dll MaFace::TrimToLoopsNew and the MaTrimSurf* kernels): viewer/mcsrftrim.c.
 * formats/surfaces_trim_decode.md section 2. */
#ifndef MCSRFTRIM_H
#define MCSRFTRIM_H
#include "mcsrfint.h"
#ifdef __cplusplus
extern "C" {
#endif
typedef struct { int n; double (*p)[2]; } MiPoly;       /* a loop's polyline (MaLoop::GetLoopPolyLine), the surface's normalised (u, v) */
typedef struct { int nl; MiPoly *l; } MiTrimFace;         /* l[0] the outer loop, then the inner ones */
typedef struct {
    int count, deleted, nfaces;   /* the faces made (MaTrimSurf +0xc0), the surfaces put on the delete list (+0x48), the faces */
    MiTrimFace *faces;
    int has_keep; double keep[2]; int nin; MiPoly *in;   /* GenUVKeepPoint's (u, v) and the loops given to TrimToLoopsNew (the oracle prints them) */
    const char *refused;          /* a path that is NOT DECODED / not ported was needed: no result */
} MiTrimRes;
/* MaTrimSurfToPlane::DoTrim 0x1804cacd0 on one surface (trim_surfs_to_a_plane 0x18056ed00): the face from the stored loops (nl 0: untrimmed),
   plane = (unit normal, d), keep = the point on the kept side. Returns DoTrim's value. */
int mi_trim_to_plane(ISrf *s, int nl, const int *np, double (*const *lp)[2], double chord, double tol, const double plane[4], const double keep[3],
                     int delun, int split, int keepm, int extend, int interf, MiTrimRes *R);
void mi_trim_res_free(MiTrimRes *R);
/* a surface given to the Trim kernels: the NURBS (knots normalised) and its stored loops as the record holds them (normalised like the knots;
   nl 0 = an untrimmed surface) */
typedef struct { ISrf *s; int nl; const int *np; double (*const *lp)[2]; } MiTrimIn;
/* MaTrimSurfToSurf::DoTrim 0x1804cbc30 (trim_surfs_to_surfs 0x180564220 after its set swap): the surfaces A[0..nA) against the surface B; keepA /
   keepB the model-space keep points (eval_surf of the picks), trimA = Trim option < 2, trimB = (option & ~2) == 0; RA[i] per A surface, RB for B.
   Returns DoTrim's value. */
int mi_trim_to_surfs(MiTrimIn *A, int nA, const double keepA[3], MiTrimIn *B, const double keepB[3], int trimA, int trimB, int split, int keepm,
                     int extend, double chord, MiTrimRes *RA, MiTrimRes *RB);
/* Normals > Orient (SurfaceNormalOrientApp::DoNormals 0x180109ed0 + the Ma coedge library): S[0..n) the picked surfaces (ISrf.rev = the record's normal bit),
   chord = surf_step_chord_dev, tol = the system tolerance; flipped[i] = 1 when surface i ends with its normal reversed (the record must be flipped).
   Returns 0, or 1 when a path NOT PORTED was needed (nothing flipped). */
int mi_orient(MiTrimIn *S, int n, double chord, double tol, int *flipped);
/* Surfaces > Fillet to Surfaces' kernel (formats/surfaces_fillet_decode.md 3): one fillet surface as MaFilletSurf::MakeNURBFilletSurf makes it
   (surface_type 2): ncu x ncv (3) rational, orders ou (4) x ov (3), knots KU / KV, P[(row * ncu + col) * 3] the weighted points (x w, y w, z w), W the weights; the spine /
   rail A / rail B nodes after OrientFillets (u x y z dx dy dz per node) */
typedef struct { int ret, reversed, ncu, ncv, ou, ov, uper, vper; double *KU, *KV, *P, *W; int nseg[3]; double *node[3]; } MiFilNbs;   /* uper / vper: IsU/VPeriodic */
typedef struct { int nfil; MiFilNbs *f; const char *refused; int *del; } MiFilRes;   /* del (Fillet to Plane): per input surface, 1 = put on the delete list (+0x150) */
/* MaSurfSurfFillet(A, B, oneSet, r, joinTol, Fillet, Find Multiples, Both Sides; no trim / join / corners) + GenFilletSurfs 0x180491fd0;
   ent: the entity of each surface (MaSurface +8; NULL: all different). Returns 0, or 1 when no fillet was made; R->refused: a path NOT DECODED */
int mi_fillet_surfs(MiTrimIn *A, int nA, const int *entA, MiTrimIn *B, int nB, const int *entB, int oneset, double r, int findmult, int both,
                    double jointol, double chord, MiFilRes *R);
/* Surfaces > Fillet to Plane's kernel (formats/surfaces_fillet_decode.md 6): MaPlaneSurfFillet(A, plane, r, joinTol, Fillet, Find Multiples,
   Delete surfaces on other side of plane = delneg; no trim / join / corners) + GenFilletSurfs; plane = (unit normal, d) as FUN_18009eae0 makes it.
   Returns 0, or 1 when no fillet was made; R->del[i] = surface i to be deleted (RemoveDeletedSrfsFromDatabase); R->refused: a path NOT DECODED */
int mi_fillet_plane(MiTrimIn *A, int nA, const double plane[4], double r, int findmult, int delneg, double jointol, double chord, MiFilRes *R);
void mi_fil_res_free(MiFilRes *R);
/* Surfaces > Trim to Curves, projection View (trim_surfs_to_curves 0x1805686b0 -> MaTrimSurfToCurvesByView::DoTrim 0x1804c8e90, viewer/mccrvview.c):
   A[0..nA) the surfaces, keep = eval_surf of the pick, drive[0..nd) the chains' curves (mccrvview.c mv_chain; TranslateDriveCurve changes them),
   view = the view's third row (get_view_matrix); RA[i] per surface; *flip = this[0x180] (a curve left out: mccoreres 489). tabs / ntab (may be
   NULL): the tabcyl surfaces made (free them with mv_tab_free). Returns DoTrim's value; RA[i].refused: a path NOT DECODED (more than one surface). */
struct MvCrv;
int mi_trim_to_curves_view(MiTrimIn *A, int nA, const double keep[3], struct MvCrv **drive, int nd, const double view[3], int split, int keepm,
                           int extend, int interf, double chord, MiTrimRes *RA, int *flip, int *ntab, ISrf ***tabs);
#ifdef __cplusplus
}
#endif
#endif
