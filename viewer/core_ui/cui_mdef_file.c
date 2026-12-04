/* cui_mdef_file.c - the Machine Definition Manager's MdefView (viewer/mdef_view.h) from a machine definition file or from a part's
 * machine group, through mdef-read's reader (viewer/mdef_read.c, formats/machine_def.md) and mdef-control's control reader
 * (viewer/ctrl_read.c, formats/control_def.md). Every value is a field of the records the readers walk, cited below; what is not
 * known is left empty / 0 and listed (formats/machine_def_ui.md 6, MDU-5).
 *
 * Machine record (ASSOC 22, machine_def.md 2.1; ent = object - 0x70): Type +0x68, VTL +0x6c (object +0xdc, CCNCMachine::VTL
 * @18007bce0; the 4 VTL lathes on the disc have 1, the 18 others 0), FromMCExtensions +0x158, control +0x8ac, post +0x9b1,
 * comment +0xdc5 (0x78 chars). DisplayMappedParams: InitFromFile sets 0 (machine_def.md 2.1).
 * Groups (ASSOC 13): the name = CComponentGroup::Name @1800a1830 (object +8 = ent +0x68, object = ent - 0x60 as the MdComponentId
 * at object +0x9d / ent +0xfd), class / type = CComponentGroupParams::Class / Type @1800a3250 / @1800a3b20 (+8 / +0xc = the first
 * parameter list's ent +0x68 / +0x6c), the first component +0xe8; CCNCMachine::InitGroupsFromFile @180058970 gives it the group
 * (CMachineComponent::SetGroup @18008f410: the component and its children).
 * Components (ASSOC 12): the factory type params +0x7c = ent +0xe4 (CMachineComponent::Type), HideInMW object +0x264 = params
 * +0x244 = ent +0x2ac (Params @18008dcf0 = object +0x20; 0 in all 772 ASSOC 12 components on the disc), the chuck's TypeStrID
 * switch UParams +8 = ent +0x510 (CChuckComponent::TypeStrID @180092ef0; 3 in all 50 chucks on the disc). ClassEnt components
 * (ASSOC 38): their Params fields from the archive MdComponent::Serialize @180186b70 writes (mdef_read.c mdef_a38_params: name,
 * type +0x7c, HideInMW +0x244, GeoType +0x248, ...; the 54 on the disc: turrets 303, HideInMW 0, GeoType 0).
 * Posts (mode 1 / a file): CCNCControl::GetPostFilesList @180038680 = the control's list this+0x1e0, filled by
 * GetInternalPostListFromFile @180037360 from the control file (CtrlDefFile; CCNCMachine::InitCtrlFromFile): its page-3 records
 * of the machine's control type (CCNCMachine::MachTypeToCtrlType @180076420; NumRotaryAxes @18006c0b0 = the count of type-5
 * components), "NONE" paths left out - ctrl_read.c ctrl_posts (formats/control_def.md 2). */
#include "core_ui.h"
#include "../mdef_view.h"
#include "../mdef_read.h"
#include "../ctrl_read.h"
#include "../paths.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <time.h>

static int32_t i32(const uint8_t *p) { int32_t v; memcpy(&v, p, 4); return v; }
static void str(char *d, size_t n, const mdef_rec *r, uint32_t off, uint32_t max) {
    d[0] = 0;
    if (off >= r->len) return;
    uint32_t k = r->len - off < max ? r->len - off : max;
    snprintf(d, n, "%.*s", (int)k, (const char *)r->ent + off);
}
/* the component's type: Params +0x7c (ASSOC 12: ent +0xe4; ClassEnt: the archive's, mdef_comp_params) */
static int comp_type_c(const mdef_comp *c) {
    uint8_t p[MDEF_PARAMS_SIZE]; return mdef_comp_params(c, p) ? i32(p + 0x7c) : 0;
}

/* the view of machine M (any record source) */
static void fill(MdefView *v, const mdef_machine *m) {
    const mdef_rec *a = m->mach;
    v->machine_type = m->type;
    v->vtl = m->type == 2 ? a->ent[0x6c] : 0;
    v->from_extensions = a->ent[0x158];
    v->display_mapped = 0;
    v->use_max_lin_feed = a->ent[0x1a0];                  /* the machine record ent = object - 0x70 (machine_def.md 2.1) */
    memcpy(&v->max_lin_feed[0], a->ent + 0x188, 8); memcpy(&v->max_lin_feed[1], a->ent + 0x190, 8);
    str(v->comment, sizeof v->comment, a, 0xdc5, 0x78);
    str(v->ctrl_file, sizeof v->ctrl_file, a, 0x8ac, 0x105);
    str(v->post_file, sizeof v->post_file, a, 0x9b1, 0x105);
    str(v->tool_lib[0], sizeof v->tool_lib[0], a, 0xab6, 0x104); str(v->tool_lib[1], sizeof v->tool_lib[1], a, 0xbbb, 0x104);
    /* the records the pages look up by ent idn (get_assoc_ent_ent_idn): tools (1267, 1228's tree), aggregates and stations
       (1228, 1271, 1272) - copied, the file is freed after the read */
    for (int i = 0; i < m->f->nrec; i++) {
        const mdef_rec *r = &m->f->rec[i];
        if (r->cls != 0x4000 || (r->sub != 3 && r->sub != 8 && r->sub != 16 && r->sub != 17)) continue;
        MdvRec *q = realloc(v->rec, sizeof *v->rec * (size_t)(v->nrec + 1)); if (!q) break; v->rec = q;
        MdvRec *o = &v->rec[v->nrec]; o->ent = malloc(r->len ? r->len : 1); if (!o->ent) break;
        memcpy(o->ent, r->ent, r->len); o->len = r->len; o->sub = r->sub; o->idn = r->idn; v->nrec++;
    }
    v->node = calloc((size_t)(m->ncomp + m->ngrp + 1), sizeof *v->node);
    int *cnode = calloc((size_t)m->ncomp + 1, sizeof *cnode), *gfirst = calloc((size_t)m->ngrp + 1, sizeof *gfirst);
    for (int g = 0; g < m->ngrp; g++) {
        const mdef_rec *r = m->grp[g].grp; MdvNode *n = &v->node[1 + g];
        n->kind = MDV_GROUP; n->parent = -1; n->station = -1;
        n->image = r->len > 0xe4 ? i32(r->ent + 0xe0) : -1;   /* CComponentGroup::ImageIndex @1800a0380: object +0x80 = ent +0xe0 */
        str(n->name, sizeof n->name, r, 0x68, 0x78);
        if (m->grp[g].nparams) { n->grp_class = i32(m->grp[g].params[0]->ent + 0x68); n->grp_type = i32(m->grp[g].params[0]->ent + 0x6c); }
        gfirst[g] = i32(r->ent + 0xe8);
    }
    int nn = 1 + m->ngrp;
    for (int c = 0; c < m->ncomp; c++) {
        const mdef_rec *r = m->comp[c].r;
        MdvNode *n = c == 0 ? &v->node[0] : &v->node[nn];
        cnode[c] = c == 0 ? 0 : nn++;
        n->kind = c == 0 ? MDV_BASE : MDV_COMP; n->station = -1;
        snprintf(n->name, sizeof n->name, "%s", mdef_comp_name(&m->comp[c]));
        uint8_t pr[MDEF_PARAMS_SIZE]; int pok = mdef_comp_params(&m->comp[c], pr);
        n->type = pok ? i32(pr + 0x7c) : 0; n->geo_type = -1; n->image = -1;
        if (pok) {
            n->params = malloc(MDEF_PARAMS_SIZE); if (n->params) memcpy(n->params, pr, MDEF_PARAMS_SIZE);
            n->geo_type = i32(pr + 0x248);                /* GeoType @18008b7c0: Params +0x248 (ASSOC 12 ent +0x2b0; ClassEnt: archived) */
            n->hidden = pr[0x244];                        /* HideInMW: Params +0x244 */
        }
        if (r->sub == 12 && n->type == 106 && r->len > 0x512) { int16_t s; memcpy(&s, r->ent + 0x510, 2); n->variant = s == 1; }
        if (c == 0) { n->parent = -1; continue; }
        int p = m->comp[c].parent;
        n->parent = p >= 0 ? cnode[p] : 0;
        if (p == 0) for (int g = 0; g < m->ngrp; g++) if (gfirst[g] == r->idn) n->parent = 1 + g;   /* the group's first component */
    }
    v->nnode = nn;
    for (int g = 0; g < m->ngrp; g++) {   /* a group's state image: AllCompsAreHidden over the group's components */
        int any = 0, all = 1;
        for (int i = 1 + m->ngrp; i < nn; i++) {
            int k = i; while (k >= 0 && v->node[k].kind == MDV_COMP && v->node[k].parent != 1 + g) k = v->node[k].parent;
            if (k >= 0 && v->node[k].kind == MDV_COMP && v->node[k].parent == 1 + g) { any = 1; all &= v->node[i].hidden != 0; }
        }
        v->node[1 + g].hidden = any && all;
    }
    free(cnode); free(gfirst);
}

/* the control file CCNCMachine::FixPathsAndFiles @180075520 leaves in CtrlDefFile (InitFromDb @180057e30 calls it): mdef-read's
   mdef_ctrl_search (formats/machine_def.md 5 step 3). Ours: only GetDbFileFolder (DB) and the control's own folder are given - the
   product-default folders GetPath(machDefFile) / the default control folder / AppDir(1) are not known here (NULL: skipped); the
   paths are checked on the host (host_path, which also resolves "%MCAMDIR%"). Host path out; "" = not found. */
static int host_exists(const char *p, void *ctx) { (void)ctx; char h[2048]; struct stat st; host_path(p, h, sizeof h); return stat(h, &st) == 0; }
static void find_ctrl(const char *ctrl, const char *db, char *out, size_t n) {
    mdef_env env; memset(&env, 0, sizeof env);
    env.dbfolder = db; env.exists = host_exists;
    char w[2048];
    if (mdef_ctrl_search(ctrl, &env, w, sizeof w)) host_path(w, out, n); else out[0] = 0;
}

/* the control's post list (GetPostFilesList): the control file (find_ctrl from the database folder DB) */
static void fill_posts(MdefView *v, const mdef_machine *m, const char *db) {
    if (!v->ctrl_file[0]) return;
    char h[2048], e[256];
    find_ctrl(v->ctrl_file, db, h, sizeof h);
    if (!h[0]) return;                                    /* not found: the field kept, the list stays unread (posts_known 0) */
    snprintf(v->ctrl_file, sizeof v->ctrl_file, "%s", h); /* found: FixPathsAndFiles writes it (strcpy0) */
    CtrlDef *d = ctrl_open(h, e, sizeof e);
    if (!d) return;
    int nrot = 0;
    for (int c = 0; c < m->ncomp; c++) nrot += comp_type_c(&m->comp[c]) == 5;
    CtrlPost pl[64]; int n = ctrl_posts(d, ctrl_type_of_machine(m->type, nrot), pl, 64); if (n > 64) n = 64;
    v->posts = calloc((size_t)n + 1, sizeof *v->posts); v->post_none = calloc((size_t)n + 1, 1);
    for (int i = 0; i < n; i++) {
        snprintf(v->posts[i], MDV_PATH, "%s", pl[i].path);
        const char *b = pl[i].path; for (const char *q = b; *q; q++) if (*q == '\\' || *q == '/') b = q + 1;
        v->post_none[i] = !strncasecmp(b, "NONE", 4) && (!b[4] || b[4] == '.');   /* FileNameIsNone: ctrl_read.c's rule (ours, control_def.md 3) */
    }
    v->nposts = n; v->posts_known = 1;
    ctrl_free(d);
}

int mdv_from_file(const char *path, MdefView *v, char *err, int errn) {
    static mdef_file f; static mdef_machine m;
    memset(v, 0, sizeof *v);
    if (!mdef_file_load(&f, path, err, (size_t)errn)) return 0;
    if (!mdef_machine_read(&m, &f, 0)) { snprintf(err, (size_t)errn, "%s", m.err); mdef_file_free(&f); return 0; }
    fill(v, &m);
    v->saved = 1; v->locked = 0;                          /* mdIsLocked: the password check NOT DECODED */
    snprintf(v->file, sizeof v->file, "%s", path);
    char db[2048]; snprintf(db, sizeof db, "%s", path);
    char *sl = strrchr(db, '/'); if (sl) sl[1] = 0; else db[0] = 0;
    fill_posts(v, &m, db);                                /* the definition file is the database (OpenMachineDefFile) */
    mdef_file_free(&f);
    return 1;
}

/* mode 0 (Group Properties > Edit 467; NewCNCMachineFromTpGroup): the part's machine records of the group whose op_group +0x1170 =
   MACH (mdef_dump.c's group walk); the title shows the group's name */
int mdv_from_part(const char *part, int mach, const char *group, MdefView *v, char *err, int errn) {
    static mdef_file f; static mdef_machine m;
    memset(v, 0, sizeof *v);
    if (!mdef_part_load(&f, part, err, (size_t)errn)) return 0;
    if (!mdef_machine_read(&m, &f, mach)) { snprintf(err, (size_t)errn, "%s", m.err); mdef_file_free(&f); return 0; }
    fill(v, &m);
    v->saved = 1;
    snprintf(v->group_name, sizeof v->group_name, "%s", group);
    /* the post list: CCNCMachine::InitCtrlFromDb @1800573f0 -> CCNCControl::ReadControlTypePostFromDB @18003a260 reads the part's
       pages, then OpenControlRead(CtrlDefFile) and GetInternalPostListFromFile from that file: the same list as a file's, the control
       file found from the part's folder (GetDbFileFolder) */
    char db[2048]; snprintf(db, sizeof db, "%s", part);
    char *sl = strrchr(db, '/'); if (sl) sl[1] = 0; else db[0] = 0;
    fill_posts(v, &m, db);
    mdef_file_free(&f);
    return 1;
}

/* Machine > Machine Definition (mode 1, MachineDefinitionMgr @0x180105f80): the active machine group's definition file (op_group
   +0x355 = F.grp_mdef), looked up in the part's folder (the database folder) by its file name and then as stored. The answer:
   1 = opened; 0 = no machine group / not found (MSG = the message Mastercam shows: 2291) */
static int ribbon_file(char *p, size_t pn) {
    p[0] = 0;
    if (!F.grp_rec || !F.grp_mdef[0]) return 0;
    char h[2048];
    const char *b = F.grp_mdef; for (const char *q = b; *q; q++) if (*q == '\\' || *q == '/') b = q + 1;
    struct stat st;
    if (F.path[0]) {                                      /* the database folder + the file name (case matched by host_path) */
        char t[2048]; snprintf(t, sizeof t, "%s", F.path); char *s = strrchr(t, '/');
        if (s) { snprintf(s + 1, sizeof t - (size_t)(s + 1 - t), "%s", b); host_path(t, h, sizeof h); if (stat(h, &st) == 0) snprintf(p, pn, "%s", h); }
    }
    if (!p[0]) { host_path(F.grp_mdef, h, sizeof h); if (stat(h, &st) == 0) snprintf(p, pn, "%s", h); }   /* as stored */
    return p[0] != 0;
}
/* the ribbon command's state: 1 = it opens the active group's definition (an active machine group whose file is found and read);
   greyed otherwise - mode 2 (no machine group), the 2291 type chooser and GroupMachineIsHiddenDefault's 2290 are NOT PORTED (MDU-4) */
int md_ribbon_ok(void) {
    /* MDU-4 (user 2026-12-03: greyed until the active group's machine fills the view): the file found AND read by mdef-read's
       reader (mdef_machine_read; the answer cached per path and modification time - the ribbon asks on every update) */
    char p[2048]; if (!ribbon_file(p, sizeof p)) return 0;
    static char cp[2048]; static time_t cm; static int cok;
    struct stat st; if (stat(p, &st) != 0) return 0;
    if (strcmp(cp, p) || cm != st.st_mtime) {
        static mdef_file f; static mdef_machine m; char e[256];
        cok = mdef_file_load(&f, p, e, sizeof e) && mdef_machine_read(&m, &f, 0);
        mdef_file_free(&f);
        snprintf(cp, sizeof cp, "%s", p); cm = st.st_mtime;
    }
    return cok;
}
int md_run_ribbon(char *msg, int msgn) {
    msg[0] = 0;
    if (!F.grp_rec || !F.grp_mdef[0]) { snprintf(msg, (size_t)msgn, "no machine group"); return 0; }   /* mode 2: NOT PORTED */
    char p[2048];
    if (!ribbon_file(p, sizeof p)) {
        snprintf(msg, (size_t)msgn, "The machine definition file: %s for the machine group: %s does not exist. Edit another machine definition?",
                 F.grp_mdef, F.grp_name);                 /* 2291 (title 2286); the type chooser that follows: NOT PORTED */
        return 0;
    }
    MdefView v; char e[256];
    if (!mdv_from_file(p, &v, e, sizeof e)) { snprintf(msg, (size_t)msgn, "%s", e); mdv_free(&v); return 0; }
    md_start(&v, 0);
    return 1;
}
