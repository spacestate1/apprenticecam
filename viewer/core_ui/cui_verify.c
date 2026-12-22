/* cui_verify.c - the Verify window's model (stock-removal simulation), moved out of viewer/mcamui.c (Verify section) in
 * phase 8 of formats/qt_port_plan.md; names as they were there. The engine is viewer/verify.c.
 *
 * Mastercam 2017's Verify is the Mastercam Simulator (UBVS: ubvs.dll WPF window + ModuleWorks engine). 2026-10-24
 * (formats/simulator.md): the window's playback model is decoded from the managed code (ubvs.dll MainWindowViewModel /
 * Regulator, mwsimstreammanager.dll MachineSimulationPlayer.rst_StandardPlay / StepContextOperationIterator) and ported here:
 * the run modes (Play / Next Operation / End / Step), the stop conditions, Loop, the speed regulator, the Move List values,
 * the settings of mastercamsimulatordefaults.x. The stock-removal ENGINE (verify.c) stays OURS (ModuleWorks is not ported).
 * The launch is the decoded one (decomp/opman_toolbar.c case 0x823a): Toolpaths manager toolbar "Verify selected operations"
 * / an op sub-item right-click -> OMverifySelectedOperations. */
#if !defined(_WIN32) && !defined(_GNU_SOURCE)
#define _GNU_SOURCE
#endif
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "paths.h"
#include "mcam_holder.h"
#include "core_ui.h"
#include <limits.h>
#include "opcodes.h"
#include "cam_fileop.h"
#include "verify.h"
#include "cam2d.h"
#include "stockmodel.h"
#include "lathe_verify.h"
#include "lathe_axis.h"
#include "lathe_misc.h"
#include "mcpartline.h"
#include "occt_mesh.h"

/* optree_text.inc's helpers (the op's own tool data): a stored op's record short, the op made here with that index */
static int otx_s16(const Op *o, int off) { return o->raw && off + 2 <= (int)o->raw_n ? (int16_t)(o->raw[off] | o->raw[off + 1] << 8) : 0; }
static CamOp *otx_camop(int i) { for (int k = 0; k < ncamops; k++) if (camops[k]->op_index == i) return camops[k]; return NULL; }

/* the part with the lathe ops made or regenerated here as stored ones: in F.ops they have no opcode and no record (CamOp.lrec has it). Valid while Verify
   starts; VT keeps the op list for the opcodes */
static McamFile *vf_lf;
static void vf_lf_free(void) { if (vf_lf) free(vf_lf->ops); free(vf_lf); vf_lf = NULL; }
static void vf_lf_make(void) {
    vf_lf_free(); vf_lf = malloc(sizeof *vf_lf); if (!vf_lf) abort();
    *vf_lf = F; vf_lf->ops = malloc(sizeof(Op) * (size_t)(F.nops + 1)); if (!vf_lf->ops) abort();
    memcpy(vf_lf->ops, F.ops, sizeof(Op) * (size_t)F.nops);
    for (int j = 0; j < ncamops; j++) {
        CamOp *c = camops[j]; if (c->p.type != CAM_LFACE || c->op_index < 0 || c->op_index >= F.nops) continue;
        Op *o = &vf_lf->ops[c->op_index];
        if (c->lrec_n && !lmisc_is_lathe(c->p.lf_opcode)) { o->raw = c->lrec; o->raw_n = (uint32_t)c->lrec_n; o->opcode = (int16_t)(c->lrec[0x6c] | c->lrec[0x6d] << 8); }
        else o->opcode = c->p.lf_opcode ? c->p.lf_opcode : c->p.lf_stored ? c->p.lf_stored : 0x42;
        o->seq = INT_MIN;                                    /* (it was added with the highest number: its place in the list counts) */
    }
    for (int i = 0; i < F.nops; i++) if (vf_lf->ops[i].seq == INT_MIN) vf_lf->ops[i].seq = i ? vf_lf->ops[i - 1].seq : INT_MIN;
}
static const Op *vf_op(int i) { return &(vf_lf ? vf_lf : &F)->ops[i]; }
int vf_on, vf_newwin, vf_playing, vf_pos, vf_dirty;
int vf_edge_count;                                      /* the edge lines drawn (ShowEdges; tests) */
int vf_run;                                             /* VF_RUN_*: the player job running (MachineSimulationPlayer) */
int vf_last_stop;                                       /* VF_STOP_* bits of the last stop (SimulationStateChangedEventArgs) */
VfSimSettings vf_set;                                   /* the Simulator settings (mastercamsimulatordefaults.x) */
static double vf_last_render;
static int vf_job_steps;                               /* steps of the running job (rst_StandardPlay num) */
static double vf_last_adv;
VF *vf; NcMotion *vfm; int vfnm;
NcFrame *vfr; int vfrn;                                 /* the motions' tool planes (nc_motions_fr) */
/* the tools built for the run, by tool number (sorted; ok 0 = not built, 1 ok, -1 failed). Was a 256-entry array (ours): ops whose
   tool number was 256 or more were refused ("its tool has no usable definition") - the shared inch library numbers its tools
   T287 / T292 / T319 .. (video-7V3VMkKbsn8); Mastercam's Verify takes any tool number */
typedef struct { int num; signed char ok; VfTool t; } VfTlEnt;
static VfTlEnt *vf_tls; static int vf_ntl, vf_captl;
static VfTlEnt *vf_tl_at(int num) {                    /* the entry of tool NUM, made (ok 0) when missing; valid until the next call */
    int lo = 0, hi = vf_ntl;
    while (lo < hi) { int mid = (lo + hi) / 2; if (vf_tls[mid].num < num) lo = mid + 1; else hi = mid; }
    if (lo < vf_ntl && vf_tls[lo].num == num) return &vf_tls[lo];
    if (vf_ntl == vf_captl) { vf_captl = vf_captl ? 2 * vf_captl : 16; vf_tls = realloc(vf_tls, (size_t)vf_captl * sizeof *vf_tls); }
    memmove(&vf_tls[lo + 1], &vf_tls[lo], (size_t)(vf_ntl - lo) * sizeof *vf_tls); vf_ntl++;
    memset(&vf_tls[lo], 0, sizeof *vf_tls); vf_tls[lo].num = num;
    return &vf_tls[lo];
}
static VfSnap *vf_snaps; static int *vf_snap_m, *vf_snap_w, vf_nsnap, vf_cap_snap;
/* the cut colours (formats/simulator.md 9): the verified operation's index per motion (ModuleWorks' operation index, the
   key of WorkpieceDrawMode 3 "Operation") and, per operation, ToolpathInfo.ComputeToolColorIndex's toolColorIdx (the
   colour of WorkpieceDrawMode 2 "Toolnumber") */
static int *vf_opseq, *vf_toolci, vf_nop;
/* ---- turning (formats/simulator.md 14): VT (lathe_verify.h) cuts the turning ops' motions and takes the part handling records; the first milling
   motion hands the turned shape over to VF, a grid made of it then (VF is NULL until then, but for Compare's: vf_grid_from_turned) */
static LVf *vt; static int vt_done;                     /* VT_DONE 1 = handed over */
static int vt_on(void) { return vt && !vt_done; }
static double vf_mincell; static LvState *vt_snaps; static signed char *vt_snap_lv;   /* per snapshot: 1 = VT_SNAPS holds it */
static int vf_nwarn(void) { return (vt ? vt->st.nwarn : 0) + (vf && !vt_on() ? vf->nwarn : 0); }
static double vf_removed(void) { return (vt ? lv_removed(vt) : 0) + (vf && !vt_on() ? vf_volume_removed(vf) : 0); }
static int vf_turns(const NcMotion *m) { return m->op_index >= 0 && m->op_index < F.nops && (lv_is_lathe(vf_op(m->op_index)->opcode) || lv_part_op(vf_op(m->op_index)->opcode)); }
static void vf_build_opseq(void) {
    free(vf_opseq); free(vf_toolci); vf_opseq = vf_toolci = NULL; vf_nop = 0;
    if (vfnm <= 0) return;
    vf_opseq = malloc(vfnm * sizeof(int));
    for (int i = 0; i < vfnm; i++) { if (i == 0 || vfm[i].op_index != vfm[i - 1].op_index) vf_nop++; vf_opseq[i] = vf_nop - 1; }
    int *tool = malloc(vf_nop * sizeof(int)); vf_toolci = malloc(vf_nop * sizeof(int));
    for (int k = 0; k < vf_nop; k++) tool[k] = -1;      /* ?NoTool@VerificationOperation@ModuleWorks@@2HB = -1 (-Module-.cs: data FF FF FF FF) */
    for (int i = 0; i < vfnm; i++) if (vfm[i].kind != NCM_TOOL && tool[vf_opseq[i]] < 0) tool[vf_opseq[i]] = vfm[i].tool + (vf_turns(&vfm[i]) && vfm[i].tool >= 0 ? 100000 : 0);   /* (a lathe tool and a mill tool of one number are two) */
    /* mwsimstreammanager ToolpathInfo.ComputeToolColorIndex: an operation whose tool is the same as an earlier operation's
       (the first such, scanning from 0) takes that one's index; else 1 + the highest index so far (NoTool = -1 to start).
       IsTheSameTool (ModuleWorks' tool-definition compare) -> ours: the same tool number. An operation without a tool keeps
       NoTool (-1). */
    for (int k = 0; k < vf_nop; k++) {
        vf_toolci[k] = -1;
        if (tool[k] < 0) continue;
        int hi = -1, found = -1;
        for (int j = 0; j < k; j++) { if (vf_toolci[j] > hi) hi = vf_toolci[j]; if (tool[j] >= 0 && tool[j] == tool[k]) { found = vf_toolci[j]; break; } }
        vf_toolci[k] = found >= 0 ? found : hi + 1;
    }
    free(tool);
}

static void vf_cut_snaps(int n) {                       /* the first N stay */
    for (int i = n; i < vf_nsnap; i++) { if (vt_snap_lv[i]) lv_state_free(&vt_snaps[i]); else vf_snap_free(&vf_snaps[i]); memset(&vf_snaps[i], 0, sizeof *vf_snaps); }
    if (n < vf_nsnap) vf_nsnap = n;
}
static void vf_to_start(void) {                         /* the uncut stock */
    vf_cut_snaps(0); vf_pos = 0;
    if (vt) { lv_state_set(vt, &vt->start); vt_done = 0; vf_free(vf); vf = NULL; } else vf_reset(vf);
}
static void vf_cmp_retarget(void);
/* the milling engine's grid of the shape VT holds now. Its faces keep the colours of the turning ops' cuts. 0 = nothing is left of the part */
static int vf_grid_from_turned(void) {
    double *t = NULL, b[6] = { 1e300, 1e300, 1e300, -1e300, -1e300, -1e300 }; int nt = 0; size_t cap = 0;
    lv_tris(vt, &t, &nt, &cap);
    for (int i = 0; i < 3 * nt; i++) for (int k = 0; k < 3; k++) { b[k] = fmin(b[k], t[3 * (size_t)i + k]); b[3 + k] = fmax(b[3 + k], t[3 * (size_t)i + k]); }
    if (nt <= 0) { free(t); lv_box(vt, b); }
    double cell = fmax(sqrt((b[3] - b[0]) * (b[4] - b[1]) / 80000), vf_mincell);   /* a square box: the milling grid's diagonal / 400; a long bar gets as many columns */
    vf_free(vf); vf = vf_new(b[0], b[1], b[3], b[4], b[5], b[2], cell); vf->mw_prec_index = vf_set.precision;
    if (vf) vf->nc_tol = mc_systol_units(mcam_is_metric(&F))->nc_tol;   /* mcverify's nc_tol_exref (a drill cycle's pecks, verify.c) */
    if (vf) { vf->mw_ctol = vf_set.coll_tol; vf->mw_htol = vf_set.holder_coll_tol; }   /* (in the job's units since the launch) */
    vf_stock_mesh(vf, t, nt); free(t);
    for (int j = 0; j < vf->ny; j++) for (int i = 0; i < vf->nx; i++) {
        VfCol *c = &vf->c[(size_t)j * vf->nx + i]; double p[3] = { vf->x0 + (i + 0.5) * vf->cell, vf->y0 + (j + 0.5) * vf->cell, 0 };
        for (int k = 0; k < c->n; k++) { VfSeg *s = c->n > 1 ? &c->more[k] : &c->s; p[2] = s->lo; s->klo = lv_key_at(vt, p); p[2] = s->hi; s->khi = lv_key_at(vt, p); }
    }
    vf_cmp_retarget();
    return nt > 0;
}
static const double vf_ident[9] = { 1, 0, 0, 0, 1, 0, 0, 0, 1 };
static void vf_world(const NcMotion *m, const double p[3], double w[3]) {   /* a point of the motion's tool plane in the world */
    if (!m->frame) { memcpy(w, p, 3 * sizeof *w); return; }
    const NcFrame *fr = &vfr[m->frame];
    for (int c = 0; c < 3; c++) w[c] = fr->m[c] * p[0] + fr->m[3 + c] * p[1] + fr->m[6 + c] * p[2] + fr->o[c];
}
/* ---- what is not verified (formats/simulator.md 10; ours - Mastercam's Verify cuts every op): each such selected op is left out of
   the run whole, and named with its reason in VF_WARNING, which the Simulator window shows as long as it is open */
char vf_warning[8192];
static void vf_warn_op(int i, const char *why) {
    const Op *o = &F.ops[i]; size_t k = strlen(vf_warning);
    snprintf(vf_warning + k, sizeof vf_warning - k, "%s%d - %s%s%s: %s", k ? "\n" : "", i + 1, o->type, o->comment[0] ? " - " : "", o->comment, why);   /* (named as ecp_op_row) */
}
static void vf_add_warning(const char *fmt, ...) {
    size_t k = strlen(vf_warning); if (k && k + 1 < sizeof vf_warning) { vf_warning[k++] = '\n'; vf_warning[k] = 0; }
    va_list a; va_start(a, fmt); vsnprintf(vf_warning + k, sizeof vf_warning - k, fmt, a); va_end(a);
}
static void vf_print_warning(void) {                    /* (the dumps) */
    char w[sizeof vf_warning]; snprintf(w, sizeof w, "%s", vf_warning);
    for (char *l = strtok(w, "\n"); l; l = strtok(NULL, "\n")) printf("    verify warning: %s\n", l);
}
/* an opcode this engine cannot cut (NULL = it may) */
static const char *vf_opcode_unsup(int c) {
    if ((unsigned)(c - 0x33) <= 6) return "a C-axis operation (the turning spindle is not simulated)";
    if ((unsigned)(c - 0x4a) <= 9) return "a wire EDM operation";       /* op_is_wire 0x1800c76c0 */
    if (c == 150) return "a probing operation (not simulated)";
    return NULL;
}
static const Tool *vf_tool_of(const NcMotion *m, Tool *fb) {   /* a motion's tool: the part's, else (as bp_sync_tool) the op's own tool data */
    const Tool *tl = mcam_tool(&F, m->tool);
    if (tl) return tl;
    memset(fb, 0, sizeof *fb); fb->num = m->tool;
    int oi = m->op_index; CamOp *c = oi >= 0 && oi < F.nops ? otx_camop(oi) : NULL;
    if (c) { fb->dia = c->p.tool_dia; fb->type = c->p.tool_type; fb->corner_r = c->p.corner_r; fb->tip_angle = c->p.tip_angle; }
    else if (oi >= 0 && oi < F.nops && F.ops[oi].raw) {
        const Op *o = &F.ops[oi]; if (o->raw_n >= 0x358) memcpy(&fb->dia, o->raw + 0x350, 8); fb->type = otx_s16(o, 0x34c); }
    return fb;
}
/* why the motions of op I cannot be cut (NULL = they can) */
static const char *vf_motions_unsup(const NcMotion *m, int n, int i) {
    int cuts = 0; Tool fb;
    for (int k = 0; k < n; k++) {
        if (m[k].op_index != i || m[k].kind == NCM_TOOL) continue;
        cuts = 1;
        if (m[k].has_ax) return "5-axis moves (not simulated)";
        if (m[k].spec & NCS_ROTARY) return "rotary axis moves (not simulated)";
        if (m[k].spec & NCS_LATHE) return "lathe moves in an operation that is not a lathe one";
        if (m[k].spec & NCS_BAD_VIEW) return "a tool plane that could not be read";
        if (vf_tool_of(&m[k], &fb)->dia <= 0 || m[k].tool < 0) return "its tool has no usable definition";
    }
    return cuts ? NULL : "no toolpath";
}
/* ---- tool collisions (formats/simulator.md 12) */
static unsigned char *vf_hits;                          /* per motion: the VFE_* bits its cut found (valid below vf_pos) */
static int vf_check_bits(void) { return (vf_set.coll_holder ? VFE_HOLDER : 0) | (vf_set.coll_shank ? VFE_SHANK : 0) | (vf_set.coll_shoulder ? VFE_SHOULDER : 0) | (vf_set.coll_flute ? VFE_FLUTE : 0); }
static void vf_build_tools(void) {                      /* every motion's tool, at the launch (the notes need to know them all) */
    Tool fb;
    for (int i = 0; i < vfnm; i++) { const NcMotion *m = &vfm[i]; if (m->kind == NCM_TOOL || vf_turns(m) || m->tool < 0) continue;
        VfTlEnt *e = vf_tl_at(m->tool); if (e->ok) continue;
        e->ok = vf_tool(vf_tool_of(m, &fb), &e->t) ? 1 : -1; }
}
/* the Collision Report's rows: the motions with collisions up to the current one, runs of the same ones as one
   (CollisionSummary.StoreCollision: RangeDictionary). Returns how many; ROW (NULL = only count) < that. */
int vf_coll_rows(VfCollRow *row, int max) {
    int n = 0;
    for (int i = 0, j; vf_hits && i < vf_pos; i = j) {
        for (j = i + 1; j < vf_pos && vf_hits[j] == vf_hits[i]; j++) ;
        if (!vf_hits[i]) continue;
        if (row && n < max) {
            row[n].from = i + 1; row[n].to = j;
            snprintf(row[n].move, sizeof row[n].move, "%d - %d", i + 1, j);   /* "{0} - {1}" From, To (moves counted as in the Move List) */
            /* VerificationHelper_CollisionReported: bits Flute 1, Shaft 2, Arbor 4, Holder 8, each "{0} - {1}" with the stock, the pair
               in the enum's order (ToolComponents Holder / Arbor / Shaft / Flute before Stock); names CollisionReport resources */
            static const char *const N[4] = { "Cutting Length", "Shoulder", "Shank", "Holder" };
            size_t k = 0; row[n].what[0] = 0;
            for (int b = 0; b < 4; b++) if (vf_hits[i] >> b & 1) { snprintf(row[n].what + k, sizeof row[n].what - k, "%s%s - In-Progress-Stock", k ? "\n" : "", N[b]); k = strlen(row[n].what); }
        }
        n++;
    }
    return n;
}
/* double click in the Collision Report (ApplyRunToSelectedCollision): to the move before the range */
void vf_coll_goto(int r) {
    int n = vf_coll_rows(NULL, 0); if (r < 0 || r >= n) return;
    VfCollRow *t = malloc(n * sizeof *t); vf_coll_rows(t, n);
    int to = t[r].from - 1; free(t);
    vf_playing = 0; vf_run = 0; vf_seek(to);
}
/* The Precision slider (ubvs mainwindow.baml PrecisionSlider, LazyValue = PrecisionIndex; MainWindowViewModel.PrecisionIndex setter):
 * the new index is stored, then MainWindow.ConfirmSimulationReset("Precision", category 8) asks - only when the Verify simulation has
 * started (IsSimulationStarted: OverallMoveNumber != 0) - "This action requires the current simulation (Verify) to be reset. Do you
 * want to continue?" (UbvsResources ConfirmSimulationResetMessage / ...PrecisionChangeTitle, MessageBox OKCancel, Question). OK:
 * FireSimulationResetRequired (the run goes back to the start; the engine field is made again at the new precision); Cancel: the
 * old index is put back. Index 10 (adaptive) is taken as 5 by the engine port (verify.c mw_try; not handled). */
int vf_precision_set(int idx) {
    if (idx < 0) idx = 0; if (idx > 10) idx = 10;
    if (idx == vf_set.precision) return 1;
    if (vf_on && vf_pos > 0) {
        const char *msg = "This action requires the current simulation (Verify) to be reset. Do you want to continue?";
        int ok = cui_hooks.ask_ok_cancel ? cui_hooks.ask_ok_cancel("Precision", msg) : cui_script_ok;
        if (!ok) return 0;
    }
    vf_set.precision = idx;
    if (vf) vf->mw_prec_index = idx;
    if (vf_on) { vf_playing = 0; vf_run = 0; vf_to_start(); }
    return 1;
}
/* a Collision Checking setting changed: the run is cut again to where it is (ours; Mastercam applies it to the moves after, McamVerification
   parameters) - so that the report is complete */
void vf_coll_changed(void) {
    if (!vf_on) return;
    int at = vf_pos;
    vf_to_start();
    vf_seek(at);
}
/* the turning half's */
static void vf_turn_notes(char *o, size_t n) {
    char h[400] = "", fx[120] = ""; int thread = 0;
#define NOTE(...) do { size_t k = strlen(o); if (k && k + 2 < n) { o[k++] = '\n'; o[k] = 0; } snprintf(o + k, n - k, __VA_ARGS__); } while (0)
    for (int i = 0; i < vt->ntl; i++) { const LvTool *t = &vt->tl[i]; char id[24]; snprintf(id, sizeof id, "T%d", t->t.num);
        if (!t->nhold && !strstr(h, id)) { size_t k = strlen(h); snprintf(h + k, sizeof h - k, "%s%s", k ? ", " : "", id); } }
    for (int i = 0; i < vfnm; i++) if (vfm[i].lead > 0) thread = 1;
    static const char *const FN[4] = { "left chuck", "right chuck", "tailstock", "steady rest" };
    for (int c = 2; c < 6; c++) if (vt->has[c]) { size_t k = strlen(fx); snprintf(fx + k, sizeof fx - k, "%s%s", k ? ", " : "", FN[c - 2]); }
    if (!vf_set.lcoll_holder) NOTE("Turning: holder collisions are NOT checked (switched off).");
    else if (h[0]) NOTE("Turning: holder collisions are NOT checked for lathe %s: the holder's shape is not known.", h);
    if (fx[0]) NOTE("Shown, but collisions with it are NOT checked: %s.", fx);
    if (thread) NOTE("Threads are cut as rings one lead apart, not as a helix.");
    if (vt->st.kept_loose) NOTE("A cut off part stays: no chuck, tailstock or steady rest is there to tell which piece goes.");
#undef NOTE
}
/* what the run does not check or only approximates (ours), shown as long as the window is open: a tool without holder data must not look clear */
static float *vfx_v; static int vfx_n = -1, vfx_sld, vfx_occ, vfx_srf_ours; static char vfx_key[512];   /* the fixtures' mesh (vf_fix_build) */
static float *vfw_v; static int vfw_n = -1, vfw_sld, vfw_occ, vfw_srf_ours, vfw_set; static char vfw_key[512];   /* the workpiece's mesh (vf_wp_build) */
static void vf_fix_build(void);
void vf_notes(char *o, size_t n) {
    o[0] = 0;
    if (!vf_on) return;
    char a[400] = "", b[400] = "", c[400] = ""; int bits = vf_check_bits();
    for (int i = 0; i < vf_ntl; i++) {
        if (vf_tls[i].ok != 1) continue;
        const VfTool *vt1 = &vf_tls[i].t; int t = vf_tls[i].num;
        size_t k = strlen(a), q = strlen(b), s = strlen(c);
        if (!(vt1->parts & VFE_HOLDER)) snprintf(a + k, sizeof a - k, "%sT%d", k ? ", " : "", t);
        const Tool *tl = mcam_tool(&F, t);
        if (vt1->approx && !(tl && tl->type == 10)) snprintf(b + q, sizeof b - q, "%sT%d", q ? ", " : "", t);   /* (a flat end mill is that cylinder) */
        if ((bits & VFE_SHANK && !(vt1->parts & VFE_SHANK)) || (bits & VFE_SHOULDER && vt1->fl <= 0)) snprintf(c + s, sizeof c - s, "%sT%d", s ? ", " : "", t);
    }
    if (!(bits & VFE_HOLDER)) snprintf(o, n, "Holder collisions are NOT checked (switched off).");
    else if (a[0]) snprintf(o, n, "Holder collisions are NOT checked for %s: no holder data.", a);
    size_t k = strlen(o);
    if (c[0]) { snprintf(o + k, n - k, "%sShank / shoulder collisions are NOT checked for %s: no tool lengths.", k ? "\n" : "", c); k = strlen(o); }
    if (b[0]) { snprintf(o + k, n - k, "%sThe shape of %s is not known: cut as a plain cylinder.", k ? "\n" : "", b); k = strlen(o); }
    if (!vt) {                                          /* the Backplot/Verify Options fixtures (SIM-FIX3: the levels rule is ours) */
        static int fl[4096]; int fn = 0; char ff[260]; int kind = vfo_fixtures(fl, 4096, &fn, ff, sizeof ff);
        if (kind == 1 || kind == 2) { vf_fix_build();
            if (vfx_sld) { snprintf(o + k, n - k, "%sFixtures: %d solid(s) drawn with the display's facets (ours) - Mastercam facets them with the Parasolid kernel (sld_to_stl), not portable.", k ? "\n" : "", vfx_sld); k = strlen(o); }
            if (vfx_srf_ours) { snprintf(o + k, n - k, "%sFixtures: %d surface(s) of a kind whose facetting is not ported drawn with the display's facets (ours).", k ? "\n" : "", vfx_srf_ours); k = strlen(o); } }
        if (kind) snprintf(o + k, n - k, "%sFixtures are shown, but collisions with them are NOT checked.", k ? "\n" : "");
    }
    if (vt) vf_turn_notes(o, n);
}
static void vf_apply(int i) {                           /* cut motion i with its tool */
    const NcMotion *m = &vfm[i];
    if (vt_on() && vf_turns(m)) {                       /* turning, part handling (a tool change record may stand before either) */
        vf_hits[i] = (unsigned char)lv_apply(vt, vfm, vfnm, vfr, i, (vf_set.lcoll_holder ? LV_HOLDER : 0) | (vf_set.lcoll_insert ? LV_RAPID : 0), vf_opseq ? vf_opseq[i] : 0, vf_nop);
        return;
    }
    if (vt_on()) { vf_grid_from_turned(); vt_done = 1; }
    if (m->kind == NCM_TOOL || vf_turns(m)) return;     /* (turning after milling was left out: vf_start_x) */
    Tool fb; const Tool *tl = vf_tool_of(m, &fb);
    if (tl->dia <= 0 || m->tool < 0) return;
    VfTlEnt *e = vf_tl_at(m->tool);
    if (!e->ok) e->ok = vf_tool(tl, &e->t) ? 1 : -1;
    vf->key = vf_opseq ? vf_opseq[i] : 0;               /* the cut colour key: this operation's index */
    vf->check = vf_check_bits(); vf->hitkey = vf_nop;   /* (the key after the operations': the collision colour) */
    vf->hit = 0;
    if (e->ok == 1) {                                   /* the op's holder (its ASSOC 31 record; the cached tool is per number: set per op) */
        double sec[3 * 64]; int32_t hid = 0; int hn = mcam_op_holder(&F, m->op_index, sec, 64, &hid);
        vf_tool_holder(&e->t, sec, hn, hid);
        vf_cut(vf, &e->t, m, m->frame ? &vfr[m->frame] : NULL);
    }
    vf_hits[i] = (unsigned char)vf->hit;
}
/* MachineSimulationPlayer.rst_JumpTo (mwsimstreammanager): a position before the current one (or a jump without forward motion)
   is MachineSimulation.JumpTo, which for a Verification only moves the step context - the stock keeps every cut made so far; a
   later position is simulated forward from where the run is (rst_StandardPlay with GoToPosition). Back to the uncut stock only
   through a reset (vf_to_start: ResetSimulation / ApplyReset -> ResetToInitialStock). Forward from an earlier position cuts the
   moves again from there. */
void vf_seek(int target) {                              /* the run at motion TARGET: [0, target) */
    if (target < 0) target = 0; if (target > vfnm) target = vfnm;
    if (target < vf_pos) vf_pos = target;
    while (vf_pos < target) { vf_apply(vf_pos); vf_pos++; }
    vf_dirty = 1;
}
/* ---- Compare (formats/simulator.md 8) --------------------------------------------------------------------------------
 * ubvs.dll: the "Compare" tool window (mainwindow.baml twStockCompare), MainWindowViewModel (StockCompareComboBoxSource,
 * OnUpdateStockCompareComboBoxSelectedItem, ApplyRefresh, StockToLeave), StockCompareGrid, CompareWindowViewModel.ApplyOk.
 * The deviation itself is ModuleWorks (McamVerification.SetTarget / DeviationOffset): OURS - the stock's height per cell
 * minus the target's top at that cell (vf_target_top) minus the applied stock to leave; no target under a cell = +inf.
 * The "Workpiece" item: Mastercam inserts it when MachSim sent a workpiece (OnSetupCompleted e.WorkpieceSet): the session's
 * AddWorkpiece (vf_wp_build, SIM-WP1) - every visible, unblanked surface, solid and mesh that is not a fixture. */
int vf_cmp_open, vf_cmp_nitems, vf_cmp_sel = -1, vf_cmp_need_refresh, vf_cmp_applied;
VfCmpItem vf_cmp_items[16];
static double *vf_cmp_top;                              /* the target's top per cell (NULL = no target) */
static double vf_cmp_off;                               /* DeviationOffset (the applied stock to leave) */
static int vf_cmp_an; static double vf_cmp_aend[VF_CMP_MAX]; static float vf_cmp_argb[VF_CMP_MAX][3];   /* the applied colour scheme */
static double *vf_cmp_tri; static int vf_cmp_ntri;      /* the target itself (a grid made later needs it again) */
static void vf_cmp_retarget(void) {
    free(vf_cmp_top); vf_cmp_top = NULL;
    if (vf && vf_cmp_ntri > 0) vf_cmp_top = vf_target_top(vf, vf_cmp_tri, vf_cmp_ntri);
}
static void vf_cmp_set_target_tris(const double *t, int n) {
    free(vf_cmp_tri); vf_cmp_tri = NULL; vf_cmp_ntri = 0;
    if (t && n > 0 && (vf_cmp_tri = malloc((size_t)n * 9 * sizeof *t))) { memcpy(vf_cmp_tri, t, (size_t)n * 9 * sizeof *t); vf_cmp_ntri = n; }
    vf_cmp_retarget();
    vf_cmp_need_refresh = 1;                            /* NeedRefresh = true */
    vf_dirty = 1;
}
static int vf_cmp_workpiece_tris(double **out) {        /* the workpiece AddWorkpiece sent (vf_wp_build) */
    int n = vfw_set && vfw_n > 0 ? vfw_n / 3 : 0;
    if (n <= 0) { *out = NULL; return 0; }
    double *t = malloc(sizeof(double) * 9 * (size_t)n);
    for (int k = 0; k < n; k++) for (int v = 0; v < 3; v++) for (int c = 0; c < 3; c++) t[9 * k + 3 * v + c] = vfw_v[9 * (3 * k + v) + c];
    *out = t; return n;
}
static void vf_cmp_setup(void) {                        /* the combo at setup: Browse..., plus Workpiece (inserted at 0, selected) */
    vf_cmp_nitems = 0; vf_cmp_sel = -1; vf_cmp_applied = 0; vf_cmp_need_refresh = 0; vf_cmp_off = 0;
    vf_cmp_set_target_tris(NULL, 0); vf_cmp_need_refresh = 0;
    int has_wp = vfw_set && vfw_n > 0;                  /* TryToSetTargets: Kinematics.Workpieces not empty */
    if (has_wp) { vf_cmp_items[vf_cmp_nitems].kind = VF_CMP_WORKPIECE; vf_cmp_items[vf_cmp_nitems].path[0] = 0; vf_cmp_nitems++; }
    vf_cmp_items[vf_cmp_nitems].kind = VF_CMP_BROWSE; vf_cmp_items[vf_cmp_nitems].path[0] = 0; vf_cmp_nitems++;
    vf_cmp_sel = has_wp ? 0 : 1;
    if (has_wp) vf_cmp_select(0);                        /* the workpiece is the target from the start (TryToSetTargets: SetTargets) */
}
void vf_cmp_show(int on) { vf_cmp_open = on != 0; vf_dirty = 1; }
int vf_cmp_select(int i) {
    if (i < 0 || i >= vf_cmp_nitems || vf_cmp_items[i].kind == VF_CMP_BROWSE) return 0;
    vf_cmp_sel = i;
    double *t = NULL; int n = 0;
    if (vf_cmp_items[i].kind == VF_CMP_WORKPIECE) n = vf_cmp_workpiece_tris(&t);
    else n = cam3d_stl_load(vf_cmp_items[i].path, &t);  /* ManagedFactory.CreateMesh(units, file); ours: in part units, world */
    vf_cmp_set_target_tris(t, n); free(t);
    return n > 0;
}
int vf_cmp_add_stl(const char *path) {                  /* SetStockCompareStl: the file once, at the end, selected */
    double *t = NULL; int n = cam3d_stl_load(path, &t); free(t);
    if (n <= 0) return 0;
    int at = -1;
    for (int i = 0; i < vf_cmp_nitems; i++) if (vf_cmp_items[i].kind == VF_CMP_STL && !strcmp(vf_cmp_items[i].path, path)) at = i;
    if (at >= 0) { for (int i = at; i + 1 < vf_cmp_nitems; i++) vf_cmp_items[i] = vf_cmp_items[i + 1]; vf_cmp_nitems--; }
    if (vf_cmp_nitems >= 16) return 0;
    vf_cmp_items[vf_cmp_nitems].kind = VF_CMP_STL; snprintf(vf_cmp_items[vf_cmp_nitems].path, sizeof vf_cmp_items[0].path, "%s", path);
    vf_cmp_nitems++;
    return vf_cmp_select(vf_cmp_nitems - 1);
}
int vf_cmp_can_refresh(void) { return vf_on && vf_cmp_need_refresh && vf_cmp_sel >= 0 && vf_cmp_items[vf_cmp_sel].kind != VF_CMP_BROWSE; }   /* ApplyCanRefresh */
void vf_cmp_refresh(void) {                             /* ApplyRefresh: DeviationOffset = StockToLeave, the colour scheme updated */
    if (!vf_cmp_can_refresh()) return;
    vf_cmp_off = vf_set.stock_to_leave;
    vf_cmp_an = vf_set.cmp_n;
    for (int i = 0; i < vf_cmp_an; i++) { vf_cmp_aend[i] = vf_set.cmp_end[i]; for (int c = 0; c < 3; c++) vf_cmp_argb[i][c] = vf_set.cmp_rgb[i][c] / 255.f; }
    vf_cmp_need_refresh = 0; vf_cmp_applied = 1; vf_dirty = 1;
}
void vf_cmp_set_stl(double v) { if (vf_set.stock_to_leave != v) { vf_set.stock_to_leave = v; vf_cmp_need_refresh = 1; } }
void vf_cmp_options(double tol) {                       /* CompareWindowViewModel.ApplyOk: only with Tolerance > 0; the count stays */
    if (!(tol > 0)) return;
    int n = vf_set.cmp_n, neg = n / 2, pos = n - neg - 1, k = 0;
    for (int i = 0; i < neg; i++) vf_set.cmp_end[k++] = -tol * pow(2.0, neg - i - 1);
    for (int j = 0; j < pos; j++) vf_set.cmp_end[k++] = tol * pow(2.0, j);
    vf_set.cmp_end[k] = INFINITY;
    vf_cmp_need_refresh = 1;
}
/* the grid lists the items last to first (StockCompareColors getter); a row's Start = the previous item's End ("Min" for the
   first item), its End = its own ("Max" for the last); editing pushes the neighbours to keep the order (Increase / Decrease) */
static int vf_cmp_item_of_row(int row) { return vf_set.cmp_n - 1 - row; }
void vf_cmp_row(int row, char *start, size_t ns, char *end, size_t ne, unsigned char rgb[3]) {
    int k = vf_cmp_item_of_row(row);
    if (k < 0 || k >= vf_set.cmp_n) { start[0] = end[0] = 0; return; }
    if (k == 0) snprintf(start, ns, "Min"); else snprintf(start, ns, "%g", (float)vf_set.cmp_end[k - 1]);   /* Resources.StockCompareMin; float.ToString() */
    if (k == vf_set.cmp_n - 1) snprintf(end, ne, "Max"); else snprintf(end, ne, "%g", (float)vf_set.cmp_end[k]);
    memcpy(rgb, vf_set.cmp_rgb[k], 3);
}
void vf_cmp_set_value(int row, int start, double v) {
    int k = vf_cmp_item_of_row(row);
    if (start) k--;                                      /* StartValue sets prevItem.EndValue */
    if (k < 0 || k >= vf_set.cmp_n - 1) return;          /* "Min" / "Max" are read-only */
    double old = vf_set.cmp_end[k];
    vf_set.cmp_end[k] = v;
    if (v == old) return;
    if (v > old) { for (int i = k + 1; i < vf_set.cmp_n; i++) if (vf_set.cmp_end[i] < v) vf_set.cmp_end[i] = v; }   /* Increase */
    else for (int i = k - 1; i >= 0; i--) if (vf_set.cmp_end[i] > v) vf_set.cmp_end[i] = v;                          /* Decrease */
    vf_cmp_need_refresh = 1;
}
void vf_cmp_set_color(int row, const unsigned char rgb[3]) {
    int k = vf_cmp_item_of_row(row);
    if (k < 0 || k >= vf_set.cmp_n) return;
    memcpy(vf_set.cmp_rgb[k], rgb, 3); vf_cmp_need_refresh = 1;
}
static float *vf_cmp_colors(void) {                      /* per cell: the applied band of z - (top + offset) (ours) */
    if (!vf || !vf_cmp_open || !vf_cmp_applied || !vf_cmp_top || vf_cmp_an <= 0) return NULL;
    size_t nc = (size_t)vf->nx * vf->ny;
    float *c = malloc(nc * 3 * sizeof(float)); if (!c) return NULL;
    for (size_t i = 0; i < nc; i++) {
        double d = vf_cmp_top[i] < -1e299 ? INFINITY : vf_top(vf, i, NULL) - (vf_cmp_top[i] + vf_cmp_off);
        int b = vf_cmp_an - 1;
        for (int k = 0; k < vf_cmp_an; k++) if (d <= vf_cmp_aend[k]) { b = k; break; }
        memcpy(c + 3 * i, vf_cmp_argb[b], 12);
    }
    return c;
}
void vf_cmp_dump(void) {
    printf("    compare open %d items", vf_cmp_open);
    for (int i = 0; i < vf_cmp_nitems; i++) printf(" [%s%s]", vf_cmp_items[i].kind == VF_CMP_BROWSE ? "Browse..." : vf_cmp_items[i].kind == VF_CMP_WORKPIECE ? "Workpiece" : vf_cmp_items[i].path, i == vf_cmp_sel ? "*" : "");
    printf(" stl %g need_refresh %d applied %d target %d\n", vf_set.stock_to_leave, vf_cmp_need_refresh, vf_cmp_applied, vf_cmp_ntri > 0);
    if (vt_on() && vf_cmp_open && vf_cmp_applied && !vf) vf_grid_from_turned();
    for (int r = 0; r < vf_set.cmp_n; r++) { char a[32], b[32]; unsigned char c[3]; vf_cmp_row(r, a, sizeof a, b, sizeof b, c);
        printf("    compare row %d #%02X%02X%02X %s .. %s\n", r, c[0], c[1], c[2], a, b); }
    if (vf && vf_cmp_open && vf_cmp_applied && vf_cmp_top) {   /* the cells per applied band */
        int cnt[VF_CMP_MAX] = { 0 }; size_t nc = (size_t)vf->nx * vf->ny;
        for (size_t i = 0; i < nc; i++) { double d = vf_cmp_top[i] < -1e299 ? INFINITY : vf_top(vf, i, NULL) - (vf_cmp_top[i] + vf_cmp_off);
            int b = vf_cmp_an - 1; for (int k = 0; k < vf_cmp_an; k++) if (d <= vf_cmp_aend[k]) { b = k; break; } cnt[b]++; }
        printf("    compare cells"); for (int k = 0; k < vf_cmp_an; k++) printf(" %d", cnt[k]); printf("\n");
    }
}
/* ---- the cut colours (formats/simulator.md 9) ---------------------------------------------------------------------------
 * ubvs.dll MainWindowViewModel.UpdateColorScheme: Color Loop off -> WorkpieceDrawMode 12 with one colour, Scheme[0]
 * (UbvsCustomSettings.Scheme[0] = Colors.Yellow; OptionsXaml.resx GraphicsOptionsDefaultCutColorTextBlock_Text "First color
 * used as material removal color in verification mode if color loop is disabled."); Color Loop on -> drawMode Operation
 * (WorkpieceDrawMode 3: operation k -> Scheme[k % n]) or Toolnumber (WorkpieceDrawMode 2: the operation's tool ->
 * Scheme[toolColorIdx % n]). The faces never cut keep the mesh colour, RenderingSettings StockColor
 * (SimStreamAbstractRenderer.UpdateRenderSettings: verifier.MeshColor = GetStockColor()). Compare (ShowGouges) wins over
 * both (UpdateColorScheme's first branch). Which faces count as cut is ModuleWorks' (native); ours: a cell a cut lowered
 * (its top) and the inner wall on its low side (vf_mesh_ex wall_low); the stock's outer sides stay StockColor. */
/* MainWindowViewModel.UpdateColorScheme's WorkpieceDrawMode: 12 Color Loop off, 3 by operation, 2 by tool (verify.h mw_draw_mode) */
static int vf_draw_mode(void) { return !vf_set.color_loop ? 12 : vf_set.loop_by_tool ? 2 : 3; }
static const unsigned char *vf_cut_rgb(int key) {
    static const unsigned char red[3] = { 255, 0, 0 };
    if (key >= vf_nop && vf_nop > 0) return red;        /* a collision: "The collision displays in red" (RibbonHomeTabPlaybackGroupCollisionCheckingPopupButton's tip; the shade NOT DECODED) */
    if (vf_set.scheme_n <= 0) return vf_set.stock_rgb;
    if (!vf_set.color_loop) return vf_set.scheme_rgb[0];
    int ci = key;
    if (vf_set.loop_by_tool) { ci = vf_toolci && key >= 0 && key < vf_nop ? vf_toolci[key] : -1; if (ci < 0) ci = 0; }   /* UpdateOperationSlider: < 0 -> 0 */
    return vf_set.scheme_rgb[ci % vf_set.scheme_n];
}
/* ModuleWorks.Util.ColorConversion (mwmanagedutil.dll, ilspy ~/mastercam-re/dotnet/mwmanagedutil/ColorConversion.cs) RGBtoHSV /
   HSVtoRGB, float as there; ColorProgressBar.OnValidateColorIntervalsProperty: the not yet simulated part of a segment =
   the colour with v = min(v * 1.2, 1), s * 0.3 */
static void vf_bar_light(const unsigned char c[3], unsigned char o[3]) {
    float r = c[0] / 255.f, g = c[1] / 255.f, b = c[2] / 255.f, mn = fminf(r, fminf(g, b)), v = fmaxf(r, fmaxf(g, b)), d = v - mn, h = 0, s = 0;
    if (v != 0) {
        s = d / v;
        if (d != 0) { h = r == v ? (g - b) / d : g == v ? 2 + (b - r) / d : 4 + (r - g) / d; h *= 60; if (h < 0) h += 360; }
    }
    v = fminf(v * 1.2f, 1.f); s *= 0.3f;
    if (s == 0) { o[0] = o[1] = o[2] = (unsigned char)(255.f * v); return; }
    h /= 60; int i = (int)floorf(h); float f = h - i, p = v * (1 - s), q = v * (1 - s * f), t = v * (1 - s * (1 - f));
    float R, G, B;
    switch (i) { case 0: R = v; G = t; B = p; break; case 1: R = q; G = v; B = p; break; case 2: R = p; G = v; B = t; break;
                 case 3: R = p; G = q; B = v; break; case 4: R = t; G = p; B = v; break; default: R = v; G = p; B = q; break; }
    o[0] = (unsigned char)(255.f * R); o[1] = (unsigned char)(255.f * G); o[2] = (unsigned char)(255.f * B);
}
/* The position bar under the slider (mainwindow.baml GrayOutColorProgressBar, ZIndex 1 below the Slider's 2, BorderThickness 4,0,4,0;
   formats/simulator.md 3.2 / 9). ubvs MainWindowViewModel.UpdateOperationSlider: one ColorInterval per operation with moves, Value =
   the moves so far - 1, Color = Scheme[0] (Color Loop off), Scheme[i % n] (drawMode Operation) or Scheme[max(toolColorIdx, 0) % n]
   (Toolnumber) - the cut colour of that operation (vf_cut_rgb). The bar's Value = SimulationProgressValue = the player's
   SimulatedPosition.OverallMoveNumber (0-based: Move ID - 1). GrayOutPosition is set only by Restrict Drawing (greyed here): null.
   Ours: the moves are our steps and the operation index is vf_opseq's (as the cut colours). Returns the interval count. */
int vf_bar(VfBarSeg *seg, int max, int *value) {
    *value = vf_pos > 0 ? vf_pos - 1 : 0;
    if (!vf_on || !vf_opseq || vfnm <= 0) return 0;
    int n = 0;
    for (int i = 0; i < vfnm && n < max; i++)
        if (i == vfnm - 1 || vf_opseq[i + 1] != vf_opseq[i]) {
            seg[n].end = i; memcpy(seg[n].fg, vf_cut_rgb(vf_opseq[i]), 3); vf_bar_light(seg[n].fg, seg[n].bg); n++;
        }
    return n;
}
/* ours (tests): vfcolors - the cells per drawn colour */
static void vf_colors_dump(void) {
    if (vt_on()) {                                      /* the turned surface per colour */
        float *kc = malloc((vf_nop + 1) * 3 * sizeof(float)), *mv = NULL, sc[3]; int nv = 0, nt = 0; size_t cap = 0; struct { float c[3]; double a; } t[VF_SCHEME_MAX + 2];
        for (int k = 0; k <= vf_nop; k++) for (int c = 0; c < 3; c++) kc[3 * k + c] = vf_cut_rgb(k)[c] / 255.f;
        for (int c = 0; c < 3; c++) sc[c] = vf_set.stock_rgb[c] / 255.f;
        lv_mesh(vt, kc, vf_nop + 1, sc, &mv, &nv, &cap);
        for (int i = 0; i + 2 < nv; i += 3) { const float *a = mv + 9 * (size_t)i, *b = a + 9, *c = a + 18; double u[3], w[3];
            for (int k = 0; k < 3; k++) { u[k] = b[k] - a[k]; w[k] = c[k] - a[k]; }
            double ar = sqrt(pow(u[1] * w[2] - u[2] * w[1], 2) + pow(u[2] * w[0] - u[0] * w[2], 2) + pow(u[0] * w[1] - u[1] * w[0], 2)) / 2;
            int k = 0; while (k < nt && memcmp(t[k].c, a + 6, 12)) k++;
            if (k == nt) { if (nt > VF_SCHEME_MAX + 1) continue; memcpy(t[nt].c, a + 6, 12); t[nt++].a = 0; }
            t[k].a += ar; }
        printf("    verify colours: color loop %d by %s, turned surface;", vf_set.color_loop, vf_set.loop_by_tool ? "Toolnumber" : "Operation");
        for (int k = 0; k < nt; k++) printf(" #%02X%02X%02X %.2f", (int)lroundf(t[k].c[0] * 255), (int)lroundf(t[k].c[1] * 255), (int)lroundf(t[k].c[2] * 255), t[k].a);
        printf("\n"); free(kc); free(mv); return;
    }
    if (!vf) return;
    size_t nc = (size_t)vf->nx * vf->ny; int ncut = 0;
    struct { unsigned char c[3]; int n; } t[VF_SCHEME_MAX + 1]; int nt = 0;
    size_t ncol = 0;                                    /* columns of the stock (a round / STL stock leaves grid cells outside it) */
    int *mc = malloc((size_t)(vf_nop + 2) * sizeof *mc), nn = mc ? vf_mw_counts(vf, vf_nop + 1, mc) : -1;
    if (nn >= 0) {                                      /* the ModuleWorks field holds the stock: its nails (verify.h vf_mw_counts) */
        for (int k = 0; k <= vf_nop + 1; k++) {
            if (!mc[k]) continue;
            const unsigned char *q = k == 0 ? vf_set.stock_rgb : vf_cut_rgb(k - 1);
            if (k) ncut += mc[k];
            int e = 0; while (e < nt && memcmp(t[e].c, q, 3)) e++;
            if (e == nt) { if (nt > VF_SCHEME_MAX) continue; memcpy(t[nt].c, q, 3); t[nt].n = 0; nt++; }
            t[e].n += mc[k];
        }
        free(mc);
        printf("    verify colours: color loop %d by %s, %d of %d nails cut;", vf_set.color_loop, vf_set.loop_by_tool ? "Toolnumber" : "Operation", ncut, nn);
        for (int k = 0; k < nt; k++) printf(" #%02X%02X%02X %d", t[k].c[0], t[k].c[1], t[k].c[2], t[k].n);
        if (vf_set.show_edges) printf("; Show Edges: %d edge lines", vf_edge_count);
        printf("\n");
        return;
    }
    free(mc);
    for (size_t i = 0; i < nc; i++) {
        int key; double z = vf_top(vf, i, &key);
        if (z == -INFINITY && key < 0) continue;
        ncol++;
        const unsigned char *q = key < 0 ? vf_set.stock_rgb : vf_cut_rgb(key);
        if (key >= 0) ncut++;
        int k = 0; while (k < nt && memcmp(t[k].c, q, 3)) k++;
        if (k == nt) { if (nt > VF_SCHEME_MAX) continue; memcpy(t[nt].c, q, 3); t[nt].n = 0; nt++; }
        t[k].n++;
    }
    printf("    verify colours: color loop %d by %s, %d of %zu cells cut;", vf_set.color_loop, vf_set.loop_by_tool ? "Toolnumber" : "Operation", ncut, ncol);
    for (int k = 0; k < nt; k++) printf(" #%02X%02X%02X %d", t[k].c[0], t[k].c[1], t[k].c[2], t[k].n);
    printf("\n");
}
/* the fixtures of Backplot/Verify Options (FindDatabaseFixtureEntities -> FUN_18003f070 -> the listener's fixture interface, machsim
   FUN_1800b0060: kind + list + file kept in the project settings +0x238; FUN_1801ef5b0 makes the meshes -> SetFixtures; FixtureRendering.cs:
   drawn in RenderingSettings FixtureColor while FixtureVis). Kind 1 (machsim FUN_180832fc0 -> FUN_180832d30): every database entity of
   the mask 0x110100 (surfaces, solids, polygonal meshes; get_raw_ent) that is not blanked (sel bit 0x100), whose level is in the list,
   and that FUN_180833710 takes (not a solid with SOLID_ID +0x70 bit 4, a Boolean's tool solid); kind 2 (FUN_180832500): those of the
   mask by entity id, not blanked; 3 = the STL file (FUN_180832c10). Ours: the triangles are the display's tessellation - machsim's
   FUN_180831560 (FUN_180831c00 solids / FUN_180831a00 meshes / FUN_180831e00 surfaces) tessellates at the workpiece tolerance
   (settings +0x2b8 <- the reset session's fourth value, mcverify 0x7b8), NOT DECODED. A blanked solid is skipped (SOLID_ID sel +0x04 bit 0x100,
   mcam_load.c). FixtureVis CV_SHOW (the default) = opaque, CV_TRANSPARENT = FixtureVisAlpha (RenderableMesh.Draw: alpha = GetAlpha() only while CV_TRANSPARENT, else 1; the
   transparent items are drawn after the rest, RenderingComponent.RenderItem -> transparentItems). Rebuilt with the mesh. */
static void vf_fix_tri(const float *a, const float *b, const float *c, const float rgb[3], float **out, int *nv, size_t *cap) {
    float n[3] = { (b[1] - a[1]) * (c[2] - a[2]) - (b[2] - a[2]) * (c[1] - a[1]), (b[2] - a[2]) * (c[0] - a[0]) - (b[0] - a[0]) * (c[2] - a[2]),
                   (b[0] - a[0]) * (c[1] - a[1]) - (b[1] - a[1]) * (c[0] - a[0]) };
    float L = sqrtf(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]); if (L > 0) for (int k = 0; k < 3; k++) n[k] /= L;
    const float *P[3] = { a, b, c };
    for (int v = 0; v < 3; v++) {
        if ((size_t)(*nv + 1) * 9 > *cap) { *cap = *cap ? *cap * 2 : 9216; *out = realloc(*out, *cap * sizeof(float)); if (!*out) abort(); }
        float *q = *out + (size_t)*nv * 9; for (int k = 0; k < 3; k++) { q[k] = P[v][k]; q[3 + k] = n[k]; q[6 + k] = rgb[k]; } (*nv)++;
    }
}
static void vf_fix_tris18(const float *t, int n, const float rgb[3], float **out, int *nv, size_t *cap) {   /* 18 floats a triangle (scene_*_tris) */
    for (int i = 0; i < n; i++) vf_fix_tri(t + 18 * i, t + 18 * i + 6, t + 18 * i + 12, rgb, out, nv, cap);
}
static int vf_in(const int *l, int n, int v) { for (int i = 0; i < n; i++) if (l[i] == v) return 1; return 0; }
int vf_fix_count;                                       /* the fixture triangles drawn (tests) */
/* the initial stock (RenderableKinematicNode IsStock: KinematicTree.AddStock's mesh = the stock as sent before cutting; drawn in
   InitialStockColor while InitialStockVis is not CV_HIDE, at InitialStockAlpha when CV_TRANSPARENT). Ours: our engine's stock
   at the start (after the stock model's precut), meshed once in vf_start_x */
static float *vf_ism; static int vf_ism_n;
/* SIM-MESH1 (decoded 2026-12-19): machsim FUN_180831560(mesh, ent, tol) by the entity's kind - a solid (FUN_180833c40) FUN_180831c00, a
   polygonal mesh (FUN_180833c30) FUN_180831a00, else a surface FUN_180831e00; tol = the settings' +0x2b8 (the reset session's workpiece
   tolerance, "Tolerance - workpiece" of the units). Solid / mesh: FUN_180832430(ent +0x34 idn, tol) -> FUN_180833730 writes a temp STL with
   mccore wr_stl(tol, file, name, idn, 0 = binary, 1 = quiet, 0 = no view, 1 = any level, 0) (import 0x180ca09a0) and FUN_180832c10 reads it
   back: a solid goes through sld_to_stl (mcgeomsld ps_stl_output -> Parasolid PK_TOPOL_render_facet: the Parasolid kernel, not portable -
   ours: OCCT's BRepMesh at that tolerance with mcgeomsld's Parasolid options (occt_mesh_xt_stock), the APPROVED APPROXIMATION MW-SOLID as
   for the workpiece (user decision); the display's facets only when OCCT cannot mesh it, counted), a polygonal mesh through copyPmeshToStlFile (mccore @1806cf480: each of its polygons, GetSTLPoly, as
   floats - ours: the mesh's own triangles). Surface: init_poly_space, generate_surf_triangles(ent, tol, &idx, &pts) (mccore @1806fbc60 =
   make_surf_polygons(1, 0, ent, tol, 0, 0, ..) @1806fbda0), free_poly_space, FUN_180830f10 builds the mesh from the index triples - ours:
   plm_mesh (mcpartline_mesh.c, the make_surf_polygons port: untrimmed NURBS and trimmed surfaces on a NURBS base); another surface kind keeps
   the display's facets (counted, the amber note names them). The result is kept until the fixture list, the tolerance or the part changes. */
static void vf_fix_build(void) {
    static int list[4096]; int n = 0; char file[260]; int kind = vfo_fixtures(list, 4096, &n, file, sizeof file);
    double tol = vfo_workpiece_tol();
    char key[512]; int kl = snprintf(key, sizeof key, "%d %d %.17g %d %d %d %d %u %s|", kind, n, tol, F.nents, F.nsolids, F.nsurfs, F.nmeshes, (unsigned)scene_part_gen, file);
    for (int i = 0; i < n && kl < (int)sizeof key - 12; i++) kl += snprintf(key + kl, sizeof key - kl, "%d,", list[i]);
    if (vfx_n >= 0 && !strcmp(key, vfx_key)) return;
    strcpy(vfx_key, key); free(vfx_v); vfx_v = NULL; vfx_n = 0; vfx_sld = vfx_occ = vfx_srf_ours = 0;
    size_t cap = 0; float **out = &vfx_v; int *nv = &vfx_n; size_t *pc = &cap;
    float rgb[3] = { 1, 1, 1 };                         /* the colour is set when the cache is copied */
    if (kind == 1 || kind == 2) {
        const float *t; int k;
        for (int i = 0; i < F.nsolids; i++) if (!F.solids[i].deleted && !F.solids[i].tool && !F.solids[i].blanked && (kind == 1 ? vf_in(list, n, F.solids[i].level) : F.solids[i].idn > 0 && vf_in(list, n, F.solids[i].idn))) {
            const Solid *S = &F.solids[i];
            if (S->xt && S->xt_size > 0) {              /* MW-SOLID (approved approximation): OCCT's mesh at wr_stl's tolerance */
                char e[300] = ""; double *ot = NULL;
                int no = occt_mesh_xt_stock(S->xt, S->xt_size, mcam_is_metric(&F) ? 1000.0 : 1000.0 / 25.4, tol, &ot, e, sizeof e);
                if (no > 0 && !e[0]) {
                    for (int q = 0; q < no; q++) { float P[3][3]; for (int c = 0; c < 3; c++) for (int a = 0; a < 3; a++) P[c][a] = (float)ot[9 * q + 3 * c + a];
                        vf_fix_tri(P[0], P[1], P[2], rgb, out, nv, pc); }
                    free(ot); vfx_occ++; continue;
                }
                free(ot);
            }
            if ((k = scene_part_solid_tris(i, &t)) > 0) { vf_fix_tris18(t, k, rgb, out, nv, pc); vfx_sld++; } }
        for (int e = 0; e < F.nents; e++) { const Ent *en = &F.ents[e]; if ((en->type != E_SURF && en->type != E_MESH) || en->blanked) continue;
            if (!(kind == 1 ? vf_in(list, n, en->level) : vf_in(list, n, en->idn))) continue;
            if (en->type == E_SURF && en->srf >= 0 && en->srf < F.nsurfs) {
                PlMesh m; const char *why = NULL; int r = tol > 0 ? plm_mesh(&F, &F.surfs[en->srf], tol, &m, &why) : -1;
                if (r >= 0) { for (int q = 0; q < m.ntri; q++) { float P[3][3]; for (int c = 0; c < 3; c++) for (int a = 0; a < 3; a++) P[c][a] = (float)m.xyz[3 * m.tri[3 * q + c] + a];
                        vf_fix_tri(P[0], P[1], P[2], rgb, out, nv, pc); }
                    if (r > 0 || m.ntri) plm_free(&m); continue; }
                vfx_srf_ours++; }
            if ((k = en->type == E_SURF ? scene_part_surf_tris(en->srf, &t) : scene_mesh_tris(en->msh, &t)) > 0) vf_fix_tris18(t, k, rgb, out, nv, pc); }
    } else if (kind == 3) {
        double *d; int k = vfo_stl_tris(file, &d);
        for (int i = 0; i < k; i++) { float p[9]; for (int j = 0; j < 9; j++) p[j] = (float)d[9 * i + j]; vf_fix_tri(p, p + 3, p + 6, rgb, out, nv, pc); }
        free(d);
    }
}
static void vf_fix_mesh(float **out, int *nv, size_t *cap) {
    vf_fix_build();
    float rgb[3] = { vf_set.fixture_rgb[0] / 255.f, vf_set.fixture_rgb[1] / 255.f, vf_set.fixture_rgb[2] / 255.f };
    if (vfx_n > 0) {
        if ((size_t)(*nv + vfx_n) * 9 > *cap) { *cap = (size_t)(*nv + vfx_n) * 9; *out = realloc(*out, *cap * sizeof(float)); if (!*out) abort(); }
        float *q = *out + (size_t)*nv * 9; memcpy(q, vfx_v, (size_t)vfx_n * 9 * sizeof(float));
        for (int i = 0; i < vfx_n; i++) memcpy(q + 9 * i + 6, rgb, sizeof rgb);
        *nv += vfx_n;
    }
    vf_fix_count = vfx_n > 0 ? vfx_n / 3 : 0;
}
/* The Workpiece (SIM-WP1, decoded 2026-12-19, formats/simulator.md 8): at the session's start machsim's session handler
   (mwSessionHandler vtable 0x180ce1788 slot 7, FUN_180195290) calls FUN_1801958d0 -> mwMachsimObjectBVNet slot 122 (+0x3d0, FUN_1801efb40):
   with +0x4e8 clear (set only by the dump mode, ForceDumpModeOn; then the workpiece is an STL file, +0x4f0) it takes
   mcamMachSimParams::GetWorkpieceAllEnts(spindle 1, 0, the workpiece tolerance +0x2b8, excluded ids = the fixture list of kind 2, excluded
   levels = the fixture list of kind 1, no level list) -> FUN_180832d30: get_ent(type 1, mask 0x110100 = surfaces, solids, polygonal meshes)
   = mccore get_ent_univ: a visible level (LevelData::isVisible), not blanked (UnBlanking() == sel bit 0x100); not hidden (eptr_to_dl +0
   == 1, FUN_1808336e0 - Hide is not ported here); not a Boolean's tool solid (FUN_180833710); each entity meshed by FUN_180831560 (as the
   fixtures: vf_fix_build). FUN_1801f1290 moves the meshes as the fixtures', FUN_18017cd30 splits them by spindle and each goes to the
   listener's AddWorkpiece (mwMachsimObjectBVListener slot 31, +0xf8: mwubvsproxy vtable 0x1804d0cb0 -> token 0x60003cf) unless its box is
   degenerate (volume FUN_1801f0a40 and 2 x the faces' area FUN_1801f0900 both below the STL mesh tolerance +0x2b0). KinematicTree.AddWorkpiece
   -> TryToSetTargets: IsWorkpieceSet, the Compare target "Workpiece". Drawn in WorkpieceColor while WorkpieceVis (CV_HIDE by default),
   at WorkpieceAlpha when CV_TRANSPARENT (CNCSimHelper l.7108-7139, RenderableKinematicNode). Ours: mill only (the lathe's spindles are not
   split here: no workpiece in a turning session); a solid (wr_stl -> sld_to_stl -> PK_TOPOL_render_facet at the workpiece tolerance) is
   OCCT's BRepMesh at that tolerance with mcgeomsld's Parasolid options (occt_mesh_xt_stock): the APPROVED APPROXIMATION MW-SOLID (user
   decision; not Parasolid's triangles), the display's facets only when OCCT cannot mesh it (counted); the solids made here are included
   (database solids). The Compare target "Workpiece" is this mesh. */
static void vf_wp_build(void) {
    static int list[4096]; int n = 0; char file[260]; int kind = vfo_fixtures(list, 4096, &n, file, sizeof file);
    double tol = vfo_workpiece_tol();
    const float *ut; int nu = scene_user_tris(&ut);
    char key[512]; int kl = snprintf(key, sizeof key, "%d %d %.17g %d %d %d %d %d %u|", kind, n, tol, F.nents, F.nsolids, F.nsurfs, F.nmeshes, nu, (unsigned)scene_part_gen);
    for (int i = 0; i < n && kl < (int)sizeof key - 12; i++) kl += snprintf(key + kl, sizeof key - kl, "%d,", list[i]);
    if (vfw_n >= 0 && !strcmp(key, vfw_key)) return;
    strcpy(vfw_key, key); free(vfw_v); vfw_v = NULL; vfw_n = 0; vfw_sld = vfw_occ = vfw_srf_ours = 0;
    size_t cap = 0; float **out = &vfw_v; int *nv = &vfw_n; size_t *pc = &cap; float rgb[3] = { 1, 1, 1 };
    const int *xid = kind == 2 ? list : NULL, *xlv = kind == 1 ? list : NULL; int nx = kind == 1 || kind == 2 ? n : 0;
    const float *t; int k;
    for (int i = 0; i < F.nsolids; i++) { const Solid *S = &F.solids[i];
        if (S->deleted || S->tool || S->blanked || !mcam_level_visible(&F, S->level)) continue;
        if ((xid && S->idn > 0 && vf_in(xid, nx, S->idn)) || (xlv && vf_in(xlv, nx, S->level))) continue;
        if (S->xt && S->xt_size > 0) {                  /* MW-SOLID (approved approximation): OCCT's mesh at wr_stl's tolerance */
            char e[300] = ""; double *ot = NULL;
            int no = occt_mesh_xt_stock(S->xt, S->xt_size, mcam_is_metric(&F) ? 1000.0 : 1000.0 / 25.4, tol, &ot, e, sizeof e);
            if (no > 0 && !e[0]) {
                for (int q = 0; q < no; q++) { float P[3][3]; for (int c = 0; c < 3; c++) for (int a = 0; a < 3; a++) P[c][a] = (float)ot[9 * q + 3 * c + a];
                    vf_fix_tri(P[0], P[1], P[2], rgb, out, nv, pc); }
                free(ot); vfw_occ++; continue;
            }
            free(ot);
        }
        if ((k = scene_part_solid_tris(i, &t)) > 0) { vf_fix_tris18(t, k, rgb, out, nv, pc); vfw_sld++; } }
    if (nu > 0) { vf_fix_tris18(ut, nu, rgb, out, nv, pc); vfw_sld++; }
    for (int e = 0; e < F.nents; e++) { const Ent *en = &F.ents[e];
        if ((en->type != E_SURF && en->type != E_MESH) || en->blanked || !mcam_level_visible(&F, en->level)) continue;
        if ((xid && vf_in(xid, nx, en->idn)) || (xlv && vf_in(xlv, nx, en->level))) continue;
        if (en->type == E_SURF) { if (en->srf < 0 || en->srf >= F.nsurfs || F.surfs[en->srf].off) continue;
            PlMesh m; const char *why = NULL; int r = tol > 0 ? plm_mesh(&F, &F.surfs[en->srf], tol, &m, &why) : -1;
            if (r >= 0) { for (int q = 0; q < m.ntri; q++) { float P[3][3]; for (int c = 0; c < 3; c++) for (int a = 0; a < 3; a++) P[c][a] = (float)m.xyz[3 * m.tri[3 * q + c] + a];
                    vf_fix_tri(P[0], P[1], P[2], rgb, out, nv, pc); }
                if (r > 0 || m.ntri) plm_free(&m); continue; }
            vfw_srf_ours++; }
        else if (en->msh < 0 || en->msh >= F.nmeshes || F.meshes[en->msh].off) continue;
        if ((k = en->type == E_SURF ? scene_part_surf_tris(en->srf, &t) : scene_mesh_tris(en->msh, &t)) > 0) vf_fix_tris18(t, k, rgb, out, nv, pc); }
    if (vfw_n > 0) {                                    /* the degenerate-box test before AddWorkpiece (FUN_1801efb40) */
        double lo[3] = { 1e300, 1e300, 1e300 }, hi[3] = { -1e300, -1e300, -1e300 }, st = vfo_stl_tol();
        for (int i = 0; i < vfw_n; i++) for (int c = 0; c < 3; c++) { lo[c] = fmin(lo[c], vfw_v[9 * i + c]); hi[c] = fmax(hi[c], vfw_v[9 * i + c]); }
        double dx = hi[0] - lo[0], dy = hi[1] - lo[1], dz = hi[2] - lo[2];
        if (dx * dy * dz < st && 2 * (dx * dy + dy * dz + dz * dx) < st) { free(vfw_v); vfw_v = NULL; vfw_n = 0; }
    }
}
int vf_workpiece_set(void) { return vf_on && vfw_set; }
int vf_wp_count;                                        /* the workpiece triangles drawn (tests) */

/* CalculateStockBoundariesFromNCIData (get_bnci_extents: the NCI's extents in the stock WCS; ours: every op's motion end points in the
   world - the stock WCS of a part whose WCS is not Top is NOT DECODED here). 0 = none (the +-1e38 failure) */
int vf_scan_extents(double box[6]) {
    if (!loaded || !F.nops) return 0;
    char *only = calloc((size_t)F.nops + 1, 1); for (int i = 0; i < F.nops; i++) only[i] = F.ops[i].opcode != 0x8b;
    McamFile *lf = vf_lf; vf_lf = NULL; vf_lf_make();
    NcMotion *m = NULL; NcFrame *fr = NULL; int nfr = 0, n = nc_motions_fr(vf_lf, camops, ncamops, only, &m, &fr, &nfr);
    vf_lf_free(); vf_lf = lf; free(only);
    for (int k = 0; k < 3; k++) { box[k] = 1e300; box[3 + k] = -1e300; }
    int any = 0;
    for (int i = 0; i < n; i++) { if (m[i].kind == NCM_TOOL) continue; const double *p[2] = { m[i].a, m[i].b };
        for (int e = 0; e < 2; e++) { double w[3]; if (m[i].frame && m[i].frame < nfr) { const NcFrame *f = &fr[m[i].frame]; for (int c = 0; c < 3; c++) w[c] = f->m[c] * p[e][0] + f->m[3 + c] * p[e][1] + f->m[6 + c] * p[e][2] + f->o[c]; } else memcpy(w, p[e], sizeof w);
            for (int k = 0; k < 3; k++) { box[k] = fmin(box[k], w[k]); box[3 + k] = fmax(box[3 + k], w[k]); } any = 1; } }
    free(m); free(fr);
    return any;
}
/* CalculateStockBoundariesFromJobSetup: the Stock Setup's box (vf_stock_setup's world bounds of its shape) */
static const char *vf_stock_setup(int *set, double box[6], double **tri, int *nt);
static int vf_mesh_ms;                                   /* the stock's triangles are Mastercam's (machsim's cylinder, vfo_cyl_stock) or OCCT's MW-SOLID mesh of a solid */
int vf_setup_box(double box[6]) { int set = 0; double *t = NULL; int nt = 0; const char *why = vf_stock_setup(&set, box, &t, &nt); free(t); return set && !why; }
void vf_push_mesh(void) {
    if (!vf_dirty) return;
    vf_dirty = 0;
    if (vt_on()) { vf_free(vf); vf = NULL; if (vf_cmp_open && vf_cmp_applied && vf_cmp_ntri) vf_grid_from_turned(); }   /* (Compare needs the cells) */
    float *cc = vf_cmp_colors(), rgb[3] = { 1, 1, 1 };  /* the colours are in the mesh: the Compare bands', or the cut / stock colours by cut key */
    float *kc = malloc((vf_nop + 1) * 3 * sizeof(float));
    for (int k = 0; k <= vf_nop; k++) for (int c = 0; c < 3; c++) kc[3 * k + c] = vf_cut_rgb(k)[c] / 255.f;
    float side[3] = { vf_set.stock_rgb[0] / 255.f, vf_set.stock_rgb[1] / 255.f, vf_set.stock_rgb[2] / 255.f };   /* RenderingSettings StockColor */
    float *mv = NULL; int vn = 0; size_t cap = 0;
    /* RenderOptions (SimStreamAbstractRenderer.UpdateRenderSettings): ShowEdges at high quality only; GetTriangulationHint
       (McamSimStreamParameterAdapter): running and not fast-forward -> LowQuality with FastRendering (Turbo Mode), else HighQuality
       (fast-forward: Disabled = high; ours: fast-forward and single steps run at once, so the frame is drawn stopped) */
    if (vf) {
        /* Compare through the port's field (mw_engine.md 10.bc): the target, the applied bands and offset; the per-cell colours
           (ours, vf_cmp_colors) only for our engine's columns */
        static unsigned cmp_gen; static const double *cmp_tri; static int cmp_nt;
        int pc = vf->mw && !vf->mw_ours && cc && vf_cmp_ntri > 0;
        if (pc) {
            static double ends[VF_CMP_MAX]; static float rgb[VF_CMP_MAX * 3];
            if (cmp_tri != vf_cmp_tri || cmp_nt != vf_cmp_ntri) { cmp_gen++; cmp_tri = vf_cmp_tri; cmp_nt = vf_cmp_ntri; }
            for (int k = 0; k < vf_cmp_an; k++) { ends[k] = vf_cmp_aend[k]; memcpy(rgb + 3 * k, vf_cmp_argb[k], 12); }
            vf->mw_cmp_tri = vf_cmp_tri; vf->mw_cmp_ntri = vf_cmp_ntri; vf->mw_cmp_n = vf_cmp_an; vf->mw_cmp_end = ends; vf->mw_cmp_rgb = rgb;
            vf->mw_cmp_off = vf_cmp_off; vf->mw_cmp_gen = cmp_gen;
            free(cc); cc = NULL;
        } else vf->mw_cmp_n = 0;
        vf->mw_draw_mode = vf_draw_mode(); vf->mw_edges = vf_set.show_edges && !(vf_run && vf_set.fast_rendering);
              vf->mw_quality = vf_run && vf_set.fast_rendering ? 2 : 1;   /* GetTriangulationHint: LowQuality while running with Turbo Mode */
              vn = vf_mesh(vf, cc, kc, vf_nop + 1, side, &mv); cap = (size_t)vn * 9; }
    else if (vt && vf_set.stock_vis) lv_mesh(vt, kc, vf_nop + 1, side, &mv, &vn, &cap);
    { float *lv = NULL; int ln = vf && vf_set.stock_vis ? vf_mesh_lines(vf, &lv) : 0;   /* the edge lines (black: @1801f5c40) */
      scene_set_verify_line_width(vf_set.line_width_scale); scene_set_verify_lines(lv, ln > 0 ? ln : 0); free(lv); vf_edge_count = ln > 0 ? ln / 2 : 0; }
    free(kc);
    vf_fix_count = 0;
    /* the ranges of the mesh, each with its own ComponentVisibility (RenderableMesh.Draw: alpha = GetAlpha() only at CV_TRANSPARENT):
       [0, st) the in-process stock (StockVis / StockAlpha: SimStreamAbstractRenderer.UpdateRenderSettings), [is0, is1) the initial
       stock, [tl0, tl1) the lathe tool (Tool / LatheToolAlpha), [fix0, vn) the fixtures (FixtureVis / FixtureVisAlpha) */
    int st = vn, is0 = vn, is1 = vn, tl0 = -1, tl1 = -1;
    if (vf_set.initial_stock_vis && vf_ism_n > 0) {
        if ((size_t)(vn + vf_ism_n) * 9 > cap) { cap = (size_t)(vn + vf_ism_n) * 9; mv = realloc(mv, cap * sizeof(float)); }
        memcpy(mv + (size_t)vn * 9, vf_ism, (size_t)vf_ism_n * 9 * sizeof(float)); vn += vf_ism_n; is1 = vn; }
    int wp0 = vn, wp1 = vn; vf_wp_count = 0;           /* the workpiece (WorkpieceVis, WorkpieceColor, WorkpieceAlpha) */
    if (vf && vf_set.workpiece_vis && vfw_set && vfw_n > 0) {
        if ((size_t)(vn + vfw_n) * 9 > cap) { cap = (size_t)(vn + vfw_n) * 9; mv = realloc(mv, cap * sizeof(float)); if (!mv) abort(); }
        float wc[3] = { vf_set.workpiece_rgb[0] / 255.f, vf_set.workpiece_rgb[1] / 255.f, vf_set.workpiece_rgb[2] / 255.f };
        float *q = mv + (size_t)vn * 9; memcpy(q, vfw_v, (size_t)vfw_n * 9 * sizeof(float));
        for (int i = 0; i < vfw_n; i++) memcpy(q + 9 * i + 6, wc, sizeof wc);
        vn += vfw_n; wp1 = vn; vf_wp_count = vfw_n / 3; }
    int fix0 = -1;                                      /* the first fixture vertex (the fixtures go last: drawn translucent at CV_TRANSPARENT) */
    if (vf && vf_set.fixture_vis) { fix0 = vn; vf_fix_mesh(&mv, &vn, &cap); }   /* the Backplot/Verify Options fixtures (cui_vfopts.c) */
    if (vt) {                                           /* the fixtures and the lathe tool go with the mesh */
        /* FUN_18000f460: lathe_cfg_chuck_color 109, lathe_cfg_tailstock_color 178, lathe_cfg_steadyrest_color 40 (palette) */
        float fx[3][3]; static const int FC[3] = { 109, 178, 40 }; for (int i = 0; i < 3; i++) mc_col(FC[i], fx[i]);
        const NcMotion *m = vfnm ? &vfm[vf_pos ? vf_pos - 1 : 0] : NULL;
        if (vf_set.tool_vis && m && vt_on() && vf_turns(m)) { float a[3], b[3]; for (int i = 0; i < 3; i++) { a[i] = vf_set.lins_rgb[i] / 255.f; b[i] = vf_set.lhold_rgb[i] / 255.f; }
            tl0 = vn; lv_mesh_tool(vt, m, vfr, a, b, &mv, &vn, &cap); tl1 = vn; }
        if (vf_set.fixture_vis) { fix0 = vn; lv_mesh_fix(vt, fx, &mv, &vn, &cap); }   /* the chucks / tailstock / steady rest: fixtures too (AddFixture) */
    }
    if (getenv("MCAMUI_VF_DEBUG")) { float lo = 1e30f, hi = -1e30f; for (int i = 0; i < vn; i++) { if (mv[i * 6] < lo) lo = mv[i * 6]; if (mv[i * 6] > hi) hi = mv[i * 6]; }
        fprintf(stderr, "vf_push_mesh: %d verts, x %.2f..%.2f (ctr %.2f %.2f %.2f)\n", vn, lo, hi, ctrx, ctry, ctrz); }
    /* Stock checkbox (RenderingSettings StockVis): hidden = no mesh (ours: scene_set_verify n = 0) */
    /* no depth tint (ours, 2026-11-14): the colours are Mastercam's (cut / stock, or the Compare bands), not darkened */
    if (!vf_set.stock_vis && st > 0) {                 /* the other items stay (their own visibility) */
        memmove(mv, mv + (size_t)st * 9, (size_t)(vn - st) * 9 * sizeof(float)); vn -= st;
        is0 -= st; is1 -= st; wp0 -= st; wp1 -= st; if (tl0 >= 0) { tl0 -= st; tl1 -= st; } if (fix0 >= 0) fix0 -= st; st = 0; }
    if (vn > 0) scene_set_verify(mv, vn, rgb, 0, 0); else scene_set_verify(NULL, 0, NULL, 0, 0);
    if (vn > 0) {
        if (vf_set.stock_vis == 2 && st > 0) scene_set_verify_alpha(0, st, vf_set.stock_alpha);
        if (vf_set.initial_stock_vis == 2 && is1 > is0) scene_set_verify_alpha(is0, is1 - is0, vf_set.istock_alpha);
        if (vf_set.workpiece_vis == 2 && wp1 > wp0) scene_set_verify_alpha(wp0, wp1 - wp0, vf_set.workpiece_alpha);
        if (vf_set.tool_vis == 2 && tl0 >= 0 && tl1 > tl0) scene_set_verify_alpha(tl0, tl1 - tl0, vf_set.ltool_alpha);
        if (vf_set.fixture_vis == 2 && fix0 >= 0 && fix0 < vn) scene_set_verify_alpha(fix0, vn - fix0, vf_set.fixture_alpha);
    }
    free(mv); free(cc);
}
/* ---- the Simulator settings (formats/simulator.md 5) ------------------------------------------------------------------
 * UBVSLauncher: Instance = Helper.CreateDefaults(units) (= mwsimstreammanager SimulationSettings.SetDefaults +
 * UbvsCustomSettings field initialisers), then, when PathInfo.PathToXmlSettings exists, Deserialize(that file) over them.
 * Mastercam's path (MachSim.DLL FUN_1801f1020): GetDir(AppDir 4 = <My Documents>\my mcam2017\) +
 * "MastercamSimulatorDefaults.xml" (McamPathInfo.XmlSettingsFileName), CreateXmlFile = true (UBVS writes the defaults there
 * when missing - ours does not write it). Read once per Mastercam session (UBVSLauncher settingsGlobal) and kept for the
 * next launch. The shipped mastercamsimulatordefaults.x holds the same values as CreateDefaults for every key read here.
 * Only the keys our window / engine can use are read (ours); the rest is not interpreted. Colours: #RRGGBB or the WPF /
 * System.Drawing named colours the defaults use (ColorTranslator.FromHtml). */
static void vf_settings_builtin(void) {
    memset(&vf_set, 0, sizeof vf_set);
    vf_set.speed = 10;                                  /* CustomSettings PerformanceIndexVerification 10 (UbvsCustomSettings: 10) */
    vf_set.tool_vis = 1; vf_set.stock_vis = 1;          /* RenderingSettings Tool CV_SHOW, StockVis CV_SHOW */
    vf_set.initial_stock_vis = 0; vf_set.workpiece_vis = 0; vf_set.toolpath_vis = 0;   /* InitialStockVis / WorkpieceVis / ToolpathVis CV_HIDE */
    vf_set.fixture_vis = 1; vf_set.fixture_alpha = 0.5f;   /* FixtureVis CV_SHOW, FixtureVisAlpha 0.5 */
    vf_set.tool_alpha = vf_set.ltool_alpha = vf_set.stock_alpha = vf_set.istock_alpha = 0.5f;   /* Milling/LatheToolAlpha, StockAlpha, InitialStockAlpha 0.5 (SetDefaults l.1072-1088) */
    vf_set.istock_rgb[0] = 0xDA; vf_set.istock_rgb[1] = 0xA5; vf_set.istock_rgb[2] = 0x20;   /* InitialStockColor Goldenrod (l.1046-1051) */
    vf_set.workpiece_rgb[0] = vf_set.workpiece_rgb[1] = vf_set.workpiece_rgb[2] = 0xBF; vf_set.workpiece_alpha = 0.5f;   /* WorkpieceColor #BFBFBF, WorkpieceAlpha 0.5 (l.1058-1068) */
    vf_set.wire_vis = 1; vf_set.gnomon_vis = 1; vf_set.axes_vis = 1;   /* ShowWireframeGeometries / ShowGnomon / ShowCoordinateSystem True */
    vf_set.stock_rgb[0] = 0xF6; vf_set.stock_rgb[1] = 0x6D; vf_set.stock_rgb[2] = 0x6D;   /* StockColor #F66D6D */
    vf_set.flute_rgb[0] = 0xDD; vf_set.flute_rgb[1] = 0xBB; vf_set.flute_rgb[2] = 0x00;   /* MillingFluteColor #DDBB00 */
    vf_set.holder_rgb[0] = 0x33; vf_set.holder_rgb[1] = 0x66; vf_set.holder_rgb[2] = 0x99; /* MillingHolderColor #336699 */
    vf_set.lins_rgb[0] = 0xDD; vf_set.lins_rgb[1] = 0xBB; vf_set.lins_rgb[2] = 0x00;      /* LatheInserterColor #DDBB00 (l.1022-1027) */
    vf_set.lhold_rgb[0] = 0x33; vf_set.lhold_rgb[1] = 0x66; vf_set.lhold_rgb[2] = 0x99;   /* LatheHolderColor #336699 (l.1010-1015) */
    vf_set.fixture_rgb[0] = vf_set.fixture_rgb[1] = vf_set.fixture_rgb[2] = 0x80;          /* FixtureColor #808080 (the shipped mastercamsimulatordefaults.x) */
    vf_set.precision = 5;                               /* VerifySettings PrecisionIndex 5 */
    vf_set.show_edges = 0; vf_set.fast_rendering = 1;   /* VerifySettings ShowEdges false, FastRendering true (SetDefaults l.760-769) */
    vf_set.op_mode = 0; vf_set.tp_segment = 1;          /* BackplotSettings showOperation AllOperations, showToolpathSegment Follow */
    vf_set.show_rapid = 1; vf_set.show_points = 0;      /* showRapidMoves True, showPoints False */
    vf_set.focus = 0;                                   /* RenderingSettings autoFocus CF_NONE */
    vf_set.viewports = 0;                               /* CustomSettings Viewports SingleView */
    /* StopConditions: Enabled / OperationChange / ToolChange / Collision / ToolInspection / CheckChange?Delta all false
       (SetDefaults); LoopSimulation: MachineSimulationPlayer's field default (false), not a setting */
    vf_set.coll_holder = vf_set.coll_flute = 1;         /* VerifySettings TurningHolderCollCheck / TurningFluteCollCheck True, Arbor / Shaft False (SetDefaults l.775-833) */
    vf_set.coll_shank = vf_set.coll_shoulder = 0;
    vf_set.lcoll_holder = vf_set.lcoll_insert = 1;      /* LatheHolderCollCheck / LatheFluteCollCheck True (l.825-833) */
    /* UbvsCustomSettings StockToLeave 0, ToleranceUnit Imperial, StockCompareColors: -0.04 DarkRed, -0.02 Red, -0.01 Yellow,
       0.01 Green, 0.02 LightBlue, 0.04 Blue, +inf DarkBlue (System.Windows.Media.Colors) */
    static const double E[7] = { -0.04, -0.02, -0.01, 0.01, 0.02, 0.04, INFINITY };
    static const unsigned C[7] = { 0x8B0000, 0xFF0000, 0xFFFF00, 0x008000, 0xADD8E6, 0x0000FF, 0x00008B };
    vf_set.stock_to_leave = 0; vf_set.tol_metric = 0; vf_set.cmp_n = 7;
    vf_set.line_width_scale = 1;                        /* RenderingSettings LineWidthScale (SetDefaultValues 1f) */
    vf_set.coll_tol = 0.006f; vf_set.holder_coll_tol = 0;   /* SimulationSettings.SetDefaultValues: Tolerances 0.006f / 0f (inch: ToleranceUnit Imperial) */
    for (int i = 0; i < 7; i++) { vf_set.cmp_end[i] = E[i]; vf_set.cmp_rgb[i][0] = C[i] >> 16 & 255; vf_set.cmp_rgb[i][1] = C[i] >> 8 & 255; vf_set.cmp_rgb[i][2] = C[i] & 255; }
    /* UbvsCustomSettings IsColorLoop false, drawMode Operation (enum default 0; the shipped file: Operation), Scheme: Yellow,
       Blue, DarkMagenta, Green, Pink, Cyan, Orange, Lime, Maroon, Navy, Gold, Fuchsia (System.Windows.Media.Colors) */
    static const unsigned S[12] = { 0xFFFF00, 0x0000FF, 0x8B008B, 0x008000, 0xFFC0CB, 0x00FFFF, 0xFFA500, 0x00FF00, 0x800000, 0x000080, 0xFFD700, 0xFF00FF };
    vf_set.color_loop = 0; vf_set.loop_by_tool = 0; vf_set.scheme_n = 12;
    for (int i = 0; i < 12; i++) { vf_set.scheme_rgb[i][0] = S[i] >> 16 & 255; vf_set.scheme_rgb[i][1] = S[i] >> 8 & 255; vf_set.scheme_rgb[i][2] = S[i] & 255; }
    snprintf(vf_set.source, sizeof vf_set.source, "built-in (SimulationSettings.SetDefaults / UbvsCustomSettings)");
}
static const char *xml_sect(const char *x, const char *name, const char **end) {   /* <name ...> .. </name> */
    char o[80], c[80]; snprintf(o, sizeof o, "<%s>", name); snprintf(c, sizeof c, "</%s>", name);
    const char *a = strstr(x, o); if (!a) return NULL;
    const char *b = strstr(a, c); if (!b) return NULL;
    *end = b; return a + strlen(o);
}
static int xml_val(const char *a, const char *b, const char *key, char *out, size_t n) {
    char o[80]; snprintf(o, sizeof o, "<%s>", key);
    const char *p = strstr(a, o); if (!p || p > b) return 0;
    p += strlen(o); const char *q = strchr(p, '<'); if (!q) return 0;
    size_t l = (size_t)(q - p); if (l >= n) l = n - 1;
    memcpy(out, p, l); out[l] = 0; return 1;
}
static void xml_bool(const char *a, const char *b, const char *key, int *v) { char t[32]; if (xml_val(a, b, key, t, sizeof t)) *v = (t[0] == 'T' || t[0] == 't');   /* "True" / "true" (XmlSerializer bool, the file uses both) */ }
static void xml_vis(const char *a, const char *b, const char *key, int *v) { char t[32]; if (xml_val(a, b, key, t, sizeof t)) *v = strcmp(t, "CV_HIDE") != 0; }
static void xml_vis3(const char *a, const char *b, const char *key, int *v) {   /* ComponentVisibility: CV_SHOW 1, CV_HIDE 0, CV_TRANSPARENT 2 (ours) */
    char t[32]; if (xml_val(a, b, key, t, sizeof t)) *v = !strcmp(t, "CV_HIDE") ? 0 : !strcmp(t, "CV_TRANSPARENT") ? 2 : 1; }
static void xml_int(const char *a, const char *b, const char *key, int *v) { char t[32]; if (xml_val(a, b, key, t, sizeof t)) *v = atoi(t); }
static void xml_col(const char *a, const char *b, const char *key, unsigned char rgb[3]) {
    /* System.Windows.Media.Colors values of the names the shipped file uses */
    static const struct { const char *n; unsigned c; } NC[] = { { "Goldenrod", 0xDAA520 }, { "Yellow", 0xFFFF00 }, { "Orange", 0xFFA500 },
        { "DarkRed", 0x8B0000 }, { "Red", 0xFF0000 }, { "Green", 0x008000 }, { "LightBlue", 0xADD8E6 }, { "Blue", 0x0000FF },
        { "DarkBlue", 0x00008B }, { "DarkMagenta", 0x8B008B }, { "Pink", 0xFFC0CB }, { "Aqua", 0x00FFFF }, { "Cyan", 0x00FFFF },
        { "Lime", 0x00FF00 }, { "Maroon", 0x800000 }, { "Navy", 0x000080 }, { "Gold", 0xFFD700 }, { "Fuchsia", 0xFF00FF },
        { "Magenta", 0xFF00FF } };
    char t[32]; if (!xml_val(a, b, key, t, sizeof t)) return;
    unsigned c = 0; int ok = 0;
    if (t[0] == '#' && strlen(t) == 7) { c = (unsigned)strtoul(t + 1, NULL, 16); ok = 1; }
    else for (size_t i = 0; i < sizeof NC / sizeof NC[0]; i++) if (!strcmp(t, NC[i].n)) { c = NC[i].c; ok = 1; }
    if (ok) { rgb[0] = c >> 16 & 255; rgb[1] = c >> 8 & 255; rgb[2] = c & 255; }
}
int vf_settings_read(const char *path) {
    FILE *f = fopen(path, "rb"); if (!f) return 0;
    char *x = malloc(1 << 20); size_t n = fread(x, 1, (1 << 20) - 1, f); fclose(f); x[n] = 0;
    if (!strstr(x, "<SimulationSettings")) { free(x); return 0; }
    const char *e, *a;
    if ((a = xml_sect(x, "StopConditions", &e))) {
        xml_bool(a, e, "Enabled", &vf_set.stop_enabled); xml_bool(a, e, "OperationChange", &vf_set.stop_opchange);
        xml_bool(a, e, "ToolChange", &vf_set.stop_toolchange); xml_bool(a, e, "Collision", &vf_set.stop_collision);
        xml_bool(a, e, "ToolInspection", &vf_set.stop_toolinsp);
        xml_bool(a, e, "CheckChangeXDelta", &vf_set.stop_dx); xml_bool(a, e, "CheckChangeYDelta", &vf_set.stop_dy);
        xml_bool(a, e, "CheckChangeZDelta", &vf_set.stop_dz);
    }
    if ((a = xml_sect(x, "VerifySettings", &e))) {
        xml_int(a, e, "PrecisionIndex", &vf_set.precision);
        xml_bool(a, e, "ShowEdges", &vf_set.show_edges); xml_bool(a, e, "FastRendering", &vf_set.fast_rendering);
        xml_bool(a, e, "TurningHolderCollCheck", &vf_set.coll_holder); xml_bool(a, e, "TurningArborCollCheck", &vf_set.coll_shank);
        xml_bool(a, e, "TurningShaftCollCheck", &vf_set.coll_shoulder); xml_bool(a, e, "TurningFluteCollCheck", &vf_set.coll_flute);
        xml_bool(a, e, "LatheHolderCollCheck", &vf_set.lcoll_holder); xml_bool(a, e, "LatheFluteCollCheck", &vf_set.lcoll_insert);
    }
    if ((a = xml_sect(x, "BackplotSettings", &e))) {
        char t[48];
        if (xml_val(a, e, "showOperation", t, sizeof t)) vf_set.op_mode = !strcmp(t, "CurrentOperation") ? 1 : !strcmp(t, "Segment") ? 2 : 0;
        if (xml_val(a, e, "showToolpathSegment", t, sizeof t)) vf_set.tp_segment = !strcmp(t, "Trace") ? 0 : !strcmp(t, "Complete") ? 2 : 1;
        xml_bool(a, e, "showRapidMoves", &vf_set.show_rapid); xml_bool(a, e, "showPoints", &vf_set.show_points);
    }
    if ((a = xml_sect(x, "Tolerances", &e))) {
        char t[32]; if (xml_val(a, e, "CollisionTolerance", t, sizeof t)) vf_set.coll_tol = (float)atof(t);
        if (xml_val(a, e, "HolderCollisionTolerance", t, sizeof t)) vf_set.holder_coll_tol = (float)atof(t);
    }
    if ((a = xml_sect(x, "RenderingSettings", &e))) {
        xml_vis3(a, e, "Tool", &vf_set.tool_vis); xml_vis3(a, e, "StockVis", &vf_set.stock_vis);
        xml_vis3(a, e, "InitialStockVis", &vf_set.initial_stock_vis); xml_vis3(a, e, "WorkpieceVis", &vf_set.workpiece_vis);
        xml_vis(a, e, "ToolpathVis", &vf_set.toolpath_vis); xml_vis3(a, e, "FixtureVis", &vf_set.fixture_vis);
        xml_bool(a, e, "ShowWireframeGeometries", &vf_set.wire_vis); xml_bool(a, e, "ShowGnomon", &vf_set.gnomon_vis);
        xml_bool(a, e, "ShowCoordinateSystem", &vf_set.axes_vis);
        xml_col(a, e, "StockColor", vf_set.stock_rgb); xml_col(a, e, "MillingFluteColor", vf_set.flute_rgb);
        xml_col(a, e, "MillingHolderColor", vf_set.holder_rgb);
        xml_col(a, e, "LatheInserterColor", vf_set.lins_rgb); xml_col(a, e, "LatheHolderColor", vf_set.lhold_rgb);
        xml_col(a, e, "FixtureColor", vf_set.fixture_rgb);
        { char t[32]; if (xml_val(a, e, "FixtureVisAlpha", t, sizeof t)) vf_set.fixture_alpha = (float)atof(t);
          if (xml_val(a, e, "MillingToolAlpha", t, sizeof t)) vf_set.tool_alpha = (float)atof(t);
          if (xml_val(a, e, "LatheToolAlpha", t, sizeof t)) vf_set.ltool_alpha = (float)atof(t);
          if (xml_val(a, e, "StockAlpha", t, sizeof t)) vf_set.stock_alpha = (float)atof(t);
          if (xml_val(a, e, "InitialStockAlpha", t, sizeof t)) vf_set.istock_alpha = (float)atof(t);
          if (xml_val(a, e, "WorkpieceAlpha", t, sizeof t)) vf_set.workpiece_alpha = (float)atof(t);
          if (xml_val(a, e, "LineWidthScale", t, sizeof t)) vf_set.line_width_scale = (float)atof(t); }
        xml_col(a, e, "InitialStockColor", vf_set.istock_rgb); xml_col(a, e, "WorkpieceColor", vf_set.workpiece_rgb);
        char t[32]; if (xml_val(a, e, "autoFocus", t, sizeof t)) vf_set.focus = !strcmp(t, "CF_TOOL") ? 1 : !strcmp(t, "CF_STOCK") ? 2 : 0;
    }
    if ((a = strstr(x, "<CustomSettings")) && (e = strstr(a, "</CustomSettings>"))) {   /* <CustomSettings xsi:type="UbvsCustomSettings"> */
        xml_int(a, e, "PerformanceIndexVerification", &vf_set.speed);
        char t[32]; if (xml_val(a, e, "Viewports", t, sizeof t)) vf_set.viewports = !strcmp(t, "TwoViewsInRows") ? 1 : !strcmp(t, "TwoViewsInColumns") ? 2 : !strcmp(t, "FourViews") ? 3 : 0;
        if (xml_val(a, e, "StockToLeave", t, sizeof t)) vf_set.stock_to_leave = atof(t);
        if (xml_val(a, e, "ToleranceUnit", t, sizeof t)) vf_set.tol_metric = !strcmp(t, "Metric");
        xml_bool(a, e, "IsColorLoop", &vf_set.color_loop);
        if (xml_val(a, e, "drawMode", t, sizeof t)) vf_set.loop_by_tool = !strcmp(t, "Toolnumber");   /* ColorSchemeType Operation / Toolnumber */
        const char *se, *sa = xml_sect(a, "Scheme", &se);
        if (sa && se < e) {                              /* <Scheme><SchemeColor>name|#RRGGBB</SchemeColor>... */
            int k = 0; const char *p = sa;
            while (k < VF_SCHEME_MAX && (p = strstr(p, "<SchemeColor>")) && p < se) {
                unsigned char rgb[3] = { 0, 0, 0 }; const char *q = strstr(p, "</SchemeColor>"); if (!q || q > se) break;
                xml_col(p, q + 14, "SchemeColor", rgb); memcpy(vf_set.scheme_rgb[k], rgb, 3); k++; p = q;
            }
            if (k) vf_set.scheme_n = k;
        }
        const char *ce, *ca = xml_sect(a, "StockCompareColors", &ce);
        if (ca && ce < e) {                              /* <StockCompareGridItem><EndValue>v|INF</EndValue><col>name|#RRGGBB</col> */
            int k = 0; const char *p = ca, *ie;
            while (k < VF_CMP_MAX && (p = xml_sect(p, "StockCompareGridItem", &ie)) && ie < ce) {
                char v[32]; unsigned char rgb[3] = { 0, 0, 0 };
                if (xml_val(p, ie, "EndValue", v, sizeof v)) vf_set.cmp_end[k] = strstr(v, "INF") ? (v[0] == '-' ? -INFINITY : INFINITY) : atof(v);
                xml_col(p, ie, "col", rgb); memcpy(vf_set.cmp_rgb[k], rgb, 3);
                k++; p = ie;
            }
            if (k) vf_set.cmp_n = k;
        }
    }
    if (vf_set.speed < VF_SPEED_MIN) vf_set.speed = VF_SPEED_MIN; if (vf_set.speed > VF_SPEED_MAX) vf_set.speed = VF_SPEED_MAX;
    snprintf(vf_set.source, sizeof vf_set.source, "%s", path);
    free(x); return 1;
}
/* at the first launch of the session: CreateDefaults, then the per-user file - ours: MCAMUI_SIM_DEFAULTS (tests), else
   <config dir>/MastercamSimulatorDefaults.xml (our config dir stands in for "my mcam2017"); later launches keep vf_set */
/* UbvsSimulationSettingsProviderHelper.UpdateValue(double): Math.Round(25.4 * v, 4) inch -> mm, Math.Round(0.03937007874015748 * v, 4)
   mm -> inch (Math.Round: to even at the midpoint, as rint) */
static double vf_upd_value(double v, int to_mm) { return rint((to_mm ? 25.4 * v : 0.03937007874015748 * v) * 1e4) / 1e4; }
void vf_settings_load(void) {
    static int loaded_once;
    if (loaded_once) return;
    loaded_once = 1;
    vf_settings_builtin();
    const char *env = getenv("MCAMUI_SIM_DEFAULTS"); char p[1100];
    if (env && *env) { vf_settings_read(env); return; }
    vf_settings_read(config_file(p, sizeof p, VF_SETTINGS_FILE));
}
/* the ribbon's visibility checkboxes: Toolpath / Wireframe / Axes are the Simulator viewport's own (simwin.cpp applies them to
   its pass only: the main view keeps its show_tp / show_geom / show_axes, formats/simulator.md 6), Tool = the cutter drawn
   (vf_sync_tool), Stock = the mesh */
void vf_apply_visibility(void) {
    vf_dirty = 1;
}
/* vfset:NAME=V (ours: the window's toggles by their UBVS ids) */
int vf_set_named(const char *nv) {
    char n[64]; const char *eq = strchr(nv, '='); if (!eq || eq - nv >= 63) return 0;
    memcpy(n, nv, eq - nv); n[eq - nv] = 0; int v = atoi(eq + 1);
    struct { const char *n; int *p; } T[] = { { "IsStopConditionsEnabled", &vf_set.stop_enabled }, { "StopOnOperationChange", &vf_set.stop_opchange },
        { "StopOnToolChange", &vf_set.stop_toolchange }, { "StopOnValueChangeX", &vf_set.stop_dx }, { "StopOnValueChangeY", &vf_set.stop_dy },
        { "StopOnValueChangeZ", &vf_set.stop_dz }, { "ToolpathVisibility", &vf_set.toolpath_vis }, { "ToolVisibility", &vf_set.tool_vis },
        { "StockVisibility", &vf_set.stock_vis }, { "InitialStockVisibility", &vf_set.initial_stock_vis }, { "WorkpieceVisibility", &vf_set.workpiece_vis }, { "WireframeGeometryVisibility", &vf_set.wire_vis },
        { "CoordinateSystemVisibility", &vf_set.axes_vis }, { "LoopSimulation", &vf_set.loop }, { "IsColorLoop", &vf_set.color_loop },
        { "StopOnCollision", &vf_set.stop_collision }, { "CollMillHolder", &vf_set.coll_holder }, { "CollMillShank", &vf_set.coll_shank },
        { "CollMillShoulder", &vf_set.coll_shoulder }, { "CollMillCuttingLength", &vf_set.coll_flute },
        { "CollLatheHolder", &vf_set.lcoll_holder }, { "CollLatheInsert", &vf_set.lcoll_insert }, { "FixtureVisibility", &vf_set.fixture_vis },
        { "drawMode", &vf_set.loop_by_tool }, { "ShowEdges", &vf_set.show_edges } };   /* drawMode: 0 Operation, 1 Toolnumber (ours: the Options page is not ported) */
    for (size_t i = 0; i < sizeof T / sizeof T[0]; i++) if (!strcmp(n, T[i].n)) { *T[i].p = v; vf_apply_visibility(); if (!strncmp(n, "Coll", 4)) vf_coll_changed(); return 1; }
    return 0;
}
/* ---- the Move List (mainwindow.baml twMoveInfo PropertyGrid; values as MainWindowViewModel.UpdateMoveInfoPropertyGrid) -- */
static void vf_n3(char *o, size_t n, double v) {        /* .NET "N3": thousands separators, 3 decimals (invariant culture) */
    char t[64]; snprintf(t, sizeof t, "%.3f", fabs(v));
    char *dot = strchr(t, '.'); int il = (int)(dot - t), k = 0; char r[96];
    if (v < 0 && strcmp(t, "0.000")) r[k++] = '-';
    for (int i = 0; i < il; i++) { r[k++] = t[i]; if ((il - 1 - i) % 3 == 0 && i < il - 1) r[k++] = ','; }
    snprintf(r + k, sizeof r - k, "%s", dot); snprintf(o, n, "%s", r);
}
static void vf_time(char *o, size_t n, double sec) {     /* TypeToText.TimeToText */
    long t = lround(sec * 100); double s = (double)(t % 6000) / 100.0; t /= 6000; int mi = 0, h = 0;
    if (t > 0) { mi = (int)(t % 60); t /= 60; if (t > 0) h = (int)t; }
    char r[96] = ""; char q[96];
    if (fabs(s) >= 0.01 - 1e-9) { char sv[32]; snprintf(sv, sizeof sv, "%.2f", s); char *z = sv + strlen(sv) - 1; while (*z == '0') *z-- = 0; if (*z == '.') *z = 0; snprintf(r, sizeof r, "%ss ", sv); }   /* Math.Round(s, 2) + "s" */
    if (mi) { snprintf(q, sizeof q, "%dmin %s", mi, r); snprintf(r, sizeof r, "%s", q); }
    if (h) { snprintf(q, sizeof q, "%dh %s", h, r); snprintf(r, sizeof r, "%s", q); }
    snprintf(o, n, "%s", r);
}
static double vf_mlen(const NcMotion *m) {
    if (m->kind == NCM_TOOL) return 0;
    if (m->kind == NCM_CW || m->kind == NCM_CCW) {      /* arc in XY + helix Z (nc_motion_point's model), sampled (ours) */
        double L = 0, p0[3], p1[3]; nc_motion_point(m, 0, p0);
        for (int k = 1; k <= 64; k++) { nc_motion_point(m, k / 64.0, p1); L += hypot(p1[0] - p0[0], hypot(p1[1] - p0[1], p1[2] - p0[2])); memcpy(p0, p1, sizeof p0); }
        return L;
    }
    return hypot(m->b[0] - m->a[0], hypot(m->b[1] - m->a[1], m->b[2] - m->a[2]));
}
/* the feed rate a rapid move carries to the Simulator (EnrichedMove::GetFeedRate = its mwCNCMove +0x30): mcverify FUN_180019400 keeps
   RapidFeedrate(op, OMgetOpMachine(op)) per operation at +0x860, FUN_18002c360 / FUN_180025320 copy it to the sim object +0x58, and
   FUN_1800398a0 sends a rapid linear move with it (+0x58 rapid, +0x60 feed; the move struct's +0x38). 0 = not known */
static int op_is_mill_c(int16_t c) {                    /* mccore op_is_mill @1800c6150 (viewer/start_hole.c) */
    return !((uint16_t)c > 0x39 && (uint16_t)(c - 100) > 100 && c != 0x1a0) || (uint16_t)(c - 0x1b8) < 0x28; }
static int vf_rapid_feed(int oi, double *feed, char *why, size_t nwhy) {
    if (oi < 0 || oi >= F.nops) return 0;
    const uint8_t *raw = F.ops[oi].raw; int32_t grp, combo = -1;
    if (raw && F.ops[oi].raw_n >= 0x68 + 0x11bc + 4) { memcpy(&grp, raw + 0x68 + 0x554, 4); memcpy(&combo, raw + 0x68 + 0x11bc, 4); }   /* op +0x554 machine group, +0x11bc axis combination */
    else grp = la_machine_group_of(&F, cui_mg_op_group(oi));
    return la_rapid_feedrate(&F, grp, combo, mcam_is_metric(&F) != 0, op_is_mill_c((int16_t)F.ops[oi].opcode), feed, why, nwhy);
}
int vf_moveinfo(char out[][2][128]) {
    int k = 0;
#define ROW(lab, ...) do { snprintf(out[k][0], 128, "%s", lab); snprintf(out[k][1], 128, __VA_ARGS__); k++; } while (0)
    if (!vf_on || !vfnm) return 0;
    const NcMotion *m = vf_pos ? &vfm[vf_pos - 1] : NULL;
    int oi = m ? m->op_index : vfm[0].op_index, opk = 0, nops = 0, last = -2;
    for (int i = 0; i < vfnm; i++) if (vfm[i].op_index != last) { last = vfm[i].op_index; nops++; if (last == oi && !opk) opk = nops; }
    ROW("Move ID", "%d of %d", vf_pos, vfnm);                              /* MoveStatsMoveIdFormat "{0} of {1}" */
    const char *ty = !m ? "" : m->kind == NCM_TOOL ? "" : m->kind == NCM_RAPID ? "Rapid Linear Move"
                   : (m->kind == NCM_CW || m->kind == NCM_CCW) ? (m->feed < 0 ? "Rapid Arc Move" : "Feed Arc Move") : "Feed Linear Move";
    ROW("Move Type", "%s", ty);                                             /* TypeToText.MoveTypeToText */
    const Op *op = oi >= 0 && oi < F.nops ? &F.ops[oi] : NULL;
    ROW("Operation Name", "%s", op ? (op->comment[0] ? op->comment : op->type) : "");   /* ours: the comment, else the type (mcverify's OperationName NOT DECODED) */
    if (op) ROW("Operation Number", "ID: %d (%d of %d)", op->id, opk, nops); else ROW("Operation Number", "%s", "");   /* MoveStatsOperationNumberFormat */
    const Tool *tl = m ? mcam_tool(&F, m->tool) : NULL;
    const LvTool *lt = m && vt && vf_turns(m) ? lv_tool_at(vt, m->op_index) : NULL;
    if (lt) ROW("Tool Number", "#%d - %s", lt->t.num, lt->t.name);
    else if (m && m->kind != NCM_TOOL && !vf_turns(m)) ROW("Tool Number", "#%d - %s", m->tool, tl ? tl->name : ""); else ROW("Tool Number", "%s", "");   /* ToolNumberFormat */
    ROW("Tool Orientation", "%s", "");                                      /* ours: not tracked by our motions */
    char x[3][48]; if (m) { double w[3]; vf_world(m, m->b, w); for (int i = 0; i < 3; i++) vf_n3(x[i], sizeof x[i], w[i]); ROW("Tool Tip Position", "%s; %s; %s", x[0], x[1], x[2]); }
    else ROW("Tool Tip Position", "%s", "");                                /* VectorFormat "{0:N3}; {1:N3}; {2:N3}" */
    /* ToolpathInfo (mwsimstreammanager ToolpathInfo.cs l.~540-600): per move, time = its geometry's length / EnrichedMove::GetFeedRate;
       IsRapid -> RapidLength / RapidTime, else FeedLength / FeedTime; TotalLength / TotalTime both */
    double fl = 0, rl = 0, ft = 0, rt = 0, lo[3] = { 1e300, 1e300, 1e300 }, hi[3] = { -1e300, -1e300, -1e300 };
    int rt_ok = 1, rf_op = -2; double rf = 0;
    for (int i = 0; i < vfnm; i++) {
        const NcMotion *q = &vfm[i]; if (q->kind == NCM_TOOL) continue;
        double L = vf_mlen(q);
        if (q->feed < 0) { rl += L;
            if (q->op_index != rf_op) { rf_op = q->op_index; if (!vf_rapid_feed(rf_op, &rf, NULL, 0)) rf = 0; }
            if (rf > 0) rt += L / rf; else rt_ok = 0; }
        else { fl += L; if (q->feed > 0) ft += L / q->feed; }
        for (int e = 0; e < 2; e++) { double w[3]; vf_world(q, e ? q->b : q->a, w); for (int c = 0; c < 3; c++) { double v = w[c]; if (v < lo[c]) lo[c] = v; if (v > hi[c]) hi[c] = v; } }
    }
    ROW("Feed Length", "%.3f", fl);
    char tt[96]; vf_time(tt, sizeof tt, ft * 60.0); ROW("Feed Time", "%s", tt);   /* TimeToText(FeedTime * 60), FeedTime in minutes */
    ROW("Min/Max X", "%.3f / %.3f", lo[0], hi[0]); ROW("Min/Max Y", "%.3f / %.3f", lo[1], hi[1]); ROW("Min/Max Z", "%.3f / %.3f", lo[2], hi[2]);
    ROW("Rapid Length", "%.3f", rl);
    if (rt_ok) { vf_time(tt, sizeof tt, rt * 60.0); ROW("Rapid Time", "%s", tt); } else ROW("Rapid Time", "%s", "");   /* "" = a rapid feed not known (an archived axis) */
    ROW("Total Length", "%.3f", fl + rl);
    if (rt_ok) { vf_time(tt, sizeof tt, (ft + rt) * 60.0); ROW("Total Time", "%s", tt); } else ROW("Total Time", "%s", "");
    ROW("Coolant", "%s", ""); ROW("Compensation Type", "%s", ""); ROW("Compensation Direction", "%s", "");   /* ours: not passed */
    double mrf = 0;
    if (m && m->kind != NCM_TOOL && m->feed >= 0) ROW("Feed Rate", "%.3f", m->feed);
    else if (m && m->kind != NCM_TOOL && vf_rapid_feed(m->op_index, &mrf, NULL, 0)) ROW("Feed Rate", "%.3f", mrf);   /* a rapid: its RapidFeedrate (GetFeedRate) */
    else ROW("Feed Rate", "%s", "");
    const char *g = !m ? "" : m->kind == NCM_RAPID ? "G0" : m->kind == NCM_LINE ? "G1" : m->kind == NCM_CW ? "G2" : m->kind == NCM_CCW ? "G3" : "";
    ROW("NC Code", "%s", g);                                                /* "G" + McamMoveInfo.gCode (NCI code: 0..3 here) */
    if (m && m->kind != NCM_TOOL) ROW("Spindle Speed", "%.3f", (double)m->rpm); else ROW("Spindle Speed", "%s", "");
#undef ROW
    return k;
}
void vf_stop(void) {
    if (!vf_on) return;
    vf_cut_snaps(0);
    free(vf_ism); vf_ism = NULL; vf_ism_n = 0;
    vf_free(vf); vf = NULL; lv_free(vt); vt = NULL; vt_done = 0; vf_lf_free(); free(vt_snaps); free(vt_snap_lv); vt_snaps = NULL; vt_snap_lv = NULL; free(vfm); vfm = NULL; vfnm = 0; vf_pos = 0; free(vfr); vfr = NULL; vfrn = 0; vf_warning[0] = 0; free(vf_hits); vf_hits = NULL;
    free(vf_opseq); free(vf_toolci); vf_opseq = vf_toolci = NULL; vf_nop = 0;
    free(vf_snaps); vf_snaps = NULL; free(vf_snap_m); free(vf_snap_w); vf_snap_m = vf_snap_w = NULL; vf_nsnap = vf_cap_snap = 0;
    for (int i = 0; i < vf_ntl; i++) if (vf_tls[i].ok == 1) vf_tool_free(&vf_tls[i].t);
    vf_ntl = 0;
    memcpy(bp_tool_m, vf_ident, sizeof bp_tool_m);
    vf_on = 0; vf_playing = 0; vf_run = 0; bp_tool_on = 0;
    free(vf_cmp_top); vf_cmp_top = NULL; free(vf_cmp_tri); vf_cmp_tri = NULL; vf_cmp_ntri = 0; vf_cmp_open = 0; vf_cmp_applied = 0; vf_cmp_nitems = 0; vf_cmp_sel = -1;
    scene_set_verify(NULL, 0, NULL, 0, 0); scene_set_verify_lines(NULL, 0);
}
/* ---- the stock (formats/simulator.md 11): the active machine group's Stock Setup, as GetStockSetupValuesInForUBVS passes it
   (shape, cylinder, box, STL name; section 2). Returns why the stock that is set cannot be used (NULL = it can, or none is
   set: *SET 0). BOX = its world bounds; *TRI / *NT = its model (9 doubles per triangle) when it is not a box along the axes. */
char vf_stock_text[300];
static const char *vf_stock_setup(int *set, double box[6], double **tri, int *nt) {
    *tri = NULL; *nt = 0;
    int sh = F.stock_shape;                             /* (before stock_ok: it turns a missing STL file into shape 0) */
    *set = sh == 0 ? F.stock[0] > 0 && F.stock[1] > 0 && F.stock[2] > 0 : sh == 1 ? F.stock[0] > 0 && F.stock[1] > 0 : sh == 2 ? F.stock_solid > 0 : F.stock_file[0] != 0;
    if (!*set) return NULL;
    if (F.stock_rec && (F.stock_gtype == 1 || F.stock_gtype == 6)) return "it is a lathe machine group's";
    if (!stock_supported()) return "its plane is not one of the standard ones";   /* NOT DECODED, cui_stock.c */
    if (!stock_ok()) return sh == 3 ? "its STL file is missing" : "its sizes are not valid";
    double L[12][6];
    if (sh == 0 && (!F.stock_rec || F.stock_vno <= 6)) {   /* the system planes but Iso turn the box onto the world axes */
        stock_calc_lines(L);
        for (int k = 0; k < 3; k++) { box[k] = 1e300; box[3 + k] = -1e300; }
        for (int l = 0; l < 12; l++) for (int e = 0; e < 2; e++) for (int k = 0; k < 3; k++) { double q = L[l][3 * e + k]; box[k] = fmin(box[k], q); box[3 + k] = fmax(box[3 + k], q); }
        return NULL;
    }
    if (sh == 1) {
        /* a cylinder: GetStockSetupValuesInForUBVS @18002e8e0 (shape 1, mill; sim_decomp/exports.c l.452-497): the box = stock
           origin (+0x1248..) - world_to_view(plane origin +0x8f8; 0 here: stock_supported) along the axis (+0x126c) for the length
           (+0x1238), +- diameter (+0x1230) / 2 across; the diameter |+0x1230| (+0x270); "centred" (+0x1270) is cleared unless the
           origin's other two coordinates are 0, where it changes nothing. Then FUN_180029e80 -> machsim's mesh (cui_vfopts.c
           vfo_cyl_stock). In every stock plane: the function never rotates the origin or the axis by the stock view (+0x8aa is
           only the world_to_view of the plane origin), so a non-Top stock plane's cylinder goes to Verify as world coordinates
           unrotated (the main window's drawing rotates it: the two differ, as in Mastercam). */
        int ax = F.stock_axis >= 0 && F.stock_axis <= 2 ? F.stock_axis : 2, u = (ax + 1) % 3, w = (ax + 2) % 3;
        double r = F.stock[0] * 0.5, len = F.stock[1];
        box[ax] = F.stock_org[ax]; box[3 + ax] = F.stock_org[ax] + len;
        box[u] = F.stock_org[u] - r; box[3 + u] = F.stock_org[u] + r; box[w] = F.stock_org[w] - r; box[3 + w] = F.stock_org[w] + r;
        int k = vfo_cyl_stock(fabs(F.stock[0]), ax, 0, box, tri);
        if (k < 0) return "there is not enough memory for its model";
        if (k == 0) return "its sizes are not valid";
        *nt = k; vf_mesh_ms = 1; return NULL;
    }
    if (sh == 2) {   /* the solid (+0x1268) as mcverify FUN_180029bc0 writes it (wr_stl at 0.001 in / 0.02 mm): MW-SOLID, OCCT's mesh at those
                        tolerances (cui_vfopts.c vfo_solid_stock_tris; an approved approximation of Parasolid's faceting); world coordinates */
        double *o = NULL; int occ = 0, n = vfo_solid_stock_tris(F.stock_solid, &o, &occ);
        if (n <= 0) { free(o); return "its solid is not in the part, or has no model"; }
        for (int k = 0; k < 3; k++) { box[k] = 1e300; box[3 + k] = -1e300; }
        for (int i = 0; i < 3 * n; i++) for (int k = 0; k < 3; k++) { double q = o[3 * (size_t)i + k]; box[k] = fmin(box[k], q); box[3 + k] = fmax(box[3 + k], q); }
        *tri = o; *nt = n; vf_mesh_ms = occ; return NULL;
    }
    const float *v; const int *t; int n = stock_model(&v, &t);   /* CreateShadedStockModel (cui_stock.c): what the main window shades */
    if (n <= 0) return sh == 2 ? "its solid is not in the part, or has no model" : sh == 3 ? "its STL file has no triangles" : "its axis is not along a standard plane";
    double *o = malloc((size_t)n * 9 * sizeof *o);
    if (!o) return "there is not enough memory for its model";
    for (int k = 0; k < 3; k++) { box[k] = 1e300; box[3 + k] = -1e300; }
    for (int i = 0; i < 3 * n; i++) for (int k = 0; k < 3; k++) { double q = v[3 * (size_t)t[i] + k]; o[3 * (size_t)i + k] = q; box[k] = fmin(box[k], q); box[3 + k] = fmax(box[3 + k], q); }
    *tri = o; *nt = n;
    return NULL;
}
static const char *vf_shape_name(void) { static const char *const N[4] = { "box", "cylinder", "solid", "STL file" }; return N[F.stock_shape & 3]; }
static void vf_start_x(int smi, const StockModelOp *sm, const double *smbox, double *smtri, int smnt);
void vf_start(void) { vf_start_x(-1, NULL, NULL, NULL, 0); }
/* View Stock Model (opmanager 4184, formats/stock_model.md 8) of op F.ops[SMI]: OURS - Mastercam's result comes from its sweep engine (ifsweep.dll), here the
   source operations are cut by our Verify engine from the op's own initial stock. The initial stock: cui_stockmodel.c smop_stock; here the Rectangular one
   (CStockModel::BuildIffFileFromStockModelParameters @1806d53f0 case 0: the origin moved by the anchor button, ~/mastercam-re/work/sm107/out/
   core_stockmodel.c l.1967-2012); a stock plane, the other shapes: smop_stock; an initial-stock operation: refused. 0 = refused (*WHY) */
int vf_stockmodel_box(const StockModelOp *sm, double box[6], char *why, size_t wn) {
    if (sm->shape != 0) { snprintf(why, wn, "its initial stock is \"%s\": only Rectangular is decoded here (NOT DECODED)", stockmodel_shape_name(sm->shape)); return 0; }
    for (int k = 0; k < 3; k++) if (!(sm->size[k] > 1e-4)) { snprintf(why, wn, "its stock has no size"); return 0; }   /* case 0: a size <= tol -> no stock file */
    for (int k = 0; k < sm->nsources; k++) if (sm->source_flag[k]) { snprintf(why, wn, "it starts from another stock model / operation: NOT DECODED"); return 0; }
    double x = sm->origin[0], y = sm->origin[1], z = sm->origin[2], dx = sm->size[0], dy = sm->size[1], dz = sm->size[2];
    switch (sm->anchor) {                                /* Params +0xe18 */
    case 1: y -= dy; z -= dz; break;
    case 2: x -= dx; y -= dy; z -= dz; break;
    case 3: x -= dx; z -= dz; break;
    case 4: z -= dz; break;
    case 5: y -= dy; break;
    case 6: x -= dx; y -= dy; break;
    case 7: x -= dx; break;
    case 8: break;
    default: x -= dx / 2; y -= dy / 2; z -= dz; break;
    }
    box[0] = x; box[1] = y; box[2] = z; box[3] = x + dx; box[4] = y + dy; box[5] = z + dz; return 1;
}
int vf_stockmodel_op(void) {                            /* the one selected Stock Model op; -1 */
    int hit = -1; for (int i = 0; i < F.nops; i++) if (op_selected(i)) { if (F.ops[i].opcode != 0x8b || hit >= 0) return -1; hit = i; }
    return hit;
}
void vf_stockmodel_view(void) {
    int i = loaded ? vf_stockmodel_op() : -1; if (i < 0) return;
    StockModelOp sm; double box[6], *smt = NULL; int smn = 0; char why[200] = "";
    if (!stockmodel_read(&F, &F.ops[i], &sm)) { cui_message("apprenticeCAM", "apprenticeCAM: the Stock Model's record cannot be read."); return; }
    if (F.ops[i].made) {                                 /* a made op's sources by its own references (cui_xformop.c) */
        sm.nsources = 0; for (int t = 0; t < F.ntp; t++) if (F.tp[t].op_id == F.ops[i].id && F.tp[t].kind == 23 && sm.nsources < 64) { int q = xfop_src_row(&F.tp[t]); sm.sources[sm.nsources++] = q >= 0 ? F.ops[q].id : -1; }
    }
    if (!sm.nsources) snprintf(why, sizeof why, "it has no source operations");
    for (int k = 0; k < sm.nsources && !why[0]; k++) {
        int q = -1; for (int j = 0; j < F.nops; j++) if (F.ops[j].id == sm.sources[k]) q = j;
        if (q < 0) snprintf(why, sizeof why, "a source operation is not in the part");
        else if (op_dirty(q)) snprintf(why, sizeof why, "its source operation %d is dirty: regenerate it first", q + 1);
    }
    if (why[0] || !smop_stock(i, box, &smt, &smn, why, sizeof why)) { cui_message("apprenticeCAM", "apprenticeCAM: the stock model is not computed - %s.", why); return; }
    vf_start_x(i, &sm, box, smt, smn); free(smt);
    if (vf_on) { vf_seek(vfnm); vf_frame_still(); }
}
/* the stock model's result as the initial stock (Options source 2, shape 4): its source operations' motions cut from its initial stock
   (as View Stock Model; the stock colour, key -1). Returns the motions cut. */
static int vf_precut(const int *src, int nsrc) {
    char *only = calloc((size_t)F.nops + 1, 1); int any = 0;
    for (int i = 0; i < F.nops; i++) for (int k = 0; k < nsrc; k++) if (F.ops[i].id == src[k] && F.ops[i].opcode != 0x8b && !lv_is_lathe(F.ops[i].opcode)) { only[i] = 1; any = 1; }
    NcMotion *m = NULL; NcFrame *fr = NULL; int nfr = 0, n = any ? nc_motions_fr(vf_lf, camops, ncamops, only, &m, &fr, &nfr) : 0, c = 0;
    free(only);
    for (int i = 0; i < n; i++) {
        if (m[i].kind == NCM_TOOL) continue;
        Tool fb; const Tool *tl = vf_tool_of(&m[i], &fb); VfTool t;
        if (tl->dia <= 0 || !vf_tool(tl, &t)) continue;
        vf->key = -1; vf->check = 0; vf->hit = 0;
        vf_cut(vf, &t, &m[i], m[i].frame ? &fr[m[i].frame] : NULL); vf_tool_free(&t); c++;
    }
    free(m); free(fr); vf_set_initial(vf); return c;
}
static void vf_start_x(int smi, const StockModelOp *sm, const double *smbox, double *smtri, int smnt) {   /* (SMTRI: the caller frees it) */
    char *only = calloc(F.nops + 1, 1); int any = 0;
    for (int i = 0; i < F.nops; i++) if (sm ? i != smi : op_selected(i)) {
        int take = !sm; if (sm) for (int k = 0; k < sm->nsources; k++) take |= F.ops[i].id == sm->sources[k];
        if (take) { only[i] = 1; any = 1; } }
    /* the Backplot rule (COpMgrTree::BackplotSelected @180352030): no selected op -> opmanres 3964 */
    if (!any) { cui_message("apprenticeCAM", "No operations were selected.  Please select at least one operation."); free(only); return; }
    if (!sm && dop_check(DOP_VERIFY)) { free(only); return; }     /* BackplotSelected / VerifySelected -> DirtyOperationWarning (dialog 977, cui_dirty.c) */
    if (bp_on) { free(only); return; }                  /* runVerifyDlg @18000d110: BackplotActive() -> nothing, no message (formats/simulator.md 2) */
    if (vf_on) vf_stop();                               /* (after VerifySelected's checks: a refused launch leaves the open Simulator as it is) */
    vf_warning[0] = 0; vf_lf_make();
    int nsel = 0, nleft = 0;
    for (int i = 0; i < F.nops; i++) if (only[i]) {
        int c = vf_op(i)->opcode; const char *why;
        if (c == 0x8b || c == 17) { only[i] = 0; continue; }   /* a Stock model (mcverify FUN_180030940 skips it too), a Manual entry: nothing to cut */
        nsel++;
        why = vf_opcode_unsup(c);
        if (!why && sm && (lv_is_lathe(c) || lv_part_op(c))) why = "a lathe operation (a stock model of turning is not computed)";
        if (why) { vf_warn_op(i, why); only[i] = 0; nleft++; }
    }
    int lathe = -1, mill = -1;                          /* the first turning (or part handling) op; the first milling op */
    NcMotion *m = NULL; NcFrame *fr = NULL; int nfr = 0, n = nsel > nleft ? nc_motions_fr(vf_lf, camops, ncamops, only, &m, &fr, &nfr) : 0, left0 = nleft;
    for (int i = 0; i < F.nops; i++) if (only[i]) { int tu = lv_is_lathe(vf_op(i)->opcode), ph = lv_part_op(vf_op(i)->opcode); const char *why = tu || ph ? lv_unsup(vf_lf, m, n, fr, i) : vf_motions_unsup(m, n, i);
        /* the turning engine cannot take a milled part back (ours): a chuck or stock that moves, and every cut, after milling */
        if (!why && mill >= 0 && (tu || vf_op(i)->opcode == 232 || vf_op(i)->opcode == 233)) why = tu ? "turning after a milling operation (only turning before milling is simulated)" : "it clamps or moves the part after a milling operation (not simulated)";
        if (!why) { if (!tu && !ph) { if (mill < 0) mill = i; } else if (lathe < 0) lathe = i; }
        if (why) { vf_warn_op(i, why); only[i] = 0; nleft++; } }
    if (nleft > left0) { free(m); free(fr); m = NULL; fr = NULL; n = nsel > nleft ? nc_motions_fr(vf_lf, camops, ncamops, only, &m, &fr, &nfr) : 0; }
    if (n <= 0) {
        free(m); free(fr); free(only);
        if (vf_warning[0]) cui_message("apprenticeCAM", "None of the selected operations can be verified:\n\n%s", vf_warning);
        return;
    }
    if (nleft) {
        char *w = strdup(vf_warning);
        snprintf(vf_warning, sizeof vf_warning, "INCOMPLETE: %d of the %d selected operations %s not cut here - the stock shown is not the finished part:\n%s", nleft, nsel, nleft == 1 ? "is" : "are", w);
        free(w);
    }
    double maxr = 0, mind = 1e300;
    for (int i = 0; i < n; i++) { const Tool *tl = vf_turns(&m[i]) ? NULL : mcam_tool(&F, m[i].tool); if (tl && tl->dia > 0) {
        if (tl->dia / 2 > maxr) maxr = tl->dia / 2; if (tl->dia < mind) mind = tl->dia; } }
    double ztop = 0; int have_top = 0;                  /* the selected ops' highest top of stock */
    int first = -1; for (int i = F.nops - 1; i >= 0; i--) if (only[i]) first = i;
    for (int i = 0; i < F.nops; i++) if (only[i] && !lv_is_lathe(vf_op(i)->opcode) && !lv_part_op(vf_op(i)->opcode)) {
        CamOp *c = otx_camop(i); double tz;
        if (c) { if (!cam_op_top(&c->p)) continue; tz = c->p.top_z; }   /* (an op in another plane: its top of stock is not a world height) */
        else { CamOp t; char e[64]; if (!cam_op_from_file(&F, i, &t, e, sizeof e)) continue; tz = t.p.top_z; int top = cam_op_top(&t.p);
            for (int ci = 0; ci < t.nchains; ci++) cam_chain_free(&t.chains[ci]);   /* stack CamOp: free the arrays only */
            free(t.chains); free(t.holes); free(t.m); if (!top) continue; }
        if (!have_top || tz > ztop) ztop = tz; have_top = 1;
    }
    free(only);
    double box[6], *tri = NULL; int nt = 0, set = 0; const char *shape = vf_shape_name(), *why = NULL;
    int from_opts = 0, opt_sm = -1, opt_nsrc = 0, opt_src[64]; static char opt_why[300];
    vf_mincell = mind < 1e200 ? mind / 20 : 0;
    /* a lathe machine group's stock (also for its milling ops): the turning engine holds it until the first milling motion (formats/simulator.md 14) */
    int gid = la_machine_group_of(&F, cui_mg_op_group(first));
    LVf *lv = !sm && (lathe >= 0 || lv_lathe_group(&F, gid)) ? lv_open(vf_lf, first, gid, m, n, fr) : NULL;
    if (lv && ((lv->box_stock && lathe < 0) || !lv_box(lv, box))) { lv_free(lv); lv = NULL; }   /* (no lathe stock and nothing turned: as a milling part) */
    if (lathe >= 0 && !lv) { free(m); free(fr); cui_message("apprenticeCAM", "Unable to estimate stock extents.  Please use Stock Setup."); return; }   /* mcverifyres 163 */
    if (lv) {
        set = 1;
        if (lv->box_stock) vf_add_warning("No stock is set in the lathe Stock Setup: a cylinder around the toolpaths is cut instead.");
        char b4[300] = "";                              /* (the starting stock is a stored one: what was computed here since is not in it) */
        for (int i = 0; i < first; i++) if (lv_is_lathe(vf_op(i)->opcode) && (F.ops[i].made || otx_camop(i)) && la_machine_group_of(&F, cui_mg_op_group(i)) == gid) { size_t k = strlen(b4); snprintf(b4 + k, sizeof b4 - k, "%s%d", k ? ", " : "", i + 1); }
        if (b4[0]) vf_add_warning("The stock at the start does not have the cuts of operation %s (made or regenerated here, not selected): select it too.", b4);
        if (lv->comp_err[0]) vf_add_warning("Not read from the lathe Stock Setup - %s.", lv->comp_err);
    } else if (sm) { memcpy(box, smbox, sizeof box); tri = NULL; nt = 0; set = 1; if (smtri && (tri = malloc((size_t)smnt * 9 * sizeof *tri))) { memcpy(tri, smtri, (size_t)smnt * 9 * sizeof *tri); nt = smnt; } }
    else if (vfo_use_options() && vfo_vars.src == 2) {   /* Backplot/Verify Options > Stock (FUN_18002de40 true, FUN_18002aca0 source 2; cui_vfopts.c) */
        static const char *const SN[5] = { "box", "cylinder", "solid", "STL file", "stock model" };
        int osh = 0; set = 1; why = vfo_stock(&osh, box, &tri, &nt, &opt_sm); vf_mesh_ms = osh == 1 || (osh == 2 && vfo_stock_occ); shape = SN[osh >= 0 && osh <= 4 ? osh : 0]; from_opts = 1;
        if (!why && opt_sm >= 0) {                  /* the stock model's result: its initial stock cut by its source operations (as View Stock Model) */
            StockModelOp so; char w2[200] = "";
            if (!stockmodel_read(&F, &F.ops[opt_sm], &so)) why = "its stock model's record cannot be read";
            else if (!smop_stock(opt_sm, box, &tri, &nt, w2, sizeof w2)) { snprintf(opt_why, sizeof opt_why, "its stock model's initial stock - %s", w2); why = opt_why; }
            else { opt_nsrc = so.nsources; memcpy(opt_src, so.sources, sizeof(int) * (size_t)(so.nsources < 64 ? so.nsources : 64)); }
        }
    } else { vf_mesh_ms = 0; why = vf_stock_setup(&set, box, &tri, &nt); }
    if (set && !why && !(box[3] - box[0] > 1e-9 && box[4] - box[1] > 1e-9 && box[5] - box[2] > 1e-9)) { why = "it has no volume"; free(tri); tri = NULL; }
    if (!lv && (!set || why)) {
        if (!vf_stock_box(&F, m, n, fr, maxr, have_top ? ztop : NAN, 0, box)) { free(m); free(fr); cui_message("apprenticeCAM", "Unable to estimate stock extents.  Please use Stock Setup."); return; }   /* mcverifyres 163 */
        if (set) vf_add_warning("The stock in %s (%s) cannot be used: %s. A box around the toolpaths is cut instead.", from_opts ? "Backplot/Verify Options" : "Stock Setup", shape, why);
    }
    double cell = hypot(box[3] - box[0], box[4] - box[1]) / 400;      /* resolution: ours (NOT DECODED in Mastercam) */
    if (mind < 1e200 && mind / 20 > cell) cell = mind / 20;
    vt = lv; vt_done = 0;
    if (!vt) { vf = vf_new(box[0], box[1], box[3], box[4], box[5], box[2], cell); if (vf) { vf->mw_prec_index = vf_set.precision; vf->nc_tol = mc_systol_units(mcam_is_metric(&F))->nc_tol; } }
    if (tri) {
        int open = vf_stock_mesh(vf, tri, nt);
        if (vf && !sm && (!strcmp(shape, "STL file") || ((!strcmp(shape, "cylinder") || !strcmp(shape, "solid")) && vf_mesh_ms))) vf->mw_mesh_mc = 1;   /* the STL's / machsim's cylinder triangles, a solid's OCCT mesh (MW-SOLID): the port's field from them (verify.c mw_try) */
        if (open) vf_add_warning("The stock's model is not closed: %.1f%% of it is missing here.", 100.0 * (open < 0 ? 1 : (double)open / ((double)vf->nx * vf->ny)));
        free(tri);
    }
    if (vf && !why && opt_sm >= 0) {
        int c = vf_precut(opt_src, opt_nsrc);
        vf_add_warning("Initial stock: Stock Model \"%s\" (Backplot/Verify Options) - its source operations cut here by apprenticeCAM's own Verify engine (%d motions), not by Mastercam's stock model engine.", F.ops[opt_sm].comment[0] ? F.ops[opt_sm].comment : F.ops[opt_sm].type, c);
    }
    if (vt) snprintf(vf_stock_text, sizeof vf_stock_text, vt->box_stock ? "stock: a cylinder around the toolpaths (no lathe Stock Setup)" : "stock: %s from the lathe Stock Setup", vt->has[0] && vt->has[1] ? "left and right spindle" : vt->has[1] ? "right spindle" : "left spindle");
    else snprintf(vf_stock_text, sizeof vf_stock_text, !set ? "stock: a box around the toolpaths (no Stock Setup)" : why ? "stock: a box around the toolpaths" : sm ? "Stock Model, computed by our Verify engine (not Mastercam's)" : from_opts ? "stock: %s from Backplot/Verify Options" : "stock: %s from Stock Setup", shape);
    if (sm) vf_add_warning("Stock Model \"%s\": computed by apprenticeCAM's own Verify engine, not by Mastercam's stock model engine. Display only: no operation uses it.", sm->name);
    vfm = m; vfnm = n; vf_pos = 0; vfr = fr; vfrn = nfr;
    vf_build_opseq();
    vf_hits = calloc(vfnm + 1, 1);
    vf_build_tools();
    vf_on = 1; vf_newwin = 1; vf_playing = 0; vf_run = 0; vf_last_stop = 0; vf_dirty = 1;
    vf_settings_load();                                 /* mastercamsimulatordefaults.x, at every launch (formats/simulator.md 5) */
    if (vf_set.tol_metric != (mcam_is_metric(&F) != 0)) {   /* UbvsSimulationSettingsProviderHelper.UpdateUnits: the tolerances to the job's units */
        int to_mm = mcam_is_metric(&F) != 0;
        for (int i = 0; i < vf_set.cmp_n; i++) if (isfinite(vf_set.cmp_end[i])) vf_set.cmp_end[i] = vf_upd_value(vf_set.cmp_end[i], to_mm);
        vf_set.stock_to_leave = vf_upd_value(vf_set.stock_to_leave, to_mm);
        vf_set.coll_tol = (float)vf_upd_value(vf_set.coll_tol, to_mm);          /* UpdateValue(float): (float) of the double one */
        vf_set.holder_coll_tol = (float)vf_upd_value(vf_set.holder_coll_tol, to_mm);
        vf_set.tol_metric = to_mm;
    }
    if (vf) { vf->mw_ctol = vf_set.coll_tol; vf->mw_htol = vf_set.holder_coll_tol; }   /* UpdateParameters: slots 99 / 107 (mw_engine.md 10.au) */
    vfw_n = -1; vfw_set = 0;                            /* the workpiece, sent once at the session's start (vf_wp_build) */
    if (vf) { vf_wp_build(); vfw_set = vfw_n > 0; }
    vf_cmp_setup();
    free(vf_ism); vf_ism = NULL; vf_ism_n = 0;          /* the initial stock's mesh (InitialStockColor) */
    vfx_n = -1;                                         /* the fixtures are meshed again (vf_fix_build) */
    { float ic[3] = { vf_set.istock_rgb[0] / 255.f, vf_set.istock_rgb[1] / 255.f, vf_set.istock_rgb[2] / 255.f };
      if (vf) vf_ism_n = vf_mesh(vf, NULL, NULL, 0, ic, &vf_ism);
      else if (vt) { size_t c = 0; lv_mesh(vt, NULL, 0, ic, &vf_ism, &vf_ism_n, &c); } }
    vf_apply_visibility();
    snprintf(status, sizeof status, "verify: %d motions, stock %.3f x %.3f x %.3f", n, box[3] - box[0], box[4] - box[1], box[5] - box[2]);
}
/* ---- the Simulator player (formats/simulator.md 4) ------------------------------------------------------------------
 * One "step" = one motion of vfm (UBVS: one move of the toolpath; ours: tool-change markers NCM_TOOL count as steps too).
 * vf_step: mwsimstreammanager MachineSimulationPlayer.rst_StandardPlay's loop body - DoNextStep, then the stop conditions
 * between the previous step context and the new one: operation change (pOperationIter differs, or no previous context),
 * tool change (ToolId differs / none before), X / Y / Z change (|new - old| > 0.001, MathUtil.IsNotEq(.., 0.001)), each only
 * when GetStopConditionsEnabled(). Returns the VF_STOP_* bits; -1 at the end of the toolpath. */
static int vf_step(void) {
    if (vf_pos >= vfnm) return -1;
    vf_apply(vf_pos); vf_pos++;
    const NcMotion *n = &vfm[vf_pos - 1], *o = vf_pos >= 2 ? &vfm[vf_pos - 2] : NULL;
    int st = 0;
    if (!vf_set.stop_enabled) return 0;
    if (vf_set.stop_collision && vf_hits[vf_pos - 1]) st |= VF_STOP_COLLISION;   /* MachineSimulationPlayer l.1253: GetStopCollision() && globalCollisionOccured */
    if (vf_set.stop_opchange && (!o || o->op_index != n->op_index)) st |= VF_STOP_OPCHANGE;
    if (vf_set.stop_toolchange && (!o || o->tool != n->tool)) st |= VF_STOP_TOOLCHANGE;
    if (o) {
        double nw[3], ow[3]; vf_world(n, n->b, nw); vf_world(o, o->b, ow);
        if (vf_set.stop_dx && fabs(nw[0] - ow[0]) > 0.001) st |= VF_STOP_XCHANGE;
        if (vf_set.stop_dy && fabs(nw[1] - ow[1]) > 0.001) st |= VF_STOP_YCHANGE;
        if (vf_set.stop_dz && fabs(nw[2] - ow[2]) > 0.001) st |= VF_STOP_ZCHANGE;
    }
    return st;
}
/* the end of the toolpath during a job: LoopSimulation restarts it (rst_StandardPlay: "if (!LoopSimulation || (num > 0 &&
   simMode != RUN_PLAY)) break; ResetSimulation ...; if (simMode == RUN_SINGLE_OPERATION) break;"). Returns 1 = go on. */
static int vf_at_end(int mode, int steps) {
    if (!vf_set.loop || (steps > 0 && mode != VF_RUN_PLAY)) return 0;
    vf_to_start(); vf_dirty = 1;
    return mode != VF_RUN_SINGLE_OP;
}
/* one job step with its break rule (rst_StandardPlay: RUN_SINGLE_STEP stops after one step, RUN_SINGLE_OPERATION when the
   operation changed, every mode on a stop condition). Returns 1 = the job goes on. */
static int vf_job_step(int mode, int *steps) {
    int st = vf_step();
    if (st < 0) return vf_at_end(mode, *steps);
    (*steps)++;
    int opch = vf_pos == 1 || vfm[vf_pos - 1].op_index != vfm[vf_pos - 2].op_index;
    if (mode == VF_RUN_STEP || (mode == VF_RUN_SINGLE_OP && opch) || st) { vf_last_stop = st; return 0; }
    return 1;
}
/* the speed regulator (ubvs.dll UBVS.Regulator.UpdateValues; base ModuleWorks Regulator(minSpeed 0, maxSpeed 20,
   initialSpeed 10)): k = min(TotalMoveCount * Multiplicator(1) * 2 / 3000, 1); moves/s = 5k + (3000k - 5k) / 400 * speed^2;
   frames/s = 20 - 0.75 * speed. Pacing: our wall-clock budget per timer tick (the Regulate / Flush / Render timing of the
   original is not copied - ours). */
double vf_moves_per_second(void) {
    double k = fmin((double)vfnm * 1.0 * 2.0 / 3000.0, 1.0), lo = 5.0 * k, hi = 3000.0 * k;
    return lo + (hi - lo) / 400.0 * (double)vf_set.speed * (double)vf_set.speed;
}
double vf_frames_per_second(void) { return 20.0 + -0.75 * (double)vf_set.speed; }
void vf_advance(void) {
    if (!vf_run || !vf_on) { vf_playing = 0; return; }
    double now = cui_clock(), dt = now - vf_last_adv;
    if (dt < 0.02) return;
    vf_last_adv = now;
    double mps = vf_moves_per_second();
    if (mps <= 0) return;                                          /* speed 0 with a tiny toolpath: k = 0 */
    int todo = (int)(dt * mps) + 1;
    double t0 = cui_clock();
    while (todo-- > 0) {
        if (!vf_job_step(vf_run, &vf_job_steps)) { vf_run = 0; break; }
        if ((vf_pos & 63) == 0 && cui_clock() - t0 > 0.030) break;   /* keep the UI live (ours) */
    }
    vf_playing = vf_run != 0;
    /* a new frame at most framePerSecond times a second while running (Regulator: millisecondsPerFrame), always at a stop */
    if (!vf_run || now - vf_last_render >= 1.0 / vf_frames_per_second()) { vf_dirty = 1; vf_last_render = now; }
}
/* start a job (MainWindowViewModel commands -> MachineSimulationPlayer): RUN_PLAY / RUN_SINGLE_OPERATION run paced by
   vf_advance; RUN_SINGLE_STEP and RUN_FASTFORWARD (Regulate(fastForward): no pacing) run here at once */
void vf_job(int mode) {
    if (!vf_on) return;
    vf_last_stop = 0;
    if (mode == VF_RUN_STEP || mode == VF_RUN_FASTFORWARD) {
        int steps = 0; vf_run = 0;
        while (vf_job_step(mode, &steps)) { }
        vf_playing = 0; vf_dirty = 1;
        return;
    }
    vf_run = mode; vf_playing = 1; vf_last_adv = cui_clock(); vf_last_render = 0; vf_job_steps = 0;
    if (vf_pos >= vfnm && !vf_set.loop) { vf_run = 0; vf_playing = 0; }      /* at the end without Loop: DoNextStep fails at once */
}
/* Previous Operation (ApplyPrevOperation: StepContextOperationIterator.MoveBack): inside an operation -> its first move,
   at its first move -> the first move of the previous operation that has moves; JumpTo without forward motion */
void vf_prev_op(void) {
    if (!vf_on || vf_pos <= 0) return;
    vf_run = 0; vf_playing = 0;
    int cur = vf_pos - 1, first = cur;                              /* the current move and its operation's first move */
    while (first > 0 && vfm[first - 1].op_index == vfm[cur].op_index) first--;
    int target = first;
    if (cur == first && first > 0) { target = first - 1; while (target > 0 && vfm[target - 1].op_index == vfm[first - 1].op_index) target--; }
    vf_seek(target + 1);                                            /* "at move m" = moves [0, m] applied */
}
void vf_sync_tool(void) {                         /* the tool at the current motion's end (scene globals of Backplot) */
    scene_tool_sim = 1;                                 /* (the Simulator's tool: drawn in its viewport only, scene.h) */
    if (!vf_on || !vfnm) { bp_tool_on = 0; return; }
    const NcMotion *m = &vfm[vf_pos ? vf_pos - 1 : 0];
    if (vf_turns(m)) { bp_tool_on = 0; return; }        /* a lathe tool is drawn with the stock (vf_push_mesh) */
    vf_world(m, m->b, bp_tool_pos);
    memcpy(bp_tool_m, m->frame ? vfr[m->frame].m : vf_ident, sizeof bp_tool_m);   /* the tool stands along its plane's Z */
    bp_tool_num = m->tool;
    memset(&bp_tool_op, 0, sizeof bp_tool_op);
    if (!mcam_tool(&F, bp_tool_num)) {
        int oi = m->op_index; CamOp *c = oi >= 0 && oi < F.nops ? otx_camop(oi) : NULL;
        bp_tool_op.num = bp_tool_num;
        if (c) { bp_tool_op.dia = c->p.tool_dia; bp_tool_op.type = c->p.tool_type; bp_tool_op.corner_r = c->p.corner_r; bp_tool_op.tip_angle = c->p.tip_angle; }
        else if (oi >= 0 && oi < F.nops && F.ops[oi].raw) {
            const Op *o = &F.ops[oi]; double dd = 0; if (o->raw_n >= 0x358) memcpy(&dd, o->raw + 0x350, 8);
            bp_tool_op.dia = dd; bp_tool_op.type = otx_s16(o, 0x34c); }
    }
    bp_tool_on = vf_set.tool_vis != 0; bp_draw_cutter = 1; bp_draw_holder = 1;   /* Tool checkbox (RenderingSettings Tool) */
    bp_tool_shaded = 1;                                 /* ours: the Simulator draws a shaded tool */
    for (int i = 0; i < 3; i++) bp_tool_rgba[i] = vf_set.flute_rgb[i] / 255.f;   /* RenderingSettings MillingFluteColor (the cutting part) */
    for (int i = 0; i < 3; i++) bp_holder_rgba[i] = vf_set.holder_rgb[i] / 255.f;   /* MillingHolderColor */
    bp_tool_rgba[3] = bp_holder_rgba[3] = vf_set.tool_vis == 2 ? vf_set.tool_alpha : 1;   /* RenderableMillingToolPartMesh: MillingToolAlpha at CV_TRANSPARENT */
}
/* one frame of the window (mcamui draw_verify's start); vf_frame_still = without play (script steps) */
void vf_frame(void) { vf_advance(); vf_push_mesh(); vf_sync_tool(); }
void vf_frame_still(void) { vf_push_mesh(); vf_sync_tool(); }
/* the playback bar buttons (ubvs.dll mainwindow.baml, the GlassButton row; formats/simulator.md 3.3) in their order:
   Start (ResetCommand), Previous Operation (P), Step Backward (B), Play (R), Step Forward (S), Next Operation (N), End, Loop.
   ids 1..6 keep the old script numbering (vfbtn:ID): 1 Play/Stop, 2 stop, 3 step back, 4 step forward, 5 End, 6 Start;
   7 Next Operation, 8 Previous Operation, 9 Loop toggle */
const VfBtn VF_BTNS[8] = {
    { 0, "ubvs_ubvsstart16", "Start", 6 }, { 1, "ubvs_ubvsfirst16", "Previous Operation (P)", 8 },
    { 2, "ubvs_ubvsprevious16", "Step Backward (B)", 3 }, { 3, "ubvs_ubvsplay16", "Play (R)", 1 },
    { 4, "ubvs_ubvsnext16", "Step Forward (S)", 4 }, { 5, "ubvs_ubvslast16", "Next Operation (N)", 7 },
    { 6, "ubvs_ubvsend16", "End", 5 }, { 7, "ubvs_ubvsloop16", "Loop", 9 } };
void vf_btn(int id) {
    if (!vf_on) return;
    if (id == 1) { if (vf_run) { vf_run = 0; vf_playing = 0; }           /* ApplyPlayStop: IsRunning -> RequestStop, else Play */
                   else vf_job(VF_RUN_PLAY); }
    else if (id == 2) { vf_run = 0; vf_playing = 0; }
    else if (id == 3) { vf_run = 0; vf_playing = 0; vf_seek(vf_pos - 1); }   /* ApplyPrevStep: moves iterator MoveBack, JumpTo */
    else if (id == 4) { vf_run = 0; vf_job(VF_RUN_STEP); }                    /* ApplyNextStep: player.NextMove (RUN_SINGLE_STEP) */
    else if (id == 5) { vf_run = 0; vf_job(VF_RUN_FASTFORWARD); }             /* ApplyEnd: player.FastForward */
    else if (id == 6) { vf_run = 0; vf_playing = 0; vf_to_start(); vf_dirty = 1; }   /* ApplyReset: ResetThisViewModel (ResetToInitialStock) */
    else if (id == 7) { vf_run = 0; vf_job(VF_RUN_SINGLE_OP); }              /* ApplyNextOperation: RUN_SINGLE_OPERATION */
    else if (id == 8) vf_prev_op();
    else if (id == 9) vf_set.loop = !vf_set.loop;                              /* LoopSimulation */
    vf_dirty = 1;
}
/* the playback keys: Mastercam passes them in McamStartupInfo.KeyBindings (m_stepForward / m_stepBackwards / m_runAndPause /
   m_nextStop / m_previousStop; the button tips name S / B / R / N / P); Home = Reset, Space = End (MainWindow.SetContext
   AddInputBinding(ResetCommand, Key 22 = Home), (EndCommand, Key 18 = Space)); Numpad + / - = speed (Keys 85 / 87) */
void vf_keys(int key) {
    if (!vf_on) return;
    if (key == 'S') vf_btn(4); else if (key == 'B') vf_btn(3); else if (key == 'R') vf_btn(1);
    else if (key == 'N') vf_btn(7); else if (key == 'P') vf_btn(8);
    else if (key == VF_KEY_HOME) vf_btn(6); else if (key == VF_KEY_SPACE) vf_btn(5);
    else if (key == '+') { if (vf_set.speed < VF_SPEED_MAX) vf_set.speed++; }     /* ApplyIncreaseSpeed */
    else if (key == '-') { if (vf_set.speed > VF_SPEED_MIN) vf_set.speed--; }     /* ApplyDecreaseSpeed */
}
void vf_slider_seek(double f) { if (vfnm <= 1) return; if (f < 0) f = 0; if (f > 1) f = 1; vf_run = 0; vf_playing = 0; vf_seek((int)lround(f * (vfnm - 1))); }
/* the position slider (mainwindow.baml: Slider Minimum 1, Maximum OverallToolpathLength, Value SliderValueOneBased,
   IsEnabled CanDragSlider): value V = V moves done (ours: V of our steps) */
void vf_slider_set(int v) { if (!vf_on) return; vf_run = 0; vf_playing = 0; vf_seek(v); }
double vf_slider_pos(void) { return vfnm > 1 ? (double)vf_pos / (vfnm - 1) : 0; }
/* the two status lines under the sliders (ours); returns 1 when the warning count is not 0 (drawn red) */
int vf_status(char *l1, size_t n1, char *l2, size_t n2) {
    const NcMotion *m = &vfm[vf_pos ? vf_pos - 1 : 0];
    const char *opn = m->op_index >= 0 && m->op_index < F.nops ? F.ops[m->op_index].type : "?";
    char tx[64], ty[64], tz[64];
    double w[3]; vf_world(m, m->b, w);
    bp_num(tx, 64, w[0]); bp_num(ty, 64, w[1]); bp_num(tz, 64, w[2]);
    snprintf(l1, n1, "%s   X:%s  Y:%s  Z:%s   motion %d/%d", opn, tx, ty, tz, vf_pos, vfnm);
    int coll = vf_coll_rows(NULL, 0);
    /* no stock / removed volume for any stock (MW-VOL): Mastercam's Simulator shows none (mwverifier slots 243 / 244 have no caller in
       machsim / mcverify / mwverifiergui, nothing in ubvs, the help or the resources: mw_engine.md 10.az / 10.ba). The scripts'
       simdump / stockmodel lines keep vf_removed (ours, diagnostics). */
    snprintf(l2, n2, "%d rapid-collision warning(s)", vf_nwarn());
    if (coll) { size_t k = strlen(l2); snprintf(l2 + k, n2 - k, ", %d collision(s): see the Collision Report", coll); }
    return vf_nwarn() || coll;
}
void vf_dump(void) {
    if (!vf_on) return;
    char a[300], b[300]; vf_status(a, sizeof a, b, sizeof b);
    printf("    verify %d/%d playing %d speed %d | %s | %s\n", vf_pos, vfnm, vf_playing, vf_set.speed, a, b);
    vf_print_warning();
    char t[2000]; vf_notes(t, sizeof t);
    for (char *l = strtok(t, "\n"); l; l = strtok(NULL, "\n")) printf("    verify note: %s\n", l);
    int k = vf_coll_rows(NULL, 0);
    if (k) { VfCollRow *r = malloc(k * sizeof *r); vf_coll_rows(r, k);
        for (int i = 0; i < k && i < 12; i++) { for (char *p = r[i].what; *p; p++) if (*p == '\n') *p = '|'; printf("    verify collision: %s  %s\n", r[i].move, r[i].what); }
        if (k > 12) printf("    verify collisions: %d rows\n", k);
        free(r); }
}
/* script steps (as mcamui run_script): verify, vfseek:N, vfplay; ours: vfbtn:ID, vfslider:F, vfspeed:N (0..20), vfkey:K, vfset:NAME=V,
   vfmoves (the Move List), vfclose */
int cui_vf_script(const char *st, const char *arg) {
#define IS(x) (!strcmp(st, x))
    if (IS("verify")) {                                     /* Verify the selection */
        vf_start(); if (vf_on) vf_frame_still(); else vf_print_warning(); return 1; }
    if (IS("vfseek") && arg) { if (vf_on) { vf_seek(atoi(arg)); printf("    verify at motion %d/%d, %d warning(s)\n", vf_pos, vfnm, vf_nwarn()); vf_frame_still(); } return 1; }
    if (IS("vfplay")) { if (vf_on) vf_job(VF_RUN_PLAY); return 1; }
    if (IS("stockmodel")) { vf_stockmodel_view(); if (vf_on) { vf_frame_still(); printf("    stock model: %s, %d motions, removed %.6f\n", vf_stock_text, vfnm, vf_removed()); } return 1; }   /* ours: View Stock Model of the selected op */
    if (IS("vfstock")) { if (vf_on) { vf_dirty = 1; vf_push_mesh();
        printf("    verify %s; stock %.4f %.4f %.4f .. %.4f %.4f %.4f; removed %.6f; fixture triangles %d", vf_stock_text,
        vf ? vf->xmin : 0, vf ? vf->ymin : 0, vf ? vf->zbot : 0, vf ? vf->xmax : 0, vf ? vf->ymax : 0, vf ? vf->ztop : 0, vf_removed(), vf_fix_count);
        for (int r = 0, f0, ntr; (ntr = scene_verify_translucent(r, &f0, NULL)); r++) { float al = 1; scene_verify_translucent(r, NULL, &al);
            printf("; %d translucent triangles from %d at alpha %.2f", ntr / 3, f0 / 3, al); }
        if (vf_set.initial_stock_vis) printf("; initial stock %d triangles", vf_ism_n / 3);
        if (bp_tool_on && bp_tool_rgba[3] < 1) printf("; tool alpha %.2f", bp_tool_rgba[3]);
        printf("\n"); } return 1; }   /* ours (tests) */
    if (IS("vfwpdump")) { if (!vf_on) { printf("    (no verify)\n"); return 1; }   /* ours (tests): the workpiece sent at the start */
        double lo[3] = { 1e30, 1e30, 1e30 }, hi[3] = { -1e30, -1e30, -1e30 };
        for (int i = 0; i < vfw_n; i++) for (int k = 0; k < 3; k++) { lo[k] = fmin(lo[k], vfw_v[9 * i + k]); hi[k] = fmax(hi[k], vfw_v[9 * i + k]); }
        printf("    verify workpiece: %s, %d triangles at workpiece tolerance %g, %d solid(s) OCCT-meshed (MW-SOLID), %d solid set(s) with the display's facets, %d surface(s) with the display's facets, %d drawn",
               vfw_set ? "set" : "not set", vfw_n > 0 ? vfw_n / 3 : 0, vfo_workpiece_tol(), vfw_occ, vfw_sld, vfw_srf_ours, vf_wp_count);
        if (vfw_n > 0) printf("; %.4f %.4f %.4f .. %.4f %.4f %.4f", lo[0], lo[1], lo[2], hi[0], hi[1], hi[2]);
        printf("\n"); return 1; }
    if (IS("vffixdump")) { vfx_n = -1; vf_fix_build(); double lo[3] = { 1e30, 1e30, 1e30 }, hi[3] = { -1e30, -1e30, -1e30 };   /* ours (tests): the fixtures' mesh */
        for (int i = 0; i < vfx_n; i++) for (int k = 0; k < 3; k++) { lo[k] = fmin(lo[k], vfx_v[9 * i + k]); hi[k] = fmax(hi[k], vfx_v[9 * i + k]); }
        printf("    verify fixtures: %d triangles at workpiece tolerance %g, %d solid(s) OCCT-meshed (MW-SOLID), %d solid(s) and %d surface(s) with the display's facets", vfx_n / 3, vfo_workpiece_tol(), vfx_occ, vfx_sld, vfx_srf_ours);
        if (vfx_n > 0) printf("; %.4f %.4f %.4f .. %.4f %.4f %.4f", lo[0], lo[1], lo[2], hi[0], hi[1], hi[2]);
        printf("\n"); return 1; }
    if (!vf_on) return 0;
    if (IS("vfbtn") && arg) { vf_btn(atoi(arg)); vf_frame_still(); return 1; }
    if (IS("vfslider") && arg) { vf_slider_seek(atof(arg)); vf_frame_still(); return 1; }
    if (IS("vfspeed") && arg) { int v = atoi(arg); vf_set.speed = v < VF_SPEED_MIN ? VF_SPEED_MIN : v > VF_SPEED_MAX ? VF_SPEED_MAX : v; return 1; }
    if (IS("vfwait")) { int guard = 0; while (vf_run && guard++ < 10000000) { if (!vf_job_step(vf_run, &vf_job_steps)) vf_run = 0; }   /* ours (tests): the running job to its stop, unpaced */
                        vf_playing = 0; vf_dirty = 1; printf("    verify job done at motion %d/%d, stop bits %d\n", vf_pos, vfnm, vf_last_stop); vf_frame_still(); return 1; }
    if (IS("vfkey") && arg) { vf_keys(!strcmp(arg, "Home") ? VF_KEY_HOME : !strcmp(arg, "Space") ? VF_KEY_SPACE : arg[0]); vf_frame_still(); return 1; }   /* ours: the playback keys */
    if (IS("vfset") && arg) { if (!vf_set_named(arg)) printf("    (vfset %s: no such setting)\n", arg); vf_frame_still(); return 1; }   /* ours: vfset:NAME=V (the ribbon toggles) */
    if (IS("vfcolors")) { vf_colors_dump(); return 1; }
    if (IS("vfbar")) {                                    /* ours (tests): the position bar's intervals (vf_bar) */
        VfBarSeg g[64]; int v, n = vf_bar(g, 64, &v);
        printf("    verify bar: value %d, %d interval(s)\n", v, n);
        for (int i = 0; i < n; i++) printf("    verify bar interval %d: end %d #%02X%02X%02X light #%02X%02X%02X\n", i, g[i].end, g[i].fg[0], g[i].fg[1], g[i].fg[2], g[i].bg[0], g[i].bg[1], g[i].bg[2]);
        return 1; }
    if (IS("vfmoves")) { char l[VF_MI_N][2][128]; int n = vf_moveinfo(l); for (int i = 0; i < n; i++) printf("    move list %s = %s\n", l[i][0], l[i][1]); return 1; }
    if (IS("vfcoll") && arg) { vf_coll_goto(atoi(arg)); vf_frame_still(); return 1; }   /* ours (tests): vfcoll:ROW - double click a Collision Report row */
    if (IS("vfclose")) { vf_stop(); return 1; }
    if (IS("vfbox")) {                                    /* ours (tests, lathe_regen_test.sh): per operation the box of its cutting motions' end points (not the rapids) in the world as Verify
                                                             cuts them (NcMotion.b through its frame: vf_world) */
        for (int o = 0; o < F.nops; o++) { double lo[3] = { 1e30, 1e30, 1e30 }, hi[3] = { -1e30, -1e30, -1e30 }; int n = 0, fr = -1;
            for (int i = 0; i < vfnm; i++) if (vfm[i].op_index == o && vfm[i].kind != NCM_TOOL && vfm[i].kind != NCM_RAPID) { double w[3]; vf_world(&vfm[i], vfm[i].b, w); n++; fr = vfm[i].frame;
                for (int c = 0; c < 3; c++) { if (w[c] < lo[c]) lo[c] = w[c]; if (w[c] > hi[c]) hi[c] = w[c]; } }
            if (n) printf("    vfbox op [%d] %d motions frame %d x %.4f %.4f y %.4f %.4f z %.4f %.4f\n", o + 1, n, fr, lo[0], hi[0], lo[1], hi[1], lo[2], hi[2]); }
        return 1;
    }
    /* ours (tests): the Compare tool window - vfcmp:show|hide|refresh|sel=N|stl=PATH|tol=V|opt=V|end=ROW,V|start=ROW,V|dump */
    if (IS("vfcmp") && arg) {
        if (!strcmp(arg, "show")) vf_cmp_show(1); else if (!strcmp(arg, "hide")) vf_cmp_show(0);
        else if (!strcmp(arg, "refresh")) vf_cmp_refresh();
        else if (!strncmp(arg, "sel=", 4)) vf_cmp_select(atoi(arg + 4));
        else if (!strncmp(arg, "stl=", 4)) { if (!vf_cmp_add_stl(arg + 4)) printf("    (vfcmp: cannot read %s)\n", arg + 4); }
        else if (!strncmp(arg, "tol=", 4)) vf_cmp_set_stl(atof(arg + 4));
        else if (!strncmp(arg, "opt=", 4)) vf_cmp_options(atof(arg + 4));
        else if (!strncmp(arg, "end=", 4) || !strncmp(arg, "start=", 6)) { const char *q = strchr(arg, '=') + 1; int r = atoi(q); const char *c = strchr(q, ',');
            if (c) vf_cmp_set_value(r, arg[0] == 's', atof(c + 1)); }
        vf_cmp_dump(); vf_frame_still(); return 1;
    }
    return 0;
#undef IS
}
