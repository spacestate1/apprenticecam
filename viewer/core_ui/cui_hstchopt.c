/* The 2D High Speed "Chain Options" dialog (mcmillres dialog 25671, CHST2DChnOptionsDlg) of a new Dynamic Mill / Area Mill / Dynamic
 * Contour op (formats/dynamic.md "Chain Options dialog 25671", user decision DYN-V2 2026-12-05).
 *
 * Decompile: decomp/mcmill_all.c.
 *  - hmm_2d (l.306700-306845): init_operation(0x86, style) makes the op, then styles 3 / 4 (Peel, Blend) chain at once
 *    (FUN_1801ba4c0 chain_it_sync), the others run FUN_1801ba400 (l.306304): `if (FUN_1802d0690()) FUN_1802d0b50(1, 1, 1)` (the two
 *    byte arguments: disassembly 0x1801ba41b-0x1801ba425, r8b = 1, dl = 1, cl = 1), then chain_regen / chains_from_db(0) / get_chain_depth
 *    (the depth of the first machining chain, cur_op +0x138), then edit_operation (the op dialog) - after OK and after Cancel alike.
 *  - FUN_1802d0690 returns DAT_1804a2284 ("show the dialog"; .data 0x1804a2284 = 1 in mcmill.dll: objdump -s), cleared by the OK of a
 *    dialog whose "Don't show this dialog again this session" check 3355 is set (FUN_1802d0930 l.490585) - nothing sets it back.
 *  - FUN_1802d0b50 (l.490609): CHST2DChnOptionsDlg (ctor FUN_1802d0530, template 0x6447 = 25671), +0x1554 / +0x1555 = the two bytes,
 *    the first argument -> FUN_1802d0680 (+0x1560 = 1: a new op); cleartext / clearprompt; modeless, get_event(.., 0x200 window messages
 *    only, ..) until OK (0x8028 / 0x6f) or Cancel (0x70): no graphics picks while it waits.
 *  - OnInitDialog FUN_1802d0750 (l.490405): 3355 hidden unless +0x1560; the Chain geometry panel 657 (FUN_1802ccdc0) put in static 3443;
 *    panel +0xc2d0 / +0xc2d1 = +0x1554 / +0x1555.
 *  - OK FUN_1802d0930 (l.490485): the op re-read from the database; op 0x14ff (record 0x1567) = panel radio +0xc2c0 != 0, op 0x1761
 *    (record 0x17c9) = panel +0xc2c4; with +0xc2d0 FUN_1802cdc70 (below); rewrite_ent_assoc; cur_op = the op; 3355 set -> DAT_1804a2284 = 0.
 *    (Enter with the focus elsewhere moves it to 0xd1a instead of closing: not modelled, the front ends close on OK only.)
 *  - Cancel FUN_1802d06f0 (l.490689): OnCancel, nothing written (the chains the panel's Select buttons saved stay: save_chain wrote them).
 *  - FUN_1802cdc70 (l.488580), the entry-method rule: the op's chain headers (TP +0x90 = 6) with role (+0xe0) 5: +0xa2 == 0 -> record
 *    0x16bb = 5 (Custom, use entry chain); else (every role-5 chain has +0xa2 set) record 0x16be = 1 (Center helix on point) and 0x16bb
 *    = 0 (Helix only). Our chains carry no +0xa2: a chain of one point entity is taken as the +0xa2 one (save_chain_op's point-chain test
 *    is the first entity's type 1, mccore 0x1802281e0; the byte it writes at +0xa2 is NOT DECODED - user decision DYN-V3).
 *  - The panel's buttons in this dialog: as on the Toolpath Type page (cui_opdlg.c hst_push / cui_chain.c hst_chsel_*); with no
 *    ToolpathDlg (+0xc2c8 = 0) the Select handlers hide the dialog's parent while chaining (FUN_1802ce5a0 l.488950: ShowWindow(.., 6)).
 *  - hmm2d_geom_dialog (l.306290; ported 2026-12-09, branch hst-dialogs): the Toolpaths Manager's Geometry row of a 2D HST op
 *    (COpMgrTree::EditSelectedGeometry2 case 0x86, decomp/opman_tree_all.c l.15662: styles 3 / 4 Peel / Blend go to chain_edit instead)
 *    saves op +0x95, runs FUN_1802d0b50(0, 0, 0) (no 3355, no entry-method rule), restores +0x95; then the op is dirty when changed,
 *    never regenerated (l.15769-15800). The chains the Select buttons saved stay on Cancel too (save_chain wrote them).
 * NOT PORTED: Help (9); Preview chains / its colours (FUN_1802ce380: mccore run_hst2d_chn_prvw runs CHST2DProcess, NOT DECODED);
 * (The Select buttons of a role with chains open the Chain Manager, chain_edit(this, role): cui_chainmgr.c.)
 */
#include "core_ui.h"
#include "cui_opfields.h"
#include "../cam_fileop.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int hco_show = 1;              /* DAT_1804a2284 */
int hco_open;                         /* FUN_1802d0b50's loop runs */
static int hco_new;                   /* +0x1560: opened for a new op */
static int hco_rule;                  /* panel +0xc2d0: OK runs FUN_1802cdc70 */
static int hco_dont;                  /* 3355 (+0x1550) */
static int hco_out;                   /* panel +0xc2c0: the Machining region strategy radio (1 From outside) */
static int hco_geom;                  /* opened by hmm2d_geom_dialog (the Toolpaths Manager's Geometry row) on an existing op */
static unsigned long hco_sig0;        /* the op's chains when it opened (ours: what the Select / Remove buttons changed) */
static unsigned long hco_chain_sig(void) {
    unsigned long h = 1469598103u + (unsigned long)pending.nchains;
    for (int i = 0; i < pending.nchains; i++) {
        const Chain *c = &pending.chains[i];
        h = h * 31u + (unsigned long)(c->role * 7 + c->avoid) + (unsigned long)c->n * 131u;
        for (int k = 0; k < c->n; k++) h = h * 31u + (unsigned long)c->ent[k];
    }
    return h;
}

int hco_idle(void) { return hco_open && !hst_chsel && !cm_open; }   /* (ours: hidden while the Chain Manager its Select buttons opened is up) */
int hco_newop(void) { return hco_open && hco_new; }
int hco_dont_get(void) { return hco_dont; }
void hco_dont_set(int on) { hco_dont = on != 0; }
int hco_out_get(void) { return hco_out; }
static int hco_ext;                   /* panel +0xc2c4: Open chain extension to stock (0 None, 1 Tangent, 2 Shortest distance) */
int hco_ext_get(void) { return hco_ext; }
void hco_ext_set(int v) { hco_ext = v < 0 ? 0 : v > 2 ? 2 : v; }
void hco_out_set(int on) { hco_out = on != 0; }
void hco_forget(void) { hco_open = 0; hco_geom = 0; }   /* open_params from elsewhere (the gen step, MCAMUI_TEST): the dialog is gone */

/* hmm_2d's new op: 1 = taken (Dynamic Mill / Area Mill / Dynamic Contour) */
int hco_new_op(int t) {
    if (t != CAM_DYNAMIC && t != CAM_AREA && t != CAM_DYNCONTOUR) return 0;
    chain_prompt[0] = 0; cam_msg[0] = 0;           /* cleartext / clearprompt (FUN_1802d0b50) */
    open_params();                                  /* init_operation: the op exists before the dialog (no chains yet) */
    if (!hco_show) return 1;                        /* DAT_1804a2284 clear: straight to edit_operation, no chains */
    show_params = 0;
    hco_open = 1; hco_new = 1; hco_rule = 1; hco_dont = 0; hco_geom = 0;   /* FUN_1802d0b50(1, 1, 1) */
    hco_out = pending.p.dyn_outside ? 1 : 0;        /* FUN_1802cf070 l.489473: the radio from op 0x14ff */
    hco_ext = (int)pf_field_get(0x17c9, 2);        /* FUN_1802cf070 l.489474: op 0x1761 */
    pf_sub_open(25671);                             /* pf_ctls / pf_set work on the dialog (cui_opdlg.c) */
    return 1;
}

/* FUN_1801ba400 after the dialog: the depth of the first machining chain (cui_ops.c pp_seed_heights), then edit_operation */
static void hco_end(void) {
    hco_open = 0;
    pp_seed_heights();                              /* (pf_reset inside: the sub-dialog state goes) */
    show_params = 1;
}
static void hco_entry_rule(void) {                  /* FUN_1802cdc70 */
    int pt = 0, np = 0;
    for (int i = 0; i < pending.nchains; i++) {
        const Chain *c = &pending.chains[i];
        if (c->avoid || c->role != 5) continue;
        if (cam_chain_is_point(&F, c)) pt = 1; else np = 1;
    }
    if (np) { if ((int)pf_field_get(0x16bb, 2) != 5) pf_field_set(0x16bb, 2, 5); }
    else if (pt) {
        if ((int)pf_field_get(0x16be, 2) != 1) pf_field_set(0x16be, 2, 1);
        if ((int)pf_field_get(0x16bb, 2) != 0) pf_field_set(0x16bb, 2, 0);
    }
}
/* hmm2d_geom_dialog on op op_index (0-based): 1 = taken (a Dynamic Mill / Area Mill / Dynamic Contour op) */
int hco_geom_open(int op_index) {
    if (hco_open || show_params || op_index < 0 || op_index >= F.nops) return 0;
    int t = 0;
    for (int j = 0; j < ncamops; j++) if (camops[j]->op_index == op_index) t = camops[j]->p.type;
    if (!t) t = cam_fileop_type(&F.ops[op_index]);
    if (t != CAM_DYNAMIC && t != CAM_AREA && t != CAM_DYNCONTOUR) return 0;
    open_op_params(op_index);                       /* the op read (pending = it, the snapshot) */
    if (!show_params) return 0;
    show_params = 0;
    hco_open = 1; hco_new = 0; hco_rule = 0; hco_dont = 0; hco_geom = 1;   /* FUN_1802d0b50(0, 0, 0) */
    hco_out = pending.p.dyn_outside ? 1 : 0;
    hco_ext = (int)pf_field_get(0x17c9, 2);
    hco_sig0 = hco_chain_sig();
    chain_prompt[0] = 0; cam_msg[0] = 0;
    pf_sub_open(25671);
    return 1;
}
static void hco_geom_end(int ok) {
    int out = hco_out, chg = hco_chain_sig() != hco_sig0;
    hco_open = 0; hco_geom = 0; show_params = 1;
    if (ok && out != (pending.p.dyn_outside ? 1 : 0)) { pending.p.dyn_outside = out; pf_field_set(0x1567, 2, out); }   /* FUN_1802d0930: op 0x14ff */
    if (ok && hco_ext != (int)pf_field_get(0x17c9, 2)) pf_field_set(0x17c9, 2, hco_ext);   /* FUN_1802d0930 l.490516-490525: op 0x1761 */
    int d = pp_geom_commit(chg);
    printf("    (chain options from Geometry: %s, chains %s -> %s)\n", ok ? "OK" : "Cancel", chg ? "changed" : "unchanged", d ? "op dirty" : "op unchanged");
}
void hco_ok(void) {                                 /* FUN_1802d0930 */
    hpv_clear();                                     /* the panel goes: its preview objects with it (dtor not read - ours) */
    if (!hco_open) return;
    if (hco_geom) { hco_geom_end(1); return; }
    int out = hco_out, ext = hco_ext, rule = hco_rule, dont = hco_dont;
    hco_end();
    if (out != (pending.p.dyn_outside ? 1 : 0)) { pending.p.dyn_outside = out; pf_field_set(0x1567, 2, out); }
    if (ext != (int)pf_field_get(0x17c9, 2)) pf_field_set(0x17c9, 2, ext);   /* FUN_1802d0930 l.490516-490525: op 0x1761 */
    if (rule) hco_entry_rule();
    if (dont) hco_show = 0;
}
void hco_cancel(void) {                             /* FUN_1802d06f0 */
    hpv_clear();
    if (!hco_open) return;
    if (hco_geom) { hco_geom_end(0); return; }
    hco_end();
}

/* tests (ours): hco:ID[=V] - a control of the dialog (1 OK, 2 Cancel, 3355 the check, the panel's buttons / radios as pfset);
   hcodump - the dialog's controls; hcoshow:0|1 - DAT_1804a2284 (a fresh session's 1) */
void hco_dump(void) {
    if (!hco_open) { printf("    (no chain options dialog)\n"); return; }
    static const char *KN[] = { "static", "pic", "edit", "combo", "check", "radio", "button", "group", "trackbar", "list", "cgroup" };
    PfShown s[96]; int n = pf_ctls(s, 96);
    printf("    chainopts 25671%s%s%s\n", hco_new ? " new op" : "", hco_geom ? " geometry" : "", hst_chsel ? " (chaining)" : "");
    for (int i = 0; i < n; i++) {
        printf("      tctl %s %d at %d,%d %dx%d \"%s\"", KN[s[i].kind], s[i].id, s[i].x, s[i].y, s[i].w, s[i].h, s[i].text);
        if (s[i].kind == PFK_CHECK || s[i].kind == PFK_RADIO) printf(" = %d", s[i].on);
        printf("%s%s\n", s[i].live ? "" : " (grey)", s[i].nd ? " (NOT DECODED)" : "");
    }
}
int cui_hco_script(const char *st, const char *arg) {
    if (!strcmp(st, "hco") && arg) {
        if (!hco_idle()) { printf("    (no chain options dialog)\n"); return 1; }
        const char *eq = strchr(arg, '=');
        pf_set(atoi(arg), eq ? atof(eq + 1) : 1);
        return 1;
    }
    if (!strcmp(st, "hcodump")) { hco_dump(); return 1; }
    if (!strcmp(st, "hcogeom") && arg) { if (!hco_geom_open(atoi(arg) - 1)) printf("    (hcogeom: op %s not a 2D HST op with the dialog)\n", arg); return 1; }   /* the Geometry row of op N */
    if (!strcmp(st, "hcoshow") && arg) { hco_show = atoi(arg) != 0; return 1; }
    return 0;
}
