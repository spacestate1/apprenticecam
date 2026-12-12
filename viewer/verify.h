/* verify - stock-removal simulation for the 2D mill ops: a dexel-column model of the stock, replayed
 * against the NcMotion list (the same motions Backplot plays, nc_post.h). Mastercam's own Verify is ModuleWorks
 * (mw*.dll / machsim.dll): there is no Mastercam code to port, so THE ENGINE IS OURS (like geo2d.c): the grid,
 * the sweep and the meshing are our design; the inputs (motions, tool profiles, stock box) are the decoded ones.
 * The window around it is the Mastercam Simulator copy (../formats/simulator.md, core_ui/cui_verify.c, viewer-qt
 * simwin.cpp); the ModuleWorks precision / resolution is NOT DECODED. */
#ifndef VERIFY_H
#define VERIFY_H
#include "mcam_load.h"
#include "nc_post.h"

/* The stock: a grid of vertical DEXEL COLUMNS, each a list of material intervals [lo, hi] bottom to top (ours, 2026-12-10; before
 * that one height per cell). A Top-plane cut of a plain tool lowers the column's top exactly as the height map did; a side cut, a
 * tilted-plane cut or an undercut (T-slot, dovetail, lollipop) splits a column into several intervals. Why this and not voxels /
 * a distance field / three dexel directions: Z stays exact (double), Top-plane results, speed and memory stay what they were,
 * and the cost grows only where a cut really leaves several intervals (formats/simulator.md 10). Limits: XY is resolved to one
 * cell (a side floor lies within half a cell of the true one, as a Top-plane wall always did). */
typedef struct { double lo, hi; int klo, khi; } VfSeg;       /* one interval; klo / khi = the cut key that made its bottom / top face (-1 = the stock's own face) */
typedef struct { int n, cap; VfSeg s; VfSeg *more; int kvoid; } VfCol;   /* n <= 1: s; n > 1: more[n]. kvoid: the key that emptied the column (-1 = never held material) */
typedef struct { unsigned char *data; size_t n; int *kvoid; } VfSnap;   /* a packed copy of the columns */
typedef struct {
    int nx, ny;             /* cells */
    double x0, y0, cell;    /* grid origin (corner of cell 0,0) and pitch */
    double ztop, zbot;      /* stock Z range (a box stock: every column's) */
    VfCol *c;               /* nx*ny columns */
    double xmin, ymin, xmax, ymax;   /* stock box (the grid covers it exactly) */
    VfSnap init;            /* the uncut columns (vf_reset) */
    double vol0;            /* sum of the uncut columns' heights */
    /* rapid-collision warnings: a rapid move that removed material (positions, capped) */
    double (*warn)[3]; int nwarn, capwarn;
    /* the cut colour key (OURS, the stand-in for ModuleWorks' per-face cut data that its WorkpieceDrawMode 12 / 3 / 2 colours,
       formats/simulator.md 9): KEY goes into the face a cut makes */
    int key;
    /* tool collisions (formats/simulator.md 12): the caller sets CHECK (VFE_* to look at) and HITKEY (the colour key of what a collision cuts
       away); every vf_cut puts what it found in HIT */
    int check, hit, hitkey;
    double *bmax; int bnx;  /* an upper bound of the tops in each block of VF_BLK x VF_BLK columns, to pass over empty ones fast */
} VF;
#define VF_BLK 16
/* column CI's intervals, bottom to top; *N = how many */
static inline const VfSeg *vf_col(const VF *v, size_t ci, int *n) { const VfCol *c = &v->c[ci]; *n = c->n; return c->n > 1 ? c->more : &c->s; }
/* the column's top of material (its key in *KEY; NULL = not wanted); -INFINITY = no material left */
double vf_top(const VF *v, size_t ci, int *key);

/* tool cutting profile: the tool's lower surface as zsurf(r) = height above the tip at radius r, NS samples over [0, rmax]; built
   from the decoded parametric profile (toolprofile.c tp_polyline). IV: the heights the tool fills at each sample radius (an undercut
   tool has gaps); an interval that reaches the top of the tool goes on upward without end (ours: the tool came from there). */
#define VF_NS 96
#define VF_NIV 4
#define VF_NP 256
typedef struct VfStamp VfStamp;
/* the tool's sections (Mastercam's Flute "Cutting Length" / Shaft "Shoulder" / Arbor "Shank" / Holder): the result bits of
   MachineSimulation.VerificationHelper_CollisionReported */
enum { VFE_FLUTE = 1, VFE_SHOULDER = 2, VFE_SHANK = 4, VFE_HOLDER = 8 };
#define VF_NPP 80
typedef struct { int np; double r[VF_NPP], h[VF_NPP], rmax; } VfPart;   /* an outline (radius, height above the tip) from the axis round to the axis */
typedef struct {
    double rmax, zsurf[VF_NS];
    int approx;                                 /* 1 = tp_build refused the tool: a bare cylinder of its diameter (ours) */
    int simple;                                 /* 1 = one interval without end at every radius (no undercut) */
    unsigned char ni[VF_NS]; double iv[VF_NS][VF_NIV][2];
    int np; double pr[VF_NP], ph[VF_NP];        /* the outline (radius, height) from the tip up, for tilted axes */
    VfStamp *st[24]; int nst;                   /* cached footprints per axis and section (vf_cut) */
    double fl;                                  /* flute length; 0 = not known */
    int parts; VfPart part[3];                  /* the sections behind the cutting length that are known (VFE_*): shoulder, shank, holder */
} VfTool;

VF *vf_new(double xmin, double ymin, double xmax, double ymax, double ztop, double zbot, double cell);
void vf_free(VF *v);
/* the stock's columns from a closed triangle mesh (9 doubles per triangle, world) instead of the box vf_new filled: STL, solid and
   turned box stock. Returns the number of columns the mesh leaves open (odd crossings: left empty), -1 = no memory. */
int vf_stock_mesh(VF *v, const double *tri, int ntri);
/* the profile of a part tool; falls back to the bare cylinder of Tool.dia when tp_build fails (ours).
   Returns 0 when the tool has no diameter. Free with vf_tool_free. */
int vf_tool(const Tool *tl, VfTool *out);
void vf_tool_free(VfTool *t);
/* cut one motion with TOOL; FR = the motion's tool plane (nc_post.h; NULL = world, the tool axis +Z). Rapid motions cut too (a
   rapid through stock is a real cut) and add a warning. Arcs are subdivided to chord <= cell/2 (ours). Returns 1 if material was
   removed. The sections behind the cutting length remove material too (Mastercam's Material Cutting defaults: all on), and those in
   v->check that meet material, plus a rapid that cuts (VFE_FLUTE), go into v->hit. Every face a cut makes takes v->key (the caller's: the verified operation's index, formats/simulator.md 9). */
int vf_cut(VF *v, VfTool *tool, const NcMotion *m, const NcFrame *fr);
void vf_reset(VF *v);                           /* back to the uncut stock: no cut keys, no warnings */
double vf_volume_removed(const VF *v);          /* vs the uncut stock, cubic units */
/* mesh of the current surface: *out = malloc'd x y z nx ny nz r g b per vertex, 3 per tri; returns vertices.
   CELLRGB (nx * ny * 3: the Compare display): each cell's faces in its colour, walls in their own cell's. CELLRGB NULL (the
   cut-colour display): a face takes its key's colour KEYRGB (3 per key, NKEY keys; key -1 or none: STOCKRGB), a wall the key of
   the gap it looks into (the cut that exposed it); the stock's outer sides STOCKRGB. Ours. */
int vf_mesh(const VF *v, const float *cellrgb, const float *keyrgb, int nkey, const float stockrgb[3], float **out);
/* the target's top Z per cell (TRI: 9 doubles per triangle; -1e300 = not covered), malloc'd; ours */
double *vf_target_top(const VF *v, const double *tri, int ntri);
/* op-boundary snapshots for backward seek */
void vf_snap(const VF *v, VfSnap *s);
void vf_restore(VF *v, const VfSnap *s);
void vf_snap_free(VfSnap *s);

/* the stock box for the selected ops: job_setup_stock_corners (mccore.dll 0x1805e4dc0, decoded 2026-10-20):
   box min = origin + OFF, max = min + size, with OFF from the corner selector (group +0x1690). The bottom is
   extended past through-cuts (drill tips below the plate; OURS - the mesh needs a floor). When the sizes are 0
   the box is the motions' bounds grown by the largest tool radius; the top is ZTOP_HINT (the selected ops'
   highest top of stock) when given, else the highest feed-motion point (OURS - Mastercam's no-stock fallback
   is NOT DECODED). USE_SETUP 0 = that estimate in any case (cui_verify.c, which builds the Stock Setup's stock itself, formats/simulator.md 11).
   Returns 0 when there are no motions. */
int vf_stock_box(const McamFile *f, const NcMotion *m, int n, const NcFrame *fr, double max_tool_r, double ztop_hint, int use_setup, double box[6]);
#endif
