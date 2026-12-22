/* mp_out.c - NC output: CPostOutput::OutputVariable @1800dd320, IsModal @1800dbae0, OutputString @1800dc170,
 * OutputUpdate @1800dd110, CommandVariableOutput @1800d9960, OutputToNcOnEob @1800dc620, PadSpacesOnLine @1800ddc30,
 * UpdateVariableOptions @1800deb10, UpdateOnLineOutput @1800dea90, BumpSequenceNumber @1800d9760,
 * BumpWriteCount @1800d9820, AppendEndOfBlock @1800d9660, OutputToNcStream @1800dc9c0, CPostFstrsel::SelectString
 * @18009a2e0, CPostMath::DressedFormattedNumberString @1800bb9a0. Number text comes from mp_fmt.c. */
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <time.h>
#ifdef _WIN32
#include <io.h>
#else
#include <unistd.h>
#endif
#include "mp_int.h"

/* --------------------------------------------------------------- small helpers */
static int V(MpRun *r, const char *name) { return mp_var_find(r, name); }
static double getv(MpRun *r, const char *name) { int i = V(r, name); return i >= 0 ? r->vars[i].v[0] : 0; }
static double *refv(MpRun *r, const char *name) { int i = V(r, name); return i >= 0 ? &r->vars[i].v[0] : NULL; }

const char *mp_out_eol(MpRun *r);
static void line_add(MpRun *r, const char *s, int n)
{
    if (n < 0) n = (int)strlen(s);
    if (r->linelen + n + 1 > r->linecap) { r->linecap = (r->linelen + n + 1) * 2 + 256; r->line = realloc(r->line, r->linecap); }
    memcpy(r->line + r->linelen, s, n); r->linelen += n; r->line[r->linelen] = 0;
}
/* PadSpacesOnLine @1800ddc30: unless the one-shot no_spc$ was output (this+0x1ba), and no_spc$ <> 1, spaces$ <> 0 and the
   line is not empty: append spaces$ blanks (PadStringWithSpacesByLength @18014be90) */
static void pad(MpRun *r)
{
    if (r->nospc_once) { r->nospc_once = 0; return; }
    if (getv(r, "no_spc$") == 1.0) return;
    int sp = (int)getv(r, "spaces$");
    if (sp == 0 || r->linelen == 0) return;
    for (int i = 0; i < sp; i++) line_add(r, " ", 1);
}
static void bump(MpRun *r) { r->writecount++; r->wrote = 1; }     /* BumpWriteCount @1800d9820 + SetPostBlockWrote(1,1) */

static MpFmtCtx fctx(MpRun *r) { MpFmtCtx c; c.round_opt = getv(r, "round_opt$"); return c; }
static int metric(MpRun *r) { return r->is_metric != 0; }   /* CPostComponents +0xe6 (GetIsMetric) */

/* FormattedNumber with the output's format statement: this+0x170 = the variable's fs, else the default (fs 0, this+0x168
   = component +0xe8; CPostOutput::Initialize). The flag passed is !(+0x68 & 4) - NOT DECODED: read-only values are rounded
   the same way here. */
static const MpFs *out_fs(MpRun *r, int var)
{
    int n = r->vars[var].fs;
    if (n != MP_NOFS && n >= MP_FSMIN && n < MP_FSMAX && r->fs[n - MP_FSMIN].defined) return &r->fs[n - MP_FSMIN];
    return &r->fs[0 - MP_FSMIN];
}
double mp_fmt_value(MpRun *r, int var, double v)
{
    MpFmtCtx c = fctx(r);
    return mp_fmt_round(mp_var_fs(r, var), metric(r), v, &c);
}

/* DressedFormattedNumberString @1800bb9a0 (types 900/901, 0x385.., 0x387/0x388 debug, 0x38b prv). Returns the text
   length; *nopad = 1 when the variable has a fmt with an empty prefix or the text is empty (param_5). */
static int dressed(MpRun *r, int code, int var, char *out, size_t n, int *nopad)
{
    MpVar *v = &r->vars[var];
    double val = v->v[0]; int raw = 0; const MpFs *fs = NULL;
    int vfs = v->fs;
    const MpFs *varfs = (vfs != MP_NOFS && vfs >= MP_FSMIN && vfs < MP_FSMAX && r->fs[vfs - MP_FSMIN].defined) ? &r->fs[vfs - MP_FSMIN] : NULL;
    double bug4 = getv(r, "bug4$");
    *nopad = 0; out[0] = 0;
    if (code == EL_VAR_PRV) { val = v->v[1]; fs = varfs; }
    else if (code == EL_VAR_DEBUG || code == EL_VAR_DBGPRV) {
        int p = code == EL_VAR_DBGPRV;
        if (bug4 >= 0) { fs = varfs; val = v->v[p]; }
        else { fs = NULL; raw = 1; val = bug4 == -2.0 ? v->v[p ? 3 : 2] : v->v[p]; }
    } else {                     /* 900 / 901 (and forced types share the dressing) */
        fs = varfs;
        if (!fs) fs = mp_fs_get(r, 1);                      /* NULL fs -> component +0xf8 (fs 1) */
        val = mp_fmt_incr_value(fs, v->v[0], v->v[1]);      /* 'i' incremental: cur - prev */
    }
    if (!fs) fs = mp_fs_get(r, 1);
    char num[128]; MpFmtCtx c = fctx(r);
    mp_fmt_number_ex(fs, metric(r), val, &c, raw ? MP_FMT_RAW : 0, num, sizeof num, NULL, NULL);
    int dbg = code == EL_VAR_DEBUG || code == EL_VAR_DBGPRV;
    size_t k = 0;
    if (v->fmt < 0) {
        /* no fmt: a post's own variable got one from CPostVariable::CheckAndAddDecVariable @180160f70 when it was added -
           CPostFmt::AddAssignment(prefix = name + DAT_18020dc24 " ", suffix = DAT_18020d4db ""), so it is output as
           "name value" (mp.dll: `"TV", tstv, e$` -> `TV tstv 1.`). A predefined one has the label PreDefineVar gave it (the
           fmt made in mp_parse.c from mp_variables.tsv other_names, "mi1$ " / "X"); here only those with none (mtol$:
           mp.dll `*mtol$` -> `.0001`), output without a prefix but in debug (0x387 / 0x388: name + " ") */
        if (dbg || !v->predef) k = snprintf(out, n, "%s ", v->name);
        k += snprintf(out + k, n - k, "%s", num);
    } else {
        MpFmt *f = &r->fmts[v->fmt];
        const char *pre = f->prefix_str >= 0 ? mp_get_str(r, f->prefix_str) : f->prefix ? f->prefix : "";
        if (!*pre) { if (dbg) k = snprintf(out, n, "%s ", v->name); else *nopad = 1; }
        else k = snprintf(out, n, "%s", pre);
        k += snprintf(out + k, n - k, "%s", num);
        const char *suf = f->suffix_str >= 0 ? mp_get_str(r, f->suffix_str) : f->suffix ? f->suffix : "";
        k += snprintf(out + k, n - k, "%s", suf);
    }
    if (k == 0) *nopad = 1;
    return (int)k;
}
int mp_fmt_var_text(MpRun *r, int var, double v, char *out, size_t n, int with_prefix)
{
    double save = r->vars[var].v[0]; r->vars[var].v[0] = v; int np;
    int k = dressed(r, EL_VAR, var, out, n, &np);
    r->vars[var].v[0] = save;
    if (!with_prefix) {
        char num[128]; MpFmtCtx c = fctx(r);
        k = mp_fmt_number_ex(mp_var_fs(r, var), metric(r), v, &c, 0, num, sizeof num, NULL, NULL);
        snprintf(out, n, "%s", num);
    }
    return k;
}

/* ------------------------------------------------- previous-value bookkeeping */
static void upd_push(MpRun *r, int var)
{
    if (r->nupd == r->cupd) { r->cupd = r->cupd ? r->cupd * 2 : 64; r->upd = realloc(r->upd, r->cupd * sizeof(int)); }
    r->upd[r->nupd++] = var;
}
/* UpdateVariableOptions @1800deb10 (no_updprv$ in this+0x1b8; param_3 = deferred) */
static void update_options(MpRun *r, int var, int inc, int deferred)
{
    int nu = (int)getv(r, "no_updprv$");
    if (nu == 0) {
        if (!deferred) {
            if (!(r->vars[var].f68 & 8)) r->vars[var].v[1] = r->vars[var].v[0];
            if (inc < 0) return;
            if (!(r->vars[inc].f68 & 8)) r->vars[inc].v[1] = r->vars[inc].v[0];
        }
    } else if (!deferred) {
        if (nu != 1) return;
    } else if (nu == 2) return;
    upd_push(r, var);
    if (inc >= 0) upd_push(r, inc);
}
/* UpdateOnLineOutput @1800dea90: after a written line every listed variable's previous value = current */
static void update_on_line(MpRun *r)
{
    for (int i = 0; i < r->nupd; i++) { MpVar *v = &r->vars[r->upd[i]]; if (!(v->f68 & 8)) v->v[1] = v->v[0]; }
}

/* IsModal @1800dbae0: one-shot force -> not modal (+flag); delta formats ('d' fs 0x2000 or fmt 0x400) are modal at
   |v| <= 5e-8; others when current == previous */
static int is_modal(MpRun *r, int var, int *forced)
{
    MpVar *v = &r->vars[var];
    if (v->oneshot) { v->oneshot = 0; *forced = 1; return 0; }
    const MpFs *fs = out_fs(r, var);
    MpFmt *f = v->fmt >= 0 ? &r->fmts[v->fmt] : NULL;
    if ((fs->flags & 0x2000) || (f && (f->flags & 0x400))) return fabs(v->v[0]) <= 5e-08;
    if (isnan(v->v[0]) || isnan(v->v[1])) return 0;
    return v->v[0] == v->v[1];
}

/* --------------------------------------------------------- NC streams (OutputToNcStream @1800dc9c0) */
static FILE *stream_for(MpRun *r, int *which)
{
    int so = (int)getv(r, "subout$");
    *which = so;
    if (so >= 1 && so <= 4) {
        if (!r->sub[so]) {
            /* CPostSubFiles::NewSubAuxExtLcc @18014fdc0 (ours: a temporary file): subprg$ / auxprg$ / extprg$ / lccprg$
               2 opens the file with modeNoTruncate (0xb002) and seeks to its end, else creates it empty (0x9002) */
            static const char *const prg[] = {"", "subprg$", "auxprg$", "extprg$", "lccprg$"};
            r->sub[so] = tmpfile();
            if (r->sub[so] && getv(r, prg[so]) == 2.0 && r->subdone[so]) fwrite(r->subdone[so], 1, r->subdone_n[so], r->sub[so]);
            free(r->subdone[so]); r->subdone[so] = NULL; r->subdone_n[so] = 0;
        }
        return r->sub[so];
    }
    return r->nc;
}
/* fclose("file") on a sub / aux / ext / lcc stream (mp_eval_fn.c h_file; which 1..4): the CFile is closed, its text
   kept (ours, in memory) for rbuf / merge / remove. which 0: the NC file (SolveFormulaFile @18008a320 calls the NC CFile's
   Close when it is open): ours keeps writing into the caller's FILE - it is only flushed and marked closed, so that rbuf /
   remove / rename of the NC file name act on it (the Fadal Format_1 4X post's peof$ renumbering: rbuf the NC file, write
   it to the .aux, fclose / remove the NC file, rename the .aux to the NC file - mp_out_remove_stream / mp_out_rename_stream) */
int mp_out_close_stream(MpRun *r, int which)
{
    if (which == 0) { if (r->nc) fflush(r->nc); r->nc_closed = 1; return 1; }
    if (which < 1 || which > 4 || !r->sub[which]) return 0;
    FILE *f = r->sub[which];
    fflush(f); long n = ftell(f); rewind(f);
    free(r->subdone[which]);
    r->subdone[which] = malloc(n > 0 ? (size_t)n + 1 : 1); r->subdone_n[which] = 0;
    if (n > 0) r->subdone_n[which] = fread(r->subdone[which], 1, (size_t)n, f);
    r->subdone[which][r->subdone_n[which]] = 0;
    fclose(f); r->sub[which] = NULL;
    return 1;
}
static const char *sval(MpRun *r, const char *name)
{
    int i = mp_find_str_p(r->p, name);
    return i >= 0 && i < r->nstrs && r->strs[i].val ? r->strs[i].val : "";
}
static void upcase_s(char *s) { for (; *s; s++) if (*s >= 'a' && *s <= 'z') *s -= 32; }
/* the sub / aux / ext / lcc stream whose snameXX$ + sextXX$ holds the base name of PATH (the fclose rule of
   mp_eval_fn.c: CString::Find of the upper-case name); 0 none */
int mp_out_stream_of_path(MpRun *r, const char *path)
{
    const char *base = strrchr(path, '/'), *b2 = strrchr(path, '\\');
    if (b2 && (!base || b2 > base)) base = b2;
    base = base ? base + 1 : path;
    if (!base[0]) return 0;
    char nm[512]; snprintf(nm, sizeof nm, "%s", base); upcase_s(nm);
    static const char *const pairs[5][2] = { {"", ""}, {"snamesub$", "sextsub$"}, {"snameaux$", "sextaux$"},
                                             {"snameext$", "sextext$"}, {"snamelcc$", "sextlcc$"} };
    for (int w = 1; w <= 4; w++) {
        char cand[1024]; snprintf(cand, sizeof cand, "%s%s", sval(r, pairs[w][0]), sval(r, pairs[w][1])); upcase_s(cand);
        if (strstr(cand, nm)) return w;
    }
    return 0;
}
/* PATH names the NC file: the fclose rule (CString::Find of the upper-case name + extension in snamenc$ + sextnc$,
   SolveFormulaFile @18008a320 - the NC file is tested first) */
int mp_out_nc_of_path(MpRun *r, const char *path)
{
    const char *base = strrchr(path, '/'), *b2 = strrchr(path, '\\');
    if (b2 && (!base || b2 > base)) base = b2;
    base = base ? base + 1 : path;
    if (!base[0]) return 0;
    char nm[512], cand[1024]; snprintf(nm, sizeof nm, "%s", base); upcase_s(nm);
    snprintf(cand, sizeof cand, "%s%s", sval(r, "snamenc$"), sval(r, "sextnc$")); upcase_s(cand);
    return strstr(cand, nm) != NULL;
}
/* the text of the NC file written so far (OpenBufferFile reads the file from disk in Mastercam; ours: the caller's FILE,
   opened for update - mp_cli, core_ui post_ops_mp). NULL when it cannot be read back. */
static char *nc_text(MpRun *r, size_t *n)
{
    *n = 0;
    if (!r->nc) return NULL;
    fflush(r->nc); long e = ftell(r->nc);
    if (e < 0 || fseek(r->nc, 0, SEEK_SET)) return NULL;
    char *t = malloc((size_t)e + 1);
    size_t k = e > 0 ? fread(t, 1, (size_t)e, r->nc) : 0;
    clearerr(r->nc); fseek(r->nc, e, SEEK_SET);
    if ((long)k != e) { free(t); return NULL; }
    t[k] = 0; *n = k;
    return t;
}
static int nc_truncate(MpRun *r)
{
    if (!r->nc) return 0;
    fflush(r->nc); if (fseek(r->nc, 0, SEEK_SET)) return 0;
#ifdef _WIN32
    return _chsize(_fileno(r->nc), 0) == 0;
#else
    return ftruncate(fileno(r->nc), 0) == 0;
#endif
}
/* rename("from", "to"): a closed sub / aux / ext / lcc stream onto the NC file name. Mastercam's CRT rename fails when the
   NC file still exists (Windows), else the stream's file becomes the NC file. -1: not this case (the caller renames on disk) */
int mp_out_rename_stream(MpRun *r, const char *from, const char *to)
{
    if (!mp_out_nc_of_path(r, to)) return -1;
    int w = mp_out_stream_of_path(r, from);
    if (w < 1 || w > 4) return -1;
    if (!r->nc_removed) return 0;                                /* the target exists: rename() fails, nothing changes */
    if (r->sub[w]) mp_out_close_stream(r, w);
    if (r->subdone[w] && r->subdone_n[w]) { fwrite(r->subdone[w], 1, r->subdone_n[w], r->nc); fflush(r->nc); }
    free(r->subdone[w]); r->subdone[w] = NULL; r->subdone_n[w] = 0;
    r->nc_removed = 0;
    return 1;
}
/* remove("file") of a closed sub / aux / ext / lcc stream: its text is dropped (ours: the file is not on disk); of the NC
   file: its text is dropped (Mastercam deletes the file; ours: the caller's FILE is emptied - never a file on disk, which in
   the app would be the previous program of that name). returns -1 when PATH is neither */
int mp_out_remove_stream(MpRun *r, const char *path)
{
    if (mp_out_nc_of_path(r, path)) { int ok = nc_truncate(r); if (ok) r->nc_removed = 1; return ok; }
    int w = mp_out_stream_of_path(r, path);
    if (!w || (!r->subdone[w] && !r->sub[w])) return -1;
    if (r->sub[w]) { fclose(r->sub[w]); r->sub[w] = NULL; }
    free(r->subdone[w]); r->subdone[w] = NULL; r->subdone_n[w] = 0;
    return 1;
}
/* CPostRunBuffers::OpenBufferFile @180113e10 -> ConvertTextToBinaryBuffer @1801134a0 (fbuf read flag): the file is
   sbufnameN$ (empty: spathnci$ + snamenci$ + ".txN", ".tx0" for 10); each line (CStdioFile::ReadString, 0x400) with
   CR / LF stripped is one record: a string buffer pads / cuts it to the record size (cut: message 0x2712 flag 0x200),
   a number buffer sscanf's up to 50 numbers and keeps the record size of them. Ours: a closed sub / aux / ext / lcc
   stream of this run is read from memory; any other file from disk (read only). 0 = the file cannot be opened. */
int mp_buf_text_in(MpRun *r, int b)
{
    char nm[32]; snprintf(nm, sizeof nm, "sbufname%d$", b);
    char path[2048]; snprintf(path, sizeof path, "%s", sval(r, nm));
    if (!path[0]) snprintf(path, sizeof path, "%s%s.tx%d", sval(r, "spathnci$"), sval(r, "snamenci$"), b % 10);
    const MpFbufDef *d = NULL;
    for (int i = 0; i < r->p->nfbufs; i++) if (r->p->fbufs[i].num == b) { d = &r->p->fbufs[i]; break; }
    if (!d) return 0;
    int size = (short)(int)d->p[1];
    int isstr = d->p[3] != 0 || d->str;
    char *text = NULL; size_t n = 0;
    int w = mp_out_stream_of_path(r, path);
    if (!w && mp_out_nc_of_path(r, path)) {                     /* the NC file itself (ours: read back from the caller's FILE) */
        text = nc_text(r, &n);
        if (!text) { mp_rt_error(r, 0, "buffer %d: cannot read the NC file back (CPostMessages 0x2712)", b); return 0; }
    }
    else if (w && r->subdone[w]) { text = malloc(r->subdone_n[w] + 1); memcpy(text, r->subdone[w], r->subdone_n[w]); n = r->subdone_n[w]; }
    else if (w && r->sub[w]) {
        FILE *f = r->sub[w]; fflush(f); long e = ftell(f); rewind(f);
        text = malloc(e > 0 ? (size_t)e + 1 : 1); n = e > 0 ? fread(text, 1, (size_t)e, f) : 0; fseek(f, e, SEEK_SET);
    } else {
        FILE *f = fopen(path, "rb");
        if (!f) { mp_rt_error(r, 0, "buffer %d: cannot open %s (CPostMessages 0x2712)", b, path); return 0; }
        fseek(f, 0, SEEK_END); long e = ftell(f); rewind(f);
        text = malloc(e > 0 ? (size_t)e + 1 : 1); n = e > 0 ? fread(text, 1, (size_t)e, f) : 0; fclose(f);
    }
    text[n] = 0;
    for (char *ln = text; *ln;) {
        char *nl = strchr(ln, '\n'); size_t L = nl ? (size_t)(nl - ln) : strlen(ln);
        char line[0x400]; if (L > sizeof line - 1) L = sizeof line - 1;
        memcpy(line, ln, L); line[L] = 0;
        while (L && (line[L - 1] == '\r' || line[L - 1] == '\n')) line[--L] = 0;
        if (isstr) {
            if ((int)L >= size) { mp_rt_error(r, 0, "buffer %d: line longer than the record (CPostMessages 0x2712 0x200)", b); line[size > 0 ? size : 0] = 0; }
            if (r->buf[b].cs <= r->buf[b].ns) { r->buf[b].cs = r->buf[b].ns + 16; r->buf[b].s = realloc(r->buf[b].s, r->buf[b].cs * sizeof(char *)); }
            r->buf[b].s[r->buf[b].ns++] = strdup(line);
        } else {
            double v[50] = {0};
            sscanf(line, "%lf %lf %lf %lf %lf %lf %lf %lf %lf %lf %lf %lf %lf %lf %lf %lf %lf %lf %lf %lf %lf %lf %lf %lf %lf "
                         "%lf %lf %lf %lf %lf %lf %lf %lf %lf %lf %lf %lf %lf %lf %lf %lf %lf %lf %lf %lf %lf %lf %lf %lf %lf",
                   &v[0], &v[1], &v[2], &v[3], &v[4], &v[5], &v[6], &v[7], &v[8], &v[9], &v[10], &v[11], &v[12], &v[13], &v[14],
                   &v[15], &v[16], &v[17], &v[18], &v[19], &v[20], &v[21], &v[22], &v[23], &v[24], &v[25], &v[26], &v[27],
                   &v[28], &v[29], &v[30], &v[31], &v[32], &v[33], &v[34], &v[35], &v[36], &v[37], &v[38], &v[39], &v[40],
                   &v[41], &v[42], &v[43], &v[44], &v[45], &v[46], &v[47], &v[48], &v[49]);
            MpDbuf *db = &r->buf[b].num;
            for (int k = 0; k < size && k < 50; k++) {
                if (db->n >= db->cap) { db->cap = db->cap ? db->cap * 2 : 64; db->v = realloc(db->v, db->cap * sizeof(double)); }
                db->v[db->n++] = v[k];
            }
        }
        if (!nl) break;
        ln = nl + 1;
    }
    free(text);
    return 1;
}
void mp_out_raw(MpRun *r, const char *s)
{
    int which; FILE *f = stream_for(r, &which);
    if (!f) return;
    fputs(s, f);
    static const char *cnt[] = {"nchar$", "nchsub$", "nchaux$", "nchext$", "nchlcc$"};
    double *c = refv(r, cnt[which >= 0 && which <= 4 ? which : 0]); if (c) *c += strlen(s);
}
/* AppendEndOfBlock @1800d9660 */
static void append_eob(MpRun *r)
{
    if (getv(r, "use_alt_eob$") != 0) {
        int i = V(r, "eob$");
        if (i >= 0) {
            char c = (char)(int)r->vars[i].v[0]; line_add(r, &c, 1);
            char c2 = (char)((int)r->vars[i].v[1] & 0xff); if (c2) line_add(r, &c2, 1);
        }
    }
    if (getv(r, "omitcrlf$") == 0) { const char *e = mp_out_eol(r); line_add(r, e, (int)strlen(e)); }   /* this+0x1c0 = DAT_180210aa0 "\r\n" (MpEnv.eol) */
}
/* BumpSequenceNumber @1800d9760 */
static void bump_seq(MpRun *r)
{
    if (!r->seqpending || r->writecount == 0) return;
    double *n = refv(r, "n$");
    if (!n) return;
    *n += getv(r, "seqinc$");
    if (*n > getv(r, "seqmax$")) *n = getv(r, "seqno$");
}
/* OutputToNcOnEob @1800dc620 */
int mp_out_eob(MpRun *r, int forced)
{
    int nonc = (int)getv(r, "no_nc_out$");
    /* OutputToNcOnEob @1800dc620: no_nc_out$ == -1, or 0 with GetOutputNcProbe < 1 and GetOutputNcSubs < 1
       (GetOutputNcProbe = MpRun.out_nc_probe, mp_nciloop_probe.c) */
    int ok = nonc == -1 || (nonc == 0 && r->out_nc_probe < 1 && r->out_nc_subs < 1);
    int wrote = 0;
    if ((r->linelen != 0 || forced) && r->writecount != 0) {
        if (ok) {
            append_eob(r);
            /* NOT DECODED: TranslateNcString (transchr$ translation table) */
            mp_out_raw(r, r->line);
        }
        wrote = 1;
    }
    if (ok || getv(r, "omitseq$") != -1.0) bump_seq(r);
    if (wrote) update_on_line(r);
    r->nupd = 0;
    r->linelen = 0; if (r->line) r->line[0] = 0;
    r->writecount = 0; r->seqpending = 0;
    return wrote;
}

/* ------------------------------------------------- command variables (CommandVariableOutput @1800d9960) */
/* returns 0 = not a command variable, 1 = handled (nothing to append), 2 = text in *out to append */
static int command_var(MpRun *r, int var, char *out, size_t n)
{
    MpVar *v = &r->vars[var];
    out[0] = 0;
    if (!(v->f68 & 0x10)) return 0;
    if (v->fs != MP_NOFS && v->fs != 0) return 0;          /* a format statement makes it a plain numeric output */
    const char *nm = v->name;
    struct tm tmv; memset(&tmv, 0, sizeof tmv); tmv.tm_isdst = -1;
    tmv.tm_mday = r->env.day; tmv.tm_mon = r->env.mon - 1; tmv.tm_year = r->env.year - 1900;
    tmv.tm_hour = r->env.hour; tmv.tm_min = r->env.min; tmv.tm_sec = r->env.sec;
    mktime(&tmv);
    const char *tf = NULL;                                  /* FUN_1800aea00 = strftime on the posting time */
    if (!strcmp(nm, "time$")) tf = "%H:%M";
    else if (!strcmp(nm, "date$")) tf = "%d-%m-%y";
    else if (!strcmp(nm, "day$")) tf = "%d";
    else if (!strcmp(nm, "mon$")) tf = "%b";
    else if (!strcmp(nm, "month$")) tf = "%m";
    else if (!strcmp(nm, "year$")) tf = "%y";
    if (tf) { strftime(out, n, tf, &tmv); bump(r); return 2; }
    if (!strcmp(nm, "no_spc$")) { r->nospc_once = 1; return 1; }
    if (!strcmp(nm, "ex$")) { r->status = 4; return 1; }
    if (!strcmp(nm, "nci_rewind$")) { r->status = 5; return 1; }
    if (!strcmp(nm, "exitpost$")) { r->status = 6; return 1; }
    if (!strcmp(nm, "fleader$")) {
        char c = (char)(int)getv(r, "ldrcode$"); char s[2] = {c, 0};
        for (int i = 0; i < (int)getv(r, "ncldr$"); i++) mp_out_raw(r, s);
        return 2;
    }
    static const char *mrg[] = {"mergesub$", "mergeaux$", "mergeext$", "mergelcc$"};
    static const char *clr[] = {"clearsub$", "clearaux$", "clearext$", "clearlcc$"};
    static const char *nw[] = {"newsub$", "newaux$", "newext$", "newlcc$"};
    for (int i = 0; i < 4; i++) {
        if (!strcmp(nm, mrg[i])) {         /* CPostSubFiles::MergeToNcSubAuxExtLcc: copy the file into the current stream */
            FILE *src = r->sub[i + 1];
            if (!src && r->subdone[i + 1]) {       /* a file closed by fclose(): its text (ours, kept in memory) */
                int which; FILE *dst = stream_for(r, &which);
                if (dst) fwrite(r->subdone[i + 1], 1, r->subdone_n[i + 1], dst);
            }
            if (src) {
                fflush(src); long end = ftell(src); rewind(src);
                char b[4096]; long left = end;
                int which; FILE *dst = stream_for(r, &which);
                while (left > 0) { size_t k = fread(b, 1, left > (long)sizeof b ? sizeof b : (size_t)left, src); if (!k) break;
                                   if (dst && dst != src) fwrite(b, 1, k, dst); left -= (long)k; }
                fseek(src, end, SEEK_SET);
            }
            return 1;
        }
        if (!strcmp(nm, clr[i])) { if (r->sub[i + 1]) { fclose(r->sub[i + 1]); r->sub[i + 1] = NULL; } return 1; }
        if (!strcmp(nm, nw[i])) { if (r->sub[i + 1]) { fclose(r->sub[i + 1]); } r->sub[i + 1] = tmpfile(); return 1; }
    }
    if (r->cmd_hook && r->cmd_hook(r, var)) return 1;      /* comment$, canceldc$, tooltable$, ... (NCI loop) */
    if (mp_run_prm_cmd && mp_run_prm_cmd(r, var)) return 1; /* rd_md$ / rd_cd$ / rd_tlpathgrp$ (mp_run_prm.c) */
    /* NOT DECODED here: c_msng$ / c_mmlt$ (transform subprograms), c_rcc_setup$, probe commands, rd_params$
       (CPostRunMCamInfo::ReadOpInfo), db_*, listtpr$/listrad$, mrg_subfile$, redo_proc$, progname$ */
    return 1;
}

/* ------------------------------------------------- the output elements */
static void out_variable(MpRun *r, MpItem *it)
{
    int var = it->idx; MpVar *v = &r->vars[var];
    int code = it->code, seq = 0;
    char text[512]; text[0] = 0; int nopad = 0;
    int nvar = V(r, "n$"), evar = V(r, "e$");
    /* sequence number n$ */
    if (var == nvar) {
        if (code != EL_VAR && code != EL_VAR_BTICK) seq = 1;
        else if (v->oneshot) { v->oneshot = 0; code = EL_VAR_FORCE; seq = 1; }
        else if (getv(r, "omitseq$") != 1.0) seq = 1;
        else return;
    }
    if (code == EL_VAR || code == EL_VAR_BTICK) {
        const MpFs *fs = out_fs(r, var); MpFmt *f = v->fmt >= 0 ? &r->fmts[v->fmt] : NULL;
        if ((fs->flags & 0x400) || (f && (f->flags & 0x200) && !(f->flags & 0x400))) code = EL_VAR_FORCE;
    }
    int deferred = 0, do_upd = 1;
    MpFmtCtx c = fctx(r);
    switch (code) {
    case EL_VAR: {
        if (var == evar) { if (mp_out_eob(r, 0)) r->wrote = 0; return; }
        int cr = command_var(r, var, text, sizeof text);
        if (cr == 1) return;
        if (cr == 2) { do_upd = 0; goto append; }
        if (v->gformula && (v->f78 & 0x40)) mp_get_var(r, var, 0);               /* GlobalVariable @1800dba80 */
        if (!(v->f68 & 4)) v->v[0] = mp_fmt_round(out_fs(r, var), metric(r), v->v[0], &c);
        int forced = 0, modal = is_modal(r, var, &forced);
        if (!modal || seq) {
            /* NOT DECODED: incremental companion (+0x58) output via OutputVariableIncremental */
            dressed(r, code, var, text, sizeof text, &nopad);
            if (!seq) bump(r);
        }
        break;
    }
    case EL_VAR_FORCE:
        if (var == evar) { bump(r); if (mp_out_eob(r, 1)) r->wrote = 0; return; }
        if (v->gformula && (v->f78 & 0x40)) mp_get_var(r, var, 0);
        if (!(v->f68 & 4)) v->v[0] = mp_fmt_round(out_fs(r, var), metric(r), v->v[0], &c);
        dressed(r, EL_VAR, var, text, sizeof text, &nopad);
        bump(r);
        v->oneshot = 0;
        break;
    case EL_VAR_BTICK: {
        if (var == evar) { if (mp_out_eob(r, 0)) r->wrote = 0; return; }
        if (v->gformula && (v->f78 & 0x40)) mp_get_var(r, var, 0);
        if (!(v->f68 & 4)) v->v[0] = mp_fmt_round(out_fs(r, var), metric(r), v->v[0], &c);
        int forced = 0;
        if (!is_modal(r, var, &forced)) { dressed(r, EL_VAR, var, text, sizeof text, &nopad); if (forced) bump(r); }
        deferred = 1;
        break;
    }
    case EL_VAR_PRV:
        if (v->gformula && (v->f78 & 0x80)) mp_get_var(r, var, 1);
        /* fall through */
    case EL_VAR_DEBUG: case EL_VAR_DBGPRV:
        dressed(r, code, var, text, sizeof text, &nopad);
        bump(r);
        do_upd = 0;
        break;
    default: return;
    }
    if (do_upd) update_options(r, var, v->incvar, deferred);
    /* NOT DECODED: LegacyUpdateOnXr @1800dbb90 (tlchng_aft$ = 0 and +0x68 bit 1: copies the output x/y/z into the
       prv of x$/xr$/xh$ ...) */
append:
    if (text[0] && !nopad) pad(r);
    line_add(r, text, -1);
    if (seq) r->seqpending = 1;
    r->nospc_once = 0;
}

/* CPostFstrsel::SelectString @18009a2e0: select the string by the selector variable's value into the target string;
   returns the selector variable */
static int select_string(MpRun *r, int target, int update_mode)
{
    const MpFstrsel *f = &r->fstrsels[r->strs[target].sel];
    int sv = f->selvar;
    if (r->vars[sv].gformula && (r->vars[sv].f78 & 0x40) && update_mode) mp_get_var(r, sv, 0);
    double d = r->vars[sv].v[(f->flags & 1) ? 1 : 0];
    int sel = (short)(int)d, oor = 0;
    if (f->count >= 0 && f->count <= sel) oor = 1;
    if (sel < 0) {
        if (f->under == 0) oor = 1;
        else if (f->under < 0) { if (getv(r, "ss_underflow$") == 0) oor = 1; }   /* NOT DECODED: the underflow walk */
        else if (sel < -f->under) oor = 1;
    }
    int si = f->base;
    if (!oor) {
        si = f->base + sel;     /* SelectStringGetNext / GetPrev walk the string list in declaration order */
        if (si < 0 || si >= r->nstrs) { oor = 1; si = f->base; }
    }
    if (oor && (f->flags & 2)) mp_set_strv(r, target, "");
    else {
        const char *s = mp_get_str(r, si);
        char *cp = strdup(s); mp_set_strv(r, target, cp); free(cp);
        if (oor) mp_rt_error(r, 0, "string select %s: selector %s = %g out of range", r->strs[target].name, r->vars[sv].name, d);
    }
    return sv;
}

/* updstr() (CPostFormulaSolver::SolveFormulaStringSelect @180091c80, op_updstr): CPostFstrsel::SelectString with update mode 0
   (no global formula solved for the selector); SelectString returns 1 whenever the fstrsel has its strings, also out of range
   (decomp l.86020-86040: the messages, then return 1) - mp_eval_fn.c h_select's hook (it was never defined: updstr selected nothing) */
int mp_fstrsel_update(MpRun *r, int str)
{
    if (str < 0 || str >= r->nstrs || r->strs[str].sel < 0) return 0;
    select_string(r, str, 0);
    return 1;
}

static void out_string(MpRun *r, MpItem *it)
{
    int code = it->code;
    char *text = NULL; const char *lit = NULL; int litlen = -1;
    switch (code) {
    case EL_STR: case EL_STR_FORCE: case EL_STR_BTICK: {
        int s = it->idx;
        if (r->strs[s].gformula) mp_get_str(r, s);
        int selv = -1;
        if (r->strs[s].sel >= 0) selv = select_string(r, s, 2);
        int skip = 0, forced = 0, deferred = 0;
        if (selv >= 0) {
            MpVar *v = &r->vars[selv];
            const MpFs *fs = out_fs(r, selv); MpFmt *f = v->fmt >= 0 ? &r->fmts[v->fmt] : NULL;
            if (f && (f->flags & 0x800)) { if (code == EL_STR_FORCE) forced = 1; }
            else if ((fs->flags & 0x400) || (f && (f->flags & 0x200))) forced = 1;
            else if (code != EL_STR_FORCE) skip = is_modal(r, selv, &forced);
            if (code == EL_STR_BTICK && !forced) deferred = 1;
            update_options(r, selv, -1, deferred);
            if (skip) return;
        }
        lit = mp_get_str(r, s);
        if (!(code == EL_STR_BTICK && !forced) && lit[0]) bump(r);
        break;
    }
    case EL_SQUOTE: lit = it->text; break;                 /* 0x38d: no write count */
    case EL_DQUOTE: case EL_STR_DEBUG: lit = code == EL_DQUOTE ? it->text : mp_get_str(r, it->idx); bump(r); break;
    case EL_ASCII: lit = it->text; litlen = it->textlen; bump(r); break;
    default: return;
    }
    if (lit && (litlen > 0 || (litlen < 0 && lit[0]))) pad(r);
    if (lit) line_add(r, lit, litlen < 0 ? (int)strlen(lit) : litlen);
    r->nospc_once = 0;
    free(text);
}

/* OutputUpdate @1800dd110: '!' updates (round, previous = current), '@' rounds, '!string' re-selects */
static void out_update(MpRun *r, MpItem *it)
{
    MpFmtCtx c = fctx(r);
    if (it->code == EL_VAR_UPD) {
        MpVar *v = &r->vars[it->idx];
        if (v->gformula && (v->f78 & 0x40)) mp_get_var(r, it->idx, 0);
        if (!(v->f68 & 4)) v->v[0] = mp_fmt_round(out_fs(r, it->idx), metric(r), v->v[0], &c);
        if (v->incvar >= 0) {
            MpVar *iv = &r->vars[v->incvar];
            if (!(iv->f68 & 4)) iv->v[0] = v->v[0] - v->v[1];
            if (!(iv->f68 & 8)) iv->v[1] = iv->v[0];
        }
        if (!(v->f68 & 8)) v->v[1] = v->v[0];
        return;
    }
    if (it->code == EL_VAR_RND) {
        MpVar *v = &r->vars[it->idx];
        if (!(v->f68 & 4)) v->v[0] = mp_fmt_round(out_fs(r, it->idx), metric(r), v->v[0], &c);
        return;
    }
    if (it->code == EL_STR_UPD) {
        int s = it->idx;
        if (r->strs[s].gformula) mp_get_str(r, s);
        if (r->strs[s].sel >= 0) select_string(r, s, 1);
    }
}

void mp_out_item(MpRun *r, MpItem *it)
{
    switch (it->code) {
    case EL_VAR: case EL_VAR_FORCE: case EL_VAR_BTICK: case EL_VAR_DEBUG: case EL_VAR_DBGPRV: case EL_VAR_PRV:
        out_variable(r, it); break;
    case EL_VAR_UPD: case EL_VAR_RND: case EL_STR_UPD:
        out_update(r, it); break;
    default:
        out_string(r, it); break;
    }
}
/* hooks used by mp_eval_fn.c */
const char *mp_out_eol(MpRun *r) { return r && r->env.eol ? r->env.eol : "\r\n"; }   /* CPostOutput +0x1c0 = DAT_180210aa0; MpEnv.eol (ours, P3) */
