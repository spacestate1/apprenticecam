/* cui_manual.c - Manual Entry (Toolpaths > 2D gallery > Manual Entry / the manager menu; mcmill manual_entry_toolpath_dialog 0x1801a2190 ->
 * manual_entry_assoc 0x18019b450, decomp/mcmill_all.c l.285044): init_operation(0x11), edit_operation's CManEntry dialog (template 716),
 * bnci_section; a Cancel / a failed generation asks keepOp() and No deletes the op. The generation: cam2d.c gen_manual; formats/ops_2d_misc.md 1.
 * Script: meset:text=.. ('|' = a new line) / src=0|1 / only=0|1 / code=0|1, mefile:PATH, meok, mecancel, medump. */
#include "core_ui.h"
#include "cam_fileop.h"
#include "paths.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>

int show_manual;
ManualDlg manual_d;
static CamParams mp_p;                                   /* the op's parameters (its record = cam_manual_record of them) */
static int mp_op = -1;                                   /* the F.ops index edited, -1 a new op */
static uint8_t *mp_rec; static uint32_t mp_n;            /* the record as the dialog opened (CManEntry +0x1550) */

static int16_t r16_(int o) { int16_t v; memcpy(&v, mp_rec + o, 2); return v; }
static int file_stat(const char *f, struct stat *st) { char h[1200]; return f[0] && stat(host_path(f, h, sizeof h), st) == 0; }

/* CManEntry's OnInitDialog FUN_180199f10 (l.284171): radios from op +0x14b0 / +0x14b2 != 0, +0x14b8 != 0x3ed; the text edit is empty with a file */
static int man_load(void) {
    free(mp_rec); mp_rec = cam_manual_record(&F, &mp_p, &mp_n);
    if (!mp_rec) { cui_message("2D Toolpaths", "No Manual Entry operation in the defaults library."); return 0; }
    memset(&manual_d, 0, sizeof manual_d);
    manual_d.src = r16_(0x1518) != 0; manual_d.only = r16_(0x151a) != 0; manual_d.code = r16_(0x1520) != 0x3ed;
    if (!manual_d.src) { size_t k = 0; for (int i = 0; i < 0x2ef && mp_rec[0x1228 + i]; i++) if (mp_rec[0x1228 + i] != '\r') manual_d.text[k++] = (char)mp_rec[0x1228 + i]; }
    memcpy(manual_d.file, mp_rec + 0xa21, 0x104);
    show_manual = 1; cam_msg[0] = 0;
    return 1;
}
void manual_open_new(void) {
    if (!loaded) return;
    mg_first_op();                                       /* InitOperation's SetDefaultOperationGroup (cui_ops.c open_params) */
    cam_defaults_base(&mp_p, CAM_MANUAL, &F); mp_p.tool_num = 0; mp_op = -1;
    int s = cui_prev_op_of(0x11);                        /* list_op_get_prev (config 17028; cui_ops.c prev_op_copy DT-1) */
    if (s >= 0) { const CamOp *o = camops[s]->edit ? camops[s]->edit : camops[s]; mp_p = o->p; if (o->p.file_op_id > 0) mp_p.src_op_id = o->p.file_op_id; }
    else if (s < -1) { const CamOp *ed = op_dirty_edit(-2 - s); if (ed) mp_p = ed->p; mp_p.src_op_id = F.ops[-2 - s].id; }
    mp_p.type = CAM_MANUAL; mp_p.file_op_id = 0; mp_p.op_seq = 0; mp_p.mg_tp = 0;
    /* TMUI-6: manual_entry_assoc -> init_operation(0x11) (decomp/mcmill_all.c l.285099) -> InitOperation's init_operation_nci_path: the NC name and
       the "Enter new NC name" prompt by the rules (cui_ncname.c), after step 1's copy of the previous op */
    ncn_begin(CAM_MANUAL); ncn_apply(&mp_p);
    planes_set_active(&mp_p);
    man_load();
}
void manual_open_op(int i) {
    int k = -1; for (int j = 0; j < ncamops; j++) if (camops[j]->op_index == i) k = j;
    const CamOp *ed = op_dirty_edit(i);
    if (ed) mp_p = ed->p;
    else if (k >= 0) mp_p = camops[k]->p;
    else { CamOp t; char e[200]; if (!cam_op_from_file(&F, i, &t, e, sizeof e)) { cui_message("2D Toolpaths", "%s", e); return; } mp_p = t.p; }
    mp_op = i;
    man_load();
}
int manual_set_text(const char *s) {
    size_t n = 0; for (const char *q = s; *q; q++) n += *q == '\n' ? 2 : *q != '\r';   /* the edit holds CR LF */
    if (n > 0x2ed) return 0;
    char *d = manual_d.text; for (const char *q = s; *q; q++) if (*q != '\r') *d++ = *q;
    *d = 0;
    return 1;
}
/* Select... (1270, FUN_18019a5f0 l.284393): the file named is taken when it exists (FUN_180199610's message otherwise, unless read only when posting) */
void manual_set_file(const char *path) {
    struct stat st;
    if (strlen(path) > 0x103) { cui_message("", "%s", "The file name is too long."); return; }   /* ours: _mbsnbcpy_s 0x104 */
    if (!manual_d.only && !file_stat(path, &st)) { cui_message("", "%s\n\n%s", path, "INVALID PATH - FILE DOES NOT EXIST!"); return; }
    snprintf(manual_d.file, sizeof manual_d.file, "%s", path);
    if (!file_stat(path, &st)) manual_d.file[0] = 0;    /* FUN_18019a750 l.284503: a file that is not there -> the name cleared */
}
void manual_status(char *out, size_t n) {               /* FUN_18019a750: the name, the size + mcmillres 2632, ctime */
    struct stat st;
    if (!file_stat(manual_d.file, &st)) { snprintf(out, n, "UNDEFINED"); return; }   /* 2634 */
    char t[40] = ""; time_t tt = st.st_mtime; ctime_r(&tt, t); t[strcspn(t, "\n")] = 0;
    snprintf(out, n, "%s\n%ld bytes, %s", manual_d.file, (long)st.st_size, t);
}
/* the op kept (keepOp: Yes) / made: OP from MP_P + the patches; GEN = with its toolpath (else dirty) */
static void man_commit(const char *comment, int gen) {
    pending_free(); memset(&pending, 0, sizeof pending);
    pending.p = mp_p; pending.op_index = -1; snprintf(pending.name, sizeof pending.name, "%s", comment);
    edit_camop = -1;
    if (mp_op >= 0) for (int j = 0; j < ncamops; j++) if (camops[j]->op_index == mp_op) edit_camop = j;
    int ok = cam_generate(&F, &pending);
    if (gen && !ok) {                                    /* post_op_warning (mcmillres 2635) / message 2633; bnci_section not ok -> keepOp */
        cui_message("Warning", "%s", pending.error);
        if (mp_op < 0 && !(cui_hooks.ask_yes_no ? cui_hooks.ask_yes_no("2D Toolpaths", "Do you wish to keep this operation?") : cui_script_yes)) { edit_camop = -1; return; }
    }
    if (!ok || !gen) { free(pending.man_text); pending.man_text = NULL; pending.dirty = CAM_DIRTY_PARAMS; }
    gen_commit();
}
void manual_cancel(void) {
    if (!show_manual) return;
    show_manual = 0;
    if (mp_op < 0 && (cui_hooks.ask_yes_no ? cui_hooks.ask_yes_no("2D Toolpaths", "Do you wish to keep this operation?") : cui_script_yes)) man_commit("", 0);
}
/* CManEntry's OnOK FUN_18019a2d0 (l.284326), on a copy of the record; then the bytes that differ from the op's base record become patches */
void manual_ok(void) {
    if (!show_manual) return;
    uint8_t *e = malloc(mp_n); memcpy(e, mp_rec, mp_n);
    char comment[0x78] = ""; struct stat st; int bad = 0;
    memset(e + 0x6e, 0, 0x78); memset(e + 0x1228, 0, 0x324);
    int16_t v = manual_d.src != 0; memcpy(e + 0x1518, &v, 2);
    v = manual_d.only != 0; memcpy(e + 0x151a, &v, 2);
    v = (int16_t)(0x3ed + (manual_d.code != 0)); memcpy(e + 0x1520, &v, 2);
    if (!manual_d.src) {
        memset(e + 0xa20, 0, 0x130);
        if (!manual_d.text[0]) { strcpy((char *)e + 0x1228, "UNDEFINED"); strcpy(comment, "UNDEFINED"); }   /* 2634 (0xa4a) */
        else { uint8_t *d = e + 0x1228; for (const char *q = manual_d.text; *q && d < e + 0x1228 + 0x2ed; q++) { if (*q == '\n') *d++ = '\r'; *d++ = (uint8_t)*q; } }
    } else {
        memset(e + 0xa21, 0, 0x104); memcpy(e + 0xa21, manual_d.file, strlen(manual_d.file));
        int32_t sz = 0, tm = 0;                          /* FUN_180199610: the file's size -> +0x14b4, its time -> +0xac0; 0 without it */
        if (file_stat(manual_d.file, &st)) { sz = (int32_t)st.st_size; tm = (int32_t)st.st_mtime; } else bad = !manual_d.only;
        memcpy(e + 0x151c, &sz, 4); memcpy(e + 0xb28, &tm, 4);
    }
    int changed = memcmp(e + 0x1228, mp_rec + 0x1228, 0x324) || memcmp(e + 0xa20, mp_rec + 0xa20, 0x130);
    show_manual = 0;
    if (bad) cui_message("", "%s\n\n%s", manual_d.file, "INVALID PATH - FILE DOES NOT EXIST!");   /* the dialog still closes (OnOK does not look at the result) */
    if (mp_op >= 0 && !changed) { free(e); return; }
    CamParams p = mp_p; p.nrpatch = 0;
    uint32_t bn = 0; uint8_t *b = cam_manual_record(&F, &p, &bn);
    int full = 0;
    for (uint32_t o = 0xe8; b && o + 8 <= bn && o + 8 <= mp_n; o += 8)
        if (memcmp(e + o, b + o, 8)) { if (mp_p.nrpatch >= 0 && p.nrpatch >= CAM_NRPATCH) { full = 1; break; } cam_rpatch_set(&p, (int)o, e + o, 8); }
    free(b); free(e);
    if (full) { cam_rpatch_full(0); cui_message("2D Toolpaths", "apprenticeCAM: the Manual Entry text does not fit (record patches)."); return; }
    mp_p = p;
    if (mp_op >= 0 && !manual_d.only) {                  /* edit_operation l.2583: changed -> op +0x94 = 1, the toolpath kept until regenerated */
        CamOp *x = calloc(1, sizeof *x); x->p = mp_p; x->op_index = -1; snprintf(x->name, sizeof x->name, "%s", comment);
        op_mark_dirty_edit(mp_op, x); doc_dirty = 1; return;
    }
    man_commit(comment, 1);                              /* (an edited op with the file read only when posting: +0x94 stays 0 - its NCI is the file's) */
}
int cui_manual_script(const char *st, const char *arg) {
    if (!strcmp(st, "meset") && arg) {
        const char *q = strchr(arg, '='); int v = q ? atoi(q + 1) : 0;
        if (!show_manual || !q) { printf("    (meset: the Manual Entry dialog is not open)\n"); return 1; }
        if (!strncmp(arg, "text=", 5)) { char t[2000]; snprintf(t, sizeof t, "%s", q + 1); for (char *c = t; *c; c++) if (*c == '|') *c = '\n';
            if (manual_d.src || !manual_set_text(t)) printf("    (meset text refused)\n"); }
        else if (!strncmp(arg, "src=", 4)) manual_d.src = v != 0;
        else if (!strncmp(arg, "only=", 5)) { if (manual_d.src) manual_d.only = v != 0; else printf("    (meset only: greyed)\n"); }
        else if (!strncmp(arg, "code=", 5)) manual_d.code = v != 0;
        return 1; }
    if (!strcmp(st, "mefile") && arg) { if (show_manual && manual_d.src) manual_set_file(arg); else printf("    (mefile: greyed)\n"); return 1; }
    if (!strcmp(st, "meok")) { manual_ok(); return 1; }
    if (!strcmp(st, "mecancel")) { manual_cancel(); return 1; }
    if (!strcmp(st, "medump")) {
        printf("    manual entry dialog %s", show_manual ? "open" : "closed");
        if (show_manual) { printf(": src %d only %d code %d file \"%s\" text \"", manual_d.src, manual_d.only, manual_d.code, path_base(manual_d.file)); for (const char *c = manual_d.text; *c; c++) putchar(*c == '\n' ? '|' : *c); printf("\""); }
        printf("\n"); return 1; }
    return 0;
}
