/* core_ui - the UI behaviour of the front end (viewer-qt = Qt 6; until 2026-10-22 also viewer/mcamui.c = nuklear, removed
 * in formats/qt_port_plan.md phase 9 - comments naming mcamui.c refer to the copy in
 * ~/mastercam-re/backups/pre_nuklear_removal_2026-10-22.tgz), plain C with no
 * toolkit: the document (part + .mcamui project), entity / operation selection, picking, AutoCursor snap, the
 * highlight / selection overlay (the decoded FUN_180135ad0 stripes), the Extrude feature list the project stores, the
 * keymap and right-click menu files, undo / redo (formats/qt_port_plan.md phase 2).
 *
 * The code was moved out of mcamui.c unchanged; the names it had there are kept (pick_entity, geo_snap, build_overlay,
 * undo_push ...) so the decomp citations next to it and the callers stay as they were. What the moved code needs from a
 * front end goes through `cui_hooks` (message boxes, the UI command state a document change resets, the extra overlay
 * lines of commands that have not moved yet).
 *
 * Files: cui_doc.c (document, recent files), cui_feat.c (Extrude features / bodies), cui_geo.c (the wireframe
 * commands and their function panels' model, phase 3), cui_sel.c (selection, picking,
 * window / polygon select, auto-highlight rule, operation multi-selection, pivot markers, keymap, right-click menu,
 * config items), cui_snap.c (AutoCursor), cui_overlay.c (stipple patterns, ov_entity, build_overlay, snap marker),
 * cui_undo.c (undo / redo), cui_chain.c (the chaining state machine, the Chaining / Chaining Options / Drill Point
 * Selection dialogs' model, chain arrows; phase 4), cui_extrude.c (the Extrude command, its panel model, the drag
 * arrows, the Solids manager model; phase 5), cui_ops.c (the operations: pending op, generate / edit / delete / clipboard,
 * the Toolpaths manager menu model; phase 6), cui_opdlg.c (the toolpath dialog's model: page tree, pages, Linking, frame),
 * cui_toolpage.c (its Tool page, menu 1247, the Tool List 6410, the tool list columns / library / part tools). */
#ifndef CORE_UI_H
#define CORE_UI_H
#include <stdio.h>
#ifdef __cplusplus
extern "C" {                                     /* the core headers have no C++ guards of their own */
#endif
#include "scene.h"
#include "cam2d.h"
#include "geo2d.h"
#include "solid25.h"
#include "occt_solid.h"
#include "xt_mesh.h"
#include "toollib.h"
#include "feedspeed.h"
#include "toolwiz.h"
#include "toolprofile.h"
#include "rpx.h"

/* ------------------------------------------------------------------------------------------------ front-end hooks */
struct LatheAsk;
typedef struct {
    void (*message)(const char *title, const char *text);   /* a message box (mcamui message(), the Qt QMessageBox) */
    void (*clear_ops)(void);         /* doc_clear_ops: the UI's command state (chaining, op dialog, Verify ...) */
    void (*solids_cleared)(void);    /* solids_clear: the Extrude command ends (mcamui ex_mode = 0) */
    void (*ops_changed)(void);       /* undo apply / remove_stored_op changed the operation list (tree refresh) */
    int (*message_check)(const char *title, const char *text, const char *check);   /* a message box with an OK button and a check box
                                                                (CHECK its text); 1 = checked at OK. NULL = cui_script_check */
    int (*ask_yes_no)(const char *caption, const char *text);   /* a Yes / No question (Yes the default button); 1 = Yes. NULL = Yes */
    int (*drop_compat)(const char *group, const char *machfile, const char *machine, const char *details);   /* dialog 1237 "Dropped Operation Compatibility"
                                                                (cui_opxmach.c), DETAILS the text of "Details..."; 1 = OK, 0 = Cancel. NULL = cui_script_yes */
    int (*ask_ok_cancel)(const char *caption, const char *text);   /* a WPF MessageBox OKCancel with the Question icon (OK the default); 1 = OK.
                                                                NULL = cui_script_ok */
    int (*warn_ok_cancel)(const char *caption, const char *text, const char *list, const char *note);   /* ours (OPD-7): a warning with a list: 1 = OK, 0 = Cancel (the
                                                                default button, Esc, the window closed). NULL = cui_script_ok */
    int (*ask_choice)(const char *caption, const char *text, const char **buttons, int n);   /* a dialog of N push buttons: the index pressed
                                                                (the last = Cancel / closed); NULL = cui_script_choice */
    /* the Flowline data dialog 141 (CEditFlow, formats/surf_flowline.md K 2.5): F = record 0x1342 (bit 0 Cut direction, bit 1 Offset),
       G = 0x1340 (bit 0 Start, bit 1 Step direction), E = the edge tolerance (518), NDRIVE the drive surface count; 1 = OK (the values
       written back), 0 = Cancel, -1 (or NULL) = cui_script_flow */
    int (*flow_data)(int *F, int *G, double *E, int ndrive);
    int (*ask_save_path)(char *path, size_t n, const char *suffix);   /* a Save As file dialog on PATH (the platform's overwrite question);
                                                                1 = OK (PATH = the chosen file), 0 = Cancel */
    /* build_overlay: entities drawn in the select colour besides the selection (chained, picked by a command) and the
       ones the hover highlight leaves alone (chained); extra overlay lines of the commands still in the front end
       (drill points, drawing preview, Extrude arrows), appended after the hover highlight as before */
    int (*ov_chained)(int e);
    int (*ov_picked)(int e);
    void (*ov_extra)(float **pv, int *pn, int *pcap);
    /* the wireframe commands (cui_geo.c): File > New when nothing is open (mcamui do_action(ACT_NEW)); a command
       starts - the UI ends its toolpath chaining / op dialog (cam_mode, show_params, cam_clear_selection) and brings
       the command's function panel tab to the front (mcamui dock_show_panel) */
    void (*new_part)(void);
    void (*geo_started)(void);
    /* chaining (cui_chain.c): set vp_* to the graphics view (mcamui vp_main); the Chaining dialog's OK with chains / the
       Drill Point Selection's OK (mcamui: the Extrude command's ex_chains_done, else open_params = the op dialog);
       Unselect All asks MCMessageBox 5007 "Are you sure?" / caption 10206 "Unselect All Chains?", Yes = chain_unselect_all */
    void (*view_port)(void);
    void (*chain_ok)(void);
    void (*chain_ask_unselect_all)(void);
    /* the message box shown since the last script step (mcamui show_msg / msg_title / msg_text, cleared by dump_state):
       the Extrude script steps print it (cui_extrude.c) and close it */
    int (*msg_open)(const char **title, const char **text);
    void (*msg_close)(void);
    /* the operations (cui_ops.c, phase 6): the Toolpaths manager menu items only a front end has (CM_EDIT Edit Common
       Parameters, CM_EXPAND / CM_COLLAPSE the tree's open flags, CM_TOOLLIST the tool report, CM_RENUMTOOLS Renumber
       tools, CM_GRP_RENAME the rename box); the Tool page's Define / Edit Tool wizard (index -1 = a new tool) and Tool
       Manager (NULL = not in this front end: the menu items are greyed); a library was opened (the Tool Manager's library
       list selection resets) */
    void (*op_menu)(int act);
    void (*tool_wizard)(int index);
    void (*tool_manager)(void);
    void (*lib_opened)(void);
    /* the Tool Manager closed (core_ui tm_close_now, phase 7): the front end's menu / window state */
    void (*tm_closed)(void);
    /* dialog 977 answered with OK (cui_dirty.c dop_answer): the front end runs the command it held (DOP_POST / DOP_BACKPLOT /
       DOP_VERIFY), with its graphics context for Backplot / Verify */
    void (*dop_resume)(int action);
    /* the system units changed (cui_units_set): ChangeConfiguration's ReadCfgFile of the new current configuration - the front
       end reads its items again from mcamxm.config / mcamx.config (cui_config_item, grid, view factors, colours) */
    void (*config_reload)(void);
    /* get_angle / get_real (mccore @1804e9620 -> mastercam.dll RequestRealInputModal @180327430): opmanres dialog 286 (a 154 x 16
       box, ComboBox 254) titled with PROMPT, *V the default; 1 = OK (*V = the value), 0 = Cancel. NULL = cui_script_real(_ok) */
    int (*ask_real)(const char *prompt, double *v);
    /* a Home command's selection ended (cui_attr.c selrun: Change Level, Set All): the front end opens the command's dialog
       (SR_LEVEL: opmanres 516 "Change Levels", SR_ATTRIBS: 192 "Attributes"); NULL = the script values (cui_attr.c) */
    void (*selrun_dialog)(int kind);
    /* Drafting > Note's dialog (mccoreres 452 "Note Dialog", CNoteDlg; core_ui cui_draft_note.c NOTE_452 / dn_dlg_*): TEXT (N bytes, 8-bit,
       "\r\n" line breaks) and *RADIO (0..7: the Create radios 3888..3895) in and out; 1 = OK. NULL = the script answer (notedlg step) */
    int (*note_dialog)(char *text, size_t n, int *radio);
    /* the Probing Post Tool (mcprobe dialog 102) on the posted file NC (viewer-qt posttooldlg.cpp; viewer/mp/probe_posttool.h). NULL = not shown */
    void (*probe_posttool)(const char *nc, int metric);
    /* a file dialog on PATH (Geometry Nesting's sessions, FUN_1800d6590): SAVE = PromptForFileToSave (the platform's overwrite
       question) else PromptForFileToOpen; TITLE, FILTER ("Label (*.a *.b)"), the default SUFFIX; 1 = OK (PATH = the file). NULL /
       scripts = Cancel (a script answers with nestfile:PATH) */
    int (*ask_file)(char *path, size_t n, int save, const char *title, const char *filter, const char *suffix);
    /* KeyPress(VK) (mastercam.dll @1803221b0), asked by a computation that runs on the UI thread (Geometry Nesting's progress
       callback FUN_180006700 L4613-4616): one keyboard message taken from the queue (PeekMessage 0x100..0x109, PM_REMOVE); 1 when it
       is a key-down of VK; another key-down: the view keys (FUN_1803222f0); other input stays queued until the run ends. NULL = never */
    int (*key_press)(int vk);
    void (*key_press_end)(void);   /* the computation ended: the input still queued is handled (Windows dispatches it after the run) */
    /* a dialog of N radio buttons with OK / Cancel (S4: mcmsurfres 100 "Select Boss/Cavity", CBossCavity): *SEL in (the radio checked
       at the start) and out; 1 = OK, 0 = Cancel (*SEL unchanged). NULL = the script answer (step bosscav:N, -1 = Cancel) */
    int (*radio_dialog)(int dlg, const char *title, const char **labels, int n, int *sel);
    /* mccoreres 448 (CDfWarn, FUN_1802fc450): "For this entity" radio *ENT (0..2) and "For the entire drawing" *DRW (0..3) as the dialog
       opens; OK = 1 with the choices, Cancel = 0. NULL = the scripted answer (cui_script_dfwarn_*) */
    int (*dfwarn_dialog)(int *ent, int *drw);
    /* mccoreres 2610 (CNoRegen, FUN_1802fc570 / FUN_1802fa2b0): "Cannot regenerate drafting entity" + TEXT; *CHOICE (1..4) as it opens:
       2657 "Remove associativity from drafting entity" checked for 1 / 3, 2658 "Do not display this message again" for 3 / 4; OK = 1 with
       *CHOICE = 2 - (2657) + 2 x (2658), Cancel = 0 (*CHOICE unchanged). NULL = the scripted answer (cui_script_noregen_*) */
    int (*noregen_dialog)(int *choice, const char *text);
    /* N13-9: the generation at the end of a new 3D op's flow (after the picks that follow the op dialog) is queued for the front end,
       which runs it as the op dialog's OK does (worker thread + progress window): ms_gen_take, gen_run, gen_end. NULL = computed at
       once on the calling thread */
    void (*gen_queued)(void);
    /* Engrave's depth warning dialog 1808 (cui_opdlg.c pp_engrave_ask), asked before each regeneration that shows it (user decision
       E-DW1): 1 use the maximum, 2 return, 3 ignore. NULL = the script answer (step egdwarn:N) */
    int (*ask_dwarn)(double dmax);
    /* a question of a lathe toolpath's computation (lathe_rapid.h LatheAsk), on the thread that computes. NULL = the script's answers (cui_latheask.c) */
    int (*ask_lathe)(struct LatheAsk *q);
    /* COpMgrTree::PromptNewNciPath's box, opmanres 1639 "Enter new NC name" (CNciFileNameDlg, cui_ncname.c): FOLDER the static 25326
       (NCPrefix(NULL)), NAME (N bytes) the edit 25961 in and out (DDV_MaxChars 256; at OK the text as FUN_1802fc550 leaves it: ncn_dlg_ok);
       1 = OK, 0 = Cancel. NULL = the script answer (steps ncname:TEXT / ncnameok / ncnamecancel) */
    int (*ncname_dialog)(const char *folder, char *name, size_t n);
    void (*beep)(void);            /* MessageBeep(0) (a command refused while the same one runs, cui_lcutoff.inc lco_command). NULL = none */
} CuiHooks;
struct LatheAsk;
extern int lq_pick;                              /* cui_latheask.c: the "Select new rapid position" pick: 1 waiting, 2 picked, 3 given up */
int cui_lathe_ask(struct LatheAsk *q); int cui_lathe_ask_script(struct LatheAsk *q); int cui_latheask_script(const char *st, const char *arg);
void lathe_clearance_backplot(const char *only); int lathe_clearance_changed(void);   /* Backplot's clearance pass on the selected lathe ops; how many it changed */
void lathe_clearance_post(const unsigned char *only);   /* the post's: per NC file, the ops to post (NULL = all) */
void lathe_moves_write(FILE *f); void lathe_moves_read(const char *proj, CamOp *(*camop_of_k)(int k, void *ctx), void *ctx);   /* what the pass left, in the project (LATHENCI / LATHERAP) */
int lathe_ask_open(void);                         /* a lathe question (cui_lathe_ask) is up: FTLockDown(1) of FUN_18000b3c0 / FUN_18000b8e0 */
void lq_pick_start(void); int lq_pick_end(struct LatheAsk *q); void lq_pick_click(double wx, double wy, double gz); void lq_pick_escape(void); void lq_overlay(float **v, int *n, int *cap);
extern CuiHooks cui_hooks;
void cui_message(const char *title, const char *fmt, ...);
void cui_message_named(const char *title, const char *e);   /* TITLE an op name: not repeated when E starts with it */
extern char cui_status[300]; extern int cui_status_gen;   /* UpdateStatusBarText's pane 0 text (cui_doc.c) */
void cui_status_text(const char *t);
extern char cam_msg[300];                        /* the prompt line (mcamui: the status message) */

/* ------------------------------------------------------------------------------------------------ config */
/* mcamxm.config items of the moved features: cui_config_item(key, text after '?') per line, cui_config_done() after
   the file (screen_colors_load in mcamui.c, qc_load_config in viewer-qt) */
void cui_config_item(int key, const char *val);
void cui_config_done(void);
extern int cfg_autohl_color, cfg_autohl, cfg_presel, cfg_select_color, cfg_back_color, cfg_dashed_wire, cfg_stipple_hl;
#define cfg_chain_tol (mc_systol.chain_tol)      /* 1001 Chaining tolerance (chain_tol: McSysTol, mcam_load.h; also the Chaining Options' FUN_1801f9680) */
extern int cfg_live_color, cfg_pt_style;          /* 5026 Live entity color, 10002 Point style */
int mc_rgb(int idx, float *rgb);                  /* Mastercam colour number -> RGB (MC_PALETTE, scene.c) */

/* ------------------------------------------------------------------------------------------------ document (cui_doc.c) */
#define MAX_CAMOPS 1024                                      /* = the Operations Manager selection size (op_msel) */
extern CamOp *camops[MAX_CAMOPS]; extern int ncamops;
extern char doc_path[1100];          /* project file, "" = not saved yet */
extern int doc_dirty;                /* operations / tools changed since the last save */
extern char machine[16];             /* machine type of the document (MACHINE line) */
extern char recent_files[12][1100]; extern int nrecent_files;
int ends_with_ci(const char *s, const char *e);
int is_project_file(const char *p);
int is_part_file(const char *p);
int file_exists(const char *p);
void config_dir_make(char *out, size_t n);   /* the config dir, created (platform.h) */
void recent_load(void);
void recent_add(const char *path);
void doc_clear_ops(void);
int doc_write(const char *path);
int doc_read(const char *proj, const char *part_override);
int open_part(const char *p);        /* 1 = opened (part, its sidecar, or a project); 0 = the previous document stays */
void doc_close(void);
int cui_cad_export(const char *path, char *msg, size_t nmsg);   /* the solids as STEP / IGES (cui_doc.c) */
int cui_doc_save_to(const char *path);   /* doc_save_to without the follow-up action: 1 = written */
/* doc_save's choice: 1 = save to `path` directly; 0 = ask (dialog at dir / name); -1 = nothing to save (message shown) */
int cui_doc_save_target(int as, char *path, size_t np, char *dir, size_t nd, char *name, size_t nn);
void remove_stored_op(int id);
int fbm_regen_index(int i, char *err, size_t errn);
int fbm_count_edit(int i, int changed);
int fbm_new_op(int solid, const uint8_t *rec, uint32_t recn, char *err, size_t errn);   /* REC NULL = the defaults file's op 136 (test step fbmnew); else the FBM Drill dialog's record (cui_fbmdlg.c) */   /* cui_ops.c: a new FBM Drill op (parent + children) on part solid SOLID, defaults-file settings */   /* cui_ops.c: a stored FBM Drill parent regenerated (old children out, new ones in) */
void camops_detach(void);
void camops_attach(void);

/* ------------------------------------------------------------------------------------------------ features (cui_feat.c) */
#define EX_TOL (mc_systol.tol)   /* tol, the system tolerance (config 1000: McSysTol, mcam_load.h; formats/mcmill_2d_engines.md sec. 0: 5e-5) */
#define EX_NCTOL 1e-4    /* nc_tol (same source); sec. 1.2: chain entities in the chain plane "within nc_tol" */
#define EX_MINDIST (EX_TOL * 10)   /* app+0x8 = tol * 10 (SolidsAppBase ctor FUN_180164c60, decomp/extrude/b5.c:146):
                                      the "Below minimum distance." (sld 1101) check and the AutoCursor threshold */
/* one feature = one SldExtrudeOp (formats/extrude.md sec. 6): P, the chains, per chain its direction (SLD_EXT_CHAIN_DATA,
   here +1 / -1 along Z), the operation name and "Create a single operation" */
/* prim (ours storage of a SldPrimitiveOp, decomp/mcgeomsld_primop.c): 0 = an Extrude feature; 15 Block / 17 Cylinder (the op
   types sld_basic_primitive records, opmanres 27601 + type = "Block" / "Cylinder") made by the Bounding Box panel's Solids
   output: pv = box[6] (xmin xmax ymin ymax zmin zmax, world = the Top view here) / cylinder r, len, c[3], dir[3] */
/* level / color (SOL-5d): the new body's SOLID_ID level and colour, taken when the feature is made - dbput_solid (mccore 0x1802da1a0,
   decomp/solid_history/h19_dbput_solid.c) stores the solid with store_ent(.., *solidColor_exref, main_level, main_attrib): the solid colour
   (config 5052) and the main level at that moment; 0 = not recorded (an older project: the save's current values) */
/* fl (cui_fillet.c, formats/solid_fillet.md): a Constant Fillet op on body p.target (sld_fillet: one SldFilletOp per body; p.type = EX_CUT:
   it modifies its body); NULL = not a fillet. The picks are kept as Mastercam keeps them (McSldEntOp lists A / B): the face's / edge's
   record (its name, -1 none) + its bbox centre (ps_get_bbox_center, part units); whole = a body pick (op+0x90) */
typedef struct FilFeat { int whole; int nf, ne; int *frec, *erec; double (*fpt)[3], (*ept)[3]; double radius; int overflow, mitered, propagate;
                         int cham, flip; double d2; double pl[6], pat[8];
                         int vtype;                     /* FL_VAR: SLD_FILLET_PARAMS P+0 (1 Linear, 2 Smooth); FL_FXF: SLD_FXF_FILLET_PARAMS +0 (0 Radius, 1 Width, 2 Hold line) */
                         int *vrk; double *vrs, *vrr;   /* FL_VAR: per edge of erec (list B) vrk[i] radius points, flat: s (normalized edge parameter) / radius (formats/solid_fillet.md 12) */
                         int n1, hold, curv, help; double ratio, hp[3];   /* FL_FXF (solid_fillet.md 13): frec = selection 1 (n1) then selection 2; erec = the hold lines;
                                                           hold = +4, d2 = width +0x10, ratio +0x18, curv +0x21, help = op+0x11c, hp = op+0x120 */
                         int sub, tent, parent; double dpl[12];   /* sub: Trim 1 plane / 2 surface / 3 sheet solid (SLD_TRIM_PARAMS +0), Draft 0 face / 1 plane / 2 edge / 3 extrude (SLD_DRAFTFACE_PARAMS +0);
                         tent: Trim to surface = the surface's F.ents index, sheet = its body; parent: +0x41 Use parent surface; dpl (Draft): direction, plane origin, normal, x axis (+0x10 / +0x28 / +0x40 / +0x58) */
                       } FilFeat;   /* cham: 0 fillet, else Chamfer type + 1 (radius = distance 1, d2 = distance 2 / the angle in degrees); flip: Switch All Reference Faces */
typedef struct { ExtrudeParams p; int nch; Chain *ch; int *cdir; char name[64]; int single; int prim; double pv[16]; int level, color; FilFeat *fl; Chain path; int delb; } ExFeat;   /* delb (ours): body p.target deleted (sld_delete of a solid made here, formats/solid_delete.md 9); prim >= 100: Solids > Simple in a frame (prim - 100 = 0 block .. 4 torus): pv = org[3], axis[3], ref[3], d[5] */
FilFeat *filfeat_dup(const FilFeat *f);
void filfeat_free(FilFeat *f);
int fil_apply(Body **bs, int *nb, ExFeat *f, ExErr *e);              /* cui_fillet.c: the feature on its body (feat_apply calls it) */
int prim_body(int prim, const double *pv, const char *name, Body *out);   /* the body of a Block / Cylinder (cui_feat.c) */
/* SOL-3 (cui_feat.c): the features on the OpenCASCADE kernel (occt_solid.h) - the groups of a feature as the kernel's input */
typedef struct { OcsGroup *g; OcsChain *ch; OcsSeg *seg; int *first; int ng; OcsChain path; } OcsIn;   /* first[k] = group k's first chain (ExFeat.ch index) */
int feat_ocs_groups(const ExFeat *f, OcsIn *in, ExErr *e);
void ocsin_free(OcsIn *in);
void ocs_params_of(const ExtrudeParams *ep, int single, OcsParams *p);
double feat_xt_scale(void);                                          /* part units per metre */
Body body_of_occ(OcsBody *ob, const char *name);                     /* takes the reference */
struct SldNew; int sld_new_build(struct SldNew **out);              /* cui_sldsave.c: the solids made here for the part save (sld_ops.h) */
void sld_new_drop(struct SldNew *s, int n);                         /* frees sld_new_build's list (the imported solids' bodies too) */
/* undo record payload: the features one OK / Apply made (sec. 6: one per body / group) */
struct FeatSnap;                                                     /* the bodies before / after a new op (cui_feat.c feats_commit): undo / redo restore them */
typedef struct { int n; ExFeat *f; struct FeatSnap *snap; } FeatPack;
typedef struct { int *ix, n; } ExGrp;
extern ExFeat *feats; extern int nfeats;
extern Body *sbodies; extern int nsbodies;
extern int feat_body[4096];
extern int feat_fail[4096], feat_stop[4096], feat_mark[4096];   /* feat_mark: its solid's "needs regen" (ops +0x0c, sld_mark_ent) */
void sld_mark_ent(int ent);   /* feat_stop: the Regen rolled its solid back to before this op (ops +0x14) */
int sm_feat_stop(int b);                                              /* the op the Stop Op bar of body b stands before, -1 = after the last */
int sm_feat_overlay(int i, char *key, size_t n);                      /* the invalid overlay (139) of a failed op, 0 none */
                                          /* solids_rebuild: 1 the op failed at its regeneration, 2 not replayed after a failed op of its solid */
extern int feat_apply_tag;                                           /* the feature index feat_apply tags a new op with when F is not yet in feats[] (feats_commit) */
int feat_tag(const ExFeat *f);
FeatPack *feats_commit(ExFeat *fs, int nf, Body *before, int nbefore, Body *tmp, int nt, const int *fbody);   /* a new op made on the current bodies */
struct FeatSnap *feats_snap_take(void);                              /* the bodies before features are pushed */
void feats_apply_pushed(int from);                                   /* feats[from..] made on the current bodies (no replay) */
void feats_snap_finish(FeatPack *k, struct FeatSnap *q);             /* the bodies after them: K's undo / redo give back both */
void feats_pack_undo(FeatPack *k, int undo);                         /* undo / redo of a pack of added features */
extern int solids_rebuild_open;                                      /* solids_rebuild while a project is read: sld 207 instead of 255 */
const char *ex_defname(int type);
int ex_is_defname(const char *n);
int ex_nvis(void);
void chain_copy_into(Chain *d, const Chain *s);
ExFeat feat_dup(const ExFeat *f);
void feat_free(ExFeat *f);
void feat_release(void *p);
int ex_chain_xy(const Chain *c, double *z);
int ex_chain_normal(const Chain *c);
int ex_wind(const double *p, int n, double x, double y);
double ex_pdist(const double *p, int n, double x, double y);
int ex_grouping(const ExFeat *f, ExGrp **out, int *ng, ExErr *e);
int feat_groups(const ExFeat *f, Profile **out, int *ng, ExErr *e);
void groups_free(Profile *g, int n);
int feat_apply(Body **bs, int *nb, ExFeat *f, ExErr *e);
void bodies_free(Body **bs, int *nb);
Body *bodies_dup(int *nt);
void bodies_show(const Body *bs, int nb);
void bodies_show_with(const Body *bs, int nb, const Body *extra);
void solids_rebuild(void);
void solids_clear(void);
void feat_push(const ExFeat *f);
void feat_pop(void);
void feats_write(FILE *f);
void feats_read(FILE *f);

/* ------------------------------------------------------------------------------------------------ undo (cui_undo.c) */
enum { U_ENTS_ADD, U_ENTS_DEL, U_OP_ADD, U_OP_DEL, U_OP_EDIT, U_ENTS_MOD, U_FEAT, U_DRAFT, U_DRAFTEDIT, U_SURFEDIT, U_ATTR, U_SLDDEL, U_PEDIT, U_MODELPREP, U_MPCOLOR };   /* U_MPCOLOR: face / op colours changed (cui_mpcolor.c mpc_undo: idx = its record; MP-18) */   /* U_MODELPREP: a Model Prep edit (cui_modelprep.c mp_undo: sl = part solids deleted, ents = part solids made, feat = a session body's delete) */   /* U_PEDIT: an op of a part solid edited (idx = cui_pedit.c record) */   /* U_ATTR: attributes changed in place (ax, cui_attr.c) */   /* U_SURFEDIT: surface records rewritten here (sx = SurfEdits, cui_surf.c) */   /* U_DRAFTEDIT: existing drafting rewritten (idx = cui_draft_pick.c transaction) */   /* U_DRAFT: a drafting entity made here (idx = McamFile.dnew index; cui_draft.c) */
/* U_ENTS_MOD: an edit (trim, fillet ...): entities added (ents) and switched off (dents); U_FEAT: a solid feature (feat) */
typedef struct { int kind; int *ents; int *types; int n; CamOp *op, *op2; int idx; int *dents, *dtypes, nd; void *feat;
                 int *pairs; void *sx; void *ax; int *bents, nb; int *ubents, nub; int *sl, nsl; int dtx; int ntx; int *xs, nxs; } URec;   /* xs: solids a Transform made (Solid.xnew, cui_sldxform.c) */   /* dtx: a drafting-edit transaction + 1
                                                                      (cui_draft_pick.c) the same step carries (a Delete's de-associated dimensions), 0 none */   /* U_ENTS_MOD of a Move: pairs[i] = the dents index ents[i] replaces (keeps its id), else -1 */
extern URec *undo_st, *redo_st; extern int nundo, nredo, cap_undo, cap_redo, undo_limit, undo_lim_on, undo_lim_n;
extern int *poly_stash; extern int npoly_stash;
extern unsigned char *ent_hidden; extern int nent_hidden, any_hidden;
void urec_free(URec *r);
void mp_undo(URec *r, int undo);                /* a Model Prep step undone / redone (cui_modelprep.c) */
void ust_grow(URec **st, int *cap, int n);
void ent_off(int i);
void ent_on(int i, int type);
void undo_clear(void);
void undo_reset(void);
void undo_push(URec r);
extern int mod_from; extern URec mod_rec;   /* the edit being collected (Analyze restores it on Cancel) */
void mod_begin(void);
void mod_del(int i);
void mod_blank(int i);                  /* blank a kept entity inside the edit (sel bit 0x100; Undo unblanks: Break Many's Blank) */
void mod_unblank(int i);                /* unblank an entity inside the edit (Home > Unblank; Undo blanks it again) */
void mod_end(void);
int sed_count(void); CamOp *sed_op_at(int k); void sed_mark_at(int k);   /* the stored ops' pending edits (cui_dirty.c) */
const char *gen_err(const CamOp *op);            /* the op's error without its own label in front (cui_ops.c) */
extern int ent_mark_hold;                        /* rewrites that mark no op / solid yet (Analyze's Apply: the marks come with OK, ent_users_mark) */
void ent_users_mark(int ent);                    /* list_op_check_ent + mc_op_test_and_modify_entity: the ops / solids using ENT, its points too */
void mod_repair(int cur, int moved);              /* rewrite_ent again in the same edit: CUR (made in it) off, MOVED takes its pair (Analyze) */
void mod_pair_noundo(int orig, int moved);        /* mod_pair without an undo record (rewrite_ent with no transaction open) */
void undo_ents_added(int from);
void feat_undo(URec *r, int undo);
void undo_apply(URec *r, int undo);
void do_undo(void);
void do_redo(void);

/* ------------------------------------------------------------------------------------------------ selection / picking (cui_sel.c) */
/* selection aperture: sel_dist = (view height / 30) / (window height / 522) world units (set_parms), i.e. 17.4 px */
#define SEL_APERTURE_PX (522.0 / 30.0)
extern int vp_x, vp_y, vp_w, vp_h;               /* the graphics viewport in window coordinates (y down) */
extern unsigned char *ent_sel; extern int ent_sel_n, nselected;
extern int hover_ent;                            /* the entity under the cursor, drawn highlighted (build_overlay) */
/* the GAF AutoHighlighted solid (formats/ui.md "Shaded face highlight of solids", cui_sel.c cui_hover_update): kind 0 = part solid
   F.solids[hover_sld], 1 = body hover_sld of the solids made here; hover_sld_face = its face (topology order), -1 = the whole body;
   hover_sld_tag = 1 when it is mcgeomsld's highlighted tag (sld_identify_from_cursor / FUN_180099aa0: a body tag also gets its edges
   in the select colour, FUN_180098b20), 0 when it is the auto-highlighted solid entity (DrawAutoHighlight) */
extern int hover_sld, hover_sld_face, hover_sld_kind, hover_sld_tag;
extern int cfg_sld_by_faces;                     /* config 4037 "Solids by faces?" = auto_highlight_solid_faces (.data 1) */
extern int pick_sld_on, pick_sld_si, pick_sld_f, pick_sld_kind, gs_sld_kind;   /* kind: 0 part solid, 1 a solid made here (sbodies) */
void sld_sel_toggle_gs(int s);                   /* the general selection's click on the solid pick_entity_gs returned (cui_sel.c) */
/* pick_entity: SOLID_ID in the mask (set by the caller); out: the solid face that won */
extern int sld_hover_body;                       /* the body under the cursor during a solid body pick (sld_identify_from_cursor
                                                    hit type 1; formats/ui.md "Solid selection hover highlight"), -1 none */
extern unsigned char op_msel[1024]; extern int msel_owner;   /* Operations Manager multi-selection (op_click) */
double seg_dist(float px, float py, float ax, float ay, float bx, float by);
/* in Mastercam's display list: an entity on a visible level (draw_ent / LevelData::isVisible, mcam_load.h mcam_level_visible); the
   picks, window / polygon selection, AutoCursor and chaining picks walk only these (select_ent_univ / dbselwin / dl_search_fast) */
#define ENT_LV_SHOWN(en) (!(en)->blanked && mcam_level_visible(&F, (en)->level))   /* + not blanked (sel bit 0x100: draw_ent / select_ent_univ) */
int pick_entity(float mx, float my);
extern int pick_type_mask;                       /* pick_entity: 0 any, else only these E_ types (cui_sel.c) */
int pick_point_under(float mx, float my, double out[3]);
void sel_grow(void);
int is_sel(int i);
int sel_list(int **out, int all_if_none);
int sel_list_surfs(int **out);
#define DS_TEMP (-2)    /* dyno_surf / the curve commands: the entity index standing for ce_temp_surf (a solid face converted, cui_cedge.c) */
extern const Surf *ce_temp_surf; const Surf *ds_surf(int e); int ce_face_temp(int si, int fi, char *msg, size_t msgn);
/* cui_cedge.c: the solid side of Curve One Edge / All Edges */
int ce_pick_edge(float mx, float my, int *si, int *ei); int ce_sld_edge_one(int si, int ei, int level, int color, char *msg, size_t msgn); int ce_sld_edges(int si, int fi, int open_only, int level, int color, int *made, char *msg, size_t msgn); int ce_open_refused(const int *surf_ents, int ns, char *msg, size_t msgn); int ce_open_edges(const int *surf_ents, int ns, double tol, int level, int color, int *made, char *msg, size_t msgn); void ce_dump_edges(int si); void ce_scan(void);
void srf_drop_base(int e);                 /* a removed trimmed / offset surface's unreferenced blanked base, in the open edit (cui_sel.c) */
extern int srf_pick_active;               /* a Surfaces command's surface prompt is up: pick_entity takes surfaces (cui_sel.c) */
int pick_surfs_ok(void);
/* chaining's surfaces (formats/chaining.md "Surfaces in the Chaining dialog"): the Chaining dialog in Single mode with config 6026 on takes
   surfaces (cui_chain.c) */
int chain_srf_pick(void);
/* cui_srfdl.c: the surfaces' display-list nodes (mcsrfdl.c) and the shading-off pick on them (FUN_18013cbc0): 1 found (*d view units,
   uv), 0 built but nothing nearer than best, -1 no built node (dist_to_surf), -2 not evaluable here (*why) */
int srfdl_pick(int surf, const double cur[2], double best, double *d, double uv[2], const char **why);
int srfdl_info(int surf, int *n, int *nloop);
/* gl_Hit_Surfs (cui_srfdl.c, mcglhit.c): the shading-on surface pick at the cursor (view x / y) among the surfaces ok() takes; 1 = hit
   *srf (F.surfs index) with uv (*uv_set 0: no projection wrote one) and *hitz the hit's view z, 0 none, -2 not ported (*why); *noport = candidate surfaces whose
   shading mesh is not ported (no node here) */
int srfhit_pick(const double cur[2], int (*ok)(int), int *srf, double uv[2], int *uv_set, double *hitz, int *noport, const char **why);
int srfhit_point(int surf, const double uv[2], double P[3]);
int srfhit_ported(int surf);
/* cui_sel.c: the (u, v) of the last shaded surface pick (select_ent_univ's buffer, CS-21); CS-20: the Ent under the cursor whose shaded
   pick is not decoded (-1 none) and its click message (1 shown) */
extern double pick_srf_uv[2]; extern int pick_srf_uv_ok, pick_noport_under;
int pick_noport_msg(void);
/* cui_chain.c: dist_to_surf's untrimmed branch (mccore 0x1802ddba0): the cursor's view x / y, maxd in model units; *dout the distance */
int dist_to_surf_uv(const Surf *s, const double pk[2], double maxd, double *uv, double *dout);
int srfdl_dist_trimmed(int surf, const double cur[2], double best, double *d, double uv[2], const char **why);   /* dist_to_surf, kind 10: FUN_1802de180 */
/* the Surfaces tab (cui_surf.c, formats/surfaces_tab_plan.md) */
#define SRF_SOLIDF 0x1000                           /* srf_find_ft: the Solids tab's create_*_solid (the primitive panels' Solids radio) */
enum { SRF_CHNORM = 1, SRF_REVOLVE, SRF_BLOCK, SRF_CYL, SRF_SPH, SRF_CONE, SRF_TOR, SRF_FLAT, SRF_SOLID, SRF_LOFT, SRF_SNSET, SRF_UNTRIM, SRF_RMBND, SRF_EXT, SRF_TRIMS, SRF_OFFSET, SRF_ORIENT, SRF_TRIMP, SRF_FILS, SRF_FILP, SRF_TRIMC };
extern int srf_cmd;                             /* the running Surfaces command, 0 none */
int srf_is_ft(const char *ft);                  /* a Surfaces-tab FT function (ported or not) */
int srf_find_ft(const char *ft);                /* its command when ported, else 0 */
int srf_start(const char *ft);
int srf_crv_flow_exec(int e, int method, int number, double chord, double dist, int direction, double tol, int level, int color, char *msg, size_t msgn);   /* Curve Flowline */
int srf_crv_supported(int e, char *msg, size_t msgn);
void srf_test_pmdcase(int e, const char *path);
void srf_test_scan(void);
void srf_test_iso(int c, int e, int dir, double par);
void srf_test_pt(int e, double fu, double fv); void srf_test_dev(int c, int e);   /* tests */
int srf_crv_const_exec(int e, double u, double v, double tol, int direction, int level, int color, char *msg, size_t msgn);   /* Curve Constant Parameter (cui_surf.c, mcsrfcrv.c) */
void srf_end(void);                             /* Esc: the command ends (one undo step) */
int srf_click(float mx, float my);
int srf_pick_ent(int e);                       /* tests: a pick of entity e */              /* a graphics click; 1 = taken */
void srf_ov(float **pv, int *pn, int *pcap);    /* overlay: the normal arrow */
void srf_edits_free(void *p);
void srf_tx_save(int s); void srf_tx_commit(void); void srf_tx_cancel(void);   /* a surface edit transaction (cui_surf.c) */
void srf_edits_apply(void *p, int undo);
int srf_rev_axis_ok(void); void srf_rev_reset(void); int srf_rev_take(int e, V3 w);   /* Revolve's axis (G_SREV) */
int srf_rev_exec(const Chain *ch, int nch, double sa_deg, double ea_deg, int dir2, int level, int color, char *msg, size_t msgn);            /* the selected surfaces (E_SURF Ent indices; cui_sel.c) */
void srf_prim_frame(int kind, int axis, double A[3], double X[3], double Y[3]); void srf_blk_anchor_signs(int *an, double L, double W);
extern int srf_solid_sel[64], srf_solid_nsel;   /* From Solid: the selected part solids (F.solids indices) */
int srf_solid_selecting(void); void srf_solid_enter(void);   /* From Solid's body selection (cui_geo.c) */
/* Normals > Set / Untrim (cui_srfedit.c) */
int srf_sn_selecting(void); int srf_sn_active(void); const char *srf_sn_prompt(void); void srf_sn_begin(int show); void srf_sn_mode(int orient); int srf_sn_pick(int e); int srf_sn_enter(void);
int srf_sn_button(int code); void srf_sn_values(int show, int dir); void srf_sn_end(void); void srf_sn_ov(float **pv, int *pn, int *pcap); void srf_sn_dump(void);
int srf_ut_active(void); const char *srf_ut_prompt(void); void srf_ut_begin(int keep); int srf_ut_pick(int e); void srf_ut_values(int keep); void srf_ut_end(void);
/* Surfaces > Offset (OffsetSurfaces, cui_srfedit.c) */
int srf_of_active(void); int srf_of_selecting(void); int srf_of_flip_enabled(void); const char *srf_of_prompt(void); void srf_of_begin(void);
int srf_of_pick(int e); int srf_of_enter(int move, double dist); int srf_of_button(int code); void srf_of_values(int move, double dist); void srf_of_end(void);
void srf_of_ov(float **pv, int *pn, int *pcap); void srf_of_dump(void);
void *srf_tx_take(void);                        /* the open surface transaction handed over (a U_ENTS_MOD's sx; cui_surf.c) */

void srf_trim_dump(void); void srf_tp_dump(void); int srf_rb_active(void); void srf_rb_begin(void); void srf_rb_end(void); int srf_rb_begin_dyno(int e, V3 w, char *msg, size_t msgn); int srf_rb_exec(int e, double u, double v);   /* Remove Boundary (cui_srfedit.c) */
void srf_tp_subst_sync(void);                  /* after an undo / redo: the session ops' references re-pointed by tp_substitute_ent (cui_srfedit.c) */
int geo_has_panel(int c);                       /* 0: the command has no function panel (Remove Boundary; cui_geo.c) */
int srf_ned_clicks(void);                       /* Set Normals / Untrim run: graphics clicks go to geo_click (cui_geo.c) */
void srf_ned_enter(void);                       /* Enter: Set Normals' End Selection (cui_geo.c) */
int srf_solid_exec(int use_current, int level, char *msg, size_t msgn);   /* From Solid (cui_surf.c) */
int srf_loft_exec(Chain *ch, int nch, int ruled, int level, int color, char *msg, size_t msgn);   /* Loft (cui_surf.c) */
int srf_flat_exec(Chain *ch, int nch, int level, int color, char *msg, size_t msgn);   /* Flat Boundary (cui_surf.c) */
enum { SRF_DRAFT = 40, SRF_EXTRUDE = 41 };   /* Surfaces > Create > Draft / Extrude (cui_surf.c; values apart from the SRF_* list above) */
int srf_draft_exec(const Chain *ch, int nch, double len, double ang_deg, int lflip, int aflip, int split, int level, int color, char *msg, size_t msgn);   /* Draft (G_SDRAFT) */
void srf_draft_sync(double *len, double *run, double ang, double *plen, double *prun, double *pang);   /* the dialog's Running Length */
int srf_extr_exec(const Chain *ch, int nch, double prm[12], int level, int color, int **list, int *nlist, char *msg, size_t msgn);   /* Extrude (G_SEXTR) */
void srf_extr_axis_out(const double a[3]); void srf_extr_axis(double a[3]); void srf_extr_reset(void); int srf_extr_base(V3 w); int srf_extr_built(void);
int srf_prim_exec(int kind, V3 base, const double p[6], int axis, int level, int color, char *msg, size_t msgn);   /* Simple: Block (0) / Cylinder (1), cui_surf.c */
void sel_clear(void);
int sel_escape_idle(void);                       /* Esc with no function running: the selection cleared (PumpPreSelection 0x802a -> 0x8104) */
/* Home > Attributes / Organize (cui_attr.c) */
extern int cfg_ln_style; extern double cfg_ln_width;   /* config 10000 / 10001 main line style / width (solidColor: scene.c cfg_solid_color) */
void attr_line_style(int v); void attr_line_width(int v); void attr_point_style(int v);   /* v = -1: the main attribute's */
void attr_default_color(int kind, int c);          /* 0 wireframe, 1 surfaces, 3 solids */
int attr_selected(void); int attr_set_level(int level);
int attr_set_all(int use_color, int color, int use_ln, int ln, int use_pt, int pt, int use_level, int level, int use_w, int w);
void attr_new_ent(int i);
void attr_color_cmd(int kind);
extern double constr_depth; extern int zd_pick; int zd_picking(void); void zd_start(void); void zd_set(double z); void zd_click(double x, double y, double z);   /* Z depth */
void constr_toggle_3d(void);
enum { SR_NONE, SR_LEVEL, SR_ATTRIBS, SR_NONASSOC, SR_BLANK, SR_UNBLANK, SR_DFREGEN, SR_DFBREAK };   /* SR_NONASSOC / SR_BLANK / SR_UNBLANK: cui_delhome.c; SR_DFREGEN: Drafting > Regenerate > Select (cui_dim.c) */
extern int selrun_dlg;                            /* the Change Levels / Attributes dialog is open (SR_LEVEL / SR_ATTRIBS, 0 none) */
extern int selrun_kind;                           /* a Home command waits for its selection (Enter runs it, Esc cancels) */
void selrun_start(int kind); void selrun_end(int ok);
int attr_change_level(int copy, int level);       /* Change Levels' OK: Move (0) / Copy (1) the selection to LEVEL */
int ent_duplicate(int i);
/* Home > Delete > Duplicates / Non-Associative, Home > Display > Blank / Unblank (cui_delhome.c, formats/home_tab_plan.md) */
long dup_delete_basic(void);                     /* delete_duplicates_basic: the summary's total (-1 nothing) */
void home_selrun_begin(int kind);                /* SR_UNBLANK: the blanked entities shown alone while selecting (UnBlankOn) */
void home_selrun_done(int kind, int ok);         /* the selection ended for SR_NONASSOC / SR_BLANK / SR_UNBLANK */
int cui_delhome_script(const char *st, const char *arg);   /* deldup / delnonassoc / blank / unblank / blankdump */
int dim_dependent_count(int t);                  /* drafting entities that depend on entity t (DfDraftDependentOnEnt; cui_dim.c) */
void xf_marks_reset(void);                       /* set_clr_sel_bits(0, 10, ..): the group / result marks off (cui_xform.c) */
int cui_attr_script(const char *st, const char *arg);   /* lnstyle / ptstyle / lnwidth / defcolor / chlevel / setall / zdepth ... */                         /* a copy in place (the clipboard's rules); -1 = a type not copied */                      /* Home > 2D / 3D (cfg_constr_3d)  */                     /* the Colors dialog on a default colour (0 wireframe, 1 surfaces, 3 solids) */
void attr_project_apply(int i, int fl, int color, int level, int ln, int pt, double w, int blanked);
void attr_undo_apply(void *p, int undo); void attr_undo_free(void *p);
void sel_toggle(int e);                          /* a pick on an entity in general selection */
int sel_shift_chain(int e, double wx, double wy);   /* Shift + click at world (wx, wy): the chain through E selected / unselected, or a pending chain cut
                                                    (FUN_1804e8d30 -> FUN_1804e7440); -1 = not chained */
int sel_shift_area(double wx, double wy);        /* Shift + click on empty space: the Area chains at the point (FUN_1804e8920); -1 = none */
void sel_shift_click_begin(void);                /* every view click: FUN_1804e4d20 (0x8030) / the pump's end FUN_1804e2f20 */
void sel_shift_click_end(void);
void sel_shift_reset(void);                      /* the pending partial-chain state ended (FUN_1804e0710) */
void sel_all(void);                              /* SelectAllMask */
void sel_set_list(const char *list);             /* "3,4,5" (test scripts: sel:) */
int ent_users(int i, char *out, size_t n);
void delete_selected_ents(void);
void sld_part_delete(int si, int on);                  /* a part solid deleted (on = 1) / restored (cui_sel.c; formats/solid_delete.md) */
int sld_part_users(int si);
int sld_part_ops(int si, int *out, int cap);          /* their tree indices, ascending */
void ops_delete_now(const int *idx, int n);           /* cui_ops.c: delete for good (DeleteListAndDB), ascending indices */
void ops_delete_list(const int *idx, int n);           /* cui_ops.c: delete operations with no prompt (Undelete restores) */                            /* the operations that reference part solid si */
void hide_toggle(void);                          /* OnHide (Alt+E): show only the selected entities / all again */
int seg_hits_rect(float ax, float ay, float bx, float by, float x0, float y0, float x1, float y1);
char *window_select(float x0, float y0, float x1, float y1, int mode);
int sel_window_idle(void);                       /* general selection with no command running: Ctrl + drag draws a selection window (cui_sel.c) */
void sel_window_done(float x0, float y0, float x1, float y1);   /* its release: the entities by window_select's mode are selected */
char *polygon_select(int mode, const float *px, const float *py, int n);
int op_selected(int i);
int op_nselected(void);
void op_click(int i, int ctrl, int shift);
/* the auto-highlight rule (autohl_active): the front end tells which prompt is up */
typedef struct {
    int blocked;          /* a modal dialog / the backstage / the Tool Manager is up */
    int point_pick;       /* a point pick is running (Analyze AutoCursor, Linking page, Alt+F12, Extrude point) */
    int entity_pick;      /* a dialog's entity pick (colour / level Select, Analyze) */
    int ex_mode, ex_phase;
    int cam_chaining;     /* toolpath chaining / drill points */
    int geo_cmd, geo_need;   /* a wireframe command and its next pick ('p' / 'e' / 'c') */
} CuiHlState;
int cui_autohl_active(const CuiHlState *s);
int cui_hover_update(float mx, float my, int active);   /* 1 when hover_ent changed */
/* the status-bar cursor: the world point under (mx, my) on the grid plane, grid-snapped when Snap to Grid is on
   (Near: within half the pick distance); raw = before the snap. Returns 1 when snapped. */
int cui_cursor_world(float mx, float my, double world[3], double raw[3]);
/* notes (E_NOTE) in the general selection (cui_note.c): the note under the cursor (select_ent_univ's N_ID / W_ID distance, *DPX in px), -1
   none; the strokes of note entity E as world segment pairs (count, *OUT malloc'd) for the selection / highlight draw */
void note_pick_config_changed(void);   /* the configuration was read again: note_pick reads config 15007 anew */
int note_pick(float mx, float my, double *dpx, double wpt[3]);   /* WPT: the note's anchor (+0x70, world) for the shaded-surface depth test */
int note_segs(int e, float **out);
/* dimensions (E_DIM) in the general selection (cui_dim.c) */
const unsigned char *dim_rec(int e);               /* the record drawn for dimension entity E (a part record's replacement first), NULL none */
int dim_part_hidden(const unsigned char *E);        /* the part D_ID record E is not drawn: its Ent deleted, blanked or on a hidden level */
int dim_dnew_drawn(int k);                          /* F.dnew[K] is drawn / picked (on, its entity shown) */
int dim_vis(int e);
void dim_box_dump(int e);
int dp_reset_point(unsigned char E[0x810]);
int dp_regen_point(unsigned char E[0x810], const unsigned char ap[0x98], int use_placement);   /* FUN_180305b40 with the updated aPoint (cui_draft_pt.c); USE_PLACEMENT: DAT_1813d8cd2 */
int dim_follow_move(const int *o, const int *m, int n, int *nref, const char **why);
int dim_regen_auto(void);                         /* DfRegenAuto (config 15005; cui_dim.c) */
void dim_regen_auto_cmd(void);                    /* Drafting > Regenerate > Automatic (doDraft_REGENERATE_AUTOMATIC 0x9488; cui_dim.c) */
int dim_regen_auto_cmd_enabled(void);             /* its update handler: enabled unless DfActive */   /* the dimensions following a Move's geometry (cui_dim.c) */
void dim_regen_all_cmd(void);                     /* Drafting > Regenerate > All / Validate / Select (doDraft_REGENERATE_ALL / _VALIDATE / _SELECTION; cui_dim.c df_regen_db) */
void dim_regen_validate_cmd(void);
int dim_regen_cmd_enabled(void);
int dim_regen_sel_any(void);
void dim_break_run(void);                          /* Drafting > Break Into Lines after the selection (SR_DFBREAK): break_draft_XH_CD */
int dim_break_sel_any(void); void dim_break_dump(void);
void dim_regen_select_run(void);                  /* after the selection (SR_DFREGEN): FUN_1803039c0 */
void dim_regen_dump(void);
extern int cui_script_noregen_ok, cui_script_noregen_choice;
void dim_clip_refs(int d, int slot[4][2], int *base);   /* Copy: the entities dimension D's aPoint slots / ordinate base name (-1 none; cui_dim.c) */
int dim_paste_make(const unsigned char E[0x810]);      /* Paste: a dimension made from a clipboard record (its slots fixed by dim_paste_fix) */
int dim_paste_fix(const int *nd, const int (*slot)[4][2], const int *base, int n, const int *map, int nmap, int *nref, const char **why);
                                                     /* Paste: FUN_180290aa0 / FUN_1802f2480 on the N pasted dimensions ND (MAP: copied entity -> pasted
                                                        entity); the drafting edit transaction of the other dimensions it changed, -1 none */
int dim_xform_rec(unsigned char E[0x810], int d, const double m[9], const double t[3], int kind, double scale, const char **why);   /* a copy of dimension D's record through the transform (cui_dim.c) */          /* DfResetEnt's point regeneration (cui_draft_pt.c) */                           /* tests: dimbox:E */
int dim_win_rect(int e, float x0, float y0, float x1, float y1, int *in, int *any);   /* the window test of dimension E (screen rectangle); 0 = not tested */                                 /* dimension entity E shown: level visible, not blanked, not hidden (Alt+E) */
void dim_attr_put(int e);                           /* Home > Attributes: the record copies' header from the Ent */
int dim_attr_extra(unsigned char *out, int cap);     /* the attribute-changed part records drawn from their copies; the count */
void dim_pick_config_changed(void);
int dim_pick(float mx, float my, double *dpx, double wpt[3]);   /* WPT: the text position (world) for the shaded-surface depth test */
int dim_segs(int e, float **out);
void dim_ent_off(int i); void dim_ent_on(int i);    /* ent_off / ent_on of an E_DIM (cui_undo.c) */
void dims_refresh(int force);                       /* the drafting layer redrawn after a dimension went / came back (FORCE: always) */
void dim_ent_dump(void);                            /* tests: diments */
int dim_assoc_before_delete(int t, URec *r);         /* FUN_1802f03b0 before the Delete takes T: 0 = Cancel (T stays) */
void note_tx_begin(void); int note_tx_end(void);    /* the notes a Delete de-associates (URec.ntx = index + 1) */
void note_tx_undo(int tx, int undo);
extern int df_delete_drw_setting;                   /* DfDeleteDrwSetting (-1 = config 15004 not read yet) */
extern int cui_script_dfwarn_ok, cui_script_dfwarn_ent, cui_script_dfwarn_drw;   /* tests: dialog 448's answer */
/* middle-button rotation: pivot pick + markers */
extern int piv_on, piv_axis_on, piv_axm; extern float piv_sx, piv_sy;
extern const char *PIV_BM0[13]; extern const char *PIV_BM1[27];
void cui_rotate_begin(float mx, float my, double pivot[3], int dyn_free);
/* one drag step of the free rotation with axis mode axm (0 none, 1 Ctrl, 2 X, 3 Y, 4 Z); lx / ly_up = the cursor in
   view pixels from the bottom-left, dx / dy_up the motion */
void cui_rotate_free_step(int axm, int lx, int ly_up, int dx, int dy_up, const double pivot[3]);
extern int dynrot_phase;                         /* Dynamic Rotation (cui_sel.c): 1 the pivot pick, 2 rotating with the cursor */
void dynrot_start(void); void dynrot_pick(const double p[3], int dyn_free); void dynrot_step(int axm, int lx, int ly_up, int dx, int dy_up); void dynrot_end(void);
/* keymap: CONFIG/mastercam.kmp (KEYMAP Mastercam <function> "<keys>"), else Mastercam 2017's shipped defaults */
typedef struct { char fn[48], keys[32]; } CuiKey;
extern CuiKey cui_kmap[128]; extern int cui_nkmap; extern char kmap_src[600];
void cui_kmap_load(void);
void cui_kmap_load_defaults(void);   /* Mastercam 2017's shipped mastercam.kmp */
/* graphics right-click menu: the "Right mouse button menu" dropdown of CONFIG/default.mtb */
typedef struct { int kind; char fn[64]; int sub; } RmbItem;   /* kind 0 function, 1 separator, 2 submenu (dropdown sub) */
typedef struct { char name[64]; int idx; RmbItem it[32]; int n; } RmbDrop;
extern RmbDrop rmb_drop[8]; extern int nrmb_drop, rmb_main;
void rmb_load(void);
int rmb_find(int idx);

/* ------------------------------------------------------------------------------------------------ AutoCursor (cui_snap.c) */
enum { ACS_ORIGIN, ACS_CENTER, ACS_END, ACS_MID, ACS_POINT, ACS_QUAD, ACS_INT, ACS_TAN, ACS_PERP, ACS_NEAR, ACS_HV, ACS_ANG, ACS_TMID, ACS_N };
extern int ac_snap[ACS_N];
/* Fast Point (cui_snap.c: CAutoCursorBar FUN_1800f73c0 / FUN_1800f4d80, CFastPointDlg 1588, mccore parse_pnt) */
extern int fp_default_mode;                       /* fast_data[10] "Default to Fast Point mode" (AutoCursor Settings 357) */
int fp_point_wanted(void);
int fp_key(int vk, int alt, int ctrl, int shift);  /* 0 = not taken, ' ' = open empty, else open with that character */
int fp_parse(const char *txt, const double def[3], double out[3], char *err, size_t errn, char *box, size_t boxn);   /* ERR: a NOT DECODED note, BOX: Mastercam's message box text */
/* the calculator (cui_eval.c: UIEval::EvalToDouble via MCEval; VBScript numeric expressions). 1 = ok, 0 = failed (BOX = the
   ReportError text when Mastercam reports one), -1 = refused (NOTE = what is NOT DECODED); NOTE also carries a script error's text */
int mc_eval(const char *text, double *out, int report, char *box, size_t boxn, char *note, size_t noten);
int mc_eval_expanded(const char *text, char *buf, size_t bn);   /* tests: the text the script engine gets (or the report) */
extern int eval_metric_base;                      /* tests: -1 = the part's units, 0 inch, 1 mm */
int fp_enter(const char *txt);                     /* the dialog's OK: 1 = the point was taken as the pick */
/* the AutoCursor bar (cui_acbar.c: mastercam.dll CAutoCursorBar, decomp/acbar/acbar_range.c; formats/ui.md "AutoCursor bar").
   Commands = the bar's button ids: 0xa038 X lock, 0xa039 X field, 0xa03a / 0xa03b Y, 0xa03c / 0xa03d Z, 0xa03e Fast Point,
   0xa03f Settings, 0xa040 the override drop-down, 0xa041 Help, 0xa042..0xa04e the drop-down's 13 overrides */
extern int ac_power_keys;                         /* fast_data[0xb] "Use Power Keys" (AutoCursor Settings 362) */
extern double acb_val[3];                         /* the X / Y / Z fields' values (+0x17e8 / +0x17f0 / +0x17f8) */
extern int acb_lock[3], acb_sticky[3];            /* the lock buttons: +0x98 locked, +0x99 sticky */
extern double acb_last[3];                        /* the last fast point (+0x17b8 / +0x17c0 / +0x17c8) */
extern int acb_ov;                                /* the one-shot override being picked (0x80xx, 0 none) */
extern int acb_ov_index;                          /* the drop-down's current item (DAT_180864944, 0..12) */
extern int acb_upd;                               /* bumped on every change the bar shows */
int acb_active(void);                             /* check_AC_active: a point is asked for */
int acb_enabled(int cmd);                         /* FUN_1800f4370 */
const char *acb_ov_label(int index);              /* the drop-down item's text (opmanres, '&' kept) */
int acb_ov_cmd(int index);                        /* 0xa042 + index */
void acb_text(int axis, char *b, size_t n);       /* the field's text (make_rstr, prec_tol places) */
void acb_lock_click(int axis);                    /* FUN_1800f0650 */
int acb_commit(int axis, const char *text, char *box, size_t boxn);   /* the field's text committed (FUN_1800f61b0): 1 ok */
void acb_lock_set(int axis, int on);              /* FUN_1800f2c10 */
int acb_all_locked(void);
void acb_take(void);                              /* FUN_1800f7280: the click at the locked point */
int acb_command(int cmd);                         /* ExecuteAutoCursorCommand FUN_1800ed5f0: 1 = done; 2 = open Fast Point; 3 = open the settings */
int acb_key(int vk, int alt, int ctrl, int shift);   /* FUN_1800f73c0 past fp_key: 0 not taken, 1 taken, 'X' / 'Y' / 'Z' focus that field */
void acb_poll(void);                              /* check_AC_active's reset when point entry ends (FUN_1800f6ea0) */
void acb_move(V3 *cur);                           /* a mouse move: update_AC_point, the cursor / rubber band to the locked point */
int acb_click_point(V3 *p);                       /* a point click (FUN_1804e27d0): the locks applied, the fast point saved; 1 = locked */
int acb_ov_click(float mx, float my, const double w[3]);   /* a click while an override is picked: 1 = taken */
int acb_ov_escape(void);                          /* Esc while an override is picked: 1 = taken */
const char *acb_ov_prompt(void);                  /* the override's prompt, or NULL */
extern double ac_ang_step;
extern int geo_snap_kind;
extern int geo_snap_sld; extern double geo_snap_sld_r;   /* the last geo_snap point lies on a solid edge: its edge set (-1 none); a Center hit's radius */
extern int geo_snap_feat_ent, geo_snap_feat;     /* the last geo_snap's feature-pass winner when it won: entity, candidate (line 0 start / 1 end), else -1 */
extern int geo_snap_src;                         /* the wireframe entity the last geo_snap's Point .. Center hit belongs to, -1 none */
extern V3 ac_tmid[2]; extern int ac_tmid_ok[2];
enum { GK_TAN, GK_POINT, GK_END, GK_MID, GK_QUAD, GK_CENTER, GK_INT, GK_ORIGIN, GK_TCTR, GK_TMID, GK_PERP, GK_GRID, GK_HV, GK_NEAR, GK_NONE = 99 };
#define RB_TPN(rb) ((rb) == 0 || (rb) == 17 || (rb) == 35)          /* mask 0x800020001 (dlsearch_tpn:125-126, FUN_180131620:774-776) */
#define RB_HV(rb)  ((rb) == 0 || (rb) == 17 || (rb) == 32 || (rb) == 35)   /* mask 0x900020001 (mccore_autocursor2.c:561-562) */
P2 xy(V3 p);
GE ent_ge(int i);
double angfold_pi(double a);
int geo_snap(V3 *p, const V3 *anchor, int rb, int use_grid);
void geo_snap_ptr(float mx, float my);           /* geo_snap searches around this mouse position (window coords) until _off */
void geo_snap_ptr_off(void);
int geo_cursor_on_plane(const V3 *p);           /* the click's plane point is the cursor (not a view along the plane) */
extern float cui_ptr_x, cui_ptr_y; extern int cui_ptr_ok; extern int cui_view_drag;
int cui_point_pick_active(void);                 /* a point pick outside the wireframe commands waits (live AutoCursor) */
void pp_hover(const double world[3]);
void pp_ov(float **pv, int *pn, int *pcap);
void pp_dump(void);
void snap_bench(int n);                         /* ours (measurements) */
int geo_ang_snap(V3 *p, const V3 *anchor, int rb, int ctrl_down);
void ac_tmid_clear(void);
void ac_tmid_capture(const V3 *cursor);
/* AutoCursor on solids: the bodies shown (bodies_show) and their edges (solid25.c body_brep_edges) for the solid
   passes of geo_snap (formats/ui.md "AutoCursor on solids"); NULL / 0 clears */
void ac_solids_set(const Body *bs, int nb);
int ac_solid_edges(int body, const BEdge **e);

/* ------------------------------------------------------------------------------------------------ overlay (cui_overlay.c) */
extern int overlay_dirty;
void ov_pt(float **pv, int *pn, int *pcap, V3 p, float r, float g, float b);
unsigned short ln_stipple(int style);
int stipple_px(void);
void ov_entity_pat(float **pv, int *pn, int *pcap, const Ent *en, unsigned short pat, const float rgb[3]);
void ov_seg_pat(float **pv, int *pn, int *pcap, V3 a, V3 b, unsigned short pat, const float rgb[3], double *pos);
void ov_entity(float **pv, int *pn, int *pcap, int e, const float rgb[3]);
void ov_fast_marker(float **pv, int *pn, int *pcap, V3 c);   /* draw_fast_marker (0x180331460) */
void build_overlay(void);

/* ------------------------------------------------------------------------------------------------ wireframe commands (cui_geo.c) */
/* the Wireframe tab's commands (formats/wireframe.md; mcamui.c names): geo_cmd = the running one, its picks so far and
   the panel values (GeoParams gps[geo_cmd], derived fields from geo_panel_sync) */
enum { G_NONE, G_POINT, G_PT_DYN, G_PT_SEG, G_PT_END, G_PT_SMALL, G_BOLT,
       G_LINE, G_LPAR, G_LPERP, G_LCLOSE, G_LBIS, G_LTAN,
       G_CIRCLE, G_ARC3, G_ATAN, G_CEDGE, G_AEND, G_APOLAR, G_APOLEND,
       G_RECT, G_RSHAPE, G_POLY, G_ELLIPSE, G_HELIX, G_SPIRAL, G_BBOX,
       G_TRIM, G_BREAK2, G_JOIN, G_BREAKX, G_BREAKN, G_TRIMMANY, G_BREAKPTS,
       G_FILLET, G_FILLETC, G_CHAMF, G_CHAMFC, G_OFFSET, G_OFFSETC, G_PROJECT, G_CLOSEARC, G_BRKCIRC,
       G_XTRANS, G_XTRANS3D, G_XROT, G_XORIGIN, G_XMIRROR, G_XARRAY, G_XSTRETCH, G_XDIST, G_XDYN, G_XSCALE,   /* Transform tab (cui_xform.c; G_XDYN Dynamic: + cui_xdyn.c) */
       G_XROLL,   /* Transform > Roll: a chain command (cui_xroll.c) */
       G_DIMH, G_DIMV, G_DIMP,                                                                 /* Drafting tab (cui_draft.c) */
       G_ORDH, G_ORDV, G_ORDP, G_ORDE, G_ORDA,                                                               /* Drafting > Ordinate (cui_draft_ord.c) */
       G_DIMC, G_DIMA, G_DIMB, G_DIMCH, G_DIMPT, G_DIMT, G_DIMPP, G_NOTE, G_LDR, G_WIT,                                                                      /* Drafting tab: Circular (cui_draft_dim.c), Angular (cui_draft_ang.c) */
       G_SREV,                                                                                  /* Surfaces > Revolve (cui_surf.c) */
       G_SNSET, G_SNORIENT, G_SUNTRIM, G_SRMBND,                                                                /* Surfaces > Normals > Set, Untrim (cui_srfedit.c) */
       G_SBLOCK, G_SCYL, G_SSPH, G_SCONE, G_STOR, G_SFLAT, G_SSOLID, G_SLOFT, G_CCONST, G_CFLOW, G_CDYN, G_CEDGE1, G_CEDGEA, G_CSLICE, G_LNORM, G_CINT, G_CSURF,                                                                     /* Surfaces > Simple > Block / Cylinder (cui_surf.c) */
       G_PTNODES, G_CVIEWS, G_RGROOVE, G_LETTERS,                                                                     /* N9-16 (cui_wfmisc.c): Point Nodes, Combine Views, Relief Groove */
       G_SPLMAN, G_SPLAUTO, G_SPLBLEND, G_SPLCURV, G_X2NURBS, G_UNTRIM, G_SIMPL, G_MODIFYSP, G_REFIT,   /* the spline commands (cui_spline.c, formats/wireframe.md "Wireframe spline commands") */
       G_CPART,   /* Wireframe > Curve Parting Line (cui_partline.c) */
       G_SDRAFT, G_SEXTR,   /* Surfaces > Create > Draft / Extrude (cui_surf.c, cui_geo.c) */
       G_SEXT,    /* Surfaces > Modify > Extend (cui_srftrim.c) */
       G_STRIMS,  /* Surfaces > Trim to Surfaces (cui_srftrim.c) */
       G_SOFFSET, /* Surfaces > Create > Offset (cui_srfedit.c) */
       G_STRIMP,  /* Surfaces > Trim to Plane (cui_srftrim.c) */
       G_TPROF, G_SILB,   /* Wireframe > Shapes > Turn Profile / Silhouette Boundary (cui_ifk.c) */
       G_SFILS,   /* Surfaces > Fillet to Surfaces (cui_srftrim.c) */
       G_SFILP,   /* Surfaces > Fillet to Plane (cui_srftrim.c) */
       G_STRIMC,  /* Surfaces > Trim to Curves (cui_srftrim.c) */
       /* (keep G_NCMD last) */                                                                     /* Surfaces > Simple > Block / Cylinder (cui_surf.c) */
       G_NCMD };
int wm_ptnodes(int e);                           /* cui_wfmisc.c */
void wm_ln_begin(void); void wm_ln_end(void); int wm_ln_active(void); void wm_ln_take(int e, V3 w); void wm_ln_click_pick(float mx, float my, V3 w); void wm_ln_hover(V3 w, int snapped);
void wm_ln_exec(void); void wm_ln_apply(void); void wm_ln_reselect(void); int wm_ln_enable_reselect(void); int wm_ln_enable_apply(void); void wm_ln_ov(float **pv, int *pn, int *pcap);   /* Line Normal (cui_wfmisc.c) */
void geo_add_like(int i, const GE *pieces, int n);   /* cui_geo.c: pieces with entity i's attributes */
void geo_pt_style_changed(void);
/* Bolt Circle (cui_bolt.c; mccad OnBoltCircle + BoltCircleDlg, dialog mccadres 10266; user decision BC-1) */
#define BC_MAXN 1024                                  /* a removal list's room */
#define BC_MAXITEMS 64                                /* a combo's list (the values typed in this dialog) */
enum { BCK_GROUP, BCK_BMP, BCK_BMPBTN, BCK_COMBO, BCK_CHECK, BCK_RADIO, BCK_BTN };
typedef struct { int kind, id, x, y, w, h; const char *text; int bmp; int hidden; } BcCtl;   /* bmp > 0 mccoreres, < 0 mccadres (BCK_BTN: uictrls); hidden 1 invisible, -1 greyed */
#define BC10266_N 37
#define BC10266_W 141
#define BC10266_H 444
extern const BcCtl BC10266[BC10266_N];
typedef struct {
    char txt[5][64]; char item[5][BC_MAXITEMS][32]; int nitem[5], cursel[5]; double cv[5];   /* combos 740 741 10265 10267 10266: text, list, bound value */
    int chk[6];                                       /* 10260 Points, 10261 Arcs, 568 Center Point, 10264 Full Circle, 569 Reference Circle, 570 Rotary Axis */
    int rad_dim, rad_axis, rad_full;                  /* +0x14058 (10262 / 10263), +0x14140 (10271 ..), +0x14228 (10280 / 10281) */
    int en_hole, en_axis, en_fullrad, en_n, en_ang, flip, upd;
    int recent;                                       /* +0x1658: FUN_180060470 ran (the destructor then saves the lists, FUN_1800643c0) */
    int clue_id, nclue; char clue[96];                /* the last DDX failure's ClueWnd (the combo, a counter, "<min> to <max>") */
    int session;                                      /* one per Create (FUN_180060670) */
} BcDlg;
extern BcDlg bcd;
void bc_begin(void); void bc_end(void); int bc_is_active(void); int bc_suspended(void); const char *bc_prompt(void); int bc_need(void);
void bc_take(int e, V3 w); void bc_enter(void); void bc_esc(void); void bc_msg(int code); void bc_close(void);
void bc_click(int id); void bc_combo_text(int id, const char *s); void bc_combo_done(int id); void bc_combo_sel(int id, int i); void bc_spin(int id, int delta);
int bc_ctl_enabled(int id); int bc_ctl_checked(int id); int bc_combo_index(int id);
int bc_live_list(const int **l); int bc_ref_ent(void); void bc_dump(void); int bc_script(const char *st, const char *arg);
void bc_spin_killfocus(int id); int bc_field_color(void); void bc_status(int code);
void status_poll(void);                          /* cui_attr.c: the main attributes / Z / 2D-3D / Cplane compared with the last poll -> NotifyUserApp codes */
extern int bc_last_warn;                       /* cui_geo.c: the main point style changed while Point Position runs (its live point, the Mode radio) */
void wm_combine_views(void);
int wm_script(const char *st, const char *arg);
void geo_let_chain_changed(void); void geo_let_point(V3 p);   /* geo_let_point: Create Letters' arc pick built live (ours, user decision LET-1) */
void wm_let_chain_exec(void); int wm_let_arcpick(int e, V3 w); int wm_let_wants_arc(void); int wm_let_chain(void); int wm_let_take_cancelled(void); const char *wm_let_prompt(void);
void wm_let_begin(void); void wm_let_exec(V3 w); int wm_let_ported(void); int wm_let_mode(void); void wm_let_gpset(const char *k, double x, const char *sv);
void wm_rg_gpset(const char *k, double x);
void wm_rg_begin(void); int wm_rg_exec(void); void wm_rg_ok(void); void wm_rg_pick(double wx, double wy, double wz); int wm_rg_prevsel(void);
extern int wm_rg_wait; void wm_rg_wait_start(void); void wm_rg_enter(void);   /* Preview: wait_for_space (Enter) */
extern int wm_rg_picking;                        /* Relief Groove's Select button: the next point is the groove position */
enum { TR_AUTO = 0, TR_1, TR_2, TR_3, TR_DIVIDE, TR_POINT, TR_LENGTH };   /* Mastercam's trim mode numbers (FUN_1800ce550) */
/* command options: one set per command (each Mastercam function panel has its own model and persisted keys -
   geopanel_ui.inc); `gp` is the running command's set. The fields the geometry reads (len, dist, r, n, ...) are derived
   from the panel values (v_*) and locks (lk_*) by geo_panel_sync each frame. */
typedef struct {
    double len, ang, dist, r, sa, ea, rot, ea_r, eb_r, pitch, revs, zpitch, z, maxr, d2, corner_r, hole_dia, bolt_r;
    double taper, height, pitch2, zpitch2, ell_tol;         /* Helix taper (HELIX_PARAMS [3]), Height (control 750), Spiral final pitches (SPIRAL_PARAMS [3], [5]), Ellipse tolerance (+0x20) */
    int anchor;                                             /* Rectangular Shapes base point 1..9 (0 = from anchor_ctr, the older scenes' field) */
    int ofc_ila;                                            /* Offset Chains: Infinite Look Ahead (check 1668, DAT_180242a08; default 1) */
    int ell_out;                                            /* Ellipse output type (+0x1c): 0 NURBS, 1 arcs, 2 lines */
    int n, copies, mode, trim, anchor_ctr, flat, horiz, vert, pts, circles, ctr, del, move, shape, round, cw, cont, partial;
    int lk_r, lk_sa, lk_ea;                                   /* Arc Polar locks (panel +0x10 / +0x30 / +0x40) */
    double chw;                                        /* chamfer entities Width (struct +0x20) */
    /* panel model (geopanel_ui.inc): EvaluatorBox values and hard locks, radio groups and check boxes */
    double v_len, v_ang, v_dist, v_r, v_w, v_h, v_tol, v_step;
    int v_n, lk_len, lk_ang, lk_dist, lk_n, lk_w, lk_h;
    int lk_ra, lk_rb;                                  /* Ellipse: the A / B radius locks (CEllipseDlg param +0x18 / +0x08, create_ellipse.c) */
    int edit_pt;                                       /* Line Endpoints CurrentlyEditing (PointToEdit: 0 One, 1 Two, 2 None; manager +0x80,
                                                          FUN_1800bfd20 starts it at 2) */
    int entmode, multi, dir, single, tangent, style, method, action, lines, trimmode, start_pt, inverted, full, refcirc, surf, cmode;
    /* Bounding Box (cui_bbox.c): the panel model = the settings struct (spec bboxpanel 1): sizes +8..+0x28, the read-only
       Volume; AllEntities +0, VM Shape (0 Rectangular / 1 Cylindrical = !+0x30), RectangularOrigin +0x34, CylindricalOrigin
       +0x38 (0 Top, 1 Bottom, 2 Center), the axis as the struct code +0x3c (0 Z, 1 Y, 2 X), CenterOnAxis +0x40, Incremental
       +0x41, BothDirections +0x42, the create flags +1..+4, CreateToolPlane +0x43, SetAsCurrentToolPlane +0x50, SetWCS +0x51 */
    double bb_sx, bb_sy, bb_sz, bb_r, bb_h, bb_vol;
    int bb_all, bb_shape, bb_rorg, bb_corg, bb_axis, bb_center, bb_incr, bb_both, bb_lines, bb_pts, bb_ctr, bb_solids, bb_ctp, bb_tpcur, bb_tpwcs;
    char bb_tpname[64];                          /* Create Tool Plane Name (settings +0x48 CString) */
    /* Fillet to Surfaces (cui_srftrim.c): the panel check boxes Trim / Join / Auto preview (+0x20..+0x22), the options bytes [0..10], Original
       Surface (+0x18: 0 Keep, 1 Delete), Trim Surface(s) (+0x1c: 0 1, 1 2, 2 Both), Join results tolerance (+0x10); the radius is v_r */
    int sf_trim, sf_join, sf_auto, sf_opt[11], sf_del, sf_which; double sf_jtol;
} GeoParams;
extern GeoParams gps[G_NCMD];
extern int geo_cmd, geo_npick, geo_nent, geo_phase, geo_applied;
extern V3 geo_pick[4], geo_entpt[4]; extern int geo_ent[4];
/* the chain commands (Fillet Chains, Chamfer Chains, Offset Chains): their chain_it runs the Chaining dialog
   (geo_chaining, cui_chain.c chain_begin_geo); its OK hands the chains over (geo_chains_done, called by the UI's
   cui_hooks.chain_ok while geo_chaining); the command then works on every chain of geo_chains */
extern int geo_chaining, geo_nchains; extern Chain geo_chains[256];
int geo_chain_cmd(int c);
void geo_chains_done(void);
int geo_panel_enabled(void);                     /* the panel takes input (EnableWindow(0) while chain_it runs) */
int geo_panel_apply_enabled(void);               /* the Apply button (the managers' EnableApply) */
extern int geo_panel_req;                        /* a panel code posted by a body button (4 = Reselect), -1 = none */
extern int geo_live, *geo_live_l, geo_live_n;    /* the live result (sketcher live colour) and its entities */
extern double geo_dia, geo_rw, geo_rh, geo_poly_r; extern int geo_poly_n;
extern int geo_level, geo_color;                 /* the main attributes new entities get */
extern V3 geo_cursor; extern int geo_cursor_ok, geo_snapped, geo_snap_ent;   /* the drawing cursor (snapped) */
extern int geo_click_alt;
const char *geo_panel_title(int c);
const char *geo_name(int c);
int geo_find(const char *name);                  /* the command of a ribbon label (0 = not ported: greyed) */
int geo_start(const char *name);
const char *geo_steps(void);                     /* the picks it needs: p point, e entity, c chain; "" = on the selection */
const char *geo_prompt(void);
int geo_need(void);                              /* the next pick ('p' / 'e' / 'c'), 0 = none */
int geo_rb_type(void);
void geo_take(int e, V3 w);                      /* a pick: entity e (or -1) at w */
void geo_point(V3 p);
void geo_reset_picks(void);
void geo_add(int type, V3 a, V3 b, V3 c, double r, double a0, double sw);
void geo_line(V3 a, V3 b);
void geo_run(void);
void geo_exec(void);
void geo_apply(void);                            /* the selection commands' Apply */
void geo_end(void);
void geo_cancel(void);                           /* Esc / Cancel */
extern int geo_panel_layout;                     /* bumped when a command's panel rows change (the front end rebuilds the panel) */
void geo_escape(void);                           /* the Esc key: geo_cancel, a Transform dialog xf_escape */
void geo_live_commit(void);
void geo_live_drop(void);
void geo_live_update(void);                      /* a panel value changed: rebuild the live result */
/* the lock fields lk_*: bit GEO_LK_HARD = the EvaluatorBox's lock button (IsLocked = the model's IsHardLocked), bit GEO_LK_SOFT =
   its soft lock (IsSoftLocked: cncsoftware.controls.dll ValueLockBehavior.OnGotKeyboardFocus sets it when a HasLock box gets
   the keyboard focus, evaluatorbox.baml Setter_20 / _21). The commands' panel readers take FunctionPanelEditableDouble::
   GetLocked(false) = hard || soft (mastercam.dll @180191fd0; e.g. sketcher_line_1.c FUN_1800c3e10 :4545), so a nonzero lk_*
   is "locked"; geo_soft_lock_cmd: the commands whose soft-lock clearing is ported (the others ignore the focus) */
enum { GEO_LK_HARD = 1, GEO_LK_SOFT = 2 };
int geo_soft_lock_cmd(int c);
int geo_line_rb_seg(V3 c, V3 *a, V3 *b);         /* the Line Endpoints rubber band at cursor c (the overlay, tests) */
void geo_lock_button(int *lk);                   /* a lock button clicked (lk's hard bit toggled): the dialog's own handling */
/* panel model: geo_panel_sync derives the geometry's values from the panel values / locks; pk_note stores the
   changed persisted keys (<config dir>/panel_keys.tsv); geo_panel_button: 0 OK, 1 OK-New (Apply), 2 Cancel */
void geo_panel_sync(void);
void pk_note(int c);
void geo_panel_button(int code);
/* the panel's contents (formats/ui_wireframe_panels.txt) walked through the UI's builder, in order; texts keep the
   WPF access-key underscores. exp: an AdvancedExpander, returns 1 when open (its controls follow, then end); radio /
   check / num / inum edit *var when the user changes them (en = enabled); lk = the EvaluatorBox hard lock (NULL: none);
   toggle = n Reselect / point ToggleButtons: code >= 0 = a live button that posts that panel code when clicked (the
   chain commands' Reselect, 4), -1 = not ported (greyed); combo: items, *ix, the item index that is not ported */
typedef struct {
    int (*exp)(void *u, const char *hdr);
    void (*end)(void *u);
    void (*label)(void *u, const char *t);
    int (*radio)(void *u, const char *t, int *var, int val, int en);
    void (*check)(void *u, const char *t, int *var, int en);
    void (*toggle)(void *u, const char *t, int n, int code);
    void (*num)(void *u, const char *label, const char *id, double *v, int *lk, int en, double lo, double hi);
    void (*inum)(void *u, const char *label, const char *id, int *v, int *lk, int en, int lo, int hi);
    void (*combo)(void *u, const char **items, int n, int *ix, int greyed);
    /* tab: the start of tab ix (geo_panel_tabs order) - 1 = walk its contents (mcamui: the shown tab only; Qt: every tab,
       each into its own page). NULL = no tabs (everything is walked) */
    int (*tab)(void *u, int ix, const char *name);
    /* text: a TextBox editing buf (n bytes incl. the NUL), en = enabled. NULL = not provided (left out) */
    void (*text)(void *u, const char *label, const char *id, char *buf, int n, int en);
    /* tbtn: n ToggleButtons in a row bound to *var (labels t separated by '|'): button i is checked when *var == i; a click sets
       *var = (*var == i ? none : i) (WireframeLineEndpointsManagerViewModel.OnSetCurrentlyEditingCommand, mccad.interop.dll);
       button i enabled when en bit i is set. NULL = not provided */
    void (*tbtn)(void *u, const char *t, int n, int *var, int none, int en);
    /* nstep (ours, user decision XF-1 amendment): a "-" and a "+" button on the row of the number box walked just before, posting panel
       codes cminus / cplus (as toggle's); not an item of its own. NULL = not provided */
    void (*nstep)(void *u, int cminus, int cplus, int en);
} CuiPanelOps;
/* a function panel's model for the Qt GeoPanel (ours: the walk above, for panels that are not geo_cmd's). NULL members: not provided */
typedef struct CuiPanelSrc {
    int (*cmd)(void);                            /* the panel shown (0 none) */
    const char *(*name)(int c);                  /* its caption */
    void (*body)(const CuiPanelOps *ops, void *u);
    const char *const *(*tabs)(int *n);
    void (*sync)(void);                          /* before the first walk */
    void (*changed)(int c);                      /* a value was written through the walk */
    int (*enabled)(void);                        /* the panel takes input */
    int (*ok_enabled)(void);                     /* OK / OK-New (the FunctionPanel's validator state) */
    int (*apply_enabled)(void);
    int (*buttons)(void);                        /* bit 0 OK, 1 OK-New, 2 Cancel (HasOKButton / HasOKNewButton / HasCancelButton) */
    int (*layout)(void);                         /* bumped when the rows change (rebuild) */
} CuiPanelSrc;
/* Solids > From Surfaces / Thicken panels (cui_sldpnl.c; formats/solid_from_surfaces.md 5, solid_thicken.md 5) */
extern const CuiPanelSrc mpp_src;
int mpp_on(void);                                /* a From Surfaces / Thicken panel is up */
int mpp_blocks_click(void);                      /* graphics clicks do nothing (the panel's get_event mask 0x208) */
void mpp_button(int code);                       /* MPP_* panel codes */
void mpp_enter(void);                            /* the Enter key while From Surfaces / Thicken runs (mp_ok) */
void mpp_reset(void);                            /* the command ended (mp_end) */
int mpp_thk_edit(int si, int k, const char *name, int dir, double t1, double t2);   /* Edit Parameters on a stored Thicken op */
int mpp_thk_pick(int part, int idx);             /* Thicken: a solid picked (mp_take_solid): the F.solids index taken, -1 refused */
/* cui_modelprep.c's side (sld-next2) */
extern double fs_tol, thk_t1, thk_t2; extern int fs_disp, fs_curves, fs_color, thk_dir;
int fs_is_sheet(int si);                         /* is_solid_a_sheet */
void fs_apply(int *sl, int ns, const int *shs, int nsh);   /* StitchSurfaces on the list (sl malloc'ed, freed) */
int mp_load_solid(int si); int mp_cur_solid(void); void mp_drop_solid(void);
int mpp_esc(void);                                /* Esc: 1 = handled by the panel (Select Target) */
int mp_thk_apply(int dir, double t1, double t2, const char *name);   /* sld_new_thicken on the taken sheet; 1 = made */
void mpp_dump(void);
int cui_sldpnl_script(const char *st, const char *arg);
enum { MPP_OK = 0, MPP_OKNEW = 1, MPP_CANCEL = 2, MPP_ADDSEL = 3, MPP_RESELALL = 4, MPP_COLOR = 5, MPP_SELTARGET = 6, MPP_REVERSE = 7, MPP_PREVIEW = 8 };
void geo_panel_body(const CuiPanelOps *ops, void *u);
void wm_rg_panel(const CuiPanelOps *ops, void *u);       /* cui_wfmisc.c */
void wm_let_panel(const CuiPanelOps *ops, void *u);
const char *const *geo_panel_tabs(int *n);       /* the running panel's tabs ("Basic"; Bounding Box: "Basic", "Advanced") */
/* ---- the Bounding Box function panel (cui_bbox.c; mccad create_bbox / create_boundingshape_either_method -> FUN_180343ae0) */
void bb_begin(int stock);                        /* geo_start of "Bounding Box" (stock = the Stock Setup's Bounding box button) */
void bb_stock_run(void);                         /* Stock Setup 25451: the sheet hidden (st_pick = ST_PICK_BBOX), the panel in stock mode */
void bb_abort(void);                             /* the command ends without OK (another command, geo_end): Cancel */
void bb_poll(void);                              /* a panel value changed (geo_live_update): the posted panel code's handling */
int bb_button(int code);                         /* panel codes 0 OK, 1 Apply, 2 Cancel, 7 Select; 1 = handled */
int bb_selecting(void);                          /* the Manual selection (select_ents) is running: Enter ends it (bb_enter) */
void bb_enter(void);
int bb_on(void);
int bb_apply_enabled(void);
void bb_panel_body(const CuiPanelOps *ops, void *u);
/* ---- the Transform tab (cui_xform.c; MCCADUTIL do_xform_* over mccore Xf*, formats/wireframe.md "Transform") */
/* ---- the Drafting tab: Horizontal / Vertical / Parallel linear dimensions (cui_draft.c; formats/drafting/create.md) */
int dr_cmd(int c);                                /* c is a drafting command (G_DIMH .. G_DIMP) */
const char *dr_label(int c);                      /* its ribbon label */
int dr_find_ft(const char *ft);                   /* the command of a ribbon FT function (doDraft_DIMENSION_*), 0 = not ported */
int dr_begin(int c);                              /* geo_start: 0 = refused (no stroke fonts) */
void dr_end(void);                                /* geo_end: the live entity committed */
int dr_need(void);                                /* 'e' first pick (point or line), 'p' second point, 't' text placement */
int dr_click(float mx, float my, const double w[3], int ctrl);
int dr_move(const double world[3], int ctrl);     /* a mouse move (placement): 1 = taken */
int dr_esc(void);                                 /* Esc: 1 = a dimension in progress was cancelled (the command goes on) */
int dr_button(int code);                          /* panel code: 1 = handled (OK-New), 0 = the command ends */
const char *dr_prompt_text(void);
int dr_live_on(void);
void dr_scene(void);                              /* the session's drafting entities to the scene (scene_draft_session) */
/* ---- the Drafting tab's Ordinate group: Horizontal / Vertical / Parallel ordinate dimensions (cui_draft_ord.c; formats/drafting/create.md 8);
   the same roles as the dr_* calls above */
void cui_spldump(void);                         /* tests: the spldump hook (cui_spline.c) */
int si_cmd(int c); int si_begin(int c); void si_end(void); void si_script(const char *arg); void si_take(int e, V3 p); int si_need(void); const char *si_prompt_text(void); int si_click(float mx, float my, const double w[3], int ctrl); int si_esc(void); void si_panel_sync(void); int si_button(int code); void si_panel_body(const CuiPanelOps *ops, void *u); void si_enter_key(void);   /* Curve at Intersection (cui_srfint.c) */
int pln_cmd(int c); int pln_begin(int c); void pln_end(void); void pln_script(const char *arg); void pln_take(int e, V3 p); int pln_need(void); const char *pln_prompt_text(void); int pln_click(float mx, float my, const double w[3], int ctrl); int pln_esc(void); void pln_panel_sync(void); int pln_button(int code); void pln_panel_body(const CuiPanelOps *ops, void *u); void pln_enter_key(void);   /* Curve Parting Line (cui_partline.c) */
int sl_cmd(int c); int sl_begin(int c); void sl_end(void); void sl_script(const char *arg); void sl_take(int e, V3 p); int sl_need(void); const char *sl_prompt_text(void); int sl_click(float mx, float my, const double w[3], int ctrl); int sl_esc(void); void sl_enter_key(void); int sl_button(int code); void sl_panel_sync(void); void sl_panel_body(const CuiPanelOps *ops, void *u);   /* Curve Slice (cui_slice.c) */
/* dyno_surf (cui_dsurf.c, mccore 0x1803210c0) and Curve Dynamic (sketcher_curve_4) */
int ds_running(void); int ds_autocursor(void); void ds_start(int ent, int mode, int p4, double u, double v); int ds_event(int code, const double uu[2], const double *snap); void ds_uu(const double raw[3], double uu[2]); void ds_overlay(float **pv, int *pn, int *pcap); int ds_uv(double *u, double *v); int ds_last_aborted(void); int ds_debug_poly(void); int ds_point_count(void);
int srf_crv_edge_supported(int e, char *msg, size_t msgn); int srf_crv_edge_one(int e, double u, double v, double ang, int level, int color, char *msg, size_t msgn); int srf_crv_edge_all(int e, double ang, int level, int color, char *msg, size_t msgn);
int srf_crv_edge_begin(int e, V3 w, char *msg, size_t msgn); int srf_crv_const_begin(int e, V3 w, char *msg, size_t msgn); int cdyn_take(int e, V3 w); void cdyn_collect(void); int cdyn_build(void); int cdyn_points(void);
int srf_ext_supported(int e, char *msg, size_t msgn); int srf_ext_begin(int e, V3 w, char *msg, size_t msgn); void srf_ext_edge(int e, double u, double v);   /* Surfaces > Extend (cui_srftrim.c) */
int srf_ext_exec(int e, double len, int to_plane, int linear, int keep, int level, int color, char *msg, size_t msgn);   /* -1: To plane, the Plane Selection dialog opened (the build follows from its callback) */
void srf_ext_reset(void); void srf_ext_plane_forget(void); void geo_sext_plane_done(int e);   /* Extend To plane (cui_srftrim.c / cui_geo.c) */
/* Surfaces > Trim to Surfaces (trim_surface_1, cui_srftrim.c G_STRIMS) */
void srf_trims_begin(void); int srf_trims_phase(void); int srf_trims_ready(int option); const char *srf_trims_prompt(int option);
int srf_trims_enter(char *msg, size_t msgn); int srf_trims_click(int e, V3 w, int option, char *msg, size_t msgn); void srf_trims_keep(int e, double u, double v);
void srf_trims_restart(void);
/* Surfaces > Fillet to Surfaces (fillet_surface_1, cui_srftrim.c G_SFILS) */
void srf_fils_begin(void); int srf_fils_phase(void); const char *srf_fils_prompt(void); void srf_fils_enter(char *msg, size_t msgn); void srf_fils_restart(int apply);
int srf_fils_preview(void); int srf_fils_due(void); int srf_fils_apply_enabled(void); void srf_fils_changed(int autopv, int opts, int preview_btn); void srf_fils_built(void);
void geo_fils_build(int live);                    /* the build FUN_1800a2760 with the panel's values (cui_geo.c); live 0: committed at once */
void geo_filopt_done(int trim);                   /* the Options dialog 1111 ended (cui_geo.c): the panel's Trim = opt[7], then 0x6b */
int srf_fils_exec(double r, int trim, int join, const int opt[11], double jtol, int level, int color, char *msg, size_t msgn);
int srf_trims_exec(int option, int ext, int split, int keepm, int usecur, int keep, int level, int color, char *msg, size_t msgn);
int srf_trimp_exec(const int *ents, int n, const double org[3], const double nrm[3], int delun, int split, int keepm, int usecur, int keep, int level, int color, char *msg, size_t msgn);   /* Trim to Plane's build */
/* Wireframe > Turn Profile / Silhouette Boundary (cui_ifk.c; formats/interfacial.md 14.1, 14.8) */
void ifk_panel_body(const CuiPanelOps *ops, void *u); void ifk_offchk_file(const char *path);
int ifk_cmd_is(int c); int ifk_phase(void); const char *ifk_prompt(void); void ifk_begin(int c); void ifk_end(void); void ifk_enter(void);
int ifk_click(float mx, float my, const double w[3]); void ifk_axis_ent(int e, double t); int ifk_button(int code); int ifk_panel_enabled(void); int ifk_apply_enabled(void);
/* Surfaces > Fillet to Plane (fillet_surface_3, cui_srftrim.c G_SFILP; the build from cui_geo.c geo_filp_build) */
void srf_filp_begin(int autopv); int srf_filp_phase(void); const char *srf_filp_prompt(void); int srf_filp_preview(void); int srf_filp_due(void);
void srf_filp_enter(void); void srf_filp_changed(int autopv, int opts_changed, int preview_btn); void srf_filp_reselect_surfs(void); void srf_filp_reselect_plane(void);
void srf_filp_restart(void); void srf_filp_built(void); void srf_filp_end(void); void geo_filp_build(int live); void geo_panel_button(int code);
int srf_filp_exec(double r, int trim, int join, const int opt[11], double jtol, int level, int color, char *msg, size_t msgn);
/* Surfaces > Trim to Plane (trim_surface_3, cui_srftrim.c G_STRIMP; the build from cui_geo.c geo_trimp_build) */
void srf_trimp_begin(void); int srf_trimp_phase(void); const char *srf_trimp_prompt(void); void srf_trimp_enter(void); void srf_trimp_restart(void);
void srf_trimp_reselect_surfs(void); void srf_trimp_reselect_plane(void); void srf_trimp_end(void); void geo_trimp_build(void);
int srf_trimp_run(int delun, int split, int keepm, int usecur, int keep, int level, int color, char *msg, size_t msgn);
/* Surfaces > Trim to Curves (trim_surface_2, cui_srftrim.c G_STRIMC; chain_it / the build from cui_geo.c geo_trimc_chain / geo_trimc_build) */
void srf_trimc_begin(void); int srf_trimc_phase(void); int srf_trimc_ready(void); const char *srf_trimc_prompt(void); int srf_trimc_enter(void);
int srf_trimc_chains(Chain *ch, int n); int srf_trimc_click(int e, V3 w, char *msg, size_t msgn); int srf_trimc_keep(int aborted, double u, double v);
void srf_trimc_restart(void); void srf_trimc_reselect_surfs(void); void srf_trimc_reselect_chains(void); void srf_trimc_end(void); void geo_trimc_chain(void); void geo_trimc_build(void);
int srf_trimc_exec(int proj, int interf, int ext, int split, int keepm, int usecur, int keep, int level, int color, char *msg, size_t msgn);
extern int srf_front_color;                     /* cui_surf.c: surfaceFrontColor */
void geo_ce_enter(void);   /* Curve All Edges: the Enter of its selection / options */
void geo_ds_key(int code);   /* Enter (0xb) / the Esc path of a running dyno_surf: cui_geo.c */
int sp_cmd(int c);                                /* the spline family (cui_spline.c): G_SPLMAN .. G_REFIT, G_CSURF */
void csf_run(void);                               /* Curve Surface (cui_csurf.c): the selected curves made surface curves */
int sp_begin(int c); void sp_end(void); void sp_curv_reset(void); void sp_curv_run(void); void sp_curv_panel(const CuiPanelOps *ops, void *u); void sp_move(void); void sp_script(const char *arg); void sp_take(int e, V3 p); int sp_need(void); const char *sp_prompt_text(void); int sp_click(float mx, float my, const double w[3], int ctrl); int sp_esc(void); int sp_button(int code); void sp_enter_key(void); void sp_panel_body(const CuiPanelOps *ops, void *u); void sp_panel_sync(void); void sp_overlay(float **pv, int *pn, int *pcap);
int do_cmd(int c);
const char *do_label(int c);
int do_find_ft(const char *ft);
int do_begin(int c);
void do_end(void);
int do_need(void);
int do_click(float mx, float my, const double w[3], int ctrl);
int do_move(const double world[3], int ctrl);
int do_esc(void);
int do_button(int code);
const char *do_prompt_text(void);
void do_panel_body(const CuiPanelOps *ops, void *u);
const char *const *do_panel_tabs(int *n);
void do_panel_sync(void);
int do_script(const char *st, const char *arg);
/* ---- the pick of an existing drafting entity (cui_draft_pick.c over viewer/draft_pick.c: select_ent_univ's drafting cases,
   formats/drafting/create.md 9) - shared by the Drafting commands */
typedef struct { const unsigned char *E; int file; int dnew; double dist; } CuiDraftHit;   /* the record; the part's drafting index or -1;
                                                                                    the session's McamFile.dnew index or -1 */
int cui_draft_pick(const double w[3], int mask, CuiDraftHit *hit);   /* W: the mouse's world point on the construction plane; MASK 0x40
                                                                        dimensions / 0x10 notes / 0x20 witness-leaders; 1 = picked */
const unsigned char *cui_draft_mod(const unsigned char *fileE);
struct DraftDoc; const struct DraftDoc *cui_draft_doc(void);
void cui_draft_edit_begin(void);                  /* one undo step of rewritten drafting records (ours; cui_draft_pick.c) */
int cui_draft_edit_rec(const CuiDraftHit *src, const unsigned char newE[0x810]);   /* SRC rewritten as NEWE: its dnew index */
int cui_draft_edit_rec_ents(const CuiDraftHit *src, const unsigned char newE[0x810], const int *newent);   /* + a made-here record's ent[] */
int cui_draft_edit_end(void);                     /* closed without an undo step of its own: the transaction index (URec.dtx), -1 none */
void cui_draft_edit_commit(void);
void dr_edit_undo(int tx, int undo);
int cui_draft_is_repl(int k);                     /* McamFile.dnew[k] replaces a part record (its eptr at +0x20) */
int cui_draft_hide(const unsigned long long *eptrs, int n);    /* part records not drawn (a drag draws their copies); 1 = changed */   /* the open part's drafting records (viewer/draft.h), read once per part */   /* a part record edited here: its edited bytes (NULL: not edited) */
void dr_panel_body(const CuiPanelOps *ops, void *u);
const char *const *dr_panel_tabs(int *n);
void dr_panel_sync(void);                         /* the panel's values -> the drafting globals (a change recomputes) */
void dr_undo(int idx, int undo);
void dr_write(FILE *f);                           /* the project file's DIM lines of the part records' replacements (ours) */
void dr_write_ent(FILE *f, int e);                 /* the DIM line of dimension entity E made here (doc_write's entity loop) */
int dr_read_line(const char *ln);                 /* 1 = a DIM line */
/* ---- Drafting > Note (cui_draft_note.c; formats/drafting/notes.md 5): run through the dr_* entry points (geo_cmd G_NOTE) */
int dn_cmd(int c);
int dn_find_ft(const char *ft);
int dn_begin(void);
void dn_end(void);
int dn_move(const double world[3], int ctrl);
int dn_click(float mx, float my, const double w[3], int ctrl);
int dn_need(void);
int dn_esc(void);
int dn_button(int code);
void dn_panel_body(const CuiPanelOps *ops, void *u);
int dn_script(const char *st, const char *arg);
void dn_write_ent(FILE *f, int e);                /* the project file's NOTE line of note entity E made here (ours) */
int dn_read_line(const char *ln);                 /* 1 = a NOTE line */
int dn_dlg_radio_index(unsigned id);              /* the radio index 0..7 of a Create radio, -1 */
int dn_dlg_ported(unsigned id);                   /* the control works here (else greyed: NOT PORTED) */
int dn_dlg_enabled(unsigned id, int radio, int text_empty);   /* CNoteDlg's enable rule while creating */
extern char dn_last_text[10000]; extern int dn_last_radio, stay_in_create_note;
/* ---- Drafting > Leader / Witness Line (cui_draft_note.c; formats/drafting/notes.md 11): FUN_18003caa0 / FUN_1800408f0 through the dr_* entry
   points (geo_cmd G_LDR / G_WIT; no function panel) */
int dl_cmd(int c);
int dl_find_ft(const char *ft);
int dl_begin(int c);
void dl_end(void);
void dl_prompt(void);
int dl_click(float mx, float my, const double w[3], int ctrl);
int dl_need(void);
int dl_esc(void);
void dl_write_ent(FILE *f, int e);                /* the project file's NOTEW line of a leader / witness made here (ours) */
int dl_read_line(const char *ln);                 /* 1 = a NOTEW line */
extern int cui_script_note_ok, cui_script_note_radio; extern char cui_script_note_text[4096];   /* tests: the scripted dialog answer */
void dr_dump(void);
int dr_script(const char *st, const char *arg);   /* dimdrag / dimdump / dimfile / dimpanel (tests) */
int xf_cmd(int c);                               /* c is a Transform command (G_XTRANS .. G_XSCALE, G_XDYN among them) */
int xf_on(void);
int xf_begin(int c);                             /* geo_start of a Transform command: select_ents (or the preselection) */
void xf_abort(void);                             /* the command left without OK: as Cancel */
int xf_selecting(void);                          /* select_ents runs: Enter (xf_enter) ends it */
void xf_enter(void);
int xf_enter_ok(void);                           /* Enter goes to xf_enter: select_ents, or Remove Item's copy pick (mccoreres 1534) */
void xf_escape(void);                            /* Esc in a Transform dialog: OK while dlg +0x5090 is set, else Cancel (cui_xform.c) */
int xf_need(void);                               /* a pick a dialog button asked for ('p' / 'e'), Stretch's window corners */
void xf_take(int e, V3 w);
const char *xf_prompt(void);
int xf_button(int code);                         /* panel codes 0 OK, 1 Apply, 2 Cancel, >= 10 the dialog's buttons */
void xf_poll(void);                              /* a panel value changed: the dialog's edit rules, then the preview (0x66) */
/* Translate's step arrows (ours, user decision XF-1): drawn while its dialog is up; a click adds +-Step to that Delta (cui_xform.c) */
extern double xt_step;
void xf_step_overlay(float **pv, int *pn, int *pcap);
int xf_step_hit(float mx, float my);             /* window coordinates: 0..5 = +X -X +Y -Y +Z -Z, -1 none */
int xf_step_click(int k);
int xf_apply_enabled(void);
int xf_panel_enabled(void);
void xf_panel_body(const CuiPanelOps *ops, void *u);
/* ---- Transform > Dynamic (DynamicXform, formats/wireframe.md "Dynamic - port spec"): the round / data side in cui_xform.c, the
   gnomon widget in cui_xdyn.c. Front ends: route the view's left press / moves / release here first while xdyn_on() */
int xdyn_on(void);                               /* the gnomon is up (placement / idle / a drag) */
int xdyn_press(float mx, float my, int dbl);     /* a left press: 1 = taken (a handle drag, the placement, a Multiple drop) */
int xdyn_move(float mx, float my);               /* hover / drag: 1 = redraw */
int xdyn_release(float mx, float my);            /* 1 = taken (no click follows) */
int xdyn_rclick(void);                           /* a right click: Esc (get_event 1) - 1 = taken */
int xdyn_ctrl(void);                             /* Ctrl down (key event 8 / 0x11, FUN_1800eb0a0): gnomon <-> geometry - 1 = taken */
int xdyn_enter(void);                            /* Enter: panel code 1 (FUN_1800e58f0) - 1 = taken */
extern int xdy_ctrl_held;                        /* the UI: Ctrl is down at a panel Apply (GetAsyncKeyState(0x11), Ctrl+Apply) */
typedef struct { double m[9], t[3]; } GnMat;     /* a gnomon frame: p' = m p + t, columns = its axes (cui_xform.c XM layout) */
typedef struct { float x, y, px; unsigned char rgba[4]; int bold, box; char s[64]; } GnText;   /* a label / the read-out (window coords) */
extern GnMat gn_C; extern int gn_on, gn_hover, gn_drag, gn_snapped3d;
extern int gn_size, gn_ang_on, gn_ruler_on, gn_ruler_size, gn_selmask; extern double gn_ang_inc;
int gn_pick(float mx, float my);                 /* GrGnomon::Select: the SelItem under the cursor, 0 none */
void gn_set_hover(int id);
int gn_edit_mode(int id);                        /* the default edit map (ResetEditMap) */
int gn_edit_kind(int mode);                      /* 1 origin, 2 translate, 3 axis (align / face), 4 rotate */
void gn_begin(int id, float mx, float my);       /* a drag of item id starts (E := C) */
int gn_move(float mx, float my);
void gn_apply(void);                             /* ApplyDrag: C := the drag frame */
void gn_cancel(void);
void gn_set_value(int id, const double *v, int nv);   /* tests: a drag of id to a value (distance / angle / origin x y z / align line e [x y z]) */
GnMat gn_frame(void);                            /* the drag frame while dragging, else C */
void gn_show(int on); void gn_reset(void);
double gn_scale(void);                           /* mesh -> model units */
double gn_value(int *kind);
void gn_upload(void);                            /* the gnomon's triangles / lines to the scene (scene_set_gnomon) */
int gn_texts(GnText *t, int max);                /* the X / Y / Z labels and the drag read-out */
/* ---- Transform > Roll (cui_xroll.c; do_xform_roll, formats/wireframe.md "Roll - port spec"): a wireframe chain command (G_XROLL) */
typedef struct { int mode, roll, axisx, cw; double dia, btol, ang; int twopt; double p1[3], p2[3]; int type, useattr, level, color; } XRoll;
extern XRoll xrl;
extern int xrl_pick, xrl_pts_ok;                 /* Roll's 829 "Select two points" pick (1 / 2 = the point asked), dlg +0x10500 (both picked once) */
void xroll_reset(void);                           /* the per-run reset (MC l.642-653) */
int xroll_run(const Chain *ch, int nch, int main_lv, int main_co, char *msg, size_t msgn);   /* the results (inside mod_begin / mod_end) */
void xroll_panel(const CuiPanelOps *ops, void *u);
void xf_ov(float **pv, int *pn, int *pcap);      /* the group / result colours (config 5010 / 5031 while 5044 is on) */
int xf_ent_mark(int e);                          /* 2 group, 8 result */
/* the views (cui_xform.c): rows of view V (the reserved 1..8, the part's own), n_views, views_parallel (mastercam.dll 0x1803418c0) */
int mc_view_rows(int v, double R[9]); int mc_view_count(void); int mc_views_parallel(int a, int b, int *anti);
extern int pick_req_bits;                       /* get_event's sel-bit argument: picks / windows take only entities with these marks (cui_sel.c) */
extern int gs_containment; int get_window_select_mode(void);   /* GetWindowSelectMode (cui_sel.c) */
void xf_mark_ent(int e, int bit);                /* set the group (2) / result (8) mark, the other one off */
extern int cfg_group_color, cfg_result_color;    /* config 5010 / 5031 (cui_xform.c) */
void xf_clear_colors(void);                      /* ClearColors (mastercam.dll): the marks and the selection off */
void xf_reset_doc(void);                         /* a new / opened part: no marks */
void xf_config_item(int key, const char *q);
void xf_dump(void);
int xf_script(const char *st, const char *arg);
int xf_scale_all(double s, int *skipped);        /* fmu_scale_db: every point / line / arc scaled about the origin (units change); returns the count */
/* units (formats/units.md): the System Configuration's current configuration mcamx.config (English) / mcamxm.config (Metric) */
int cui_units_change(int metric);                 /* the Configuration's OK with the other units: asks to scale a part with entities, then cui_units_set */
int cui_units_set(int metric, int scale);         /* 1 = changed; scale: answer to "Scale current part to Metric / English?" */
const char *cui_units_config(int metric);        /* "mcamxm.config (Metric)" / "mcamx.config (English)" (the Current: combo's text) */
int cui_startup_units_load(int test_run);         /* the start-up units (Startup-Units, <config dir>/startup.conf): 1 metric, 0 inch; test runs: metric (formats/units.md 10) */
void cui_startup_units_store(int metric);         /* the System Configuration's OK: setMastercamDefaultUnits */
int cui_startup_units(void);                       /* the stored start-up units */
void cui_regvar(double *v, double metric, double inch);   /* RegisterVariable: a session value converted on a units change */
void geo_units_convert(int metric);
int cui_sys_metric(void);                         /* IsMetric(): the part's units, the system units with no part */
void cui_units_startup(void);                     /* the session values in the start-up units */
void cui_units_after_open(int was);               /* open_part: the part's units differ from the ones before: SetUnits' conversions + the configuration read */                /* the wireframe / surface panels' RegisterVariable'd values (cui_geo.c) */
const char *cui_panel_num(double v, char *buf, size_t n);   /* a function panel field's text: "%.*f" at config 29003 (EvaluatorBox F<n>) */
void units_dump(void);
void ex_units(void);                              /* the Extrude session values converted to the system units (RegisterVariable, cui_extrude.c) */                            /* tests: the units state (MCAMUI_UNITSDUMP / unitsdump step) */
void bb_ov(float **pv, int *pn, int *pcap);      /* the preview (ours: the Lines and arcs outline instead of the live solid) */
void bb_dump(void);
/* push pull (cui_bbox.c): the face pick through geo_click, the arrow drag from the views' mouse handlers (as ex_drag_*) */
int bb_face_pickable(void);
int bb_click(float mx, float my);
int bb_arrow_hit(float mx, float my);              /* 1 = the press is on the push-pull arrow (then bb_drag_start) */
int bb_dragging(void);
void bb_drag_start(void);
void bb_drag_move(float mx, float my);
void bb_drag_value(double value);
void bb_drag_end(int cancel);                      /* 0 = the release (commit), 1 = Esc (code 6) */
int bb_script(const char *st, const char *arg);
/* view glue */
int geo_ov_picked(int e);                        /* build_overlay: the command's picked entities */
void geo_ov_extra(float **pv, int *pn, int *pcap);   /* the drawing preview, rubber band, snap marker */
int geo_click(float mx, float my, const double w[3], int ctrl);   /* 1 = the click was the command's pick */
void geo_cursor_update(const double raw[3], int ctrl, int mouse_snapped);
int geo_tmid_key(void);                          /* the N key (Temporary Midpoints capture) */
void set_main_from_entity(void);                 /* mini toolbar Set From Entity */
int cui_geo_script(const char *st, const char *arg);   /* the MCAMUI_SCRIPT geo steps; 1 = handled */

/* ------------------------------------------------------------------------------------------------ chaining (cui_chain.c) */
extern int cam_mode;                             /* CAM_* while selecting chains / points (toolpath chaining), 0 otherwise */
extern Chain cchains[256]; extern int ncchains;  /* the chains picked so far */
extern Hole choles[2048]; extern int ncholes;    /* the drill points picked so far */
extern int show_params;                          /* the op dialog is up (phase 6) */
extern int cam_variant;                          /* contour type from the gallery: 1 chamfer, 2 engrave */
extern int ex_mode, ex_phase;                    /* the Extrude command / its panel (phase 5) */
extern int chain_single, chain_win_new, partial_e1; extern double partial_px, partial_py;
extern int win_sel_mode, cfg_chain_zigzag, cfg_chain_dir, cfg_chain_open, cfg_chain_closed, cfg_win_prompt, cfg_chain_infinite;
extern int win_pending; extern char *win_sel;
extern int cfg_chain_cursor, show_chain_opts; extern int cfg_chain_mode;
#define cfg_sys_tol (mc_systol.tol)               /* 1000 System tolerance (tol: McSysTol) */
extern int dyn_state, dyn_end, chain_wait, partial_waiting;
extern Chain last_chains[256]; extern int nlast_chains, last_used;
extern int chain_dlg_exp, chain_last_mode, cfg_chain_last_mode, cfg_chain_plane_def, cfg_chain_wait_def, win_group_n;
extern int cfg_ent_mask, cfg_break_thread, cfg_surf_single, cfg_dyn_break, cfg_sect_on, cfg_sync_mode, cfg_rev_inner, cfg_sort_mode;
extern double cfg_sect_ang;
extern char chain_prompt[160];
extern int poly_n; extern float poly_x[256], poly_y[256];   /* Polygon / Vector sketch (window coordinates) */
extern int last_clicks;                          /* the click count of the last left click (2 = double-click ends a polygon) */
void cam_clear_selection(void);
void chain_prompt_upd(void);
void chain_dlg_init(void);
void chain_dlg_done(void);
int gallery_pick(const char *name);              /* a toolpath gallery item starts its chaining (0 = not generated here) */
void chain_begin_extrude(void);                  /* the Extrude command's chaining (mcamui ex_chaining's chain part) */
void chain_begin_geo(const char *prompt);        /* a wireframe chain command's chain_it (geo_chaining) */
int chain_pick_at(int e, double wx, double wy);  /* run_chain_dlg's pick on entity e at world (wx, wy) in the current mode */
int cui_spline_chaining(void);                     /* chaining for an Engrave op: spline curves (E_SPLINE) pickable / chainable */
void chain_reverse(Chain *c);                    /* reverse_chain */
int chain_dlg_shown(void);                       /* the Chaining / Drill Point Selection dialog is up */
/* S4: a new 3D surface op is made as mccore / mcmsurf msurf_assoc makes it (cui_chain.c; formats/surface_selection.md 1.2-1.6):
   [Boss/Cavity dialog 100] -> drive / check selection (FUN_18001bcf0, configuration 17019) -> containment chaining (17018) ->
   [Toolpath/surface selection dialog: stage S5] -> the op dialog -> the picks that follow it (start / radial point, plunge corners,
   blend / project chains) -> generation, or message 241, or the 427 "keep this operation?" question */
extern int cfg_ms_all_geom, cfg_ms_toolcont, cfg_ms_mach_stl, cfg_ms_show_dlg;   /* config 17019 / 17018 / 17017 / 17023 */
enum { MS_OFF, MS_SEL, MS_CONT, MS_DLG, MS_POST, MS_POSTCH, MS_GEN };
extern int ms_phase;                             /* MS_*: where the flow of the new op is (MS_OFF = none) */
extern int drv_pick;                             /* the select_ents prompt runs: 1 drive (406), 2 check (407) */
extern int ms_sld_body, ms_sld_faces;            /* the Selection Bar's Select body / Select face buttons (OnSolidsSelectBody / Face: the
                                                    solid pick mask's bits 1 / 4); at the flow's start Body on, Face off (N13-8) */
int ms_selbar_enabled(void);                     /* the buttons are enabled (the drive / check prompt runs) */
int ms_sld_pick_mask(void);                      /* the solid pick mask of the drive / check prompt (1 bodies, 4 faces; 0 = none) */
int ms_face_picked(int si, int f);               /* part solid si's face f is in the solid selection (drawn Selected) */
int sld_sel_is(int si); void sld_sel_toggle(int si); void sld_sel_clear(void); int sld_sel_count(void);   /* part solids' selection bit 4 (cui_chain.c); clear / count: the solids made here too */
int sld_bsel_is(int b); void sld_bsel_toggle(int b);
int ms_body_face_picked(int b, int f); void drv_toggle_body(int b); void drv_toggle_body_face(int b, int f);   /* SS-4 (cui_chain.c) */   /* the selection bit 4 of body b of the solids made here (sbodies; cui_chain.c) */
int pick_entity_gs(float mx, float my, int *solid);   /* the general selection's pick: an entity, else (-1) the part solid in *solid (cui_sel.c) */
void ms_selbar_toggle(int face);                 /* a click on Select body (0) / Select face (1) */
int ms_gen_take(CamOp *job);                     /* N13-9: the flow's generation waits for the front end (cui_hooks.gen_queued): 1 = JOB
                                                    taken - compute it (gen_run) and end it with gen_end */
int ms_gen_waiting(void);
extern int plg_pick; int plg_picking(void); void plg_click(double x, double y, double z);   /* the point picks after the op dialog */
int ms_live(void);                               /* the flow of a new 3D op runs (cam_mode is its op) */
void drv_toggle(int solid_index);                /* a body pick on part solid I (the solid selection; script drvsolid) */
void drv_toggle_face(int solid_index, int face); /* a face pick (script drvface) */
void drv_toggle_surf(int surf_index);            /* a surface's sel bit 4 (the general selection; script drvsurf) */
void drv_click(float mx, float my);              /* a click in the drive / check prompt: a surface, else a solid body / face (ours: N13-3) */
void drv_click_mod(float mx, float my, int shift);   /* the same with Shift held: Shift + a face = its tangent faces (sld_array_pick -> sld_add_tangent_face_sel) */
int drv_done(void);                              /* End Selection (Enter) in the drive / check prompt; 1 = handled */
int ms_dialog_ok(void);                          /* the op dialog's OK of the new op: 1 = taken by the flow (cui_ops.c pp_ok_quick) */
int ms_dialog_cancel(void);                      /* its Cancel: 1 = taken (the 427 question) */
int ms_chain_ok(void);                           /* the Chaining dialog's OK in the flow (containment / blend / curves): 1 = taken */
extern int hst_chsel;                            /* the 2D HST Chain geometry's Select chaining runs: role + 1 (cui_chain.c) */
void hst_chsel_begin(int role);
/* the 2D HST Chain Options dialog 25671 of a new Dynamic Mill / Area Mill / Dynamic Contour op (cui_hstchopt.c) */
extern int hco_open;                             /* the dialog is up (FUN_1802d0b50) */
int hco_idle(void);                              /* up and no chaining of its Select buttons running: no graphics picks, no Chaining dialog */
int hco_newop(void);                             /* opened for a new op ("Don't show this dialog again this session" shown) */
int hco_new_op(int type);                        /* gallery_pick: 1 = the new op's start taken (the dialog, or the op dialog at once) */
int hco_dont_get(void); void hco_dont_set(int on);
int hco_out_get(void); void hco_out_set(int on);
int hco_ext_get(void);
void hco_ext_set(int v); /* the dialog's Machining region strategy radio (panel +0xc2c0) */
void hco_ok(void); void hco_cancel(void);
int hco_geom_open(int op_index);                 /* the Toolpaths Manager's Geometry row of a 2D HST op: hmm2d_geom_dialog (1 = opened) */
/* the Chain Manager (cui_chainmgr.c, mccore chain_edit / CChainMgr, formats/chain_manager.md) */
extern int cm_open;                               /* the dialog is up */
void cm_part_closing(void);                        /* the part is closed / replaced: the dialog goes as a Cancel of the edit (ours) */
void chain_part_closing(void);                     /* the part is closed / replaced: a new op's toolpath chaining ends as nothing (cui_chain.c, ours) */
int cm_idle(void);                                /* up, no chaining (Add chain / Rechain all) and no Select from graphics running */
int cm_geom_open(int op_index);                   /* the Geometry row of a contour / pocket / face / slot / Peel op: chain_edit(0xff) (1 = opened) */
int cm_role_open(int role);                       /* chain_edit(this, role) from the op dialog / the 2D HST Chain Options dialog */
int cm_role_get(void);
typedef struct { char text[48]; int chain, number, image, sel, arrow; } CmRow;   /* a tree row: chain = pending.chains index (-1 the insert arrow) */
int cm_rows(CmRow *out, int cap);
void cm_click(int row, int mods);                 /* MODS 1 Ctrl, 2 Shift */
void cm_drop(int target_row, int after);          /* the selected rows dragged before / after a row */
void cm_cmd(int id);                              /* a menu id (10-27), a button (25384 / 25229 / 25226 / 25227 / 25228), 1 OK, 2 Esc */
int cm_menu_live(int id, char *tip, size_t tn);
extern const int CM_MENU[]; extern const int CM_NMENU;   /* the context menu's ids in order, 0 = a separator */
const char *cm_menu_text(int id);
void cm_rename(int row, const char *text);
int cm_first_sel(void);                           /* Rename's row (-1 none) */
int cm_arrow_row(void);
int cm_picking(void);                             /* Select from graphics runs: a pick goes to cm_pick_ent */
void cm_pick_ent(int e);                          /* -1 ends it */
int cm_take_chains(Chain *nw, int n);             /* the Chaining flow's OK while Add chain / Rechain all runs (cui_chain.c) */
extern int cm_add_pos;
int cm_ov_color(int e, float rgb[3]);             /* the GrTemp draw func: an entity of the role's chains in tp_linear (1) / select colour (2) */
int cm_arrow_chains(const Chain **out, int cap);
int cm_sp_on(void);                               /* the Start point mover CChainStPt (1072) is up (move_chain_start) */
int cm_sp_dyn_on(void);                           /* its Move dynamic runs: mouse events go to cm_sp_dyn_move / _click, Esc cm_sp_dyn_esc */
int cm_sp_closed(void);                           /* the chain is closed: Move end backward / forward disabled (FUN_180214ba0) */
void cm_sp_cmd(int id);                           /* 795 / 799 / 803 / 807 / 809, 1 OK, 2 Esc / close */
int cm_sp_dyn_move(float mx, float my);
void cm_sp_dyn_click(float mx, float my);
void cm_sp_dyn_esc(void);
int cui_cm_script(const char *st, const char *arg);
/* 2D HST chain preview colours (cui_hstprvw.c, mcmillres 25672) */
extern unsigned char chn_prvw_material_color, chn_prvw_motion_color, chn_prvw_contain_color, chn_prvw_xhatch_color;   /* config 5057..5060 */
extern int hcd_open, hpv_shown, hcd_pop, hcd_pop_sel;
void hcd_pop_color(int c); void hcd_pop_more(void); void hcd_pop_cancel(void);
void hcd_begin(void); void hcd_pick(int id); void hcd_ok(void); void hcd_cancel(void); void hcd_dump(void);
int hcd_value(int id); const char *hcd_label(int id);
void hpv_colors_changed(void); void hpv_toggle(int from_out, int ext); void hpv_clear(void); void hpv_dump(void);
int cui_hcd_script(const char *st, const char *arg);
void pf_change_side(void);                        /* op +0x56a toggled as the op dialog would (cui_opdlg.c) */
int pp_geom_commit(int chains_changed);          /* hmm2d_geom_dialog's end: the op dirty when changed (cui_ops.c) */
void hco_forget(void);                           /* open_params from elsewhere: the dialog is gone */
void hco_dump(void);
int cui_hco_script(const char *st, const char *arg);   /* hco:ID[=V], hcodump, hcoshow:0|1 */
void pp_seed_heights(void);                      /* cui_ops.c: the new op's heights at its chain Z (pp_seed_params' part) */
int ms_gen_end(int ok, int cancelled);           /* cui_ops.c gen_end: 1 = the flow took the result */
void ms_keep_op(int applied, const CamParams *seed, int seed_tool);   /* the new op kept without a toolpath (cui_ops.c) */
void ms_drop_op(void);                           /* the new op deleted (cui_ops.c) */
void ms_dump(void);                              /* tests: the flow's state, its lists, the references (step srfsel) */
int pick_entity_surf(float mx, float my);        /* pick_entity restricted to surfaces (cui_sel.c) */
double pf_field_get(int off, int t);             /* the op dialog's record field (cui_opdlg.c; t 1 f64, 2 u8, 3 s16, 4 s32) */
void pf_field_set(int off, int t, double v);
void chain_cancel(void);                         /* Esc / the dialog's close box (toolpath chaining) */
void chain_keep_last(void);                      /* the chains kept for Last (at the op dialog) */
void chain_last_file_delete(void);               /* delete_last_chain_file (mccore 0x1801e1c00): init_db empties Last (scene.c new_file / load_file) */
void polygon_end(void);
void vector_end(void);
void window_chains(double sx, double sy);
int chain_window_drag(void);                     /* a left press in the view drags the selection window */
void chain_window_done(float x0, float y0, float x1, float y1);   /* its release (window coordinates) */
int chain_sketching(void);                       /* a polygon / vector is being sketched (Enter ends it) */
void chain_sketch_end(void);
int chain_press_pick(void);                      /* chaining picks take the press point */
int chain_click_pre(float mx, float my);         /* handle_click: Area / Polygon / Vector / window start / Point (1 = taken) */
int chain_has_view_arc(const Chain *c); int chain_polyline3(const Chain *c, double tol, double **out);   /* view-arc chains (ours) */
int chain_is_3d(const Chain *c);   /* a chain holding a curve outside the XY planes (CS-7): drawn / dumped in 3D */
int cui_all_chaining(void);        /* chaining for an operation: Mastercam's whole chain entity mask (CS-7) */
int chain_click_ent(int e, float mx, float my);  /* handle_click: drill points / chain picks on entity e (0 = not chaining) */
int ov_chained(int e);
/* Chain Feature (cui_chainfeat.c; mccore ChainFeature / ChainFeatureOptions, decomp/mccore_chain_feat_opts.c). The options in the order of
   ChainFeatureOptions' fields +8..+0x40 (config 6800-6814 in this order, except mirror / perim_cmp = 6813 / 6814) */
typedef struct {
    int mode;      /* +0x08 6800 radio 9430 / 9431: 0 Identical, 1 Shape Match */
    int perim;     /* +0x0c 6801 Shape Perimeter filter (9437) */
    int scaled;    /* +0x10 6802 Scaled Shapes (10115) */
    int attr;      /* +0x14 6803 Attribute Matching (9432) */
    int col_on, lev_on, view_on, sty_on, wid_on;   /* +0x18 .. +0x28 6804-6808 Color 9445 / Level 9433 / View 9434 / Style 9435 / Width 10102 */
    int col, lev, sty, wid;                         /* +0x2c .. +0x38 6809-6812 the values (colour, level, line style 1.., width 1..) */
    int mirror;    /* +0x3c 6813 Recognize mirrored shapes (10203) */
    int perim_cmp; /* +0x40 6814 combo 10110: 0 All, 1 ">=", 2 "<=" */
} ChainFeatOpts;
extern ChainFeatOpts cf_cfg, cf_opts;
enum { CFE_ATTRS, CFE_COL, CFE_LEV, CFE_STY, CFE_WID, CFE_SHAPE, CFE_PERIM_CMB, CFE_N };   /* cf_dlg_enable's groups: the five attribute check
   boxes (9445 9433 9435 10102 9434); colour 10093 1281 10111; level 10104 9443 10112; style 8990 10113; width 10103 10114; 9437 + 10115; combo 10110 */
extern int show_chain_feat;                       /* Chain Feature Options (dialog 9436) open */
void cf_config_item(int key, const char *val);
void cf_opts_dialog_open(ChainFeatOpts *o);       /* FUN_1801ec710: the dialog's starting options */
void cf_opts_dialog_ok(const ChainFeatOpts *o);   /* OK / Apply (FUN_1801f6e00 -> FUN_1801f6ae0) */
void cf_dlg_enable(ChainFeatOpts *o, int en[16]); /* FUN_1801f79c0: the clears and the enabled controls (cui_chainfeat.c CFE_*) */
int cf_opts_save(const char *path, const ChainFeatOpts *o);   /* Save (10109): ChainFeatureOptions::Serialize store, version 6 */
int cf_opts_load(const char *path, ChainFeatOpts *o);         /* Load (10108): Serialize load, versions 0-6 */
int cf_search(const Chain *ref, int (*make_chain)(int e, double t, Chain *out));
/* the "Select entity to use attributes of" pick of dialog 9436 (FUN_1801f7530): what = 0 all (Same as...), 1 colour, 2 level, 3 style,
   4 width; the graphics click calls cf_pick_ent */
extern int cf_picking;
void cf_pick_start(int what, void (*done)(int ok, const ChainFeatOpts *picked));
void cf_pick_ent(int e);
void cf_pick_cancel(void);
void chain_ov_holes(float **pv, int *pn, int *pcap);   /* the picked drill points' crosses */
typedef struct { float x0, y0, x1, y1, w; float t[6]; float rgb[3]; } ChainArrow;
int chain_arrows(ChainArrow *out, int cap);      /* the chains' start / end arrows in window coordinates */
/* the dialog templates: id, x, y, w, h (dialog units), bmp (> 0 mccoreres bitmap, 0 text, -1 radio, -2 combo, -3 group,
   -4 check), text (caption / tooltip) */
typedef struct { int id, x, y, w, h, bmp; const char *text; } ChCtl;
extern const ChCtl CH_1058[], CH_6464[]; extern const int CH_1058_N, CH_6464_N;
extern const char *const CH_WIN_MODES[5];
const ChCtl *chain_dlg_template(int *n, int *h);
void chain_act(int id);                          /* a Chaining dialog control */
void chain_unselect_all(void);
int chain_ctl_live(int id);                      /* enabled (FUN_1801f00d0) */
int chain_ctl_on(int id);                        /* pressed */
int chain_radio_on(int id);                      /* a radio of the dialog (1482 / 1499, Solids mode 3041 / 1499) is the checked one */
int chain_dlg_icon(void);                        /* the dialog shows UIVertDialog's expand icon (not in Solids mode) */
int chain_escape(void);                          /* Esc during chaining: 1 = taken by the solid selection (else chain_cancel) */
/* solid chaining (cui_sldchain.c, formats/chaining.md "Solid chaining"): the Solids mode of the Chaining dialog
   (template 6518) and the Pick Reference Face dialog (mcgeomsldres 134) */
extern int sld_mode, sld_last_mode, sld_use_face, cfg_sld_edge_color, cfg_sld_face_color;
extern const ChCtl CH_6518[], SREF_134[]; extern const int CH_6518_N, SREF_134_N;
int sld_allowed(void);
void sld_enter(void); void sld_leave(void); void sld_commit(void); void sld_reset(void); void sld_cancel(void); void sld_clear(void);
int sld_act(int id); int sld_ctl_live(int id); int sld_ctl_on(int id); void sld_dlg_refresh(void);
int sld_pick_part_solid(float mx, float my);     /* From Solid: the part solid under the cursor (cui_sldchain.c) */
int sld_pick_part_face(float mx, float my, int *solid, int *face, double hp[3]);   /* the part solid and face under the cursor (Line Normal) */
int sld_pick_part_face_front(float mx, float my, int si_only, int *solid, int *face, double hp[3]);   /* the same, From back off (cui_sldchain.c) */
int sld_pick_gs_face_front(float mx, float my, int kind_only, int si_only, int *kind, int *solid, int *face, double hp[3]);   /* a part solid (kind 0) or a solid made here (1) (cui_sldchain.c) */
int sld_face_picked(int si, int f);              /* a Face item of the solid chaining on part solid si (drawn Selected) */
int sld_part_face_pt(int si, int f, float c[3]);   /* tests: the centre of face F's largest triangle (cui_sldchain.c) */
int sld_part_nface(int si);
int sld_body_nface(int b);
int sld_body_face_pt(int b, int f, float c[3]);  /* tests: face F's largest triangle's centre of body b of the solids made here */                       /* the faces of body b of the solids made here (topology order; cui_sldchain.c) */                      /* the faces of part solid SI in this program's face list (cui_sldchain.c topo; XT FACE order) */
int sld_click(float mx, float my);               /* window coordinates; 1 = taken */
int sld_hover_update(float mx, float my);        /* 1 = the highlight changed */
int sld_hover_face(int *kind, int *solid, int *face); /* the face under the cursor in the solid chaining (its GAF AutoHighlighted flag) */
int sld_body_face_picked(int b, int f);            /* a Face item of the solid chaining on solid b made here (drawn Selected) */
int sld_ref_pending(void); void sld_ref_other(void); void sld_ref_ok(void);
int sld_escape(void); int sld_nitems(void); void sld_prompt(void); void sld_dump(void);
void sld_overlay(float **pv, int *pn, int *pcap);
int sld_chain_arrows(int ci);
int sld_script(const char *st, const char *arg);
/* cui_snap.c helpers for it */
int sld_edge_pick(float sx0, float sy0, int body, int back, int *bo, int *eo, double *depth, double *cp, int max);
int ac_solid_sets(void); int ac_set_blanked(int b); const Body *ac_solid_body(int b); int ac_solid_nbodies(void); extern int ac_solids_gen;
int sld_pos_visible(double x, double y, double z);
/* Chaining Options (dialog 405) */
typedef struct { int ent, col, lev, closed, open, sect, ign, spt, brk, surf, dbrk, ccw, cur, zig, sort, inf, rinv, sync; double tol, ptol, ang;
                 CamSelMask mask;   /* CChainOptions +0x4138: chain_sel_mask's copy, edited by the Entity / Color / Level mask dialogs */ } ChainOpts;
void chain_opts_init(ChainOpts *o);
void chain_opts_exclusive(ChainOpts *o, int which);   /* 0 Start chain at point / 1 Break closest entity switched on */
void chain_opts_ok(ChainOpts *o);
int chain_mask_picking(void);                    /* a Chaining dialog pick: the chaining masks apply (cam2d.c cam_chain_mask_pick_ok) */
/* the Chaining Options' mask dialogs (cui_chainmask.c): Entity Mask (mccoreres 6466, CEntMaskDlg), Color Mask (1066, CSelMaskColorDlg),
   Level Mask (6459, CSelMaskLevelDlg); their lists are CBitmapListBoxes (CEntityListBox / CColorListBox / CLevelListBox) */
enum { CMASK_ENT = 0, CMASK_COL = 1, CMASK_LEV = 2 };
typedef struct {
    int kind, n, cap;
    int *val;                    /* entity: its string id (mccoreres 4116 ..); colour: the colour number; level: the level number */
    unsigned char *chk, *en;     /* CBitmapListBox +0xd8 (checked) / +0x100 (drawn as present) */
    CamSelMask m;                /* the dialog's mask (CEntMaskDlg +0x16c8, CSelMaskColorDlg +0x16f0, CSelMaskLevelDlg +0x26b0) */
} ChainMaskDlg;
void cmask_open(ChainMaskDlg *d, int kind, const ChainOpts *o);   /* the button's handler up to DoModal + OnInitDialog */
void cmask_free(ChainMaskDlg *d);
void cmask_click(ChainMaskDlg *d, int i, int ctrl, int shift);   /* LBN_SELCHANGE FUN_180659600 */
void cmask_all(ChainMaskDlg *d, int on);                         /* Select All / Clear All (FUN_180659a60) */
void cmask_same(ChainMaskDlg *d, int e);                         /* Color / Level "Same as ..." with the picked entity e */
void cmask_invert(ChainMaskDlg *d);                              /* Level Mask 742 (FUN_18065bb60) */
void cmask_ok(ChainMaskDlg *d, ChainOpts *o);                    /* OK: the list into the dialog's mask, then into the options' */
void cmask_text(const ChainMaskDlg *d, int i, char *buf, int n); /* an item's text */
extern ChainMaskDlg *cmask_dlg;                                  /* the open one (scripts); NULL none */
extern int cmask_pick_nomask;                                    /* the Color Mask's Same as ... pick: in_chaining cleared (FUN_18064dfb0) */
extern const char *const CHO_SORT[5]; extern const char *const CHO_SYNC[7];
/* Drill Point Selection (dialog 2300) */
extern int drill_dlg_exp; void drill_dlg_toggle(void); void drill_last(void);
int dpm_source(int i, CamOp *out, char *err, size_t errn); void dpm_op_free(CamOp *o);   /* cui_drillpm.c: an op's points (made / changed here first) */   /* collapsed 277 / expanded 2300 (CDrillPtSelection +0xc650) */
void drill_unselect(void);
void drill_unselect_all(void);
void drill_ok(void);
void drill_sort_start(Hole *h, int *n, int *seq, int method, const CamParams *tpl, void (*done)(int));   /* depth filter + sort, asking for the start point when the method needs it */
extern int drill_start_phase; int drill_start_click(float mx, float my); int drill_start_escape(void);
void drill_overlay(float **v, int *n, int *cap);
extern int drill_mask_phase; extern double drill_mask_dia, drill_mask_tol;   /* Mask on Arc (cui_chain.c) */
void drill_mask_begin(void); int drill_mask_end(void); int drill_mask_click(int e);
extern int drill_auto_phase; void drill_auto_begin(void); int drill_auto_click(int e); void drill_auto_cancel(void);   /* Automatic (cui_chain.c, FUN_18006e0e0) */
/* Edit... / Change at point (cui_drillchg.c: CDrillChangeAtPt, mcmillres 2299) and Subprograms... (CSelOpDlg, mcmillres 320) */
typedef struct {
    int up, from_dpm, changed;          /* +0x1560: 1 from the Drill Point Manager; +0x1562 changed */
    int chk[6], tog[6];                 /* jump / clearance / retract / depth / feed / dwell: the checks, the toggles (+0xc820..: 1 = subsequent points) */
    double val[6]; int inc[3];          /* the edits; Abs / Incr labels 390 / 392 / 394 (op +0x110 / +0x130 / +0x140) */
    int clr_live;                       /* 1349 enabled (op +0x111 on, +0x2b1 off) */
    int stop, cool, canned, man, man_pos, man_code; char man_text[0x15f]; uint8_t canned_blk[0x28];
} DcpDlg;
extern DcpDlg dcp; extern int drill_edit_phase;
int dcp_enabled(int id); void dcp_click(int id); void dcp_set(int id, double v); void dcp_set_text(const char *t); void dcp_ok(int ok);
void drill_edit_begin(void); int drill_edit_escape(void); int drill_edit_click(float mx, float my); int dcp_open_dpm(void);
typedef struct { int up, n, status; int op[256]; char sel[256]; } DsubDlg;   /* status 1 Absolute, 2 Incremental */
extern DsubDlg dsub; int drill_subs_enabled(void); void drill_subs_begin(void); void dsub_toggle(int row); void dsub_ok(int ok);
extern int dsub_pending_on; void dsub_apply(CamParams *p); int cui_drillchg_script(const char *st, const char *arg);
void drill_sync_then(void (*done)(int)); void drill_subs_close(void); void dpm_points_changed(int changed);   /* cui_chain.c / cui_drillpm.c */
extern int drill_ent_phase; void drill_ents_begin(int window); int drill_ents_click(int e); void drill_ents_end(void); void drill_ents_cancel(void); int drill_ents_selected(int e);   /* Entities / Window Points (cui_chain.c) */
/* the Drill Point Manager (dialog 2074, cui_drillpm.c; formats/drill_point_manager.md) */
extern int dpm_op, dpm_n, dpm_arrow, dpm_sel, dpm_opm, dpm_busy, dpm_menu_up, drill_sort_last; extern Hole *dpm_h;
extern int dpm_single; extern CamParams dpm_tpl; void dpm_rename(int row, const char *text);
extern int dpm_pend;                              /* the Drill Point Manager runs on the op dialog's op (the Toolpath Type page's Select / Remove) */
int dpm_open_pending(void);
enum { PPS_SEL = 1, PPS_PT = 2, PPS_DEL = 3 };     /* the Toolpath Type page's selections on the dialog's op (cui_chain.c pp_ptsel_begin) */
extern int pp_ptsel; int pp_ptsel_begin(int what); int pp_ptsel_escape(void);
extern const int DPM_MENU[];
int dpm_open(int op_index);
void dpm_close(int ok);                          /* 1 OK, 0 the close box */
int dpm_rows(void); int dpm_row_is_arrow(int r); const char *dpm_row_text(int r);
void dpm_state(char *on, int non, char *name, int nn);   /* Sort state 575 / 577 */
void dpm_arrow_up(void); void dpm_arrow_down(void); void dpm_arrow_after(void); void dpm_arrow_show(void); void dpm_select(int r);
void dpm_resort(void); void dpm_pick_begin(void);
int dpm_menu_enabled(int id); const char *dpm_menu_text(int id); void dpm_menu(int id);
int dpm_reverse(void);
int dpm_click(float mx, float my); int dpm_escape(void); int dpm_add_done(void); void dpm_sort_done(int ok);
void dpm_dump(void);
int cui_dpm_script(const char *st, const char *arg);
/* its Sorting... dialog (point_sort_dialog, formats/drill_sort.md): the session's options (DAT_1804f1810), changed by the dialog's OK; the
   dialog's state (page 0 2D 258, 1 Rotary 348, 2 Cross 393; dsd_ang 0 / 1 / 2 = 0 / 180 degrees / Angle dsd_deg) */
extern int drill_sorted_m; extern int drill_sort_method, drill_sort_axis, drill_path, drill_dup, drill_depth, show_drill_sort; extern double drill_sort_angle;
extern int dsd_page, dsd_method, dsd_path, dsd_dup, dsd_depth, dsd_ang, dsd_axis; extern double dsd_deg;
void drill_sort_page(int p);
void drill_sort_open(void);
void drill_sort_btn(int id);                     /* a method button: 1515.., 1594.., 1607.. */
void drill_sort_ok(int ok);                      /* 1 OK, 0 Cancel */
int drill_pick_snap(float mx, float my);          /* a Manual pick: the AutoCursor's point or the cursor's (cui_chain.c) */
extern int point_mode; void point_add(double x, double y, double z, int mk); int point_click(float mx, float my); void point_backup(void);   /* Point (opcode 19): cui_chain.c */
int chain_points_dlg(void);                      /* the point ops: the Drill Point Selection dialog */
int pt_sort_rec(int t); void pt_sort_to_op(CamParams *p); int pt_sort_of(const CamParams *p, const uint8_t *rec, uint32_t n);   /* a point op's sort method field (cui_chain.c; TMUI-1) */
int chain_points_ok_only(void);                  /* hole-type ops: the Chaining window's OK only */
void cui_chain_config_item(int key, const char *val);
void chain_dump(void);
int cui_chain_script(const char *st, const char *arg);

/* ------------------------------------------------------------------------------------------------ Extrude (cui_extrude.c) */
/* the command (SolidsExtrudeApp, formats/extrude.md): session globals (sec. 2.4), the running command's P and state */
void fl_start_pattern(int circ); extern double fl_pat[8]; void fl_set_pat(int i, double v);
void fl_start_draft(void); void fl_draft_select_ref(void); int fl_draft_ref_set(void); void fl_start_trim(void); extern double fl_plane[6];   /* Trim by Plane (cui_fillet.c) */
/* Trim to Surface/Sheet (sld_newTrimToSurfSheet) and Draft to Plane / Edge / Extrude (sld_newDraftFace(1..3)): formats/solid_trim_plane.md, solid_draft.md (cui_fillet.c) */
void fl_start_trim_surf(void); void fl_start_draft_mode(int mode); extern int fl_sub;
void fl_trim_select_surf(void); int fl_trim_surf_ent(void); extern int tr_parent; void fl_trim_set_surf(int ent);
extern double dr_dpl[12]; void fl_draft_select_dir(void); int fl_draft_stage(void); void fl_draft_reverse(void);
void ex_start_loft(void); void ex_start_sweep(void); void ex_btn_along_chain(void); extern Chain ex_path; extern int ex_path_phase;   /* Solids > Sweep (cui_extrude.c) */
int ex_chain_plane(const Chain *c, double n[3], double *d);   /* the plane holding a chain's lines / arcs (cui_feat.c) */
void ex_start_revolve(void); int ex_rev_axis_ok(void); void ex_btn_select_axis(void); void ex_reverse_axis(void);   /* Solids > Revolve (cui_extrude.c) */
extern int ex_axis_wait;                         /* Revolve: the axis prompt (sld 456) after the first chaining, before the panel (FUN_180151ce0) */
extern ExtrudeParams ex_sess, ex_p; extern int ex_sess_single, ex_auto_op, ex_min_dist, ex_autoprev;
extern char ex_name[64];
extern int ex_single, ex_prev, ex_cdir[256], ex_cid[256], ex_ninit, ex_thin_auto, ex_panel, ex_edit_idx, ex_tab;
extern unsigned char ex_chsel[256];
extern int ex_pick;                              /* 1 AutoCursor point, 2 target body, 3 vector (line / first point), 4 second point */
extern V3 ex_pick_p0; extern int ex_prev_req; extern unsigned long ex_prev_hash, ex_arw_hash;
extern char ex_vec_txt[64]; extern int ex_vec_bad;
extern int ex_drag, ex_drag_chain; extern double ex_drag_anchor[3], ex_drag_dir[3]; extern ExtrudeParams ex_drag_p;
extern int ex_exp[11];                            /* expanders: Operation, Chains, Distance, Trim to Faces, Draft, Thin Wall, Plane Orientation, Preview */
const char *ex_sld(int id);
void ex_log(const char *fmt, ...);
void ex_report(const ExErr *e);
void ex_err_text(const ExErr *e, char *out, size_t n);   /* the box's text in one line (the preview's warning) */
/* ---- Solids > Modify > Constant Fillet (cui_fillet.c; formats/solid_fillet.md) */
#define FL_MAXPICK 4096
#define FL_ERR_REFUSE (-1001)                    /* ours: SOL-F1, Propagate along tangencies off is not built */
#define FL_ERR_NOTPORTED (-1002)                 /* ours: a case not built on OpenCASCADE (Variable / Face to Face Fillet) or not ported (Trim / Draft): the reason in fl_np_txt */
extern char fl_np_txt[300];
typedef struct { double radius; int overflow, mitered, propagate; double d2; } FilSess;   /* d2: Chamfer's distance 2 / angle */   /* SLD_FILLET_PARAMS fields (P+0x08 / +0x10 / +0x14 / +0x15) */
typedef struct { int body, idx, rec; double pt[3]; } FlPick;                   /* a pick: body, face / edge index (-1 body), its record, bbox centre */
enum { FLV_NAME, FLV_LIST, FLV_RADIUS, FLV_D2, FLV_LIST2, FLV_LIST3, FLV_RATIO, FLV_N };   /* LIST2 / LIST3 / RATIO: Face to Face (Selection 2, Edges, Ratio) */
extern FilSess fl_sess, fl_p; extern int fl_selbtn[3], fl_mode, fl_phase, fl_edit_idx, fl_prev, fl_prev_req, fl_tab, fl_adding, fl_sel_changed;
extern char fl_name[64], fl_warn[300]; extern FlPick fl_pk[3][FL_MAXPICK]; extern int fl_npk[3]; extern unsigned char fl_lsel[3][FL_MAXPICK];
void fl_units(void);
void fl_start(void);
void fl_start_cham(int type);
void fl_start_shell(void);                       /* Solids > Modify > Shell (sld_do_shell; formats/solid_shell.md): fl_cham = FL_SHELL */
#define FL_SHELL 4
#define FL_BOOL 5                                 /* Solids > Create > Boolean (formats/solid_boolean.md): FilFeat.overflow = type 0 Add / 1 Remove / 2 Common, mitered = keep original target, propagate = keep original tool, flip = Non-associative, frec[k] = tool body k */
void fl_start_bool(void);
extern int bl_target;
void fl_set_nonassoc(int on);
int bl_optype(int ovf);                          /* the op type (opmanres 27601 + type) of a Boolean type: 13 Add, 11 Remove, 12 Common */
#define FL_TRIM 6                                 /* Solids > Modify > Trim by Plane (formats/solid_trim_plane.md): FilFeat.pl = the plane (origin, normal), mitered = Split solid, flip = keep the other side; one op per picked body */
#define FL_DRAFT 7                                /* Solids > Modify > Draft Faces (formats/solid_draft.md): FilFeat.frec[0] = the reference face, the rest the faces to draft, radius = the angle in degrees */
#define FL_PATR 8                                 /* Solids > Create > Rectangular / Circular Pattern (formats/solid_pattern.md): the picks as a Boolean's (target, then the source bodies), overflow 0 boss / 1 cut; */
#define FL_PATC 9                                 /* FilFeat.pat: rect = n1, d1, a1 (deg from +X), n2, d2, a2; circ = n, cx, cy, angle (deg), full circle */
#define FL_VAR 20                                 /* Solids > Modify > Variable Fillet (sld_do_variable_fillet; formats/solid_fillet.md 12): SldFilletOp with P+0 = 1 / 2 and the radius points */
#define FL_FXF 21                                 /* Solids > Modify > Face to Face Fillet (sld_do_face_face_fillet; formats/solid_fillet.md 13): SldFXFOp (type 0x1e) */
#define FL_BL(c) ((c) == FL_BOOL || (c) == FL_PATR || (c) == FL_PATC)
#define FL_IS_PAT(c) ((c) == FL_PATR || (c) == FL_PATC)
#define FL_IS_CHAM(c) ((c) >= 1 && (c) <= 3)                    /* Solids > Modify > Chamfer (sldChamferOneDist / TwoDist / DistAngle: 0 / 1 / 2; formats/solid_chamfer.md) */
extern int fl_cham;                              /* 0 = the Fillet command, else the Chamfer type + 1 */
extern int fl_flip;                              /* Switch All Reference Faces (ours: one toggle over every edge's side byte) */
void fl_switch_faces(void);
void fl_set_d2(double v);
void fl_edit(int fi);
void fl_click(float mx, float my, int shift);
void fl_unselect_all(void);
void fl_sel_done(void);
void fl_add_sel(int all);
int fl_list_fixed(void); int pe_solid_of(uint64_t eptr); uint64_t pe_eptr_of(int si); int pe_tool_cand(int si, int q);   /* a stored Pattern's fixed list; a stored Boolean's tool solids (cui_pedit.c) */
void fl_escape(void);
int fl_list_n(void);
void fl_list_item(int i, char *out, size_t n, int *kind, int *k);
void fl_list_select(int i, int on);
int fl_list_selected(int i);
void fl_remove_sel(void);
void fl_validate(const char **e);
void fl_preview(void);
void fl_panel_frame(void);
void fl_end(int accepted, int restart);
void fl_cancel(void);
void fl_accept(int apply);
void fl_set_radius(double r);
void fl_set_overflow(int o);
void fl_set_check(int which, int on);           /* 0 Propagate along tangencies, 1 Mitered corners, 2 Automatically preview */
void fl_ov(float **pv, int *pn, int *pcap);
/* Solids > Model Prep (cui_modelprep.c, formats/model_prep.md) */
enum { MP_PUSH = 1, MP_MOVE, MP_RMFIL, MP_RMFACE, MP_SIMPL, MP_HOLE, MP_RMHIST, MP_STITCH, MP_THICK, MP_IMPRESS };   /* MP_IMPRESS: Solids > Impression's solid pick (cui_sldimp.c) */   /* MP_STITCH: Solids > From Surfaces (sld_do_stitching; graphics clicks select as usual); MP_THICK: Solids > Modify > Thicken (sld_do_thicken; cui_pedit.c pe_thicken) */
int pe_thicken(int si, int dir, double t1, double t2, const char *name, char *why, size_t wn);   /* a SldThickenOp appended to sheet part solid SI (cui_pedit.c) */
int pe_brick_hist(int si, char *why, size_t wn);   /* a brick (Solid.brep) given its one-op history (SldBodyOp), as the save writes it (cui_pedit.c) */
extern int mp_mode;                              /* the Model Prep command running, 0 none */
void mp_start(int cmd);
void mp_click(float mx, float my, int shift);     /* a face pick in the graphics */
void mp_ok(void);                                /* Enter / OK */
void mp_cancel(void);                            /* Esc */
void mp_end(void);
void mp_ov(float **pv, int *pn, int *pcap);      /* the picked faces' highlight */
void mp_dump(void);
int cui_modelprep_script(const char *st, const char *arg);
/* Solids > Create > Impression (SldImpression, cui_sldimp.c): the chain (geo_chaining + imp_chaining), then MP_IMPRESS's pick and Enter */
extern int imp_chaining, imp_btn_body, imp_btn_face;
void imp_start(void); void imp_chains_done(void); void imp_chain_end(void); void imp_end(void); int imp_chains_n(void);
uint8_t *imp_build(const uint8_t *br, size_t brn, const int *faces, int nf, const double hit[3], size_t *rn, int *msg, char *why, size_t wn);
int cui_sldimp_script(const char *st, const char *arg);
/* Model Prep > Color (cui_mpcolor.c, formats/model_prep.md 11): Clear All (sld_clearAllColor), Change Face (sld_changeFaceColor), Clear Feature
   (sld_clearOpColor), Set Feature (sld_setOpColor); run in cui_modelprep.c's frame (checked before MP_EXT0's hooks) */
enum { MP_COL0 = 60, MP_CLRALL = MP_COL0, MP_CHFACE, MP_CLRFEAT, MP_SETFEAT };
#define MP_IS_COLOR(c) ((c) >= MP_COL0 && (c) <= MP_SETFEAT)
void mpc_start(int cmd);
void mpc_reset(void);                            /* mp_end: main_color / solidColor restored */
void mpc_ray(const double o[3], const double d[3], double ap);   /* a click (mp_click's ray) */
void mpc_ok(void);                               /* Enter */
void mpc_ov(float **pv, int *pn, int *pcap);
void mpc_dump(void);
void mpc_button(int code);                       /* the Change Face panel (MPP_* codes) */
extern const CuiPanelSrc mpc_src;
int mpc_tree_click(int kind, int idx);           /* a Solids manager row clicked (Clear / Set Feature: an op row); 1 = taken */
void mpc_undo(int idx, int undo);
void mpc_carry(int si, int k);                   /* Remove History: part solid k (the new brick) gets si's face colours */
void mpc_project_write(FILE *f);
int mpc_project_line(const char *line);
int cui_mpcolor_script(const char *st, const char *arg);
/* Model Prep commands added 2026-12-05 (cui_mpedit.c + ../sld_mpedit.cpp, formats/model_prep.md 8): numbered apart from the enum above
   (MP_EXT0 and up), run in cui_modelprep.c's frame through these hooks */
enum { MP_EXT0 = 40, MP_SPLIT = MP_EXT0, MP_MODFIL, MP_MODFEAT };   /* Model Prep > Direct Editing > Split Solid Faces (sldSplitFace), Modify > Modify Fillet
                                                   (sld_modify_blend), Modify Feature (sld_modify_feature) */
extern double mpe_mf_radius; extern int mpe_mfeat_opt;   /* Modify Fillet's Radius, Modify Feature's Operation (0 Create body, 1 Remove, 2 Remove and create body) */
extern int mpe_sp_type, mpe_sp_cplane, mpe_sp_extend, mpe_sp_flow;   /* Split: Type (0 Wireframe, 1 Flowlines), Project using construction plane, Extend to edge, U / V / Both */
int mpe_needs_brick(int c);
const char *mpe_name(int c);
const char *mpe_prompt(int c, int nface);
void mpe_start(int c);
int mpe_click(int c, float mx, float my);         /* 1 = the click was taken (Split's wireframe curves) */
int mpe_pick(int c, int nface, int cur, int f, const double hit[3], const uint8_t *br, size_t n);   /* 0 default face toggle, 1 taken, 2 the face replaces the picked one */
uint8_t *mpe_apply(int c, const uint8_t *br, size_t n, const int *faces, int nf, size_t *outn, int *quiet, char *err, size_t errn);
/* Modify Feature's Create body / Remove and create body: the new bodies mpe_apply made (taken once: ownership passes; at most cap) */
int mpe_take_bodies(uint8_t **b, size_t *bn, int cap);
void mpe_dump(int c);
int cui_mpedit_script(const char *st, const char *arg);
void fl_dump(void);
void fl_part_solid_msg(void);                      /* ours: a part solid picked (not ported) */
int cui_fillet_script(const char *st, const char *arg);   /* the fillet / fl* MCAMUI_SCRIPT steps (cui_extrude_script calls it) */
/* ---- Variable Fillet / Face to Face Fillet (cui_fillet.c + cui_varfil.c; formats/solid_fillet.md 12 / 13) */
void fl_start_var(void);
void fl_start_fxf(void);
extern int vr_flow;                              /* FlowType: 0 Linear, 1 Smooth (P+0 = FlowType + 1, FUN_18013d120) */
extern int vr_mode;                              /* the Vertices / Radius buttons' graphics pick: 0 none, 1 Midpoint, 5 Remove Vertex, 6 Single Vertex Radius, 7 the Face to Face help point (Dynamic / Position: NOT DECODED, refused) */
extern int vr_hot_edge, vr_hot_k;                /* the marker being edited (Position / Cycle), -1 */
typedef struct { int body, idx, k; double *s, *r; } VrItem;   /* a picked edge's radius points (SLD_FILLET_VRDATA: item+0x08 params, +0x30 radii) */
extern VrItem vr_it[FL_MAXPICK]; extern int vr_nit;
void vr_reset(void);
void vr_sync(void);                              /* the items follow the picked edges (fl_pk[2]): a new edge gets [0, 1] / [R, R] (FUN_1801c6230) */
void vr_btn(int which);                          /* 0 Midpoint, 1 Dynamic, 2 Position, 3 Remove Vertex, 4 Set all, 5 Cycle, 6 Single Vertex Radius (messages 0x325 .. 0x32a / 0x324) */
void vr_click(float mx, float my);               /* a graphics click while vr_mode is on */
int vr_escape(void);                             /* Esc while vr_mode is on: 1 = taken */
void vr_ov(float **pv, int *pn, int *pcap);      /* the radius markers (store_point mask 0x40) */
void vr_dump(void);
int vr_script(const char *st, const char *arg);
extern int fx_stage;                             /* Face to Face: the pick: 0 selection 1, 1 selection 2, 2 hold lines (Add edges), 3 Add to selection 1, 4 Add to selection 2 */
extern int fx_help; extern double fx_hp[3];      /* op+0x11c / +0x120: the help point */
extern double fx_width, fx_ratio; extern int fx_type, fx_hold, fx_curv;
void fx_set_type(int t);
void fx_set_hold(int h);
void fx_add(int list, int all);                  /* Add Selection (0) / Reselect All (1) of list 0 Selection 1, 1 Selection 2, 2 Edges (0x325 .. 0x327) */
void fx_help_pick(void);                         /* the Help point button (0x328): point_proc, sld 495 */
void fx_help_point(const double p[3], int ok);   /* the point (ok 0: cancelled -> no help point) */
Body *fl_pick_bodies(int *nt);                   /* the bodies the picks are made on (cui_fillet.c pick_bodies) */
void ex_prompt_panel(void);
void ex_chaining(void);
void ex_start(void);
void ex_edit(int fi);
int ex_unchanged(void);
void ex_force(void);
void ex_setparams(void);
void ex_set_type(int t);
void ex_set_target(int b);
void ex_chains_done(void);                       /* the Chaining dialog's OK (cui_hooks.chain_ok while ex_mode) */
int ex_below_min(void);
void ex_escape(void);                            /* Esc / closing the Chaining dialog during Extrude */
void ex_end(int accepted, int restart);
void ex_cancel(void);
ExFeat ex_cur_feat(void);
void ex_preview(void);
void ex_accept(int apply);                       /* OK (0) / Apply = OK-New (1); edit mode: Regen */
void feat_delete_last(void);
int ex_any_sel(void);
void ex_remove_sel(void);
void ex_reverse_sel(void);
void ex_add_chains(int all);
int ex_set_vector(const double v[3]);
void ex_autocursor(V3 p);
int ex_pick_body(float mx, float my);
void ex_click(float mx, float my, const double w[3]);   /* a graphics click while the panel is up (sec. 1.3 events) */
typedef struct { double a[3], d[3], val; int kind, chain; } ExArrow;   /* kind 1 distance, 2 Direction 1, 4 Direction 2 */
int ex_mid_tan(const Chain *c, double p[3], double t[3]);
int ex_arrow_list(ExArrow *ar, int nmax);
double ex_seg_dist(double mx, double my, double x0, double y0, double x1, double y1);
int ex_arrow_hit(float mx, float my, int *kind, double a[3], double d[3]);
void ex_drag_start(int kind, const double a[3], const double d[3]);
void ex_drag_move(float mx, float my);
void ex_drag_end(int cancel);
enum { EXV_NAME, EXV_CHAINS, EXV_DIST, EXV_FACES, EXV_ANGLE, EXV_D1, EXV_D2, EXV_N };
void ex_validate(const char **e);                /* the validators' texts (NULL = valid) */
void ex_panel_frame(void);                       /* ex_force + ex_preview + the arrows' redraw check (each panel frame) */
void ex_ov_arrows(float **pv, int *pn, int *pcap);   /* the drag arrows (overlay lines) */
typedef struct {
    int edit, has_t, nvis;
    int create, cut, boss, target, sel_target, single, auto_op;
    int through_all, trim_hdr, trim_content, min_dist;
    int draft_ctl, split, draft_ends, thin_ctl, d1, d2;
    int preview_btn, buttons, tabs;
} ExEn;
void ex_enables(ExEn *e);                        /* the panel controls' IsEnabled */
void ex_btn_select_target(void);
void ex_btn_autocursor(void);
void ex_btn_select_vector(void);
void ex_set_normal(void);
void ex_set_cplane(void);
void ex_set_through_all(void);
void ex_set_check(int which, int on);            /* the checkbox headers: 3 Trim to Faces, 4 Draft, 5 Thin Wall */
void ex_vec_commit(void);                        /* the Vector box typed (ex_vec_txt) */
void ex_vec_show(void);                          /* ex_vec_txt = the first chain's direction */
void ex_chain_label(int i, char *out, size_t n);
void ex_chain_click(int i, int ctrl, int on);
/* the Solids manager (mastercam.dll HistDlg tree): rows, images, the right-click menu and its actions */
extern const char *const SLD_OPNAME[32]; extern const int SLD_OPBMP[32];
/* the part's solids and their history (Solids manager rows; cui_extrude.c) */
int sm_psolid_top(int i);                         /* 0: a tool solid, listed under the op that uses it */
const char *sm_psolid_text(int i);
const char *sm_pop_text(int i, int k);
int sm_pop_editable(int i, int k);
int sm_pop_can_modify(int i, int k);               /* mc_op_canModifyParams: the Edit Parameters menu item exists */
int prim_sldtype(int prim);                      /* the op type (opmanres 27601 + type) of a primitive feature: 15 block, 17 cylinder; prim >= 100: 15 / 17 / 18 / 16 / 19 */
extern int srf_prim_ovr_axis; extern double srf_prim_ovr[9]; extern V3 srf_prim_edit_base;   /* its frame (A, ref, C) while the axis radio is the loaded one, its base point */
extern int srf_prim_edit_idx;                    /* Edit Parameters of a Solids > Simple feature (cui_surf.c / cui_geo.c geo_prim_edit), -1 none */
int geo_prim_edit_op(int si, int k, int kind, const double pv[16]);   /* the same panel on a stored SldPrimitiveOp of a part solid (cui_pedit.c) */
int pe_prim_apply(const double pv[16], char *why, size_t wn);       /* cui_pedit.c: the panel's values into the stored op, replayed */
extern int srf_prim_pe_fail;                     /* the last OK of a stored primitive's edit was refused (the panel stays) */
void geo_prim_edit(int fi);                       /* sld_modify_primitive -> modify_sld_*: the feature's panel in modify mode */
extern int srf_prim_solid;                       /* the primitive panels' Solids radio: srf_prim_exec makes a solid feature */
void geo_set_solid(int on);
void sm_pop_icon(int i, int k, int sel, char *key, size_t n);
int sm_brick_nrows(int i);                          /* TPR-8: a brick made here: Body + its moved toolpath ops (0 = not such a solid) */
const char *sm_brick_text(int k);
void sm_brick_icon(int k, int sel, char *key, size_t n);
int sm_pop_overlay(int i, int k, char *key, size_t n);   /* the dirty (138) / invalid (139) overlay of an op row, 0 none */
extern const char *SM_STOP_TEXT, *SM_STOP_ICON;
extern unsigned char sm_psolid_open[512];
void sm_psolids_load(void);
extern unsigned char sm_body_open[512]; extern int sm_body_init, sm_sel_kind, sm_sel_idx;
int sld_optype(const ExFeat *f);
void sm_init(void);
const char *sm_feat_text(int i);
void sm_feat_icon(int i, int sel, char *key, size_t n);
enum { SM_SUB_PREP = -2, SM_SUB_SOLIDS = -1, SM_NONE = 0, SM_EXTRUDE, SM_REVOLVE, SM_TRIM, SM_DRAFT, SM_PATR, SM_PATC, SM_DELETE, SM_REGEN_ALL, SM_EXPAND, SM_COLLAPSE, SM_EDITP, SM_SWEEP, SM_LOFT, SM_PEDIT, SM_REGEN_SOLID, SM_REGEN_SOLID_OP, SM_REGEN_MADE, SM_MPC_CLRALL = 100, SM_MPC_CHFACE, SM_MPC_CLRFEAT, SM_MPC_SETFEAT };   /* SM_MPC_*: Model Prep > Color (cui_mpcolor.c) */
typedef struct { const char *t; int act; int sep; } SmItem;   /* act < 0 a submenu, SM_NONE greyed; sep: a separator follows */
extern const SmItem SM_SOLIDS[], SM_PREP[]; extern const int SM_NSOLIDS, SM_NPREP;
int sm_menu(int row_kind, int row_feat, SmItem *it, int cap);   /* row_kind 0 background, 1 solid, 2 op */
void sm_menu_act(int act, int row_feat);
int sm_dblclk(int row_kind, int row_feat);
/* cui_pedit.c: an op of a PART solid's stored history edited (Edit Parameters / double-click; formats/solid_history.md 10) */
#define EX_PE_IDX 0x7fff0000                       /* ex_edit_idx while a part solid's op is edited */
extern ExFeat ex_pe_f; extern int ex_pe_si, ex_pe_op;
int pe_can_edit(int si, int k, char *why, size_t wn); /* why may be NULL */
int pe_start(int si, int k);
int pe_regen_solid(int si, char *why, size_t wn);   /* Regen Solid on a part solid: its history replayed (sld_regen_solid(eptr, 1)) */
int pe_parent(int si, int *opk);                   /* the solid whose op OPK keeps tool solid SI, -1 */
int pe_op_tools(int si, int k, int *ts, int max);  /* the tool solids listed under op K of solid SI in the Solids manager */
int pe_preview(const ExFeat *f, char *why, size_t wn);
void pe_preview_end(void);
/* sld-xform-edit (cui_sldxform.c, formats/solid_xform.md): a part solid through a Transform - a new solid (Solid.xnew); -1 + why */
typedef int (*SxfCopyEnt)(int e, void *u);
int sxf_solid(int si, int xtype, const double m[9], const double t[3], int keep, int lv, int co, int move, SxfCopyEnt cpy, void *u, char *why, size_t wn);
int sxf_solid_deps(int si, int *out, int cap);
int sxf_regen_all(void);                                 /* the project's XFSOLID solids replayed (cui_doc.c) */
int pe_accept(const ExFeat *f, char *why, size_t wn);
void pe_undo(int tx, int undo);
void pe_reset(void);
void pe_dump(void);                                /* tests: step pedump */
int pe_load_ops(int si, uint8_t *raw, size_t n, char *why, size_t wn);   /* a project's SOLIDHIST: takes RAW on success */
const ExFeat *ex_edit_feat(void);
void ex_edit_feat_load(const ExFeat *f, int idx);
#define FL_PE_IDX 0x7fff0000                       /* fl_edit_idx while a part solid's fillet / chamfer op is edited (cui_fillet.c fl_edit_part) */
struct SldNames; OcsBody *pe_body_before(int si, int k, struct SldNames **np, char *why, size_t wn);
int pe_fl_read(int si, int k, int *cham, double *radius, double *d2, int *overflow, int *mitered, int *propagate, char *name, size_t nn,
               int *whole, int *na, uint64_t **ida, double (**pta)[3], int *nb, uint64_t **idb, double (**ptb)[3], char *why, size_t wn);
int pe_fl_apply(int commit, int cham, double radius, double d2, int overflow, int mitered, int propagate, char *why, size_t wn);
int pe_fl_apply2(int commit, int cham, double radius, double d2, int overflow, int mitered, int propagate,
                 int whole, int na, const uint64_t *ida, const double (*pta)[3], int nb, const uint64_t *idb, const double (*ptb)[3], int flip, char *why, size_t wn);
int fl_edit_part(int si, int k, char *why, size_t wn);   /* cui_fillet.c */         /* a double click on a Solids manager row: an editable op row = Edit Parameters (cui_extrude.c) */
void ex_dump(void);                              /* MCAMUI_EXDUMP=1 */
int ex_show_step(const char *arg);               /* show:extrude / exedit:N / exchain:E / exchainok */
int cui_extrude_script(const char *st, const char *arg);

/* ------------------------------------------------------------------------------------------------ operations (cui_ops.c) */
extern CamOp pending;                            /* the op the toolpath dialog edits (show_params) */
int pp_engrave_dwarn(const CamOp *job, double *dmax);   /* Engrave: generating JOB asks the depth warning 1808 (cui_opdlg.c) */
void pp_engrave_ask(CamOp *op);                  /* ... and asks it (cui_hooks.ask_dwarn / the script answer) into op->p.eg_dwarn */
extern int pp_dwarn_preset;                      /* its answer in a scripted run (step egdwarn:N) */
extern int tool_choice;                          /* index into F.tools, or F.ntools = custom */
extern int edit_camop;                           /* camops index being edited in the params dialog, -1 = new op */
extern CamOp *op_clip, *op_deleted; extern int op_deleted_at, op_clip_cut;   /* Toolpaths manager: clipboard, last deleted */
extern char tp_grp_name[260], mach_grp_name[260];
extern int cm_group, cm_ctrl;                    /* the right-clicked group (0 none, 1 toolpath, 2 machine), Ctrl held */
const Op *default_op(int type, int metric);
void default_op_reset(void);                     /* Q19 (ours): read the defaults file again after a save / reset */
void heights_from_default_op(CamParams *p, int type, int metric, double cz);
void heights_from_record(CamParams *p, int type, int opcode, const uint8_t *base, uint32_t n, double cz);   /* the same from any op record (DT-1) */
int32_t cui_mg_op_machine(int i);   /* the root machine group of op I (0 = not known) */
void open_params(void);                          /* the chaining's OK: a new op (cui_hooks.chain_ok's op branch) */
void generate_pending(void);                     /* the dialog's OK */
int gen_begin(CamOp *job);                      /* OK in parts (ours, a worker thread): apply the dialog, a copy to compute; 0 = nothing to run */
int gen_run(CamOp *job);                        /* cam_generate on the copy (reads F only) */
void gen_end(CamOp *job, int ok, int cancelled); /* the copy back into pending + the commit; cancelled: pending as before OK */
int gen_can_cancel(void);
int gen_abortable(const CamOp *job);           /* the engine stops on mcce_abort_set (Dynamic Mill) */
void gen_commit(void);
void pp_ok(void);                               /* OK: an unchanged existing op is left as it was (Mastercam edit_operation), else generate_pending */
void pp_ok_snapshot(void);                      /* the dialog's inputs as opened (open_op_params) */
int pp_ok_unchanged(void);
void pp_ok_forget(void);                       /* OK would hand cam_generate what the dialog opened with */
void pending_free(void);
Chain chain_dup(const Chain *c);
void open_op_params(int op_index);               /* the tree's Parameters row / a double click */
void readd_camops(void);
int takeover_index(int id);
void add_op_at(CamOp *op, int at);
void regen_ops_for_tool(int num);
void post_ops(void);                             /* Post selected operations (the LinuxCNC post) */
int selected_camop(void);
void delete_selected_op(void);
CamOp *camop_clone(const CamOp *s);
void camop_insert(CamOp *op, int k);
int camop_to_tree(CamOp *c);                /* an op of ours as a new entry of F.ops (its drawn path, its lathe record); the index */
int camop_regen(CamOp *op);
void camop_put_at(CamOp *op, int at);              /* an op made here into the list at tree row AT (put_op) */
void op_delete_db(int i);                          /* cui_ops.c: tree op I deleted for good (DeleteListAndDB(id, true, false); no Undelete) */
int xf_copy_ent(int e, const double xm[9], const double xt[3], int ty);   /* cui_xform.c: TransformGeometry's copy (FUN_180122170) */
extern int gen_report_quiet;
void gen_report(const CamOp *op, int ok);         /* T1: mcmillres 2388 boxes + our labelled box for an undecoded failure (cui_ops.c) */
void op_seq_assign(CamOp *op);     /* cui_ops.c: an op made here gets the next CamParams.op_seq (OMgetNextOpId order) */
void cutoff_children(CamOp *par);   /* cui_ops.c: FUN_180044170, the separate Tab Cutoff op (0x82) of a contour op */
void op_copy(int cut);
void op_copy_ex(int cut, int append);            /* Cut / Copy; APPEND (Shift held) adds to the buffer (CutSelected / CopySelected param 1) */
void op_paste(void);
int op_paste_ready(void);                        /* a cut or copy buffer to paste */
void op_undelete(void);                          /* UndeleteOperations: the last delete back */
int op_delete_buffered(void);                    /* ops in the delete buffer */
void op_buffers_purge(int mask);                 /* DeleteBufferedOperations: 1 cut, 2 delete buffer (permanent) */
void op_buffers_reset(void);                     /* a new / opened part */
extern int op_del_prompt;
extern int cui_script_yes;
extern char cui_script_flow[64];
extern char cui_script_posttool[1200];   /* posttool:strip|process|exit[,RENMF] */
int cui_flow_preview(int f, int G);              /* the Flowline data dialog's lines / arrows (cui_chain.c); f < 0 clears */
int cui_flow_arrows(void); int cui_flow_plot(void);   /* Plot edges: added to the display until the next toggle */ extern char cui_flow_err[200];
void fl_overlay(float **pv, int *pn, int *pcap);   /* the Flowline data dialog's scripted answer: "F,G,E" (OK with these), "cancel", "" = OK unchanged */
extern int cui_script_radio;                    /* tests: the radio_dialog answer (step bosscav:N; -1 = Cancel) */
extern double cui_script_real; extern int cui_script_real_ok;   /* tests: the value / OK scripted ask_real dialogs get (cui_draft_dim.c step dimreal:V | dimreal:cancel) */
extern int cui_script_ok;                       /* tests: the answer to warn_ok_cancel (step askok:1 | askok:0; default 0 = Cancel) */
extern int cui_script_choice;                   /* tests: the button scripted ask_choice dialogs get (step askchoice:N; default 0) */
void dirty_ent_users(int ent);
int tp_cleanup_after_undo(const int *ents, int nents);   /* Undo of a step that made entities: validate_toolpath drops the chain entries on them (cui_dirty.c) */
int dirty_solid_users(int kind, int idx, int mark);
int cfg_sld_add_before_toolp(void);              /* config 8000 sldAddBeforeToolp (cui_dirty.c) */
void dirty_after_new_sld_op(int kind, int idx); /* a new solid op on solid KIND / IDX: FUN_180267170's toolpath regeneration (cui_dirty.c) */
/* cui_tprepoint.c: Model Prep / Remove History on a solid with toolpaths (formats/model_prep_toolpaths.md) - PART 1 = F.solids[idx], 0 = sbodies[idx] */
int tpr_blocked(int part, int idx, int edit, char *why, size_t wn);   /* 1 = toolpath data this port cannot carry (EDIT: the body changes, not Remove History alone) */
int tpr_begin(int part, int idx);                   /* the users and their picked faces, before the solid changes */
int tpr_commit(int k, int rehist);                  /* re-pointed to part solid k (rehist: Remove History); the undo record + 1, 0 none */
void tpr_cancel(void);
void tpr_undo(int tx, int undo);
void tpr_reset(void);                                 /* a new / closed document */
/* TPR-5: Mastercam toolpath ops (SldToolPOps) a Model Prep step moved to brick SI (FUN_1801fe830), for the part save and the project */
#define TPR_SLOTS 512
typedef struct {
    const uint8_t *raw; size_t n, base_n; int ver;   /* the op's body (after u32 type / u32 size), its McOperation base size, ops version */
    int dropped;                                     /* FUN_1801fda90: no input left - out of the history, its TP records deleted (delete_assoc_tp) */
    int32_t from_idn; int64_t from_eptr;             /* the part solid whose TP records name it (they get the brick's eptr / id: FUN_1801ff1b0) */
    int link, kind, whole; size_t eptr_off, opid_off;
    int ns; size_t id_off[TPR_SLOTS], pt_off[TPR_SLOTS]; int kind_s[TPR_SLOTS], ent[TPR_SLOTS];   /* per id: face 0 / edge 1, the entity (TopExp order) or -1 none (id 0), -2 kept */
} TprMoved;
int tpr_moved_count(int si);
int tpr_moved_live(int si);                          /* TPR-8: the moved ops still in SI's history */
int tpr_moved_get(int si, int i, TprMoved *out);
void tpr_project_write(FILE *f);
int tpr_project_line(const char *line);
void ub_sync(void);                              /* SS-4: McamFile.ub from the solids made here (cui_feat.c) */   /* SS-3: the ops using a part solid (0) / a solid made here (1); mark = dirty them (cui_dirty.c) */
void mod_unpair(void);                   /* the edit dropped: mod_pair's chains go back */
void mod_pair(int orig, int moved);             /* a Move: MOVED replaces ORIG (xform_swap_idn: same id; the ops' chains follow it) */                   /* validate_toolpath: the ops using entity ENT (deleted / moved) get dirty */                      /* tests: the answer scripted questions get (step askyes:0|1; default Yes) */                        /* Display Options 4061 "Prompt for toolpath deletion" (1 at start) */
extern int32_t *op_gone_ids; extern int nop_gone;   /* ops of the part out of the list here (project file OPGONE lines) */
void op_gone_apply(int32_t id);                  /* the project file: stored op ID deleted (permanently) */
int edit_selected(int (*fn)(CamOp *op, const uint8_t *raw, uint32_t rawn, void *ctx), void *ctx, int *skipped);
int op_edit_ids(const int32_t *ids, int n, int (*fn)(CamOp *op, const uint8_t *raw, uint32_t rawn, void *ctx), void *ctx);   /* the same on the ops IDS (cui_sel.c) */
FsGroup fs_group(void);
const Material *fs_material(char *why, size_t n);
void recalc_feeds(void);
void reverse_selected(void);
void fs_from_source(CamParams *p, const Tool *t);
/* the Toolpaths manager right-click menu (OPMANRES.DLL menu 780, formats/opmanager_menu.md) */
enum { CM_NA = 0, CM_OP, CM_EDIT, CM_DELETE, CM_UNDO, CM_EXPAND, CM_COLLAPSE, CM_TOOLLIST, CM_CUT, CM_COPY, CM_PASTE, CM_UNDELETE, CM_REVERSE, CM_RECALC, CM_SEP,
       CM_MILLPOP, CM_ALIAS, CM_HIDE, CM_CTRL, CM_NEEDOPS, CM_NEEDSEL, CM_DOCFILE, CM_RENUMTOOLS, CM_GRP_NEW, CM_GRP_RENAME, CM_GRP_DELETE, CM_GRP_DELEMPTY,
       CM_LATHEPOP, CM_LFACE, CM_LFINISH, CM_LDRILL,
       CM_LROUGH, CM_LCUTOFF, CM_LTHREAD, CM_LGROOVE,
       CM_OP_RENAME, CM_MGRP_LATHE, CM_MGRP_MILL, CM_MGRP_ROUTER, CM_LMISC, CM_VIEWSM, CM_XFOP, CM_SMOP, CM_FBM, CM_PROBE };   /* CM_MGRP_LATHE / CM_MGRP_MILL: Groups > New Machine group > Lathe / Mill (mg_create). CM_OP_RENAME: not a menu item: an op's label edit (cui_misc.c op_rename_begin; the AskBox act) */   /* the Lathe toolpaths popup (usable on a lathe machine group) and its Face (cui_lface.c) */
typedef struct { int depth; const char *text; int act; const char *arg; } CMItem;
extern const CMItem cm_items[]; extern const int cm_nitems;
#define CM_N cm_nitems
int cm_kids_of(int i);
int cm_shown(int i);
int cm_has_kids(int i);
int cm_router(void);
int cm_leaf_ok(int act);
int cm_menu_shown(void);                  /* the Toolpaths manager right-click shows a menu (OnRclick: none in Design without a group) */
int cm_usable(int i);
void cm_run(int i);
void op_doc_file(void);                          /* Doc file (cui_optree.c) */
/* the Toolpaths manager rows (cui_optree.c: viewer/optree_text.inc) */
void cui_otx_op_row(int i, char *out, size_t n);
void cui_otx_params_row(int i, char *out, size_t n);
void cui_otx_tool_row(int i, char *out, size_t n);
void cui_otx_geom_row(int i, char *out, size_t n);
void cui_otx_path_row(int i, char *out, size_t n);
int cui_otx_post_off(int i);    /* op +0xe8 "POSTING OFF" (a stored record +0x150 / CamParams.post_off): the tree's ghost image 0x1d, the toolpath row text */
void op_toggle_posting(void);   /* Toolpaths manager "Toggle posting on selected operations" / P (COpMgrTree::PostGhostSelectedOperations(-1), cui_dirty.c) */
int cui_otx_is_drill(int oc);
const char *cui_sys_plane(int i);
int cui_op_script(const char *st, const char *arg);   /* the MCAMUI_SCRIPT operation / op dialog steps; 1 = handled */
int pp_ok_quick(void);                           /* OK without computing: unchanged / post values only / marked dirty (1 = done) */
/* dirty operations (cui_dirty.c; formats/opdlg_port_audit.md "Dirty operations"): op +0x94 */
int op_dirty(int i);                             /* F.ops[i] is dirty (the tree's X image) */
void op_keep_edit(int i, CamOp *edit);
CamOp *op_dirty_edit(int i);                     /* its changed parameters waiting for regeneration, NULL = none */
void op_mark_clean_edit(int i, CamOp *edit);     /* a lathe op's changed record that leaves it clean (cui_dirty.c) */
void op_mark_dirty_edit(int i, CamOp *edit);     /* edit_operation's changed case: op i dirty (EDIT taken; NULL = mark only) */
void dirty_clear_doc(void);
void dirty_forget_stored(int id);                /* a stored op left the list */
int op_regen_selected(void);                     /* toolbar 800 "Regenerate all selected operations" (OMregenSelectedOperations) */
void op_select_dirty(void);                      /* "Select all dirty operations" (OMselectDirtyOperations) */
int probe_regen_try(int op_index, int keep, char *err, size_t errn); int probe_regen_index(int i, char *err, size_t errn);   /* a stored Probe op regenerated (cui_dirty.c; formats/probe.md 15) */
int lmisc_is_stored(int opcode);                        /* a lathe / Mill-Turn misc op regenerated by lmisc_regen_index (cui_lmisc.c) */
/* the new Lathe misc ops (cui_lmisc.c; formats/lathe_part_handling.md 9): the page's controls (templates 2525..2530, kind 'T' title, 'G' group,
   'B' button, 'C' check / radio, 'E' edit, 'S' static; dialog units) */
typedef struct { unsigned tpl, id; char kind; int x, y, w, h; const char *text; } LmTpl;
extern const LmTpl LM_TPL[];
extern int show_lmisc, lmisc_opcode;
int lmisc_template(int opcode);
const char *lmisc_name(int opcode);                    /* lathe_misc.c */
int lmisc_can_start_ui(int opcode, char *why, size_t n);
void lmisc_open(int opcode);
void lmisc_cancel(void);
int lmisc_ctl_enabled(const LmTpl *t);
int lmisc_ctl_checked(const LmTpl *t);
void lmisc_ctl_text(const LmTpl *t, char *out, size_t n);
int lmisc_set(unsigned id, const char *value);
int lmisc_ok(void);
void lmisc_open_stored(int index); int lmisc_stored_index(void);   /* cui_lmstored.inc: the parameters of a stored lathe / Mill-Turn misc op */
int lmisc_combo_n(const LmTpl *t); void lmisc_combo_item(const LmTpl *t, int k, char *out, size_t n); int lmisc_combo_sel(const LmTpl *t); const char *lmisc_label(const LmTpl *t);
const uint8_t *op_dirty_org(int index);               /* cui_dirty.c: the stored record before its edits (misc ops), NULL = not edited */
void lmisc_dump(void);
int cui_lmisc_script(const char *st, const char *arg);
/* FBM Drill: the command and its sheet (cui_fbmdlg.c; formats/fbm_probe_stock_plan.md 1.14). FB_TPL: the pages' controls (cui_fbmdlg_tpl.inc) */
extern const LmTpl FB_TPL[];
extern int show_fbmdlg, fbmdlg_page, fbm_pick;
void fbm_command(void);                          /* FBM_DrillAssoc: the checks, then the solid pick (fbm_pick) before the dialog */
void fbm_pick_solid(int si); void fbm_pick_click(float mx, float my); void fbm_pick_escape(void);
int fbmdlg_open_edit(int op_index);              /* an FBM Drill parent's parameters; 0 = not one */
int fbmdlg_npages(void); int fbmdlg_page_tpl(int i); const char *fbmdlg_page_name(int i); int fbmdlg_page_enabled(int i); int fbmdlg_cur_tpl(void); int fbmdlg_set_page(int i);
int fbmdlg_ctl_enabled(const LmTpl *t); int fbmdlg_ctl_visible(const LmTpl *t); int fbmdlg_ctl_checked(const LmTpl *t); int fbmdlg_ctl_checkable(const LmTpl *t); int fbmdlg_ctl_radio(const LmTpl *t);
void fbmdlg_ctl_text(const LmTpl *t, char *out, size_t n); const char *fbmdlg_label(const LmTpl *t);
int fbmdlg_combo_n(const LmTpl *t); void fbmdlg_combo_item(const LmTpl *t, int k, char *out, size_t n); int fbmdlg_combo_sel(const LmTpl *t);
int fbmdlg_list_n(void); const char *fbmdlg_list_item(int i); const char *fbmdlg_note(void);
int fbmdlg_set(unsigned id, const char *value); int fbmdlg_detect(void); int fbmdlg_ok(void); void fbmdlg_cancel(void); void fbmdlg_dump(void);
int cui_fbmdlg_script(const char *st, const char *arg);
/* Manual Entry (cui_manual.c; mcmill CManEntry, template 716; formats/ops_2d_misc.md 1) */
extern int show_manual;
typedef struct { int src, only, code; char text[0x2f0], file[0x105]; } ManualDlg;   /* 2055 / 2056, 2057 / 2058, 2071 / 2072, 25300 ('\n' lines), op +0x9b9 */
extern ManualDlg manual_d;
void manual_open_new(void);                            /* the command (manual_entry_assoc) */
void manual_open_op(int op_index);                     /* the op's Parameters */
void manual_ok(void); void manual_cancel(void);
int manual_set_text(const char *s);                    /* the edit: 0 = too long (749 characters, EM_LIMITTEXT 0x2ed) */
void manual_set_file(const char *path);                /* Select... */
void manual_status(char *out, size_t n);               /* the static 2059 */
int cui_prev_op_of(int opcode);                        /* list_op_get_prev's op with config 17028 = y: a camops index, -2 - an F.ops index, -1 none */
int cui_manual_script(const char *st, const char *arg);
/* Auto Drill (cui_autodrill.c; formats/ops_2d_misc.md 3) */
#include "../auto_drill.h"
typedef struct { int points, cust_on; double cust[10]; char comment[0x78]; } AdSheet;   /* POINTS: a point (not an arc) was picked; page 398; 543's comment */
extern int show_autodrill, ad_tab; extern AdrOpt ad_o; extern AdSheet ad_s;
extern int op_force_tool;                             /* open_params: the new op's tool (part index), -1 its own rules */
int autodrill_open(void);                             /* the command: Drill Point Selection first */
int autodrill_points(void); void autodrill_forget(void); int autodrill_picking(void);
void autodrill_ok(void); void autodrill_cancel(void); void ad_norm(void); int ad_is_tap(void);
int cui_autodrill_script(const char *st, const char *arg);
/* Start Hole (cui_starthole.c; formats/ops_2d_misc.md 3.6): dialog 732's state */
typedef struct { double dia, depth, tol; int adv, batch; char comment[0x78]; char lib[0x105]; uint8_t sel[4096]; } ShDlg;
extern int show_starthole; extern ShDlg sh_d;
int starthole_open(void); void starthole_ok(void); void starthole_cancel(void); int sh_listed(int i); int cui_starthole_script(const char *st, const char *arg);
double autodrill_prm_tol(void);
int autodrill_starthole(const Hole *h, int n, float *zc, float *zr, int *used, const char *comment, int advanced, const char *lib, double tol, void (*done)(int));
int autodrill_prm_dbpoints(void);                     /* cui_autodrill.c: AutoDril.prm's 0x1520 (holes as point entities) is on */
/* the Transform operation's sheet and its ops made here (cui_xformop.c; formats/transform_toolpath.md 10) */
extern const LmTpl XF_TPL[]; extern int show_xfop, xfop_page;
void xfop_open(int index); void xfop_cancel(void); int xfop_post_unsafe(int i); int xfop_src_row(const TpRef *r); int xfop_sources(int i, CamOp **cam, int *ncam, const char *nm, char *err, size_t errn); void xfop_drop_tp(int id); void xfop_add_tp(int id, int uid, int chain);
int xfop_append_made(int id, uint8_t *raw); void xfop_rec_new_group(uint8_t *raw); int xfop_new_id(void); void xfop_srcs_store(int id); void xfop_srcs_load(int index); int xfop_srcs_count(void);
/* the Stock Model operation made here (cui_stockmodel.c, formats/stock_model.md 9) */
extern const LmTpl SM_TPL[]; extern int show_smop, smop_page;
void smop_open(int index); void smop_cancel(void); int smop_ok(void); int smop_tpl(void); int smop_set(unsigned id, const char *value); int smop_regen_made(int i, char *err, size_t errn);
int smop_ctl_enabled(const LmTpl *t); int smop_ctl_checked(const LmTpl *t); void smop_ctl_text(const LmTpl *t, char *out, size_t n); const char *smop_label(const LmTpl *t);
int smop_ctl_shown(const LmTpl *t); const char *smop_bitmap(const LmTpl *t);   /* dialog 25600's ShowWindow rules (FUN_180221f10) / its bitmap buttons (FUN_180221eb0) */
int smop_stock(int index, double box[6], double **tri, int *nt, char *why, size_t wn); const char *smop_stl(int op_id); int smop_solid_of(int op_id); void smop_project_ref(int id, int solid, const char *path);
int cui_smop_script(const char *st, const char *arg);
int xfop_ok(void); int xfop_tpl(void); const char *xfop_type_name(void);
int xfop_ctl_enabled(const LmTpl *t); int xfop_ctl_checked(const LmTpl *t); void xfop_ctl_text(const LmTpl *t, char *out, size_t n); const char *xfop_label(const LmTpl *t);
const char *xfop_bitmap(const LmTpl *t);
void xfop_post_off_sources(int i);   /* a Transform with Copy source + Disable posting: its sources' posting off (cui_xformop.c) */   /* the pages' MCButton pictures (icon pack name; cui_xformop.c) */
int xfop_set(unsigned id, const char *value);
int xfop_src_n(void); const char *xfop_src_text(int i, int *on, int *ok); void xfop_src_set(int i, int on);
void xfop_mark_dependents(int k, int id); int xfop_has_dependents(int id); int xfop_stored_cam_src(int i); void xfop_check_sources(void); int xfop_regen_made(int i, char *err, size_t errn);
void xfop_project_write(FILE *f); int xfop_project_read(const char *ln); void xfop_project_done(void);
/* cui_ops.c: FBM Drill parents of the ops written k-th (FBMOP lines), read back onto the ops read (camop_of_k) - formats/fbm_probe_stock_plan.md 1.16 */
void fbm_project_write(FILE *f); int fbm_project_read(const char *ln, CamOp *(*camop_of_k)(int, void *), void *ctx); void fbm_project_done(void);
int cui_xfop_script(const char *st, const char *arg);
/* cui_probenew.c: a new Probe operation (formats/probe_newop.md) */
int probenew_open(void); int probenew_is(int op_index); int probenew_ok(int op_index, int ok); void probenew_cancel(void);
int probenew_tool_step(void); int probenew_tool_done(const char *name); const char *pdb_selected(void); void pdb_selected_reset(void);   /* a new op's "Select probe" */
void probe_tool_choose(const char *probe); int probe_tool_waits(int op_index); int probe_tool_follow(int op_index, char *err, size_t errn);   /* "Select probe": the op's tool */
void probenew_arrow(int op_index); void probenew_reset(void); void probe_made_sync(int op_index); int plane_work_offset(int id);
void probe_project_write(FILE *f); int probe_project_read(const char *line); void probe_project_done(void); int cui_probenew_script(const char *st, const char *arg);
/* Custom Parameters... (766: GetMiscOpCustomParams 0x1800ca3e0, template 2540; cui_lmisc.c): open over the page; its edits' text, a set
   (edit VALUE; 1 OK, 2 Cancel) */
extern int lmc_open;
void lmc_text(const LmTpl *t, char *out, size_t n);
int lmc_set(unsigned id, const char *value);
int lmisc_regen_index(int i, char *err, size_t errn);   /* a stored lathe misc op's NCI section written anew (cui_lmisc.c; lathe_part_handling.md 9) */
int op_regen_dirty(void);                        /* "Regenerate all dirty operations" (OMregenDirtyOperations) */
enum { DOP_NONE, DOP_POST, DOP_BACKPLOT, DOP_VERIFY };
extern int dop_pending, dop_choice;              /* dialog 977 open (the held command), its radio 0 Regenerate / 1 Do not regenerate */
int dop_check(int action);                       /* DirtyOperationWarning: 1 = dialog 977 opened, the command waits */
int dop_answer(int ok);                          /* 977 OK / Cancel: the command to run now (DOP_*), 0 none */
const unsigned char *dop_post_only(unsigned char *only);   /* the post's op mask after "Do not regenerate" (NULL = all) */
void op_points_order(int i, const int *perm, const Hole *h, int n, const CamParams *tpl);   /* a sort of op i's points with no change of the op (cui_dirty.c) */
void holes_slot_write(Hole **h, int *n, int cap, int *rat, int32_t *rid, int *nr, const int *ord);   /* DPM-17: FUN_18006cdc0 on a list with 0x17 records (cui_dirty.c) */
int op_points_slots(int i, const int *perm, int np0, const Hole *h, int n, const int *rat, const int32_t *rid, int nr, const CamParams *tpl);   /* its write for op i (cui_dirty.c) */
void dirty_write_project(FILE *f);
void regenop_project_done(const char *proj);           /* the REGENOP lines, after the sources are as saved */
void dirty_read_project(const char *proj, CamOp *(*camop_of_k)(int k, void *ctx), void *ctx);
int dirty_save_list(CamOp ***out);               /* the ops the .mcam save writes (edits in place of their ops) */
int cui_dirty_script(const char *st, const char *arg);
/* Q19 "Save parameters to defaults file" 9433 + the ours reset / restore commands (cui_defaults.c) */
int pp_save_defaults(void);                      /* OnWriteToDefaultsPb: 1 = written */
int pp_save_defaults_live(void);
enum { DFLQ_RESET = 1, DFLQ_RESTORE = 2 };
typedef struct { int pending; char text[1600]; char arg[200]; } DflQuestion;
extern DflQuestion dfl_q;                        /* a confirmation waiting for its answer (dfl_answer) */
int dfl_has_copy(void);                          /* the program's working copy of the group's defaults file exists */
int dfl_backup_names(char (*names)[160], int max);   /* its dated backups, oldest first */
const char *dfl_work_path(char *out, size_t n);
int dfl_reset_ask(void);                         /* "Reset defaults file to original (ours)" */
int dfl_restore_ask(int i);                      /* "Restore a dated backup (ours)": backup I (0 = the oldest) */
int dfl_answer(int yes);
int cui_defaults_script(const char *st, const char *arg);
/* Q20 "Preview toolpath" 10501 (cui_preview.c) */
extern int pv_on;
int pv_shown(void); int pv_live(void);
int pv_begin(CamOp *job); void pv_end(CamOp *job, int ok, int cancelled);   /* the button in parts (a worker thread runs gen_run) */
int pp_preview(void);                            /* the three in a row */
int pv_has_job(void); void pv_commit(void); void pv_commit_dirty(void); void pv_cancel(void); void pv_clear(void);
void pv_overlay(float **v, int *n, int *cap);
void pp_pv_snapshot(void); void pp_pv_forget(void); int pp_pv_unchanged(void);
int cui_preview_script(const char *st, const char *arg);
void op_dump(void);                              /* MCAMUI_OPDUMP=1 */
/* the Probing dialog of a Probe op (cui_probe.c; formats/probe.md 15) */
extern int show_probedlg, pd_op, pd_sel, pd_changed;
int probedlg_open(int op_index); void probedlg_cancel(void); int probedlg_ok(void); void probedlg_dump(void); void pd_grid_dump(void); int pd_orig_differs(void);
/* the tree: rows in program order; the selection may hold several (pd_sel = the last selected one) */
int pd_row_count(void); int pd_row_depth(int r); void pd_row_text(int r, char *t, size_t n); uint32_t pd_row_type(int r);
uint32_t pd_row_id(int r); void pd_row_name(int r, char *prefix, size_t np, char *name, size_t nn); const char *pd_string(int id);   /* a PP_resResources_EN string, NULL = no local strings */
int pd_row_selected(int r); int pd_sel_count(void); void pd_select(int r); void pd_select_add(int r, int on); int pd_select_type(uint32_t type);
int pd_icon(uint32_t type);                      /* index in Renishaw's statement image list (PP_resResources_EN bitmap 104) */
struct PrbStatement; const char *pd_stmt_name(const struct PrbStatement *s);
/* the grid: rows of the selection, categories included (pd_prop_is_cat) */
int pd_prop_count(void); uint32_t pd_prop_id(int k); int pd_prop_is_cat(int k); int pd_prop_depth(int k); int pd_prop_closed(int k); void pd_cat_toggle(uint32_t id);
int pd_prop_editable(int k); int pd_prop_readonly(int k); int pd_prop_extended(int k); int pd_prop_is_enum(int k); int pd_prop_type(int k);
void pd_prop_name(int k, char *t, size_t n); void pd_prop_value(int k, char *t, size_t n);
int pd_enum_count(int k); void pd_enum_item(int k, int e, int *value, char *t, size_t n);
int pd_set_prop(uint32_t pid, const char *text);
/* statement commands (cui_probeedit.c): mcproberes toolbar ids 32783..32822, the tree menu's 2201..2210 */
int pd_cmd_enabled(int cmd); int pd_cmd(int cmd); uint32_t pd_cmd_type(int cmd); int pd_insert(uint32_t type);
int pd_step(const char *s, const char *arg);      /* pdcmd:ID pdins:TYPE pdren:NAME pdgc:TEXT pddrop:ROW,POS[,copy] pdpt: pdln: pdarc: pdcat:ID pdtype:TYPE pdgrid */
int pd_can_rename(void); int pd_rename(const char *name);
int pd_drop_ok(int target_row, int pos); int pd_drop(int target_row, int pos, int copy);      /* pos 1 before, 2 after, 3 on the row */
int pd_insert_point(const double w[3]); int pd_insert_line(const double a[3], const double b[3]); int pd_insert_arc(const double c[3], double r, double start, double sweep);
/* graphics picks (cui_probepick.c): the dialog is hidden while pd_pick != 0 */
enum { PD_PICK_NONE, PD_PICK_POINTS, PD_PICK_LINES, PD_PICK_ARCS, PD_PICK_EDGES, PD_PICK_POS, PD_PICK_Z, PD_PICK_DIST1, PD_PICK_DIST2, PD_PICK_ARC1 };
extern int pd_pick; int pd_pick_cmd(int cmd); int pd_ext_enabled(uint32_t pid); int pd_ext(uint32_t pid); int pd_pick_is_point(void); int pd_pick_point(const double w[3]);
int pd_pick_ent(int e); void pd_pick_click(float mx, float my, double wx, double wy, double gz); int pd_pick_end(int ok); int pd_pick_step(const char *s, const char *arg);
/* cui_probedb.c: "Select probe" + "Edit Probe" on the part's probe database; Probe Configuration (kept in <config dir>/probing.cfg); the help pane */
enum { PCFG_RENMF, PCFG_NC, PCFG_MACRO, PCFG_DB, PCFG_N };
extern char pcfg_path[PCFG_N][1024]; extern int show_probecfg; void pcfg_load(void); double pcfg_dist(int safety); void probecfg_open(void); int probecfg_close(int ok, double approach, double safety);
extern int show_probedb, pdb_sel, pdb_edit; int probedb_open(void); int probedb_ok(void); void probedb_cancel(void); int pdb_count(void); const char *pdb_name(int i); int pdb_prec(void); int pdb_delete(void);
int pdb_modified(void); int pdb_discard(void); int probedb_ok_discard(void); int probedb_cancel_keep(void); int probeedit_rename_warn(void);
void pdb_row(int i, char *name, size_t nn, char *dia, size_t nd, char *el, size_t ne); int probeedit_open(void); int probeedit_create(void); int probeedit_check(void); int probeedit_close(int ok);
int pde_rows(void); int pde_row_cat(int k); int pde_row_name(int k); int pde_row_enum(int k); int pde_row_ro(int k); int pde_enum(int k, int e, int *val, int *sid, const char **txt);
void pde_row_value(int k, char *t, size_t n); int pde_set(int k, const char *v); int probedb_step(const char *s, const char *arg); const char *pd_help(uint32_t pid);
uint32_t pd_cs_prop(uint32_t pid); int pd_cs_count(void); const char *pd_cs_name(int i); const char *pd_cs_now(uint32_t pid); int pd_cs_set(uint32_t pid, const char *name);
int pd_tol_state(int k); int pd_tol_shape(int k); int pd_tol_mark(uint32_t pid, int st, int shape); int pd_tol_can_shape(void);
/* cui_probesel.c: the lists of other statements, the Condition Builder, Show Statement Dialog, the error / warning marks */
typedef struct { char name[300], nominal[40]; uint32_t type, prop; int depth, leaf, has_nominal, stmt_first; } PdSelRow;
int pd_sel_kind(uint32_t pid); int pd_sel_fill(uint32_t stmt, uint32_t pid); int pd_sel_rows(void); const PdSelRow *pd_sel_row(int i);
const char *pd_sel_rowtext(int i, char *b, size_t n); int pd_sel_choose(uint32_t pid, int i);
extern int show_pdcond, show_pdstmt; int pd_cond_op_item(int i, int *str); const char *pd_cond_part(int right); int pd_cond_opcode(void); uint32_t pd_cond_stmt(void);
int pd_cond_ok(const char *left, int op, const char *right, int *title, int *text); void pd_cond_cancel(void); const char *pd_cond_refused(void);
int pd_stmt_can(void); int pd_stmt_open(void); void pd_stmt_close(int ok); void pd_stmt_title(char *t, size_t n);
int pd_row_mark(int r); void pd_row_tip(int r, char *t, size_t n); int pd_prop_mark(uint32_t pid, char *t, size_t n); int pd_issue_count(int warning); int pd_cat_mark(int k);
int pd_gcode_sel(void); const char *pd_gcode_text(void); int pd_gcode_set(const char *t);
extern double pd_safety, pd_approach;            /* the Probe Configuration's distances, < 0 = default */
int pd_tol_fields(int k); void pd_tol_field(int k, int j, char *spec, size_t ns, char *label, size_t nl, char *val, size_t nv, int *ed);
void probe_dump(int props);                       /* step probedump[:props] (formats/probe.md 14) */
void op_ctl_dump(void);                          /* opctl: the shown page's controls */

/* ------------------------------------------------------------------------------------------------ toolpath dialog (cui_opdlg.c) */
enum { PG_TYPE = 1, PG_TOOL, PG_HOLDER, PG_STOCK, PG_CUT, PG_DEPTH, PG_FINPASS, PG_TROCH, PG_TRANS, PG_LEAD, PG_BREAK, PG_LINK,
       PG_HOME, PG_ARC, PG_PLANES, PG_COOL, PG_CANNED, PG_MISC, PG_AXIS, PG_AXCOMBO, PG_ROTARY, PG_MHEAD, PG_MULTI, PG_TIP,
       PG_TABS, PG_ROUGH, PG_FINISH, PG_ROUGHFIN, PG_ENTRY, PG_TABCUT, PG_WALL, PG_FINISH2, PG_HSTLEAD, PG_SETUP, PG_N };
typedef struct { int clr_on, clr_end, clr_inc, ret_on, ret_inc, fp_inc, top_inc, dep_inc; double cz, fstock, clr_abs; int thr_clr_on; double thr_clr; double bt; } OpHFlags;   /* bt: the break through set_depths takes off the depth (cam_bt_eff; hf_apply's depth 0x1a0 adds it back); clr_abs: the Clearance value, kept while it is off; thr_clr (thr_clr_on): Thread Mill's own clearance (record 0x1230) of a stored op / an edit of page 2837 */
enum { LKP_NONE, LKP_CLR, LKP_RET, LKP_FP, LKP_TOP, LKP_DEPTH };
extern const char *const PG_TITLE[PG_N];
extern OpHFlags pp_hf;                           /* the dialog's op */
int ct_dialog_cancel(void);                      /* X9F-2: the new Contour's dialog Cancel -> ctour_toolpaths' keepOp question (cui_ops.c) */
extern int pp_page;                              /* the active page (ToolpathDlg::s_ActivePage) */
extern const uint8_t *pp_rec; extern uint32_t pp_rec_n;
extern int pp_tstate[PG_N], pp_tree_fresh, pp_mp_pic;
extern int lk_pick;                              /* a Linking page "..." button waits for a graphics point (LKP_*) */
int pg_has(const CamParams *p, int s);
int pg_done(const CamParams *p, int s);
int pg_parent_ok(const CamParams *p, int i);
void hf_from_record(OpHFlags *h, const uint8_t *r, uint32_t n, double cz);
void hf_from_op(OpHFlags *h, const CamOp *op);
void rp_put(CamParams *p, int off, const void *v, int n);
void hf_apply(CamParams *p, const OpHFlags *h);
void lk_pick_z(double z);
void lk_click(double wx, double wy, double gz);  /* a graphics click while lk_pick is armed */
/* Contour Tabs page Position... 1098 (FUN_180190070 / position_tab): 1 = pick a chain entity, 2 = place the tab (cui_opdlg.c) */
extern int tb_pick, tb_hok; extern double tb_hx, tb_hy;
void tb_start(void); void tb_click_ent(int e); void tb_move(double x, double y); void tb_click_pt(double x, double y);
void tb_key(int enter);                           /* 1 Enter, 0 Esc */
void tb_overlay(float **pv, int *pn, int *pcap);
int pp_rs16(uint32_t o);
double pf_rec_f64(int off);                      /* the same, an f64 */
int pf_rec_u8(int off);                          /* a record byte as the toolpath dialog holds it (edits, patches, record) */
void pf_killfocus(int id);                       /* an edit of the shown page lost the focus unchanged (TMUI-4: Thread Mill Linking 2837) */
void pf_tlk_mapop(void);                         /* TMUI-4: the Linking page 2837's UpdateData(TRUE) at page change / OK / Apply */
extern char pf_errtip[160]; extern int pf_errtip_id, pf_errtip_seq;   /* InvalidRealField's tip at template edit pf_errtip_id ("" none) */
int pf_shown_value(int id, double *v);           /* the shown page's control ID value (angles in degrees); 0 = not on the page */
int pp_page_pic(const CamParams *p, int pg, int *x, int *y, int *w, int *h, char *file, size_t fn);
int pp_stock_bmp(double w, double f);
int pp_disabled(const CamParams *p, int s);
void pp_hf_record(const uint8_t *r, uint32_t n, double cz);
void pp_rec_detach(void);   /* cui_opdlg.c: the open dialog keeps its record when the defaults cache is dropped */
void pp_hf_op(const CamOp *op);
void pp_hf_apply(void);
/* Linking rows */
enum { LK_CLR = 1, LK_RET, LK_FP, LK_TOP, LK_DEP };
enum { LK_ON, LK_VAL, LK_INC, LK_PICK };
typedef struct { int id; const char *btn; int has_on, on, live, inc, pick; double shown; } LkRow;
void lk_frame(void);                             /* the page's per-frame writes (draw only when not scripting) */
int lk_rows(LkRow *r);                           /* up to 5 rows */
void lk_set(int row, int what, double v);        /* LK_ON (the check), LK_VAL (the shown value), LK_INC (1 Incremental), LK_PICK (the "..." button) */
void lk_set_clr_end(int on);
int ad_rows(LkRow *r); void ad_row_set(int row, int what, double v); const OpHFlags *ad_hflags(void); void ad_clr_end(int on);   /* page 545: the temporary op's rows (cui_autodrill.c) */
/* the frame (6544, dialog units) */
typedef struct { int x, y, w, h; } PpRect;
enum { PPF_TREE, PPF_QVLABEL, PPF_QV, PPF_LEG1, PPF_LEG2, PPF_LEG1T, PPF_LEG2T, PPF_PAGE, PPF_STATUS, PPF_OK, PPF_CANCEL, PPF_APPLY, PPF_HELP, PPF_N };
extern const PpRect PP_FRAME[PPF_N];
#define PP_W 567
#define PP_H 395
typedef struct { int rect, id, bmp, live; const char *tip; } PpButton;
extern const PpButton PP_BUTTONS[4];
typedef struct { int bmp; const char *tip; int hst; } PpTbBtn;
#define PP_NTB 9
extern const PpTbBtn PP_TB[PP_NTB];
int pp_hst(const CamParams *p);
PpRect pp_wrap_rect(int x, int y, int w, int h);   /* the controls' group beside a page picture */
void pp_title(char *out, size_t n);
int pp_page_shown(void);                         /* the page drawn (Axis Control shows Axis Combination) */
void pp_frame_begin(void);
typedef struct { int slot, depth, done, state; const char *title; } PpTreeRow;
int pp_tree_rows(PpTreeRow *out, int cap);
void pp_tree_click(int slot);
void pp_note_change(const CamParams *before, const OpHFlags *hbefore);
int pp_quickview_rows(const char **nm, char (*v)[64]);   /* up to 16 rows (slots 0..13 of GetCustomizableData) */
void pp_cancel(void);
void pp_dialog_op(CamOp *out);                   /* Q19 / Q20: pending with the pages applied (shallow copy) */                            /* Cancel / Esc */
/* batch 12 (formats/opdlg_port_audit.md 18): Apply 12321, Hide dialog 10320, Reload parameters from defaults file 9431, the toolbar */
int pp_apply_enabled(void); void pp_apply(void);
extern int pp_hide_on; void pp_hide(void); void pp_hide_end(void);
int pp_reload_defaults(void);
int pp_change_type(int newtype);                 /* TMUI-4: the point-based Toolpath Type page (cui_ops.c, ChangeOperationType) */
int pp_tb_live(int i); void pp_tb_click(int i);
/* a page's controls (not Tool / Linking), walked in the nuklear layout order; each control op returns the value shown now */
typedef struct {
    void (*row)(void *u, float h, int du, int cols);                     /* a dynamic row h px high (du: h in dialog units) */
    void (*row_pic)(void *u, float h_du, float pad_px, float w_du, const char *file);   /* a picture row: pad, the picture w x h */
    void (*row_static_pic)(void *u, float h_du, float w_du, const char *file);          /* a one-cell row holding a picture */
    void (*pic)(void *u, float w_du, float h_du, const char *file);      /* a picture in the next cell */
    void (*spacing)(void *u);
    double (*prop)(void *u, const char *label, double v, double lo, double hi, double step);   /* label "#..." */
    int (*iprop)(void *u, const char *label, int v, int lo, int hi);
    int (*check)(void *u, const char *label, int v);
    int (*combo)(void *u, const char *const *items, int n, int cur, float pw, float ph);
    void (*label)(void *u, const char *t, int style);                    /* 0 normal, 1 error */
    void (*option)(void *u, const char *t, int on);                      /* a greyed radio button (not ported) */
    int (*button)(void *u, const char *t, int enabled);                  /* a push button: 1 = clicked (the Planes page) */
    int (*radio)(void *u, const char *t, int on);                        /* a live radio button: 1 = clicked */
} PpOps;
void pp_page_body(int pg, const PpOps *ops, void *u);

/* ------------------------------------------------------------------------------------------------ Tool page / Tool List (cui_toolpage.c) */
extern char cui_ui_dir[600];                     /* the front end's ui folder */
extern int cfg_places;                           /* config 29003 */
extern ToolLib tlib; extern int tlib_ok;         /* the library open in the Tool Manager */
enum { TM_COLS = 13 };
typedef struct { int vis[TM_COLS], w[TM_COLS], ord[TM_COLS], sortcol, sortasc; } TmColSet;
extern TmColSet tm_cs[2][3];
#define TM_SET(L) (&tm_cs[L][(L) == 0 ? 2 : tm_dispmode])
extern const char *tm_head[TM_COLS];
extern int tm_view, tm_dispmode, tm_factive[2], tm_listview[2], tm_colinit;
void tm_cs_reset_list(int L);
void tm_settings_read(void);
void tm_settings_write(void);
void tm_col_toggle(int L, int c);
void tm_real(char *o, size_t n, double v, int b);
double tm_info_pitch(const Tool *t);
void tm_cell(const Tool *t, int col, char *o, size_t n);
const Tool *tm_tool(int L, int i);
int tm_count(int L);
int tm_filter_test(int L, const Tool *t);         /* TestToolOk's tests without the Filter Active switch (cui_toolmgr.c) */
extern int tp_factive, tp_filt_open; int tp_rows(int *idx, int cap);   /* batch 12: the Tool page's filter (cui_toolpage.c); the rows sorted */
extern TmColSet tp_cs[3]; extern int tp_listview, tp_list_init;       /* the Tool page's own CMillToolListCtrl (cui_toolpage.c) */
void tp_list_open(void);                         /* the op dialog opens: the page's list is made again (InitPage reads its settings) */
void tp_list_ok(void);                           /* the dialog's OK: UpdateLocalOp -> WriteToolIconPrm */
int tp_list_cols(int *cols, int *w);             /* the page list's visible columns >= 2 in order and their widths */
int tp_list_cols_peek(int *cols, int *w, TmColSet *set); int tp_rows_peek(int *idx, int cap);   /* TOOLLIST-W1: the same, reading nothing into the page (unsorted rows) */
void tp_sortlist(int c);                         /* LVN_COLUMNCLICK on 25463: OnListClickColumn -> SortList(c) */
int tm_list_cols(int L, int *cols, int *w);     /* the visible columns >= 2 in order and their widths */
void tm_open_lib(const char *path);
void starter_lib_open(void);
int next_tool_num(void);
int part_add_tool(const Tool *t);
extern int tl6410_open, tl6410_sel, otp_wait_new;
extern uint8_t tp_rapid, tp_ftc, tp_batch;
int tp_metric(void);
int tp_hem(const CamParams *p);
void tp_from_record(const uint8_t *r, uint32_t n);
void tp_from_rpatch(const CamParams *p);
void tp_rp(CamParams *p, int off, const void *v, int n);
void tp_apply(CamParams *p);
int tp_z(const Tool *t);
double tp_fpt(const CamParams *p, const Tool *t);
double tp_sfm(const CamParams *p);
const McamFile *tl6410_mach(void);
void tl6410_mach_reset(void);
void grp_defaults_file(char *out, size_t n);     /* Q19: the machine group's operation defaults file on this host ("" = none) */                    /* Q19 (ours) */
const char *tl6410_libfile(void);
const char *ui_path(const char *stored);              /* a stored path as the UI shows it (LP-PATH-1: paths.h path_for_display; cui_misc.c) */
void tl6410_machine_lib(char *out, size_t n);
void pp_tp_record(const uint8_t *r, uint32_t n);
void pp_tp_op(const CamOp *op);
void pp_tp_apply(void);
enum { TPK_LIST, TPK_LABEL, TPK_RO, TPK_EDIT, TPK_DIV, TPK_BTN, TPK_CHECK, TPK_COMBO, TPK_TEXTBOX, TPK_GROUP, TPK_BMP, TPK_RADIO, TPK_TRACK };   /* TPK_TRACK: the HEM trackbar 10165 (range 100..500, page 100, line 1; tp_ctl_text = its position) */
typedef struct { int kind, id, x, y, w, h; const char *text; int ref; } TpCtl;   /* ref: 0 enabled, -1 greyed */
int tp_ctls(TpCtl *o, int cap);                  /* the Tool page's controls (template positions, draw order) */
const Tool *tp_tool(void);
void tp_ctl_text(int id, char *v, size_t n);
int tp_ctl_check(int id);
int tp_ctl_combo(void);
extern const char *const TP_DIR[2];
void tp_ctl_set(int id, double v);               /* an edit committed / a check or the combo changed / Select library tool... */
void tp_set_comment(const char *s);
extern int pf_area_mapped, pf_dyn_mapped, pf_thread_mapped; void pf_area_tool_changed(void); void pf_tool_recalc(void); void pf_newop_tool_steps(void); void pf_pick_tool_steps(void);   /* cui_opdlg.c: Area Cut page UWM_TOOL_CHANGED (FUN_180189520) */
void tp_pick(int i);                             /* a list click (OnItemSelect) */
/* ISCAR HEM (formats/iscar_hem.md 3): the Tool page's HEM / RCTF controls (ToolPageHEM) and the 2D HST Cut Parameters page's 5 / 7 / 10 %
   combo 3242 (HST2DCutParametersPageBase); the op's prm_hem is pending.p.hem while the dialog is up, written as record patches at OK */
int tp_hem_shown(int what);                      /* 0 H (HEM controls), 1 V (feed / rpm statics), 2 the Cut Parameters combo 3242 */
void tp_hem_page(int entering);                  /* the op dialog's page moves to (1) / from (0) the Tool page */
extern int tp_hem_local_update;                  /* the dialog op as OnUpdateLocalOp leaves it (Save parameters to defaults) */
double tp_hem_so(void);                          /* prm +0x30 (the combo's 5 / 7 / 10) */
void tp_hem_set_so(double v);                    /* combo 3242 CBN_SELCHANGE: prm +0x30 := v, GetHemCtrls (LAB_180167de0) */
void tp_hem_text3243(char *v, size_t n);         /* static 3243: "%.5f" of D x prm +0x30 x 0.01 */
void tp_new_tool_done(void);                     /* the Define Tool wizard closed (AddNewTool) */
enum { OTP_NONE, OTP_SELLIB, OTP_NEW, OTP_EDIT, OTP_TM, OTP_REINIT };
typedef struct { char text[200]; int act, en, sep; } OtpItem;
int otp_menu(OtpItem *it, int cap);              /* menu 1247 */
void otp_menu_act(int act);
#define TL6410_N 15
#define TL6410_W 440
#define TL6410_H 231
extern const TpCtl TL6410[TL6410_N];
void tl6410_prepare(void);
void tl6410_count_text(char *b, size_t n);
void tl6410_ok(void);
void tl6410_cancel(void);
void tl6410_show(void);                          /* the Tool List opens (a new CToolList: its list settings read again) */
int tl6410_dispmode(void);                       /* its own "Tool Manager Display Mode" (GUI\\Mill Tool Library Selection) */
const TmColSet *tl6410_set(void);                /* its list's active column set */
void tl6410_sortlist(int c);                     /* LVN_COLUMNCLICK on 1762: 0x18086bdb0 -> SortList(c) */
int tl6410_cols(int *cols, int *w);              /* the visible columns >= 2 in order and their widths */
int tl6410_rows(int *idx, int cap);              /* the library rows in the list's order */
void tm_cs_default(TmColSet s3[3], int list6a9); /* a CMillToolListCtrl's defaults (no settings read) */


/* ------------------------------------------------------------------------------------------------ Tool Manager (cui_toolmgr.c) */
extern int show_tm, tm_part_sel, tm_lib_sel, tm_pick_for_params, tm_bup_done, tm_found_init, tm_confirm, tm_focus, tm_lib_modified;
extern unsigned char tm_sel[2][4096]; extern int tm_anchor[2];
extern Tool *tm_clip; extern int tm_nclip; extern char tm_imp_last[1100];
extern char cfg_rpt_dir[300], cfg_rpt_mill[80], cfg_rpt_router[80], cfg_rpt_mill_simple[80], cfg_rpt_mill_det[80];
void cui_rpt_config_item(int key, const char *q);   /* config 31020 / 31011 / 31017 / 31006 / 31007 (cui_config_item) */
typedef struct { unsigned char type[26], mat[6], rad[3]; int op, unit, dsel; double d1, d2; } TmFilt;
extern TmFilt tmf, tmf_edit; extern int tmf_init, tmf_open;
typedef struct { int x, y, type; const char *t; } TmfType;
#define TMF_NTYPES 25
extern const TmfType TMF_TYPES[TMF_NTYPES];
extern const char *const TMF_OPM[3], *const TMF_UM[3], *const TMF_DM[5], *const TMF_RAD[3], *const TMF_MAT[6];
void tmf_defaults(TmFilt *f);
void tm_open_filter(void);
void tmf_ok(void);
void tmf_types_all(int on);
int tm_used(const Tool *t);
int tm_filter_ok(int L, const Tool *t);
int tm_rows(int L, int *idx);                    /* the shown rows (filter, display mode, sort) */
void tm_sortlist(int L, int c);
void tm_sortset(TmColSet *s, int c);            /* SortList 0x18050b3e0 on one column set */
void tm_sort_rows(int L, const TmColSet *s, int *idx, int n);   /* SortColumn 0x18050b060 order */
int tm_nsel(int L);
void tm_clear_sel(int L);
int tm_colmenu_ok(int L, int c);
int tm_lib_write(void);
enum { TQ_NONE, TQ_SIMILAR, TQ_DUPLICATE, TQ_SAVELIB };
typedef struct { int kind, dont_box; char title[64], text[400]; } TmPrompt;   /* dont_box 0 none, 1 shown, 2 ticked */
extern TmPrompt tmq;
typedef struct { int active, L, pos, added, last, base_n; Tool *t; int n; } TmJob;
extern TmJob tmj;
void tm_up(void);
void tm_down(void);
int tm_up_ok(void);
int tm_down_ok(void);
void tm_copy(int L);
void tm_paste(int L);
void tm_delete(int L);
void tm_delete_ask(int L);
void tm_confirm_answer(int yes);
void tm_delete_unused(void);
void tm_create(int L);
void tm_edit(int L);
void tm_close_now(void);
void tm_ok(void);
void tm_cancel(void);
void tm_q_answer(int yes);
void tm_browse(const char *path);
void tm_new(const char *path);
void tm_import(const char *part, const char *lib);
void tm_save_to(const char *path);
void tm_compress(const char *path);
void tm_def_ext(char *p, size_t n);
void tm_import_target(const char *part, char *dir, size_t nd, char *name, size_t nn);
void tm_import_to(const char *lib);
void tm_lib_dir(char *dir, size_t n);
void tm_lib_opened(void);                        /* cui_hooks.lib_opened of a front end with a Tool Manager */
void tm_import_start(char *dir, size_t nd, char *name, size_t nn);
void tm_open_init(void);
enum { TMK_NONE, TMK_INSERT, TMK_DELETE, TMK_C, TMK_V };
void tm_key(int L, int k, int ctrl);
void tm_escape(void);
void tm_click(int L, int i, int k, const int *idx, int n, int ctrl, int shift, int right);
void tm_dblclick(int L, int i);
void tm_item_text(const Tool *t, char *o, size_t n);
const char *tm_item_strip(int used, int large);
int tm_item_cell(const Tool *t);
enum { TMA_NONE, TMA_SEP, TMA_CREATE, TMA_EDIT, TMA_DELETE, TMA_DELUNUSED, TMA_COPY, TMA_PASTE, TMA_SAVETO, TMA_COMPRESS, TMA_REPORT, TMA_DREPORT,
       TMA_VIEW0 = 100, TMA_SORT0 = 200 };
typedef struct { int depth; const char *text; int act, en, checked, sub; } TmMItem;   /* sub: a cascade (1 View, 2 Arrange tools, 3 Import/export) */
int tm_menu_items(int L, TmMItem *it, int cap);
void tm_menu_act(int L, int act);
typedef struct { float x, y, w, h; } TmRect;
typedef struct { TmRect combo, bmp, used_lbl, view, pfa, lfa, filt, grp, rad[3], path, bnew, bbrw, bimp, up, down, plist, llist, plbl, llbl, ok, help; } TmLayout;
void tm_layout(float cw, float ch, float dx, float dy, TmLayout *Lo);
void tm_shown(int *part, int *lib, int *updown, int *dispmode);
void cui_tm_describe(const Tool *t, char *o, size_t n, int upper);   /* tl_make_description / CreateToolDescription (cui_optree.c) */
/* reports */
extern RLayout tlr; extern int show_tlr, tlr_new; extern char tlr_title[160];
void make_rstr(double v, char *b, size_t n, int places);
int ci_path(const char *win, char *out, size_t n);
int op_tool_index(int i);
void tool_report(void);                          /* the Toolpaths manager's Tool list... */
void tm_report(int L, int detailed);             /* the Tool Manager's Report... / Detailed report... */
void tlr_dump(void);
/* Renumber tools (opmanres 805) */
extern int rn_start, rn_inc, rn_len_on, rn_dia_on, show_rn, rn_new, rn_unused, rn_head, rn_lofs, rn_dofs;
extern char rn_txt[4][16];
void rn_open(void);
void rn_apply(void);
void rn_ok(void);
void rn_cancel(void);
void tm_dump(void);
int cui_tm_script(const char *a);
int cui_tool_show_step(const char *arg);         /* show:tm... / tnew / tw... / coolant / holder (both apps) */
int cui_rn_script(const char *st, const char *arg);   /* renum / rnset / rnok / rncancel / rndump / tlrdump / toolrpt */

/* ------------------------------------------------------------------------------------------------ Define Tool wizard (cui_toolwiz.c) */
extern Tool tedit; extern int tedit_index, tm_lib_tool_edit, tw_page;
extern TwState tws;
extern const char *const TW_TITLES[3];
void tedit_open(int index, const Tool *src);
void tedit_close(void);
void tw_cancel(void);                            /* the wizard's Cancel (also ends a Tool page EditTool) */
void tw_open_part(int index);
int tw_first_page(void);
const char *tw_title(void);
void tw_caption(char *cap, size_t n);
int tw_can_back(void);
int tw_can_next(void);
int tw_can_finish(void);
void tw_back(void);
void tw_next(void);
void tw_goto(int p);
void tw_pick_type(int type);
extern StdSize *tw_sizes; extern int tw_nsizes, tw_size_pick, tw_warn_row, tw_warn_off;
int tw_std_refresh(const Tool *t);
const char *tw_std_prompt(const Tool *t);
void tw_std_row_text(const Tool *t, int i, char *row, size_t n);
void tw_std_choose(int i);
void tw_warn_answer(int yes, int dont);
void tw_finish(void);
/* a part tool edited: dialog 10293 "Assembly Has Changed" when more than one op uses it (cui_toolwiz.c; Qt UpdateAssemblyDialog) */
extern int ua_pending, ua_choice, ua_offs, ua_index, otp_wait_edit;
extern Tool ua_tool;
void ua_answer(void);                             /* its OK with ua_choice: 0 update all ops, 1 a new assembly, 2 cancel */
void ua_done(int idx, int ok);
int tool_users(int num);
int tool_same_edit(const Tool *a, const Tool *b);
void tw_update_in_place(int idx, const Tool *t);
enum { TWP_GROUP, TWP_INT, TWP_NUM, TWP_COMBO, TWP_TEXT, TWP_BUTTON, TWP_CHECK };
typedef struct { int kind, id; const char *label; int col; const char *tip; } TwPRow;   /* col 0 Operation, 1 General + type panel */
int tw_materials(const char *const **items);
int tw_prop_rows(const Tool *t, TwPRow *o, int cap);
double tw_prop_get(const Tool *t, int id);
void tw_prop_text(const Tool *t, int id, int is_int, char *b, size_t n);
int tw_parse_num(const char *s, double *out);
int tw_parse_int(const char *s, long *out);
void tw_prop_set(Tool *t, int id, double dv);
int tw_prop_combo(const Tool *t, int id, const char *const **items, int *cur);
void tw_prop_set_combo(Tool *t, int id, int ns);
int tw_prop_check(const Tool *t, int id);
void tw_prop_set_check(Tool *t, int id, int on);
char *tw_prop_str(Tool *t, int id, size_t *cap);
void tw_prop_set_str(Tool *t, int id, const char *s);
typedef struct { int open; Tool *t; int style; } TwCool;
extern TwCool cool;
extern const char *const COOL_ONOFF[2], *const COOL_NAMES[3], *const COOL_CNAMES[10];
int coolant_is_open(void);
void coolant_dlg_open(Tool *t);
int cool_idx(int i);
int cool_enabled(int i);
void cool_set(int i, int ns);
void cool_ok(void);
void cool_cancel(void);
int cui_tw_show_step(const char *arg);
void tw_dump(void);
/* the Define Tool Geometry page's GAF frame (formats/toolmanager_ui.md 2.5a): toolbar controls in tooldefinepageview.baml order */
enum { TWG_LEVEL, TWG_SAVE_LEVEL, TWG_FILE, TWG_BREAK, TWG_RESET, TWG_RENDER, TWG_RENDER_MC, TWG_RENDER_IMP, TWG_SCALABLE, TWG_N };
extern const char *const TW_GAF_TIPS[TWG_N];
extern int tw_render_imported, tw_warn_break, tw_warn_break_off;
int tw_gaf_can(const Tool *t, int c);            /* Mastercam's CanExecute */
int tw_gaf_ported(int c);
int tw_gaf_enabled(const Tool *t, int c);        /* ours: CanExecute and ported */
void tw_gaf_click(int c);
void tw_gaf_break_link(void);
typedef struct { unsigned char part[4][3]; unsigned char bg0[3], bg1[3]; int gradient; } TwGafColors;   /* part: shank, shoulder, cutting, imported cutting */
void tw_gaf_colors(TwGafColors *c);
#define TW_GAF_SCALE_LEN 96.0
/* the custom tool profile (TMUI-5, cui_toolwiz.c; formats/toolmanager_ui.md 2.5a) */
#define TW_CUSTOM_ERR "Problem with custom geometry file or data. Check for gaps, overlaps, or blanked/hidden entities. "   /* InvalidTool_CustomToolProblemWithFileOrData (code 50) */
typedef struct { int num; char name[312]; int nents; } TwLevelRow;   /* SelectLevelDlg row: «Number», «Level Name», «# Entities» */
extern const char *tw_gaf_err, *tw_gaf_msg;
extern int tw_warn_import, tw_warn_import_off, tw_file_req, tw_level_req;
int tw_custom_profile(const Tool *t, TpSeg *s, int max);   /* LoadCustomToolProfile: the count or -1 (code 50) */
void tw_import_file(const char *path);                     /* the file the import's file dialog returned */
void tw_import_answer(int yes, int dont);                  /* the ImportingProfileOverwritingToolParametricData warning */
int tw_level_rows(TwLevelRow *r, int max);
void tw_save_level(int num, const char *name);             /* the «Select Level» dialog's OK (num 0: cancelled) */                    /* the scale bar's length in pixels: 12 h s, h = 8, ResScale 1 (CncGaf::GrIBeam) */
void tw_gaf_scale_text(double px_per_unit, int metric, char *num, size_t n, const char **units);
int tw_gaf_scale_black(const TwGafColors *c);
void tw_options_load(void);                      /* GeneralOptions.RenderImportedToolInWizard (toolmanager.options) */
void tw_options_save(void);

/* ================================================================================================ phase 8 */
#include "backplot.h"
#include "verify.h"
double cui_clock(void);                          /* seconds, monotonic (only differences are used: play, spin) */
/* a dialog template control (ribbonuires / mccadutilres / opmanres templates): id, class (0 static, 1 button, 2 edit, 3 list
   box, 4 up-down, 5 radio, 6 combo, 7 list view, 8 group box, 9 check box), x y w h in dialog units, text */
typedef struct { unsigned id; int cls, x, y, w, h; const char *text; } BsCtl;
/* Fillet to Surfaces / Plane: CFilSurfOptDlg, mccadres dialog 1111 (cui_srftrim.c), modal while filopt_open */
extern const BsCtl FILOPT_1111[];
extern int filopt_open, filopt_mode, filopt_upd, filopt_rect_saves; extern char filopt_text[64], filopt_errtip[160];
void filopt_begin_run(void); const int *filopt_app_opt(void); double filopt_app_jtol(void);
void filopt_show(int mode, int panel_trim); int filopt_enabled(unsigned id); int filopt_ctl_val(unsigned id);
void filopt_click(unsigned id); void filopt_edit(const char *t); void filopt_edit_done(void); void filopt_close(void);
void filopt_dump(void); int filopt_script(const char *arg);
extern const BsCtl NOTE_452[];                    /* the Note dialog's template (mccoreres 452; cui_draft_note.c) */

/* ------------------------------------------------------------------------------------------------ Backplot (cui_backplot.c) */
extern int bp_on; extern Backplot bpl; extern BpOptions bp_opt, bpo;
extern int bpo_open, bpo_use_verify; extern int *bpo_pick;
extern int bp_exp, bp_tab, bp_show_cs, bp_new, bp_playing, bp_speed_pos; extern double bp_last_adv, bp_exp_h;
extern char bp_cs_txt[4][32];
extern int bp_tr_grp_open, bp_tr_sel; extern char bp_tr_op_open[1024];
void bp_tree_init(void);
void bp_stop(void);
void bp_start(void);
void bp_toggle(int byte);
void bp_keys(int key);
void bp_sync_tool(void);
void bp_build_lines(void);
void bp_set_lines(void);
void bp_advance(void);
void bp_frame(void);                             /* one frame of the VCR bar: play, the drawn portion, the tool */
void bp_frame_still(void);                       /* the same without play (script steps) */
typedef struct { int id; float x; const char *img, *tip; } BpVcrBtn;   /* x < 0: from the right edge */
#define BP_NVCR 10
extern const BpVcrBtn BP_VCR[BP_NVCR];
int bp_vcr_checked(int id);
int bp_vcr_enabled(int id);
void bp_vcr(int id);
void bp_slider_seek(double f);
double bp_slider_pos(void);
double bp_stop_tick(int k);
void bp_cs_open(void);
void bp_cs_at_ops(int on);
void bp_cs_ok(void);
typedef struct { int id, byte; float x; const char *img, *tip; } BpTgl;
extern const BpTgl BP_TOGGLES[7];
int bp_tgl_enabled(int id);
void bp_tgl(int id);
void bp_row2(int id);
enum { BPE_BYTE, BPE_INT, BPE_REAL, BPE_OPAC };
void bpo_update(void);
void bp_options_open(void);
void bpo_ok(void);
void bpo_cancel(void);
void bpo_color_done(int c);
void bpo_edit_text(int kind, const void *val, char *s, size_t n);
int bpo_edit_commit(int kind, void *val, const char *s, double lo, double hi, char *clue, size_t nclue);   /* 1 = the ClueWnd shows clue */
void bpo_spin(double *g, int up);
enum { BPK_NONE, BPK_STATIC, BPK_FAST_T, BPK_FAST, BPK_ENDPTS, BPK_INTERP, BPK_INC_T, BPK_INC, BPK_CL_OP, BPK_CL_TL, BPK_FIT, BPK_HOME_L,
       BPK_CAXIS, BPK_HOME_M, BPK_SIMCC, BPK_SIMAX, BPK_SIMROT, BPK_CC_CTL, BPK_CC_RAD_T, BPK_CC_RAD, BPK_PLAIN, BPK_FLUTED, BPK_SHADED,
       BPK_T_COLOR, BPK_T_MAT, BPK_T_COL, BPK_T_MATL, BPK_AUTO, BPK_ASDEF, BPK_SPIN, BPK_H_COLOR, BPK_H_MAT, BPK_H_COL, BPK_H_MATL,
       BPK_OP_A, BPK_OP_I, BPK_LOOP_OP, BPK_LOOP_TC, BPK_C_RAPID, BPK_C_LIN, BPK_C_CW, BPK_C_CCW, BPK_USEVF, BPK_C_VF, BPK_VEC, BPK_C_VEC,
       BPK_VEC_T, BPK_VEC1, BPK_VEC2, BPK_VEC3, BPK_VECLEN, BPK_VLEN, BPK_OK, BPK_CANCEL, BPK_HELP };
typedef struct { char t; int key; float x, y, w, h, x2, x3; const char *text; } BpoCtl;
extern const BpoCtl BPO_CTLS[];
int bpo_edit_id(int key);
int bpo_on(int key);
int bpo_en(int key);
void bpo_click(int key);
void *bpo_val(int key, int *kind, double *lo, double *hi);
void bpo_select(int key);
typedef struct { int lvl, id, op, m0, m1, expandable, open, selected; char text[220]; } BpTreeRow;
int bp_tree_rows(BpTreeRow *out, int cap);
void bp_tree_toggle(const BpTreeRow *r);
void bp_tree_click(const BpTreeRow *r);
void bp_tree_expand_all(int on);
typedef struct { char t; int id; short x, y, w, h; const char *s; } BpCtl;   /* t: s static, e edit, g group, l line, c check, b bitmap */
extern const BpCtl BP_PG4000[], BP_PG4001[], BP_PG4002[], BP_PG4006[];
void bp_num(char *o, size_t n, double v);
void bp_time(char *o, size_t n, double s);
const char *bp_det_val(int id, char *b);
const BpCtl *bp_det_page(void);
int bp_info_refresh(void);
const char *bp_info_val(int id, char *b);
int bp_page_hidden(int id, int hide_cycle);
void bp_status_text(char *o, size_t n);
void bp_dump(void);
int cui_bp_script(const char *st, const char *arg);

/* ------------------------------------------------------------------------------------------------ Verify (cui_verify.c) */
extern int vf_on, vf_newwin, vf_playing, vf_pos, vf_dirty;
/* the Mastercam Simulator's player (formats/simulator.md 4): job modes (MachineSimulationPlayer SimulationParameters.JobType) */
enum { VF_RUN_NONE = 0, VF_RUN_PLAY = 1, VF_RUN_SINGLE_OP = 2, VF_RUN_FASTFORWARD = 3, VF_RUN_STEP = 4 };
/* stop condition bits (SimulationStateChangedEventArgs.StopCondition, the ones our motions can raise) */
enum { VF_STOP_OPCHANGE = 1, VF_STOP_TOOLCHANGE = 2, VF_STOP_XCHANGE = 4, VF_STOP_YCHANGE = 8, VF_STOP_ZCHANGE = 16, VF_STOP_COLLISION = 32 };
enum { VF_SPEED_MIN = 0, VF_SPEED_MAX = 20 };            /* UBVS.Regulator: base Regulator(0, 20, 10) */
enum { VF_KEY_HOME = 1001, VF_KEY_SPACE = 1002 };
#define VF_SETTINGS_FILE "MastercamSimulatorDefaults.xml"   /* McamPathInfo.XmlSettingsFileName */
#define VF_SCHEME_MAX 32                                 /* ours: the most Scheme colours read */
#define VF_CMP_MAX 30                                    /* CompareWindowViewModel StepsMaximum */
typedef struct {                                         /* mastercamsimulatordefaults.x (the keys we use) */
    int coll_holder, coll_shank, coll_shoulder, coll_flute;   /* VerifySettings Turning{Holder,Arbor,Shaft,Flute}CollCheck: the Collision Checking menu's Milling items */
    int lcoll_holder, lcoll_insert;                      /* LatheHolderCollCheck, LatheFluteCollCheck: its Turning items (LatheToolHolderCollCheck / LatheToolInserterCollCheck) */
    int stop_enabled, stop_opchange, stop_toolchange, stop_collision, stop_toolinsp, stop_dx, stop_dy, stop_dz;
    int speed;                                           /* PerformanceIndexVerification (0..20) */
    int tool_vis, stock_vis, initial_stock_vis, workpiece_vis, toolpath_vis, fixture_vis, wire_vis, gnomon_vis, axes_vis;
    /* fixture_vis: 0 CV_HIDE, 1 CV_SHOW, 2 CV_TRANSPARENT (the ribbon's three-state Fixtures box; RenderableMesh.Draw: alpha
       = FixtureVisAlpha only while CV_TRANSPARENT, else 1) */
    unsigned char stock_rgb[3], flute_rgb[3], holder_rgb[3], lins_rgb[3], lhold_rgb[3];   /* .. LatheInserterColor, LatheHolderColor */
    unsigned char fixture_rgb[3];                        /* RenderingSettings FixtureColor (#808080) */
    float tool_alpha, ltool_alpha, stock_alpha, istock_alpha;   /* RenderingSettings MillingToolAlpha / LatheToolAlpha / StockAlpha / InitialStockAlpha (0.5): used only at CV_TRANSPARENT (2) */
    unsigned char istock_rgb[3];                         /* RenderingSettings InitialStockColor (Goldenrod) */
    unsigned char workpiece_rgb[3]; float workpiece_alpha;   /* RenderingSettings WorkpieceColor (#BFBFBF), WorkpieceAlpha (0.5, at CV_TRANSPARENT) */
    float fixture_alpha;                                 /* RenderingSettings FixtureVisAlpha (0.5): used only while fixture_vis == 2 (CV_TRANSPARENT) */
    int precision, op_mode, tp_segment, show_rapid, show_points, focus, viewports;
    float line_width_scale;                              /* RenderingSettings LineWidthScale (1): glLineWidth of the edge lines */
    int show_edges, fast_rendering;                      /* VerifySettings ShowEdges (false; the Quality group's Show Edges), FastRendering (true; Turbo Mode) */
    int loop;                                            /* LoopSimulation (the player's, not in the file) */
    double stock_to_leave;                               /* CustomSettings StockToLeave (0) */
    int cmp_n; double cmp_end[VF_CMP_MAX]; unsigned char cmp_rgb[VF_CMP_MAX][3];   /* CustomSettings StockCompareColors (7) */
    int tol_metric;                                      /* CustomSettings ToleranceUnit: 0 Imperial (the default), 1 Metric */
    float coll_tol, holder_coll_tol;                     /* Tolerances CollisionTolerance (0.006), HolderCollisionTolerance (0): in ToleranceUnit's
                                                            units; VerificationHelper.UpdateParameters -> SetCollisionTolerance (slot 99:
                                                            flute, shaft, arbor) / SetHolderCollisionTolerance (107) */
    int color_loop;                                      /* CustomSettings IsColorLoop (false) */
    int loop_by_tool;                                    /* CustomSettings drawMode: 0 Operation (the default), 1 Toolnumber */
    int scheme_n; unsigned char scheme_rgb[VF_SCHEME_MAX][3];   /* CustomSettings Scheme (12 colours; [0] Yellow = the cut colour) */
    char source[1100];                                   /* the file read, or "built-in" */
} VfSimSettings;
extern VfSimSettings vf_set; extern int vf_run, vf_last_stop;
/* Backplot/Verify Options (cui_vfopts.c, formats/simulator.md 15): mcverify's verifyVars as stored (verify.conf), the Stock page, the Fixtures page */
typedef struct { int src; char mcx[260]; int shape, solid, smop; char stl[260]; double mn[3], mx[3], mg[3]; int axis; double dia; int center; double tol[3][2]; int use; } VfoVars;
typedef struct { int use_setup, shape; double v[9]; int axis; double dia; int center, solid; char file[260]; int smop, cc; double tol[3]; int sm_ids[64], nsm; } VfoStock;
typedef struct { int level, checked; char name[0x134]; } VfoRow;
typedef struct { int on, on_was, kind; char file[260]; VfoRow *rows; int nrows; int32_t *ids; int nsel; } VfoFix;
enum { VFO_PICK_C1 = 1, VFO_PICK_C2, VFO_PICK_SOLID, VFO_PICK_FIX };
extern const BsCtl VFO_10455[], VFO_25615[], VFO_25616[];
extern VfoVars vfo_vars; extern VfoStock vfs; extern VfoFix vff; extern int vfo_open, vfo_page, vfo_pick, verify_cc_in_control;
int vfo_vars_load(void); int vfo_use_options(void);
void vfo_start(void); void vfo_ok(void); void vfo_cancel(void);
int vfo_en(unsigned id); int vfo_checked(unsigned id); int vfo_radio(void); void vfo_click(unsigned id);
double *vfo_edit_val(unsigned id, double *lo, double *hi); int vfo_edit_set(unsigned id, const char *s); void vfo_edit_text(unsigned id, char *o, size_t n);
void vfo_sm_label(int k, char *o, size_t n); int vfo_sm_cur(void); void vfo_sm_select(int k);
void vfo_pick_point(const double p[3]); void vfo_pick_solid(int si); void vfo_pick_escape(void); void vfo_pick_enter(void);
void vff_click(unsigned id); void vff_row_check(int k, int on); int vff_selected(int32_t idn); void vff_toggle(int32_t idn); void vff_pick_at(int ent, int solid); void vff_select_done(void);
const char *vfo_stock(int *shape, double box[6], double **tri, int *nt, int *smop);
int vfo_cyl_stock(double dia, int ax, int centred, double box[6], double **tri);   /* mcverify's cylinder -> machsim's mesh */
int vfo_solid_stock_tris(int idn, double **out, int *occ); double vfo_solid_stock_tol(void); extern int vfo_stock_occ;   /* MW-SOLID: OCCT's stock mesh */
int vfo_fixtures(int *list, int max, int *n, char *file, size_t fn);
int vfo_solid_tris(int idn, double **out); int vfo_stl_tris(const char *path, double **out); double vfo_workpiece_tol(void); double vfo_stl_tol(void);
int vf_workpiece_set(void);                             /* IsWorkpieceSet: the session sent a workpiece (cui_verify.c vf_wp_build) */
int cui_vfo_script(const char *st, const char *arg);
int vf_scan_extents(double box[6]); int vf_setup_box(double box[6]);   /* cui_verify.c: the toolpaths' extents, the Stock Setup's box */
void vf_settings_load(void);
int vf_settings_read(const char *path);                  /* "Read from Defaults": 1 = read */
void vf_apply_visibility(void);
int vf_set_named(const char *name_eq_value);
void vf_job(int mode);
void vf_prev_op(void);
void vf_slider_set(int v);
typedef struct { int end; unsigned char fg[3], bg[3]; } VfBarSeg;   /* a ColorInterval of the position bar: last move (0-based), colour, its light shade */
int vf_bar(VfBarSeg *seg, int max, int *value);         /* the position bar (UpdateOperationSlider); *VALUE = SimulationProgressValue */
double vf_moves_per_second(void); double vf_frames_per_second(void);
#define VF_MI_N 32
int vf_moveinfo(char out[][2][128]);                     /* the Move List rows (label, value) */
extern VF *vf; extern NcMotion *vfm; extern int vfnm;
extern NcFrame *vfr; extern int vfrn;                    /* the motions' tool planes */
typedef struct { int from, to; char move[48], what[160]; } VfCollRow;   /* a Collision Report row */
int vf_coll_rows(VfCollRow *row, int max);
void vf_coll_goto(int r);
void vf_coll_changed(void);
/* the Precision slider (ubvs MainWindowViewModel.PrecisionIndex): 0..10; asks to reset a started simulation; 0 = refused */
int vf_precision_set(int idx);
void vf_notes(char *o, size_t n);                        /* what the run does not check / approximates ("" = nothing) */
extern char vf_stock_text[300];                         /* which stock is cut (the status line) */
extern char vf_warning[8192];                            /* what this Verify session does not cut and why ("" = nothing): shown as long as the window is open */
void vf_seek(int target);
void vf_push_mesh(void);
void vf_stop(void);
int vf_stockmodel_op(void); void vf_stockmodel_view(void);
void vf_start(void);
void vf_advance(void);
void vf_sync_tool(void);
void vf_frame(void);
void vf_frame_still(void);
typedef struct { float x; const char *img, *tip; int id; } VfBtn;
extern const VfBtn VF_BTNS[8];
void vf_btn(int id);
void vf_keys(int key);
void vf_slider_seek(double f);
double vf_slider_pos(void);
int vf_status(char *l1, size_t n1, char *l2, size_t n2);
void vf_dump(void);
int cui_vf_script(const char *st, const char *arg);
/* the Simulator's Compare tool window (twStockCompare; formats/simulator.md 8) */
enum { VF_CMP_BROWSE = 0, VF_CMP_WORKPIECE = 1, VF_CMP_STL = 2 };
typedef struct { int kind; char path[1100]; } VfCmpItem;
extern int vf_cmp_open, vf_cmp_nitems, vf_cmp_sel, vf_cmp_need_refresh, vf_cmp_applied;
extern VfCmpItem vf_cmp_items[16];
void vf_cmp_show(int on);                                /* ShowStockCompare */
int vf_cmp_select(int i);                                /* a combo item (not Browse); 1 = target set */
int vf_cmp_add_stl(const char *path);                    /* Browse... -> the chosen file; 0 = unreadable */
int vf_cmp_can_refresh(void);
void vf_cmp_refresh(void);                               /* RefreshCommand */
void vf_cmp_set_stl(double v);                           /* StockToLeave */
void vf_cmp_options(double tol);                         /* the Compare window's OK (Tolerance) */
void vf_cmp_set_value(int row, int start, double v);     /* the grid's Start / End of a row (row 0 = the top = the last item) */
void vf_cmp_set_color(int row, const unsigned char rgb[3]);
void vf_cmp_row(int row, char *start, size_t ns, char *end, size_t ne, unsigned char rgb[3]);
void vf_cmp_dump(void);

/* ------------------------------------------------------------------------------------------------ Analyze + pickers (cui_analyze.c) */
extern int cdlg_open, cdlg_new, cdlg_cur, cdlg_prev, cdlg_select_ok, cdlg_picking; extern char cdlg_txt[8];
void color_dialog(int cur, int allow_select, void (*done)(int));
void color_dialog_pick_ent(int e);
void cdlg_commit(void);
void cdlg_click(int i);
void cdlg_select(void);
void cdlg_close(int ok);
extern int ldlg_open, ldlg_new, ldlg_cur, ldlg_radio, ldlg_lo, ldlg_hi, ldlg_picking; extern char ldlg_txt[16], ldlg_lo_t[16], ldlg_hi_t[16];
void level_dialog(int cur, void (*done)(int));
void level_dialog_pick_ent(int e);
int ldlg_rows(int *rows, int cap);
void level_list_state(void);
long level_ent_count(int level);
void level_name_split(int level, char *name, size_t nn, char *set, size_t ns);
int  level_list_rows(int radio, int pick, int *rows, int cap);
int  level_mgr_set_main(const char *txt);
int  level_mgr_dblclick(int level);
void level_mgr_rename(int level, const char *txt);
void ldlg_click(int level);
void ldlg_commit(void);
void ldlg_range_commit(int hi);
void ldlg_select(void);
void ldlg_close(int ok);
extern const BsCtl LDLG_563[], CDLG_593[];
extern const BsCtl CLDLG_516[], ADLG_192[];       /* Change Levels 129 x 175, Attributes 129 x 324 (cui_attr.c) */
extern const BsCtl AZ_1073[], AZ_1080[], AZ_6470[], AZ_6494[];
extern int az_sol;                                 /* the part solid of Analyze's solid dialog (6494), -1 none */
void az_start_solid(int i);
void analyze_dblclick(int e, int sol);             /* a double-click in the graphics window, no command running */
extern int az_list[512], az_n, az_i, az_ent, az_pick, az_changed, az_open_new, analyze_pick;
#define AZ_NIDS 30
extern char az_txt[AZ_NIDS][260]; extern const int AZ_IDS[AZ_NIDS];
int az_slot(int id);
void az_fill(void);
void az_apply(void);
void az_close(int commit);
void az_step(int dir);
void az_start(int picked);
void analyze_start(void);
int analyze_pick_ent(int e);
void az_propagate(void);
void az_autocursor_pick(double x, double y, double z);
const BsCtl *az_template(int *n, int *hdlg, const char **title);
int az_single(void);
int az_hidden(int id);
int az_ctl_dy_px(const BsCtl *k);   /* slot 118: the control's move in px (one entity) */
int az_dlg_dh_px(void);                 /* slot 118: the window's height change in px */
int az_readonly(int id);
int az_button_bmp(int id, const char **mod);
int az_static_bmp(const char *text, const char **mod);
int az_live(int id);
void az_act(int act);
void az_dump(void);
int cui_az_script(const char *st, const char *arg);

/* ------------------------------------------------------------------------------------------------ Analyze measuring commands (cui_anmeas.c) */
/* Home > Analyze > Distance (AnalyzeBtwnPtStart, CAnalyzeDistance dialog 6479; formats/analyze_measure.md) */
enum { AN_DIST = 1, AN_POS, AN_AREA, AN_ANGLE };
extern int an_cmd, an_phase, an_dlg, an_dlg_new, an_gen;
extern int an_dist_frac_prec, an_dist_dec_prec, an_dist_units;   /* config 29000 / 29001 / 29002 */
extern char an_txt[16][64];
extern const BsCtl AN_6479[], AN_6478[];
const BsCtl *an_template(const char **title, int *w, int *h);   /* the dialog of the command (6479 / 6478) */
void an_pos_start(void);
void an_config_item(int key, int v);
void an_fmt_len(char *o, size_t n, double v, int p);   /* FUN_18007e840: a length (p 1) / area (p 2) in the Units combo's unit */
void an_dist_start(void);
void an_end(void);
const char *an_pick(int e, double t, const double p[3]);   /* a pick: entity e (>= 0, pick parameter t) or position p; a message = refused */
int an_slot(unsigned id);
int an_readonly(unsigned id);
void an_edit(unsigned id, const char *text);
int an_combo(unsigned id, const char **items, int cap, int *sel);
void an_combo_set(unsigned id, int sel);
void an_ok(void);
void an_overlay(float **v, int *n, int *cap);
void an_dump(void);
int cui_an_script(const char *st, const char *arg);
const char *an_button(unsigned id);          /* a dialog button other than OK / Help: a message = refused */
int an_button_enabled(unsigned id);
/* Home > Analyze > 2D Area (cui_anarea.c; Analyze2dAreaStart -> mccadutil FUN_180088f00, CAnalyze2dArea dialog 6502) */
extern int an_chaining;                          /* its chain_it runs (geo_chaining with this set) */
extern const BsCtl AN_6502[]; extern const unsigned AN_EDITS_AREA[10];
void an_area_start(void);
void an_chains_done(void);                       /* geo_chains_done while an_chaining */
void an_chain_end(void);                         /* chain_it cancelled while an_chaining (from geo_end) */
void an_area_end(void);
void an_area_edit(unsigned id, const char *text, int enter);
void an_area_recompute(void);
void an_area_cg_point(void);
void an_area_write(FILE *o);
void an_area_overlay(float **v, int *n, int *cap);
int an_area_case_file(const char *in, const char *out);
/* Home > Analyze > Angle (cui_anangle.c; AnalyzeAngleStart -> mccadutil FUN_180089010, CAnalyzeAngle dialog 6496) */
extern const BsCtl AN_6496[]; extern const unsigned AN_EDITS_ANGLE[3];
void an_angle_start(void);
void an_angle_end(void);
int an_angle_wants_pos(void);                    /* 3 Points: positions, else lines */
int an_angle_pick(int e, double t, const double *p);   /* 1 taken, 0 refused (MessageBeep) */
int an_angle_radio(unsigned id);
int an_angle_checked(unsigned id);
int an_angle_enabled(unsigned id);
void an_angle_overlay(float **v, int *n, int *cap);
void an_angle_dump(void);
int an_angle_case_file(const char *in, const char *out);   /* agcase: GetMatrixFrom2lines's oracle cases */
int an_radio(unsigned id);                       /* a dialog radio clicked (Angle's 1285 / 1286 / 1315 / 1316) */
int an_checked(unsigned id);
int an_enabled(unsigned id);                     /* an edit's EnableWindow */

/* ------------------------------------------------------------------------------------------------ Edit Common Parameters (cui_ecp.c) */
#include "cam_fileop.h"
enum { EF_TOOL, EF_HEAD, EF_FEED, EF_PLUNGE, EF_LOFS, EF_DOFS, EF_RRATE, EF_RPM, EF_CLR, EF_RET, EF_FP, EF_TOP, EF_DEP, EF_N };
enum { ECK_RAPID = 100, ECK_FTC, ECK_BATCH, ECK_DIR, ECK_TOOLSEL };
enum { ECC_CLR_USE = 1, ECC_CLR_WHEN, ECC_CLR_INC, ECC_RET_USE, ECC_RET_INC, ECC_FP_INC, ECC_TOP_INC, ECC_DEP_INC, ECC_RAPID, ECC_FTC, ECC_BATCH, ECC_DIR };
enum { ECR_STATIC, ECR_GROUP, ECR_CHECK, ECR_EDIT, ECR_COMBO, ECR_BTN, ECR_LIST };
typedef struct { unsigned id; int role, f, x, y, w, h; const char *text; } EcpCtl;   /* f: field / ECK_ / ECC_ (-1 = greyed, not done) */
extern const EcpCtl ECP_243[];
extern int show_ecp, ecp_new, ecp_list, ecp_tool, ecp_on_toolsel;
extern CamCommonEdit ecp; extern char ecp_txt[EF_N][32];
extern const char *const ECP_USE_S[3], *const ECP_WHEN_S[3], *const ECP_AI_S[3], *const ECP_RAPID_S[2], *const ECP_FTC_S[2], *const ECP_BATCH_S[2], *const ECP_DIR_S[2];
void ecp_real_str(char *b, size_t n, double v);
void mcreal_text(char *b, size_t n, double v, int places);   /* an MCReal edit's text: make_mcreal_str, trailing zeros cut (cui_ecp.c) */
int ecp_is_long(int k);
void ecp_open(void);
void ecp_propagate(int i);
int *ecp_on_ptr(int k);
int *ecp_check_ptr(int f);
int ecp_valid(void);
void ecp_apply(void);
void ecp_ok(void);
void ecp_cancel(void);
void ecp_all(int on);
int ecp_combo(int c, const char *const **items, int **val, int **on);
void ecp_op_row(int i, char *t, size_t n);
extern TmColSet ecp_cs[3];                       /* N13-32: the tool list 395's CMillToolListCtrl column sets (cui_ecp.c) */
void ecp_sortlist(int c);                        /* LVN_COLUMNCLICK on 395: 0x180143b10 -> SortList(c) */
int ecp_tool_cols(int *cols, int *w);            /* its visible columns >= 2 in order and their widths */
int ecp_tool_rows(int *idx, int cap);            /* the part tools in its order */
void ecp_button(int id);
void ecp_dump(void);
int cui_ecp_script(const char *st, const char *arg);
/* the new Lathe Face command + its dialog (cui_lface.c; mclathe lathe_face 0x1801a3290, templates 3911 / 5361; formats/lathe.md 8) */
enum { LFR_STATIC = 1, LFR_GROUP, LFR_LIST, LFR_NA, LFR_NA_CHECK, LFR_NA_RADIO, LFR_NA_COMBO, LFR_I32, LFR_I16, LFR_F64, LFR_FEED, LFR_FEEDU,
       LFR_FFEEDU, LFR_RPM, LFR_CSS, LFR_RPMR, LFR_CHECK, LFR_COMMENT, LFR_SRCRADIO, LFR_BTN, LFR_FINZ, LFR_ROUGH, LFR_FINISH, LFR_AWAY,
       LFR_COMBO_DIR, LFR_COMBO_ROLL, LFR_COMBO_CTYPE /* 852: the compensation type (op +0x568) */,
       /* the Finish sheet (formats/finish_dialog_fields.tsv): signed reals, the finish direction / 3-item comp direction combos, a sub-dialog
          button, a greyed long edit, the Plunge Cut Parameters dialog's controls (page 2) */
       LFR_F64N, LFR_COMBO_FDIR, LFR_COMBO_DIR3, LFR_SUB, LFR_NA_I32, LFR_PLG_MODE, LFR_PLG_START, LFR_PLG_FCHK, LFR_PLG_BCHK, LFR_PLG_FANG,
       LFR_PLG_BANG, LFR_PLG_OK, LFR_PLG_CANCEL,
       /* the Drill sheet (formats/drill_dialog_fields.tsv): the Drill page 2453 (page 1: its edits, abs / inc radios, checks, the cycle combo,
          the labels / pick buttons whose text is the post text of the cycle) and the custom parameters page 2471 (page 2: check + 10 edits) */
       LFR_DRL_EDIT, LFR_DRL_RADIO, LFR_DRL_CHECK, LFR_DRL_COMBO, LFR_DRL_TEXT, LFR_DRL_PICK, LFR_DCU_CHECK, LFR_DCU_EDIT, LFR_DCU_TEXT,
       /* the Rough sheet (formats/rough_dialog_fields.tsv): a static whose text the page sets (UpdateDialogText), a real edit with its MCReal
          range by control id, the depth cuts radios, the cutting method / rough direction combos, the rough angle (degrees), the tool page's
          plunge feed row (check, edit, unit radios) */
       LFR_DSTATIC, LFR_RREAL, LFR_DEPTHRB, LFR_COMBO_METHOD, LFR_COMBO_RDIR, LFR_ANGLE, LFR_PFEEDCHK, LFR_PFEED, LFR_PFEEDU,
       /* the Cutoff sheet (formats/cutoff_dialog_fields.tsv): the Cutoff Properties page 2462's edits, checks, radio groups, combos (comp
          direction / roll) and its greyed buttons (point picks / sub-dialogs NOT DECODED or NOT PORTED) */
       LFR_CUT_EDIT, LFR_CUT_CHECK, LFR_CUT_RADIO, LFR_CUT_COMBO, LFR_CUT_BTN,
       /* the Thread sheet (formats/thread_dialog_fields.tsv): the Thread shape page 2457 (page 1) and the Thread cut page 2458 (page 2): real / int
          edits, checks, radio groups, combos, buttons (a picture / sub-dialog / pick: greyed) and statics whose text the page sets */
       LFR_THR_EDIT, LFR_THR_INT, LFR_THR_CHECK, LFR_THR_RADIO, LFR_THR_COMBO, LFR_THR_BTN, LFR_THR_TEXT,
       /* the Groove sheet (formats/groove_{shape,rough,finish}_dialog_fields.tsv; pages 1 / 2 / 3) and the Grooving Options dialog (LF_GRVOPT):
          real / short / long edits, checks, radio groups, combos, buttons, a group box whose text the page sets */
       LFR_GRV_EDIT, LFR_GRV_SHORT, LFR_GRV_LONG, LFR_GRV_CHECK, LFR_GRV_RADIO, LFR_GRV_COMBO, LFR_GRV_BTN, LFR_GRV_TEXT,
       LFR_LTL_CHECK, LFR_LTL_BTN };   /* the tool page: Show library tools 2229 / the filter check 276; Select library tool 1755 (cui_ltoollib.inc) */
typedef struct { int page; unsigned id; int role; uint32_t off; int x, y, w, h; const char *text; } LfCtl;   /* page 0 tool (3911), 1 Face (5361) */
extern const LfCtl LF_CTLS[], LF_CTLS_FIN[], LF_CTLS_RGH[];   /* Face (3911 / 5361); Finish (2452 / 2454 / 2456 as page 2); Rough (2505 / 2455 / 2456) */
void lrough_open(void);                           /* the Rough command: lathe_rough 0x1801a3d80 (checks, the lathe chaining type 1, then the sheet) */
int lrough_can_start(char *why, size_t n);
int lface_ctl_visible(const LfCtl *c);            /* 0 = the control is hidden (ShowWindow SW_HIDE / not WS_VISIBLE) */
void lface_cancel_btn(void);                      /* the sheet's Cancel / close box (lface_cancel + lrough's "Error making toolpath.") */
void lop_prompt(void);                            /* the lathe chaining's prompt by its state (RunLatheChainDlg; Rough) into chain_prompt */
extern int lface_opcode, lface_sub;               /* the op the sheet makes (0x42 / 0x3d); 2 = the Plunge Cut Parameters dialog is up */
/* the Tool Selection dialog (mclathe CLatheToolSelectDlg 2542; cui_ltoollib.inc, formats/lathe_tool_library.md 2.5) */
/* a lathe tool's list picture (MakeBitmap 0x180180bc0): closed polygons in pixels of a SIZE square, holder H then insert I with their colours, the tick */
typedef struct { int size, nh, ni, tick, h[100][2], i[100][2], t[3][2]; float hc[3], ic[3]; } LtlPicture;
void ltl_row_picture(int row, LtlPicture *o); void lts_row_picture(int row, LtlPicture *o);
extern int lts_show, lts_row;
int lts_rows(void); void lts_cell(int row, int col, char *t, size_t n); const char *lts_col_name(int col); const char *lts_library(void);
int lts_filter_on(void); void lts_set_filter(int on); void lts_set_library(const char *path); void lts_pick(int row); int lts_ok(void); void lts_cancel(void);
void ltl_project_write(FILE *f); int ltl_project_read(const char *line);   /* the project's LTOOL / LTH lines */
const char *lface_unit_label(const LfCtl *c);     /* a tool page control's text: the feed unit radios follow the part's units */
const LfCtl *lface_ctls(void);                    /* the table of lface_opcode */
const LfCtl *lface_ctls_of(int opcode);           /* the table of OPCODE (0x42 / 0x3d / 0x40) */
void lcutoff_open(void);                          /* the Cutoff command: lathe_cutoff 0x1801a2a20 (checks, InitOperation, CLCutoffTp::lcutoff: the cut point pick, the sheet) */
int lcutoff_can_start(char *why, size_t n);
extern int lco_pick;                              /* 1 = the Cutoff command waits for its cut point (get_cutoff_boundary: point_proc_assoc, prompt 4712) */
void lco_click(double x, double y, double z);     /* a click while lco_pick (the world point; the AutoCursor runs here) */
void lco_escape(void);                            /* Esc while lco_pick: no point -> no op (lcutoff's *ok = 0) */
int lco_command(int same);                        /* a command starts while lco_pick 1: SAME (Cutoff) beeps, 1 = not run; another ends the pick as Esc (FUZZ-F18) */
/* a command while a function waits in get_event (cui_ftgate.c: RunPump / FUN_180236950; the INLINE flags from <config dir>/ui/ft_inline.tsv) */
int ft_flags(const char *ft);                     /* -2 no table, -1 not in it, else 1 INLINE | 2 INTERRUPT_INLINE | 4 NOTASK | 8 HIDDEN */
int ft_table_loaded(void);
const char *ft_toolpath_entry(const char *fname);  /* a gallery item's toolpath command (FCAT "... Toolpaths", FNAME), NULL = none */
int cui_windows_suspended(void);                  /* AreWindowsSuspended: a dialog hidden by AfxSuspendWindow for a pick (our states) */
int ft_waiting(void);                             /* a function of cui_ftgate.c's list waits, or windows are suspended / locked down */
int ft_command(const char *ft, int ui_susp);      /* the command FT starts: 1 = run it now (the waiting function ended first), 0 = dropped (beep / 3848) */
void lgroove_open(void);                          /* the Groove command: lathe_groove 0x1801a3530 (checks, InitOperation, Grooving Options, the chaining, the sheet) */
int lgroove_can_start(char *why, size_t n);
extern int lgo_show;                              /* the Grooving Options dialog (2476) is up */
extern const LfCtl LF_GRVOPT[];                   /* its controls (page 0) */
int lgo_enabled(const LfCtl *c); int lgo_checked(const LfCtl *c); int lgo_set(const LfCtl *c, const char *val); void lgo_close(void); void lgo_dump(void);
void lthread_open(void);                          /* the Thread command: lathe_thread 0x1801a44d0 (checks, InitOperation, CLThreadTp::lthread: the sheet) */
int lthread_can_start(char *why, size_t n);
void ldrill_open(void);                           /* the Drill command: lathe_drill 0x1801a2b70 (checks, InitOperation, CLDrillTp::ldrill: the sheet) */
int ldrill_can_start(char *why, size_t n);
int lface_npages(void);                           /* the sheet's tabs (2, Drill 3) */
void lface_tab_text(int pg, char *t, size_t n);   /* tab PG's text (the Drill sheet's follow the cycle: CLTpSheet::InitTabPages / OnSelchangeCycleCombo) */
void lfinish_open(void);                          /* the Finish command: lathe_finish 0x1801a33e0 (checks, the lathe chaining, then the sheet) */
int lfinish_can_start(char *why, size_t n);
extern int lop_chaining;                          /* the lathe chaining runs (geo_chaining with this set): the opcode */
void lop_chains_done(void);                       /* the Chaining dialog's OK while lop_chaining (from geo_chains_done) */
void lop_chain_end(void);                         /* chain_it cancelled while lop_chaining (from geo_end) */
extern int show_lface, lface_page;
int lface_can_start(char *why, size_t n);
void lface_open_stored(int index); int lface_stored(void); int lface_stored_index(void);   /* the sheet on an op that exists (cui_lstored.inc) */
void lface_open(void); void lface_cancel(void); int lface_ok(void); void lface_set_page(int pg); void lface_pick_tool(int row);
int lface_tool_rows(void); int lface_tool_row(void); void lface_tool_cell(int row, int col, char *t, size_t n); const char *lface_tool_col_name(int col);
int lface_ctl_enabled(const LfCtl *c); int lface_ctl_checked(const LfCtl *c); void lface_ctl_text(const LfCtl *c, char *t, size_t n);
int lcut_ctl_y(const LfCtl *c); int lcut_ctl_visible(const LfCtl *c);   /* the Cutoff Chamfer dialog: the y (du) a control is shown at (SwapRadius on spindle 1) */
int lface_combo(const LfCtl *c, const char *const **items); int lface_combo_index(const LfCtl *c); int lface_ctl_set(const LfCtl *c, const char *val);
void lface_dump(void);
int lface_ctl_italic(const LfCtl *c);
/* the dialogs of the lathe sheet's buttons (cui_lsub.inc): KIND 'G' group, 'S' static, 'B' button, 'C' check, 'R' radio, 'E' edit, 'L' drop list, 'V' report list, 'T' the tab
   control, 'D' the dial (not drawn); PAGE the child page (Lead In/Out: 2497 / 2498); X .. H dialog units */
typedef struct { int id; char kind; int page; short x, y, w, h; const char *text; } LsubCtl;
extern int lsub_show, lsub_page;
const char *lsub_title(void); const LsubCtl *lsub_ctls(int *w, int *h); int lsub_tab_text(int tab, char *t, size_t n);
int lsub_visible(const LsubCtl *c); int lsub_enabled(const LsubCtl *c); int lsub_checked(const LsubCtl *c); void lsub_text(const LsubCtl *c, char *t, size_t n);
int lsub_list_rows(const LsubCtl *c); int lsub_list_cols(const LsubCtl *c); int lsub_list_cur(const LsubCtl *c); void lsub_list_text(const LsubCtl *c, int row, int col, char *t, size_t n);   /* ROW -1 = the column's title */
int lsub_combo(const LsubCtl *c, const char **it, int *cur); int lsub_set(const LsubCtl *c, const char *val);
void lsub_cancel(void);
extern int cui_script_check;            /* scripts: the check box state message_check answers with (step lfwarncheck:0|1) */   /* the field is shown in italics (a machine check changed it, L-12) */
int cui_lface_script(const char *st, const char *arg);

/* ------------------------------------------------------------------------------------------------ misc (cui_misc.c) */
extern int show_gridset; extern char gs_txt[5][32]; extern int gs_inited;
typedef struct { unsigned id; char t; int x, y, w, h, k; const char *text; } GsCtl;   /* t: g group, s static, e edit (k = field), r radio (k = snap mode), b button */
extern const GsCtl GS_1589[];
double *gs_field(int k);
void gs_fill(void);
void gs_edit(int k);
void gs_close(void);
typedef struct { int act; char title[64], l[2][64], v[2][270]; int nf; } AskBox;
extern AskBox ask;
void ask_open(int act, const char *title, const char *l1, const char *v1, const char *l2, const char *v2);
void ask_ok(void);
void ask_end(int commit);
void grp_rename_begin(void);
int grp_renaming(int group);
int op_rename_begin(int i);                      /* the label edit of op I starts (OnBeginlabeledit): ask.v[0] = its comment; 0 = refused */
int op_renaming(void);                           /* the op being renamed, -1 = none */
void op_set_comment(int i, const char *s);       /* OnEndlabeledit: the op's comment (record 0x6e, at most 0x77 bytes), part modified */
typedef struct { int type, level, color; V3 a, b, c; double r, a0, sw; int vw; double vm[9];
                 uint8_t *srec, *brec; uint32_t sn, bn; int blevel, bcolor;
                 int src; uint8_t *drec; int dslot[4][2], dbase; } Clip;   /* vw / vm: a view arc's view (Ent.vw); srec: a surface's record, brec: its base's (trimmed / offset);
                                                     src: the entity copied (the old eptr of the paste's old -> new map, ours: an index); drec: a dimension's
                                                     record (0x810), dslot / dbase: the entities its aPoint slots / ordinate base name (-1 none; cui_dim.c) */
extern int nclip, paste_pending;
int copy_selected(void);
void paste_clip(void);
void edit_copy(void);
void edit_cut(void);
void edit_paste(void);
extern int zoom_window, zw_active, show_help, show_about, want_print, show_info;
void zoom_window_start(void);
void zoom_window_done(float x0, float y0, float x1, float y1, int vw, int vh);
extern const char *const ABOUT_TEXT;
void print_path(char *out, size_t n);
void print_done(const char *out, int ok);
void cui_cross_cursor(unsigned char data[128], unsigned char mask[128]);
const char *gal_tip(const char *key);
extern const BsCtl BS_105[], BS_107[], BS_111[], BS_115[], BS_129[], BS_130[], BS_140[];
enum { BS_CMD_NONE, BS_CMD_NEW, BS_CMD_SAVE, BS_CMD_CONFIG };
typedef struct { const char *text; int page; int icon; int cmd; } BsItem;
#define BS_NITEMS 15
extern const BsItem BS_ITEMS[BS_NITEMS];
int bs_count(const BsCtl *c);
const BsCtl *bs_page_ctls(int page, int *n);
int bs_live(int page, int id);
typedef struct { unsigned id; const char *t; } BsInfoVal;
int bs_info_values(BsInfoVal *v, int cap);
void misc_dump(void);
int cui_qat_load(char fn[16][64]);
int cui_misc_script(const char *st, const char *arg, int vw, int vh);   /* vw / vh = the graphics view (zoomwin) */

/* ------------------------------------------------------------------------------------------------ Stock Setup (cui_stock.c) */
/* Machine Group Properties > Stock Setup = mastercam.dll CGroupPg3, opmanres dialog 1590; the model is McamFile's stock_*
   fields (group_pg3 = op_group +0x1228). Roles: STR_GROUP group box, STR_GROUPCHK check box drawn as a group title, ... */
enum { STR_GROUP, STR_GROUPCHK, STR_RADIO, STR_CHECK, STR_BUTTON, STR_BMPBTN, STR_EDIT, STR_STATIC, STR_COMBO, STR_PICTURE, STR_CORNER, STR_HIDDEN,
       STR_EDITML, STR_LABEL, STR_ETCH };   /* + multi-line edit, a static showing a value (sh_text), an etched line (Files page) */
enum { ST_PICK_ORIGIN = 1, ST_PICK_C1, ST_PICK_C2, ST_PICK_BBOX, ST_PICK_SOLID, ST_PICK_PLANE, ST_PICK_LCOMP, ST_PICK_LCENT, ST_PICK_LVIEW };   /* the sheet is hidden meanwhile: BBOX the Bounding
                                                                      Box panel runs, SOLID the solid pick (528), PLANE the Plane Selection (960) */
typedef struct { unsigned id; int role, x, y, w, h; const char *text; } StCtl;
typedef struct { int shape, disp, fit, shaded, axis, center, mtree, corner, mask, solid;
                 double org[3], size[3], c1[3]; char org_t[3][32], size_t_[3][32], plane[64], file[0x104]; } StPage;
extern const StCtl ST_1590[]; extern const char *const ST_SHEET_TITLE; extern const char *const ST_TABS[3];
extern int show_stock_setup, st_page, st_pick, st_q2d, st_browse, cfg_stock_color, cfg_constr_3d;
#define cfg_curve_chord (mc_systol.curve_chord_dev)   /* 1006 Curve chordal deviation (McSysTol) */
extern StPage stp;
int stock_supported(void);
int stock_ok(void);
void stock_box(double lo[3], double hi[3]);
void stock_calc_lines(double L[12][6]);
int stock_display_lines(double L[12][6]);
int stock_top(double *z);
int stock_facing_box(double box[4], double *ztop);
int stock_facing_circle(double c[3], double *ztop);     /* cylinder along the Tplane axis: centre x, y and radius */
int stock_display_circles(double C[2][3], double *r, double M[9]);   /* cylinder end circles: centres (axis view), radius, view matrix */
int stock_axis_view(int axis, double M[9]);
void stock_calc_store(void);                             /* stock_calc_geom: F.stock_lines (+ the cylinder's end circles) */
void stock_w2v(const double w[3], double v[3]);          /* world -> the stock plane's view (world_to_view(p - origin)) */
void stock_v2w(const double v[3], double w[3]);          /* P3D::ViewToWorldAdd */
int stock_model(const float **v, const int **t);         /* CreateShadedStockModel: triangles (indices into v, 3 floats each) */
int stock_display_model(void);                           /* the model's triangles when the stock is displayed (else 0) */
int stock_display_shaded(void);                          /* the Solid display with a model (FUN_18033fe70) */
void stock_fit_iter(void (*acc)(void *u, double x, double y, double z), void *u);   /* FUN_180337650: the stock's points for Fit (Display + Fit screen) */
long stock_fit_points(void);                             /* their count */
void stock_free_all(void);                               /* the model and the shaded copy freed */
int stock_regen_mark(void);                              /* Mark2dHSTOpsRefMachStockDef4Regen */
void st_browse_done(const char *path);                   /* the STL browse dialog's result (NULL = cancelled) */
void st_plane_selected(int id);                          /* the stock plane's Plane Selection OK (FUN_1801f1d70) */
void st_plane_cancel(void);
int st_pick_solid_at(float mx, float my);                /* the part solid under the cursor (F.solids index, -1 none) */
void st_solid_select(int i);
void st_solid_click(float mx, float my);                 /* the solid pick's graphics click (window coordinates) */
void st_from_box_world(const double a[3], const double b[3]);
void st_open(int page);
int st_stock_page_shown(void);           /* 0: a mill-turn group (its stock page is NOT PORTED; cui_stock.c) */
void st_ok(void);
void st_cancel(void);
int st_page_live(void);
int st_shown(unsigned id);
int st_enabled(unsigned id);
int st_checked(unsigned id);
const StCtl *st_ctl(unsigned id);
/* cui_lstock.c: the lathe group's Stock Setup page (template 859; cui_stock.c's sheet shows it as page 2) and the Machine Component Manager
   (template 1178 with the stock's pages 1266 / 1277; viewer-qt lcompdlg.cpp) - formats/lathe_stock_setup.md */
extern const StCtl LST_859[];
int lst_group(void); void lst_open(void); void lst_close(void); void lst_ok(void); void lst_after_sheet(void); int lst_is_open(void);
const StCtl *lst_ctl(unsigned id); int lst_shown(unsigned id); int lst_enabled(unsigned id); int lst_checked(unsigned id); char *lst_text(unsigned id);
int lst_bitmap(unsigned id); void lst_click(unsigned id); void lst_plane_selected(int id); void lst_dump(void); int lst_shaded(void); int lst_fill(float **tri, double px_per_unit);
int lst_draw(void (*run)(void *u, const V3 *p, int n, int color), void *u, double px_per_unit);   /* the shown boundaries, one run per entity */
extern int lcd_open, lcd_tab;
void lcd_open_stock(int side); void lcd_open_jaws(int side); void lcd_open_center(void); int lcd_bitmap(unsigned id, int item); void lcd_close(void); void lcd_ok(void); void lcd_cancel(void); void lcd_set_tab(int t);
const char *lcd_title(void); int lcd_page(void); int lcd_tabs(const char **t); char *lcd_name(void); void lcd_set_name(const char *s);
int lcd_shown(unsigned id); int lcd_enabled(unsigned id); int lcd_checked(unsigned id); const char *lcd_label(unsigned id); const char *lcd_text(unsigned id);
int lcd_combo(unsigned id, const char **it, int *sel); void lcd_select(unsigned id, int i); void lcd_edit(unsigned id, const char *t); void lcd_click(unsigned id);
void lcd_pick_point(double x, double y, double z); void lcd_pick_ent(int ent); void lcd_pick_escape(void); void lcd_dump(void);
int cui_lstock_script(const char *st, const char *arg);
char *st_text(unsigned id);
void st_edit(unsigned id, const char *t);
void st_click(unsigned id);
void st_corner(int k);
void st_q2d_answer(int yes);
void st_pick_click(double wx, double wy, double gz);
void st_pick_escape(void);
int st_point_pick(void);                                 /* a point pick is waiting (st_pick other than ST_PICK_BBOX) */
int stock_bbox_sel(int mask, const unsigned char *pick, int npick, double bb[6]);   /* make_bounding_box (pick NULL = all shown + solids) */
int stock_bcyl_sel(int mask, const unsigned char *pick, int npick, int axis, int center, double c[3], double dir[3], double *r, double *len);   /* FUN_18005bab0 */
void st_from_box(const double a[3], const double b[3]);  /* FUN_1801edd80 */
int st_bbox_panel_result(int rect, const double box[6], const double cyl[8], int axis_code, int center);
int st_picture_bmp(void);
int st_marker(int *button);
void st_dump(void);
int cui_stock_script(const char *st, const char *arg);
/* the sheet's pages 0 Files / 1 Tool Settings / 2 Stock Setup (cui_stock.c dispatches to cui_grpprops.c for 0 / 1) */
void st_set_page(int page);                              /* a tab clicked (the page becomes visited: its OnOK runs at OK) */
const StCtl *sh_table(int page);
const StCtl *sh_ctl(int page, unsigned id);
int sh_shown(int page, unsigned id);
int sh_enabled(int page, unsigned id);
int sh_checked(int page, unsigned id);
char *sh_text(int page, unsigned id);
int sh_path_ellipsis(int page, unsigned id);   /* the static has SS_PATHELLIPSIS (cui_stock.c) */
void sh_edit(int page, unsigned id, const char *t);
void sh_click(int page, unsigned id);
int sh_bitmap(int page, unsigned id);                    /* the UIBitmapButton's opmanres bitmap (0 none) */
/* ---- Machine Group Properties > Files / Tool Settings (cui_grpprops.c) */
extern const StCtl GP_815[], GP_1589[];
void gp_open(void);
const char *grp_props_label(void);       /* the Toolpaths manager Properties row (cui_grpprops.c) */
int lmg_create(int menu);                 /* a new lathe machine group (cui_grpprops.c; formats/lathe_machine_group.md) */
int mg_create(int type, int menu);        /* a new machine group, TYPE 0 mill / 1 lathe / 5 router (cui_grpprops.c; formats/machine_group.md) */
int mg_active_tp(void);                   /* the active group's toolpath group when the group was made here on a part with one (machine_group.md 6), else 0 */
/* the Toolpaths manager rows of a part with two or more machine groups (cui_grpprops.c; formats/machine_group.md 6); 0 = one machine group */
typedef struct { int32_t id; int depth, active; char name[0x105], props[300]; } CuiMgRow;
int cui_mg_rows(CuiMgRow *out, int max);
/* drag and drop in the Toolpaths manager (cui_opdrag.c; formats/opmanager_menu.md "Drag and drop"): begin on a row, over every row the mouse
   meets (1 = it is the target now), release (0 nothing, OPDRAG_MENU = show opdrag_menu's items, else the code), then drop(code) */
enum { OPDRAG_OP = 1, OPDRAG_TPG, OPDRAG_MACH };      /* an op (its tree index), a toolpath group, a machine group (the id, 0 = the tree's only one) */
enum { OPDRAG_CANCEL = 0, OPDRAG_COPY_AFTER, OPDRAG_MOVE_AFTER, OPDRAG_COPY_BEFORE, OPDRAG_MOVE_BEFORE, OPDRAG_SUB, OPDRAG_MENU = 100 };   /* GetCopyOrMoveMenu's codes */
typedef struct { int code; const char *text; int on; } OpDragItem;   /* code 0 with an empty text: a separator */
int opdrag_begin(int kind, int op, int gid, int right); int opdrag_over(int kind, int op, int gid); int opdrag_release(void);
int opdrag_menu(OpDragItem *out);         /* at most 7 */
int opdrag_drop(int code); void opdrag_end(void);
int opdrag_active(void); int opdrag_count(void); int opdrag_item(void);
int cui_opdrag_script(const char *st, const char *arg);
/* a drop into another machine group (cui_opxmach.c): begin = the checks, the questions and every decision (NULL = nothing is dropped); apply to the
   q-th op, now tree op I; end (OK = 0: the tools copied for it go) */
typedef struct OpXm OpXm;
enum { OPXM_MOVE, OPXM_COPY, OPXM_GMOVE, OPXM_GCOPY, OPXM_GMACH };   /* ops moved / copied, a toolpath group moved / copied / dropped on the machine group's row */
OpXm *opxm_begin(int32_t smg, int32_t tmg, const int *idx, int n, int copy, int rev);
void opxm_apply(OpXm *x, int q, int i); void opxm_end(OpXm *x, int ok); int opxm_gone(const OpXm *x, int q); int opxm_unchecked(const OpXm *x); const char *opxm_gone_list(const OpXm *x, const char **mg);
int cui_opxmach_script(const char *st, const char *arg); void opxm_project_write(FILE *f); void opxm_project_read(const char *ln);
void ops_renumber(void); void op_stored_group(int32_t id, int32_t tp, int32_t mg);
int op_paste_group(int at, int n, int src);
int ops_tree_order(void);                 /* the op list put in the tree's order (SortOpListToMatchTree); 1 = changed */
CamOp *op_copy_make(int i, char *err, size_t errn);   /* a copy of tree op I, as Copy / Paste makes it (cui_ops.c), not in the list yet */
int mg_group_move(int32_t src, int32_t tgt, int before, int replay); int32_t mg_group_copy(int32_t src, int32_t tgt, int before, int replay);   /* cui_grpprops.c */
int32_t mg_arrow_group(void); int mg_drag_replay(const char *line);     /* doc_read: MGMOVE / MGCOPY */
int cui_mg_op_group(int i);               /* the toolpath group id op I is shown under (0 = not known) */
int mg_switch(int32_t mid, int32_t tp);   /* another machine group / toolpath group made the active one (machine_group.md 7) */
int mg_switched(void);                    /* the active group is not the one the part opens with (the last) */
int mg_project_capture(void);             /* doc_write: another group active - its edits into its record, no STOCK / GRPSET lines (MG2-8) */
void mg_project_replay(FILE *f);          /* doc_read: MGREC / MGH / MGACTIVE */
extern int32_t mg_tp_cur;
extern int32_t mg_arrow_top;              /* the machine group whose top holds the insert arrow (mg_edit_group), 0 none */
int mg_new_op_tp(void);                   /* a new op's toolpath group (a new one under the machine group when the arrow is at its top) */
void mg_tpgroup_replay(int32_t mid);      /* doc_read: MGTPG */
void mg_fbm_group_journal(int32_t mid, int wiz); int32_t mg_fbm_group_replay(int32_t mid, int wiz);   /* FBM Drill's group in the journal / doc_read: MGTPGF */
int32_t mg_named_group(const char *name, int *made); void mg_named_group_undo(int32_t tid); void mg_starthole_replay(int32_t par);   /* Start Hole's group (MGSH) */
int mg_group_delete(int32_t gid, int replay);   /* Groups > Delete of group GID (formats/machine_group.md 8); REPLAY: doc_read's MGDEL, no checks */
void mg_group_delete_cm(void);            /* Groups > Delete on the right-clicked group row */
extern int32_t cm_gid;                    /* the right-clicked group row's id (0: the active one) */
int mg_edit_group(int32_t mid, int page); /* a Properties page of machine group MID (another group: made the active one, its sheet; machine_group.md 7) */
extern int32_t cm_mgid;                   /* the right-clicked machine group (0: the active one) */
extern int tpm_group_hit;                    /* OnDeleteKey's groupHit: the front end sets it (the tree's current row is a group, cm_group ..) before delete_selected_op */
int mg_delete_key_group(void);              /* OnDeleteKey step 7: the cm_group row's group when it has no ops (1 deleted, 0 has ops, -1 refused) */
const char *mg_group_name(int32_t mid);
void mg_rename_other(int32_t mid, const char *nm);
void mg_arrow_after_op(int i);            /* a row under op I clicked: the insert arrow after it, its group the active one */
int32_t mg_root_k(int k);                 /* the K-th machine group's id (tests) */
void mg_tree_dump(void);                  /* tests: step mgtree */
void mg_install_hooks(void);              /* the defaults readers' active group type (router: config 2403; formats/router_machine_group.md) */
int mg_first_op(void);                    /* the first toolpath of a part without a machine group: OMgetActiveGroup(1) (cui_grpprops.c) */
const char *mg_startup_machine(void);     /* config 16017 "Startup product" -> the product File > New starts in (cui_grpprops.c) */
void mg_new_part(void);                   /* File > New: OnNewDocument's product and machine group (cui_grpprops.c) */
int prod_design(void);                    /* the Design product: no toolpaths, no manager menu without a group (cui_grpprops.c) */
int mg_none(void);                        /* no machine group: the Toolpaths tree is empty (cui_grpprops.c) */
void mg_product_after_open(void);         /* File > Open: the product of the part's machine group (cui_grpprops.c) */
void gp_visit(int page);
int gp_visited(int page);
const StCtl *gp_table(int page);
const StCtl *gp_ctl(int page, unsigned id);
int gp_bitmap(int page, unsigned id);
int gp_shown(int page, unsigned id);
int gp_enabled(int page, unsigned id);
int gp_checked(int page, unsigned id);
char *gp_text(int page, unsigned id);
void gp_edit(int page, unsigned id, const char *t);
void gp_click(int page, unsigned id);
void gp_ok(void);
void gp_dump(void);
void grp_name_sync(void);                                /* the tree's machine group label = F.grp_name */
void grp_set_name(const char *nm);                       /* the tree's Rename of the machine group */
int grp_assign_seq(void);                                /* Assign tool numbers sequentially (group +0x11b8) */
const uint8_t *grp_modal_record(const uint8_t *base, uint32_t n, int new_opcode);   /* InitOperation's modal copy (NULL = none) */
void gp_write_project(FILE *f);
int gp_read_project_line(const char *line);

/* ------------------------------------------------------------------------------------------------ planes (cui_planes.c) */
const char *plane_name(int id);
int plane_search_matrix(const double m[9]);   /* MastercamPlanes::SearchPlanePtr(Matrix33): the plane id, 0 none */
int plane_exists(int id);
int plane_search_matrix_origin(const double m[9], const double o[3]);   /* SearchPlanePtr(Matrix33, P3D) @1803fd370: the id, 0 none */
int planes_row_ids(int *out, int max);   /* GetPlanes @1802b7530: the planes manager's rows (ids) */
const char *sbp_label(int type); int sbp_rows(int named, int *ids, int max); void sbp_select(int type, int id);   /* the status bar's plane popups */
/* planes made here (Bounding Box Create Tool Plane; cui_planes.c) and the active planes (index = PlaneType 0 Cplane, 1 Tplane,
   2 Gview, 3 WCS; plane ids, 1 = Top) */
#define UPLANE_MAX 256
typedef struct { int id; char name[64]; double m[9], org[3]; int wofs, part; int disp, coord; } UPlane;   /* part: from the part's MastercamPlanes archive (cui_planes.c planes_restore_part; not written as an UPLANE line); disp, coord: Plane +0x334 / +0x348 (Planes manager; coord -1 = NOT DECODED) */
extern UPlane uplanes[UPLANE_MAX]; extern int nuplanes; extern int plane_active[4]; extern int plane_active_org[4];
/* restored on open (cui_planes.c): the part's planes, active planes / origins, the construction depth, the Gview and the window; the active origin per type (GetActiveOrigin) */
int planes_get(int id, McamPlaneInfo *q);   /* the plane ID as it is now (this session's, else the part's); 0 = none */
int planes_add_lathe(const McamPlaneInfo *g);   /* a lathe op's generated Tplane into the part */
void planes_restore_part(void); void planes_restore_view(void); int planes_project_active_differs(void); const double *plane_active_origin(int type); int plane_wofs(int id);
void plane_set_active(int type, int id); void plane_set_active_org(int type, int id);   /* SetActivePlane(type, plane): the plane and its origin (cui_planes.c) */
/* the Planes manager rows (PlanesMgrBar): count, cells of row i (Name / G / WCS / C / T / Display / Offset / Coordinate), the G column header */
int planes_mgr_rows(void); void planes_mgr_row(int i, char *cells[8], char *buf, int bufn); const char *planes_mgr_g_header(void);
int planes_add(const char *name, const double m[9], const double org[3]);   /* the new plane's id, 0 = not added */
void planes_clear_user(void);
const double *plane_origin(int id);
void planes_init_op(CamParams *p);                /* a new op's planes = the active planes (InitOperation) */
void planes_set_active(CamParams *p);              /* the active planes on a copied op (InitOperationViewsToActivePlanes) */
void plane_w2v(int id, const double org[3], const double w[3], double v[3]);
void plane_v2w(int id, const double org[3], const double v[3], double w[3]);
int op_tplane_is_wcs(const CamParams *p);
double op_chain_depth(const CamParams *p, const Chain *ch, int nch, const Hole *h, int nh);
const V3 *chain_depth_pt(const Chain *c);   /* get_chain_depth_op's point of a chain: its start (a reversed line's end; an arc's centre), cui_planes.c */
int cui_active_tplane(void);                     /* the main window's active Tplane (cui_sldchain.c): Top, switching NOT PORTED */
int op_wofs(const CamParams *p);                 /* the stored work offset (Tplane op_view +0x92): Manual >= 0, else -1 */
void planes_map_to_op(CamParams *p);             /* MapToOp at OK: Manual without a value >= 0 becomes Automatic */
void planes_refresh(CamParams *p);               /* RefreshData / SetToolPlane: Manual = the Tplane's +0x92 >= 0 */
int upl_ok_enabled(void);                        /* Update Plane OK: only choice 2 is ported */
extern int pls_open, pls_which, pls_sel;         /* Plane Selection (842): open for WCS 0 / Tplane 1 / Cplane 2, the row */
extern int upl_open, upl_choice; extern char upl_text[240];   /* Update Plane (10269) */
#define PLS842_N 6
#define PLS842_W 242
#define PLS842_H 160
extern const TpCtl PLS842[PLS842_N];
#define UPL10269_N 8
#define UPL10269_W 230
#define UPL10269_H 137
extern const TpCtl UPL10269[UPL10269_N];
void upl_close(int ok);
void pls_begin(int which);
int pls_rows(void);
const char *pls_row(int i);
void pls_ok(void);
void pls_cancel(void);
void planes_copy(int id);
void planes_wofs(int manual, int v);
void planes_page_body(const PpOps *ops, void *u);
void planes_dump(void);
int cui_planes_script(const char *st, const char *arg);

/* ------------------------------------------------------------------------------------------------ Plane Selection (cui_plsel.c) */
/* mccore get_plane_info (0x180a2aea0) + its dialog CPlaneDlg (mccoreres 1085 "Plane Selection"): formats/plane_selection.md. The
   caller's plane (PLANE_sf, world): o = origin (+0), n = unit normal (+0x18), x = unit X direction in the plane (+0x30). psel_begin =
   get_plane_info(prompt, plane, &ok, NULL, res, 0, NULL) (nowait 1 = get_plane_info_without_waiting): PLANE is used as the plane on
   entry and written in place while the dialog runs; DONE(ok, plane, ctx) runs where get_plane_info returns (ok 0: Cancel / Esc / no
   valid plane - the plane is then the one on entry, or whatever a failed pick left). One at a time. */
typedef struct { double o[3], n[3], x[3]; } PlaneSf;
typedef void (*PselDone)(int ok, PlaneSf *plane, void *ctx);
void psel_begin(const char *prompt, PlaneSf *plane, PselDone done, void *ctx, int nowait);   /* prompt NULL = mccoreres 7436 "Select Plane" */
extern int psel_open;                                 /* the dialog runs (callers' panels / picks wait) */
extern int psel_cue, psel_named, psel_upd, psel_flip; /* the X / Y / Z point pick (dialog suspended), the plane list (842) over it, UpdateData(FALSE) count, the Flip flag */
extern double psel_val[3]; extern char psel_text[3][64];   /* the X / Y / Z edits: MCReal values, texts */
int psel_ctl(int id);                                 /* a control of 1085 by its id (OK 1, Cancel 2, 4466.., 1258..): 1 = taken */
void psel_set_text(int axis, const char *t);          /* typed into edit 964 + AXIS */
void psel_edit_done(int axis);                        /* its EN_KILLFOCUS / <Enter> */
void psel_esc(void);                                  /* get_event returns 1 */
int psel_click(float mx, float my, const double w[3], const double ws[3], int snapped);   /* a graphics click (W under the cursor, WS the AutoCursor point, SNAPPED: it snapped); 1 = taken */
void psel_spin(int axis, int delta);                  /* the edit's spin buddy (UDN_DELTAPOS iDelta) */
extern char psel_errtip[160]; extern int psel_errtip_axis;   /* UIEditReal::DisplayErrorTip on edit 964 + axis ("" none) */
void psel_named_answer(int plane_id);                 /* SelectPlaneFromList's answer (0 = Cancel; cui_planes.c pls_which 4) */
const char *psel_prompt(void);
void psel_overlay(float **pv, int *pn, int *pcap);    /* draw_plane's lines */
void psel_dump(void);
int cui_psel_script(const char *st, const char *arg);
enum { PSK_GROUP, PSK_EDIT, PSK_BMP, PSK_BTN };
typedef struct { int kind, id, x, y, w, h; const char *text; int bmp; int ref; } PselCtl;   /* bmp: mccoreres bitmap (> 0), -N: opmanres bitmap N (GetMastercamResourceHandle); ref -1 greyed */
#define PSEL1085_N 22
#define PSEL1085_W 143
#define PSEL1085_H 268
extern const PselCtl PSEL1085[PSEL1085_N];

/* ------------------------------------------------------------------------------------------------ Transform > Geometry Nesting (cui_nest.c) */
/* NESTING.DLL's geometry flow (formats/nesting_addin.md): the property sheet CNestPropSht (Sheets 101 / Parts 105 pages), the
   Configuration dialog CCfgDlg (201), the Nesting Results dialog CResultDlg (205); the templates are mcnestingres.dll's (control
   rectangles in dialog units, roles from the control styles). The front end draws them from these tables and the ns_* model. */
enum { NSR_STATIC, NSR_GROUP, NSR_LIST, NSR_EDIT, NSR_COMBO, NSR_DROP, NSR_CHECK, NSR_RADIO, NSR_BUTTON, NSR_BMPBTN, NSR_OWNER,
       NSR_SWATCH, NSR_VALUE };   /* combo = editable (CBS_DROPDOWN), drop = CBS_DROPDOWNLIST, value = a static showing a value */
typedef struct { unsigned id; int role, x, y, w, h; const char *text; } NsCtl;
#define NS_SHEET 0                                /* the property sheet's own controls (title, page tabs, bitmap buttons, OK / Cancel / Help) */
const NsCtl *ns_table(int tpl, int *n, int *w, int *h);   /* tpl 0 / 101 / 105 / 201 / 205 */
extern int ns_open, ns_page, ns_cfg_open, ns_res_open, ns_chaining;   /* the sheet is up (page 0 Sheets / 1 Parts); Configuration; Results; chain_it for 1 parts / 2 sheets */
extern int ns_deleting;                           /* the Results Delete pick loop runs (FUN_180087fb0): the Results dialog is suspended */
void ns_del_pick(int e);                          /* its get_event event 2: the picked entity (-1 = none) */
void ns_del_end(void);                            /* get_event returned 0 (Esc): the loop ends */
void ns_del_window(float x0, float y0, float x1, float y1);   /* its get_event event 0x20: the window (screen corners, vp_* set) */
int ns_shown(int tpl, unsigned id);
int ns_enabled(int tpl, unsigned id);
int ns_checked(int tpl, unsigned id);
const char *ns_text(int tpl, unsigned id);        /* an edit's / value static's text, a combo's edit text */
int ns_items(int tpl, unsigned id, const char ***items);   /* a list's / combo's items; returns the count */
int ns_cursel(int tpl, unsigned id);              /* the selected item (-1 none) */
const char *ns_tip(int tpl, unsigned id);         /* a bitmap button's tooltip */
void ns_edit(int tpl, unsigned id, const char *v);   /* an edit / combo text committed (kill focus / Enter) */
void ns_select(int tpl, unsigned id, int i);      /* a list / combo selection */
void ns_click(int tpl, unsigned id);              /* a button / check box / radio */
const char *const *ns_menu(int tpl, unsigned id, const int **cmds, int *n);   /* a list's right-click menu (NULL = none); "" = separator */
int ns_menu_enabled(int tpl, int cmd);
void ns_menu_cmd(int tpl, int cmd);               /* a menu command (40005 Add rectangular ...) */
void ns_start(void);                              /* Transform > Geometry Nesting (CO do_nest_g -> NE m_nest_g) */
void ns_chains_done(void);                        /* the Chaining dialog's OK while ns_chaining (from geo_chains_done) */
void ns_chain_end(void);                          /* chain_it cancelled while ns_chaining (from geo_end) */
void ns_dump(void);                               /* tests: the session (sheets, parts, results) */
int cui_ns_script(const char *st, const char *arg);   /* ours: the nest* script steps (cui_nest.c), 0 = not one */

/* ---- cui_mdef.c: the Machine Definition Manager (dialog 1177) + component sheet 1178, read-only (formats/machine_def_ui.md) */
enum { MDK_STATIC, MDK_ETCH, MDK_PICTURE, MDK_EDIT, MDK_BUTTON, MDK_BMPBTN, MDK_CHECK, MDK_RADIO, MDK_GROUP, MDK_COMBO,
       MDK_LISTVIEW, MDK_TREE, MDK_TAB, MDK_LISTBOX, MDK_UPDOWN, MDK_TRACKBAR, MDK_OTHER };
typedef struct { unsigned id; int kind, flags, x, y, w, h; const char *text; } MdCtl;   /* flags: 1 hidden, 2 disabled, 4 BS_MULTILINE, 8 SS_PATHELLIPSIS (template) */
typedef struct { int id, w, h; const char *title; const MdCtl *ctl; int n; } MdTmpl;
typedef struct { int depth, cmd; const char *text; } MdMenuItem;   /* depth 1 = the popup's items; cmd 0 = separator / submenu; depth -1 ends */
typedef struct { int id; const MdMenuItem *items; } MdMenu;
typedef struct { int node, parent, state, mapped, image; char text[200]; } MdRow;   /* a tree row: MdefView node, parent row, state image
                                                   1 / 2, image = ImageIndex into the tree's lists (-1 none) */
typedef struct { int cmd, bmp; const char *tip; } MdTb;                     /* cmd 0 = separator */
extern int md_open, md_props_open, md_props_tab;
/* the current component page's values (cui_mdef_pages.c, MDU-6): MDPV_TEXT text (edits / statics), MDPV_CHECK state (check boxes,
   radios), MDPV_COMBO state = the selected item (-1 none) and md_page_items the items; MDPV_NONE = not filled (left empty) */
enum { MDPV_NONE = 0, MDPV_TEXT = 1, MDPV_CHECK = 2, MDPV_COMBO = 3 };
int md_page_value(unsigned ctl, char *text, int n, int *state);
int md_page_items(unsigned ctl, const char **items, int max);
int md_page_enabled(unsigned ctl);                 /* -1 no rule */
int md_page_visible(unsigned ctl);                 /* -1 no rule */
/* the axis pickers (CAxisPickerCtrl): 1 when CTL on the current page is one; CODE the selected axis code, SHOWN bit k = slot k
   drawn. md_axis_slot: slot k's code, angle (radians), caption offset and caption (the control's DrawItem, cui_mdef_pages.c) */
int md_page_axis(unsigned ctl, int *code, int *shown);
void md_axis_slot(int k, int *code, double *angle, int *dx, int *dy, const char **caption);
/* a tree control's items in display order (label, depth 0 = root); 0 = none / not filled */
int md_page_tree(unsigned ctl, char (*label)[160], int *depth, int max);
const MdTmpl *md_tmpl(int id);                    /* 1177 / 1178 */
const MdMenuItem *md_menu(int id);                /* 2340 / 2341 / 2345 / 2347 */
const char *md_title(void);
int md_group_mode(void);
int md_compact(void);                             /* FUN_18010a0d0: the control / post block hidden, 2407 / 917 moved up */
int md_shown(unsigned id);
int md_enabled(unsigned id);
int md_checked(unsigned id);
const char *md_text(unsigned id);
int md_items(unsigned id, const char ***items);
const char *md_item_sub(unsigned id, int i);      /* 124's Type column */
int md_cursel(unsigned id);
const MdTb *md_tb(int i);                         /* the toolbar's i-th entry (the group mode's), NULL past the end */
int md_tb_count(void);
int md_tb_enabled(int cmd);
int md_tree_n(void);
const MdRow *md_tree_row(int i);
int md_ribbon_ok(void);                            /* Machine > Machine Definition: enabled (cui_mdef_file.c) */
int md_run_ribbon(char *msg, int msgn);            /* ... run (mode 1): 0 + MSG when it does not open */
int md_type_image(int type);                      /* a component type's ImageIndex (-1 NOT DECODED) */
int md_tree_small(void);                           /* the tree's image size: 0 = 32 px (start), 1 = 16 px */
void md_tree_size(int small);                      /* menu 32847 Large icons (0) / 32848 Small icons (1) */
int md_tree_bitmap(int image);                     /* the mcmachinedefres BITMAP id of tree image IMAGE (0 none) */
int md_state_bitmap(int state);                    /* the mcmachinedefres BITMAP id of state image STATE 0..2 */
int md_tree_sel(void);
void md_tree_select(int row);
int md_row_menu(int row);                         /* the right-click menu id of a row (-1: the empty area) */
int md_menu_enabled(int menu, int cmd, int row);
const char *md_type_str(int type, int variant);   /* TypeStrID */
const char *md_type_class(int type);
int md_type_pages(int type, int *pages, int max); /* InitDialogIDs */
int md_type_tabs(int type, const char **titles, int max);   /* InitTabIDs */
int md_props(int row);                            /* EditComponent: opens 1178 for a component row; 0 = not a component */
void md_props_close(void);
const char *md_props_name(void);
int md_props_tabs(const char **titles, int max);
int md_props_tab_page(int k);                     /* tab K's page template */
int md_props_page(void);                          /* the current tab's page template (-1 NOT DECODED, 0 none; machine_def_ui.md 4.1) */
int md_type_tab_page(int type, int geo, int ext, int k);
void md_end(int ok);                              /* OK / Cancel: closes (read-only: nothing written) */
void md_dump(void);
int cui_md_script(const char *st, const char *arg);   /* ours: the mdef* script steps (cui_mdef.c), 0 = not one */

/* the NC file name of a new op (cui_ncname.c, TMUI-2): InitOperation -> init_operation_nci_path -> COpMgrTree::InitFileName(2) with the
   naming rules (config 22012-22016) and the "Enter new NC name" prompt (PromptNewNciPath, opmanres 1639) */
extern int ncn_prompt_made;                      /* OpMgrFileNameNCPromptMade */
void ncn_begin(int type);                        /* a new op command starts: its name made (and asked) now */
void ncn_rebase_stored(const char *rec, size_t max, int32_t mg, char *out, size_t n);   /* a stored op +0x170 (of machine group MG) as the part's open rewrites it (FUN_1802a8ce0) */
void ncn_rebase_op(const uint8_t *raw, uint32_t raw_n, char *out, size_t n);   /* the same from an OP_ID record (+0x1d8, +0x5bc) */
void ncn_groups_open(void);                       /* a part opened: the active machine group's NCI folder noted */
void ncn_group_note(void);                        /* a machine group made the active one: its NCI folder noted (first read kept) */
void ncn_apply(CamParams *p);                    /* open_params: the started op's CamParams.nci_name */
void ncn_forget(void);                           /* the command ended without an op */
void ncn_dlg_ok(const char *prev, char *text, size_t n);   /* the box's OnOK (FUN_1802fc550): trimmed; a bad name -> PREV */
int ncn_script_answer(const char *folder, char *name, size_t n);   /* the scripted answer (cui_hooks.ncname_dialog NULL / a scripted run) */
int ncn_script(const char *st, const char *arg);
#ifdef __cplusplus
}
#endif
#endif
