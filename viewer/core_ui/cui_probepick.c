/* cui_probepick.c - the graphics picks of the Probing dialog (CMCProbeDlg, mcprobe.dll; formats/probe_dialog.md 3). The dialog is hidden
   while a pick runs (AfxSuspendWindow / AfxResumeWindow: pd_pick != 0, read by the Qt side).
   - toolbar Point  FUN_18000c7e0(0x802b): get_event in a loop until Enter: point entities, or AutoCursor positions, each stored as a point
     entity (store_ent, current colour); then one Point statement per picked point.
   - toolbar Line / Circle  FUN_18000bf80 / FUN_18000bf00: select_ents("Select", mask 2 / 4) until Enter; then one statement per entity
     (FUN_1800101e0, which takes the points, lines and arcs of the selection, mask 0x10007).
   - toolbar Select Solid Edge  FUN_18000c7e0(0xc00a): solid edges, turned into curves (sld_convert_tag_to_edges); lines and arcs give statements.
   - the "..." of a row  FUN_18000f6a0: FUN_1800097a0 two points -> their distance (a Web-Pocket's 0x23), FUN_180009b30 one point (every
     POSITION / VECTOR row but a Circle's centre), FUN_180009ef0 an arc (a Circle's 2 / 0x23: diameter and centre) or a point (props 8, 0x11). */
#include "cui_probe_int.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int pd_pick;
static int *got, ngot, cgot; static uint32_t pk_prop; static double pk_a[3];

static void prompt(void) {
    cam_msg[0] = 0;
    const char *t = pd_pick == PD_PICK_POINTS ? "Select Point" : pd_pick == PD_PICK_EDGES ? "Select Solid Edge Arc/Line"     /* mcproberes 32814 / 32815 */
                  : pd_pick == PD_PICK_LINES || pd_pick == PD_PICK_ARCS ? "Select" : pd_pick == PD_PICK_ARC1 ? "Select Arc" : "Select Point";   /* 129, 152 */
    if (pd_pick) snprintf(cam_msg, sizeof cam_msg, "%s", t);
}
static void start(int kind) { pd_pick = kind; ngot = 0; prompt(); overlay_dirty = 1; }
static void add(int e) { if (ngot == cgot) { cgot = cgot ? 2 * cgot : 32; got = realloc(got, sizeof *got * (size_t)cgot); if (!got) abort(); } got[ngot++] = e; }

/* the statements of the picked entities, one undo group each */
static int ents_to_statements(const int *v, int n) {
    int made = 0;
    for (int i = 0; i < n; i++) {
        if (v[i] < 0 || v[i] >= F.nents) continue;
        const Ent *e = &F.ents[v[i]]; double a[3] = { e->a.x, e->a.y, e->a.z }, b[3] = { e->b.x, e->b.y, e->b.z }, c[3] = { e->c.x, e->c.y, e->c.z };
        int ok = e->type == E_POINT ? pd_insert_point(a) : e->type == E_LINE ? pd_insert_line(a, b) : e->type == E_ARC ? pd_insert_arc(c, e->r, e->a0, e->sw) : 0;
        if (e->type != E_POINT && e->type != E_LINE && e->type != E_ARC) continue;
        if (!ok) return made;
        made++;
    }
    return made;
}
/* the selection of the drawing when the dialog opens (OnInitDialog's FUN_1800101e0: select_ents mode 3) */
int pdi_from_selection(void) {
    int *v = NULL, n = nselected > 0 ? sel_list(&v, 0) : 0, m = 0;
    for (int i = 0; i < n; i++) { int t = F.ents[v[i]].type; if (t == E_POINT || t == E_LINE || t == E_ARC) v[m++] = v[i]; }
    if (m) { sel_clear(); overlay_dirty = 1; m = ents_to_statements(v, m); }
    free(v); return m;
}

/* the toolbar commands that pick; 1 = the command is one of them */
int pd_pick_cmd(int cmd) {
    int k = cmd == 32791 ? PD_PICK_POINTS : cmd == 32792 ? PD_PICK_LINES : cmd == 32793 ? PD_PICK_ARCS : cmd == 32815 ? PD_PICK_EDGES : 0;
    if (!k) return 0;
    sel_clear(); start(k); return 1;
}
/* the "..." of the grid's property PID. What the click does, 0 = nothing decoded for it (FUN_18000f6a0's order of tests) */
static int ext_kind(uint32_t pid) {
    if (pd_sel < 0 || pd_sel >= pd_nrows) return 0;
    uint32_t t = pd_rows[pd_sel].s->type; int dt = 0;
    for (int k = 0; k < pd_rows[pd_sel].s->nprops; k++) if (pd_rows[pd_sel].s->props[k].id == pid) dt = pd_rows[pd_sel].s->props[k].type;
    if (t == 0x10070000 && pid == 0x23) return PD_PICK_DIST1;
    if (dt == 8 || dt == 14) { if (t != 0x10030000 || pid != 2) return PD_PICK_POS; }
    else if (dt != 2) return 0;                             /* Cycle 9: the probe's tool dialog; the others: the grid's own "..." action */
    if (pid == 2 || pid == 0x23) return PD_PICK_ARC1;
    if (pid == 8 || pid == 0x11) return PD_PICK_Z;
    return 0;                                               /* DoCAMScalarPick's assert */
}
static int is_probe_row(uint32_t pid) { return pd_sel >= 0 && pd_sel < pd_nrows && ((pd_rows[pd_sel].s->type == 0x12010000 && pid == 9) || (pd_rows[pd_sel].s->type == 0x14000000 && pid == 1)); }   /* PP_pvwProgViewer FUN_18007e440 -> FUN_180075d40 */
/* the coordinate system rows: "..." opens IprgCSManager::ShowSelectionDlg (PP_resResources_EN dialog 2134) and the name goes to the hidden
   property beside the shown one, of every selected statement; undo group string 3107 (PP_pvwProgViewer FUN_18007e440 l.74098-74118,
   FUN_180076230): Cycle 0x29 -> 0x28, Update 0x1e -> 0x1d and 0x20 -> 0x1f, Calibration 0x1d -> 0x1c. 0 = another row */
uint32_t pd_cs_prop(uint32_t pid) {
    uint32_t t = pd_sel >= 0 && pd_sel < pd_nrows ? pd_rows[pd_sel].s->type : 0;
    return t == 0x12010000 && pid == 0x29 ? 0x28 : t == 0x12030000 && pid == 0x1e ? 0x1d : t == 0x12030000 && pid == 0x20 ? 0x1f : t == 0x14000000 && pid == 0x1d ? 0x1c : 0;
}
/* the systems: Mastercam gives its planes to the CS manager (CProbeInterface::UpdateWcs @18001a4b0) */
int pd_cs_count(void) { int ids[512]; return planes_row_ids(ids, 512); }
const char *pd_cs_name(int i) { int ids[512], n = planes_row_ids(ids, 512); return i >= 0 && i < n ? plane_name(ids[i]) : ""; }
const char *pd_cs_now(uint32_t pid) { uint32_t q = pd_cs_prop(pid); if (q) for (int i = 0; i < pd_rows[pd_sel].s->nprops; i++) if (pd_rows[pd_sel].s->props[i].id == q) return pd_rows[pd_sel].s->props[i].str ? pd_rows[pd_sel].s->props[i].str : ""; return ""; }
int pd_cs_set(uint32_t pid, const char *name) {
    uint32_t q = pd_cs_prop(pid); int n = 0, known = 0; if (!q) { snprintf(cam_msg, sizeof cam_msg, "property 0x%x is no coordinate system", pid); return 0; }
    for (int i = 0; i < pd_cs_count(); i++) known |= !strcmp(pd_cs_name(i), name);
    if (!known) { snprintf(cam_msg, sizeof cam_msg, "no coordinate system \"%s\"", name); return 0; }
    pde_undo_mark(3107);
    for (int r = 0; r < pd_nrows; r++) if (pd_rows[r].sel) for (int i = 0; i < pd_rows[r].s->nprops; i++) if (pd_rows[r].s->props[i].id == q) { prb_prop_set_string(&pd_rows[r].s->props[i], name); n++; }
    if (!n) { pde_undo_drop(); return 0; }
    pde_undo_done(); cam_msg[0] = 0; pdi_load_step(); return 1;
}
int pd_ext_enabled(uint32_t pid) { return show_probedlg && (is_probe_row(pid) || pd_cs_prop(pid) || ext_kind(pid) != 0); }
int pd_ext(uint32_t pid) {
    if (show_probedlg && is_probe_row(pid)) return probedb_open();          /* CProbeInterface::ShowToolDialog */
    int k = show_probedlg ? ext_kind(pid) : 0; if (!k) { snprintf(cam_msg, sizeof cam_msg, "no pick for property 0x%x", pid); return 0; }
    if (k == PD_PICK_ARC1) sel_clear();
    pk_prop = pid; start(k); return 1;
}

static void finish(void) { pd_pick = 0; ngot = 0; cam_msg[0] = 0; overlay_dirty = 1; }
int pd_pick_is_point(void) { return pd_pick == PD_PICK_POINTS || pd_pick == PD_PICK_POS || pd_pick == PD_PICK_Z || pd_pick == PD_PICK_DIST1 || pd_pick == PD_PICK_DIST2; }
/* an AutoCursor position (world) */
int pd_pick_point(const double w[3]) {
    switch (pd_pick) {
    case PD_PICK_POINTS: {
        V3 q = { w[0], w[1], w[2] }, z = { 0, 0, 0 }; int from = F.nents, e = mcam_new_ent(&F, E_POINT, q, q, z, 0, 0, 0, geo_level, geo_color);
        if (e < 0) return 0;
        undo_ents_added(from); doc_dirty = 1; scene_reupload(); add(e); return 1; }
    case PD_PICK_POS: { uint32_t p = pk_prop; finish(); return pdi_set_position(p, w); }
    case PD_PICK_Z: { uint32_t p = pk_prop; finish();
        /* DEVIATION from Mastercam (user decision PRB-34): the z of the picked point in the statement's coordinate system. Mastercam's
           FUN_180009ef0 (asm 0x18000a024-0x18000a085, 0x18000a314-0x18000a34d) reads the picked z, but stores the z of the (0,0,0) it
           transforms into that system: the picked point is never used */
        return pdi_set_origin_z(p, w); }
    case PD_PICK_DIST1: memcpy(pk_a, w, sizeof pk_a); pd_pick = PD_PICK_DIST2; prompt(); return 1;
    case PD_PICK_DIST2: { uint32_t p = pk_prop; finish(); double d = 0; for (int k = 0; k < 3; k++) d += (w[k] - pk_a[k]) * (w[k] - pk_a[k]);
        char t[64]; prb_number(t, sizeof t, sqrt(d), 4); return pd_set_prop(p, t); }
    }
    return 0;
}
int pd_pick_ent(int e) {
    if (e < 0 || e >= F.nents) return 0;
    int t = F.ents[e].type;
    if (pd_pick == PD_PICK_POINTS && t == E_POINT) { add(e); return 1; }
    if ((pd_pick == PD_PICK_LINES && t == E_LINE) || (pd_pick == PD_PICK_ARCS && t == E_ARC)) { sel_toggle(e); overlay_dirty = 1; return 1; }
    if (pd_pick == PD_PICK_ARC1 && t == E_ARC) { finish(); const Ent *a = &F.ents[e]; double c[3] = { a->c.x, a->c.y, a->c.z }; return pdi_set_arc(c, a->r); }
    return 0;
}
/* the click in the graphics; WX WY GZ: the view ray's point on the construction plane */
void pd_pick_click(float mx, float my, double wx, double wy, double gz) {
    if (pd_pick == PD_PICK_LINES || pd_pick == PD_PICK_ARCS || pd_pick == PD_PICK_ARC1) {
        int old = pick_type_mask; pick_type_mask = 1 << (pd_pick == PD_PICK_LINES ? E_LINE : E_ARC); int e = pick_entity(mx, my); pick_type_mask = old;
        pd_pick_ent(e); return; }
    if (pd_pick == PD_PICK_EDGES) {
        int si, ei, from = F.nents; char m[200] = ""; if (!ce_pick_edge(mx, my, &si, &ei)) return;
        if (!ce_sld_edge_one(si, ei, geo_level, geo_color, m, sizeof m)) { snprintf(cam_msg, sizeof cam_msg, "%s", m); return; }
        for (int e = from; e < F.nents; e++) add(e);
        undo_ents_added(from); doc_dirty = 1; scene_reupload(); return; }
    V3 p = { wx, wy, gz };
    if (!geo_snap(&p, NULL, -1, 0) && !geo_cursor_on_plane(&p)) { snprintf(cam_msg, sizeof cam_msg, "No point: pick a snapped point in this view"); return; }   /* as st_pick_click */
    double w[3] = { p.x, p.y, p.z };
    if (pd_pick_point(w)) return;
}
/* Enter (OK = 1) / Esc (0). The point and edge loop ends with Enter only with what was picked; select_ents' Esc gives nothing */
int pd_pick_end(int ok) {
    int k = pd_pick, n = 0; if (!k) return 0;
    int *v = NULL, m = 0;
    if (k == PD_PICK_LINES || k == PD_PICK_ARCS) { if (ok) m = nselected > 0 ? sel_list(&v, 0) : 0; sel_clear(); }
    else if (k == PD_PICK_POINTS || k == PD_PICK_EDGES) { if (ok && ngot) { v = malloc(sizeof *v * (size_t)ngot); if (!v) abort(); memcpy(v, got, sizeof *v * (size_t)ngot); m = ngot; } }
    finish();                                                /* Esc leaves the value alone: DEVIATION (PRB-34), Mastercam's FUN_180009ef0 also writes after a
                                                               cancelled pick (the arc's diameter 0, the z of the origin) */
    if (m) n = ents_to_statements(v, m);
    free(v);
    return n;
}
int pd_pick_step(const char *s, const char *arg) {
    double v[3]; int ok = 1;
    if (!strcmp(s, "pdext")) ok = pd_ext((uint32_t)strtoul(arg, NULL, 16));
    else if (!strcmp(s, "pdpickpt")) ok = pd_pick_is_point() && sscanf(arg, "%lf,%lf,%lf", v, v + 1, v + 2) == 3 && pd_pick_point(v);
    else if (!strcmp(s, "pdpickent")) ok = pd_pick_ent(atoi(arg) - 1);
    else if (!strcmp(s, "pdpickat")) { float x = 0, y = 0; sscanf(arg, "%f,%f", &x, &y); pd_pick_click(x, y, 0, 0, 0); }
    else if (!strcmp(s, "pdpickend")) ok = pd_pick_end(atoi(arg)) > 0 || !atoi(arg);
    else return 0;
    if (!ok) printf("    %s refused: %s\n", s, cam_msg);
    printf("    pdpick %d picked %d msg '%s'\n", pd_pick, ngot, cam_msg);
    return 1;
}
