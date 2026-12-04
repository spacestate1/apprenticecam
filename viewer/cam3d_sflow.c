/* cam3d_sflow.c - classic Surface Finish Flowline (op 14 = 0xe; mcmsurf msurf_flow). Included by cam2d.c after cam3d_srough.c (sr_record,
 * sr_d / sr_b / sr_s, the height field). The decode is formats/surf_flowline.md (cited "fl N"; l.N = decomp/mcmsurf_all.c).
 *
 * Mastercam's path for "Single row only" off (record 0x1350 = 0, FUN_18004fca0 l.52338): msurf_flow -> FUN_1800666b0 -> FUN_180066740
 * (CFlowToolPath, FLOWUTL2.cpp; fl 4):
 *   per surface, make_raw_flowlines (mccore 0x18058bf80, plm_raw_flowlines) gives the u knot spans with their division counts (the
 *   scallop stepover on the tool-centre offset, FUN_18059c680) and the own v list (0.9 x the chord tolerance, fl 3);
 *   the rows (fl 4.3): every u span becomes a zone of step span / count; the zones are carried to every connected surface
 *   (FUN_18005bda0) and each surface takes at each u the rows of the covering zone with the smallest step (FUN_1800588b0 / FUN_180058bc0);
 *   FUN_18003cd50 (fl 5): the lines at the row values (increasing when +0x84 == 1), each walking the own v list (increasing when
 *   +0x82 == 1), a kind 10 surface's lines cut at the trim loops (entry hit, the v values between, exit hit; the first / last line
 *   1e-6 inside); the tool point C = P + s (r + stock) N, tip = C - r Z (comp to tip);
 *   the join FUN_180064f90 (fl 6): the lines of one band row chained end to start where the 3D gap is under the edge tolerance
 *   (FUN_180047e00), the rest broken (-1);
 *   stage 2 FUN_180076030 (fl 7): rows in file order, zigzag by the nearest-end rule; links FUN_180140d80: XY gap over the max short gap
 *   -> retract / approach, else the short-gap type 1 link A -> (A.xy, max z) -> (B.xy, max z) -> B (FUN_180136160(1, ..)).
 * The surface topology (boundaries, connections, the orientation flood, the processing order, the bands and the edge map) is
 * cam3d_sflow_topo.inc (decoded, fl I; its own "ours" there).
 * Ours (labelled, formats/surf_flowline.md 9; PENDING in formats/user_decisions.md FL-2 / FL-3): the gouge check (FUN_18003c9d0 ->
 * FUN_180078180: the upper envelope of the line and the vertical slices of the offset triangles, fl J) is the height field of
 * cam3d_srough.c at the line points; the trim hit search is a plain segment / loop-edge intersection; the join's insertion positions are
 * simplified (fl 6). */

#include "mcpartline.h"

typedef struct { double *p; int n, cap; } SfPts;   /* x y z per point */
static void sfp_add(SfPts *l, const double *q) { if (l->n == l->cap) { l->cap = l->cap ? l->cap * 2 : 256; l->p = realloc(l->p, sizeof(double) * 3 * l->cap); } memcpy(l->p + 3 * l->n++, q, 3 * sizeof(double)); }
typedef struct { SfPts *pc; int n, cap; } SfPieces;
static SfPts *sfpc_new(SfPieces *s) { if (s->n == s->cap) { s->cap = s->cap ? s->cap * 2 : 64; s->pc = realloc(s->pc, sizeof(SfPts) * s->cap); } memset(&s->pc[s->n], 0, sizeof(SfPts)); return &s->pc[s->n++]; }

/* rk: the row parameter (0 u, 1 v) = 1 - the cut direction +0x80 (dir 1: lines along v at u rows); v / nv: the own list of the other (walk)
   parameter; ulo / uhi: the row parameter's extent; sp: its spans and counts */
struct SftLoop_; struct SftConn_;
typedef struct SfLine_ SfLine;
typedef struct {
    const Surf *s; double *v; int nv; PlFlowSpans sp; int sgn; double *tuv; int *ttb; int tnl; double ulo, uhi; int rk;
    int dir, s82, s84;                          /* CFlowSurf +0x80 / +0x82 / +0x84 */
    struct SftLoop *L; int nl;                  /* +0x58 boundaries */
    struct SftConn *C; int nc, cc;              /* the connections of all its boundaries */
    struct SftZone *Z; int nz, cz;              /* +0x140 zones (own and banded) */
    struct SftRow *rw; int nrw;                 /* +0x190 the chosen rows */
    SfLine *ln; int nln;                        /* its lines (FUN_18003cd50) */
} SfSurf;

/* the tool tip at (u, v) of a surface (FUN_18003cd50 per sample, fl 5.2) */
static double sf_R;    /* the tool radius D / 2 (FUN_18003cd50's p1) */
static int sf_tipc;    /* comp to tip (record 0x1239: 1 Tip, 0 Center; l.340016) */
/* FUN_18003f070 (l.42620-42972; formats/surf_flowline.md M Q2): N parallel to the tool axis A (Top: z) with a flat R - r: the four
   neighbours at du / dv from 0.1 (R - r), their unit normals with a horizontal part summed; N = +-A tilted 2e-6 toward the mean
   horizontal direction (none usable: N unchanged). u0 u1 / v0 v1 = the first / last of the u and v lists */
static int sf_tilt(const McamFile *f, const Surf *s, double u, double v, const double D0[10][3], double *N, double fr, double u0, double u1, double v0, double v1) {
    double H[3] = { 0, 0, 0 }; int any = 0;
    for (int k = 0; k < 4; k++) {
        int iu = k < 2, sg = (k & 1) ? -1 : 1;
        const double *Sk = iu ? D0[1] : D0[2]; double lo = iu ? u0 : v0, hi = iu ? u1 : v1, x = iu ? u : v;
        if (sg > 0 ? !(x + 1e-6 < hi) : !(x - 1e-6 > lo)) continue;
        double ls = sqrt(Sk[0] * Sk[0] + Sk[1] * Sk[1] + Sk[2] * Sk[2]), d;
        if (ls > 1e-6) { d = fr / ls * (hi - lo); if (d < 1e-6) d = 1e-6; }
        else { double E[10][3]; if (plm_eval(f, s, 0, iu ? u + sg * 1e-6 : u, iu ? v : v + sg * 1e-6, E)) return -1;
            double m = sqrt((E[0][0] - D0[0][0]) * (E[0][0] - D0[0][0]) + (E[0][1] - D0[0][1]) * (E[0][1] - D0[0][1]) + (E[0][2] - D0[0][2]) * (E[0][2] - D0[0][2]));
            d = fr / fmax(m, 1e-6) * 1e-6; }
        if (d > hi - lo) d = 0.1 * (hi - lo);
        if (sg > 0 ? !(x + d < hi) : !(x - d > lo)) continue;
        double pu = iu ? u + sg * d : u, pv = iu ? v : v + sg * d, E[10][3], M[3];
        if (plm_eval(f, s, 1, pu, pv, E) || plm_unit_norm(f, s, E[1], E[2], pu, pv, M)) continue;
        if (hypot(M[0], M[1]) > 1e-6) { H[0] += M[0]; H[1] += M[1]; H[2] += M[2]; any = 1; }
    }
    if (!any || !(fabs(H[0]) > 1e-6 || fabs(H[1]) > 1e-6 || fabs(H[2]) > 1e-6)) return 0;
    double a = N[2] < 0 ? -1 : 1, hh = hypot(H[0], H[1]);   /* a = (A.N < 0) ? -A : A; unit(H) - (A.H) A */
    if (!(hh / sqrt(H[0] * H[0] + H[1] * H[1] + H[2] * H[2]) > 1e-6)) return 0;
    N[0] = 2e-6 * H[0] / hh; N[1] = 2e-6 * H[1] / hh; N[2] = sqrt(0.999999999996) * a;
    return 0;
}
/* FUN_18003cd50's sample (l.42174-42345): C = P + s (r + stock) N + s (R - r) unit(N - (N.A) A) (no stock in the flat term), Tip: C - r A */
static int sf_tip(const McamFile *f, const SfSurf *S, double u, double v, double rc, double stock, double *q) {
    double D[10][3], N[3];
    double r0 = S->ulo, r1 = S->uhi, w0 = S->v[0], w1 = S->v[S->nv];
    if (S->s->kind == 10) { r0 += 1e-6; r1 -= 1e-6; }
    if (S->rk) { double t = u; u = v; v = t; t = r0; r0 = w0; w0 = t; t = r1; r1 = w1; w1 = t; }   /* (row value, walk value) -> (u, v) */
    if (plm_eval(f, S->s, 1, u, v, D)) return -1;
    if (plm_unit_norm(f, S->s, D[1], D[2], u, v, N)) return -1;
    double fr = sf_R - rc;
    if (fr > 1e-6 && hypot(N[0], N[1]) <= 1e-6 && sf_tilt(f, S->s, u, v, D, N, 0.1 * fr, r0, r1, w0, w1)) return -1;
    double o = S->sgn * (rc + stock);
    q[0] = D[0][0] + o * N[0]; q[1] = D[0][1] + o * N[1]; q[2] = D[0][2] + o * N[2];
    double hn = hypot(N[0], N[1]);
    if (fr > 1e-6 && hn > 1e-6) { q[0] += S->sgn * fr * N[0] / hn; q[1] += S->sgn * fr * N[1] / hn; }
    if (sf_tipc) q[2] -= rc;
    return 0;
}

/* the v values where the line u = c crosses the trim loops (ours: segment / edge intersection standing in for hit_polygon) */
static int sf_hits(const SfSurf *S, double c, double *h, int max) {
    int n = 0;
    for (int l = 0; l < S->tnl; l++) {
        int a = S->ttb[2 * l], m = S->ttb[2 * l + 1];
        for (int k = 0; k < m; k++) {
            int i = a + k, j = i + 1;   /* plt loops: start .. start + count, the last point closing the loop */
            int a0 = S->rk, b0 = 1 - S->rk;   /* the row coordinate / the walk coordinate */
            double u0 = S->tuv[2 * i + a0], v0 = S->tuv[2 * i + b0], u1 = S->tuv[2 * j + a0], v1 = S->tuv[2 * j + b0];
            if ((u0 < c && u1 < c) || (u0 > c && u1 > c) || u0 == u1) continue;
            if ((u0 == c && u1 > c) || (u1 == c && u0 > c)) continue;   /* a vertex on the line: counted once (the lower edge) */
            double t = (c - u0) / (u1 - u0);
            if (n < max) h[n++] = v0 + t * (v1 - v0);
        }
    }
    for (int i = 1; i < n; i++) for (int k = i; k > 0 && h[k] < h[k - 1]; k--) { double t = h[k]; h[k] = h[k - 1]; h[k - 1] = t; }
    return n;
}

static void sf_piece(const McamFile *f, const SfSurf *S, double u, double va, double vb, int up, double rc, double stock, SfPieces *out, int *bad) {
    /* entry hit va, the own v values strictly between (+-1e-6), exit hit vb (fl 5.3); walked increasing when up */
    SfPts *P = sfpc_new(out); double q[3];
    double vv[2] = { va, vb };
    int nin = 0; for (int i = 0; i <= S->nv; i++) if (S->v[i] > va + 1e-6 && S->v[i] < vb - 1e-6) nin++;
    double *L = malloc(sizeof(double) * (nin + 2)); int k = 0; L[k++] = vv[0];
    for (int i = 0; i <= S->nv; i++) if (S->v[i] > va + 1e-6 && S->v[i] < vb - 1e-6) L[k++] = S->v[i];
    L[k++] = vv[1];
    for (int i = 0; i < k; i++) { double v = up ? L[i] : L[k - 1 - i]; if (sf_tip(f, S, u, v, rc, stock, q)) { *bad = 1; break; } sfp_add(P, q); }
    free(L);
}

#include "cam3d_sflow_topo.inc"
struct SfLine_ { int band, line, used; SfPieces pc; };
/* a line's first / last point (0 when it has none) */
static int sf_ends(const SfLine *l, double *f0, double *l0) {
    int a = -1, z = -1; for (int k = 0; k < l->pc.n; k++) if (l->pc.pc[k].n) { if (a < 0) a = k; z = k; }
    if (a < 0) return 0;
    if (f0) memcpy(f0, l->pc.pc[a].p, 3 * sizeof(double));
    if (l0) memcpy(l0, l->pc.pc[z].p + 3 * (l->pc.pc[z].n - 1), 3 * sizeof(double));
    return 1;
}
/* one flow.tmp line: the units' pieces in order; inside a unit the trim breaks (-1); between units none when the gap < E (the duplicate
   junction point collapses), else a break */
static void sf_emit(SfPieces *chains, SfLine **u, int n, double E) {
    SfPts *C = sfpc_new(chains);
    if (getenv("SFFLOW_DEBUG")) { fprintf(stderr, "emit"); for (int x = 0; x < n; x++) { double a[3], z[3]; if (sf_ends(u[x], a, z)) fprintf(stderr, " [b%d l%d (%.3f,%.3f)->(%.3f,%.3f)]", u[x]->band, u[x]->line, a[0], a[1], z[0], z[1]); } fprintf(stderr, "\n"); }
    for (int x = 0; x < n; x++) for (int k = 0; k < u[x]->pc.n; k++) { SfPts *P = &u[x]->pc.pc[k]; if (P->n < 1) continue;
        if (C->n) { const double *e = C->p + 3 * (C->n - 1);
            if (k > 0 || sft_d3(e, P->p) >= E) { double brk[3] = { NAN, NAN, NAN }; sfp_add(C, brk); } }
        for (int i = 0; i < P->n; i++) { const double *q = P->p + 3 * i;
            if (C->n && !isnan(C->p[3 * (C->n - 1)]) && fabs(C->p[3 * (C->n - 1)] - q[0]) < 1e-9 && fabs(C->p[3 * (C->n - 1) + 1] - q[1]) < 1e-9 && fabs(C->p[3 * (C->n - 1) + 2] - q[2]) < 1e-9) continue;
            double qq[3] = { q[0], q[1], q[2] }; sfp_add(C, qq); } }
}
static void sf_free_surfs(SfSurf *S, int ns) {
    for (int i = 0; i < ns; i++) { SfSurf *T = &S[i];
        free(T->v); free(T->tuv); free(T->ttb);
        for (int l = 0; l < T->nl; l++) free(T->L[l].v); free(T->L); free(T->C);
        for (int z = 0; z < T->nz; z++) free(T->Z[z].r); free(T->Z); free(T->rw);
        for (int x = 0; x < T->nln; x++) { for (int k = 0; k < T->ln[x].pc.n; k++) free(T->ln[x].pc.pc[k].p); free(T->ln[x].pc.pc); } free(T->ln); }
    free(S);
}

/* ---- the Flowline data dialog's display (formats/surf_flowline.md N; notes_arrows): FUN_180058390 writes per surface (list order) one
   block per boundary-pass file with FUN_18003cd50 in the G = 0 frame: flags[dir] = (+0x82 == the seed's), flags[1 - dir] = (+0x84 ==
   the seed's); s = ((F & 1) == dir); the u files (pass 0 / 1) walk 1 - s, the v files s; the line constants / samples = FUN_180040870's
   grid (max(15, eval grid) equal values); lines in increasing constant when flags[lc], walked increasing when flags[a]; kind 10: the end
   constants 1e-6 inside, cut by the trim loops; points = the tool centre P + sg (r + stock) N (+ the flat term; no tip comp), sg = the
   normal bit XOR rev (dw files). FUN_180037470: per block the first two lines (G < 2) or the last two (G >= 2), the arrows of the G
   table. Ours: the records' tol dedup is the arrow code's (dist > tol) only. */
typedef struct { int fsel, G; double *pts; int np, cp; double *ap; int *al; int na, ca; int plot; double *sg; int *sc, ns, cs; double *pp; int npp, cpp; } SfPrev;
static SfPrev *sf_prev;
static void sfv_pt(SfPrev *P, const double *q) { if (P->np == P->cp) { P->cp = P->cp ? 2 * P->cp : 1024; P->pts = realloc(P->pts, sizeof(double) * 3 * P->cp); } memcpy(P->pts + 3 * P->np++, q, 3 * sizeof(double)); }
static void sfv_arrow(SfPrev *P, const double *at, const double *d, int along) {
    if (P->na == P->ca) { P->ca = P->ca ? 2 * P->ca : 32; P->ap = realloc(P->ap, sizeof(double) * 6 * P->ca); P->al = realloc(P->al, sizeof(int) * P->ca); }
    double l = sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]), *o = P->ap + 6 * P->na;
    memcpy(o, at, 3 * sizeof(double)); for (int k = 0; k < 3; k++) o[3 + k] = l > 0 ? d[k] / l : 0;   /* FUN_18002dcd0: a zero vector stays 0 */
    P->al[P->na++] = along;
}
static int sf_preview_lines(const McamFile *f, SfSurf *S, int ns, int F, int G, double stock, double rc, SfPrev *P) {
    int up = (P->fsel & 1) == 0, rev = (P->fsel >> 1) & 1, g82 = (G & 1) ? -1 : 1, g84 = (G & 2) ? -1 : 1, tipc = sf_tipc;
    double tol = mc_systol.tol, nanp[3] = { NAN, NAN, NAN };
    sf_tipc = 0;                                                       /* FUN_1800448f0: comp_to_tip off */
    for (int i = 0; i < ns; i++) {
        SfSurf *T = &S[i]; int dir = T->dir < 0 ? 0 : T->dir, s = (F & 1) == dir, a = up ? 1 - s : s, lc = 1 - a, flags[2];
        flags[dir] = T->s82 == g82; flags[1 - dir] = T->s84 == g84;
        double *Lc = NULL, *Wl = NULL; int nl = 0, nw = 0;
        if (plm_flow_grid(f, T->s, lc, &Lc, &nl) || plm_flow_grid(f, T->s, a, &Wl, &nw)) { free(Lc); free(Wl); sf_tipc = tipc; return -1; }
        int sg0 = T->sgn, rk0 = T->rk; double *v0 = T->v; int nv0 = T->nv;
        T->sgn = ((T->s->rec[0x6e] & 4) != 0) ^ rev ? -1 : 1; T->rk = lc; T->v = Wl; T->nv = nw; T->ulo = Lc[0]; T->uhi = Lc[nl];
        /* the lines of this block, kept for the arrows */
        double **ln = calloc(nl + 1, sizeof(double *)); int *lnn = calloc(nl + 1, sizeof(int)), nln = 0, bad = 0;
        for (int x = 0; x <= nl; x++) {
            int k = flags[lc] ? x : nl - x; double c = Lc[k];
            if (T->s->kind == 10) { if (k == 0) c += 1e-6; if (k == nl) c -= 1e-6; }
            SfPieces pc = { 0 };
            if (T->s->kind != 10) sf_piece(f, T, c, Wl[0], Wl[nw], flags[a], rc, stock, &pc, &bad);
            else { double h[64]; int nh = sf_hits(T, c, h, 64);
                for (int q = 0; q < nh; q++) h[q] = fmin(fmax(h[q], Wl[0]), Wl[nw]);
                for (int q = 0; q + 1 < nh; q += 2) sf_piece(f, T, c, h[q], h[q + 1], 1, rc, stock, &pc, &bad);
                if (!flags[a]) { for (int q0 = 0, q1 = pc.n - 1; q0 < q1; q0++, q1--) { SfPts t = pc.pc[q0]; pc.pc[q0] = pc.pc[q1]; pc.pc[q1] = t; }
                    for (int q = 0; q < pc.n; q++) { SfPts *Q = &pc.pc[q]; for (int x2 = 0, y = Q->n - 1; x2 < y; x2++, y--) for (int m = 0; m < 3; m++) { double t = Q->p[3 * x2 + m]; Q->p[3 * x2 + m] = Q->p[3 * y + m]; Q->p[3 * y + m] = t; } } } }
            int tot = 0; for (int q = 0; q < pc.n; q++) tot += pc.pc[q].n;
            if (tot >= 2 && !bad) {   /* one polyline (the -1 records are ordinary points to the arrow code), points closer than tol dropped */
                double *L = malloc(sizeof(double) * 3 * tot); int m = 0;
                for (int q = 0; q < pc.n; q++) for (int j = 0; j < pc.pc[q].n; j++) { const double *pt = pc.pc[q].p + 3 * j;
                    if (m && sqrt((pt[0] - L[3 * m - 3]) * (pt[0] - L[3 * m - 3]) + (pt[1] - L[3 * m - 2]) * (pt[1] - L[3 * m - 2]) + (pt[2] - L[3 * m - 1]) * (pt[2] - L[3 * m - 1])) <= tol) continue;
                    memcpy(L + 3 * m++, pt, 3 * sizeof(double)); }
                if (m >= 2) { ln[nln] = L; lnn[nln++] = m; for (int j = 0; j < m; j++) sfv_pt(P, L + 3 * j); sfv_pt(P, nanp); } else free(L);
            }
            for (int q = 0; q < pc.n; q++) { free(pc.pc[q].p); }
            free(pc.pc);
            if (bad) break;
        }
        /* FUN_180037470's arrows: prev / cur = lines 1 / 2 (G < 2) or the last two (G >= 2) */
        if (nln >= 2) {
            const double *pv = P->G < 2 ? ln[0] : ln[nln - 2], *cu = P->G < 2 ? ln[1] : ln[nln - 1]; int n = P->G < 2 ? lnn[0] : lnn[nln - 2], m = P->G < 2 ? lnn[1] : lnn[nln - 1];
            double d1[3], d2[3]; const double *at;
            if (P->G == 0) { at = pv; for (int k = 0; k < 3; k++) { d1[k] = pv[3 + k] - pv[k]; d2[k] = cu[k] - at[k]; } }
            else if (P->G == 1) { at = pv + 3 * (n - 1); for (int k = 0; k < 3; k++) { d1[k] = pv[3 * (n - 2) + k] - at[k]; d2[k] = cu[3 * (m - 1) + k] - at[k]; } }
            else if (P->G == 2) { at = cu; for (int k = 0; k < 3; k++) { d1[k] = cu[3 + k] - cu[k]; d2[k] = pv[k] - at[k]; } }
            else { at = cu + 3 * (m - 1); for (int k = 0; k < 3; k++) { d1[k] = cu[3 * (m - 2) + k] - at[k]; d2[k] = pv[3 * (n - 1) + k] - at[k]; } }
            sfv_arrow(P, at, d1, 1); sfv_arrow(P, at, d2, 0);
        }
        /* (one line or none: Mastercam reads stale buffers - not reproduced, no arrows) */
        for (int x = 0; x < nln; x++) { free(ln[x]); }
        free(ln); free(lnn);
        T->sgn = sg0; T->rk = rk0; T->v = v0; T->nv = nv0; free(Lc); free(Wl);
        if (bad) { sf_tipc = tipc; return -1; }
    }
    sf_tipc = tipc;
    return 1;
}
/* FUN_180057d90 (l.59018-59130): per surface (last first), per boundary (last first), per edge (last first): colour 12
   (surface_motion_color) when the edge lies in a connection's range (FUN_180064ec0: s .. e, e .. s when reversed, cyclic), else 9
   (edge_motion_color); crate_line P0 -> P1 (stored only when longer than tol); a colour-9 point at the connection's start (edge k == s,
   end flag == rev) / end (k == e, end flag != rev) (FUN_180064e90). Ours: the boundary edges are our sft_loops polyline (FL-1) */
static int sf_in_conn(int k, const SftConn *c) {
    int a = c->rev ? c->e : c->s, b = c->rev ? c->s : c->e;
    return b < a ? (k >= a || k <= b) : (k >= a && k <= b);
}
static int gen_sfinish_flowline(const McamFile *f, CamOp *op, MB *b);
static int sf_plot_edges(SfSurf *S, int ns, SfPrev *P) {
    double tol = mc_systol.tol;
    for (int i = ns - 1; i >= 0; i--) for (int l = S[i].nl - 1; l >= 0; l--) {
        const SftLoop *L = &S[i].L[l];
        for (int k = L->n - 1; k >= 0; k--) {
            const double *a = L->v[k].P, *b = L->v[(k + 1) % L->n].P; int col = 9, cs = 0, ce = 0;
            for (int c = S[i].nc - 1; c >= 0; c--) { const SftConn *C = &S[i].C[c]; if (C->loop != l) continue;
                if (col == 9 && sf_in_conn(k, C)) col = 12;
                if (k == C->s && C->rev == 0) cs = 1; if (k == C->e && C->rev != 0) cs = 1;
                if (k == C->s && C->rev == 1) ce = 1; if (k == C->e && C->rev == 0) ce = 1; }
            if (sqrt((a[0] - b[0]) * (a[0] - b[0]) + (a[1] - b[1]) * (a[1] - b[1]) + (a[2] - b[2]) * (a[2] - b[2])) > tol) {
                if (P->ns == P->cs) { P->cs = P->cs ? 2 * P->cs : 256; P->sg = realloc(P->sg, sizeof(double) * 6 * P->cs); P->sc = realloc(P->sc, sizeof(int) * P->cs); }
                memcpy(P->sg + 6 * P->ns, a, 3 * sizeof(double)); memcpy(P->sg + 6 * P->ns + 3, b, 3 * sizeof(double)); P->sc[P->ns++] = col;
            }
            for (int e = 0; e < 2; e++) if (e ? ce : cs) {
                if (P->npp == P->cpp) { P->cpp = P->cpp ? 2 * P->cpp : 32; P->pp = realloc(P->pp, sizeof(double) * 3 * P->cpp); }
                memcpy(P->pp + 3 * P->npp++, e ? b : a, 3 * sizeof(double));
            }
        }
    }
    return 1;
}
int cam_sflow_plot_edges(const McamFile *f, CamOp *op, double **seg, int **col, double **pt, int *npt) {
    SfPrev P = { 0 }; P.plot = 1;
    sf_prev = &P; int ok = gen_sfinish_flowline(f, op, NULL); sf_prev = NULL;
    if (ok <= 0) { free(P.sg); free(P.sc); free(P.pp); *seg = NULL; *col = NULL; *pt = NULL; *npt = 0; return -1; }
    *seg = P.sg; *col = P.sc; *pt = P.pp; *npt = P.npp; return P.ns;
}
int cam_sflow_preview(const McamFile *f, CamOp *op, int fsel, int G, double **pts, double **ap, int **along, int *na) {
    SfPrev P = { fsel & 3, G & 3, NULL, 0, 0, NULL, NULL, 0, 0 };
    sf_prev = &P; int ok = gen_sfinish_flowline(f, op, NULL); sf_prev = NULL;
    if (ok <= 0) { free(P.pts); free(P.ap); free(P.al); *pts = NULL; *ap = NULL; *along = NULL; *na = 0; return -1; }
    *pts = P.pts; *ap = P.ap; *along = P.al; *na = P.na; return P.np;
}
static int gen_sfinish_flowline(const McamFile *f, CamOp *op, MB *b) {
    CamParams *p = &op->p; const char *nm = "Surface Finish Flowline";
    if (!cam_op_top(p)) { snprintf(op->error, sizeof op->error, "%s here needs the Top tool plane at the origin", nm); return 0; }
    uint32_t rn = 0; uint8_t *r = sr_record(f, p, &rn);
    if (!r || rn < 0x1400) { free(r); snprintf(op->error, sizeof op->error, "no %s record (Mastercam's default op 14 is missing)", nm); return 0; }
    double D = p->tool_dia > 0 ? p->tool_dia : sr_d(r, rn, 0x350), R = D * 0.5;
    double rc = fmin(fmax(p->tool_dia > 0 ? p->corner_r : sr_d(r, rn, 0x358), 0.0), R);
    int F = sr_s(r, rn, 0x1342), G = sr_s(r, rn, 0x1340), method = sr_s(r, rn, 0x1300), tr = (sr_s(r, rn, 0x12a0) % 100) % 10;
    const char *why = NULL;
    if (sr_b(r, rn, 0x1350)) why = "Single row only (the classic msurf_flow body, fl 2): NOT PORTED";
    else if (!(D > 0)) why = "no tool diameter";
    else if (sr_s(r, rn, 0x34c) != 0 && sr_s(r, rn, 0x34c) != 10 && sr_s(r, rn, 0x34c) != 11 && sr_s(r, rn, 0x34c) != 19)
        why = "a tool type other than flat / ball / bull (FUN_18059c680's slot mill type 0xe, the chamfer / dove / lollipop branches): NOT PORTED";
    else if (sr_b(r, rn, 0x1302)) why = "cut control by distance (make_raw_flowlines mode 1, FUN_18057e630): NOT PORTED";
    else if (sr_b(r, rn, 0x1310)) why = "stepover by distance (make_raw_flowlines mode 1, FUN_18057e630): NOT PORTED";
    else if ((F & 2) && sr_b(r, rn, 0x1328)) why = "Offset (record 0x1342 bit 1) with the gouge check: FUN_18007b660's DAT_1804e6614 NOT DECODED";
    else if (method != 0 && method != 1) why = "cutting method other than Zigzag / One way: NOT DECODED";
    /* record 0x1360 (count, page 1041 MCInt 1..32000) and 0x1368 (x 0.01) are read only when the flag 0x1362 is set: FUN_18012a310
       l.197488 DAT_1804e6377 = rec[0x1362] (exref 0x12fa), FUN_18003cd50 l.41596 / l.41609 and l.46475 gated on it (fl K 3) */
    else if (sr_b(r, rn, 0x1362)) why = "record 0x1362 set (the 0x1360 / 0x1368 subdivision, FUN_18003cd50 l.41596): NOT DECODED";
    else if (sr_b(r, rn, 0x12e8)) why = "depth limits (0x12e8): NOT DECODED for op 14";
    else if (tr != 1) why = "short-gap types other than Broken (type 1, FUN_180136160(1, ..)): NOT PORTED";
    else if (fabs(sr_d(r, rn, 0x1358)) > 1e-12) why = "a link extension (record 0x1358 via FUN_1801300f0): NOT DECODED";
    if (why) { snprintf(op->error, sizeof op->error, "%s: %s", nm, why); free(r); return 0; }
    double stock = sr_d(r, rn, 0x2e0), tol = sr_d(r, rn, 0x1240), scal = sr_d(r, rn, 0x1320), etol = sr_d(r, rn, 0x1348);
    int gouge = sr_b(r, rn, 0x1328) != 0;
    if (!(tol > 1e-10)) tol = g_nc_tol;
    double E = tol < etol ? etol : tol;                                 /* FUN_180047e00: the edge tolerance (fl 4.1) */
    double a60 = 0.9 * tol, a70 = 0.01 * a60, a78 = fmin(tol, 1e-4 * a60);
    double gap = sr_b(r, rn, 0x1288) ? sr_d(r, rn, 0x1298) * (scal < R ? 2.0 * sqrt((D - scal) * scal) : R) : sr_d(r, rn, 0x1290);   /* X = D / 2 kept when h >= D / 2 */
    /* correct_mill_type (decomp/mccore_tooladd.c l.8663-8685): D - tol <= 2 r -> ball (class 2, r := D / 2); r > tol -> bull (19, class 1);
       else flat (10, class 0) */
    int tcls = D - mc_systol.tol <= 2 * rc ? 2 : rc > mc_systol.tol ? 1 : 0;
    if (tcls == 2) rc = R;
    sf_R = R; sf_tipc = sr_b(r, rn, 0x1239) != 0;
    int rev = (F >> 1) & 1;                                             /* Offset: FUN_18003cd50's rev (asm 180054ca3 / 180054eed) */
    /* the % times s = 2 sqrt((D - h) h) (FUN_18007abe0 l.81150-81193); the % as stored (3.0) used as the factor [the oracle's row links] */
    double tlink = fmax(a78, fmin(gap, 10.0 * a60));
    /* the drive surfaces */
    CamRef own[CAM_REF_MAX]; const CamRef *Rf = op->ref; int nr = op->nref; char err[160] = "";
    if (nr == 0 && p->file_op_id > 0) { nr = cam_refs_from_tp(f, p->file_op_id, own, CAM_REF_MAX, err, sizeof err); Rf = own; }
    SfSurf *S = calloc(nr > 0 ? nr : 1, sizeof(SfSurf)); int ns = 0;
    for (int d = 0; d < nr && !why; d++) {
        int role = tp_ref_role(Rf[d].flags);
        if (role == TP_REF_CHECK) { why = "check surfaces (FUN_18007d780's check offsets): NOT PORTED"; break; }
        if (role != TP_REF_DRIVE) continue;
        if (Rf[d].cls != TP_ECLS_SURF || Rf[d].index < 0 || Rf[d].index >= f->nsurfs) { why = "a drive that is not a surface of the part (solid faces / meshes): NOT PORTED"; break; }
        SfSurf *T = &S[ns]; T->s = &f->surfs[Rf[d].index];
        if (!T->s->rec) { why = "a drive surface without a record"; break; }
        T->sgn = ((T->s->rec[0x6e] & 4) != 0) ^ rev ? -1 : 1;          /* (ent +0x6e bit 2) XOR reverse (Offset, record 0x1342 bit 1): FUN_18003cd50 l.41246 */
        if (T->s->kind == 10 && plm_trim_loops(f, T->s, &T->tuv, &T->ttb, &T->tnl)) { why = "a trimmed drive surface without trim loops"; break; }
        ns++;
    }
    if (!why && ns == 0) why = "no drive surfaces";
    if (why) { snprintf(op->error, sizeof op->error, "%s: %s", nm, why); goto fail; }
    /* ---- topology (cam3d_sflow_topo.inc; fl 4.1, appendix I): boundaries, connections, the orientation flood, the processing order */
    for (int i = 0; i < ns && !why; i++) { S[i].dir = -1; if (sft_loops(f, &S[i], E)) why = "a drive surface's boundary could not be evaluated"; }
    for (int i = 0; i < ns && !why; i++) for (int j = i + 1; j < ns; j++) sft_connect(S, i, j, E);
    for (int i = 0; i < ns && !why; i++) if (S[i].dir == -1) {   /* FUN_180062d00: the seeds in list order */
        S[i].dir = F & 1; S[i].s82 = (G & 1) ? -1 : 1; S[i].s84 = (G & 2) ? -1 : 1;
        int e = sft_flood(S, ns, i, 0);
        if (e) why = e == 1 ? "the surfaces' flow directions disagree (FUN_18005cb60 error 1, warning 0x1bc)" : e == 3 ? "a connection without its twin (FUN_18005cb60 error 3)" : "too many surfaces in the flood (FUN_18005cb60 error 4)";
    }
    for (int i = 0; i < ns && !why; i++) { S[i].rk = 1 - S[i].dir;
        for (int k = 0; k < S[i].nc; k++) if (sft_nonmono(&S[i].L[S[i].C[k].loop], &S[i].C[k], S[i].rk)) { why = "a shared edge that turns back in the row parameter (FUN_180055800's split): NOT PORTED"; break; } }
    if (why) { snprintf(op->error, sizeof op->error, "%s: %s", nm, why); goto fail; }
    if (sf_prev) { int ok = sf_prev->plot ? sf_plot_edges(S, ns, sf_prev) : sf_preview_lines(f, S, ns, F, G, stock, rc, sf_prev); sf_free_surfs(S, ns); free(r); return ok; }
    /* ---- the parameter lists per surface with its own direction (FUN_180058390 -> FUN_180040a90, fl 3) */
    for (int i = 0; i < ns && !why; i++) {
        SfSurf *T = &S[i]; int dir = T->dir;
        PlFlowIn in = { 1, R, rc - R < 0 ? 0 : rc - R, dir ? scal : 0.9 * tol, dir ? 0.9 * tol : scal, dir ? 2 : 0, dir ? 0 : 2, D, tcls == 2, tol,
                        tcls == 2 ? 11 : tcls == 1 ? 19 : 10, tcls, rc };
        in.p3 = rc; in.p4 = R - rc;                                    /* FUN_180040a90(.., p2 = r, p1 - p2 = R - r) (fl 3.1) */
        in.side = !(T->s->rec[0x6e] & 4) ^ rev;                        /* asm 180040b50..: !(bit 2), XOR the reverse argument (Offset: zb1 / zb3) */
        double *u = NULL; int nu = 0; const char *w = NULL;
        if (plm_raw_flowlines(f, T->s, &in, T->rk, &u, &nu, &T->sp, &w)) { why = w; break; }
        free(u);
        PlFlowIn in0 = in; in0.ustep = in0.vstep = 0.9 * tol; in0.umode = in0.vmode = 0;   /* the along-cut list: the mode-0 pass */
        if (plm_raw_flowlines(f, T->s, &in0, 1 - T->rk, &T->v, &T->nv, NULL, &w)) { why = w; break; }
        T->ulo = T->sp.blo; T->uhi = T->sp.bhi;
    }
    if (why) { snprintf(op->error, sizeof op->error, "%s: %s", nm, why); goto fail; }
    /* ---- zones and bands (FUN_180054120 phase 1, FUN_18005bda0, fl 4.3 / D / H): every knot span k of the row parameter a zone of step
       span / count[k] (clipped to the extent); each overlap with a connection's run a band of that zone's rows (lo, lo + step, .., hi;
       FUN_180059360, line numbers 1..), carried to every surface it reaches (each connection of a reached surface) by the edge map */
    {
        int nband = 0; unsigned char *vis = malloc(ns);
        for (int i = 0; i < ns; i++) for (int k = 0; k < S[i].sp.n; k++) {
            double lo0 = S[i].sp.lo[k], hi0 = S[i].sp.hi[k], st = S[i].sp.cnt[k] > 0 ? (hi0 - lo0) / S[i].sp.cnt[k] : hi0 - lo0;
            double lo = fmax(lo0, S[i].ulo), hi = fmin(hi0, S[i].uhi);
            if (!(hi > lo + 1e-6) || !(st > 1e-12)) continue;
            SftZone own = { lo, hi, st, -1, NULL, 0 };
            sft_zone_add(&S[i].Z, &S[i].nz, &S[i].cz, own);
            /* one band per zone, carried through every connection of the surface (one key family on every surface it reaches:
               the oracle's merged rows hold the same (A, B) on all six surfaces, fl L 3 - inferred, the per-connection numbering of
               FUN_18005bda0 is not settled) */
            int band = -1; memset(vis, 0, ns); vis[i] = 1;
            for (int ci = 0; ci < S[i].nc; ci++) {
                double clo, chi; sft_crange(&S[i], &S[i].C[ci], &clo, &chi);
                double a = fmax(lo, clo), bb = fmin(hi, chi);
                if (!(bb - a > 1e-6)) continue;
                int first = band < 0; if (first) band = nband++;
                SftZone z = { a, bb, st, band, NULL, 0 }; int cap = (int)((bb - a) / st) + 3; z.r = malloc(sizeof(SftRow) * cap);
                for (int j = 0; ; j++) { double x = a + j * st; if (x > bb - 1e-9 * fmax(1.0, fabs(bb))) break; if (z.nr < cap - 1) { int q = z.nr; z.r[q] = (SftRow){ x, band, q + 1 }; z.nr = q + 1; } }
                { int q = z.nr; z.r[q] = (SftRow){ bb, band, q + 1 }; z.nr = q + 1; }
                /* the propagation (a work list of (surface, connection, rows, divisions)) */
                typedef struct { int a, c; SftRow *r; int n; double nd; } Wk;
                Wk *W = malloc(sizeof(Wk) * 4 * (ns + 1) * (ns + 1)); int nw = 0, wcap = 4 * (ns + 1) * (ns + 1);
                { SftRow *cp = malloc(sizeof(SftRow) * z.nr); memcpy(cp, z.r, sizeof(SftRow) * z.nr); W[nw++] = (Wk){ i, ci, cp, z.nr, (bb - a) / st }; }
                if (first) sft_zone_add(&S[i].Z, &S[i].nz, &S[i].cz, z); else free(z.r);
                while (nw > 0) {
                    Wk w = W[--nw]; const SftConn *c = &S[w.a].C[w.c]; int B = c->nb;
                    if (vis[B]) { free(w.r); continue; }
                    SftRow *m = malloc(sizeof(SftRow) * w.n); int nm2 = 0;
                    for (int q = 0; q < w.n; q++) { double y; if (!sft_map(f, S, w.a, c, w.r[q].u, &y)) m[nm2++] = (SftRow){ y, w.r[q].band, w.r[q].line }; }
                    free(w.r);
                    if (nm2 < 2) { free(m); continue; }
                    for (int x = 1; x < nm2; x++) for (int y = x; y > 0 && m[y].u < m[y - 1].u; y--) { SftRow t = m[y]; m[y] = m[y - 1]; m[y - 1] = t; }   /* FUN_18005d1f0 re-sorts */
                    vis[B] = 1;
                    double lB = m[0].u, hB = m[nm2 - 1].u;
                    SftZone zb = { lB, hB, (hB - lB) / w.nd, band, m, nm2 };   /* step_B = (hi_B - lo_B) / divisions (l.62688) */
                    sft_zone_add(&S[B].Z, &S[B].nz, &S[B].cz, zb);
                    for (int c2 = 0; c2 < S[B].nc; c2++) { if (vis[S[B].C[c2].nb]) continue;
                        double l2, h2; sft_crange(&S[B], &S[B].C[c2], &l2, &h2);
                        int n3 = 0; for (int q = 0; q < nm2; q++) if (m[q].u >= l2 - 1e-6 && m[q].u <= h2 + 1e-6) n3++;
                        if (n3 < 2 || nw >= wcap) continue;
                        SftRow *r3 = malloc(sizeof(SftRow) * n3); int k3 = 0;
                        for (int q = 0; q < nm2; q++) if (m[q].u >= l2 - 1e-6 && m[q].u <= h2 + 1e-6) r3[k3++] = m[q];
                        double nd3 = zb.step > 1e-15 ? (r3[n3 - 1].u - r3[0].u) / zb.step : 1;
                        W[nw++] = (Wk){ B, c2, r3, n3, nd3 > 0.5 ? nd3 : 1 }; }
                }
                free(W);
            }
        }
        free(vis);
    }
    /* ---- the choice per surface (FUN_1800588b0 / FUN_180058bc0, fl D): at each stretch between zone ends the covering zone with the
       smallest step (smaller by more than 0.001; within 0.001 a banded zone beats an own one, then the lower band); its rows, the stretch
       ends added as keyless fillers when no row is within 1e-6 (FUN_1800597c0); then neighbours closer than min(0.001, 0.9 x the smallest
       step) thinned, the keyless one dropped first */
    for (int i = 0; i < ns; i++) {
        SfSurf *T = &S[i]; int nz = T->nz; if (!nz) continue;
        double *cut = malloc(sizeof(double) * 2 * nz); int nc = 0;
        for (int z = 0; z < nz; z++) { cut[nc++] = T->Z[z].lo; cut[nc++] = T->Z[z].hi; }
        for (int x = 1; x < nc; x++) for (int y = x; y > 0 && cut[y] < cut[y - 1]; y--) { double t = cut[y]; cut[y] = cut[y - 1]; cut[y - 1] = t; }
        double minst = 1e300; int cap = 64; T->rw = malloc(sizeof(SftRow) * cap); T->nrw = 0;
        for (int c = 0; c + 1 < nc; c++) {
            double a = cut[c], bb = cut[c + 1]; if (!(bb > a + 1e-9)) continue;
            int best = -1;
            for (int z = 0; z < nz; z++) { const SftZone *Zz = &T->Z[z]; if (!(Zz->lo <= a + 1e-9 && Zz->hi >= bb - 1e-9)) continue;
                if (best < 0) { best = z; continue; }
                const SftZone *Bz = &T->Z[best];
                if (Zz->step < Bz->step - 0.001) best = z;
                else if (fabs(Zz->step - Bz->step) <= 0.001 && ((Bz->band < 0 && Zz->band >= 0) || (Bz->band >= 0 && Zz->band >= 0 && Zz->band < Bz->band))) best = z; }
            if (best < 0) continue;
            const SftZone *Bz = &T->Z[best];
            if (bb - a < Bz->step / 10.0) continue;                      /* runs shorter than step / 10 dropped */
            if (Bz->step < minst) minst = Bz->step;
            int ha = 0, hb = 0;
            #define RW_ADD(X) do { if (T->nrw == cap) { cap *= 2; T->rw = realloc(T->rw, sizeof(SftRow) * cap); } T->rw[T->nrw++] = (X); } while (0)
            if (Bz->band < 0) { for (int j = 0; ; j++) { double x = Bz->lo + j * Bz->step; if (x > bb + 1e-6) break; if (x >= a - 1e-6) { RW_ADD(((SftRow){ x, -1, 0 })); if (fabs(x - a) < 1e-6) ha = 1; if (fabs(x - bb) < 1e-6) hb = 1; } } }
            else for (int q = 0; q < Bz->nr; q++) { double x = Bz->r[q].u; if (x >= a - 1e-6 && x <= bb + 1e-6) { RW_ADD(Bz->r[q]); if (fabs(x - a) < 1e-6) ha = 1; if (fabs(x - bb) < 1e-6) hb = 1; } }
            if (!ha) RW_ADD(((SftRow){ a, -1, 0 }));
            if (!hb) RW_ADD(((SftRow){ bb, -1, 0 }));
            #undef RW_ADD
        }
        free(cut);
        for (int x = 1; x < T->nrw; x++) for (int y = x; y > 0 && T->rw[y].u < T->rw[y - 1].u; y--) { SftRow t = T->rw[y]; T->rw[y] = T->rw[y - 1]; T->rw[y - 1] = t; }
        double dd = fmin(0.001, 0.9 * minst); int o = 0;
        for (int x = 0; x < T->nrw; x++) {
            if (o && T->rw[x].u - T->rw[o - 1].u < dd) { if (T->rw[o - 1].band < 0 && T->rw[x].band >= 0) T->rw[o - 1] = T->rw[x]; continue; }
            T->rw[o++] = T->rw[x]; }
        T->nrw = o;
    }
    int *ord = malloc(sizeof(int) * ns); sft_order(S, ns, ord);
    if (getenv("SFFLOW_DEBUG")) {   /* development aid (ours): the topology */
        for (int i = 0; i < ns; i++) { fprintf(stderr, "surf %d idn %d kind %d dir %d 82 %d 84 %d loops %d (cw %d n %d uv0 %.3f %.3f uv1 %.3f %.3f) rows %d:", i, (int)S[i].s->idn, S[i].s->kind, S[i].dir, S[i].s82, S[i].s84, S[i].nl, S[i].L[0].cw, S[i].L[0].n, S[i].L[0].v[0].uv[0], S[i].L[0].v[0].uv[1], S[i].L[0].v[1].uv[0], S[i].L[0].v[1].uv[1], S[i].nrw);
            for (int x = 0; x < S[i].nrw; x++) fprintf(stderr, " %.4f(%d,%d)", S[i].rw[x].u, S[i].rw[x].band, S[i].rw[x].line); fprintf(stderr, "\n");
            for (int k = 0; k < S[i].nc; k++) { const SftConn *c = &S[i].C[k]; fprintf(stderr, "   conn nb %d key %d s %d e %d rev %d 7a %d 7c %d 7e %d uv %.3f %.3f %.3f %.3f\n", c->nb, c->key, c->s, c->e, c->rev, c->c7a, c->c7c, c->c7e, c->uvb[0], c->uvb[1], c->uvb[2], c->uvb[3]); } }
        fprintf(stderr, "order:"); for (int i = 0; i < ns; i++) fprintf(stderr, " %d", ord[i]); fprintf(stderr, "\n"); }
    /* ---- the lines (FUN_18003cd50, fl 5): per surface its rows in order (increasing when +0x84 == 1), each walking the own list
       (increasing when +0x82 == 1); kind 10: the first / last row 1e-6 inside, the line cut at the trim loops */
    int bad = 0;
    for (int i = 0; i < ns && !bad; i++) {
        SfSurf *T = &S[i]; int up = T->s84 == 1, vup = T->s82 == 1;
        T->ln = calloc(T->nrw > 0 ? T->nrw : 1, sizeof(SfLine)); T->nln = 0;
        for (int x = 0; x < T->nrw && !bad; x++) {
            int rk = up ? x : T->nrw - 1 - x; double c = T->rw[rk].u;
            if (T->s->kind == 10) { if (rk == 0) c += 1e-6; if (rk == T->nrw - 1) c -= 1e-6; }
            SfLine *Ln = &T->ln[T->nln++]; Ln->band = T->rw[rk].band; Ln->line = T->rw[rk].line;
            if (T->s->kind != 10) { sf_piece(f, T, c, T->v[0], T->v[T->nv], vup, rc, stock, &Ln->pc, &bad); continue; }
            double h[64]; int nh = sf_hits(T, c, h, 64);
            for (int k = 0; k < nh; k++) h[k] = fmin(fmax(h[k], T->v[0]), T->v[T->nv]);   /* clip_uv_to_minmax */
            if (nh < 2) continue;
            int k0 = 0;
            if (nh & 1) { double vm = (h[0] + h[1]) * 0.5; int cr = 0; double hh[64]; int n2 = sf_hits(T, c, hh, 64);
                for (int k = 0; k < n2; k++) if (hh[k] > vm) cr++;
                if (!(cr & 1)) k0 = 1; }
            int npc = (nh - k0) / 2;
            for (int k = 0; k < npc; k++) sf_piece(f, T, c, h[k0 + 2 * k], h[k0 + 2 * k + 1], 1, rc, stock, &Ln->pc, &bad);
            if (!vup) { SfPieces *Q = &Ln->pc; for (int a = 0, z = Q->n - 1; a < z; a++, z--) { SfPts t = Q->pc[a]; Q->pc[a] = Q->pc[z]; Q->pc[z] = t; }
                for (int a = 0; a < Q->n; a++) { SfPts *P = &Q->pc[a]; for (int x2 = 0, y = P->n - 1; x2 < y; x2++, y--) for (int m = 0; m < 3; m++) { double t = P->p[3 * x2 + m]; P->p[3 * x2 + m] = P->p[3 * y + m]; P->p[3 * y + m] = t; } } }
        }
    }
    if (bad) { snprintf(op->error, sizeof op->error, "%s: surface evaluation failed", nm); free(ord); goto fail; }
    /* ---- gouge check (ours, FL-3, fl 8): the tip lifted onto the drive model's height field at the line points (offset r + stock - 2.01 tol) */
    C3Mesh M; SrHf H; int haveH = 0;
    if (gouge) {
        if (!c3_mesh_op(f, op, tol * 0.5, &M, err, sizeof err)) { snprintf(op->error, sizeof op->error, "%s", err); free(ord); goto fail; }
        double hcell = fmax(tol, R / 40.0);
        sr_hf_build(&M, hcell, R + hcell, &H); haveH = 1;
        for (int i = 0; i < ns; i++) for (int x = 0; x < S[i].nln; x++) for (int k = 0; k < S[i].ln[x].pc.n; k++) { SfPts *P = &S[i].ln[x].pc.pc[k];
            for (int q = 0; q < P->n; q++) { double z = sr_hf_tip(&H, P->p[3 * q], P->p[3 * q + 1], R - rc, rc, stock - 2.01 * tol) + (sf_tipc ? 0.0 : rc);   /* ours: flat R - r, corner r (FL-3) */
                if (z > P->p[3 * q + 2]) P->p[3 * q + 2] = z; } }
    }
    /* ---- the join and the file order (FUN_180064f90 + write_surfs_prior_to_band FUN_180067690, fl E 2 / H): the surfaces in processing
       order; a keyed line not yet written takes the unused lines of its band row (same band, line) on the other surfaces, each partner
       surface's unused lines before it written first (as they are), then the pieces chained end -> start within E (prepended when the
       partner's end meets the start), the rest broken (-1); keyless lines are written as they come */
    SfPieces chains = { 0 };
    for (int oi = 0; oi < ns; oi++) { SfSurf *K = &S[ord[oi]];
        for (int x = 0; x < K->nln; x++) { SfLine *l = &K->ln[x]; if (l->used) continue;
            SfLine *u[64]; int nu = 0; u[nu++] = l; l->used = 1;
            if (l->band >= 0) for (int og = 0; og < ns; og++) { SfSurf *Gs = &S[ord[og]]; if (Gs == K) continue;
                int y = -1; for (int q = 0; q < Gs->nln; q++) if (!Gs->ln[q].used && Gs->ln[q].band == l->band && Gs->ln[q].line == l->line) { y = q; break; }
                if (y < 0) continue;
                for (int q = 0; q < y; q++) if (!Gs->ln[q].used) { Gs->ln[q].used = 1; SfLine *one[1] = { &Gs->ln[q] }; sf_emit(&chains, one, 1, E); }
                Gs->ln[y].used = 1; if (nu < 64) u[nu++] = &Gs->ln[y]; }
            /* the chain order: start with the seed line; repeatedly append a unit whose first point is within E of the chain's last, or
               prepend one whose last point is within E of the chain's first; leftovers after it (breaks) */
            SfLine *o[64]; int no = 0, *tk = calloc(nu, sizeof(int)); o[no++] = u[0]; tk[0] = 1;
            for (int ch = 1; ch;) { ch = 0;
                for (int j = 1; j < nu; j++) { if (tk[j]) continue; double f0[3], l0[3], fj[3], lj[3];
                    if (!sf_ends(o[0], f0, NULL) || !sf_ends(o[no - 1], NULL, l0) || !sf_ends(u[j], fj, lj)) continue;
                    if (sft_d3(fj, l0) < E) { o[no++] = u[j]; tk[j] = 1; ch = 1; }
                    else if (sft_d3(lj, f0) < E) { memmove(o + 1, o, sizeof(SfLine *) * no); o[0] = u[j]; no++; tk[j] = 1; ch = 1; } } }
            for (int j = 1; j < nu; j++) if (!tk[j]) o[no++] = u[j];
            free(tk);
            sf_emit(&chains, o, no, E);
        } }
    free(ord);
    /* stage 2 (FUN_180076030, fl 7): chains in order; zigzag: reverse when the far end is nearer (|d2 - d1| > 2 a60) or, when about equal,
       when the previous chain was not reversed; one way: never */
    double clr = p->clearance, ret = p->retract_z, fpd = p->feed_plane > 0 ? p->feed_plane : 0;
    double feed = p->feed > 0 ? p->feed : 100, plunge = p->plunge_feed > 0 ? p->plunge_feed : feed;
    int started = 0, prevrev = 0; double L[3] = { 0, 0, 0 };
    for (int ci = 0; ci < chains.n; ci++) {
        SfPts *C = &chains.pc[ci]; int n = C->n;
        while (n > 0 && isnan(C->p[3 * (n - 1)])) n--;
        if (n < 1) continue;
        int rev = 0;
        if (started && method == 0) {
            const double *s0 = C->p, *e0 = C->p + 3 * (n - 1);
            double d1 = sqrt((L[0] - s0[0]) * (L[0] - s0[0]) + (L[1] - s0[1]) * (L[1] - s0[1]) + (L[2] - s0[2]) * (L[2] - s0[2]));
            double d2 = sqrt((L[0] - e0[0]) * (L[0] - e0[0]) + (L[1] - e0[1]) * (L[1] - e0[1]) + (L[2] - e0[2]) * (L[2] - e0[2]));
            rev = fabs(d2 - d1) <= 2 * a60 ? !prevrev : d2 < d1;
        }
        prevrev = rev;
        int first = 1, brk = 0;
        for (int ii = 0; ii < n; ii++) {
            const double *q = C->p + 3 * (rev ? n - 1 - ii : ii);
            if (isnan(q[0])) { brk = 1; continue; }
            if (!started) { if (clr > q[2] + fpd) mv(b, 1, q[0], q[1], clr, 0); mv(b, 1, q[0], q[1], q[2] + fpd, 0); mv(b, 0, q[0], q[1], q[2], plunge); started = 1; first = 0; brk = 0; }
            else if (first || brk) {
                double g = hypot(q[0] - L[0], q[1] - L[1]);
                if (first ? g > gap : g > tlink) {
                    if (g > gap) {   /* FUN_180140d80 long gap: FUN_180142de0 retract + FUN_180142330 approach (as blend_gap_planes; fl 7.3) */
                        double up = fmax(ret, L[2] + fpd);
                        mv(b, 1, L[0], L[1], L[2] + fpd, 0); if (up > L[2] + fpd + 1e-9) mv(b, 1, L[0], L[1], up, 0);
                        mv(b, 1, q[0], q[1], fmax(up, q[2] + fpd), 0); mv(b, 1, q[0], q[1], q[2] + fpd, 0); mv(b, 0, q[0], q[1], q[2], plunge);
                    } else { double zm = fmax(L[2], q[2]);   /* short-gap type 1 (FUN_180136160(1, ..)): up, over at the higher z, down */
                        if (zm - L[2] > tol) mv(b, 0, L[0], L[1], zm, feed);
                        mv(b, 0, q[0], q[1], zm, feed);
                        if (zm - q[2] > tol) mv(b, 0, q[0], q[1], q[2], feed); }
                } else if (first) { double zm = fmax(L[2], q[2]);   /* a chain start within the max short gap: the type 1 link (FUN_180140d80 -> FUN_180136160(1, ..)) */
                    if (zm - L[2] > tol) mv(b, 0, L[0], L[1], zm, feed);
                    mv(b, 0, q[0], q[1], zm, feed);
                    if (zm - q[2] > tol) mv(b, 0, q[0], q[1], q[2], feed);
                } else if (sqrt(g * g + (q[2] - L[2]) * (q[2] - L[2])) > a70) mv(b, 0, q[0], q[1], q[2], feed);
                first = 0; brk = 0;
            } else if (sqrt((q[0] - L[0]) * (q[0] - L[0]) + (q[1] - L[1]) * (q[1] - L[1]) + (q[2] - L[2]) * (q[2] - L[2])) > a70) mv(b, 0, q[0], q[1], q[2], feed);
            else continue;
            L[0] = q[0]; L[1] = q[1]; L[2] = q[2];
        }
    }
    for (int ci = 0; ci < chains.n; ci++) free(chains.pc[ci].p); free(chains.pc);
    if (haveH) { free(H.z); c3_mesh_free(&M); }
    if (started) { mv(b, 1, L[0], L[1], L[2] + fpd, 0); if (clr > L[2] + fpd) mv(b, 1, L[0], L[1], clr, 0); }   /* FUN_180140820 */
    sf_free_surfs(S, ns); free(r);
    if (!started) { snprintf(op->error, sizeof op->error, "%s: nothing to cut", nm); return 0; }
    return 1;
fail:
    sf_free_surfs(S, ns); free(r);
    return 0;
}
