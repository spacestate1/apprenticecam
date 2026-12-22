/* lathe_simtool.c - see lathe_simtool.h */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define LATHE_STOCK_MCAM
#include "lathe_simtool.h"
#include "cam2d.h"
#include "lathe_axis.h"
#include "lathe_tool.h"
#include "lathe_toolgeo.h"
#include "mcam_saveops.h"

static int32_t rd32(const uint8_t *p) { int32_t v; memcpy(&v, p, 4); return v; }


/* ---- entities -> polygon (ours) */
typedef struct { double a[2], b[2], c[2], r, sa, sw; int arc; } Edg;
static void put(LstPoly *o, double x, double y) {
    if (!(o->n & 63)) { o->p = realloc(o->p, (size_t)(o->n + 64) * sizeof *o->p); if (!o->p) abort(); }
    o->p[o->n][0] = x; o->p[o->n][1] = y; o->n++;
}
/* E's points after its first one, from its start (REV 0) or its end */
static void run(const Edg *e, int rev, double tol, LstPoly *o) {
    if (!e->arc) { const double *q = rev ? e->a : e->b; put(o, q[0], q[1]); return; }
    double st = e->r > tol ? 2 * acos(1 - tol / e->r) : M_PI / 2;
    int k = (int)ceil(fabs(e->sw) / st); if (k < 1) k = 1;
    for (int i = 1; i <= k; i++) {
        double q = e->sa + e->sw * (rev ? 1 - (double)i / k : (double)i / k);
        put(o, e->c[0] + e->r * cos(q), e->c[1] + e->r * sin(q));
    }
}
/* the entities joined end to end into one closed polygon; entities of no length left out. 0 = they do not close within EPS */
static int chain(Edg *e, int n, double tol, double eps, LstPoly *o) {
    memset(o, 0, sizeof *o);
    int w = 0; for (int i = 0; i < n; i++) if (e[i].arc ? fabs(e[i].sw) * e[i].r > eps : hypot(e[i].b[0] - e[i].a[0], e[i].b[1] - e[i].a[1]) > eps) e[w++] = e[i];
    n = w; if (!n) return 0;
    if (e[0].arc && fabs(e[0].sw) > 2 * M_PI - 1e-6) { run(&e[0], 0, tol, o); return o->n >= 3; }
    double s0[2] = { e[0].a[0], e[0].a[1] }, at[2] = { e[0].b[0], e[0].b[1] };
    run(&e[0], 0, tol, o); e[0] = e[--n];
    while (n) {
        int b = -1, rv = 0; double bd = eps;
        for (int i = 0; i < n; i++) for (int r = 0; r < 2; r++) { const double *q = r ? e[i].b : e[i].a; double d = hypot(q[0] - at[0], q[1] - at[1]); if (d < bd) { bd = d; b = i; rv = r; } }
        if (b < 0) break;
        const double *q = rv ? e[b].a : e[b].b; at[0] = q[0]; at[1] = q[1];
        run(&e[b], rv, tol, o); e[b] = e[--n];
        if (hypot(at[0] - s0[0], at[1] - s0[1]) < eps) break;
    }
    if (hypot(at[0] - s0[0], at[1] - s0[1]) >= eps || o->n < 3) { free(o->p); memset(o, 0, sizeof *o); return 0; }
    return 1;
}
static int lb_poly(const LbEnt *l, int n, double tol, double eps, LstPoly *o) {
    Edg *e = calloc((size_t)n + 1, sizeof *e); if (!e) return 0;
    for (int i = 0; i < n; i++) { e[i].arc = l[i].type != 2; memcpy(e[i].a, l[i].s, 16); memcpy(e[i].b, l[i].e, 16); memcpy(e[i].c, l[i].c, 16); e[i].r = l[i].r; e[i].sa = l[i].sa; e[i].sw = l[i].sw;
        if (e[i].arc) { e[i].a[0] = e[i].c[0] + e[i].r * cos(e[i].sa); e[i].a[1] = e[i].c[1] + e[i].r * sin(e[i].sa); e[i].b[0] = e[i].c[0] + e[i].r * cos(e[i].sa + e[i].sw); e[i].b[1] = e[i].c[1] + e[i].r * sin(e[i].sa + e[i].sw); } }
    int ok = chain(e, n, tol, eps, o); free(e); return ok;
}
int lst_bdry_poly(const LsBdry *b, double tol, LstPoly *o) {
    Edg *e = calloc((size_t)b->n + 1, sizeof *e); if (!e) return 0;
    for (int i = 0; i < b->n; i++) { const LsEnt *q = &b->e[i]; e[i].arc = q->type != 2; memcpy(e[i].a, q->p1, 16); memcpy(e[i].b, q->p2, 16); memcpy(e[i].c, q->c, 16); e[i].r = q->r; e[i].sa = q->sa; e[i].sw = q->sw; }
    int ok = chain(e, b->n, tol, 100 * tol, o); free(e); return ok;
}

/* ---- the tool */
void lst_free(LstTool *t) { free(t->insert.p); free(t->holder.p); t->insert.p = t->holder.p = NULL; t->insert.n = t->holder.n = 0; }
static LbClass *g_bc;                                        /* the class LATHETOOLCLASS::MakeEntList's BOUNDARYCLASS functions run on */
static char hook_outer(int16_t orient, LbEnt **e, int32_t *n) { return lb_find_outer_boundary(g_bc, orient, e, n); }
static LbEnt *hook_qarcs(const LbEnt *e, int32_t *n) { return lb_quadrant_bdry_arcs(g_bc, e, n); }
typedef struct { const uint8_t *b; uint32_t n; const LtCtx *cx; } Xc;
static int xlate(void *ctx, double v[2], char *err, size_t errn) { const Xc *x = ctx; return lt_tool_xlate_vector(x->b, x->n, x->cx, v, err, errn); }

int lst_tool_body(const McamFile *f, const uint8_t *rec, uint32_t n, const uint8_t *body, uint32_t body_n, LstTool *t) {
    memset(t, 0, sizeof *t);
    const uint8_t *op = rec + 0x68; int metric = mcam_is_metric(f); char e2[200];
    LtInfo li; lt_info(body, body_n, &li); t->type = li.type; t->slot = li.slot; t->num = li.tool_num; snprintf(t->name, sizeof t->name, "%s", li.name);
    if (n < 0x68 + 0x11c0 || body_n < 0xa48) { snprintf(t->err, sizeof t->err, "a short op / tool record"); return 0; }
    /* filled as lathe_rapid.c lathe_rapid_apply does (MakeLToolGeo 0x1801c1400) */
    int32_t gid = la_machine_group_of(f, rd32(op + 0x28c)); double grp[2] = { 0, 0 }; int hg = 0;
    for (int i = 0; i < f->nlgrp; i++) if (f->lgrp[i].id == gid) { memcpy(&grp[0], f->lgrp[i].g1698, 8); memcpy(&grp[1], f->lgrp[i].g16a0, 8); hg = 1; }
    const McSysTol *st = mc_systol_units(metric);
    LtgIn in; memset(&in, 0, sizeof in);
    in.body = body; in.body_n = body_n; in.op = op; in.op_n = n - 0x68; in.group = hg ? grp : NULL; in.metric = metric; in.tol = st->tol; in.more = 1;
    { int b = 0; if (la_combo_b_axis(f, gid, rd32(op + 0x11bc), &b, e2, sizeof e2)) in.b_axis = b; }   /* (no machine definition: no B axis) */
    static const int key[3] = { 5014, 5016, 5018 }, dflt[3] = { 116, 138, 14 }; int v[3];
    for (int k = 0; k < 3; k++) { char b[64]; mcam_config_value(metric, key[k], b, sizeof b); char *e = NULL; long x = strtol(b, &e, 10); v[k] = (b[0] && e && e != b && x >= 0 && x <= 255) ? (int)x : dflt[k]; }
    in.holder_color = (uint8_t)v[0]; in.insert_down_color = (uint8_t)v[1]; in.insert_up_color = (uint8_t)v[2];
    LtCtx cx; memset(&cx, 0, sizeof cx); cx.metric = metric; cx.tol = st->tol; cx.op_flip = op[0x2b3]; cx.op_axis_combo = rd32(op + 0x11bc);
    Xc xc = { body, body_n, &cx };
    if (la_lt_ctx_angles(f, gid, op, body, body_n, &cx, e2, sizeof e2)) { in.have_ctx = 1; in.auto_grp = cx.auto_grp; in.xlate = xlate; in.xctx = &xc; }
    LbClass *bc = calloc(1, sizeof *bc), *old = g_bc; if (!bc) return 0;
    lb_init(bc, metric, st->tol, st->curve_chord_dev); g_bc = bc; in.find_outer_boundary = hook_outer; in.quadrant_bdry_arcs = hook_qarcs;
    LtgTool g; memset(&g, 0, sizeof g);
    int ok = ltg_make(&in, &g);
    if (g.have_cls) { memcpy(t->cls, g.cls, sizeof t->cls); t->hld_trim = g.hld_trim; t->have_cls = 1; }
    double tol = metric ? 1e-3 : 4e-5, eps = metric ? 2.54e-2 : 1e-3;
    if (ok) {
        ok = lb_poly(g.ents, g.n_insert, tol, eps, &t->insert);
        if (g.n_holder > 0 && !lb_poly(g.ents + g.n_insert, g.n_holder, tol, eps, &t->holder)) snprintf(t->holder_err, sizeof t->holder_err, "its holder outline does not close");
    }
    if (!ok && g.raw && g.nraw) {
        /* MakeInsertnHolderTPEnts gives no outline (a round insert, for one): the edges MakeLToolEnts made, insert and holder apart (+5: 1 / 3) */
        LbEnt *q = calloc((size_t)g.nraw + 1, sizeof *q); if (!q) abort();
        for (int k = 0; k < 2; k++) {
            int m = 0; for (int i = 0; i < g.nraw; i++) if (g.raw[i].f04[1] == (k ? 3 : 1)) q[m++] = g.raw[i];
            LstPoly *o = k ? &t->holder : &t->insert; if (o->n) continue;
            int r = lb_poly(q, m, tol, eps, o);
            if (!k) ok = r; else if (!r) snprintf(t->holder_err, sizeof t->holder_err, "its holder outline does not close");
        }
        free(q);
    }
    if (!ok) snprintf(t->err, sizeof t->err, "%.*s", (int)sizeof t->err - 1, g.err[0] ? g.err : "its insert outline does not close");
    ltg_free(&g); lb_free(bc); free(bc); g_bc = old;
    return ok;
}
int lst_tool(const McamFile *f, const uint8_t *rec, uint32_t n, LstTool *t) {
    memset(t, 0, sizeof *t);
    if (n < 0x68 + 0x548) { snprintf(t->err, sizeof t->err, "a short op record"); return 0; }
    int slot = rd32(rec + 0x68 + 0x544); t->slot = slot;
    for (int i = 0; i < f->nltl; i++) if (f->ltl[i].n >= 4 && rd32(f->ltl[i].body) == slot) return lst_tool_body(f, rec, n, f->ltl[i].body, f->ltl[i].n, t);
    snprintf(t->err, sizeof t->err, "its tool (slot %d) is not in the part", slot);
    return 0;
}

/* ---- the components */
typedef struct { const Op *o; int at; } OpAt;
static int cmp_at(const void *a, const void *b) { const OpAt *x = a, *y = b; return x->o->seq != y->o->seq ? (x->o->seq < y->o->seq ? -1 : 1) : x->at - y->at; }
int lst_component(const McamFile *f, int op_id, int comp, double tol, LsBdry *b, int *src, char *err, size_t errn) {
    for (int i = 0; i < f->nops; i++) if (f->ops[i].id == op_id && f->ops[i].raw && f->ops[i].raw_n >= 0x68 + 0xb88) return lst_component_at(f, i, 0, comp, tol, b, src, err, errn);
    memset(b, 0, sizeof *b); *src = 0x7fffffff; snprintf(err, errn, "no such op"); return 0;
}
int lst_component_at(const McamFile *f, int at, int32_t gid, int comp, double tol, LsBdry *b, int *src, char *err, size_t errn) {
    static const uint16_t off[6] = { 0xb40, 0xb44, 0xb48, 0xb4c, 0xb50, 0xb84 };   /* (as lathe_rapid.c load_components) */
    memset(b, 0, sizeof *b); *src = 0x7fffffff; if (errn) err[0] = 0;
    const Op *me = at >= 0 && at < f->nops ? &f->ops[at] : NULL; int rec = me && me->raw && me->raw_n >= 0x68 + 0xb88;
    if (!me || (!rec && !gid) || comp < 0 || comp > 5) { snprintf(err, errn, "no such op"); return 0; }
    if (!gid) gid = la_machine_group_of(f, rd32(me->raw + 0x68 + 0x28c));
    const struct McGrpLathe *g = NULL;
    for (int i = 0; i < f->nlgrp; i++) if (f->lgrp[i].id == gid) g = &f->lgrp[i];
    if (!g) { snprintf(err, errn, "the op's machine group is missing"); return 0; }
    OpAt *l = malloc(sizeof *l * (size_t)(f->nops + 1)); int n = 0; if (!l) return 0;
    for (int i = 0; i < f->nops; i++) { const Op *o = &f->ops[i]; if (o == me || (o->raw && o->raw_n >= 0x68 + 0xb88 && la_machine_group_of(f, rd32(o->raw + 0x68 + 0x28c)) == gid)) { l[n].o = o; l[n++].at = i; } }
    qsort(l, (size_t)n, sizeof *l, cmp_at);
    const uint8_t *from = NULL; int passed = 0, bad = 0;
    for (int i = n - 1; i >= 0 && !from && !bad; i--) {
        if (l[i].o == me) { passed = 1; continue; }
        const uint8_t *op = l[i].o->raw + 0x68;
        if (!passed) continue;
        if (l[i].o->opcode == 0x8b) { snprintf(err, errn, "a Stock Model op before op %d: its lathe stock (IsStockModelOpWithLatheStock) is NOT PORTED", me->id); bad = 1; }
        else if (rd32(op + 0xb40) || rd32(op + 0xb44)) { from = op; *src = l[i].o->id; }
    }
    free(l); if (bad) return 0;
    int32_t id = from ? rd32(from + off[comp]) : g->comp[comp];
    if (!id) return 0;
    for (int i = 0; i < f->nlbdry; i++) if (f->lbdry[i].idn == id) return ls_from_lbdry(f->lbdry[i].rec, f->lbdry[i].n, tol, b, err, errn);
    snprintf(err, errn, "the boundary record %d is missing (get_lbdry_ent fails)", id);
    return 0;
}
