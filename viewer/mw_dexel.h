/* mw_dexel.h - port of ModuleWorks' DataModel 3 stock (Verifier::mwvExtFieldWorkpiece, vtable @180a39ed8, mwverifier.dll 2016.04): the
 * "complex" engine Mastercam 2017 Verify picks for lathe jobs, solid / STL stock, several tool planes, rotary axes (mcverify
 * FUN_180030940; user decision MW-DM3, formats/mw_engine.md 10.bm). Three dexel fields (Verifier::mwvListSurface, vtable @180a13ae8),
 * each a 2-D grid of cells holding material intervals along the third axis. Every rule here cites the decompiled function it comes
 * from; tests compare it record by record with `peloader --mwv` (DEXELS), tools/tests/mw_dexel_oracle.sh. */
#ifndef MW_DEXEL_H
#define MW_DEXEL_H
#include <stdio.h>
#include "mw_field.h"   /* MwNail: a dexel endpoint record has the nail's 0x2c-byte layout */

/* One dexel field (mwvListSurface): cells over axes a / b (cell ib * na + ia, @1800d0700), intervals along c stored as c - c0.
 * DLL fields: +0x60 / +0x64 / +0x68 la / lb / lc, +0x6c na, +0x70 da, +0x74 la, +0x78 a0, +0x7c nb, +0x80 db, +0x84 lb, +0x88 b0,
 * +0x94 / +0x98 / +0x9c a0 / b0 / c0 (@1800d1a00; NC / DC are the third axis' grid, kept here, not stored in the DLL's field); +8 the cell pointers (each a std::vector of records, two per interval: start, end); +0x128 / +0x130 the shared
 * full / empty cells (@1800d2980 / @1800d08b0). */
typedef struct {
    int na, nb, nc;
    float da, la, a0, db, lb, b0, dc, lc, c0;
    int *cnt;          /* records per cell (even after a fill) */
    int *cap;          /* the cell's own vector's capacity (0 = shared) */
    MwNail **rec;      /* per cell: its records, or FULL (the shared default interval) / NULL (empty) / &MINN / &MAXN */
    MwNail full[2];    /* +0x128: the default interval of the fill (@1800d1260) */
    MwNail minn, maxn; /* +0x138 / +0x140: the MinNail / MaxNail cells (@1800d14e0 / @1800d13d0): one record at the box's low / high c */
} MwDexelSurf;

/* The workpiece: s[0] dexels along z over (x, y) (the DLL's +0x168), s[1] along x over (y, z) (+0x170), s[2] along y over (z, x)
 * (+0x178); TRI = +0x183 (all three in use). */
typedef struct {
    MwDexelSurf s[3];
    int tri;
    float box[6];      /* the stock box Init was given */
    float prec;
} MwDexel;

/* Init (slot 8, @1801c2c40 -> @1801c3700 -> @1800d1a00 per field): the grids from the box and the precision. 0, or -1 for the
 * refusals the DLL throws ("Too thin stock!", fewer than 2 nails, the precision-adjustment branches not ported). */
int mw_dexel_init(MwDexel *d, const float box[6], float precision);
void mw_dexel_free(MwDexel *d);
/* AddVolume of a cube (GeoDispatcher slot 4, @1801c6900): every cell inside the box gets the interval [zmin, zmax] (per field).
 * B is the cube as given (SetStockCube's corners unordered: oracle cube_rev fills nothing while Init got the ordered box). */
void mw_dexel_add_cube(MwDexel *d, const float box[6]);
/* AddVolume of any other mesh (GeoDispatcher slot 2 @1801c6ce0 -> mwvMeshImport @180410a30 -> @180410cc0 -> @1805a46c0 ->
 * @1805a0290, one thread as the oracle runs it): every triangle rasterized into the fields it is not vertical in, the hits sorted and
 * paired per cell (@1805a5000, settings +0x9d0 = MODE). BOX = the mesh's box (mwvInitStockMesh's); TN = the triangles' stored face
 * vectors ((B - A) x (C - A), unnormalized; NULL: computed so, in floats); CLOSE = the dispatcher's +0x10 byte ("Detected open
 * Z-bottom => closing.", @18059d3d0 / @18059cbe0). 0, or -1 (the DLL's throws: a zero normal). */
int mw_dexel_add_mesh(MwDexel *d, const float *pts, const int32_t *tri, const float *tn, size_t ntri, const float box[6], int close, int mode);
/* The current volume (slot 22, @18025df60): the mean of the three fields' volumes (@18025d7d0: 10 x 10 cell blocks). */
float mw_dexel_volume(const MwDexel *d);
/* Every record in the oracle's DEXELS format (tools/peloader/mwv_oracle.c mwv_dexels): the header lines to HDR, records to PATH. */
void mw_dexel_dump(const MwDexel *d, FILE *hdr, const char *path);
#endif
