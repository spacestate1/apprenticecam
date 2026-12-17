/* cui_probenew.c - a NEW Probe operation (opcode 150): Toolpaths > Utilities > Probe (formats/probe_newop.md).
 *
 * mcprobe probe_interface @180003940 (~/mastercam-re/work/probe/dump/mcprobe_all.c l.2400-2690): init_operation(op, 0x96, 1, ok) ->
 * the op's tool (op +0x544 = a slot with a main tool: no tool dialog, else ShowToolDialog, the 0x288-byte block copied to op +0x2e0)
 * -> operation_manager(op, 2, .., ok): the op is in the list -> edit_operation (RunProbeDialog) -> Cancel, or bnci_regenerate == 0:
 * OMdeleteOperation. The record: viewer/probe_newop.c; the dialog: cui_probe.c (it calls probenew_is / _ok / _cancel below).
 *
 * The menu item is live (PRB-8, user decision 2026-12-16); no Mastercam 2017 reference part exists yet.
 * Ours: the op is in the list already while "Select probe" asks for a new op's tool (the Probing dialog stays hidden until it closes). */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../platform.h"   /* strcasecmp */
#include "core_ui.h"
#include "../probe_data.h"
#include "../probe_newop.h"
#include "../fbm_op.h"
#include "../cam_xformop.h"
#include "../lathe_axis.h"
#include "../mcam_saveops.h"
#include "../paths.h"
#include "../mp/wo_node.inc"
typedef struct { WoNode *map; int nmap; WoNode *vec; int nvec; int allow_conflicts; } WoUtil;
#include "../mp/wo_map.inc"

extern PrbArchive pd_a;                  /* cui_probe.c: the open dialog's program record */
#define REC 0x2938u
static int32_t pn_op;                    /* the id of the op whose first dialog is open, 0 none */
static uint8_t *pn_body; static uint32_t pn_n; static int pn_edited, pn_tool = -1, pn_step;   /* PN_STEP: "Select probe" of the tool step is open; the program record before it; the tool it added */
static char pt_name[200];                /* the probe chosen in "Select probe" while the dialog is open (probe_tool_choose) */
static int32_t pn_arrow;                 /* the op the insert arrow stands after, 0 = the end */

int probenew_is(int i) { return pn_op && i >= 0 && i < F.nops && F.ops[i].id == pn_op; }
/* MoveInsertItem(op, 1) (cui_grpprops.c mg_arrow_after_op): a row under op I clicked. Only a new Probe op uses the place here; the other
   new operations still go to the end of the list */
void probenew_arrow(int i) { pn_arrow = i >= 0 && i < F.nops ? F.ops[i].id : 0; }
void probenew_reset(void) { pdb_selected_reset(); pn_step = 0; pt_name[0] = 0; pn_op = 0; pn_arrow = 0; pn_tool = -1; free(pn_body); pn_body = NULL; pn_n = 0; }

static int32_t ri(const uint8_t *p) { int32_t v; memcpy(&v, p, 4); return v; }
static int camop_at(int i) { for (int j = 0; j < ncamops; j++) if (camops[j]->op_index == i) return j; return -1; }

/* MastercamPlanes::GetMatchingWorkOffset(matrix, origin, 0) @1802b6290 (decomp/mastercam_opviews_init.c): BuildWorkOffsetMap @1802afe90 with
   flags 7, matching mode 1, conflicts allowed (l.318-330) = the planes, then the operations' Tplane views in id order (MapAddOperations
   @1804486a0, op +0x602 >= 0), then WorkOffsetUtil::GetMatchingWorkOffset. Its third source, the operations' stored NCI (MapAddNci), is
   not added: such a node has the number of its op's view, which is in the map already */
static int match_wo(const double m[9], const double o[3], void *ctx) {
    (void)ctx;
    WoUtil u; memset(&u, 0, sizeof u); u.allow_conflicts = 1;
    static XfPlane pl[512]; int np = xfop_planes_fn ? xfop_planes_fn(pl, 512) : 0;
    for (int k = 0; k < np; k++) if (pl[k].w >= 0) {
        WoNode n; memset(&n, 0, sizeof n); n.kind = 4; n.w = pl[k].w; n.how = 1;
        memcpy(n.m, pl[k].m, sizeof n.m); n.mtol[0] = n.mtol[1] = n.mtol[2] = P3D_TOL; n.mbad = wo_m_bad(n.m); memcpy(n.o, pl[k].o, sizeof n.o); n.otol = P3D_TOL;
        n.conflict = wo_conflict(&u, &n); wo_map_put(&u, &n);
    }
    for (int last = 0;;) {
        int b = -1; for (int i = 0; i < F.nops; i++) if (F.ops[i].id > last && (b < 0 || F.ops[i].id < F.ops[b].id)) b = i;
        if (b < 0) break;
        last = F.ops[b].id;
        static uint8_t r[REC]; int j = camop_at(b), oc = F.ops[b].opcode;
        if (j >= 0) { memset(r, 0, sizeof r); cam_planes_to_record(r, &camops[j]->p); }
        else if (F.ops[b].raw && F.ops[b].raw_n >= 0x700 && oc != 0 && oc != 0x11 && oc != 0x2f && oc != 0x65 && oc != 4 && oc != 0x50 && oc != 0x6c && oc != 0x9a) memcpy(r, F.ops[b].raw, 0x700);   /* op_has_no_view */
        else continue;
        int16_t w; memcpy(&w, r + 0x66a, 2); if (w < 0) continue;
        WoNode n; memset(&n, 0, sizeof n); n.kind = 2; n.w = w; n.how = 1; n.opid = last; n.mg = cui_mg_op_machine(b);
        if (n.mg < 1) continue;
        memcpy(n.m, r + 0x5e0, sizeof n.m); n.mtol[0] = n.mtol[1] = n.mtol[2] = P3D_TOL; n.mbad = wo_m_bad(n.m); memcpy(n.o, r + 0x628, sizeof n.o); n.otol = P3D_TOL;
        n.conflict = wo_conflict(&u, &n); wo_map_put(&u, &n);
    }
    WoNode q; memset(&q, 0, sizeof q); memcpy(q.m, m, sizeof q.m); q.mtol[0] = q.mtol[1] = q.mtol[2] = P3D_TOL; q.mbad = wo_m_bad(q.m); memcpy(q.o, o, sizeof q.o); q.otol = P3D_TOL;
    int w = wo_matching(&u, &q, 0, 0);
    free(u.map); free(u.vec);
    return w;
}

/* the probe database of the program: the PROBE_DATA record's, else the one CProbeInterface::InitAndLoadPrbDB @180015530 loads:
   <shared>\common\PROBEDATA\Probe Database\ProbeDatabase 2.1.RenPD */
static uint8_t *default_db(uint32_t *n) {
    char p[1200]; if (!site_file(p, sizeof p, "shared", "common/PROBEDATA/Probe Database/ProbeDatabase 2.1.RenPD")) return NULL;
    FILE *f = fopen(p, "rb"); if (!f) return NULL;
    uint8_t *b = malloc(1 << 20); size_t k = fread(b, 1, 1 << 20, f); fclose(f);
    if (!k || k == 1 << 20) { free(b); return NULL; }
    *n = (uint32_t)k; return b;
}
static int refuse(const char *why) { snprintf(cam_msg, sizeof cam_msg, "Probe: %s", why); cui_message("Probe", "apprenticeCAM: the operation was not made - %s", why); return 0; }
static uint8_t *u16_of(const char *t, uint32_t *n) {   /* (ASCII: an op text without statements) */
    size_t k = strlen(t); uint8_t *b = calloc(k ? k : 1, 2); for (size_t i = 0; i < k; i++) b[2 * i] = (uint8_t)t[i]; *n = (uint32_t)(2 * k); return b;
}

/* the PROBE_DATA body (u32 count, per op {u32 id, u32 length, text}, u32 length + the database, rest) with op ID's text = T; appended when
   the body has no such op. Every other byte is kept */
static uint8_t *raw_put(const uint8_t *body, uint32_t n, int32_t id, const uint8_t *t, uint32_t tn, size_t *out) {
    uint8_t *b = malloc((size_t)n + tn + 8); size_t o = 4, w = 4; int32_t cnt = ri(body); int hit = 0; uint32_t uid = (uint32_t)id;
    for (int32_t k = 0; k < cnt; k++) {
        uint32_t l = (uint32_t)ri(body + o + 4);
        if (ri(body + o) == id) { memcpy(b + w, &uid, 4); memcpy(b + w + 4, &tn, 4); memcpy(b + w + 8, t, tn); w += 8 + tn; hit = 1; }
        else { memcpy(b + w, body + o, 8 + l); w += 8 + l; }
        o += 8 + l;
    }
    if (!hit) { memcpy(b + w, &uid, 4); memcpy(b + w + 4, &tn, 4); memcpy(b + w + 8, t, tn); w += 8 + tn; cnt++; }
    memcpy(b, &cnt, 4); memcpy(b + w, body + o, n - o); *out = w + (n - o);
    return b;
}
int probenew_open(void) {
    if (show_probedlg) return 0;
    mg_first_op();                                       /* InitOperation's SetDefaultOperationGroup -> OMgetActiveGroup(1) */
    if (!loaded) return 0;
    if (!F.mach_ok || !F.ctl_ok) return refuse("the machine group's machine / control was not read");
    if (F.mach_type != 1 && F.mach_type != 3) return refuse("the active machine group is not a mill or router group");   /* the Mill / Router popups only (opmanager_menu.md) */
    char err[300] = "";
    PrbArchive a; memset(&a, 0, sizeof a);
    if (F.probe_body) { if (prb_archive_parse(F.probe_body, F.probe_n, &a, err, sizeof err)) return refuse(err); }
    else if (!(a.db = default_db(&a.ndb))) return refuse("the probe database \"ProbeDatabase 2.1.RenPD\" was not found in the shared folder");
    int tp = mg_new_op_tp(); if (tp <= 0) for (int k = 0; k < F.nlgrp && tp <= 0; k++) if (F.lgrp[k].parent != 0) tp = F.lgrp[k].id;

    PrbNewopIn in; memset(&in, 0, sizeof in);
    int metric = mcam_is_metric(&F); char v[32] = "";
    in.chain_tol = cfg_chain_tol; in.metric = metric;
    mcam_config_value(metric, 17028, v, sizeof v); in.cfg17028 = !(v[0] == 'n' || v[0] == 'N');
    int pp = -1, pa = -1, st = 0, s96 = 0;
    for (int i = 0; i < F.nops; i++) {
        if (camop_at(i) >= 0 || !F.ops[i].raw || F.ops[i].raw_n < REC) continue;
        if (F.ops[i].opcode == 150 && cui_mg_op_machine(i) == F.grp_id && (pp < 0 || F.ops[i].id > F.ops[pp].id)) pp = i;   /* list_op_get_prev @1801be800: the highest id of the opcode in the machine group */
        if (pa < 0 || F.ops[i].id > F.ops[pa].id) pa = i;
        st++; s96 |= F.ops[i].raw[0x68 + 0x96] != 0;
    }
    if (pp >= 0) in.prev_probe = F.ops[pp].raw + 0x68;
    if (pa >= 0) in.prev_any = F.ops[pa].raw + 0x68;
    in.list_empty = F.nops == 0; in.list_any96 = F.nops > 0 && (s96 || !st);   /* (an op made here has it: the first op of a list sets it) */
    in.op_id = xfop_new_id(); in.group_id = tp; in.mgroup_id = F.grp_id;
    in.machine_type = F.mach_type; in.ctrl_tool_chg = F.ctl_prm.ok ? F.ctl_prm.tool[0].home : -1;
    in.have_ctl = 1; in.grp_prog = F.grp_prog; in.seq_start = F.ctl_seq[0]; in.seq_inc = F.ctl_seq[1]; in.comp9 = F.ctl_prm.ok ? F.ctl_prm.comp9 : -1;
    in.have_tcp = la_tool_chg_pos(&F, F.grp_id, in.prev_probe && in.cfg17028 ? ri(in.prev_probe + 0x11bc) : 0, metric, in.tool_chg, err, sizeof err) != 0;
    if (!in.have_tcp && !(in.prev_probe && in.cfg17028)) { prb_archive_free(&a); char w[400]; snprintf(w, sizeof w, "the machine's tool change position was not read (%s)", err); return refuse(w); }

    /* the tool: kept when the op's slot (a copied op's) holds a tool, else "Select probe" below */
    int have = 0; PrbDbProbe pr;
    if (in.prev_probe && in.cfg17028) for (int k = 0; k < F.ntools; k++) have |= F.tools[k].slot > 0 && F.tools[k].slot == ri(in.prev_probe + 0x544);
    if (!have) {
        if (prb_db_probe(a.db, a.ndb, NULL, &pr, err, sizeof err)) { prb_archive_free(&a); return refuse(err); }
    }
    uint8_t *raw = calloc(1, REC), *op = raw + 0x68;
    prb_newop_op(op, &in);
    pn_tool = -1; pn_step = 0;
    static CamParams cp; memset(&cp, 0, sizeof cp); cp.wofs_manual = 1;
    planes_set_active(&cp); cp.wofs = plane_work_offset(plane_active[1]); cp.cwofs = plane_work_offset(plane_active[0]); cp.wwofs = plane_work_offset(plane_active[3]);
    static uint8_t vr[REC]; cam_planes_to_record(vr, &cp);
    prb_newop_planes(op, vr + 0x5d8, match_wo, NULL);
    op[0x95] = 1;                                        /* edit_operation: selected */
    int32_t mg = F.grp_id; memcpy(op + 0x554, &mg, 4); memcpy(raw + 0x5bc, &mg, 4);

    /* operation_manager(op, 2): AddListAndInit @180905b70 at the insert arrow; the arrow then stands after the new op */
    int id = in.op_id, at = F.nops, k = -1;
    for (int i = 0; i < F.nops; i++) if (pn_arrow && F.ops[i].id == pn_arrow) k = i;
    if (k >= 0 && cui_mg_op_group(k) == tp) at = k + 1;
    else { for (int i = 0; i < F.nops; i++) if (cui_mg_op_group(i) == tp) at = i + 1; }
    int n = xfop_append_made(id, raw);
    F.ops[n].tool = ri(op + PRB_TOOLBLK);
    if (at < n) { mcam_move_op(&F, n, at); for (int j = 0; j < ncamops; j++) if (camops[j]->op_index >= at) camops[j]->op_index++; }
    else at = n;

    /* its program: empty (SetCurrentOperationNum(op id) with no statement) */
    pn_op = id; pn_body = F.probe_body; pn_n = F.probe_n; pn_edited = F.probe_edited;
    uint8_t *base = F.probe_body; uint32_t basen = F.probe_n;
    if (!base) { basen = 8 + a.ndb; base = calloc(1, basen); memcpy(base + 4, &a.ndb, 4); memcpy(base + 8, a.db, a.ndb); }   /* no op yet: the database only */
    char *t = prb_new_op_text(NULL, 0); uint32_t tn = 0; uint8_t *tu = u16_of(t ? t : "", &tn); free(t);
    size_t bn = 0; uint8_t *b = raw_put(base, basen, id, tu, tn, &bn); free(tu); if (base != pn_body) free(base);
    F.probe_body = b; F.probe_n = (uint32_t)bn; F.probe_edited = 1;
    prb_archive_free(&a);
    msel_owner = -9; sel = at;
    if (!probedlg_open(at)) { char w[300]; snprintf(w, sizeof w, "%s", cam_msg); probenew_cancel(); return refuse(w); }
    if (!have) { pn_step = 1; if (!probedb_open()) { char w[300]; snprintf(w, sizeof w, "%s", cam_msg); pn_step = 0; probedlg_cancel(); return refuse(w); } }
    return 1;
}
/* the tool step of a new op (probe_interface l.2605-2640): ShowToolDialog on a zeroed tool; its result is not tested, the tool's first
   0x288 bytes go into the op. NAME = the probe chosen: the op's tool is made from it; NULL (Cancel): the op has no tool. (Mastercam: none either
   when the probe was the selected one already; ours gives its tool then too: approved deviation PRB-37) */
int probenew_tool_step(void) { return pn_step; }
int probenew_tool_done(const char *name) {
    int i = pd_op, ok = 1; if (!pn_step) return 0;
    if (!probenew_is(i) || !F.ops[i].raw) { pn_step = 0; return 0; }
    size_t bn; uint8_t *b = prb_archive_build(&pd_a, &bn); free(F.probe_body); F.probe_body = b; F.probe_n = (uint32_t)bn; F.probe_edited = 1;   /* (the database as "Select probe" left it) */
    if (name) { char err[300] = ""; probe_tool_choose(name); ok = probe_tool_follow(i, err, sizeof err); pt_name[0] = 0; if (!ok) snprintf(cam_msg, sizeof cam_msg, "%s", err); }
    if (!name || !ok) { memset(F.ops[i].raw + 0x68 + PRB_TOOLBLK, 0, PRB_TOOLBLK_N); F.ops[i].tool = 0; F.ops[i].slot = 0;
        int32_t mg = cui_mg_op_machine(i) > 0 ? cui_mg_op_machine(i) : F.grp_id; memcpy(F.ops[i].raw + 0x68 + 0x554, &mg, 4); }   /* ours: its machine group stays (Mastercam zeroes it with the block; who sets it again: NOT FOUND) */
    pn_step = 0; return ok;
}
/* ---- the op's tool follows the probe (ShowToolDialog @180019050, mcprobe_all.c l.16830-17480, from the dialog's "Select probe" = the Cycle's
   property 9, FUN_18000f6a0 l.10571-10660): the name chosen equal to the current probe's (_wcsicmp, l.16842) -> nothing (ours: the op's tool all the same when it has another one or none, PRB-37); else the op's tool block as the
   base (l.17065) with the probe's values, the tool system's tool of that name (_mbscmp) or a new one, its old-format block back into the
   dialog's tool (dialog +0x18d0) and at OK into the op. Called by "Select probe" OK with the name; used at the Probing dialog's OK, dropped by Cancel */
void probe_tool_choose(const char *probe) { snprintf(pt_name, sizeof pt_name, "%s", probe ? probe : ""); }
/* the choice waiting for the dialog's OK would change op I's tool */
int probe_tool_waits(int i) {
    if (!pt_name[0] || i < 0 || i >= F.nops || F.ops[i].opcode != 150 || !F.ops[i].raw || F.ops[i].raw_n < REC) return 0;
    const uint8_t *b = F.ops[i].raw + 0x68 + PRB_TOOLBLK; char cur[0x79] = ""; memcpy(cur, b + 0x56, 0x78);
    return ri(b + 0x264) <= 0 || strcasecmp(pt_name, cur) != 0;
}
/* op I (its program in F.probe_body): 1 = its tool is the probe's now, 0 = refused (ERR; nothing changed) */
int probe_tool_follow(int i, char *err, size_t errn) {
    if (i < 0 || i >= F.nops || F.ops[i].opcode != 150 || !F.ops[i].raw || F.ops[i].raw_n < REC || !F.probe_body || !pt_name[0]) return 1;   /* (no other edit changes the tool) */
    PrbArchive a; if (prb_archive_parse(F.probe_body, F.probe_n, &a, err, errn)) return 0;
    const char *nm = pt_name;
    uint8_t *raw = F.ops[i].raw, blk[PRB_TOOLBLK_N]; memcpy(blk, raw + 0x68 + PRB_TOOLBLK, sizeof blk);
    char cur[0x79] = ""; memcpy(cur, blk + 0x56, 0x78);
    PrbDbProbe p; int rc = 1;
    if (pn_step || ri(blk + 0x264) <= 0 || strcasecmp(nm, cur)) {
        if (prb_db_probe(a.db, a.ndb, nm, &p, err, errn)) rc = 0;
        else {
            int32_t mg = cui_mg_op_machine(i); prb_tool_block_from_probe(blk, &p, mg > 0 ? mg : F.grp_id, mcam_is_metric(&F));
            int t = -1; for (int k = 0; k < F.ntools && t < 0; k++) if (F.tools[k].slot > 0 && !strcmp(F.tools[k].name, p.name)) t = k;
            if (t >= 0) { tool_op_info(&F.tools[t], blk); int32_t s = F.tools[t].slot; memcpy(blk + 0x264, &s, 4); }
            else if (F.ntools >= 256) { snprintf(err, errn, "the tool list is full"); rc = 0; }
            else {
                prb_new_tool_block(blk); int s = 1; for (int u = 1; u;) { u = 0; for (int k = 0; k < F.ntools; k++) if (F.tools[k].slot == s) { u = 1; s++; } }
                memcpy(blk + 0x264, &s, 4); prb_tool_of_block(blk, &F.tools[F.ntools]); if (probenew_is(i)) pn_tool = F.ntools;
                F.ntools++;
            }
            if (rc) {
                memcpy(raw + 0x68 + PRB_TOOLBLK, blk, sizeof blk); F.ops[i].tool = ri(blk); F.ops[i].slot = ri(blk + 0x264);
                if (!F.ops[i].made) F.ops[i].prb_tool = 1;
                if (!probenew_is(i)) fbm_edit_count(raw);  /* edit_operation: the op changed (a new one: probenew_ok) */
            }
        }
    }
    pt_name[0] = 0; prb_archive_free(&a);
    return rc;
}
/* OMdeleteOperation: the op, its program and the tool the tool step added (TpPartOpList::DeleteListAndDB removes a tool no other op uses) */
void probenew_cancel(void) {
    pn_step = 0; pt_name[0] = 0; if (!pn_op) return;
    int i = -1; for (int q = 0; q < F.nops; q++) if (F.ops[q].id == pn_op) i = q;
    pn_op = 0;
    if (i >= 0) op_delete_db(i);
    free(F.probe_body); F.probe_body = pn_body; F.probe_n = pn_n; F.probe_edited = pn_edited; pn_body = NULL;
    if (pn_tool >= 0 && pn_tool == F.ntools - 1) F.ntools--;
    pn_tool = -1; sel = -1; msel_owner = -9; scene_reupload();
}
/* the dialog's OK on op I: OK = the regeneration's result. Failed: the op is deleted */
int probenew_ok(int i, int ok) {
    if (!probenew_is(i)) return ok;
    if (!ok) { char w[300]; snprintf(w, sizeof w, "%s", cam_msg); probenew_cancel(); return refuse(w); }
    if (!ri(F.ops[i].raw + 0x68 + 0x544)) snprintf((char *)F.ops[i].raw + 0x68 + PRB_TOOLBLK + 0x56, 0x78, "%s", pdb_selected());   /* RunProbeDialog l.2123-2125: the op's tool name = the selected probe */
    probe_made_sync(i);
    fbm_edit_count(F.ops[i].raw);                        /* edit_operation on an op with op +0xf0 == 0 (mccore_edit_operation.c l.2716-2766): the edit count FUN_1800b7230 */
    pn_arrow = pn_op; pn_op = 0; free(pn_body); pn_body = NULL; pn_tool = -1; doc_dirty = 1;
    return 1;
}
/* a made op's record holds its comment (op +6), as the stored ones' */
void probe_made_sync(int i) {
    if (i < 0 || i >= F.nops || !F.ops[i].made || F.ops[i].opcode != 150 || !F.ops[i].raw) return;
    memset(F.ops[i].raw + 0x6e, 0, 0x78); memcpy(F.ops[i].raw + 0x6e, F.ops[i].comment, strnlen(F.ops[i].comment, 0x77));
}

/* ---- the project file (ours): the edited PROBE_DATA record ("PROBE n", then "PB" hex lines) and the stored Probe ops regenerated with it
   ("PROBEOP id [the probe chosen for it here]"; the ones made here are XFOP lines, cui_xformop.c). Read before the ops are regenerated */
void probe_project_write(FILE *f) {
    if (!F.probe_edited || !F.probe_body) return;
    fprintf(f, "PROBE %u\n", F.probe_n);
    for (uint32_t o = 0; o < F.probe_n; o += 400) { fputs("PB ", f); for (uint32_t k = o; k < F.probe_n && k < o + 400; k++) fprintf(f, "%02x", F.probe_body[k]); fputc('\n', f); }
    for (int i = 0; i < F.nops; i++) if (F.ops[i].opcode == 150 && !F.ops[i].made && F.ops[i].nci_regen && !F.ops[i].regen) fprintf(f, "PROBEOP %d%s%.120s\n", F.ops[i].id, F.ops[i].prb_tool ? " " : "", F.ops[i].prb_tool ? (const char *)F.ops[i].raw + 0x68 + PRB_TOOLBLK + 0x56 : "");
}
static uint8_t *pb; static uint32_t pb_n, pb_at; static int32_t pb_id[512]; static char pb_nm[512][0x79]; static int pb_nid;
int probe_project_read(const char *ln) {
    unsigned n;
    if (sscanf(ln, "PROBE %u", &n) == 1) { free(pb); pb = n && n < 1u << 28 ? malloc(n) : NULL; pb_n = pb ? n : 0; pb_at = 0; pb_nid = 0; return 1; }
    if (!strncmp(ln, "PB ", 3)) { unsigned v; for (const char *h = ln + 3; pb && pb_at < pb_n && sscanf(h, "%2x", &v) == 1; h += 2) pb[pb_at++] = (uint8_t)v; return 1; }
    if (!strncmp(ln, "PROBEOP ", 8)) { if (pb_nid < 512) { const char *s = strchr(ln + 8, ' '); snprintf(pb_nm[pb_nid], sizeof pb_nm[0], "%s", s ? s + 1 : ""); pb_nm[pb_nid][strcspn(pb_nm[pb_nid], "\r\n")] = 0; pb_id[pb_nid++] = atoi(ln + 8); } return 1; }
    return 0;
}
void probe_project_done(void) {
    if (!pb) return;
    PrbArchive a; char err[300] = "";
    if (pb_at != pb_n || prb_archive_parse(pb, pb_n, &a, err, sizeof err)) { cui_message("Open", "The project's probe programs were not read (%s): the part's are kept.", err[0] ? err : "short data"); free(pb); pb = NULL; return; }
    prb_archive_free(&a);
    free(F.probe_body); F.probe_body = pb; F.probe_n = pb_n; F.probe_edited = 1; pb = NULL;
    for (int q = 0; q < pb_nid; q++) for (int i = 0; i < F.nops; i++) if (F.ops[i].id == pb_id[q] && F.ops[i].opcode == 150) {
        if (pb_nm[q][0]) probe_tool_choose(pb_nm[q]);
        if ((pb_nm[q][0] && !probe_tool_follow(i, err, sizeof err)) || !probe_regen_index(i, err, sizeof err)) { F.ops[i].regen = 1; printf("project: Probe operation %d stays dirty: %s\n", i + 1, err); } }
    pb_nid = 0;
}

/* ---- steps (tests): probenew; probearrow:N; probeselect:NAME:N; probeadd:TYPE[:NAME] = one statement of TYPE (hex) put last in the open dialog's program with the
   configuration's safety plane and the database's first probe (ours, until the dialog's own insert command); proberec = the op records */
static int test_add(uint32_t type, const char *name, char *err, size_t errn) {
    if (!show_probedlg || pd_op < 0) { snprintf(err, errn, "the Probing dialog is not open"); return 0; }
    PrbArchive a; int metric = mcam_is_metric(&F), um = metric ? PRB_UNITMODE_METRIC : PRB_UNITMODE_IMPERIAL, i = pd_op;
    if (pd_changed) { size_t bn; uint8_t *b = prb_archive_build(&pd_a, &bn); free(F.probe_body); F.probe_body = b; F.probe_n = (uint32_t)bn; F.probe_edited = 1; }   /* (the dialog's edits so far) */
    if (prb_archive_parse(F.probe_body, F.probe_n, &a, err, errn)) return 0;
    PrbOp *o = NULL; for (int k = 0; k < a.nops; k++) if (a.ops[k].op_id == F.ops[i].id) o = &a.ops[k];
    PrbLine *l = NULL; for (int k = 0; o && k < o->nlines; k++) if (o->lines[k].rencds) l = &o->lines[k];
    PrbDbProbe pr; PrbStatement s; char *nm = name && name[0] ? strdup(name) : prb_new_name(&a, type); char num[40]; int ok = 0;
    if (!o || !nm) snprintf(err, errn, "%s", o ? "unknown type" : "no program");
    else if (prb_db_probe(a.db, a.ndb, NULL, &pr, err, errn)) {}
    else if (type == 0x13080000) {                       /* Label: its class registers no saved property (formats/probe_statements.md) */
        memset(&s, 0, sizeof s); s.unit_mode = (uint32_t)um; s.type = type; s.id = prb_new_id(&a); s.name = strdup(nm); s.props_line = strdup(""); ok = 1;
    } else if (!prb_new_statement(&s, type, prb_new_id(&a), nm, um, pr.name, plane_name(plane_active[1]), err, errn)) {
        snprintf(num, sizeof num, "%g", prb_cfg_safety_plane_default(metric)); ok = 1;
        for (int k = 0; k < s.nprops && type == 0x12010000; k++) if (s.props[k].id == 8 && prb_prop_set(&s.props[k], type, num, err, errn)) ok = 0;
    }
    if (ok) {
        int nt = l ? l->ntop : 0; PrbStatement *t = calloc((size_t)nt + 1, sizeof *t); for (int k = 0; k < nt; k++) t[k] = l->top[k];
        PrbStatement *cy = nt && type != 0x12010000 && type != 0x13080000 && t[nt - 1].type == 0x12010000 ? &t[nt - 1] : NULL;   /* a feature goes into the last Cycle */
        if (cy) { cy->kids = realloc(cy->kids, sizeof *cy->kids * (size_t)(cy->nkids + 1)); cy->kids[cy->nkids++] = s; } else t[nt++] = s;
        char *txt = prb_new_op_text(t, nt); uint32_t n = 0; uint8_t *u = txt ? u16_of(txt, &n) : NULL;   /* (a RENCDS text is ASCII) */
        if (!u) { snprintf(err, errn, "the program was not written"); ok = 0; }
        else { size_t bn; uint8_t *b = raw_put(F.probe_body, F.probe_n, F.ops[i].id, u, n, &bn); free(F.probe_body); F.probe_body = b; F.probe_n = (uint32_t)bn; F.probe_edited = 1; }
        free(u);
        free(txt);
    }
    free(nm);                                            /* (test step: the parsed archive is not freed, its statements are shared with T) */
    return ok && probedlg_open(i);
}
static void rec_dump(void) {
    for (int i = 0; i < F.nops; i++) if (F.ops[i].opcode == 150 && F.ops[i].raw) {
        const uint8_t *o = F.ops[i].raw + 0x68; int16_t w, pl, g; memcpy(&w, o + 0x602, 2); memcpy(&pl, o + 0x5d8, 2); memcpy(&g, o + 0x2e4, 2); double h[3]; memcpy(h, o + 0x870, 24);
        printf("    proberec %d id %d%s%s '%s' tool %d type %d slot %d group %d/%d plane %d wo %d +868 %d home %g,%g,%g nci %zu\n", i + 1, F.ops[i].id, F.ops[i].made ? " made" : "", F.ops[i].regen ? " dirty" : "",
               F.ops[i].comment, ri(o + 0x2e0), g, ri(o + 0x544), ri(o + 0x28c), ri(o + 0x554), pl, w, o[0x868], h[0], h[1], h[2], F.ops[i].nci ? F.ops[i].nci_n : (size_t)0);
    }
    printf("    proberec ops"); for (int i = 0; i < F.nops; i++) printf(" %d", F.ops[i].id); printf("\n");
    printf("    proberec program %u bytes%s tools %d\n", F.probe_body ? F.probe_n : 0, F.probe_edited ? " edited" : "", F.ntools);
}
/* a second probe in the open dialog's database (a copy of the first one under NAME with carousel number N, unless it has it) chosen as "Select
   probe" chooses it: its name in property 9 of every Cycle (the dialog of that name: the branch prb-ui's cui_probedb.c) */
static void sel_stmts(PrbStatement *s, const char *nm) {
    for (int k = 0; k < s->nprops; k++) if (s->type == 0x12010000 && s->props[k].id == 9) { free(s->props[k].raw); free(s->props[k].str); s->props[k].raw = strdup(nm); s->props[k].str = strdup(nm); }
    for (int k = 0; k < s->nkids; k++) sel_stmts(&s->kids[k], nm);
}
static int test_select(const char *nm, const char *car) {
    PrbDbProbe p; char e[200];
    if (!show_probedlg || pd_op < 0) return 0;
    if (prb_db_probe(pd_a.db, pd_a.ndb, nm, &p, e, sizeof e)) {
        char *t = calloc(1, pd_a.ndb + 1); memcpy(t, pd_a.db, pd_a.ndb); char *l = t; while (l && *l != '~') { l = strchr(l, '\n'); if (l) l++; }
        PrbProp *q = NULL; int n = 0; if (!l) { free(t); return 0; }
        l[strcspn(l, "\r\n")] = 0;
        char *nl;
        if (!prb_props_parse(l, &q, &n, e, sizeof e)) {
            for (int k = 0; k < n; k++) if (q[k].id == 1 || q[k].id == 3) { free(q[k].raw); q[k].raw = strdup(q[k].id == 1 ? nm : car); }
            nl = prb_props_build(q, n);
        } else {                                         /* the installed file's "Version 0.8" line */
            nl = calloc(1, strlen(l) + strlen(nm) + strlen(car) + 8); size_t w = 0;
            for (char *c = l; *c == '~';) { size_t k = 1 + strcspn(c + 1, "~"); const char *v = !strncmp(c, "~1,1|", 5) ? nm : !strncmp(c, "~3,1|", 5) ? car : NULL;
                if (v) w += (size_t)sprintf(nl + w, "%.5s%s", c, v); else { memcpy(nl + w, c, k); w += k; }
                c += k; }
        }
        size_t L = strlen(nl); uint8_t *d = malloc(pd_a.ndb + L + 4);
        memcpy(d, pd_a.db, pd_a.ndb); memcpy(d + pd_a.ndb, nl, L); memcpy(d + pd_a.ndb + L, "\r\n", 2);
        free(pd_a.db); pd_a.db = d; pd_a.ndb += (uint32_t)L + 2; free(nl); free(t); prb_props_free(q, n);
    }
    const PrbOp *o = prb_archive_op(&pd_a, F.ops[pd_op].id);
    for (int l = 0; o && l < o->nlines; l++) for (int k = 0; k < o->lines[l].ntop; k++) sel_stmts(&o->lines[l].top[k], nm);
    pd_changed = 1; probe_tool_choose(nm); return 1;
}
int cui_probenew_script(const char *st, const char *arg) {
    if (!strcmp(st, "probeselect") && arg) { char b[200]; snprintf(b, sizeof b, "%s", arg); char *c = strchr(b, ':'); if (c) *c++ = 0; if (!test_select(b, c ? c : "0")) printf("    probeselect refused\n"); return 1; }
    if (!strcmp(st, "probenew")) { int r = probenew_open(); printf("    probenew %d%s%s\n", r, r ? "" : " ", r ? "" : cam_msg); return 1; }
    if (!strcmp(st, "probemenu")) { for (int i = 0; i < cm_nitems; i++) if (cm_items[i].act == CM_PROBE) printf("    probemenu %s\n", cm_usable(i) ? "enabled" : "greyed"); return 1; }
    if (!strcmp(st, "probearrow") && arg) { mg_arrow_after_op(atoi(arg) - 1); return 1; }
    if (!strcmp(st, "proberec")) { rec_dump(); return 1; }
    if (!strcmp(st, "probeadd") && arg) {
        char b[200], e[300] = ""; snprintf(b, sizeof b, "%s", arg); char *nm = strchr(b, ':'); if (nm) *nm++ = 0;
        if (!test_add((uint32_t)strtoul(b, NULL, 16), nm, e, sizeof e)) printf("    probeadd refused: %s\n", e);
        return 1;
    }
    return 0;
}
