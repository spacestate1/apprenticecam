/* Solids > Model Prep on OpenCASCADE (formats/model_prep.md). Mastercam 2017's Model Prep (mcgeomsld.dll) edits only "brick"
   solids - one SldBodyOp (op type 0xe) and toolpath ops - and the result is a brick again (FUN_1801ec0a0: every edge record kind 0,
   every face 0x34), so the kernel here works on the body's shape alone: the input is a body's OCCT BRep text (ocs_brep), the
   result a new BRep text (malloc'd) that the caller stores as a brick (ocs_brick_from_brep / an imported-style part solid).
   Face indices are TopExp::MapShapes(FACE) order, as ocs_pick returns them. err gets the reason on failure. */
#ifndef SLD_MODELPREP_H
#define SLD_MODELPREP_H
#include <stddef.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif

/* Push/Pull (sldPushPullOffset FUN_1801e4f40: PK_FACE_change, change type 0x562d = offset): face i moved along its outward normal by
   dist[i] (part units; > 0 outward); the neighbours are extended / trimmed to it */
uint8_t *mpk_offset_faces(const uint8_t *br, size_t n, const int *faces, const double *dist, int nf, size_t *outn, char *err, size_t errn);
/* Move (sldPushPullMove FUN_1801ee470: PK_FACE_change with a transform): the planar faces translated by v (a translated plane = the
   plane offset by v . n). 0 / NULL with err when a face is not planar (NOT PORTED) */
uint8_t *mpk_move_faces(const uint8_t *br, size_t n, const int *faces, int nf, const double v[3], size_t *outn, char *err, size_t errn);
/* Remove Fillets (PK_FACE_delete_blends, FUN_1800fdf00) / Modify Feature's remove (PK_FACE_delete_2 with heal, FUN_1800ffb70): the
   faces deleted and the gap healed by extending the neighbours (BRepAlgoAPI_Defeaturing) */
uint8_t *mpk_delete_faces_heal(const uint8_t *br, size_t n, const int *faces, int nf, size_t *outn, char *err, size_t errn);
/* Remove Faces (FUN_18002ff10: the body copied, PK_BODY_set_type sheet, PK_FACE_delete_from_sheet): the faces left, one sheet per
   connected piece. Returns the count; out[i] / outn[i] malloc'd (at most cap) */
int mpk_delete_faces_sheet(const uint8_t *br, size_t n, const int *faces, int nf, uint8_t **out, size_t *outn, int cap, char *err, size_t errn);
/* Simplify (FUN_1801f98a0 PK_BODY_simplify_geom + FUN_1801f9bf0 PK_TOPOL_delete_redundant_2): *ngeom = the spline faces OCCT's
   canonical recognition finds analytic (their conversion is NOT PORTED: counted, not converted), *nred = faces + edges removed by
   merging same-domain faces / edges (ShapeUpgrade_UnifySameDomain). NULL when nothing was removed (*nred = 0) or on failure */
uint8_t *mpk_simplify(const uint8_t *br, size_t n, int *ngeom, int *nred, size_t *outn, char *err, size_t errn);
/* Hole Axis (DetectSolidHoleFeatures 0x180103760, the 0x58-byte records of FUN_180104880): the holes among the faces (all faces when
   nf < 0): internal cylindrical faces; faces on one axis with one radius are one hole. a = the hole's end at the axis' minimum, b at
   its maximum (PK_FACE_find_extreme along -axis / +axis projected on the axis), dir the cylinder axis, r the radius; split = the hole's
   faces cover less than a full turn (FUN_180066b70). Returns the count (at most cap) */
typedef struct { double r, dir[3], a[3], b[3]; int split, face; } MpHole;
int mpk_holes(const uint8_t *br, size_t n, const int *faces, int nf, MpHole *out, int cap);
/* Modify Feature's Ctrl pick (FUN_1801ec810): 1 and *r (part units) when face is an internal cylinder going all the way round */
int mpk_hole_radius(const uint8_t *br, size_t n, int face, double *r);
int mpk_hole_radii(const uint8_t *br, size_t n, double *r, int cap);   /* every face (at most cap): r[i] the radius, -1 not such a hole; the face count */
/* the face of the body nearest to p within tol (part units), -1 none (the script picks) */
int mpk_face_near(const uint8_t *br, size_t n, const double p[3], double tol);
/* Solids > From Surfaces (sld_do_stitching 0x1801d5f70 -> StitchSurfaces 0x1800f2dd0 -> FUN_1800f2af0 / FUN_1800f2290; formats/solid_from_surfaces.md):
   each surface a sheet (ps_surf_to_ps_sheet), the selected sheet solids copied, bs_body_heal_and_sew at tol, per result PK_TOPOL_delete_redundant +
   bs_body_heal_edges. ns untrimmed NURBS surfaces (MpNurbs: cp = w, wx, wy, wz per control point, nv rows of nu) and nb sheet bodies (BRep text).
   Returns the bodies made (out[i] / outn[i] malloc'd, at most cap): a closed result a solid, else a sheet (help mcsolids/Solids_fromSurfaces.htm);
   bad[i] = 1 when the body fails the check (FUN_1800f3d90 -> sld 527 / 528 / 227 asked by the caller); *nskip = inputs dropped by the
   input check (FUN_1800f3d90 on each sheet before the sew) */
typedef struct { int nu, nv, du, dv, nku, nkv; const double *ku, *kv, *cp; } MpNurbs;
int mpk_stitch(const MpNurbs *surfs, int ns, const uint8_t *const *sheets, const size_t *sheetn, int nb, double tol,
               uint8_t **out, size_t *outn, int *bad, int cap, int *nskip, char *err, size_t errn);
/* Solids > Create > Impression (SldImpression 0x18023da70, formats/solid_pattern.md "Impression"):
   mpk_extreme: sld_find_extreme 0x1800b77e0 - PK_FACE_find_extreme of every face of the body (or only the listed faces, nf > 0) along dir;
   *s = the largest dir . p (part units). 0 = no face. */
int mpk_extreme(const uint8_t *br, size_t n, const int *faces, int nf, const double dir[3], double *s);
/* FUN_1800ba300: the point of face f at the centre of its uv box (PK_FACE_find_uvbox, PK_SURF_eval of the oriented surface) */
int mpk_face_uvmid(const uint8_t *br, size_t n, int f, double p[3]);
/* FUN_18023cfc0: the extrusion of the chains (prism, from ocs_extrude's Create) minus a copy of the solid (PK_BODY_boolean_2, function
   0x3e1e subtract) with the selective option (selected_topolset: target_select 0x627b, one region selector = the prism's solid region, one
   help point = FUN_18023ce50's: the uv-box centre of the prism's start cap (the face in the chain plane, FUN_18023cd10) + dir x tol):
   the piece of the result holding the help point. cpt = a point of the chain plane, dir the extrusion direction (unit). *pieces = the
   solids of the plain cut (tests); NULL with err when no piece holds the help point (*quiet = 1: Mastercam shows only Parasolid's error) */
uint8_t *mpk_impression(const uint8_t *prism, size_t pn, const uint8_t *solid, size_t sn, const double cpt[3], const double dir[3], double tol,
                        size_t *outn, int *pieces, int *quiet, char *err, size_t errn);
int mpk_is_solid(const uint8_t *br, size_t n);              /* 1 a solid (PK_BODY_type_solid_c 0x15e1), 0 a sheet / nothing */
double mpk_volume(const uint8_t *br, size_t n);
double mpk_area(const uint8_t *br, size_t n);     /* the faces' area (tests: a sheet body has no volume) */
int mpk_counts(const uint8_t *br, size_t n, int *nfaces, int *nedges);

#ifdef __cplusplus
}
#endif
#endif
