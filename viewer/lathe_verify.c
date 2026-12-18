/* lathe_verify.c - see lathe_verify.h */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "lathe_verify.h"
#include "cam2d.h"
#include "lathe_axis.h"

#define NA 72                                               /* facets around the axis (drawing; ours) */
int lv_is_lathe(int c) { return (unsigned)(c - 0x3c) <= 0xc || (unsigned)(c - 0xc9) <= 0x23; }
int lv_part_op(int c) { return c >= 232 && c <= 236; }
static void world(const NcMotion *m, const NcFrame *fr, const double p[3], double w[3]) { if (m->frame && fr) nc_frame_world(&fr[m->frame], p, w); else memcpy(w, p, 3 * sizeof *w); }
/* the boundaries' frame: the machine group's stock plane (as COMPONENTCLASS::Draw, formats/lathe_stock_setup.md 7; McGrpLathe.ls_gv: +2 view number,
   +8 its axes, +0x50 its origin). Everything is cut in it: x = lathe Z, y = lathe X */
static void frame(const McamFile *f, int gid, double M[9], double o[3]) {
    for (int k = 0; k < 9; k++) M[k] = k % 4 == 0;
    o[0] = o[1] = o[2] = 0;
    for (int i = 0; i < f->nlgrp; i++) if (f->lgrp[i].id == gid) {
        int16_t vn; memcpy(&vn, f->lgrp[i].ls_gv + 2, 2);
        if (vn >= 1) { memcpy(M, f->lgrp[i].ls_gv + 8, 72); memcpy(o, f->lgrp[i].ls_gv + 0x50, 24); }
    }
}
static int group_of(const McamFile *f, const Op *o) { int32_t g = 0; if (o->raw && o->raw_n > 0x68 + 0x290) memcpy(&g, o->raw + 0x68 + 0x28c, 4); return la_machine_group_of(f, g); }
int lv_lathe_group(const McamFile *f, int g) {
    for (int k = 0; k < f->nlgrp; k++) if (f->lgrp[k].id == g) return f->lgrp[k].gtype == 1 || f->lgrp[k].gtype == 6;
    return 0;
}
static void local(const double M[9], const double o[3], const NcMotion *m, const NcFrame *fr, const double p[3], double w[3]) {
    double q[3]; world(m, fr, p, q); for (int k = 0; k < 3; k++) q[k] -= o[k];
    for (int r = 0; r < 3; r++) w[r] = M[3 * r] * q[0] + M[3 * r + 1] * q[1] + M[3 * r + 2] * q[2];
}
static double ztol(const McamFile *f) { return mcam_is_metric(f) ? 0.025 : 0.001; }

const char *lv_unsup(const McamFile *f, const NcMotion *m, int n, const NcFrame *fr, int i) {
    static char why[400];
    const Op *o = &f->ops[i]; int cuts = 0, part = 0, c = o->opcode; double M[9], O[3]; frame(f, group_of(f, o), M, O);
    if (c >= 0xd6 && c <= 0xdb) return "it moves the part, a chuck, the tailstock or the steady rest (not simulated)";   /* records 900 .. 905 (mcverify FUN_18000fff0) */
    for (int k = 0; k < n; k++) {
        if (m[k].op_index != i) continue;
        if (m[k].part) part = 1;
        if (m[k].kind == NCM_TOOL) continue;
        cuts = 1;
        if (m[k].has_ax || m[k].spec & NCS_ROTARY) return "rotary axis moves (not simulated)";
        if (m[k].spec & NCS_BAD_VIEW) return "a tool plane that could not be read";
        double a[3], b[3], z = ztol(f); local(M, O, &m[k], fr, m[k].a, a); local(M, O, &m[k], fr, m[k].b, b);
        if (m[k].feed >= 0 && (fabs(a[2]) > z || fabs(b[2]) > z)) return "moves outside the lathe's X-Z plane (not simulated)";
    }
    if (!cuts) return part || lv_part_op(c) ? NULL : "no toolpath";
    LstTool t; int ok = lst_tool(f, o->raw, o->raw_n, &t);
    if (!ok) snprintf(why, sizeof why, "the shape of its tool is not known here (%s)", t.err);
    lst_free(&t);
    return ok ? NULL : why;
}

/* ---- the start */
static int pieces(const LstPoly *p, TsPoly **o) { *o = NULL; return p->n >= 3 ? tsim_convex_pieces((const double (*)[2])p->p, p->n, o) : 0; }
LVf *lv_open(const McamFile *f, int first, int gid, const NcMotion *m, int n, const NcFrame *fr) {
    LVf *v = calloc(1, sizeof *v); if (!v) return NULL;
    v->f = f; v->metric = mcam_is_metric(f) != 0;
    v->tol = v->metric ? 0.001 : 0.00004; v->eps = v->metric ? 0.0025 : 0.0001;
    frame(f, gid ? gid : group_of(f, &f->ops[first]), v->M, v->o);
    double tol = mc_systol_units(v->metric)->tol; int any = 0;
    static const char *const CN[6] = { "left stock", "right stock", "left chuck", "right chuck", "tailstock", "steady rest" };
    for (int c = 0; c < 6; c++) {                            /* FUN_18000f460: components 0 .. 5 as the first selected op sees them */
        LsBdry b; int src; char e[200] = "";
        if (lst_component_at(f, first, gid, c, tol, &b, &src, e, sizeof e)) {
            v->has[c] = lst_bdry_poly(&b, v->tol, &v->poly[c]);
            if (!v->has[c]) snprintf(e, sizeof e, "its outline does not close");
            ls_free(&b);
        }
        if (e[0]) { size_t k = strlen(v->comp_err); snprintf(v->comp_err + k, sizeof v->comp_err - k, "%sthe %s: %s", k ? "; " : "", CN[c], e); }
    }
    for (int c = 0; c < 2; c++) if (v->has[c]) { v->has[c] = tsim_init(&v->st.s[c], (const double (*)[2])v->poly[c].p, v->poly[c].n); any |= v->has[c]; }
    if (!any) {
        /* no lathe stock: Mastercam's simulator takes a cylinder along the axis around the toolpaths, its diameter twice the greatest radius
           (FUN_180029e80, FUN_180028e40: get_bnci_extents). Which moves count is ours: the feeds */
        double z0 = 1e300, z1 = -1e300, r = 0;
        for (int k = 0; k < n; k++) if (m[k].kind != NCM_TOOL && m[k].feed >= 0 && lv_is_lathe(f->ops[m[k].op_index].opcode)) for (int s = 0; s <= 16; s++) {
            double p[3], w[3]; nc_motion_point(&m[k], s / 16.0, p); local(v->M, v->o, &m[k], fr, p, w);
            z0 = fmin(z0, w[0]); z1 = fmax(z1, w[0]); r = fmax(r, fabs(w[1]));
        }
        if (z1 - z0 > v->eps && r > v->eps) {
            const double q[4][2] = { { z0, 0 }, { z1, 0 }, { z1, r }, { z0, r } };
            v->box_stock = 1; v->has[0] = tsim_init(&v->st.s[0], q, 4);
        }
    }
    for (int c = 2; c < 6; c++) if (v->has[c]) v->has[c] = tsim_init(&v->fix[c - 2], (const double (*)[2])v->poly[c].p, v->poly[c].n);
    for (int c = 0; c < 2; c++) {                            /* FUN_18000fda0: each chuck holds its own stock, closed */
        int on = v->has[c] && v->has[2 + c];
        v->st.held[c] = on ? c : -1; v->st.clamped[c] = on;
        if (v->has[c]) v->vol0 += tsim_volume(&v->st.s[c]);
    }
    for (int k = 0; k < n; k++) {                            /* the tools */
        int i = m[k].op_index;
        if (m[k].kind == NCM_TOOL || !lv_is_lathe(f->ops[i].opcode) || lv_tool_at(v, i)) continue;
        v->tl = realloc(v->tl, (size_t)(v->ntl + 1) * sizeof *v->tl); if (!v->tl) abort();
        LvTool *t = &v->tl[v->ntl++]; memset(t, 0, sizeof *t); t->op_index = i;
        const Op *o = &f->ops[i]; t->cutoff = o->opcode == 0x43 && o->raw && o->raw_n > 0x68 + 0xb80 ? o->raw[0x68 + 0xb80] : -1;
        if (lst_tool(f, f->ops[i].raw, f->ops[i].raw_n, &t->t)) { t->nins = pieces(&t->t.insert, &t->ins); t->nhold = pieces(&t->t.holder, &t->hold); }
    }
    lv_state_copy(&v->start, &v->st);
    return v;
}
const LvTool *lv_tool_at(const LVf *v, int i) { for (int k = 0; k < v->ntl; k++) if (v->tl[k].op_index == i) return &v->tl[k]; return NULL; }
void lv_state_copy(LvState *to, const LvState *from) { *to = *from; for (int c = 0; c < 2; c++) tsim_copy(&to->s[c], &from->s[c]); }
void lv_state_free(LvState *s) { for (int c = 0; c < 2; c++) tsim_free(&s->s[c]); }
void lv_state_set(LVf *v, const LvState *s) { LvState t; lv_state_copy(&t, s); lv_state_free(&v->st); v->st = t; }
void lv_free(LVf *v) {
    if (!v) return;
    lv_state_free(&v->st); lv_state_free(&v->start);
    for (int c = 0; c < 6; c++) free(v->poly[c].p);
    for (int c = 0; c < 4; c++) if (v->has[2 + c]) tsim_free(&v->fix[c]);
    for (int k = 0; k < v->ntl; k++) { LvTool *t = &v->tl[k]; for (int i = 0; i < t->nins; i++) free(t->ins[i].p); for (int i = 0; i < t->nhold; i++) free(t->hold[i].p); free(t->ins); free(t->hold); lst_free(&t->t); }
    free(v->tl); free(v);
}
double lv_removed(const LVf *v) { return v->st.removed + v->st.dropped; }
int lv_box(const LVf *v, double b[6]) {
    double r = 0, z0 = 1e300, z1 = -1e300;
    for (int c = 0; c < 2; c++) { double a, d, q; if (v->has[c] && tsim_box(&v->start.s[c], &a, &d, &q)) { z0 = fmin(z0, a); z1 = fmax(z1, d); r = fmax(r, q); } }
    if (z1 <= z0) return 0;
    for (int k = 0; k < 3; k++) {                            /* the cylinder's box in the world */
        double a = v->M[k], e = r * sqrt(fmax(0, 1 - a * a)), p = v->o[k] + a * z0, q = v->o[k] + a * z1;
        b[k] = fmin(p, q) - e; b[3 + k] = fmax(p, q) + e;
    }
    return 1;
}

/* ---- a cut */
/* the polygon P moved from A to B (z, r) taken out of stock C; COPY = leave the stock alone, only tell */
static double sweep(TurnSim *s, const TsPoly *p, const double a[2], const double b[2], int key, double *depth) {
    double (*q)[2] = malloc((size_t)(4 * p->n) * sizeof *q), (*h)[2] = q + 2 * p->n; if (!q) abort();
    int n = p->n, two = a[0] != b[0] || a[1] != b[1];
    for (int i = 0; i < n; i++) for (int k = 0; k < 2; k++) { q[i][k] = p->p[i][k] + a[k]; if (two) q[n + i][k] = p->p[i][k] + b[k]; }
    int m = two ? tsim_hull((const double (*)[2])q, 2 * n, h) : n; double d = 0;
    double v = tsim_cut(s, (const double (*)[2])(two ? h : q), m, key, &d);
    free(q); if (d > *depth) *depth = d; return v;
}
static int cut_seg(LVf *v, const LvTool *t, const double a[2], const double b[2], int rapid, int check, int key, int hitkey) {
    int hit = 0;
    for (int c = 0; c < 2; c++) {
        if (!v->has[c] || v->st.gone[c]) continue;
        double A[2] = { a[0] - v->st.pos[c], a[1] }, B[2] = { b[0] - v->st.pos[c], b[1] }, d = 0;
        for (int i = 0; i < t->nins; i++) v->st.removed += sweep(&v->st.s[c], &t->ins[i], A, B, key, &d);   /* GetToolbehaviour: the insert removes material */
        if (rapid && d > v->eps) hit |= LV_RAPID;
        if (!t->nhold) continue;
        /* the holder removes it as well (LatheHolderCut, SetDefaults True) and is checked (LatheHolderCollCheck). On a copy first: what only
           touches keeps the cut's colour */
        TurnSim q; tsim_copy(&q, &v->st.s[c]); double hd = 0, hv = 0;
        for (int i = 0; i < t->nhold; i++) hv += sweep(&q, &t->hold[i], A, B, key, &hd);
        if (hv > 0 && hd > v->eps && check & LV_HOLDER) {
            hit |= LV_HOLDER; tsim_free(&q); hd = hv = 0;
            for (int i = 0; i < t->nhold; i++) hv += sweep(&v->st.s[c], &t->hold[i], A, B, hitkey, &hd);
        } else if (hv > 0) { tsim_free(&v->st.s[c]); v->st.s[c] = q; }
        else tsim_free(&q);
        v->st.removed += hv;
    }
    return hit;
}
/* the closed chucks, the tailstock and the steady rest as their bounding boxes, in the place of stock C */
static int fix_boxes(const LVf *v, int c, double box[4][3]) {
    int nb = 0;
    for (int k = 2; k < 6; k++) {
        if (!v->has[k] || (k < 4 && !v->st.clamped[k - 2])) continue;
        double z0, z1, r; if (!tsim_box(&v->fix[k - 2], &z0, &z1, &r)) continue;
        box[nb][0] = z0 + v->st.pos[k] - v->st.pos[c]; box[nb][1] = z1 + v->st.pos[k] - v->st.pos[c]; box[nb++][2] = r;
    }
    return nb;
}
static double loose_tol(const TurnSim *t) { double z0, z1, r; return tsim_box(t, &z0, &z1, &r) ? fmax(z1 - z0, 2 * r) / 50 * 0.5 : 0; }
/* the end of a cutoff. MODE = op +0xb80. 1: of each stock, the pieces that touch no fixture go (mcverify FUN_180024f00 -> FUN_180038e40;
   VerificationHelper.cs l.476-640): a fixture is its bounding box, a chuck only while it is closed; the tolerance is half of d = the greatest side of the
   stock's box / 50. Any other mode, so 2 (the part goes to the other spindle) too: nothing (FUN_180024f00 is true for 1 alone) - both pieces stay ONE stock
   and go together wherever a chuck takes it (user decision LV-3) */
static void cutoff(LVf *v, int mode) {
    if (mode != 1) return;
    double b[4][3]; LvState *s = &v->st; int left;
    for (int c = 0; c < 2; c++) {
        if (!v->has[c] || s->gone[c]) continue;
        int nb = fix_boxes(v, c, b);
        /* no fixture: Mastercam calls DeleteChunksNotTouching all the same, with an empty list (VerificationHelper.cs l.629; McamVerification.cs l.8890 hands
           it to the native verifier): what that does with it is NOT DECODED (ModuleWorks' own engine). Ours: both stay */
        if (!nb) { if (tsim_pieces(&s->s[c]) > 1) s->kept_loose++; continue; }
        double vol = tsim_volume(&s->s[c]);
        tsim_drop_loose(&s->s[c], (const double (*)[3])b, nb, loose_tol(&s->s[c]), &left);
        s->dropped += vol - tsim_volume(&s->s[c]);
    }
}
/* records 922 / 923; 924 (Sync), 925 and 926 (Turret Park) do nothing (mcverify FUN_180010d20 / d30 / d40) */
static void part_record(LVf *v, const NcMotion *m) {
    int sp = m->pa[0]; if (sp == -1) return;
    int h = sp == 1, c = 2 + h; LvState *s = &v->st;
    if (!v->has[c]) return;
    if (m->part == 922) {                                    /* Spindle Clamping FUN_180010900: +0x1a close, +0x1b eject stock, +0x28 transfer stock */
        int cl = (m->pa[1] & 0xff) != 0;
        s->clamped[h] = cl;
        if (m->pa[2] && !cl && s->held[h] >= 0 && v->has[s->held[h]]) s->gone[s->held[h]] = 1;
        if (m->pa[3] && cl) s->held[h] = v->has[0] ? 0 : v->has[1] ? 1 : -1;
    } else if (m->part == 923) {
        /* Spindle Move: the chuck moves by +0x38, and its stock when it is closed; only in the modes 0 and 2 (FUN_180010af0 returns at once when
           (+0x1a & 0xfffd) != 0): the approaches 3 and 4 do nothing, though the toolpath side (FUN_1802114f0) moves the chuck there (user decision LV-2) */
        if (m->pa[1] & 0xfffd) return;
        s->pos[c] += m->pd;
        if (s->clamped[h] && s->held[h] >= 0 && v->has[s->held[h]]) s->pos[s->held[h]] += m->pd;
    }
}
int lv_apply(LVf *v, const NcMotion *m, int n, const NcFrame *fr, int i, int check, int key, int hitkey) {
    const NcMotion *q = &m[i]; const Op *o = &v->f->ops[q->op_index]; int hit = 0;
    if (q->part) part_record(v, q);
    const LvTool *t = q->kind == NCM_TOOL || !lv_is_lathe(o->opcode) ? NULL : lv_tool_at(v, q->op_index);
    if (t && t->nins) {
        double p[3], w[3], a[2], b[2]; int rapid = q->feed < 0;
        nc_motion_point(q, 0, p); local(v->M, v->o, q, fr, p, w); a[0] = w[0]; a[1] = w[1];
        if (q->lead > 0) {
            /* a threading pass: in the half plane the insert stands at one place per turn, a lead apart (the pass turns the part by dz / lead x
               360 degrees: FUN_18002bd50). The thread is drawn as rings, not as a helix (ours) */
            local(v->M, v->o, q, fr, q->b, w); b[0] = w[0]; b[1] = w[1];
            double L = hypot(b[0] - a[0], b[1] - a[1]), along = fmax(fabs(b[0] - a[0]), 1e-12), st = q->lead / along;
            if (fabs(b[0] - a[0]) < fabs(b[1] - a[1])) st = q->lead / fabs(b[1] - a[1]);   /* a face thread */
            if (L > 0 && st * 200000 > 1) for (double f = 0; f <= 1 + 1e-9; f += st) { double c[2] = { a[0] + (b[0] - a[0]) * f, a[1] + (b[1] - a[1]) * f }; hit |= cut_seg(v, t, c, c, 0, check, key, hitkey); }
        } else {
            int s = 1, down = q->kind == NCM_DRILL;
            if (q->kind == NCM_CW || q->kind == NCM_CCW) { double d = q->r > v->tol ? 2 * acos(1 - v->tol / q->r) : M_PI / 2; s = (int)ceil(fabs(q->sweep) / d); if (s < 1) s = 1; if (s > 100000) s = 100000; }
            for (int k = 1; k <= s; k++) {
                nc_motion_point(q, down ? 0.5 : (double)k / s, p); local(v->M, v->o, q, fr, p, w); b[0] = w[0]; b[1] = w[1];
                hit |= cut_seg(v, t, a, b, rapid, check, key, hitkey); a[0] = b[0]; a[1] = b[1];
            }
        }
    }
    if (hit & LV_RAPID) v->st.nwarn++;
    const LvTool *c = o->opcode == 0x43 && (i + 1 == n || m[i + 1].op_index != q->op_index) ? lv_tool_at(v, q->op_index) : NULL;
    if (c && c->cutoff >= 0) cutoff(v, c->cutoff);
    return check & hit;
}

/* ---- drawing */
static void org(const LVf *v, int c, double o[3]) { for (int k = 0; k < 3; k++) o[k] = v->o[k] + v->M[k] * v->st.pos[c]; }
void lv_mesh(const LVf *v, const float *krgb, int nk, const float srgb[3], float **out, int *nv, size_t *cap) {
    for (int c = 0; c < 2; c++) if (v->has[c] && !v->st.gone[c]) { double o[3]; org(v, c, o); tsim_mesh(&v->st.s[c], o, v->M, v->M + 3, NA, krgb, nk, srgb, out, nv, cap); }
}
void lv_mesh_fix(const LVf *v, const float rgb[3][3], float **out, int *nv, size_t *cap) {
    for (int c = 2; c < 6; c++) if (v->has[c]) { double o[3]; org(v, c, o); tsim_mesh(&v->fix[c - 2], o, v->M, v->M + 3, NA, NULL, 0, rgb[c < 4 ? 0 : c - 3], out, nv, cap); }
}
void lv_tris(const LVf *v, double **out, int *nt, size_t *cap) {
    for (int c = 0; c < 2; c++) if (v->has[c] && !v->st.gone[c]) { double o[3]; org(v, c, o); tsim_tris(&v->st.s[c], o, v->M, v->M + 3, NA, out, nt, cap); }
}
int lv_key_at(const LVf *v, const double p[3]) {
    double q[3], best = 1e300; int key = -1;
    for (int r = 0; r < 3; r++) q[r] = v->M[3 * r] * (p[0] - v->o[0]) + v->M[3 * r + 1] * (p[1] - v->o[1]) + v->M[3 * r + 2] * (p[2] - v->o[2]);
    double rad = hypot(q[1], q[2]);
    for (int c = 0; c < 2; c++) if (v->has[c] && !v->st.gone[c]) {
        const TurnSim *s = &v->st.s[c]; double z = q[0] - v->st.pos[c]; if (s->n < 2) continue;
        int lo = 0, hi = s->n - 1; while (hi - lo > 1) { int m = (lo + hi) / 2; if (s->sl[m].z <= z) lo = m; else hi = m; }
        for (int i = lo > 0 ? lo - 1 : 0; i <= lo + 1 && i + 1 < s->n; i++) for (int k = 0; k < s->sl[i].n; k++) {
            const TsSeg *g = &s->sl[i].s[k]; double z0 = s->sl[i].z, z1 = s->sl[i + 1].z, f = fmin(1, fmax(0, (z - z0) / (z1 - z0))), dz = fmax(0, fmax(z0 - z, z - z1));
            double d = hypot(dz, rad - (g->b0 + (g->b1 - g->b0) * f)); if (d < best) { best = d; key = g->khi; }
            if (g->a0 > 0 || g->a1 > 0) { d = hypot(dz, rad - (g->a0 + (g->a1 - g->a0) * f)); if (d < best) { best = d; key = g->klo; } }
        }
    }
    return key;
}
static void vert(const LVf *v, float **o, int *nv, size_t *cap, const double pl[3], const double nl[3], const float c[3]) {
    const double *M = v->M; double p[3], n[3]; for (int k = 0; k < 3; k++) { n[k] = M[k] * nl[0] + M[3 + k] * nl[1] + M[6 + k] * nl[2]; p[k] = v->o[k] + M[k] * pl[0] + M[3 + k] * pl[1] + M[6 + k] * pl[2]; }
    if ((size_t)(*nv + 1) * 9 > *cap) { *cap = *cap ? *cap * 2 : 9216; *o = realloc(*o, *cap * sizeof(float)); if (!*o) abort(); }
    float *q = *o + (size_t)*nv * 9; for (int k = 0; k < 3; k++) { q[k] = (float)p[k]; q[3 + k] = (float)n[k]; q[6 + k] = c[k]; } (*nv)++;
}
/* an outline as a plate H thick on both sides of the lathe plane (the thickness is ours: only the outline is decoded) */
static void plate(const LVf *v, const LstPoly *p, const TsPoly *q, int nq, const double at[3], double h, const float c[3], float **o, int *nv, size_t *cap) {
    for (int s = -1; s <= 1; s += 2) for (int k = 0; k < nq; k++) for (int i = 1; i + 1 < q[k].n; i++) {
        const int id[3] = { 0, s > 0 ? i : i + 1, s > 0 ? i + 1 : i }; const double nn[3] = { 0, 0, s };
        for (int j = 0; j < 3; j++) { double w[3] = { at[0] + q[k].p[id[j]][0], at[1] + q[k].p[id[j]][1], at[2] + s * h }; vert(v, o, nv, cap, w, nn, c); }
    }
    double ar = 0; for (int i = 0; i < p->n; i++) { const double *a = p->p[i], *b = p->p[(i + 1) % p->n]; ar += a[0] * b[1] - a[1] * b[0]; }
    for (int i = 0; i < p->n; i++) {
        const double *a = p->p[i], *b = p->p[(i + 1) % p->n]; double l = hypot(b[0] - a[0], b[1] - a[1]), s = ar > 0 ? 1 : -1; if (l < 1e-12) continue;
        const double nn[3] = { s * (b[1] - a[1]) / l, -s * (b[0] - a[0]) / l, 0 };
        const double P[4][3] = { { at[0] + a[0], at[1] + a[1], at[2] - h }, { at[0] + b[0], at[1] + b[1], at[2] - h }, { at[0] + b[0], at[1] + b[1], at[2] + h }, { at[0] + a[0], at[1] + a[1], at[2] + h } };
        static const int U[6] = { 0, 1, 2, 0, 2, 3 }; for (int k = 0; k < 6; k++) vert(v, o, nv, cap, P[U[s > 0 ? k : 5 - k]], nn, c);
    }
}
void lv_mesh_tool(const LVf *v, const NcMotion *m, const NcFrame *fr, const float irgb[3], const float hrgb[3], float **out, int *nv, size_t *cap) {
    const LvTool *t = lv_tool_at(v, m->op_index); if (!t || !t->nins) return;
    double p[3], w[3]; nc_motion_point(m, m->kind == NCM_TOOL ? 0 : 1, p); local(v->M, v->o, m, fr, p, w);
    if (t->t.type == 4) {                                    /* a drill is round */
        double at[3]; for (int k = 0; k < 3; k++) at[k] = v->o[k] + v->M[k] * w[0] + v->M[3 + k] * w[1] + v->M[6 + k] * w[2];
        for (int k = 0; k < 2; k++) { const LstPoly *q = k ? &t->t.holder : &t->t.insert; TurnSim s; memset(&s, 0, sizeof s);
            if (q->n >= 3 && tsim_init(&s, (const double (*)[2])q->p, q->n)) { tsim_mesh(&s, at, v->M, v->M + 3, 36, NULL, 0, k ? hrgb : irgb, out, nv, cap); tsim_free(&s); } }
        return;
    }
    double x0 = 1e300, x1 = -1e300, y0 = 1e300, y1 = -1e300; for (int i = 0; i < t->t.insert.n; i++) { const double *q = t->t.insert.p[i]; x0 = fmin(x0, q[0]); x1 = fmax(x1, q[0]); y0 = fmin(y0, q[1]); y1 = fmax(y1, q[1]); }
    double h = fmin(x1 - x0, y1 - y0) / 6;
    plate(v, &t->t.insert, t->ins, t->nins, w, h, irgb, out, nv, cap);
    if (t->nhold) { double q[3] = { w[0], w[1], w[2] }; plate(v, &t->t.holder, t->hold, t->nhold, q, h * 0.9, hrgb, out, nv, cap); }
}
