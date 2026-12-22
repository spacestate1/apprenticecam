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
    int mw_prec_index;      /* the Simulator's Precision slider (VerifySettings.PrecisionIndex, 0..10, default 5; 10 = adaptive, not handled:
                               taken as 5) and VerifySettings.PrecisionFactor (default 1, settings file only): KinematicTree.UpdatePrecision */
    float mw_prec_factor;
    float *mw_mesh; int mw_mesh_nt;   /* the stock's triangles as vf_stock_mesh got them (9 floats each), for the port's field: Mastercam
                               gives every stock to the engine as a mesh (SetMesh), a box as the cube (@18011a4c0), the rest rasterized
                               (mw_field_rasterize, @1805a7690; with MCAM_MW_MESH_STOCK=1 only); NULL = a box stock or the columns are not the mesh's (vf_set_initial) */
    int mw_mesh_mc;         /* the stock's triangles are Mastercam's own (cui_verify.c): an STL file's floats, or machsim's cylinder mesh
                               (cui_vfopts.c vfo_cyl_stock, cast to floats as machsim FUN_180178a80): the port's field is made from it;
                               or a solid's OCCT mesh at Mastercam's tolerances (MW-SOLID: an approved approximation of Parasolid's faceting,
                               cui_vfopts.c vfo_solid_stock_tris). Other meshes (a stock model, the display's facets): MCAM_MW_MESH_STOCK=1 only */
    struct VfMw *mw;        /* unless MCAM_MW_ENGINE=0: the ModuleWorks engine port (mw_cut.h) the eligible cuts go through; NULL = not used */
    int mw_ours;            /* a cut since the uncut stock went through our engine, or an operation's snapshot was restored: the field does
                               not hold the stock, the display / volume are the columns' (MW-8 Q1 a) */
    int mw_draw_mode;       /* the caller's WorkpieceDrawMode (MainWindowViewModel.UpdateColorScheme): 12 Color Loop off (0 = 12), 3 by
                               operation, 2 by tool */
    int mw_edges;           /* the caller's RenderOptions ShowEdges (SimStreamAbstractRenderer.UpdateRenderSettings: VerifySettings.ShowEdges
                               at high mesh quality, else 0): the field's display mesh gets its edge lines (vf_mesh_lines) */
    double nc_tol;          /* the caller's system nc_tol (config 1008, McSysTol.nc_tol; 0 = not given): a peck drill cycle's end test
                               (mcverify FUN_18000d780 nc_tol_exref); without it the pecks stay one drill motion (ours) */
    int mw_have_last; double mw_last[3];   /* the end of the last motion cut (world; a drill cycle's first rapid starts there: mcverify
                                              FUN_18000e1b0 from the last point it sent, +0x6e8); cleared with the field (mw_drop) */
    float mw_ctol, mw_htol; /* the caller's Tolerances CollisionTolerance / HolderCollisionTolerance in the job's units (VerificationHelper.
                               UpdateParameters: SetCollisionTolerance slot 99 / 107; 0.1524 mm / 0.006 in and 0, mw_engine.md 10.af; 0 = not
                               given: the engine's default 0.006 stays): the rapids' split length and collision tolerances (10.au) */
    int mw_quality;         /* the caller's MeshQuality (UpdateRenderSettings: 1 high, 2 low = running with Turbo Mode; 0 = 1).
                               mwvEngine_SetMeshQuality @180060eb0: a change sends every sub-volume again (ForceRedraw @18004aa60);
                               the height field's Render does not read it otherwise (mw_engine.md 10.af) */
    /* Compare through the port (mw_engine.md 10.bc; the caller's applied Refresh): the target's triangles (9 doubles each, world;
       SetTarget slot 51), the bands (StockCompareColors: CMP_N ends and r g b 0..1 each, UpdateColorScheme -> draw mode 13, scheme
       Add per entry) and the offset (Stock to leave: SetDeviationOffset slot 60). CMP_N 0 = Compare off. CMP_GEN: bumped by the
       caller when the target changes (the target is built again) */
    const double *mw_cmp_tri; int mw_cmp_ntri, mw_cmp_n; const double *mw_cmp_end; const float *mw_cmp_rgb; double mw_cmp_off; unsigned mw_cmp_gen;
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
    int tp_err, type;                           /* tp_build's code; the tool's type (traces) */
    int simple;                                 /* 1 = one interval without end at every radius (no undercut) */
    double mw_ndia, mw_tlen;                    /* (the trace) */
    int mw_narrow;                              /* the undercut is only a shoulder narrower than the flute (no neck, no taper) */
    int mw_fields;                              /* a straight shank (TlShankType 0): machsim builds the tool from its fields alone (the outline's
                                                   undercut from a neck / taper value does not reach the engine) */
    unsigned char ni[VF_NS]; double iv[VF_NS][VF_NIV][2];
    int np; double pr[VF_NP], ph[VF_NP];        /* the outline (radius, height) from the tip up, for tilted axes */
    VfStamp *st[24]; int nst;                   /* cached footprints per axis and section (vf_cut) */
    double fl;                                  /* flute length; 0 = not known */
    double mw_fl;                               /* the ModuleWorks tool's flute length: the op tool's +0x290 as it is (machsim @180435f50 +0x58) */
    int parts; VfPart part[3];                  /* the sections behind the cutting length that are known (VFE_*): shoulder, shank, holder */
    int mw_kind;                                /* the ModuleWorks tool Mastercam makes of it (machsim @1808357b0): 0 mwEndMill (type 10, no
                                                   chamfer), 1 mwSpherMill (type 11), VF_MW_CHAMF mwChamferMill (type 12), -1 another
                                                   (not ported: our engine) */
#define VF_MW_CHAMF 12
#define VF_MW_PROF 24                           /* cadcam::mwGenericRevolvedTool from the tool's profile (types 23 / 24, machsim @1808357b0 case
                                                   0x17 / 0x18 -> @18083d4d0): mw_pseg, mw_pn lines (x0 y0 x1 y1 from the tip up), mw_tpl */
#define VF_MW_DRILL 3                           /* mwDrill (type 3): mw_ch = the point's height radius / tan(angle / 2), mw_cang the angle */
#define VF_MW_BULL 19                           /* mwBullMill (type 19, @180376f90): mw_cr the corner radius (op tool +0x10) */
#define VF_MW_CDRILL 101                        /* mwCenterDrill (type 1, @180378de0): mw_cd = h1, h2, drill diameter, drill length (mwverifier
                                                   @180706e70's two cones), mw_cang the tip angle, mw_csha the shoulder angle */
    double mw_cd[4], mw_csha;
#define VF_MW_TAP 102                           /* mwTapRH / mwTapLH (types 4 / 5, @18037d310 / @18037ca70): the general intersectors (mwverifier
                                                   has no 3-axis conversion of a tap); mw_ch the point's height, mw_cang the tip angle */
    double mw_cr;
    double mw_ctip, mw_ch, mw_cang;                    /* VF_MW_CHAMF: the tip diameter (op tool +0x3f8, 1e-10 at least) and the cone's height
                                                   (dia / 2 - tip / 2) / tan(angle) (machsim @180377600) */
    double mw_la, mw_sd;                        /* the mill's length +0x60 = max(op tool +0x2a0, the shaft's GetCuttingDepth + 1e-7) and the
                                                   shaft's diameter (the shoulder's; machsim @180435e40 / @180435f50) */
    int mw_arb; double mw_ad, mw_alen;          /* the arbor (machsim @18084a2f0 -> @18084a820): 1 a cylinder (shank type 0, @18040f0d0) of
                                                   diameter mw_ad, mw_alen high above mw_la; 0 none (|length| <= 1e-6, @18040f470); 2 the
                                                   contour mw_ap (shank types 1 / 2, @18040f1f0; mw_anp (r, z) points, z from mw_la); 3 a
                                                   cylinder of a negative length (shank type 0, L - ShoulderLength < -1e-6: a tool without
                                                   a true length): the engine's general intersectors for the whole tool (mw_engine.md 10.aq);
                                                   -1 one the port has not got (a contour of a negative length, an inverted cone, a contour
                                                   not from 0) */
    double mw_ap[2 * 8]; int mw_anp;
    double mw_pseg[4 * 64], mw_plen; int mw_pn;   /* + ShoulderLength (+0x2a0, @18083daa0's len) */
                                                        /* VF_MW_PROF: the profile's lines (toolprofile.c tp_build = TlAssemblyItem::GetProfile) */
    double mw_sl;                               /* the shoulder length as the tool has it (traces) */
    double mw_tpl, mw_oal;                      /* TruePhysicalLength (+0x870) and OAL (op tool +0x298): the holder's transform (10.ai) */
    int mw_hold; float mw_hc[16][4], mw_heb[3]; int32_t mw_hid; double mw_hrz[2 * 64], mw_hxl; int mw_hnp, mw_hxf;   /* + the profile points, transform (traces)   /* the op's holder through the port (vf_tool_holder): mw_hold solids (bottom radius, top radius, z from, height; cylinders and
                                                      cones, mw_cut.c mw_holder_solids; mw_heb the element's box)
                                                      of the ASSOC 31 record mw_hid; -1 = none / not ported (the holder stamp, our engine) */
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
/* the operation's holder (mcam_holder.h: N sections of its ASSOC 31 record IDN; N <= 0 none) as Mastercam's Verify sends it (mcverify
   FUN_1800065d0 -> "Define holder (profile)", Offset 0; the unit scale VerifyTool +0x1368 +0x10 is 1.0 from its constructor
   FUN_18002d7e0, the record in the part's units) and the engine builds it (mw_cut.c mw_holder_cyls): set on TOOL before its op's cuts.
   Ops without a record (Mastercam then sends the "mill\tools\" holder file's revolved profile: not decoded) keep mw_hold -1. */
void vf_tool_holder(VfTool *t, const double *sec, int n, int32_t idn);
/* cut one motion with TOOL; FR = the motion's tool plane (nc_post.h; NULL = world, the tool axis +Z). Rapid motions cut too (a
   rapid through stock is a real cut) and add a warning. Arcs are subdivided to chord <= cell/2 (ours). Returns 1 if material was
   removed. The sections behind the cutting length remove material too (Mastercam's Material Cutting defaults: all on), and those in
   v->check that meet material, plus a rapid that cuts (VFE_FLUTE), go into v->hit. Every face a cut makes takes v->key (the caller's: the verified operation's index, formats/simulator.md 9). */
int vf_cut(VF *v, VfTool *tool, const NcMotion *m, const NcFrame *fr);
void vf_set_initial(VF *v);
void vf_reset(VF *v);                           /* back to the uncut stock: no cut keys, no warnings */
double vf_volume_removed(const VF *v);          /* vs the uncut stock, cubic units */
/* 1 when the stock is the engine's field from a mesh (SetMesh's rasterized stock, verify.c mw_try): Mastercam Simulator shows no
   stock or removed volume (ubvs mainwindow.baml / the Verify help: no volume; mwverifier slots 243 / 244 have no caller in machsim,
   mcverify, mwverifiergui, ubvs), so the status line shows none for it (MW-9 answer, 2026-12-21) */
int vf_stock_mesh_field(const VF *v);
/* mesh of the current surface: *out = malloc'd x y z nx ny nz r g b per vertex, 3 per tri; returns vertices.
   CELLRGB (nx * ny * 3: the Compare display): each cell's faces in its colour, walls in their own cell's. CELLRGB NULL (the
   cut-colour display): a face takes its key's colour KEYRGB (3 per key, NKEY keys; key -1 or none: STOCKRGB), a wall the key of
   the gap it looks into (the cut that exposed it); the stock's outer sides STOCKRGB. Ours. */
int vf_mesh(const VF *v, const float *cellrgb, const float *keyrgb, int nkey, const float stockrgb[3], float **out);
/* while the ModuleWorks field holds the stock (every cut so far through the port, MW-8 Q1 a), vf_mesh without CELLRGB and with
   KEYRGB is the field's display mesh (mw_mesh.c, the scheme of v->mw_draw_mode with the keys' colours, the mesh colour STOCKRGB)
   and vf_volume_removed the field's (mw_field_volume). vf_mw_counts: then the nails, CNT[0] those never cut and CNT[1 + k] those
   of key k (NKEY keys); returns the nail count, or -1 when the columns are the stock. */
int vf_mw_counts(const VF *v, int nkey, int *cnt);
/* the edge lines of the field's display mesh as the last vf_mesh made it (ShowEdges, v->mw_edges; mw_mesh.c): 2 vertices per line,
   6 floats each (x y z r g b); returns the vertex count (0 = none), -1 when the field is not shown */
int vf_mesh_lines(const VF *v, float **out);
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
