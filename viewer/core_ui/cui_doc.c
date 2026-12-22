/* cui_doc.c - the document: the part + the .mcamui project sidecar (feats, camops, RP lines), open / save / close, the
   dirty flag, the recent-files list (core_ui.h). Moved from viewer/mcamui.c; comments and citations moved with it. */
#if !defined(_WIN32) && !defined(_GNU_SOURCE)
#define _GNU_SOURCE
#endif
#include <errno.h>
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include "paths.h"
#include "toollib.h"
#include "nci_reverse.h"
#include "cam_postvals.h"
#include "../lathe_comp.h"
#include "core_ui.h"
#include "cad_import.h"
#include "occt_cad.h"
#include "occt_solid.h"
#include "mcam_saveops.h"

#define CP(dst, src) snprintf(dst, sizeof dst, "%s", src)

CuiHooks cui_hooks;
char cam_msg[300];
/* UpdateStatusBarText (mastercam.dll 0x180329cc0, decomp/surfedit2/mc_statustext.c): the main frame's CBCGPStatusBar (frame +0x9bb8,
   FUN_180263090) pane 0 gets the text (SetPaneText(0, text, TRUE), vtable +0x678) only when it differs from the pane's text
   (GetPaneText + Compare). The text stays until the next call. Ours: cui_status (the front end shows it in its status bar's first
   pane; cui_status_gen counts the changes). Where pane 0 sits among the ribbon status bar's X / Y / Z panes is NOT DECODED. */
char cui_status[300]; int cui_status_gen;
void cui_status_text(const char *t) {
    if (!t) t = "";
    if (strcmp(cui_status, t)) { snprintf(cui_status, sizeof cui_status, "%s", t); cui_status_gen++; }
}
/* message boxes go to the front end (mcamui message(): the same 700-byte text) */
/* a message titled with an op's name: a text that starts with the name ("NAME: ...") does not repeat it */
void cui_message_named(const char *title, const char *e) {
    size_t k = strlen(title);
    cui_message(title, "%s", !strncmp(e, title, k) && e[k] == ':' ? e + k + 1 + strspn(e + k + 1, " ") : e);
}
void cui_message(const char *title, const char *fmt, ...) {
    char t[700]; va_list ap; va_start(ap, fmt); vsnprintf(t, sizeof t, fmt, ap); va_end(ap);
    if (cui_hooks.message) cui_hooks.message(title, t); else fprintf(stderr, "%s: %s\n", title, t);
}

#define MAX_CAMOPS 1024                                      /* = the Operations Manager selection size (op_msel) */
CamOp *camops[MAX_CAMOPS]; int ncamops;
char doc_path[1100];          /* project file, "" = not saved yet */
int doc_dirty;                /* operations / tools changed since the last save */
char machine[16] = "Mill";
char recent_files[12][1100]; int nrecent_files;
char cad_doc_name[1100];      /* an imported CAD file: geo_filename = its path with the .mcam extension (DoFileOpen: ensureMCX); "" otherwise */
int file_exists(const char *p) { FILE *f = fopen(p, "rb"); if (f) fclose(f); return f != NULL; }

int ends_with_ci(const char *s, const char *e) { size_t a = strlen(s), b = strlen(e); return a >= b && !strcasecmp(s + a - b, e); }
int is_project_file(const char *p) { return ends_with_ci(p, ".mcamui"); }
int is_part_file(const char *p) {           /* .mcam, .mcx, .mcx-5 .. .mcx-9 (never written) */
    const char *d = strrchr(p, '.'); if (!d) return 0;
    return !strcasecmp(d, ".mcam") || !strncasecmp(d, ".mcx", 4) || !strcasecmp(d, ".emcam");
}

void config_dir_make(char *out, size_t n) { snprintf(out, n, "%s", config_dir()); make_dirs(out); }   /* platform.h */

void recent_load(void) {
    char p[1200], dir[1100]; config_dir_make(dir, sizeof dir); path_join(p, sizeof p, dir, "recent.txt");
    FILE *f = fopen(p, "r"); nrecent_files = 0;
    if (!f) return;
    char line[1100];
    while (nrecent_files < 12 && fgets(line, sizeof line, f)) {
        line[strcspn(line, "\r\n")] = 0;
        if (line[0]) CP(recent_files[nrecent_files++], line);
    }
    fclose(f);
}

void recent_add(const char *path) {
    if (getenv("MCAMUI_SCRIPT")) return;                 /* scripted test runs leave the user's recent list alone */
    char abs[1100]; full_path(path, abs, sizeof abs);
    int i = 0; while (i < nrecent_files && strcmp(recent_files[i], abs)) i++;
    if (i == nrecent_files) i = nrecent_files < 12 ? nrecent_files++ : 11;
    memmove(recent_files + 1, recent_files, i * sizeof recent_files[0]);
    CP(recent_files[0], abs);
    char p[1200], dir[1100]; config_dir_make(dir, sizeof dir); path_join(p, sizeof p, dir, "recent.txt");
    FILE *f = fopen(p, "w"); if (!f) return;
    for (int k = 0; k < nrecent_files; k++) fprintf(f, "%s\n", recent_files[k]);
    fclose(f);
}

void doc_clear_ops(void) {
    cad_doc_name[0] = 0;
    undo_reset(); solids_clear(); planes_clear_user();   /* planes made here (cui_planes.c) */
    dirty_clear_doc();                                     /* stored ops' changed parameters, dialog 977 (cui_dirty.c) */
    tpr_reset();                                           /* TPR-5: the toolpath ops Model Prep moved (cui_tprepoint.c) */
    xf_reset_doc();                                        /* the Transform group / result marks (cui_xform.c) */
    pv_clear();                                            /* Q20: no preview survives the document */
    if (cui_hooks.clear_ops) cui_hooks.clear_ops();        /* mcamui: vf_stop(); cam_mode = 0; show_params = 0; tool_choice = 0; cam_clear_selection() */
    hco_forget(); hst_chsel = 0;                           /* the 2D HST Chain Options dialog (cui_hstchopt.c) with the op it was for */
    /* L-15: the new Lathe Face sheet is modal in Mastercam (edit_lathe_operation 0x1801c7480: a CLTpSheet on its stack run by MFC Ordinal_3916 = DoModal, its result used) - no part closes
       under it; here a script / the app can close the part with it up: it is cancelled as its Cancel does (lface_cancel =
       DeleteListAndDB), so nothing of the closed part stays behind it */
    if (show_lface) lface_cancel();
    for (int i = 0; i < ncamops; i++) cam_op_free(camops[i]);
    ncamops = 0;
}

/* a surface record in the project (ours): "<TAG> a b nbytes" then "SH <hex>" lines of up to 400 bytes; the references to entities
   made here (mcam_surf_ref_offsets) are written as 0x7d00000000000000 + their entity index (their session eptr changes per session) */
static void surf_write(FILE *f, const char *tag, int e, int a, int b) {
    const Surf *sf = &F.surfs[F.ents[e].srf];
    uint8_t *r = malloc(sf->n); memcpy(r, sf->rec, sf->n);
    uint32_t offs[8]; int no = mcam_surf_ref_offsets(r, sf->n, offs);
    for (int k = 0; k < no; k++) { int64_t v; memcpy(&v, r + offs[k], 8);
        for (int q = 0; q < F.nents; q++) if (F.ents[q].created && F.ents[q].septr == v) { v = 0x7d00000000000000LL + q; memcpy(r + offs[k], &v, 8); break; } }
    fprintf(f, "%s %d %d %u\n", tag, a, b, sf->n);
    for (uint32_t o = 0; o < sf->n; o += 400) {
        fputs("SH ", f); for (uint32_t k = o; k < sf->n && k < o + 400; k++) fprintf(f, "%02x", r[k]); fputc('\n', f);
    }
    free(r);
}
static uint8_t *cv_buf; static uint32_t cv_n, cv_at; static int cv_lv, cv_co;   /* the CURVE being read (its SH lines) */
static size_t bh_at; static int bh_i = -1;
static uint8_t *oh_buf; static size_t oh_n, oh_at; static int oh_i = -1;                 /* the SOLIDHIST being read (its OH lines) */                                       /* the OCCSOLID being read (its BH lines) */
/* the OCCSOLID being read is at its end: a damaged one (BH lines lost or changed) is said and left without its shape */
static void bh_done(void) {
    if (bh_i >= 0 && bh_i < F.nsolids && F.solids[bh_i].brep) {
        Solid *S = &F.solids[bh_i];
        if (bh_at != S->brep_n || !occt_brep_readable(S->brep, S->brep_n)) {
            cui_message("Open", "The project file is damaged: solid %s cannot be read back.", S->desc[0] ? S->desc : S->name);
            free(S->brep); S->brep = NULL; S->brep_n = 0;
        }
    }
    bh_i = -1;
}
static uint8_t *sr_buf; static uint32_t sr_n, sr_at; static int sr_a, sr_b, sr_edit;   /* the surface record being read */
static uint8_t *mh_buf; static size_t mh_n, mh_at; static int mh_lv, mh_co, mh_np, mh_mixed;   /* the mesh being read (MESH / MH) */
static void surf_read_done(void) {
    uint32_t offs[8]; int no = mcam_surf_ref_offsets(sr_buf, sr_n, offs);
    for (int k = 0; k < no; k++) { int64_t v; memcpy(&v, sr_buf + offs[k], 8);
        if (v >= 0x7d00000000000000LL && v < 0x7e00000000000000LL) { int q = cam_load_ent_remap((int)(v - 0x7d00000000000000LL)); if (q >= 0 && q < F.nents) { v = F.ents[q].septr; memcpy(sr_buf + offs[k], &v, 8); } } }
    if (sr_edit) {
        for (int i = 0; i < F.nsurfs; i++) if (F.surfs[i].idn == sr_a && F.surfs[i].n == sr_n) { memcpy(F.surfs[i].rec, sr_buf, sr_n); F.surfs[i].edited = 1; break; }
    } else {
        int k = mcam_new_surf(&F, sr_buf, sr_n, sr_a < 0 ? 1 : sr_a, sr_b);
        if (sr_a < 0) mcam_delete_ent(&F, k);
    }
    free(sr_buf); sr_buf = NULL; sr_n = sr_at = 0;
}
/* the project's format (ours: the PROJECT-FORMAT line): 3 = entity indices with the part's dimensions as entities after its meshes
   (E_DIM, mcam_load.c; 2026-11-29) and the dimensions made here as entities (their DIM lines among the GEO lines); 2 = the part's notes
   as entities after its surfaces (E_NOTE, mcam_load.c; 2026-11-05) - read with the indices from the first part dimension on moved up by
   the part's dimension count; 1 / no line = written before, when the entities made here came right after the part's surfaces - read
   with the indices from there on moved up by the part's note count too (cam2d.h cam_load_remap_*) */
#define DOC_FORMAT 3
/* ours: the line style / width / blank and the point style (since 2026-12-16) of the entity written before it */
static void geoattr_write(FILE *f, const Ent *en) {
    int pt = en->type == E_POINT && en->pt_style != 1;
    if (en->ln_style != 1 || en->width != 1 || en->blanked || pt) fprintf(f, "GEOATTR -1 %d %.17g %d %d\n", en->ln_style, en->width, en->blanked, en->pt_style);
}
/* ours: what a tool picked from a .tooldb has beyond its TOOL line (LT-1, mcam_load.h TlLib: the library rows the part save builds the tool's archive
   objects from) - TOOLLIB key=value .., after its TOOL line. Before 2026-12-16 a project dropped them: a part exported after reopening had the tool
   without its library data */
#define LIB_INT(X) X(ver) X(quantity) X(thru_coolant) X(is_catalog) X(nprof) X(nopty) X(has_grade) X(mfr_row) X(is_custom) X(display_type) X(station) X(is_scalable) X(op_class) X(cool_row)
#define LIB_STR(X) X(name) X(catalog) X(location) X(image) X(geom) X(grade_name) X(grade_desc) X(mfr_name) X(mfr_desc)
#define LIB_BIN(X) X(material) X(tooltype) X(source) X(opty) X(grade_id) X(grade_mfr)
static void hex_put(FILE *f, const char *k, const void *v, size_t n) { fprintf(f, " %s=", k); for (size_t i = 0; i < n; i++) fprintf(f, "%02x", ((const uint8_t *)v)[i]); }
static void hex_get(void *v, size_t n, const char *h) {
    if (strspn(h, "0123456789abcdef") != 2 * n || h[2 * n]) return;
    for (size_t i = 0; i < n; i++) { unsigned u; sscanf(h + 2 * i, "%2x", &u); ((uint8_t *)v)[i] = (uint8_t)u; }
}
static void toollib_write_line(FILE *f, const Tool *t) {
    const TlLib *b = &t->lib; if (!b->ok) return;
    fprintf(f, "TOOLLIB");
#define X(k) if (b->k) fprintf(f, " " #k "=%d", b->k);
    LIB_INT(X)
#undef X
#define X(k) if (b->k[0]) hex_put(f, #k, b->k, strlen(b->k));
    LIB_STR(X)
#undef X
#define X(k) hex_put(f, #k, b->k, sizeof b->k);
    LIB_BIN(X)
#undef X
    for (int i = 0; b->cool_row && i < 21; i++) fprintf(f, "%s%d", i ? "," : " cool=", b->cool[i]);
    fprintf(f, " gauge_len=%.17g gauge_dia=%.17g true_len=%.17g stickout=%.17g tl_tip_dia=%.17g", b->gauge_len, b->gauge_dia, t->true_len, t->stickout, t->tl_tip_dia);
    if (t->has_guid) hex_put(f, "guid", t->guid, 16);
    if (t->assembly[0]) hex_put(f, "assembly", t->assembly, strlen(t->assembly));
    fputc('\n', f);
}
static void toollib_read_line(char *line, Tool *t) {
    TlLib *b = &t->lib; memset(b, 0, sizeof *b); b->ok = 1;
    for (char *k = strtok(line, " "); k; k = strtok(NULL, " ")) {
        char *v = strchr(k, '='); if (!v) continue; *v++ = 0; size_t sn = strlen(v) / 2;
#define X(f_) if (!strcmp(k, #f_)) b->f_ = atoi(v);
        LIB_INT(X)
#undef X
#define X(f_) if (!strcmp(k, #f_) && sn < sizeof b->f_) hex_get(b->f_, sn, v);
        LIB_STR(X)
#undef X
#define X(f_) if (!strcmp(k, #f_)) hex_get(b->f_, sizeof b->f_, v);
        LIB_BIN(X)
#undef X
        if (!strcmp(k, "cool")) for (int i = 0; i < 21 && *v; i++) { b->cool[i] = (int32_t)strtol(v, &v, 10); if (*v == ',') v++; }
        if (!strcmp(k, "gauge_len")) b->gauge_len = atof(v);
        if (!strcmp(k, "gauge_dia")) b->gauge_dia = atof(v);
        if (!strcmp(k, "true_len")) t->true_len = atof(v);
        if (!strcmp(k, "stickout")) t->stickout = atof(v);
        if (!strcmp(k, "tl_tip_dia")) t->tl_tip_dia = atof(v);
        if (!strcmp(k, "guid") && sn == 16) { hex_get(t->guid, 16, v); t->has_guid = 1; }
        if (!strcmp(k, "assembly") && sn < sizeof t->assembly) hex_get(t->assembly, sn, v);
    }
    if (b->nopty < 0 || b->nopty > 16) b->nopty = 0;
}
/* ours (TMUI-5): a tool's custom profile (TlLib is_custom .. prof, formats/toolmanager_ui.md 2.5b) - TOOLPROF custom display level
   scalable edit over n, per row type,color,x0,y0,x1,y1,r,a0,sw, then g=GeometryFile to the line end - after its TOOL / TOOLLIB lines;
   written for any tool that has one (a part tool or a tool made in the wizard has no TOOLLIB line) */
static void toolprof_write_line(FILE *f, const Tool *t) {
    const TlLib *b = &t->lib;
    if (!b->is_custom && !b->nprof && !b->display_type && !b->geom_level && !b->prof_edit) return;
    fprintf(f, "TOOLPROF %d %d %d %d %d %d %d", b->is_custom, b->display_type, b->geom_level, b->is_scalable, b->prof_edit, b->prof_over, b->nprof);
    for (int k = 0; b->prof && !b->prof_over && k < b->nprof && k < TL_PROF_MAX; k++) {
        const TlProfSeg *r = &b->prof[k];
        fprintf(f, " %d,%d,%.17g,%.17g,%.17g,%.17g,%.17g,%.17g,%.17g", r->type, r->color, r->x0, r->y0, r->x1, r->y1, r->r, r->a0, r->sw);
    }
    fprintf(f, " g=%s\n", b->geom);
}
static void toolprof_read_line(char *line, Tool *t) {
    TlLib *b = &t->lib; int n = 0, k = 0;
    if (sscanf(line, "%d %d %d %d %d %d %d", &b->is_custom, &b->display_type, &b->geom_level, &b->is_scalable, &b->prof_edit, &b->prof_over, &n) != 7) return;
    TlProfSeg rows[TL_PROF_MAX];
    b->nprof = n < 0 ? 0 : n;
    char *g = strstr(line, " g="); b->geom[0] = 0;
    if (g) { snprintf(b->geom, sizeof b->geom, "%s", g + 3); *g = 0; }
    char *p = line; for (int skip = 0; skip < 7 && p; skip++) p = strchr(p + 1, ' ');   /* past the 7 numbers */
    for (; p && k < TL_PROF_MAX; p = strchr(p + 1, ' ')) {
        TlProfSeg *r = &rows[k]; memset(r, 0, sizeof *r);
        if (sscanf(p + 1, "%d,%d,%lf,%lf,%lf,%lf,%lf,%lf,%lf", &r->type, &r->color, &r->x0, &r->y0, &r->x1, &r->y1, &r->r, &r->a0, &r->sw) == 9) k++;
    }
    if (!b->prof_over) tl_prof_set(b, rows, k); else b->prof = NULL;
}
/* write the project atomically: <path>.tmp, then the old file becomes <path>.bak and the new one replaces it */
int doc_write(const char *path) {
    if (is_part_file(path)) { cui_message("Save", "Refusing to write %s: part files are never overwritten. Save the project as a .mcamui file.", path); return 0; }
    char tmp[1200], bak[1200]; snprintf(tmp, sizeof tmp, "%s.tmp", path); snprintf(bak, sizeof bak, "%s.bak", path);
    FILE *f = fopen(tmp, "w");
    if (!f) { cui_message("Save failed", "Cannot write %s: %s", tmp, strerror(errno)); return 0; }
    fprintf(f, "MCAMUI-PROJECT 1\n# CAM workbench project: part reference, tools and operations (toolpaths are regenerated on open)\n");
    fprintf(f, "PROJECT-FORMAT %d\n", DOC_FORMAT);         /* ours: the entity numbering the indices below use (doc_read) */
    if (loaded && F.path[0]) { char abs[1100]; full_path(F.path, abs, sizeof abs); fprintf(f, "PART %s\n", abs); }
    else fprintf(f, "NEWPART\n");
    /* the system units when they are not the ones opening the part gives (the header's; a new part: the program's metric start):
       ours, the project line of a units change (cui_units_set; formats/units.md) */
    if (loaded && mcam_is_metric(&F) != (part_file_units == 0 || part_file_units == 1 ? part_file_units : 1)) fprintf(f, "UNITS %d\n", mcam_is_metric(&F));
    /* ours: the level table when it was changed here (a level made, named, shown or hidden: F.lvl_dirty, what makes the part save rewrite its
       record): LEVEL number visible name, in the table's order, before the entities that would make the levels */
    int lvw = 0; for (int i = 0; i < F.nlvls; i++) lvw |= F.lvls[i].name[strspn(F.lvls[i].name, " ")] || !F.lvls[i].vis || F.lvls[i].level != 1;   /* (a new part's own level 1 alone: nothing) */
    for (int i = 0; loaded && F.lvl_dirty && lvw && i < F.nlvls; i++) fprintf(f, "LEVEL %d %d %s\n", F.lvls[i].level, F.lvls[i].vis, F.lvls[i].name);
    /* ours: the views made here (mcam_add_view, F.fviews isnew - a transformed dimension's, a view arc's): VIEW number + matrix rows, before
       the entities that use them; the save writes them as Mastercam's new view records */
    for (int i = 0; loaded && i < F.nfviews; i++) if (F.fviews[i].isnew) {
        fprintf(f, "VIEW %d", F.fviews[i].n); for (int k = 0; k < 9; k++) fprintf(f, " %.17g", F.fviews[i].m[k]); fputc('\n', f); }
    for (int i = 0; loaded && i < F.nents; i++) {          /* geometry drawn here (in order) and part geometry deleted here */
        const Ent *en = &F.ents[i];
        if (en->created && en->cls == 0x100000 && en->msh >= 0 && en->msh < F.nmeshes) {   /* a mesh made here (STL import; ours: MESH level colour
                                                                      count mixed, then MH hex lines: the 0x130-byte record, per facet 12 floats + the byte) */
            const McMesh *m = &F.meshes[en->msh]; size_t n = 0x130 + (size_t)m->np * 49; uint8_t *b = malloc(n);
            memcpy(b, m->rec, 0x130);
            for (int k = 0; k < m->np; k++) { uint8_t *q = b + 0x130 + (size_t)k * 49; memcpy(q, m->p[k].n, 12); memcpy(q + 12, m->p[k].v, 36); q[48] = m->p[k].attr; }
            fprintf(f, "MESH %d %d %d %d\n", en->type ? en->level : -1, en->color, m->np, m->mixed);
            for (size_t o = 0; o < n; o += 400) { fputs("MH ", f); for (size_t k = o; k < n && k < o + 400; k++) fprintf(f, "%02x", b[k]); fputc('\n', f); }
            free(b);
            if (en->type) geoattr_write(f, en);
            continue;
        }
        if (en->created && en->srf >= 0 && en->srf < F.nsurfs && en->cls == 0x100) {   /* a surface made here (ours: SURF + SH hex lines) */
            surf_write(f, "SURF", i, en->type ? en->level : -1, en->color);
            continue;
        }
        if (en->created && en->type == E_NOTE) { dn_write_ent(f, i); continue; }   /* a note made here (cui_draft_note.c: NOTE line) */
        if (en->created && en->type == E_DIM) { dr_write_ent(f, i); continue; }    /* a dimension made here (cui_draft.c: DIM line; deleted: GEO 0 below) */
        if (en->created && en->type == E_SPLINE && en->crv >= 0 && en->crv < F.ncrvs) {   /* a spline made here (ours: CURVE + SH hex lines; Transform copies and imported splines) */
            const CurveRec *c = &F.crvs[en->crv];
            fprintf(f, "CURVE %d %d %u\n", en->level, en->color, c->n);
            for (uint32_t o = 0; o < c->n; o += 400) { fputs("SH ", f); for (uint32_t k = o; k < c->n && k < o + 400; k++) fprintf(f, "%02x", c->rec[k]); fputc('\n', f); }
            geoattr_write(f, en);
            continue;
        }
        if (en->created) {   /* a view arc (Ent.vw) appends its view number (ours: older lines have none = XY) */
            fprintf(f, "GEO %d %.17g %.17g %.17g %.17g %.17g %.17g %.17g %.17g %.17g %.17g %.17g %.17g %d %d", en->type,
                    en->a.x, en->a.y, en->a.z, en->b.x, en->b.y, en->b.z, en->c.x, en->c.y, en->c.z, en->r, en->a0, en->sw, en->level, en->color);
            if (en->type == E_ARC && en->vw) {               /* the view number + its matrix rows (any view, also one not reserved) */
                fprintf(f, " %d", en->vw);
                for (int k = 0; k < 9; k++) fprintf(f, " %.17g", en->vm[k]);
            }
            fputc('\n', f);
            geoattr_write(f, en);   /* ours: the line style / width / blank of an imported entity */
            if (en->type == E_ARC && (en->tpdel || en->tpz[0] || en->tpz[1])) fprintf(f, "GEOTP -1 %d %.9g %.9g\n", en->tpdel, en->tpz[0], en->tpz[1]);   /* ours: ent +0x3a /
                                                                      +0x40 / +0x44 of a Start Hole arc (Ent.tpdel / tpz) */
        }
        else if (!en->type && en->idn) fprintf(f, "DEL %d\n", en->idn);
    }
    for (int i = 0; loaded && i < F.nsurfs; i++) {          /* part surfaces whose record was edited here (ours: SURFEDIT + SH lines) */
        int e = F.surfs[i].ent;
        if (F.surfs[i].edited && e >= 0 && e < F.nents && !F.ents[e].created && F.ents[e].type) surf_write(f, "SURFEDIT", e, F.surfs[i].idn, 0);
    }
    for (int i = 0; loaded && i < F.nents; i++) {          /* part entities whose colour / level / styles / width or blank were changed here (Home > Attributes, Change
                                                              Level, Analyze, Blank; ours: ENTATTR id flags colour level line-style point-style width blanked; after SURFEDIT:
                                                              a surface's shown values too) - the save writes the same fields (mcam_saveops.c attr_edited / blank_edited) */
        const Ent *en = &F.ents[i]; if (!en->type || en->created || !en->idn) continue;
        int fl = (en->attr_edited ? 1 : 0) | (en->blank_edited ? 2 : 0);
        if (en->type == E_SURF && en->srf >= 0 && en->srf < F.nsurfs && F.surfs[en->srf].edited) fl |= 4;
        if (fl) fprintf(f, "ENTATTR %d %d %d %d %d %d %.17g %d\n", en->idn, fl, en->color, en->level, en->ln_style, en->pt_style, en->width, en->blanked);
    }
    dr_write(f);                                             /* drafting entities made here (DIM lines, cui_draft.c) */
    feats_write(f);                                          /* solids made here (Extrude features) */
    for (int i = 0; i < nuplanes; i++) {                     /* planes made here (ours: UPLANE id m[9] org[3] name); the part's own are restored from the part */
        const UPlane *u = &uplanes[i]; if (u->part) continue; fprintf(f, "UPLANE %d", u->id);
        for (int k = 0; k < 9; k++) fprintf(f, " %.17g", u->m[k]);
        for (int k = 0; k < 3; k++) fprintf(f, " %.17g", u->org[k]);
        fprintf(f, " %s\n", u->name);
    }
    if (planes_project_active_differs())
        fprintf(f, "ACTPLANE %d %d %d %d %d %d %d\n", plane_active[0], plane_active[1], plane_active[2], plane_active[3],
                plane_active_org[0], plane_active_org[1], plane_active_org[3]);   /* + the active origin ids of Cplane / Tplane / WCS (SystemPlanes +0x120; 2026-11-12) */
    lc_project_write(&F, f);                                /* the lathe Stock Setup edits (lathe_comp.c LS* lines) */
    int mg_other = mg_project_capture();                    /* another machine group active: its edits in its MGREC record (MG2-8) */
    if (F.stock_dirty && !mg_other)                          /* the Stock Setup changed here (cui_stock.c; ours: the project line) */
        fprintf(f, "STOCK %d %d %d %d %d %.17g %.17g %.17g %.17g %.17g %.17g %d %d %d %d %d %s\n", F.stock_fit, F.stock_disp, F.stock_shaded, F.stock_shape, F.stock_sel,
                F.stock[0], F.stock[1], F.stock[2], F.stock_org[0], F.stock_org[1], F.stock_org[2], F.stock_axis, F.stock_center,
                F.stock_plane_dirty ? F.stock_vid : 0, F.stock_solid, F.stock_mtree, F.stock_file);   /* + plane (0 = as stored), solid id, Use Machine Tree, STL file (2026-10-22) */
    for (int i = 0; i < F.nsolids; i++)                      /* a part solid's description / level / colour changed here (Analyze's solid dialog; ours) */
        if (F.solids[i].brep) {                          /* an imported solid (STEP; no Parasolid XT): OCCSOLID + its BRep text in hex (ours) */
            fprintf(f, "OCCSOLID %s %d %d %zu %s\n", F.solids[i].name, F.solids[i].level, F.solids[i].color, F.solids[i].brep_n, F.solids[i].desc);
            for (size_t o = 0; o < F.solids[i].brep_n; o += 400) { fputs("BH ", f); for (size_t k = o; k < F.solids[i].brep_n && k < o + 400; k++) fprintf(f, "%02x", F.solids[i].brep[k]); fputc('\n', f); }
        } else if (F.solids[i].xnew) {                   /* sld-xform-edit: a solid a Transform made (ours): XFSOLID + its history in hex (OH); the reader replays it */
            if (F.solids[i].deleted || !F.solids[i].ops_raw) continue;
            fprintf(f, "XFSOLID %s %d %d %d %zu %s\n", F.solids[i].name, F.solids[i].level, F.solids[i].color, F.solids[i].ver, F.solids[i].ops_n, F.solids[i].desc);
            for (size_t o = 0; o < F.solids[i].ops_n; o += 400) { fputs("OH ", f); for (size_t k = o; k < F.solids[i].ops_n && k < o + 400; k++) fprintf(f, "%02x", F.solids[i].ops_raw[k]); fputc('\n', f); }
            if (F.solids[i].vfile) fprintf(f, "SOLIDVFILE %s\n", F.solids[i].name);   /* SLN-5 (ours): its history made here (Solid.vfile) */
        } else if (F.solids[i].deleted) { if (F.solids[i].xt_bak) fprintf(f, "SOLIDDEL %s\n", F.solids[i].name);   /* a deleted part solid (ours; imported ones are simply not written) */
        } else {
            if (F.solids[i].edited) fprintf(f, "SOLIDATTR %s %d %d %s\n", F.solids[i].name, F.solids[i].level, F.solids[i].color, F.solids[i].desc);
        }
    /* an op of a solid's history edited here (cui_pedit.c; ours): the edited McOpsFile in hex - the reader replays it. Tool solids first, the innermost ones
       before the ones that use them: a Boolean's replay takes its tools from their histories */
    for (int i = 0; i < F.nsolids; i++) if (F.solids[i].hedit && F.solids[i].toolchg && !F.solids[i].deleted && !F.solids[i].xnew) fprintf(f, "SOLIDTOOL %s %d\n", F.solids[i].name, F.solids[i].tool != 0);   /* a Boolean's tool list changed here */
    for (int lev = 8; lev >= 0; lev--) for (int i = 0; i < F.nsolids; i++) {
        const Solid *S = &F.solids[i]; if (!S->hedit || !S->ops_raw || S->brep || S->xnew || S->deleted) continue;
        int d = 0; for (int p = pe_parent(i, NULL); p >= 0 && d < 8; p = pe_parent(p, NULL)) d++;
        if (d != lev) continue;
        fprintf(f, "SOLIDHIST %s %zu\n", S->name, S->ops_n);
        for (size_t o = 0; o < S->ops_n; o += 400) { fputs("OH ", f); for (size_t k = o; k < S->ops_n && k < o + 400; k++) fprintf(f, "%02x", S->ops_raw[k]); fputc('\n', f); }
    }
    mpc_project_write(f);                                    /* mp-colors: face / op colours changed here (cui_mpcolor.c: SOLIDCOL / OCCCOL lines) */
    tpr_project_write(f);                                    /* TPR-5: Mastercam toolpath ops moved to a Model Prep brick (cui_tprepoint.c: TPMOVE / TPS / TPH) */
    gp_write_project(f);                                     /* Files / Tool Settings changed here (cui_grpprops.c; ours: the project lines) */
    for (int i = 0; i < F.nops; i++) if (F.ops[i].regen) fprintf(f, "REGEN %d\n", F.ops[i].id);   /* Mark2dHSTOpsRefMachStockDef4Regen marks (ours: the project line) */
    fprintf(f, "MACHINE %s\n", machine);
    fprintf(f, "TOOLS %d\n", F.ntools);
    for (int i = 0; i < F.ntools; i++) { tool_write(f, &F.tools[i]); toollib_write_line(f, &F.tools[i]); toolprof_write_line(f, &F.tools[i]); }
    probe_project_write(f);                                  /* the Probe programs edited or made here (cui_probenew.c) */
    xfop_project_write(f);                                   /* the Transform ops made here (cui_xformop.c) */
    ltl_project_write(f);                                    /* lathe tools added here (cui_ltoollib.inc) */
    int ok = cam_write_ops(f, camops, ncamops, &F);
    fbm_project_write(f);                                    /* FBM Drill parents of the ops above (cui_ops.c; formats/fbm_probe_stock_plan.md 1.16) */
    /* the Operations Manager (= program) order: C<k> = the k-th op written above, S<id> = Mastercam's stored op */
    fprintf(f, "TREE");
    for (int i = 0; i < F.nops; i++) {
        int k = -1; for (int j = 0; j < ncamops; j++) if (camops[j]->op_index == i) k = j;
        if (k >= 0) fprintf(f, " C%d", k); else fprintf(f, " S%d", F.ops[i].id);
    }
    fprintf(f, "\n");
    for (int i = 0; i < F.nops; i++) if (F.ops[i].stale) fprintf(f, "STALE %d\n", F.ops[i].id);   /* tool changed after Mastercam made it */
    dirty_write_project(f);                                  /* dirty ops and their changed parameters (cui_dirty.c; ours: DIRTY lines) */
    opxm_project_write(f);                                   /* drops into another machine group (cui_opxmach.c: XMACH lines) */
    for (int i = 0; i < F.nops; i++) if (F.ops[i].nrev) fprintf(f, "REVERSED %d %d\n", F.ops[i].id, F.ops[i].nrev);   /* Reverse toolpath, replayed on open */
    /* a Mastercam op renamed in the Toolpaths manager (cui_misc.c op_set_comment): its comment, replayed on open (ours: the project line;
       an op of ours keeps its comment in its OP line) */
    for (int i = 0; i < F.nops; i++) if (F.ops[i].cmt_edited && F.ops[i].raw) fprintf(f, "OPCOMMENT %d %s\n", F.ops[i].id, F.ops[i].comment);
    for (int i = 0; i < F.nops; i++) if (F.ops[i].post_off_set && F.ops[i].raw && F.ops[i].raw_n > 0x150) {   /* posting switched here (Op.post_off_set) */
        if (F.ops[i].raw[0x150]) fprintf(f, "POSTOFF %d\n", F.ops[i].id); else fprintf(f, "POSTOFF %d 0\n", F.ops[i].id); }   /* "0": switched on again */
    /* batch 11: post values of a Mastercam op edited here (cui_ops.c pp_ok_apply_postvals): groups, then the record bytes 0x398-0x399,
       0x7e8-0x867, 0xb50-0xb79 in hex; replayed on open after the reversals */
    for (int i = 0; i < F.nops; i++) if (F.ops[i].postv && F.ops[i].raw && F.ops[i].raw_n >= PV_CAN + 40) {
        static const int R[3][2] = { { PV_COOL_OLD, 2 }, { PV_MISC_SET, PV_MISC_REAL + 80 - PV_MISC_SET }, { PV_CAN_ON, PV_CAN + 40 - PV_CAN_ON } };
        fprintf(f, "POSTVALS %d %d", F.ops[i].id, F.ops[i].postv_groups);
        for (int q = 0; q < 3; q++) { fputc(' ', f); for (int b = 0; b < R[q][1]; b++) fprintf(f, "%02x", F.ops[i].raw[R[q][0] + b]); }
        fputc('\n', f);
    }
    if (ferror(f) || fflush(f) != 0 || file_sync(f) != 0) ok = 0;
    if (fclose(f) != 0) ok = 0;
    if (!ok) { int e = errno; remove(tmp); cui_message("Save failed", "Writing %s failed: %s", path, strerror(e)); return 0; }
    int moved = file_exists(path) && file_replace(path, bak) == 0;
    if (file_replace(tmp, path) != 0) {                      /* the old project goes back to its name: never left only as .bak */
        int e = errno; if (moved) file_replace(bak, path);
        remove(tmp); cui_message("Save failed", "Cannot replace %s: %s", path, strerror(e)); return 0;
    }
    return 1;
}

typedef struct { int *ord, n, base; } DirtyCtx;
static CamOp *dirty_camop_of_k(int k, void *ctx) {        /* the op of ours written k-th (TREE's C<k>) */
    DirtyCtx *c = ctx;
    for (int i = 0; i < c->n; i++) if (c->ord && c->ord[i] == k && c->base + i < ncamops) return camops[c->base + i];
    return NULL;
}
/* the ops whose toolpath comes from the operations before them (CamOp.gen_late: Remachining, Trim to rest material, ..), computed once every op is in
   its place, each after the late ones it asks for, in the list's order. MADE: only those after an op whose section was made again meanwhile
   (xfop_project_done). A copy that still has its source's toolpath (src_tp) is computed as the source: in the source's place, without the other copies */
int cui_prev_ops(const McamFile *f, const CamOp *op, CamPrevOp **out, int *n);   /* cui_ops.c */
extern int prev_ops_as_source, prev_ops_at;             /* cui_ops.c */
static int late_cam_of(int i) { for (int j = 0; j < ncamops; j++) if (camops[j]->op_index == i) return j; return -1; }
static int late_src_place(const CamOp *o) {               /* the source's place in the list, -1: not a copy with its source's toolpath, or the source is gone */
    if (!o->p.src_tp || o->p.file_op_id > 0) return -1;
    for (int q = 0; q < F.nops; q++) {
        if (o->p.src_uid) { int j = late_cam_of(q); if (j >= 0 && camops[j] != o && camops[j]->p.xf_uid == o->p.src_uid) return q; }
        else if (o->p.src_op_id > 0 && F.ops[q].id == o->p.src_op_id && F.ops[q].raw) return q; }
    return -1;
}
static void late_op_generate(int i, char *done) {         /* DONE: by list place, 1 = computed, being computed, or not to be computed */
    if (done[i]) return;
    done[i] = 1;
    int j = late_cam_of(i); if (j < 0) return;
    CamOp *o = camops[j]; int src = o->p.src_tp && o->p.file_op_id <= 0, at = src ? late_src_place(o) : -1, gone = src && at < 0;
    if (gone) at = i;                                     /* the source was deleted: in the copy's own place, still without the other copies */
    for (int q = 0; q < (src ? at : i); q++) { int c = late_cam_of(q); if (c >= 0 && !(src && camops[c]->p.src_tp)) late_op_generate(q, done); }
    int *od = malloc(sizeof *od * (size_t)(o->nholes + 1));
    for (int h = 0; h < o->nholes; h++) { od[h] = o->holes[h].ord; o->holes[h].ord = 0; }   /* as cam_load_ops_ord */
    free(o->m); o->m = NULL; o->nm = 0;
    if (src) { prev_ops_as_source = 1; if (o->p.src_uid || gone) prev_ops_at = at; else o->p.file_op_id = o->p.src_op_id; }
    int ok = cam_generate_load(&F, o, i);
    if (src) { prev_ops_as_source = 0; prev_ops_at = -1; o->p.file_op_id = 0; o->p.src_tp = ok; }
    for (int h = 0; h < o->nholes; h++) o->holes[h].ord = od[h];
    free(od);
    if (!ok) { free(o->m); o->m = NULL; o->nm = 0; o->dirty |= CAM_DIRTY_PARAMS; }   /* S3: kept, dirty, with its error */
    if (o->p.type == CAM_LFACE) readd_camops();           /* the next lathe op reads its record and stock (Op.lf_raw) */
}
static void late_ops_generate(int made) {
    int any = 0, seen = 0; cam_set_prev_ops_fn(cui_prev_ops);
    char *done = malloc((size_t)F.nops + 1);
    for (int i = 0; i < F.nops; i++) {
        seen |= F.ops[i].made && F.ops[i].nci != NULL;
        int j = late_cam_of(i); done[i] = !(j >= 0 && camops[j]->gen_late && (!made || seen)); any |= !done[i];
    }
    for (int i = 0; i < F.nops; i++) late_op_generate(i, done);
    free(done);
    if (any) { camops_detach(); camops_attach(); }
}
/* read a project (or legacy sidecar). part_override: the part to load instead of the PART line. */
int doc_read(const char *proj, const char *part_override) {
    FILE *f = fopen(proj, "r");
    if (!f) { cui_message("Open failed", "Cannot open %s: %s", proj, strerror(errno)); return 0; }
    char part[1100] = "", line[1 << 16];
    int nop_lines = 0, has_tools = 0, is_proj = 0;
    while (fgets(line, sizeof line, f)) {
        line[strcspn(line, "\r\n")] = 0;
        if (!strncmp(line, "MCAMUI-PROJECT", 14)) is_proj = 1;
        else if (!strncmp(line, "PART ", 5)) CP(part, line + 5);
        else if (!strncmp(line, "MACHINE ", 8)) CP(machine, line + 8);
        else if (!strncmp(line, "TOOLS ", 6)) has_tools = 1;
        else if (!strncmp(line, "OP ", 3)) nop_lines++;
    }
    if (!is_proj && !nop_lines) { fclose(f); cui_message("Open failed", "%s is not a CAM workbench project.", proj); return 0; }
    if (part_override) CP(part, part_override);
    int newpart = 0;
    rewind(f);
    while (fgets(line, sizeof line, f)) if (!strncmp(line, "NEWPART", 7)) newpart = 1;
    if (!part[0] && !newpart && ends_with_ci(proj, ".mcamui")) { snprintf(part, sizeof part, "%.*s", (int)(strlen(proj) - 7), proj); }
    if (newpart) new_file();
    else if (!part[0] || !load_file(part)) {
        fclose(f);
        if (part[0] && mcam_error_code() == MCAM_ERR_NEWER) cui_message("Open failed", "%s", status);   /* a newer release's part: Mastercam's message alone (mcam_grp.h) */
        else cui_message("Open failed", "The project's part could not be loaded:\n%s\n\n%s", part[0] ? part : "(no PART line)", status);
        return 0;
    }
    if (!newpart) geo_level = F.main_level;          /* set_main_level of the part's level record (FUN_1802d5220 L83) */
    {   /* PROJECT-FORMAT (ours): an older project's entity indices on a part with notes (DOC_FORMAT above) */
        int fmt = 1; rewind(f);
        while (fgets(line, sizeof line, f)) if (!strncmp(line, "PROJECT-FORMAT ", 15)) fmt = atoi(line + 15);
        cam_load_remap_from = cam_load_remap_by = cam_load_remap_from2 = cam_load_remap_by2 = 0;
        if (fmt < 2) {
            int first = -1, nn = 0;
            for (int i = 0; i < F.nents; i++) if (F.ents[i].type == E_NOTE && !F.ents[i].created) { if (first < 0) first = i; nn++; }
            if (nn) { cam_load_remap_from = first; cam_load_remap_by = nn; }
        }
        if (fmt < 3 && F.ndims && F.dims[0].ent >= 0) { cam_load_remap_from2 = F.dims[0].ent; cam_load_remap_by2 = F.ndims; }   /* the part's dimensions
                                                              (E_DIM) are the last part entities, F.dims[0] the first of them */
    }
    {   /* UNITS: the units change made before the project was saved (doc_write), before any geometry / operation is replayed */
        int u = -1; rewind(f);
        while (fgets(line, sizeof line, f)) if (!strncmp(line, "UNITS ", 6)) u = atoi(line + 6);
        if (u == 0 || u == 1) cui_units_set(u, 0);
        else if (newpart && !mcam_is_metric(&F)) cui_units_set(1, 0);   /* a new part's project without UNITS: metric */
    }
    {   /* MGROUP: the machine group made here (cui_grpprops.c gp_write_project), made again before the lines below - the group's base
           carries its Stock Setup (mcam_take_mgroup), so it must not overwrite the project's STOCK line, which is written before it */
        rewind(f);
        while (fgets(line, sizeof line, f)) {
            if (!strncmp(line, "MGROUP LATHE", 12)) mg_create(1, 0);
            else if (!strncmp(line, "MGROUP MILL", 11)) mg_create(0, 0);
            else if (!strncmp(line, "MGROUP ROUTER", 13)) mg_create(5, 0);
        }
        rewind(f);                                              /* MGROUP2: the machine groups added after it (machine_group.md 6) */
        while (fgets(line, sizeof line, f)) {
            if (!strncmp(line, "MGROUP2 LATHE", 13)) mg_create(1, 0);
            else if (!strncmp(line, "MGROUP2 MILL", 12)) mg_create(0, 0);
            else if (!strncmp(line, "MGROUP2 ROUTER", 14)) mg_create(5, 0);
            else if (!strncmp(line, "MGTPG ", 6)) mg_tpgroup_replay(atoi(line + 6));   /* a toolpath group made under a machine group (7.5) */
            else if (!strncmp(line, "MGTPGF ", 7)) { int m = 0, w = 0; if (sscanf(line + 7, "%d %d", &m, &w) == 2) mg_fbm_group_replay(m, w); }   /* FBM Drill's group (cui_ops.c fbm_group_taken) */
            else if (!strncmp(line, "MGSH ", 5)) mg_starthole_replay(atoi(line + 5));   /* Start Hole's group (cui_starthole.c) */
            else if (mg_drag_replay(line)) { }                /* MGMOVE / MGCOPY: a group dragged (cui_opdrag.c) */
            else if (!strncmp(line, "MGDEL ", 6)) mg_group_delete(atoi(line + 6), 1);   /* a group deleted (8): no checks - they passed when it was deleted */
        }
        mg_project_replay(f);                                   /* MGREC: the groups' own edits (MG2-3; the active group: the last, MG2-8) */
    }
    doc_clear_ops();
    planes_restore_part();                                /* before the project's own UPLANE / ACTPLANE lines below (cui_planes.c) */
    {   /* geometry drawn / deleted here, applied in order so the chains' entity indices match */
        rewind(f); int ng = 0;
        bh_i = -1;
        while (fgets(line, sizeof line, f)) {
            if (!strncmp(line, "VIEW ", 5)) {                 /* a view made here (doc_write) */
                int n = 0, pos = 0; double M[9];
                if (sscanf(line + 5, "%d%n", &n, &pos) == 1 && n > 18) {
                    const char *q = line + 5 + pos; char *e2; int nm;
                    for (nm = 0; nm < 9; nm++) { M[nm] = strtod(q, &e2); if (e2 == q) break; q = e2; }
                    int have = 0; for (int i = 0; i < F.nfviews; i++) if (F.fviews[i].n == n) have = 1;
                    if (nm == 9 && !have) { F.fviews = realloc(F.fviews, sizeof F.fviews[0] * (size_t)(F.nfviews + 1)); F.fviews[F.nfviews].n = n; memcpy(F.fviews[F.nfviews].m, M, sizeof M); F.fviews[F.nfviews].isnew = 1; F.nfviews++; }
                }
            } else if (!strncmp(line, "GEO ", 4)) {
                int ty, lv, co, vw = 0, pos = 0; V3 a, b, c; double r, a0, sw, M[9];
                if (sscanf(line + 4, "%d %lf %lf %lf %lf %lf %lf %lf %lf %lf %lf %lf %lf %d %d%n %d%n", &ty, &a.x, &a.y, &a.z, &b.x, &b.y, &b.z, &c.x, &c.y, &c.z, &r, &a0, &sw, &lv, &co, &pos, &vw, &pos) >= 15) {
                    int k, nm = 0;
                    if (ty == E_ARC && vw >= 2) {              /* the matrix written after the view number (this format), else the reserved view's */
                        const char *q = line + 4 + pos; char *e2;
                        for (nm = 0; nm < 9; nm++) { M[nm] = strtod(q, &e2); if (e2 == q) break; q = e2; }
                        if (nm < 9 && !mcam_std_view(vw, M)) vw = 0;   /* an older line with a view that is not reserved: as XY (ours) */
                    }
                    if (ty == E_ARC && vw >= 2) k = mcam_new_arc_view_w(&F, vw, M, c, r, a0, sw, lv, co);
                    else k = mcam_new_ent(&F, ty ? ty : E_LINE, a, b, c, r, a0, sw, lv, co);
                    if (!ty) mcam_delete_ent(&F, k);
                    ng++;
                }
            } else if (!strncmp(line, "SURF ", 5) || !strncmp(line, "SURFEDIT ", 9)) {
                int ed = line[4] == 'E'; unsigned n = 0;
                free(sr_buf); sr_buf = NULL;
                if (sscanf(line + (ed ? 9 : 5), "%d %d %u", &sr_a, &sr_b, &n) == 3 && n >= 0x68 + 0x98 && n < (1u << 28)) { sr_buf = calloc(1, n); sr_n = n; sr_at = 0; sr_edit = ed; }
                if (!ed) ng++;
            } else if (!strncmp(line, "MESH ", 5)) {            /* a mesh made here: MESH level colour count mixed + MH lines (doc_write) */
                int np = 0; free(mh_buf); mh_buf = NULL;
                if (sscanf(line + 5, "%d %d %d %d", &mh_lv, &mh_co, &np, &mh_mixed) == 4 && np > 0 && np < (1 << 24)) { mh_np = np; mh_n = 0x130 + (size_t)np * 49; mh_at = 0; mh_buf = calloc(1, mh_n); }
            } else if (!strncmp(line, "MH ", 3)) {
                for (const char *q = line + 3; mh_buf && mh_at < mh_n && q[0] && q[1] && q[0] != '\n'; q += 2) { unsigned v; if (sscanf(q, "%2x", &v) != 1) break; mh_buf[mh_at++] = (uint8_t)v; }
                if (mh_buf && mh_at == mh_n) {
                    StlPoly *pp = calloc((size_t)mh_np, sizeof *pp);
                    for (int k = 0; k < mh_np; k++) { const uint8_t *q = mh_buf + 0x130 + (size_t)k * 49; memcpy(pp[k].n, q, 12); memcpy(pp[k].v, q + 12, 36); pp[k].attr = q[48]; }
                    int k = mcam_new_mesh(&F, mh_buf, pp, mh_np, mh_mixed, mh_lv < 0 ? 1 : mh_lv, mh_co);
                    if (mh_lv < 0) mcam_delete_ent(&F, k);
                    free(mh_buf); mh_buf = NULL; ng++;
                }
            } else if (!strncmp(line, "SH ", 3) && cv_buf) {    /* the hex of a CURVE: ends with its byte count */
                const char *h = line + 3; for (; cv_at < cv_n && hex_byte(h, &cv_buf[cv_at]); h += 2) cv_at++;
                if (cv_at >= cv_n) { int k = mcam_new_curve(&F, cv_buf, cv_n, cv_lv, cv_co); (void)k; free(cv_buf); cv_buf = NULL; ng++; }
            } else if (!strncmp(line, "SH ", 3)) {
                for (const char *q = line + 3; sr_buf && sr_at < sr_n && q[0] && q[1] && q[0] != '\n'; q += 2) { unsigned v; if (sscanf(q, "%2x", &v) != 1) break; sr_buf[sr_at++] = (uint8_t)v; }
                if (sr_buf && sr_at == sr_n) surf_read_done();
            } else if (!strncmp(line, "LS", 2) && lc_project_line(&F, line)) {
                /* the lathe Stock Setup (lathe_comp.c) */
            } else if (!strncmp(line, "STOCK ", 6)) {
                int a[10] = { 0 }, at = 0; double v[6];   /* axis / centre on axis since 2026-10-22 (older lines have 11 fields); plane, solid, Use Machine Tree, file (16 + file) */
                int nf = sscanf(line + 6, "%d %d %d %d %d %lf %lf %lf %lf %lf %lf %d %d %d %d %d %n", &a[0], &a[1], &a[2], &a[3], &a[4], &v[0], &v[1], &v[2], &v[3], &v[4], &v[5], &a[5], &a[6], &a[7], &a[8], &a[9], &at);
                if (nf >= 11) {
                    F.stock_axis = a[5]; F.stock_center = a[6];
                    if (nf >= 16) {
                        F.stock_solid = a[8]; F.stock_mtree = a[9];
                        if (at > 0) { snprintf(F.stock_file, sizeof F.stock_file, "%s", line + 6 + at); F.stock_file[strcspn(F.stock_file, "\r\n")] = 0; }
                        if (a[7] >= 1 && a[7] <= 7 && view_std_matrix(a[7], F.stock_vm)) { F.stock_rec = 1; F.stock_vid = F.stock_vno = a[7]; F.stock_vo[0] = F.stock_vo[1] = F.stock_vo[2] = 0; F.stock_plane_dirty = 1; }
                    }
                    F.stock_fit = a[0]; F.stock_disp = a[1]; F.stock_shaded = a[2]; F.stock_shape = a[3]; F.stock_sel = a[4];
                    for (int k = 0; k < 3; k++) { F.stock[k] = v[k]; F.stock_org[k] = v[3 + k]; }
                    if (!F.stock_rec) { F.stock_rec = 1; F.stock_vid = F.stock_vno = 1; for (int k = 0; k < 9; k++) F.stock_vm[k] = k % 4 == 0; }
                    stock_calc_store();
                    F.stock_dirty = 1;
                }
            } else if (!strncmp(line, "SOLIDVFILE ", 11)) {   /* SLN-5 (ours): the XFSOLID before it was made here */
                char nm[64]; if (sscanf(line + 11, "%63s", nm) == 1) for (int i = F.nsolids - 1; i >= 0; i--) if (F.solids[i].xnew && !strcmp(F.solids[i].name, nm)) { F.solids[i].vfile = 1; break; }
            } else if (!strncmp(line, "XFSOLID ", 8)) {    /* XFSOLID name level colour version bytes description (ours, sld-xform-edit): a transformed solid */
                char nm[64]; int lv, co, ver, pos = 0; size_t nb; free(oh_buf); oh_buf = NULL; oh_i = -1;
                if (sscanf(line + 8, "%63s %d %d %d %zu%n", nm, &lv, &co, &ver, &nb, &pos) == 5 && nb > 0 && nb < (1u << 30)) {
                    Solid *ns = realloc(F.solids, (F.nsolids + 1) * sizeof(Solid));
                    if (ns) { F.solids = ns; Solid *S = &F.solids[F.nsolids++]; memset(S, 0, sizeof *S);
                        snprintf(S->name, sizeof S->name, "%s", nm); S->level = lv; S->color = co; S->ver = ver; S->xnew = 1;
                        const char *d = line + 8 + pos; while (*d == ' ') d++; snprintf(S->desc, sizeof S->desc, "%s", d); S->desc[strcspn(S->desc, "\r\n")] = 0;
                        oh_i = F.nsolids - 1; oh_buf = malloc(nb); oh_n = nb; oh_at = 0; }
                }
            } else if (!strncmp(line, "SOLIDDEL ", 9)) {   /* SOLIDDEL sld_N (ours): the part solid was deleted */
                char nm[64]; if (sscanf(line + 9, "%63s", nm) == 1) for (int i = 0; i < F.nsolids; i++) if (!strcmp(F.solids[i].name, nm)) { sld_part_delete(i, 1); break; }
            } else if (!strncmp(line, "SOLIDATTR ", 10)) {  /* SOLIDATTR sld_N level colour description (ours) */
                char nm[64]; int lv, co, at = 0;
                if (sscanf(line + 10, "%63s %d %d %n", nm, &lv, &co, &at) >= 3)
                    for (int i = 0; i < F.nsolids; i++) if (!strcmp(F.solids[i].name, nm)) {
                        F.solids[i].level = lv; F.solids[i].color = co; F.solids[i].edited = 1;
                        snprintf(F.solids[i].desc, sizeof F.solids[i].desc, "%s", at > 0 ? line + 10 + at : "");
                        F.solids[i].desc[strcspn(F.solids[i].desc, "\r\n")] = 0;
                    }
            } else if (ltl_project_read(line)) {             /* LTOOL / LTH (cui_ltoollib.inc) */
            } else if (gp_read_project_line(line)) {         /* GRPSET / GRPNAME / GRPCMT (cui_grpprops.c) */
            } else if (!strncmp(line, "REGEN ", 6)) {
                int id = atoi(line + 6); for (int i = 0; i < F.nops; i++) if (F.ops[i].id == id) F.ops[i].regen = 1;
            } else if (!strncmp(line, "UPLANE ", 7)) {         /* ours: a plane made here; ids kept as written */
                double m[9], o[3]; int id = 0, pos = 0;
                if (sscanf(line + 7, "%d %lf %lf %lf %lf %lf %lf %lf %lf %lf %lf %lf %lf%n", &id, &m[0], &m[1], &m[2], &m[3], &m[4], &m[5], &m[6], &m[7], &m[8], &o[0], &o[1], &o[2], &pos) == 13
                    && id > 7 && nuplanes < UPLANE_MAX && cam_plane_register(id, m)) {
                    char *nm = line + 7 + pos; if (*nm == ' ') nm++; nm[strcspn(nm, "\r\n")] = 0;
                    UPlane *u = &uplanes[nuplanes++]; memset(u, 0, sizeof *u); u->id = id; snprintf(u->name, sizeof u->name, "%s", nm);
                    memcpy(u->m, m, sizeof m); memcpy(u->org, o, sizeof o); u->wofs = -1;
                }
            } else if (!strncmp(line, "ACTPLANE ", 9)) {
                int a[4], o[3], n = sscanf(line + 9, "%d %d %d %d %d %d %d", &a[0], &a[1], &a[2], &a[3], &o[0], &o[1], &o[2]);
                if (n >= 4) for (int t = 0; t < 4; t++) plane_active[t] = a[t] >= 1 || (t == 2 && a[t] == 0) ? a[t] : 1;
                if (n == 7) { plane_set_active_org(0, o[0]); plane_set_active_org(1, o[1]); plane_set_active_org(3, o[2]); }
                else if (n >= 4) for (int t = 0; t < 4; t++) if (t != 2) plane_set_active_org(t, plane_active[t]);   /* a line from before the origins were written: SetActivePlane's origin */
            } else if (dr_read_line(line)) {                 /* DIM: a drafting entity made here (cui_draft.c) */
            } else if (dn_read_line(line)) {                 /* NOTE: a note made here (cui_draft_note.c) */
            } else if (!strncmp(line, "CURVE ", 6)) {          /* a spline made here (the writer above) */
                int lv, co; unsigned nb; if (sscanf(line + 6, "%d %d %u", &lv, &co, &nb) == 3 && nb > 0 && nb < (1u << 30)) { free(cv_buf); cv_buf = xcalloc(nb, 1); cv_n = nb; cv_at = 0; cv_lv = lv; cv_co = co; }
            } else if (!strncmp(line, "OCCSOLID ", 9)) {        /* an imported solid: name level colour bytes description */
                char nm[64]; int lv, co, pos = 0; size_t nb;
                if (sscanf(line + 9, "%63s %d %d %zu%n", nm, &lv, &co, &nb, &pos) == 4 && nb > 0 && nb < (1u << 30)) {
                    F.solids = realloc(F.solids, (F.nsolids + 1) * sizeof(Solid)); Solid *S = &F.solids[F.nsolids++]; memset(S, 0, sizeof *S);
                    snprintf(S->name, sizeof S->name, "%s", nm); S->level = lv; S->color = co; S->brep_n = nb; bh_done(); S->brep = xcalloc(nb + 1, 1); bh_at = 0; bh_i = F.nsolids - 1;
                    const char *d = line + 9 + pos; while (*d == ' ') d++; snprintf(S->desc, sizeof S->desc, "%s", d); S->desc[strcspn(S->desc, "\r\n")] = 0;
                }
            } else if (mpc_project_line(line)) {               /* mp-colors: SOLIDCOL + CH / OCCCOL (cui_mpcolor.c) */
            } else if (tpr_project_line(line)) {               /* TPR-5: TPMOVE / TPS / TPH (cui_tprepoint.c) */
            } else if (!strncmp(line, "SOLIDTOOL ", 10)) {     /* SOLIDTOOL sld_N 0|1 (ours): a part solid made a tool body of a Boolean here, or no longer one */
                char nm[64]; int on = 0; if (sscanf(line + 10, "%63s %d", nm, &on) == 2) for (int i = 0; i < F.nsolids; i++) if (!strcmp(F.solids[i].name, nm)) { F.solids[i].tool = on != 0; F.solids[i].toolchg = 1; break; }
            } else if (!strncmp(line, "SOLIDHIST ", 10)) {     /* SOLIDHIST sld_N bytes (ours): a part solid's history with an op edited here */
                char nm[64]; size_t nb; free(oh_buf); oh_buf = NULL; oh_i = -1;
                if (sscanf(line + 10, "%63s %zu", nm, &nb) == 2 && nb > 0 && nb < (1u << 30)) for (int i = 0; i < F.nsolids; i++) if (!strcmp(F.solids[i].name, nm)) { oh_i = i; oh_buf = malloc(nb); oh_n = nb; oh_at = 0; break; }
            } else if (!strncmp(line, "OH ", 3)) {
                if (oh_i >= 0 && oh_buf) { const char *h = line + 3; for (; oh_at < oh_n && hex_byte(h, &oh_buf[oh_at]); h += 2) oh_at++;
                    if (oh_at == oh_n && oh_i < F.nsolids && F.solids[oh_i].xnew) {   /* XFSOLID: replayed once every entity is read (sxf_regen_all below) */
                        Solid *S = &F.solids[oh_i]; S->ops_raw = oh_buf; S->ops_n = oh_n; mcam_solid_reindex(S, S->ver); oh_buf = NULL; oh_i = -1; }
                    else if (oh_at == oh_n) { char w[400] = ""; if (!pe_load_ops(oh_i, oh_buf, oh_n, w, sizeof w)) { printf("project: solid %s: its edited history is not replayed (%s)\n", F.solids[oh_i].name, w); free(oh_buf); } oh_buf = NULL; oh_i = -1; } }
            } else if (!strncmp(line, "BH ", 3)) {
                if (bh_i >= 0 && bh_i < F.nsolids) { const char *h = line + 3; Solid *S = &F.solids[bh_i]; for (; bh_at < S->brep_n && hex_byte(h, &S->brep[bh_at]); h += 2) bh_at++; }
            } else if (!strncmp(line, "LEVEL ", 6)) {           /* the level table (doc_write) */
                int lv = 0, vis = 0, at = 0;
                if (sscanf(line + 6, "%d %d%n", &lv, &vis, &at) == 2 && lv > 0) {
                    char *nm = line + 6 + at; if (*nm == ' ') nm++; nm[strcspn(nm, "\r\n")] = 0;
                    mcam_level_set(&F, lv, vis != 0); mcam_level_setname(&F, lv, nm); F.lvl_dirty = 1;
                }
            } else if (!strncmp(line, "ENTATTR ", 8)) {         /* a part entity's attributes changed here (doc_write) */
                int id, fl, co, lv, ls, ps, bl; double w;
                if (sscanf(line + 8, "%d %d %d %d %d %d %lf %d", &id, &fl, &co, &lv, &ls, &ps, &w, &bl) == 8)
                    for (int i = 0; i < F.nents; i++) if (F.ents[i].idn == id && !F.ents[i].created && F.ents[i].type) { attr_project_apply(i, fl, co, lv, ls, ps, w, bl); ng++; break; }
            } else if (!strncmp(line, "GEOATTR ", 8)) {         /* the entity just read */
                int ls, bl, ps = 0; double w; int dummy;
                if (sscanf(line + 8, "%d %d %lf %d %d", &dummy, &ls, &w, &bl, &ps) >= 4 && F.nents > 0) { Ent *en = &F.ents[F.nents - 1]; en->ln_style = ls; en->width = w; if (ps > 0) en->pt_style = ps; if (bl) mcam_ent_blank(&F, F.nents - 1, 1); }
            } else if (!strncmp(line, "GEOTP ", 6)) {           /* the arc just read: Ent.tpdel / tpz */
                int dummy, td; float z0, z1;
                if (sscanf(line + 6, "%d %d %f %f", &dummy, &td, &z0, &z1) == 4 && F.nents > 0) { Ent *en = &F.ents[F.nents - 1]; en->tpdel = td; en->tpz[0] = z0; en->tpz[1] = z1; }
            } else if (!strncmp(line, "DEL ", 4)) {
                int idn = atoi(line + 4);
                for (int i = 0; i < F.nents; i++) if (F.ents[i].idn == idn && !F.ents[i].created) mcam_delete_ent(&F, i);
            }
        }
        bh_done();
        if (ng || newpart) { mcam_update_extents(&F); scene_reupload(); }
        if (sxf_regen_all()) { scene_remesh_solids(); scene_reupload(); }   /* sld-xform-edit: the XFSOLID histories replayed (their chain entities are read now) */
        if (F.ndnew || F.ndims) dims_refresh(1);         /* the session's dimensions and the part's (DEL lines) drawn as read (cui_dim.c) */
        feats_read(f);
        if (nfeats) { solids_rebuild_open = 1; solids_rebuild(); solids_rebuild_open = 0; }   /* a failed op: sld 207 (as Mastercam's load, FUN_1802677f0 param_2 0) */
    }
    if (has_tools) {                                     /* the project's tool list replaces the part's */
        /* the part's TlMgr assemblies stay what they were: a project tool in the slot of one keeps its ID and machine groups
           (Tool.asm_id: the new op's default tool searches the assemblies in TlMgr::GetAssemblies order, cam_fileop.c) */
        Tool *keep = malloc(sizeof *keep * (size_t)(F.ntools + 1)); int nkeep = 0;
        for (int i = 0; i < F.ntools; i++) if (F.tools[i].slot >= 0) keep[nkeep++] = F.tools[i];
        for (int i = 0; i < F.ntools; i++) free(F.tools[i].holder_rz);
        F.ntools = 0;
        rewind(f);
        while (fgets(line, sizeof line, f)) {
            line[strcspn(line, "\r\n")] = 0;
            if (!strncmp(line, "TOOL ", 5) && F.ntools < 256) { if (tool_parse(line, &F.tools[F.ntools])) {
                if (!strstr(line, " is_metric=")) F.tools[F.ntools].is_metric = mcam_is_metric(&F);   /* projects written before it was stored */
                F.ntools++; } }
            else if (!strncmp(line, "THOLDER ", 8) && F.ntools) tool_read_holder(line, &F.tools[F.ntools - 1]);
            else if (!strncmp(line, "TOOLLIB ", 8) && F.ntools) toollib_read_line(line + 8, &F.tools[F.ntools - 1]);
            else if (!strncmp(line, "TOOLPROF ", 9) && F.ntools) toolprof_read_line(line + 9, &F.tools[F.ntools - 1]);
        }
        for (int i = 0; i < F.ntools; i++) for (int k = 0; k < nkeep; k++) if (F.tools[i].slot == keep[k].slot) {
            Tool *t = &F.tools[i]; const Tool *q = &keep[k]; if (t->lib.ok) break;   /* (a library tool put in the slot here) */
            if (q->has_asm_id) { memcpy(t->asm_id, q->asm_id, 16); t->has_asm_id = 1; t->asm_mgroup = q->asm_mgroup; t->tool_mgroup = q->tool_mgroup; }
            /* what the TOOL line does not hold and nothing here changes: the tip diameter engrave.dll reads, the real length, stick-out, assembly name */
            t->tl_tip_dia = q->tl_tip_dia; t->true_len = q->true_len; t->stickout = q->stickout; memcpy(t->assembly, q->assembly, sizeof t->assembly);
            break; }
        free(keep);
    }
    fclose(f);
    cam_load_nops = nop_lines; CamOp **ops; int *ord = NULL, base = ncamops; int n = cam_load_ops_ord(proj, &F, &ops, &ord);
    for (int i = 0; i < n; i++) if (ops[i]->p.file_op_id > 0) remove_stored_op(ops[i]->p.file_op_id);
    for (int i = 0; i < n && ncamops < MAX_CAMOPS; i++) {
        ops[i]->op_index = camop_to_tree(ops[i]);   /* the type name as when made (cui_ops.c camop_to_tree: cam_op_type_label - a new lathe op by its lf_opcode, not "Lathe Face") */
        camops[ncamops++] = ops[i];
        if (!mcam_tool(&F, ops[i]->p.tool_num) && F.ntools < 256) {   /* legacy sidecar: tool only known by diameter */
            tool_new(&F.tools[F.ntools], ops[i]->p.tool_type ? ops[i]->p.tool_type : 10, ops[i]->p.tool_dia, ops[i]->p.tool_num, mcam_is_metric(&F));
            F.tools[F.ntools].rpm = ops[i]->p.rpm; F.tools[F.ntools].feed = ops[i]->p.feed; F.tools[F.ntools].plunge = ops[i]->p.plunge_feed;
            F.ntools++;
        }
    }
    free(ops);
    {   /* TREE / STALE lines: restore the program order and the stale marks */
        FILE *g = fopen(proj, "r"); char *ln = NULL; size_t lcap = 0;
        while (g && read_line(g, &ln, &lcap)) {
            if (!strncmp(ln, "XFOP ", 5) || !strncmp(ln, "XFSRC ", 6) || !strncmp(ln, "SMREF ", 6)) { xfop_project_read(ln); continue; }
            if (ln[0] == 'P' && probe_project_read(ln)) continue;
            if (!strncmp(ln, "FBM", 3)) { DirtyCtx fc = { ord, n, base }; fbm_project_read(ln, dirty_camop_of_k, &fc); continue; }   /* FBMOP .. (cui_ops.c) */
            if (!strncmp(ln, "STALE ", 6)) { int id = atoi(ln + 6); for (int i = 0; i < F.nops; i++) if (F.ops[i].id == id) F.ops[i].stale = 1; }
            if (!strncmp(ln, "XMACH ", 6) || !strncmp(ln, "NCIEDIT ", 8)) { opxm_project_read(ln); continue; }
            if (!strncmp(ln, "REVERSED ", 9)) { int id = 0, k = 0; char rm[300]; sscanf(ln + 9, "%d %d", &id, &k);   /* the same NCI -> the same result */
                for (int i = 0; i < F.nops; i++) if (F.ops[i].id == id) for (int r = 0; r < k && r < 64; r++) nci_reverse_op(&F, i, rm, sizeof rm); }
            if (!strncmp(ln, "POSTOFF ", 8)) { int id = 0, v = 1; sscanf(ln + 8, "%d %d", &id, &v); for (int i = 0; i < F.nops; i++) if (F.ops[i].id == id && F.ops[i].raw && F.ops[i].raw_n > 0x150) { F.ops[i].raw[0x150] = v ? 1 : 0; F.ops[i].post_off_set = 1; } }
            if (!strncmp(ln, "OPCOMMENT ", 10)) { int id = atoi(ln + 10); const char *t = strchr(ln + 10, ' ');   /* the op's comment as renamed */
                for (int i = 0; i < F.nops; i++) if (F.ops[i].id == id && F.ops[i].raw) { int k = -1; for (int j = 0; j < ncamops; j++) if (camops[j]->op_index == i) k = j;
                    if (k < 0) op_set_comment(i, t ? t + 1 : ""); } }
            if (!strncmp(ln, "POSTVALS ", 9)) {   /* batch 11: the same record bytes -> the same NCI records */
                static const int R[3][2] = { { PV_COOL_OLD, 2 }, { PV_MISC_SET, PV_MISC_REAL + 80 - PV_MISC_SET }, { PV_CAN_ON, PV_CAN + 40 - PV_CAN_ON } };
                int id = 0, g = 0, pos = 0; char rm[300];
                if (sscanf(ln + 9, "%d %d %n", &id, &g, &pos) >= 2)
                    for (int i = 0; i < F.nops; i++) if (F.ops[i].id == id && F.ops[i].raw && F.ops[i].raw_n >= PV_CAN + 40) {
                        const char *h = ln + 9 + pos; int bad = 0;
                        for (int q = 0; q < 3 && !bad; q++) { while (*h == ' ') h++;
                            for (int b = 0; b < R[q][1]; b++) { unsigned char v; if (!hex_byte(h, &v)) { bad = 1; break; } F.ops[i].raw[R[q][0] + b] = v; h += 2; } }
                        if (!bad && pv_nci_rewrite(&F, i, g, rm, sizeof rm)) F.ops[i].postv_groups = g;
                    }
            }
            if (strncmp(ln, "TREE", 4)) continue;
            int ids[1024], nid = 0;                          /* the F.ops id of each camop, to find it again after moving */
            for (int j = 0; j < ncamops && j < 1024; j++) ids[j] = camops[j]->op_index >= 0 ? F.ops[camops[j]->op_index].id : -1;
            int pos = 0; (void)nid;
            for (char *t = strtok(ln + 4, " "); t && pos < F.nops; t = strtok(NULL, " ")) {
                int cur = -1;
                if (t[0] == 'S') { int id = atoi(t + 1); for (int i = 0; i < F.nops; i++) if (F.ops[i].id == id) cur = i; }
                else if (t[0] == 'C') { int k = atoi(t + 1); for (int i = 0; i < n; i++) if (ord && ord[i] == k && base + i < ncamops && base + i < 1024 && ids[base + i] >= 0) for (int q = 0; q < F.nops; q++) if (F.ops[q].id == ids[base + i]) cur = q; }   /* (by id: the moves before this one have shifted op_index) */
                if (cur < pos) continue;                     /* not here (failed / dropped) or already placed */
                if (cur != pos) F.op_order = 1;              /* not the part's order: the save writes it (mcam_saveops.c op_order_patch) */
                mcam_move_op(&F, cur, pos++);
            }
            for (int j = 0; j < ncamops && j < 1024; j++) if (ids[j] >= 0) for (int i = 0; i < F.nops; i++) if (F.ops[i].id == ids[j]) camops[j]->op_index = i;
            ops_renumber();
        }
        if (g) fclose(g);
        free(ln);
        DirtyCtx dc = { ord, n, base };
        dirty_read_project(proj, dirty_camop_of_k, &dc);   /* DIRTY C<k> / S<id> + their D: blocks (cui_dirty.c) */
        probe_project_done();                                /* before the Probe ops made here are regenerated */
        late_ops_generate(0);
        xfop_project_done();
        late_ops_generate(1);
        regenop_project_done(proj);
        lathe_moves_read(proj, dirty_camop_of_k, &dc);       /* LATHENCI / LATHERAP (cui_latheask.c) */
        fbm_project_done();                                  /* the FBM Drill parents read above onto their children (cui_ops.c) */
        free(ord);
    }
    cam_load_remap_from = cam_load_remap_by = cam_load_remap_from2 = cam_load_remap_by2 = 0;
    scene_reupload();
    if (n < nop_lines) cui_message("Open", "%d of %d operation(s) could not be regenerated (the part geometry changed?) and were dropped.", nop_lines - n, nop_lines);
    {   /* T1-3 (answered 2026-12-06: ours, labelled): the ops kept with references not found in the part (CamOp.lost, cam2d.c) - Mastercam
           keeps such an op dirty and never computes on open (S3); the list says which and why */
        char m[2000]; int k = snprintf(m, sizeof m, "apprenticeCAM: chain / solid / surface references of these operations were not found in the part. "
                                       "They are kept, marked dirty, and are not regenerated:"), cnt = 0;
        for (int j = 0; j < ncamops; j++) {
            const CamOp *o = camops[j]; int nl = o->nlost, ne = o->edit ? o->edit->nlost : 0;
            if (!nl && !ne) continue;
            cnt++;
            if (k < (int)sizeof m - 120) k += snprintf(m + k, sizeof m - k, "\nOperation %d (%s): %d reference(s)%s", o->op_index + 1, cam_op_label(o), nl ? nl : ne, !nl ? " in its pending edit" : ne ? ", and in its pending edit" : "");
        }
        if (cnt) cui_message("apprenticeCAM", "%s", m);
    }
    { int anyb = 0; for (int i = 0; i < F.nsolids; i++) if (F.solids[i].brep) anyb = 1; if (anyb) { scene_remesh_solids(); scene_reupload(); view_fit(0); } }   /* imported solids read from the project */
    cam_msg[0] = 0;                                      /* opening is silent (title bar shows the file; item 17) */
    overlay_dirty = 1;
    return 1;
}

/* a yes/no or integer config value of key (the Converters page's keys, FUN_1801d3ec0), else dflt */
static int cad_cfg(int key, int dflt) {
    char b[64]; mcam_config_value(1, key, b, sizeof b);
    if (!b[0]) return dflt;
    if (b[0] == 'y' || b[0] == 'Y') return 1;
    if (b[0] == 'n' || b[0] == 'N') return 0;
    return atoi(b);
}
/* FUN_180345830, the Open route of a converter's file: init_db (a new empty part, the system units kept), DoImport into it, then the report. A failed import leaves the
   empty part (init_db ran first in the original) */
static int open_cad(const char *path, int kind) {
    if (kind == CAD_DWG) { cui_message("Open", "%s: DWG / DWF files are not read here (Mastercam reads them with the Teigha library, which is not available): NOT DECODED.", path); return 0; }
    doc_clear_ops(); new_file(); doc_path[0] = 0;
    { CP(cad_doc_name, path); char *d = strrchr(cad_doc_name, '.'); if (d) strcpy(d, ".mcam"); }
    CadImportOpts o;
    o.get_solids = cad_cfg(3003, 1); o.get_edges = cad_cfg(3000, 0); o.repair = cad_cfg(3001, 0); o.stitch = cad_cfg(3011, 0); o.bad_surf_level = cad_cfg(3002, 10000);
    o.blank_ps = cad_cfg(3007, 1); o.break_df = cad_cfg(3008, 0); o.iges_tol = cad_cfg(3009, 0); o.iges_units = cad_cfg(3010, 1); o.ignore_colors = cad_cfg(3020, 0);
    o.stl_lines = cad_cfg(3019, 0);                        /* convSTLImportLines: default off = STL mesh (FUN_1803babd0, ~/mastercam-re/work/cadimp/dump/core_conv.c) */
    cad_tol_setup(mc_systol_units(mcam_is_metric(&F))->tol);
    char msg[2000] = "";
    int ok = cad_import_file(&F, path, kind, &o, geo_color, geo_level, msg, sizeof msg);
    F.main_level = geo_level;
    scene_remesh_solids(); scene_reupload(); view_fit(0);
    if (!ok) { cui_message("Open", "%s", msg); return 0; }
    cam_msg[0] = 0;
    if (strstr(msg, "Not imported:")) cui_message("Open", "%s\n\n%s", path, msg);
    return 1;
}

static int open_part_(const char *p) {
    if (!p || !p[0]) return 0;
    int units_was = mc_units_metric;                      /* IsMetric() before; ChangeConfiguration on open (cui_units_after_open) */
    char path[1100]; CP(path, p);
    if (!file_exists(path)) { cui_message("Open failed", "%s does not exist.", path); return 0; }
    int ok;
    int cad = cad_import_kind(path);
    if (cad) {
        ok = open_cad(path, cad);
        if (!ok) return 0;
        doc_dirty = 1; overlay_dirty = 1; sm_psolids_load(); recent_add(path);
        return 1;
    }
    if (is_project_file(path)) { ok = doc_read(path, NULL); if (ok) CP(doc_path, path); }
    else {
        char side[1200]; snprintf(side, sizeof side, "%s.mcamui", path);
        if (file_exists(side)) { ok = doc_read(side, path); if (ok) CP(doc_path, side); }
        else {
            if ((ok = load_file(path))) { doc_clear_ops(); planes_restore_part(); doc_path[0] = 0; cam_msg[0] = 0; geo_level = F.main_level;   /* set_main_level (FUN_1802d5220 L83) */
                mg_product_after_open();                  /* FUN_1802a07c0: the product of the part's machine group (cui_grpprops.c) */
                scene_reupload(); view_fit(0); }          /* load_file uploaded (and fitted) the scene before doc_clear_ops dropped the previous
                                                             document's solids (an extruded solid stayed drawn over the new part) */
            else cui_message("Open failed", "%s", status);
        }
    }
    if (!ok) return 0;                                    /* the previous document is untouched */
    cui_units_after_open(units_was);
    planes_restore_view();                                /* the construction depth, Gview and window of the part's view record (cui_planes.c) */
    doc_dirty = 0; overlay_dirty = 1;                     /* (mcamui also leaves the backstage: its caller) */
    pe_reset(); sm_psolids_load();                        /* (cui_pedit.c: the edit records of the previous part go) the Solids manager's solid rows: expanded as stored (ops header +0x0e) */
    recent_add(path);
    return 1;
}

int open_part(const char *p) { load_begin(); int ok = open_part_(p); load_end(); cam_load_nops = 0; return ok; }   /* LOAD-1: the progress window round it */

void doc_close(void) {
    doc_clear_ops(); unload_file();
    doc_path[0] = 0; doc_dirty = 0; cam_msg[0] = 0; overlay_dirty = 1;
}

/* doc_save_to (mcamui.c): the project is written with the .mcamui extension; saving is silent (item 17) */
int cui_doc_save_to(const char *path) {
    char p[1100]; CP(p, path);
    if (!is_project_file(p)) { size_t n = strlen(p); snprintf(p + n, sizeof p - n, ".mcamui"); }
    if (!doc_write(p)) return 0;
    CP(doc_path, p); doc_dirty = 0; recent_add(p);
    return 1;
}

/* doc_save (mcamui.c): Save writes the open project, else PART.mcamui beside the part; Save As (and an untitled
   document) asks with the dialog at the project's / part's folder and name (untitled.mcamui in the last recent file's
   folder for a new part) */
int cui_doc_save_target(int as, char *path, size_t np, char *dir, size_t nd, char *name, size_t nn) {
    if (!loaded && !ncamops) { cui_message("Save", "Nothing to save: open a part first."); return -1; }
    if (!as && doc_path[0]) { snprintf(path, np, "%s", doc_path); return 1; }
    if (!as && loaded && F.path[0]) { snprintf(path, np, "%s.mcamui", F.path); return 1; }
    snprintf(dir, nd, "."); snprintf(name, nn, "project.mcamui");
    const char *src = doc_path[0] ? doc_path : loaded ? F.path : "";
    if (!src[0]) { snprintf(name, nn, "untitled.mcamui"); if (nrecent_files) { const char *sl = path_sep_r(recent_files[0]); if (sl) snprintf(dir, nd, "%.*s", (int)(sl - recent_files[0]), recent_files[0]); } }
    if (src[0]) {
        const char *sl = path_sep_r(src);
        if (sl) snprintf(dir, nd, "%.*s", (int)(sl - src), src);
        snprintf(name, nn, "%s", sl ? sl + 1 : src);
        if (!is_project_file(name)) { char *d = strrchr(name, '.'); if (d) *d = 0; strncat(name, ".mcamui", nn - strlen(name) - 1); }
    }
    return 0;
}

void remove_stored_op(int id) {
    for (int i = 0; i < F.nops; i++) {
        if (F.ops[i].id != id) continue;
        int mine = 0; for (int j = 0; j < ncamops; j++) if (camops[j]->op_index == i) mine = 1;
        if (mine) return;
        dirty_forget_stored(id);                         /* its changed parameters (cui_dirty.c) go with it */
        mcam_remove_op(&F, i);
        for (int j = 0; j < ncamops; j++) if (camops[j]->op_index > i) camops[j]->op_index--;
        if (sel == i) sel = -1; else if (sel > i) sel--;
        msel_owner = -9;
        if (cui_hooks.ops_changed) cui_hooks.ops_changed();
        return;
    }
}

/* Save As "STEP Files" / "IGES Files" (ours: OpenCASCADE's writers, formats/cad_export.md): every solid of the document - the ones made here (not a Boolean's
   hidden tool solids), the imported ones and the part's (their XT converted by xt_occt) - not deleted; wireframe and surfaces are not written. 1 = written;
   msg says what was written, or why not */
int cui_cad_export(const char *path, char *msg, size_t nmsg) {
    size_t l = strlen(path);
    const char *dot = strrchr(path, '.');
    int kind = dot && (!strcasecmp(dot, ".igs") || !strcasecmp(dot, ".iges")) ? OCC_IGES : dot && (!strcasecmp(dot, ".stp") || !strcasecmp(dot, ".step")) ? OCC_STEP : 0;
    if (!l || !kind) { snprintf(msg, nmsg, "The file name must end in .stp, .step, .igs or .iges."); return 0; }
    int cap = nsbodies + (loaded ? F.nsolids : 0), n = 0, bad = 0;
    OccOut *out = calloc(cap ? cap : 1, sizeof *out); uint8_t **own = calloc(cap ? cap : 1, sizeof *own);
    for (int i = 0; i < nsbodies; i++) {
        if (BODY_GONE(&sbodies[i])) continue;           /* tool / deleted */
        size_t bn = 0; uint8_t *b = sbodies[i].occ ? ocs_brep(sbodies[i].occ, &bn) : NULL;
        if (!b) { bad++; continue; }
        own[n] = b; out[n].brep = b; out[n++].n = bn;
    }
    for (int i = 0; loaded && i < F.nsolids; i++) {
        const Solid *s = &F.solids[i];
        if (s->deleted) continue;
        if (s->brep) { out[n].brep = s->brep; out[n++].n = s->brep_n; continue; }
        if (!s->xt) continue;
        char e[256] = ""; OcsBody *ob = ocs_from_xt(s->xt, s->xt_size, feat_xt_scale(), e, sizeof e);
        size_t bn = 0; uint8_t *b = ob ? ocs_brep(ob, &bn) : NULL;
        if (ob) ocs_unref(ob);
        if (!b) { fprintf(stderr, "export: solid %d not converted: %s\n", i, e); bad++; continue; }
        own[n] = b; out[n].brep = b; out[n++].n = bn;
    }
    char err[256] = ""; int ok = 0;
    if (bad) snprintf(msg, nmsg, "Nothing was written: %d solid(s) could not be converted.", bad);   /* never a file with solids silently missing */
    else if (!n) snprintf(msg, nmsg, "There is no solid to export.");
    else if (!(ok = occt_cad_write(path, kind, out, n, !mcam_is_metric(&F), err, sizeof err))) snprintf(msg, nmsg, "%s", err);
    else snprintf(msg, nmsg, "%d solid(s) written (%s, %s). Wireframe, surfaces and toolpaths are not part of the file.", n, kind == OCC_STEP ? "STEP" : "IGES", kind == OCC_STEP || mcam_is_metric(&F) ? "millimetres" : "inches");
    for (int i = 0; i < cap; i++) free(own[i]);
    free(own); free(out);
    return ok;
}
