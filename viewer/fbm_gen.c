/* fbm_gen.c - FBM Drill, holes -> arcs -> preview operations (decomp/mcmill_all.c, "mm l.N"); see fbm_gen.h.
   Refused as NOT DECODED / not ported: a chamfer at a through hole's bottom (made from the reversed plane), one spot drill for all, deep
   drilling that applies (FUN_1800ac5d0), circle mill / block drill, tools with a pilot size (FUN_1800fda70's other half), the hole map's user
   entries, views other than one. */
#include "fbm_gen.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int refuse(FbmToolsCtx *c, const char *s) { snprintf(c->err, sizeof c->err, "FBM Drill: %s", s); return -1; }
/* InitArc FUN_1800aa410, mm l.116741: the arc's geometry from a hole */
static FbmSarc ordered(FbmSarc s)
{
    if (s.z1 < s.z2) { double t = s.z1; s.z1 = s.z2; s.z2 = t; t = s.ext1; s.ext1 = s.ext2; s.ext2 = t; t = s.zmax; s.zmax = s.zmin; s.zmin = t; t = s.len1; s.len1 = s.len2; s.len2 = t; t = s.ang1; s.ang1 = s.ang2; s.ang2 = t; }
    return s;
}
static void init_arc(FbmGArc *a, const FbmSarc *s0, int parent, int idx, int type, int kind, double tip)
{
    FbmSarc s = ordered(*s0); memset(a, 0, sizeof *a); a->s = s; a->s.ext1 = s0->ext1; a->s.ext2 = s0->ext2;   /* its copy of the hole keeps the extents unswapped */
    a->parent = parent; a->idx = idx; a->a.kind = kind; a->a.type = type; a->a.tip = tip; a->a.d = 2 * s.r; a->a.blind = s.blind; a->a.x = s.x; a->a.y = s.y;
    a->a.top = s.z1; a->a.bot = s.z2; a->a.depth = fabs(s.z1 - s.z2); a->ext = s.ext1; a->a.ext_top = s.zmax; a->len1 = a->a.len1 = s.len1; a->a.len2 = s.len2;
}
static int add_arc(FbmGen *g, const FbmGArc *a) { g->arc = realloc(g->arc, sizeof *g->arc * (size_t)(g->narc + 1)); g->arc[g->narc] = *a; g->arc[g->narc].a.id = g->next_id++; return g->narc++; }
static FbmGArc *by_id(FbmGen *g, int id) { for (int i = 0; i < g->narc; i++) if (g->arc[i].a.id == id) return &g->arc[i]; return NULL; }
static int idx_by_id(FbmGen *g, int id) { for (int i = 0; i < g->narc; i++) if (g->arc[i].a.id == id) return i; return -1; }
/* GetPreDrillDiameters FUN_1800fda70 (mm l.177823) for a drilled hole (hole type 1, kind 1) whose tool has no pilot size */
static int predrill(FbmToolsCtx *c, const FbmGenOpts *o, const FbmGArc *a, double *out, int max)
{
    int ti = fbm_tool_find(c, a->a.tool), n = 0; if (ti < 0 || a->a.kind != 1) return 0;
    const double tol = c->tol, dt = c->o.dia_tol, D = c->t[ti].d, stl = o->stl && o->stl_v > tol ? o->stl_v : 0;
    double lim = D - (stl <= dt ? dt + tol : stl * 2), last = -1, inc = o->pre_inc <= dt ? dt + tol : o->pre_inc;
    if (lim > tol) {
        double q = o->pre_min < 0 ? 0 : o->pre_min;
        for (; q <= lim && n < max; q += inc) { out[n++] = q; last = q; }
        if (stl > tol && last < lim - tol && n < max) out[n++] = lim;
        if (c->t[ti].type != 10) for (int i = 0; i < n; i++) if (D - tol <= out[i] || fabs(out[i] - D) <= dt) { memmove(out + i, out + i + 1, sizeof *out * (size_t)(n - i - 1)); n--; i--; }
        if (o->pilot_only) n = 0;                                     /* only the tool's pilot size counts, and it has none */
        double top = a->a.d - (dt <= tol ? tol : dt);
        for (int i = 0; i < n; i++) if (top < out[i]) { memmove(out + i, out + i + 1, sizeof *out * (size_t)(n - i - 1)); n--; i--; }
    } else n = 0;
    return n;
}
static int n_conf, conf[4096], conf_fl[4096];                         /* tools +0x118: the root arcs in conflict, their flags +0xd4 */
static int find_conf(const FbmGArc *a, int mask) { int r = a->parent > 0 ? a->parent : a->a.id; for (int i = 0; i < n_conf; i++) if (conf[i] == r && (!mask || (conf_fl[i] & mask))) return i; return -1; }   /* FUN_1800fbaa0 */
static int in_conf(FbmGen *g, const FbmGArc *a) { (void)g; return find_conf(a, 0) >= 0; }
static void add_conf(const FbmGenOpts *o, const FbmGArc *a, int fl)  /* FUN_1800fb230, mm l.175825 */
{
    if (!o->spot) fl &= ~0x20;
    if (!o->pre) fl &= ~8;
    if (!fl) return;
    int i = find_conf(a, 0);
    if (i >= 0) conf_fl[i] |= fl;
    else if (n_conf < 4096) { conf[n_conf] = a->parent > 0 ? a->parent : a->a.id; conf_fl[n_conf++] = fl; }
}

static double tip_of_tool(const FbmToolsCtx *c, const FbmTool *t) { return t->type == 3 && t->tip >= c->tol ? fbm_tip_len(c, t->d, t->tip) : 0; }   /* FUN_1800fe930, drills */
static void level(FbmGOp *p, int k, double v, double tol)
{
    if (v < tol - 1e38) return;
    for (int i = 0; i < p->nlv[k]; i++) if (fabs(p->lv[k][i] - v) <= tol) return;
    if (p->nlv[k] >= 64) return;
    int i = p->nlv[k]++; while (i > 0 && (k < 3 ? p->lv[k][i - 1] < v : p->lv[k][i - 1] > v)) { p->lv[k][i] = p->lv[k][i - 1]; i--; }
    p->lv[k][i] = v;                                                   /* FUN_1800b4c50, mm l.125541 */
}
/* FUN_1800a9cb0, mm l.116380: the hole's top with its cone, and its extent's */
static double top_of(const FbmToolsCtx *c, const FbmGArc *a, double *ext)
{
    int grp = a->comb && a->a.top < a->ctop; double z = grp ? a->ctop : a->a.top; *ext = grp ? a->cext : a->ext;
    return a->len1 > c->tol ? z + a->len1 : z;
}
/* CalculateDrillDepths FUN_1800a1080, mm l.108738 (the Top plane at the world origin: a plane's origin shifts method 2) */
static void depths(FbmToolsCtx *c, const FbmGenOpts *o, FbmGen *g, FbmGOp *p, FbmGArc *a)
{
    double own, all = -1e38, stk = -1e38;
    { double z = top_of(c, a, &own); if (own <= z) own = z; }
    for (int i = 0; i < g->narc; i++) {
        const FbmGArc *q = &g->arc[i];
        if (stk < q->a.ext_top) stk = q->a.ext_top;                    /* FUN_1800a9980: no stock here (FUN_1800a1020 = -1e38) */
        if (q->a.type != 7 && fabs(q->a.x - a->a.x) <= c->tol && fabs(q->a.y - a->a.y) <= c->tol) { double e, z = top_of(c, q, &e); if (all < z) all = z; if (all < e) all = e; }   /* FUN_1800a8c60 */
    }
    a->topstk = stk; if (all > stk) all = stk;
    if (own > stk) own = stk;
    for (int k = 0; k < 2; k++) {
        double v = k ? o->ret : o->clr; int m = k ? o->ret_m : o->clr_m, inc = k ? o->ret_inc : o->clr_inc;
        switch (m) { case 0: v += a->a.ext_top; break; case 1: v += stk; break; case 2: if (inc) v += a->a.ext_top; break; case 3: v += own; break; case 4: v += all; break; default: v += a->a.ext_top; }
        *(k ? &a->ret : &a->clr) = v;
    }
    if (o->clr_inc == o->ret_inc && a->clr < a->ret) { a->clr = a->ret; if (c->msg) c->msg(c, "CFBM_Drill::CalculateDrillDepths() - clearance adusted to retract level"); }
    a->depth = a->a.bot;
    int ti = fbm_tool_find(c, p->tool); if (ti < 0) return;
    const FbmTool *t = &c->t[ti];
    if (p->kind == 4) return;
    if (p->kind != 3 && a->parent > 0) { int r = idx_by_id(g, a->parent); int ty = r >= 0 ? g->arc[r].a.type : 0; if (ty == 6 || ty == 8 || ty == 10) return; }   /* mm l.109310 */
    if (p->kind == 3) { double sd, sdia; fbm_spot_depth(c, &a->a, t->tip, &sd, &sdia); if (a->a.bot <= all - sd) a->depth = all - sd; return; }
    int on = a->a.blind ? c->o.blind.on : c->o.thru.on, brk = a->a.blind ? c->o.blind.brk : c->o.thru.brk, mode = a->a.blind ? c->o.blind.mode : c->o.thru.mode;
    if (on) {
        a->depth -= tip_of_tool(c, t);
        if ((!a->a.blind || c->tol <= a->a.len2) && brk) a->depth -= mode == 0 ? (a->a.blind ? c->o.blind.dist : c->o.thru.dist) : mode == 1 ? (a->a.blind ? c->o.blind.pct : c->o.thru.pct) / 100.0 * t->d : 0;
    }
}
static int cmp_d(const FbmGArc *a, const FbmGArc *b, double tol) { return fabs(a->a.d - b->a.d) < tol ? 0 : a->a.d < b->a.d ? -1 : 1; }

static int is_spot(int t) { return t == 2; }                          /* FUN_180111c80 (its one-tool case refused) */
static int clears(FbmToolsCtx *c, const FbmGArc *a, double d) { FbmArc q = a->a; if (a->hz > q.top) q.top = a->hz; return !c->interferes(c, &q, d); }
/* GetSpotDrill FUN_180109170, mm l.186723 (the arguments the decompiler drops: the disassembly 180109371.. 180109a21): the tool's index or -1 */
static int spot_drill(FbmToolsCtx *c, const FbmGenOpts *o, FbmGArc *const *arc, int n)
{
    const double tol = c->tol; int *cand, nc = 0, sel = -1, big = -1; double md = -1e38, mw = -1e38, hi = -1e38, lo = 1e38;
    if (!o->spot) return -1;
    for (int i = 0; i < c->n; i++) nc += is_spot(c->t[i].type);
    if (!nc && c->o.create) {                                          /* none at all: one is made (only when some hole wants a smaller one than the largest: mm l.187316) */
        for (int i = 0; i < n; i++) { double sd, w; fbm_spot_depth(c, &arc[i]->a, 90, &sd, &w); if (md < sd) md = sd; if (mw < w) mw = w; }
        double d = mw; int k = -1;
        for (int i = 0; i < n; i++) { double q = fbm_need_dia(c, &arc[i]->a, mw, 1, 0); if (q > tol && q < d) { d = q; k = i; } }
        if (k < 0) { if (c->msg) c->msg(c, "CFBM_Tools::GetSpotDrill() - cannot determine spot drill dia!"); return -1; }
        if (c->create(c, 2, d, -1, md, 90, 0) < 0) { if (c->msg) c->msg(c, "CFBM_Tools::GetSpotDrill() - cannot create spot drill!"); return -1; }
        nc = 1;
    }
    if (!nc) { if (c->msg) c->msg(c, "CFBM_Tools::GetSpotDrill() - no spot drills exist!"); return -1; }
    cand = malloc(sizeof *cand * (size_t)(c->n + 1)); nc = 0;
    for (int i = 0; i < c->n; i++) if (is_spot(c->t[i].type)) { int j = nc++; while (j > 0 && c->t[cand[j - 1]].d > c->t[i].d) { cand[j] = cand[j - 1]; j--; } cand[j] = i; }   /* FUN_1801102c0 */
    md = mw = -1e38;
    for (int k = 0; k < nc; k++) {
        const FbmTool *t = &c->t[cand[k]]; if (big < 0 || t->d > c->t[big].d) big = cand[k];
        for (int i = 0; i < n; i++) { double sd, w; fbm_spot_depth(c, &arc[i]->a, t->tip, &sd, &w); if (md < sd) md = sd; if (mw < w) mw = w; if (arc[i]->a.top > hi) hi = arc[i]->a.top; if (arc[i]->a.top < lo) lo = arc[i]->a.top; }
    }
    for (int k = 0; k < nc && sel < 0; k++) if (mw - tol <= c->t[cand[k]].d) sel = cand[k];
    free(cand);
    if (sel >= 0) sel = c->topart(c, sel, -1);
    else if (c->o.create) {
        double d = 1e38; int ok = 0;
        for (int i = 0; i < n; i++) {
            if (i > 0 && fabs(arc[i]->a.d - arc[i - 1]->a.d) < tol) continue;
            double q = fbm_need_dia(c, &arc[i]->a, mw, 1, 0); if (q < d && q > tol) { d = q; ok = 1; }
        }
        if (ok) sel = c->create(c, 2, d, 0, fabs(hi - lo) + md + fbm_tip_len(c, d, 90), 90, 0);
    }
    if (sel < 0) sel = big;
    if (sel < 0) return -1;
    double mind = c->t[sel].d, r = mind;
    for (int i = 0; i < n; i++) {
        while (!clears(c, arc[i], r)) {
            sel = fbm_tool_below(c, c->t[sel].type, fbm_src_mask(c), c->t[sel].d);
            if (sel < 0) {                                             /* no smaller one: the holes it does not fit are in conflict (0x20) */
                for (int k = 0; k < n; k++) if (!clears(c, arc[k], mind)) { int q = find_conf(arc[k], 0); if (q >= 0) conf_fl[q] |= 0x20; else add_conf(o, arc[k], 0x20); }
                return -1;
            }
            r = c->t[sel].d; if (r < mind) mind = r;
        }
        if (!is_spot(c->t[sel].type)) return -1;
        sel = c->topart(c, sel, -1); if (sel < 0) return -1;
    }
    return sel;
}
static int cmp_gd(const void *a, const void *b) { double x = *(const double *)a, y = *(const double *)b; return x < y ? -1 : x > y; }
/* InitSpotOperations FUN_1800af1f0, mm l.120793 (one plane) */
static void spot_ops(FbmToolsCtx *c, const FbmGenOpts *o, FbmGen *g)
{
    const double tol = c->tol; int n = g->narc, nr = 0, nb = 0, flagged = 0, m = 0;
    FbmGArc **all = malloc(sizeof *all * (size_t)(n + 1)); int *root = malloc(sizeof(int) * (size_t)(n + 1)), *bad = malloc(sizeof(int) * (size_t)(n + 1));
    for (int i = 0; i < n_conf; ) { conf_fl[i] &= ~0x20; if (!conf_fl[i]) { n_conf--; memmove(conf + i, conf + i + 1, sizeof *conf * (size_t)(n_conf - i)); memmove(conf_fl + i, conf_fl + i + 1, sizeof *conf_fl * (size_t)(n_conf - i)); } else i++; }   /* FUN_180100280 */
    for (int i = 0; i < n; i++) all[i] = &g->arc[i];
    spot_drill(c, o, all, n);                                           /* FUN_1800a1e10: over every arc, for the conflicts (and the tool it may make) */
    for (int i = 0; i < n_conf; i++) flagged += (conf_fl[i] & 0x20) != 0;
    if (!o->spot || g->nop < 1) { free(all); free(root); free(bad); return; }
    for (int i = 0; i < g->nop; i++) if (g->op[i].kind == 1 || g->op[i].kind == 2 || g->op[i].kind == 5)
        for (int j = 0; j < g->op[i].narc; j++) {                       /* FUN_1800a81b0 */
            const FbmGArc *a = &g->arc[g->op[i].arc[j]]; int r = idx_by_id(g, a->parent < 1 || a->a.kind == 1 ? a->a.id : a->parent), k;
            if (r < 0) continue;
            for (k = 0; k < nr && root[k] != r; k++) ;
            if (k == nr) root[nr++] = r;
        }
    if (flagged) { int q = 0; for (int i = 0; i < nr; i++) if (find_conf(&g->arc[root[i]], 0x20) >= 0) bad[nb++] = root[i]; else root[q++] = root[i]; nr = q; }
    /* SortArcsForSpotDrilling FUN_1800b71e0: the arc with the highest top at each place */
    int *used = calloc((size_t)(nr + 1), sizeof *used);
    for (int i = 0; i < nr; i++) {
        if (used[i]) continue;
        int b = i;
        for (int j = i + 1; j < nr; j++) { const FbmGArc *p = &g->arc[root[i]], *q = &g->arc[root[j]]; if (used[j] || hypot(p->a.x - q->a.x, p->a.y - q->a.y) > tol) continue; used[j] = 1; if (g->arc[root[b]].a.top < q->a.top) b = j; }
        all[m++] = &g->arc[root[b]];
    }
    free(used);
    if (m) {
        int ti = spot_drill(c, o, all, m);
        if (ti < 0) { if (c->msg) c->msg(c, "CFBM_Drill::InitSpotOperations () - no tool defined!"); }
        else if (!(c->t[ti].src & fbm_src_mask(c))) refuse(c, "a spot drill whose source (part / library) is switched off is NOT DECODED");   /* FUN_1801066e0 then picks another */
        else {
            int *done = calloc((size_t)m, sizeof *done), *grp = malloc(sizeof(int) * (size_t)m); double *dia = malloc(sizeof(double) * (size_t)m);
            for (;;) {                                                  /* the depth pairs, the lowest top first */
                int b = -1, k = 0, nd = 0; for (int i = 0; i < m; i++) if (!done[i] && (b < 0 || all[i]->a.top < all[b]->a.top)) b = i;
                if (b < 0) break;
                const FbmArc r = all[b]->a;
                for (int i = 0; i < m; i++) { const FbmArc *q = &all[i]->a; if (!done[i] && fabs(q->top - r.top) < tol && fabs(q->bot - r.bot) < tol && q->blind == r.blind) { done[i] = 1; grp[k++] = i; } }
                for (int i = 0; i < k; i++) { int j; for (j = 0; j < nd && !(fabs(dia[j] - all[grp[i]]->a.d) < tol); j++) ; if (j == nd) dia[nd++] = all[grp[i]]->a.d; }
                qsort(dia, (size_t)nd, sizeof *dia, cmp_gd);
                for (int q = 0; q < nd; q++) {
                    FbmGOp p; memset(&p, 0, sizeof p); p.kind = 3; p.tool = c->t[ti].id; p.tool_d = c->t[ti].d; p.arc = malloc(sizeof(int) * (size_t)k);
                    for (int i = 0; i < k; i++) if (fabs(dia[q] - all[grp[i]]->a.d) < tol) p.arc[p.narc++] = (int)(all[grp[i]] - g->arc);
                    if (!p.narc) { free(p.arc); continue; }
                    g->op = realloc(g->op, sizeof *g->op * (size_t)(g->nop + 1)); memmove(g->op + 1, g->op, sizeof *g->op * (size_t)g->nop++); g->op[0] = p;
                }
            }
            free(done); free(grp); free(dia);
        }
        for (int i = 0; i < nb; i++) add_conf(o, &g->arc[bad[i]], g->arc[bad[i]].a.flags | 0x20);
    }
    free(all); free(root); free(bad);
}
/* FUN_1800a5b00 (mm l.112599): does the chamfer tool, diameter D and angle TIP with its full width at Z, cut into another hole here? The
   first such hole's id (arc +0x208), 0 = none */
static int chamfer_hits(const FbmToolsCtx *c, const FbmGen *g, const FbmGArc *h, double D, double tip, double Z)
{
    const double tol = c->tol, dl = fbm_tip_len(c, D, tip), t = tan((90.0 - tip * 0.5) * 0.01745329251994329); int hits = 0, skip = -1;
    #define HERE(q) ((q)->a.type != 7 && (q)->a.type != 9 && fabs((q)->a.x - h->a.x) <= tol && fabs((q)->a.y - h->a.y) <= tol)
    #define BITES(T, dia) (D * 0.5 - fabs(Z - (T)) / t > (dia) * 0.5 && D * 0.5 - fabs(Z - (T)) / t - (dia) * 0.5 > tol)
    if (h->a.blind && Z - dl < h->a.bot) {
        skip = h->a.id; int k = -1; double T = 0;                      /* FUN_1800a44c0: the hole that begins at this one's bottom */
        for (int i = 0; i < g->narc && k < 0; i++) {
            const FbmGArc *q = &g->arc[i]; if (!HERE(q) || q->a.id == h->a.id) continue;
            double m = fabs(q->s.len1) >= tol && fabs(q->s.ang1) >= tol && fbm_tip_len(c, 2 * q->s.r, q->s.len1) > tol ? q->a.top + q->len1 : q->a.top;
            if (fabs(q->a.top - h->a.bot) < tol) { k = i; T = q->a.top; } else if (fabs(m - h->a.bot) < tol) { k = i; T = m; }
        }
        if (k < 0 || BITES(T, g->arc[k].a.d)) hits = k < 0 ? h->a.id : g->arc[k].a.id;
    }
    for (int i = 0; i < g->narc; i++) { const FbmGArc *q = &g->arc[i]; if (HERE(q) && q->a.id != skip && q->a.top < Z && q->a.bot < Z && BITES(q->a.top, q->a.d)) { if (!hits) hits = q->a.id; } }
    #undef HERE
    #undef BITES
    return hits;
}
/* InitChamferArc FUN_1800ab8e0, mm l.117736: the chamfer at the hole's top; 0 = none */
static int chamfer_arc(FbmToolsCtx *c, FbmGen *g, const FbmGArc *h, FbmGArc *out)
{
    const double tol = c->tol, A = -h->s.ang1; FbmSarc s = h->s;
    if (!(s.len1 > 0 && s.ang1 < 0)) return 0;                          /* FUN_18010eb30 */
    double Do = tan(A * 0.5 * 0.01745329251994329) * s.len1 * 2.0 + h->a.d, tl = fbm_tip_len(c, Do, A), dt = fbm_need_dia(c, &h->a, Do, 0, 1);
    if (dt < Do - tol) { if (c->msg) c->msg(c, "CFBM_Drill::InitChamferArc() - unable to get chamfer dia for top chamfer"); return 0; }
    s.z1 += s.len1; s.z2 = s.z1 - tl; s.blind = 0; s.r = Do * 0.5; s.ang1 = s.ang2 = s.len1 = s.len2 = 0;
    if (tol < dt - Do) { s.z1 += fbm_tip_len(c, dt - Do, A); s.r = dt * 0.5; }
    init_arc(out, &s, h->a.id, h->idx, 7, 4, A); out->dia2 = Do;
    FbmArc *list = malloc(sizeof *list * (size_t)(g->narc + 1)); for (int j = 0; j < g->narc; j++) list[j] = g->arc[j].a;
    fbm_assign_tool(c, &out->a, 9, Do, list, g->narc); free(list);
    fbm_conflict(c, &out->a, NULL);
    int hits = chamfer_hits(c, g, h, s.r * 2.0, A, out->a.top);
    if (hits) { out->warn = hits; out->a.flags |= 0x10; }   /* FUN_18010efe0 */
    return 1;
}
/* FUN_1800a5b00 (mm l.112599) as the hole loop calls it: the first hole here whose top is still inside the cone of diameter D, angle TIP at height Z */
static int arc_in_cone(const FbmToolsCtx *c, const FbmGArc *a, const FbmArc *list, int n)
{
    double t = tan((90.0 - a->s.ang2 * 0.5) * 0.01745329251994329);
    for (int i = 0; i < n; i++) {
        const FbmArc *q = &list[i]; if (fabs(q->x - a->a.x) > c->tol || fabs(q->y - a->a.y) > c->tol || !(q->bot < a->a.bot && q->top < a->a.bot)) continue;
        double r = a->a.d * 0.5 - fabs(a->a.bot - q->top) / t;
        if (q->d * 0.5 < r && r - q->d * 0.5 > c->tol) return i;
    }
    return -1;
}

/* FUN_1800a8e20 (mm l.115534) without the milled holes and the hole map: a flat blind hole over a smaller hole here is a counterbore (6) */
static int hole_type(const FbmToolsCtx *c, const FbmSarc *s, int n, int i)
{
    const double tol = c->tol; double best = 0; int k = -1; const FbmSarc *a = &s[i];
    for (int j = 0; j < n; j++) {                                        /* FUN_1800a86b0, mm l.115085 */
        const FbmSarc *q = &s[j]; if (!(q->r <= tol + a->r) || hypot(q->x - a->x, q->y - a->y) > tol) continue;
        if ((tol <= fabs(a->z1 - q->z1) || tol <= fabs(a->r - q->r)) && q->z1 <= a->z1 && best < q->r) { best = q->r; k = j; }
    }
    return a->blind && fabs(a->len2) < tol && k >= 0 ? 6 : 1;
}
int fbm_gen(FbmToolsCtx *c, const FbmGenOpts *o, const FbmSarc *s0, int n, FbmGen *g)
{
    const double tol = c->tol; memset(g, 0, sizeof *g); g->next_id = 1; n_conf = 0; c->err[0] = 0;
    if (o->spot && c->spot_one) return refuse(c, "one spot drill for all holes is NOT DECODED yet");
    if (o->cm1 || o->cm2 || o->cm3 || o->blk || o->hbore) return refuse(c, "circle mill, helix bore and block drill holes are NOT DECODED");
    if (o->pre && (!c->o.create || o->pre_min <= tol)) return refuse(c, "pre-drilling from existing tools only / without a minimum diameter is NOT DECODED yet");
    for (int i = 0; i < n; i++) { FbmSarc q = ordered(s0[i]); if (o->chamfers && q.len2 > 0 && q.ang2 < 0 && !q.blind) return refuse(c, "a chamfer at the bottom of a through hole (made from the reversed plane) is NOT DECODED yet"); }
    FbmSarc *s = malloc(sizeof *s * (size_t)(unsigned)(n + 1)); memcpy(s, s0, sizeof *s * (size_t)(unsigned)n);
    FbmArc *init = calloc((size_t)(unsigned)n + 1, sizeof *init); int *chm = malloc(sizeof(int) * (size_t)(unsigned)(n + 1)), nchm = 0;
    for (int i = 0; i < n; i++) { FbmGArc a; init_arc(&a, &s[i], 0, i, 1, 1, 0); init[i] = a.a; init[i].id = g->next_id++; }   /* local_eb8 */
    for (int i = 0; i < n; i++) {                                       /* mm l.117159 */
        double cone = s[i].len2 > 0 && s[i].ang2 > 0 ? fbm_tip_len(c, 2 * s[i].r, s[i].ang2) : -1, tip;
        int b23 = !s[i].blind;
        if (cone > 0) {
            FbmGArc q; init_arc(&q, &s[i], 0, i, 1, 1, 90); int below = -1;
            if (q.s.len2 > 0 && q.s.ang2 > 0)                           /* GetArcBelowChamfer FUN_1800a71a0: the hole whose top is the cone's lower end */
                for (int j = 0; j < n && below < 0; j++) if (fabs(init[j].x - q.a.x) <= tol && fabs(init[j].y - q.a.y) <= tol && fabs(init[j].top - (q.a.bot - q.s.len2)) < tol) below = j;
            int in = arc_in_cone(c, &q, init, n); FbmSarc *cut = NULL;
            if (below < 0 || s[below].blind) b23 = s[i].len2 + tol < cone ? 0 : in < 0;
            else { b23 = in < 0; if (b23) cut = &s[below]; }
            if (in < 0) { if (cut) cut->ang1 = cut->len1 = 0; }        /* that hole's chamfer is this one's cone */
            else b23 = 0;
        }
        if (!s[i].blind || cone >= 0) tip = !b23 ? 0 : s[i].blind ? s[i].ang2 : -1;
        else tip = 0;
        FbmGArc a; int ty = hole_type(c, s, n, i); init_arc(&a, &s[i], 0, i, ty, 1, tip);
        fbm_assign_tool(c, &a.a, ty == 6 ? 10 : 3, ty == 6 ? -1 : 2 * s[i].r - (c->o.dia_tol + tol), init, n);
        if (!c->err[0]) { int ti = fbm_tool_find(c, a.a.tool); if (ti >= 0 && c->t[ti].pilot > tol) refuse(c, "drilling with a tool that has a pilot diameter is NOT DECODED yet"); }
        if (c->err[0]) { free(init); free(s); free(chm); return -1; }
        fbm_conflict(c, &a.a, NULL); int k = add_arc(g, &a);
        if (o->chamfers && ((s[i].len1 > 0 && s[i].ang1 < 0) || (s[i].len2 > 0 && s[i].ang2 < 0 && !s[i].blind))) chm[nchm++] = k;
    }
    free(init); free(s);
    for (int i = 0; i < nchm; i++) { FbmGArc a, h = g->arc[chm[i]]; if (chamfer_arc(c, g, &h, &a)) add_arc(g, &a); }   /* mm l.117405 */
    free(chm); if (c->err[0]) return -1;
    if (o->deep) for (int i = 0; i < g->narc; i++) if (g->arc[i].a.type == 1 && o->deep_ratio <= g->arc[i].a.depth / g->arc[i].a.d) return refuse(c, "deep drilling is NOT DECODED yet");
    if (o->pre) for (int i = 0, n0 = g->narc; i < n0; i++) if (g->arc[i].a.flags == 0) {             /* PreDrill FUN_1800aec80, mm l.120468 */
        double dia[256]; int nd = predrill(c, o, &g->arc[i], dia, 256);
        FbmSarc p = g->arc[i].s; int par = g->arc[i].a.id; double D = g->arc[i].a.d;
        for (int k = 0; k < nd; k++) {
            if (k > 0 && !(dia[k - 1] + tol < D)) continue;
            p.r = dia[k] * 0.5; FbmGArc a; init_arc(&a, &p, par, g->arc[i].idx, 1, 2, 118.0);
            FbmArc *list = malloc(sizeof *list * (size_t)g->narc); for (int j = 0; j < g->narc; j++) list[j] = g->arc[j].a;
            fbm_assign_tool(c, &a.a, 3, -1, list, g->narc); free(list);
            if (c->err[0]) return -1;
            fbm_conflict(c, &a.a, NULL); a.a.thr = 0; a.pre = 1; add_arc(g, &a);
        }
    }
    for (int i = 0; i < g->narc; i++) { g->arc[i].hz = -1e38; for (int j = 0; j < g->narc; j++) if (hypot(g->arc[i].a.x - g->arc[j].a.x, g->arc[i].a.y - g->arc[j].a.y) <= tol && g->arc[j].a.top > g->arc[i].hz) g->arc[i].hz = g->arc[j].a.top; }   /* FUN_1800ac320 */
    /* CombineCoaxialArcs FUN_1800a1ed0, mm l.109435: of arcs of one size at one place the highest pre-drill arc goes, the deepest takes the group's top */
    for (int i = 0; i < g->narc; i++) {
        FbmGArc *a = &g->arc[i]; if (a->used) continue;
        int cnt = 0, hi = -1, lw = -1; double z = -1e38, zl = 1e38;
        for (int j = 0; j < g->narc; j++) { FbmGArc *b = &g->arc[j]; if (b->used || fabs(a->a.d - b->a.d) > tol || hypot(a->a.x - b->a.x, a->a.y - b->a.y) > tol) continue; cnt++; b->used = 1; if (b->a.bot < zl) { zl = b->a.bot; lw = j; } if (z < b->a.top) { z = b->a.top; hi = j; } }
        if (cnt > 1 && hi >= 0 && lw >= 0) {
            FbmGArc *H = &g->arc[hi], *L = &g->arc[lw];
            if (H->a.kind == 2) H->kept = -1;
            L->comb = 1; L->ctop = H->a.top; L->cext = H->ext;
            if (H->a.kind == 1 && L->a.kind == 2) L->a.kind = 1;
        }
    }
    { int m = 0; for (int i = 0; i < g->narc; i++) if (g->arc[i].kept >= 0) g->arc[m++] = g->arc[i]; g->narc = m; }
    if (g->narc < 1) return -1;

    /* FUN_1800b66d0 / FUN_1800b6cc0: by diameter, then grouped by tool in that order */
    FbmGArc *w = malloc(sizeof *w * (size_t)(unsigned)g->narc); int m = 0;
    for (int i = 0; i < g->narc; i++) g->arc[i].used = 0;
    for (;;) {
        int k = -1; for (int i = 0; i < g->narc; i++) if (!g->arc[i].used && (k < 0 || g->arc[i].a.d < g->arc[k].a.d)) k = i;
        if (k < 0) break;
        FbmGArc r = g->arc[k]; for (int i = 0; i < g->narc; i++) if (!g->arc[i].used && cmp_d(&g->arc[i], &r, tol) == 0) { g->arc[i].used = 1; w[m++] = g->arc[i]; }
    }
    memcpy(g->arc, w, sizeof *w * (size_t)m); for (int i = 0; i < m; i++) g->arc[i].used = 0;
    { int q = 0; for (int i = 0; i < m; i++) if (!g->arc[i].used) for (int j = i; j < m; j++) if (!g->arc[j].used && (j == i || g->arc[j].a.tool == g->arc[i].a.tool)) { if (j != i) g->arc[j].used = 1; w[q++] = g->arc[j]; } }
    memcpy(g->arc, w, sizeof *w * (size_t)m); free(w); for (int i = 0; i < m; i++) g->arc[i].used = 0;

    for (int i = 0; i < g->narc; i++) {                                   /* InitOperationsFromArcList, mm l.120262 */
        FbmGArc *a = &g->arc[i]; if (a->used) continue;
        if (in_conf(g, a)) { a->used = 1; continue; }
        int fl = a->a.flags, ti = fbm_tool_find(c, a->a.tool);
        FbmGArc *root = a->parent > 0 ? by_id(g, a->parent) : a;
        if (ti < 0) { if (a->parent > 0) fl &= ~1; }
        else if (root && root->a.flags == 0 && fl == 0) {
            for (int kind = 1; kind <= 4; kind++) {
                int idx[4096], k = 0;
                for (int j = 0; j < g->narc && k < 4096; j++) if (g->arc[j].a.tool == a->a.tool && g->arc[j].a.kind == kind) { idx[k++] = j; }
                /* the depth pairs, the lowest top first (FUN_1800a7360) */
                int used[4096] = { 0 };
                for (;;) {
                    int b = -1; for (int j = 0; j < k; j++) if (!used[j] && (b < 0 || g->arc[idx[j]].a.top < g->arc[idx[b]].a.top)) b = j;
                    if (b < 0) break;
                    FbmGOp p; memset(&p, 0, sizeof p); p.kind = kind; p.tool = a->a.tool; p.tool_d = c->t[ti].d; p.arc = malloc(sizeof(int) * (size_t)k);
                    const FbmArc r = g->arc[idx[b]].a;
                    for (int j = 0; j < k; j++) { const FbmArc *q = &g->arc[idx[j]].a; if (!used[j] && fabs(q->top - r.top) <= tol && fabs(q->bot - r.bot) <= tol && q->blind == r.blind) { used[j] = 1; if (!in_conf(g, &g->arc[idx[j]])) p.arc[p.narc++] = idx[j]; } }   /* FUN_1800b21f0 */
                    if (p.narc && kind == 4 && c->interferes(c, &g->arc[p.arc[0]].a, c->t[ti].d)) { free(p.arc); return refuse(c, "a chamfer tool that does not clear the part is NOT DECODED"); }   /* FUN_180106570 then picks another */
                    if (p.narc) { g->op = realloc(g->op, sizeof *g->op * (size_t)(g->nop + 1)); g->op[g->nop++] = p; } else free(p.arc);
                }
            }
            for (int j = 0; j < g->narc; j++) if (g->arc[j].a.tool == a->a.tool) g->arc[j].used = 1;
            continue;
        }
        a->used = 1; if (fl) add_conf(o, a, fl);
    }
    if (g->nop > 0) spot_ops(c, o, g);
    if (c->err[0]) return -1;
    for (int i = 0; i < g->nop; i++) {
        FbmGOp *p = &g->op[i];
        for (int j = 0; j < p->narc; j++) depths(c, o, g, p, &g->arc[p->arc[j]]);
        p->dep = calloc((size_t)p->narc + 1, sizeof *p->dep); for (int j = 0; j < p->narc; j++) p->dep[j] = g->arc[p->arc[j]].depth;
        for (int j = 0; j < p->narc; j++) { const FbmGArc *a = &g->arc[p->arc[j]]; level(p, 0, a->clr, tol); level(p, 1, a->ret, tol); level(p, 2, a->topstk, tol); level(p, 3, a->depth, tol); }
    }
    /* SortPreviewOperationsAscending FUN_1800b7980: the kinds 8 3 2 4 1 5 6 7, the smallest tool first */
    FbmGOp *so = malloc(sizeof *so * (size_t)(g->nop + 1)); int q = 0;
    if (g->nop > 1) {
        static const int K[] = { 8, 3, 2, 4, 1, 5, 6, 7 }; int *done = calloc((size_t)g->nop, sizeof *done);
        for (int k = 0; k < 8; k++) for (;;) { int b = -1; for (int i = 0; i < g->nop; i++) if (!done[i] && g->op[i].kind == K[k] && (b < 0 || g->op[i].tool_d < g->op[b].tool_d)) b = i; if (b < 0) break; done[b] = 1; so[q++] = g->op[b]; }
        free(done); memcpy(g->op, so, sizeof *so * (size_t)q);
    }
    free(so);
    return g->nop;
}
void fbm_gen_free(FbmGen *g) { for (int i = 0; i < g->nop; i++) { free(g->op[i].arc); free(g->op[i].dep); } free(g->op); free(g->arc); memset(g, 0, sizeof *g); }

/* InitArc FUN_1800aa410's layout (mm l.116741): the hole's copy at +0x00, then the arc's own fields (view = world: Top) */
void fbm_arc_raw(const FbmGArc *a, unsigned char b[FBM_ARC_RAW])
{
    const FbmSarc *s = &a->s; const FbmArc *q = &a->a; const int16_t one = 1; int swapped = s->ext1 != a->ext;
    const double e1 = swapped ? s->ext2 : s->ext1, e2 = swapped ? s->ext1 : s->ext2;
    memset(b, 0, FBM_ARC_RAW);
    #define D(o, v) do { double d_ = (v); memcpy(b + (o), &d_, 8); } while (0)
    #define P(o, z) do { D(o, s->x); D((o) + 8, s->y); D((o) + 16, z); } while (0)
    #define I(o, v) do { int32_t i_ = (int32_t)(v); memcpy(b + (o), &i_, 4); } while (0)
    #define S(o, v) do { int16_t i_ = (int16_t)(v); memcpy(b + (o), &i_, 2); } while (0)
    P(0x00, s->z1); P(0x18, s->z2); b[0x30] = (unsigned char)(s->blind != 0); D(0x38, s->r);
    for (int i = 0; i < 3; i++) D(0x40 + 8 * i, s->axis[i]);
    b[0x58] = (unsigned char)(s->reversed != 0 || q->type == 7);   /* a top chamfer's is set [measured against the DLL] */ memcpy(b + 0x5a, &one, 2); b[0x5c] = (unsigned char)(s->partial != 0);
    D(0x60, s->zmax); D(0x68, s->zmin); D(0x70, q->kind == 2 || a->pre ? 0 : s->ang1); D(0x78, q->kind == 2 || a->pre ? 0 : s->ang2);   /* a pre-drill arc's copy has no cones [measured] */
    D(0x80, s->len1); D(0x88, s->len2); P(0x90, s->ext1); P(0xa8, s->ext2);
    I(0xc0, q->id); I(0xc4, a->parent); I(0xc8, q->tool); I(0xcc, a->idx); S(0xd0, q->kind); I(0xd4, q->flags);
    S(0xe0, q->type); S(0xe2, 1); S(0xe4, 1); D(0xe8, q->d); D(0xf0, q->thr); D(0xf8, q->tip); D(0x100, q->depth);
    P(0x108, q->top); P(0x120, q->top); P(0x138, q->bot); P(0x150, q->bot); P(0x168, e1); P(0x180, e1); P(0x198, e2); P(0x1b0, e2);
    D(0x1c8, s->zmax); D(0x1d0, s->zmin); D(0x1d8, s->ang1); D(0x1e0, s->ang2); D(0x1e8, s->len1); D(0x1f0, s->len2);
    S(0x1fa, 1); D(0x200, a->dia2); I(0x208, a->warn); D(0x210, a->hz);
    #undef D
    #undef P
    #undef I
    #undef S
}
