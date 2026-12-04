/* mdef_dump: read Mastercam machine definition files (mdef_read.h) and check mdef_save against parts.
     mdef_dump [-v] FILE...                 the machine of each definition file (one line each; -v: the component tree, groups, combos, paths)
     mdef_dump --oracle [--root DIR] PART [DEF]
         every machine group of PART (op_group +0x1170 machine, +0x355 definition): the definition (DEF, or +0x355 with %MCAMDIR% =
         DIR/Users/Public/Documents/shared Mcam2017 and C: = DIR) read, saved with mdef_save (first id, group id, colour and level the
         part's) and compared record by record with the part's: EXACT, or the differing fields.
     mdef_dump --rewrite PART...            every machine group written back unchanged (mdef_rewrite, MD-3): EQUAL or the fields
   formats/machine_def.md 6. */
#include "mdef_read.h"
#include "ctrl_write.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <dirent.h>
#include <sys/stat.h>
#include <unistd.h>

static int32_t i32(const uint8_t *p) { return (int32_t)((uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24); }
static const char *g_root = "<windows>";

/* a Windows path -> the file under g_root, each component matched without regard to case (NTFS) */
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
static int win_exists(const char *win, void *ctx) { (void)ctx; char p[2048]; struct stat st; return ci_resolve(win, p, sizeof p) && !stat(p, &st) && S_ISREG(st.st_mode); }

/* the user's config (CONFIG/mcamx.config inch, mcamxm.config mm): item KEY with <APP_DIR_SHARED> -> the shared folder */
static const char *g_cfgdir = "<windows>/Users/<user>/Documents/my mcam2017/CONFIG";
static const char *SHARED = "C:\\Users\\Public\\Documents\\shared Mcam2017\\";
static char *cfg(int metric, int key, char *out, size_t n) {
    char p[1200], line[1200]; snprintf(p, sizeof p, "%s/%s", g_cfgdir, metric ? "mcamxm.config" : "mcamx.config");
    FILE *f = fopen(p, "r"); out[0] = 0;
    while (f && fgets(line, sizeof line, f)) {
        char *q = line; while (*q == ' ') q++;
        if (atoi(q) != key || !strchr(q, '?')) continue;
        char *v = strchr(q, '?') + 1; while (*v == ' ') v++;
        for (char *e = v + strlen(v); e > v && (e[-1] == '\n' || e[-1] == '\r' || e[-1] == ' '); ) *--e = 0;
        if (!strncmp(v, "<APP_DIR_SHARED>", 16)) snprintf(out, n, "%s%s", SHARED, v + 16); else snprintf(out, n, "%s", v);
        break;
    }
    if (f) fclose(f);
    return out[0] ? out : NULL;
}
static char *dirof(const char *p, char *out, size_t n) { if (!p) return NULL; snprintf(out, n, "%s", p); char *b = strrchr(out, '\\'); if (b) b[1] = 0; return out; }

static const char *type_name(int t) { return t == 1 ? "mill" : t == 2 ? "lathe" : t == 3 ? "router" : t == 5 ? "wire" : "?"; }

static void dump(const char *path, int verbose) {
    mdef_file f; char err[300]; mdef_machine *m = calloc(1, sizeof *m);
    if (!mdef_file_load(&f, path, err, sizeof err)) { printf("FAIL\t%s\t%s\n", err, path); free(m); return; }
    if (!mdef_machine_read(m, &f, 0)) { printf("FAIL\t%s\t%s\n", m->err, path); mdef_file_free(&f); free(m); return; }
    int n38 = 0; for (int k = 0; k < m->ncomp; k++) n38 += m->comp[k].r->sub == 38;
    int nrec = 0; for (int i = 0; i < f.nrec; i++) nrec += f.rec[i].cls == 0x4000;
    printf("OK\tv%x.%x %s %s\t%d comps (%d ClassEnt) %d groups %d combos\t%d assoc records\t%s\n", f.major, f.minor, f.metric ? "mm" : "inch",
           type_name(m->type), m->ncomp, n38, m->ngrp, m->ncombo, nrec, path);
    if (verbose) {
        const uint8_t *a = m->mach->ent;
        printf("  machine %d: \"%.80s\"\n", m->mach->idn, (const char *)a + 0x6c + 0);
        static const struct { const char *n; int o; } P[] = { { "control", 0x8ac }, { "post", 0x9b1 }, { "tools in", 0xab6 }, { "tools mm", 0xbbb },
            { "material", 0xcc0 }, { "comment", 0xdc5 }, { "inserts in", 0xeac }, { "inserts mm", 0xfb1 }, { "holders in", 0x10b6 }, { "holders mm", 0x11bb } };
        for (unsigned k = 0; k < sizeof P / sizeof *P; k++) printf("  %-10s %.260s\n", P[k].n, (const char *)a + P[k].o);
        for (int k = 0; k < m->ncomp; k++) printf("  %*s%s [%d%s]\n", 2 * m->comp[k].depth, "", mdef_comp_name(&m->comp[k]), m->comp[k].r->idn, m->comp[k].r->sub == 38 ? " ClassEnt" : "");
        for (int g = 0; g < m->ngrp; g++) printf("  group %d \"%.40s\" params %d\n", m->grp[g].grp->idn, (const char *)m->grp[g].grp->ent + 0x68, m->grp[g].nparams);
        for (int c = 0; c < m->ncombo; c++) printf("  combo %d \"%.40s\"\n", m->combo[c].combo->idn, (const char *)m->combo[c].combo->ent + 0x68);
    }
    mdef_file_free(&f); free(m);
}

/* ---- oracle */
typedef struct { int32_t part, ours; } idpair;
static idpair idm[4096]; static int nidm;
static void idmap(int32_t p, int32_t o) { if (p && nidm < 4096) { idm[nidm].part = p; idm[nidm].ours = o; nidm++; } }
static int id_same(int32_t p, int32_t o) { if (!p && !o) return 1; for (int i = 0; i < nidm; i++) if (idm[i].part == p) return idm[i].ours == o; return 0; }
static int is_part_id(int32_t p) { if (!p) return 0; for (int i = 0; i < nidm; i++) if (idm[i].part == p) return 1; return 0; }
static int32_t extras[256]; static int nextra;
static int is_extra(int32_t p) { for (int i = 0; i < nextra; i++) if (extras[i] == p) return 1; return 0; }

static int total_diffs;
static void cmp_rec(const char *what, const uint8_t *p, uint32_t pl, const uint8_t *o, uint32_t ol, char *sum, size_t sn) {
    if (pl != ol) { printf("    %s: length part 0x%x ours 0x%x\n", what, pl, ol); total_diffs++; snprintf(sum + strlen(sum), sn - strlen(sum), "%s:len ", what); return; }
    int printed = 0;
    for (uint32_t k = 0; k < pl; ) {
        if (p[k] == o[k] || (k >= 0x20 && k < 0x28) || (k >= 0x30 && k < 0x34)) { k++; continue; }   /* file position / time: the database's */
        uint32_t a = k & ~3u;
        if (a + 4 <= pl && (is_part_id(i32(p + a)) || is_extra(i32(p + a))) && id_same(i32(p + a), i32(o + a))) { k = a + 4; continue; }
        uint32_t s = k; while (k < pl && p[k] != o[k]) k++;
        uint32_t ae = (k + 3) & ~3u; if (ae > pl) ae = pl;
        const char *note = "";
        if (s >= a && a + 4 <= pl && is_extra(i32(p + a))) note = " (part: a component added in the part)";
        if (printed++ < 12) {
            printf("    %s +0x%x..0x%x part ", what, s, k);
            for (uint32_t q = s; q < k && q < s + 16; q++) printf("%02x", p[q]);
            printf(" ours ");
            for (uint32_t q = s; q < k && q < s + 16; q++) printf("%02x", o[q]);
            printf("%s\n", note);
        }
        total_diffs++;
        char t[64]; snprintf(t, sizeof t, "%s+0x%x ", what, s);
        if (strlen(sum) + strlen(t) < sn) strcat(sum, t);
        (void)ae;
    }
    if (printed > 12) printf("    %s: ... %d differing runs\n", what, printed);
}

static const uint8_t *comp_uid(const mdef_comp *c) { return c->r->sub == 12 ? c->r->ent + 0x280 : c->r->ent + c->a38_uid; }

/* SaveControlToDb for the oracle (MD-2): WriteControlToDB with no stored control (ctrl_write_db) from the control definition the
   machine names, on this install's host (the user's registry folders; files on the Windows disc, the absent program folder as found) */
typedef struct { CtrlWriteEnv env; int ok; char note[300]; } CtlCtx;
static int ctl_exists(const char *win, int isdir, void *ctx) {
    (void)ctx; char p[2048]; struct stat st;
    if (!strncasecmp(win, "C:\\Program Files\\mcam2017\\", 26) && !ci_resolve("C:\\Program Files\\mcam2017", p, sizeof p)) return 1;
    if (!win[0] || !ci_resolve(win, p, sizeof p) || stat(p, &st)) return 0;
    return isdir ? S_ISDIR(st.st_mode) : S_ISREG(st.st_mode);
}
static int32_t ctl_save(void *ctx, const mdef_machine *m, const char *ctrl_path, int32_t *next, mdef_saved *out) {
    CtlCtx *c = ctx; c->ok = 0;
    char cp[0x200], h[2048], err[256]; snprintf(cp, sizeof cp, "%.*s", 0x104, ctrl_path);
    if (!strncasecmp(cp, "%MCAMDIR%", 9)) { char t[0x200]; snprintf(t, sizeof t, "%s%s", SHARED, cp + 9); snprintf(cp, sizeof cp, "%s", t); }
    if (!ci_resolve(cp, h, sizeof h)) { snprintf(c->note, sizeof c->note, "control %s not on the disc", cp); return 0; }
    CtrlDef *fd = ctrl_open(h, err, sizeof err); if (!fd) { snprintf(c->note, sizeof c->note, "control %s: %s", cp, err); return 0; }
    /* the post: the machine's PostProcFile (+0x9b1, the definition's: FixPathsAndFiles' search is the machine record's, section 5) */
    char post[0x106]; snprintf(post, sizeof post, "%.*s", 0x104, ctrl_path + (0x9b1 - 0x8ac));
    int32_t first = *next, id = ctrl_write_machine(m, fd, post, &c->env, first, out, c->note, sizeof c->note);
    ctrl_free(fd);
    if (!id) { if (!c->note[0]) snprintf(c->note, sizeof c->note, "control set incomplete"); return 0; }
    *next = first + 13; c->ok = 1;
    return id;
}

static int oracle_one(const mdef_file *pf, const mdef_machine *pm, const uint8_t *grp, const char *defpath) {
    char err[300], notes[600];
    mdef_file df; mdef_machine *dm = calloc(1, sizeof *dm);
    if (!mdef_file_load(&df, defpath, err, sizeof err)) { printf("  SKIP %s\n", err); free(dm); return -1; }
    if (!mdef_machine_read(dm, &df, 0)) { printf("  SKIP definition: %s\n", dm->err); mdef_file_free(&df); free(dm); return -1; }
    /* the part's records: the first is its data streams record (or the base component) */
    int32_t first = 0;
    const mdef_rec *pds = mdef_find(pf, 29, i32(pm->mach->ent + 0x135c));
    if (!pds) {   /* +0x135c 0: the data streams record stored just before the base component */
        int bi = (int)(pm->comp[0].r - pf->rec);
        for (int q = bi - 1; q >= 0 && q >= bi - 2; q--) if (pf->rec[q].cls == 0x4000 && pf->rec[q].sub == 29) { pds = &pf->rec[q]; printf("    (part: +0x135c is 0; its data streams record %d is the one before the base component)\n", pds->idn); break; }
    }
    first = pds ? pds->idn : pm->comp[0].r->idn - 1;   /* no data streams record: ours is still written (id one before the base) */
    /* the environment of the user's Mastercam (machine_def.md 5): the product's config items of the inch / mm configs */
    mdef_env env = { 0 };
    env.mcamdir = SHARED;
    env.exists = win_exists;
    int prod = dm->type == 2 ? 1 : dm->type == 3 ? 2 : dm->type == 5 ? 3 : 0;   /* ProductType -> the config block 2301 + 50 k */
    static char tl0[1100], tl1[1100], mt[1100], pst[1100], pd[1100], md[1100], mdd[1100], cd[1100], cdd[1100];
    env.dflt_toollib[0] = cfg(0, 2301 + 50 * prod, tl0, sizeof tl0);
    env.dflt_toollib[1] = cfg(1, 2301 + 50 * prod, tl1, sizeof tl1);
    env.dflt_matl = cfg(0, 2304 + 50 * prod, mt, sizeof mt);
    env.post_dir = env.dflt_post_dir = dirof(cfg(0, 2305 + 50 * prod, pst, sizeof pst), pd, sizeof pd);
    env.machdef_dir = dirof(cfg(0, 25000 + (prod == 1 ? 1 : prod == 2 ? 2 : prod == 3 ? 3 : 0), md, sizeof md), mdd, sizeof mdd);
    env.dflt_ctrl_dir = dirof(cfg(0, 2502, cd, sizeof cd), cdd, sizeof cdd);
    /* the insert / holder catalog defaults (machine_def.md 5.2): mastercam.dll InitDefaultFilesAndPaths (@180159350) ->
       CSystemProductFile::InitDefaults (@180159ff0) -> CSystemFile::InitDefaults (@180453b30): MCDir + "<Prod>\\" (0x18086b0f0) +
       "Tools\\" / "Power\\" (0x18086b500) + "<Prod>_Inch" / "<Prod>_mm" (0x18086d580 inserts, 0x18086dda0 holders) + ".lic" / ".lhc"
       (mccore linsert_ctlg_suffix / lholder_ctlg_suffix); the product by PTToIdx (@18015d0b0). PathExists, else ForcePathToCurrentDir:
       the session's current folder, NOT DECODED - no default then */
    static const char *PF[4] = { "Mill", "Lathe", "Router", "Wire" }, *SF[4] = { "Tools", "Tools", "Tools", "Power" };
    static char cat_i[2][600], cat_h[2][600];
    for (int m = 0; m < 2; m++) {
        snprintf(cat_i[m], sizeof cat_i[m], "%s%s\\%s\\%s_%s.lic", SHARED, PF[prod], SF[prod], PF[prod], m ? "mm" : "Inch");
        snprintf(cat_h[m], sizeof cat_h[m], "%s%s\\%s\\%s_%s.lhc", SHARED, PF[prod], SF[prod], PF[prod], m ? "mm" : "Inch");
        env.dflt_insert[m] = win_exists(cat_i[m], NULL) ? cat_i[m] : NULL;
        env.dflt_holder[m] = win_exists(cat_h[m], NULL) ? cat_h[m] : NULL;
    }
    /* the session: colour, level, product and units from the part's first machine record (as the part's colour / level) */
    const uint8_t *s0 = pds ? pds->ent : pm->comp[0].r->ent;
    /* the session's IsMetric() when the group was made (ConvertUnits): the part file's units, unless the part's machine record keeps the
       definition's unconverted Dynamics +0x38 (ent +0x100) - the part's units were changed after the group was made */
    int units = pf->metric;
    if (df.major > 8 && df.metric < 2 && df.metric != pf->metric && pm->mach->len >= 0x108 && dm->mach->len >= 0x108) {
        double pv, dv; memcpy(&pv, pm->mach->ent + 0x100, 8); memcpy(&dv, dm->mach->ent + 0x100, 8);
        if (pv == dv && dv != 0) { units = df.metric; printf("  UNITS part %s, definition %s: the machine keeps the definition's values (made in a %s session)\n",
                                                            pf->metric ? "mm" : "inch", df.metric ? "mm" : "inch", df.metric ? "mm" : "inch"); }
        else printf("  UNITS part %s, definition %s: converted\n", pf->metric ? "mm" : "inch", df.metric ? "mm" : "inch");
    }
    /* +0x4a varies between the group's records (records stored again by a later session): the value most of its components have */
    int pcnt[256] = { 0 }, prodv = s0[0x4a];
    for (int k = 0; k < pm->ncomp; k++) if (++pcnt[pm->comp[k].r->ent[0x4a]] > pcnt[prodv]) prodv = pm->comp[k].r->ent[0x4a];
    mdef_save_opts o = { .first_idn = first, .group_id = i32(grp), .color = pm->comp[0].r->ent[6], .level = i32(pm->comp[0].r->ent + 8), .env = &env,
                         .product = prodv, .metric = s0[0x4d], .units = units };
    /* the control (MD-2): the session's colour / level / stamp as the machine's records */
    static CtlCtx cc; static CtrlCfgStore cs; memset(&cc, 0, sizeof cc);
    cc.env.appdir[2] = cc.env.appdir[7] = "C:\\Program Files\\mcam2017\\"; cc.env.appdir[3] = SHARED; cc.env.appdir[4] = "C:\\Users\\<user>\\Documents\\my mcam2017\\";
    cc.env.mcdir = cc.env.appdir[7];   /* MCDir: the registry Directory (MD-4b) */
    cc.env.exists = ctl_exists; cc.env.user_type = 2; cc.env.color = o.color; cc.env.level = o.level; cc.env.metric = o.metric;
    { uint8_t st[7] = { 0x13, 0x45, (uint8_t)o.product, 1, 5, (uint8_t)o.metric, 0 }; memcpy(cc.env.stamp, st, 7); }
    { char cp[1200], hp[1200]; for (int k = 0; k < 2; k++) { snprintf(cp, sizeof cp, "%s/%s", g_cfgdir, k ? "mcamxm.config" : "mcamx.config"); snprintf(hp, sizeof hp, "%s", cp); ctrl_cfg_load(&cc.env, &cs, hp, k); } }
    if (getenv("MDEF_CONTROL")) { o.save_control = ctl_save; o.control_ctx = &cc; }
    mdef_saved s;
    mdef_save(dm, &o, &s, notes, sizeof notes);
    if (o.save_control && !cc.ok) printf("  CONTROL not written: %s\n", cc.note);
    /* the id map: components by uid, the rest by position */
    nidm = 0; nextra = 0;
    int ok = 1; char sum[4000] = "";
    total_diffs = 0;
    int oi = 0;
    if (s.n && s.rec[0].sub == 29) { if (pds) idmap(pds->idn, s.rec[0].idn); oi = 1; }
    int ours_c0 = oi;
    int nc = 0; while (oi + nc < s.n && s.rec[oi + nc].role == 1) nc++;
    int matched[256] = { 0 };
    for (int k = 0; k < pm->ncomp; k++) {
        int hit = -1;
        for (int j = 0; j < dm->ncomp && j < nc; j++) if (!memcmp(comp_uid(&pm->comp[k]), comp_uid(&dm->comp[j]), 16)) { hit = j; break; }
        if (hit < 0) { extras[nextra++] = pm->comp[k].r->idn; continue; }
        matched[hit] = 1; idmap(pm->comp[k].r->idn, s.rec[ours_c0 + hit].idn);
    }
    int pi = 0, gi = 0;
    for (int i = ours_c0 + nc; i < s.n; i++) {
        mdef_out *r = &s.rec[i];
        if (r->role == 2) { if (gi < pm->ngrp && pi < pm->grp[gi].nparams) idmap(pm->grp[gi].params[pi]->idn, r->idn); pi++; }
        if (r->role == 3) { if (gi < pm->ngrp) idmap(pm->grp[gi].grp->idn, r->idn); gi++; pi = 0; }
    }
    int ci = 0, li = 0;
    for (int i = 0; i < s.n; i++) {
        mdef_out *r = &s.rec[i];
        if (r->role == 4) { while (ci < pm->ncombo && li >= pm->combo[ci].nlists) ci++, li = 0; if (ci < pm->ncombo && pm->combo[ci].lists[li]) idmap(pm->combo[ci].lists[li]->idn, r->idn); li++; }
        if (r->role == 5) { if (ci < pm->ncombo) idmap(pm->combo[ci].combo->idn, r->idn); ci++; li = 0; }
        if (r->role == 6 && pm->combo_list) idmap(pm->combo_list->idn, r->idn);
        if (r->role == 7) idmap(pm->mach->idn, r->idn);
    }
    /* the control: with MDEF_CONTROL the records ctrl_write_db wrote (role 8: the control, then its pages in chain order) map to the
       part's (ctrl_read's chain: control +0x70, each page +0x74); without, the part's control id maps to ours (0) */
    int nctl = 0; for (int i = 0; i < s.n; i++) if (s.rec[i].role == 8) nctl++;
    const mdef_rec *pctl[13] = { 0 };
    if (nctl == 13) {
        pctl[0] = mdef_find(pf, 23, i32(pm->mach->ent + 0xe94));
        for (int k = 1; k < 13 && pctl[k - 1]; k++) { int32_t nx = i32(pctl[k - 1]->ent + (k == 1 ? 0x70 : 0x74)); pctl[k] = mdef_find(pf, 24, nx); }
        for (int i = 0, k = 0; i < s.n; i++) if (s.rec[i].role == 8) { if (pctl[k]) idmap(pctl[k]->idn, s.rec[i].idn); k++; }
    } else idmap(i32(pm->mach->ent + 0xe94), 0);
    /* compare */
    char what[80];
    int nonuid = 0;
    if (pds) cmp_rec("A29", pds->ent, pds->len, s.rec[0].ent, s.rec[0].len, sum, sizeof sum);
    else { printf("    A29: the part has no data streams record (NO_A29)\n"); total_diffs++; strcat(sum, "NO_A29 "); }
    for (int j = 0; j < dm->ncomp && j < nc; j++) {
        if (!matched[j]) { printf("    component %s: not in the part\n", mdef_comp_name(&dm->comp[j])); total_diffs++; continue; }
        for (int k = 0; k < pm->ncomp; k++) if (!memcmp(comp_uid(&pm->comp[k]), comp_uid(&dm->comp[j]), 16)) {
            snprintf(what, sizeof what, "A%d[%s]", dm->comp[j].r->sub, mdef_comp_name(&dm->comp[j]));
            cmp_rec(what, pm->comp[k].r->ent, pm->comp[k].r->len, s.rec[ours_c0 + j].ent, s.rec[ours_c0 + j].len, sum, sizeof sum);
            static const uint8_t z[16]; if (!memcmp(comp_uid(&pm->comp[k]), z, 16)) nonuid++;
            break;
        }
    }
    if (nctl == 13) for (int i = 0, k = 0; i < s.n; i++) if (s.rec[i].role == 8) {
        snprintf(what, sizeof what, k ? "A24[pg%d]" : "A23", k - 1);
        if (!pctl[k]) { printf("    %s: not in the part\n", what); total_diffs++; }
        else cmp_rec(what, pctl[k]->ent, pctl[k]->len, s.rec[i].ent, s.rec[i].len, sum, sizeof sum);
        k++;
    }
    for (int k = 0; k < nextra; k++) for (int q = 0; q < pm->ncomp; q++) if (pm->comp[q].r->idn == extras[k]) printf("    part component %s [%d]: added in the part (not in the definition)\n", mdef_comp_name(&pm->comp[q]), extras[k]);
    gi = 0; pi = 0; ci = 0; li = 0;
    if (pm->ngrp != dm->ngrp) { printf("    groups: part %d ours %d\n", pm->ngrp, dm->ngrp); total_diffs++; }
    if (pm->ncombo != dm->ncombo) { printf("    combos: part %d ours %d\n", pm->ncombo, dm->ncombo); total_diffs++; }
    for (int i = ours_c0 + nc; i < s.n; i++) {
        mdef_out *r = &s.rec[i]; const mdef_rec *p = NULL;
        if (r->role == 2) { if (gi < pm->ngrp && pi < pm->grp[gi].nparams) p = pm->grp[gi].params[pi]; pi++; snprintf(what, sizeof what, "A21[g%d]", gi); }
        else if (r->role == 3) { if (gi < pm->ngrp) p = pm->grp[gi].grp; snprintf(what, sizeof what, "A13[g%d]", gi); gi++; pi = 0; }
        else if (r->role == 4) { while (ci < pm->ncombo && li >= pm->combo[ci].nlists) ci++, li = 0; if (ci < pm->ncombo) p = pm->combo[ci].lists[li]; snprintf(what, sizeof what, "A15[c%d.%d]", ci, li); li++; }
        else if (r->role == 5) { if (ci < pm->ncombo) p = pm->combo[ci].combo; snprintf(what, sizeof what, "A26[c%d]", ci); ci++; li = 0; }
        else if (r->role == 6) { p = pm->combo_list; snprintf(what, sizeof what, "A15[combos]"); }
        else if (r->role == 7) { p = pm->mach; snprintf(what, sizeof what, "A22"); }
        else continue;
        if (!p) { printf("    %s: not in the part\n", what); total_diffs++; continue; }
        cmp_rec(what, p->ent, p->len, r->ent, r->len, sum, sizeof sum);
    }
    /* cause attribution (machine_def.md 6.3): the stamps of the part's records, the part file's version, the definition file's version,
       and every differing path of the machine record in full */
    {
        const uint8_t *pa = pm->mach->ent, *oa = s.rec[s.n - 1].ent;
        printf("  INFO part v%x.%x def v%x.%x stamp A22 %02x%02x%02x%02x%02x%02x comp0 %02x%02x%02x%02x%02x%02x ours %02x%02x%02x%02x%02x%02x\n",
               pf->major, pf->minor, df.major, df.minor, pa[0x48], pa[0x49], pa[0x4a], pa[0x4b], pa[0x4c], pa[0x4d],
               pm->comp[0].r->ent[0x48], pm->comp[0].r->ent[0x49], pm->comp[0].r->ent[0x4a], pm->comp[0].r->ent[0x4b], pm->comp[0].r->ent[0x4c], pm->comp[0].r->ent[0x4d],
               oa[0x48], oa[0x49], oa[0x4a], oa[0x4b], oa[0x4c], oa[0x4d]);
        static const struct { const char *n; int o; } P[] = { { "control", 0x8ac }, { "post", 0x9b1 }, { "tools_in", 0xab6 }, { "tools_mm", 0xbbb },
            { "material", 0xcc0 }, { "comment", 0xdc5 }, { "inserts_in", 0xeac }, { "inserts_mm", 0xfb1 }, { "holders_in", 0x10b6 }, { "holders_mm", 0x11bb } };
        for (unsigned k = 0; k < sizeof P / sizeof *P; k++) {
            int n = P[k].o == 0xdc5 ? 0x78 : 0x105;
            if (pm->mach->len < (uint32_t)(P[k].o + n) || !memcmp(pa + P[k].o, oa + P[k].o, n)) continue;
            int same_str = !strncmp((const char *)pa + P[k].o, (const char *)oa + P[k].o, n);
            printf("  PATH %s%s part \"%.*s\" ours \"%.*s\"\n", P[k].n, same_str ? " (string equal, tail bytes differ)" : "",
                   (int)strnlen((const char *)pa + P[k].o, n), (const char *)pa + P[k].o, (int)strnlen((const char *)oa + P[k].o, n), (const char *)oa + P[k].o);
        }
    }
    ok = total_diffs == 0;
    printf("  %s %d diffs%s%s [%s]\n", ok ? "EXACT" : "DIFF", total_diffs, nonuid ? " (components without uids)" : "", nextra ? " (+part components)" : "", notes);
    printf("  SUMMARY %s\n", sum);
    mdef_saved_free(&s); mdef_file_free(&df); free(dm);
    return ok;
}

static int oracle(const char *part, const char *def) {
    mdef_file pf; char err[300];
    if (!mdef_part_load(&pf, part, err, sizeof err)) { printf("PART FAIL %s\n", err); return 1; }
    /* the op_group block */
    const uint8_t *d = pf.data; int ngr = 0;
    for (int i = 0; i < pf.nrec; i++) {
        const mdef_rec *r = &pf.rec[i];
        if (r->cls != 0x200 || r->len < 0x6a || (r->ent[0x68] | r->ent[0x69] << 8) != 0xf) continue;
        size_t off = r->off + 4 + r->len; uint32_t cnt = (uint32_t)i32(d + off); size_t o = off + 4;
        for (uint32_t k = 0; k < cnt && o + 0x1ae0 <= pf.size; k++) {
            const uint8_t *g = d + o; int32_t nm = i32(g + 0x110);
            o += 0x1ae0 + (nm > 0 ? (size_t)nm * 0x17 : 0);
            int32_t mach = i32(g + 0x1170);
            if (i32(g + 0x10c) != 0 || mach <= 0) continue;
            char mdn[0x106]; memcpy(mdn, g + 0x355, 0x105); mdn[0x105] = 0;
            printf("PART %s group %d \"%s\" machine %d def %s\n", part, i32(g), (const char *)g + 4, mach, mdn);
            ngr++;
            mdef_machine *pm = calloc(1, sizeof *pm);
            if (!mdef_machine_read(pm, &pf, mach)) { printf("  SKIP part machine: %s\n", pm->err); free(pm); continue; }
            char dp[2048];
            if (def) snprintf(dp, sizeof dp, "%s", def);
            else {
                char w[1100];
                if (!strncmp(mdn, "%MCAMDIR%", 9)) snprintf(w, sizeof w, "C:\\Users\\Public\\Documents\\shared Mcam2017\\%s", mdn + 9); else snprintf(w, sizeof w, "%s", mdn);
                if (!ci_resolve(w, dp, sizeof dp)) { printf("  SKIP definition %s not on the disc\n", w); free(pm); continue; }
            }
            printf("  DEF %s\n", dp);
            oracle_one(&pf, pm, g, dp);
            free(pm);
        }
    }
    if (!ngr) printf("PART %s: no machine group\n", part);
    mdef_file_free(&pf);
    return 0;
}

/* --rewrite PART...: every machine group of each part read (mdef_machine_read) and written back unchanged with mdef_rewrite (the
   stored +0x30 times kept): the file EQUAL, or which fields changed (machine_def.md 7) */
static int rw_counts[8];
static void rewrite_part(const char *part) {
    mdef_file pf; char err[300];
    if (!mdef_part_load(&pf, part, err, sizeof err)) { printf("PART FAIL %s\n", err); rw_counts[0]++; return; }
    const uint8_t *d = pf.data; int ngr = 0;
    for (int i = 0; i < pf.nrec; i++) {
        const mdef_rec *r = &pf.rec[i];
        if (r->cls != 0x200 || r->len < 0x6a || (r->ent[0x68] | r->ent[0x69] << 8) != 0xf) continue;
        size_t off = r->off + 4 + r->len; uint32_t cnt = (uint32_t)i32(d + off); size_t o = off + 4;
        for (uint32_t k = 0; k < cnt && o + 0x1ae0 <= pf.size; k++) {
            const uint8_t *g = d + o; int32_t nm = i32(g + 0x110);
            o += 0x1ae0 + (nm > 0 ? (size_t)nm * 0x17 : 0);
            int32_t mach = i32(g + 0x1170);
            if (i32(g + 0x10c) != 0 || mach <= 0) continue;
            ngr++;
            mdef_machine *pm = calloc(1, sizeof *pm);
            if (!mdef_machine_read(pm, &pf, mach)) { printf("GROUP %s %d SKIP %s\n", part, i32(g), pm->err); rw_counts[1]++; free(pm); continue; }
            mdef_rewrite_opts ro = { 0, 1, NULL, NULL }; mdef_saved out; char notes[512];
            mdef_rewrite(pm, &ro, &out, notes, sizeof notes);
            uint8_t *nd; size_t ns;
            if (!mdef_file_patch(&pf, &out, &nd, &ns)) { printf("GROUP %s %d PATCH FAIL\n", part, i32(g)); rw_counts[1]++; }
            else if (!memcmp(nd, pf.data, ns)) {
                /* the stored +0x30 times: a group Mastercam rewrote has the machine, its groups and components at one time, the
                   parameter lists (21) and axis combinations (26) older */
                int32_t tm = i32(pm->mach->ent + 0x30), lo[3] = { 0x7fffffff, 0x7fffffff, 0x7fffffff }, hi[3] = { 0, 0, 0 };
                #define TSPAN(k, r) do { int32_t t_ = i32((r)->ent + 0x30); if (t_ < lo[k]) lo[k] = t_; if (t_ > hi[k]) hi[k] = t_; } while (0)
                for (int q = 0; q < pm->ngrp; q++) { TSPAN(0, pm->grp[q].grp); for (int z = 0; z < pm->grp[q].nparams; z++) TSPAN(2, pm->grp[q].params[z]); }
                for (int q = 0; q < pm->ncomp; q++) TSPAN(1, pm->comp[q].r);
                for (int q = 0; q < pm->ncombo; q++) TSPAN(2, pm->combo[q].combo);
                printf("GROUP %s %d EQUAL (%d records) times: groups %+d..%+d components %+d..%+d lists / combos %+d..%+d from the machine's %s\n", part, i32(g), out.n,
                       lo[0] - tm, hi[0] - tm, lo[1] - tm, hi[1] - tm, lo[2] - tm, hi[2] - tm, notes);
                rw_counts[2]++;
            }
            else {
                /* which fields: the components' machine id (a component saved fresh: 0 there), next / prev / child zeroed, other */
                int nmach = 0, nlink = 0, nother = 0;
                for (int q = 0; q < out.n; q++) {
                    const mdef_out *x = &out.rec[q]; const mdef_rec *s = &pf.rec[x->ref];
                    if (!memcmp(x->ent, s->ent, x->len)) continue;
                    int mo = -1, lo = -1;
                    if (x->sub == 12) { mo = 0x2a8; lo = 0x29c; }
                    else if (x->sub == 38) { const mdef_comp *c = NULL; for (int j = 0; j < pm->ncomp; j++) if (pm->comp[j].r == s) c = &pm->comp[j]; if (c) { mo = c->a38_uid + 0x28; lo = c->a38_uid + 0x1c; } }
                    for (uint32_t b = 0; b < x->len; b++) if (x->ent[b] != s->ent[b]) {
                        if (mo >= 0 && b >= (uint32_t)mo && b < (uint32_t)mo + 4) nmach++;
                        else if (lo >= 0 && b >= (uint32_t)lo && b < (uint32_t)lo + 12) nlink++;
                        else { nother++; printf("  rec %d sub %d byte +0x%x %02x -> %02x\n", s->idn, x->sub, b, s->ent[b], x->ent[b]); }
                        b |= 3;
                    }
                }
                printf("GROUP %s %d DIFF machine-id %d links %d other %d %s\n", part, i32(g), nmach, nlink, nother, notes);
                rw_counts[nother ? 5 : nlink ? 4 : 3]++;
            }
            free(nd); mdef_saved_free(&out); free(pm);
        }
    }
    if (!ngr) rw_counts[6]++;
    mdef_file_free(&pf);
}

int main(int argc, char **argv) {
    int verbose = 0, orc = 0, rw = 0, a = 1;
    for (; a < argc && argv[a][0] == '-'; a++) {
        if (!strcmp(argv[a], "-v")) verbose = 1;
        else if (!strcmp(argv[a], "--oracle")) orc = 1;
        else if (!strcmp(argv[a], "--rewrite")) rw = 1;
        else if (!strcmp(argv[a], "--root") && a + 1 < argc) g_root = argv[++a];
        else { fprintf(stderr, "usage: mdef_dump [-v] FILE... | mdef_dump --oracle [--root DIR] PART [DEF]\n"); return 2; }
    }
    if (orc) return a < argc ? oracle(argv[a], a + 1 < argc ? argv[a + 1] : NULL) : 2;
    if (rw) {
        for (; a < argc; a++) rewrite_part(argv[a]);
        printf("parts unreadable %d, groups skipped %d, EQUAL %d, DIFF machine-id only %d, DIFF links %d, DIFF other %d; parts without a group %d\n",
               rw_counts[0], rw_counts[1], rw_counts[2], rw_counts[3], rw_counts[4], rw_counts[5], rw_counts[6]);
        return 0;
    }
    for (; a < argc; a++) dump(argv[a], verbose);
    return 0;
}
