/* post_text - see post_text.h (decomp/mcpost_parse.c: the CPostText functions named there). */
#include "post_text.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <ctype.h>

int pt_pick_lathe_page(int opcode) {
    unsigned short a = (unsigned short)((short)opcode - 0x3c), b = (unsigned short)((short)opcode - 0xc9);
    return !(a > 0xc && b > 0x23);
}

typedef struct { char **l; int n; } Lines;
static void lines_free(Lines *L) { for (int i = 0; i < L->n; i++) free(L->l[i]); free(L->l); L->l = NULL; L->n = 0; }
/* CMemFile reads of at most 0x2ed chars a line, CPostStringUtil::StripCrLf (the line ends at CR / LF) */
static int lines_load(Lines *L, const char *path) {
    L->l = NULL; L->n = 0;
    FILE *fp = path ? fopen(path, "rb") : NULL; if (!fp) return 0;
    int cap = 0; char buf[0x2ee]; size_t k = 0; int c;
    for (;;) {
        c = fgetc(fp);
        if (c == EOF || c == '\n' || c == '\r') {
            if (c == '\r') { int d = fgetc(fp); if (d != '\n' && d != EOF) ungetc(d, fp); }
            if (c == EOF && k == 0) break;
            buf[k] = 0;
            if (L->n == cap) { cap = cap ? 2 * cap : 4096; char **nl = realloc(L->l, sizeof *nl * cap); if (!nl) break; L->l = nl; }
            L->l[L->n++] = strdup(buf); k = 0;
            if (c == EOF) break;
            continue;
        }
        if (k < 0x2ed) buf[k++] = (char)c;
    }
    fclose(fp); return 1;
}
static int starts(const char *s, const char *p) { return !strncmp(s, p, strlen(p)); }   /* Left(len(p)) == p */

/* ScanForTextInFile: the major header, then the minor one (a "[CTRL_" line first ends the search), then the line whose number
   (atoi up to the '.') is ROW (a "[" line first ends it); ParseTextLine: after "N.", the text, then "//" values */
static int scan_value(const Lines *L, const char *major, const char *minor, int row, int reals, int metric, double *v) {
    int in_major = 0, in_minor = 0;
    for (int i = 0; i < L->n; i++) {
        const char *s = L->l[i];
        if (!in_major) { if (starts(s, major)) in_major = 1; continue; }
        if (in_minor) {
            char num[0x2ee]; size_t k = 0; while (s[k] && s[k] != '.' && k < sizeof num - 1) { num[k] = s[k]; k++; } num[k] = 0;
            if (atoi(num) == row) {
                const char *t = strchr(s, '.'); t = t ? t + 1 : s + strlen(s);
                const char *sep = strstr(t, "//");
                if (!sep) { *v = 0; return 1; }
                char a[0x2ee]; const char *p = sep + 2, *q = strstr(p, "//");
                size_t la = q ? (size_t)(q - p) : strlen(p); if (la > sizeof a - 1) la = sizeof a - 1;
                memcpy(a, p, la); a[la] = 0;
                double inch = strtod(a, NULL), mm = q ? strtod(q + 2, NULL) : strtod("", NULL);
                *v = reals && metric ? mm : inch;
                return 1;
            }
            if (s[0] == '[') return 0;
            continue;
        }
        if (starts(s, minor)) { in_minor = 1; continue; }
        if (starts(s, "[CTRL_")) return 0;
    }
    return 0;
}

int pt_misc_values(int ctrl_type, const char *ctrl_file, const char *pst, int page, int metric, int32_t ints[10], double reals[10],
                   char *err, size_t errn) {
    memset(ints, 0, 10 * sizeof *ints); memset(reals, 0, 10 * sizeof *reals);
    if (page != 0x26) { snprintf(err, errn, "post text page 0x%x (ManageTextMisc) is not ported here", page); return 0; }
    if (ctrl_type != 2 && ctrl_type != 4) return 1;            /* ManageTextMisc_L fills page 0x26 for a lathe / mill-turn control only */
    /* SetControlTypeKey(CtrlDefFile, type, 0x26) */
    const char *type = ctrl_type == 4 ? "CTRL_MT_LATHE" : "CTRL_LATHE";
    char key[0x110] = "";
    {   const char *b = ctrl_file ? ctrl_file : ""; const char *s1 = strrchr(b, '\\'), *s2 = strrchr(b, '/');
        if (s2 > s1) s1 = s2; if (s1) b = s1 + 1;
        snprintf(key, sizeof key, "%s", b); char *dot = strrchr(key, '.'); if (dot) *dot = 0;
        if (!key[0] || !strcasecmp(key, "NONE")) snprintf(key, sizeof key, "DEFAULT");   /* FileNameIsNone */
        for (char *q = key; *q; q++) *q = (char)toupper((unsigned char)*q); }
    char hk[0x140], hd[0x40];
    snprintf(hk, sizeof hk, "[%s|%s]", type, key); snprintf(hd, sizeof hd, "[%s|DEFAULT]", type);
    Lines L; if (!lines_load(&L, pst)) return 1;               /* no post text: every value 0 */
    int fk = 0, fd = 0;                                          /* ScanForMajorHeaderInFile */
    for (int i = 0; i < L.n && !(fk && fd); i++) { if (!fk && starts(L.l[i], hk)) fk = 1; if (!fd && starts(L.l[i], hd)) fd = 1; }
    if (fk || fd) {
        const char *major = fk ? hk : hd;                        /* InitSetMiscTextArrayIx, merge default off */
        for (int i = 0; i < 10; i++) { double v = 0; if (scan_value(&L, major, "[misc integers]", i + 1, 0, metric, &v)) ints[i] = (int32_t)v; }
        for (int i = 0; i < 10; i++) { double v = 0; if (scan_value(&L, major, "[misc reals]", i + 1, 1, metric, &v)) reals[i] = v; }
    }
    lines_free(&L);
    return 1;
}
