/* occt_solid - the solids made here on OpenCASCADE (user decisions SOL-1..SOL-3, formats/occt_xt.md 9, formats/extrude.md 4): the Extrude
 * kernel (sld_extrude 0x1800d5730), Mastercam's face / edge names of each op (McEptr records, formats/solid_history.md 3), the body as
 * Parasolid XT (viewer/occt/occt_xt.cpp) and the display / pick queries of solid25.h's Body API.
 * Without HAVE_OCCT every call fails ("built without OpenCASCADE"). Units: the part's (mm or inch); XT is written in metres. */
#ifndef OCCT_SOLID_H
#define OCCT_SOLID_H
#include <stddef.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif

typedef struct OcsBody OcsBody;        /* a solid body + the names of its faces / edges and its ops' record lists; reference counted */

/* one chain entity, exact (the chain's line / arc entities; formats/extrude.md 4.9: ps_arc_to_ps_arc's circle) */
typedef struct {
    int type;                          /* 1 line, 2 arc, 3 NURBS curve (class 0x80 record) */
    double p0[3], p1[3];               /* line: the entity's start / end (its own direction) */
    double c[3], ax[3], xd[3], r;      /* arc: centre, circle axis, parameter-0 direction, radius (ps_arc_to_ps_arc: axis = view Z, negated
                                          for a negative sweep; xd = view X) */
    double t0, t1;                     /* arc: the entity's interval on that circle, t0 < t1 (t1 - t0 = 2 pi: a full circle) */
    int rev;                           /* traversed end -> start in the chain */
    int ent;                           /* the entity (F.ents index): ref1 of its names (written as its eptr) */
    const unsigned char *nb;           /* type 3: the entity's record (F.crvs), its part t0 .. t1 (its parameters) */
    int pc;                            /* type 3: the number of this piece of the entity (a closed curve is two edges), ref2 of its profile edge's name */
} OcsSeg;
typedef struct { const OcsSeg *s; int n; int closed; } OcsChain;
/* one chain group (sec. 4.5): ch[0] the root loop, then its holes (not thin); thin: the group's closed and open chains */
typedef struct { const OcsChain *ch; int nch; double dir[3]; } OcsGroup;   /* dir: the group's first chain's direction (4.1), unit */
typedef struct {                       /* SLD_EXTRUDE_PARAMS (sld_ops.h SldExtP) */
    int type, method, reverse, both, split, draft, draft_rev, thin, thin_dir, draft_ends;
    int single;                        /* "Create a single operation" (app+0x340): Cut / Boss of several groups in one boolean, else one op each */
    double dist, draft_ang, thick, thick2;   /* draft_ang in radians */
    int rev; double rax[6], ra0, ra1;  /* a Revolve (formats/solid_revolve.md): axis = two world points, start / end angle in degrees; the op is built unnamed */
    int loft, ruled;                   /* a Loft (formats/solid_loft.md): the group's chains are the sections in order; the op is built unnamed */
    int sweep; const OcsChain *path;   /* a Sweep (formats/solid_sweep.md): the groups' profiles carried along the path chain; the op is built unnamed */
} OcsParams;

/* sld_extrude: Create -> one new body per group (*out, *nout = ng); Cut / Boss -> the target modified (*out[0], *nout = 1). op = the op id
   the names are made for (Create: 0; Cut / Boss: the target's op count). tol = system tolerance; metric = part units (Through all margin).
   0 on failure with *err_id / *err_cap = the mcgeomsldres message / caption (extrude.md 5; 0 = none decoded). */
int ocs_extrude(const OcsBody *target, const OcsGroup *g, int ng, const OcsParams *p, double tol, int metric, OcsBody ***out, int *nout,
                int *err_id, int *err_cap, char *err, size_t errn);
/* a Block (prim 15: pv = xmin xmax ymin ymax zmin zmax) / Cylinder (17: pv = r, len, c[3], dir[3]) of the Bounding Box panel; no names */
OcsBody *ocs_primitive(int prim, const double *pv, char *err, size_t errn);
/* the Solids > Simple primitives in a frame (see occt_solid.cpp): kind 0 block, 1 cylinder, 2 sphere, 3 cone, 4 torus; d as occt_prim_faces' */
OcsBody *ocs_prim_ax(int kind, const double org[3], const double axis[3], const double ref[3], const double d[6], char *err, size_t errn);
/* the target search (FUN_1800d8d70 / FUN_1800da960, extrude.md 1.1 step 6) over bodies[0..nb-1]: the body every group's tool clashes with
   (or its reversed tool: flip[k] = 1), the smallest mean distance of its Z faces to the chain planes; -1 = none */
int ocs_target_search(OcsBody *const *bodies, int nb, const OcsGroup *g, int ng, const OcsParams *p, double tol, int metric, int *flip);
/* Automatically determine operation type's body (FUN_1800d96f0 -> FUN_1800da960(.., 0, 1, 0), extrude.md 4.8): anc / dir = the arrow records
   (3 ng each), pairs (2 ng) = the chosen body's (min, max) extent along each record's direction from its anchor; -1 = none */
int ocs_auto_body(OcsBody *const *bodies, int nb, const OcsGroup *g, int ng, const OcsParams *p, const double *anc, const double *dir, double tol, int metric, double *pairs);

OcsBody *ocs_ref(OcsBody *b);
OcsBody *ocs_copy(const OcsBody *b);                  /* a copy with its own faces / edges, named alike (the history cache, sld_names.cpp) */
void ocs_abort_set(int on);                           /* 1: the running boolean / blend stops ("cancelled"); 0: cleared before a run */
int ocs_aborted(void);
double ocs_progress(void);                            /* 0..1 of the running boolean / blend */
int ocs_xt_cancelled(void);                           /* FUZZ-F8: this thread's last XT -> OCCT translation was cancelled (keep no verdict) */
void ocs_unref(OcsBody *b);
double ocs_volume(const OcsBody *b);
int ocs_bbox(const OcsBody *b, double lo[3], double hi[3]);      /* the tight box (BRepBndLib::AddOptimal); 0 = empty */
/* triangles (3 vertices x (x y z nx ny nz) per triangle, outward), deflection in part units; returns the count, *out malloc'd */
int ocs_mesh(const OcsBody *b, double defl, float **out);
int ocs_mesh_faces(const OcsBody *b, double defl, float **out, int **fntri, int *nface);   /* + each face's triangle count (TopExp = XT FACE order) */
/* the B-rep edges as line segments (x y z x y z each) for display; returns the count */
int ocs_edges(const OcsBody *b, double defl, float **out);
int ocs_hit(const OcsBody *b, const double o[3], const double d[3], double *t);   /* the nearest face hit t >= 0 along o + t d */
int ocs_nfaces(const OcsBody *b);
int ocs_nedges(const OcsBody *b);
int ocs_valid(const OcsBody *b);                                  /* BRepCheck_Analyzer */

/* the body as Parasolid XT (formats/occt_xt.md): scale = part units per metre (1000 mm, 39.37007874015748 inch); pk = 27 (X9:
   SCH_2700142_26105) or 28 (2017: SCH_2800143_28002); key = "sld_N". Malloc'd; NULL with err (what the writer refused) */
uint8_t *ocs_xt(const OcsBody *b, double scale, int pk, const char *key, size_t *n, char *err, size_t errn);
/* ocs_xt with the header DATE (NULL / "" = now), the CNC/mcEntinfoPtr attributes of a SldBodyOp's XT (entinfo != 0; formats/
   solid_import_save.md 3) and the EDGE / FACE node counts written (ne / nf may be NULL) */
uint8_t *ocs_xt_ex(const OcsBody *b, double scale, int pk, const char *key, const char *date, int entinfo, size_t *n, int *ne, int *nf,
                   char *err, size_t errn);
/* the shape as OCCT BRep text (malloc'd), e.g. for tests */
uint8_t *ocs_brep(const OcsBody *b, size_t *n);
OcsBody *ocs_from_brep(const uint8_t *s, size_t n);
OcsBody *ocs_from_xt(const uint8_t *xb, size_t n, double scale, char *err, size_t errn);   /* XT -> OCCT (xt_occt), no names */

/* ---- names (formats/solid_history.md 3; McEptr records). Records are numbered per body (0 .. ocs_nrecs - 1); a ref is a chain entity,
   another record, or none. Each op of the body has its three lists (McOperation +0x44 / +0x60 / +0x80). */
enum { OCS_REF_NONE = 0, OCS_REF_ENT = 1, OCS_REF_REC = 2, OCS_REF_VAL = 3 };   /* VAL: r1 / r2 written as the number itself (a primitive face's index, formats/solid_primitive_save.md 2) */
typedef struct { uint32_t kind; int op; int r1t, r2t; int64_t r1, r2; } OcsRec;
int ocs_nrecs(const OcsBody *b);
const OcsRec *ocs_rec(const OcsBody *b, int i);
int ocs_nops(const OcsBody *b);
/* the op's list (0: n1 names made, 1: n2 tool names, 2: n3 names gone) as record numbers; returns the count, *idx points into the body */
int ocs_op_list(const OcsBody *b, int op, int list, const int **idx);
/* 1 when the op's names follow decoded rules; 0 = an op whose naming is NOT DECODED (Both directions, Draft, Thin wall, primitives):
   why says which (the save refuses such solids) */
int ocs_op_named(const OcsBody *b, int op, char *why, size_t wn);
/* the op's input group (ocs_extrude's g index; -1 = all groups in one op) and a caller's tag (cui_feat.c: the feature index) */
int ocs_op_group(const OcsBody *b, int op);
int ocs_op_tag(const OcsBody *b, int op);
void ocs_op_set_tag(OcsBody *b, int op, int tag);
/* the record on a face / edge of the body (index in TopExp::MapShapes order of faces / edges), -1 none */
int ocs_face_rec(const OcsBody *b, int face);
int ocs_face_props(const OcsBody *b, int face, double p[5]);   /* SS-5: surface type, area, centroid (matching two bodies' faces) */
int ocs_edge_props(const OcsBody *b, int edge, double p[5]);   /* SLD-EDGE-a: curve type, length, centre of mass (matching two bodies' edges) */
int ocs_edge_rec(const OcsBody *b, int edge);

/* ---- Constant Fillet (formats/solid_fillet.md; sld_fillet 0x1800e2540 -> ps_fillet 0x180046d30). Sub-shape indices are 0-based in
   TopExp::MapShapes order of the body's faces / edges. */
typedef struct {                       /* SLD_FILLET_PARAMS (solid_fillet.md 0) */
    double radius;                     /* P+0x08, part units */
    int overflow;                      /* P+0x10: 0 Default, 1 Maintain blend, 2 Maintain edges - stored only; OCCT's own overflow handling
                                          builds all three (user decision SOL-F2, ours) */
    int mitered;                       /* P+0x14: one edge at a time (ps_fillet's per-edge loop) */
    int propagate;                     /* P+0x15 (the command refuses 0 before the kernel: SOL-F1) */
} OcsFilP;
/* ps_fillet on OCCT: BRepFilletAPI_MakeFillet (ChFi3d_Rational, Add(radius, edge) per edge: OCCT builds each contour over the tangent
   edges), all edges in one build, or (mitered) one build per edge with the remaining edges carried through the history (FUN_18004b210).
   The result is a copy of b with one op appended: n1 = the new names (0x2e blend faces with ref1 = the record of the edge it replaced,
   0x17 edges with refs = their two faces, 0x33 / 0x2d split pieces), n3 = the records gone (FUN_18004a4b0, solid_fillet.md 5.3).
   ne == 0: success, an op with empty lists (FUN_180036310 with no edge left). 0 on failure (*out NULL, err = OCCT's reason). */
int ocs_fillet(const OcsBody *b, const int *edges, int ne, const OcsFilP *p, OcsBody **out, char *err, size_t errn);
/* PK_EDGE_is_smooth (FUN_180036310 drops such edges) stood in by BRepLib::ContinuityOfFaces(edge, f1, f2, 1e-10) >= G1 (user decision SOL-F5,
   ours: EncodeRegularity's default angle). An edge with fewer than two faces is not smooth. */
/* ---- Chamfer (formats/solid_chamfer.md; sld_chamfer 0x18010a260 -> ps_chamfer 0x18003ff90 -> FUN_180032890): type 0 One Distance, 1 Two Distance
   (d1 on the picked face, d2 on the other), 2 Distance and Angle (d1, angle d2 in degrees); distances in part units. sides[i] = the edge's
   side byte (the picked face is the edge's second face), NULL = all 0. Smooth edges are skipped; an edge's Parasolid ranges follow
   FUN_180032890's 2D solve (equal to the distances at right angles). The result carries the blend names like ocs_fillet's. */
typedef struct { int type; double d1, d2; int propagate, mitered; } OcsChamP;   /* mitered: stored, built as one batch (OCCT's MakeChamfer; ps_chamfer's edge-by-edge loop NOT reproduced) */
int ocs_chamfer(const OcsBody *b, const int *edges, const int *sides, int ne, const OcsChamP *p, OcsBody **out, char *err, size_t errn);
/* ---- Variable Fillet (formats/solid_fillet.md 12; sld_var_fillet 0x1800e2ef0 -> ps_var_rad_fillet -> FUN_18003a820 -> BLECVR): per edge k[i] radius
   points, s = the normalized parameter on the edge's interval (t = t0 + s (t1 - t0), FUN_18003a820), r = the radius (part units). linear = P+0 == 1
   (Linear, KI option 0x3e85); else Smooth. The law between the points is OCCT's (ours, formats/solid_fillet.md 12.6): Linear = piecewise linear in
   the spine parameter, Smooth = Law_Interpol through the points. Every edge of an OCCT contour must be one of `edges` (a tangent continuation without
   radius points: 0, err "NOT PORTED ..."). Names as ocs_fillet's. */
int ocs_var_fillet(const OcsBody *b, const int *edges, int ne, const int *k, const double *const *s, const double *const *r, int linear,
                   OcsBody **out, char *err, size_t errn);
/* the edge's vertices (TopExp::Vertices, the edge's first / last parameter; 0-based in TopExp::MapShapes VERTEX order: ps_get_edge_vertices) */
int ocs_edge_verts(const OcsBody *b, int edge, int v[2]);
/* the point at the normalized parameter s of the edge's interval (ps_get_edge_interval + ps_get_edge_point) */
int ocs_edge_eval(const OcsBody *b, int edge, double s, double p[3]);
/* the edge's point nearest to the line o + t d: *s its normalized parameter, *dist its distance to the line (PK_TOPOL_range_vector stand-in) */
int ocs_edge_nearest(const OcsBody *b, int edge, const double o[3], const double d[3], double *s, double *dist);
/* ---- Face to Face Fillet (formats/solid_fillet.md 13; sld_face_face_fillet 0x1800e1e60 -> ps_face_face_fillet -> FUN_180035800 -> PK_FACE_make_blend).
   Built only where OCCT makes the same blend: constant radius between two sets of faces that meet along common edges (the rolling-ball blend of those
   edges, BRepFilletAPI_MakeFillet). Anything else: 0 with *why = 1 no common edge between the sets, 2 the tangent continuation of a common edge leaves
   the sets (propagate off), and err; *why = 0 = a kernel failure. */
int ocs_fxf(const OcsBody *b, const int *f1, int n1, const int *f2, int n2, double radius, int propagate, OcsBody **out, int *why, char *err, size_t errn);
/* ---- Shell (formats/solid_shell.md; sld_shell 0x180166370 -> ps_shell_body -> PK_BODY_hollow_2). faces = the faces left open (none: a closed cavity); dir 0 inward t1,
   1 outward t2, 2 both (union of the two). 0 on failure with err ("Cannot shell body with all faces open." = sld 338). */
typedef struct { int dir; double t1, t2; } OcsShellP;
int ocs_shell(const OcsBody *b, const int *faces, int nf, const OcsShellP *p, OcsBody **out, char *err, size_t errn);
/* ---- Thicken (formats/solid_thicken.md; sld_thicken -> ps_thicken_sheet_op -> PK_BODY_thicken_3): b a sheet; dir 0 Direction 1 (t1, against the face normal),
   1 Direction 2 (t2, along it), 2 Both. The result carries one more op with the 0x2f / 0x31 / 0x1a / 0x19 names (Both: unnamed). err = sld 567 / 875 text */
int ocs_thicken(const OcsBody *b, int dir, double t1, double t2, OcsBody **out, char *err, size_t errn);
OcsBody *ocs_brick_from_xt(const uint8_t *xb, size_t n, double scale, const int *enodes, int ne, const int *fnodes, int nf, char *err, size_t errn);   /* a SldBodyOp's body named in list order (7.10) */
OcsBody *ocs_brick_from_brep(const uint8_t *s, size_t n);   /* a shape named as an imported brick (op 0: edges kind 0, faces 0x34) */
/* ---- Trim by Plane (formats/solid_trim_plane.md): the part of b on the normal side of the plane (flip: the other side) is kept; split: the other side is returned as a second body.
   out[0] = the kept part (the body's history + an unnamed op), out[1] = the rest (split only). 0 on failure with err. */
int ocs_trim_plane(const OcsBody *b, const double org[3], const double nrm[3], int split, int flip, OcsBody *out[2], int *nout, char *err, size_t errn);
/* ---- Draft Faces (formats/solid_draft.md): the faces tilted by `angle` (radians, signed) about their intersection with the reference face's plane; a positive angle widens the part going away from the reference face (Parasolid's sign, checked on the real kernel).
   The result is b with an unnamed op. 0 on failure with err. */
int ocs_draft(const OcsBody *b, int ref_face, const int *faces, int nf, double angle, OcsBody **out, char *err, size_t errn);
/* ---- Draft, all four modes (sld_draftface 0x180113b60; formats/solid_draft.md): mode 0 Face (ref_face), 1 Plane / 3 Extrude (dir, the plane org / nrm), 2 Edge (dir, ref_edges[i] =
   face i's hinge edge); rev negates the direction; angle in radians (negative: the direction negated). Names as ps_draft_faces. */
typedef struct { int mode, ref_face, rev; const int *ref_edges; double dir[3], org[3], nrm[3]; } OcsDraftP;
int ocs_draft2(const OcsBody *b, const OcsDraftP *p, const int *faces, int nf, double angle, OcsBody **out, char *err, size_t errn);
/* ---- Trim to Surface/Sheet (formats/solid_trim_plane.md): the tool = surf (an untrimmed NURBS net: cp w, wx, wy, wz per point, nv rows of nu - as OccOpenSurf) or
   sheet (a sheet body); the front side (the tool normal's side) kept, flip the back; split: the other side's pieces as new bodies. out has room for 8. *eid = the sld
   message on failure (673 would destroy solid, 674 does not bisect, 552 failed). */
typedef struct { int nu, nv, du, dv, nku, nkv; const double *ku, *kv, *cp; } OcsNurbs;
int ocs_trim_sheet(const OcsBody *b, const OcsNurbs *surf, const OcsBody *sheet, int split, int flip, OcsBody **out, int *nout, int *eid, char *err, size_t errn);
/* ---- Patterns (formats/solid_pattern.md): a copy of b moved by the row-major 3 x 4 matrix m (names dropped), and an op marked unnamed with the reason */
OcsBody *ocs_moved(const OcsBody *b, const double m[12]);
void ocs_op_unname(OcsBody *b, int op, const char *why);
/* ---- Boolean (formats/solid_boolean.md): type 11 Remove, 12 Common, 13 Add; the tools in turn. 0 on failure with *eid = the mcgeomsldres message (658, 668 / 671 / 672, 539 / 553 / 554). */
int ocs_boolean(const OcsBody *target, OcsBody *const *tools, int nt, int type, OcsBody **out, int *eid, char *err, size_t errn);
/* SLD-N3 (formats/surface_selection.md 7.15): a stored Boolean op replayed with Mastercam's names (sld_names.cpp): all tools in one boolean, the tool
   entities named 0x3d / 0x3e / 0x43 / 0x44 (ref1 = the tool record, ref2 = VAL the tool solid's eptr TEPTR[i]). The tools' records are copied into
   the result with op = OCS_FOREIGN_OP - (the record's op index in tool i's body) - OCS_FOREIGN_TOOL * (tbase + i): tbase = the tools the
   history's earlier Boolean ops used (0 for the first). 0 on failure. */
enum { OCS_FOREIGN_OP = -1000000, OCS_FOREIGN_TOOL = 10000 };
int ocs_boolean_replay(const OcsBody *target, OcsBody *const *tools, const int64_t *teptr, int nt, int tbase, int type, OcsBody **out, char *err, size_t errn);
/* a stored Pattern of features (SldPatternOp with P+0 == 1; formats/solid_pattern.md "Replay"): per patterned Extrude Cut / Boss op its groups + params
   (the tool is made again, FUN_1800e5470) and OPI = its index in the body's op list; M[i] = instance i's 3 x 4 matrix, IX[i] its number in the
   pattern. The instances' faces are named 0x55 (ref1 = the feature op's record of the face, ref2 = VAL IX), the edges without a name 0x54. 0 on failure */
typedef struct { const OcsGroup *g; int ng; OcsParams p; int opi; } OcsPatFeat;
int ocs_pattern_replay(const OcsBody *target, const OcsPatFeat *f, int nf, const double (*m)[12], const int *ix, int nx, double tol, int metric, OcsBody **out, char *err, size_t errn);
int ocs_edge_smooth(const OcsBody *b, int edge);
int ocs_face_edges(const OcsBody *b, int face, int **out);        /* PK_FACE_ask_edges (no seams / degenerated edges); malloc'd */
int ocs_edge_faces(const OcsBody *b, int edge, int f[2]);         /* ps_get_edge_faces: the count (0..2) */
/* Shift + click (sld_add_tangent_edge_sel -> ps_edge_find_tangents / sld_add_tangent_face_sel): the edges joined to `edge` at their vertices
   with tangent continuity / the faces joined to `face` over smooth edges, incl. the start; malloc'd. ps_edge_find_tangents @1800432e0
   (decoded 2026-11-30, ~/mastercam-re/work/sld_actsel/edgetan.c) is one Parasolid call: PK_EDGE_find_g1_edges(edge, 1e-6 / (1000 metric |
   39.37007874015748 inch), options NULL) - a tolerance of 1e-6 part units in Parasolid's metres - whose edges are appended without
   duplicates. The walk itself (the G1 test, branching vertices, closed loops, whether the start edge is returned) is inside pskernel.dll
   (third-party, NOT DECODED, as the faceter): ours - edges sharing a vertex whose tangents there are parallel within 1e-6 rad, every
   such edge followed (branches and closed loops included), the start edge included */
int ocs_tangent_edges(const OcsBody *b, int edge, int **out);
int ocs_tangent_faces(const OcsBody *b, int face, int **out);
/* the same with the smoothness tolerance given (PK_EDGE_is_smooth's angle, rad; ocs_tangent_faces: 1e-10, SOL-F5). sld_add_tangent_face_sel's
   walk (mcgeomsld FUN_1800a8570 @1800a8570) calls PK_EDGE_is_smooth with 1e-5 (.rdata 0x1802ccba0); BRepLib::ContinuityOfFaces stands in */
int ocs_edge_smooth_tol(const OcsBody *b, int edge, double tol);
int ocs_tangent_faces_tol(const OcsBody *b, int face, double tol, int **out);
/* a part solid's XT: FACE in XT node index order (xt_brep_topo's order), the tangent faces in that order; malloc'd */
int ocs_xt_tangent_faces(const uint8_t *xb, size_t n, double scale, int face, double tol, int **out);
int ocs_sub_center(const OcsBody *b, int kind, int idx, double c[3]);
int ocs_is_solid(const OcsBody *b);                                   /* the body has a solid (0: a sheet; Trim to Sheet's is_solid_a_sheet) */
int ocs_sub_dir(const OcsBody *b, int kind, int idx, double d[3]);       /* Draft to Edge's direction: a planar face's outward normal (kind 0) / a line edge's direction (1); 0 = neither */   /* ps_get_bbox_center: kind 0 face, 1 edge */
int ocs_find_rec(const OcsBody *b, int kind, int rec);            /* the face (0) / edge (1) carrying record rec, -1 */
/* the picks of sld_pick_one_ent with mask 7 on one body: the nearest face hit along o + t d (*face, *t); *edge = an edge of the body within
   `ap` (part units, measured perpendicular to the ray) of the ray, the nearest along it; -1 when none. 1 when something was hit */
int ocs_pick(const OcsBody *b, const double o[3], const double d[3], double ap, int *face, int *edge, double *t);
/* line segments (x y z x y z) of an edge (kind 1) or of a face's boundary edges (kind 0) for the selection highlight; malloc'd */
int ocs_sub_lines(const OcsBody *b, int kind, int idx, double defl, float **out);

#ifdef __cplusplus
}
#endif
#endif
