/* mp_cli - ours: command line driver for the MP post engine.
 *   mp_cli PART.mcx-9|PART.mcam|FILE.nci POST.pst OUT.nc [--ops N,..] [--nci-out F] [--metric 0|1] [--product N]
 *          [--date YYYY-MM-DD] [--time HH:MM[:SS]] [--part PART] [--trace] [--call BLOCK[,BLOCK..]] [--set var=value ...]
 *          [--eol crlf|lf]   (the standard end of block: crlf = mcpost's "\r\n" (default), lf = "\n" as the app posts, MpEnv.eol)
 *          [--cd-blob FILE]  (oracle input: the part's machine / control / group records and the rd_md$ / rd_cd$ / rd_tlpathgrp$ lists
 *                             for tools/peloader --mcpost --cd FILE; written after the part's NCI, then the post runs as usual)
 * --metric: default for a part file = the part's IsMetric() (as the app), for an .nci 0 (inch).
 * For a part file the ASCII NCI is produced first with nci_ascii (mp_nci_write_part) when that module is linked
 * (build flag -DMP_HAVE_NCI_ASCII); otherwise only .nci input is accepted. --call runs the named postblocks with
 * mp_block_call instead of an NCI file (engine test). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <time.h>
#include <strings.h>
#include "probe_posttool.h"
#include "mp_int.h"
#ifdef MP_HAVE_NCI_ASCII
#include "nci_ascii.h"
#include "mcam_load.h"
#include "mp_prm.h"
/* --cd-blob: "MPCD1\n", then sections: 4-char tag, u32 length, bytes. MACH / CTRL / GRUP the records (mp_prm_raw), P000..P011 the
   control pages, LMD0 / LCD0 / LGRP the lists (mp_prm_list) as lines "K<TAB>code<TAB>text\n", one LCMP per machine component (mp_prm_list_comp), per operation LOPR (mp_prm_list_op) + OPRC its record */
static void blob_sec(FILE *f, const char *tag, const void *p, unsigned n) { fwrite(tag, 1, 4, f); fwrite(&n, 4, 1, f); if (n) fwrite(p, 1, n, f); }
typedef struct { char *b; size_t n, c; } Txt;
static void blob_line(void *ctx, int kind, int code, const char *s)
{
    Txt *t = ctx; char tmp[64]; int k = snprintf(tmp, sizeof tmp, "%c\t%d\t", kind, code); size_t m = strlen(s);
    while (t->n + (size_t)k + m + 2 > t->c) { t->c = t->c ? 2 * t->c : 4096; t->b = realloc(t->b, t->c); }
    memcpy(t->b + t->n, tmp, (size_t)k); t->n += (size_t)k;
    for (size_t i = 0; i < m; i++) t->b[t->n++] = s[i] == '\n' ? ' ' : s[i];
    t->b[t->n++] = '\n';
}
static void blob_comb(void *ctx, int id, const int *part, int np, const int *tool, int nt)
{
    int b[2 + 2 * 128 + 1], k = 0; b[k++] = id; b[k++] = np; for (int i = 0; i < np && i < 128; i++) b[k++] = part[i];
    b[k++] = nt; for (int i = 0; i < nt && i < 128; i++) b[k++] = tool[i];
    blob_sec(ctx, "ACMB", b, (unsigned)(k * 4));
}
static void blob_comp(void *ctx, int id, const unsigned char *rec, unsigned n)
{
    unsigned char *b = malloc(n + 4); memcpy(b, &id, 4); memcpy(b + 4, rec, n); blob_sec(ctx, "MCRC", b, n + 4); free(b);
}
static int write_cd_blob(const McamFile *mf, const char *path)
{
    FILE *f = fopen(path, "wb"); if (!f) { perror(path); return 0; }
    fwrite("MPCD1\n", 1, 6, f);
    const unsigned char *p; unsigned n;
    if (mp_prm_raw(mf, -1, &p, &n)) blob_sec(f, "MACH", p, n);
    if (mp_prm_raw(mf, -2, &p, &n)) blob_sec(f, "CTRL", p, n);
    if (mp_prm_raw(mf, -3, &p, &n)) blob_sec(f, "GRUP", p, n);
    for (int i = 0; i < 12; i++) if (mp_prm_raw(mf, i, &p, &n)) { char t[8]; snprintf(t, sizeof t, "P%03d", i); blob_sec(f, t, p, n); }
    static const char *const lt[3] = { "LMD0", "LCD0", "LGRP" };
    for (int w = 0; w < 3; w++) { Txt t = { 0 }; if (mp_prm_list(mf, w, blob_line, &t)) blob_sec(f, lt[w], t.b, (unsigned)t.n); free(t.b); }
    for (int i = 0;; i++) { Txt t = { 0 }; int ok = mp_prm_list_comp(mf, i, blob_line, &t); if (ok) blob_sec(f, "LCMP", t.b, (unsigned)t.n); free(t.b); if (!ok) break; }
    for (int i = 0;; i++) { Txt t = { 0 }; int ok = mp_prm_list_ac(mf, i, blob_line, &t); if (ok == 1) blob_sec(f, "LACB", t.b, (unsigned)t.n); free(t.b); if (!ok) break; }
    mp_prm_md_objects(mf, blob_comb, blob_comp, f);   /* MCRC id + record per component, ACMB id np part.. nt tool.. per combination */
    for (int i = 0; i < mf->nops; i++) {   /* the operations: LOPR = the list, OPRC = the OP_ID record */
        Txt t = { 0 }; if (mp_prm_list_op(mf, i, blob_line, &t)) { blob_sec(f, "LOPR", t.b, (unsigned)t.n); blob_sec(f, "OPRC", mf->ops[i].raw, mf->ops[i].raw_n); } free(t.b);
    }
    fclose(f); return 1;
}
#endif

static int ends_with(const char *s, const char *e) { size_t a = strlen(s), b = strlen(e); return a >= b && !strcasecmp(s + a - b, e); }

int main(int argc, char **argv)
{
    /* --posttool strip|join|check NC RENMF [CATALOGUE]: the Probing Post Tool's non-engine parts (probe_posttool.h); prints its log */
    if (argc > 4 && !strcmp(argv[1], "--posttool")) {
        PptLog l = { 0 }; const char *cat = argc > 5 ? argv[5] : "";
        int r = !strcmp(argv[2], "strip") ? ppt_strip_nc(argv[3], argv[4], &l) : !strcmp(argv[2], "join") ? ppt_join(argv[3], argv[4], cat, NULL, &l)
                : ppt_process(argv[3], argv[4], cat, &l);
        char *t = ppt_log_text(&l); printf("probe info %d, result %d, %d error(s), %d warning(s)\n%s", ppt_check_probe_info(argv[3]), r, ppt_log_count(&l, 1), ppt_log_count(&l, 2), t);
        free(t); ppt_log_reset(&l); return r ? 0 : 1;
    }
    const char *in = NULL, *pst = NULL, *out = NULL, *ops = NULL, *nci_out = NULL, *calls = NULL;
    const char *sets[64]; int nsets = 0, trace = 0, probe1 = 0, force = 0; const char *partopt = NULL, *cdblob = NULL; int group = 0;
    MpEnv env; memset(&env, 0, sizeof env); env.post_mode = 1;   /* pst_mode$: the harness's (mp.h) */
    time_t now = time(NULL); struct tm *lt = localtime(&now);
    env.day = lt->tm_mday; env.mon = lt->tm_mon + 1; env.year = lt->tm_year + 1900; env.hour = lt->tm_hour; env.min = lt->tm_min; env.sec = lt->tm_sec;
    env.metric = -1; env.product = -1;
    for (int i = 1; i < argc; i++) {
        const char *a = argv[i];
        if (!strcmp(a, "--ops") && i + 1 < argc) ops = argv[++i];
        else if (!strcmp(a, "--nci-out") && i + 1 < argc) nci_out = argv[++i];
        else if (!strcmp(a, "--metric") && i + 1 < argc) env.metric = atoi(argv[++i]);
        else if (!strcmp(a, "--post-mode") && i + 1 < argc) env.post_mode = atoi(argv[++i]);
        else if (!strcmp(a, "--product") && i + 1 < argc) env.product = atoi(argv[++i]);
        else if (!strcmp(a, "--date") && i + 1 < argc) sscanf(argv[++i], "%d-%d-%d", &env.year, &env.mon, &env.day);
        else if (!strcmp(a, "--time") && i + 1 < argc) { env.sec = 0; sscanf(argv[++i], "%d:%d:%d", &env.hour, &env.min, &env.sec); }
        else if (!strcmp(a, "--trace")) trace = 1;
        else if (!strcmp(a, "--probe-stage1")) probe1 = 1;   /* TEST-ONLY (formats/probe_post1.md, PRB-8) */
        else if (!strcmp(a, "--force")) force = 1;           /* TEST-ONLY: run the post on an NCI the app refuses (MpNciStats.refused) */
        else if (!strcmp(a, "--eol") && i + 1 < argc) {
            const char *e = argv[++i];
            if (!strcmp(e, "lf")) env.eol = "\n"; else if (!strcmp(e, "crlf")) env.eol = NULL;
            else { fprintf(stderr, "mp_cli: --eol crlf|lf\n"); return 2; }
        }
        else if (!strcmp(a, "--part") && i + 1 < argc) partopt = argv[++i];
        else if (!strcmp(a, "--cd-blob") && i + 1 < argc) cdblob = argv[++i];
        else if (!strcmp(a, "--group") && i + 1 < argc) group = atoi(argv[++i]);
        else if (!strcmp(a, "--call") && i + 1 < argc) calls = argv[++i];
        else if (!strcmp(a, "--set") && i + 1 < argc && nsets < 64) sets[nsets++] = argv[++i];
        else if (!in) in = a; else if (!pst) pst = a; else if (!out) out = a;
        else { fprintf(stderr, "mp_cli: unexpected argument %s\n", a); return 2; }
    }
    if (calls && in && !out) { out = pst; pst = in; in = NULL; }
    if (!pst || !out || (!in && !calls)) {
        fprintf(stderr, "usage: mp_cli PART.mcx-9|PART.mcam|FILE.nci POST.pst OUT.nc [--ops N,..] [--nci-out F] [--metric 0|1]\n"
                        "              [--product 0..3] [--date Y-M-D] [--time H:M[:S]] [--trace] [--set var=val] [--eol crlf|lf] [--force]\n"
                        "              [--probe-stage1]   (TEST-ONLY: write + post probe ops, formats/probe_post1.md)\n"
                        "       mp_cli POST.pst OUT.nc --call BLOCK[,BLOCK...]   (engine test)\n");
        return 2;
    }
    char err[512] = "";
    MpPost *p = mp_post_load(pst, err, sizeof err);
    if (!p) { fprintf(stderr, "mp_cli: %s\n", err); return 1; }
    for (int i = 0; i < mp_post_nwarnings(p); i++) fprintf(stderr, "pst: %s\n", mp_post_warning(p, i));
    /* product from the post folder / name when not given (ours) */
    if (env.product < 0) {
        env.product = 0;
        /* lathe: the post's name or a folder named "lathe" (shared lathe/Posts) - not any path holding the word */
        const char *bn = strrchr(pst, '/'); bn = bn ? bn + 1 : pst;
        char dn[600]; snprintf(dn, sizeof dn, "/%s", pst);
        for (char *c = dn; *c; c++) *c = (char)tolower((unsigned char)*c);
        int lathe = strcasestr(bn, "lathe") || strcasestr(bn, "MPLFAN") || strstr(dn, "/lathe/");
        if (strcasestr(pst, "router")) env.product = 1;
        else if (lathe) env.product = 2;
        else if (strcasestr(pst, "wire") || strcasestr(pst, "MPWFANUC")) env.product = 3;
    }
    int metric_given = env.metric >= 0;
    if (env.metric < 0) env.metric = 0;

    FILE *nci = NULL; char tmpnci[600] = "";
    if (in && (ends_with(in, ".mcx-9") || ends_with(in, ".mcam") || ends_with(in, ".mcx"))) {
#ifdef MP_HAVE_NCI_ASCII
        static McamFile mf;
        /* --group GID: that machine group made the active one (its machine / control / stock records: CBatch::PostSelectedOperations makes each
           group active in turn, user decision POST-MG1) and only its ops; a part with ops in several groups needs it */
        mcam_load_active_grp = group > 0 ? group : 0;
        int okl = mcam_load(&mf, in);
        mcam_load_active_grp = 0;
        if (!okl) { fprintf(stderr, "mp_cli: cannot load %s\n", in); return 1; }
        if (group > 0 && mf.stock_grp != group) { fprintf(stderr, "mp_cli: %s has no machine group %d\n", in, group); return 1; }
        /* --ops: 1-based Operations Manager positions (as nci_dump); default every operation */
        int *opl = malloc(sizeof(int) * (size_t)(mf.nops + 1)), nop = 0;
        if (ops) { for (const char *c = ops; *c;) { int k = atoi(c); if (k >= 1 && k <= mf.nops) opl[nop++] = k - 1; c = strchr(c, ','); if (!c) break; c++; } }
        else for (int i = 0; i < mf.nops; i++) opl[nop++] = i;
        {
            int g0 = 0, several = 0, k = 0; char ids[200] = "";
            for (int i = 0; i < nop; i++) {
                int g = mp_nci_op_machine_group(&mf, opl[i]);
                if (group > 0) { if (g == group) opl[k++] = opl[i]; continue; }
                if (g > 0 && !strstr(ids, "x")) { char t[24]; snprintf(t, sizeof t, " %d ", g); if (!strstr(ids, t) && strlen(ids) + strlen(t) < sizeof ids) strcat(ids, t); }
                if (g > 0 && g0 && g != g0) several = 1;
                if (g > 0 && !g0) g0 = g;
            }
            if (group > 0) nop = k;
            if (several) { fprintf(stderr, "mp_cli: the operations are in several machine groups (ids%s): each is posted with its group active - give --group ID\n", ids); return 4; }
            if (group > 0 && !nop) { fprintf(stderr, "mp_cli: machine group %d has no operations\n", group); return 1; }
        }
        if (!nci_out) { snprintf(tmpnci, sizeof tmpnci, "%s.nci", out); nci_out = tmpnci; }
        FILE *f = fopen(nci_out, "w");
        if (!f) { perror(nci_out); return 1; }
        char e2[512] = "";
        MpNciEnv ne; mp_nci_env_default(&ne, &mf); ne.probe_stage1 = probe1; ne.tap_pitch_read = mp_nci_post_reads_tap_pitch(pst);
        MpNciStats st;
        if (!mp_nci_write_part_env(&mf, &ne, opl, nop, f, &st, stderr, e2, sizeof e2)) { fprintf(stderr, "mp_cli: NCI: %s\n", e2); return 1; }
        fclose(f);
        if (st.refused && !force) { fprintf(stderr, "mp_cli: not posted: %s\n", st.refuse_msg); return 1; }   /* as the app (mp_post.c) */
        env.part_path = in;
        env.prm_ctx = &mf;   /* mp_prm (MD/CD/op parameters) */
        if (cdblob && !write_cd_blob(&mf, cdblob)) return 1;
        if (!metric_given) {   /* as the app: MpEnv.metric = IsMetric() of the part (core_ui post_ops_mp tp_metric = mcam_is_metric) */
            int m = mcam_is_metric(&mf); env.metric = m == 1;
            fprintf(stderr, "mp_cli: metric %d (the part's IsMetric)\n", env.metric);
        }
        nci = fopen(nci_out, "r");
#else
        fprintf(stderr, "mp_cli: part input needs nci_ascii (not linked); give an .nci file\n"); return 1;
#endif
    } else if (in) {
#ifdef MP_HAVE_NCI_ASCII
        if (partopt) {   /* --part: MD / CD / op parameters from a part while the NCI comes from a file (ours) */
            static McamFile pf;
            mcam_load_active_grp = group > 0 ? group : 0;   /* --group: that machine group active (as for a part input) */
            int okp = mcam_load(&pf, partopt);
            mcam_load_active_grp = 0;
            if (!okp) { fprintf(stderr, "mp_cli: cannot load %s\n", partopt); return 1; }
            env.prm_ctx = &pf; env.part_path = partopt;
            if (cdblob && !write_cd_blob(&pf, cdblob)) return 1;
        }
#endif
        nci = fopen(in, "r");
        if (!nci) { perror(in); return 1; }
    }
#ifdef MP_HAVE_NCI_ASCII
    else if (partopt) {   /* --call mode with --part: rd_cd$ / rd_md$ / rd_params$ read the part (ours) */
        static McamFile pf2;
        if (!mcam_load(&pf2, partopt)) { fprintf(stderr, "mp_cli: cannot load %s\n", partopt); return 1; }
        env.prm_ctx = &pf2; env.part_path = partopt;
    }
#endif
    FILE *o = fopen(out, "w+b");   /* update mode: a post may read its NC file back (mp_out.c nc_text, rbuf of the NC file) */
    if (!o) { perror(out); return 1; }
    env.nc_path = out; env.pst_path = pst; env.nci_path = in;
    MpRun *r = mp_run_new(p, &env, o, err, sizeof err);
    if (!r) { fprintf(stderr, "mp_cli: %s\n", err); return 1; }
    r->opt_trace = trace;
    for (int i = 0; i < nsets; i++) {
        char nm[256]; const char *eq = strchr(sets[i], '=');
        if (!eq) continue;
        snprintf(nm, sizeof nm, "%.*s", (int)(eq - sets[i]), sets[i]);
        int vi = mp_var_find(r, nm);
        if (vi >= 0) { r->vars[vi].v[0] = atof(eq + 1); continue; }
        int si = mp_str_find(r, nm);
        if (si >= 0) mp_str_set(r, si, eq + 1); else fprintf(stderr, "mp_cli: --set: unknown %s\n", nm);
    }
    int ok = 1;
    if (calls) {
        char buf[1024]; snprintf(buf, sizeof buf, "%s", calls);
        for (char *t = strtok(buf, ","); t; t = strtok(NULL, ",")) {
            int b = mp_block_find(r, t);
            if (b < 0) { fprintf(stderr, "mp_cli: no postblock %s\n", t); ok = 0; continue; }
            if (!mp_block_call(r, b)) { ok = 0; break; }
        }
    } else {
#ifdef MP_HAVE_NCILOOP
        ok = mp_run_nci(r, nci);
#else
        fprintf(stderr, "mp_cli: NCI loop not linked\n"); ok = 0;
#endif
    }
    if (r->linelen) mp_out_eob(r, 0);   /* ours: flush a pending line */
    fclose(o);
    if (nci) fclose(nci);
    if (mp_run_error(r)) fprintf(stderr, "mp_cli: %d run message(s); last: %s\n", r->nerrors, mp_run_error(r));
    int refused = r->refused;
    if (refused) fprintf(stderr, "mp_cli: REFUSED - %s is NOT DECODED: the program must not be used\n", r->refuse_msg);
    else if (r->warn_msg[0]) fprintf(stderr, "mp_cli: WARNING - %s\n", r->warn_msg);
    mp_run_free(r);
    return ok ? (refused ? 3 : 0) : 1;
}
