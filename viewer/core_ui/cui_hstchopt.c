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
 * NOT PORTED: hmm2d_geom_dialog (the Toolpaths Manager's Geometry of a 2D HST op, FUN_1802d0b50(0, 0, 0), l.306290) - our Geometry
 * re-chains as before; Help (9); Preview chains / its colours (FUN_1802ce380: mccore run_hst2d_chn_prvw runs CHST2DProcess, NOT DECODED);
 * the Chain Manager (chain_edit, mccore 0x18021bd50 -> FUN_180210e90, NOT DECODED).
 */
#include "core_ui.h"
#include "cui_opfields.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int hco_show = 1;              /* DAT_1804a2284 */
int hco_open;                         /* FUN_1802d0b50's loop runs */
static int hco_new;                   /* +0x1560: opened for a new op */
static int hco_rule;                  /* panel +0xc2d0: OK runs FUN_1802cdc70 */
static int hco_dont;                  /* 3355 (+0x1550) */
static int hco_out;                   /* panel +0xc2c0: the Machining region strategy radio (1 From outside) */

int hco_idle(void) { return hco_open && !hst_chsel; }
int hco_newop(void) { return hco_open && hco_new; }
int hco_dont_get(void) { return hco_dont; }
void hco_dont_set(int on) { hco_dont = on != 0; }
int hco_out_get(void) { return hco_out; }
void hco_out_set(int on) { hco_out = on != 0; }
void hco_forget(void) { hco_open = 0; }   /* open_params from elsewhere (the gen step, MCAMUI_TEST): the dialog is gone */

/* hmm_2d's new op: 1 = taken (Dynamic Mill / Area Mill / Dynamic Contour) */
int hco_new_op(int t) {
    if (t != CAM_DYNAMIC && t != CAM_AREA && t != CAM_DYNCONTOUR) return 0;
    chain_prompt[0] = 0; cam_msg[0] = 0;           /* cleartext / clearprompt (FUN_1802d0b50) */
    open_params();                                  /* init_operation: the op exists before the dialog (no chains yet) */
    if (!hco_show) return 1;                        /* DAT_1804a2284 clear: straight to edit_operation, no chains */
    show_params = 0;
    hco_open = 1; hco_new = 1; hco_rule = 1; hco_dont = 0;   /* FUN_1802d0b50(1, 1, 1) */
    hco_out = pending.p.dyn_outside ? 1 : 0;        /* FUN_1802cf070 l.489473: the radio from op 0x14ff */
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
void hco_ok(void) {                                 /* FUN_1802d0930 */
    if (!hco_open) return;
    int out = hco_out, rule = hco_rule, dont = hco_dont;
    hco_end();
    if (out != (pending.p.dyn_outside ? 1 : 0)) { pending.p.dyn_outside = out; pf_field_set(0x1567, 2, out); }
    if (rule) hco_entry_rule();
    if (dont) hco_show = 0;
}
void hco_cancel(void) {                             /* FUN_1802d06f0 */
    if (!hco_open) return;
    hco_end();
}

/* tests (ours): hco:ID[=V] - a control of the dialog (1 OK, 2 Cancel, 3355 the check, the panel's buttons / radios as pfset);
   hcodump - the dialog's controls; hcoshow:0|1 - DAT_1804a2284 (a fresh session's 1) */
void hco_dump(void) {
    if (!hco_open) { printf("    (no chain options dialog)\n"); return; }
    static const char *KN[] = { "static", "pic", "edit", "combo", "check", "radio", "button", "group", "trackbar", "list", "cgroup" };
    PfShown s[96]; int n = pf_ctls(s, 96);
    printf("    chainopts 25671%s%s\n", hco_new ? " new op" : "", hst_chsel ? " (chaining)" : "");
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
    if (!strcmp(st, "hcoshow") && arg) { hco_show = atoi(arg) != 0; return 1; }
    return 0;
}
