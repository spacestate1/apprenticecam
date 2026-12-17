/* cui_probe.c - the Probing dialog (mcproberes dialog 101) for a Probe op (opcode 150): Renishaw's program tree
 * (PP_pvwProgViewer pvwProgramViewer, ActiveX control 1001) and property grid (pvwStatementViewer / PP_prpPropCollection
 * prpCollectionViewerCtrl, control 1002) over the op's stored Renishaw program; an edited value is written back into the
 * statement's property token, the op's RENCDS line re-encoded (probe_data.c), the PROBE_DATA record replaced and the op
 * regenerated (cui_dirty.c probe_regen_index). formats/probe.md 15.
 *
 * Sources (local, not in git): mcprobe ~/mastercam-re/work/probe/dump/mcprobe_all.c - RunProbeDialog @180003080 (l.2036),
 * CProbeInterface::ShowProbingDialog @180018cd0 (l.16541: StartTransaction / SetCurrentOperationNum / EndTransaction, the dialog
 * FUN_1800046c0 = CMCProbeDlg, DoModal; OK -> 1), GetOperationComment @1800151f0 (the op comment = the first top-level statement's
 * GetName); mcproberes dialog 101 (work/probe/res/mcproberes_dialogs.tsv: 445 x 277 du, control 1001 at 7,32 240x238, 1002 at
 * 265,32 173x107, 1003 at 266,147 172x97, OK / Cancel / Apply / Help at y 252); property token format / value writers
 * PP_prpPropCollection FUN_18004e810 / FUN_18001ad20 (precision 4; formats/probe.md 3.1.1).
 * The panes (formats/probe_dialog.md): the tree row = "<type name>: <statement name>" (pvwProgViewer CpvwTreeItem FUN_1800888a0);
 * the grid = prpCollectionViewerCtrl: the registered properties in registration order under their categories (PP_prpPropCollection
 * FUN_180007250 / FUN_1800073d0), a category only with a visible child (FUN_18003c050), names without the 19 character macro-report
 * prefix (FUN_1800409e0), a tolerance marked Default / None as "<< ... >>" (FUN_180060340). Editable: PRB-12. Names:
 * PP_resResources_EN strings loaded at run time (prb_names_load), never compiled in (PRB-7). The statement commands: cui_probeedit.c. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "cui_probe_int.h"

int show_probedlg;                       /* the dialog is open */
static uint32_t *pd_known; static int pd_nknown;             /* the statement ids the dialog was opened with (pd_tol_can_shape) */
int pd_op = -1;                          /* F.ops index of the op */
int pd_sel = -1;                         /* selected tree row */
int pd_changed;                          /* a value was edited (OK writes back) */
PrbArchive pd_a; static int pd_have;
PrbOp *pd_o;                             /* the op's program in pd_a */
PdRow *pd_rows; int pd_nrows; static int pd_cap;
static int pd_names = -2;
static int32_t pd_opid;                  /* the op's Mastercam id */
static uint8_t *pd_orig; static size_t pd_norig;   /* the record as opened (pd_changed = differs from it) */

/* the categories closed by the user (prpCollectionViewerCtrl +0x1a0: state by property id, kept while the control lives) */
static uint32_t pd_closed[64]; static int pd_nclosed;

static void rows_add(PrbStatement *s, int depth) {
    if (pd_nrows == pd_cap) { pd_cap = pd_cap ? pd_cap * 2 : 32; pd_rows = realloc(pd_rows, sizeof *pd_rows * (size_t)pd_cap); }
    pd_rows[pd_nrows].s = s; pd_rows[pd_nrows].depth = depth; pd_rows[pd_nrows].sel = 0; pd_nrows++;
    for (int i = 0; i < s->nkids; i++) rows_add(&s->kids[i], depth + 1);
}
PrbLine *pdi_line(void) {
    if (pd_o) for (int l = 0; l < pd_o->nlines; l++) if (pd_o->lines[l].rencds) return &pd_o->lines[l];
    return NULL;
}
static void rows_fill(void) {
    pd_nrows = 0;
    if (pd_o) for (int l = 0; l < pd_o->nlines; l++) if (pd_o->lines[l].rencds)
        for (int t = 0; t < pd_o->lines[l].ntop; t++) rows_add(&pd_o->lines[l].top[t], 0);
}
/* the selection across a rebuild: ids taken before the change by pdi_rows_rebuild's caller would dangle, so it is kept here */
static uint32_t sel_ids[1024]; static int nsel_ids; static uint32_t sel_cur;
static void sel_save(void) {
    nsel_ids = 0; sel_cur = 0;
    for (int r = 0; r < pd_nrows; r++) if (pd_rows[r].sel && nsel_ids < 1024) sel_ids[nsel_ids++] = pd_rows[r].s->id;
    if (pd_sel >= 0 && pd_sel < pd_nrows) sel_cur = pd_rows[pd_sel].s->id;
}
static void sel_restore(void) {
    pd_sel = -1;
    for (int r = 0; r < pd_nrows; r++) {
        for (int k = 0; k < nsel_ids; k++) if (sel_ids[k] == pd_rows[r].s->id) pd_rows[r].sel = 1;
        if (pd_rows[r].sel && (pd_sel < 0 || pd_rows[r].s->id == sel_cur)) pd_sel = r;
    }
}
int pdi_row_of(uint32_t id) { for (int r = 0; r < pd_nrows; r++) if (pd_rows[r].s->id == id) return r; return -1; }
void pdi_rows_rebuild(void) { pdi_marks_stale(); rows_fill(); sel_restore(); }
void pdi_rows_keep(void) { sel_save(); pdi_rows_rebuild(); }       /* the statements are still where the rows point: the selection stays */
void pdi_select_id(uint32_t id) { nsel_ids = 1; sel_ids[0] = sel_cur = id; for (int r = 0; r < pd_nrows; r++) pd_rows[r].sel = 0; sel_restore(); }

static void pd_free(void) {
    if (pd_have) prb_archive_free(&pd_a);
    pd_have = 0; pd_o = NULL; free(pd_rows); pd_rows = NULL; pd_nrows = pd_cap = 0; pd_sel = -1; pd_changed = 0;
    free(pd_orig); pd_orig = NULL; pd_norig = 0; nsel_ids = 0; pde_reset(); pdi_sel_reset();
}
int pdi_load(uint8_t *body, size_t n, char *err, size_t errn) {
    PrbArchive na;
    if (prb_archive_parse(body, n, &na, err, errn)) return -1;
    if (pd_have) prb_archive_free(&pd_a);
    pd_a = na; pd_have = 1; pd_o = NULL;
    for (int k = 0; k < pd_a.nops; k++) if (pd_a.ops[k].op_id == pd_opid) pd_o = &pd_a.ops[k];
    pdi_rows_rebuild();
    return pd_o ? 0 : -1;
}
/* after every change. The step can put a Calibration's children in another order, so the rows are made anew (by id) */
int pdi_load_step(void) {
    char err[200] = "";
    if (!pd_o) return 0;
    sel_save(); int rc = prb_op_renishaw_load2(&pd_a, pd_o, err, sizeof err); pdi_rows_rebuild();
    if (rc) { snprintf(cam_msg, sizeof cam_msg, "%s", err); return -1; }
    return 0;
}

/* RunProbeDialog for op index I (Toolpaths manager edit of a Probe op). 1 = open */
int probedlg_open(int i) {
    if (!loaded || i < 0 || i >= F.nops || F.ops[i].opcode != 150) return 0;
    if (pd_names == -2) pd_names = prb_names_load(NULL);
    pd_free();
    char err[256] = "";
    if (!F.probe_body) { snprintf(cam_msg, sizeof cam_msg, "operation %d: the part has no probe program record", i + 1); return 0; }
    if (prb_archive_parse(F.probe_body, F.probe_n, &pd_a, err, sizeof err)) { snprintf(cam_msg, sizeof cam_msg, "operation %d: probe program: %s", i + 1, err); return 0; }
    pd_have = 1;
    pd_opid = F.ops[i].id;
    for (int k = 0; k < pd_a.nops; k++) if (pd_a.ops[k].op_id == F.ops[i].id) pd_o = &pd_a.ops[k];
    if (!pd_o) { snprintf(cam_msg, sizeof cam_msg, "operation %d: no Renishaw program for it", i + 1); pd_free(); return 0; }
    rows_fill(); pd_orig = prb_archive_build(&pd_a, &pd_norig);
    pd_known = realloc(pd_known, sizeof *pd_known * (size_t)(pd_nrows + 1)); if (!pd_known) abort();
    for (pd_nknown = 0; pd_nknown < pd_nrows; pd_nknown++) pd_known[pd_nknown] = pd_rows[pd_nknown].s->id;
    if (pd_nrows) pd_rows[0].sel = 1;
    pd_op = i; pd_sel = pd_nrows ? 0 : -1; show_probedlg = 1; cam_msg[0] = 0; pd_pick = 0;
    pdi_from_selection();                                   /* OnInitDialog's last call FUN_1800101e0 (mcprobe_all.c l.8474) */
    return 1;
}
void probedlg_cancel(void) { if (show_probedb) probedb_cancel(); int pn = probenew_is(pd_op); probe_tool_choose(NULL); pd_pick = 0; pd_free(); show_probedlg = 0; pd_op = -1; if (pn) probenew_cancel(); }   /* a new op: deleted (cui_probenew.c) */

int pd_row_count(void) { return show_probedlg ? pd_nrows : 0; }
int pd_row_depth(int r) { return r >= 0 && r < pd_nrows ? pd_rows[r].depth : 0; }
/* "%s: %s" type name, GetName (CpvwTreeItem FUN_1800888a0: +0x98 + ": " + +0xa0; FUN_180089bb0 reads them). The name of If / ElseIf / Goto
   = their property 1 (the class's load handler +0x1b8: FUN_18015c390, FUN_1801595f0); Then / Else / a reference without one: "" */
const char *pd_stmt_name(const PrbStatement *s) {
    if (s->type == 0x13000000 || s->type == 0x13030000 || s->type == 0x13070000)
        for (int i = 0; i < s->nprops; i++) if (s->props[i].id == 1) return s->props[i].str ? s->props[i].str : "";
    return s->name ? s->name : "";
}
/* FUN_1800409e0: the property / type name without the 19 character "[...]" report marker, a "|" ends it */
static void strip_name(const char *nm, char *t, size_t n) {
    if (nm[0] == '[' && strlen(nm) >= 19 && nm[18] == ']') nm += 19;
    const char *bar = strchr(nm, '|'); size_t l = bar ? (size_t)(bar - nm) : strlen(nm);
    while (bar && l && nm[l - 1] == ' ') l--;
    snprintf(t, n, "%.*s", (int)l, nm);
}
void pd_row_text(int r, char *t, size_t n) {
    if (r < 0 || r >= pd_nrows) { if (n) t[0] = 0; return; }
    const PrbStatement *s = pd_rows[r].s; char ty[200];
    const char *k = prb_res_string(pde_type_res(s->type));
    if (k) strip_name(k, ty, sizeof ty); else snprintf(ty, sizeof ty, "%s", prb_type_key(s->type) ? prb_type_key(s->type) : "?");   /* no local strings */
    snprintf(t, n, "%s: %s", ty, pd_stmt_name(s));
}
uint32_t pd_row_type(int r) { return r >= 0 && r < pd_nrows ? pd_rows[r].s->type : 0; }
uint32_t pd_row_id(int r) { return r >= 0 && r < pd_nrows ? pd_rows[r].s->id : 0; }
void pd_row_name(int r, char *prefix, size_t np, char *name, size_t nn) {        /* the two parts of pd_row_text (the rename editor keeps the first) */
    char t[400]; pd_row_text(r, t, sizeof t); const char *nm = r >= 0 && r < pd_nrows ? pd_stmt_name(pd_rows[r].s) : "";
    snprintf(name, nn, "%s", nm); snprintf(prefix, np, "%.*s", (int)(strlen(t) - strlen(nm)), t);
}
int pd_row_selected(int r) { return r >= 0 && r < pd_nrows && pd_rows[r].sel; }
int pd_sel_count(void) { int n = 0; for (int r = 0; r < pd_nrows; r++) n += pd_rows[r].sel; return n; }
void pd_select(int r) { if (r >= 0 && r < pd_nrows) { for (int k = 0; k < pd_nrows; k++) pd_rows[k].sel = k == r; pd_sel = r; } }
void pd_select_add(int r, int on) {
    if (r < 0 || r >= pd_nrows) return;
    pd_rows[r].sel = on;
    if (on) pd_sel = r;
    else if (pd_sel == r) { pd_sel = -1; for (int k = 0; k < pd_nrows; k++) if (pd_rows[k].sel) pd_sel = k; }
}

/* icon of a statement in Renishaw's program image list (PP_resResources_EN bitmap 104): GetStatementIconIndex, PP_prgProgram FUN_18003d760.
   The custom macro's own icon (+0x274) is not read */
int pd_icon(uint32_t type) {
    static const struct { uint32_t t; int i; } m[] = {
        { 0x1001, 1 }, { 0x1002, 2 }, { 0x1003, 3 }, { 0x1004, 4 }, { 0x1005, 5 }, { 0x1006, 6 }, { 0x1007, 7 }, { 0x1009, 7 }, { 0x100a, 7 }, { 0x1008, 8 },
        { 0x100b, 9 }, { 0x1101, 10 }, { 0x1102, 11 }, { 0x1103, 12 }, { 0x1104, 13 }, { 0x1201, 16 }, { 0x1205, 17 }, { 0x1206, 18 }, { 0x1203, 19 },
        { 0x120b, 20 }, { 0x1400, 21 }, { 0x1406, 21 }, { 0x1401, 22 }, { 0x1207, 25 }, { 0x120d, 25 }, { 0x1300, 26 }, { 0x1301, 26 }, { 0x1303, 27 },
        { 0x1302, 28 }, { 0x1307, 29 }, { 0x1308, 30 }, { 0x1209, 31 }, { 0x1208, 32 }, { 0x1603, 34 }, { 0x1601, 35 }, { 0x1602, 36 }, { 0x120c, 37 },
        { 0x1604, 38 }, { 0x1405, 39 }, { 0x120e, 42 }, { 0x1212, 42 }, { 0x120f, 43 }, { 0x1210, 44 }, { 0x1605, 45 }, { 0x1211, 46 } };
    for (size_t k = 0; k < sizeof m / sizeof *m; k++) if (m[k].t == type >> 16) return m[k].i;
    return 0;
}

/* ---- the grid (prpCollectionViewerCtrl): rows of the selected statements ---- */
typedef struct { uint32_t id, parent; int cat, depth, closed; } GRow;
static GRow *gr; static int ngr, cgr;
static PrbProp *prop_of(PrbStatement *s, uint32_t id) { for (int i = 0; i < s->nprops; i++) if (s->props[i].id == id) return &s->props[i]; return NULL; }
static PrbStatement *cur(void) { return pd_sel >= 0 && pd_sel < pd_nrows ? pd_rows[pd_sel].s : NULL; }
static int is_closed(uint32_t id) { for (int i = 0; i < pd_nclosed; i++) if (pd_closed[i] == id) return 1; return 0; }
/* FUN_180005300: visible = in every selected statement's collection */
static int all_visible(uint32_t id) {
    int n = 0;
    for (int r = 0; r < pd_nrows; r++) if (pd_rows[r].sel) { PrbProp *p = prop_of(pd_rows[r].s, id); n++; if (!p || !(p->bits & 1)) return 0; }
    return n > 0;
}
/* the category properties are not stored in the op text (Renishaw saves no token of them): visible as registered = the last argument of
   the AddCategory call FUN_18003eed0 in each class's registration. 0 for these; 0x1400's three ones take DAT_180433ea0 (0 in the runs of
   tools/probe_wine), every other category 0xffffffff */
static int cat_hidden(uint32_t stype, uint32_t id) {
    static const struct { uint16_t t, id; } h[] = { { 0x1008, 0xae }, { 0x1403, 0xa1 }, { 0x1201, 0xaa }, { 0x1203, 0xbd }, { 0x1400, 0xb9 }, { 0x1400, 0xb6 }, { 0x1400, 0xb7 } };
    for (size_t i = 0; i < sizeof h / sizeof *h; i++) if (h[i].t == stype >> 16 && h[i].id == id) return 1;
    return 0;
}
static int grid_add(uint32_t type, uint32_t parent, int depth) {
    int shown = 0; uint32_t id, pa; int dt;
    for (int k = 0; prb_prop_reg_item(type, k, &id, &pa, NULL, &dt); k++) {
        if (pa != parent || id == parent) continue;
        int cat = dt == PRB_DT_CATEGORY;
        if (cat ? cat_hidden(type, id) : !all_visible(id)) continue;
        if (ngr == cgr) { cgr = cgr ? cgr * 2 : 64; gr = realloc(gr, sizeof *gr * (size_t)cgr); if (!gr) abort(); }
        int at = ngr++; gr[at] = (GRow){ id, pa, cat, depth, cat && is_closed(id) };
        int below = grid_add(type, id, depth + 1);
        if (cat && !below) { ngr = at; continue; }              /* FUN_18003c050: no visible child */
        if (cat && gr[at].closed) ngr = at + 1;
        shown++;
    }
    return shown;
}
static void grid_build(void) {
    ngr = 0; PrbStatement *f = NULL;
    for (int r = 0; r < pd_nrows && !f; r++) if (pd_rows[r].sel) f = pd_rows[r].s;      /* the first collection's tree (FUN_180007250) */
    if (f) grid_add(f->type, 0xfffffffeu, 0);
}
static PrbProp *vis(int k, const PrbStatement **sp) {
    PrbStatement *s = cur();
    if (!s || k < 0 || k >= ngr || gr[k].cat) return NULL;
    if (sp) *sp = s;
    return prop_of(s, gr[k].id);
}
int pd_prop_count(void) { grid_build(); return ngr; }
uint32_t pd_prop_id(int k) { return k >= 0 && k < ngr ? gr[k].id : 0; }
int pd_prop_is_cat(int k) { return k >= 0 && k < ngr && gr[k].cat; }
int pd_prop_depth(int k) { return k >= 0 && k < ngr ? gr[k].depth : 0; }
int pd_prop_closed(int k) { return k >= 0 && k < ngr && gr[k].closed; }
void pd_cat_toggle(uint32_t id) {
    for (int i = 0; i < pd_nclosed; i++) if (pd_closed[i] == id) { pd_closed[i] = pd_closed[--pd_nclosed]; return; }
    if (pd_nclosed < 64) pd_closed[pd_nclosed++] = id;
}
/* a category's visible properties: 1 one is in error, 3 one has a warning, 0 none */
int pd_cat_mark(int k) {
    PrbStatement *s = cur(); if (!s || k < 0 || k >= ngr || !gr[k].cat) return 0;
    uint32_t id, pa; int dt, w = 0; char t[8];
    for (int i = 0; prb_prop_reg_item(s->type, i, &id, &pa, NULL, &dt); i++) {
        uint32_t up = pa; int hop = 0;
        while (up != gr[k].id && up != 0xfffffffeu && hop++ < 8) { uint32_t d, q; int j = 0, f = 0; for (; prb_prop_reg_item(s->type, j, &d, &q, NULL, NULL); j++) if (d == up) { f = 1; break; } if (!f) break; up = q; }
        if (up != gr[k].id || dt == PRB_DT_CATEGORY || !all_visible(id)) continue;
        int m = pd_prop_mark(id, t, sizeof t); if (m == 1) return 1; if (m) w = 3;
    }
    return w;
}
/* the in-place editor's condition: a stored value Renishaw's own edit would accept (prb_prop_editable) in every selected statement */
int pd_prop_editable(int k) {
    if (k < 0 || k >= ngr || gr[k].cat) return 0;
    for (int r = 0; r < pd_nrows; r++) if (pd_rows[r].sel && !prb_prop_editable(prop_of(pd_rows[r].s, gr[k].id))) return 0;
    return 1;
}
int pd_prop_readonly(int k) { PrbProp *p = vis(k, NULL); return p && (p->bits & 2); }
/* the "..." button: edit flags bit 2 (FUN_180057580: +0x2a0), saved in the token (SetEditFlags 3: mcprobe FUN_180011660) */
int pd_prop_extended(int k) { PrbProp *p = vis(k, NULL); return p && !(p->bits & 2) && (p->bits & 4) && (p->edit & 2); }
int pd_prop_is_enum(int k) { PrbProp *p = vis(k, NULL); return p && p->type == PRB_DT_ENUM; }
int pd_prop_type(int k) { PrbProp *p = vis(k, NULL); return p ? p->type : 0; }
static void reg_name(uint32_t type, uint32_t id, char *t, size_t n);
void pdi_prop_name(uint32_t type, uint32_t id, char *t, size_t n) { reg_name(type, id, t, n); }
static void reg_name(uint32_t type, uint32_t id, char *t, size_t n) {
    const char *nm = prb_prop_name(type, id);
    if (nm) strip_name(nm, t, n); else snprintf(t, n, "0x%x", id);          /* no local string table: the id */
}
void pd_prop_name(int k, char *t, size_t n) {
    PrbStatement *s = cur(); if (n) t[0] = 0;
    if (s && k >= 0 && k < ngr) reg_name(s->type, gr[k].id, t, n);
}
/* "<< %s >>" of a tolerance marked None / Default (FUN_180060340: +0x925 None FUN_18005d2c0 string 32008; +0x924 Default FUN_18005d0d0:
   32009 for kind 3, 32001 for kind 4 of GD&T type 1 (true position), else 32007). 0 = shown by its values */
static int tol_marked(const PrbProp *p) {
    if (!p->tol) return 0;
    if (p->tol->hdr & 0x200) return 32008;
    if (!(p->tol->hdr & 0x100)) return 0;
    return p->tol->kind == 3 ? 32009 : p->tol->kind == 4 && p->tol->nelem > 0 && p->tol->elem[0].gdt_type == 1 ? 32001 : 32007;
}
/* the value as text: numbers as stored (FUN_18001ad20's text), an ENUM's item name (AddEnumItem table), a position x, y, z */
static void value_text(const PrbStatement *s, const PrbProp *p, char *t, size_t n) {
    if (!p) { if (n) t[0] = 0; return; }
    if (p->type == PRB_DT_TOLERANCE && p->tol) {
        int id = tol_marked(p); const char *nm = id ? prb_res_string(id) : NULL;
        if (id) { if (nm) snprintf(t, n, "<< %s >>", nm); else snprintf(t, n, "<< %d >>", id); return; }
        size_t o = 0; t[0] = 0;       /* upper over lower per element (the linear viewer FUN_18002e650: the upper half of the row = upper) */
        for (int e = 0; e < p->tol->nelem; e++) {
            const PrbTolElem *x = &p->tol->elem[e]; char a[64], b[64];
            if (x->gdt) prb_number(a, sizeof a, x->value, 4); else { prb_number(a, sizeof a, x->upper, 4); prb_number(b, sizeof b, x->lower, 4); }
            o += (size_t)snprintf(t + o, o < n ? n - o : 0, "%s%s", o ? "\n" : "", a); if (o >= n) return;
            if (!x->gdt) { o += (size_t)snprintf(t + o, n - o, "\n%s", b); if (o >= n) return; }
        }
        return;
    }
    if (p->type == PRB_DT_ENUM) {
        int32_t nid = prb_enum_name_id(s->type, p->id, (int32_t)p->ival); const char *nm = nid >= 0 ? prb_res_string(nid) : NULL;
        if (nm) snprintf(t, n, "%s", nm); else snprintf(t, n, "%lld", (long long)p->ival);
        return;
    }
    if (p->type == PRB_DT_POSITION || p->type == PRB_DT_VECTOR) {
        char a[3][64]; for (int q = 0; q < 3; q++) prb_number(a[q], sizeof a[q], p->v[q], 4);
        snprintf(t, n, "%s, %s, %s", a[0], a[1], a[2]); return;
    }
    if (p->str) { snprintf(t, n, "%s", p->str); return; }
    snprintf(t, n, "%s", p->raw ? p->raw : "");
}
/* several statements selected: blank when their values differ (prpPropItem's merge) */
void pd_prop_value(int k, char *t, size_t n) {
    if (n) t[0] = 0;
    if (k < 0 || k >= ngr || gr[k].cat) return;
    int first = 1; char v[700];
    for (int r = 0; r < pd_nrows; r++) if (pd_rows[r].sel) {
        value_text(pd_rows[r].s, prop_of(pd_rows[r].s, gr[k].id), v, sizeof v);
        if (first) { snprintf(t, n, "%s", v); first = 0; } else if (strcmp(t, v)) { t[0] = 0; return; }
    }
}
/* the enum items of grid row K (value, name) */
int pd_enum_count(int k) { const PrbStatement *s = NULL; PrbProp *p = vis(k, &s); return p && p->type == PRB_DT_ENUM ? prb_enum_count(s->type, p->id) : 0; }
void pd_enum_item(int k, int e, int *value, char *t, size_t n) {
    const PrbStatement *s = NULL; PrbProp *p = vis(k, &s); int32_t v = 0, nid = -1;
    if (n) t[0] = 0;
    if (!p || !prb_enum_item(s->type, p->id, e, &v, &nid)) return;
    *value = v; const char *nm = nid >= 0 ? prb_res_string(nid) : NULL;
    if (nm) snprintf(t, n, "%s", nm); else snprintf(t, n, "%d", v);
}

/* the tolerance editor's fields of grid row K (probe_data.c prb_tol_set; formats/probe.md 16.1): an editable TOLERANCE row gets one
   child row per element field CprpPropTolerance's viewers edit - linear (prpLinearTolViewer, ShowNominal off): upper (box 0x322),
   lower (0x323); GD&T (prpGDTViewer): the value. SPEC = "E:upper" / "E:lower" / "E:value" (pd_set_prop gets SPEC "=" the typed
   text); LABEL = ours (the viewers' own captions and layout: NOT DECODED); VALUE "%g"; *ED = the element's nEditFlags allow it */
int pd_tol_fields(int k) {
    PrbProp *p = vis(k, NULL);
    if (!p || p->type != PRB_DT_TOLERANCE || !p->tol || !prb_prop_editable(p)) return 0;
    int n = 0; for (int e = 0; e < p->tol->nelem; e++) n += p->tol->elem[e].gdt ? 1 : 2;
    return n;
}
void pd_tol_field(int k, int j, char *spec, size_t ns, char *label, size_t nl, char *val, size_t nv, int *ed) {
    PrbProp *p = vis(k, NULL); *ed = 0; if (ns) spec[0] = 0; if (nl) label[0] = 0; if (nv) val[0] = 0;
    if (!p || p->type != PRB_DT_TOLERANCE || !p->tol) return;
    static const char *xyz[3] = { "X", "Y", "Z" };
    for (int e = 0; e < p->tol->nelem; e++) {
        const PrbTolElem *x = &p->tol->elem[e]; int nf = x->gdt ? 1 : 2;
        if (j >= nf) { j -= nf; continue; }
        const char *f = x->gdt ? "value" : j == 0 ? "upper" : "lower";
        double v = x->gdt ? x->value : j == 0 ? x->upper : x->lower;
        uint32_t need = x->gdt ? 4u : j == 0 ? 2u : 4u;
        snprintf(spec, ns, "%d:%s", e + 1, f);
        if (p->tol->nelem == 3) snprintf(label, nl, "%s %s", xyz[e], f); else snprintf(label, nl, "%s", f);
        snprintf(val, nv, "%g", v); *ed = (x->edit & need) != 0;
        return;
    }
}

/* the "..." menu of a tolerance row (PP_pvwProgViewer FUN_1800766f0; items FUN_180074940 linear / angular, FUN_180074a90 for kind 3 and a
   GD&T true position): 0 custom, 1 default, 2 none = the ticked item; -1 not a tolerance */
int pd_tol_state(int k) { PrbProp *p = vis(k, NULL); return !p || p->type != PRB_DT_TOLERANCE || !p->tol ? -1 : p->tol->hdr & 0x200 ? 2 : p->tol->hdr & 0x100 ? 1 : 0; }
static int tol_shape_of(const PrbProp *p) { return !p || !p->tol ? 0 : p->tol->kind == 3 ? 1 : p->tol->kind == 4 && p->tol->nelem > 0 && p->tol->elem[0].gdt_type == 1 ? 2 : 0; }
int pd_tol_shape(int k) { return tol_shape_of(vis(k, NULL)); }   /* 0 one shape, 1 rectangular, 2 true position */
/* the other shape (FUN_180078700: true position -> rectangular, FUN_18007b920: back): the kind, the edit flags and the values (a diameter d ->
   +d / -d on each axis; back: the smaller of X's upper and |lower|, 4 decimals mm / 5 inch) are set; every other field is what the property's
   SprpTolerance holds for that shape, and the reader of the stored text leaves those at 0 (PP_prpPropCollection FUN_18003f6d0), bActive too.
   A statement made in this session holds its class's registered values there instead: NOT DECODED, refused (pd_tol_can_shape). From the code, not seen running */
int pd_tol_can_shape(void) {
    for (int r = 0; r < pd_nrows; r++) if (pd_rows[r].sel) { int k = 0; while (k < pd_nknown && pd_known[k] != pd_rows[r].s->id) k++; if (k == pd_nknown) return 0; }
    return 1;
}
static void tol_shape(const PrbTolerance *f, int shape, int unit, PrbTolerance *t) {
    memset(t, 0, sizeof *t); const PrbTolElem *x = &f->elem[0];
    if (shape == 1) { t->kind = 3; t->nelem = 3; for (int e = 0; e < 3; e++) { t->elem[e].edit = x->edit & 4 ? 7 : 0; t->elem[e].upper = x->value; t->elem[e].lower = -x->value; } }
    else {
        char a[64], b[64]; int p = unit == PRB_UNITMODE_METRIC ? 4 : 5; prb_number(a, sizeof a, x->upper, p); prb_number(b, sizeof b, fabs(x->lower), p);
        t->kind = 4; t->nelem = 1; t->elem[0].gdt = 1; t->elem[0].gdt_type = 1; t->elem[0].edit = x->edit & 1 ? 4 : 0; t->elem[0].value = strtod(a, NULL) < strtod(b, NULL) ? x->upper : fabs(x->lower); }
    t->hdr = (uint32_t)t->kind;
}
/* None (command 10104, FUN_180077f80): bMarkAsNone on, bMarkAsDefault off; Default (10101 FUN_180078340; 10106 / 10105): the other way; Custom
   (10107 FUN_180078b80; 10102 / 10103): both off. The values stay. SHAPE 1 rectangular (10106 FUN_1800787a0, 10102 FUN_18007b570), 2 true
   position (10105 FUN_18007ba30, 10103 FUN_18007c400), 0 the one it has. The first selected statement's tolerance, changed, goes to every
   selected one; undo group string 3106 */
int pd_tol_mark(uint32_t pid, int st, int shape) {
    PrbTolerance t; char *raw = NULL; int n = 0;
    for (int r = 0; r < pd_nrows; r++) if (pd_rows[r].sel) {
        PrbProp *p = prop_of(pd_rows[r].s, pid); if (!p || p->type != PRB_DT_TOLERANCE || !p->tol || (p->bits & 2)) { if (raw) pde_undo_drop(); free(raw); snprintf(cam_msg, sizeof cam_msg, "property 0x%x: no tolerance to change", pid); return 0; }
        if (!raw) {
            int now = tol_shape_of(p); PrbTolerance w = *p->tol;
            if (shape && shape != now) {
                if (!now || !pd_tol_can_shape()) { snprintf(cam_msg, sizeof cam_msg, "property 0x%x: the change of shape is NOT DECODED here", pid); return 0; }
                tol_shape(p->tol, shape, (int)pd_rows[r].s->unit_mode, &w); }
            w.hdr = (w.hdr & ~0x300u) | (st == 2 ? 0x200u : st == 1 ? 0x100u : 0); raw = prb_tolerance_build(&w); pde_undo_mark(3106); }
        if (prb_tolerance_parse(raw, &t)) continue;
        prb_tolerance_free(p->tol); *p->tol = t; free(p->raw); p->raw = strdup(raw); n++;
    }
    free(raw); if (!n) return 0;
    pde_undo_done(); cam_msg[0] = 0; pdi_load_step(); return 1;
}

/* a new value for property PID of the selected statements (text as typed: a number, an enum value, "x,y,z" / "x;y;z") -> the token's
   value as PP_prpPropCollection writes it (probe_data.c prb_prop_set); one undo group "Property edit" (string 3110). 1 ok */
int pd_set_prop(uint32_t pid, const char *text) {
    PrbStatement *c = cur(); if (!c) return 0;
    if (!prop_of(c, pid)) { snprintf(cam_msg, sizeof cam_msg, "property 0x%x is not in this statement", pid); return 0; }
    char err[200]; int bad = 0;
    pde_undo_mark(3110);
    for (int r = 0; r < pd_nrows && !bad; r++) if (pd_rows[r].sel) {
        PrbProp *p = prop_of(pd_rows[r].s, pid);
        if (!p || prb_prop_set_unit(p, pd_rows[r].s->type, (int)pd_rows[r].s->unit_mode, text, err, sizeof err)) { if (!p) snprintf(err, sizeof err, "property 0x%x is not in this statement", pid); bad = 1; }
    }
    if (bad) { pde_undo_drop(); snprintf(cam_msg, sizeof cam_msg, "%s", err); return 0; }
    pde_undo_done(); cam_msg[0] = 0;
    /* Renishaw's load step (handlers + visibility rules, formats/probe.md 15.6): the values / shown properties Renishaw has after
       reading the edited text - the grid shows only the visible ones */
    pdi_load_step();
    return 1;
}

/* OK (RunProbeDialog's iVar16 == 1 path): the op's program written back (the PROBE_DATA record body rebuilt), the op comment =
   GetOperationComment (the first top-level statement's name), the op regenerated (Mastercam: edit_operation -> bnci_regenerate) */
int probedlg_ok(void) {
    if (!show_probedlg) return 0;
    int i = pd_op, ok = 1;
    if ((pd_changed || probe_tool_waits(i) || probenew_is(i)) && i >= 0 && i < F.nops) {
        size_t n; uint8_t *b = prb_archive_build(&pd_a, &n);
        free(F.probe_body); F.probe_body = b; F.probe_n = (uint32_t)n; F.probe_edited = 1;
        const char *nm = pd_nrows ? pd_stmt_name(pd_rows[0].s) : "";
        if (nm[0] && strcmp(F.ops[i].comment, nm)) { snprintf(F.ops[i].comment, sizeof F.ops[i].comment, "%s", nm); F.ops[i].cmt_edited = 1; }
        char err[300] = "";
        F.ops[i].regen = 1;
        if (!probe_tool_follow(i, err, sizeof err) || !probe_regen_index(i, err, sizeof err)) { snprintf(cam_msg, sizeof cam_msg, "operation %d: %s", i + 1, err); ok = 0; }
        doc_dirty = 1; scene_reupload();
    }
    probe_tool_choose(NULL); pd_free(); show_probedlg = 0; pd_op = -1;
    probe_made_sync(i);
    return probenew_ok(i, ok);                           /* a new op: deleted when its regeneration failed (cui_probenew.c) */
}

/* the dialog as text (steps / tests): rows (the stored statement names: the part's data), then the selected statement's grid by
   property id / parent id / data type / stored value - no Renishaw strings (PRB-7: test outputs carry none) */
void probedlg_dump(void) {
    if (!show_probedlg) { printf("    probedlg closed\n"); return; }
    printf("    probedlg op %d rows %d sel %d\n", pd_op + 1, pd_nrows, pd_sel);
    for (int r = 0; r < pd_nrows; r++) {
        const PrbStatement *s = pd_rows[r].s;
        printf("    pdrow %d %*s%08X %u %s\n", r, 2 * pd_rows[r].depth, "", s->type, s->id, s->name ? s->name : ""); }
    const PrbStatement *s = cur();
    for (int k = 0; s && k < s->nprops; k++) {      /* the stored tokens shown (bit 1), in stored order */
        const PrbProp *p = &s->props[k]; if (!(p->bits & 1)) continue;
        printf("    pdprop %x parent %x %s = %s%s\n", p->id, p->parent, prb_dtype_name(p->type), p->raw ? p->raw : "", prb_prop_editable(p) ? "" : " (read-only)");
    }
}
/* the panes as drawn (step pdgrid): the tree rows' type / icon / selection / name, the grid rows in their order with category, depth and flags;
   ids only for Renishaw's own names (PRB-7) */
void pd_grid_dump(void) {
    if (!show_probedlg) { printf("    probedlg closed\n"); return; }
    for (int r = 0; r < pd_nrows; r++) {
        const PrbStatement *s = pd_rows[r].s;
        printf("    pdtree %d %*s%c type-name %d icon %d \"%s\"\n", r, 2 * pd_rows[r].depth, "", pd_rows[r].sel ? '*' : '-', pde_type_res(s->type), pd_icon(s->type), pd_stmt_name(s)); }
    int np = pd_prop_count(); PrbStatement *s = cur(); char tip[8];
    for (int k = 0; k < np; k++) {
        if (gr[k].cat) { printf("    pdcat %x depth %d%s%s\n", gr[k].id, gr[k].depth, gr[k].closed ? " closed" : "", gr[k].closed && pd_cat_mark(k) == 1 ? " ERROR" : ""); continue; }
        PrbProp *p = prop_of(s, gr[k].id); char v[700]; int m = p->type == PRB_DT_TOLERANCE ? tol_marked(p) : 0;
        if (m) snprintf(v, sizeof v, "<< string %d >>", m); else if (p->type == PRB_DT_ENUM) snprintf(v, sizeof v, "item %lld", (long long)p->ival); else pd_prop_value(k, v, sizeof v);
        for (char *c = v; *c; c++) if (*c == '\n') *c = '/';
        printf("    pdcell %x depth %d %s = %s%s%s%s%s\n", gr[k].id, gr[k].depth, prb_dtype_name(p->type), v, pd_prop_editable(k) ? " edit" : "", pd_prop_readonly(k) ? " ro" : "", pd_prop_extended(k) ? " ..." : "", (m = pd_prop_mark(gr[k].id, tip, sizeof tip)) == 1 ? " ERROR" : m ? " WARNING" : "");
    }
}
int pd_orig_differs(void) {
    size_t n; uint8_t *b = prb_archive_build(&pd_a, &n); int d = n != pd_norig || memcmp(b, pd_orig, n); free(b); return d;
}
const char *pd_string(int id) { return prb_res_string(id); }
