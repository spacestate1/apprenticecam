/* cui_latheask.c - the questions a lathe toolpath's computation asks (lathe_rapid.h LatheAsk; formats/lathe_nci_records.md 4.10): what they draw, the
 * point pick of "Select New Point" (point_proc_2d with the prompt mclatheres 705) and the answers of a script.
 * The computation runs on the thread that asks (the UI's, or the op dialog's worker while the UI waits): the front end's hook shows the dialog. */
#include <string.h>
#include <ctype.h>
#include <math.h>
#include "platform.h"
#include "core_ui.h"
#include "lathe_rapid.h"

static const LatheAsk *lq;                              /* the open question (its lines are drawn) */
int lq_pick;                                            /* the point pick runs: 1 waiting, 2 picked, 3 given up */
static double lq_pt[2]; static int lc_chg;
static char lq_script[400];                             /* the script's answers not used yet, "ok,cancel,select@X@Y,ignore,quit" */

void lq_overlay(float **v, int *n, int *cap) {
    if (!lq) return;
    float c[3]; mc_rgb(cfg_rapid_color, c);              /* tp_rapid_color (FUN_1801147c0's line and point, SaveGeoAtPt) */
    for (int i = 0; i < lq->nseg; i++) {
        ov_pt(v, n, cap, (V3){ lq->seg[i][0], lq->seg[i][1], 0 }, c[0], c[1], c[2]); ov_pt(v, n, cap, (V3){ lq->seg[i][2], lq->seg[i][3], 0 }, c[0], c[1], c[2]);
    }
    ov_pt(v, n, cap, (V3){ lq->from[0], lq->from[1], 0 }, c[0], c[1], c[2]); ov_pt(v, n, cap, (V3){ lq->to[0], lq->to[1], 0 }, c[0], c[1], c[2]);
}
void lq_pick_click(double wx, double wy, double gz) {
    V3 p = { wx, wy, gz };
    if (lq_pick != 1) return;
    if (!geo_snap(&p, NULL, -1, 0) && !geo_cursor_on_plane(&p)) { snprintf(cam_msg, sizeof cam_msg, "No point: pick a snapped point in this view"); return; }   /* as st_pick_click */
    lq_pt[0] = p.x; lq_pt[1] = p.y; lq_pick = 2; overlay_dirty = 1;
}
void lq_pick_escape(void) { if (lq_pick == 1) lq_pick = 3; overlay_dirty = 1; }

/* the next answer of the script; 0 = none left */
static int script_next(char *w, size_t n) {
    if (!lq_script[0]) return 0;
    char *c = strchr(lq_script, ','); size_t k = c ? (size_t)(c - lq_script) : strlen(lq_script);
    snprintf(w, n, "%.*s", (int)k, lq_script);
    memmove(lq_script, c ? c + 1 : lq_script + k, strlen(c ? c + 1 : lq_script + k) + 1);
    return 1;
}
/* a scripted run: the answer the step latheask: gave, else what Mastercam's testing system answers (lathe_rapid.h); printed */
static int script_answer(LatheAsk *q) {
    char w[80] = ""; int clear = q->kind == LATHE_ASK_CLEARANCE, a = clear ? LATHE_ASK_QUIT : 1; double x, y; const char *as = clear ? "Quit Toolpath" : "OK";
    int told = q->kind == LATHE_ASK_WARNING || q->kind == LATHE_ASK_NOTE, given = !told && script_next(w, sizeof w);
    if (given) {
        if (!clear && !strcmp(w, "cancel")) { a = 0; as = "Cancel"; }
        else if (clear && !strcmp(w, "ignore")) { a = LATHE_ASK_IGNORE; as = "Ignore Warning"; }
        else if (clear && !strcmp(w, "none")) { a = LATHE_ASK_SELECT_NONE; as = "Select New Point, no point"; }
        else if (clear && sscanf(w, "select@%lf@%lf", &x, &y) == 2) { a = LATHE_ASK_SELECT; q->pick[0] = x; q->pick[1] = y; as = "Select New Point"; }
        else if (strcmp(w, clear ? "quit" : "ok")) { printf("    (latheask: \"%s\" does not answer \"%s\")\n", w, q->caption); given = 0; }
    }
    printf("    (dialog \"%s\": %.*s%s) (%.4f %.4f) -> (%.4f %.4f): %s%s", q->caption, (int)strcspn(q->text, "\n"), q->text, strchr(q->text, '\n') ? " .." : "",
           q->from[0], q->from[1], q->to[0], q->to[1], as, given || told ? "" : " (unattended)");
    if (a == LATHE_ASK_SELECT && clear) printf(" (%.4f %.4f)", q->pick[0], q->pick[1]);
    printf("\n");
    return a;
}
int lathe_ask_open(void) { return lq != NULL; }
int cui_lathe_ask(LatheAsk *q) {
    lq = q; overlay_dirty = 1;
    int a = cui_hooks.ask_lathe ? cui_hooks.ask_lathe(q) : script_answer(q);
    lq = NULL; lq_pick = 0; overlay_dirty = 1;
    return a;
}
int cui_lathe_ask_script(LatheAsk *q) { return script_answer(q); }   /* the front end's hook in a script */
/* Select New Point's pick, run by the front end between start and the end of its wait: 1 = picked (q->pick) */
void lq_pick_start(void) { lq_pick = 1; cui_status_text("Select new rapid position"); snprintf(cam_msg, sizeof cam_msg, "Select new rapid position"); }   /* mclatheres 705 */
int lq_pick_end(LatheAsk *q) {
    int ok = lq_pick == 2; lq_pick = 0; cam_msg[0] = 0;
    if (ok) { q->pick[0] = lq_pt[0]; q->pick[1] = lq_pt[1]; }
    return ok;
}
/* steps: latheask:A,B,.. the answers of the questions to come; lqclick:X,Y / lqesc the pick (tests) */
int cui_latheask_script(const char *st, const char *arg) {
    if (!strcmp(st, "latheask")) { snprintf(lq_script, sizeof lq_script, "%s", arg ? arg : ""); return 1; }
    if (!strcmp(st, "clrchanged")) { printf("    clearance pass: %d operation(s) changed\n", lc_chg); return 1; }
    if (!strcmp(st, "latheaskleft")) { printf("    latheask left \"%s\"\n", lq_script); return 1; }
    return 0;
}

/* ---- Backplot's and the post's clearance pass (COpMgrTree::BackplotSelected 0x180352030 -> AdjustLatheClearanceMoves 0x180208b90, lathe_rapid.c lathe_clearance_ops):
   the selected, posted lathe ops' approach / retract rapids made again, in the ops' own toolpaths - the stored NCI too, so the next save has them, as
   Mastercam's. The ops' dirty state stays */
static char lc_why[400];
static CamOp *lc_camop(int i) { for (int k = 0; k < ncamops; k++) if (camops[k]->op_index == i) return camops[k]; return NULL; }
static int lc_get(LatheClrIo *io, int i, LfinMove **m, int *nm, char *err, size_t errn) {
    (void)io; const CamOp *c = lc_camop(i); if (!c) return 0;
    if (c->nm < 1) { snprintf(err, errn, "no toolpath"); return -1; }
    if (c->lthr) { snprintf(err, errn, "a Thread computed here (its cycle records are not among the moves) is NOT PORTED"); return -1; }
    LfinMove *o = calloc((size_t)c->nm + 1, sizeof *o);
    for (int k = 0; k < c->nm; k++) { const Move *s = &c->m[k]; LfinMove *d = &o[k]; d->rapid = s->rapid; d->x = s->p.x; d->y = s->p.y; d->feed = s->feed; d->ctf = s->ctf; d->arc = s->arc != 0; d->cx = s->cx; d->cy = s->cy; d->cw = s->cw; }
    *m = o; *nm = c->nm;
    return 1;
}
static void lc_put(LatheClrIo *io, int i, const LfinMove *m, int nm, uint8_t *ns, size_t nsn) {
    McamFile *g = io->ctx; CamOp *c = lc_camop(i);
    if (!c) { if (!ns) return; mcam_op_set_nci(&F, i, ns, nsn); F.ops[i].nci_regen = 1; g->ops[i].nci = F.ops[i].nci; g->ops[i].nci_n = F.ops[i].nci_n; lc_chg++; return; }
    int same = nm == c->nm;
    for (int k = 0; k < nm && same; k++) same = m[k].src == k + 1 && m[k].ctf == c->m[k].ctf;
    if (!same) {
        Move *o = calloc((size_t)nm + 1, sizeof *o);
        for (int k = 0; k < nm; k++) { if (m[k].src) o[k] = c->m[m[k].src - 1]; else { o[k].rapid = 1; o[k].p.x = m[k].x; o[k].p.y = m[k].y; } o[k].ctf = m[k].ctf; }
        free(c->m); c->m = o; c->nm = nm; lc_chg++;
    }
    Op *t[2] = { &g->ops[i], &F.ops[i] }; for (int k = 0; k < 2; k++) if (t[k]->lf_raw) { t[k]->lf_nm = nm; cam_lathe_end(c, t[k]->lf_end); }
}
static void lc_failed(LatheClrIo *io, int i, const char *why) {
    (void)io; if (!lc_why[0]) snprintf(lc_why, sizeof lc_why, "operation %d: its clearance rapids were left as they are: %s", i + 1, why);
    if (getenv("MCAMUI_SCRIPT")) printf("    clearance pass: operation %d left as it is: %s\n", i + 1, why);
}
/* the pass with the selection SEL_ (per F.ops; G = cam_lathe_part_now) */
static void lc_run(McamFile *g, const unsigned char *sel_) {
    unsigned char dirty[1024] = { 0 }; int lathe = 0;
    for (int i = 0; i < g->nops && i < 1024; i++) { int c = g->ops[i].opcode; if (!sel_[i]) continue; dirty[i] = op_dirty(i) != 0; lathe |= (unsigned)(c - 0x3c) < 0xd || (unsigned)(c - 0xc9) < 0x24; }   /* op_is_lathe 0x1800c6060 */
    if (!lathe) return;
    LatheClrIo io = { g, lc_get, lc_put, lc_failed };
    lathe_clearance_ops(g, sel_, dirty, &io);
}
static McamFile *lc_begin(const char *only, unsigned char sel_[1024]) {
    int any = 0; memset(sel_, 0, 1024); lc_why[0] = 0; lc_chg = 0;
    if (F.nops > 1024) return NULL;
    for (int i = 0; i < F.nops; i++) if ((!only || only[i]) && !cui_otx_post_off(i)) { sel_[i] = 1; any |= F.ops[i].raw || F.ops[i].lf_raw; }
    return any ? cam_lathe_part_now(&F) : NULL;
}
static void lc_finish(McamFile *g) {
    if (lc_chg) { camops_detach(); camops_attach(); doc_dirty = 1; scene_reupload(); }
    if (lc_why[0]) snprintf(cam_msg, sizeof cam_msg, "%s", lc_why);   /* ours: Mastercam's pass stops there with an assert */
    cam_lathe_part_free(g);
}
void lathe_clearance_backplot(const char *only) {
    unsigned char sel_[1024]; McamFile *g = lc_begin(only, sel_); if (!g) return;
    lc_run(g, sel_); lc_finish(g);
}
/* The same before a post. mcmill CBatch::PostSelectedOperations FUN_180023fa0 goes through the NC file names (op +0x170, case ignored) of the ops to post:
   OMunselectOpIds(all), OMselectOpIds(the ops of this file), the question for the NC file, then CBatch::PostSelOps FUN_180023500, which begins with
   AdjustLatheClearanceMoves (before the posts are run): one pass per NC file, with that file's ops as the selection. ONLY: the ops to post (NULL = all) */
void lathe_clearance_post(const unsigned char *only) {
    unsigned char sel_[1024], one[1024], done[1024] = { 0 }; McamFile *g = lc_begin((const char *)only, sel_); if (!g) return;
    #define LC_NC(i) (g->ops[i].raw && g->ops[i].raw_n > 0x1d8 + 0x104 ? (const char *)g->ops[i].raw + 0x1d8 : "")
    for (int i = 0; i < g->nops; i++) {
        if (!sel_[i] || done[i]) continue;
        for (int k = 0; k < g->nops; k++) { one[k] = sel_[k] && !done[k] && !strncasecmp(LC_NC(i), LC_NC(k), 0x104); }
        for (int k = 0; k < g->nops; k++) done[k] |= one[k];
        lc_run(g, one);
    }
    #undef LC_NC
    lc_finish(g);
}

/* ---- the project file (ours): what the pass left. A part save writes both kinds (mcam_saveops.c); a project holds neither a stored op's section nor the
   moves of an op computed here, which are computed again on open - without the pass.
     LATHENCI <id> <n>, NH <hex> ..       a stored lathe op's section
     LATHERAP C<k> <core> x y x y <a> <b>, LR x y feed flags ..  our op written as the k-th: CORE = the moves from its first cut to its last, the points of
                                          these two; the A rapids before and the B after them. Put on the recomputed moves when the core is the same */
static int lc_is_lathe(int c) { return ((unsigned)(c - 0x3c) < 0xd || (unsigned)(c - 0xc9) < 0x24) && !lmisc_is_stored(c); }
static int lc_core(const CamOp *c, int *a, int *b) {
    int i = 0, j = c->nm - 1; while (i < c->nm && c->m[i].rapid && !c->m[i].arc) i++;
    while (j > i && c->m[j].rapid && !c->m[j].arc) j--;
    *a = i; *b = j; return i < c->nm;
}
void lathe_moves_write(FILE *f) {
    for (int i = 0; i < F.nops; i++) {
        const Op *o = &F.ops[i]; if (!o->nci_regen || !o->nci || !o->raw || o->made || !lc_is_lathe(o->opcode) || lc_camop(i)) continue;
        fprintf(f, "LATHENCI %d %zu\n", o->id, o->nci_n);
        for (size_t p = 0; p < o->nci_n; p += 400) { fputs("NH ", f); for (size_t k = p; k < o->nci_n && k < p + 400; k++) fprintf(f, "%02x", o->nci[k]); fputc('\n', f); }
    }
    for (int j = 0; j < ncamops; j++) {
        const CamOp *c = camops[j]; int a, b; if (!c->lrec_n || c->dirty || c->lthr || !c->nm || !lc_core(c, &a, &b)) continue;
        fprintf(f, "LATHERAP C%d %d %.17g %.17g %.17g %.17g %d %d\n", j, b - a + 1, c->m[a].p.x, c->m[a].p.y, c->m[b].p.x, c->m[b].p.y, a, c->nm - 1 - b);
        for (int k = 0; k < c->nm; k++) if (k < a || k > b) fprintf(f, "LR %.17g %.17g %.17g %d\n", c->m[k].p.x, c->m[k].p.y, c->m[k].feed, c->m[k].ctf);
    }
}
void lathe_moves_read(const char *proj, CamOp *(*camop_of_k)(int k, void *ctx), void *ctx) {
    FILE *g = fopen(proj, "r"); if (!g) return;
    char *ln = NULL; size_t lcap = 0; int chg = 0;
    while (read_line(g, &ln, &lcap)) {
        int id, n; size_t sn;
        if (sscanf(ln, "LATHENCI %d %zu", &id, &sn) == 2 && sn > 0 && sn < (size_t)1 << 28) {
            uint8_t *s = malloc(sn); size_t at = 0; long pos = ftell(g);
            while (s && read_line(g, &ln, &lcap)) {
                if (strncmp(ln, "NH ", 3)) { fseek(g, pos, SEEK_SET); break; }
                for (const char *h = ln + 3; at < sn && isxdigit((unsigned char)h[0]) && isxdigit((unsigned char)h[1]); h += 2) { unsigned v; sscanf(h, "%2x", &v); s[at++] = (uint8_t)v; }
                pos = ftell(g);
            }
            int i = -1; for (int q = 0; q < F.nops; q++) if (F.ops[q].id == id && !F.ops[q].made && F.ops[q].raw && !lc_camop(q) && lc_is_lathe(F.ops[q].opcode)) i = q;
            if (s && i >= 0 && at == sn) { mcam_op_set_nci(&F, i, s, sn); F.ops[i].nci_regen = 1; chg = 1; } else free(s);
            continue;
        }
        double q[4]; int k, na, nb, a, b;
        if (sscanf(ln, "LATHERAP C%d %d %lf %lf %lf %lf %d %d", &k, &n, &q[0], &q[1], &q[2], &q[3], &na, &nb) != 8 || na < 0 || nb < 0 || na + nb > 10000) continue;
        Move *e = calloc((size_t)(na + nb) + 1, sizeof *e); int got = 0;
        while (got < na + nb && read_line(g, &ln, &lcap) && sscanf(ln, "LR %lf %lf %lf %d", &e[got].p.x, &e[got].p.y, &e[got].feed, &e[got].ctf) == 4) { e[got].rapid = 1; got++; }
        CamOp *c = camop_of_k(k, ctx);
        if (got == na + nb && c && c->lrec_n && !c->dirty && !c->lthr && c->nm && lc_core(c, &a, &b) && b - a + 1 == n && hypot(c->m[a].p.x - q[0], c->m[a].p.y - q[1]) < 1e-9 && hypot(c->m[b].p.x - q[2], c->m[b].p.y - q[3]) < 1e-9) {
            Move *o = calloc((size_t)(na + n + nb) + 1, sizeof *o);
            memcpy(o, e, sizeof *o * (size_t)na); memcpy(o + na, c->m + a, sizeof *o * (size_t)n); memcpy(o + na + n, e + na, sizeof *o * (size_t)nb);
            free(c->m); c->m = o; c->nm = na + n + nb; chg = 1;
            if (c->op_index >= 0 && F.ops[c->op_index].lf_raw) { F.ops[c->op_index].lf_nm = c->nm; cam_lathe_end(c, F.ops[c->op_index].lf_end); }
        }
        free(e);
    }
    free(ln); fclose(g);
    if (chg) { camops_detach(); camops_attach(); }
}
int lathe_clearance_changed(void) { return lc_chg; }
