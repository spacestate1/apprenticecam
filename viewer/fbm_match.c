/* fbm_match.c - see fbm_match.h. mm = decomp/mcmill_all.c (mcmill.dll). */
#include "fbm_match.h"
#include <math.h>
#include <string.h>

static double rd8(const unsigned char *p, int o) { double v; memcpy(&v, p + o, 8); return v; }
void fbm_sarc_bytes(const FbmHole *x, unsigned char b[0xc0])   /* the detected hole's copy, sDetectDrill +0x28 (decomp/fbm/sld_detect.c; the peloader S line) */
{
    memset(b, 0, 0xc0); const int16_t v = (int16_t)x->view;
    #define D(o, val) do { double d_ = (val); memcpy(b + (o), &d_, 8); } while (0)
    for (int i = 0; i < 3; i++) { D(0x00 + 8 * i, x->p1[i]); D(0x18 + 8 * i, x->p2[i]); D(0x40 + 8 * i, x->axis[i]); D(0x90 + 8 * i, x->e1[i]); D(0xa8 + 8 * i, x->e2[i]); }
    b[0x30] = (unsigned char)(x->blind != 0); D(0x38, x->r); b[0x58] = (unsigned char)(x->reversed != 0); memcpy(b + 0x5a, &v, 2); b[0x5c] = (unsigned char)(x->partial != 0);
    D(0x60, x->zmax); D(0x68, x->zmin); D(0x70, x->ang1); D(0x78, x->ang2); D(0x80, x->len1); D(0x88, x->len2);
    #undef D
}
static int gt(double d, double tol) { return fabs(d) > tol; }                     /* "tol <= |d| && |d| != tol" */
int fbm_arc_c5cd0(const unsigned char *a) { int16_t t; memcpy(&t, a + 0xe0, 2); return (a[0xdc] & 1) && (t == 2 || t == 3); }   /* FUN_1800c5cd0 mm l.138477 */
/* FUN_1800c5cf0 (mm l.138496-138850) for one view (both Top: the view test and view_to_view drop out) and no reverse plane (arc +0x1f8 <= 0: alt = the
   zero template, f2 = 0): the flags */
unsigned fbm_arc_flags(const unsigned char *a, const unsigned char *h, double tol)
{
    unsigned f = 0; const int c = fbm_arc_c5cd0(a);
    if (a[0x30] != h[0x30]) f |= 2;
    if (a[0x5c] != h[0x5c]) f |= 4;
    if (hypot(rd8(a, 0) - rd8(h, 0), rd8(a, 8) - rd8(h, 8)) > tol || hypot(rd8(a, 0x18) - rd8(h, 0x18), rd8(a, 0x20) - rd8(h, 0x20)) > tol) f |= 8;
    if (!c && (gt(rd8(a, 0x10) - rd8(h, 0x10), tol) || gt(rd8(a, 0x28) - rd8(h, 0x28), tol))) f |= 0x10;
    if (!(a[0xdc] & 3) && gt(rd8(a, 0x38) - rd8(h, 0x38), tol)) f |= 0x20;
    if (gt(rd8(a, 0x40) - rd8(h, 0x40), tol) || gt(rd8(a, 0x48) - rd8(h, 0x48), tol)) f |= 0x40;
    if (!c && gt(fabs(rd8(h, 0x10) - rd8(h, 0x28)) - fabs(rd8(a, 0x10) - rd8(a, 0x28)), tol)) f |= 0x80;
    return f;
}
/* FUN_1800c48d0 SdetectGeomMatchesButHasBeenTransformed (mm l.137492-137813; arc = its param_2 - 8, the hole = param_3), one view (Top): its own flags
   (l.137670-137702): 2 blind, 4 partial, 8 an end pair of the arc OR of the hole apart in X or Y (a tilted axis), 0x20 radius (arc +0xdc bit 0 clear), and
   without FUN_1800c5cd0 0x10 the cone lengths +0x80 / +0x88, 0x80 the depth; any flag -> 0. Same view: both ends within tol (3D; XY with FUN_1800c5cd0,
   l.137776-137800) -> 0; else (LAB_1800c4d2b) Plane::CalcXmatrix of the two (equal) views at the two first ends (Mastercam.dll @1803d7b90: R from the
   two view matrices - the identity for one view - and t = P2 - R P1; xform_pt = R^T p + t) - a translation of end 1 onto end 1 - must carry end 2 onto
   end 2 within tol (XY, + Z without FUN_1800c5cd0, l.137745-137760): 1 = moved. Checked against mcmill.dll + mastercam.dll's own CalcXmatrix:
   tools/tests/fbm_match_moved_oracle.sh (4500 pairs, 2688 moved, identical; red with the translation dropped) */
int fbm_arc_moved(const unsigned char *a, const unsigned char *h, double tol)
{
    const int c = fbm_arc_c5cd0(a);
    if (a[0x30] != h[0x30] || a[0x5c] != h[0x5c]) return 0;
    if (gt(rd8(a, 0) - rd8(a, 0x18), tol) || gt(rd8(a, 8) - rd8(a, 0x20), tol) || gt(rd8(h, 0) - rd8(h, 0x18), tol) || gt(rd8(h, 8) - rd8(h, 0x20), tol)) return 0;
    if (!(a[0xdc] & 1) && gt(rd8(a, 0x38) - rd8(h, 0x38), tol)) return 0;
    if (!c && (gt(rd8(a, 0x80) - rd8(h, 0x80), tol) || gt(rd8(a, 0x88) - rd8(h, 0x88), tol) || gt(fabs(rd8(a, 0x10) - rd8(a, 0x28)) - fabs(rd8(h, 0x10) - rd8(h, 0x28)), tol))) return 0;
    double d1 = hypot(rd8(h, 0) - rd8(a, 0), rd8(h, 8) - rd8(a, 8)), d2 = hypot(rd8(h, 0x18) - rd8(a, 0x18), rd8(h, 0x20) - rd8(a, 0x20));
    if (!c) { d1 = hypot(d1, rd8(h, 0x10) - rd8(a, 0x10)); d2 = hypot(d2, rd8(h, 0x28) - rd8(a, 0x28)); }
    if (d1 < tol && d2 < tol) return 0;                                   /* in place (l.137786-137803 -> LAB_1800c5001) */
    const double t[3] = { rd8(h, 0) - rd8(a, 0), rd8(h, 8) - rd8(a, 8), rd8(h, 0x10) - rd8(a, 0x10) };
    double e = hypot(rd8(a, 0x18) + t[0] - rd8(h, 0x18), rd8(a, 0x20) + t[1] - rd8(h, 0x20));
    if (!c) e = hypot(e, rd8(a, 0x28) + t[2] - rd8(h, 0x28));
    return !gt(e, tol);
}
