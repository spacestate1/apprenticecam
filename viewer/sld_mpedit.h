/* Solids > Model Prep, the commands added 2026-12-05 (branch mp-next; formats/model_prep.md 8): the kernel on OpenCASCADE, kept apart from
   sld_modelprep.cpp (the first Model Prep commands) so the two can change independently. Same conventions as sld_modelprep.h: the input is a
   body's OCCT BRep text (ocs_brep), a result a new BRep text (malloc'd), face / edge indices in TopExp::MapShapes order, err the reason. */
#ifndef SLD_MPEDIT_H
#define SLD_MPEDIT_H
#include <stddef.h>
#include <stdint.h>
#include "occt_solid.h"                 /* OcsSeg: a line / arc entity exact */
#ifdef __cplusplus
extern "C" {
#endif

/* Split Solid Faces, Flowlines (SolidsSplitFaceApp FUN_1801f4c40): the point p taken to the face (FUN_1801f5610 PK_TOPOL_range_vector),
   its (u, v) (FUN_1801f6340 PK_SURF_parameterise_vector), PK_FACE_split_at_param at u (dir 0, token 0x5636), at v (dir 1, 0x5637), or at u
   and then at v on every piece (dir 2). *uv gets (u, v); *nfaces the body's face count after. NULL with err on failure */
uint8_t *mpe_split_param(const uint8_t *br, size_t n, int face, const double p[3], int dir, double uv[2], int *nfaces, size_t *outn, char *err, size_t errn);
/* Split Solid Faces, Wireframe (FUN_1801f4890): the curves (lines / arcs) projected on the face by PK_CURVE_project - along the unit
   direction dir both ways when dir != NULL (Project using construction plane: the active plane's Z, FUN_1801f5fa0), else normal to the face -
   and imprinted. *nfaces the body's face count after. NULL with err on failure */
uint8_t *mpe_split_curves(const uint8_t *br, size_t n, int face, const OcsSeg *segs, int ns, const double *dir, int *nfaces, size_t *outn, char *err, size_t errn);
/* Modify Fillet (sld_modify_blend 0x1800fe090): the blend radius of a fillet face - a cylinder's radius, a torus' minor radius (the
   PK_FACE_identify_blends radius FUN_1801f2aa0 reads); 0 = not a fillet face here */
double mpe_blend_radius(const uint8_t *br, size_t n, int face);
/* Modify Fillet's apply FUN_1800fc8c0 -> FUN_1800fd270: PK_FACE_change on every listed face, change 0x5631 (the blend radius) = r. Here:
   the fillet faces removed (BRepAlgoAPI_Defeaturing, as PK_FACE_delete_blends) and the edges their tangent supports meet in re-filleted at r
   (BRepFilletAPI_MakeFillet). NULL with err on failure */
uint8_t *mpe_fillet_radius(const uint8_t *br, size_t n, const int *faces, int nf, double r, size_t *outn, char *err, size_t errn);

/* Modify Feature's Create body (FUN_1800ff070: PK_FACE_make_solid_bodies(faces, heal 0x46a3 / retry 0x46a1, check 1) -> one body list) and
   Remove and create body (FUN_1800ff720: PK_FACE_remove_to_solid_bodies(faces, 0x46a3, 0x46a3 / retry 0x46a1, 0x46a1, check 1) -> list A =
   the original's side (may hold the original itself), list B = the bodies made from the removed faces); formats/model_prep.md 9.2.
   OCCT stand-in (MP-12 answered 2026-12-05, option b): H = the body with the faces removed and healed (mpk_delete_faces_heal = the Remove
   path); the feature bodies = the solids of (H - body) and (body - H). out[i] / outn[i] (malloc'd, at most cap) get them; *orig / *orign
   (when orig != NULL: Remove and create body) the healed body H. Returns the feature body count (0 allowed); -1 the kernel failed (= the PK call's error), -2 a feature body is not a valid solid
   (= a list B body with check 0x46b7 / a sheet: Remove and create body only - Create body skips it, FUN_1800ff070); err the reason */
int mpe_feature_bodies(const uint8_t *br, size_t n, const int *faces, int nf, uint8_t **orig, size_t *orign, uint8_t **out, size_t *outn, int cap,
                       int *nextra, char *err, size_t errn);
/* nextra (may be NULL): Remove and create body only - when the healed original falls into several solids, *orig is the one kept as the
   original (MF-5: OCCT's first) and out[0 .. *nextra - 1] are the other pieces (FUN_1800ff720's list A, made first), then the feature bodies */
/* Modify Feature's double-click (FUN_1801eb0e0 single = 0: FUN_1801eaac0 / FUN_1801eab10 / FUN_1801eb440 / FUN_1801ea8d0, formats/model_prep.md
   9.2.7; MF-7 (a): OCCT stand-ins for Parasolid's loop types, blend identification, smoothness and find_facesets): the faces of the feature
   holding face (TopExp order, sorted; at most cap). 0 = no feature (nothing bounds it, or the set is the whole body) */
int mpe_feature_faces(const uint8_t *br, size_t n, int face, int *out, int cap);

#ifdef __cplusplus
}
#endif
#endif
