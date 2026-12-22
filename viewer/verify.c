/* verify - stock-removal simulation for the 2D mill ops. THE ENGINE IS OURS (Mastercam's Verify is ModuleWorks -
 * no portable code; see verify.h and ../formats/simulator.md). Inputs are the decoded ones: the NcMotion list
 * (nc_post.c, what Backplot plays), the parametric tool profile (toolprofile.c, tlcore.dll decode) and the
 * machine group's stock setup (group record +0x1230..+0x1258). */
#include "verify.h"
#include "toolprofile.h"
#include "mw_cut.h"
#include "mw_mesh.h"
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <stdint.h>

static VfSeg *col_segs(VfCol *c) { return c->n > 1 ? c->more : &c->s; }

static void stock_done(VF *v);
VF *vf_new(double xmin, double ymin, double xmax, double ymax, double ztop, double zbot, double cell) {
    VF *v = calloc(1, sizeof *v);
    v->xmin = xmin; v->ymin = ymin; v->xmax = xmax; v->ymax = ymax; v->ztop = ztop; v->zbot = zbot;
    v->cell = cell; v->x0 = xmin; v->y0 = ymin;
    v->mw_prec_index = MW_PRECISION_INDEX; v->mw_prec_factor = MW_PRECISION_FACTOR;   /* SimulationSettings defaults */
    v->nx = (int)ceil((xmax - xmin) / cell); v->ny = (int)ceil((ymax - ymin) / cell);
    if (v->nx < 2) v->nx = 2; if (v->ny < 2) v->ny = 2;
    v->c = calloc((size_t)v->nx * v->ny, sizeof *v->c);
    for (size_t i = 0; i < (size_t)v->nx * v->ny; i++) v->c[i] = (VfCol){ .n = 1, .s = { zbot, ztop, -1, -1 }, .kvoid = -1 };
    stock_done(v);
    return v;
}
static void vf_bounds_reset(VF *v) {                         /* the block bounds: not known (found when looked at) */
    size_t n = (size_t)v->bnx * ((v->ny + VF_BLK - 1) / VF_BLK);
    if (!v->bmax) v->bmax = malloc(n * sizeof *v->bmax);
    for (size_t i = 0; i < n; i++) v->bmax[i] = INFINITY;
}
static void stock_done(VF *v) {                              /* the columns are the uncut stock: keep them */
    vf_snap_free(&v->init); vf_snap(v, &v->init);
    v->bnx = (v->nx + VF_BLK - 1) / VF_BLK;
    vf_bounds_reset(v);
    v->vol0 = 0; v->mw_ours = 0;
    for (size_t i = 0; i < (size_t)v->nx * v->ny; i++) { int n; const VfSeg *s = vf_col(v, i, &n); for (int k = 0; k < n; k++) v->vol0 += s[k].hi - s[k].lo; }
}
static void mw_drop(VF *v);
void vf_reset(VF *v) { vf_restore(v, &v->init); v->nwarn = 0; }
void vf_set_initial(VF *v) { v->nwarn = 0; mw_drop(v); free(v->mw_mesh); v->mw_mesh = NULL; v->mw_mesh_nt = 0; stock_done(v); }   /* the columns as they are become the uncut stock (a stock model's result, cui_verify.c vf_precut) */
void vf_free(VF *v) {
    if (!v) return;
    for (size_t i = 0; i < (size_t)v->nx * v->ny; i++) free(v->c[i].more);
    mw_drop(v);
    free(v->c); free(v->bmax); vf_snap_free(&v->init); free(v->warn); free(v->mw_mesh); free(v);
}
double vf_top(const VF *v, size_t ci, int *key) {
    int n; const VfSeg *s = vf_col(v, ci, &n);
    if (!n) { if (key) *key = v->c[ci].kvoid; return -INFINITY; }
    if (key) *key = s[n - 1].khi;
    return s[n - 1].hi;
}
/* the column's intervals := SRC (N of them); SRC must not be the column's own array */
static void col_set(VfCol *c, const VfSeg *src, int n) {
    if (n <= 1) { if (n) c->s = src[0]; c->n = n; return; }
    if (c->cap < n) { c->cap = n + 4; c->more = realloc(c->more, c->cap * sizeof(VfSeg)); }
    memcpy(c->more, src, n * sizeof(VfSeg)); c->n = n;
}
/* remove [A, B] from column CI; returns 1 when material went */
static int col_sub(VF *v, size_t ci, double a, double b) {
    VfCol *c = &v->c[ci];
    if (!c->n || !(b > a)) return 0;
    VfSeg *s = col_segs(c);
    if (a >= s[c->n - 1].hi || b <= s[0].lo) return 0;
    if (c->n == 1 && b >= s->hi && a > s->lo) { s->hi = a; s->khi = v->key; return 1; }   /* the usual case: the top comes down */
    VfSeg tmp[64], *o = c->n + 1 <= 64 ? tmp : malloc((c->n + 1) * sizeof(VfSeg));
    int n = 0, cut = 0;
    for (int k = 0; k < c->n; k++) {
        VfSeg q = s[k];
        if (a >= q.hi || b <= q.lo) { o[n++] = q; continue; }
        cut = 1;
        if (a > q.lo) { o[n] = q; o[n].hi = a; o[n].khi = v->key; n++; }
        if (b < q.hi) { o[n] = q; o[n].lo = b; o[n].klo = v->key; n++; }
    }
    if (cut) { if (!n) c->kvoid = v->key; col_set(c, o, n); }
    if (o != tmp) free(o);
    return cut;
}

/* the part of an outline between heights H0 and H1, closed to the axis at both */
static void part_add(VfPart *p, double r, double h) {
    if (p->np && fabs(p->r[p->np - 1] - r) < 1e-9 && fabs(p->h[p->np - 1] - h) < 1e-9) return;
    if (p->np < VF_NPP) { p->r[p->np] = r; p->h[p->np++] = h; if (r > p->rmax) p->rmax = r; }
}
static int part_clip(VfPart *p, const double *rr, const double *zz, int np, double h0, double h1) {
    p->np = 0; p->rmax = 0;
    if (!(h1 - h0 > 1e-9)) return 0;
    part_add(p, 0, h0);
    for (int k = 1; k < np; k++) {
        double za = zz[k - 1], zb = zz[k], t0 = 0, t1 = 1;
        if (fmax(za, zb) <= h0 + 1e-9 || fmin(za, zb) >= h1 - 1e-9) continue;
        if (fabs(zb - za) > 1e-12) {
            double a = (h0 - za) / (zb - za), b = (h1 - za) / (zb - za);
            t0 = fmax(0, fmin(a, b)); t1 = fmin(1, fmax(a, b));
        }
        for (int e = 0; e < 2; e++) { double t = e ? t1 : t0; part_add(p, rr[k - 1] + (rr[k] - rr[k - 1]) * t, za + (zb - za) * t); }
    }
    part_add(p, 0, h1);
    return p->rmax > 1e-9 && p->np < VF_NPP;
}

/* zsurf(r): the lowest outline point at radius r, over VF_NS samples of [0, rmax] (heights above the tip) */
int vf_tool(const Tool *tl, VfTool *out) {
    if (!tl || tl->dia <= 0) return 0;
    double rmax = tl->dia / 2;
    memset(out, 0, sizeof *out);
    /* machsim mcamConvertors::mwToolConvertorFromOp (vtable @180ce49f0, slot 1 @1801a36d0 -> @1801a3e40 -> @180837a90) builds
     * the Simulator's tool in @1808357b0, switching on the op tool's type (+4): 10 -> mwEndMill (@18040ed20) when
     * TlToolEndmill.ChamferLength is 0, else mwReamer (@18047fa50); 11 -> mwSpherMill (@1804800a0); 12 mwChamferMill
     * (@180377600); 19 mwBullMill (@180376f90); the others their own shapes. */
    out->mw_fl = tl->flute_len; out->mw_sl = tl->shoulder_len; out->type = tl->type;
    out->mw_tpl = tl->true_len; out->mw_oal = tl->oal; out->mw_hold = -1;
    /* the 3-axis conversion builds the shaft as the flute's cylinder whatever the shoulder (factory log for shoulder 5.7 < 6:
       "Cylinder diameter :6 DistToTip:10 Height:47"; nails = the port's, mw_engine.md 10.ar): a narrower shoulder is no reason to
       leave the port. TaperLength / NeckDiameter reach the engine only through the arbor's contour (@18084a820 for shank types 1 / 2,
       mw_engine.md 10.ah): case 10 of @1808357b0 passes the mwEndMill (@18040ed20) the diameter, the shaft @180435e40(ShoulderDiameter,
       length), the arbor, the holder and the flute, no taper (machsim ms_toolconv7.c l.438-470; mw_engine.md 10.at). So with a
       straight shank (type 0, its arbor @18040f0d0(ArborDiameter, L - SL)) a taper or neck value does not change the tool. */
    out->mw_ndia = tl->neck_dia; out->mw_tlen = tl->taper_len;
    out->mw_narrow = tl->shoulder_dia > 0 && tl->shoulder_dia < tl->dia && (tl->shank_type == 0 || (tl->neck_dia <= 0 && tl->taper_len <= 0));
    out->mw_fields = tl->shank_type == 0;
    out->mw_kind = tl->type == 10 && tl->chamfer_len == 0 ? MW_FLAT : tl->type == 11 ? MW_BALL : -1;
    /* case 0x13 of @1808357b0: the shaft @180435e40(ShoulderDiameter, length) as case 10's, then mwBullMill @180376f90 with the
       corner radius (+0x10); the 3-axis factory makes its flute's torus ("Torus diameter :10 CornerRadius:2 DistToTip:0") and skips
       the cylinder above it (mw_bull_oracle). Ported: a corner between 0 and the radius (others: our engine) */
    if (tl->type == 19 && tl->corner_r > 0 && tl->corner_r < rmax) { out->mw_kind = VF_MW_BULL; out->mw_cr = tl->corner_r; }
    if (tl->type == 12) {
        /* mwChamferMill @180377600 (machsim @1808357b0 case 12): (&tip (+0x3f8, 1e-10 when <= 1e-10), holder, &len (+0x2a0 as it
         * is), &flute (+0x290), arbor, &corner (+0x10), &angle (+0x20), &dia (+8), &radius type (+6)): its own shaft @180435e40(dia,
         * flute, or h when flute <= h + 1e-12), h = (dia / 2 - tip / 2) / tan(angle). The factory's cutting edge: the cone tip / 2 ->
         * dia / 2, h high, from the tip; the cylinder above it no wider (skipped, l.547) (oracle log; tools/tests/mw_chamfer_oracle.sh).
         * A flute shorter than h: the edge's cone cut at the flute, its rest the shaft's first solid (mw_tool_make; oracle log
         * "Cone TopDiameter :9 BottomDiameter3 ConeHeight:3", "3x-Non CuttingEdge Cone TopDiameter :12 BottomDiameter9 ConeHeight:1.5
         * DistToTip:3", mw_chamfer_oracle short, mw_engine.md 10.au). Not ported (our engine): a corner radius or radius type
         * (@180377cf0 / the checks @180378040 .. not decoded). */
        double tip = tl->tip_dia > 1e-10 ? tl->tip_dia : 1e-10;
        out->mw_ctip = tip; out->mw_cang = tl->tip_angle; out->mw_ch = (tl->dia * 0.5 - tip * 0.5) / tan(tl->tip_angle * (M_PI / 180.0));
        out->mw_kind = tl->corner_r == 0 && tl->rad_type == 0 && tl->tip_dia >= 0 && tl->tip_dia < tl->dia && tl->tip_angle > 0 &&
                       tl->tip_angle < 90 && tl->flute_len > 0 ? VF_MW_CHAMF : -1;
    }
    if (tl->type == 3) {
        /* mwDrill (machsim @1808357b0 case 3 -> @18037a490(this, &dia (+8), holder, &len (+0x2a0), &flute (+0x290), arbor, &tip angle
         * (+0x20), units); vtable @180d22a60, RTTI cadcam::mwDrill): ValidateTipAngle @18037a970 (1e-12 < angle <= 180, else error
         * 0x8b4), ValidateIntersection @18037a8e0 ((dia / 2) / tan(angle / 2) <= flute + 1e-6, else 0x840); no shaft of its own.
         * mwverifier's solid of it @180707bd0: the cone @180704ab0((double)1e-5f, dia / 2, h = (dia / 2) / tan(angle / 2), from 0),
         * the cylinder @180704b80 (dia / 2, flute - h, from h) (oracle tools/tests/mw_drill_oracle.sh). What Mastercam does when a
         * check fails is not decoded: our engine. */
        double h = (tl->dia * 0.5) / tan(tl->tip_angle * 0.5 * (M_PI / 180.0));
        out->mw_cang = tl->tip_angle; out->mw_ch = h;
        out->mw_kind = tl->tip_angle > 1e-12 && tl->tip_angle <= 180 && h <= tl->flute_len + 1e-6 ? VF_MW_DRILL : -1;
    }
    if (tl->type == 1) {
        /* mwCenterDrill (machsim @1808357b0 case 1 -> @180378de0(this, &ArborDiameter, holder, &ShoulderLength, &CuttingDepth, arbor,
         * &TipAngle, &ShoulderAngle, &DrillDiameter, DrillLength, units); vtable @180d226a8): the revolved tool @180436070 of diameter
         * ArborDiameter (> 1e-12, else 0x889), flute CuttingDepth (> 1e-12, 0x88a; <= the length + 1e-12, 0x88b), length
         * ShoulderLength; @180379590 keeps +0x88 tip, +0x90 shoulder angle, +0x98 drill diameter, +0xa0 drill length and checks:
         * @1803797a0 tip in [1, 180] (0x841), @1803796c0 (dia / 2) / tan(tip / 2) <= length + 1e-6 (0x840), @180379750 the shoulder
         * angle in [1, 180] (0x842), @180379660 -1e-12 <= drill diameter <= dia + 1e-12 (0x8e7). mwverifier: mwCtrDrill's accept
         * (@180605e90, visitor slot 32 @18070a7e0) -> slot 54 @180706e70: R = dia / 2; h1 = R / tan((tip * 0.5 * pi) / 180) (the
         * body's radius, not the drill's); the cone @180704ab0((double)1e-5f, dd / 2, h1, from 0) when |h1| > 1e-12; the cylinder
         * @180704b80(dd / 2, dl - h1, from h1); h2 = (R - dd / 2) / tan((sha * 0.5 * pi) / 180); the cone (dd / 2, R, h2, from
         * dl - h1) when |h2| > 1e-12; the cylinder (R, flute - dl - h2, from h2). The factory skips each cylinder (no wider than
         * the solids below it, v_fact.c l.0x223) or drops it (no height, l.0x1a9) (tools/tests/mw_cdrill_oracle.sh). The op
         * tool's Diameter (+8) is not passed (BLOCK.mcam T: 0.125 with ArborDiameter 0.25): the engine's radius is mw_sd / 2. What
         * Mastercam does when a check fails is not decoded (our engine) */
        const double pi = 3.141592653589793;
        double R = tl->arbor_dia * 0.5, tip = tl->tip_angle, sha = tl->shoulder_angle, dd = tl->drill_dia;
        double h1 = R / tan((tip * 0.5 * pi) / 180.0), h2 = (R - dd * 0.5) / tan((sha * 0.5 * pi) / 180.0);
        out->mw_cang = tip; out->mw_csha = sha; out->mw_cd[0] = h1; out->mw_cd[1] = h2; out->mw_cd[2] = dd; out->mw_cd[3] = tl->drill_len;
        int ok = tl->arbor_dia > 1e-12 && tl->flute_len > 1e-12 && tl->flute_len <= tl->shoulder_len + 1e-12 && tip >= 1 && tip <= 180 &&
                 R / tan(0.017453292519943295 * tip * 0.5) <= tl->shoulder_len + 1e-6 && sha >= 1 && sha <= 180 && dd >= -1e-12 &&
                 dd <= tl->arbor_dia + 1e-12 && fabs(h1) > 1e-12;
        out->mw_kind = ok ? VF_MW_CDRILL : -1;
    }
    if (tl->type == 4 || tl->type == 5) {
        /* the taps (machsim @1808357b0 case 4 -> @18037d310, case 5 -> @18037ca70: (this, &dia (+8), holder, &len (+0x2a0), &flute
         * (+0x290), arbor, &corner (+0x10), &radius type (+6: 0 / 1 / 2, else 0x83d), &tip angle (+0x20), (int)(+0x18), units)):
         * @180436070 (dia > 1e-12, flute > 1e-12, flute <= len + 1e-12), @18037d8c0 / @18037d7b0 (radius type 0 or 2: no corner;
         * 1 with |corner| <= 1e-6: type 0), @18037daa0 (tip in [1, 180], 0x841), @18037da10 ((dia / 2) / tan(tip / 2) <= len + 1e-6,
         * 0x840). mwverifier's mwTapRH / mwTapLH accept (@18060a270 / @180609d90, visitor slots 19 / 20) goes to the default
         * @1805fd1a0 -> slot 39 @180709be0, which throws "mwTool2PrimitiveConversionFactory: Not Implemented": the move intersection
         * (mwvMoveIntersection.cpp l.603) uses the general intersectors, the profile walker's sweepers per element (log "Sweeper:
         * cone (botR=0, topR=4, distToTip=0, height=2.4034424)", "cylinder (r=4, distToTip=2.4034424, height=12.596558)" for
         * tool-element 1; "cylinder (r=4, distToTip=15, height=5)" element 2; the arbor "cylinder (r=8, distToTip=20, height=30)"
         * element 3; tools/tests/mw_tap_oracle.sh). The flute's contour is mwTapRHApproximation's (@180813680, mw_cut.c
         * mw_tap_segs): a corner (radius type 1, mw_cr) is an arc polygonized with PRECISION x 0.1 ("Polygonized geometry has 2
         * lines. Tolerance used: 0.037"), one cone per chord */
        const double pi = 3.141592653589793;
        double tip = tl->tip_angle, R = tl->dia * 0.5;
        out->mw_cang = tip; out->mw_ch = R / tan((tip * 0.5 * pi) / 180.0);
        out->mw_cr = tl->rad_type == 1 && fabs(tl->corner_r - 0.0) > 1e-6 ? tl->corner_r : 0.0;
        int ok = tl->dia > 1e-12 && tl->flute_len > 1e-12 && tl->flute_len <= tl->shoulder_len + 1e-12 && tl->rad_type >= 0 &&
                 tl->rad_type <= 2 && tip >= 1 && tip <= 180 && R / tan(0.017453292519943295 * tip * 0.5) <= tl->shoulder_len + 1e-6;
        out->mw_kind = ok ? VF_MW_TAP : -1;
    }
    /* the shaft (@180435e40: the shoulder's diameter, length GetCuttingDepth + 1e-7) and the mill's length (@180435f50 +0x60: max(op
     * tool +0x2a0 ShoulderLength, the shaft's length)); the arbor (@18084a2f0, flag 0 on the Verify path @180837a90 -> @1808357b0):
     * by GetShankType (@18084a820), 0 -> @18040f0d0(ArborDiameter, L - ShoulderLength) with L = GetTruePhysicalLength (+0x870),
     * 1 / 2 (tapered, reduced neck) -> a contour (@18040f1f0) of the points below (mw_engine.md 10.ah); the engine makes the
     * factory's solids of it (mw_cut.c mw_profile_solids; cones: MW_ONESIDE). */
    out->mw_la = fmax(tl->shoulder_len, tl->flute_len + 1e-7);
    out->mw_sd = tl->shoulder_dia;
    if (tl->type == 12) { out->mw_la = tl->shoulder_len; out->mw_sd = tl->dia; }   /* @180377600: len as it is, the shaft the tool's diameter */
    /* the drill: mwTypedRevolvedTool @180436070 gets len (+0x2a0) as it is; no shaft object: the element above the flute is the drill's
       diameter (factory log "3x-Non CuttingEdge Cylinder diameter :5.9879999 DistToTip:8.0059996" checked, 6 - 2 x 0.006) */
    if (tl->type == 3) { out->mw_la = tl->shoulder_len; out->mw_sd = tl->dia; }
    if (tl->type == 1) { out->mw_la = tl->shoulder_len; out->mw_sd = tl->arbor_dia; }
    if (tl->type == 4 || tl->type == 5) { out->mw_la = tl->shoulder_len; out->mw_sd = tl->dia; }   /* @180436070: len as it is, no shaft object */   /* @180436070: len as it is; the body's cylinder above the flute */
    {
        /* GetTruePhysicalLength (0x1803a5bd0) returns +0x870 as it is, 0 too: the length is then negative. The arbor's contour
         * (AD/2, 0) -> (AD/2, len) then fails the 3-axis conversion's check (mwToolPartProfileValidation @1806ab470: the part's highest
         * y below 1e-6 -> @1806abcf0, error 0x870 "The tool part profile must start at Y less or equal to 0"; the catch in
         * @1800ff580 logs "Using new general intersectors!") and the engine cuts the whole tool with its general intersectors
         * (@18033be90; mw_engine.md 10.aq): mw_arb 3. A contour of shank type 1 / 2 going below 0: not decoded (-1). */
        double L = tl->true_len, al = L - tl->shoulder_len;
        out->mw_ad = tl->arbor_dia; out->mw_alen = al;
        out->mw_arb = al < -1e-6 ? (tl->shank_type == 0 ? 3 : -1) : tl->shank_type != 0 ? 2 : fabs(al) <= 1e-6 ? 0 : 1;
        double SD = tl->shoulder_dia, AD = tl->arbor_dia, TL = tl->taper_len, ND = tl->neck_dia, *q = out->mw_ap; int n = 0;
        if (out->mw_arb == 2 && tl->shank_type == 1) {   /* tapered: (SD/2, 0) when |TaperLength| > 0.001, (AD/2, TL), (AD/2, L - SL) */
            if (fabs(TL) > 0.001) { q[2 * n] = SD / 2; q[2 * n + 1] = 0; n++; }
            q[2 * n] = AD / 2; q[2 * n + 1] = TL; n++; q[2 * n] = AD / 2; q[2 * n + 1] = al; n++;
        } else if (out->mw_arb == 2 && tl->shank_type == 2) {   /* reduced neck */
            q[0] = SD / 2; q[1] = 0; q[2] = ND / 2; q[3] = (SD - ND) / 2; q[4] = ND / 2; q[5] = TL - (AD - ND) / 2;
            q[6] = AD / 2; q[7] = TL; q[8] = AD / 2; q[9] = al; n = 5;
        } else if (out->mw_arb == 2) out->mw_arb = -1;
        out->mw_anp = n;
        if (out->mw_arb == 2) {   /* the solids the port makes: cones (upright or inverted) and cylinders from 0 */
            double x[8], y[8]; MwSolid sv[8];
            for (int i = 0; i < n; i++) { x[i] = q[2 * i]; y[i] = q[2 * i + 1]; }
            int k = mw_profile_solids(x, y, n, out->mw_la, sv, 8);
            if (k < 0) out->mw_arb = -1;
            /* the tool is then machsim's from the op tool's fields (@1808357b0 case 10 / 0x13: diameter, the shaft @180435e40, the
               flute) with this arbor contour carrying the neck / taper: our outline test is not needed (mw_try), as for shank 0 */
            else out->mw_fields = 1;
        }
    }
    TpParams pp; tp_params_from_tool(tl, &pp);
    TpSeg seg[64]; int ns = 0;
    double rr[512], zz[512]; int np = 0;
    out->tp_err = tp_build(&pp, seg, 64, &ns);
    if (out->tp_err == TP_OK) np = tp_polyline(seg, ns, rr, zz, 512, 0.02);
    if ((tl->type == 23 || tl->type == 24) && np >= 2) {
        /* machsim @1808357b0 case 0x17 / 0x18 -> @18083d4d0 -> @18083d350: TlAssemblyItem::GetProfile (tp_build) -> @18083e930 ->
         * @18083ef80 (the lines into a contour, @180847210; the arcs @180846d30: not ported) -> @18083daa0(flute +0x290, len +0x2a0,
         * TruePhysicalLength) -> @18083dc20 (mw_cut.c mw_tool_add_profile). @18083daa0's last argument (virtual slot 0x150 in
         * @1801a3e40: the collision tolerance, mw_prof_x) makes the cutting length len when 0 < it and len - flute <= 2 x it; here
         * the check without it, mw_try checks again with it (formats/mw_engine.md 10.aw) */
        int ok = ns <= 64;
        for (int i = 0; ok && i < ns; i++) {
            if (seg[i].type != 2) { ok = 0; break; }
            out->mw_pseg[4 * i] = seg[i].x0; out->mw_pseg[4 * i + 1] = seg[i].y0; out->mw_pseg[4 * i + 2] = seg[i].x1; out->mw_pseg[4 * i + 3] = seg[i].y1;
        }
        out->mw_pn = ok ? ns : 0; out->mw_plen = tl->shoulder_len;
        out->mw_kind = ok && mw_tool_add_profile(NULL, out->mw_pseg, ns, tl->flute_len, tl->shoulder_len, tl->true_len, 0.0, 1, NULL) > 0 ? VF_MW_PROF : -1;
    }
    out->approx = np < 2;
    if (np < 2) { rr[0] = 0; zz[0] = 0; rr[1] = rmax; zz[1] = 0; np = 2; }   /* bare cylinder fallback (ours) */
    double dr = rmax / (VF_NS - 1);
    for (int i = 0; i < VF_NS; i++) out->zsurf[i] = 1e300;
    for (int k = 1; k < np; k++) {                              /* envelope: min z per radius sample */
        double r0 = rr[k - 1], r1 = rr[k], z0 = zz[k - 1], z1 = zz[k];
        double lo = fmin(r0, r1), hi = fmax(r0, r1);
        int a = (int)ceil(lo / dr - 0.5), b = (int)floor(hi / dr + 0.5);
        if (a < 0) a = 0; if (b >= VF_NS) b = VF_NS - 1;
        for (int i = a; i <= b; i++) {
            double rc = i * dr, t = fabs(r1 - r0) < 1e-12 ? 0 : (rc - r0) / (r1 - r0);
            if (t < -0.01 || t > 1.01) continue;
            if (t < 0) t = 0; if (t > 1) t = 1;
            double z = z0 + (z1 - z0) * t;
            if (z < out->zsurf[i]) out->zsurf[i] = z;
        }
    }
    for (int i = 0; i < VF_NS; i++) if (out->zsurf[i] > 1e200) out->zsurf[i] = i ? out->zsurf[i - 1] : 0;  /* gaps: extend (ours) */
    out->rmax = rmax;
    /* the heights the tool fills at each sample radius: the outline's crossings, in pairs */
    double top = out->approx ? 0 : zz[0];
    for (int k = 1; k < np; k++) if (!out->approx && zz[k] > top) top = zz[k];
    out->simple = 1;
    for (int i = 0; i < VF_NS; i++) {
        double r = fmin(i * dr, rmax) * (1 - 1e-6) + (i ? 0 : rmax * 1e-6), x[2 * VF_NIV + 2]; int n = 0;
        out->ni[i] = 1; out->iv[i][0][0] = out->zsurf[i]; out->iv[i][0][1] = INFINITY;
        if (out->approx) continue;
        for (int k = 1; k < np && n < 2 * VF_NIV + 2; k++) {
            double r0 = rr[k - 1], r1 = rr[k];
            if ((r0 <= r) == (r1 <= r)) continue;
            x[n++] = zz[k - 1] + (zz[k] - zz[k - 1]) * (r - r0) / (r1 - r0);
        }
        if (n < 2 || n % 2 || n > 2 * VF_NIV) {               /* not a clean outline there (a round side's last bit): as the radius inside it */
            if (i && (out->ni[i - 1] > 1 || out->iv[i - 1][0][1] != INFINITY)) {
                out->ni[i] = out->ni[i - 1]; memcpy(out->iv[i], out->iv[i - 1], sizeof out->iv[i]); out->iv[i][0][0] = out->zsurf[i];
                if (out->iv[i][0][1] < out->iv[i][0][0]) out->iv[i][0][1] = out->iv[i][0][0];
            }
            continue;
        }
        for (int p = 1; p < n; p++) for (int q = p; q > 0 && x[q] < x[q - 1]; q--) { double t = x[q]; x[q] = x[q - 1]; x[q - 1] = t; }
        out->ni[i] = (unsigned char)(n / 2);
        for (int p = 0; p < n / 2; p++) { out->iv[i][p][0] = x[2 * p]; out->iv[i][p][1] = x[2 * p + 1] >= top - 1e-6 ? INFINITY : x[2 * p + 1]; }
        out->iv[i][0][0] = out->zsurf[i];
        if (n != 2 || out->iv[i][0][1] != INFINITY) out->simple = 0;
    }
    /* the outline for tilted axes: coarser arcs, the closing line to the axis left out */
    out->np = 0;
    double qr[512], qz[512]; int nq;
    if (out->approx) { qr[0] = 0; qz[0] = 0; qr[1] = rmax; qz[1] = 0; nq = 2; }
    else { nq = tp_polyline(seg, ns, qr, qz, 512, 0.1); while (nq > 2 && qr[nq - 1] < 1e-9) nq--; }
    for (int k = 0; k < nq && out->np < VF_NP; k++) { out->pr[out->np] = qr[k]; out->ph[out->np] = qz[k]; out->np++; }
    /* the sections behind the cutting length (tool entity fields: flute, shoulder and overall length = stick-out; the holder's outline on
       top of it, as bp_draw_tool draws it). A bare-cylinder tool has none. */
    if (!out->approx && tl->flute_len > 0 && tl->flute_len < tl->oal) {
        out->fl = tl->flute_len;
        double sl = tl->shoulder_len > tl->flute_len && tl->shoulder_len <= tl->oal ? tl->shoulder_len : tl->flute_len;
        if (part_clip(&out->part[0], qr, qz, nq, tl->flute_len, sl)) out->parts |= VFE_SHOULDER;
        if (part_clip(&out->part[1], qr, qz, nq, sl, tl->oal)) out->parts |= VFE_SHANK;
    }
    if (tl->oal > 0 && tl->holder_n > 1 && tl->holder_rz) {
        VfPart *p = &out->part[2];
        part_add(p, 0, tl->oal);
        for (int k = 0; k < tl->holder_n; k++) part_add(p, tl->holder_rz[2 * k], tl->oal + tl->holder_rz[2 * k + 1]);
        part_add(p, 0, p->h[p->np - 1]);
        if (p->rmax > 1e-9 && p->np < VF_NPP) out->parts |= VFE_HOLDER;
    }
    return 1;
}

static double zsurf_at(const VfTool *t, double r) {
    if (r >= t->rmax) return 1e300;
    double x = r / t->rmax * (VF_NS - 1); int i = (int)x;
    if (i >= VF_NS - 1) return t->zsurf[VF_NS - 1];
    return t->zsurf[i] + (t->zsurf[i + 1] - t->zsurf[i]) * (x - i);
}

static void vf_warn(VF *v, double x, double y, double z) {
    if (v->nwarn >= 4096) return;                       /* capped (ours) */
    if (v->nwarn == v->capwarn) { v->capwarn = v->capwarn ? v->capwarn * 2 : 64; v->warn = realloc(v->warn, v->capwarn * sizeof *v->warn); }
    v->warn[v->nwarn][0] = x; v->warn[v->nwarn][1] = y; v->warn[v->nwarn][2] = z; v->nwarn++;
}

/* one tool position, the axis +Z: cut every cell in the footprint from tip_z + zsurf(r) up (an undercut tool: its intervals), no
   higher than HMAX above the tip */
static int cut_at(VF *v, const VfTool *t, double x, double y, double tipz, double hmax) {
    int i0 = (int)((x - t->rmax - v->x0) / v->cell), i1 = (int)((x + t->rmax - v->x0) / v->cell);
    int j0 = (int)((y - t->rmax - v->y0) / v->cell), j1 = (int)((y + t->rmax - v->y0) / v->cell);
    if (i0 < 0) i0 = 0; if (j0 < 0) j0 = 0; if (i1 >= v->nx) i1 = v->nx - 1; if (j1 >= v->ny) j1 = v->ny - 1;
    int cut = 0;
    double r2 = t->rmax * t->rmax;
    for (int j = j0; j <= j1; j++) for (int i = i0; i <= i1; i++) {
        size_t ci = (size_t)j * v->nx + i;
        VfCol *c = &v->c[ci];
        if (!c->n || (c->n == 1 && c->s.hi <= tipz)) continue;       /* (nothing above the tip: no outline point is lower) */
        double px = v->x0 + (i + 0.5) * v->cell - x, py = v->y0 + (j + 0.5) * v->cell - y;
        double rr = px * px + py * py; if (rr > r2) continue;
        rr = sqrt(rr);
        double zs = zsurf_at(t, rr);
        if (hmax < INFINITY) {                                /* the cutting length alone */
            if (t->simple) { cut |= col_sub(v, ci, tipz + zs, tipz + hmax); continue; }
            int si = (int)(rr / t->rmax * (VF_NS - 1) + 0.5); if (si >= VF_NS) si = VF_NS - 1;
            for (int k = 0; k < t->ni[si]; k++) cut |= col_sub(v, ci, tipz + (k ? t->iv[si][k][0] : zs), tipz + fmin(hmax, t->iv[si][k][1]));
            continue;
        }
        if (t->simple) {
            if (c->n == 1) {                                  /* the usual case: the top comes down */
                double z = tipz + zs;
                if (z >= c->s.hi) continue;
                if (z > c->s.lo) { c->s.hi = z; c->s.khi = v->key; cut = 1; continue; }
            }
            cut |= col_sub(v, ci, tipz + zs, INFINITY);
            continue;
        }
        int si = (int)(rr / t->rmax * (VF_NS - 1) + 0.5); if (si >= VF_NS) si = VF_NS - 1;
        cut |= col_sub(v, ci, tipz + zs, tipz + t->iv[si][0][1]);
        for (int k = 1; k < t->ni[si]; k++) cut |= col_sub(v, ci, tipz + t->iv[si][k][0], tipz + t->iv[si][k][1]);
    }
    return cut;
}

/* ---- a tilted tool axis, and the tool's sections --------------------------------------------------------------------------------------------------------
   Where a vertical line crosses the tool depends only on the line's XY offset from the tip, so one table per (tool, axis) holds
   the Z intervals (relative to the tip) at offsets of a third of a cell; cutting looks the nearest one up (off by at most a sixth
   of a cell in XY). The tool is its revolved outline, its last radius carried on beyond the stock (ours: the tool came from there). */
struct VfStamp {
    double a[3], cell, res, x0, y0;          /* axis (tip -> spindle), the grid pitch it was made for, sample pitch, offset of sample (0, 0) */
    int w, h, *off, *rx0, *rx1;              /* off[w * h + 1]: the first interval of each sample; rx0 / rx1: each row's samples that have any */
    float *iv;                               /* lo, hi */
    int what;                                /* ST_* */
    double zlo;                              /* the lowest of IV */
};
/* what a footprint is of: the whole cutter (its top carried on without end), the cutting length alone, a section, a section 1 cell thinner */
enum { ST_TOOL, ST_FLUTE, ST_PART = 2, ST_THIN = 5 };
static void stamp_free(VfStamp *s) { if (!s) return; free(s->off); free(s->rx0); free(s->rx1); free(s->iv); free(s); }
/* the arbor's height above mw_la (where the holder starts: factory log, 10.ai) */
static double mw_arbor_top(const VfTool *t) {
    if (t->mw_arb == 1) return t->mw_alen > 1e-6 ? t->mw_alen : 0.0;
    if (t->mw_arb == 2 && t->mw_anp > 0) return t->mw_ap[2 * t->mw_anp - 1];
    return 0.0;
}
void vf_tool_holder(VfTool *t, const double *sec, int n, int32_t idn) {
    if (n > 0 && t->mw_hid == idn) return;   /* the same record: built already */
    t->mw_hid = n > 0 ? idn : 0; t->mw_hold = -1;
    if (n <= 0) return;
    double rz[2 * 64]; int np = mw_holder_profile(sec, n, rz, 64);
    if (np < 2) return;
    /* the session's transform for Offset 0 (machsim @180837a90 -> @18083cca0, 10.ai): (1, TPL - OAL) when that is positive (the
       profile then starts above 0: the general intersectors, not ported -> mw_holder_cyls -1), else (0, -); the engine stacks it from
       the tool's length plus the arbor's height (factory log, 10.ai) */
    double d = t->mw_tpl - t->mw_oal;
    memcpy(t->mw_hrz, rz, sizeof(double) * 2 * (size_t)np); t->mw_hnp = np; t->mw_hxf = d > 0; t->mw_hxl = d > 0 ? d : 0.0;
    MwSolid hs[16];
    /* a profile's tool (@18083dc20): @1803fabb0 copies the holder over the part above TPL, then @18083cca0(holder, 0, -, x) with
       flag 0 (@18083ce80) moves its contour's first point to 0 whatever the session's transform; the engine stacks it from TPL, on
       the profile's parts (mw_thread_oracle hold / holdxf / holdcone / holdtpl) */
    int k = t->mw_kind == VF_MW_PROF ? mw_holder_solids(rz, np, 0, 0.0, t->mw_tpl, hs, 16, t->mw_heb)
                                     : mw_holder_solids(rz, np, d > 0, d > 0 ? d : 0.0, t->mw_la + mw_arbor_top(t), hs, 16, t->mw_heb);
    if (k < 0) return;
    for (int i = 0; i < k; i++) {
        t->mw_hc[i][0] = hs[i].rb; t->mw_hc[i][1] = hs[i].rt; t->mw_hc[i][2] = hs[i].z; t->mw_hc[i][3] = hs[i].h;
    }
    t->mw_hold = k;
}
void vf_tool_free(VfTool *t) { for (int i = 0; i < t->nst; i++) stamp_free(t->st[i]); t->nst = 0; }

/* the crossings of the vertical line at offset (dx, dy) with the outline revolved about axis A through the origin */
static int line_tool(const double *pr, const double *ph, int np, const double a[3], double dx, double dy, double *x, int max) {
    double c = dx * a[0] + dy * a[1], az = a[2], d2 = dx * dx + dy * dy;    /* height along the axis h(z) = c + az z; distance^2 = d2 + z^2 - h^2 */
    int n = 0;
    for (int k = 1; k < np && n < max; k++) {
        double r0 = pr[k - 1], h0 = ph[k - 1], r1 = pr[k], h1 = ph[k];
        if (fabs(h1 - h0) < 1e-9) {                           /* a disc face */
            if (fabs(az) < 1e-9) continue;
            double z = (h0 - c) / az, q = sqrt(fmax(0, d2 + z * z - h0 * h0));
            if ((r0 <= q) != (r1 <= q)) x[n++] = z;
            continue;
        }
        double m = (r1 - r0) / (h1 - h0), e = r0 + (c - h0) * m;             /* radius on this cone: e + m az z */
        double A = 1 - az * az - m * m * az * az, B = -2 * c * az - 2 * e * m * az, C = d2 - c * c - e * e, z[2]; int nz = 0;
        if (fabs(A) < 1e-12) { if (fabs(B) > 1e-12) z[nz++] = -C / B; }
        else { double D = B * B - 4 * A * C; if (D > 0) { D = sqrt(D); z[nz++] = (-B - D) / (2 * A); z[nz++] = (-B + D) / (2 * A); } }
        double lo = fmin(h0, h1), hi = fmax(h0, h1);
        for (int q = 0; q < nz && n < max; q++) { double h = c + az * z[q]; if (h > lo && h <= hi && e + m * az * z[q] >= 0) x[n++] = z[q]; }
    }
    for (int p = 1; p < n; p++) for (int q = p; q > 0 && x[q] < x[q - 1]; q--) { double t = x[q]; x[q] = x[q - 1]; x[q - 1] = t; }
    return n;
}
static VfStamp *stamp_make(const VF *v, const VfTool *t, const double a[3], int what) {
    VfStamp *s = calloc(1, sizeof *s);
    memcpy(s->a, a, sizeof s->a); s->cell = v->cell; s->res = v->cell / 3; s->what = what; s->zlo = INFINITY;
    double diag = hypot(hypot(v->xmax - v->xmin, v->ymax - v->ymin), v->ztop - v->zbot);
    double pr[VF_NP + 2], ph[VF_NP + 2]; int np = t->np;
    memcpy(pr, t->pr, np * sizeof *pr); memcpy(ph, t->ph, np * sizeof *ph);
    if (what == ST_TOOL) {
        double rl = pr[np - 1], H = ph[np - 1] + 2 * diag;
        pr[np] = rl; ph[np++] = H; pr[np] = 0; ph[np++] = H;
    } else {
        VfPart f; const VfPart *q = &f;
        if (what == ST_FLUTE) part_clip(&f, t->pr, t->ph, t->np, -1e-9, t->fl);
        else q = &t->part[(what - ST_PART) % 3];
        np = q->np; memcpy(ph, q->h, np * sizeof *ph);
        for (int k = 0; k < np; k++) pr[k] = what >= ST_THIN ? fmax(0, q->r[k] - v->cell) : q->r[k];
    }
    double bx[2] = { 1e300, -1e300 }, by[2] = { 1e300, -1e300 }, rm = 0;
    for (int k = 0; k < np; k++) {
        double ex = pr[k] * sqrt(fmax(0, 1 - a[0] * a[0])), ey = pr[k] * sqrt(fmax(0, 1 - a[1] * a[1])), x = ph[k] * a[0], y = ph[k] * a[1];
        bx[0] = fmin(bx[0], x - ex); bx[1] = fmax(bx[1], x + ex); by[0] = fmin(by[0], y - ey); by[1] = fmax(by[1], y + ey);
        rm = fmax(rm, pr[k]);
    }
    s->x0 = bx[0] - s->res; s->y0 = by[0] - s->res;
    s->w = (int)ceil((bx[1] - bx[0]) / s->res) + 3; s->h = (int)ceil((by[1] - by[0]) / s->res) + 3;
    s->off = malloc(((size_t)s->w * s->h + 1) * sizeof(int)); s->rx0 = malloc(s->h * sizeof(int)); s->rx1 = malloc(s->h * sizeof(int));
    size_t ni = 0, cap = 4096; s->iv = malloc(cap * 2 * sizeof(float));
    double hl = hypot(a[0], a[1]), nx = hl > 1e-9 ? -a[1] / hl : 0, ny = hl > 1e-9 ? a[0] / hl : 0;
    for (int j = 0; j < s->h; j++) {
        s->rx0[j] = s->w; s->rx1[j] = -1;
        for (int i = 0; i < s->w; i++) {
            s->off[(size_t)j * s->w + i] = (int)ni;
            double dx = s->x0 + i * s->res, dy = s->y0 + j * s->res, x[64];
            if (hl > 1e-9 && fabs(dx * nx + dy * ny) > rm) continue;
            int n = line_tool(pr, ph, np, a, dx + 1e-7 * v->cell, dy + 2e-7 * v->cell, x, 64);
            if (n < 2) continue;
            if (n % 2) { x[1] = x[n - 1]; n = 2; }            /* a tangent crossing: the outer two */
            for (int k = 0; k + 1 < n; k += 2) {
                if (ni == cap) { cap *= 2; s->iv = realloc(s->iv, cap * 2 * sizeof(float)); }
                if (x[k] < s->zlo) s->zlo = x[k];
                s->iv[2 * ni] = (float)x[k]; s->iv[2 * ni + 1] = (float)x[k + 1]; ni++;
            }
            if (i < s->rx0[j]) s->rx0[j] = i; if (i > s->rx1[j]) s->rx1[j] = i;
        }
    }
    s->off[(size_t)s->w * s->h] = (int)ni;
    return s;
}
static const VfStamp *stamp_for(const VF *v, VfTool *t, const double a[3], int what) {
    for (int i = 0; i < t->nst; i++) if (t->st[i]->what == what && t->st[i]->cell == v->cell && fabs(t->st[i]->a[0] - a[0]) + fabs(t->st[i]->a[1] - a[1]) + fabs(t->st[i]->a[2] - a[2]) < 1e-9) return t->st[i];
    if (t->nst == 24) { stamp_free(t->st[0]); memmove(t->st, t->st + 1, 23 * sizeof *t->st); t->nst = 23; }
    return t->st[t->nst++] = stamp_make(v, t, a, what);
}
/* does the footprint at P meet material (deeper than a thousandth of a cell)? */
static int stamp_hits(VF *v, const VfStamp *s, const double p[3]) {
    double zlo = p[2] + s->zlo, tol = v->cell * 1e-3;
    if (!(zlo < v->ztop - tol)) return 0;
    int i0 = (int)ceil((p[0] + s->x0 - v->x0) / v->cell - 0.5), i1 = (int)floor((p[0] + s->x0 + (s->w - 1) * s->res - v->x0) / v->cell - 0.5);
    int j0 = (int)ceil((p[1] + s->y0 - v->y0) / v->cell - 0.5), j1 = (int)floor((p[1] + s->y0 + (s->h - 1) * s->res - v->y0) / v->cell - 0.5);
    if (i0 < 0) i0 = 0; if (j0 < 0) j0 = 0; if (i1 >= v->nx) i1 = v->nx - 1; if (j1 >= v->ny) j1 = v->ny - 1;
    if (i0 > i1 || j0 > j1) return 0;
    for (int bj = j0 / VF_BLK; bj <= j1 / VF_BLK; bj++) for (int bi = i0 / VF_BLK; bi <= i1 / VF_BLK; bi++) {
        double *bm = &v->bmax[(size_t)bj * v->bnx + bi];
        if (*bm <= zlo + tol) continue;
        int ia = bi * VF_BLK, ib = ia + VF_BLK - 1, ja = bj * VF_BLK, jb = ja + VF_BLK - 1; double top = -INFINITY;
        if (ib >= v->nx) ib = v->nx - 1; if (jb >= v->ny) jb = v->ny - 1;
        for (int j = ja; j <= jb; j++) for (int i = ia; i <= ib; i++) { double z = vf_top(v, (size_t)j * v->nx + i, NULL); if (z > top) top = z; }
        *bm = top;                                           /* (cuts only lower it: still a bound later) */
        if (top <= zlo + tol) continue;
        if (ia < i0) ia = i0; if (ib > i1) ib = i1; if (ja < j0) ja = j0; if (jb > j1) jb = j1;
        for (int j = ja; j <= jb; j++) {
            int sj = (int)floor((v->y0 + (j + 0.5) * v->cell - p[1] - s->y0) / s->res + 0.5);
            if (sj < 0 || sj >= s->h) continue;
            for (int i = ia; i <= ib; i++) {
                int n; const VfSeg *c = vf_col(v, (size_t)j * v->nx + i, &n);
                if (!n || c[n - 1].hi <= zlo + tol) continue;
                int si = (int)floor((v->x0 + (i + 0.5) * v->cell - p[0] - s->x0) / s->res + 0.5);
                if (si < s->rx0[sj] || si > s->rx1[sj]) continue;
                size_t q = (size_t)sj * s->w + si;
                for (int k = s->off[q]; k < s->off[q + 1]; k++) for (int m = 0; m < n; m++)
                    if (fmin(c[m].hi, p[2] + s->iv[2 * k + 1]) - fmax(c[m].lo, p[2] + s->iv[2 * k]) > tol) return 1;
            }
        }
    }
    return 0;
}
static int cut_stamp(VF *v, const VfStamp *s, const double p[3]) {
    int cut = 0;
    int j0 = (int)ceil((p[1] + s->y0 - v->y0) / v->cell - 0.5), j1 = (int)floor((p[1] + s->y0 + (s->h - 1) * s->res - v->y0) / v->cell - 0.5);
    if (j0 < 0) j0 = 0; if (j1 >= v->ny) j1 = v->ny - 1;
    for (int j = j0; j <= j1; j++) {
        int sj = (int)floor((v->y0 + (j + 0.5) * v->cell - p[1] - s->y0) / s->res + 0.5);
        if (sj < 0 || sj >= s->h || s->rx1[sj] < s->rx0[sj]) continue;
        int i0 = (int)ceil((p[0] + s->x0 + (s->rx0[sj] - 0.5) * s->res - v->x0) / v->cell - 0.5), i1 = (int)floor((p[0] + s->x0 + (s->rx1[sj] + 0.5) * s->res - v->x0) / v->cell - 0.5);
        if (i0 < 0) i0 = 0; if (i1 >= v->nx) i1 = v->nx - 1;
        for (int i = i0; i <= i1; i++) {
            size_t ci = (size_t)j * v->nx + i;
            if (!v->c[ci].n) continue;
            int si = (int)floor((v->x0 + (i + 0.5) * v->cell - p[0] - s->x0) / s->res + 0.5);
            if (si < 0 || si >= s->w) continue;
            size_t q = (size_t)sj * s->w + si;
            for (int k = s->off[q]; k < s->off[q + 1]; k++) cut |= col_sub(v, ci, p[2] + s->iv[2 * k], p[2] + s->iv[2 * k + 1]);
        }
    }
    return cut;
}
/* a point of the motion's tool plane in the world */
static void fr_w(const NcFrame *fr, double p[3]) {
    if (!fr) return;
    double q[3] = { p[0], p[1], p[2] };
    for (int c = 0; c < 3; c++) p[c] = fr->m[c] * q[0] + fr->m[3 + c] * q[1] + fr->m[6 + c] * q[2] + fr->o[c];
}

/* ---- The ModuleWorks engine (decision SIM-MW1; Verify's default since MW-6, MCAM_MW_ENGINE=0 turns it off): the eligible cuts go through the ModuleWorks engine port (mw_field.c /
 * mw_cut.c, formats/mw_engine.md 10) and the columns are lowered to its nails. The bridge is OURS until the engine's own display
 * mesh is ported (MW-3): each column takes the nail nearest its centre; the field is the stock box at Mastercam's default Verify
 * precision (mw_precision); a restored / reset grid starts a new field (the columns keep what the old one cut). Eligible:
 * a line, rapid or arc in the Top plane with a flat or ball end mill (the kernels ported so far), no shoulder / shank / holder stamp
 * that reaches the stock's top during the move (vf_cut),
 * a box stock. The MW tool is the one Mastercam's Simulator makes (VfTool.mw_kind, vf_tool). Everything else goes through our
 * engine below. */
/* the display (MW-8 Q1 a): the field's sub-volumes are meshed as Render does (@1801f5c40: the dirty ones again, in order, with the
 * renderer's state o), kept in sb; the scheme is set again (all sent again, ours) when the draw mode or a colour changes */
#define MW_TK 23
typedef struct VfMw {
    MwField f; MwTool *tp; float tk[MW_TK]; int have_t; float vol0; int mesh; double vol0c;   /* mesh: the field is a mesh's (vol0c ours, mw_field_volume_covered) */   /* the tool's elements (mw_cut.h MwTool) and what they were made from */
    /* the tools before it: a new tool (SetTool) leaves the old tool's intersectors in the engine's map with their pending moves,
     * which the volume getter (slot 243) stamps (oracle: tramming-rod, BRACKET4: a plunge before a tool change; mw_engine.md 10.aq) */
    MwTool **old; int nold;
    MwMBatch *sb; int nsb; MwMeshOpt o; MwScheme sch; int have_sch; float *sch_rgb; int sch_n;
    int shown;   /* the last vf_mesh was the field's */
    int quality; /* the MeshQuality the engine holds ((engine +0x260) +0x188 +0x2d0; 1 at the start, as Mastercam's first call) */
    int rapid_tr; /* the rapid mode the trace has set (tests) */
    MwTarget tg; int have_tg; unsigned tg_gen;   /* the Compare target (mw_mesh.c mw_target_build) and the caller's generation it is of */
} VfMw;
/* tests (ours): MCAM_MW_TRACE=FILE writes the moves the port takes as tools/peloader --mwv / tools/tests/mw_field_cli commands */
static FILE *mw_trace(void) {
    static FILE *t; static int done;
    if (!done) { const char *e = getenv("MCAM_MW_TRACE"); done = 1; if (e && *e) t = fopen(e, "w"); }
    return t;
}
static void mw_forget_last(VF *v);
static void mw_drop(VF *v) {
    mw_forget_last(v);
    VfMw *w = v->mw; if (!w) return;
    for (int i = 0; i < w->nsb; i++) mw_mesh_batch_free(&w->sb[i]);
    free(w->sb); free(w->sch_rgb); if (w->have_sch) mw_scheme_free(&w->sch); if (w->have_tg) mw_target_free(&w->tg);
    if (w->have_t) mw_tool_free(&(*w->tp));
    free(w->tp);
    for (int i = 0; i < w->nold; i++) { mw_tool_free(w->old[i]); free(w->old[i]); }
    free(w->old);
    mw_field_free(&w->f); free(w); v->mw = NULL;
}
static void mw_forget_last(VF *v) { v->mw_have_last = 0; }
typedef struct { VF *v; int cut; } MwPeek;
static int mw_lower(VF *v, size_t ci, float h) {
    double z = h < -1e9f ? -INFINITY : (double)v->mw->f.z0 + (double)h;
    return col_sub(v, ci, z, INFINITY);
}
static void mw_peek_fn(void *u, int ix, int iy, float h) {
    MwPeek *q = u; VF *v = q->v; const MwField *f = &v->mw->f;
    double x = f->x0 + ix * (double)f->dx, y = f->y0 + iy * (double)f->dy;   /* the columns whose nearest nail this is */
    int i0 = (int)ceil((x - 0.5 * f->dx - v->x0) / v->cell - 0.5), i1 = (int)floor((x + 0.5 * f->dx - v->x0) / v->cell - 0.5);
    int j0 = (int)ceil((y - 0.5 * f->dy - v->y0) / v->cell - 0.5), j1 = (int)floor((y + 0.5 * f->dy - v->y0) / v->cell - 0.5);
    for (int j = j0 < 0 ? 0 : j0; j <= j1 && j < v->ny; j++) for (int i = i0 < 0 ? 0 : i0; i <= i1 && i < v->nx; i++) {
        double cx = v->x0 + (i + 0.5) * v->cell, cy = v->y0 + (j + 0.5) * v->cell;
        if ((int)floor((cx - f->x0) / f->dx + 0.5) != ix || (int)floor((cy - f->y0) / f->dy + 0.5) != iy) continue;
        q->cut |= mw_lower(v, (size_t)j * v->nx + i, h);
    }
}
static void fr_w(const NcFrame *fr, double p[3]);
/* the tool's elements as Mastercam's Simulator makes them (machsim @1808357b0 case 10 / 11, mwverifier factory @180339130; mw_cut.h
 * MwTool, formats/mw_engine.md 10.ah): the flute (the cutting length mw_fl), the shaft (the flute's diameter from mw_fl to mw_la, the
 * shoulder's diameter in the move box: 10.ag), the arbor (mw_ad, from mw_la, mw_alen high). Every element removes material
 * (SimulationSettings.SetDefaults: every *Cut = true, 10.aa; Verify has no Cut settings of its own yet). */
/* the holder goes through the port when the op has one the port builds (vf_tool_holder) and it is collision-checked (Mastercam's
 * default: BEHAV 110010, HolderCollisionTolerance 0; what Mastercam's engine is given with holder checking off is not decoded: then
 * the holder stays with our engine, as before) */
static int mw_hold_on(const VF *v, const VfTool *tool) { return tool->mw_hold >= 0 && (v->check & VFE_HOLDER); }
static void mw_tool_key(const VF *v, const VfTool *tool, float k[MW_TK]) {
    k[0] = (float)tool->rmax; k[1] = (float)tool->mw_kind; k[2] = (float)tool->mw_fl; k[3] = (float)tool->mw_la; k[4] = (float)tool->mw_sd;
    k[5] = (float)tool->mw_arb; k[6] = (float)tool->mw_ad; k[7] = (float)tool->mw_alen;
    k[8] = (float)mw_hold_on(v, tool); k[9] = (float)(mw_hold_on(v, tool) ? tool->mw_hid : 0);
    for (int i = 0; i < 10; i++) k[10 + i] = tool->mw_arb == 2 && i < 2 * tool->mw_anp ? (float)tool->mw_ap[i] : 0.0f;
    if (tool->mw_kind == VF_MW_PROF) {   /* the profile's points instead of the arbor's (a sum: tools of the same numbers above) */
        float h = 0.0f; for (int i = 0; i < 4 * tool->mw_pn; i++) h = h * 1.000123f + (float)tool->mw_pseg[i] * (float)(i + 1);
        k[10] = h; k[11] = (float)tool->mw_pn; k[12] = (float)tool->mw_tpl; k[13] = (float)tool->mw_plen;
    }
    k[20] = tool->mw_kind == VF_MW_CHAMF ? (float)tool->mw_ctip : 0.0f; k[21] = tool->mw_kind == VF_MW_CHAMF || tool->mw_kind == VF_MW_DRILL ? (float)tool->mw_ch : 0.0f;
    k[22] = tool->mw_kind == VF_MW_BULL ? (float)tool->mw_cr : 0.0f;
    if (tool->mw_kind == VF_MW_TAP) { k[21] = (float)tool->mw_ch; k[22] = (float)tool->mw_cr; }
    if (tool->mw_kind == VF_MW_CDRILL) { k[20] = (float)tool->mw_cd[0]; k[21] = (float)tool->mw_cd[1]; k[22] = (float)tool->mw_cd[2] + 1000.0f * (float)tool->mw_cd[3]; }
}
/* a solid of the element TYPE (NEW: its first): a cylinder (mwvSolidCylinderIntersector) or a cone (MW_ONESIDE, mw_cone.c) */
static void mw_el_solid(MwTool *t, int type, int new_el, const MwSolid *s) {
    if (s->rb != s->rt) { mw_tool_add_cone(t, type, new_el, s->rb, s->z, s->rt, s->h, 1); return; }
    if (new_el) mw_tool_add(t, type, MW_FLAT, s->rt, s->z, s->h, 0.0f, 1); else mw_tool_add_solid(t, MW_FLAT, s->rt, s->z, s->h, 1);
}
/* @18083daa0's settings value x (@1801a3e40: virtual slot 0x150 of the machsim object, mwMachsimObjectBVNet @1801f06a0 -> the
 * event listener's float +0xd0, @18006b8b0; set by mwMcamUbvsEventListenerImpl slot 14 @18006c2a0 = SetUBVSStoredData(sample
 * file, Tolerances.CollisionTolerance) at UBVSLauncher's launch, l.167, the settings already in the job's units): the double of
 * the float collision tolerance; 0 (none) when the caller gave none */
static double mw_prof_x(const VF *v) { return v->mw_ctol > 0.0f ? (double)v->mw_ctol : 0.0; }
/* the workpiece's slot 0x130 (@180269230 -> @18032ddd0): every intersector of the map stamps what it holds pending, the old tools' too */
static void vf_mw_stamp_all(void *u) {
    VfMw *w = u;
    for (int i = 0; i < w->nold; i++) mw_tool_finish(w->old[i]);
    if (w->have_t) mw_tool_finish(&(*w->tp));
}
static void mw_holder_add(VfMw *w, const VF *v, const VfTool *tool) {
    if (mw_hold_on(v, tool) && tool->mw_hold > 0) {   /* one intersector per solid (factory log), the element's box for all */
        int first = (*w->tp).n;
        for (int i = 0; i < tool->mw_hold; i++) {
            MwSolid sv = { tool->mw_hc[i][0], tool->mw_hc[i][1], tool->mw_hc[i][2], tool->mw_hc[i][3] };
            mw_el_solid(&(*w->tp), MW_EL_HOLDER, i == 0, &sv);
        }
        mw_tool_elbox(&(*w->tp), tool->mw_heb[0], tool->mw_heb[1], tool->mw_heb[2]);
        for (int i = first; i < (*w->tp).n; i++) mw_tool_check(&(*w->tp), i, 0.0f);
    }
}
static void mw_tool_make(VfMw *w, const VF *v, const VfTool *tool) {
    int kind = tool->mw_kind;
    mw_tool_init(&(*w->tp), &w->f);
    float fl = (float)tool->mw_fl, la = (float)tool->mw_la;
    if (kind == VF_MW_PROF) {   /* the profile's tool (mwGenericRevolvedTool): its shank and arbor are in the profile */
        static const int cuts[5] = { 0, 1, 1, 1, 1 };
        mw_tool_add_profile(&(*w->tp), tool->mw_pseg, tool->mw_pn, tool->mw_fl, tool->mw_plen, tool->mw_tpl, mw_prof_x(v), mw_hold_on(v, tool) && tool->mw_hold > 0, cuts);
        mw_holder_add(w, v, tool);
        goto traced;
    }
    if (kind == VF_MW_TAP) {   /* the general intersectors (vf_tool): the flute's cone and cylinder, the part above it, the arbor */
        /* the flute's contour (mwTapRHApproximation @180813680: the corner's arc polygonized with the precision x the settings'
           +0x2e0 0.1, the point's cone, the cylinder to the flute's top) through the walker @18054bf90 (a 180 degree point: the
           walker's disk, no sweeper; log "cylinder (r=4, distToTip=0, height=15)") */
        float r = (float)tool->rmax; double sg[4 * MW_MAXSW];
        int ns = mw_tap_segs(2.0 * tool->rmax, tool->mw_fl, tool->mw_cang, tool->mw_cr, (double)w->f.prec * 0.1, sg, MW_MAXSW);
        if (ns < 0 || mw_tool_walk(&(*w->tp), MW_EL_FLUTE, sg, ns, 1) <= 0) { mw_tool_free(&(*w->tp)); return; }
        mw_tool_elbox(&(*w->tp), r, 0.0f, fl);
        if (!mw_sw_tiny(la - fl, r, r)) mw_tool_add_cylsw(&(*w->tp), MW_EL_SHAFT, 1, r, fl, la - fl, 1, 1, 1);
        if (tool->mw_arb == 1) mw_tool_add_cylsw(&(*w->tp), MW_EL_ARBOR, 1, (float)(tool->mw_ad * 0.5), la, (float)tool->mw_alen, 1, 1, 1);
        else if (tool->mw_arb == 3) mw_tool_add_empty(&(*w->tp), MW_EL_ARBOR, (float)(tool->mw_ad * 0.5), la + (float)tool->mw_alen, (float)-tool->mw_alen, 1);
        if (mw_hold_on(v, tool) && tool->mw_hold > 0) {   /* the holder's solids as sweepers (log "Sweeper: cylinder (r=25, distToTip=30,
                                                             height=10)", tool-element 4, "offset -0"), collision-checked with its tolerance */
            MwSolid hs[16]; int first = (*w->tp).n;
            for (int i = 0; i < tool->mw_hold && i < 16; i++) { hs[i].rb = tool->mw_hc[i][0]; hs[i].rt = tool->mw_hc[i][1]; hs[i].z = tool->mw_hc[i][2]; hs[i].h = tool->mw_hc[i][3]; }
            if (mw_tool_add_holder_gen(&(*w->tp), hs, tool->mw_hold < 16 ? tool->mw_hold : 16, tool->mw_heb, 1) == 0)
                for (int i = first; i < (*w->tp).n; i++) mw_tool_check(&(*w->tp), i, 0.0f);
        }
        goto traced;
    }
    if (tool->mw_arb == 3) {
        /* the general intersectors (@18033be90, mw_engine.md 10.aq): per element a OneSide (@1804bbcc0) with the sweepers the profile
         * walker @18054bf90 makes of the part's segments (a vertical one: a cylinder sweeper @18053a100 of radius (float)|x0| from
         * (float)min(y0, y1), (float)max(y0, y1) - that high; horizontal ones none; a radius <= 1e-6 skipped). The flute (0, 0) (r, 0)
         * (r, flute); the shaft (0, flute) (r, flute) (sd/2, flute + 1e-7) (sd/2, la): its own diameter (gdb: "Sweeper: cylinder
         * (r=7, distToTip=5, height=45)" for a shoulder 14); the arbor's contour gives no segment: an element with no sweeper, its
         * box from the profile data (diameter AD, offset la + len, length -len). Disks exposed: the first sweeper's bottom, the
         * last one's top (slots 5 / 6, |gap|^2 > 1e-24). Only a flat end mill (mw_try). */
        if (kind == VF_MW_CHAMF) {   /* the chamfer mill's flute: the walker on the general factory's contour (0, 0) -> (tip / 2, 0) ->
                                        (dia / 2, h) -> (dia / 2, flute) in doubles (gdb on @18054bf90 / @1804c3360's input, mw_engine.md
                                        10.bj; mw_cham_segs): the tip's segment none (a disk), the edge's cone, the cylinder to the flute's top meeting it
                                        (log "Sweeper: cone (botR=0.5, topR=5, distToTip=0, height=7.79" then "cylinder (r=5, distToTip=7.79,
                                        height=4.21)"); the contour kept for the shrink of the rapids' collision part (mw_gen_offset); the
                                        element's box its profile data */
            double sg[12]; int ns = mw_cham_segs(2.0 * tool->rmax, tool->mw_ctip, tool->mw_cang, 0.0, tool->mw_fl, sg, 3);
            if (ns <= 0 || mw_tool_walk(&(*w->tp), MW_EL_FLUTE, sg, ns, 1) <= 0) { mw_tool_free(&(*w->tp)); return; }
            mw_tool_elbox(&(*w->tp), (float)tool->rmax, 0.0f, fl);
        }
        else mw_tool_add_cylsw(&(*w->tp), MW_EL_FLUTE, 1, (float)tool->rmax, 0.0f, fl, 1, 1, 1);
        double y0 = tool->mw_fl + 1e-7, y1 = tool->mw_la; float zs = (float)(y0 < y1 ? y0 : y1), r = (float)fabs(tool->mw_sd * 0.5);
        float hs = (float)(y0 < y1 ? y1 : y0) - zs;
        if (r > 1e-6f && !mw_sw_tiny(hs, r, r)) mw_tool_add_cylsw(&(*w->tp), MW_EL_SHAFT, 1, r, zs, hs, 1, 1, 1);
        mw_tool_add_empty(&(*w->tp), MW_EL_ARBOR, (float)(tool->mw_ad * 0.5), la + (float)tool->mw_alen, (float)-tool->mw_alen, 1);
        goto traced;
    }
    /* a chamfer mill's flute shorter than its cone (mw_chamfer_oracle short): the cone's radius at the flute's top */
    int short_ch = kind == VF_MW_CHAMF && fl < (float)tool->mw_ch;
    float rf = short_ch ? (float)(tool->mw_ctip * 0.5 + (tool->rmax - tool->mw_ctip * 0.5) * (tool->mw_fl / tool->mw_ch)) : (float)tool->rmax;
    float rR = kind == VF_MW_CDRILL ? (float)(tool->mw_sd * 0.5) : (float)tool->rmax;   /* the center drill's: ArborDiameter / 2 (vf_tool) */
    if (kind == VF_MW_CDRILL) {   /* @180706e70's solids (vf_tool): the tip cone, the shoulder cone (the cylinders skipped / dropped) */
        const double *c = tool->mw_cd;
        mw_tool_add_cone(&(*w->tp), MW_EL_FLUTE, 1, 1e-5f, 0.0f, (float)(c[2] * 0.5), (float)c[0], 1);
        if (fabs(c[1] - 0.0) > 1e-12) mw_tool_add_cone(&(*w->tp), MW_EL_FLUTE, 0, (float)(c[2] * 0.5), (float)(c[3] - c[0]), rR, (float)c[1], 1);
    }
    else if (kind == VF_MW_DRILL) mw_tool_add_cone(&(*w->tp), MW_EL_FLUTE, 1, 1e-5f, 0.0f, (float)tool->rmax, (float)tool->mw_ch, 1);   /* @180707bd0 */
    else if (kind == VF_MW_CHAMF && short_ch) mw_tool_add_cone(&(*w->tp), MW_EL_FLUTE, 1, (float)tool->mw_ctip * 0.5f, 0.0f, rf, fl, 1);
    else if (kind == VF_MW_CHAMF) mw_tool_add_cone(&(*w->tp), MW_EL_FLUTE, 1, (float)tool->mw_ctip * 0.5f, 0.0f, (float)tool->rmax, (float)tool->mw_ch, 1);
    /* the cone flute's box: its profile data, the whole flute (gdb / oracle: a chamfer mill's flute below the stock with its cone
       under the stock's bottom still writes the nails its shaft lowered, mw_rapid_oracle chamf, mw_engine.md 10.au) */
    if (kind == VF_MW_DRILL || kind == VF_MW_CHAMF || kind == VF_MW_CDRILL) mw_tool_elbox(&(*w->tp), rR, 0.0f, fl);
    else if (kind == VF_MW_BULL) mw_tool_add_bull(&(*w->tp), MW_EL_FLUTE, (float)tool->rmax, (float)tool->mw_cr, 0.0f, fl, 0.0f, 1);
    else mw_tool_add(&(*w->tp), MW_EL_FLUTE, kind, (float)tool->rmax, 0.0f, fl, 0.0f, 1);
    if (kind == VF_MW_CHAMF && short_ch) {   /* the edge cone's rest, then the cylinder (no wider: skipped); the box its profile data */
        mw_tool_add_cone(&(*w->tp), MW_EL_SHAFT, 1, rf, fl, (float)tool->rmax, (float)tool->mw_ch - fl, 1);
        mw_tool_elbox(&(*w->tp), (float)(tool->mw_sd * 0.5), fl, la - fl);
    }
    else mw_tool_add(&(*w->tp), MW_EL_SHAFT, MW_FLAT, rR, fl, la - fl, (float)(tool->mw_sd * 0.5), 1);
    if (tool->mw_arb == 1) mw_tool_add(&(*w->tp), MW_EL_ARBOR, MW_FLAT, (float)(tool->mw_ad * 0.5), la, (float)tool->mw_alen, 0.0f, 1);
    if (tool->mw_arb == 2) {   /* the contour's solids (one intersector each), the element's box from its profile data */
        double x[8], y[8]; MwSolid sv[8]; float xm = 0.0f; int n = tool->mw_anp;
        for (int i = 0; i < n; i++) { x[i] = tool->mw_ap[2 * i]; y[i] = tool->mw_ap[2 * i + 1]; if (xm < (float)x[i]) xm = (float)x[i]; }
        int k = mw_profile_solids(x, y, n, tool->mw_la, sv, 8);
        for (int i = 0; i < k; i++) mw_el_solid(&(*w->tp), MW_EL_ARBOR, i == 0, &sv[i]);
        if (k > 0) mw_tool_elbox(&(*w->tp), xm, la + (float)y[0], (float)(y[n - 1] - y[0]));
    }
    /* the holder's cylinders (mw_engine.md 10.ai / 10.aj): removing material and collision-checked, shrunk by Mastercam's
       HolderCollisionTolerance 0 (SETF 107); its cut counts as a collision (VerificationResult bit 8), not as material removed */
    mw_holder_add(w, v, tool);
  traced:
    mw_tool_key(v, tool, w->tk); w->have_t = 1;
    if (mw_trace()) {
        if (kind == VF_MW_PROF) fprintf(mw_trace(), "ARBOR NONE\n");
        else if (tool->mw_arb == 1 || tool->mw_arb == 3) fprintf(mw_trace(), "ARBOR CYL %.9g %.9g\n", tool->mw_ad, tool->mw_alen);
        else if (tool->mw_arb == 2) {
            fprintf(mw_trace(), "ARBOR PTS %d", tool->mw_anp);
            for (int i = 0; i < 2 * tool->mw_anp; i++) fprintf(mw_trace(), " %.9g", tool->mw_ap[i]);
            fprintf(mw_trace(), "\n");
        } else fprintf(mw_trace(), "ARBOR NONE\n");
        if (mw_hold_on(v, tool)) {   /* the oracle's HOLDER (mwv_oracle.c make_holder) and Mastercam's HolderCollisionTolerance */
            fprintf(mw_trace(), "# holder record %d: %d solids\nHOLDER PTS %d", (int)tool->mw_hid, tool->mw_hold, tool->mw_hnp);
            for (int i = 0; i < 2 * tool->mw_hnp; i++) fprintf(mw_trace(), " %.9g", tool->mw_hrz[i]);
            fprintf(mw_trace(), " XF %d %.9g\n", tool->mw_hxf, tool->mw_hxl);
        }
        else fprintf(mw_trace(), "HOLDER NONE\n");   /* (the port's tool has none: not the last tool's in the replay) */
        /* the elements' mwvToolBehavior: removes material; collision-checked (the holder when mw_hold_on; the port's flute, shaft
           and arbor are not); the rapid report suppressed = !CollCheck (10.aj) */
        char beh[40]; snprintf(beh, sizeof beh, "10%d000 10%d000 10%d000 1%d%d010", !(v->check & VFE_FLUTE), !(v->check & VFE_SHOULDER),
                               !(v->check & VFE_SHANK), mw_hold_on(v, tool) ? 1 : 0, !(v->check & VFE_HOLDER));
        if (kind == VF_MW_PROF) {   /* the oracle's make_tool_profile (@18083ef80 / @18083daa0 with the settings value x) */
            fprintf(mw_trace(), "BEHAV %s\nTOOLPROF %.17g %.17g %.17g %.17g %d", beh, tool->mw_fl, tool->mw_plen, tool->mw_tpl, mw_prof_x(v), tool->mw_pn);
            for (int i = 0; i < 4 * tool->mw_pn; i++) fprintf(mw_trace(), " %.17g", tool->mw_pseg[i]);
            fprintf(mw_trace(), "\n");
        }
        else if (kind == VF_MW_TAP)
            fprintf(mw_trace(), "BEHAV %s\nTOOLTAP %.17g %.17g %.17g %.17g %d %.17g 0\n", beh, 2 * tool->rmax, tool->mw_la, tool->mw_fl, tool->mw_cr, tool->mw_cr != 0.0, tool->mw_cang);
        else if (kind == VF_MW_CDRILL)
            fprintf(mw_trace(), "BEHAV %s\nTOOLCD %.17g %.17g %.17g %.17g %.17g %.17g %.17g\n", beh, tool->mw_sd, tool->mw_la, tool->mw_fl,
                    tool->mw_cang, tool->mw_csha, tool->mw_cd[2], tool->mw_cd[3]);
        else if (kind == VF_MW_DRILL)
            fprintf(mw_trace(), "BEHAV %s\nTOOLDR %.17g %.17g %.17g %.17g\n", beh, 2 * tool->rmax, tool->mw_la, tool->mw_fl, tool->mw_cang);
        else if (kind == VF_MW_CHAMF)
            fprintf(mw_trace(), "BEHAV %s\nTOOLCH %.17g %.17g %.17g 0 %.17g %.17g 0\n", beh, tool->mw_ctip, tool->mw_la,
                    tool->mw_fl, tool->mw_cang, 2 * tool->rmax);
        else if (kind == VF_MW_BULL)
            fprintf(mw_trace(), "BEHAV %s\nTOOLSB %.17g %.17g %.17g %.17g %.17g %.17g\n", beh, 2 * tool->rmax, tool->mw_la, tool->mw_fl, tool->mw_sd,
                    tool->mw_fl + 1e-7, tool->mw_cr);
        else fprintf(mw_trace(), "BEHAV %s\nTOOLS %s %.17g %.17g %.17g %.17g %.17g\n", beh, kind == MW_BALL ? "BALL" : "END", 2 * tool->rmax,
                tool->mw_la, tool->mw_fl, tool->mw_sd, tool->mw_fl + 1e-7);   /* doubles, as machsim gets them (the float 15 of 15.0000001 throws 0x88b) */
        if (mw_hold_on(v, tool)) fprintf(mw_trace(), "SETF 107 0\n");
    }
}
/* why the last move stayed out of the port (the trace's "# ours" lines; tests) */
static const char *mw_why = "";
static int mw_no(const char *why) { mw_why = why; return -1; }
static int mw_try(VF *v, VfTool *tool, const NcMotion *m, const NcFrame *fr, int tilted, int np, int rapid) {
    int arc = m->kind == NCM_CW || m->kind == NCM_CCW;
    /* the general intersectors (mw_arb 3) cut the flat end mill's real shaft (its own diameter, narrower than the flute too): our
     * engine's outline test (simple) is not needed there; a ball / chamfer mill's profile walk (arcs, cones) and the holder with
     * them are not ported */
    int gen = tool->mw_arb == 3;
    /* a tool our outline code (tp_build = TlAssemblyItem::GetProfile) refuses (approx: e.g. ArborDiameter 0 with no arbor, code 5)
     * still goes through the port: machsim's conversion @1808357b0 builds the end / ball / chamfer mill and the drill from the op
     * tool's fields (cases 3, 10, 11, 12); only the profile's tools (0x17 / 0x18 -> @18083d350) take GetProfile. So does an outline
     * with an undercut on a straight shank (mw_fields: the neck / taper values reach the engine only through shank types 1 / 2,
     * @18084a820; RESTMATERIAL.mcam's 0.75 end mill, NeckDiameter 0.75) */
    if (!mw_engine_enabled() || tilted || np || (m->kind != NCM_LINE && m->kind != NCM_RAPID && !arc) || (!tool->simple && !gen && !(tool->mw_narrow && tool->mw_kind == MW_FLAT) && !tool->mw_fields && tool->mw_kind != VF_MW_PROF) || (tool->approx && tool->mw_kind == VF_MW_PROF)) return mw_no(!mw_engine_enabled() ? "off" : tilted ? "tilted" : np ? "parts" : tool->approx ? "approx" : (m->kind != NCM_LINE && m->kind != NCM_RAPID && !arc) ? "kind" : "outline");
    if (tool->mw_kind != MW_FLAT && tool->mw_kind != MW_BALL && tool->mw_kind != VF_MW_CHAMF && tool->mw_kind != VF_MW_DRILL && tool->mw_kind != VF_MW_PROF && tool->mw_kind != VF_MW_BULL && tool->mw_kind != VF_MW_CDRILL && tool->mw_kind != VF_MW_TAP) return mw_no("tooltype");
    if (tool->mw_kind == VF_MW_TAP) {   /* the general intersectors' tap: an arbor cylinder (of any length) or none; no holder (not compared) */
        if (mw_hold_on(v, tool) && tool->mw_hold > 16) return mw_no("tap holder");
        if (tool->mw_arb != 0 && tool->mw_arb != 1 && tool->mw_arb != 3) return mw_no("arbor");
        gen = 0; goto prof_ok;
    }
    if (tool->mw_kind == VF_MW_PROF) {   /* the profile's tool, with the op's holder when it is checked (mw_holder_add) */
        if (mw_tool_add_profile(NULL, tool->mw_pseg, tool->mw_pn, tool->mw_fl, tool->mw_plen, tool->mw_tpl, mw_prof_x(v), mw_hold_on(v, tool) && tool->mw_hold > 0, NULL) <= 0) return mw_no("profile");
        gen = 0; goto prof_ok;
    }
    if (gen && ((tool->mw_kind != MW_FLAT && tool->mw_kind != VF_MW_CHAMF) || mw_hold_on(v, tool))) return mw_no("general");
    if (gen && tool->mw_kind == VF_MW_CHAMF && tool->mw_fl < tool->mw_ch) return mw_no("general chamfer");   /* the general walker's short chamfer: not compared */
    if (tool->mw_arb < 0 || !(tool->mw_la >= tool->mw_fl)) return mw_no("arbor");   /* an arbor the port has not got (or not known): our engine */
    if (!(tool->mw_sd > 1e-12)) return mw_no("shoulder 0");   /* @180435e40 fails a shoulder diameter <= 1e-12 (error 0x889): what the conversion does then is not decoded */
  prof_ok:
    if (!v->mw) {
        /* a mesh stock (SetMesh, @1805a7690's rasterizer, mw_field_from_mesh): an STL file's triangles are Mastercam's own (MW-9,
           the user: on for STL stock), and so is machsim's cylinder mesh (vfo_cyl_stock); a solid's OCCT mesh at Mastercam's
           tolerances too (MW-SOLID: an approved approximation, vfo_solid_stock_tris); the rest only with MCAM_MW_MESH_STOCK=1 (tests).
           The nails no triangle covers stay empty (-2^31) as the engine's; the status line's removed volume skips them (vf_volume_removed) */
        static int mesh_on = -1;
        if (mesh_on < 0) { const char *e = getenv("MCAM_MW_MESH_STOCK"); mesh_on = e && *e == '1'; }
        int mesh = (mesh_on || v->mw_mesh_mc) && v->mw_mesh && v->mw_mesh_nt > 0;
        if (!mesh && fabs(v->vol0 - (double)v->nx * v->ny * (v->ztop - v->zbot)) > 1e-9 * fabs(v->vol0) + 1e-12) return mw_no("stock");   /* a box stock */
        VfMw *w = calloc(1, sizeof *w);
        float box[6] = { (float)v->xmin, (float)v->ymin, (float)v->zbot, (float)v->xmax, (float)v->ymax, (float)v->ztop };
        int32_t *ti = NULL;
        if (mesh) {   /* the mesh's box (@180601350) is the field's; the points as they are, three to a triangle */
            box[0] = box[1] = box[2] = 3e+38f; box[3] = box[4] = box[5] = -3e+38f;
            for (size_t k = 0; k < (size_t)v->mw_mesh_nt * 3; k++)
                for (int c = 0; c < 3; c++) { float q = v->mw_mesh[3 * k + c]; if (q < box[c]) box[c] = q; if (q > box[3 + c]) box[3 + c] = q; }
            if (!(ti = malloc((size_t)v->mw_mesh_nt * 3 * sizeof *ti))) { free(w); return -1; }
            for (int k = 0; k < v->mw_mesh_nt * 3; k++) ti[k] = k;
        }
        float prec = mw_precision(box, v->mw_prec_index >= 0 && v->mw_prec_index < 10 ? v->mw_prec_index : MW_PRECISION_INDEX, v->mw_prec_factor > 0 ? v->mw_prec_factor : MW_PRECISION_FACTOR);
        if (!w || (mesh ? mw_field_from_mesh(&w->f, v->mw_mesh, (size_t)v->mw_mesh_nt * 3, ti, (size_t)v->mw_mesh_nt, prec) : mw_field_init(&w->f, box, prec))) { free(ti); free(w); return -1; }
        free(ti);
        w->f.stamp_all = vf_mw_stamp_all; w->f.stamp_u = w;   /* SmoothAnimation's change: every tool's pending (mw_field_smooth) */
        if (!mesh) mw_field_add_cube(&w->f);
        w->vol0 = mw_field_volume(&w->f);
        w->mesh = mesh; if (mesh) w->vol0c = mw_field_volume_covered(&w->f);
        v->mw = w;
        if (mw_trace() && !mesh) fprintf(mw_trace(), "DATAMODEL 1\nPRECISION %.9g\nCUBE %.9g %.9g %.9g %.9g %.9g %.9g\n", (double)w->f.prec,
                                box[0], box[1], box[2], box[3], box[4], box[5]);
        if (mw_trace() && mesh) {   /* the mesh as an ASCII STL next to the trace (the oracle's STL command) */
            static int nst; char sp[1100]; snprintf(sp, sizeof sp, "%.1000s.stock%d.stl", getenv("MCAM_MW_TRACE"), nst++);
            FILE *sf = fopen(sp, "w");
            if (sf) {
                fprintf(sf, "solid s\n");
                for (int k = 0; k < v->mw_mesh_nt; k++) {
                    const float *q = v->mw_mesh + 9 * k;
                    fprintf(sf, " facet normal 0 0 0\n  outer loop\n");
                    for (int c = 0; c < 3; c++) fprintf(sf, "   vertex %.9g %.9g %.9g\n", q[3 * c], q[3 * c + 1], q[3 * c + 2]);
                    fprintf(sf, "  endloop\n endfacet\n");
                }
                fprintf(sf, "endsolid s\n"); fclose(sf);
            }
            fprintf(mw_trace(), "DATAMODEL 1\nPRECISION %.9g\nSTL %s\n", (double)w->f.prec, sp);
        }
        if (mw_trace() && v->mw_ctol > 0.0f) fprintf(mw_trace(), "SETF 99 %.9g\n", (double)v->mw_ctol);
    }
    VfMw *w = v->mw;
    float tk[MW_TK]; mw_tool_key(v, tool, tk);
    if (!w->have_t || memcmp(tk, w->tk, sizeof tk)) {   /* another tool: new intersectors; the old ones kept with what is pending (VfMw.old) */
        if (w->have_t) {
            MwTool **o = realloc(w->old, (size_t)(w->nold + 1) * sizeof *o);
            if (o) { w->old = o; w->old[w->nold++] = w->tp; } else { mw_tool_free(w->tp); free(w->tp); }
            w->tp = NULL; w->have_t = 0;
        }
        if (!w->tp && !(w->tp = calloc(1, sizeof *w->tp))) return -1;
        mw_tool_make(w, v, tool);
        if (!w->have_t) return mw_no("tool");   /* (a tap's flute contour of more chords than the port keeps, mw_tap_segs / MW_MAXSW) */
    }
    double Rm = fmax(tool->rmax, tool->mw_arb == 1 ? tool->mw_ad * 0.5 : 0.0);
    for (int i = 0; tool->mw_arb == 2 && i < tool->mw_anp; i++) Rm = fmax(Rm, tool->mw_ap[2 * i]);
    if (gen || tool->mw_kind == VF_MW_CDRILL) Rm = fmax(Rm, fabs(tool->mw_sd * 0.5));   /* (the center drill's radius: ArborDiameter / 2) */   /* the shaft's own radius (the columns read back: + 2 cells below) */
    double p0[3], p1[3]; nc_motion_point(m, 0, p0); nc_motion_point(m, 1, p1); fr_w(fr, p0); fr_w(fr, p1);
    float s[3] = { (float)p0[0], (float)p0[1], (float)p0[2] }, e[3] = { (float)p1[0], (float)p1[1], (float)p1[2] };
    /* rapid mode (Mastercam's SetRapidMode per move from IsRapidMove, slot 150; mw_cut.c rapid_el, mw_engine.md 10.au) with the
     * tolerances UpdateParameters sets (CollisionTolerance slot 99: the four elements and the split length; the holder's 107) and the
     * rapid reports suppressed where the element is not collision-checked (mwvToolBehavior +2 = !CollCheck, 10.aj). The general
     * intersectors' shrunk solids are not ported: their rapids stay ours (mw_tool_linear -1). */
    {
        MwTool *t = w->tp;
        if (v->mw_ctol > 0.0f) mw_tool_set_tol(t, 0, v->mw_ctol);   /* (0: the engine's defaults from the stock box, mw_tool_init) */
        if (mw_hold_on(v, tool)) mw_tool_set_tol(t, MW_EL_HOLDER, 0.0f);   /* (the checked holder's feed solid: mw_tool_make, 0) */
        for (int k = 1; k <= 4; k++) t->rsup[k] = !(v->check & (1 << (k - 1)));
        int rp = m->feed < 0;
        if (mw_trace() && rp != w->rapid_tr) fprintf(mw_trace(), "RAPID %d\n", rp);
        w->rapid_tr = rp; mw_tool_rapid(t, rp);
    }
    /* (the oracle's x_deep_c / arbor_c shrink of 0.006 is the element's own collision tolerance, the engine's default (GETF 104,
       mw_engine.md 10.au); the checked holder here has Mastercam's HolderCollisionTolerance 0: no shrink on a line) */
    int rc_el[5];
    MwMoveIds ids = { 0, 1, 1, 0, v->key, v->key };   /* the port numbers the move; the operation / tool for the scheme: the key (vf_mesh) */
    double R = Rm + 2 * v->cell, xa = fmin(p0[0], p1[0]) - R, xb = fmax(p0[0], p1[0]) + R, ya = fmin(p0[1], p1[1]) - R, yb = fmax(p0[1], p1[1]) + R;
    if (arc) {
        /* Mastercam sends an arc as BufferedCircularSweepCut(start, centre, normal, sweep in degrees, height change, radius change)
         * (mwsimstreammanager VerificationHelper.Cut l.1187, EnrichedMove.GetArcDataForVerification); the engine port cuts it
         * as its chords (mw_tool_arc). OURS until the ArcData's source is decoded: the normal is the arc plane's (u x v of
         * nc_motion_point's plane), the sweep its signed one (positive = counter-clockwise about that normal), the height change
         * the move's rise along the normal, the radius change 0 (the oracle cuts CW as -sweep about +n and +sweep about -n alike). */
        int u = m->plane == 1 ? 1 : 0, vv = m->plane == 0 ? 1 : 2, ww = 3 - u - vv;
        double nl[3] = { 0, 0, 0 }, cl[3] = { m->c[0], m->c[1], m->c[2] }, nw[3], cw[3];
        nl[ww] = m->plane == 2 ? -1 : 1;
        cl[ww] = m->a[ww];
        double dh = (m->b[ww] - m->a[ww]) * nl[ww];
        for (int k = 0; k < 3; k++) nw[k] = fr ? fr->m[k] * nl[0] + fr->m[3 + k] * nl[1] + fr->m[6 + k] * nl[2] : nl[k];
        memcpy(cw, cl, sizeof cw); fr_w(fr, cw);
        float c3[3] = { (float)cw[0], (float)cw[1], (float)cw[2] }, n3[3] = { (float)nw[0], (float)nw[1], (float)nw[2] };
        if (mw_trace()) fprintf(mw_trace(), "ARC %.9g %.9g %.9g %.9g %.9g %.9g %.9g %.9g %.9g %.9g %.9g 0\n", s[0], s[1], s[2], c3[0], c3[1], c3[2], n3[0], n3[1], n3[2],
                                (double)(float)(m->sweep * (180.0 / 3.14159265358979323846)), (double)(float)dh);
        if (mw_tool_arc(&(*w->tp), s, c3, n3, (float)(m->sweep * (180.0 / 3.14159265358979323846)), (float)dh, 0.0f, ids, rc_el) < 0) return mw_no("arc engine");
        double rr = m->r + R;
        xa = fmin(xa, cw[0] - rr); xb = fmax(xb, cw[0] + rr); ya = fmin(ya, cw[1] - rr); yb = fmax(yb, cw[1] + rr);
    } else {
        if (mw_trace()) fprintf(mw_trace(), "CUT %.9g %.9g %.9g %.9g %.9g %.9g\n", s[0], s[1], s[2], e[0], e[1], e[2]);
        if (mw_tool_linear(&(*w->tp), s, e, ids, rc_el) < 0) return mw_no("line engine");
    }
    /* the columns over the move (and the previous moves' end disks, stamped now if they were pending) */
    int i0 = (int)floor((xa - v->x0) / v->cell), i1 = (int)ceil((xb - v->x0) / v->cell), j0 = (int)floor((ya - v->y0) / v->cell), j1 = (int)ceil((yb - v->y0) / v->cell);
    if (i0 < 0) i0 = 0; if (j0 < 0) j0 = 0; if (i1 > v->nx - 1) i1 = v->nx - 1; if (j1 > v->ny - 1) j1 = v->ny - 1;
    const MwField *f = &w->f; int cut = 0, key = v->key;
    if (rapid) v->key = v->hitkey;                       /* as below: a rapid that cuts does so in the collision colour */
    for (int j = j0; j <= j1; j++) for (int i = i0; i <= i1; i++) {
        double cx = v->x0 + (i + 0.5) * v->cell, cy = v->y0 + (j + 0.5) * v->cell;
        int ix = (int)floor((cx - f->x0) / f->dx + 0.5), iy = (int)floor((cy - f->y0) / f->dy + 0.5);
        if (ix < 0 || iy < 0 || ix >= f->nx || iy >= f->ny) continue;
        cut |= mw_lower(v, (size_t)j * v->nx + i, f->nails[(size_t)iy * f->nx + ix].h);
    }
    MwPeek q = { v, 0 };
    mw_tool_peek(&(*w->tp), mw_peek_fn, &q);
    cut |= q.cut;
    v->key = key;
    /* the checked elements that met the stock: GetVerificationResult (slot 132; 1 << (type - 1): flute, shaft, arbor, holder = the
       VFE_* bits), what Mastercam's Collision Report shows for the move (VerificationHelper_CollisionReported, 10.aj) */
    v->hit |= (*w->tp).coll & (VFE_FLUTE | VFE_SHOULDER | VFE_SHANK | VFE_HOLDER);
    if (cut && m->feed < 0) vf_warn(v, p1[0], p1[1], p1[2]);   /* (the rapid-collision warnings' positions: ours) */
    return cut;
}

static int vf_cut1(VF *v, VfTool *tool, const NcMotion *m, const NcFrame *fr) {
    if (m->kind == NCM_TOOL) return 0;
    if (m->has_ax) return 0;                             /* a stored 5-axis move: the caller leaves such operations out (cui_verify.c) */
    const VfStamp *st = NULL, *full[3], *thin[3]; int np = 0, bit[3], key = v->key, rapid = m->feed < 0 && (v->check & VFE_FLUTE);
    double a[3] = { 0, 0, 1 }; int tilted = fr && !(fr->m[8] > 1 - 1e-12);
    if (tilted) memcpy(a, fr->m + 6, sizeof a);
    /* the shoulder / shank are checked: the cutting length cuts alone and what they run into is still there to be found. Their
       collision check is one cell thinner than they are (ours: the grid's own error must not raise one); what a shank that is
       not colliding would rub off is left standing. Not checked: they only count where they are thicker than the cutter. */
    int slow = v->check & tool->parts & (VFE_SHOULDER | VFE_SHANK);
    for (int k = 0; k < 3; k++) {
        int b = VFE_SHOULDER << k;
        if (!(tool->parts & b) || !((v->check & b) || slow || tool->part[k].rmax > tool->rmax * (1 + 1e-9))) continue;
        bit[np] = b; full[np] = stamp_for(v, tool, a, ST_PART + k);
        thin[np] = !(v->check & b) ? NULL : k == 2 ? full[np] : stamp_for(v, tool, a, ST_THIN + k); np++;
    }
    if (tilted) st = stamp_for(v, tool, a, slow ? ST_FLUTE : ST_TOOL);
    v->hit = 0;
    int cut = 0;
    if (v->mw || mw_engine_enabled()) {
        /* a move whose stamped parts (shoulder / shank / holder) stay above the stock's top all the way cuts and collides with the
           cutter alone in both engines (the parts start above the tip: VfPart heights; ModuleWorks' shaft cone starts at the flute
           length, mw_engine.md 10.aa), so it may go through the port; the others still go through our engine below */
        int npl = np;
        if (np && !tilted && m->kind != NCM_DRILL) {
            double q0[3], q1[3]; nc_motion_point(m, 0, q0); nc_motion_point(m, 1, q1); fr_w(fr, q0); fr_w(fr, q1);
            double zlo = fmin(q0[2], q1[2]); npl = 0;
            for (int k = 0; k < np; k++) {
                /* the shoulder as Mastercam sends it cuts as the flute does: the shaft starts at GetCuttingDepth + 1e-7 (machsim
                   @180435e40, 10.ab), and the engine then makes it a cylinder of the flute's diameter above the flute ("3x-Non
                   CuttingEdge Cylinder diameter :10 DistToTip:5", oracle, metric and inch; the cut is the flute's alone, mw_engine.md
                   10.ag). Collision-checked (not Mastercam's default), it is shrunk by the collision tolerance and checked: not ported. */
                if (bit[k] == VFE_SHOULDER && !(v->check & VFE_SHOULDER)) continue;
                /* the shank not collision-checked (Mastercam's default) is the arbor Mastercam sends (vf_tool mw_arb: a cylinder of the
                   ArborDiameter, or none), cut by the port's arbor element (mw_engine.md 10.ah); an arbor of cones, or one checked
                   (not ported: collision checking), keeps the move in our engine */
                if (bit[k] == VFE_SHANK && !(v->check & VFE_SHANK) && tool->mw_arb >= 0) continue;
                /* the op's holder record built through the port (vf_tool_holder, mw_hold_on) */
                if (bit[k] == VFE_HOLDER && mw_hold_on(v, tool)) continue;
                const VfPart *pp = &tool->part[bit[k] == VFE_SHOULDER ? 0 : bit[k] == VFE_SHANK ? 1 : 2];
                double hb = INFINITY; for (int i = 0; i < pp->np; i++) hb = fmin(hb, pp->h[i]);
                if (!(zlo + hb >= v->ztop)) npl++;
            }
        }
        int r = mw_try(v, tool, m, fr, tilted, npl, rapid); if (r >= 0) return r;
        if (mw_trace()) {   /* the tool of the moves below (tests, ours): what keeps them out of the port */
            static const VfTool *last; static double lk[4];
            double k4[4] = { tool->rmax, tool->mw_fl, tool->mw_la, tool->mw_sd };
            if (last != tool || memcmp(lk, k4, sizeof k4)) { last = tool; memcpy(lk, k4, sizeof k4);
                fprintf(mw_trace(), "# tool (ours): kind %d dia %.9g flute %.9g la %.9g sd %.9g arb %d alen %.9g simple %d approx %d (tp %d sl %.9g oal %.9g tpl %.9g ad %.9g type %d) hold %d narrow %d neck %g taper %g\n", tool->mw_kind,
                        2 * tool->rmax, tool->mw_fl, tool->mw_la, tool->mw_sd, tool->mw_arb, tool->mw_alen, tool->simple, tool->approx, tool->tp_err, tool->mw_sl, tool->mw_oal, tool->mw_tpl, tool->mw_ad, tool->type, mw_hold_on(v, tool), tool->mw_narrow, tool->mw_ndia, tool->mw_tlen); }
        }
        if (mw_trace()) { double q0[3], q1[3]; nc_motion_point(m, 0, q0); nc_motion_point(m, 1, q1); fr_w(fr, q0); fr_w(fr, q1);
                          fprintf(mw_trace(), "# ours (%s) kind %d np %d npl %d: %.6g %.6g %.6g -> %.6g %.6g %.6g\n", r == -2 ? "" : mw_why, m->kind, np, npl, q0[0], q0[1], q0[2], q1[0], q1[1], q1[2]); }
    }
    if (m->kind == NCM_DRILL && !st && tool->simple && !np) {   /* R plane -> depth (the pecks don't change the geometry) */
        double p[3] = { m->b[0], m->b[1], m->b[2] }; fr_w(fr, p);
        cut = cut_at(v, tool, p[0], p[1], p[2], INFINITY);
        if (cut && m->feed < 0) vf_warn(v, p[0], p[1], p[2]);
        if (cut) v->mw_ours = 1;
        return cut;
    }
    double t1 = m->kind == NCM_DRILL ? 0.5 : 1;          /* nc_motion_point: a drill goes down in the first half */
    double p0[3], p1[3]; nc_motion_point(m, 0, p0); nc_motion_point(m, t1, p1);
    double L = hypot(p1[0] - p0[0], hypot(p1[1] - p0[1], p1[2] - p0[2]));
    if (m->kind == NCM_CW || m->kind == NCM_CCW) L = fmax(L, fabs(m->sweep) * m->r);   /* an arc: its length (a full circle's chord is 0) */
    int steps = (int)(L / (v->cell * 0.5)) + 1;
    if (steps > 200000) steps = 200000;                  /* safety cap (ours) */
    for (int s = 1; s <= steps; s++) {
        double p[3]; nc_motion_point(m, t1 * s / steps, p); fr_w(fr, p);
        if (rapid) v->key = v->hitkey;
        if (st ? cut_stamp(v, st, p) : cut_at(v, tool, p[0], p[1], p[2], slow ? tool->fl : INFINITY)) {
            cut = 1;
            if (m->feed < 0) { vf_warn(v, p[0], p[1], p[2]); if (rapid) v->hit |= VFE_FLUTE; }
        }
        for (int k = 0; k < np; k++) {
            if (thin[k]) {                                   /* checked: a collision cuts, in the collision's colour */
                if (!stamp_hits(v, thin[k], p)) continue;
                v->hit |= bit[k]; v->key = v->hitkey;
            } else { v->key = key; if (!stamp_hits(v, full[k], p)) continue; }
            cut_stamp(v, full[k], p); cut = 1;
        }
        v->key = key;
    }
    if (cut) v->mw_ours = 1;
    return cut;
}

/* A drill cycle (NCI 81 / 100) as Mastercam's Verify sends it (mcverify.dll): the record's handler in the move loop FUN_18001b6f0 (gcode
 * 0x51 / 0x64, not the Mori APT log of mode 7) sets +0x5c0 = the initial point z (+0x98), +0x5c8 = the R plane, +0x5d0 = initial - R (NCI
 * +0x68 - +0x70; 100: +0x38 - +0x40) and the pecks +0x5d8 / +0x5e0 / +0x5e8 = |+0x48| / |+0x50| / |+0x60|; for a 3-axis drill op
 * (type 2: not 4 / 0x6c / 0x9a, FUN_180019d50; not 0x1c) it expands it in FUN_18000e1b0 into moves it queues (0x80-byte records,
 * +0x7d = the rapid flag) and sends as lines (FUN_18000eaf0 -> FUN_18001aac0 -> the listener):
 *   a rapid from the last point to (x, y, initial) (+ a rapid of no length there), a rapid to R = that point + unit(hole - it) x
 *   (initial - R) (FUN_18000ec70), the feed to the hole (FUN_18000d780: cycles 0, 3 .. 7 one feed; 1 / 2 pecks), and back to (x, y,
 *   initial): a rapid, a feed for cycles 3, 4 and 7 (FUN_18000f230: (cycle - 3) & 0xfffa == 0 and cycle != 8).
 * The feed (FUN_18000d780, the cycle op +0x11c0): cycles 0, 3 .. 7 zero the pecks (+0x5d8 / +0x5e0), cycle 1 sets the further pecks
 * to the first (+0x5e0 = +0x5d8) and the retract +0x5e8 to 0, others (2, chip break) keep them; no first or further peck: one feed to
 * the hole. Else, from P = R with the distance left D = |hole - R|, each peck i (the first +0x5d8, then +0x5e0): for cycle 1 a rapid
 * to R (from the depth reached; of no length the first time) and the feed from R to R + unit(hole - R) x (|R - P| + peck), or to the
 * hole when the peck > D; P = that point, D = |hole - P| (0 below nc_tol, the end). Cycle 2 (chip break) from the second peck on, with
 * the retract +0x5e8 > 0: a rapid back by it, then the feed by retract + peck (NcMotion peck2 / cb_retract = NCI 81 +0x50 / +0x60,
 * mw_engine.md 10.au). A stored op's NCI 81 / 100 comes as NCM_DRILL with its 81's cycle values (nc_post.c, 55145850): the same
 * expansion (BLOCK.mcam op 5: cycle 1, pecks 0.1, mw_engine.md 10.az). */
static int mw_drill_cycle(VF *v, VfTool *tool, const NcMotion *m, const NcFrame *fr) {
    double B[3] = { m->b[0], m->b[1], m->b[2] }, S[3] = { m->b[0], m->b[1], m->init }, R[3], d[3], L = 0;
    for (int k = 0; k < 3; k++) { d[k] = B[k] - S[k]; L += d[k] * d[k]; }
    L = sqrt(L);
    double rd = m->init - m->rplane;
    for (int k = 0; k < 3; k++) R[k] = S[k] + (L == 0 ? 0 : d[k] / L) * rd;
    /* FUN_18000d780: cycle 1 +0x5e0 = +0x5d8, +0x5e8 = 0; cycle 2 (chip break) keeps the record's three (|+0x48| / |+0x50| / |+0x60|,
       NcMotion peck / peck2 / cb_retract); a zero first or further peck: one feed */
    double pk1 = fabs(m->peck), pk2 = m->cyc == 1 ? pk1 : fabs(m->peck2), cbr = m->cyc == 2 ? fabs(m->cb_retract) : 0;
    int npk = (m->cyc == 1 || m->cyc == 2) && pk1 != 0 && pk2 != 0 ? (int)fmin(10000, ceil(L / fmin(pk1, pk2)) + 2) : 0;
    NcMotion *q = malloc((5 + 2 * npk) * sizeof *q); int nq = 0;
    if (!q) return 0;
    if (v->mw_have_last) {   /* the last point, back in this motion's plane (world = m^T p + o) */
        double w[3] = { v->mw_last[0], v->mw_last[1], v->mw_last[2] }, p[3];
        if (fr) for (int c = 0; c < 3; c++) p[c] = fr->m[3 * c] * (w[0] - fr->o[0]) + fr->m[3 * c + 1] * (w[1] - fr->o[1]) + fr->m[3 * c + 2] * (w[2] - fr->o[2]);
        else memcpy(p, w, sizeof p);
        q[nq] = *m; q[nq].kind = NCM_RAPID; q[nq].feed = -1; memcpy(q[nq].a, p, sizeof p); memcpy(q[nq].b, S, sizeof S); nq++;
    }
    q[nq] = *m; q[nq].kind = NCM_RAPID; q[nq].feed = -1; memcpy(q[nq].a, S, sizeof S); memcpy(q[nq].b, S, sizeof S); nq++;
    q[nq] = *m; q[nq].kind = NCM_RAPID; q[nq].feed = -1; memcpy(q[nq].a, S, sizeof S); memcpy(q[nq].b, R, sizeof R); nq++;
    if (!npk) { q[nq] = *m; q[nq].kind = NCM_LINE; memcpy(q[nq].a, R, sizeof R); memcpy(q[nq].b, B, sizeof B); nq++; }
    else {   /* cycles 1 / 2 (FUN_18000d780; the pecks +0x5d8 / +0x5e0 / +0x5e8 from FUN_18001b6f0 @18002128f). Each peck: for cycle 1,
                and for cycle 2 from the second peck when the retract c > 0, a rapid back: to Q = P - unit(hole - P) x +0x5e8, cycle 1
                then on to R with c = |R - Q|; then the feed from there by c + peck along unit(hole - P) (or to the hole when peck
                > the distance left), c = +0x5e8 after it */
        double P[3] = { R[0], R[1], R[2] }, D = 0, c = 0;
        for (int k = 0; k < 3; k++) D += (B[k] - P[k]) * (B[k] - P[k]);
        D = sqrt(D);
        for (int i = 0; D > 0 && i < npk; i++) {
            double pk = i > 0 ? pk2 : pk1, u[3], n = 0, N[3];
            for (int k = 0; k < 3; k++) { u[k] = B[k] - P[k]; n += u[k] * u[k]; }
            n = sqrt(n);
            for (int k = 0; k < 3; k++) u[k] = n == 0 ? 0 : u[k] / n;
            if (m->cyc == 1 || (i > 0 && c > 0)) {
                double Q[3];
                for (int k = 0; k < 3; k++) Q[k] = P[k] + -cbr * u[k];
                if (m->cyc == 1) { c = 0; for (int k = 0; k < 3; k++) c += (R[k] - Q[k]) * (R[k] - Q[k]); c = sqrt(c); memcpy(Q, R, sizeof Q); }
                q[nq] = *m; q[nq].kind = NCM_RAPID; q[nq].feed = -1; memcpy(q[nq].a, P, sizeof P); memcpy(q[nq].b, Q, sizeof Q); nq++;
                memcpy(P, Q, sizeof P);
            }
            if (pk <= D) {
                n = 0; for (int k = 0; k < 3; k++) { u[k] = B[k] - P[k]; n += u[k] * u[k]; }
                n = sqrt(n);
                for (int k = 0; k < 3; k++) N[k] = P[k] + (c + pk) * (n == 0 ? 0 : u[k] / n);
                c = cbr;
            } else memcpy(N, B, sizeof N);
            q[nq] = *m; q[nq].kind = NCM_LINE; memcpy(q[nq].a, P, sizeof P); memcpy(q[nq].b, N, sizeof N); nq++;
            memcpy(P, N, sizeof P); D = 0;
            for (int k = 0; k < 3; k++) D += (B[k] - P[k]) * (B[k] - P[k]);
            D = sqrt(D);
            if (D < v->nc_tol) D = 0;
        }
        memcpy(B, P, sizeof B);
    }
    int fd = m->cyc == 3 || m->cyc == 4 || m->cyc == 7;   /* Tap, Bore #1, Misc #2 (nc_post.c CYC_*) */
    q[nq] = *m; q[nq].kind = fd ? NCM_LINE : NCM_RAPID; if (!fd) q[nq].feed = -1; memcpy(q[nq].a, B, sizeof B); memcpy(q[nq].b, S, sizeof S); nq++;
    int cut = 0, hit = 0;
    for (int i = 0; i < nq; i++) { q[i].len = 0; cut |= vf_cut1(v, tool, &q[i], fr); hit |= v->hit; }
    v->hit = hit; free(q);
    double w[3] = { S[0], S[1], S[2] }; fr_w(fr, w); memcpy(v->mw_last, w, sizeof w); v->mw_have_last = 1;
    return cut;
}
int vf_cut(VF *v, VfTool *tool, const NcMotion *m, const NcFrame *fr) {
    if (m->kind == NCM_TOOL || m->has_ax) return vf_cut1(v, tool, m, fr);
    /* pecks (cycles 1 / 2) need the nc_tol: without it the drill motion as before */
    if (m->kind == NCM_DRILL && (v->mw || mw_engine_enabled()) && isfinite(m->init) && !((m->cyc == 1 || m->cyc == 2) && m->peck != 0 && !(v->nc_tol > 0)))
        return mw_drill_cycle(v, tool, m, fr);
    int r = vf_cut1(v, tool, m, fr);
    double e[3]; nc_motion_point(m, m->kind == NCM_DRILL ? 0.0 : 1.0, e); fr_w(fr, e);
    memcpy(v->mw_last, e, sizeof e); v->mw_have_last = 1;
    return r;
}

typedef struct { MwField *f; struct { size_t k; float h; } *s; int n, cap; } MwVolPeek;
static void mw_vol_peek_fn(void *u, int ix, int iy, float h) {
    MwVolPeek *q = u; size_t k = (size_t)iy * q->f->nx + ix;
    if (q->n == q->cap) { int c = q->cap ? 2 * q->cap : 256; void *p = realloc(q->s, (size_t)c * sizeof *q->s); if (!p) return; q->s = p; q->cap = c; }
    q->s[q->n].k = k; q->s[q->n].h = h; q->n++;   /* (the nails are put back after the callbacks: applied after mw_tool_peek) */
}
int vf_stock_mesh_field(const VF *v) { return v && v->mw && !v->mw_ours && v->mw->mesh; }
double vf_volume_removed(const VF *v) {
    if (v->mw && !v->mw_ours) {   /* the field's (MW-8 Q1 a): the volume getters (slots 243 / 244, tools/peloader --mwv VOLUME) stamp
                                     what is pending first (slot 2); Verify reads it between moves, where Mastercam does not, so the
                                     stamp is applied for the sum only (mw_tool_peek) and the nails put back: the engine's state stays */
        MwVolPeek q = { &v->mw->f, NULL, 0, 0 };
        for (int i = 0; i < v->mw->nold; i++) mw_tool_peek(v->mw->old[i], mw_vol_peek_fn, &q);   /* the old tools' pending too */
        if (v->mw->have_t) mw_tool_peek(&(*v->mw->tp), mw_vol_peek_fn, &q);
        for (int i = 0; i < q.n; i++) { float *h = &v->mw->f.nails[q.s[i].k].h, t = *h; if (q.s[i].h < t) *h = q.s[i].h; q.s[i].h = t; }   /* the lower; keep the old */
        /* a mesh's field: the nails holding material only (ours; Mastercam shows no stock volume: mw_field_volume_covered) */
        double r = v->mw->mesh ? v->mw->vol0c - mw_field_volume_covered(&v->mw->f) : (double)v->mw->vol0 - (double)mw_field_volume(&v->mw->f);
        while (q.n > 0) { q.n--; v->mw->f.nails[q.s[q.n].k].h = q.s[q.n].h; }
        free(q.s);
        return r;
    }
    double left = 0;
    for (size_t i = 0; i < (size_t)v->nx * v->ny; i++) { int n; const VfSeg *s = vf_col(v, i, &n); for (int k = 0; k < n; k++) left += s[k].hi - s[k].lo; }
    return (v->vol0 - left) * v->cell * v->cell;
}

/* packed: per cell the count byte (255 = an int count follows), then its intervals */
void vf_snap(const VF *v, VfSnap *s) {
    size_t nc = (size_t)v->nx * v->ny, sz = 0;
    for (size_t i = 0; i < nc; i++) sz += 1 + (v->c[i].n >= 255 ? sizeof(int) : 0) + v->c[i].n * sizeof(VfSeg);
    s->data = malloc(sz); s->n = sz; s->kvoid = malloc(nc * sizeof(int));
    unsigned char *p = s->data;
    for (size_t i = 0; i < nc; i++) {
        int n; const VfSeg *q = vf_col(v, i, &n);
        if (n >= 255) { *p++ = 255; memcpy(p, &n, sizeof n); p += sizeof n; } else *p++ = (unsigned char)n;
        memcpy(p, q, n * sizeof *q); p += n * sizeof *q;
        s->kvoid[i] = v->c[i].kvoid;
    }
}
void vf_restore(VF *v, const VfSnap *s) {
    const unsigned char *p = s->data; VfSeg *tmp = NULL; int tc = 0;
    for (size_t i = 0; i < (size_t)v->nx * v->ny; i++) {
        int n = *p++; if (n == 255) { memcpy(&n, p, sizeof n); p += sizeof n; }
        if (n > tc) { tc = n + 8; tmp = realloc(tmp, tc * sizeof *tmp); }
        if (n) memcpy(tmp, p, n * sizeof *tmp);
        p += n * sizeof *tmp;
        col_set(&v->c[i], tmp, n); v->c[i].kvoid = s->kvoid[i];
    }
    vf_bounds_reset(v);
    free(tmp);
    mw_drop(v);
    v->mw_ours = s != &v->init;   /* an operation's snapshot: a new field would not hold what was cut before it */
}
void vf_snap_free(VfSnap *s) { free(s->data); free(s->kvoid); s->data = NULL; s->kvoid = NULL; s->n = 0; }

/* ---- the stock's columns from a shape (formats/simulator.md 11) */
int vf_stock_mesh(VF *v, const double *tri, int ntri) {
    size_t nc = (size_t)v->nx * v->ny;
    int *cnt = calloc(nc + 1, sizeof(int)); double *z = NULL; int bad = 0;
    if (!cnt) return -1;
    double jx = 1.37e-5 * v->cell, jy = 2.11e-5 * v->cell;      /* off the cell centre, so that no line runs through an edge (ours) */
    for (int pass = 0; pass < 2; pass++) {
        if (pass) {                                            /* counts -> starts (filled backwards below) */
            for (size_t i = 0; i < nc; i++) cnt[i + 1] += cnt[i];
            z = malloc(((size_t)cnt[nc] + 1) * sizeof(double)); if (!z) { free(cnt); return -1; }
        }
        for (int k = 0; k < ntri; k++) {
            const double *a = tri + 9 * k, *b = a + 3, *c = a + 6;
            double d = (b[0] - a[0]) * (c[1] - a[1]) - (c[0] - a[0]) * (b[1] - a[1]);
            if (fabs(d) < 1e-18) continue;
            double lx = fmin(a[0], fmin(b[0], c[0])), hx = fmax(a[0], fmax(b[0], c[0])), ly = fmin(a[1], fmin(b[1], c[1])), hy = fmax(a[1], fmax(b[1], c[1]));
            int i0 = (int)ceil((lx - jx - v->x0) / v->cell - 0.5), i1 = (int)floor((hx - jx - v->x0) / v->cell - 0.5);
            int j0 = (int)ceil((ly - jy - v->y0) / v->cell - 0.5), j1 = (int)floor((hy - jy - v->y0) / v->cell - 0.5);
            if (i0 < 0) i0 = 0; if (j0 < 0) j0 = 0; if (i1 >= v->nx) i1 = v->nx - 1; if (j1 >= v->ny) j1 = v->ny - 1;
            for (int j = j0; j <= j1; j++) for (int i = i0; i <= i1; i++) {
                double px = v->x0 + (i + 0.5) * v->cell + jx, py = v->y0 + (j + 0.5) * v->cell + jy;
                double w1 = ((px - a[0]) * (c[1] - a[1]) - (c[0] - a[0]) * (py - a[1])) / d;
                double w2 = ((b[0] - a[0]) * (py - a[1]) - (px - a[0]) * (b[1] - a[1])) / d;
                if (w1 < 0 || w2 < 0 || w1 + w2 > 1) continue;
                size_t ci = (size_t)j * v->nx + i;
                if (!pass) cnt[ci]++;
                else z[--cnt[ci]] = a[2] + w1 * (b[2] - a[2]) + w2 * (c[2] - a[2]);
            }
        }
    }
    /* after the backward fill cnt[i] = the start of cell i's crossings, cnt[i + 1] its end */
    VfSeg *o = NULL; int oc = 0;
    for (size_t i = 0; i < nc; i++) {
        int n = cnt[i + 1] - cnt[i]; double *x = z + cnt[i];
        for (int p = 1; p < n; p++) for (int q = p; q > 0 && x[q] < x[q - 1]; q--) { double t = x[q]; x[q] = x[q - 1]; x[q - 1] = t; }
        int m = 0;
        if (n % 2) { bad++; n = 0; }
        if (n / 2 > oc) { oc = n / 2 + 8; o = realloc(o, oc * sizeof *o); }
        for (int p = 0; p + 1 < n; p += 2) if (x[p + 1] - x[p] > 1e-9) {
            if (m && x[p] - o[m - 1].hi < 1e-9) { o[m - 1].hi = x[p + 1]; continue; }   /* two shells touching: one interval */
            o[m++] = (VfSeg){ x[p], x[p + 1], -1, -1 }; }
        col_set(&v->c[i], o, m); v->c[i].kvoid = -1;
    }
    free(o); free(z); free(cnt);
    stock_done(v);
    free(v->mw_mesh); v->mw_mesh = NULL; v->mw_mesh_nt = 0;
    if (!bad && ntri > 0 && (v->mw_mesh = malloc((size_t)ntri * 9 * sizeof *v->mw_mesh))) {   /* (an open model: the port is not given it) */
        for (size_t k = 0; k < (size_t)ntri * 9; k++) v->mw_mesh[k] = (float)tri[k];
        v->mw_mesh_nt = ntri;
    }
    return bad;
}

/* the mesh: each column's intervals as flat tops and bottoms (X-runs of equal columns and colours merged - uncut areas collapse
   to a few quads) plus the walls where a neighbour has no material, and the stock's outer walls. Ours. Each vertex
   x y z nx ny nz r g b, the faces outward. */
static float *qemit(float *o, const float *c, double ax, double ay, double az, double bx, double by, double bz,
                    double cx, double cy, double cz, double dx, double dy, double dz) {
    double ux = bx - ax, uy = by - ay, uz = bz - az, vx = dx - ax, vy = dy - ay, vz = dz - az;
    double nx = uy * vz - uz * vy, ny = uz * vx - ux * vz, nz = ux * vy - uy * vx;
    double l = sqrt(nx * nx + ny * ny + nz * nz); if (l < 1e-12) return o; nx /= l; ny /= l; nz /= l;
    const double *q[4] = { (double[]){ax, ay, az}, (double[]){bx, by, bz}, (double[]){cx, cy, cz}, (double[]){dx, dy, dz} };
    const int T[6] = { 0, 1, 2, 0, 2, 3 };
    for (int k = 0; k < 6; k++) {
        o[0] = (float)q[T[k]][0]; o[1] = (float)q[T[k]][1]; o[2] = (float)q[T[k]][2];
        o[3] = (float)nx; o[4] = (float)ny; o[5] = (float)nz; o[6] = c[0]; o[7] = c[1]; o[8] = c[2]; o += 9;
    }
    return o;
}

/* the colour of a cut key (none / -1: the stock's) */
typedef struct { const VF *v; const float *cell, *key, *stock; int nkey; } MeshCol;
static const float *key_rgb(const MeshCol *m, int k) { return k >= 0 && k < m->nkey ? m->key + 3 * k : m->stock; }
static const float *face_rgb(const MeshCol *m, size_t ci, int k) { return m->cell ? m->cell + 3 * ci : key_rgb(m, k); }
static int same_col(const MeshCol *m, size_t a, size_t b) {   /* two columns draw as one: the same intervals and colours */
    int na, nb; const VfSeg *x = vf_col(m->v, a, &na), *y = vf_col(m->v, b, &nb);
    if (na != nb) return 0;
    for (int k = 0; k < na; k++) if (x[k].lo != y[k].lo || x[k].hi != y[k].hi || (!m->cell && (key_rgb(m, x[k].klo) != key_rgb(m, y[k].klo) || key_rgb(m, x[k].khi) != key_rgb(m, y[k].khi)))) return 0;
    return !m->cell || !memcmp(m->cell + 3 * a, m->cell + 3 * b, 3 * sizeof(float));
}
/* the colour of cell A's wall where column B (or the outside: SIZE_MAX) is empty at height Z */
static const float *wall_rgb(const MeshCol *m, size_t a, size_t b, double z) {
    if (m->cell) return m->cell + 3 * a;
    if (b == SIZE_MAX) return m->stock;
    int n; const VfSeg *s = vf_col(m->v, b, &n), *below = NULL;
    if (!n) return key_rgb(m, m->v->c[b].kvoid);
    for (int k = 0; k < n && s[k].hi <= z + 1e-12; k++) below = &s[k];
    return key_rgb(m, below ? below->khi : s[0].klo);
}
typedef struct { float *buf, *o; size_t cap; } MeshOut;
static void quad(MeshOut *q, const float *c, const double p[12]) {
    size_t off = q->o - q->buf;
    if (off + 6 * 9 > q->cap * 9) { q->cap *= 2; q->buf = realloc(q->buf, q->cap * 9 * sizeof(float)); q->o = q->buf + off; }
    q->o = qemit(q->o, c, p[0], p[1], p[2], p[3], p[4], p[5], p[6], p[7], p[8], p[9], p[10], p[11]);
}
/* the walls of cell A's material where its neighbour B has none, on the cell edge (x0, y0) - (x1, y1) */
static void walls(MeshOut *q, const MeshCol *m, size_t a, size_t b, double x0, double y0, double x1, double y1) {
    int na, nb = 0; const VfSeg *s = vf_col(m->v, a, &na), *t = b == SIZE_MAX ? NULL : vf_col(m->v, b, &nb);
    for (int k = 0; k < na; k++) {
        double z = s[k].lo;
        for (int i = 0; i <= nb; i++) {                        /* the gaps of B, bottom to top */
            double e = i < nb ? fmin(t[i].lo, s[k].hi) : s[k].hi;
            if (e > z + 1e-12) { const double p[12] = { x1, y1, e, x0, y0, e, x0, y0, z, x1, y1, z }; quad(q, wall_rgb(m, a, b, 0.5 * (z + e)), p); }
            if (i < nb && t[i].hi > z) z = t[i].hi;
            if (z >= s[k].hi) break;
        }
    }
}
/* the field's display (MW-8 Q1 a): Mastercam's scheme (MainWindowViewModel.UpdateColorScheme -> SimStreamColorScheme
 * .UpdateVerifierColorScheme): mode 12 Add(0, the first colour), mode 3 Add(k, colour of operation k), mode 2 Add(tool id,
 * colour of its tool); the port's moves carry the key as both operation and tool id, so the entries are the keys' colours (the
 * caller's: cui_verify.c vf_cut_rgb, which already takes a key's tool's colour by Toolnumber). The mesh colour: StockColor
 * (SimStreamAbstractRenderer.UpdateRenderSettings). Then @1801f5c40's loop over the sub-volumes (as tools/tests/mw_field_cli.c). */
static int mw_mesh_out(const VF *v, const float *keyrgb, int nkey, const float stockrgb[3], float **out) {
    VfMw *w = v->mw; const MwField *f = &w->f;
    int cmp = v->mw_cmp_n > 0 && v->mw_cmp_tri && v->mw_cmp_ntri > 0;
    /* Compare (ShowGouges, a target, Refresh applied): UpdateColorScheme's draw mode 13 with one Add(EndValue, colour) per
       StockCompareColors entry (SimStreamColorScheme.UpdateVerifierColorScheme: slot 189, 196, scheme slots 8 / 5) */
    int mode = cmp ? 13 : v->mw_draw_mode == 3 || v->mw_draw_mode == 2 ? v->mw_draw_mode : 12, ne = cmp ? v->mw_cmp_n : mode == 12 ? (nkey > 0) : nkey;
    float *kr = malloc(((size_t)ne * 4 + 1) * sizeof(float));   /* the entries' (r g b) then, for Compare, their ends and the offset */
    if (!kr) return -1;
    for (int k = 0; k < ne; k++) for (int c = 0; c < 3; c++) kr[3 * k + c] = cmp ? v->mw_cmp_rgb[3 * k + c] : keyrgb[3 * k + c];
    size_t nk = (size_t)ne * 3;
    if (cmp) { for (int k = 0; k < ne; k++) kr[nk + k] = (float)v->mw_cmp_end[k]; kr[nk + ne] = (float)v->mw_cmp_off; nk += (size_t)ne + 1; }
    if (cmp && (!w->have_tg || w->tg_gen != v->mw_cmp_gen)) {   /* SetTarget (slot 51): the comparer made again */
        if (w->have_tg) mw_target_free(&w->tg);
        w->have_tg = 0;
        float *tp = malloc((size_t)v->mw_cmp_ntri * 9 * sizeof(float)); int32_t *ti = malloc((size_t)v->mw_cmp_ntri * 3 * sizeof(int32_t));
        if (tp && ti) {   /* the mesh as floats (an mwTMesh<float>), 3 points per triangle */
            for (size_t i = 0; i < (size_t)v->mw_cmp_ntri * 9; i++) tp[i] = (float)v->mw_cmp_tri[i];
            for (int i = 0; i < 3 * v->mw_cmp_ntri; i++) ti[i] = i;
            /* the comparer thread @1803c2610 with +0x48 (bTryToCloseBorders, 1 from Mastercam): the target replaced by the
               Pulldown pass's output (mwvPullDownMeshCreator @180475b70, mw_mesh.c mw_pull_mesh) */
            float *pp = NULL; int32_t *pt = NULL; int pnp = 0, pnt = mw_pull_mesh(tp, 3 * v->mw_cmp_ntri, ti, v->mw_cmp_ntri, &pp, &pnp, &pt);
            w->have_tg = pnt >= 0 && mw_target_build(&w->tg, pp, pnp, pt, pnt) == 0;
            free(pp); free(pt);
        }
        free(tp); free(ti);
        w->tg_gen = v->mw_cmp_gen;
        for (size_t i = 0; i < (size_t)f->nx * f->ny; i++) w->f.nails[i].id = 0xffffffffu;   /* every deviation computed again */
        memset(w->f.sv_dirty, 1, (size_t)f->svx * f->svy);
    }
    if (cmp && w->have_tg) mw_field_deviations(&w->f, &w->tg);   /* CalculateDeviations (the per-update hook @180055750 for type 16) */
    size_t nr = nk + 3;
    int same = w->have_sch && w->sch.mode == mode && w->sch_n == ne && w->sch_rgb && !memcmp(w->sch_rgb, kr, nk * sizeof(float))
               && !memcmp(w->sch_rgb + nk, stockrgb, 3 * sizeof(float));
    if (!same) {
        uint32_t was = w->have_sch ? w->sch.own : 0; int had = w->have_sch;
        if (w->have_sch) mw_scheme_free(&w->sch);
        mw_scheme_init(&w->sch, mode); w->have_sch = 1;
        for (int k = 0; k < ne; k++) mw_scheme_add(&w->sch, cmp ? (float)v->mw_cmp_end[k] : (float)k, kr[3 * k], kr[3 * k + 1], kr[3 * k + 2]);
        if (cmp) w->sch.offset = (float)v->mw_cmp_off;
        mw_scheme_mesh_color(&w->sch, stockrgb[0], stockrgb[1], stockrgb[2], 1.0f);
        if (had && w->sch.own != was) {   /* SetMeshColor @180060c90: new colour bytes -> @1800f6550(workpiece, 2) */
            mw_field_redraw(&w->f, 2);
            if (mw_trace()) fprintf(mw_trace(), "MESHCOLOR %.9g %.9g %.9g 1\n", (double)stockrgb[0], (double)stockrgb[1], (double)stockrgb[2]);
        }
        free(w->sch_rgb); w->sch_rgb = malloc(nr * sizeof(float)); w->sch_n = ne;
        if (w->sch_rgb) { memcpy(w->sch_rgb, kr, nk * sizeof(float)); memcpy(w->sch_rgb + nk, stockrgb, 3 * sizeof(float)); }
        memset(w->f.sv_dirty, 1, (size_t)f->svx * f->svy);
    }
    free(kr);
    int ng = f->svx * f->svy, sv = f->svs;
    if (!w->sb) { w->sb = calloc((size_t)ng + 1, sizeof *w->sb); if (!w->sb) return -1; w->nsb = ng; mw_mesh_opt_default(&w->o); }
    w->o.scheme = &w->sch;
    /* SetRenderOptions (@180062310): a ShowEdges different from the engine's (+0x3b8) is stored and every sub-volume sent again
       (@1800f6550(workpiece, 2), as SetMeshColor @180060c90 does on a new colour) */
    if (w->o.edges != (v->mw_edges != 0)) {
        w->o.edges = v->mw_edges != 0; mw_field_redraw(&w->f, 2);
        if (mw_trace()) fprintf(mw_trace(), "RENDEROPT %d 0 0\n", w->o.edges);
    }
    /* SetMeshQuality (slot 5, mwvEngine_SetMeshQuality @180060eb0): a quality other than the one held -> ForceRedraw @18004aa60
       (@1800f6550(workpiece, 2): every sub-volume sent again); the triangulation itself does not change (oracle: 34 renders
       byte-identical at 1 and 2) */
    { int q = v->mw_quality == 2 ? 2 : 1; if (!w->quality) w->quality = 1;
      if (q != w->quality) { w->quality = q; mw_field_redraw(&w->f, 2); if (mw_trace()) fprintf(mw_trace(), "MESHQ %d\n", q); } }
    w->o.edge_col = mw_mesh_edge_colour(&w->sch);
    /* mwvEngine_Render @180056c60 (Mastercam's Render, slot 211, at each display): on a full redraw (the first Render, or one the
       settings above requested) the WorkpieceRenderVisitor @18006e2f0 has the workpiece (@1803ea2e0 -> slot 0x130) stamp what every
       intersector holds pending, the old tools' too, before the sub-volumes are sent (mw_field_render_begin; formats/mw_engine.md
       10.aw). The trace's RENDER lets the replay do the same. */
    if (mw_trace()) fprintf(mw_trace(), "RENDER\n");
    if (mw_field_render_begin(&w->f)) vf_mw_stamp_all(w);
    int t = w->sch.type, slow = t >= 0 && t < 0x11 && (0x16404u >> t & 1);
    for (int g = 0; g < ng; g++) {
        if (!f->sv_dirty[g]) continue;
        int i = g % f->svx, j = g / f->svx, x0 = i * sv, y0 = j * sv;
        mw_mesh_render_sub(f, x0, y0, x0 + sv, y0 + sv, f->sv_uncut[g] && !slow, &w->o, &w->sb[g]);
        w->f.sv_dirty[g] = 0;
    }
    mw_field_render_end(&w->f);   /* Render's @1800f6550(workpiece, 0) */
    size_t nv = 0;
    for (int g = 0; g < ng; g++) nv += w->sb[g].ni;
    float *o = malloc((nv + 1) * 9 * sizeof(float)), *q = o;
    if (!o) return -1;
    for (int g = 0; g < ng; g++) {
        const MwMBatch *b = &w->sb[g];
        for (uint32_t k = 0; k < b->ni; k++) {
            const MwMVtx *x = &b->v[b->ix[k]];
            memcpy(q, x->p, 3 * sizeof(float)); memcpy(q + 3, x->n, 3 * sizeof(float));
            for (int c = 0; c < 3; c++) q[6 + c] = (float)(x->col >> (8 * c) & 0xff) / 255.0f;
            q += 9;
        }
    }
    *out = o;
    w->shown = 1;
    return (int)nv;
}
int vf_mesh_lines(const VF *v, float **out) {
    *out = NULL;
    VfMw *w = v->mw; if (!w || v->mw_ours || !w->shown || !w->sb) return -1;
    size_t n = 0;
    for (int g = 0; g < w->nsb; g++) n += w->sb[g].nli;
    if (!n) return 0;
    float *o = malloc(n * 6 * sizeof(float)), *q = o;
    if (!o) return -1;
    for (int g = 0; g < w->nsb; g++) {
        const MwMBatch *b = &w->sb[g];
        for (uint32_t k = 0; k < b->nli; k++) {
            const MwMVtx *x = &b->lv[b->lix[k]];
            memcpy(q, x->p, 3 * sizeof(float));
            for (int c = 0; c < 3; c++) q[3 + c] = (float)(x->col >> (8 * c) & 0xff) / 255.0f;
            q += 6;
        }
    }
    *out = o;
    return (int)n;
}
int vf_mw_counts(const VF *v, int nkey, int *cnt) {
    if (!v->mw || v->mw_ours) return -1;
    const MwField *f = &v->mw->f; size_t n = (size_t)f->nx * f->ny;
    memset(cnt, 0, (size_t)(nkey + 1) * sizeof *cnt);
    for (size_t k = 0; k < n; k++) {
        uint32_t wd = f->nails[k].raw[0]; int idx = (int)(wd >> 2) - 1, key = idx >= 0 && idx < f->ntr ? f->tr[idx].op : -1;
        cnt[wd >> 2 == 0 ? 0 : key >= 0 && key < nkey ? 1 + key : 0]++;
    }
    return (int)n;
}
int vf_mesh(const VF *v, const float *cellrgb, const float *keyrgb, int nkey, const float stockrgb[3], float **out) {
    static const float white[3] = { 1, 1, 1 };
    if (v->mw) v->mw->shown = 0;
    if (v->mw && !v->mw_ours && !cellrgb && keyrgb) { int r = mw_mesh_out(v, keyrgb, nkey, stockrgb ? stockrgb : white, out); if (r >= 0) return r; }
    MeshCol m = { v, cellrgb, keyrgb, stockrgb ? stockrgb : white, keyrgb ? nkey : 0 };
    MeshOut q; q.cap = 4096; q.buf = q.o = malloc(q.cap * 9 * sizeof(float));
#define CI(ci, cj) ((size_t)(cj) * v->nx + (ci))
    for (int j = 0; j < v->ny; j++) {
        double ya = v->y0 + j * v->cell, yb = ya + v->cell;
        for (int i = 0, ie; i < v->nx; i = ie) {
            size_t c0 = CI(i, j);
            for (ie = i + 1; ie < v->nx && same_col(&m, c0, CI(ie, j)); ie++) ;      /* the run of cells with the same material */
            double xa = v->x0 + i * v->cell, xb = v->x0 + ie * v->cell;
            int n; const VfSeg *s = vf_col(v, c0, &n);
            for (int k = 0; k < n; k++) {
                const double t[12] = { xa, ya, s[k].hi, xb, ya, s[k].hi, xb, yb, s[k].hi, xa, yb, s[k].hi };
                const double b[12] = { xa, ya, s[k].lo, xa, yb, s[k].lo, xb, yb, s[k].lo, xb, ya, s[k].lo };
                quad(&q, face_rgb(&m, c0, s[k].khi), t); quad(&q, face_rgb(&m, c0, s[k].klo), b);
            }
            if (i == 0) walls(&q, &m, c0, SIZE_MAX, xa, yb, xa, ya);                                  /* -x border */
            size_t e = CI(ie - 1, j), r = ie < v->nx ? CI(ie, j) : SIZE_MAX;
            walls(&q, &m, e, r, xb, ya, xb, yb);                                                       /* towards +x */
            if (r != SIZE_MAX) walls(&q, &m, r, e, xb, yb, xb, ya);                                     /* the next run's, towards -x */
        }
        for (int i = 0; i < v->nx; i++) {
            size_t a = CI(i, j), b = j + 1 < v->ny ? CI(i, j + 1) : SIZE_MAX;
            double xa = v->x0 + i * v->cell, xb = xa + v->cell;
            if (j == 0) walls(&q, &m, a, SIZE_MAX, xa, ya, xb, ya);                                     /* -y border */
            walls(&q, &m, a, b, xb, yb, xa, yb);
            if (b != SIZE_MAX) walls(&q, &m, b, a, xa, yb, xb, yb);
        }
    }
#undef CI
    *out = q.buf;
    return (int)((q.o - q.buf) / 9);                          /* vertices (9 floats each) */
}

/* the target's top surface over the grid (ours: Mastercam's Compare is ModuleWorks McamVerification.SetTarget, NOT
   portable): every triangle (9 doubles: 3 vertices) rasterised at the cell centres in XY, the highest Z kept; cells no
   triangle covers get -1e300. Returns a malloc'd nx * ny array. */
double *vf_target_top(const VF *v, const double *tri, int ntri) {
    size_t nc = (size_t)v->nx * v->ny;
    double *t = malloc(nc * sizeof(double));
    if (!t) return NULL;
    for (size_t i = 0; i < nc; i++) t[i] = -1e300;
    for (int k = 0; k < ntri; k++) {
        const double *a = tri + 9 * k, *b = a + 3, *c = a + 6;
        double d = (b[0] - a[0]) * (c[1] - a[1]) - (c[0] - a[0]) * (b[1] - a[1]);
        if (fabs(d) < 1e-18) continue;                      /* vertical / degenerate in XY */
        double lx = fmin(a[0], fmin(b[0], c[0])), hx = fmax(a[0], fmax(b[0], c[0]));
        double ly = fmin(a[1], fmin(b[1], c[1])), hy = fmax(a[1], fmax(b[1], c[1]));
        int i0 = (int)ceil((lx - v->x0) / v->cell - 0.5), i1 = (int)floor((hx - v->x0) / v->cell - 0.5);
        int j0 = (int)ceil((ly - v->y0) / v->cell - 0.5), j1 = (int)floor((hy - v->y0) / v->cell - 0.5);
        if (i0 < 0) i0 = 0; if (j0 < 0) j0 = 0; if (i1 >= v->nx) i1 = v->nx - 1; if (j1 >= v->ny) j1 = v->ny - 1;
        for (int j = j0; j <= j1; j++) for (int i = i0; i <= i1; i++) {
            double px = v->x0 + (i + 0.5) * v->cell, py = v->y0 + (j + 0.5) * v->cell;
            double w1 = ((px - a[0]) * (c[1] - a[1]) - (c[0] - a[0]) * (py - a[1])) / d;
            double w2 = ((b[0] - a[0]) * (py - a[1]) - (px - a[0]) * (b[1] - a[1])) / d;
            double w0 = 1 - w1 - w2;
            if (w0 < -1e-9 || w1 < -1e-9 || w2 < -1e-9) continue;
            double z = w0 * a[2] + w1 * b[2] + w2 * c[2];
            size_t ci = (size_t)j * v->nx + i;
            if (z > t[ci]) t[ci] = z;
        }
    }
    return t;
}

int vf_stock_box(const McamFile *f, const NcMotion *m, int n, const NcFrame *fr, double max_tool_r, double ztop_hint, int use_setup, double box[6]) {
    if (n <= 0) return 0;
    double lo[3] = { 1e300, 1e300, 1e300 }, hi[3] = { -1e300, -1e300, -1e300 };
    int tilted = 0;
    for (int i = 0; i < n; i++) {
        if (m[i].kind == NCM_TOOL) continue;
        int tl = m[i].frame && fr[m[i].frame].m[8] < 1 - 1e-12;
        if (tl) { tilted = 1; if (m[i].feed < 0) continue; }   /* a tilted op's rapids stand off sideways: not part of the estimate */
        for (int e = 0; e < 2; e++) { double p[3]; memcpy(p, e ? m[i].b : m[i].a, sizeof p); if (m[i].frame) fr_w(&fr[m[i].frame], p);
            for (int k = 0; k < 3; k++) { if (p[k] < lo[k]) lo[k] = p[k]; if (p[k] > hi[k]) hi[k] = p[k]; } }
    }
    if (lo[0] > hi[0]) return 0;
    if (use_setup && f->stock[0] > 0 && f->stock[1] > 0 && f->stock[2] > 0 && f->stock_shape == 0 && f->stock_rec && f->stock_vno >= 2 && f->stock_vno <= 6) {
        /* a stock plane other than Top (cui_stock.c): Front .. Left turn the box onto world axes, so the box of its 12 lines
           (stock_calc_geom, F.stock_lines) is the stock - ours, as the rest of this Verify; Iso (7) / other planes: no stock box */
        for (int k = 0; k < 3; k++) { box[k] = 1e300; box[3 + k] = -1e300; }
        for (int l = 0; l < 12; l++) for (int e = 0; e < 2; e++) for (int k = 0; k < 3; k++) {
            double q = f->stock_lines[l][3 * e + k]; if (q < box[k]) box[k] = q; if (q > box[3 + k]) box[3 + k] = q; }
        if (lo[2] < box[2]) box[2] = lo[2] - (mcam_is_metric(f) ? 1.0 : 0.05);
        return 1;
    }
    if (use_setup && f->stock[0] > 0 && f->stock[1] > 0 && f->stock[2] > 0 && f->stock_shape == 0 && !(f->stock_rec && f->stock_vno > 1)) {   /* rectangular (group +0x1264 = 0), Top */
        /* job_setup_stock_corners (mccore 0x1805e4dc0): min = origin + OFF, max = min + size */
        double dx = 0, dy = 0, dz = 0;
        switch (f->stock_sel) {
        case 0: dx = -f->stock[0] / 2; dy = -f->stock[1] / 2; dz = -f->stock[2]; break;   /* centre of the top face */
        case 1: dx = 0;            dy = -f->stock[1]; dz = -f->stock[2]; break;
        case 2: dx = -f->stock[0]; dy = -f->stock[1]; dz = -f->stock[2]; break;
        case 3: dx = -f->stock[0]; dy = 0;            dz = -f->stock[2]; break;
        case 4: dx = 0;            dy = 0;            dz = -f->stock[2]; break;
        case 5: dx = 0;            dy = -f->stock[1]; dz = 0; break;
        case 6: dx = -f->stock[0]; dy = -f->stock[1]; dz = 0; break;
        case 7: dx = -f->stock[0]; dy = 0;            dz = 0; break;
        default: break;                                                                 /* 8: min/min/bottom */
        }
        box[0] = f->stock_org[0] + dx; box[3] = box[0] + f->stock[0];
        box[1] = f->stock_org[1] + dy; box[4] = box[1] + f->stock[1];
        box[2] = f->stock_org[2] + dz; box[5] = box[2] + f->stock[2];
        if (lo[2] < box[2]) box[2] = lo[2] - (mcam_is_metric(f) ? 1.0 : 0.05);   /* through-cuts (drill tips): ours */
        return 1;
    }
    /* no stock setup: motions' bounds + the largest tool radius; top = the ops' top of stock when known,
       else the highest feed-motion point (rapids / clearance excluded) - OURS */
    box[0] = lo[0] - max_tool_r; box[3] = hi[0] + max_tool_r;
    box[1] = lo[1] - max_tool_r; box[4] = hi[1] + max_tool_r;
    double zf = -1e300;
    for (int i = 0; i < n; i++) if (m[i].feed >= 0 && m[i].kind != NCM_TOOL) {
        for (int e = 0; e < 2; e++) { double p[3]; memcpy(p, e ? m[i].b : m[i].a, sizeof p); if (m[i].frame) fr_w(&fr[m[i].frame], p); if (p[2] > zf) zf = p[2]; } }
    box[5] = ztop_hint == ztop_hint ? ztop_hint : zf > -1e200 ? zf : hi[2];
    box[2] = lo[2] - (mcam_is_metric(f) ? 1.0 : 0.05);
    if (tilted) { box[2] = fmin(box[2], lo[2] - max_tool_r); box[5] = fmax(box[5], hi[2] + max_tool_r); }
    if (box[5] - box[2] < 1e-6) box[2] = box[5] - (mcam_is_metric(f) ? 1.0 : 0.05);
    return 1;
}
