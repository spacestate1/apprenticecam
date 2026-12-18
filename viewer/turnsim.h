/* turnsim - stock removal of the turning operations for the Simulator's Verify (core_ui/cui_verify.c). THE ENGINE IS OURS: Mastercam 2017's
 * Verify removes material with ModuleWorks (mw*.dll), which is not read or ported (formats/simulator.md 14). What goes in is decoded: the
 * stock and chuck outlines (lathe_stock.h), the stored toolpath (nc_post.h), the tool's insert and holder (lathe_simtool.h).
 *
 * A turned part is a solid of revolution, so the stock is kept as its profile in the half plane (z = along the spindle axis, r >= 0): a row of
 * slabs along z, and in every slab the material as segments [a(z), b(z)] whose inner and outer radius are straight lines over the slab. A cut
 * takes away the area a convex polygon covers (the insert moved along a line: the convex hull of its two ends); slabs are split where an edge
 * of the cut begins, ends or crosses the material, so the result is exact but for rounding, whatever the stock's size - there is no grid.
 * Material at radius r is gone when the cut covers (z, r) or (z, -r): the part turns. */
#ifndef TURNSIM_H
#define TURNSIM_H
#include <stddef.h>

typedef struct { double a0, a1, b0, b1; int klo, khi; } TsSeg;   /* the inner radius at the slab's two ends, the outer one; klo / khi: the cut key that made the face (-1 = the stock's own) */
typedef struct { double z; int n, cap; TsSeg *s; int kvoid; } TsSlab;   /* from z to the next slab's z; kvoid: the key that emptied it (-1 = never held material) */
typedef struct {
    TsSlab *sl; int n, cap;         /* sl[n - 1] is the end mark (no material) */
    double eps;                     /* lengths below this are no length (about 1e-7 of the size) */
} TurnSim;
typedef struct { double (*p)[2]; int n; } TsPoly;

/* the stock from its closed outline (N points, z and radius; the part below the axis is left out, even-odd). 0 = no material */
int tsim_init(TurnSim *t, const double (*p)[2], int n);
void tsim_free(TurnSim *t);
void tsim_copy(TurnSim *to, const TurnSim *from);                    /* TO is overwritten, not freed */
/* take a convex polygon away (any direction, any side of the axis). Returns the volume removed; *DEPTH (NULL = not wanted) the smaller of the
   removed area's extents in z and r: how deep the polygon went in (0 = it only touches) */
double tsim_cut(TurnSim *t, const double (*p)[2], int n, int key, double *depth);
double tsim_volume(const TurnSim *t);
/* the box of the material; 0 = none */
int tsim_box(const TurnSim *t, double *z0, double *z1, double *rmax);
/* the pieces that do not touch one of the NB boxes (z0, z1, radius; its end faces and its outside) within TOL are deleted: returns how many
   pieces went, *LEFT how many stay */
int tsim_drop_loose(TurnSim *t, const double (*box)[3], int nb, double tol, int *left);
int tsim_pieces(const TurnSim *t);
/* is (z, r) inside the material */
int tsim_inside(const TurnSim *t, double z, double r);
/* the outer radius at z (0 = none) */
double tsim_outer(const TurnSim *t, double z);
/* the surface, turned around the axis in NA steps: X Y Z NX NY NZ R G B per vertex, 3 per triangle, appended to *OUT (*NV vertices, *CAP
   floats, malloc'd). A point (z, r, angle) is drawn at org + z * ez + r * (cos * er + sin * et). KEYRGB: 3 per key (NKEY keys) */
void tsim_mesh(const TurnSim *t, const double org[3], const double ez[3], const double er[3], int na, const float *keyrgb, int nkey, const float stockrgb[3], float **out, int *nv, size_t *cap);
/* the same surface as bare triangles (9 doubles each), appended to *OUT (*NT triangles): the milling engine's stock (verify.h vf_stock_mesh) */
void tsim_tris(const TurnSim *t, const double org[3], const double ez[3], const double er[3], int na, double **out, int *nt, size_t *cap);

/* geometry helpers */
int tsim_hull(const double (*p)[2], int n, double (*out)[2]);         /* convex hull (counter-clockwise, no three in line); OUT holds N points */
/* a closed outline as convex pieces (one when it is convex; else triangles). Returns the count, *OUT malloc'd (free each p, then OUT) */
int tsim_convex_pieces(const double (*p)[2], int n, TsPoly **out);
#endif
