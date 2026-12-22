/* mw_mesh.h - port of ModuleWorks' display triangulation of the 3-axis nail field (Verifier::mwvHeightFieldRendererOptimized and
 * mwvHeightFieldRenderManager::FillAbstractRenderer, mwverifier.dll 2016.04): the triangles Mastercam 2017's Verify draws
 * (SimStreamAbstractRenderer.TriangulateInternal -> the verifier's Render, slot 211). Decision MW-8; formats/mw_engine.md 10.ac.
 * Every rule cites the decompiled function it comes from. */
#ifndef MW_MESH_H
#define MW_MESH_H
#include <stdint.h>
#include "mw_field.h"

/* One vertex as Render gives it to the renderer (VerifierUtil::mwvAbstractRendererPrimitives::TriangleVertex, 40 bytes there:
 * the colour as 4 floats, the position, the normal; here the colour stays the 4 bytes the triangulator keeps, R in the low byte). */
typedef struct { float p[3], n[3]; uint32_t col; } MwMVtx;
/* One sub-volume's triangles (a renderer group): vertices in the order of first use, 3 indices per triangle (@1801f37d0). */
typedef struct { MwMVtx *v; uint32_t nv, cv; uint32_t *ix; uint32_t ni, ci;
    /* the edge lines (ShowEdges; renderer slot 7, group + the sub-volume count): LineVertex = colour, position (the normal here 0),
     * in the order the lines first use them, 2 indices per line */
    MwMVtx *lv; uint32_t nlv; uint32_t *lix; uint32_t nli; } MwMBatch;

/* The workpiece colour scheme (Verifier::mwvVertexDataVisualizer, the workpiece's +0xe8; mwverifier.dll 2016.04) as Mastercam
 * sets it: SimStreamColorScheme.UpdateVerifierColorScheme (mwsimstreammanager) calls SetDrawMode (slot 189), GetColorScheme
 * (slot 196) for that mode, the scheme's Clear (slot 8, @1800f5450) and Add(end, r, g, b) per entry (slot 5, @1800f50e0);
 * SimStreamAbstractRenderer.UpdateRenderSettings sets the mesh colour (SetMeshColor, slot 194, @180060c90). Colours are 4 bytes,
 * R in the low byte (the renderer sends them as floats byte / 255). */
typedef struct { float end; uint32_t col; } MwSchemeEntry;
typedef struct {
    int mode;              /* the WorkpieceDrawModes value (Mastercam: 12 one colour, 3 by operation, 2 by tool, 13 compare) */
    int type;              /* the scheme's +8 that SetDrawMode @18013e7d0 makes of it (12 -> 15, 3 -> 9, 2 -> 1, 13 -> 16, ...) */
    uint32_t own;          /* +0x278: the mesh colour (uncut stock, walls, bottom); its alpha byte goes into every colour */
    MwSchemeEntry *e; int n, cap;   /* the mode's entries, sorted by end (Add's lower_bound insert) */
    float offset;          /* type 16 (Compare): the scheme's +0x30 (slot 14 @180406bf0) subtracted from a nail's deviation before the
                              band lookup (@1801b42d0); which value Mastercam puts there is NOT DECODED (expected: DeviationOffset =
                              Stock to leave, ApplyRefresh; mw_engine.md 10.bc) */
} MwScheme;
void mw_scheme_init(MwScheme *s, int draw_mode);   /* SetDrawMode; no entries, mesh colour 0 */
void mw_scheme_free(MwScheme *s);
void mw_scheme_clear(MwScheme *s);
int mw_scheme_add(MwScheme *s, float end, float r, float g, float b);   /* returns the entry's index, -1 = no memory */
void mw_scheme_mesh_color(MwScheme *s, float r, float g, float b, float a);
/* @1801b42d0: the colour of nail A (its +0x14 word names its move history entry in F). Ported for the types Mastercam's
 * Verify uses outside Compare: 15, 9, 1; any other type gives the mesh colour (not ported). */
uint32_t mw_scheme_colour(const MwScheme *s, const MwField *f, const MwNail *a);

/* Compare (mw_engine.md 10.bc): the target mesh (SetTarget slot 51 -> mwvEngine_SetTarget @180065d70 -> the field comparer
 * mwvFieldWorkPieceComparerDistTool @1803beef0) with the vertical-ray tester (mwvMeshRayIntersector @180586370 / @18058b2b0: an
 * N x N grid over the targets' XY box, N = min(100, 1 + (int)(0.8 sqrt(triangles)))) and the closest-point structure
 * (DistCalcMesh @1808880d0: points welded, degenerate triangles dropped (@1808899c0), the kd-tree @18088dad0 with PCA-oriented leaf
 * boxes, walked by @180891280 with its per-leaf triangle cache). The caller gives the Pulldown output (mw_pull_mesh) as Mastercam
 * does (bTryToCloseBorders). */
typedef struct MwKdNode MwKdNode;
typedef struct {
    float *p; int np; int32_t *t; int nt;   /* points (3 floats), triangles (3 point indices) */
    float *tr;                              /* per triangle the closest-point record (@18088abc0: 8 floats) */
    int n; float x0, y0, cx, cy;            /* the ray grid (+0x28 / +0x2c corner, +0x4c / +0x50 cell sizes, +0x44 N) */
    int *cs, *cl;                           /* cell c's triangles: cl[cs[c] .. cs[c + 1]) */
    float wc[3], wn[3]; int wvalid;         /* @1808920f0's per-thread warm start: the last closest point (one thread here) */
    float tol;                              /* the workpiece's +0x94 CalcDistance's side probes use: its precision (set by mw_field_deviations) */
    float *dp; int32_t *dt; float *dr; int dn; /* DistCalcMesh: welded points, kept triangles, their records (@18088abc0) */
    MwKdNode *kd; int nkd;                  /* the kd-tree (node 0 the root) */
} MwTarget;
int mw_target_build(MwTarget *g, const float *pts, int np, const int32_t *tri, int nt);
/* The Pulldown pass's first stage (mwvPullDownMeshCreator @180475b70 -> @1804687a0 -> @180477090 -> @180476ff0 = the consistency
 * fixer @18063beb0 with (dedupe 1, mode 1, flip-if-negative 0); mw_engine.md 10.be): the corners welded by exact float position
 * (@180636360, hash @180637840: -0 == +0; the first index of a position is kept), faces added by @1806379b0 (edges (min, max) in
 * order ab, bc, ca; a face whose sorted edge triple was seen is dropped), faces repeated in a non-manifold edge's group dropped
 * (@18063b910), then @180638670: a breadth-first walk over the edge neighbours (non-manifold edges not crossed) making the orientation
 * consistent, each component flipped when its signed area sum is negative. OUT gets the triangles in the walk's order with the fixer's
 * vertex order (indices into PTS, welded); returns their count, -1 = no memory. Bit-identical to the DLL's
 * PullDownMesh_1_After_Consistency_Fixer dumps (tools/tests/mw_pulldown_oracle.sh). Not in the app's path yet: the region stage
 * (@18046dbc0) is not ported. */
int mw_pull_fix(const float *pts, int np, const int32_t *tri, int nt, int32_t **out);
/* The whole Pulldown pass (mwvPullDownMeshCreator @18046dbc0; mw_engine.md 10.bf): mw_pull_fix, the OpenMesh import (@1800a6f60),
 * the face types by normal z (band 0.015) and the regions (@180472f50), the meshes of type 1, 2 (reversed) and 3 regions
 * (@18046cfb0), the curtains from the up-facing regions' boundary edges down to the minimum Z (@180477d10), the join (@1802ea9a0).
 * *OPTS / *ONP the points, *OTRI the triangles (indices into *OPTS); returns their count, -1 = no memory. The comparer's target is
 * this mesh (bTryToCloseBorders, @1803c2610). Bit-identical to the PullDownMesh_5_Complete_Mw_Mesh dumps (mw_pulldown_oracle.sh). */
int mw_pull_mesh(const float *pts, int np, const int32_t *tri, int nt, float **opts, int *onp, int32_t **otri);
   /* 0, -1 = no memory / no triangle */
void mw_target_free(MwTarget *g);
/* CalcDistance @1803bf830 at P over the field's bottom Z0: the signed deviation (+ stock left, - gouge), NaN bits 0x7fffffff at or
 * below the bottom */
float mw_target_dev(MwTarget *g, const float P[3], float z0);
/* @1803bffa0 for every nail (CalculateDeviations @1803c0800): the packed deviation (@18005eb50) into the nail's +4 word; a nail
 * with no height gets 0, a nail whose word is not -1 keeps it */
void mw_field_deviations(MwField *f, MwTarget *g);
uint32_t mw_dev_pack(float v);          /* @18005eb50 with target id 0 (-1 = NaN 0xffffffff, 0x7fffffff = NaN) */
float mw_dev_unpack(uint32_t code);     /* @1800b49f0 of code >> 7 */

typedef struct {
    const MwScheme *scheme;   /* NULL: every colour 0 */
    int cap;           /* the leaf size the quadtree stops at (settings +0x650, default 8) */
    int steep;         /* settings +0xa4e (default 1): a triangle whose heights differ by tol or more is shaded on its own (@1802d77b0) */
    float steep_f;     /* settings +0x618 (default 1): tol = precision * steep_f */
    int fast_bottom;   /* the renderer's +0xb0 left from the sub-volume before (the bottom's form, @1802d51f0); updated */
    int edges;         /* ShowEdges (the scheme's +0x2c0; SetRenderOptions slot 304 +4, from SimStreamAbstractRenderer.
                          UpdateRenderSettings: VerifySettings.ShowEdges at high mesh quality, else 0): the edge lines */
    float sharp;       /* the scheme's +0x2c4 (the sharp-edge cosine); per-triangle sharp edges (@1802d0870) only while it differs
                          from the settings' +0x2a8 (0.1, also the default) */
    uint32_t edge_col; /* the lines' colour (@1801f5c40: settings +0x698 = 0 -> black with the mesh colour's alpha, else red) */
} MwMeshOpt;
void mw_mesh_opt_default(MwMeshOpt *o);

/* The sub-volume size (@1803eb170: (int)sqrtf(max(nx, ny)), stored at the workpiece's +0x16c): sub-volume (i, j) covers nails
 * [i * s, (i + 1) * s] x [j * s, (j + 1) * s] (inclusive, clamped to the field), i fastest. */
int mw_mesh_subvol(const MwField *f);
/* @1801f5c40: the edge lines' colour for the scheme (settings +0x698 is 0: (0, 0, 0) and the mesh colour's alpha) */
uint32_t mw_mesh_edge_colour(const MwScheme *s);
/* RenderSub (@1802d66e0) of the nails [x0, x1] x [y0, y1]: the top as the quadtree of flat and detailed leaves, the field's outer
 * walls where the rectangle touches them, the bottom. FAST = FastRenderSub (@1802d2b40, for a sub-volume never cut): the top as two
 * triangles. Returns 0, -1 = no memory. B is cleared first. */
int mw_mesh_render_sub(const MwField *f, int x0, int y0, int x1, int y1, int fast, MwMeshOpt *o, MwMBatch *b);
void mw_mesh_batch_free(MwMBatch *b);

#endif
