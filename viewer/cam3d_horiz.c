/* cam3d_horiz.c - HST Horizontal Area (op 132, UI style 4, kernel style 3). Spec: ../formats/horizontal_area.md ("ha N.N").
 * Compiled inside cam2d.c's unit after cam3d_finish.c (cam3d_horiz.h head). Sources: decomp/hmm_zplan.c (hz), decomp/hst3d_triplane.c (tp),
 * decomp/mckernel_all.c (mk), decomp/horizarea/d1.c (gA), decomp/area_mill / hmm-vorlib (the pass positions, formats/area_mill.md 11.3).
 *
 * What runs (Mastercam's order, ha 0):
 *   1. the record values (FUN_180071314 style 3, ha 1) and the McHmm plan defaults (FUN_180313650, ha 2.3);
 *   2. the flat levels: CZInflexionsHorizontal over the drive mesh (FUN_18003dd10 / FUN_18003db30, tp l.1179-1405, DECODED ha 2.2) and the
 *      merge / keep of FUN_180411bd0 (hz l.15345-15510, ha 2.1);
 *   3. per flat, highest first: the tool-centre region (ha 3) and its Area Clearance pass positions (kind 4 = kind 2, FUN_180406b00 hp l.1811,
 *      area_mill_passes = formats/area_mill.md 11.3);
 *   4. depth cuts (CAxiallyOffsetPassesPlan ByOffset, ha 3.3).
 * NOT DECODED and refused (never guessed): Corner rounding (the loop smoothing FUN_180557f60), negative stock below the corner radius, the
 * McHmm linker (entries / links / order: ours, as gen_arearough - the SAFE links, labelled). */
#include "cam3d_horiz.h"

/* ---------------------------------------------------------------------------------------------- flat levels (ha 2) */
typedef struct { HorizBand *b; int n, cap; } HzBands;
static int hz_insert(HzBands *v, int pos, double lo, double hi, double a) {
    if (v->n == v->cap) { int c = v->cap ? 2 * v->cap : 64; HorizBand *nb = realloc(v->b, sizeof(HorizBand) * c); if (!nb) return 0; v->b = nb; v->cap = c; }
    memmove(v->b + pos + 1, v->b + pos, sizeof(HorizBand) * (v->n - pos));
    v->b[pos].zlo = lo; v->b[pos].zhi = hi; v->b[pos].area = a; v->n++;
    return 1;
}
/* FUN_18003db30 (tp l.1179-1280): bands sorted by z_hi; the narrowest existing band from the z_hi position on that contains
   [lo, hi] takes the area, else a new band is inserted there */
static int hz_add(HzBands *v, double lo, double hi, double a) {
    int pos = 0, n = v->n;
    { int a0 = 0, b0 = n; while (a0 < b0) { int m = (a0 + b0) / 2; if (v->b[m].zhi < hi) a0 = m + 1; else b0 = m; } pos = a0; }   /* first z_hi >= hi */
    if (pos > 0 && v->b[pos - 1].zhi == hi) pos--;                                  /* FUN_1800082c0: exact equality */
    int best = -1;
    for (int j = pos; j < n; j++)
        if (v->b[j].zlo <= lo && (best < 0 || v->b[j].zhi - v->b[j].zlo < v->b[best].zhi - v->b[best].zlo)) best = j;
    if (best >= 0) { v->b[best].area += a; return 1; }
    return hz_insert(v, pos, lo, hi, a);
}
int horiz_flats(const double *tri, int ntri, double zmin, double zmax, double grad, double merge, double amin, HorizBand *out, int max) {
    HzBands v = { 0 };
    for (int i = 0; i < ntri; i++) {
        const double *A = tri + 9 * i, *B = A + 3, *C = A + 6;
        double tzl = fmin(A[2], fmin(B[2], C[2])), tzh = fmax(A[2], fmax(B[2], C[2]));
        if (tzh < zmin || tzl > zmax) continue;                                        /* the grid box test (FUN_18003dd10, tp l.1355-1362) */
        /* normal components as decompiled (tp l.1363-1368): nz, the two horizontal ones */
        double nz = (B[0] - A[0]) * (C[1] - A[1]) - (B[1] - A[1]) * (C[0] - A[0]);
        double n1 = (B[0] - A[0]) * (C[2] - A[2]) - (B[2] - A[2]) * (C[0] - A[0]);
        double n2 = (B[1] - A[1]) * (C[2] - A[2]) - (B[2] - A[2]) * (C[1] - A[1]);
        double h2 = n1 * n1 + n2 * n2, s2 = nz * nz + h2;
        if (!(grad > 0.0) || !(h2 <= s2 * grad * grad)) continue;                      /* |n_h| <= grad |n| (tp l.1369) */
        double area = sqrt(s2) * 0.5;                                                  /* the 3D triangle area (tp l.1383-1386) */
        if (area != 0.0 && !hz_add(&v, tzl, tzh, area)) { free(v.b); return -1; }
    }
    /* merge (hz l.15345-15405): scanning i = last .. 1, an overlap (z_lo(i) <= z_hi(i-1)) merges at once, else the smallest gap below
       `merge` (a later, lower i only when strictly smaller); band i goes into band i-1 (z_hi, area); repeat until none */
    for (;;) {
        int cand = -1;
        for (int i = v.n - 1; i >= 1; i--) {
            double gap = v.b[i].zlo - v.b[i - 1].zhi;
            if (gap <= 0) { cand = i; break; }
            if (merge <= gap || (cand >= 0 && v.b[cand].zlo - v.b[cand - 1].zhi <= gap)) continue;
            cand = i;
        }
        if (cand < 0) break;
        v.b[cand - 1].zhi = v.b[cand].zhi; v.b[cand - 1].area += v.b[cand].area;
        memmove(v.b + cand, v.b + cand + 1, sizeof(HorizBand) * (v.n - cand - 1)); v.n--;
    }
    /* keep (hz l.15406-15510): area >= HorizontalFlatAreaSize^2, appended from the last band to the first = highest first */
    int k = 0;
    for (int i = v.n - 1; i >= 0 && k < max; i--) if (v.b[i].area >= amin) out[k++] = v.b[i];
    free(v.b);
    return k;
}

/* McHmm defaults (FUN_180313650, gA l.30-113; ha 2.3). McHmm works in mm: unit = part units per mm.
   WeaveFlatTip / VorProfileFlatRad / WeaveCutterRadius / MachWeaveResolution: FUN_180310790 (hst3d_port_plan.md 4.5, c3_resolution). */
void horiz_defaults(double R, double Rc, double stock_z, double tol, double unit, HorizDefaults *d) {
    d->grad = 0.0001;                                            /* 0x1c68 */
    d->flat_area = (1.0 * unit) * (1.0 * unit);                  /* 0x1c69 DDV_MinDistance 1.0 (mm), squared at hz l.15409 */
    double eps = 0.6 * tol;                                      /* 0x1df7 HorizontalZEpsilonTolerance = 0.6 x StepMachTolerance */
    d->above = eps; d->below = eps;                              /* 0x1c6f / 0x1c70 */
    d->merge = 0.75 * (d->above + d->below);                     /* 0x1c6e */
    d->wall_out = 1.0 * unit;                                    /* 0x1c71 */
    d->flat_tip = Rc + stock_z <= 0.0;
    double fr = d->flat_tip ? 0.0 : fmax(0.0, R - Rc), wcr = R + stock_z - fr;
    double mwr = c3_resolution(R, Rc, stock_z, tol);
    d->tip_in = d->flat_tip ? -mwr - fmin(0.5 * unit, wcr * 0.8) : fr + 1.0 * unit;   /* 0x1c72 */
}

/* ---------------------------------------------------------------------------------------------- the op */
/* the passes of one flat's region T on McHmm's own Voronoi chain (pass kind 4 = kinds 2-4 of FUN_180406b00 hp l.1811; formats/area_mill.md 11.30, 11.51):
   every outer loop of T with its holes is one pocket, MinOffset / MaxOffset as Area Clearance (wl_area_vor). The region itself is still the polygon form
   (ours, not the weave loops FUN_180412ea0 leaves; the flat radius is already taken out of it: VorProfileFlatRad 0 here). u = mm per op unit.
   In the chain's own order: gen_horizarea orders all flats' passes together. 0 = refused (ERR): the caller's old passes. */
static int hz_vor_passes(const CPaths *T, double u, double D, double sxy, double tol, double mn, double mx, AreaMillPasses *ps, char *err, int nerr) {
    memset(ps, 0, sizeof *ps);
    WlVor V; wl_area_vor(&V, tol * u, 0.0, D * u, sxy * u, mn * u, mx * u);
    V.t2.ctol = fmin(0.02, tol * u); V.toff = fmin(10.0 * V.t2.ctol, mn * u / 3.0);   /* as the 2D macro: Tolerance not written (hmm_macro.py horizontal_params), 11.49 */
    WlVorOut vo; memset(&vo, 0, sizeof vo);
    int ok = 1;
    for (int a = 0; a < T->n && ok; a++) {
        const CPath *O = &T->p[a]; if (O->n < 3 || cl_area(O) <= 0) continue;
        int nlp = 0; CPath *lm = calloc((size_t)T->n, sizeof(CPath)); const CPath **lp = malloc(sizeof(CPath *) * (size_t)T->n); char **kp = malloc(sizeof(char *) * (size_t)T->n);
        for (int bi = -1; bi < T->n; bi++) { int b = bi < 0 ? a : bi; if (bi == a) continue; const CPath *H = &T->p[b]; if (H->n < 3 || (b != a && (cl_area(H) > 0 || !pip(O, H->xy[0], H->xy[1])))) continue;
            if (b != a) {   /* a hole of the smallest outer loop around it */
                int other = 0; for (int q = 0; q < T->n; q++) if (q != a && T->p[q].n >= 3 && cl_area(&T->p[q]) > 0 && cl_area(&T->p[q]) < cl_area(O) && pip(&T->p[q], H->xy[0], H->xy[1])) other = 1;
                if (other) continue; }
            CPath *m = &lm[nlp]; m->n = H->n; m->xy = malloc(sizeof(double) * 2 * (size_t)H->n);
            for (int q = 0; q < H->n; q++) { m->xy[2 * q] = H->xy[2 * q] * u; m->xy[2 * q + 1] = H->xy[2 * q + 1] * u; }
            reverse_path(m);   /* FUN_180406660: polygon 0 (the outer) clockwise, the others counter-clockwise */
            kp[nlp] = malloc((size_t)H->n); memset(kp[nlp], 1, (size_t)H->n);
            lp[nlp] = m; nlp++; }
        ok = wlvor_pocket(&V, lp, kp, nlp, 0.0, u, fmax(tol * u * 0.5, 1e-4), &vo, err, nerr);
        for (int q = 0; q < nlp; q++) { free(lm[q].xy); free(kp[q]); }
        free(lm); free(lp); free(kp);
    }
    for (int i = 0; ok && i < vo.L.n; i++) if (!vo.closed[i]) { snprintf(err, nerr, "an open pass from the Voronoi chain"); ok = 0; }
    if (ok && !vo.L.n) { snprintf(err, nerr, "no passes"); ok = 0; }
    if (!ok) { wlvor_out_free(&vo); return 0; }
    wl_vor_to_passes(&vo, ps); wlvor_out_free(&vo);
    for (int i = 0; i < ps->n; i++) reverse_loop(&ps->p[i].loops.p[0]);   /* as am2d_vor_passes: Climb */
    return 1;
}
/* Horizontal Area's toolpaths and their parents (mchmm.dll traced on RASTER.mcam op 2, FUN_1803ff7b0; formats/area_mill.md 11.99): one toolpath per piece of FR[lev], the region the tool
   reaches at the flat's Z inside the containment - every pass in it, and also a piece without any; its parents = the pieces of the flat above that hold it (ar_parents). */
static int hz_toolpaths(ArP *P, int np, const CPaths *FR, int nlev, double unit, char **par_) {
    int nt = 0, *t0 = calloc((size_t)nlev + 1, sizeof(int)); for (int k = 0; k < nlev; k++) { t0[k] = nt; nt += FR[k].n + 1; }   /* one per loop, the last of a level: a pass in no piece */
    t0[nlev] = nt;
    if (getenv("MCAM_AR_PRE")) for (int k = 0; k < nlev; k++) for (int j = 0; j < FR[k].n; j++) { double b[4] = { 1e300, 1e300, -1e300, -1e300 }; for (int v = 0; v < FR[k].p[j].n; v++) { double *q = &FR[k].p[j].xy[2 * v]; b[0] = fmin(b[0], q[0]); b[1] = fmin(b[1], q[1]); b[2] = fmax(b[2], q[0]); b[3] = fmax(b[3], q[1]); } fprintf(stderr, "hzreg %d.%d tp %d n %d area %.4f box %.3f %.3f %.3f %.3f\n", k, j, t0[k] + j, FR[k].p[j].n, cl_area(&FR[k].p[j]), b[0], b[1], b[2], b[3]); }   /* testing */
    CPaths *reg = calloc((size_t)nt + 1, sizeof(CPaths)), *oth = calloc((size_t)nt + 1, sizeof(CPaths)); char *par = calloc((size_t)nt * nt + 1, 1);
    for (int k = 0; k < nlev; k++) for (int j = 0; j < FR[k].n; j++) if (cl_area(&FR[k].p[j]) > 0) ar_region_of(&FR[k], &FR[k].p[j], &reg[t0[k] + j]);
    for (int i = 0; i < np; i++) { CPaths g; int k = P[i].lev; ar_region_of(&FR[k], &P[i].c, &g); P[i].tp = t0[k + 1] - 1;
        for (int j = 0; j < FR[k].n && g.n; j++) if (FR[k].p[j].xy == g.p[0].xy) P[i].tp = t0[k] + j;
        free(g.p); }
    for (int k = 1; k < nlev; k++) for (int t = t0[k]; t < t0[k + 1]; t++) { if (!reg[t].n) continue;
        for (int o = 0; o < nt; o++) { oth[o] = reg[o]; if (o < t0[k - 1] || o >= t0[k]) oth[o].n = 0; }
        ar_parents(&reg[t], oth, nt, unit, par + (size_t)t * nt); }
    /* a toolpath without passes links nothing: what is below it starts a tree of its own (trace of mchmm.dll on RASTER.mcam op 2, FUN_1801bd390's calls per FUN_1801b90d0: once the first
       tree is used up the passes below the empty toolpaths are in no list of the previous pass's tree; formats/area_mill.md 11.99) */
    char *has = calloc((size_t)nt + 1, 1); for (int i = 0; i < np; i++) has[P[i].tp] = 1;
    for (int t = 0; t < nt; t++) for (int o = 0; o < nt; o++) if (!has[o] || !has[t]) par[(size_t)t * nt + o] = 0;
    free(has);
    for (int t = 0; t < nt; t++) free(reg[t].p);
    free(reg); free(oth); free(t0); *par_ = par;
    return nt;
}
static int gen_horizarea(const McamFile *f, CamOp *op, MB *b) {
    CamParams *p = &op->p;
    if (!cam_op_top(p)) { snprintf(op->error, sizeof op->error, "Horizontal Area here needs the Top tool plane at the origin"); return 0; }
    uint32_t rn = 0; uint8_t *rec = hst_record(f, p, NULL, &rn);
    if (!rec || rn < 0x1760) { free(rec); snprintf(op->error, sizeof op->error, "no Horizontal Area record (Mastercam's default op 132 style 4 is missing)"); return 0; }
    #define RD(o) c3d(rec, rn, o)
    #define RB(o) c3b(rec, rn, o)
    if (RB(0x16c3)) { free(rec); snprintf(op->error, sizeof op->error, "Horizontal Area: Corner rounding (ProfileSmoothing): NOT PORTED"); return 0; }
    int metric = mcam_is_metric(f);
    double unit = metric ? 1.0 : 1.0 / 25.4;
    double D = p->tool_dia > 0 ? p->tool_dia : RD(0x350), R = D * 0.5;
    double Rc = fmin(fmax(p->tool_dia > 0 ? p->corner_r : RD(0x358), 0.0), R);
    double mn = fmin(RD(0x12b8), RD(0x12c0)), mx = fmax(RD(0x12b8), RD(0x12c0));     /* MinOffset / MaxOffset (mk l.87994-88021, ha 1) */
    /* stock: ToolThicknessXY = TP+0x318 (0x13c0), ToolThicknessZ = min(TP+0x318, TP+0x320) (mk l.87501-87535, ha 1) */
    double sxy = RD(0x13c0), sz = fmin(RD(0x13c0), RD(0x13c8));
    double ztol = RD(0x12a0);
    /* StepMachTolerance = job +0xa0 = 0.5 x TP+0x220 (FUN_18006dd68 mk l.84714-84718; the default 0.025 / 0.001 mk l.84702-84705 when TP+0x220 <= 1e-12) */
    double tol = 0.5 * (ztol > 1e-12 ? ztol : (metric ? 0.025 : 0.001));
    int ndc = 0; memcpy(&ndc, rec + 0x1558, 4);                                        /* NumberOfOffsets = TP+0x44c (ha 1, 3.3) */
    double dstep = RD(0x13b8);                                                         /* its Stepdown TP+0x310 */
    int conventional = RB(0x16e4);
    /* Skip pockets smaller than: MinProfileDiameter = K+0x330 = record 0x13e8 (mk l.89596-89600, the kernel styles 0 and 3; not the 2D record's 0x15f8) */
    double skip = RD(0x13e8); if (getenv("MCAM_HZ_SKIP")) skip = atof(getenv("MCAM_HZ_SKIP"));   /* (testing: tools/tests/horiz_skip.sh) */
    double ramp_deg = RD(0x1338) * 180.0 / M_PI; if (!(ramp_deg > 0.01)) ramp_deg = 3.0;
    int zdep = RB(0x16c9); double zd1 = RD(0x1238), zd2 = RD(0x1240);
    free(rec);
    #undef RD
    #undef RB
    if (!(D > 0)) { snprintf(op->error, sizeof op->error, "tool diameter must be > 0"); return 0; }
    if (!(mn > 1e-9)) { snprintf(op->error, sizeof op->error, "Horizontal Area: the XY stepover Minimum / Maximum must be > 0"); return 0; }
    if (am_offsets_refused(D, Rc, sxy, sz, mn, mx, metric ? 1.0 : 25.4, 0, "Horizontal Area", op->error, sizeof op->error)) return 0;   /* the 2 x Min rule is the same block for 0x143a (hp l.50-154) */
    if (fmin(sxy, sz) + Rc < -ztol) { snprintf(op->error, sizeof op->error, "negative stock to leave below the corner radius: NOT DECODED"); return 0; }
    C3Mesh M; char err[150];
    if (!c3_mesh_op(f, op, ztol > 1e-9 ? ztol : tol * 0.1, &M, err, sizeof err)) { snprintf(op->error, sizeof op->error, "%s", err); return 0; }
    /* PosZHi / PosZLo (hst3d_port_plan.md 6.7; style 3 is not in the mask 0x5b6, no corner-radius lowering, ha 1) */
    double zhi = M.hi[2], zlo = M.lo[2];
    if (sz > 0) zhi += sz; else if (sz < 0) zlo += sz;
    zhi += ztol; zlo -= ztol;
    if (zdep) { zhi = fmax(zd1, zd2); zlo = fmin(zd1, zd2); }
    HorizDefaults hd; horiz_defaults(R, Rc, sz, tol, unit, &hd);
    HorizBand fl[512];
    /* c = Eva+0x140 = ToolThicknessZ (0x1d20, FUN_1802f4c80, stored at 1802f2cff in FUN_1802f2340): the flats are searched in model Z over [PosZLo - c, PosZHi - c]
       (hz l.15327) and kept as (z_lo + c, z_hi + c) (hz l.15470-15510), the tool tip heights from there on. The weaves are at zA - c / zB - c (hz l.14945, 14957), the shape
       of c3_slice (centre = tip + Rc, radius Rc + c) is the same thing. */
    double c = sz;
    int nfl = horiz_flats(M.t, M.n, zlo - c, zhi - c, hd.grad, hd.merge, hd.flat_area, fl, 512);
    if (getenv("MCAM_3D_DEBUG")) cam3d_debug = 1;
    if (cam3d_debug) { fprintf(stderr, "horizarea: %d flats in %.5f..%.5f (merge %.6f, area >= %.6f)\n", nfl, zlo, zhi, hd.merge, hd.flat_area);
        for (int i = 0; i < nfl; i++) fprintf(stderr, "  flat %.6f .. %.6f area %.6f\n", fl[i].zlo, fl[i].zhi, fl[i].area); }
    if (nfl <= 0) { c3_mesh_free(&M); snprintf(op->error, sizeof op->error, nfl < 0 ? "out of memory" : "Horizontal Area: no flat areas found"); return 0; }
    int flat_tip = Rc + sz <= 0.0;
    double Rb = flat_tip ? 0.0 : Rc + sz, Fo = flat_tip ? R + sxy : (R - Rc) + sxy - sz;
    double spacing = c3_resolution(R, Rc, sz, tol); if (!(spacing > 0)) spacing = R;
    double arc_tol = fmax(tol * 0.5, 1e-4);
    double bx[4] = { M.lo[0] - R - sxy - 2 * spacing, M.lo[1] - R - sxy - 2 * spacing, M.hi[0] + R + sxy + 2 * spacing, M.hi[1] + R + sxy + 2 * spacing };
    CPaths box = { calloc(1, sizeof(CPath)), 1 }; box.p[0] = c3_box_path(bx[0] - R, bx[1] - R, bx[2] + R, bx[3] + R);
    double fp = p->top_z + p->feed_plane; if (fp < zhi + p->feed_plane) fp = zhi + p->feed_plane;
    double feed = p->feed > 0 ? p->feed : 100, plunge = p->plunge_feed > 0 ? p->plunge_feed : feed;
    /* the containment: the op's chains as tmptc.tmp holds them (c3_containment, S7) with the tool containment offset of FUN_180128390 as every
       op 132 (c3_tcb_offset: page 25624, |d| > 1e-4, warning 295 when nothing is left), else the drive's XY bounding box (Bounding Box Plan) */
    CPaths cont = { 0 };
    { char ce[150]; if (!c3_containment(f, op, c3_hst_tcb_type(op), &cont, ce, sizeof ce)) { snprintf(op->error, sizeof op->error, "%s", ce); cl_free(&box); c3_mesh_free(&M); return 0; } }
    { uint32_t rn2 = 0; uint8_t *r2 = hst_record(f, p, NULL, &rn2);
      if (r2) { int ok = c3_tcb_offset(&cont, r2, rn2, D, arc_tol); free(r2); if (!ok) { snprintf(op->error, sizeof op->error, C3_TCB_FAIL); cl_free(&box); cl_free(&cont); c3_mesh_free(&M); return 0; } } }
    if (!cont.n) { cont.p = calloc(1, sizeof(CPath)); cont.p[0] = c3_box_path(M.lo[0], M.lo[1], M.hi[0], M.hi[1]); cont.n = 1; }
    if (getenv("MCAM_HMM_DUMP")) hmm_dump(f, p, &M, metric, D, Rc, NULL);          /* testing: the job for tools/hmm_oracle.py */
    const char *dump = getenv("MCAM_HZ_DUMP");                                         /* testing: region / passes per flat */
    double hz_rng[4]; const char *werr = NULL;
    AreaMillPasses all = { 0 }; CPaths Tls[512], Frs[512] = { { 0 } }; double lvz[512]; int nlv = 0;
    int npass = 0, down = 0;
    for (int k = 0; k < nfl; k++) {
        if (mcce_abort_get()) { snprintf(op->error, sizeof op->error, "cancelled"); for (int i = 0; i < nlv; i++) { cl_free(&Tls[i]); cl_free(&Frs[i]); } area_mill_passes_free(&all); cl_free(&box); cl_free(&cont); c3_mesh_free(&M); return 0; }
        if (getenv("MCAM_HZ_ONLY") && fabs(atof(getenv("MCAM_HZ_ONLY")) - fl[k].zhi) > 1e-4) continue;   /* testing: one flat */
        double zA = fl[k].zhi + c + hd.above, zB = fl[k].zlo + c - hd.below;           /* the two weaves (hz l.14912-14934, ha 3.1.4), kept bands = model + c */
        /* Weave space (ha 3.1): McHmm's weave carries the ball part (WeaveCutterRadius) only; the flat radius VorProfileFlatRad is applied
           later by the Voronoi pass (FUN_180407c10 hzp l.593-603, Eva +0xff8 = 0x1bee). A flat-tipped tool has VorProfileFlatRad = 0 and the
           whole radius in the weave. Fw = the offset inside the weave, Fin = the later Voronoi inset (c3_slice's F = Fw + Fin = Fo). */
        double Fw = flat_tip ? Fo : 0.0, Fin = flat_tip ? 0.0 : Fo;
        if (!flat_tip) { double cb0[4] = { 1e300, 1e300, -1e300, -1e300 };   /* the weave float for float (c3_weave_drop, area_mill.md 11.34 / 11.57): fibre range = the constraint box + spacing + VorProfileFlatRad + 1 mm (traced: RASTER.mcam op 2 sets -77.484..115.902 / -75.007..128.272) */
            for (int i = 0; i < cont.n; i++) for (int j = 0; j < cont.p[i].n; j++) { const double *q = &cont.p[i].xy[2 * j]; cb0[0] = fmin(cb0[0], q[0]); cb0[1] = fmin(cb0[1], q[1]); cb0[2] = fmax(cb0[2], q[0]); cb0[3] = fmax(cb0[3], q[1]); }
            double g = spacing + (fmax(0.0, Fo)) + unit;
            hz_rng[0] = cb0[0] - g; hz_rng[1] = cb0[1] - g; hz_rng[2] = cb0[2] + g; hz_rng[3] = cb0[3] + g;
            c3_weave_mc = 1; c3_weave_exact = 1; c3_weave_resolve = 0; c3_weave_rng = hz_rng; }
        CPaths FA = c3_slice(&M, zA - c, Rb, zA + Rc, Fo, spacing, bx, arc_tol); if (c3_weave_err) { werr = c3_weave_err; c3_weave_err = NULL; }   /* the region the model blocks at zA (kind 1, ha 3.2.2); T = the pocket minus it */
        CPaths BW = c3_slice(&M, zB - c, Rb, zB + Rc, Fw, spacing, bx, arc_tol); if (c3_weave_err) { werr = c3_weave_err; c3_weave_err = NULL; }   /* weave 2: blocked at zB, the weave's Z is zB - c (hz l.14957, the h <= 0 skip of FUN_1801295b0 uses it) */
        CPaths WA = c3_slice(&M, zA - c, Rb, zA + Rc, Fw, spacing, bx, arc_tol); if (c3_weave_err) { werr = c3_weave_err; c3_weave_err = NULL; }   /* weave 1: blocked at zA */
        c3_weave_mc = 0; c3_weave_exact = 0; c3_weave_rng = NULL;
        if (werr) { snprintf(op->error, sizeof op->error, "Horizontal Area at Z %.4f: %s", fl[k].zhi + c, werr); cl_free(&FA); cl_free(&BW); cl_free(&WA); for (int i = 0; i < nlv; i++) { cl_free(&Tls[i]); cl_free(&Frs[i]); } area_mill_passes_free(&all); cl_free(&box); cl_free(&cont); c3_mesh_free(&M); return 0; }
        /* the runs (FUN_1804031a0 / FUN_1804039a0 hz l.6340-6641, ha 3.1.6): the contact that ends a fibre interval on weave 2 is above the flat's
           band (h >= zA - zB) -> wall run, else tip-edge run. A contact above zA also blocks the tool at zA, so a boundary point of BW is a wall
           run exactly when it lies on WA: tested with WA grown by e = the boundary shift of the two levels (ours: the polygon form of the decoded
           contact-height test; the fibres of both slices coincide, only a slanted wall moves by zA - zB). */
        double e = (zA - zB) + arc_tol;
        CPaths WAe = WA.n ? cl_offset_nz(&WA, e, arc_tol) : (CPaths){ 0 };
        CPaths wall = { 0 }, tip = { 0 };
        for (int i = 0; i < BW.n; i++) {
            const CPath *L = &BW.p[i]; if (L->n < 2) continue;
            char *isw = malloc(L->n);
            for (int j = 0; j < L->n; j++) { int j1 = (j + 1) % L->n; double mx2 = 0.5 * (L->xy[2 * j] + L->xy[2 * j1]), my2 = 0.5 * (L->xy[2 * j + 1] + L->xy[2 * j1 + 1]); isw[j] = in_region(&WAe, mx2, my2); }
            /* consecutive edges of one kind -> open polylines (FUN_1801192a0 / FUN_1801194d0 hz l.6380-6520) */
            int start = 0; for (int j = 1; j < L->n; j++) if (isw[j] != isw[j - 1]) { start = j; break; }
            for (int c = 0; c < L->n; ) { int a0 = (start + c) % L->n, kind = isw[a0], m = 1; while (c + m < L->n && isw[(start + c + m) % L->n] == kind) m++;
                CPath P = { malloc(sizeof(double) * 2 * (m + 1)), m + 1 };
                for (int q = 0; q <= m; q++) { int j = (a0 + q) % L->n; P.xy[2 * q] = L->xy[2 * j]; P.xy[2 * q + 1] = L->xy[2 * j + 1]; }
                CPaths *to = kind ? &wall : &tip; to->p = realloc(to->p, sizeof(CPath) * (to->n + 1)); to->p[to->n++] = P;
                c += m; }
            free(isw);
        }
        /* the edge pushes (FUN_180412ea0 hz l.16050-16104, ha 3.3): HorizontalWallEdgeOffsetOut swept along the wall runs; HorizontalTipEdgeOffsetIn
           along the tip-edge runs. The fibre toggles (ha 9.3, FUN_180125390: complement) make the wall push take its band out of the pocket; the tip
           push adds its band for TipEdgeOffsetIn > 0 (bull / ball) and takes it out for TipEdgeOffsetIn < 0 (flat tip): hz l.15014, 15083-15089, 15191. */
        CPaths P0 = BW.n ? cl_bool(&BW, NULL, 0) : (CPaths){ 0 };
        if (P0.n && wall.n && hd.wall_out > 0) { CPaths W2 = cl_offset_lines(&wall, hd.wall_out, 0, arc_tol), p2 = cl_bool(&P0, &W2, 2); cl_free(&W2); cl_free(&P0); P0 = p2; }
        if (P0.n && tip.n && hd.tip_in != 0) { CPaths B2 = cl_offset_lines(&tip, fabs(hd.tip_in), 0, arc_tol), p2 = cl_bool(&P0, &B2, hd.tip_in > 0 ? 0 : 2); cl_free(&B2); cl_free(&P0); P0 = p2; }
        CPaths FB = P0; P0 = (CPaths){ 0 };
        if (FB.n && Fin != 0.0) { CPaths o = cl_offset_nz(&FB, -Fin, arc_tol); cl_free(&FB); FB = o; }  /* the Voronoi inset by the flat radius */
        /* kind 4 pocket = weave 2 with the edge pushes (ha 3.2.1), and the tool must be free at zA (kind 1, ha 3.2.2-3) */
        CPaths T = FB.n ? cl_bool(&FB, &FA, 2) : (CPaths){ 0 };
        /* EnableTrimToBoundaries (FUN_1802ef450, ha 3.1 step 1): the ConstraintBoundaries plan of FUN_18007d7c8 mk l.92874-92915 = Bounding Box
           Plan 0x1425 (no containment chains; style 3 sets no OffsetDistance, FUN_180071120 mk l.86896 is style 0 only) or the chains' Boundaries */
        if (T.n) { CPaths t2 = cl_bool(&T, &cont, 1); cl_free(&T); T = t2; }
        cl_free(&WA); cl_free(&WAe); cl_free(&BW); cl_free(&wall); cl_free(&tip);
        CPaths FR = FA.n ? cl_bool(&cont, &FA, 2) : cl_bool(&cont, NULL, 0);   /* (FA = what is blocked) what the tool reaches at this flat's Z: the toolpaths' regions (hz_toolpaths) */
        cl_free(&FA); cl_free(&FB);
        double zc = fl[k].zhi + c;   /* the pass Z: slice +0x2d8 (= the kept band's z_hi, hz l.15209) -> FUN_180406b00's param_7 -> the drop object's Z +0x5c0 (hz l.8985; FUN_180407c10 passes param_1[0x286][0x5b]); oracle at c = 0: ha 9.2 */
        if (cam3d_debug) fprintf(stderr, "  flat %.5f: region %d loops, area %.5f\n", zc, T.n, T.n ? cl_total_area(&T) : 0.0);
        if (!T.n || cl_total_area(&T) < 1e-12) { cl_free(&T); cl_free(&FR); continue; }
        AreaMillPasses ps;
        char verr[200] = "";
        int vp = !getenv("MCAM_HZ_GRID") && hz_vor_passes(&T, metric ? 1.0 : 25.4, D, sxy, tol, mn, mx, &ps, verr, sizeof verr);
        if (!vp && verr[0] && cam3d_debug) fprintf(stderr, "  flat %.5f: the Voronoi passes refused (%s): the grid passes\n", zc, verr);
        if (!vp && !area_mill_passes(&T, mn, mn, mx - mn, 0.0, arc_tol, unit, &ps)) { cl_free(&T); cl_free(&FR); continue; }
        if (dump) { char fn[600]; snprintf(fn, sizeof fn, "%s_%.5f.txt", dump, zc); FILE *o = fopen(fn, "w");
            for (int i = 0; o && i < T.n; i++) { fprintf(o, "T %d\n", T.p[i].n); for (int j = 0; j < T.p[i].n; j++) fprintf(o, "%.6f %.6f\n", T.p[i].xy[2 * j], T.p[i].xy[2 * j + 1]); }
            for (int i = 0; o && i < ps.n; i++) for (int q = 0; q < ps.p[i].loops.n; q++) { CPath *L = &ps.p[i].loops.p[q]; fprintf(o, "P %d %.6f\n", L->n, ps.p[i].t);
                for (int j = 0; j < L->n; j++) fprintf(o, "%.6f %.6f\n", L->xy[2 * j], L->xy[2 * j + 1]); }
            if (o) fclose(o); }
        /* this flat's passes join the op's list: ids made unique over the flats */
        Tls[nlv] = cl_offset_nz(&T, 0.002 * (metric ? 1 : 1 / 25.4), arc_tol); lvz[nlv] = zc; Frs[nlv] = FR;
        double *rd = malloc(sizeof(double) * (size_t)(ps.n + 1));   /* the diameter of the pass' region: the smallest outer loop of T around it, or that it lies on (below, Skip pockets) */
        for (int i = 0; i < ps.n; i++) { const CPath *l0 = ps.p[i].loops.n ? &ps.p[i].loops.p[0] : NULL; int own = -1; double oa = 0; rd[i] = 1e300;
            for (int a = 0; l0 && l0->n && a < T.n; a++) { double ar = cl_area(&T.p[a]);
                if (ar > 0 && (pip(&T.p[a], l0->xy[0], l0->xy[1]) || path_dist(&T.p[a], l0->xy[0], l0->xy[1]) <= tol) && (own < 0 || ar < oa)) { own = a; oa = ar; } }
            if (own >= 0) rd[i] = area_mill_curve_diameter(&T.p[own]); }
        cl_free(&T);
        all.p = realloc(all.p, sizeof(AreaMillPass) * (size_t)(all.n + ps.n));
        int idb = 0; for (int i = 0; i < all.n; i++) if (all.p[i].id >= idb) idb = all.p[i].id + 1;
        for (int i = 0; i < ps.n; i++) { AreaMillPass q = ps.p[i]; q.rdia = rd[i]; if (q.id >= 0) q.id += idb; if (q.below >= 0) q.below += idb; for (int x = 0; x < q.nxbelow; x++) q.xbelow[x] += idb; q.lev = nlv; all.p[all.n++] = q; }
        all.cap = all.n; free(ps.p); free(rd); nlv++;
    }
    /* the order: Horizontal Linking Plan 0x144c runs the Area Clearance FragOrderer (am_order, area_mill.md 11.15) over the passes of all the flats at once - not level by
       level - from LinkStartX / Y (no start point: -9999 / -9999 op units, mcmsurf ms l.18086-18103). mchmm.dll on RASTER.mcam op 2 with mckernel's parameters
       (hmm_macro.py, mk l.89475-89640): area_mill.md 11.57. ProfileLinkRadius = MinOffset / 4 when <= 0.5 mm / 0.019685 in (mk l.89612-89625). */
    if (all.n) {
        double plr0 = 0.25 * mn, plr = plr0 <= (metric ? 0.5 : 0.019685) ? plr0 : fmax(0.5 * unit, plr0);
        /* the multi-level FragOrderer (cam3d_finish.c ar_order, 11.84): on RASTER.mcam op 2 (tools/tests/area3d_order.py) the Z 0 flat's
           sequence is the DLL's up to the 24th of its 74 passes (am_order: 3), then differs. What blocks is decoded (area_mill.md 11.99: the toolpaths directly above, ar_order's ANCB 0); which toolpath counts as "above" a flat is NOT DECODED */
        ArP *H = calloc((size_t)all.n, sizeof(ArP)); int *ord = malloc(sizeof(int) * (size_t)all.n); char *hpar = NULL;
        for (int i = 0; i < all.n; i++) { int lv = all.p[i].lev, r = 0; for (int k = 0; k < nlv; k++) if (lvz[k] > lvz[lv]) r++;   /* the level's rank, highest 0 */
            H[i] = (ArP){ all.p[i].loops.p[0], all.p[i].id, all.p[i].below, all.p[i].xbelow, all.p[i].nxbelow, 0, r, lvz[lv] }; }
        CPaths Fr[512];   /* by rank */
        for (int k = 0; k < nlv; k++) { int rk = 0; for (int j = 0; j < nlv; j++) if (lvz[j] > lvz[k] || (lvz[j] == lvz[k] && j < k)) rk++; Fr[rk] = Frs[k]; }
        int htp = hz_toolpaths(H, all.n, Fr, nlv, unit, &hpar);
        ar_order(H, all.n, hpar, htp, 0, 0, -9999.0, -9999.0, fp, 3.0 * plr, 2.0 * mn * 1.1, ord, NULL);
        AreaMillPass *np = malloc(sizeof(AreaMillPass) * (size_t)all.n);
        for (int i = 0; i < all.n; i++) np[i] = all.p[ord[i]];
        free(all.p); all.p = np; all.cap = all.n;
        if (getenv("MCAM_AR_ORDER")) for (int i = 0; i < all.n; i++) { const CPath *c = &all.p[i].loops.p[0]; double u = metric ? 1 : 25.4, bb[4] = { 1e300, 1e300, -1e300, -1e300 };   /* testing */
            for (int v = 0; v < c->n; v++) { bb[0] = fmin(bb[0], c->xy[2 * v]); bb[1] = fmin(bb[1], c->xy[2 * v + 1]); bb[2] = fmax(bb[2], c->xy[2 * v]); bb[3] = fmax(bb[3], c->xy[2 * v + 1]); }
            fprintf(stderr, "arpass %d z %.5f tp 0 par 0 box %.5f %.5f %.5f %.5f area 0 p0 0 0\n", i, lvz[all.p[i].lev] * u, bb[0] * u, bb[1] * u, bb[2] * u, bb[3] * u); }
        free(H); free(ord); free(hpar);
        /* Skip pockets smaller than: the linker FUN_180193bf0 (decomp/hmm_linker.c l.2442-2460) links a Horizontal Area pass (type 0x13fa) only when MinProfileDiameter < FUN_18027b0b0(pass), the
           diameter of the region's boundary loop (as 2D Area Clearance, cam2d_area.c gen_area_hmm; area_mill.md 11.9). It is asked when the pass' turn comes, so the order is that of all the
           passes. mchmm.dll on RASTER.mcam op 2 (0.20625 in): the 4 pockets it plans but does not cut; tools/tests/horiz_skip.sh. area_mill.md 11.103 */
        if (skip > 0) { int w = 0, n0 = all.n;
            for (int i = 0; i < all.n; i++) { if (all.p[i].rdia <= skip) { if (getenv("MCAM_AR_ORDER")) fprintf(stderr, "ardrop %d\n", i); cl_free(&all.p[i].loops); } else all.p[w++] = all.p[i]; }
            all.n = w;
            if (!w) { area_mill_passes_free(&all); for (int i = 0; i < nlv; i++) { cl_free(&Tls[i]); cl_free(&Frs[i]); } cl_free(&box); cl_free(&cont); c3_mesh_free(&M);
                snprintf(op->error, sizeof op->error, "nothing to cut: every pocket (%d passes) is smaller than Skip pockets smaller than %g (McHmm FUN_180193bf0)", n0, skip); return 0; }   /* message: ours, as HST-AREA-c */ }
        for (int k = 0; k < nlv; k++) cl_free(&Frs[k]);
    }
    {
        AreaMillPasses ps = all;
        if (dump) { char fn[600]; snprintf(fn, sizeof fn, "%s.order", dump); FILE *o = fopen(fn, "w");   /* testing: the passes in the cutting order */
            for (int i = 0; o && i < ps.n; i++) { const CPath *L = &ps.p[i].loops.p[0]; fprintf(o, "P %d %.6f\n", L->n, lvz[ps.p[i].lev]); for (int j = 0; j < L->n; j++) fprintf(o, "%.6f %.6f\n", L->xy[2 * j], L->xy[2 * j + 1]); }
            if (o) fclose(o); }
        /* depth cuts (ha 3.3): CAxiallyOffsetPassesPlan, mckernel sets NumberOfOffsets and Stepdown only (mk l.93456-93500), ByOffset is the plan's default
           `PlanTypeNumber(MachiningPassesIn) != 0x147a` = true for 0x143a (gA l.404-414): FUN_18031f660 cuts each pass N + 1 times, i = N .. 0, before the next pass
           (gA l.880-890), at z + i x Stepdown (FUN_18031f160 -> CTessToolpath vtable +0x58 -> FUN_1804a7c60 decomp/proj/h3.c l.584 / l.723: z' = z + k s, raised) */
        int nrep = ndc >= 1 ? ndc : 0;
        for (int i = 0; i < ps.n; i++) for (int q = 0; q < ps.p[i].loops.n; q++) {
            CPath *L = &ps.p[i].loops.p[q]; if (L->n < 3) continue;
            if (ps.p[i].t == 0.0) {   /* ours: several grid components of one region each return its boundary pass t = 0 (area_mill_passes) - cut it once */
                int dup = 0;
                for (int i2 = 0; i2 < i && !dup; i2++) if (ps.p[i2].t == 0.0 && ps.p[i2].lev == ps.p[i].lev) for (int q2 = 0; q2 < ps.p[i2].loops.n; q2++) {
                    const CPath *O = &ps.p[i2].loops.p[q2];
                    if (O->n == L->n && !memcmp(O->xy, L->xy, sizeof(double) * 2 * L->n)) { dup = 1; break; } }
                if (dup) continue; }
            for (int rep = nrep; rep >= 0; rep--) {
                double z = lvz[ps.p[i].lev] + rep * dstep, z0 = z + 0.1 * (metric ? 1 : 1 / 25.4);
                CPath W = { malloc(sizeof(double) * 2 * L->n), L->n }; memcpy(W.xy, L->xy, sizeof(double) * 2 * L->n);
                if (conventional) reverse_loop(&W);
                /* ours (as gen_arearough, hst3d_port_plan.md 9): closed passes, am_ramp entries, SAFE links */
                if (down) { V3 e = lastp(b); rotate_to(&W, e.x, e.y); }
                if (down && fabs(lastp(b).z - z) < 1e-9 && seg_inside(&Tls[ps.p[i].lev], lastp(b).x, lastp(b).y, W.xy[0], W.xy[1])) mv(b, 0, W.xy[0], W.xy[1], z, feed);
                else { if (down) { V3 e = lastp(b); mv(b, 1, e.x, e.y, fp, 0); }
                    mv(b, 1, W.xy[0], W.xy[1], fp, 0); mv(b, 1, W.xy[0], W.xy[1], z0, 0);
                    am_ramp(b, &W, z0, z, R, ramp_deg, plunge); }
                cut_loop(b, &W, z, feed); down = 1; npass++; free(W.xy);
            }
        }
        area_mill_passes_free(&ps); for (int i = 0; i < nlv; i++) cl_free(&Tls[i]);
    }
    cl_free(&box); cl_free(&cont); c3_mesh_free(&M);
    if (!npass || !b->n) { snprintf(op->error, sizeof op->error, "nothing to cut (%d flats)", nfl); return 0; }
    { V3 e = lastp(b); mv(b, 1, e.x, e.y, p->clearance > fp ? p->clearance : fp, 0); }
    return 1;
}
