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

#ifdef __cplusplus
}
#endif
#endif
