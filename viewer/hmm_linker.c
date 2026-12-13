/* hmm_linker.c - the general HST linker (McHmm EvaGeneralLinkerPlan, mchmm.dll; Evaluate FUN_1803a0c50): the shared linker code of the HST
 * finishing (and, from the Area agent, roughing) styles. The API: hmm_linker.h. Decode history: formats/hst_linker.md.
 * Part of the cam2d.c unity build: included by cam3d_finish.c (after the C3Chk declarations, before the passes code), so everything here is
 * static and may use cam2d.c's MB / Move, cam3d_rough.c's C3Mesh and the forward declarations of hmm_linker.h.
 * Moved here unchanged on 2026-12-10 (branch hst-linker3d) from cam3d_finish.c (its lines 28-1021) and cam3d_hstlink.c (now the lead attempts
 * section below); behaviour unchanged (goldens identical).
 * Sections, in order:
 *   1. retract link / first approach / final exit, LinkRetractStyle 2, vertical leads, the lead test (c3_lk_*, c3_lc_*)
 *   2. the retract leads' attempts when a lead rises (hl_*; formerly cam3d_hstlink.c)
 *   3. the stay-down link with a surface ramp, kind 3 / kind 1 (C3StayDown, c3_sd_*, c3_staydown)
 *   4. LinkZClearance (FUN_1801990c0, c3_lk_pathz), the trims, c3_link / c3_link_end
 *   5. c3_emit_run: one pass with its link
 * Area Mill parts (kind 2 / 4, the Area agent) go in their own marked section at the end. */
#include "hmm_linker.h"
/* The general HST linker's retract link, first approach and final exit with LinkRetractStyle 2 and the vertical leads (formats/hst_linker.md 13, 14;
   hk = decomp/hmm_linker.c, x2 = decomp/hmm_linker_x2.c, ko / ko2 = decomp/mccore_ko*.c, mk = decomp/mckernel_all.c, dis = objdump of mchmm.dll).
   Ported for Raster only (gen_raster sets it):
   - the link kind is 2 (retract) when the XY gap prev end -> next start is >= LinkMaxStayOnSurface (FUN_1801c05c0 hk l.33551);
   - lead-in at the pass start S (FUN_18019e010 hk l.10195-10213): R = LinkVerticalLeadInRadius (record 0x1348, mk l.89259-89270), a = the descent angle
     atan(-Tz / |Txy|) of the pass's 3D tangent T at S (hk l.2984-3013; the clamp +0x1198 = DAT_1809bf1a0 x 0.5 is a run-time constant: ours refuses
     |a| > 87.73 deg, the largest slope measured unclamped on RESTPASSES op 19 - MaxRampAngle +0x11e0 is 0 for Raster as measured: every stored lead-in
     follows the pass slope, hst_linker.md 14.1), dir = Txy / |Txy|, h = R sin a, centre C = S + dir h at S.z + sqrt(R^2 - h^2), top = C - dir R;
   - lead-out at the pass end E (hk l.10165-10185, exit caller hk l.5355-5402): R = LinkVerticalLeadOutRadius (record 0x1350), b = atan(Tz / |Txy|) of
     the end tangent, h = R sin b, C = E - dir h at E.z + sqrt(R^2 - h^2) (the base Z FUN_18019ab50 + param_13 = E.z: FUN_18019ab50 is 0 without a
     horizontal lead, hk l.7014-7060; Raster has none - mckernel's style-4 branch writes no HorizontalLead*, mk l.89903-90011), top = C + dir R;
   - each lead is kept only when FUN_18019a6a0 (hk l.6838, dis 18019a6a0-18019a7c4) returns 0: a connect P2.xy -> P4.xy (lead-in: P2 = top, P4 = S;
     lead-out: P2 = E, P4 = top; P3 = C), layers 0, mode 1, wander off, node base Z = P3.z - 1.1 |P2 - P3|, nodes at max(base, drop + ToolThicknessZ)
     (FUN_1801d2a10 x4 l.57-174), split at XY midpoints while the XY length > StepMinHorizontalChange and the dropped middle is farther than
     StepMachTolerance from the chord (FUN_180007fd0 / FUN_1801cd970, mode 1); 1 when a node is at or above P3.z or the squared distance from P3 to a
     segment (FUN_18005ab30) is < |P2 - P3|^2. Strictly on our own values (N13-21). FUN_1801cea60 may remove nodes afterwards (NOT DECODED): ours
     decides only when the full polyline and the bare chord agree; a lead that is blocked (1: rotation / straight fallback NOT DECODED) or undecided
     keeps the SAFE link (ours, labelled);
   - the arcs are written as lines by mccore FUN_1809187f0 (ko2 l.240-330): n = ceil(sweep / acos((r - 0.45 cut tol) / r)) equal angle steps, cut tol
     = record 0x12a0 (FUN_180919b70 ko l.439);
   - exit: the lead-out arc, a pure-Z move up by LinkRampHeightOffset (feed plane record 0x190; FUN_1801dab60 x2 l.1041-1160; measured on every Raster
     exit), both at the feed; then rapid up to h; approach: rapid to (top, h), rapid down to top + LinkRampHeightOffset, a pure-Z move down to the top and
     the lead-in arc at the plunge rate (measured, hst_linker.md 13.3: approach moves at the plunge rate, exit moves at the feed);
   - h (FUN_1801990c0 x2 l.5881-5935, LinkRetractStyle 2 = record 0x16c4): LinkZClearance = the clearance (record 0x170) when it is on (0x179) and
     absolute (0x178 = 0) (mk l.89177-89205; the tool term FUN_180096984 subtracted there was 0 on every stored style-2 retract, 138 / 138 at the clearance,
     hst_linker.md 13.2), or the layer-0 path height + 1 mm when that is higher; ours: the path (the drop along the straight XY segment between the two
     lifted tops) must stay 1 mm below the clearance, else (the reduce's sampling NOT DECODED) the link keeps SAFE. A clearance that is off or
     incremental (LinkSafeZ's default RoundUp, NOT DECODED) keeps SAFE. */
typedef struct {
    double rin, rout, off, tol, clr, mm;             /* lead radii, LinkRampHeightOffset, the cut tolerance, LinkZClearance, 1 mm in op units */
    double hmin, smt, maxstay;                       /* StepMinHorizontalChange, StepMachTolerance (the test connect's subdivision), LinkMaxStayOnSurface */
    double (*zdrop)(void *ctx, double x, double y); void *zctx;
    int have; double end[3], dir[3];                 /* the previous pass's end and unit 3D tangent there */
    int nret, nsafe, nblock;                         /* links / approaches / exits ported, kept SAFE, of which blocked by the lead test */
    /* the connect's step criteria (FUN_180252d90's block, plan +0xcb8.., set at mchmm.dll 1802eb7b6-1802ebb76) and the linker's tool profile (+0x208,
       read by FUN_180252a70 through +0xcf0: [0] tr0, [1] trc, [3] tfl), mm; zdrop = the linker's layer-0 drop with that profile (gen_raster) */
    double maxh, maxv, tr0, trc, tfl;
    int ncc, ncut, ndrop;                            /* the lead check's calls (FUN_1801ce270 / FUN_1801cc840 / FUN_1801cf7b0), for the trace comparison */
    int npz_ce, npz_drop;                            /* FUN_1801990c0's calls (FUN_1801ce270 / FUN_1801cf7b0) */
    /* the retract leads' attempts when a lead rises (section 2 below): LinkTrimmingStyle (0x1b1c), LinkMaxAllowedTrimming (plan +0x1110, mm), the
       connect's +0x200 = (float) LinkTrimMinOverlapDiff (plan +0x110c, mm); the previous pass (its points, mm) for the exit's FUN_1801dbf80 */
    int tstyle; double maxtrim, r200;
    double *pp; int ppn, ppcap;
    int nfit, nvert, ntrim;                          /* FUN_180171b50 fits, vertical leads emitted, pass trimmings (FUN_1801a44a0 / 1801a47b0) emitted */
    int tin; double tinv;                            /* the next pass starts trimmed by the 3D length tinv (the approach's FUN_1801a44a0, c3_emit_run) */
} C3Link;
typedef struct { double *p; int n, cap; } C3Pl;
static void c3_pl_add(C3Pl *q, double x, double y, double z) {
    if (q->n == q->cap) { q->cap = q->cap ? 2 * q->cap : 16; q->p = realloc(q->p, sizeof(double) * 3 * q->cap); }
    q->p[3 * q->n] = x; q->p[3 * q->n + 1] = y; q->p[3 * q->n + 2] = z; q->n++;
}
static double c3_lk_node(const C3Link *lk, double x, double y, double base) { double d = lk->zdrop(lk->zctx, x, y); return d > base ? d : base; }
static void c3_lk_split(const C3Link *lk, C3Pl *q, const double *a, const double *b, double base, int depth) {
    double dx = b[0] - a[0], dy = b[1] - a[1];
    if (depth < 30 && dx * dx + dy * dy > lk->hmin * lk->hmin) {
        double m[3] = { a[0] + 0.5 * dx, a[1] + 0.5 * dy, 0 }; m[2] = c3_lk_node(lk, m[0], m[1], base);
        double ex = dx, ey = dy, ez = b[2] - a[2], ee = ex * ex + ey * ey + ez * ez;
        double v = ee == 0.0 ? 0.0 : ((m[0] - a[0]) * ex + (m[1] - a[1]) * ey + (m[2] - a[2]) * ez) / ee; v = v < 0 ? 0 : v > 1 ? 1 : v;
        double fx = m[0] - (a[0] + v * ex), fy = m[1] - (a[1] + v * ey), fz = m[2] - (a[2] + v * ez);
        if (fx * fx + fy * fy + fz * fz > lk->smt * lk->smt) { c3_lk_split(lk, q, a, m, base, depth + 1); c3_lk_split(lk, q, m, b, base, depth + 1); return; }
    }
    c3_pl_add(q, b[0], b[1], b[2]);
}
static double c3_seg_d2(const double *P, const double *A, const double *B) {     /* FUN_18005ab30: squared distance point -> segment */
    double ex = B[0] - A[0], ey = B[1] - A[1], ez = B[2] - A[2], ee = ex * ex + ey * ey + ez * ez;
    double t = ee == 0.0 ? 0.0 : ((P[0] - A[0]) * ex + (P[1] - A[1]) * ey + (P[2] - A[2]) * ez) / ee;
    if (t >= 1.0) { double y = P[1] - B[1], x = P[0] - B[0], z = P[2] - B[2]; return y * y + x * x + z * z; }
    if (t <= 0.0) { double y = P[1] - A[1], x = P[0] - A[0], z = P[2] - A[2]; return y * y + x * x + z * z; }
    double x = P[0] - (A[0] + t * ex), y = P[1] - (A[1] + t * ey), z = P[2] - (A[2] + t * ez); return x * x + y * y + z * z;
}
static int c3_lk_hit(const double *pl, int n, const double *P3, double r2) {
    for (int k = 0; k + 1 < n; k++) {
        const double *A = pl + 3 * k, *B = pl + 3 * (k + 1);
        if (P3[2] <= A[2] || P3[2] <= B[2] || c3_seg_d2(P3, A, B) < r2) return 1;
    }
    return 0;
}
/* FUN_18019a6a0: 0 clear, 1 blocked, -1 undecided (the node removal FUN_1801cea60 could change the answer) */
static int c3_lk_test(const C3Link *lk, const double *P2, const double *P3, const double *P4) {
    double x = P2[0] - P3[0], y = P2[1] - P3[1], z = P2[2] - P3[2], r2 = x * x + y * y + z * z;
    double base = P3[2] - sqrt(r2) * 1.1;
    double a[3] = { P2[0], P2[1], c3_lk_node(lk, P2[0], P2[1], base) }, b[3] = { P4[0], P4[1], c3_lk_node(lk, P4[0], P4[1], base) };
    C3Pl q = { 0 }; c3_pl_add(&q, a[0], a[1], a[2]); c3_lk_split(lk, &q, a, b, base, 0);
    double ch[6] = { a[0], a[1], a[2], b[0], b[1], b[2] };
    int full = c3_lk_hit(q.p, q.n, P3, r2), bare = c3_lk_hit(ch, 2, P3, r2);
    if (getenv("MCAM_LK_DEBUG")) { fprintf(stderr, "lk test P2 %.6f %.6f %.6f P3 %.6f %.6f %.6f P4 %.6f %.6f %.6f r2 %.17g base %.6f full %d bare %d\n", P2[0], P2[1], P2[2], P3[0], P3[1], P3[2], P4[0], P4[1], P4[2], r2, base, full, bare);
        for (int k = 0; k < q.n; k++) fprintf(stderr, "   node %.6f %.6f %.6f d2 %.17g\n", q.p[3 * k], q.p[3 * k + 1], q.p[3 * k + 2], k + 1 < q.n ? c3_seg_d2(P3, q.p + 3 * k, q.p + 3 * k + 3) : 0.0); }
    free(q.p);
    return full == bare ? full : -1;
}
/* the arc C + r (cos t u + sin t v), t = 0 .. sw, as mccore writes it (n equal steps, the last point exactly `last`) */
static void c3_lk_arc(const C3Link *lk, MB *b, const double *C, const double *u, const double *v, double r, double sw, const double *last, double feed) {
    double st = acos((r - lk->tol * 0.45) / r); int n = st > 0 ? (int)ceil(sw / st) : 1; if (n < 1) n = 1;
    for (int k = 1; k <= n; k++) {
        if (k == n) { mv(b, 0, last[0], last[1], last[2], feed); break; }
        double t = sw * k / n, c = cos(t), s = sin(t);
        mv(b, 0, C[0] + r * (c * u[0] + s * v[0]), C[1] + r * (c * u[1] + s * v[1]), C[2] + r * (c * u[2] + s * v[2]), feed);
    }
}
/* For Raster (HorizontalLeadIn / OutRadius 0x1afd / 0x1b32 not written by mckernel's style-4 branch, plan default <= 0: linker +0x11f0 / +0x11f8,
   hl l.4904-4907) Mastercam does NOT run FUN_18019e010 / the lead test FUN_18019a6a0: FUN_180194140 (first approach, hk l.2572-3513: FUN_18019e010
   only when +0x11f0 > 0, hk l.2892-3045), FUN_180197b80 (exit, hk l.5300-5400) and FUN_1801a1d70 (retract, hk l.11975-12075, +0x11f8 / +0x11f0) take
   the connect path instead: FUN_1801d1e70 + FUN_1801db250 (approach) / FUN_1801dab60 (exit), whose lead nodes FUN_1801db820 make the vertical lead
   arcs (traced with peloader HMM_TRACE on PARALLELSTEEP op 5: FUN_18019e010 / FUN_18019a6a0 0 calls, FUN_1801db250 1, FUN_1801dab60 1;
   hst_linker.md 19.3). That path's collision steps (FUN_1801d7450: the drop at the connect's layer FUN_1801cf7b0, FUN_1801cece0, FUN_1801e0ee0,
   FUN_1801d9330) are DECODED for the first approach and the final exit (c3_lc_lead below, hst_linker.md 20); per user decision N13-29 a lead
   whose check takes a not-ported branch (a rise), and every retract-link lead (FUN_1801a1d70, not traced), falls back to the SAFE link
   (labelled; counted as "blocked"). c3_lk_test (FUN_18019a6a0) runs for the Waterline retract's vertical leads (wl_retract, hst_linker.md 30). */
/* the lead geometry at a pass point P with unit 3D tangent T (in: the start, descent; out: the end, rise); 0 = refused */
typedef struct C3LeadS { double C[3], top[3], dir[2], a; } C3Lead;
static int c3_lk_lead(const double *P, const double *T, double R, int in, C3Lead *L) {
    double txy = sqrt(T[0] * T[0] + T[1] * T[1]);
    if (!(txy > 0)) return 0;
    L->dir[0] = T[0] * (1.0 / txy); L->dir[1] = T[1] * (1.0 / txy);                     /* as hk l.10137-10142: x (1 / |Txy|) */
    L->a = atan((in ? -T[2] : T[2]) / txy);
    if (fabs(L->a) > 87.73 * M_PI / 180) return 0;                           /* the clamp +0x1198 is a run-time constant: refused beyond the measured range */
    double h = R * sin(L->a), w = R * R - h * h, zc = w > 0 ? sqrt(w) : 0.0, sg = in ? 1.0 : -1.0;
    L->C[0] = P[0] + sg * L->dir[0] * h; L->C[1] = P[1] + sg * L->dir[1] * h; L->C[2] = P[2] + zc;
    L->top[0] = L->C[0] - sg * L->dir[0] * R; L->top[1] = L->C[1] - sg * L->dir[1] * R; L->top[2] = L->C[2];
    return 1;
}
/* The connect path's collision handling for a Raster lead (N13-29's condition; formats/hst_linker.md 20). Traced with peloader HMM_TRACE (:l = the
   connect's node lists) on PARALLELSTEEP op 5 and RESTPASSES op 18: the approach FUN_1801db250 -> FUN_1801db570 -> FUN_1801db820 (x8 l.5-217) puts
   two nodes before the pass start S: the lead top T and the arc centre C (node flag 2), [T, C, S]; the exit FUN_1801dab60 -> FUN_1801daf90 ->
   FUN_1801da4a0 the mirror after the pass end E, [E, C, T]. FUN_1801d7450 (x8 l.587-694) then:
   - drops T (FUN_1801cf7b0 at layer +0x98 = 0: FUN_1801cf500 x4 l.247-294, the CToolDropPos FUN_180222920 from z - ToolThicknessZ, z = max(z, drop +
     ToolThicknessZ) = our zdrop; the +0x88 region path / +0x1280 model are not taken on Raster: FUN_1803a4820 0 calls traced; the +0x7c0
     protect model only with check surfaces: FUN_1803a46d0, in our zdrop, raster_zdrop_mm). If T rises, FUN_1801d7450 removes its neighbour (l.627-636) - that path is NOT DECODED here: SAFE;
   - refines the arc in FUN_1801cece0 (x10 l.1-209, the flag-2 branch): for the arc (a, C, b) (a = the node before C, b = the one after)
     FUN_1801ce270(a, b) (x5 l.1880-2093: the XY gap is not 0 and the connect's +0x88 is 0, so it is FUN_180252d90(+0x50 block, a, b), below) set,
     or the XY angle a-C-b over 90 deg (the dot product of (a - C).xy and (b - C).xy < 0, C not flagged 4), splits at the arc midpoint
     (FUN_1801cc840 x5, its +0x88 = 0 branch); else the arc midpoint (FUN_180060d70 with flag 0) is dropped and a rise splits too.
     FUN_1801cc840 drops the midpoint M (FUN_180060d70(a, C, b, |b - C|, C's flag 4)); if M does not rise it inserts [copy of C, M] before C
     (two arcs a-C'-M, M-C-b, processed again from a); if M rises it moves the arc / sets the "lifted" flag (+0xc8) - NOT DECODED here: SAFE;
   - FUN_1801d0240 removes the nodes flagged 0x80 (none without a rise), FUN_1801e0ee0 (x10 l.214-373) merges consecutive arcs of the same
     orientation (FUN_1801cfda0: both flag 2, the same flag 4) - the split arcs merge back into the one lead arc - and FUN_1801d9330 (x10 l.370-490)
     returns 0 when the highest node is the lead node T followed by the arc whose far end is S / E: then FUN_1801d7450 returns 1, FUN_1801d91e0
     finds the three nodes unchanged and FUN_1801db570 / FUN_1801daf90 keep the lead (the emission FUN_180192510 writes it). Otherwise
     FUN_1801d87b0 / FUN_1801d76a0 (not reached on ops 5 / 18) - NOT DECODED here: SAFE.
   So without a rise the lead is the plain vertical lead arc; with a rise (the DLL's own branches above) the lead keeps SAFE. Checked node by node
   against the DLL (MCAM_LK_DEBUG prints the calls): ops 5 / 18, approach and exit, every FUN_1801ce270 / FUN_1801cc840 / FUN_1801cf7b0 call and
   its midpoint (hst_linker.md 20). */
/* FUN_180252a70 (dis 180252a70-180252d86): the squared deviation used by FUN_180252d90's tolerance test for an XY gap^2 d2 and a Z gap dz >= 0 of the
   linker's tool (+0x208: [0] tr0, [1] trc, [3] tfl) */
static double c3_lc_dev2(const C3Link *lk, double d2, double dz) {
    if (dz == 0.0) return 0.0;
    double r = lk->trc, f = lk->tfl, h = sqrt(d2), L = r == 0.0 ? -1.0 : sqrt(dz * dz + d2), q = r == 0.0 ? 0.0 : r / L;
    double x9 = q * dz + f, x7 = -(q * h), w, x5, x6;
    if (h < r) { double t = r - h; w = sqrt(r * r - t * t); }
    else if (h < f * 2.0 + r) w = r;
    else { double t = lk->tr0 * 2.0 - h; if (!(t > 0.0)) t = 0.0; double u = r - t, v = r * r - u * u; w = v > 0.0 ? sqrt(v) : 0.0; }
    if (dz >= w) { x6 = lk->tr0; x5 = dz - w; }
    else {
        double t = r - dz, w2 = sqrt(r * r - t * t);
        if (h < w2) {
            double v = r * r - (L * 0.5) * (L * 0.5), g = sqrt(v) / L;
            x6 = h * 0.5 + f + g * dz; x5 = dz * 0.5 - g * h;
        } else if (h > f * 2.0 + w2) {
            double h2 = h - f * 2.0, L2 = sqrt(h2 * h2 + dz * dz), v = r * r - (L2 * 0.5) * (L2 * 0.5), g = (v > 0.0 ? sqrt(v) : 0.0) / L2;
            x6 = h2 * 0.5 + f + g * dz; x5 = dz * 0.5 - g * h2;
        } else { x6 = f + w2; x5 = dz - r; }
    }
    double sp = ((x6 - x9) * h + (x5 - x7) * dz) / (h * h + dz * dz);
    if (sp < 0.0 || sp > 1.0) sp = 0.5;
    double a = sp * h + x9 - x6, b = sp * dz + x7 - x5;
    return b * b + a * a;
}
/* FUN_180252d90 (dis 180252d90-180252e95): 1 = the chord a-b needs a split. Block: +0 StepMinHorizontalChange 0x1acf, +0x10 StepMachTolerance 0x1acc,
   +0x18 MaxHorizontalStepChange 0x1bd9, +0x20 StepContactPointChordChange 0x1ace, +0x28 StepMaxVerticalChange 0x1b3b (-1 = off). The +0x20 test
   FUN_1802529d0 compares the two points' contact normals (FUN_1802538d0 of the point's contact code +0x20); the lead nodes carry code 0 (traced on
   ops 5 / 18: FUN_1801db820 / FUN_1801cc840 write 0, the pass ends too), which gives the same normal for both points: never set for them. */
static int c3_lc_chord(C3Link *lk, const double *a, const double *b) {
    lk->ncc++;
    double dx = b[0] - a[0], dy = b[1] - a[1], d2 = dx * dx + dy * dy;
    if (d2 == 0.0) return 0;                                                   /* FUN_1801ce270 x5 l.1884-1889 */
    if (!(d2 > lk->hmin * lk->hmin)) return 0;
    if (lk->maxh != -1.0 && d2 > lk->maxh * lk->maxh) return 1;
    double dz = fabs(a[2] - b[2]);
    if (lk->maxv != -1.0 && dz > lk->maxv) return 1;
    return lk->smt != -1.0 && c3_lc_dev2(lk, d2, dz) > lk->smt * lk->smt;
}
/* FUN_180060d70 (dis 180060d70-180060f00) with FUN_18005c730 (the mean of a and b): the arc a-C-b's midpoint at radius r from C */
static void c3_lc_mid(const double *a, const double *C, const double *b, double r, int up, double *o) {
    double m[3] = { (a[0] + b[0]) * 0.5, (a[1] + b[1]) * 0.5, (a[2] + b[2]) * 0.5 };
    double x = m[0] - C[0], y = m[1] - C[1], z = m[2] - C[2], d = sqrt(x * x + y * y + z * z);
    if (d >= 0.0001) { double s = r / d, t = 1.0 - s; o[0] = m[0] * s + C[0] * t; o[1] = m[1] * s + C[1] * t; o[2] = m[2] * s + C[2] * t; }
    else { o[0] = C[0]; o[1] = C[1]; o[2] = up ? C[2] + r : C[2] - r; }
}
/* FUN_1801cf7b0 at layer 0 (above): 1 when the node rises */
static int c3_lc_drop(C3Link *lk, double *p) {
    lk->ndrop++;
    double z = lk->zdrop(lk->zctx, p[0], p[1]);
    if (z > p[2]) { p[2] = z; return 1; }
    return 0;
}
static double c3_lc_r(const double *b, const double *C) { double y = b[1] - C[1], x = b[0] - C[0], z = b[2] - C[2]; return sqrt(y * y + x * x + z * z); }
/* FUN_1801cece0's flag-2 branch on the arc a-C-b, with FUN_1801cc840's splits; 0 = no node rose, -1 = a rise (NOT DECODED: SAFE) */
static int c3_lc_arc(C3Link *lk, const double *a, const double *C, const double *b, int depth) {
    int dbg = getenv("MCAM_LK_DEBUG") != NULL;
    int split = c3_lc_chord(lk, a, b);
    if (dbg) fprintf(stderr, "lc ce270 (%.17g %.17g %.17g) (%.17g %.17g %.17g) -> %d\n", a[0], a[1], a[2], b[0], b[1], b[2], split);
    if (!split) {
        if ((a[1] - C[1]) * (b[1] - C[1]) + (a[0] - C[0]) * (b[0] - C[0]) < 0.0) split = 1;   /* the 90 deg rule (C not flagged 4) */
        else {
            double m[3]; c3_lc_mid(a, C, b, c3_lc_r(b, C), 0, m);
            double z0 = m[2]; int up = c3_lc_drop(lk, m);
            if (dbg) fprintf(stderr, "lc cf7b0 (%.17g %.17g %.17g) z0 %.17g -> %d\n", m[0], m[1], m[2], z0, up);
            if (!up) return 0;
            split = 1;
        }
    }
    lk->ncut++;
    /* a stack bound only: the DLL's list walk (FUN_1801cece0) has none. An arc whose end lies a hair past the bottom of the circle (the lead-in
       to S of a pass that rises by ~1e-11, RESTPASSES-like scene s4_check_trim on the DLL's passes) keeps failing the 90 deg rule until the
       halved arcs' ends coincide (dot >= 0), some 60-80 halvings down; the bound of 60 cut that short (SAFE) where the DLL emits the lead */
    if (depth > 2000) return -1;
    double M[3]; c3_lc_mid(a, C, b, c3_lc_r(b, C), 0, M);
    double z0 = M[2]; int up = c3_lc_drop(lk, M);
    if (dbg) fprintf(stderr, "lc cc840 (%.17g %.17g %.17g) z0 %.17g -> %d\n", M[0], M[1], M[2], z0, up);
    if (up) return -1;                                                         /* FUN_1801cc840's rise branches: NOT DECODED */
    if (c3_lc_arc(lk, a, C, M, depth + 1)) return -1;
    return c3_lc_arc(lk, M, C, b, depth + 1);
}
/* the lead check (FUN_1801d7450 for a lead connect; in = 1 the approach [T, C, S], else the exit [E, C, T]): 1 = the plain lead arc is kept,
   2 = FUN_1801d9330 returns 1 and FUN_1801d87b0 / FUN_1801d76a0 follow (the attempts, section 2) with R = |T - C| and d = |S - T|xy taken
   before the drop (x8 l.598-616). That is the case when T rises (FUN_1801d7450 l.627-636 removes C) and also when the arc's refinement rises:
   FUN_1801cc840's rise branch (x5 l.2191ff, connect +0x88 = 0: the dropped midpoint above the undropped one) hands C and the lifted midpoint to
   the connect's virtual +0x18 (code 5) - the arc centre gives way to the lifted point and +0xc8 ("lifted") is set - so no arc whose far end is S
   follows the highest node and FUN_1801d9330 (x10 l.370-490) returns 1; traced on the synthetic case e1's first approach (formats/hst_linker.md
   30): FUN_1801d8240's fits follow. Which nodes the virtual +0x18 leaves is not needed: FUN_1801d87b0 clears them. */
static int c3_lc_lead_r(C3Link *lk, const double *S, const C3Lead *L, int in) {
    double T[3] = { L->top[0], L->top[1], L->top[2] };
    lk->ndrop++;
    double zt = lk->zdrop(lk->zctx, T[0], T[1]);
    if (getenv("MCAM_LK_DEBUG")) fprintf(stderr, "lc lead %s top (%.17g %.17g %.17g) C (%.17g %.17g %.17g) S (%.17g %.17g %.17g) top drop %.17g\n", in ? "in" : "out",
                                         T[0], T[1], T[2], L->C[0], L->C[1], L->C[2], S[0], S[1], S[2], zt);
    if (zt > T[2]) return 2;
    return (in ? c3_lc_arc(lk, T, L->C, S, 0) : c3_lc_arc(lk, S, L->C, T, 0)) == 0 ? 1 : 2;
}
/* (formerly cam3d_hstlink.c) the general HST linker's (EvaGeneralLinkerPlan, mchmm.dll) lead attempts of a retract: what FUN_1801d76a0 does when the
 * vertical lead of a retract link rises (formats/hst_linker.md 24). Follows the lead check (c3_lc_lead / c3_lc_arc) above;
 * shared linker connect code (the plan for the wander FUN_1801dde40 too, which Waterline's linker also reaches) goes here.
 * x1 / x7 / x8 / x10 / x11 / x15 / x16 = decomp/hmm_linker_xN.c (Ghidra DecompAt dumps of mchmm.dll, local), hk = decomp/hmm_linker.c,
 * hc = decomp/hst3d_chop.c, dis = objdump of mchmm.dll.
 *
 * The lead connect of one side (FUN_1801dab60 exit / FUN_1801db250 approach, x2 l.1041-1330): FUN_1801dbf80 (x11 l.2482-3027) first puts the
 * pass's points into the connect - for the approach the next pass from its start S forwards, for the exit the previous pass from its end E
 * backwards: each segment's start point while the XY length walked is below (float connect +0x248 = 2.5, FUN_1801d1e70 x1 l.929) x the lead
 * radius or fewer than three points are in, then the last segment's end (hl_pnodes). The lead nodes (top T, arc centre C) go before S / after E
 * (FUN_1801db820 / FUN_1801da4a0), then FUN_1801d7450 (x8 l.587-694) drops T. When T rises (on a check strip: the traced case) it removes C,
 * the node walk finds no arc after T (FUN_1801d9330 returns 1), FUN_1801d87b0 removes what lies between T and S / E and FUN_1801d76a0
 * (x10 l.526-760) runs with param_7 = the "attempts" flag of FUN_1801d69f0:
 *   - attempts on: FUN_1801d8240 "FindBetterArc" (x11 l.1-175): a bisection on the overlap d (from |S - T|xy / 2, the step halved each round,
 *     at most 10000 rounds, stopping when d < connect +0x200 = (float) LinkTrimMinOverlapDiff, FUN_1801d1e70 arg 10 = plan +0x110c): per round
 *     FUN_180171b50 fits the arc of radius R = |C - T| that leaves the pass at the walked length v (hl_fit), FUN_1801d8ce0 puts its three nodes in
 *     and FUN_1801d8b30 (x11 l.400-481) checks them: the new top dropped (FUN_1801cf7b0) must not rise and the arc's refinement (FUN_1801cece0,
 *     c3_lc_arc) must leave it as it is (FUN_1801e0ee0 / FUN_1801d91e0); a good arc raises d, a bad one lowers it; success stores the trim v
 *     (approach +0x1e8 = v, exit +0x1e0 = -v). Failing that FUN_1801d7b00 (x8 l.219-586) fits with overlap 0 and stores its v the same way
 *     (succeeds when v != 0);
 *   - else (or both failing) without the frag's +0x78 (connect +0x1ca / +0x1c9: never on a Raster pass) and without the connect mode's neighbour
 *     frag (mode +0x50 / +0x48; empty on every traced Raster retract: c45 100 / 100 FUN_1801d76a0 calls) FUN_1801d8630 (x11 l.2395-2480): the
 *     vertical lead - one node at S / E raised by R, trim 0.
 * Only line segments are ported (Raster's passes have no arc points; an arc node in the walk is NOT DECODED here: the caller keeps SAFE). */

/* the pass points FUN_1801dbf80 puts into a lead connect, in the walk's order (q[0] = S or E); the count */
static int hl_pnodes(const double *xyz, int m, int ex, double L, double *q) {
    int n = 0; double len = 0.0;
    const double *last = ex ? xyz + 3 * (m - 1) : xyz;                         /* frag +0x88 / +0xb0: its start / end */
    for (int k = 0; ; k++) {
        if ((L <= len && 2 < n) || k >= m - 1) { memcpy(q + 3 * n, last, sizeof(double) * 3); return n + 1; }
        const double *a = ex ? xyz + 3 * (m - 1 - k) : xyz + 3 * k, *b = ex ? a - 3 : a + 3;
        memcpy(q + 3 * n, a, sizeof(double) * 3); n++; last = b;
        len += sqrt((b[1] - a[1]) * (b[1] - a[1]) + (b[0] - a[0]) * (b[0] - a[0]));
    }
}
/* FUN_180171b50's outputs (x11 / hc l.2431-2560): the trim v (param_1[0]), param_1[1] (c0), the arc's point on the pass side (p6 for the exit,
   p8 for the approach), centre p7 and top; e8 = param_11 */
typedef struct { double v, c0, p6[3], p7[3], p8[3], e8; int cnt; } HlFit;
/* the walker over q[0..n-1] (FUN_1801775c0 / 180177860 / 180177540 / 180177520 for a node list without arc nodes: segment i = q[i] -> q[i+1],
   the walk ends at q[n-2], x15 l.38-135) */
typedef struct { const double *q; int n, i; } HlW;
/* FUN_180172020 (x11 l.486-740, the closed-pass test dis 1801720a0-180172240): walks the segments accumulating the XY length into *acc until the
   segment where acc + its XY length reaches lim = R + (the segment's rise along the walk) x R / its 3D length; *v = the 3D length of the segments
   before it; s100 / sd8 = its points (rev 0: far / near end, rev 1: near / far, as the DLL's local_100 / local_d8); 0 = the walk ran out */
static int hl_walk(HlW *w, double *v, double *s100, double *sd8, int *cnt, double R, double *acc, double *lim, double *d2, int rev) {
    double dir = rev ? 1.0 : -1.0;
    *v = 0.0;
    int fresh = 1;
    for (;;) {
        if (!fresh) {                                                         /* the list's last node in the walk's direction = its first? */
            const double *A = w->q + 3 * (w->n - 1), *B = w->q;
            if (A[0] != B[0] || A[1] != B[1] || A[2] != B[2]) { *v = 0.0; return 0; }
            (*cnt)++; w->i = 0;                                               /* FUN_180177860 */
        }
        const double *s0 = w->q + 3 * w->i, *s1 = s0 + 3;
        const double *p3 = rev ? s0 : s1, *p4 = rev ? s1 : s0;
        memcpy(s100, p3, sizeof(double) * 3); memcpy(sd8, p4, sizeof(double) * 3);
        double dz = p4[2] - p3[2], L;
        *d2 = (p4[1] - p3[1]) * (p4[1] - p3[1]) + (p4[0] - p3[0]) * (p4[0] - p3[0]);
        L = sqrt(dz * dz + *d2);
        int go = 0;
        if (dz == 0.0) { *lim = R; go = 1; }
        else if (0.0 < L) { *lim = dir * dz * (R / L) + R; go = 1; }
        if (go && 0.0 < L) {
            double x = sqrt(*d2) + *acc;
            if (*lim <= x) return 0.0 < *d2;
            *acc = x; *v = L + *v;
        }
        if (w->i == w->n - 2) fresh = 0; else { w->i++; fresh = 1; }
    }
}
/* FUN_1801725b0 (x11 l.741-911), a line segment: the point P at the XY distance lim - acc along it from the walk side; *v += its 3D distance
   from the segment's walk-side end; 1 unless acc was already past lim */
static int hl_point(const double *s100, const double *sd8, double *P, double *v, double lim, double acc, double d2, int rev) {
    int r = 1; double f = 1.0;
    if (acc <= lim) { f = lim - acc; f = rev ? 1.0 - f / sqrt(d2) : f / sqrt(d2); }
    else { if (!rev) f = 0.0; r = 0; }
    if (!(sd8[0] == s100[0] && sd8[1] == s100[1] && sd8[2] == s100[2])) {   /* FUN_18002d030 */
        double g = 1.0 - f;
        P[0] = g * sd8[0] + f * s100[0]; P[1] = g * sd8[1] + f * s100[1]; P[2] = g * sd8[2] + f * s100[2];
    } else memcpy(P, sd8, sizeof(double) * 3);
    const double *b = rev ? s100 : sd8;
    double x = P[0] - b[0], y = P[1] - b[1], z = P[2] - b[2];
    *v = sqrt(y * y + x * x + z * z) + *v;
    if (*v == 0.0) { x = s100[0] - sd8[0]; y = s100[1] - sd8[1]; z = s100[2] - sd8[2]; *v = sqrt(y * y + x * x + z * z); }
    return r;
}
/* FUN_180172950 (x11 l.916-1425) for a line walk: the arc's point at the walk start (out[0..2]) and the walk's unit XY direction (out[3..4]).
   f = FUN_1801725b0's result, a0 = the overlap, acc = the XY length before P's segment, hc / cz = the arc centre's horizontal offset / Z;
   p8 = the pass-side point, *e8 / *c0 as the DLL's param_7 / param_14. 0 = an arc segment (NOT DECODED here) */
static int hl_tangent(double *out, HlW *w, int f, const double *s100, const double *sd8, const double *P, double *e8, double *p8, double a0,
                      double acc, double R, double hc, double cz, double *c0, int rev) {
    w->i = 0;                                                                 /* FUN_180177860 */
    const double *s0 = w->q, *s1 = w->q + 3;
    double dx = s1[0] - s0[0], dy = s1[1] - s0[1], n = sqrt(dy * dy + dx * dx);
    if (n == 0.0) n = 1.0;
    double ux = 1.0 / n * dx, uy = 1.0 / n * dy, d38 = 0.0, rz;
    out[3] = ux; out[4] = uy;
    if (uy * uy + ux * ux == 0.0) { memcpy(out, P, sizeof(double) * 3); return 1; }
    double ex, ey;
    if (!rev) { ex = sd8[0] - P[0]; ey = sd8[1] - P[1]; } else { ex = P[0] - s100[0]; ey = P[1] - s100[1]; }
    double tot = sqrt(ey * ey + ex * ex) + acc;
    int sg = sd8[2] < s100[2] ? 1 : -1;
    if (!rev) sg = -sg;
    *e8 = ((double)sg * hc + tot) - R;
    const double *st = w->q;                                                  /* FUN_180177900: the walk's start node */
    if (f != 0) {
        *e8 = 0.0;
        double t = R * R - (R - a0) * (R - a0);
        if (0.0 < t) d38 = sqrt(t);
        rz = cz - d38;
        out[0] = st[0]; out[1] = st[1]; out[2] = rz;
        memcpy(p8, st, sizeof(double) * 3);
        return 1;
    }
    /* f == 0 (x11 l.1124-1330) */
    s0 = w->q + 3 * w->i; s1 = s0 + 3;
    double sl = sqrt((s1[1] - s0[1]) * (s1[1] - s0[1]) + (s1[0] - s0[0]) * (s1[0] - s0[0]));
    while (sl == 0.0 && w->i != w->n - 2) {
        w->i++; s0 = w->q + 3 * w->i; s1 = s0 + 3;
        sl = sqrt((s1[1] - s0[1]) * (s1[1] - s0[1]) + (s1[0] - s0[0]) * (s1[0] - s0[0]));
    }
    double d32 = a0;
    if (d32 != 0.0 || *e8 <= 0.0) {
        double q = *e8 / sl;
        if (d32 - *e8 < 0.0) { memcpy(out, P, sizeof(double) * 3); out[3] = ux; out[4] = uy; return 1; }
        if (q < 0.0 || 1.0 < q) {
            double r = R, t = (d32 - *e8) - r; t = r * r - t * t; int neg = 0;
            if (t < 0.0) { double t2 = ((double)-sg * hc + tot) - r; *e8 = t2; double u = (d32 - t2) - r; t = r * r - u * u; neg = t < 0.0; }
            if (!neg && t != 0.0) d38 = sqrt(t);
            out[0] = st[0]; out[1] = st[1]; out[2] = cz - d38;
            memcpy(p8, st, sizeof(double) * 3);
            return 1;                                                         /* (LAB_18017357a: *e8 kept) */
        }
        double g = 1.0 - q;
        if (s1[0] == s0[0] && s1[1] == s0[1] && s1[2] == s0[2]) memcpy(p8, s0, sizeof(double) * 3);
        else { p8[0] = s0[0] * g + s1[0] * q; p8[1] = s0[1] * g + s1[1] * q; p8[2] = s0[2] * g + s1[2] * q; }
        double x = p8[0] - s0[0], y = p8[1] - s0[1], z = p8[2] - s0[2];
        *c0 = sqrt(y * y + x * x + z * z) + *c0;
        double t = R * R - (R - d32) * (R - d32);
        if (0.0 < t) d38 = sqrt(t);
        rz = cz - d38;
    } else {
        double d = fabs(*e8), q = d / sl;
        if (1.0 < q) {
            do {
                if (w->i == w->n - 2) break;                                  /* FUN_180177520 */
                s0 = w->q + 3 * w->i; s1 = s0 + 3;
                d = d - sl;
                double x = s1[0] - s0[0], y = s1[1] - s0[1], z = s1[2] - s0[2];
                *c0 = sqrt(y * y + x * x + z * z) + *c0;
                w->i++; s0 = w->q + 3 * w->i; s1 = s0 + 3;                    /* FUN_180177540 */
                sl = sqrt((s1[1] - s0[1]) * (s1[1] - s0[1]) + (s1[0] - s0[0]) * (s1[0] - s0[0]));
                if (0.0 < sl) {
                    double gx = s1[0] - s0[0], gy = s1[1] - s0[1], gn = sqrt(gy * gy + gx * gx);
                    if (gn == 0.0) gn = 1.0;
                    double r = 1.0 / gn; q = d / sl; ux = r * gx; uy = r * gy;
                }
            } while (1.0 < q);
        }
        double g = 1.0 - q;
        if (s1[0] == s0[0] && s1[1] == s0[1] && s1[2] == s0[2]) memcpy(p8, s0, sizeof(double) * 3);
        else { p8[0] = g * s0[0] + s1[0] * q; p8[1] = g * s0[1] + s1[1] * q; p8[2] = g * s0[2] + s1[2] * q; }
        double x = s0[0] - p8[0], y = s0[1] - p8[1], z = s0[2] - p8[2];
        *c0 = sqrt(y * y + x * x + z * z) + *c0;
        rz = cz;
    }
    out[0] = p8[0]; out[1] = p8[1]; out[2] = rz; out[3] = ux; out[4] = uy;
    *e8 = 0.0;
    return 1;
}
/* FUN_1801747f0 (x11 l.1430-1505): the fallback - the walk start, no arc (v = 0) */
static void hl_fit0(const HlW *w, HlFit *o, double R, int rev) {
    const double *st = w->q; double up[3] = { st[0], st[1], st[2] + R };
    memcpy(rev ? o->p6 : o->p8, up, sizeof up); memcpy(rev ? o->p8 : o->p6, st, sizeof up);   /* param_2 = rev ? up : P, param_3 = rev ? P : up */
    o->v = 0.0; o->c0 = 0.0;
}
/* FUN_180171b50 with the overlap ov on the pass points q[0..n-1] (rev = the exit); 0 = NOT DECODED */
static int hl_fit(const double *q, int n, double R, int rev, double ov, HlFit *o) {
    HlW w = { q, n, 0 };
    memset(o, 0, sizeof *o);
    if (n < 2) return 0;
    double a0 = ov, acc = ov, lim = -1.0, d2 = 0.0, v = 0.0, c0 = 0.0, s100[3] = { 0 }, sd8[3] = { 0 }, P[3];
    if (R == 0.0) { hl_fit0(&w, o, R, rev); return 1; }
    if (!hl_walk(&w, &v, s100, sd8, &o->cnt, R, &acc, &lim, &d2, rev)) { hl_fit0(&w, o, R, rev); return 1; }
    int f = hl_point(s100, sd8, P, &v, lim, acc, d2, rev);
    double dz = sd8[2] - s100[2], hc, cz;
    if (dz == 0.0) { hc = 0.0; cz = R; }
    else { hc = R / sqrt(d2 / (dz * dz) + 1.0); cz = sqrt(d2) * hc / fabs(dz); }
    cz = P[2] + cz;
    double r[5], e8 = 0.0, p5[3];
    if (!hl_tangent(r, &w, f, s100, sd8, P, &e8, p5, a0, acc, R, hc, cz, &c0, rev)) return 0;
    if (r[0] != P[0] || r[1] != P[1] || r[2] != P[2]) {
        double top[3] = { r[0], r[1], r[2] }, pt[3] = { r[0], r[1], r[2] };
        if (a0 != 0.0) {
            double t = (a0 - e8) - R, y = r[1] - r[4] * t;
            o->p7[0] = r[0] - r[3] * t; o->p7[1] = y; o->p7[2] = cz;
            top[0] = o->p7[0] - r[3] * R; top[1] = o->p7[1] - r[4] * R; top[2] = o->p7[2];
        }
        memcpy(o->p6, rev ? pt : top, sizeof top); memcpy(o->p8, rev ? top : pt, sizeof top);
        o->e8 = e8; o->v = v; o->c0 = c0;
    } else hl_fit0(&w, o, R, rev);
    return 1;
}
/* FUN_1801d8b30 (x11 l.396-481) on the fitted arc: 1 = kept, 0 = the new top rises or the arc's refinement rises (FUN_1801cc840's rise branch
   replaces the arc centre through the connect's virtual +0x18, c3_lc_lead_r, so FUN_1801d91e0 finds no arc node between the three nodes: false) */
static int hl_check(C3Link *lk, const HlFit *o, int rev) {
    const double *top = rev ? o->p8 : o->p6, *pt = rev ? o->p6 : o->p8;
    double t[3] = { top[0], top[1], top[2] };
    if (c3_lc_drop(lk, t)) return 0;
    int r = rev ? c3_lc_arc(lk, pt, o->p7, top, 0) : c3_lc_arc(lk, top, o->p7, pt, 0);
    return r == 0;
}
/* one side's rising lead after FUN_1801d7450 (T rose or the arc's refinement rose): FUN_1801d76a0. q = the pass points (hl_pnodes), R = |C - T|,
   d = |q[0] - T|xy (both before T's drop, x8 l.598-616), att = param_7. 1 = a trim (*t = v: FUN_1801d8240 or FUN_1801d7b00 succeeded), 2 = the
   vertical lead FUN_1801d8630, 0 = NOT DECODED. With a trim, *s gets what the connect keeps for the pass trimming FUN_1801a47b0 (x11 l.80-110,
   x8 l.193-206): the fit (its arc nodes: FindBetterArc leaves [T', C', Q] in the connect, FUN_1801d8ce0; FUN_1801d7b00 the one node Q = its
   pass-side point, x8 l.226-290), c0 (approach +0x220 / exit +0x228, FUN_180171b50's param_1[1]), a0 (approach +0x1f8 / exit +0x1f0: the
   bisection's overlap - FUN_180171b50's e8 (param_11); 0 after FUN_1801d7b00) and the closed-pass count (+0x234 / +0x230, FUN_1801d7b00 only) */
typedef struct { HlFit o; double a0; int one; } HlSide;
static int hl_rise(C3Link *lk, const double *q, int n, double R, double d, int rev, int att, double *t, HlSide *s) {
    int dbg = getenv("MCAM_LK_DEBUG") != NULL;
    *t = 0.0;
    if (att) {
        /* FUN_1801d8240 */
        double dv2 = d * 0.5, dv3 = dv2; int it = 0;
        do {
            if (dv3 < 0.0 || (0.0 < dv3 && dv3 < lk->r200)) break;
            double dv1;
            if (d <= dv3) dv1 = dv3 - dv2 * 0.5;
            else {
                HlFit o; if (!hl_fit(q, n, R, rev, dv3, &o)) return 0;
                lk->nfit++;
                if (dbg) fprintf(stderr, "la fit ov %.17g v %.17g c0 %.17g p6 (%.17g %.17g %.17g) p7 (%.17g %.17g %.17g) p8 (%.17g %.17g %.17g)\n", dv3, o.v, o.c0,
                                 o.p6[0], o.p6[1], o.p6[2], o.p7[0], o.p7[1], o.p7[2], o.p8[0], o.p8[1], o.p8[2]);
                if (o.v == 0.0) break;
                int ok = 1;
                if (dv3 != 0.0) ok = hl_check(lk, &o, rev);
                if (dbg) fprintf(stderr, "la check %d\n", ok);
                if (!ok) dv1 = dv3 - dv2 * 0.5;
                else {
                    dv1 = dv3 + dv2 * 0.5;
                    if (fabs(dv3 - dv1) < lk->r200) {
                        if (it < 10000) { *t = o.v; if (s) { s->o = o; s->a0 = dv3 - o.e8; s->one = 0; } return 1; }
                        break;
                    }
                }
            }
            dv2 = dv2 * 0.5; it++; dv3 = dv1;
        } while (it < 10000);
        /* FUN_1801d7b00 (the frag's +0x78 is 0: FUN_180171b50 with overlap 0) */
        if (R != 0.0) {
            HlFit o; if (!hl_fit(q, n, R, rev, 0.0, &o)) return 0;
            lk->nfit++;
            if (dbg) fprintf(stderr, "la trim v %.17g c0 %.17g cnt %d\n", o.v, o.c0, o.cnt);
            if (o.v != 0.0) {
                if (o.cnt != 0) return 0;                                     /* a closed pass walked round (+0x230 / +0x234): NOT DECODED */
                *t = o.v; if (s) { s->o = o; s->a0 = 0.0; s->one = 1; } return 1;
            }
        }
    }
    return 2;                                                                 /* FUN_1801d8630 */
}
/* The pass trimming of a lead whose trim fits (formats/hst_linker.md 30). FUN_1801a44a0 (hk l.13030-13222): the pass from the position moved
   by the trim (FUN_180279f90 -> FUN_18027ca10 on line segments: the 3D length, x12 l.84ff) - from the start forwards for the approach (param_5 =
   1), from the end backwards for the exit - to its other end (FUN_1802829c0). The point at the 3D length s along the pass (clamped): */
static void hl_at3(const double *p, int m, double s, double *o, int *seg) {
    for (int k = 0; k + 1 < m; k++) {
        const double *a = p + 3 * k, *b = a + 3;
        double L = sqrt((b[0] - a[0]) * (b[0] - a[0]) + (b[1] - a[1]) * (b[1] - a[1]) + (b[2] - a[2]) * (b[2] - a[2]));
        if (s <= L || k + 2 == m) {
            double f = L > 0.0 ? s / L : 0.0; if (f > 1.0) f = 1.0; if (f < 0.0) f = 0.0;
            for (int i = 0; i < 3; i++) o[i] = a[i] + f * (b[i] - a[i]);
            *seg = k; return;
        }
        s -= L;
    }
    memcpy(o, p, sizeof(double) * 3); *seg = 0;
}
static double hl_len3(const double *p, int m) {
    double L = 0.0;
    for (int k = 0; k + 1 < m; k++) L += sqrt((p[3*k+3] - p[3*k]) * (p[3*k+3] - p[3*k]) + (p[3*k+4] - p[3*k+1]) * (p[3*k+4] - p[3*k+1]) + (p[3*k+5] - p[3*k+2]) * (p[3*k+5] - p[3*k+2]));
    return L;
}
/* FUN_18011a840 (an arc move from the writer's last point to B about C, radius R; written as lines by mccore, c3_lk_arc's rule) */
static void hl_arc_to(const C3Link *lk, MB *b, const double *C, const double *B, double R, double feed) {
    V3 l = lastp(b); double A[3] = { l.x, l.y, l.z };
    double u[3] = { A[0] - C[0], A[1] - C[1], A[2] - C[2] }, nu = sqrt(u[0] * u[0] + u[1] * u[1] + u[2] * u[2]);
    double w[3] = { B[0] - C[0], B[1] - C[1], B[2] - C[2] };
    if (!(nu > 0.0)) { mv(b, 0, B[0], B[1], B[2], feed); return; }
    for (int i = 0; i < 3; i++) u[i] /= nu;
    double cu = w[0] * u[0] + w[1] * u[1] + w[2] * u[2];
    for (int i = 0; i < 3; i++) w[i] -= cu * u[i];
    double nw = sqrt(w[0] * w[0] + w[1] * w[1] + w[2] * w[2]);
    if (!(nw > 1e-12 * R)) { mv(b, 0, B[0], B[1], B[2], feed); return; }
    double sw = atan2(nw, cu);
    for (int i = 0; i < 3; i++) w[i] /= nw;
    c3_lk_arc(lk, b, C, u, w, R, sw, B, feed);
}
/* FUN_1801a47b0 (hk l.13223-13508) -> FUN_180170f00 (hc l.2021-2169) -> FUN_1801713f0 (hc l.2170-2390) for line segments: the lead's arc
   continued along the trimmed-off part of the pass, between the positions a and b (approach: a = the start moved by c0, b = the start moved by v;
   exit: a = the end moved back by v, b = the end moved back by c0; FUN_180279f90). Approach: from the point (a.xy, the connect's last node z = Q.z)
   with acc = a0; exit: from a with acc = the XY length a -> b (FUN_180279ea0 = FUN_18027c660(.., 1)) + a0. Per segment e0 -> e1 (FUN_18027f780's
   iterator from a to b; a zero XY length is skipped): t = R - acc, the centre C = p + dir t (dir = the segment's unit XY direction, negated for
   the exit) at p.z + sqrt(R^2 - t^2); acc += |e1 - e0|xy (exit: -=); the end q = (e1.xy, C.z - sqrt(R^2 - (R - acc)^2)); an arc p -> q about C
   (FUN_18011a840) when FUN_180280c80 (dis 180280c80-180280cd6) is 1: on the iterator's last segment (+0x198 = +0x1c8, +0x190 = 1 or +0x178 = 0)
   always, before it only when the iterator's +0x28 is set and FUN_1802810a0 finds its +0x30 / +0x38 both 0 (dis 1802810a0-1802810e9) - which
   array those are is NOT DECODED; on every traced Raster trimming (e1 4, e2 50 FUN_1801713f0 calls, up to 3 segments) it was 0 before the
   last segment: one arc, written there (ret 18017199e), with the last segment's centre. Before it an arc to C - R z when q and the writer's last
   point lie opposite on the circle (dot / R^2 <= -0.998); p = q. An end left unwritten (a last segment of XY length 0) is written at the end. The angle bookkeeping (FUN_180060f10 / FUN_180060570, param_8) writes nothing.
   The count (+0x230 / +0x234) of closed passes walked round is 0 here (hl_rise refuses otherwise). 0 = NOT DECODED (an arc segment). */
static int hl_trim_arcs(const C3Link *lk, MB *b, const double *xyz, int m, int ex, double R, double v, double c0, double a0, double qz, double feed) {
    double L3 = hl_len3(xyz, m), A[3], B[3]; int ka, kb;
    v = fabs(v);
    if (ex) { hl_at3(xyz, m, L3 - v, A, &ka); hl_at3(xyz, m, L3 - c0, B, &kb); }
    else { hl_at3(xyz, m, c0, A, &ka); hl_at3(xyz, m, v, B, &kb); }
    if (kb < ka) return 0;
    double p[3] = { A[0], A[1], ex ? A[2] : qz }, acc = a0;
    if (ex) {                                                                 /* FUN_180279ea0: the XY length a -> b */
        double s = 0.0, *pt = A;
        for (int k = ka; k <= kb; k++) { const double *e1 = k == kb ? B : xyz + 3 * (k + 1); s += hypot(e1[0] - pt[0], e1[1] - pt[1]); pt = (double *)e1; }
        acc = s + a0;
    }
    { V3 l = lastp(b); if (l.x != p[0] || l.y != p[1] || l.z != p[2]) mv(b, 0, p[0], p[1], p[2], feed); }   /* FUN_180118ee0 code 0x19 */
    const double *e0 = A; double C[3] = { p[0], p[1], p[2] }, wr[3] = { p[0], p[1], p[2] };
    for (int k = ka; k <= kb; k++) {
        const double *e1 = k == kb ? B : xyz + 3 * (k + 1);
        double dx = e1[0] - e0[0], dy = e1[1] - e0[1], L = sqrt(dx * dx + dy * dy);
        if (L == 0.0) { e0 = e1; continue; }
        double t = R - acc, hh = R * R - t * t; hh = hh <= 0.0 ? 0.0 : sqrt(hh);
        double n = sqrt(dx * dx + dy * dy); if (n == 0.0) n = 1.0;
        double ux = 1.0 / n * dx, uy = 1.0 / n * dy; if (ex) { ux = -ux; uy = -uy; }
        C[0] = ux * t + p[0]; C[1] = uy * t + p[1]; C[2] = hh + p[2];
        double acc1 = ex ? acc - L : L + acc, w = R * R - (R - acc1) * (R - acc1); w = w <= 0.0 ? 0.0 : sqrt(w);
        double q[3] = { e1[0], e1[1], C[2] - w };
        if (k == kb) {                                                        /* FUN_180280c80: the iterator's last segment */
            V3 l = lastp(b);
            if (((q[1] - C[1]) * (l.y - C[1]) + (q[0] - C[0]) * (l.x - C[0]) + (q[2] - C[2]) * (l.z - C[2])) / (R * R) <= -0.998) {
                double bot[3] = { C[0], C[1], C[2] - R }; hl_arc_to(lk, b, C, bot, R, feed);
            }
            if (getenv("MCAM_LK_DEBUG")) fprintf(stderr, "la arc end (%.17g %.17g %.17g) centre (%.17g %.17g %.17g)\n", q[0], q[1], q[2], C[0], C[1], C[2]);
            hl_arc_to(lk, b, C, q, R, feed); memcpy(wr, q, sizeof wr);
        }
        acc = acc1; memcpy(p, q, sizeof p); e0 = e1;
    }
    if (wr[0] != p[0] || wr[1] != p[1] || wr[2] != p[2]) {                    /* hc l.2368-2384: the end not written yet (a last segment of XY length 0) */
        if (getenv("MCAM_LK_DEBUG")) fprintf(stderr, "la arc end (%.17g %.17g %.17g) centre (%.17g %.17g %.17g)\n", p[0], p[1], p[2], C[0], C[1], C[2]);
        hl_arc_to(lk, b, C, p, R, feed);
    }
    return 1;
}

/* The wander of a mode-1 connect (the connect's +0xa0 set: the stay-down connects, FUN_1801d1e70 arg 13 = 1, formats/hst_linker.md 10.1):
 * FUN_1801d2bd0 -> FUN_1801deaf0 (x3 l.1065-1205: 1 = nothing to do for a two-node path; for a line path of three or more nodes its
 * FUN_1801cfd50 arc tests fail and it returns 0) -> FUN_1801dde40 (x11 l.3028-3201) from the first node to the list's end: it walks the node
 * triples (a, b, c); FUN_1801e07f0 (x16 l.223-411, line nodes) is 1 when b lies above the line a-c at b (Z interpolated by the XY distances;
 * 0 when a and c coincide in XY): then the triple moves on, skipping removed nodes (0x80). Else FUN_1801de920 (x16 l.412-492): b without
 * flag 0x40 is marked removed (the connect's node virtual +0x20 with code 9 sets 0x80, traced) and the triple steps back (b = a, a = the
 * previous node not removed) - or, when a is the first node, forward (b = c, c = the next). FUN_1801de1f0 (x16 l.591-680) then drops the
 * nodes marked 0x80 without 0x40. So the link keeps the nodes that are not below the line of their neighbours. The arc branches
 * (FUN_1801de3a0) need arc nodes (not ported). One implementation for both linkers: Waterline's closed-pass ramp (all nodes 0x40, wl_wander).
 * f: the nodes' flags (0x40 on the connect's two end nodes, 0 on the nodes the reduce put in, traced on the ridge cases). Returns the new
 * node count (p compacted). Shared: Waterline's linker reaches the same FUN_1801dde40. */
static int hl_e07f0(const double *a, const double *b, const double *c) {
    double gy = c[1] - a[1], gx = c[0] - a[0];
    if (sqrt(gy * gy + gx * gx) == 0.0) return 0;
    double ab = sqrt((b[1] - a[1]) * (b[1] - a[1]) + (b[0] - a[0]) * (b[0] - a[0]));
    double cy = c[1] - b[1], cx = c[0] - b[0], bc = sqrt(cy * cy + cx * cx), z = c[2];
    if (bc != 0.0) {
        z = a[2];
        if (ab != 0.0) { double w = ab / (bc + ab); if (a[2] != c[2]) z = (1.0 - w) * a[2] + c[2] * w; }
    }
    return 0.0 < b[2] - z;
}
static int hl_wander(double *p, int n, const unsigned char *f0) {
    if (n <= 2) return n;                                                     /* FUN_1801deaf0: a two-node path is left alone */
    unsigned char *f = malloc((size_t)n); memcpy(f, f0, (size_t)n);
    #define HL_NX(i) ({ int j_ = (i) + 1; while (j_ < n && (f[j_] & 0x80)) j_++; j_; })
    int a = 0, b = 1, c = 2;
    while (c != n) {
        int up = hl_e07f0(p + 3 * a, p + 3 * b, p + 3 * c);
        /* FUN_1801de920 with b flagged 0x40: z_i <= b.z -> FUN_1801ce930, read by the Waterline port as the next triple (formats/hst_linker.md,
           Waterline closed ramp); a mode-1 path has no 0x40 node inside */
        if (!up && (f[b] & 0x40)) { double ab = sqrt((p[3*b+1] - p[3*a+1]) * (p[3*b+1] - p[3*a+1]) + (p[3*b] - p[3*a]) * (p[3*b] - p[3*a]));
            double cy = p[3*c+1] - p[3*b+1], cx = p[3*c] - p[3*b], bc = sqrt(cy * cy + cx * cx), z = p[3*c+2];
            if (bc != 0.0) { z = p[3*a+2]; if (ab != 0.0) { double w = ab / (bc + ab); if (p[3*a+2] != p[3*c+2]) z = (1.0 - w) * p[3*a+2] + p[3*c+2] * w; } }
            up = z <= p[3*b+2]; }
        if (up) { a = HL_NX(a); b = a < n ? HL_NX(a) : n; c = b < n ? HL_NX(b) : n; continue; }
        f[b] |= 0x80;                                                         /* the node virtual +0x20, code 9 */
        if (a == 0) { b = c; c = c + 1 < n ? c + 1 : n; }                    /* (the next node: arcs skipped, removed ones not) */
        else { b = a; a--; while ((f[a] & 0x80) && a != 0) a--; }
    }
    #undef HL_NX
    /* FUN_1801de1f0: a node flagged 0x80 without 0x40 is dropped; a run flagged 0x80 with 0x40 goes back onto the line between its kept neighbours
       (FUN_1801e0d70, x13 l.1-88: the Z at the run node's XY length fraction, raised only - the Waterline port's reading) */
    for (int i = 1; i < n; i++) {
        if (!(f[i] & 0x80) || !(f[i] & 0x40)) continue;
        int A = i - 1, B = i; while (B < n && (f[B] & 0x80)) B++;
        if (B >= n) break;
        double L = 0, acc = 0;
        for (int k = A; k < B; k++) L += sqrt((p[3 * k + 3] - p[3 * k]) * (p[3 * k + 3] - p[3 * k]) + (p[3 * k + 4] - p[3 * k + 1]) * (p[3 * k + 4] - p[3 * k + 1]));
        for (int k = i; k < B; k++) {
            acc += sqrt((p[3 * k] - p[3 * k - 3]) * (p[3 * k] - p[3 * k - 3]) + (p[3 * k + 1] - p[3 * k - 2]) * (p[3 * k + 1] - p[3 * k - 2]));
            double w = (1.0 / L) * acc, z = p[3 * A + 2];
            if (z != p[3 * B + 2]) z = (1.0 - w) * z + p[3 * B + 2] * w;
            if (z > p[3 * k + 2]) p[3 * k + 2] = z;
        }
        i = B;
    }
    int m = 0;
    for (int i = 0; i < n; i++) if (!((f[i] & 0x80) && !(f[i] & 0x40))) { if (m != i) memcpy(p + 3 * m, p + 3 * i, sizeof(double) * 3); m++; }
    free(f);
    return m;
}
/* FUN_180279cc0 = FUN_18027c660(frag iterator, 1) (x15 l.263-294, x16 l.1-131): the pass's XY length */
static double c3_lk_xylen(const double *xyz, int m) {
    double s = 0.0;
    for (int k = 0; k + 1 < m; k++) { double dx = xyz[3 * k + 3] - xyz[3 * k], dy = xyz[3 * k + 4] - xyz[3 * k + 1]; s += sqrt(dx * dx + dy * dy); }
    return s;
}
/* The retract's leads when one rises (FUN_1801a1d70 hk l.12480-12930 with FUN_1801d69f0 x1 l.112-215; formats/hst_linker.md 24): the first
   FUN_1801d69f0 call runs both leads with the attempts (exit: param_6 = local_1880 = LinkMaxAllowedTrimming > 0 and LinkTrimmingStyle != 0, plan
   +0x110a / +0x110b = style 0 / 1 (hl l.4836-4841), the frag's +0x78 0 and the plan kind not 2..4 (Raster is 1); approach: param_7 = local_1958 the
   same, hk l.11911-11934); param_4 / param_5 = (LinkTrimmingStyle == 2) skip the lead nodes (FUN_1801db570 x7 l.37-44: NOT DECODED here). Then
   (hk l.12738-12905) the exit fits when |+0x1e0| <= LinkMaxAllowedTrimming and < the previous pass's XY length (FUN_180279cc0; dis 1801a3c4a-
   1801a3c7f), the approach likewise with +0x1e8 and the next pass; when one does not, FUN_1801d69f0 runs again with the attempts = the fit flags
   (LinkTrimmingStyle 1: param_4 / param_5 = 0). A trim left nonzero goes to the pass trimming (*tro / *tri, the fit in *so / *si: FUN_1801a44a0 /
   FUN_1801a47b0, hk l.12740-12760 / 12935-12990, after the second call a nonzero approach trim is trimmed too: cVar7 forced 1, l.12895); a side
   with trim 0 is emitted as usual, with the vertical lead (FUN_1801d8630: S / E raised by R, *vin / *vout) when it rose.
   pass / m = the next pass; lk->pp = the previous one. Lo / Li = the rising leads (NULL: not rising). 1 = decoded, 0 = NOT DECODED */
static int c3_lk_attempts(C3Link *lk, const double *xyz, int m, const C3Lead *Lo, const C3Lead *Li, int *vout, int *vin, HlSide *so, HlSide *si, int *tro, int *tri) {
    if (lk->tstyle == 2) return 0;
    int att = lk->maxtrim > 0.0 && lk->tstyle != 0, dbg = getenv("MCAM_LK_DEBUG") != NULL;
    double *q = malloc(sizeof(double) * 3 * (size_t)((lk->ppn > m ? lk->ppn : m) + 1)), to = 0.0, ti = 0.0; int ko = 0, ki = 0, rc = 1;
    for (int pass = 0; pass < 2; pass++) {
        int ao = att, ai = att;
        if (pass) {                                                           /* the fit test, then the second call */
            int fo = fabs(to) <= lk->maxtrim && fabs(to) < c3_lk_xylen(lk->pp, lk->ppn);
            int fi = fabs(ti) <= lk->maxtrim && fabs(ti) < c3_lk_xylen(xyz, m);
            if (dbg) fprintf(stderr, "la fits out %d (trim %.17g) in %d (trim %.17g)\n", fo, to, fi, ti);
            if (fo && fi) break;
            ao = fo; ai = fi;
        }
        to = ti = 0.0; ko = ki = 0;
        if (Lo) {                                                             /* FUN_1801dab60: the previous pass from its end backwards */
            double T[3] = { Lo->top[0], Lo->top[1], Lo->top[2] }, *E = lk->end;
            double R = sqrt((Lo->C[1] - T[1]) * (Lo->C[1] - T[1]) + (Lo->C[0] - T[0]) * (Lo->C[0] - T[0]) + (Lo->C[2] - T[2]) * (Lo->C[2] - T[2]));
            double d = sqrt((E[1] - T[1]) * (E[1] - T[1]) + (E[0] - T[0]) * (E[0] - T[0]));
            if (lk->ppn < 2) { rc = 0; break; }
            int n = hl_pnodes(lk->pp, lk->ppn, 1, (double)2.5f * lk->rout, q);
            ko = hl_rise(lk, q, n, R, d, 1, ao, &to, so);
            if (!ko) { rc = 0; break; }
            to = -to;                                                         /* the exit's +0x1e0 = -v */
        }
        if (Li) {                                                             /* FUN_1801db250: the next pass from its start */
            double T[3] = { Li->top[0], Li->top[1], Li->top[2] };
            double R = sqrt((Li->C[1] - T[1]) * (Li->C[1] - T[1]) + (Li->C[0] - T[0]) * (Li->C[0] - T[0]) + (Li->C[2] - T[2]) * (Li->C[2] - T[2]));
            double d = sqrt((xyz[1] - T[1]) * (xyz[1] - T[1]) + (xyz[0] - T[0]) * (xyz[0] - T[0]));
            int n = hl_pnodes(xyz, m, 0, (double)2.5f * lk->rin, q);
            ki = hl_rise(lk, q, n, R, d, 0, ai, &ti, si);
            if (!ki) { rc = 0; break; }
        }
        if (dbg) fprintf(stderr, "la call %d out %d %.17g in %d %.17g\n", pass + 1, ko, to, ki, ti);
    }
    free(q);
    if (rc != 1) return rc;
    *vout = ko == 2; *vin = ki == 2; *tro = ko == 1 && to != 0.0; *tri = ki == 1 && ti != 0.0;
    return 1;
}
/* One rising lead of the first approach (FUN_180194140 hk l.3091-3168, FUN_1801db250) or of the final exit (FUN_180197b80 hk l.5461-5533,
   FUN_1801dab60): the first call with the attempts flag - approach: LinkTrimmingStyle 1 and LinkMaxAllowedTrimming > 0 (plan +0x110b, hk
   l.3092-3098; plan kinds 2..4 never: Raster is 1), exit: LinkTrimmingStyle != 0 and LinkMaxAllowedTrimming > 0 (+0x110a, hk l.5461-5470); both
   without the frag's +0x78 (never on a Raster pass). The trim (approach +0x1e8, exit +0x1e0) fits when |trim| <= LinkMaxAllowedTrimming and
   < the pass's XY length (FUN_180279cc0; approach hk l.3131-3138, exit dis 1801988e0-180198907; the connect's +0x210 / +0x208 neighbour frag is
   empty on Raster); else the connect's nodes are cleared and the second call runs without the attempts (hk l.3140-3165 / 5512-5533), whose
   FUN_1801d76a0 makes the vertical lead FUN_1801d8630. A fitting nonzero trim goes to the pass trimming FUN_1801a44a0 / FUN_1801a47b0 (hk
   l.3196-3205 / 5546-5559). LinkTrimmingStyle 2 (the lead nodes skipped: FUN_1801db250 / FUN_1801dab60 param_4) is NOT DECODED.
   pass = the next pass (approach) / the last one (exit). 1 = the vertical lead, 3 = a fitting trim (the fit in *sd), 0 = NOT DECODED */
static int c3_lk_one(C3Link *lk, const double *xyz, int m, const C3Lead *L, int ex, HlSide *sd) {
    if (lk->tstyle == 2 || m < 2) return 0;
    int att = lk->maxtrim > 0.0 && (ex ? lk->tstyle != 0 : lk->tstyle == 1), dbg = getenv("MCAM_LK_DEBUG") != NULL;
    const double *T = L->top, *S = ex ? xyz + 3 * (m - 1) : xyz;
    double R = c3_lc_r(L->C, T), d = sqrt((S[1] - T[1]) * (S[1] - T[1]) + (S[0] - T[0]) * (S[0] - T[0])), t = 0.0;
    double *q = malloc(sizeof(double) * 3 * (size_t)(m + 1));
    int n = hl_pnodes(xyz, m, ex, (double)2.5f * (ex ? lk->rout : lk->rin), q);
    int k = hl_rise(lk, q, n, R, d, ex, att, &t, sd);
    if (k == 1) {
        int fit = fabs(t) <= lk->maxtrim && fabs(t) < c3_lk_xylen(xyz, m);
        if (dbg) fprintf(stderr, "la %s fits %d (trim %.17g)\n", ex ? "final exit" : "first approach", fit, ex ? -t : t);
        if (fit) { free(q); return 3; }
        k = hl_rise(lk, q, n, R, d, ex, 0, &t, NULL);                         /* the second call: FUN_1801d8630 */
    }
    free(q);
    return k == 2 ? 1 : 0;
}
/* The general HST linker's stay-down link with a surface ramp (EvaGeneralLinkerPlan, mchmm.dll; formats/hst_linker.md 12, 21; hk = decomp/hmm_linker.c,
   x1 / x3 / x5 / x6 = decomp/hmm_linker_x1.c ..., hl = decomp/hmm_link.c, mk = decomp/mckernel_all.c). Ported for Raster only (gen_raster sets it):
   - stay down (link kind 1) when the XY distance from the previous pass's end to the next pass's start is < LinkMaxStayOnSurface (FUN_1801c05c0 hk
     l.33551; for plan kinds other than Waterline no adjacency test unless both passes are region passes 0x13cc / 0x13fa, l.33611-33617);
   - kind 1 -> 3 (surface ramp) with SurfaceRampStyle 1 (FUN_1801c3dd0 x1, hl l.5009): Raster's 0x1a81 = (record 0x16d8 != 1) (mk l.89903-89918);
     measured: all 473 stay-down links of PARALLELSTEEP.mcam op 5 are kind 3 (the curve below), none is SurfaceRampExludeSameLevel's straight kind 1;
   - the kind-3 connect (FUN_1801d1e70 -> FUN_1801d2110 x3 l.2830ff) runs on the cubic Bezier [P0, P0 + T0 L, P1 - T1 L, P1], T0 / T1 = the unit 3D
     tangents of the previous pass at its end and of the next pass at its start (FUN_18027ad40), L = SurfaceRampTangentFactor 0x1b61 x (SurfaceRamp-
     ScaleByGapSize 0x1eca ? |P0 P1| : 1); Raster's defaults (FUN_1803adb40 hl l.13912-13926, 13931-13935; mckernel sets neither for kernel style 4:
     its block that does is reached for style 6 only, mckernel.dll 180076fb1) = EvaluateR(MachiningPasses, MachStepover) and false;
   - the nodes start at t = 0 / 1 (FUN_1801d2bd0 x1); the TBB reduce (FUN_180006910 x3 -> FUN_180007fd0 x5 l.507-620) walks the node pairs (a, b):
     FUN_1801cf230 (x5 l.3029-3140) = FUN_1801ce270(a, b) (the connect's chord test: FUN_180252d90 on Raster, c3_lc_chord) and, when set in mode 3,
     FUN_1801ce270 again on the curve points at a's / b's t (the undropped nodes); when not set, with LinkSurfaceRampSmooth 0x1b20 (Raster default
     true) the curve point at the middle t farther in XY from the line through the curve points at ta / tb than SurfaceRampMaxDeviation 0x1a80
     (plan +0x1208 -> connect +0xd0; Raster default 0.005 mm, FUN_1803adb40; mckernel writes the cut tolerance only when it is below 0.005 mm, mk
     l.89993-90001). Then, when that is set or the nodes' XY gap^2 > StepMinHorizontalChange^2 (block +8), FUN_1801cd970 (x6 l.65-300): not set and
     |ta - tb| < FLT_EPSILON -> no split; else the node at t = ta / 2 + tb / 2 (float) is the curve point dropped at the connect's layer (FUN_1801cf7b0
     at +0x98 = 0: z = max(z, the linker's drop), c3_lc_drop); not set yet, the XY gap^2 > StepMinHorizontalChange^2 and the dropped node farther
     (3D, the chord segment of the dropped nodes, FUN_180059560) than StepMachTolerance (block +0x10) -> set. Set: the node goes in between
     (FUN_180007eb0 -> FUN_1801d0b20) and the walk goes on from a (depth first); FUN_180007eb0 keeps the highest node, the largest |dropped z - curve
     z| and a "lifted" flag (dropped z above the curve point's);
   - after the reduce (FUN_1801d2bd0 x1 l.1259-1330, mode 3): FUN_1801d3a60 / 1801d4270 / 1801d3c20 / 1801d39e0 compare and undo the nodes' wander
     offsets (node +0x44 bit 1, +0x48..; x3 l.736-1060): those are set only by the connect's virtual +0x28, which FUN_1801cd970 calls only with
     connect +0xb0 (LinkAllowWandering, default false, not written by mckernel for Raster), so without a lift they leave the nodes unchanged;
     FUN_1801d0240 removes the nodes flagged 0x80 (none); FUN_1801cea60's node removal: no change on the 477 / 371 traced links of ops 5 / 18;
   - kind 1 (both passes on the same raster line, frag +0x70, with SurfaceRampExludeSameLevel +0x1234 default true: FUN_1801c3dd0 x1 l.2014-2018)
     is the mode-1 connect: the same reduce without the mode-3 curve tests (FUN_1801cf230 = FUN_1801ce270 on the nodes), the new node at the XY
     midpoint (FUN_18000b4e0, 0.5) at the mean of the two nodes' Z (the connect's wander flag +0xa0 set: both passes' +0x78; traced: FUN_1801deaf0
     runs for these links) dropped at layer +0x98 (FUN_1801cd970 l.188-205), split when farther than StepMachTolerance from the chord; then the
     wander FUN_1801deaf0 (x3) leaves a 2-node path alone (returns 1 for 2 nodes) - so an unsplit kind-1 link is the straight move P0 -> P1; a
     split one goes to the wander FUN_1801dde40 (NOT DECODED: SAFE);
   - FUN_180199220 (hk l.6040-6400): after FUN_1801d2bd0, when the connect's largest rise (+0x38, the reduce's |dropped z - curve z| of the
     inserted nodes, FUN_180006910 x3 l.120-125 / FUN_180007eb0) is above SurfaceRampMaxVerticalChange 0x1cfb (Raster default 2.1 x
     StepMachTolerance, FUN_1803adb40; mckernel writes it for kernel style 6 only) the pass-extension loop FUN_18019a310 (only when neither frag
     has +0x78; c3_staydown below: the extension loop, a mode-1 retry, the retract FUN_1801a1d70 = c3_link); else, the path length > 0, the
     connect's nodes are the link at the feed (FUN_180192510, tag 0x13d4) - lifted nodes included (traced on a synthetic valley: 119 / 119
     mode-3 links emitted with their lifted nodes, flag 0x40 on every node so FUN_1801cea60 removes none).
   Checked: the stored links of PARALLELSTEEP.mcam op 5 = these nodes, 473 / 473, to 4.4e-7 in (formats/hst_linker.md 12.3); every FUN_1801ce270 /
   FUN_1801cf7b0 call of the stay-down links of ops 5 / 18 against mchmm.dll (HMM_TRACE, formats/hst_linker.md 21).
   NOT DECODED, so such a link keeps the SAFE rule (labelled; user decision N13-29): a split kind-1 link (the wander FUN_1801dde40), also as the
   rise branch's mode-1 retry or the extension loop's last connect. */
typedef struct {
    double maxstay, tf, maxdev, maxvert;              /* LinkMaxStayOnSurface, SurfaceRampTangentFactor (x 1: ScaleByGapSize off), SurfaceRampMaxDeviation,
                                                         SurfaceRampMaxVerticalChange (mm) */
    C3Link *cn;                                       /* the connect's step block (FUN_180252d90), the linker's tool and drop (c3_lc_chord / c3_lc_drop) */
    int have, key; double end[3], dir[3];            /* the previous pass: its raster line (frag +0x70), its end and its unit tangent there */
    int nstay, nsafe, nrise, nkind1;                 /* links made stay-down / kept SAFE (of which: a rise above SurfaceRampMaxVerticalChange, a split kind 1) */
    long ncf230, nce270, ncf7b0;                     /* calls (FUN_1801cf230 / FUN_1801ce270 / FUN_1801cf7b0), for the trace comparison */
    double dia, dir0[3];                             /* ToolCutterDiameter (mm); the previous pass's end tangent unnormalised (FUN_18027ad40's vector) */
    int nretry, nret, next;                          /* rises: a straight mode-1 retry emitted / handed to the retract / the extension loop's link emitted */
    long ncf7b0x;                                    /* the extension drops (FUN_1801cf7b0 from 18019a59f) */
    int nwander;                                     /* mode-1 paths through the wander FUN_1801dde40 */
} C3StayDown;
static void c3_bez(const double c[4][3], double t, double *o) {
    double u = 1 - t, b0 = u * u * u, b1 = 3 * u * u * t, b2 = 3 * u * t * t, b3 = t * t * t;
    for (int i = 0; i < 3; i++) o[i] = b0 * c[0][i] + b1 * c[1][i] + b2 * c[2][i] + b3 * c[3][i];
}
typedef struct WlRamp WlRamp;
typedef struct { double (*c)[3]; float *t; double *p; int n, cap, rise, dbg, mode; double maxrise; C3StayDown *sd; const WlRamp *wr; int lift;
                 double *rm; int nrm;           /* rm: mode-1 nodes put in whose drop left them where they were (node flag 0x80, c3_sd_hwander) */
                 int wnd; double woff, wz0, *w; long nwnd; } C3Sd;   /* wnd: the node wander (c3_sd_wander); w: per node the wandered flag and offset */
static void wl_ramp_pt(const WlRamp *w, double t, double *o);
/* the connect's curve point at t (its virtual +8, FUN_1801dd430 hlc l.32-180): the cubic Bezier of the control points (Raster: no pieces, neither frag
   closed), else the Waterline surface ramp's blend of the two pieces (wl_ramp_pt) */
static void c3_sd_pt(const C3Sd *s, double t, double *o) { if (s->wr) wl_ramp_pt(s->wr, t, o); else c3_bez((const double (*)[3])s->c, t, o); }
/* a node: p = x y z, with the wander (s->wnd) also p[3] = the wandered flag (node +0x44 bit 0) and p[4..6] = its offset (+0x48..+0x58) */
static void c3_sd_add(C3Sd *s, float t, const double *p) {
    if (s->n == s->cap) { s->cap = s->cap ? 2 * s->cap : 32; s->t = realloc(s->t, sizeof(float) * s->cap); s->p = realloc(s->p, sizeof(double) * 3 * s->cap);
                          if (s->wnd) s->w = realloc(s->w, sizeof(double) * 4 * s->cap); }
    s->t[s->n] = t; memcpy(s->p + 3 * s->n, p, sizeof(double) * 3);
    if (s->wnd) memcpy(s->w + 4 * s->n, p + 3, sizeof(double) * 4);
    s->n++;
}
static void c3_sd_wander(C3Sd *s, const double *C, double *N, double t, const double *a, const double *b);
static int c3_sd_ce270(C3Sd *s, const char *k, const double *a, const double *b) {
    C3StayDown *sd = s->sd; sd->nce270++;
    int r = c3_lc_chord(sd->cn, a, b); sd->cn->ncc--;                         /* (counted here, not in the lead check's count) */
    if (s->dbg) fprintf(stderr, "%s %s (%.17g %.17g %.17g) (%.17g %.17g %.17g) -> %d\n", s->dbg == 1 ? "sd" : "sx", k, a[0], a[1], a[2], b[0], b[1], b[2], r);
    return r;
}
static void c3_sd_split(C3Sd *s, float ta, const double *a, float tb, const double *b, int depth);
/* the mode-1 connect's FUN_1801cd970 (x6 l.172-260) after FUN_1801cf230 = FUN_1801ce270 (split): the XY midpoint at the nodes' mean Z, dropped */
static void c3_sd_line(C3Sd *s, const double *a, const double *b, int split, int depth) {
    C3StayDown *sd = s->sd;
    double gx = a[0] - b[0], gy = a[1] - b[1], g2 = gx * gx + gy * gy, h2 = sd->cn->hmin * sd->cn->hmin;
    if (!split && !(g2 > h2)) { c3_sd_add(s, -1.0f, b); return; }
    double M[3] = { a[0] * 0.5 + b[0] * 0.5, a[1] * 0.5 + b[1] * 0.5, 0 };
    M[2] = a[2] == b[2] ? a[2] : b[2] * 0.5 + a[2] * 0.5;                    /* (FUN_1801cd970 l.193-197) */
    double z0 = M[2]; sd->ncf7b0++; sd->cn->ndrop--;
    int up = c3_lc_drop(sd->cn, M);
    if (s->dbg) fprintf(stderr, "%s cf7b0 (%.17g %.17g %.17g) z0 %.17g -> %d\n", s->dbg == 1 ? "sd" : "sx", M[0], M[1], M[2], z0, up);
    if (!split && g2 > h2) {
        double ex = b[0] - a[0], ey = b[1] - a[1], ez = b[2] - a[2], ee = ex * ex + ey * ey + ez * ez;
        double v = ee == 0.0 ? 0.0 : ((M[0] - a[0]) * ex + (M[1] - a[1]) * ey + (M[2] - a[2]) * ez) / ee; v = v < 0 ? 0 : v > 1 ? 1 : v;
        double fx = M[0] - (a[0] + v * ex), fy = M[1] - (a[1] + v * ey), fz = M[2] - (a[2] + v * ez);
        split = sqrt(fx * fx + fy * fy + fz * fz) > sd->cn->smt;
    }
    if (!split) { c3_sd_add(s, -1.0f, b); return; }
    if (up) { s->rise = 1; if (M[2] - z0 > s->maxrise) s->maxrise = M[2] - z0; }
    else {                                                                    /* FUN_180007eb0 (x6 l.306-345): the node virtual +0x20 with code 6 when the
                                                                                 dropped Z equals the curve's (code 5 otherwise): flag 0x80, removed by
                                                                                 FUN_1801d0240 after the reduce (traced on the ridge case w3) */
        s->rm = realloc(s->rm, sizeof(double) * 3 * (size_t)(s->nrm + 1)); memcpy(s->rm + 3 * s->nrm, M, sizeof M); s->nrm++;
    }
    if (depth > 200) { s->rise = 1; c3_sd_add(s, -1.0f, b); return; }       /* (a stack bound) */
    c3_sd_split(s, -1.0f, a, -1.0f, M, depth + 1);
    c3_sd_split(s, -1.0f, M, -1.0f, b, depth + 1);
}
/* the pair (ta, a) - (tb, b) of nodes (a / b: the dropped node points); b is added after the nodes put in between */
static void c3_sd_split(C3Sd *s, float ta, const double *a, float tb, const double *b, int depth) {
    C3StayDown *sd = s->sd;
    sd->ncf230++;
    int split = c3_sd_ce270(s, "ce270", a, b);                                 /* FUN_1801cf230: the nodes */
    if (s->mode == 1) { c3_sd_line(s, a, b, split, depth); return; }
    if (split) { double ca[3], cb[3]; c3_sd_pt(s, (double)ta, ca); c3_sd_pt(s, (double)tb, cb);
                 split = c3_sd_ce270(s, "ce270c", ca, cb); }                    /* mode 3: the curve points at ta / tb */
    float tm = ta; if (ta != tb) tm = ta * 0.5f + tb * 0.5f;                  /* the float mean */
    if (!split) {                                                             /* LinkSurfaceRampSmooth: the XY distance of the middle curve point from the line */
        double m[3], ca[3], cb[3]; c3_sd_pt(s, (double)tm, m);
        c3_sd_pt(s, (double)ta, ca); c3_sd_pt(s, (double)tb, cb);
        double dx = ca[0] - cb[0], dy = ca[1] - cb[1], dd = dx * dx + dy * dy, w = dd == 0.0 ? 0.5 : (dy * (m[1] - cb[1]) + dx * (m[0] - cb[0])) / dd;
        double ey = m[1] - (dy * w + cb[1]), ex = m[0] - (dx * w + cb[0]);
        split = sqrt(ey * ey + ex * ex) > sd->maxdev;
    }
    double gx = a[0] - b[0], gy = a[1] - b[1], g2 = gx * gx + gy * gy, h2 = sd->cn->hmin * sd->cn->hmin;
    if (!split && !(g2 > h2)) { c3_sd_add(s, tb, b); return; }                /* FUN_180007fd0: FUN_1801cd970 not called */
    if (!split && fabsf(ta - tb) < 1.1920929e-07f) { c3_sd_add(s, tb, b); return; }   /* FUN_1801cd970 mode 3 */
    double M[7] = { 0 }; c3_sd_pt(s, (double)tm, M);
    double z0 = M[2], C[3] = { M[0], M[1], M[2] }; sd->ncf7b0++; sd->cn->ndrop--;
    int up = c3_lc_drop(sd->cn, M);                                           /* FUN_1801cf7b0 at the connect's layer */
    if (up) s->lift = 1;
    if (s->dbg) fprintf(stderr, "%s cf7b0 (%.17g %.17g %.17g) z0 %.17g -> %d\n", s->dbg == 1 ? "sd" : "sx", M[0], M[1], M[2], z0, up);
    if (s->wnd) c3_sd_wander(s, C, M, (double)tm, a, b);                     /* FUN_1801cd970 l.230-232: the connect's virtual +0x28 (connect +0xb0, mode 3) */
    if (!split && g2 > h2) {                                                  /* the 3D distance of the dropped node from the chord a-b (FUN_180059560) */
        double ex = b[0] - a[0], ey = b[1] - a[1], ez = b[2] - a[2], ee = ex * ex + ey * ey + ez * ez;
        double v = ee == 0.0 ? 0.0 : ((M[0] - a[0]) * ex + (M[1] - a[1]) * ey + (M[2] - a[2]) * ez) / ee; v = v < 0 ? 0 : v > 1 ? 1 : v;
        double fx = M[0] - (a[0] + v * ex), fy = M[1] - (a[1] + v * ey), fz = M[2] - (a[2] + v * ez);
        split = sqrt(fx * fx + fy * fy + fz * fz) > sd->cn->smt;
    }
    if (!split) { c3_sd_add(s, tb, b); return; }
    if (M[2] > z0) s->rise = 1;                                               /* FUN_180007eb0 (x6 l.306-360): the lifted flag (node z above the curve z), */
    if (fabs(M[2] - z0) > s->maxrise) s->maxrise = fabs(M[2] - z0);          /* the largest |node z - curve z| (+0x38), on the node as FUN_1801cd970 left it */
    if (depth > 200) { s->rise = 1; c3_sd_add(s, tb, b); return; }           /* (not reached: the float t stops the subdivision; a stack bound) */
    c3_sd_split(s, ta, a, tm, M, depth + 1);
    c3_sd_split(s, tm, M, tb, b, depth + 1);
}
/* the wander of a mode-1 connect's node path (FUN_1801deaf0 / FUN_1801dde40, hl_wander above; c3_sd_wander below is the node wander FUN_1801d4990): its two end nodes carry 0x40, the nodes
   the reduce put in none; 1 = done (s->n updated), 0 = NOT DECODED */
static int c3_sd_hwander(C3Sd *s) {
    if (s->nrm) {                                                             /* FUN_1801d0240 (x10): the nodes flagged 0x80 go first */
        int m = 0;
        for (int i = 0; i < s->n; i++) {
            int del = 0; const double *q = s->p + 3 * i;
            for (int k = 0; k < s->nrm && !del; k++) del = i > 0 && i < s->n - 1 && !memcmp(q, s->rm + 3 * k, sizeof(double) * 3);
            if (!del) { if (m != i) memmove(s->p + 3 * m, q, sizeof(double) * 3); m++; }
        }
        if (s->dbg) fprintf(stderr, "%s d0240 %d -> %d\n", s->dbg == 1 ? "sd" : "sx", s->n, m);
        s->n = m; s->nrm = 0;
    }
    if (s->n <= 2) return 1;
    unsigned char *fl = calloc((size_t)s->n, 1); fl[0] = fl[s->n - 1] = 0x40;
    int n0 = s->n, m = hl_wander(s->p, s->n, fl); free(fl);
    if (s->dbg) fprintf(stderr, "%s wander %d -> %d\n", s->dbg == 1 ? "sd" : "sx", n0, m);
    if (!m) return 0;
    s->n = m; s->sd->nwander++;
    return 1;
}
/* The node wander (the connect's virtual +0x28 = FUN_1801d4990, decomp/hmm_linker_x14.c l.38-457; called by FUN_1801cd970 x6 l.230-232 for every new
   node of a mode-3 connect with +0xb0 = LinkAllowWandering 0x1eb1 set) on the dropped node N (7 doubles, c3_sd_add) at float t, C = the curve point at t
   (undropped), a / b = the segment's end nodes:
   - N = C (x, y and z equal, FUN_1800082c0 exact) -> unchanged;
   - the direction: both a and b wandered (+0x44 bit 0) -> the unit sum of their XY offsets; else FUN_1801d4840 (x14 l.1-37: the curve at t -+ 0.001 in
     double, clamped to 0 / 1, the unit (-dy, dx) of the difference), and when that is 0 the unit (-(a.y - b.y), a.x - b.x);
   - P+ / P- = N.xy +- direction x LinkWanderInitialOffset (connect +0xb8 = plan +0x1180) at z min(connect +0x80, C.z), each dropped (FUN_1801cf7b0
     at the node's layer); N below both (strict) -> unchanged;
   - else bisect from M = N: while |P+ - P-|^2 > the step block's +8 (StepMinHorizontalChange^2): the segment (P+, M) or (M, P-) farther from C
     (FUN_18005ab30, squared) is dropped - d(C, M P-) <= d(C, P+ M) -> P+ = M, else P- = M; M = the XY mean (P+ when both XY equal) at the mean Z
     (P+.z when equal), dropped; after 1000 rounds it stops when the gap stops shrinking (the DLL's "WanderedPosition abandoned" log; not traced);
   - E = P- when P-.z <= P+.z, else P+; E.xy != N.xy -> the node moves to E with the flag set and the offset E - N (x14 l.420-436). */
static void c3_sd_wander(C3Sd *s, const double *C, double *N, double t, const double *a, const double *b) {
    C3StayDown *sd = s->sd;
    if (N[0] == C[0] && N[1] == C[1] && N[2] == C[2]) return;
    double dx, dy;
    if (a[3] != 0.0 && b[3] != 0.0) {
        double sy = a[5] + b[5], sx = a[4] + b[4], l = sqrt(sx * sx + sy * sy); if (l == 0.0) l = 1.0;
        dy = (1.0 / l) * sy; dx = (1.0 / l) * sx;
    } else {
        double t0 = t - 0.001, t1 = t + 0.001, A[3], B[3];
        c3_sd_pt(s, t0 <= 0.0 ? 0.0 : t0, A); c3_sd_pt(s, t1 >= 1.0 ? 1.0 : t1, B);
        double ux = B[0] - A[0], uy = -(B[1] - A[1]), l = sqrt(uy * uy + ux * ux); if (l == 0.0) l = 1.0;
        dy = (1.0 / l) * ux; dx = uy * (1.0 / l);
        if (sqrt(dy * dy + dx * dx) == 0.0) {
            double ey = a[1] - b[1], ex = a[0] - b[0], m = sqrt(-ey * -ey + ex * ex); if (m == 0.0) m = 1.0;
            dy = (1.0 / m) * ex; dx = (1.0 / m) * -ey;
        }
    }
    double z0 = s->wz0; if (C[2] < z0) z0 = C[2];
    double off = s->woff;
    double Pp[3] = { N[0] + dx * off, N[1] + dy * off, z0 }, Pm[3] = { N[0] - dx * off, N[1] - dy * off, z0 };
    sd->cn->ndrop -= 2; c3_lc_drop(sd->cn, Pp); c3_lc_drop(sd->cn, Pm);
    if (N[2] < Pp[2] && N[2] < Pm[2]) return;
    double M[3] = { N[0], N[1], N[2] }, h2 = sd->cn->hmin * sd->cn->hmin, last = 0.0;
    for (int it = 1;; it++) {
        double gz = Pp[2] - Pm[2], gy = Pp[1] - Pm[1], gx = Pp[0] - Pm[0], g = gy * gy + gx * gx + gz * gz;
        if (!(g > h2)) break;
        double d1 = c3_seg_d2(C, Pp, M), d2 = c3_seg_d2(C, M, Pm);
        if (d2 <= d1) memcpy(Pp, M, sizeof M); else memcpy(Pm, M, sizeof M);
        if (Pp[0] == Pm[0] && Pp[1] == Pm[1]) { M[0] = Pp[0]; M[1] = Pp[1]; }
        else { M[0] = Pp[0] * 0.5 + Pm[0] * 0.5; M[1] = Pp[1] * 0.5 + Pm[1] * 0.5; }
        M[2] = Pp[2] == Pm[2] ? Pp[2] : Pm[2] * 0.5 + Pp[2] * 0.5;
        sd->cn->ndrop--; c3_lc_drop(sd->cn, M);
        double cz = Pp[2] - Pm[2], cy = Pp[1] - Pm[1], cx = Pp[0] - Pm[0], gap = sqrt(cy * cy + cx * cx + cz * cz);
        if (it == 1000) last = gap;
        else if (it > 1000) { int stop = gap <= last; last = gap; if (stop) break; }
    }
    const double *E = Pm[2] <= Pp[2] ? Pm : Pp;
    s->nwnd++;
    if (s->dbg) fprintf(stderr, "sd wander (%.17g %.17g %.17g) -> (%.17g %.17g %.17g)\n", N[0], N[1], N[2], E[0], E[1], E[2]);
    if (E[0] == N[0] && E[1] == N[1]) { N[3] = 0.0; return; }
    N[3] = 1.0; N[4] = E[0] - N[0]; N[5] = E[1] - N[1]; N[6] = E[2] - N[2];
    N[0] = E[0]; N[1] = E[1]; N[2] = E[2];
}
/* The mode-3 checks after the reduce (FUN_1801d2bd0 x1 l.1271-1281), on the nodes first .. last:
   - FUN_1801d3a60 (x14 l.458-532): the mean 3D distance of the nodes from the curve at their t, [0] at the positions without the wander offsets, [1] with;
   - FUN_1801d4270 (x2 l.248-440; dis 1801d4270-1801d4820): over the node triples (a, b, c) the largest cosine of the angle at b (the unit vectors b->a
     and b->c), [0] without the offsets, [1] with (from -2.0);
   - when ([0] = 0, [1] = 0, [0] / [1] < LinkWanderDistanceRatioLo or ([0] / [1] < LinkWanderDistanceRatioHi and the cosine without < the cosine with))
     FUN_1801d3c20 (x3 l.808-1035): the path lengths from the first node (without / with), each node's Z raised to the line first -> last (the current
     end nodes, the node's projection clamped to the segment) where that is higher; the length without < the length with -> FUN_1801d39e0 (x14
     l.534-560) takes every offset back. LinkWanderDistanceRatioLo / Hi 0x1b2e / 0x1b2f default 2.0 / 30.0 (FUN_1803a9720's neighbour hl
     l.12295-12309; connect +0x188 / +0x190). Returns 1 when the wander was undone. */
static int c3_sd_wcheck(C3Sd *s) {
    int n = s->n; if (n < 2) return 0;
    const double *P = s->p, *W = s->w;
    #define WU(i, k) (W[4 * (i)] != 0.0 ? P[3 * (i) + (k)] - W[4 * (i) + 1 + (k)] : P[3 * (i) + (k)])
    double du = 0.0, dw = 0.0;
    for (int i = 0; i < n; i++) {
        double c[3]; c3_sd_pt(s, (double)s->t[i], c);
        double u0 = WU(i, 0), u1 = WU(i, 1), u2 = WU(i, 2);
        du += sqrt((c[1] - u1) * (c[1] - u1) + (c[0] - u0) * (c[0] - u0) + (c[2] - u2) * (c[2] - u2));
        dw += sqrt((c[1] - P[3 * i + 1]) * (c[1] - P[3 * i + 1]) + (c[0] - P[3 * i]) * (c[0] - P[3 * i]) + (c[2] - P[3 * i + 2]) * (c[2] - P[3 * i + 2]));
    }
    du = (1.0 / n) * du; dw = (1.0 / n) * dw;
    double cu = -2.0, cw = -2.0;
    for (int i = 1; i + 1 < n; i++) {
        double v[3][3], u[3][3];
        for (int k = 0; k < 3; k++) for (int j = 0; j < 3; j++) { v[k][j] = P[3 * (i - 1 + k) + j]; u[k][j] = WU(i - 1 + k, j); }
        double ax = v[0][0] - v[1][0], ay = v[0][1] - v[1][1], az = v[0][2] - v[1][2], la = sqrt(ay * ay + ax * ax + az * az); if (la == 0.0) la = 1.0;
        double cx = v[2][0] - v[1][0], cy = v[2][1] - v[1][1], cz = v[2][2] - v[1][2], lc = sqrt(cy * cy + cx * cx + cz * cz); if (lc == 0.0) lc = 1.0;
        la = 1.0 / la; lc = 1.0 / lc;
        double kw = lc * cy * la * ay + lc * cx * la * ax + lc * cz * la * az;
        double bx = u[0][0] - u[1][0], by = u[0][1] - u[1][1], bz = u[0][2] - u[1][2], lb = sqrt(by * by + bx * bx + bz * bz); if (lb == 0.0) lb = 1.0;
        double ex = u[2][0] - u[1][0], ey = u[2][1] - u[1][1], ez = u[2][2] - u[1][2], le = sqrt(ey * ey + ex * ex + ez * ez); if (le == 0.0) le = 1.0;
        lb = 1.0 / lb; le = 1.0 / le;
        double ku = le * ey * lb * by + le * ex * lb * bx + le * ez * lb * bz;
        if (cw <= kw) cw = kw;
        if (cu <= ku) cu = ku;
    }
    int undo = 0;
    if (du == 0.0 || dw == 0.0 || du / dw < 2.0 || (du / dw < 30.0 && cu < cw)) {
        const double *A = P, *B = P + 3 * (n - 1);
        double ex = B[0] - A[0], ey = B[1] - A[1], ez = B[2] - A[2], ee = ey * ey + ex * ex + ez * ez;
        int same = A[0] == B[0] && A[1] == B[1] && A[2] == B[2];
        double pu[3] = { WU(0, 0), WU(0, 1), WU(0, 2) }, pw[3] = { A[0], A[1], A[2] }, lu = 0.0, lw = 0.0;
        for (int i = 1; i < n; i++) {
            double U[3] = { WU(i, 0), WU(i, 1), WU(i, 2) }; const double *Q = P + 3 * i;
            double r[2][3];
            for (int k = 0; k < 2; k++) {
                const double *X = k ? Q : U;
                double v = ee == 0.0 ? 0.5 : (ey * (X[1] - A[1]) + ex * (X[0] - A[0]) + ez * (X[2] - A[2])) / ee;
                if (ee != 0.0) v = v < 0.0 ? 0.0 : v > 1.0 ? 1.0 : v;
                if (same) memcpy(r[k], A, sizeof r[k]);
                else { double w = 1.0 - v; r[k][0] = A[0] * w + B[0] * v; r[k][1] = A[1] * w + B[1] * v; r[k][2] = A[2] * w + B[2] * v; }
            }
            double zu = U[2] < r[0][2] ? r[0][2] : U[2], zw = Q[2] < r[1][2] ? r[1][2] : Q[2];
            lu += sqrt((pu[1] - U[1]) * (pu[1] - U[1]) + (pu[0] - U[0]) * (pu[0] - U[0]) + (pu[2] - zu) * (pu[2] - zu));
            lw += sqrt((pw[1] - Q[1]) * (pw[1] - Q[1]) + (pw[0] - Q[0]) * (pw[0] - Q[0]) + (pw[2] - zw) * (pw[2] - zw));
            pu[0] = U[0]; pu[1] = U[1]; pu[2] = zu; pw[0] = Q[0]; pw[1] = Q[1]; pw[2] = zw;
        }
        if (s->dbg) fprintf(stderr, "sd wcheck dist %.17g %.17g cos %.17g %.17g len %.17g %.17g\n", du, dw, cu, cw, lu, lw);
        if (lu < lw) {
            undo = 1;
            for (int i = 0; i < n; i++) if (s->w[4 * i] != 0.0) {
                for (int k = 0; k < 3; k++) s->p[3 * i + k] -= s->w[4 * i + 1 + k];
                s->w[4 * i] = 0.0; s->w[4 * i + 1] = s->w[4 * i + 2] = s->w[4 * i + 3] = 0.0;
            }
        }
    } else if (s->dbg) fprintf(stderr, "sd wcheck dist %.17g %.17g cos %.17g %.17g kept\n", du, dw, cu, cw);
    #undef WU
    return undo;
}
/* a mode-1 connect a -> b (FUN_1801d2bd0 on a connect made with mode 1, FUN_180177a90(.., 1)): FUN_1801cf230 = FUN_1801ce270 on the nodes,
   FUN_1801cd970's XY midpoint at the mean Z, dropped (c3_sd_split mode 1); its path in s (debug lines "sx"); s->rise = the lifted flag +0xc8,
   s->maxrise = +0x38 */
static void c3_sd_line1(C3StayDown *sd, C3Sd *s, const double *a, const double *b) {
    memset(s, 0, sizeof *s); s->mode = 1; s->sd = sd; s->dbg = getenv("MCAM_SD_DEBUG") ? 2 : 0;
    c3_sd_add(s, 0.0f, a); c3_sd_split(s, 0.0f, a, 1.0f, b, 0);
}
/* FUN_18019a310 (hk l.6655-6830, dis 18019a310-18019a69f): the pass extension at the pass point P along the unit direction T. From *ext (first
   SurfaceRampMinPassExtension) in steps of `step` up to `max` (SurfaceRampMaxPassExtension; the step past it is clamped to it and tried once more):
   Q = P + ext T (computed as ext T + P); a mode-1 connect (FUN_1801d1c20 with the mode struct 1 and the base Z +0xa8 = min(P.z, Q.z): dis
   18019a507-18019a535) drops Q's XY from that base Z (FUN_1801cf7b0 at 18019a59a); when the drop is not above Q.z, FUN_1801d2bd0 runs the connect
   P -> Q and the extension is taken when no node was lifted (+0xc8 == 0, 18019a5fb). *ext advances after every try, also after the taken one (as the
   DLL leaves it). 1 = taken, Q in q. */
static int c3_sd_ext(C3StayDown *sd, const double *P, const double *T, double *ext, double step, double max, double *q) {
    int last = 0, ok = 0, dbg = getenv("MCAM_SD_DEBUG") != NULL;
    for (;;) {
        double e = *ext;
        q[0] = e * T[0] + P[0]; q[1] = e * T[1] + P[1]; q[2] = e * T[2] + P[2];
        double base = P[2] < q[2] ? P[2] : q[2], D[3] = { q[0], q[1], base };
        sd->ncf7b0x++; sd->cn->ndrop--;
        c3_lc_drop(sd->cn, D);
        if (dbg) fprintf(stderr, "sx ext (%.17g %.17g %.17g) z0 %.17g -> %.17g\n", q[0], q[1], q[2], base, D[2]);
        if (!(D[2] > q[2])) { C3Sd s; c3_sd_line1(sd, &s, P, q); ok = !s.rise; free(s.t); free(s.p); free(s.rm); }
        if (last) break;
        *ext = step + e;
        if (max < step + e) { *ext = max; last = 1; }
        if (ok) return 1;
    }
    return ok;
}
/* the stay-down link from sd->end to xyz[0] (the next pass xyz[0..m-1]) when it is decoded; 1 = emitted, 2 = the retract FUN_1801a1d70 (the caller's
   c3_link), 0 = not decoded (SAFE) */
static int c3_staydown(C3StayDown *sd, MB *b, const double *xyz, int m, int key, double feed) {
    if (m < 2 || !sd->have) return 0;
    const double *P0 = sd->end, *P1 = xyz;
    if (!(hypot(P1[0] - P0[0], P1[1] - P0[1]) < sd->maxstay)) return 0;       /* LinkMaxStayOnSurface (hk l.33551): else a retract */
    double T1[3] = { xyz[3] - xyz[0], xyz[4] - xyz[1], xyz[5] - xyz[2] }, n1 = sqrt(T1[0] * T1[0] + T1[1] * T1[1] + T1[2] * T1[2]);
    if (!(n1 > 0)) return 0;
    double c[4][3];
    for (int i = 0; i < 3; i++) { c[0][i] = P0[i]; c[1][i] = P0[i] + sd->dir[i] * sd->tf; c[2][i] = P1[i] - T1[i] / n1 * sd->tf; c[3][i] = P1[i]; }
    int mode = key == sd->key ? 1 : 3;                                        /* FUN_1801c3dd0: the same raster line stays kind 1 */
    C3Sd s = { c, NULL, NULL, 0, 0, 0, getenv("MCAM_SD_DEBUG") != NULL, mode, 0.0, sd, NULL, 0, NULL, 0, 0, 0.0, 0.0, NULL, 0 };
    if (s.dbg) fprintf(stderr, "sd link %d (%.17g %.17g %.17g) (%.17g %.17g %.17g)\n", mode, P0[0], P0[1], P0[2], P1[0], P1[1], P1[2]);
    c3_sd_add(&s, 0.0f, P0);
    c3_sd_split(&s, 0.0f, P0, 1.0f, P1, 0);
    int ok = !(s.maxrise > sd->maxvert) && !(mode == 1 && !c3_sd_hwander(&s)); /* a kind-1 path: the wander (FUN_1801dde40); else below */
    if (ok) for (int k = 1; k < s.n; k++) mv(b, 0, s.p[3 * k], s.p[3 * k + 1], s.p[3 * k + 2], feed);
    free(s.t); free(s.p); free(s.rm);
    if (ok) { sd->nstay++; return 1; }
    if (!(s.maxrise > sd->maxvert)) { sd->nsafe++; sd->nkind1++; return 0; }
    /* The rise above SurfaceRampMaxVerticalChange (FUN_180199220 hk l.6203-6560). Raster's passes carry no frag +0x78 and the connect mode's +8 / +0x50
       are empty (traced: the extension runs on every such link of the synthetic cases, formats/hst_linker.md 22), so the pass-extension loop runs: the
       previous pass extended along its end tangent T0 (FUN_18027ad40 at the end, x 1 / |T|), then the next pass backwards along -T1 (its start tangent,
       x 1 / |T| x -1); SurfaceRampMinPassExtension 0x1ef0 = 0.1 x SurfaceRampMaxPassExtension 0x1ef1 = 0.5 x ToolCutterDiameter (defaults hl
       l.13326-13345, not written by mckernel). When both are taken the loop below connects the extension ends anew and emits the extensions
       (FUN_1801a54f0 tag 0x13d4), repeating with longer extensions while that connect rises. When one is not taken on the first round (LAB_180199e80 ->
       LAB_180199eaa): a connect of mode != 1 is retried as a mode-1 connect between the pass ends (FUN_1801d1e70 with FUN_180177a90(.., 1), hk
       l.6510-6535); then (hk l.6537-6560, FUN_1803a4400 first) the connect is emitted when its +0x38 is not above SurfaceRampMaxVerticalChange, else
       the retract FUN_1801a1d70 with a kind-2 link struct, flag 1 (= FUN_180198ef0's retract between passes, hk l.5832-5838: the caller's c3_link). A
       retry that splits (its node path; the wander question of kind 1's FUN_1801dde40) keeps SAFE. */
    double mx = 0.5 * sd->dia, mn = 0.1 * mx, e0 = mn, e1 = mn, q0[3], q1[3], ta[3], tb[3];
    double n0 = sqrt(sd->dir0[0] * sd->dir0[0] + sd->dir0[1] * sd->dir0[1] + sd->dir0[2] * sd->dir0[2]), r0 = n0 == 0.0 ? 1.0 : 1.0 / n0, r1 = 1.0 / n1;
    for (int i = 0; i < 3; i++) { ta[i] = r0 * sd->dir0[i]; tb[i] = r1 * T1[i] * -1.0; }
    int ext = c3_sd_ext(sd, P0, ta, &e0, mn, mx, q0) && c3_sd_ext(sd, P1, tb, &e1, mn, mx, q1);
    if (s.dbg) fprintf(stderr, "sx rise %.17g ext %d\n", s.maxrise, ext);
    if (ext) {
        /* Both extensions taken (hk l.6283-6497): the loop. A side whose extension reached SurfaceRampMaxPassExtension (the ext value == the maximum
           after its try: local_res8 / bVar3) is not extended again. Each round builds the two extension frags - A from the previous pass's end to Q_A,
           B from Q_B to the next pass's start (FUN_180118ee0 + FUN_180121820 / FUN_180121900, emitted by FUN_1801a54f0 tag 0x13d4) - puts them into a
           copy of the connect mode (FUN_180177b90; its +0x20 / +0x28 = local_4c8 / local_4c0) and connects Q_A -> Q_B with a new connect of that mode
           (FUN_1801d1e70 at hk l.6458-6470, the same arguments as FUN_1801a8fe0's; FUN_1801d2bd0 at 180199e23): in mode 3 its curve (FUN_1801d2110 x3
           l.3100-3175) runs from frag A's end along its end tangent to frag B's start along its start tangent (FUN_18027ad40 of the 2-point frags,
           x 1 / |v|), length SurfaceRampTangentFactor. The loop ends when that connect does not rise above SurfaceRampMaxVerticalChange (bVar23), or
           when both sides are at the maximum (LAB_180199e80 with bVar23 as it is), or when a further extension is not taken (LAB_180199e80, bVar23
           false). bVar23 -> (hk l.6537-6607) the extension A, the connect's nodes and the extension B at the feed (FUN_1801a56d0 of local_c80, the
           connect frag, local_c88); else LAB_180199eaa below with the last connect (mode 1: no retry, the retract). */
        int atA = 0, atB = 0, good = 0;
        C3Sd lp = { 0 };
        for (;;) {
            if (e0 == mx) atA = 1;
            if (e1 == mx) atB = 1;
            double va[3] = { q0[0] - P0[0], q0[1] - P0[1], q0[2] - P0[2] }, vb[3] = { P1[0] - q1[0], P1[1] - q1[1], P1[2] - q1[2] };
            double na = sqrt(va[0] * va[0] + va[1] * va[1] + va[2] * va[2]), nb = sqrt(vb[0] * vb[0] + vb[1] * vb[1] + vb[2] * vb[2]);
            na = 1.0 / (na == 0.0 ? 1.0 : na); nb = 1.0 / (nb == 0.0 ? 1.0 : nb);
            double c2[4][3];
            for (int i = 0; i < 3; i++) { c2[0][i] = q0[i]; c2[1][i] = na * va[i] * sd->tf + q0[i]; c2[2][i] = q1[i] - nb * vb[i] * sd->tf; c2[3][i] = q1[i]; }
            free(lp.t); free(lp.p); free(lp.rm);
            C3Sd l0 = { c2, NULL, NULL, 0, 0, 0, getenv("MCAM_SD_DEBUG") ? 2 : 0, mode, 0.0, sd }; lp = l0;
            if (lp.dbg) fprintf(stderr, "sx loop (%.17g %.17g %.17g) (%.17g %.17g %.17g)\n", q0[0], q0[1], q0[2], q1[0], q1[1], q1[2]);
            c3_sd_add(&lp, 0.0f, q0);
            c3_sd_split(&lp, 0.0f, q0, 1.0f, q1, 0);
            lp.c = NULL;
            good = !(lp.maxrise > sd->maxvert);
            if (lp.dbg) fprintf(stderr, "sx loop rise %.17g ext %.17g %.17g\n", lp.maxrise, e0, e1);
            if (good || (atA && atB)) break;
            if (!atA && !c3_sd_ext(sd, P0, ta, &e0, mn, mx, q0)) break;
            if (!atB && !c3_sd_ext(sd, P1, tb, &e1, mn, mx, q1)) break;
        }
        int emit = good && !(mode == 1 && !c3_sd_hwander(&lp));                /* a kind-1 connect: the wander (FUN_1801dde40) */
        if (emit) {
            mv(b, 0, q0[0], q0[1], q0[2], feed);
            for (int k = 1; k < lp.n; k++) mv(b, 0, lp.p[3 * k], lp.p[3 * k + 1], lp.p[3 * k + 2], feed);
            mv(b, 0, P1[0], P1[1], P1[2], feed);
        }
        free(lp.t); free(lp.p); free(lp.rm);
        if (emit) { sd->nstay++; sd->next++; return 1; }
        if (good) { sd->nsafe++; sd->nkind1++; return 0; }
        if (mode == 1) { sd->nret++; return 2; }
    } else if (mode == 1) { sd->nret++; return 2; }
    C3Sd r; c3_sd_line1(sd, &r, P0, P1);
    int ret = r.maxrise > sd->maxvert, emit = !ret && c3_sd_hwander(&r);      /* the retry's path after the wander (FUN_1801dde40) */
    if (emit) for (int k = 1; k < r.n; k++) mv(b, 0, r.p[3 * k], r.p[3 * k + 1], r.p[3 * k + 2], feed);
    free(r.t); free(r.p); free(r.rm);
    if (emit) { sd->nstay++; sd->nretry++; return 1; }
    if (ret) { sd->nret++; return 2; }
    sd->nsafe++; sd->nkind1++; return 0;
}
/* FUN_1801990c0 (hk l.5868-5915, dis 1801990c0-18019920e) with LinkRetractStyle 2 (its 4th argument, plan +0x1109): the mode-1 connect A -> B
   (FUN_1801d1c20 + FUN_1801d2bd0, layers 0, the wander flag set: traced, the new nodes start at the mean Z of their neighbours) - FUN_1801cf230 =
   FUN_1801ce270 on the nodes, FUN_1801cd970's XY midpoint dropped (c3_lc_drop), split when farther than StepMachTolerance from the chord - and
   its highest node z (+0x30, FUN_180006910 x3 l.40-125); h = LinkZClearance when that is not below it, else the highest node + 1.0 (mm), and at
   least max(A.z, B.z). Checked call by call against mchmm.dll (HMM_TRACE inside FUN_1801990c0, formats/hst_linker.md 21). */
static void c3_lk_mid1(C3Link *lk, const double *a, const double *b, double *zmax, int depth) {
    lk->npz_ce++;
    int split = c3_lc_chord(lk, a, b); lk->ncc--;
    int dbg = getenv("MCAM_LK_DEBUG") != NULL;
    if (dbg) fprintf(stderr, "rt ce270 (%.17g %.17g %.17g) (%.17g %.17g %.17g) -> %d\n", a[0], a[1], a[2], b[0], b[1], b[2], split);
    double gx = a[0] - b[0], gy = a[1] - b[1], g2 = gx * gx + gy * gy;
    if (!split && !(g2 > lk->hmin * lk->hmin)) return;
    double M[3] = { a[0] * 0.5 + b[0] * 0.5, a[1] * 0.5 + b[1] * 0.5, a[2] == b[2] ? a[2] : b[2] * 0.5 + a[2] * 0.5 };
    double z0 = M[2]; lk->npz_drop++; lk->ndrop--;
    int up = c3_lc_drop(lk, M);
    if (dbg) fprintf(stderr, "rt cf7b0 (%.17g %.17g %.17g) z0 %.17g -> %d\n", M[0], M[1], M[2], z0, up);
    if (!split && g2 > lk->hmin * lk->hmin) {
        double ex = b[0] - a[0], ey = b[1] - a[1], ez = b[2] - a[2], ee = ex * ex + ey * ey + ez * ez;
        double v = ee == 0.0 ? 0.0 : ((M[0] - a[0]) * ex + (M[1] - a[1]) * ey + (M[2] - a[2]) * ez) / ee; v = v < 0 ? 0 : v > 1 ? 1 : v;
        double fx = M[0] - (a[0] + v * ex), fy = M[1] - (a[1] + v * ey), fz = M[2] - (a[2] + v * ez);
        split = sqrt(fx * fx + fy * fy + fz * fz) > lk->smt;
    }
    if (!split) return;
    if (M[2] > *zmax) *zmax = M[2];                                           /* FUN_180007eb0: the highest inserted node */
    if (depth > 200) return;                                                  /* (a stack bound, not reached) */
    c3_lk_mid1(lk, a, M, zmax, depth + 1);
    c3_lk_mid1(lk, M, b, zmax, depth + 1);
}
static double c3_lk_pathz(C3Link *lk, const double *A, const double *B) {
    if (A[0] == B[0] && A[1] == B[1] && A[2] == B[2]) return A[2];           /* FUN_18002d030: the same point */
    double hz = fmax(A[2], B[2]);
    c3_lk_mid1(lk, A, B, &hz, 0);
    double h = lk->clr < hz ? hz + 1.0 : lk->clr;
    return fmax(h, fmax(A[2], B[2]));
}
/* The exit's FUN_1801a44a0 (param_5 = 0) on the previous pass, already emitted at the end of b (its points from the second on, c3_emit_run): the
   moves past the 3D length L3 - v come off and the trim point P goes on. 0 = b's tail is not that pass (the caller keeps SAFE, nothing changed) */
static int c3_lk_cut_prev(C3Link *lk, MB *b, double v, int doit) {
    const double *pp = lk->pp; int m = lk->ppn, k; double L3 = hl_len3(pp, m), P[3]; int seg;
    hl_at3(pp, m, L3 - fabs(v), P, &seg);
    int pop = m - 1 - seg;                                                    /* the vertices after P's segment start: seg + 1 .. m - 1 */
    if (pop < 1 || b->n < pop) return 0;
    for (k = 0; k < pop; k++) { V3 l = b->m[b->n - 1 - k].p; const double *e = pp + 3 * (m - 1 - k); if (l.x != e[0] || l.y != e[1] || l.z != e[2] || b->m[b->n - 1 - k].rapid) return 0; }
    if (!doit) return 1;
    b->n -= pop;
    mv(b, 0, P[0], P[1], P[2], b->m[b->n].feed);
    return 1;
}
/* the side's lead after a fitting trim (hl_rise *s): exit [Q, C', T'] / approach [T', C', Q] (FUN_1801d8ce0), or Q alone (FUN_1801d7b00) */
static const double *c3_lk_tq(const HlSide *s, int ex) { return ex ? s->o.p6 : s->o.p8; }
static const double *c3_lk_tt(const HlSide *s, int ex) { return s->one ? c3_lk_tq(s, ex) : ex ? s->o.p8 : s->o.p6; }
/* the exit with a fitting trim: the previous pass cut at P, FUN_1801a47b0's arcs P -> Q, the fitted arc Q -> T' (the connect's nodes) */
static int c3_lk_trim_out(C3Link *lk, MB *b, const HlSide *s, double R, double feed) {
    if (!c3_lk_cut_prev(lk, b, s->o.v, 1)) return 0;
    if (!hl_trim_arcs(lk, b, lk->pp, lk->ppn, 1, R, s->o.v, s->o.c0, s->a0, 0.0, feed)) return 0;
    if (!s->one) hl_arc_to(lk, b, s->o.p7, c3_lk_tt(s, 1), c3_lc_r(s->o.p7, c3_lk_tt(s, 1)), feed);
    lk->ntrim++;
    return 1;
}
/* the approach with a fitting trim, from T' (reached): the fitted arc T' -> Q, FUN_1801a47b0's arcs Q -> P; the pass then starts at P (lk->tin) */
static int c3_lk_trim_in(C3Link *lk, MB *b, const HlSide *s, const double *xyz, int m, double R, double feed) {
    const double *Q = c3_lk_tq(s, 0);
    if (!s->one) hl_arc_to(lk, b, s->o.p7, Q, c3_lc_r(s->o.p7, Q), feed);
    if (!hl_trim_arcs(lk, b, xyz, m, 0, R, s->o.v, s->o.c0, s->a0, Q[2], feed)) return 0;
    lk->tin = 1; lk->tinv = fabs(s->o.v); lk->ntrim++;
    return 1;
}
/* LinkTrimmingStyle 2 (record 0x16d1 = 2, plan +0x110a / +0x110b both 0): a lead connect called with param_4 = 1 skips the lead nodes -
   FUN_1801db570 (x7 l.1-120; the exit's FUN_1801daf90 the mirror) leaves FUN_1801db820 out and runs FUN_1801d7b00 with the lead radius (the plan's
   +0x1128 LinkVerticalLeadInRadius / +0x1130 Out; 0 when the frag's length +0x1d8 <= 0, never on a pass): FUN_180171b50 with overlap 0 on
   FUN_1801dbf80's pass nodes (hl_rise's second half); v != 0 leaves the one node Q (x8 l.226-290), v = 0 no lead node at all. Who calls with
   param_4 = 1: the retract's first FUN_1801d69f0 call for both sides (hk l.11935-11949: (style == 2), the exit only with param_6), its second call
   for a side whose trim fits (hk l.12868-12880), the first approach's first call (hk l.3112-3118; Raster is kind 1) and the final exit's first
   call (hk l.5478-5485); the second calls of those two pass 0 (+0x110b is 0: hk l.3155-3162 / 5519-5526) with the attempts off. Traced on e4
   (c45 with style 2, LinkMaxAllowedTrimming 0.25 in): 70 FUN_1801d7b00, 70 FUN_180171b50, no FUN_1801d8240, 64 trimmings.
   One side's skip call: 3 = a trim that fits (*s: one node), 4 = no lead (v = 0), 5 = the trim does not fit (the second call: the lead nodes,
   attempts off), 0 = NOT DECODED */
static int c3_lk_s2(C3Link *lk, const double *xyz, int m, int ex, double R, HlSide *sd) {
    memset(sd, 0, sizeof *sd); sd->one = 1;
    if (m < 2) return 0;
    double v = 0.0;
    if (R != 0.0) {
        double *q = malloc(sizeof(double) * 3 * (size_t)(m + 1));
        int n = hl_pnodes(xyz, m, ex, (double)2.5f * R, q), ok = hl_fit(q, n, R, ex, 0.0, &sd->o);
        free(q);
        if (!ok) return 0;
        lk->nfit++;
        if (getenv("MCAM_LK_DEBUG")) fprintf(stderr, "la trim v %.17g c0 %.17g cnt %d (style 2 %s)\n", sd->o.v, sd->o.c0, sd->o.cnt, ex ? "out" : "in");
        if (sd->o.v != 0.0 && sd->o.cnt != 0) return 0;                       /* a closed pass walked round: NOT DECODED */
        v = sd->o.v;
    }
    if (!(fabs(v) <= lk->maxtrim && fabs(v) < c3_lk_xylen(xyz, m))) return 5;
    return v != 0.0 ? 3 : 4;
}
/* the approach of the pass xyz (lead-in) and, when ex is set, the exit of the previous pass (lead-out) with the retract between them; 1 = emitted */
static int c3_link(C3Link *lk, MB *b, const double *xyz, int m, int ex, double feed, double plunge) {
    if (m < 2) return 0;
    double Ti[3] = { xyz[3] - xyz[0], xyz[4] - xyz[1], xyz[5] - xyz[2] }, ni = sqrt(Ti[0] * Ti[0] + Ti[1] * Ti[1] + Ti[2] * Ti[2]);
    if (!(ni > 0)) return 0;
    for (int i = 0; i < 3; i++) Ti[i] /= ni;
    C3Lead Li, Lo; double ti[3], to[3], h = lk->clr; int vin = 0, vout = 0, tro = 0, tri = 0, nlo = 0, nli = 0; HlSide so, si;
    if (lk->rin > 0 && !c3_lk_lead(xyz, Ti, lk->rin, 1, &Li)) return 0;
    if (lk->tstyle == 2) {                                                    /* LinkTrimmingStyle 2: the skip calls (c3_lk_s2) */
        if (ex && (!lk->have || (lk->rout > 0 && !c3_lk_lead(lk->end, lk->dir, lk->rout, 0, &Lo)))) return 0;
        int mo = ex ? c3_lk_s2(lk, lk->pp, lk->ppn, 1, lk->rout, &so) : 4, mi = c3_lk_s2(lk, xyz, m, 0, lk->rin, &si);
        if (!mo || !mi) { lk->nblock++; return 0; }
        if (mo == 5 || mi == 5) {                                             /* the second call: a fitting side skips again, the other gets its lead */
            if (ex && mo != 5) mo = c3_lk_s2(lk, lk->pp, lk->ppn, 1, lk->rout, &so);
            if (!ex) ;
            else if (mo == 5 && lk->rout > 0) { int r = c3_lc_lead_r(lk, lk->end, &Lo, 0); vout = r == 2; memcpy(to, Lo.top, sizeof to); }
            else if (mo == 5) memcpy(to, lk->end, sizeof to);
            if (mi != 5) mi = c3_lk_s2(lk, xyz, m, 0, lk->rin, &si);
            else if (lk->rin > 0) { int r = c3_lc_lead_r(lk, xyz, &Li, 1); vin = r == 2; memcpy(ti, Li.top, sizeof ti); }
            else memcpy(ti, xyz, sizeof ti);
            if (!mo || !mi) { lk->nblock++; return 0; }
        }
        if (ex) {
            if (mo == 3) { if (fabs(so.o.c0) > fabs(so.o.v) || !c3_lk_cut_prev(lk, b, so.o.v, 0)) { lk->nblock++; return 0; } tro = 1; memcpy(to, c3_lk_tt(&so, 1), sizeof to); }
            else if (mo == 4) { nlo = 1; memcpy(to, lk->end, sizeof to); }
            if (vout) { memcpy(to, lk->end, sizeof to); to[2] += c3_lc_r(Lo.C, Lo.top); lk->nvert++; }   /* FUN_1801d8630: E.z + R */
        }
        if (mi == 3) { if (fabs(si.o.c0) > fabs(si.o.v)) { lk->nblock++; return 0; } tri = 1; memcpy(ti, c3_lk_tt(&si, 0), sizeof ti); }
        else if (mi == 4) { nli = 1; memcpy(ti, xyz, sizeof ti); }
        if (vin) { memcpy(ti, xyz, sizeof ti); ti[2] += c3_lc_r(Li.C, Li.top); lk->nvert++; }
    } else if (ex) {
        /* the retract between passes (FUN_1801a1d70 -> FUN_1801d69f0 x1 l.112-215 for Raster: FUN_1801a1240 runs only with a horizontal lead radius
           +0x11f8 / +0x11f0 > 0, hk l.11981-12051): the exit lead FUN_1801dab60 at the previous pass's end, then the approach lead FUN_1801db250 at the
           next pass's start - the lead connects of the final exit / first approach, with their collision handling (c3_lc_lead; a rise keeps SAFE,
           N13-29) - then FUN_1801d62e0 and FUN_1801d7210 (x1 l.375-467): the height h of FUN_1801990c0 (c3_lk_pathz) between the two lead points */
        if (!lk->have) return 0;
        int ro = 1, ri = 1;
        if (lk->rout > 0) {
            if (!c3_lk_lead(lk->end, lk->dir, lk->rout, 0, &Lo)) return 0;
            ro = c3_lc_lead_r(lk, lk->end, &Lo, 0);
            memcpy(to, Lo.top, sizeof to);
        } else memcpy(to, lk->end, sizeof to);
        if (lk->rin > 0) {
            ri = c3_lc_lead_r(lk, xyz, &Li, 1);
            memcpy(ti, Li.top, sizeof ti);
        } else memcpy(ti, xyz, sizeof ti);
        if (!ro || !ri) { lk->nblock++; return 0; }                           /* an arc refinement that rises: NOT DECODED (SAFE, N13-29) */
        if (ro == 2 || ri == 2) {                                             /* a top that rises: the attempts (section 2) */
            int r = c3_lk_attempts(lk, xyz, m, ro == 2 ? &Lo : NULL, ri == 2 ? &Li : NULL, &vout, &vin, &so, &si, &tro, &tri);
            if (r <= 0) { lk->nblock++; return 0; }
            if (tro && (fabs(so.o.c0) > fabs(so.o.v) || !c3_lk_cut_prev(lk, b, so.o.v, 0))) { lk->nblock++; return 0; }
            if (tri && fabs(si.o.c0) > fabs(si.o.v)) { lk->nblock++; return 0; }
            if (vout) { memcpy(to, lk->end, sizeof to); to[2] += c3_lc_r(Lo.C, Lo.top); lk->nvert++; }   /* FUN_1801d8630: E.z + R */
            if (vin) { memcpy(ti, xyz, sizeof ti); ti[2] += c3_lc_r(Li.C, Li.top); lk->nvert++; }
            if (tro) memcpy(to, c3_lk_tt(&so, 1), sizeof to);
            if (tri) memcpy(ti, c3_lk_tt(&si, 0), sizeof ti);
        }
    } else if (lk->rin > 0) {
        /* the first approach (FUN_1801db250): through the decoded collision handling (c3_lc_lead); a top that rises: c3_lk_one */
        int r = c3_lc_lead_r(lk, xyz, &Li, 1);
        if (!r) { lk->nblock++; return 0; }
        if (r == 2) {
            r = c3_lk_one(lk, xyz, m, &Li, 0, &si);
            if (!r || (r == 3 && fabs(si.o.c0) > fabs(si.o.v))) { lk->nblock++; return 0; }
            if (r == 3) { tri = 1; memcpy(ti, c3_lk_tt(&si, 0), sizeof ti); }
            else { vin = 1; memcpy(ti, xyz, sizeof ti); ti[2] += c3_lc_r(Li.C, Li.top); lk->nvert++; }   /* FUN_1801d8630: S.z + R */
        } else memcpy(ti, Li.top, sizeof ti);
    } else memcpy(ti, xyz, sizeof ti);
    if (ex) {
        double za = to[2] + lk->off, zb = ti[2] + lk->off;
        double A[3] = { to[0], to[1], za }, B[3] = { ti[0], ti[1], zb };
        h = c3_lk_pathz(lk, A, B);
        if (tro) { if (!c3_lk_trim_out(lk, b, &so, lk->rout, feed)) return 0; }   /* (checked above: not reached) */
        else if (lk->rout > 0 && !vout && !nlo) {                                /* the lead-out arc: from E (radius dir sin b - z cos b) to the top (radius dir) */
            double u[3] = { Lo.dir[0] * sin(Lo.a), Lo.dir[1] * sin(Lo.a), -cos(Lo.a) }, v[3] = { Lo.dir[0] * cos(Lo.a), Lo.dir[1] * cos(Lo.a), sin(Lo.a) };
            c3_lk_arc(lk, b, Lo.C, u, v, lk->rout, M_PI / 2 - Lo.a, to, feed);
        }
        if (vout) mv(b, 0, to[0], to[1], to[2], feed);                          /* the vertical lead (FUN_1801d8630): straight up from E */
        mv(b, 0, to[0], to[1], za, feed);
        mv(b, 1, to[0], to[1], h, 0);
    }
    mv(b, 1, ti[0], ti[1], h, 0);
    mv(b, 1, ti[0], ti[1], ti[2] + lk->off, 0);
    mv(b, 0, ti[0], ti[1], ti[2], plunge);
    if (tri) c3_lk_trim_in(lk, b, &si, xyz, m, lk->rin, plunge);              /* the fitted arc, FUN_1801a47b0's arcs; the pass from P */
    else if (vin) mv(b, 0, xyz[0], xyz[1], xyz[2], plunge);                      /* the vertical lead (FUN_1801d8630): straight down to S */
    else if (lk->rin > 0 && !nli) {                                               /* the lead-in arc: from the top (radius -dir) to S (radius -(dir sin a + z cos a)) */
        double u[3] = { -Li.dir[0], -Li.dir[1], 0 }, v[3] = { 0, 0, -1 };
        c3_lk_arc(lk, b, Li.C, u, v, lk->rin, M_PI / 2 - Li.a, xyz, plunge);
    }
    return 1;
}
/* the final exit after the last pass (lead-out, offset, rapid to LinkZClearance); 1 = emitted */
static int c3_link_end(C3Link *lk, MB *b, double feed) {
    if (!lk->have) return 0;
    C3Lead Lo; double to[3]; int vout = 0, tro = 0, nlo = 0; HlSide so;
    if (lk->tstyle == 2) {                                                    /* the skip call (c3_lk_s2), its second call without the attempts */
        if (lk->rout > 0 && !c3_lk_lead(lk->end, lk->dir, lk->rout, 0, &Lo)) return 0;
        int mo = c3_lk_s2(lk, lk->pp, lk->ppn, 1, lk->rout, &so);
        if (!mo || (mo == 3 && (fabs(so.o.c0) > fabs(so.o.v) || !c3_lk_cut_prev(lk, b, so.o.v, 0)))) { lk->nblock++; return 0; }
        if (mo == 3) { tro = 1; memcpy(to, c3_lk_tt(&so, 1), sizeof to); }
        else if (mo == 4 || lk->rout <= 0) { nlo = 1; memcpy(to, lk->end, sizeof to); }
        else if (c3_lc_lead_r(lk, lk->end, &Lo, 0) == 2) { vout = 1; memcpy(to, lk->end, sizeof to); to[2] += c3_lc_r(Lo.C, Lo.top); lk->nvert++; }
        else memcpy(to, Lo.top, sizeof to);
    } else if (lk->rout > 0) {
        if (!c3_lk_lead(lk->end, lk->dir, lk->rout, 0, &Lo)) return 0;
        int r = c3_lc_lead_r(lk, lk->end, &Lo, 0);                            /* FUN_1801dab60's collision handling (c3_lc_lead) */
        if (!r) { lk->nblock++; return 0; }
        if (r == 2) {                                                         /* the top rises: the attempts, else the vertical lead (c3_lk_one) */
            r = c3_lk_one(lk, lk->pp, lk->ppn, &Lo, 1, &so);
            if (!r || (r == 3 && (fabs(so.o.c0) > fabs(so.o.v) || !c3_lk_cut_prev(lk, b, so.o.v, 0)))) { lk->nblock++; return 0; }
            if (r == 3) { tro = 1; memcpy(to, c3_lk_tt(&so, 1), sizeof to); }
            else { vout = 1; memcpy(to, lk->end, sizeof to); to[2] += c3_lc_r(Lo.C, Lo.top); lk->nvert++; }   /* FUN_1801d8630: E.z + R */
        } else memcpy(to, Lo.top, sizeof to);
    } else memcpy(to, lk->end, sizeof to);
    if (!(to[2] + lk->off < lk->clr)) return 0;
    if (tro) { if (!c3_lk_trim_out(lk, b, &so, lk->rout, feed)) return 0; }   /* FUN_180197b80 hk l.5546-5559: the trimmed pass, FUN_1801a47b0, the connect */
    else if (vout) mv(b, 0, to[0], to[1], to[2], feed);                       /* the vertical lead: straight up from E */
    else if (lk->rout > 0 && !nlo) {
        double u[3] = { Lo.dir[0] * sin(Lo.a), Lo.dir[1] * sin(Lo.a), -cos(Lo.a) }, v[3] = { Lo.dir[0] * cos(Lo.a), Lo.dir[1] * cos(Lo.a), sin(Lo.a) };
        c3_lk_arc(lk, b, Lo.C, u, v, lk->rout, M_PI / 2 - Lo.a, to, feed);
    }
    mv(b, 0, to[0], to[1], to[2] + lk->off, feed);
    mv(b, 1, to[0], to[1], lk->clr, 0);
    return 1;
}
/* one pass as the finishing styles emit it: the link (the stay-down link above when e->sd is set and it applies; else the retract link above when
   e->lk is set and it applies; else the SAFE link: up to the feed plane, across, plunge - ours, as before), then the pass at the feed */
typedef struct { MB *b; double fp, plunge, feed; int *down; C3StayDown *sd; C3Link *lk; int key; } C3Emit;
static void c3_emit_run(const double *xyz0, int m, void *ctx) {
    C3Emit *e = ctx; MB *b = e->b; const double *xyz = xyz0; double *xt = NULL;
    int sdr = *e->down && e->sd ? c3_staydown(e->sd, b, xyz, m, e->key, e->feed) : 0, done = sdr == 1;
    if (!done && e->lk) {
        /* a retract (link kind 2) when the XY gap is >= LinkMaxStayOnSurface or a stay-down link's rise ends in FUN_1801a1d70 (c3_staydown 2); else a
           stay-down link that is NOT DECODED (SAFE) */
        int kind2 = !*e->down || !e->lk->have || !(hypot(xyz[0] - e->lk->end[0], xyz[1] - e->lk->end[1]) < e->lk->maxstay) || sdr == 2;
        if (kind2 && c3_link(e->lk, b, xyz, m, *e->down, e->feed, e->plunge)) { done = 1; *e->down = 1; e->lk->nret++; }
        else { e->lk->nsafe++; if (getenv("MCAM_LK_DEBUG")) fprintf(stderr, "lk SAFE link to (%.17g %.17g %.17g) kind2 %d\n", xyz[0], xyz[1], xyz[2], kind2); }
    }
    if (!done) {
        if (*e->down) { V3 l = lastp(b); mv(b, 1, l.x, l.y, e->fp, 0); }
        mv(b, 1, xyz[0], xyz[1], e->fp, 0); mv(b, 0, xyz[0], xyz[1], xyz[2], e->plunge); *e->down = 1;
    }
    if (done && e->lk && e->lk->tin) {                                         /* FUN_1801a44a0 (param_5 = 1): the pass from P, the 3D length tinv in */
        double P[3], s = 0.0; int seg; hl_at3(xyz0, m, e->lk->tinv, P, &seg);
        xt = malloc(sizeof(double) * 3 * (size_t)(m + 1)); memcpy(xt, P, sizeof P); int n = 1;
        for (int q = 1; q < m; q++) {
            s += sqrt((xyz0[3*q] - xyz0[3*q-3]) * (xyz0[3*q] - xyz0[3*q-3]) + (xyz0[3*q+1] - xyz0[3*q-2]) * (xyz0[3*q+1] - xyz0[3*q-2]) + (xyz0[3*q+2] - xyz0[3*q-1]) * (xyz0[3*q+2] - xyz0[3*q-1]));
            if (s > e->lk->tinv) { memcpy(xt + 3 * n, xyz0 + 3 * q, sizeof(double) * 3); n++; }
        }
        e->lk->tin = 0; xyz = xt; m = n;
        { V3 l = lastp(b); if (l.x != P[0] || l.y != P[1] || l.z != P[2]) mv(b, 0, P[0], P[1], P[2], e->feed); }
    }
    for (int q = 1; q < m; q++) mv(b, 0, xyz[3 * q], xyz[3 * q + 1], xyz[3 * q + 2], e->feed);
    if (e->sd && m >= 2) {                                                      /* the end and its tangent (FUN_18027ad40 on the pass) for the next link */
        const double *pe = xyz + 3 * (m - 1), *pp = xyz + 3 * (m - 2);
        double d[3] = { pe[0] - pp[0], pe[1] - pp[1], pe[2] - pp[2] }, n = sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
        if (n > 0) { for (int i = 0; i < 3; i++) { e->sd->end[i] = pe[i]; e->sd->dir[i] = d[i] / n; e->sd->dir0[i] = d[i]; } e->sd->have = 1; e->sd->key = e->key; } else e->sd->have = 0;
    } else if (e->sd) e->sd->have = 0;
    if (e->lk) {                                                                /* the end and its unit 3D tangent (FUN_18027ad40) for the next link / the final exit */
        e->lk->have = 0;
        if (e->lk->ppcap < m) { e->lk->ppcap = m; e->lk->pp = realloc(e->lk->pp, sizeof(double) * 3 * (size_t)m); }   /* the pass (the exit lead's FUN_1801dbf80) */
        memcpy(e->lk->pp, xyz, sizeof(double) * 3 * (size_t)m); e->lk->ppn = m;
        if (m >= 2) {
            const double *pe = xyz + 3 * (m - 1), *pp = xyz + 3 * (m - 2);
            double d[3] = { pe[0] - pp[0], pe[1] - pp[1], pe[2] - pp[2] }, n = sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
            if (n > 0) { for (int i = 0; i < 3; i++) { e->lk->end[i] = pe[i]; e->lk->dir[i] = d[i] / n; } e->lk->have = 1; }
        }
    }
    free(xt);
}
