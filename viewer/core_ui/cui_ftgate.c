/* cui_ftgate.c - a command while a function waits in get_event (formats/ui_fuzz.md "get_event commands", FUZZ-GE).
 *
 * Mastercam (decomp/getevent/): a ribbon button / the QAT / a key posts 0x8015 (FT index) - the main frame's range handler 0x180268390,
 * post_FT_command 0x18016df40 (EditOperation / EditLatheOperation from the Operations Manager). While a function waits in get_event, get_event's
 * pump RunPump (mastercam 0x180236b30) peeks the 0x8015 and asks FUN_180236950 (mastercam_runpump_ft.c l.905-981):
 *   1. an exit was requested before and not honoured (is_ft_requesting_exit) and the command is not INLINE: the message is removed, the flag
 *      cleared, MCMessageBox(0xf08 = opmanres 3848 "Exit current function before running new command. Function not responding to MC_EXITFUNC
 *      request.") - the command is dropped;
 *   2. windows suspended (AreWindowsSuspended, mccore 0x18001cd20: AfxSuspendWindow's stack not empty - a dialog hidden for a pick) or
 *      FTLockDown::m_mode == 1 (mastercam 0x18009c660: set by the lathe questions FUN_18000b3c0 / FUN_18000b8e0 around their get_event):
 *      a command that is not INLINE is removed, 0x8016 posted (the frame's MessageBeep(0)); an INLINE one goes on to 3;
 *   3. the same command as the one running (GetCurrentProcessID, else GetFTProcessID: the innermost FT process, mccore 0x1807088c0 / 0x180708920):
 *      removed + the beep;
 *   4. else RunPump: an INLINE command (function table byte +0x37, is_FT_item_inline 0x18016cdd0 - the .ft keyword INLINE, index 12 of the
 *      keyword table 0x180872b60, FUN_18016e400 l.489-490; COMMAND entries too) is dispatched there and runs nested in the waiting function;
 *      another one: set_ft_requesting_exit(1), get_event returns 2 (the message stays queued) - the function ends by its own path for 2 and the
 *      queued command runs after it (FUN_180268220 -> FUN_18016a760, which clears the request at its start and end).
 * INTERRUPT_INLINE (keyword 13) sets byte +0x38, read only by an accessor nothing calls (mastercam 0x18016ce20): such commands are not INLINE
 * for the pump. EnableInlineUndoRedo (mccore 0x1802df270) makes UndoEvent / RedoEvent INLINE while some functions run: NOT DONE (its users
 * are not listed).
 *
 * The INLINE flags are the user's own .ft files (tools/gen_ft_inline.py -> <config dir>/ui/ft_inline.tsv, MCAMUI_FT_INLINE = another file);
 * without the table every command runs as before (said once on stderr). Ours: the functions below are the get_event waits that have their
 * return-2 path here; the others keep their own command switch (geo_end, srf_end ...). 3848: a function still waiting after its exit path
 * (ours cannot happen: every exit below ends its wait) - shown at once and the command dropped, as at the function's next get_event. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "platform.h"
#include "core_ui.h"

enum { FTF_INLINE = 1, FTF_INTERRUPT = 2, FTF_NOTASK = 4, FTF_HIDDEN = 8 };
typedef struct { char name[64], fname[64]; int flags, toolpath; } FtEnt;
static FtEnt *ftt; static int nftt, ftt_state;                     /* 0 not read, 1 read, -1 missing */
static char ftt_path[1100];

static int ent_cmp(const void *a, const void *b) { return strcmp(((const FtEnt *)a)->name, ((const FtEnt *)b)->name); }
static int fuzz_log(void) { return getenv("MCAMUI_FUZZ") || getenv("MCAMUI_FUZZ_REPLAY") || getenv("MCAMUI_FTGATE_LOG"); }

static void ftt_load(void) {
    if (ftt_state) return;
    const char *e = getenv("MCAMUI_FT_INLINE");
    if (e && e[0]) snprintf(ftt_path, sizeof ftt_path, "%s", e);
    else { char d[1100]; path_join(d, sizeof d, config_dir(), "ui"); path_join(ftt_path, sizeof ftt_path, d, "ft_inline.tsv"); }
    FILE *f = fopen(ftt_path, "r");
    if (!f) {
        ftt_state = -1;
        fprintf(stderr, "ft_inline: %s not found - a command while a function waits for a pick runs as before (the INLINE flags come from "
                        "tools/setup_from_install.py)\n", ftt_path);
        return;
    }
    char line[512]; int cap = 0;
    while (fgets(line, sizeof line, f)) {
        if (line[0] == '#' || line[0] == '\n') continue;
        char *t1 = strchr(line, '\t'); if (!t1) continue; *t1++ = 0;
        char *t2 = strchr(t1, '\t'); if (t2) *t2++ = 0;
        char *t3 = t2 ? strchr(t2, '\t') : NULL; if (t3) *t3++ = 0;          /* t3: FCAT TAB FNAME */
        char *t4 = t3 ? strchr(t3, '\t') : NULL; if (t4) { *t4++ = 0; t4[strcspn(t4, "\r\n")] = 0; }
        if (nftt == cap) { cap = cap ? 2 * cap : 1024; FtEnt *n = realloc(ftt, cap * sizeof *ftt); if (!n) break; ftt = n; }
        FtEnt *x = &ftt[nftt++]; snprintf(x->name, sizeof x->name, "%s", line); x->flags = 0;
        snprintf(x->fname, sizeof x->fname, "%s", t4 ? t4 : ""); x->toolpath = t3 && strstr(t3, "Toolpaths") != NULL;
        if (strstr(t1, "INTERRUPT_INLINE")) x->flags |= FTF_INTERRUPT;
        for (char *p = t1; (p = strstr(p, "INLINE")); p += 6) if (p == t1 || p[-1] == ',') x->flags |= FTF_INLINE;   /* INLINE itself, not INTERRUPT_INLINE */
        if (strstr(t1, "NOTASK")) x->flags |= FTF_NOTASK;
        if (strstr(t1, "HIDDEN")) x->flags |= FTF_HIDDEN;
    }
    fclose(f);
    qsort(ftt, nftt, sizeof *ftt, ent_cmp);
    ftt_state = 1;
    if (fuzz_log()) fprintf(stderr, "ft_inline: %d functions from %s\n", nftt, ftt_path);
}
/* -2 no table, -1 not in it, else FTF_* */
int ft_flags(const char *ft) {
    ftt_load();
    if (ftt_state != 1) return -2;
    if (!ft || !ft[0]) return -1;
    FtEnt k; snprintf(k.name, sizeof k.name, "%s", ft);
    const FtEnt *x = bsearch(&k, ftt, nftt, sizeof *ftt, ent_cmp);
    return x ? x->flags : -1;
}
/* a gallery item (its name) -> the FT entry of the toolpath command of that FNAME (FCAT "... Toolpaths"); NULL = none */
const char *ft_toolpath_entry(const char *fname) {
    ftt_load();
    for (int i = 0; ftt_state == 1 && i < nftt; i++) if (ftt[i].toolpath && !strcmp(ftt[i].fname, fname)) return ftt[i].name;
    return NULL;
}
int ft_table_loaded(void) { ftt_load(); return ftt_state == 1; }

/* ---------------------------------------------------------------------------------------------- the functions waiting in get_event */
/* AreWindowsSuspended: our states that are a dialog hidden by AfxSuspendWindow for a pick (each cites its own AfxSuspendWindow). The
   front end adds its own (Qt dialogs: the chain masks' Same as pick, ChainMaskDialog::startPick) as UI_SUSP */
int cui_windows_suspended(void) {
    return lco_pick == 2                 /* CLCutoffProp::OnTangentBtn 0x18001ea00: AfxSuspendWindow(sheet, 0, 0) around point_proc_2d (cui_lcutoff.inc) */
        || bc_suspended()                /* OnBoltCircle's picks (cui_bolt.c) */
        || ns_deleting                   /* Nesting Results Delete (cui_nest.c FUN_180089890) */
        || pd_pick                       /* the Probing dialog's picks (cui_probepick.c) */
        || st_pick                       /* Machine Group Properties' / the Machine Component Manager's picks (cui_stock.c FUN_1801f0fc0 / FUN_1801f1d70, cui_lstock.c arm) */
        || lk_pick                       /* the Linking page's "..." (HSTLinkPageBase FUN_180019090 / FUN_180019160) */
        || tb_pick                       /* Contour Tabs Position... (FUN_180190070) */
        || pp_hide_on                    /* the op dialog's Hide (OnHideDialogPb) */
        || dpm_busy                      /* the Drill Point Manager's picks (+0x66ba) */
        || cm_sp_dyn_on()                /* the Chain Manager's Move dynamic */
        || wm_rg_wait                    /* wait_for_space (mccore 0x1804ebbe0) */
        || hst_chsel                     /* the 2D HST chain geometry's Select (FUN_1802ce5a0) */
        || cf_picking;                   /* the chain feature dialog's pick (FUN_1801f7530) */
}

/* which window is suspended (the fuzz log only) */
static const char *susp_what(int ui_susp) {
    return lco_pick == 2 ? "the Cutoff's X Tangent Point" : bc_suspended() ? "Bolt Circle" : ns_deleting ? "Nesting Delete" : pd_pick ? "Probing"
         : st_pick ? "a stock / component pick" : lk_pick ? "the Linking page" : tb_pick ? "Tabs Position" : pp_hide_on ? "the op dialog's Hide"
         : dpm_busy ? "the Drill Point Manager" : cm_sp_dyn_on() ? "the Chain Manager's Move" : wm_rg_wait ? "wait_for_space"
         : hst_chsel ? "the HST chain Select" : cf_picking ? "the chain feature pick" : ui_susp ? "the Chain Masking pick" : "?";
}
typedef struct { const char *what, *ft; void (*exit2)(void); } FtRun;
static void lco_exit2(void) { lco_command(0); }       /* the Cutoff's own handler (its messages: the cases f18b / f18c) */
static void zd_escape(void) { zd_pick = 0; cam_msg[0] = 0; overlay_dirty = 1; }
static const char *an_ft(void) {
    return an_cmd == AN_POS ? "AnalyzePtStart" : an_cmd == AN_ANGLE ? "AnalyzeAngleStart" : an_cmd == AN_AREA ? "Analyze2dAreaStart" : "AnalyzeBtwnPtStart";
}
/* the innermost waiting function that has its return-2 path here; 0 = none */
static int ft_running(FtRun *r) {
    /* point_proc_assoc (mask 1) of get_cutoff_boundary: point_proc's ok 0 -> lcutoff deletes the new op, no message (cui_lcutoff.inc) */
    if (lco_pick == 1) { *r = (FtRun){ "the Cutoff's cut point pick", "lathe_cutoff", lco_exit2 }; return 1; }
    /* FUN_180089c70 / FUN_18008a900 ... : get_event != 0 ends the command (cui_anmeas.c, the Esc path an_end) */
    if (an_cmd) { *r = (FtRun){ "Analyze", an_ft(), an_end }; return 1; }
    /* FUN_1801ac500's point_proc: no point -> EndProcess, nothing changes (cui_sel.c) */
    if (dynrot_phase == 1) { *r = (FtRun){ "Dynamic Rotation's pivot pick", "OnViewDynamicRotation", dynrot_end }; return 1; }
    /* FUN_1801adce0's point_proc_key: no point -> the depth stays (cui_attr.c) */
    if (zd_pick) { *r = (FtRun){ "the Z depth pick", "OnScreenZDepth", zd_escape }; return 1; }
    /* a Surfaces command's loop (cui_surf.c): "another function ends it" (its undo step, srf_end) - a command that is not INLINE; its FT is not
       kept here (no same-command beep) */
    if (srf_cmd) { *r = (FtRun){ "a Surfaces command", NULL, srf_end }; return 1; }
    return 0;
}
static int lockdown(void) { return lathe_ask_open(); }   /* FTLockDown(1) of FUN_18000b3c0 / FUN_18000b8e0 (cui_latheask.c) */
int ft_waiting(void) { FtRun r; return cui_windows_suspended() || lockdown() || ft_running(&r); }

static void beep(void) { if (cui_hooks.beep) cui_hooks.beep(); }
/* FUN_180236950 + RunPump for the command FT (the FT entry name; NULL / "" = a command of ours without one). UI_SUSP: the front end's
   suspended windows. 1 = run the command now (after the waiting function's exit), 0 = dropped */
int ft_command(const char *ft, int ui_susp) {
    FtRun r; int run = ft_running(&r), susp = ui_susp || cui_windows_suspended() || lockdown();
    if (!run && !susp) return 1;
    int fl = ft_flags(ft), log = fuzz_log();
    if (fl == -2) return 1;                                            /* no table: as before (said once) */
    if (fl == -1) { if (log) fprintf(stderr, "ft_gate: %s is in no function table - runs as before\n", ft && ft[0] ? ft : "(a command without an FT name)"); return 1; }
    int inl = fl & FTF_INLINE;
    if (susp && !inl) { if (log) fprintf(stderr, "ft_gate: %s refused while %s (beep)%s%s\n", ft, lockdown() ? "a lathe question is up (FTLockDown)" : "a dialog is suspended for a pick",
                                         lockdown() ? "" : ": ", lockdown() ? "" : susp_what(ui_susp)); beep(); return 0; }
    if (run && r.ft && !strcmp(r.ft, ft)) { if (log) fprintf(stderr, "ft_gate: %s again during %s (beep)\n", ft, r.what); if (lco_pick == 1) lco_command(1); else beep(); return 0; }
    if (inl || susp) { if (log) fprintf(stderr, "ft_gate: %s is INLINE - runs%s%s\n", ft, run ? " during " : "", run ? r.what : ""); return 1; }
    for (int k = 0; k < 8 && ft_running(&r); k++) {                    /* get_event returns 2 to each waiting function, innermost first */
        const char *w = r.what; void (*x)(void) = r.exit2;
        if (log) fprintf(stderr, "ft_gate: %s ends %s (get_event 2)\n", ft, w);
        x();
        FtRun q;
        if (ft_running(&q) && q.exit2 == x) {                           /* not honoured: 3848 */
            cui_message("apprenticeCAM", "Exit current function before running new command. Function not responding to MC_EXITFUNC request.");
            return 0;
        }
    }
    return 1;
}
