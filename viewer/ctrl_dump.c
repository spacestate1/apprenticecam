/* ctrl_dump: control definitions (.mcam-control) and the control records parts store (ctrl_read.h, formats/control_def.md)
 *   ctrl_dump FILE                          the control record, the post lists and the page sets of a control file / part
 *   ctrl_dump FILE TYPE [POST]              the decoded fields of a file's set (ctrl_select_file; POST default NONE)
 *   ctrl_dump --part PART                   the decoded fields of each control a part's machines use (ctrl_select_db)
 *   ctrl_dump --compare DIR PART...         the oracle: each machine of each part that names a .mcam-control file found in
 *                                           DIR - that file's set (the part's stored control type, the machine's post)
 *                                           against the part's stored set, field by field (ctrl_compare)
 *   ctrl_dump --write DIR [-q] PART...      the writer (ctrl_write.c): each machine's control records written from the file set
 *                                           against the part's (EXACT, or the differing byte runs; +0x20 / +0x30 not compared)
 *   -q (with --compare): one line per machine */
#include "ctrl_read.h"
#include "ctrl_write.h"
#include <sys/stat.h>
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

static void fields(const CtrlView *v) {
    int nf; const CtrlField *F = ctrl_fields(&nf);
    char s[0x110]; double x;
    for (int i = 0; i < nf; i++) {
        if (!ctrl_field(v, &F[i], &x, s, sizeof s)) { printf("  page %2d +%#05x %-58s (page missing)\n", F[i].page, F[i].off, F[i].name); continue; }
        printf("  page %2d +%#05x %-58s %s\n", F[i].page, F[i].off, F[i].name, s);
    }
}

static void overview(const CtrlDef *d) {
    char m[96];
    for (int i = 0; i < d->nmach; i++) printf("machine id %d type %d control %d file '%s' post '%s'\n", d->mach[i].id, d->mach[i].type, d->mach[i].ctl_id, d->mach[i].ctrl_file, d->mach[i].post);
    for (int i = 0; i < d->nctl; i++) {
        CtrlView v; memset(&v, 0, sizeof v); v.ctl = &d->ctl[i];
        printf("control id %d '%s' first page %d type %d\n", d->ctl[i].id, ctrl_manufacturer(&v, m, sizeof m), d->ctl[i].next, d->ctl[i].ctype);
    }
    for (int t = 0; t <= 4; t++) {
        CtrlPost pl[32]; int np = ctrl_posts(d, t, pl, 32);
        for (int k = 0; k < np && k < 32; k++) printf("post list type %d: id %#x status %d '%s'\n", t, pl[k].id, pl[k].status, pl[k].path);
    }
    for (int i = 0; i < d->npg;) {   /* the sets, in file order */
        int j = i; while (j < d->npg && d->pg[j].post == d->pg[i].post && d->pg[j].ctype == d->pg[i].ctype && (j == i || d->pg[j].page > d->pg[j - 1].page)) j++;
        printf("page set post %#x type %d: %d pages, ids %d..%d\n", d->pg[i].post, d->pg[i].ctype, j - i, d->pg[i].id, d->pg[j - 1].id);
        i = j;
    }
}

typedef struct { int n, quiet; } Cmp;
static void diffcb(void *ud, int page, int off, const char *name, const char *a, const char *b) {
    Cmp *c = ud; c->n++;
    if (!c->quiet) printf("    page %2d +%#05x %-50s file %s | part %s\n", page, off, name, a, b);
}

static const char *base(const char *p) { const char *b = p; for (; *p; p++) if (*p == '\\' || *p == '/') b = p + 1; return b; }

/* ---- --write: the writer's oracle (ctrl_write.c). The host is this install (the user's registry: SharedDir, UserDir, Directory) unless
   overridden; files are looked up on the Windows disc (G_ROOT), each path component without regard to case (NTFS). */
static const char *g_root = "<windows>";
static int ci_resolve(const char *win, char *out, size_t n) {
    char p[2048]; snprintf(p, sizeof p, "%s", win);
    for (char *q = p; *q; q++) if (*q == '\\') *q = '/';
    const char *s = p;
    if (s[0] && s[1] == ':') s += 2;
    snprintf(out, n, "%s", g_root);
    char comp[512];
    while (*s) {
        while (*s == '/') s++;
        if (!*s) break;
        const char *e = strchr(s, '/'); size_t l = e ? (size_t)(e - s) : strlen(s);
        snprintf(comp, sizeof comp, "%.*s", (int)l, s); s += l;
        DIR *d = opendir(out); if (!d) return 0;
        struct dirent *de; int found = 0;
        while ((de = readdir(d))) if (!strcasecmp(de->d_name, comp)) { size_t ol = strlen(out); snprintf(out + ol, n - ol, "/%s", de->d_name); found = 1; break; }
        closedir(d);
        if (!found) return 0;
    }
    return 1;
}
/* the program folder (AppDir 2 / 7) of the install that wrote the parts is not on the disc (only mcamX9 is): a path under it counts as
   existing (the parts keep those paths, so they existed when saved) and is counted */
static const char *g_progdir; static int g_assumed;
static int win_exists(const char *win, int isdir, void *ctx) {
    (void)ctx; char p[2048]; struct stat st;
    if (g_progdir && !strncasecmp(win, g_progdir, strlen(g_progdir)) && !ci_resolve(g_progdir, p, sizeof p)) { g_assumed++; return 1; }
    if (!win[0] || !ci_resolve(win, p, sizeof p) || stat(p, &st)) return 0;
    return isdir ? S_ISDIR(st.st_mode) : S_ISREG(st.st_mode);
}
static int wr_counts[4], wr_mode[2], wr_path[2];
static uint32_t rd32le(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }
static void write_oracle(const char *dir, const char *part, const CtrlWriteEnv *base_env, int quiet) {
    char err[512];
    CtrlDef *d = ctrl_open(part, err, sizeof err); if (!d) return;
    for (int i = 0; i < d->nmach; i++) {
        const char *cf = base(d->mach[i].ctrl_file);
        size_t L = strlen(cf);
        if (L < 13 || strcasecmp(cf + L - 13, ".mcam-control")) continue;
        char path[2048] = ""; DIR *dd = opendir(dir); struct dirent *e;
        while (dd && (e = readdir(dd))) if (!strcasecmp(e->d_name, cf)) { snprintf(path, sizeof path, "%s/%s", dir, e->d_name); break; }
        if (dd) closedir(dd);
        if (!path[0]) continue;
        CtrlDef *f = ctrl_open(path, err, sizeof err); if (!f) continue;
        CtrlView vp, vf; int kp = ctrl_select_db(d, d->mach[i].ctl_id, &vp);
        ctrl_select_file(f, vp.ctype, d->mach[i].post, &vf);
        if (kp != 12 || !vp.ctl) { ctrl_free(f); continue; }
        /* the session values from the part's own control record: colour / level / product / metric */
        CtrlWriteEnv env = *base_env;
        env.color = vp.ctl->r[6]; env.level = (int)(vp.ctl->r[8] | vp.ctl->r[9] << 8); memcpy(env.stamp, vp.ctl->r + 0x48, 7); env.metric = vp.ctl->r[0x4d];
        CtrlOutRec out[13]; char notes[1024];
        /* the save path: a page 3 with a post id was written by the rewrite (GetRecordFromPost); with 0, by AddPostToDB (or a rewrite
           whose post is not in the list) */
        int rw = vp.pg[3] && rd32le(vp.pg[3]->r + 0x80) != 0;
        int n = rw ? ctrl_rewrite_db(&vp, &vf, f, vp.ctype, d->mach[i].post, &env, out, notes, sizeof notes)
                   : ctrl_write_db(&vf, f, vp.ctype, d->mach[i].post, &env, vp.ctl->id, out, notes, sizeof notes);
        wr_mode[rw]++;
        if (!n) { printf("%s\tmachine %d\tSKIP (file set incomplete)\n", part, d->mach[i].id); wr_counts[3]++; ctrl_free(f); continue; }
        int nd = 0; char where[2048] = "";
        for (int k = 0; k < 13; k++) {
            const CtrlRec *s = k ? vp.pg[k - 1] : vp.ctl;
            if (!s || s->n != out[k].len || s->id != out[k].idn) { nd++; size_t l = strlen(where); snprintf(where + l, sizeof where - l, " rec%d:len/id", k); continue; }
            for (uint32_t b = 0; b < s->n; ) {
                /* +0x20 (the file position the database writes) and +0x30 (the save time) are not compared */
                if ((b >= 0x20 && b < 0x28) || (b >= 0x30 && b < 0x34) || s->r[b] == out[k].ent[b]) { b++; continue; }
                uint32_t q = b; while (q < s->n && s->r[q] != out[k].ent[q]) q++;
                nd++; size_t l = strlen(where);
                if (l < sizeof where - 40) snprintf(where + l, sizeof where - l, " %s%d+%#x..%#x", k ? "pg" : "ctl", k ? k - 1 : 0, b, q);
                b = q;
            }
        }
        if (!quiet || nd) printf("%s\tmachine %d\t%s\t%s%s\t%s\n", part, d->mach[i].id, cf, nd ? "DIFF" : "EXACT", rw ? " (rewrite)" : "", where);
        if (notes[0] && !quiet) printf("  notes: %s\n", notes);
        /* the path fields of pages 2 / 3, theirs and ours, each up to its last non-zero byte ('|' = NUL), and where they differ: in the
           string (STR) or only after its NUL (SLACK: the bytes TokenToPath / PathToToken leave, which depend on the host's folders) */
        static const int fo[] = { 0x86, 0x18a, 0x28e, 0x392, 0x496, 0x59a, 0x69e, 0x7a2, 0x8a6, 0x9aa, 0xaae, 0xbb2, 0x94 };
        for (int k = 0; k < 13; k++) {
            const CtrlRec *s = vp.pg[k < 12 ? 2 : 3]; const uint8_t *o = out[k < 12 ? 3 : 4].ent;
            if (!s || memcmp(s->r + fo[k], o + fo[k], 0x104) == 0) continue;
            size_t ls = strnlen((const char *)s->r + fo[k], 0x104);
            int str = strncmp((const char *)s->r + fo[k], (const char *)o + fo[k], 0x104) != 0;
            wr_path[str]++;
            if (getenv("CW_V")) for (int w = 0; w < 2; w++) {
                const uint8_t *q = (w ? o : s->r) + fo[k]; int L = 0x104; while (L > 0 && !q[L - 1]) L--;
                printf("  %s %s %#x: ", str ? "STR  " : "SLACK", w ? "ours" : "part", fo[k]);
                for (int i = 0; i < L; i++) putchar(q[i] ? (q[i] >= 32 && q[i] < 127 ? q[i] : '?') : '|'); printf("\n");
            }
            (void)ls;
        }
        wr_counts[nd ? 1 : 0]++;
        ctrl_out_free(out, 13);
        ctrl_free(f);
    }
    ctrl_free(d);
}

int main(int argc, char **argv) {
    char err[512];
    if (argc >= 3 && !strcmp(argv[1], "--part")) {
        CtrlDef *d = ctrl_open(argv[2], err, sizeof err);
        if (!d) { fprintf(stderr, "%s\n", err); return 1; }
        overview(d);
        for (int i = 0; i < d->nmach; i++) {
            CtrlView v; int k = ctrl_select_db(d, d->mach[i].ctl_id, &v);
            printf("machine %d: control %d, %d pages (%s), type %d\n", d->mach[i].id, d->mach[i].ctl_id, k, v.by_link ? "chain" : "id rule", v.ctype);
            fields(&v);
        }
        ctrl_free(d); return 0;
    }
    if (argc >= 4 && !strcmp(argv[1], "--write")) {
        /* --write DIR [-q] PART...: the control records of each machine written from the file set (ctrl_write_db) against the part's */
        int quiet = 0, a0 = 3; if (!strcmp(argv[3], "-q")) { quiet = 1; a0 = 4; }
        CtrlWriteEnv env; memset(&env, 0, sizeof env);
        /* this install (the user's NTUSER.DAT, SOFTWARE\CNC Software, Inc.\Mastercam 2017: Directory, SharedDir, UserDir) */
        env.appdir[2] = env.appdir[7] = getenv("CW_PROGDIR") ? getenv("CW_PROGDIR") : "C:\\Program Files\\mcam2017\\";
        env.appdir[3] = getenv("CW_SHARED") ? getenv("CW_SHARED") : "C:\\Users\\Public\\Documents\\shared Mcam2017\\";
        env.appdir[4] = getenv("CW_USER") ? getenv("CW_USER") : "C:\\Users\\<user>\\Documents\\my mcam2017\\";
        if (!getenv("CW_NOEXISTS")) env.exists = win_exists;
        g_progdir = env.appdir[7]; env.mcdir = env.appdir[7];   /* MCDir = the registry Directory = the program folder (MD-4b) */
        {   /* the user's configs (UserDir CONFIG\\mcamx.config / mcamxm.config) on the disc */
            char w[1024], u[2048];
            static CtrlCfgStore cs;
            snprintf(w, sizeof w, "%sCONFIG\\mcamx.config", env.appdir[4]); if (ci_resolve(w, u, sizeof u)) ctrl_cfg_load(&env, &cs, u, 0);
            snprintf(w, sizeof w, "%sCONFIG\\mcamxm.config", env.appdir[4]); if (ci_resolve(w, u, sizeof u)) ctrl_cfg_load(&env, &cs, u, 1);
        }
        env.user_type = getenv("CW_USERTYPE") ? atoi(getenv("CW_USERTYPE")) : 2;
        for (int a = a0; a < argc; a++) write_oracle(argv[2], argv[a], &env, quiet);
        printf("written %d machines: %d exact, %d differing, %d skipped (%d new, %d rewritten; %d existence checks under the absent program folder taken as found)\n",
               wr_counts[0] + wr_counts[1], wr_counts[0], wr_counts[1], wr_counts[3], wr_mode[0], wr_mode[1], g_assumed);
        printf("path fields differing: %d in the string, %d only after its NUL\n", wr_path[1], wr_path[0]);
        return 0;
    }
    if (argc >= 4 && !strcmp(argv[1], "--compare")) {
        int quiet = 0, a0 = 3; if (!strcmp(argv[3], "-q")) { quiet = 1; a0 = 4; }
        const char *dir = argv[2];
        int nm = 0, nsame = 0, nmissing = 0;
        for (int a = a0; a < argc; a++) {
            CtrlDef *d = ctrl_open(argv[a], err, sizeof err);
            if (!d) continue;
            for (int i = 0; i < d->nmach; i++) {
                const char *cf = base(d->mach[i].ctrl_file);
                size_t L = strlen(cf);
                if (L < 13 || strcasecmp(cf + L - 13, ".mcam-control")) continue;
                /* the file in DIR (case-insensitive: the disc keeps the names as installed) */
                char path[2048] = ""; DIR *dd = opendir(dir); struct dirent *e;
                while (dd && (e = readdir(dd))) if (!strcasecmp(e->d_name, cf)) { snprintf(path, sizeof path, "%s/%s", dir, e->d_name); break; }
                if (dd) closedir(dd);
                if (!path[0]) { nmissing++; continue; }
                CtrlDef *f = ctrl_open(path, err, sizeof err);
                if (!f) { nmissing++; continue; }
                CtrlView vp, vf; int kp = ctrl_select_db(d, d->mach[i].ctl_id, &vp);
                int kf = ctrl_select_file(f, vp.ctype, d->mach[i].post, &vf);
                Cmp c = { 0, quiet };
                if (!quiet) printf("%s: machine %d type %d -> %s set post %#x type %d (%d pages) vs part %d pages\n", argv[a], d->mach[i].id, d->mach[i].type, cf, vf.post, vf.ctype, kf, kp);
                int nd = ctrl_compare(&vf, &vp, diffcb, &c);
                if (quiet) printf("%s\t%d\t%s\tpost %#x\ttype %d\tdiffs %d\n", argv[a], d->mach[i].id, cf, vf.post, vf.ctype, nd);
                nm++; if (!nd) nsame++;
                ctrl_free(f);
            }
            ctrl_free(d);
        }
        printf("compared %d machines: %d identical, %d with differences; %d naming a control file not in %s\n", nm, nsame, nm - nsame, nmissing, dir);
        return 0;
    }
    if (argc < 2) {
        fprintf(stderr, "usage: ctrl_dump FILE [TYPE [POST]] | --part PART | --compare DIR [-q] PART...\n");
        return 2;
    }
    CtrlDef *d = ctrl_open(argv[1], err, sizeof err);
    if (!d) { fprintf(stderr, "%s\n", err); return 1; }
    if (argc == 2) overview(d);
    else {
        CtrlView v; int k = ctrl_select_file(d, atoi(argv[2]), argc > 3 ? argv[3] : NULL, &v);
        printf("set post %#x type %d: %d pages\n", v.post, v.ctype, k);
        fields(&v);
    }
    ctrl_free(d);
    return 0;
}
