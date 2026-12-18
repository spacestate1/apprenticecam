/* cam2d_area.c - 2D High Speed Area Mill, Area Clearance mode (record 0x1567 = 0 -> McHmm "Area Clearance Passes"
 * plan 0x1435). Included by cam2d.c. Spec: ../formats/area_mill.md 11.
 *
 * What is decoded (McHmm.dll, area_mill.c): the passes - positions between MinOffset and MaxOffset on the medial axis,
 * each pass the offset of the tool region (area_mill_passes); the profile-ramp entry parameters (n steps, drop per step,
 * scan forward, the fragment chosen by MinProfileRampDiameter).
 * The pass order (FragOrderer, am_order, formats/area_mill.md 11.15) and the first pass's start (11.14): DECODED.
 * What is MEASURED (buckle-v10 op 2 NCI, formats/area_mill.md 11.5): loops counter-clockwise for climb; the ramp starts 0.1 above the top
 * and ends on the ramp loop at the point nearest the first pass (further depth levels are decoded shifted copies, see gen_area_hmm). Links between passes:
 * DECODED (formats/area_mill.md 11.12, am_profile_link / am_enter_at below): the entry point advanced by ProfileLinkAdvanceRound, McHmm's profile link (arc - line - arc)
 * or a retract with a ramp re-entry; the cases whose code is not decoded keep the SAFE neutral link (a straight feed at the level only where
 * it stays in the tool-centre region, else a retract to the feed plane). Core Roughing (0x1567 = 1) is refused (cam2d_dyn.c gen_dynamic). */

static double am_loop_len(const CPath *c) {
    double L = 0;
    for (int i = 0; i < c->n; i++) { int j = (i + 1) % c->n; L += hypot(c->xy[2 * j] - c->xy[2 * i], c->xy[2 * j + 1] - c->xy[2 * i + 1]); }
    return L;
}

/* profile ramp onto loop c (already started at its end point E = c[0]): FUN_1801a9740 (decomp/hmm_linker.c
 * l.16624-16979): n = int((z0 - z) / ProfileRampDropPerStep + 1), at least 1; FUN_180174910 (decomp/hmm ramp1)
 * places the n positions ProfileRampScanForward apart along the fragment before its start. Defaults (FUN_180037920,
 * decomp/hmm_link: ProfileRampScanForward = 1.1 x ToolShaftRadius, ProfileRampDropPerStep = ScanForward x
 * tan(MaxRampAngle)); measured on buckle-v10 op 2: ScanForward 3.3 for D 6, drop 4.6 / 27 per 3.3 mm step.
 * The positions and Z (formats/area_mill.md 11.48): FUN_18027a130 -> FUN_18027e400 (decomp/hmm_meas.c l.1175): each position is the first place,
 * walking back along the fragment from the one before, whose STRAIGHT distance (XY) from it is ScanForward (the first entity crossing the
 * circle, the earlier of its two crossings). FUN_1801753f0 (decomp/hmm_ramp1.c l.3433) + FUN_180174ff0 (Ghidra dump): position k of n is at
 * z0 + (z - z0) k / n, and an entity end p between positions A and B at the lerp of their Z by min(1, |p - A| / |B - A|) - so the path is
 * flat where the pass runs further than ScanForward from A. DLL-checked on buckle-v10's model (RampHeightOffset 4.5: every entity end). */
static void am_ramp_x(MB *b, const CPath *c, double z0, double z, double R, double ramp_deg, double feed, int across) {
    double scan = 1.1 * R, drop = scan * tan(ramp_deg * M_PI / 180);
    int n = drop > 1e-9 ? (int)((z0 - z) / drop + 1.0) : 1; if (n < 1) n = 1;
    double per = am_loop_len(c), far = 0;
    for (int i = 0; i < c->n; i++) for (int j = i + 1; j < c->n; j++) far = fmax(far, hypot(c->xy[2 * i] - c->xy[2 * j], c->xy[2 * i + 1] - c->xy[2 * j + 1]));
    if (per < 1e-9 || far < 1e-9) { mv(b, 0, c->xy[0], c->xy[1], z, feed); return; }
    /* walked backwards from c[0]: the points met, in that order; step[] = the position's number (0 = c[0]) or -1 for a vertex */
    typedef struct { double x, y; int pos; } RP;
    int cap = 256, m = 0; RP *q = malloc(sizeof(RP) * (size_t)cap);
    double ax = c->xy[0], ay = c->xy[1], px = ax, py = ay;   /* the last position, the walker */
    q[m++] = (RP){ ax, ay, 0 };
    int v = c->n - 1, done = 0, dry = 0;                     /* the vertex walked to, the positions placed, the edges since the last one */
    while (done < n) {
        double ex = c->xy[2 * v], ey = c->xy[2 * v + 1], dx = ex - px, dy = ey - py, fx = px - ax, fy = py - ay;
        double A = dx * dx + dy * dy, B = fx * dx + fy * dy, C = fx * fx + fy * fy - scan * scan, t = 2;
        if (A > 0 && B * B - A * C >= 0) {
            double s = sqrt(B * B - A * C), t1 = (-B - s) / A, t2 = (-B + s) / A;
            t = t1 >= 0 && t1 <= 1 ? t1 : t2 >= 0 && t2 <= 1 ? t2 : 2;
        }
        if (m + 2 > cap) q = realloc(q, sizeof(RP) * (size_t)(cap *= 2));
        if (t <= 1) {
            double x = px + t * dx, y = py + t * dy;
            if (hypot(x - ex, y - ey) < 1e-5) { x = ex; y = ey; v = (v + c->n - 1) % c->n; }   /* (FUN_18027e400: within 1e-5 of an end = the end) */
            q[m++] = (RP){ x, y, ++done }; ax = px = x; ay = py = y; dry = 0;
        } else {
            q[m++] = (RP){ ex, ey, -1 }; px = ex; py = ey; v = (v + c->n - 1) % c->n;
            if (++dry > c->n + 1) {                          /* (a whole lap inside the circle: FUN_18027e400 returns the fragment's end) the lap's seam */
                q[m - 1].pos = ++done; ax = px; ay = py; dry = 0; }
        }
    }
    if (across) mv(b, 1, q[m - 1].x, q[m - 1].y, NAN, 0);    /* (a re-entry: across at the feed plane to above the ramp start) */
    double Ax = q[m - 1].x, Ay = q[m - 1].y, zA = z0, zB = z0, D = 0;
    for (int i = m - 1; i >= 0; i--) {
        if (q[i].pos >= 0) {                                 /* position k = n - pos of n; the next one = the interval's end */
            int k = n - q[i].pos, j = i - 1; while (j > 0 && q[j].pos < 0) j--;
            Ax = q[i].x; Ay = q[i].y; zA = z0 + (z - z0) * k / n; mv(b, 0, Ax, Ay, i ? zA : z, feed);
            if (i) { zB = z0 + (z - z0) * (k + 1) / n; D = hypot(q[j].x - Ax, q[j].y - Ay); }
        } else mv(b, 0, q[i].x, q[i].y, zA + (zB - zA) * (D > 0 ? fmin(1, hypot(q[i].x - Ax, q[i].y - Ay) / D) : 1), feed);
    }
    free(q);
}
static void am_ramp(MB *b, const CPath *c, double z0, double z, double R, double ramp_deg, double feed) { am_ramp_x(b, c, z0, z, R, ramp_deg, feed, 0); }

/* ---- the profile ramp on a closed fragment of lines and arcs, as McHmm places it (formats/area_mill.md 11.117). hr = decomp/hmm_ramp1.c, hm = decomp/hmm_meas.c; the arc helpers
   were decompiled for this with tools/ghidra_scripts/DecompAt.java (FUN_180051ab0 / 180051e00 / 180052110 / 180051d20 / 18027d740 / 1802804e0) and the root choice read in the disassembly
   (18027e677-18027e6ad).
   - FUN_180174910 (hr l.1-324) on a closed fragment (+0x78 set: bVar21 false): it starts at the fragment's end position and steps with the step's sign flipped, i.e. walks the
     fragment backwards; each step FUN_18027a130 -> FUN_18027f4e0 (an iterator from the position to the fragment's start) -> FUN_18027e400 (hm l.1175-1391): the first piece, from
     the position on, with a point at straight XY distance ScanForward from the centre (the last station): a line by FUN_180059310's roots (t- first, else t+, in [0, 1]; a point
     within 1e-5 of the piece's start or end is that end); an arc (flags & 6 == 6) when the circles meet (|c - C| <= r + s and max(r, s) <= |c - C| + min(r, s)) by
     FUN_180051ab0's two parameters (min, max - each by FUN_180052110 = angle from the start in the walking sense / sweep, the nearer of a and a + 2 pi to [0, sweep]) taking the
     LARGER when it is in [0, 1], else the smaller (dis 18027e67c-18027e6ad), the point FUN_180051e00 (the start turned by sweep x t). None: the iterator's end (the fragment's
     start), param_6 = 1.
   - That end reached: the first time since the last station (iVar20 == local_154) a station is used up and, the fragment closed, FUN_18027a6a0 -> FUN_18027d740 gives the piece end
     FARTHEST from it (strictly greater, pieces in fragment order, the first piece's start too), pushed with the count n - iVar20 and made the centre; then the end position is pushed
     with that count and the walk goes on from the fragment's end position (FUN_18027b050) with local_154 = iVar20 (the centre unchanged when no station was used up). Else a
     station: iVar20 + 1, pushed (unless equal to the last), the next centre. Until iVar20 = n; the list reversed: F_0 (count 0) ... F_m (count n).
   - The descent FUN_1801753f0 (hr l.3433-3690, the branch with frag +0xb9 set - the n6 path's Z, area_mill.md 11.117): z(count c) = (1 - c / n) top + (c / n) z; where F_i+1 and
     F_i+2 have equal counts the two pieces F_i -> F_i+1 -> F_i+2 share one drop, F_i+1's Z at t = |F_i+1 - F_i| / |F_i+2 - F_i| (d1 / (d1 + d2) when that is 0); FUN_180174ff0 puts
     each piece end v between A and B at z_A + (z_B - z_A) min(1, |v - A| / |B - A|) (XY); a span with |B - A| = 0 is not written.
   c: the fragment, c[0] = its start = its end (the entry); ai[v] (may be NULL): the arc (centre arcc[2 ai], op units) the span v -> v + 1 lies on, -1 a line; our arcs are chorded,
   their chord points are not piece ends. Not covered: an open fragment (the bounce of bVar21), FUN_18027d740's call FUN_18027e040 (not read; its result is not used there). */
typedef struct { double cx, cy, r, sx, sy, ex, ey; int cw; } HmArc;   /* FUN_180051ab0's arc: centre, radius, start, end, the direction byte (0 = counter-clockwise) */
static double hm_arc_sweep(const HmArc *a) {   /* FUN_180051d20 */
    double d4 = a->sx - a->cx, d2 = a->sy - a->cy;
    if (!a->cw) d2 = -d2; else d4 = -d4;
    double s = atan2((a->ey - a->cy) * d4 + (a->ex - a->cx) * d2, (a->ey - a->cy) * (a->sy - a->cy) + (a->ex - a->cx) * (a->sx - a->cx));
    if (s < 0.0) s += 2.0 * M_PI;   /* DAT_1809bf198 = 2 pi: in .data's uninitialised tail (no file value); read at run time under peloader (HMM_PEEK, area_mill.md 11.119):
                                      0x401921fb54442d18 = 2.0 * M_PI exactly, after DllMain and after the n6 run */
    if (2.0 * M_PI <= s) s -= 2.0 * M_PI;
    return s;
}
static double hm_arc_param(const HmArc *a, double px, double py) {   /* FUN_180052110 */
    double d1 = a->sy - a->cy, d4 = a->sx - a->cx;
    if (!a->cw) d1 = -d1; else d4 = -d4;
    double sw = hm_arc_sweep(a);
    double th = atan2((py - a->cy) * d4 + (px - a->cx) * d1, (a->sy - a->cy) * (py - a->cy) + (a->sx - a->cx) * (px - a->cx));
    double t2 = 2.0 * M_PI + th, e2 = 0.0 <= t2 ? (t2 <= sw ? 0.0 : t2 - sw) : -t2, e1 = 0.0 <= th ? (th <= sw ? 0.0 : th - sw) : -th;
    if (e2 < e1) th = t2;
    if (sw != 0.0) return th / sw;
    return 0.0 < th ? 2.0 : th < 0.0 ? -1.0 : 0.5;
}
static void hm_arc_point(const HmArc *a, double t, double *x, double *y) {   /* FUN_180051e00 */
    double d5 = a->sy - a->cy, d8 = a->sx - a->cx;
    if (!a->cw) d5 = -d5; else d8 = -d8;
    double sw = hm_arc_sweep(a), sn = sin(sw * t), cs = cos(sw * t);
    *x = (a->sx - a->cx) * cs + d5 * sn + a->cx; *y = (a->sy - a->cy) * cs + d8 * sn + a->cy;
}
static void hm_arc_circle(const HmArc *a, double Cx, double Cy, double s, double *t) {   /* FUN_180051ab0: t[0] <= t[1], -1 / -1 when the circles do not meet */
    double dx = Cx - a->cx, dy = Cy - a->cy;
    t[0] = t[1] = -1.0;
    if (dx * dx + dy * dy == 0.0) return;
    double r = a->r, q = ((r * r - s * s) / (dy * dy + dx * dx) + 1.0) * 0.5, h = (r * r) / (dy * dy + dx * dx) - q * q;
    if (h < 0.0) return;
    h = sqrt(h);
    double t1 = hm_arc_param(a, -dy * h + a->cx + dx * q, dx * h + a->cy + dy * q), t2 = hm_arc_param(a, (a->cx + dx * q) - -dy * h, (a->cy + dy * q) - dx * h);
    t[0] = t1 <= t2 ? t1 : t2; t[1] = t2 <= t1 ? t1 : t2;
}
static double hm_arc_meas(const HmArc *a, double px, double py) {   /* FUN_1800523d0 (Ghidra DecompAt, area_mill.md 11.120) for a point on the circle: a monotone measure along the arc */
    double ux = px - a->cx, uy = py - a->cy, dl = hypot(ux, uy);
    if (dl != 0.0) { ux /= dl; uy /= dl; }   /* (dl - r >= 1e-6: FUN_180052600, not read - not reached, the points are on the circle) */
    double d10 = a->ey - a->sy, d5 = a->ex - a->sx;
    if (!a->cw) d5 = -d5; else d10 = -d10;
    double L = hypot(d10, d5); if (L == 0.0) L = 1.0;
    d10 /= L; double d4 = d5 / L, wx, wy;
    if (!a->cw) { wx = -d4; wy = d10; } else { wx = d4; wy = -d10; }
    double r = uy * wy + ux * wx;
    if (d4 * uy + d10 * ux <= 0.0) return 0.0 < r ? (r <= 1.0 ? 1.0 : r) : (-1.0 <= r ? -1.0 : r);
    return r;
}
/* FUN_18027de50 (Ghidra DecompAt, area_mill.md 11.120): the point of the arc farthest from (qx, qy) - the circle's far point C + r (C - Q) / |C - Q| when its parameter (FUN_180052110)
   is in [0, 1], snapped to the start / end within (m(end) - m(start)) / |end - start| x 0.0003 of FUN_1800523d0's measure; else the farther end (the end unless the start is strictly farther) */
static void hm_arc_far(const HmArc *a, double qx, double qy, double *x, double *y) {
    double k = a->r / hypot(qx - a->cx, qy - a->cy), fx = a->cx * (k + 1.0) - qx * k, fy = a->cy * (k + 1.0) - qy * k, t = hm_arc_param(a, fx, fy);
    if (t < 0.0 || 1.0 < t) {
        if ((a->ey - qy) * (a->ey - qy) + (a->ex - qx) * (a->ex - qx) < (a->sy - qy) * (a->sy - qy) + (a->sx - qx) * (a->sx - qx)) { *x = a->sx; *y = a->sy; } else { *x = a->ex; *y = a->ey; }
        return;
    }
    double m = hm_arc_meas(a, fx, fy), me = hm_arc_meas(a, a->ex, a->ey), ms = hm_arc_meas(a, a->sx, a->sy);
    double tol = (me - ms) / hypot(a->ey - a->sy, a->ex - a->sx) * 0.0003;
    if (m < ms + tol) { fx = a->sx; fy = a->sy; }
    if (me - tol < m) { fx = a->ex; fy = a->ey; }
    *x = fx; *y = fy;
}
typedef struct { int k; double x, y, g; int cnt; } HmPos;   /* a position: piece k, the point, g = vertex index + fraction along c (for the writer), the station's count */
static void am_ramp_frag_x(MB *b, const CPath *c, const int *ai, const double *arcc, double z0, double z, double R, double ramp_deg, double feed, int across) {
    int n = c->n;
    double scan = 1.1 * R, drop = scan * tan(ramp_deg * M_PI / 180);
    int nst = drop > 1e-9 ? (int)((z0 - z) / drop + 1.0) : 1; if (nst < 1) nst = 1;
    if (n < 3 || am_loop_len(c) < 1e-9) { mv(b, 0, c->xy[0], c->xy[1], z, feed); return; }
    #define CX(v) c->xy[2 * ((v) % n)]
    #define CY(v) c->xy[2 * ((v) % n) + 1]
    /* the pieces in fragment order: a line per span, an arc per run of spans on one arc (the record's entities) */
    int *ps = malloc(sizeof(int) * (size_t)(n + 1)), *pa = malloc(sizeof(int) * (size_t)(n + 1)), np = 0;
    for (int v = 0; v < n; ) { int a = ai ? ai[v] : -1, w = v + 1; if (a >= 0) while (w < n && ai[w] == a) w++; ps[np] = v; pa[np] = a; np++; v = w; }
    ps[np] = n;
    char *ccw = malloc((size_t)np + 1);
    for (int k = 0; k < np; k++) { ccw[k] = 0; if (pa[k] >= 0) { double ox = arcc[2 * pa[k]], oy = arcc[2 * pa[k] + 1]; int v = ps[k];
        ccw[k] = (CX(v) - ox) * (CY(v + 1) - oy) - (CY(v) - oy) * (CX(v + 1) - ox) > 0; } }
    /* g of a point on piece k: the nearest of its spans + the fraction along it */
    #define GOF(K, X, Y, G) do { double bd_ = 1e300; for (int j_ = ps[K]; j_ < ps[(K) + 1]; j_++) { double ax_ = CX(j_), ay_ = CY(j_), ex_ = CX(j_ + 1) - ax_, ey_ = CY(j_ + 1) - ay_, l_ = ex_ * ex_ + ey_ * ey_; \
        double f_ = l_ > 0 ? (((X) - ax_) * ex_ + ((Y) - ay_) * ey_) / l_ : 0; f_ = f_ < 0 ? 0 : f_ > 1 ? 1 : f_; double d_ = hypot(ax_ + f_ * ex_ - (X), ay_ + f_ * ey_ - (Y)); \
        if (d_ < bd_) { bd_ = d_; (G) = j_ + f_; } } } while (0)
    int cap = 64, m = 0; HmPos *L = malloc(sizeof(HmPos) * (size_t)cap);
    #define PUSH(P) do { if (m && L[m - 1].x == (P).x && L[m - 1].y == (P).y && L[m - 1].g == (P).g) break; if (m == cap) L = realloc(L, sizeof(HmPos) * (size_t)(cap *= 2)); L[m++] = (P); } while (0)
    HmPos pend = { np - 1, CX(0), CY(0), (double)n, nst }, pstart = { 0, CX(0), CY(0), 0.0, 0 };
    HmPos cur = pend; double Cx = cur.x, Cy = cur.y; int used = 0, last = 0, guard = 0;
    PUSH(pend);
    while (used < nst && guard++ < 4 * nst + 16) {
        HmPos r = pstart; int found = 0;
        for (int k = cur.k; k >= 0 && !found; k--) {           /* FUN_18027e400 over the pieces from cur back to the fragment's start */
            double Sx = k == cur.k ? cur.x : CX(ps[k + 1]), Sy = k == cur.k ? cur.y : CY(ps[k + 1]), Ex = CX(ps[k]), Ey = CY(ps[k]);
            if (Sx == Ex && Sy == Ey) continue;
            if (pa[k] < 0) {
                double dx = Ex - Sx, dy = Ey - Sy, fx = Sx - Cx, fy = Sy - Cy, A = dx * dx + dy * dy, B = fx * dx + fy * dy, C = fx * fx + fy * fy - scan * scan;
                if (!(A > 0) || B * B - A * C < 0) continue;
                double sq = sqrt(B * B - A * C), t1 = (-B - sq) / A, t2 = (-B + sq) / A, t;
                if (t1 >= 0 && t1 <= 1) t = t1; else if (t2 >= 0 && t2 <= 1) t = t2; else continue;
                double x = Sx + t * dx, y = Sy + t * dy;
                if ((x - Sx) * (x - Sx) + (y - Sy) * (y - Sy) < 1e-10) { x = Sx; y = Sy; } else if ((x - Ex) * (x - Ex) + (y - Ey) * (y - Ey) < 1e-10) { x = Ex; y = Ey; }
                r = (HmPos){ k, x, y, 0, 0 }; found = 1;
            } else {
                double ox = arcc[2 * pa[k]], oy = arcc[2 * pa[k] + 1], Rk = hypot(CX(ps[k]) - ox, CY(ps[k]) - oy), dc = hypot(ox - Cx, oy - Cy);
                if (!(dc <= Rk + scan) || !(fmax(Rk, scan) <= dc + fmin(Rk, scan))) continue;
                HmArc a = { ox, oy, hypot(Sx - ox, Sy - oy), Sx, Sy, Ex, Ey, ccw[k] };   /* walked backwards: the direction byte = forward counter-clockwise (FUN_180280ce0's xor) */
                double t[2]; hm_arc_circle(&a, Cx, Cy, scan, t);
                double tt;
                if (t[1] >= 0.0 && t[1] <= 1.0) tt = t[1]; else if (t[0] >= 0.0 && t[0] <= 1.0) tt = t[0]; else continue;
                double x, y; hm_arc_point(&a, tt, &x, &y);
                r = (HmPos){ k, x, y, 0, 0 }; found = 1;
            }
        }
        if (found) {
            GOF(r.k, r.x, r.y, r.g);
            used++; r.cnt = nst - used; PUSH(r); Cx = r.x; Cy = r.y; cur = r;
        } else {                                                /* the fragment's start reached */
            if (used == last) {
                used++;
                /* FUN_18027d740 (g3 l.1-75): per piece in fragment order FUN_18027e040 (Ghidra DecompAt, area_mill.md 11.120) - an arc: its point farthest from it (hm_arc_far,
                   FUN_18027de50), a line: its farther end (FUN_18027e370) -, then the piece's end, then (the first piece) its start; each kept when strictly farther.
                   MCAM_AR_FARENDS=1: testing, the piece ends only (the old reading) */
                int bk = 0, bv = ps[1], bin = 0; double bd = -1, bx = 0, by = 0, fa = getenv("MCAM_AR_FARENDS") == NULL;
                for (int k = 0; k < np; k++) { int v = ps[k + 1]; double d;
                    if (fa) { double cx_, cy_;
                        if (pa[k] >= 0) { double ox = arcc[2 * pa[k]], oy = arcc[2 * pa[k] + 1]; HmArc a = { ox, oy, hypot(CX(ps[k]) - ox, CY(ps[k]) - oy), CX(ps[k]), CY(ps[k]), CX(v), CY(v), !ccw[k] }; hm_arc_far(&a, r.x, r.y, &cx_, &cy_); }
                        else if ((CX(v) - r.x) * (CX(v) - r.x) + (CY(v) - r.y) * (CY(v) - r.y) < (CX(ps[k]) - r.x) * (CX(ps[k]) - r.x) + (CY(ps[k]) - r.y) * (CY(ps[k]) - r.y)) { cx_ = CX(ps[k]); cy_ = CY(ps[k]); }
                        else { cx_ = CX(v); cy_ = CY(v); }
                        d = (cx_ - r.x) * (cx_ - r.x) + (cy_ - r.y) * (cy_ - r.y); if (bd == -1 || bd < d) { bd = d; bk = k; bin = 1; bx = cx_; by = cy_; } }
                    d = (CX(v) - r.x) * (CX(v) - r.x) + (CY(v) - r.y) * (CY(v) - r.y); if (bd == -1 || bd < d) { bd = d; bk = k; bv = v; bin = 0; }
                    if (!k) { d = (CX(0) - r.x) * (CX(0) - r.x) + (CY(0) - r.y) * (CY(0) - r.y); if (bd < d) { bd = d; bk = 0; bv = 0; bin = 0; } } }
                HmPos X = { bk, CX(bv), CY(bv), (double)bv, nst - used }; if (bv == 0) X.g = 0;
                if (bin) { X.x = bx; X.y = by; GOF(bk, bx, by, X.g); if (bx == CX(ps[bk + 1]) && by == CY(ps[bk + 1])) X.g = ps[bk + 1] % n; }
                PUSH(X); Cx = X.x; Cy = X.y;
            }
            r.cnt = nst - used; PUSH(r);
            cur = pend; last = used;
        }
    }
    /* the writer: F_0 (count 0) at the top ... F_m = the entry at z */
    for (int i = 0, j = m - 1; i < j; i++, j--) { HmPos t_ = L[i]; L[i] = L[j]; L[j] = t_; }
    if (getenv("MCAM_AR_RAMPDBG")) { fprintf(stderr, "rampfrag pieces:"); for (int k = 0; k < np; k++) fprintf(stderr, " [%d %.6f %.6f a%d]", ps[k], CX(ps[k]), CY(ps[k]), pa[k]); fprintf(stderr, "\n"); }   /* testing */
    if (getenv("MCAM_AR_RAMPDBG")) { fprintf(stderr, "rampfrag n %d pieces %d stations %d:", nst, np, m); for (int i = 0; i < m; i++) fprintf(stderr, " (%.6f %.6f c%d g%.3f)", L[i].x, L[i].y, L[i].cnt, L[i].g); fprintf(stderr, "\n"); }   /* testing */
    #define ZC(cn) ((1.0 - (double)(cn) / nst) * z0 + ((double)(cn) / nst) * z)
    if (across) mv(b, 1, L[0].x, L[0].y, NAN, 0);   /* (a re-entry: across at the feed plane to above the ramp start, as am_ramp_x) */
    mv(b, 0, L[0].x, L[0].y, z0, feed);
    #define SEG(A, B, ZA, ZB) do { double D_ = hypot((B).x - (A).x, (B).y - (A).y); if (D_ > 0) { double g0_ = (A).g, g1_ = (B).g; if (g1_ <= g0_) g1_ += n; \
        for (int v_ = (int)floor(g0_) + 1; v_ < g1_; v_++) { double vx_ = CX(v_), vy_ = CY(v_), f_ = hypot(vx_ - (A).x, vy_ - (A).y) / D_; if (f_ > 1) f_ = 1; mv(b, 0, vx_, vy_, (ZA) + ((ZB) - (ZA)) * f_, feed); } \
        mv(b, 0, (B).x, (B).y, ZB, feed); } } while (0)
    for (int i = 0; i < m - 1; ) {
        if (i + 2 < m && L[i + 1].cnt == L[i + 2].cnt) {
            double d1 = hypot(L[i + 1].x - L[i].x, L[i + 1].y - L[i].y), d2 = hypot(L[i + 2].x - L[i + 1].x, L[i + 2].y - L[i + 1].y), d02 = hypot(L[i + 2].x - L[i].x, L[i + 2].y - L[i].y);
            double t = d02 > 0.0 ? d1 / d02 : d1 / (d2 + d1); if (!(0.0 <= t)) t = 0.0; else if (1.0 < t) t = 1.0;
            double za = ZC(L[i].cnt), zc = ZC(L[i + 2].cnt), zm = za != zc ? (1.0 - t) * za + t * zc : za;
            SEG(L[i], L[i + 1], za, zm); SEG(L[i + 1], L[i + 2], zm, zc);
            i += 2;
        } else { SEG(L[i], L[i + 1], ZC(L[i].cnt), ZC(L[i + 1].cnt)); i++; }
    }
    #undef SEG
    #undef ZC
    #undef PUSH
    #undef GOF
    #undef CX
    #undef CY
    free(L); free(ps); free(pa); free(ccw);
}
static void am_ramp_frag(MB *b, const CPath *c, const int *ai, const double *arcc, double z0, double z, double R, double ramp_deg, double feed) { am_ramp_frag_x(b, c, ai, arcc, z0, z, R, ramp_deg, feed, 0); }
/* the 2D Area Clearance ramps (gen_area_hmm): the same McHmm function places them - FUN_1801a9740 (first pass, hk l.16783-16795) and FUN_1801ab9a0 (re-entry) both reach
   FUN_180174910 (area_mill.md 11.48 / 11.117) - so am_ramp_frag's rule; the 2D passes carry no arcs (area_mill_passes_loops: chorded loops), so every span is a line piece
   (ai NULL): on a loop larger than ScanForward this is am_ramp_x's walk; on a smaller one the farthest-piece-end jump replaces am_ramp_x's seam station.
   MCAM_AM_RAMPX=1: testing, am_ramp_x (the old rule) */
static void am_ramp2d(MB *b, const CPath *c, double z0, double z, double R, double ramp_deg, double feed, int across) {
    if (getenv("MCAM_AM_RAMPX")) am_ramp_x(b, c, z0, z, R, ramp_deg, feed, across);
    else am_ramp_frag_x(b, c, NULL, NULL, z0, z, R, ramp_deg, feed, across);
}

/* ===================================================================================================================== the links
 * McHmm's general linker (EvaGeneralLinkerPlan, decomp/hmm_linker.c = hk, decomp/hmm_link.c = hl) for the Area Clearance passes (source
 * plan 0x1435 -> linker kind +0x1058 = 2, FUN_1803ab250 hl l.12905-12960); formats/area_mill.md 11.12.
 * - Entry point (FUN_1801c05c0 hk l.33405-33433): a closed pass is entered at the point nearest the previous end (FUN_18027a590) moved on
 *   along the pass by ProfileLinkAdvanceRound (linker +0x11d8, read for kinds 2-4 and 7 only; FUN_180279f90), the loop re-split there
 *   (FUN_180281580). Default (CAreaClearanceLinkingPlan registration FUN_1803b6390, hl l.16721-16726): 3.0 x ProfileLinkRadius; the 2D macro
 *   does not write it.
 * - ProfileLinkRadius (+0x11d0): the macro's value (area_mill.c, mckernel FUN_18006af68) when written, else the plan default
 *   max(0.5, 0.25 x MinOffset) mm (hl l.16700-16718: "max(0.5, (0.25 * EvaluateR(MachiningPasses, MinOffset)))").
 * - The link kind for two Area Clearance passes (type 0x13f9, hk l.33717-33722): 4 (stay down) when both belong to the same CTessToolpath
 *   (frag +0x70) and both toolpaths are flat (FUN_180283e60: +0x70 set, +0x78 = +0x80 = 0), else 5 (retract and ramp in). Kind 4 ->
 *   FUN_1801a9e50 -> FUN_1801aa2a0 (hk l.17168): FUN_1801adee0 (hk l.19820): end = start: nothing; XY distance > LinkMaxStayOnSurface
 *   (+0x1118): fails; else FUN_1801acc30 (am_profile_link). When it fails: FUN_1801ae2d0 (the profile link between the two loops' closest
 *   points, hk l.20025) and FUN_1801ae890 (via a third fragment) - NOT DECODED -, then the retract (kind 2, FUN_1801a1d70) or, with
 *   EnableZProfileRamp (+0x124a, param 0x1eb9), the ramp re-entry FUN_1801ab9a0 (hk l.17480-17500; helix first when ProfileRampStyle is 0).
 * Which passes share a CTessToolpath (FUN_1803ffdb0 -> FUN_18026fb30) is NOT DECODED: the port treats every pass of the op as one toolpath
 * (the DLL oracle's models: every link with XY distance <= LinkMaxStayOnSurface was a profile link). */

/* FUN_180055790 (Ghidra dump 2026-12-10): the line tangent to circle 1 (c1, r1, turning cw when d1) leaving it and to circle 2 (c2, r2, cw
   when d2) arriving: r2' = -r2 when d1 != d2; cos = (r1 - r2') / |c2 - c1| (|cos| > 1: none); the unit normal n = u cos + s sin (uy, -ux)
   with s = -1 for d1, u = (c2 - c1) / |c2 - c1|; T1 = c1 + r1 n, T2 = c2 + r2' n. */
static int am_tan2(double c1x, double c1y, double r1, int d1, double c2x, double c2y, double r2, int d2, double t1[2], double t2[2]) {
    if (r1 == 0 && r2 == 0) { t1[0] = c1x; t1[1] = c1y; t2[0] = c2x; t2[1] = c2y; return 1; }
    double dx = c2x - c1x, dy = c2y - c1y, L = sqrt(dx * dx + dy * dy);
    if (L == 0) return 0;
    double r2s = d1 != d2 ? -r2 : r2, il = 1 / L, c = (r1 - r2s) * il;
    if (c < -1 || c > 1) return 0;
    double sn = sqrt(1 - c * c) * (d1 ? -1 : 1) * il;
    double nx = sn * dy + dx * il * c, ny = -dx * sn + dy * il * c;
    t1[0] = c1x + nx * r1; t1[1] = c1y + ny * r1; t2[0] = c2x + nx * r2s; t2[1] = c2y + ny * r2s;
    return 1;
}
/* the sweep (0 .. 2 pi) from a to b around c, cw or ccw */
static double am_sweep(double ax, double ay, double bx, double by, double cx, double cy, int cw) {
    if (hypot(bx - ax, by - ay) < 1e-9) return 0;
    double s = atan2(by - cy, bx - cx) - atan2(ay - cy, ax - cx);
    if (cw) s = -s;
    while (s < 0) s += 2 * M_PI;
    while (s >= 2 * M_PI) s -= 2 * M_PI;
    return s;
}
/* a point of the link inside the tool-centre region T: inside, or within e of its boundary (our reading of FUN_1801ac680's intersection
   test with tolerance e and MeasureInterior2D >= -1.19e-6, hk l.18843-19066) */
static int am_in_T(const CPaths *T, double x, double y, double e) {
    if (in_region(T, x, y)) return 1;
    for (int k = 0; k < T->n; k++) if (path_dist(&T->p[k], x, y) <= e) return 1;
    return 0;
}
static int am_arc_in_T(const CPaths *T, double sx, double sy, double cx, double cy, double r, int cw, double sw, double e) {
    int ns = (int)ceil(fmax(sw * r / 0.05, sw / (5 * M_PI / 180))); if (ns < 1) ns = 1;
    double a0 = atan2(sy - cy, sx - cx), dir = cw ? -1 : 1;
    for (int q = 1; q < ns; q++) { double an = a0 + dir * sw * q / ns; if (!am_in_T(T, cx + r * cos(an), cy + r * sin(an), e)) return 0; }
    return 1;
}
static int am_line_in_T(const CPaths *T, double x0, double y0, double x1, double y1, double e) {
    int k = (int)(hypot(x1 - x0, y1 - y0) / 0.05) + 2;
    for (int i = 0; i <= k; i++) { double t = (double)i / k; if (!am_in_T(T, x0 + (x1 - x0) * t, y0 + (y1 - y0) * t, e)) return 0; }
    return 1;
}
static void am_emit_arc(MB *b, double sx, double sy, double ex, double ey, double cx, double cy, double r, int cw, double sw, double z, double feed) {
    if (sw < 1e-12) return;
    int from = b->n, ns = (int)ceil(sw / (5 * M_PI / 180)); if (ns < 1) ns = 1;
    double a0 = atan2(sy - cy, sx - cx), dir = cw ? -1 : 1;
    for (int q = 1; q <= ns; q++) { double an = a0 + dir * sw * q / ns; mv(b, 0, cx + r * cos(an), cy + r * sin(an), z, feed); }
    b->m[b->n - 1].p.x = ex; b->m[b->n - 1].p.y = ey;
    mb_tag_arc(b, from, cx, cy, cw);
}

/* FUN_1801acc30 (hk l.19068-19818): the profile link from E (the previous pass's end, unit tangent te of the path arriving there,
   FUN_18027ad40 with param 0) to S (the next pass's start, tangent ts leaving it). Normals: n at E = (tey, -tex) turned towards S (hk
   l.19255-19262, b4 = it was), m at S = (tsy, -tsx) when it does not point away from E (b5, l.19264-19282), else -(tsy, -tsx).
   Tries i = 0 .. 15 (l.19310): the start circle k = i & 3 of radius rs = ProfileLinkRadius / (k & 2 ? 2 : 1), negated for k & 1, centre
   E + rs n; the end circle (changed when i & 3 == 0) re = ProfileLinkRadius / (i & 8 ? 2 : 1), negated for i & 4, centre S + re m; the arcs
   turn cw when b4 == (rs > 0) / b5 == (re > 0) (FUN_1801195f0's flag; the oracle's arc normals). The tangent line FUN_180055790
   (am_tan2); the path E - arc - line - arc - S (FUN_180118ee0 / FUN_1801195f0 / FUN_180121820) is taken when its length (FUN_18027c660)
   <= LinkMaxStayOnSurface and FUN_1801ac680 finds it inside the region (am_in_T, e = StepMachTolerance capped at 0.012 mm,
   DAT_18074b560); the first such one is emitted (tag 0x13d4). 1 = linked (moves added at z), 0 = none. */
static int am_profile_link(MB *b, const CPaths *T, double e, double Ex, double Ey, double tex, double tey, double Sx, double Sy,
                           double tsx, double tsy, double plr, double stay, double z, double feed) {
    double dx = Sx - Ex, dy = Sy - Ey;
    double nx = tey, ny = -tex; int b4 = nx * dx + ny * dy >= 0; if (!b4) { nx = -nx; ny = -ny; }
    double mx = tsy, my = -tsx; int b5 = mx * dx + my * dy <= 0; if (!b5) { mx = -mx; my = -my; }
    double rs[4] = { 0 }, csx[4] = { 0 }, csy[4] = { 0 }, re = 0, cex = 0, cey = 0; int fe = 0;
    for (int i = 0; i < 16; i++) {
        if ((i & 3) == 0) { re = plr / ((i & 8) ? 2 : 1) * ((i & 4) ? -1 : 1); cex = Sx + mx * re; cey = Sy + my * re; fe = b5 == (re > 0); }
        if (i < 4) { rs[i] = plr / ((i & 2) ? 2 : 1) * ((i & 1) ? -1 : 1); csx[i] = Ex + nx * rs[i]; csy[i] = Ey + ny * rs[i]; }
        int k = i & 3, fs = b4 == (rs[k] > 0);
        double ar = fabs(rs[k]), br = fabs(re), t1[2], t2[2];
        if (!am_tan2(csx[k], csy[k], ar, fs, cex, cey, br, fe, t1, t2)) continue;
        double s1 = am_sweep(Ex, Ey, t1[0], t1[1], csx[k], csy[k], fs), s2 = am_sweep(t2[0], t2[1], Sx, Sy, cex, cey, fe);
        double L = ar * s1 + hypot(t2[0] - t1[0], t2[1] - t1[1]) + br * s2;
        if (L > stay) continue;
        if (getenv("MCAM_AR_PLDBG")) {   /* testing: each piece's worst point outside T (its distance to T's boundary; 0 = inside) */
            double w[3] = { 0, 0, 0 };
            for (int pc = 0; pc < 3; pc++) for (int q = 0; q <= 200; q++) {
                double u = q / 200.0, x, y;
                if (pc == 1) { x = t1[0] + (t2[0] - t1[0]) * u; y = t1[1] + (t2[1] - t1[1]) * u; }
                else { double cx = pc ? cex : csx[k], cy = pc ? cey : csy[k], r = pc ? br : ar, sw = pc ? s2 : s1, ax = pc ? t2[0] : Ex, ay = pc ? t2[1] : Ey; int cw = pc ? fe : fs;
                       double an = atan2(ay - cy, ax - cx) + (cw ? -1 : 1) * sw * u; x = cx + r * cos(an); y = cy + r * sin(an); }
                if (!in_region(T, x, y)) { double d = 1e300; for (int kk = 0; kk < T->n; kk++) d = fmin(d, path_dist(&T->p[kk], x, y)); if (d > w[pc]) w[pc] = d; } }
            if (i == 0 && getenv("MCAM_AR_PLDBG")[0] == '2') for (int kk = 0; kk < T->n; kk++) for (int v = 0; v < T->p[kk].n; v++) { double x = T->p[kk].xy[2 * v], y = T->p[kk].xy[2 * v + 1];
                if (hypot(x - Sx, y - Sy) < 0.6 || hypot(x - Ex, y - Ey) < 0.3) fprintf(stderr, "pldbg T %d %d %.6f %.6f\n", kk, v, x, y); }
            fprintf(stderr, "pldbg E %.5f %.5f S %.5f %.5f i %d rs %.5f re %.5f L %.4f out %.5f %.5f %.5f t1 %.5f %.5f t2 %.5f %.5f\n", Ex, Ey, Sx, Sy, i, rs[k], re, L, w[0], w[1], w[2], t1[0], t1[1], t2[0], t2[1]);
        }
        if (!am_arc_in_T(T, Ex, Ey, csx[k], csy[k], ar, fs, s1, e) || !am_line_in_T(T, t1[0], t1[1], t2[0], t2[1], e) ||
            !am_arc_in_T(T, t2[0], t2[1], cex, cey, br, fe, s2, e)) continue;
        am_emit_arc(b, Ex, Ey, t1[0], t1[1], csx[k], csy[k], ar, fs, s1, z, feed);
        if (hypot(t2[0] - t1[0], t2[1] - t1[1]) > 1e-9) mv(b, 0, t2[0], t2[1], z, feed);
        am_emit_arc(b, t2[0], t2[1], Sx, Sy, cex, cey, br, fe, s2, z, feed);
        V3 l = lastp(b); if (hypot(l.x - Sx, l.y - Sy) > 1e-9) mv(b, 0, Sx, Sy, z, feed);
        return 1;
    }
    return 0;
}

/* the entry point of a closed pass (FUN_1801c05c0 hk l.33405-33433, formats/area_mill.md 11.19): FUN_18027a590 = the point nearest (x, y) (the
   previous fragment's end +0xb0 / +0x88 = its entry point), then FUN_180279f90 moves it on by adv (+0x11d8, kinds 2-4 / 7) with a frag
   iterator (FUN_18027f4e0 / FUN_18027ca10, Ghidra scratch ov3.c) that stops at the fragment's end (its loop +0x160 ends; the distance left
   is returned) - a closed fragment ends at its first vertex (P0, as the passes plan wrote it): an advance past P0 enters at P0 (DLL-checked,
   trace of FUN_180279f90 on l6: 0.5764 left, entry = P0); FUN_180281580 re-splits the loop there. c's first vertex is P0 on entry. */
static void am_enter_at_ai(CPath *c, int **ai, double x, double y, double adv);
static void am_enter_at(CPath *c, double x, double y, double adv) { am_enter_at_ai(c, NULL, x, y, adv); }
static void am_enter_at_ai(CPath *c, int **ai, double x, double y, double adv) {   /* ai: the per-span tags (rotate_to_ai), may be NULL */
    double x0 = c->n ? c->xy[0] : 0, y0 = c->n ? c->xy[1] : 0;
    rotate_to_ai(c, ai, x, y);
    if (adv <= 0 || c->n < 2) return;
    double px = c->xy[0], py = c->xy[1];
    for (int k = 0; k < c->n; k++) {       /* walk on from the nearest point; vertex k + 1 (mod n) is P0 when k + 1 == n */
        int j = (k + 1) % c->n; double l = hypot(c->xy[2 * j] - c->xy[2 * k], c->xy[2 * j + 1] - c->xy[2 * k + 1]);
        int atp0 = fabs(c->xy[2 * j] - x0) < 1e-12 && fabs(c->xy[2 * j + 1] - y0) < 1e-12;
        if (l >= adv) { double t = l > 0 ? adv / l : 0; px = c->xy[2 * k] + (c->xy[2 * j] - c->xy[2 * k]) * t; py = c->xy[2 * k + 1] + (c->xy[2 * j + 1] - c->xy[2 * k + 1]) * t; break; }
        adv -= l; px = c->xy[2 * j]; py = c->xy[2 * j + 1];
        if (atp0) break;                    /* the fragment's end: the walk stops at P0 */
    }
    rotate_to_ai(c, ai, px, py);
}
/* split span k of c at (px, py) (a point of it; an end within 1e-6 is that end) and start the loop there (as rotate_to_ai, the point given) */
static void am_rotate_at(CPath *c, int **ai, int k, double px, double py) {
    int n = c->n, best = k, split = hypot(px - c->xy[2 * k], py - c->xy[2 * k + 1]) > 1e-6;
    if (split && hypot(px - c->xy[2 * ((k + 1) % n)], py - c->xy[2 * ((k + 1) % n) + 1]) <= 1e-6) { best = (k + 1) % n; split = 0; }
    double *t = malloc((size_t)(n + 1) * 2 * sizeof(double)); int m = 0;
    int *ta = ai && *ai ? malloc(sizeof(int) * (size_t)(n + 1)) : NULL;
    if (split) { t[0] = px; t[1] = py; if (ta) ta[0] = (*ai)[best]; m = 1; for (int i = 1; i <= n; i++) { int q = (best + i) % n; t[2 * m] = c->xy[2 * q]; t[2 * m + 1] = c->xy[2 * q + 1]; if (ta) ta[m] = (*ai)[q]; m++; } }
    else for (int i = 0; i < n; i++) { int q = (best + i) % n; t[2 * m] = c->xy[2 * q]; t[2 * m + 1] = c->xy[2 * q + 1]; if (ta) ta[m] = (*ai)[q]; m++; }
    free(c->xy); c->xy = t; c->n = m;
    if (ta) { free(*ai); *ai = ta; }
}
/* am_enter_at_ai on a pass whose spans carry their arcs (ai, centres arcc; gen_arearough's Voronoi passes): FUN_18027a590's nearest point and FUN_180279f90's advance on the
   fragment's own pieces - the nearest point on the arc (area_mill_span_near), the advance by arc length, the point on the arc - instead of on the chords. DLL-checked on
   area3d_ball_hsm b6 (area_mill.md 11.120): the pass at Z -4.975 entered from (48.4827, 7.5): nearest (47.20246, 6.74269), entry (47.68820, 5.74155) = mchmm.dll's;
   on the chords (47.2144, 6.7170) / (47.7120, 5.7265). MCAM_AR_CHORDENTRY=1: testing, the chords. */
static void am_enter_at_arc(CPath *c, int **ai, const double *arcc, double x, double y, double adv) {
    if (!ai || !*ai || !arcc || c->n < 2 || getenv("MCAM_AR_CHORDENTRY")) { am_enter_at_ai(c, ai, x, y, adv); return; }
    double x0 = c->xy[0], y0 = c->xy[1], bd = 1e300, bx = 0, by = 0; int bk = 0;
    for (int k = 0; k < c->n; k++) { double qx, qy; area_mill_span_near(c, k, *ai, arcc, x, y, &qx, &qy); double d = hypot(qx - x, qy - y); if (d < bd - 1e-12) { bd = d; bk = k; bx = qx; by = qy; } }
    am_rotate_at(c, ai, bk, bx, by);
    if (adv <= 0) return;
    double px = c->xy[0], py = c->xy[1]; int pk = 0;
    for (int k = 0; k < c->n; k++) {   /* vertex k + 1 (mod n) is P0 when it is the loop's first vertex as given */
        int j = (k + 1) % c->n, a = (*ai)[k]; double ax = c->xy[2 * k], ay = c->xy[2 * k + 1], ex = c->xy[2 * j], ey = c->xy[2 * j + 1], l, cx = 0, cy = 0, r = 0, sw = 0;
        if (a >= 0) { cx = arcc[2 * a]; cy = arcc[2 * a + 1]; r = hypot(ax - cx, ay - cy); sw = atan2((ax - cx) * (ey - cy) - (ay - cy) * (ex - cx), (ax - cx) * (ex - cx) + (ay - cy) * (ey - cy)); l = fabs(sw) * r; }
        else l = hypot(ex - ax, ey - ay);
        int atp0 = fabs(ex - x0) < 1e-12 && fabs(ey - y0) < 1e-12;
        if (l >= adv) { double t = l > 0 ? adv / l : 0; pk = k;
            if (a >= 0) { double an = atan2(ay - cy, ax - cx) + sw * t; px = cx + r * cos(an); py = cy + r * sin(an); }
            else { px = ax + (ex - ax) * t; py = ay + (ey - ay) * t; }
            break; }
        adv -= l; px = ex; py = ey; pk = j;
        if (atp0) break;
    }
    am_rotate_at(c, ai, pk, px, py);
}
/* the same-level overlap test of two fragments (FUN_1801c2940 -> FUN_1801c2300 hk l.34418 -> FUN_18027a8d0, formats/area_mill.md 11.18):
   with OrderingType 2 on a HorizontalArea toolpath FUN_1801c2300 passes FUN_18027a8d0 param_6 = (both frags' +0x98 +0xf set) - traced set on
   every pair of l1 / l4 (FUN_18027aaa0, the exact closest pair, never called), so the start / end test of hst_linker.md 19.1 (cam3d_finish.c
   rp_overlap): A = the fragment with fewer points (FUN_18027b290), false when the XY boxes are more than d apart (FUN_180062650); else from A's
   start, then A's end: q = B's point nearest to it, a = A's nearest to q, b = B's nearest to a (FUN_18027a7a0 / FUN_18027d4e0), true when
   |a - b|_XY <= d (LinkORMeasureInUV 0x1b14 true). A closed loop's points: its vertices and the first again (start = end). */
static void am_npt(const CPath *c, double qx, double qy, double *ox, double *oy) {
    double bd = -1; int n = c->n;
    for (int i = 0; i < n; i++) {
        const double *a = c->xy + 2 * i, *b = c->xy + 2 * ((i + 1) % n); double dx = b[0] - a[0], dy = b[1] - a[1], L = dx * dx + dy * dy;
        double t = L == 0 ? 0.5 : ((qx - a[0]) * dx + (qy - a[1]) * dy) / L;
        if (t > 0 && t < 1) { double fx = a[0] + t * dx, fy = a[1] + t * dy, d = (fx - qx) * (fx - qx) + (fy - qy) * (fy - qy);
            if (bd < 0 || d < bd) { bd = d; *ox = fx; *oy = fy; } }
        double d = (b[0] - qx) * (b[0] - qx) + (b[1] - qy) * (b[1] - qy); if (bd < 0 || d < bd) { bd = d; *ox = b[0]; *oy = b[1]; }
        if (i == 0) { d = (a[0] - qx) * (a[0] - qx) + (a[1] - qy) * (a[1] - qy); if (bd < 0 || d < bd) { bd = d; *ox = a[0]; *oy = a[1]; } }
    }
    if (bd < 0 && n) { *ox = c->xy[0]; *oy = c->xy[1]; }
}
static int am_overlap(const CPath *A, const CPath *B, double d) {
    if (A->n < 1 || B->n < 1) return 0;
    if (B->n < A->n) { const CPath *t = A; A = B; B = t; }
    double d2 = d * d; if (d2 == 0) return 0;
    double ba[4] = { 1e300, -1e300, 1e300, -1e300 }, bb[4] = { 1e300, -1e300, 1e300, -1e300 };
    for (int q = 0; q < A->n; q++) { ba[0] = fmin(ba[0], A->xy[2 * q]); ba[1] = fmax(ba[1], A->xy[2 * q]); ba[2] = fmin(ba[2], A->xy[2 * q + 1]); ba[3] = fmax(ba[3], A->xy[2 * q + 1]); }
    for (int q = 0; q < B->n; q++) { bb[0] = fmin(bb[0], B->xy[2 * q]); bb[1] = fmax(bb[1], B->xy[2 * q]); bb[2] = fmin(bb[2], B->xy[2 * q + 1]); bb[3] = fmax(bb[3], B->xy[2 * q + 1]); }
    double gx = fmax(0.0, fmax(bb[0] - ba[1], ba[0] - bb[1])), gy = fmax(0.0, fmax(bb[2] - ba[3], ba[2] - bb[3]));
    if (gx * gx + gy * gy > d2) return 0;
    double qx, qy, ax, ay, bx, by;   /* a closed loop: start = end, so both tries start at the first vertex */
    am_npt(B, A->xy[0], A->xy[1], &qx, &qy); am_npt(A, qx, qy, &ax, &ay); am_npt(B, ax, ay, &bx, &by);
    return (ax - bx) * (ax - bx) + (ay - by) * (ay - by) <= d2;
}
/* the pass order (FragOrderer, OrderingType 2; formats/area_mill.md 11.13 / 11.15 / 11.18): every loop is a closed fragment; a fragment is
   blocked while a fragment of a pass whose `below` is its pass's id is not taken (the prerequisites: FUN_1801be7b0 / FUN_1801bf080 over the
   pairs FUN_18026dde0 writes from FUN_180555960's chain lists, 11.13 items 3 / 5).
   - first (no previous pass, FUN_1801b90d0 step 3 FUN_1801c0320 -> FUN_1801b9820): the free fragment nearest the reference (sx, sy)
     (FUN_18027a4f0 for a closed fragment: its nearest point, hst_linker.md 21.3; a closed candidate ends FUN_1801b9820's walk);
   - next (step 1, FUN_1801c2d70 -> FUN_1801c2f40 hk l.35009, LinkORWholeLevelBeforeNext 0x1b0e true for this plan, hl l.16415): the fragments
     not taken of the previous fragment's component (FUN_1801bd030 hk l.30818: the closure over FUN_1801c1f00's same-level lists, the +0x398
     map FUN_1801bb970 fills: within each group of FUN_1801b7030 / 7200 / 7360 / 7430 / 7700 every pair passing the overlap test at
     LinkORSameLevelOverlap 0x1b10 = 2 x 1.1 x MinOffset (hl l.16440-16456) - the group of a pass = it and the passes whose `below` it is,
     i.e. the pairs' first items with a common partner (FUN_1801b7200); FUN_1801b7430 merges nothing for closed passes (+0x68 = frag +0x78 == 0:
     traced 24 tests on l1 = these groups' pairs)), nearest to the previous entry point (FUN_1801b9820 / 1801b9cc0 / 1801b9d70); a component
     with none left (its other-level branch FUN_1801c3cb0 / FUN_1801c2b50 has no toolpath neighbours: one CTessToolpathHorizontalArea per
     region, no edges, 11.13 item 1) -> step 3 as for the first fragment: the nearest free fragment (FUN_1801c0320), else the nearest of all
     (step 4); [NOT DECODED: step 2 FUN_1801bfbd0 between them - with these lists empty it changed nothing on the DLL runs l5 / l6, 11.18];
     a blocked choice -> FUN_1801b9490 (hk l.27988): the nearest of its free prerequisites followed down the chains;
   - equal distances: the lower index (the map keeps the first key; our pass order for the key order, inference).
   Checked on the DLL's own passes, traced prerequisites and traced same-level lists (tools/tests/arealink_order.py in arealink_oracle.sh).
   ps becomes one loop per pass in cutting order (the loops keep their vertex order). dov = the overlap distance (0x1b10). */
/* pass p is a prerequisite of pass id (its below, or one of its xbelow) */
static int am_below_has(const AreaMillPass *p, int id) {
    if (p->below == id) return 1;
    for (int i = 0; i < p->nxbelow; i++) if (p->xbelow[i] == id) return 1;
    return 0;
}
static void am_order(AreaMillPasses *ps, double sx, double sy, double adv, double dov) {
    int nf = 0; for (int i = 0; i < ps->n; i++) nf += ps->p[i].loops.n;
    if (nf < 2) return;
    int *fp = malloc(sizeof(int) * nf), *fk = malloc(sizeof(int) * nf), *ord = malloc(sizeof(int) * nf), *st = malloc(sizeof(int) * nf);
    int *cmp = malloc(sizeof(int) * nf);
    char *used = calloc(nf, 1), *seen = malloc(nf);
    for (int i = 0, f = 0; i < ps->n; i++) for (int k = 0; k < ps->p[i].loops.n; k++, f++) { fp[f] = i; fk[f] = k; }
#define AMO_L(f) (&ps->p[fp[f]].loops.p[fk[f]])
#define AMO_PRE(g, f) (ps->p[fp[f]].id >= 0 && am_below_has(&ps->p[fp[g]], ps->p[fp[f]].id))
    /* the components: union-find over the overlap pairs of each group {pass b} + {passes whose below is b} */
    for (int f = 0; f < nf; f++) cmp[f] = f;
#define AMO_FIND(x) ({ int r_ = (x); while (cmp[r_] != r_) r_ = cmp[r_]; r_; })
    for (int g = 0; g < nf; g++) for (int xb = -1; xb < ps->p[fp[g]].nxbelow; xb++) {
        int bid = xb < 0 ? ps->p[fp[g]].below : ps->p[fp[g]].xbelow[xb]; if (bid < 0) continue;
        for (int h = 0; h < nf; h++) {
            if (h == g) continue;
            int inb = ps->p[fp[h]].id == bid || (am_below_has(&ps->p[fp[h]], bid) && h > g);
            if (!inb || AMO_FIND(g) == AMO_FIND(h)) continue;
            if (am_overlap(AMO_L(g), AMO_L(h), dov)) cmp[AMO_FIND(g)] = AMO_FIND(h);
        }
    }
    for (int f = 0; f < nf; f++) cmp[f] = AMO_FIND(f);
#undef AMO_FIND
    double ex = sx, ey = sy; int prev = -1;
    for (int n = 0; n < nf; n++) {
        int c = -1; double bd = 0;
        if (prev >= 0) for (int f = 0; f < nf; f++) {       /* step 1: the previous fragment's component */
            if (used[f] || cmp[f] != cmp[prev]) continue;
            double d = path_dist(AMO_L(f), ex, ey); if (c < 0 || d < bd) { c = f; bd = d; }
        }
        if (c < 0) for (int f = 0; f < nf; f++) {            /* step 3: the free fragments */
            if (used[f]) continue;
            int bl = 0; for (int g = 0; g < nf && !bl; g++) bl = !used[g] && AMO_PRE(g, f); if (bl) continue;
            double d = path_dist(AMO_L(f), ex, ey); if (c < 0 || d < bd) { c = f; bd = d; }
        }
        if (c < 0) for (int f = 0; f < nf; f++) if (!used[f]) { double d = path_dist(AMO_L(f), ex, ey); if (c < 0 || d < bd) { c = f; bd = d; } }
        int bl = 0; for (int g = 0; g < nf && !bl; g++) bl = !used[g] && AMO_PRE(g, c);
        if (bl && prev >= 0) {                     /* FUN_1801b9490 (hk l.27988): the list of step 1 (local_70 of FUN_1801b90d0, the component) without the blocked
                                                      choice, in FUN_18027a4f0's distance order (FUN_1801c9500): the first free one (FUN_1801c9390). area_mill.md 11.60 */
            int r = -1; double rd = 0;
            for (int f = 0; f < nf; f++) {
                if (used[f] || cmp[f] != cmp[prev]) continue;
                int b = 0; for (int g = 0; g < nf && !b; g++) b = !used[g] && AMO_PRE(g, f); if (b) continue;
                double d = path_dist(AMO_L(f), ex, ey); if (r < 0 || d < rd) { r = f; rd = d; }
            }
            if (r >= 0) { c = r; bl = 0; }
        }
        if (bl) {                                  /* none free in it: the free prerequisites down the chains, the nearest (FUN_1801c34d0 not read: [inference]) */
            int ns = 0, r = -1; double rd = 0; memset(seen, 0, nf); st[ns++] = c;
            while (ns) {
                int x = st[--ns];
                for (int g = 0; g < nf; g++) {
                    if (used[g] || seen[g] || !AMO_PRE(g, x)) continue;
                    seen[g] = 1;
                    int gb = 0; for (int h = 0; h < nf && !gb; h++) gb = !used[h] && AMO_PRE(h, g);
                    if (gb) st[ns++] = g;
                    else { double d = path_dist(AMO_L(g), ex, ey); if (r < 0 || d < rd || (d == rd && g < r)) { r = g; rd = d; } }
                }
            }
            if (r >= 0) c = r;
        }
        used[c] = 1; ord[n] = c; prev = c;
        {   /* the entry point on a copy: the loops keep their own start (the emission enters them again; a tie of nearest points
               resolves by the loop's vertex order, rotate_to) */
            CPath cp = { malloc(sizeof(double) * 2 * AMO_L(c)->n), AMO_L(c)->n }; memcpy(cp.xy, AMO_L(c)->xy, sizeof(double) * 2 * cp.n);
            am_enter_at(&cp, ex, ey, adv); ex = cp.xy[0]; ey = cp.xy[1]; free(cp.xy);
        }
    }
    AreaMillPass *np = calloc(nf, sizeof(AreaMillPass));
    for (int n = 0; n < nf; n++) {
        int f = ord[n]; CPath *l = malloc(sizeof(CPath)); *l = *AMO_L(f); AMO_L(f)->xy = NULL; AMO_L(f)->n = 0;
        np[n].loops.p = l; np[n].loops.n = 1; np[n].t = ps->p[fp[f]].t; np[n].id = ps->p[fp[f]].id; np[n].below = ps->p[fp[f]].below; np[n].lev = ps->p[fp[f]].lev;
        if (fk[f] == 0) { np[n].xbelow = ps->p[fp[f]].xbelow; np[n].nxbelow = ps->p[fp[f]].nxbelow; ps->p[fp[f]].xbelow = NULL; ps->p[fp[f]].nxbelow = 0; }
    }
#undef AMO_L
#undef AMO_PRE
    area_mill_passes_free(ps);
    ps->p = np; ps->n = ps->cap = nf;
    free(fp); free(fk); free(ord); free(st); free(cmp); free(used); free(seen);
}
static double am_loops_dist(const CPath *a, const CPath *b) {
    double d = 1e300;
    for (int i = 0; i < a->n; i++) d = fmin(d, path_dist(b, a->xy[2 * i], a->xy[2 * i + 1]));
    for (int i = 0; i < b->n; i++) d = fmin(d, path_dist(a, b->xy[2 * i], b->xy[2 * i + 1]));
    return d;
}

/* the entry helix's centre for pass c0 entered at c0[0] (FUN_1801ac1c0 / FUN_1801ac350, formats/area_mill.md 11.9; see gen_area_hmm):
   1 = found (*cx, *cy, *ccw), 0 = none (the profile ramp), -1 = refused (err) */
static int am_helix_find(const CPaths *T0, const CPath *c0, double hr, double mm, double *ocx, double *ocy, int *occw, char *err, size_t errn) {
    double tx = c0->n > 1 ? c0->xy[2] - c0->xy[0] : 0, ty = c0->n > 1 ? c0->xy[3] - c0->xy[1] : 0, tl = hypot(tx, ty);
    /* the start tangent: FUN_18027ad40 -> FUN_18027e920 (scratch ov7.c), a line piece's end - start; FUN_1801ac350 (hk l.18766-18770)
       divides by its length or by 1 when it is 0, so a zero tangent puts both centres at S - the helix FUN_1801af010 then makes about
       its own start is NOT DECODED (and a one-point pass, no piece at all, goes to FUN_18027e920's flags-0 branch): refused */
    if (c0->n < 2) { snprintf(err, errn, "Area Mill entry helix: a one-point pass (FUN_18027e920's flags-0 branch) - NOT DECODED here; not generated"); return -1; }
    /* a zero tangent (11.40): FUN_1801ac350 divides by 1 (hk l.18766-18770), so both tries put the centre at S and the same tests run on it;
       the helix about its own start is am_helix_emit's C = S case */
    if (tl >= 1e-12) { tx /= tl; ty /= tl; }
    int ccw = cl_area(c0) > 0;
    double nx = ccw ? -ty : ty, ny = ccw ? tx : -tx;
    for (int side = 0; side < 2; side++) {
        double sgn = side ? -1 : 1, cx = c0->xy[0] + sgn * hr * nx, cy = c0->xy[1] + sgn * hr * ny, d = 1e300;
        for (int k = 0; k < T0->n; k++) d = fmin(d, path_dist(&T0->p[k], cx, cy));
        if (in_region(T0, cx, cy) && d >= hr - 0.012 * mm) {
            /* both tries turn the same way: FUN_1801ac1c0 (hk l.18697-18700) hands linker +0x1061 out as the direction before either
               centre is tried, and FUN_1801a9740 passes it to the helix FUN_1801af010 unchanged (hk l.16784-16785, l.16948) */
            *ocx = cx; *ocy = cy; *occw = ccw; return 1;
        }
    }
    return 0;
}
/* the helix from z0 down to z ending at (sx, sy) (FUN_18011a350 via FUN_1801af010; see gen_area_hmm); across: first across at the feed
   plane (a re-entry). 0 = refused (err) */
static int am_helix_emit(MB *cut, double sx, double sy, double hcx, double hcy, double hr, int hccw, double z0, double z, double ang, double mm,
                         double plunge, int across, char *err, size_t errn) {
    double pitch = 2 * M_PI * hr * tan(ang * M_PI / 180), drop = z0 - z;
    (void)mm; (void)err; (void)errn;   /* DropPerHelixRevolution's default = pi x HelixDiameter x tan MaxRampAngle, uncapped (DLL trace 11.27) */
    int N = pitch > 1e-12 ? (int)(drop / pitch + 1.0) : 1; if (N < 1) N = 1;   /* FUN_18011a350 hwd l.6595 */
    int na = (int)(2 * M_PI * N / (2 * M_PI * 0.3333333333333333) + 1.0);   /* FUN_18011a350 hwd l.6619 */
    double a0 = atan2(sy - hcy, sx - hcx), dir = hccw ? 1 : -1, swp = 2 * M_PI * N / na;
    if (across) mv(cut, 1, sx, sy, NAN, 0);
    mv(cut, 0, sx, sy, z0, plunge);
    if (hcx == sx && hcy == sy) {
        /* the centre at its start (formats/area_mill.md 11.40): FUN_18011a350 (hwd l.6555-6690) takes both angles as atan2(0, 0) = 0, N turns,
           na pieces at radius hr about S, Z linear; each piece goes through FUN_1801195f0 (hmm_pipethin.c w_arc: pseudo-angle 0 from or to the
           centre -> one arc) whose element FUN_180115fb0 (el_arc: |start - centre|^2 or |end - centre|^2 below 5e-05 in float) is a LINE: so
           S -> the circle at the first piece's end is a line, the pieces between are arcs, the last piece back to S is a line */
        mv(cut, 0, sx, sy, z0, plunge);
        for (int a = 1; a <= na; a++) {
            double t = (double)a / na, an = dir * 2 * M_PI * N * t;   /* (1 - t) x (-+N 2 pi) + t x 0 = this mod 2 pi (hwd l.6603-6626), as the general case below */
            if (a == na) { mv(cut, 0, sx, sy, z, plunge); break; }
            if (a == 1) { mv(cut, 0, hcx + hr * cos(an), hcy + hr * sin(an), z0 - drop * t, plunge); continue; }
            int from = cut->n, ns = (int)ceil(swp / (5 * M_PI / 180));
            for (int q = 1; q <= ns; q++) {
                double tq = (a - 1 + (double)q / ns) / na, aq = dir * 2 * M_PI * N * tq;
                mv(cut, 0, hcx + hr * cos(aq), hcy + hr * sin(aq), z0 - drop * tq, plunge);
            }
            mb_tag_arc(cut, from, hcx, hcy, !hccw);
        }
        return 1;
    }
    for (int a = 0; a < na; a++) {
        int from = cut->n, ns = (int)ceil(swp / (5 * M_PI / 180));
        for (int q = 1; q <= ns; q++) {
            double t = (a + (double)q / ns) / na, an = a0 + dir * 2 * M_PI * N * t;
            mv(cut, 0, hcx + hr * cos(an), hcy + hr * sin(an), z0 - drop * t, plunge);
        }
        mb_tag_arc(cut, from, hcx, hcy, !hccw);
    }
    cut->m[cut->n - 1].p.x = sx; cut->m[cut->n - 1].p.y = sy; cut->m[cut->n - 1].p.z = z;
    return 1;
}

typedef struct { const CPaths *T; double etol, plr, stay, z, sx, sy; const CPath **c; const CPath *tg; } AmPickCtx;
/* the unit direction of loop c along its segment nearest (x, y) */
static void am_loop_dir_at(const CPath *c, double x, double y, double *tx, double *ty) {
    double best = 1e300; *tx = *ty = 0;
    for (int k = 0; k < c->n; k++) { int k2 = (k + 1) % c->n; double ax = c->xy[2 * k], ay = c->xy[2 * k + 1], bx = c->xy[2 * k2], by = c->xy[2 * k2 + 1];
        double dx = bx - ax, dy = by - ay, l2 = dx * dx + dy * dy; if (l2 < 1e-24) continue;
        double t = ((x - ax) * dx + (y - ay) * dy) / l2; t = t < 0 ? 0 : t > 1 ? 1 : t;
        double e = hypot(ax + t * dx - x, ay + t * dy - y); if (e < best - 1e-12) { best = e; *tx = dx / sqrt(l2); *ty = dy / sqrt(l2); } }
}
/* FUN_1801adee0's profile link from the candidate's point P (arriving along the candidate) to the target's start S (leaving along the
   target), for area_mill_ramp_pick: built into a scratch buffer, kept only as success */
static int am_pick_link(void *ctx, int i, double px, double py) {
    AmPickCtx *L = ctx; double tex, tey, tsx, tsy;
    am_loop_dir_at(L->c[i], px, py, &tex, &tey); am_loop_dir_at(L->tg, L->sx, L->sy, &tsx, &tsy);
    MB o = { 0 };
    int ok = am_profile_link(&o, L->T, L->etol, px, py, tex, tey, L->sx, L->sy, tsx, tsy, L->plr, L->stay, L->z, 1);
    free(o.m); return ok;
}

/* the start hint: the first role-5 chain that is one point entity, in the op's chain order (FUN_1802b8d50 ReadStartHintPointFromChains_NoModify,
   decomp/mcmill_hst2d.c l.18223-18257: world_to_2d in the active view), called from PrepareChains whenever entry chains exist (l.6157-6159);
   CHST2DProcess +0x38 -> the Area worker -> LinkStartX / Y (formats/hst2d_entry_decode.md 2.4), written by the 2D macro when either is not
   -10000 (mk l.83192-83207). 1 = found */
static int am_entry_hint(const McamFile *f, const CamOp *op, double *hx, double *hy) {
    for (int i = 0; i < op->nchains; i++) { const Chain *c = &op->chains[i];
        if (hst_role(c) == 5 && hst_entry_is_point(f, c)) { const Ent *E = &f->ents[c->ent[0]]; *hx = E->a.x; *hy = E->a.y; return 1; } }
    return 0;
}

/* The Min / Max offsets mchmm.dll accepts (formats/area_mill.md 11.47): the passes plans 0x1435 / 0x143a / 0x1460 validate MaxOffset as
   "DDV_MinDistance(%1, MinOffset) && DDV_MaxDistance(%1, 2.0 * MinOffset)" (FUN_18030b160, decomp/hmm_pass0.c l.140-154) and
   AreaClearStockCuspAvoidOffset 0x1eee as at most ToolCornerRadius (hp l.1216-1233), its default being 0 when IsCuspHeightZero(ToolFlatRadius,
   ToolCornerRadius, MaxOffset), else the cusp height of MaxOffset - 2 ToolFlatRadius - or of MaxOffset itself when that is not above 2
   ToolFlatRadius (hp l.1182-1199): so exactly MaxOffset = 2 ToolFlatRadius fails, and more than 2 (ToolFlatRadius + ToolCornerRadius). DLL: D 10
   r 0.5 Max 8.9999999 / 9.0000001 / 9.0001 / 10 run, 9 / 10.0001 refused (ERR 5173 100); 22 diameters at 0.9 D as the double comparison below; XY / Z
   stock: ToolFlatRadius = R - r + XY - Z, ToolCornerRadius unadjusted; r 0: no limit. Mastercam does not clamp: its Cut page has no limits on
   2206 / 2207 (DoDataExchange FUN_180188390, kill focus FUN_1801891d0 / FUN_180189120) and mcmill / mckernel pass the record's values (mk
   l.83286-83310), so the op fails there too. Values in op units; the macro's "%19.9f" mm text. 1 = refused (cusp = 0 skips the 0x1eee rule). */
static int am_offsets_refused(double D, double Rc, double sxy, double sz, double mn, double mx, double u, int cusp, const char *who, char *err, size_t nerr) {
    double v[6] = { D * u, Rc * u, sxy * u, sz * u, mn * u, mx * u };
    for (int i = 0; i < 6; i++) { char t[64]; snprintf(t, sizeof t, "%.9f", v[i]); v[i] = strtod(t, NULL); }
    if (v[5] > 2.0 * v[4]) { snprintf(err, nerr, "%s: the Max stepover %g is above twice the Min stepover %g - Mastercam's kernel refuses it (DDV_MaxDistance(2.0 * MinOffset))", who, mx, mn); return 1; }
    double fl = v[0] / 2 - v[1]; if (v[2] != 0.0 || v[3] != 0.0) fl = fl + v[2] - v[3];
    if (cusp && v[1] > 0.0 && (v[5] == 2.0 * fl || v[5] > 2.0 * (fl + v[1]))) {
        snprintf(err, nerr, "%s: Mastercam's kernel refuses the Max stepover %g with this tool (%s %g: AreaClearStockCuspAvoidOffset)", who, mx,
                 v[5] == 2.0 * fl ? "exactly its flat diameter" : "above", (v[5] == 2.0 * fl ? 2.0 * fl : 2.0 * (fl + v[1])) / u); return 1; }
    return 0;
}
static int am2d_vor_passes(const CPath *reg, const CPaths *isl, double u, double D, double tol, double mn, double mx, AreaMillPasses *ps, char *err, int nerr);   /* cam3d_finish.c */
/* a pock_bound's entities as FUN_1802a1670 turns them into a polygon (mm l.459437-459613): an arc in n = ceil(sweep / (2 acos((r - tol) / r)))
   equal chords when that half chord angle's double is below the sweep, else one (l.459488-459496), each end at the arc's own end; tol = param_8 =
   the op's tolerance (record 0x1288); points within the system tolerance of the one before dropped, as a closing point. */
static CPath am_bnd_poly(const McceBnd *b, double tol, double systol) {
    CPath o = { NULL, 0 }; int cap = 64; o.xy = malloc(sizeof(double) * 2 * (size_t)cap);
#define AB_ADD(X, Y) do { double x_ = (X), y_ = (Y); if (o.n && fabs(o.xy[2 * o.n - 2] - x_) < systol && fabs(o.xy[2 * o.n - 1] - y_) < systol) break;  if (o.n == cap) \
            o.xy = realloc(o.xy, sizeof(double) * 2 * (size_t)(cap *= 2)); o.xy[2 * o.n] = x_; o.xy[2 * o.n + 1] = y_; o.n++; } while (0)
    if (!b->ne) for (int i = 0; i < b->n; i++) AB_ADD(b->xy[2 * i], b->xy[2 * i + 1]);
    for (int i = 0; i < b->ne; i++) {
        const double *e = b->ent + 5 * i;
        if (b->ety[i] == 'L') { AB_ADD(e[0], e[1]); AB_ADD(e[2], e[3]); continue; }
        double r = e[2], h = r > tol ? acos((r - tol) / r) : M_PI; int n = 1;
        if (2.0 * h < fabs(e[4])) n = (int)ceil(fabs(e[4]) / (2.0 * h));
        for (int k = 0; k <= n; k++) { double a = e[3] + e[4] * k / n; AB_ADD(e[0] + r * cos(a), e[1] + r * sin(a)); }
    }
#undef AB_ADD
    if (o.n > 1 && fabs(o.xy[0] - o.xy[2 * o.n - 2]) < systol && fabs(o.xy[1] - o.xy[2 * o.n - 1]) < systol) o.n--;
    return o;
}
/* the bounds PackageSomething hands McHmm (area_mill.md 11.44 / 11.50 / 11.59): every machining region OUTS (PackageChains' list, facing_regions /
   hst_contain; its entities registered) in by the wall stock WALL (FROM_OUT, record 0x1567: out by it, area_mill.md 11.67), all its pieces (FUN_1801ac7e0 mm l.297784, region: mcce_wall_region), every
   avoidance chain out by the op's stock on its own (mcce_grow_islands) - lines and arcs, chorded as above. REG's loops come ccw; SRC = each one's
   region in OUTS. 0 = a degenerate chain */
static int am_bounds(const McamFile *f, const CamOp *mop, const CPaths *outs, double wall, int from_out, double tol, CPaths *reg, CPaths *isl, int **src) {
    const CamParams *p = &mop->p; double st = p->am_steptol > 0 ? p->am_steptol : tol, systol = mc_systol_units(mcam_is_metric(f))->tol;
    int ok = 1, nkeep = 0; double **keep = calloc((size_t)mop->nchains + 1, sizeof *keep);   /* (dyn_ents_of finds a bound by its xy: kept until the end) */
    memset(reg, 0, sizeof *reg); memset(isl, 0, sizeof *isl); *src = NULL;
    for (int i = 0; ok && i < outs->n + mop->nchains; i++) {
        int ism = i < outs->n; const Chain *c = ism ? NULL : &mop->chains[i - outs->n];
        if (!ism && (!c->closed || !c->avoid)) continue;
        double *xy, z; int n;
        if (ism) { xy = outs->p[i].xy; n = outs->p[i].n; }
        else { n = cam_chain_polyline(f, c, p->tol, &xy, &z); keep[nkeep++] = xy; if (n < 3) { ok = 0; break; } dyn_ents_add(f, c, xy); }
        McceBnd bd = { xy, n, 0, 0, 0, NULL, NULL }, *o = NULL; int no = 0; dyn_ents_of(&bd);
        if (ism) mcce_wall_region(wall, from_out, st * 0.25, &bd, &o, &no); else mcce_grow_islands(p->stock_xy, st * 0.25, &bd, 1, &o, &no);
        CPaths *t = ism ? reg : isl;
        for (int k = 0; k < no; k++) {
            CPath q = am_bnd_poly(&o[k], st, systol);
            if (q.n < 3) { free(q.xy); continue; }
            if (cl_area(&q) < 0) reverse_path(&q);
            t->p = realloc(t->p, sizeof(CPath) * (size_t)(t->n + 1)); t->p[t->n++] = q;
            if (ism) { *src = realloc(*src, sizeof(int) * (size_t)reg->n); (*src)[reg->n - 1] = i; }
        }
        hst_bnds_free(o, no);
    }
    dyn_ents_clear(); for (int i = 0; i < nkeep; i++) free(keep[i]); free(keep);
    if (!ok) { cl_free(reg); cl_free(isl); free(*src); *src = NULL; return 0; }
    return 1;
}
#include "am_troch_op.c"
/* One kernel run's records in the NCI (formats/area_mill.md 11.59): FUN_1802abad0 (mm l.466373-467100) writes every kernel record in the file's
   order, only its Z shifted to the level; OutputMotionToBnci (hst2d l.4340-4600) then drops every rapid record (l.4437-4441, l.4482-4499: the record
   is not written, only local_5d6 set) and puts a contour marker with a new counter before the next feed record (l.4501-4512); a record is written
   as a move to its END only (gr_lin_mill l.4546, gr_arc_mill l.4568). So each feed after a rapid - and each run, depth copy (FUN_1802bb260 mm
   l.476440-476475: its own header, depth - d, top = the copy's before) and region - starts a group, which FUN_180045770 links (hst_group_link:
   set_heights(last depth, last depth), clear_move / retract_move, set_heights(depth, top), plunge_move) to the END of that feed record, not to its
   start: a profile ramp or helix begins at the end of its first record. Seen in the stored NCI: buckle-v10 op 2 starts at Z 0.0379 with the ramp's
   start 0.1 + 0 absent; NAKTO-BRAKE-BRACKET op 3 (retract 6, feed plane +3): every re-entry G0 up to 6, across, down to 3, G1 down.
   CUT = the run at its first level (moves; arcs as tagged chords = one record; a ramp's chord = one record, as our ramps hold no arcs), LEVEL its Z,
   D the copy's shift. PN / DN = this group's heights (top_z = its header's top) and depth, TOP0 the op's top; PP / DP = the last group's. */
static void am_emit_run(MB *b, const MB *cut, double level, double d, const CamParams *pn, double dn, double top0, const HstLink *lk, CamParams *pp, double *dp, int *have) {
    int newg = 1, skipped = 0;
    double init = hst_set_heights(pn, top0, lk, dn, pn->top_z).init;
    for (int i = 0; i < cut->n; i++) {
        const Move *m = &cut->m[i];
        if (m->rapid) { newg = 1; skipped = 0; continue; }
        if (newg && !skipped && m->p.z > level + 1e-9 && i + 1 < cut->n && !cut->m[i + 1].rapid) { skipped = 1; continue; }   /* the rapid's end: the ramp's / helix's start */
        int j = i; if (m->arc) while (j + 1 < cut->n && cut->m[j + 1].arc == m->arc) j++;
        const Move *e = &cut->m[j]; double x = e->p.x, y = e->p.y, z = e->p.z - d;
        if (newg) {
            if (!b->n) { mv(b, 1, x, y, pn->clearance, 0); if (init < pn->clearance) mv(b, 1, x, y, fmax(init, z), 0); }
            else if (*have && hst_group_link(b, pp, *dp, pn, dn, top0, lk, x, y, z) >= 0) mv(b, 1, x, y, fmax(init, z), 0);   /* plunge_move, tool up */
            else { V3 l = lastp(b); if (hypot(l.x - x, l.y - y) > CAM_SYS_TOL) mv(b, 0, x, y, l.z, pn->feed); }        /* tool down: across at the feed (mw_plunge) */
            mv(b, 0, x, y, z, pn->plunge_feed > 0 ? pn->plunge_feed : e->feed);
            *pp = *pn; *dp = dn; *have = 1; newg = 0; i = j; continue;
        }
        int from = b->n;
        for (int k = i; k <= j; k++) mv(b, 0, cut->m[k].p.x, cut->m[k].p.y, cut->m[k].p.z - d, cut->m[k].feed);
        if (m->arc) mb_tag_arc(b, from, m->cx, m->cy, m->cw);
        i = j;
    }
}
static FILE *am_run_dump;   /* testing: cam_area_run_model */
/* one McHmm run (a piece of the machining region): its passes, order, entry and links at the first level into CUTP (a NAN Z = the feed plane).
   REGION (freed here): the tool may touch its boundary; TOFF = the offset of the tool centres from it (R, + the stock when REGION does not hold it yet);
   WREG / WISL (freed here) = the model's region and island loops. */
static int am_gen_run(const McamFile *f, CamOp *op, CPaths region, double toff, CPaths wreg, CPaths wisl, double rcx, double rcy, int hint, double hintx, double hinty, MB *cutp) {
    CamParams *p = &op->p;
    double R = p->tool_dia / 2, tol = fmax(p->tol, p->tool_dia * 0.002);
    CPaths T0 = cl_offset_nz(&region, -toff, tol * 0.25);
    cl_free(&region);
    if (!T0.n) { cl_free(&wreg); cl_free(&wisl); }
    if (!T0.n) { cl_free(&T0); snprintf(op->error, sizeof op->error, "the tool does not fit (D%.3f)", p->tool_dia); return 0; }
    double mn = p->am_min_off, mx = p->am_max_off;
    if (mx <= 0) { mx = p->tool_dia * 0.45; mn = mx * 0.55; }          /* mckernel FUN_18006b750 replacement rule */
    if (am_offsets_refused(p->tool_dia, p->tool_dia * 0.05, 0.0, 0.0, mn, mx, mcam_is_metric(f) ? 1.0 : 25.4, 1, "Area Mill", op->error, sizeof op->error)) { cl_free(&wreg); cl_free(&wisl); cl_free(&T0); return 0; }   /* ToolCornerRadius 0.05 D (mk l.83247) */
    AreaMillPasses ps;
    /* rule 3 (11.3 item 3, 11.22): one chain per boundary loop until the loops merge */
    char verr[300] = ""; int vor = 0;
    { int hol = 0; for (int i = 0; i < wisl.n; i++) if (cl_area(&wisl.p[i]) < 0) hol = 1;
      if (wreg.n == 1 && !hol && !p->am_smoothing && !getenv("MCAM_AREA_GRID"))
          vor = am2d_vor_passes(&wreg.p[0], &wisl, mcam_is_metric(f) ? 1.0 : 25.4, p->tool_dia, p->am_steptol > 0 ? p->am_steptol : tol, mn, mx, &ps, verr, sizeof verr); }
    cl_free(&wreg); cl_free(&wisl);
    if (getenv("MCAM_3D_DEBUG")) fprintf(stderr, "area mill: %s passes %d %s(D %.9g Min %.9g Max %.9g tol %.9g stock %.9g)\n", vor ? "weave + Voronoi" : "grid", vor ? ps.n : 0, verr, p->tool_dia, mn, mx, p->am_steptol > 0 ? p->am_steptol : tol, p->stock_xy);
    if (!vor && (!area_mill_passes_chains(&T0, mn, mn, mx - mn, p->am_smoothing ? p->am_corner_off_tol : 0, tol * 0.25, !mcam_is_metric(f) ? 1 / 25.4 : 1.0, &ps) || !ps.n)) {
        cl_free(&T0); snprintf(op->error, sizeof op->error, "no Area Clearance passes"); return 0; }
    /* Skip pockets smaller than (record 0x15f8 -> MinProfileDiameter, mckernel FUN_18006af68; formats/area_mill.md 11.9): McHmm's linker
       FUN_180193bf0 (decomp/hmm_linker.c l.2442-2490) links a pass of type 0x13f9 only when MinProfileDiameter < FUN_18027b0b0(pass), else
       drops it (FUN_1803a3bf0). Its value, measured with the DLL (tools/hmm_area_oracle.py with this op's areaparams, scratch runs
       2026-12-09): a region's passes go together, and the threshold is the diameter of the region's boundary loop at t = 0 (the tool
       region's outline; a 3 x 3 region: kept at 4.2, dropped at 4.25 = diagonal 4.243; 8 x 8: 11.30 / 11.41 = 11.314); the decode of
       FUN_18011b050 + FUN_1805540e0 gives the same loop (the largest boundary loop of the region, role 0x1e). A region here = an outer
       loop of T0 (each pass belongs to the smallest outer loop holding its first point, or within tol of it: the t = 0 pass lies on it); the diameter = MeasureCurveDiameter of it. */
    {
        uint32_t rnk = 0; uint8_t *rk = hst_record(f, p, NULL, &rnk);
        double mpd = 0; if (rk && rnk >= 0x15f8 + 8) memcpy(&mpd, rk + 0x15f8, 8);
        free(rk);
        if (mpd > 0) {
            int w = 0;
            for (int i = 0; i < ps.n; i++) {
                const CPath *l0 = ps.p[i].loops.n ? &ps.p[i].loops.p[0] : NULL;
                int own = -1; double oa = 0;
                for (int k = 0; l0 && l0->n && k < T0.n; k++) {
                    double a = cl_area(&T0.p[k]);
                    if (a > 0 && (pip(&T0.p[k], l0->xy[0], l0->xy[1]) || path_dist(&T0.p[k], l0->xy[0], l0->xy[1]) <= tol) && (own < 0 || a < oa)) { own = k; oa = a; }
                }
                if (own >= 0 && area_mill_curve_diameter(&T0.p[own]) <= mpd) { cl_free(&ps.p[i].loops); continue; }
                ps.p[w++] = ps.p[i];
            }
            ps.n = w;
            if (!ps.n) { area_mill_passes_free(&ps); cl_free(&T0);
                snprintf(op->error, sizeof op->error, "no Area Clearance passes: every region is smaller than Skip pockets smaller than %g (McHmm FUN_180193bf0)", mpd); return 0; }   /* message: ours, user decision HST-AREA-c */
        }
    }
    /* where a link may stay down: the tool-centre region (walls / islands / stock kept), grown by 2 um for the passes on
       its boundary */
    CPaths Tlink = cl_offset_nz(&T0, 0.002, tol * 0.25);
    if (!p->am_climb) for (int i = 0; i < ps.n; i++) for (int k = 0; k < ps.p[i].loops.n; k++) reverse_loop(&ps.p[i].loops.p[k]);
    {   /* the pass order from the first pass start's reference (11.14, below) with ProfileLinkAdvanceRound (as plr / adv below) */
        double mmo = mcam_is_metric(f) ? 1.0 : 1 / 25.4, plo = p->am_link_r > 0 ? p->am_link_r : fmax(0.5 * mmo, 0.25 * mn);
        am_order(&ps, hint ? hintx : ceil(rcx / mmo) * mmo, hint ? hinty : ceil(rcy / mmo) * mmo, 3.0 * plo, 2.0 * mn * 1.1);   /* 0x1b10 (hl l.16440-16456); an entry point = LinkStartX / Y as written (no RoundUp) */
    }
    if (am_run_dump) for (int i = 0; i < ps.n; i++) for (int k = 0; k < ps.p[i].loops.n; k++) {   /* testing (cam_area_run_model): the passes in cutting order */
        const CPath *q = &ps.p[i].loops.p[k]; double bb[4] = { 1e300, 1e300, -1e300, -1e300 };
        for (int v = 0; v < q->n; v++) { bb[0] = fmin(bb[0], q->xy[2 * v]); bb[1] = fmin(bb[1], q->xy[2 * v + 1]); bb[2] = fmax(bb[2], q->xy[2 * v]); bb[3] = fmax(bb[3], q->xy[2 * v + 1]); }
        fprintf(am_run_dump, "cut %d t %.4f id %d below %d box %.6f %.6f %.6f %.6f area %.4f p0 %.6f %.6f vor %d\n", i, ps.p[i].t, ps.p[i].id, ps.p[i].below, bb[0], bb[1], bb[2], bb[3], cl_area(q), q->xy[0], q->xy[1], vor);
    }
    /* Entry helix (record 0x15ca = 1 -> ProfileRampStyle 1, mckernel FUN_18006af68; formats/area_mill.md 11.9). McHmm FUN_1801a9740
       (decomp/hmm_linker.c l.16624) tries the helix FUN_1801ac1c0 / FUN_1801ac350 first and falls back to the profile ramp. Measured with
       the DLL (tools/hmm_area_oracle.py, scratch runs 2026-12-09) and matching the decode:
       - it enters the first pass in cutting order at its start point S (not the ramp fragment), ending there at the level;
       - centre C = S + r x the start tangent turned towards the pass's inside (+90 deg for a ccw pass: climb, normal +z; -90 for a cw
         one); the arcs turn the pass's way; r = HelixDiameter / 2 (macro: 2 x 0x15d0, else 6 mm / 0.3 in);
       - C is accepted when its clearance to the tool region's boundary >= r - 0.012 mm (FUN_1801ac350 hk l.18792 / l.18798:
         `MeasureInterior2D(C, r + 1.0) < r - 0.012` rejects, with FUN_1802887a0; oracle:
         r 14.11 kept, 14.12 refused for a limit of 14.113); else McHmm tries the mirrored centre (FUN_1801ac350) - which direction
         it then turns: the same way (linker +0x1061, area_mill.md 11.27); neither -> the profile ramp (oracle: D 30 / 50);
       - N = (int)(drop / pitch + 1.0) revolutions: FUN_18011a350 (decomp/hst3d_weave_drop.c l.6595, start angle = end angle so
         the extra sweep term is 0; reached via FUN_1801af010 hk l.20647); pitch = param_9 = linker +0x11b0 (FUN_1801a9740 hk
         l.16948) = DropPerHelixRevolution 0x1a69's default (hl l.5113-5120); that default = 2 pi r tan MaxRampAngle is oracle-measured,
         traced at FUN_180139dc0 (area_mill.md 11.27): 0x1a69 = pi x 0x1a49 (HelixDiameter) x tan MaxRampAngle with no cap (D 6 / 50,
         3 / 60 / 85 deg: 0.8446, 27.914, 255.36, 1685.19);
       - arcs: (int)(2 pi N / (2 pi / 3) + 1.0) = 3N + 1 equal pieces (FUN_18011a350 l.6619), Z linear in the angle (l.6626-6629),
         from the entry start Z below. */
    uint32_t rnh = 0; uint8_t *rh = hst_record(f, p, NULL, &rnh);
    int helix = rh && rnh > 0x15ca && rh[0x15ca] == 1;
    double r15d0 = 0; if (rh && rnh >= 0x15d0 + 8) memcpy(&r15d0, rh + 0x15d0, 8);
    free(rh);
    double mm = mcam_is_metric(f) ? 1.0 : 1 / 25.4, hr = 0;
    if (helix) hr = r15d0 > mc_systol_units(mcam_is_metric(f))->tol ? r15d0 : 3.0 * mm;
    int hx = 0; double hcx = 0, hcy = 0; int hccw = 1;
    /* the passes as one list in cutting order: the candidates of the ramp fragment (FUN_1801af630 below: the target's toolpath group,
       linker +0x440 - the port treats the op's passes as one CTessToolpath, as the links) */
    int nca = 0; for (int i = 0; i < ps.n; i++) nca += ps.p[i].loops.n;
    const CPath **cand = malloc(sizeof(CPath *) * (nca + 1)); nca = 0;
    for (int i = 0; i < ps.n; i++) for (int k = 0; k < ps.p[i].loops.n; k++) cand[nca++] = &ps.p[i].loops.p[k];
    int rp = 0; double rpx = 0, rpy = 0;
    /* depth cuts: McHmm runs once per region at the first level, then the CHST2DWorkItemDCS copy shifts that region's
       motion down by d per further level (d += rough step for the first nr - 1 copies, += finish step 0x880 after them;
       FUN_1802b11f0 / FUN_1802bb260, see cam2d_dyn.c gen_dynamic_mcce); the approach / retract between levels are this
       generator's (as before) */
    double zl[200]; int nr_dc = 1; double st_dc = 0; hst_depths(p, zl, 200, &nr_dc, &st_dc);
    /* feeds (2026-12-09, formats/area_mill.md 8): FUN_1802abad0 (decomp/mcmill_all.c l.466022-467160) writes every kernel record
       with the op feed (its XMM2 argument = op struct +0x310 = record 0x378, call site l.461796) or the override feed 0x16b8
       (prm_hem::OverrideFeedsAndSpeeds, refused here); a record whose McHmm move type (+0x80) is 1 takes the current XMM2 instead
       (l.466448-466451, l.466530-466534, ...), which l.466339-466342 set to the plunge rate (record 0x380) when record 0x15c9 is 0
       ("Plunge rate", radio 25168 on page 2826) and 0x380 > 0. With 0x15c9 = 1 ("Feed rate", 25161) no record gets the plunge rate.
       Which McHmm moves have type 1 is NOT DECODED (formats/hst_linker.md 9.1): this generator's entry ramp and its SAFE-link
       plunges take it (inference, as before; the DLL oracle writes its ramps and helices as type 1). */
    uint32_t rn15 = 0; uint8_t *rec15 = hst_record(f, p, NULL, &rn15);
    int feed_radio = rn15 > 0x15c9 && rec15[0x15c9] != 0;
    free(rec15);
    double plunge = !feed_radio && p->plunge_feed > 0 ? p->plunge_feed : p->feed;
    /* link parameters (part units; McHmm works in mm): ProfileLinkRadius (the macro's, else max(0.5, 0.25 MinOffset) mm, hl l.16700-16718),
       ProfileLinkAdvanceRound = 3 x it (hl l.16721-16726), LinkMaxStayOnSurface (the macro always writes it: area_mill.c), the region test's
       tolerance e = StepMachTolerance capped at 0.012 mm (FUN_1801ac680 hk l.18850-18856, DAT_18074b560 = 0.012) */
    double plr = p->am_link_r > 0 ? p->am_link_r : fmax(0.5 * mm, 0.25 * mn), adv = 3.0 * plr, stay = p->am_stay > 0 ? p->am_stay : 1e6 * mm;
    double etol = p->am_steptol > 0 && p->am_steptol < 0.012 * mm ? p->am_steptol : 0.012 * mm;
    int nlink[4] = { 0 };                      /* profile links, ramp re-entries, SAFE links (NOT DECODED cases), SAFE plunges */
    {
        double z = zl[0];
        /* first pass start (formats/area_mill.md 11.14): FUN_1801c05c0 with no previous pass (+0xf08 = 0, hk l.33371-33376) takes the
           reference point FUN_1803a3ae0 = (LinkStartX, LinkStartY, LinkSafeZ); the 2D macro writes LinkStartX / Y only for an entry point
           (mk l.83192-83207, -10000 = none), else the plan default RoundUp((xmin + xmax) / 2) / RoundUp((ymin + ymax) / 2) of the
           "Surfaces" extents (FUN_1803aa170 hl l.12620-12695; RoundUp = ceil: FUN_1802974d0 -> FUN_180296bf0 with ceil). The Surfaces model
           ends with the frame around the last layer (mm l.459637-459641, FUN_1801b28c0: [xmin - m, xmax + m] x [ymin - m, ymax + m] of
           that polygon), so its centre = the centre of the machining region's box (inference when the region has several outer chains:
           their common box). In mm (the model is written in mm, l.303216). The closed pass is entered at its point nearest that
           reference moved on by ProfileLinkAdvanceRound (hk l.33405-33433, as for the later passes). The ramp ends on the ramp loop at the
           point nearest that start (MEASURED, as before). */
        CPath *first = &ps.p[0].loops.p[0];
        am_enter_at(first, hint ? hintx : ceil(rcx / mm) * mm, hint ? hinty : ceil(rcy / mm) * mm, adv);   /* the entry point's hint (am_entry_hint) */
        /* the entry helix's centre is looked for at that start: FUN_1801c05c0 sets it before FUN_1801a9740 tries the helix (2026-12-16: it was looked for at
           the pass's old start - the helix ended on an arc whose end lies off its circle, which LinuxCNC refuses: tools/tests/nc_check.py, rt_area_helix) */
        if (helix) {
            hx = am_helix_find(&T0, first, hr, mm, &hcx, &hcy, &hccw, op->error, sizeof op->error);
            if (hx < 0) { free(cand); area_mill_passes_free(&ps); cl_free(&T0); cl_free(&Tlink); return 0; }
        }
        /* the ramp fragment (FUN_1801a9740 -> FUN_1801af630, area_mill.md 11.29; DLL-checked by arealink-check "ramp fragments"): the first
           pass itself when it reaches MinProfileRampDiameter, else the nearest linkable pass that does; the ramp ends at its point P nearest
           the first pass's start */
        { AmPickCtx lc = { &T0, etol, plr, stay, zl[0], first->xy[0], first->xy[1], cand, first };
          rp = area_mill_ramp_pick(cand, nca, 0, -1, first->xy[0], first->xy[1], p->am_min_ramp_dia, stay, am_pick_link, &lc, &rpx, &rpy); }
        CPath rl = { malloc(sizeof(double) * 2 * cand[rp]->n), cand[rp]->n };
        memcpy(rl.xy, cand[rp]->xy, sizeof(double) * 2 * rl.n);
        rotate_to(&rl, rpx, rpy);
        /* the entry's start Z (formats/area_mill.md 11.9): McHmm starts the ramp / helix at level + RampHeightOffset + linker +0x1240, and
           +0x1240 = max(Stepdown 0x1ada, MachStepover 0x1ad9) (decomp/hmm_link.c l.4892-4899) - the DLL oracle: start = level + 4.5 + 0.1 with
           RampHeightOffset 4.5 and the 2D macro's parameters (no Stepdown / MachStepover written: 0.1 mm), + 0.3 with Stepdown 0.3.
           RampHeightOffset = |in30 - in38| + 0x15d8 (mckernel FUN_18006af68), in30 = top_of_stock before the first level (PackageSomething
           dis 1802b2025, area_mill.md 11.8 item 3), in38 = the level; McHmm runs at the first level (the depth copies shift it), so
           start = level + |top - level| + 0x15d8 + 0.1 mm. A ramp re-entry after a retract starts at the same height: FUN_1801c05c0 hk
           l.33838-33845 (frag z + linker +0x1240 + RampHeightOffset +0x11a4, in the branch whose region-graph node test is set - inference that
           it is the one taken for a 2D level; the oracle's re-entries start at level + 0.1 with RampHeightOffset 0). */
        double zclr = 0; { uint32_t rnz = 0; uint8_t *rz = hst_record(f, p, NULL, &rnz); if (rz && rnz >= 0x15d8 + 8) memcpy(&zclr, rz + 0x15d8, 8); free(rz); }
        double z0 = z + fabs(p->top_z - z) + zclr + 0.1 * mm;
        double ang = p->am_ramp_deg > 0 ? p->am_ramp_deg : 3.0;
        if (hx) {
            if (!am_helix_emit(cutp, first->xy[0], first->xy[1], hcx, hcy, hr, hccw, z0, z, ang, mm, plunge, 0, op->error, sizeof op->error)) {
                free(rl.xy); area_mill_passes_free(&ps); cl_free(&Tlink); cl_free(&T0); return 0; }
        } else
        am_ramp2d(cutp, &rl, z0, z, R, ang, plunge, 0);
        free(rl.xy);
        /* the passes in am_order's order (FragOrderer, area_mill.md 11.15); each next closed pass entered at am_enter_at's point */
        CPath prev = { NULL, 0 }; int pi = -1, pk = 0;   /* the pass linked from (its cand index for FUN_1801af630's "from") */
        for (int i = 0; i < ps.n; i++) for (int k = 0; k < ps.p[i].loops.n; k++) {
            CPath c = { malloc(sizeof(double) * 2 * ps.p[i].loops.p[k].n), ps.p[i].loops.p[k].n };
            memcpy(c.xy, ps.p[i].loops.p[k].xy, sizeof(double) * 2 * c.n);
            if (i == 0 && k == 0 && !hx && rp != 0) {
                /* the profile ramp ran on another pass (FUN_1801af630's fragment): FUN_1801a9740 then links the ramp's end to the first pass
                   with the kind-4 link FUN_1801aa2a0 (hk l.16918-16922; buckle-v10 op 2's NCI: arcs of ProfileLinkRadius 0.37125 from the ramp
                   end to the first pass) - to the first pass's start set above (FUN_1801c05c0 runs before FUN_1801a9740: no re-entry from
                   the ramp's end). When the profile link fails: FUN_1801ae2d0 / ae890 NOT DECODED - the straight move as before (SAFE). */
                V3 e = lastp(cutp);
                double tex = 0, tey = 0;
                for (int j = cutp->n - 2; j >= 0; j--) { double ddx = e.x - cutp->m[j].p.x, ddy = e.y - cutp->m[j].p.y, l = hypot(ddx, ddy);
                    if (l > 1e-9) { tex = ddx / l; tey = ddy / l; break; } }
                double tsx = c.xy[2] - c.xy[0], tsy = c.xy[3] - c.xy[1], tl = hypot(tsx, tsy);
                if (tl > 0) { tsx /= tl; tsy /= tl; }
                double dxy = hypot(c.xy[0] - e.x, c.xy[1] - e.y);
                if (dxy > 1e-9 && dxy <= stay && am_profile_link(cutp, &T0, etol, e.x, e.y, tex, tey, c.xy[0], c.xy[1], tsx, tsy, plr, stay, z, p->feed)) nlink[0]++;
                else if (dxy > 1e-9) mv(cutp, 0, c.xy[0], c.xy[1], z, p->feed);
            }
            if (!(i == 0 && k == 0)) {
                V3 e = lastp(cutp);
                /* the arriving tangent at E (FUN_18027ad40 with param 0: the piece ending there) */
                double tex = 0, tey = 0;
                for (int j = cutp->n - 2; j >= 0; j--) { double ddx = e.x - cutp->m[j].p.x, ddy = e.y - cutp->m[j].p.y, l = hypot(ddx, ddy);
                    if (l > 1e-9) { tex = ddx / l; tey = ddy / l; break; } }
                am_enter_at(&c, e.x, e.y, adv);
                double tsx = c.xy[2] - c.xy[0], tsy = c.xy[3] - c.xy[1], tl = hypot(tsx, tsy);
                if (tl > 0) { tsx /= tl; tsy /= tl; }
                double dxy = hypot(c.xy[0] - e.x, c.xy[1] - e.y);
                if (dxy < 1e-9) { }                                          /* FUN_1801adee0: end = start, no link */
                else if (dxy <= stay && am_profile_link(cutp, &T0, etol, e.x, e.y, tex, tey, c.xy[0], c.xy[1], tsx, tsy, plr, stay, z, p->feed)) nlink[0]++;
                else if (dxy <= stay || (prev.n && am_loops_dist(&prev, &c) <= stay)) {
                    /* FUN_1801ae2d0 / FUN_1801ae890 (a profile link between the loops' closest points, or via a third fragment, within
                       LinkMaxStayOnSurface) are NOT DECODED: SAFE neutral link (ours) - a straight feed at the level when it stays in the
                       tool-centre region, else up to the feed plane (z NAN = the feed plane, filled in per level below), across, down at the
                       plunge feed. (When neither distance is within LinkMaxStayOnSurface those cannot succeed: their paths are longer -
                       inference.) */
                    nlink[2]++;
                    if (seg_inside(&Tlink, e.x, e.y, c.xy[0], c.xy[1])) mv(cutp, 0, c.xy[0], c.xy[1], z, p->feed);
                    else { mv(cutp, 1, e.x, e.y, NAN, 0); mv(cutp, 1, c.xy[0], c.xy[1], NAN, 0); mv(cutp, 0, c.xy[0], c.xy[1], z, plunge); }
                } else {
                    /* the retract and ramp re-entry (FUN_1801aa2a0 hk l.17458-17500 with EnableZProfileRamp on - its default "true", registered by FUN_1803b6e50 hl l.16829-16864 from the CAreaClearanceLinkingPlan ctor FUN_1803b5160 hl l.16278; mckernel writes no EnableZProfileRamp: the DLL oracle's Area
                       Clearance links re-enter with a ramp): the helix first (ProfileRampStyle 0 -> FUN_1801ac1c0), else the profile ramp onto
                       this pass ending at its entry point (oracle: the ramp lies on the target pass). The retract's form in the NCI (McHmm: up
                       0.1 at feed, to LinkSafeZ, across, down) is mcmill FUN_1802abad0's translation - NOT DECODED: ours, up to the feed plane
                       and across at rapid as the first approach. A target whose diameter is below MinProfileRampDiameter: FUN_1801af630's other
                       candidate is NOT DECODED - SAFE plunge (ours). */
                    mv(cutp, 1, e.x, e.y, NAN, 0);
                    int done = 0;
                    if (helix) {
                        double cx, cy; int ccw;
                        int h = am_helix_find(&T0, &c, hr, mm, &cx, &cy, &ccw, op->error, sizeof op->error);
                        if (h < 0) { free(c.xy); free(prev.xy); area_mill_passes_free(&ps); cl_free(&Tlink); cl_free(&T0); return 0; }
                        if (h > 0) {
                            if (!am_helix_emit(cutp, c.xy[0], c.xy[1], cx, cy, hr, ccw, z0, z, ang, mm, plunge, 1, op->error, sizeof op->error)) {
                                free(c.xy); free(prev.xy); area_mill_passes_free(&ps); cl_free(&Tlink); cl_free(&T0); return 0; }
                            done = 1;
                        }
                    }
                    if (!done) {   /* FUN_1801ab9a0 -> FUN_1801af630 (area_mill.md 11.29): the ramp on the target or on the pass it picks, then the
                                      kind-4 link from that ramp's end P to S (FUN_1801aa2a0; a failed profile link: the straight move, SAFE as above) */
                        int ti = -1, fi = -1; for (int q = 0; q < nca; q++) { if (cand[q] == &ps.p[i].loops.p[k]) ti = q; if (pi >= 0 && cand[q] == &ps.p[pi].loops.p[pk]) fi = q; }
                        AmPickCtx lc = { &T0, etol, plr, stay, z, c.xy[0], c.xy[1], cand, &c };
                        double qx, qy; int r = area_mill_ramp_pick(cand, nca, ti, fi, c.xy[0], c.xy[1], p->am_min_ramp_dia, stay, am_pick_link, &lc, &qx, &qy);
                        if (r == ti) am_ramp2d(cutp, &c, z0, z, R, ang, plunge, 1);
                        else {
                            CPath w = { malloc(sizeof(double) * 2 * cand[r]->n), cand[r]->n }; memcpy(w.xy, cand[r]->xy, sizeof(double) * 2 * w.n);
                            rotate_to(&w, qx, qy); am_ramp2d(cutp, &w, z0, z, R, ang, plunge, 1);
                            double tex, tey, tsx, tsy; am_loop_dir_at(&w, qx, qy, &tex, &tey); am_loop_dir_at(&c, c.xy[0], c.xy[1], &tsx, &tsy);
                            double dq = hypot(c.xy[0] - qx, c.xy[1] - qy);
                            if (dq > 1e-9 && !am_profile_link(cutp, &T0, etol, qx, qy, tex, tey, c.xy[0], c.xy[1], tsx, tsy, plr, stay, z, p->feed)) mv(cutp, 0, c.xy[0], c.xy[1], z, p->feed);
                            free(w.xy);
                        }
                        done = 1;
                    }
                    if (done) nlink[1]++;
                }
            }
            cut_loop(cutp, &c, z, p->feed);
            free(prev.xy); prev = c; pi = i; pk = k;
        }
        free(prev.xy);
    }
    if (getenv("MCAM_AREA_LINKS")) fprintf(stderr, "area links: profile %d, ramp re-entry %d, SAFE (NOT DECODED) %d, SAFE plunge %d\n", nlink[0], nlink[1], nlink[2], nlink[3]);
    cl_free(&Tlink); cl_free(&T0); free(cand);
    area_mill_passes_free(&ps);
    return 1;
}
static int gen_area_hmm(const McamFile *f, CamOp *op, MB *b) {
    if (hst_refused(f, op)) return 0;
    CamParams *p = &op->p;
    double R = p->tool_dia / 2, tol = fmax(p->tol, p->tool_dia * 0.002), ztop;
    /* the machining region: closed chains minus the avoidance chains (as gen_dynamic builds it) */
    /* entry chains (role 5) are not machining chains: PrepareChains keeps them in their own list this+0x20 (mcmill_hst2d.c l.6150-6159) */
    CamOp mop = *op; Chain *mch = malloc(sizeof(Chain) * (op->nchains + 1)); mop.nchains = 0;
    for (int i = 0; i < op->nchains; i++) if (hst_role(&op->chains[i]) != 5) mch[mop.nchains++] = op->chains[i];
    mop.chains = mch;
    /* the machining regions: PackageChains' list, a bound per chain whatever lies in it (facing_regions: an open chain closed by its line; the
       run order: highest z first, the list order - the reverse chain order - within a z), cut by the containment chains (hst_contain) */
    double tolP, *Zr = NULL, zbase = 0, rrate; int *Lp = NULL, contained = 0; HstLink lk;
    { uint32_t rn = 0; uint8_t *rec = hst_record(f, p, NULL, &rn); tolP = rdd_rec(rec, rn, 0x1288); if (tolP < 1e-12) tolP = mcam_is_metric(f) ? 0.025 : 0.001;
      rrate = rdd_rec(rec, rn, 0x388);
      lk = (HstLink){ hst_ht_byte(p, rec, rn, 0x179), hst_ht_byte(p, rec, rn, 0x319), hst_ht_byte(p, rec, rn, 0x1a9), rrate }; free(rec); }
    dyn_ents_clear();
    CPaths outs = facing_regions(f, &mop, tolP, &Zr, &zbase, &Lp, NULL); McceBnd *rpiece = NULL;
    if (!outs.n) { cl_free(&outs); free(Zr); free(Lp); free(mch); snprintf(op->error, sizeof op->error, "needs closed chains"); return 0; }
    if (!hst_contain(f, &mop, tolP, tol, &outs, &Zr, &Lp, &contained, 0, &rpiece, NULL)) {
        memcpy(op->error, mop.error, sizeof op->error); dyn_ents_clear(); cl_free(&outs); free(Zr); free(Lp); free(mch); return 0; }
    if (!outs.n) { dyn_ents_clear(); cl_free(&outs); free(Zr); free(Lp); free(mch); snprintf(op->error, sizeof op->error, "no machining region inside the containment chains"); return 0; }
    double *Otop = malloc(sizeof(double) * (size_t)(outs.n + 1)); outer_pockets(&outs, Zr, Lp, tolP, mcam_is_metric(f), Otop); free(Lp);
    CPaths raw = chain_paths(f, &mop, 1, &ztop), region = cl_union_evenodd(&raw); cl_free(&raw);
    double hintx = 0, hinty = 0; int hint = am_entry_hint(f, op, &hintx, &hinty);
    if (hint && !cam_op_top(p)) { dyn_ents_clear(); cl_free(&outs); free(Zr); free(Otop); cl_free(&region); free(mch); snprintf(op->error, sizeof op->error, "Area Mill entry point with a tool plane other than Top (FUN_1802b8d50's world_to_2d in the active view) is not ported here; not generated"); return 0; }
    double zav; CPaths av = chain_paths(f, &mop, 2, &zav);
    /* the model McHmm runs on (area_mill.md 11.44 / 11.50): the machining region in by the wall stock, each avoidance chain an island block out by it
       (am_bounds), one McHmm run per piece of the region: PackageSomething mm l.470380-470450 takes the pieces from its list one by one (vtable +0x10
       = the machining piece, +0x18 = the rest of the list: the later pieces, then the islands; +8 = the run). The later pieces lie outside the piece,
       so they are left out of its model here. One chain crossing itself: the even-odd region as before (ours; Mastercam's
       CheckPockBoundsForSelfOverlap stops there, hst2d l.1463). */
    int one = 0; for (int i = 0; i < mop.nchains; i++) if (mop.chains[i].closed && !mop.chains[i].avoid && hst_role(&mop.chains[i]) == 0) one++;
    int odd = outs.n == 1 && one == 1 && !contained && (region.n != 1 || cl_area(&region.p[0]) <= 0);
    CPaths preg, pisl; int *src = NULL, exact = !odd && am_bounds(f, &mop, &outs, contained ? 0.0 : p->stock_xy, 0, tol, &preg, &pisl, &src);   /* contained: base+0x5a, PackageSomething l.5710 */
    dyn_ents_clear();
    if (!exact && !odd) { cl_free(&outs); free(Zr); free(Otop); cl_free(&av); cl_free(&region); free(mch); snprintf(op->error, sizeof op->error, "needs closed chains"); return 0; }
    /* each region's heights: FUN_1802ca790 mm l.486527 (as gen_dynamic_mcce): depth / top incremental on its bound's z; inside another region: the top
       is that one's z (HasOuterPocket, outer_pockets); the incremental clearance / retract move with the top */
    CamParams base = *p, *prm = malloc(sizeof(CamParams) * (size_t)outs.n); int nout = outs.n;
    for (int r = 0; r < nout; r++) {
        CamParams pr = base;
        pr.final_z = base.dep_inc ? Zr[r] + (base.final_z - base.dep_cz) : base.final_z;
        pr.top_z = base.top_inc ? Zr[r] + (base.top_z - base.dep_cz) : base.top_z;
        if (!isnan(Otop[r])) pr.top_z = Otop[r];
        double dt = pr.top_z - base.top_z;
        if (base.ht_inc & 1) pr.clearance = base.clearance + dt;
        if ((base.ht_inc & 2) && base.retract_z > -1e29) pr.retract_z = base.retract_z + dt;
        prm[r] = pr;
    }
    cl_free(&outs); free(Zr); free(Otop);
#define AM_FREE2() do { free(prm); *p = base; } while (0)
    if (exact && !preg.n) { AM_FREE2(); cl_free(&pisl); cl_free(&av); cl_free(&region); free(src); free(mch); snprintf(op->error, sizeof op->error, "the tool does not fit (D%.3f)", p->tool_dia); return 0; }
    CPaths wreg = { 0 }, wisl = { 0 };
    if (!exact) {
        wreg = fabs(p->stock_xy) > 1e-9 ? cl_offset_nz(&region, -p->stock_xy, tol * 0.25) : cl_bool(&region, NULL, 0);
        if (av.n) { CPaths au = cl_union_evenodd(&av); wisl = fabs(p->stock_xy) > 1e-9 ? cl_offset_nz(&au, p->stock_xy, tol * 0.25) : cl_bool(&au, NULL, 0); cl_free(&au); }
    }
    int np = exact ? preg.n : 1; MB *cuts = calloc((size_t)np, sizeof(MB)); int ngood = 0;
    for (int k = 0; k < np; k++) {
        CPaths rg = { 0 }, wr = wreg, wi = wisl; double toff = R + p->stock_xy;
        CPaths bx = exact ? (CPaths){ &preg.p[k], 1 } : region;   /* LinkStartX / Y's default: the box of the model's last layer = the run's piece */
        if (exact) { CPaths one = { &preg.p[k], 1 }; CPath c0 = { malloc(sizeof(double) * 2 * (size_t)one.p[0].n), one.p[0].n };
            memcpy(c0.xy, one.p[0].xy, sizeof(double) * 2 * (size_t)c0.n); wr.p = malloc(sizeof(CPath)); wr.p[0] = c0; wr.n = 1;
            wi.p = calloc((size_t)pisl.n + 1, sizeof(CPath)); wi.n = pisl.n;
            for (int q = 0; q < pisl.n; q++) { wi.p[q].n = pisl.p[q].n; wi.p[q].xy = malloc(sizeof(double) * 2 * (size_t)pisl.p[q].n); memcpy(wi.p[q].xy, pisl.p[q].xy, sizeof(double) * 2 * (size_t)pisl.p[q].n); }
            toff = R; }
        if (exact) { if (pisl.n) { CPaths iu = cl_bool(&pisl, NULL, 0); rg = cl_bool(&bx, &iu, 2); cl_free(&iu); } else rg = cl_bool(&bx, NULL, 0); }
        else if (av.n) { CPaths au = cl_union_evenodd(&av); rg = cl_bool(&region, &au, 2); cl_free(&au); }
        else rg = cl_bool(&region, NULL, 0);
        double rcx = 0, rcy = 0;
        {
        double x0 = 1e300, y0 = 1e300, x1 = -1e300, y1 = -1e300;
        for (int i = 0; i < bx.n; i++) for (int k = 0; k < bx.p[i].n; k++) {
            x0 = fmin(x0, bx.p[i].xy[2 * k]); x1 = fmax(x1, bx.p[i].xy[2 * k]);
            y0 = fmin(y0, bx.p[i].xy[2 * k + 1]); y1 = fmax(y1, bx.p[i].xy[2 * k + 1]); }
        if (x0 <= x1) { rcx = (x0 + x1) / 2; rcy = (y0 + y1) / 2; }
    }
        char e0[sizeof op->error]; memcpy(e0, op->error, sizeof e0);
        *p = prm[src ? src[k] : 0];
        double tbox[4]; CPaths tfree = am_troch_model(&wr, &wi, 0, tbox);
        int gen = am_gen_run(f, op, rg, toff, wr, wi, rcx, rcy, hint, hintx, hinty, &cuts[k]);
        *p = base;
        if (gen) gen = am_troch_apply(f, op, &cuts[k], &tfree, 0, R, tbox);   /* Trochoidal Motion (am_troch_op.c) */
        cl_free(&tfree);
        if (gen) ngood++;
        else { free(cuts[k].m); cuts[k].m = NULL; cuts[k].n = 0;
            /* a piece the tool does not fit in: McHmm runs with no moves and no error (DLL: buckle-v10's model with D 20 / 40 / 200), so its file exists
               (mccore run_mchutl_coreareamill_ext 0x1805978f0) and FUN_1802abad0 translates nothing: the piece is left out. Another refusal: the op's
               (a failed work item stops the op: FUN_1802b9580 mm l.474830 -> FUN_1802b9370) */
            if (strncmp(op->error, "the tool does not fit", 21) && strncmp(op->error, "no Area Clearance passes", 24)) { ngood = 0; break; }
            if (k + 1 < np || ngood) { char e1[sizeof op->error]; memcpy(e1, op->error, sizeof e1); memcpy(op->error, e0, sizeof e0); if (k + 1 == np && !ngood) memcpy(op->error, e1, sizeof e1); } }
    }
    cl_free(&region); cl_free(&av); free(mch); if (exact) { cl_free(&preg); cl_free(&pisl); }
    if (!ngood) { AM_FREE2(); for (int k = 0; k < np; k++) free(cuts[k].m); free(cuts); free(src); return 0; }
    /* depth cuts: each machining chain's runs at the first level, then the copies (FUN_1802b11f0, see am_gen_run) of all of them */
    CamParams pp = base; double dp = 0, endc = base.clearance; int have = 0;
    for (int g = 0; g < np; ) {
        int ge = g + 1; while (ge < np && src && src[ge] == src[g]) ge++;
        const CamParams *pr = &prm[src ? src[g] : 0];
        double zl[200]; int nr_dc = 1; double st_dc = 0; int nz = hst_depths(pr, zl, 200, &nr_dc, &st_dc);
        double d = 0;
        for (int lv = 0; lv < nz; lv++) {
            CamParams pn = *pr;
            if (lv) { d += lv - 1 < nr_dc - 1 ? st_dc : p->mc_depth_fs;
                /* the copy's header top = the copy before's depth (FUN_1802bb260: +0x18 = depth - the last d); the incremental heights with it */
                double dt = zl[lv - 1] - pr->top_z; pn.top_z = zl[lv - 1];
                if (pn.ht_inc & 1) pn.clearance += dt;
                if ((pn.ht_inc & 2) && pn.retract_z > -1e29) pn.retract_z += dt; }
            g0_top(b, pr->top_z);
            for (int k = g; k < ge; k++) if (cuts[k].n) { am_emit_run(b, &cuts[k], zl[0], d, &pn, zl[lv], base.top_z, &lk, &pp, &dp, &have); endc = pr->clearance; }
        }
        g = ge;
    }
    if (b->n) { V3 e = lastp(b); mv(b, 1, e.x, e.y, endc, 0); }
    free(prm);
#undef AM_FREE2
    for (int k = 0; k < np; k++) free(cuts[k].m);
    free(cuts); free(src);
    return 1;
}

/* ===================================================================================================================== Core Roughing
 * Area Mill with "From outside" (record 0x1567 = 1 -> hmmCoreAreaMillDat mode 0, formats/area_mill.md 2 / 11.10): mckernel's macro runs
 * McHmm's Core Roughing Passes plan 0x1460 on ("ConstraintBoundaries" = the Silhouette Boundary plan 0x140b of the model, "Surfaces"),
 * then the Core Roughing Linking plan 0x1461 (mk l.83443-83565). The pass GEOMETRY is decoded (hp = decomp/hmm_pass0.c, hz =
 * decomp/hmm_zplan.c; Ghidra ghidra_hmm DecompAt dumps 2026-12-10 cited by address, formats/area_mill.md 11.11):
 * 1. The region box. The passes evaluator's boundary toolbox (Eva +0x118, read by the slice FUN_1803fb4f0 hz l.1102-1276) is made by
 *    EvaMachBoundaryBasePlan's ctor FUN_1802e9de0 (called from EvaMachLocBasePlan's ctor FUN_1802f2340) from FUN_1802e9fb0 (hp l.2667):
 *    for a plan of type 0x1460 it takes the ConstraintBoundaries plan's "Boundaries" (0x1b44) collection = the silhouette curves, its box
 *    (+0x58 .. +0x70), and returns a new rectangle collection [xmin - Ex W, xmax + Ex W] x [ymin - Ey H, ymax + Ey H] (hp l.2995-3010:
 *    Ex / Ey = CoreRoughingExpansionX / Y 0x1ed4 / 0x1ed5, W / H the box size). The tool centre may go anywhere in it where it does not
 *    gouge the model: in the 2D model (no frame in mode 0: mm l.459615-459650 builds the frame for mode 1 only) that is everywhere
 *    except the island layers (written at level + 2 tol, FUN_18029d3e0 mm l.456047-456063) grown by the tool radius.
 * 2. The passes: the Area Clearance positions on that region, one chain per boundary loop until they merge (rule 3, area_mill_passes_loops;
 *    EvaCoreRoughingPassesPlan's ctor FUN_1800c7b80 sets Eva +0xff0, so
 *    FUN_1803fabf0 hz l.880 runs pass kind 2: formats/hst3d_port_plan.md 9 item 2).
 * 3. The trim. With EnableTrimToBoundaries (0x1b3f) the slice FUN_1803fb4f0 (hz l.1138-1143) calls FUN_1802ef450 (hp l.3314): for plan
 *    0x1460 the trim boundary = CoreRoughingTrimBoundaries (0x1d65) when given (the 2D macro gives none), else the EvaToolBoxBoundaries of
 *    the ConstraintBoundaries plan's "Boundaries" (the silhouette) offset by CoreRoughingTrimOffset (0x1d64) on the weave (FUN_1802efdd0:
 *    FUN_180131810 fibres at that radius, outward for a positive value, boundaries extracted by FUN_180124580), stored as EvaToolBoxFrags
 *    at Eva +0x120 (hp l.3770-3785). The pass writer FUN_18040dc80 (hz l.13397-13409) classifies the passes' fibres against +0x120 instead
 *    of the constraint toolbox +0x108 when 0x1b3f is set: the passes are kept inside the trim boundary.
 *    EnableTrimToBoundaries' default: its registration is not found (FindImm 0x1b3f: readers and the name registry FUN_1800ab4b0 only;
 *    FUN_18013a050 reads it through the plan's value list FUN_180388fc0). MEASURED with the DLL (tools/hmm_area_oracle.py --core, scratch
 *    2026-12-10): the macro's run equals P:EnableTrimToBoundaries=true and not =false (untrimmed: the passes fill the expanded box) - so
 *    on this path it is true.
 *    CoreRoughingTrimOffset: the macro writes D/2 - 10 tol when > the system tol (mk l.83339-83349); else the plan default
 *    max(0.0, (MaxOffset - ToolFlatRadius)) (FUN_1803132a0 hp l.1497-1508) - ToolFlatRadius's value on this path is not traced: refused.
 * 4. CoreRoughingExpansionX / Y: mcmill's FUN_1802a9c60 from the layer boxes (area_mill.c area_mill_core_expansion); layers = one per
 *    island bound (the avoidance chains) then the machining region (FUN_18029d3e0 mm l.456047-456074).
 * NOT DECODED: the Core Roughing linker 0x1461 (EvaGeneralLinkerPlan FUN_1803a0c50 with +0x1058 = 4: FUN_18039dc40 hl l.5432-5478
 *    extends its toolbox by CoreRoughingExtensionOffset 0x1d66 into CoreRoughingExtensionBoundaries 0x1d67; the order of the pieces,
 *    the plunges outside the trim, the lead arcs) - so the op is not generated (gen_dynamic); this geometry is printed by cam_cli
 *    `areacore` and checked against the DLL (tools/tests/areacore_oracle.sh).
 * Ours: exact polygon offsets where McHmm samples on its weave (MachWeaveResolution; the DLL's boundaries sit ~0.005 mm off, as in
 * mode 1); the clip is exact; pieces no longer than the chord tolerance are dropped (the DLL writes one-point pieces where a pass
 * touches the trim). */
typedef struct {
    double ex, ey;                 /* CoreRoughingExpansionX / Y */
    double mb[4];                  /* the model's own box (the Surfaces extents: the first piece's reference, 11.14) */
    double sb[4], bx[4];           /* the silhouette box, the region box (xmin, ymin, xmax, ymax) */
    double trim_off;               /* CoreRoughingTrimOffset */
    CPaths trim;                   /* the trim region */
    AreaMillPasses ps;             /* the passes on the region (inner first, area_mill_passes) */
    CPaths pieces; double *piece_t;   /* the passes kept inside the trim: open polylines (a whole loop: first point repeated at the end) */
    int *piece_id, *piece_below;      /* the piece's pass's id / below (AreaMillPass: the chain prerequisites, area_mill.md 11.63) */
    int *piece_pass;                  /* the piece's pass (index into ps): its xbelow - a merge pass's further chain predecessors (11.74) */
    CPaths T0;                     /* the tool-centre region (the box minus the islands grown by R): the kind-4 links' region test */
    CPaths ext;                    /* CoreRoughingExtensionBoundaries 0x1d67: the silhouette offset by CoreRoughingExtensionOffset */
    double ext_off;                /* CoreRoughingExtensionOffset 0x1d66 */
    int **piece_arc; double *arcc;    /* piece_arc[i][v]: the arc (its centre arcc[2 a], the radius from the vertices) the span v -> v + 1 lies on, -1 a line: our chords
                                         are the arc's, the exact arc is used where a point on it is taken (the trim's crossings, the entry) and written (11.91) */
    CPath pe;                      /* the passes' line / arc ends (our passes are chorded): FUN_18001d060's candidates (11.78) */
} AmCore;

static void am_core_free(AmCore *c) { if (c->piece_arc) for (int i = 0; i < c->pieces.n; i++) free(c->piece_arc[i]); free(c->piece_arc); free(c->arcc); cl_free(&c->trim); area_mill_passes_free(&c->ps); cl_free(&c->pieces); free(c->piece_t); free(c->piece_id); free(c->piece_below); free(c->piece_pass); free(c->pe.xy); cl_free(&c->T0); cl_free(&c->ext); memset(c, 0, sizeof *c); }

static void am_box(const CPath *c, double b[4]) {
    for (int k = 0; k < c->n; k++) { double x = c->xy[2 * k], y = c->xy[2 * k + 1];
        if (x < b[0]) b[0] = x; if (y < b[1]) b[1] = y; if (x > b[2]) b[2] = x; if (y > b[3]) b[3] = y; }
}
/* the open polyline ln kept inside the region tr (exact: every segment cut at its crossings with tr's edges, the parts whose midpoint is
   inside kept and joined). Not cl_clip_open: Clipper 6's open-path clip returned overlapping pieces on horizontal runs with collinear
   vertices (c5 with 0.5 mm wall stock: a pass y = 52.27 with a vertex at x = 40 came back as -2.31..40 and -2.31..82.31; 11.74). */
/* the span p -> q of an arc about c (below a half turn): its start angle, signed sweep and radius; and the point at u of it (c NULL: the line) */
static void am_span_arc(const double *p, const double *q, const double *c, double *a0, double *sw, double *r) {
    double ux = p[0] - c[0], uy = p[1] - c[1], vx = q[0] - c[0], vy = q[1] - c[1];
    *r = hypot(ux, uy); *a0 = atan2(uy, ux); *sw = atan2(ux * vy - uy * vx, ux * vx + uy * vy);
}
static void am_span_pt(const double *p, const double *q, const double *c, double u, double *o) {
    if (u <= 0) { o[0] = p[0]; o[1] = p[1]; return; }
    if (u >= 1) { o[0] = q[0]; o[1] = q[1]; return; }
    if (!c) { o[0] = p[0] + (q[0] - p[0]) * u; o[1] = p[1] + (q[1] - p[1]) * u; return; }
    double a0, sw, r; am_span_arc(p, q, c, &a0, &sw, &r); o[0] = c[0] + r * cos(a0 + sw * u); o[1] = c[1] + r * sin(a0 + sw * u);
}
/* sa[v] = the arc of span v (NULL: lines only), centres arcc; *oa = the kept pieces' (one array per piece) */
static CPaths am_core_clip(const CPath *ln, const int *sa, const double *arcc, const CPaths *tr, int ***oa) {
    CPaths out = { NULL, 0 }; int cap = 0, open = 0;
    int tcap = 4; double *ts = malloc(sizeof(double) * tcap);
    *oa = NULL;
    for (int v = 0; v + 1 < ln->n; v++) {
        const double *P = &ln->xy[2 * v], *Q = P + 2, *C = sa && sa[v] >= 0 ? arcc + 2 * sa[v] : NULL;
        double ax = P[0], ay = P[1], dx = Q[0] - ax, dy = Q[1] - ay, l = hypot(dx, dy), a0 = 0, sw = 0, r = 0;
        if (!(l > 0)) continue;
        if (C) am_span_arc(P, Q, C, &a0, &sw, &r);
        int nt = 0; ts[nt++] = 0; ts[nt++] = 1;
        for (int q = 0; q < tr->n; q++) for (int k = 0; k < tr->p[q].n; k++) {
            const double *a = &tr->p[q].xy[2 * k], *b = &tr->p[q].xy[2 * ((k + 1) % tr->p[q].n)];
            double ex = b[0] - a[0], ey = b[1] - a[1], cand[2]; int nc = 0;
            if (C) {                                                         /* the circle against the edge */
                double fx = a[0] - C[0], fy = a[1] - C[1], A = ex * ex + ey * ey, B = fx * ex + fy * ey, D = B * B - A * (fx * fx + fy * fy - r * r);
                if (!(A > 0) || D < 0) continue;
                for (int s = -1; s <= 1; s += 2) {
                    double w = (-B + s * sqrt(D)) / A; if (w < 0 || w > 1) continue;
                    double ux = fx + w * ex, uy = fy + w * ey, c0 = cos(a0), s0 = sin(a0), an = atan2(c0 * uy - s0 * ux, c0 * ux + s0 * uy);   /* from the span's start */
                    cand[nc++] = an / sw;
                }
            } else {
                double den = dx * ey - dy * ex;
                if (fabs(den) < 1e-14 * l * hypot(ex, ey)) continue;             /* parallel */
                double t = ((a[0] - ax) * ey - (a[1] - ay) * ex) / den, w = ((a[0] - ax) * dy - (a[1] - ay) * dx) / den;
                if (w < 0 || w > 1) continue;
                cand[nc++] = t;
            }
            for (int h = 0; h < nc; h++) {
                double t = cand[h]; if (t <= 0 || t >= 1) continue;
                if (nt == tcap) ts = realloc(ts, sizeof(double) * (tcap *= 2));
                int z = nt++; while (z > 0 && ts[z - 1] > t) { ts[z] = ts[z - 1]; z--; }
                ts[z] = t;
            }
        }
        for (int k = 0; k + 1 < nt; k++) {
            double t0 = ts[k], t1 = ts[k + 1], m[2], s[2], e[2];
            if ((t1 - t0) * l < 1e-12) continue;
            am_span_pt(P, Q, C, (t0 + t1) / 2, m); am_span_pt(P, Q, C, t0, s); am_span_pt(P, Q, C, t1, e);
            if (!in_region(tr, m[0], m[1])) { open = 0; continue; }
            if (!open) {
                if (out.n == cap) { cap = cap ? 2 * cap : 8; out.p = realloc(out.p, sizeof(CPath) * cap); *oa = realloc(*oa, sizeof(int *) * cap); }
                CPath *c = &out.p[out.n]; c->n = 1; c->xy = malloc(sizeof(double) * 2); c->xy[0] = s[0]; c->xy[1] = s[1]; (*oa)[out.n++] = NULL; open = 1;
            }
            CPath *c = &out.p[out.n - 1]; int **ia = &(*oa)[out.n - 1];
            c->xy = realloc(c->xy, sizeof(double) * 2 * (c->n + 1)); *ia = realloc(*ia, sizeof(int) * (c->n + 1));
            (*ia)[c->n - 1] = sa ? sa[v] : -1;
            c->xy[2 * c->n] = e[0]; c->xy[2 * c->n + 1] = e[1]; c->n++;
        }
    }
    free(ts);
    return out;
}

/* region = the machining region's loops (one closed chain), avoid = the island loops; D, stock; mn / mx = the macro's MinOffset /
   MaxOffset; r1590 / r1598 = the record's (FUN_1802a9d80 reads those, not the replaced ones); tol_op = record 0x1288 (or its default),
   arc_tol for the offsets; unit = part units per mm; systol = the system tolerance. 1 = done, 0 = err */
static int am_core_geometry0(const CPaths *region, const CPaths *avoid, double D, double rc, double stock, double mn, double mx, double r1590, double r1598,
                             double tol_op, double arc_tol, double unit, double systol, AmCore *o, char *err, size_t errn);
/* McHmm's Core Roughing pass chain on the weave (cam3d_finish.c, included after this file) */
int cam_core_vor(const double *tri, int ntri, const double *box, double D, double Rc, double steptol, double z, double mn, double mx, double u,
                 double arc_tol, AreaMillPasses *ps, CPath *pe, int ***parc, double **arcc, char *err, int nerr);
int cam_core_mesh_stl(const char *stl, double **tri, int *ntri);
void cam_core_mesh_layers(const CPaths *islands, const CPaths *region, double u, double **tri, int *ntri);
int cam_core_bound(int kind, const CPaths *in, double r, double D, double Rc, double steptol, double u, double chord, CPaths *out);
static int am_core_geometry(const CPaths *region, const CPaths *avoid, double D, double rc, double stock, double mn, double mx, double r1590, double r1598,
                            double tol_op, double arc_tol, double unit, double systol, AmCore *o, char *err, size_t errn) {
    memset(o, 0, sizeof *o);
    if (!region->n) { snprintf(err, errn, "needs closed chains"); return 0; }
    /* stock to leave on walls (record 0x2e0 = CHST2DProcess +0x150) - applied by mcmill to the layers, McHmm gets ToolThicknessXY / Z = 0
       (area_mill.md 11.67): PackageSomething (mm l.470091-470110, dis 1802b22e0-1802b2396) d = ComputeOffsetsAtDepth's first value (the
       stock; x -1 only with +0x16c, set by an open chain - refused here) + CHST2DStandard vtable +0x38 FUN_1802a70c0 (dis 1802a70c0: xorps
       xmm0; ret = 0.0), x -1 only with base+0x5b / 0 with base+0x5a (containment / open chains - refused here) -> d = +s; the islands get
       the second value (xmm3 at 1802b2364) = s; then FUN_1801ac7e0 (decomp/mcmill_hst2d.c l.17164; |v| <= 1e-12 unchanged, l.17192 /
       l.17326) with record 0x1567 = 1 (op +0x14ff) and style 1 (op +0x11c0 != 2):
       s > 0: the region MCCECalcOffset(1, s, region, 0x101), the largest piece kept (l.17427-17476) - grown (mcce_dyn.c mcce_wall_region,
              "(d > 0) == from_out", DLL-checked there); each island MCCECalcOffset(1, s, island, 0x101) (l.17281-17321) - grown
              (mcce_grow_islands, the DLL's own offset measured, mcce_dyn.c);
       s < 0: the region's dummy box FUN_1801abf80 + MCCECalcOffset(|s|), every piece but the box kept (l.17372-17420) - inset by |s|;
              each island the same (l.17194-17278) - inset by |s|.
       Both by the port of MCCECalcOffset (mcce_wall_region / mcce_grow_islands) on the loops' lines, the arcs then chorded as the layer file's
       (FUN_1802a1670: am_bnd_poly, record 0x1288) - 11.91. gen_area_core's chains come here already offset (am_bounds, on their own entities). */
    CPaths reg_s = { 0 }, av_s = { 0 };
    if (fabs(stock) > 1e-12) {
        CPaths ru = cl_bool(region, NULL, 0);
        for (int i = 0; i < ru.n + avoid->n; i++) {
            int isr = i < ru.n; CPath one = isr ? ru.p[i] : avoid->p[i - ru.n];
            CPath cc = { malloc(sizeof(double) * 2 * (one.n + 1)), one.n }; memcpy(cc.xy, one.xy, sizeof(double) * 2 * one.n);
            if (cl_area(&cc) < 0) reverse_path(&cc);
            McceBnd bd = { cc.xy, cc.n, 0, 0, 0, NULL, NULL }, *bo = NULL; int no = 0;
            bd.ety = malloc(cc.n + 1); bd.ent = calloc(5 * (size_t)cc.n + 1, sizeof(double)); bd.ne = cc.n;
            for (int k = 0; k < cc.n; k++) { int k2 = (k + 1) % cc.n; bd.ety[k] = 'L'; bd.ent[5 * k] = cc.xy[2 * k]; bd.ent[5 * k + 1] = cc.xy[2 * k + 1]; bd.ent[5 * k + 2] = cc.xy[2 * k2]; bd.ent[5 * k + 3] = cc.xy[2 * k2 + 1]; }
            if (isr) mcce_wall_region(stock, 1, tol_op * 0.25, &bd, &bo, &no); else mcce_grow_islands(stock, tol_op * 0.25, &bd, 1, &bo, &no);
            CPaths *t = isr ? &reg_s : &av_s;
            for (int k = 0; k < no; k++) {
                CPath q = am_bnd_poly(&bo[k], tol_op, systol);
                if (q.n < 3) { free(q.xy); continue; }
                if (cl_area(&q) < 0) reverse_path(&q);
                t->p = realloc(t->p, sizeof(CPath) * (size_t)(t->n + 1)); t->p[t->n++] = q;
            }
            hst_bnds_free(bo, no); free(cc.xy); free(bd.ety); free(bd.ent);
        }
        cl_free(&ru);
        if (!reg_s.n) { cl_free(&av_s); snprintf(err, errn, "Area Mill Core Roughing: the machining region vanishes under the wall stock (FUN_1801ac7e0 gives no piece); not generated"); return 0; }
        region = &reg_s; avoid = &av_s; stock = 0;
    }
    if (region->n > 1) { cl_free(&reg_s); cl_free(&av_s); snprintf(err, errn, "Area Mill Core Roughing: the machining region is in several pieces (a negative wall stock splitting it: FUN_1801ac7e0 keeps them all, one work item each, PackageSomething mm l.470153-470200) - NOT PORTED here; not generated"); return 0; }
    int ok = am_core_geometry0(region, avoid, D, rc, stock, mn, mx, r1590, r1598, tol_op, arc_tol, unit, systol, o, err, errn);
    cl_free(&reg_s); cl_free(&av_s);
    return ok;
}

static int am_core_geometry0(const CPaths *region, const CPaths *avoid, double D, double rc, double stock, double mn, double mx, double r1590, double r1598,
                             double tol_op, double arc_tol, double unit, double systol, AmCore *o, char *err, size_t errn) {
    memset(o, 0, sizeof *o);
    int **parc = NULL;
    double R = D / 2;
    /* layers (FUN_18029d3e0): the islands first, the machining region last; their boxes -> the expansion (FUN_1802a9c60) */
    int nl = avoid->n + 1;
    double (*lb)[4] = malloc(sizeof *lb * nl);
    for (int i = 0; i < nl; i++) { lb[i][0] = lb[i][1] = 1e300; lb[i][2] = lb[i][3] = -1e300; }
    for (int i = 0; i < avoid->n; i++) am_box(&avoid->p[i], lb[i]);
    for (int i = 0; i < region->n; i++) am_box(&region->p[i], lb[nl - 1]);
    area_mill_core_expansion((const double (*)[4])lb, nl, nl - 1, D, r1590, r1598, systol, &o->ex, &o->ey);
    free(lb);
    /* the silhouette: the outline of the model = every layer polygon (the floor and the islands); its box */
    CPaths all; all.n = 0; all.p = calloc(region->n + avoid->n + 1, sizeof(CPath));
    for (int i = 0; i < region->n; i++) all.p[all.n++] = region->p[i];
    for (int i = 0; i < avoid->n; i++) all.p[all.n++] = avoid->p[i];
    CPaths sil = cl_bool(&all, NULL, 0);
    if (region->n == 1 && sil.n == 1) {   /* only the machining region's own outline: its vertices as they are (the union rounds them by 2e-6; 11.93) */
        int same = 1; const CPath *a = &sil.p[0], *b = &region->p[0];
        for (int i = 0; i < a->n && same; i++) { same = 0; for (int k = 0; k < b->n && !same; k++) same = hypot(a->xy[2 * i] - b->xy[2 * k], a->xy[2 * i + 1] - b->xy[2 * k + 1]) < 1e-5; }
        if (same && fabs(fabs(cl_area(a)) - fabs(cl_area(b))) < 1e-4) { free(sil.p[0].xy); sil.p[0].n = b->n; sil.p[0].xy = malloc(sizeof(double) * 2 * b->n); memcpy(sil.p[0].xy, b->xy, sizeof(double) * 2 * b->n); }
    }
    free(all.p);                                   /* (borrowed loops) */
    o->mb[0] = o->mb[1] = 1e300; o->mb[2] = o->mb[3] = -1e300;
    for (int i = 0; i < sil.n; i++) am_box(&sil.p[i], o->mb);
    /* McHmm's silhouette is that outline read off a 0.3 mm weave and thinned (plan 0x140b, cam_core_bound kind 0, area_mill.md 11.82): its corners are cut */
    if (!getenv("AREACORE_GRID") && !getenv("AREACORE_SIL0")) { CPaths w; /* the arcs within 2.5e-6 mm: the trim of c4 + 1 mm stock equals the DLL's to 1e-6 (0.0025: 5e-4 off; 11.94) */ if (sil.n && cam_core_bound(0, &sil, 0, D, rc, tol_op, 1.0 / unit, arc_tol * 1e-4, &w)) { cl_free(&sil); sil = w; } }
    o->sb[0] = o->sb[1] = 1e300; o->sb[2] = o->sb[3] = -1e300;
    for (int i = 0; i < sil.n; i++) am_box(&sil.p[i], o->sb);
    if (o->sb[0] > o->sb[2]) { cl_free(&sil); snprintf(err, errn, "needs closed chains"); return 0; }
    double W = o->sb[2] - o->sb[0], H = o->sb[3] - o->sb[1];
    o->bx[0] = o->sb[0] - o->ex * W; o->bx[2] = o->sb[2] + o->ex * W;     /* FUN_1802e9fb0 hp l.2995-3010 */
    o->bx[1] = o->sb[1] - o->ey * H; o->bx[3] = o->sb[3] + o->ey * H;
    /* the tool-centre region: the box minus the islands grown by the tool radius */
    double rect[8] = { o->bx[0], o->bx[1], o->bx[2], o->bx[1], o->bx[2], o->bx[3], o->bx[0], o->bx[3] };
    CPath rp = { rect, 4 }; CPaths box = { &rp, 1 };
    CPaths T0;
    if (avoid->n) {
        CPaths au = cl_union_evenodd(avoid), ag = cl_offset_nz(&au, R + stock, arc_tol);
        T0 = cl_bool(&box, &ag, 2);
        cl_free(&au); cl_free(&ag);
    } else T0 = cl_bool(&box, NULL, 0);
    /* the trim: the silhouette offset by CoreRoughingTrimOffset (round: the weave offset is a distance) */
    o->trim_off = D * 0.5 - tol_op * 10.0;
    /* D/2 - 10 tol <= the system tolerance: the macro writes no 0x1d64 and McHmm's default applies, max(0, MaxOffset - ToolFlatRadius)
       (FUN_1803132a0 hp l.1497-1508) with ToolFlatRadius = D/2 - ToolCornerRadius - DLL-measured (area_mill.md 11.66 item 6: c5 without
       CoreRoughingTrimOffset, MaxOffset 2.7, D 6: corner 1 -> the cuts reach 0.700 past the stock, corner 0.3 -> 0.000) */
    if (!(systol < o->trim_off)) o->trim_off = fmax(0.0, mx - (D * 0.5 - rc));
    if (getenv("AREACORE_GRID") || getenv("AREACORE_TRIM0") || !cam_core_bound(1, &sil, o->trim_off, D, rc, tol_op, 1.0 / unit, arc_tol * 1e-4, &o->trim))   /* on the passes plan's weave (11.82); the arcs cut as arcs within 2.5e-6 mm (11.94) */
        o->trim = cl_offset_nz(&sil, o->trim_off, arc_tol);
    /* CoreRoughingExtensionBoundaries 0x1d67 (FUN_18039dc40 hl l.5432-5478: the trim's source boundaries offset by CoreRoughingExtensionOffset
       on the weave, FUN_1802efdd0); 0x1d66's default max(ToolCutterDiameterAdjusted * 0.55, CoreRoughingTrimOffset) (FUN_1803b89d0 hl
       l.17501-17517; the 2D macro writes no 0x1d66, area_mill.md 11.61 item 3) */
    o->ext_off = fmax(D * 0.55, o->trim_off);
    /* on the linker's 4 mm weave (cam_core_bound kind 2, area_mill.md 11.74 / 11.82); AREACORE_GRID=1 (testing): the round offset of 11.66 */
    if (getenv("AREACORE_GRID")) o->ext = cl_offset_nz(&sil, o->ext_off, arc_tol);
    else if (!cam_core_bound(2, &sil, o->ext_off, D, rc, tol_op, 1.0 / unit, arc_tol * 1e-4, &o->ext)) { cl_free(&sil); cl_free(&T0); am_core_free(o); snprintf(err, errn, "Core Roughing: the extension boundary's weave failed"); return 0; }
    if (getenv("AREACORE_BOUNDS")) { const CPaths *bs[3] = { &sil, &o->trim, &o->ext }; const char *nm[3] = { "sil", "trim", "ext" };   /* (testing) */
        for (int q = 0; q < 3; q++) for (int i = 0; i < bs[q]->n; i++) { fprintf(stderr, "bound %s %d:", nm[q], i); for (int k = 0; k < bs[q]->p[i].n; k++) fprintf(stderr, " %.6f %.6f", bs[q]->p[i].xy[2 * k], bs[q]->p[i].xy[2 * k + 1]); fputc(10, stderr); } }
    cl_free(&sil);
    /* the passes: McHmm's own chain (cam3d_finish.c cam_core_vor, area_mill.md 11.74) on the weave of the model - the oracle's STL (AREACORE_STL,
       testing: the DLL's own input) or the layers of mcmill's model file (cam_core_mesh_layers). AREACORE_GRID=1 (testing): the grid chain
       area_mill_passes_loops of 11.11 item 3 (ours, before 11.74). */
    if (!getenv("AREACORE_GRID")) {
        double *tri = NULL; int ntri = 0; const char *stl = getenv("AREACORE_STL");
        if (stl) { if (!cam_core_mesh_stl(stl, &tri, &ntri)) { cl_free(&T0); am_core_free(o); snprintf(err, errn, "cannot read %s", stl); return 0; } }
        else cam_core_mesh_layers(avoid, region, 1.0 / unit, &tri, &ntri);
        int vok = cam_core_vor(tri, ntri, o->bx, D, rc, tol_op, 0.0, mn, mx, 1.0 / unit, getenv("AREACORE_CH") ? arc_tol * atof(getenv("AREACORE_CH")) : arc_tol, &o->ps, &o->pe, &parc, &o->arcc, err, (int)errn);
        free(tri);
        if (!vok) { cl_free(&T0); area_mill_passes_free(&o->ps); am_core_free(o); return 0; }
    } else if (!area_mill_passes_loops(&T0, mn, mn, mx - mn, 0, arc_tol, unit, &o->ps)) o->ps.n = 0;
    if (!o->ps.n) { cl_free(&T0); am_core_free(o); snprintf(err, errn, "no Core Roughing passes"); return 0; }
    /* each loop in the direction the passes plan writes it: the higher clearance on its left (outer loops ccw, island loops cw; the DLL's
       TAG 1 pieces before FUN_1802ed680's reversal: c2 / c3 / c4 / c6 cw about the island, c5 ccw about the box, area_mill.md 11.64 item 1) */
    for (int i = 0; i < o->ps.n; i++) for (int k = 0; k < o->ps.p[i].loops.n; k++) {
        CPath *c = &o->ps.p[i].loops.p[k];
        int bi = -1; double bl = 0;
        for (int v = 0; v < c->n; v++) { int w = (v + 1) % c->n; double l = hypot(c->xy[2 * w] - c->xy[2 * v], c->xy[2 * w + 1] - c->xy[2 * v + 1]); if (l > bl) { bl = l; bi = v; } }
        if (bi < 0 || bl < 1e-9) continue;
        int w = (bi + 1) % c->n; double dx = (c->xy[2 * w] - c->xy[2 * bi]) / bl, dy = (c->xy[2 * w + 1] - c->xy[2 * bi + 1]) / bl;
        double mxp = (c->xy[2 * w] + c->xy[2 * bi]) / 2, myp = (c->xy[2 * w + 1] + c->xy[2 * bi + 1]) / 2, e = fmin(0.01, bl / 4) * unit;
        double cl = 1e300, cr = 1e300;
        for (int q = 0; q < T0.n; q++) { cl = fmin(cl, path_dist(&T0.p[q], mxp - dy * e, myp + dx * e)); cr = fmin(cr, path_dist(&T0.p[q], mxp + dy * e, myp - dx * e)); }
        if (o->ps.p[i].t == 0) {   /* a boundary loop: on T0's edge within the chords' tolerance, so the distances do not tell the side (e3: the island's loop came out reversed) */
            double w2 = 0.2 * unit; int il = in_region(&T0, mxp - dy * w2, myp + dx * w2), ir = in_region(&T0, mxp + dy * w2, myp - dx * w2);
            if (il != ir) { cl = il; cr = ir; }
        }
        if (cl < cr) {   /* the reversed record keeps its first vertex (the DLL's TAG 1 pass starts at our chain's record start, run the other way: c2, 11.91) */
            reverse_path(c);
            double x0 = c->xy[2 * c->n - 2], y0 = c->xy[2 * c->n - 1];
            memmove(c->xy + 2, c->xy, sizeof(double) * 2 * (c->n - 1)); c->xy[0] = x0; c->xy[1] = y0;
            if (parc) for (int q = 0, r = c->n - 1; q < r; q++, r--) { int h = parc[i][q]; parc[i][q] = parc[i][r]; parc[i][r] = h; }
        }
    }
    o->T0 = T0;
    /* each loop clipped to the trim (as an open polyline from a vertex outside it, so a piece does not split at the loop's seam) */
    int cap = 16; o->pieces.n = 0; o->pieces.p = malloc(sizeof(CPath) * cap); o->piece_t = malloc(sizeof(double) * cap);
    o->piece_id = malloc(sizeof(int) * cap); o->piece_below = malloc(sizeof(int) * cap); o->piece_pass = malloc(sizeof(int) * cap); o->piece_arc = malloc(sizeof(int *) * cap);
    for (int i = 0; i < o->ps.n; i++) for (int k = 0; k < o->ps.p[i].loops.n; k++) {
        const CPath *c = &o->ps.p[i].loops.p[k];
        if (c->n < 2) continue;
        int s = 0;
        for (int v = 0; v < c->n; v++) if (!in_region(&o->trim, c->xy[2 * v], c->xy[2 * v + 1])) { s = v; break; }
        CPath ln = { malloc(sizeof(double) * 2 * (c->n + 1)), c->n + 1 };
        if (getenv("AREACORE_LOOPS")) { fprintf(stderr, "loop %d t %.4f:", i, o->ps.p[i].t); for (int v = 0; v < c->n; v++) fprintf(stderr, " (%.9g %.9g)", c->xy[2 * v], c->xy[2 * v + 1]); fputc(10, stderr); }
        for (int v = 0; v <= c->n; v++) { int w = (s + v) % c->n; ln.xy[2 * v] = c->xy[2 * w]; ln.xy[2 * v + 1] = c->xy[2 * w + 1]; }
        int *la = parc ? malloc(sizeof(int) * c->n) : NULL, **ia = NULL; for (int v = 0; la && v < c->n; v++) la[v] = parc[i][(s + v) % c->n];
        CPaths in = am_core_clip(&ln, la, o->arcc, &o->trim, &ia);
        free(ln.xy); free(la);
        for (int j = 0; j < in.n; j++) {
            double len = 0; for (int v = 1; v < in.p[j].n; v++) len += hypot(in.p[j].xy[2 * v] - in.p[j].xy[2 * v - 2], in.p[j].xy[2 * v + 1] - in.p[j].xy[2 * v - 1]);
            if (len <= arc_tol) { free(in.p[j].xy); free(ia[j]); continue; }
            if (o->pieces.n == cap) { cap *= 2; o->pieces.p = realloc(o->pieces.p, sizeof(CPath) * cap); o->piece_t = realloc(o->piece_t, sizeof(double) * cap);
                o->piece_id = realloc(o->piece_id, sizeof(int) * cap); o->piece_below = realloc(o->piece_below, sizeof(int) * cap); o->piece_pass = realloc(o->piece_pass, sizeof(int) * cap); o->piece_arc = realloc(o->piece_arc, sizeof(int *) * cap); }
            o->piece_arc[o->pieces.n] = ia[j];
            o->piece_id[o->pieces.n] = o->ps.p[i].id; o->piece_below[o->pieces.n] = o->ps.p[i].below; o->piece_pass[o->pieces.n] = i;
            o->piece_t[o->pieces.n] = o->ps.p[i].t; o->pieces.p[o->pieces.n++] = in.p[j];
        }
        free(in.p); free(ia);
    }
    if (parc) { for (int i = 0; i < o->ps.n; i++) free(parc[i]); free(parc); }
    if (!o->pieces.n) { am_core_free(o); snprintf(err, errn, "no Core Roughing passes inside the trim boundary"); return 0; }
    return 1;
}

static void am_core_print(const AmCore *c, FILE *fp) {
    fprintf(fp, "CoreRoughingExpansionX %.6f Y %.6f\nsilhouette box %.4f %.4f %.4f %.4f\nregion box %.4f %.4f %.4f %.4f\nCoreRoughingTrimOffset %.6f\n",
            c->ex, c->ey, c->sb[0], c->sb[1], c->sb[2], c->sb[3], c->bx[0], c->bx[1], c->bx[2], c->bx[3], c->trim_off);
    fprintf(fp, "%d passes, %d pieces\n", c->ps.n, c->pieces.n);
    if (getenv("AREACORE_PASSES")) for (int i = 0; i < c->ps.n; i++) for (int k = 0; k < c->ps.p[i].loops.n; k++) {   /* (the passes before the trim) */
        double b[4] = { 1e300, 1e300, -1e300, -1e300 }; am_box(&c->ps.p[i].loops.p[k], b);
        fprintf(fp, "  pass %d.%d t %.4f x %.3f..%.3f y %.3f..%.3f n %d\n", i, k, c->ps.p[i].t, b[0], b[2], b[1], b[3], c->ps.p[i].loops.p[k].n); }
    for (int i = 0; i < c->pieces.n; i++) {
        double b[4] = { 1e300, 1e300, -1e300, -1e300 }; am_box(&c->pieces.p[i], b);
        const CPath *q = &c->pieces.p[i];
        int closed = q->n > 2 && hypot(q->xy[0] - q->xy[2 * q->n - 2], q->xy[1] - q->xy[2 * q->n - 1]) < 1e-9;
        fprintf(fp, "  piece %d t %.4f x %.3f..%.3f y %.3f..%.3f n %d%s", i, c->piece_t[i], b[0], b[2], b[1], b[3], q->n, closed ? " closed" : "");
        if (getenv("AREACORE_IDS")) { fprintf(fp, " id %d below %d", c->piece_id[i], c->piece_below[i]);
            const AreaMillPass *P = &c->ps.p[c->piece_pass[i]]; for (int q = 0; q < P->nxbelow; q++) fprintf(fp, ",%d", P->xbelow[q]); }
        fputc('\n', fp);
        if (getenv("AREACORE_POINTS")) for (int k = 0; k < q->n; k++) fprintf(fp, "    pt %.6f %.6f\n", q->xy[2 * k], q->xy[2 * k + 1]);
    }
}

/* ===================================================================================================================== Core Roughing links
 * McHmm's general linker with kind +0x1058 = 4 (the Core Roughing Linking plan 0x1461, FUN_1803ab250 hl l.12905; formats/area_mill.md
 * 11.61-11.66). Every rule below is DLL-checked on tools/tests/areacore (c2-c6) - there is no Mastercam NCI with a Core Roughing op in the
 * sample corpus, so mchmm.dll under peloader is the only oracle (tools/tests/areacore_oracle.sh, area_mill.md 11.66). */

/* an open polyline's distance to a point, and its nearest point */
static double am_pl_near(const CPath *c, double x, double y, double *ox, double *oy) {
    double bd = 1e300;
    if (c->n == 1) { if (ox) { *ox = c->xy[0]; *oy = c->xy[1]; } return hypot(c->xy[0] - x, c->xy[1] - y); }
    for (int i = 0; i + 1 < c->n; i++) {
        double ax = c->xy[2 * i], ay = c->xy[2 * i + 1], ex = c->xy[2 * i + 2] - ax, ey = c->xy[2 * i + 3] - ay, l2 = ex * ex + ey * ey;
        double u = l2 > 0 ? ((x - ax) * ex + (y - ay) * ey) / l2 : 0; u = u < 0 ? 0 : u > 1 ? 1 : u;
        double d = hypot(ax + ex * u - x, ay + ey * u - y);
        if (d < bd) { bd = d; if (ox) { *ox = ax + ex * u; *oy = ay + ey * u; } }
    }
    return bd;
}
static int am_pl_closed(const CPath *c) { return c->n > 2 && hypot(c->xy[0] - c->xy[2 * c->n - 2], c->xy[1] - c->xy[2 * c->n - 1]) < 1e-9; }
/* FUN_1803a2e90 (hl l.8654-8890): the nearest point of the extension boundaries (every fragment's FUN_18027a590, the least d^2) */
static void am_ext_near(const CPaths *ext, double x, double y, double *ox, double *oy) {
    double bd = 1e300; *ox = x; *oy = y;
    for (int k = 0; k < ext->n; k++) { CPath c = ext->p[k]; double qx, qy;
        /* a closed boundary: its closing segment too */
        CPath cc = { malloc(sizeof(double) * 2 * (c.n + 1)), c.n + 1 }; memcpy(cc.xy, c.xy, sizeof(double) * 2 * c.n); cc.xy[2 * c.n] = c.xy[0]; cc.xy[2 * c.n + 1] = c.xy[1];
        double d = am_pl_near(&cc, x, y, &qx, &qy); free(cc.xy);
        if (d < bd) { bd = d; *ox = qx; *oy = qy; } }
}
/* FUN_1803a3310 (hl l.8892-9250, area_mill.md 11.61 item 4): an entry on (near) the trim boundary - its nearest point closer than
   CoreRoughingTrimOffset / 2 (hl l.9218-9219: d^2 < (0.25 * off) * off) */
static int am_on_trim(const CPaths *trim, double off, double x, double y) {
    double d = 1e300; for (int k = 0; k < trim->n; k++) d = fmin(d, path_dist(&trim->p[k], x, y));
    return d * d < 0.25 * off * off;
}
/* the tangent point from E to the circle (C, r) that a lead from P reaches (FUN_18019b180, Ghidra DecompAt; area_mill.md 11.75): P itself when
   E is inside (|E - C| <= r); else of the two tangent points the one on the turn's side of CP (side = the lead turns clockwise: cross(P - C, T - C)
   < 0), of two good ones the nearer to P round the circle, of two bad ones the farther */
static void am_core_tangent(double Ex, double Ey, double Px, double Py, double Cx, double Cy, double r, int side, double *tx, double *ty) {
    double dx = Cx - Ex, dy = Cy - Ey, d2 = dx * dx + dy * dy;
    if (d2 <= r * r) { *tx = Px; *ty = Py; return; }
    double L = sqrt(d2 - r * r), ax = dx * L - r * dy, ay = r * dx + dy * L, bx = dy * r + dx * L, by = dy * L - r * dx;
    double m = hypot(ax, ay); if (m == 0) m = 1; ax = ax / m * L + Ex; ay = ay / m * L + Ey;
    m = hypot(bx, by); if (m == 0) m = 1; bx = bx / m * L + Ex; by = by / m * L + Ey;
    double px = Px - Cx, py = Py - Cy;
    int ga = ((ay - Cy) * px - py * (ax - Cx) < 0) == side && !(ax == Px && ay == Py), gb = ((by - Cy) * px - py * (bx - Cx) < 0) == side && !(bx == Px && by == Py);
    double da = (ay - Cy) * py + (ax - Cx) * px, db = (by - Cy) * py + (bx - Cx) * px;
    int b = ga != gb ? gb : ga ? da <= db : !(da <= db);
    *tx = b ? bx : ax; *ty = b ? by : ay;
}
/* the lead of a piece end P (FUN_1801a73c0 hk l.15101 -> FUN_1801a6f70 hk l.14944-15098, area_mill.md 11.62 item 1, corrected in 11.75): D = the
   end tangent pointing away from the cut, r = ProfileLinkRadius; E = FUN_1803a2e90(P), u = unit(E - P). Return 1, a line P -> E: r == 0 (l.14990)
   or -D.u <= cos(LinkMinSmoothingAngle) (175 degrees, l.15091). Otherwise an arc of radius r from P about C = P + r (-Dy, Dx) (s = u x D <= 0) or
   P + r (Dy, -Dx): T = am_core_tangent; FUN_18000b940(T, P) is operator != (dis 18000b993-18000b995: sete), so T == P (E inside the circle) ->
   return 2, the arc ends at Q = C + r unit(E2 - C), E2 = FUN_1803a2e90(C + r unit(E - C)) (l.15030-15071); T != P -> return 3, the arc P -> T
   then the line T -> E (l.15073-15084; the caller adds the arc for 2 / 3, l.15330, and the line for 1 / 3, hk "(iVar13 - 1U & 0xfffffffd) == 0").
   *qx, *qy = the lead's far end; *tx, *ty = the arc's end. */
static int am_core_lead(const CPaths *ext, double Px, double Py, double Dx, double Dy, double r, double *qx, double *qy, double *cx, double *cy, int *ccw, double *tx, double *ty) {
    double Ex, Ey; am_ext_near(ext, Px, Py, &Ex, &Ey);
    *qx = Ex; *qy = Ey; *tx = Px; *ty = Py;
    double ux = Ex - Px, uy = Ey - Py, ul = hypot(ux, uy); if (ul > 0) { ux /= ul; uy /= ul; }
    if (r == 0) return 1;
    if (!(cos(175.0 * M_PI / 180) < -(Dx * ux + Dy * uy))) return 1;
    double sgn = ux * Dy - uy * Dx;
    double Cx = sgn <= 0 ? Px - r * Dy : Px + r * Dy, Cy = sgn <= 0 ? Py + r * Dx : Py - r * Dx;
    *cx = Cx; *cy = Cy; *ccw = sgn <= 0;
    am_core_tangent(Ex, Ey, Px, Py, Cx, Cy, r, sgn > 0, tx, ty);
    if (*tx != Px || *ty != Py) return 3;
    double vx = Ex - Cx, vy = Ey - Cy, vl = hypot(vx, vy); if (vl == 0) vl = 1;
    double E2x, E2y; am_ext_near(ext, Cx + r * vx / vl, Cy + r * vy / vl, &E2x, &E2y);
    double wx = E2x - Cx, wy = E2y - Cy, wl = hypot(wx, wy); if (wl == 0) wl = 1;
    *qx = *tx = Cx + r * wx / wl; *qy = *ty = Cy + r * wy / wl;
    return 2;
}
/* the overlap distance of two pieces (FUN_1801c2300 -> FUN_18027a8d0 at LinkORSameLevelOverlap 0x1b10): their closest points
   (DLL-checked 163 / 163 with areacore_pre.py, area_mill.md 11.63 item 2) */
static double am_pl_mind(const CPath *a, const CPath *b) {
    double d = 1e300;
    for (int i = 0; i < a->n; i++) d = fmin(d, am_pl_near(b, a->xy[2 * i], a->xy[2 * i + 1], NULL, NULL));
    for (int i = 0; i < b->n; i++) d = fmin(d, am_pl_near(a, b->xy[2 * i], b->xy[2 * i + 1], NULL, NULL));
    return d;
}
/* a piece's lead: line or arc between the piece end P and the lead's far end, appended from `from` to `to` (in = the lead-in: from the far
   end to P) at height z */
static void am_core_emit_lead0(MB *cut, int kind, double Px, double Py, double qx, double qy, double cx, double cy, int ccw, double tx, double ty, double r, int in, double z, double feed) {
    if (kind == 1) { if (in) mv(cut, 0, Px, Py, z, feed); else mv(cut, 0, qx, qy, z, feed); return; }
    if (kind == 3 && in) mv(cut, 0, tx, ty, z, feed);                          /* return 3: the line between the arc's end T and E */
    double sw = am_sweep(Px, Py, tx, ty, cx, cy, !ccw);
    if (in) am_emit_arc(cut, tx, ty, Px, Py, cx, cy, r, ccw, sw, z, feed);     /* reversed: T -> P turning the other way */
    else am_emit_arc(cut, Px, Py, tx, ty, cx, cy, r, !ccw, sw, z, feed);
    if (kind == 3 && !in) mv(cut, 0, qx, qy, z, feed);
}
static void am_core_emit_lead(MB *cut, int kind, double Px, double Py, double qx, double qy, double cx, double cy, int ccw, double tx, double ty, double r, int in, double z, double feed) {
    int n0 = cut->n; am_core_emit_lead0(cut, kind, Px, Py, qx, qy, cx, cy, ccw, tx, ty, r, in, z, feed); am_lead_mark(n0, cut->n);   /* am_troch_op.c */
}

/* a closed piece (last point = first) entered at its point nearest (x, y) moved on by adv (am_enter_at's rule) with its arcs exact: on our chords the
   nearest point of an arc is up to 0.1 mm off round it (11.91). a = the spans' arcs (NULL: lines), rotated with the piece */
static void am_core_enter(CPath *P, int *a, const double *arcc, double x, double y, double adv) {
    int m = P->n - 1; if (m < 1) return;
    int k = 0; double bd = 1e300, u = 0;
    for (int v = 0; v < m; v++) {
        const double *p = P->xy + 2 * v, *q = p + 2, *C = a && a[v] >= 0 ? arcc + 2 * a[v] : NULL; double t, o[2];
        if (C) {
            double a0, sw, r; am_span_arc(p, q, C, &a0, &sw, &r); (void)r;
            double vx = x - C[0], vy = y - C[1], c0 = cos(a0), s0 = sin(a0); t = sw != 0 ? atan2(c0 * vy - s0 * vx, c0 * vx + s0 * vy) / sw : 0;
            if (t < 0 || t > 1) t = hypot(p[0] - x, p[1] - y) <= hypot(q[0] - x, q[1] - y) ? 0 : 1;
        } else {
            double dx = q[0] - p[0], dy = q[1] - p[1], l2 = dx * dx + dy * dy; t = l2 > 0 ? ((x - p[0]) * dx + (y - p[1]) * dy) / l2 : 0; t = t < 0 ? 0 : t > 1 ? 1 : t;
        }
        am_span_pt(p, q, C, t, o);
        double d = hypot(o[0] - x, o[1] - y); if (d < bd - 1e-12) { bd = d; k = v; u = t; }
    }
    if (u >= 1) { k = (k + 1) % m; u = 0; if (k == 0) adv = 0; }        /* (the fragment's end: P0) */
    while (adv > 0) {
        const double *p = P->xy + 2 * k, *q = p + 2, *C = a && a[k] >= 0 ? arcc + 2 * a[k] : NULL; double l;
        if (C) { double a0, sw, r; am_span_arc(p, q, C, &a0, &sw, &r); l = r * fabs(sw); } else l = hypot(q[0] - p[0], q[1] - p[1]);
        if (l * (1 - u) >= adv && l > 0) { u += adv / l; break; }
        adv -= l * (1 - u); u = 0; k++;
        if (k == m) { k = 0; break; }                                     /* the walk stops at P0 */
    }
    const double *p = P->xy + 2 * k, *q = p + 2; double o[2]; am_span_pt(p, q, a && a[k] >= 0 ? arcc + 2 * a[k] : NULL, u, o);
    if (hypot(o[0] - q[0], o[1] - q[1]) <= 1e-6) { k = (k + 1) % m; u = 0; }
    else if (hypot(o[0] - p[0], o[1] - p[1]) <= 1e-6) u = 0;
    int nn = m + (u > 0) + 1, w = 0; double *xy = malloc(sizeof(double) * 2 * nn); int *na = a ? malloc(sizeof(int) * nn) : NULL;
    if (u > 0) { xy[0] = o[0]; xy[1] = o[1]; if (na) na[0] = a[k]; w = 1; }
    for (int i = u > 0; w < nn - 1; i++, w++) { int v = (k + i) % m; xy[2 * w] = P->xy[2 * v]; xy[2 * w + 1] = P->xy[2 * v + 1]; if (na) na[w] = a[v]; }
    xy[2 * w] = xy[0]; xy[2 * w + 1] = xy[1];
    free(P->xy); P->xy = xy; P->n = nn;
    if (a) { memcpy(a, na, sizeof(int) * (nn - 1)); free(na); }            /* (the caller's array has room for the split's extra spans) */
}
/* the direction of piece P at its start (end = 0) or end: an arc's own tangent */
static void am_core_dir(const CPath *P, const int *a, const double *arcc, int end, double *tx, double *ty) {
    int k = end ? P->n - 2 : 0; const double *p = P->xy + 2 * k, *q = p + 2; *tx = *ty = 0;
    if (P->n < 2) return;
    double dx = q[0] - p[0], dy = q[1] - p[1], l = hypot(dx, dy);
    if (a && a[k] >= 0 && l > 0) {
        const double *C = arcc + 2 * a[k], *e = end ? q : p; double a0, sw, r; am_span_arc(p, q, C, &a0, &sw, &r);
        double rx = e[0] - C[0], ry = e[1] - C[1]; dx = sw > 0 ? -ry : ry; dy = sw > 0 ? rx : -rx; l = hypot(dx, dy); }
    if (l > 0) { *tx = dx / l; *ty = dy / l; }
}
/* am_core_link's pieces while it runs (am_core_commit splits one of them) */
static const CPath *am_core_lpc; static int **am_core_lpa; static const double *am_core_larc;

/* The Core Roughing linker on c's pieces at level z (MB moves; z NAN = the feed plane), area_mill.md 11.66:
   - direction: FUN_1802ed680 (11.64 item 1) reverses every piece when none is a t = 0 boundary loop; LinkClimbMilling 0 reverses them all
     again (the linker's +0x79 / +0x1061, 11.63 item 3: the conventional run cuts every piece against TAG 1);
   - prerequisites (11.63 / 11.64): P waits for N when they pass the overlap test at 0x1b10 = 2 x 1.1 x MinOffset (FUN_1803b5420 hl
     l.16440-16456) and N's pass is P's chain predecessor (the output reversed) or successor (not reversed);
   - order (11.61 item 2): the first piece the free one nearest the reference (RoundUp of the Surfaces box centre, 11.14), then the free piece
     nearest the previous end; an open piece scored by its start, a closed one by its nearest point; equal scores: the lower index (the
     linker's key order, the same for conventional, 11.63 item 3);
   - links (11.65): next piece entered at its start (open) or at am_enter_at's point (closed, ProfileLinkAdvanceRound = 3 PLR); XY distance
     < LinkMaxStayOnSurface -> kind 4 (FUN_1801aa2a0: am_profile_link in the tool region), else kind 2 (FUN_1801a1d70: lead-out, up h,
     retract, across, down to z + max(1.0 mm, h), feed to z, lead-in; FUN_1801a73c0 leads). h = RampHeightOffset + 0.1 mm (11.64 item 2).
   Refused (NOT DECODED / not seen in the DLL runs): a failed kind-4 profile link (FUN_1801ae2d0 / ae890, then the ramp re-entry), a lead
   from or onto a piece end not on the trim, a closed first piece. 1 = done. */
/* FUN_1801ae2d0 (decomp/hmm_linker.c l.20025-20297; area_mill.md 11.68) between two closed pieces at one level (both +0xb9, the same z
   +0xb0, both toolpath frags closed +0x78, hk l.20107-20110): the closest points P_A on the piece left (A, cut whole: it ends at its
   entry) and P_B on the next (B) - FUN_18001d060 (CFragAlgorithmsConcurrent, Ghidra DecompAt scratch d_closest.c: every piece of A against
   every piece of B through FUN_18001e560, the best kept; its tie rule not read: ours, the first least distance in vertex order) -; the
   profile link P_A -> P_B by FUN_1801adee0 (|P_A - P_B| <= LinkMaxStayOnSurface, then FUN_1801acc30 = am_profile_link); with param_6 = 1
   A's end -> P_A is cut first when they differ (FUN_18048c640 / FUN_1802829c0 split along A's direction, l.20151-20166); the whole list
   (that piece + the link) longer than LinkMaxStayOnSurface fails (FUN_1801a8c20 against +0x1118, l.20196-20201). On success FUN_1801aa2a0
   re-splits B at P_B (FUN_180281580, hk l.17414). B: a closed polyline (last = first), rotated here. NOT DLL-CHECKED: no DLL run on
   c2-c6 reaches it (area_mill.md 11.65 item 4). 1 = the link emitted. */
/* the closest pair of two closed pieces (FUN_18001d060 with CFragAlgorithmsConcurrent, Ghidra DecompAt scratch d3.c / d5.c / d6.c): the pieces
   of A in order, for each the pieces of B (FUN_18001e560: a tbb parallel_for_each over B's pieces, lambda FUN_18001d280), each candidate pair
   handed to FUN_18001dcc0 -> FUN_18027ead0, which keeps it when the best is still -1.0 or its squared XY distance is STRICTLY less. So of
   equal distances the first candidate offered wins - within one A piece that is tbb's scheduling order over B's pieces (not decodable; ours:
   B's order), and FUN_18001d280 offers a pair's end-point candidates in its own order (A's end against B, B's end against A, the two ends,
   then the first pieces' starts - ours: A's vertices against B's segments, then B's vertices against A's, an exact tie between those
   two orders is NOT DECODED). P_A on A's segment *sa (a vertex: the start of that segment), P_B on B's *sb. */
/* Which vertices are candidates: the pieces' line / arc ENDS (FUN_18001d280's end points), not the points inside an arc - DLL-checked: ring model
   r1 (area_mill.md 11.78), concentric arcs, the DLL takes A's split point (2.6947 mm, the least among the ends) where points inside the
   arcs lie closer. Vertex 0 (the split) and the records' own vertices (AmCore.pe); without them (the grid chain, testing) every vertex. */
static const CPath *am_core_pe;
static char *am_core_ends(const CPath *V, int n) {
    char *f = calloc(n ? n : 1, 1);
    for (int v = 0; v < n; v++) {
        f[v] = v == 0 || !am_core_pe || !am_core_pe->n;
        for (int k = 0; !f[v] && k < am_core_pe->n; k++) f[v] = fabs(V->xy[2 * v] - am_core_pe->xy[2 * k]) < 1e-6 && fabs(V->xy[2 * v + 1] - am_core_pe->xy[2 * k + 1]) < 1e-6;
    }
    return f;
}
static double am_core_closest_pair(const CPath *A, const CPath *B, double *pax, double *pay, int *sa, double *pbx, double *pby, int *sb) {
    int na = A->n - 1, nb = B->n - 1; double bd = -1;
    for (int side = 0; side < 2; side++) {        /* vertex of one against the segments of the other */
        const CPath *V = side ? B : A, *S = side ? A : B; int nv = side ? nb : na, ns = side ? na : nb;
        char *end = am_core_ends(V, nv);
        for (int v = 0; v < nv; v++) if (end[v]) for (int k = 0; k < ns; k++) {
            double qx = V->xy[2 * v], qy = V->xy[2 * v + 1], ax = S->xy[2 * k], ay = S->xy[2 * k + 1], dx = S->xy[2 * k + 2] - ax, dy = S->xy[2 * k + 3] - ay, l2 = dx * dx + dy * dy;
            double t = l2 > 0 ? ((qx - ax) * dx + (qy - ay) * dy) / l2 : 0; t = t < 0 ? 0 : t > 1 ? 1 : t;
            double fx = ax + t * dx, fy = ay + t * dy, d = (fx - qx) * (fx - qx) + (fy - qy) * (fy - qy);
            if (bd < 0 || d < bd) { bd = d; if (side) { *pbx = qx; *pby = qy; *sb = v; *pax = fx; *pay = fy; *sa = k; } else { *pax = qx; *pay = qy; *sa = v; *pbx = fx; *pby = fy; *sb = k; } }
        }
        free(end);
    }
    return bd;
}
/* FUN_1801ae2d0 (decomp/hmm_linker.c l.20025-20297; area_mill.md 11.68 item 2) from closed piece A to closed piece B, appended to t: both
   flagged +0xb9, the same z +0xb0, both closed +0x78 (hk l.20107-20110; the caller checks closed); the closest pair (above); FUN_1801adee0
   (hk l.19820-20024: |P_A - P_B| > LinkMaxStayOnSurface fails, else the profile link FUN_1801acc30 = am_profile_link); with prefix (param_6 = 1)
   A from its end (t's last point; A is cut whole, its end = its start vertex) along A to P_A first (FUN_18048c640 / FUN_1802829c0,
   l.20151-20166); this list (from t's index `start`) longer than LinkMaxStayOnSurface fails (FUN_1801a8c20 against +0x1118, l.20196-20201).
   Out: P_B / its segment, P_A / its segment. 1 = appended. */
static double am_mb_len_from(const MB *b, int from) {
    double L = 0; for (int i = from + 1; i < b->n; i++) L += hypot(b->m[i].p.x - b->m[i - 1].p.x, b->m[i].p.y - b->m[i - 1].p.y); return L;
}
static int am_core_ae2d0(MB *t, const CPath *A, int prefix, const CPath *B, const CPaths *T0, double etol, double plr, double stay, double z, double feed,
                         double *pa, int *sap, double *pb, int *sbp) {
    int na = A->n - 1, nb = B->n - 1; if (na < 2 || nb < 2) return 0;
    double pax = 0, pay = 0, pbx = 0, pby = 0; int sa = 0, sb = 0;
    if (am_core_closest_pair(A, B, &pax, &pay, &sa, &pbx, &pby, &sb) < 0) return 0;
    if (hypot(pbx - pax, pby - pay) > stay) return 0;
    double tax = A->xy[2 * sa + 2] - A->xy[2 * sa], tay = A->xy[2 * sa + 3] - A->xy[2 * sa + 1], la = hypot(tax, tay); if (la > 0) { tax /= la; tay /= la; }
    double tbx = B->xy[2 * sb + 2] - B->xy[2 * sb], tby = B->xy[2 * sb + 3] - B->xy[2 * sb + 1], lb = hypot(tbx, tby); if (lb > 0) { tbx /= lb; tby /= lb; }
    int start = t->n - 1;
    if (prefix) for (int v = 1; v <= sa; v++) mv(t, 0, A->xy[2 * v], A->xy[2 * v + 1], z, feed);       /* A's end (= its start) on to P_A */
    if (hypot(pax - lastp(t).x, pay - lastp(t).y) > 1e-9) mv(t, 0, pax, pay, z, feed);
    if (hypot(pbx - pax, pby - pay) > 1e-9 && !am_profile_link(t, T0, etol, pax, pay, tax, tay, pbx, pby, tbx, tby, plr, stay, z, feed)) return 0;
    if (am_mb_len_from(t, start) > stay) return 0;
    pa[0] = pax; pa[1] = pay; *sap = sa; pb[0] = pbx; pb[1] = pby; *sbp = sb;
    return 1;
}
/* commit a scratch link t (t[0] = the cut's last point) and re-split B at P_B (FUN_180281580, hk l.17414) */
static void am_core_commit(MB *cut, const MB *t, CPath *B, const double *pb) {
    for (int i = 1; i < t->n; i++) { const Move *m = &t->m[i]; mv(cut, m->rapid, m->p.x, m->p.y, m->p.z, m->feed); if (m->arc) { cut->m[cut->n - 1].arc = m->arc; cut->m[cut->n - 1].cx = m->cx; cut->m[cut->n - 1].cy = m->cy; cut->m[cut->n - 1].cw = m->cw; } }
    am_core_enter(B, am_core_lpa[B - am_core_lpc], am_core_larc, pb[0], pb[1], 0.0);
}
/* FUN_1801aa2a0's closest-point link (hk l.17400-17420): FUN_1801ae2d0(A, B, 1), committed. 1 = done */
static int am_core_closest_link(MB *cut, const CPath *A, CPath *B, const CPaths *T0, double etol, double plr, double stay, double z, double feed) {
    MB t = { 0 }; V3 e = lastp(cut); mv(&t, 0, e.x, e.y, z, feed);
    double pa[2], pb[2]; int sa, sb;
    int ok = am_core_ae2d0(&t, A, 1, B, T0, etol, plr, stay, z, feed, pa, &sa, pb, &sb);
    if (ok) am_core_commit(cut, &t, B, pb);
    free(t.m);
    return ok;
}
/* FUN_1801ae890 (hk l.20298-20646; area_mill.md 11.70) from closed piece A (pc[from]) to closed piece B via a third piece F, the group of
   piece g (call 1 of FUN_1801aa2a0: g = from, hk l.17435; call 2: g = the target, l.17456):
   - candidates = FUN_180193ab0(g's CTessToolpath group) ∩ the done set +0x250 (FUN_18000da40 = set intersection, Ghidra d2.c) minus
     FUN_1803a3cd0's list and g itself (FUN_18000d620 = set difference, d2.c; FUN_1803a3cd0 hl: the CTessBoundaryCollection of parameter
     0x1c80 - boundary frags, none of them a toolpath piece). The port's group = every piece of the op (as gen_area_hmm, 11.12 / 11.29);
   - F = FUN_1801b3f90: the tbb parallel_for_each FUN_1801b5130 -> lambda FUN_1801b4340 (hk l.24296-24420) puts every candidate flagged +0xb9
     at g's z into a std::map keyed by the squared distance of its closest pair with g (FUN_18001d060) - an equal key OVERWRITES the value
     (lower_bound, then node[5] = key) - and takes the map's first (least) entry. Equal distances: the last candidate written wins, i.e. the
     scheduling order (NOT DECODED); ours: the candidates in piece order, the last of equal distances;
   - F = from or = the target: fails (hk l.20383); FUN_1801ae2d0(A, F, 1) then FUN_1801ae2d0(F, B, 0) (each must succeed); F from the
     first call's P_B to the second's P_A along F (FUN_1802829c0 with F's direction); the whole list (A's part, link, F's part, link)
     longer than LinkMaxStayOnSurface fails (FUN_1801a8c20 against +0x1118); then B is re-split at its point. 1 = done */
static int am_core_third_link(MB *cut, const CPath *pc, int n, const char *used, int from, int target, int g, const CPaths *T0, double etol,
                              double plr, double stay, double z, double feed) {
    int F = -1; double fd = 0;
    for (int j = 0; j < n; j++) {
        if (!used[j] || j == g) continue;
        double ax, ay, bx, by; int s1, s2;
        double d = am_pl_closed(&pc[j]) && am_pl_closed(&pc[g]) ? am_core_closest_pair(&pc[g], &pc[j], &ax, &ay, &s1, &bx, &by, &s2) : -1;
        if (d < 0) {   /* an open candidate or group piece: FUN_18001d060 on open frags - our closest pair of polylines without the closure */
            const CPath *a = &pc[g], *b = &pc[j]; d = -1;
            for (int side = 0; side < 2; side++) { const CPath *V = side ? b : a, *S = side ? a : b;
                for (int v = 0; v < V->n; v++) for (int k = 0; k + 1 < S->n; k++) {
                    double qx = V->xy[2 * v], qy = V->xy[2 * v + 1], sx = S->xy[2 * k], sy = S->xy[2 * k + 1], dx = S->xy[2 * k + 2] - sx, dy = S->xy[2 * k + 3] - sy, l2 = dx * dx + dy * dy;
                    double t = l2 > 0 ? ((qx - sx) * dx + (qy - sy) * dy) / l2 : 0; t = t < 0 ? 0 : t > 1 ? 1 : t;
                    double e = (sx + t * dx - qx) * (sx + t * dx - qx) + (sy + t * dy - qy) * (sy + t * dy - qy);
                    if (d < 0 || e < d) d = e; } }
        }
        if (F < 0 || d <= fd) { F = j; fd = d; }             /* equal keys: the later one overwrites */
    }
    if (F < 0 || F == from || F == target) return 0;
    const CPath *Fp = &pc[F];
    if (!am_pl_closed(Fp)) return 0;                       /* FUN_1801ae2d0: both closed (hk l.20107-20110) */
    MB t1 = { 0 }, t2 = { 0 }; V3 e = lastp(cut); mv(&t1, 0, e.x, e.y, z, feed);
    double pa1[2], pf1[2], pf2[2], pb2[2]; int sa1, sf1, sf2, sb2, ok = 0;
    if (am_core_ae2d0(&t1, &pc[from], 1, Fp, T0, etol, plr, stay, z, feed, pa1, &sa1, pf1, &sf1)) {
        mv(&t2, 0, 0, 0, z, feed);                         /* placeholder start, replaced by P_F2 below */
        double q[2]; int sq; double dummy[2]; int sd;
        if (am_core_closest_pair(Fp, &pc[target], &q[0], &q[1], &sq, &dummy[0], &dummy[1], &sd) >= 0) {
            t2.m[0].p.x = q[0]; t2.m[0].p.y = q[1];
            if (am_core_ae2d0(&t2, Fp, 0, &pc[target], T0, etol, plr, stay, z, feed, pf2, &sf2, pb2, &sb2)) {
                /* F's part from P_F1 (on segment sf1) forward to P_F2 (on segment sf2) */
                int m = Fp->n - 1, same = sf1 == sf2 && hypot(pf2[0] - Fp->xy[2 * sf1], pf2[1] - Fp->xy[2 * sf1 + 1]) >= hypot(pf1[0] - Fp->xy[2 * sf1], pf1[1] - Fp->xy[2 * sf1 + 1]);
                if (!same) for (int v = (sf1 + 1) % m, gd = 0; gd < m; gd++) { mv(&t1, 0, Fp->xy[2 * v], Fp->xy[2 * v + 1], z, feed); if (v == sf2) break; v = (v + 1) % m; }
                if (hypot(pf2[0] - lastp(&t1).x, pf2[1] - lastp(&t1).y) > 1e-9) mv(&t1, 0, pf2[0], pf2[1], z, feed);
                for (int i = 1; i < t2.n; i++) { const Move *mm = &t2.m[i]; mv(&t1, mm->rapid, mm->p.x, mm->p.y, mm->p.z, mm->feed); if (mm->arc) { t1.m[t1.n - 1].arc = mm->arc; t1.m[t1.n - 1].cx = mm->cx; t1.m[t1.n - 1].cy = mm->cy; t1.m[t1.n - 1].cw = mm->cw; } }
                ok = am_mb_len_from(&t1, 0) <= stay;
            }
        }
    }
    if (ok) am_core_commit(cut, &t1, (CPath *)&pc[target], pb2);
    free(t1.m); free(t2.m);
    return ok;
}
/* The profile ramp on a closed fragment (FUN_1801b0690 hk l.21672-21930 -> FUN_180174910 decomp/hmm_ramp1.c l.1-324 for the positions,
   FUN_1801af140 hmm_ramp1.c l.869-913 -> FUN_1801753f0 hmm_ramp1.c l.3433-3690 for the moves; area_mill.md 11.69):
   - n = (int)((top - level) / ProfileRampDropPerStep + 1.0), at least 1 (hk l.21843 region: the drop is a float, linker +0x11c0 the step);
   - FUN_180174910 walks n times from the entry P against the fragment's direction (closed: param_3's sign flipped) by FUN_18027a130 ->
     FUN_18027e400 (decomp/hmm_meas.c l.1175-1391): the next position is the first point along the walk whose STRAIGHT distance from the
     current one is ScanForward (a line piece: the circle's roots, t- first then t+, in [0, 1]; an arc piece: the circle-circle crossing) -
     not n x ScanForward of path length; a closed fragment wraps at its seam;
   - the list is reversed (hmm_ramp1.c l.305-313): F_0 the farthest (remaining count 0) ... F_n = P (count n); F_i's height
     level + (1 - i / n) (top - level) (FUN_1801753f0, the 2D branch +0xb9 = 0: (1 - count / n) x (top - frag z));
   - between F_i and F_i+1 every piece end v of the fragment is written by FUN_180174ff0 (Ghidra DecompAt, scratch d1.c) at
     z_i + (z_i+1 - z_i) x clamp(|v - F_i| / |F_i+1 - F_i|) - XY distances, so the descent along an arc is not linear in its length.
   DLL-checked on mchmm.dll's own Core re-entries (tools/tests/areacore_ramp.py: c4 with RampHeightOffset 0 and 0.5, n = 1 and 4).
   Our fragment is a polyline (arcs chorded); c: the closed loop starting at P, last = first. Moves appended from (F_0, top) on, at plunge.
   0 = no position at ScanForward on the loop (not seen in the DLL runs: refused by the caller). */
static int am_core_ramp(MB *cut, const CPath *c, double level, double top, double scan, double drop, double plunge) {
    int m = c->n - 1; if (m < 2 || scan <= 0) return 0;
    float fd = (float)drop;                                   /* linker's float drop per step (FUN_1801b0690: (double)fVar4) */
    int n = fd > 0 ? (int)((top - level) / (double)fd + 1.0) : 1; if (n < 2) n = 1;
    double *fx = malloc(sizeof(double) * (n + 1)), *fy = malloc(sizeof(double) * (n + 1)); int *fe = malloc(sizeof(int) * (n + 1));
    /* position k: point (fx, fy) on edge fe (from vertex fe to fe + 1) */
    fx[0] = c->xy[0]; fy[0] = c->xy[1]; fe[0] = m - 1;          /* P = vertex 0 = the end of the last edge (walked backwards) */
    int ok = 1;
    for (int k = 1; k <= n && ok; k++) {
        double qx = fx[k - 1], qy = fy[k - 1], ax = qx, ay = qy; int e = fe[k - 1], found = 0;
        for (int it = 0; it <= m + 1 && !found; it++) {       /* sub-segment a -> vertex e (backwards), then the edges before it */
            double bx = c->xy[2 * e], by = c->xy[2 * e + 1], dx = bx - ax, dy = by - ay, A = dx * dx + dy * dy;
            if (A > 0) {
                double B = 2 * (dx * (ax - qx) + dy * (ay - qy)), C = (ax - qx) * (ax - qx) + (ay - qy) * (ay - qy) - scan * scan, D = B * B - 4 * A * C;
                if (D >= 0) {
                    double sq = sqrt(D), t1 = (-B - sq) / (2 * A), t2 = (-B + sq) / (2 * A), t = -1;
                    if (t1 >= 0 && t1 <= 1) t = t1; else if (t2 >= 0 && t2 <= 1) t = t2;
                    if (t >= 0) { fx[k] = ax + t * dx; fy[k] = ay + t * dy; fe[k] = e; found = 1; break; }
                }
            }
            ax = bx; ay = by; e = (e - 1 + m) % m;
        }
        if (!found) ok = 0;
    }
    if (ok) {
        /* forward: F_i = position n - i; walk the loop forward from F_i's point to F_i+1's, writing the vertices passed */
        mv(cut, 0, fx[n], fy[n], top, plunge);
        for (int i = 0; i < n; i++) {
            int a = n - i, b = n - i - 1;
            double zi = level + (1.0 - (double)i / n) * (top - level), zj = level + (1.0 - (double)(i + 1) / n) * (top - level);
            double d = hypot(fx[b] - fx[a], fy[b] - fy[a]);
            if (!(d > 0)) continue;                                /* FUN_1801753f0: `if (0.0 < dVar10)` */
            /* F_i on edge ea, F_i+1 on edge eb (edge e: vertex e -> e + 1). The same edge with F_i+1 ahead of F_i: no vertex between;
               else the vertices ea + 1 .. eb (the edges are walked once: n positions span less than the loop, the walk stopped there) */
            int ea = fe[a], eb = fe[b], v = (ea + 1) % m;
            int same = ea == eb && hypot(fx[b] - c->xy[2 * ea], fy[b] - c->xy[2 * ea + 1]) >= hypot(fx[a] - c->xy[2 * ea], fy[a] - c->xy[2 * ea + 1]);
            if (!same) for (int guard = 0; guard < m; guard++) {
                double t = hypot(c->xy[2 * v] - fx[a], c->xy[2 * v + 1] - fy[a]) / d; t = t < 0 ? 0 : t > 1 ? 1 : t;
                mv(cut, 0, c->xy[2 * v], c->xy[2 * v + 1], zi == zj ? zi : (1 - t) * zi + t * zj, plunge);
                if (v == eb) break;
                v = (v + 1) % m;
            }
            V3 l = lastp(cut);
            if (hypot(l.x - fx[b], l.y - fy[b]) > 1e-12 || fabs(l.z - zj) > 1e-12) mv(cut, 0, fx[b], fy[b], zj, plunge);
        }
    }
    free(fx); free(fy); free(fe);
    return ok;
}

/* the entry helix of a Core piece entered at P[0] (FUN_1801ac1c0 / FUN_1801ac350, hk l.18635-18830; area_mill.md 11.92): as am_helix_find, but the
   start tangent exact on an arc and the side from LinkClimbMilling - linker +0x1061 (hk l.18697-18700): climb = the left of the tangent,
   turning ccw; conventional = the right, cw (both DLL-checked: c3 with HelixDiameter 2, areacore_helix.py). 1 = found */
static int am_core_helix(const CPaths *T0, const CPath *P, const int *a, const double *arcc, int climb, double hr, double mm, double *ocx, double *ocy) {
    double tx, ty; am_core_dir(P, a, arcc, 0, &tx, &ty);
    double nx = climb ? -ty : ty, ny = climb ? tx : -tx;
    for (int side = 0; side < 2; side++) {
        double sgn = side ? -1 : 1, cx = P->xy[0] + sgn * hr * nx, cy = P->xy[1] + sgn * hr * ny, d = 1e300;
        for (int k = 0; k < T0->n; k++) d = fmin(d, path_dist(&T0->p[k], cx, cy));
        if (in_region(T0, cx, cy) && d >= hr - 0.012 * mm) { *ocx = cx; *ocy = cy; return 1; }
    }
    return 0;
}
/* the helix from (P, z + h) to (P, z), the tool being at its start (am_helix_emit without its first move) */
static void am_core_helix_emit(MB *cut, const CPath *P, double hcx, double hcy, double hr, int ccw, double z0, double z, double ang, double mm, double plunge) {
    char er[8]; int from = cut->n;
    am_helix_emit(cut, P->xy[0], P->xy[1], hcx, hcy, hr, ccw, z0, z, ang, mm, plunge, 0, er, sizeof er);
    if (cut->n > from + 1 && from > 0 && !cut->m[from].arc) { memmove(cut->m + from, cut->m + from + 1, sizeof(Move) * (cut->n - from - 1)); cut->n--; }
}
/* the fragment the profile ramp runs on before `target` (FUN_1801af630, decomp/hmm_ramp1.c l.325-869, area_mill.md 11.29 / 11.92) among the Core
   pieces (one CTessToolpath group, as am_core_third_link): the target itself when its MeasureCurveDiameter reaches MinProfileRampDiameter;
   else every other piece but `from` (FUN_1801b0190 hk l.21480: FUN_18000d620 is a set difference, so its earlier-pieces list is empty in one
   group) by its point nearest the target's start, the closed ones first, then by distance; those whose profile link to the start succeeds
   (FUN_1801adee0) pass; the first passing one at least MinProfileRampDiameter wide is taken, else the widest passing closed one (the
   later of equal ones: the map's node is overwritten), else the widest passing open one, else the target. An open fragment's ramp
   (FUN_180175c10) is NOT DECODED: -1. Returns the piece; fr / fra = it rotated to start at its point. */
static int am_core_frag(const CPath *pc, int *const *pa, const double *arcc, int n, int target, int from, double mindia, const CPaths *T0, double etol,
                        double plr, double stay, double z, CPath *fr, int **fra) {
    fr->n = 0; fr->xy = NULL; *fra = NULL;
    if (area_mill_curve_diameter(&pc[target]) >= mindia) return target;
    double sx = pc[target].xy[0], sy = pc[target].xy[1], tsx, tsy; am_core_dir(&pc[target], pa[target], arcc, 0, &tsx, &tsy);
    double *d = malloc(sizeof(double) * n); CPath *q = calloc(n, sizeof(CPath)); int **qa = calloc(n, sizeof(int *)); double *od = malloc(sizeof(double) * 4 * n);
    int *ord = malloc(sizeof(int) * n), m = 0;
    for (int cls = 0; cls < 2; cls++) for (int i = 0; i < n; i++) {
        int cl = am_pl_closed(&pc[i]); if (i == target || i == from || cl == cls) continue;
        double px = 0, py = 0, tx = 0, ty = 0;
        if (cl) {
            q[i].n = pc[i].n; q[i].xy = malloc(sizeof(double) * 2 * pc[i].n); memcpy(q[i].xy, pc[i].xy, sizeof(double) * 2 * pc[i].n);
            if (pa[i]) { qa[i] = malloc(sizeof(int) * (pc[i].n + 32)); memcpy(qa[i], pa[i], sizeof(int) * (pc[i].n - 1)); }
            am_core_enter(&q[i], qa[i], arcc, sx, sy, 0);
            px = q[i].xy[0]; py = q[i].xy[1]; am_core_dir(&q[i], qa[i], arcc, 0, &tx, &ty);
        } else {
            double b = 1e300; const CPath *c = &pc[i];
            for (int v = 0; v + 1 < c->n; v++) { double dx0 = c->xy[2 * v + 2] - c->xy[2 * v], dy0 = c->xy[2 * v + 3] - c->xy[2 * v + 1], l2 = dx0 * dx0 + dy0 * dy0, t = l2 > 0 ? ((sx - c->xy[2 * v]) * dx0 + (sy - c->xy[2 * v + 1]) * dy0) / l2 : 0;
                t = t < 0 ? 0 : t > 1 ? 1 : t; double x = c->xy[2 * v] + t * dx0, y = c->xy[2 * v + 1] + t * dy0;
                double e = hypot(x - sx, y - sy); if (e < b) { b = e; px = x; py = y; double dx = c->xy[2 * v + 2] - c->xy[2 * v], dy = c->xy[2 * v + 3] - c->xy[2 * v + 1], l = hypot(dx, dy); tx = l > 0 ? dx / l : 0; ty = l > 0 ? dy / l : 0; } }
        }
        od[4 * i] = px; od[4 * i + 1] = py; od[4 * i + 2] = tx; od[4 * i + 3] = ty; d[i] = hypot(px - sx, py - sy);
        int j = m++; while (j > 0 && am_pl_closed(&pc[ord[j - 1]]) == cl && d[ord[j - 1]] > d[i]) { ord[j] = ord[j - 1]; j--; } ord[j] = i; 
    }
    int pick = target, pickcl = 0; double pd = -1;
    for (int k = 0; k < m; k++) {
        int i = ord[k], cl = am_pl_closed(&pc[i]);
        if (d[i] > stay) continue;
        if (d[i] > 1e-9) { MB o = { 0 }; int ok = am_profile_link(&o, T0, etol, od[4 * i], od[4 * i + 1], od[4 * i + 2], od[4 * i + 3], sx, sy, tsx, tsy, plr, stay, z, 1); free(o.m); if (!ok) continue; }
        double dia = area_mill_curve_diameter(&pc[i]);
        if (dia >= mindia) { pick = i; break; }
        if (pick == target || (cl == pickcl && dia >= pd)) { pick = i; pickcl = cl; pd = dia; }   /* the closed map first (local_378), else the open one */
    }
    if (pick != target) { if (!am_pl_closed(&pc[pick])) pick = -1; else { *fr = q[pick]; *fra = qa[pick]; q[pick].xy = NULL; qa[pick] = NULL; } }
    for (int i = 0; i < n; i++) { free(q[i].xy); free(qa[i]); }
    free(q); free(qa); free(d); free(od); free(ord);
    return pick;
}
static int am_core_isbelow(const AmCore *c, int i, int id) {   /* id = piece i's pass's below, or in its xbelow */
    if (c->piece_below[i] == id) return 1;
    const AreaMillPass *P = &c->ps.p[c->piece_pass[i]]; for (int q = 0; q < P->nxbelow; q++) if (P->xbelow[q] == id) return 1;
    return 0;
}
static int am_core_link(const AmCore *c, double mn, double plr, double stay, double etol, double refx, double refy, int climb,
                        double z, double h, double mm, double plunge, double feed, double scan, double drop, double mindia, double hr, double ang,
                        MB *cut, int *norder, char *err, size_t errn) {
    int n = c->pieces.n; if (!n) { snprintf(err, errn, "no Core Roughing passes inside the trim boundary"); return 0; }
    g_am_nlead = 0;
    am_core_pe = &c->pe;
    CPath *pc = malloc(sizeof(CPath) * n); int **pa = malloc(sizeof(int *) * n);
    int rev = 1; for (int i = 0; i < n; i++) if (c->piece_t[i] == 0) rev = 0;   /* FUN_1802ed680: no boundary-loop item -> all reversed */
    for (int i = 0; i < n; i++) { pc[i].n = c->pieces.p[i].n; pc[i].xy = malloc(sizeof(double) * 2 * pc[i].n); memcpy(pc[i].xy, c->pieces.p[i].xy, sizeof(double) * 2 * pc[i].n);
        int m = pc[i].n - 1; pa[i] = NULL;
        if (c->piece_arc && c->piece_arc[i]) { pa[i] = malloc(sizeof(int) * (m + 32)); memcpy(pa[i], c->piece_arc[i], sizeof(int) * m); }   /* (+ 32: the splits: two at most) */
        if (rev != !climb) { reverse_path(&pc[i]); if (pa[i]) for (int q = 0, r = m - 1; q < r; q++, r--) { int h = pa[i][q]; pa[i][q] = pa[i][r]; pa[i][r] = h; } } }
    am_core_lpc = pc; am_core_lpa = pa; am_core_larc = c->arcc;
    char *pre = calloc((size_t)n * n, 1), *used = calloc(n, 1);
    double dov = 2.0 * mn * 1.1;
    for (int i = 0; i < n; i++) for (int j = 0; j < n; j++) {
        if (i == j) continue;
        /* the chain neighbour: below or one of xbelow (a merge pass follows every chain that arrives: the spec's prerequisite list, hv_passes, 11.74) */
        int ch = rev ? (c->piece_id[j] >= 0 && am_core_isbelow(c, i, c->piece_id[j])) : (c->piece_id[i] >= 0 && am_core_isbelow(c, j, c->piece_id[i]));
        if (ch && am_pl_mind(&pc[i], &pc[j]) <= dov) pre[(size_t)i * n + j] = 1;   /* i waits for j */
    }
    /* ours, testing (tools/tests/areacore_port.py, area_mill.md 11.81): AREACORE_TRACE=1 prints this function's own prerequisite lists and choices;
       AREACORE_FORCE="i j ..." cuts the pieces in that order (the DLL's), so each step's choice is seen from the DLL's situation */
    int trace = getenv("AREACORE_TRACE") != NULL; const char *force = getenv("AREACORE_FORCE");
    if (trace) for (int i = 0; i < n; i++) { fprintf(stderr, "core-pre %d:", i); for (int j = 0; j < n; j++) if (pre[(size_t)i * n + j]) fprintf(stderr, " %d", j); fputc(10, stderr); }
    double ex = refx, ey = refy; int prev = -1, ok = 1, nlk[4] = { 0 };
    double hz = z + h, az = z + fmax(1.0 * mm, h);
    for (int s = 0; s < n && ok; s++) {
        int best = -1; double bd = 0;
        for (int q = 0; q < n; q++) {
            int i = q;   /* the linker's key order = the passes plan's piece order in both modes (conventional: the keys run in reverse TAG 1 order,
                            11.63 item 3, and TAG 1 itself is written reversed, so the keys keep our order - DLL-checked: c5conv's first piece) */
            if (used[i]) continue;
            int fr = 1; for (int j = 0; j < n && fr; j++) if (pre[(size_t)i * n + j] && !used[j]) fr = 0;
            if (!fr) continue;
            double d = am_pl_closed(&pc[i]) ? am_pl_near(&pc[i], ex, ey, NULL, NULL) : hypot(pc[i].xy[0] - ex, pc[i].xy[1] - ey);
            /* equal scores -> the lower index; "equal" within 1e-6 mm: our offsets' rounding (the DLL's symmetric pieces tie exactly, c5) */
            if (best < 0 || d < bd - 1e-6 * mm) { best = i; bd = d; }
        }
        if (best < 0) { snprintf(err, errn, "Area Mill Core Roughing: no free piece (prerequisite cycle) - not generated"); ok = 0; break; }
        if (trace) fprintf(stderr, "core-step %d %d\n", s, best);
        if (force) { char *e; long k = strtol(force, &e, 10); if (e == force || k < 0 || k >= n || used[k]) { snprintf(err, errn, "AREACORE_FORCE: bad piece at step %d", s); ok = 0; break; } best = (int)k; force = e; }
        CPath *P = &pc[best]; int cl = am_pl_closed(P);
        if (cl) {   /* a closed piece: entered at the point nearest the previous end moved on by ProfileLinkAdvanceRound (am_enter_at, 11.65) */
            am_core_enter(P, pa[best], c->arcc, ex, ey, getenv("AREACORE_ADV") ? atof(getenv("AREACORE_ADV")) : 3.0 * plr);   /* (testing: AREACORE_ADV = L:ProfileLinkAdvanceRound) */
        }
        double sx = P->xy[0], sy = P->xy[1];
        if (trace && cl) fprintf(stderr, "core-entry %d %.9f %.9f\n", best, sx, sy);
        double tsx, tsy; am_core_dir(P, pa[best], c->arcc, 0, &tsx, &tsy);
        /* the link kind (FUN_1801c05c0 hk l.33657-33740, area_mill.md 11.71): kind = 5 - bVar6 for two 0x13f9 frags (l.33738-33740); with
           the Core linker (+0x1058 = 4, +0x1249 clear) bVar6 is false when the TARGET is open (+0x78 = 0, l.33673-33676), so every
           transition onto an open piece is kind 5 and FUN_1801a9e50 (hk l.16996-17167) retracts (FUN_1801a1d70 kind 2) - it never tries the
           stay-down FUN_1801adee0, which needs kind 4 (DLL-traced: c5 23 / 23 transitions kind 5, FUN_1801adee0 0 calls; c2 12 kind 4 = the
           12 closed targets, 21 kind 5). A closed target is kind 4 when the piece left is closed; after an open one also only when the
           area's pass pair list (+0x110, the spec pairs) holds (target item, from item) - FUN_1804aa4c0 - when from's +0x79 equals +0x1061,
           else (from, target) - FUN_1804aa460 (l.33640-33650; both: a linear search of the int pairs, Ghidra DecompAt): the same lookup and
           the same direction flag as the prerequisites' (FUN_1801bd390, 11.64 item 1), so: the piece left is the target's chain neighbour,
           without the overlap test. Kind 5 onto a closed piece: FUN_1801aabe0 (hk l.17577) -> FUN_1801aae70 (hk l.17732; FUN_1801af250, the
           frags' region children FUN_180184200, 0 for two passes of one op; plan +0x124b) = the re-entry straight away, FUN_1801ab9a0 with the
           same ramp fragment FUN_1801af630, no stay-down try (11.79) */
        int kind4 = prev >= 0 && cl;
        int kind5 = kind4 && !am_pl_closed(&pc[prev]) && !(rev ? (c->piece_id[prev] >= 0 && am_core_isbelow(c, best, c->piece_id[prev])) : (c->piece_id[best] >= 0 && am_core_isbelow(c, prev, c->piece_id[best])));
        if (kind4) {
            /* FUN_1801aa2a0 (hk l.17168-18288): FUN_1801adee0 (hk l.19820-20024: end = start -> nothing; XY distance > LinkMaxStayOnSurface
               +0x1118 -> fails; else the profile link FUN_1801acc30 = am_profile_link), then FUN_1801ae2d0 (closest points, closed -> closed),
               then FUN_1801ae890, then the re-entry (hk l.17458-17512). The DLL's c4 re-entry comes after an open piece 11 mm away (> 6):
               kind 4 holds there whatever the distance (area_mill.md 11.65 item 3, 11.69) */
            V3 e = lastp(cut); double tex = 0, tey = 0; am_core_dir(&pc[prev], pa[prev], c->arcc, 1, &tex, &tey);
            int near = !kind5 && hypot(sx - e.x, sy - e.y) <= stay;
            if (!kind5 && hypot(sx - e.x, sy - e.y) < 1e-9) { }              /* FUN_1801adee0: end = start, nothing */
            else if (near && am_profile_link(cut, &c->T0, etol, e.x, e.y, tex, tey, sx, sy, tsx, tsy, plr, stay, z, feed)) nlk[0]++;
            else if (am_pl_closed(&pc[prev]) && am_core_closest_link(cut, &pc[prev], P, &c->T0, etol, plr, stay, z, feed)) { nlk[2]++; sx = P->xy[0]; sy = P->xy[1]; }
            /* FUN_1801ae890 twice (hk l.17435 / l.17456): the third piece nearest the piece left, then nearest the target (11.70) */
            else if (am_pl_closed(&pc[prev]) && (am_core_third_link(cut, pc, n, used, prev, best, prev, &c->T0, etol, plr, stay, z, feed) ||
                                                 am_core_third_link(cut, pc, n, used, prev, best, best, &c->T0, etol, plr, stay, z, feed))) { nlk[2]++; sx = P->xy[0]; sy = P->xy[1]; }
            else {
                /* FUN_1801ae2d0 needs both fragments closed (hk l.20107-20110), and FUN_1801ae890 starts with FUN_1801ae2d0(from, F) (hk l.20374):
                   both fail after an open piece (and after a closed one when they fail: DLL runs c2 / c3 / c6 with LinkMaxStayOnSurface 1-3, 11.70),
                   so FUN_1801aa2a0 goes on to the helix (ProfileRampStyle != 0, FUN_1801ac1c0) or the profile ramp
                   FUN_1801ab9a0 (hk l.17480-17512, area_mill.md 11.68 item 4). FUN_1801ab9a0 (hk l.18289-18625): the ramp fragment from
                   FUN_1801af630 (MinProfileRampDiameter +0x11b4; the target itself when its MeasureCurveDiameter reaches it, 11.29), the ramp
                   FUN_1801b0690 on it (am_core_ramp) ending at the entry P. The moves around it, DLL-measured on c4 (RampHeightOffset 0 / 0.5:
                   h 0.1 / 0.6, areacore_ramp.py, 11.69): the piece left (its end inside the stock) goes up h at feed (McHmm type 3), to
                   LinkSafeZ, across, rapid down to level + 2h, feed (type 1) to the ramp top level + h, the ramp (type 1); level + 2h
                   = the path top (the ramp top level + h) + (FUN_1801af3d0(frag) - frag z = h): FUN_1801db250's tail (decomp/hmm_linker_x2.c
                   l.1204-, called from FUN_1801b0e90 at 1801b1e98; DLL-traced at h 0.1 / 0.6, area_mill.md 11.76) */
                /* the helix (hk l.17480-17512: FUN_1801ac1c0, then FUN_1801ab9a0 with param_6 = 1 -> FUN_1801b0b60 hk l.21940-: the link
                   FUN_1801b3c30 -> FUN_1801b2760 to (P, level + h), then FUN_1801af010): FUN_1801b2760's lead-out FUN_1801dab60 (hx2) goes up
                   h only from an OPEN piece (its param_4 = the piece's +0x78: closed -> FUN_1801dd980, no lift); the rapid comes down to
                   the helix's start itself. DLL-checked: c2 / c3 / c4 (30 re-entries, areacore_helix.py; area_mill.md 11.92) */
                double hcx = 0, hcy = 0;
                if (hr > 0 && am_core_helix(&c->T0, P, pa[best], c->arcc, climb, hr, mm, &hcx, &hcy)) {
                    if (!am_pl_closed(&pc[prev])) mv(cut, 0, e.x, e.y, z + h, feed);
                    mv(cut, 1, e.x, e.y, NAN, 0); mv(cut, 1, sx, sy, NAN, 0); mv(cut, 1, sx, sy, z + h, 0);
                    am_core_helix_emit(cut, P, hcx, hcy, hr, climb, z + h, z, ang, mm, plunge); nlk[3]++;
                } else {
                /* no lead-out before it, also when the piece left ends on the trim (DLL-measured: c2 / c3 / c6 with LinkMaxStayOnSurface 1-3,
                   22 re-entries after open pieces ending on the trim, each "up h (type 3)" at the end, 11.70) */
                CPath fr; int *fra, fi = am_core_frag(pc, pa, c->arcc, n, best, prev, mindia, &c->T0, etol, plr, stay, z, &fr, &fra);
                if (fi < 0) { snprintf(err, errn, "Area Mill Core Roughing: a ramp re-entry below MinProfileRampDiameter whose ramp would run on an open piece (FUN_180175c10) is NOT DECODED here; not generated"); ok = 0; break; }
                mv(cut, 0, e.x, e.y, z + h, feed); mv(cut, 1, e.x, e.y, NAN, 0);
                MB rp = { 0 };
                if (!am_core_ramp(&rp, fr.n ? &fr : P, z, z + h, scan, drop, plunge)) { free(rp.m); free(fr.xy); free(fra); snprintf(err, errn, "Area Mill Core Roughing: the ramp re-entry found no point at ProfileRampScanForward on the piece (FUN_18027e400 at the fragment's end, not seen in the DLL runs) - NOT DECODED here; not generated"); ok = 0; break; }
                mv(cut, 1, rp.m[0].p.x, rp.m[0].p.y, NAN, 0); mv(cut, 1, rp.m[0].p.x, rp.m[0].p.y, z + 2 * h, 0);
                for (int j = 0; j < rp.n; j++) mv(cut, 0, rp.m[j].p.x, rp.m[j].p.y, rp.m[j].p.z, plunge);
                if (fr.n) { double tx, ty; am_core_dir(&fr, fra, c->arcc, 0, &tx, &ty); am_profile_link(cut, &c->T0, etol, fr.xy[0], fr.xy[1], tx, ty, sx, sy, tsx, tsy, plr, stay, z, feed); }
                free(rp.m); free(fr.xy); free(fra); nlk[3]++;
                }
            }
        } else if (cl && prev < 0) {
            /* the first entry onto a closed piece: FUN_1801a9740 (hk l.16624-16977). ProfileRampStyle 0 (FUN_1801ac1c0's helix fails): the
               ramp fragment FUN_1801af630 (hk l.16793; the target itself when its diameter reaches MinProfileRampDiameter, 11.29), n =
               max(1, (int)((ramp top - fragment z) / drop + 1.0)) (l.16897-16905), FUN_180174910 / FUN_1801af140 as the re-entry's ramp
               (am_core_ramp). The approach FUN_180194140 rapids down to the ramp top level + h itself: DLL-checked with RampHeightOffset
               0 / 0.5 / 1.5 (h 0.1 / 0.6 / 1.6, n 1 / 4 / 10; area_mill.md 11.77) */
            /* ProfileRampStyle 1 (hk l.16784): the helix from level + h, the rapid coming down to its start; below MinProfileRampDiameter the
               ramp runs on FUN_1801af630's fragment and FUN_1801aa2a0 links its end to the piece (hk l.16912-16916). DLL-checked: ring r1
               with HelixDiameter 6 / 60 and MinProfileRampDiameter 45 / 500 (area_mill.md 11.92) */
            double hcx = 0, hcy = 0;
            if (hr > 0 && am_core_helix(&c->T0, P, pa[best], c->arcc, climb, hr, mm, &hcx, &hcy)) {
                mv(cut, 1, sx, sy, NAN, 0); mv(cut, 1, sx, sy, z + h, 0);
                am_core_helix_emit(cut, P, hcx, hcy, hr, climb, z + h, z, ang, mm, plunge); nlk[3]++;
            } else {
            CPath fr; int *fra, fi = am_core_frag(pc, pa, c->arcc, n, best, -1, mindia, &c->T0, etol, plr, stay, z, &fr, &fra);
            if (fi < 0) { snprintf(err, errn, "Area Mill Core Roughing: a closed first piece below MinProfileRampDiameter whose ramp would run on an open piece (FUN_180175c10) is NOT DECODED here; not generated"); ok = 0; break; }
            MB rp = { 0 };
            if (!am_core_ramp(&rp, fr.n ? &fr : P, z, z + h, scan, drop, plunge)) { free(rp.m); free(fr.xy); free(fra); snprintf(err, errn, "Area Mill Core Roughing: the entry ramp found no point at ProfileRampScanForward on the closed first piece - NOT DECODED here; not generated"); ok = 0; break; }
            mv(cut, 1, rp.m[0].p.x, rp.m[0].p.y, NAN, 0); mv(cut, 1, rp.m[0].p.x, rp.m[0].p.y, z + h, 0);
            for (int j = 1; j < rp.n; j++) mv(cut, 0, rp.m[j].p.x, rp.m[j].p.y, rp.m[j].p.z, plunge);
            if (fr.n) { double tx, ty; am_core_dir(&fr, fra, c->arcc, 0, &tx, &ty); am_profile_link(cut, &c->T0, etol, fr.xy[0], fr.xy[1], tx, ty, sx, sy, tsx, tsy, plr, stay, z, feed); }
            free(rp.m); free(fr.xy); free(fra); nlk[3]++;
            }
        } else {
            if (!am_on_trim(&c->trim, c->trim_off, sx, sy)) { snprintf(err, errn, "Area Mill Core Roughing: an open piece starting inside the stock (kind 5 -> the retract FUN_1801a1d70, area_mill.md 11.71; its approach / lead-in FUN_1801a73c0 at a start off the trim, not seen in the DLL runs) is NOT DECODED here; not generated"); ok = 0; break; }
            if (prev >= 0) {   /* kind 2 (FUN_1801a1d70): the previous piece's lead-out, up h at feed, retract */
                const CPath *A = &pc[prev];
                if (am_pl_closed(A) || !am_on_trim(&c->trim, c->trim_off, ex, ey)) { snprintf(err, errn, "Area Mill Core Roughing: a retract from a piece end not on the trim boundary is NOT DECODED here; not generated"); ok = 0; break; }
                double dx, dy; am_core_dir(A, pa[prev], c->arcc, 1, &dx, &dy);
                double qx, qy, cx = 0, cy = 0, tx = 0, ty = 0; int ccw = 0, k = am_core_lead(&c->ext, ex, ey, dx, dy, plr, &qx, &qy, &cx, &cy, &ccw, &tx, &ty);
                am_core_emit_lead(cut, k, ex, ey, qx, qy, cx, cy, ccw, tx, ty, plr, 0, z, feed);
                V3 l = lastp(cut); mv(cut, 0, l.x, l.y, hz, feed); mv(cut, 1, l.x, l.y, NAN, 0);
                nlk[1]++;
            }
            /* the lead-in (FUN_1801a73c0's lead-in, D = the start tangent reversed): across at the feed plane, rapid down to z + max(1.0 mm, h)
               (FUN_1801a73c0 hk l.15456-15484: the constant 0x3ff0000000000000 unless h >= 1.0, with h > 0), feed (McHmm move type 1: the plunge rate) to z, the lead to the piece start */
            double qx, qy, cx = 0, cy = 0, tx = 0, ty = 0; int ccw = 0, k = am_core_lead(&c->ext, sx, sy, -tsx, -tsy, plr, &qx, &qy, &cx, &cy, &ccw, &tx, &ty);
            mv(cut, 1, qx, qy, NAN, 0); mv(cut, 1, qx, qy, az, 0); mv(cut, 0, qx, qy, z, plunge);
            am_core_emit_lead(cut, k, sx, sy, qx, qy, cx, cy, ccw, tx, ty, plr, 1, z, plunge);
        }
        for (int v = 1; v < P->n; ) {   /* the spans of one arc = one arc record */
            int w = v, ia = pa[best] ? pa[best][v - 1] : -1, from = cut->n;
            while (ia >= 0 && w + 1 < P->n && pa[best][w] == ia) w++;
            for (int q = v; q <= w; q++) mv(cut, 0, P->xy[2 * q], P->xy[2 * q + 1], z, feed);
            if (ia >= 0) { double a0, sw, r; am_span_arc(P->xy + 2 * v - 2, P->xy + 2 * v, c->arcc + 2 * ia, &a0, &sw, &r); mb_tag_arc(cut, from, c->arcc[2 * ia], c->arcc[2 * ia + 1], sw < 0); }
            v = w + 1;
        }
        used[best] = 1; prev = best; ex = P->xy[2 * P->n - 2]; ey = P->xy[2 * P->n - 1];
        if (norder) norder[s] = best;
    }
    if (ok && prev >= 0) {   /* the last piece: its lead-out when it ends on the trim, then up h (the DLL's last moves, 11.65 item 1) */
        const CPath *A = &pc[prev];
        if (!am_pl_closed(A) && am_on_trim(&c->trim, c->trim_off, ex, ey)) {
            double dx, dy; am_core_dir(A, pa[prev], c->arcc, 1, &dx, &dy);
            double qx, qy, cx = 0, cy = 0, tx = 0, ty = 0; int ccw = 0, k = am_core_lead(&c->ext, ex, ey, dx, dy, plr, &qx, &qy, &cx, &cy, &ccw, &tx, &ty);
            am_core_emit_lead(cut, k, ex, ey, qx, qy, cx, cy, ccw, tx, ty, plr, 0, z, feed);
        }
        V3 l = lastp(cut); mv(cut, 0, l.x, l.y, hz, feed);
    }
    if (getenv("MCAM_AREA_LINKS")) fprintf(stderr, "core links: profile %d, retract %d, closest-point (FUN_1801ae2d0) %d, ramp re-entry (FUN_1801ab9a0) %d\n", nlk[0], nlk[1], nlk[2], nlk[3]);
    for (int i = 0; i < n; i++) { free(pc[i].xy); free(pa[i]); }
    am_core_lpc = NULL; am_core_lpa = NULL; am_core_larc = NULL;
    free(pc); free(pa); free(pre); free(used);
    return ok;
}

/* Area Mill From outside (record 0x1567 = 1): the Core Roughing passes (am_core_geometry) linked by am_core_link, per depth level shifted
   as gen_area_hmm does (CHST2DWorkItemDCS copies). Checked end to end against mchmm.dll only (areacore_oracle.sh "e2e" lines, 11.66). */
/* the Core Roughing op's layers as mcmill makes them (am_bounds with From outside): the machining chain grown by the wall stock, every island grown
   by it, lines and arcs, chorded at record 0x1288 (area_mill.md 11.91). 0 = a degenerate chain or none */
static int am_core_bounds(const McamFile *f, CamOp *op, double tolP, int one, CPaths *reg, CPaths *av) {   /* ONE >= 0: that region only (facing_regions order; several machining chains) */
    double *Zr = NULL, zbase = 0; int *Lp = NULL, *src = NULL;
    dyn_ents_clear();
    CPaths outs = facing_regions(f, op, tolP, &Zr, &zbase, &Lp, NULL);
    CPaths pick = outs; if (one >= 0 && one < outs.n) { pick.p = &outs.p[one]; pick.n = 1; }   /* the same xy: am_bounds finds the chain entities by it */
    int ok = outs.n && am_bounds(f, op, &pick, op->p.stock_xy, 1, tolP, reg, av, &src);
    dyn_ents_clear(); cl_free(&outs); free(Zr); free(Lp); free(src);
    return ok;
}
static int gen_area_core1(const McamFile *f, CamOp *op, MB *b, int one) {   /* ONE = this region (several machining chains), -1 the op's */
    CamParams *p = &op->p;
    CPaths reg = { 0 }, av = { 0 };
    uint32_t rn = 0; uint8_t *rec = hst_record(f, p, NULL, &rn);
    double r1590 = 0, r1598 = 0, t1288 = 0, mpd = 0, zclr = 0;
    if (rec && rn >= 0x1598 + 8) { memcpy(&r1590, rec + 0x1590, 8); memcpy(&r1598, rec + 0x1598, 8); }
    if (rec && rn >= 0x1288 + 8) memcpy(&t1288, rec + 0x1288, 8);
    if (rec && rn >= 0x15f8 + 8) memcpy(&mpd, rec + 0x15f8, 8);
    if (rec && rn >= 0x15d8 + 8) memcpy(&zclr, rec + 0x15d8, 8);
    int feed_radio = rec && rn > 0x15c9 && rec[0x15c9] != 0;
    free(rec);
    if (mpd > 0) { snprintf(op->error, sizeof op->error, "Area Mill Core Roughing with Skip pockets smaller than (MinProfileDiameter, FUN_180193bf0) is not checked on the Core linker here; not generated"); return 0; }
    int metric = mcam_is_metric(f);
    double mm = metric ? 1.0 : 1 / 25.4;
    if (t1288 < 1e-12) t1288 = metric ? 0.025 : 0.001;            /* SetParams mm l.475476-475483 (area_mill.c) */
    double mn = p->am_min_off, mx = p->am_max_off;
    if (mx <= 0) { mx = p->tool_dia * 0.45; mn = mx * 0.55; }
    double tol = fmax(p->tol, p->tool_dia * 0.002);
    /* the Min / Max offsets mchmm.dll accepts: the same two rules on plan 0x1460 (DLL, area_mill.md 11.95; D 6 r 0.3: Max 5.4 = twice the flat refused,
       5.3999999 and 5.4001 run, 6.0001 refused). The wall stock goes into the layers, not into ToolThicknessXY (am_core_geometry), so it does not enter. */
    if (am_offsets_refused(p->tool_dia, p->tool_dia * 0.05, 0.0, 0.0, mn, mx, metric ? 1.0 : 25.4, 1, "Area Mill Core Roughing", op->error, sizeof op->error)) return 0;
    AmCore c; char err[400] = "";
    /* ToolCornerRadius: the 2D macro writes D x 0.05 whatever the tool's own corner (FUN_18006b750, decomp/mckernel_all.c l.83247; viewer/area_mill.c) */
    if (!am_core_bounds(f, op, t1288, one, &reg, &av)) { snprintf(op->error, sizeof op->error, "needs closed chains"); return 0; }
    int ok = am_core_geometry(&reg, &av, p->tool_dia, p->tool_dia * 0.05, 0.0, mn, mx, r1590, r1598, t1288, tol * 0.25, mm, mc_systol_units(metric)->tol, &c, err, sizeof err);
    double tbox[4]; CPaths tsolid = am_troch_model(&reg, &av, 1, tbox);
    cl_free(&reg); cl_free(&av);
    if (!ok) { cl_free(&tsolid); snprintf(op->error, sizeof op->error, "%s", err); return 0; }
    double plr = p->am_link_r > 0 ? p->am_link_r : fmax(0.5 * mm, 0.25 * mn), stay = p->am_stay > 0 ? p->am_stay : 1e6 * mm;
    double etol = p->am_steptol > 0 && p->am_steptol < 0.012 * mm ? p->am_steptol : 0.012 * mm;
    double plunge = !feed_radio && p->plunge_feed > 0 ? p->plunge_feed : p->feed;
    double zl[200]; int nr_dc = 1; double st_dc = 0; int nz = hst_depths(p, zl, 200, &nr_dc, &st_dc);
    double fp = p->top_z + p->feed_plane, z = zl[0];
    /* h = RampHeightOffset + linker +0x1240 (11.64 item 2): RampHeightOffset = |top - level| + 0x15d8 (mckernel FUN_18006af68, 11.8 item 3),
       +0x1240 = max(Stepdown, MachStepover) = 0.1 mm (the 2D macro writes neither, hl l.4892-4899) */
    double h = fabs(p->top_z - z) + zclr + 0.1 * mm;
    /* the reference (FUN_1803a3ae0 / FUN_1803aa170 hl l.12620-12695, 11.14): RoundUp of the Surfaces box centre; mode 0 has no frame, so the
       silhouette's box (11.11 item 5), in mm */
    double rx = ceil((c.mb[0] + c.mb[2]) / 2 / mm) * mm, ry = ceil((c.mb[1] + c.mb[3]) / 2 / mm) * mm;
    MB cut = { 0 };
    /* the ramp re-entry's step (am_core_ramp, 11.69): ProfileRampScanForward = 1.1 x ToolShaftRadius, ProfileRampDropPerStep = ScanForward x
       tan(MaxRampAngle) (FUN_180037920 defaults, as gen_area_hmm's am_ramp_x; MaxRampAngle 3 when unset, as there); the helix flag record
       0x15ca (ProfileRampStyle 1, as gen_area_hmm) */
    double scan = 1.1 * p->tool_dia / 2, ang = p->am_ramp_deg > 0 ? p->am_ramp_deg : 3.0;
    /* the helix radius (0 = none): as gen_area_hmm (record 0x15d0, else 3 mm) */
    double hr = 0; { uint32_t rnh = 0; uint8_t *rh = hst_record(f, p, NULL, &rnh);
        if (rh && rnh > 0x15ca && rh[0x15ca] == 1) { if (rnh >= 0x15d0 + 8) memcpy(&hr, rh + 0x15d0, 8); if (!(hr > mc_systol_units(metric)->tol)) hr = 3.0 * mm; } free(rh); }
    ok = am_core_link(&c, mn, plr, stay, etol, rx, ry, p->am_climb, z, h, mm, plunge, p->feed, scan, scan * tan(ang * M_PI / 180), p->am_min_ramp_dia, hr, ang,
                      &cut, NULL, op->error, sizeof op->error);
    am_core_free(&c);
    if (ok) ok = am_troch_apply(f, op, &cut, &tsolid, 1, p->tool_dia / 2, tbox);   /* Trochoidal Motion (am_troch_op.c) */
    cl_free(&tsolid);
    if (!ok) { free(cut.m); return 0; }
    double d = 0;
    for (int lv = 0; lv < nz; lv++) {
        if (lv) d += lv - 1 < nr_dc - 1 ? st_dc : p->mc_depth_fs;
        V3 s0 = cut.m[0].p;
        mv(b, 1, s0.x, s0.y, p->clearance, 0);
        if (fp < p->clearance) mv(b, 1, s0.x, s0.y, fp, 0);
        for (int i = 0; i < cut.n; i++) {
            int from = b->n;
            mv(b, cut.m[i].rapid, cut.m[i].p.x, cut.m[i].p.y, isnan(cut.m[i].p.z) ? fp : cut.m[i].p.z - d, cut.m[i].feed);
            if (cut.m[i].arc) { int j = i; while (j + 1 < cut.n && cut.m[j + 1].arc == cut.m[i].arc) {
                    j++; mv(b, cut.m[j].rapid, cut.m[j].p.x, cut.m[j].p.y, cut.m[j].p.z - d, cut.m[j].feed); }
                mb_tag_arc(b, from, cut.m[i].cx, cut.m[i].cy, cut.m[i].cw); i = j; }
        }
        V3 e = lastp(b);
        mv(b, 1, e.x, e.y, lv + 1 < nz ? fp : p->clearance, 0);
    }
    free(cut.m);
    return 1;
}

/* Several machining chains From outside: PackageChains' loop (hst2d l.4996-5362) is the same code in both directions - one region per machining chain (facing_regions'
   order: highest z first, else the reverse chain order), each a PackageMachiningRegion with ALL the avoidance chains (its param_3 = this+0x330, whole, l.5085 / l.5151), so
   one Core Roughing model each: its chain + every island as layers. Each region's heights as gen_area_hmm's (FUN_1802ca790 mm l.486527, HasOuterPocket).
   The moves between the regions: up to the clearance, as between gen_area_core's depth copies (SAFE). area_mill.md 11.84. */
static int gen_area_core(const McamFile *f, CamOp *op, MB *b) {
    if (hst_refused(f, op)) return 0;
    int nm = 0; for (int i = 0; i < op->nchains; i++) if (!op->chains[i].avoid && hst_role(&op->chains[i]) == 0) nm++;
    if (nm <= 1) return gen_area_core1(f, op, b, -1);
    CamParams *p = &op->p; uint32_t rn = 0; uint8_t *rec = hst_record(f, p, NULL, &rn); double tolP = rdd_rec(rec, rn, 0x1288), *Zr = NULL, zbase = 0; int *Lp = NULL;
    free(rec); if (tolP < 1e-12) tolP = mcam_is_metric(f) ? 0.025 : 0.001;
    dyn_ents_clear(); CPaths outs = facing_regions(f, op, tolP, &Zr, &zbase, &Lp, NULL); dyn_ents_clear();
    if (!outs.n) { cl_free(&outs); free(Zr); free(Lp); snprintf(op->error, sizeof op->error, "needs closed chains"); return 0; }
    double *Otop = malloc(sizeof(double) * (size_t)(outs.n + 1)); outer_pockets(&outs, Zr, Lp, tolP, mcam_is_metric(f), Otop); free(Lp);
    CamParams base = *p; int ok = 1;
    for (int r = 0; r < outs.n && ok; r++) {
        p->final_z = base.dep_inc ? Zr[r] + (base.final_z - base.dep_cz) : base.final_z;
        p->top_z = !isnan(Otop[r]) ? Otop[r] : base.top_inc ? Zr[r] + (base.top_z - base.dep_cz) : base.top_z;
        double dt = p->top_z - base.top_z;
        if (base.ht_inc & 1) p->clearance = base.clearance + dt;
        if ((base.ht_inc & 2) && base.retract_z > -1e29) p->retract_z = base.retract_z + dt;
        if (b->n) { V3 e = lastp(b); if (p->clearance > e.z) mv(b, 1, e.x, e.y, p->clearance, 0); }
        double zc = b->n ? lastp(b).z : p->clearance, zt = p->clearance; if (zc > zt) p->clearance = zc;   /* never across below the last clearance */
        g0_top(b, p->top_z);
        ok = gen_area_core1(f, op, b, r);
        p->clearance = zt;
        *p = base;
    }
    cl_free(&outs); free(Zr); free(Otop);
    return ok;
}

/* the oracle model's machining region (testing): one loop as it stands, several united */
static CPaths am_core_regu(const CPaths *reg) {
    if (reg->n != 1) return cl_bool(reg, NULL, 0);
    CPaths o = { malloc(sizeof(CPath)), 1 }; o.p[0].n = reg->p[0].n; o.p[0].xy = malloc(sizeof(double) * 2 * reg->p[0].n); memcpy(o.p[0].xy, reg->p[0].xy, sizeof(double) * 2 * reg->p[0].n);
    if (cl_area(&o.p[0]) < 0) reverse_path(&o.p[0]);
    return o;
}
/* one line of tools/hmm_area_oracle.py's model: HOLE / PFLOOR (the machining region), ISLAND / PISLAND (an avoidance loop). Ours, testing. */
static void am_core_model_line(const char *ln, CPaths *reg, CPaths *av) {
    double a[5]; CPaths *dst = NULL; const char *q = NULL; int k = 0;
    if (sscanf(ln, "HOLE %lf %lf %lf %lf", &a[0], &a[1], &a[2], &a[3]) == 4) dst = reg;
    else if (sscanf(ln, "ISLAND %lf %lf %lf %lf %lf", &a[0], &a[1], &a[2], &a[3], &a[4]) == 5) dst = av;
    else if (!strncmp(ln, "PFLOOR ", 7)) { dst = reg; q = ln + 7; }
    else if (sscanf(ln, "PISLAND %lf%n", &a[4], &k) == 1) { dst = av; q = ln + k; }
    if (!dst || dst->n >= 64) return;
    CPath *c = &dst->p[dst->n++];
    if (!q) { c->n = 4; c->xy = malloc(sizeof(double) * 8); double r[8] = { a[0], a[1], a[2], a[1], a[2], a[3], a[0], a[3] }; memcpy(c->xy, r, sizeof r); return; }
    c->n = 0; c->xy = malloc(sizeof(double) * (strlen(q) + 2)); int m = 0; char *e;
    for (double v = strtod(q, &e); e != q; q = e, v = strtod(q, &e)) c->xy[m++] = v;
    c->n = m / 2;
}

/* cam_cli areacore-run MODEL D MIN MAX PLR STAY CLIMB [TOL]: the whole Core Roughing op on tools/hmm_area_oracle.py's model at level 0 with
   RampHeightOffset 0 (h = 0.1) and LinkSafeZ 5 for the feed plane, printed as "x y z rapid" per move then "order i ..." - for the end-to-end
   comparison with mchmm.dll's moves (tools/tests/areacore_e2e.py). Ours, testing. */
int cam_area_core_run(const char *path, double D, double mn, double mx, double plr, double stay, int climb, double tol_op, FILE *fp) {
    FILE *m = fopen(path, "r");
    if (!m) { fprintf(fp, "cannot open %s\n", path); return 1; }
    CPaths reg = { calloc(64, sizeof(CPath)), 0 }, av = { calloc(64, sizeof(CPath)), 0 };
    static char ln[1 << 16];
    while (fgets(ln, sizeof ln, m)) am_core_model_line(ln, &reg, &av);
    fclose(m);
    CPaths regu = am_core_regu(&reg);
    AmCore c; char err[400] = "";
    double stk = getenv("AREACORE_STOCK") ? atof(getenv("AREACORE_STOCK")) : 0.0;    /* (testing: the wall stock 0x2e0, area_mill.md 11.67) */
    int ok = am_core_geometry(&regu, &av, D, 0.3, stk, mn, mx, mn, mx, tol_op, fmax(tol_op, D * 0.002) * 0.25, 1.0, 5e-5, &c, err, sizeof err);
    cl_free(&reg); cl_free(&regu); cl_free(&av);
    if (!ok) { fprintf(fp, "%s\n", err); return 1; }
    MB cut = { 0 }; int *ord = calloc(c.pieces.n + 1, sizeof(int)), np = c.pieces.n;
    double rx = ceil((c.mb[0] + c.mb[2]) / 2), ry = ceil((c.mb[1] + c.mb[3]) / 2);
    double rho = getenv("AREACORE_RHO") ? atof(getenv("AREACORE_RHO")) : 0.0;   /* (testing: RampHeightOffset, h = it + 0.1) */
    /* the oracle's ramp parameters (areacore_oracle.sh nakto3.params): MaxRampAngle 3, MinProfileRampDiameter 6, ProfileRampStyle 0 */
    ok = am_core_link(&c, mn, plr, stay, fmin(tol_op, 0.012), rx, ry, climb, 0.0, rho + 0.1, 1.0, 1, 2, 1.1 * D / 2, 1.1 * D / 2 * tan(3.0 * M_PI / 180), getenv("AREACORE_MINDIA") ? atof(getenv("AREACORE_MINDIA")) : 6.0, getenv("AREACORE_HELIX") ? atof(getenv("AREACORE_HELIX")) / 2 : 0, 3.0,
                      &cut, ord, err, sizeof err);
    am_core_free(&c);
    if (!ok) { fprintf(fp, "%s\n", err); free(cut.m); free(ord); return 1; }
    { V3 l = lastp(&cut); mv(&cut, 1, l.x, l.y, NAN, 0); }      /* the final retract (gen_area_core: to the clearance) */
    for (int i = 0; i < cut.n; i++) fprintf(fp, "%.6f %.6f %.6f %d\n", cut.m[i].p.x, cut.m[i].p.y, isnan(cut.m[i].p.z) ? 5.0 : cut.m[i].p.z, cut.m[i].rapid);
    fprintf(fp, "order"); for (int i = 0; i < np; i++) fprintf(fp, " %d", ord[i]); fputc('\n', fp);
    free(cut.m); free(ord);
    return 0;
}

/* cam_cli areacore-lead MODEL D MIN MAX [TOL] < LEADS: am_core_lead on our own extension boundary of MODEL (am_core_geometry) for every line
   "Px Py Dx Dy r" (the DLL's calls of FUN_1801a6f70), printed as "kind qx qy tx ty" (tools/tests/areacore_port.py). Ours, testing. */
int cam_area_core_leads(const char *path, double D, double mn, double mx, double tol_op, FILE *fp) {
    FILE *m = fopen(path, "r");
    if (!m) { fprintf(fp, "cannot open %s\n", path); return 1; }
    CPaths reg = { calloc(64, sizeof(CPath)), 0 }, av = { calloc(64, sizeof(CPath)), 0 };
    static char ln[1 << 16];
    while (fgets(ln, sizeof ln, m)) am_core_model_line(ln, &reg, &av);
    fclose(m);
    CPaths regu = am_core_regu(&reg);
    AmCore c; char err[400] = "";
    double stk = getenv("AREACORE_STOCK") ? atof(getenv("AREACORE_STOCK")) : 0.0;
    int ok = am_core_geometry(&regu, &av, D, 0.3, stk, mn, mx, mn, mx, tol_op, fmax(tol_op, D * 0.002) * 0.25, 1.0, 5e-5, &c, err, sizeof err);
    cl_free(&reg); cl_free(&regu); cl_free(&av);
    if (!ok) { fprintf(fp, "%s\n", err); return 1; }
    double px, py, dx, dy, r;
    while (scanf("%lf %lf %lf %lf %lf", &px, &py, &dx, &dy, &r) == 5) {
        double qx, qy, cx = 0, cy = 0, tx, ty; int ccw = 0, k = am_core_lead(&c.ext, px, py, dx, dy, r, &qx, &qy, &cx, &cy, &ccw, &tx, &ty);
        fprintf(fp, "%d %.9f %.9f %.9f %.9f\n", k, qx, qy, tx, ty);
    }
    am_core_free(&c);
    return 0;
}

/* cam_cli areacore-ramp LOOP LEVEL TOP SCAN DROP: am_core_ramp on a closed loop read as "x y" lines (starting at the entry P, last = first),
   printed as "x y z" per move - the DLL's own re-entry targets (tools/tests/areacore_ramp.py, area_mill.md 11.69). Ours, testing. */
int cam_area_core_ramp(const char *path, double level, double top, double scan, double drop, FILE *fp) {
    FILE *m = fopen(path, "r");
    if (!m) { fprintf(fp, "cannot open %s\n", path); return 1; }
    CPath c = { NULL, 0 }; int cap = 0; double x, y;
    while (fscanf(m, "%lf %lf", &x, &y) == 2) { if (c.n == cap) { cap = cap ? 2 * cap : 256; c.xy = realloc(c.xy, sizeof(double) * 2 * cap); } c.xy[2 * c.n] = x; c.xy[2 * c.n + 1] = y; c.n++; }
    fclose(m);
    MB r = { 0 };
    int ok = am_core_ramp(&r, &c, level, top, scan, drop, 1);
    if (!ok) fprintf(fp, "no ramp\n");
    for (int i = 0; i < r.n; i++) fprintf(fp, "%.12f %.12f %.12f\n", r.m[i].p.x, r.m[i].p.y, r.m[i].p.z);
    free(r.m); free(c.xy);
    return !ok;
}

/* cam_cli PART areacore ID: the Core Roughing pass geometry of a stored mode-0 op */
int cam_area_core_dump(const McamFile *f, CamOp *op, FILE *fp) {
    CamParams *p = &op->p;
    if (p->type != CAM_AREA || !p->am_ok || p->am_mode != 0) { fprintf(fp, "not an Area Mill op with From outside (mode 0)\n"); return 1; }
    if (hst_refused(f, op)) { fprintf(fp, "%s\n", op->error); return 1; }
    CPaths reg = { 0 }, av = { 0 };
    uint32_t rn = 0; uint8_t *rec = hst_record(f, p, NULL, &rn);
    double r1590 = 0, r1598 = 0, t1288 = 0;
    if (rec && rn >= 0x1598 + 8) { memcpy(&r1590, rec + 0x1590, 8); memcpy(&r1598, rec + 0x1598, 8); }
    if (rec && rn >= 0x1288 + 8) memcpy(&t1288, rec + 0x1288, 8);
    free(rec);
    int metric = mcam_is_metric(f);
    if (t1288 < 1e-12) t1288 = metric ? 0.025 : 0.001;            /* SetParams mm l.475476-475483 (area_mill.c) */
    double mn = p->am_min_off, mx = p->am_max_off;
    if (mx <= 0) { mx = p->tool_dia * 0.45; mn = mx * 0.55; }
    double tol = fmax(p->tol, p->tool_dia * 0.002);
    AmCore c; char err[400] = "";
    if (!am_core_bounds(f, op, t1288, -1, &reg, &av)) { fprintf(fp, "needs closed chains\n"); return 1; }
    int ok = am_core_geometry(&reg, &av, p->tool_dia, p->tool_dia * 0.05, 0.0, mn, mx, r1590, r1598, t1288, tol * 0.25, metric ? 1.0 : 1 / 25.4,
                              mc_systol_units(metric)->tol, &c, err, sizeof err);
    cl_free(&reg); cl_free(&av);
    if (!ok) { fprintf(fp, "%s\n", err); return 1; }
    am_core_print(&c, fp);
    am_core_free(&c);
    return 0;
}

/* cam_cli areacore-model MODEL D MIN MAX [TOL]: the same on tools/hmm_area_oracle.py's model (mm): region = the HOLEs, islands = the
   ISLANDs (the DLL oracle's geometry; the record's 0x1590 / 0x1598 = MIN / MAX, record 0x1288 = TOL, default 0.025) */
int cam_area_core_model(const char *path, double D, double mn, double mx, double tol_op, FILE *fp) {
    FILE *m = fopen(path, "r");
    if (!m) { fprintf(fp, "cannot open %s\n", path); return 1; }
    CPaths reg = { calloc(64, sizeof(CPath)), 0 }, av = { calloc(64, sizeof(CPath)), 0 };
    static char ln[1 << 16];
    while (fgets(ln, sizeof ln, m)) am_core_model_line(ln, &reg, &av);
    fclose(m);
    CPaths regu = am_core_regu(&reg);     /* adjacent HOLEs: one region */
    AmCore c; char err[400] = "";
    double stk = getenv("AREACORE_STOCK") ? atof(getenv("AREACORE_STOCK")) : 0.0;    /* (testing: the wall stock 0x2e0, area_mill.md 11.67) */
    int ok = am_core_geometry(&regu, &av, D, 0.3, stk, mn, mx, mn, mx, tol_op, fmax(tol_op, D * 0.002) * 0.25, 1.0, 5e-5, &c, err, sizeof err);
    cl_free(&reg); cl_free(&regu); cl_free(&av);
    if (!ok) { fprintf(fp, "%s\n", err); return 1; }
    am_core_print(&c, fp);
    am_core_free(&c);
    return 0;
}

/* cam_cli arealink-model MODEL D MIN MAX PLR [RULE3]: our Area Clearance passes and pass order on tools/hmm_area_oracle.py's model (mm;
   T = the HOLEs minus the ISLANDs offset by -D/2, tolerance as the oracle's StepMachTolerance 0.025), for the pass-by-pass comparison with
   mchmm.dll's (tools/tests/arealink_port.py). Ours, testing. RULE3 = 1: one chain per boundary loop (area_mill_passes_loops). Prints every
   pass (t, id, below, box, signed area) before the order, then "order" = the passes in cutting order as "pass.loop". */
int cam_area_order_model(const char *path, double D, double mn, double mx, double plr, int rule3, FILE *fp) {
    FILE *m = fopen(path, "r");
    if (!m) { fprintf(fp, "cannot open %s\n", path); return 1; }
    CPaths reg = { calloc(64, sizeof(CPath)), 0 }, av = { calloc(64, sizeof(CPath)), 0 };
    char ln[256]; double fr[4] = { 0, 0, 0, 0 };
    while (fgets(ln, sizeof ln, m)) {
        double a[5]; CPaths *dst = NULL;
        if (sscanf(ln, "FRAME %lf %lf %lf %lf", &fr[0], &fr[1], &fr[2], &fr[3]) == 4) continue;
        if (sscanf(ln, "HOLE %lf %lf %lf %lf", &a[0], &a[1], &a[2], &a[3]) == 4) dst = &reg;
        else if (sscanf(ln, "ISLAND %lf %lf %lf %lf %lf", &a[0], &a[1], &a[2], &a[3], &a[4]) == 5) dst = &av;
        if (!dst || dst->n >= 64) continue;
        CPath *c = &dst->p[dst->n++]; c->n = 4; c->xy = malloc(sizeof(double) * 8);
        double q[8] = { a[0], a[1], a[2], a[1], a[2], a[3], a[0], a[3] }; memcpy(c->xy, q, sizeof q);
    }
    fclose(m);
    double tol = fmax(0.025, D * 0.002);
    CPaths regu = cl_bool(&reg, NULL, 0), au = cl_union_evenodd(&av), region = cl_bool(&regu, &au, 2);
    CPaths T0 = cl_offset_nz(&region, -D / 2, tol * 0.25);
    cl_free(&reg); cl_free(&av); cl_free(&regu); cl_free(&au); cl_free(&region);
    AreaMillPasses ps;
    int ok = rule3 ? area_mill_passes_chains(&T0, mn, mn, mx - mn, 0, tol * 0.25, 1.0, &ps) : area_mill_passes(&T0, mn, mn, mx - mn, 0, tol * 0.25, 1.0, &ps);
    cl_free(&T0);
    if (!ok || !ps.n) { fprintf(fp, "no passes\n"); return 1; }
    for (int i = 0; i < ps.n; i++) for (int k = 0; k < ps.p[i].loops.n; k++) {
        double b[4] = { 1e300, 1e300, -1e300, -1e300 }; am_box(&ps.p[i].loops.p[k], b);
        fprintf(fp, "pass %d.%d t %.4f id %d below %d box %.3f %.3f %.3f %.3f area %.2f\n", i, k, ps.p[i].t, ps.p[i].id, ps.p[i].below,
                b[0], b[1], b[2], b[3], cl_area(&ps.p[i].loops.p[k]));
    }
    double osx = ceil((fr[0] + fr[2]) / 2), osy = ceil((fr[1] + fr[3]) / 2);
    if (getenv("MCAM_AL_START")) sscanf(getenv("MCAM_AL_START"), "%lf,%lf", &osx, &osy);   /* ours (testing, linkstart_oracle.sh): LinkStartX / Y as written to the plan */
    am_order(&ps, osx, osy, 3.0 * plr, 2.0 * mn * 1.1);
    for (int n = 0; n < ps.n; n++) {     /* one loop per pass now, in cutting order */
        double b[4] = { 1e300, 1e300, -1e300, -1e300 }; am_box(&ps.p[n].loops.p[0], b);
        fprintf(fp, "cut %d t %.4f id %d below %d box %.3f %.3f %.3f %.3f area %.2f p0 %.4f %.4f\n", n, ps.p[n].t, ps.p[n].id, ps.p[n].below, b[0], b[1], b[2], b[3],
                cl_area(&ps.p[n].loops.p[0]), ps.p[n].loops.p[0].xy[0], ps.p[n].loops.p[0].xy[1]);
    }
    area_mill_passes_free(&ps);
    return 0;
}

/* cam_cli arealink-run MODEL D MIN MAX PLR STAY: the app's own Area Clearance run (am_gen_run: am2d_vor_passes, am_order, the entry, the links) on
   tools/hmm_area_oracle.py's model, level 0, ramp start 0.1 above it, with the parameters of arealink_oracle.sh's b10.params; LinkStartX / Y = the
   FRAME's centre or MCAM_AL_START. Prints "cut ..." per pass in cutting order (am_gen_run) and "mv x y z rapid arc cx cy" per move, for
   tools/tests/arealink_run.py. Ours, testing. */
int cam_area_run_model(const char *path, double D, double mn, double mx, double plr, double stay, FILE *fp) {
    FILE *m = fopen(path, "r");
    if (!m) { fprintf(fp, "cannot open %s\n", path); return 1; }
    CPaths reg = { calloc(64, sizeof(CPath)), 0 }, av = { calloc(64, sizeof(CPath)), 0 };
    static char ln[1 << 16]; double fr[4] = { 0, 0, 0, 0 };
    while (fgets(ln, sizeof ln, m)) if (sscanf(ln, "FRAME %lf %lf %lf %lf", &fr[0], &fr[1], &fr[2], &fr[3]) != 4) am_core_model_line(ln, &reg, &av);
    fclose(m);
    CPaths wreg = cl_bool(&reg, NULL, 0), region = av.n ? cl_bool(&wreg, &av, 2) : cl_bool(&reg, NULL, 0);
    if (wreg.n == 1 && cl_area(&wreg.p[0]) < 0) reverse_path(&wreg.p[0]);
    cl_free(&reg);
    McamFile f; memset(&f, 0, sizeof f); f.metric = 1;
    CamOp op; memset(&op, 0, sizeof op); CamParams *p = &op.p;
    p->type = CAM_AREA; p->tool_dia = D; p->tol = 0.025; p->am_steptol = 0.025; p->am_min_off = mn; p->am_max_off = mx; p->am_link_r = plr; p->am_stay = stay;
    p->am_climb = 1; p->am_min_ramp_dia = 6; p->am_ramp_deg = 3; p->feed = 100; p->plunge_feed = 50; p->feed_plane = 5; p->am_ok = 1; p->am_mode = 1;
    static const int z8[3] = { 0x15d8, 0x15f8, 0x15d0 };   /* Z clearance, Skip pockets, helix radius: 0 */
    for (int i = 0; i < 3; i++) { p->rpatch[p->nrpatch].off = (uint16_t)z8[i]; p->rpatch[p->nrpatch++].n = 8; }
    p->rpatch[p->nrpatch].off = 0x15ca; p->rpatch[p->nrpatch++].n = 1;   /* profile ramp */
    double sx = (fr[0] + fr[2]) / 2, sy = (fr[1] + fr[3]) / 2; int hint = 0;
    if (getenv("MCAM_AL_START")) { hint = 1; sscanf(getenv("MCAM_AL_START"), "%lf,%lf", &sx, &sy); }
    MB cut = { 0 }; am_run_dump = fp;
    int ok = am_gen_run(&f, &op, region, D / 2, wreg, av, sx, sy, hint, sx, sy, &cut);
    am_run_dump = NULL;
    if (!ok) { fprintf(fp, "%s\n", op.error); free(cut.m); return 1; }
    for (int i = 0; i < cut.n; i++) fprintf(fp, "mv %.6f %.6f %.6f %d %d %.6f %.6f\n", cut.m[i].p.x, cut.m[i].p.y, isnan(cut.m[i].p.z) ? 5.0 : cut.m[i].p.z, cut.m[i].rapid, cut.m[i].arc, cut.m[i].cx, cut.m[i].cy);
    free(cut.m);
    return 0;
}

/* cam_cli arealink-check HMM MODEL D PLR STAY [TOL]: the decoded Area Clearance links (am_enter_at / am_profile_link) against mchmm.dll's
   own linked toolpath (tools/hmm_area_oracle.py's PREFIX.hmm, last TAG = the Area Clearance Linking plan's output; MODEL its model). Ours,
   testing. For every DLL link (a run of cut arcs of radius PLR or PLR / 2 between passes) the port's link is made from the DLL's end point E
   (arriving tangent from the DLL's move) to the DLL's start S (leaving tangent) and the arcs compared (centres, end points); the entry
   rule is checked against the DLL passes (TAG 1): S = the point of S's pass nearest E moved on by 3 PLR. T = the HOLEs minus the ISLANDs,
   offset by -D/2. */
typedef struct { int arc; double x, y, z, cx, cy, r, nz; } AmHm;
static int am_is_link_arc(const AmHm *q, double plr) { return q->arc && (fabs(q->r - plr) < 1e-3 || fabs(q->r - plr / 2) < 1e-3); }
/* FUN_1801adee0's profile link from the candidate's point P (arriving along the candidate loop) to the target's start S, for
   area_mill_ramp_pick: built into a scratch buffer, kept only as success */
int cam_area_link_check(const char *hmm, const char *model, double D, double plr, double stay, double etol, FILE *fp) {
    FILE *m = fopen(model, "r"), *h = fopen(hmm, "r");
    if (!m || !h) { fprintf(fp, "cannot open the inputs\n"); if (m) fclose(m); if (h) fclose(h); return 1; }
    CPaths reg = { calloc(64, sizeof(CPath)), 0 }, av = { calloc(64, sizeof(CPath)), 0 };
    char ln[1024];
    double fr[4] = { 0, 0, 0, 0 };             /* FRAME: the Surfaces extents (LinkStartX / Y's default: RoundUp of its centre) */
    while (fgets(ln, sizeof ln, m)) {
        double a[5]; CPaths *dst = NULL;
        if (sscanf(ln, "FRAME %lf %lf %lf %lf", &fr[0], &fr[1], &fr[2], &fr[3]) == 4) continue;
        if (sscanf(ln, "HOLE %lf %lf %lf %lf", &a[0], &a[1], &a[2], &a[3]) == 4) dst = &reg;
        else if (sscanf(ln, "ISLAND %lf %lf %lf %lf %lf", &a[0], &a[1], &a[2], &a[3], &a[4]) == 5) dst = &av;
        if (!dst || dst->n >= 64) continue;
        CPath *c = &dst->p[dst->n++]; c->n = 4; c->xy = malloc(sizeof(double) * 8);
        double q[8] = { a[0], a[1], a[2], a[1], a[2], a[3], a[0], a[3] }; memcpy(c->xy, q, sizeof q);
    }
    fclose(m);
    CPaths regu = cl_bool(&reg, NULL, 0), T;
    /* AREALINK_CORE=1 (a Core Roughing .hmm, area_mill.md 11.65): the tool may go anywhere but the islands grown by D/2 (the Core region box,
       11.11 item 2, is far larger than these links), and only links with both ends on TAG 1 pieces are links (the kind-4 leads end on the
       extension boundary, 11.62) */
    int core = getenv("AREALINK_CORE") != NULL;
    if (core) {
        CPaths big = cl_offset_nz(&regu, 500.0, 0.0005);
        if (av.n) { CPaths ag = cl_offset_nz(&av, D / 2, 0.0005); T = cl_bool(&big, &ag, 2); cl_free(&ag); cl_free(&big); } else T = big;
    } else if (av.n) { CPaths d = cl_bool(&regu, &av, 2); T = cl_offset_nz(&d, -D / 2, 0.0005); cl_free(&d); } else T = cl_offset_nz(&regu, -D / 2, 0.0005);
    cl_free(&reg); cl_free(&av); cl_free(&regu);
    /* the DLL output: TAG 1 passes (M 800 .. M 1100: P points / A2 arcs, as chords within 1e-6) and the last tag's moves */
    int na = 0, cap = 4096, tag = 0, inpass = 0, pcap = 0;
    AmHm *hm = malloc(sizeof(AmHm) * cap);
    CPaths ps = { calloc(4096, sizeof(CPath)), 0 };
    while (fgets(ln, sizeof ln, h)) {
        double v[13]; int t = 0;
        if (sscanf(ln, "TAG %d", &t) == 1) { tag = t; na = 0; continue; }
        if (!strncmp(ln, "M 800", 5) && tag == 1 && ps.n < 4096) { inpass = 1; ps.p[ps.n].n = 0; ps.p[ps.n].xy = malloc(sizeof(double) * 2 * (pcap = 256)); continue; }
        if (!strncmp(ln, "M 1100", 6) && inpass) { inpass = 0; ps.n++; continue; }
        if (inpass) {
            CPath *c = &ps.p[ps.n];
            if (sscanf(ln, "P %lf %lf %lf", &v[0], &v[1], &v[2]) == 3) {
                if (c->n + 1 >= pcap) c->xy = realloc(c->xy, sizeof(double) * 2 * (pcap *= 2));
                c->xy[2 * c->n] = v[0]; c->xy[2 * c->n + 1] = v[1]; c->n++;
            } else if (sscanf(ln + (!strncmp(ln, "A2 ", 3) ? 2 : 1), " %lf %lf %lf %lf %lf %lf %lf %lf %lf %lf %lf %lf %lf", &v[0], &v[1], &v[2], &v[3], &v[4], &v[5], &v[6], &v[7], &v[8], &v[9], &v[10], &v[11], &v[12]) == 13) {
                double sx = c->n ? c->xy[2 * c->n - 2] : v[7], sy = c->n ? c->xy[2 * c->n - 1] : v[8];
                if (!c->n) { c->xy[0] = sx; c->xy[1] = sy; c->n = 1; }   /* an arc first: its start is the pass's first point (P0) */
                double sw = am_sweep(sx, sy, v[10], v[11], v[0], v[1], v[6] < 0), a0 = atan2(sy - v[1], sx - v[0]), dir = v[6] < 0 ? -1 : 1;
                int k = (int)ceil(fmax(sw / (2 * M_PI / 180), sw * sqrt(v[3] / 8e-6))); if (k < 1) k = 1;   /* chord error <= 1e-6 */
                for (int q = 1; q <= k; q++) {
                    if (c->n + 1 >= pcap) c->xy = realloc(c->xy, sizeof(double) * 2 * (pcap *= 2));
                    c->xy[2 * c->n] = v[0] + v[3] * cos(a0 + dir * sw * q / k); c->xy[2 * c->n + 1] = v[1] + v[3] * sin(a0 + dir * sw * q / k); c->n++;
                }
            }
            continue;
        }
        if (tag <= 1) continue;
        if (na == cap) hm = realloc(hm, sizeof(AmHm) * (cap *= 2));
        AmHm *q = &hm[na]; memset(q, 0, sizeof *q);
        if (sscanf(ln, "L %lf %lf %lf", &q->x, &q->y, &q->z) == 3) { q->arc = 0; na++; }
        else if (sscanf(ln, "A %lf %lf %lf %lf %lf %lf %lf %lf %lf %lf %lf %lf %lf", &q->cx, &q->cy, &v[0], &q->r, &v[1], &v[2], &q->nz, &v[3], &v[4], &v[5], &q->x, &q->y, &q->z) == 13) { q->arc = 1; na++; }
    }
    fclose(h);
    for (int i = 0; i < ps.n; i++) { CPath *c = &ps.p[i]; if (c->n > 2 && hypot(c->xy[0] - c->xy[2 * c->n - 2], c->xy[1] - c->xy[2 * c->n - 1]) < 1e-9) c->n--; }
    int nl = 0, nok = 0, nent = 0, nentok = 0; double worst = 0, wentry = 0;
    /* the DLL's entry of each pass and the order of the entries: the start of the first move at one height with both ends on the pass */
    int *eord = malloc(sizeof(int) * (ps.n + 1)), *rin = calloc(ps.n + 1, sizeof(int)), *eq = calloc(ps.n + 1, sizeof(int)), ne = 0; double *ex_ = malloc(sizeof(double) * (ps.n + 1)), *ey_ = malloc(sizeof(double) * (ps.n + 1));
    for (int k = 0; k < ps.n; k++) eord[k] = -1;
    for (int q = 1; q < na; q++) {
        if (fabs(hm[q].z - hm[q - 1].z) > 1e-6 || hypot(hm[q].x - hm[q - 1].x, hm[q].y - hm[q - 1].y) < 1e-6) continue;
        /* the pass the move lies on: the NEAREST one within 2e-3, entered before or not (passes of neighbouring chains run 4e-4 apart on l4:
           the first one within 2e-3 took pass 7 for pass 3 - area_mill.md 11.46) */
        int kn = -1; double dn = 2e-3;
        for (int k = 0; k < ps.n; k++) {
            if (ps.p[k].n < 2) continue;   /* a degenerate pass (out and back) too */
            double dk = fmax(path_dist(&ps.p[k], hm[q - 1].x, hm[q - 1].y), path_dist(&ps.p[k], hm[q].x, hm[q].y));
            if (dk < dn) { dn = dk; kn = k; }
        }
        if (kn >= 0 && eord[kn] < 0) { eq[kn] = q; eord[kn] = ne++; ex_[kn] = hm[q - 1].x; ey_[kn] = hm[q - 1].y; rin[kn] = q < 2 || fabs(hm[q - 2].z - hm[q - 1].z) > 1e-6; }
    }
    /* a pass entered by a ramp (the move before its first level move changes z): its level moves start at the ramp's end, not at its entry.
       Its entry, in the order: the rule (FUN_1801c05c0) from the previous entry - for the first pass from the 11.14 reference (traced: call 1
       measured from (0, 0) on l4) - in the orientation whose result is a DLL move point (else the level move's start stays) */
    {
        double px = ceil((fr[0] + fr[2]) / 2), py = ceil((fr[1] + fr[3]) / 2);
        if (getenv("MCAM_AL_START")) sscanf(getenv("MCAM_AL_START"), "%lf,%lf", &px, &py);   /* ours (testing): LinkStartX / Y as written to the plan, as the two references below */
        for (int e = 0; e < ne; e++) {
            int k = -1; for (int q = 0; q < ps.n && k < 0; q++) if (eord[q] == e) k = q;
            if (k < 0) continue;
            if (rin[k]) for (int o = 0; o < 2; o++) {
                CPath c = { malloc(sizeof(double) * 2 * ps.p[k].n), ps.p[k].n }; memcpy(c.xy, ps.p[k].xy, sizeof(double) * 2 * c.n);
                if (o) reverse_path(&c);
                am_enter_at(&c, px, py, 3 * plr);
                int hit = -1; double hd = 1e-3;
                for (int q = 0; q < na; q++) { double d = hypot(hm[q].x - c.xy[0], hm[q].y - c.xy[1]); if (d < hd) { hd = d; hit = q; } }
                if (hit >= 0) { ex_[k] = hm[hit].x; ey_[k] = hm[hit].y; o = 2; }   /* the DLL's own point, so the next entry is measured from it */
                free(c.xy);
            }
            px = ex_[k]; py = ey_[k];
        }
    }
    /* the ramp's fragment (FUN_1801af630, area_mill.md 11.29): every descent along a pass (xy moving, z falling, both ends on one pass) is
       a ramp on that pass; the pass entered next (the entry after it) is the target, the one entered before it the fragment linked from.
       area_mill_ramp_pick on the DLL's own passes, MinProfileRampDiameter = AREALINK_MINRAMP (default D: the oracle's b10.params) */
    {
        double mrd = getenv("AREALINK_MINRAMP") ? atof(getenv("AREALINK_MINRAMP")) : D;
        const CPath **cand = malloc(sizeof(CPath *) * (ps.n + 1)); for (int k = 0; k < ps.n; k++) cand[k] = &ps.p[k];
        int nr = 0, nrok = 0;
        for (int q = 1; q < na; q++) {
            if (!(hm[q].z < hm[q - 1].z - 1e-9) || hypot(hm[q].x - hm[q - 1].x, hm[q].y - hm[q - 1].y) < 1e-6) continue;
            int kr = -1; for (int k = 0; k < ps.n && kr < 0; k++) if (ps.p[k].n >= 2 && path_dist(&ps.p[k], hm[q - 1].x, hm[q - 1].y) < 2e-3 && path_dist(&ps.p[k], hm[q].x, hm[q].y) < 2e-3) kr = k;
            if (kr < 0) continue;
            int qe = q; while (qe + 1 < na && hm[qe + 1].z < hm[qe].z - 1e-9) qe++;   /* the ramp's end */
            int tg = -1, fr_ = -1, et = 1 << 30, ef = -1;
            for (int k = 0; k < ps.n; k++) if (eord[k] >= 0) { if (eq[k] > qe && eq[k] < et) { et = eq[k]; tg = k; } if (eq[k] < q && eq[k] > ef) { ef = eq[k]; fr_ = k; } }
            if (tg < 0) { q = qe; continue; }
            AmPickCtx lc = { &T, etol, plr, stay, hm[qe].z, ex_[tg], ey_[tg], cand, &ps.p[tg] };
            double px, py; int pk = area_mill_ramp_pick(cand, ps.n, tg, fr_, ex_[tg], ey_[tg], mrd, stay, am_pick_link, &lc, &px, &py);
            nr++; int good = pk == kr && (pk == tg || hypot(px - hm[qe].x, py - hm[qe].y) < 1e-3); nrok += good;   /* on the target itself the end is its entry (11.14 / 11.19, checked above) */
            fprintf(fp, "  ramp at move %d on pass %d (DLL) for pass %d from %d: picked %d, end (%.4f, %.4f) vs DLL (%.4f, %.4f)%s\n", q, kr, tg, fr_, pk, px, py, hm[qe].x, hm[qe].y, good ? "" : " DIFF");
            q = qe;
        }
        fprintf(fp, "ramp fragments: %d / %d as FUN_1801af630 (the pass; on another pass also its end point within 0.001)\n", nrok, nr);
        free(cand);
    }
    for (int i = 1; i < na; i++) {
        if (!am_is_link_arc(&hm[i], plr) || am_is_link_arc(&hm[i - 1], plr)) continue;
        int j = i;                                 /* the link: link arcs, with at most one line between two of them */
        for (;;) {
            if (j + 1 < na && am_is_link_arc(&hm[j + 1], plr)) j++;
            else if (j + 2 < na && !hm[j + 1].arc && am_is_link_arc(&hm[j + 2], plr)) j += 2;
            else break;
        }
        double Ex = hm[i - 1].x, Ey = hm[i - 1].y, Sx = hm[j].x, Sy = hm[j].y, z = hm[j].z, tex, tey, tsx = 1, tsy = 0;
        if (core) {   /* both ends on pieces, else a lead (or a lead's arc read as a link) */
            int onE = 0, onS = 0;
            for (int k = 0; k < ps.n; k++) { if (path_dist(&ps.p[k], Ex, Ey) < 1e-4) onE = 1; if (path_dist(&ps.p[k], Sx, Sy) < 1e-4) onS = 1; }
            if (!onE || !onS) { i = j; continue; }
        }
        const AmHm *a = &hm[i - 1];
        if (a->arc) { double rx = Ex - a->cx, ry = Ey - a->cy, l = hypot(rx, ry); tex = (a->nz > 0 ? -ry : ry) / l; tey = (a->nz > 0 ? rx : -rx) / l; }
        else { const AmHm *pp = &hm[i >= 2 ? i - 2 : 0]; double l = hypot(Ex - pp->x, Ey - pp->y); tex = l > 0 ? (Ex - pp->x) / l : 1; tey = l > 0 ? (Ey - pp->y) / l : 0; }
        if (j + 1 < na) {
            const AmHm *b = &hm[j + 1];
            if (b->arc) { double rx = Sx - b->cx, ry = Sy - b->cy, l = hypot(rx, ry); tsx = (b->nz > 0 ? -ry : ry) / l; tsy = (b->nz > 0 ? rx : -rx) / l; }
            else { double l = hypot(b->x - Sx, b->y - Sy); if (l > 0) { tsx = (b->x - Sx) / l; tsy = (b->y - Sy) / l; } }
        }
        MB o = { 0 };
        int ok = am_profile_link(&o, &T, etol, Ex, Ey, tex, tey, Sx, Sy, tsx, tsy, plr, stay, z, 1);
        double dev = 0; int kb = i;
        for (int q = 0; ok && q < o.n; q++) {
            if (!o.m[q].arc || (q + 1 < o.n && o.m[q + 1].arc == o.m[q].arc)) continue;   /* each arc's last move */
            while (kb <= j && !hm[kb].arc) kb++;
            if (kb > j) { dev = 1e9; break; }
            /* the DLL writes an arc in pieces (over 180 degrees): the pieces with the same centre are one arc */
            while (kb + 1 <= j && hm[kb + 1].arc && hypot(hm[kb + 1].cx - hm[kb].cx, hm[kb + 1].cy - hm[kb].cy) < 1e-6) kb++;
            dev = fmax(dev, fmax(hypot(o.m[q].cx - hm[kb].cx, o.m[q].cy - hm[kb].cy), hypot(o.m[q].p.x - hm[kb].x, o.m[q].p.y - hm[kb].y)));
            kb++;
        }
        while (kb <= j && !hm[kb].arc) kb++;
        if (kb <= j) dev = 1e9;
        nl++; if (ok && dev < 1e-3) nok++;
        worst = fmax(worst, ok ? dev : 1e9);
        int pi = -1;
        for (int k = 0; k < ps.n && pi < 0; k++) if (path_dist(&ps.p[k], Sx, Sy) < 1e-4) pi = k;
        double ed = -1;
        if (pi >= 0) {
            /* the pass as the passes plan wrote it (first vertex = P0, the fragment's end) in the toolpath's direction (the DLL writes the passes
               before the linker orients them): the orientation whose tangent at S is the DLL's leaving tangent; entered from the previous
               pass's entry point (FUN_1801c05c0: the previous fragment's end = its entry), not from E (after a ramp E is the ramp's end) */
            CPath c = { malloc(sizeof(double) * 2 * ps.p[pi].n), ps.p[pi].n }; memcpy(c.xy, ps.p[pi].xy, sizeof(double) * 2 * c.n);
            double x0 = c.xy[0], y0 = c.xy[1];
            {
                CPath t = { malloc(sizeof(double) * 2 * c.n), c.n }; memcpy(t.xy, c.xy, sizeof(double) * 2 * c.n);
                rotate_to(&t, Sx, Sy);
                if ((t.xy[2] - t.xy[0]) * tsx + (t.xy[3] - t.xy[1]) * tsy < 0) { reverse_path(&c); rotate_to(&c, x0, y0); }
                free(t.xy);
            }
            /* the reference (FUN_1801c05c0: FUN_18027a590 from the previous fragment's end, traced HMM_TRACE=1801c05c0,18027a590:O on l4,
               area_mill.md 11.22): the entry of the pass before pi in the DLL's order; for the first pass of the order the 11.14 reference
               (traced: call 1 measured from (0, 0) = RoundUp of the frame centre) - not E, which after a ramp is the ramp's end */
            double rx = ceil((fr[0] + fr[2]) / 2), ry = ceil((fr[1] + fr[3]) / 2);
            if (getenv("MCAM_AL_START")) sscanf(getenv("MCAM_AL_START"), "%lf,%lf", &rx, &ry);   /* ours (testing): LinkStartX / Y as written */
            { int bk = -1; for (int k = 0; k < ps.n; k++) if (eord[k] >= 0 && eord[pi] >= 0 && eord[k] < eord[pi] && (bk < 0 || eord[k] > eord[bk])) bk = k;
              if (bk >= 0) { rx = ex_[bk]; ry = ey_[bk]; } else if (eord[pi] < 0) { rx = Ex; ry = Ey; }   /* entry not found: E */
              /* Core: an open previous piece ends at its last point (11.61 item 2), which is E when the link leaves it */
              if (core && bk >= 0 && ps.p[bk].n > 1 && hypot(ps.p[bk].xy[0] - ps.p[bk].xy[2 * ps.p[bk].n - 2], ps.p[bk].xy[1] - ps.p[bk].xy[2 * ps.p[bk].n - 1]) > 1e-6) { rx = Ex; ry = Ey; } }
            am_enter_at(&c, rx, ry, 3 * plr);
            ed = hypot(c.xy[0] - Sx, c.xy[1] - Sy);
            if (ed > 1e-3) fprintf(fp, "  (entry miss: ours (%.4f %.4f) from (%.4f %.4f); P0 (%.4f %.4f))\n", c.xy[0], c.xy[1], rx, ry, x0, y0);
            free(c.xy);
            nent++; if (ed < 1e-3) nentok++; wentry = fmax(wentry, ed);
        }
        fprintf(fp, "link E (%.4f %.4f) -> S (%.4f %.4f): %s dev %.6f; entry %s %.6f\n", Ex, Ey, Sx, Sy, ok ? "linked" : "NO LINK", ok ? dev : -1,
                pi >= 0 ? "dev" : "(pass not found)", ed);
        free(o.m);
        i = j;
    }
    /* the first pass's start (area_mill.md 11.14): reference (RoundUp(frame centre x), RoundUp(y)); for every DLL pass its point nearest the
       reference moved on 3 PLR (either orientation: the DLL's passes are written before the linker orients them); printed when a DLL move
       ends there - expected: the DLL's first pass (a later pass is entered from the previous end) */
    {
        double sx = ceil((fr[0] + fr[2]) / 2), sy = ceil((fr[1] + fr[3]) / 2);
        if (getenv("MCAM_AL_START")) sscanf(getenv("MCAM_AL_START"), "%lf,%lf", &sx, &sy);   /* ours (testing): LinkStartX / Y as written */
        int nhit = 0;
        for (int k = 0; k < ps.n; k++) {
            if (ps.p[k].n <= 2) continue;
            for (int o = 0; o < 2; o++) {
                CPath c = { malloc(sizeof(double) * 2 * ps.p[k].n), ps.p[k].n }; memcpy(c.xy, ps.p[k].xy, sizeof(double) * 2 * c.n);
                if (o) reverse_path(&c);
                am_enter_at(&c, sx, sy, 3 * plr);
                int hit = -1; for (int q = 0; q < na && hit < 0; q++) if (hypot(hm[q].x - c.xy[0], hm[q].y - c.xy[1]) < 1e-3) hit = q;
                if (hit >= 0) { nhit++; fprintf(fp, "first pass start: reference (%g %g), pass %d %s: (%.4f %.4f) = DLL move %d\n", sx, sy, k, o ? "reversed" : "as written", c.xy[0], c.xy[1], hit); }
                free(c.xy);
            }
        }
        if (!nhit) fprintf(fp, "first pass start: reference (%g %g): no pass's start found in the toolpath\n", sx, sy);
    }
    fprintf(fp, "%d DLL links: %d reproduced within 0.001 (worst %.6f); entry points %d / %d within 0.001 (worst %.6f)\n", nl, nok, worst, nentok, nent, wentry);
    free(hm); free(eord); free(rin); free(ex_); free(ey_); cl_free(&ps); cl_free(&T);
    return 0;
}
