/* fbm_tools.c - FBM Drill's tool choice, ported from mcmill.dll's CFBM_Tools (decomp/mcmill_all.c, line numbers "mm l.N").
   Checked against the DLL: tools/tests/fbm_tools_oracle.sh. Milling machines only (tools +0x174c == 1): the router's Bradpt / block drill
   rules (== 3) and the circle mill / helix bore types 8 / 10 / 11 are refused. */
#include "fbm_tools.h"
#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int is_tap(int t) { return t == 4 || t == 5; }                 /* FUN_18010b9d0, mm l.188889 */
/* mccore Cnc::Tool::is_drill_tool @1800daa60 = not is_mill_tool (decomp/mccore_toolfilt.c:2549) */
static int is_drill(int t) { return !((unsigned)t < 26 && (0x3affc00 >> t & 1)); }
/* FUN_1800fa020 (mm l.174841): the (hole type, tool type) table */
static const short TYPES[][2] = { { 1, 3 }, { 1, 22 }, { 1, 2 }, { 1, 1 }, { 2, 4 }, { 3, 5 }, { 4, 6 }, { 5, 7 }, { 6, 10 }, { 6, 8 }, { 7, 9 }, { 8, 10 }, { 9, 12 }, { 10, 10 }, { 11, 3 } };
#define NTYPES ((int)(sizeof TYPES / sizeof *TYPES))
static int tool_type_of(int hole) { for (int i = 0; i < NTYPES; i++) if (TYPES[i][0] == hole) return TYPES[i][1]; return -1; }   /* FUN_18010a4d0 */
static int hole_type_of(int tool, int kind)                            /* FUN_1801072e0, mm l.185137 */
{
    int r = -1; for (int i = 0; i < NTYPES; i++) if (TYPES[i][1] == tool) { r = TYPES[i][0]; break; }
    return kind == 5 ? 8 : kind == 6 ? 9 : kind == 7 ? 10 : kind == 8 ? 11 : r;
}
static int type_fits(int hole, int tool)                               /* FUN_180101190, mm l.180801 */
{
    if (hole < 1 || hole > 11) return 0;
    switch (hole) {
    case 6: return ((tool - 8) & ~2) == 0;
    case 7: return tool == 9;
    case 8: case 10: return tool == 10;
    case 9: return 0;
    default: return tool >= 0 && tool < 23 && (0x4004fe >> tool & 1);
    }
}
static int interf(FbmToolsCtx *c, const FbmArc *a, double d);
static void say(FbmToolsCtx *c, const char *s) { if (c->msg) c->msg(c, s); }

/* ---- the nominal sizes: FUN_1800f68d0 (mm l.172423) + the sort FUN_1800f8e20 (mm l.173947: the smallest diameter first, in file order) ---- */
int fbm_nominal_load(FbmToolsCtx *c, const char *path)
{
    free(c->nom); c->nom = NULL; c->nnom = 0;
    FILE *f = fopen(path, "r"); if (!f) return -1;
    char line[4096]; int cap = 0;
    while (fgets(line, sizeof line, f)) {
        char *p = strstr(line, "//"); if (p) *p = 0;
        line[strcspn(line, "\r\n")] = 0;
        char *fl[10]; int nf = 0; p = line;
        while (nf < 10) { fl[nf++] = p; char *q = strchr(p, ','); if (!q) break; *q = 0; p = q + 1; }
        if (nf < 10) continue;                       /* case 9 is where an entry is stored */
        FbmNominal m; memset(&m, 0, sizeof m); int metric = 0;
        const char *k = fl[0];
        m.type = !strcasecmp(k, "M") ? 10 : !strcasecmp(k, "D") ? 3 : !strcasecmp(k, "R") ? 6 : !strcasecmp(k, "CS") ? 9 : !strcasecmp(k, "T") ? 4 : 0;
        m.d = atof(fl[1]); m.thr = atof(fl[4]); m.minor = atof(fl[5]);
        if (toupper((unsigned char)fl[6][0]) == 'Y') m.left = 1;
        if (toupper((unsigned char)fl[7][0]) == 'M') m.native = metric = 1;
        m.minlen = atof(fl[8]); m.inc = atof(fl[9]);
        if (m.type == 0 && m.thr > c->tol) m.type = 4;
        if (m.left && is_tap(m.type)) m.type = 5;
        if (is_tap(m.type)) { if (m.minor < c->tol || m.d <= m.minor || m.thr < c->tol || m.d < c->tol) continue; }   /* BAD TAP DATA */
        else if (m.type != 10 && m.minor > c->tol && m.d <= m.minor) continue;                                        /* BAD DATA */
        if (!m.type || m.d == 0 || !fl[3][0]) continue;
        if (metric != c->metric) {                   /* FUN_1800f5b50 / FUN_1800f5aa0 */
            double s = c->metric ? 25.4 : 1 / 25.4;
            #define CV(x) do { if ((x) > 0) (x) = c->metric ? (x) * 25.4 : (x) / 25.4; } while (0)
            CV(m.d); CV(m.minor); CV(m.minlen); CV(m.inc); (void)s;
            m.thr = m.thr < c->tol ? 0 : c->metric ? 1.0 / m.thr * 25.4 : 1.0 / (m.thr / 25.4);   /* FUN_1800f8f80 / FUN_1800f8330 */
        }
        if (c->nnom == cap) { cap = cap ? 2 * cap : 256; c->nom = realloc(c->nom, sizeof *c->nom * (size_t)cap); }
        int i = c->nnom++; while (i > 0 && c->nom[i - 1].d > m.d) { c->nom[i] = c->nom[i - 1]; i--; }
        c->nom[i] = m;
    }
    fclose(f); return c->nnom;
}
void fbm_tools_add(FbmToolsCtx *c, const FbmTool *t)
{
    if (c->n == c->cap) { c->cap = c->cap ? 2 * c->cap : 64; c->t = realloc(c->t, sizeof *c->t * (size_t)c->cap); }
    c->t[c->n++] = *t;
}
void fbm_tools_free(FbmToolsCtx *c) { free(c->t); free(c->nom); c->t = NULL; c->nom = NULL; c->n = c->cap = c->nnom = 0; }
int fbm_tool_find(const FbmToolsCtx *c, int64_t id) { if (id > 0) for (int i = 0; i < c->n; i++) if (c->t[i].id == id) return i; return -1; }

/* FUN_180111ba0 (mm l.193978): the tool's tip T against the wanted W */
static int tip_ok(const FbmToolsCtx *c, double t, double w)
{
    if (w < -c->tol) return 1;
    return c->o.tip_mode == 0 ? fabs(t - w) <= c->o.tip_tol : c->o.tip_mode == 1 ? w <= t : c->o.tip_mode == 2 ? t <= w : 0;
}
static int src_1119a0(int s) { return !(s & 1) ? 0 : (s & 2) ? 1 : s >> 2 & 1; }   /* FUN_1801119a0 */

/* GetClosestMatchingTool FUN_180105e20, mm l.184314 */
int fbm_tool_closest(FbmToolsCtx *c, FbmSearch *s)
{
    const double tol = c->tol;
    if (c->n < 1) return -1;
    if (s->only == -1) s->mask |= 1;
    double big = -1; for (int i = 0; i < c->n; i++) if (big < c->t[i].d) big = c->t[i].d;   /* tools +0xb60: FUN_1801073f0(0, 0, 0) */
    if (big < s->target) s->target = big;
    if (c->o.dia_tol + big < s->max) s->max = c->o.dia_tol + big;
    if (s->max < s->min - tol) return -1;
    double best = big, th = 0; int bi = -1, pref = -1, exact = 0;
    if (is_tap(s->type)) {
        th = fabs(s->thr);
        if (th <= tol) { snprintf(c->err, sizeof c->err, "a tap without a thread value"); return -1; }   /* FUN_1800fcd40 */
    }
    if (s->type == 0x13) { if (s->target <= s->rad * 2) return -1; }
    else if (s->type) s->rad = -1;
    if (s->type) {
        if (!is_drill(s->type)) { if (s->type != 0x11) s->tip = s->tip_tol = -1; }
        else s->ang = s->ang_tol = -1;
    }
    for (int i = 0; i < c->n; i++) {
        const FbmTool *t = &c->t[i];
        if (s->type >= 1 && t->type != s->type) continue;
        if (s->mask > 0 && !(s->mask & t->src & 7)) continue;
        if (!(s->min <= t->d) || (s->left && t->left <= 0) || !(s->len < 0 || s->len <= t->flute)) continue;
        if (is_tap(s->type) && th > 0 && !(fabs(th - t->thr) <= tol)) continue;
        if (s->rad > 0 && t->type == 0x13 && !(s->rad <= t->rad)) continue;
        if (tol <= s->tip && tol <= s->tip_tol && !tip_ok(c, fabs(180.0 - t->tip) < tol ? 0 : t->tip, s->tip)) continue;
        if (tol <= s->ang && tol <= s->ang_tol && !tip_ok(c, fabs(90.0 - t->ang2) < tol ? 0 : t->ang2, s->ang)) continue;
        if (s->only == 1 ? src_1119a0(t->src) : s->only == -1 ? !src_1119a0(t->src) : 0) continue;
        if (!(t->d <= tol + s->max)) continue;
        double dd = fabs(s->target - t->d);
        if (dd < best) { best = dd; bi = i; }
        if (dd < tol) { exact++; if (t->pref && pref < 0) pref = i; }
    }
    if (bi >= 0 && exact > 1 && pref >= 0) return pref;
    return bi;
}

/* FUN_180108290 (mm l.186001): the nearest size below (dir < 0) / above D among the tools of one source */
static double near_tool(const FbmToolsCtx *c, int dir, int type, int src, double d, double thr)
{
    double best = 1e38, r = -1;
    for (int i = 0; i < c->n; i++) {
        const FbmTool *t = &c->t[i];
        if ((type >= 1 && t->type != type) || !(t->src & src)) continue;
        if (thr > c->tol && fabs(t->thr - thr) > c->tol) continue;
        if (!c->o.both_units && t->metric != c->metric) continue;
        if (dir < 0 ? !(t->d < d) : !(d < t->d)) continue;
        double q = fabs(t->d - d); if (q < best) { best = q; r = t->d; }
    }
    return r;
}
/* FUN_1800f60a0 (mm l.172094) on the sorted table */
static double near_nominal(const FbmToolsCtx *c, int dir, int type, double d, double thr)
{
    double r = -1; if (!is_tap(type)) thr = -1;
    for (int i = 0; i < c->nnom; i++) {
        const FbmNominal *m = &c->nom[i];
        if (type >= 1 && m->type != type) continue;
        if (!(thr <= 0 || m->thr <= c->tol || fabs(thr - m->thr) <= c->tol)) continue;
        if (!c->o.both_units && m->native != c->metric) continue;
        if (dir < 0) { if (d <= m->d) break; r = m->d; }
        else if (d < m->d) { r = m->d; break; }
    }
    return r;
}
static double std_size(const FbmToolsCtx *c, int dir, int type, double d, double thr, int *which)
{
    double v[3] = { near_tool(c, dir, type, 1, d, thr), near_tool(c, dir, type, 2, d, thr), near_nominal(c, dir, type, d, thr) }, best = 1e38;
    static const int W[3] = { 1, 2, 4 }; int w = 0; double r = -1;
    for (int k = 0; k < 3; k++) if (v[k] > c->tol && (dir < 0 ? v[k] < d : d < v[k]) && fabs(d - v[k]) < best) { best = fabs(d - v[k]); w = W[k]; r = v[k]; }
    if (which) *which = w;
    return r;
}
double fbm_std_below(const FbmToolsCtx *c, int type, double d, double thr, int *which) { return std_size(c, -1, type, d, thr, which); }   /* mm l.186102 */
double fbm_std_above(const FbmToolsCtx *c, int type, double d, double thr, int *which) { return std_size(c, 1, type, d, thr, which); }    /* mm l.185870 */

double fbm_tip_len(const FbmToolsCtx *c, double d, double angle)       /* mm l.178500 */
{
    d = fabs(d); angle = fabs(angle);
    return d > c->tol && c->tol < angle ? tan((90.0 - angle * 0.5) * 0.01745329251994329) * d * 0.5 : 0.0;
}
static double lead_len(const FbmToolsCtx *c, double d)                 /* FUN_18010a2b0, mm l.187511 */
{
    if (!c->o.avoid) return 0;
    return c->o.avoid_mode == 0 ? c->o.avoid_d : c->o.avoid_mode == 1 ? c->o.avoid_pct / 100.0 * d : 0;
}
static double break_len(const FbmToolsCtx *c, const FbmArc *a)         /* FUN_180107d30, mm l.185730 */
{
    int ti = fbm_tool_find(c, a->tool), tap = 0; double d = a->d, r = 0;
    if (ti >= 0) { d = c->t[ti].d; tap = c->t[ti].type >= 4 && c->t[ti].type < 7; if (a->type >= 2 && a->type < 5) tap = 1; }
    if (d < c->tol) return 0;
    int on = a->blind ? c->o.blind.on : c->o.thru.on, brk = a->blind ? c->o.blind.brk : c->o.thru.brk, mode = a->blind ? c->o.blind.mode : c->o.thru.mode;
    if (on && brk) { double q = mode == 0 ? (a->blind ? c->o.blind.dist : c->o.thru.dist) : mode == 1 ? (a->blind ? c->o.blind.pct : c->o.thru.pct) / 100.0 * d : 0; if (q > 0) r = q; }
    if (tap) { double q = lead_len(c, d); if (r < q) r = q; }
    return r;
}
/* FUN_1800fd180, mm l.177287 */
double fbm_need_len(const FbmToolsCtx *c, const FbmArc *a, const FbmArc *all, int n)
{
    const double tol = c->tol;
    int ti = fbm_tool_find(c, a->tool), type, left = 0, native; double d, thr;
    if (ti < 0) { type = tool_type_of(a->type); d = a->d; thr = a->thr <= tol ? -1 : a->thr; native = c->metric; }
    else { type = c->t[ti].type; d = c->t[ti].d; thr = c->t[ti].thr; left = c->t[ti].left != 0; native = c->t[ti].metric != 0; }
    double minlen = -1, inc = -1;                                      /* FUN_18010a200 + FUN_1800f5f70, mm l.187494 / l.172050 */
    for (int i = 0; i < c->nnom; i++) {
        const FbmNominal *m = &c->nom[i];
        if ((type < 1 || m->type == type) && (thr <= tol || fabs(m->thr - thr) <= c->o.dia_tol) && m->left == left && m->native == native && fabs(d - m->d) <= c->o.dia_tol) { minlen = m->minlen; inc = m->inc; break; }
    }
    if (c->o.flute && c->o.len_mode == 2) inc = c->o.len_pct / 100.0 * d;
    double tip = a->tip > 180.0 ? 0 : a->tip;
    if (tip <= tol) tip = a->type >= 8 && a->type < 11 ? 0 : 90.0;
    double top = a->ext_top <= a->top ? a->top : a->ext_top, L = fabs(top - a->bot);
    if (all) {
        double hi = -1e38, lo = 1e38; int k = 0;                       /* FUN_180104980: the other arcs at this location */
        for (int i = 0; i < n; i++) if (all[i].id != a->id && fabs(all[i].x - a->x) <= tol && fabs(all[i].y - a->y) <= tol) { k++; if (hi < all[i].top) hi = all[i].top; if (all[i].bot < lo) lo = all[i].bot; }
        if (k && lo < hi && L < hi - lo) L = hi - lo;
        if (c->o.flute && c->o.len_mode == 0) {                        /* FUN_1801047b0: one tool for all depths */
            for (int i = 0; i < n; i++) {
                if (!(a->d <= 0 || fabs(a->d - all[i].d) < tol)) continue;
                if (a->type >= 1 && all[i].type != a->type) continue;
                if (a->type == 1 ? !(a->d <= all[i].d) : !(fabs(all[i].d - a->d) <= c->o.dia_tol)) continue;
                if (!(a->thr <= 0 || fabs(all[i].thr - a->thr) <= tol)) continue;
                if (hi < all[i].top) hi = all[i].top;
                if (all[i].bot < lo) lo = all[i].bot;
            }
            if (lo < hi && L < hi - lo) L = hi - lo;
        }
    }
    if (tip > tol) L += fbm_tip_len(c, a->d, tip);
    double b = break_len(c, a); if (tol < b) L += b;
    if (tol < inc) { double lim = L - tol; L = inc; while (L < lim) L += inc; }
    return L < minlen ? minlen : L;
}

/* SetConflictState FUN_18010efe0, mm l.191716; the spot (0x20) and chamfer (0x10) flags are set by those stages */
void fbm_conflict(FbmToolsCtx *c, FbmArc *a, const FbmArc *under)
{
    a->flags = 0;
    int ti = fbm_tool_find(c, a->tool);
    if (ti < 0) { a->tool = 0; a->flags |= 1; return; }
    const FbmTool t = c->t[ti];
    if (is_tap(t.type) && fabs(a->thr - t.thr) > c->tol) { a->thr = t.thr; say(c, "CFBM_Tools::SetConflictState() - had to update thread value"); }
    if ((t.type >= 4 && t.type <= 8) || t.pilot > c->tol) {            /* FUN_180111b50: taps, reamers, bores, counterbores, and tools with a pilot size */
        double big = -1; int k = c->predrill ? c->predrill(c, a, &big) : 0;
        if (k < 1) big = -1;
        a->flags |= 8;
        if (under && under->d > c->tol && (big <= under->d || t.d <= under->d)) a->flags &= ~8;
        if (c->predrill_on && k > 0) a->flags &= ~8;
    }
    if (c->o.flute && t.flute < a->depth) a->flags |= 2;
}
/* FUN_1800fbbc0 (mm l.176258): the tool TI given to the arc; 1 when the arc changed */
static int give_tool(FbmToolsCtx *c, FbmArc *a, int ti)
{
    const FbmTool *t = &c->t[ti]; FbmArc o = *a;
    if (t->id < 1) return -1;
    a->thr = 0; a->tool = t->id;
    if (is_tap(t->type)) a->thr = t->thr;
    if ((t->type >= 4 && t->type < 8) || !type_fits(a->type, t->type)) a->type = hole_type_of(t->type, a->kind);
    fbm_conflict(c, a, NULL);
    return memcmp(&o, a, sizeof o) != 0;
}
/* AssignToolToArc FUN_1800fbd30, mm l.176363 */
int fbm_assign_tool(FbmToolsCtx *c, FbmArc *a, int type, double min_dia, const FbmArc *all, int n)
{
    const FbmToolOpts *o = &c->o; const double tol = c->tol; double L = -1;
    a->tool = 0; a->flags = 0;
    if (a->type == 8 || a->type == 10 || a->type == 11) { snprintf(c->err, sizeof c->err, "FBM Drill: circle mill, helix bore and block drill holes are NOT DECODED"); return -1; }
    if (0 < a->thr && !is_tap(type)) say(c, "CFBM_Tools::AssignToolToArc () - hole has threads defined, but tool type is not a tap!");
    if (a->d < min_dia) { say(c, "CFBM_Tools::AssignToolToArc () - minimum dia limit is greater than hole dia"); min_dia = -1; }
    int wantlen = o->flute || o->deep;
    if (wantlen) L = fbm_need_len(c, a, all, n);
    const double D = a->d; double target = -1; int std = 0;
    if (o->create && o->standard) {
        std = 1;
        target = a->kind == 4 ? fbm_std_above(c, type, D - tol, 0, NULL) : fbm_std_below(c, type, D + tol, a->thr, NULL);
        if (target > tol && a->kind == 1 && is_tap(type) && o->dia_tol < fabs(target - D)) target = -1;
    }
    if (target <= tol) target = D;
    int mask = (o->use_part ? 1 : 0) | (o->use_lib ? 2 : 0) | (o->create ? 4 : 0);   /* FUN_18010a390 */
    FbmSearch s = { type, target, min_dia, target /* FUN_18010a580: max = target */, -1, L, a->thr, a->thr < 0, a->tip, o->tip_tol, -1, -1, mask, mask == 4 ? -1 : 0 };
    FbmSearch s0 = s; int i = fbm_tool_closest(c, &s0);
    if (a->kind == 2 && i >= 0 && min_dia <= c->t[i].d) { target = c->t[i].d; a->d = c->t[i].d; }
    int ok = 0;
    if (i < 0) {
        if (mask != 4) {
            /* the search record keeps what the first search capped (target, max) */
            s0.type = s.type; if (a->type == 7 || a->type == 9) { s0.tip = a->tip; s0.tip_tol = o->tip_tol; } else s0.tip = s0.tip_tol = -1;
            s0.len = -1;
            i = fbm_tool_closest(c, &s0);
            if (i >= 0 && !o->create) ok = 1;
        }
    } else if (fabs(c->t[i].d - D) <= o->dia_tol) ok = 1;
    if (ok) {
        if (o->create && !(c->t[i].src & 1)) { i = c->topart(c, i, L); if (i < 0) i = -1; }
        if (i >= 0 && give_tool(c, a, i) >= 0) return i;
    }
    if (!o->create) return -1;
    double tip = a->tip > 180.0 ? 0 : a->tip, len = -1;
    if (wantlen) {
        int m = o->flute ? o->len_mode : 0;
        if (m < 0 || m > 2) return -1;
        len = fbm_need_len(c, a, m == 0 ? all : NULL, m == 0 ? n : 0);
        if (len <= 0) return -1;
    }
    int fits = 1;
    if (a->type == 7 || a->type == 9 || D < target) fits = !interf(c, a, target);
    if ((std && o->dia_tol < fabs(D - target)) || !fits) { a->tool = 0; return -1; }
    if (len < tol) len = fbm_need_len(c, a, all, n);
    i = c->create(c, type, target, a->thr, len, tip, type == 5);
    if (i < 0) { a->tool = 0; return -1; }
    return give_tool(c, a, i) < 0 ? -1 : i;
}
/* FUN_1800fe690, mm l.178277: the spot drill's depth under the hole's top, and its diameter there (FUN_1800fe8f0) */
void fbm_spot_depth(const FbmToolsCtx *c, const FbmArc *a, double angle, double *depth, double *dia)
{
    double D = a->d; int ti = fbm_tool_find(c, a->tool);
    if (ti >= 0) { const FbmTool *t = &c->t[ti]; if (((t->type >= 4 && t->type <= 8) || t->type == 10) && t->pilot > c->tol && D < t->d) D = t->d; }
    double full = fbm_tip_len(c, D, angle), part = fbm_tip_len(c, c->o.spot_pct / 100.0 * D, angle), r = c->o.spot_max;
    if (c->o.spot_pct <= c->tol + 100.0 && full <= r) r = full;
    if (part <= r) r = part;
    if (fabs(a->top - a->bot) <= r) r = fabs(a->top - a->bot);
    *depth = r; *dia = tan(angle * 0.5 * 0.01745329251994329) * r * 2.0;
}

int fbm_src_mask(const FbmToolsCtx *c) { return (c->o.use_part ? 1 : 0) | (c->o.use_lib ? 2 : 0) | (c->o.create ? 4 : 0); }
/* ToolDiaInterferes FUN_1801119c0, mm l.193861 */
static int interf(FbmToolsCtx *c, const FbmArc *a, double d)
{
    if (d < c->tol) { say(c, "CFBM_Tools::ToolDiaInterferes() - invalid tool diameter"); return 0; }
    return c->interferes(c, a, d);
}
/* FUN_1801054d0, mm l.183984: the largest diameter from D (P6: 1.1 x D) down that clears the solid over the hole, as a standard size when asked for;
   P4: down to the diameter tolerance, else not below D */
double fbm_need_dia(FbmToolsCtx *c, const FbmArc *a, double d, int p4, int p6)
{
    const double tol = c->tol; int rok = a->d * 0.5 > tol; double v = p6 ? d * 1.1 : d;
    if (rok) {
        double step = c->metric ? 1.0 : 0.03125, lim = p4 ? fabs(c->o.dia_tol) : d, r;
        do { r = v; if (!interf(c, a, v)) break; v -= step; r = -1; } while (lim <= v);
        v = r; if (!p4 && r < d) v = d;
    }
    if (!c->o.standard) return v;
    if (v < tol) return -1;
    double w = fbm_std_above(c, 9, v - tol, 0, NULL);
    if ((rok && v < w && interf(c, a, w)) || w < d - tol) {
        double q = fbm_std_above(c, 3, v - tol, 0, NULL);
        if (rok && q < w && (q <= v || !interf(c, a, q)) && d - tol <= q) return q;
        w = fbm_std_above(c, 10, v - tol, 0, NULL);
        if (!rok || q <= w || (v < w && interf(c, a, w)) || w < d - tol) {
            q = fbm_std_above(c, 0, v - tol, 0, NULL);
            if (!rok || w <= q || (v < q && interf(c, a, q)) || q < v) q = v;
            return p4 || d - tol <= q ? q : -1;
        }
    }
    return w;
}
int fbm_tool_below(const FbmToolsCtx *c, int type, int mask, double d)   /* mm l.185997 */
{
    double best = 1e38; int r = -1;
    for (int i = 0; i < c->n; i++) {
        const FbmTool *t = &c->t[i];
        if ((type >= 1 && t->type != type) || (mask > 0 && !(t->src & mask)) || (!c->o.both_units && t->metric != c->metric) || !(t->d < d)) continue;
        if (fabs(t->d - d) < best) { best = fabs(t->d - d); r = i; }
    }
    return r;
}
