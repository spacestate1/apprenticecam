/* mx_curve5ax - Multiaxis Curve (classic "Curve 5-axis", opcode 29 = 0x1d): what is decoded and verified of Mastercam 2017's op
 * (formats/mx_curve5ax.md).
 *
 * Mastercam's chain (formats/mx_curve5ax.md 1): mcmultiax.dll bnci_curve5ax @1800471f0 (export 25) -> FUN_180048210 (licence) ->
 * operation_manager -> FUN_180048430 (the op's curves: chains / surface edges / projection onto the surfaces) -> FUN_180054440 (per
 * curve: FUN_180052da0 steps, FUN_180056ae0 tip, FUN_1800533a0 tool axis) -> FUN_180045ff0 (the shared classic multiaxis gouge /
 * link / output pipeline: FUN_18001b2e0 gouge checks, FUN_180040b70 links, FUN_1800185d0 4 / 5-axis or FUN_1800195f0 3-axis output).
 * PORTED here (and checked against the stored NCI of the 41 corpus ops, tools/tests/mx_curve5ax_test.sh): the op fields, the tool-axis
 * rule of FUN_1800533a0 for the plane / from point / to point controls (lead / lag angle 0), the 4-axis zeroing and the unit
 * (FUN_180005ca0), and the axis point of FUN_18004df90. mx_c5_points (formats/mx_curve5ax.md 8): the cut points of a 3D-curve op
 * (mx_curve5ax_pts.c) with Plane / From / To control - the chain as one parametric spline (FUN_1800497f0 -> make_spline_from_chain, mcspline_chain.c),
 * the node table (FUN_18004d520 / FUN_1800562f0), curvature stepping (FUN_180052da0, FUN_180052b90, FUN_180052930), corners
 * (FUN_180053dc0, FUN_18004e620, FUN_18004e870), the point chain (FUN_180051dd0 / FUN_180056400 / FUN_180056ae0) and the rotated
 * From / To axis (FUN_1800533a0 with an offset); the main loop FUN_180054440 for one forward chain. It equals the stored records on
 * the line part of the TO POINT ops only (formats/mx_curve5ax.md 8.3), so it is a diagnostic (tools/tests/mx_curve5ax_test.sh "gen").
 * mx_c5_pipe (mx_curve5ax_pipe.c, formats/mx_curve5ax.md 9): FUN_180045ff0's records and old-style links for one pass without
 * surfaces, bit-exact against the DLL (peloader --c5full); a diagnostic too - TO POINT's stored NCI is not this code's (9.4).
 * NOT PORTED: the projection, the lines / surface / chains controls, the gouge checks, the other pipeline branches (9.5), so a
 * Curve op is regenerated only through mx_curve5ax_regen.c (MC-4 (b), formats/mx_curve5ax.md 10), anything else refused with the reason.
 */
#ifndef MX_CURVE5AX_H
#define MX_CURVE5AX_H
#include <stdint.h>

#define MX_C5_OPCODE 0x1d
#define MX_C5_REC_MIN 0x2938       /* the 2017 op record (OP_ID record, op = record + 0x68) */

/* op +0x12f8 output format (FUN_180045ff0 l.43719: 0 -> FUN_1800195f0 3-axis g 0 / 1; else FUN_1800185d0 g 11; FUN_1800533a0: 1 -> the
   rotary axis' component zeroed) */
enum { MX_C5_OUT_3AX = 0, MX_C5_OUT_4AX = 1, MX_C5_OUT_5AX = 2 };
/* op +0x1300 tool-axis control (FUN_1800533a0 @1800533a0, FUN_180057ef0 @180057ef0) */
enum { MX_C5_AX_LINES = 0, MX_C5_AX_SURFACE = 1, MX_C5_AX_PLANE = 2, MX_C5_AX_FROM_PT = 3, MX_C5_AX_TO_PT = 4, MX_C5_AX_CHAINS = 5 };
/* op +0x12fc curve type (FUN_180048430 l.44793 / l.44814): 0 3D curves (chains from the op), 2 surface edges (FUN_180007fe0); 1 NOT DECODED */
enum { MX_C5_CRV_3D = 0, MX_C5_CRV_EDGE = 2 };

typedef struct {
    int out_fmt;            /* op +0x12f8 i32 */
    int crv_type;           /* op +0x12fc i32 */
    int axis_ctl;           /* op +0x1300 i32 */
    int proj;               /* op +0x1304 i32: 0 -> DAT_1800b6178 = Tplane (op +0x622), else -1 (FUN_180048430 l.44867); passed to
                               project_chains_onto_surfs as "!= -1" (l.44963) */
    int step_fixed;         /* op +0x1310 u8: 1 = fixed step op +0x1318, 0 = curvature step (FUN_180052da0 l.51640-51658) */
    double step, max_step, chord;   /* op +0x1318 / +0x1320 / +0x1328 (FUN_180052da0: step = min(+0x1320, 2 sqrt(R^2 - (R - +0x1328)^2))) */
    double max_dist;        /* op +0x1330 -> max_distance (FUN_1800482c0): project_chains_onto_surfs' distance */
    double comp_amt;        /* op +0x1338 -> DAT_1800b6158 */
    int comp_dir;           /* op +0x1340 i16 -> DAT_1800b6160: offset = -(+0x1340) x +0x1338 (FUN_180054440 l.52599-52606); 1 / -1 set
                               op +0x56a (FUN_1800482c0) */
    double ang_a, ang_b;    /* op +0x1348 / +0x1350 deg -> cos / sin (FUN_180054440 l.52611-52616); use NOT DECODED (0 in the corpus) */
    double tip_d;           /* op +0x1358 (FUN_180045ff0 l.43660: >= 0 -> a surface gouge pass); meaning NOT DECODED */
    double axis_len;        /* op +0x1370: the axis point distance; < 0.001 -> tool dia / 2 (FUN_180054440 l.52607-52610) */
    int rot_axis;           /* op +0x1378 i16: 4-axis output, the rotary axis' component (0 x, 1 y, 2 z) zeroed (FUN_1800533a0 l.52177-52194) */
    int flags;              /* op +0x137a u16: bit 1 (lines control: interpolate, FUN_1800533a0 l.51958), 4 (FUN_180054440 l.52690), 8 (chains, l.53172); meanings NOT DECODED */
    double plane_n[3];      /* op +0x1380 / +0x1388 / +0x1390: the plane control's axis (FUN_1800533a0 l.52055-52059) */
    int comp_to_tip;        /* op +0x11d1 u8: 0 (and op +0x136c == 0) -> the tip and axis point moved by op +0x2f0 along the axis (FUN_180045ff0 l.43690-43716) */
    int chk_surf;           /* op +0x136c i16 (FUN_180045ff0 l.43467-43535: != 0 -> extra gouge passes over the surfaces); meaning NOT DECODED */
    double tool_dia, tool_r;/* op +0x2e8 / +0x2f0 */
    int tplane, cplane;     /* op +0x572 / +0x622 view numbers */
    int depth_mp, side_mp;  /* op +0x840 / +0x800 u8: the multi-pass switches (FUN_180054440 l.52579-52590: with their counts op +0x842 + 0x850 /
                               op +0x810 + 0x82c >= 2, more than one pass) */
    int depth_np, side_np;  /* op +0x842 + op +0x850 / op +0x810 + op +0x82c (i16 sums) */
    int x1360, x1365, x1366;/* op +0x1360 -> DAT_1800a8fc0, op +0x1366 -> DAT_1800a8fc1 (FUN_1800482c0 l.44567-44572; fc1 != 0: the points at t -/+ tol around a corner left out, FUN_180054440 l.52901 / l.53002);
                               also the start corner's plain point and, after a start corner, the end point, l.52901 / l.53120; ported);
                               op +0x1365 u8: draw the points (every use calls FUN_180042b60 = drw_3d_line(tip, axis point), l.40768): no
                               effect on them. op +0x1360 (DAT_1800a8fc0): not read by FUN_180054440 (used at l.44897 / l.84813): NOT DECODED */
} MxC5Params;
int mx_c5_params(const uint8_t *rec, uint32_t n, MxC5Params *p, char *err, int errn);   /* 1 ok, 0 = not a 2017 Curve op record */

/* FUN_1800533a0 for the plane / from point / to point controls with a zero angle (|param_3| <= tol): u = the plane normal, P - tip
   (from), tip - P (to); 4-axis: u[rot_axis] = 0; then FUN_180005ca0's unit. pt = the control point (FUN_180042e60: the op's kind 8
   reference with slot 0 / 1, a point entity; WCSWorldToViewPoint - world = WCS here). 1 ok, 0 = control NOT PORTED (err). */
int mx_c5_axis(const MxC5Params *p, const double tip[3], const double pt[3], double u[3], char *err, int errn);
/* FUN_18004df90: the axis point tip + unit(dir) x len, dir as FUN_1800533a0 for the from / to point controls, else (axp_in - tip) */
void mx_c5_axis_point(const MxC5Params *p, const double tip[3], const double pt[3], const double axp_in[3], double len, double axp[3]);
double mx_c5_axis_len(const MxC5Params *p);   /* op +0x1370, < 0.001 -> dia / 2 */

/* the tip control (formats/mx_curve5ax.md 3.1): offset = -(op +0x1340) x op +0x1338 (FUN_180054440 l.52599-52606, 0 when |amount| <= tol);
   mx_c5_tip: from the curve point pt, the curve tangent tan (the chain's direction) and the tool axis at pt: side = unit(axis x tan)
   (FUN_180051f80), the two angles (FUN_180058da0), tip = pt + offset side' + op +0x1358 axis'' and the axis point (FUN_180056400) */
#define MX_C5_TOL 5e-5            /* tol_exref, inch (as tools/tests/mx_rotary4_test.c) */
double mx_c5_offset(const MxC5Params *p);
void mx_c5_tip(const MxC5Params *p, const double pt[3], const double tan[3], const double axis[3], double offset, double len,
               double tip[3], double axp[3], double axis_out[3]);

/* The cut points of one chain (FUN_180054440 @180054440, mx l.52398-53380) for the branch ported here: 3D curves without projection
   (op +0x12fc = 0, +0x1304 not used: no surfaces), one chain, one pass, the curvature step (op +0x1310 = 0), Plane / From / To control,
   +0x1365 / +0x1366 ported. The chain is first made one parametric spline (FUN_1800497f0: mccore make_spline_from_chain(chain, op +0x1328,
   ...): mcsc_spline). Each point as FUN_180056ae0 stores it: tip (DAT_1800b6010), axis point at len (DAT_1800b6018), tip + unit axis
   (DAT_1800b6020), the curve parameter (DAT_1800b6040). 1 ok, 0 refused / failed (err). */
typedef struct { double tip[3], axp[3], ax1[3], t; } MxC5Pt;
typedef struct { MxC5Pt *p; int n, cap; } MxC5Pts;
struct McscEnt_s;
int mx_c5_points(const MxC5Params *p, const void *chain /* const McscEnt * */, int n, int closed, const double ctrl[3], double tol,
                 MxC5Pts *out, char *err, int errn);
void mx_c5_pts_free(MxC5Pts *o);

/* mx_curve5ax_pipe.c: FUN_180045ff0's pipeline (formats/mx_curve5ax.md 9) on the cut points of one pass - the records (FUN_180045e20,
   FUN_180019720, FUN_1800377f0 / FUN_180037c80) and the old-style links of FUN_180040b70 - for the decoded branch only (no surfaces,
   5-axis output, safety zone / reference points / closed lead off, feed plane on, clearance or retract on); any other setting refused
   with the field (err). out = the records as wr_five_axis receives them (code, kind = +0x52, feed, tip, axis point, u). 1 ok. */
typedef struct { int code, kind; double feed, tip[3], axp[3], u[3]; } MxC5Rec;
typedef struct { MxC5Rec *r; int n; } MxC5Recs;
int mx_c5_pipe(const uint8_t *rec, uint32_t n, const MxC5Pts *pts, double tol, MxC5Recs *out, char *err, int errn);
void mx_c5_recs_free(MxC5Recs *o);

/* A stored op as a CamOp (cam_fileop.c cam_op_from_file): always refused - its parameters are NOT PORTED (MC-2); Regenerate of the
   decoded branch rewrites its NCI instead (mx_curve5ax_regen.h); err = the reason */
int mx_c5_regen(const uint8_t *rec, uint32_t n, char *err, int errn);
#endif
