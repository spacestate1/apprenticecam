/* cui_toolwiz.c - the model of the Define Tool / Edit Tool wizard window (formats/toolmanager_ui.md section 2; the per-type
   geometry rules are viewer/toolwiz.c): the tool being edited and its TwState, the page, opening / closing / Finish, the
   «Standard sizes» catalog rows and the StdSizeOverwritingToolGeometry warning (2.6.y / 2.10), the Finalize Properties rows
   (2.9, toolpropertiesview.baml) with their commit rules, and the Coolant dialog (2.12a). Moved from viewer/mcamui.c
   (formats/qt_port_plan.md phase 7); names, comments and citations kept. The drawing (nuklear: mcamui.c draw_tool_editor /
   tw_page_* / draw_coolant_dialog; Qt: viewer-qt/src/toolwiz.cpp) stays in the front ends. */
#if !defined(_WIN32) && !defined(_GNU_SOURCE)
#define _GNU_SOURCE
#endif
#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "paths.h"
#include "toollib.h"
#include "toolwiz.h"
#include "core_ui.h"
#include "../mcam_saveops.h"
#include "../dxf_read.h"
#include <strings.h>

#define message cui_message

/* ---- Define Tool / Edit Tool wizard (formats/toolmanager_ui.md section 2; logic in toolwiz.c) ----
   Window: 200 px sidebar «Current Step:» + an 800 x 520 page, buttons below (2.2). Pages (2.3): Select Tool Type,
   Define Tool Geometry, Finalize Properties; in edit mode the type page is removed. */
Tool tedit; int tedit_index = -2;
extern int otp_wait_edit;                     /* -2 closed, -1 new tool, else index into F.tools */
int tm_lib_tool_edit = -1;                            /* wizard on a library tool: its index, -2 a new library tool, -1 part */
TwState tws; int tw_page;                             /* 0 type, 1 define, 2 properties */
const char *const TW_TITLES[3] = { "Select Tool Type", "Define Tool Geometry", "Finalize Properties" };
void tedit_open(int index, const Tool *src) {
    tedit_index = index;
    memset(&tws, 0, sizeof tws);
    /* add-to-offset values: Mastercam's native caller is NOT DECODED; 0 = D / H follow the tool number (2.1) */
    if (src) { memset(&tedit, 0, sizeof tedit); tool_copy(&tedit, src); tw_init_edit(&tedit, &tws, 0, 0); tw_page = 1; }   /* edit: InitialPage DefineGeometryPage */
    else {   /* create: DefaultToolType 10 (or 3 when drilling, NOT DECODED which Mastercam passes), ToolNumberDefault */
        tw_new_type(&tedit, &tws, 10, next_tool_num(), mcam_is_metric(&F));
        tw_page = 0;
    }
    tedit.has_extras = 1;   /* the wizard's fields are set (mcamui set this in every frame of draw_tool_editor; here once the tool
                               is (re)made, so a scripted run without frames gets the same tool) */
}
void tedit_close(void) { tm_lib_tool_edit = -1; free(tedit.holder_rz); memset(&tedit, 0, sizeof tedit); tedit_index = -2; }
void tw_cancel(void) { tedit_close(); otp_wait_edit = -1; otp_wait_new = -1; }   /* the wizard's Cancel / close: slot 22 fails, EditTool does nothing more */
/* the Tool page's hook (cui_hooks.tool_wizard, mcamui hook_tool_wizard): a part tool, -1 = a new one */
void tw_open_part(int index) { tm_lib_tool_edit = -1; if (index < 0) tedit_open(-1, NULL); else tedit_open(index, &F.tools[index]); }
int tw_first_page(void) { return tws.creating ? 0 : 1; }   /* edit mode: the type page is removed */
const char *tw_title(void) { return tws.creating ? "Define Tool" : "Edit Tool"; }
void tw_caption(char *cap, size_t n) {
    if (tw_page == 0) snprintf(cap, n, "What type of tool would you like to create?");
    else if (tw_page == 1) snprintf(cap, n, "Define %s", tw_type_label(tedit.type));
    else snprintf(cap, n, "Finalize miscellaneous properties.");
}
/* Back / Next / Finish (2.3): Finish: CanFinish = !IsReadOnly; Finish is disabled on the type page; an invalid tool does not
   disable it. Help: HelpBrowser topic 75005 is not available here (greyed) */
int tw_can_back(void) { return tw_page > tw_first_page(); }
int tw_can_next(void) { return tw_page < 2; }
int tw_can_finish(void) { return tw_page > 0; }
void tw_back(void) { if (tw_can_back()) tw_page--; }
void tw_next(void) { if (tw_can_next()) tw_page++; }
void tw_goto(int p) { if (p >= tw_first_page() && p <= 2) tw_page = p; }   /* the sidebar's step list */
/* page 1: a type picked (PreviewSelectedPageChanging: a new type = that type's default tool; number kept, offsets re-derived) */
void tw_pick_type(int type) { if (tedit.type != type) { tw_new_type(&tedit, &tws, type, tedit.num, mcam_is_metric(&F)); tedit.has_extras = 1; } }

/* «Standard sizes» (DropdownGridView, 2.6.y): catalog rows; a pick runs the page's BulkUpdatePropertiesInternal
   (GeometryPageViewModel.BulkUpdateProperties: when editing, the StdSizeOverwritingToolGeometry warning first) */
StdSize *tw_sizes; int tw_nsizes = -1, tw_size_pick = -1;
static int tw_sizes_type = -1, tw_sizes_metric = -1;
int tw_warn_row = -1, tw_warn_off;                    /* pending warning (2.10); «Do not show ... for this session» */
/* a catalog row as the grid's XmlElement (DropdownGridResources templates: CenterDrill Size / ShankDiameter / DrillDiameter /
   DrillLength / OverallLength, SpotDrill Size / DrillDiameter / DrillLength / OverallLength, Drill Name / Diameter /
   FluteLength / OverallLength, Tap the same + ThreadInfo) -> the page's BulkUpdatePropertiesInternal (toolwiz.c) */
static void tw_apply_std(Tool *t, const StdSize *r) {
    TwStdRow w; memset(&w, 0, sizeof w);
    if (t->type == 1) { w.has = TWS_SHANK_DIA | TWS_DRILL_DIA | TWS_DRILL_LEN | TWS_OAL; w.shank_dia = r->shank; w.drill_dia = r->drill_dia; w.drill_len = r->drill_len; w.oal = r->oal; w.size = r->name; }
    else if (t->type == 2) { w.has = TWS_DRILL_DIA | TWS_DRILL_LEN | TWS_OAL; w.drill_dia = r->dia; w.drill_len = r->flute; w.oal = r->oal; w.size = r->name; }
    else { w.has = TWS_DIA | TWS_FLUTE_LEN | TWS_OAL; w.dia = r->dia; w.flute_len = r->flute; w.oal = r->oal; w.name = r->name;
           if (t->type == 4 || t->type == 5) { w.has |= TWS_THREAD_INFO; w.thread_info = r->thread_info; } }
    tw_std_size(t, &tws, &w);
}
int tw_std_refresh(const Tool *t) {                   /* the catalog rows of the tool's type / units (re-read when they change) */
    if (tw_sizes_type != t->type || tw_sizes_metric != (t->is_metric != 0)) {
        free(tw_sizes); tw_sizes = NULL;
        tw_nsizes = toollib_catalog_sizes(t->type, t->is_metric != 0, &tw_sizes);
        tw_sizes_type = t->type; tw_sizes_metric = t->is_metric != 0; tw_size_pick = -1;
    }
    return tw_nsizes;
}
const char *tw_std_prompt(const Tool *t) {            /* the closed grid's text: the pick, else the type's prompt */
    if (tw_size_pick >= 0 && tw_size_pick < tw_nsizes) return tw_sizes[tw_size_pick].name;
    return t->type == 1 ? "Select a standard size center drill." : t->type == 2 ? "Select a standard size spot drill." :
           t->type == 22 ? "Select a standard size bradpoint drill." : (t->type == 4 || t->type == 5) ? "Select a standard size tap." :
           "Select a standard size drill.";
}
void tw_std_row_text(const Tool *t, int i, char *row, size_t n) {
    const StdSize *r = &tw_sizes[i];
    if (t->type == 1) snprintf(row, n, "%-10s %8.4g %8.4g %8.4g %8.4g", r->name, r->shank, r->drill_dia, r->drill_len, r->oal);
    else if (t->type == 4 || t->type == 5) snprintf(row, n, "%-22s %8.4g %8.4g %8.4g %8.4g", r->name, r->dia, r->flute, r->oal, r->thread_info);
    else snprintf(row, n, "%-22s %8.4g %8.4g %8.4g", r->name, r->dia, r->flute, r->oal);
}
void tw_std_choose(int i) {                           /* a grid row picked */
    if (i < 0 || i >= tw_nsizes) return;
    if (tws.creating || tw_warn_off) { tw_size_pick = i; tw_apply_std(&tedit, &tw_sizes[i]); }
    else tw_warn_row = i;
}
void tw_warn_answer(int yes, int dont) {              /* ToolWizardWarningView (2.10): StdSizeOverwritingToolGeometry */
    if (tw_warn_break) { tw_warn_break = 0; if (yes) { tw_warn_break_off = dont; tw_gaf_break_link(); } return; }   /* BreakToolProfileLink */
    if (yes) { if (tw_warn_row >= 0 && tw_warn_row < tw_nsizes) { tw_size_pick = tw_warn_row; tw_apply_std(&tedit, &tw_sizes[tw_warn_row]); }
               tw_warn_off = dont; }
    tw_warn_row = -1;
}

/* ---- the Define Tool Geometry page's GAF frame (formats/toolmanager_ui.md 2.5 / 2.5a; tooldefinepageview.baml GAFControl) ----
   The toolbar's commands and their CanExecute (GeometryPageViewModel / ToolWizardPageViewModel). The wizard is never read-only
   here (IsReadOnly false: CanWizardFinish true). IsMastercamAvailable = the in-process callback is set and it is not Mastercam for
   SOLIDWORKS (MastercamProfileLoaderBase) - true inside Mastercam. */
const char *const TW_GAF_TIPS[TWG_N] = {
    "Import and link to custom geometry from a level.", "Save profile geometry to a level and link to that level.",
    "Import and link to custom geometry from a file.", "Break the link to the custom tool profile source.", "Reset profile geometry.",
    "Render Mastercam Tool", "Render Mastercam Tool", "Render Imported Tool", "Scalable" };   /* WizardStrings ToolWizardGAFToolbar_* */
int tw_render_imported = 1;                   /* GeneralOptions.RenderImportedToolInWizard: default true (DB/Options/GeneralOptions.cs:130 /
                                                 :105); kept in the Tool Manager options file (tw_options_load / tw_options_save) */
int tw_warn_break, tw_warn_break_off;         /* BreakToolProfileLink warning pending / «Do not show ... for this session» (2.10) */
/* Mastercam's CanExecute of control C for the tool T */
int tw_gaf_can(const Tool *t, int c) {
    const TlLib *L = &t->lib; int custom = L->is_custom != 0, nprof = L->nprof;
    switch (c) {
    case TWG_LEVEL: case TWG_SAVE_LEVEL: return 1;   /* CanSelectCustomLevelClick / CanSaveToLevelClick: IsMastercamAvailable && CanWizardFinish */
    case TWG_FILE: return 1;                         /* CanSelectCustomFileClick = CanWizardFinish */
    case TWG_BREAK: return custom && (L->display_type == 1 || L->display_type == 2);   /* CanBreakProfileLink */
    case TWG_RESET: case TWG_SCALABLE: return custom && (t->type != 0 || nprof != 0);  /* CanDropProfile; Scalable: IsEnabled = DropCustomProfile's */
    case TWG_RENDER: case TWG_RENDER_MC: case TWG_RENDER_IMP: return nprof != 0 || custom;   /* CanRenderMastercamTool / CanRenderImportedTool */
    }
    return 0;
}
/* ported here (TMUI-5): Save to level (ExportProfileToLevel) and Import from a file (a .dxf: RetrieveDXFToolProfile, cui_toolwiz.c
   tw_import_file). Import from a level (RetrieveCustomProfileFromLevel: Mastercam's chaining of the level's entities into the
   callback's profile buffer) is NOT DECODED - greyed */
int tw_gaf_ported(int c) { return c != TWG_LEVEL; }
int tw_gaf_enabled(const Tool *t, int c) { return tw_gaf_ported(c) && tw_gaf_can(t, c); }
/* BreakCustomProfileLink after the warning: CustomDisplayType = 3 (stored), ToolFileName = "", CustomLevel = 0 (this program's
   tool keeps neither of the last two), ModelIsDirty (-> UpdateGraphicsWindow + AutoGenerateName) */
void tw_gaf_break_link(void) { tedit.lib.display_type = 3; tedit.lib.geom[0] = 0; tedit.lib.geom_level = 0; tedit.lib.prof_edit = 1; tw_autoname(&tedit, &tws); }
void tw_gaf_click(int c) {
    Tool *t = &tedit;
    if (!tw_gaf_enabled(t, c)) return;
    switch (c) {
    case TWG_BREAK: if (tw_warn_break_off) tw_gaf_break_link(); else tw_warn_break = 1; break;   /* ToolWizardWarning.ShowDialog(BreakToolProfileLink) */
    case TWG_RESET:                                  /* OnDropProfileClick: TlProfileDatas.Clear(), IsCustom false, CustomLevel 0,
                                                        CustomDisplayType 0, ToolFileName "", ResetError, ModelIsDirty */
        t->lib.nprof = 0; t->lib.is_custom = 0; t->lib.display_type = 0; t->lib.geom_level = 0; t->lib.geom[0] = 0; t->lib.prof_edit = 1;
        tw_gaf_err = NULL; tw_autoname(t, &tws); break;
    case TWG_FILE: tw_file_req = 1; break;           /* OnSelectCustomFileClick -> ImportCustomProfile(LoadCustomToolProfileFromFileIntoTool) */
    case TWG_SAVE_LEVEL: tw_gaf_err = NULL; tw_level_req = 1; break;   /* OnSaveToLayerClick: ResetError, ExportToolProfileToLayer */
    case TWG_RENDER: case TWG_RENDER_MC: tw_render_imported = 0; break;   /* OnRenderMastercamTool (redraw only when it changed) */
    case TWG_RENDER_IMP: tw_render_imported = 1; break;                   /* OnRenderImportedTool */
    case TWG_SCALABLE: t->lib.is_scalable = !t->lib.is_scalable; t->lib.prof_edit = 1; break;   /* EntitySelected.IsScalable (TwoWay) */
    }
}
/* the preview's colours: GAFControl.Interop MachineGAFManager.AddProfileMillTool takes them from MastercamConfigReader (ctor ->
   ReadMastercamConfigFile -> SetDefaults, gafcontrol.interop -Module- l.5361-5990): shank = item 5062 (default palette 156),
   shoulder 5063 (103), cutting 5064 (55), imported cutting 5065 (3); background 5007 (gradient start) / 5009 (end) when item 5041
   is 1..3, else 5007 alone; with no configuration the default background UtColor(0.4, 0.4, 0.5 / 0.8, 0.8, 0.9). The file is the
   startup configuration (registry StartUp\UserCfg, else UserDir\CONFIG\mcamxm.config / mcamx.config by Startup-Units): here
   mcamxm.config (this program starts metric, formats/ui.md "File > New"). Not applied: palette overrides 5500-5755 (Wd_colors) */
static int cfg_idx(int key, int def) { char b[64]; mcam_config_value(1, key, b, sizeof b); if (!b[0]) return def; int v = atoi(b); return v >= 0 && v <= 255 ? v : def; }
void tw_gaf_colors(TwGafColors *c) {
    int idx[4] = { cfg_idx(5062, 156), cfg_idx(5063, 103), cfg_idx(5064, 55), cfg_idx(5065, 3) };
    for (int k = 0; k < 4; k++) memcpy(c->part[k], MC_PALETTE[idx[k]], 3);
    char b[64]; mcam_config_value(1, 5007, b, sizeof b);
    if (!b[0]) { const unsigned char s0[3] = { 102, 102, 128 }, s1[3] = { 204, 204, 230 }; memcpy(c->bg0, s0, 3); memcpy(c->bg1, s1, 3); c->gradient = 1; return; }
    int g = cfg_idx(5041, 0), i0 = cfg_idx(5007, 0), i1 = cfg_idx(5009, 0);
    memcpy(c->bg0, MC_PALETTE[i0], 3); memcpy(c->bg1, MC_PALETTE[g ? i1 : i0], 3); c->gradient = g >= 1 && g <= 3;
}

/* the preview's scale bar (formats/toolmanager_ui.md 2.5a): GAFControl.Interop MachineGAFManager.AddProfileTool calls
   SetDisplayScaleUnits(true) (gafcontrol GAFControlWindow::SetDisplayScaleUnits 0x180018f40: GrIBeam::SetUnits(window +0x918, the
   model's length type), visible); the GrIBeam(8) is made by GAFControlWindow::InitGraphics 0x180007c80 and drawn by CncGaf::GrIBeam::
   Tessellate (gafgr.dll 0x10e33670): h = 8, ResScale s = 1, the bar's right end 2.875 h s from the client's right and 1.5 h s + 1.375 h s
   from its bottom, length 12 h s leftwards, an end tick 3 h s long centred on the bar at each end, solid lines width 1; the number =
   the length in model units "%.4lf in" (gafres string 218) or "%.3lf mm" (223), centred on the bar's midpoint just above it
   (alignment 5), the unit name "Inch" (217) / "Metric" (222) by MtIsEnglish just below it (alignment 3); font Tahoma bold height -8
   (mode 2). The length type is the tool's units (MachineGAFManager: units inch / mm by MetricDisplay = the tool's IsMetric). */
void tw_gaf_scale_text(double px_per_unit, int metric, char *num, size_t n, const char **units) {
    double len = TW_GAF_SCALE_LEN / (px_per_unit > 0 ? px_per_unit : 1);
    snprintf(num, n, metric ? "%.3lf mm" : "%.4lf in", len);
    *units = metric ? "Metric" : "Inch";
}
/* the bar's colour: GAFControlWindow::SetupScaleUnitsColor 0x180018fd0 -> CalculateForegroundColor 0x180019060: the background's second
   (gradient end) colour when it differs from the first, else the first; int(0.59 G + 0.3 R + 0.11 B) > 0xa0 -> black, else white */
int tw_gaf_scale_black(const TwGafColors *c) {
    const unsigned char *b = c->bg1;
    return (int)((double)b[1] * 0.59 + (double)b[0] * 0.3 + (double)b[2] * 0.11) > 0xa0;
}

/* GeneralOptions.RenderImportedToolInWizard kept as Mastercam does: ApplicationOptionsManager keeps it in <UserFolder>\CONFIG\Extensions\
   Tool Manager\Default.options (XML: <Option Id="b24a0d59-992d-499c-9060-e5253d08ef9d" ValueSource="GeneralOptions.
   RenderImportedToolInWizard"><Value xsi:type="xsd:boolean">true</Value></Option>), default true (GeneralOptions.cs:130 / :105), read once
   when the extensions start (mastercamextensions.shell MastercamExtensionsInterop.cs:152 InitializeInterop -> l.262-268) and written only
   when they end (FinalizeInterop l.167 -> l.286-291): a change is not saved at once. Ours: the same key in toolmanager.options of our
   config folder (name=value, as toolmanager.conf), read at the program's start and written at its exit (viewer-qt main.cpp) */
#define TW_OPT_RENDER "GeneralOptions.RenderImportedToolInWizard"
void tw_options_load(void) {
    char p[1100]; config_file(p, sizeof p, "toolmanager.options");
    tw_render_imported = 1;
    FILE *f = fopen(p, "r"); char line[256];
    while (f && fgets(line, sizeof line, f)) {
        char *eq = strchr(line, '='); if (!eq) continue; *eq = 0;
        if (!strcmp(line, TW_OPT_RENDER)) tw_render_imported = !strncmp(eq + 1, "true", 4);
    }
    if (f) fclose(f);
}
void tw_options_save(void) {
    char p[1100]; config_dir_make(p, sizeof p); config_file(p, sizeof p, "toolmanager.options");
    FILE *f = fopen(p, "w"); if (!f) return;
    fprintf(f, TW_OPT_RENDER "=%s\n", tw_render_imported ? "true" : "false");
    fclose(f);
}

/* ---- the custom tool profile (TMUI-5, formats/toolmanager_ui.md 2.5a): ToolProfileGenerator, the profile loaders, the callback ---- */
const char *tw_gaf_err;                        /* ShowErrorMessage(ex.Message): the page's error state (ResetError clears it) */
const char *tw_gaf_msg;                        /* a MessageBoxService.Show text pending (the Qt shows it, then clears it) */
int tw_warn_import, tw_warn_import_off;        /* the ImportingProfileOverwritingToolParametricData warning pending / its «Do not show» */
int tw_file_req, tw_level_req;                 /* the Qt opens the file dialog / the «Select Level» dialog (the clicks' native callbacks) */
static char tw_import_path[1024];
/* Math.Round(v, n): MidpointRounding.ToEven (rint in the default rounding mode) */
static double net_round(double v, int n) { double p = pow(10.0, n); return rint(v * p) / p; }
/* ToolProfileGenerator.LoadCustomToolProfile (ToolProfileGenerator.cs:58-72): no rows or ValidateQuadrant false -> code 50; IsScalable:
   ScaleProfile(D / 2) (ProfileUtilities.cs:555 -> TlProfileScale); then TrimOrExtendProfile(OAL) (-> TlProfileTrimOrExtendToYValue).
   The count, or -1 (InvalidToolCode.CustomToolProblemWithFileOrData) */
int tw_custom_profile(const Tool *t, TpSeg *s, int max) {
    const TlLib *L = &t->lib; int n = L->nprof < max ? L->nprof : max;
    if (n <= 0 || L->prof_over || !L->prof) return -1;
    tpc_from_rows(L->prof, n, s);
    if (!tpc_valid_quadrant(s, n)) return -1;
    if (L->is_scalable) tpc_scale(s, n, t->dia / 2.0);
    return tpc_trim_or_extend_y(s, n, t->oal, max);
}
/* MastercamProfileLoaderBase.StoreProfileInItem (:68-82): ChainAndOrderProfile (-> TlProfileSort, its result ignored), then empty or
   ValidateQuadrant false -> code 50, else ReplaceSegments. 1 = stored */
static int store_profile(Tool *t, TpSeg *s, int n) {
    if (n > TL_PROF_MAX) return 0;             /* ours: more rows than this program keeps */
    tpc_sort(s, n);
    if (n <= 0 || !tpc_valid_quadrant(s, n)) return 0;
    static TlProfSeg rows[TL_PROF_MAX]; tpc_to_rows(s, n, rows, 0); tl_prof_set(&t->lib, rows, n); t->lib.prof_over = 0; return 1;
}
/* RetrieveDXFToolProfile FUN_18013e860 (tl_all.c l.247256) and its lambda FUN_18013c580 (l.245699). MCDXFToToolProfile.dll's
   DXFFileToToolProfile / DXFFileToToolProfileAndSort are NOT DECODED: ours reads the DXF with dxf_read and takes the ENTITIES
   section's LINE and ARC records on the layers CUT and NOCUT (the brief's layer names; the decompile lost the two literals), in file
   order, with no unit scaling (the DLL's isMetric use NOT DECODED; ScaleProfile(1.0) is a no-op, l.25601). Then as the lambda:
   OrientProfile(all, FindChainMaxX(all)); the entities of the two layers (CUT = A, NOCUT = B) collected, oriented by their own max
   x, then split into the A and B lists; dia = 2 maxX(A),
   len = max(maxY(A), maxY(B)), cut = maxY(A); then (FUN_18013e860) SortProfile (false -> 50), TrimToXValue(0, false),
   ValidateProfileQuadrant (false -> 50). 0 or the status (50) */
static int dxf_profile(const char *path, TpSeg *out, int max, int *nout, double *dia, double *len, double *cut) {
    Dxf d; char err[256]; *nout = 0;
    if (dxf_read(path, &d, err, sizeof err)) return 50;   /* (the DLL load / parse failure: status 50, PerformActionOnDXFImportModule) */
    static TpSeg a[2048], b[2048], ab[2048]; static char isa[2048]; int na = 0, nb = 0, n = 0, nab = 0;
    for (int i = d.ent0; i < d.ent0 + d.nent; i++) {
        const DxfEnt *e = &d.e[i]; const char *ly = dxf_val(&d, e, 8); char up[64] = "";
        for (int k = 0; ly && ly[k] && k < 63; k++) { up[k] = (char)toupper((unsigned char)ly[k]); up[k + 1] = 0; }   /* Ordinal_8263 (MakeUpper) */
        int A = !strcmp(up, "CUT"), B = !strcmp(up, "NOCUT");
        if (!A && !B) continue;
        TpSeg q; memset(&q, 0, sizeof q);
        if (!strcmp(e->type, "LINE")) { q.type = 2; q.x0 = dxf_num(&d, e, 10, 0); q.y0 = dxf_num(&d, e, 20, 0); q.x1 = dxf_num(&d, e, 11, 0); q.y1 = dxf_num(&d, e, 21, 0); }
        else if (!strcmp(e->type, "ARC")) {   /* DXF ARC: centre 10 / 20, radius 40, start 50 / end 51 degrees counter-clockwise */
            q.type = 4; q.cx = dxf_num(&d, e, 10, 0); q.cy = dxf_num(&d, e, 20, 0); q.r = dxf_num(&d, e, 40, 0);
            double s0 = dxf_num(&d, e, 50, 0), s1 = dxf_num(&d, e, 51, 0), sw = s1 - s0; while (sw <= 0) sw += 360.0;
            q.a0 = s0 * M_PI / 180.0; q.sw = sw * M_PI / 180.0;
            q.x0 = q.cx + q.r * cos(q.a0); q.y0 = q.cy + q.r * sin(q.a0); q.x1 = q.cx + q.r * cos(q.a0 + q.sw); q.y1 = q.cy + q.r * sin(q.a0 + q.sw);
        } else continue;
        if (n < max && n < 2048) out[n++] = q;
        if (nab < 2048) { isa[nab] = (char)A; ab[nab++] = q; }
    }
    dxf_free(&d);
    if (n == 0) return 50;
    tpc_orient(out, n, tpc_max_x(out, n));
    tpc_orient(ab, nab, tpc_max_x(ab, nab));
    for (int k = 0; k < nab; k++) { if (isa[k]) a[na++] = ab[k]; else b[nb++] = ab[k]; }
    *dia = na ? tpc_max_x(a, na) * 2 : 0; double ya = na ? tpc_max_y(a, na) : 0, yb = nb ? tpc_max_y(b, nb) : 0;
    *len = na || nb ? fmax(na ? ya : yb, nb ? yb : ya) : 0; *cut = ya;
    if (!tpc_sort(out, n)) return 50;
    n = tpc_trim_x(out, n, 0.0, 0, max);
    if (!tpc_valid_quadrant(out, n)) return 50;
    *nout = n; return 0;
}
/* TlToolViewModel.DoUpdateValuesFromBoundingBox (TlToolViewModel.cs:1051-1070) and the endmill override (TlToolEndmillViewModel.cs:
   284-302): the 4-argument form calls the 2-argument one (virtual), then OD = cutDiameter, CuttingDepth = ShoulderLength = cutLength */
static void update_from_bbox(Tool *t, double d, double l, double cutd, double cutl) {
    int rc = t->is_metric ? 5 : 6;                                    /* GetRoundingConstant :985 */
    t->dia = t->shoulder_dia = t->arbor_dia = d; t->oal = l;
    t->flute_len = net_round(l / 3.0, rc); t->shoulder_len = t->flute_len;
    t->shank_type = 0; t->taper_len = 0.0; t->neck_dia = d;
    switch (t->type) {                                                /* ToolTypeList */
    case 10: t->radius_type = 0; t->corner_r = 0.0; break;             /* FlatEndmill: NoCornerRadius */
    case 19: t->radius_type = 2; t->corner_r = net_round(t->dia / 4.0, rc); break;   /* BullNosedEndmill: CornerRadius */
    case 11: t->radius_type = 3; t->corner_r = t->dia / 2.0; break;    /* SphericalBallNosedEndmill: FullRadius */
    }
    t->dia = cutd; t->flute_len = t->shoulder_len = cutl;
}
/* MastercamToolProfileLoader.RetrieveProfileFromDxf (:89-105) + UpdateToolData(tool, file, profile, maintainLink false): StoreProfileInItem,
   IsCustom, ToolFileName = GeometryFile = the file, CustomDisplayType 3; then with UPD the bounding box from the stored rows (2 max x),
   the native len, dia and cut depth, each Math.Round to 3 places (metric) or 4 (inch). ImportCustomProfile (ToolWizardPageViewModel
   :733-760): code 50 -> ShowErrorMessage; success -> ModelIsDirty */
static void do_import(const char *path, int upd) {
    Tool *t = &tedit; static TpSeg s[2048]; int n = 0; double dia = 0, len = 0, cut = 0;
    if (dxf_profile(path, s, 2048, &n, &dia, &len, &cut) || !store_profile(t, s, n)) { tw_gaf_err = TW_CUSTOM_ERR; return; }
    t->lib.is_custom = 1; snprintf(t->lib.geom, sizeof t->lib.geom, "%s", path); t->lib.display_type = 3; t->lib.prof_edit = 1;
    if (upd) {
        TpSeg q[TL_PROF_MAX]; tpc_from_rows(t->lib.prof, t->lib.nprof, q);
        int pl = t->is_metric ? 3 : 4;
        update_from_bbox(t, net_round(tpc_max_x(q, t->lib.nprof) * 2.0, pl), net_round(len, pl), net_round(dia, pl), net_round(cut, pl));
    }
    tw_gaf_err = NULL; tw_autoname(t, &tws);
}
/* LoadCustomToolProfileFromFileIntoTool (MastercamToolProfileLoader.cs:162-210), the file from RetrieveCustomProfileFile: empty, missing
   or no extension -> nothing; a .dxf: prompt() (PromptOverwriteParametricValues :724-731: creating -> true, else the warning; «Do not
   show» set -> true; No -> false, the import goes on), then RetrieveProfileFromDxf. Other extensions (RetrieveCustomProfileFromFile:
   STEP / Mastercam files) NOT DECODED: nothing */
void tw_import_file(const char *path) {
    FILE *f = path && path[0] ? fopen(path, "rb") : NULL; if (!f) return; fclose(f);
    const char *ext = strrchr(path, '.'); if (!ext || strchr(ext, '/')) return;
    if (strcasecmp(ext, ".dxf")) return;
    if (tws.creating || tw_warn_import_off) { do_import(path, 1); return; }
    snprintf(tw_import_path, sizeof tw_import_path, "%s", path); tw_warn_import = 1;
}
void tw_import_answer(int yes, int dont) { if (!tw_warn_import) return; tw_warn_import = 0; if (yes) tw_warn_import_off = dont; do_import(tw_import_path, yes); }

/* SelectLevel (SelectMastercamLayerService / SelectLevelViewModel, canAdd for export): the rows of RetrieveLevelData (MastercamCallback
   .cs:238: LevelName, LevelNumber, NumEnts) */
int tw_level_rows(TwLevelRow *r, int max) {
    int n = 0;
    for (int i = 0; i < F.nlvls && n < max; i++) {
        TwLevelRow *q = &r[n++]; q->num = F.lvls[i].level; snprintf(q->name, sizeof q->name, "%s", mcam_level_named(&F.lvls[i]) ? F.lvls[i].name : "");
        q->nents = 0; for (int k = 0; k < F.nents; k++) q->nents += F.ents[k].level == q->num;
    }
    return n;
}
/* ToolWizardPageViewModel.OnSaveToLayerClick (:780-799) -> ExportProfileToLayer (MastercamToolProfileLoader.cs:140-160): the profile
   (GetProfileFromTool :70-82: custom with no rows -> none; not custom -> the parametric one; else the rows); none -> true, nothing done;
   the level (0 = the dialog cancelled -> false, no message); MastercamCallback.ExportProfileToLevel (:401-437): a new level -> setLevel(n,
   0, 1) + setName(the typed name); SaveProfileToEntDB (:649-780): lines (type 2) skipped when |p2 - p1| < tol, arcs: restrict_angle(0,
   2 pi) the start, the sweep clamped to [-2 pi, 2 pi], skipped when |sw| r < tol or r < 0; store_ent(colour = the row's, the level,
   main_attrib with style 1 / width 1). Export false -> «Exporting tool profile failed.»; true -> UpdateToolData(.., maintainLink true):
   StoreProfileInItem, IsCustom, CustomLevel = n, CustomDisplayType 2; ModelIsDirty */
void tw_save_level(int num, const char *name) {
    Tool *t = &tedit; static TpSeg s[2048]; int n = 0;
    if (t->lib.is_custom && (!t->lib.nprof || !t->lib.prof)) return;
    if (!t->lib.is_custom) { TpParams p; tp_params_from_tool(t, &p); if (tp_build(&p, s, 2048, &n) != TP_OK) n = 0; }
    else { n = t->lib.nprof; tpc_from_rows(t->lib.prof, n, s); }
    if (n <= 0 || num <= 0) return;
    static TlProfSeg rows[2048]; if (t->lib.is_custom) memcpy(rows, t->lib.prof, sizeof *rows * n); else tpc_to_rows(s, n, rows, 0);
    /* TMUI-6: LevelData::setLevel(n, visible 0, create 1) (mastercam.dll 0x180246ba0, decomp/levels/mastercam_leveldata.c l.146-210): a missing level
       made HIDDEN, appended, not active; setName 0x180246f10 cuts the name to 300 characters */
    if (!mcam_level(&F, num)) { char nm[301]; snprintf(nm, sizeof nm, "%.300s", name ? name : ""); mcam_level_set(&F, num, 0); mcam_level_setname(&F, num, nm); F.lvl_dirty = 1; }
    int from = F.nents, ok = 1; const double tol = EX_TOL; V3 z0 = { 0, 0, 0 };
    for (int k = 0; k < n && ok; k++) {
        const TlProfSeg *r = &rows[k];
        if (r->type == 2) {
            if (hypot(r->x1 - r->x0, r->y1 - r->y0) < tol) continue;
            ok = mcam_new_ent(&F, E_LINE, (V3){ r->x0, r->y0, 0 }, (V3){ r->x1, r->y1, 0 }, z0, 0, 0, 0, num, r->color) >= 0;
        } else {
            double sa = fmod(r->a0, 2 * M_PI); if (sa < 0) sa += 2 * M_PI;
            double sw = r->sw > 2 * M_PI ? 2 * M_PI : r->sw < -2 * M_PI ? -2 * M_PI : r->sw;
            if (fabs(sw) * r->r < tol || r->r < 0) continue;
            ok = mcam_new_ent(&F, E_ARC, z0, z0, (V3){ r->x0, r->y0, 0 }, r->r, sa, sw, num, r->color) >= 0;
        }
    }
    if (F.nents > from) { undo_ents_added(from); doc_dirty = 1; overlay_dirty = 1; }
    if (!ok) { tw_gaf_msg = "Exporting tool profile failed."; return; }   /* ApplicationStrings.ExportToolProfileFailure_Message */
    Tool keep = *t;
    if (!store_profile(t, s, n)) { *t = keep; tw_gaf_err = TW_CUSTOM_ERR; return; }   /* InvalidToolException -> ShowErrorMessage */
    t->lib.is_custom = 1; t->lib.geom_level = num; t->lib.display_type = 2; t->lib.prof_edit = 1;
    tw_gaf_err = NULL; tw_autoname(t, &tws);
}

/* Finish: the tool goes to the library (a library tool) or the part */
void tw_finish(void) {
    Tool *t = &tedit;
    /* record +6 «Rad. Type» from TlRadiusType for the TlToolEndmill family (all 280 mill_mm.tooldb tools: corner radius 2 ->
       1, full radius 3 -> 2, else 0) */
    if ((t->type >= 10 && t->type <= 19) || t->type == 21) t->rad_type = t->radius_type == 2 ? 1 : t->radius_type == 3 ? 2 : 0;
    if (tm_lib_tool_edit != -1 && tlib_ok) {           /* a library tool: written to the library (TlToolLibraryX) */
        if (tm_lib_tool_edit >= 0 && tm_lib_tool_edit < tlib.n) { free(tlib.t[tm_lib_tool_edit].holder_rz); tool_copy(&tlib.t[tm_lib_tool_edit], t); }
        else toollib_add(&tlib, t);
        tm_lib_write(); tedit_close(); return;
    }
    int clash = -1; for (int i = 0; i < F.ntools; i++) if (i != tedit_index && F.tools[i].num == t->num) clash = i;
    if (clash >= 0) {   /* mccore TpToolList::WarnOfDuplicateToolNumbers @1808f6250: message_box_ok(text, 5583, 3) with text =
                           "%s%ld\n\n%s" of mccoreres 5583, the number and CreateToolDescription of the other tool (the
                           loaded 5573 is not used). Mastercam then keeps the tool; here ops find tools by number, so the
                           edit stays open (deviation) */
        char d[200]; cui_tm_describe(&F.tools[clash], d, sizeof d, 0);
        message("Duplicate tool numbers!", "Duplicate tool numbers!%d\n\n%s", t->num, d); return; }
    int idx = tedit_index;
    if (idx < 0) { idx = part_add_tool(t); doc_dirty = 1; if (idx >= 0) tm_part_sel = idx; tedit_close();
                   tp_new_tool_done();   /* from the op's Tool page: AddNewTool (mccore 0x180882990, decomp/mccore_toolpage.c l.2897-2903)
                                            FillList + SetSelectedTool(the new slot) + UWM_TOOL_CHANGED - here, not when the front end next
                                            builds the Tool page (threadmill_video_compare.md gap 2: the op kept its old tool) */
                   return; }
    /* a part tool edited (ToolPageBase::EditTool 0x180883900 / CToolListBoth::EditPartTool FUN_180874750 -> ToolSystem slot 23 FUN_180a9a5e0
       with update = 1: the wizard (slot 22), then the AssemblyChangedProcessor FUN_180a449c0 (old assembly, edited one); ts23.c in the doc's
       decomp list, formats/opdlg_port_audit.md 18.8): unchanged (TlObject::operator==) -> nothing; the ops that use the tool's slot
       (list_op_by_toolID, FUN_180a44880): 0 or 1 -> the tool updated in place (FUN_180a44f90) and that op checked (FUN_180a45440); more ->
       dialog 10293 "Assembly Has Changed" asks first (ua_* below) */
    if (tool_same_edit(&F.tools[idx], t)) { tedit_close(); ua_done(idx, 1); return; }   /* (FUN_180a9a5e0 still returns 1: EditTool's refresh runs) */
    if (tool_users(F.tools[idx].num) > 1) {
        free(ua_tool.holder_rz); memset(&ua_tool, 0, sizeof ua_tool); tool_copy(&ua_tool, t); ua_index = idx;
        ua_offs = t->len_off != F.tools[idx].len_off || t->dia_off != F.tools[idx].dia_off;   /* FUN_180a448e0: L / D offset numbers changed */
        ua_pending = 1; ua_choice = 0;                    /* FUN_180862680: +0x42e0 = 0; OnInitDialog FUN_1808628e0 checks 10305 */
        tedit_close(); return;
    }
    tw_update_in_place(idx, t);
    tedit_close();
    ua_done(idx, 1);
}

/* the ops that use part tool number NUM (list_op_by_toolID over the main op list: ours by number - the ops made / taken over here and
   Mastercam's stored ops not taken over) */
int tool_users(int num) {
    int n = 0;
    for (int k = 0; k < ncamops; k++) if (camops[k]->p.tool_num == num) n++;
    for (int i = 0; i < F.nops; i++) {
        if (F.ops[i].tool != num) continue;
        int mine = 0; for (int j = 0; j < ncamops; j++) if (camops[j]->op_index == i) mine = 1;
        if (!mine) n++;
    }
    return n;
}
/* TlObject::operator== stand-in: the whole record and its holder outline (as the op dialog's tool_same) */
int tool_same_edit(const Tool *a, const Tool *b) {
    Tool x, y; memcpy(&x, a, sizeof x); memcpy(&y, b, sizeof y); x.holder_rz = y.holder_rz = NULL;
    if (memcmp(&x, &y, sizeof x)) return 0;
    int an = a->holder_rz ? a->holder_n : 0, bn = b->holder_rz ? b->holder_n : 0;
    return an == bn && (!an || !memcmp(a->holder_rz, b->holder_rz, sizeof(double) * 2 * an));
}
/* FUN_180a44f90 (the assembly updated in place) + FUN_180a45440 for every op that uses it (regen_ops_for_tool) */
void tw_update_in_place(int idx, const Tool *t) {
    int oldnum = F.tools[idx].num; free(F.tools[idx].holder_rz); tool_copy(&F.tools[idx], t);
    for (int k = 0; k < ncamops; k++) if (camops[k]->p.tool_num == oldnum) { camops[k]->p.tool_num = t->num; if (camops[k]->edit && !camops[k]->dirty) camops[k]->edit->p.tool_num = t->num; }
    doc_dirty = 1; tm_part_sel = idx; regen_ops_for_tool(F.tools[idx].num);
}

/* mccoreres dialog 10293 "Assembly Has Changed" (TlUpdateAssemblyDlg, ctor FUN_180862680; message map 0x180df3f50: 10305 -> +0x42e0 = 0
   (0x1808628a0), 10306 -> 1 (0x180862880), 10307 -> 2 (0x180862890), WM_CLOSE / Esc -> 2 (FUN_1808628b0 / FUN_180862920); OK ends it with
   the value). FUN_180a449c0 then: 0 -> FUN_180a44f90 + FUN_180a45440 (every op); 1 -> FUN_180a44640 (a new assembly: ResetIDs, the machine
   group's +0x11b8 "Assign tool numbers sequentially" set -> the lowest free tool number (ToolSystem slot 75, toolmanager_ui.md 1.5.7), else
   the number kept, then added); 2 -> nothing (FUN_180a9a5e0 returns 0: the edit is dropped). Not 2 and the L / D offset numbers changed with
   the control's AddToToolRegister != 1 (FUN_180a448e0) -> FUN_180a44770's notice (mccoreres 382 + "\n" + 383). Modal in Mastercam; here the
   front end shows it while ua_pending (ua_answer = its OK). */
int ua_pending, ua_choice, ua_offs, ua_index = -1;
Tool ua_tool;
int otp_wait_edit = -1;                             /* menu 1247 Edit tool... (EditTool): the op dialog's tool index while its wizard runs */
void ua_answer(void) {
    if (!ua_pending) return;
    ua_pending = 0;
    int idx = ua_index, ch = ua_choice, res = idx;
    if (idx < 0 || idx >= F.ntools) { free(ua_tool.holder_rz); memset(&ua_tool, 0, sizeof ua_tool); otp_wait_edit = -1; return; }
    if (ch == 0) tw_update_in_place(idx, &ua_tool);
    else if (ch == 1) {
        /* FUN_180a44640: TlObject::ResetIDs (a new assembly: no slot / IDs yet - given by the save) and the add; numbering as part_add_tool's
           PrepareNewAssemblyByMachine (sequential -> lowest free number) */
        Tool n; memset(&n, 0, sizeof n); tool_copy(&n, &ua_tool); n.slot = 0; n.has_guid = 0;
        if (!grp_assign_seq()) n.num = ua_tool.num;       /* (the number kept; part_add_tool renumbers on a clash: ours, see opdlg_port_audit.md 18.8 question) */
        res = part_add_tool(&n); free(n.holder_rz);
        if (res >= 0) { tm_part_sel = res; doc_dirty = 1; } else res = idx;
    }
    int caddreg = F.ctl_found ? F.ctl_addreg : -1;
    if (ch != 2 && ua_offs && caddreg >= 0 && caddreg != 1)
        message("", "The following settings will not be modified:\n- Offsets (\"Add to tool\" currently set in control definition)");   /* mccoreres 382 / 383 */
    free(ua_tool.holder_rz); memset(&ua_tool, 0, sizeof ua_tool); ua_index = -1;
    ua_done(res, ch != 2);
}
/* the end of ToolPageBase::EditTool when the wizard was opened from the op dialog's menu 1247: on success (FUN_180a9a5e0 != 0) FillList(slot),
   SetSelectedTool(slot) = GetToolProperty (the op's tool info from the tool: diameter, corner radius, ...) + CalcSpeedFeed (feeds / speeds from
   the source) + RunMachineDefChecks, then SetPageDataChanged(1) (vtable +0x388). IDX = the tool the dialog now has (a new assembly: the new one) */
void ua_done(int idx, int ok) {
    int w = otp_wait_edit; otp_wait_edit = -1;
    if (w < 0 || !ok || !show_params || idx < 0 || idx >= F.ntools) return;
    tp_pick(idx);
    pp_tstate[PG_TOOL] = 1;                             /* SetPageDataChanged(1): the Tool page's tree item, Apply */
}

/* ---- Finalize Properties (2.9, ToolPropertiesView: the Operation expander left, General + the type panel right
   (ToolPropertyDataTemplateSelector)), in mcamui's row order. Edit boxes commit as ToolEditBoxConverter (2.5: a plain
   number >= 0, else the old value stays); the ids are mcamui's edit-box ids. ---- */
static const char *const TW_DIRS[3] = { "Clockwise", "Counterclockwise", "Static" };   /* SpindleDirectionList */
static const char *const TW_HELIX[4] = { "None", "Up", "Down", "Compression" };        /* HelixTypeList */
static const char *const TW_CYCLES[20] = { "Drill/Counterbore", "Peck Drill", "Chip Break", "Tap", "Bore #1", "Bore #2", "Fine Bore (Shift)",
    "Rigid Tapping Cycle", "Custom Cycle 9", "Custom Cycle 10", "Custom Cycle 11", "Custom Cycle 12", "Custom Cycle 13",
    "Custom Cycle 14", "Custom Cycle 15", "Custom Cycle 16", "Custom Cycle 17", "Custom Cycle 18", "Custom Cycle 19", "Custom Cycle 20" };   /* CannedCycleTypeList */
static char tw_mats[32][32]; static const char *tw_mat_items[33]; static int tw_nmats = -1;
int tw_materials(const char *const **items) {         /* DatabaseCatalog.tooldb tool materials by name (read once) */
    if (tw_nmats < 0) { tw_nmats = toollib_catalog_materials(tw_mats, 32); for (int i = 0; i < tw_nmats; i++) tw_mat_items[i] = tw_mats[i]; }
    *items = tw_mat_items; return tw_nmats;
}
int tw_prop_rows(const Tool *t, TwPRow *o, int cap) {
    int n = 0, metric = t->is_metric != 0;
#define P(k, i, l, c) do { if (n < cap) { o[n].kind = k; o[n].id = i; o[n].label = l; o[n].col = c; o[n].tip = NULL; } n++; } while (0)
    P(TWP_GROUP, 0, "Operation", 0);
    P(TWP_INT, 100, "Tool number:", 0); P(TWP_INT, 101, "Length offset:", 0); P(TWP_INT, 102, "Diameter offset:", 0); P(TWP_INT, 103, "Head number:", 0);
    P(TWP_NUM, 104, metric ? "CS:" : "SFM:", 0); P(TWP_NUM, 105, "FPT:", 0); P(TWP_INT, 106, "Number of flutes:", 0);
    P(TWP_NUM, 107, "Feed rate:", 0); P(TWP_NUM, 108, "Plunge rate:", 0); P(TWP_NUM, 109, "Retract rate:", 0); P(TWP_INT, 110, "Spindle speed:", 0);
    P(TWP_COMBO, 130, "Spindle direction:", 0); P(TWP_COMBO, 131, "Material:", 0);
    P(TWP_NUM, 111, "Cutting speed adjustment:", 0); P(TWP_NUM, 112, "FPT adjustment:", 0);
    /* toolpropertiesview.baml (Operation expander, advanced content): row 4 Button "Coolant" (75 x 23, tooltip
       "Canned text coolant settings", EditCoolantCommand -> EditCoolantService.EditCoolant), row 6 CheckBox
       "Metric" (ToolMetric, IsChecked = EntitySelected.IsMetric, tooltip GeneralMetricTextBox_ToolTip) */
    P(TWP_BUTTON, 132, "Coolant", 0); if (n <= cap) o[n - 1].tip = "Canned text coolant settings";
    P(TWP_CHECK, 133, "Metric", 0); if (n <= cap) o[n - 1].tip = "Select the checkbox if the assembly is metric. Leave the checkbox unchecked if the assembly is inches.";
    P(TWP_GROUP, 0, "General", 1);
    P(TWP_TEXT, 140, "Name:", 1); P(TWP_TEXT, 141, "Description:", 1);
    /* toolpropertiesview.baml General grid row 4: TextBlock GeneralMfgNameTextBlock_Text "Manufacturer name:" and a CatalogDataManagerView
       (catalogdatamanagerview.baml: ComboBox SelectionBox, DisplayMemberPath Name, SelectedValuePath ID, ItemsSource Items, SelectedValue
       = SelectedItem two-way) with DataContext ManufacturerManager = ItemManufacturerDataManagerViewModel (SelectedItem =
       TlAssemblyItemViewModel.TlManufacturerID). NOT PORTED: the Add button (Button_3, "Add a new manufacturer to the list.") and the
       items' Edit / Remove buttons (CatalogDataEditor) */
    P(TWP_COMBO, 138, "Manufacturer name:", 1);
    P(TWP_TEXT, 142, "Manufacturer's tool code:", 1);
    P(TWP_NUM, 113, "Required pilot diameter:", 1); P(TWP_NUM, 114, "Helix Angle:", 1); P(TWP_COMBO, 134, "Helix Type:", 1);
    P(TWP_TEXT, 143, "Chuck:", 1);
    int ty = t->type;
    int milling = (ty >= 10 && ty <= 19) || ty == 21 || ty == 23 || ty == 25 || ty == 24 || ty == 0;
    int hole = tool_is_drill(ty) || ty == 6 || ty == 7;
    if (ty == 24) { P(TWP_GROUP, 0, "Thread milling", 1); P(TWP_NUM, 115, "Thread root diameter:", 1); }
    if (ty == 4 || ty == 5) { P(TWP_GROUP, 0, "Tapping", 1); P(TWP_NUM, 115, "Thread root diameter:", 1); }
    if (ty == 7) { P(TWP_GROUP, 0, "Boring", 1); P(TWP_NUM, 116, "Shift value (% dia):", 1); }
    if (ty == 6) P(TWP_GROUP, 0, "Reaming", 1);
    if (ty != 4 && ty != 5 && ty != 6 && ty != 7 && hole) P(TWP_GROUP, 0, "Drilling", 1);
    if (milling) {
        P(TWP_GROUP, 0, "Milling", 1);
        P(TWP_CHECK, 135, "Rough Tool", 1); P(TWP_CHECK, 136, "Finish Tool", 1);
        P(TWP_NUM, 117, "Rough XY step (%):", 1); P(TWP_NUM, 118, "Rough Z step (%):", 1); P(TWP_NUM, 119, "Finish XY step (%):", 1); P(TWP_NUM, 120, "Finish Z step (%):", 1);
    }
    if (hole) {
        P(TWP_GROUP, 0, "Holemaking", 1);
        P(TWP_NUM, 121, "Peck 1 (% dia):", 1); P(TWP_NUM, 122, "Peck 2 (% dia):", 1); P(TWP_NUM, 123, "Peck clearance (%):", 1);
        P(TWP_NUM, 124, "Dwell:", 1); P(TWP_NUM, 125, "Chip break (% dia):", 1); P(TWP_COMBO, 137, "Cycle:", 1);
    }
#undef P
    return n < cap ? n : cap;
}
double tw_prop_get(const Tool *t, int id) {           /* the value an edit box shows */
    switch (id) {
    case 100: return t->num; case 101: return t->len_off; case 102: return t->dia_off; case 103: return t->head_num;
    case 104: return tw_sfm(t); case 105: return tw_fpt(t); case 106: return t->flutes; case 107: return t->feed;
    case 108: return t->plunge; case 109: return t->retract; case 110: return t->rpm; case 111: return t->sfm_adj; case 112: return t->fpt_adj;
    case 113: return t->req_pilot_dia; case 114: return t->helix_angle; case 115: return t->root_dia; case 116: return t->shift;
    case 117: return t->step_rxy; case 118: return t->step_rz; case 119: return t->step_fxy; case 120: return t->step_fz;
    case 121: return t->peck1; case 122: return t->peck2; case 123: return t->peck_clear; case 124: return t->dwell; case 125: return t->chipbreak;
    }
    return 0;
}
/* the shown text: ints "%d"; numbers Math.Round(v, metric 5 / inch 6), invariant culture (mcamui tw_edit_num) */
void tw_prop_text(const Tool *t, int id, int is_int, char *b, size_t n) {
    double v = tw_prop_get(t, id);
    if (is_int) snprintf(b, n, "%d", (int)v);
    else { double r = t->is_metric ? 1e5 : 1e6; snprintf(b, n, "%.15g", nearbyint(v * r) / r); }
}
/* the edit boxes' commit rules (mcamui tw_edit_txt / tw_edit_int): a number box takes a plain number >= 0 (expressions,
   GAFControlHwndHost.EvaluateExpression, are NOT DECODED); an integer box a whole number within +-1e9 */
int tw_parse_num(const char *s, double *out) {
    char *e; double d = strtod(s, &e); while (*e == ' ') e++;
    if (e != s && !*e && isfinite(d) && d >= 0) { *out = d; return 1; }
    return 0;
}
int tw_parse_int(const char *s, long *out) {
    char *e; long d = strtol(s, &e, 10);
    if (e != s && !*e && d > -1000000000L && d < 1000000000L) { *out = d; return 1; }
    return 0;
}
void tw_prop_set(Tool *t, int id, double dv) {        /* a committed edit (the value already passed the box's own rule) */
    int iv = (int)dv;
    switch (id) {
    case 100: tw_set_tool_number(t, &tws, iv); break;
    case 101: t->len_off = iv; break; case 102: t->dia_off = iv; break; case 103: t->head_num = iv; break;
    case 104: tw_set_sfm(t, dv); break; case 105: tw_set_fpt(t, dv); break;
    case 106: if (iv >= 0) tw_set_flutes(t, iv); break;
    case 107: tw_set_feed(t, dv); break; case 108: t->plunge = dv; break; case 109: t->retract = dv; break;
    case 110: if (iv >= 0) tw_set_rpm(t, iv); break;
    case 111: t->sfm_adj = dv; break; case 112: t->fpt_adj = dv; break;
    case 113: if (dv <= t->dia) t->req_pilot_dia = dv; break;   /* ToolEditBoxConverterWithMax: max = OverallDiameter */
    case 114: t->helix_angle = dv; break; case 115: t->root_dia = dv; break; case 116: t->shift = dv; break;
    case 117: t->step_rxy = dv; break; case 118: t->step_rz = dv; break; case 119: t->step_fxy = dv; break; case 120: t->step_fz = dv; break;
    case 121: t->peck1 = dv; break; case 122: t->peck2 = dv; break; case 123: t->peck_clear = dv; break; case 124: t->dwell = dv; break; case 125: t->chipbreak = dv; break;
    }
}
static const TlMfr *tw_mfr_tab;
int tw_prop_combo(const Tool *t, int id, const char *const **items, int *cur) {
    if (id == 130) { *items = TW_DIRS; *cur = t->spindle_dir >= 0 && t->spindle_dir < 3 ? t->spindle_dir : 0; return 3; }
    if (id == 134) { *items = TW_HELIX; *cur = t->helix_type >= 0 && t->helix_type < 4 ? t->helix_type : 0; return 4; }
    if (id == 137) { *items = TW_CYCLES; *cur = t->cycle >= 0 && t->cycle < 20 ? t->cycle : 0; return 20; }
    if (id == 131) { int nm = tw_materials(items); *cur = -1; for (int i = 0; i < nm; i++) if (!strcmp(tw_mats[i], t->mat_name)) *cur = i; return nm; }
    if (id == 138) {   /* SelectedValue = the tool's TlManufacturerID: no item with that ID (or none set) = no selection (-1) */
        static TlMfr m[256]; static const char *it[256]; static int nm = -1;
        if (nm < 0) { nm = toollib_catalog_manufacturers(m, 256); for (int i = 0; i < nm; i++) it[i] = m[i].name; }
        *items = it; *cur = -1; for (int i = 0; i < nm; i++) if (t->has_mfr && !memcmp(m[i].id, t->mfr, 16)) *cur = i;
        tw_mfr_tab = m; return nm;
    }
    *items = NULL; *cur = 0; return 0;
}
void tw_prop_set_combo(Tool *t, int id, int ns) {      /* the combos' setters (the material: only a change; a blank one stays blank on item 0) */
    const char *const *items; int cur, n = tw_prop_combo(t, id, &items, &cur);
    if (ns < 0 || ns >= n) return;
    if (id == 130) { if (ns != cur) t->spindle_dir = ns; }
    else if (id == 134) { if (ns != cur) t->helix_type = ns; }
    else if (id == 137) { if (ns != cur) t->cycle = ns; }
    else if (id == 131) { if (ns != cur && (cur >= 0 || ns != 0)) snprintf(t->mat_name, sizeof t->mat_name, "%s", tw_mats[ns]); }
    else if (id == 138) { if (ns != cur) { memcpy(t->mfr, tw_mfr_tab[ns].id, 16); t->has_mfr = 1; } }   /* SetSelectedId: TlManufacturerID := the item's ID */
}
int tw_prop_check(const Tool *t, int id) { return id == 133 ? t->is_metric != 0 : id == 135 ? t->is_rough != 0 : id == 136 ? t->is_finish != 0 : 0; }
void tw_prop_set_check(Tool *t, int id, int on) { if (id == 133) t->is_metric = on; else if (id == 135) t->is_rough = on; else if (id == 136) t->is_finish = on; }
char *tw_prop_str(Tool *t, int id, size_t *cap) {     /* the text fields' buffers */
    switch (id) {
    case 140: *cap = sizeof t->name; return t->name; case 141: *cap = sizeof t->desc; return t->desc;
    case 142: *cap = sizeof t->mfg_code; return t->mfg_code; case 143: *cap = sizeof t->chuck; return t->chuck;
    }
    *cap = 0; return NULL;
}
void tw_prop_set_str(Tool *t, int id, const char *s) {   /* the Name goes through its setter (name_manual, 2.8) */
    size_t cap; char *b = tw_prop_str(t, id, &cap); if (!b) return;
    if (id == 140) { if (strcmp(s, t->name)) tw_set_name(t, &tws, s); }
    else snprintf(b, cap, "%s", s);
}

/* Coolant dialog (toolmanager.database: CoolantView.baml, CoolantViewModel, TlCoolantViewModel, EditCoolantService,
   CoolantParameters, CoolantStrings.resx). Title "Coolant"; expander "Standard Coolant" with Flood / Mist / Thru-tool
   combos (items On / Off = CoolantParameters.<X>On / Off, the parameterless constructor's labels: this program has no
   host that passes the control definition's coolant labels); expander "Custom Coolant" with Flood, Mist, Thru-tool,
   Custom 1..7 (state On / Off / Ignore, time Before / With / After); Help, OK, Cancel (72 wide).
   Standard Coolant = TlCoolant.OldStyle (flags 8 off, 16 flood, 32 mist, 64 thru-tool): a combo shows On when OldStyle
   equals its flag, else Off; setting On writes the flag, Off writes 8 (only when the value changes); Flood is enabled
   only while Mist and Thru-tool are Off (OldStyleFloodEnabled), and so on. EditCoolant edits a copy, OK keeps it.
   NOT DONE (greyed): the Custom Coolant rows (TlCoolant Flood / FloodPos ... Custom7Pos are not kept by this program's
   tool record), Help (help topic 75007). */
TwCool cool;
const char *const COOL_ONOFF[2] = { "On", "Off" };
const char *const COOL_NAMES[3] = { "Flood", "Mist", "Thru-tool" };
const char *const COOL_CNAMES[10] = { "Flood", "Mist", "Thru-tool", "Custom 1", "Custom 2", "Custom 3", "Custom 4", "Custom 5", "Custom 6", "Custom 7" };
static const int COOL_FLAG[3] = { 16, 32, 64 };
int coolant_is_open(void) { return cool.open; }
void coolant_dlg_open(Tool *t) {
    cool.open = 1; cool.t = t;
    cool.style = t->coolant_style ? t->coolant_style : (t->coolant ? 16 : 8);
}
int cool_idx(int i) { return cool.style == COOL_FLAG[i] ? 0 : 1; }   /* the combo's item: 0 On, 1 Off */
int cool_enabled(int i) { return cool_idx((i + 1) % 3) != 0 && cool_idx((i + 2) % 3) != 0; }
void cool_set(int i, int ns) { if (cool_enabled(i) && ns != cool_idx(i)) cool.style = ns == 0 ? COOL_FLAG[i] : 8; }
void cool_ok(void) { cool.t->coolant_style = cool.style; cool.t->coolant = cool.style == 16; cool.open = 0; }
void cool_cancel(void) { cool.open = 0; }

/* the wizard's MCAMUI_SCRIPT "show:" steps (was mcamui run_script) + ours (phase 7): twprop:ID=V, twstd:I, twwarn:Y|N|dY,
   twback, twnext, twgo:P, twpick:T (a page-1 type through tw_pick_type), cool:I=K, coolok, coolcancel, twcancel, twdump */
int cui_tw_show_step(const char *arg) {
    if (!strncmp(arg, "twtype:", 7) && tedit_index > -2) { tw_new_type(&tedit, &tws, atoi(arg + 7), tedit.num, mcam_is_metric(&F)); tedit.has_extras = 1; }
    else if (!strncmp(arg, "twpage:", 7) && tedit_index > -2) tw_page = atoi(arg + 7);
    else if (!strcmp(arg, "coolant") && tedit_index > -2) coolant_dlg_open(&tedit);
    else if (!strcmp(arg, "twfinish") && tedit_index > -2) { tw_finish(); const Tool *x = F.ntools ? &F.tools[F.ntools - 1] : NULL;
        if (x) printf("    last tool T%d type %d D%g OAL %g FL %g name \"%s\" H%d D%d S%d F%g\n", x->num, x->type, x->dia, x->oal, x->flute_len, x->name, x->len_off, x->dia_off, x->rpm, x->feed); }
    else if (!strncmp(arg, "twset:", 6) && tedit_index > -2) { int f = atoi(arg + 6); const char *c = strchr(arg, '='); if (c) tw_set(&tedit, &tws, f, atof(c + 1)); }
    else if (!strncmp(arg, "tedit:", 6)) { int n = atoi(arg + 6); for (int i = 0; i < F.ntools; i++) if (F.tools[i].num == n) { tedit_open(i, &F.tools[i]); break; } }
    else if (!strncmp(arg, "twprop:", 7) && tedit_index > -2) {
        int id = atoi(arg + 7); const char *c = strchr(arg, '='); if (!c) return 1; c++;
        TwPRow r[64]; int n = tw_prop_rows(&tedit, r, 64), kind = -1;
        for (int k = 0; k < n; k++) if (r[k].id == id) kind = r[k].kind;
        if (kind == TWP_INT) { long d; if (tw_parse_int(c, &d)) tw_prop_set(&tedit, id, (double)d); }
        else if (kind == TWP_NUM) { double d; if (tw_parse_num(c, &d)) tw_prop_set(&tedit, id, d); }
        else if (kind == TWP_COMBO) tw_prop_set_combo(&tedit, id, atoi(c));
        else if (kind == TWP_CHECK) tw_prop_set_check(&tedit, id, atoi(c) != 0);
        else if (kind == TWP_TEXT) tw_prop_set_str(&tedit, id, c);
        else printf("    (no property %d)\n", id);
    }
    else if (!strncmp(arg, "twstd:", 6) && tedit_index > -2) { tw_std_refresh(&tedit); tw_std_choose(atoi(arg + 6)); }
    else if (!strncmp(arg, "twwarn:", 7)) { const char *a = arg + 7; tw_warn_answer(a[0] == 'Y' || a[1] == 'Y', a[0] == 'd'); }
    else if (!strncmp(arg, "twgaf:", 6) && tedit_index > -2) tw_gaf_click(atoi(arg + 6));   /* a GAF toolbar control (TWG_*) */
    else if (!strncmp(arg, "twtestcustom:", 13) && tedit_index > -2) {   /* tests only: a custom-profile tool state (is_custom, display type,
                                                                           profile rows) that this program cannot import (NOT PORTED) */
        int a = 0, b = 0, c = 0; sscanf(arg + 13, "%d,%d,%d", &a, &b, &c); tedit.lib.is_custom = a; tedit.lib.display_type = b;
        tl_prof_set(&tedit.lib, NULL, c < 0 ? 0 : c > TL_PROF_MAX ? TL_PROF_MAX : c); tedit.lib.prof_over = 0; }
    else if (!strncmp(arg, "twfile:", 7) && tedit_index > -2) { tw_file_req = 0; tw_import_file(arg + 7); }   /* tests: the file dialog's answer */
    else if (!strncmp(arg, "twimpwarn:", 10)) { const char *a = arg + 10; tw_import_answer(a[0] == 'Y' || a[1] == 'Y', a[0] == 'd'); }
    else if (!strncmp(arg, "twlevel:", 8) && tedit_index > -2) {   /* tests: the «Select Level» dialog's OK (N,name) - twlevel:0 = Cancel */
        tw_level_req = 0; int n = atoi(arg + 8); const char *c = strchr(arg + 8, ','); tw_save_level(n, c ? c + 1 : ""); }
    else if (!strcmp(arg, "twlevels")) { static TwLevelRow r[256]; int n = tw_level_rows(r, 256); printf("    levels:");
        for (int k = 0; k < n; k++) printf(" %d \"%s\" %d;", r[k].num, r[k].name, r[k].nents); printf("\n"); }
    else if (!strcmp(arg, "twprofdump") && tedit_index > -2) {   /* tests: the tool's custom profile rows */
        const TlLib *L = &tedit.lib; printf("    prof: custom %d display %d level %d scalable %d geom \"%s\" rows %d err \"%s\" msg \"%s\" warn_import %d\n", L->is_custom, L->display_type,
               L->geom_level, L->is_scalable, L->geom, L->nprof, tw_gaf_err ? tw_gaf_err : "", tw_gaf_msg ? tw_gaf_msg : "", tw_warn_import);
        for (int k = 0; L->prof && k < L->nprof && k < TL_PROF_MAX; k++) { const TlProfSeg *r = &L->prof[k];
            if (r->type == 2) printf("      L %.6f %.6f %.6f %.6f\n", r->x0, r->y0, r->x1, r->y1);
            else printf("      A c %.6f %.6f r %.6f a0 %.6f sw %.6f\n", r->x0, r->y0, r->r, r->a0, r->sw); }
        printf("      dims: D %.6g OAL %.6g flute %.6g shoulder %.6g sd %.6g ad %.6g nd %.6g corner %d r %.6g\n", tedit.dia, tedit.oal, tedit.flute_len,
               tedit.shoulder_len, tedit.shoulder_dia, tedit.arbor_dia, tedit.neck_dia, tedit.radius_type, tedit.corner_r);
    }
    else if (!strcmp(arg, "twoptsave")) tw_options_save();    /* tests: FinalizeInterop's save / InitializeInterop's load (tw_options_*) */
    else if (!strcmp(arg, "twoptload")) tw_options_load();
    else if (!strcmp(arg, "twback")) tw_back();
    else if (!strcmp(arg, "twnext")) tw_next();
    else if (!strncmp(arg, "twgo:", 5)) tw_goto(atoi(arg + 5));
    else if (!strncmp(arg, "twpick:", 7) && tedit_index > -2) tw_pick_type(atoi(arg + 7));
    else if (!strncmp(arg, "cool:", 5) && cool.open) { int i = atoi(arg + 5); const char *c = strchr(arg, '='); if (c && i >= 0 && i < 3) cool_set(i, atoi(c + 1)); }
    else if (!strcmp(arg, "coolok") && cool.open) cool_ok();
    else if (!strcmp(arg, "coolcancel")) cool_cancel();
    else if (!strcmp(arg, "twcancel")) tw_cancel();
    else if (!strncmp(arg, "uaopt:", 6)) { if (ua_pending) ua_choice = atoi(arg + 6); }   /* ours (tests): dialog 10293's radio 10305 / 10306 / 10307 = 0 / 1 / 2 */
    else if (!strcmp(arg, "uaok")) ua_answer();                                            /* its OK */
    else if (!strcmp(arg, "uaesc")) { if (ua_pending) { ua_choice = 2; ua_answer(); } }     /* Esc / close: FUN_180862920 / FUN_1808628b0 -> 2 */
    else if (!strcmp(arg, "uadump")) printf("    ua pending %d choice %d index %d users %d offs %d\n", ua_pending, ua_choice, ua_index,
                                             ua_index >= 0 && ua_index < F.ntools ? tool_users(F.tools[ua_index].num) : 0, ua_offs);
    else if (!strcmp(arg, "twdump")) tw_dump();
    else if (!strcmp(arg, "twgafdump")) {             /* the Define page's GAF toolbar: Mastercam's CanExecute / ours enabled per control */
        if (tedit_index < -1) { printf("    wizard: closed\n"); return 1; }
        const Tool *t = &tedit; printf("    gaf:");
        for (int c = 0; c < TWG_N; c++) printf(" %d=%d/%d", c, tw_gaf_can(t, c), tw_gaf_enabled(t, c));
        printf(" custom %d display %d prof %d scalable %d render_imported %d warn_break %d\n", t->lib.is_custom, t->lib.display_type, t->lib.nprof,
               t->lib.is_scalable, tw_render_imported, tw_warn_break);
    }
    else return 0;
    return 1;
}
/* tests: the wizard's state and the tool's fields (Define page boxes, Finalize Properties) */
void tw_dump(void) {
    if (tedit_index < -1) { printf("    wizard: closed\n"); return; }
    const Tool *t = &tedit; char cap[96]; tw_caption(cap, sizeof cap);
    const char *err = tw_validate(t);
    printf("    wizard \"%s\" page %d \"%s\" index %d lib %d type %d valid %s back %d next %d finish %d warn %d cool %d style %d\n", tw_title(), tw_page, cap,
           tedit_index, tm_lib_tool_edit, t->type, err ? err : "yes", tw_can_back(), tw_can_next(), tw_can_finish(), tw_warn_row, cool.open, cool.open ? cool.style : t->coolant_style);
    const TwRow *rows; int nr = tw_rows(t->type, &rows);
    printf("      define:");
    for (int i = 0; i < nr; i++) if (rows[i].kind == TWR_BOX) { char s[48]; tw_format(t, rows[i].field, s, sizeof s); printf(" %s=%s%s", tw_field_name(rows[i].field), s, tw_box_enabled(t, rows[i].field) ? "" : "(off)"); }
    printf(" corner %d upper %d shank %d\n", tw_corner_index(t), tw_slot_upper_index(t), t->shank_type);
    TwPRow r[64]; int n = tw_prop_rows(t, r, 64);
    printf("      props:");
    for (int k = 0; k < n; k++) {
        char s[160]; const char *const *items; int cur; size_t cp;
        switch (r[k].kind) {
        case TWP_INT: case TWP_NUM: tw_prop_text(t, r[k].id, r[k].kind == TWP_INT, s, sizeof s); printf(" %d=%s", r[k].id, s); break;
        case TWP_COMBO: { int m = tw_prop_combo(t, r[k].id, &items, &cur); printf(" %d=%s", r[k].id, m > 0 && cur >= 0 ? items[cur] : "-"); break; }
        case TWP_CHECK: printf(" %d=%d", r[k].id, tw_prop_check(t, r[k].id)); break;
        case TWP_TEXT: printf(" %d=\"%s\"", r[k].id, tw_prop_str((Tool *)t, r[k].id, &cp)); break;
        case TWP_GROUP: printf(" [%s]", r[k].label); break;
        }
    }
    printf("\n");
}
