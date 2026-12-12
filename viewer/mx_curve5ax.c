/* mx_curve5ax - Multiaxis Curve (opcode 29): the decoded op fields, the tool-axis rule and the axis point (formats/mx_curve5ax.md).
 * Citations: "mx l.N" = ~/mastercam-re/work/mx/dump/mcmultiax_all.c line N (the mcmultiax.dll 2017 dump, formats/mx_rotary4.md 0). */
#include "mx_curve5ax.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

static double rdd(const uint8_t *r, uint32_t off) { double v; memcpy(&v, r + off, 8); return v; }
static int32_t rd32(const uint8_t *r, uint32_t off) { int32_t v; memcpy(&v, r + off, 4); return v; }
static int16_t rd16(const uint8_t *r, uint32_t off) { int16_t v; memcpy(&v, r + off, 2); return v; }
#define OP(o) ((uint32_t)(o) + 0x68u)   /* op offset -> record offset */

int mx_c5_params(const uint8_t *rec, uint32_t n, MxC5Params *p, char *err, int errn) {
    memset(p, 0, sizeof *p);
    if (!rec || n < MX_C5_REC_MIN) { snprintf(err, (size_t)errn, "not a 2017 Multiaxis Curve record (0x%x bytes)", n); return 0; }
    p->out_fmt = rd32(rec, OP(0x12f8)); p->crv_type = rd32(rec, OP(0x12fc)); p->axis_ctl = rd32(rec, OP(0x1300)); p->proj = rd32(rec, OP(0x1304));
    p->step_fixed = rec[OP(0x1310)]; p->step = rdd(rec, OP(0x1318)); p->max_step = rdd(rec, OP(0x1320)); p->chord = rdd(rec, OP(0x1328));
    p->max_dist = rdd(rec, OP(0x1330)); p->comp_amt = rdd(rec, OP(0x1338)); p->comp_dir = rd16(rec, OP(0x1340));
    p->ang_a = rdd(rec, OP(0x1348)); p->ang_b = rdd(rec, OP(0x1350)); p->tip_d = rdd(rec, OP(0x1358));
    p->axis_len = rdd(rec, OP(0x1370)); p->rot_axis = rd16(rec, OP(0x1378)); p->flags = (uint16_t)rd16(rec, OP(0x137a));
    for (int k = 0; k < 3; k++) p->plane_n[k] = rdd(rec, OP(0x1380 + 8 * k));
    p->comp_to_tip = rec[OP(0x11d1)]; p->chk_surf = rd16(rec, OP(0x136c));
    p->tool_dia = rdd(rec, OP(0x2e8)); p->tool_r = rdd(rec, OP(0x2f0));
    p->tplane = rd16(rec, OP(0x572)); p->cplane = rd16(rec, OP(0x622));
    p->depth_mp = rec[OP(0x840)]; p->side_mp = rec[OP(0x800)];
    p->depth_np = rd16(rec, OP(0x842)) + rd16(rec, OP(0x850)); p->side_np = rd16(rec, OP(0x810)) + rd16(rec, OP(0x82c));
    p->x1360 = rec[OP(0x1360)]; p->x1365 = rec[OP(0x1365)]; p->x1366 = rec[OP(0x1366)];
    return 1;
}

double mx_c5_axis_len(const MxC5Params *p) {   /* FUN_180054440 mx l.52607-52610 */
    return p->axis_len < 0.001 ? p->tool_dia * 0.5 : p->axis_len;
}

/* FUN_180005ca0 @180005ca0 (mx l.3219-3244): v / |v|, |v| = sqrt(x x + y y + z z); 0 -> 0 */
static void unit3(double v[3]) {
    double l = sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
    if (l == 0.0) { v[0] = v[1] = v[2] = 0.0; return; }
    v[0] = v[0] / l; v[1] = v[1] / l; v[2] = v[2] / l;
}

/* FUN_1800533a0 @1800533a0 (mx l.51892-52196) for iVar4 = op +0x1300 = 2 / 3 / 4 with |param_3| <= tol (the rotated branch,
   l.52063-52128 (asin l.52107, FUN_18000aa40 l.52122), is taken only for a non-zero offset and a non-4-axis output: NOT TAKEN here; ported in mx_curve5ax_pts.c c5_axis), then the 4-axis zeroing (l.52177-52193) and the unit (l.52194) */
int mx_c5_axis(const MxC5Params *p, const double tip[3], const double pt[3], double u[3], char *err, int errn) {
    switch (p->axis_ctl) {
    case MX_C5_AX_PLANE:   /* l.52056-52060: op +0x1380 / +0x1388 / +0x1390 */
        u[0] = p->plane_n[0]; u[1] = p->plane_n[1]; u[2] = p->plane_n[2]; break;
    case MX_C5_AX_FROM_PT: /* l.52131-52135: DAT_1800b60c8 (the from point, FUN_180057ef0 l.54529) - tip */
        u[0] = pt[0] - tip[0]; u[1] = pt[1] - tip[1]; u[2] = pt[2] - tip[2]; break;
    case MX_C5_AX_TO_PT:   /* l.52136-52140: tip - DAT_1800b60e0 (the to point, l.54532) */
        u[0] = tip[0] - pt[0]; u[1] = tip[1] - pt[1]; u[2] = tip[2] - pt[2]; break;
    case MX_C5_AX_LINES:
        snprintf(err, (size_t)errn, "tool axis control Lines (op +0x1300 = 0: FUN_180052810 / the line table DAT_1800b6068 of FUN_180043190 / "
                 "FUN_1800571c0) NOT PORTED"); return 0;
    case MX_C5_AX_SURFACE:
        snprintf(err, (size_t)errn, "tool axis control Surface (op +0x1300 = 1: the surface normal of FUN_180051f80 / FUN_18004e620) NOT PORTED"); return 0;
    case MX_C5_AX_CHAINS:
        snprintf(err, (size_t)errn, "tool axis control Chains (op +0x1300 = 5: the nearest chain point FUN_18004f1d0, l.52141-52164) NOT PORTED"); return 0;
    default:
        snprintf(err, (size_t)errn, "tool axis control %d (op +0x1300) NOT DECODED", p->axis_ctl); return 0;
    }
    if (p->out_fmt == MX_C5_OUT_4AX) {
        if (p->rot_axis < 0 || p->rot_axis > 2) { snprintf(err, (size_t)errn, "4-axis rotary axis %d (op +0x1378) out of range (MCAssert l.52180)", p->rot_axis); return 0; }
        u[p->rot_axis] = 0.0;
    }
    unit3(u);
    return 1;
}

double mx_c5_offset(const MxC5Params *p) {   /* FUN_180054440 l.52599-52606 (the multi-pass terms of l.52640-52680 left out: one pass) */
    int d = -p->comp_dir;
    return d == 0 || fabs(p->comp_amt) <= MX_C5_TOL ? 0.0 : (double)d * p->comp_amt;
}

/* the tip from a curve point: FUN_180051f80's side vector (mx l.51210-51236: axis x tangent, FUN_180005ca0; the tangent negated when DAT_1800b60b1 == 0, l.51148-51155), FUN_180058da0 @180058da0
   (mx l.55040-55090: axis' = unit(cos a axis + sin a side); side' = unit(axis' x tangent); axis'' = unit(cos b axis' + sin b tangent)) and
   FUN_180056400 @180056400 (mx l.53402-53443: tip = pt + offset side' + op +0x1358 axis''; axis point = tip + len axis'') */
void mx_c5_tip(const MxC5Params *p, const double pt[3], const double tan[3], const double axis[3], double offset, double len,
               double tip[3], double axp[3], double axis_out[3]) {
    double side[3] = { axis[1] * tan[2] - axis[2] * tan[1], axis[2] * tan[0] - axis[0] * tan[2], axis[0] * tan[1] - axis[1] * tan[0] };
    unit3(side);
    double ca = cos(p->ang_a * 0.01745329251994329), sa = sin(p->ang_a * 0.01745329251994329);
    double cb = cos(p->ang_b * 0.01745329251994329), sb = sin(p->ang_b * 0.01745329251994329);
    double a1[3] = { ca * axis[0] + sa * side[0], ca * axis[1] + sa * side[1], ca * axis[2] + sa * side[2] };
    unit3(a1);
    double s1[3] = { a1[1] * tan[2] - a1[2] * tan[1], tan[0] * a1[2] - a1[0] * tan[2], a1[0] * tan[1] - tan[0] * a1[1] };
    unit3(s1);
    double a2[3] = { cb * a1[0] + sb * tan[0], cb * a1[1] + sb * tan[1], cb * a1[2] + sb * tan[2] };
    unit3(a2);
    for (int k = 0; k < 3; k++) {
        double t = offset * s1[k] + pt[k];
        t = a2[k] * p->tip_d + t;
        tip[k] = t; axp[k] = t + a2[k] * len; axis_out[k] = a2[k];
    }
}

/* FUN_18004df90 @18004df90 (mx l.48731-48812): dir = from point - tip / tip - to point / param_2 - tip; 4-axis zeroing; inline unit
   (sqrt(x x + y y + z z), 0 -> 0); param_2 = tip + unit x param_3 */
void mx_c5_axis_point(const MxC5Params *p, const double tip[3], const double pt[3], const double axp_in[3], double len, double axp[3]) {
    double d[3];
    for (int k = 0; k < 3; k++)
        d[k] = p->axis_ctl == MX_C5_AX_FROM_PT ? pt[k] - tip[k] : p->axis_ctl == MX_C5_AX_TO_PT ? tip[k] - pt[k] : axp_in[k] - tip[k];
    if (p->out_fmt == MX_C5_OUT_4AX && p->rot_axis >= 0 && p->rot_axis <= 2) d[p->rot_axis] = 0.0;
    double l = sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]), u[3] = { 0, 0, 0 };
    if (l != 0.0) { u[0] = d[0] / l; u[1] = d[1] / l; u[2] = d[2] / l; }
    axp[0] = u[0] * len + tip[0]; axp[1] = u[1] * len + tip[1]; axp[2] = u[2] * len + tip[2];
}

int mx_c5_regen(const uint8_t *rec, uint32_t n, char *err, int errn) {
    MxC5Params p;
    if (!mx_c5_params(rec, n, &p, err, errn)) return 0;
    static const char *ctl[] = { "Lines", "Surface", "Plane", "From point", "To point", "Chains" };
    static const char *fmt[] = { "3-axis", "4-axis", "5-axis" };
    /* short enough for cam_cli's 200-byte message: "NOT PORTED" first */
    /* the op's parameters (the Curve dialog / defaults, mcui5ax.dll) are NOT PORTED (MC-2); Regenerate rewrites the toolpath of the
       decoded branch only (mx_curve5ax_regen.c, MC-4 (b), formats/mx_curve5ax.md 10) */
    snprintf(err, (size_t)errn, "Multiaxis Curve (%s curves, tool axis %s, %s): parameters NOT PORTED - Regenerate only, decoded "
             "settings (formats/mx_curve5ax.md 10)",
             p.crv_type == MX_C5_CRV_3D ? "3D" : p.crv_type == MX_C5_CRV_EDGE ? "edge" : "type ?",
             p.axis_ctl >= 0 && p.axis_ctl <= 5 ? ctl[p.axis_ctl] : "?", p.out_fmt >= 0 && p.out_fmt <= 2 ? fmt[p.out_fmt] : "?");
    return 0;
}
