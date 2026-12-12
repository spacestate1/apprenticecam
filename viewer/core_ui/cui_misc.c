/* cui_misc.c - the remaining small UI models of viewer/mcamui.c, moved out in phase 8 of formats/qt_port_plan.md (names and
 * citations as they were there): the Configuration - Screen Grid page (mccoreres 1589), the Toolpaths manager's group
 * rename (TVM_EDITLABEL / OnEndlabeledit), the entity clipboard + Paste, the zoom window, Print / Help / About flags, the
 * backstage pages' templates and the Info page's values, the graphics cross cursor, the gallery tooltips' texts. */
#if !defined(_WIN32) && !defined(_GNU_SOURCE)
#define _GNU_SOURCE
#endif
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <time.h>
#include "paths.h"
#include "core_ui.h"
#include "mcsurf.h"
#include "mcam_saveops.h"

/* ------------------------------------------------------------------------------------------------ Screen Grid (1589) */
/* mccoreres dialog 1589 "Configuration - Screen Grid" (the Configuration page holding mcamxm.config [GRID SETTINGS]
   23002-23007): Spacing X / Y (25213 / 25217), Origin X / Y (25211 / 25215) + Select (25203: picking NOT PORTED, greyed),
   Snap Near / Always (25208 / 25206), Size (25204). Only the page's controls are drawn (x - 140 du, y - 15 du); the
   Configuration dialog around it is not ported. The invented style / height / colour / snap-switch / preset controls are
   gone. A typed number applies while it is typed (spacing / size > 0; the origin any number). */
int show_gridset;
char gs_txt[5][32]; int gs_inited;
double *gs_field(int k) { double *f[5] = { &grid.dx, &grid.dy, &grid.ox, &grid.oy, &grid.size }; return k >= 0 && k < 5 ? f[k] : NULL; }
void gs_fill(void) { for (int i = 0; i < 5; i++) snprintf(gs_txt[i], sizeof gs_txt[i], "%.5f", *gs_field(i)); gs_inited = 1; }
void gs_edit(int k) {
    char *e; double v = strtod(gs_txt[k], &e);
    if (e != gs_txt[k] && (k == 2 || k == 3 || v > 0)) { *gs_field(k) = v; overlay_dirty = 1; }
}
void gs_close(void) { show_gridset = 0; gs_inited = 0; }
/* the page's controls (exports/mccoreres_dialogs.tsv 1589; positions as drawn: x - 140, y - 15 du); k = the edit's field */
const GsCtl GS_1589[] = {
    { 25209, 'g', 150, 25, 115, 52, -1, "Spacing" }, { 25214, 's', 198, 40, 8, 8, -1, "X" }, { 25213, 'e', 214, 37, 40, 14, 0, "" },
    { 25218, 's', 198, 60, 8, 8, -1, "Y" }, { 25217, 'e', 214, 57, 40, 14, 1, "" },
    { 25202, 'g', 150, 79, 115, 72, -1, "Origin" }, { 25212, 's', 198, 91, 8, 14, -1, "X" }, { 25211, 'e', 214, 91, 40, 14, 2, "" },
    { 25216, 's', 198, 111, 8, 14, -1, "Y" }, { 25215, 'e', 214, 111, 40, 14, 3, "" }, { 25203, 'b', 238, 131, 16, 14, -1, "" },
    { 25207, 'g', 150, 155, 115, 42, -1, "Snap" }, { 25208, 'r', 159, 167, 53, 10, 1, "Near" }, { 25206, 'r', 159, 181, 53, 10, 2, "Always" },
    { 25205, 's', 188, 201, 15, 14, -1, "Size" }, { 25204, 'e', 214, 201, 40, 14, 4, "" }, { 0, 0, 0, 0, 0, 0, 0, NULL } };

/* ------------------------------------------------------------------------------------------------ group rename */
/* Toolpaths manager 3585 Rename (formats/opmanager_menu.md): TVM_EDITLABEL on the clicked group - an in-place edit of the
   tree item; OnEndlabeledit@180361440 / TpGrpList::CheckGroupName: the text is cut at the first ':', <= 259 chars; empty ->
   the old name stays; "Undefined" refused (4159), a name the other group has refused (4161). (mcamui showed a modal box
   "Rename" / "Name:" - its texts were not Mastercam's; both front ends now edit the tree item, phase 8.) */
AskBox ask;
static int ask_op = -1;                                  /* CM_OP_RENAME: the op (F.ops index) being renamed (below) */
void ask_open(int act, const char *title, const char *l1, const char *v1, const char *l2, const char *v2) {
    memset(&ask, 0, sizeof ask); ask.act = act; snprintf(ask.title, sizeof ask.title, "%s", title);
    snprintf(ask.l[0], sizeof ask.l[0], "%s", l1); snprintf(ask.v[0], sizeof ask.v[0], "%s", v1); ask.nf = 1;
    if (l2) { snprintf(ask.l[1], sizeof ask.l[1], "%s", l2); snprintf(ask.v[1], sizeof ask.v[1], "%s", v2); ask.nf = 2; }
}
void ask_ok(void) {
    if (ask.act == CM_GRP_RENAME) {                       /* OnEndlabeledit / CheckGroupName */
        char t[270]; snprintf(t, sizeof t, "%s", ask.v[0]); char *c = strchr(t, ':'); if (c) *c = 0;
        t[259] = 0;
        if (!t[0]) return;                                     /* empty: keeps the old name */
        if (!strcasecmp(t, "Undefined")) { cui_message("Toolpath Manager", "Naming a group 'UNDEFINED' is not allowed."); return; }
        if (!strcmp(t, cm_group == 2 ? tp_grp_name : mach_grp_name)) { cui_message("Toolpath Manager", "Group already exists with the same name."); return; }
        if (cm_group == 2 && cm_mgid && cm_mgid != F.grp_id) mg_rename_other(cm_mgid, t);   /* another machine group (machine_group.md 7) */
        else if (cm_group == 2) grp_set_name(t);               /* the machine group's record +4 (cui_grpprops.c: one source) */
        else snprintf(tp_grp_name, sizeof tp_grp_name, "%s", t);
        doc_dirty = 1;
    }
    else if (ask.act == CM_OP_RENAME) op_set_comment(ask_op, ask.v[0]);   /* OnEndlabeledit, op item (below) */
}
/* the edit ends: Enter / focus lost = OnEndlabeledit with the text, Esc = no text (the label stays) */
void ask_end(int commit) { if (commit) { int a = ask.act; ask_ok(); if (ask.act == a) ask.act = 0; } else ask.act = 0; }
void grp_rename_begin(void) { ask_open(CM_GRP_RENAME, "Rename", "", cm_group == 2 ? (cm_mgid ? mg_group_name(cm_mgid) : mach_grp_name) : tp_grp_name, NULL, NULL); }
int grp_renaming(int group) { return ask.act == CM_GRP_RENAME && cm_group == group; }   /* group 2 = the machine group, 1 = the toolpath group */

/* ------------------------------------------------------------------------------------------------ operation rename */
/* An operation's label edit in the Toolpaths manager (formats/opmanager_menu.md 3585 "Ops and groups are renamable").
   Started by the tree control itself: the Toolpaths dialog's tree (opmanres dialog 145 "Toolpaths", control 197, style
   0x5091082f) has TVS_EDITLABELS (8), so a click on the label of the item that is already selected starts the edit (the
   Windows tree control's own rule). Mastercam sends TVM_EDITLABEL itself only for groups (menu 3585 0xe01 is greyed unless a
   group item was right-clicked, opman_tree_all.c l.21183-21187 / l.22180-22188; CreateGroup l.37114).
   COpMgrTree::OnBeginlabeledit @1803609f0 (decomp/opman_handlers_d1.c l.326-466): refused for a disabled item, in the
   list-only manager, with Ctrl or Shift held (then a selection change), for lParam < -1; an op item (lParam = op id > 0):
   the edit control's text = the op's comment (GetOperationPtr(id) + 6), not the row text.
   COpMgrTree::OnEndlabeledit @180361440 (l.696-860), op item: nothing when the edit was cancelled (TVIF_TEXT clear / pszText
   NULL - Esc); else the op's record is read (DatabaseRetrieve), strcpy0(record + 0x6e, text, 0x78) - the whole field
   cleared, then at most 0x77 bytes copied (_mbsnbcpy_s _TRUNCATE, decomp/align/core_oplist.c strcpy0 @1806f44c0): no
   trimming, no refused text, an empty text clears the comment - then UpdateListAndDB(record, false, true) (mccore
   DatabaseUpdate @180907520: no time stamp, rewrite_ent -> db_has_changed = the part is modified; the op is NOT marked dirty -
   its toolpath stays, the dirty-dependent marks run only for an op already dirty), RefreshOperation(id) (InitTvItem: the row
   text rebuilt by InitTvOpText, " - " + comment only when not empty) and ReallySelectItem; *result = 0, so the tree does
   not keep the typed text itself. No message, no undo snapshot. */
static int camop_index(int i) { for (int j = 0; j < ncamops; j++) if (camops[j]->op_index == i) return j; return -1; }
int op_rename_begin(int i) {
    if (!loaded || i < 0 || i >= F.nops) return 0;
    ask_open(CM_OP_RENAME, "Rename", "", F.ops[i].comment, NULL, NULL); ask_op = i;   /* GetOperationPtr(id) + 6 */
    return 1;
}
int op_renaming(void) { return ask.act == CM_OP_RENAME ? ask_op : -1; }
void op_set_comment(int i, const char *s) {
    if (!loaded || i < 0 || i >= F.nops) return;
    char t[0x78]; memset(t, 0, sizeof t);                /* strcpy0(record + 0x6e, text, 0x78) */
    size_t n = strlen(s); if (n > sizeof t - 1) n = sizeof t - 1;   /* the text is ANSI (Windows-1252, single-byte: the front end
                                                                     converts, viewer-qt cp1252.h), so the byte cut is _mbsnbcpy_s's */
    memcpy(t, s, n);
    Op *o = &F.ops[i];
    int k = camop_index(i);
    if (k >= 0) snprintf(camops[k]->name, sizeof camops[k]->name, "%s", t);   /* an op of ours: the save writes CamOp.name to 0x6e */
    else if (o->raw && o->raw_n >= 0x6e + 0x78) { memcpy(o->raw + 0x6e, t, 0x78); o->cmt_edited = 1; }   /* a stored op: its record */
    CamOp *e = op_dirty_edit(i);                         /* a dirty op's waiting parameters are the op's own (its record's +6) */
    if (e) snprintf(e->name, sizeof e->name, "%s", t);
    snprintf(o->comment, sizeof o->comment, "%s", t);
    doc_dirty = 1;                                       /* rewrite_ent -> db_has_changed */
}

/* ------------------------------------------------------------------------------------------------ clipboard */
/* clipboard (Ctrl+X / Ctrl+C / Ctrl+V): entity definitions; Paste puts copies in the same place, selected */
static Clip *clip; int nclip;
static void clip_free(void) { for (int i = 0; i < nclip; i++) { free(clip[i].srec); free(clip[i].brec); free(clip[i].drec); } nclip = 0; }
int copy_selected(void) {
    clip_free();
    for (int i = 0; ent_sel && i < ent_sel_n && i < F.nents; i++) if (ent_sel[i] && F.ents[i].type && (!ENT_DRAFTING(F.ents[i].type) || F.ents[i].type == E_DIM) && F.ents[i].type != E_MESH) {
                                                          /* notes: copy / paste NOT PORTED; meshes: NOT PORTED; dimensions (DM-7 3): save_db's
                                                             get_raw_ent mask 0x3f1fff holds D_ID 0x40 - the record as it is (cui_dim.c) */
        const Ent *e = &F.ents[i]; Clip *nc = realloc(clip, sizeof(Clip) * (nclip + 1));
        if (!nc) { cui_message("apprenticeCAM", "Not enough memory for the clipboard."); clip_free(); return 0; }   /* ours */
        clip = nc; Clip c = { e->type, e->level, e->color, e->a, e->b, e->c, e->r, e->a0, e->sw, e->type == E_ARC ? e->vw : 0, { 0 }, NULL, NULL, 0, 0, 0, 0, i, NULL, { { 0 } }, -1 };
        if (e->type == E_DIM) {
            const unsigned char *E = dim_rec(i); if (!E) continue;
            c.drec = malloc(0x810); if (!c.drec) continue; memcpy(c.drec, E, 0x810);
            dim_clip_refs(i, c.dslot, &c.dbase);
            clip[nclip++] = c; continue;
        }
        if (e->type == E_SURF) {                          /* the record as stored, and a trimmed (D+0) / offset (D+0x20) surface's base: merge_db2
                                                             brings the referenced records along (ours: the record copy is the clipboard part) */
            const Surf *sf = &F.surfs[e->srf]; c.srec = malloc(sf->n); memcpy(c.srec, sf->rec, sf->n); c.sn = sf->n;
            const Surf *b = sf->kind == 10 ? mcam_surf_base(&F, sf) : NULL;
            if (sf->kind == 8 && sf->n >= 0x128) { int64_t be; memcpy(&be, sf->rec + 0x120, 8); b = mcs_surf(&F, be); }
            if (b) { c.brec = malloc(b->n); memcpy(c.brec, b->rec, b->n); c.bn = b->n; c.blevel = b->level; c.bcolor = b->color; }
            else if (sf->kind == 10 || sf->kind == 8) { free(c.srec); c.srec = NULL; continue; }   /* a base that cannot be found: left out */
        }
        if (e->type == E_SPLINE) {                        /* a spline curve: its class 8 / 0x80 record (merge_db2 copies the record as the other
                                                             entities'); one without its record is left out */
            if (e->crv < 0 || e->crv >= F.ncrvs) continue;
            const CurveRec *cr = &F.crvs[e->crv]; c.srec = malloc(cr->n); if (!c.srec) continue; memcpy(c.srec, cr->rec, cr->n); c.sn = cr->n;
        }
        if (c.vw) memcpy(c.vm, e->vm, sizeof c.vm);       /* a view arc keeps its view (formats/mcam.md "Arc views") */
        clip[nclip++] = c;
    }
    return nclip;
}
/* Paste (mccadutil runPaste -> FUN_180105610): a Paste panel with prompt 5457, Enter or Esc continues, then merge_db2
   adds the clipboard part in place; attribute overrides default off (the panel's checkbox names are NOT DECODED, so
   not offered). */
int paste_pending;
void paste_clip(void) {
    if (!nclip) { cam_msg[0] = 0; return; }
    paste_pending = 0;
    int from = F.nents, nmap = 0;
    for (int i = 0; i < nclip; i++) if (clip[i].src + 1 > nmap) nmap = clip[i].src + 1;
    int *map = calloc((size_t)nmap + 1, sizeof *map), *nd = calloc((size_t)nclip + 1, sizeof *nd), ndn = 0;   /* the old / new pairs
                                                             (wr_old_new_eptrs: copied entity -> pasted entity) */
    int (*dsl)[4][2] = calloc((size_t)nclip + 1, sizeof *dsl), *dba = calloc((size_t)nclip + 1, sizeof *dba);
    if (!map || !nd || !dsl || !dba) { free(map); free(nd); free(dsl); free(dba); cui_message("apprenticeCAM", "Not enough memory for the paste."); return; }   /* ours */
    for (int q = 0; q < nmap; q++) map[q] = -1;
    for (int i = 0; i < nclip; i++) {
        int k0 = F.nents;
        if (clip[i].type == E_DIM) {                      /* the record merged as it is; its references translated after the merge (cui_dim.c
                                                             dim_paste_fix: FUN_180290aa0 / FUN_1802f2480) */
            int k = clip[i].drec ? dim_paste_make(clip[i].drec) : -1;
            if (k >= 0) { nd[ndn] = k; memcpy(dsl[ndn], clip[i].dslot, sizeof dsl[ndn]); dba[ndn] = clip[i].dbase; ndn++; }
            if (k >= 0 && clip[i].src >= 0) map[clip[i].src] = k;
            continue;
        }
        if (clip[i].type == E_SURF) {
            uint8_t *r = malloc(clip[i].sn); memcpy(r, clip[i].srec, clip[i].sn);
            if (clip[i].brec) {                           /* the base first (blanked, as stored), the surface pointing at it */
                int bk = mcam_new_surf(&F, clip[i].brec, clip[i].bn, clip[i].blevel, clip[i].bcolor);
                Surf *bs = &F.surfs[F.ents[bk].srf]; bs->blanked = (bs->rec[5] & 1) != 0; F.ents[bk].blanked = bs->blanked;
                int64_t be = F.ents[bk].septr; memcpy(r + (r[0x68] == 8 ? 0x120 : 0x100), &be, 8);
            }
            mcam_new_surf(&F, r, clip[i].sn, clip[i].level, clip[i].color); free(r);
        } else if (clip[i].type == E_SPLINE) {            /* the curve record again (mcam_new_curve: the class 8 / 0x80 record, its polyline) */
            if (clip[i].srec) mcam_new_curve(&F, clip[i].srec, clip[i].sn, clip[i].level, clip[i].color);
        } else if (clip[i].type == E_ARC && clip[i].vw) mcam_new_arc_view_w(&F, clip[i].vw, clip[i].vm, clip[i].c, clip[i].r, clip[i].a0, clip[i].sw, clip[i].level, clip[i].color);
        else mcam_new_ent(&F, clip[i].type, clip[i].a, clip[i].b, clip[i].c, clip[i].r, clip[i].a0, clip[i].sw, clip[i].level, clip[i].color);
        if (F.nents > k0 && clip[i].src >= 0) map[clip[i].src] = F.nents - 1;   /* the record stored last (a surface after its base) */
    }
    int dtx = -1, dref = 0; const char *dwhy = NULL;
    if (ndn) dtx = dim_paste_fix(nd, (const int (*)[4][2])dsl, dba, ndn, map, nmap, &dref, &dwhy);
    free(map); free(nd); free(dsl); free(dba);
    if (F.nents > from) {                                 /* undo_ents_added, with the dimensions the paste's FUN_1802f2480 / regeneration changed */
        URec r = { U_ENTS_ADD, malloc(sizeof(int) * (F.nents - from)), malloc(sizeof(int) * (F.nents - from)), F.nents - from, NULL, NULL, 0 };
        for (int i = from; i < F.nents; i++) { r.ents[i - from] = i; r.types[i - from] = F.ents[i].type; }
        r.dtx = dtx + 1; undo_push(r);
    }
    if (ndn) { scene_draft_rebuild(); dr_scene(); }
    doc_dirty = 1; scene_surfs_update(0); scene_reupload(); overlay_dirty = 1;
    cam_msg[0] = 0;
    if (dref) snprintf(cam_msg, sizeof cam_msg, "%d dimension(s) not regenerated: %s", dref, dwhy ? dwhy : "refused");   /* (as the Move's) */
}
void edit_copy(void) { copy_selected(); cam_msg[0] = 0; }                                   /* OnEditCopy */
void edit_cut(void) { if (copy_selected()) delete_selected_ents(); else cam_msg[0] = 0; }   /* OnEditCut */
void edit_paste(void) { if (nclip) { paste_pending = 1; snprintf(cam_msg, sizeof cam_msg, "Choose any attributes to set to the current user settings - Press Enter or Esc to continue"); } }   /* OnEditPaste, 5457 */

/* ------------------------------------------------------------------------------------------------ zoom window, flags */
int zoom_window, zw_active, show_help, show_about, want_print, show_info;
void zoom_window_start(void) { zoom_window = 1; snprintf(cam_msg, sizeof cam_msg, "Specify zoom window"); }   /* OnScreenZoom */
/* Zoom window: the rectangle (view pixels) fills the view of vw x vh */
void zoom_window_done(float x0, float y0, float x1, float y1, int vw, int vh) {
    zw_active = 0; zoom_window = 0; cam_msg[0] = 0;
    float rw = x1 > x0 ? x1 - x0 : x0 - x1, rh = y1 > y0 ? y1 - y0 : y0 - y1;
    if (rw > 4 && rh > 4) {
        view_zoom_push();
        double cx, cy; view_px_to_view((x0 + x1) / 2.0f, (y0 + y1) / 2.0f, &cx, &cy);
        float k = rw / vw > rh / vh ? rw / vw : rh / vh;
        vcx = cx; vcy = cy; vht *= k;                      /* the rectangle fills the view */
    }
}
/* About apprenticeCAM (ours, formats/provenance_audit.md "Intentional deviations": Mastercam's dialog 103 is licence / version
   information) */
const char *const ABOUT_TEXT = "apprenticeCAM - an experimental CAM workbench (MIT License). Reads and writes .mcx-9 / .mcam part files, 2D toolpaths, posting. "
                               "Use at your own risk.";
/* Print (OnFilePrint, INTENTIONAL: a BMP of the window): the file next to the part / project */
void print_path(char *out, size_t n) {
    char dir[1100] = "."; const char *src = F.path[0] ? F.path : doc_path;
    const char *sl = path_sep_r(src); if (sl) snprintf(dir, sizeof dir, "%.*s", (int)(sl - src), src);
    snprintf(out, n, "%s" PATH_SEP_S "print-%ld.bmp", dir, (long)time(NULL));
}
void print_done(const char *out, int ok) { if (ok) snprintf(cam_msg, sizeof cam_msg, "Print: saved %s", out); else snprintf(cam_msg, sizeof cam_msg, "Print: cannot write %s", out); }

/* the graphics-window cursor: Mastercam's (gafres.dll CURSOR 4: a 17 px inverting cross, hotspot in the middle) over the
   view, the normal arrow over panels and dialogs; the cross is generated here, not copied. 32 x 32, 1 bpp rows of 4 bytes,
   data 1 + mask 0 = the inverted screen pixel (hotspot 15, 15) */
void cui_cross_cursor(unsigned char data[128], unsigned char mask[128]) {
    memset(data, 0, 128); memset(mask, 0, 128);
    for (int k = -8; k <= 8; k++) { int x = 15 + k, y = 15;
        data[y * 4 + x / 8] |= (unsigned char)(0x80 >> (x % 8)); data[(15 + k) * 4 + 15 / 8] |= (unsigned char)(0x80 >> (15 % 8)); }
}

/* the palette tooltips' description texts are Mastercam's, so they are not shipped: setup_from_install.py writes
   <config dir>/gallery_tips.tsv from the user's own install (tools/gen_gallery_tips.py; MCAMUI_GALLERY_TIPS = another
   file). Without it the tooltips are the item names only. */
typedef struct { char key[128], tip[400]; } GalTip;
static GalTip *gtips; static int ngtips = -1;
const char *gal_tip(const char *key) {
    if (ngtips < 0) {
        ngtips = 0; char p[1100]; const char *e = getenv("MCAMUI_GALLERY_TIPS");
        if (e) snprintf(p, sizeof p, "%s", e); else config_file(p, sizeof p, "gallery_tips.tsv");
        FILE *f = fopen(p, "r"); char line[600]; int cap = 0;
        while (f && fgets(line, sizeof line, f)) {
            line[strcspn(line, "\r\n")] = 0; char *t = strchr(line, '\t'); if (!t) continue; *t++ = 0;
            if (ngtips == cap) { cap = cap ? cap * 2 : 512; gtips = realloc(gtips, cap * sizeof *gtips); }
            snprintf(gtips[ngtips].key, sizeof gtips[ngtips].key, "%s", line); snprintf(gtips[ngtips].tip, sizeof gtips[ngtips].tip, "%s", t); ngtips++;
        }
        if (f) fclose(f);
    }
    for (int i = 0; i < ngtips; i++) if (!strcmp(gtips[i].key, key)) return gtips[i].tip;
    return NULL;
}

/* ------------------------------------------------------------------------------------------------ backstage */
/* backstage pages: ribbonuires.dll dialog templates (exports/ribbonuires_dialogs.tsv, generated) - id, class (0 static,
   1 button, 2 edit, 3 list box, 4 up-down), x y w h in dialog units, text (\n = a line break in the caption) */
const BsCtl BS_105[] = {
    { 1057, 0, 24, 0, 139, 34, "Convert" }, { 1054, 1, 24, 34, 56, 44, "&Migration Wizard" }, { 1061, 0, 94, 34, 193, 18, "Migration Wizard" },
    { 1058, 0, 94, 52, 193, 26, "" }, { 1055, 1, 24, 88, 56, 44, "&Import\nFolder" }, { 1062, 0, 94, 88, 193, 16, "Import Folder" },
    { 1059, 0, 94, 104, 193, 27, "" }, { 1056, 1, 24, 142, 56, 44, "&Export\nFolder" }, { 1063, 0, 94, 142, 193, 16, "Export Folder" },
    { 1060, 0, 94, 158, 193, 27, "" }, { 106, 0, 293, 8, 1, 187, "" }, { 0, 0, 0, 0, 0, 0, NULL } };
const BsCtl BS_107[] = {
    { 1057, 0, 24, 0, 318, 34, "Info" }, { 1094, 1, 24, 34, 56, 44, "&Project Manager" }, { 1095, 0, 94, 34, 248, 18, "Project Manager" },
    { 1096, 0, 94, 52, 248, 26, "Use the Project Manager to specify the types of files to save in your project folder. Specifying these file types lets you keep all project files in a single place." },
    { 1097, 1, 24, 87, 56, 44, "&Change Recognition" }, { 1098, 0, 94, 88, 248, 16, "Change Recognition" },
    { 1100, 0, 94, 104, 248, 27, "Compare the geometry of two versions of a part file, identify changed geometry, view the status of affected operations, and make decisions on updating the original file." },
    { 1102, 1, 24, 142, 56, 44, "&Track\nChanges" }, { 1104, 0, 94, 142, 248, 16, "Track Changes" }, { 1106, 0, 94, 158, 248, 27, "" },
    { 1107, 1, 24, 196, 56, 44, "&AutoSave / Backup" }, { 1108, 0, 94, 196, 248, 16, "AutoSave / Backup" }, { 1109, 0, 94, 212, 248, 27, "" },
    { 1110, 1, 24, 249, 56, 44, "&Repair\nFile" }, { 1111, 0, 94, 249, 248, 16, "Repair File" },
    { 1112, 0, 94, 265, 248, 27, "Perform routine maintenance on the current file to improve performance and ensure file integrity." },
    { 106, 0, 342, 9, 1, 281, "" }, { 1116, 0, 354, 50, 66, 10, "Name" }, { 1171, 0, 429, 50, 176, 10, "" }, { 1117, 0, 354, 62, 66, 10, "Type" },
    { 1172, 0, 429, 62, 176, 10, "" }, { 1122, 0, 354, 74, 66, 10, "Folder Path" }, { 1177, 0, 429, 74, 176, 10, "" }, { 1115, 0, 354, 86, 66, 10, "Size" },
    { 1170, 0, 429, 86, 176, 10, "" }, { 1119, 0, 354, 98, 66, 10, "Units" }, { 1174, 0, 429, 98, 176, 10, "" }, { 1118, 0, 354, 110, 66, 10, "Descriptor" },
    { 1173, 2, 425, 109, 180, 62, "" }, { 1113, 0, 354, 183, 251, 12, "Related Dates" }, { 1120, 0, 354, 198, 66, 10, "Last Modified" },
    { 1175, 0, 429, 198, 176, 10, "" }, { 1121, 0, 354, 210, 66, 10, "Created" }, { 1176, 0, 429, 210, 176, 10, "" },
    { 1093, 0, 354, 34, 251, 12, "Properties" }, { 0, 0, 0, 0, 0, 0, NULL } };
const BsCtl BS_111[] = {
    { 1057, 0, 24, 0, 139, 34, "Community" }, { 1065, 1, 24, 34, 56, 44, "&Link\nAccount" }, { 1066, 0, 93, 34, 193, 18, "" }, { 1067, 0, 93, 52, 193, 26, "" },
    { 1068, 1, 24, 88, 56, 44, "&Feedback Program" }, { 1069, 0, 93, 88, 193, 16, "Customer Feedback Program" },
    { 1073, 0, 93, 104, 193, 27, "Manage your Customer Feedback Program settings. This voluntary program guides our quality and product improvement efforts, and future development plans." },
    { 1070, 1, 24, 142, 56, 44, "&Satisfaction Survey" }, { 1071, 0, 93, 142, 193, 16, "Customer Satisfaction Survey" }, { 1072, 0, 93, 158, 193, 27, "" },
    { 0, 0, 0, 0, 0, 0, NULL } };
const BsCtl BS_115[] = {
    { 1057, 0, 24, 0, 139, 34, "Help" }, { 1089, 1, 24, 34, 56, 44, "&What's\nNew" }, { 1090, 0, 94, 34, 194, 16, "What's New" }, { 1091, 0, 94, 50, 194, 27, "" },
    { 1083, 1, 24, 88, 56, 44, "&Contents" }, { 1084, 0, 94, 88, 194, 18, "Contents" }, { 1085, 0, 94, 106, 194, 26, "" },
    { 1086, 1, 24, 142, 56, 44, "&Tutorials" }, { 1087, 0, 94, 142, 194, 16, "Tutorials" }, { 1088, 0, 94, 158, 194, 27, "" },
    { 1093, 1, 24, 196, 56, 44, "&ReadMe" }, { 1094, 0, 94, 196, 194, 16, "ReadMe" },
    { 1095, 0, 94, 212, 194, 27, "Learn about last-minute fixes and enhancements. Requires Adobe Acrobat(R) Reader(R). " },
    { 1076, 1, 24, 250, 56, 44, "Check for &Updates" }, { 1079, 0, 94, 250, 194, 16, "Check for Updates" }, { 1078, 0, 94, 266, 194, 27, "" },
    { 1077, 1, 24, 304, 56, 44, "&Network\nLicensing" }, { 1080, 0, 94, 304, 194, 16, "Network Licensing" }, { 1081, 0, 94, 320, 194, 27, "" },
    { 106, 0, 287, 9, 1, 330, "" }, { 1058, 0, 305, 34, 265, 12, "Product Information" }, { 1092, 0, 305, 52, 15, 11, "" }, { 1105, 0, 305, 91, 265, 12, "" },
    { 1099, 1, 305, 106, 56, 44, "&About apprenticeCAM" }, { 1103, 0, 377, 106, 193, 16, "About apprenticeCAM" }, { 1101, 0, 377, 122, 193, 27, "" },
    { 1211, 0, 306, 159, 264, 12, "Licensing" }, { 1212, 0, 306, 174, 94, 10, "License Type" }, { 1214, 0, 408, 174, 162, 10, "" },
    { 1213, 0, 306, 186, 94, 10, "License Number" }, { 1215, 0, 408, 186, 162, 10, "" }, { 1216, 0, 306, 198, 94, 10, "Version Type" },
    { 1217, 0, 408, 198, 162, 10, "" }, { 1218, 0, 306, 210, 94, 10, "Maintenance Expires" }, { 1220, 0, 408, 210, 162, 10, "" }, { 0, 0, 0, 0, 0, 0, NULL } };
const BsCtl BS_129[] = { { 1058, 0, 7, 7, 301, 16, "Recent Documents" }, { 1125, 3, 7, 23, 301, 151, "" }, { 0, 0, 0, 0, 0, 0, NULL } };
const BsCtl BS_130[] = {
    { 1058, 0, 7, 7, 295, 16, "Computer" }, { 1059, 0, 7, 23, 295, 15, "Recent Folders" }, { 1061, 0, 7, 38, 295, 126, "" }, { 1126, 3, 7, 38, 183, 19, "" },
    { 1127, 1, 7, 173, 56, 52, "&Browse" }, { 0, 0, 0, 0, 0, 0, NULL } };
const BsCtl BS_140[] = {
    { 1057, 0, 20, 0, 180, 34, "Print" }, { 1131, 1, 20, 34, 56, 44, "&Print" }, { 1132, 0, 89, 36, 70, 8, "Copies:" }, { 1133, 2, 165, 34, 38, 14, "" },
    { 1134, 4, 191, 34, 11, 14, "" }, { 1135, 0, 20, 86, 180, 19, "Printer" }, { 1136, 1, 20, 105, 182, 28, "" }, { 1138, 1, 143, 136, 59, 14, "Printer Properties" },
    { 1137, 0, 20, 151, 180, 19, "Settings" }, { 1139, 1, 20, 170, 182, 28, "" }, { 1140, 1, 20, 201, 182, 28, "" }, { 1143, 1, 143, 234, 59, 14, "Page Setup" },
    { 1197, 0, 210, 34, 223, 217, "" }, { 1147, 1, 261, 114, 154, 76, "" }, { 0, 0, 0, 0, 0, 0, NULL } };
int bs_count(const BsCtl *c) { int n = 0; while (c[n].text) n++; return n; }
/* File tab = BCGP backstage view, IDR_BCGP_RIBBON_XML CATEGORY_BACKSTAGE: its 15 entries in order. Pages (forms,
   ribbonui BackstagePage*View / property sheets) show the ribbonuires dialog templates above; commands run and close
   the backstage. icon = INDEX_SMALL in IDR_BCGP_IMAGE_CATEGORY_BACKSTAGE_SMALL (pages have none). Here: New, Save,
   Open (recent documents / Browse), Save As (Browse) and Help > About work; the rest is greyed (NOT DONE).
   The page buttons' images (set in ribbonui's form code) and the Info page's property values are NOT DECODED. */
const BsItem BS_ITEMS[BS_NITEMS] = {
    { "Info", 107, -1, 0 }, { "New", 0, 0, BS_CMD_NEW }, { "Open", -1, -1, 0 }, { "Open in Editor", 0, 1, 0 }, { "Merge", 0, 2, 0 },
    { "Save", 0, 3, BS_CMD_SAVE }, { "Save As", -2, -1, 0 }, { "Save Some", 0, 4, 0 }, { "Zip2Go", 0, 5, 0 }, { "Convert", 105, -1, 0 },
    { "Print", 140, -1, 0 }, { "Help", 115, -1, 0 }, { "Community", 111, -1, 0 }, { "Configuration", 0, 6, BS_CMD_CONFIG }, { "Options", 0, 7, 0 } };
const BsCtl *bs_page_ctls(int page, int *n) {
    const BsCtl *c = page == 107 ? BS_107 : page == 105 ? BS_105 : page == 140 ? BS_140 : page == 115 ? BS_115 : page == 111 ? BS_111 : page == 129 ? BS_129 : page == 130 ? BS_130 : NULL;
    if (n) *n = c ? bs_count(c) : 0;
    return c;
}
/* the live buttons of a page: Help 115 > About (1099; mcamui called run_local("About"), which did nothing - both front ends
   now open the About window as OnAppAbout does, phase 8), Computer 130 > Browse (1127) */
int bs_live(int page, int id) { return (page == 115 && id == 1099) || (page == 130 && id == 1127); }
/* Info values (formats/ui.md "File tab Info page"):
   host callback = mastercam.dll BackstagePageInfoManager slot 6 FUN_1800fa5b0: CFileFind on the geometry file name.
   Found: name = GetFileName, type = FUN_1800fa440 (shell type name, SHGetFileInfo SHGFI_TYPENAME - no Windows
   shell here: blank), folder = GetRoot (with its trailing separator), size = GetLength, units = IsMetric,
   descriptor = get_descr_info (NOT DECODED: blank), modified = GetLastWriteTime, created = GetCreationTime.
   Not found: name = the file name unless it is default_geo_filename ("" then), folder "", size 0, created =
   app +0x8d8 (NOT DECODED: blank). ribbonui then shows 193 / 201 / size 198-200 / dates 197 (formats/ui.md). */
int bs_info_values(BsInfoVal *v, int cap) {
    static char fold[700], sz[32], mod[128], cre[128];
    struct stat st; int saved = loaded && F.path[0] && stat(F.path, &st) == 0;
    const char *base = F.path[0] ? (path_sep_r(F.path) ? path_sep_r(F.path) + 1 : F.path) : "";
    fold[0] = sz[0] = mod[0] = cre[0] = 0;
    if (saved) {
        snprintf(fold, sizeof fold, "%.*s", (int)(base - F.path), F.path);
        long long b = (long long)st.st_size;                   /* ribbonui FUN_18006d480 */
        if (b < 0x400) snprintf(sz, sizeof sz, "%d KB", 1);
        else if (b < 0x100000) snprintf(sz, sizeof sz, "%lld KB", b >> 10);
        else if (b < 0x40000000) snprintf(sz, sizeof sz, "%lld MB", b >> 20);
        else snprintf(sz, sizeof sz, "%lld GB", b >> 30);
        struct tm tmm; if (local_time(st.st_mtime, &tmm)) strftime(mod, sizeof mod, "%a %b %d %H:%M:%S %Y", &tmm);   /* 197 */
        time_t bt = file_btime(F.path); struct tm tb;  /* platform.h */
        if (bt && local_time(bt, &tb)) strftime(cre, sizeof cre, "%a %b %d %H:%M:%S %Y", &tb);
    }
    const char *unsaved = loaded && base[0] ? "Not saved in current version" : "Not saved yet";   /* 201 / 193 */
    BsInfoVal V[] = { { 1171, saved ? base : unsaved }, { 1177, saved ? fold : unsaved },
        { 1170, saved ? sz : unsaved }, { 1174, loaded ? (mcam_is_metric(&F) ? "Metric" : "Inch") : NULL },
        { 1175, saved ? mod : NULL }, { 1176, saved ? cre : NULL },
        { 1173, saved ? NULL : "Not saved yet" } };            /* the descriptor's cue banner: 193 when not saved */
    int n = 0;
    for (size_t k = 0; k < sizeof V / sizeof V[0] && n < cap; k++) if (V[k].t && V[k].t[0]) v[n++] = V[k];
    return n;
}

/* tests: the state of the dialogs of this file (MCAMUI_MISCDUMP=1, both apps) */
void misc_dump(void) {
    if (show_gridset) printf("    grid %.5f %.5f %.5f %.5f %.5f snap %d mode %d '%s' '%s' '%s' '%s' '%s'\n", grid.dx, grid.dy, grid.ox, grid.oy, grid.size, grid.snap, grid.snap_mode,
                             gs_txt[0], gs_txt[1], gs_txt[2], gs_txt[3], gs_txt[4]);
    if (ask.act == CM_OP_RENAME) printf("    (rename op %d: '%s')\n", ask_op + 1, ask.v[0]);
    else if (ask.act) printf("    (rename %s: '%s')\n", cm_group == 2 ? "machine group" : "toolpath group", ask.v[0]);
    if (nclip || paste_pending) printf("    clip %d%s\n", nclip, paste_pending ? " (paste prompt)" : "");
    if (zoom_window || zw_active) printf("    (zoom window %d)\n", zw_active);
    if (show_help || show_about || show_info) printf("    help %d about %d info %d\n", show_help, show_about, show_info);
    printf("    groups '%s' / '%s' grid %.5f %.5f %.5f %.5f %.5f mode %d\n", mach_grp_name, tp_grp_name, grid.dx, grid.dy, grid.ox, grid.oy, grid.size, grid.snap_mode);
    printf("    view %.4f %.4f %.4f\n", vcx, vcy, vht);           /* depends on the view's size: not compared between the front ends */
}
/* script steps (as mcamui run_script): ask:V1|V2 (fill the open input / rename edit and press OK / Enter); ours: gridset:K=V
   (a grid edit typed), gridsnap:1|2, gridclose, askcancel, rename (Groups > Rename on cm_group), zoomwin:X0,Y0,X1,Y1 (view
   pixels), paste (Enter on the Paste prompt) */
int cui_misc_script(const char *st, const char *arg, int vw, int vh) {
#define IS(x) (!strcmp(st, x))
    if (IS("ask") && arg) {                 /* ask:V1|V2 - fill the open input box and press OK */
        if (!ask.act) { printf("    (no input box)\n"); return 1; }
        char tmp[600]; snprintf(tmp, sizeof tmp, "%s", arg); char *bar = strchr(tmp, '|'); if (bar) { *bar = 0; snprintf(ask.v[1], sizeof ask.v[1], "%s", bar + 1); }
        snprintf(ask.v[0], sizeof ask.v[0], "%s", tmp); int a = ask.act; ask_ok(); if (ask.act == a) ask.act = 0;
        const char *mt = NULL, *mx = NULL; int shown = cui_hooks.msg_open && cui_hooks.msg_open(&mt, &mx);
        printf("    groups: '%s' / '%s'%s%s\n", mach_grp_name, tp_grp_name, shown ? " | message: " : "", shown ? mx : "");
        if (shown && cui_hooks.msg_close) cui_hooks.msg_close();
        return 1;
    }
    if (IS("askcancel")) { ask_end(0); return 1; }
    if (IS("rename")) { grp_rename_begin(); return 1; }
    if (IS("oprename") && arg) {                  /* ours: oprename:N - the label edit of the tree's op N starts (a click on its row, then a
                                                     click on its selected label: OnBeginlabeledit); ask:TEXT ends it (Enter), askcancel = Esc */
        int i = atoi(arg) - 1;
        if (i >= 0 && i < F.nops) { op_click(i, 0, 0); op_rename_begin(i); } else printf("    (no op %s)\n", arg);
        return 1;
    }
    if (IS("gridset") && arg && show_gridset) { int k = atoi(arg); const char *eq = strchr(arg, '='); if (eq && k >= 0 && k < 5) { if (!gs_inited) gs_fill(); snprintf(gs_txt[k], sizeof gs_txt[k], "%s", eq + 1); gs_edit(k); } return 1; }
    if (IS("gridsnap") && arg && show_gridset) { grid.snap_mode = atoi(arg); return 1; }
    if (IS("gridclose")) { gs_close(); return 1; }
    if (IS("zoomwin") && arg && zoom_window) { float a[4] = { 0 }; sscanf(arg, "%f,%f,%f,%f", &a[0], &a[1], &a[2], &a[3]); zoom_window_done(a[0], a[1], a[2], a[3], vw, vh); return 1; }
    if (IS("paste") && paste_pending) { paste_clip(); return 1; }
    if (IS("units") && arg) { cui_units_change(atoi(arg)); units_dump(); return 1; }   /* the Configuration's Current: combo, then OK (FUN_180170520; askyes answers
                                                     the scale question); the start-up units are not touched (the Start / Exit page's own combo) */
    if (IS("startunits") && arg) { cui_startup_units_store(atoi(arg) != 0); units_dump(); return 1; }   /* the Start / Exit page's start-up Configuration
                                                     combo set to mcamxm.config / mcamx.config (FUN_1801ad0c0 -> FUN_1801c6ed0), then OK */
    if (IS("unitsdump")) { units_dump(); return 1; }
    return 0;
#undef IS
}

/* the Quick Access Toolbar of the user's CONFIG/Mastercam.Workspace: QuickAccessToolbarCommands (u16 count, then u32 command
   ids, 0 = separator) resolved by QATFunctionTable ("id:App.Function,..."); "" = a separator (mcamui.c draw_qat's parse; the
   parity check lists them) */
int cui_qat_load(char fn[16][64]) {
    int nq = 0;
    char wsp[1100]; FILE *f = fopen(site_file(wsp, sizeof wsp, "user", "CONFIG/Mastercam.Workspace"), "r");
    static char line[8192]; char table[4096] = "", cmds[512] = "";
    while (f && fgets(line, sizeof line, f)) {
        char *p;
        if ((p = strstr(line, "<QATFunctionTable>\"")) != NULL) { p += 19; char *e = strchr(p, '"'); if (e) { *e = 0; snprintf(table, sizeof table, "%s", p); } }
        if ((p = strstr(line, "<QuickAccessToolbarCommands>\"")) != NULL) { p += 29; char *e = strchr(p, '"'); if (e) { *e = 0; snprintf(cmds, sizeof cmds, "%s", p); } }
    }
    if (f) fclose(f);
    size_t L = strlen(cmds);
    for (size_t o = 4; o + 8 <= L && nq < 16; o += 8) {      /* little-endian u32 per 8 hex digits after the u16 count */
        unsigned b[4]; if (sscanf(cmds + o, "%2x%2x%2x%2x", &b[0], &b[1], &b[2], &b[3]) != 4) break;
        unsigned id = b[0] | b[1] << 8 | b[2] << 16 | b[3] << 24;
        if (!id) { fn[nq++][0] = 0; continue; }
        char key[16]; snprintf(key, sizeof key, "%u:", id);
        const char *q = table; const char *hit = NULL;
        while ((q = strstr(q, key)) != NULL) { if (q == table || q[-1] == ',') { hit = q + strlen(key); break; } q++; }
        if (!hit) continue;
        const char *dot = strchr(hit, '.'), *end = strchr(hit, ','); if (!end) end = hit + strlen(hit);
        if (!dot || dot > end) continue;
        if (strncmp(hit, "Mastercam.", 10) == 0) snprintf(fn[nq], 64, "%.*s", (int)(end - dot - 1), dot + 1);
        else snprintf(fn[nq], 64, "%.*s", (int)(end - hit), hit);    /* add-in: App.Function */
        nq++;
    }
    return nq;
}

/* ------------------------------------------------------------------------------------------------ units (formats/units.md) */
/* The System Configuration dialog (mccoreres 282, CConfigDlg) "Current:" combo (2056) lists the configuration files with their
   units, "mcamx.config (English)" / "mcamxm.config (Metric)" (mccoreres 4962 / 4963). Selecting one (FUN_180175420 ->
   FUN_1801756a0) reads it (ReadCfgFile), makes it the current configuration (SetCurrentCfgFilename) and sets the system units
   from its item 1 "File is metric?" (SetUnits); OK (FUN_180170520) then, when the units differ from the ones the dialog opened
   with: an empty part -> init_db; else fmu_scale_yn asks "Scale current part to Metric?" / "...English?" (5304 / 5303): Yes ->
   fmu_scale_db (every geometry entity x 25.4 / 1 / 25.4 about the origin; here points, lines, arcs, splines and surfaces of kinds
   0 / 1 / 10, cui_xform.c xf_scale_all), No -> the numbers stay (sld_scale_sldBodies keeps the
   solids' size in the new units: NOT PORTED, the solids here are not rescaled either way); then RefreshStatusBar.
   SetUnits itself converts every RegisterVariable'd session value (FUN_1805f9da0) and stamps the units every record is saved with
   (FUN_1808c4ce0: version entity +0x6f, record +0x4d). decomp/units/core_units.c, core_cfgcallers.c, core_scale.c. */
const char *cui_units_config(int metric) { return metric ? "mcamxm.config (Metric)" : "mcamx.config (English)"; }
/* The start-up units (formats/units.md 10). Mastercam 2017 startup FUN_1801cc690 (decomp/units/core_cfgcallers.c l.384-424): without a
   startupConfig (only the command line sets it: mastercam.dll CMastercamApp::parseCommandLineLookingForConfig is its one reader /
   writer outside mccore) the configuration is FUN_1801c5500(getMastercamDefaultUnits() == 1) = mcamxm.config / mcamx.config, read,
   and SetUnits(its item 1). getMastercamDefaultUnits = CMastercamApp::get_ini_units (mastercam.dll 0x18029b790):
   getStringFromRegistry("Startup-Units") - mccore 0x1805f8a30: HKCU then HKLM "Software\CNC Software, Inc.\Mastercam 2017" - metric
   when the value is 'M' / 'm' ((c + 0xb3) & 0xdf == 0), inch otherwise. setMastercamDefaultUnits = set_ini_units (0x18029d1d0):
   putStringIntoRegistry (HKCU only) "M" / "E"; its one caller is FUN_180170520 (l.3127-3130), the branch that puts back the
   configuration file and Startup-Units the dialog opened with (+0x830 / +0x829, set by the init FUN_180170cd0) - a guess: the Cancel
   path (it runs when dlg+8 == 0; not traced further).
   The writer of a new value is the Start / Exit page (CfgPageStartExitDialog, mccoreres 317, ctor mccore FUN_1801ab0d0): its
   "Startup settings" > "Configuration" combo (control 2056, DDX FUN_1801ab580 0x808 at +0x44e0, filled by FUN_1801abac0 with the
   configuration files) - on a selection FUN_1801ad0c0 -> FUN_1801c6ed0 writes HKCU "...\StartUp" UserCfg = the file and
   "Startup-Units" = "M" when that file is metric, "I" otherwise (FUN_1801b5c80: the file's item 1 / 809 answered 'Y' or 2; strings
   mccore 0x180d25188 "M", 0x180d254f0 "I"). It is independent of the Current: combo and of the same page's "Current configuration's
   units" Inch / Metric (0x841 radio on +0x10820, FUN_1801ad3f0: SetUnits of the current configuration only).
   Ours: the value is kept in <config dir>/startup.conf as the line "Startup-Units M|I", written by the OK (net effect of
   Mastercam's write-on-select + restore-on-cancel); UserCfg is not kept (only the two default files exist here, and their units
   pick the file). A missing value: Mastercam reads HKLM next (the
   installer's: the user's X9 / X4 keys hold 'M') and is inch without either; here metric (user decision UNITS-1: the default stays
   metric). Test runs (MCAMUI_SCRIPT / MCAMUI_EVENTS / --shot) neither read nor write it unless MCAMUI_KEEP_SETTINGS=1, so the
   golden scenes start metric whatever the user chose. */
static int su_test_run;
static void su_file(char *p, size_t n) { char dir[1100]; config_dir_make(dir, sizeof dir); path_join(p, n, dir, "startup.conf"); }
static int su_read(void) {
    char p[1200], line[256]; su_file(p, sizeof p); FILE *f = fopen(p, "r"); int m = 1;
    if (!f) return m;
    while (fgets(line, sizeof line, f)) { char v = 0; if (sscanf(line, "Startup-Units %c", &v) == 1) m = ((unsigned char)(v + 0xb3) & 0xdf) == 0; }
    fclose(f);
    return m;
}
int cui_startup_units_load(int test_run) {
    su_test_run = test_run && !getenv("MCAMUI_KEEP_SETTINGS");
    return su_test_run ? 1 : su_read();
}
void cui_startup_units_store(int metric) {
    if (su_test_run) return;
    char p[1200]; su_file(p, sizeof p); FILE *f = fopen(p, "w"); if (!f) return;
    fprintf(f, "Startup-Units %s\n", metric ? "M" : "I");   /* FUN_1801c6ed0 */
    fclose(f);
}
int cui_startup_units(void) { return su_test_run ? 1 : su_read(); }   /* the stored value (the Configuration dialog's Start-up combo) */
/* RegisterVariable(&v, metric, inch) (mccore 0x1805fa3a0, decomp/units/core_cfgchange.c l.57-98; FUN_1805fa590 core_units.c l.685-728):
   the first registration of v sets it to the value of the current units (IsMetric() picks which of RegisterVariableMetric /
   RegisterVariableEnglish runs first: "*param_1 = param_2") and keeps {v, units, ratio = metric / inch}; registering v again changes
   nothing (the value stays, as the commands' session statics do). SetUnits -> FUN_1805f9da0 (core_units.c l.730-): every entry not in
   the new units: to metric v *= ratio, to inch v /= ratio. Ours for the session values that are plain doubles of core_ui (Thicken,
   the drill point dialog's arc mask, ...); Extrude / Fillet keep their own (ex_units / fl_units), the wireframe / surface panels
   geo_units_convert (cui_geo.c). Table: formats/units.md 12. */
typedef struct { double *v; double ratio; int metric; } RegVar;
static RegVar rv_tab[64]; static int rv_n;
void cui_regvar(double *v, double metric, double inch) {
    for (int i = 0; i < rv_n; i++) if (rv_tab[i].v == v) return;
    if (rv_n >= (int)(sizeof rv_tab / sizeof rv_tab[0])) return;
    int m = cui_sys_metric();
    *v = m ? metric : inch;
    rv_tab[rv_n].v = v; rv_tab[rv_n].ratio = metric / inch; rv_tab[rv_n].metric = m; rv_n++;
}
static void cui_regvar_convert(int m) {
    for (int i = 0; i < rv_n; i++) if (rv_tab[i].metric != m) {
        *rv_tab[i].v = m ? *rv_tab[i].v * rv_tab[i].ratio : *rv_tab[i].v / rv_tab[i].ratio;
        rv_tab[i].metric = m;
    }
}
/* a WPF function panel's number (formats/units.md 11): EvaluatorBox.SetTextFromValue (cncsoftware.controls EvaluatorBox.cs l.817 / 843)
   string.Format(InvariantCulture, "{0:F<DecimalPrecision>}"); FunctionPanelEditableDouble's ctor (mastercam.dll 0x18018ffb0,
   decomp/mastercam_autocomplete.c l.52-54) binds DecimalPrecision = n_places_an = config 29003 of the current configuration (cfg_places;
   4 when not read, as cui_toolpage.c). .NET's F format rounds half away from zero; printf's %.*f rounds the binary value - the same text
   except for an exact binary tie (NOT DECODED here: none of the shown values is one). */
const char *cui_panel_num(double v, char *buf, size_t n) {
    int pl = cfg_places >= 0 ? cfg_places : 4;
    snprintf(buf, n, "%.*f", pl, v);
    if (buf[0] == '-') { int z = 1; for (const char *q = buf + 1; *q; q++) if (*q != '0' && *q != '.') z = 0; if (z) memmove(buf, buf + 1, strlen(buf)); }   /* .NET Core 3+ prints "-0.000"; .NET Framework 4 (Mastercam 2017's) "0.000" */
    return buf;
}
int cui_units_set(int metric, int scale) {
    metric = metric ? 1 : 0;
    int was = mcam_is_metric(&F);
    if (was == metric) return 0;                                /* ChangeConfiguration: same units - nothing */
    int n = 0, skipped = 0, nent = 0;
    for (int i = 0; loaded && i < F.nents; i++) nent += F.ents[i].type != 0;
    mc_units_metric = metric;                                   /* SetUnits (the combo's selection, before the dialog's OK scales) */
    mc_systol_units(metric);                                    /* ReadCfgFile's [TOLERANCES] (FUN_1801bab70 + FUN_1801b6bd0) and 7004 of
                                                                   the new current configuration over the values held (formats/units.md 8) */
    if (loaded) F.metric = metric;                              /* the part is saved in the system units (FUN_1808c4ce0) */
    if (loaded && scale && (nent || F.nsurfs || F.nsolids)) n = xf_scale_all(metric ? 25.4 : 1 / 25.4, &skipped);   /* fmu_scale_db (OK, FUN_180170520:
                                                                   after SetUnits - the scaled entities are built in the new units: a spline's
                                                                   polyline at their curve_chord_dev, mcam_new_curve) */
    if (loaded && (nent || F.nops || F.nsurfs || F.nsolids)) doc_dirty = 1;   /* an empty part: init_db - nothing to save */
    ex_units(); fl_units(); cui_regvar_convert(metric); geo_units_convert(metric);   /* RegisterVariable'd session values (FUN_1805f9da0) */
    if (cui_hooks.config_reload) cui_hooks.config_reload();     /* ReadCfgFile of the new current configuration */
    snprintf(cam_msg, sizeof cam_msg, "%s", metric ? "System units switched from English to Metric." : "System units switched from Metric to English.");   /* 5479 / 5478 */
    if (scale && loaded) {
        size_t l = strlen(cam_msg);
        snprintf(cam_msg + l, sizeof cam_msg - l, " %d entit%s scaled by %s.", n, n == 1 ? "y" : "ies", metric ? "25.4" : "1/25.4");
        l = strlen(cam_msg);
        if (skipped) snprintf(cam_msg + l, sizeof cam_msg - l, " %d solid(s) / unsupported entities not scaled (NOT PORTED).", skipped);   /* cui_xform.c xf_scale_all */
    }
    overlay_dirty = 1;
    return 1;
}
/* opening a part in the other units (formats/units.md 2): ProcessVersionEntity -> ChangeConfiguration(units, 0, 1) -> SetUnits (the
   RegisterVariable'd values converted, FUN_1805f9da0) + ReadCfgFile of that units' configuration. scene.c load_file sets the units
   and the tolerances; this does the rest (called by open_part with the units before the open) */
void cui_units_after_open(int was) {
    int m = mcam_is_metric(&F);
    ex_units(); fl_units(); cui_regvar_convert(m); geo_units_convert(m);   /* (each value knows its units: a no-op when nothing changed) */
    if (m != (was ? 1 : 0) && cui_hooks.config_reload) cui_hooks.config_reload();
}
/* IsMetric(): the part's units, or with no part open the system units (Mastercam always has a part; F of no part reads 0) */
int cui_sys_metric(void) { return loaded ? mcam_is_metric(&F) : mc_units_metric; }
/* the start (main.cpp, after the start-up configuration's units are set): the session values registered at the DLLs' load are in
   those units (RegisterVariable's first call takes the current units' value) */
void cui_units_startup(void) {
    extern double thk_t1, thk_t2, drill_mask_dia, drill_mask_tol;
    cui_regvar(&thk_t1, 2.0, 0.1); cui_regvar(&thk_t2, 2.0, 0.1);              /* registered before any use: a value set before the first run
                                                                                  stays (the commands register again: no-op) */
    cui_regvar(&drill_mask_dia, 20.0, 1.0); cui_regvar(&drill_mask_tol, 0.02, 0.001);
    ex_units(); fl_units(); cui_regvar_convert(cui_sys_metric());
}
/* the Configuration dialog's OK with another current configuration (FUN_180170520): a part with entities asks fmu_scale_yn
   (dbmmess_setup(5303 + to-metric) + dbmmess_mbyn; its caption is NOT DECODED: none here), else the units only */
int cui_units_change(int metric) {
    metric = metric ? 1 : 0;
    if (mcam_is_metric(&F) == metric) return 0;
    int nent = 0; for (int i = 0; loaded && i < F.nents; i++) nent += F.ents[i].type != 0;
    int scale = 0;
    if (loaded && (nent || F.nsurfs || F.nsolids))
        scale = cui_hooks.ask_yes_no ? cui_hooks.ask_yes_no("", metric ? "Scale current part to Metric?" : "Scale current part to English?") : 1;
    return cui_units_set(metric, scale);
}
/* tests: the units state and what depends on it (unitsdump step / MCAMUI_UNITSDUMP) */
void units_dump(void) {
    int m = cui_sys_metric(); char v[6][64];
    static const int keys[6] = { 1000, 1001, 1008, 7004, 19024, 23003 };
    for (int i = 0; i < 6; i++) mcam_config_value(m, keys[i], v[i], sizeof v[i]);
    printf("    units sys=%d part=%d is_metric=%d tp_metric=%d config='%s' info='%s'\n", mc_units_metric, loaded ? F.metric : -9, m, tp_metric(), cui_units_config(m), m ? "Metric" : "Inch");
    printf("    startup units=%s places=%d\n", cui_startup_units() ? "M" : "I", cfg_places);   /* Startup-Units; config 29003 (the panels' DecimalPrecision) */
    printf("    config 1000=%s 1001=%s 1008=%s 7004=%s 19024=%s 23003=%s\n", v[0], v[1], v[2], v[3], v[4], v[5]);
    const McSysTol *t = &mc_systol;                             /* the system tolerances held (formats/units.md 8) */
    printf("    systol held=%d tol=%g chain=%g plane=%g minarc=%g cmin=%g cmax=%g chord=%g surf=%g nc=%g gl=%g\n", mc_systol_held(),
           t->tol, t->chain_tol, t->chain_plane_tol, t->min_arc_length, t->curve_min_step, t->curve_max_step, t->curve_chord_dev,
           t->surf_step_chord_dev, t->nc_tol, t->gl_tolerance);
    printf("    grid %.5f %.5f size %.5f extrude dist %.5f thick %.5f\n", grid.dx, grid.dy, grid.size, ex_sess.dist, ex_sess.thick);
    const Op *d = default_op(CAM_CONTOUR, m);
    CamParams p; memset(&p, 0, sizeof p); cam_defaults(&p, CAM_CONTOUR, &F);
    printf("    defaults op contour %s: clearance %.4f retract %.4f feed plane %.4f depth %.4f feed %.4f stepdown %.4f\n", d ? "found" : "MISSING",
           p.clearance, p.retract_z, p.feed_plane, p.final_z, p.feed, p.stepdown);
}

/* a stored path as the UI shows it (ours: user decision LP-PATH-1, paths.h path_for_display; the Windows build: unchanged). The
   texts are kept (the last 64 distinct paths) so a front end's refresh does not walk the disk each time; the pointer stays valid
   until 64 other paths have been asked for. */
const char *ui_path(const char *stored) {
    static struct { char in[1100], out[2048]; } c[64]; static int nc, next;
    if (!stored || !stored[0]) return "";
    for (int i = 0; i < nc; i++) if (!strcmp(c[i].in, stored)) return c[i].out;
    int k = nc < 64 ? nc++ : next; next = (k + 1) % 64;
    snprintf(c[k].in, sizeof c[k].in, "%s", stored);
    path_for_display(stored, c[k].out, sizeof c[k].out);
    return c[k].out;
}
