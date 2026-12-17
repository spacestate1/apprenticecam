/* cui_probesel.c - the Probing dialog's lists of other statements, the Condition Builder, the statement dialog and the error / warning marks,
 * over probe_expr.c (the rules of PP_prgProgram / PP_prsParser). formats/probe_dialog.md 5.2 - 5.6.
 *
 * Sources (decompiled C, local): PP_pvwProgViewer_all.c - the "..." dispatch FUN_18007e440 (l.889-1250: edit flags 0x400 -> the property
 * selector under the row FUN_180077b00 / 180074d70, If / ElseIf property 1 -> CpvwDlgMgr::ShowDialog), the selector's tree FUN_18006f4a0, its
 * names FUN_18006bc80, the choice set in every selected statement FUN_180075950 (undo group string 3110; the nominal flag is not used there);
 * CpvwIfConditionBuilder: FUN_18002e0b0 (start), 18002d240 / 18002d300 (a choice), 18002cf10 (the checks of OK), 18002dc60 (the text);
 * CpvwDlgMgr::ShowDialog FUN_18002b7a0, the program viewer's Show Statement Dialog FUN_180049a00, its enable rule 0x1800630c0 / 180058060 and
 * HasDialog = vtable slot +0x168 of each statement class in PP_prgProgram.dll; marks FUN_180089bb0, 180089790, 180089890 (tree), 180056a60 (grid),
 * 18003c0b0 (categories). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "cui_probe_int.h"
#include "../probe_expr.h"

static PrbStatement *cur(void) { return pd_sel >= 0 && pd_sel < pd_nrows ? pd_rows[pd_sel].s : NULL; }
static PrbStatement *by_id(uint32_t id) { int r = pdi_row_of(id); return r >= 0 ? pd_rows[r].s : NULL; }
static PrbProp *sp(PrbStatement *s, uint32_t id) { for (int i = 0; s && i < s->nprops; i++) if (s->props[i].id == id) return &s->props[i]; return NULL; }
static int prog(PrbProg *p) {
    PrbLine *l = pdi_line(); if (!l || !pd_o) return 0;
    p->a = &pd_a; p->op_id = pd_o->op_id; p->top = l->top; p->ntop = l->ntop; return 1;
}

/* ---- the lists (the property selector) ---- */
int pd_sel_kind(uint32_t pid) {          /* 1 the list under the row, 2 the Condition Builder, 0 neither */
    const PrbStatement *s = cur(); uint32_t t = s ? s->type : 0;
    if ((t == 0x13000000 || t == 0x13030000) && pid == 1) return 2;
    return (t == 0x12030000 && (pid == 2 || pid == 5)) || (t == 0x13070000 && pid == 1);
}
typedef struct { PdSelRow r; int sel; } Row;         /* SEL: index in lst, -1 = the statement's own line only */
static PrbSel *lst; static int nlst; static Row *rw; static int nrw;
static void list_free(void) { free(lst); lst = NULL; nlst = 0; free(rw); rw = NULL; nrw = 0; }
static void nominal(const PrbSel *e, PdSelRow *r) { r->has_nominal = e->has_nominal; r->nominal[0] = 0; if (e->has_nominal) prb_sel_nominal(e, r->nominal, sizeof r->nominal); }
/* the tree: a line per statement, below it its properties (display name, ".X" for a component). Number of lines; 0 = nothing to choose */
int pd_sel_fill(uint32_t stmt, uint32_t pid) {
    PrbProg p; list_free(); if (!prog(&p)) return 0;
    nlst = prb_selection(&p, stmt, pid, &lst); if (nlst < 0) nlst = 0;
    rw = calloc((size_t)nlst * 2 + 1, sizeof *rw); if (!rw) abort();
    for (int i = 0, at = -1; i < nlst; i++) {
        const PrbSel *e = &lst[i];
        if (at < 0 || lst[rw[at].r.stmt_first].stmt_id != e->stmt_id) {
            at = nrw++; rw[at].sel = -1; rw[at].r.stmt_first = i; rw[at].r.type = e->st->type; snprintf(rw[at].r.name, sizeof rw[at].r.name, "%s", pd_stmt_name(e->st)); }
        if (e->prop == PRB_WHOLE) { rw[at].sel = i; rw[at].r.leaf = 1; nominal(e, &rw[at].r); continue; }
        Row *r = &rw[nrw++]; r->sel = i; r->r.leaf = 1; r->r.depth = 1; r->r.stmt_first = i; r->r.type = e->st->type; r->r.prop = e->prop;
        char nm[200]; pdi_prop_name(e->st->type, e->prop, nm, sizeof nm);
        static const char *c[4] = { "", ".X", ".Y", ".Z" }; snprintf(r->r.name, sizeof r->r.name, "%.200s%s", nm, e->comp >= 0 && e->comp < 4 ? c[e->comp] : ""); nominal(e, &r->r);
    }
    return nrw;
}
int pd_sel_rows(void) { return nrw; }
const PdSelRow *pd_sel_row(int i) { return i >= 0 && i < nrw ? &rw[i].r : NULL; }
const char *pd_sel_rowtext(int i, char *b, size_t n) { if (n) b[0] = 0; if (i >= 0 && i < nrw && rw[i].sel >= 0) prb_sel_text(&lst[rw[i].sel], b, n); return b; }
/* a line chosen under the grid's row: its text in property PID of every selected statement */
int pd_sel_choose(uint32_t pid, int i) {
    char t[600]; int n = 0, same = 1; cam_msg[0] = 0;
    if (pd_sel_kind(pid) != 1 || !pd_sel_rowtext(i, t, sizeof t)[0]) { snprintf(cam_msg, sizeof cam_msg, "nothing to select there"); return 0; }
    for (int r = 0; r < pd_nrows; r++) if (pd_rows[r].sel) { PrbProp *p = sp(pd_rows[r].s, pid); if (p && strcmp(p->str ? p->str : "", t)) same = 0; }
    if (same) return 1;
    pde_undo_mark(3110);
    for (int r = 0; r < pd_nrows; r++) if (pd_rows[r].sel) { PrbProp *p = sp(pd_rows[r].s, pid); if (p) { prb_prop_set_string(p, t); n++; } }
    if (!n || pdi_load_step()) { pde_undo_drop(); return 0; }
    pdi_rows_keep(); pde_undo_done(); return 1;
}

/* ---- the Condition Builder ---- */
int show_pdcond; static uint32_t cond_id; static char cond_txt[3][600]; static int cond_op;      /* 0 left, 1 right, 2 the whole text as opened */
/* the combo box: FUN_18002e0b0 adds them in this order (dialog 3019's combo 3507 does not sort) */
static const struct { int op, str; } OPS[6] = { { 3, 3013 }, { 4, 3012 }, { 5, 3009 }, { 2, 3010 }, { 1, 3011 }, { 6, 3014 } };
int pd_cond_op_item(int i, int *str) { if (i < 0 || i >= 6) return 0; *str = OPS[i].str; return OPS[i].op; }
const char *pd_cond_part(int right) { return cond_txt[right ? 1 : 0]; }
int pd_cond_opcode(void) { return cond_op; }
uint32_t pd_cond_stmt(void) { return cond_id; }
static int cond_open(PrbStatement *s) {
    PrbProp *p = sp(s, 1); if (!p) return 0;
    cond_id = s->id; snprintf(cond_txt[2], sizeof cond_txt[2], "%s", p->str ? p->str : "");
    cond_op = prb_cond_split(cond_txt[2], cond_txt[0], sizeof cond_txt[0], cond_txt[1], sizeof cond_txt[1]);
    pd_sel_fill(cond_id, 1); show_pdcond = 1; cam_msg[0] = 0; return 1;
}
static void trim(char *o, size_t n, const char *t) { while (*t == ' ' || (*t >= 9 && *t <= 13)) t++; size_t l = strlen(t); while (l && (t[l - 1] == ' ' || (t[l - 1] >= 9 && t[l - 1] <= 13))) l--; snprintf(o, n, "%.*s", (int)l, t); }
/* OK. 0 = taken; else the field to go to (1 left, 2 the operator, 3 right) with the box's title and text (string ids): 3117 without, 3118 with a list */
int pd_cond_ok(const char *left, int op, const char *right, int *title, int *text) {
    char l[600], r[600], t[1300]; if (!show_pdcond) return 0;
    trim(l, sizeof l, left); trim(r, sizeof r, right); *text = nrw ? 3118 : 3117;
    if (!l[0]) { *title = 3115; return 1; }
    if (!prb_cond_op(op)) { *title = 3119; *text = 3120; return 2; }
    if (!r[0]) { *title = 3116; return 3; }
    snprintf(t, sizeof t, "%s %s %s", l, prb_cond_op(op), r);
    PrbProp *p = sp(by_id(cond_id), 1); show_pdcond = 0; cam_msg[0] = 0;
    if (!p || !strcmp(t, p->str ? p->str : "")) return 0;
    pde_undo_mark(3138); prb_prop_set_string(sp(by_id(cond_id), 1), t);
    if (pdi_load_step()) { char m[sizeof cam_msg]; snprintf(m, sizeof m, "%s", cam_msg); pde_undo_drop(); snprintf(cam_msg, sizeof cam_msg, "%s", m); return 0; }
    pdi_rows_keep(); pde_undo_done(); return 0;
}
void pd_cond_cancel(void) { show_pdcond = 0; }
/* the characters the two edit boxes refuse (FUN_18002c930's neighbour, PP_pvwProgViewer_all.c l.23038); "&" goes in with the CNC plug-in only */
const char *pd_cond_refused(void) { return "{}[]\\:@~=&^%$\xc2\xa3!\"`\xc2\xac|\xc2\xa6;,'?"; }

/* ---- Show Statement Dialog (dialog 3020) ---- */
int show_pdstmt; static unsigned sd_undo;
static int has_dialog(const PrbStatement *s, int row) {
    static const uint16_t no[] = { 0x1009, 0x100a, 0x1204, 0x1205, 0x1207, 0x1210, 0x1301, 0x1302, 0x1304, 0x1308, 0x1401, 0x1402, 0x1403, 0x1404, 0x1405, 0x1406 };
    for (size_t i = 0; i < sizeof no / sizeof *no; i++) if (no[i] == s->type >> 16) return 0;
    if (s->type == 0x12030000)                       /* an Update below a Calibration has none (PP_prgProgram FUN_1801e3590) */
        for (int k = row - 1; k >= 0; k--) if (pd_rows[k].depth < pd_rows[row].depth) return pd_rows[k].s->type != 0x14000000;
    return 1;
}
/* something selected, all of one type, the first with a dialog */
int pd_stmt_can(void) {
    const PrbStatement *f = NULL;
    for (int r = 0; r < pd_nrows; r++) if (pd_rows[r].sel) { if (!f) { f = pd_rows[r].s; if (!has_dialog(f, r)) return 0; } else if (f->type != pd_rows[r].s->type) return 0; }
    return f != NULL && show_probedlg && !show_pdstmt && !show_pdcond;
}
int pd_stmt_open(void) {
    if (!pd_stmt_can()) { snprintf(cam_msg, sizeof cam_msg, "no dialog for this selection"); return 0; }
    for (int r = 0; r < pd_nrows; r++) if (pd_rows[r].sel) { PrbStatement *s = pd_rows[r].s; if (s->type == 0x13000000 || s->type == 0x13030000) return cond_open(s); break; }
    sd_undo = pde_undo_pos(); show_pdstmt = 1; cam_msg[0] = 0; return 1;
}
/* OK keeps the edits (each is an undo group of its own); Cancel undoes back to the mark taken at the start and drops their redo */
void pd_stmt_close(int ok) { if (!show_pdstmt) return; show_pdstmt = 0; cam_msg[0] = 0; if (!ok) pde_undo_back(sd_undo); }
/* "<type>: <name>", several: "<type>: " + string 3077 */
void pd_stmt_title(char *t, size_t n) {
    int f = -1, c = 0; if (n) t[0] = 0;
    for (int r = 0; r < pd_nrows; r++) if (pd_rows[r].sel) { if (f < 0) f = r; c++; }
    if (f < 0) return;
    char pre[300], nm[300]; pd_row_name(f, pre, sizeof pre, nm, sizeof nm); const char *m = c > 1 ? prb_res_string(3077) : NULL;
    snprintf(t, n, "%s%s", pre, c > 1 ? m ? m : "(3077)" : nm);
}

/* ---- the marks ---- */
static PrbIssue *iss; static int niss, stale = 1, nund;
void pdi_marks_stale(void) { stale = 1; }
void pdi_sel_reset(void) { list_free(); prb_issues_free(iss, niss); iss = NULL; niss = 0; stale = 1; show_pdcond = show_pdstmt = 0; }
static void marks(void) {
    PrbProg p; if (!stale) return;
    prb_issues_free(iss, niss); iss = NULL; niss = 0; stale = 0;
    if (prog(&p)) { niss = prb_validate(&p, &iss, &nund); if (niss < 0) niss = 0; }
}
static int has(uint32_t id, int warning) { for (int i = 0; i < niss; i++) if (iss[i].stmt_id == id && iss[i].warning == warning) return 1; return 0; }
static int below(int r, int warning) { for (int k = r + 1; k < pd_nrows && pd_rows[k].depth > pd_rows[r].depth; k++) if (has(pd_rows[k].s->id, warning)) return 1; return 0; }
/* a tree row: 1 error, 3 warning (the numbers of the mark in image list 3015), 0 none; a child's counts for its parents */
int pd_row_mark(int r) {
    if (r < 0 || r >= pd_nrows) return 0;
    marks(); uint32_t id = pd_rows[r].s->id; return has(id, 0) || below(r, 0) ? 1 : has(id, 1) || below(r, 1) ? 3 : 0;
}
/* its tooltip: the statement's own messages, else string 3007 / 3008 for a child's */
void pd_row_tip(int r, char *t, size_t n) {
    if (n) t[0] = 0; int m = pd_row_mark(r); if (!m) return;
    size_t o = 0; uint32_t id = pd_rows[r].s->id;
    for (int i = 0; i < niss && o < n; i++) if (iss[i].stmt_id == id && iss[i].warning == (m == 3)) {
        char nm[200] = ""; if (iss[i].prop) pdi_prop_name(pd_rows[r].s->type, iss[i].prop, nm, sizeof nm);
        o += (size_t)snprintf(t + o, n - o, "%s%s%s%s", o ? "\n" : "", nm, nm[0] ? " : " : "", iss[i].text); }
    if (!o) { const char *s = prb_res_string(m == 1 ? 3007 : 3008); if (s) snprintf(t, n, "%s", s); else snprintf(t, n, "(%d)", m == 1 ? 3007 : 3008); }
}
/* a property of the selected statements: 1 in error in one of them (the value red), 3 a warning, 0 none */
int pd_prop_mark(uint32_t pid, char *t, size_t n) {
    int sel = 0, e = 0, w = 0; const PrbIssue *fe = NULL, *fw = NULL; if (n) t[0] = 0;
    marks();
    for (int r = 0; r < pd_nrows; r++) if (pd_rows[r].sel) { sel++;
        for (int i = 0; i < niss; i++) if (iss[i].stmt_id == pd_rows[r].s->id && iss[i].prop == pid && pid) { if (iss[i].warning) { w++; if (!fw) fw = &iss[i]; } else { e++; if (!fe) fe = &iss[i]; } } }
    if (!e && !w) return 0;
    if (e && sel > 1) { const char *s = prb_res_string(32013); snprintf(t, n, "%s", s ? s : "(32013)"); return 1; }
    if (e) { const char *s = prb_res_string(32014); const char *c = s ? strstr(s, "%s") : NULL; if (c) snprintf(t, n, "%.*s%s%s", (int)(c - s), s, fe->text, c + 2); else snprintf(t, n, "%s", fe->text); return 1; }
    snprintf(t, n, "%s", fw->text); return 3;
}
int pd_issue_count(int warning) { marks(); int n = 0; for (int i = 0; i < niss; i++) n += iss[i].warning == warning; return n; }

/* ---- steps ---- */
static void dump_list(void) {
    for (int i = 0; i < nrw; i++) { char t[600]; pd_sel_rowtext(i, t, sizeof t); const PdSelRow *r = &rw[i].r; int wh = rw[i].sel >= 0 && lst[rw[i].sel].prop == PRB_WHOLE;
        char nm[300]; if (r->depth) snprintf(nm, sizeof nm, "prop %x.%d", r->prop, lst[rw[i].sel].comp); else snprintf(nm, sizeof nm, "%s%s", r->name, wh ? " (whole)" : "");
        printf("    pdlist %d %*s%s%s%s\n", i, 2 * r->depth, "", nm, r->has_nominal ? " = " : "", r->nominal); }
    printf("    pdlist %d lines\n", nrw);
}
int pdi_sel_step(const char *s, const char *arg) {
#define IS(x) (!strcmp(s, x))
    int ok = 1;
    if (IS("pdstmt")) ok = pd_stmt_open();
    else if (IS("pdstmtok")) pd_stmt_close(1);
    else if (IS("pdstmtcancel")) pd_stmt_close(0);
    else if (IS("pdcondcancel")) pd_cond_cancel();
    else if (IS("pdmarks")) { marks(); for (int i = 0; i < niss; i++) printf("    pdmark %s %u prop %x\n", iss[i].warning ? "warning" : "error", iss[i].stmt_id, iss[i].prop);
        for (int r = 0; r < pd_nrows; r++) if (pd_row_mark(r)) printf("    pdmarkrow %d %s \"%s\"\n", r, pd_row_mark(r) == 1 ? "error" : "warning", pd_stmt_name(pd_rows[r].s));
        printf("    pdmarks %d errors %d warnings %d not decoded\n", pd_issue_count(0), pd_issue_count(1), nund); }
    else if (IS("pdcond")) { if (!show_pdcond) printf("    pdcond closed\n"); else { printf("    pdcond \"%s\" op %d \"%s\"\n", cond_txt[0], cond_op, cond_txt[1]); dump_list(); } }
    else if (!arg) return 0;
    else if (IS("pdlist")) { uint32_t pid = (uint32_t)strtoul(arg, NULL, 16); PrbStatement *c = cur(); PrbProp *p = sp(c, pid); if (c && pd_sel_kind(pid)) { printf("    pdlist flags %x\n", p && (p->bits & 4) ? p->edit : 0); pd_sel_fill(c->id, pid); dump_list(); } else ok = 0; }
    else if (IS("pdpicksel")) {                              /* PID=TEXT: the line with that text */
        uint32_t pid = (uint32_t)strtoul(arg, NULL, 16); const char *e = strchr(arg, '='); PrbStatement *c = cur(); int at = -1; char t[600];
        if (c && e) { int n = pd_sel_fill(c->id, pid); for (int i = 0; i < n; i++) if (!strcmp(pd_sel_rowtext(i, t, sizeof t), e + 1)) at = i; }
        ok = at >= 0 && pd_sel_choose(pid, at); if (at < 0) snprintf(cam_msg, sizeof cam_msg, "not in the list: %s", e ? e + 1 : ""); }
    else if (IS("pdcondset")) {                              /* LEFT|OP|RIGHT */
        char b[1300]; snprintf(b, sizeof b, "%s", arg); char *a = strchr(b, '|'), *c = a ? strchr(a + 1, '|') : NULL; int ti = 0, tx = 0, f, op = 0;
        if (!show_pdcond || !c) { printf("    pdcondset refused\n"); return 1; }
        *a++ = 0; *c++ = 0; for (int k = 1; k < 7; k++) if (!strcmp(prb_cond_op(k), a)) op = k;
        if ((f = pd_cond_ok(b, op, c, &ti, &tx))) printf("    pdcondset field %d title %d text %d\n", f, ti, tx); else if (cam_msg[0]) ok = 0; }
    else return 0;
    if (!ok) printf("    %s refused: %s\n", s, cam_msg);
    return 1;
#undef IS
}
