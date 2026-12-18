/* lathe_bdry.h - Mastercam 2017 lathe boundary polygons: a port of mcmachinedef.dll's BOUNDARYCLASS (BoundaryClass.cpp) and the free
 * boundary-entity helpers it calls (XlateBdryEnt, FindOuterBoundary, IntersectLineBdry, ...). Used by the lathe rapid / home-position
 * moves (lathe_rapid.c: TOOLPATHOPCLASS, mclathe.dll) for the tool, chuck and stock outlines.
 * Sources: decomp/mdef_bdry_deep.c, decomp/mdef_boundaryclass.c (Ghidra project ~/mastercam-re/ghidra_mdef, program mdef; dumps local,
 * decomp/ is git-ignored). Every function cites its BOUNDARYCLASS method / free function and address. Spec: ../formats/lathe_nci_records.md 4.8.
 * Pure: no McamFile, no globals. */
#ifndef LATHE_BDRY_H
#define LATHE_BDRY_H
#include <stddef.h>
#include <stdint.h>

/* struct tp_ent (0x78 bytes), the boundary entity: +0 type (2 line, otherwise arc), +0x10 start p_3d, +0x28 end p_3d; arcs: +0x40 centre
   p_3d, +0x58 radius, +0x60 start angle, +0x68 sweep (rad) (XlateBdryEnt 0x180047820, GetEntPt2d 0x180044a60, ReverseBdryEnt 0x180046600).
   Fields whose meaning is not decoded keep their offset as name. */
typedef struct LbEnt {
    int32_t type;
    uint8_t f04[4];
    uint8_t f08[8];
    double s[3];
    double e[3];
    double c[3];
    double r, sa, sw;
    uint8_t f70[8];
} LbEnt;

/* one polygon of the class (0x68 bytes in BOUNDARYCLASS this+8, 0x4b of them: InitData 0x1800372c0): +0 entities, +8 count (-1 after
   InitData), +0x20 / +0x28 point list, +0x30 min x, +0x38 min y, +0x40 max x, +0x48 max y (SetExtents 0x18003b710) */
typedef struct LbPoly {
    LbEnt *e;
    int32_t n;
    uint8_t f0c[4];
    uint8_t f10[8];
    uint8_t f18[8];
    double (*pt)[2];
    int32_t npt;
    uint8_t f2c[4];
    double minx, miny, maxx, maxy;
    uint8_t f50[0x18];
} LbPoly;

#define LB_NPOLY 0x4b

/* intpt_type (0x30): +0 point, +0x10 t on the boundary entity, +0x18 t on the other entity, +0x20 / +0x24 their indices (-1 none), +0x28 kind
   1 crossing / 2 tangent / 3 overlap (AddIntPt 0x18003e9b0) */
typedef struct { double p[2], t1, t2; int32_t i1, i2; uint8_t type; uint8_t pad[7]; } LbIpt;
struct Cc2CtourRec;

/* the BOUNDARYCLASS object: the polygons and the fields the ported methods read (InitData 0x1800372c0 / InitTolerances 0x180037620) */
typedef struct LbClass {
    LbPoly p[LB_NPOLY];
    int metric;             /* IsMetric() */
    double tol;             /* tol_exref, the system tolerance */
    double chord_dev;       /* curve_chord_dev_exref */
    double scale;           /* this+0x18: MathScale = 1000 */
    double t20, t28, t30, t38;  /* this+0x20 .. +0x38 (InitTolerances) */
    /* scratch of the class the ported methods use (intersection list this+0x48 / count this+0x1308, ...) is private to lathe_bdry.c */
    void *priv;
    const char *not_ported; /* set by a method that met a branch this port does not cover (what): the caller must refuse (NOT DECODED) */
    /* added: DLL globals / class fields the methods read (lb_init sets the defaults; the caller may set the part's values) */
    double wcs_x, wcs_y;    /* this+0x1340 / +0x1348, the WCS origin (InitData: 0; InitWCS 0x1800376e0 not ported) */
    double nc_tol;          /* mccore nc_tol (find_direction 0x180168260); default 0.002 metric / 0.0001 inch (config 1008) */
    double min_arc_length;  /* mccore min_arc_length_exref (ScaleBdryEnt, BreakBdryArcQuadrants, ..); 0.02 / 0.0002 (config 1003) */
    uint8_t cur_op_541;     /* cur_op_exref[0x541] (mclathe's current op byte 0x541, StartBdryAtXYLimit / Get*IDRapidYCoord) */
} LbClass;

/* InitData + InitTolerances. 1 = ok */
int lb_init(LbClass *c, int metric, double tol, double chord_dev);
void lb_free(LbClass *c);

double lb_math_scale(const LbClass *c);                              /* MathScale 0x180038ce0 */
int lb_polygon_defined(const LbClass *c, int k);                      /* PolygonDefined 0x180039fb0 */
void lb_dealloc(LbClass *c, int k);                                   /* DeAllocCtourMem 0x180032080 + DeAllocPtListMem 0x1800320c0 */
int lb_copy_geo(LbClass *c, int src, int dst);                        /* CopyGeo 0x180031e40 */
void lb_copy_from(LbClass *c, const LbClass *src, int k);              /* ours: polygon k of another class (BackupSetupComponents 0x1801e05d0 keeps copies) */
int lb_set_extents(LbClass *c, int k);                                /* SetExtents 0x18003b710 */
int lb_translate(LbClass *c, int src, int dst, const double v[2]);    /* Translate 0x18003d080 */
int lb_stretch(LbClass *c, int src, int dst, const double v[2], int16_t flag);   /* Stretch 0x18003c960 (FindOuterBoundary 0x180157a00) */
int lb_b2_in_b1(LbClass *c, int b1, int b2);                          /* B2InB1 0x18002f630 */
int lb_b2_touches_b1(LbClass *c, int b1, int b2);                     /* B2TouchesB1 0x18002fb30 */
int16_t lb_ystatus(LbClass *c, int k);                                /* YStatus 0x18003d790 */
double lb_min_x(LbClass *c, int k, char raw);                         /* MinX 0x180039150 */
double lb_max_x(LbClass *c, int k, char raw);                         /* MaxX 0x180038cf0 */
double lb_min_y(LbClass *c, int k, char raw);                         /* MinY 0x180039380 */
double lb_max_y(LbClass *c, int k, char raw);                         /* MaxY 0x180038f20 */
/* GetMinY 0x180035db0 / GetMaxY 0x180034fb0 (the overload with LIM) and GetMinY 0x180036170 / GetMaxY 0x180035350 (without) */
int lb_get_min_y(LbClass *c, int k, double x1, double x2, double lim, double *out, char raw);
int lb_get_max_y(LbClass *c, int k, double x1, double x2, double lim, double *out, char raw);
int lb_get_min_y2(LbClass *c, int k, double x1, double x2, double *out, char raw);
int lb_get_x_at(LbClass *c, int k, double y, int max, double *out);      /* GetMaxX 0x180034c60 / GetMinX, its two Y the same: the greatest / least X of the polygon at Y */
int lb_get_max_y2(LbClass *c, int k, double x1, double x2, double *out, char raw);
/* GetMaxX 0x180034c60 / GetMinX 0x180035a40: the extreme x over y1 .. y2 */
int lb_get_max_x2(LbClass *c, int k, double y1, double y2, double *out, char raw);
int lb_get_min_x2(LbClass *c, int k, double y1, double y2, double *out, char raw);
int lb_mirror(LbClass *c, int src, int dst, uint8_t how);            /* Mirror 0x1800399b0 */
int lb_scale(LbClass *c, int src, int dst, double f);                 /* Scale 0x18003b060 */
int lb_start_bdry_at_xy_limit(LbClass *c, int k, char which, int flag);   /* StartBdryAtXYLimit 0x18003c4e0 */
int lb_get_from_2pts(LbClass *c, int k, const double p1[2], const double p2[2]);   /* GetFrom2Pts 0x180033d10 */
int lb_import_bdry_ents_as(LbClass *c, int k, const LbEnt *e, int n, double scale, uint8_t b6);   /* ImportBdryEnts (with the colour 8 and the +0x54 byte the DLL call passes, as the stored records keep them) */
int lb_get_from_bdry_ents(LbClass *c, int k, const LbEnt *e, int n, int16_t orient);   /* GetFromBdryEnts 0x180033f80 */
int lb_get_from_lbdry(LbClass *c, int k, const uint8_t *rec, uint32_t n);   /* GetFrom_lbdry 0x1800346d0 (rec = the lathe_bdry record, LBDRY ent +0x68) */
int lb_quadrant_arcs(LbClass *c, int k);                              /* QuadrantArcs 0x18003a9c0 */
char lb_endpts_ok(LbClass *c, int k, char fix);                       /* EndptsOK 0x180032eb0 */
int lb_offset_ctour(LbClass *c, int src, int dst, double d);          /* OffsetCtour 0x180039db0 */
char lb_valid(const LbClass *c, int k);                               /* Valid 0x18003d710 */
void lb_validate(LbClass *c, int k);                                  /* Validate 0x18003d730 */
void lb_invalidate(LbClass *c, int k);                                /* Invalidate 0x180037e40 */
int lb_bdry_ents_to_pt_list(LbClass *c, int k);                       /* BdryEntsToPtList 0x18002fca0 */
/* ComputeWeirdIDCase's step (mclathe 0x1801da7c9 ..): BdryEntsToPtList, StartAtXYLimit 0x18003c270 (ORIENT, SPINDLE, TOP, 1), IntersectLinePoly 0x180037ac0
   with the vertical line X, Y0 .. Y1, and with 2 or more hits GetXYLimOnInterval 0x1800369a0(first hit + 1 .. last hit, 1, 3) on LIM; DeAllocPtListMem */
void lb_xy_lim_on_interval(LbClass *c, int k, int orient, int spindle, int top, double x, double y0, double y1, double lim[2]);
int16_t lb_test_point(LbClass *c, int k, const double p[2], char raw); /* TestPoint 0x18003cc70: -1 / 0 out / 1 on / 2 in */
/* GetMaxIDRapidYCoord 0x1800348d0 / GetMinIDRapidYCoord 0x1800356a0 (int top, uchar k1, uchar k2, double lim, double *out, char raw) */
int lb_get_max_id_rapid_y(LbClass *c, int top, int k1, int k2, double d, double *out, char raw);
int lb_get_min_id_rapid_y(LbClass *c, int top, int k1, int k2, double d, double *out, char raw);
/* free functions with the class context: FindOuterBoundary 0x180157a00 (may replace *e, freeing the old malloc'd list; 0 = failed)
   and QuadrantBdryArcs 0x1801586f0 (a new malloc'd list, NULL when *n < 1) */
char lb_find_outer_boundary(LbClass *c, int16_t orient, LbEnt **e, int32_t *n);
LbEnt *lb_quadrant_bdry_arcs(LbClass *c, const LbEnt *e, int32_t *n);
/* stock cutting (TOOLPATHOPCLASS::ToolDiffLinArc 0x1801e03a0): B1 := B1 minus B2 */
int lb_diff_b1b2(LbClass *c, int b1, int b2);                         /* DiffB1B2 0x1800323c0 (B2RectInB1Rect, then fix 0 / 1) */
int lb_diff_b1b2_fix(LbClass *c, int b1, int b2, char fix);           /* DiffB1B2 0x180032460 */
int lb_b2_cut_b1(LbClass *c);                                         /* B2CutB1 0x18002f620: the last DiffB1B2 took a piece of B2 */
/* ArcStretch 0x18002f150: polygon src (placed at the arc's start) swept along the arc a (a_3d: s, e, c, r, sa, sw, view) */
int lb_arc_stretch(LbClass *c, int src, int dst, const LbEnt *arc, int16_t flag);
/* ToolDiffArc 0x1801e0220: PtsTo2DArc + arc_2d_to_3d(view 1) into a type-4 tp_ent. 1 = ok */
int lb_pts_to_arc_ent(LbClass *c, const double p1[2], const double p2[2], const double ctr[2], char cw, LbEnt *out);

/* the free helpers mclathe's CAppBdry calls (lathe_appbdry.c) */
int16_t lb_test_point_t(LbClass *c, int k, const double p[2], double tl, double f, char raw);   /* TestPoint 0x18003ccb0 */
void lb_intersect_line_bdry(LbClass *c, const LbEnt *bd, long n, const LbEnt *L, long iL, long max, LbIpt *ip, int32_t *nip);
long lb_intersect_bdrys(LbClass *c, const LbEnt *a, long na, const LbEnt *b, long nb, long max, LbIpt *ip);   /* IntersectBdrys 0x180045da0 */
void lb_ent_pt2d(LbClass *c, const LbEnt *e, double t, double p[2]);
double lb_tan_to_bdry_ent(LbClass *c, const LbEnt *e, double t, double u[2]);
void lb_reverse_bdry_ent(LbClass *c, LbEnt *out, const LbEnt *e);
void lb_xlate_bdry_ent(LbClass *c, const LbEnt *in, const double v[3], LbEnt *out);
LbEnt *lb_ctour_recs_to_bdry_ents(LbClass *c, const struct Cc2CtourRec *rec, long n, long off, uint8_t b6, int32_t *cnt);
int lb_import_bdry_ents(LbClass *c, int k, const LbEnt *e, long n, double scale);
int lb_p2equal(const double a[2], const double b[2], double t);
int lb_p3equal(const double a[3], const double b[3], double t);
/* (lathe-parthandling2) BdryEntsToCtourRecs 0x18002fc70 (a malloc'd list, free()) / CtourRecsToBdryEnts 0x180031f90 on polygon k */
struct Cc2CtourRec *lb_bdry_ents_to_ctour_recs(LbClass *c, int k, long *cnt);
int lb_ctour_recs_to_bdry_ents_k(LbClass *c, int k, const struct Cc2CtourRec *r, long n, double scale);

int lb_line_arc_ints(LbClass *c, const double L[4], const double A[5], double P[4], double T[4], double tl);   /* 0 none, 1 / 2 points, -1 touching (T: line, arc per point) */
int lb_arc_arc_ints(LbClass *c, const double A1[5], const double A2[5], double P[4], double T[4], int *cnt, char *conc, double tl);   /* 5 / 6 = 1 / 2 points; conc = one circle */
#endif
