/* cui_ncname.c - the NC file name of a new operation (TMUI-2, formats/threadmill_video_compare.md 3.1): InitOperation's step 2
 * (mccore InitOperation, decomp/mccore_ops.c l.1480-1632) -> init_operation_nci_path @1805bdbb0 (decomp/xformop/xform_assoc.c
 * l.46687-46775) -> COpMgrTree::InitFileName @18035e560 mode 2 (decomp/opman_handlers_d1.c l.11075-11264, the mode 3 fallback
 * l.11264-11423) with the naming rules _OpMgrFileNamingRules +0x430.. (config 22012-22016, mccore FUN_1801d8040,
 * decomp/mccore_chain_range.c l.63-73), and the prompt COpMgrTree::PromptNewNciPath @180365070 (l.857-950): opmanres dialog 1639
 * "Enter new NC name" (CNciFileNameDlg: DoDataExchange FUN_1802fc4d0 / OnInitDialog FUN_1802fc730, decomp/opman_ncidlg.c; OnOK
 * FUN_1802fc780 -> FUN_1802fc550, decomp/opman_ncidlg2.c). Front end: viewer-qt/src/mainwindow.cpp hook_ncname_dialog.
 *
 * Where it runs here: the start of a new op command (gallery_pick: the 2D chain / point ops, before their chaining or Drill Point
 * Selection, as Mastercam's InitOperation runs before ctour_toolpaths & co. chain - decomp/mcmill_ctour.c l.482-530 works on cur_op;
 * the 3D ops at their init_operation_surface, cui_chain.c), its result handed to the new op by open_params (CamParams.nci_name =
 * op +0x170, record +0x1d8; the save writes it, mcam_saveops.c op_groups, and nci_write.c keeps it). A failed InitFileName leaves
 * step 1's copy (op +0x170 = the previous op's name, mccore_ops.c l.1416-1430): nci_name "" and nci_write.c's copy, as before.
 *
 * Script (ours, tests): ncname:TEXT (the next prompt answered OK with TEXT typed), ncnameok (OK as it opens, the default),
 * ncnamecancel (Cancel), ncrule:KEY=VALUE (config 22012-22016 for this run instead of the configuration file's), ncnamedump. */
#include "core_ui.h"
#include "cam_fileop.h"
#include "cam2d.h"
#include "../mcam_saveops.h"
#include <ctype.h>
#include <strings.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int ncn_prompt_made;                                     /* OpMgrFileNameNCPromptMade (mastercam.dll): set by the prompt (l.924), reset by
                                                            InitOperation at every new op (mccore_ops.c l.258) */
static int ncn_live;                                     /* a name was made for the op being started (consumed by ncn_apply) */
static char ncn_name[0x105];                             /* its op +0x170 ("" = InitFileName failed: step 1's copy stays) */
static char ncn_last[600];                               /* tests: what the last start did (ncnamedump) */

/* the script's answer to the next prompt: 1 OK (ncn_ans_text when ncn_ans_set, else as it opened), 0 Cancel; one prompt each */
static int ncn_ans_ok = 1, ncn_ans_set; static char ncn_ans_text[0x105];
/* ncrule:KEY=VALUE overrides (ours, tests) of config 22012-22016 */
static int ncn_ovr_set[5]; static char ncn_ovr[5][0x105];

/* _OpMgrFileNamingRules +0x430.. (FUN_1801d8040 l.63-73: 0x55fc 22012 -> +0x430 the prompt, 0x55fd 22013 -> +0x434 (0 = only for the
   group's first op with NCI, 1 = every op), 0x55fe 22014 -> +0x438 the base name's source 0-4, 0x55ff 22015 -> +0x43c the string,
   0x5600 22016 -> +0x540 make unique). 22017 delimiter / 22018 start / 22019 increment are read by IncrementFileName only (NOT DECODED,
   below): not read here. A configuration without 22012-22014: the image's static values are NOT DECODED -> no rules (ok 0) */
typedef struct { int ok, prompt, every, mode, uniq, inc; char str[0x105], delim[0x105]; } NcnRules;
static int ncn_cfg(int key, char *v, size_t n) {
    int k = key - 22012;
    if (k >= 0 && k < 5 && ncn_ovr_set[k]) snprintf(v, n, "%s", ncn_ovr[k]);
    else mcam_config_value(mcam_is_metric(&F), key, v, n);
    size_t l = strlen(v); while (l && isspace((unsigned char)v[l - 1])) v[--l] = 0;
    return v[0] != 0;
}
static int ncn_cfg_int(int key, int *out) {
    char v[0x105]; if (!ncn_cfg(key, v, sizeof v)) return 0;
    if (v[0] == 'y' || v[0] == 'Y') { *out = 1; return 1; }
    if (v[0] == 'n' || v[0] == 'N') { *out = 0; return 1; }
    return sscanf(v, "%d", out) == 1;
}
static void ncn_rules(NcnRules *R) {
    memset(R, 0, sizeof *R);
    R->ok = ncn_cfg_int(22012, &R->prompt) && ncn_cfg_int(22013, &R->every) && ncn_cfg_int(22014, &R->mode);
    ncn_cfg(22015, R->str, sizeof R->str);
    ncn_cfg_int(22016, &R->uniq);
    /* TMUI-6: 22017 the delimiter (the text inside "(((" ")))", reader FUN_1801d1670, decomp/mccore_chain_range.c l.60-73), 22019 the increment
       (rules +0x544 / +0x64c); 22018 (the start) is not passed by InitFileName */
    char d[0x110] = ""; ncn_cfg(22017, d, sizeof d);
    char *a = strstr(d, "((("), *b = a ? strstr(a + 3, ")))") : NULL;
    if (a && b) { *b = 0; snprintf(R->delim, sizeof R->delim, "%s", a + 3); } else R->delim[0] = 0;
    if (!ncn_cfg_int(22019, &R->inc)) R->inc = 1;
}

/* op_is_no_nci @1800c6930 (decomp/mccore_bnci.c l.4921): op_is_solid_ctrl or 0x51 / 0x67 / 0x8b (cui_starthole.c) */
int op_is_no_nci(int c);
/* GetFileName @18034b630 (decomp/mccore_filename_parts.c l.3-76): PathFindFileNameA (after the last '\\', '/' or ':'), STRIP: cut at the
   last '.' */
static void ncn_get_file_name(const char *path, char *out, size_t n, int strip) {
    const char *b = path; for (const char *c = path; *c; c++) if (*c == '\\' || *c == '/' || *c == ':') b = c + 1;
    snprintf(out, n, "%s", b);
    if (strip) { char *d = strrchr(out, '.'); if (d) *d = 0; }
}
static void ncn_trim(char *s) {                         /* CString::Trim() */
    size_t a = 0; while (s[a] && isspace((unsigned char)s[a])) a++;
    memmove(s, s + a, strlen(s + a) + 1);
    size_t l = strlen(s); while (l && isspace((unsigned char)s[l - 1])) s[--l] = 0;
}
/* the characters GetBadPathCharacters @1803484c0 (mccore asm: (c - 0x22) <= 0x3a with the bit mask 0x0400000035002101, or '|') and
   FUN_1802fc550 (the dialog's OnOK) refuse: " * / : < > ? \ | */
static int ncn_bad_char(int c) { return c && strchr("\"*/:<>?\\|", c) != NULL; }
/* SetFileSuffix @180353cb0 (mccore asm): a non-empty SUFFIX gets a '.' when it has none, then PathRenameExtensionA (the extension after
   the file name's last '.' replaced, else appended) */
static void ncn_set_file_suffix(char *name, size_t n, const char *suffix) {
    if (!suffix || !suffix[0]) return;
    char sx[64]; snprintf(sx, sizeof sx, "%s%s", strchr(suffix, '.') ? "" : ".", suffix);
    char *b = name; for (char *c = name; *c; c++) if (*c == '\\' || *c == '/' || *c == ':') b = c + 1;
    char *d = strrchr(b, '.'); if (d) *d = 0;
    size_t l = strlen(name); snprintf(name + l, n - l, "%s", sx);
}
/* add_prefix_suffix_s @1806f1ca0 (mccore asm, as cui_nest_ini.inc): no ':' and no '\\' in NAME -> PREFIX + NAME; no '.' in the original
   NAME -> NAME + SUFFIX */
static void ncn_add_prefix_suffix(char *name, size_t n, const char *prefix, const char *suffix) {
    char orig[0x210]; snprintf(orig, sizeof orig, "%s", name);
    if (!strchr(orig, ':') && !strchr(orig, '\\')) snprintf(name, n, "%s%s", prefix, orig);
    if (!strchr(orig, '.')) { size_t l = strlen(name); snprintf(name + l, n - l, "%s", suffix); }
}
/* build_filename_s @1806f1f00 (decomp/mccore_filename_parts.c l.197-240): reduce_filename's base (no folder, no extension) in FOLDER
   (a '\\' added when it has none at its end) + '.' when SUFFIX has none + SUFFIX. Ours: FOLDER not known on this host -> no folder */
static void ncn_build_filename(char *name, size_t n, const char *folder, const char *suffix) {
    char base[0x105]; ncn_get_file_name(name, base, sizeof base, 1);
    size_t fl = folder ? strlen(folder) : 0;
    snprintf(name, n, "%s%s%s%s%s", fl ? folder : "", fl && folder[fl - 1] != '\\' ? "\\" : "", base,
             suffix && suffix[0] && suffix[0] != '.' ? "." : "", suffix ? suffix : "");
}
/* nci_suffix (mccore .data 0x1812e86f0, export ?nci_suffix@@3PADA): ".nci" in the image; no write of it found in the decompiles */
static const char NCI_SUFFIX[] = ".nci";
/* NCIPrefix(group) (CCNCMachine::NCIPrefix @180076d60): the active machine group's control NCI folder (mcam_saveops.c mcam_nci_dir);
   "" = not known on this host (ours) */
static const char *ncn_nci_prefix(void) {
    static char d[0x400]; if (!mcam_nci_dir(&F, d, sizeof d)) d[0] = 0;
    return d;
}

/* an op's op +0x170 as its record carries it (record +0x1d8): an op of ours with a name its CamParams.nci_name; a stored op (or ours
   taking one over) the part's record; a new op of ours without one the copy nci_write.c gives it (the op before it in the tree that
   has a name) */
/* TMUI-6 (user answer 1 (c)): the part's open finish FUN_1802d1b60 (~/mastercam-re/work/probe/dump/mccore_file_open_finish.c l.733) -> FUN_1802a8ce0
   (decomp/mccore_dbread.c l.7096-7166), always: for every op, GetRootGroup(op +0x28c)'s CCNCMachine (+0x978) NCIPrefix(1) (the control's
   NCI folder, %MCAMDIR% expanded at load; this host's) - each op its OWN machine group's folder, read again when the group changes from the
   op before - and an op whose op +0x170 folder differs (CompareNoCase, reduce_filename) gets that folder + its base + extension
   (FUN_18002b490), written to the database (SetOperation(op, 0, 1)); before it (l.413, FUN_1802cc350 op_paths_ok) a folder that does not
   exist is rebuilt the same way (the message 5028 / 5253 / 5217 once). Ours: a machine group's folder is read from its control when the
   group is the active one (the part's open: ncn_groups_open; a switch: ncn_group_note from mg_load) and the FIRST one read is kept
   (FUN_1802a8ce0 ran at the open: a later edit of the group's NCI path does not move the stored names); applied to the stored record's name
   wherever it is read (the naming rules, the post's NC programs and its NCI view, the save). A group whose control was never read here
   (never the active one) or a folder not known on this host ("") keeps the name. The message box: NOT PORTED */
static struct { int32_t id; char pre[0x400]; } ncn_gp[64]; static int nncn_gp;
void ncn_group_note(void) {                              /* the active machine group's NCIPrefix(1), kept from its first read */
    for (int i = 0; i < nncn_gp; i++) if (ncn_gp[i].id == F.grp_id) return;
    if (nncn_gp >= 64) return;
    ncn_gp[nncn_gp].id = F.grp_id; snprintf(ncn_gp[nncn_gp].pre, sizeof ncn_gp[nncn_gp].pre, "%s", ncn_nci_prefix()); nncn_gp++;
}
void ncn_groups_open(void) { nncn_gp = 0; ncn_group_note(); }   /* a part opened (the open's FUN_1802a8ce0) */
static const char *ncn_group_prefix(int32_t mg) {
    if (!F.grp_id) return ncn_nci_prefix();              /* a part without machine groups read: the one control */
    if (!mg) mg = F.grp_id;                              /* (a record without its group: as the active one) */
    if (mg == F.grp_id) ncn_group_note();
    for (int i = 0; i < nncn_gp; i++) if (ncn_gp[i].id == mg) return ncn_gp[i].pre;
    return "";
}
void ncn_rebase_stored(const char *rec, size_t max, int32_t mg, char *out, size_t n) {
    snprintf(out, n, "%.*s", (int)max, rec);
    const char *pre = ncn_group_prefix(mg);
    if (!out[0] || !pre[0]) return;
    const char *sl = NULL; for (const char *c = out; *c; c++) if (*c == '\\' || *c == '/' || *c == ':') sl = c;
    size_t fl = sl ? (size_t)(sl - out) : 0, pl = strlen(pre);
    while (pl && (pre[pl - 1] == '\\' || pre[pl - 1] == '/')) pl--;
    if (fl == pl && !strncasecmp(out, pre, pl)) return;
    char fn[0x420]; snprintf(fn, sizeof fn, "%s", sl ? sl + 1 : out);
    snprintf(out, n, "%.*s\\%s", (int)pl, pre, fn);
}
/* the same for an OP_ID record (2017 layout: +0x1d8 op +0x170, +0x5bc the machine group) */
void ncn_rebase_op(const uint8_t *raw, uint32_t raw_n, char *out, size_t n) {
    out[0] = 0; if (!raw || raw_n <= 0x1d8 + 0x104) return;
    int32_t mg = raw_n >= 0x5c0 ? (int32_t)(raw[0x5bc] | raw[0x5bd] << 8 | raw[0x5be] << 16 | (uint32_t)raw[0x5bf] << 24) : 0;
    ncn_rebase_stored((const char *)raw + 0x1d8, 0x104, mg, out, n);
}
static int ncn_camop(int i) { for (int j = 0; j < ncamops; j++) if (camops[j]->op_index == i) return j; return -1; }
static void ncn_op_name(int i, char *b, size_t n, int depth) {
    b[0] = 0;
    if (i < 0 || i >= F.nops || depth > 4096) return;
    int k = ncn_camop(i);
    if (k >= 0 && camops[k]->p.nci_name[0]) { snprintf(b, n, "%s", camops[k]->p.nci_name); return; }
    if (k < 0 || camops[k]->p.file_op_id > 0) {
        const Op *o = &F.ops[i];
        ncn_rebase_op(o->raw, o->raw_n, b, n);
        return;
    }
    for (int q = i - 1; q >= 0; q--) { ncn_op_name(q, b, n, depth + 1); if (b[0]) return; }
}
static int ncn_op_opcode(int i) {
    int k = ncn_camop(i), st;
    return k >= 0 ? mcam_save_opcode_for(&camops[k]->p, &st) : F.ops[i].opcode;
}
/* RetrieveRootGroup(op +0x28c) == tree +0x37b0 (the active machine group): cui_mg_op_machine, 0 = not known: taken (as cui_ops.c
   newest_op_of) */
static int ncn_in_machine(int i) { int32_t m = cui_mg_op_machine(i); return !(m && F.grp_id && m != F.grp_id); }

/* PromptNewNciPath @180365070 (opman_handlers_d1.c l.857-950; param_2 = 0): 0 when the prompt was made for this op
   (OpMgrFileNameNCPromptMade) or without the active machine group (+0x37b0; the testing manager's check: none here); the edit =
   GetFileName(NAME, strip), the static = NCPrefix(NULL); OK with a name -> FUN_1801df580(name, tree +0x3a20 = NCIPrefix, nci_suffix) =
   build_filename_s. So the box shows the NC folder and the name is stored under the NCI folder */
static int ncn_prompt(char *name, size_t n) {
    if (ncn_prompt_made) return 0;
    if (!F.grp_id) return 0;
    char ed[0x105]; ncn_get_file_name(name, ed, sizeof ed, 1);
    ncn_prompt_made = 1;
    const char *folder = ui_path(F.ctl_ncpath);         /* NCPrefix(NULL): the control's NC folder, shown as Machine Group Properties 296 shows it */
    int ok = cui_hooks.ncname_dialog ? cui_hooks.ncname_dialog(folder, ed, sizeof ed) : ncn_script_answer(folder, ed, sizeof ed);
    if (!ok || !ed[0]) return 0;
    snprintf(name, n, "%s", ed);
    ncn_build_filename(name, n, ncn_nci_prefix(), NCI_SUFFIX);
    return 1;
}
/* the script's answer (no front end, or a scripted run): OK with the text as it opened or ncname's TEXT (through ncn_dlg_ok), or Cancel */
int ncn_script_answer(const char *folder, char *ed, size_t n) {
    char init[0x105]; snprintf(init, sizeof init, "%s", ed);
    int ok = ncn_ans_ok;
    if (ok && ncn_ans_set) { snprintf(ed, n, "%s", ncn_ans_text); ncn_dlg_ok(init, ed, n); }
    printf("    (dialog \"Enter new NC name\": folder \"%s\", name \"%s\" -> %s%s%s)\n", folder, init, ok ? "OK \"" : "Cancel", ok ? ed : "", ok ? "\"" : "");
    ncn_ans_ok = 1; ncn_ans_set = 0;                   /* one prompt each */
    return ok;
}
/* FUN_1802fc550 (the dialog's OnOK before UIDialog::OnOK): the text trimmed; a name with a folder (PathIsFileSpecA false: ':' or '\\')
   or one of \ / : * ? " < > | -> PREV (the text the box opened with) put back, without a message; the dialog closes with IDOK either way */
void ncn_dlg_ok(const char *prev, char *text, size_t n) {
    ncn_trim(text);
    int bad = 0; for (const char *c = text; *c; c++) if (ncn_bad_char((unsigned char)*c)) bad = 1;
    if (bad) snprintf(text, n, "%s", prev);
}

/* FileMgr::IncrementFileName(name, delim, bump_existing 1, inc, NULL, &exists) @18034d9c0 (TMUI-6, asm 0x18034dba4-0x18034dbce): "" -> "-";
   the LAST delimiter (case-sensitive); none -> base + delim + INC; else every digit after it collected (the other characters before /
   after the first digit kept in place), none -> fail, + INC (> LONG_MAX -> fail); folder ("%s\\%s") and extension ("%s.%s") put back;
   *EX = the file exists (the name has no folder here: the current folder) */
static int ncn_increment(char *name, size_t n, const char *delim, int inc, int *ex) {
    const char *dl = delim && delim[0] ? delim : "-";
    char folder[0x210] = "", ext[0x210] = "", base[0x210];
    const char *sl = NULL; for (const char *c = name; *c; c++) if (*c == '\\' || *c == '/' || *c == ':') sl = c;
    if (sl) { snprintf(folder, sizeof folder, "%.*s", (int)(sl - name), name); }
    ncn_get_file_name(name, base, sizeof base, 1);
    { char fn[0x210]; ncn_get_file_name(name, fn, sizeof fn, 0); const char *d = strrchr(fn, '.'); if (d) snprintf(ext, sizeof ext, "%s", d + 1); }
    if (!base[0]) return 0;
    size_t bl = strlen(base), ll = strlen(dl); const char *at = NULL;
    for (size_t i = bl >= ll ? bl - ll + 1 : 0; i-- > 0; ) if (!strncmp(base + i, dl, ll)) { at = base + i; break; }
    char nw[0x420];
    if (!at) snprintf(nw, sizeof nw, "%s%s%ld", base, dl, (long)inc);
    else {
        char pre[0x210] = "", post[0x210] = "", dg[0x210] = ""; size_t np = 0, nq = 0, nd = 0; int seen = 0;
        for (const char *c = at + ll; *c; c++) {
            if (isdigit((unsigned char)*c)) { seen = 1; dg[nd++] = *c; dg[nd] = 0; }
            else if (seen) { post[nq++] = *c; post[nq] = 0; } else { pre[np++] = *c; pre[np] = 0; }
        }
        if (!nd) return 0;
        long v = 0; if (sscanf(dg, "%ld", &v) != 1) return 0;
        if (!(0x7fffffffL - v > inc)) return 0;
        snprintf(nw, sizeof nw, "%.*s%s%s%ld%s", (int)(at - base), base, dl, pre, v + inc, post);
    }
    char full[0x840];
    if (folder[0]) snprintf(full, sizeof full, "%s\\%s", folder, nw); else snprintf(full, sizeof full, "%s", nw);
    if (ext[0]) { size_t fl = strlen(full); snprintf(full + fl, sizeof full - fl, ".%s", ext); }
    if (ex) { FILE *t = fopen(full, "rb"); *ex = t != NULL; if (t) fclose(t); }
    snprintf(name, n, "%s", full);
    return 1;
}
/* COpMgrTree::InitFileName(2, out, op +0x28c) @18035e560: 1 = OUT is the name */
static int ncn_init_file_name(const NcnRules *R, char *out, size_t n, int depth) {
    char nm[0x210] = "";
    switch (R->mode) {
    case 0: ncn_get_file_name(F.path, nm, sizeof nm, 1); break;                     /* GetFileName(geo_filename, strip) */
    case 1: return 0;                                   /* CCNCMachine::Comment of the product's default machine definition file (machDefFile,
                                                           l.11203-11214): NOT PORTED - no name */
    case 2:                                             /* the name of the toolpath group at tree +0x37b4 (the insert arrow's): none -> fail */
        if (!loaded || (mg_arrow_top && mg_arrow_top == F.grp_id)) return 0;
        snprintf(nm, sizeof nm, "%s", tp_grp_name); break;
    case 3: {                                           /* GetFileName(op +0x170, strip) of the op with NCI with the highest op id in the machine group */
        int best = -1, bcls = -1; long bkey = -1;
        if (F.grp_id) for (int i = 0; i < F.nops; i++) {
            if (op_is_no_nci(ncn_op_opcode(i)) || !ncn_in_machine(i)) continue;
            int k = ncn_camop(i), cls; long key;           /* op ids (cui_ops.c newest_op_of): stored ids, then ours in the order made */
            if (k >= 0 && camops[k]->p.file_op_id <= 0) { cls = 1; key = camops[k]->p.op_seq; }
            else { cls = 0; key = k >= 0 ? camops[k]->p.file_op_id : F.ops[i].id; }
            if (cls > bcls || (cls == bcls && key >= bkey)) { bcls = cls; bkey = key; best = i; }   /* (a tie: the later in the tree, as newest_op_of) */
        }
        if (best >= 0) { char b[0x210]; ncn_op_name(best, b, sizeof b, 0); ncn_get_file_name(b, nm, sizeof nm, 1); break; }
        if (depth > 2) return 0;
        /* none (l.11264-11423): the rules saved; +0x434 = 1, +0x438 = 0, +0x430 = 1 -> InitFileName(2); failed: +0x430 = 0, again; failed:
           "C:\Mcamx\T.mcx" with the rules as they were; the rules restored */
        NcnRules R2 = *R; R2.every = 1; R2.mode = 0; R2.prompt = 1;
        if (ncn_init_file_name(&R2, out, n, depth + 1)) return 1;
        R2.prompt = 0;
        if (ncn_init_file_name(&R2, out, n, depth + 1)) return 1;
        snprintf(nm, sizeof nm, "%s", "C:\\Mcamx\\T.mcx");
        break; }
    case 4: snprintf(nm, sizeof nm, "%s", R->str); break;                           /* the rule's string +0x43c */
    default: return 0;
    }
    ncn_trim(nm);                                       /* l.11082-11084: Trim, empty -> fail */
    if (!nm[0]) return 0;
    for (char *c = nm; *c; c++) if (ncn_bad_char((unsigned char)*c)) *c = '_';      /* GetBadPathCharacters(name, NULL, "_") (l.11086) */
    /* +0x540 (22016) != 0: IncrementFileName(name, +0x544, 1, +0x64c, NULL, &exists) until the file does not exist and its base differs from every
       op's NCI base (OMgetNciPathsFromOperations: op +0x170 of every op with NCI, CompareNoCase) (l.11088-11141); a failure fails InitFileName.
       The first call always bumps ("T" -> "T-1") */
    if (R->uniq) for (int guard = 0; ; guard++) {
        int ex = 0;
        if (guard > 100000 || !ncn_increment(nm, sizeof nm, R->delim, R->inc, &ex)) return 0;
        if (ex) continue;
        char bn[0x210]; ncn_get_file_name(nm, bn, sizeof bn, 1); int clash = 0;
        for (int i = 0; i < F.nops && !clash; i++) {
            if (op_is_no_nci(ncn_op_opcode(i))) continue;
            char on[0x210], ob[0x210]; ncn_op_name(i, on, sizeof on, 0); if (!on[0]) continue;
            ncn_get_file_name(on, ob, sizeof ob, 1); clash = !strcasecmp(ob, bn);
        }
        if (!clash) break;
    }
    ncn_set_file_suffix(nm, sizeof nm, NCI_SUFFIX);                                  /* l.11148 */
    if (R->prompt) {                                    /* l.11152-11174: not when +0x434 == 0 and the machine group has an op with NCI */
        int has = 0;
        if (!R->every && F.grp_id) for (int i = 0; i < F.nops && !has; i++) has = !op_is_no_nci(ncn_op_opcode(i)) && ncn_in_machine(i);
        if (!has && !ncn_prompt(nm, sizeof nm)) return 0;
    }
    ncn_add_prefix_suffix(nm, sizeof nm, ncn_nci_prefix(), NCI_SUFFIX);              /* l.11176-11192: NCIPrefix of the op's root group */
    snprintf(out, n, "%.*s", 0x103, nm);
    return 1;
}

/* a new op of type TYPE starts (InitOperation, interactive: init_operation(op, opcode, 1, ..) = param_3 != 0, l.1630):
   OpMgrFileNameNCPromptMade = 0 (l.258); (ProdBits & 6 || !verify_active) && !in_defaults_dlg holds here; init_operation_nci_path:
   op_is_no_nci -> "" (no gallery type is one); the mill-turn branch (insert group +0x19e8 == 6 with a name at +0x250 ->
   FUN_18002b490, NOT DECODED) is left out (no mill-turn groups here); else InitFileName(2) - failed: step 1's copy stays */
void ncn_begin(int type) {
    (void)type;
    ncn_prompt_made = 0; ncn_live = 0; ncn_name[0] = 0; ncn_last[0] = 0;
    if (!loaded) return;
    /* a part never saved: geo_filename's value then (mode 0, and the fallback of mode 3) is NOT DECODED - no name made (as before) */
    if (!F.path[0]) { snprintf(ncn_last, sizeof ncn_last, "a part never saved: not named (geo_filename NOT DECODED)"); return; }
    NcnRules R; ncn_rules(&R);
    if (!R.ok) { snprintf(ncn_last, sizeof ncn_last, "no naming rules (config 22012-22014)"); return; }
    char out[0x210] = "";
    int ok = ncn_init_file_name(&R, out, sizeof out, 0);
    ncn_live = 1;
    snprintf(ncn_name, sizeof ncn_name, "%s", ok ? out : "");
    snprintf(ncn_last, sizeof ncn_last, "rules %d/%d/%d \"%s\" unique %d: %s%s%s", R.prompt, R.every, R.mode, R.str, R.uniq,
             ok ? "\"" : "failed (the previous op's name stays)", ok ? out : "", ok ? "\"" : "");
}
/* open_params: the started op takes it (op +0x170 = CamParams.nci_name) */
void ncn_apply(CamParams *p) {
    if (!ncn_live) return;
    snprintf(p->nci_name, sizeof p->nci_name, "%s", ncn_name);
    ncn_live = 0;
}
void ncn_forget(void) { ncn_live = 0; }                 /* the command ended without an op (Esc) */

int ncn_script(const char *st, const char *arg) {
    if (!strcmp(st, "ncname") && arg) { ncn_ans_ok = 1; ncn_ans_set = 1; snprintf(ncn_ans_text, sizeof ncn_ans_text, "%s", arg); return 1; }
    if (!strcmp(st, "ncnameok")) { ncn_ans_ok = 1; ncn_ans_set = 0; return 1; }
    if (!strcmp(st, "ncnamecancel")) { ncn_ans_ok = 0; ncn_ans_set = 0; return 1; }
    if (!strcmp(st, "ncrule") && arg) {
        int k = atoi(arg) - 22012; const char *q = strchr(arg, '=');
        if (k >= 0 && k < 5 && q) { ncn_ovr_set[k] = 1; snprintf(ncn_ovr[k], sizeof ncn_ovr[k], "%s", q + 1); }
        return 1;
    }
    if (!strcmp(st, "ncnamedump")) {
        printf("    ncname: %s\n", ncn_last[0] ? ncn_last : "(none)");
        for (int i = 0; i < F.nops; i++) { char b[0x210]; ncn_op_name(i, b, sizeof b, 0); int k = ncn_camop(i);   /* op +0x170 as the record carries it */
            printf("    ncname op %d: \"%s\"%s\n", i + 1, b, k >= 0 && camops[k]->p.nci_name[0] ? " (CamParams.nci_name)" : ""); }
        fflush(stdout);
        return 1;
    }
    return 0;
}
/* the save writes the rewritten names (mcam_saveops.c mcam_nci_rebase_fn; FUN_1802a8ce0's SetOperation(op, 0, 1)) */
__attribute__((constructor)) static void ncn_rebase_hook(void) { mcam_nci_rebase_fn = ncn_rebase_stored; }
