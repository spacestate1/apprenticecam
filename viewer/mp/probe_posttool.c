/* probe_posttool - see probe_posttool.h. mcprobe.dll (dump ~/mastercam-re/work/probe/dump/mcprobe_all.c; texts mcproberes.dll strings):
 *   CheckForProbeInfo l.1698; RunProbePostProcessDlg l.2201; CPostLog::GetLogAsPlainText @180020180, ReportItemAsPlainText @1800202a0
 *   (one SetHierarchyString = "\t" per depth, blank lines dropped); CPostingEngine::ExtractCSandPrbDBInfo @1800214d0, GetPPTag @180021aa0,
 *   GetPPContinueTag @180021990, JoinContinuedLines @180022b80, JoinLinesNCFile @180022e80, LoadProbingProgram @1800231f0, PostProcess
 *   @180023910, StripFinalNCFile @180024470, StripIdentTags @180024640, StripNC @180024770, ValidatePostOptions @180024a70.
 * Ours: the reason in message 102 is the system's error text (CFileException::GetErrorMessage); the new file keeps the line end the old
 * one's first line has (Mastercam: CStdioFile text mode, always CR LF) and replaces it with one rename. */
#include <ctype.h>
#include <errno.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../platform.h"
#include "../paths.h"
#include "probe_posttool.h"

static int file_exists(const char *p) { FILE *f = p && p[0] ? fopen(p, "rb") : NULL; if (f) fclose(f); return f != NULL; }

/* ---- mcproberes strings */
static const char *const S102 = "Unable to open the file '%s'.\nReason: %s", *const S103 = "The file '%s' does not exist.", *const S104 = "The file '%s' is empty.",
    *const S105 = "Missing '%s' tag.", *const S106 = "Failed to find the Productivity+ program header information.",
    *const S107 = "Failed to find the Productivity+ probe database information.", *const S108 = "Expecting line beginning with '%s' on line number %d.",
    *const S109 = "Expecting line ending with '%s' on line number %d.", *const S115 = "Succeeded.",
    *const S116 = "The NC file does not contain probing information. The file will be un-touched.", *const S117 = "Validating post processor options...",
    *const S119 = "Extracting Productivity+ data...", *const S120 = "Loading Productivity+ data...", *const S121 = "Initializing the Productivity+ post processor...",
    *const S123 = "Error: %s", *const S124 = "Warning: %s", *const S125 = "Stripping final NC file...";

/* ---- CPostLog */
static int log_add(PptLog *l, int parent, int type, const char *fmt, ...) {
    va_list ap; va_start(ap, fmt); int n = vsnprintf(NULL, 0, fmt, ap); va_end(ap);
    char *s = malloc((size_t)n + 1); va_start(ap, fmt); vsnprintf(s, (size_t)n + 1, fmt, ap); va_end(ap);
    l->it = realloc(l->it, sizeof *l->it * (size_t)(l->n + 1));
    l->it[l->n] = (PptItem){ type, parent, s };
    return l->n++;
}
void ppt_log_reset(PptLog *l) { for (int i = 0; i < l->n; i++) free(l->it[i].text); free(l->it); l->it = NULL; l->n = 0; }
int ppt_log_count(const PptLog *l, int type) { int k = 0; for (int i = 0; i < l->n; i++) k += l->it[i].type == type; return k; }
typedef struct { char *s; size_t n, c; } Buf;
static void bput(Buf *b, const char *s, size_t n) {
    if (b->n + n + 1 > b->c) { b->c = (b->n + n + 1) * 2; b->s = realloc(b->s, b->c); }
    memcpy(b->s + b->n, s, n); b->n += n; b->s[b->n] = 0;
}
static void item_text(const PptLog *l, int i, int depth, Buf *b) {
    const PptItem *it = &l->it[i]; char *t; const char *f = it->type == 1 ? S123 : it->type == 2 ? S124 : "%s";
    int n = snprintf(NULL, 0, f, it->text); t = malloc((size_t)n + 1); snprintf(t, (size_t)n + 1, f, it->text);
    if (!depth) { bput(b, t, strlen(t)); bput(b, "\n", 1); }
    else for (char *s = strtok(t, "\n"); s; s = strtok(NULL, "\n")) { for (int k = 0; k < depth; k++) bput(b, "\t", 1); bput(b, s, strlen(s)); bput(b, "\n", 1); }
    free(t);
    for (int k = i + 1; k < l->n; k++) if (l->it[k].parent == i) item_text(l, k, depth + 1, b);
}
char *ppt_log_text(const PptLog *l) {
    Buf b = { 0 }; bput(&b, "", 0);
    for (int i = 0; i < l->n; i++) if (l->it[i].parent < 0) item_text(l, i, 0, &b);
    return b.s;
}

/* ---- the file's lines (CStdioFile::ReadString) */
typedef struct { char **v; int n; int crlf; } Lines;
static void lines_add(Lines *L, const char *s, size_t n) {
    L->v = realloc(L->v, sizeof *L->v * (size_t)(L->n + 1));
    char *t = malloc(n + 1); memcpy(t, s, n); t[n] = 0; L->v[L->n++] = t;
}
static void lines_free(Lines *L) { for (int i = 0; i < L->n; i++) free(L->v[i]); free(L->v); memset(L, 0, sizeof *L); }
static int lines_read(const char *path, Lines *L) {
    memset(L, 0, sizeof *L);
    FILE *f = fopen(path, "rb"); if (!f) return 0;
    Buf b = { 0 }; char t[65536]; size_t k; while ((k = fread(t, 1, sizeof t, f)) > 0) bput(&b, t, k);
    fclose(f);
    for (size_t a = 0; a < b.n; ) {
        char *e = memchr(b.s + a, '\n', b.n - a); size_t end = e ? (size_t)(e - b.s) : b.n, n = end - a;
        if (n && b.s[end - 1] == '\r' && e) { n--; if (!L->n) L->crlf = 1; }
        lines_add(L, b.s + a, n); a = end + 1;
    }
    free(b.s); return 1;
}
static int lines_write(const char *path, const Lines *L, int crlf, PptLog *l) {
    char tmp[1200]; snprintf(tmp, sizeof tmp, "%s.ppp", path);    /* GetTempFilename @180021b70: prefix "ppp" (ours: beside the file) */
    FILE *f = fopen(tmp, "wb");
    if (!f) { log_add(l, -1, 1, S102, tmp, strerror(errno)); return 0; }
    for (int i = 0; i < L->n; i++) fprintf(f, "%s%s", L->v[i], crlf ? "\r\n" : "\n");
    int bad = fflush(f) != 0 || file_sync(f) != 0; if (fclose(f)) bad = 1;
    if (bad || file_replace(tmp, path)) { int e = errno; remove(tmp); log_add(l, -1, 1, S102, path, strerror(e)); return 0; }
    return 1;
}

/* ---- tags */
static char *trim_dup(const char *a, const char *b) {         /* CString::Trim */
    while (a < b && isspace((unsigned char)*a)) a++;
    while (b > a && isspace((unsigned char)b[-1])) b--;
    char *t = malloc((size_t)(b - a) + 1); memcpy(t, a, (size_t)(b - a)); t[b - a] = 0; return t;
}
/* GetPPTag: the trimmed text between the first two "PRB_PST"; NULL = no PRB_PST ("" when the second one is missing: _MCAssert) */
static char *pp_tag(const char *s) {
    const char *a = strstr(s, "PRB_PST"); if (!a) return NULL;
    a += 7; const char *b = strstr(a, "PRB_PST");
    return b ? trim_dup(a, b) : strdup("");
}
static int tag_is(const char *s, const char *want) { char *t = pp_tag(s); int r = t && !strcmp(t, want); free(t); return r; }
/* StripIdentTags: 0 = the error 108 / 109 logged below PARENT */
static char *strip_ident(const char *s, int line, PptLog *l, int parent) {
    const char *a = strstr(s, "PRB_PST");
    if (!a) { log_add(l, parent, 1, S108, "PRB_PST", line); return NULL; }
    a += 7; const char *b = strstr(a, "PRB_PST");
    if (!b) { log_add(l, parent, 1, S109, "PRB_PST", line); return NULL; }
    return trim_dup(a, b);
}

int ppt_check_probe_info(const char *nc) {
    Lines L; if (!lines_read(nc, &L)) return 0;
    int r = 0; for (int i = 0; i < L.n && !r; i++) r = strstr(L.v[i], "PRB_PST") != NULL;
    lines_free(&L); return r;
}

int ppt_validate(const char *nc, const char *renmf, const char *catalogue, PptLog *l) {
    int p = log_add(l, -1, 0, "%s", S117), a = file_exists(nc), b = file_exists(renmf);
    if (!a) log_add(l, p, 1, S103, nc);
    if (!b) log_add(l, p, 1, S103, renmf);
    if (catalogue && catalogue[0] && !file_exists(catalogue)) { log_add(l, p, 1, S103, catalogue); return 0; }
    if (!a || !b) return 0;
    FILE *f = fopen(nc, "rb");
    if (!f) { log_add(l, p, 1, S102, nc, strerror(errno)); return 0; }
    int c = fgetc(f); fclose(f);
    if (c == EOF) { log_add(l, p, 1, S104, nc); return 0; }
    log_add(l, p, 0, "%s", S115); return 1;
}

int ppt_strip_nc(const char *nc, const char *renmf, PptLog *l) {
    ppt_log_reset(l);
    if (!ppt_validate(nc, renmf, "", l)) return 0;
    Lines L, O = { 0 };
    if (!lines_read(nc, &L)) { log_add(l, -1, 1, S102, nc, strerror(errno)); return 0; }
    int p = log_add(l, -1, 0, "%s", S125);
    for (int i = 0; i < L.n; i++) if (!strstr(L.v[i], "PRB_PST")) lines_add(&O, L.v[i], strlen(L.v[i]));
    log_add(l, p, 0, "%s", S115);
    int ok = lines_write(nc, &O, L.crlf, l);
    lines_free(&L); lines_free(&O); return ok;
}

/* JoinLinesNCFile */
static void join_lines(const Lines *L, Lines *O, PptLog *l) {
    int p = log_add(l, -1, 0, "%s", S125);                    /* (Mastercam logs 125 here too) */
    Buf run = { 0 }; bput(&run, "", 0);
    for (int i = 0; i < L->n; i++) {
        const char *s = L->v[i], *c = strstr(s, "PRB_PSTC");
        if (!strstr(s, "PRB_PST") || !c) { lines_add(O, s, strlen(s)); continue; }
        const char *a = c + 8, *b = strstr(a, "PRB_PST"); int more = strstr(a, "PRB_PSTC") != NULL;   /* GetPPContinueTag */
        char *t = b ? trim_dup(a, b) : strdup(""); bput(&run, t, strlen(t)); free(t);
        if (!more) {
            Buf o = { 0 }; bput(&o, "(PRB_PST ", 9); bput(&o, run.s, run.n); bput(&o, " PRB_PST)", 9);
            lines_add(O, o.s, o.n); free(o.s); run.n = 0; run.s[0] = 0;
        }
    }
    free(run.s); log_add(l, p, 0, "%s", S115);
}
int ppt_join(const char *nc, const char *renmf, const char *catalogue, const char *out, PptLog *l) {
    ppt_log_reset(l);
    if (!ppt_validate(nc, renmf, catalogue, l)) return 0;
    Lines L, O = { 0 };
    if (!lines_read(nc, &L)) { log_add(l, -1, 1, S102, nc, strerror(errno)); return 0; }
    join_lines(&L, &O, l);
    int ok = lines_write(out ? out : nc, &O, L.crlf, l);
    lines_free(&L); lines_free(&O); return ok;
}

/* ExtractCSandPrbDBInfo: *UNITS = the header's UnitMode (1 / 2). The CS lines and the database text go to Renishaw's engine: only counted */
static int extract_info(const Lines *L, int *units, PptLog *l) {
    int p = log_add(l, -1, 0, "%s", S119), st = 0, hdr = 0, hdr2 = 0, db = 0, first = 0;
    for (int i = 0; i < L->n; i++) {
        const char *s = L->v[i];
        if (st == 1 || st == 2) {
            char *t = strip_ident(s, i + 1, l, p); if (!t) continue;
            if (st == 1 && !strcmp(t, "PP_END_OF_PROG_HEADER_DATA")) { hdr = hdr2 = 1; st = 0; }
            else if (st == 2 && !strcmp(t, "PP_END_OF_PROBE_DB_DATA")) { db = 1; st = 0; }
            else if (st == 1 && !first) { if (!strcmp(t, "UnitMode=Metric")) *units = 1; else if (!strcmp(t, "UnitMode=Imperial")) *units = 2; first = 1; }
            free(t);
        } else if (!hdr2 || !db) {
            char *t = pp_tag(s); if (!t) continue;
            if (!strcmp(t, "PP_START_OF_PROG_HEADER_DATA")) st = 1; else if (!strcmp(t, "PP_START_OF_PROBE_DB_DATA")) st = 2;
            free(t);
        }
    }
    int ok = 1;
    if (st) { log_add(l, p, 1, S105, st == 1 ? "PP_END_OF_PROG_HEADER_DATA" : "PP_END_OF_PROBE_DB_DATA"); ok = 0; }
    if (hdr && db) { if (ok) log_add(l, p, 0, "%s", S115); }
    else { if (hdr) log_add(l, p, 1, "%s", S107); else if (db) log_add(l, p, 1, "%s", S106); else log_add(l, p, 2, "%s", S116); ok = 0; }
    return ok;
}
/* LoadProbingProgram's reading: the sections' end tags and the operation lines' tags. Each operation's LoadOperation (112) is
   Renishaw's: not run */
static int check_program(const Lines *L, PptLog *l) {
    int p = log_add(l, -1, 0, "%s", S120), st = 0;
    for (int i = 0; i < L->n; i++) {
        const char *s = L->v[i];
        if (st == 0) { if (tag_is(s, "PP_START_OF_NC_OP")) st = 1; else if (tag_is(s, "PP_START_OF_PROBING_OPERATION_DATA")) st = 2; }
        else if (st == 1) { if (tag_is(s, "PP_END_OF_NC_OP")) st = 0; }
        else if (tag_is(s, "PP_END_OF_PROBING_OPERATION_DATA")) st = 0;
        else free(strip_ident(s, i + 1, l, p));
    }
    if (st) { log_add(l, p, 1, S105, st == 1 ? "PP_END_OF_NC_OP" : "PP_END_OF_PROBING_OPERATION_DATA"); return 0; }
    log_add(l, p, 0, "%s", S115); return 1;
}

/* the .RenMF (a text file; PP_ncpNCPostProcessor ncpRenMF.cpp): the version line FUN_1800532d0 (either spelling, "%d.%d.%d"; strings
   5242 / 5240), then "[Section]" lines and "name<blank or tab>value" lines, ';' starts a comment unless written "@;" (FUN_18007ec60;
   names compared without case FUN_180051670). UNITS FUN_180051de0: Metric 1, Imperial 2, else 0. */
int ppt_renmf_read(const char *path, PptRenmf *m, char *err, size_t errn) {
    memset(m, 0, sizeof *m); err[0] = 0;
    Lines L; if (!lines_read(path, &L)) { snprintf(err, errn, S103, path); return 0; }
    static const char *const id[2] = { "Renishaw Machine Definition File Version", "Renishaw Machine Defininition File Version" };
    int vi = -1, k = 0;
    for (k = 0; k < 2 && vi < 0; k++) for (int i = 0; i < L.n; i++) if (strstr(L.v[i], id[k])) { vi = i; break; }
    if (vi < 0) { snprintf(err, errn, "Failed to find version string in the RenMF file. Is this a valid RenMF File?"); lines_free(&L); return 0; }
    const char *first = L.v[0], *v = strstr(first, id[k - 1]);   /* the file's first line with the id taken out */
    if (v) first = v + strlen(id[k - 1]);
    if (sscanf(first, "%d.%d.%d", &m->version[0], &m->version[1], &m->version[2]) != 3) {
        char *t = trim_dup(first, first + strlen(first)); snprintf(err, errn, "Invalid file version format found, '%s'.", t); free(t); lines_free(&L); return 0; }
    int gen = 0;
    for (int i = 0; i < L.n; i++) {
        char *s = L.v[i]; char *c = strchr(s, ';'); if (c && !(c > s && c[-1] == '@')) *c = 0;
        char *t = trim_dup(s, s + strlen(s));
        if (t[0] == '[') { char *e = strchr(t, ']'); if (e) *e = 0; gen = !strcasecmp(t + 1, "General"); }
        else if (gen && t[0]) {
            size_t n = strcspn(t, " \t"); char *val = trim_dup(t + n, t + strlen(t)); t[n] = 0;
            if (!strcasecmp(t, "POSTPROCESSOR") && !m->post[0]) snprintf(m->post, sizeof m->post, "%s", val);
            else if (!strcasecmp(t, "UNITS") && !m->units) m->units = !strcasecmp(val, "Metric") ? 1 : !strcasecmp(val, "Imperial") ? 2 : 0;
            free(val);
        }
        free(t);
    }
    lines_free(&L); return 1;
}

int ppt_process(const char *nc, const char *renmf, const char *catalogue, PptLog *l) {
    ppt_log_reset(l);
    Lines L, O = { 0 }; PptLog jl = { 0 };
    if (!ppt_validate(nc, renmf, catalogue, l)) return 0;
    if (!lines_read(nc, &L)) { log_add(l, -1, 1, S102, nc, strerror(errno)); return 0; }
    join_lines(&L, &O, &jl); ppt_log_reset(&jl);               /* (Process joins the file first; PostProcess starts the log again) */
    int units = 0, ok = extract_info(&O, &units, l) && check_program(&O, l);
    if (ok) {
        int p = log_add(l, -1, 0, "%s", S121); PptRenmf m; char err[1300];
        if (!ppt_renmf_read(renmf, &m, err, sizeof err)) { log_add(l, p, 1, "%s", err); ok = 0; }
        else {
            /* PP_pstPostProcessor (Renishaw string 6082) */
            if (m.units != units) { log_add(l, p, 1, "The probing program's units are not the same as the Machine Definition File's units."); ok = 0; }
            log_add(l, p, 1, "Not available in apprenticeCAM: the final NC file is made by Renishaw's Productivity+ post processor (%s). The NC file was not changed. "
                    "Next: open the Probing Post Tool in your own Mastercam, browse to this file and press Process (not tested with Mastercam yet).",
                    m.post[0] ? m.post : "no POSTPROCESSOR in the machine file");   /* ours */
        }
    }
    lines_free(&L); lines_free(&O); return ok;
}

int ppt_base(char *out, size_t n) {
    char t[1100]; host_path("%MCAMDIR%\\common\\PROBEDATA", t, sizeof t); snprintf(out, n, "%s", t);
    return file_exists(out);
}
static void in_base(const char *rel, char *out, size_t n) { char b[1100]; ppt_base(b, sizeof b); snprintf(out, n, "%s/%s", b, rel); }
void ppt_renmf_initial(int metric, char *out, size_t n) {
    char p[1100], line[1100]; FILE *f = fopen(config_file(p, sizeof p, "probe_post.conf"), "r"); out[0] = 0;
    while (f && fgets(line, sizeof line, f)) { line[strcspn(line, "\r\n")] = 0; if (!strncmp(line, "renmf = ", 8)) snprintf(out, n, "%s", line + 8); }
    if (f) fclose(f);
    if (!out[0]) in_base(metric ? "Default - Metric.RenMF" : "Default - Inch.RenMF", out, n);
}
int ppt_renmf_remember(const char *path) {
    char p[1100]; make_dirs(config_dir()); FILE *f = fopen(config_file(p, sizeof p, "probe_post.conf"), "w"); if (!f) return 0;
    fprintf(f, "renmf = %s\n", path); return fclose(f) == 0;
}
void ppt_catalogue(char *out, size_t n) { in_base("Probe Database/ProbeCatalogue.RenPC", out, n); }
