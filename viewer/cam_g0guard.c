/* ours, INTERIM - deviates from mchmm.dll / Mastercam, PENDING the user's answer (formats/user_decisions.md G0-1; formats/area_mill.md 11.98): no G0 of an Area Mill (2D Area
   Clearance / Core, with Trochoidal Motion too) or HST Area Roughing toolpath goes down into material that the operation itself has not cut. Mastercam's linker does: its rapid
   ends at the entry ramp's start + a little, whatever the top of stock (measured on mchmm.dll, area_mill.md 11.58; the stored NCI of TUTORIAL 2 SWARF_METRIC op 1: G0 to 56.39 with
   the stock at 76.2). Here such a G0 ends above the top of the material and the rest is fed at the plunge rate; XY and the order are unchanged.
   (2026-12-11) Also the other HST 3D ops mchmm.dll links (Horizontal Area: its depth cuts and the G0 to 0.1 mm above a pass; Raster, ...) and Dynamic Contour: its finish passes after
   depth cuts (Mastercam does rapid there: FUN_1800451f0 gives copy k's ctours the depth of copy k - 1 as their top, decomp/mcmill_all.c l.48759-48768, and FUN_180045770 sets the heights
   with it before plunge_move, l.49101-49103 / 49717: an incremental feed plane counts from that depth, not from the top of stock). area_mill.md 11.102.
   Top of the material: 2D = the region's Top of stock; 3D = the highest of the Stock Setup's top (box or stored lines), the op's top, the drive model's top and Area Roughing's PosZHi.
   Without a Stock Setup, stock higher than those is not seen. Earlier OPERATIONS are not looked at: what they removed counts as material below that top.
   Cut already = every point of the tool's bottom (sampled every 0.2 mm, the rim 0.01 mm in) was passed over by an earlier feed move of the op, as low. Only for a flat / ball /
   bull-nose tool; any other shape: nothing counts as cut.
   One switch: cam_g0_stock_guard = 0, or the environment variable MCAM_G0_AS_MASTERCAM=1 (the comparisons with mchmm.dll set it) = Mastercam's own rapids. */
int cam_g0_stock_guard = 1;
#define G0G_MAX 256
static _Thread_local struct { int from; double top; } g_g0r[G0G_MAX]; static _Thread_local int g_g0n;
static void g0_top(const MB *b, double top) {   /* the moves from here on are in a region whose material's top is TOP (after G0G_MAX: the highest stays) */
    if (g_g0n && g_g0r[g_g0n - 1].from == b->n) { g_g0r[g_g0n - 1].top = top; return; }
    if (g_g0n == G0G_MAX) { if (top > g_g0r[G0G_MAX - 1].top) g_g0r[G0G_MAX - 1].top = top; return; }
    g_g0r[g_g0n].from = b->n; g_g0r[g_g0n++].top = top;
}
static double g0_stock_top(const McamFile *f, const CamParams *p) {   /* the Stock Setup's top in the op's frame; -1e300 = none / not known */
    double top = -1e300; if (!f || !(f->stock[0] > 0 && f->stock[1] > 0 && f->stock[2] > 0) || f->stock_shape > 1) return top;
    double any = 0; for (int l = 0; l < 12; l++) for (int k = 0; k < 6; k++) any = fmax(any, fabs(f->stock_lines[l][k]));
    if (any > 0) { for (int l = 0; l < 12; l++) for (int e = 0; e < 2; e++) { double v[3]; cam_plane_w2v(p->tplane, p->torg, &f->stock_lines[l][3 * e], v); if (v[2] > top) top = v[2]; } return top; }
    if (f->stock_shape != 0 || (f->stock_rec && f->stock_vno > 1)) return top;
    double lo[3] = { f->stock_org[0] - f->stock[0], f->stock_org[1] - f->stock[1], f->stock_org[2] + (f->stock_sel <= 4 ? -f->stock[2] : 0) };   /* Z: verify.c vf_stock_box; XY: generous, only for a turned Tplane */
    for (int k = 0; k < 8; k++) { double w[3] = { lo[0] + (k & 1 ? 2 * f->stock[0] : 0), lo[1] + (k & 2 ? 2 * f->stock[1] : 0), lo[2] + (k & 4 ? f->stock[2] : 0) }, v[3];
        cam_plane_w2v(p->tplane, p->torg, w, v); if (v[2] > top) top = v[2]; }
    return top;
}
/* the surface HST ops (op 132): Area Roughing and every other style whose passes mchmm.dll links. OptiRough's passes are not mchmm's */
static int g0_hst3(int t) { return t == CAM_BLEND || cam_hst_style(t) >= 0; }
static int g0_type(int t) { return t == CAM_AREA || t == CAM_DYNCONTOUR || g0_hst3(t); }
/* the top of the material of a 3D op, beside g0_top's: Stock Setup, and the drive model's top (+ what Area Roughing's PosZHi adds, g0_top there); the scan uses it for OptiRough too */
static double g0_top3(const McamFile *f, const CamParams *p) { return g0_hst3(p->type) || p->type == CAM_OPTIROUGH ? fmax(g0_stock_top(f, p), g_g0_drive) : -1e300; }
static double g0_prof(double d, double R, double Rc) { double x = d - (R - Rc); return x > 0 && Rc > 0 ? Rc - sqrt(fmax(0, Rc * Rc - x * x)) : 0; }
/* 1 = the tool at (x, y, z) touches material no feed move of m[0 .. n) has cut */
static int g0_uncut(const Move *m, int n, double x, double y, double z, double R, double Rc, double u, int known) {
    if (!known) return 1;
    int *c = malloc(sizeof(int) * (size_t)(n + 1)), nc = 0;
    for (int i = n - 1; i > 0; i--) { if (m[i].rapid) continue; const V3 *a = &m[i - 1].p, *e = &m[i].p;
        if (fmin(a->x, e->x) > x + 2 * R || fmax(a->x, e->x) < x - 2 * R || fmin(a->y, e->y) > y + 2 * R || fmax(a->y, e->y) < y - 2 * R || fmin(a->z, e->z) > z + Rc + 0.005 * u) continue;
        c[nc++] = i; }
    double st = fmax(0.2 * u, R / 60), rim = R - 0.01 * u; int nr = (int)ceil(rim / st), last = 0, un = 0;
    for (int k = nr; k >= 0 && !un; k--) { double r = rim * k / nr; int na = k ? (int)ceil(2 * M_PI * r / st) : 1;
        for (int a = 0; a < na && !un; a++) { double sx = x + r * cos(2 * M_PI * a / na), sy = y + r * sin(2 * M_PI * a / na), h = z + g0_prof(r, R, Rc) + 0.005 * u; int ok = 0;
            for (int q = 0; q < nc && !ok; q++) { int w = (last + q) % nc; const V3 *A = &m[c[w] - 1].p, *E = &m[c[w]].p; double dx = E->x - A->x, dy = E->y - A->y, L = dx * dx + dy * dy, t = L > 0 ? ((sx - A->x) * dx + (sy - A->y) * dy) / L : 0;
                t = t < 0 ? 0 : t > 1 ? 1 : t; double d = hypot(A->x + t * dx - sx, A->y + t * dy - sy); if (d > R) continue;
                double zs = L > 0 ? A->z + (E->z - A->z) * t : fmin(A->z, E->z);
                if (zs + g0_prof(d, R, Rc) <= h) { ok = 1; last = w; } }
            if (!ok) un = 1; } }
    free(c); return un;
}
static void g0_guard(const McamFile *f, CamOp *op, MB *b) {
    const CamParams *p = &op->p;
    if (!cam_g0_stock_guard || getenv("MCAM_G0_AS_MASTERCAM") || !g0_type(p->type) || !g_g0n) return;
    double u = mcam_is_metric(f) ? 1.0 : 1 / 25.4, R = p->tool_dia / 2, Rc = fmin(p->corner_r > 0 ? p->corner_r : 0, R), box = g0_top3(f, p);
    if (p->tool_type == 11) Rc = R; else if (p->tool_type == 10) Rc = 0;   /* 10 End Mill, 11 Ball, 19 Bull-nosed (toolwiz.c) */
    int known = p->tool_type == 10 || p->tool_type == 11 || p->tool_type == 19, nch = 0; double clr = (p->type == CAM_AREA || p->type == CAM_DYNCONTOUR) && p->feed_plane > 0 ? p->feed_plane : 0.1 * u, pl = p->plunge_feed > 0 ? p->plunge_feed : p->feed;
    MB o = { 0 };
    for (int i = 0, r = 0; i < b->n; i++) {
        Move m = b->m[i]; while (r + 1 < g_g0n && g_g0r[r + 1].from <= i) r++;
        double top = fmax(g_g0r[r].top, box), stop = top + clr; int bad = 0;
        if (m.rapid && i && m.p.z < top - 1e-9) { V3 a = b->m[i - 1].p; double l = hypot(m.p.x - a.x, m.p.y - a.y); int n = l > 1e-6 * u ? (int)ceil(l / (R / 4)) : 0;
            if (n) for (int k = 0; k <= n && !bad; k++) { double t = (double)k / n, z = a.z + (m.p.z - a.z) * t; if (z < top - 1e-9) bad = g0_uncut(b->m, i, a.x + (m.p.x - a.x) * t, a.y + (m.p.y - a.y) * t, z, R, Rc, u, known); }
            else if (m.p.z < a.z - 1e-9) bad = g0_uncut(b->m, i, m.p.x, m.p.y, m.p.z, R, Rc, u, known);
            if (bad) { nch++;
                /* across: up to the stop, across there; then the G0 down to the stop and the feed below it */
#define G0G_ADD(X, Y, Z) do { mv(&o, 1, X, Y, Z, 0); o.m[o.n - 1].sof = m.sof; o.m[o.n - 1].stopcc = m.stopcc; m.sof = 0; m.stopcc = 0; } while (0)
                if (n && a.z < stop - 1e-9) G0G_ADD(a.x, a.y, stop);
                if (n) G0G_ADD(m.p.x, m.p.y, fmax(a.z, stop));
                if ((n ? fmax(a.z, stop) : a.z) > stop + 1e-9) G0G_ADD(m.p.x, m.p.y, stop);
#undef G0G_ADD
                m.rapid = 0; m.feed = pl; } }
        mv(&o, m.rapid, m.p.x, m.p.y, m.p.z, m.feed); o.m[o.n - 1] = m;
    }
    if (getenv("MCAM_AREA_LINKS")) fprintf(stderr, "G0 into uncut stock: %d rapids changed to a feed (top %.4f)\n", nch, fmax(g_g0r[0].top, box));
    if (nch) { free(b->m); *b = o; } else free(o.m);
}
