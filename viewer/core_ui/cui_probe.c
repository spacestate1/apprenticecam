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
 * What the Renishaw ActiveX controls show inside (icons, columns, ordering, value display, in-place editors, the context menus,
 * the property help pane 1003, the dialog-time property handlers - CprgStatement vtable slot 55, e.g. the Cycle's standoff ->
 * backoff copy): NOT DECODED. Ours (marked): the tree = the statements in program order indented by depth, labelled with the
 * statement's name (+0x1b8; for the types whose name is not stored, the type's base name); the grid = the statement's visible
 * properties (token bit 1) in stored order under their registered parent's name, editable for the types whose value format is
 * decoded (LINEAR, DOUBLE, ANGLE, LONG, ENUM, POSITION) unless the token's read-only bit (2) is set; strings (CprpPropString's edit box,
 * edit flags & 1) and TOLERANCE upper / lower / value fields (CprpPropTolerance's viewers) since 2026-12-05 (formats/probe.md 16.1,
 * probe_data.c prb_string_set / prb_tol_set); the rest read-only (PRB-12, PRB-33). Names: PP_resResources_EN strings loaded at run time (prb_names_load), never compiled in (PRB-7). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "core_ui.h"
#include "../probe_data.h"

int show_probedlg;                       /* the dialog is open */
int pd_op = -1;                          /* F.ops index of the op */
int pd_sel = -1;                         /* selected tree row */
int pd_changed;                          /* a value was edited (OK writes back) */
static PrbArchive pd_a; static int pd_have;
static PrbOp *pd_o;                      /* the op's program in pd_a */
typedef struct { PrbStatement *s; int depth; } PdRow;
static PdRow *pd_rows; static int pd_nrows, pd_cap;
static int pd_names = -2;

static void rows_add(PrbStatement *s, int depth) {
    if (pd_nrows == pd_cap) { pd_cap = pd_cap ? pd_cap * 2 : 32; pd_rows = realloc(pd_rows, sizeof *pd_rows * (size_t)pd_cap); }
    pd_rows[pd_nrows].s = s; pd_rows[pd_nrows].depth = depth; pd_nrows++;
    for (int i = 0; i < s->nkids; i++) rows_add(&s->kids[i], depth + 1);
}
static void pd_free(void) {
    if (pd_have) prb_archive_free(&pd_a);
    pd_have = 0; pd_o = NULL; free(pd_rows); pd_rows = NULL; pd_nrows = pd_cap = 0; pd_sel = -1; pd_changed = 0;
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
    for (int k = 0; k < pd_a.nops; k++) if (pd_a.ops[k].op_id == F.ops[i].id) pd_o = &pd_a.ops[k];
    if (!pd_o) { snprintf(cam_msg, sizeof cam_msg, "operation %d: no Renishaw program for it", i + 1); pd_free(); return 0; }
    for (int l = 0; l < pd_o->nlines; l++) if (pd_o->lines[l].rencds) for (int t = 0; t < pd_o->lines[l].ntop; t++) rows_add(&pd_o->lines[l].top[t], 0);
    pd_op = i; pd_sel = pd_nrows ? 0 : -1; show_probedlg = 1; cam_msg[0] = 0;
    return 1;
}
void probedlg_cancel(void) { pd_free(); show_probedlg = 0; pd_op = -1; }

int pd_row_count(void) { return show_probedlg ? pd_nrows : 0; }
int pd_row_depth(int r) { return r >= 0 && r < pd_nrows ? pd_rows[r].depth : 0; }
void pd_row_text(int r, char *t, size_t n) {
    if (r < 0 || r >= pd_nrows) { if (n) t[0] = 0; return; }
    const PrbStatement *s = pd_rows[r].s; const char *k = prb_type_key(s->type);
    if (s->name && s->name[0]) snprintf(t, n, "%s", s->name);
    else snprintf(t, n, "%s", k ? k : "?");               /* ours: the name is not stored for this type (GetName NOT DECODED) */
}
void pd_select(int r) { if (r >= 0 && r < pd_nrows) pd_sel = r; }

/* the grid rows of the selected statement: its visible properties (token bit 1) */
static PrbProp *vis(int k, const PrbStatement **sp) {
    if (pd_sel < 0 || pd_sel >= pd_nrows) return NULL;
    PrbStatement *s = pd_rows[pd_sel].s; int n = 0;
    for (int i = 0; i < s->nprops; i++) if (s->props[i].bits & 1) { if (n == k) { if (sp) *sp = s; return &s->props[i]; } n++; }
    return NULL;
}
int pd_prop_count(void) { int n = 0; while (vis(n, NULL)) n++; return n; }
uint32_t pd_prop_id(int k) { PrbProp *p = vis(k, NULL); return p ? p->id : 0; }
int pd_prop_editable(int k) { return prb_prop_editable(vis(k, NULL)); }
int pd_prop_is_enum(int k) { PrbProp *p = vis(k, NULL); return p && p->type == PRB_DT_ENUM; }
void pd_prop_name(int k, char *t, size_t n) {
    const PrbStatement *s = NULL; PrbProp *p = vis(k, &s);
    if (!p) { if (n) t[0] = 0; return; }
    const char *nm = prb_prop_name(s->type, p->id);
    if (nm) snprintf(t, n, "%s", nm); else snprintf(t, n, "0x%x", p->id);   /* no local string table: the id */
}
void pd_prop_group(int k, char *t, size_t n) {
    const PrbStatement *s = NULL; PrbProp *p = vis(k, &s);
    if (n) t[0] = 0;
    if (!p || p->parent == 0xfffffffeu) return;
    const char *nm = prb_prop_name(s->type, p->parent);
    if (nm) snprintf(t, n, "%s", nm); else snprintf(t, n, "0x%x", p->parent);
}
/* the value as text: numbers as stored (FUN_18001ad20's text), an ENUM's item name (AddEnumItem table), a position x, y, z */
void pd_prop_value(int k, char *t, size_t n) {
    const PrbStatement *s = NULL; PrbProp *p = vis(k, &s);
    if (!p) { if (n) t[0] = 0; return; }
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

/* a new value for property PID of the selected statement (text as typed: a number, an enum value, "x,y,z" / "x;y;z") -> the token's
   value as PP_prpPropCollection writes it (probe_data.c prb_prop_set). 1 ok */
int pd_set_prop(uint32_t pid, const char *text) {
    if (pd_sel < 0 || pd_sel >= pd_nrows) return 0;
    PrbStatement *s = pd_rows[pd_sel].s; PrbProp *p = NULL;
    for (int i = 0; i < s->nprops; i++) if (s->props[i].id == pid) p = &s->props[i];
    if (!p) { snprintf(cam_msg, sizeof cam_msg, "property 0x%x is not in this statement", pid); return 0; }
    char err[200];
    if (prb_prop_set(p, s->type, text, err, sizeof err)) { snprintf(cam_msg, sizeof cam_msg, "%s", err); return 0; }
    pd_changed = 1; cam_msg[0] = 0;
    /* Renishaw's load step (handlers + visibility rules, formats/probe.md 15.6): the values / shown properties Renishaw has after
       reading the edited text - the grid shows only the visible ones (vis()) */
    if (pd_o && prb_op_renishaw_load(pd_o, err, sizeof err)) snprintf(cam_msg, sizeof cam_msg, "%s", err);
    return 1;
}

/* OK (RunProbeDialog's iVar16 == 1 path): the op's program written back (the PROBE_DATA record body rebuilt), the op comment =
   GetOperationComment (the first top-level statement's name), the op regenerated (Mastercam: edit_operation -> bnci_regenerate) */
int probedlg_ok(void) {
    if (!show_probedlg) return 0;
    int i = pd_op, ok = 1;
    if (pd_changed && i >= 0 && i < F.nops) {
        size_t n; uint8_t *b = prb_archive_build(&pd_a, &n);
        free(F.probe_body); F.probe_body = b; F.probe_n = (uint32_t)n; F.probe_edited = 1;
        if (pd_nrows && pd_rows[0].s->name && pd_rows[0].s->name[0] && strcmp(F.ops[i].comment, pd_rows[0].s->name)) {
            snprintf(F.ops[i].comment, sizeof F.ops[i].comment, "%s", pd_rows[0].s->name); F.ops[i].cmt_edited = 1; }
        char err[300] = "";
        F.ops[i].regen = 1;
        if (!probe_regen_index(i, err, sizeof err)) { snprintf(cam_msg, sizeof cam_msg, "operation %d: %s", i + 1, err); ok = 0; }
        doc_dirty = 1; scene_reupload();
    }
    pd_free(); show_probedlg = 0; pd_op = -1;
    return ok;
}

/* the dialog as text (steps / tests): rows (the stored statement names: the part's data), then the selected statement's grid by
   property id / parent id / data type / stored value - no Renishaw strings (PRB-7: test outputs carry none) */
void probedlg_dump(void) {
    if (!show_probedlg) { printf("    probedlg closed\n"); return; }
    printf("    probedlg op %d rows %d sel %d\n", pd_op + 1, pd_nrows, pd_sel);
    for (int r = 0; r < pd_nrows; r++) {
        const PrbStatement *s = pd_rows[r].s;
        printf("    pdrow %d %*s%08X %u %s\n", r, 2 * pd_rows[r].depth, "", s->type, s->id, s->name ? s->name : ""); }
    int np = pd_prop_count();
    for (int k = 0; k < np; k++) {
        const PrbStatement *s = NULL; PrbProp *p = vis(k, &s);
        printf("    pdprop %x parent %x %s = %s%s\n", p->id, p->parent, prb_dtype_name(p->type), p->raw ? p->raw : "", pd_prop_editable(k) ? "" : " (read-only)");
    }
}
