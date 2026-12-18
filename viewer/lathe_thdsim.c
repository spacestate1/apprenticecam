/* lathe_thdsim.c - see lathe_thdsim.h. Names: local_XX of decomp/mclathe_all.c l.428867-429335. */
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "lathe_thdsim.h"

static double rd(const uint8_t *b, int o) { double v; memcpy(&v, b + o, 8); return v; }
static int rh(const uint8_t *b, int o) { int16_t v; memcpy(&v, b + o, 2); return v; }

/* AddThreadPoint 0x180259ca0: the array grows by 10 up to 0x7d00 points. The swap byte (201 +0x6a) exchanges the two there and the verifier's
   reader takes them back with the same byte (mcverify FUN_18002bd50, +0x882): not done here, z stays z */
typedef struct { LtThdPt *p; int n, cap, bad; } Acc;
static void add(Acc *a, double z, double x, int code) {
    if (a->bad) return;
    if (a->n == a->cap) {
        LtThdPt *q; int c = a->cap ? 2 * a->cap : 64; if (a->n >= 0x7d00) { a->bad = 1; return; }
        if (c > 0x7d00) c = 0x7d00;
        if (!(q = realloc(a->p, (size_t)c * sizeof *q))) { a->bad = 1; return; }
        a->p = q; a->cap = c;
    }
    a->p[a->n].z = z; a->p[a->n].x = x; a->p[a->n++].code = code;
}
/* QuadraticFormula 0x18025ac60, ThreadArea 0x18025acf0 */
static double quad(double a, double b, double c) { return fabs(a) < 0.0001 ? -(c / b) : (sqrt(b * b - a * 4.0 * c) - b) / (a * 2.0); }
static double area(double k, double w, double d) { return (k * d + w) * d; }

double lathe_thread_lead(const uint8_t *r201) { double l = rd(r201, 0x38); return l < 0.0 ? -1.0 / l : l; }

int lathe_thread_points(const uint8_t *a, const uint8_t *b, LtThdPt **out) {
    Acc A = { 0 }; *out = NULL;
    int nspring = rh(a, 0x18), st = rh(a, 0x30), starts = st < 0 ? -st : st, mode = a[0x48], n = rh(a, 0x4a), itype = rh(b, 0x68), swap = b[0x6a];
    double fin = rd(a, 0x20), sgn = st >= 0 ? 1.0 : -1.0, clear = rd(a, 0x38), inf = rd(a, 0x40);
    double crest = rd(b, 0x18), root = rd(b, 0x20), z0 = rd(b, 0x28), z1 = rd(b, 0x30), lead = lathe_thread_lead(b), first = rd(b, 0x40), last = rd(b, 0x48);
    double acc = rd(b, 0x50), a1 = rd(b, 0x58), a2 = rd(b, 0x60), rend = rd(b, 0x70);
    double sy = 1.0, sx = -1.0, k = 0, step = 0, dA = 0, off = 0;
    if (crest < 0.0) { sy = -1.0; root = -root; rend = -rend; crest = -crest; }
    if (root > crest) { root = -root; crest = -crest; sy = -sy; rend = -rend; }        /* an ID thread */
    double w = lead / (swap != 1 ? 6.0 : 12.0);                                          /* local_150 */
    if (z1 <= z0) sx = 1.0; else { z0 = -z0; z1 = -z1; }
    double taper = atan((root - rend) / (z0 - z1)), h = fabs(crest - root), tt = tan(taper), ti = tan(inf);
    if (!(h > 0) || !isfinite(taper) || !(lead > 0) || starts > 1000) return 0;          /* (ours: no thread in these records) */
    if (nspring < 1) fin = 0.0;
    if (mode == 0) {                                                                    /* equal area */
        k = (tan(fabs(a2 - a1)) + tan(fabs(a1))) * 0.5;
        double ar = area(k, w, (h - fin) - last);
        if (n == 0) {
            double d = first == 0.0 ? area(k, w, h - fin) - ar : area(k, w, first);
            if (d < 1e-08) d = 1e-08;
            d = floor(ar / d + 1.0); n = d > 1000 ? 1000 : (int)d;
        }
        dA = ar / n;
    } else if (n == 0) {
        step = (h - fin) - last; n = (int)(short)(int)(step / first); if (n < 1) n = 1;
        step /= n;
    } else step = ((h - fin) - last) / n;
    if (1e-12 < last) n++;
    if (inf < 0.0) off = tan(-inf) * h;
#define CLR(a100) (taper <= 0.0 ? clear + rend + h : h / (1.0 - ti * tt) + clear + root + (a100))
    double x120 = 0, e8z = 0, e8x = 0;
    for (int pass = 0; pass < 2; pass++) {                                              /* 0 = dry: where the last cut starts (x120) */
        double f8 = pass ? (acc + z0) - x120 : 0.0, x = x120, prev = 0;
        for (int i = 1; i <= n; i++) {
            double a100 = acc * tt, clr = CLR(a100), dep;
            if (last <= 1e-12 || i != n) dep = mode == 0 ? quad(k, w, -(i * dA)) : i * step;
            else dep = (mode == 0 ? quad(k, w, -((i - 1) * dA)) : (i - 1) * step) + last;
            if (itype == 2) x = acc + z0;
            else {
                double nx = ((h - dep) * ti) / (1.0 - ti * tt) + acc + z0;
                if (itype == 3) {                                                       /* zigzag infeed */
                    if (i == 1) { prev = acc + z0; x = z0 + f8 + acc; }
                    x = (i & 1) ? (nx - prev) + x : x - (nx - prev);
                    prev = nx;
                } else x = nx;
            }
            if (inf < 0.0) x += off;
            double d = h - dep, ys, ye, dep1 = d; x120 = x;
            ys = itype == 2 ? root + a100 + d : d / (1.0 - ti * tt) + root + a100;
            ye = d + rend;
            if (!pass) continue;
            double xs = x;
            for (int s = 0; s < starts; s++) {
                if (i == 1 && s == 0) { e8z = xs * sx; e8x = clr * sy; }
                add(&A, xs * sx, clr * sy, 3);
                add(&A, xs * sx, ys * sy, 0);
                add(&A, z1 * sx, ye * sy, 1);
                if (1 < starts) {
                    double ac = acc; if (s + 1 != starts) ac = (((s + 1) * lead) / starts) * sgn + acc;
                    double aa = tt * ac; clr = CLR(aa);
                    xs = (x120 - acc) + ac;
                    ys = itype == 2 ? root + aa + dep1 : dep1 / (1.0 - ti * tt) + root + aa;
                    ye = dep1 + rend;
                }
                add(&A, z1 * sx, clr * sy, 2);
            }
        }
    }
    for (int j = 1; j <= nspring; j++) {                                                /* spring cuts at the full depth */
        double ys = root + acc * tt, x = acc + z0 + (inf < 0.0 ? off : 0), clr = CLR(acc * tt);
        for (int s = 0; s < starts; s++) {
            add(&A, x * sx, clr * sy, 3);
            add(&A, x * sx, ys * sy, 0);
            add(&A, z1 * sx, rend * sy, 1);
            if (1 < starts) {
                double ac = acc; if (s + 1 != starts) ac = (((s + 1) * lead) / starts) * sgn + acc;
                x = z0 + ac + (inf < 0.0 ? off : 0); ys = root + tt * ac; clr = CLR(tt * ac);
            }
            add(&A, z1 * sx, clr * sy, 2);
        }
    }
    if (n >= 1 && starts > 0) add(&A, e8z, e8x, 3);
#undef CLR
    if (A.bad) { free(A.p); return 0; }
    for (int i = 0; i < A.n; i++) if (!isfinite(A.p[i].z) || !isfinite(A.p[i].x)) { free(A.p); return 0; }
    *out = A.p; return A.n;
}
