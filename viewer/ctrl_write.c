/* ctrl_write.c - the control records of a part from a control definition's page set (ctrl_write.h; formats/control_def.md 6) */
#include "ctrl_write.h"
#include "ctrl_mdef.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

static uint32_t r32(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }
static void w32(uint8_t *p, uint32_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); p[2] = (uint8_t)(v >> 16); p[3] = (uint8_t)(v >> 24); }
static void note(char *n, size_t nn, const char *s) { if (!n || !nn) return; size_t l = strlen(n); if (!strstr(n, s)) snprintf(n + l, nn - l, "%s; ", s); }

/* ---- paths, in place in their 0x104 buffers (the bytes after the new NUL stay) */
/* TokenToPath(buf, DIR, TOK, id) (mastercam.dll @180161300 -> @1801611f0): TOK (default "%MCAMDIR%") at index 0 (CString::Find == 0,
   case-sensitive) -> DIR (default CMastercamApp::GetDir(id), vftable +0x268) + the rest ("%s%s"); copied back with its NUL, unbounded */
static void token_to_path(char *buf, const char *dir, const char *tok) {
    if (!dir) return;
    size_t tl = strlen(tok);
    if (strncmp(buf, tok, tl)) return;
    char t[0x800]; snprintf(t, sizeof t, "%s%s", dir, buf + tl);
    memcpy(buf, t, strlen(t) + 1);
}
/* PathToToken(buf, DIR, TOK, id) (@18015d220 -> @18015d0e0): DIR (default GetDir(id)) at the start, compared in upper case -> TOK
   (default "%MCAMDIR%") + the rest (formats/machine_def.md 5) */
static void path_to_token(char *buf, const char *dir, const char *tok) {
    if (!dir) return;
    size_t dl = strlen(dir), bl = strlen(buf);
    if (!dl || bl < dl || strncasecmp(buf, dir, dl)) return;
    char t[0x800]; snprintf(t, sizeof t, "%s%s", tok, buf + dl);
    memcpy(buf, t, strlen(t) + 1);
}
static void bounded_copy(char *dst, const char *src) { size_t l = strlen(src); if (l > 0x103) l = 0x103; memcpy(dst, src, l); dst[l] = 0; }   /* strcpy_s(.., 0x104, ..) */

/* file_ctrl (page 2) path fields and their AppDirIDs: ControlTokensToPaths @1800498f0 / ControlPathsToTokens @1800495f0 */
static const struct { int off, id_in, id_out, proj; } FC[] = {
    { 0x006, 4, 4, 1 }, { 0x10a, 4, 4, 1 }, { 0x20e, 3, 3, 0 }, { 0x312, 7, 2, 0 }, { 0x416, 3, 3, 1 }, { 0x51a, 3, 3, 1 },
    { 0x61e, 3, 3, 1 }, { 0x722, 3, 3, 1 }, { 0x826, 7, 7, 0 }, { 0x92a, 7, 7, 0 }, { 0xa2e, 3, 3, 1 }, { 0xb32, 3, 3, 1 },
};
static const char *appdir(const CtrlWriteEnv *e, int id) { return id >= 0 && id < 12 ? e->appdir[id] : NULL; }
static int exists(const CtrlWriteEnv *e, const char *p, int dir) { return !e->exists || e->exists(p, dir, e->ctx); }
/* SetFileCommon's checks: dir_exists / file_exists (mccore), else strcpy_s of the default's FullPath */
static void check(char *f, int isdir, const char *dflt, const CtrlWriteEnv *e, const char *what, char *n, size_t nn) {
    if (exists(e, f, isdir)) return;
    if (!dflt) { char s[96]; snprintf(s, sizeof s, "%s missing on the host, its default not known: kept", what); note(n, nn, s); return; }
    bounded_copy(f, dflt);
}
/* DetermineFilePathName @180035e90: reduce_filename (mccore @1806f4180: folder through the last '\' (else ':'), the name, the extension
   from the name's last '.') then build_filename_s(name, 0x104, folder, SUFFIX) (@1806f1f00: folder + '\' if it has none + name + '.'
   if SUFFIX has none + SUFFIX); that file if it exists, else the field if it exists, else the empty string (the CString's default) */
static void determine(char *f, const char *suffix, const CtrlWriteEnv *e) {
    char dir[0x200], name[0x200], out[0x400];
    const char *s = strrchr(f, '\\'); if (!s) s = strrchr(f, ':');
    if (s) { snprintf(dir, sizeof dir, "%.*s", (int)(s + 1 - f), f); snprintf(name, sizeof name, "%s", s + 1); }
    else { dir[0] = 0; snprintf(name, sizeof name, "%s", f); }
    char *dot = strrchr(name, '.'); if (dot) *dot = 0;
    size_t dl = strlen(dir);
    snprintf(out, sizeof out, "%s%s%s%s%s", dir, (!dl || dir[dl - 1] != '\\') ? "\\" : "", name, suffix[0] != '.' ? "." : "", suffix);
    out[0x103] = 0;                      /* _mbsnbcpy_s / _mbsnbcat_s into 0x104 */
    if (exists(e, out, 0)) { bounded_copy(f, out); return; }
    if (exists(e, f, 0)) return;         /* param_1 = the field: strcpy_s of itself */
    f[0] = 0;
}
/* ConvertTypeToProdType @180035340 (the control type this +0x144; the argument is not used): 0 -> 0, 1 -> 5, 2 / 4 -> 1, 3 -> 2, else 0;
   then PTToIdx (mastercam.dll @18015d0b0): 1, 6 -> Lathe (1), 2 -> Wire (3), 5 -> Router (2), else Mill (0) */
static int ctype_k(int ctype) { switch (ctype) { case 1: return 2; case 2: case 4: return 1; case 3: return 3; default: return 0; } }
void ctrl_write_file_ctrl(uint8_t fc[0xe50], int ctype, const CtrlWriteEnv *e, char *n, size_t nn) {
    int k = ctype_k(ctype), u = e->metric ? 1 : 0;
    /* ReadEntToControl case 2: ControlTokensToPaths over the record's struct, then SetFileCommon copies it (0xe50 bytes) */
    for (size_t i = 0; i < sizeof FC / sizeof *FC; i++) token_to_path((char *)fc + FC[i].off, appdir(e, FC[i].id_in), "%MCAMDIR%");
    if (e->projdir && e->projdir[0])
        for (size_t i = 0; i < sizeof FC / sizeof *FC; i++) if (FC[i].proj) token_to_path((char *)fc + FC[i].off, e->projdir, "%PROJDIR%");
    for (size_t i = 0; i < sizeof FC / sizeof *FC; i++) if (!appdir(e, FC[i].id_in) || !appdir(e, FC[i].id_out)) { note(n, nn, "an AppDir not given: its paths kept"); break; }
    /* SetFileCommon @18003c7b0 (CheckFilePathName @180033380 does the same) */
    char *b = (char *)fc;
    /* the MCDir defaults (CSystemProductFile::InitDefaults @180159ff0, slot k = PTToIdx): case 0x14 dfltNCPrefix / 0x13 dfltNCIPrefix
       = Format("%s%s", "Mill\\" | "Lathe\\" | "Router\\" | "Wire\\" (0x18086b0f0), "NC\\" (0x18086c540) / "NCI\\" (0x18086c130));
       case 10 dfltMiscValsChook = "Chooks\\" (0x18086aed0) + "None" (0x180871a90, every product) + ".dll"; dfltWireAuxRegChook
       (CSystemFile) = "Chooks\\" + "None" (0x18086ab80) + ".dll". CSystemFile::InitDefaults @180453b30 puts MCDir in front ("%s%s"
       folder only / "%s%s%s%s" with name + suffix) and, with its check flag 1, PathExists (the folder: GetPath + PathIsDirectoryA)
       else ForcePathToCurrentDir @1804537a0 (the process's current folder: not modelled - the field is then kept, with a note) */
    static const char *PROD[4] = { "Mill\\", "Lathe\\", "Router\\", "Wire\\" };
    char d_nc[0x400], d_nci[0x400], d_chook[0x400], d_chdir[0x400];
    const char *p_nc = NULL, *p_nci = NULL, *p_chook = NULL;
    if (e->mcdir) {
        snprintf(d_nc, sizeof d_nc, "%s%sNC\\", e->mcdir, PROD[k]);
        snprintf(d_nci, sizeof d_nci, "%s%sNCI\\", e->mcdir, PROD[k]);
        snprintf(d_chdir, sizeof d_chdir, "%sChooks\\", e->mcdir);
        snprintf(d_chook, sizeof d_chook, "%sNone.dll", d_chdir);
        if (exists(e, d_nc, 1)) p_nc = d_nc;
        if (exists(e, d_nci, 1)) p_nci = d_nci;
        if (exists(e, d_chdir, 1)) p_chook = d_chook;
    }
    check(b + 0x006, 1, p_nc, e, "NC folder", n, nn);
    check(b + 0x10a, 1, p_nci, e, "NCI folder", n, nn);
    check(b + 0x20e, 0, e->cfg[u][k][6], e, "setup sheet", n, nn);
    check(b + 0x312, 0, e->cfg[u][k][5], e, "post executable", n, nn);
    determine(b + 0x416, ".mcam-operations", e);   /* op_suffix (mccore @1812e87f0) */
    determine(b + 0x51a, ".mcam-operations", e);
    determine(b + 0x61e, ".mcam-defaults", e);     /* dflt_suffix (mccore @1812eb030) */
    determine(b + 0x722, ".mcam-defaults", e);
    check(b + 0x826, 0, p_chook, e, "misc values chook", n, nn);
    check(b + 0x92a, 0, p_chook, e, "wire aux register chook", n, nn);
    check(b + 0xa2e, 0, e->cfg[0][k][0], e, "tool library (inch)", n, nn);
    check(b + 0xb32, 0, e->cfg[1][k][0], e, "tool library (metric)", n, nn);
    /* AddFileCommon @180031600: GetFileCommon copies the 0xe50 bytes into the zeroed record, ControlPathsToTokens */
    for (size_t i = 0; i < sizeof FC / sizeof *FC; i++) path_to_token(b + FC[i].off, appdir(e, FC[i].id_out), "%MCAMDIR%");
    if (e->projdir && e->projdir[0])
        for (size_t i = 0; i < sizeof FC / sizeof *FC; i++) if (FC[i].proj) path_to_token(b + FC[i].off, e->projdir, "%PROJDIR%");
}

/* ---- records */
/* StoreEntControlFileDB @18003d330 with mode 2 = store_ent_assoc (mccore @180034c80): +4 = 0, sel bits 1 / 0x100 (01 01), +0x20 = 0,
   the session's colour / level, store_ent's stamp +0x48..+0x4e (formats/machine_def.md 4: the program's version bytes, product,
   metric); +0x2c type, +0x34 the id; RewriteEntControlFileDB -> rewrite_ent_assoc(ent, 1): +0x30 */
static uint8_t *rec(CtrlOutRec *o, uint32_t len, int sub, int32_t id, const CtrlWriteEnv *e) {
    o->ent = calloc(1, len); o->len = len; o->sub = sub; o->idn = id;
    uint8_t *r = o->ent;
    w32(r, 0x4000); r[4] = 1; r[5] = 1; r[6] = (uint8_t)e->color; w32(r + 8, (uint32_t)e->level);
    w32(r + 0x2c, (uint32_t)sub); w32(r + 0x30, e->now); w32(r + 0x34, (uint32_t)id);
    memcpy(r + 0x48, e->stamp, 7);
    return r;
}
/* a copy of an existing record (RewriteUpdateEnt / RewriteEntControlFileDB mode 2: the record read back, the Get* written over it;
   rewrite_ent_assoc(ent, 1) sets +0x30) */
static uint8_t *rec_copy(CtrlOutRec *o, const CtrlRec *old, int sub, const CtrlWriteEnv *e) {
    o->ent = malloc(old->n); memcpy(o->ent, old->r, old->n); o->len = old->n; o->sub = sub; o->idn = old->id;
    w32(o->ent + 0x30, e->now);
    return o->ent;
}
void ctrl_out_free(CtrlOutRec *out, int n) { for (int i = 0; i < n; i++) { free(out[i].ent); out[i].ent = NULL; } }

/* FileNameIsNone (mccore; ctrl_read.c is_none): the file name is NONE or NONE.ext */
static int is_none(const char *p) {
    const char *b = p; for (const char *q = p; *q; q++) if (*q == '\\' || *q == '/') b = q + 1;
    return !strncasecmp(b, "NONE", 4) && (b[4] == 0 || b[4] == '.');
}
/* page 3 for the rewrite: GetInternalPostListFromFile @180037360 (each page-3 record of the type: its 0x21c-byte file_postlist_ctrl,
   TokenToPath(+0x14, 0, 0, 3) in place, +4 = SetControlPostStatus("NONE", path) @18003c300: 1 if the file exists, else 9 for a NONE
   name or one starting "NONE", else 8; NONE entries left out unless this +0x140 & 0x80 (not modelled: clear)) then GetRecordFromPost
   @180038950: the first whose path matches POST over strlen(POST) (_mbsnicmp); none -> zeroed, +0x14 = POST, +4 = 0 */
static void post_record(const CtrlDef *fd, int ctype, const char *post, const CtrlWriteEnv *e, uint8_t pr[0x21c]) {
    size_t L = strlen(post);
    for (int i = 0; fd && i < fd->npg; i++) {
        const CtrlRec *c = &fd->pg[i];
        if (c->page != 3 || c->ctype != ctype || c->n < 0x80 + 0x21c) continue;
        uint8_t t[0x21c]; memcpy(t, c->r + 0x80, 0x21c);
        char *path = (char *)t + 0x14;
        token_to_path(path, appdir(e, 3), "%MCAMDIR%");
        int st = exists(e, path, 0) ? 1 : (!is_none(path) && strncasecmp(path, "NONE", 4)) ? 8 : 9;
        if (is_none(path)) continue;
        t[4] = (uint8_t)st; t[5] = (uint8_t)(st >> 8);
        if (!strncasecmp(post, path, L)) { memcpy(pr, t, 0x21c); return; }
    }
    memset(pr, 0, 0x21c);
    bounded_copy((char *)pr + 0x14, post);
}

/* the page bodies (Get* into REC +0x80 over what is there): the in-memory control is the file set F read by ReadEntToControl */
static void page_body(uint8_t *r, int p, const CtrlView *f, const CtrlDef *fd, int ctype, const char *post, int rewrite, const CtrlWriteEnv *e, char *n, size_t nn) {
    const uint8_t *src = f->pg[p]->r;
    if (p == 2) {
        uint8_t fc[0xe50]; memcpy(fc, src + 0x80, 0xe50);
        ctrl_write_file_ctrl(fc, ctype, e, n, nn);
        memcpy(r + 0x80, fc, 0xe50);
    } else if (p == 3) {
        /* WriteControlToDB: this +0x18 = the post (the machine's PostProcFile, TokensToPaths'd: %MCAMDIR% -> AppDir(3));
           memset(this +0x4280, 0, 0x21c), +0x4294 = the post, post id 0 */
        char pp[0x800]; snprintf(pp, sizeof pp, "%s", post ? post : "");
        token_to_path(pp, appdir(e, 3), "%MCAMDIR%");
        if (!rewrite) {
            /* AddPostToDB @180032bb0: GetActivePostFile (+0 = the id 0, +0x14 strcpy_s 0x104) into the zeroed record */
            bounded_copy((char *)r + 0x94, pp);
        } else {
            /* RewriteUpdateEnt case 3 (param_3 0): this +0x4280 = GetRecordFromPost(post), 0x21c bytes over REC +0x80 */
            uint8_t pr[0x21c]; post_record(fd, ctype, pp, e, pr);
            memcpy(r + 0x80, pr, 0x21c);
        }
        /* PathToToken(+0x14, 0, 0, 3) for user type 2 */
        if (e->user_type == 2) path_to_token((char *)r + 0x94, appdir(e, 3), "%MCAMDIR%");
    } else {
        /* the Set* / Get* pair copies the page's structs (ctrl_read.c STRUCTS) */
        int nst; const CtrlStruct *st = ctrl_structs(&nst);
        for (int k = 0; k < nst; k++) if (st[k].page == p && 0x80 + st[k].off + st[k].size <= (int)f->pg[p]->n) memcpy(r + 0x80 + st[k].off, src + 0x80 + st[k].off, (size_t)st[k].size);
        /* RewriteUpdateEnt case 11 with mode 2 (param_4 != 1): ent +0x4ea..+0x52a zeroed (mode 1 copies this +0x14d..) */
        if (p == 11 && rewrite && f->pg[p]->n >= 0x52a) memset(r + 0x4ea, 0, 0x40);
    }
}

static int complete(const CtrlView *v, uint32_t pgmin) {
    for (int p = 0; p < CTRL_NPAGES; p++) if (!v->pg[p] || v->pg[p]->n < pgmin) return 0;
    return v->ctl && v->ctl->n >= 0x128;
}

int ctrl_write_db(const CtrlView *f, const CtrlDef *fd, int ctype, const char *post, const CtrlWriteEnv *e, int32_t first, CtrlOutRec out[13], char *n, size_t nn) {
    memset(out, 0, 13 * sizeof *out);
    if (n && nn) n[0] = 0;
    if (!complete(f, 0xed0)) return 0;
    /* AddBase @180031390 (mode 2): zeroed; GetMainPageManufacturer -> +0x78 (strcpy_s 0x78 of the main page's manufacturer, set from
       the file's control record +0x78 by SetMainPageManufacturer); +0xf0 / +0xf4 = this +0x204 / +0x208 (the file control record's
       +0xf0 / +0xf4: ReadEntToControl of the control record, NOT DECODED - taken from the file) */
    uint8_t *c = rec(&out[0], f->ctl->n, 23, first, e);
    { const char *m = (const char *)f->ctl->r + 0x78; size_t l = strnlen(m, 0x77); memcpy(c + 0x78, m, l); }
    memcpy(c + 0xf0, f->ctl->r + 0xf0, 8);
    /* RewriteLink of the control (sub 0x17, mode 2): +0x6c = its id, +0x70 = the first page, +0x68 = the post id this +0x20c (0),
       +0x74 = the control type (this +0x144 = WriteControlToDB's type); each Add* stores its page id in the control (+0xf8 + 4 page) */
    w32(c + 0x6c, (uint32_t)first); w32(c + 0x70, (uint32_t)(first + 1)); w32(c + 0x68, 0);
    c[0x74] = (uint8_t)ctype; c[0x75] = (uint8_t)(ctype >> 8);
    for (int p = 0; p < CTRL_NPAGES; p++) w32(c + 0xf8 + 4 * p, (uint32_t)(first + 1 + p));
    for (int p = 0; p < CTRL_NPAGES; p++) {
        int32_t id = first + 1 + p;
        uint8_t *r = rec(&out[1 + p], f->pg[p]->n, 24, id, e);
        w32(r + 0x68, (uint32_t)p);
        page_body(r, p, f, fd, ctype, post, 0, e, n, nn);
        /* RewriteLink of a page: +0x74 = the next page (the last: itself), +0x70 = the previous (page 0: the control), +0x6c = post id 0,
           +0x78 = the type */
        w32(r + 0x74, (uint32_t)(p + 1 < CTRL_NPAGES ? id + 1 : id)); w32(r + 0x70, (uint32_t)(id - 1)); w32(r + 0x6c, 0);
        r[0x78] = (uint8_t)ctype; r[0x79] = (uint8_t)(ctype >> 8);
    }
    return 13;
}

int ctrl_rewrite_db(const CtrlView *old, const CtrlView *f, const CtrlDef *fd, int ctype, const char *post, const CtrlWriteEnv *e, CtrlOutRec out[13], char *n, size_t nn) {
    memset(out, 0, 13 * sizeof *out);
    if (n && nn) n[0] = 0;
    if (!complete(f, 0xed0) || !complete(old, 0xed0)) return 0;
    /* the existing control (FindBaseDB): GetMainPageManufacturer -> +0x78, +0xf0 / +0xf4 = this +0x204 / +0x208, RewriteEntControlFileDB */
    uint8_t *c = rec_copy(&out[0], old->ctl, 23, e);
    { const char *m = (const char *)f->ctl->r + 0x78; size_t l = strnlen(m, 0x77); memcpy(c + 0x78, m, l); c[0x78 + l] = 0; }
    memcpy(c + 0xf0, f->ctl->r + 0xf0, 8);
    /* the pages along the chain: RewriteUpdateEnt(page, .., 0, 2) each; all 12 present -> no AddNewData and no RewriteLink */
    for (int p = 0; p < CTRL_NPAGES; p++) {
        uint8_t *r = rec_copy(&out[1 + p], old->pg[p], 24, e);
        page_body(r, p, f, fd, ctype, post, 1, e, n, nn);
    }
    return 13;
}

int ctrl_cfg_load(CtrlWriteEnv *e, CtrlCfgStore *st, const char *path, int u) {
    FILE *f = fopen(path, "rb"); if (!f) return 0;
    char line[2048]; int got = 0;
    while (fgets(line, sizeof line, f)) {
        int item = atoi(line); if (item < 2301 || item > 2457) continue;
        int k = (item - 2301) / 50, slot = (item - 2301) % 50; if (k > 3 || slot > 6) continue;
        char *q = strstr(line, "? "); if (!q) continue; q += 2;
        q[strcspn(q, "\r\n")] = 0;
        static const struct { const char *tok; int id; } T[] = { { "<APP_DIR_SHARED>", 3 }, { "<APP_DIR_INSTALL>", 7 }, { "<APP_DIR_USER>", 4 } };
        char *o = st->v[u][k][slot]; o[0] = 0;
        for (size_t t = 0; t < sizeof T / sizeof *T; t++)
            if (!strncmp(q, T[t].tok, strlen(T[t].tok)) && e->appdir[T[t].id]) { snprintf(o, 0x400, "%s%s", e->appdir[T[t].id], q + strlen(T[t].tok)); break; }
        if (!o[0]) snprintf(o, 0x400, "%s", q);
        e->cfg[u][k][slot] = o; got++;
    }
    fclose(f);
    return got;
}

int32_t ctrl_write_machine(const mdef_machine *m, const CtrlDef *fd, const char *post, const CtrlWriteEnv *e, int32_t first, mdef_saved *out, char *n, size_t nn) {
    int ct = ctrl_mdef_ctrl_type(m);   /* MachTypeToCtrlType @180076420 with NumRotaryAxes (ctrl_mdef.c, CD-4) */
    CtrlView v; ctrl_select_file(fd, ct, post, &v);
    CtrlOutRec r[13];
    if (ctrl_write_db(&v, fd, ct, post, e, first, r, n, nn) != 13) return 0;
    for (int k = 0; k < 13; k++) { mdef_saved_add(out, r[k].sub, r[k].ent, r[k].len, r[k].idn); out->rec[out->n - 1].role = 8; }
    ctrl_out_free(r, 13);
    return first;
}
