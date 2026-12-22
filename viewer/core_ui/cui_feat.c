/* cui_feat.c - the Extrude feature list the document stores (EXTRUDE / XCHAIN project lines) and the bodies it
   rebuilds (formats/extrude.md; the command itself, ex_*, is still in the front end). Moved from viewer/mcamui.c. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "core_ui.h"
#include "occt_solid_ent.h"

ExFeat *feats; int nfeats;
Body *sbodies; int nsbodies;
/* default names sld 707 "Extrude", 706 "Extrude Cut", 705 "Extrude Boss" (FUN_1800db220) */
const char *ex_defname(int type) { if (ex_mode && ex_p.loft) return type == EX_CUT ? "Loft Cut" : type == EX_BOSS ? "Loft Boss" : "Loft";
    if (ex_mode && ex_p.sweep) return type == EX_CUT ? "Sweep Cut" : type == EX_BOSS ? "Sweep Boss" : "Sweep"; /* sld 716 / 715 / 714 */
    if (ex_mode && ex_p.rev) return type == EX_CUT ? "Revolve Cut" : type == EX_BOSS ? "Revolve Boss" : "Revolve"; /* sld 713 / 712 / the Create name ours */ return type == EX_CUT ? "Extrude Cut" : type == EX_BOSS ? "Extrude Boss" : "Extrude"; }
int ex_is_defname(const char *n) { return !strcmp(n, "Loft") || !strcmp(n, "Loft Cut") || !strcmp(n, "Loft Boss") || !strcmp(n, "Sweep") || !strcmp(n, "Sweep Cut") || !strcmp(n, "Sweep Boss") || !strcmp(n, "Revolve") || !strcmp(n, "Revolve Cut") || !strcmp(n, "Revolve Boss") || !strcmp(n, "Extrude") || !strcmp(n, "Extrude Cut") || !strcmp(n, "Extrude Boss"); }
/* sld_get_num_solids_visible: the bodies made here (solids read from the part file cannot be changed by this kernel) */
int ex_nvis(void) { int n = 0; for (int i = 0; i < nsbodies; i++) n += !sbodies[i].deleted; return n; }   /* a deleted solid is no solid (sld_delete) */

void chain_copy_into(Chain *d, const Chain *s) {
    memset(d, 0, sizeof *d);     /* fix 2026-10-21: cut0 / cut1 (read by cam_chain_polyline) were left uninitialised */
    d->n = s->n; d->closed = s->closed;
    d->ent = malloc(sizeof(int) * (s->n ? s->n : 1)); d->rev = malloc(sizeof(int) * (s->n ? s->n : 1));
    memcpy(d->ent, s->ent, sizeof(int) * s->n); memcpy(d->rev, s->rev, sizeof(int) * s->n);
    for (int m = 0; m < s->nmark; m++) cam_chain_add_mark(d, s->mark[m].at, s->mark[m].type, s->mark[m].v, 0);
}
ExFeat feat_dup(const ExFeat *f) {
    ExFeat r = *f; r.ch = malloc(sizeof(Chain) * (f->nch ? f->nch : 1)); r.cdir = malloc(sizeof(int) * (f->nch ? f->nch : 1));
    for (int i = 0; i < f->nch; i++) { chain_copy_into(&r.ch[i], &f->ch[i]); r.cdir[i] = f->cdir ? f->cdir[i] : 1; }
    r.fl = f->fl ? filfeat_dup(f->fl) : NULL;
    memset(&r.path, 0, sizeof r.path); if (f->path.n) chain_copy_into(&r.path, &f->path);
    return r;
}
void feat_free(ExFeat *f) { for (int i = 0; i < f->nch; i++) cam_chain_free(&f->ch[i]); free(f->ch); free(f->cdir); f->ch = NULL; f->cdir = NULL; f->nch = 0;
                            filfeat_free(f->fl); f->fl = NULL; if (f->path.n) cam_chain_free(&f->path); memset(&f->path, 0, sizeof f->path); }
/* undo record payload: the features one OK / Apply made (sec. 6: one per body / group) */
struct FeatSnap { Body *b[2]; int nb[2]; int *fb[2]; int nf[2]; };   /* [0] before the op, [1] after it: the bodies and feat_body[] */
static void snap_free(struct FeatSnap *q) { if (!q) return; for (int j = 0; j < 2; j++) { for (int i = 0; i < q->nb[j]; i++) body_free(&q->b[j][i]); free(q->b[j]); free(q->fb[j]); } free(q); }
void feat_release(void *p) { FeatPack *k = p; if (!k) return; for (int i = 0; i < k->n; i++) feat_free(&k->f[i]); free(k->f); snap_free(k->snap); free(k); }

/* the chain lies in one plane parallel to XY (all entities planar, one Z within nc_tol); *z = that Z */
int ex_chain_xy(const Chain *c, double *z) {
    double z0 = 0; int first = 1;
    for (int k = 0; k < c->n; k++) {
        if (c->ent[k] < 0 || c->ent[k] >= F.nents) return 0;
        const Ent *en = &F.ents[c->ent[k]]; if (!en->type) return 0;
        if (en->type != E_POINT && !en->planar) return 0;
        double ez = en->type == E_ARC ? en->c.z : en->a.z;
        if (first) { z0 = ez; first = 0; } else if (fabs(ez - z0) > EX_NCTOL) return 0;
    }
    if (z) *z = z0;
    return 1;
}
/* chn_get_normal for a chain in an XY plane (decomp/extrude/b7.c): the plane's normal; a CLOSED chain (CHAIN+8) is
   flipped when its signed turning-angle sum (FUN_18000bf30: the tangent angle at every vertex plus each arc's sweep)
   is -2 pi within tol, strictly - i.e. it winds clockwise. The sum is taken on the flattened polyline (ours;
   FUN_18000bf30 evaluates exact per-entity curve tangents - identical +/- 2 pi for the simple loops chaining
   produces). Open chains keep the plane normal unflipped: 0 = no flip, the callers use the reference +Z. */
int ex_chain_normal(const Chain *c) {
    if (!c->closed) return 0;
    double *xy = NULL, z; int n = cam_chain_polyline(&F, c, 0.01, &xy, &z);
    if (n > 1 && fabs(xy[0] - xy[2 * n - 2]) < 1e-9 && fabs(xy[1] - xy[2 * n - 1]) < 1e-9) n--;
    double sum = 0;
    for (int i = 0; i < n; i++) {
        int a = (i + n - 1) % n, b = (i + 1) % n;
        double ux = xy[2 * i] - xy[2 * a], uy = xy[2 * i + 1] - xy[2 * a + 1];
        double vx = xy[2 * b] - xy[2 * i], vy = xy[2 * b + 1] - xy[2 * i + 1];
        double ul = hypot(ux, uy), vl = hypot(vx, vy);
        if (ul < 1e-12 || vl < 1e-12) continue;
        sum += atan2((ux * vy - uy * vx) / (ul * vl), (ux * vx + uy * vy) / (ul * vl));
    }
    free(xy);
    return fabs(sum + 2 * M_PI) < EX_TOL ? -1 : 1;
}

/* the chain's lines / arcs sampled in 3D, in the order of travel (x y z per point; malloc'd): returns the count, 0 for another entity */
static int ex_chain_points(const Chain *c, double **out) {
    double *p = malloc(sizeof(double) * 3 * 64 * (c->n ? c->n : 1) + 24); int n = 0;
    for (int k = 0; k < c->n; k++) {
        OcsSeg s;
        if (c->ent[k] < 0 || c->ent[k] >= F.nents || !ocs_seg_of_ent(&F.ents[c->ent[k]], c->rev[k], c->ent[k], &s)) { free(p); return 0; }
        if (s.type == 1) { for (int e = 0; e < 2; e++) memcpy(&p[3 * n++], (s.rev != e) ? s.p1 : s.p0, 24); continue; }
        double Y[3] = { s.ax[1] * s.xd[2] - s.ax[2] * s.xd[1], s.ax[2] * s.xd[0] - s.ax[0] * s.xd[2], s.ax[0] * s.xd[1] - s.ax[1] * s.xd[0] };
        for (int q = 0; q < 64; q++) {
            double u = q / 63.0, t = s.rev ? s.t1 + (s.t0 - s.t1) * u : s.t0 + (s.t1 - s.t0) * u;
            for (int a = 0; a < 3; a++) p[3 * n + a] = s.c[a] + s.r * (cos(t) * s.xd[a] + sin(t) * Y[a]);
            n++;
        }
    }
    *out = p; return n;
}
/* the plane holding the chain (chn_all_chains_in_plane's question): unit normal n with its first of Z, Y, X positive, and d = n . point.
   0: not planar, collinear, or an entity that is no line / arc */
int ex_chain_plane(const Chain *c, double n[3], double *d) {
    double *p = NULL; int np = ex_chain_points(c, &p), ok = 0;
    if (np >= 3) {
        double m[3] = { 0, 0, 0 };                                   /* Newell, about the first point */
        for (int i = 0; i < np; i++) {
            double a[3], b[3];
            for (int k = 0; k < 3; k++) { a[k] = p[3 * i + k] - p[k]; b[k] = p[3 * ((i + 1) % np) + k] - p[k]; }
            m[0] += a[1] * b[2] - a[2] * b[1]; m[1] += a[2] * b[0] - a[0] * b[2]; m[2] += a[0] * b[1] - a[1] * b[0];
        }
        double l = sqrt(m[0] * m[0] + m[1] * m[1] + m[2] * m[2]);
        if (l > 1e-9) {
            for (int k = 0; k < 3; k++) n[k] = m[k] / l;
            int lead = fabs(n[2]) > 1e-9 ? 2 : fabs(n[1]) > 1e-9 ? 1 : 0;
            if (n[lead] < 0) for (int k = 0; k < 3; k++) n[k] = -n[k];
            *d = n[0] * p[0] + n[1] * p[1] + n[2] * p[2]; ok = 1;
            for (int i = 0; i < np && ok; i++) if (fabs(n[0] * p[3 * i] + n[1] * p[3 * i + 1] + n[2] * p[3 * i + 2] - *d) > EX_NCTOL) ok = 0;
        }
    }
    free(p); return ok;
}

/* the chain indices of one sheet group (sec. 4.5) */
int ex_wind(const double *p, int n, double x, double y) {        /* winding number of (x, y) in a closed polyline */
    int w = 0;
    for (int k = 0; k < n; k++) {
        double ax = p[2 * k], ay = p[2 * k + 1], bx = p[2 * ((k + 1) % n)], by = p[2 * ((k + 1) % n) + 1];
        double c = (bx - ax) * (y - ay) - (by - ay) * (x - ax);
        if (ay <= y) { if (by > y && c > 0) w++; } else if (by <= y && c < 0) w--;
    }
    return w;
}
double ex_pdist(const double *p, int n, double x, double y) {    /* distance of (x, y) to a closed polyline */
    double best = 1e300;
    for (int k = 0; k < n; k++) {
        double ax = p[2 * k], ay = p[2 * k + 1], ex = p[2 * ((k + 1) % n)] - ax, ey = p[2 * ((k + 1) % n) + 1] - ay;
        double l2 = ex * ex + ey * ey, t = l2 > 1e-24 ? ((x - ax) * ex + (y - ay) * ey) / l2 : 0;
        if (t < 0) t = 0; if (t > 1) t = 1;
        double d = hypot(x - (ax + t * ex), y - (ay + t * ey));
        if (d < best) best = d;
    }
    return best;
}
/* even-depth loop i starts a group and takes its direct children (the holes); its grandchildren (islands) are
   emitted as groups of their own right after it (FUN_18003a650: odd depth joins the group, even depth appends
   a new top-level group) */
void ex_emit(ExGrp **gr, int *ngr, const int *par, int nch, int i) {
    ExGrp g = { malloc(sizeof(int) * nch), 0 };
    g.ix[g.n++] = i;
    for (int j = 0; j < nch; j++) if (par[j] == i) g.ix[g.n++] = j;
    *gr = realloc(*gr, sizeof(ExGrp) * (*ngr + 1)); (*gr)[(*ngr)++] = g;
    for (int j = 0; j < nch; j++) if (par[j] == i)
        for (int k = 0; k < nch; k++) if (par[k] == j) ex_emit(gr, ngr, par, nch, k);
}
/* sec. 4.5 grouping (ps_sort_multiplane_chains_for_sheets by plane, then FUN_180039370, decomp/extrude/b7.c).
   Non-thin: per plane the closed chains are nested by containment; every top-level loop starts a group and takes its
   direct children (holes), a loop at even depth (an island) starts a new group - so the groups of one plane union to
   the even-odd region of all its loops, and Create makes one body per group. OURS (sort_pock_bounds' algorithm is
   NOT DECODED, cam_engines_code.md): the containment test (a loop's container = the smallest-area loop whose winding
   contains the loop's boundary-farthest vertex; a vertex nearer than 0.025 mm / 0.001 in - the decoded tolerance
   value - is treated as undecidable = not contained) and the group emission order (roots in chain order, islands
   after their grandparent's subtree). Also ours: a degenerate loop (< 3 points) is dropped silently (the original
   fails the whole grouping when chain_to_pock_bound fails), and the hole-children dedup FUN_1800325c0 is not done
   (unexamined). Open chains are not converted in the original (they are reported, then a non-thin extrude fails with
   sld 680); here they share one group per plane (a non-thin one errors 680 in group_tool).
   Thin: the wire grouping (ps_sort_chains_for_wire) is NOT DECODED - a plane is one group. */
int ex_grouping(const ExFeat *f, ExGrp **out, int *ng, ExErr *e) {
    e->id = 0; e->caption = -1; *out = NULL; *ng = 0;
    int nch = f->nch, ngr = 0, ok = 0;
    if (f->p.loft) {                                       /* a Loft: every chain is a section of the one body, in list order. sld_loft's checks: planar (657), closed (645),
                                                              two or more (646), no chain twice (252: FUN_1800f7190 compares the entity lists) */
        for (int i = 0; i < nch; i++) {
            const Chain *c = &f->ch[i]; double nv[3], d;
            for (int k = 0; k < c->n; k++) if (c->ent[k] < 0 || c->ent[k] >= F.nents || !F.ents[c->ent[k]].type) return 0;
            if (c->closed && !ex_chain_plane(c, nv, &d)) { e->id = 657; e->caption = 201; return 0; }   /* an open chain (a single line lies in a plane too): 645 */
            if (!c->closed) { e->id = 645; e->caption = 201; return 0; }
        }
        if (nch < 2) { e->id = 646; return 0; }
        for (int i = 0; i < nch; i++) for (int j = 0; j < i; j++) {
            int same = f->ch[i].n == f->ch[j].n; for (int k = 0; same && k < f->ch[i].n; k++) same = f->ch[i].ent[k] == f->ch[j].ent[k];
            if (same) { e->id = 252; return 0; } }
        ExGrp *g = malloc(sizeof *g); g->ix = malloc(sizeof(int) * nch); g->n = nch; for (int i = 0; i < nch; i++) g->ix[i] = i;
        *out = g; *ng = 1; return 1;
    }
    double tol = 0.002 + ext * 2e-6;                       /* ours: chord tolerance of the polylines */
    double stol = mcam_is_metric(&F) ? 0.025 : 0.001;                /* sort_pock_bounds tolerance (IsMetric, FUN_180039370) */
    double **py = calloc(nch ? nch : 1, sizeof(double *));
    int *np = calloc(nch ? nch : 1, sizeof(int));
    int *pl = calloc(nch ? nch : 1, sizeof(int));          /* plane index per chain */
    double *pz = calloc(nch ? nch : 1, sizeof(double));    /* plane Z, first-seen order */
    int npl = 0;
    ExGrp *gr = NULL;
    double (*pn)[4] = calloc(nch ? nch : 1, sizeof *pn);   /* a Sweep: the planes (normal, d) in first-seen order */
    for (int i = 0; i < nch; i++) {
        const Chain *c = &f->ch[i]; double z;
        for (int k = 0; k < c->n; k++) if (c->ent[k] < 0 || c->ent[k] >= F.nents || !F.ents[c->ent[k]].type) goto done;   /* geometry deleted: the regen of such an op is NOT DECODED (no message) */
        if (f->p.sweep) {                                    /* a Sweep's sections lie in any plane: grouped per plane, nested in its coordinates */
            double nv[3], d;
            if (!c->closed) { e->id = 645; e->caption = 201; goto done; }
            if (!ex_chain_plane(c, nv, &d)) { e->id = 657; e->caption = 201; goto done; }
            int k = 0; while (k < npl && !(nv[0] * pn[k][0] + nv[1] * pn[k][1] + nv[2] * pn[k][2] > 1 - 1e-9 && fabs(d - pn[k][3]) <= EX_NCTOL)) k++;
            if (k == npl) { pn[k][0] = nv[0]; pn[k][1] = nv[1]; pn[k][2] = nv[2]; pn[k][3] = d; npl++; }
            pl[i] = k;
            double u[3] = { 0, 0, 0 }, v[3];                 /* a basis of the plane */
            if (fabs(pn[k][0]) < 0.9) { u[1] = pn[k][2]; u[2] = -pn[k][1]; } else { u[0] = -pn[k][2]; u[2] = pn[k][0]; }
            double ul = sqrt(u[0] * u[0] + u[1] * u[1] + u[2] * u[2]); for (int q = 0; q < 3; q++) u[q] /= ul;
            v[0] = pn[k][1] * u[2] - pn[k][2] * u[1]; v[1] = pn[k][2] * u[0] - pn[k][0] * u[2]; v[2] = pn[k][0] * u[1] - pn[k][1] * u[0];
            double *p3 = NULL; int n = ex_chain_points(c, &p3);
            double *xy = malloc(sizeof(double) * 2 * (n ? n : 1)); int m = 0;
            for (int q = 0; q < n; q++) {
                double x = p3[3 * q] * u[0] + p3[3 * q + 1] * u[1] + p3[3 * q + 2] * u[2], y = p3[3 * q] * v[0] + p3[3 * q + 1] * v[1] + p3[3 * q + 2] * v[2];
                if (m && hypot(x - xy[2 * m - 2], y - xy[2 * m - 1]) < 1e-9) continue;
                xy[2 * m] = x; xy[2 * m + 1] = y; m++;
            }
            if (m > 1 && hypot(xy[0] - xy[2 * m - 2], xy[1] - xy[2 * m - 1]) < 1e-9) m--;
            free(p3);
            if (m >= 3) { py[i] = xy; np[i] = m; } else free(xy);
            continue;
        }
        if (!ex_chain_xy(c, &z)) { e->id = 657; e->caption = 201; goto done; }
        int k = 0; while (k < npl && fabs(pz[k] - z) > EX_NCTOL) k++;
        if (k == npl) pz[npl++] = z;
        pl[i] = k;
        if (c->closed) {
            double *xy = NULL, zz; int n = cam_chain_polyline(&F, c, tol, &xy, &zz);
            if (n > 1 && fabs(xy[0] - xy[2 * n - 2]) < 1e-9 && fabs(xy[1] - xy[2 * n - 1]) < 1e-9) n--;
            if (n >= 3) { py[i] = xy; np[i] = n; } else free(xy);   /* a degenerate loop is no boundary */
        }
    }
    for (int p = 0; p < npl; p++) {
        if (f->p.thin) {                                    /* NOT DECODED wire grouping: the plane is one group */
            ExGrp g = { malloc(sizeof(int) * (nch ? nch : 1)), 0 };
            for (int i = 0; i < nch; i++) if (pl[i] == p) g.ix[g.n++] = i;
            if (g.n) { gr = realloc(gr, sizeof(ExGrp) * (ngr + 1)); gr[ngr++] = g; } else free(g.ix);
            continue;
        }
        int *par = calloc(nch ? nch : 1, sizeof(int));      /* -2 = not a loop of this plane, -1 = top level, else the parent */
        for (int i = 0; i < nch; i++) par[i] = pl[i] == p && np[i] ? -1 : -2;
        for (int i = 0; i < nch; i++) {
            if (par[i] != -1) continue;
            double best = 1e300;
            for (int j = 0; j < nch; j++) {
                if (j == i || par[j] < -1) continue;
                /* the vertex of i farthest from j's boundary decides; one nearer than stol is undecidable (touching) */
                double dm = -1; int iv = -1;
                for (int k = 0; k < np[i]; k++) {
                    double d = ex_pdist(py[j], np[j], py[i][2 * k], py[i][2 * k + 1]);
                    if (d > dm) { dm = d; iv = k; }
                }
                if (iv < 0 || dm < stol || !ex_wind(py[j], np[j], py[i][2 * iv], py[i][2 * iv + 1])) continue;
                CPath q = { py[j], np[j] }; double a = fabs(cl_area(&q));
                if (a < best) { best = a; par[i] = j; }
            }
        }
        for (int i = 0; i < nch; i++) if (par[i] == -1) ex_emit(&gr, &ngr, par, nch, i);
        ExGrp g = { malloc(sizeof(int) * (nch ? nch : 1)), 0 };     /* the plane's open chains share one group */
        for (int i = 0; i < nch; i++) if (pl[i] == p && !f->ch[i].closed) g.ix[g.n++] = i;
        if (g.n) { gr = realloc(gr, sizeof(ExGrp) * (ngr + 1)); gr[ngr++] = g; } else free(g.ix);
        free(par);
    }
    *out = gr; *ng = ngr; ok = 1;
done:
    free(pn);
    for (int i = 0; i < nch; i++) free(py[i]);
    free(py); free(np); free(pl); free(pz);
    if (!ok) { for (int i = 0; i < ngr; i++) free(gr[i].ix); free(gr); }
    return ok;
}

/* the chains as groups (sec. 4.5, ex_grouping), one Profile per group. The group's direction is its first chain's
   (sec. 4.1: the FUN_1800d38f0 loop reads the chain data of the group's first chain). */
int feat_groups(const ExFeat *f, Profile **out, int *ng, ExErr *e) {
    e->id = 0; e->caption = -1; *out = NULL; *ng = 0;
    ExGrp *gr = NULL; int ngr = 0;
    if (!ex_grouping(f, &gr, &ngr, e)) return 0;
    Profile *g = calloc(ngr ? ngr : 1, sizeof(Profile));
    double tol = 0.002 + ext * 2e-6;                      /* ours: chord tolerance of the polylines */
    for (int k = 0; k < ngr; k++) {
        g[k].closed.p = calloc(gr[k].n, sizeof(CPath)); g[k].open.p = calloc(gr[k].n, sizeof(CPath));
        for (int m = 0; m < gr[k].n; m++) {
            int i = gr[k].ix[m]; const Chain *c = &f->ch[i]; double z;
            ex_chain_xy(c, &z);                           /* planarity was validated by ex_grouping */
            double *xy = NULL, pz; int np = cam_chain_polyline(&F, c, tol, &xy, &pz);
            if (np < 2) { free(xy); continue; }
            /* the chain's arcs (formats/extrude.md "Round edges"): counter-clockwise start / sweep, the chord
               tolerance they were flattened with (cam_chain_polyline keeps every facet within tol of the arc) */
            for (int q = 0; q < c->n; q++) {
                const Ent *en = &F.ents[c->ent[q]]; if (en->type != E_ARC || en->r <= 0) continue;
                BArc a = { en->c.x, en->c.y, en->r, en->sw < 0 ? en->a0 + en->sw : en->a0, fabs(en->sw), tol, en->sw < 0 };
                if (a.sw > 2 * M_PI) a.sw = 2 * M_PI;
                g[k].arc = realloc(g[k].arc, sizeof(BArc) * (g[k].narc + 1)); g[k].arc[g[k].narc++] = a;
            }
            if (!g[k].closed.n && !g[k].open.n) { g[k].z = z; g[k].dir = f->cdir && f->cdir[i] < 0 ? -1 : 1; g[k].first = i; }   /* the group's first usable chain (sec. 4.1) */
            if (c->closed) { if (np > 2 && fabs(xy[0] - xy[2 * np - 2]) < 1e-9 && fabs(xy[1] - xy[2 * np - 1]) < 1e-9) np--;
                             g[k].closed.p[g[k].closed.n].xy = xy; g[k].closed.p[g[k].closed.n++].n = np; }
            else {
                /* thin-wall side of an open chain (mcgeomsld ps_sweep_wire + FUN_180097650, decomp/mcgeomsld_draft_sweep.c):
                   the sheet face normal is compared with v = d x t (d = the chain's extrusion vector, t = the FIRST entity's
                   own tangent at its mid parameter, not the chain's direction); Direction 1 is thickened to the side away from
                   v (PK_BODY_thicken_3 front = along the face normal). open_band() puts Direction 1 on the left of the path, so
                   the path is reversed when d x t points left: cd * (first entity traversed reversed ? -1 : 1) > 0. */
                int cd = f->cdir && f->cdir[i] < 0 ? -1 : 1, r = c->rev && c->rev[0] ? -1 : 1;
                if (cd * r > 0) for (int a = 0, b = np - 1; a < b; a++, b--) { double tx = xy[2 * a], ty = xy[2 * a + 1]; xy[2 * a] = xy[2 * b]; xy[2 * a + 1] = xy[2 * b + 1]; xy[2 * b] = tx; xy[2 * b + 1] = ty; }
                g[k].open.p[g[k].open.n].xy = xy; g[k].open.p[g[k].open.n++].n = np;
            }
        }
    }
    for (int k = 0; k < ngr; k++) free(gr[k].ix);
    free(gr);
    *out = g; *ng = ngr; return 1;
}
void groups_free(Profile *g, int n) { for (int k = 0; k < n; k++) { cl_free(&g[k].closed); cl_free(&g[k].open); free(g[k].arc); } free(g); }

/* SOL-3 (2026-11-18): an OpenCASCADE body as a Body (solid25.h): its XT is written at once (viewer/occt/occt_xt.cpp, Parasolid 27; the
   AutoCursor / solid chaining read the bodies' edges and faces from it as from the part's solids) */
double feat_xt_scale(void) { return mcam_is_metric(&F) ? 1000.0 : 1000.0 / 25.4; }
Body body_of_occ(OcsBody *ob, const char *name) {
    Body b; memset(&b, 0, sizeof b);
    b.occ = ob; snprintf(b.name, sizeof b.name, "%s", name ? name : "");
    b.xt_scale = feat_xt_scale();
    char err[256] = "";
    b.xt = ocs_xt(ob, b.xt_scale, 27, "sld_1", &b.xt_n, err, sizeof err);
    if (!b.xt) ex_log("body %s: no XT (%s): its edges / faces are not offered to the AutoCursor", b.name, err);
    return b;
}
/* the body of a primitive: sld_basic_primitive's block (the zmin face centre + sizes along the view X / Y / Z) / CRCYSO cylinder (the low-end
   centre, axis, r, h) (decomp/mcgeomsld_basic_primitive.c / _basic_cyl.c), now on OpenCASCADE (BRepPrimAPI). Its op record (SldPrimitiveOp)
   is NOT DECODED, so such a solid is not written to a Mastercam part. Returns 0 when the shape cannot be built. */
int prim_sldtype(int prim) { static const int t[5] = { 15, 17, 18, 16, 19 }; return prim >= 100 && prim <= 104 ? t[prim - 100] : prim == 15 ? 15 : 17; }
int prim_body(int prim, const double *pv, const char *name, Body *out) {
    memset(out, 0, sizeof *out);
    if (prim == 15) {
        if (fabs(pv[1] - pv[0]) <= EX_TOL || fabs(pv[3] - pv[2]) <= EX_TOL || fabs(pv[5] - pv[4]) <= EX_TOL) return 0;
    } else if (prim == 17) {
        if (!(pv[0] >= EX_TOL) || !(pv[1] > EX_TOL)) return 0;
    } else if (prim >= 100 && prim <= 104) {           /* Solids > Simple in a frame (cui_surf.c srf_prim_exec's solid branch): pv = org, axis, ref, d[5] */
        char err[200]; OcsBody *ob = ocs_prim_ax(prim - 100, pv, pv + 3, pv + 6, pv + 9, err, sizeof err);
        if (!ob) { ex_log("primitive: %s", err); return 0; }
        *out = body_of_occ(ob, name); return 1;
    } else return 0;
    char err[200]; OcsBody *ob = ocs_primitive(prim, pv, err, sizeof err);
    if (!ob) return 0;
    *out = body_of_occ(ob, name);
    return 1;
}
/* the feature's chain groups (sec. 4.5, ex_grouping) as the OpenCASCADE kernel's input: per group its chains (the root loop first, then its
   holes; thin: the plane's chains), each chain's line / arc entities exact (occt_solid_ent.h, ps_arc_to_ps_arc), and the group's direction =
   its first chain's (sec. 4.1: +-Z here, the chains lie in XY planes) */
void ocsin_free(OcsIn *in) { free(in->g); free(in->ch); free(in->seg); free(in->first); memset(in, 0, sizeof *in); }
int feat_ocs_groups(const ExFeat *f, OcsIn *in, ExErr *e) {
    memset(in, 0, sizeof *in);
    ExGrp *gr = NULL; int ngr = 0;
    if (!ex_grouping(f, &gr, &ngr, e)) return 0;
    int nc = 0, ns = 0;
    for (int k = 0; k < ngr; k++) for (int m = 0; m < gr[k].n; m++) { nc++; ns += f->ch[gr[k].ix[m]].n; }
    if (f->p.sweep) ns += f->path.n;
    in->g = calloc(ngr ? ngr : 1, sizeof(OcsGroup)); in->ch = calloc(nc ? nc : 1, sizeof(OcsChain)); in->seg = calloc(ns ? ns : 1, sizeof(OcsSeg));
    in->first = calloc(ngr ? ngr : 1, sizeof(int));
    int ic = 0, is = 0, ok = 1;
    for (int k = 0; k < ngr && ok; k++) {
        OcsGroup *g = &in->g[in->ng]; g->ch = &in->ch[ic]; g->nch = 0;
        for (int m = 0; m < gr[k].n && ok; m++) {
            int i = gr[k].ix[m]; const Chain *c = &f->ch[i];
            OcsChain *oc = &in->ch[ic++]; oc->s = &in->seg[is]; oc->n = 0; oc->closed = c->closed;
            for (int q = 0; q < c->n; q++) {
                if (!ocs_seg_of_ent(&F.ents[c->ent[q]], c->rev[q], c->ent[q], &in->seg[is])) { ok = 0; break; }   /* a point / spline: no sheet */
                is++; oc->n++;
            }
            if (!g->nch) { g->dir[0] = 0; g->dir[1] = 0; g->dir[2] = f->cdir && f->cdir[i] < 0 ? -1 : 1; in->first[in->ng] = i;
                           double d; if (f->p.sweep || f->p.loft) ok = ex_chain_plane(c, g->dir, &d); }   /* a Sweep / Loft: the section plane's normal */
            if (ok && f->p.loft && f->cdir && f->cdir[i] < 0) {   /* a reversed Loft chain: the same start, traversed the other way */
                for (int a = 0, b = oc->n - 1; a < b; a++, b--) { OcsSeg t = in->seg[is - oc->n + a]; in->seg[is - oc->n + a] = in->seg[is - oc->n + b]; in->seg[is - oc->n + b] = t; }
                for (int q = 0; q < oc->n; q++) in->seg[is - oc->n + q].rev = !in->seg[is - oc->n + q].rev; }
            g->nch++;
        }
        in->ng++;
    }
    if (ok && f->p.sweep) {                              /* the path chain (open or closed), entity by entity */
        OcsChain *pc = &in->path; pc->s = &in->seg[is]; pc->n = 0; pc->closed = f->path.closed;
        for (int q = 0; q < f->path.n; q++) {
            if (f->path.ent[q] < 0 || f->path.ent[q] >= F.nents || !ocs_seg_of_ent(&F.ents[f->path.ent[q]], f->path.rev[q], f->path.ent[q], &in->seg[is])) {
                for (int k = 0; k < ngr; k++) free(gr[k].ix);
                free(gr); ocsin_free(in); e->id = 243; e->caption = -1; return 0; }   /* "Problem in path curves": a spline path is not ported */
            is++; pc->n++;
        }
    }
    for (int k = 0; k < ngr; k++) free(gr[k].ix);
    free(gr);
    if (!ok) { ocsin_free(in); e->id = 337; e->caption = 201; return 0; }   /* "No valid closed chains selected for non-thinwall extrude." */
    return 1;
}
void ocs_params_of(const ExtrudeParams *ep, int single, OcsParams *p) {
    memset(p, 0, sizeof *p);
    p->type = ep->type; p->method = ep->method; p->reverse = ep->reverse; p->both = ep->both; p->split = ep->split; p->draft = ep->draft;
    p->draft_rev = ep->draft_rev; p->thin = ep->thin; p->thin_dir = ep->thin_dir; p->draft_ends = ep->draft_ends; p->dist = ep->dist;
    p->draft_ang = ep->draft_ang * M_PI / 180; p->thick = ep->thick; p->thick2 = ep->thick2; p->single = single;
    p->rev = ep->rev; memcpy(p->rax, ep->rax, sizeof p->rax); p->ra0 = ep->ra0; p->ra1 = ep->ra1; p->sweep = ep->sweep; p->loft = ep->loft; p->ruled = ep->ruled;
}
/* the feature index a new op is tagged with (the save writes each op from its feature: cui_sldsave.c): F's place in feats[], else
   feat_apply_tag (feats_commit: the index F gets when it is pushed), else -1 */
int feat_apply_tag = -1;
int feat_tag(const ExFeat *f) { return f >= feats && f < feats + nfeats ? (int)(f - feats) : feat_apply_tag; }
int feat_apply(Body **bs, int *nb, ExFeat *f, ExErr *e) {
    e->id = 0; e->caption = -1;
    if (f->delb) {                                       /* ours: a solid made here deleted (sld_delete, formats/solid_delete.md 9) - the body keeps its
                                                            index (later features name bodies by index), marked deleted */
        if (f->p.target < 0 || f->p.target >= *nb || BODY_GONE(&(*bs)[f->p.target])) return 0;
        (*bs)[f->p.target].deleted = 1; return 1;
    }
    if (f->fl && f->p.target >= 0 && f->p.target < *nb && (*bs)[f->p.target].deleted) return 0;   /* ours: its body was deleted */
    if (f->fl) return fil_apply(bs, nb, f, e);           /* a Constant Fillet op (cui_fillet.c) */
    if (f->prim) {                                       /* a Block / Cylinder: a new body */
        Body b;
        if (!prim_body(f->prim, f->pv, f->name, &b)) return 0;
        if (b.occ && ocs_nops(b.occ) == 1) ocs_op_set_tag(b.occ, 0, feat_tag(f));   /* the save writes the op from its feature (cui_sldsave.c build_prim_op) */
        Body *nbs = realloc(*bs, sizeof(Body) * (*nb + 1)); if (!nbs) { body_free(&b); return 0; }
        *bs = nbs; (*bs)[(*nb)++] = b; return 1;
    }
    if (f->p.legacy) {
        /* a project line written before this file followed formats/extrude.md: its direction came from an old rule
           of this program (Cut toward the target's middle, Boss away from it, Create +Z, then Reverse). Converted
           once into the per-chain directions, so old projects rebuild unchanged; new features never use it. */
        int up = 1; double zc = 0, lo[3], hi[3];
        if (f->p.type != EX_CREATE && f->p.target >= 0 && f->p.target < *nb && f->nch && ex_chain_xy(&f->ch[0], &zc)) {
            const Body *t = &(*bs)[f->p.target]; double zm = t->occ && ocs_bbox(t->occ, lo, hi) ? (lo[2] + hi[2]) / 2 : zc;
            up = f->p.type == EX_CUT ? (zm >= zc ? 1 : -1) : (zm <= zc ? 1 : -1);
        }
        for (int i = 0; i < f->nch; i++) f->cdir[i] = up;
        f->p.legacy = 0;
    }
    /* the op's chains made again before sld_extrude (SldExtrudeOp regen FUN_18027c0c0 -> FUN_18027ae20 -> McChainOp FUN_1802714a0,
       decomp/sld_regen/extrude_regen.c l.30-40; cam2d.c cam_chain_regen_solid): a chain whose entities no longer meet (a Fillet / Chamfer
       / Trim rewrote one in place) is chained again from its first entity, so the fillet arcs join it; still broken: sld 288 "Problem
       regenerating chain." (caption 201, FUN_18027c0c0 l.41-46). Extrude's chaining rule: planar lines / arcs (cam_chain_all 0) */
    /* Only a stored op is regenerated so (a feature of feats[]): a new op is made by sld_extrude / sld_revolve .. on the chains just picked
       (the Extrude app's OK, decomp/extrude/b1.c sld_extrude; no McChainOp step), as is an op being edited (ModifyParams FUN_18027b8c0
       hands the panel's chains to SolidExtrudeWithUI - here the edit's copy of the feature).
       op +0xa8[chain] (McChainOp's partial flag; decoded 2026-12-11, formats/chaining.md "Re-chaining at regeneration" 3): the op's
       CArray<char> that FUN_18027b610 stores (vfunc 0x1e8) from the app's per-chain bytes app+0x280, SolidsExtrudeApp FUN_1800db3c0
       (mcgeomsld, called by FUN_1800d8620): the array grows with 0 per chain (FUN_180064d30(.., 0)); Thin wall off (P+0x50 = app+0x2f8
       0): kept as it is (0); Thin wall on: per chain, an open chain 1 (the call's flag, R12B), a closed one 1 when Both directions with
       equal thicknesses (P+0x54 == 2 and |P+0x58 - P+0x60| < tol: the test skipped), else (pt_in_ctour of FUN_180097650's point, 100 x
       tol off the first curve's middle, == 1) - that last case NOT PORTED (-1, refused when needed). Revolve / Sweep / Loft: 0, the
       byte this program writes for them (cui_sldsave.c; 185 / 185 corpus revolve ops hold 0; thin revolve not ported) */
    int stored_op = f >= feats && f < feats + nfeats;
    for (int i = 0; stored_op && i < f->nch; i++) {
        int bad = 0, xa8 = 0; char why[300] = "";
        if (f->p.thin && !f->p.rev && !f->p.sweep && !f->p.loft)
            xa8 = !f->ch[i].closed ? 1 : (f->p.thin_dir == THIN_BOTH && fabs(f->p.thick - f->p.thick2) < EX_TOL) ? 1 : -1;
        int r = cam_chain_regen_solid(&F, &f->ch[i], cfg_chain_tol, xa8, &bad, why, sizeof why);
        if (r < 0) { ex_log("chain %d: %s", i + 1, why); snprintf(cam_msg, sizeof cam_msg, "solid op chain %d: %s", i + 1, why); e->id = 0; e->caption = -1; return 0; }
        if (r == 2) ex_log("chain %d chained again from its first entity: %d entities", i + 1, f->ch[i].n);
        if (bad) { e->id = 288; e->caption = 201; return 0; }
    }
    /* SOL-3: sld_extrude on OpenCASCADE (viewer/occt_solid.cpp) */
    OcsIn in;
    if (!feat_ocs_groups(f, &in, e)) return 0;
    OcsParams p; ocs_params_of(&f->p, f->single, &p); p.path = &in.path;
    const OcsBody *tgt = NULL;
    if (f->p.type != EX_CREATE) {
        if (f->p.target < 0 || f->p.target >= *nb || !(*bs)[f->p.target].occ || (*bs)[f->p.target].deleted) { ocsin_free(&in); return 0; }   /* the panel forces Create without a target (2.1) */
        tgt = (*bs)[f->p.target].occ;
    }
    OcsBody **out = NULL; int nout = 0; char err[300] = "";
    int ok = ocs_extrude(tgt, in.g, in.ng, &p, EX_TOL, mcam_is_metric(&F), &out, &nout, &e->id, &e->caption, err, sizeof err);
    ocsin_free(&in);
    if (!ok) { if (err[0]) ex_log("kernel: %s", err); return 0; }
    /* the new ops' feature (the save writes each op from its feature: sld_save.c) */
    int tag = feat_tag(f), op0 = tgt ? ocs_nops(tgt) : 0;
    for (int i = 0; i < nout; i++) for (int k = op0; k < ocs_nops(out[i]); k++) ocs_op_set_tag(out[i], k, tag);
    if (f->p.type == EX_CREATE) {
        /* 4.7: each group becomes its own new body; the name is the operation's (panel Name). How Mastercam names bodies (FUN_18012fa00) is
           NOT DECODED. */
        Body *nbs = realloc(*bs, sizeof(Body) * (*nb + nout)); if (!nbs) { for (int i = 0; i < nout; i++) ocs_unref(out[i]); free(out); return 0; }
        *bs = nbs;
        for (int i = 0; i < nout; i++) (*bs)[(*nb)++] = body_of_occ(out[i], f->name);
    } else {
        Body *t = &(*bs)[f->p.target]; char nm[64]; snprintf(nm, sizeof nm, "%s", t->name);
        body_free(t); *t = body_of_occ(out[0], nm);
    }
    free(out);
    return 1;
}
void bodies_free(Body **bs, int *nb) { for (int i = 0; i < *nb; i++) body_free(&(*bs)[i]); free(*bs); *bs = NULL; *nb = 0; }
Body *bodies_dup(int *nt) {
    Body *t = malloc(sizeof(Body) * (nsbodies ? nsbodies : 1));
    for (int i = 0; i < nsbodies; i++) t[i] = body_copy(&sbodies[i]);
    *nt = nsbodies; return t;
}
void bodies_show(const Body *bs, int nb) {
    float *all = NULL; int nt = 0, *bn = malloc(sizeof(int) * (nb ? nb : 1)), *bf = calloc(nb ? nb : 1, sizeof(int)), *fn = NULL, nfn = 0;
    for (int i = 0; i < nb; i++) { float *t; int *ft = NULL, nf = 0, k = body_mesh_faces(&bs[i], &t, &ft, &nf);
        all = realloc(all, sizeof(float) * 18 * (nt + k + 1)); memcpy(all + 18 * nt, t, sizeof(float) * 18 * k); nt += k; free(t); if (bn) bn[i] = k;
        if (ft && nf > 0 && bf) { int *q = realloc(fn, sizeof(int) * (size_t)(nfn + nf)); if (q) { fn = q; memcpy(fn + nfn, ft, sizeof(int) * (size_t)nf); nfn += nf; bf[i] = nf; } }
        free(ft); }
    scene_set_user_solids(all, nt); free(all);
    scene_set_user_bodies(bn, bn ? nb : 0); free(bn);       /* each body's triangles (the GAF body highlight, scene.c draw_solid_mesh) */
    scene_set_user_body_faces(fn, bf, bf ? nb : 0); free(fn); free(bf);   /* and its faces' (SS-1: the face highlight, formats/solid_delete.md 10) */
    float *eg = NULL; int ne = 0;                        /* the edges (sld_draw_solid_wire): solid25.c body_edges */
    for (int i = 0; i < nb; i++) { float *s; int k = body_edges(&bs[i], &s);
        if (k > 0) { eg = realloc(eg, sizeof(float) * 6 * (ne + k)); memcpy(eg + 6 * ne, s, sizeof(float) * 6 * k); ne += k; } free(s); }
    scene_set_user_edges(eg, ne); free(eg);
    ac_solids_set(bs, nb);                              /* the AutoCursor's solid passes (cui_snap.c) */
    scene_reupload();
}
/* the bodies + one extra body (the Bounding Box panel's live solid, cui_bbox.c) drawn; the AutoCursor keeps the bodies only.
   Allocation failures leave the drawing without the failed part (ours) */
void bodies_show_with(const Body *bs, int nb, const Body *extra) {
    if (!extra) { bodies_show(bs, nb); return; }
    float *all = NULL; size_t nt = 0; int okm = 1, *bn = calloc((size_t)nb + 1, sizeof(int));
    for (int i = 0; i <= nb && okm; i++) { float *t = NULL; int k = body_mesh(i < nb ? &bs[i] : extra, &t);
        if (k > 0) { float *na = realloc(all, sizeof(float) * 18 * (nt + k)); if (!na) okm = 0; else { all = na; memcpy(all + 18 * nt, t, sizeof(float) * 18 * k); nt += k; if (bn) bn[i] = k; } }
        free(t); }
    scene_set_user_solids(all, (int)nt); free(all);
    scene_set_user_bodies(bn, bn && okm ? nb + 1 : 0); free(bn);
    float *eg = NULL; size_t ne = 0; okm = 1;
    for (int i = 0; i <= nb && okm; i++) { float *t = NULL; int k = body_edges(i < nb ? &bs[i] : extra, &t);
        if (k > 0) { float *na = realloc(eg, sizeof(float) * 6 * (ne + k)); if (!na) okm = 0; else { eg = na; memcpy(eg + 6 * ne, t, sizeof(float) * 6 * k); ne += k; } }
        free(t); }
    scene_set_user_edges(eg, (int)ne); free(eg);
    ac_solids_set(bs, nb);
    scene_reupload();
}
/* replay the feature list; a feature that fails is skipped (Mastercam's regeneration and its messages are NOT
   DECODED, sec. 1.7, so nothing is reported) */
int feat_body[4096];                              /* the body each feature is listed under in the Solids manager */
/* SS-4 (formats/solid_delete.md 14): the solids made here as the toolpath engines read them (McamFile.ub): each body's XT, as a part solid's */
static struct McUBody *ubs; static int nubs;
void ub_sync(void) {
    free(ubs); ubs = NULL; nubs = 0;
    if (nsbodies > 0 && (ubs = calloc((size_t)nsbodies, sizeof *ubs)))
        for (int b = 0; b < nsbodies; b++) { ubs[b].xt = sbodies[b].xt; ubs[b].n = sbodies[b].xt_n; ubs[b].scale = sbodies[b].xt_scale; ubs[b].gone = BODY_GONE(&sbodies[b]); }
    nubs = ubs ? nsbodies : 0; F.ub = ubs; F.nub = nubs;
}
/* the replay of every solid's history (ours: the Regen of all the solids made here, sld_regen_solid(eptr, 1) -> FUN_1802677f0(ops, 1),
   decomp/solid_history/h1_read_save_regen.c l.1048-1180, and its replay FUN_18026b6b0, h5_postload_replay.c l.186-330):
   - the replay of a solid stops at its first op that fails (FUN_18026b6b0: do { .. op vfunc 200 .. } while (ok)); its later ops are not
     replayed (feat_fail 2);
   - the op's own regen shows its box (e.g. SldExtrudeOp FUN_18027c0c0: sld 288 "Problem regenerating chain.", caption 201), then
     FUN_1802677f0 message_box_ok(0xff = sld 255 "Error reapplying operation. Regen not complete.", caption 0xc9 = 201) - on a project
     read (ours, as Mastercam's load, param_2 = 0) message_box_ok(0xcf = sld 207 "Error reapplying operation. Restoring model state.");
   - the first failed op (op +0xa) is the solid's first (index < 1): the body is deleted (PK_ENTITY_delete, rewrite_ent with body tag 0)
     and the solid entity stays with its ops (solid25.h nobody); a later one: the model is rolled back (FUN_18004f660 to the mark taken
     before the regen) and the history position ops +0x14 = that op - here the body as it was before the regen, and feat_stop marks the op
     the Solids manager's "Stop Op" bar stands before (HistDlg_addStop at the history position, sm_feat_stop). On a project read
     (param_2 0) the rollback goes to the mark but ops +0x14 is not set: no feat_stop then. */
int feat_fail[4096], feat_stop[4096], feat_mark[4096];
/* the ops header's "needs regen" byte (+0x0c) of the solids made here, per feature (ours: the session's features are one history): an entity
   a feature's chain / path uses was rewritten (replace_ent -> mc_op_modify_entity 0x18002ce50 -> FUN_18026d5e0: op vfunc 0x50 "uses it" ->
   FUN_18026c590(ops, 1, 0)) or deleted (delete_ent -> mc_op_delete_entity 0x18002c300 -> FUN_18026b340: op vfunc 0x30 -> ops +0x0c = 1;
   Ghidra mcgeomsld; the decompile in the 2026-12-17 session scratch tool-edit/mark.c, see formats/opdlg_port_audit.md 18.8). Read by Regen All Solids (sld_regen_solids(0)); cleared by a replay that
   completes (FUN_1802677f0). Called from dirty_ent_users (validate_toolpath's rewrite) and ent_off (the delete). */
void sld_mark_ent(int ent) {
    for (int i = 0; i < nfeats && i < 4096; i++) {
        const ExFeat *f = &feats[i]; int hit = 0;
        for (int c = 0; c < f->nch && !hit; c++) for (int k = 0; k < f->ch[c].n; k++) if (f->ch[c].ent[k] == ent) { hit = 1; break; }
        for (int k = 0; !hit && k < f->path.n; k++) if (f->path.ent[k] == ent) hit = 1;
        if (hit) feat_mark[i] = 1;
    }
}
int solids_rebuild_open;
void solids_rebuild(void) {
    Body *old = sbodies; int nold = nsbodies; sbodies = NULL; nsbodies = 0; ExErr e;   /* the bodies before the regen (FUN_18004f970's mark) */
    int nstop = 8192, any = 0; char *stop = calloc(nstop, 1);   /* per body index: its replay stopped */
    for (int i = 0; i < nfeats; i++) {
        ExFeat *f = &feats[i];
        int creates = !f->delb && !f->fl && (f->prim || f->p.type == EX_CREATE);
        int tb = creates ? -1 : f->p.target;
        if (i < 4096) feat_fail[i] = feat_stop[i] = feat_mark[i] = 0;   /* (a failed op keeps its solid marked: feat_fail 1) */
        if (tb >= 0 && tb < nsbodies && tb < nstop && stop && stop[tb]) { if (i < 4096) { feat_body[i] = tb; feat_fail[i] = 2; } continue; }
        int nb0 = nsbodies, ok = feat_apply(&sbodies, &nsbodies, f, &e);
        if (i < 4096) feat_body[i] = nsbodies > nb0 ? nb0 : f->p.target;   /* a new body, else the cut / boss target */
        if (ok || f->delb) continue;
        if (creates) {                                    /* the solid without its body: listed, its ops kept */
            Body *nbs = realloc(sbodies, sizeof(Body) * (nsbodies + 1));
            if (!nbs) continue;
            sbodies = nbs; memset(&sbodies[nsbodies], 0, sizeof(Body)); snprintf(sbodies[nsbodies].name, sizeof sbodies[nsbodies].name, "%s", f->name);
            sbodies[nsbodies].nobody = 1; sbodies[nsbodies].xt_scale = feat_xt_scale(); tb = nsbodies++;
            if (i < 4096) feat_body[i] = tb;
        }
        else {
            if (tb >= 0 && tb < nsbodies && tb < nold && !old[tb].nobody && (old[tb].occ || old[tb].n)) {   /* FUN_18004f660: back to the mark */
                body_free(&sbodies[tb]); sbodies[tb] = body_copy(&old[tb]);
            }
            if (i < 4096 && !solids_rebuild_open) feat_stop[i] = 1;   /* ops +0x14 = k (the Regen branch only) */
        }
        if (i < 4096) feat_fail[i] = 1;
        if (tb >= 0 && tb < nstop && stop) stop[tb] = 1;
        ex_log("regen: op %d '%s' failed, the replay of its solid stops", i, f->name);
        if (e.id) ex_report(&e);
        any = 1;
    }
    free(stop); bodies_free(&old, &nold);
    if (any) { int id = solids_rebuild_open ? 207 : 255; ex_log("error box sld %d (caption 201)", id); cui_message(ex_sld(201), "%s", ex_sld(id)); }
    bodies_show(sbodies, nsbodies);
    ub_sync();
}
/* the same rule for a feature already pushed (feats[from .. nfeats)): each one made on the current bodies, no replay of the earlier ops; a
   failure is reported (ex_report) and leaves its body as it was. Used by the paths that push their feature first: the Bounding Box's
   Block / Cylinder (cui_bbox.c), Solids > Simple (cui_surf.c), the delete of a solid made here (cui_sel.c, cui_modelprep.c) */
struct FeatSnap *feats_snap_take(void) {
    struct FeatSnap *q = calloc(1, sizeof *q); if (!q) return NULL;
    q->b[0] = bodies_dup(&q->nb[0]); q->nf[0] = nfeats < 4096 ? nfeats : 4096;
    q->fb[0] = malloc(sizeof(int) * (q->nf[0] + 1)); if (q->fb[0]) memcpy(q->fb[0], feat_body, sizeof(int) * q->nf[0]);
    return q;
}
void feats_apply_pushed(int from) {
    ExErr e;
    for (int i = from; i < nfeats; i++) {
        int nb0 = nsbodies, ok = feat_apply(&sbodies, &nsbodies, &feats[i], &e);
        if (i < 4096) { feat_body[i] = nsbodies > nb0 ? nb0 : feats[i].p.target; feat_fail[i] = feat_stop[i] = 0; }
        if (!ok && !feats[i].delb && e.id) ex_report(&e);
    }
    bodies_show(sbodies, nsbodies); ub_sync();
}
void feats_snap_finish(FeatPack *k, struct FeatSnap *q) {
    if (!q) return;
    if (!k) { snap_free(q); return; }
    q->nb[1] = nsbodies; q->b[1] = malloc(sizeof(Body) * (nsbodies ? nsbodies : 1)); for (int i = 0; i < nsbodies; i++) q->b[1][i] = body_copy(&sbodies[i]);
    q->nf[1] = nfeats < 4096 ? nfeats : 4096; q->fb[1] = malloc(sizeof(int) * (q->nf[1] + 1)); if (q->fb[1]) memcpy(q->fb[1], feat_body, sizeof(int) * q->nf[1]);
    snap_free(k->snap); k->snap = q;
}
/* undo / redo of a pack of features added (ADDED = the pack added them): the features popped / pushed and the bodies as they were before /
   after (the snapshot), else (no snapshot: an older record) the history replayed */
void feats_pack_undo(FeatPack *k, int undo) {
    if (!k) return;
    for (int i = 0; i < k->n; i++) { if (undo) feat_pop(); else feat_push(&k->f[i]); }
    if (!k->snap) { solids_rebuild(); return; }
    struct FeatSnap *q = k->snap; int j = undo ? 0 : 1;
    bodies_free(&sbodies, &nsbodies); sbodies = malloc(sizeof(Body) * (q->nb[j] ? q->nb[j] : 1)); nsbodies = q->nb[j];
    for (int i = 0; i < q->nb[j]; i++) sbodies[i] = body_copy(&q->b[j][i]);
    for (int i = 0; i < q->nf[j] && i < nfeats && q->fb[j]; i++) { feat_body[i] = q->fb[j][i]; feat_fail[i] = feat_stop[i] = 0; }
    bodies_show(sbodies, nsbodies); ub_sync();
}
/* a new op is made on the current bodies (the Extrude app's OK -> sld_extrude on the target's body, decomp/extrude/b1.c; the fillet app's
   sld_fillet, formats/solid_fillet.md 1): the earlier ops are not replayed - an op whose geometry changed is only marked (replace_ent ->
   mc_op_test_and_modify_entity, formats/chaining.md "Re-chaining at regeneration" 3) until the solid is regenerated. FS[0..NF) were made
   on TMP (the bodies after them, NT; taken) from BEFORE (taken); FBODY = each one's body. They are pushed, TMP becomes the bodies, and
   the undo record keeps both body lists (ours: Mastercam's undo of a solid op is NOT DECODED; undo / redo give back the bodies as they
   were, not a replay of the history). Returns the record's FeatPack (FS taken). */
FeatPack *feats_commit(ExFeat *fs, int nf, Body *before, int nbefore, Body *tmp, int nt, const int *fbody) {
    FeatPack *k = calloc(1, sizeof *k); struct FeatSnap *q = calloc(1, sizeof *q);
    if (!k || !q) { free(k); free(q); bodies_free(&before, &nbefore); bodies_free(&tmp, &nt); for (int i = 0; i < nf; i++) feat_push(&fs[i]); solids_rebuild(); return NULL; }
    q->b[0] = before; q->nb[0] = nbefore; q->nf[0] = nfeats < 4096 ? nfeats : 4096; q->fb[0] = malloc(sizeof(int) * (q->nf[0] + 1)); memcpy(q->fb[0], feat_body, sizeof(int) * q->nf[0]);
    for (int i = 0; i < nf; i++) { feat_push(&fs[i]); if (nfeats - 1 < 4096) { feat_body[nfeats - 1] = fbody ? fbody[i] : -1; feat_fail[nfeats - 1] = feat_stop[nfeats - 1] = feat_mark[nfeats - 1] = 0; } }
    bodies_free(&sbodies, &nsbodies); sbodies = tmp; nsbodies = nt;
    for (int i = 0; i < nf && fbody; i++) if (fbody[i] >= 0 && fbody[i] < nbefore && fbody[i] < nt) dirty_after_new_sld_op(1, fbody[i]);   /* an op on a body
                                                                    that was there: FUN_180267170's toolpath regeneration (cui_dirty.c) */
    q->nb[1] = nt; q->b[1] = malloc(sizeof(Body) * (nt ? nt : 1)); for (int i = 0; i < nt; i++) q->b[1][i] = body_copy(&tmp[i]);
    q->nf[1] = nfeats < 4096 ? nfeats : 4096; q->fb[1] = malloc(sizeof(int) * (q->nf[1] + 1)); memcpy(q->fb[1], feat_body, sizeof(int) * q->nf[1]);
    k->n = nf; k->f = fs; k->snap = q;
    bodies_show(sbodies, nsbodies); ub_sync();
    return k;
}
void solids_clear(void) {
    for (int i = 0; i < nfeats; i++) feat_free(&feats[i]);
    free(feats); feats = NULL; nfeats = 0;
    bodies_free(&sbodies, &nsbodies); scene_set_user_solids(NULL, 0); scene_set_user_edges(NULL, 0); ac_solids_set(NULL, 0); ub_sync();
    if (cui_hooks.solids_cleared) cui_hooks.solids_cleared();   /* mcamui: ex_mode = 0 */
}
void feat_push(const ExFeat *f) { feats = realloc(feats, sizeof(ExFeat) * (nfeats + 1)); feats[nfeats++] = feat_dup(f); }
void feat_pop(void) { if (nfeats) feat_free(&feats[--nfeats]); }
/* undo record (FeatPack): idx 0 = the features were added, 1 = they were removed (always the last ones),
   2 = the feature at position nd was replaced (edit; the pack holds the previous one - undo and redo swap) */
void feat_undo(URec *r, int undo) {
    if (r->idx == 2) {
        FeatPack *k = r->feat;
        if (k && k->n == 1 && r->nd >= 0 && r->nd < nfeats) { ExFeat t = feats[r->nd]; feats[r->nd] = k->f[0]; k->f[0] = t; }
        solids_rebuild(); return;
    }
    FeatPack *k = r->feat;
    if (r->idx == 0) { feats_pack_undo(k, undo); return; }   /* the features were added: the bodies before / after them (feats_commit) */
    int add = (r->idx == 0) != undo;
    for (int i = 0; i < k->n; i++) { if (add) feat_push(&k->f[i]); else feat_pop(); }
    solids_rebuild();
}

/* project lines: EXTRUDE <params> <nchains> ..., then XCHAIN <closed> <n> <ent rev>... <direction> per chain.
   The first 12 EXTRUDE fields keep their old meaning (type dist both reverse draft-angle-or-0 !draft-reverse thin
   thick thin_dir target nchains thick2); appended: method split draft draft_angle draft_reverse draft_ends trim
   single, then the name (rest of the line). XCHAIN appends the chain's direction (+1 / -1). */
void feats_write(FILE *f) {
    for (int i = 0; i < nfeats; i++) {
        if (feats[i].delb) { fprintf(f, "DELBODY %d\n", feats[i].p.target); continue; }   /* ours: a solid made here deleted (formats/solid_delete.md 9) */
        if (feats[i].prim) {                             /* PRIM type v0..v7 name (ours: a Bounding Box Block / Cylinder) */
            fprintf(f, feats[i].prim >= 100 ? "PRIM2 %d" : "PRIM %d", feats[i].prim);   /* PRIM2: the 16 values of a primitive in a frame */
            for (int k = 0; k < (feats[i].prim >= 100 ? 14 : 8); k++) fprintf(f, " %.17g", feats[i].pv[k]);
            fprintf(f, " %s\n", feats[i].name);
            if (feats[i].prim >= 100 && feats[i].pv[14] < 0) fprintf(f, "XPRIMC -1\n");   /* ours: the axis was negated (build_prim_op's C), after PRIM2 */
            if (feats[i].level || feats[i].color) fprintf(f, "XATTR %d %d\n", feats[i].level, feats[i].color);
            continue;
        }
        if (feats[i].fl) {                               /* ours: FILLET body whole radius overflow mitered propagate nf ne name, then FREC / EREC lines */
            const FilFeat *q = feats[i].fl;
            if (q->cham) fprintf(f, "CHAMFER %d %d %.17g ", q->cham, q->flip, q->d2); else fprintf(f, "FILLET ");
            fprintf(f, "%d %d %.17g %d %d %d %d %d %s\n", feats[i].p.target, q->whole, q->radius, q->overflow, q->mitered, q->propagate, q->nf, q->ne, feats[i].name);
            for (int k = 0; k < q->nf; k++) fprintf(f, "FREC %d %.17g %.17g %.17g\n", q->frec[k], q->fpt[k][0], q->fpt[k][1], q->fpt[k][2]);
            for (int k = 0; k < q->ne; k++) fprintf(f, "EREC %d %.17g %.17g %.17g\n", q->erec[k], q->ept[k][0], q->ept[k][1], q->ept[k][2]);
            if (FL_IS_PAT(q->cham)) fprintf(f, "XPAT %.17g %.17g %.17g %.17g %.17g %.17g %.17g %.17g\n", q->pat[0], q->pat[1], q->pat[2], q->pat[3], q->pat[4], q->pat[5], q->pat[6], q->pat[7]);
            if (q->cham == FL_TRIM) fprintf(f, "XPLANE %.17g %.17g %.17g %.17g %.17g %.17g\n", q->pl[0], q->pl[1], q->pl[2], q->pl[3], q->pl[4], q->pl[5]);
            if (q->cham == FL_TRIM && q->sub >= 2) fprintf(f, "XTRIM %d %d %d\n", q->sub, q->tent, q->parent);   /* ours: Trim to Surface/Sheet's type, tool, Use parent surface */
            if (q->cham == FL_DRAFT && q->sub) { fprintf(f, "XDRAFT %d", q->sub); for (int k = 0; k < 12; k++) fprintf(f, " %.17g", q->dpl[k]); fprintf(f, "\n"); }   /* ours: the Draft mode, direction and plane */
            if (q->cham == FL_VAR) {                     /* Variable Fillet (ours): XVAR type, then per edge XVRI k s r s r ... (formats/solid_fillet.md 12) */
                fprintf(f, "XVAR %d\n", q->vtype); int o = 0;
                for (int k = 0; k < q->ne && q->vrk; k++) { fprintf(f, "XVRI %d", q->vrk[k]); for (int j = 0; j < q->vrk[k]; j++) fprintf(f, " %.17g %.17g", q->vrs[o + j], q->vrr[o + j]); fprintf(f, "\n"); o += q->vrk[k]; }
            }
            if (q->cham == FL_FXF) fprintf(f, "XFXF %d %d %d %.17g %d %d %.17g %.17g %.17g\n", q->vtype, q->hold, q->n1, q->ratio, q->curv, q->help, q->hp[0], q->hp[1], q->hp[2]);   /* Face to Face (ours; the width in d2) */
            if (feats[i].level || feats[i].color) fprintf(f, "XATTR %d %d\n", feats[i].level, feats[i].color);
            continue;
        }
        const ExtrudeParams *p = &feats[i].p;
        fprintf(f, "EXTRUDE %d %.17g %d %d %.17g %d %d %.17g %d %d %d %.17g %d %d %d %.17g %d %d %d %d %s\n", p->type, p->dist, p->both, p->reverse, p->draft ? p->draft_ang : 0.0,
                !p->draft_rev, p->thin, p->thick, p->thin_dir, p->target, feats[i].nch, p->thick2,
                p->method, p->split, p->draft, p->draft_ang, p->draft_rev, p->draft_ends, p->trim, feats[i].single, feats[i].name);
        if (p->rev) { fprintf(f, "XREV %.17g %.17g %.17g %.17g %.17g %.17g %.17g %.17g", p->rax[0], p->rax[1], p->rax[2], p->rax[3], p->rax[4], p->rax[5], p->ra0, p->ra1);   /* a Revolve: the axis and the angles */
                      if (p->raxl > 0) fprintf(f, " %d %.17g", p->raxl - 1, p->raxt);   /* SPE-6: + the axis line (entity index) and its pick parameter */
                      fprintf(f, "\n"); }
        if (p->loft) fprintf(f, "XLOFT %d\n", p->ruled);   /* a Loft: Create as ruled */
        if (p->sweep) {                                  /* a Sweep's path chain */
            fprintf(f, "XSWEEP %d %d", feats[i].path.closed, feats[i].path.n);
            for (int k = 0; k < feats[i].path.n; k++) fprintf(f, " %d %d", feats[i].path.ent[k], feats[i].path.rev[k]);
            fprintf(f, "\n");
        }
        for (int c = 0; c < feats[i].nch; c++) {
            fprintf(f, "XCHAIN %d %d", feats[i].ch[c].closed, feats[i].ch[c].n);
            for (int k = 0; k < feats[i].ch[c].n; k++) fprintf(f, " %d %d", feats[i].ch[c].ent[k], feats[i].ch[c].rev[k]);
            fprintf(f, " %d\n", feats[i].cdir[c] < 0 ? -1 : 1);
        }
        /* ours (SOL-5d): the attributes the new body got at creation, after the feature's chains */
        if (feats[i].level || feats[i].color) fprintf(f, "XATTR %d %d\n", feats[i].level, feats[i].color);
    }
}
void feats_read(FILE *f) {
    char line[1 << 16]; ExFeat cur; int want = 0;
    memset(&cur, 0, sizeof cur);
    rewind(f);
    while (fgets(line, sizeof line, f)) {
        if (!strncmp(line, "DELBODY ", 8)) {               /* ours (feats_write) */
            if (want == 0 && cur.nch) { feat_push(&cur); feat_free(&cur); }
            ExFeat df; memset(&df, 0, sizeof df); df.delb = 1; df.p.target = atoi(line + 8);
            feat_push(&df);
            want = 0; feat_free(&cur); memset(&cur, 0, sizeof cur);
        } else if (!strncmp(line, "PRIM2 ", 6)) {
            if (want == 0 && cur.nch) { feat_push(&cur); feat_free(&cur); }
            ExFeat pf; memset(&pf, 0, sizeof pf); int pos = 0, off = 6, ok = 1, t = 0;
            if (sscanf(line + off, "%d%n", &t, &pos) == 1) { pf.prim = t; off += pos; } else ok = 0;
            for (int k = 0; k < 14 && ok; k++) { if (sscanf(line + off, "%lf%n", &pf.pv[k], &pos) != 1) ok = 0; else off += pos; }
            if (ok && pf.prim >= 100 && pf.prim <= 104) {
                char *nm = line + off; if (*nm == ' ') nm++;
                nm[strcspn(nm, "\r\n")] = 0; snprintf(pf.name, sizeof pf.name, "%s", nm);
                feat_push(&pf);
            }
        } else if (!strncmp(line, "PRIM ", 5)) {
            if (want == 0 && cur.nch) { feat_push(&cur); feat_free(&cur); }
            ExFeat pf; memset(&pf, 0, sizeof pf); int pos = 0;
            if (sscanf(line + 5, "%d %lf %lf %lf %lf %lf %lf %lf %lf%n", &pf.prim, &pf.pv[0], &pf.pv[1], &pf.pv[2], &pf.pv[3], &pf.pv[4], &pf.pv[5], &pf.pv[6], &pf.pv[7], &pos) == 9
                && (pf.prim == 15 || pf.prim == 17)) {
                char *nm = line + 5 + pos; if (*nm == ' ') nm++;
                nm[strcspn(nm, "\r\n")] = 0; snprintf(pf.name, sizeof pf.name, "%s", nm);
                feat_push(&pf);
            }
            want = 0; feat_free(&cur); memset(&cur, 0, sizeof cur);
        } else if (!strncmp(line, "EXTRUDE ", 8)) {
            if (want == 0 && cur.nch) { feat_push(&cur); feat_free(&cur); }
            memset(&cur, 0, sizeof cur); ExtrudeParams *p = &cur.p;
            int dir = 0, dout = 1, pos = 0; double dang = 0;
            int nf = sscanf(line + 8, "%d %lf %d %d %lf %d %d %lf %d %d %d %lf %d %d %d %lf %d %d %d %d%n", &p->type, &p->dist, &dir, &p->reverse, &dang, &dout, &p->thin, &p->thick, &p->thin_dir,
                            &p->target, &want, &p->thick2, &p->method, &p->split, &p->draft, &p->draft_ang, &p->draft_rev, &p->draft_ends, &p->trim, &cur.single, &pos);
            if (nf < 11 || want < 0 || want > 10000) want = 0;
            if (nf >= 20) {                                   /* this format */
                p->both = dir != 0;
                char *nm = line + 8 + pos; if (*nm == ' ') nm++;
                nm[strcspn(nm, "\r\n")] = 0; snprintf(cur.name, sizeof cur.name, "%s", nm);
            } else {                                          /* older lines: converted to the same geometry */
                if (nf == 11) { if (p->thin_dir == THIN_BOTH) p->thick /= 2; p->thick2 = p->thick; }   /* one thickness, Both = half each side */
                p->both = dir != 0; if (dir == 2) p->dist /= 2;  /* 2 = symmetric (Distance in total) = Both with half of it */
                p->method = EXM_DISTANCE; p->trim = 0;
                p->draft = dang > 0; p->draft_ang = dang > 0 ? dang : 5; p->draft_rev = !dout;
                p->split = 1; p->draft_ends = 1;                  /* the old draft tapered both halves from the chain plane and offset whole walls */
                p->legacy = 1; cur.single = 1;
                snprintf(cur.name, sizeof cur.name, "%s", ex_defname(p->type));
            }
            if (p->target < 0 && p->type != EX_CREATE) p->type = EX_CREATE;
            cur.ch = calloc(want ? want : 1, sizeof(Chain)); cur.cdir = calloc(want ? want : 1, sizeof(int));
        } else if (!strncmp(line, "FILLET ", 7) || !strncmp(line, "CHAMFER ", 8)) {       /* a Constant Fillet / Chamfer feature (feats_write) */
            if (want == 0 && cur.nch) { feat_push(&cur); feat_free(&cur); }
            want = 0; feat_free(&cur); memset(&cur, 0, sizeof cur);
            ExFeat ff; memset(&ff, 0, sizeof ff); FilFeat *q = calloc(1, sizeof *q); int pos = 0, nfr = 0, ner = 0, off = 7, okc = 1;
            if (line[0] == 'C') { int p0 = 0; okc = sscanf(line + 8, "%d %d %lf%n", &q->cham, &q->flip, &q->d2, &p0) == 3; off = 8 + p0; }   /* CHAMFER cham flip d2 + the fillet's fields */
            if (okc && sscanf(line + off, "%d %d %lf %d %d %d %d %d%n", &ff.p.target, &q->whole, &q->radius, &q->overflow, &q->mitered, &q->propagate, &nfr, &ner, &pos) == 8
                && nfr >= 0 && ner >= 0 && nfr < 100000 && ner < 100000) {
                char *nm = line + off + pos; if (*nm == ' ') nm++;
                nm[strcspn(nm, "\r\n")] = 0; snprintf(ff.name, sizeof ff.name, "%s", nm);
                q->frec = calloc(nfr + 1, sizeof(int)); q->erec = calloc(ner + 1, sizeof(int));
                q->fpt = calloc(nfr + 1, sizeof *q->fpt); q->ept = calloc(ner + 1, sizeof *q->ept);
                while ((q->nf < nfr || q->ne < ner) && fgets(line, sizeof line, f)) {
                    if (!strncmp(line, "FREC ", 5) && q->nf < nfr) { sscanf(line + 5, "%d %lf %lf %lf", &q->frec[q->nf], &q->fpt[q->nf][0], &q->fpt[q->nf][1], &q->fpt[q->nf][2]); q->nf++; }
                    else if (!strncmp(line, "EREC ", 5) && q->ne < ner) { sscanf(line + 5, "%d %lf %lf %lf", &q->erec[q->ne], &q->ept[q->ne][0], &q->ept[q->ne][1], &q->ept[q->ne][2]); q->ne++; }
                    else break;
                }
                if (q->cham == FL_TRIM && !q->sub) q->sub = 1;   /* a Trim by Plane (no XTRIM line) */
                ff.p.type = EX_CUT; ff.fl = q; feat_push(&ff);
            }
            filfeat_free(q);
        } else if (!strncmp(line, "XPAT ", 5) && nfeats > 0 && feats[nfeats - 1].fl) {   /* a Pattern's parameters */
            FilFeat *q = feats[nfeats - 1].fl; sscanf(line + 5, "%lf %lf %lf %lf %lf %lf %lf %lf", &q->pat[0], &q->pat[1], &q->pat[2], &q->pat[3], &q->pat[4], &q->pat[5], &q->pat[6], &q->pat[7]);
        } else if (!strncmp(line, "XVAR ", 5) && nfeats > 0 && feats[nfeats - 1].fl) {     /* a Variable Fillet's type; its XVRI lines follow, one per edge */
            FilFeat *q = feats[nfeats - 1].fl; sscanf(line + 5, "%d", &q->vtype);
            free(q->vrk); free(q->vrs); free(q->vrr); q->vrk = calloc(q->ne + 1, sizeof(int)); q->vrs = calloc(1, sizeof(double)); q->vrr = calloc(1, sizeof(double)); q->n1 = 0;   /* n1 counts the XVRI lines read */
        } else if (!strncmp(line, "XVRI ", 5) && nfeats > 0 && feats[nfeats - 1].fl && feats[nfeats - 1].fl->vrk) {
            FilFeat *q = feats[nfeats - 1].fl; char *p = line + 5, *e2; int k = (int)strtol(p, &e2, 10); p = e2;
            if (q->n1 < q->ne && k > 0 && k < 100000) {
                int tot = 0; for (int i = 0; i < q->n1; i++) tot += q->vrk[i];
                q->vrs = realloc(q->vrs, sizeof(double) * (tot + k + 1)); q->vrr = realloc(q->vrr, sizeof(double) * (tot + k + 1));
                for (int j = 0; j < k; j++) { q->vrs[tot + j] = strtod(p, &e2); p = e2; q->vrr[tot + j] = strtod(p, &e2); p = e2; }
                q->vrk[q->n1++] = k;
            }
        } else if (!strncmp(line, "XFXF ", 5) && nfeats > 0 && feats[nfeats - 1].fl) {     /* a Face to Face Fillet's fields */
            FilFeat *q = feats[nfeats - 1].fl; sscanf(line + 5, "%d %d %d %lf %d %d %lf %lf %lf", &q->vtype, &q->hold, &q->n1, &q->ratio, &q->curv, &q->help, &q->hp[0], &q->hp[1], &q->hp[2]);
        } else if (!strncmp(line, "XPLANE ", 7) && nfeats > 0 && feats[nfeats - 1].fl) {   /* a Trim by Plane's plane */
            FilFeat *q = feats[nfeats - 1].fl; sscanf(line + 7, "%lf %lf %lf %lf %lf %lf", &q->pl[0], &q->pl[1], &q->pl[2], &q->pl[3], &q->pl[4], &q->pl[5]);
        } else if (!strncmp(line, "XTRIM ", 6) && nfeats > 0 && feats[nfeats - 1].fl) {   /* a Trim to Surface/Sheet's tool */
            FilFeat *q = feats[nfeats - 1].fl; sscanf(line + 6, "%d %d %d", &q->sub, &q->tent, &q->parent);
        } else if (!strncmp(line, "XDRAFT ", 7) && nfeats > 0 && feats[nfeats - 1].fl) {   /* a Draft to Plane / Edge / Extrude */
            FilFeat *q = feats[nfeats - 1].fl; char *r = line + 7; q->sub = (int)strtol(r, &r, 10); for (int k = 0; k < 12; k++) q->dpl[k] = strtod(r, &r);
        } else if (!strncmp(line, "XPRIMC ", 7) && nfeats > 0 && feats[nfeats - 1].prim >= 100) {   /* feats_write: a primitive whose axis was negated */
            feats[nfeats - 1].pv[14] = atof(line + 7);
        } else if (!strncmp(line, "XATTR ", 6) && nfeats > 0) {   /* the last complete feature's level / colour (SOL-5d) */
            sscanf(line + 6, "%d %d", &feats[nfeats - 1].level, &feats[nfeats - 1].color);
        } else if (!strncmp(line, "XREV ", 5) && want > 0) {                       /* a Revolve's axis and angles (feats_write) */
            ExtrudeParams *p = &cur.p;
            int axl = -1; double axt = 0;
            int nr = sscanf(line + 5, "%lf %lf %lf %lf %lf %lf %lf %lf %d %lf", &p->rax[0], &p->rax[1], &p->rax[2], &p->rax[3], &p->rax[4], &p->rax[5], &p->ra0, &p->ra1, &axl, &axt);
            if (nr >= 8) p->rev = 1;
            p->raxl = 0; if (nr == 10 && axl >= 0) { int e = cam_load_ent_remap(axl); if (e >= 0 && e < F.nents && F.ents[e].type == E_LINE) { p->raxl = e + 1; p->raxt = axt; } }
        } else if (!strncmp(line, "XLOFT ", 6) && want > 0) { cur.p.loft = 1; cur.p.ruled = atoi(line + 6) != 0;
        } else if (!strncmp(line, "XSWEEP ", 7) && want > 0 && !cur.path.n) {      /* a Sweep's path (feats_write) */
            char *q = line + 7; Chain c; memset(&c, 0, sizeof c);
            c.closed = (int)strtol(q, &q, 10); c.n = (int)strtol(q, &q, 10);
            if (c.n <= 0 || c.n > 100000) { want = 0; continue; }
            c.ent = malloc(sizeof(int) * c.n); c.rev = malloc(sizeof(int) * c.n);
            for (int k = 0; k < c.n; k++) { c.ent[k] = cam_load_ent_remap((int)strtol(q, &q, 10)); c.rev[k] = (int)strtol(q, &q, 10); if (c.ent[k] < 0 || c.ent[k] >= F.nents) c.ent[k] = 0; }
            cur.path = c; cur.p.sweep = 1;
        } else if (!strncmp(line, "XCHAIN ", 7) && want > 0) {
            char *q = line + 7; Chain c; memset(&c, 0, sizeof c);
            c.closed = (int)strtol(q, &q, 10); c.n = (int)strtol(q, &q, 10);
            if (c.n <= 0 || c.n > 100000) { want = 0; continue; }
            c.ent = malloc(sizeof(int) * c.n); c.rev = malloc(sizeof(int) * c.n);
            for (int k = 0; k < c.n; k++) { c.ent[k] = cam_load_ent_remap((int)strtol(q, &q, 10)); c.rev[k] = (int)strtol(q, &q, 10); if (c.ent[k] < 0 || c.ent[k] >= F.nents) c.ent[k] = 0; }
            char *q2; long d = strtol(q, &q2, 10);
            cur.cdir[cur.nch] = q2 != q && d < 0 ? -1 : 1;
            cur.ch[cur.nch++] = c;
            if (--want == 0) { feat_push(&cur); feat_free(&cur); }
        }
    }
    feat_free(&cur);
}
