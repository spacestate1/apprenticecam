/* mp_nciloop_thd.c - lathe threads (NCI 200 / 201) for the MP NCI loop; included by mp_nciloop.c.
 *
 * Sources (decomp/mcpost_nciread.c):
 *   CPostReadNci::rd200 @18010e920, rd201 @18010ea60 (fields: formats/mp/nci_fields.txt, slots nci_slot_binds.tsv)
 *   ReadLoop case 200 / 0xc9 (l.25130-25155): rd201, Get1025, pthread0$, CPostThread::ProcessThread, ZeroAfterOutput,
 *     ToolchangeEndPostblockCall or pthd_end$
 *   CPostThread (l.37710-38900): ctor @180154170, AdjustThreadPositive @180154250, InitThreadPrm @180154320,
 *     IsInternalThread @180154820, LonghandThread @180154840, PostThread @180155670, ProcessThread @180155730,
 *     ResetThreadPrm @1801558b0, SetDefaultThreadFlat @180155cf0, SetEqualAreaData @180155d30, SetEqualDepthData
 *     @180155f30, SetThreadPoint @180155f80, ThreadArea @180156000; CPostMath::quad @1800c7ee0 (mcpost_run.c)
 * The CPostThread object lives for the whole run (CPostRunComponents +0x288): fields not set by a thread keep the
 * previous thread's values (e.g. +0xf0 only when thdangle$ < 0). Field names below are ours, offsets Mastercam's. */

typedef struct {
    double x1, x2, z1, z2, x3;        /* +0x08 +0x10 +0x18 +0x20 +0x28 (AdjustThreadPositive signs them) */
    double lead, first, last, zclr;   /* +0x30 +0x38 +0x40 +0x48 */
    double a1, a2;                    /* +0x50 +0x58 */
    short type, nspring;              /* +0x60 +0x62 */
    double finish;                    /* +0x68 */
    short nstarts;                    /* +0x78 */
    double xclr, angle;               /* +0x80 +0x88 */
    char equcut;                      /* +0x90 */
    short ncuts, nstartdir;           /* +0x92 +0x94 */
    char face;                        /* +0x96 */
    double flat, dpc, taper;          /* +0x98 depth per cut (equal depth) +0xa0, +0xa8 */
    double area, apc, depth_cur;      /* +0xb0 +0xb8 area per cut, +0xc0 */
    double xs, zs;                    /* +0xc8 (200) +0xd0 */
    double k, atot, depth, aoff, xpos;/* +0xd8 +0xe0 +0xe8 +0xf0 +0xf8 */
    char internal;                    /* +0x100 */
    int init;
} Thd;

static Thd g_thd;

/* CPostThread::CPostThread @180154170 */
static Thd *thd_obj(void)
{
    if (!g_thd.init) {
        memset(&g_thd, 0, sizeof g_thd);
        g_thd.xs = 1.0; g_thd.zs = 1.0;     /* +200 / +0xd0 = 1.0 */
        g_thd.ncuts = 0; g_thd.nstartdir = 1;   /* +0x92 (int) = 0x10000 */
        g_thd.init = 1;
    }
    return &g_thd;
}

/* CPostReadNci::rd200 @18010e920 */
static void rd200(Nci *N, const char *p)
{
    static const char *const nm[] = {"nspring$", "thdfinish$", "thdpulloff$", "nstarts$", "thdxclr$", "thdangle$",
                                     "thdequcut$", "thdncuts$"};
    rd_list(N, p, nm, 8);
    V("nstartdir$") = V("nstarts$") < 0.0 ? -1.0 : 1.0;
    V("nstarts$") = fabs(V("nstarts$"));
}

/* CPostReadNci::rd201 @18010ea60 */
static void rd201(Nci *N, const char *p)
{
    static const char *const nm[] = {"thdx1$", "thdx2$", "thdz1$", "thdz2$", "thdlead$", "thdfirst$", "thdlast$",
                                     "thdzclr$", "thda1$", "thda2$", "thdtype$", "thdx3$"};
    rd_list(N, p, nm, 12);
    if (V("add_thdzclr$") != 0.0) {
        double *zc = VR(N->r, "thdzclr$", 0), *x1 = VR(N->r, "thdx1$", 0), *x2 = VR(N->r, "thdx2$", 0),
               *x3 = VR(N->r, "thdx3$", 0), *z1 = VR(N->r, "thdz1$", 0), *z2 = VR(N->r, "thdz2$", 0);
        if (*z1 <= *z2 && *z2 != *z1) *zc = -*zc;
        double t = tan(atan((*x2 - *x3) / (*z1 - *z2)));
        double c = *zc;
        *x1 = t * c + *x1;
        *x2 = t * c + *x2;
        *z1 = *zc + *z1;
        *zc = 0.0;
    }
    double *ld = VR(N->r, "thdlead$", 0);
    if (*ld < 0.0) *ld = -1.0 / *ld;
    double *ty = VR(N->r, "thdtype$", 0);
    if (*ty < 10.0) { *VR(N->r, "thdface$", 0) = 0.0; *VR(N->r, "thdface$", 2) = 0.0; }
    else { *ty -= 10.0; *VR(N->r, "thdface$", 0) = 1.0; *VR(N->r, "thdface$", 2) = 1.0; }
    get_feed(N, -fabs(*ld));
}

/* CPostThread::SetThreadPoint @180155f80 (face thread: x$ takes the z value, z$ the x value) */
static void thd_point(Nci *N, char face, double x, double z)
{
    if (face) { V("x$") = z; V("z$") = x; }
    else { V("x$") = x; V("z$") = z; }
}
/* CPostThread::ThreadArea @180156000 */
static double thd_area(double k, double flat, double d) { return (k * d + flat) * d; }
/* CPostMath::quad @1800c7ee0 */
static double thd_quad(double a, double b, double c)
{
    if (fabs(a) <= 0.0001 && fabs(a) != 0.0001) return -(c / b);
    return (sqrt(b * b - a * 4.0 * c) - b) / (a * 2.0);
}

/* CPostThread::InitThreadPrm @180154320 */
static void thd_init(Nci *N, Thd *t)
{
    t->face = (char)(int)V("thdface$");
    t->equcut = (char)(int)V("thdequcut$");
    t->type = (short)(int)V("thdtype$");
    t->x1 = V("thdx1$"); t->x2 = V("thdx2$"); t->x3 = V("thdx3$");
    t->z1 = V("thdz1$"); t->z2 = V("thdz2$");
    t->zclr = V("thdzclr$"); t->xclr = V("thdxclr$"); t->a1 = V("thda1$"); t->angle = V("thdangle$");
    /* IsInternalThread @180154820 */
    t->internal = fabs(t->x1) <= fabs(t->x2) && fabs(t->x2) != fabs(t->x1);
    /* AdjustThreadPositive @180154250 (xs, zs, x1, x2, z1, z2, x3) */
    if (0.0 < t->x1 || t->x1 == 0.0) t->xs = 1.0;
    else { t->xs = -1.0; t->x1 = -t->x1; t->x2 = -t->x2; t->x3 = -t->x3; }
    if (t->x1 <= t->x2 && t->x2 != t->x1) { t->xs = -t->xs; t->x1 = -t->x1; t->x2 = -t->x2; t->x3 = -t->x3; }
    if (t->z1 <= t->z2 && t->z2 != t->z1) { t->zs = -1.0; t->z1 = -t->z1; t->z2 = -t->z2; }
    else t->zs = 1.0;
    t->taper = atan((t->x2 - t->x3) / (t->z1 - t->z2));
    V("thdtaper$") = t->taper * 57.29577951308233;
    t->depth = fabs(t->x1 - t->x2);
    V("thddepth$") = fabs(t->x1 - t->x2);
    V("thdlng$") = fabs(t->z1 - t->z2);
    /* SetDefaultThreadFlat @180155cf0 (internal, thdface$, thdlead$, &thdflat$) */
    if (t->internal && V("thdface$") != 1.0) V("thdflat$") = V("thdlead$") / 12.0;
    else V("thdflat$") = V("thdlead$") / 6.0;
}

/* CPostThread::ResetThreadPrm @1801558b0 (after the pthdface$ / pthdext$ / pthdint$ postblock) */
static void thd_reset(Nci *N, Thd *t)
{
    t->nspring = (short)post_round(V("nspring$"));
    t->nstarts = (short)post_round(V("nstarts$"));
    t->nstartdir = (short)(int)V("nstartdir$");
    t->a1 = V("thda1$"); t->a2 = V("thda2$");
    t->first = V("thdfirst$"); t->last = V("thdlast$");
    t->ncuts = (short)post_round(V("thdncuts$"));
    double d = V("thddepth$");
    V("thddepth$") = fabs(d);
    t->depth = fabs(d);
    t->flat = V("thdflat$");
    t->finish = V("thdfinish$");
    t->lead = V("thdlead$");
    if (!t->equcut) {
        /* SetEqualAreaData @180155d30 (depth, finish, first, last, a1, a2, flat, &k, &apc, &atot, &ncuts) */
        int set = 0;
        t->k = (tan(fabs(t->a2 - t->a1)) + tan(fabs(t->a1))) * 0.5;
        double rem = (t->depth - t->finish) - t->last;
        t->atot = thd_area(t->k, t->flat, rem);
        if (t->ncuts == 0) {
            if (t->first == 0.0) t->apc = thd_area(t->k, t->flat, t->depth - t->finish) - thd_area(t->k, t->flat, rem);
            else t->apc = thd_area(t->k, t->flat, t->first);
            if (t->apc <= 5e-08 && t->apc != 5e-08) t->apc = 5e-08;
            double n = floor(t->atot / t->apc + 1.0);
            t->ncuts = (short)(int)n;
            if (10000 < (short)(int)n) t->ncuts = 10000;
            set = 1;
        }
        t->apc = t->atot / (double)(int)t->ncuts;
        if (set) V("thdncuts$") = (double)(int)t->ncuts;
    } else {
        /* SetEqualDepthData @180155f30 (|thddepth$|, finish, first, last, &dpc, &ncuts) */
        double rem = (fabs(d) - t->finish) - t->last;
        if (t->ncuts == 0) {
            double q = rem / t->first;            /* cvttsd2si: NaN / out of range -> 0x80000000 */
            t->ncuts = (short)(q == q && q > -2147483649.0 && q < 2147483648.0 ? (int)q : INT_MIN);
            if (t->ncuts < 1) t->ncuts = 1;
        }
        t->dpc = rem / (double)(int)t->ncuts;
    }
    if (1e-12 < t->last) t->ncuts = t->ncuts + 1;
    if (t->angle < 0.0) t->aoff = tan(-t->angle) * t->depth;
}

/* CPostThread::PostThread @180155670: type 0 / 3 pthrg32_N$, else pthrg92_N$ (N 1..4); 1 = ok */
static int thd_post(Nci *N, short type, short n)
{
    static const char *const g32[] = {"pthrg32_1$", "pthrg32_2$", "pthrg32_3$", "pthrg32_4$"};
    static const char *const g92[] = {"pthrg92_1$", "pthrg92_2$", "pthrg92_3$", "pthrg92_4$"};
    if (n < 1 || n > 4) return 1;
    return BC(N->r, (type == 0 || type == 3) ? g32[n - 1] : g92[n - 1]) ? 1 : 0;
}

/* the x clearance position (+0xf8) at z offset zz (LonghandThread's repeated block) */
static void thd_xpos(Thd *t, double zz, double *tz)
{
    double tt = tan(t->taper);
    *tz = tt * zz;
    if (t->taper <= 0.0) t->xpos = t->xclr + t->x3 + t->depth;
    else t->xpos = t->depth / (1.0 - tan(t->angle) * tt) + *tz + t->x2 + t->xclr;
}
/* the depth of cut i (+0xc0; +0xb0 for equal area) */
static double thd_cut_depth(Thd *t, int i)
{
    double d;
    if (t->last <= 1e-12 || i != t->ncuts) {
        if (!t->equcut) { t->area = (double)i * t->apc; d = thd_quad(t->k, t->flat, -((double)i * t->apc)); }
        else d = (double)i * t->dpc;
    } else if (!t->equcut) {
        d = (double)(i - 1) * t->apc;
        t->area = d;
        d = thd_quad(t->k, t->flat, -d) + t->last;
    } else d = (double)(i - 1) * t->dpc + t->last;
    t->depth_cur = d;
    return d;
}
/* the angled-infeed z shift at the current depth */
static double thd_zshift(Thd *t, double zz)
{
    double ta = tan(t->angle);
    return ((t->depth - t->depth_cur) * ta) / (1.0 - tan(t->taper) * ta) + zz + t->z1;
}

/* CPostThread::LonghandThread @180154840; 1 = ok */
static int thd_longhand(Nci *N, Thd *t)
{
    double *pass = VR(N->r, "thdpass$", 0);
    double zcur = 0.0, d19 = 0.0, d20 = 0.0, zfirst = 0.0;
    {   /* SetVarValue(var_thddepth_, 0.0, 1) (l.38038): k 1 = the PREVIOUS value (+0x18), skipped when +0x68 bit 0x8 (CPostMath::SetVarValue
           @1800c17f0, mcpost_run.c); the current value stays (a G76 thread's pg76$ outputs it: mp.dll P4330, before 2026-12-19 ours P0) */
        int vi_ = vi(N->r, "thddepth$");
        if (vi_ >= 0 && vi_ < N->r->nvars && !(N->r->vars[vi_].f68 & 0x8)) N->r->vars[vi_].v[1] = 0.0;
    }
    for (int run = 0; run < 2; run++) {           /* 0: positions only (the last z), 1: output */
        double zoff = run == 0 ? 0.0 : (t->zclr + t->z1) - zcur;
        for (int i = 1; i <= t->ncuts; i++) {
            double zprev = zcur, tz, z;
            *pass = (double)i;
            thd_xpos(t, t->zclr, &tz);
            thd_cut_depth(t, i);
            if (t->type == 2) z = t->zclr + t->z1;
            else if (t->type == 3) {
                if (i == 1) { d20 = t->zclr + t->z1; zprev = d20 + zoff; }
                d19 = thd_zshift(t, t->zclr);
                if (i % 2 == 0) z = zprev - (d19 - d20);
                else z = (d19 - d20) + zprev;
                d20 = d19;
            } else z = thd_zshift(t, t->zclr);
            if (t->angle < 0.0) z += t->aoff;
            zcur = z;
            double zstart = z;
            if (i == 1) zfirst = z;
            double rem = t->depth - t->depth_cur, xcut;
            if (t->type == 2) xcut = tz + t->x2 + rem;
            else xcut = rem / (1.0 - tan(t->taper) * tan(t->angle)) + tz + t->x2;
            double xbot = rem + t->x3;
            if (run == 0) continue;
            if (t->type == 1) {
                thd_point(N, t->face, t->xs * t->xpos, z * t->zs);
                if (!BC(N->r, "pthrg76_1$")) return 0;
                i = t->ncuts;
                continue;
            }
            for (int s = 0; s < t->nstarts; s++) {
                V("thddepth$") = t->depth;
                thd_point(N, t->face, t->xpos * t->xs, z * t->zs);
                if (!thd_post(N, t->type, 1)) return 0;
                thd_point(N, t->face, xcut * t->xs, z * t->zs);
                if (!thd_post(N, t->type, 2) || !BC(N->r, "pg32$")) return 0;
                thd_point(N, t->face, xbot * t->xs, t->z2 * t->zs);
                if (!thd_post(N, t->type, 3)) return 0;
                if (1 < t->nstarts) {
                    double zz = s + 1 == t->nstarts ? t->zclr
                              : (((double)(s + 1) * t->lead) / (double)(int)t->nstarts) * (double)(int)t->nstartdir + t->zclr;
                    thd_xpos(t, zz, &tz);
                    thd_cut_depth(t, i);
                    if (t->type == 2) z = zz + t->z1;
                    else if (t->type == 3) {
                        if (i % 2 == 0) z = ((zstart - (d19 - d20)) + zz) - t->zclr;
                        else z = ((d19 - d20) + zstart + zz) - t->zclr;
                    } else z = thd_zshift(t, zz);
                    if (t->angle < 0.0) z += t->aoff;
                    rem = t->depth - t->depth_cur;
                    if (t->type == 2) xcut = tz + t->x2 + rem;
                    else xcut = rem / (1.0 - tan(t->taper) * tan(t->angle)) + tz + t->x2;
                    xbot = rem + t->x3;
                }
                thd_point(N, t->face, t->xpos * t->xs, t->z2 * t->zs);
                if (!thd_post(N, t->type, 4)) return 0;
            }
        }
    }
    if (t->type == 1) return 1;
    for (int sp = 1; sp <= t->nspring; sp++) {     /* spring passes at full depth */
        *pass += 1.0;
        double zz = t->zclr, tt = tan(t->taper);
        double xcut = tt * zz + t->x2, z = zz + t->z1;
        if (t->angle < 0.0) z += t->aoff;
        if (t->taper <= 0.0) t->xpos = t->x3 + t->xclr + t->depth;
        else t->xpos = t->depth / (1.0 - tan(t->angle) * tt) + xcut + t->xclr;
        V("thddepth$") = z;                         /* (sic: LonghandThread l.343-347 stores the z here) */
        for (int s = 0; s < t->nstarts; s++) {
            thd_point(N, t->face, t->xpos * t->xs, z * t->zs);
            if (!thd_post(N, t->type, 1)) return 0;
            thd_point(N, t->face, xcut * t->xs, z * t->zs);
            if (!thd_post(N, t->type, 2) || !BC(N->r, "pg32$")) return 0;
            thd_point(N, t->face, t->xs * t->x3, t->z2 * t->zs);
            if (!thd_post(N, t->type, 3)) return 0;
            if (1 < t->nstarts) {
                zz = s + 1 == t->nstarts ? t->zclr
                   : (((double)(s + 1) * t->lead) / (double)(int)t->nstarts) * (double)(int)t->nstartdir + t->zclr;
                tt = tan(t->taper);
                xcut = tt * zz + t->x2; z = zz + t->z1;
                if (t->angle < 0.0) z += t->aoff;
                if (t->taper <= 0.0) t->xpos = t->x3 + t->xclr + t->depth;
                else t->xpos = t->depth / (1.0 - tan(t->angle) * tt) + xcut + t->xclr;
            }
            thd_point(N, t->face, t->xpos * t->xs, t->z2 * t->zs);
            if (!thd_post(N, t->type, 4)) return 0;
        }
    }
    if (t->type == 0 || t->type == 3) thd_point(N, t->face, t->xpos * t->xs, zfirst * t->zs);
    return BC(N->r, "pg32e$") ? 1 : 0;
}

/* CPostThread::ProcessThread @180155730; 1 = ok */
static int thd_process(Nci *N)
{
    Thd *t = thd_obj();
    thd_init(N, t);
    const char *blk = V("thdface$") == 1.0 ? "pthdface$" : t->internal ? "pthdint$" : "pthdext$";
    if (!BC(N->r, blk)) return 0;
    thd_reset(N, t);
    if (V("thdtype$") == 1.0) {
        if (!BDEF(N->r, "pthrg76_1$") || thd_longhand(N, t)) return BC(N->r, "pg76$") ? 1 : 0;
        return 0;
    }
    return thd_longhand(N, t);
}

/* ReadLoop case 200 / 0xc9 (mcpost_nciread.c l.25130-25155): returns as dispatch() */
static int case_thread(Nci *N, NRec *rc)
{
    if (!comments_on_path(N)) return 0;
    if (rc->g == 200) { rd200(N, rc->prm); return 1; }
    rd201(N, rc->prm);
    get1025(N);
    if (!BC(N->r, "pthread0$") || !thd_process(N)) return 0;
    zero_after_output(N);
    return motion_end(N, "pthd_end$") < 0 ? -1 : 1;
}
