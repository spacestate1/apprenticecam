/* fbm_op.c - see fbm_op.h. mm = decomp/mcmill_all.c (mcmill.dll); formats/fbm_probe_stock_plan.md 1.9. */
#include "fbm_op.h"
#include "fbm_drill.h"
#include "fbm_match.h"
#include "mcam_write.h"
#include "cam_fileop.h"
#include "drill_sort.h"
#include "paths.h"
#include "sld_names.h"
#include "toollib.h"
#include "xt_mesh.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct { McamFile *F; const FbmEnv *env; int metric; double tol; Tool *nt; int nnt; ToolLib lib; FbmBody *body; double nc_tol; int failed; char why[200]; } Gen;
enum { REF_LIB = 100000, REF_NEW = 200000, REF_NOM = 300000 };         /* FbmTool.ref: F.tools index | REF_LIB + library | REF_NEW + nt[] | REF_NOM */

static void tool_free(Tool *t) { free(t->holder_rz); t->holder_rz = NULL; }
static int rint32(const uint8_t *r, int o) { int32_t v; memcpy(&v, r + o, 4); return v; }
static double rdbl(const uint8_t *r, int o) { double v; memcpy(&v, r + o, 8); return v; }
static void gmsg(Gen *g, const char *s) { if (g->env && g->env->msg) g->env->msg(g->env->user, s); }
static void fail(FbmToolsCtx *c, const char *s) { Gen *g = c->user; if (!g->failed) { g->failed = 1; snprintf(g->why, sizeof g->why, "%s", s); } }
static const Tool *tool_of(const Gen *g, const FbmTool *t)
{
    return t->ref >= REF_NOM ? NULL : t->ref >= REF_NEW ? &g->nt[t->ref - REF_NEW] : t->ref >= REF_LIB ? &g->lib.t[t->ref - REF_LIB] : &g->F->tools[t->ref];
}
static double def_tip(int type) { return type == 1 || type == 2 || type == 9 ? 90 : type >= 3 && type <= 6 ? 118 : 180; }   /* FUN_180107090 */

/* a tool's list entry: FUN_18010a5d0 on its tp_tool, after Load's checks FUN_1800fcd90 (taps) and FUN_1800fcf90 (pitch, tip). 0 = left out */
static int entry(const Tool *t, double tol, FbmTool *o, char *warn, size_t wn)
{
    unsigned char tp[0x698]; memset(tp, 0, sizeof tp); tool_tp_tool(t, tp); memset(o, 0, sizeof *o);
    int16_t ty; memcpy(&ty, tp + 4, 2); o->type = ty;
    #define T(x) rdbl(tp, x)
    o->d = T(8); o->rad = T(0x10); o->thr = T(0x18); o->tip = T(0x20); o->pilot = T(0x288); o->flute = T(0x290); o->metric = tp[0x4d] ? 1 : t->is_metric != 0;
    int16_t sp; memcpy(&sp, tp + 0x2c0, 2); o->left = sp; o->pref = tp[0x469];
    double sec = T(0x400);
    #undef T
    warn[0] = 0;
    if (ty == 4 || ty == 5) {
        if (!(o->pilot > tol) || !(o->d > o->pilot + tol) || !(o->thr > tol)) {
            snprintf(warn, wn, "T%d %s: left out (%s)", t->num, t->name, !(o->pilot > tol) ? "a tap without a pilot diameter" : !(o->d > o->pilot + tol) ? "its pilot diameter is not below its diameter" : "a tap without a pitch"); return 0; }
    } else o->thr = 0;
    static const int dtip[] = { 0, 1, 2, 3, 4, 5, 8, 9, 12, 13, 16, 17, 20, 21, 22 }, notip[] = { 6, 7, 10, 11, 14, 15, 18, 19 };
    for (size_t k = 0; k < sizeof dtip / sizeof *dtip; k++) if (ty == dtip[k] && (o->tip < 0 || fabs(fabs(o->tip) - 180) < tol)) o->tip = def_tip(ty);
    for (size_t k = 0; k < sizeof notip / sizeof *notip; k++) if (ty == notip[k] && o->tip > 0) o->tip = 0;
    if (ty == 1 && sec > o->tip) o->tip = sec;                         /* +0x6c0 */
    o->ang2 = o->tip / 2;
    /* FUN_180103ff0: a missing pilot of a tap / reamer / bore / counterbore is guessed (FUN_180108b60): not ported - no hole of this port takes such a
       tool as its drill, and fbm_gen() refuses a list whose tools' pilots it would read */
    return 1;
}
static void add(FbmToolsCtx *c, FbmTool *t, int src, int ref)
{
    t->src = src; t->ref = ref; t->id = 1; for (int i = 0; i < c->n; i++) if (c->t[i].id >= t->id) t->id = c->t[i].id + 1;
    fbm_tools_add(c, t);
}
/* CFBM_Tools::Load FUN_18010b9e0: part tools, the op's library, the nominal sizes */
static int load_tools(Gen *g, FbmToolsCtx *c, const uint8_t *rec, char *err, size_t errn)
{
    char w[200];
    for (int i = 0; i < g->F->ntools; i++) {
        const Tool *t = &g->F->tools[i]; FbmTool e;
        if (t->type < 0) continue;
        if (!c->o.both_units && (t->is_metric != 0) != (g->metric != 0)) continue;
        if (!entry(t, c->tol, &e, w, sizeof w)) { if (w[0]) gmsg(g, w); continue; }
        if (c->o.use_part || e.pref) add(c, &e, e.pref ? 3 : 1, i);
    }
    char path[0x105] = ""; memcpy(path, rec + 0x1b38, 0x104);           /* op +0x1ad0 */
    if (path[0]) {
        char p[1200]; host_path(path, p, sizeof p);
        char e2[200] = "";
        if (p[0] && toollib_load(p, &g->lib, e2, sizeof e2)) {
            for (int i = 0; i < g->lib.n; i++) {
                const Tool *t = &g->lib.t[i]; FbmTool e;
                if (!c->o.both_units && (t->is_metric != 0) != (g->metric != 0)) continue;
                if (!entry(t, c->tol, &e, w, sizeof w)) continue;
                add(c, &e, 2, REF_LIB + i);
            }
        } else if (c->o.use_lib) { char m[600]; snprintf(m, sizeof m, "the tool library %s is not found here", path); gmsg(g, m); }
    }
    int n0 = c->n;
    for (int i = 0; i < c->nnom; i++) {                                  /* FUN_18010b9e0's third part, mm: source 4 */
        const FbmNominal *m = &c->nom[i]; FbmTool e; memset(&e, 0, sizeof e);
        if (!c->o.both_units && m->native != g->metric) continue;
        e.type = m->type; e.d = m->d; e.thr = m->thr; e.pilot = m->minor; e.left = m->left; e.tip = def_tip(m->type); e.metric = m->native;
        FbmSearch s = { m->type, m->d, -1, m->d, -1, -1, m->thr, m->left, -1, -1, -1, -1, 0, 0 };
        int n = c->n; c->n = n0; int k = fbm_tool_closest(c, &s); c->n = n; c->err[0] = 0;   /* (an existing tool of that size gives its tip and D) */
        if (k >= 0) { e.tip = c->t[k].tip; e.d = c->t[k].d; }
        e.ang2 = e.tip / 2; add(c, &e, 4, REF_NOM + i);
    }
    if (!c->n) { snprintf(err, errn, "no tools"); return 0; }
    return 1;
}
/* CalculateFeedAndSpeedInOpToolInfo (mccore 0x180334170 -> FUN_1802e7b30): the group's MATERIAL whatever its Feed Calculation; a drill op (opcode 2) for a
   drill tool, a contour for a mill tool. 0 + why: Mastercam asks for a material there */
static int tool_feeds(Gen *g, Tool *t)
{
    if (!g->env || !g->env->mat) { snprintf(g->why, sizeof g->why, "a tool (%s D%g) must be created, its feeds come from the machine group's material: %s", tool_type_name(t->type), t->dia, g->env && g->env->matwhy[0] ? g->env->matwhy : "none"); g->failed = 1; return 0; }
    FsGroup m = g->env->g; m.mode = FS_MATERIAL;
    FsResult r = fs_calc(tool_is_mill(t->type) ? 1 : 2, t->rpm, t->feed, t, &m, g->env->mat, 0, 0, 0, g->env->max_rpm);
    if (!r.ok) { g->failed = 1; snprintf(g->why, sizeof g->why, "no valid feed / speed for a created tool (%s D%g)", tool_type_name(t->type), t->dia); return 0; }
    t->rpm = r.rpm; t->feed = r.feed; t->plunge = r.plunge; t->retract = r.retract;
    if (t->has_op_info) { memcpy(t->op_info + 0x30, &t->feed, 8); memcpy(t->op_info + 0x38, &t->plunge, 8); memcpy(t->op_info + 0x40, &t->retract, 8); int32_t q = t->rpm; memcpy(t->op_info + 0x48, &q, 4); }
    return 1;
}
static int num_used(const Gen *g, int n)
{
    for (int i = 0; i < g->F->ntools; i++) if (g->F->tools[i].num == n) return 1;
    for (int i = 0; i < g->nnt; i++) if (g->nt[i].num == n) return 1;
    return 0;
}
static int new_tool(Gen *g, Tool *t, int renum)                          /* FUN_18010a860: the number; the slot is the save's (mcam_saveops.c open_slot) */
{
    if (renum || t->num <= 0) { int n = 1; while (num_used(g, n)) n++; t->num = n; }
    t->slot = -1; memset(t->asm_id, 0, sizeof t->asm_id); t->has_asm_id = 0; t->asm_mgroup = t->tool_mgroup = 0;
    t->dia_off = t->len_off = t->num;
    g->nt = realloc(g->nt, sizeof *g->nt * (size_t)(g->nnt + 1)); tool_copy(&g->nt[g->nnt], t); return g->nnt++;
}
/* CreateTool FUN_180101730 */
static int cb_create(FbmToolsCtx *c, int type, double d, double thr, double flute, double tip, int left)
{
    Gen *g = c->user; const double tol = c->tol;
    if (type == 4 || type == 5 || (type >= 6 && type <= 8) || type == 10 || type == 13) { fail(c, "creating a tap, reamer, bore, counterbore, end mill or chamfer mill (its pilot size, FUN_180108c90) is NOT PORTED"); return -1; }
    if (fabs(tip) < tol || tip < 0) tip = def_tip(type); else if (tip > 180) tip = 180;
    Tool t; if (!tool_new(&t, type, d, 0, g->metric)) { fail(c, "Mastercam's default tools (DatabaseDefaults.tooldb) are not found here"); return -1; }
    t.dia = fabs(d); t.pitch = thr > tol ? thr : 0; t.tip_angle = type == 17 && tip < tol ? 45 : tip; t.spindle_dir = left ? 1 : 0;
    t.arbor_dia = t.shoulder_dia = t.dia; t.flute_len = flute > tol ? flute : (tool_is_mill(type) ? 2 : 10) * t.dia; t.shoulder_len = 1.1 * t.flute_len; t.oal = t.true_len = t.stickout = 1.1 * t.shoulder_len;
    t.sfm_adj = t.fpt_adj = 100; t.name[0] = 0; t.is_metric = g->metric;
    if (!tool_feeds(g, &t)) { tool_free(&t); return -1; }
    int k = new_tool(g, &t, 1); FbmTool e; char w[200]; entry(&g->nt[k], tol, &e, w, sizeof w); tool_free(&t);
    e.d = fabs(d); e.tip = tip; e.ang2 = tip / 2; add(c, &e, 3, REF_NEW + k); return c->n - 1;
}
/* FUN_180111030: a library or nominal tool into the part */
static int cb_topart(FbmToolsCtx *c, int i, double len)
{
    Gen *g = c->user; FbmTool *t = &c->t[i]; const double tol = c->tol;
    if (t->src & 1) return i;
    if (t->src == 4) { fail(c, "a hole takes a size of Mastercam's nominal size table that no tool of the part or the library has (the tool's length FUN_1800feab0 is NOT PORTED); add that tool to the part first"); return -1; }
    Tool q; memset(&q, 0, sizeof q); tool_copy(&q, &g->lib.t[t->ref - REF_LIB]);
    if (len > tol) { t->flute = q.flute_len = len; if (q.oal < len) { q.oal = q.shoulder_len = 1.1 * len; if (q.true_len < q.oal) q.true_len = q.oal; } }
    if (!(q.flute_len > tol)) { fail(c, "a library tool without a flute length (FUN_1800fd900) is NOT PORTED"); tool_free(&q); return -1; }
    if (q.arbor_dia < tol) q.arbor_dia = q.dia;                          /* (and FUN_180110bf0) */
    if (q.rpm == 0 || !(q.feed > 0)) { if (!tool_feeds(g, &q)) { tool_free(&q); return -1; } }   /* CheckFeedAndSpeed (its other tests: InvalidFeedInToolInfo) */
    t->ref = REF_NEW + new_tool(g, &q, g->F->grp_tcfg[0] != 0); t->src |= 1; t->pref = 1; tool_free(&q); return i;
}
static int cb_interf(FbmToolsCtx *c, const FbmArc *a, double d)          /* FUN_1801119c0 */
{
    Gen *g = c->user; const double p[3] = { a->x, a->y, a->top }, ax[3] = { 0, 0, 1 };
    int k = fbm_rod_clears(g->body, p, ax, a->len1, d / 2, g->nc_tol);
    if (k < 0) fail(c, "the spot drill clearance test failed on this solid");
    return k != 1;
}
static void cb_msg(FbmToolsCtx *c, const char *s) { gmsg(c->user, s); }

/* FUN_1800b7230(op): when (GetProdEnableBits() & 6) == 0 (the product bits, taken as clear as everywhere in this program): op +0xf0 += 1, past 0x7ffd
   back to 2, and when > 0 op +0x9c (i32, record +0x104) = 0. FBM_DrillAssoc runs edit_operation(cur_op, 1, ..) after FBM_DrillDialog
   (decomp/fbm/mcmill_fbm_entry.c l.533-534): a new FBM Drill op leaves it with +0xf0 = 1 (store_ent_assoc zeroed it, decomp/mccore_tooladd.c l.7434);
   GroupOperations ran inside the dialog's OK before that (so a new op gets a new group, a regenerated one keeps its group: mcam_fbm_group) */
void fbm_edit_count(uint8_t *rec)
{
    int16_t c; memcpy(&c, rec + 0x158, 2);
    int v = c + 1; if (v > 0x7ffd) v = 2; c = (int16_t)v; memcpy(rec + 0x158, &c, 2);
    if (c > 0) memset(rec + 0x104, 0, 4);
}
void fbm_op_free(FbmOp *o)
{
    if (!o) return;
    for (int i = 0; i < o->nhole; i++) { free((void *)o->hole[i].face); free((void *)o->hole[i].centre); }
    free(o->hole); free(o->rec); free(o->raw); free(o->arctool); free(o);
}
static void set_b(uint8_t *r, CamParams *p, int o, int v) { uint8_t b = (uint8_t)v; r[o] = b; cam_rpatch_set(p, o, &b, 1); }
static void set_d(uint8_t *r, CamParams *p, int o, double v) { memcpy(r + o, &v, 8); cam_rpatch_set(p, o, &v, 8); }
static void set_w(uint8_t *r, CamParams *p, int o, int v) { int16_t w = (int16_t)v; memcpy(r + o, &w, 2); cam_rpatch_set(p, o, &w, 2); }
static void set_i(uint8_t *r, CamParams *p, int o, int v) { int32_t w = v; memcpy(r + o, &w, 4); cam_rpatch_set(p, o, &w, 4); }

/* one child op: FUN_1800b8740 (mm) */
static CamOp *child_op(Gen *g, const FbmToolsCtx *c, const uint8_t *rec, const FbmGen *q, const FbmGOp *o, FbmOp *par, char *err, size_t errn)
{
    const uint8_t *b = rec + 0x1228; const double tol = c->tol;
    uint32_t dn = 0; const uint8_t *d0 = cam_default_op_record(CAM_DRILL, g->metric, &dn);
    if (!d0 || dn < 0x2938) { snprintf(err, errn, "Mastercam's default Drill operation (the shared Mill .mcam-defaults) is not found"); return NULL; }
    uint8_t *r = malloc(dn); memcpy(r, d0, dn);
    CamOp *op = calloc(1, sizeof *op); CamParams *p = &op->p; cam_defaults(p, CAM_DRILL, g->F); op->op_index = -1; op->fbm = par;
    memcpy(op->name, rec + 0x6e, 0x77);                                  /* the parent's comment */
    const FbmGArc *a0 = &q->arc[o->arc[0]], *ref = a0;                   /* its first arc; a chamfer / pre-drill arc: its hole's */
    if (a0->parent > 0) for (int i = 0; i < q->narc; i++) if (q->arc[i].a.id == a0->parent) ref = &q->arc[i];
    const double Z = ref->a.top, delta = a0->a.type == 7 && a0->parent > 0 ? ref->s.len1 : 0;   /* top-of-stock, mm dStack_11438 */
    int kind = o->kind;
    set_w(r, p, 0x126a, (int16_t)rint32(b, 0x20)); set_b(r, p, 0x2f8, 0); set_b(r, p, 0x1268, 0); set_d(r, p, 0x1260, 0);
    set_b(r, p, 0x1300, rint32(b, 0x24) != 0); if (rint32(b, 0x24)) set_b(r, p, 0x1301, rint32(b, 0x28) != 0);
    set_w(r, p, 0x1228, 0); p->drill_sort = (int16_t)rint32(b, 0x20);    /* the cycle: the preview's, 0 */
    set_b(r, p, 0x15c, kind == 3); set_d(r, p, 0x1e90, 10.1);
    int ab0 = rint32(b, 0xab0) != 0, inc_c = rint32(b, 0xa68) != 0, inc_f = rint32(b, 0xab4) != 0, inc_d = rint32(b, 0xab8) != 0;
    set_b(r, p, 0x2f0, ab0); set_d(r, p, 0x2e8, ab0 ? delta : Z + delta);
    double hi0 = -1e38, hi1 = -1e38; for (int i = 0; i < o->nlv[0]; i++) hi0 = fmax(hi0, o->lv[0][i]); for (int i = 0; i < o->nlv[1]; i++) hi1 = fmax(hi1, o->lv[1][i]);
    if (!o->nlv[0] || !o->nlv[1] || !o->nlv[3]) { snprintf(err, errn, "an operation without heights"); free(r); cam_op_free(op); return NULL; }
    set_b(r, p, 0x179, 1); set_b(r, p, 0x319, rint32(b, 0xa6c) != 0); set_b(r, p, 0x178, inc_c); set_d(r, p, 0x170, inc_c ? hi0 - Z - delta : hi0);
    double fp = inc_f ? hi1 - Z - delta : hi1;
    set_b(r, p, 0x198, inc_f); set_d(r, p, 0x190, fp); set_d(r, p, 0x180, fp); set_b(r, p, 0x188, inc_f); set_b(r, p, 0x189, 0);
    const double depth = o->lv[3][0]; double dep = inc_d ? depth - Z : depth;
    int ti = fbm_tool_find(c, o->tool); if (ti < 0) { snprintf(err, errn, "an operation without a tool"); free(r); cam_op_free(op); return NULL; }
    const Tool *t = tool_of(g, &c->t[ti]);
    if (!t) { snprintf(err, errn, "an operation's tool is not in the part"); free(r); cam_op_free(op); return NULL; }
    const int tb = ref->a.blind ? 0xac8 : 0xa78;
    if (c->t[ti].type == 3 && rint32(b, tb)) {                           /* the tip: the op drills the depth plus it */
        double tip = fbm_tip_len(c, t->dia, c->t[ti].tip), ex = rint32(b, tb + 4) ? (rint32(b, tb + 8) == 0 ? rdbl(b, tb + 0x10) : rdbl(b, tb + 0x18) / 100 * t->dia) : 0;
        if (fabs(tip) + fabs(ex) > tol) { set_b(r, p, 0x1268, 1); dep += tip; if (fabs(ex) > tol) { set_d(r, p, 0x1260, ex); dep += ex; } }
    }
    set_b(r, p, 0x1a8, inc_d); set_d(r, p, 0x1a0, dep); set_b(r, p, 0x2f1, 0); set_b(r, p, 0x2f3, 0);
    for (int x = 0x7e8; x < 0x868; x += 8) cam_rpatch_set(p, x, rec + x, 8);   /* the canned text etc. of the parent */
    memcpy(r + 0x7e8, rec + 0x7e8, 0x80);
    { int16_t v; memcpy(&v, rec + 0x398, 2); set_w(r, p, 0x398, v); }
    for (int x = 0xb52; x < 0xb7a; x += 8) cam_rpatch_set(p, x, rec + x, 8);   /* coolant: only a machine that takes it from the post leaves this out [NOT READ here] */
    memcpy(r + 0xb52, rec + 0xb52, 0x28);
    set_b(r, p, 0x151, 1);                                               /* tp_is_solid records: store_ent_assoc sets op +0xe9 */
    int st = kind == 3 ? 2 : kind >= 4 && kind <= 8 ? 1 : kind; set_i(r, p, 0xcfc, st);   /* as FUN_180115180 leaves it */
    set_b(r, p, 0xfd, 1); set_b(r, p, 0x140, 1);
    /* the points: the arcs at the op's depth, in its list's order, then the Drill op's own sort */
    op->holes = calloc((size_t)o->narc + 1, sizeof *op->holes); op->fbm_arc = calloc((size_t)o->narc + 1, sizeof *op->fbm_arc);
    for (int i = 0; i < o->narc; i++) {
        const FbmGArc *a = &q->arc[o->arc[i]]; if (fabs(o->dep[i] - depth) > tol) continue;
        Hole *h = &op->holes[op->nholes]; h->x = a->a.x; h->y = a->a.y; h->z = a->a.top; h->d = 2 * a->s.r; h->num = op->nholes + 1; op->fbm_arc[op->nholes++] = o->arc[i];
    }
    if (!op->nholes) { snprintf(err, errn, "an operation without points"); free(r); cam_op_free(op); return NULL; }
    int sort = rint32(b, 0x20);
    if (sort > 0 && op->nholes > 1) {
        DsPt *s = calloc((size_t)op->nholes, sizeof *s); for (int i = 0; i < op->nholes; i++) { s[i].x = op->holes[i].x; s[i].y = op->holes[i].y; s[i].z = op->holes[i].z; s[i].id = i; s[i].w[0] = s[i].x; s[i].w[1] = s[i].y; s[i].w[2] = s[i].z; }
        if (sort > 16 || drill_sort_2d(s, op->nholes, sort, tol) < 0) { snprintf(err, errn, "point sorting method %d is NOT PORTED", sort); free(s); free(r); cam_op_free(op); return NULL; }
        Hole *h2 = calloc((size_t)op->nholes + 1, sizeof *h2); int *a2 = calloc((size_t)op->nholes + 1, sizeof *a2);
        for (int i = 0; i < op->nholes; i++) { h2[i] = op->holes[s[i].id]; a2[i] = op->fbm_arc[s[i].id]; }
        free(op->holes); free(op->fbm_arc); free(s); op->holes = h2; op->fbm_arc = a2;
    }
    /* the tool: init_op_tool_info (mccore 0x18004c100): Feed Calculation 0 the tool's, 1 the material's, 3 the op's own (the default's) kept */
    cam_params_from_raw_z(g->F, r, dn, CAM_DRILL, op->holes[0].z, op);
    p->type = CAM_DRILL; double f0 = rdbl(r, 0x378), pl0 = rdbl(r, 0x380), rr0 = rdbl(r, 0x388); int s0 = rint32(r, 0x390);
    p->tool_num = t->num; p->tool_dia = t->dia; p->tool_type = t->type; p->corner_r = t->corner_r; p->tip_angle = t->tip_angle; { int rf = c->t[ti].ref; p->tool_slot = rf >= REF_NEW && rf < REF_NOM ? -2 - (rf - REF_NEW) : t->slot; }
    if (g->env->g.mode == FS_USER) { p->feed = f0; p->plunge_feed = pl0; p->mc_rrate = rr0; p->rpm = s0; }
    else {
        p->feed = t->feed; p->plunge_feed = t->plunge; p->mc_rrate = t->retract; p->rpm = t->rpm;
        if (g->env->g.mode == FS_MATERIAL) {
            if (!g->env->mat) { snprintf(err, errn, "the machine group's Feed Calculation is From material: %s", g->env->matwhy); free(r); cam_op_free(op); return NULL; }
            FsResult x = fs_calc(2, p->rpm, p->feed, t, &g->env->g, g->env->mat, 0, 0, p->rpm < 0, g->env->max_rpm);
            if (x.ok) { p->rpm = x.rpm; p->feed = x.feed; p->plunge_feed = x.plunge; p->mc_rrate = x.retract; }
        }
    }
    free(r); return op;
}
static int grp_rank(int kind) { static const int r[] = { 3, 2, 0, 1, 8, 5, 7, 4, 6 }; for (int i = 0; i < 9; i++) if (r[i] == kind) return i; return 2; }

/* OkayToRunFbm: (GetProdEnableBits() & 0x48) != 0 or GetCurrentMachineType() is 1 / 3 -> true (l.838). GetCurrentMachineType (mccore @180325af0)
   = the first k in 0..6 with CurMachineIsOfType(k) (mastercam.dll @1802574a0: CCNCMachine::Type(active machine) == k; Type = machine +0xd8,
   decomp/mdef_grpprops_accessors.c l.895-904 = record +0x68 = F->mach_type), else -1; mill 1 / router 3 (viewer/core_ui/cui_ops.c post test).
   Otherwise: the registry key get_REG_KEY + "FBM\Allow Drill in lathe" (param 1; "FBM\Allow Mill in lathe" for 0: strings at mcmill
   0x18031a0d8 / 0x18031a0f8, from the disassembly at 1800b07ac-1800b07c2) DWORD "Enable" (made 0 when the key is new), and true only with
   Enable != 0 and GetProdEnableBits() & 0x20 (l.875-881). The product bits are taken as clear here (as GetProdEnableBits & 6 elsewhere in the
   port), so that branch is false whatever the registry holds: FBM_DrillAssoc then returns without a message (l.468-469) and BnciFbmDrill writes
   nothing (l.64-65). Ours says so (no silent refusal) */
int fbm_okay_to_run(const McamFile *F, char *err, size_t errn)
{
    if (F->mach_ok && (F->mach_type == 1 || F->mach_type == 3)) return 1;
    if (F->mach_ok) snprintf(err, errn, "FBM Drill does not run on machine type %d (OkayToRunFbm: mill 1 / router 3 only, unless the registry value FBM\\Allow Drill in lathe\\Enable and the product bit 0x20 allow it)", F->mach_type);
    else snprintf(err, errn, "FBM Drill does not run without a machine (OkayToRunFbm: GetCurrentMachineType() = -1)");
    return 0;
}
FbmOp *fbm_op_make(McamFile *F, const uint8_t *rec, uint32_t recn, int solid, const FbmEnv *env, CamOp ***child, int *nchild, char *err, size_t errn)
{
    *child = NULL; *nchild = 0; err[0] = 0;
    if (!fbm_okay_to_run(F, err, errn)) return NULL;
    const int metric = mcam_is_metric(F);
    if (!rec) rec = cam_default_rec_opcode(136, -1, metric, &recn);
    if (!rec || recn < 0x2938) { snprintf(err, errn, "Mastercam's default FBM Drill operation (the shared Mill .mcam-defaults) is not found"); return NULL; }
    if (solid < 0 || solid >= F->nsolids || !F->solids[solid].xt || F->solids[solid].hedit || F->solids[solid].xnew || F->solids[solid].deleted) { snprintf(err, errn, "FBM Drill needs a solid stored in the part as it is (a solid made or edited here: save and reopen the part first)"); return NULL; }
    if (env->g.mode == FS_DEFAULTS) { snprintf(err, errn, "the machine group's Feed Calculation From defaults is NOT DECODED for FBM Drill"); return NULL; }
    if (env->grp_step) { snprintf(err, errn, "the machine group's \"Use tool's step, peck, coolant\" is NOT PORTED for FBM Drill"); return NULL; }
    const uint8_t *b = rec + 0x1228; const Solid *S = &F->solids[solid]; const McSysTol *st = mc_systol_units(metric);
    Gen g; memset(&g, 0, sizeof g); g.F = F; g.env = env; g.metric = metric; g.tol = st->tol; g.nc_tol = st->nc_tol;
    FbmToolsCtx c; memset(&c, 0, sizeof c); FbmGen q; memset(&q, 0, sizeof q); FbmHole *h = NULL; FbmSarc *sa = NULL; FbmOp *par = NULL; CamOp **ch = NULL; int nch = 0, nh = 0;
    FbmDetectParams dp; if (!fbm_detect_params(rec, recn, &dp, err, errn)) return NULL;
    if (rint32(b, 0x1c)) { snprintf(err, errn, "the operations in toolpath groups by plane / tool are NOT DECODED"); return NULL; }
    if (rec[0x1ca8 + 0x68]) { snprintf(err, errn, "independent drill operations (points created in the part) are NOT PORTED"); return NULL; }
    c.metric = metric; c.tol = st->tol; c.create = cb_create; c.topart = cb_topart; c.interferes = cb_interf; c.msg = cb_msg; c.user = &g;
    FbmToolOpts *o = &c.o; FbmGenOpts go; memset(&go, 0, sizeof go);
    #define I(x) rint32(b, x)
    #define D(x) rdbl(b, x)
    o->dia_tol = D(0xa18); o->use_part = I(0xa20); o->use_lib = I(0xa24); o->create = I(0xa28); o->standard = I(0xa2c); o->flute = I(0xa30); o->len_mode = I(0xa34); o->len_pct = D(0xa38);
    o->tip_mode = I(0xa40); o->tip_tol = D(0xa48); o->both_units = I(0xc70); o->thru.on = I(0xa78); o->thru.brk = I(0xa7c); o->thru.mode = I(0xa80); o->thru.dist = D(0xa88); o->thru.pct = D(0xa90);
    o->blind.on = I(0xac8); o->blind.brk = I(0xacc); o->blind.mode = I(0xad0); o->blind.dist = D(0xad8); o->blind.pct = D(0xae0);
    o->avoid = I(0xa98); o->avoid_mode = I(0xa9c); o->avoid_d = D(0xaa0); o->avoid_pct = D(0xaa8); o->spot_pct = D(0x210); o->spot_max = D(0x218); o->deep = I(0x1e8);
    c.spot_one = I(0x224); c.predrill_on = b[0x8c8];
    go.chamfers = I(0x188); go.deep = I(0x1e8); go.deep_ratio = D(0x1f0); go.spot = I(0x208); go.pre = b[0x8c8]; go.pilot_only = b[0x8c9]; go.pre_min = D(0x8d0); go.pre_inc = D(0x8d8); go.stl = I(0x8e0); go.stl_v = D(0x8e8);
    go.clr_m = I(0xa58); go.clr_inc = I(0xa68); go.clr = D(0xa60); go.ret_m = I(0xabc); go.ret_inc = I(0xac0); go.ret = D(0xa70);
    go.cm1 = I(0xd88); go.cm2 = I(0xd98); go.cm3 = I(0xda8); go.blk = I(0x1128);
    if (go.clr_m == 1) go.clr_m = 0;                                     /* no stock model in the part's group (FUN_1800afc40): solid height */
    int comb = I(0x228);
    #undef I
    #undef D
    if (o->both_units) { snprintf(err, errn, "\"Use both inch and metric tools\" is NOT PORTED"); return NULL; }
    const double scale = metric ? 1000.0 : 39.37007874015748; char w[256] = "";
    nh = fbm_detect_xt(S->xt, S->xt_size, scale, st->tol, st->nc_tol, &dp, &h, w, sizeof w);
    if (nh < 0) { snprintf(err, errn, "hole detection: %s", w); goto done; }
    if (!nh) { snprintf(err, errn, "no holes found on the solid"); goto done; }
    g.body = fbm_body_open(S->xt, S->xt_size, scale, w, sizeof w); if (!g.body) { snprintf(err, errn, "%s", w); goto done; }
    { char csv[1200]; site_file(csv, sizeof csv, "shared", "common/FBM/FbmToolTable.csv"); if (fbm_nominal_load(&c, csv) <= 0) { snprintf(err, errn, "Mastercam's FbmToolTable.csv is not found (its nominal sizes)"); goto done; } }
    if (!load_tools(&g, &c, rec, err, errn)) goto done;
    { const char *th = getenv("FBM_TEST_HOLES"); int k; double dv;   /* ours (tests, tools/tests/fbm_regen_changed_test.sh): a changed solid simulated on the detected holes */
      if (th && sscanf(th, "drop:%d", &k) == 1 && (k = k < 0 ? nh + k : k) >= 0 && k < nh) { memmove(h + k, h + k + 1, sizeof *h * (size_t)(nh - k - 1)); nh--; }
      else if (th && sscanf(th, "r:%d:%lf", &k, &dv) == 2 && k >= 0 && k < nh) h[k].r += dv;
      else if (th && sscanf(th, "dx:%d:%lf", &k, &dv) == 2 && k >= 0 && k < nh) { h[k].p1[0] += dv; h[k].p2[0] += dv; h[k].e1[0] += dv; h[k].e2[0] += dv; } }
    int *sel = calloc((size_t)nh + 1, sizeof *sel), ns = nh;
    for (int i = 0; i < nh; i++) sel[i] = i;
    if (env && env->select && (ns = env->select(env->sel, h, nh, sel, err, errn)) <= 0) {   /* a regeneration: FUN_1800c2a50's holes (fbm_op_regen) */
        if (!ns && !err[0]) snprintf(err, errn, "no hole of the operation is left on the solid");
        free(sel); goto done; }
    sa = calloc((size_t)ns + 1, sizeof *sa);
    for (int u = 0; u < ns; u++) { const FbmHole *x = &h[sel[u]]; const int i = u;
        FbmSarc s = { x->p1[0], x->p1[1], x->p1[2], x->p2[2], x->r, x->blind, x->ang1, x->len1, x->ang2, x->len2, x->zmax, x->zmin, x->e1[2], x->e2[2], { x->axis[0], x->axis[1], x->axis[2] }, x->reversed, x->partial }; sa[i] = s; }
    { const char *cf = getenv("FBM_CASE"); FILE *f = cf ? fopen(cf, "w") : NULL; if (f) {   /* ours (tests): this generation as a case of tools/peloader/mcmill_fbm.c */
        char csv[1200]; site_file(csv, sizeof csv, "shared", "common/FBM/FbmToolTable.csv"); fprintf(f, "METRIC %d %.9g\nDRILL\nCSV %s\n", metric, st->tol, csv);
        static const int bi[] = { 0x188, 0x1e8, 0x208, 0x8c8, 0x8e0, 0xa20, 0xa24, 0xa28, 0xa2c, 0xa30, 0xa34, 0xa40, 0xa58, 0xa68, 0xa78, 0xa7c, 0xa80, 0xabc, 0xac0, 0xac8, 0xacc, 0xad0 };
        static const int bd[] = { 0x210, 0x218, 0x8d0, 0x8d8, 0x8e8, 0xa18, 0xa38, 0xa48, 0xa60, 0xa70, 0xa88, 0xa90, 0xad8, 0xae0 };
        for (size_t i = 0; i < sizeof bi / sizeof *bi; i++) fprintf(f, "BI %x %d\n", (unsigned)bi[i], rint32(b, bi[i]));
        for (size_t i = 0; i < sizeof bd / sizeof *bd; i++) fprintf(f, "BD %x %.17g\n", (unsigned)bd[i], rdbl(b, bd[i]));
        for (int i = 0; i < c.n; i++) if (c.t[i].src != 4) { const FbmTool *t = &c.t[i]; fprintf(f, "T %d %d %d %.17g %.17g %.17g %.17g %.17g %d %d %d\n", (int)t->id, t->src, t->type, t->d, t->thr, t->tip, t->ang2, t->flute, t->left, t->pref, t->metric); if (t->pilot > 0) fprintf(f, "PILOT %.17g\n", t->pilot); }
        for (int i = 0; i < ns; i++) { const FbmSarc *z = &sa[i]; double lo = 0, hi = 1000; const double pt[3] = { z->x, z->y, fmax(z->z1, z->z2) }, ax[3] = { 0, 0, 1 };   /* the largest radius the spot clearance test lets through */
            double l1 = z->z1 >= z->z2 ? z->len1 : z->len2; for (int u = 0; u < 40; u++) { double md = (lo + hi) / 2; if (fbm_rod_clears(g.body, pt, ax, l1, md, g.nc_tol) == 1) lo = md; else hi = md; }
            fprintf(f, "S %.17g %.17g %.17g %.17g %.17g %d %.17g %.17g %.17g %.17g %.17g %.17g %.17g %.17g %.9g\n", z->x, z->y, z->z1, z->z2, z->r, z->blind, z->ang1, z->len1, z->ang2, z->len2, z->zmax, z->zmin, z->ext1, z->ext2, lo); }
        fprintf(f, "GEN\n"); fclose(f); } }
    free(sel);
    int k = fbm_gen(&c, &go, sa, ns, &q);
    if (g.failed) { snprintf(err, errn, "%s", g.why); goto done; }
    if (k < 0) { snprintf(err, errn, "%s", c.err[0] ? c.err : "nothing to drill"); goto done; }
    if (!q.nop) { snprintf(err, errn, "no hole has a usable tool"); goto done; }
    par = calloc(1, sizeof *par); par->rec = malloc(recn); memcpy(par->rec, rec, recn); par->recn = recn; par->solid = solid; memcpy(par->sldpar, rec + 0x1368, 0xa8); par->sldop = fbm_sldop_write; par->sldrw = fbm_sldop_rewrite;
    /* FUN_18010ac40: the op's tool into the part (no length) */
    for (int i = 0; i < q.nop; i++) { int ti = fbm_tool_find(&c, q.op[i].tool); if (ti >= 0 && !(c.t[ti].src & 1)) cb_topart(&c, ti, -1); }
    if (g.failed) { snprintf(err, errn, "%s", g.why); goto bad; }
    ch = calloc((size_t)q.nop + 1, sizeof *ch);
    int *kind = calloc((size_t)q.nop + 1, sizeof(int));
    for (int i = 0; i < q.nop; i++) {
        CamOp *op = child_op(&g, &c, rec, &q, &q.op[i], par, err, errn); if (!op) { free(kind); goto bad; }
        kind[nch] = q.op[i].kind; ch[nch++] = op;
    }
    /* CombineSpotOperations FUN_1800a24a0: spot ops of one plane, tool, clearance, feed plane and depth; the points appended, not sorted again */
    if (comb) for (int i = 0; i < nch; i++) if (kind[i] == 3) for (int j = i + 1; j < nch; j++) if (kind[j] == 3) {
        CamOp *x = ch[i], *y = ch[j]; static const int off[] = { 0x170, 0x178, 0x179, 0x190, 0x198, 0x1a0, 0x1a8 }; int same = x->p.tool_slot == y->p.tool_slot;
        for (size_t u = 0; u < sizeof off / sizeof *off; u++) { double va = 0, vb = 0; 
            for (int v = 0; v < x->p.nrpatch; v++) if (x->p.rpatch[v].off == off[u]) { if (x->p.rpatch[v].n == 8) memcpy(&va, x->p.rpatch[v].v, 8); else va = x->p.rpatch[v].v[0]; }
            for (int v = 0; v < y->p.nrpatch; v++) if (y->p.rpatch[v].off == off[u]) { if (y->p.rpatch[v].n == 8) memcpy(&vb, y->p.rpatch[v].v, 8); else vb = y->p.rpatch[v].v[0]; }
            if (fabs(va - vb) > g.tol) same = 0; }
        if (!same) continue;
        x->holes = realloc(x->holes, sizeof *x->holes * (size_t)(x->nholes + y->nholes + 1)); x->fbm_arc = realloc(x->fbm_arc, sizeof *x->fbm_arc * (size_t)(x->nholes + y->nholes + 1));
        for (int u = 0; u < y->nholes; u++) { x->holes[x->nholes] = y->holes[u]; x->fbm_arc[x->nholes++] = y->fbm_arc[u]; }
        cam_op_free(y); memmove(ch + j, ch + j + 1, sizeof *ch * (size_t)(nch - j - 1)); memmove(kind + j, kind + j + 1, sizeof *kind * (size_t)(nch - j - 1)); nch--; j--;
    }
    /* GroupOperations FUN_180115180: by kind, then the tool's diameter, stable */
    for (int i = 1; i < nch; i++) for (int j = i; j > 0 && (grp_rank(kind[j]) < grp_rank(kind[j - 1]) || (grp_rank(kind[j]) == grp_rank(kind[j - 1]) && ch[j]->p.tool_dia < ch[j - 1]->p.tool_dia)); j--) {
        CamOp *t = ch[j]; ch[j] = ch[j - 1]; ch[j - 1] = t; int z = kind[j]; kind[j] = kind[j - 1]; kind[j - 1] = z; }
    free(kind);
    if (nch > 64) { snprintf(err, errn, "more than 64 drill operations (a limit here)"); goto bad; }
    /* the history op's holes: their faces by name record and box centre */
    par->hole = calloc((size_t)nh, sizeof *par->hole);
    for (int i = 0; i < nh; i++) {
        if (h[i].nface > FBM_HOLE_FACES) { snprintf(err, errn, "a hole of more than %d faces (a limit here)", FBM_HOLE_FACES); goto bad; }
        uint64_t *id = calloc((size_t)h[i].nface + 1, 8); double (*ct)[3] = calloc((size_t)h[i].nface + 1, sizeof *ct);
        par->hole[i].nface = h[i].nface; par->hole[i].face = id; par->hole[i].centre = (const double (*)[3])ct; par->nhole = i + 1;
        for (int f = 0; f < h[i].nface; f++) { char wy[300] = ""; id[f] = sld_pick_of_face(F, S, h[i].face[f], ct[f], wy, sizeof wy);
            if (!id[f]) { snprintf(err, errn, "the solid's history op: the hole face %d has no name (%s)", h[i].face[f], wy); goto bad; } }
    }
    /* the new tools into the part, then every op's number / slot and each arc's tool */
    int t0 = F->ntools; if (t0 + g.nnt > 256) { snprintf(err, errn, "more than 256 tools in the part"); goto bad; }
    par->narc = q.narc; par->raw = calloc((size_t)q.narc + 1, sizeof *par->raw); par->arctool = calloc((size_t)q.narc + 1, sizeof(int));
    for (int i = 0; i < q.narc; i++) {
        fbm_arc_raw(&q.arc[i], par->raw[i]); int ti = q.arc[i].a.tool ? fbm_tool_find(&c, q.arc[i].a.tool) : -1, rf = ti >= 0 ? c.t[ti].ref : REF_NOM;
        par->arctool[i] = rf >= REF_NOM || (rf >= REF_LIB && rf < REF_NEW) ? -1 : rf >= REF_NEW ? t0 + rf - REF_NEW : rf;
    }
    /* a slot for each new tool, so that its ops find it whatever its number (the save gives it the part's own: TpToolList::OpenSlot) */
    for (int i = 0, sl = 0; i < g.nnt; i++) { for (int used = 1; used;) { sl++; used = 0; for (int k2 = 0; k2 < F->ntools; k2++) used |= F->tools[k2].slot == sl; } g.nt[i].slot = sl; }
    for (int i = 0; i < nch; i++) for (int j = 0; j < g.nnt; j++) if (ch[i]->p.tool_slot == -2 - j) ch[i]->p.tool_slot = g.nt[j].slot;
    for (int i = 0; i < q.narc; i++) if (par->arctool[i] >= t0) { int used = 0; for (int j = 0; j < nch; j++) used |= ch[j]->p.tool_slot == g.nt[par->arctool[i] - t0].slot;
        if (!used) { snprintf(err, errn, "a hole takes a new tool that no operation uses"); goto bad; } }
    for (int i = 0; i < nch; i++) if (!cam_generate(F, ch[i])) { snprintf(err, errn, "drill operation %d: %s", i + 1, ch[i]->error); goto bad; }
    for (int i = 0; i < g.nnt; i++) { tool_copy(&F->tools[F->ntools], &g.nt[i]); F->ntools++; }
    par->nchild = nch; *child = ch; *nchild = nch; ch = NULL; goto done;
bad:
    for (int i = 0; i < nch; i++) cam_op_free(ch[i]);
    free(ch); fbm_op_free(par); par = NULL;
done:
    for (int i = 0; i < g.nnt; i++) tool_free(&g.nt[i]);
    free(g.nt); if (g.lib.t) toollib_free(&g.lib); if (g.body) fbm_body_close(g.body);
    fbm_gen_free(&q); fbm_tools_free(&c); free(h); free(sa);
    return par;
}

/* ---- regeneration of a stored parent (formats/fbm_probe_stock_plan.md 1.11 / 1.12) ----
   BnciFbmDrill @1800a0650 (mm l.108195): the op's solid by its record's idn (+0x1e88, fill_in_ent_idn: class 0x10000, else "invalid solid entity ID!", mm l.108280), then FUN_1800d4380 ->
   FUN_1800d3ca0 (mm l.148632): the tools loaded again (FUN_18010b9e0), the stored arcs (TP kind 0x27) matched with the solid's holes (FUN_1800c2a50,
   mm l.136063), then FUN_1800aa090 (mm l.116588): InitArcList FUN_1800aab60 + InitOperationsFromArcList FUN_1800ae730 on those holes - the
   whole generation again, with the record's settings (FUN_1800d3ca0 copies the stored block over the op's, l.148720-148770). fbm_gen() is that
   generation, so a regeneration is fbm_op_make() on the record and the solid, PROVIDED the holes it starts from are the stored ones.
   FUN_1800c2a50's matching of stored arcs to a changed solid (FUN_1800c6400, FUN_1800c5cf0 flags 2 / 0x20 / 0x40, the unmatched holes dropped with
   warning mcmillres 0xc6 / 299) is NOT PORTED: the holes of the new detection must equal the stored top-level arcs' hole copies (arc +0x00..+0xc0
   but the flag byte +0x58 and the cones +0x70 / +0x78, which depend on the arc's kind), else refused. With equal holes the matching gives each
   stored arc its own hole (flags 0), so nothing of it changes the result. */
static int stored_arcs(const McamFile *F, int32_t id, unsigned char (**arc)[FBM_ARC_RAW], int *narc, int32_t *kid, int *nkid, int maxkid, char *err, size_t errn)
{
    McwFile m; char e2[300] = ""; *arc = NULL; *narc = 0; *nkid = 0;
    if (!F->path[0] || !mcw_open(&m, F->path, e2, sizeof e2)) { snprintf(err, errn, "the part file cannot be read again for the operation's stored holes (%s)", e2); return 0; }
    for (int i = 0; i < m.nseg; i++) {
        const McwSeg *sg = &m.seg[i]; if (sg->kind != SEG_ENT || sg->cls != 0x4000 || sg->len < 4 + 0x388) continue;
        const uint8_t *t = m.d + sg->off + 4; int32_t oid; int16_t kind; uint32_t cls; memcpy(&cls, t, 4); memcpy(&oid, t + 0x68, 4); memcpy(&kind, t + 0x90, 2);
        int32_t sub; memcpy(&sub, t + 0x2c, 4);
        if (cls != 0x4000 || sub != 2 || oid != id) continue;
        if (kind == 0x27) { *arc = realloc(*arc, sizeof **arc * (size_t)(*narc + 1)); memcpy((*arc)[(*narc)++], t + 0xa0, FBM_ARC_RAW); }
        else if (kind == 0x17 && *nkid < maxkid) memcpy(&kid[(*nkid)++], t + 0x98, 4);
        else if (kind == 0x17) { snprintf(err, errn, "more than %d child operations (a limit here)", maxkid); mcw_close(&m); return 0; }
    }
    mcw_close(&m); return 1;
}
/* ---- FUN_1800c2a50 LoadFromOperation's matching of the stored arcs with the solid's holes (formats/fbm_probe_stock_plan.md 1.14). The arc = a TP kind
   0x27 record's +0xa0 (0x298 bytes), the hole = its 0xc0-byte copy (sDetectDrill +0x28) in its view (FUN_1800c7760: Top = as detected). tol = mccore tol. */
typedef struct { unsigned char (*arc)[FBM_ARC_RAW]; int narc; double tol; const FbmEnv *env; } RegenSel;
static void sel_msg(const RegenSel *r, long n)
{
    char b[300]; snprintf(b, sizeof b, "%ld %s  %s", n, "features do not match existing solid and will be discarded.", "Redetection is recommended.");   /* mm l.136784-136829: mcmillres 198, 299 */
    if (r->env && r->env->msg) r->env->msg(r->env->user, b);
}
static int regen_select(void *u, const FbmHole *h, int nh, int *idx, char *err, size_t errn)
{
    const RegenSel *r = u; const double tol = r->tol;
    int *top = calloc((size_t)r->narc + 1, sizeof *top), nt = 0, *hv = calloc((size_t)nh + 1, sizeof *hv), nv = 0;
    unsigned char (*sb)[0xc0] = calloc((size_t)nh + 1, sizeof *sb);
    for (int i = 0; i < r->narc; i++) { int32_t p; int16_t pl; memcpy(&p, r->arc[i] + 0xc4, 4); memcpy(&pl, r->arc[i] + 0x1f8, 2);
        if (p) continue;                                                  /* a child arc (a chamfer / pre-drill of a hole): not matched (l.136225-136310) */
        if (pl > 0) { snprintf(err, errn, "a stored hole with a reverse plane (arc +0x1f8): its reversed copy (FUN_18020abc0) in the matching is NOT PORTED"); goto bad; }
        if (r->arc[i][0xdc]) { snprintf(err, errn, "a stored hole with edited hole data (arc +0xdc = %d): copying it back (FUN_1800c2a50 l.136485-136497) is NOT PORTED", r->arc[i][0xdc]); goto bad; }
        int16_t vw; memcpy(&vw, r->arc[i] + 0xe4, 2); if (vw != 1) { snprintf(err, errn, "a stored hole in a plane other than Top: NOT PORTED"); goto bad; }
        top[nt++] = i; }
    for (int j = 0; j < nh; j++) { if (h[j].view < 1 || !(h[j].r > tol)) continue;   /* FUN_1800c3ff0: "invalid data" dropped (l.137166-137188) */
        if (h[j].view != 1) { snprintf(err, errn, "a detected hole in a plane other than Top: NOT PORTED"); goto bad; }
        fbm_sarc_bytes(&h[j], sb[nv]); hv[nv++] = j; }
    /* FUN_1800c6400 (l.138858-139757): pass A (records outer, holes inner: f == 0 and not moved), pass B (needs a reverse plane: none), pass C (holes outer:
       a hole the stored arc's rigidly moved copy): the records rewritten for a moved hole (planes, rewrite_ent_assoc, read roughly) - NOT PORTED, refused */
    { char *ua = calloc((size_t)nt + 1, 1), *uh = calloc((size_t)nv + 1, 1);
      for (int i = 0; i < nt; i++) for (int j = 0; j < nv; j++) if (!uh[j] && !fbm_arc_flags(r->arc[top[i]], sb[j], tol) && !fbm_arc_moved(r->arc[top[i]], sb[j], tol)) { ua[i] = uh[j] = 1; break; }
      int mv = 0; for (int j = 0; j < nv; j++) for (int i = 0; i < nt && !uh[j]; i++) if (!ua[i] && fbm_arc_moved(r->arc[top[i]], sb[j], tol)) mv = 1;
      free(ua); free(uh);
      if (mv) { snprintf(err, errn, "a hole of the operation was moved on the solid: FUN_1800c6400's rewrite of its record (planes, the 0x27 record) is NOT PORTED"); goto bad; } }
    /* FUN_1800c2a50 block 1 (l.136390-136525): holes outer, the remaining records inner; pass 0 f == 0, pass 1 f == 0 or f2 == 0 (f2 = 0 without a reverse
       plane: the first remaining record); the hole kept as detected (alt = the template); blocks 2 / 3 then have nothing left on one side */
    int *arc_of = calloc((size_t)nv + 1, sizeof *arc_of); char *ua = calloc((size_t)nt + 1, 1); int nm = 0;
    for (int j = 0; j < nv; j++) arc_of[j] = -1;
    for (int pass = 0; pass < 2; pass++) for (int j = 0; j < nv; j++) { if (arc_of[j] >= 0) continue;
        for (int i = 0; i < nt; i++) if (!ua[i] && (pass || !fbm_arc_flags(r->arc[top[i]], sb[j], tol))) { ua[i] = 1; arc_of[j] = i; nm++; break; } }
    if (nv > nm) sel_msg(r, nv - nm);                                     /* the holes left: discarded (l.136784-136810) */
    else if (nt > nm) sel_msg(r, nt - nm);                                /* the records left: deleted (l.136815-136829) */
    /* back in the records' database order (l.136891-136966): the holes of the matched records, record by record */
    int n = 0; for (int i = 0; i < nt; i++) for (int j = 0; j < nv; j++) if (arc_of[j] == i) idx[n++] = hv[j];
    free(arc_of); free(ua); free(top); free(hv); free(sb);
    return n;
bad:
    free(top); free(hv); free(sb); return -1;
}
FbmOp *fbm_op_regen(McamFile *F, int pi, const FbmEnv *env, CamOp ***child, int *nchild, char *err, size_t errn)
{
    *child = NULL; *nchild = 0; err[0] = 0;
    if (pi < 0 || pi >= F->nops || F->ops[pi].opcode != 0x88 || !F->ops[pi].raw || F->ops[pi].raw_n < 0x2938) { snprintf(err, errn, "not a stored FBM Drill operation"); return NULL; }
    if (F->major == 0x14) { snprintf(err, errn, "FBM Drill in a Mastercam 2018 part is NOT PORTED"); return NULL; }
    const Op *o = &F->ops[pi]; int32_t sidn; memcpy(&sidn, o->raw + 0x1e88, 4);
    int solid = -1; for (int k = 0; k < F->nsolids; k++) if (F->solids[k].idn == sidn && !F->solids[k].deleted) solid = k;
    if (solid < 0) { snprintf(err, errn, "BnciFbmDrill() - invalid solid entity ID!"); return NULL; }   /* its log text, then it returns (mm l.108280-108283) */
    int16_t lk; memcpy(&lk, o->raw + 0x1228, 2);
    /* the detection runs on the body before the history op (FUN_180069e90: FUN_18026c170 rolls the history back to it, decomp of mcgeomsld, 1.14): ours detects
       on the solid as it is, so only when that op is the last one of the history */
    { const Solid *S = &F->solids[solid]; int at = -1;
      for (int k = 0; S->hist_ok && k < S->nops; k++) if (S->ops[k].type == 0x1b && S->ops[k].size >= S->ops[k].base_n + 8) { int32_t l2; memcpy(&l2, S->ops_raw + S->ops[k].off + S->ops[k].base_n + 4, 4); if (l2 == lk) at = k; }
      if (!S->hist_ok || at < 0) { snprintf(err, errn, "the solid's history has no FBM Drill op of link %d", lk); return NULL; }
      if (at != S->nops - 1 || S->pos != S->nops) { snprintf(err, errn, "the solid's history has operations after (or is rolled back before) the FBM Drill op: the detection on the body before it (the history rolled back, FUN_18026c170) is NOT PORTED"); return NULL; } }
    unsigned char (*arc)[FBM_ARC_RAW] = NULL; int narc = 0, nkid = 0; int32_t kid[64];
    if (!stored_arcs(F, o->id, &arc, &narc, kid, &nkid, 64, err, errn)) return NULL;
    if (!narc) { free(arc); snprintf(err, errn, "the operation holds no holes (TP kind 0x27 records)"); return NULL; }
    RegenSel rs = { arc, narc, mc_systol_units(mcam_is_metric(F))->tol, env };
    FbmEnv e2 = *env; e2.select = regen_select; e2.sel = &rs;
    FbmOp *par = fbm_op_make(F, o->raw, o->raw_n, solid, &e2, child, nchild, err, errn);
    free(arc);
    if (!par) return NULL;
    par->file_id = o->id; memcpy(par->old_child, kid, sizeof(int32_t) * (size_t)nkid); par->nold = nkid;
    par->file_link = lk;
    return par;
}
