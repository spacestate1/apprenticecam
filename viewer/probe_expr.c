/* probe_expr.c - see probe_expr.h. Addresses: PP_prgProgram.dll (prg, work/probe/dump/PP_prgProgram_all.c) and PP_prsParser.dll (prs,
 * PP_prsParser_all.c); formats/probe_statements.md 6 - 8 with the Wine oracle cases. */
#include <ctype.h>
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include "probe_expr.h"
#include "probe_regen.h"

/* ------------------------------------------------------------------------------------------------ the program's statements */
typedef struct { uint32_t prop; double v[3]; } Calc;
typedef struct { PrbStatement *s, *up; int own; int done, undec; Calc *c; int nc; } PEnt;   /* own = a statement of the edited op; c = its computed properties */
typedef struct { PEnt *e; int n, cap; } Ents;
static void ents_add(Ents *l, PrbStatement *s, int n, PrbStatement *up, int own) {
    for (int i = 0; i < n; i++) {
        if (l->n == l->cap) { l->cap = l->cap ? 2 * l->cap : 64; l->e = realloc(l->e, sizeof *l->e * (size_t)l->cap); if (!l->e) abort(); }
        l->e[l->n++] = (PEnt){ &s[i], up, own, 0, 0, NULL, 0 };
        ents_add(l, s[i].kids, s[i].nkids, &s[i], own);
    }
}
/* every statement in program order (GetNextStatement +0xd8, children after their parent), ops in the archive's order */
static Ents ents(const PrbProg *p) {
    Ents l = { 0 }; int seen = 0;
    for (int i = 0; p->a && i < p->a->nops; i++) {
        const PrbOp *o = &p->a->ops[i];
        if (o->op_id == p->op_id) { ents_add(&l, p->top, p->ntop, NULL, 1); seen = 1; continue; }
        for (int k = 0; k < o->nlines; k++) if (o->lines[k].rencds) ents_add(&l, o->lines[k].top, o->lines[k].ntop, NULL, 0);
    }
    if (!seen) ents_add(&l, p->top, p->ntop, NULL, 1);
    return l;
}
static void ents_free(Ents *l) { for (int i = 0; i < l->n; i++) free(l->e[i].c); free(l->e); }
static int ent_of(const Ents *l, uint32_t id) { for (int i = 0; i < l->n; i++) if (l->e[i].s->id == id) return i; return -1; }
static PrbStatement *cycle_of(const Ents *l, PrbStatement *s) {         /* GetParentStatement(id, 2): the Cycle that holds it */
    for (int i = ent_of(l, s->id); i >= 0 && l->e[i].up; i = ent_of(l, l->e[i].up->id)) if (l->e[i].up->type == 0x12010000) return l->e[i].up;
    return NULL;
}

static PrbProp *pp(const PrbStatement *s, uint32_t id) {
    for (int i = 0; i < s->nprops; i++) if (s->props[i].id == id) return &s->props[i];
    return NULL;
}
static int64_t lv(const PrbStatement *s, uint32_t id) { const PrbProp *p = pp(s, id); return p ? p->ival : 0; }
static double dv(const PrbStatement *s, uint32_t id) { const PrbProp *p = pp(s, id); return p ? p->num : 0; }
static const char *sv(const PrbStatement *s, uint32_t id) { const PrbProp *p = pp(s, id); const char *t = p ? (p->str ? p->str : p->raw) : NULL; return t ? t : ""; }
static int vis(const PrbStatement *s, uint32_t id) { const PrbProp *p = pp(s, id); return p && (p->bits & 1); }

/* a resource string with its arguments (all passed as text; the formats' %s %ls %d %.2lf ... take them in order) */
static void msgv(char *out, size_t n, int32_t id, va_list ap) {
    const char *f = prb_res_string(id); size_t k = 0;
    if (!f) { snprintf(out, n, "[message %d]", id); return; }
    for (; *f && k + 1 < n; f++) {
        if (*f == '\\' && f[1] == 'n') { out[k++] = '\n'; f++; continue; }
        if (*f != '%') { out[k++] = *f; continue; }
        if (f[1] == '%') { out[k++] = '%'; f++; continue; }
        while (f[1] && strchr("0123456789.-+ lh", f[1])) f++;
        if (f[1]) f++;
        for (const char *a = va_arg(ap, const char *); a && *a && k + 1 < n; a++) out[k++] = *a;
    }
    out[k] = 0;
}
static void msg(char *out, size_t n, int32_t id, ...) { va_list ap; va_start(ap, id); msgv(out, n, id, ap); va_end(ap); }

/* ------------------------------------------------------------------------------------------------ measured properties */
/* prg registration: the properties under category 0xa2 = the measured values, and the nominal each stands for */
static const struct { uint32_t t, id, nom; int macro; } ACTUAL[] = {
#include "probe_actual.inc"
};
#define NACTUAL ((int)(sizeof ACTUAL / sizeof *ACTUAL))
static int actual(uint32_t t, uint32_t id) { for (int i = 0; i < NACTUAL; i++) if (ACTUAL[i].t == t && ACTUAL[i].id == id) return i; return -1; }

/* FUN_1800442e0 (DAT_180428c20): accented letters -> their base letter, other characters above 0x7f -> '@' */
static const char ACCENT[] =                                            /* 0x80 .. 0xff */
    "@@@@@@@@@@S@C@Z@@@@@@@@@@@s@c@zY@i@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@AAAAAAACEEEEIIIIDNOOOOO@OUUUUY@saaaaaaaceeeeiiii@nooooo@ouuuuy@y";
static void macro_norm(const char *s, char *out, size_t n) {            /* cut at '(', blanks removed, the character map */
    size_t k = 0;
    for (; *s && *s != '(' && k + 1 < n; s++) {
        unsigned c = (unsigned char)*s;
        if (c == ' ') continue;
        if (c >= 0x80) {
            unsigned cp = (c & 0xe0) == 0xc0 && s[1] ? (c & 0x1f) << 6 | ((unsigned char)s[1] & 0x3f) : 0x100;
            while (((unsigned char)s[1] & 0xc0) == 0x80) s++;
            c = cp >= 0x80 && cp < 0x100 ? (unsigned char)ACCENT[cp - 0x80] : '@';
        } else if (c < 0x20 || c == 0x7f) c = '@';
        out[k++] = (char)c;
    }
    out[k] = 0;
}
const char *prb_macro_name(uint32_t t, uint32_t pid, char *buf, size_t n) {
    const char *s = prb_prop_name(t, pid); if (!s) return NULL;
    static const char pre[] = "[MACRO REPORT PROP]";
    if (!strncmp(s, pre, sizeof pre - 1)) s += sizeof pre - 1;
    macro_norm(s, buf, n); return buf;
}
/* class vtable slot 82 (+0x290): may a measured property be used? Bits: 1 yes, 2 it has components, 4 / 8 / 0x10 X / Y / Z,
   0x20 not in Macro Mode */
static unsigned usable(const PrbStatement *s, uint32_t id) {
    int a = actual(s->type, id); uint32_t t = s->type;
    if (a < 0) return 0;                                                /* FUN_18004ef80: not under 0xa2 */
    if (!ACTUAL[a].macro) return 0x20;                                  /* edit flag 0x8000 clear */
    int dt = 0; prb_prop_reg(t, id, NULL, NULL, &dt);
    unsigned m = 1 | (dt == PRB_DT_POSITION || dt == PRB_DT_VECTOR ? 0x1e : 0);
    if (t == 0x10030000) {                                              /* Circle FUN_18010f6d0 */
        int64_t f = lv(s, 0xf);
        if ((id == 0x11 && f == 1) || (id == 0x17 && f != 1)) return 0;
    } else if (t == 0x10070000) { if (id == 0x11 && lv(s, 0x12) != 2) return 0; }   /* WebPocket FUN_18013b930 */
    else if (t == 0x11020000) {                                         /* constructed Line FUN_180144440: +0x334 == 2: what it masks is NOT DECODED */
    } else if (t == 0x12030000) {                                       /* Update FUN_1801e3150 */
        int64_t b = lv(s, 0xb), d = lv(s, 0xd);
        if (id == 6) { if (b != 1) return 0; if (d == 2) return 0x20; }
        if (id == 7) { if (lv(s, 0x21) == 1) return 0x20; if (b != 2 && b != 4) return 0; }
        if (id == 8 && b != 5) return 0;
        if (id == 0x22 && b != 3) return 0;
        if (id == 0x2a) return 0;
        if (id == 0x29) { if (b != 1) return 0; if (d == 3 || d == 4) return 0; }
        if ((id == 6 && (d == 3 || d == 4)) || (id == 0x29 && d == 2)) {
            m = (m & ~0x1cu) | 1;
            for (int k = 0; k < 3; k++) if (vis(s, 0x10 + (uint32_t)k) && lv(s, 0x10 + (uint32_t)k) == 2) m |= 4u << k;
        }
    }
    return m;
}


/* ------------------------------------------------------------------------------------------------ evaluation */
typedef struct { PEnt *e; PrbIssue *l; int n, cap; int inch; } Sink;
/* FUN_180040540: "%.*f": lengths 4 decimals, inch 5; angles 4 */
static void fmt_num(char *b, size_t n, double v, int angle, int inch) { snprintf(b, n, "%.*f", angle || !inch ? 4 : 5, v); }
static void add_issue(Sink *k, uint32_t sid, uint32_t prop, int warning, const char *text) {
    /* FUN_18004c6c0 collects the visible ones; a calibration step's Position / Centre (Length 1, Artefact Find 4) is made visible at run
       time (1801710a0, 18015da60) and never saved */
    if (prop && !vis(k->e->s, prop) && !((k->e->s->type == 0x14040000 && prop == 1) || (k->e->s->type == 0x14010000 && prop == 4))) return;
    for (int i = 0; i < k->n; i++) if (prop && k->l[i].stmt_id == sid && k->l[i].prop == prop && k->l[i].warning == warning) {
        free(k->l[i].text); k->l[i].text = strdup(text); return; }      /* a property has one error text: the last one set */
    if (k->n == k->cap) { k->cap = k->cap ? 2 * k->cap : 16; k->l = realloc(k->l, sizeof *k->l * (size_t)k->cap); if (!k->l) abort(); }
    k->l[k->n++] = (PrbIssue){ sid, prop, warning, strdup(text) };
}
static void issue(Sink *k, uint32_t prop, int warning, int32_t id, const char *a, const char *b, const char *c) {
    char t[1400]; msg(t, sizeof t, id, a, b, c); add_issue(k, k->e->s->id, prop, warning, t);
}
static const char *pname(uint32_t t, uint32_t id) {                     /* FUN_18004d180: the property's text without its report prefix */
    static const char PRE[] = "[MACRO REPORT PROP]"; const char *s = prb_prop_name(t, id);
    return !s ? "?" : !strncmp(s, PRE, sizeof PRE - 1) ? s + sizeof PRE - 1 : s;
}
static void on_issue(void *u, uint32_t sid, uint32_t prop, int warning, int32_t id, const char *fmt, va_list ap) {
    Sink *k = u; char a[4][300], x[100], t[1400], extra[300] = ""; int n = 0; uint32_t ty = k->e->s->type;
    for (int i = 0; i < 4; i++) a[i][0] = 0;
    for (; *fmt && n < 4; fmt++) switch (*fmt) {
    case 'p': { const char *s = pname(ty, (uint32_t)va_arg(ap, int)); snprintf(a[n++], sizeof a[0], "%s", s ? s : "?"); break; }
    case 'q': { const char *s = pname(ty, (uint32_t)va_arg(ap, int)); snprintf(a[n++], sizeof a[0], "%s / 2", s ? s : "?"); break; }
    case 'n': { const char *s = prb_res_string(va_arg(ap, int)); snprintf(a[n++], sizeof a[0], "%s", s ? s : "?"); break; }
    case 'S': { const char *s = prb_res_string(va_arg(ap, int)); snprintf(extra, sizeof extra, " %s", s ? s : ""); break; }
    case 'P': { const char *s = pname(ty, (uint32_t)va_arg(ap, int)), *r = pname(ty, (uint32_t)va_arg(ap, int));
        snprintf(a[n++], sizeof a[0], "%.140s + %.140s", s ? s : "?", r ? r : "?"); break; }
    case 'N': { const char *s = pname(ty, (uint32_t)va_arg(ap, int)); fmt_num(x, sizeof x, va_arg(ap, double), 0, k->inch);
        snprintf(a[n++], sizeof a[0], "%.180s (%s)", s ? s : "?", x); break; }
    case 'l': fmt_num(a[n++], sizeof a[0], va_arg(ap, double), 0, k->inch); break;
    case 'a': fmt_num(a[n++], sizeof a[0], va_arg(ap, double), 1, k->inch); break;
    case 'd': snprintf(a[n++], sizeof a[0], "%d", va_arg(ap, int)); break;
    }
    msg(t, sizeof t, id, a[0], a[1], a[2], a[3]); strncat(t, extra, sizeof t - strlen(t) - 1);
    add_issue(k, sid, prop, warning, t);
}
static void on_value(void *u, uint32_t sid, uint32_t prop, const double *v, int n) {
    PEnt *e = ((Sink *)u)->e; if (sid != e->s->id) return;
    e->c = realloc(e->c, sizeof *e->c * (size_t)(e->nc + 1)); if (!e->c) abort();
    Calc *c = &e->c[e->nc++]; c->prop = prop; for (int i = 0; i < 3; i++) c->v[i] = i < n ? v[i] : 0;
}
static int is_feature(uint32_t t) { return (t & 0x1f000000) == 0x10000000; }
/* the class's validator + GenerateToolPath on a measured feature: its issues into K, its computed properties into the PEnt */
static void eval(const PrbProg *p, Ents *l, int i, Sink *k) {
    PEnt *e = &l->e[i]; Sink own = { 0 }; char err[200]; if (!k) k = &own;
    k->e = e; k->inch = e->s->unit_mode == PRB_UNITMODE_IMPERIAL; e->nc = 0; e->done = 1;
    if (!is_feature(e->s->type) && e->s->type >> 24 != 0x14) return;
    PmvSink s = { k, on_issue, on_value };
    e->undec = prb_statement_validate(p->a, e->s, e->up, cycle_of(l, e->s), &s, err, sizeof err) < 0;
    if (k == &own) prb_issues_free(own.l, own.n);
}
static const Calc *calc(const PEnt *e, uint32_t prop) { for (int i = e->nc; i-- > 0; ) if (e->c[i].prop == prop) return &e->c[i]; return NULL; }

/* the nominal a measured property stands for (FUN_1800426a0 on the linked property): the value the statement's evaluation wrote, else the
   stored one. 1 = V / *IS_LONG set */
static int nominal1(const PrbProg *pr, Ents *l, int i, uint32_t id, double v[3], int *is_long) {
    PEnt *e = &l->e[i]; int a = actual(e->s->type, id); *is_long = 0; v[0] = v[1] = v[2] = 0;
    if (a < 0 || !ACTUAL[a].nom) return 0;
    const PrbProp *p = pp(e->s, ACTUAL[a].nom);                         /* a computed one is not in the saved text: registered as 0 */
    if (!e->done) eval(pr, l, i, NULL);
    const Calc *c = calc(e, ACTUAL[a].nom); if (c) { memcpy(v, c->v, sizeof c->v); return 1; }
    if (e->undec) return 0;
    if (!p) { int dt; if (!prb_prop_reg(e->s->type, ACTUAL[a].nom, NULL, NULL, &dt)) return 0; *is_long = dt == PRB_DT_LONG || dt == PRB_DT_ENUM; return 1; }
    switch (p->type) {
    case PRB_DT_ANGLE: case PRB_DT_LINEAR: case PRB_DT_DOUBLE: case PRB_DT_FORM: case PRB_DT_FULL_PRECISION: v[0] = p->num; return 1;
    case PRB_DT_LONG: case PRB_DT_ENUM: v[0] = (double)p->ival; *is_long = 1; return 1;
    case PRB_DT_POSITION: case PRB_DT_VECTOR: memcpy(v, p->v, sizeof p->v); return 1;
    }
    return 0;
}

/* ... in the unit of the statement ME that uses it (ConvertUnit, prb_prop_unit: lengths only) */
static int nominal(const PrbProg *pr, Ents *l, int i, int me, uint32_t id, double v[3], int *is_long) {
    int rc = nominal1(pr, l, i, id, v, is_long), a = actual(l->e[i].s->type, id), dt; if (!rc || me < 0) return rc;
    uint32_t from = l->e[i].s->unit_mode, to = l->e[me].s->unit_mode; if (from == to) return rc;
    if (!prb_prop_reg(l->e[i].s->type, ACTUAL[a].nom, NULL, NULL, &dt)) return rc;
    PrbProp p = { 0 }; p.id = ACTUAL[a].nom; p.type = dt;
    if (prb_type_prop_unit(l->e[i].s->type, &p) == PRB_UNIT_LENGTH) for (int k = 0; k < 3; k++) v[k] *= to == PRB_UNITMODE_IMPERIAL ? 1 / 25.4 : 25.4;
    return rc;
}

/* ------------------------------------------------------------------------------------------------ the lists */
static int nz(double x) { return fabs(x) >= 0.5e-4; }                   /* not 0 at 4 decimals */
/* class vtable slot 62: the feature's position property, 0 = none */
static uint32_t pos_prop(uint32_t t) {
    switch (t) {
    case 0x10010000: case 0x100A0000: case 0x11030000: return 3;        /* 130c90 */
    case 0x10020000: return 0x15;                                       /* 11c310 */
    case 0x10030000: case 0x10050000: return 0x12;                      /* 10f5f0 */
    case 0x10040000: case 0x10080000: return 0xc;                       /* 124510 */
    case 0x10060000: return 0xa;                                        /* 10b460 */
    case 0x10070000: return 0x18;                                       /* 1383e0 */
    case 0x10090000: case 0x11040000: return 4;                         /* 1334f0 */
    case 0x11010000: return 2;                                          /* 14cb60 */
    case 0x11020000: return 5;                                          /* 177760 */
    }
    return 0;
}
static void probing_vector(const PrbProg *pr, Ents *l, int i, double v[3]) {    /* the direction P1 -> P2 of a Point, the normal of a Plane, +0x98 of a Line */
    PEnt *e = &l->e[i]; const PrbStatement *s = e->s; v[0] = v[1] = v[2] = 0;
    if (!e->done) eval(pr, l, i, NULL);
    if (s->type == 0x10010000) { const PrbProp *a = pp(s, 7), *b = pp(s, 8); if (a && b) for (int k = 0; k < 3; k++) v[k] = b->v[k] - a->v[k]; }
    else if (s->type == 0x10040000) { const Calc *c = calc(e, 0x10); if (c) memcpy(v, c->v, sizeof c->v); }
    else if (s->type == 0x10020000) { const Calc *c = calc(e, PMV_LINE_VECTOR); if (c) memcpy(v, c->v, sizeof c->v); }
    double n = sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]); if (n != 0) for (int k = 0; k < 3; k++) v[k] /= n;
}
/* FUN_1801e4fc0's test of a statement for an Update of type B (prop 0xb): 1 position slot 68 + 62, 2 length slot 64, 3 diameter slot 67,
   5 angle slot 75 (any of its rotation flags). A constructed feature's length / diameter / angle needs its own geometry: NOT DECODED, left out */
static int feature_ok(const PrbProg *pr, Ents *l, int i, int64_t b) {
    const PrbStatement *s = l->e[i].s; uint32_t t = s->type; double v[3];
    if (t == 0x10090000 || t == 0x100A0000) return 0;
    if (b == 1) return is_feature(t) || (t >> 16 >= 0x1101 && t >> 16 <= 0x1104);
    if (!is_feature(t)) return 0;
    if (t == 0x10010000 || t == 0x10020000 || t == 0x10040000) probing_vector(pr, l, i, v);
    if (b == 2) return t == 0x10010000 || t == 0x10020000 ? nz(v[2]) : t == 0x10040000 || t == 0x10060000;
    if (b == 3) {
        if (t == 0x10010000) return nz(fabs(v[2]) - 1.0);               /* 132150 */
        if (t == 0x10020000) return nz(v[0]) || nz(v[1]);               /* 11ee70 */
        if (t == 0x10040000) return fabs(acos(fmax(-1, fmin(1, v[2]))) * 57.29577951308232 - 90.0) <= 30.0;     /* 12ae20 */
        return t == 0x10030000 || t == 0x10070000;                      /* 10fb90, 139c20 */
    }
    if (b == 5) {
        if (t == 0x10050000 || t == 0x10070000) return 1;               /* 102fb0, 13bb00: the rotation about Z */
        if (t == 0x10040000) { for (int k = 0; k < 3; k++) { double a = acos(fmax(-1, fmin(1, v[k]))) * 57.29577951308232; if ((v[0] || v[1] || v[2]) && a > 59.99995 && a < 120.00005) return 1; } return 0; }
        if (t == 0x10020000) {                                          /* 121aa0: direction 5 takes the angles of v x n, else 0x1b */
            if (lv(s, 0xb) != 5) return 1;
            const Calc *c = calc(&l->e[i], PMV_LINE_NORMAL); if (!c) return 0;
            double n[3] = { v[1] * c->v[2] - v[2] * c->v[1], v[2] * c->v[0] - v[0] * c->v[2], v[0] * c->v[1] - v[1] * c->v[0] };
            double q = sqrt(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]); if (q == 0) return 0;
            for (int k = 0; k < 3; k++) { double a = acos(fmax(-1, fmin(1, n[k] / q))) * 57.29577951308232; if (a < 59.99995 || a > 120.00005) return 1; }
        }
    }
    return 0;
}
static void sel_add(PrbSel **l, int *n, PrbSel s) { *l = realloc(*l, sizeof **l * (size_t)(*n + 1)); if (!*l) abort(); (*l)[(*n)++] = s; }
int prb_selection(const PrbProg *p, uint32_t stmt_id, uint32_t prop, PrbSel **list) {
    Ents l = ents(p); int n = 0, me = ent_of(&l, stmt_id); *list = NULL;
    uint32_t t = me < 0 ? 0 : l.e[me].s->type;
    int kind = (t == 0x13000000 || t == 0x13030000) && prop == 1 ? 1 : t == 0x12030000 && prop == 2 ? 1 : t == 0x12030000 && prop == 5 ? 2
             : t == 0x13070000 && prop == 1 ? 3 : 0;
    if (!kind) { ents_free(&l); return -1; }
    for (int i = 0; i < l.n; i++) {
        PrbStatement *s = l.e[i].s; if (i == me) continue;
        if (kind == 3) { if (s->type == 0x13080000) sel_add(list, &n, (PrbSel){ s, s->id, PRB_WHOLE, 0, 0, 0, 0 }); continue; }
        if (kind == 2) { if (feature_ok(p, &l, i, lv(l.e[me].s, 0xb))) sel_add(list, &n, (PrbSel){ s, s->id, PRB_WHOLE, 0, 0, 0, 0 }); continue; }
        for (int k = 0; k < NACTUAL; k++) {
            if (ACTUAL[k].t != s->type) continue;
            unsigned m = usable(s, ACTUAL[k].id); double v[3]; int isl;
            /* an Update's 0x29 is listed with all three components whatever its axes (the entry's "mask | 4" tests of FUN_1801e3150) */
            int upd = s->type == 0x12030000 && ACTUAL[k].id == 0x29 && lv(s, 0xb) == 1 && lv(s, 0xd) == 2;
            if (!(m & 1)) continue;
            int has = nominal(p, &l, i, me, ACTUAL[k].id, v, &isl);
            if (m & 2 || upd) { for (int c = 1; c <= 3; c++) if (upd || m & (2u << c)) sel_add(list, &n, (PrbSel){ s, s->id, ACTUAL[k].id, c, has, isl, v[c - 1] }); }
            else sel_add(list, &n, (PrbSel){ s, s->id, ACTUAL[k].id, 0, has, isl, v[0] });
        }
    }
    ents_free(&l); return n;
}
const char *prb_sel_text(const PrbSel *s, char *b, size_t n) {
    char m[256]; const char *nm = s->st->name ? s->st->name : "";
    if (s->prop == PRB_WHOLE) snprintf(b, n, "%s", nm);
    else if (!prb_macro_name(s->st->type, s->prop, m, sizeof m)) { if (n) b[0] = 0; }       /* ours: no string table, no name of the property */
    else snprintf(b, n, s->comp ? "%s.%s.%c" : "%s.%s", nm, m, "?XYZ"[s->comp]);
    return b;
}
const char *prb_sel_nominal(const PrbSel *s, char *b, size_t n) {
    if (!s->has_nominal) snprintf(b, n, "%s", "");
    else if (s->is_long) snprintf(b, n, "%d", (int)s->nominal);
    else snprintf(b, n, "%g", fabs(s->nominal) < (s->st->unit_mode == PRB_UNITMODE_IMPERIAL ? 0.5e-5 : 0.5e-4) ? 0.0 : s->nominal);
    return b;
}

/* ------------------------------------------------------------------------------------------------ conditions */
static const char *const COND_OP[6] = { "GT", "GE", "LT", "LE", "EQ", "NE" };
const char *prb_cond_op(int code) { return code >= 1 && code <= 6 ? COND_OP[code - 1] : NULL; }
int prb_cond_split(const char *t, char *left, size_t ln, char *right, size_t rn) {
    static const int order[6] = { 3, 4, 1, 2, 5, 6 }; char w[8];
    for (int i = 0; i < 6; i++) {
        snprintf(w, sizeof w, " %s ", COND_OP[order[i] - 1]); const char *q = strstr(t, w); if (!q) continue;
        while (*t == ' ') t++;
        const char *r = q + 4; while (*r == ' ') r++;
        while (q > t && q[-1] == ' ') q--;
        snprintf(left, ln, "%.*s", q > t ? (int)(q - t) : 0, t); snprintf(right, rn, "%s", r);
        for (size_t k = strlen(right); k && right[k - 1] == ' '; ) right[--k] = 0;
        return order[i];
    }
    snprintf(left, ln, "%s", t); if (rn) right[0] = 0;
    return 0;
}

/* PP_prsParser: the symbol table (FUN_180005650 lower-cases the text), type 0 not, 1 binary, 2 unary -, 3 function, 4 literal, 5 variable, 6 bracket */
typedef struct { int pos, len, type, op, prio, unused; } Sym;
typedef struct { const char *text; char *low; Sym *s; int n; int code, start, len; int acc; char acc_msg[1400]; int inch, undec, contact;
                 const PrbProg *prog; Ents *ents; int me; } Parser;
enum { OP_LP = 1, OP_RP, OP_ADD, OP_SUB, OP_NEG, OP_MUL, OP_DIV, OP_SIN, OP_ASIN, OP_COS, OP_ACOS, OP_TAN, OP_ATAN, OP_SQ, OP_SQRT, OP_ABS,
       OP_EQ, OP_NE, OP_LT, OP_LE, OP_GT, OP_GE, OP_AND, OP_OR, OP_NOT };
static const struct { const char *w; int type, op, prio; } WORDS[] = {
    { "(", 6, OP_LP, 0 }, { ")", 6, OP_RP, 0 }, { "+", 1, OP_ADD, 6 }, { "*", 1, OP_MUL, 7 }, { "/", 1, OP_DIV, 7 },
    { "sin", 3, OP_SIN, 8 }, { "asin", 3, OP_ASIN, 8 }, { "cos", 3, OP_COS, 8 }, { "acos", 3, OP_ACOS, 8 }, { "tan", 3, OP_TAN, 8 },
    { "atan", 3, OP_ATAN, 8 }, { "sq", 3, OP_SQ, 8 }, { "sqrt", 3, OP_SQRT, 8 }, { "abs", 3, OP_ABS, 8 },
    { "eq", 1, OP_EQ, 5 }, { "ne", 1, OP_NE, 5 }, { "lt", 1, OP_LT, 4 }, { "le", 1, OP_LE, 4 }, { "gt", 1, OP_GT, 4 }, { "ge", 1, OP_GE, 4 },
    { "and", 1, OP_AND, 3 }, { "or", 1, OP_OR, 2 }, { "not", 0, OP_NOT, 1 },
};
static int perr(Parser *p, int code, int a, int b) {                    /* the range of symbols a .. b (clipped to the ends) */
    p->code = code;
    if (p->n) { const Sym *x = &p->s[a < p->n ? a : 0], *y = &p->s[b < p->n ? b : p->n - 1]; p->start = x->pos; p->len = y->pos + y->len - x->pos; }
    else p->start = p->len = 0;
    return 0;
}
static int tokenize(Parser *p) {                                        /* FUN_180005f30 */
    static const char DEL[] = " +-*/=()"; int i = 0; const char *t = p->low;
    for (;;) {
        while (t[i] == ' ') i++;
        if (!t[i]) break;
        int l = (int)strcspn(t + i, DEL), more = t[i + l] != 0;
        if (l == 0) l = 1;
        else if (more && (isdigit((unsigned char)t[i]) || t[i] == '.')) { char *e; strtod(t + i, &e); if (e - (t + i) > l) l = (int)(e - (t + i)); }
        p->s = realloc(p->s, sizeof *p->s * (size_t)(p->n + 1)); if (!p->s) abort();
        Sym *s = &p->s[p->n], *pv = p->n ? s - 1 : NULL; *s = (Sym){ i, l, 5, -1, 10, 0 }; p->n++;
        if (l == 1 && t[i] == '-') { int un = !pv || pv->op == OP_LP || pv->type == 1; *s = (Sym){ i, 1, un ? 2 : 1, un ? OP_NEG : OP_SUB, un ? 9 : 6, 1 }; }
        else {
            for (size_t k = 0; k < sizeof WORDS / sizeof *WORDS; k++)
                if ((int)strlen(WORDS[k].w) == l && !strncmp(WORDS[k].w, t + i, (size_t)l)) *s = (Sym){ i, l, WORDS[k].type, WORDS[k].op, WORDS[k].prio, 1 };
            if (s->op == -1 && (isdigit((unsigned char)t[i]) || t[i] == '.')) s->type = 4;
        }
        i += l;
    }
    if (!p->n) return perr(p, 0xc, 0, 0);
    for (int k = 0; k < p->n; k++) if (p->s[k].type == 3 && (k + 1 == p->n || p->s[k + 1].op != OP_LP)) return perr(p, 6, k, k);
    return 1;
}
/* FUN_1800ac3e0: a machine tool variable: "#n" / "Rn" / "Qn" / "VCn" */
static int machine_var(const char *t) {
    char u[128]; size_t k = 0; for (; t[k] && k + 1 < sizeof u; k++) u[k] = (char)toupper((unsigned char)t[k]);
    u[k] = 0;
    static const char *const PRE[4] = { "#", "R", "Q", "VC" };
    for (int i = 0; i < 4; i++) if (strstr(u, PRE[i])) {                /* the first prefix it holds decides */
        char w[128]; unsigned v; size_t l = strlen(PRE[i]);
        if (strncmp(u, PRE[i], l) || sscanf(u + l, "%u", &v) != 1) return 0;
        snprintf(w, sizeof w, "%s%u", PRE[i], v); return !strcmp(w, u);
    }
    return 0;
}
static int find_named(const Ents *l, const char *name) {                /* FUN_18008b9b0: the lower-cased name map */
    for (int i = 0; i < l->n; i++) {
        const PrbStatement *s = l->e[i].s;
        if (s->name && s->name[0] && !strcasecmp(s->name, name)) return i;
    }
    return -1;
}
static int find_named2(const Ents *l, const char *name, int but) {
    for (int i = 0; i < l->n; i++) { const PrbStatement *s = l->e[i].s; if (i != but && s->type != 0x12070000 && s->name && s->name[0] && !strcasecmp(s->name, name)) return i; }
    return -1;
}
static int calc_actuals(const PrbStatement *s) {                        /* FUN_18003da70: a measured feature whose Calculate Actuals is not No (= 2) */
    return !(is_feature(s->type) && s->type != 0x10090000 && s->type != 0x100A0000 && pp(s, 0x85) && lv(s, 0x85) != 2);
}
static int acc_err(Parser *p, int32_t id, const char *a, const char *b, const char *c) { p->acc = 1; msg(p->acc_msg, sizeof p->acc_msg, id, a, b, c); return 0; }
/* FUN_1800af990: "Statement.Property[.X]", a machine variable or &RETURN_CODE. 0 = an error (acc_msg), else *V (NaN: not known here) */
static int accessor(Parser *p, const char *t, double *v) {
    size_t n = strlen(t); const char *dot = strchr(t, '.'); char name[300], rest[300], pr[300], who[600];
    *v = NAN;
    if (n && t[n - 1] == '.') return acc_err(p, 0x27f, t, "", "");
    if (!dot) { *v = 0; return machine_var(t) || !strcmp(t, "&RETURN_CODE") ? 1 : acc_err(p, 0x591, t, "", ""); }    /* worth 0 (oracle cond3) */
    if (strpbrk(t, "{}[]\\:<>@~=&^%$!\"`|;,'?#()+-*/ ") || strstr(t, "\302\243") || strstr(t, "\302\254") || strstr(t, "\302\246"))
        return acc_err(p, 0x27f, t, "", "");
    snprintf(name, sizeof name, "%.*s", (int)(dot - t), t); snprintf(rest, sizeof rest, "%s", dot + 1);
    int i = find_named(p->ents, name);
    if (i < 0) {
        const PrbStatement *m = p->me >= 0 ? p->ents->e[p->me].s : NULL; const char *key = m ? prb_type_key(m->type) : NULL;
        if (m && (m->type >> 24) == 0x13) snprintf(who, sizeof who, "%s(%s)", key ? key : "", p->text); else snprintf(who, sizeof who, "%s", m && m->name ? m->name : "");
        return acc_err(p, 0x5e8, who, name, name);
    }
    const PrbStatement *s = p->ents->e[i].s; size_t rl = strlen(rest); int c = 0; uint32_t id = 0;
    /* "InTol" (FUN_18004d300): 1 when the property's tolerance result (FUN_180040e10) is 1; a program that was not run has no result,
       which gives a syntax error (oracle intol) */
    int intol = rl > 6 && !strcasecmp(rest + rl - 6, ".InTol");
    if (!strcasecmp(rest, "InTol")) return acc_err(p, 0x27e, t, "", "");
    snprintf(pr, sizeof pr, "%.*s", (int)(rl - (intol ? 6 : 0)), rest);
    if (rl == 1 && strchr("XYZxyz", rest[0])) {
        if (!(id = pos_prop(s->type))) return acc_err(p, 0x27e, t, "", "");
        c = toupper((unsigned char)rest[0]) - 'X' + 1;
    } else {
        for (int pass = 0; pass < 2 - intol && !id; pass++) {
            if (pass) { if (rl < 3 || pr[rl - 2] != '.' || !strchr("XYZxyz", pr[rl - 1])) break; c = toupper((unsigned char)pr[rl - 1]) - 'X' + 1; pr[rl - 2] = 0; }
            for (int k = 0; k < NACTUAL && !id; k++) { char m[256]; if (ACTUAL[k].t == s->type && prb_macro_name(s->type, ACTUAL[k].id, m, sizeof m) && !strcasecmp(m, pr)) id = ACTUAL[k].id; }
        }
        if (!id) {                                              /* ours: the names are Renishaw's strings; without the user's table nothing can be said */
            for (int k = 0; k < NACTUAL; k++) if (ACTUAL[k].t == s->type && !prb_prop_name(s->type, ACTUAL[k].id)) { p->undec = 1; return 1; }
            return acc_err(p, 0x592, rest, t, ""); }
    }
    if (!calc_actuals(s)) return acc_err(p, 0x96c, name, "", "");
    if (id == 0x9a) { p->contact = 1; return 1; }                       /* "ContactPositions": accepted here (an Update refuses it) */
    if (intol) return acc_err(p, 0x27e, t, "", "");
    unsigned m = usable(s, id); int dt = 0, isl; prb_prop_reg(s->type, id, NULL, NULL, &dt); double w[3];
    if (c && dt != PRB_DT_POSITION && dt != PRB_DT_VECTOR) return acc_err(p, 0x592, rest, t, "");
    if (m & 0x20) return acc_err(p, 0x5a8, rest, name, "");
    if (!(m & 1) || (c && !(m & (2u << c)))) return acc_err(p, 0x5aa, rest, name, "");
    if (nominal(p->prog, p->ents, i, p->me, id, w, &isl)) *v = w[c ? c - 1 : 0];
    return 1;
}
static int ev(Parser *p, int s, int e, double *v);
static int ev_op(Parser *p, int s, int e, int k, double *v) {
    Sym *o = &p->s[k]; double a = 0, b = 0, t = p->inch ? 5e-6 : 5e-5, d; o->unused = 0;
    switch (o->type) {
    case 1:
        if (k == s) return perr(p, 4, k, k);
        if (!ev(p, s, k, &a)) return 0;
        if (!ev(p, k + 1, e, &b)) return k + 1 == e && !p->acc ? perr(p, 4, k, k) : 0;
        d = a - b;
        switch (o->op) {
        case OP_ADD: *v = a + b; break; case OP_SUB: *v = a - b; break; case OP_MUL: *v = a * b; break;
        case OP_DIV: if (b == 0) { p->code = 5; p->start = p->len = -1; return 0; } *v = a / b; break;
        case OP_EQ: *v = isnan(d) ? d : fabs(d) < t; break; case OP_NE: *v = isnan(d) ? d : fabs(d) >= t; break;
        case OP_LT: *v = isnan(d) ? d : d < 0 && fabs(d) >= t; break; case OP_LE: *v = isnan(d) ? d : d < 0 || fabs(d) < t; break;
        case OP_GT: *v = isnan(d) ? d : d > 0 && fabs(d) >= t; break; case OP_GE: *v = isnan(d) ? d : d > 0 || fabs(d) < t; break;
        case OP_AND: *v = isnan(a + b) ? NAN : fabs(a) >= t && fabs(b) >= t; break;
        case OP_OR: *v = isnan(a + b) ? NAN : fabs(a) >= t || fabs(b) >= t; break;
        }
        return 1;
    case 0: case 2:                                                     /* "not" returns its operand unchanged, what is left of it is not evaluated */
        if (k + 1 == e) return perr(p, 4, k, k);
        if (!ev(p, k + 1, e, &b)) return 0;
        *v = o->op == OP_NEG ? -b : b; return 1;
    case 3:
        if (k != s) return perr(p, 3, s, k);
        if (!ev(p, k + 1, e, &a)) return 0;
        if (o->op == OP_SIN || o->op == OP_COS || o->op == OP_TAN) a /= 57.29577951308232;      /* degrees (oracle cond2: tan(90) fails) */
        switch (o->op) {                                                /* FUN_180006290; the inverse ones give degrees */
        case OP_SIN: *v = sin(a); break; case OP_COS: *v = cos(a); break; case OP_TAN:
            if (fmod(a, 1.5707963267948966) == 0 && fmod(a, 3.141592653589793) != 0) return perr(p, 7, k, k);
            *v = tan(a); break;
        case OP_ATAN: *v = atan(a) * 57.29577951308232; break; case OP_SQ: *v = a * a; break; case OP_ABS: *v = fabs(a); break;
        case OP_ASIN: case OP_ACOS: if (fabs(a) > 1 + 1e-6) return perr(p, 7, k, k); a = fmax(-1, fmin(1, a)); *v = (o->op == OP_ASIN ? asin(a) : acos(a)) * 57.29577951308232; break;
        case OP_SQRT: if (a < 0) return perr(p, 7, k, k); *v = sqrt(a); break;
        }
        return 1;
    case 4: {
        char *q; *v = strtod(p->low + o->pos, &q);
        if (q != p->low + o->pos + o->len) return perr(p, 2, k, k);
        if (k != s) return perr(p, 3, s, k);
        return k + 1 != e ? perr(p, 3, k + 1, e) : 1; }
    default: {
        if (k != s || k + 1 != e) return perr(p, 3, s, k);
        char t2[600]; snprintf(t2, sizeof t2, "%.*s", o->len, p->text + o->pos);
        if (!strcasecmp(t2, "pi")) { *v = 3.141592653589793; return 1; }
        return accessor(p, t2, v); }
    }
}
static int ev(Parser *p, int s, int e, double *v) {                     /* the symbols s .. e - 1 */
    if (s >= p->n) return perr(p, 1, 0, p->n);
    for (;;) {                                                          /* enclosing brackets */
        int d = 0, k = s; if (s >= e || p->s[s].op != OP_LP) break;
        for (; k < e; k++) { if (p->s[k].op == OP_LP) d++; if (p->s[k].op == OP_RP && !--d) break; }
        if (k != e - 1) break;
        p->s[s].unused = p->s[k].unused = 0; s++; e--;
    }
    int best = -1;
    for (int k = s; k < e; k++) {
        if (p->s[k].op == OP_RP) return perr(p, 10, k, k);
        if (p->s[k].op == OP_LP) {
            int d = 0, q = k; for (; q < e; q++) { if (p->s[q].op == OP_LP) d++; if (p->s[q].op == OP_RP && !--d) break; }
            if (q == e) return perr(p, 9, k, p->n);
            k = q; continue;
        }
        if (best < 0 || p->s[k].prio <= p->s[best].prio) best = k;
    }
    return best < 0 ? perr(p, 0xd, s, e) : ev_op(p, s, e, best, v);
}
static int condition(const PrbProg *prog, Ents *l, int me, const char *text, double *value, char *out, size_t n) {
    Parser p = { 0 }; double v = 0; int ok, rc; char tok[600];
    const PrbStatement *s = me >= 0 ? l->e[me].s : NULL; const char *key = s ? prb_type_key(s->type) : "If";
    if (n) out[0] = 0;
    if (value) *value = NAN;
    if (!text || !text[0]) { msg(out, n, 0x52d, key ? key : ""); return 1; }
    p.text = text; p.low = strdup(text); p.prog = prog; p.ents = l; p.me = me; p.inch = s && s->unit_mode == PRB_UNITMODE_IMPERIAL;
    for (char *q = p.low; *q; q++) *q = isspace((unsigned char)*q) ? ' ' : (char)tolower((unsigned char)*q);
    ok = tokenize(&p) && ev(&p, 0, p.n, &v);
    if (ok) for (int k = 0; k + 1 < p.n; k++) if (p.s[k].unused) { ok = perr(&p, 8, k + 1, k + 1); break; }     /* FUN_180004f50 */
    if (ok) { rc = p.undec ? -1 : 0; if (value && !rc) *value = v; }
    else if (p.acc) { rc = 1; snprintf(out, n, "%s", p.acc_msg); }
    else { rc = 1; snprintf(tok, sizeof tok, "%.*s", p.start < 0 || p.len < 0 ? 0 : p.len, p.start < 0 ? "" : text + p.start); msg(out, n, p.code == 3 ? 0x593 : 0x27e, tok); }
    free(p.low); free(p.s); return rc;
}
int prb_condition_check(const PrbProg *p, uint32_t stmt_id, const char *text, double *value, char *out, size_t n) {
    Ents l = ents(p); int rc = condition(p, &l, ent_of(&l, stmt_id), text, value, out, n);
    ents_free(&l); return rc;
}

/* ------------------------------------------------------------------------------------------------ validation */
static int len_set(const PrbStatement *s, uint32_t axis) { return vis(s, axis) && lv(s, axis) == 2; }
static void val_update(const PrbProg *p, Ents *l, int me, Sink *k) {    /* FUN_1801ebc30 */
    const PrbStatement *s = l->e[me].s; int64_t b = lv(s, 0xb); int i; char t[600]; const char *f = sv(s, 5);
    const char *n5 = pname(s->type, 0x18), *n15 = pname(s->type, 0x15), *n1c = pname(s->type, 0x1c);
    int bad = 0;
    if (vis(s, 0x18) && dv(s, 0x18) < 0) { issue(k, 0x18, 0, 0x242, n5, "", ""); bad = 1; }              /* 1801e2cb0 */
    else if (vis(s, 0x18) && (b == 2 || b == 3) && dv(s, 0x18) > 100) { issue(k, 0x18, 0, 0x805, n5, "100.0000", ""); bad = 1; }
    if (b == 1) {                                                       /* 1801ea450; its coordinate system checks need the machine file: not made without one */
        if (lv(s, 0xd) == 4 && vis(s, 1)) {
            const PrbProp *o = pp(s, 1); int z = 0;
            for (int q = 0; o && q < 3; q++) z |= nz(o->v[q]) && !(vis(s, 0x10 + (uint32_t)q) && lv(s, 0x10 + (uint32_t)q) != 1);   /* 1801e35f0 */
            if (z) issue(k, 1, 1, 0x95d, "", "", "");
        }
    } else if (b == 2 || b == 3) {                                      /* 1801e2d70 */
        if (vis(s, 0x15)) {
            const char *x = sv(s, 0x15); int nc = 0; for (const char *q = x; *q; q++) nc += (*q & 0xc0) != 0x80;
            if (!x[0]) { issue(k, 0x15, 0, 0x268, n15, "", ""); bad = 1; }
            else if (nc > 20) { issue(k, 0x15, 0, 0x556, "", "", ""); bad = 1; }
            if (lv(s, 0x1c) < 0) { issue(k, 0x1c, 0, 0x242, n1c, "", ""); bad = 1; }
        }
    } else if (b == 4) {                                                /* 1801e2ef0, 1801e29c0 */
        if (!sv(s, 0xc)[0]) issue(k, 0xc, 0, 0x2d3, "", "", "");
        else if (!machine_var(sv(s, 0xc))) issue(k, 0xc, 0, 0x591, sv(s, 0xc), "", "");
        const char *x = sv(s, 2); double v;
        if (!x[0]) issue(k, 2, 0, 0x2ba, "", "", "");
        else {
            Parser q = { 0 }; q.text = x; q.prog = p; q.ents = l; q.me = me;
            if (!strchr(x, '.')) issue(k, 2, 0, 0x27e, x, "", "");
            else if (!accessor(&q, x, &v)) add_issue(k, s->id, 2, 0, q.acc_msg);
            else if (q.contact) issue(k, 2, 0, 0x5aa, "ContactPositions", s->name ? s->name : "", "");
        }
        return;
    } else if (b == 5) {                                                /* 1801e7b90 up to the machine's rotary axes (machine file) */
        if (!vis(s, 0x19) && !vis(s, 0x1a) && !vis(s, 0x1b)) { issue(k, 5, 0, 0x2d1, f, "", ""); return; }
        if (!len_set(s, 0x19) && !len_set(s, 0x1a) && !len_set(s, 0x1b)) { for (uint32_t a = 0x19; a <= 0x1b; a++) issue(k, a, 0, 0x544, "", "", ""); return; }
    }
    if (bad || !vis(s, 5)) return;
    /* 1801e5d30 */
    if (!f[0]) { issue(k, 5, 0, 0x3c5, "", "", ""); return; }
    if ((i = find_named(l, f)) < 0) { issue(k, 5, 0, 0x5e8, s->name ? s->name : "", f, f); return; }
    const PrbStatement *g = l->e[i].s;
    if (!calc_actuals(g)) { issue(k, 5, 0, 0x96c, g->name, "", ""); return; }
    if (b == 1 && vis(s, 0xf)) {
        const PrbProp *o = pp(s, 0xf); int z = 0;
        for (int q = 0; o && q < 3; q++) z |= nz(o->v[q]) && !(vis(s, 0x10 + (uint32_t)q) && lv(s, 0x10 + (uint32_t)q) != 1);   /* 1801e35f0 */
        if (z) { issue(k, 0xf, 0, 0x2f1, "", "", ""); return; }
    }
    if ((g->type >> 24) == 0x11 && b != 1) { l->e[me].undec = 1; return; }
    snprintf(t, sizeof t, "%s", f);
    if (!feature_ok(p, l, i, b)) issue(k, 5, 0, 0x2d1, t, "", "");
}
/* one statement's validator (class vtable: the addresses in formats/probe_statements.md 1). 0 = NOT DECODED */
static int validate1(const PrbProg *p, Ents *l, int i, Sink *k) {
    const PrbStatement *s = l->e[i].s; uint32_t t = s->type; char m[1400];
    if (is_feature(t) || t >> 24 == 0x14) { eval(p, l, i, k); return !l->e[i].undec; }
    k->e = &l->e[i]; k->inch = s->unit_mode == PRB_UNITMODE_IMPERIAL;
    switch (t) {
    case 0x12010000: {                                                  /* FUN_1801e04f0, FUN_180136b20 */
        double lo = k->inch ? 0.1 / 25.4 : 0.1; char b[60]; fmt_num(b, sizeof b, lo, 0, k->inch);
        static const uint32_t pos[2] = { 0x15, 0x16 };
        if (!prb_cycle_has_tip(p->a, s)) { issue(k, 0x29, 0, 0x564, "", "", ""); return 1; }
        if (dv(s, 1) <= lo) issue(k, 1, 0, 0x292, pname(t, 1), b, "");
        if (dv(s, 2) <= 0) issue(k, 2, 0, 0x292, pname(t, 2), k->inch ? "0.00000" : "0.0000", "");
        if (dv(s, 3) <= lo) issue(k, 3, 0, 0x292, pname(t, 3), b, "");
        for (int q = 0; q < 2; q++) if (dv(s, pos[q]) < 0) issue(k, pos[q], 0, 0x242, pname(t, pos[q]), "", "");
        if (!s->nkids) issue(k, 0, 0, 0x2bd, "", "", "");
        return 1; }
    case 0x12030000:
        if (l->e[i].up && l->e[i].up->type >> 24 == 0x14) return 1;     /* a Calibration's own: valid in every oracle case */
        val_update(p, l, i, k); return !l->e[i].undec;
    case 0x12040000: case 0x13080000: case 0x13040000: return 1;        /* FUN_180159580: always valid */
    case 0x12050000: return 0;                                          /* G-Code: FUN_1801def80 checks the text with the machine file */
    case 0x12060000:                                                    /* FUN_1801f6db0 */
        if (!s->nkids) { issue(k, 0, 1, 0x89a, s->name ? s->name : "", "", ""); return 1; }
        for (int q = 0; q < s->nkids; q++) {                            /* a child (Statement Reference) in error */
            Sink c = { 0 }; int j = ent_of(l, s->kids[q].id), bad = 0; int ok = j >= 0 && validate1(p, l, j, &c);
            for (int z = 0; z < c.n; z++) bad |= !c.l[z].warning;
            prb_issues_free(c.l, c.n); k->e = &l->e[i];
            if (!ok) return 0;
            if (bad) { issue(k, 0, 0, 0x607, "", "", ""); return 1; }
        }
        return 1;
    case 0x11010000: case 0x11020000: case 0x11030000: case 0x11040000: {
        /* 1801543e0, 180146bd0, 18013fec0, 18014bad0: too few child positions; with enough their geometry is NOT DECODED */
        int need = t == 0x11020000 ? 2 : t == 0x11010000 ? 1 : 3;
        if (t == 0x11010000) for (int q = 0; q < s->nkids; q++) if (s->kids[q].type >> 16 == 0x120d && !sv(&s->kids[q], 1)[0]) {
            issue(k, 0, 0, 0x885, "", "", ""); issue(k, 0, 0, 0x8cd, "", "", ""); return 1; }
        if (s->nkids >= need) return 0;
        if (t != 0x11010000) issue(k, 0, 0, t == 0x11020000 ? 0x933 : t == 0x11030000 ? 0x884 : 0x58e, "", "", "");
        return 1; }
    case 0x12090000: if (!sv(s, 1)[0]) issue(k, 1, 0, 0x2cf, "", "", ""); else if (!l->e[i].up) issue(k, 0, 0, 0x961, "", "", ""); else return 0;   /* 1801fbc80 */
        return 1;
    case 0x120c0000: case 0x120d0000: {                                 /* 1801f1410, 1801f5ef0 */
        if (sv(s, 1)[0]) return 0;                                  /* what a named position has to be: NOT DECODED */
        issue(k, 1, 0, 0x894, "", "", ""); return 1; }
    case 0x12070000: {                                                  /* FUN_1801fc3a0 */
        const char *n = s->name ? s->name : ""; int j = find_named2(l, n, i);     /* it is named as the statement it stands for */
        if (j < 0) { issue(k, 0, 0, 0x2d4, n, "", ""); return 1; }
        if (!calc_actuals(l->e[j].s)) { issue(k, 0, 0, 0x96c, l->e[j].s->name, "", ""); return 1; }
        return 1; }
    case 0x13000000: case 0x13030000: {
        int rc = condition(p, l, i, sv(s, 1), NULL, m, sizeof m);
        if (rc > 0) add_issue(k, s->id, 1, 0, m);
        if (t == 0x13030000 && !s->nkids) issue(k, 0, 1, 0x3f2, "", "", "");
        return rc >= 0; }
    case 0x13010000: case 0x13020000: if (!s->nkids) issue(k, 0, 1, 0x3f2, "", "", ""); return 1;
    case 0x13070000: {                                                  /* FUN_18015ac90 */
        const char *n = sv(s, 1); int j;
        if (strpbrk(n, "{}[]\\:<>@~=&^%$!\"`|;,'?#()+-*/ .") || strstr(n, "\302\243") || strstr(n, "\302\254") || strstr(n, "\302\246")) {
            issue(k, 1, 0, 0x863, "{}[]\\:<>@~=&^%$\302\243!\"`\302\254|\302\246;,'?#()+-*/ .", "", ""); return 1; }
        if (!n[0]) issue(k, 1, 0, 0x53f, "", "", "");
        else if ((j = find_named(l, n)) < 0) issue(k, 0, 0, 0x2da, n, "", "");
        else if (l->e[j].s->type != 0x13080000) { issue(k, 0, 0, 0x298, "", "", ""); issue(k, 1, 0, 0x298, "", "", ""); }
        return 1; }
    }
    return 0;
}
static int reg_index(uint32_t t, uint32_t prop) {
    uint32_t pid; if (!prop) return -1;
    for (int k = 0; prb_prop_reg_item(t, k, &pid, NULL, NULL, NULL); k++) if (pid == prop) return k;
    return 1 << 20;
}
int prb_validate(const PrbProg *p, PrbIssue **list, int *undecoded) {
    Ents l = ents(p); PrbIssue *out = NULL; int n = 0, und = 0;
    for (int i = 0; i < l.n; i++) {
        if (!l.e[i].own) continue;
        Sink k = { 0 }; uint32_t t = l.e[i].s->type;
        if (!validate1(p, &l, i, &k)) und++;
        if (k.n) { out = realloc(out, sizeof *out * (size_t)(n + k.n)); if (!out) abort(); }
        for (int a = 0; a < k.n; a++) {                                 /* registration order, the statement itself first, errors before warnings */
            int b = a; PrbIssue x = k.l[a];
            for (; b > 0 && (out[n + b - 1].warning > x.warning || (out[n + b - 1].warning == x.warning && reg_index(t, out[n + b - 1].prop) > reg_index(t, x.prop))); b--) out[n + b] = out[n + b - 1];
            out[n + b] = x;
        }
        n += k.n; free(k.l);
    }
    ents_free(&l); *list = out; if (undecoded) *undecoded = und;
    return n;
}
void prb_issues_free(PrbIssue *l, int n) { for (int i = 0; i < n; i++) free(l[i].text); free(l); }
