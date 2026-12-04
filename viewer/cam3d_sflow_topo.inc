/* cam3d_sflow_topo.inc - the Flowline engine's surface topology (CFlowToolPath, FLOWUTL2.cpp), included by cam3d_sflow.c.
 * Decode: formats/surf_flowline.md 4 / appendix I (notes_conn: FUN_180063620 boundaries, FUN_180056ef0 connections, FUN_180053540 the
 * connection fields, FUN_18005cb60 the orientation flood, FUN_180067260 / FUN_1800674d0 the processing order), appendix D / H (zones,
 * bands FUN_18005bda0, the choice FUN_1800588b0, the row keys FUN_180059ba0 / FUN_18005d1f0, the edge map FUN_180061f10 / FUN_1800627a0).
 * Ours (labelled, FL-1 in formats/user_decisions.md): the boundary polylines are bisected to the chord test only (FUN_180062ec0's
 * curvature step and clamps NOT DECODED; the trim loops' check_edge / colinear merge not ported); a run's end edges that are only partly
 * shared are left out (FUN_1800550f0's split NOT DECODED) and the pair does not fail on them (warning 0x1c0); the runs of the two sides
 * are paired by 3D proximity; the edge map's last step is the foot of the perpendicular on the twin run (FUN_1800621d0's secant search
 * not ported); a connection that is not monotonic in the row parameter is refused (FUN_180055800's split not ported). */

typedef struct { double uv[2], P[3]; } SftV;
typedef struct SftLoop { SftV *v; int n, cap; int outer, cw; double bx[6]; } SftLoop;   /* closed: edge k = v[k] -> v[(k + 1) % n] */
typedef struct SftConn { int nb, nbl, loop, key, s, e, rev, c7a, c7c, c7e; double uvb[4]; } SftConn;   /* uvb = umin vmin umax vmax of the run */
typedef struct SftRow { double u; int band, line; } SftRow;
typedef struct SftZone { double lo, hi, step; int band; SftRow *r; int nr; } SftZone;

static void sftv_add(SftLoop *L, const SftV *q) { if (L->n == L->cap) { L->cap = L->cap ? 2 * L->cap : 64; L->v = realloc(L->v, sizeof(SftV) * L->cap); } L->v[L->n++] = *q; }
static int sft_pt(const McamFile *f, const Surf *s, double u, double v, SftV *q) {
    double D[10][3]; if (plm_eval(f, s, 0, u, v, D)) return -1;
    q->uv[0] = u; q->uv[1] = v; memcpy(q->P, D[0], sizeof q->P); return 0;
}
static double sft_d3(const double *a, const double *b) { return sqrt((a[0] - b[0]) * (a[0] - b[0]) + (a[1] - b[1]) * (a[1] - b[1]) + (a[2] - b[2]) * (a[2] - b[2])); }
/* the points of a uv segment a -> b (a excluded), bisected while the 3D chord midpoint is off the surface by more than lim */
static int sft_seg(const McamFile *f, const Surf *s, const SftV *a, const SftV *b, double lim, int depth, SftLoop *L) {
    SftV m; if (sft_pt(f, s, 0.5 * (a->uv[0] + b->uv[0]), 0.5 * (a->uv[1] + b->uv[1]), &m)) return -1;
    double c[3] = { 0.5 * (a->P[0] + b->P[0]), 0.5 * (a->P[1] + b->P[1]), 0.5 * (a->P[2] + b->P[2]) };
    if (depth > 0 && sft_d3(c, m.P) > lim) { if (sft_seg(f, s, a, &m, lim, depth - 1, L) || sft_seg(f, s, &m, b, lim, depth - 1, L)) return -1; }
    else sftv_add(L, b);
    return 0;
}
static void sft_box(SftLoop *L) {
    for (int k = 0; k < 3; k++) { L->bx[k] = 1e300; L->bx[k + 3] = -1e300; }
    for (int i = 0; i < L->n; i++) for (int k = 0; k < 3; k++) { if (L->v[i].P[k] < L->bx[k]) L->bx[k] = L->v[i].P[k]; if (L->v[i].P[k] > L->bx[k + 3]) L->bx[k + 3] = L->v[i].P[k]; }
}
/* FUN_18005ecc0: the signed turning-angle sum of the uv chords < -1e-6 -> clockwise */
static int sft_cw(const SftLoop *L) {
    double sum = 0;
    for (int i = 0; i < L->n; i++) {
        const double *a = L->v[i].uv, *b = L->v[(i + 1) % L->n].uv, *c = L->v[(i + 2) % L->n].uv;
        double x1 = b[0] - a[0], y1 = b[1] - a[1], x2 = c[0] - b[0], y2 = c[1] - b[1];
        if (hypot(x1, y1) < 1e-12 || hypot(x2, y2) < 1e-12) continue;
        sum += atan2(x1 * y2 - y1 * x2, x1 * x2 + y1 * y2);
    }
    return sum < -1e-6;
}
/* FUN_180063620 (fl I 1): untrimmed -> one outer loop (umin,vmin) -> (umax,vmin) -> (umax,vmax) -> (umin,vmax); kind 10 -> one loop per
   trim loop, the outer = the loop holding the smallest u (find_outer_bndno as plt's FUN_180586880) */
static int sft_loops(const McamFile *f, SfSurf *T, double E) {
    const Surf *s = T->s; const uint8_t *r = s->rec;
    if (s->kind != 10) {
        double u0, u1, v0, v1; memcpy(&u0, r + 0x70, 8); memcpy(&u1, r + 0x78, 8); memcpy(&v0, r + 0x80, 8); memcpy(&v1, r + 0x88, 8);   /* the surface box {umin, umax, vmin, vmax} (fl I 1.1) */
        double cu[5] = { u0, u1, u1, u0, u0 }, cv[5] = { v0, v0, v1, v1, v0 };
        T->L = calloc(1, sizeof(SftLoop)); T->nl = 1; SftLoop *L = T->L; L->outer = 1;
        SftV a; if (sft_pt(f, s, cu[0], cv[0], &a)) return -1; sftv_add(L, &a);
        for (int k = 0; k < 4; k++) for (int m = 1; m <= 8; m++) {   /* 8 equal steps per side, then the chord test (ours) */
            SftV b; if (sft_pt(f, s, cu[k] + (cu[k + 1] - cu[k]) * m / 8.0, cv[k] + (cv[k + 1] - cv[k]) * m / 8.0, &b)) return -1;
            if (sft_seg(f, s, &L->v[L->n - 1], &b, 1.05 * E, 8, L)) return -1;
        }
        L->n--;   /* the closing point = the first */
        L->cw = 0; sft_box(L);
        return 0;
    }
    if (T->tnl < 1) return -1;
    T->L = calloc(T->tnl, sizeof(SftLoop)); T->nl = T->tnl;
    int outer = 0; double umin = 1e300;
    for (int l = 0; l < T->tnl; l++) for (int k = 0; k <= T->ttb[2 * l + 1]; k++) { double u = T->tuv[2 * (T->ttb[2 * l] + k)]; if (u < umin) { umin = u; outer = l; } }
    for (int l = 0; l < T->tnl; l++) {
        SftLoop *L = &T->L[l]; int a0 = T->ttb[2 * l], m = T->ttb[2 * l + 1];
        SftV a; if (sft_pt(f, s, T->tuv[2 * a0], T->tuv[2 * a0 + 1], &a)) return -1; sftv_add(L, &a);
        for (int k = 1; k <= m; k++) { SftV b; if (sft_pt(f, s, T->tuv[2 * (a0 + k)], T->tuv[2 * (a0 + k) + 1], &b)) return -1;
            if (sft_seg(f, s, &L->v[L->n - 1], &b, 0.8 * E, 8, L)) return -1; }
        if (L->n > 1 && fabs(L->v[L->n - 1].uv[0] - L->v[0].uv[0]) < 1e-12 && fabs(L->v[L->n - 1].uv[1] - L->v[0].uv[1]) < 1e-12) L->n--;
        L->outer = l == outer; L->cw = sft_cw(L); sft_box(L);
    }
    return 0;
}
/* FUN_180064c90: an edge's tolerance - half its box diagonal when every side <= 2E (and >= 1e-8), else E */
static double sft_te(const SftV *a, const SftV *b, double E) {
    double d[3], m = 0; for (int k = 0; k < 3; k++) { d[k] = fabs(a->P[k] - b->P[k]); if (d[k] > m) m = d[k]; }
    double h = 0.5 * sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
    return m <= 2 * E && h >= 1e-8 ? h : E;
}
/* FUN_1800641e0's end test: X on segment a-b within t (projection in [-t, len + t], distance < t) */
static int sft_on(const double *X, const SftV *a, const SftV *b, double t) {
    double d[3] = { b->P[0] - a->P[0], b->P[1] - a->P[1], b->P[2] - a->P[2] }, L = sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
    if (L < 1e-15) return sft_d3(X, a->P) < t;
    double s = ((X[0] - a->P[0]) * d[0] + (X[1] - a->P[1]) * d[1] + (X[2] - a->P[2]) * d[2]) / L;
    if (s < -t || s > L + t) return 0;
    double q[3] = { a->P[0] + d[0] * s / L, a->P[1] + d[1] * s / L, a->P[2] + d[2] * s / L };
    return sft_d3(X, q) < t;
}
static int sft_cover(const SftLoop *A, int ea, const SftLoop *B, double E) {   /* both ends of A's edge ea on some edge of B */
    const SftV *a0 = &A->v[ea], *a1 = &A->v[(ea + 1) % A->n]; double ta = sft_te(a0, a1, E); int h0 = 0, h1 = 0;
    for (int k = 0; k < B->n && !(h0 && h1); k++) { const SftV *b0 = &B->v[k], *b1 = &B->v[(k + 1) % B->n]; double t = fmin(ta, sft_te(b0, b1, E));
        if (!h0 && sft_on(a0->P, b0, b1, t)) h0 = 1; if (!h1 && sft_on(a1->P, b0, b1, t)) h1 = 1; }
    return h0 && h1 && sft_d3(a0->P, a1->P) > 1e-12;
}
/* the maximal cyclic runs of covered edges: (start, end) pairs, ordered by their first edge from index 0 */
static int sft_runs(const unsigned char *cov, int n, int *rs, int *re, int max) {
    int all = 1; for (int i = 0; i < n; i++) if (!cov[i]) { all = 0; break; }
    if (all) { rs[0] = 0; re[0] = n - 1; return 1; }
    int nr = 0, st = 0; while (cov[st]) st++;   /* start just after an uncovered edge */
    for (int k = 1; k <= n && nr < max; k++) { int i = (st + k) % n;
        if (cov[i] && !cov[(i + n - 1) % n]) { int j = i; while (cov[(j + 1) % n]) j = (j + 1) % n; rs[nr] = i; re[nr] = j; nr++; } }
    for (int a = 1; a < nr; a++) for (int c = a; c > 0 && rs[c] < rs[c - 1]; c--) { int t = rs[c]; rs[c] = rs[c - 1]; rs[c - 1] = t; t = re[c]; re[c] = re[c - 1]; re[c - 1] = t; }
    return nr;
}
static void sft_conn_add(SfSurf *T, SftConn c) { if (T->nc == T->cc) { T->cc = T->cc ? 2 * T->cc : 8; T->C = realloc(T->C, sizeof(SftConn) * T->cc); } T->C[T->nc++] = c; }
/* FUN_180053540's fields of one side's run (fl I 2): walked s -> e (swapped and walked backwards when reversed) */
static void sft_fields(const SftLoop *L, SftConn *c) {
    int n = L->n; const double *us, *ue;
    if (!c->rev) { us = L->v[c->s].uv; ue = L->v[(c->e + 1) % n].uv; } else { us = L->v[(c->s + 1) % n].uv; ue = L->v[c->e].uv; }
    double du = ue[0] - us[0], dv = ue[1] - us[1];
    c->c7a = fabs(dv) <= fabs(du);
    double n0 = -du, n1 = dv; int fl = (L->cw ? 1 : 0) + (L->outer ? 0 : 1) + (c->rev ? 1 : 0);
    if (fl & 1) { n0 = -n0; n1 = -n1; }
    c->c7c = (c->c7a ? n0 : n1) > 0 ? 1 : -1;
    c->c7e = (c->c7a ? du : dv) < 0 ? -1 : 1;
    c->uvb[0] = c->uvb[1] = 1e300; c->uvb[2] = c->uvb[3] = -1e300;
    int a = c->rev ? c->e : c->s, b = c->rev ? c->s : c->e;   /* the run's edges in loop order a .. b */
    for (int k = a;; k = (k + 1) % n) { for (int m = 0; m < 2; m++) { const double *q = L->v[(k + m) % n].uv;
            if (q[0] < c->uvb[0]) c->uvb[0] = q[0]; if (q[1] < c->uvb[1]) c->uvb[1] = q[1]; if (q[0] > c->uvb[2]) c->uvb[2] = q[0]; if (q[1] > c->uvb[3]) c->uvb[3] = q[1]; }
        if (k == b) break; }
}
static int sft_boxov(const double *a, const double *b, double t) { for (int k = 0; k < 3; k++) if (a[k] > b[k + 3] + t || b[k] > a[k + 3] + t) return 0; return 1; }
/* FUN_180056ef0 for surfaces i < j (fl I 2) */
static void sft_connect(SfSurf *S, int i, int j, double E) {
    for (int bi = 0; bi < S[i].nl; bi++) for (int bj = 0; bj < S[j].nl; bj++) {
        SftLoop *A = &S[i].L[bi], *B = &S[j].L[bj];
        if (!sft_boxov(A->bx, B->bx, E)) continue;
        unsigned char *ca = calloc(A->n, 1), *cb = calloc(B->n, 1);
        for (int k = 0; k < A->n; k++) ca[k] = (unsigned char)sft_cover(A, k, B, E);
        for (int k = 0; k < B->n; k++) cb[k] = (unsigned char)sft_cover(B, k, A, E);
        int ras[64], rae[64], rbs[64], rbe[64], na = sft_runs(ca, A->n, ras, rae, 64), nb = sft_runs(cb, B->n, rbs, rbe, 64), key = 0;
        for (int x = 0; x < na; x++) {
            /* the twin run: the B run holding the edge nearest the A run's middle vertex */
            int len = (rae[x] - ras[x] + A->n) % A->n + 1, mid = (ras[x] + len / 2) % A->n; const double *M = A->v[mid].P;
            int best = -1; double bd = 1e300;
            for (int y = 0; y < nb; y++) for (int k = rbs[y];; k = (k + 1) % B->n) { double d = sft_d3(M, B->v[k].P); if (d < bd) { bd = d; best = y; } if (k == rbe[y]) break; }
            if (best < 0 || bd > 0.5 * sft_d3(A->bx, A->bx + 3) + E) continue;
            /* the direction test of FUN_1800641e0 (bit 0x1000) on one overlapping edge pair: the A run's middle edge and the B run's edge
               nearest its midpoint */
            int ea = (ras[x] + (len - 1) / 2) % A->n; const double *a1 = A->v[(ea + 1) % A->n].P, *a2 = A->v[ea].P;
            double da[3] = { a1[0] - a2[0], a1[1] - a2[1], a1[2] - a2[2] }, am[3] = { 0.5 * (a1[0] + a2[0]), 0.5 * (a1[1] + a2[1]), 0.5 * (a1[2] + a2[2]) };
            int eb = rbs[best]; double ebd = 1e300;
            for (int k = rbs[best];; k = (k + 1) % B->n) { const SftV *q0 = &B->v[k], *q1 = &B->v[(k + 1) % B->n];
                double d[3] = { q1->P[0] - q0->P[0], q1->P[1] - q0->P[1], q1->P[2] - q0->P[2] }, L2 = d[0] * d[0] + d[1] * d[1] + d[2] * d[2];
                double t = L2 > 1e-30 ? ((am[0] - q0->P[0]) * d[0] + (am[1] - q0->P[1]) * d[1] + (am[2] - q0->P[2]) * d[2]) / L2 : 0; t = fmin(fmax(t, 0), 1);
                double qq[3] = { q0->P[0] + t * d[0], q0->P[1] + t * d[1], q0->P[2] + t * d[2] }, dd = sft_d3(qq, am);
                if (dd < ebd) { ebd = dd; eb = k; }
                if (k == rbe[best]) break; }
            const double *b1 = B->v[(eb + 1) % B->n].P, *b2 = B->v[eb].P;
            double db[3] = { b1[0] - b2[0], b1[1] - b2[1], b1[2] - b2[2] };
            int rev = da[0] * db[0] + da[1] * db[1] + da[2] * db[2] < 0;    /* FUN_1800641e0 bit 0x1000: directions opposite */
            SftConn c1 = { j, bj, bi, key, ras[x], rae[x], 0, 0, 0, 0, { 0 } };
            SftConn c2 = { i, bi, bj, key, rev ? rbe[best] : rbs[best], rev ? rbs[best] : rbe[best], rev, 0, 0, 0, { 0 } };
            sft_fields(A, &c1); sft_fields(B, &c2);
            sft_conn_add(&S[i], c1); sft_conn_add(&S[j], c2); key++;
        }
        free(ca); free(cb);
    }
}
/* FUN_18005cb60 (fl I 3), recursive; 0 ok, 1 / 3 / 4 the errors (warnings 0x1bc..0x1bf) */
static int sft_flood(SfSurf *S, int ns, int a, int depth) {
    if (depth > ns) return 4;
    SfSurf *A = &S[a];
    for (int ci = A->nc - 1; ci >= 0; ci--) {
        SftConn *c = &A->C[ci]; SfSurf *B = &S[c->nb]; SftConn *c2 = NULL;
        for (int k = B->nc - 1; k >= 0; k--) if (B->C[k].nb == a && B->C[k].loop == c->nbl && B->C[k].key == c->key && B->C[k].nbl == c->loop) { c2 = &B->C[k]; break; }
        if (!c2) return 3;
        int bdir = c->c7a == c2->c7a ? A->dir : A->dir == 0, b82, b84;
        if (A->dir == c->c7a) { b82 = c->c7c == A->s82 ? -c2->c7c : c2->c7c; b84 = c->c7e == c2->c7e ? A->s84 : -A->s84; }
        else { b82 = c->c7e == A->s82 ? c2->c7e : -c2->c7e; b84 = c->c7c == c2->c7c ? -A->s84 : A->s84; }
        if (B->dir == -1) { B->dir = bdir; B->s82 = b82; B->s84 = b84; int e = sft_flood(S, ns, c->nb, depth + 1); if (e) return e; }
        else if (B->dir != bdir || B->s82 != b82 || B->s84 != b84) return 1;
    }
    return 0;
}
/* FUN_180067260 */
static int sft_cmp(const SfSurf *S, int a, int b) {
    int sa = 0, sb = 0;
    for (int k = 0; k < S[a].nc; k++) if (S[a].C[k].nb == b && S[a].C[k].c7a == (S[a].dir == 0)) sa += S[a].s84 == S[a].C[k].c7c ? -1 : 1;
    for (int k = 0; k < S[b].nc; k++) if (S[b].C[k].nb == a && S[b].C[k].c7a == (S[b].dir == 0)) sb += S[b].s84 == S[b].C[k].c7c ? -1 : 1;
    return sb > sa ? -1 : sb < sa ? 1 : 0;
}
/* FUN_1800674d0 */
static void sft_order(const SfSurf *S, int ns, int *ord) {
    int *mk = calloc(ns, sizeof(int));
    for (int i = 0; i < ns; i++) ord[i] = i;
    for (int i = 0; i < ns; i++) {
        int again = 1, guard = 0;
        while (again && guard++ < 4 * ns * ns + 8) { again = 0;
            for (int j = i + 1; j < ns; j++) { if (mk[j]) continue;
                int r = sft_cmp(S, ord[j], ord[i]);
                if (r == -1) { int o = ord[j]; memmove(ord + i + 1, ord + i, sizeof(int) * (j - i)); memmove(mk + i + 1, mk + i, sizeof(int) * (j - i)); ord[i] = o; mk[i] = 1; again = 1; break; }
                if (r == 1) { mk[j] = 1; if (j != i + 1) { int o = ord[j], m = mk[j]; memmove(ord + i + 2, ord + i + 1, sizeof(int) * (j - i - 1)); memmove(mk + i + 2, mk + i + 1, sizeof(int) * (j - i - 1)); ord[i + 1] = o; mk[i + 1] = m; again = 1; break; } }
            } }
    }
    free(mk);
}
/* FUN_180055800's test: the run's row coordinate (u when dir != 0) changes direction -> 1 */
static int sft_nonmono(const SftLoop *L, const SftConn *c, int rc) {
    int a = c->rev ? c->e : c->s, b = c->rev ? c->s : c->e, sg = 0;
    for (int k = a;; k = (k + 1) % L->n) { double d = L->v[(k + 1) % L->n].uv[rc] - L->v[k].uv[rc];
        if (fabs(d) > 1e-6) { int s = d > 0 ? 1 : -1; if (sg && s != sg) return 1; sg = s; }
        if (k == b) break; }
    return 0;
}
/* the edge map (FUN_180061f10 -> FUN_180062e60 -> FUN_1800627a0): row value p on A's run -> B's row value; -1 when p is off the run */
static int sft_map(const McamFile *f, const SfSurf *S, int a, const SftConn *c, double p, double *out) {
    const SfSurf *A = &S[a]; const SftLoop *LA = &A->L[c->loop]; int rcA = A->rk;
    int s0 = c->rev ? c->e : c->s, s1 = c->rev ? c->s : c->e; double uv[2]; int got = 0;
    for (int k = s0;; k = (k + 1) % LA->n) { const double *q0 = LA->v[k].uv, *q1 = LA->v[(k + 1) % LA->n].uv;
        double lo = fmin(q0[rcA], q1[rcA]) - 1e-6, hi = fmax(q0[rcA], q1[rcA]) + 1e-6;
        if (p >= lo && p <= hi) { double d = q1[rcA] - q0[rcA], t = fabs(d) > 1e-15 ? (p - q0[rcA]) / d : 0; t = fmin(fmax(t, 0), 1);
            uv[0] = q0[0] + t * (q1[0] - q0[0]); uv[1] = q0[1] + t * (q1[1] - q0[1]); got = 1; break; }
        if (k == s1) break; }
    if (!got) return -1;
    SftV P; if (sft_pt(f, A->s, uv[0], uv[1], &P)) return -1;
    const SfSurf *B = &S[c->nb]; const SftConn *c2 = NULL;
    for (int k = 0; k < B->nc; k++) if (B->C[k].nb == a && B->C[k].key == c->key && B->C[k].loop == c->nbl && B->C[k].nbl == c->loop) { c2 = &B->C[k]; break; }
    if (!c2) return -1;
    const SftLoop *LB = &B->L[c2->loop]; int t0 = c2->rev ? c2->e : c2->s, t1 = c2->rev ? c2->s : c2->e; double bd = 1e300, bu = 0;
    for (int k = t0;; k = (k + 1) % LB->n) { const SftV *b0 = &LB->v[k], *b1 = &LB->v[(k + 1) % LB->n];
        double d[3] = { b1->P[0] - b0->P[0], b1->P[1] - b0->P[1], b1->P[2] - b0->P[2] }, L2 = d[0] * d[0] + d[1] * d[1] + d[2] * d[2];
        double t = L2 > 1e-30 ? ((P.P[0] - b0->P[0]) * d[0] + (P.P[1] - b0->P[1]) * d[1] + (P.P[2] - b0->P[2]) * d[2]) / L2 : 0; t = fmin(fmax(t, 0), 1);
        double q[3] = { b0->P[0] + t * d[0], b0->P[1] + t * d[1], b0->P[2] + t * d[2] }, dd = sft_d3(q, P.P);
        if (dd < bd) { bd = dd; bu = b0->uv[B->rk] + t * (b1->uv[B->rk] - b0->uv[B->rk]); }
        if (k == t1) break; }
    *out = bu; return 0;
}
/* the run's row-parameter range */
static void sft_crange(const SfSurf *A, const SftConn *c, double *lo, double *hi) { *lo = c->uvb[A->rk]; *hi = c->uvb[2 + A->rk]; }

static void sft_zone_add(SftZone **Z, int *nz, int *cz, SftZone z) { if (*nz == *cz) { *cz = *cz ? 2 * *cz : 16; *Z = realloc(*Z, sizeof(SftZone) * *cz); } (*Z)[(*nz)++] = z; }
