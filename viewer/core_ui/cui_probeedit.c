/* cui_probeedit.c - the Probing dialog's statement commands: insert (the toolbars), delete, rename, cut / copy / paste, drag and drop,
 * select all, undo / redo, the ElseIf / Else enable rule, geometry -> Point / Line / Circle statements. formats/probe_dialog.md.
 *
 * Sources (decompiled C, local): mcprobe.dll ~/mastercam-re/work/probe/dump/mcprobe_all.c - CMCProbeDlg's message map 0x180035d10 (command
 * ids = mcproberes resource ids), the insert FUN_1800080a0 (probe_data.c prb_insert_statement), after-create edit flags FUN_180011660,
 * Plane / 2D / 3D Corner / Web-Pocket handlers FUN_18000def0 / 18000db60 / 18000dd30 / 18000e0f0, geometry FUN_18000c7e0, ElseIf / Else
 * FUN_18000ad00, undo / redo FUN_18000e510 / 18000e3c0. PP_pvwProgViewer.dll (PP_pvwProgViewer_all.c): the tree's context menu commands
 * (built in 0x1800630c0, handler 0x1800578c0), CanCut / CanCopy / CanDelete of the selection FUN_180034540 / 34810 / 34ae0, WM_PASTE
 * FUN_18002f700, drop FUN_18005e750 (position FUN_18002f500), rename commit FUN_18008a740. PP_prgProgram.dll (PP_prgProgram_all.c):
 * GetClipboardOptions FUN_1800a3ee0, DoClipboardOperation FUN_1800a42e0, the pasted names FUN_180097c20 / FUN_180092720, GetNameOfStatementType
 * FUN_1800c00c0, name types (+0x50 of each class's constructor).
 * An undo group here = a snapshot of the probe record before the command (Renishaw: IOleUndoManager units; same result per group). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <math.h>
#include <ctype.h>
#include "cui_probe_int.h"

/* ---- type facts ---- */
int pde_type_res(uint32_t type) {        /* PP_resResources_EN string ids, FUN_1800c00c0 */
    static const struct { uint32_t t; int id; } m[] = {
        { 0x1001, 101 }, { 0x1002, 103 }, { 0x1003, 105 }, { 0x1004, 107 }, { 0x1005, 109 }, { 0x1006, 111 }, { 0x1007, 113 }, { 0x1008, 115 },
        { 0x1009, 2131 }, { 0x100a, 2132 }, { 0x100b, 117 }, { 0x1101, 121 }, { 0x1102, 123 }, { 0x1103, 125 }, { 0x1104, 127 }, { 0x1205, 137 },
        { 0x1208, 139 }, { 0x1209, 140 }, { 0x1201, 141 }, { 0x1203, 145 }, { 0x1204, 148 }, { 0x120a, 150 }, { 0x120b, 152 }, { 0x1300, 153 },
        { 0x1301, 154 }, { 0x1302, 155 }, { 0x1303, 156 }, { 0x1304, 157 }, { 0x1307, 159 }, { 0x1308, 160 }, { 0x1400, 161 }, { 0x1401, 163 },
        { 0x1402, 167 }, { 0x1403, 165 }, { 0x1404, 169 }, { 0x1405, 1466 }, { 0x1406, 1468 }, { 0x1206, 171 }, { 0x1207, 173 }, { 0x120d, 173 },
        { 0x120c, 2170 }, { 0x1602, 177 }, { 0x1601, 179 }, { 0x1600, 181 }, { 0x1603, 671 }, { 0x1604, 2198 }, { 0x1605, 1494 }, { 0x1211, 1602 },
        { 0x120f, 2362 }, { 0x1210, 2436 } };
    for (size_t k = 0; k < sizeof m / sizeof *m; k++) if (m[k].t == type >> 16) return m[k].id;
    return -1;
}
/* GetNameType (+0x50): 0 unique name, 2 the name of another statement, 5 not editable */
static int name_type(uint32_t t) {
    switch (t >> 16) {
    case 0x1009: case 0x100a: case 0x120c: case 0x120d: case 0x1300: case 0x1301: case 0x1302: case 0x1303:
    case 0x1401: case 0x1402: case 0x1403: case 0x1404: case 0x1405: case 0x1406: return 5;
    case 0x1207: case 0x1307: return 2;
    case 0x1304: return 4;
    default: return 0;
    }
}
static PrbProp *sp(PrbStatement *s, uint32_t id) { for (int i = 0; i < s->nprops; i++) if (s->props[i].id == id) return &s->props[i]; return NULL; }
static int is_calib_child(uint32_t t) { return t >> 16 >= 0x1401 && t >> 16 <= 0x1406; }
static int st_can_delete(PrbStatement *s) {
    if (s->type == 0x10090000 || s->type == 0x100A0000 || s->type == 0x13010000) return 0;
    PrbProp *p = sp(s, 0x88); return p ? p->ival != 0 : !is_calib_child(s->type);
}
static int st_can_copy(PrbStatement *s) {
    if (s->type == 0x10090000 || s->type == 0x100A0000 || s->type == 0x13010000 || is_calib_child(s->type)) return 0;
    if (s->type == 0x14000000) return 1;
    PrbProp *p = sp(s, 0x98); return p ? p->ival != 0 : 1;
}
static int st_can_cut(const PrbStatement *s) { return s->type != 0x16010000 && s->type != 0x16020000; }

/* ---- the selection ---- */
static int parent_row(int r) { for (int k = r - 1; k >= 0; k--) if (pd_rows[k].depth < pd_rows[r].depth) return k; return -1; }
/* a selected statement below another selected one counts with it (FUN_180034540 ...) */
static int under_selected(int r) { for (r = parent_row(r); r >= 0; r = parent_row(r)) if (pd_rows[r].sel) return 1; return 0; }
static int sel_ok(int (*ok)(PrbStatement *)) {
    int n = 0;
    for (int r = 0; r < pd_nrows; r++) if (pd_rows[r].sel) { n++; if (!under_selected(r) && !ok(pd_rows[r].s)) return 0; }
    return n > 0;
}
static int ok_copy(PrbStatement *s) { return st_can_copy(s) && st_can_cut(s); }
static int ok_cut(PrbStatement *s) { return st_can_delete(s) && st_can_cut(s); }
static int ok_del(PrbStatement *s) { return st_can_delete(s); }

/* ---- undo ---- */
typedef struct { uint8_t *b; size_t n; int name; uint32_t sel[256]; int nsel; } Snap;
enum { NUNDO = 64 };
static Snap un[NUNDO], re[NUNDO]; static int nun, nre; static unsigned nlost;      /* NLOST: marks that fell off the undo stack */
static Snap snap_take(int name) {
    Snap s = { 0 }; s.b = prb_archive_build(&pd_a, &s.n); s.name = name;
    for (int r = 0; r < pd_nrows && s.nsel < 256; r++) if (pd_rows[r].sel) s.sel[s.nsel++] = pd_rows[r].s->id;
    return s;
}
static void snap_clear(Snap *v, int *n) { for (int i = 0; i < *n; i++) free(v[i].b); *n = 0; }
static void snap_push(Snap *v, int *n, Snap s) {
    if (*n == NUNDO) { if (v == un) nlost++; free(v[0].b); memmove(v, v + 1, sizeof *v * (NUNDO - 1)); (*n)--; }
    v[(*n)++] = s;
}
static int snap_load(Snap *s) {
    char err[200];
    if (pdi_load(s->b, s->n, err, sizeof err)) { snprintf(cam_msg, sizeof cam_msg, "%s", err); return 0; }
    pd_sel = -1;
    for (int r = 0; r < pd_nrows; r++) {
        pd_rows[r].sel = 0;
        for (int k = 0; k < s->nsel; k++) if (s->sel[k] == pd_rows[r].s->id) { pd_rows[r].sel = 1; pd_sel = r; }
    }
    pd_changed = pd_orig_differs();
    return 1;
}
void pde_undo_mark(int name) { snap_push(un, &nun, snap_take(name)); }
/* the change went through: what was undone before it is gone */
static void undo_done(void) { snap_clear(re, &nre); pd_changed = 1; }
void pde_undo_done(void) { undo_done(); }
void pde_undo_drop(void) { if (nun) { Snap s = un[--nun]; snap_load(&s); free(s.b); } }
unsigned pde_undo_pos(void) { return nlost + (unsigned)nun; }
void pde_undo_back(unsigned pos) {
    Snap s = { 0 };
    while (nun && nlost + (unsigned)nun > pos) { free(s.b); s = un[--nun]; }
    if (s.b) { snap_load(&s); free(s.b); snap_clear(re, &nre); }
}
static int undo_step(Snap *from, int *nf, Snap *to, int *nt) {
    if (!*nf) return 0;
    Snap s = from[--*nf]; snap_push(to, nt, snap_take(s.name));
    int ok = snap_load(&s); free(s.b); return ok;
}

/* ---- the clipboard (the app's own: statements deep-copied; Renishaw's clipboard format NOT PORTED) ---- */
static PrbStatement *clip; static int nclp;
static void gcode_dup(PrbStatement *d, const PrbStatement *s) {
    free(d->gcode_text); d->gcode_text = s->gcode_text ? strdup(s->gcode_text) : NULL;
    for (int k = 0; k < d->nkids && k < s->nkids; k++) gcode_dup(&d->kids[k], &s->kids[k]);
}
static int st_clone(const PrbStatement *s, PrbStatement *out) {
    char *t = prb_statements_build(s, 1), err[200]; PrbStatement *v = NULL; int n = 0;
    int rc = prb_statements_parse(t, &v, &n, err, sizeof err); free(t);
    if (rc || n != 1) { prb_statements_free(v, n); return -1; }
    *out = v[0]; free(v); gcode_dup(out, s); return 0;
}
static void clip_free(void) { prb_statements_free(clip, nclp); clip = NULL; nclp = 0; }
static int clip_take(void) {
    clip_free();
    for (int r = 0; r < pd_nrows; r++) {
        if (!pd_rows[r].sel || under_selected(r)) continue;
        clip = realloc(clip, sizeof *clip * (size_t)(nclp + 1)); if (!clip) abort();
        if (st_clone(pd_rows[r].s, &clip[nclp])) return 0;
        nclp++;
    }
    return nclp;
}
void pde_reset(void) { snap_clear(un, &nun); snap_clear(re, &nre); clip_free(); }

/* ---- the statement list ---- */
static PrbStatement *find(PrbStatement **v, int *n, uint32_t id, PrbStatement **par, int *at) {
    for (int i = 0; i < *n; i++) {
        if ((*v)[i].id == id) { if (at) *at = i; return &(*v)[i]; }
        PrbStatement *k = find(&(*v)[i].kids, &(*v)[i].nkids, id, par, at);
        if (k) { if (par && !*par) *par = &(*v)[i]; return k; }
    }
    return NULL;
}
static PrbStatement *get(uint32_t id, PrbStatement **par, int *at) {
    PrbLine *l = pdi_line(); if (par) *par = NULL;
    return l ? find(&l->top, &l->ntop, id, par, at) : NULL;
}
static int take_out(uint32_t id, PrbStatement *out) {        /* RemoveStatement FUN_18009e960: the statement and what is below it */
    PrbLine *l = pdi_line(); PrbStatement *par; int at = 0;
    if (!get(id, &par, &at)) return 0;
    PrbStatement **v = par ? &par->kids : &l->top; int *n = par ? &par->nkids : &l->ntop;
    *out = (*v)[at]; memmove(*v + at, *v + at + 1, sizeof **v * (size_t)(*n - at - 1)); (*n)--;
    return 1;
}
static void put_in(PrbStatement s, uint32_t ref, int where) {
    PrbLine *l = pdi_line(); PrbStatement *par = NULL; int at = 0;
    if (ref) {
        PrbStatement *r = get(ref, &par, &at);
        if (where >= PRB_INSERT_CHILD_FIRST) { par = r; at = where == PRB_INSERT_CHILD_FIRST ? 0 : r->nkids; } else if (where == PRB_INSERT_AFTER) at++;
    } else at = where == PRB_INSERT_CHILD_FIRST ? 0 : l->ntop;
    PrbStatement **v = par ? &par->kids : &l->top; int *n = par ? &par->nkids : &l->ntop;
    *v = realloc(*v, sizeof **v * (size_t)(*n + 1)); if (!*v) abort();
    memmove(*v + at + 1, *v + at, sizeof **v * (size_t)(*n - at)); (*v)[at] = s; (*n)++;
}
int pde_commit(void) {
    PrbLine *l = pdi_line(); char err[200]; if (!l) return 0;
    PrbStatement *t = l->top; int n = l->ntop; l->top = NULL; l->ntop = 0;
    if (prb_op_set_statements(pd_o, t, n, err, sizeof err)) { l->top = t; l->ntop = n; pdi_rows_rebuild(); snprintf(cam_msg, sizeof cam_msg, "%s", err); return 0; }
    pdi_rows_rebuild(); pdi_load_step();
    return 1;
}
static int name_used(PrbStatement *v, int n, uint32_t skip, const char *nm) {
    for (int i = 0; i < n; i++) {
        if (v[i].id != skip && name_type(v[i].type) == 0 && v[i].name && !strcasecmp(v[i].name, nm)) return 1;
        if (name_used(v[i].kids, v[i].nkids, skip, nm)) return 1;
    }
    return 0;
}
static int name_taken(uint32_t skip, const char *nm) {
    for (int o = 0; o < pd_a.nops; o++) for (int l = 0; l < pd_a.ops[o].nlines; l++)
        if (pd_a.ops[o].lines[l].rencds && name_used(pd_a.ops[o].lines[l].top, pd_a.ops[o].lines[l].ntop, skip, nm)) return 1;
    return 0;
}

/* ---- insert ---- */
/* the plane the program calls its default coordinate system: the active Tplane's name (CProbeInterface::UpdateWcs @18001a4b0,
   GetActivePlaneID(1)) */
static const char *cur_plane(void) { return plane_name(plane_active[1]); }
static const char *first_probe(void) {    /* the selected probe (cui_probedb.c); none chosen here: the archive's first one (the load, l.16353) */
    if (pdb_selected()[0]) return pdb_selected();
    for (int o = 0; o < pd_a.nops; o++) for (int l = 0; l < pd_a.ops[o].nlines; l++) if (pd_a.ops[o].lines[l].rencds)
        for (int i = 0; i < pd_a.ops[o].lines[l].ntop; i++) {
            PrbStatement *s = &pd_a.ops[o].lines[l].top[i]; PrbProp *p = s->type == 0x12010000 ? sp(s, 9) : NULL;
            if (p && p->str && p->str[0]) return p->str;
        }
    return "";
}
double pd_safety = -1, pd_approach = -1;     /* CMCProbeDlg +0x4dc0 / +0x4db8 in the part's units; < 0 = the Configuration's default */
static int unit_mode(void) {
    for (int o = 0; o < pd_a.nops; o++) for (int l = 0; l < pd_a.ops[o].nlines; l++) if (pd_a.ops[o].lines[l].rencds && pd_a.ops[o].lines[l].ntop)
        return (int)pd_a.ops[o].lines[l].top[0].unit_mode;
    return F.metric ? PRB_UNITMODE_METRIC : PRB_UNITMODE_IMPERIAL;
}

static int last_selected(uint32_t *id) { int n = 0; *id = 0; for (int r = 0; r < pd_nrows; r++) if (pd_rows[r].sel) { *id = pd_rows[r].s->id; n++; } return n; }
/* SetEditFlags(prop, 3) after the creation = the "..." buttons */
static void edit_flags(uint32_t id, uint32_t type) {
    static const struct { uint32_t t; uint8_t p[9]; } m[] = {
        { 0x1001, { 7, 8 } }, { 0x1002, { 0x24, 0x25, 0x11 } }, { 0x1003, { 2, 7, 8, 0x23, 0xd, 0xe } }, { 0x1004, { 1, 2, 3, 4, 0x24, 0x25, 0x26, 0x27 } },
        { 0x1005, { 1, 2, 3, 0x21, 0x22, 0x23 } }, { 0x1006, { 1, 2, 3, 0x12 } }, { 0x1007, { 1, 2, 0x23, 0x21, 0x22 } }, { 0x1400, { 0x13, 0x1a } } };
    PrbStatement *s = get(id, NULL, NULL);
    for (size_t k = 0; s && k < sizeof m / sizeof *m; k++) if (m[k].t == type >> 16)
        for (int i = 0; m[k].p[i]; i++) { PrbProp *p = sp(s, m[k].p[i]); if (p) { p->bits |= 4; p->edit = 3; } }
}
static uint32_t insert_at_sel(uint32_t type) {
    PrbLine *l = pdi_line(); uint32_t sel, id = 0; char err[300] = "";
    if (!l) { snprintf(cam_msg, sizeof cam_msg, "the operation has no statement list"); return 0; }
    last_selected(&sel);
    char probe[200]; snprintf(probe, sizeof probe, "%s", first_probe());
    PrbNewCtx c = { &pd_a, unit_mode(), probe, cur_plane(), pcfg_dist(1), probe };
    int rc = prb_insert_statement(&l->top, &l->ntop, &c, type, sel, &id, err, sizeof err);
    if (rc) { snprintf(cam_msg, sizeof cam_msg, "%s", err); return 0; }
    edit_flags(id, type);
    if (!pde_commit()) return 0;
    pdi_select_id(id);
    return id;
}
/* one toolbar insert = the undo group "Statement creation" (mcprobe's own text, not a resource) */
int pd_insert(uint32_t type) {
    cam_msg[0] = 0; pde_undo_mark(0);
    if (!insert_at_sel(type)) { char m[sizeof cam_msg]; snprintf(m, sizeof m, "%s", cam_msg); pde_undo_drop(); snprintf(cam_msg, sizeof cam_msg, "%s", m); return 0; }
    undo_done(); return 1;
}

/* ---- geometry (FUN_18000c7e0; formats/probe_dialog.md 3) ---- */
static void set_pos(PrbStatement *s, uint32_t id, const double v[3]) {
    PrbProp *p = sp(s, id); char b[3][64], t[200]; if (!p) return;
    for (int q = 0; q < 3; q++) { prb_number(b[q], sizeof b[q], v[q], 4); p->v[q] = strtod(b[q], NULL); }
    snprintf(t, sizeof t, "%s;%s;%s", b[0], b[1], b[2]); free(p->raw); p->raw = strdup(t);
}
static void set_num(PrbStatement *s, uint32_t id, double v) {
    PrbProp *p = sp(s, id); char b[64]; if (!p) return;
    prb_number(b, sizeof b, v, 4); p->num = strtod(b, NULL); free(p->raw); p->raw = strdup(b);
}
static void set_enum(PrbStatement *s, uint32_t id, int v) {
    PrbProp *p = sp(s, id); char b[32]; if (!p) return;
    p->ival = v; snprintf(b, sizeof b, "%x", v); free(p->raw); p->raw = strdup(b);
}
/* world -> the statement's coordinate system (FUN_180006e90: GetCoordinateSystem = the Cycle's prop 0x28; unknown name: unchanged) */
static void to_cs(uint32_t id, const double w[3], double v[3]) {
    PrbStatement *s, *par; const char *nm = NULL; int ids[512], n;
    memcpy(v, w, sizeof(double) * 3);
    for (uint32_t k = id; (s = get(k, &par, NULL)); k = par->id) {
        PrbProp *p = s->type == 0x12010000 ? sp(s, 0x28) : NULL;
        if (p && (p->str || p->raw)) { nm = p->str ? p->str : p->raw; break; }
        if (!par) break;
    }
    if (!nm) return;
    n = planes_row_ids(ids, 512);
    for (int i = 0; i < n; i++) if (!strcasecmp(plane_name(ids[i]), nm)) { plane_w2v(ids[i], plane_origin(ids[i]), w, v); return; }
}
static int geom_end(int ok) {
    if (!ok) { char m[sizeof cam_msg]; snprintf(m, sizeof m, "%s", cam_msg); pde_undo_drop(); snprintf(cam_msg, sizeof cam_msg, "%s", m); return 0; }
    undo_done(); return 1;
}
/* a point -> Point: prop 7 = the point, 8 = the same with z + the approach distance (after the transformation) */
int pd_insert_point(const double w[3]) {
    double v[3]; cam_msg[0] = 0; pde_undo_mark(0);
    uint32_t id = insert_at_sel(0x10010000); PrbStatement *s = id ? get(id, NULL, NULL) : NULL;
    if (s) { to_cs(id, w, v); set_pos(s, 7, v); v[2] += pcfg_dist(0); set_pos(s, 8, v); pde_commit(); }
    return geom_end(s != NULL);
}
/* a line -> Line: props 0x24 / 0x25 = the ends; prop 0xb = 3 when both ends have the same world Y (within tol) */
int pd_insert_line(const double a[3], const double b[3]) {
    double v[3]; cam_msg[0] = 0; pde_undo_mark(0);
    uint32_t id = insert_at_sel(0x10020000); PrbStatement *s = id ? get(id, NULL, NULL) : NULL;
    if (s) { to_cs(id, a, v); set_pos(s, 0x24, v); to_cs(id, b, v); set_pos(s, 0x25, v); if (fabs(a[1] - b[1]) < EX_NCTOL) set_enum(s, 0xb, 3); pde_commit(); }
    return geom_end(s != NULL);
}
/* an arc (start angle, sweep in radians in its own view) -> Circle: 0x23 = the diameter, 2 = the centre; an open arc: 3 / 4 = start / end
   angle in whole degrees, moved in by a tenth of the sweep at each end */
int pd_insert_arc(const double c[3], double r, double start, double sweep) {
    double v[3]; cam_msg[0] = 0; pde_undo_mark(0);
    uint32_t id = insert_at_sel(0x10030000); PrbStatement *s = id ? get(id, NULL, NULL) : NULL;
    if (s) {
        set_num(s, 0x23, r * 2); to_cs(id, c, v); set_pos(s, 2, v);
        if (fabs(sweep) < 2 * M_PI) {
            double a = sweep >= 0 ? start : start + sweep, e = sweep >= 0 ? start + sweep : start, m = fabs(sweep) * 180 / M_PI * 0.1;
            a = floor(m + a * 180 / M_PI); e = ceil(e * 180 / M_PI - m);
            if (e > 360) { a -= 360; e -= 360; }
            set_num(s, 3, a); set_num(s, 4, e);
        }
        pde_commit();
    }
    return geom_end(s != NULL);
}

/* the picks of the grid's "..." rows: every selected statement that has the property, one undo group */
static int each_sel(void (*fn)(PrbStatement *, uint32_t, const double *), uint32_t pid, const double *w) {
    uint32_t ids[512]; int n = 0; cam_msg[0] = 0;
    for (int r = 0; r < pd_nrows && n < 512; r++) if (pd_rows[r].sel) ids[n++] = pd_rows[r].s->id;
    if (!n) return 0;
    pde_undo_mark(0);
    for (int i = 0; i < n; i++) { PrbStatement *s = get(ids[i], NULL, NULL); if (s) fn(s, pid, w); }
    if (pdi_load_step()) return geom_end(0);
    pdi_rows_keep(); return geom_end(1);
}
static void fn_pos(PrbStatement *s, uint32_t pid, const double *w) { double v[3]; to_cs(s->id, w, v); set_pos(s, pid, v); }
static void fn_z(PrbStatement *s, uint32_t pid, const double *w) { double v[3]; to_cs(s->id, w, v); set_num(s, pid, v[2]); }
static void fn_arc(PrbStatement *s, uint32_t pid, const double *w) { (void)pid; double v[3]; set_num(s, 0x23, w[3] * 2); to_cs(s->id, w, v); set_pos(s, 2, v); }
int pdi_set_position(uint32_t pid, const double w[3]) { return each_sel(fn_pos, pid, w); }
int pdi_set_origin_z(uint32_t pid, const double w[3]) { return each_sel(fn_z, pid, w); }
int pdi_set_arc(const double c[3], double r) { double w[4] = { c[0], c[1], c[2], r }; return each_sel(fn_arc, 0x23, w); }

/* ---- paste / drop ---- */
static int takes(uint32_t ref, int pos, uint32_t type) {     /* POS: EprgDropPosition 1 before, 2 after, 3 on the target */
    PrbStatement *par = NULL, *r = ref ? get(ref, &par, NULL) : NULL;
    if (ref && !r) return 0;
    return pos == 3 ? prb_accepts(r, type, ref, PRB_INSERT_CHILD_LAST) : prb_accepts(par, type, ref, pos == 1 ? PRB_INSERT_BEFORE : PRB_INSERT_AFTER);
}
/* GetClipboardOptions: every statement, or its default parent in its place, is accepted there; without a target only statements of one
   default parent type */
static int can_put(const PrbStatement *v, int n, uint32_t ref, int pos) {
    if (!n) return 0;
    if (!ref) {
        if (pos != 3) return 0;
        for (int i = 1; i < n; i++) if (prb_default_parent_type(v[i].type) != prb_default_parent_type(v[0].type)) return 0;
        return 1;
    }
    for (int i = 0; i < n; i++) {
        uint32_t p = prb_default_parent_type(v[i].type);
        if (!takes(ref, pos, v[i].type) && !(p != 0x12000000 && takes(ref, pos, p))) return 0;
    }
    return 1;
}
static void new_ids(PrbStatement *s, uint32_t *next) { s->id = (*next)++; for (int k = 0; k < s->nkids; k++) new_ids(&s->kids[k], next); }
/* FUN_180092720: a name already used: from its last 4 characters' lower-case tail back to a digit -> the name up to that digit + a, b, ..
   z, aa; no digit there -> the whole name + 1, 2, .. */
static void free_name(uint32_t id, const char *nm, char *out, size_t n) {
    snprintf(out, n, "%s", nm); if (!name_taken(id, nm)) return;
    int l = (int)strlen(nm), lim = l - 4 < 0 ? 0 : l - 4, cut = -1;
    for (int i = l - 1; i > lim; i--) { if (isdigit((unsigned char)nm[i])) { cut = i + 1; break; } if (!islower((unsigned char)nm[i])) break; }
    for (int k = 0; k < 100000; k++) {
        if (cut < 0) snprintf(out, n, "%s%d", nm, k + 1);
        else {
            char sfx[16]; int ns = 0; for (int q = k; q >= 0; q = q / 26 - 1) sfx[ns++] = (char)('a' + q % 26);      /* FUN_18008bc80 */
            char rv[16]; for (int i = 0; i < ns; i++) rv[i] = sfx[ns - 1 - i]; rv[ns] = 0;
            snprintf(out, n, "%.*s%s", cut, nm, rv);
        }
        if (!name_taken(id, out)) return;
    }
}
static void rename_new(uint32_t id) {        /* FUN_180097c20: the children first; only name type 0 (the references to a renamed one: NOT PORTED) */
    PrbStatement *s = get(id, NULL, NULL); uint32_t kid[256]; int n = 0; char nm[300], err[200]; PrbLine *l = pdi_line();
    for (int k = 0; s && k < s->nkids && n < 256; k++) kid[n++] = s->kids[k].id;
    for (int k = 0; k < n; k++) rename_new(kid[k]);
    if (!(s = get(id, NULL, NULL)) || name_type(s->type) != 0 || !s->name || !s->name[0]) return;
    free_name(id, s->name, nm, sizeof nm);
    if (strcmp(nm, s->name)) prb_rename_statement(&l->top, &l->ntop, &pd_a, id, nm, err, sizeof err);
}
/* DoClipboardOperation (copy / move effect): V's statements one after the other from REF / POS; a statement the place does not take goes
   into a new default parent there. The new ids are selected */
static int put_list(const PrbStatement *v, int n, uint32_t ref, int pos) {
    uint32_t got[256]; int ng = 0; char err[300] = ""; PrbLine *l = pdi_line();
    char probe[200]; snprintf(probe, sizeof probe, "%s", first_probe());
    PrbNewCtx c = { &pd_a, unit_mode(), probe, cur_plane(), pcfg_dist(1), probe };
    for (int i = 0; i < n; i++) {
        PrbStatement s; uint32_t at = ref, dp = prb_default_parent_type(v[i].type); int where = pos == 1 ? PRB_INSERT_BEFORE : pos == 2 ? PRB_INSERT_AFTER : PRB_INSERT_CHILD_LAST;
        if (!takes(ref, pos, v[i].type)) {
            if (dp == 0x12000000) {      /* after its top-level ancestor */
                PrbStatement *par; while (get(at, &par, NULL) && par) at = par->id;
                where = PRB_INSERT_AFTER;
            } else {
                if (prb_create_statement(&l->top, &l->ntop, &c, dp, ref, ref ? pos == 3 ? PRB_INSERT_CHILD_FIRST : where : PRB_INSERT_CHILD_LAST, &at, err, sizeof err)) {
                    snprintf(cam_msg, sizeof cam_msg, "%s", err); return 0; }
                where = PRB_INSERT_CHILD_LAST;
            }
        }
        if (st_clone(&v[i], &s)) return 0;
        uint32_t next = prb_new_id(&pd_a); new_ids(&s, &next); uint32_t id = s.id;
        put_in(s, at, where); rename_new(id);
        if (ng < 256) got[ng++] = id;
        ref = id; pos = 2;
    }
    if (!pde_commit()) return 0;
    for (int r = 0; r < pd_nrows; r++) { pd_rows[r].sel = 0; for (int k = 0; k < ng; k++) if (pd_rows[r].s->id == got[k]) { pd_rows[r].sel = 1; pd_sel = r; } }
    return 1;
}
static uint32_t paste_ref(void) { uint32_t id; return last_selected(&id) == 1 ? id : 0; }     /* ClipboardPaste FUN_180056140: exactly one, else none */
static int paste(int pos) {
    uint32_t ref = paste_ref();
    if (!can_put(clip, nclp, ref, pos)) return 0;
    cam_msg[0] = 0; pde_undo_mark(3112);
    return geom_end(put_list(clip, nclp, ref, pos));
}
static int paste_any(void) {             /* WM_PASTE FUN_18002f700: on the target, else after, else before */
    uint32_t ref = paste_ref(); static const int o[3] = { 3, 2, 1 };
    for (int k = 0; k < 3; k++) if (can_put(clip, nclp, ref, o[k])) return paste(o[k]);
    return 0;
}
static int remove_selected(int undo_name) {
    uint32_t ids[1024]; int n = 0;
    for (int r = 0; r < pd_nrows && n < 1024; r++) if (pd_rows[r].sel && !under_selected(r)) ids[n++] = pd_rows[r].s->id;
    if (!n) return 0;
    if (undo_name) pde_undo_mark(undo_name);
    while (n--) { PrbStatement s, *h = malloc(sizeof *h); if (!h) abort(); if (take_out(ids[n], &s)) { *h = s; prb_statements_free(h, 1); } else free(h); }
    return pde_commit();
}
/* a drop in the tree (FUN_18005e750): POS from the row (upper third before, middle on, lower third after); COPY = Ctrl. A move removes
   the dragged statements first, so they keep their names */
int pd_drop_ok(int target, int pos) {
    if (target < 0 || target >= pd_nrows || !sel_ok(ok_copy)) return 0;
    for (int r = target; r >= 0; r = parent_row(r)) if (pd_rows[r].sel) return 0;      /* onto itself */
    uint32_t id = pd_rows[target].s->id;
    for (int r = 0; r < pd_nrows; r++) if (pd_rows[r].sel && !under_selected(r)) if (!can_put(pd_rows[r].s, 1, id, pos)) return 0;
    return 1;
}
int pd_drop(int target, int pos, int copy) {
    cam_msg[0] = 0;
    if (!pd_drop_ok(target, pos) || (!copy && !sel_ok(ok_cut))) return 0;
    uint32_t id = pd_rows[target].s->id; PrbStatement *keep = clip, *v; int nk = nclp, n;
    clip = NULL; nclp = 0; clip_take(); v = clip; n = nclp; clip = keep; nclp = nk;
    cam_msg[0] = 0; pde_undo_mark(3109);
    int ok = n > 0 && (copy || remove_selected(0)) && put_list(v, n, id, pos);
    prb_statements_free(v, n);
    return geom_end(ok);
}

/* ---- rename ---- */
int pd_can_rename(void) { uint32_t id; if (last_selected(&id) != 1) return 0; PrbStatement *s = get(id, NULL, NULL); return s && name_type(s->type) != 5; }
int pd_rename(const char *name) {
    uint32_t id; char err[300] = ""; PrbLine *l = pdi_line();
    if (!pd_can_rename() || !l) return 0;
    last_selected(&id); cam_msg[0] = 0; pde_undo_mark(3114);
    if (prb_rename_statement(&l->top, &l->ntop, &pd_a, id, name, err, sizeof err)) { pde_undo_drop(); snprintf(cam_msg, sizeof cam_msg, "%s", err); return 0; }
    return geom_end(pde_commit());
}

/* ---- a G-Code Block's text (the editor pane in the grid's place) ---- */
int pd_gcode_sel(void) { PrbStatement *s = pd_sel >= 0 && pd_sel < pd_nrows ? pd_rows[pd_sel].s : NULL; return s && pd_sel_count() == 1 && s->type == 0x12050000; }
const char *pd_gcode_text(void) { return pd_gcode_sel() && pd_rows[pd_sel].s->gcode_text ? pd_rows[pd_sel].s->gcode_text : ""; }
int pd_gcode_set(const char *t) {
    if (!pd_gcode_sel() || !strcmp(t, pd_gcode_text())) return 0;
    cam_msg[0] = 0; pde_undo_mark(3111);
    PrbStatement *s = pd_rows[pd_sel].s; free(s->gcode_text); s->gcode_text = strdup(t);
    return geom_end(pde_commit());
}

/* ---- commands: mcproberes ids (toolbars) and the tree's context menu ids 2201..2236 ---- */
uint32_t pd_cmd_type(int cmd) {
    static const struct { int c; uint32_t t; } m[] = {
        { 32794, 0x10040000 }, { 32795, 0x10050000 }, { 32796, 0x10060000 }, { 32797, 0x10070000 }, { 32798, 0x11010000 }, { 32822, 0x11020000 },
        { 32799, 0x11030000 }, { 32800, 0x11040000 }, { 32801, 0x12010000 }, { 32802, 0x12030000 }, { 32803, 0x12050000 }, { 32804, 0x14000000 },
        { 32806, 0x12060000 }, { 32808, 0x13000000 }, { 32809, 0x13030000 }, { 32810, 0x13020000 }, { 32811, 0x13070000 }, { 32812, 0x13080000 } };
    for (size_t k = 0; k < sizeof m / sizeof *m; k++) if (m[k].c == cmd) return m[k].t;
    return 0;
}
int pd_cmd_enabled(int cmd) {
    if (!show_probedlg) return 0;
    uint32_t id, t = pd_cmd_type(cmd); int n = last_selected(&id);
    switch (cmd) {
    case 32783: return nun > 0;
    case 32784: return nre > 0;
    case 32785: case 2201: return sel_ok(ok_cut);
    case 32786: case 2202: return sel_ok(ok_copy);
    case 32787: return can_put(clip, nclp, paste_ref(), 3) || can_put(clip, nclp, paste_ref(), 2) || can_put(clip, nclp, paste_ref(), 1);
    case 2203: return can_put(clip, nclp, paste_ref(), 3) || can_put(clip, nclp, paste_ref(), 1);
    case 2204: return can_put(clip, nclp, paste_ref(), 1);
    case 2205: return can_put(clip, nclp, paste_ref(), 2);
    case 2206: return can_put(clip, nclp, paste_ref(), 3);
    case 2200: return pd_stmt_can();
    case 2207: return sel_ok(ok_del);
    case 2208: return pd_can_rename();
    case 2210: return pd_nrows > 0;
    case 32791: case 32792: case 32793: case 32815: return prb_new_statement_known(0x10010000);
    case 32813: return 1;                                   /* Configure */
    case 32809: case 32810: { PrbStatement *s = n == 1 ? get(id, NULL, NULL) : NULL; return s && s->type == 0x13010000; }   /* FUN_18000ad00 */
    default: return t && prb_new_statement_known(t);
    }
}
int pd_cmd(int cmd) {
    if (!pd_cmd_enabled(cmd)) { snprintf(cam_msg, sizeof cam_msg, "command %d is not available here", cmd); return 0; }
    cam_msg[0] = 0;
    switch (cmd) {
    case 32783: return undo_step(un, &nun, re, &nre);
    case 32784: return undo_step(re, &nre, un, &nun);
    case 32785: case 2201: return clip_take() && geom_end(remove_selected(3108));
    case 32786: case 2202: return clip_take() > 0;
    case 32787: case 2203: return paste_any();
    case 2204: return paste(1);
    case 2205: return paste(2);
    case 2206: return paste(3);
    case 2200: return pd_stmt_open();
    case 2207: return geom_end(remove_selected(3126));
    case 2210: for (int r = 0; r < pd_nrows; r++) pd_rows[r].sel = 1; pd_sel = pd_nrows - 1; return 1;
    case 32791: case 32792: case 32793: case 32815: return pd_pick_cmd(cmd);
    case 32813: probecfg_open(); return 1;
    default: return pd_insert(pd_cmd_type(cmd));
    }
}
/* Select All > a type (menu 2211 Cycles, then one item per type) */
int pd_select_type(uint32_t type) {
    int n = 0; for (int r = 0; r < pd_nrows; r++) { pd_rows[r].sel = pd_rows[r].s->type == type; if (pd_rows[r].sel) { pd_sel = r; n++; } }
    if (!n) pd_sel = -1;
    return n;
}

/* ---- steps ---- */
int pd_step(const char *s, const char *arg) {
#define IS(x) (!strcmp(s, x))
    int ok = 1;
    if (probedb_step(s, arg) || pdi_sel_step(s, arg)) return 1;
    if (IS("pdcs") && arg) { const char *e = strchr(arg, '='); if (e && !pd_cs_set((uint32_t)strtoul(arg, NULL, 16), e + 1)) printf("    pdcs refused: %s\n", cam_msg); return 1; }
    if (IS("pdtol") && arg) { const char *e = strchr(arg, '='); if (e && !pd_tol_mark((uint32_t)strtoul(arg, NULL, 16), atoi(e + 1), strchr(e, ',') ? atoi(strchr(e, ',') + 1) : 0)) printf("    pdtol refused: %s\n", cam_msg); return 1; }
    if (IS("pdgrid")) { pd_grid_dump(); return 1; }
    if (!arg) return 0;
    if (!show_probedlg) { printf("    probedlg closed\n"); return 1; }
    double v[6];
    if (pd_pick_step(s, arg)) return 1;
    if (IS("pdcmd")) ok = pd_cmd(atoi(arg));
    else if (IS("pdins")) ok = pd_insert((uint32_t)strtoul(arg, NULL, 16));
    else if (IS("pdren")) ok = pd_rename(arg);
    else if (IS("pdtype")) ok = pd_select_type((uint32_t)strtoul(arg, NULL, 16)) > 0;
    else if (IS("pdcat")) pd_cat_toggle((uint32_t)strtoul(arg, NULL, 16));
    else if (IS("pdgc")) {
        char t[2000]; size_t n = 0;                     /* "\\n" in the step = a line end */
        for (const char *c = arg; *c && n + 3 < sizeof t; c++) if (c[0] == '\\' && c[1] == 'n') { t[n++] = '\r'; t[n++] = '\n'; c++; } else t[n++] = *c;
        t[n] = 0; ok = pd_gcode_set(t); }
    else if (IS("pddrop")) { int r = -1, p = 0; sscanf(arg, "%d,%d", &r, &p); ok = pd_drop(r, p, strstr(arg, "copy") != NULL); }
    else if (IS("pdpt")) ok = sscanf(arg, "%lf,%lf,%lf", v, v + 1, v + 2) == 3 && pd_insert_point(v);
    else if (IS("pdln")) ok = sscanf(arg, "%lf,%lf,%lf,%lf,%lf,%lf", v, v + 1, v + 2, v + 3, v + 4, v + 5) == 6 && pd_insert_line(v, v + 3);
    else if (IS("pdarc")) ok = sscanf(arg, "%lf,%lf,%lf,%lf,%lf,%lf", v, v + 1, v + 2, v + 3, v + 4, v + 5) == 6 && pd_insert_arc(v, v[3], v[4] * M_PI / 180, v[5] * M_PI / 180);
    else return 0;
    if (!ok) printf("    %s refused: %s\n", s, cam_msg);
    return 1;
#undef IS
}
