/* fbm_drill.h - FBM Drill (opcode 136): hole detection on a solid (formats/fbm_probe_stock_plan.md 1).
   Decode keys: sld = decomp/fbm/sld_detect.c (mcgeomsld.dll), mm = decomp/mcmill_all.c (mcmill.dll). */
#ifndef FBM_DRILL_H
#define FBM_DRILL_H
#include <stddef.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif

/* SDETECT_DRILL_PARAMS (op +0x1300): the fields the detection reads */
typedef struct {
    double rmin, rmax;      /* +0x00 / +0x08: the RADIUS limits (the page's diameters x 0.5), part units */
    int blind;              /* +0x10 Include blind holes */
    int limit_plane, view;  /* +0x21 Limit search to plane, +0x22 its view number */
    int split;              /* +0x24 Include split holes */
    int sweep_mode;         /* +0x28 Sweep angle 0 Ignore / 1 Minimum / 2 Maximum */
    double coax;            /* +0x40 Co-axial holes gap factor (1e38 = from 1 plane) */
    int chamfers;           /* +0x48 Include chamfers (read by the arc builder, not by the detection) */
} FbmDetectParams;

#define FBM_HOLE_FACES 32
/* sDetectDrill, 0xf8 bytes (sld FUN_180069500): what the generation reads (world = Top view coordinates here) */
typedef struct {
    double p1[3], p2[3];    /* +0x28 / +0x40: the hole's two ends on its axis (p1 = the open / view side) */
    int blind;              /* +0x58 */
    double r;               /* +0x60 the radius, part units */
    double axis[3];         /* +0x68 */
    int reversed;           /* +0x80 */
    int view;               /* +0x82 */
    int partial;            /* +0x84 */
    double zmax, zmin;      /* +0x88 / +0x90 the solid's extent along the view's Z */
    double ang1, ang2;      /* +0x98 / +0xa0 the cone on end 1 / 2: included angle in degrees; negative = opening outwards (a chamfer) */
    double len1, len2;      /* +0xa8 / +0xb0 its length along the axis */
    double e1[3], e2[3];    /* +0xb8 / +0xd0 the overall extent of the coaxial group */
    int nface;              /* +0x08 the faces merged into it */
    int face[32];           /* +0x10 the faces, as ordinals among the XT's FACE nodes (xt_faces); the first FBM_HOLE_FACES of them */
} FbmHole;

/* the detection (sld FUN_18006a400) on one solid's XT: scale = part units per metre, tol = the system tolerance, nc_tol = mccore nc_tol.
   Returns the number of holes (>= 0; *out malloc'd) or -1 with ERR (also what is NOT DECODED / NOT PORTED in the parameters). */
int fbm_detect_xt(const uint8_t *xb, size_t n, double scale, double tol, double nc_tol, const FbmDetectParams *p,
                  FbmHole **out, char *err, size_t errn);
/* a solid kept open for the spot drill / chamfer tool test (mcgeomsld sdetect_clash_test_spot_drill_clearance @18006bbe0): the rod of radius R
   from the hole's end P1 (world) raised by LEN1 + nc_tol along its AXIS, a body diagonal long - 1 when it clears the solid, -1 failed */
typedef struct FbmBody FbmBody;
FbmBody *fbm_body_open(const uint8_t *xb, size_t n, double scale, char *err, size_t errn);
int fbm_rod_clears(const FbmBody *b, const double p1[3], const double axis[3], double len1, double r, double nc_tol);
void fbm_body_close(FbmBody *b);
/* the parameters of a FBM Drill OP_ID record (op +0x1300 = record +0x1368); 0 + ERR when the detection refuses them */
int fbm_detect_params(const uint8_t *rec, uint32_t n, FbmDetectParams *p, char *err, size_t errn);
#ifdef __cplusplus
}
#endif
#endif
