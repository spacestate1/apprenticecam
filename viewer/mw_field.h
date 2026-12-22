/* mw_field.h - port of ModuleWorks' 3-axis stock model (Verifier::mwvFieldWorkpiece, mwverifier.dll 2016.04) used by
 * Mastercam 2017 Verify (decision SIM-MW1, MW-1..MW-5; formats/mw_engine.md 9). Verify uses it by default for what is ported (MW-6); MCAM_MW_ENGINE=0 turns it off.
 * Every rule here cites the decompiled function it comes from. */
#ifndef MW_FIELD_H
#define MW_FIELD_H
#include <stdint.h>
#include <stddef.h>

/* One nail, 0x2c bytes in the DLL (mwvFieldWorkpiece::Init @1803eac40 initialises it; @1804d23c0 updates it on a cut). */
typedef struct {
    float h;           /* +0: height above the field's z0; 0xcf000000 (-2^31) = no material */
    uint32_t id;       /* +4: -1 */
    float n[3];        /* +8 / +0xc / +0x10: normal as stored (+8 = ny, +0xc = nx, +0x10 = nz; @1804d23c0) */
    uint32_t raw[6];   /* +0x14 .. +0x28: as Init writes them (+0x14 -1, +0x18 u16 0x100 + byte 0, +0x1c -1, +0x20 0, +0x24 0) */
} MwNail;

/* One entry of the engine's move history (Verifier::mwvToolMoveSimulationList, the colour scheme's +0x290: a vector of entry
 * pointers; @1800906c0 / @180091d60 / @1800917d0 check an index against its size). A nail's +0x14 word names its entry:
 * (word >> 2) - 1 (@1804d2330 writes move * 4 + 4). What the display reads of an entry (@1801b42d0, @1802d77b0): the tool trace
 * (+0x10: slot 1 its start, slot 2 its end, slot 5 accepts the ArcCutChecker; an arc's centre at +0x24 / +0x28), the operation
 * (+0x68, SetOperation), the tool (+0x60 -> the tool list: its id, the SetTool id at +0xa0; its revolved profile's +0x20). */
typedef struct {
    int set;                    /* recorded (mw_cut.c); an index the caller never sent stays 0 (see mw_field_trace) */
    int arc;                    /* the trace is a mwvSweepHelixToolTrace (ArcCutChecker true) */
    float s[3], e[3];           /* the trace's start / end (a line's after the snap @180329060) */
    float c[2];                 /* an arc's centre x / y (+0x24 / +0x28) */
    float tool_d;               /* the tool's revolved profile data +0x20 (@180089590): the cutter diameter (oracle: arc cases, 5 / 8 / 12, flat and ball) */
    int32_t op, tool_id;        /* +0x68; the SetTool id */
} MwTrace;

typedef struct {
    int nx, ny;                 /* nail counts (@1801bc890) */
    float dx, dy;               /* spacing = length / (n - 1) */
    float lx, ly, lz;           /* box lengths */
    float x0, y0, z0;           /* box corner */
    float prec;                 /* the precision the field was made with */
    float geps;                 /* the border grid's epsilon (+0x10 / +0x3c of the grid @18048b050 the intersectors' faces round
                                 * columns / rows with, @1805523d0 / @180552450): mw_field_geps */
    MwNail *nails;              /* index iy * nx + ix (@180430b40) */
    MwTrace *tr; int ntr, ctr;  /* the move history (mw_cut.c numbers a move that reaches the stock: ntr before it) */
    /* the display's sub-volumes (the workpiece's +0xa8 list, 0x28 bytes each; @1803eb170): size SVS = (int)sqrtf(max(nx, ny))
     * (+0x16c), SVX x SVY of them (+0x170 / +0x174: (n - 1) / SVS, one more for a remainder), (i, j) at i + j * SVX covering nails
     * [i SVS, (i + 1) SVS] x [j SVS, (j + 1) SVS]. DIRTY (+0x10): to be sent again; UNCUT (+0x11): never cut (FastRenderSub). */
    int svs, svx, svy;
    uint8_t *sv_dirty, *sv_uncut;
    /* the volume calculator (the workpiece's +0x120, @18025e040): the blocks' sums (10 x 10 nails each) as last computed, and the
     * box (+0 .. +0x14) of the moves since (NonParallelPostProcessing @1802b67b0 -> @18025e3b0 -> the union @18003c470): only the
     * blocks it reaches are summed again (@18025d500). VALL: every block (a new or refilled field). */
    float vbox[6]; float *vblk; int vall;
    /* Render's state: REDRAW the workpiece's +0x194 (@1800ef120, mw_field_redraw), RENDERED the engine's +0x5c (the first Render) */
    int redraw, rendered;
    /* SmoothAnimation (the engine's +0x388 / Render's param_1[0x70], mwvSmoothAnimationHandling.cpp): SA_N (+0, 1 in every gdb run;
     * where it is set: not decoded), SA_SUM (+8, @1800f9630: one more per Cut, @180054640), SA_AVG (+0x10: SUM / N at a Render,
     * @1800f9640), SA_SET / SA_ON (+0x18 / +0x19). STAMP_ALL: the caller's stamp of every tool's pending (the workpiece's slot 0x130);
     * NULL: the tool's own. */
    uint64_t sa_n, sa_sum, sa_avg; int sa_set, sa_on;
    void (*stamp_all)(void *u); void *stamp_u;
} MwField;
/* @1800f9370 (from the move's simulation @180068e30, for a move the filter @180053640 passed): SmoothAnimation = @1800f92f0 (the
 * settings' +0x588 is -1 and +0x690 0: N == 0, or SUM / N <= +0x590 and AVG <= +0x590; +0x590 = 10, gdb of the settings block);
 * returns 1 when it is the first or differs from the last ("SmoothAnimation is ..."): the workpiece's slot 0x130 then stamps what
 * every intersector holds pending before the move (formats/mw_engine.md 10.aw) */
int mw_field_smooth(MwField *f);
/* @1800f6550(workpiece, V) -> @1800ef120 (when the workpiece's +0x8c is 0): the redraw state +0x194. V 0 (the end of a Render) -> 1;
 * V 1 -> 2 unless it is 3; V 2 (ForceRedraw @18004aa60: SetMeshQuality, SetRenderOptions' ShowEdges, SetMeshColor's new colour; the
 * first Render) -> 3; a state above 3 or another V: unchanged */
void mw_field_redraw(MwField *f, int v);
/* mwvEngine_Render @180056c60 up to the sub-volumes: the first Render requests a full redraw (+0x5c, @1800f6550(workpiece, 2));
 * the WorkpieceRenderVisitor @18006e2f0, when the redraw state is 3, calls the workpiece's slot 6 @1803ea2e0: its slot 0x130 (every
 * intersector of the map stamps what it has pending, @180269230 -> @18032ddd0 -> slot 2 of each, as before a VOLUME) and every
 * sub-volume to be sent again. Returns 1 when the caller must stamp every tool's pending now (before the mesh; the sub-volumes are
 * marked here). After the mesh: mw_field_render_end (Render's @1800f6550(workpiece, 0)). */
int mw_field_render_begin(MwField *f);
void mw_field_render_end(MwField *f);
/* @1803eb580 (from mwvMoveSimulation::NonParallelPostProcessing @18007eca0 -> @1802b67b0): the sub-volumes the box {xmin, ymin,
 * zmin, xmax, ymax, zmax} reaches (@1803ea340) become dirty and cut */
void mw_field_mark(MwField *f, const float box[6]);
/* the history entry of move number I (grown as needed); NULL = no memory or I < 0 */
MwTrace *mw_field_trace(MwField *f, int i);

int mw_engine_enabled(void);    /* 1 unless MCAM_MW_ENGINE=0 */

/* Mastercam's Verify precision for DataModel 1 (mwsimstreammanager KinematicTree.UpdatePrecision): the stock's bounding box
 * {xmin, ymin, zmin, xmax, ymax, zmax}, the Simulator's PrecisionIndex / PrecisionFactor (defaults 5 / 1, SimulationSettings).
 * Index 10 (adaptive, the stock's PrecisionAdjustmentFactor) is not handled. */
#define MW_PRECISION_INDEX 5
#define MW_PRECISION_FACTOR 1.0f
float mw_precision(const float box[6], int index, float factor);

/* mwvFieldWorkpiece::Init (vtable slot 8 @1803eac40): box = {xmin, ymin, zmin, xmax, ymax, zmax}, precision = the engine's
 * (SetPrecision). Returns 0, or -1 when the nail count is impossible (@1801bc890 throws "Impossible to create: n nails"). */
int mw_field_init(MwField *f, const float box[6], float precision);
void mw_field_free(MwField *f);
/* GeoDispatcher slot 4 (@1803ecb50 -> @1803ec900): a cube stock equal to the field's box: every nail = lz. */
void mw_field_add_cube(MwField *f);
/* mwvWorkpiece box test for a mesh stock (@18011a4c0): 12 triangles, every point within 1e-4 (squared distance) of one of the
 * 8 corners of the mesh box and every corner used. pts = 3 floats per point. */
int mw_mesh_is_box(const float *pts, size_t npts, size_t ntri, const float box[6]);
/* SetMesh's stock (mwvInitStockMesh @18018b0f0 -> Initialize @18011b650 -> GeoDispatcher slot 2 @1803ecd50). Only the box
 * mesh case is ported; returns -2 for any other mesh (the rasterizer @1805a7690 is not ported yet). tri = 3 indices each. */
int mw_field_from_mesh(MwField *f, const float *pts, size_t npts, const int32_t *tri, size_t ntri, float precision);
/* the mesh stock's triangles into the nails (@1805a7690 with mwvFieldWorkpiece::Rasterizer<2>) */
int mw_field_rasterize(MwField *f, const float *pts, const int32_t *tri, size_t ntri);
/* the shared triangle rasterizer template (mwTriangleToHeightFieldRasterizer, @1805a74b0) with another slot: PUT gets every grid
 * point (i, j) in [0, nx) x [0, ny) the triangle covers and its height; FACE = 1 the box-face fill (@18059b3b0, see mw_field.c) */
typedef void (*MwRasPut)(void *ctx, int i, int j, float z);
void mw_ras_triangle(int nx, int ny, const double *a, const double *b, const double *c, int face, MwRasPut put, void *ctx);
/* Volume (slot 22 @18025e010 -> @18025d500 / @18025dc00, blocks of 10 x 10 nails from @18025e040). */
float mw_field_volume(MwField *f);
double mw_field_volume_covered(const MwField *f);   /* ours: the nails holding material only, in doubles (status line) */
/* The nail dump in tools/peloader --mwv's NAILS format (mwv_oracle.c mwv_nails). */
void mw_field_dump(const MwField *f, const char *header_path, const char *nails_path);

#endif
