/* verify - stock-removal simulation for the 2D mill ops. THE ENGINE IS OURS (Mastercam's Verify is ModuleWorks -
 * no portable code; see verify.h and ../formats/simulator.md). Inputs are the decoded ones: the NcMotion list
 * (nc_post.c, what Backplot plays), the parametric tool profile (toolprofile.c, tlcore.dll decode) and the
 * machine group's stock setup (group record +0x1230..+0x1258). */
#include "verify.h"
#include "toolprofile.h"
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <stdint.h>

static VfSeg *col_segs(VfCol *c) { return c->n > 1 ? c->more : &c->s; }

static void stock_done(VF *v);
VF *vf_new(double xmin, double ymin, double xmax, double ymax, double ztop, double zbot, double cell) {
    VF *v = calloc(1, sizeof *v);
    v->xmin = xmin; v->ymin = ymin; v->xmax = xmax; v->ymax = ymax; v->ztop = ztop; v->zbot = zbot;
    v->cell = cell; v->x0 = xmin; v->y0 = ymin;
    v->nx = (int)ceil((xmax - xmin) / cell); v->ny = (int)ceil((ymax - ymin) / cell);
    if (v->nx < 2) v->nx = 2; if (v->ny < 2) v->ny = 2;
    v->c = calloc((size_t)v->nx * v->ny, sizeof *v->c);
    for (size_t i = 0; i < (size_t)v->nx * v->ny; i++) v->c[i] = (VfCol){ .n = 1, .s = { zbot, ztop, -1, -1 }, .kvoid = -1 };
    stock_done(v);
    return v;
}
static void vf_bounds_reset(VF *v) {                         /* the block bounds: not known (found when looked at) */
    size_t n = (size_t)v->bnx * ((v->ny + VF_BLK - 1) / VF_BLK);
    if (!v->bmax) v->bmax = malloc(n * sizeof *v->bmax);
    for (size_t i = 0; i < n; i++) v->bmax[i] = INFINITY;
}
static void stock_done(VF *v) {                              /* the columns are the uncut stock: keep them */
    vf_snap_free(&v->init); vf_snap(v, &v->init);
    v->bnx = (v->nx + VF_BLK - 1) / VF_BLK;
    vf_bounds_reset(v);
    v->vol0 = 0;
    for (size_t i = 0; i < (size_t)v->nx * v->ny; i++) { int n; const VfSeg *s = vf_col(v, i, &n); for (int k = 0; k < n; k++) v->vol0 += s[k].hi - s[k].lo; }
}
void vf_reset(VF *v) { vf_restore(v, &v->init); v->nwarn = 0; }
void vf_free(VF *v) {
    if (!v) return;
    for (size_t i = 0; i < (size_t)v->nx * v->ny; i++) free(v->c[i].more);
    free(v->c); free(v->bmax); vf_snap_free(&v->init); free(v->warn); free(v);
}
double vf_top(const VF *v, size_t ci, int *key) {
    int n; const VfSeg *s = vf_col(v, ci, &n);
    if (!n) { if (key) *key = v->c[ci].kvoid; return -INFINITY; }
    if (key) *key = s[n - 1].khi;
    return s[n - 1].hi;
}
/* the column's intervals := SRC (N of them); SRC must not be the column's own array */
static void col_set(VfCol *c, const VfSeg *src, int n) {
    if (n <= 1) { if (n) c->s = src[0]; c->n = n; return; }
    if (c->cap < n) { c->cap = n + 4; c->more = realloc(c->more, c->cap * sizeof(VfSeg)); }
    memcpy(c->more, src, n * sizeof(VfSeg)); c->n = n;
}
/* remove [A, B] from column CI; returns 1 when material went */
static int col_sub(VF *v, size_t ci, double a, double b) {
    VfCol *c = &v->c[ci];
    if (!c->n || !(b > a)) return 0;
    VfSeg *s = col_segs(c);
    if (a >= s[c->n - 1].hi || b <= s[0].lo) return 0;
    if (c->n == 1 && b >= s->hi && a > s->lo) { s->hi = a; s->khi = v->key; return 1; }   /* the usual case: the top comes down */
    VfSeg tmp[64], *o = c->n + 1 <= 64 ? tmp : malloc((c->n + 1) * sizeof(VfSeg));
    int n = 0, cut = 0;
    for (int k = 0; k < c->n; k++) {
        VfSeg q = s[k];
        if (a >= q.hi || b <= q.lo) { o[n++] = q; continue; }
        cut = 1;
        if (a > q.lo) { o[n] = q; o[n].hi = a; o[n].khi = v->key; n++; }
        if (b < q.hi) { o[n] = q; o[n].lo = b; o[n].klo = v->key; n++; }
    }
    if (cut) { if (!n) c->kvoid = v->key; col_set(c, o, n); }
    if (o != tmp) free(o);
    return cut;
}

/* the part of an outline between heights H0 and H1, closed to the axis at both */
static void part_add(VfPart *p, double r, double h) {
    if (p->np && fabs(p->r[p->np - 1] - r) < 1e-9 && fabs(p->h[p->np - 1] - h) < 1e-9) return;
    if (p->np < VF_NPP) { p->r[p->np] = r; p->h[p->np++] = h; if (r > p->rmax) p->rmax = r; }
}
static int part_clip(VfPart *p, const double *rr, const double *zz, int np, double h0, double h1) {
    p->np = 0; p->rmax = 0;
    if (!(h1 - h0 > 1e-9)) return 0;
    part_add(p, 0, h0);
    for (int k = 1; k < np; k++) {
        double za = zz[k - 1], zb = zz[k], t0 = 0, t1 = 1;
        if (fmax(za, zb) <= h0 + 1e-9 || fmin(za, zb) >= h1 - 1e-9) continue;
        if (fabs(zb - za) > 1e-12) {
            double a = (h0 - za) / (zb - za), b = (h1 - za) / (zb - za);
            t0 = fmax(0, fmin(a, b)); t1 = fmin(1, fmax(a, b));
        }
        for (int e = 0; e < 2; e++) { double t = e ? t1 : t0; part_add(p, rr[k - 1] + (rr[k] - rr[k - 1]) * t, za + (zb - za) * t); }
    }
    part_add(p, 0, h1);
    return p->rmax > 1e-9 && p->np < VF_NPP;
}

/* zsurf(r): the lowest outline point at radius r, over VF_NS samples of [0, rmax] (heights above the tip) */
int vf_tool(const Tool *tl, VfTool *out) {
    if (!tl || tl->dia <= 0) return 0;
    double rmax = tl->dia / 2;
    memset(out, 0, sizeof *out);
    TpParams pp; tp_params_from_tool(tl, &pp);
    TpSeg seg[64]; int ns = 0;
    double rr[512], zz[512]; int np = 0;
    if (tp_build(&pp, seg, 64, &ns) == TP_OK) np = tp_polyline(seg, ns, rr, zz, 512, 0.02);
    out->approx = np < 2;
    if (np < 2) { rr[0] = 0; zz[0] = 0; rr[1] = rmax; zz[1] = 0; np = 2; }   /* bare cylinder fallback (ours) */
    double dr = rmax / (VF_NS - 1);
    for (int i = 0; i < VF_NS; i++) out->zsurf[i] = 1e300;
    for (int k = 1; k < np; k++) {                              /* envelope: min z per radius sample */
        double r0 = rr[k - 1], r1 = rr[k], z0 = zz[k - 1], z1 = zz[k];
        double lo = fmin(r0, r1), hi = fmax(r0, r1);
        int a = (int)ceil(lo / dr - 0.5), b = (int)floor(hi / dr + 0.5);
        if (a < 0) a = 0; if (b >= VF_NS) b = VF_NS - 1;
        for (int i = a; i <= b; i++) {
            double rc = i * dr, t = fabs(r1 - r0) < 1e-12 ? 0 : (rc - r0) / (r1 - r0);
            if (t < -0.01 || t > 1.01) continue;
            if (t < 0) t = 0; if (t > 1) t = 1;
            double z = z0 + (z1 - z0) * t;
            if (z < out->zsurf[i]) out->zsurf[i] = z;
        }
    }
    for (int i = 0; i < VF_NS; i++) if (out->zsurf[i] > 1e200) out->zsurf[i] = i ? out->zsurf[i - 1] : 0;  /* gaps: extend (ours) */
    out->rmax = rmax;
    /* the heights the tool fills at each sample radius: the outline's crossings, in pairs */
    double top = out->approx ? 0 : zz[0];
    for (int k = 1; k < np; k++) if (!out->approx && zz[k] > top) top = zz[k];
    out->simple = 1;
    for (int i = 0; i < VF_NS; i++) {
        double r = fmin(i * dr, rmax) * (1 - 1e-6) + (i ? 0 : rmax * 1e-6), x[2 * VF_NIV + 2]; int n = 0;
        out->ni[i] = 1; out->iv[i][0][0] = out->zsurf[i]; out->iv[i][0][1] = INFINITY;
        if (out->approx) continue;
        for (int k = 1; k < np && n < 2 * VF_NIV + 2; k++) {
            double r0 = rr[k - 1], r1 = rr[k];
            if ((r0 <= r) == (r1 <= r)) continue;
            x[n++] = zz[k - 1] + (zz[k] - zz[k - 1]) * (r - r0) / (r1 - r0);
        }
        if (n < 2 || n % 2 || n > 2 * VF_NIV) {               /* not a clean outline there (a round side's last bit): as the radius inside it */
            if (i && (out->ni[i - 1] > 1 || out->iv[i - 1][0][1] != INFINITY)) {
                out->ni[i] = out->ni[i - 1]; memcpy(out->iv[i], out->iv[i - 1], sizeof out->iv[i]); out->iv[i][0][0] = out->zsurf[i];
                if (out->iv[i][0][1] < out->iv[i][0][0]) out->iv[i][0][1] = out->iv[i][0][0];
            }
            continue;
        }
        for (int p = 1; p < n; p++) for (int q = p; q > 0 && x[q] < x[q - 1]; q--) { double t = x[q]; x[q] = x[q - 1]; x[q - 1] = t; }
        out->ni[i] = (unsigned char)(n / 2);
        for (int p = 0; p < n / 2; p++) { out->iv[i][p][0] = x[2 * p]; out->iv[i][p][1] = x[2 * p + 1] >= top - 1e-6 ? INFINITY : x[2 * p + 1]; }
        out->iv[i][0][0] = out->zsurf[i];
        if (n != 2 || out->iv[i][0][1] != INFINITY) out->simple = 0;
    }
    /* the outline for tilted axes: coarser arcs, the closing line to the axis left out */
    out->np = 0;
    double qr[512], qz[512]; int nq;
    if (out->approx) { qr[0] = 0; qz[0] = 0; qr[1] = rmax; qz[1] = 0; nq = 2; }
    else { nq = tp_polyline(seg, ns, qr, qz, 512, 0.1); while (nq > 2 && qr[nq - 1] < 1e-9) nq--; }
    for (int k = 0; k < nq && out->np < VF_NP; k++) { out->pr[out->np] = qr[k]; out->ph[out->np] = qz[k]; out->np++; }
    /* the sections behind the cutting length (tool entity fields: flute, shoulder and overall length = stick-out; the holder's outline on
       top of it, as bp_draw_tool draws it). A bare-cylinder tool has none. */
    if (!out->approx && tl->flute_len > 0 && tl->flute_len < tl->oal) {
        out->fl = tl->flute_len;
        double sl = tl->shoulder_len > tl->flute_len && tl->shoulder_len <= tl->oal ? tl->shoulder_len : tl->flute_len;
        if (part_clip(&out->part[0], qr, qz, nq, tl->flute_len, sl)) out->parts |= VFE_SHOULDER;
        if (part_clip(&out->part[1], qr, qz, nq, sl, tl->oal)) out->parts |= VFE_SHANK;
    }
    if (tl->oal > 0 && tl->holder_n > 1 && tl->holder_rz) {
        VfPart *p = &out->part[2];
        part_add(p, 0, tl->oal);
        for (int k = 0; k < tl->holder_n; k++) part_add(p, tl->holder_rz[2 * k], tl->oal + tl->holder_rz[2 * k + 1]);
        part_add(p, 0, p->h[p->np - 1]);
        if (p->rmax > 1e-9 && p->np < VF_NPP) out->parts |= VFE_HOLDER;
    }
    return 1;
}

static double zsurf_at(const VfTool *t, double r) {
    if (r >= t->rmax) return 1e300;
    double x = r / t->rmax * (VF_NS - 1); int i = (int)x;
    if (i >= VF_NS - 1) return t->zsurf[VF_NS - 1];
    return t->zsurf[i] + (t->zsurf[i + 1] - t->zsurf[i]) * (x - i);
}

static void vf_warn(VF *v, double x, double y, double z) {
    if (v->nwarn >= 4096) return;                       /* capped (ours) */
    if (v->nwarn == v->capwarn) { v->capwarn = v->capwarn ? v->capwarn * 2 : 64; v->warn = realloc(v->warn, v->capwarn * sizeof *v->warn); }
    v->warn[v->nwarn][0] = x; v->warn[v->nwarn][1] = y; v->warn[v->nwarn][2] = z; v->nwarn++;
}

/* one tool position, the axis +Z: cut every cell in the footprint from tip_z + zsurf(r) up (an undercut tool: its intervals), no
   higher than HMAX above the tip */
static int cut_at(VF *v, const VfTool *t, double x, double y, double tipz, double hmax) {
    int i0 = (int)((x - t->rmax - v->x0) / v->cell), i1 = (int)((x + t->rmax - v->x0) / v->cell);
    int j0 = (int)((y - t->rmax - v->y0) / v->cell), j1 = (int)((y + t->rmax - v->y0) / v->cell);
    if (i0 < 0) i0 = 0; if (j0 < 0) j0 = 0; if (i1 >= v->nx) i1 = v->nx - 1; if (j1 >= v->ny) j1 = v->ny - 1;
    int cut = 0;
    double r2 = t->rmax * t->rmax;
    for (int j = j0; j <= j1; j++) for (int i = i0; i <= i1; i++) {
        size_t ci = (size_t)j * v->nx + i;
        VfCol *c = &v->c[ci];
        if (!c->n || (c->n == 1 && c->s.hi <= tipz)) continue;       /* (nothing above the tip: no outline point is lower) */
        double px = v->x0 + (i + 0.5) * v->cell - x, py = v->y0 + (j + 0.5) * v->cell - y;
        double rr = px * px + py * py; if (rr > r2) continue;
        rr = sqrt(rr);
        double zs = zsurf_at(t, rr);
        if (hmax < INFINITY) {                                /* the cutting length alone */
            if (t->simple) { cut |= col_sub(v, ci, tipz + zs, tipz + hmax); continue; }
            int si = (int)(rr / t->rmax * (VF_NS - 1) + 0.5); if (si >= VF_NS) si = VF_NS - 1;
            for (int k = 0; k < t->ni[si]; k++) cut |= col_sub(v, ci, tipz + (k ? t->iv[si][k][0] : zs), tipz + fmin(hmax, t->iv[si][k][1]));
            continue;
        }
        if (t->simple) {
            if (c->n == 1) {                                  /* the usual case: the top comes down */
                double z = tipz + zs;
                if (z >= c->s.hi) continue;
                if (z > c->s.lo) { c->s.hi = z; c->s.khi = v->key; cut = 1; continue; }
            }
            cut |= col_sub(v, ci, tipz + zs, INFINITY);
            continue;
        }
        int si = (int)(rr / t->rmax * (VF_NS - 1) + 0.5); if (si >= VF_NS) si = VF_NS - 1;
        cut |= col_sub(v, ci, tipz + zs, tipz + t->iv[si][0][1]);
        for (int k = 1; k < t->ni[si]; k++) cut |= col_sub(v, ci, tipz + t->iv[si][k][0], tipz + t->iv[si][k][1]);
    }
    return cut;
}

/* ---- a tilted tool axis, and the tool's sections --------------------------------------------------------------------------------------------------------
   Where a vertical line crosses the tool depends only on the line's XY offset from the tip, so one table per (tool, axis) holds
   the Z intervals (relative to the tip) at offsets of a third of a cell; cutting looks the nearest one up (off by at most a sixth
   of a cell in XY). The tool is its revolved outline, its last radius carried on beyond the stock (ours: the tool came from there). */
struct VfStamp {
    double a[3], cell, res, x0, y0;          /* axis (tip -> spindle), the grid pitch it was made for, sample pitch, offset of sample (0, 0) */
    int w, h, *off, *rx0, *rx1;              /* off[w * h + 1]: the first interval of each sample; rx0 / rx1: each row's samples that have any */
    float *iv;                               /* lo, hi */
    int what;                                /* ST_* */
    double zlo;                              /* the lowest of IV */
};
/* what a footprint is of: the whole cutter (its top carried on without end), the cutting length alone, a section, a section 1 cell thinner */
enum { ST_TOOL, ST_FLUTE, ST_PART = 2, ST_THIN = 5 };
static void stamp_free(VfStamp *s) { if (!s) return; free(s->off); free(s->rx0); free(s->rx1); free(s->iv); free(s); }
void vf_tool_free(VfTool *t) { for (int i = 0; i < t->nst; i++) stamp_free(t->st[i]); t->nst = 0; }

/* the crossings of the vertical line at offset (dx, dy) with the outline revolved about axis A through the origin */
static int line_tool(const double *pr, const double *ph, int np, const double a[3], double dx, double dy, double *x, int max) {
    double c = dx * a[0] + dy * a[1], az = a[2], d2 = dx * dx + dy * dy;    /* height along the axis h(z) = c + az z; distance^2 = d2 + z^2 - h^2 */
    int n = 0;
    for (int k = 1; k < np && n < max; k++) {
        double r0 = pr[k - 1], h0 = ph[k - 1], r1 = pr[k], h1 = ph[k];
        if (fabs(h1 - h0) < 1e-9) {                           /* a disc face */
            if (fabs(az) < 1e-9) continue;
            double z = (h0 - c) / az, q = sqrt(fmax(0, d2 + z * z - h0 * h0));
            if ((r0 <= q) != (r1 <= q)) x[n++] = z;
            continue;
        }
        double m = (r1 - r0) / (h1 - h0), e = r0 + (c - h0) * m;             /* radius on this cone: e + m az z */
        double A = 1 - az * az - m * m * az * az, B = -2 * c * az - 2 * e * m * az, C = d2 - c * c - e * e, z[2]; int nz = 0;
        if (fabs(A) < 1e-12) { if (fabs(B) > 1e-12) z[nz++] = -C / B; }
        else { double D = B * B - 4 * A * C; if (D > 0) { D = sqrt(D); z[nz++] = (-B - D) / (2 * A); z[nz++] = (-B + D) / (2 * A); } }
        double lo = fmin(h0, h1), hi = fmax(h0, h1);
        for (int q = 0; q < nz && n < max; q++) { double h = c + az * z[q]; if (h > lo && h <= hi && e + m * az * z[q] >= 0) x[n++] = z[q]; }
    }
    for (int p = 1; p < n; p++) for (int q = p; q > 0 && x[q] < x[q - 1]; q--) { double t = x[q]; x[q] = x[q - 1]; x[q - 1] = t; }
    return n;
}
static VfStamp *stamp_make(const VF *v, const VfTool *t, const double a[3], int what) {
    VfStamp *s = calloc(1, sizeof *s);
    memcpy(s->a, a, sizeof s->a); s->cell = v->cell; s->res = v->cell / 3; s->what = what; s->zlo = INFINITY;
    double diag = hypot(hypot(v->xmax - v->xmin, v->ymax - v->ymin), v->ztop - v->zbot);
    double pr[VF_NP + 2], ph[VF_NP + 2]; int np = t->np;
    memcpy(pr, t->pr, np * sizeof *pr); memcpy(ph, t->ph, np * sizeof *ph);
    if (what == ST_TOOL) {
        double rl = pr[np - 1], H = ph[np - 1] + 2 * diag;
        pr[np] = rl; ph[np++] = H; pr[np] = 0; ph[np++] = H;
    } else {
        VfPart f; const VfPart *q = &f;
        if (what == ST_FLUTE) part_clip(&f, t->pr, t->ph, t->np, -1e-9, t->fl);
        else q = &t->part[(what - ST_PART) % 3];
        np = q->np; memcpy(ph, q->h, np * sizeof *ph);
        for (int k = 0; k < np; k++) pr[k] = what >= ST_THIN ? fmax(0, q->r[k] - v->cell) : q->r[k];
    }
    double bx[2] = { 1e300, -1e300 }, by[2] = { 1e300, -1e300 }, rm = 0;
    for (int k = 0; k < np; k++) {
        double ex = pr[k] * sqrt(fmax(0, 1 - a[0] * a[0])), ey = pr[k] * sqrt(fmax(0, 1 - a[1] * a[1])), x = ph[k] * a[0], y = ph[k] * a[1];
        bx[0] = fmin(bx[0], x - ex); bx[1] = fmax(bx[1], x + ex); by[0] = fmin(by[0], y - ey); by[1] = fmax(by[1], y + ey);
        rm = fmax(rm, pr[k]);
    }
    s->x0 = bx[0] - s->res; s->y0 = by[0] - s->res;
    s->w = (int)ceil((bx[1] - bx[0]) / s->res) + 3; s->h = (int)ceil((by[1] - by[0]) / s->res) + 3;
    s->off = malloc(((size_t)s->w * s->h + 1) * sizeof(int)); s->rx0 = malloc(s->h * sizeof(int)); s->rx1 = malloc(s->h * sizeof(int));
    size_t ni = 0, cap = 4096; s->iv = malloc(cap * 2 * sizeof(float));
    double hl = hypot(a[0], a[1]), nx = hl > 1e-9 ? -a[1] / hl : 0, ny = hl > 1e-9 ? a[0] / hl : 0;
    for (int j = 0; j < s->h; j++) {
        s->rx0[j] = s->w; s->rx1[j] = -1;
        for (int i = 0; i < s->w; i++) {
            s->off[(size_t)j * s->w + i] = (int)ni;
            double dx = s->x0 + i * s->res, dy = s->y0 + j * s->res, x[64];
            if (hl > 1e-9 && fabs(dx * nx + dy * ny) > rm) continue;
            int n = line_tool(pr, ph, np, a, dx + 1e-7 * v->cell, dy + 2e-7 * v->cell, x, 64);
            if (n < 2) continue;
            if (n % 2) { x[1] = x[n - 1]; n = 2; }            /* a tangent crossing: the outer two */
            for (int k = 0; k + 1 < n; k += 2) {
                if (ni == cap) { cap *= 2; s->iv = realloc(s->iv, cap * 2 * sizeof(float)); }
                if (x[k] < s->zlo) s->zlo = x[k];
                s->iv[2 * ni] = (float)x[k]; s->iv[2 * ni + 1] = (float)x[k + 1]; ni++;
            }
            if (i < s->rx0[j]) s->rx0[j] = i; if (i > s->rx1[j]) s->rx1[j] = i;
        }
    }
    s->off[(size_t)s->w * s->h] = (int)ni;
    return s;
}
static const VfStamp *stamp_for(const VF *v, VfTool *t, const double a[3], int what) {
    for (int i = 0; i < t->nst; i++) if (t->st[i]->what == what && t->st[i]->cell == v->cell && fabs(t->st[i]->a[0] - a[0]) + fabs(t->st[i]->a[1] - a[1]) + fabs(t->st[i]->a[2] - a[2]) < 1e-9) return t->st[i];
    if (t->nst == 24) { stamp_free(t->st[0]); memmove(t->st, t->st + 1, 23 * sizeof *t->st); t->nst = 23; }
    return t->st[t->nst++] = stamp_make(v, t, a, what);
}
/* does the footprint at P meet material (deeper than a thousandth of a cell)? */
static int stamp_hits(VF *v, const VfStamp *s, const double p[3]) {
    double zlo = p[2] + s->zlo, tol = v->cell * 1e-3;
    if (!(zlo < v->ztop - tol)) return 0;
    int i0 = (int)ceil((p[0] + s->x0 - v->x0) / v->cell - 0.5), i1 = (int)floor((p[0] + s->x0 + (s->w - 1) * s->res - v->x0) / v->cell - 0.5);
    int j0 = (int)ceil((p[1] + s->y0 - v->y0) / v->cell - 0.5), j1 = (int)floor((p[1] + s->y0 + (s->h - 1) * s->res - v->y0) / v->cell - 0.5);
    if (i0 < 0) i0 = 0; if (j0 < 0) j0 = 0; if (i1 >= v->nx) i1 = v->nx - 1; if (j1 >= v->ny) j1 = v->ny - 1;
    if (i0 > i1 || j0 > j1) return 0;
    for (int bj = j0 / VF_BLK; bj <= j1 / VF_BLK; bj++) for (int bi = i0 / VF_BLK; bi <= i1 / VF_BLK; bi++) {
        double *bm = &v->bmax[(size_t)bj * v->bnx + bi];
        if (*bm <= zlo + tol) continue;
        int ia = bi * VF_BLK, ib = ia + VF_BLK - 1, ja = bj * VF_BLK, jb = ja + VF_BLK - 1; double top = -INFINITY;
        if (ib >= v->nx) ib = v->nx - 1; if (jb >= v->ny) jb = v->ny - 1;
        for (int j = ja; j <= jb; j++) for (int i = ia; i <= ib; i++) { double z = vf_top(v, (size_t)j * v->nx + i, NULL); if (z > top) top = z; }
        *bm = top;                                           /* (cuts only lower it: still a bound later) */
        if (top <= zlo + tol) continue;
        if (ia < i0) ia = i0; if (ib > i1) ib = i1; if (ja < j0) ja = j0; if (jb > j1) jb = j1;
        for (int j = ja; j <= jb; j++) {
            int sj = (int)floor((v->y0 + (j + 0.5) * v->cell - p[1] - s->y0) / s->res + 0.5);
            if (sj < 0 || sj >= s->h) continue;
            for (int i = ia; i <= ib; i++) {
                int n; const VfSeg *c = vf_col(v, (size_t)j * v->nx + i, &n);
                if (!n || c[n - 1].hi <= zlo + tol) continue;
                int si = (int)floor((v->x0 + (i + 0.5) * v->cell - p[0] - s->x0) / s->res + 0.5);
                if (si < s->rx0[sj] || si > s->rx1[sj]) continue;
                size_t q = (size_t)sj * s->w + si;
                for (int k = s->off[q]; k < s->off[q + 1]; k++) for (int m = 0; m < n; m++)
                    if (fmin(c[m].hi, p[2] + s->iv[2 * k + 1]) - fmax(c[m].lo, p[2] + s->iv[2 * k]) > tol) return 1;
            }
        }
    }
    return 0;
}
static int cut_stamp(VF *v, const VfStamp *s, const double p[3]) {
    int cut = 0;
    int j0 = (int)ceil((p[1] + s->y0 - v->y0) / v->cell - 0.5), j1 = (int)floor((p[1] + s->y0 + (s->h - 1) * s->res - v->y0) / v->cell - 0.5);
    if (j0 < 0) j0 = 0; if (j1 >= v->ny) j1 = v->ny - 1;
    for (int j = j0; j <= j1; j++) {
        int sj = (int)floor((v->y0 + (j + 0.5) * v->cell - p[1] - s->y0) / s->res + 0.5);
        if (sj < 0 || sj >= s->h || s->rx1[sj] < s->rx0[sj]) continue;
        int i0 = (int)ceil((p[0] + s->x0 + (s->rx0[sj] - 0.5) * s->res - v->x0) / v->cell - 0.5), i1 = (int)floor((p[0] + s->x0 + (s->rx1[sj] + 0.5) * s->res - v->x0) / v->cell - 0.5);
        if (i0 < 0) i0 = 0; if (i1 >= v->nx) i1 = v->nx - 1;
        for (int i = i0; i <= i1; i++) {
            size_t ci = (size_t)j * v->nx + i;
            if (!v->c[ci].n) continue;
            int si = (int)floor((v->x0 + (i + 0.5) * v->cell - p[0] - s->x0) / s->res + 0.5);
            if (si < 0 || si >= s->w) continue;
            size_t q = (size_t)sj * s->w + si;
            for (int k = s->off[q]; k < s->off[q + 1]; k++) cut |= col_sub(v, ci, p[2] + s->iv[2 * k], p[2] + s->iv[2 * k + 1]);
        }
    }
    return cut;
}
/* a point of the motion's tool plane in the world */
static void fr_w(const NcFrame *fr, double p[3]) {
    if (!fr) return;
    double q[3] = { p[0], p[1], p[2] };
    for (int c = 0; c < 3; c++) p[c] = fr->m[c] * q[0] + fr->m[3 + c] * q[1] + fr->m[6 + c] * q[2] + fr->o[c];
}

int vf_cut(VF *v, VfTool *tool, const NcMotion *m, const NcFrame *fr) {
    if (m->kind == NCM_TOOL) return 0;
    if (m->has_ax) return 0;                             /* a stored 5-axis move: the caller leaves such operations out (cui_verify.c) */
    const VfStamp *st = NULL, *full[3], *thin[3]; int np = 0, bit[3], key = v->key, rapid = m->feed < 0 && (v->check & VFE_FLUTE);
    double a[3] = { 0, 0, 1 }; int tilted = fr && !(fr->m[8] > 1 - 1e-12);
    if (tilted) memcpy(a, fr->m + 6, sizeof a);
    /* the shoulder / shank are checked: the cutting length cuts alone and what they run into is still there to be found. Their
       collision check is one cell thinner than they are (ours: the grid's own error must not raise one); what a shank that is
       not colliding would rub off is left standing. Not checked: they only count where they are thicker than the cutter. */
    int slow = v->check & tool->parts & (VFE_SHOULDER | VFE_SHANK);
    for (int k = 0; k < 3; k++) {
        int b = VFE_SHOULDER << k;
        if (!(tool->parts & b) || !((v->check & b) || slow || tool->part[k].rmax > tool->rmax * (1 + 1e-9))) continue;
        bit[np] = b; full[np] = stamp_for(v, tool, a, ST_PART + k);
        thin[np] = !(v->check & b) ? NULL : k == 2 ? full[np] : stamp_for(v, tool, a, ST_THIN + k); np++;
    }
    if (tilted) st = stamp_for(v, tool, a, slow ? ST_FLUTE : ST_TOOL);
    v->hit = 0;
    int cut = 0;
    if (m->kind == NCM_DRILL && !st && tool->simple && !np) {   /* R plane -> depth (the pecks don't change the geometry) */
        double p[3] = { m->b[0], m->b[1], m->b[2] }; fr_w(fr, p);
        cut = cut_at(v, tool, p[0], p[1], p[2], INFINITY);
        if (cut && m->feed < 0) vf_warn(v, p[0], p[1], p[2]);
        return cut;
    }
    double t1 = m->kind == NCM_DRILL ? 0.5 : 1;          /* nc_motion_point: a drill goes down in the first half */
    double p0[3], p1[3]; nc_motion_point(m, 0, p0); nc_motion_point(m, t1, p1);
    double L = hypot(p1[0] - p0[0], hypot(p1[1] - p0[1], p1[2] - p0[2]));
    int steps = (int)(L / (v->cell * 0.5)) + 1;
    if (steps > 200000) steps = 200000;                  /* safety cap (ours) */
    for (int s = 1; s <= steps; s++) {
        double p[3]; nc_motion_point(m, t1 * s / steps, p); fr_w(fr, p);
        if (rapid) v->key = v->hitkey;
        if (st ? cut_stamp(v, st, p) : cut_at(v, tool, p[0], p[1], p[2], slow ? tool->fl : INFINITY)) {
            cut = 1;
            if (m->feed < 0) { vf_warn(v, p[0], p[1], p[2]); if (rapid) v->hit |= VFE_FLUTE; }
        }
        for (int k = 0; k < np; k++) {
            if (thin[k]) {                                   /* checked: a collision cuts, in the collision's colour */
                if (!stamp_hits(v, thin[k], p)) continue;
                v->hit |= bit[k]; v->key = v->hitkey;
            } else { v->key = key; if (!stamp_hits(v, full[k], p)) continue; }
            cut_stamp(v, full[k], p); cut = 1;
        }
        v->key = key;
    }
    return cut;
}

double vf_volume_removed(const VF *v) {
    double left = 0;
    for (size_t i = 0; i < (size_t)v->nx * v->ny; i++) { int n; const VfSeg *s = vf_col(v, i, &n); for (int k = 0; k < n; k++) left += s[k].hi - s[k].lo; }
    return (v->vol0 - left) * v->cell * v->cell;
}

/* packed: per cell the count byte (255 = an int count follows), then its intervals */
void vf_snap(const VF *v, VfSnap *s) {
    size_t nc = (size_t)v->nx * v->ny, sz = 0;
    for (size_t i = 0; i < nc; i++) sz += 1 + (v->c[i].n >= 255 ? sizeof(int) : 0) + v->c[i].n * sizeof(VfSeg);
    s->data = malloc(sz); s->n = sz; s->kvoid = malloc(nc * sizeof(int));
    unsigned char *p = s->data;
    for (size_t i = 0; i < nc; i++) {
        int n; const VfSeg *q = vf_col(v, i, &n);
        if (n >= 255) { *p++ = 255; memcpy(p, &n, sizeof n); p += sizeof n; } else *p++ = (unsigned char)n;
        memcpy(p, q, n * sizeof *q); p += n * sizeof *q;
        s->kvoid[i] = v->c[i].kvoid;
    }
}
void vf_restore(VF *v, const VfSnap *s) {
    const unsigned char *p = s->data; VfSeg *tmp = NULL; int tc = 0;
    for (size_t i = 0; i < (size_t)v->nx * v->ny; i++) {
        int n = *p++; if (n == 255) { memcpy(&n, p, sizeof n); p += sizeof n; }
        if (n > tc) { tc = n + 8; tmp = realloc(tmp, tc * sizeof *tmp); }
        if (n) memcpy(tmp, p, n * sizeof *tmp);
        p += n * sizeof *tmp;
        col_set(&v->c[i], tmp, n); v->c[i].kvoid = s->kvoid[i];
    }
    vf_bounds_reset(v);
    free(tmp);
}
void vf_snap_free(VfSnap *s) { free(s->data); free(s->kvoid); s->data = NULL; s->kvoid = NULL; s->n = 0; }

/* ---- the stock's columns from a shape (formats/simulator.md 11) */
int vf_stock_mesh(VF *v, const double *tri, int ntri) {
    size_t nc = (size_t)v->nx * v->ny;
    int *cnt = calloc(nc + 1, sizeof(int)); double *z = NULL; int bad = 0;
    if (!cnt) return -1;
    double jx = 1.37e-5 * v->cell, jy = 2.11e-5 * v->cell;      /* off the cell centre, so that no line runs through an edge (ours) */
    for (int pass = 0; pass < 2; pass++) {
        if (pass) {                                            /* counts -> starts (filled backwards below) */
            for (size_t i = 0; i < nc; i++) cnt[i + 1] += cnt[i];
            z = malloc(((size_t)cnt[nc] + 1) * sizeof(double)); if (!z) { free(cnt); return -1; }
        }
        for (int k = 0; k < ntri; k++) {
            const double *a = tri + 9 * k, *b = a + 3, *c = a + 6;
            double d = (b[0] - a[0]) * (c[1] - a[1]) - (c[0] - a[0]) * (b[1] - a[1]);
            if (fabs(d) < 1e-18) continue;
            double lx = fmin(a[0], fmin(b[0], c[0])), hx = fmax(a[0], fmax(b[0], c[0])), ly = fmin(a[1], fmin(b[1], c[1])), hy = fmax(a[1], fmax(b[1], c[1]));
            int i0 = (int)ceil((lx - jx - v->x0) / v->cell - 0.5), i1 = (int)floor((hx - jx - v->x0) / v->cell - 0.5);
            int j0 = (int)ceil((ly - jy - v->y0) / v->cell - 0.5), j1 = (int)floor((hy - jy - v->y0) / v->cell - 0.5);
            if (i0 < 0) i0 = 0; if (j0 < 0) j0 = 0; if (i1 >= v->nx) i1 = v->nx - 1; if (j1 >= v->ny) j1 = v->ny - 1;
            for (int j = j0; j <= j1; j++) for (int i = i0; i <= i1; i++) {
                double px = v->x0 + (i + 0.5) * v->cell + jx, py = v->y0 + (j + 0.5) * v->cell + jy;
                double w1 = ((px - a[0]) * (c[1] - a[1]) - (c[0] - a[0]) * (py - a[1])) / d;
                double w2 = ((b[0] - a[0]) * (py - a[1]) - (px - a[0]) * (b[1] - a[1])) / d;
                if (w1 < 0 || w2 < 0 || w1 + w2 > 1) continue;
                size_t ci = (size_t)j * v->nx + i;
                if (!pass) cnt[ci]++;
                else z[--cnt[ci]] = a[2] + w1 * (b[2] - a[2]) + w2 * (c[2] - a[2]);
            }
        }
    }
    /* after the backward fill cnt[i] = the start of cell i's crossings, cnt[i + 1] its end */
    VfSeg *o = NULL; int oc = 0;
    for (size_t i = 0; i < nc; i++) {
        int n = cnt[i + 1] - cnt[i]; double *x = z + cnt[i];
        for (int p = 1; p < n; p++) for (int q = p; q > 0 && x[q] < x[q - 1]; q--) { double t = x[q]; x[q] = x[q - 1]; x[q - 1] = t; }
        int m = 0;
        if (n % 2) { bad++; n = 0; }
        if (n / 2 > oc) { oc = n / 2 + 8; o = realloc(o, oc * sizeof *o); }
        for (int p = 0; p + 1 < n; p += 2) if (x[p + 1] - x[p] > 1e-9) {
            if (m && x[p] - o[m - 1].hi < 1e-9) { o[m - 1].hi = x[p + 1]; continue; }   /* two shells touching: one interval */
            o[m++] = (VfSeg){ x[p], x[p + 1], -1, -1 }; }
        col_set(&v->c[i], o, m); v->c[i].kvoid = -1;
    }
    free(o); free(z); free(cnt);
    stock_done(v);
    return bad;
}

/* the mesh: each column's intervals as flat tops and bottoms (X-runs of equal columns and colours merged - uncut areas collapse
   to a few quads) plus the walls where a neighbour has no material, and the stock's outer walls. Ours. Each vertex
   x y z nx ny nz r g b, the faces outward. */
static float *qemit(float *o, const float *c, double ax, double ay, double az, double bx, double by, double bz,
                    double cx, double cy, double cz, double dx, double dy, double dz) {
    double ux = bx - ax, uy = by - ay, uz = bz - az, vx = dx - ax, vy = dy - ay, vz = dz - az;
    double nx = uy * vz - uz * vy, ny = uz * vx - ux * vz, nz = ux * vy - uy * vx;
    double l = sqrt(nx * nx + ny * ny + nz * nz); if (l < 1e-12) return o; nx /= l; ny /= l; nz /= l;
    const double *q[4] = { (double[]){ax, ay, az}, (double[]){bx, by, bz}, (double[]){cx, cy, cz}, (double[]){dx, dy, dz} };
    const int T[6] = { 0, 1, 2, 0, 2, 3 };
    for (int k = 0; k < 6; k++) {
        o[0] = (float)q[T[k]][0]; o[1] = (float)q[T[k]][1]; o[2] = (float)q[T[k]][2];
        o[3] = (float)nx; o[4] = (float)ny; o[5] = (float)nz; o[6] = c[0]; o[7] = c[1]; o[8] = c[2]; o += 9;
    }
    return o;
}

/* the colour of a cut key (none / -1: the stock's) */
typedef struct { const VF *v; const float *cell, *key, *stock; int nkey; } MeshCol;
static const float *key_rgb(const MeshCol *m, int k) { return k >= 0 && k < m->nkey ? m->key + 3 * k : m->stock; }
static const float *face_rgb(const MeshCol *m, size_t ci, int k) { return m->cell ? m->cell + 3 * ci : key_rgb(m, k); }
static int same_col(const MeshCol *m, size_t a, size_t b) {   /* two columns draw as one: the same intervals and colours */
    int na, nb; const VfSeg *x = vf_col(m->v, a, &na), *y = vf_col(m->v, b, &nb);
    if (na != nb) return 0;
    for (int k = 0; k < na; k++) if (x[k].lo != y[k].lo || x[k].hi != y[k].hi || (!m->cell && (key_rgb(m, x[k].klo) != key_rgb(m, y[k].klo) || key_rgb(m, x[k].khi) != key_rgb(m, y[k].khi)))) return 0;
    return !m->cell || !memcmp(m->cell + 3 * a, m->cell + 3 * b, 3 * sizeof(float));
}
/* the colour of cell A's wall where column B (or the outside: SIZE_MAX) is empty at height Z */
static const float *wall_rgb(const MeshCol *m, size_t a, size_t b, double z) {
    if (m->cell) return m->cell + 3 * a;
    if (b == SIZE_MAX) return m->stock;
    int n; const VfSeg *s = vf_col(m->v, b, &n), *below = NULL;
    if (!n) return key_rgb(m, m->v->c[b].kvoid);
    for (int k = 0; k < n && s[k].hi <= z + 1e-12; k++) below = &s[k];
    return key_rgb(m, below ? below->khi : s[0].klo);
}
typedef struct { float *buf, *o; size_t cap; } MeshOut;
static void quad(MeshOut *q, const float *c, const double p[12]) {
    size_t off = q->o - q->buf;
    if (off + 6 * 9 > q->cap * 9) { q->cap *= 2; q->buf = realloc(q->buf, q->cap * 9 * sizeof(float)); q->o = q->buf + off; }
    q->o = qemit(q->o, c, p[0], p[1], p[2], p[3], p[4], p[5], p[6], p[7], p[8], p[9], p[10], p[11]);
}
/* the walls of cell A's material where its neighbour B has none, on the cell edge (x0, y0) - (x1, y1) */
static void walls(MeshOut *q, const MeshCol *m, size_t a, size_t b, double x0, double y0, double x1, double y1) {
    int na, nb = 0; const VfSeg *s = vf_col(m->v, a, &na), *t = b == SIZE_MAX ? NULL : vf_col(m->v, b, &nb);
    for (int k = 0; k < na; k++) {
        double z = s[k].lo;
        for (int i = 0; i <= nb; i++) {                        /* the gaps of B, bottom to top */
            double e = i < nb ? fmin(t[i].lo, s[k].hi) : s[k].hi;
            if (e > z + 1e-12) { const double p[12] = { x1, y1, e, x0, y0, e, x0, y0, z, x1, y1, z }; quad(q, wall_rgb(m, a, b, 0.5 * (z + e)), p); }
            if (i < nb && t[i].hi > z) z = t[i].hi;
            if (z >= s[k].hi) break;
        }
    }
}
int vf_mesh(const VF *v, const float *cellrgb, const float *keyrgb, int nkey, const float stockrgb[3], float **out) {
    static const float white[3] = { 1, 1, 1 };
    MeshCol m = { v, cellrgb, keyrgb, stockrgb ? stockrgb : white, keyrgb ? nkey : 0 };
    MeshOut q; q.cap = 4096; q.buf = q.o = malloc(q.cap * 9 * sizeof(float));
#define CI(ci, cj) ((size_t)(cj) * v->nx + (ci))
    for (int j = 0; j < v->ny; j++) {
        double ya = v->y0 + j * v->cell, yb = ya + v->cell;
        for (int i = 0, ie; i < v->nx; i = ie) {
            size_t c0 = CI(i, j);
            for (ie = i + 1; ie < v->nx && same_col(&m, c0, CI(ie, j)); ie++) ;      /* the run of cells with the same material */
            double xa = v->x0 + i * v->cell, xb = v->x0 + ie * v->cell;
            int n; const VfSeg *s = vf_col(v, c0, &n);
            for (int k = 0; k < n; k++) {
                const double t[12] = { xa, ya, s[k].hi, xb, ya, s[k].hi, xb, yb, s[k].hi, xa, yb, s[k].hi };
                const double b[12] = { xa, ya, s[k].lo, xa, yb, s[k].lo, xb, yb, s[k].lo, xb, ya, s[k].lo };
                quad(&q, face_rgb(&m, c0, s[k].khi), t); quad(&q, face_rgb(&m, c0, s[k].klo), b);
            }
            if (i == 0) walls(&q, &m, c0, SIZE_MAX, xa, yb, xa, ya);                                  /* -x border */
            size_t e = CI(ie - 1, j), r = ie < v->nx ? CI(ie, j) : SIZE_MAX;
            walls(&q, &m, e, r, xb, ya, xb, yb);                                                       /* towards +x */
            if (r != SIZE_MAX) walls(&q, &m, r, e, xb, yb, xb, ya);                                     /* the next run's, towards -x */
        }
        for (int i = 0; i < v->nx; i++) {
            size_t a = CI(i, j), b = j + 1 < v->ny ? CI(i, j + 1) : SIZE_MAX;
            double xa = v->x0 + i * v->cell, xb = xa + v->cell;
            if (j == 0) walls(&q, &m, a, SIZE_MAX, xa, ya, xb, ya);                                     /* -y border */
            walls(&q, &m, a, b, xb, yb, xa, yb);
            if (b != SIZE_MAX) walls(&q, &m, b, a, xa, yb, xb, yb);
        }
    }
#undef CI
    *out = q.buf;
    return (int)((q.o - q.buf) / 9);                          /* vertices (9 floats each) */
}

/* the target's top surface over the grid (ours: Mastercam's Compare is ModuleWorks McamVerification.SetTarget, NOT
   portable): every triangle (9 doubles: 3 vertices) rasterised at the cell centres in XY, the highest Z kept; cells no
   triangle covers get -1e300. Returns a malloc'd nx * ny array. */
double *vf_target_top(const VF *v, const double *tri, int ntri) {
    size_t nc = (size_t)v->nx * v->ny;
    double *t = malloc(nc * sizeof(double));
    if (!t) return NULL;
    for (size_t i = 0; i < nc; i++) t[i] = -1e300;
    for (int k = 0; k < ntri; k++) {
        const double *a = tri + 9 * k, *b = a + 3, *c = a + 6;
        double d = (b[0] - a[0]) * (c[1] - a[1]) - (c[0] - a[0]) * (b[1] - a[1]);
        if (fabs(d) < 1e-18) continue;                      /* vertical / degenerate in XY */
        double lx = fmin(a[0], fmin(b[0], c[0])), hx = fmax(a[0], fmax(b[0], c[0]));
        double ly = fmin(a[1], fmin(b[1], c[1])), hy = fmax(a[1], fmax(b[1], c[1]));
        int i0 = (int)ceil((lx - v->x0) / v->cell - 0.5), i1 = (int)floor((hx - v->x0) / v->cell - 0.5);
        int j0 = (int)ceil((ly - v->y0) / v->cell - 0.5), j1 = (int)floor((hy - v->y0) / v->cell - 0.5);
        if (i0 < 0) i0 = 0; if (j0 < 0) j0 = 0; if (i1 >= v->nx) i1 = v->nx - 1; if (j1 >= v->ny) j1 = v->ny - 1;
        for (int j = j0; j <= j1; j++) for (int i = i0; i <= i1; i++) {
            double px = v->x0 + (i + 0.5) * v->cell, py = v->y0 + (j + 0.5) * v->cell;
            double w1 = ((px - a[0]) * (c[1] - a[1]) - (c[0] - a[0]) * (py - a[1])) / d;
            double w2 = ((b[0] - a[0]) * (py - a[1]) - (px - a[0]) * (b[1] - a[1])) / d;
            double w0 = 1 - w1 - w2;
            if (w0 < -1e-9 || w1 < -1e-9 || w2 < -1e-9) continue;
            double z = w0 * a[2] + w1 * b[2] + w2 * c[2];
            size_t ci = (size_t)j * v->nx + i;
            if (z > t[ci]) t[ci] = z;
        }
    }
    return t;
}

int vf_stock_box(const McamFile *f, const NcMotion *m, int n, const NcFrame *fr, double max_tool_r, double ztop_hint, int use_setup, double box[6]) {
    if (n <= 0) return 0;
    double lo[3] = { 1e300, 1e300, 1e300 }, hi[3] = { -1e300, -1e300, -1e300 };
    int tilted = 0;
    for (int i = 0; i < n; i++) {
        if (m[i].kind == NCM_TOOL) continue;
        int tl = m[i].frame && fr[m[i].frame].m[8] < 1 - 1e-12;
        if (tl) { tilted = 1; if (m[i].feed < 0) continue; }   /* a tilted op's rapids stand off sideways: not part of the estimate */
        for (int e = 0; e < 2; e++) { double p[3]; memcpy(p, e ? m[i].b : m[i].a, sizeof p); if (m[i].frame) fr_w(&fr[m[i].frame], p);
            for (int k = 0; k < 3; k++) { if (p[k] < lo[k]) lo[k] = p[k]; if (p[k] > hi[k]) hi[k] = p[k]; } }
    }
    if (lo[0] > hi[0]) return 0;
    if (use_setup && f->stock[0] > 0 && f->stock[1] > 0 && f->stock[2] > 0 && f->stock_shape == 0 && f->stock_rec && f->stock_vno >= 2 && f->stock_vno <= 6) {
        /* a stock plane other than Top (cui_stock.c): Front .. Left turn the box onto world axes, so the box of its 12 lines
           (stock_calc_geom, F.stock_lines) is the stock - ours, as the rest of this Verify; Iso (7) / other planes: no stock box */
        for (int k = 0; k < 3; k++) { box[k] = 1e300; box[3 + k] = -1e300; }
        for (int l = 0; l < 12; l++) for (int e = 0; e < 2; e++) for (int k = 0; k < 3; k++) {
            double q = f->stock_lines[l][3 * e + k]; if (q < box[k]) box[k] = q; if (q > box[3 + k]) box[3 + k] = q; }
        if (lo[2] < box[2]) box[2] = lo[2] - (mcam_is_metric(f) ? 1.0 : 0.05);
        return 1;
    }
    if (use_setup && f->stock[0] > 0 && f->stock[1] > 0 && f->stock[2] > 0 && f->stock_shape == 0 && !(f->stock_rec && f->stock_vno > 1)) {   /* rectangular (group +0x1264 = 0), Top */
        /* job_setup_stock_corners (mccore 0x1805e4dc0): min = origin + OFF, max = min + size */
        double dx = 0, dy = 0, dz = 0;
        switch (f->stock_sel) {
        case 0: dx = -f->stock[0] / 2; dy = -f->stock[1] / 2; dz = -f->stock[2]; break;   /* centre of the top face */
        case 1: dx = 0;            dy = -f->stock[1]; dz = -f->stock[2]; break;
        case 2: dx = -f->stock[0]; dy = -f->stock[1]; dz = -f->stock[2]; break;
        case 3: dx = -f->stock[0]; dy = 0;            dz = -f->stock[2]; break;
        case 4: dx = 0;            dy = 0;            dz = -f->stock[2]; break;
        case 5: dx = 0;            dy = -f->stock[1]; dz = 0; break;
        case 6: dx = -f->stock[0]; dy = -f->stock[1]; dz = 0; break;
        case 7: dx = -f->stock[0]; dy = 0;            dz = 0; break;
        default: break;                                                                 /* 8: min/min/bottom */
        }
        box[0] = f->stock_org[0] + dx; box[3] = box[0] + f->stock[0];
        box[1] = f->stock_org[1] + dy; box[4] = box[1] + f->stock[1];
        box[2] = f->stock_org[2] + dz; box[5] = box[2] + f->stock[2];
        if (lo[2] < box[2]) box[2] = lo[2] - (mcam_is_metric(f) ? 1.0 : 0.05);   /* through-cuts (drill tips): ours */
        return 1;
    }
    /* no stock setup: motions' bounds + the largest tool radius; top = the ops' top of stock when known,
       else the highest feed-motion point (rapids / clearance excluded) - OURS */
    box[0] = lo[0] - max_tool_r; box[3] = hi[0] + max_tool_r;
    box[1] = lo[1] - max_tool_r; box[4] = hi[1] + max_tool_r;
    double zf = -1e300;
    for (int i = 0; i < n; i++) if (m[i].feed >= 0 && m[i].kind != NCM_TOOL) {
        for (int e = 0; e < 2; e++) { double p[3]; memcpy(p, e ? m[i].b : m[i].a, sizeof p); if (m[i].frame) fr_w(&fr[m[i].frame], p); if (p[2] > zf) zf = p[2]; } }
    box[5] = ztop_hint == ztop_hint ? ztop_hint : zf > -1e200 ? zf : hi[2];
    box[2] = lo[2] - (mcam_is_metric(f) ? 1.0 : 0.05);
    if (tilted) { box[2] = fmin(box[2], lo[2] - max_tool_r); box[5] = fmax(box[5], hi[2] + max_tool_r); }
    if (box[5] - box[2] < 1e-6) box[2] = box[5] - (mcam_is_metric(f) ? 1.0 : 0.05);
    return 1;
}
