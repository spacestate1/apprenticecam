/* cui_probedb.c - the Probing dialog's probe database ("Select probe": PP_pdbProbeDatabase CpdbDatabaseDlg, dialog 14009; "Edit Probe" / "Create":
   CpdbEditDlg, dialog 14011) and mcprobe's Probe Configuration (CConfigDlg FUN_180024f10, dialog 103). formats/probe_dialog.md 6, 7.
   The database is the one stored in the part (the PROBE_DATA record's .RenPD text); a change is written back there. Nothing is written to
   Mastercam's folders or the registry: the Configuration is kept in <config dir>/probing.cfg (ours). */
#include "cui_probe_int.h"
#include "../platform.h"
#include "../paths.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ---- Probe Configuration: the registry values FUN_1800252c0 reads / FUN_180025750 writes ---- */
char pcfg_path[PCFG_N][1024]; double pcfg_approach[2] = { 1.0, 25.0 }, pcfg_safety[2] = { 1.0, 25.0 };   /* [metric]; Configure_Registry @180013860 */
int show_probecfg; static int pcfg_read, cat_read;
static const char *const PKEY[PCFG_N] = { "Filename-ProbeMachineFilePath", "NC filename", "Filename-ProbeMacroFilePath", "Filename-ProbeDatabaseFilePath" };
static int metric(void) { return mcam_is_metric(&F) ? 1 : 0; }
int pdb_prec(void) { return metric() ? 4 : 5; }
void pcfg_load(void) {
    if (pcfg_read) return;
    pcfg_read = 1; char fn[1200], l[1300]; config_file(fn, sizeof fn, "probing.cfg"); FILE *f = fopen(fn, "r"); if (!f) return;
    while (fgets(l, sizeof l, f)) {
        l[strcspn(l, "\r\n")] = 0; char *e = strchr(l, '='); if (!e) continue;
        *e++ = 0;
        for (int k = 0; k < PCFG_N; k++) if (!strcmp(l, PKEY[k])) snprintf(pcfg_path[k], sizeof pcfg_path[k], "%s", e);
        if (!strcmp(l, "Approach distance.Value")) pcfg_approach[0] = atof(e); else if (!strcmp(l, "Approach distance.MetricValue")) pcfg_approach[1] = atof(e);
        else if (!strcmp(l, "Safety plane.Value")) pcfg_safety[0] = atof(e); else if (!strcmp(l, "Safety plane.MetricValue")) pcfg_safety[1] = atof(e);
    }
    fclose(f);
}
static int pcfg_save(void) {
    char dir[1024], fn[1200]; config_dir_make(dir, sizeof dir); config_file(fn, sizeof fn, "probing.cfg"); FILE *f = fopen(fn, "w");
    if (!f) { snprintf(cam_msg, sizeof cam_msg, "cannot write %s", fn); return 0; }
    for (int k = 0; k < PCFG_N; k++) fprintf(f, "%s=%s\n", PKEY[k], pcfg_path[k]);
    fprintf(f, "Approach distance.Value=%f\nApproach distance.MetricValue=%f\nSafety plane.Value=%f\nSafety plane.MetricValue=%f\n", pcfg_approach[0], pcfg_approach[1], pcfg_safety[0], pcfg_safety[1]);
    return fclose(f) == 0;
}
double pcfg_dist(int safety) { pcfg_load(); double v = safety ? pd_safety : pd_approach; return v >= 0 ? v : (safety ? pcfg_safety : pcfg_approach)[metric()]; }
void probecfg_open(void) { pcfg_load(); show_probecfg = 1; cam_msg[0] = 0; }
/* the distances the user leaves go to the dialog whatever closes it (FUN_18000c6d0 copies them back after DoModal; the safety plane when it
   moved by more than 0.001); OK also stores everything */
int probecfg_close(int ok, double approach, double safety) {
    if (!show_probecfg) return 0;
    show_probecfg = 0;
    if (fabs(pcfg_dist(1) - safety) > 0.001) pd_safety = safety;
    pd_approach = approach;
    if (!ok) return 1;
    pcfg_approach[metric()] = approach; pcfg_safety[metric()] = safety;
    cat_read = 0;                                           /* the database file may be another one now */
    return pcfg_save();
}

/* ---- the catalogue (.RenPC): module names / types, styli ---- */
typedef struct { int id, type, trans; char name[40]; } Mod;
typedef struct { int id, tip, thread; double rad, ewl, a, b, c, e, f; char name[40]; } Sty;
static Mod mod[64]; static int nmod; static Sty sty[256]; static int nsty;
/* the catalogue's file (user decision PRB-35), read only: beside the configured Probe Database File, else the user's shared Mastercam
   folder (CProbeInterface::InitAndLoadPrbDB @180015530: <shared>common\\PROBEDATA\\Probe Database\\ + "ProbeCatalogue.RenPC", its +0x30).
   $PROBE_CATALOGUE (tests) replaces both */
static FILE *cat_open(void) {
    char fn[1200]; const char *e = getenv("PROBE_CATALOGUE"); FILE *f = NULL; if (e) return fopen(e, "r");
    pcfg_load();
    if (pcfg_path[PCFG_DB][0]) {
        snprintf(fn, sizeof fn, "%.1000s", pcfg_path[PCFG_DB]); char *s = strrchr(fn, '/'), *b = strrchr(fn, '\\'); if (b > s) s = b;
        s = s ? s + 1 : fn; snprintf(s, sizeof fn - (size_t)(s - fn), "ProbeCatalogue.RenPC"); f = fopen(fn, "r");
    }
    if (!f && site_file(fn, sizeof fn, "shared", "common/PROBEDATA/Probe Database/ProbeCatalogue.RenPC")) f = fopen(fn, "r");
    return f;
}
static void cat_load(void) {
    if (cat_read) return;
    cat_read = 1; nmod = nsty = 0; FILE *f = cat_open(); if (!f) return;
    char l[8192]; int sec = 0;
    while (fgets(l, sizeof l, f)) {
        if (l[0] == ';') continue;
        if (l[0] == '[') { sec = !strncmp(l, "[Probes]", 8) ? 1 : !strncmp(l, "[Styli]", 7) ? 2 : 0; continue; }
        char *q = strchr(l, '='); if (!q) continue;
        *q++ = 0; for (char *z = l + strlen(l); z > l && z[-1] == ' '; ) *--z = 0;
        if (sec == 1 && nmod < 64) { Mod *m = &mod[nmod]; if (sscanf(q, "%d|%d|%d", &m->id, &m->type, &m->trans) == 3) { snprintf(m->name, sizeof m->name, "%s", l); nmod++; } }
        if (sec == 2 && nsty < 256) { Sty *s = &sty[nsty]; double x, y;
            if (sscanf(q, "%d|%d|%lf|%lf|%lf|%lf|%lf|%lf|%lf|%lf|%lf|%d", &s->id, &s->tip, &s->rad, &s->ewl, &x, &y, &s->a, &s->b, &s->c, &s->e, &s->f, &s->thread) == 12) { snprintf(s->name, sizeof s->name, "%s", l); nsty++; } }
    }
    fclose(f);
}

/* ---- the database text ---- */
typedef struct { PrbProp *p; int n; char *rest; } Prb;        /* REST: the lines after the property line up to the one that ends with '%' */
static char *head; static const char *eol = "\r\n"; static int old08; static Prb *pv; static int npv, dirty;      /* HEAD: the lines before the number of probes */
int show_probedb, pdb_sel; int pdb_edit; static int edit_new, ren; static Prb keep;      /* REN: 1 the name was changed, 2 the warning was shown */
static void prb_drop(Prb *q) { prb_props_free(q->p, q->n); free(q->rest); memset(q, 0, sizeof *q); }
static void db_free(void) { for (int i = 0; i < npv; i++) prb_drop(&pv[i]); free(pv); pv = NULL; npv = 0; free(head); head = NULL; dirty = 0; }
static PrbProp *pp(const Prb *q, uint32_t id) { for (int i = 0; i < q->n; i++) if (q->p[i].id == id) return &q->p[i]; return NULL; }
static double pnum(const Prb *q, uint32_t id) { PrbProp *p = pp(q, id); return p && p->raw ? atof(p->raw) : 0; }
static int pint(const Prb *q, uint32_t id) { PrbProp *p = pp(q, id); return p && p->raw ? (int)strtol(p->raw, NULL, p->type == PRB_DT_ENUM ? 16 : 10) : 0; }
static const char *pstr(const Prb *q, uint32_t id) { PrbProp *p = pp(q, id); return p && p->str ? p->str : p && p->raw ? p->raw : ""; }
/* the installed file's property line ("ProbeDatabase~Version 0.8", LF lines): "~" %x id "," digit "|" value. Read off that file beside the
   "Version 2 2" text of the same probe (formats/probe_newop.md 4): digit = the token's bits without 4 (0 k, 1 l, 3 n), the data types are the
   2 2 text's. An edited database is written back in the form it has. 0 = no such line */
static int line08(const char *l, Prb *q) {
    static const struct { uint8_t id, t; } ty[] = { { 1, 5 }, { 2, 10 }, { 3, 5 }, { 4, 10 }, { 0x10, 10 }, { 0x11, 3 }, { 0x12, 2 }, { 0x13, 2 }, { 0x14, 2 }, { 0x15, 2 }, { 0x16, 2 }, { 0x17, 10 }, { 0x19, 10 },
        { 0x1a, 3 }, { 0x1b, 0x12 }, { 0x1c, 0x12 }, { 0x1d, 0x12 }, { 0x21, 2 }, { 0x22, 2 }, { 0x23, 10 }, { 0x24, 10 }, { 0x25, 5 } };
    while (*l == '~') {
        unsigned id, k; int at = 0; if (sscanf(l, "~%x,%u|%n", &id, &k, &at) != 2 || !at || k > 3) return 0;
        l += at; size_t n = strcspn(l, "~"); q->p = realloc(q->p, sizeof *q->p * (size_t)(q->n + 1)); if (!q->p) abort();
        PrbProp *p = &q->p[q->n++]; memset(p, 0, sizeof *p); p->id = id; p->bits = 4 | (int)k; p->edit = 1; p->name_id = -1; p->reg_type = -1; p->type = 5;
        for (size_t i = 0; i < sizeof ty / sizeof *ty; i++) if (ty[i].id == id) p->type = ty[i].t;
        char *v = strndup(l, n); if (p->type == 5) prb_prop_set_string(p, v), free(v); else p->raw = v;
        l += n;
    }
    return *l == 0 && q->n > 0;
}
static char *line_build(const Prb *q) {
    if (!old08) return prb_props_build(q->p, q->n);
    size_t c = 1, at = 0; for (int i = 0; i < q->n; i++) c += strlen(q->p[i].raw) + 16;
    char *o = malloc(c); if (!o) abort(); o[0] = 0;
    for (int i = 0; i < q->n; i++) at += (size_t)sprintf(o + at, "~%x,%d|%s", q->p[i].id, q->p[i].bits & 3, q->p[i].raw);
    return o;
}
static int line_parse(const char *l, Prb *q, char *err, size_t errn) {
    if (!old08) return prb_props_parse(l, &q->p, &q->n, err, errn);
    if (line08(l, q)) return 0;
    prb_props_free(q->p, q->n); q->p = NULL; q->n = 0; snprintf(err, errn, "the probe database's line was not read"); return -1;
}
static int db_parse(const uint8_t *db, uint32_t n, char *err, size_t errn) {
    db_free();
    char *t = malloc((size_t)n + 1); if (!t) abort();
    memcpy(t, db, n); t[n] = 0;
    char *q = strstr(t, "\n~"); if (!q) { free(t); snprintf(err, errn, "the probe database has no probe"); return -1; }
    *q = 0; char *c = strrchr(t, '\n'); if (!c) { free(t); return -1; }
    c[1] = 0; head = strdup(t); q++; eol = strstr(t, "\r\n") ? "\r\n" : "\n"; old08 = strstr(t, "ProbeDatabase~Version 0.8") != NULL;
    char last[4]; snprintf(last, sizeof last, "%%%s", eol); size_t el = strlen(eol);
    while (*q == '~') {
        char *e = strstr(q, eol); if (!e) break;
        *e = 0; char *r = e + el, *z = strstr(r, last); if (!z) break;
        char hold = z[1 + el]; z[1 + el] = 0;
        Prb b = { 0 }; if (line_parse(q, &b, err, errn)) { free(t); return -1; }
        b.rest = strdup(r); pv = realloc(pv, sizeof *pv * (size_t)(npv + 1)); if (!pv) abort(); pv[npv++] = b;
        z[1 + el] = hold; q = z + 1 + el;
    }
    free(t); return npv ? 0 : -1;
}
static uint8_t *db_build(uint32_t *n) {
    size_t cap = strlen(head) + 64; for (int i = 0; i < npv; i++) cap += strlen(pv[i].rest) + 4096;
    char *o = malloc(cap); size_t at = (size_t)sprintf(o, "%s%d%s", head, npv, eol);
    for (int i = 0; i < npv; i++) { char *l = line_build(&pv[i]); size_t need = at + strlen(l) + strlen(pv[i].rest) + 8; if (need > cap) { cap = 2 * need; o = realloc(o, cap); if (!o) abort(); }
        at += (size_t)sprintf(o + at, "%s%s%s", l, eol, pv[i].rest); free(l); }
    *n = (uint32_t)at; return (uint8_t *)o;
}

/* ---- Select probe ---- */
/* CProbeInterface +0x60, the selected probe: SetProbeSelected @180018ad0 (the program's first Cycle or Calibration; ShowToolDialog's first
   call: without one the name before stays), then the dialog's choice. A Cycle made by an insert gets it as prop 9 (FUN_1800115a0).
   NOT DECODED: whether a new part clears it; ours does */
static char selname[200];
const char *pdb_selected(void) { return selname; }
void pdb_selected_reset(void) { selname[0] = 0; }
static uint32_t probe_prop(const PrbStatement *s) { return s->type == 0x12010000 ? 9 : s->type == 0x14000000 ? 1 : 0; }
int probedb_open(void) {
    char err[200] = ""; if (!show_probedlg) return 0;
    cat_load();
    if (!pd_a.db || db_parse(pd_a.db, pd_a.ndb, err, sizeof err)) { snprintf(cam_msg, sizeof cam_msg, "%s", err[0] ? err : "the part has no probe database"); return 0; }
    pdb_sel = 0; pdb_edit = 0; const char *cur = NULL;
    for (int r = 0; r < pd_nrows && !cur; r++) { uint32_t id = probe_prop(pd_rows[r].s);
        if (id) for (int i = 0; i < pd_rows[r].s->nprops; i++) if (pd_rows[r].s->props[i].id == id) cur = pd_rows[r].s->props[i].str; }
    if (cur) snprintf(selname, sizeof selname, "%s", cur);
    for (int i = 0; i < npv; i++) if (!strcmp(pstr(&pv[i], 1), selname)) pdb_sel = i;
    show_probedb = 1; cam_msg[0] = 0; return 1;
}
int pdb_count(void) { return npv; }
static const Sty *sty_of(const Prb *q) { int id = pint(q, 0x10); for (int i = 0; i < nsty; i++) if (sty[i].id == id) return &sty[i]; return NULL; }
/* the effective working length GetEWL gives. A custom stylus (prop 0x10 = 0): FUN_180034270: ball A, length B, stem C, taper start E, holder F,
   holder radius by the thread (3.5 / 3.5 / 7 / 10 mm diameter): ball radius < holder radius: where the holder's taper reaches the ball radius,
   else B + the extension. A catalogue stylus: its EWL (FUN_180034950 l.31107) + extension only for that "wider ball" case. -1: no catalogue */
static double ewl(const Prb *q) {
    double u = metric() ? 1.0 : 0.03937007874015748;
    if (pint(q, 0x10)) { const Sty *s = sty_of(q); return s ? s->ewl * u : -1; }
    int th = pint(q, 0x17); double R = (th <= 1 ? 3.5 : th == 2 ? 7.0 : 10.0) * u * 0.5, A = pnum(q, 0x12), B = pnum(q, 0x13), C = pnum(q, 0x14), E = pnum(q, 0x15), H = pnum(q, 0x16), r = A * 0.5, s = C * 0.5;
    if (r >= R - 1e-5 || R == s) return B + pnum(q, 0x21);
    double k = ((B - E) - (B - H)) / (R - s); return (B - H) - k * s + k * r;
}
void pdb_row(int i, char *name, size_t nn, char *dia, size_t nd, char *el, size_t ne) {
    if (nn) name[0] = 0; if (nd) dia[0] = 0; if (ne) el[0] = 0; if (i < 0 || i >= npv) return;
    int p = metric() ? 4 : 5; const Sty *s = sty_of(&pv[i]); double u = metric() ? 1.0 : 0.03937007874015748;                /* "%.*f" FUN_1800173b0 l.10850-10869 */
    snprintf(name, nn, "%s", pstr(&pv[i], 1));
    if (!pint(&pv[i], 0x10) || s) snprintf(dia, nd, "%.*f", p, pint(&pv[i], 0x10) ? s->rad * 2 * u : pnum(&pv[i], 0x12));   /* GetNominalRadius(1) * 2 */
    double e = ewl(&pv[i]); if (e >= 0) snprintf(el, ne, "%.*f", p, e);
}
/* OK: the database into the part; then (CProbeInterface::ShowToolDialog @180019050) the name equal to the selected one (_wcsicmp, l.16842):
   Mastercam does nothing more, so the op can stay without a tool. Ours (approved
   deviation PRB-37): the op always gets the probe's tool. A name not equal is the selected probe now, in prop 9 of every Cycle and prop 1 of every Calibration of the program, and the op's
   tool follows: cui_probenew.c probe_tool_choose (used at the Probing dialog's OK), at once in a new op's tool step */
/* the database was changed in the dialog: OK and Cancel ask first (FUN_1800173b0, FUN_180018f20: strings 14023 / 14024, Yes / No / Cancel):
   Yes keeps the changes, No takes the database as it was, Cancel goes back to the dialog */
int pdb_modified(void) { return show_probedb && dirty; }
int pdb_discard(void) {
    if (!pdb_modified()) return 1;
    char nm[200], err[200] = ""; snprintf(nm, sizeof nm, "%s", pdb_sel >= 0 && pdb_sel < npv ? pstr(&pv[pdb_sel], 1) : "");
    if (db_parse(pd_a.db, pd_a.ndb, err, sizeof err)) { snprintf(cam_msg, sizeof cam_msg, "%s", err); return 0; }
    dirty = 0;
    for (pdb_sel = 0; pdb_sel < npv; pdb_sel++) if (!strcmp(pstr(&pv[pdb_sel], 1), nm)) return 1;
    pdb_sel = 0; return 2;                                  /* the chosen probe was only in the changes */
}
/* OK with the answer No; a probe that was only in the changes: the dialog closes without a choice (ours, what the 2017 code does then: NOT DECODED) */
int probedb_ok_discard(void) { int r = pdb_discard(); if (r == 1) return probedb_ok(); if (r == 2) probedb_cancel(); return r == 2; }
static void db_store(void) { uint32_t len; uint8_t *b = db_build(&len); free(pd_a.db); pd_a.db = b; pd_a.ndb = len; }
/* Cancel with the answer Yes: the changed database stays (ours: in the part), the probe chosen does not */
int probedb_cancel_keep(void) {
    if (!pdb_modified()) { probedb_cancel(); return 1; }
    int step = probenew_tool_step(); if (!step) pde_undo_mark(0);
    db_store(); pdi_marks_stale(); if (!step) pde_undo_done();
    probedb_cancel(); return 1;
}
int probedb_ok(void) {
    if (!show_probedb || pdb_sel < 0 || pdb_sel >= npv) return 0;
    char nm[200]; snprintf(nm, sizeof nm, "%s", pstr(&pv[pdb_sel], 1)); int n = 0, step = probenew_tool_step(), other = strcasecmp(nm, selname);
    if (!step) pde_undo_mark(0);
    if (dirty) { db_store(); n++; }
    if (other) {
        snprintf(selname, sizeof selname, "%s", nm);
        for (int r = 0; r < pd_nrows; r++) { PrbStatement *s = pd_rows[r].s; uint32_t id = probe_prop(s);
            if (id) for (int i = 0; i < s->nprops; i++) if (s->props[i].id == id && strcmp(s->props[i].str ? s->props[i].str : "", nm)) { prb_prop_set_string(&s->props[i], nm); n++; } }
    }
    if (!step) probe_tool_choose(nm);
    db_free(); show_probedb = 0; cam_msg[0] = 0;
    if (step) return probenew_tool_done(nm);
    if (!n) { pde_undo_drop(); return 1; }
    pdi_load_step(); pdi_rows_keep(); pde_undo_done(); return 1;
}
void probedb_cancel(void) { if (pdb_edit) probeedit_close(0); show_probedb = 0; db_free(); if (probenew_tool_step()) probenew_tool_done(NULL); }
const char *pdb_name(int i) { return i >= 0 && i < npv ? pstr(&pv[i], 1) : ""; }
int pdb_delete(void) {          /* after the question 14028 */
    if (!show_probedb || pdb_sel < 0 || pdb_sel >= npv || npv < 2) return 0;
    prb_drop(&pv[pdb_sel]); memmove(&pv[pdb_sel], &pv[pdb_sel + 1], sizeof *pv * (size_t)(npv - pdb_sel - 1)); npv--; if (pdb_sel >= npv) pdb_sel = npv - 1;
    dirty = 1; return 1;
}

/* ---- Edit Probe: the property collection of CpdbProbe (FUN_180025b60 General, FUN_180026ab0 SPRINT, FUN_180026f70 Stylus Parameters), in registration
   order. Hidden as registered: 0x24 debounce, 0x11 tip type, 0x19 spinable, 0xa-0xc, 0x25 serial. SPRINT (0x1c) is shown for a scanning module only
   by its "nominal deflection": the rule is NOT DECODED, the category is left out; Stylus Parameters are the custom stylus (help text 14076) */
static const struct { uint16_t id; int16_t name; uint8_t dt, ro, cat; } ED[] = {
    { 0x1b, 14016, 0x12, 0, 1 }, { 1, 14110, 5, 0, 0 }, { 3, 14014, 5, 0, 0 }, { 0x1a, 14113, 3, 0, 0 }, { 4, 14109, 10, 0, 0 }, { 2, 14114, 10, 1, 0 }, { 0x23, 14144, 10, 1, 0 },
    { 0x10, 14134, 10, 0, 0 }, { 0x21, 14006, 2, 0, 0 }, { 0x1d, 14015, 0x12, 0, 1 }, { 0x12, 14129, 2, 0, 0 }, { 0x13, 14133, 2, 0, 0 }, { 0x14, 14135, 2, 0, 0 },
    { 0x15, 14131, 2, 0, 0 }, { 0x16, 14132, 2, 0, 0 }, { 0x17, 14136, 10, 0, 0 } };
enum { NED = sizeof ED / sizeof *ED };
static Prb *ep(void) { return pdb_edit && pdb_sel >= 0 && pdb_sel < npv ? &pv[pdb_sel] : NULL; }
int pde_rows(void) { Prb *q = ep(); return !q ? 0 : pint(q, 0x10) ? 9 : NED; }
int pde_row_cat(int k) { return k >= 0 && k < NED && ED[k].cat; }
int pde_row_name(int k) { return k >= 0 && k < NED ? ED[k].name : 0; }
int pde_row_enum(int k) { return k >= 0 && k < NED && ED[k].dt == 10; }
int pde_row_ro(int k) { return k < 0 || k >= NED || ED[k].ro || ED[k].cat || (ED[k].id == 4 && !nmod); }
/* enum items: VALUE + a string id or a text of the catalogue */
int pde_enum(int k, int e, int *val, int *sid, const char **txt) {
    static const int16_t ty[4] = { 14115, 14116, 14118, 14117 }, tr[4] = { 14146, 14145, 14147, 14148 }, th[4] = { 14138, 14139, 14140, 14141 };
    *sid = 0; *txt = ""; *val = e; if (k < 0 || k >= NED || e < 0) return 0;
    switch (ED[k].id) {
    case 2: if (e > 3) return 0; *sid = ty[e]; return 1;
    case 0x23: if (e > 3) return 0; *sid = tr[e]; return 1;
    case 0x17: if (e > 3) return 0; *sid = th[e]; return 1;
    case 4: if (e >= nmod) return 0; *val = mod[e].id; *txt = mod[e].name; return 1;
    case 0x10: if (!e) { *sid = 14130; return 1; } if (e > nsty) return 0; *val = sty[e - 1].id; *txt = sty[e - 1].name; return 1;
    }
    return 0;
}
void pde_row_value(int k, char *t, size_t n) {
    Prb *q = ep(); if (n) t[0] = 0; if (!q || k < 0 || k >= NED || ED[k].cat) return;
    if (ED[k].dt != 10) { snprintf(t, n, "%s", pstr(q, ED[k].id)); return; }
    int v = pint(q, ED[k].id), w, sid; const char *x;
    for (int e = 0; pde_enum(k, e, &w, &sid, &x); e++) if (w == v) { const char *s = sid ? prb_res_string(sid) : x; if (s) { snprintf(t, n, "%s", s); return; } }
    snprintf(t, n, "%d", v);
}
static void set_raw(Prb *q, uint32_t id, const char *v) { PrbProp *p = pp(q, id); if (p) { free(p->raw); p->raw = strdup(v); } }
/* ValidateFields FUN_180027500 (stylus, extension) + the name checks 14054 / 14161 / 14063 and the tool change ID's 14063 -> a string id, 0 fine */
int probeedit_check(void) {
    Prb *q = ep(); if (!q) return 0;
    const char *nm = pstr(q, 1); if (!nm[0]) return 14054;
    for (int i = 0; i < npv; i++) if (i != pdb_sel && !strcmp(pstr(&pv[i], 1), nm)) return 14161;
    if (strpbrk(pstr(q, 3), "!$%^&*()+=\\") || strstr(pstr(q, 3), "\xc2\xa3")) return 14063;
    double big = metric() ? 1000.0 : 39.37007874015748, x = pnum(q, 0x21), A, B, C, E, H;
    if (x < 0) return 14050;
    if (x > big) return 14172;
    if (pint(q, 0x10)) return 0;
    A = pnum(q, 0x12); B = pnum(q, 0x13); C = pnum(q, 0x14); E = pnum(q, 0x15); H = pnum(q, 0x16);
    if (A > (metric() ? 500.0 : 19.68503937007874)) return 14073;
    if (A <= 0 || B <= 0 || C <= 0 || E <= 0 || H <= 0) return 14070;
    if (C > A) return 14065;
    if (E > H) return 14037;
    if (B < H) return 14038;
    if (B - H <= A * 0.5) return 14173;
    return B > big ? 14174 : 0;
}
int pde_set(int k, const char *v) {
    Prb *q = ep(); if (!q || k >= pde_rows() || pde_row_ro(k)) { snprintf(cam_msg, sizeof cam_msg, "that row is not shown or read-only"); return 0; }
    uint32_t id = ED[k].id; char b[64], *e;
    if (ED[k].dt == 5) { PrbProp *p = pp(q, id); if (!p) return 0; if (id == 1 && !ren && strcmp(p->str ? p->str : "", v)) ren = 1; prb_prop_set_string(p, v); return 1; }
    double x = strtod(v, &e); if (e == v || *e) { snprintf(cam_msg, sizeof cam_msg, "not a number: %s", v); return 0; }
    if (ED[k].dt == 2) prb_number(b, sizeof b, x, metric() ? 4 : 5); else snprintf(b, sizeof b, ED[k].dt == 10 ? "%x" : "%d", (int)x);
    set_raw(q, id, b);
    if (id == 4) for (int i = 0; i < nmod; i++) if (mod[i].id == (int)x) { snprintf(b, sizeof b, "%x", mod[i].type); set_raw(q, 2, b); snprintf(b, sizeof b, "%x", mod[i].trans); set_raw(q, 0x23, b); }   /* catalogue +0xb8 / +0xbc */
    return 1;
}
/* "Rename Probe" (strings 14125 / 14126, FUN_18001e680: OK box with the exclamation mark), once for each Edit Probe, after the name changed; not for a new probe */
int probeedit_rename_warn(void) { if (!pdb_edit || edit_new || ren != 1) return 0; ren = 2; return 1; }
static Prb prb_dup(const Prb *q) { Prb r = { 0 }; char *l = line_build(q), e[100]; line_parse(l, &r, e, sizeof e); free(l); r.rest = strdup(q->rest); return r; }
int probeedit_open(void) { if (!show_probedb || pdb_sel < 0 || pdb_sel >= npv) return 0; keep = prb_dup(&pv[pdb_sel]); edit_new = ren = 0; pdb_edit = 1; cam_msg[0] = 0; return 1; }
/* Create (FUN_180018170): a new probe with the registration's default values + tip 1 (CreateTip(1, 0, 3.0)), then Edit Probe on it; Cancel there
   takes it back. The order of the tokens = the collection's own hash order, as in every stored line (so the copied line of a probe) */
int probeedit_create(void) {
    if (!show_probedb || !npv) return 0;
    Prb q = prb_dup(&pv[0]); int m = metric(); char b[64], nm[100]; const char *base = prb_res_string(14098);
    static const struct { int id; double v; } d[] = { { 0x12, 6 }, { 0x13, 75 }, { 0x14, 4.4 }, { 0x15, 7 }, { 0x16, 16.5 } };
    for (size_t i = 0; i < sizeof d / sizeof *d; i++) { prb_number(b, sizeof b, d[i].v * (m ? 1 : 0.03937007874015748), m ? 4 : 5); set_raw(&q, (uint32_t)d[i].id, b); }
    set_raw(&q, 0x17, "2"); set_raw(&q, 0x21, "0"); set_raw(&q, 0x1a, "0"); set_raw(&q, 4, "1"); set_raw(&q, 0x10, "1");
    for (int i = 0; i < nmod; i++) if (mod[i].id == 1) { snprintf(b, sizeof b, "%x", mod[i].type); set_raw(&q, 2, b); snprintf(b, sizeof b, "%x", mod[i].trans); set_raw(&q, 0x23, b); }
    PrbProp *p = pp(&q, 3); if (p) prb_prop_set_string(p, "-1");
    if (!base) base = "14098";
    snprintf(nm, sizeof nm, "%s", base); p = pp(&q, 1); if (p) prb_prop_set_string(p, nm);
    static const char TIP[] = "0.000000;0.000000;0.000000;0.000000;0.000000;;%"; char t[160];   /* a 0.8 line has one whole number less */
    snprintf(t, sizeof t, "1;3;0;0;0;1;0;0;0;0;0;0;0;0;%s%s%s", old08 ? "" : "0;", TIP, eol); free(q.rest); q.rest = strdup(t);
    pv = realloc(pv, sizeof *pv * (size_t)(npv + 1)); if (!pv) abort();
    pv[npv++] = q; pdb_sel = npv - 1; edit_new = 1; pdb_edit = 1; cam_msg[0] = 0; return 1;
}
int probeedit_close(int ok) {
    if (!pdb_edit) return 0;
    int bad = ok ? probeedit_check() : 0;
    if (bad) { const char *s = prb_res_string(bad); if (s) snprintf(cam_msg, sizeof cam_msg, "%s", s); else snprintf(cam_msg, sizeof cam_msg, "string %d", bad); return 0; }
    if (ok) { if (!edit_new) { char *a = line_build(&keep), *b = line_build(&pv[pdb_sel]); if (strcmp(a, b)) dirty = 1; free(a); free(b); } else dirty = 1; }
    else if (edit_new) { prb_drop(&pv[--npv]); pdb_sel = 0; }
    else { prb_drop(&pv[pdb_sel]); pv[pdb_sel] = keep; memset(&keep, 0, sizeof keep); }
    prb_drop(&keep); pdb_edit = 0; cam_msg[0] = 0; return 1;
}

/* ---- steps ---- */
static void dump(void) {
    printf("    probedb %s probes %d sel %d dirty %d edit %d\n", show_probedb ? "open" : "closed", npv, pdb_sel, dirty, pdb_edit);
    for (int i = 0; i < npv; i++) { char a[120], b[40], c[40]; pdb_row(i, a, sizeof a, b, sizeof b, c, sizeof c); printf("    probe %d \"%s\" dia %s ewl %s\n", i, a, b[0] ? b : "-", c[0] ? c : "-"); }
    for (int k = 0; k < pde_rows(); k++) if (!ED[k].cat) printf("    prow %x %s%s\n", ED[k].id, ED[k].dt == 10 ? "item " : "", ED[k].dt == 10 ? (pp(ep(), ED[k].id) ? pp(ep(), ED[k].id)->raw : "-") : pstr(ep(), ED[k].id));
}
int pd_help_id(uint32_t pid);
int probedb_step(const char *s, const char *arg) {
    int ok = 1;
    if (!strcmp(s, "pdb")) { dump(); return 1; }
    if (!strcmp(s, "pdbopen")) ok = probedb_open();          /* pdbok / pdbcancel: the answer to the question: pdbok[:no] (yes), pdbcancel[:yes] (no) */
    else if (!strcmp(s, "pdbok")) ok = arg && !strcmp(arg, "no") ? probedb_ok_discard() : probedb_ok();
    else if (!strcmp(s, "pdbcancel")) { if (arg && !strcmp(arg, "yes")) ok = probedb_cancel_keep(); else probedb_cancel(); }
    else if (!strcmp(s, "pdbdel")) ok = pdb_delete(); else if (!strcmp(s, "pdbedit")) ok = probeedit_open(); else if (!strcmp(s, "pdbnew")) ok = probeedit_create();
    else if (!strcmp(s, "pdbwarn")) printf("    pdbwarn modified %d rename %d\n", pdb_modified(), probeedit_rename_warn());
    else if (!strcmp(s, "pdbeok")) ok = probeedit_close(1); else if (!strcmp(s, "pdbecancel")) ok = probeedit_close(0);
    else if (!strcmp(s, "pcfg")) printf("    probecfg open %d approach %g safety %g\n", show_probecfg, pcfg_dist(0), pcfg_dist(1));
    else if (!arg) return 0;
    else if (!strcmp(s, "pdhelp")) printf("    pdhelp %s string %d\n", arg, pd_help_id((uint32_t)strtoul(arg, NULL, 16)));
    else if (!strcmp(s, "pdbsel")) pdb_sel = atoi(arg);
    else if (!strcmp(s, "pdbset")) { const char *e = strchr(arg, '='); unsigned id = (unsigned)strtoul(arg, NULL, 16); ok = 0; if (e) for (int k = 0; k < NED; k++) if (ED[k].id == id) ok = pde_set(k, e + 1); }
    else if (!strcmp(s, "pcfgok")) { double a = 0, b = 0; sscanf(arg, "%lf,%lf", &a, &b); probecfg_open(); ok = probecfg_close(1, a, b); }
    else return 0;
    if (!ok) printf("    %s refused: %s\n", s, cam_msg);
    return 1;
}

/* ---- the help pane: CprpInfoViewer's text of (statement type, property), registered by each class (tools/probe_helptab.py) ---- */
static const struct { uint16_t t, p; int16_t s; } HELP[] = {
#include "../probe_help.inc"
};
int pd_help_id(uint32_t pid) {
    uint32_t t = pd_row_type(pd_sel) >> 16; if (pd_sel < 0) return 0;
    for (size_t i = 0; i < sizeof HELP / sizeof *HELP; i++) if (HELP[i].t == t && HELP[i].p == pid) return HELP[i].s;
    return 0;
}
const char *pd_help(uint32_t pid) { int id = pd_help_id(pid); const char *s = id ? prb_res_string(id) : NULL; return s ? s : ""; }
