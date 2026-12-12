/* auto_drill.c - see auto_drill.h. Line numbers: decomp/mcmill_all.c */
#include "auto_drill.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* DAT_180435ed0 (inch: diameter, tap drill, threads per inch) and DAT_1804363e0 (mm: diameter, tap drill, pitch), read from mcmill.dll */
static const double TAP_IN[][3] = {
    {0.06,0.0469,80.0}, {0.073,0.0595,64.0}, {0.073,0.0595,72.0}, {0.086,0.07,56.0}, {0.086,0.07,64.0}, {0.099,0.0785,48.0},
    {0.099,0.082,56.0}, {0.112,0.086,36.0}, {0.112,0.089,40.0}, {0.112,0.0935,48.0}, {0.125,0.1015,40.0}, {0.125,0.104,44.0},
    {0.138,0.1065,32.0}, {0.138,0.113,40.0}, {0.164,0.136,32.0}, {0.164,0.136,36.0}, {0.19,0.1495,24.0}, {0.19,0.159,32.0},
    {0.216,0.177,24.0}, {0.216,0.182,28.0}, {0.242,0.1935,20.0}, {0.242,0.201,24.0}, {0.25,0.201,20.0}, {0.25,0.213,28.0},
    {0.3125,0.257,18.0}, {0.3125,0.272,24.0}, {0.375,0.3125,16.0}, {0.375,0.332,24.0}, {0.4375,0.368,14.0}, {0.4375,0.3906,20.0},
    {0.5,0.4219,13.0}, {0.5,0.4531,20.0}, {0.5625,0.4844,12.0}, {0.5625,0.5156,18.0}, {0.625,0.5312,11.0}, {0.625,0.5781,18.0},
    {0.75,0.6562,10.0}, {0.75,0.6875,16.0}, {0.875,0.7656,9.0}, {0.875,0.8125,14.0}, {1.0,0.875,8.0}, {1.0,0.9219,12.0},
    {1.125,0.9844,7.0}, {1.125,1.0469,12.0}, {1.25,1.1094,7.0}, {1.25,1.1719,12.0}, {1.375,1.2187,6.0}, {1.375,1.2969,12.0},
    {1.5,1.3437,6.0}, {1.5,1.4219,12.0}, {1.75,1.5625,5.0}, {2.0,1.7812,4.5},
    {0,0,0} };
static const double TAP_MM[][3] = {
    {1.0,0.75,0.25}, {1.1,0.85,0.25}, {1.2,0.95,0.25}, {1.4,1.1,0.3}, {1.6,1.25,0.35}, {1.8,1.45,0.35},
    {2.0,1.6,0.4}, {2.2,1.75,0.45}, {2.5,2.05,0.45}, {3.0,2.5,0.5}, {3.5,2.9,0.6}, {4.0,3.3,0.7},
    {4.5,3.7,0.75}, {5.0,4.2,0.8}, {6.0,5.0,1.0}, {7.0,6.0,1.0}, {8.0,6.8,1.25}, {9.0,7.8,1.25},
    {10.0,8.5,1.5}, {11.0,9.5,1.5}, {12.0,10.2,1.75}, {14.0,12.0,2.0}, {16.0,14.0,2.0}, {18.0,15.5,2.5},
    {20.0,17.5,2.5}, {22.0,19.5,2.5}, {24.0,21.0,3.0}, {27.0,24.0,3.0}, {30.0,26.5,3.5}, {33.0,29.5,3.5},
    {36.0,32.0,4.0}, {39.0,35.0,4.0}, {42.0,37.5,4.5}, {45.0,40.5,4.5}, {48.0,43.0,5.0}, {52.0,47.0,5.0},
    {56.0,50.5,5.5}, {60.0,54.5,5.5}, {64.0,58.0,6.0}, {68.0,62.0,6.0},
    {0,0,0} };
/* DAT_1804367b8 {type, ?, string id} with mcmillres 2301..2307 */
static const int FT[9] = { 3, 4, 4, 5, 5, 6, 7, 10, 2 };

/* FUN_180013d50 l.15290-15350 */
void adr_defaults(AdrOpt *o, int metric) {
    memset(o, 0, sizeof *o);
    o->spot = 1; o->spot_max = metric ? -6 : -0.25; o->spot_dia = metric ? 10 : 0.5; o->chamfer_size = metric ? 0.8 : 0.03;
    o->pre = 1; o->pre_min = metric ? 9.5 : 0.375; o->pre_inc = metric ? 9.5 : 0.375; o->pre_stock = metric ? 1.0 : 0.04;
    o->dia_tol = metric ? 0.0006 * 25.4 : 0.0006;
    o->arc_dia = 1.0;                                    /* DAT_1804fd308 (l.15325, in both units) */
}
static int is_tap(const AdrCtx *c) { return (unsigned)(c->o.finish - 1) < 4 ? c->o.finish : 0; }   /* FUN_180017500 l.17705 */

/* FUN_18000c6f0 l.10430-10500: a selection by the smallest diameter, the first of equal ones first */
void adr_lib_sort(AdrTool *t, int n) {
    for (int i = 1; i < n; i++) { AdrTool x = t[i]; int j = i; for (; j > 0 && t[j - 1].dia > x.dia; j--) t[j] = t[j - 1]; t[j] = x; }
}
/* FUN_180017830 l.17855-18380: the part's tools (exact), then the library's: MODE 0 exact, -1 exact else the entry of the type before the first one
   with D >= DIA, 1 exact else the last one with D <= DIA's next (FUN_180017520). Found: 1 in *OUT (ref = the part's tool when ADD, the library's else),
   2 = found in the library and not in the part */
int adr_find(AdrCtx *c, int mode, int type, double dia, double thread, int add, AdrTool *out) {
    double e = c->o.dia_tol + 1e-6;
    #define DM(t) ((t).type == type && fabs((t).dia - dia) <= e)
    #define TM(t) (thread <= c->tol || fabs((t).pitch - thread) <= e)
    for (int i = 0; i < c->npart; i++) if (DM(c->part[i]) && (thread <= 0 || fabs(c->part[i].pitch - thread) <= e)) { *out = c->part[i]; return 1; }
    int k = -1;
    for (int i = 0; i < c->nlib && k < 0; i++) if (DM(c->lib[i]) && TM(c->lib[i])) k = i;
    if (k < 0 && mode < 0) {
        for (int i = 0; i < c->nlib; i++) if (c->lib[i].type == type && TM(c->lib[i]) && dia <= c->lib[i].dia) {
            for (int j = i - 1; j >= 0 && k < 0; j--) if (c->lib[j].type == type) k = j;
            break; }
    } else if (k < 0 && mode > 0) {
        for (int i = c->nlib - 1; i >= 0; i--) if (c->lib[i].type == type && TM(c->lib[i]) && c->lib[i].dia <= dia) {
            for (int j = i + 1; j < c->nlib && k < 0; j++) if (c->lib[j].type == type) k = j;
            break; }
    }
    #undef DM
    #undef TM
    if (k < 0) return 0;
    *out = c->lib[k];
    if (mode && fabs(out->dia - dia) >= c->tol)          /* l.18075-18085: the closest one is in the part already */
        for (int i = 0; i < c->npart; i++) if (c->part[i].type == type && fabs(c->part[i].dia - out->dia) <= e && (thread <= 0 || fabs(c->part[i].pitch - out->pitch) <= e)) { *out = c->part[i]; return 1; }
    if (add && c->add) {                                 /* init_tl_ent + store_ent_assoc + FUN_18000bcd0 */
        int r = c->add(c->u, out->ref); if (r < 0) return 0;
        out->ref = r; c->part = realloc(c->part, (size_t)(c->npart + 1) * sizeof *c->part); c->part[c->npart++] = *out;
    }
    return 2;
}
/* mccore pack_string (0x1806f2e00, read from its disassembly; run in tools/tests/auto_drill_oracle.sh through FUN_1800175d0): a place-holder = the first of
   "~!@#$%^&*()_+-={}[]|:;'<>,.?/`" not in the text (none: the text stays); a last '\n' dropped; a first space, the trailing spaces / newlines, the second and later
   spaces of a run and the trailing zeros of a "." followed only by digits up to a space or the end become the place-holder, which is then left out */
static void pack_string(char *s) {
    static const char PH[] = "~!@#$%^&*()_+-={}[]|:;'<>,.?/`";
    char ph = 0; for (const char *q = PH; *q; q++) if (!strchr(s, *q)) { ph = *q; break; }
    if (!ph) return;
    size_t n = strlen(s); if (n && s[n - 1] == '\n') s[--n] = 0;
    char b[256]; snprintf(b, sizeof b, "%s", s); n = strlen(b);
    if (b[0] == ' ') b[0] = ph;
    for (size_t i = n; i-- > 0 && (b[i] == ' ' || b[i] == '\n'); ) b[i] = ph;
    for (size_t i = 0; b[i]; i++) if (b[i] == ' ') { while (b[i + 1] == ' ') b[++i] = ph; if (!b[i + 1]) break; i++; if (!b[i]) break; }
    for (size_t r = 0; b[r]; r++) {
        if (b[r] != '.') continue;
        size_t e = r + 1; while (b[e] && b[e] != ' ' && b[e] >= '0' && b[e] <= '9') e++;
        if (b[e] && b[e] != ' ') continue;               /* a non-digit: left */
        for (size_t k = e - 1; k > r && b[k] == '0'; k--) b[k] = ph;
    }
    size_t o = 0; for (size_t i = 0; b[i]; i++) if (b[i] != ph) s[o++] = b[i];
    s[o] = 0;
}
/* the tool's text, FUN_1800175d0 l.17725: "%.4lf <type>", a tap with a thread "%.4lf-<thread> <type>", upper case, pack_string */
static void desc(const AdrCtx *c, char *o, size_t n, int type, double dia, double thread) {
    static const char *const NM[] = { [2] = "Spot Drill", [3] = "Drill", [4] = "Tap RH", [5] = "Tap LH", [6] = "Reamer", [7] = "Bore", [10] = "End Mill" };   /* DAT_1804367b8: 2301..2307 */
    const char *t = type >= 2 && type <= 10 && NM[type] ? NM[type] : "?";
    if (type == 4 || type == 5) {
        char b[64] = ""; if (thread > c->tol) snprintf(b, sizeof b, "%.2f", thread);   /* Empty() when <= tol */
        const char *d = strchr(b, '.');
        if (!d && thread < c->tol) snprintf(o, n, "%.4f %s", dia, t);
        else if (d && d[1] == '0' && d[2] == '0') snprintf(o, n, "%.4f-%hd %s", dia, (short)(int)thread, t);
        else snprintf(o, n, "%.4f-%.2f %s", dia, thread, t);
    } else snprintf(o, n, "%.4f %s", dia, t);
    for (char *q = o; *q; q++) if (*q >= 'a' && *q <= 'z') *q -= 32;   /* MakeUpper */
    pack_string(o);
}
/* FUN_1800104b0 l.12993: exact, else the closest smaller one, asked when ASK; none: the message box */
int adr_pick(AdrCtx *c, int type, double dia, double thread, int ask, AdrTool *out) {
    if (type != 4 && type != 5) thread = 0;
    if (adr_find(c, 0, type, dia, thread, 1, out)) return 1;
    char w[80], g[80], m[700]; desc(c, w, sizeof w, type, dia, thread);
    if (!adr_find(c, -1, type, dia, thread, 1, out)) {
        snprintf(m, sizeof m, "%s\nnot found in\n%s\n\nUnable to create operation using this tool", w, c->libname ? c->libname : "");   /* mcmillres 2524, 2517 */
        if (c->warn) c->warn(c->u, "Tool library search failed", m);   /* 2521 */
        return 0;
    }
    if (!ask) return 1;
    desc(c, g, sizeof g, type, out->dia, out->pitch);
    snprintf(m, sizeof m, "Unable to find the tool %s.  Use closest matching tool %s ?", w, g);   /* 2522, 2523 */
    return c->ask ? c->ask(c->u, m) : 1;
}
/* FUN_180010860 l.13135 */
int adr_tap_dia(AdrCtx *c, double dia, double *drill, double *thread) {
    double e = c->o.dia_tol + 1e-6; int k = is_tap(c), hit = 0; AdrTool t;
    *drill = *thread = 0;
    if (!k) return 0;
    const double (*T)[3] = c->metric ? TAP_MM : TAP_IN;
    int want = c->metric ? 0 : ((k - 1) & ~2) != 0;       /* inch: coarse = the first row of the diameter, fine = the second; mm: the first */
    for (int i = 0; c->tol < T[i][0]; i++) if (fabs(dia - T[i][0]) <= e && hit++ == want) { *drill = T[i][1]; *thread = T[i][2]; break; }
    if (*drill < c->tol || *thread < c->tol) {           /* a tap of that diameter in the part / library: its pilot +0x288 and thread */
        if (adr_pick(c, 4, dia, 0, 0, &t)) { *drill = t.pilot; *thread = t.pitch; }
        if (*drill < c->tol && adr_pick(c, 5, dia, 0, 0, &t)) { *drill = t.pilot; *thread = t.pitch; }
    }
    if (*drill > c->tol && *thread > c->tol) {
        int f = adr_find(c, 0, k <= 2 ? 4 : 5, dia, *thread, 0, &t);
        if (f && t.root > c->tol) *drill = t.root <= t.pilot ? t.pilot : t.root;   /* (root 0: UpdateTool writes the library - not done here) */
    }
    return *drill > 0;
}
/* FUN_1800159a0 l.16544: by radius, ascending; a selection of the first smallest one */
void adr_sort(AdrPt *p, int n) {
    for (int i = 1; i < n; i++) { AdrPt x = p[i]; int j = i; for (; j > 0 && p[j - 1].r > x.r; j--) p[j] = p[j - 1]; p[j] = x; }
}
/* FUN_1800142f0 l.15485: of two arcs of one radius and view about one axis one stays (the lower, with KEEP_TOP the higher; the pre-drill list PRE always the
   higher, l.15770-15776); arcs of another view than the op's go (arc views off) - unless every point would go (l.15632 / l.15790: the list stays) */
int adr_concentric(const AdrCtx *c, AdrPt *p, int n, int view, int pre) {
    for (int i = 0; i < n; i++) p[i].del = 0;
    for (int i = 0; i < n; i++) {
        if (p[i].del) continue;
        if (p[i].view != view) { p[i].del = 1; continue; }
        for (int j = 0; j < n; j++) {
            if (j == i || p[j].del || !(fabs(p[i].r - p[j].r) < c->tol) || p[i].view != p[j].view) continue;
            if (!(hypot(p[j].x - p[i].x, p[j].y - p[i].y) <= c->tol)) continue;
            int di = pre || c->o.keep_top ? p[i].z < p[j].z : p[j].z < p[i].z;
            p[di ? i : j].del = 1;
            break;
        }
    }
    int k = 0; for (int i = 0; i < n; i++) k += !p[i].del;
    if (!k) return n;
    k = 0; for (int i = 0; i < n; i++) if (!p[i].del) p[k++] = p[i];
    return k;
}
/* FUN_180012ae0 l.14595-14775 */
int adr_predrill(AdrCtx *c, AdrPt *p, int n, AdrPt **out) {
    AdrPt *q = NULL; int m = 0, cap = 0, tap = is_tap(c); double td = 0, th;
    *out = NULL;
    if (!c->o.pre || !(c->o.pre_inc >= c->tol) || !(c->o.pre_min >= c->tol)) return 0;   /* (FUN_18001a5f0: the page turns it off then) */
    double stock0 = c->o.pre_stock;
    for (int i = 0; i < n; i++) {
        AdrTool t; double d = 0; int ok;
        ok = adr_pick(c, FT[c->o.finish], p[i].r * 2, 0, !c->o.nowarn, &t);
        if (!tap) {
            for (int tr = 0;; ) {
                int st = c->o.pre_stock_on && c->o.pre_stock > c->tol;
                d = 2 * (p[i].r - (st ? c->o.pre_stock : c->tol));
                if (d >= c->tol || !c->o.pre_stock_on || c->o.pre_stock <= c->tol) break;
                if (++tr > 3) break;                     /* LAB_180013071: the next point, the halved stock kept */
                c->o.pre_stock = p[i].r * 0.5;
            }
            if (c->o.pre_stock_on && c->o.pre_stock > c->tol && d < c->tol) continue;
        } else {
            if (ok && fabs(t.dia - p[i].r * 2) >= c->tol) p[i].r = t.dia * 0.5;   /* the hole takes the tap's diameter */
            if (i == 0 || fabs(p[i].r - p[i - 1].r) >= c->tol) adr_tap_dia(c, p[i].r * 2, &td, &th);
            d = td;
        }
        c->o.pre_stock = stock0;
        if (!(c->tol <= d)) continue;
        for (int k = 0;; ) {
            double cur = k * c->o.pre_inc + c->o.pre_min; k++;
            double last = m > 0 ? q[m - 1].r * 2 : -1e30;
            if (d < cur) {
                if (!c->o.pre_stock_on || m < 1 || d <= last) {
                    cur = d;
                    if (!tap) { if (k != 1 || c->o.finish == 0 || stock0 < c->tol) break; }
                    else if (k != 1 && d <= last) break;
                } else cur = d;
            }
            if (m == cap) q = realloc(q, (size_t)(cap += 50) * sizeof *q);
            q[m] = p[i]; q[m].r = cur * 0.5; q[m].del = 0; m++;
            if (d < cur) break;
        }
    }
    *out = q;
    return m;
}
static AdrOp *op_new(AdrOp **o, int *n, int role, const AdrTool *t, int np) {
    *o = realloc(*o, (size_t)(*n + 1) * sizeof **o); AdrOp *a = &(*o)[(*n)++]; memset(a, 0, sizeof *a);
    a->role = role; a->tool = t->ref; size_t k = np ? np : 1;
    a->pt = calloc(k, sizeof *a->pt); a->dep = calloc(k, sizeof *a->dep);
    return a;
}
static void op_drop(AdrOp *o, int *n) { (*n)--; free(o[*n].pt); free(o[*n].dep); }   /* operation_manager(op, 4): an op without points */
/* FUN_180016890 l.17316: the spot drill op (CH: the chamfer op of its own) */
static void spot(AdrCtx *c, const AdrPt *p, int n, int ch, AdrOp **o, int *no) {
    if (!ch && c->o.finish != 8 && !c->o.spot) return;
    AdrTool t; int warned = 0;
    if (!adr_find(c, 0, 2, c->o.spot_dia, 0, 1, &t)) {   /* l.17390: the closest one is searched and put into the part, no op is made */
        adr_find(c, -1, 2, c->o.spot_dia, 0, 1, &t); return; }
    AdrOp *a = op_new(o, no, ch ? ADR_CHAMFER : ADR_SPOT, &t, n);
    int cham = c->o.chamfer == 1 || ch;
    for (int i = 0; i < n; i++) {
        int b = cham; double D = p[i].r * 2 + (b ? c->o.chamfer_size * 2 : 0);
        if (D > t.dia) {
            if (ch) continue;
            b = 0; D = p[i].r * 2;
            if (cham && !warned) { warned = 1; if (c->warn) c->warn(c->u, "", "Unable to chamfer some selected arcs.  Spot drill diameter is too small"); }   /* 2526 */
        }
        double z = -fabs(c->tip(D, t.tip));
        if (!b && c->o.spot_max < 0 && z < c->o.spot_max) z = c->o.spot_max;
        if (i == 0) { a->depth = z; a->depth_set = 1; }   /* op +0x138: the first point's, whether or not it is drilled */
        a->pt[a->n] = p[i].src; a->dep[a->n] = z; a->n++;
    }
    if (!a->n) { if (cham && !warned && c->warn) c->warn(c->u, "", "Unable to chamfer some selected arcs.  Spot drill diameter is too small"); op_drop(*o, no); }
}
/* FUN_180013370 / FUN_18000f6d0: one op per diameter of P (runs of equal ones, FUN_180013100 / FUN_18000d920); every point of that diameter not drilled yet */
static void per_dia(AdrCtx *c, const AdrPt *p, int n, int role, AdrOp **o, int *no) {
    char *used = calloc(n ? n : 1, 1); double last = -1e38; int tap = is_tap(c); double drill, th = 0, dprev = 0; int first = 1;
    for (int i = 0; i < n; i++) {
        if (role == ADR_PRE ? !(fabs(last - p[i].r) >= c->tol) : !(last < p[i].r)) continue;   /* FUN_180013100: by tol; FUN_18000d920 l.11150: by any difference */
        last = p[i].r; double D = last * 2; AdrTool t; th = 0;
        if (role == ADR_FIN && tap && (first || fabs(D - dprev) >= c->tol)) adr_tap_dia(c, D, &drill, &th);
        first = 0; dprev = D;
        if (!adr_pick(c, role == ADR_PRE ? 3 : FT[c->o.finish], D, th, !c->o.nowarn, &t)) continue;
        AdrOp *a = op_new(o, no, role, &t, n);
        a->tip_comp = role == ADR_PRE ? c->o.pre_tip : c->o.fin_tip; a->bt = a->tip_comp ? role == ADR_PRE ? c->o.pre_bt : c->o.fin_bt : 0;
        for (int j = 0; j < n; j++) if (!used[j] && fabs(D - p[j].r * 2) < c->tol) { used[j] = 1; a->pt[a->n++] = p[j].src; }
        if (!a->n) op_drop(*o, no);
    }
    free(used);
}
int adr_run(AdrCtx *c, AdrPt *p, int n, int view, AdrOp **out) {
    AdrPt *q = NULL; AdrOp *o = NULL; int no = 0;
    *out = NULL;
    /* FUN_18000dfd0's end: the pre-drill list, the sort, the filter - the first on the points as picked */
    int m = adr_predrill(c, p, n, &q);
    adr_sort(p, n); if (m) adr_sort(q, m);
    if (n) n = adr_concentric(c, p, n, view, 0);
    if (m) m = adr_concentric(c, q, m, view, 1);
    if (n > 0) {
        spot(c, p, n, 0, &o, &no);
        if (c->o.pre) per_dia(c, q, m, ADR_PRE, &o, &no);
        if (c->o.finish < 8) per_dia(c, p, n, ADR_FIN, &o, &no);
        if (c->o.chamfer == 2) spot(c, p, n, 1, &o, &no);
    }
    free(q);
    *out = o;
    return n > 0 ? no : -1;
}
void adr_free(AdrOp *o, int n) { for (int i = 0; i < n; i++) { free(o[i].pt); free(o[i].dep); } free(o); }
