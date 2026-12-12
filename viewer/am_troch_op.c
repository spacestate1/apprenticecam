/* Area Mill's Trochoidal Motion (record 0x15ce) on one kernel run's moves - included by cam2d_area.c. mcmill FUN_1802a1670 (mm l.460139-460275)
   runs the step on the kernel's file (FUN_1802abad0, which writes the NCI, reads the result); here the same on the run's moves CUT (one level,
   part units) before they are written. The step itself: am_troch.c. formats/area_mill.md 11.97 */
#include "am_troch.h"
/* moves of CUT that are McHmm lead / plunge records at the level (type 1 or 3, not the cutting 2: DLL-measured on Core Roughing's streams,
   area_mill.md 11.97): marked by am_core_emit_lead as [from, to) ranges of the list being written; am_core_link clears them */
static _Thread_local struct { int a, b; } *g_am_lead; static _Thread_local int g_am_nlead, g_am_clead;
static void am_lead_mark(int a, int b) {
    if (b <= a) return;
    if (g_am_nlead == g_am_clead) { g_am_clead = g_am_clead ? g_am_clead * 2 : 64; g_am_lead = realloc(g_am_lead, sizeof *g_am_lead * (size_t)g_am_clead); }
    g_am_lead[g_am_nlead].a = a; g_am_lead[g_am_nlead++].b = b;
}
/* what the step needs of a run's model: its region / island loops (WR, WI: the layers, stock applied) -> the free loops (SOLID: the islands
   united) and the layers' box */
static CPaths am_troch_model(const CPaths *wr, const CPaths *wi, int solid, double *box) {
    box[0] = box[1] = 1e300; box[2] = box[3] = -1e300;
    for (int w = 0; w < 2; w++) { const CPaths *q = w ? wi : wr; for (int i = 0; i < q->n; i++) for (int k = 0; k < q->p[i].n; k++) {
        box[0] = fmin(box[0], q->p[i].xy[2 * k]); box[2] = fmax(box[2], q->p[i].xy[2 * k]); box[1] = fmin(box[1], q->p[i].xy[2 * k + 1]); box[3] = fmax(box[3], q->p[i].xy[2 * k + 1]); } }
    CPaths iu = wi->n ? cl_bool(wi, NULL, 0) : (CPaths){ 0 }, o;
    if (solid) return iu;
    o = iu.n ? cl_bool(wr, &iu, 2) : cl_bool(wr, NULL, 0); cl_free(&iu);
    return o;
}
/* CUT in place. FREE = the loops the tool may move inside (the model's free region: machining region less islands), or with SOLID the islands
   alone (From outside: no frame, mode 0). GROW = how far the section contours lie from those loops (the tool radius, + the stock when they do
   not hold it). BOX = the model's layers' box (x0 y0 x1 y1). 0 = op->error set */
static int am_troch_apply(const McamFile *f, CamOp *op, MB *cut, const CPaths *loops, int solid, double grow, const double *box) {
    CamParams *p = &op->p; uint32_t rn = 0; uint8_t *rec = hst_record(f, p, NULL, &rn);
    if (!solid) g_am_nlead = 0;                                                /* Area Clearance has no leads (DLL: its same-level links are type 2) */
    if (!rec || rn <= 0x15ce || !rec[0x15ce] || !cut->n) { free(rec); g_am_nlead = 0; return 1; }
    int metric = mcam_is_metric(f); double u = metric ? 1.0 : 25.4, D = p->tool_dia;
    double ini = rdd_rec(rec, rn, 0x1618), mini = rdd_rec(rec, rn, 0x1620), retry = rdd_rec(rec, rn, 0x1628), adj = rdd_rec(rec, rn, 0x1630), fpc = rdd_rec(rec, rn, 0x1638);
    double tolP = rdd_rec(rec, rn, 0x1288), smax = rdd_rec(rec, rn, 0x1598), feed = rdd_rec(rec, rn, 0x378);
    if (tolP < 1e-12) tolP = metric ? 0.025 : 0.001;
    AmTrPar P; memset(&P, 0, sizeof P);
    /* mm l.460186-460214 */
    double r0 = D * 0.3, mn = r0 * 0.1;
    if (ini >= 5 && ini <= 100) r0 = ini * D / 100;
    if (mini >= 1 && mini <= 100) { mn = mini * D / 100; if (r0 < mn) r0 = mn; }
    P.retry = retry < 5 || retry > 95 ? 50 : retry;
    P.ap = (adj >= 0 && adj <= 100 ? (adj + 100) / 100 * smax : smax) * u;
    P.feed = fpc >= 5 && fpc <= 100 ? fpc / 100 * feed : feed * 0.5;
    P.D = D * u; P.r0 = r0 * u; P.rmin = mn * u; P.tol = tolP * u; P.cell = (metric ? 0.25 : 0.01) * u;
    P.systol = mc_systol_units(metric)->tol;                                   /* mccore tol, in part units (not scaled in FUN_1802cfe10) */
    P.climb = rn > 0x1564 && !rec[0x1564];
    free(rec);
    /* the section contours (FUN_1802d1940): the loops, GROW off - written as dilated ones are measured (am_tr_fits: distance - D / 2) */
    P.nc = loops->n + !solid; P.cn = malloc(sizeof(int) * (size_t)(P.nc + 1)); P.cxy = malloc(sizeof(double *) * (size_t)(P.nc + 1));
    double far_ = 0; for (int i = 0; i < 4; i++) far_ = fmax(far_, fabs(box[i])); far_ = (far_ * 4 + 1000) * u;
    for (int k = 0; k < loops->n; k++) { const CPath *c = &loops->p[k]; P.cn[k] = c->n; P.cxy[k] = malloc(16 * (size_t)c->n); for (int i = 0; i < 2 * c->n; i++) P.cxy[k][i] = c->xy[i] * u; }
    if (!solid) { double q[8] = { -far_, -far_, far_, -far_, far_, far_, -far_, far_ }; P.cn[loops->n] = 4; P.cxy[loops->n] = malloc(64); memcpy(P.cxy[loops->n], q, 64); }
    P.lim = grow * u;
    /* the raw model's XY box (RawInfo, mm l.460246-460251): the layers' box; mode 1 adds the frame FUN_1801b28c0, 50 mm + 2 x the larger side off it */
    double m = solid ? 0 : (metric ? 50.0 : 1.968503937007874) + 2 * fmax(box[2] - box[0], box[3] - box[1]);
    P.has_raw = 1; P.raw[0] = (box[0] - m) * u; P.raw[1] = (box[1] - m) * u; P.raw[2] = (box[2] + m) * u; P.raw[3] = (box[3] + m) * u;
    /* the moves as kernel records: a tagged arc = one arc record; type 2 = a feed at one level outside the leads (FUN_1802cf7f0 tests the level) */
    AmTrRec *in = calloc((size_t)cut->n + 1, sizeof *in), *out = NULL; int n = 0, nout = 0, lead = 0;
    for (int i = 0; i < cut->n; i++) {
        const Move *a = &cut->m[i]; int j = i;
        if (a->arc && i) while (j + 1 < cut->n && cut->m[j + 1].arc == a->arc) j++;
        const Move *e = &cut->m[j]; AmTrRec *r = &in[n++]; r->tag = i + 1;
        while (lead < g_am_nlead && g_am_lead[lead].b <= i) lead++;
        int isl = lead < g_am_nlead && g_am_lead[lead].a <= i;
        r->type = a->rapid ? 0 : isl ? 1 : 2;
        if (a->arc && i) {
            const V3 s = cut->m[i - 1].p; r->kind = 3;
            double v[13] = { s.x * u, s.y * u, e->p.z * u, e->p.x * u, e->p.y * u, e->p.z * u, a->cx * u, a->cy * u, e->p.z * u, 0, 0, a->cw ? -1 : 1, hypot(e->p.x - a->cx, e->p.y - a->cy) * u };
            memcpy(r->v, v, sizeof v); i = j;
        } else { r->kind = 1; r->v[0] = a->p.x * u; r->v[1] = a->p.y * u; r->v[2] = a->p.z * u; }
    }
    g_am_nlead = 0;
    int ok = am_troch_run(&P, in, n, &out, &nout);
    if (!ok) snprintf(op->error, sizeof op->error, "Trochoidal Motion: the burial map (0.25 mm cells) is too large");
    else {
        MB o = { 0 };
        for (int i = 0; i < nout; i++) {
            const AmTrRec *r = &out[i]; double fd = 0; const Move *src = r->tag ? &cut->m[r->tag - 1] : NULL;
            if (r->feed > 0) fd = r->feed;
            if (r->whole) {                                                     /* the kernel's own record */
                int from = o.n, at = r->tag - 1;
                do { const Move *q = &cut->m[at]; mv(&o, q->rapid, q->p.x, q->p.y, q->p.z, fd > 0 ? fd : q->feed); at++; } while (r->kind == 3 && at < cut->n && cut->m[at].arc == src->arc);
                if (r->kind == 3 || src->arc) mb_tag_arc(&o, from, src->cx, src->cy, src->cw);
                continue;
            }
            double z = (r->kind == 3 ? r->v[5] : r->v[2]) / u; z = src ? src->p.z : z;
            if (fd <= 0) fd = src ? src->feed : p->feed;
            if (r->kind == 1) { mv(&o, 0, r->v[0] / u, r->v[1] / u, z, fd); continue; }
            int cw = r->v[11] < 0; double rr = r->v[12] / u, sw = am_sweep(r->v[0], r->v[1], r->v[3], r->v[4], r->v[6], r->v[7], cw);
            am_emit_arc(&o, r->v[0] / u, r->v[1] / u, r->v[3] / u, r->v[4] / u, r->v[6] / u, r->v[7] / u, rr, cw, sw, z, fd);
        }
        free(cut->m); *cut = o;
        if (P.near && !op->warning[0]) snprintf(op->warning, sizeof op->warning, "Trochoidal Motion: %d loop(s) within the tolerance of a rounded outside corner (the DLL's faceted offset is not decoded there)", P.near);
    }
    for (int k = 0; k < P.nc; k++) free(P.cxy[k]);
    free(P.cxy); free(P.cn); free(in); free(out);
    return ok;
}
