/* mcam_saveops - write a Mastercam part (.mcam / .mcx-9) with this program's geometry and operations.
 * ../formats/mcam_write.md has the record layouts and rules; the summary:
 *  - the output is a base part plus inserted records: the open part itself, or for a new part a Mastercam part
 *    with its geometry, solids, operations and toolpaths removed (Mastercam's File > New starts from an empty
 *    database with the machine / tool / plane setup; see decomp/mastercam_filenew.c init_db);
 *  - new geometry (entities with no file id yet) becomes line / arc / point records;
 *  - each operation is a copy of a Mastercam operation of the same type and style (this part, the user's other parts
 *    of the same version, then Mastercam's operation defaults library - config 2303, the library Mastercam itself
 *    takes new operations from), with ids, links and our parameters patched; an op whose toolpath was computed here
 *    gets its NCI section (nci_write.c) and is written clean, any other is written dirty (red X): Mastercam regenerates
 *    the toolpath (../formats/nci_save.md);
 *  - chains are TP records (kind 6 header + kind 7 per entity), points kind 1, generated from the decoded layout;
 *  - the header record (system sub 0x0d) gets the counts, max id and shifted setup / NCI offsets.
 * Source files are only read. */
#include <pthread.h>
#include <dirent.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <time.h>
#include "lathe_comp.h"
#include "mdef_read.h"
#include "paths.h"
#include "probe_data.h"
#include "cam2d.h"
#include "mcam_write.h"
#include "mcam_saveops.h"
#include "planes_write.h"
#include "mcam_grp.h"
#include "cam_postvals.h"
#include "bnci_update.h"
#include "part_tools.h"
#include "mdef_read.h"
#include "ctrl_write.h"
#include <sys/stat.h>
#include <ctype.h>
#include "toollib.h"
#include "cam_fileop.h"
#include "mcsurf.h"
#include "sldtoolp.h"
#include "fbm_op.h"
#include "sld_names.h"   /* SS-5: the record naming a part solid's picked face */
#include "lathe_newop.h"
#include "lathe_misc.h"
#include "sld_ops.h"
#include "sld_color.h"   /* mp-colors */
#include "occt_solid.h"
#include "nci_write.h"
#include "lathe_nciw.h"
#include "mdef_read.h"

static uint32_t rd32(const uint8_t *b) { return b[0] | b[1] << 8 | b[2] << 16 | (uint32_t)b[3] << 24; }
static uint16_t rd16(const uint8_t *b) { return b[0] | b[1] << 8; }
static int64_t rd64(const uint8_t *b) { return (int64_t)(rd32(b) | (uint64_t)rd32(b + 4) << 32); }
static void w32(uint8_t *b, uint32_t v) { b[0] = v; b[1] = v >> 8; b[2] = v >> 16; b[3] = v >> 24; }
static void w16(uint8_t *b, uint16_t v) { b[0] = v; b[1] = v >> 8; }
static void w64(uint8_t *b, uint64_t v) { w32(b, (uint32_t)v); w32(b + 4, (uint32_t)(v >> 32)); }
static void wd(uint8_t *b, double v) { memcpy(b, &v, 8); }
static double rdd(const uint8_t *b) { double v; memcpy(&v, b, 8); return v; }


/* Mastercam opcode (and 2D High Speed style at op +0x1228, -1 = any) for our op types; 0 = not exported */
static int id_in(const int32_t *a, int n, int32_t id) { for (int i = 0; i < n; i++) if (a[i] == id) return 1; return 0; }
int mcam_opcode_for(const CamParams *p, int *style) {
    *style = -1;
    switch (p->type) {
    case CAM_POINT: return 19;                /* Point */
    case CAM_MANUAL: return 17;               /* Manual Entry */
    case CAM_CONTOUR: return p->ct_cutoff_op ? 0x82 : 1;   /* 0x82 = Tab Cutoff (FUN_180044170: InitOperation(1) + opcode 0x82) */
    case CAM_DRILL: return 2;                 /* Canned Cycle */
    case CAM_POCKET: return 3;
    case CAM_CIRCLE: return 18;               /* Circle Mill */
    case CAM_THREAD: return 100;              /* Thread Mill */
    case CAM_FACE: return 102;                /* Facing */
    case CAM_SLOT: return 105;                /* Slot milling */
    case CAM_HELIX: return 106;               /* Helix Bore */
    case CAM_DYNAMIC: *style = 0; return 134; /* 2D High Speed: 0 Dynamic Mill, 1 Area, 2 Dynamic Contour, 3 Peel */
    case CAM_AREA: *style = 1; return 134;
    case CAM_DYNCONTOUR: *style = 2; return 134;
    case CAM_PEEL: *style = 3; return 134;
    case CAM_BLENDMILL: *style = 4; return 134;
    case CAM_ENGRAVE: return 416;             /* Engrave (engrave.dll C-hook; the record copies the defaults library's Engrave op) */
    case CAM_OPTIROUGH: *style = 1; return 132;   /* 3drough: Surface High Speed, style byte 0x16bc = 1 (written with its references: save_opcode_for, S6) */
    default: return 0;
    }
}
static int uses_points(int type) { return type == CAM_DRILL || type == CAM_HELIX || type == CAM_CIRCLE || type == CAM_THREAD || type == CAM_POINT; }

const char *mcam_part_ext(int major) { return major >= 0x13 ? ".mcam" : ".mcx-9"; }

typedef struct { uint8_t *b; size_t n, cap; } Buf;
static void put(Buf *o, const uint8_t *p, size_t n) {
    if (o->n + n > o->cap) { o->cap = (o->n + n) * 2 + 4096; o->b = xrealloc(o->b, o->cap); }
    memcpy(o->b + o->n, p, n); o->n += n;
}

static double chain_area(const McamFile *f, const Chain *c) {   /* signed area in chain order, > 0 CCW */
    double *xy, z; int n = cam_chain_polyline(f, c, 0.01, &xy, &z), i; double a = 0;
    for (i = 0; i < n; i++) { int j = (i + 1) % n; a += xy[2 * i] * xy[2 * j + 1] - xy[2 * j] * xy[2 * i + 1]; }
    free(xy); return a / 2;
}

/* ------------------------------------------------------------------------------------------------ template parts */
/* a value of the user's Mastercam configuration (paths.conf user: CONFIG/mcamxm.config for a metric part, mcamx.config
   for an inch one - their 2303 entries name Mill_mm / Mill_Inch.mcam-defaults): the line "<key>. <label>? <value>" */
static const char *config_value(int metric, int key, char *out, size_t n) {
    char p[1100]; out[0] = 0;
    if (!site_file(p, sizeof p, "user", metric ? "CONFIG/mcamxm.config" : "CONFIG/mcamx.config")[0]) return out;
    FILE *f = fopen(p, "r"); if (!f) return out;
    char line[2048], want[16]; snprintf(want, sizeof want, "%d.", key);
    while (fgets(line, sizeof line, f)) {
        if (strncmp(line, want, strlen(want))) continue;
        const char *q = strchr(line, '?'); if (!q) break;
        q++; while (*q == ' ') q++;
        snprintf(out, n, "%s", q); out[strcspn(out, "\r\n")] = 0;
        break;
    }
    fclose(f);
    return out;
}

const char *mcam_config_value(int metric, int key, char *out, size_t n) { return config_value(metric, key, out, n); }

/* ------------------------------------------------------------------------------------------------ system tolerances */
/* McSysTol mc_systol: defined in mcam_load.c (the test tools that link the loader without this file read it too) */
static int systol_units = -1;                       /* the units of the configuration last read (-1: none yet) */
/* mccore FUN_1803bc7d0 (decomp/mccore_systol.c l.1-29; DAT_1813eb30c = the units FUN_1803bd410 is given): tol 5e-5;
   metric chain_plane_tol 0.02, min_arc_length 0.02, nc_tol 0.002, chain_tol 0.002, curve_min_step 0.02, curve_max_step 100,
   curve_chord_dev 0.02, surf_step_chord_dev 0.02; inch nc_tol 0.0001, chain_tol 0.0001, min_arc_length 0.0002,
   chain_plane_tol 0.002, curve_min_step 0.001, curve_max_step 100, curve_chord_dev 0.001, surf_step_chord_dev 0.001
   (msf_join_tol 0.2 / 0.01 has no configuration item: not kept). gl_tolerance: mastercam.dll FUN_1801b4070
   (decomp/mastercam_gltol.c) IsMetric() ? 0.025 : 0.001. */
void mc_systol_defaults(int metric) {
    McSysTol *t = &mc_systol;
    t->tol = 5e-05;
    if (metric) { t->chain_plane_tol = 0.02; t->min_arc_length = 0.02; t->nc_tol = 0.002; t->chain_tol = 0.002; t->curve_min_step = 0.02;
                  t->curve_max_step = 100.0; t->curve_chord_dev = 0.02; t->surf_step_chord_dev = 0.02; t->gl_tolerance = 0.025; }
    else { t->nc_tol = 0.0001; t->chain_tol = 0.0001; t->min_arc_length = 0.0002; t->chain_plane_tol = 0.002; t->curve_min_step = 0.001;
           t->curve_max_step = 100.0; t->curve_chord_dev = 0.001; t->surf_step_chord_dev = 0.001; t->gl_tolerance = 0.001; }
}
/* ReadCfgFile's per-item setters for these keys: FUN_1801bab70 (mccore_systol.c l.109-141, section flag +0x1a) and
   FUN_1801ba530 (decomp/units/systol_readers.c, flag +0x17: 0x1b5c -> gl_tolerance_exref). The value is taken as read
   (no range check on this path; the Tolerances page FUN_1801aed10 bounds its edits to 1e-8 .. 10000) */
void mc_systol_item(int key, double v) {
    McSysTol *t = &mc_systol;
    switch (key) {
    case 1000: t->tol = v; break;
    case 1001: t->chain_tol = v; break;
    case 1002: t->chain_plane_tol = v; break;
    case 1003: t->min_arc_length = v; break;
    case 1004: t->curve_min_step = v; break;
    case 1005: t->curve_max_step = v; break;
    case 1006: t->curve_chord_dev = v; break;
    case 1007: t->surf_step_chord_dev = v; break;
    case 1008: t->nc_tol = v; break;
    case 7004: t->gl_tolerance = v; break;
    }
}
/* FUN_1801b6bd0 (decomp/units/core_cfgmisc.c l.185-209), run by ReadCfgFile after the file when the [TOLERANCES] section
   was read (FUN_1801bb2c0 l.275-277) */
void mc_systol_check(void) {
    McSysTol *t = &mc_systol;
    if (t->nc_tol < t->tol) t->nc_tol = t->tol;
    if (t->min_arc_length < t->tol) t->min_arc_length = t->tol;
    if (t->curve_min_step < t->tol) t->curve_min_step = t->tol;
    if (t->curve_chord_dev < t->tol) t->curve_chord_dev = t->tol;
    if (t->surf_step_chord_dev < t->tol) t->surf_step_chord_dev = t->tol;
    if (t->min_arc_length < t->nc_tol) t->min_arc_length = t->nc_tol;
}
/* Startup (mccore FUN_1803b9f90, core_cfgcallers.c l.427-560): FUN_1803bcb10(IsMetric()) = every section's defaults for the
   current units, then the current configuration is read. ChangeConfiguration (core_units.c l.3-155): SetUnits, then
   ReadCfgFile of the new current configuration - no defaults first (FUN_1803bd410's only callers are startup, the
   Configuration dialog's "Restore defaults" FUN_180174730 and FUN_18018d4d0), so an item the file lacks keeps the value
   it had. The file read is mcam_config_value's (CONFIG/mcamxm.config / mcamx.config in paths.conf "user"); none found:
   the values stay. */
static void systol_read(int metric) {
    static const int keys[] = { 1000, 1001, 1002, 1003, 1004, 1005, 1006, 1007, 1008, 7004 };
    char v[64];
    for (size_t i = 0; i < sizeof keys / sizeof keys[0]; i++) {
        double d; if (sscanf(config_value(metric, keys[i], v, sizeof v), "%lf", &d) == 1) mc_systol_item(keys[i], d);
    }
    mc_systol_check();
}
const McSysTol *mc_systol_units(int metric) {
    metric = metric ? 1 : 0;
    if (systol_units != metric) {
        if (systol_units < 0) mc_systol_defaults(metric);
        systol_read(metric);
        systol_units = metric;
    }
    return &mc_systol;
}
int mc_systol_held(void) { return systol_units; }
double mc_systol_tol(void) { return mc_systol.tol; }                                   /* for mcce_dyn.c */
double mc_systol_chain_tol(int metric) { return mc_systol_units(metric)->chain_tol; }

/* Mastercam's operation defaults library (config 2303 "Mill Defaults Library": new operations take their settings from
   it, formats/ui.md) for the part's units; opened once per units. NULL if not configured / not readable. */
static McwFile dlib_[2]; static int dlib_tried[2], dlib_ok[2];
static pthread_mutex_t dlib_lock = PTHREAD_MUTEX_INITIALIZER;   /* ours: opened once under the lock (the Qt dialog's worker thread, cam_fileop.c) */
void mcam_typed_library_reset(void);
const McwFile *mcam_router_library(int metric);
static void router_group_library_reset(void);
void mcam_defaults_library_reset(void) {   /* Q19 (ours): the defaults file was saved - read again */
    pthread_mutex_lock(&dlib_lock);
    for (int k = 0; k < 2; k++) { if (dlib_ok[k]) mcw_close(&dlib_[k]); dlib_tried[k] = dlib_ok[k] = 0; }
    router_group_library_reset();
    pthread_mutex_unlock(&dlib_lock);
    mcam_typed_library_reset();
}
static const McwFile *mill_library(int metric) {
    McwFile *lib = dlib_; int *tried = dlib_tried, *ok = dlib_ok;
    int k = metric ? 1 : 0;
    pthread_mutex_lock(&dlib_lock);
    if (!tried[k]) {
        char v[1100], p[1100], rd[1100], err[200];   /* Q19: the program's saved copy of the file when there is one (paths.h) */
        if (config_value(k, 2303, v, sizeof v)[0] && mcw_open(&lib[k], defaults_read(host_path(v, p, sizeof p), rd, sizeof rd), err, sizeof err)) ok[k] = 1;
        tried[k] = 1;
    }
    const McwFile *r = ok[k] ? &lib[k] : NULL;
    pthread_mutex_unlock(&dlib_lock);
    return r;
}

/* the library new operations take their defaults from (router-mgroup, formats/router_machine_group.md 1.4): InitOperation's default_ops_get
   (mccore @18004a600, decomp/mccore_grpsettings.c l.4255-4460) reads OpDfltsFile(the active machine group) (mastercam.dll @18015cb70,
   work/defs_decode/mc_grpdefaults.c: the group's machine's control file, CCNCMachine::OpDfltsFile by units). For a mill group this
   program takes config 2303's library (as before); for a router group (op_group +0x19e8 = 5) the file the group's control names, as
   default_ops_get does (core_ui's hook gives the type and that file on this host; "" when it does not exist: no defaults library - the
   mill fallback is not extended to router, RMG-1). A group made here names config 2403's file (measured, formats/router_machine_group.md
   3). No hook / no group: mill, as before */
static int (*dfl_group)(int metric, char *path, size_t n);
static McwFile rgl_[2]; static int rgl_ok[2]; static char rgl_path[2][1100];   /* the router group's library, by units (reopened when the path changes) */
void mcam_defaults_group_hook(int (*fn)(int metric, char *path, size_t n)) { dfl_group = fn; }
/* the save time Mastercam stamps into every record it stores (store_ent_assoc / rewrite_ent_assoc: ent +0x30 = _time32()). It is
   copied into other records too: TP_ID +0x70 (the chained entity's +0x30) and the NCI section's -2 record +0x24 (bnci_wr_sos
   @180097170 writes the op ent's +0x30; nci_write.c sos), which mcam_norm.py does not zero. MCAMUI_TEST_TIME (tests only:
   golden_lib.sh) fixes it as nci_write.c nciw_eos_time does for the -3 record, so two saves of a scene compare byte for byte */
static int32_t save_time(void) { const char *t = getenv("MCAMUI_TEST_TIME"); return t && *t ? (int32_t)strtol(t, NULL, 10) : (int32_t)time(NULL); }
static int (*mach_rewrite)(uint8_t *d, size_t n, int32_t mach);
void mcam_machine_rewrite_hook(int (*fn)(uint8_t *d, size_t n, int32_t mach)) { mach_rewrite = fn; }
int mcam_defaults_group_type(void) { return dfl_group ? dfl_group(0, NULL, 0) : 0; }
const McwFile *mcam_defaults_library(int metric) {
    char p[1100] = "", rd[1100], err[200];
    if (!dfl_group || dfl_group(metric ? 1 : 0, p, sizeof p) != 5) return mill_library(metric);
    int k = metric ? 1 : 0;
    pthread_mutex_lock(&dlib_lock);
    if (strcmp(rgl_path[k], p) || (!rgl_ok[k] && !p[0])) {
        if (rgl_ok[k]) mcw_close(&rgl_[k]);
        rgl_ok[k] = p[0] && mcw_open(&rgl_[k], defaults_read(p, rd, sizeof rd), err, sizeof err);   /* Q19: its saved copy when there is one */
        snprintf(rgl_path[k], sizeof rgl_path[k], "%s", p);
    }
    const McwFile *r = rgl_ok[k] ? &rgl_[k] : NULL;
    pthread_mutex_unlock(&dlib_lock);
    return r;
}
static void router_group_library_reset(void) {
    for (int k = 0; k < 2; k++) { if (rgl_ok[k]) mcw_close(&rgl_[k]); rgl_ok[k] = 0; rgl_path[k][0] = 0; }
}

/* kept for callers: the defaults library only (the user's other parts are no longer a source) */
int mcam_template_parts(McwFile *out, int max, const char *src) {
    (void)src;
    const McwFile *L = mill_library(1);
    char err[200];
    return max > 0 && L && mcw_open(&out[0], L->path, err, sizeof err) ? 1 : 0;
}

/* a note's attributes changed here (core_ui cui_attr.c; notes take colour, level, width and point style - the line style's mask 0x1f078e
   has no N_ID / W_ID): only the fields the edit changed - the width (+0x10), and the two style fields (+0x18 / +0x1c) when a point style
   was set (kind 3 compares +0x1c and writes both, FUN_18046a420); stored values that were not edited stay as they are (a note's +0x18 and
   +0x1c differ in the corpus: CREATE_LINES.mcam 2 / 1) */
static void note_attr_patch(uint8_t *r, const Ent *en) {
    if (en->width >= 1 && en->width != rdd(r + 0x10)) wd(r + 0x10, en->width);
    if (en->ln_style != (int16_t)rd16(r + 0x18) || en->pt_style != (int16_t)rd16(r + 0x1c)) { w16(r + 0x18, (uint16_t)en->ln_style); w16(r + 0x1c, (uint16_t)en->pt_style); }
}
static int is_3d_opcode(int oc) { return oc == 5 || oc == 7 || oc == 10 || oc == 11 || oc == 12 || oc == 13 || oc == 15 || oc == 44 || oc == 109 || oc == 131 || oc == 132; }   /* save_opcode_for's 3D codes */
static int find_op(const McwFile *f, int opcode, int style) {
    for (int i = 0; i < f->nseg; i++) {
        const McwSeg *s = &f->seg[i];
        if (s->kind != SEG_ENT || s->cls != 0x4000 || s->sub != 1 || (is_3d_opcode(opcode) ? s->len < 4 + 0x2938 : s->len != 4 + 0x2938)) continue;   /* a 3D op: its record with its variable tail (opcodes 9, 10, 15, 0x83 pointer +0x12f8, 0x84 +0x1570: formats/mcam_write.md 3) */
        const uint8_t *e = f->d + s->off + 4;
        if (!(rd16(e + 4) & 1)) continue;                 /* deleted (lib_delete: selection bit 1 off; FUN_1802d3990 skips it) */
        /* the style: 2D High Speed (134) u16 +0x1228; Surface High Speed (132) the byte +0x16bc (op +0x1654, msurf_hmm_*_toolbar;
           cam_fileop.c default_op reads the same byte) */
        if (rd16(e + 0x6c) == opcode && (style < 0 || (opcode == 132 ? e[0x16bc] : rd16(e + 0x1228)) == style)) return i;
    }
    return -1;
}

int mcam_default_op_rec(int metric, int opcode, uint8_t rec[0x2938]) {
    const McwFile *d = mcam_defaults_library(metric); int i = d ? find_op(d, opcode, -1) : -1;
    if (i < 0 || d->seg[i].len != 4 + 0x2938) return 0;
    memcpy(rec, d->d + d->seg[i].off + 4, 0x2938); return 1;
}

/* ------------------------------------------------------------------------------------------------ 3D toolpath references (S6) */
/* TMUI-5 (core_ui cui_drillchg.c): a drill point's own values into its TP record at the offsets "Drill change at point"'s OK writes them
   (mcmill FUN_18007bbb0 / FUN_1802c9ea0, decomp/mcmill_all.c l.83557-83712): +0xd8 jump height, +0x140 clearance, +0x148 retract, +0x150 feed,
   +0x158 dwell (doubles), +0x160 coolant (i16), +0x162 stop, +0x163 manual entry + its text +0x164 (0x15f bytes) + +0x2c4 (i16) / +0x2c6, +0xed
   canned text + its block +0xee..+0x115. Unset fields keep init_tp_ent's defaults written before. */
static void tp_own_write(uint8_t *t, const HoleOwn *o) {
    if (o->set & 1) memcpy(t + 0xd8, &o->jump, 8);
    if (o->set & 2) memcpy(t + 0x140, &o->clr, 8);
    if (o->set & 4) memcpy(t + 0x148, &o->ret, 8);
    if (o->set & 8) memcpy(t + 0x150, &o->feed, 8);
    if (o->set & 16) memcpy(t + 0x158, &o->dwell, 8);
    if (o->set & 32) memcpy(t + 0x160, &o->cool, 2);
    if (o->stop) t[0x162] = (uint8_t)o->stop;
    if (o->man) { t[0x163] = (uint8_t)o->man; memcpy(t + 0x164, o->man_text, sizeof o->man_text); memcpy(t + 0x2c4, &o->man_pos, 2); t[0x2c6] = (uint8_t)o->man_code; }
    if (o->canned) { t[0xed] = 1; memcpy(t + 0xee, o->canned_blk, sizeof o->canned_blk); }
}
static void head(uint8_t *e, uint32_t cls, int assoc, int sub, int color, int level, int64_t eptr, int32_t now, int32_t idn, int major, int minor, int attrib);
/* FUN_1802eff80 (df_change_eptr's D_ID case, decomp/paste/change_eptr.c) on record E for each pair old -> new: FUN_1802efe80 on the type's
   aPoints (slot eptrs +0x28 / +0x40: linear +0x70 / +0x108, angular four from +0x68, circular / point +0x68, ordinate +0x68 and the
   base +0x108 (FUN_1802efe60), perpendicular 3 / 4 and tangent 2 / 3 from +0x70 by +0x68). An ordinate's base pointer follows only when
   DfOrdType(E) with the old base is 0 - the old base a zero ordinate (DfOrdType 1, mv_base). DirtyOrdChildren's +0x123 and DfRegenerateAsap's
   regeneration of the children happen in the session (core_ui cui_dim.c dim_follow_move, DM-7) */
/* DfOrdType (decomp/paste/change_eptr.c 326) of a part record: 0 a child of a live zero ordinate, 1 a zero ordinate (|+0x100| < tol), 2 other */
static int dim_ord_type_rec(const McamFile *F, const uint8_t *E, int depth) {
    if (E[0x308] != 3) return -1;
    int64_t b = (int64_t)rd64(E + 0x108);
    if (b && b != (int64_t)rd64(E + 0x20) && depth < 8)
        for (int k = 0; k < F->ndims; k++) if ((int64_t)rd64(F->dims[k].E + 0x20) == b) {
            int e = F->dims[k].ent; if ((e < 0 || F->ents[e].type) && F->dims[k].E[0] == 0x40 && dim_ord_type_rec(F, F->dims[k].E, depth + 1) == 1) return 0;
            break; }
    return fabs(rdd(E + 0x100)) >= mc_systol.tol ? 2 : 1;
}
static void dim_change_eptr(uint8_t *E, const int64_t *o, const int64_t *n, const char *isbase, int k) {
    int ap[4], na = 0, ty = E[0x308];
    switch (ty) {
    case 0: ap[0] = 0x70; ap[1] = 0x108; na = 2; break;
    case 1: for (int j = 0; j < 4; j++) ap[j] = 0x68 + 0x98 * j; na = 4; break;
    case 2: case 4: case 3: ap[0] = 0x68; na = 1; break;
    case 5: na = E[0x68] > 1 ? 4 : 3; for (int j = 0; j < na; j++) ap[j] = 0x70 + 0x98 * j; break;
    case 6: na = E[0x68] > 2 ? 3 : 2; for (int j = 0; j < na; j++) ap[j] = 0x70 + 0x98 * j; break;
    }
    for (int q = 0; q < k; q++) {
        if (!o[q] || !n[q] || o[q] == n[q]) continue;
        for (int j = 0; j < na; j++) for (int s = 0; s < 2; s++) { int at = ap[j] + 0x28 + 0x18 * s; if ((int64_t)rd64(E + at) == o[q]) w64(E + at, (uint64_t)n[q]); }
        if (ty == 3 && isbase[q] && (int64_t)rd64(E + 0x108) == o[q]) w64(E + 0x108, (uint64_t)n[q]);   /* (DirtyOrdChildren's +0x123 and the
                                                                     regeneration: in the session, core_ui cui_dim.c dim_follow_move) */
    }
}
/* Stage S6 of formats/surface_selection.md (section 6 "S6"): the .mcam records of a 3D op's drive / check references.
 * The op types: the Mastercam opcode (and Surface High Speed style, the byte +0x16bc) of each 3D port type - the codes
 * cam_fileop.c default_op takes the op of (formats/surface_selection.md 3); mcam_opcode_for keeps 0 for them (the dialogs
 * use it). */
static int is_3d_type(int t) {
    return t == CAM_OPTIROUGH || cam_hst_style(t) >= 0 || t == CAM_SRPOCKET || t == CAM_SRPARALLEL || t == CAM_SFPARALLEL || t == CAM_SFCONTOUR
        || t == CAM_SRPROJECT || t == CAM_BLEND || t == CAM_SRMPOCKET || t == CAM_SRPLUNGE || t == CAM_SFRADIAL || t == CAM_SFPROJECT || t == CAM_SFPENCIL || t == CAM_SFFLOW;
}
static int save_opcode_for(const CamParams *p, int *style) {
    int oc = mcam_opcode_for(p, style); if (oc) return oc;
    int t = p->type; *style = -1;
    if (cam_hst_style(t) >= 0) { *style = cam_hst_style(t); return 132; }
    switch (t) {
    case CAM_SRPARALLEL: return 5; case CAM_SRPROJECT: return 7; case CAM_SRPOCKET: return 10; case CAM_SFPARALLEL: return 11;
    case CAM_SFRADIAL: return 12; case CAM_SFPROJECT: return 13; case CAM_SFCONTOUR: return 15; case CAM_SRPLUNGE: return 44;
    case CAM_BLEND: return 109; case CAM_SRMPOCKET: return 131; case CAM_SFPENCIL: return 39; case CAM_SFFLOW: return 14;
    default: return 0;
    }
}
int mcam_save_opcode_for(const CamParams *p, int *style) { return save_opcode_for(p, style); }
/* the entity a kind 4 record names: tp_surf_list (decomp/mcmsurf_all.c l.22463-22600) copies from the entity record +0x34 (idn) ->
   TP +0x6c, +0x30 (its creation stamp) -> +0x70, its class -> +0x78, +0x20 (eptr) -> +0x80. A surface of the part (made here: the
   ids the save just gave it), a solid by its SOLID_ID record in the base part (solids made / imported here are not written to the
   part: refused), anything else (mesh, CAD file) by its record in the base part. 0 + why when it cannot be named. */
typedef struct { int32_t idn, ctime; int64_t eptr; uint32_t cls; int seg; } RefEnt;
static int ref_entity(const McwFile *m, const McamFile *F, const CamRef *r, RefEnt *o, char *why, size_t wn) {
    memset(o, 0, sizeof *o); o->cls = r->cls; o->seg = -1;
    if (r->cls == TP_ECLS_SURF && r->index >= 0 && r->index < F->nsurfs) {
        const Surf *sf = &F->surfs[r->index]; const Ent *en = sf->ent >= 0 && sf->ent < F->nents ? &F->ents[sf->ent] : NULL;
        if (en && !en->type) { snprintf(why, wn, "drive / check surface %d was deleted", r->idn); return 0; }
        o->idn = sf->idn; o->eptr = sf->eptr;
        o->ctime = en && en->created ? en->ctime : sf->n >= 0x34 ? (int32_t)rd32(sf->rec + 0x30) : 0;
        return o->idn > 0;
    }
    int32_t idn = r->idn;
    if (r->cls == TP_ECLS_SOLID && r->index >= 0 && r->index < F->nsolids) idn = F->solids[r->index].idn;
    for (int i = 0; idn > 0 && i < m->nseg; i++)
        if (m->seg[i].kind == SEG_ENT && m->seg[i].cls == r->cls && m->seg[i].id == idn && m->seg[i].len >= 4 + 0x38) {
            const uint8_t *e = m->d + m->seg[i].off + 4;
            o->idn = idn; o->eptr = rd64(e + 0x20); o->ctime = (int32_t)rd32(e + 0x30); o->seg = i;
            for (int k = 0; k < F->nents; k++) if (F->ents[k].idn == idn && !F->ents[k].type && !F->ents[k].created) {   /* deleted here */
                snprintf(why, wn, "its %s %d was deleted", r->cls == TP_ECLS_SOLID ? "solid" : "entity", idn); return 0; }
            return 1;
        }
    snprintf(why, wn, r->cls == TP_ECLS_SOLID ? "solid %d is not in the Mastercam part (solids made or imported here are not written)"
                      : "entity %d (class 0x%x) is not in the Mastercam part", idn, r->cls);
    return 0;
}
/* a kind 4 record (formats/surface_selection.md 2.1): tp_surf_list's fields (above), +0x74 0x100 and +0x90 4 for every record
   (l.22520-22525: uStack_55e4 = 0x100, local_55c8 = 4), +0x92 0 (local_55c6), +0x98 u16 flags (0 drive, 4 check, 0x20 gouge; a
   mesh's 2: l.22545-22552), +0x9a i16 the solid's SldToolPOp link (sld_assign_toolp, l.22562), +0x68 op id / +0x88 op eptr
   (FUN_1802287f0's op record +0x68 / +0x20). Header: store_ent_assoc (decomp/mccore_tooladd.c l.7462-7483): class 0x4000, subtype 2,
   selection bits 1 | 0x100 (head's 0x0101), store_ent with the colour tp_linear_color (mccore 0x180034efd -> IAT 0x180ceb978
   ?tp_linear_color@@3EA, a configuration colour not read here: 0x9f as this writer's other TP records) and the level main_level
   (0x1812b5b60, ?main_level@@3HA; F->main_level), no attributes (store_ent copies them only for classes 0x19058f / 0x1870; 0 in all
   1409 kind 4 records of the 2017 corpus). A 0x398-byte (2018) record has every field from +0x98 on 0x10 later (2.1, measured). */
static void put_k4(Buf *tpb, int tpsz, const McamFile *F, const RefEnt *re, unsigned flags, int link, int32_t op_id, int64_t op_eptr,
                   int64_t eptr, int32_t now, int32_t idn, int major, int minor) {
    uint8_t tr[4 + 0x398]; memset(tr, 0, sizeof tr); w32(tr, (uint32_t)tpsz);
    uint8_t *t = tr + 4; int sh = tpsz == 0x398 ? 0x10 : 0;
    head(t, 0x4000, 1, 2, 0x9f, F->main_level > 0 ? F->main_level : 1, eptr, now, idn, major, minor, 0);
    w32(t + 0x68, (uint32_t)op_id); w32(t + 0x6c, (uint32_t)re->idn); w32(t + 0x70, (uint32_t)re->ctime); w32(t + 0x74, 0x100);
    w32(t + 0x78, re->cls); w64(t + 0x80, (uint64_t)re->eptr); w64(t + 0x88, (uint64_t)op_eptr); w16(t + 0x90, 4);
    w16(t + 0x98 + sh, (uint16_t)flags); w16(t + 0x9a + sh, (uint16_t)link);
    put(tpb, tr, 4 + (size_t)tpsz);
}
/* a whole-body SldToolPOp (ops-history type 0x18) appended to a solid's history for a solid picked here (link 0): formats/
   surface_selection.md 7.7. Made by sld_surfs_to_toolp_op -> FUN_1800b8880 (decomp/surfsel/mcgeomsld_surfsel_internals.c l.203-361):
   ctor FUN_18028c700 (on McSldEntOp FUN_1802739b0 on McOperation FUN_180261b90), +0x90 = 1 and +0x148 = the body's type for a whole
   body, +0xf0 / +0xf4 = 0, +0x18 = the solid's eptr, FUN_180265420(op, 0, 0), FUN_1802656b0(op, 0), FUN_180262b50 -> FUN_180267170
   (appended at the history position, opsfile +0x14, then +0x14 + 1); the link: sld_assign_toolp (A:3) -> FUN_18026a080 = the
   highest link of the solid's ops (slot 41), from McOpsFile +0xb0 (0 by the ctor FUN_180266d90; not read from the file), + 1.
   Written by slot 21 FUN_1802907e0 -> McSldEntOp FUN_180276400 -> McOperation FUN_180266560 (ops version >= 0x19, 64-bit):
     base       i32 +0x44 n1 = 0 (FUN_1802656b0(op, 0)), i32 +0x60 n2 = 0 (ctor), i32 +0x80 n3 = 0 (FUN_180265420(op, 0, 0)),
                u16 strlen + 1 = 1 and the name "" (ctor: calloc(1, 1)), u8 +9 / +0xa / +0xb / +0xc = 0, u32 +0x10 = 0 (ctor),
                u64 +0x18 solid eptr, u32 +0x34 op id (ctor: opsfile +0x14), u32 +0x30 type 0x18, u32 +0x3c version 0x1c,
                u8 +0x40 = 0, u8 +0x41 = 0x0c (ctor: u16 +0x40 = 0xc00)
     McSldEntOp u8 +0x90 = 1, i32 +0x94 = 0 faces (no face typed apart from the body: FUN_1800b8880 l.311-340), i32 +0xa8 = 0,
                u8 +0xc0 = 0, i32 +0xd0 = 0, i32 +0xe0 = 0 (ctor)
     SldToolPOp u64 +0xf0 = kind 0 | link << 32, i32 +0xf8 / +0x108 / +0x118 / +0x130 = 0 (ctor), u16 +0x148 type, i32 +0x14c = 0,
                i32 +0x158 = 0 (ops version > 0xb; ctor)
   = 97 bytes, the size of every whole-body SldToolPOp of the corpus (Benchmark 3_0 for 2017 ops 99-102: the same bytes but for the
   op id, the link, the type and the op version their Mastercam release wrote). */
#define SLDTP_WHOLE_N 97
/* (written by sldtoolp.c sldtoolp_write since SS-5: the same 97 bytes for no face list; the corpus' 30 SldToolPOps rewrite byte for byte) */
/* the solids that get a new SldToolPOp in this save */
typedef struct { int solid; int link; int type; int op_id; int whole, nf; uint64_t *ids; double *pts; int *types; struct FbmOp *fbm;
                 int copy_of; } NewSldTp;   /* copy_of > 0: a copy of the solid's SldToolPOp with that link (sld_copy_link) */   /* SS-5: + the picked faces (ids, box centres, types); whole 1 = no face list */
/* the next link id of solid s (FUN_18026a080 over its ops and the ones this save adds) and the new op's id; 0 + why when the op cannot
   be added as decoded */
static int sld_new_link(const Solid *s, int si, const NewSldTp *nw, int nnw, int *link, int *op_id, char *why, size_t wn) {
    if (!s->ops_raw || !s->hist_ok) { snprintf(why, wn, "its history (ops block) is not readable here"); return 0; }
    if (s->pos != s->nops) { snprintf(why, wn, "its history is rolled back (position %d of %d ops): inserting the toolpath op there renumbers the later ops' records (FUN_180267170) - NOT PORTED", s->pos, s->nops); return 0; }
    int mx = 0, added = 0;                             /* McOpsFile +0xb0: 0 (ctor FUN_180266d90) */
    for (int k = 0; k < s->nops; k++) {
        if (s->ops[k].type == 0x1b && s->ops[k].size >= s->ops[k].base_n + 8) {   /* FBM Drill: slot 41 FUN_18027dc60 = the i32 after the kind (fbm_sldop.c) */
            int32_t lk = (int32_t)rd32(s->ops_raw + s->ops[k].off + s->ops[k].base_n + 4); if (lk > mx) mx = lk; continue; }
        if (s->ops[k].type == 0x1b || s->ops[k].type == 0x1c) {   /* Lathe Toolpath: its own slot 41 (FUN_18027f580) */
            snprintf(why, wn, "its history has a lathe toolpath op whose link (slot 41) is NOT DECODED"); return 0; }
        if (s->ops[k].type != 0x18) continue;
        SldToolP t; char e[128] = "";
        int r = sldtoolp_at(s, k, &t, e);
        if (r < 0) { snprintf(why, wn, "its SldToolPOp %d does not parse: %s", k + 1, e); return 0; }
        if (r > 0 && t.link > mx) mx = t.link;
        if (r > 0) sldtoolp_free(&t);
    }
    for (int k = 0; k < nnw; k++) if (nw[k].solid == si) { if (nw[k].link > mx) mx = nw[k].link; added++; }
    *link = mx + 1; *op_id = s->pos + added;
    return 1;
}

/* a copied op's solid references and solid chains get their own SldToolPOp: list_op_copy (mccore @1800b8700, TP kinds 4 and 7 naming a solid) calls
   sld_copy_toolp (mcgeomsld @1800b2680): FUN_180268570 makes a whole copy of the op of that link, gives it the link FUN_18026a080 (highest + 1) and puts
   it right after the original; the later ops are renumbered (FUN_1802654e0). Until 2026-12-17 the copy named its source's SldToolPOp. Returns the
   new link + fills NT; 0 = no copy made, and the link stays the source's, as list_op_copy leaves it then (a later op with entity names, whose
   records hold its op id, is not renumbered here) */
static int sld_copy_link(const Solid *s, int si, int src, const NewSldTp *nw, int nnw, NewSldTp *nt) {
    char w[300]; int lnk = 0, oid = 0, k0 = -1;
    if (src <= 0 || !sld_new_link(s, si, nw, nnw, &lnk, &oid, w, sizeof w)) return 0;
    for (int k = 0; k < s->nops; k++) {
        const uint8_t *b = s->ops_raw + s->ops[k].off;
        if (k0 < 0) {
            SldToolP t; char e[128] = "";
            if (sldtoolp_at(s, k, &t, e) <= 0) continue;
            if (t.link == src) k0 = k;
            sldtoolp_free(&t); if (k0 < 0) continue;
        }
        if (s->ops[k].size < 12 || rd32(b) || rd32(b + 4) || rd32(b + 8)) return 0;
    }
    if (k0 < 0) return 0;
    memset(nt, 0, sizeof *nt); nt->solid = si; nt->link = lnk; nt->op_id = oid; nt->copy_of = src;
    return lnk;
}
/* the copies of NW (solid SI) put into the ops block B + AT (N bytes in all, room for them behind), then every op's id = its place; V = the solid's ops version */
static size_t sld_put_copies(uint8_t *b, size_t at, size_t n, int V, const NewSldTp *nw, int nnw, int si) {
    for (int w = 0; w < nnw; w++) if (nw[w].solid == si && nw[w].copy_of > 0) {
        Solid t; memset(&t, 0, sizeof t); t.ops_raw = b + at; t.ops_n = n - at; mcam_solid_reindex(&t, V);
        for (int k = 0; k < t.nops; k++) {
            SldTpHead h; size_t sz = t.ops[k].size + 8, a = at + t.ops[k].off - 8;
            if (t.ops[k].type != 0x18 || sldtoolp_slots(b + a + 8, t.ops[k].size, t.ops[k].base_n, V, NULL, 0, &h) < 0 || h.link != nw[w].copy_of) continue;
            memmove(b + a + 2 * sz, b + a + sz, n - (a + sz)); memcpy(b + a + sz, b + a, sz); n += sz;
            w32(b + a + sz + 8 + h.link_off, (uint32_t)nw[w].link);
            w32(b + at + 6, rd32(b + at + 6) + 1); w32(b + at + 18, rd32(b + at + 18) + 1);   /* +0x14 the position, the op count */
            break;
        }
        free(t.ops);
    }
    Solid t; memset(&t, 0, sizeof t); t.ops_raw = b + at; t.ops_n = n - at; mcam_solid_reindex(&t, V);
    for (int k = 0; k < t.nops; k++) w32(b + at + t.ops[k].off + t.ops[k].base_n - 0x0e, (uint32_t)k);   /* +0x34 (sldtoolp_slots' opid_off) */
    free(t.ops);
    return n;
}

/* ------------------------------------------------------------------------------------------------ record builders */
/* the version stamp the base part's writer put on its records: the raw writer FUN_1802c72c0 (decomp/mccore_tooladd.c)
   sets ent +0x48 / +0x49 / +0x4b..+0x4e of every record from one set of globals (DAT_18143d54a..550); taken from the
   base's header record (sub 0x0d) */
static uint8_t g_vstamp[7];
/* the common 0x68-byte header */
/* a run of [u32 size][record] records built in the 2017 layout, rewritten in the Mastercam 2018 layout (formats/mcam_2018.md 3 / 4):
   OP_ID (ASSOC 1) +8 bytes, TP_ID (ASSOC 2, 0x388) +0x10; other records as they are */
static void buf_2018(Buf *b) {
    Buf o = { 0 }; size_t at = 0;
    while (at + 4 <= b->n) {
        uint32_t n = rd32(b->b + at); const uint8_t *r = b->b + at + 4;
        if (at + 4 + n > b->n) break;
        int sub = n >= 0x30 && rd32(r) == 0x4000 ? (int)rd32(r + 0x2c) : -1;
        uint8_t *w = xmalloc(4 + (size_t)n + 0x10); uint32_t m = n;
        if (sub == 1) {
            m = mcam_op_rec_2018(r, n, w + 4);
            /* an op written without its toolpath (2017 -2 / -3 positions -1): 0 in both u64 fields (user decision Y18-4 2026-12-03
               "Write 0", formats/mcam_2018.md 10; Mastercam's stored dirty ops hold 0 / a position, no 2018 record holds -1). The NCI
               writer sets them afterwards for the ops it writes */
            if (n >= 0xf0 && m >= 0xf8) {
                if (rd32(r + 0xe8) == 0xffffffffu) memset(w + 4 + 0xe8, 0, 8);
                if (rd32(r + 0xec) == 0xffffffffu) memset(w + 4 + 0xf0, 0, 8);
            }
        } else if (sub == 2) m = mcam_tp_rec_2018(r, n, w + 4);
        else memcpy(w + 4, r, n);
        w32(w, m); put(&o, w, 4 + (size_t)m); free(w);
        at += 4 + (size_t)n;
    }
    if (at < b->n) put(&o, b->b + at, b->n - at);
    free(b->b); *b = o;
}
/* a copy of the base's TP_ID record SEG I (u32 size + record) in the 2017 layout (mcam_tp_rec: a 2018 record narrowed); *LEN = its bytes */
static uint8_t *tp_copy(const McwFile *m, int i, uint32_t *len) {
    uint32_t n = (uint32_t)m->seg[i].len - 4; uint8_t *tr = xmalloc(4 + n);
    n = mcam_tp_rec(m->d + m->seg[i].off + 4, n, tr + 4); w32(tr, n); *len = 4 + n;
    return tr;
}
/* The entity of a drill point picked at an end ('1' / '2'), a midpoint ('M') or a quadrant ('U') of a line / arc, and the aPoint's t there (init_tp_ent
   writes it to TP +0xb8): a line 0 / 1 / 0.5 (mastercam 0x180139080); an arc's t runs 0..1 over its sweep (store_curve_pl, decomp/chain_srfedge_dl2.c l.97-115),
   midpoint 0.5, quadrants t_on_arc as a float (l.327-386). The first entity in part order with that feature at the point: the AutoCursor's winner too
   (dl_search_fast takes a later one only when strictly nearer) */
const Ent *mcam_hole_src(const McamFile *F, const Hole *h, double *t) {
    for (int i = 0; i < F->nents; i++) {
        const Ent *e = &F->ents[i]; if (e->type != E_LINE && e->type != E_ARC) continue;
        double ct[4]; int n = 0;
        if (h->kind == '1') ct[n++] = 0; else if (h->kind == '2') ct[n++] = 1; else if (h->kind == 'M') ct[n++] = 0.5;
        else if (h->kind == 'E') { ct[n++] = 0; ct[n++] = 1; }   /* the Drill Point Selection's Entities: a curve's ends, t 0 / 1 (FUN_180065d70 l.68415-68420) */
        else if (e->type == E_ARC) for (int q = 0; q < 4; q++) {
            double sw = fabs(e->sw), d = fmod(q * M_PI / 2 - (e->sw < 0 ? e->a0 + e->sw : e->a0), 2 * M_PI); if (d < 0) d += 2 * M_PI;
            if (d > 0 && d < sw) ct[n++] = e->sw < 0 ? 1 - d / sw : d / sw; }
        for (int k = 0; k < n; k++) {
            V3 p = e->type == E_ARC ? mcam_arc_pt(e, e->a0 + e->sw * ct[k]) : (V3){ e->a.x + (e->b.x - e->a.x) * ct[k], e->a.y + (e->b.y - e->a.y) * ct[k], e->a.z + (e->b.z - e->a.z) * ct[k] };
            if (fabs(p.x - h->x) < 1e-6 && fabs(p.y - h->y) < 1e-6 && fabs(p.z - h->z) < 1e-6) { *t = (float)ct[k]; return e; }
        }
    }
    return NULL;
}
/* TPR-5 (formats/model_prep_toolpaths.md 6): FUN_1801ff1b0 - TP record T (SH: 0x10 for a 0x398-byte 2018 record, its fields from +0x98 on
   later) of a solid whose toolpath ops a Model Prep step moved to a brick (F->sldnew[].from_eptr): kind 4 (link +0x9a), 7 (+0x9c), 0x1b /
   0x1c (+0x2c8; their second eptr +0xd0 / id +0xc8 too when it is the solid) and 0x27 (+0x98) with the link of a moved op get the brick's
   eptr (+0x80) and id (+0x6c) - given now when the brick is not written yet (NEXT_EPTR / NEXT_IDN, as SS-4's early id); one of an op that
   lost every input (FUN_1801fda90 -> delete_assoc_tp) goes. -1 = drop the record, 1 = re-pointed, 0 = not such a record */
static int tp_repoint(McamFile *F, uint8_t *t, int sh, int64_t *next_eptr, int32_t *next_idn) {
    int64_t ep = (int64_t)rd64(t + 0x80);
    for (int k = 0; ep && k < F->nsldnew; k++) { SldNew *sn = &F->sldnew[k];
        if (!sn->from_eptr || sn->from_eptr != ep) continue;
        int kd = (int16_t)rd16(t + 0x90), lk = kd == 4 ? (int16_t)rd16(t + 0x9a + sh) : kd == 7 ? (int32_t)rd32(t + 0x9c + sh) :
                 (kd == 0x1b || kd == 0x1c) ? (int16_t)rd16(t + 0x2c8 + sh) : kd == 0x27 ? (int16_t)rd16(t + 0x98 + sh) : -1;
        if (lk < 0) return 0;
        int drop = 0, mv = 0; for (int d = 0; d < sn->ndrop; d++) if (sn->drop_link[d] == lk) drop = 1;
        for (int o = 0; o < sn->nops; o++) if (sn->ops[o].tp_eptr_off && sn->ops[o].tp_link == lk) mv = 1;
        if (drop && !mv) return -1;
        if (!mv) return 0;
        if (!sn->S) { if (!next_eptr) return 0; sn->S = *next_eptr; *next_eptr += 0x400; }
        if (!sn->idn_pre) { if (!next_idn) return 0; sn->idn_pre = (*next_idn)++; }
        w64(t + 0x80, (uint64_t)sn->S); w32(t + 0x6c, (uint32_t)sn->idn_pre);
        if ((kd == 0x1b || kd == 0x1c) && (int64_t)rd64(t + 0xd0 + sh) == ep) { w64(t + 0xd0 + sh, (uint64_t)sn->S); w32(t + 0xc8 + sh, (uint32_t)sn->idn_pre); }
        return 1;
    }
    return 0;
}
static void head(uint8_t *e, uint32_t cls, int assoc, int sub, int color, int level, int64_t eptr, int32_t now, int32_t idn, int major, int minor, int attrib) {
    w32(e, cls);
    /* selection bits (u16 +4): ASSOC records need bit 1 to be processed (FUN_1802cf2a0 sel_bit_is_on(ent, 1)) and save_db
       sets 1 and 0x100 (formats/mcam_write.md 1); geometry: 0x81, the bits every point / line / arc / solid record of the
       16 user parts and new-plate.mcam has (the meaning of 0x80 is NOT DECODED) */
    e[4] = assoc ? 0x01 : 0x81; e[5] = assoc ? 0x01 : 0x00;
    e[6] = (uint8_t)color; w32(e + 8, (uint32_t)level);
    if (attrib) { wd(e + 0x10, 1.0); w16(e + 0x18, 1); w16(e + 0x1a, 1); w16(e + 0x1c, 1); }
    w64(e + 0x20, (uint64_t)eptr);
    if (assoc) w32(e + 0x2c, (uint32_t)sub);
    w32(e + 0x30, (uint32_t)now); w32(e + 0x34, (uint32_t)idn);
    memcpy(e + 0x48, g_vstamp, 7); e[0x48] = (uint8_t)major; e[0x49] = (uint8_t)minor;
    /* +0x4a is not stamped by the writer; mccore only tests it for 2 (wire: bytes_per_ent NCI_ID, the TP kind 7 / 0x2a
       reader, decomp/mccore_sections.c / mccore_dbread.c), so 0 */
    e[0x4a] = 0;
}

/* ------------------------------------------------------------------------------------------------ base for a new part */
/* File > New (init_db, decomp/mastercam_filenew.c) empties the database (dbinit): no geometry, operations, tools or
   machine group. A toolpath needs a machine group: the default one is config 25000 "Mill Machine Definition"
   (formats/ui.md). The base is the operation defaults library (config 2303), whose machine group is that machine (checked
   by name below), with its geometry, solids, operations (OP 1), toolpath references (TP 2), tools (TL 3), NCI_ID (5),
   the operations' holder records (ASSOC 31, op +0x1210 = their ent_idn) and NCI removed, its TlMgr archive emptied and
   the header's counts / offsets fixed. Kept: system records, planes, levels, the machine group / setup / machine /
   control records. */
/* a new surface's references to entities made here (they get their file eptr in the same pass, in entity order, so a referenced
   entity - made before the surface - already has it): the eptr fields of the kinds the Surfaces commands build, each matched
   against the session eptr (Ent.eptr before the save = mcam_new_surf / cui_surf.c's session value, kept in Ent.septr) */
/* surface curves (E_SCRV, formats/wireframe.md "Curve Surface") and their surfaces' reference counts: put_cons_in_db (mccore 0x1802da530,
   decomp/curvesurf/cs2.c 171) adds 1 to the surface's ent +0x28 (put_special_undo + rewrite_ent) and inc_refs_eptr 1 to the uv curve's;
   a surface's +0x28 written here = as read + the surface curves made here on it - the part's surface curves deleted here on it. Ours: the
   decrement on a deletion is inferred (the delete of a surface curve was not decoded). eptr = the surface's file eptr or session eptr. */
static int cons_ref_delta(const McamFile *F, int64_t eptr) {
    int d = 0;
    for (int k = 0; k < F->nents; k++) {
        const Ent *en = &F->ents[k];
        if (en->cls != 0x400 || en->crv < 0 || en->crv >= F->ncrvs || F->crvs[en->crv].n < 0xd8) continue;
        if ((int64_t)rd64(F->crvs[en->crv].rec + 0xd0) != eptr) continue;
        if (en->created && en->type == E_SCRV) d++;
        else if (!en->created && !en->type) d--;
    }
    return d;
}
static void surf_remap_refs(McamFile *F, uint8_t *e, uint32_t n, int self) {
    uint32_t offs[8]; int no = mcam_surf_ref_offsets(e, n, offs);
    for (int r = 0; r < no; r++) {
        int64_t v = (int64_t)rd64(e + offs[r]);
        for (int k = 0; k < F->nents; k++) if (k != self && F->ents[k].created && F->ents[k].septr && F->ents[k].septr == v) { w64(e + offs[r], (uint64_t)F->ents[k].eptr); break; }
    }
}

/* ---- the lathe machine group (formats/lathe_machine_group.md): Machine > Lathe / Groups > New Machine group > Lathe on a new part.
   Mastercam: CreateGroup (opman @1803949e0) -> list_grp_add_empty -> InitGroup (mccore @1803718e0) builds the 0x1ae0-byte op_group, then
   ReplaceTpGroupMachineDef (mcmachinedef @1800f8bd0) loads config 25001's machine definition and CCNCMachine::SaveToDb writes its records.
   Ours (user decision LMG-1, pending): the machine / control records are the lathe defaults library's (config 2353), as the mill new part
   takes the mill library's (new_base, formats/mcam_write.md 9); the two group records are built here as InitGroup builds them. */
/* the defaults library of a machine group of TYPE (op_group +0x19e8: 0 mill, 1 lathe, 5 router) when the machine names none: InitGroup's
   CSystemProductFile::FullPath(opDflts, type) (decomp/lathe_mgroup/core_grpadd.c InitGroup l.266-268). A CSystemProductFile holds four
   slots in the order of g_prodTypes (mastercam.dll export ?g_prodTypes@@3PAEA @18086a858: bytes 00 01 05 02 = mill, lathe, router, wire;
   InitDefaults @180159ff0, decomp/mastercam_filenew.c l.625: four files per kind) - for opDflts the config items 2303 "Mill Defaults
   Library", 2353 "Lathe Defaults Library", 2403 "Router Defaults Library" (the user's mcamxm.config l.78 / l.92); the program's saved
   copy as for config 2303 (paths.h defaults_read) */
static int mg_slot(int type) { return type == 1 ? 1 : type == 5 ? 2 : type == 2 ? 3 : 0; }   /* g_prodTypes {0, 1, 5, 2} */
static McwFile tlib_[3][2]; static int tlib_tried[3][2], tlib_ok[3][2];
static const McwFile *typed_library(int slot, int metric) {   /* slot 1 lathe (config 2353), 2 router (2403) */
    int k = metric ? 1 : 0;
    pthread_mutex_lock(&dlib_lock);
    if (!tlib_tried[slot][k]) {
        char v[1100], p[1100], rd[1100], err[200];
        if (config_value(k, 2303 + 50 * slot, v, sizeof v)[0] && mcw_open(&tlib_[slot][k], defaults_read(host_path(v, p, sizeof p), rd, sizeof rd), err, sizeof err)) tlib_ok[slot][k] = 1;
        tlib_tried[slot][k] = 1;
    }
    const McwFile *r = tlib_ok[slot][k] ? &tlib_[slot][k] : NULL;
    pthread_mutex_unlock(&dlib_lock);
    return r;
}
static const McwFile *lathe_library(int metric) { return typed_library(1, metric); }
const McwFile *mcam_router_library(int metric) { return typed_library(2, metric); }
void mcam_typed_library_reset(void) {   /* Q19 (ours): a defaults file was saved - read again */
    pthread_mutex_lock(&dlib_lock);
    for (int s = 0; s < 3; s++) for (int k = 0; k < 2; k++) { if (tlib_ok[s][k]) mcw_close(&tlib_[s][k]); tlib_tried[s][k] = tlib_ok[s][k] = 0; }
    pthread_mutex_unlock(&dlib_lock);
}
static const McwFile *mg_library(int type, int metric) { return type == 1 ? lathe_library(metric) : type == 5 ? mcam_router_library(metric) : mill_library(metric); }
/* the library's first group with op_group +0x134 == 1 in file order: TpGrpList::GetExternalGroups(path, 1) (mccore @1808fd620,
   decomp/lathe_mgroup/core_initgroup2.c l.461-560: the groups read, those with +0x134 != 1 removed) and InitGroup's *local_2a68 (l.300-305) */
static const uint8_t *library_group(const McwFile *b) {
    for (int i = 0; i + 1 < b->nseg; i++)
        if (b->seg[i].kind == SEG_ENT && b->seg[i].cls == 0x200 && b->seg[i].sub == 0x0f && b->seg[i + 1].kind == SEG_OOB) {
            const uint8_t *gr[256]; int cnt = 0; mcam_grp_block(b->d + b->seg[i + 1].off, b->seg[i + 1].len, gr, 256, &cnt);
            for (int k = 0; k < cnt && k < 256; k++) if ((int16_t)rd16(gr[k] + 0x134) == 1) return gr[k];
        }
    return NULL;
}
/* the 6 group_views of a new part's group (op_group +0x708 / +0x770 / +0x7d8 / +0x840, the stock view +0x8a8 = +0x840 (InitGroup
   l.437-449) and +0x910): i16 plane id 1, i16 view 1, the identity matrix at +8. TpGrpMgr::SetGroupViews (@1808f7140) takes the active
   planes, Top in a new part; measured: the machine group of the 2017 parts made with a new lathe group (Lathe Professional Courseware
   CHAMFER.mcam, CREATE_ARC.mcam, TRIM.mcam) has these bytes. SetWCSToLatheDefault (@18007a440) is NOT PORTED (it may add planes) */
static void lmg_views(uint8_t *g) {
    static const int vo[6] = { 0x708, 0x770, 0x7d8, 0x840, 0x8a8, 0x910 };
    for (int k = 0; k < 6; k++) { uint8_t *v = g + vo[k]; memset(v, 0, 0x68); w16(v, 1); w16(v + 2, 1); wd(v + 8, 1.0); wd(v + 0x28, 1.0); wd(v + 0x48, 1.0); }
}
/* InitGroup (mccore @1803718e0, decomp/lathe_mgroup/core_grpadd.c) for list_grp_add_empty(name, parent, 1, 1, type 1, 0) (CreateGroup
   @1803949e0): MG NULL = the machine group (bytes 0x148.. from the defaults library's group LIB), else a toolpath group under the
   machine group MG (its bytes 0x148..0x1a67, l.206-247) */
static void lmg_record(uint8_t *g, int type, const uint8_t *lib, const uint8_t *mg, int32_t id, const char *name, int32_t parent, const char *mdef,
                       int32_t mach, int main_level) {
    memset(g, 0, 0x1ae0);                                              /* memset(param_1, 0, 0x1ae0) */
    if (mg) memcpy(g + 0x148, mg + 0x148, 0x1a68 - 0x148);              /* l.206-247: the parent machine group's 0x148..0x1a67 */
    else {
        memcpy(g + 0x148, lib + 0x148, 0x1ab8 - 0x148);                /* l.304-388: the library group's 0x148..0x1a67 and 0x19f0..0x1ab7 */
        /* +0x148: GetExternalGroups writes the defaults file's path there (l.548); the 2017 parts above have "" (measured): ""
           (user decision LMG-3, pending) */
        memset(g + 0x148, 0, 0x105);
        /* material: TpMatList::MaterialByName(+0x11d0) fails in a new part; import_matl_ent from the machine's material library (l.398-420)
           is NOT PORTED (taken as failed: no material record is added), so with +0x119c == 1 (From material) +0x119c = 0 and the
           material "NONE" (l.424-427; the metric library's group has 1); else the name stays */
        if (rd32(g + 0x119c) == 1) { w32(g + 0x119c, 0); g[0x11d0] = 'N'; g[0x11d1] = 'O'; g[0x11d2] = 'N'; g[0x11d3] = 'E'; g[0x11d4] = 0; }   /* _mbsnbcpy_s: the bytes after the NUL kept */
    }
    g[0x19e8] = (uint8_t)type;                                          /* param_6 = the product: 1 lathe, 0 mill, 5 router (l.199-205: kept unless 3 / 4 / > 6) */
    memset(g + 0x355, 0, 0x105);                                        /* SetMachineDefName / ReplaceTpGroupMachineDef: FullPath(machDefFile, type) = config
                                                                           25001 (lathe) / 25000 (mill) / 25002 (router), PathToToken'd as */
    snprintf((char *)g + 0x355, 0x105, "%s", mdef);                     /* TpGrpList::WriteFileGroups writes a root group's (mccore_grpsettings.c l.1666-1668) */
    lmg_views(g);
    memset(g + 4, 0, 0x105); snprintf((char *)g + 4, 0x105, "%s", name);   /* l.451 */
    w32(g, (uint32_t)id);                                               /* TpGrpList::OpenID: the lowest unused id from 1 (l.453) */
    w32(g + 0x10c, (uint32_t)(parent > 0 ? parent : 0));               /* l.455-459 */
    g[0x130] = 1; g[0x132] = 1; w16(g + 0x134, 1);                     /* param_4, 1, param_5 (l.460-462) */
    wd(g + 0x120, 1.0); w16(g + 0x128, 1); w16(g + 0x12a, 1); w16(g + 0x12c, 1); w16(g + 0x12e, 0);   /* main_attrib (l.463-465): this program's
                                                                           (width 1.0, styles 1: mcam_saveops.c head()) */
    /* +0x136 colour / +0x13c: default_to_groups_color ? default_groups_color : main_color (l.466-471); the config key of
       default_to_groups_color is NOT DECODED: the measured parts have +0x13c = 0 and colour 12 (default_groups_color's default,
       FUN_1803ba970, decomp/xform/mccore_xf_colors_join.c l.422) - user decision LMG-4, pending */
    g[0x136] = 12; w32(g + 0x138, (uint32_t)main_level); g[0x13c] = 0;
    w32(g + 0x140, 0xffffffffu); g[0x1ab9] = 0;                         /* l.472-473 */
    /* InitGroupTpName (@180372620): +0x45a = NCIPrefix(group). NCIPrefix is NOT DECODED; measured: "Machine Group 1" -> "Machine_Group_1"
       (CHAMFER.mcam / CREATE_ARC.mcam): blanks -> '_' (user decision LMG-5, pending) */
    { char *t = (char *)g + 0x45a; memset(t, 0, 0x105); snprintf(t, 0x105, "%s", name); for (; *t; t++) if (*t == ' ') *t = '_'; }
    if (!mg) { memset(g + 0x978, 0, 8); w32(g + 0x1170, 0); memset(g + 0x250, 0, 0x105); }   /* no parent (l.476-480) */
    w32(g + 0x1170, (uint32_t)mach);                                    /* ReplaceTpGroupMachineDef: Machine_ent_idn (mdef_replace.c) */
    memset(g + 0x978, 0, 8);                                            /* the CCNCMachine* (a pointer in memory; 0 here) */
    memset(g + 0x16ac, 0, 0x16e3 - 0x16ac);                             /* the component boundaries (l.503-511) */
    memset(g + 0x18a0, 0, 0x100);                                       /* not mill-turn (l.527) */
}
/* the group's machine definition as written: "%MCAMDIR%" + CSystemProductFile::FullPath(machDefFile, type) (config 25001 lathe, 25000 mill;
   FUN_18026b210 sets it with SetValue(&machDefFile, path, type, 1), decomp/lathe_mgroup/mc_machmenu3.c) after its "<APP_DIR_SHARED>"
   (PathToToken; the 2017 token measured in the parts above: "%MCAMDIR%CNC_Machines\LATHE DEFAULT.mcam-lmd", and in Mastercam's own new mill
   groups "%MCAMDIR%CNC_Machines\MILL DEFAULT.mcam-mmd" (2017 Mill Advanced Training Tutorial Files METRIC/TUTORIAL #6 WIREFRAME.mcam)) */
static int mg_mdef_key(int type) { return 25000 + mg_slot(type); }   /* machDefFile's slots (g_prodTypes {0, 1, 5, 2}): config 25000 mill,
                                                                       25001 lathe, 25002 router (FUN_18026b210's router branch SetValue(&machDefFile,
                                                                       path, 5, 1), decomp/lathe_mgroup/mc_machmenu3.c), 25003 wire */
static void mg_mdef(int type, int metric, char *out, size_t n) {
    char v[1100]; config_value(metric, mg_mdef_key(type), v, sizeof v);
    const char *t = !strncasecmp(v, "<APP_DIR_SHARED>", 16) ? v + 16 : v;
    snprintf(out, n, "%%MCAMDIR%%%s", t);
}
/* ---- the host for the machine / control writers (mdef_read.h mdef_env, ctrl_write.h CtrlWriteEnv): Mastercam's folders in their
   Windows form, from paths.conf - AppDir 3 = shared, 4 = user, each through its drive_x mount back to "X:\..." (path_from_user);
   the program folder (AppDir 2 / 7, and MCDir = the registry Directory, the base of dfltNCPrefix / dfltNCIPrefix / the chook
   defaults) = paths.conf `program`, opt-in (user decision MD-4a, 2026-12-03): Mastercam's install folder, written Windows style
   ("C:\Program Files\mcam2017\") or as a host folder under a drive_x mount; unset = NULL: those paths are neither expanded nor
   tokenised and their defaults not known (the stored bytes kept). exists(): the host file through host_path; a path that does not
   map to this host (no drive mount, a token left) counts as found, so the field is kept as stored (MD-4a). Under the program
   folder when that folder is not on this host: for the control writer (SetFileCommon on the stored path: kept when found) a folder
   or file counts as found; for the machine writer's library SEARCH (MakeLibSearchPaths, whose AppDir(1) entry would otherwise "find"
   any library name there) a file counts as NOT found. Measured with `program` set, scene mg2_oracle against mc-test01: the tool
   library stays the definition's path and pg 2's post exe "APPS\MP.DLL" stays stored, as Mastercam's */
static char g_prog_win[1100];
static int host_exists_x(const char *win, int isdir, int prog_files) {
    char h[2048]; struct stat st;
    if (!win[0]) return 0;
    if (win[0] == '%' || win[0] == '<') return 1;
    if (g_prog_win[0] && !strncasecmp(win, g_prog_win, strlen(g_prog_win))) {
        host_path(g_prog_win, h, sizeof h);
        if (path_is_windows(h) || stat(h, &st)) return isdir || prog_files;
    }
    host_path(win, h, sizeof h);
    if (path_is_windows(h)) return 1;
    if (stat(h, &st)) return 0;
    return isdir ? S_ISDIR(st.st_mode) : S_ISREG(st.st_mode);
}
static int host_exists_(const char *win, int isdir) { return host_exists_x(win, isdir, 1); }
static int host_exists_ctl(const char *win, int isdir, void *ctx) { (void)ctx; return host_exists_x(win, isdir, 1); }
static int host_exists_mdef(const char *win, void *ctx) { (void)ctx; return host_exists_x(win, 0, 0); }
static const char *win_form(const char *key, char *out, size_t n) {
    const char *h = site_path(key); if (!h[0]) return NULL;
    path_from_user(h, "", out, n);
    if (!(isalpha((unsigned char)out[0]) && out[1] == ':')) return NULL;
    size_t l = strlen(out); if (l && out[l - 1] != '\\' && l + 1 < n) { out[l] = '\\'; out[l + 1] = 0; }
    return out;
}
void mcam_ctrl_host_env(McamHostEnv *h) {
    memset(h, 0, sizeof *h);
    CtrlWriteEnv *e = &h->ctl;
    e->appdir[3] = win_form("shared", h->dirs[0], sizeof h->dirs[0]);
    e->appdir[4] = win_form("user", h->dirs[1], sizeof h->dirs[1]);
    {   /* MD-4a: paths.conf `program` (opt-in) - Windows style as given, else a host folder through its drive_x mount */
        const char *p = site_path("program"); char *o = h->dirs[2]; size_t on = sizeof h->dirs[2];
        o[0] = 0;
        if (isalpha((unsigned char)p[0]) && p[1] == ':') {
            snprintf(o, on, "%s", p);
            for (char *q = o; *q; q++) if (*q == '/') *q = '\\';
            size_t l = strlen(o); if (l && o[l - 1] != '\\' && l + 1 < on) { o[l] = '\\'; o[l + 1] = 0; }
        } else if (p[0] && !win_form("program", o, on)) o[0] = 0;
        if (o[0]) e->appdir[2] = e->appdir[7] = e->mcdir = o;
        snprintf(g_prog_win, sizeof g_prog_win, "%s", o);
    }
    e->exists = host_exists_ctl;
    e->user_type = 2;                                  /* get_user_type(): 2 on the user's install (the parts' tokenised post paths) */
    for (int k = 0; k < 2; k++) {
        char p[1100];
        if (site_file(p, sizeof p, "user", k ? "CONFIG/mcamxm.config" : "CONFIG/mcamx.config")[0]) ctrl_cfg_load(e, &h->cfg, p, k);
    }
    e->now = (uint32_t)save_time();                     /* (the control records' +0x30) */
}
/* NCIPrefix(group) (mccore 18015c6a0 -> CCNCMachine::NCIPrefix @180076d60): T's active machine group's control +0x353a = file_ctrl +0x10a as
   ControlTokensToPaths leaves it (ctrl_write.c FC: "%MCAMDIR%" -> AppDir(4), the user's folder, then "%PROJDIR%"); a folder that is not there
   would become dfltNCIPrefix (SetFileCommon) - kept here. 0 = the folder a token stands for is not known on this host */
void (*mcam_nci_rebase_fn)(const char *rec, size_t max, int32_t mg, char *out, size_t n);
int mcam_nci_dir(const McamFile *T, char *out, size_t n) {
    static const char *const TOK[2] = { "%MCAMDIR%", "%PROJDIR%" };
    if (!T->ctl_ok || !T->ctl_ncipath[0]) return 0;
    McamHostEnv *h = xcalloc(1, sizeof *h); mcam_ctrl_host_env(h);
    const char *d[2] = { h->ctl.appdir[4], h->ctl.projdir }; int ok = 1;
    snprintf(out, n, "%s", T->ctl_ncipath);
    for (int k = 0; k < 2 && ok; k++) if (!strncmp(T->ctl_ncipath, TOK[k], 9)) { ok = d[k] && d[k][0]; if (ok) snprintf(out, n, "%s%s", d[k], T->ctl_ncipath + 9); }
    free(h);
    return ok;
}
/* the config value KEY with "<APP_DIR_SHARED>" -> AppDir 3 (NULL: no value, or the shared folder's Windows form not known) */
static const char *cfg_win(const McamHostEnv *h, int metric, int key, char *out, size_t n) {
    char v[1100]; config_value(metric, key, v, sizeof v);
    if (!v[0]) return NULL;
    if (!strncmp(v, "<APP_DIR_SHARED>", 16)) { if (!h->ctl.appdir[3]) return NULL; snprintf(out, n, "%s%s", h->ctl.appdir[3], v + 16); }
    else snprintf(out, n, "%s", v);
    return out;
}
static const char *dir_of(const char *p, char *out, size_t n) {
    if (!p) return NULL;
    snprintf(out, n, "%s", p); char *s = strrchr(out, '\\'); if (!s) return NULL; s[1] = 0; return out;
}
/* mdef_env for a machine of PROD (the config block 2301 + 50 k: 0 mill, 1 lathe, 2 router, 3 wire), as mdef_dump's oracle builds the
   user's (machine_def.md 5): the libraries' defaults, the post / definition / control folders, the insert / holder catalogs */
static void mdef_host_env(McamHostEnv *h, int prod, int metric) {
    mdef_env *e = &h->md; memset(e, 0, sizeof *e);
    e->mcamdir = h->ctl.appdir[3];
    e->appdir = h->ctl.appdir[2];               /* AppDirID 1, the program folder: paths.conf `program` (MD-4a; NULL when unset) */
    e->exists = host_exists_mdef;
    e->dflt_toollib[0] = cfg_win(h, 0, 2301 + 50 * prod, h->s[0], sizeof h->s[0]);
    e->dflt_toollib[1] = cfg_win(h, 1, 2301 + 50 * prod, h->s[1], sizeof h->s[1]);
    e->dflt_matl = cfg_win(h, metric, 2304 + 50 * prod, h->s[2], sizeof h->s[2]);
    e->post_dir = e->dflt_post_dir = dir_of(cfg_win(h, metric, 2305 + 50 * prod, h->s[3], sizeof h->s[3]), h->s[4], sizeof h->s[4]);
    e->machdef_dir = dir_of(cfg_win(h, metric, 25000 + prod, h->s[5], sizeof h->s[5]), h->s[6], sizeof h->s[6]);
    e->dflt_ctrl_dir = dir_of(cfg_win(h, metric, 2502, h->s[7], sizeof h->s[7]), h->s[8], sizeof h->s[8]);
    /* the insert / holder catalogs (machine_def.md 5: CSystemFile::InitDefaults): MCDir + <Prod>\Tools\ (Power\ for wire) + <Prod>_Inch /
       <Prod>_mm + .lic / .lhc, where the file exists */
    static const char *PF[4] = { "Mill", "Lathe", "Router", "Wire" }, *SF[4] = { "Tools", "Tools", "Tools", "Power" };
    if (e->mcamdir) for (int m = 0; m < 2; m++) {
        snprintf(h->cat[m][0], sizeof h->cat[m][0], "%s%s\\%s\\%s_%s.lic", e->mcamdir, PF[prod], SF[prod], PF[prod], m ? "mm" : "Inch");
        snprintf(h->cat[m][1], sizeof h->cat[m][1], "%s%s\\%s\\%s_%s.lhc", e->mcamdir, PF[prod], SF[prod], PF[prod], m ? "mm" : "Inch");
        e->dflt_insert[m] = host_exists_(h->cat[m][0], 0) ? h->cat[m][0] : NULL;
        e->dflt_holder[m] = host_exists_(h->cat[m][1], 0) ? h->cat[m][1] : NULL;
    }
}
/* SaveControlToDb for the new machine: the control definition the machine names (its fixed path, "%MCAMDIR%" -> the shared folder) */
static int32_t new_mach_control(void *ctx, const mdef_machine *m, const char *ctrl_path, int32_t *next, mdef_saved *out) {
    McamHostEnv *h = ctx;
    char cp[0x106], hp[2048], err[256]; snprintf(cp, sizeof cp, "%.*s", 0x104, ctrl_path);
    host_path(cp, hp, sizeof hp);
    CtrlDef *fd = ctrl_open(hp, err, sizeof err);
    if (!fd) { snprintf(h->note, sizeof h->note, "the control definition %s cannot be read (%s): no control records", cp, err); return 0; }
    char post[0x106]; snprintf(post, sizeof post, "%.*s", 0x104, ctrl_path + (0x9b1 - 0x8ac));   /* PostProcFile, machine record +0x9b1 */
    int32_t first = *next, id = ctrl_write_machine(m, fd, post, &h->ctl, first, out, h->note, sizeof h->note);
    ctrl_free(fd);
    if (id) *next = first + 13;
    return id;
}
/* MD-2 (user decision 2026-12-03 "yes on all": the definition file): CreateGroup -> ReplaceTpGroupMachineDef(NULL) -> the machine of
   config 25000 + slot read from its definition file (GroupMachineFromMDFile) and saved with SaveToDb(1) (machine_def.md 8): mdef_save
   with the control written by ctrl_write_machine. The library base's machine (LIB_MACH, the library group's +0x1170) and its control,
   data streams, components, groups, combinations are dropped (KEEP cleared) and the new records inserted before the first of them.
   Ids from the base's largest + 1, eptrs past the base's (the save's rule for new records). Returns the new machine's id, 0 when the
   definition or the library's machine cannot be read (the library's records are then kept: LMG-1's base) */
static int32_t new_machine(const McwFile *b, int type, int metric, int32_t lib_mach, int32_t group_id, char *keep, McwInsert *ins, char *note, size_t noten) {
    static McamHostEnv h; mcam_ctrl_host_env(&h);
    int prod = mg_slot(type);
    mdef_host_env(&h, prod, metric);
    if (!h.md.mcamdir) { snprintf(note, noten, "the shared folder's Windows form is not known (paths.conf shared / drive_c): the library's machine kept"); return 0; }
    char tok[0x105], hp[2048], err[256]; mg_mdef(type, metric, tok, sizeof tok); host_path(tok, hp, sizeof hp);
    {   /* GroupMachineIsHiddenDefault @1800f68b0 (mcmachinedef): reduce_filename's name of the path, _stricmp against
           CSystemProductFile::GetName(&hiddenMachDefFile, product) (@180158660 -> PTToIdx, CSystemFile::GetName @180453940: the name
           without folder and extension) - always the inch object: "Mill(Read-only)" / "Lathe(Read-only)" / "Router(Read-only)" /
           "Wire(Read-only)" (mastercam.dll 0x180870230, InitDefaults @180159ff0 case 5; MD-4b (a)). Then ReplaceTpGroupMachineDef
           @1800f8bd0 sets the defaults libraries: MatlLibFile, ToolLibFile, and on the group SetOpDfltsFile / SetOpLibFile - the
           group's op defaults / op library fields are NOT PORTED here, so such a definition keeps the library's machine (LMG-1) */
        static const char *HID[4] = { "Mill(Read-only)", "Lathe(Read-only)", "Router(Read-only)", "Wire(Read-only)" };
        const char *s = strrchr(tok, '\\'); if (!s) s = strrchr(tok, ':'); s = s ? s + 1 : tok;
        char nm[0x105]; snprintf(nm, sizeof nm, "%s", s); char *dot = strrchr(nm, '.'); if (dot) *dot = 0;
        if (prod >= 0 && prod < 4 && !strcasecmp(nm, HID[prod])) {
            snprintf(note, noten, "machine definition %s is the hidden default (GroupMachineIsHiddenDefault): its library settings are not ported, the library's machine kept", tok);
            return 0;
        }
    }
    mdef_file df, lf; mdef_machine *dm = calloc(1, sizeof *dm), *lm = calloc(1, sizeof *lm); int32_t mach = 0;
    if (!mdef_file_load(&df, hp, err, sizeof err)) { snprintf(note, noten, "machine definition %s: %s (the library's machine kept)", tok, err); free(dm); free(lm); return 0; }
    if (!mdef_machine_read(dm, &df, 0)) { snprintf(note, noten, "machine definition %s: %s (the library's machine kept)", tok, dm->err); mdef_file_free(&df); free(dm); free(lm); return 0; }
    if (!mdef_mem_load(&lf, b->d, b->n, err, sizeof err) || !mdef_machine_read(lm, &lf, lib_mach)) {
        snprintf(note, noten, "the library's machine %d is not read (%s): kept", lib_mach, lm->err[0] ? lm->err : err); mdef_file_free(&df); free(dm); free(lm); return 0;
    }
    /* the library machine's records (by file offset) */
    uint32_t drop[1024]; int nd = 0;
#define DROP(r) do { if ((r) && nd < 1024) drop[nd++] = (r)->off; } while (0)
    DROP(lm->mach);
    for (int k = 0; k < lm->ncomp; k++) DROP(lm->comp[k].r);
    for (int g = 0; g < lm->ngrp; g++) { DROP(lm->grp[g].grp); for (int q = 0; q < lm->grp[g].nparams; q++) DROP(lm->grp[g].params[q]); }
    for (int c = 0; c < lm->ncombo; c++) { DROP(lm->combo[c].combo); for (int q = 0; q < lm->combo[c].nlists; q++) DROP(lm->combo[c].lists[q]); }
    DROP(lm->combo_list);
    {   const mdef_rec *ds = mdef_find(&lf, 29, (int32_t)rd32(lm->mach->ent + 0x135c));
        if (!ds && lm->ncomp) { int bi = (int)(lm->comp[0].r - lf.rec); if (bi > 0 && lf.rec[bi - 1].cls == 0x4000 && lf.rec[bi - 1].sub == 29) ds = &lf.rec[bi - 1]; }
        DROP(ds); }
    {   CtrlDef *cd = ctrl_open_mem(b->d, b->n); CtrlView v;
        if (cd && ctrl_select_db(cd, (int32_t)rd32(lm->mach->ent + 0xe94), &v) == 12)
            for (int k = 0; k < 13; k++) { const CtrlRec *r = k ? v.pg[k - 1] : v.ctl; if (nd < 1024) drop[nd++] = (uint32_t)(r->r - cd->buf) - 4; }
        if (cd) ctrl_free(cd); }
#undef DROP
    /* the new records */
    int64_t max_eptr = 0;
    for (int i = 0; i < b->nseg; i++) if (b->seg[i].kind == SEG_ENT && b->seg[i].len >= 4 + 0x28) { int64_t ep = (int64_t)rd64(b->d + b->seg[i].off + 4 + 0x20); if (ep > max_eptr) max_eptr = ep; }
    int64_t eptr = (max_eptr + 0x1000) & ~(int64_t)0xf;
    mdef_save_opts o = { .first_idn = b->max_ent_idn + 1, .group_id = group_id, .color = 0x9f, .level = 1, .product = 0, .metric = metric,
                         .units = metric, .env = &h.md, .save_control = new_mach_control, .control_ctx = &h };
    /* the control's records: store_ent_assoc with the same session values as the machine's (head(): colour / level, the stamp
       13 45 <product> 01 05 <metric> 00, machine_def.md 4) */
    h.ctl.color = o.color; h.ctl.level = o.level; h.ctl.metric = metric;
    { const uint8_t st[7] = { 0x13, 0x45, (uint8_t)o.product, 1, 5, (uint8_t)metric, 0 }; memcpy(h.ctl.stamp, st, 7); }
    mdef_saved s; char notes[600] = "";
    h.note[0] = 0;
    if (!mdef_save(dm, &o, &s, notes, sizeof notes)) { snprintf(note, noten, "the machine definition is not saved: %s", notes); mdef_file_free(&df); mdef_file_free(&lf); free(dm); free(lm); return 0; }
    size_t tot = 0; for (int i = 0; i < s.n; i++) tot += 4 + s.rec[i].len;
    uint8_t *blk = xmalloc(tot ? tot : 1); size_t at = 0;
    for (int i = 0; i < s.n; i++) {
        uint8_t *e = blk + at + 4; w32(blk + at, s.rec[i].len); memcpy(e, s.rec[i].ent, s.rec[i].len);
        w64(e + 0x20, (uint64_t)eptr); eptr += 0x400;        /* the database's file position (head()'s rule for new ASSOC records) */
        w32(e + 0x30, h.ctl.now);                            /* store_ent_assoc / rewrite_ent_assoc(ent, 1): the save time */
        if (s.rec[i].role == 7) mach = s.rec[i].idn;
        at += 4 + s.rec[i].len;
    }
    int first = -1;
    for (int i = 0; i < b->nseg && first < 0; i++) for (int k = 0; k < nd; k++) if (b->seg[i].off == drop[k]) { first = i; break; }
    if (first < 0 || !mach) { free(blk); mach = 0; snprintf(note, noten, "the library's machine records are not found: kept"); }
    else {
        for (int i = 0; i < b->nseg; i++) for (int k = 0; k < nd; k++) if (b->seg[i].off == drop[k]) { keep[i] = 0; break; }
        ins->before = first; ins->bytes = blk; ins->len = tot;
    }
    mdef_saved_free(&s); mdef_file_free(&df); mdef_file_free(&lf); free(dm); free(lm);
    return mach;
}

/* MG = 0: the defaults library as it is (a new part without a machine group made here: its groups are the library's); else 1 + the type of
   the machine group made here (mcam_load.h McamFile.new_mgroup: 1 mill, 2 lathe) - the library's group block is replaced by that group and
   its toolpath group, built as InitGroup builds them */
static int new_base(McwFile *m, int metric, int mg, char *msg, size_t msgn, char *note, size_t noten) {
    int type = mg - 1, lathe = type == 1;
    const McwFile *b = mg > 0 ? mg_library(type, metric) : mill_library(metric);
    if (!b) { snprintf(msg, msgn, "no operation defaults library (config %d in the user's %s) to start a new part from", 2303 + 50 * mg_slot(type < 0 ? 0 : type), metric ? "mcamxm.config" : "mcamx.config"); return 0; }
    const uint8_t *lg = mg ? library_group(b) : NULL;
    if (mg && !lg) { snprintf(msg, msgn, "the defaults library %s has no machine group", b->path); return 0; }
    {   /* the library's machine group = config 25000 (25001 lathe) ? (op_group +0x355 machine definition, compared by file name) */
        char want[1100]; config_value(metric, mg_mdef_key(type < 0 ? 0 : type), want, sizeof want);
        const char *wn = strrchr(want, '\\'); wn = wn ? wn + 1 : want;
        int found = 0;
        for (int i = 0; i + 1 < b->nseg && !found; i++)
            if (b->seg[i].kind == SEG_ENT && b->seg[i].cls == 0x200 && b->seg[i].sub == 0x0f && b->seg[i + 1].kind == SEG_OOB && b->seg[i + 1].len >= 4 + 0x1ae0) {
                const uint8_t *g = b->d + b->seg[i + 1].off + 4;   /* first group record: the machine group */
                char mm[0x106]; memcpy(mm, g + 0x355, 0x105); mm[0x105] = 0;
                const char *mn = strrchr(mm, '\\'); mn = mn ? mn + 1 : mm;
                found = 1;
                if (wn[0] && strcasecmp(mn, wn)) snprintf(note, noten, "the defaults library's machine (%s) is not config %d's (%s)", mn, mg_mdef_key(type < 0 ? 0 : type), wn);
            }
    }
    char *keep = xcalloc(b->nseg, 1); int hdr = -1, tlm = -1, gseg = -1;
    for (int i = 0; i < b->nseg; i++) {
        const McwSeg *s = &b->seg[i];
        int drop = s->kind == SEG_NCI || s->kind == SEG_SOLID_TAIL ||
                   (s->kind == SEG_ENT && s->cls != 0x200 && s->cls != 0x4000) ||                      /* geometry, solids */
                   (s->kind == SEG_ENT && s->cls == 0x4000 && (s->sub == 1 || s->sub == 2 || s->sub == 3 || s->sub == 5 || s->sub == 31)) ||
                   /* the lathe library's tools (LTL_ID 8: a new group has none, SetAbandonedToolsToMachineGroup @180257f10 moves tools only to a
                      mill / router machine) and stock / chuck boundaries (LBDRY_ID 10: InitGroup zeroes the group's component ids, l.503-511) */
                   (lathe && s->kind == SEG_ENT && s->cls == 0x4000 && (s->sub == 8 || s->sub == 10));
        keep[i] = !drop;
        if (mg && s->kind == SEG_OOB && i > 0 && b->seg[i - 1].kind == SEG_ENT && b->seg[i - 1].cls == 0x200 && b->seg[i - 1].sub == 0x0f) { keep[i] = 0; gseg = i; }
        if (s->kind == SEG_ENT && s->cls == 0x200 && s->sub == 0x0d && s->len >= 4 + 0x80) hdr = i;   /* written up to +0x7f */
        if (s->kind == SEG_ENT && s->cls == 0x4000 && s->sub == 33 && s->len >= 4 + 0x378 + 11 && b->d[s->off + 4 + 0x56]
            && !memcmp(b->d + s->off + 4 + 0x378, "\xff\xff\x05\x00\x05\x00TlMgr", 11)) tlm = i;
    }
    /* the emptied TlMgr: the record's first 0x378 bytes, then the archive TlMgr::DeserializeV5 reads (part_tools.md 1):
       the class tag and three empty lists (items, slot table, lathe slot table) */
    McwInsert ins[3] = { { 0, NULL, 0 }, { 0, NULL, 0 }, { 0, NULL, 0 } }; int nins = 0; uint8_t *tlrec = NULL, *grec = NULL, *mrec = NULL;
    if (gseg >= 0) {   /* the group block (u32 count, then the records + their member entries, mcam_grp.h): the machine group and its toolpath group */
        char mdef[0x105]; mg_mdef(type, metric, mdef, sizeof mdef);
        size_t gn = 4 + 2 * 0x1ae0; grec = xcalloc(gn, 1); w32(grec, 2);
        int32_t mach = (int32_t)rd32(lg + 0x1170);                      /* the library's machine record (LMG-1), unless: */
        {   /* MD-2: the machine of the definition file with its control (new_machine); not readable -> the library's (note) */
            char mn[400] = "";
            int32_t nm = new_machine(b, type, metric, mach, 1, keep, &ins[nins], mn, sizeof mn);
            if (nm) { mach = nm; mrec = ins[nins].bytes; nins++; }
            else if (mn[0]) snprintf(note, noten, "%s", mn);
        }
        /* the names: COpMgrTree::InitFileName (@18035e560) with the user's naming rules (config 22001-22005 / 22007-22011: "Machine Group" /
           "Toolpath Group", delimiter "-", start 1) give these; this program shows them (core_ui cui_ops.c mach_grp_name / tp_grp_name).
           The general naming rules are NOT PORTED */
        lmg_record(grec + 4, type, lg, NULL, 1, "Machine Group-1", 0, mdef, mach, 1);
        lmg_record(grec + 4 + 0x1ae0, type, lg, grec + 4, 2, "Toolpath Group-1", 1, mdef, mach, 1);
        ins[nins].before = gseg; ins[nins].bytes = grec; ins[nins].len = gn; nins++;
    }
    if (tlm >= 0) {
        static const uint8_t ar[] = { 0xff, 0xff, 5, 0, 5, 0, 'T', 'l', 'M', 'g', 'r', 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 };
        size_t L = 4 + 0x378 + sizeof ar; tlrec = xmalloc(L);
        memcpy(tlrec, b->d + b->seg[tlm].off, 4 + 0x378); memcpy(tlrec + 4 + 0x378, ar, sizeof ar); w32(tlrec, (uint32_t)(L - 4));
        keep[tlm] = 0; ins[nins].before = tlm; ins[nins].bytes = tlrec; ins[nins].len = L; nins++;
    }
    size_t n; uint8_t *d = mcw_build(b, keep, nins ? ins : NULL, nins, &n);
    if (hdr >= 0) {                                                      /* header: no ops / refs / NCI; setup moved */
        size_t hoff = 0; for (int i = 0; i < hdr; i++) if (keep[i]) hoff += b->seg[i].len;
        uint8_t *H = d + hoff + 4;
        uint32_t setup = rd32(H + 0x74), shift = 0;
        for (int i = 0; i < b->nseg; i++) if (!keep[i] && b->seg[i].off < setup) shift += (uint32_t)b->seg[i].len;
        for (int k = 0; k < nins; k++) if (b->seg[ins[k].before].off < setup) shift -= (uint32_t)ins[k].len;
        w32(H + 0x6c, 0); w32(H + 0x70, 0); if (setup) w32(H + 0x74, setup - shift); w32(H + 0x78, 0xffffffffu);
    }
    free(keep); free(tlrec); free(grec); free(mrec);
    char err[200];
    if (!mcw_open_mem(m, d, n, err, sizeof err)) { snprintf(msg, msgn, "%s", err); return 0; }
    snprintf(m->path, sizeof m->path, "%s", b->path);
    return 1;
}

/* the base of a new part with a machine group of TYPE (0 mill, 1 lathe) made here (new_base: the image the save starts from) written to
   PATH: the UI reads the group from it (core_ui cui_grpprops.c mg_create) */
int mcam_mgroup_base_write(int type, int metric, const char *path, char *msg, size_t msgn) {
    McwFile m; char note[400] = "", err[300];
    msg[0] = 0;
    if (!new_base(&m, metric, 1 + type, msg, msgn, note, sizeof note)) return 0;
    int ok = mcw_write(&m, NULL, 0, path, err, sizeof err);
    if (!ok) snprintf(msg, msgn, "%s", err); else if (note[0]) snprintf(msg, msgn, "%s", note);
    mcw_close(&m);
    return ok;
}

/* ------------------------------------------------------------------------------------------------ a second machine group */
/* formats/machine_group.md 6. Machine > Mill / Lathe / Router (FUN_18026b210 -> FUN_18026d430 "UpdateToolpathGroup": OMcreateGroup(NULL,
   type, 0, 0, 1), then OMcreateGroup(NULL, type, mgid, 0, 1); formats/lathe_machine_group.md 1 step 5) and Groups > New Machine group
   (COpMgrTree::OnRclick 0xe22..0xe25, decomp/opman_onrclick.c l.1576-1653) make a machine group whatever the part holds: on a part that
   already has one it is another root group. COpMgrTree::CreateGroup @1803949e0 (decomp/opman_handlers_d1.c l.2111-2680): the name from
   CreateGroupName (l.2330), list_grp_add_empty(name, parent 0, 1, 1, type) = InitGroup (the id OpenID, the lowest unused; the group at the
   end of the list), ReplaceTpGroupMachineDef (l.2440: the group's own machine, CCNCMachine::SaveToDb with the database's next ids),
   AddGroup + MoveInsertItem (l.2484-2493: the insert arrow into it); then the overload @180395600 makes its toolpath group with parent =
   the new group (l.2828-2846: MoveInsertItem(-parent), CreateGroup(.., 1, ..) = a toolpath group). The two group records are the ones the
   first group's path builds (new_base, written by mcam_mgroup_base_write: one builder, so a change of how a new group is built applies to
   both) with the new ids / names; its machine is the one that base holds, written with SaveToDb's ids (mdef_save, viewer/mdef_read.c)
   and its control with RewriteLink's (mga_control). */
static void stock_patch(McwFile *m, const McamFile *F);
static void grp_patch(McwFile *m, const McamFile *F);
static size_t new_pos(const McwFile *m, const char *keep, const McwInsert *ins, int nins, size_t pos);
static int grp_seg(const McwFile *m) {   /* the group block's system record (sub 0x0f) followed by the block; -1 none */
    for (int i = 0; i + 1 < m->nseg; i++)
        if (m->seg[i].kind == SEG_ENT && m->seg[i].cls == 0x200 && m->seg[i].sub == 0x0f && m->seg[i + 1].kind == SEG_OOB && m->seg[i + 1].len >= 4) return i;
    return -1;
}
/* the part as the save starts from it, with the groups made here (F->mga) and the records of groups no longer active (F->mgov): the group
   block gets the overrides and the new records at its end (WriteFileGroups writes the list in its order; a new root group is added last,
   AddGroup, and SortGroupListToMatchTree keeps the tree's order), the machine / control records follow the part's last machine record
   (the database's next ids come after the part's; measured in the user's mc-test01.mcam: Machine Group-2's records 81..116 right after
   Machine Group-1's machine 79 and its A33 80). The header's setup / NCI offsets move with the bytes. M is replaced. Being the last
   top-level group with +0x134 == 1, the last group made here is the one a reopen makes active (mcam_load.c: LoadTree @18037e0c0,
   RetrieveInsertLocationGroupIndex @180901090), the group that was active when the part was saved */
/* the records a machine group's delete removes from the database (formats/machine_group.md 8): TpGrpList::DeleteGroupNode @1808fcb70
   (mccore, Ghidra) for a root group of the Toolpaths manager (+0x10c == 0, +0x134 == 1) -> DeleteCNCMachine(&machine, 1) @1800f5af0
   (mcmachinedef) -> CCNCMachine::DeleteMachine(1, 1) @1800552a0: DeleteCtrl(1) @180054ee0 (CCNCControl::DeleteCopyDB + the ASSOC 23
   control record), every component group (13 and its parameter lists 21), the component tree (12 / ClassEnt 38), the reference positions
   and machining modes (none here: mdef_machine_read refuses them), the axis combinations (26, their lists 15, the list at +0xea4),
   CDataStreams::DeleteEnt (the ASSOC 29 at machine +0x135c) and the machine record (ASSOC 22). The machine of group record G is read from
   the part image as mdef_machine_read reads one (the records it reaches); OFFS gets their file offsets (the u32 length). 0: not read
   (MSG says why) */
static int mgdel_machine(const McwFile *m, const uint8_t *g, size_t **offs, int *noffs, char *msg, size_t msgn) {
    int32_t mach = (int32_t)rd32(g + 0x1170);
    if (mach <= 0) return 1;                                           /* (no machine: DeleteGroupNode's machine pointer is NULL) */
    mdef_file f; char err[256];
    if (!mdef_mem_load(&f, m->d, m->n, err, sizeof err)) { snprintf(msg, msgn, "the part's machine records: %s", err); return 0; }
    mdef_machine *mm = calloc(1, sizeof *mm);
    if (!mm || !mdef_machine_read(mm, &f, mach)) { snprintf(msg, msgn, "the machine (%d) of the deleted group: %s", mach, mm ? mm->err : "no memory"); free(mm); mdef_file_free(&f); return 0; }
    #define ADD_(r) do { const mdef_rec *r_ = (r); if (r_) { *offs = xrealloc(*offs, sizeof **offs * (size_t)(*noffs + 1)); (*offs)[(*noffs)++] = r_->off; } } while (0)
    ADD_(mm->mach);
    for (int k = 0; k < mm->ncomp; k++) ADD_(mm->comp[k].r);
    for (int k = 0; k < mm->ngrp; k++) { ADD_(mm->grp[k].grp); for (int j = 0; j < mm->grp[k].nparams; j++) ADD_(mm->grp[k].params[j]); }
    for (int k = 0; k < mm->ncombo; k++) { ADD_(mm->combo[k].combo); for (int j = 0; j < mm->combo[k].nlists; j++) ADD_(mm->combo[k].lists[j]); }
    ADD_(mm->combo_list);
    if (mm->mach->len >= 0x135c + 4) { int32_t ds = (int32_t)rd32(mm->mach->ent + 0x135c); if (ds > 0) ADD_(mdef_find(&f, 29, ds)); }
    #undef ADD_
    int32_t ctl = mm->mach->len >= 0xe94 + 4 ? (int32_t)rd32(mm->mach->ent + 0xe94) : 0;
    free(mm); mdef_file_free(&f);
    if (ctl > 0) {                                                     /* DeleteCtrl: the control and its pages (DeleteCopyDB) */
        CtrlDef *pd = ctrl_open_mem(m->d, m->n); CtrlView v; memset(&v, 0, sizeof v);
        if (pd && ctrl_select_db(pd, ctl, &v) > 0) {
            const CtrlRec *rs[1 + CTRL_NPAGES]; int nr = 0; rs[nr++] = v.ctl; for (int k = 0; k < CTRL_NPAGES; k++) rs[nr++] = v.pg[k];
            for (int k = 0; k < nr; k++) if (rs[k]) { *offs = xrealloc(*offs, sizeof **offs * (size_t)(*noffs + 1)); (*offs)[(*noffs)++] = (size_t)(rs[k]->r - pd->buf) - 4; }
        }
        if (pd) ctrl_free(pd);
    }
    return 1;
}
/* a deleted lathe root group's stock / chuck / tailstock / steady rest boundaries: DeleteGroupNode's FUN_180040190(group) (mccore @180040190,
   Ghidra): for a root group (+0x10c == 0, +0x134 == 1) of type 1 or 6 (+0x19e8) each of the six component ids at +0x16ac / +0x16b4 /
   +0x16bc / +0x16c4 / +0x16cc / +0x16d4 that is not 0 -> get_lbdry_ent(id) (the LBDRY_ID record, ASSOC subtype 10, with that ent idn) ->
   delete_ent_assoc. (The LATHEPROJECTCLASS::UnDefine* calls after it clear the lathe project's memory / display only: COMPONENTCLASS::
   UnDefine(0) @18000e320 in mclathe deletes no record with its argument 0.) */
static void mgdel_lathe(const McwFile *m, const uint8_t *g, size_t **offs, int *noffs) {
    if (rd32(g + 0x10c) != 0 || (int16_t)rd16(g + 0x134) != 1 || (g[0x19e8] != 1 && g[0x19e8] != 6)) return;
    for (int c = 0; c < 6; c++) {
        int32_t id = (int32_t)rd32(g + 0x16ac + 8 * c); if (!id) continue;
        for (int i = 0; i < m->nseg; i++)
            if (m->seg[i].kind == SEG_ENT && m->seg[i].cls == 0x4000 && m->seg[i].sub == 10 && m->seg[i].len >= 4 + 0x38 && (int32_t)rd32(m->d + m->seg[i].off + 4 + 0x34) == id) {
                *offs = xrealloc(*offs, sizeof **offs * (size_t)(*noffs + 1)); (*offs)[(*noffs)++] = m->seg[i].off; break;
            }
    }
}
static int mgdel_has(const McamFile *F, int32_t id) { for (int i = 0; i < F->nmgdel; i++) if (F->mgdel[i] == id) return 1; return 0; }
/* M rebuilt in memory with INS and without the segments KEEP leaves out, the header's NCI positions moved with them */
static int mcw_rebuild(McwFile *m, const char *keep, const McwInsert *ins, int nins, char *msg, size_t msgn) {
    size_t n; uint8_t *d = mcw_build(m, keep, ins, nins, &n);
    for (int i = 0; i < m->nseg; i++) if (m->seg[i].kind == SEG_ENT && m->seg[i].cls == 0x200 && m->seg[i].sub == 0x0d && m->seg[i].len >= 4 + 0x80) {
        uint8_t *H = d + new_pos(m, keep, ins, nins, m->seg[i].off) + 4;
        int y18 = m->major == 0x14;
        uint8_t *Hs = H + (y18 ? 0x78 : 0x74), *Hn = H + (y18 ? 0x80 : 0x78);
        uint32_t sp = rd32(Hs), np = rd32(Hn);
        if (sp && sp != 0xffffffffu) w32(Hs, (uint32_t)new_pos(m, keep, ins, nins, sp));
        if (np && np != 0xffffffffu) w32(Hn, (uint32_t)new_pos(m, keep, ins, nins, np));
        break;
    }
    char path[1024]; snprintf(path, sizeof path, "%s", m->path);
    mcw_close(m);
    char err[200];
    if (!mcw_open_mem(m, d, n, err, sizeof err)) { snprintf(msg, msgn, "%s", err); return 0; }
    snprintf(m->path, sizeof m->path, "%s", path);
    return 1;
}
static int mga_apply_groups(McwFile *m, const McamFile *F, char *msg, size_t msgn) {
    if (!F->nmga && !F->nmgov && !F->nmgdel && !F->grp_order) return 1;
    int gi = grp_seg(m);
    if (gi < 0) { snprintf(msg, msgn, "the part has no group block for the machine groups made here"); return 0; }
    const McwSeg *gs = &m->seg[gi + 1];
    const uint8_t *gr[256]; int ng = 0; size_t bl = mcam_grp_block(m->d + gs->off, gs->len, gr, 256, &ng);
    if (!bl || ng > 256) { snprintf(msg, msgn, "the part's group block is not read here"); return 0; }
    int nr_add = 0; for (int a = 0; a < F->nmga; a++) nr_add += F->mga[a].ng == 1 || F->mga[a].ng == 3 ? 1 : 2;   /* (a toolpath group made here, or a
                                                                       machine group made here whose toolpath group was deleted: one record) */
    size_t add = (size_t)nr_add * 0x1ae0, nb = gs->len + add;
    uint8_t *blk = xmalloc(nb);
    /* the part's groups without the ones deleted here (F->mgdel: TpGrpList::DeleteGroupNode takes the group out of the list, so
       WriteFileGroups no longer writes it - its record and its member entries); a deleted root group's machine records: below */
    size_t *doffs = NULL; int ndoffs = 0, nkeep = 0; size_t w = 4;
    {
        const uint8_t *p = m->d + gs->off; size_t off = 4;
        for (int k = 0; k < ng; k++) {
            const uint8_t *g = p + off; int32_t nm = (int32_t)rd32(g + 0x110); size_t len = mcam_grp_rec + (size_t)nm * MCAM_GRP_MEMBER;
            if (!mgdel_has(F, (int32_t)rd32(g))) { memcpy(blk + w, g, len); w += len; nkeep++; }
            else if (rd32(g + 0x10c) == 0 && (int16_t)rd16(g + 0x134) == 1) {
                if (!mgdel_machine(m, g, &doffs, &ndoffs, msg, msgn)) { free(blk); free(doffs); return 0; }
                mgdel_lathe(m, g, &doffs, &ndoffs);
            }
            /* TODO (MG3-1 answered 2026-12-03: port it; branch tool-archive-write): DeleteByMachineGroup for every deleted group (this
               record's id): the TlMgr archive (ASSOC 33) without that machine group's assemblies and their TL_ID records -
               tool_archive_delete_by_mgroup(...) here once that branch is merged (formats/machine_group.md 8.1 step 5) */
            off += len;
        }
    }
    for (int a = 0; a < F->nmga; a++) { int k = F->mga[a].ng == 1 || F->mga[a].ng == 3 ? 1 : 2; memcpy(blk + w, F->mga[a].grec, (size_t)k * 0x1ae0); w += (size_t)k * 0x1ae0; }
    size_t bl_new = w;
    memcpy(blk + w, m->d + gs->off + bl, gs->len - bl); w += gs->len - bl;   /* (bytes after the walked block, none measured, stay after) */
    nb = w;
    w32(blk, (uint32_t)(nkeep + nr_add));
    if (F->nmgov) {   /* the records of groups edited while they were the active one (+0x110, the member count, and the members stay) */
        const uint8_t *nr[512]; int nn = 0; mcam_grp_block(blk, bl_new, nr, 512, &nn); if (nn > 512) nn = 512;
        for (int o = 0; o < F->nmgov; o++)
            for (int k = 0; k < nn; k++) if ((int32_t)rd32(nr[k]) == F->mgov[o].id) {
                uint8_t *r = (uint8_t *)nr[k]; memcpy(r, F->mgov[o].rec, 0x110); memcpy(r + 0x114, F->mgov[o].rec + 0x114, 0x1ae0 - 0x114); }
    }
    if (F->grp_order) {   /* groups dragged here: WriteFileGroups writes the group list in its order (each record with its member entries) */
        const uint8_t *nr[512]; int nn = 0; mcam_grp_block(blk, bl_new, nr, 512, &nn);
        if (nn > 512) { snprintf(msg, msgn, "more than 512 groups: their changed order is not written"); free(blk); free(doffs); return 0; }
        uint8_t *nb2 = xmalloc(nb); size_t w2 = 4; char used[512] = { 0 }; memcpy(nb2, blk, 4);
        for (int pass = 0; pass < 2; pass++)
            for (int i = 0; i < (pass ? 1 : F->nlgrp); i++) for (int k = 0; k < nn; k++) if (!used[k] && (pass || (int32_t)rd32(nr[k]) == F->lgrp[i].id)) {
                size_t len = mcam_grp_rec + (size_t)(int32_t)rd32(nr[k] + 0x110) * MCAM_GRP_MEMBER; memcpy(nb2 + w2, nr[k], len); w2 += len; used[k] = 1; }
        memcpy(nb2 + w2, blk + w2, nb - w2); free(blk); blk = nb2;
        nn = 0; mcam_grp_block(blk, bl_new, nr, 512, &nn);   /* a toolpath group moved into another machine group: its parent, +0x10c (MoveGroup l.8641 on) */
        for (int k = 0; k < nn && k < 512; k++) for (int i = 0; i < F->nlgrp; i++) if ((int32_t)rd32(nr[k]) == F->lgrp[i].id && F->lgrp[i].parent > 0 && rd32(nr[k] + 0x10c) != 0)
            w32((uint8_t *)nr[k] + 0x10c, (uint32_t)F->lgrp[i].parent);
    }
    size_t rn = 0; for (int a = 0; a < F->nmga; a++) rn += F->mga[a].recsn;
    uint8_t *recs = rn ? xmalloc(rn) : NULL; rn = 0;
    for (int a = 0; a < F->nmga; a++) { memcpy(recs + rn, F->mga[a].recs, F->mga[a].recsn); rn += F->mga[a].recsn; }
    int after = -1;
    for (int i = 0; i < m->nseg; i++) if (m->seg[i].kind == SEG_ENT && m->seg[i].cls == 0x4000 && m->seg[i].sub == 22) after = i;
    for (int i = 0; after < 0 && i < m->nseg; i++) if (m->seg[i].kind == SEG_ENT && m->seg[i].cls == 0x4000 && m->seg[i].sub == 1) after = i - 1;
    int before = after >= 0 ? after + 1 : m->first_nci >= 0 ? m->first_nci : m->nseg;
    if (before <= gi + 1) before = gi + 2;
    char *keep = xmalloc((size_t)m->nseg); memset(keep, 1, (size_t)m->nseg); keep[gi + 1] = 0;
    for (int i = 0; i < m->nseg; i++)                                  /* a deleted machine group's machine / control records */
        if (m->seg[i].kind == SEG_ENT) for (int k = 0; k < ndoffs; k++) if (doffs[k] == m->seg[i].off) keep[i] = 0;
    free(doffs);
    McwInsert ins[2] = { { gi + 1, blk, nb }, { before, recs, rn } }; int nins = rn ? 2 : 1;
    int rb = mcw_rebuild(m, keep, ins, nins, msg, msgn);
    free(keep); free(blk); free(recs);
    if (!rb) return 0;
    /* a group whose Machine Group Properties was OKed while it was the active one (formats/machine_group.md 7.6): CGroupPg0::OnOK
       (@1801e0a40) rewrote its machine and control right then (MD-3 / MD-3a), so the save rewrites them as for the active group */
    for (int o = 0; mach_rewrite && o < F->nmgov; o++) if (F->mgov[o].rewrite && (int32_t)rd32(F->mgov[o].rec + 0x1170) > 0)
        mach_rewrite(m->d, m->n, (int32_t)rd32(F->mgov[o].rec + 0x1170));
    return 1;
}
#include "mcam_lathecomp.inc"
static int mga_apply(McwFile *m, const McamFile *F, char *msg, size_t msgn) { return mga_apply_groups(m, F, msg, msgn) && lse_apply(m, F, msg, msgn); }
/* SaveControlToDb (@18005ae70) for the machine of the group's base: its control's records (ASSOC 23 and its pages, ASSOC 24) with the next
   ids and the links RewriteLink (@18003b860; formats/control_def.md 6, branch mdef-read4 ctrl_write.c) gives them: control +0x6c own id,
   +0x70 first page, +0xf8 + 4 k page k; page +0x70 the previous (page 0: the control), +0x74 the next (the last: itself). Measured: the
   two controls of mc-test01.mcam (66 / 103) hold exactly these links. The other bytes are the base's (its library copy) */
typedef struct { const mdef_file *f; } MgaCtl;
static int32_t mga_control(void *ctx, const mdef_machine *mm, const char *ctrl_path, int32_t *next_idn, mdef_saved *out) {
    (void)ctrl_path;
    const mdef_file *f = ((const MgaCtl *)ctx)->f;
    int32_t old = (int32_t)rd32(mm->mach->ent + 0xe94);
    const mdef_rec *c = old > 0 ? mdef_find(f, 23, old) : NULL;
    if (!c || c->len < 0x128) return 0;
    const mdef_rec *pg[12]; int np = 0;
    for (int32_t at = (int32_t)rd32(c->ent + 0x70), hop = 0; at > 0 && np < 12 && hop < 64; hop++) {
        const mdef_rec *p = mdef_find(f, 24, at); if (!p || p->len < 0x7c) break;
        pg[np++] = p; int32_t nx = (int32_t)rd32(p->ent + 0x74); if (nx == at) break; at = nx;
    }
    int32_t cid = (*next_idn)++;
    mdef_saved_add(out, 23, c->ent, c->len, cid);
    uint8_t *e = out->rec[out->n - 1].ent; memset(e + 0x20, 0, 8);
    w32(e + 0x6c, (uint32_t)cid); w32(e + 0x70, (uint32_t)(np ? cid + 1 : 0));
    for (int k = 0; k < 12; k++) w32(e + 0xf8 + 4 * k, (uint32_t)(k < np ? cid + 1 + k : 0));
    for (int k = 0; k < np; k++) {
        int32_t id = cid + 1 + k;
        mdef_saved_add(out, 24, pg[k]->ent, pg[k]->len, id);
        uint8_t *q = out->rec[out->n - 1].ent; memset(q + 0x20, 0, 8);
        w32(q + 0x70, (uint32_t)(k ? id - 1 : cid)); w32(q + 0x74, (uint32_t)(k + 1 < np ? id + 1 : id));
    }
    *next_idn = cid + 1 + np;
    return cid;
}
/* the active group's edits (Stock Setup, Files / Tool Settings: F's fields) into its record before another group becomes the active
   one (a group made here, mcam_mgroup_add, or one clicked, mcam_mgroup_switch): the record the save would write (stock_patch /
   grp_patch on M, the part as the save starts from it) is kept in F->mgov with the edit flags, so the save writes it (mga_apply) and the
   group gets its edits back when it is the active one again. M is patched in place */
static void mga_capture(McwFile *m, McamFile *F, int gi) {
    if (!F->stock_dirty && !F->grp_dirty) return;
    if (F->stock_dirty) stock_patch(m, F);
    if (F->grp_dirty) grp_patch(m, F);
    const uint8_t *gr[256]; int ng = 0; mcam_grp_block(m->d + m->seg[gi + 1].off, m->seg[gi + 1].len, gr, 256, &ng);
    for (int k = 0; k < ng && k < 256; k++) {
        int32_t id = (int32_t)rd32(gr[k]);
        if (id != F->stock_grp && !(F->grp_rec && id == F->grp_id)) continue;
        int o = 0; while (o < F->nmgov && F->mgov[o].id != id) o++;
        if (o == F->nmgov) { F->mgov = xrealloc(F->mgov, sizeof *F->mgov * (size_t)(F->nmgov + 1)); memset(&F->mgov[o], 0, sizeof F->mgov[o]); F->mgov[o].id = id; F->nmgov++; }
        memcpy(F->mgov[o].rec, gr[k], 0x1ae0);
        if (id == F->stock_grp && F->stock_dirty) { F->mgov[o].stock_dirty = 1; F->mgov[o].stock_plane_dirty |= F->stock_plane_dirty; }
        if (F->grp_rec && id == F->grp_id && F->grp_dirty) F->mgov[o].grp_dirty = 1;
        if (F->grp_rec && id == F->grp_id && F->grp_rewrite) F->mgov[o].rewrite = 1;
    }
}
int mcam_mgroup_add(McamFile *F, int type, const char *gbase, char *msg, size_t msgn) {
    msg[0] = 0;
    McwFile m; char err[300], note[400];
    if (F->path[0]) { if (!mcw_open(&m, F->path, err, sizeof err)) { snprintf(msg, msgn, "%s", err); return 0; } }
    else if (!new_base(&m, mcam_is_metric(F), F->new_mgroup, msg, msgn, note, sizeof note)) return 0;
    if (m.from_newer || m.major == 0x14) { mcw_close(&m); snprintf(msg, msgn, "a machine group added to a %s part is NOT PORTED", m.from_newer ? "Mastercam 2019+" : "Mastercam 2018"); return 0; }
    if (!mga_apply(&m, F, msg, msgn)) { mcw_close(&m); return 0; }
    int gi = grp_seg(&m);
    if (gi < 0) { mcw_close(&m); snprintf(msg, msgn, "the part has no group block (adding one is NOT PORTED)"); return 0; }
    mga_capture(&m, F, gi);   /* the active group's edits into its record before the new group becomes the active one */
    /* ids: TpGrpList::OpenID (InitGroup l.453): the lowest id from 1 no group has, the machine group's first; names: CreateGroupName ->
       InitFileName (@18035e560, decomp/opman_handlers_d1.c l.10983-11040): the rule's string + delimiter + the counter from its start,
       the first one no group has (GetGroupPtr). The user's rules (config 22001-22005 / 22007-22011: "Machine Group" / "Toolpath Group",
       "-", 1, 1) give these; the general naming rules are NOT PORTED (as new_base) */
    const uint8_t *gr[256]; int ng = 0; mcam_grp_block(m.d + m.seg[gi + 1].off, m.seg[gi + 1].len, gr, 256, &ng); if (ng > 256) ng = 256;
    int32_t ids[258]; int nid = 0; for (int k = 0; k < ng; k++) ids[nid++] = (int32_t)rd32(gr[k]);
    int32_t gid[2] = { 0, 0 };
    for (int j = 0; j < 2; j++) {
        int32_t v = 1; for (;;) { int used = 0; for (int k = 0; k < nid; k++) if (ids[k] == v) used = 1; if (!used) break; v++; }
        ids[nid++] = v; gid[j] = v;
    }
    char gname[2][0x105];
    for (int j = 0; j < 2; j++)
        for (int c = 1; c < 0x7fff; c++) {
            snprintf(gname[j], 0x105, "%s-%d", j ? "Toolpath Group" : "Machine Group", c);
            int used = 0; for (int k = 0; k < ng; k++) if (!strncmp((const char *)gr[k] + 4, gname[j], 0x104)) used = 1;
            if (!used) break;
        }
    /* the group's base (the first group's builder: new_base of this type, written by the caller with mcam_mgroup_base_write) */
    McwFile b;
    if (!mcw_open(&b, gbase, err, sizeof err)) { mcw_close(&m); snprintf(msg, msgn, "%s", err); return 0; }
    int bgi = grp_seg(&b); const uint8_t *bg[4]; int bn = 0;
    if (bgi >= 0) mcam_grp_block(b.d + b.seg[bgi + 1].off, b.seg[bgi + 1].len, bg, 4, &bn);
    if (bn != 2) { mcw_close(&m); mcw_close(&b); snprintf(msg, msgn, "the group's base has %d groups (2 expected)", bn); return 0; }
    struct McMgAdd A; memset(&A, 0, sizeof A);
    A.type = type; A.mid = gid[0]; A.tid = gid[1]; snprintf(A.mname, sizeof A.mname, "%s", gname[0]); snprintf(A.tname, sizeof A.tname, "%s", gname[1]);
    memcpy(A.grec, bg[0], 0x1ae0); memcpy(A.grec + 0x1ae0, bg[1], 0x1ae0);
    int32_t bmach = (int32_t)rd32(bg[0] + 0x1170);
    mcw_close(&b);
    /* the machine: CCNCMachine::SaveToDb (mdef_save) of the base's machine, from the part's next id, with the new group's id */
    mdef_file mf; if (!mdef_part_load(&mf, gbase, err, sizeof err)) { mcw_close(&m); snprintf(msg, msgn, "%s", err); return 0; }
    mdef_machine mm; memset(&mm, 0, sizeof mm);
    if (!mdef_machine_read(&mm, &mf, bmach)) { mcw_close(&m); snprintf(msg, msgn, "the group's machine (%d): %s", bmach, mm.err); mdef_file_free(&mf); return 0; }
    MgaCtl cc = { &mf };
    mdef_save_opts so; memset(&so, 0, sizeof so);
    /* SaveToDb's store_ent_assoc stamps every record with the session's colour / level / product / units (head()); the same values as the
       first group's (new_machine): records SaveToDb makes anew (the data streams, A29) would otherwise keep a zeroed header */
    so.first_idn = m.max_ent_idn + 1; so.group_id = A.mid; so.color = 0x9f; so.level = 1; so.product = 0; so.metric = mcam_is_metric(F); so.units = -1;
    so.env = NULL; so.save_control = mga_control; so.control_ctx = &cc;
    mdef_saved sv; char notes[600] = "";
    if (!mdef_save(&mm, &so, &sv, notes, sizeof notes) || sv.n < 1) { mcw_close(&m); mdef_file_free(&mf); snprintf(msg, msgn, "the group's machine is not written"); return 0; }
    size_t rn = 0; for (int i = 0; i < sv.n; i++) rn += 4 + sv.rec[i].len;
    A.recs = xmalloc(rn); A.recsn = rn; rn = 0;
    for (int i = 0; i < sv.n; i++) {
        uint8_t *e = A.recs + rn + 4; w32(A.recs + rn, sv.rec[i].len); memcpy(e, sv.rec[i].ent, sv.rec[i].len);
        e[0x48] = (uint8_t)m.major; e[0x49] = (uint8_t)m.minor;          /* the part's version, as every record the save writes */
        if (sv.rec[i].sub == 22) A.mach = sv.rec[i].idn;
        if (sv.rec[i].sub == 23) A.ctl = sv.rec[i].idn;
        rn += 4 + sv.rec[i].len;
    }
    mdef_saved_free(&sv); mdef_file_free(&mf); mcw_close(&m);
    /* the group records: InitGroup's identity fields with the new ids / names (l.451-459), NCIPrefix (InitGroupTpName @180372620: blanks ->
       '_', user decision LMG-5, as lmg_record), the machine (ReplaceTpGroupMachineDef: +0x1170 = Machine_ent_idn; the toolpath group's
       bytes 0x148.. are the machine group's, InitGroup l.206-247) */
    for (int j = 0; j < 2; j++) {
        uint8_t *g = A.grec + 0x1ae0 * j;
        w32(g, (uint32_t)gid[j]); memset(g + 4, 0, 0x105); snprintf((char *)g + 4, 0x105, "%s", gname[j]);
        w32(g + 0x10c, (uint32_t)(j ? gid[0] : 0)); w32(g + 0x110, 0);
        { char *t = (char *)g + 0x45a; memset(t, 0, 0x105); snprintf(t, 0x105, "%s", gname[j]); for (; *t; t++) if (*t == ' ') *t = '_'; }
        w32(g + 0x1170, (uint32_t)A.mach);
    }
    F->mga = xrealloc(F->mga, sizeof *F->mga * (size_t)(F->nmga + 1)); F->mga[F->nmga++] = A;
    (void)notes;                                                       /* (mdef_save: "paths not modelled" - the base's, a library copy) */
    return 1;
}
/* a toolpath group under the existing machine group MID, made as Mastercam makes it when an operation is made with the insert arrow at
   the machine group's top (formats/machine_group.md 7.5): TpGrpList::SetDefaultOperationGroup @180901440 (decomp/xformop/xform_assoc.c
   l.15759: the arrow's group is a machine group, +0x10c == 0 -> OMcreateGroup(NULL, its type +0x19e8, its id, 0, 1)) = COpMgrTree::
   CreateGroup for a toolpath group: the name CreateGroupName ("Toolpath Group" + "-" + the first unused counter, as mcam_mgroup_add),
   the id OpenID (the lowest unused), InitGroup with the parent's bytes 0x148.. (lmg_record, l.206-247), the parent's machine
   (+0x1170) and machine definition (+0x355), the level main_level; appended to the group list (InitGroup) and the insert arrow moved
   into it (MoveInsertItem(-new), opman_handlers_d1.c l.2845). F->mga gets it (ng 1); *TID its id */
/* NAME NULL: CreateGroupName's "Toolpath Group-N" (mcam_tpgroup_add); NAME with UNIQ: the name FBM's FUN_1801134e0 makes from NAME
   (mcam_tpgroup_add_named); NAME without UNIQ: NAME as given (mcam_tpgroup_add_under, Start Hole's list_grp_add_empty) */
static int tpgroup_add_from(McamFile *F, int32_t mid, const char *name, int uniq, int32_t body, int32_t *tid, char *msg, size_t msgn) {
    msg[0] = 0;
    McwFile m; char err[300], note[400];
    if (F->path[0]) { if (!mcw_open(&m, F->path, err, sizeof err)) { snprintf(msg, msgn, "%s", err); return 0; } }
    else if (!new_base(&m, mcam_is_metric(F), F->new_mgroup, msg, msgn, note, sizeof note)) return 0;
    if (m.from_newer || m.major == 0x14) { mcw_close(&m); snprintf(msg, msgn, "a toolpath group added to a %s part is NOT PORTED", m.from_newer ? "Mastercam 2019+" : "Mastercam 2018"); return 0; }
    if (!mga_apply(&m, F, msg, msgn)) { mcw_close(&m); return 0; }
    int gi = grp_seg(&m);
    if (gi < 0) { mcw_close(&m); snprintf(msg, msgn, "the part has no group block"); return 0; }
    const uint8_t *gr[256]; int ng = 0; mcam_grp_block(m.d + m.seg[gi + 1].off, m.seg[gi + 1].len, gr, 256, &ng); if (ng > 256) ng = 256;
    const uint8_t *par = NULL; for (int k = 0; k < ng; k++) if ((int32_t)rd32(gr[k]) == mid && (name || rd32(gr[k] + 0x10c) == 0)) par = gr[k];
    if (!par) { mcw_close(&m); snprintf(msg, msgn, "group %d is not in the part", mid); return 0; }
    int32_t root = mid;                                  /* NAME: PAR may be a toolpath group (list_grp_add_empty under the active group): its root machine group */
    for (int hop = 0; hop < 32; hop++) { const uint8_t *q = NULL; for (int k = 0; k < ng; k++) if ((int32_t)rd32(gr[k]) == root) q = gr[k]; if (!q || !rd32(q + 0x10c)) break; root = (int32_t)rd32(q + 0x10c); }
    int32_t v = 1; for (;;) { int used = 0; for (int k = 0; k < ng; k++) if ((int32_t)rd32(gr[k]) == v) used = 1; if (!used) break; v++; }
    char nm[0x105];
    if (name && uniq) {   /* FBM: FUN_1801134e0 (mm l.195337-195380; called by FUN_180113010 l.195256 with the suffix DAT_180309308 = "": no "-" + suffix) */
        char s[0x200], base[0x200]; size_t n = 0;
        for (const char *c = name; *c && n + 1 < sizeof s; c++) s[n++] = *c == ':' ? '-' : *c;   /* Replace(':', '-') */
        s[n] = 0;
        static const char *const rep[2] = { " - ", "--" };   /* Replace(" - " DAT_18031f77c, "-"), Replace("--" DAT_180329084, "-" DAT_180328c4c): CString::Replace, one pass left to right */
        for (int r = 0; r < 2; r++) { char t[0x200]; size_t w = 0, L = strlen(rep[r]);
            for (size_t i = 0; s[i]; ) { if (!strncmp(s + i, rep[r], L)) { t[w++] = '-'; i += L; } else t[w++] = s[i++]; }
            t[w] = 0; memcpy(s, t, w + 1); }
        /* GetGroup(name) = TpGrpList::GroupByName over the whole group list (decomp/opman_mccore_grpname.c l.130-170; its IndexByName compare is NOT
           READ: an exact compare, as mcam_tpgroup_add's) */
        snprintf(base, sizeof base, "%s", s);
        for (int c = 0; ; c++) {
            if (c) { char d[16]; snprintf(d, sizeof d, "%3d", c); for (char *q = d; *q; q++) if (*q == ' ') *q = '0';   /* "%3d" DAT_180329088, Replace(' ', '0') */
                     snprintf(s, sizeof s, "%s-%s", base, d); }                                                      /* "%s-%s" */
            if (strlen(s) > 0x103) { mcw_close(&m); snprintf(msg, msgn, "the group name \"%.40s...\" is longer than 259 characters: OMcreateGroupName(name, 1) (FUN_1801134e0) is NOT DECODED", s); return 0; }
            int used = 0; for (int k = 0; k < ng; k++) if (!strncmp((const char *)gr[k] + 4, s, 0x104)) used = 1;
            if (!used) break;
            if (c > 999) { mcw_close(&m); snprintf(msg, msgn, "no free group name for \"%s\"", base); return 0; }   /* ("%3d" stops being three digits) */
        }
        /* FUN_180113390 (mm l.195296-195334): Replace(':', '-') and Replace(" - ", "-") again and FUN_1801134e0 while GetGroup(name) finds one: no
           change to the name made above; then OMcreateGroup(name, product_number(), root, 0, 0) -> COpMgrTree::CreateGroup @180395600
           (decomp/opman_handlers_d1.c l.2683-2873): with a parent the type comes from the root group, +0x19e8 (the inner CreateGroup @1803949e0
           l.2358-2360: param_1 = root +0x19e8, so product_number() changes nothing here); CheckGroupName (l.2341) passes a unique name
           that is not "Undefined" (core string 5014); then the group as CreateGroupName's (below). The 5th argument 0 (not 1): the inner
           CreateGroup takes the new group's parent from the tree's drop-highlight item (TVM_GETNEXTITEM 0x110a, 8) / GetSelectedGroup(1) (l.2295-2321) instead of the
           insert arrow's group (+0x37b4), after MoveInsertItem(-root, 1) (l.2845). Decoded (2026-12-11): MoveInsertItem(-root, 1)
           (decomp/opman_tree_all.c l.4355-4398 -> MoveInsertItem(item) l.4430-4520: a group item, local_318 == -1, puts the arrow in that group,
           +0x37b4 = root, +0x37b8 = 0); GetSelectedGroup(1) (mccore 18039add0, dumped 2026-12-11) = GetArrowItem's group = the root; the
           drop-highlight item exists only while the tree is a drag-and-drop target (none during FBM Drill). So the parent = the root machine group MID */
        snprintf(nm, sizeof nm, "%s", s);
    } else
    for (int c = 1; !name && c < 0x7fff; c++) {
        snprintf(nm, sizeof nm, "Toolpath Group-%d", c);
        int used = 0; for (int k = 0; k < ng; k++) if (!strncmp((const char *)gr[k] + 4, nm, 0x104)) used = 1;
        if (!used) break;
    }
    if (name && !uniq) snprintf(nm, sizeof nm, "%s", name);
    struct McMgAdd A; memset(&A, 0, sizeof A);
    A.ng = 1; A.type = par[0x19e8]; A.mid = root; A.tid = v; A.mach = (int32_t)rd32(par + 0x1170); A.ctl = 0;
    snprintf(A.tname, sizeof A.tname, "%s", nm); snprintf(A.mname, sizeof A.mname, "%.*s", 0x104, (const char *)par + 4);
    char mdef[0x106]; memcpy(mdef, par + 0x355, 0x105); mdef[0x105] = 0;
    lmg_record(A.grec, par[0x19e8], NULL, par, v, nm, mid, mdef, A.mach, F->main_level > 0 ? F->main_level : 1);
    if (body) {   /* CopyGroup (decomp/opman_tree_all.c l.5856-5902): the source's bytes +0x148 .. +0x1a68 (0x31 x 0x80 + 0xa0) over the new group's, +0x978 (a pointer) 0 */
        const uint8_t *s = NULL; for (int k = 0; k < ng; k++) if ((int32_t)rd32(gr[k]) == body) s = gr[k];
        if (!s) { mcw_close(&m); snprintf(msg, msgn, "group %d is not in the part", body); return 0; }
        memcpy(A.grec + 0x148, s + 0x148, 0x31 * 0x80 + 0xa0); w64(A.grec + 0x978, 0);
        A.mach = (int32_t)rd32(A.grec + 0x1170);
    }
    mcw_close(&m);
    F->mga = xrealloc(F->mga, sizeof *F->mga * (size_t)(F->nmga + 1)); F->mga[F->nmga++] = A;
    *tid = v;
    return 1;
}
static int tpgroup_add_impl(McamFile *F, int32_t mid, const char *name, int uniq, int32_t *tid, char *msg, size_t msgn) { return tpgroup_add_from(F, mid, name, uniq, 0, tid, msg, msgn); }
/* COpMgrDrop::CopyGroup @1803457b0 (decomp/opman_tree_all.c l.5691): a new toolpath group under toolpath group TGT's machine group, its name
   CreateGroupName's, its settings SRC's. Nested groups are refused by the caller (core_ui cui_opdrag.c) */
int mcam_tpgroup_copy(McamFile *F, int32_t src, int32_t tgt, int32_t *tid, char *msg, size_t msgn) {
    int32_t mid = mcam_mgroup_parent(F, tgt);            /* l.5806-5811: the parent is the TARGET's (+0x10c) */
    if (mid <= 0 || mcam_mgroup_parent(F, src) <= 0) { snprintf(msg, msgn, "group %d is not a toolpath group of the part", mid <= 0 ? tgt : src); return 0; }
    return tpgroup_add_from(F, mid, NULL, 0, src, tid, msg, msgn);
}
int mcam_tpgroup_add(McamFile *F, int32_t mid, int32_t *tid, char *msg, size_t msgn) { return tpgroup_add_impl(F, mid, NULL, 0, tid, msg, msgn); }
/* a toolpath group named from NAME under the existing machine group MID, as FBM Drill's FUN_180113390 makes it (FUN_1801134e0 makes the name
   unique: NAME, NAME-001, NAME-002, ...; then OMcreateGroup(name, product_number(), MID, 0, 0)). F->mga gets it (ng 1); *TID its id */
int mcam_tpgroup_add_named(McamFile *F, int32_t mid, const char *name, int32_t *tid, char *msg, size_t msgn) { return tpgroup_add_impl(F, mid, name, 1, tid, msg, msgn); }
/* a toolpath group NAME under group PARENT (a machine or a toolpath group): mcmill FUN_1800936c0's list_grp_add_empty(name, the active group, ..)
   (decomp/mcmill_all.c l.98943; Start Hole's "Drill Start Holes"). As mcam_tpgroup_add, its record +0x10c = PARENT, McMgAdd.mid = the root machine group */
int mcam_tpgroup_add_under(McamFile *F, int32_t parent, const char *name, int32_t *tid, char *msg, size_t msgn) { return tpgroup_add_impl(F, parent, name, 0, tid, msg, msgn); }
static void base_groups(const McwFile *mm, const McamFile *F, int32_t *gp, int32_t *mgp);
/* group G's root machine group (GetRootGroup): G itself when it has no parent; -1 = no such group (a group made here: F->mga; else F->lgrp) */
static int32_t fbm_group_root(const McamFile *F, int32_t g) {
    if (g <= 0 || mgdel_has(F, g)) return -1;
    for (int a = 0; a < F->nmga; a++) { if (F->mga[a].tid == g && F->mga[a].ng != 3) return F->mga[a].mid; if (F->mga[a].mid == g) return g; }
    for (int hop = 0, id = g; hop < 32; hop++) {
        int k = -1; for (int i = 0; i < F->nlgrp; i++) if (F->lgrp[i].id == id) k = i;
        if (k < 0) return -1;
        if (F->lgrp[k].parent == 0) return id;
        id = F->lgrp[k].parent;
    }
    return -1;
}
/* FBM Drill's toolpath group for parent O and its children CH (formats/fbm_probe_stock_plan.md 1.9-1.12). GroupOperations FUN_180115180 with block
   +0x1c == 0 (the only mode fbm_op_make accepts; mm l.196779-196791): when the parent's op +0xf0 (short, record +0x158) < 1 or GetGroup(op +0x28c =
   record +0x2f4) finds nothing, FUN_180113010 (mm l.195161-195291): the record read again (GetOperationEnt); FUN_180119550(0x88); the root group of
   its group (GetRootGroup(record +0x2f4, 1), l.195214) and OMmoveInsertItemIntoMachineGroup(root); the name: core string 336 "FBM Drill" (LoadString
   0x150 with the core resource handle, @18011311b; "FBM Drill" DAT_180328c50 if it is empty), core string 0x814c = 33100 "Wizard Holes" when record
   +0x2360 (op +0x22f8, a byte) != 0 (@18011314c-180113163); with record +0x158 < 1 or the group missing (l.195247): LAB_180113292 -> FUN_1801134e0 / FUN_180113390
   (mcam_tpgroup_add_named: the name made unique, the group made under the root); the parent's record +0x2f4 = the new group (FUN_180117730, l.195262-
   195266). Then every child whose group differs: FUN_180117b30(.., group, child) (l.196926-196927: op +0x28c = the group, SetOperation). With +0x158
   >= 1 and the group there: the parent's group kept, the children moved into it. FUN_180113010's other branch (+0x158 >= 1, the group there:
   l.195268-195280, FUN_180116420) is not reached from GroupOperations (it calls FUN_180113010 only when one of the two fails).
   A NEW parent: store_ent_assoc zeroes record +0x158 (decomp/mccore_tooladd.c l.7434, param_3 == 1; the caller zeroes it), so it always gets a new
   group; edit_operation then counts the edit (fbm_edit_count: +0x158 = 1), so its regenerations keep that group; its own group
   before that is InitOperation's (SetDefaultOperationGroup: the insert arrow's toolpath group TP, 0 = the save's rule, base_groups). Sets o->grp /
   mgrp / grp_new and CH[k]->p.mg_tp. 1 = done; 0 + msg (F unchanged) */
int mcam_fbm_group(McamFile *F, struct FbmOp *o, CamOp **ch, int n, int32_t tp, char *msg, size_t msgn) {
    msg[0] = 0;
    if (!o || !o->rec || o->recn < 0x2938) { snprintf(msg, msgn, "no FBM Drill record"); return 0; }
    int16_t f158 = 0; int32_t g = 0, root = -1;
    memcpy(&f158, o->rec + 0x158, 2);   /* a new op: its caller zeroed it (store_ent_assoc); a made / stored parent: its edit count (fbm_edit_count) */
    if (o->file_id > 0) { memcpy(&g, o->rec + 0x2f4, 4); root = fbm_group_root(F, g); }
    else if (tp > 0) { g = tp; root = fbm_group_root(F, g); }
    else {
        McwFile m; char err[300], note[400]; int32_t mg = -1;
        if (F->path[0]) { if (!mcw_open(&m, F->path, err, sizeof err)) { snprintf(msg, msgn, "%s", err); return 0; } }
        else if (!new_base(&m, mcam_is_metric(F), F->new_mgroup, msg, msgn, note, sizeof note)) return 0;
        if (m.from_newer || !mga_apply(&m, F, msg, msgn)) { if (!msg[0]) snprintf(msg, msgn, "a Mastercam 2019+ part"); mcw_close(&m); return 0; }
        base_groups(&m, F, &g, &mg); mcw_close(&m);
        root = mg > 0 ? mg : -1;
    }
    if (f158 >= 1 && root > 0) { o->grp = g; o->mgrp = root; o->grp_new = 0; }   /* GroupOperations: the parent's group kept */
    else {
        /* GetRootGroup(record +0x2f4, 1) of a group that is not there: what its argument 1 gives is NOT DECODED (FUN_180113010 returns NULL when it
           gives none: "CFBM_Utils::GroupOperations() - unable to create main FBM group!", l.196788) - refused */
        if (root <= 0) { snprintf(msg, msgn, "the operation's toolpath group %d is not in the part: GetRootGroup(group, 1) of a missing group is NOT DECODED (CFBM_Utils::GroupOperations)", g); return 0; }
        int32_t tid = 0;
        if (!mcam_tpgroup_add_named(F, root, o->rec[0x2360] ? "Wizard Holes" : "FBM Drill", &tid, msg, msgn)) return 0;
        o->grp = tid; o->mgrp = root; o->grp_new = 1;
    }
    for (int k = 0; k < n; k++) if (ch[k]) ch[k]->p.mg_tp = o->grp;
    return 1;
}
/* the part as the save starts from it, with the active group's edits kept (mga_capture), written to PATH: the UI reads it with
   mcam_load_active_grp = the group to make active (another group clicked in the Toolpaths manager, formats/machine_group.md 7) */
int mcam_mgroup_image(McamFile *F, const char *path, char *msg, size_t msgn) {
    msg[0] = 0;
    McwFile m; char err[300], note[400];
    if (F->path[0]) { if (!mcw_open(&m, F->path, err, sizeof err)) { snprintf(msg, msgn, "%s", err); return 0; } }
    else if (!new_base(&m, mcam_is_metric(F), F->new_mgroup, msg, msgn, note, sizeof note)) return 0;
    if (m.from_newer) { mcw_close(&m); snprintf(msg, msgn, "a Mastercam 2019+ part: its groups are not switched here (NOT PORTED)"); return 0; }
    if (!mga_apply(&m, F, msg, msgn)) { mcw_close(&m); return 0; }
    int gi = grp_seg(&m);
    if (gi < 0) { mcw_close(&m); snprintf(msg, msgn, "the part has no group block"); return 0; }
    mga_capture(&m, F, gi);
    int ok = mcw_write(&m, NULL, 0, path, err, sizeof err);
    if (!ok) snprintf(msg, msgn, "%s", err);
    mcw_close(&m);
    return ok;
}
static int xmach_apply(McwFile *m, const McamFile *F, char *msg, size_t msgn);   /* drops into another machine group (below) */
/* the part's records as the save would start from them (a new part: new_base's; the groups made / edited here applied, the active group's
   edits patched in) written to PATH, F unchanged: the Mastercam post reads the machine / control definition, the groups and the planes
   from it (core_ui post_ops_mp) when the part has no file or its file does not hold them yet */
/* the lathe Tplanes the ops made here added (F->planes_list[].made; formats/lathe_tool_library.md 3.2): the MastercamPlanes record written again
   (planes_write.c planes_write_add). 0 none made, 1 *seg / *rec / *n set, -1 not written (err) */
static int made_planes_rec(const McwFile *m, const McamFile *F, int fresh, int *seg, uint8_t **rec, size_t *n, char *err, size_t errn) {
    int i = 0; while (i < F->nplanes_list && !F->planes_list[i].made) i++;
    if (i >= F->nplanes_list) return 0;
    McamPlaneInfo *add = xcalloc((size_t)F->nplanes_list, sizeof *add); int na = 0, r = -1; char c[64];
    snprintf(err, errn, "the part has no planes record");
    for (int k = i; k < F->nplanes_list; k++) if (F->planes_list[k].made) add[na++] = F->planes_list[k];
    mcam_config_value(mcam_is_metric(F), 5055, c, sizeof c);             /* defaultPlaneColor (mccore FUN_1801d3400: 0x13bf) */
    for (int k = 0; k < m->nseg; k++) {
        const McwSeg *g = &m->seg[k]; uint8_t *o = NULL; size_t on = 0;
        if (g->kind != SEG_ENT || g->cls != 0x4000 || g->sub != 36 || g->len < 4 + 0x69 || !m->d[g->off + 4 + 0x56]) continue;
        if (planes_write_add(m->d + g->off + 4 + 0x68, g->len - 4 - 0x68, add, na, c[0] ? atoi(c) : 10, fresh, &o, &on, err, errn)) {
            *seg = k; *n = 4 + 0x68 + on; *rec = xmalloc(*n); memcpy(*rec, m->d + g->off, 4 + 0x68); w32(*rec, (uint32_t)(0x68 + on)); memcpy(*rec + 4 + 0x68, o, on); free(o); r = 1; }
        break;
    }
    free(add);
    return r;
}
int mcam_post_image(const McamFile *F, const char *path, char *msg, size_t msgn) {
    msg[0] = 0;
    McwFile m; char err[300], note[400];
    if (F->path[0]) { if (!mcw_open(&m, F->path, err, sizeof err)) { snprintf(msg, msgn, "%s", err); return 0; } }
    else if (!new_base(&m, mcam_is_metric(F), F->new_mgroup, msg, msgn, note, sizeof note)) return 0;
    if (m.from_newer) { mcw_close(&m); snprintf(msg, msgn, "a Mastercam 2019+ part"); return 0; }
    if (!mga_apply(&m, F, msg, msgn) || !xmach_apply(&m, F, msg, msgn)) { mcw_close(&m); return 0; }
    if (F->stock_dirty) stock_patch(&m, F);
    if (F->grp_dirty) grp_patch(&m, F);
    /* the lathe Tplanes made here: the save writes them (made_planes_rec), so the sections' plane names (20012 ..) read them */
    int pseg = -1; uint8_t *prec = NULL; size_t pn = 0; McwInsert pins; char *keep = NULL; int ok;
    if (made_planes_rec(&m, F, !F->path[0], &pseg, &prec, &pn, err, sizeof err) == 1) {
        keep = xmalloc((size_t)m.nseg); memset(keep, 1, (size_t)m.nseg); keep[pseg] = 0; pins.before = pseg; pins.bytes = prec; pins.len = pn;
        size_t on = 0; uint8_t *o = mcw_build(&m, keep, &pins, 1, &on); FILE *fp = o ? fopen(path, "wb") : NULL;
        ok = fp && fwrite(o, 1, on, fp) == on; if (fp && fclose(fp)) ok = 0;
        if (!ok) snprintf(err, sizeof err, "%s not written", path);
        free(o); free(keep); free(prec);
    } else ok = mcw_write(&m, NULL, 0, path, err, sizeof err);
    if (!ok) snprintf(msg, msgn, "%s", err);
    mcw_close(&m);
    return ok;
}
/* the machine group (root) of toolpath group TP: a group made here (F->mga), else the part's group list (F->lgrp parents); -1 none */
int32_t mcam_mgroup_parent(const McamFile *F, int32_t tp) {
    for (int a = 0; a < F->nmga; a++) if (F->mga[a].tid == tp) return F->mga[a].mid;
    for (int hop = 0, id = tp; hop < 32; hop++) {
        int k = -1; for (int i = 0; i < F->nlgrp; i++) if (F->lgrp[i].id == id) k = i;
        if (k < 0) return -1;
        if (F->lgrp[k].parent == 0) return id == tp ? -1 : id;
        id = F->lgrp[k].parent;
    }
    return -1;
}

/* ------------------------------------------------------------------------------------------------ drops into another machine group
   (core_ui cui_opxmach.c): the stored ops moved there - F.ops[].raw holds what their records get - and the tools copied for them */
typedef struct { int slot, num; char name[0x78]; } PartSlot;
const uint32_t mcam_xmach_rng[MCAM_NXMACH][2] = {     /* record offset, bytes */
    { 0xff, 1 },                                       /* op +0x97 (UpdateAxisCombinations) */
    { 0x160, 12 }, { 0x1d8, 0x104 },                   /* OMsetOperationToMachine (a group dropped): op +0xf8 program #, +0xfc / +0x100 the sequence numbers, +0x170 the NCI name */
    { 0x348, 0x288 },                                  /* op +0x2e0 the op_tool_info block, +0x544 the slot */
    { 0x5d0, 2 }, { 0xa10, 1 }, { 0xb50, 1 }, { 0xb52, 40 }, { 0xc82, 1 }, { 0xc84, 1 },   /* op_compat.c's corrections (op_compat_ranges) */
    { 0xba3, 1 },                                      /* UpdateOperations: op +0xb3b = 0 */
    { 0x1200, 16 },                                    /* op +0x1198 the assembly's ID */
    { 0x1220, 8 } };                                   /* op +0x11b8 stream, +0x11bc axis combination id */
static int tl_seg(const McwFile *m, int slot) {
    for (int i = 0; i < m->nseg; i++) if (m->seg[i].kind == SEG_ENT && m->seg[i].cls == 0x4000 && m->seg[i].sub == 3 && m->seg[i].len >= 4 + 0x700
        && (int32_t)rd32(m->d + m->seg[i].off + 4 + 0x2cc) == slot) return i;
    return -1;
}
static int part_slots(const McwFile *m, PartSlot **ps);
static int xmach_apply(McwFile *m, const McamFile *F, char *msg, size_t msgn) {
    int nx = 0, nt = 0; for (int i = 0; i < F->nops; i++) nx += F->ops[i].xmach && F->ops[i].raw; for (int k = 0; k < F->ntools; k++) nt += F->tools[k].xmg > 0;
    if (!nx && !nt) return 1;
    if (m->major == 0x14) { snprintf(msg, msgn, "operations moved into another machine group in a Mastercam 2018 part: NOT PORTED"); return 0; }
    for (int i = 0, cur = -1; i < m->nseg; i++) {
        const McwSeg *g = &m->seg[i];
        if (g->kind == SEG_ENT && g->cls == 0x4000 && g->sub == 1 && g->len >= 4 + 0x1228) {
            uint8_t *e = m->d + g->off + 4; int32_t id = (int32_t)rd32(e + 0x68);
            for (int k = 0; k < F->nops; k++) if (F->ops[k].xmach && F->ops[k].raw && F->ops[k].id == id && F->ops[k].raw_n >= 0x1228)
                for (int q = 0; q < MCAM_NXMACH; q++) memcpy(e + mcam_xmach_rng[q][0], F->ops[k].raw + mcam_xmach_rng[q][0], mcam_xmach_rng[q][1]);
        }
        if (g->kind != SEG_NCI) { cur = -1; continue; }
        if (g->sub == -2 && g->len >= 2 + 0x20) { int32_t id = (int32_t)rd32(m->d + g->off + 2 + 0x1c); cur = -1; for (int k = 0; k < F->nops; k++) if (F->ops[k].xmach && F->ops[k].raw && F->ops[k].id == id) cur = k; }
        /* the tool step's NCI loop: every 1016 record of the op gets the new slot (+0x60) */
        if (cur >= 0 && F->ops[cur].nci_slot > 0 && g->sub == 1016 && g->len >= 2 + 0x64) w32(m->d + g->off + 2 + 0x60, (uint32_t)F->ops[cur].nci_slot);
        if (g->sub == -3) cur = -1;
    }
    if (!nt) return 1;
    /* the copied tools' TL_ID records, as a new tool's (below) */
    PartSlot *ps; int nps = part_slots(m, &ps), hdr = -1, nci = -1; int64_t ep = 0; int32_t idn = m->max_ent_idn + 1, now = save_time(); Buf b = { 0 };
    for (int i = 0; i < m->nseg; i++) { const McwSeg *g = &m->seg[i]; if (g->kind != SEG_ENT) continue;
        const uint8_t *e = m->d + g->off + 4;
        if (g->len >= 4 + 0x28 && rd64(e + 0x20) > ep) ep = rd64(e + 0x20);
        if (g->cls == 0x200 && g->sub == 0x0d && g->len >= 4 + 0x80) hdr = i;
        if (g->cls == 0x4000 && g->sub == 5 && nci < 0) nci = i; }
    if (hdr < 0) { free(ps); snprintf(msg, msgn, "the part has no header record"); return 0; }
    memcpy(g_vstamp, m->d + m->seg[hdr].off + 4 + 0x48, 7); g_vstamp[5] = (uint8_t)mcam_is_metric(F);
    ep = ((ep >> 12) + 1) << 12;
    for (int k = 0; k < F->ntools; k++) if (F->tools[k].xmg > 0) {
        int in = 0; for (int q = 0; q < nps; q++) in |= ps[q].slot == F->tools[k].slot;
        if (in) continue;                              /* (a part saved with it already) */
        uint8_t tr[4 + 0x700]; memset(tr, 0, sizeof tr); w32(tr, 0x700); uint8_t *t = tr + 4;
        head(t, 0x4000, 1, 3, 0x9f, 1, ep, now, idn++, m->major, m->minor, 0); ep += 0x800;
        tool_tp_tool(&F->tools[k], t + 0x68); w32(t + 0x68 + 0x274, (uint32_t)F->tools[k].xmg);
        put(&b, tr, sizeof tr);
    }
    free(ps);
    if (!b.n) return 1;
    char *keep = xmalloc((size_t)m->nseg + 1); memset(keep, 1, (size_t)m->nseg + 1);
    McwInsert ins = { nci >= 0 ? nci : m->first_nci >= 0 ? m->first_nci : m->nseg, b.b, b.n };
    int ok = mcw_rebuild(m, keep, &ins, 1, msg, msgn);
    free(keep); free(b.b);
    return ok;
}

/* ------------------------------------------------------------------------------------------------ tools */
/* An operation names its tool by TlMgr slot (op +0x544 = record +0x5ac, part_tools.md 1.1) and carries the tool's
   op_tool_info block at +0x348 (0x288 bytes up to +0x5d0; in 189/189 user ops byte-identical to the tool's TL_ID body
   but for the op's feed / plunge / retract / rpm and bytes after string NULs). On load (decomp/mccore_tooladd.c):
   ProcessAssocEntity (FUN_1802cf2a0) case 3 collects every TL_ID body (tp_tool, 0x698 bytes) and the post-load
   FUN_1802ce370 calls TlMgr::Add(tp_tool) for each one whose slot the tool system does not have (vfunc +0x200, the
   check bnci_restore reports as "Mill tool does not exist"): TlToolMill::CreateNewFromOldTool + SetupNewAssembly
   build the tool and its assembly. So a tool the part does not have is written as a TL_ID record with a free slot. */
static void add_slot(PartSlot **ps, int *n, int slot, int num, const char *name) {
    *ps = xrealloc(*ps, sizeof **ps * (*n + 1)); (*ps)[*n].slot = slot; (*ps)[*n].num = num;
    snprintf((*ps)[*n].name, sizeof (*ps)[*n].name, "%s", name); (*n)++;
}
/* the base part's tools: TL_ID records (ASSOC 3: ent +0x2cc slot, +0x68 tool #, +0xbe name) and the TlMgr archive's
   slot table (ASSOC 33, part_tools_list) */
static int part_slots(const McwFile *m, PartSlot **ps) {
    int n = 0; *ps = NULL;
    for (int i = 0; i < m->nseg; i++) {
        const McwSeg *g = &m->seg[i]; if (g->kind != SEG_ENT || g->cls != 0x4000) continue;
        const uint8_t *e = m->d + g->off + 4; size_t len = g->len - 4;
        if (g->sub == 3 && len >= 0x2d0) { char nm[0x79]; memcpy(nm, e + 0xbe, 0x78); nm[0x78] = 0; add_slot(ps, &n, (int32_t)rd32(e + 0x2cc), (int32_t)rd32(e + 0x68), nm); }
        if (g->sub == 33 && len > 0x56 && e[0x56]) {
            Tool *t; int k = part_tools_list(e, len, &t);
            for (int j = 0; j < k; j++) { add_slot(ps, &n, t[j].slot, t[j].num, t[j].name); free(t[j].holder_rz); }
            if (k >= 0) free(t);
        }
    }
    return n;
}
/* the tool that owns a slot of the part: the first of F's tools with that slot, when the base part has the slot (its
   TL_ID / TlMgr entry). A tool edited here keeps its slot and stays the part's tool, whatever its number or name now;
   another tool with the same slot (a copy made here) is a new tool */
static int slot_owner(const McamFile *F, const PartSlot *ps, int n, const Tool *t) {
    if (!t || t->slot <= 0) return 0;
    int in = 0; for (int i = 0; i < n && !in; i++) in = ps[i].slot == t->slot;
    if (!in) return 0;
    for (int k = 0; k < F->ntools; k++) if (F->tools[k].slot == t->slot) return &F->tools[k] == t;
    return 0;
}

/* ------------------------------------------------------------------------------------------------ part tools edited
   A part tool changed here is written back where Mastercam keeps it (formats/part_tools.md 10, mcam_write.md 8):
   - the TlMgr archive (ASSOC 33): part_tools_write rebuilds it (TlMgr::Serialize's layout, every unedited byte kept)
     with the changed fields in the tool's objects, its op_tool_info block (TlTool level) and its assembly;
   - its TL_ID record (body = tp_tool, TlTool::SetToOldTool) and the op_tool_info of the operations written here:
     the original bytes, except those that toollib.c tool_tp_tool / tool_op_info give differently for the edited and
     the loaded tool (bytes those builders do not reproduce - legacy holder size +0x2b0, +0x3c8, +0x408, an op's own
     values - stay as stored).
   BASE = the part as loaded (mcam_load of the source), paired with F's tools by slot (slot_owner). */
typedef struct { const Tool *now; Tool base; Tool nb, bb; uint8_t ob_now[0x288], ob_base[0x288]; int res, tl_changed; } TEdit;
static void edit_prep(TEdit *x) {                  /* both tools built from the loaded block and slot */
    x->nb = *x->now; x->bb = x->base;
    memcpy(x->nb.op_info, x->base.op_info, 0x288); x->nb.has_op_info = x->bb.has_op_info = x->base.has_op_info;
    x->nb.slot = x->base.slot;
    tool_op_info(&x->nb, x->ob_now); tool_op_info(&x->bb, x->ob_base);
    uint8_t a[0x698], b[0x698]; tool_tp_tool(&x->nb, a); tool_tp_tool(&x->bb, b);
    x->tl_changed = memcmp(a, b, 0x698) != 0;
}
static void merge_edit(uint8_t *dst, size_t n, const uint8_t *now, const uint8_t *base) {   /* the bytes the edit changes */
    for (size_t k = 0; k < n; k++) if (now[k] != base[k]) dst[k] = now[k];
}
static void edit_tl_body(TEdit *x, uint8_t *body, size_t n) {       /* a TL_ID body (ent +0x68), tp_tool */
    uint8_t a[0x698], b[0x698]; tool_tp_tool(&x->nb, a); tool_tp_tool(&x->bb, b);
    merge_edit(body, n < 0x698 ? n : 0x698, a, b);
}

/* TpToolList::OpenSlot (mccore 0x1808f4df0): the smallest slot >= 1 not in the TlMgr slot map; GetOpenSlot
   (0x1808f1100) also skips slots a TL_ID record holds (VerifyOpenSlot 0x1808f1a60) */
static int open_slot(const PartSlot *ps, int n) {
    for (int s = 1;; s++) { int used = 0; for (int i = 0; i < n && !used; i++) used = ps[i].slot == s; if (!used) return s; }
}

/* ------------------------------------------------------------------------------------------------ export */
/* where byte `pos` of the source ends up: inserted blocks at or before it added, left-out segments before it removed */
static size_t new_pos(const McwFile *m, const char *keep, const McwInsert *ins, int nins, size_t pos) {
    size_t p = pos;
    for (int k = 0; k < nins; k++) { size_t at = ins[k].before < m->nseg ? m->seg[ins[k].before].off : m->n; if (at <= pos) p += ins[k].len; }
    for (int i = 0; i < m->nseg; i++) if (!keep[i] && m->seg[i].off < pos) p -= m->seg[i].len;
    return p;
}

/* the output offset of insertion K (mcw_build's order: before segment i its insertions in list order, then the segment if kept) */
static size_t ins_out_off(const McwFile *m, const char *keep, const McwInsert *ins, int nins, int K) {
    size_t q = 0;
    for (int i = 0; i <= m->nseg; i++) {
        for (int k = 0; k < nins; k++) if (ins[k].before == i) { if (k == K) return q; q += ins[k].len; }
        if (i < m->nseg && keep[i]) q += m->seg[i].len;
    }
    return q;
}

/* a stored op of F with id ID whose NCI was rewritten here and that is not replaced by an edited version */
/* the record bytes of a stored op whose feeds / speed were edited here (Op.xm_log's NCIEDIT lines, bnci_update.h), as Op.raw holds them; O8 = 8: a 2018 record */
static void nciedit_record(const Op *o, uint8_t *rec, size_t recn, uint32_t o8) {
    for (const char *l = o->xm_log; l && *l; ) {
        const char *e = strchr(l, '\n');
        int pos = 0, id; double ma;
        if (!strncmp(l, "NCIEDIT ", 8) && sscanf(l, "NCIEDIT %d %la%n", &id, &ma, &pos) == 2) {
            const char *p = l + pos, *h; size_t nh; uint32_t off;
            while (bnciu_log_run(&p, &off, &h, &nh)) for (size_t k = 0; k < nh / 2; k++) {
                uint32_t at = off + (uint32_t)k; size_t to = at + (at >= 0xf0 ? o8 : 0);      /* 2018: the fields from +0xf0 on 8 later (mcam_op_rec) */
                if (at < o->raw_n && to < recn) rec[to] = o->raw[at]; }
        }
        if (!e) break;
        l = e + 1;
    }
}
/* a stored lathe operation with parameters changed here, or regenerated here (core_ui cui_lstored.inc; formats/lathe.md 19.5): its OP_ID record stays and
   gets the changed bytes, its TP and NCI records stay - the lathe op types have no NCI writer here, so the op is dirty (op +0x94) in the saved part */
/* lathe_nciw.c lnciw_section with the ids the lathe tools made here get in this save (ltl_idn; the part's McLtl.idn of a made tool is not set until
   it is reopened) */
static int lnciw_section_ids(const McamFile *F, const int32_t *ltl_idn, int uid, const NciwPart *P, const NciwOp *no, const Move *mv, int nm, const LnciwExtra *x,
                             NciwBuf *sec, NciwStats *st, char *e2, size_t e2n) {
    McamFile *f = (McamFile *)F; int32_t *sv = ltl_idn ? xcalloc((size_t)F->nltl, sizeof *sv) : NULL;
    for (int i = 0; sv && i < F->nltl; i++) { sv[i] = f->ltl[i].idn; if (ltl_idn[i]) f->ltl[i].idn = ltl_idn[i]; }
    /* the part as the engines saw it (cam2d.c cam_lathe_part_now): a stored lathe op regenerated here is core_ui's own op in its place
       (Op.lf_raw / lf_id), so the components / setup stock of the op (lathe_misc.c lmisc_components) find it by its id */
    McamFile *G = cam_lathe_part_now_op(F, uid, rd32(no->rec + 0x68));
    int ok = lnciw_section(G, P, no, mv, nm, x, LNCIW_MCAMDIR_2017, sec, st, e2, e2n);
    cam_lathe_part_free(G);
    for (int i = 0; sv && i < F->nltl; i++) f->ltl[i].idn = sv[i];
    free(sv);
    return ok;
}
static int lathe_kept(const CamOp *o) { return o->p.type == CAM_LFACE && o->p.file_op_id > 0; }
/* a kept lathe op (above) regenerated here, clean, with its toolpath: the save writes its new NCI section (lathe_nciw.c lnciw_section, POST-LNCI; as the
   in-place regenerated Block Drill below: the old section goes, the new one is written at the NCI block's end, the record's +0xe8 / +0xec / +0xfc = 0 -
   Mastercam's bnci_regenerate -> bnci_section). Not in a 2018 base (MAJOR 0x14: the record's 2018 layout is not checked here: saved dirty as before), not
   when the edited record is not dirty (lf_clean: the stored section stands) */
static int lathe_kept_nci(const CamOp *o, const McamFile *F, int major, int oc) {   /* OC: the record's opcode (ent +0x6c; op_is_lathe @1800c6060) */
    (void)major;
    return lathe_kept(o) && !o->p.lf_clean && o->nm > 0 && !o->dirty && o->p.type != CAM_MANUAL
        && (!o->gen_units || o->gen_units - 1 == (mcam_is_metric(F) != 0)) && ((uint16_t)(oc - 0x3c) <= 12 || (uint16_t)(oc - 0xc9) <= 0x23);
}
static void lathe_kept_patch(const CamOp *op, uint8_t *e, uint32_t n, uint32_t o8) {   /* E = the record in the file's layout, N bytes */
    const CamParams *p = &op->p;
    for (int k = 0; k < p->nrpatch; k++) {
        if (p->rpatch[k].height) continue;
        for (int b = 0; b < p->rpatch[k].n; b++) { uint32_t at = (uint32_t)p->rpatch[k].off + (uint32_t)b; at += at >= 0xf0 ? o8 : 0; if (at < n) e[at] = p->rpatch[k].v[b]; }
    }
    if (strncmp((const char *)e + 0x6e, op->name, 0x77)) { memset(e + 0x6e, 0, 0x78); snprintf((char *)e + 0x6e, 0x78, "%s", op->name); }   /* the comment (op +6) */
    e[0xfc + o8] = (uint8_t)(p->lf_clean ? 0 : 1); e[0xff + o8] = 0;   /* edit_operation's changed case: op +0x94 = 1, +0x97 = 0 */
}
static const Op *rev_op(const McamFile *F, int32_t id, const int32_t *dropped, int ndropped) {
    if (id_in(dropped, ndropped, id)) return NULL;
    for (int k = 0; k < F->nops; k++) if (F->ops[k].id == id && F->ops[k].nci) return &F->ops[k];
    return NULL;
}

/* an op's heights into its record E (ent bytes; formats/mcam_write.md): read back as cam_fileop.c params_from_record does
   (P10027 top +0x2e8 / inc +0x2f0 relative to the chain Z; P10029 depth +0x1a0 / inc +0x1a8 relative to the chain Z, plus
   P10068 stock +0x888; P10024 feed plane +0x190 / inc +0x198 relative to the top; clearance +0x170 / inc +0x178 / on +0x179
   and retract +0x180 / +0x188 / +0x189 relative to the top); a value whose stored form already gives ours is kept (abs / inc
   as stored), else it is written absolute (feed plane: incremental). Used by the save and by cui_grpprops.c's modal copy. */
static void heights_to_record(const McamFile *F, const CamOp *op, uint8_t *e) {
    const CamParams *p = &op->p; int pts = uses_points(p->type);
        {   double cz = 0;
        if (op->nchains && op->chains[0].n) { const Ent *e0 = &F->ents[op->chains[0].ent[0]]; cz = e0->type == E_ARC ? e0->c.z : e0->a.z; }
        else if (pts && op->nholes) { int i; cz = op->holes[0].z;   /* TAP-2: a point with no entity (a solid pick) - its own Z */
            for (i = 0; i < F->nents; i++) { const Ent *en = &F->ents[i];
            if (en->type == E_ARC && fabs(en->c.x - op->holes[0].x) < 1e-6 && fabs(en->c.y - op->holes[0].y) < 1e-6) { cz = en->c.z; break; }
            if (en->type == E_POINT && fabs(en->a.x - op->holes[0].x) < 1e-6 && fabs(en->a.y - op->holes[0].y) < 1e-6) { cz = en->a.z; break; } } }
        #define SAME(a_, b_) (fabs((a_) - (b_)) <= 1e-9 * (1 + fabs(b_)))
        int chamfer = p->type == CAM_CONTOUR && p->contour_type == 1;
        if (p->type == CAM_THREAD) {
            /* Thread Mill's own heights (cam_fileop.c, mcmill FUN_1802374d0): clearance 0x1230, feed plane 0x1238, top
               0x1240, bottom 0x1248, the last three from the point's Z when S16 0x1250 = 1; the common fields are kept */
            int16_t thinc = (int16_t)rd16(e + 0x1250);
            for (int k = 0; k < p->nrpatch; k++) if (p->rpatch[k].off == 0x1250 && p->rpatch[k].n == 2) memcpy(&thinc, p->rpatch[k].v, 2);   /* batch 8: the
                                                    Linking 2837 radio's patch (written after this) decides how the heights are kept */
            double zc = thinc == 1 ? cz : 0;
            if (!SAME(rdd(e + 0x1240) + zc, p->top_z)) wd(e + 0x1240, p->top_z - zc);
            if (!SAME(rdd(e + 0x1248) + zc, p->final_z)) wd(e + 0x1248, p->final_z - zc);
            if (!SAME(rdd(e + 0x1230), p->clearance)) wd(e + 0x1230, p->clearance);
            if (!SAME(rdd(e + 0x1238) - rdd(e + 0x1240), p->feed_plane)) wd(e + 0x1238, rdd(e + 0x1240) + p->feed_plane);
        } else {
        double zstock = rdd(e + 0x888);
        if (!isfinite(zstock) || rd16(e + 0x6c) == 0x66) zstock = 0;   /* Facing: set_depths does not add it (cam_fileop.c params_from_record) */
        double top0 = rdd(e + 0x2e8) + (e[0x2f0] ? cz : 0);
        double fin0 = (e[0x1a8] ? cz + rdd(e + 0x1a0) : rdd(e + 0x1a0)) + zstock;
        double fp0 = e[0x198] ? rdd(e + 0x190) : rdd(e + 0x190) - top0;
        /* 2D chamfer: the reader moves the top to the final Z and the feed plane up by the difference */
        int same_ch = chamfer && SAME(fin0, p->top_z) && SAME(fp0 + top0 - fin0, p->feed_plane);
        double top = chamfer && same_ch ? top0 : p->top_z;
        if (!chamfer ? !SAME(top0, p->top_z) : !same_ch) { wd(e + 0x2e8, p->top_z); e[0x2f0] = 0; top0 = p->top_z; fp0 = e[0x198] ? rdd(e + 0x190) : rdd(e + 0x190) - top0; }
        double ret0 = rdd(e + 0x180) + (e[0x188] ? top0 : 0), clr0 = rdd(e + 0x170) + (e[0x178] ? top0 : 0);
        if (p->retract_z > -1e29) { if (!e[0x189] || !SAME(ret0, p->retract_z)) { wd(e + 0x180, p->retract_z); e[0x188] = 0; } e[0x189] = 1; }
        else e[0x189] = 0;                                          /* off: the stored value / abs-inc kept */
        /* clearance off reads as the retract (on) or top + feed plane: kept off when that is ours */
        /* regen-consistency 2026-11-19: a drill op's feed plane field 0x190 holds the R plane (written below), and the reader's clearance-off
           value is top + its feed plane = the R plane (cam_fileop.c params_from_record) - not top + CamParams.feed_plane */
        double clr_off = e[0x189] ? (p->retract_z > -1e29 ? p->retract_z : ret0) : p->type == CAM_DRILL ? p->r_plane : top + p->feed_plane;
        if (e[0x179] ? !SAME(clr0, p->clearance) : !SAME(clr_off, p->clearance)) { wd(e + 0x170, p->clearance); e[0x178] = 0; e[0x179] = 1; }
        if (p->type == CAM_DRILL) {                                 /* the R plane (p->r_plane absolute) */
            double r0 = rdd(e + 0x190) + (e[0x198] ? top0 : 0);
            if (!SAME(r0, p->r_plane)) { wd(e + 0x190, p->r_plane); e[0x198] = 0; }
        } else if (!chamfer) {
            if (!SAME(fp0, p->feed_plane)) { wd(e + 0x190, p->feed_plane); e[0x198] = 1; }
        } else if (!same_ch) { wd(e + 0x190, p->feed_plane); e[0x198] = 1; }
        /* depth: final Z = depth (+ chain Z when incremental) + stock; the stock is kept, the depth written absolute */
        if (chamfer) { if (!same_ch) { wd(e + 0x888, 0); wd(e + 0x1a0, p->top_z); e[0x1a8] = 0; } }
        else if (!SAME(fin0, p->final_z)) { wd(e + 0x1a0, p->final_z - zstock); e[0x1a8] = 0; }
        }
        #undef SAME
    }
}
/* the height bytes a CamOp is saved with: BASE (its own stored record / the defaults op it is made from) through
   heights_to_record, then its record patches (written last, as the save does) - into OUT (N bytes) */
void mcam_op_record_heights(const McamFile *F, const CamOp *op, const uint8_t *base, uint32_t n, uint8_t *out) {
    memcpy(out, base, n);
    if (n >= 0x1250 + 2) heights_to_record(F, op, out);
    for (int k = 0; k < op->p.nrpatch; k++)
        if ((uint32_t)op->p.rpatch[k].off + op->p.rpatch[k].n <= n) memcpy(out + op->p.rpatch[k].off, op->p.rpatch[k].v, op->p.rpatch[k].n);
}

/* the Stock Setup edited here (formats/mcam_write.md "Stock Setup"): WriteFileGroups writes each op_group as its 0x1ae0
   struct, so the machine group's group_pg3 fields are patched in place in the active machine group's record (the one
   the loader read them from, mcam_load.c): +0x1228 Fit screen, +0x1230.. size, +0x1248.. origin, +0x1260 Display,
   +0x1261 shaded, +0x1264 shape, +0x126c axis, +0x1270 centre on axis, +0x1690 corner, the cylinder's end circles
   (+0x15c0 / +0x1628), and the 12 lines of stock_calc_geom at +0x1380 (what the dialog's OK
   leaves there: stock_ok(1) recomputes them, mccore 0x1800d5d80), the solid id (+0x1268), the STL file (+0x1271, when it
   changed) and the stock plane (+0x8a8, when chosen here). Only when changed here: an untouched part keeps its bytes. */
/* a stored Mastercam op marked by the Stock Setup's regen rule (cui_stock.c stock_regen_mark) */
/* dirty ops (formats/opdlg_port_audit.md "Dirty operations"): also a stored op whose tool was changed here (Op.stale; FUN_180a45440 /
   EditSelectedMillTool write record +0xfc = 1 for it, decomp/opman_tree_all.c l.16422-16425) */
/* a stored Router Block Drill regenerated here (Op.nci_inplace, core_ui cui_dirty.c): its index in F->ops, else -1 */
/* a stored Transform regenerated here that has no NCI section in the part (made here, saved dirty, reopened): its index, else -1 - its section is appended as
   the Block Drill's (an op with one: REVOP replaces it in place) */
static int xf_nosec_op(const McamFile *F, const McwFile *m, int32_t id) {
    for (int i = 0; i < F->nops; i++) { const Op *o = &F->ops[i]; if (o->id != id || o->opcode != 4 || !o->nci_regen || !o->nci || !o->raw || o->made) continue;
        uint32_t o8 = m->major == 0x14 ? 8 : 0;
        for (int k = 0; k < m->nseg; k++) if (m->seg[k].kind == SEG_NCI && m->seg[k].sub == -2 && m->seg[k].len >= 2 + 0x20 + o8 && (int32_t)rd32(m->d + m->seg[k].off + 2 + 0x1c + o8) == id) return -1;
        return i; }
    return -1;
}
static int inplace_op(const McamFile *F, int32_t id) { for (int i = 0; i < F->nops; i++) if (F->ops[i].id == id && F->ops[i].nci_inplace && F->ops[i].raw) return i; return -1; }
/* the part being saved over holds an OP_ID record of op ID (a stored Stock Model op edited here, Op.made set: its record and references are written anew) */
/* Probe ops made here (Op.made, opcode 150) */
int (*mcam_probe_section_fn)(const McamFile *, const struct NciwPart *, int32_t, const uint8_t *, uint32_t, const uint8_t *, uint32_t, long, uint8_t **, size_t *, char *, size_t);
typedef struct { size_t at; int op, tlk; } PrbPend;       /* its record's place in opb, F.ops index, its new tool (newtl) or -1 */
static int prb_made(const McamFile *F) { for (int i = 0; i < F->nops; i++) if (F->ops[i].made && F->ops[i].opcode == 150) return 1; return 0; }
static int base_has_op(const McwFile *m, int32_t id) {
    for (int i = 0; i < m->nseg; i++) { const McwSeg *sg = &m->seg[i];
        if (sg->kind == SEG_ENT && sg->cls == 0x4000 && sg->sub == 1 && sg->len >= 4 + 0xe8 && (int32_t)rd32(m->d + sg->off + 4 + 0x68) == id) return 1; }
    return 0;
}
static int made_not_saved(const Op *x) { int32_t sh; if (!x->made || x->opcode != 0x8b || !x->raw) return 0; memcpy(&sh, x->raw + 0x1b88, 4); return sh == 2 || sh == 3; }
static int regen_op(const McamFile *F, int32_t id) { for (int i = 0; i < F->nops; i++) if (F->ops[i].id == id && (F->ops[i].regen || F->ops[i].stale)) return 1; return 0; }
static void stock_patch(McwFile *m, const McamFile *F) {
    for (int i = 0; i + 1 < m->nseg; i++)
        if (m->seg[i].kind == SEG_ENT && m->seg[i].cls == 0x200 && m->seg[i].sub == 0x0f && m->seg[i + 1].kind == SEG_OOB && m->seg[i + 1].len >= 4 + 0x1ae0) {
            uint8_t *g = m->d + m->seg[i + 1].off + 4;             /* the machine group the loader read (F->stock_grp, the active one) */
            const uint8_t *gr[256]; int ng = 0; mcam_grp_block(m->d + m->seg[i + 1].off, m->seg[i + 1].len, gr, 256, &ng);   /* + member entries (mcam_grp.h) */
            for (int k = 0; k < ng && k < 256; k++)
                if ((int32_t)rd32(gr[k]) == F->stock_grp) g = (uint8_t *)gr[k];
            g[0x1228] = (uint8_t)(F->stock_fit != 0);
            for (int k = 0; k < 3; k++) { wd(g + 0x1230 + 8 * k, F->stock[k]); wd(g + 0x1248 + 8 * k, F->stock_org[k]); }
            g[0x1260] = (uint8_t)(F->stock_disp != 0); g[0x1261] = (uint8_t)(F->stock_shaded != 0);
            w32(g + 0x1264, (uint32_t)F->stock_shape); w16(g + 0x1690, (uint16_t)F->stock_sel);
            w32(g + 0x126c, (uint32_t)F->stock_axis); g[0x1270] = (uint8_t)(F->stock_center != 0);
            w32(g + 0x1268, (uint32_t)F->stock_solid);           /* the solid's id (FUN_1801ed0b0 from +0x10338) */
            if (strncmp((const char *)g + 0x1271, F->stock_file, 0x104)) {   /* the STL file (+0x1271, 0x104 chars): only when changed */
                memset(g + 0x1271, 0, 0x104); memcpy(g + 0x1271, F->stock_file, strnlen(F->stock_file, 0x103)); }
            if (F->stock_plane_dirty) {   /* the stock plane chosen here: Plane::Convert(group_view) - zeroed 0x68 bytes, i16 plane id, i16 view
                                             number, +4 i16 the plane's +0x348 (0 here, cui_stock.c st_plane_selected), +8 matrix rows, +0x50 origin */
                memset(g + 0x8a8, 0, 0x68); w16(g + 0x8a8, (uint16_t)F->stock_vid); w16(g + 0x8aa, (uint16_t)F->stock_vno);
                for (int k = 0; k < 9; k++) wd(g + 0x8b0 + 8 * k, F->stock_vm[k]);
                for (int k = 0; k < 3; k++) wd(g + 0x8f8 + 8 * k, F->stock_vo[k]);
            }
            int rect = F->stock_shape == 0 && F->stock[0] > 0 && F->stock[1] > 0 && F->stock[2] > 0;
            int cyl = F->stock_shape == 1 && F->stock[0] > 0 && F->stock[1] > 0 && F->stock_arc_view > 0;
            if (rect || cyl)
                for (int l = 0; l < 12; l++) for (int k = 0; k < 6; k++) wd(g + 0x1380 + 0x30 * l + 8 * k, F->stock_lines[l][k]);
            if (cyl)   /* the end circles, a_3d (0x68 bytes) as stock_calc_geom fills them: first 0x30 bytes 0, centre (axis view
                          coordinates) +0x30, radius +0x48, start 0 +0x50, sweep 2 pi +0x58, view number (i16) +0x60 */
                for (int a = 0; a < 2; a++) {
                    uint8_t *c = g + 0x15c0 + 0x68 * a;
                    memset(c, 0, 0x68);
                    for (int k = 0; k < 3; k++) wd(c + 0x30 + 8 * k, F->stock_arc[a][k]);
                    wd(c + 0x48, F->stock_arc_r); wd(c + 0x58, 2 * M_PI); w16(c + 0x60, (uint16_t)F->stock_arc_view);
                }
            return;
        }
}

/* the part solids' description / level / colour edited here (Analyze's solid dialog, core_ui az_start_solid): patched in place -
   the name after the solid id in the SOLIDXMT trailer (0x40 bytes, 0x100 from solid version 0x1c: sld_save_solids / FUN_1800c6d20,
   formats/solid_history.md 1.2; sld_set_description keeps at most 0x100 bytes, the shorter field takes 0x3f + the terminator) and
   the SOLID_ID record's colour (+0x06) and level (+0x08) */
static void solid_patch(McwFile *m, const McamFile *F) {
    for (int k = 0; k < F->nsolids; k++) {
        const Solid *so = &F->solids[k]; if (!so->edited || so->xnew) continue;   /* (a transformed copy: written whole, below) */
        for (int i = 0; i + 1 < m->nseg; i++) {
            const McwSeg *x = &m->seg[i], *t = &m->seg[i + 1];
            if (x->kind != SEG_ENT || x->cls != 0x20000 || x->len < 4 + 0x16c || t->kind != SEG_SOLID_TAIL) continue;
            const uint8_t *e = m->d + x->off + 4;
            if (strncmp((const char *)e + 0x68, so->name, 0x100)) continue;
            size_t nl = e[0x49] > 0x1b ? 0x100 : 0x40, at = rd32(e + 0x168) + 4;
            if (at + nl > t->len) break;
            uint8_t *nm = m->d + t->off + at;
            memset(nm, 0, nl); memcpy(nm, so->desc, strnlen(so->desc, nl - 1));
            break;
        }
        for (int i = 0; i < m->nseg; i++) {
            const McwSeg *x = &m->seg[i];
            if (x->kind != SEG_ENT || x->cls != 0x10000 || x->len < 4 + 0xac) continue;
            uint8_t *e = m->d + x->off + 4;
            if ((int32_t)rd32(e + 0x34) != so->idn) continue;
            e[6] = (uint8_t)so->color; w32(e + 8, (uint32_t)so->level);
            break;
        }
    }
}

/* Machine Group Properties > Files / Tool Settings edited here (2026-10-23, formats/grpprops_tabs.md 2.3 / 3.1; core_ui
   cui_grpprops.c): CGroupPg0::OnOK (FUN_1801e0a40) writes the dialog's copy of the group back, WriteFileGroups writes the
   0x1ae0 struct, so the fields are patched in place in the active machine group's record (as stock_patch; the group whose
   +0 is F->grp_id, else the last machine group = COpMgrTree::LoadTree's active one): +4 name (0x105, _mbsnbcpy_s 0x104),
   +0x980 comment (2000, 1999), +0x1178 program #, +0x119c Feed Calculation, +0x11a0 feed, +0x11b0 spindle speed, +0x1188
   retract, +0x1180 plunge (FUN_1801eb2b0), +0x115c..+0x1168 the override switches, +0x11b8..+0x11c4 the toolpath
   configuration switches. A string is written only when it differs from the stored one (its bytes after the NUL stay);
   numbers are written as loaded unless changed, so the bytes are those of the file. The machine records are rewritten unchanged
   (mach_rewrite, MD-3); the control records (sequence numbers, arc feed, comment switches) are not written: SaveControlToDb and the
   page 2 layout are not ported, nor are the library paths' browse dialogs. */
static int seq_ok(double v) { return v == v && v > -2147483648.0 && v < 2147483648.0; }   /* (int) of a stored value: defined only in range (ours) */
static void grp_patch(McwFile *m, const McamFile *F) {
    for (int i = 0; i + 1 < m->nseg; i++)
        if (m->seg[i].kind == SEG_ENT && m->seg[i].cls == 0x200 && m->seg[i].sub == 0x0f && m->seg[i + 1].kind == SEG_OOB && m->seg[i + 1].len >= 4 + 0x1ae0) {
            uint8_t *t = m->d + m->seg[i + 1].off, *g = NULL, *last = NULL;
            const uint8_t *gr[256]; int ng = 0; mcam_grp_block(t, m->seg[i + 1].len, gr, 256, &ng);   /* + member entries (mcam_grp.h) */
            for (int k = 0; k < ng && k < 256; k++) {
                uint8_t *r = (uint8_t *)gr[k];
                if (F->grp_rec && (int32_t)rd32(r) == F->grp_id) g = r;
                if (rd32(r + 0x10c) == 0 && (!last || rd16(last + 0x134) != 1 || rd16(r + 0x134) == 1)) last = r;   /* mcam_load.c: the last top-level type-1 group */
            }
            if (!g) g = last;
            if (!g) return;
            if (strncmp((const char *)g + 4, F->grp_name, 0x104)) { memset(g + 4, 0, 0x105); memcpy(g + 4, F->grp_name, strnlen(F->grp_name, 0x104)); }
            if (strncmp((const char *)g + 0x980, F->grp_comment, 1999)) { memset(g + 0x980, 0, 2000); memcpy(g + 0x980, F->grp_comment, strnlen(F->grp_comment, 1999)); }
            w32(g + 0x1178, (uint32_t)F->grp_prog); w32(g + 0x119c, (uint32_t)F->grp_fs_mode);
            wd(g + 0x11a0, F->grp_feed); wd(g + 0x11b0, F->grp_rpm); wd(g + 0x1188, F->grp_retract); wd(g + 0x1180, F->grp_plunge);
            for (int k = 0; k < 4; k++) { w32(g + 0x115c + 4 * k, (uint32_t)F->grp_ovr[k]); w32(g + 0x11b8 + 4 * k, (uint32_t)F->grp_tcfg[k]); }
            /* MD-3 (user decision 2026-12-03): the OK then rewrites the group's machine in place - SaveParamsToDb, SaveGroupsToDb(1),
               SaveComponentsToDb(base, 1) (machine_def.md 7): +0x30 stamped, the components' machine id set. The control
               (SaveControlToDb -> WriteControlToDB) is NOT PORTED: its records are kept */
            if (F->grp_rewrite && mach_rewrite && (int32_t)rd32(g + 0x1170) > 0) mach_rewrite(m->d, m->n, (int32_t)rd32(g + 0x1170));   /* (the sheet's OK only: 7.6) */
            return;
        }
}

/* Stock Transfer's flags (CLMiscOpsTp::TransferBoundaries 0x1800d07b0 case 0xd6): the group GID's record +0x16dd (FLAGS bit 0, the left
   spindle's part transferred) / +0x16dc (bit 1, the right's) := 1 - the in-memory op_group Mastercam's save writes back (WriteFileGroups) */
static void grp_flag_patch(McwFile *m, int32_t gid, int flags) {
    int i = grp_seg(m);
    if (i < 0 || m->seg[i + 1].len < 4 + 0x1ae0) return;
    const uint8_t *gr[256]; int ng = 0; mcam_grp_block(m->d + m->seg[i + 1].off, m->seg[i + 1].len, gr, 256, &ng);
    for (int k = 0; k < ng && k < 256; k++) {
        uint8_t *r = (uint8_t *)gr[k];
        if ((int32_t)rd32(r) != gid) continue;
        if (flags & 1) r[0x16dd] = 1;
        if (flags & 2) r[0x16dc] = 1;
        return;
    }
}

/* the operation's own fields in its record E (ent bytes; RECLEN = the record's length with its u32): the heights, the XY stock,
   the type pages' fields and last its record patches - what the save writes for OP besides the part-level fields (ids, tree
   sequence, chains, group, tool slot / block). Shared by mcam_save_part and the defaults-file writer (mcam_op_dialog_record,
   Q19). KEEP_SEQ = an edited Mastercam op on its own record; NTABREC / KEEP_TABS its copied tab records (contour). */
/* a tab centre -> the chain entity it lies on (the nearest over the op's chains) and t from that entity's own start (TP kind 30) */
static int tab_assign(const McamFile *F, const CamOp *op, double qx, double qy, int *chain, int *entj, double *t) {
    double bd = 1e300; *chain = -1; *entj = -1; *t = 0;
    for (int c2 = 0; c2 < op->nchains; c2++) {
        const Chain *cc = &op->chains[c2]; if (cc->solid_idn > 0 || !cc->closed) continue;
        for (int j = 0; j < cc->n; j++) {
            const Ent *en = &F->ents[cc->ent[j]]; double u, d;
            if (en->type == E_LINE) { double ex = en->b.x - en->a.x, ey = en->b.y - en->a.y, L2 = ex * ex + ey * ey;
                u = L2 > 0 ? ((qx - en->a.x) * ex + (qy - en->a.y) * ey) / L2 : 0; u = u < 0 ? 0 : u > 1 ? 1 : u;
                d = hypot(en->a.x + ex * u - qx, en->a.y + ey * u - qy); }
            else if (en->type == E_ARC && fabs(en->sw) > 1e-12) { double a = atan2(qy - en->c.y, qx - en->c.x) - en->a0, tw = 2 * M_PI;
                a = fmod(a, tw); if (en->sw > 0 && a < 0) a += tw; if (en->sw < 0 && a > 0) a -= tw;
                u = a / en->sw; if (u > 1) u = (fabs(a) - fabs(en->sw)) < (tw - fabs(a)) ? 1 : 0;
                double aa = en->a0 + en->sw * u; d = hypot(en->c.x + en->r * cos(aa) - qx, en->c.y + en->r * sin(aa) - qy); }
            else continue;
            if (d < bd) { bd = d; *chain = c2; *entj = j; *t = u; }
        }
    }
    return *chain >= 0;
}
static int new_tab_recs(const McamFile *F, const CamOp *op, const CamParams *p, int ntabrec) {   /* how many TP kind 30 records are written */
    if (ntabrec || p->type != CAM_CONTOUR || p->tabs <= 0) return 0;
    int n = 0; for (int t = 0; t < p->ntab_xy; t++) { int c, j; double u; if (tab_assign(F, op, p->tab_xy[2 * t], p->tab_xy[2 * t + 1], &c, &j, &u)) n++; }
    return n;
}
static void op_fields_to_record(const McamFile *F, const CamOp *op, uint8_t *e, size_t reclen, int keep_seq, int ntabrec, int keep_tabs) {
    const CamParams *p = &op->p; int style, opcode = mcam_opcode_for(p, &style);
    heights_to_record(F, op, e);
    if (p->type != CAM_DRILL && p->type != CAM_THREAD) wd(e + 0x2e0, p->stock_xy);
    if (p->type == CAM_CONTOUR || p->type == CAM_POCKET || p->type == CAM_SLOT) {
        double depth = p->top_z - p->final_z;                       /* depth cuts / multi passes / lead in-out */
        {   double rg;                                              /* 2D chamfer: its depth cuts span local_11c8 (cam2d.c gen_contour, calc_depth_cuts
                                                                       from FUN_18005b340 l.1519-1537) - the reader put the top at the final Z */
            if (p->type == CAM_CONTOUR && p->contour_type == 1 && chamfer_cut_range(p, &rg)) depth = rg; }
        int ncuts = p->stepdown > 1e-6 ? (int)ceil(depth / p->stepdown - 1e-9) : 1;
        double st0 = rdd(e + 0x870);                                /* the stored depth cuts give the same levels: kept */
        int ncuts0 = e[0x868] && st0 > 1e-6 ? (int)ceil(depth / st0 - 1e-9) : 1, keepdc = ncuts0 == ncuts && (ncuts == 1 || fabs(st0 - p->stepdown) < 1e-9);
        /* depth cuts on +0x868, P10065 max rough step +0x870; P10066 "Number of finish cuts" +0x878 / P10067 +0x880:
           contour and pocket levels here (cam2d.c zlevels) are mccore calc_depth_cuts with no finish cuts -> 0; the
           slot engine's (cam2d_ops.c mc_depths) are the op's own */
        if (!keepdc) { e[0x868] = ncuts > 1; if (p->stepdown > 1e-6) wd(e + 0x870, p->stepdown); }   /* Depth Cuts off: the record's step kept (it was
                                                                      overwritten with the depth: the dialog showed that when they were switched on again) */
        else if (p->stepdown > 1e-6) wd(e + 0x870, p->stepdown);   /* one level either way, but the step is the op's: with Depth Cuts on (the 0x868 patch)
                                                                      the part kept the default op's step and a regeneration there cut more levels */
        if (p->type == CAM_SLOT) { w16(e + 0x878, (uint16_t)(p->mc_depth_nf > 0 ? p->mc_depth_nf : 0)); wd(e + 0x880, p->mc_depth_fs); }
        else if (e[0x868]) {   /* contour / pocket: the finish cuts the engines take (cam2d.c gen_contour / the pocket engines'
                                  hst_depths; batch 3): the record's own, kept - 0 in every stored and default op */
            int nf = p->mc_depth_nf > 0 ? p->mc_depth_nf : 0;
            if ((int16_t)rd16(e + 0x878) != nf) w16(e + 0x878, (uint16_t)nf);
            if (nf && fabs(rdd(e + 0x880) - p->mc_depth_fs) > 1e-9) wd(e + 0x880, p->mc_depth_fs);
        }
        if (p->type == CAM_CONTOUR) {
            /* multi passes (+0x8a8): per depth P15560 "Number of roughing cuts" (+0x8aa) passes, P10066-style finish
               count +0x8b8 at the last depth (mcmill contour, decomp/mcmill_ctour.c l.1506-1580: op +0x842 / +0x850);
               cam2d.c gen_contour cuts one rough pass per depth and finish_n at the final depth -> 1 */
            int mprec = p->ct_mp_rec && p->mc_mp_on;               /* batch 5: the dialog's Multi Passes group (rough count / spacing from the record) */
            e[0x8a8] = p->finish_n > 0 || mprec;                    /* off: the stored counts / spacings kept */
            if (p->finish_n > 0) { w16(e + 0x8aa, (uint16_t)(mprec ? p->mc_mp_nr : 1)); w16(e + 0x8b8, (uint16_t)p->finish_n); wd(e + 0x8c0, p->finish_step); }
            /* P15559 entry arc sweep +0x960: lead_sw 0 = a quarter in the engine (cam2d.h) */
            e[0x8f0] = p->lead_on && (p->lead_r > 0 || p->lead_len > 0 || p->lead_xr > 0 || p->lead_xlen > 0);   /* off: the stored lead values kept */
            if (e[0x8f0]) {   /* the entry and the exit side, each from its own values (HSTLeadIOPageBase store FUN_1801735c0:
                                 entry 0x900 / 0x910 / 0x918 / % 0x930 / 0x938, exit 0x948 / 0x958 / 0x960 / % 0x978 / 0x980;
                                 cam_fileop.c LEADS), each only when it differs; the dialog's other lead fields go as record
                                 patches (cui_opdlg.c) */
                double L[2][3] = { { p->lead_len, p->lead_r, (p->lead_sw_rec & 1) || p->lead_sw > 0 ? p->lead_sw : M_PI / 2 },
                                   { p->lead_xlen, p->lead_xr, (p->lead_sw_rec & 2) || p->lead_xsw > 0 ? p->lead_xsw : M_PI / 2 } };
                /* a sweep from the record / a patch as is (0 = no arc, cam2d.h lead_sw_rec), else 0 = a quarter (ours) */
                static const int LO[2][5] = { { 0x900, 0x910, 0x918, 0x930, 0x938 }, { 0x948, 0x958, 0x960, 0x978, 0x980 } };
                for (int sd = 0; sd < 2; sd++) {
                    if (fabs(rdd(e + LO[sd][0]) - L[sd][0]) > 1e-9) wd(e + LO[sd][0], L[sd][0]);
                    if (fabs(rdd(e + LO[sd][1]) - L[sd][1]) > 1e-9) wd(e + LO[sd][1], L[sd][1]);
                    if (fabs(rdd(e + LO[sd][2]) - L[sd][2]) > 1e-9) wd(e + LO[sd][2], L[sd][2]);
                    if (p->tool_dia > 0) {                          /* % of D (bnci_ctour recalculates the lengths from them) */
                        if (fabs(rdd(e + LO[sd][3]) * 0.01 * p->tool_dia - L[sd][0]) > 1e-9) wd(e + LO[sd][3], 100 * L[sd][0] / p->tool_dia);
                        if (fabs(rdd(e + LO[sd][4]) * 0.01 * p->tool_dia - L[sd][1]) > 1e-9) wd(e + LO[sd][4], 100 * L[sd][1] / p->tool_dia);
                    }
                }
            }
            if (p->side_rel) {                                     /* side relative to each chain's direction (as read) */
                int c0 = (int16_t)rd16(e + 0x5d0);
                w16(e + 0x5d0, (uint16_t)(p->side == SIDE_ON ? 4 : (keep_seq && c0 != 4 ? c0 : p->ct_comp)));   /* ct_comp: batch 5 */
                if (p->side != SIDE_ON) e[0x5d2] = p->side == 2;   /* 0 left, 1 right; comp off: kept */
            } else { w16(e + 0x5d0, (uint16_t)(p->side == SIDE_ON ? 4 : p->ct_comp)); e[0x5d2] = 0; }   /* computer (or ct_comp), left */
            /* roll cutter around corners: 0 none, 1 sharp, 2 all - u8 0x5d3 (page 2938 control 1335, UpdateLocalOp
               FUN_180157e30; formats/opdlg_fields_notes.md F1 conflict 1); 0x5d4 "Optimize cutter comp in control" (2144)
               and 0x5d5 are not touched */
            e[0x5d3] = (uint8_t)p->roll;
            w16(e + 0x1308, (uint16_t)(p->contour_type == 1 ? 2 : p->contour_type == 0 && p->ct_rtype > 0 && p->ct_rtype != 2 ? p->ct_rtype : 0));   /* contour type: 0 2D, 2 2D chamfer; a stored 3D / Ramp / ... kept (ct_rtype) */ wd(e + 0x1288, p->chamfer_w); wd(e + 0x1290, p->chamfer_tip); wd(e + 0x1298, p->chamfer_dep);
            /* tabs P16002 on, P16003 "Automatically calculate tab positions" (+0x1381): auto unless the op's own tab
               records (TP kind 30) are copied, P16004 count, P16005 width, P16006 thickness */
            if (p->tabs > 0) { e[0x1380] = 1; if (!ntabrec) { e[0x1381] = (uint8_t)(p->tab_rec ? p->tab_auto != 0 : 1); w16(e + 0x1382, (uint16_t)p->tabs); } wd(e + 0x1388, p->tab_w); wd(e + 0x1390, p->tab_h); }
            else if (!keep_tabs) e[0x1380] = 0;                     /* off; the stored count / sizes kept */
        }
    }
    if (p->type == CAM_FACE || p->type == CAM_CIRCLE) {                 /* the dialog's Max rough step (1228 sets stepdown only): until 2026-12-17 the part kept
                                                                          the defaults op's, 0 = one cut to the full depth once regenerated there */
        e[0x868] = p->mc_depth_on || p->stepdown > 1e-6; if (p->stepdown > 1e-6) wd(e + 0x870, p->stepdown);
    }
    if (p->type == CAM_POCKET) {
        wd(e + 0x1240, p->tool_dia * p->stepover_pct / 100); wd(e + 0x1248, p->stepover_pct);
        e[0x1239] = p->finish_n > 0; if (p->finish_n > 0) { w16(e + 0x125a, (uint16_t)p->finish_n); wd(e + 0x1260, p->finish_step); }
        /* regen-consistency 2026-11-19: zigzag (pocket_style 1) is cutting method S16 0x123c = 0 - the engines take method 0 for it
           (cam2d_pock.c / cam2d_pock_zz.c: pks(0x123c), pocket_style 1 -> 0) and params_from_record reads style 1 back from 0 */
        if (p->pocket_style == 1 && (int16_t)rd16(e + 0x123c) != 0) w16(e + 0x123c, 0);
    }
    if (p->type == CAM_HELIX && fabs(rdd(e + 0x1250) - p->helix_pitch) > 1e-12)
        wd(e + 0x1250, p->helix_pitch);   /* regen-consistency 2026-11-19: Helix Bore rough pitch 0x1250 (dialog 2823; params_from_record helix_pitch) */
    if (p->type == CAM_THREAD) {
        /* regen-consistency 2026-11-19: the Thread Mill fields the engine cuts with and cam_fileop.c params_from_record reads back -
           pitch 0x1258 (op +0x11f0: the thread mill engine's pitch, FUN_1802350f0 / FUN_180235a80 / FUN_180236170, decomp/mcmill_all.c l.385268 / l.385626 / l.385807; a new op takes
           the tool's pitch, cam_fileop.c cam_defaults_from_file - unsaved, the saved op regenerated with the default op's), ID / OD
           S16 0x1290 (0 ID, 1 OD), hand u8 0x12a0 (0 right), direction u8 0x12a2 (1 bottom up); each only when it differs */
        if (fabs(rdd(e + 0x1258) - p->thread_pitch) > 1e-12) wd(e + 0x1258, p->thread_pitch);
        if (((int16_t)rd16(e + 0x1290) == 0) != (p->thread_internal != 0)) w16(e + 0x1290, (uint16_t)(p->thread_internal ? 0 : 1));
        if ((e[0x12a0] == 0) != (p->thread_rh != 0)) e[0x12a0] = p->thread_rh ? 0 : 1;
        if ((e[0x12a2] == 1) != (p->thread_up != 0)) e[0x12a2] = p->thread_up ? 1 : 0;
    }
    if (p->type == CAM_DRILL) {
        /* P10100 cycle, P10108 first peck +0x1230, P10115 tip comp +0x1268; P10109 subsequent peck +0x1238 / P10110
           peck clearance +0x1240 / chip break 0x1248: the copied op's kept, or a new op's tool values (init_op_tool_info with the
           group's "Use tool's step, peck, coolant": record patches, cam2d.c cam_init_op_tool_drill) */
        w16(e + 0x1228, (uint16_t)p->drill_cycle); if (p->drill_cycle == 1 || p->drill_cycle == 2) wd(e + 0x1230, p->peck);   /* cam_fileop: pecks for cycles 1 / 2 */
        e[0x1268] = (uint8_t)(p->tip_comp ? 1 : 0);                /* u8 (HSTDrillTipCompPage::MapToOpEnt 0x180165720) */
        w16(e + 0x126a, (uint16_t)p->drill_sort);                  /* the sort method, op +0x1202 (tp_pt_mgr l.82611 on OK) */
    }
    if (opcode == 134) {                                            /* 2D High Speed: style, stepover %, region */
        /* ISCAR HEM (formats/iscar_hem.md 3.2 / 5): with [0] && [1] the stepover the engine cuts with (p->stepover_pct, cam2d.c cam_generate) is
           prm +0x30 = record 0x1730, written below; 0x1580 is then the hidden Stepover % edit's own (the dialog's patch, or the record's) */
        HemPrm hm; int hemon = cam_hem_get(p, &hm) && hm.avail && hm.on;
        w16(e + 0x1228, (uint16_t)style); if (!hemon) wd(e + 0x1580, p->stepover_pct);
        /* depth cuts as the engine read them (cam2d.c hst_depths: on = +0x868 or a max step +0x870, finish count
           +0x878, finish step +0x880) */
        e[0x868] = p->mc_depth_on || p->stepdown > 1e-6; if (p->stepdown > 1e-6) wd(e + 0x870, p->stepdown);
        w16(e + 0x878, (uint16_t)(p->mc_depth_nf > 0 ? p->mc_depth_nf : 0)); wd(e + 0x880, p->mc_depth_fs);
        if (style == 0) e[0x1567] = (uint8_t)(p->dyn_outside ? 1 : 0);   /* +0x1567: 1 = from outside (formats/dynamic.md) */
    }
    for (int k = 0; k < p->nrpatch; k++)                           /* Edit Common Parameters: its record bytes last */
        if (p->rpatch[k].off + p->rpatch[k].n + 4 <= reclen) memcpy(e + p->rpatch[k].off, p->rpatch[k].v, p->rpatch[k].n);
    if (opcode == 134) {
        /* regen-consistency 2026-11-19: the fields cam2d_dyn.c gen_dynamic_mcce cuts with from CamParams and cam_fileop.c
           params_from_record reads back (LoadDynPockParm, decomp/mcmill_hst2d_dyn.c): stepover % 0x1730 when 0x1700 and 0x1701 are
           set (the reader's choice, l.1612-1624; 0x1580 above otherwise), min toolpath radius % 0x1658, micro lift 0x16d0, plunge
           angle 0x1678, back feed 0x1248, gap size 0x1600 (or % of D 0x1608 when 0x15cd); each only when it reads back otherwise; after the patches (the dialog's 0x15cd / 0x1700 / 0x1701 decide the field) */
#define WDIF(off, v) do { if (fabs(rdd(e + (off)) - (v)) > 1e-9) wd(e + (off), (v)); } while (0)
        if (e[0x1700] && e[0x1701]) WDIF(0x1730, p->stepover_pct);
        WDIF(0x1658, p->min_rad_pct); WDIF(0x16d0, p->micro_lift); WDIF(0x1678, p->ramp_deg);
        if (!(rdd(e + 0x1248) > 1e-5 ? fabs(rdd(e + 0x1248) - p->back_feed) <= 1e-9 : fabs(p->feed - p->back_feed) <= 1e-9)) wd(e + 0x1248, p->back_feed);
        if (e[0x15cd]) { if (p->tool_dia > 0) WDIF(0x1608, p->link_retract * 100 / p->tool_dia); } else WDIF(0x1600, p->link_retract);
#undef WDIF
    }
}

/* the groups a new op is saved in when nothing else names them (save_impl's my_group / my_mgroup): from an existing op in the base, else the
   base's machine group / first toolpath group record */
static void base_groups(const McwFile *mm, const McamFile *F, int32_t *gp, int32_t *mgp) {
    const McwFile m = *mm; int32_t my_group = -1, my_mgroup = -1;
    for (int i = 0; i < m.nseg && my_group < 0; i++) if (m.seg[i].cls == 0x4000 && m.seg[i].sub == 1 && m.seg[i].len >= 4 + 0x5c0) {
        const uint8_t *e = m.d + m.seg[i].off + 4; uint32_t o8 = m.major == 0x14 ? 8 : 0;   /* a 2018 record: fields from +0xf0 on 8 later (mcam_op_rec) */
        my_group = (int32_t)rd32(e + 0x2f4 + o8); my_mgroup = (int32_t)rd32(e + 0x5bc + o8);
        if (mgdel_has(F, my_group) || mgdel_has(F, my_mgroup)) my_group = my_mgroup = -1; }   /* (a deleted op of a group deleted here) */
    /* no op: the base's first toolpath group (op_group +0x10c parent != 0) and its machine group (formats/mcam_write.md 2:
       an op in a machine group itself is moved to a new toolpath group by CheckOpsGroupAssignment) */
    for (int i = 0; i + 1 < m.nseg && my_group < 0; i++)
        if (m.seg[i].kind == SEG_ENT && m.seg[i].cls == 0x200 && m.seg[i].sub == 0x0f && m.seg[i + 1].kind == SEG_OOB) {
            const uint8_t *gr[256]; int cnt = 0; mcam_grp_block(m.d + m.seg[i + 1].off, m.seg[i + 1].len, gr, 256, &cnt);   /* + member entries (mcam_grp.h) */
            if (cnt > 256) cnt = 256;
            for (int k = 0; k < cnt && my_group < 0; k++) {
                const uint8_t *r = gr[k]; int32_t par = (int32_t)rd32(r + 0x10c);
                if (par != 0) { my_group = (int32_t)rd32(r); my_mgroup = par; }
            }
            /* a nested toolpath group's root: follow the parents */
            for (int hop = 0; my_group >= 0 && hop < 16; hop++) {
                int up = -1;
                for (int k = 0; k < cnt; k++) {
                    const uint8_t *r = gr[k]; if ((int32_t)rd32(r) == my_mgroup) up = (int32_t)rd32(r + 0x10c);
                }
                if (up <= 0) break; my_mgroup = up;
            }
        }
    *gp = my_group; *mgp = my_mgroup;
}
/* nci_write (Q23): the OP_ID record (and a new TL_ID record) each op would be saved with, captured instead of written */
typedef struct { uint8_t **rec; uint32_t *recn; uint8_t **tl; uint32_t *tln; uint8_t **tp; uint32_t *tpn; } SaveCapture;
static int save_impl(const char *src, const char *dst, McamFile *F, CamOp **ops, int nops, char *msg, size_t msgn, SaveCapture *cap);
/* an op's groups (record +0x2f4 toolpath group, +0x5bc machine group): an op made while a machine group made here was the active one
   (CamParams.mg_tp) is in that group's toolpath group; any other the part's default (G / MG, as before) */
static void op_groups(uint8_t *e, const McamFile *F, const CamParams *p, int32_t g, int32_t mg) {
    if (p->nci_name[0]) { memset(e + 0x1d8, 0, 0x104); memcpy(e + 0x1d8, p->nci_name, strnlen(p->nci_name, 0x103)); }   /* op +0x170 (a group dragged into another machine group) */
    int32_t par = p->mg_tp > 0 ? mcam_mgroup_parent(F, p->mg_tp) : -1;
    if (par > 0) { w32(e + 0x2f4, (uint32_t)p->mg_tp); w32(e + 0x5bc, (uint32_t)par); return; }
    /* a stored op edited here keeps the groups its record holds (a part with several groups: before, it was moved into the part's
       default group; no edit path that changes an op's group is decoded - user decision MG2-5) */
    if (p->file_op_id > 0) for (int k = 0; k < F->nopgrp; k++) if (F->opgrp[k].id == p->file_op_id && F->opgrp[k].tp > 0) {
        w32(e + 0x2f4, (uint32_t)F->opgrp[k].tp); w32(e + 0x5bc, (uint32_t)F->opgrp[k].mg); return; }
    if (g >= 0) { w32(e + 0x2f4, (uint32_t)g); w32(e + 0x5bc, (uint32_t)mg); }
}
int mcam_save_part(const char *src, const char *dst, McamFile *F, CamOp **ops, int nops, char *msg, size_t msgn) {
    return save_impl(src, dst, F, ops, nops, msg, msgn, NULL);
}
void mcam_op_vals_copy(uint8_t *d, const uint8_t *s) {
    static const int R[][2] = { { 0x370, 8 }, { 0x378, 24 }, { 0x390, 4 }, { 0x398, 2 }, { 0xb50, 1 }, { 0xb52, 40 } };
    for (int k = 0; k < 6; k++) memcpy(d + R[k][0], s + R[k][0], (size_t)R[k][1]);
}
int mcam_op_records(const char *src, McamFile *F, CamOp **ops, int nops, uint8_t **rec, uint32_t *recn, uint8_t **tl, uint32_t *tln, char *msg, size_t msgn) {
    return mcam_op_records_tp(src, F, ops, nops, rec, recn, tl, tln, NULL, NULL, msg, msgn);
}
int mcam_op_records_tp(const char *src, McamFile *F, CamOp **ops, int nops, uint8_t **rec, uint32_t *recn, uint8_t **tl, uint32_t *tln,
                       uint8_t **tp, uint32_t *tpn, char *msg, size_t msgn) {
    for (int k = 0; k < nops; k++) { rec[k] = tl[k] = NULL; recn[k] = tln[k] = 0; if (tp) { tp[k] = NULL; tpn[k] = 0; } }
    /* the save gives new entities ids (en->idn / eptr / ctime): kept as they were */
    struct { int32_t idn; int64_t eptr; int32_t ctime; } *keep = malloc(sizeof *keep * (size_t)(F->nents + 1));
    for (int i = 0; i < F->nents; i++) { keep[i].idn = F->ents[i].idn; keep[i].eptr = F->ents[i].eptr; keep[i].ctime = F->ents[i].ctime; }
    SaveCapture cap = { rec, recn, tl, tln, tp, tpn };
    int ok = save_impl(src, "", F, ops, nops, msg, msgn, &cap);
    for (int i = 0; i < F->nents; i++) { F->ents[i].idn = keep[i].idn; F->ents[i].eptr = keep[i].eptr; F->ents[i].ctime = keep[i].ctime; }
    free(keep);
    return ok;
}
/* McamFile.tpord: the point records of an op sorted in the Drill Point Manager. FUN_18006cdc0 / FUN_180071a70 (decomp/mcmill_all.c): the sorted records
   are written over the op's point and control records in database order, each with the eptr (+0x20) of its new place, everything else its own;
   a slot past the points keeps its record (DPM-17: perm[s] = s there, a point's record may stand twice) */
static void tp_order_apply(McwFile *m, const McamFile *F) {
    for (int k = 0; k < F->ntpord; k++) {
        const struct McTpOrd *o = &F->tpord[k]; int *at = xmalloc(sizeof(int) * (size_t)(o->n + 1)), c = 0, bad = 0;
        for (int i = 0; i < m->nseg; i++) { const McwSeg *s = &m->seg[i];
            if (s->kind != SEG_ENT || s->cls != 0x4000 || s->sub != 2 || s->len < 4 + 0x100 || (int32_t)rd32(m->d + s->off + 4 + 0x68) != o->op) continue;
            { int k_ = (int16_t)rd16(m->d + s->off + 4 + 0x90); if (!tp_kind_point(k_) && !tp_kind_ctl(k_)) continue; }
            if (c < o->n) at[c] = i;
            c++; }
        for (int j = 1; c == o->n && j < c; j++) if (m->seg[at[j]].len != m->seg[at[0]].len) bad = 1;
        if (c == o->n && !bad) {
            size_t L = m->seg[at[0]].len; uint8_t *b = xmalloc(L * (size_t)c); int32_t *id = xmalloc(sizeof *id * (size_t)c);
            for (int j = 0; j < c; j++) { memcpy(b + L * (size_t)j, m->d + m->seg[at[j]].off, L); id[j] = m->seg[at[j]].id; }
            for (int j = 0; j < c; j++) { uint8_t *d = m->d + m->seg[at[j]].off; memcpy(d, b + L * (size_t)o->perm[j], L); memcpy(d + 4 + 0x20, b + L * (size_t)j + 4 + 0x20, 8); m->seg[at[j]].id = id[o->perm[j]]; }
            free(b); free(id);
        }
        free(at);
    }
}
/* the point records B (u32 size + record each, in the point list's order) of an op sorted without a regeneration, put back in the toolpath's order
   for its NCI writer (the op keeps its NCI) */
static void tp_nci_order(const CamOp *op, uint8_t *b, uint32_t n) {
    int nh = op->nholes, any = 0; for (int h = 0; h < nh; h++) any |= op->holes[h].ord;
    const uint32_t L = 4 + 0x388;
    if (!any || n != L * (uint32_t)(nh + op->nopref)) return;
    int *sl = xmalloc(sizeof(int) * (size_t)(nh + op->nopref + 1)), ns = 0;   /* the point records' slots (a kind 0x17 record keeps its own: CamOp.opref_*) */
    for (int j = 0; j < nh + op->nopref; j++) if ((int16_t)rd16(b + L * (size_t)j + 4 + 0x90) != 0x17) sl[ns++] = j;
    if (ns != nh) { free(sl); return; }
    int *at = xmalloc(sizeof(int) * (size_t)nh); cam_holes_place(op, at);
    uint8_t *c = xmalloc(n); memcpy(c, b, n); for (int j = 0; j < nh; j++) memcpy(b + L * (size_t)sl[at[j]], c + L * (size_t)sl[j], L);
    free(c); free(at); free(sl);
}
/* CamOp.opref_*: the kind 0x17 TP records ("points from operation", tp_get_just_opid @mccore 180037690) of a stored op, kept through the save.
   opref_keep notes a record's place in TPB (its +0x98 op id is renumbered after the op loop); opref_copy writes the op's J-th such record of
   the base part (file order) as the point records are copied: new eptr / idn, this op's id and eptr */
static void opref_keep(size_t **v, int *n, size_t at) { *v = xrealloc(*v, sizeof **v * (size_t)(*n + 1)); (*v)[(*n)++] = at; }
static void opref_copy(McamFile *F, const McwFile *m, int32_t fid, int j, Buf *tpb, size_t **v, int *nv, int32_t op_id, int64_t op_eptr,
                       int64_t *next_eptr, int32_t *next_idn) {
    for (int i = 0, c = 0; i < m->nseg; i++) {
        const McwSeg *g = &m->seg[i];
        if (g->kind != SEG_ENT || g->cls != 0x4000 || g->sub != 2 || g->len < 4 + 0x100 || (int32_t)rd32(m->d + g->off + 4 + 0x68) != fid
            || (int16_t)rd16(m->d + g->off + 4 + 0x90) != 0x17 || c++ != j) continue;
        uint32_t trn; uint8_t *tr = tp_copy(m, i, &trn); uint8_t *t = tr + 4;
        if (tp_repoint(F, t, 0, next_eptr, next_idn) < 0) { free(tr); return; }
        w64(t + 0x20, (uint64_t)*next_eptr); *next_eptr += 0x400; w32(t + 0x34, (uint32_t)(*next_idn)++);
        w32(t + 0x68, (uint32_t)op_id); w64(t + 0x88, (uint64_t)op_eptr);
        opref_keep(v, nv, tpb->n); put(tpb, tr, trn); free(tr); return;
    }
}
/* the op list's order and groups after a drop in the Toolpaths manager (core_ui cui_opdrag.c). COpMgrDrop::DropIt ends with list_op_nslot(1)
   (mccore 1801bf340; decomp/opman_tree_all.c l.6479-6530): every op's +0x7e (record +0xe6, the key the list is sorted by on open) = its place
   1..n; MoveOperation / DropOnGroup write op +0x28c (record +0x2f4) and the machine group (record +0x5bc). OUT = the part as it is written;
   OPID0[k] .. OPID0[k + 1] - 1 the ids op OPS[k] was written with. Nothing changes when the records already sort in the list's order. A record
   with no list entry here (none known) follows the record before it */
typedef struct { uint8_t *e; int32_t id, seq; long key; } OrdRec;
static int ord_nat(const void *a, const void *b) { const OrdRec *x = a, *y = b; return x->seq != y->seq ? (x->seq < y->seq ? -1 : 1) : (x->id > y->id) - (x->id < y->id); }   /* mcam_load.c cmp_seq */
static int ord_key(const void *a, const void *b) { const OrdRec *x = a, *y = b; return x->key != y->key ? (x->key < y->key ? -1 : 1) : ord_nat(a, b); }
static uint8_t *op_order_patch(uint8_t *out, size_t outn, const McamFile *F, CamOp **ops, int nops, const int32_t *opid0) {
    int moved = 0; for (int k = 0; k < F->nopgrp; k++) moved |= F->opgrp[k].moved;
    if (!F->op_order && !moved) return out;
    uint8_t *cp = xmalloc(outn ? outn : 1); memcpy(cp, out, outn);
    McwFile q; char err[200];
    if (!mcw_open_mem(&q, cp, outn, err, sizeof err) || q.n != outn) { mcw_close(&q); return out; }
    uint32_t o8 = q.major == 0x14 ? 8 : 0;
    int n = 0; for (int i = 0; i < q.nseg; i++) if (q.seg[i].kind == SEG_ENT && q.seg[i].cls == 0x4000 && q.seg[i].sub == 1 && q.seg[i].len >= 4 + 0x5c0 + o8) n++;
    OrdRec *r = xcalloc((size_t)n + 1, sizeof *r); n = 0;
    for (int i = 0; i < q.nseg; i++) if (q.seg[i].kind == SEG_ENT && q.seg[i].cls == 0x4000 && q.seg[i].sub == 1 && q.seg[i].len >= 4 + 0x5c0 + o8) {
        OrdRec *x = &r[n++]; x->e = out + q.seg[i].off + 4; x->id = (int32_t)rd32(x->e + 0x68); x->seq = rd16(x->e + 0xe6); x->key = -1;
        int at = -1;
        for (int j = 0; j < F->nops && at < 0; j++) if (F->ops[j].raw && F->ops[j].id == x->id) at = j;   /* a stored op, an op made here that has its id already (Transform, FBM parent) */
        for (int k = 0; k < nops && at < 0; k++) if (x->id >= opid0[k] && x->id < opid0[k + 1]) {
            if (ops[k]->p.file_op_id > 0) for (int j = 0; j < F->nops && at < 0; j++) if (F->ops[j].raw && !F->ops[j].made && F->ops[j].id == ops[k]->p.file_op_id) at = j;   /* a stored op's pending edit */
            if (at < 0) at = ops[k]->op_index;
        }
        if (at >= 0) x->key = (long)at * 4096;
        for (int k = 0; k < F->nopgrp; k++) if (F->opgrp[k].moved && F->opgrp[k].id == x->id) {
            w32(x->e + 0x2f4 + o8, (uint32_t)F->opgrp[k].tp); w32(x->e + 0x5bc + o8, (uint32_t)F->opgrp[k].mg); }
    }
    qsort(r, (size_t)n, sizeof *r, ord_nat);
    long prev = -1; int diff = 0;
    for (int i = 0; i < n; i++) { if (r[i].key < 0) r[i].key = i ? r[i - 1].key + 1 : 0; if (r[i].key < prev) diff = 1; prev = r[i].key; }
    if (F->op_order && diff) { qsort(r, (size_t)n, sizeof *r, ord_key); for (int i = 0; i < n; i++) w16(r[i].e + 0xe6, (uint16_t)(i + 1)); }
    free(r); mcw_close(&q);
    return out;
}
static int save_impl(const char *src, const char *dst, McamFile *F, CamOp **ops, int nops, char *msg, size_t msgn, SaveCapture *cap) {
    for (int k = 0; k < nops; k++) if (ops[k] && ops[k]->fbm) ops[k]->fbm->state = 0;   /* FBM Drill parents: written afresh by every save (the app saves the same ops again) */
    McwFile m; char err[300];
    msg[0] = 0;
    if (!cap && src && (!strcmp(src, dst) || same_file(src, dst))) { snprintf(msg, msgn, "refusing to write over the source part"); return 0; }
    int fresh = !src || !src[0];
    char basenote[400] = "";
    if (fresh) { if (!new_base(&m, mcam_is_metric(F), F->new_mgroup, msg, msgn, basenote, sizeof basenote)) return 0; }
    else if (!mcw_open(&m, src, err, sizeof err)) { snprintf(msg, msgn, "%s", err); return 0; }
    if (m.from_newer) { snprintf(msg, msgn, "a part from Mastercam 2019 or newer opens here read-only: its records are not written back (Save As a project, .mcamui, keeps your changes)"); mcw_close(&m); return 0; }
    if ((fresh || !strcmp(src, F->path)) && (!mga_apply(&m, F, msg, msgn) || !xmach_apply(&m, F, msg, msgn))) { mcw_close(&m); return 0; }   /* the machine groups made here (machine_group.md 6); the drops into another one */
    if (!fresh && !strcmp(src, F->path)) tp_order_apply(&m, F);
    /* positions and ids */
    int last_op = -1, nci_id = -1, hdr = -1, maxseq = 0, first_geo_slot = -1, first_assoc = -1;
    int64_t max_eptr = 0;
    for (int i = 0; i < m.nseg; i++) {
        McwSeg *s = &m.seg[i]; const uint8_t *e = m.d + s->off + 4;
        if (s->kind != SEG_ENT) continue;
        if (s->len >= 4 + 0x28) { int64_t ep = rd64(e + 0x20); if (ep > max_eptr) max_eptr = ep; }
        if (s->cls == 0x200 && s->sub == 0x0d && s->len >= 4 + 0x80) hdr = i;   /* written up to +0x7f */
        if (s->cls == 0x4000 && first_assoc < 0) first_assoc = i;
        if ((s->cls == 0x20000 || s->cls == 0x10000) && first_geo_slot < 0) first_geo_slot = i;
        if (s->cls == 0x4000 && s->sub == 1) { last_op = i; if (s->len >= 4 + 0xe8) { int sq = (int16_t)rd16(e + 0xe6); if (sq > maxseq) maxseq = sq; } }
        if (s->cls == 0x4000 && s->sub == 5 && nci_id < 0) nci_id = i;
    }
    if (hdr < 0 || first_assoc < 0) { mcw_close(&m); snprintf(msg, msgn, "the base part has no header / setup records"); return 0; }
    memcpy(g_vstamp, m.d + m.seg[hdr].off + 4 + 0x48, 7);
    /* a regenerated FBM Drill parent (fbm_op_regen): its new children go directly after it in the Operations Manager (record +0xe6 = the place the
       part's ops are listed in, mcam_load.c cmp_seq). WriteFbmDrillToolpathOperation FUN_1800b8740 (called by BnciFbmDrill, mm l.108430) stores each
       child at the end of the op list (FUN_1800af8a0 mm l.129312 -> InitOperation insert-at 0, decomp/mccore_ops.c l.2678-2682, store_ent_assoc ->
       AddListAndInit, decomp/align/core_oplist.c l.2502-2509), GroupOperations FUN_180115180 (mm l.130349-130353) removes and adds them again in its
       order (l.196886 / l.196903), FUN_180117310 (mm l.197176, l.198298-198387) MoveOperation(child, parent index + 1 + i) when another op lies
       between the parent and a child, in DetectSpawnedOperationIDs' order (mccore 1802ea240, dumped 2026-12-11: first the parent's TP kind 0x17
       records' child ids in the interrogated file's order, then ops whose op +0xd0 is the parent, by op id; its IDArray (+0x170, ctor 1802e8e20:
       sort mode +0x194 = 0) keeps the insertion order (IDArray::Add 1803b81f0 sorts only with a sort mode); add_opid_op writes the 0x17 records in the
       child list's order (formats/fbm_probe_stock_plan.md 1.9): so the child list's order). Here: the places
       after the parent's are made free (every stored op listed later moves down by the number of children), the children take them in the order
       this save writes them (the order fbm_op_make gives) */
    if (!cap && m.major != 0x14) for (int k = 0; k < nops; k++) if (ops[k] && ops[k]->fbm && ops[k]->fbm->file_id > 0 && ops[k]->fbm->recn >= 0xe8) {   /* (FBM: 2017 parts only, below) */
        struct FbmOp *fb = ops[k]->fbm; int seen = 0;
        for (int j = 0; j < k; j++) if (ops[j] && ops[j]->fbm == fb) seen = 1;
        if (seen) continue;
        int nch = 0; for (int j = 0; j < nops; j++) if (ops[j] && ops[j]->fbm == fb) nch++;
        int ps = (int16_t)rd16(fb->rec + 0xe6);   /* its place now (an earlier regenerated parent's children may have moved it): its stored record's */
        for (int i = 0; i < m.nseg; i++) if (m.seg[i].kind == SEG_ENT && m.seg[i].cls == 0x4000 && m.seg[i].sub == 1 && m.seg[i].len >= 4 + 0xe8
                                             && (int32_t)rd32(m.d + m.seg[i].off + 4 + 0x68) == fb->file_id) ps = (int16_t)rd16(m.d + m.seg[i].off + 4 + 0xe6);
        for (int i = 0; i < m.nseg; i++) { McwSeg *sg = &m.seg[i]; if (sg->kind != SEG_ENT || sg->cls != 0x4000 || sg->sub != 1 || sg->len < 4 + 0xe8) continue;
            uint8_t *e = m.d + sg->off + 4; int sq = (int16_t)rd16(e + 0xe6); if (sq > ps) w16(e + 0xe6, (uint16_t)(sq + nch)); }
        for (int j = 0; j < k; j++) if (ops[j] && ops[j]->fbm && ops[j]->fbm != fb && ops[j]->fbm->file_id > 0 && ops[j]->fbm->seq0 > ps) ops[j]->fbm->seq0 += nch;
        maxseq += nch; fb->seq0 = ps; fb->nseq = 0;
    }
    /* the units every record is saved with: IsMetric() (FUN_1808c4ce0 stamps DAT_18143d54f, FUN_1802c72c0 / FUN_1802c4010 write it
       at record +0x4d, FUN_1802c5a00 at the version entity's +0x6f; decomp/units/core_stamp.c) - a part whose units were switched
       (cui_units_set) is saved in the new ones */
    {   int um = mcam_is_metric(F); g_vstamp[5] = (uint8_t)um;
        if (m.n > 4 + 0x6f && rd32(m.d) == 0x98 && rd32(m.d + 4) == 0x200) m.d[4 + 0x6f] = (uint8_t)um; }
    if (first_geo_slot < 0) first_geo_slot = first_assoc;              /* geometry goes after the system records */
    int op_slot = last_op >= 0 ? last_op + 1 : first_assoc + 1;        /* new ops: after the existing ones (or the setup) */
    for (int i = 0; last_op < 0 && i < m.nseg; i++) if (m.seg[i].cls == 0x4000 && m.seg[i].sub == 7) op_slot = i + 1;
    int tp_slot = nci_id >= 0 ? nci_id : m.first_nci >= 0 ? m.first_nci : m.nseg;
    int32_t next_idn = m.max_ent_idn + 1, next_op = m.max_op_id + 1;
    for (int i = 0; i < F->nops; i++) if (F->ops[i].made && F->ops[i].id >= next_op) next_op = F->ops[i].id + 1;   /* a Transform op made here keeps its id */
    int64_t next_eptr = (max_eptr + 0x1000) & ~(int64_t)0xf;
    int32_t now = save_time();
    int major = m.major, minor = m.minor;
    /* a Mastercam 2018 base (file major 0x14): every record this save writes into it is built in the 2017 layout and converted to
       the 2018 one (formats/mcam_2018.md): OP_ID +8 (mcam_op_rec_2018), TP_ID +0x10 (mcam_tp_rec_2018), NCI_ID 0xba, the NCI records
       (mcam_nci_widen), the header's positions (Hs / Hn / Hi); records copied from the base are narrowed first (mcam_op_rec / mcam_tp_rec) */
    int y18 = m.major == 0x14; uint32_t op8 = y18 ? 8 : 0;
    /* groups: from an existing op in the base, else the base's machine group / first toolpath group record */
    int32_t my_group = -1, my_mgroup = -1; base_groups(&m, F, &my_group, &my_mgroup);
    Buf geob = { 0 }, opb = { 0 }, tpb = { 0 }, tlb = { 0 };
    /* the views made since the part was read (mcam_add_view): DB_ID 0x200 subtype 0, 0xb8 bytes: +0x48 the version stamp, +0x68 i16 subtype 0, +0x6a i16 number, +0x70 matrix rows (as read: mcam_load.c; every other byte of a stored view record of PARALLELSTEEP.mcx-9 is 0).
       They go first in the geometry block (in all 2809 corpus file / view pairs with an arc in the view, the view's record comes before its first arc); written at every save, as the new entities are.
       The byte +0x4a: 12797 stored view records have 0, 1, 3 or 5 there, not correlated with the file's entity records (6212 equal, 6129 not); what it means is NOT DECODED, 0 is what 2766 records have */
    for (int i = 0; i < F->nfviews; i++) if (F->fviews[i].isnew) {
        uint8_t vr[4 + 0xb8]; memset(vr, 0, sizeof vr); w32(vr, 0xb8); uint8_t *ve = vr + 4; w32(ve, 0x200);
        memcpy(ve + 0x48, g_vstamp, 7); ve[0x48] = (uint8_t)major; ve[0x49] = (uint8_t)minor; ve[0x4a] = 0;
        w16(ve + 0x6a, (uint16_t)F->fviews[i].n); for (int k = 0; k < 9; k++) wd(ve + 0x70 + 8 * k, F->fviews[i].m[k]);
        put(&geob, vr, sizeof vr);
    }
    PartSlot *pslots; int npslots = part_slots(&m, &pslots), ntlw = 0; const int npslots0 = npslots;   /* the slots of the part as loaded: one given out below is not its own */
    /* ---- part tools edited here (see "part tools edited" above) ---- */
    TEdit *ted = NULL; int nted = 0, ntoolw = 0, tlm_seg = -1; uint8_t *tlm_new = NULL; size_t tlm_n = 0;
    int plm_seg = -1; uint8_t *plm_new = NULL; size_t plm_n = 0;     /* the MastercamPlanes record written again (planes_write.c) */
    /* the level table changed here (a level made / named: F->lvl_dirty): its record DB_ID 0x200 subtype 0x15 rewritten as save_db
       @1802bc3d0 writes it (decomp/levels/core_levels.c 1350-1400): +0x7c the visible count, +0x80 the named count, then the visible
       levels and the named ones (level + the name, at most 300 characters, in a 0x130 field), in the table's order. Ours: the rest
       of the record (main level / colour / attributes +0x08 .. +0x72) is the part's own, not the session's */
    int lvl_seg = -1; uint8_t *lvl_new = NULL; size_t lvl_n = 0;
    for (int i = 0; i < m.nseg && F->lvl_dirty; i++) {
        const McwSeg *g = &m.seg[i];
        if (g->kind != SEG_ENT || g->cls != 0x200 || g->sub != 0x15 || g->len < 4 + 0x98) continue;
        int nv = 0, nn = 0;
        for (int k = 0; k < F->nlvls; k++) { nv += F->lvls[k].vis != 0; nn += mcam_level_named(&F->lvls[k]); }
        /* the record length (FUN_1802c72c0 @1802c72c0, decomp/mccore_tooladd.c L86-90: bytes_per_ent(ent, 1) + bytes_per_ent(ent, 2)
           is written as the length, then the fixed 0x98 bytes, then the +0x88 buffer of bytes_per_ent(ent, 2) bytes, L162 / L198);
           bytes_per_ent @1802e5230 (decomp/mccore_entdebug.c L771-787) for DB_ID 0x200 subtype 0x15: fixed 0x30 + 0x68, variable
           (named * 0x4d + visible) * 4 = visible * 4 + named * 0x134, padded up to a multiple of 8; the padding is the zeroes of
           save_db's calloc (decomp/levels/core_levels.c L1371) */
        size_t var = (size_t)nv * 4 + (size_t)nn * 0x134; if (var % 8) var += 8 - var % 8;
        size_t L = 0x98 + var;
        lvl_new = xcalloc(4 + L, 1); w32(lvl_new, (uint32_t)L); memcpy(lvl_new + 4, m.d + g->off + 4, 0x98);
        uint8_t *e = lvl_new + 4; w32(e + 0x7c, (uint32_t)nv); w32(e + 0x80, (uint32_t)nn);
        uint8_t *t = e + 0x98;
        for (int k = 0; k < F->nlvls; k++) if (F->lvls[k].vis) { w32(t, (uint32_t)F->lvls[k].level); t += 4; }
        for (int k = 0; k < F->nlvls; k++) if (mcam_level_named(&F->lvls[k])) {
            w32(t, (uint32_t)F->lvls[k].level); snprintf((char *)t + 4, 0x12d, "%.300s", F->lvls[k].name); t += 0x134; }
        lvl_seg = i; lvl_n = 4 + L;
        break;
    }
    /* an edited Probe program (core_ui cui_probe.c, formats/probe.md 15.4 / 15.7; user decision PRB-13 2026-12-03 "On by default",
       before: refused unless MCAMUI_PRB13_WRITE=1): the PROBE_DATA record (ASSOC subtype 34) rewritten.
       Length: FUN_1802c72c0 writes bytes_per_ent(ent, 1) + bytes_per_ent(ent, 2); bytes_per_ent (decomp/mccore_entdebug.c l.492-500) for ASSOC 0x22: fixed 0 + the header 0x68, variable = the +0x68 archive object's size (+0x58), no padding (both
       stored records: u32 = 0x68 + the body). Header: the part's own (as the level / TlMgr records). Body: probe_data.c prb_record_body
       = CProbeInterface::Serialize's store branch, the opcode-150 ops in the Operations Manager order (the main op list: both parts'
       stored records list them by OP_ID +0xe6) */
    int prb_seg = -1; uint8_t *prb_new = NULL; size_t prb_n = 0;
    if (F->probe_edited) {
        PrbArchive pa; char perr[300];
        if (prb_archive_parse(F->probe_body, F->probe_n, &pa, perr, sizeof perr)) { snprintf(msg, msgn, "Probe program: %s", perr); mcw_close(&m); return 0; }
        int32_t *pid = xmalloc(sizeof(int32_t) * (size_t)(F->nops + 1)); int np = 0;
        if (prb_made(F)) for (int k = 0; k < F->nops; k++) { if (F->ops[k].opcode == 150) pid[np++] = F->ops[k].id; }   /* (the +0xe6 numbers are given below, in this order) */
        else for (int s = 0; ; s++) {                                            /* by +0xe6 order */
            int best = -1;
            for (int k = 0; k < F->nops; k++) if (F->ops[k].opcode == 150 && F->ops[k].seq >= s && (best < 0 || F->ops[k].seq < F->ops[best].seq)) best = k;
            if (best < 0) break;
            pid[np++] = F->ops[best].id; s = F->ops[best].seq;
        }
        size_t bn = 0; uint8_t *body = prb_record_body(&pa, pid, np, &bn, perr, sizeof perr);
        prb_archive_free(&pa); free(pid);
        if (!body) { snprintf(msg, msgn, "Probe program: %s - not saved", perr); mcw_close(&m); return 0; }
        for (int i = 0; i < m.nseg; i++) {
            const McwSeg *g = &m.seg[i];
            if (g->kind != SEG_ENT || g->cls != 0x4000 || g->sub != 34 || g->len < 4 + 0x68 || (int32_t)rd32(m.d + g->off + 4 + 0x34) != F->probe_idn) continue;
            prb_n = 4 + 0x68 + bn; prb_new = xmalloc(prb_n); w32(prb_new, (uint32_t)(0x68 + bn));
            memcpy(prb_new + 4, m.d + g->off + 4, 0x68); memcpy(prb_new + 4 + 0x68, body, bn); prb_seg = i;
            break;
        }
        if (prb_seg < 0 && F->probe_idn == 0) {   /* a part without a probe program: a new PROBE_DATA record, written with the TP records below. Its header as
                                                     both sample parts' (ASSOC 0x22; +0x56 = 1 as the TlMgr archive record's) */
            prb_n = 4 + 0x68 + bn; prb_new = xcalloc(prb_n, 1); w32(prb_new, (uint32_t)(0x68 + bn)); memcpy(prb_new + 4 + 0x68, body, bn); prb_seg = -2;
        }
        free(body);
        if (prb_seg == -1) { snprintf(msg, msgn, "Probe program: the part's PROBE_DATA record not found - not saved"); mcw_close(&m); return 0; }
    }
    char toolnote[400] = "";
    if (!fresh && F->ntools) {
        McamFile *B = xcalloc(1, sizeof *B);
        if (mcam_load(B, src)) {
            ted = xcalloc(F->ntools, sizeof *ted);
            for (int k = 0; k < F->ntools; k++) {
                const Tool *t = &F->tools[k];
                if (!slot_owner(F, pslots, npslots, t)) continue;
                int b = -1; for (int j = 0; j < B->ntools && b < 0; j++) if (B->tools[j].slot == t->slot) b = j;
                if (b < 0) continue;
                TEdit *x = &ted[nted++]; x->now = t; x->base = B->tools[b]; x->base.holder_rz = NULL;
                if (B->tools[b].holder_n) { x->base.holder_rz = xmalloc(sizeof(double) * 2 * B->tools[b].holder_n); memcpy(x->base.holder_rz, B->tools[b].holder_rz, sizeof(double) * 2 * B->tools[b].holder_n); }
                edit_prep(x);
                x->res = x->tl_changed ? PT_NOSLOT : 0;                 /* until the TlMgr says otherwise */
            }
            for (int i = 0; i < m.nseg && nted; i++) {                  /* the TlMgr archive (formats/part_tools.md 1) */
                const McwSeg *g = &m.seg[i];
                if (g->kind != SEG_ENT || g->cls != 0x4000 || g->sub != 33 || g->len < 4 + 0x57 || !m.d[g->off + 4 + 0x56]) continue;
                PtEdit *pe = xcalloc(nted, sizeof *pe);
                for (int k = 0; k < nted; k++) { pe[k].now = &ted[k].nb; pe[k].base = &ted[k].bb; pe[k].block_now = ted[k].ob_now; pe[k].block_base = ted[k].ob_base; }
                uint8_t *o; size_t on;
                int r = part_tools_write(m.d + g->off + 4, g->len - 4, pe, nted, &o, &on);
                if (r < 0) {                                            /* lathe / older classes: the record is kept */
                    for (int k = 0; k < nted; k++) if (ted[k].tl_changed) ted[k].res = PT_CLASS;
                    snprintf(toolnote, sizeof toolnote, "the part's tool manager archive could not be read: tool edits not written");
                } else {
                    for (int k = 0; k < nted; k++) {
                        ted[k].res = pe[k].result;
                        if (pe[k].result == PT_CLASS) { size_t L_ = strlen(toolnote); snprintf(toolnote + L_, sizeof toolnote - L_, "%sT%d: a type of another tool class is not written (NOT DECODED)", L_ ? "; " : "", ted[k].now->num); }
                    }
                    if (r > 0) { tlm_seg = i; tlm_n = 4 + on; tlm_new = xmalloc(tlm_n); w32(tlm_new, (uint32_t)on); memcpy(tlm_new + 4, o, on); }
                }
                free(o); free(pe);
                break;
            }
            /* TL_ID records of the edited tools (same length: rewritten in place); a tool with no assembly in the archive
               (PT_NOSLOT) is the TL_ID's alone (Mastercam adds it to its TlMgr on load, mcam_write.md 8) */
            for (int k = 0; k < nted; k++) {
                if (ted[k].res > 0 || (ted[k].res == PT_NOSLOT && ted[k].tl_changed)) ntoolw++;
                if (ted[k].res == PT_CLASS || ted[k].res == 0 || !ted[k].tl_changed) continue;
                for (int i = 0; i < m.nseg; i++) {
                    const McwSeg *g = &m.seg[i];
                    if (g->kind != SEG_ENT || g->cls != 0x4000 || g->sub != 3 || g->len < 4 + 0x2d0) continue;
                    uint8_t *e = m.d + g->off + 4;
                    if ((int32_t)rd32(e + 0x2cc) == ted[k].base.slot) edit_tl_body(&ted[k], e + 0x68, g->len - 4 - 0x68);
                }
            }
        }
        mcam_free(B); free(B);
    }
    /* blk / mgroup: the TL_ID body written (its first 0x288 bytes) and machine group, for the TlMgr archive of a library tool (LT-1) */
    struct { int num, slot; const Tool *from; uint8_t blk[0x288]; int32_t mgroup; } *newtl = NULL; int nnewtl = 0;
    char notes[700] = ""; int added = 0, skipped = 0, newgeo = 0;
#define NOTE(...) do { size_t L_ = strlen(notes); snprintf(notes + L_, sizeof notes - L_, __VA_ARGS__); } while (0)
    if (basenote[0]) NOTE("%s", basenote);
    /* ---- new geometry: entities with no file id ---- */
    for (int i = 0; i < F->nents; i++) {
        Ent *en = &F->ents[i];
        if (!en->created || !en->type) continue;                         /* drawn here: written fresh every time */
        if (en->type == E_NOTE) continue;                                /* notes: after the dimensions (below) */
        if (en->type == E_DIM) continue;                                 /* dimensions made here: from F.dnew (below) */
        uint8_t r[4 + 0xd0]; memset(r, 0, sizeof r);
        uint8_t *e = r + 4; size_t len;
        /* a Move's result (core_ui mod_pair): it keeps the id of the original it replaces (xform_swap_idn), which is dropped below;
           else a new id */
        int moved = 0;
        if (en->idn > 0) for (int k = 0; k < F->nents && !moved; k++) moved = k != i && !F->ents[k].type && !F->ents[k].created && F->ents[k].idn == en->idn;
        if (!moved) en->idn = next_idn++;
        int64_t old_eptr = en->eptr;
        en->eptr = next_eptr; next_eptr += 0x200; en->ctime = now;
        if (en->type == E_MESH) {   /* a mesh made here (File > Open of an STL file; formats/cad_import.md 7): FUN_1802c72c0 writes u32 = bytes_per_ent
                                       (0x130) + the entry's size (GetPolygonalMeshDataSize) - 8, the record without its +0x70 (FUN_1802c2f00), then
                                       WritePolygonalMeshDataToStream (UtMMFDataMgr::WriteEntryToStream: mcam_stl_entry_write) */
            McMesh *mh = en->msh >= 0 && en->msh < F->nmeshes ? &F->meshes[en->msh] : NULL;
            size_t dn = 0; uint8_t *dat = mh ? mcam_stl_entry_write(mh, &dn) : NULL;
            if (!dat) { NOTE("%sa mesh not written: %s", notes[0] ? "; " : "", mh && mh->mixed ? "its facets' colour bytes differ (WriteEnhancedSTL's sort order: NOT PORTED)" : "its data is not STL (NOT DECODED)"); continue; }
            uint8_t R[0x130]; memcpy(R, mh->rec, 0x130);
            head(R, 0x100000, 0, 0, en->color ? en->color : 1, en->level ? en->level : 1, en->eptr, now, en->idn, major, minor, 1);
            if (en->blanked) R[5] |= 1;
            uint8_t *mr = xmalloc(4 + 0x128 + dn);
            w32(mr, (uint32_t)(0x128 + dn)); memcpy(mr + 4, R, 0x70); memcpy(mr + 4 + 0x70, R + 0x78, 0x130 - 0x78); memcpy(mr + 4 + 0x128, dat, dn);
            put(&geob, mr, 4 + 0x128 + dn); free(mr); free(dat);
            mh->eptr = en->eptr; mh->idn = en->idn; newgeo++;
            continue;
        }
        if (en->type == E_SURF) {   /* a surface made here: its SURF_ID record as built (put_surf_in_db's fields), the writer's header */
            Surf *sf = en->srf >= 0 && en->srf < F->nsurfs ? &F->surfs[en->srf] : NULL;
            if (!sf || sf->n < 0x68 + 0x98) continue;
            uint8_t *sr = xmalloc(4 + sf->n); memcpy(sr + 4, sf->rec, sf->n);
            head(sr + 4, 0x100, 0, 0, en->color ? en->color : 1, en->level ? en->level : 1, en->eptr, now, en->idn, major, minor, 0);
            if (en->blanked) sr[4 + 5] |= 1;             /* sel bit 0x100: a trimmed surface's base stays blanked (formats/mcam.md "Blanked") */
            { int dr = cons_ref_delta(F, en->septr); if (dr) w16(sr + 4 + 0x28, (uint16_t)((int16_t)rd16(sf->rec + 0x28) + dr)); }   /* surface curves made here on it */
            /* the references to other entities made here (a trimmed surface's base, ...): their new eptr */
            surf_remap_refs(F, sr + 4, sf->n, i);
            sf->eptr = en->eptr; sf->idn = en->idn; (void)old_eptr;
            w32(sr, sf->n); put(&geob, sr, 4 + sf->n); free(sr); newgeo++;
            continue;
        }
        if (en->type == E_SCRV) {   /* a surface curve made here (Curve Surface, mcam_new_cons): its uv curve (put_nurbs_in_db first: the 2D order-2 NURBS,
                                       selection 0x01 - the corpus' uv curves are not drawn -, +0x28 refs 1: inc_refs_eptr), then the CONS record (put_cons_in_db:
                                       +0xd0 the surface's eptr - a surface made here: its new one -, +0xd8 the uv curve's) */
            CurveRec *cr = en->crv >= 0 && en->crv < F->ncrvs ? &F->crvs[en->crv] : NULL;
            const CurveRec *ur = cr && cr->n >= 0xe0 ? mcs_curve(F, (int64_t)rd64(cr->rec + 0xd8)) : NULL;
            if (!cr || !ur) { NOTE("%sa surface curve not written: its records are missing", notes[0] ? "; " : ""); continue; }
            int64_t uep = en->eptr; en->eptr = next_eptr; next_eptr += 0x200;   /* the eptrs in file order: the uv curve first, then the CONS */
            uint8_t *ub = xmalloc(4 + ur->n); memcpy(ub + 4, ur->rec, ur->n);
            head(ub + 4, 0x80, 0, 0, en->color ? en->color : 1, en->level ? en->level : 1, uep, now, next_idn++, major, minor, 1);
            ub[4 + 4] = 0x01; w16(ub + 4 + 0x28, 1);
            w32(ub, ur->n); put(&geob, ub, 4 + ur->n); free(ub);
            uint8_t cb[4 + 0xf0]; memset(cb, 0, sizeof cb); memcpy(cb + 4, cr->rec, cr->n < 0xf0 ? cr->n : 0xf0); uint8_t *ce = cb + 4;
            head(ce, 0x400, 0, 0, en->color ? en->color : 1, en->level ? en->level : 1, en->eptr, now, en->idn, major, minor, 1);
            wd(ce + 0x10, en->width >= 1 ? en->width : 1.0); w16(ce + 0x18, (uint16_t)(en->ln_style >= 1 ? en->ln_style : 1));
            { int64_t sv = (int64_t)rd64(ce + 0xd0); for (int k = 0; k < F->nents; k++) if (F->ents[k].created && F->ents[k].septr && F->ents[k].septr == sv) { w64(ce + 0xd0, (uint64_t)F->ents[k].eptr); break; } }
            w64(ce + 0xd8, (uint64_t)uep);
            w32(cb, 0xf0); put(&geob, cb, sizeof cb); newgeo += 2;
            continue;
        }
        if (en->type == E_SPLINE) {   /* a spline curve made here (mcam_new_curve: a Transform's result): its class 8 / 0x80 record as built, the
                                         writer's header (as the points / lines / arcs: selection 0x81, the attributes below) */
            CurveRec *cr = en->crv >= 0 && en->crv < F->ncrvs ? &F->crvs[en->crv] : NULL;
            if (!cr || cr->n < 0xa8) { NOTE("%sa spline curve not written: it has no curve record", notes[0] ? "; " : ""); continue; }   /* (ours: never
                                                                      another curve's record) */
            uint8_t *sr = xmalloc(4 + cr->n); memcpy(sr + 4, cr->rec, cr->n); uint8_t *ce = sr + 4;
            head(ce, cr->cls, 0, 0, en->color ? en->color : 1, en->level ? en->level : 1, en->eptr, now, en->idn, major, minor, 1);
            wd(ce + 0x10, en->width >= 1 ? en->width : 1.0); w16(ce + 0x18, (uint16_t)(en->ln_style >= 1 ? en->ln_style : 1));
            cr->eptr = en->eptr; memcpy(cr->rec, ce, 0x68);
            w32(sr, cr->n); put(&geob, sr, 4 + cr->n); free(sr); newgeo++;
            continue;
        }
        if (en->type == E_LINE) {
            len = 0x98; en->cls = 2; head(e, 2, 0, 0, en->color ? en->color : 1, en->level ? en->level : 1, en->eptr, now, en->idn, major, minor, 1);
            wd(e + 0x68, en->a.x); wd(e + 0x70, en->a.y); wd(e + 0x78, en->a.z); wd(e + 0x80, en->b.x); wd(e + 0x88, en->b.y); wd(e + 0x90, en->b.z);
        } else if (en->type == E_ARC) {
            len = 0xd0; en->cls = 4; head(e, 4, 0, 0, en->color ? en->color : 1, en->level ? en->level : 1, en->eptr, now, en->idn, major, minor, 1);
            V3 s = mcam_arc_pt(en, en->a0), t = mcam_arc_pt(en, en->a0 + en->sw), cv = en->c;
            /* a_3d (formats/mcam.md "Arc views"): start / end world, the centre in the arc's view coordinates
               (world_to_view), view number at +0x60 (A_ID +0xc8); XY arcs: view 1, centre = world */
            if (en->vw) { const double *m = en->vm;
                cv = (V3){ m[0] * en->c.x + m[1] * en->c.y + m[2] * en->c.z, m[3] * en->c.x + m[4] * en->c.y + m[5] * en->c.z, m[6] * en->c.x + m[7] * en->c.y + m[8] * en->c.z }; }
            wd(e + 0x68, s.x); wd(e + 0x70, s.y); wd(e + 0x78, s.z); wd(e + 0x80, t.x); wd(e + 0x88, t.y); wd(e + 0x90, t.z);
            wd(e + 0x98, cv.x); wd(e + 0xa0, cv.y); wd(e + 0xa8, cv.z);
            wd(e + 0xb0, en->r); wd(e + 0xb8, en->a0); wd(e + 0xc0, en->sw); w32(e + 0xc8, en->vw ? (uint32_t)en->vw : 1);
            /* Start Hole's arcs: ent +0x40 / +0x44 the clearance / retract Z floats (bnci_create_zfeed_arcs: store_ent, then rewrite_ent with
               them, <scratch> dump l.811-816 = formats/ops_2d_misc.md 3.5) and +0x3a = 1 (FUN_180092ca0
               l.98350-98355, decomp/mcmill_all.c); the record header is the file's (read_ent_from_disk: u32 len + the ent) */
            if (en->tpdel) e[0x3a] = 1;
            memcpy(e + 0x40, en->tpz, 8);
        } else {
            len = 0x80; en->cls = 1; head(e, 1, 0, 0, en->color ? en->color : 1, en->level ? en->level : 1, en->eptr, now, en->idn, major, minor, 1);
            wd(e + 0x68, en->a.x); wd(e + 0x70, en->a.y); wd(e + 0x78, en->a.z);
        }
        wd(e + 0x10, en->width >= 1 ? en->width : 1.0);   /* the entity's attributes (main_attrib at creation, Home > Attributes after) */
        { int st = en->type == E_POINT ? (en->pt_style >= 1 ? en->pt_style : 1) : (en->ln_style >= 1 ? en->ln_style : 1);
          w16(e + 0x18, (uint16_t)(en->ln_style >= 1 ? en->ln_style : st)); w16(e + 0x1c, (uint16_t)(en->type == E_POINT ? st : (en->pt_style >= 1 ? en->pt_style : st))); }
        if (en->blanked) e[5] |= 1;                       /* sel bit 0x100: blanked (XfBlankEntity; draw_ent skips it) - as the surfaces above */
        w32(r, (uint32_t)len);
        put(&geob, r, 4 + len); newgeo++;
    }
    /* ---- drafting entities made here (core_ui cui_draft.c): the D_ID record as calc_linear_dimension built it (formats/drafting/
       records.md 2), written after the new geometry. The header as the geometry's (head(): selection bits 0x81 - corpus: 0x81 on most
       2017 D_ID records - colour / level from the record, a new eptr / id / time, the writer's stamp); the attributes (+0x10..+0x1f)
       stay as InitDIM set them (main_attrib). An aPoint that references an entity gets that entity's eptr (new geometry got its eptr
       above). A referenced entity deleted here: the Delete already dealt with the dimension as Mastercam's delete_ent / FUN_1802f03b0 does
       (deleted, de-associated, or - "Ignore" - left referencing it; core_ui cui_dim.c, formats/drafting/dimensions.md 4): such a
       reference is written as the entity's eptr when it has one (a part entity: its record's +0x20, as Mastercam writes the pointer of
       the deleted entity), else 0 (ours: an entity made here and deleted has no eptr in the file; both match no record) ---- */
    int newdim = 0, skipdim = 0;
    int64_t *dimep = F->ndnew ? calloc((size_t)F->ndnew, sizeof *dimep) : NULL;   /* each written dimension's eptr (an ordinate's base) */
    /* a Move's dimension (core_ui cui_xform.c xf_dim, user decision DM-6): xform_store_ent's move path stores it as a new record
       (FUN_1808d1df0: store_ent -> a new eptr) and xform_swap_idn gives it the original's id, the original deleted (delete_ent);
       df_change_eptr (FUN_1802eff80) then re-points the drafting that referenced the original's eptr (the aPoints' slot eptrs, an
       ordinate's base +0x108) to the new record - mv_old / mv_new, applied to the part's records and the ones written here */
    int64_t *mv_old = F->ndnew ? calloc((size_t)F->ndnew, sizeof *mv_old) : NULL, *mv_new = F->ndnew ? calloc((size_t)F->ndnew, sizeof *mv_new) : NULL; int nmv = 0;
    char *mv_base = F->ndnew ? calloc((size_t)F->ndnew, 1) : NULL;   /* the original was a base ordinate (DfOrdType 1): its children follow */
    size_t *dimoff = F->ndnew ? calloc((size_t)F->ndnew, sizeof *dimoff) : NULL; int ndimoff = 0;   /* where each is in geob */
    for (int k = 0; k < F->ndnew; k++) {
        const struct DraftNew *dn = &F->dnew[k];
        if (!dn->on) continue;
        if (rd64(dn->E + 0x20)) { if (dimep) dimep[k] = (int64_t)rd64(dn->E + 0x20); continue; }   /* a part record rewritten here (core_ui
                                                                     cui_draft_pick.c): written over that record below, its eptr kept */
        int bad = 0;
        for (int j = 0; j < 2; j++) if (dn->ent[j] >= F->nents) bad = 1;
        /* the aPoints of the record (records.md 2.1: linear +0x70 / +0x108, angular +0x68 / +0x100 / +0x198 / +0x230, circular +0x68,
           point +0x68, perpendicular / tangent +0x70 / +0x108 / +0x1a0 / +0x238): entity slots holding a session token (MCAM_EPTR_TOKEN) */
        static const int apo[7][4] = { { 0x70, 0x108 }, { 0x68, 0x100, 0x198, 0x230 }, { 0x68 }, { 0x68 }, { 0x68 }, { 0x70, 0x108, 0x1a0, 0x238 }, { 0x70, 0x108, 0x1a0 } };
        int ty = dn->E[0x308] < 7 ? dn->E[0x308] : 0;
        for (int j = 0; j < 4 && apo[ty][j]; j++) for (int sl = 0; sl < 2; sl++) { uint64_t t = rd64(dn->E + apo[ty][j] + 0x28 + 0x18 * sl);
            if ((t >> 62) == 1 && (int64_t)(t & 0xffffffffull) >= F->nents) bad = 1; }
        if (bad) { skipdim++; continue; }
        uint8_t r[4 + 0x810]; memcpy(r + 4, dn->E, 0x810); uint8_t *e = r + 4;
        for (int j = 0; j < 4 && apo[ty][j]; j++) for (int sl = 0; sl < 2; sl++) { uint64_t t = rd64(e + apo[ty][j] + 0x28 + 0x18 * sl);
            if ((t >> 62) == 1) w64(e + apo[ty][j] + 0x28 + 0x18 * sl, (uint64_t)F->ents[t & 0xffffffffull].eptr); }
        int64_t ep = next_eptr; next_eptr += 0x200;
        int32_t didn = (int32_t)rd32(dn->E + 0x34); int moved = -1;           /* a Move's dimension: the original's id (see mv_old above) */
        if (didn > 0) for (int q = 0; q < F->nents && moved < 0; q++) if (!F->ents[q].type && !F->ents[q].created && F->ents[q].idn == didn) moved = q;
        if (moved >= 0 && mv_old) { mv_base[nmv] = F->ents[moved].dm >= 0 && F->ents[moved].dm < F->ndims && dim_ord_type_rec(F, F->dims[F->ents[moved].dm].E, 0) == 1;
                                    mv_old[nmv] = F->ents[moved].eptr; mv_new[nmv++] = ep; }
        head(e, 0x40, 0, 0, e[6] ? e[6] : 1, (int)rd32(e + 8) ? (int)rd32(e + 8) : 1, ep, now, moved >= 0 ? didn : next_idn++, major, minor, 0);
        if (e[0x308] == 3) {                                /* an ordinate (core_ui cui_draft_ord.c): its one aPoint at +0x68; +0x108 = the base
                                                               ordinate's eptr (calc_ordinate_dimension, DfOrdType), ent[1] = -2 - the base's index
                                                               (a base not written: 0, an orphan as DfTurnOffOrdAssoc leaves it) */
            if (dn->ent[0] >= 0) w64(e + 0x68 + 0x28, (uint64_t)F->ents[dn->ent[0]].eptr);
            int pb = dn->ent[1] <= -2 ? -2 - dn->ent[1] : -1;
            if (pb >= 0) w64(e + 0x108, (uint64_t)(pb < k && dimep ? dimep[pb] : 0));
        } else
        for (int j = 0; j < 2; j++) if (dn->ent[j] >= 0 && (e[0x308] == 0 || e[0x308] == 2)) w64(e + (e[0x308] == 2 ? 0x68 : 0x70) + 0x98 * j + 0x28, (uint64_t)F->ents[dn->ent[j]].eptr);   /* aPoint slot 0 eptr (circular: the
                                                                              centre aPoint at +0x68, records.md 2.1) */
        if (dimep) dimep[k] = ep;
        if (dimoff) dimoff[ndimoff++] = geob.n + 4;
        w32(r, 0x810); put(&geob, r, sizeof r); newdim++;
    }
    free(dimep);
    /* df_change_eptr over the dimensions written here (the part's: in the segment loop below) */
    for (int q = 0; nmv && q < ndimoff; q++) dim_change_eptr(geob.b + dimoff[q], mv_old, mv_new, mv_base, nmv);
    free(dimoff);
    if (skipdim) NOTE("%s%d dimension(s) not written: an entity reference out of range", notes[0] ? "; " : "", skipdim);
    /* ---- notes made here (E_NOTE, draft_note.c; formats/drafting/notes.md 4): the N_ID / W_ID record as made (calc_note / CalcLabel),
       written after the dimensions with the geometry's header (head(): selection bits 0x81 - corpus N_ID: 870 x 0x81, 726 x 0x1 -, a new
       eptr / id / time, the writer's stamp), the Ent's colour / level; its memory-table entries go into the part's table (below) under
       new ids: above every id of the base part's table (mTableRead gives each stored id a new one on load, core_draft_rec2.c 2416-2497,
       so the ids only have to be unique in the file) ---- */
    int newnote = 0; int32_t mt_max = 0;
    int mt_seg = -1;                                                   /* the memory table: the out-of-band block after DB_ID sub 0xE */
    for (int i = 0; i + 1 < m.nseg; i++) if (m.seg[i].kind == SEG_ENT && m.seg[i].cls == 0x200 && m.seg[i].sub == 0xE && m.seg[i + 1].kind == SEG_OOB && m.seg[i + 1].sub == 0xE) { mt_seg = i + 1; break; }
    if (mt_seg >= 0) for (size_t o = 0; o + 0x28 <= m.seg[mt_seg].len; ) {
        const uint8_t *h = m.d + m.seg[mt_seg].off + o; int32_t id = (int32_t)rd32(h); uint64_t sz = (uint64_t)rd64(h + 0x10);
        if (!id) break;
        if (id > mt_max) mt_max = id;
        o += 0x28 + (size_t)sz;
    }
    Buf mtnew = { 0 }, noteb = { 0 };                                  /* the new notes' entries ([0x28 header][data] each) and records: the records go
                                                                          after the memory table (a note read before the table's entries would
                                                                          not find its text: the read-time fix-up looks it up, mTableFindData at
                                                                          decomp/mccore_dbread.c 3085; the corpus N_ID records all follow the table) */
    for (int k = 0; k < F->nnotes; k++) {
        const Note *nt = &F->notes[k]; int e = nt->ent;
        if (e < 0 || e >= F->nents || !F->ents[e].created || !F->ents[e].type) continue;
        if (mt_seg < 0) { NOTE("%sa note not written: the base part has no memory table", notes[0] ? "; " : ""); continue; }
        uint8_t r[4 + 0x1c8]; memcpy(r + 4, nt->E, 0x1c8); uint8_t *e8 = r + 4;
        int32_t *nid = xcalloc((size_t)(nt->nmt ? nt->nmt : 1), sizeof *nid);
        for (int q = 0; q < nt->nmt; q++) nid[q] = ++mt_max;
#define NEWID(old) ({ int32_t o_ = (old), v_ = 0; for (int q_ = 0; q_ < nt->nmt; q_++) if (nt->mt[q_].id == o_) v_ = nid[q_]; v_; })
        if (e8[0x68] > 1) w32(e8 + 0xf8, (uint32_t)NEWID((int32_t)rd32(e8 + 0xf8)));
        uint8_t **data = xcalloc((size_t)(nt->nmt ? nt->nmt : 1), sizeof *data);   /* the entries' bytes, ids inside patched */
        for (int q = 0; q < nt->nmt; q++) { data[q] = xmalloc(nt->mt[q].n ? nt->mt[q].n : 1); memcpy(data[q], nt->mt[q].p, nt->mt[q].n); }
        /* the leader chain (mTableDeleteNote's walk, core_draft_rec2.c 2310-2370): wl +0x20 (an aPoint array id when +0x19) and +0x84 (the
           next wl's id), from the record's wl at +0x100 through the chained entries */
        uint8_t *wl = e8 + 0x100; uint32_t avail = 0x98;
        for (int guard = 0; e8[0x68] < 3 && wl && avail >= 0x88 && wl[0] && guard < 1000; guard++) {
            int32_t nx = (int32_t)rd32(wl + 0x84);
            if (wl[0x19]) {                                            /* the aPoint array: slot eptrs naming an entity made here by its session
                                                                          token (MCAM_EPTR_TOKEN; core_ui cui_draft_note.c Leader / Witness Line)
                                                                          get that entity's eptr, as the dimensions' (above) */
                int32_t ai = (int32_t)rd32(wl + 0x20); int np = (int16_t)rd16(wl + 0x1a);
                for (int q = 0; q < nt->nmt; q++) if (nt->mt[q].id == ai) for (int i = 0; i < np && (uint32_t)(i + 1) * 0x98 <= nt->mt[q].n; i++)
                    for (int sl = 0; sl < 2; sl++) { uint8_t *s8 = data[q] + 0x98 * i + 0x28 + 0x18 * sl; uint64_t t = rd64(s8);
                        if ((t >> 62) == 1) w64(s8, (int64_t)(t & 0xffffffffull) < F->nents ? (uint64_t)F->ents[t & 0xffffffffull].eptr : 0); }
                w32(wl + 0x20, (uint32_t)NEWID(ai));
            }
            w32(wl + 0x84, (uint32_t)NEWID(nx));
            uint8_t *nw = NULL; uint32_t na = 0;
            for (int q = 0; q < nt->nmt; q++) if (nx && nt->mt[q].id == nx) { nw = data[q]; na = nt->mt[q].n; }
            wl = nw; avail = na;
        }
#undef NEWID
        for (int q = 0; q < nt->nmt; q++) {
            uint8_t h[0x28]; memset(h, 0, sizeof h);                   /* MTABLE_REC: id @0, size @0x10 (the pointers Mastercam leaves at +8 /
                                                                          +0x18 / +0x20 are not read back, mTableRead) */
            w32(h, (uint32_t)nid[q]); w64(h + 0x10, nt->mt[q].n);
            put(&mtnew, h, sizeof h); put(&mtnew, data[q], nt->mt[q].n); free(data[q]);
        }
        free(data); free(nid);
        const Ent *en = &F->ents[e];
        int64_t ep = next_eptr; next_eptr += 0x200;
        head(e8, rd32(e8), 0, 0, en->color, en->level, ep, now, next_idn++, major, minor, 0);
        if (en->attr_edited) note_attr_patch(e8, en);   /* Home > Attributes on it (as a part note's, below) */
        w32(r, 0x1c8); put(&noteb, r, sizeof r); newnote++;
    }
    /* ---- operations ---- */
    /* a new operation is a copy of the defaults library's operation of its type (config 2303, formats/ui.md: the file
       Mastercam fills a new operation from); an edited Mastercam operation is a copy of its own record */
    const McwFile *dlib = mcam_defaults_library(mcam_is_metric(F));
    int nref = 0; int32_t *refs = NULL;                                 /* geometry referenced by the new ops */
    /* the TP_ID record size of the base part: 0x388 (X9 / 2017), 0x398 (2018: every field from +0x98 on 0x10 later, formats/
       surface_selection.md 2.1) - the kind 4 records take the base's layout */
    int tpsz = 0x388;   /* built in the 2017 layout; a 2018 base's records are widened after the loop (y18, mcam_tp_rec_2018) */
    NewSldTp newsld[64]; int nnewsld = 0;                              /* whole-body SldToolPOps this save appends to solids' histories */
    uint8_t **fbm_hist = xmalloc(sizeof *fbm_hist * (size_t)(F->nsolids + 1)); size_t *fbm_hist_n = xmalloc(sizeof *fbm_hist_n * (size_t)(F->nsolids + 1));
    for (int k = 0; k <= F->nsolids; k++) { fbm_hist[k] = NULL; fbm_hist_n[k] = 0; }   /* a regenerated FBM parent's solid: its ops block with the history op rewritten */
    int32_t uidmap[512][2]; int nuidmap = 0;                         /* contour ops with a separate Tab Cutoff: ct_uid -> the op id written */
    /* the ops whose NCI section this save writes (formats/nci_save.md 4): the op's record (its place in opb), its new TL_ID record (tlc,
       NULL: the part's record of its slot) and its tp records (drill points: bnci_drill's list) */
    typedef struct { int k; size_t rec_at; uint32_t recn; uint8_t *tp; uint32_t tpn; } NciPend;
    NciPend *npend = NULL; int nnpend = 0;
    uint8_t **tlc = cap ? NULL : xcalloc((size_t)nops + 1, sizeof *tlc);
    /* the stock-after-op copies of the last new lathe misc op this save wrote (the next one's GetPrvOpBdrys reads them); LM_BROKEN: a new
       lathe op whose copies are not written came after it (the chain is unknown) */
    uint8_t *lm_prev[6] = { 0 }; uint32_t lm_prevn[6] = { 0 }; int lm_have = 0, lm_broken = 0;
    /* one LBDRY record (store_ent_assoc LBDRY_ID 10) of BODY_ -> its identity LIDN_; measured (lathe.mcam_8, the 20 LBDRY records: +0x4a = 1 in all,
       i16 +0x18 = 1 in the colour-0x9f ones) */
    #define LBDRY_PUT(lidn_, body_, bn_) do { uint32_t rl = 0x68 + (bn_); uint8_t *lr2 = xmalloc(4 + rl); memset(lr2, 0, 4 + rl); w32(lr2, rl); \
        lidn_ = next_idn++; int64_t lep = next_eptr; next_eptr += (rl + 0xfff) & ~0xfffu; \
        head(lr2 + 4, 0x4000, 1, 10, 0x9f, F->main_level > 0 ? F->main_level : 1, lep, now, lidn_, major, minor, 0); \
        w16(lr2 + 4 + 0x18, 1); lr2[4 + 0x4a] = 1; memcpy(lr2 + 4 + 0x68, (body_), (bn_)); put(&opb, lr2, 4 + rl); free(lr2); } while (0)
    /* a new lathe op's copies of the components after its moves (CamOp.lb, computed with it: SaveComponentsToDb 0x180110b60, as the misc ops' below);
       without them (no components, or the rapids / the stock were refused) the next op's are unknown here */
    /* a new lathe op computed here and clean: its NCI section is written below (the NciPend loop: lathe_nciw.c lnciw_section, POST-LNCI), and
       the record then says clean (op +0x94 = 0), as Mastercam's bnci_section run that ended with its -3 (formats/nci_save.md 3). Queued with
       the record's place in opb (the put that follows) */
    #define LATHE_NCIQ() do { const CamOp *mo_ = op->nci_op ? op->nci_op : op; \
        if (!cap && mo_->nm > 0 && !mo_->dirty && (!mo_->gen_units || mo_->gen_units - 1 == (mcam_is_metric(F) != 0))) { \
            npend = xrealloc(npend, sizeof *npend * (size_t)(nnpend + 1)); NciPend *np_ = &npend[nnpend++]; \
            np_->k = k; np_->rec_at = opb.n; np_->recn = LFN_REC; np_->tp = NULL; np_->tpn = 0; } } while (0)
    #define LATHE_LB() do { static const int slot_[6] = { 0xb40, 0xb44, 0xb48, 0xb4c, 0xb50, 0xb84 }; \
        w32(e + 0x68, (uint32_t)op_id); for (int s = 0; s < 6; s++) w32(e + 0x68 + slot_[s], 0); \
        if (op->lb[0] || op->lb[1]) { uint8_t valid = 1; \
            for (int s = 0; s < 6; s++) { free(lm_prev[s]); lm_prev[s] = NULL; lm_prevn[s] = 0; if (!op->lb[s]) continue; \
                uint8_t *b_ = xmalloc(op->lbn[s]); memcpy(b_, op->lb[s], op->lbn[s]); w32(b_ + 8, (uint32_t)op_id); if (!b_[5]) valid = 0; \
                int32_t lidn; LBDRY_PUT(lidn, b_, op->lbn[s]); w32(e + 0x68 + slot_[s], (uint32_t)lidn); lm_prev[s] = b_; lm_prevn[s] = op->lbn[s]; } \
            e[0x68 + 0xb3b] = valid; lm_have = 1; lm_broken = 0; } \
        else { NOTE("%s%s: its stock-after-op copies (op +0xb40, UpdateOpStock) are not written: the stock after it was not computed", notes[0] ? "; " : "", cam_op_label(op)); lm_broken = 1; } } while (0)
    int lm_gflag = 0; int32_t lm_gid = 0;   /* Stock Transfer's group flags (bit 0: op_group +0x16dd, bit 1: +0x16dc) of the active lathe group LM_GID */
    int32_t *opid0 = xcalloc((size_t)nops + 1, sizeof *opid0);       /* next_op before each op: its id when it was written */
    size_t *oprefs = NULL; int noprefs = 0;                            /* the kept kind 0x17 records' places in tpb (opref_keep) */
    /* the lathe tools added here (McLtl.made): one LTL_ID record each (store_ent_assoc(ent, .., 8): CLtlPgCmn::OnOK 0x1801ad840 / OnSelectToolPb
       0x180264bb0; formats/lathe_tool_library.md 3), in the machine group of the op that uses it; no TlMgr archive entry is needed (mcam_write.md: the
       load adds a slot the archive lacks). The numbers a sheet's OK wrote into a stored tool (McLtl.edited): in place */
    if (!cap) { char e[200]; if (made_planes_rec(&m, F, fresh, &plm_seg, &plm_new, &plm_n, e, sizeof e) < 0) { NOTE("%sthe lathe tool plane was not written: %s", notes[0] ? "; " : "", e); } }
    int32_t *ltl_idn = NULL;                                           /* the ids the lathe tools made here get (below; 0: not made) */
    for (int i = 0; !cap && i < F->nltl; i++) {
        const struct McLtl *lt = &F->ltl[i]; if (lt->lib || lt->n < 0xa48) continue;
        if (lt->edited && !lt->made) for (int s = 0; s < m.nseg; s++) {
            const McwSeg *g = &m.seg[s];
            if (g->kind != SEG_ENT || g->cls != 0x4000 || g->sub != 8 || g->len < 4 + 0x68 + (size_t)lt->n || (int32_t)rd32(m.d + g->off + 4 + 0x34) != lt->idn) continue;
            uint8_t *b = (uint8_t *)m.d + g->off + 4 + 0x68;
            memcpy(b + 0x76c, lt->body + 0x76c, 8); memcpy(b + 0x9d8, lt->body + 0x9d8, 4);
        }
        if (!lt->made) continue;
        uint8_t *r = xcalloc(1, 4 + 0x68 + (size_t)lt->n), *e = r + 4; w32(r, 0x68 + lt->n);
        if (!ltl_idn) ltl_idn = xcalloc((size_t)F->nltl, sizeof *ltl_idn);
        ltl_idn[i] = next_idn;                                         /* (the lathe sections' tool records: +8 = the tool's entity id, lathe_nciw.c) */
        head(e, 0x4000, 1, 8, 0x0b, 1, next_eptr, now, next_idn++, major, minor, 0); next_eptr += 0x1000;   /* colour 0x0b, level 1: the LTL_ID records of the shared defaults files and samples */
        memcpy(e + 0x68, lt->body, lt->n);
        for (int k = 0; k < nops; k++) if (ops[k]->p.type == CAM_LFACE && ops[k]->p.lf_new && !memcmp(&ops[k]->p.lf_slot, lt->body, 4)) {
            uint8_t t[0x5c0] = { 0 }; op_groups(t, F, &ops[k]->p, my_group, my_mgroup);
            if ((int32_t)rd32(t + 0x5bc) > 0) memcpy(e + 0x68 + 0x9dc, t + 0x5bc, 4);
            break; }
        put(&opb, r, 4 + 0x68 + (size_t)lt->n); free(r);
    }
    int nlkept = 0, lkseg[256], nlkseg = 0;                            /* lathe_kept ops; the TP records their new points replace */
    for (int k = 0; k < nops; k++) {
        const CamOp *op = ops[k]; const CamParams *p = &op->p;
        opid0[k] = next_op;
        size_t tp0 = tpb.n;                                            /* this op's tp records start here (nci_write's capture) */
        if (cap && lathe_kept(op)) {                                   /* the post's capture (nci_write.c nciw_view): the record the save keeps, patched as
                                                                          below, in the 2017 layout the writers read (a 2018 base's narrowed: mcam_op_rec) */
            for (int s = 0; s < m.nseg; s++) {
                const McwSeg *g = &m.seg[s]; if (g->kind != SEG_ENT || g->cls != 0x4000 || g->sub != 1 || g->len < 4 + 0x2938 || (int32_t)rd32(m.d + g->off + 4 + 0x68) != p->file_op_id) continue;
                uint32_t n = (uint32_t)(g->len - 4); uint8_t *e = xmalloc(n);
                if (m.major == 0x14) n = mcam_op_rec(0x14, m.d + g->off + 4, n, e); else memcpy(e, m.d + g->off + 4, n);
                lathe_kept_patch(op, e, n, 0);
                cap->rec[k] = e; cap->recn[k] = n; break;
            }
            added++;
            continue;
        }
        if (!cap && lathe_kept(op)) {
            nlkept++;
            /* its points moved (the Drill page's X / Z: FUN_180029810; the Face page's Finish Z: GetFaceBoundaryFromStock 0x1801e9410): the old TP records go
               (delete_ent_assoc), point entities and TP kind 1 records made (create_point_ent, init_tp_ent, store_ent_assoc) as for a new op */
            int sg[4], ns = 0, same = 1; int64_t op_eptr = 0;
            for (int s = 0; s < m.nseg; s++) {
                const McwSeg *g = &m.seg[s]; if (g->kind != SEG_ENT || g->cls != 0x4000 || g->len < 4 + 0x110 || (int32_t)rd32(m.d + g->off + 4 + 0x68) != p->file_op_id) continue;
                if (g->sub == 1) op_eptr = (int64_t)rd64(m.d + g->off + 4 + 0x20);
                if (g->sub == 2 && rd16(m.d + g->off + 4 + 0x90) == 1 && ns < 4) sg[ns++] = s;
            }
            for (int q = 0; q < op->nholes && q < ns; q++) { double v[2]; memcpy(v, m.d + m.seg[sg[q]].off + 4 + 0x98, 16); if (fabs(v[0] - op->holes[q].x) > 1e-12 || fabs(v[1] - op->holes[q].y) > 1e-12) same = 0; }
            if (op->nholes > 0 && !same && y18) NOTE("%s%s: its new points are not written into a Mastercam 2018 part (the TP record's point fields there are not checked)", notes[0] ? "; " : "", cam_op_label(op));
            else if (op->nholes > 0 && !same && ns == op->nholes && op_eptr) for (int q = 0; q < ns; q++) {
                int32_t pidn = next_idn++; int64_t pep = next_eptr; next_eptr += 0x200; const McwSeg *g = &m.seg[sg[q]];
                uint8_t pr[4 + 0x80]; memset(pr, 0, sizeof pr); w32(pr, 0x80); uint8_t *pe = pr + 4;
                uint8_t *tr = xmalloc(g->len); memcpy(tr, m.d + g->off, g->len); uint8_t *t = tr + 4;   /* the old record's other fields stay */
                head(pe, 1, 0, 0, 1, 1, pep, now, pidn, major, minor, 1);
                wd(pe + 0x68, op->holes[q].x); wd(pe + 0x70, op->holes[q].y); memcpy(pe + 0x78, t + 0xa8, 8);
                put(&geob, pr, sizeof pr); newgeo++;
                w64(t + 0x20, (uint64_t)next_eptr); next_eptr += 0x400; w32(t + 0x30, (uint32_t)now); w32(t + 0x34, (uint32_t)next_idn++);
                w32(t + 0x6c, (uint32_t)pidn); w32(t + 0xc8, (uint32_t)pidn); w32(t + 0x70, (uint32_t)now); w64(t + 0x80, (uint64_t)pep); w64(t + 0xd0, (uint64_t)pep);
                wd(t + 0x98, op->holes[q].x); wd(t + 0xa0, op->holes[q].y); t[0xb0] = 'P';
                put(&tpb, tr, g->len); free(tr);
                refs = xrealloc(refs, sizeof(int32_t) * (nref + 1)); refs[nref++] = pidn;
                if (nlkseg < 256) lkseg[nlkseg++] = sg[q];
            }
            continue;
        }
        if (p->type == CAM_LFACE && p->lf_new && p->file_op_id <= 0 && p->lf_opcode == 0x43) {   /* a new Lathe Cutoff (formats/lathe.md 15.7) */
            uint8_t *lr = NULL; char we[300] = "";
            if (!lfn_record(F, p, &lr, we, sizeof we)) { free(lr); skipped++; NOTE("%s%s (%s)", notes[0] ? "; " : "", cam_op_label(op), we); continue; }
            if (op->nholes != 1) { free(lr); skipped++; NOTE("%s%s (no cut point)", notes[0] ? "; " : "", cam_op_label(op)); continue; }
            /* the cut point (point_proc_assoc, tp_pick.c tpp_assoc): a new point entity at it (create_point_ent, 'P'; z = p->lco_z, the projects written
               before lco_z: the z of a point entity there), or the line p->lco_src kept with type '1' / '2' and t p->lco_t */
            double fp[3] = { op->holes[0].x, op->holes[0].y, p->lco_z };
            const Ent *lsrc = NULL;
            if (p->lco_type == '1' || p->lco_type == '2') {
                for (int i = 0; i < F->nents && !lsrc; i++) if (F->ents[i].idn == p->lco_src && F->ents[i].type == E_LINE) lsrc = &F->ents[i];
                if (p->lco_src < 0 && -(p->lco_src + 1) < F->nents) {          /* a line drawn here (its idn: assigned above); its end must still be the cut point */
                    const Ent *q = &F->ents[-(p->lco_src + 1)]; const V3 *v = p->lco_type == '2' ? &q->b : &q->a;
                    if (q->type == E_LINE && q->idn > 0 && fabs(v->x - fp[0]) < 1e-9 && fabs(v->y - fp[1]) < 1e-9) lsrc = q;
                }
                if (!lsrc) { skipped++; NOTE("%s%s (its cut point's line idn %d is gone)", notes[0] ? "; " : "", cam_op_label(op), p->lco_src); continue; }
            } else if (p->lco_type && p->lco_type != 'P') { skipped++; NOTE("%s%s (cut point type '%c' NOT DECODED)", notes[0] ? "; " : "", cam_op_label(op), p->lco_type); continue; }
            if (!lsrc && p->lco_z == 0)
                for (int i = 0; i < F->nents; i++) if (F->ents[i].type == E_POINT && fabs(F->ents[i].a.x - fp[0]) < 1e-9 && fabs(F->ents[i].a.y - fp[1]) < 1e-9) { fp[2] = F->ents[i].a.z; break; }
            uint8_t *r = xmalloc(4 + LFN_REC); w32(r, LFN_REC); memcpy(r + 4, lr, LFN_REC); free(lr);
            uint8_t *e = r + 4;
            int32_t op_id = next_op++, op_idn = next_idn++; int64_t op_eptr = next_eptr; next_eptr += 0x3000;
            w64(e + 0x20, (uint64_t)op_eptr); w32(e + 0x30, (uint32_t)now); w32(e + 0x34, (uint32_t)op_idn);
            e[0x48] = (uint8_t)major; e[0x49] = (uint8_t)minor; memcpy(e + 0x4b, g_vstamp + 3, 4);
            w32(e + 0x68, (uint32_t)op_id);
            memset(e + 0x6e, 0, 0x78); snprintf((char *)e + 0x6e, 0x78, "%s", op->name);
            w16(e + 0xe6, (uint16_t)(++maxseq));
            if (F->grp_rec) w32(e + 0x160, (uint32_t)F->grp_prog);   /* OMsetOperationToMachine (as the mill ops above) */
            if (F->ctl_ok && seq_ok(F->ctl_seq[0]) && seq_ok(F->ctl_seq[1])) { w32(e + 0x164, (uint32_t)(int32_t)F->ctl_seq[0]); w32(e + 0x168, (uint32_t)(int32_t)F->ctl_seq[1]); }
            w32(e + 0xe8, 0xffffffffu); w32(e + 0xec, 0xffffffffu);
            e[0xfc] = 1;                                                /* op +0x94 dirty (get_cutoff_boundary sets it; no NCI written, as every op saved here) */
            if (p->lf_src <= 0) w64(e + 0x1210, 0);                     /* op +0x11a8: the defaults file's holder idn names nothing here */
            /* the TP counts as the stored Cutoff holds them (TUTORIAL #1 TURNING TOOLPATHS.mcam op 16: op +0x88 = 1, +0x8c = 0, +0xd4 = 1) */
            w32(e + 0x68 + 0x88, 1); w32(e + 0x68 + 0x8c, 0); w32(e + 0x68 + 0xd4, 1);
            op_groups(e, F, p, my_group, my_mgroup);
            LATHE_LB();
            LATHE_NCIQ();
            put(&opb, r, 4 + LFN_REC);
            if (cap) { cap->recn[k] = LFN_REC; cap->rec[k] = xmalloc(LFN_REC); memcpy(cap->rec[k], e, LFN_REC); }
            free(r);
            if (lsrc) {   /* init_tp_ent (mccore 0x18004d5a0) kind 1 on the kept line: +0x78 its class, +0xb0 '1' / '2', +0xb8 t, +0xc0 0, +0xc8 / +0xd0 its
                             idn / eptr; the rest as the 'P' record below (init_tp_ent's defaults); store_ent_assoc -> the line is referenced */
                uint8_t tr[4 + 0x388]; memset(tr, 0, sizeof tr); w32(tr, 0x388);
                uint8_t *t = tr + 4;
                head(t, 0x4000, 1, 2, 0x9f, 1, next_eptr, now, next_idn++, major, minor, 1); next_eptr += 0x400;
                w32(t + 0x68, (uint32_t)op_id); w32(t + 0x6c, (uint32_t)lsrc->idn); w32(t + 0xc8, (uint32_t)lsrc->idn);
                w32(t + 0x70, (uint32_t)lsrc->ctime); w32(t + 0x74, 1); w32(t + 0x78, (uint32_t)lsrc->cls);
                w64(t + 0x80, (uint64_t)lsrc->eptr); w64(t + 0xd0, (uint64_t)lsrc->eptr); w64(t + 0x88, (uint64_t)op_eptr);
                w16(t + 0x90, 1);
                wd(t + 0x98, fp[0]); wd(t + 0xa0, fp[1]); wd(t + 0xa8, fp[2]);
                t[0xb0] = (uint8_t)p->lco_type; wd(t + 0xb8, p->lco_t); wd(t + 0xc0, 0.0);
                wd(t + 0xd8, -1e38); wd(t + 0xe0, 1e38); wd(t + 0x140, -1e38); wd(t + 0x148, -1e38); wd(t + 0x150, -1e38); wd(t + 0x158, -1e38);
                w16(t + 0x160, 0xffff);
                put(&tpb, tr, sizeof tr);
                refs = xrealloc(refs, sizeof(int32_t) * (nref + 1)); refs[nref++] = lsrc->idn;
            } else {   /* the point entity (create_point_ent, in_assoc_mode) + its TP kind 1 record (init_tp_ent(.., 1, 1, 'P'), store_ent_assoc): the layout of
                   TUTORIAL #1 TURNING TOOLPATHS.mcam op 16's (measured: 'P', no name, +0xd8 / +0xe0 -1e38 / 1e38, +0x140..+0x158 -1e38, +0x160 i16 -1) */
                int32_t pidn = next_idn++; int64_t pep = next_eptr; next_eptr += 0x200;
                uint8_t pr[4 + 0x80]; memset(pr, 0, sizeof pr); w32(pr, 0x80); uint8_t *pe = pr + 4;
                head(pe, 1, 0, 0, 1, 1, pep, now, pidn, major, minor, 1);
                wd(pe + 0x68, fp[0]); wd(pe + 0x70, fp[1]); wd(pe + 0x78, fp[2]);
                put(&geob, pr, sizeof pr); newgeo++;
                uint8_t tr[4 + 0x388]; memset(tr, 0, sizeof tr); w32(tr, 0x388);
                uint8_t *t = tr + 4;
                head(t, 0x4000, 1, 2, 0x9f, 1, next_eptr, now, next_idn++, major, minor, 1); next_eptr += 0x400;
                w32(t + 0x68, (uint32_t)op_id); w32(t + 0x6c, (uint32_t)pidn); w32(t + 0xc8, (uint32_t)pidn);
                w32(t + 0x70, (uint32_t)now); w32(t + 0x74, 1); w32(t + 0x78, 1);
                w64(t + 0x80, (uint64_t)pep); w64(t + 0xd0, (uint64_t)pep); w64(t + 0x88, (uint64_t)op_eptr);
                w16(t + 0x90, 1);
                wd(t + 0x98, fp[0]); wd(t + 0xa0, fp[1]); wd(t + 0xa8, fp[2]);
                t[0xb0] = 'P';
                wd(t + 0xd8, -1e38); wd(t + 0xe0, 1e38); wd(t + 0x140, -1e38); wd(t + 0x148, -1e38); wd(t + 0x150, -1e38); wd(t + 0x158, -1e38);
                w16(t + 0x160, 0xffff);
                put(&tpb, tr, sizeof tr);
                refs = xrealloc(refs, sizeof(int32_t) * (nref + 1)); refs[nref++] = pidn;
            }
            if (cap && cap->tp && tpb.n > tp0) { cap->tpn[k] = (uint32_t)(tpb.n - tp0); cap->tp[k] = xmalloc(cap->tpn[k]); memcpy(cap->tp[k], tpb.b + tp0, cap->tpn[k]); }
            added++;
            continue;
        }
        if (p->type == CAM_LFACE && p->lf_new && p->file_op_id <= 0 && lmisc_is_lathe(p->lf_opcode)) {   /* a new Lathe misc op (formats/lathe_part_handling.md 9) */
            uint8_t *lr = NULL; char we[400] = "";
            if (!lmisc_build(F, p->lf_opcode, p->lf_src, NULL, p, &lr, we, sizeof we)) { free(lr); skipped++; NOTE("%s%s (%s)", notes[0] ? "; " : "", cam_op_label(op), we); continue; }
            uint8_t *r = xmalloc(4 + LFN_REC); w32(r, LFN_REC); memcpy(r + 4, lr, LFN_REC); free(lr);
            uint8_t *e = r + 4;
            int32_t op_id = next_op++, op_idn = next_idn++; int64_t op_eptr = next_eptr; next_eptr += 0x3000;
            w64(e + 0x20, (uint64_t)op_eptr); w32(e + 0x30, (uint32_t)now); w32(e + 0x34, (uint32_t)op_idn);
            e[0x48] = (uint8_t)major; e[0x49] = (uint8_t)minor; memcpy(e + 0x4b, g_vstamp + 3, 4);
            w32(e + 0x68, (uint32_t)op_id);
            memset(e + 0x6e, 0, 0x78); snprintf((char *)e + 0x6e, 0x78, "%s", op->name);
            w16(e + 0xe6, (uint16_t)(++maxseq));
            if (F->grp_rec) w32(e + 0x160, (uint32_t)F->grp_prog);   /* OMsetOperationToMachine (as the mill ops above) */
            if (F->ctl_ok && seq_ok(F->ctl_seq[0]) && seq_ok(F->ctl_seq[1])) { w32(e + 0x164, (uint32_t)(int32_t)F->ctl_seq[0]); w32(e + 0x168, (uint32_t)(int32_t)F->ctl_seq[1]); }
            w32(e + 0xe8, 0xffffffffu); w32(e + 0xec, 0xffffffffu);
            /* op +0x94 = 1 (the defaults records hold 1; no NCI written, as every op saved here); no TP records (no geometry: the defaults'
               op +0x88 / +0x8c / +0xd4 and record +0xf0..+0xf8 are 0, kept). bnci_lmiscops sets op +0xb3c = 1 (InitOperation's head already did) */
            op_groups(e, F, p, my_group, my_mgroup);
            /* mccore FUN_180103fb0 (decomp/mccore_filter.c l.3719-3738) runs LATHEPROJECTCLASS::SaveComponentsToDb 0x180110b60 after a lathe op:
               the six component polygons (bCompBdrys 0, 2, 4, 6, 8, 10) after TransferBoundaries' moves (lmisc_components_after) as LBDRY
               records (store_ent_assoc LBDRY_ID 10 of FillInDbEnt's body, lmisc_lbdry_body) -> op +0xb40 / b44 / b48 / b4c / b50 / b84 (0:
               polygon not defined); op +0xb3b = 1 unless a written polygon's valid byte (+5) is 0 (formats/lathe_part_handling.md 11) */
            {
                struct LbClass *bc = NULL; int gflag = 0; char ce[300] = "";
                w32(e + 0x68, (uint32_t)op_id);
                if (lm_broken) {
                    NOTE("%s%s: its stock-after-op copies are not written (an earlier new lathe op's copies are not written: the components it sees are unknown)", notes[0] ? "; " : "", cam_op_label(op));
                    for (int s = 0; s < 6; s++) w32(e + 0x68 + (s < 5 ? 0xb40 + 4 * s : 0xb84), 0);
                } else if (!lmisc_components_after(F, e, lm_have ? (const uint8_t *const *)lm_prev : NULL, lm_have ? lm_prevn : NULL, &bc, &gflag, ce, sizeof ce)) {
                    NOTE("%s%s: its stock-after-op copies are not written (%s)", notes[0] ? "; " : "", cam_op_label(op), ce);
                    lm_broken = 1;
                }
                else {
                    static const int slot[6] = { 0xb40, 0xb44, 0xb48, 0xb4c, 0xb50, 0xb84 }, kk[6] = { 0, 2, 4, 6, 8, 10 };
                    uint8_t valid = 1;
                    for (int s = 0; s < 6; s++) {
                        uint32_t bn = 0; uint8_t *body = lmisc_lbdry_body(bc, kk[s], op_id, &bn);
                        w32(e + 0x68 + slot[s], 0);
                        free(lm_prev[s]); lm_prev[s] = NULL; lm_prevn[s] = 0;
                        if (!body) continue;
                        if (!body[5]) valid = 0;
                        int32_t lidn; LBDRY_PUT(lidn, body, bn); lm_prev[s] = body; lm_prevn[s] = bn;
                        w32(e + 0x68 + slot[s], (uint32_t)lidn);
                    }
                    e[0x68 + 0xb3b] = valid; lm_have = 1;
                    /* CLMiscOpsTp::TransferBoundaries 0x1800d07b0 case 0xd6 (mclathe_all.c l.143262-143290): a defined part on the source spindle ->
                       GetActiveLatheGroup's op_group +0x16dd (spindle 0) / +0x16dc (spindle 1) := 1; written with the group (grp_flag_patch below) */
                    if (gflag) { const struct McGrpLathe *ag = lfn_lathe_group(F, NULL, 0);
                        if (ag) { lm_gid = ag->id; lm_gflag |= gflag; }
                        else NOTE("%s%s: GetActiveLatheGroup failed (_MCAssert MiscOpsTp.cpp 0x%x): the group's Stock Transfer flag is not written", notes[0] ? "; " : "", cam_op_label(op), gflag == 1 ? 0x263 : 0x278); }
                    lmisc_bc_free(bc);
                }
            }
            put(&opb, r, 4 + LFN_REC);
            if (cap) { cap->recn[k] = LFN_REC; cap->rec[k] = xmalloc(LFN_REC); memcpy(cap->rec[k], e, LFN_REC); }
            free(r);
            added++;
            continue;
        }
        if (p->type == CAM_LFACE && p->lf_new && p->file_op_id <= 0 && p->lf_opcode == 0x3f) {   /* a new Lathe Thread (formats/lathe.md 17.7) */
            uint8_t *lr = NULL; char we[300] = "";
            if (!lfn_record(F, p, &lr, we, sizeof we)) { free(lr); skipped++; NOTE("%s%s (%s)", notes[0] ? "; " : "", cam_op_label(op), we); continue; }
            uint8_t *r = xmalloc(4 + LFN_REC); w32(r, LFN_REC); memcpy(r + 4, lr, LFN_REC); free(lr);
            uint8_t *e = r + 4;
            int32_t op_id = next_op++, op_idn = next_idn++; int64_t op_eptr = next_eptr; next_eptr += 0x3000;
            w64(e + 0x20, (uint64_t)op_eptr); w32(e + 0x30, (uint32_t)now); w32(e + 0x34, (uint32_t)op_idn);
            e[0x48] = (uint8_t)major; e[0x49] = (uint8_t)minor; memcpy(e + 0x4b, g_vstamp + 3, 4);
            w32(e + 0x68, (uint32_t)op_id);
            memset(e + 0x6e, 0, 0x78); snprintf((char *)e + 0x6e, 0x78, "%s", op->name);
            w16(e + 0xe6, (uint16_t)(++maxseq));
            if (F->grp_rec) w32(e + 0x160, (uint32_t)F->grp_prog);   /* OMsetOperationToMachine (as the mill ops above) */
            if (F->ctl_ok && seq_ok(F->ctl_seq[0]) && seq_ok(F->ctl_seq[1])) { w32(e + 0x164, (uint32_t)(int32_t)F->ctl_seq[0]); w32(e + 0x168, (uint32_t)(int32_t)F->ctl_seq[1]); }
            w32(e + 0xe8, 0xffffffffu); w32(e + 0xec, 0xffffffffu);
            e[0xfc] = 1;                                                /* op +0x94 dirty (the defaults records hold 1; no NCI written, as every op saved here) */
            if (p->lf_src <= 0) w64(e + 0x1210, 0);                     /* op +0x11a8: the defaults file's holder idn names nothing here */
            /* no TP records: a thread op has no geometry (CLThreadTp::lthread calls edit_lathe_operation directly); the counts as the defaults' Thread
               records hold them (LATHE_INCH op 3 / LATHE_MM op 6: op +0x88 / +0x8c / +0xd4 = 0, record +0xf0 / +0xf4 / +0xf8 = 0) */
            w32(e + 0x68 + 0x88, 0); w32(e + 0x68 + 0x8c, 0); w32(e + 0x68 + 0xd4, 0);
            w32(e + 0xf0, 0); w32(e + 0xf4, 0); w32(e + 0xf8, 0);
            op_groups(e, F, p, my_group, my_mgroup);
            LATHE_LB();
            LATHE_NCIQ();
            put(&opb, r, 4 + LFN_REC);
            if (cap) { cap->recn[k] = LFN_REC; cap->rec[k] = xmalloc(LFN_REC); memcpy(cap->rec[k], e, LFN_REC); }
            free(r);
            added++;
            continue;
        }
        if (p->type == CAM_LFACE && p->lf_new && p->file_op_id <= 0 && p->lf_opcode == 0x40) {   /* a new Lathe Drill (formats/lathe.md 14.7) */
            uint8_t *lr = NULL; char we[300] = "";
            if (!lfn_record(F, p, &lr, we, sizeof we)) { free(lr); skipped++; NOTE("%s%s (%s)", notes[0] ? "; " : "", cam_op_label(op), we); continue; }
            int haspt = p->lf_new == 2;                                 /* the Drill page's OnOK made the point (FUN_180029810) */
            if (haspt && !lnop_drill_planes_ok(lr)) { free(lr); skipped++; NOTE("%s%s (its planes: lathe_to_world NOT DECODED)", notes[0] ? "; " : "", cam_op_label(op)); continue; }
            double pz, px; memcpy(&pz, lr + LFN_OP + 0x1208, 8); memcpy(&px, lr + LFN_OP + 0x1210, 8);
            double fp[3] = { pz, px, 0.0 };                             /* lathe_to_world((X, 0, Z)) on those planes */
            uint8_t *r = xmalloc(4 + LFN_REC); w32(r, LFN_REC); memcpy(r + 4, lr, LFN_REC); free(lr);
            uint8_t *e = r + 4;
            int32_t op_id = next_op++, op_idn = next_idn++; int64_t op_eptr = next_eptr; next_eptr += 0x3000;
            w64(e + 0x20, (uint64_t)op_eptr); w32(e + 0x30, (uint32_t)now); w32(e + 0x34, (uint32_t)op_idn);
            e[0x48] = (uint8_t)major; e[0x49] = (uint8_t)minor; memcpy(e + 0x4b, g_vstamp + 3, 4);
            w32(e + 0x68, (uint32_t)op_id);
            memset(e + 0x6e, 0, 0x78); snprintf((char *)e + 0x6e, 0x78, "%s", op->name);
            w16(e + 0xe6, (uint16_t)(++maxseq));
            if (F->grp_rec) w32(e + 0x160, (uint32_t)F->grp_prog);   /* OMsetOperationToMachine (as the mill ops above) */
            if (F->ctl_ok && seq_ok(F->ctl_seq[0]) && seq_ok(F->ctl_seq[1])) { w32(e + 0x164, (uint32_t)(int32_t)F->ctl_seq[0]); w32(e + 0x168, (uint32_t)(int32_t)F->ctl_seq[1]); }
            w32(e + 0xe8, 0xffffffffu); w32(e + 0xec, 0xffffffffu);
            e[0xfc] = 1;                                                /* op +0x94 dirty (the page's OnOK sets it; no NCI written, as every op saved here) */
            if (p->lf_src <= 0) w64(e + 0x1210, 0);                     /* op +0x11a8: the defaults file's holder idn names nothing here */
            /* the TP counts as the stored drill ops hold them (millturn.mcam_8 ops 3 / 14: op +0x88 = 1, +0x8c = 0, +0xd4 = 1; record +0xf0 / +0xf4 /
               +0xf8 = 1 / 0 / 0); no point: 0 (ldrill's op +0x88 = op +0xd4 = 0) */
            w32(e + 0x68 + 0x88, (uint32_t)haspt); w32(e + 0x68 + 0x8c, 0); w32(e + 0x68 + 0xd4, (uint32_t)haspt);
            w32(e + 0xf0, (uint32_t)haspt); w32(e + 0xf4, 0); w32(e + 0xf8, 0);
            op_groups(e, F, p, my_group, my_mgroup);
            LATHE_LB();
            LATHE_NCIQ();
            put(&opb, r, 4 + LFN_REC);
            if (cap) { cap->recn[k] = LFN_REC; cap->rec[k] = xmalloc(LFN_REC); memcpy(cap->rec[k], e, LFN_REC); }
            free(r);
            if (haspt) {   /* the point entity (create_point_ent, in_assoc_mode) + its TP kind 1 record (init_tp_ent(.., 1, 1, 'P'), store_ent_assoc): the
                              layout the Face points are written with (measured on millturn.mcam_8 op 3's: 'P', "unnamed drill point", +0xd8 / +0xe0 -1e38 / 1e38) */
                int32_t pidn = next_idn++; int64_t pep = next_eptr; next_eptr += 0x200;
                uint8_t pr[4 + 0x80]; memset(pr, 0, sizeof pr); w32(pr, 0x80); uint8_t *pe = pr + 4;
                head(pe, 1, 0, 0, 1, 1, pep, now, pidn, major, minor, 1);
                wd(pe + 0x68, fp[0]); wd(pe + 0x70, fp[1]); wd(pe + 0x78, fp[2]);
                put(&geob, pr, sizeof pr); newgeo++;
                uint8_t tr[4 + 0x388]; memset(tr, 0, sizeof tr); w32(tr, 0x388);
                uint8_t *t = tr + 4;
                head(t, 0x4000, 1, 2, 0x9f, 1, next_eptr, now, next_idn++, major, minor, 1); next_eptr += 0x400;
                w32(t + 0x68, (uint32_t)op_id); w32(t + 0x6c, (uint32_t)pidn); w32(t + 0xc8, (uint32_t)pidn);
                w32(t + 0x70, (uint32_t)now); w32(t + 0x74, 1); w32(t + 0x78, 1);
                w64(t + 0x80, (uint64_t)pep); w64(t + 0xd0, (uint64_t)pep); w64(t + 0x88, (uint64_t)op_eptr);
                w16(t + 0x90, 1);
                wd(t + 0x98, fp[0]); wd(t + 0xa0, fp[1]); wd(t + 0xa8, fp[2]);
                t[0xb0] = 'P';
                wd(t + 0xd8, -1e38); wd(t + 0xe0, 1e38); wd(t + 0x140, -1e38); wd(t + 0x148, -1e38); wd(t + 0x150, -1e38); wd(t + 0x158, -1e38);
                snprintf((char *)t + 0x116, 0x20, "unnamed drill point");
                put(&tpb, tr, sizeof tr);
                refs = xrealloc(refs, sizeof(int32_t) * (nref + 1)); refs[nref++] = pidn;
            }
            if (cap && cap->tp && tpb.n > tp0) { cap->tpn[k] = (uint32_t)(tpb.n - tp0); cap->tp[k] = xmalloc(cap->tpn[k]); memcpy(cap->tp[k], tpb.b + tp0, cap->tpn[k]); }
            added++;
            continue;
        }
        /* a new Lathe Finish (formats/lathe.md 12.7) or Rough (13.7: the same records - lathe.mcam_8 ops 1 / 2, millturn.mcam_8 op 2: one chain,
           op +0x88 / +0x8c / +0xd4 = n + 1 / 1 / n, record +0xf0 / +0xf4 / +0xf8 = n + 1 / 1 / 1) */
        /* a new Lathe Groove, chain definition (formats/lathe_groove_new.md 6): the same records - TUTORIAL #1 TURNING TOOLPATHS.mcam op 4 (0x44, one chain
           of 3 entities): op +0x88 / +0x8c / +0x90 / +0xd4 = 4 / 1 / 1 / 3 = record +0xf0 / +0xf4 / +0xf8 */
        if (p->type == CAM_LFACE && p->lf_new && p->file_op_id <= 0 && (p->lf_opcode == 0x3d || p->lf_opcode == 0x3c || p->lf_opcode == 0x44)) {
            uint8_t *lr = NULL; char we[300] = "";
            int npt = 0; for (int c = 0; c < op->nchains; c++) if (cam_chain_is_point(F, &op->chains[c])) npt++;
            /* save_chain_op (mccore; not decompiled here) for a point chain (an entry / exit point of the lathe chaining): its TP records
               are NOT DECODED - not written */
            if (npt) { skipped++; NOTE("%s%s (its entry / exit point chains: save_chain_op's records for them are NOT DECODED)", notes[0] ? "; " : "", cam_op_label(op)); continue; }
            /* a Rough with its stock chain: no stored Rough op with two chains was measured (op +0x90 = record +0xf8 for two chains NOT DECODED) */
            if ((p->lf_opcode == 0x3c || p->lf_opcode == 0x44) && op->nchains > 1) { skipped++; NOTE("%s%s (a part + stock chain: the op's second chain count op +0x90 for two chains is NOT DECODED - no stored Rough op has two)", notes[0] ? "; " : "", cam_op_label(op)); continue; }
            if (!lfn_record(F, p, &lr, we, sizeof we)) { free(lr); skipped++; NOTE("%s%s (%s)", notes[0] ? "; " : "", cam_op_label(op), we); continue; }
            uint8_t *r = xmalloc(4 + LFN_REC); w32(r, LFN_REC); memcpy(r + 4, lr, LFN_REC); free(lr);
            uint8_t *e = r + 4;
            int32_t op_id = next_op++, op_idn = next_idn++; int64_t op_eptr = next_eptr; next_eptr += 0x3000;
            w64(e + 0x20, (uint64_t)op_eptr); w32(e + 0x30, (uint32_t)now); w32(e + 0x34, (uint32_t)op_idn);
            e[0x48] = (uint8_t)major; e[0x49] = (uint8_t)minor; memcpy(e + 0x4b, g_vstamp + 3, 4);
            w32(e + 0x68, (uint32_t)op_id);
            memset(e + 0x6e, 0, 0x78); snprintf((char *)e + 0x6e, 0x78, "%s", op->name);
            w16(e + 0xe6, (uint16_t)(++maxseq));
            if (F->grp_rec) w32(e + 0x160, (uint32_t)F->grp_prog);   /* OMsetOperationToMachine (as the mill ops above) */
            if (F->ctl_ok && seq_ok(F->ctl_seq[0]) && seq_ok(F->ctl_seq[1])) { w32(e + 0x164, (uint32_t)(int32_t)F->ctl_seq[0]); w32(e + 0x168, (uint32_t)(int32_t)F->ctl_seq[1]); }
            w32(e + 0xe8, 0xffffffffu); w32(e + 0xec, 0xffffffffu);
            e[0xfc] = 1;                                                /* op +0x94 dirty: no NCI written (as every op saved here) */
            if (p->lf_src <= 0) w64(e + 0x1210, 0);                     /* op +0x11a8: the defaults file's holder idn names nothing here */
            /* the TP counts as the stored Finish ops hold them (millturn.mcam_8 op 4: one chain of 6 entities -> op +0x88 = 7 records, op +0x8c = 1
               chain, op +0xd4 = 6; record +0xf0 / +0xf4 / +0xf8 = 7 / 1 / 1; validate_toolpath's recount, formats/align_geo.md 1.3) */
            int ntp = 0; for (int c = 0; c < op->nchains; c++) ntp += 1 + op->chains[c].n;
            w32(e + 0x68 + 0x88, (uint32_t)ntp); w32(e + 0x68 + 0x8c, (uint32_t)op->nchains); w32(e + 0x68 + 0xd4, (uint32_t)(ntp - op->nchains));
            w32(e + 0xf0, (uint32_t)ntp); w32(e + 0xf4, (uint32_t)op->nchains); w32(e + 0xf8, (uint32_t)op->nchains);
            op_groups(e, F, p, my_group, my_mgroup);
            LATHE_LB();
            LATHE_NCIQ();
            put(&opb, r, 4 + LFN_REC);
            if (cap) { cap->recn[k] = LFN_REC; cap->rec[k] = xmalloc(LFN_REC); memcpy(cap->rec[k], e, LFN_REC); }
            free(r);
            /* the chains: a kind 6 header + one kind 7 record per entity, as chained (the layout the mill ops' chains are written with, below) */
            for (int c = 0; c < op->nchains; c++) {
                const Chain *ch = &op->chains[c];
                int64_t chn_eptr = next_eptr; next_eptr += 0x400;
                uint8_t hr[4 + 0x388]; memset(hr, 0, sizeof hr); w32(hr, 0x388);
                uint8_t *hh = hr + 4;
                head(hh, 0x4000, 1, 2, 0x9f, 1, chn_eptr, now, next_idn++, major, minor, 0);
                w32(hh + 0x68, (uint32_t)op_id); w64(hh + 0x80, (uint64_t)next_eptr); w64(hh + 0x88, (uint64_t)op_eptr);
                w16(hh + 0x90, 6); w32(hh + 0x98, (uint32_t)(c + 1)); w32(hh + 0x9c, (uint32_t)ch->n); hh[0xa1] = (uint8_t)ch->closed;
                if (ch->name[0]) snprintf((char *)hh + 0xa4, 0x29, "%s", ch->name); else snprintf((char *)hh + 0xa4, 0x20, "Chain %d", c + 1);
                put(&tpb, hr, sizeof hr);
                for (int j = 0; j < ch->n; j++) {
                    const Ent *en = &F->ents[ch->ent[j]];
                    uint8_t br[4 + 0x388]; memset(br, 0, sizeof br); w32(br, 0x388);
                    uint8_t *b = br + 4;
                    head(b, 0x4000, 1, 2, 0x9f, 1, next_eptr, now, next_idn++, major, minor, 1); next_eptr += 0x400;
                    w32(b + 0x68, (uint32_t)op_id); w32(b + 0x6c, (uint32_t)en->idn); w32(b + 0x70, (uint32_t)en->ctime);
                    w32(b + 0x74, en->cls); w32(b + 0x78, en->cls); w64(b + 0x80, (uint64_t)en->eptr); w64(b + 0x88, (uint64_t)op_eptr);
                    w16(b + 0x90, 7); w32(b + 0x98, (uint32_t)(c + 1)); w32(b + 0x9c, (uint32_t)(j + 1)); w64(b + 0xa0, (uint64_t)chn_eptr);
                    b[0xa8] = (uint8_t)ch->rev[j];
                    put(&tpb, br, sizeof br);
                    refs = xrealloc(refs, sizeof(int32_t) * (nref + 1)); refs[nref++] = en->idn;
                }
            }
            if (cap && cap->tp && tpb.n > tp0) { cap->tpn[k] = (uint32_t)(tpb.n - tp0); cap->tp[k] = xmalloc(cap->tpn[k]); memcpy(cap->tp[k], tpb.b + tp0, cap->tpn[k]); }
            added++;
            continue;
        }
        if (p->type == CAM_LFACE && p->lf_new && p->file_op_id <= 0) {   /* a new Lathe Face (lathe_newop.c, formats/lathe.md 8.6) */
            uint8_t *lr = NULL; char we[300] = ""; double fp[2][3];
            if (!lfn_record(F, p, &lr, we, sizeof we) || !cam_lface_points(F, op, fp, we, sizeof we)) {
                free(lr); skipped++; NOTE("%s%s (%s)", notes[0] ? "; " : "", cam_op_label(op), we); continue; }
            uint8_t *r = xmalloc(4 + LFN_REC); w32(r, LFN_REC); memcpy(r + 4, lr, LFN_REC); free(lr);
            uint8_t *e = r + 4;
            int32_t op_id = next_op++, op_idn = next_idn++; int64_t op_eptr = next_eptr; next_eptr += 0x3000;
            w64(e + 0x20, (uint64_t)op_eptr); w32(e + 0x30, (uint32_t)now); w32(e + 0x34, (uint32_t)op_idn);
            e[0x48] = (uint8_t)major; e[0x49] = (uint8_t)minor; memcpy(e + 0x4b, g_vstamp + 3, 4);
            w32(e + 0x68, (uint32_t)op_id);
            memset(e + 0x6e, 0, 0x78); snprintf((char *)e + 0x6e, 0x78, "%s", op->name);
            w16(e + 0xe6, (uint16_t)(++maxseq));
            if (F->grp_rec) w32(e + 0x160, (uint32_t)F->grp_prog);   /* OMsetOperationToMachine (as the mill ops above) */
            if (F->ctl_ok && seq_ok(F->ctl_seq[0]) && seq_ok(F->ctl_seq[1])) { w32(e + 0x164, (uint32_t)(int32_t)F->ctl_seq[0]); w32(e + 0x168, (uint32_t)(int32_t)F->ctl_seq[1]); }
            w32(e + 0xe8, 0xffffffffu); w32(e + 0xec, 0xffffffffu);
            e[0xfc] = 1;                                                /* op +0x94 dirty (GetFaceBoundaryFromStock sets it for new points) */
            w64(e + 0x1210, 0);                                         /* op +0x11a8: the defaults file's holder idn names nothing here */
            /* GetFaceBoundaryFromStock: op +0x88 = op +0xd4 = 2 (two point associations), op +0xb68 = 1 */
            w32(e + 0x68 + 0x88, 2); w32(e + 0x68 + 0xd4, 2); e[0x68 + 0xb68] = 1;
            w32(e + 0xf0, 2); w32(e + 0xf4, 0); w32(e + 0xf8, 0);      /* tp count 2, no chains */
            /* the machine group: the base's (my_mgroup) and its toolpath group (as the ops above) */
            op_groups(e, F, p, my_group, my_mgroup);
            LATHE_LB();
            LATHE_NCIQ();
            put(&opb, r, 4 + LFN_REC);
            if (cap) { cap->recn[k] = LFN_REC; cap->rec[k] = xmalloc(LFN_REC); memcpy(cap->rec[k], e, LFN_REC); }
            free(r);
            /* the two face points: point entities (create_point_ent, in_assoc_mode) + TP kind 1 records 'P' (init_tp_ent(.., 1, 1, 'P'),
               store_ent_assoc) - as millturn.mcam_8 op 1's (measured: P_ID 0x80 records, TP name "unnamed drill point") */
            for (int q = 0; q < 2; q++) {
                int32_t pidn = next_idn++; int64_t pep = next_eptr; next_eptr += 0x200;
                uint8_t pr[4 + 0x80]; memset(pr, 0, sizeof pr); w32(pr, 0x80); uint8_t *pe = pr + 4;
                head(pe, 1, 0, 0, 1, 1, pep, now, pidn, major, minor, 1);
                wd(pe + 0x68, fp[q][0]); wd(pe + 0x70, fp[q][1]); wd(pe + 0x78, fp[q][2]);
                put(&geob, pr, sizeof pr); newgeo++;
                uint8_t tr[4 + 0x388]; memset(tr, 0, sizeof tr); w32(tr, 0x388);
                uint8_t *t = tr + 4;
                head(t, 0x4000, 1, 2, 0x9f, 1, next_eptr, now, next_idn++, major, minor, 1); next_eptr += 0x400;
                w32(t + 0x68, (uint32_t)op_id); w32(t + 0x6c, (uint32_t)pidn); w32(t + 0xc8, (uint32_t)pidn);
                w32(t + 0x70, (uint32_t)now); w32(t + 0x74, 1); w32(t + 0x78, 1);
                w64(t + 0x80, (uint64_t)pep); w64(t + 0xd0, (uint64_t)pep); w64(t + 0x88, (uint64_t)op_eptr);
                w16(t + 0x90, 1);
                wd(t + 0x98, fp[q][0]); wd(t + 0xa0, fp[q][1]); wd(t + 0xa8, fp[q][2]);
                t[0xb0] = 'P';
                wd(t + 0xd8, -1e38); wd(t + 0xe0, 1e38); wd(t + 0x140, -1e38); wd(t + 0x148, -1e38); wd(t + 0x150, -1e38); wd(t + 0x158, -1e38);
                snprintf((char *)t + 0x116, 0x20, "unnamed drill point");
                put(&tpb, tr, sizeof tr);
                refs = xrealloc(refs, sizeof(int32_t) * (nref + 1)); refs[nref++] = pidn;
            }
            if (cap && cap->tp && tpb.n > tp0) { cap->tpn[k] = (uint32_t)(tpb.n - tp0); cap->tp[k] = xmalloc(cap->tpn[k]); memcpy(cap->tp[k], tpb.b + tp0, cap->tpn[k]); }
            added++;
            continue;
        }
        if (op->fbm && op->fbm->state == 0) {   /* a new FBM Drill: its parent op (opcode 0x88) goes before its first child (formats/fbm_probe_stock_plan.md 1.9) */
            struct FbmOp *fb = op->fbm; fb->state = -1; RefEnt re; CamRef cr; memset(&cr, 0, sizeof cr); cr.cls = TP_ECLS_SOLID; cr.index = fb->solid;
            int lnk = 0, oid = 0; char wf[300] = "";
            int made_ok = !fb->made_id; for (int q = 0; q < F->nops && !made_ok; q++) made_ok = F->ops[q].made && F->ops[q].id == fb->made_id;
            if (!made_ok) snprintf(wf, sizeof wf, "its parent operation was deleted - the drill operations are not saved without it");
            else if (y18) snprintf(wf, sizeof wf, "only for a Mastercam 2017 part");   /* (a capture, nci_write's nciw_view, goes on: the children's OP_ID and
                                                    TP records name the parent by fb->id / fb->idn / fb->link set below; nothing is written - core_ui post_ops'
                                                    LinuxCNC post of FBM children made here, 2026-12-11) */
            else if (nnewsld >= 64) snprintf(wf, sizeof wf, "more than 64 new solid references in one save (a limit here)");
            else if (ref_entity(&m, F, &cr, &re, wf, sizeof wf) && (fb->file_id > 0 ? (lnk = fb->file_link) > 0 || (snprintf(wf, sizeof wf, "the stored operation has no solid-history link"), 0)
                                                                    : sld_new_link(&F->solids[fb->solid], fb->solid, newsld, nnewsld, &lnk, &oid, wf, sizeof wf))) {
                /* a regenerated parent (fbm_op_regen): FUN_1800b80c0 with the op existing rewrites the op's record and TP records (old children:
                   FUN_180113bd0, the NCI section and TP records: FUN_180118e10; formats/fbm_probe_stock_plan.md 1.11); the history op: UpdateSolidOperation
                   FUN_1800c7360 (mm l.139764, param_4 = 0 at BnciFbmDrill's call @1800a099f) with the op existing -> sld_detect_drill_begin_edit / _end_edit:
                   the op's holes and detection parameters (record +0x1368) written anew (fbm_sldop_rewrite, formats/fbm_probe_stock_plan.md 1.14) */
                int hbad = 0;
                if (fb->file_id > 0 && fb->sldrw) {
                    const Solid *so = &F->solids[fb->solid]; char we[200] = ""; hbad = 1;
                    if (fbm_hist[fb->solid]) snprintf(wf, sizeof wf, "two regenerated FBM Drill operations on one solid in one save (a limit here)");
                    else if (!so->ops_raw || !so->hist_ok) snprintf(wf, sizeof wf, "its solid's history (ops block) is not readable here");
                    else {
                        int *ty = xmalloc(sizeof(int) * (size_t)(so->nops + 1)); size_t *of = xmalloc(sizeof(size_t) * 3 * (size_t)(so->nops + 1)), *sz = of + so->nops + 1, *bn = sz + so->nops + 1;
                        for (int k = 0; k < so->nops; k++) { ty[k] = so->ops[k].type; of[k] = so->ops[k].off; sz[k] = so->ops[k].size; bn[k] = so->ops[k].base_n; }
                        if (!fb->sldrw(so->ops_raw, so->ops_n, so->nops, ty, of, sz, bn, lnk, fb->rec + 0x1368, fb->hole, fb->nhole, &fbm_hist[fb->solid], &fbm_hist_n[fb->solid], we, sizeof we))
                            snprintf(wf, sizeof wf, "%s", we);
                        else hbad = 0;
                        free(ty); free(of);
                    }
                }
                if (!hbad) {
                if (!fb->file_id) { NewSldTp *nt = &newsld[nnewsld++]; memset(nt, 0, sizeof *nt); nt->solid = fb->solid; nt->link = lnk; nt->op_id = oid; nt->fbm = fb; }
                fb->state = 1; fb->link = lnk; fb->idn = re.idn; fb->ctime = re.ctime; fb->sptr = re.eptr; fb->scls = re.cls; fb->nwritten = 0;
                uint8_t *r = xmalloc(4 + fb->recn), *e = r + 4; w32(r, fb->recn); memcpy(e, fb->rec, fb->recn);
                if (fb->file_id > 0) { fb->id = fb->file_id; fb->eptr = rd64(e + 0x20); if (!cap) w16(e + 0xe6, (uint16_t)fb->seq0); }   /* rewritten in place: its id, eptr, sequence (seq0: the stored one, moved
                                                                                                  down only by an earlier regenerated parent's children, above), groups, planes kept */
                else {
                fb->id = fb->made_id > 0 ? fb->made_id : next_op++; fb->eptr = next_eptr; next_eptr += 0x3000;   /* a parent made in the app: the id its tree entry has */
                w64(e + 0x20, (uint64_t)fb->eptr); w32(e + 0x30, (uint32_t)now); w32(e + 0x34, (uint32_t)next_idn++);
                e[0x48] = (uint8_t)major; e[0x49] = (uint8_t)minor; memcpy(e + 0x4b, g_vstamp + 3, 4);
                w32(e + 0x68, (uint32_t)fb->id); w16(e + 0xe6, (uint16_t)(++maxseq)); w32(e + 0xe8, 0xffffffffu); w32(e + 0xec, 0xffffffffu);
                if (F->grp_rec) w32(e + 0x160, (uint32_t)F->grp_prog);
                if (F->ctl_ok && seq_ok(F->ctl_seq[0]) && seq_ok(F->ctl_seq[1])) { w32(e + 0x164, (uint32_t)(int32_t)F->ctl_seq[0]); w32(e + 0x168, (uint32_t)(int32_t)F->ctl_seq[1]); }
                }
                e[0xfc] = 1; e[0xff] = 0; w16(e + 0x2f2, 0); e[0x2f3] = 1; w64(e + 0xf4, 0); w64(e + 0x1210, 0);   /* add_opid_op @1800d69a0: saved dirty */
                w32(e + 0x1228, (uint32_t)lnk); w64(e + 0x1230, (uint64_t)re.eptr); w32(e + 0x1e88, (uint32_t)re.idn); e[0x150] = 1; e[0x151] = 1;   /* FUN_1800b80c0; store_ent_assoc */
                if (fb->file_id > 0) { if (my_group < 0 && p->mg_tp <= 0) { my_group = (int32_t)rd32(e + 0x2f4); my_mgroup = (int32_t)rd32(e + 0x5bc); } }
                else {
                cam_planes_to_record(e, p);
                if (my_group >= 0 || p->mg_tp > 0) op_groups(e, F, p, my_group, my_mgroup);
                else { my_group = (int32_t)rd32(e + 0x2f4); my_mgroup = (int32_t)rd32(e + 0x5bc); }
                /* record +0x158: store_ent_assoc zeroed it (decomp/mccore_tooladd.c l.7434), edit_operation's FUN_1800b7230 counted the dialog's OK
                   (fbm_edit_count, called by fbm_new_op / cam_cli fbm-op): the record's own value */
                }
                /* GroupOperations' group (mcam_fbm_group): FUN_180113010 -> FUN_180117730 rewrites the parent with record +0x2f4 = it */
                if (fb->grp > 0) { w32(e + 0x2f4, (uint32_t)fb->grp); w32(e + 0x5bc, (uint32_t)fb->mgrp); }
                fb->at = opb.n; put(&opb, r, 4 + (size_t)fb->recn); free(r);
                }
            }
            if (fb->state < 0) NOTE("%sFBM Drill: %s", notes[0] ? "; " : "", wf[0] ? wf : "its solid cannot be named");
        }
        if (op->fbm && op->fbm->state < 0) { skipped++; continue; }   /* no plain Drill ops without their parent */
        int style, opcode = save_opcode_for(p, &style), tmpl = -1, pts = uses_points(p->type), is3d = is_3d_type(p->type);
        const McwFile *tf = &m;
        if (opcode && p->file_op_id > 0)                               /* an edited Mastercam op: its own record */
            for (int i = 0; i < m.nseg && tmpl < 0; i++) if (m.seg[i].kind == SEG_ENT && m.seg[i].cls == 0x4000 && m.seg[i].sub == 1 && (is3d ? m.seg[i].len >= 4 + 0x2938 + op8 : m.seg[i].len == 4 + 0x2938 + op8) && (int32_t)rd32(m.d + m.seg[i].off + 4 + 0x68) == p->file_op_id) tmpl = i;   /* op8: a 2018 record, 8 bytes longer (narrowed below) */   /* full OP_ID only: fields up to +0x1588 are written below; a 3D op with its variable tail (find_op) */
        /* DT-4 (user decision 2026-12-06, formats/default_tool.md 7): a new op InitOperation copied from a stored op (list_op_get_prev,
           decomp/mccore_ops.c l.330-336 / l.553-1386: the whole op, core_ui cui_ops.c prev_op_copy) starts from that op's record, as an
           edited op does from its own - but written as a new op (keep_seq 0: new id, comment, place, planes, holder) with InitOperation's
           resets (from_src, below). A 2D op's full record only, of the op's opcode (a Tab Cutoff op: of the contour it was made from) */
        int from_src = 0;
        /* TMUI-5: a stored point op whose type the Toolpath Type page changed (core_ui pp_change_type = ChangeOperationType, mccore 0x180909ab0:
           init_operation(new opcode) - a new op of the new type -, then the old op's id, tool info block, holder block, NC name and geometry
           (list_op_copy(old, new, 4)), list_op_move to the old op's place): the new type's base as for a new op, those fields from its own record (below) */
        int retype = -1;
        if (tmpl >= 0 && pts && !is3d && (int16_t)rd16(m.d + m.seg[tmpl].off + 4 + 0x6c) != opcode) { retype = tmpl; tmpl = -1; }
        if (opcode && tmpl < 0 && (p->file_op_id <= 0 || retype >= 0) && p->src_op_id > 0)   /* (a 3D op: only a pasted / dropped copy, list_op_copy - the whole record) */
            for (int i = 0; i < m.nseg && tmpl < 0; i++) if (m.seg[i].kind == SEG_ENT && m.seg[i].cls == 0x4000 && m.seg[i].sub == 1 && (is3d ? m.seg[i].len >= 4 + 0x2938 + op8 : m.seg[i].len == 4 + 0x2938 + op8)
                && (int32_t)rd32(m.d + m.seg[i].off + 4 + 0x68) == p->src_op_id && (int16_t)rd16(m.d + m.seg[i].off + 4 + 0x6c) == (opcode == 0x82 ? 1 : opcode)) { tmpl = i; from_src = 1; }
        if (opcode && tmpl < 0 && dlib) { tmpl = find_op(dlib, opcode, opcode == 134 && p->hst_base > 0 ? p->hst_base - 1 : style); if (tmpl >= 0) tf = dlib; }
        if (opcode == 0x82 && tmpl < 0 && dlib) { tmpl = find_op(dlib, 1, -1); if (tmpl >= 0) tf = dlib; }   /* FUN_180044170: a contour op (InitOperation(1)) given opcode 0x82 */
        int nitems = pts ? op->nholes + (p->sub_on ? p->sub_n : op->nopref) : op->nchains;   /* a point op's kind 0x17 references are its items too (add_opid_op) */
        /* chains picked on a solid (Chaining dialog Solids mode): Mastercam keeps them as an SldToolPOp in the solid's
           history (Parasolid tags of the picked edges / faces / loops, formats/mcam.md "Solid chains") - NOT DECODED for
           writing, so such an operation is not exported */
        int sldc = 0; for (int c = 0; c < op->nchains; c++) if (op->chains[c].sld) sldc = 1;
        /* POST-NEXT 2 (ours): a capture (nci_write's nciw_view: the records a post reads - views, work offsets, parameters) goes on
           without the chain records; the file save still leaves such an op out */
        if (sldc && !cap) { skipped++; NOTE("%s%s (chains picked on a solid are not exported)", notes[0] ? "; " : "", cam_op_label(op)); continue; }
        /* a 3D op's drive / check references (stage S6, formats/surface_selection.md 2.1 / 2.2): its CamRef list (picked here) as new kind 4
           records; a stored op edited here whose references were not changed (no list: they are its TP kind 4 records, cam_refs_from_tp)
           keeps its own records - Mastercam's parameter edit (edit_operation) leaves them alone, as the tab / point records below */
        int nk4 = 0, nk4copy = 0, anysolidref = 0, nnw3 = 0; RefEnt *re3 = NULL; int *lk3 = NULL; NewSldTp nw3[64]; char why3[300] = "";
        if (is3d && opcode) {
            /* a Mastercam 2018 part (formats/mcam_2018.md 3): the record is converted by mcam_op_rec_2018 - measured for records without a variable
               tail, opcode 10's tail (the same bytes) and opcode 0x84's (its path string without the NUL); another opcode's tail: NOT DECODED */
            uint32_t tfix = 4 + 0x2938 + (tf == &m ? op8 : 0);
            int tcode = tmpl >= 0 ? rd16(tf->d + tf->seg[tmpl].off + 4 + 0x6c) : 0;
            if (y18 && !cap && tmpl >= 0 && tf->seg[tmpl].len > tfix && tcode != 10 && tcode != 0x84)
                snprintf(why3, sizeof why3, "a Mastercam 2018 part: the 2018 layout of the variable tail of a 3D operation of opcode %d is NOT DECODED (formats/mcam_2018.md 3)", tcode);
            if (!why3[0] && op->nref) {
                re3 = xcalloc((size_t)op->nref, sizeof *re3); lk3 = xcalloc((size_t)op->nref, sizeof *lk3);
                for (int q = 0; q < op->nref && !why3[0]; q++) {
                    const CamRef *cr = &op->ref[q];
                    CamRef crm;
                    if (cr->cls == TP_ECLS_SOLID && !cr->sbody && cr->link > 0 && cr->index >= 0 && cr->index < F->nsolids && F->solids[cr->index].deleted && sldtoolp_moved) {
                        /* a Model Prep step of this session replaced the solid: its SldToolPOp is on the brick with its link (TPR-7), as for the part's own
                           TP records (tp_repoint). Before 2026-12-17 a copied / edited op was written naming the solid that is no longer in the part */
                        int bk = -1, wh, bt, *fm = NULL, *tm = NULL, nfm;
                        if (sldtoolp_moved(F, cr->index, cr->link, &bk, &wh, &bt, &fm, &tm, &nfm) == 1 && bk >= 0 && bk < F->nsolids) { crm = *cr; crm.index = bk; cr = &crm; }
                        free(fm); free(tm);
                    }
                    if (cr->cls == TP_ECLS_SOLID && cr->sbody > 0) {
                        /* SS-4 (formats/solid_delete.md 14): a solid made in this session, written by this save (F->sldnew[body], cui_sldsave.c). As for
                           a part solid picked here (below): tp_surf_list's kind 4 record names the solid (its idn / eptr / creation stamp) and
                           sld_assign_toolp gives it a new whole-body SldToolPOp (FUN_1800b8880) at the end of its history, link = the highest
                           link of its ops (FUN_18026a080: none in a new history) + 1. The solid's eptr / idn are given here, before its record */
                        int b = cr->sbody - 1; SldNew *sn = b < F->nsldnew ? &F->sldnew[b] : NULL;
                        if (!sn || sn->hidden || sn->why[0] || !sn->body || !sn->nops) { snprintf(why3, sizeof why3, "its solid made here (body %d) is not written to the part%s%s", b + 1, sn && sn->why[0] ? ": " : "", sn ? sn->why : ""); break; }
                        /* N13-6 (formats/surface_selection.md 7.8): picked faces go into the SldToolPOp's face list - per face (pick order) the id of
                           the McEptr record naming it in the written history (SldNew.fid) and its box centre, the type per face; a face entry -1 =
                           the body picked whole too (+0x90, +0x148). Written by sldtoolp_write (the corpus' 30 SldToolPOps rewrite identically) */
                        int nfq = 0, whole = 1, btype = (int)(cr->flags & 0x24);
                        for (int d = 0; d < op->nrface; d++) if (op->rface[d].ref == q) { if (op->rface[d].face < 0) btype = op->rface[d].type; else nfq++; }
                        if (nfq) { whole = 0; for (int d = 0; d < op->nrface; d++) if (op->rface[d].ref == q && op->rface[d].face < 0) whole = 1; }
                        uint64_t *fids = xcalloc((size_t)nfq + 1, 8); double *fpts = xcalloc(3 * (size_t)nfq + 1, 8); int *fty = xcalloc((size_t)nfq + 1, sizeof(int)); int nf2 = 0;
                        for (int d = 0; d < op->nrface && !why3[0]; d++) if (op->rface[d].ref == q && op->rface[d].face >= 0) {
                            int fc = op->rface[d].face;
                            if (fc >= sn->nfid || !sn->fid || !sn->fid[fc]) { snprintf(why3, sizeof why3, "face %d of its solid made here (body %d) has no McEptr record in the written history", fc, b + 1); break; }
                            fids[nf2] = sn->fid[fc]; memcpy(fpts + 3 * nf2, sn->fpt[fc], 24); fty[nf2] = op->rface[d].type & 0x24; nf2++;
                        }
                        if (why3[0]) { free(fids); free(fpts); free(fty); break; }
                        if (!sn->S) { sn->S = next_eptr; next_eptr += 0x400; }
                        if (!sn->idn_pre) sn->idn_pre = next_idn++;
                        SldOp *no = realloc(sn->ops, sizeof(SldOp) * (size_t)(sn->nops + 1)); if (!no) { snprintf(why3, sizeof why3, "out of memory"); free(fids); free(fpts); free(fty); break; }
                        sn->ops = no; SldOp *o = &sn->ops[sn->nops]; memset(o, 0, sizeof *o);
                        sn->ntp++;
                        o->type = 0x18; o->cls = SLD_CLS_RAW; o->nraw = sldtoolp_write(NULL, 0, 0, 0, NULL, 0, 0, 0, nf2, NULL, NULL, NULL); o->raw = xmalloc(o->nraw);
                        sldtoolp_write(o->raw, sn->S, sn->nops, major >= 0x13 ? 0x1c : 0x1a, NULL, sn->ntp, whole, whole ? btype : 0, nf2, fids, fpts, fty);   /* op id = the history position */
                        free(fids); free(fpts); free(fty);
                        sn->nops++;
                        memset(&re3[q], 0, sizeof re3[q]); re3[q].cls = TP_ECLS_SOLID; re3[q].idn = sn->idn_pre; re3[q].eptr = sn->S; re3[q].ctime = now; re3[q].seg = -1;
                        lk3[q] = sn->ntp; anysolidref = 1;
                        continue;
                    }
                    if (cr->cls == TP_ECLS_SOLID && !cr->sbody && cr->index >= 0 && cr->index < F->nsolids && F->solids[cr->index].brep && !F->solids[cr->index].deleted) {
                        /* TPR-5 (formats/model_prep_toolpaths.md 6): a brick of this session (an import, a Model Prep result: F.solids[].brep), written by this save
                           (F->sldnew, cui_sldsave.c add_imported). Its own SldToolPOp kept with its link (FUN_180268570 param_4 1: moved there) - or, picked here,
                           a new one at the end of its history as for a solid made here (SS-4 above: sld_assign_toolp, link = FUN_18026a080 + 1) with the picked
                           faces' ids = the brick's face records (filled once they are numbered, the solids section below) */
                        SldNew *sn = NULL; for (int u = 0; u < F->nsldnew; u++) if (F->sldnew[u].solid_idx == cr->index + 1) sn = &F->sldnew[u];
                        if (!sn || sn->hidden || sn->why[0] || !sn->body || !sn->nops) { snprintf(why3, sizeof why3, "its solid (%d) is not written to the part%s%s", cr->index, sn && sn->why[0] ? ": " : "", sn ? sn->why : ""); break; }
                        if (!sn->S) { sn->S = next_eptr; next_eptr += 0x400; }
                        if (!sn->idn_pre) sn->idn_pre = next_idn++;
                        int lk = 0, mx = 0;
                        for (int o = 0; o < sn->nops; o++) if (sn->ops[o].tp_eptr_off || sn->ops[o].tp_link) { if (sn->ops[o].tp_link > mx) mx = sn->ops[o].tp_link; if (cr->link > 0 && sn->ops[o].tp_link == cr->link) lk = cr->link; }
                        if (cr->link > 0 && !lk) { snprintf(why3, sizeof why3, "its solid's toolpath op (link %d) is not in the brick's history", cr->link); break; }
                        if (lk && p->file_op_id <= 0)   /* a copy: its own SldToolPOp, as for a part solid (sld_copy_link) */
                            for (int o = 0; o < sn->nops; o++) if (sn->ops[o].tp_opid_off && sn->ops[o].tp_link == lk) {
                                SldOp c = sn->ops[o]; SldTpHead h; size_t k_ = (size_t)c.tp_ns + 1;
                                if (c.nraw < c.tp_ver_off + 4 || sldtoolp_slots(c.raw, c.nraw, c.tp_opid_off + 0x0e, (int)rd32(c.raw + c.tp_ver_off), NULL, 0, &h) < 0) break;
                                SldOp *no = realloc(sn->ops, sizeof(SldOp) * (size_t)(sn->nops + 1)); if (!no) break;
                                sn->ops = no;
#define DUP(f, s) if (c.f) { void *d_ = xmalloc(s); memcpy(d_, c.f, s); c.f = d_; }
                                DUP(raw, c.nraw) DUP(tp_id_off, k_ * sizeof(size_t)) DUP(tp_pt_off, k_ * sizeof(size_t)) DUP(tp_kind, k_ * sizeof(int)) DUP(tp_ent, k_ * sizeof(int))
#undef DUP
                                w32(c.raw + h.link_off, (uint32_t)(mx + 1)); c.tp_link = lk = mx + 1;
                                memmove(&sn->ops[o + 2], &sn->ops[o + 1], sizeof(SldOp) * (size_t)(sn->nops - o - 1)); sn->ops[o + 1] = c; sn->nops++; sn->ntp++;
                                break;
                            }
                        if (!lk) {
                            int nfq = 0, whole = 1, btype = (int)(cr->flags & 0x24);
                            for (int d = 0; d < op->nrface; d++) if (op->rface[d].ref == q) { if (op->rface[d].face < 0) btype = op->rface[d].type; else nfq++; }
                            if (nfq) { whole = 0; for (int d = 0; d < op->nrface; d++) if (op->rface[d].ref == q && op->rface[d].face < 0) whole = 1; }
                            SldOp *no = realloc(sn->ops, sizeof(SldOp) * (size_t)(sn->nops + 1)); if (!no) { snprintf(why3, sizeof why3, "out of memory"); break; }
                            sn->ops = no; SldOp *o = &sn->ops[sn->nops]; memset(o, 0, sizeof *o);
                            uint64_t *fids = xcalloc((size_t)nfq + 1, 8); double *fpts = xcalloc(3 * (size_t)nfq + 1, 8); int *fty = xcalloc((size_t)nfq + 1, sizeof(int)); int nf2 = 0;
                            o->tp_ent = xcalloc((size_t)nfq + 1, sizeof(int)); o->tp_kind = xcalloc((size_t)nfq + 1, sizeof(int));
                            for (int d = 0; d < op->nrface; d++) if (op->rface[d].ref == q && op->rface[d].face >= 0) { fty[nf2] = op->rface[d].type & 0x24; o->tp_ent[nf2] = op->rface[d].face; nf2++; }
                            lk = mx + 1;
                            o->type = 0x18; o->cls = SLD_CLS_RAW; o->nraw = sldtoolp_write(NULL, 0, 0, 0, NULL, 0, 0, 0, nf2, NULL, NULL, NULL); o->raw = xmalloc(o->nraw);
                            sldtoolp_write(o->raw, sn->S, sn->nops, major >= 0x13 ? 0x1c : 0x1a, NULL, lk, whole, whole ? btype : 0, nf2, fids, fpts, fty);
                            free(fids); free(fpts); free(fty);
                            SldTpSlot sl[1]; SldTpHead h; sldtoolp_slots(o->raw, o->nraw, 0x2d, major >= 0x13 ? 0x1c : 0x1a, sl, 0, &h);
                            o->tp_eptr_off = h.eptr_off; o->tp_opid_off = h.opid_off; o->tp_ver_off = 0x27; o->tp_link = lk; o->tp_ns = nf2;
                            o->tp_id_off = xcalloc((size_t)nf2 + 1, sizeof(size_t)); o->tp_pt_off = xcalloc((size_t)nf2 + 1, sizeof(size_t));
                            for (int f = 0; f < nf2; f++) { o->tp_id_off[f] = 0x2e + 4 + 8 * (size_t)f; o->tp_pt_off[f] = 0x2e + 4 + 8 * (size_t)nf2 + 0x18 * (size_t)f; }
                            sn->nops++; sn->ntp++;
                        }
                        memset(&re3[q], 0, sizeof re3[q]); re3[q].cls = TP_ECLS_SOLID; re3[q].idn = sn->idn_pre; re3[q].eptr = sn->S; re3[q].ctime = now; re3[q].seg = -1;
                        lk3[q] = lk; anysolidref = 1;
                        continue;
                    }
                    if (!ref_entity(&m, F, cr, &re3[q], why3, sizeof why3)) break;
                    lk3[q] = cr->link;
                    if (cr->cls != TP_ECLS_SOLID) continue;
                    anysolidref = 1;
                    const Solid *so = cr->index >= 0 && cr->index < F->nsolids ? &F->solids[cr->index] : sldtoolp_solid_by_idn(F, re3[q].idn);
                    if (!so) { snprintf(why3, sizeof why3, "solid %d is not in the part", re3[q].idn); break; }
                    int si = (int)(so - F->solids);
                    if (cr->link > 0) {                                /* its SldToolPOp is in the solid's history (kept as stored) */
                        SldToolP t; char e_[128] = ""; int g = sldtoolp_get(so, cr->link, &t, e_);
                        if (g <= 0) { snprintf(why3, sizeof why3, "solid %d has no toolpath op with link %d%s%s", re3[q].idn, cr->link, e_[0] ? ": " : "", e_); break; }
                        sldtoolp_free(&t);
                        if (p->file_op_id <= 0 && nnw3 < 64 && nnewsld + nnw3 < 64) {   /* a copy: its own SldToolPOp */
                            NewSldTp all[128]; int na = 0;
                            for (int u = 0; u < nnewsld; u++) all[na++] = newsld[u];
                            for (int u = 0; u < nnw3; u++) all[na++] = nw3[u];
                            int l = sld_copy_link(so, si, cr->link, all, na, &nw3[nnw3]); if (l) { lk3[q] = l; nnw3++; }
                        }
                        continue;
                    }
                    /* picked here: a whole body (a CamRef names a solid, no faces; single face picks need each face's McEptr id - NOT
                       DECODED, formats/surface_selection.md 7.4 / 7.7, decision N13-6) - a new SldToolPOp in its history */
                    int lnk, oid; char w_[220];
                    NewSldTp all[128]; int na = 0;
                    for (int u = 0; u < nnewsld && na < 64; u++) all[na++] = newsld[u];
                    for (int u = 0; u < nnw3 && na < 128; u++) all[na++] = nw3[u];
                    if (nnw3 >= 64 || nnewsld + nnw3 >= 64) { snprintf(why3, sizeof why3, "more than 64 new solid references in one save (a limit here)"); break; }
                    if (!sld_new_link(so, si, all, na, &lnk, &oid, w_, sizeof w_)) { snprintf(why3, sizeof why3, "solid %d: %s", re3[q].idn, w_); break; }
                    nw3[nnw3].solid = si; nw3[nnw3].link = lnk; nw3[nnw3].type = (int)(cr->flags & 0x24); nw3[nnw3].op_id = oid;
                    nw3[nnw3].whole = 1; nw3[nnw3].nf = 0; nw3[nnw3].ids = NULL; nw3[nnw3].fbm = NULL; nw3[nnw3].copy_of = 0; nw3[nnw3].pts = NULL; nw3[nnw3].types = NULL;
                    {   /* SS-5 (formats/surface_selection.md 7.9): faces picked on this part solid - per face the record naming it (a unique name of the
                           replayed history, sld_pick_of_face) and its box centre; a face entry -1 = the body picked whole too */
                        int nfq = 0, wh = 0, bt = nw3[nnw3].type; for (int d = 0; d < op->nrface; d++) if (op->rface[d].ref == q) { if (op->rface[d].face < 0) { wh = 1; bt = op->rface[d].type & 0x24; } else nfq++; }
                        if (nfq) {
                            NewSldTp *nt = &nw3[nnw3]; nt->whole = wh; nt->type = wh ? bt : 0;
                            nt->ids = xcalloc((size_t)nfq, 8); nt->pts = xcalloc(3 * (size_t)nfq, 8); nt->types = xcalloc((size_t)nfq, sizeof(int));
                            for (int d = 0; d < op->nrface && !why3[0]; d++) if (op->rface[d].ref == q && op->rface[d].face >= 0) {
                                char w_[300] = ""; uint64_t id = sld_pick_of_face(F, so, op->rface[d].face, nt->pts + 3 * nt->nf, w_, sizeof w_);
                                if (!id) { snprintf(why3, sizeof why3, "solid %d face %d: %s", re3[q].idn, op->rface[d].face, w_); break; }
                                nt->ids[nt->nf] = id; nt->types[nt->nf] = op->rface[d].type & 0x24; nt->nf++;
                            }
                            if (why3[0]) { free(nt->ids); free(nt->pts); free(nt->types); break; }
                        }
                    }
                    nnw3++;
                    lk3[q] = lnk;
                }
                nk4 = op->nref;
            } else if (!why3[0] && p->file_op_id > 0) {
                for (int i = 0; i < m.nseg; i++) {
                    const McwSeg *sg = &m.seg[i];
                    if (sg->kind != SEG_ENT || sg->cls != 0x4000 || sg->sub != 2 || sg->len < 4 + 0x100) continue;
                    const uint8_t *t = m.d + sg->off + 4;
                    if ((int32_t)rd32(t + 0x68) != p->file_op_id || (int16_t)rd16(t + 0x90) != 4) continue;
                    int32_t ri = (int32_t)rd32(t + 0x6c);
                    for (int q = 0; q < F->nents && !why3[0]; q++) if (F->ents[q].idn == ri && !F->ents[q].type && !F->ents[q].created)
                        snprintf(why3, sizeof why3, "its drive / check entity %d was deleted", ri);
                    if (rd32(t + 0x78) == TP_ECLS_SOLID) anysolidref = 1;
                    nk4copy++;
                }
                nk4 = nk4copy;
            }
            nitems += nk4;
        }
        for (int d = 0; !why3[0] && d < op->nrface; d++)   /* SS-5: a part solid's faces are written above when the solid was picked here (link 0); a
                                                               stored op's own selection (link > 0) keeps its SldToolPOp - faces re-picked on it: NOT PORTED */
            if (op->rface[d].ref >= 0 && op->rface[d].ref < op->nref && !op->ref[op->rface[d].ref].sbody && op->ref[op->rface[d].ref].link > 0)
                snprintf(why3, sizeof why3, "faces re-picked on a solid whose stored toolpath selection is kept: NOT PORTED");
        if (why3[0]) { skipped++; NOTE("%s%s (NOT PORTED: %s)", notes[0] ? "; " : "", cam_op_label(op), why3); free(re3); free(lk3); continue; }
        if (!opcode || tmpl < 0 || (!nitems && p->type != CAM_FACE && p->type != CAM_MANUAL && !is3d)) {
            skipped++;
            NOTE("%s%s (%s)", notes[0] ? "; " : "", cam_op_label(op), !opcode ? "type not exported yet" : tmpl < 0 ? (dlib ? "no operation of this type in the defaults library" : (mcam_defaults_group_type() == 5 ? "no operation defaults library (config 2403)" : "no operation defaults library (config 2303)")) : "no chains / points");
            free(re3); free(lk3); continue;
        }
        for (int u = 0; u < nnw3; u++) newsld[nnewsld++] = nw3[u];
        /* TLEN: the template record's u32 + bytes in the 2017 layout - a 2018 base's own record narrowed (mcam_op_rec); the whole record is
           built in the 2017 layout and widened to the 2018 one after the loop (y18, formats/mcam_2018.md 3) */
        uint32_t tlen = (uint32_t)tf->seg[tmpl].len;
        uint8_t *r = xmalloc(tlen);
        if (tf == &m && y18) { tlen = 4 + mcam_op_rec(0x14, m.d + m.seg[tmpl].off + 4, tlen - 4, r + 4); w32(r, tlen - 4); }
        else memcpy(r, tf->d + tf->seg[tmpl].off, tlen);
        uint8_t *e = r + 4;
        int32_t op_id = next_op++, op_idn = next_idn++; int64_t op_eptr = next_eptr; next_eptr += 0x3000;
        /* the separate Tab Cutoff (FUN_180044170, decomp/mcmill_ctour.c l.4000-4004): the 0x82 op's opcode (+4 = record 0x6c) and op +0xd0 = record
           0x138 = its parent's op id (CDependentOperations::DetectChildOperationIDs finds the children by it); the parent is written before it */
        if (p->ct_uid > 0 && nuidmap < (int)(sizeof uidmap / sizeof uidmap[0])) { uidmap[nuidmap][0] = p->ct_uid; uidmap[nuidmap][1] = op_id; nuidmap++; }
        if (opcode == 0x82) { w16(e + 0x6c, 0x82); int32_t par = 0; for (int u = 0; u < nuidmap; u++) if (uidmap[u][0] == p->ct_parent_uid) par = uidmap[u][1];
                            if (p->ct_parent_uid < 0) par = -p->ct_parent_uid;   /* a stored parent (its record copied with its id) */
                            w32(e + 0x138, (uint32_t)par); }
        /* an edited child of a FBM Drill: its new id into the parent's child list (add_opid_op's records, TP kind 0x17: +0x98 the child's op id) */
        if (p->file_op_id > 0) for (int i = 0; i < m.nseg; i++) if (m.seg[i].kind == SEG_ENT && m.seg[i].cls == 0x4000 && m.seg[i].sub == 2 && m.seg[i].len >= 4 + 0x100) {
            uint8_t *t = m.d + m.seg[i].off + 4; uint32_t sh = m.seg[i].len >= 4 + 0x398 ? 0x10 : 0;
            if ((int16_t)rd16(t + 0x90) == 0x17 && (int32_t)rd32(t + 0x98 + sh) == p->file_op_id) w32(t + 0x98 + sh, (uint32_t)op_id); }
        w64(e + 0x20, (uint64_t)op_eptr); w32(e + 0x30, (uint32_t)now); w32(e + 0x34, (uint32_t)op_idn);
        e[0x48] = (uint8_t)major; e[0x49] = (uint8_t)minor; memcpy(e + 0x4b, g_vstamp + 3, 4);   /* the writer's stamp (head) */
        int keep_seq = p->file_op_id > 0 && tf == &m && (int32_t)rd32(e + 0x68) == p->file_op_id;
        /* B2: a new Multisurface Pocket (op 131) is computed from the default record with its pocket block un-shifted (user decision
           T-1, cam_fileop.c cam_default_op_record: 0x13c8.. moved up by 8 + the 1312 page's init forcing); the shipped template copied
           above still holds the shifted block, so the record the op was computed from is written (0x1300..0x165f) - else a reopened op
           reads other values at the code's offsets than it was made with */
        if (!keep_seq && !from_src && p->type == CAM_SRMPOCKET && tlen >= 4 + 0x1660) {
            uint32_t dn = 0; const uint8_t *dr = cam_default_op_record(CAM_SRMPOCKET, mcam_is_metric(F), &dn);
            if (dr && dn >= 0x1660) memcpy(e + 0x1300, dr + 0x1300, 0x1660 - 0x1300);
        }
        w32(e + 0x68, (uint32_t)op_id);
        memset(e + 0x6e, 0, 0x78);                                      /* comment: 0x6e .. 0xe5 (an edited op without one keeps none) */
        e[0x150] = p->post_off ? 1 : 0;                                  /* op +0xe8 "POSTING OFF" (CamParams.post_off) */
        if (!(keep_seq && !strcmp(op->name, cam_type_label(p->type)))) snprintf((char *)e + 0x6e, 0x78, "%s", op->name);
        if (!keep_seq && op->fbm && op->fbm->file_id > 0 && op->fbm->state >= 1 && !cap && !y18)   /* a regenerated FBM parent's new child: the places after it (above) */
            w16(e + 0xe6, (uint16_t)(op->fbm->seq0 + ++op->fbm->nseq));
        else if (!keep_seq) w16(e + 0xe6, (uint16_t)(++maxseq));     /* an edited op keeps its place in the tree */
        /* OMsetOperationToMachine (mastercam.dll @1803259d0, decomp/mastercam_opsettomachine.c), run by InitOperation
           (mccore_ops.c l.2437) for a new op: op +0xf8 = the machine group's +0x1178 (program #), op +0xfc = (int)StartSeqNum,
           op +0x100 = (int)SeqNumInc (the control's nc_output_ctrl +0 / +8, mdef_grpprops_accessors.c) = record +0x160 /
           +0x164 / +0x168; an edited Mastercam op keeps its own. Ours: written with the new op's record (Mastercam: when the op
           is created; the same values unless Program # was changed in between). No group / control read (a new part): the
           defaults library op's values stay. The post does not read them (nc_post.c numbers N100 step 2). */
        if (!keep_seq && F->grp_rec) w32(e + 0x160, (uint32_t)F->grp_prog);
        if (!keep_seq && F->ctl_ok && seq_ok(F->ctl_seq[0]) && seq_ok(F->ctl_seq[1])) { w32(e + 0x164, (uint32_t)(int32_t)F->ctl_seq[0]); w32(e + 0x168, (uint32_t)(int32_t)F->ctl_seq[1]); }
        w32(e + 0xe8, 0xffffffffu); w32(e + 0xec, 0xffffffffu);
        e[0xfc] = 1;                                                    /* dirty: Mastercam regenerates the toolpath */
        /* the op's planes: op_view x3 at record 0x5d8 Tplane / 0x688 Cplane / 0x738 WCS (cam2d.c cam_planes_to_record,
           formats/mcam_write.md 11). A new op: InitOperation (mccore 0x180046660, decomp/mccore_ops.c l.1770) replaces the
           defaults library op's views with the active planes (MastercamPlanes::InitOperationViewsToActivePlanes ->
           Plane::Convert: the plane's work offset, -1) and then sets an Automatic Tplane offset from
           MastercamPlanes::GetMatchingWorkOffset (BuildWorkOffsetMap - NOT DECODED; every new op of the user parts,
           Dynamic ones included, stores -1 although the defaults library's Dynamic ops hold 0): the op's own planes are
           written. An edited Mastercam op (its own record): rewritten only when its planes changed (the same bytes
           otherwise). */
        {
            CamParams st; memset(&st, 0, sizeof st);
            int same = keep_seq && cam_planes_from_record_f(F, e, (uint32_t)(tlen - 4), &st, NULL, 0)
                       && st.tplane == p->tplane && st.cplane == p->cplane && st.wcs == p->wcs
                       && !memcmp(st.torg, p->torg, sizeof st.torg) && !memcmp(st.corg, p->corg, sizeof st.corg) && !memcmp(st.worg, p->worg, sizeof st.worg)
                       && st.wofs == (p->wofs_manual && p->wofs >= 0 ? p->wofs : -1) && st.wwofs == p->wwofs && st.cwofs == p->cwofs;
            if (!same && !(keep_seq && p->type == CAM_MANUAL)) cam_planes_to_record(e, p);   /* (a stored Manual Entry: its planes are not read here) */
        }
        if (from_src && !is3d) {   /* InitOperation's tail on the copied op (mccore_ops.c; op +X = record +X + 0x68): op +0x28a = 0 (l.1701), op +0x540 = 1
                             (l.2124), op +0x990 = 0, op +0xc1c = 0, op +0xb98 = 0, op +0xc17 = 1 (l.1725-1728), a drill op op +0x568 = 4 (l.1755) */
            w16(e + 0x2f2, 0); w16(e + 0x5a8, 1); w64(e + 0x9f8, 0); w16(e + 0xc84, 0); e[0xc00] = 0; e[0xc7f] = 1;
            if (opcode == 2) w16(e + 0x5d0, 4);
        }
        if (retype >= 0) {   /* TMUI-5 (above): from the old op's record - its place (+0xe6, list_op_move), tool info block op +0x2e0..+0x568 = record 0x348..0x5d0,
                                holder block op +0x1198..+0x11a8 (its ASSOC 31 idn +0x11a8 not: the old op's records go with it, as for a new op below), NC name op +0x170 */
            uint32_t on = m.seg[retype].len - 4; const uint8_t *o = m.d + m.seg[retype].off + 4; uint8_t *on18 = NULL;
            if (y18) { on18 = xmalloc(on + 64); on = mcam_op_rec(0x14, o, on, on18); o = on18; }
            if (on >= 0x1210) { memcpy(e + 0xe6, o + 0xe6, 2); memcpy(e + 0x348, o + 0x348, 0x5d0 - 0x348); memcpy(e + 0x1200, o + 0x1200, 0x10); memcpy(e + 0x1d8, o + 0x1d8, 0x104); }
            free(on18);
        }
        if (!keep_seq) w64(e + 0x1210, 0);   /* op +0x11a8: ent_idn of its holder record (ASSOC 31) in the template's file; none
                                                here (HolderGetHolder fails -> TlAssembly::CreateNewFromOp's default holder) */
        /* an edited Mastercam op: its tab records (TP kind 30) are copied from the original */
        /* an edited op whose stored tabs were not taken here (cam_fileop: tabs from its tab records only): kept as stored,
           with their records */
        int keep_tabs = keep_seq && p->type == CAM_CONTOUR && p->tabs == 0 && e[0x1380];
        if (keep_tabs) NOTE("%s%s: its tabs are kept as stored (not used for the toolpath here)", notes[0] ? "; " : "", cam_op_label(op));
        int ntabrec = 0;
        if (keep_seq && (p->tabs > 0 || keep_tabs))
            for (int i = 0; i < m.nseg; i++) if (m.seg[i].kind == SEG_ENT && m.seg[i].cls == 0x4000 && m.seg[i].sub == 2 && m.seg[i].len >= 4 + 0x100
                && (int32_t)rd32(m.d + m.seg[i].off + 4 + 0x68) == p->file_op_id && (int16_t)rd16(m.d + m.seg[i].off + 4 + 0x90) == 30) ntabrec++;
        int ntp = ntabrec + nk4; for (int c = 0; c < op->nchains; c++) if (!op->chains[c].solid_sub) ntp += 1 + (op->chains[c].solid_idn > 0 ? 1 : op->chains[c].n);
        int nptrec = 0, pl3 = p->type == CAM_SRPLUNGE;   /* Rough Plunge: its two grid corners are the op's point TP records (kind 1;
                                                                     formats/surf_classic2.md 2.9 step 2; user decision T-2), with its
                                                                     kind 4 references and chains */
        if (keep_seq && (pts || pl3))
            for (int i = 0; i < m.nseg; i++) if (m.seg[i].kind == SEG_ENT && m.seg[i].cls == 0x4000 && m.seg[i].sub == 2 && m.seg[i].len >= 4 + 0x100
                && (int32_t)rd32(m.d + m.seg[i].off + 4 + 0x68) == p->file_op_id) { int k_ = (int16_t)rd16(m.d + m.seg[i].off + 4 + 0x90); if (k_ == 1 || k_ == 27 || k_ == 0x1c) nptrec++; }
        if (nptrec != op->nholes || op->holes_edited || p->sub_on) nptrec = 0;   /* holes changed here (or reordered: holes_edited; or tp_del_all by Subprograms...): written fresh */
        int nnewtab = pts ? 0 : new_tab_recs(F, op, p, ntabrec); ntp += nnewtab;
        if (pts) ntp = op->nholes + (p->sub_on ? 0 : op->nopref); else if (pl3) ntp += op->nholes;   /* a Subprograms... op made here: tp_del_all took
                                                     its stored kind 0x17 records too (FUN_180073610 case 0x10) */
        if (pts && p->sub_on) ntp += p->sub_n;   /* TMUI-5: Subprograms... (FUN_180073610 case 0x10): add_opid_op's kind 0x17 records */
        w32(e + 0xf0, (uint32_t)ntp); w32(e + 0xf4, (uint32_t)(pts ? 0 : op->nchains));
        if (p->type == CAM_POINT) w32(e + 0x13c, (uint32_t)ntp);   /* FUN_1801a8ed0: op +0xd4 = the point count too */
        if (pts && p->sub_on && p->sub_n > 0) { w32(e + 0x13c, (uint32_t)ntp); e[0x2f2] = 0; e[0x2f3] = 1; }   /* TMUI-6: add_opid_op @1800d69a0 - ent +0x13c = ent +0xf0,
                                                       ent +0x2f2 = 0, +0x2f3 (op +0x28b, op_is_opid / op_is_subpgm) = !op_is_xform = 1 for a drill op */
        if (!keep_seq) w32(e + 0xf8, (uint32_t)(pts ? 0 : op->nchains));   /* second chain count (NOT DECODED): an edited op keeps its own */
        if (my_group >= 0 || p->mg_tp > 0) op_groups(e, F, p, my_group, my_mgroup);
        else { my_group = (int32_t)rd32(e + 0x2f4); my_mgroup = (int32_t)rd32(e + 0x5bc); }
        if (op->fbm && op->fbm->grp > 0) { w32(e + 0x2f4, (uint32_t)op->fbm->grp); w32(e + 0x5bc, (uint32_t)op->fbm->mgrp); }   /* FBM: GroupOperations FUN_180117b30 (mm l.196926-196927, mcam_fbm_group) */
        /* heights. Read back as cam_fileop.c params_from_record does (P10027 top +0x2e8 / inc +0x2f0 relative to the chain
           Z; P10029 depth +0x1a0 / inc +0x1a8 relative to the chain Z, plus P10068 stock +0x888; P10024 feed plane +0x190 /
           inc +0x198 relative to the top; clearance +0x170 / inc +0x178 / on +0x179 and retract +0x180 / +0x188 / +0x189
           relative to the top); a value whose stored form already gives ours is kept (abs / inc as stored), else it is
           written absolute (feed plane: incremental) */
        /* tool: the op's op_tool_info block (+0x348 .. +0x5d0), see "tools" above */
        if (p->type != CAM_MANUAL) {   Tool tool; const Tool *tl = NULL;   /* (Manual Entry: op_is_notool, the record's block stays) */
            tl = cam_params_tool(F, p);
            if (tl) { tool = *tl; tool.holder_rz = NULL; tool.holder_n = 0; }
            else {   /* no such tool here: Mastercam's default tool of the type (DatabaseDefaults.tooldb, tool_new) */
                tool_new(&tool, p->tool_type ? p->tool_type : 10, p->tool_dia, p->tool_num, mcam_is_metric(F));
                free(tool.holder_rz); tool.holder_rz = NULL; tool.holder_n = 0;
                tool.rpm = p->rpm; tool.feed = p->feed; tool.plunge = p->plunge_feed;
                NOTE("%sT%d: not in the part or a library, Mastercam's default %s written", notes[0] ? "; " : "", p->tool_num, tool_type_name(tool.type));
            }
            int32_t tslot = (int32_t)rd32(e + 0x5ac);
            if (!slot_owner(F, pslots, npslots0, tl)) {                  /* a new tool: a TL_ID record with a free slot */
                int s_ = -1;
                for (int k = 0; k < nnewtl; k++) if (newtl[k].num == tool.num && newtl[k].from == tl && tl) s_ = newtl[k].slot;
                if (s_ < 0) {
                    s_ = open_slot(pslots, npslots);
                    add_slot(&pslots, &npslots, s_, tool.num, tool.name);
                    newtl = xrealloc(newtl, sizeof *newtl * (nnewtl + 1)); newtl[nnewtl].num = tool.num; newtl[nnewtl].from = tl; newtl[nnewtl++].slot = s_;
                    tool.slot = s_;
                    uint8_t tr[4 + 0x700]; memset(tr, 0, sizeof tr); w32(tr, 0x700);
                    uint8_t *t = tr + 4;   /* header as the user parts' 62 TL_ID records (sel 0x0101, colour 0x9f, level 1) */
                    head(t, 0x4000, 1, 3, 0x9f, 1, next_eptr, now, next_idn++, major, minor, 0); next_eptr += 0x800;
                    tool_tp_tool(&tool, t + 0x68);
                    w32(t + 0x68 + 0x274, rd32(e + 0x5bc));   /* op_tool_info +0x274 machine group (TlTool +0x138) */
                    memcpy(newtl[nnewtl - 1].blk, t + 0x68, 0x288); newtl[nnewtl - 1].mgroup = (int32_t)rd32(e + 0x5bc);
                    put(&tlb, tr, sizeof tr); ntlw++;
                    if (cap) { cap->tl[k] = xmalloc(0x700); memcpy(cap->tl[k], tr + 4, 0x700); cap->tln[k] = 0x700; }
                    else { tlc[k] = xmalloc(0x700); memcpy(tlc[k], tr + 4, 0x700); }
                }
                tool.slot = s_;
            } else if (tl->xmg > 0 && tl_seg(&m, tl->slot) >= 0) {       /* a tool copied by a drop (xmach_apply): its record is not in the file SRC, so it goes to the NCI writer */
                const uint8_t *t = m.d + m.seg[tl_seg(&m, tl->slot)].off + 4;
                if (cap) { cap->tl[k] = xmalloc(0x700); memcpy(cap->tl[k], t, 0x700); cap->tln[k] = 0x700; }
                else { tlc[k] = xmalloc(0x700); memcpy(tlc[k], t, 0x700); }
            }
            uint8_t blk[0x288];
            if (keep_seq && tslot == tool.slot && tl) {                 /* an edited op, same tool: its own block */
                memcpy(blk, e + 0x348, 0x288);
                for (int k = 0; k < nted; k++) if (ted[k].now == tl && (ted[k].res > 0 || ted[k].res == PT_NOSLOT)) merge_edit(blk, 0x288, ted[k].ob_now, ted[k].ob_base);
            }
            else { tool_op_info(&tool, blk); memcpy(blk + 0x274, e + 0x5bc, 4); }   /* machine group: the op's (+0x5bc) */
            /* the op's own values (op = tool block, but for these: 189/189 user ops) */
            wd(blk + 0x30, p->feed); wd(blk + 0x38, p->plunge_feed); w32(blk + 0x48, (uint32_t)p->rpm);
            /* regen-consistency 2026-11-19: and the retract rate the engines feed retracts at (+0x40 = record 0x388, op +0x320;
               cam_fileop.c reads it into mc_rrate; cam2d.c / cam2d_ops.c / cam2d_face.c retract moves) - the tool's value went in
               when the op had another (a new op's from its default record) */
            if (p->mc_rrate > 0 && fabs(rdd(blk + 0x40) - p->mc_rrate) > 1e-9) wd(blk + 0x40, p->mc_rrate);
            if ((p->coolant != 0) != (rd16(blk + 0x50) == 16)) w16(blk + 0x50, (uint16_t)(p->coolant ? 16 : 8));   /* TlCoolant.OldStyle 16 Flood / 8 Off */
            memcpy(e + 0x348, blk, 0x288);
        }
        if (p->type == CAM_MANUAL) {   /* CManEntry's fields (cui_manual.c: record patches) */
            for (int q = 0; q < p->nrpatch; q++) if ((uint32_t)p->rpatch[q].off + p->rpatch[q].n + 4 <= tlen) memcpy(e + p->rpatch[q].off, p->rpatch[q].v, p->rpatch[q].n);
        } else
        op_fields_to_record(F, op, e, tlen, keep_seq, ntabrec, keep_tabs);
        uint8_t tab_1338[8]; memcpy(tab_1338, e + 0x13a0, 8);   /* op +0x1338 for the tab records (the record buffer is freed before the chains) */
        uint8_t tab_blk[0x30]; memcpy(tab_blk, e + 0x1388, 0x30);   /* record 0x1388..0x13b7 (op +0x1320..): edit_operation's tab rewrite */
        int tab_rw = p->type == CAM_CONTOUR && e[0x1380] && !e[0x1381] && cam_tabprm_edited(F, p), tab_ow = e[0x13f1];
        /* store_ent_assoc of a kind 4 record naming a solid (tp_is_solid) runs FUN_1800c1250(op, 1, 1) (decomp/mccore_tooladd.c l.7562-7565;
           mccore 0x1800c1250: op +0xe9 = record +0x151 = 1, UpdateListAndDB); [measured] +0x151 is 1 in the 20 X9 / 2017 corpus ops with a
           solid kind 4 record, 0 in the other 444. A new reference list: FUN_18001bcf0 stores the records and rewrites the op with +0x94 = 1,
           +0x97 = 0 (decomp/mcmsurf_all.c l.19917-19925, 20087-20089) - record +0xfc / +0xff */
        if (is3d && anysolidref && tlen >= 4 + 0x152) e[0x151] = 1;
        if (is3d && op->nref && tlen >= 4 + 0x100) e[0xff] = 0;
        if (op->fbm) { w32(e + 0x138, (uint32_t)op->fbm->id); w32(e + 0xcf8, (uint32_t)op->fbm->id); if (op->fbm->nwritten < 64) op->fbm->child[op->fbm->nwritten++] = op_id; }
        size_t rec_at = opb.n;                                          /* the record's place in opb (its NCI section: below) */
        put(&opb, r, tlen);
        if (cap) { cap->recn[k] = tlen - 4; cap->rec[k] = xmalloc(cap->recn[k]); memcpy(cap->rec[k], r + 4, cap->recn[k]); }
        free(r);
        /* ---- 3D references (kind 4): before the op's chains, as msurf_assoc stores them (drive / check FUN_18001bcf0, then the
           containment chains FUN_18001cff0; formats/surface_selection.md 1.3 steps 4 / 5) ---- */
        for (int q = 0; is3d && op->nref && q < nk4; q++) {
            put_k4(&tpb, tpsz, F, &re3[q], op->ref[q].flags, lk3[q], op_id, op_eptr, next_eptr, now, next_idn++, major, minor); next_eptr += 0x400;
            refs = xrealloc(refs, sizeof(int32_t) * (nref + 1)); refs[nref++] = re3[q].idn;
        }
        for (int i = 0; is3d && !op->nref && nk4copy && i < m.nseg; i++) {   /* an edited stored op: its own kind 4 records, new ids (as the points) */
            const McwSeg *sg = &m.seg[i];
            if (sg->kind != SEG_ENT || sg->cls != 0x4000 || sg->sub != 2 || sg->len < 4 + 0x100) continue;
            if ((int32_t)rd32(m.d + sg->off + 4 + 0x68) != p->file_op_id || (int16_t)rd16(m.d + sg->off + 4 + 0x90) != 4) continue;
            uint32_t trn; uint8_t *tr = tp_copy(&m, i, &trn);   /* the 2017 layout (a 2018 base's record narrowed) */
            uint8_t *t = tr + 4;
            if (tp_repoint(F, t, 0, &next_eptr, &next_idn) < 0) { free(tr); continue; }   /* TPR-5: its solid's toolpath op moved to a brick */
            w64(t + 0x20, (uint64_t)next_eptr); next_eptr += 0x400; w32(t + 0x34, (uint32_t)next_idn++);
            w32(t + 0x68, (uint32_t)op_id); w64(t + 0x88, (uint64_t)op_eptr);
            int32_t ri = (int32_t)rd32(t + 0x6c); if (ri) { refs = xrealloc(refs, sizeof(int32_t) * (nref + 1)); refs[nref++] = ri; }
            put(&tpb, tr, trn); free(tr);
        }
        free(re3); free(lk3);
        /* ---- points (kind 1) ---- */
        for (int i = 0; nptrec && i < m.nseg; i++)                     /* the original point records */
            if (m.seg[i].kind == SEG_ENT && m.seg[i].cls == 0x4000 && m.seg[i].sub == 2 && m.seg[i].len >= 4 + 0x100
                && (int32_t)rd32(m.d + m.seg[i].off + 4 + 0x68) == p->file_op_id) {
                int k_ = (int16_t)rd16(m.d + m.seg[i].off + 4 + 0x90); if (k_ != 1 && k_ != 27 && k_ != 0x1c && !(k_ == 0x17 && op->nopref)) continue;
                uint32_t trn; uint8_t *tr = tp_copy(&m, i, &trn);   /* the 2017 layout (a 2018 base's record narrowed) */
                uint8_t *t = tr + 4;
                if (tp_repoint(F, t, 0, &next_eptr, &next_idn) < 0) { free(tr); continue; }   /* TPR-5 (a drill's 0x1b records on a solid) */
                w64(t + 0x20, (uint64_t)next_eptr); next_eptr += 0x400; w32(t + 0x34, (uint32_t)next_idn++);
                w32(t + 0x68, (uint32_t)op_id); w64(t + 0x88, (uint64_t)op_eptr);
                int32_t ri = (int32_t)rd32(t + 0x6c); if (ri) { refs = xrealloc(refs, sizeof(int32_t) * (nref + 1)); refs[nref++] = ri; }
                if (k_ == 0x17) opref_keep(&oprefs, &noprefs, tpb.n);   /* "points from operation" (CamOp.opref_*): in its place, +0x98 renumbered after the loop */
                put(&tpb, tr, trn); free(tr);
            }
        int *hat = xmalloc(sizeof(int) * (size_t)(op->nholes + 1)); cam_holes_place(op, hat);   /* the records in the point list's order (Hole.ord) */
        for (int hk = 0; (pts || pl3) && !nptrec && hk <= op->nholes; hk++) {
            for (int j = 0; !p->sub_on && j < op->nopref; j++) if (op->opref_at[j] == hk || (hk == op->nholes && op->opref_at[j] > hk))
                opref_copy(F, &m, p->file_op_id, j, &tpb, &oprefs, &noprefs, op_id, op_eptr, &next_eptr, &next_idn);   /* the op's own kind 0x17 records, in their places */
            if (hk == op->nholes) break;
            int h = hat[hk]; const Ent *se = NULL; double st = 0; int pk = op->holes[h].kind;
            if (pk && strchr("12MUE", pk)) se = mcam_hole_src(F, &op->holes[h], &st);   /* an AutoCursor end / midpoint / quadrant: its line / arc and its t */
            for (int i = 0; i < F->nents && !se && !(pk && strchr("12MUE", pk)); i++) {
                const Ent *en = &F->ents[i];
                if (en->type == E_ARC && fabs(en->c.x - op->holes[h].x) < 1e-6 && fabs(en->c.y - op->holes[h].y) < 1e-6) se = en;
                if (fabs((en->type == E_ARC ? en->c.z : en->a.z) - op->holes[h].z) >= 1e-6) { se = NULL; continue; }   /* (the point's own Z; for a drill too,
                    2026-12-12: a hole picked on a solid over the sketch circle it was extruded from took that circle and its Z - the TP +0xa8 the NCI's
                    incremental depth adds (bnci_drill_depth) - op_compare drill_pick_solid G81 Z0. against the session's Z10.) */
                if (en->type == E_POINT && fabs(en->a.x - op->holes[h].x) < 1e-6 && fabs(en->a.y - op->holes[h].y) < 1e-6) se = en;
            }
            uint8_t tr[4 + 0x388]; memset(tr, 0, sizeof tr); w32(tr, 0x388);
            uint8_t *t = tr + 4;
            head(t, 0x4000, 1, 2, 0x9f, 1, next_eptr, now, next_idn++, major, minor, 1); next_eptr += 0x400;
            w32(t + 0x68, (uint32_t)op_id);
            w32(t + 0x6c, (uint32_t)(se ? se->idn : 0)); w32(t + 0xc8, (uint32_t)(se ? se->idn : 0));
            w32(t + 0x70, (uint32_t)(se ? se->ctime : 0)); w32(t + 0x74, 1); w32(t + 0x78, se ? se->cls : 1);
            w64(t + 0x80, (uint64_t)(se ? se->eptr : 0)); w64(t + 0xd0, (uint64_t)(se ? se->eptr : 0)); w64(t + 0x88, (uint64_t)op_eptr);
            w16(t + 0x90, 1);
            wd(t + 0x98, op->holes[h].x); wd(t + 0xa0, op->holes[h].y); wd(t + 0xa8, se && !(pk && strchr("12MUE", pk)) ? (se->type == E_ARC ? se->c.z : se->a.z) : op->holes[h].z);   /* TAP-2: a point with no entity keeps its own Z */
            /* init_tp_ent (mccore 0x18004d5a0, decomp/mccore_tptools.c) kind 1: +0x74 = 1, +0x78 the source's class, +0xb0 the
               point-type char (toupper; 'C' in all 14 user drill points), +0xb8 / +0xc0 two values (0), +0xc8 / +0xd0 source
               idn / eptr, +0xd8 -1e38, +0xe0 1e38, +0x140..+0x158 four -1e38, +0x160 i16 -1. The name "Point n" at +0x116
               is the user parts' (init_tp_ent leaves it empty; the selection's case 0x13 names it, decomp/mcmill_all.c l.78036) */
            t[0xb0] = pk && strchr("12MUE", pk) ? (uint8_t)pk : se && se->type == E_POINT ? 'P' : 'C';   /* 'P' on a point entity: every pick of one passes it (FUN_18006e0e0
                  l.73751, FUN_180065d70, point_proc_ap); '1' / '2' / 'M' / 'U' with the aPoint's t at +0xb8 (a stored one: the user's mc-test01 op 4, a circle's
                  90 degree quadrant 'U' t 0.25) */
            wd(t + 0xb8, st);
            wd(t + 0xd8, -1e38); wd(t + 0xe0, op->holes[h].has_dep && p->type == CAM_DRILL ? op->holes[h].dep : 1e38); wd(t + 0x140, -1e38); wd(t + 0x148, -1e38); wd(t + 0x150, -1e38); wd(t + 0x158, -1e38);
            w16(t + 0x160, 0xffff);
            if (p->type != CAM_POINT) tp_own_write(t, &op->holes[h].own);   /* TMUI-5: the point's own values (Drill change at point, FUN_18007bbb0) */
            if (p->type == CAM_POINT) { t[0xb0] = 'P'; wd(t + 0xd8, op->holes[h].mode); }   /* FUN_1801a7dd0 (decomp/mcmill_all.c l.294740): init_tp_ent(.., 'P', ..), +0xd8 = the
                                                                        mode; no name (a stored 'P' record: TUTORIAL #1 TURNING op 16) */
            else if (op->holes[h].name[0]) snprintf((char *)t + 0x116, 0x29, "%s", op->holes[h].name);   /* the point's own name (the part's TP +0x116) */
            else snprintf((char *)t + 0x116, 0x20, "Point %d", op->holes[h].num > 0 ? op->holes[h].num : h + 1);   /* the Drill Point Manager's name (Hole.num) */
            if (op->fbm) {   /* FBM Drill's point record, kind 0x1c (FUN_1800b8740 mm l.129900..; the plane is Top: view = world coordinates) */
                const struct FbmOp *fb = op->fbm; const uint8_t *a = fb->raw[op->fbm_arc[h]]; w16(t + 0x90, 0x1c); w32(t + 0x74, 4);
                w32(t + 0x6c, (uint32_t)fb->idn); w32(t + 0x70, (uint32_t)fb->ctime); w32(t + 0x78, fb->scls); w64(t + 0x80, (uint64_t)fb->sptr); w32(t + 0xc8, (uint32_t)fb->idn); w64(t + 0xd0, (uint64_t)fb->sptr);
                memcpy(t + 0x98, a + 0x120, 24); w16(t + 0x2c8, (uint16_t)fb->link); memcpy(t + 0x2ca, a + 0xcc, 2); memcpy(t + 0x2d0, a + 0x120, 24); memcpy(t + 0x2e8, a + 0x148, 8);
                t[0x2f0] = a[0x30]; memcpy(t + 0x2f8, a + 0x38, 8); t[0x300] = a[0x58]; memcpy(t + 0x302, a + 0x5a, 2); t[0x304] = a[0x5c]; memcpy(t + 0x308, a + 0x60, 16); w64(t + 0x318, 0);
                refs = xrealloc(refs, sizeof(int32_t) * (nref + 1)); refs[nref++] = fb->idn; se = NULL;
            }
            put(&tpb, tr, sizeof tr);
            if (se) { refs = xrealloc(refs, sizeof(int32_t) * (nref + 1)); refs[nref++] = se->idn; }
        }
        free(hat);
        /* TMUI-5: a drill op made a subprogram op (the Drill Point Selection's Subprograms..., FUN_180073610 case 0x10, decomp/mcmill_all.c
           l.77608-77777): tp_del_all left it no points; add_opid_op (mccore @1800d69a0, formats/fbm_probe_stock_plan.md 1.9) one record of kind
           0x17 per referenced op: +0x68 the op's id, +0x88 its eptr, +0x98 the referenced op's id, +0x9c the status. Its status op +0x34 (record 0x9c, a
           short: subs_get_status) is the CamParams' record patch (core_ui cui_drillchg.c dsub_apply) */
        for (int k = 0; pts && p->sub_on && k < p->sub_n; k++) {
            uint8_t tr[4 + 0x388]; memset(tr, 0, sizeof tr); w32(tr, 0x388); uint8_t *t = tr + 4;
            head(t, 0x4000, 1, 2, 0x9f, 1, next_eptr, now, next_idn++, major, minor, 1); next_eptr += 0x400;
            w32(t + 0x68, (uint32_t)op_id); w64(t + 0x88, (uint64_t)op_eptr); w32(t + 0x70, (uint32_t)now); w16(t + 0x90, 0x17); w32(t + 0x98, (uint32_t)p->sub_id[k]);
            w16(t + 0x9c, (uint16_t)(p->sub_status > 2 ? 0 : p->sub_status));   /* TMUI-6: add_opid_op writes the status (> 2 -> 0) as a short: subs_get_status @1800d7590 reads it */
            opref_keep(&oprefs, &noprefs, tpb.n);   /* +0x98 renumbered after the op loop, as a kept record's */
            put(&tpb, tr, sizeof tr);
        }
        /* ---- chains: header (kind 6) + one record per entity (kind 7) ---- */
        for (int c = 0, cno = 0; !pts && !sldc && c < op->nchains; c++) {   /* sldc: a capture only (above) - no chain records */
            const Chain *ch = &op->chains[c];
            if (ch->solid_sub > 0) continue;                    /* a stored Solid Chain's other chains: its header's TP_BND makes them */
            cno++;                                              /* the chain number (+0x98): headers in order */
            /* chain direction: a chain is stored as chained (mccore add_chain, config 6001 / 6002: formats/chaining.md) and
               Mastercam's contour runs along it with the compensation left / right of it (+0x5d2; side_rel ops, checked
               against Mastercam's NCI: formats/mcam.md "TP_BND +0xa8", cam2d.c chain_offset). Other operation types keep
               the chained direction. A contour whose side is outside / inside (not side_rel) was cut by cam2d.c
               chain_offset CW outside / CCW inside; written with compensation left (+0x5d2 = 0, above), the chain is
               given that direction so Mastercam's contour runs the same way; an open chain cut on the right (side 2)
               is reversed for the same reason */
            int reverse = 0;
            if (p->type == CAM_CONTOUR && !p->side_rel && p->side != SIDE_ON) {
                if (ch->closed) { double a = chain_area(F, ch); reverse = p->side == SIDE_OUTSIDE ? a > 0 : a < 0; }
                else reverse = p->side == SIDE_INSIDE;
            }
            int64_t chn_eptr = next_eptr; next_eptr += 0x400;
            uint8_t hr[4 + 0x388]; memset(hr, 0, sizeof hr); w32(hr, 0x388);
            uint8_t *hh = hr + 4;
            head(hh, 0x4000, 1, 2, 0x9f, 1, chn_eptr, now, next_idn++, major, minor, 0);
            w32(hh + 0x68, (uint32_t)op_id); w64(hh + 0x80, (uint64_t)next_eptr); w64(hh + 0x88, (uint64_t)op_eptr);
            int solid = ch->solid_idn > 0;
            w16(hh + 0x90, 6); w32(hh + 0x98, (uint32_t)cno); w32(hh + 0x9c, (uint32_t)(solid ? 1 : ch->n)); hh[0xa1] = (uint8_t)ch->closed;
            hh[0xe0] = ch->avoid ? 4 : (unsigned char)ch->role;                               /* chain role: 0 machining region, 4 avoidance */
            if (ch->name[0]) snprintf((char *)hh + 0xa4, 0x29, "%s", ch->name);       /* its name (stored / the Chain Manager's Rename: 40 characters) */
            else snprintf((char *)hh + 0xa4, 0x20, solid ? "Solid Chain %d" : "Chain %d", cno);
            put(&tpb, hr, sizeof hr);
            /* the op's tabs on this chain as TP kind 30 records (mccore save_chain with the tab_list_rec list, formats/contour_100_plan.md 2;
               layout and order as Mastercam's: BRACKET4 op 15 - chain header, its tabs, then the chained entities): +0x6c / +0x80 the
               entity the tab is on, +0x98 chain number, +0x9c the entity's index in the chain, +0xa0 the chain header's eptr, then the
               0x98-byte tab_list_rec of FUN_18021ae10 from +0x98: +0xa8 point, +0xc8 t from the entity's own start, +0xd0 width (op
               +0x1320 = record 0x1388), +0xd8 thickness (0x1390), +0xe0 Full (0x1398), +0xe4 Ramp (0x139c), +0xe8 op +0x1338 (0x13a0),
               +0xf8 ramp angle (0x13b0). Not for an edited Mastercam op (its own records are copied below). */
            if (!solid && nnewtab && ch->closed) {
                for (int t = 0; t < p->ntab_xy; t++) {
                    int bc, bj; double bu;
                    if (!tab_assign(F, op, p->tab_xy[2 * t], p->tab_xy[2 * t + 1], &bc, &bj, &bu)) continue;
                    if (bc != c || bj < 0) continue;
                    int jw = reverse ? ch->n - 1 - bj : bj;              /* its index in the chain as written below */
                    const Ent *en = &F->ents[ch->ent[bj]];
                    uint8_t tr[4 + 0x388]; memset(tr, 0, sizeof tr); w32(tr, 0x388);
                    uint8_t *b = tr + 4;
                    head(b, 0x4000, 1, 2, 0x9f, 1, next_eptr, now, next_idn++, major, minor, 1); next_eptr += 0x400;
                    w32(b + 0x68, (uint32_t)op_id); w32(b + 0x6c, (uint32_t)en->idn); w64(b + 0x80, (uint64_t)en->eptr); w64(b + 0x88, (uint64_t)op_eptr);
                    w16(b + 0x90, 30); w32(b + 0x98, (uint32_t)cno); w32(b + 0x9c, (uint32_t)(jw + 1)); w64(b + 0xa0, (uint64_t)chn_eptr);
                    double px, py; if (en->type == E_LINE) { px = en->a.x + (en->b.x - en->a.x) * bu; py = en->a.y + (en->b.y - en->a.y) * bu; }
                    else { double aa = en->a0 + en->sw * bu; px = en->c.x + en->r * cos(aa); py = en->c.y + en->r * sin(aa); }
                    wd(b + 0xa8, px); wd(b + 0xb0, py); wd(b + 0xb8, en->a.z); wd(b + 0xc8, bu);
                    wd(b + 0xd0, p->tab_w); wd(b + 0xd8, p->tab_h); b[0xe0] = (uint8_t)(p->tab_full != 0); w16(b + 0xe4, (uint16_t)(p->tab_ramp != 0));
                    memcpy(b + 0xe8, tab_1338, 8); wd(b + 0xf8, p->tab_ang);
                    put(&tpb, tr, sizeof tr);
                }
            }
            if (solid) {                                                /* "Solid Chain": one record naming the solid */
                int si = -1; for (int i = 0; i < m.nseg; i++) if (m.seg[i].kind == SEG_ENT && m.seg[i].cls == 0x10000 && m.seg[i].id == ch->solid_idn) si = i;
                const uint8_t *se = si >= 0 ? m.d + m.seg[si].off + 4 : NULL;
                uint8_t br[4 + 0x388]; memset(br, 0, sizeof br); w32(br, 0x388);
                uint8_t *b = br + 4;
                head(b, 0x4000, 1, 2, 0x9f, 1, next_eptr, now, next_idn++, major, minor, 1); next_eptr += 0x400;
                w32(b + 0x68, (uint32_t)op_id); w32(b + 0x6c, (uint32_t)ch->solid_idn); w32(b + 0x70, se ? rd32(se + 0x30) : 0);
                w32(b + 0x74, 0x10000); w32(b + 0x78, 0x10000); w64(b + 0x80, se ? rd64(se + 0x20) : 0); w64(b + 0x88, (uint64_t)op_eptr);
                w16(b + 0x90, 7); w32(b + 0x98, (uint32_t)cno); 
                int slk = ch->solid_link > 0 ? ch->solid_link : 2;
                if (p->file_op_id <= 0 && ch->solid_link > 0 && nnewsld < 64) {   /* a copy: its own SldToolPOp */
                    const Solid *so = sldtoolp_solid_by_idn(F, ch->solid_idn); int l = so ? sld_copy_link(so, (int)(so - F->solids), ch->solid_link, newsld, nnewsld, &newsld[nnewsld]) : 0;
                    if (l) { slk = l; nnewsld++; } }
                w32(b + 0x9c, (uint32_t)slk); w64(b + 0xa0, (uint64_t)chn_eptr);   /* +0x9c: the SldToolPOp's link (sld_get_ToolP_Chains' op id; 2 when not known, as before) */
                put(&tpb, br, sizeof br);
                refs = xrealloc(refs, sizeof(int32_t) * (nref + 1)); refs[nref++] = ch->solid_idn;
                continue;
            }
            for (int j = 0; j < ch->n; j++) {
                int jj = reverse ? ch->n - 1 - j : j;
                const Ent *en = &F->ents[ch->ent[jj]];
                uint8_t br[4 + 0x388]; memset(br, 0, sizeof br); w32(br, 0x388);
                uint8_t *b = br + 4;
                head(b, 0x4000, 1, 2, 0x9f, 1, next_eptr, now, next_idn++, major, minor, 1); next_eptr += 0x400;
                w32(b + 0x68, (uint32_t)op_id); w32(b + 0x6c, (uint32_t)en->idn); w32(b + 0x70, (uint32_t)en->ctime);
                w32(b + 0x74, en->cls); w32(b + 0x78, en->cls); w64(b + 0x80, (uint64_t)en->eptr); w64(b + 0x88, (uint64_t)op_eptr);
                w16(b + 0x90, 7); w32(b + 0x98, (uint32_t)cno); w32(b + 0x9c, (uint32_t)(j + 1)); w64(b + 0xa0, (uint64_t)chn_eptr);
                b[0xa8] = (uint8_t)(reverse ? !ch->rev[jj] : ch->rev[jj]);
                put(&tpb, br, sizeof br);
                refs = xrealloc(refs, sizeof(int32_t) * (nref + 1)); refs[nref++] = en->idn;
            }
        }
        for (int i = 0; ntabrec && i < m.nseg; i++)                    /* tabs of an edited Mastercam op */
            if (m.seg[i].kind == SEG_ENT && m.seg[i].cls == 0x4000 && m.seg[i].sub == 2 && m.seg[i].len >= 4 + 0x100
                && (int32_t)rd32(m.d + m.seg[i].off + 4 + 0x68) == p->file_op_id && (int16_t)rd16(m.d + m.seg[i].off + 4 + 0x90) == 30) {
                uint32_t trn; uint8_t *tr = tp_copy(&m, i, &trn);   /* the 2017 layout (a 2018 base's record narrowed) */
                uint8_t *t = tr + 4;
                w64(t + 0x20, (uint64_t)next_eptr); next_eptr += 0x400; w32(t + 0x34, (uint32_t)next_idn++);
                w32(t + 0x68, (uint32_t)op_id); w64(t + 0x88, (uint64_t)op_eptr);
                /* mccore edit_operation (decomp/mccore_edit_operation.c l.3021-3046): the tab block changed, Manual, tabs on -> a tab not
                   edited (+0x110 = 0), or every tab with "Overwrite edited tabs" 0x13f1, takes the op's width op +0x1320, thickness
                   +0x1328, Full +0x1330 (4 bytes), Ramp +0x1334 (4), +0x1338 and ramp angle +0x1348 (rewrite_ent_assoc); the edited
                   flag stays */
                if (tab_rw && trn >= 4 + 0x111 && (t[0x110] == 0 || tab_ow)) {
                    memcpy(t + 0xd0, tab_blk + 0x00, 8); memcpy(t + 0xd8, tab_blk + 0x08, 8); memcpy(t + 0xe0, tab_blk + 0x10, 4);
                    memcpy(t + 0xe4, tab_blk + 0x14, 4); memcpy(t + 0xe8, tab_blk + 0x18, 8); memcpy(t + 0xf8, tab_blk + 0x28, 8);
                }
                put(&tpb, tr, trn); free(tr);
            }
        if (cap && cap->tp && tpb.n > tp0) { cap->tpn[k] = (uint32_t)(tpb.n - tp0); cap->tp[k] = xmalloc(cap->tpn[k]); memcpy(cap->tp[k], tpb.b + tp0, cap->tpn[k]); tp_nci_order(op, cap->tp[k], cap->tpn[k]); }
        /* its NCI: an op whose toolpath was computed here and not changed since (formats/nci_save.md 3: Mastercam clears op +0x94 only
           when the op's bnci_section run ended with its -3 record, mccore FUN_180103fb0; a dirty op (CamOp.dirty, an edit not computed)
           has no NCI saved, save_db l.1451) */
        const CamOp *mo = op->nci_op ? op->nci_op : op;                  /* (OPD-6: a clean op whose record has other values than its NCI) */
        if (!cap && (mo->nm > 0 || mo->man_text) && !mo->dirty && (!mo->gen_units || mo->gen_units - 1 == (mcam_is_metric(F) != 0))) {
            npend = xrealloc(npend, sizeof *npend * (size_t)(nnpend + 1));
            NciPend *np = &npend[nnpend++]; np->k = k; np->rec_at = rec_at; np->recn = (tlen - 4); np->tp = NULL; np->tpn = 0;
            if (tpb.n > tp0) { np->tpn = (uint32_t)(tpb.n - tp0); np->tp = xmalloc(np->tpn); memcpy(np->tp, tpb.b + tp0, np->tpn); tp_nci_order(op, np->tp, np->tpn); }
        }
        added++;
    }
    for (int q = 0; q < 6; q++) free(lm_prev[q]);
    opid0[nops] = next_op;
    /* the kept kind 0x17 records name their op by its id (+0x98): an op written here under a new id is renumbered (as the FBM children's, above) */
    for (int q = 0; q < noprefs; q++) { uint8_t *t = tpb.b + oprefs[q] + 4; int32_t v = (int32_t)rd32(t + 0x98);
        for (int k = 0; k < nops; k++) if (ops[k]->p.file_op_id > 0 && ops[k]->p.file_op_id == v && opid0[k + 1] > opid0[k]) { w32(t + 0x98, (uint32_t)opid0[k]); break; } }
    free(oprefs); oprefs = NULL; noprefs = 0;
    /* the Transform ops made here (core_ui cui_xformop.c; formats/transform_toolpath.md 10): the record, then one TP record of kind 0x17 per source
       (FUN_180140bd0 reads them: ent +0x90 == 0x17, +0x98 the source's op id; the rest as CHAIN BREAKER op 2's). Dirty, no NCI section (op +0x94;
       ours: Mastercam writes it too - reopened, Regenerate makes it) */
    for (int i = 0; !cap && i < F->nops; i++) if (F->ops[i].made && F->ops[i].opcode != 0x88 && F->ops[i].opcode != 150 && F->ops[i].raw && F->ops[i].raw_n == 0x2938) {   /* (an FBM Drill parent made here: written with its children, above) */
        const Op *x = &F->ops[i]; CamParams zp; memset(&zp, 0, sizeof zp);
        if (x->raw && x->raw_n >= 0x5c0) zp.mg_tp = (int32_t)rd32(x->raw + 0x2f4);   /* its own toolpath group (cui_xformop.c xfop_rec_new_group, a drop in the tree); none: op_groups' default */
        uint8_t *r = xmalloc(4 + 0x2938); w32(r, 0x2938); memcpy(r + 4, x->raw, 0x2938); uint8_t *e = r + 4;
        int nsrc = 0, lost = 0; int32_t sids[256];
        for (int t = 0; t < F->ntp; t++) if (F->tp[t].op_id == x->id && F->tp[t].kind == 23 && nsrc < 256) {
            int32_t sid = 0;
            for (int k = 0; k < nops; k++) if (opid0[k + 1] > opid0[k] && (F->tp[t].src_uid ? ops[k]->p.xf_uid == F->tp[t].src_uid : ops[k]->p.file_op_id > 0 && ops[k]->p.file_op_id == F->tp[t].chain)) sid = opid0[k];
            if (!sid && !F->tp[t].src_uid) for (int k = 0; k < F->nops; k++) if (F->ops[k].id == F->tp[t].chain && F->ops[k].raw && !F->ops[k].made) sid = F->tp[t].chain;
            if (sid) sids[nsrc++] = sid; else lost++;
        }
        if (x->opcode == 0x8b) { int32_t sh; memcpy(&sh, x->raw + 0x1b88, 4); if (sh == 2 || sh == 3) { free(r); skipped++;
            NOTE("%sStock Model operation %d (its %s reference is NOT PORTED to the file: keep the project)", notes[0] ? "; " : "", i + 1, sh == 2 ? "solid" : "stock file"); continue; } }   /* UpdateLocalOp's kind 4 reference: formats/stock_model.md 9 */
        if (!nsrc || lost) { free(r); skipped++; NOTE("%s%s operation %d (%s)", notes[0] ? "; " : "", x->opcode == 4 ? "Transform" : "Stock Model", i + 1, "one of its source operations is not in the list"); continue; }
        int32_t op_idn = next_idn++; int64_t op_eptr = next_eptr; next_eptr += 0x3000;
        w64(e + 0x20, (uint64_t)op_eptr); w32(e + 0x30, (uint32_t)now); w32(e + 0x34, (uint32_t)op_idn);
        e[0x48] = (uint8_t)major; e[0x49] = (uint8_t)minor; memcpy(e + 0x4b, g_vstamp + 3, 4);
        int stored = !fresh && base_has_op(&m, x->id);                     /* an edited stored op keeps its place, group and links */
        w32(e + 0x68, (uint32_t)x->id); if (!stored) w16(e + 0xe6, (uint16_t)(++maxseq));
        if (!stored && F->grp_rec) w32(e + 0x160, (uint32_t)F->grp_prog);
        if (!stored && F->ctl_ok && seq_ok(F->ctl_seq[0]) && seq_ok(F->ctl_seq[1])) { w32(e + 0x164, (uint32_t)(int32_t)F->ctl_seq[0]); w32(e + 0x168, (uint32_t)(int32_t)F->ctl_seq[1]); }
        if (!stored) { w32(e + 0xe8, 0xffffffffu); w32(e + 0xec, 0xffffffffu); w32(e + 0xf4, 0); w32(e + 0xf8, 0); }
        w32(e + 0xf0, (uint32_t)nsrc);   /* TUTORIAL 9 op 3: +0xf0 = 2 with 2 sources */
        e[0xfc] = 1;
        if (!stored) op_groups(e, F, &zp, my_group, my_mgroup);
        put(&opb, r, 4 + 0x2938); free(r);
        for (int k = 0; k < nsrc; k++) {
            uint8_t tr[4 + 0x388]; memset(tr, 0, sizeof tr); w32(tr, 0x388); uint8_t *t = tr + 4;
            head(t, 0x4000, 1, 2, 0x9f, 1, next_eptr, now, next_idn++, major, minor, 1); next_eptr += 0x400;
            w32(t + 0x68, (uint32_t)x->id); w64(t + 0x88, (uint64_t)op_eptr); w16(t + 0x90, 0x17); w32(t + 0x70, (uint32_t)now); w32(t + 0x98, (uint32_t)sids[k]); wd(t + 0xd8, 1); wd(t + 0xf8, 1); wd(t + 0x118, 1);
            put(&tpb, tr, sizeof tr);
        }
        added++;
    }
    /* the Probe ops made here (core_ui cui_probenew.c; formats/probe_newop.md 8): the record InitOperation / ShowToolDialog leave, with this
       save's header, its place in the list and its tool's slot; a tool the part does not have: a TL_ID record, as the ops' above. The NCI
       section follows with the others' below */
    PrbPend *prbp = NULL; int nprbp = 0;
    for (int i = 0; !cap && i < F->nops; i++) if ((F->ops[i].made || F->ops[i].prb_tool) && F->ops[i].opcode == 150 && F->ops[i].raw && F->ops[i].raw_n == 0x2938) {
        const Op *x = &F->ops[i]; CamParams zp; memset(&zp, 0, sizeof zp); int kept = !x->made;   /* kept: a stored op whose probe was changed here (probe_newop.md 5) */
        uint8_t *r = xmalloc(4 + 0x2938); w32(r, 0x2938); memcpy(r + 4, x->raw, 0x2938); uint8_t *e = r + 4;
        if (!kept) {
        memset(e, 0, 0x68); head(e, 0x4000, 1, 1, 0x9f, 1, next_eptr, now, next_idn++, major, minor, 0); next_eptr += 0x3000;
        w32(e + 0x68, (uint32_t)x->id); w16(e + 0xe6, (uint16_t)(++maxseq));
        memset(e + 0x6e, 0, 0x78); memcpy(e + 0x6e, x->comment, strnlen(x->comment, 0x77));
        w32(e + 0xe8, 0xffffffffu); w32(e + 0xec, 0xffffffffu); e[0xfc] = 1;
        zp.mg_tp = (int32_t)rd32(e + 0x2f4);                             /* its group: one made here, or one of the part's */
        if (mcam_mgroup_parent(F, zp.mg_tp) > 0 || (int32_t)rd32(e + 0x5bc) <= 0) op_groups(e, F, &zp, my_group, my_mgroup);
        w32(e + 0x2e0 + 0x68 + 0x274, rd32(e + 0x5bc));
        }
        PrbPend pq; memset(&pq, 0, sizeof pq); PrbPend *pp = &pq; pq.at = opb.n; pq.op = i; pq.tlk = -1;
        int32_t slot = (int32_t)rd32(e + 0x5ac); const Tool *tl = NULL;
        for (int k = 0; k < F->ntools && !tl; k++) if (F->tools[k].slot == slot) tl = &F->tools[k];
        if (tl && !slot_owner(F, pslots, npslots0, tl)) {
            int s_ = -1;
            for (int k = 0; k < nnewtl; k++) if (newtl[k].from == tl) { s_ = newtl[k].slot; pp->tlk = k; }
            if (s_ < 0) {                                                /* the block = the op's (ShowToolDialog copies the new tool's back to it) */
                s_ = open_slot(pslots, npslots); add_slot(&pslots, &npslots, s_, tl->num, tl->name);
                newtl = xrealloc(newtl, sizeof *newtl * (nnewtl + 1)); newtl[nnewtl].num = tl->num; newtl[nnewtl].from = tl; newtl[nnewtl].slot = s_;
                Tool tool = *tl; tool.slot = s_; tool.holder_rz = NULL; tool.holder_n = 0;
                uint8_t tr[4 + 0x700]; memset(tr, 0, sizeof tr); w32(tr, 0x700); uint8_t *t = tr + 4;
                head(t, 0x4000, 1, 3, 0x9f, 1, next_eptr, now, next_idn++, major, minor, 0); next_eptr += 0x800;
                tool_tp_tool(&tool, t + 0x68); w32(t + 0x68 + 0x274, rd32(e + 0x5bc));
                memcpy(newtl[nnewtl].blk, t + 0x68, 0x288); newtl[nnewtl].mgroup = (int32_t)rd32(e + 0x5bc);
                pp->tlk = nnewtl++; put(&tlb, tr, sizeof tr); ntlw++;
            }
            w32(e + 0x5ac, (uint32_t)s_);
        }
        if (kept) {                                                      /* the kept record: the tool block and the edit count (op +0xf0, +0x9c) */
            uint32_t o8 = y18 ? 8 : 0;
            for (int k = 0; k < m.nseg; k++) { const McwSeg *sg = &m.seg[k]; uint8_t *q = m.d + sg->off + 4;
                if (sg->kind == SEG_ENT && sg->cls == 0x4000 && sg->sub == 1 && sg->len >= 4 + 0x2938 && (int32_t)rd32(q + 0x68) == x->id) {
                    memcpy(q + 0x348 + o8, e + 0x348, 0x288); memcpy(q + 0x158 + o8, e + 0x158, 2); memcpy(q + 0x104 + o8, e + 0x104, 4); } }
            free(r); continue;
        }
        prbp = xrealloc(prbp, sizeof *prbp * (size_t)(nprbp + 1)); prbp[nprbp++] = pq;
        put(&opb, r, 4 + 0x2938); free(r); added++;
    }
    /* the fixtures (Backplot/Verify Options > Fixtures, core_ui cui_vfopts.c; mcam_load.h fixt) changed here: every FixtureEnt record of the
       part dropped and the list written anew with the TP records (ours: the place; Mastercam adds / deletes single entities - FUN_180360190,
       FUN_18035fab0, SaveSelectedLevelsToDatabase). The body: FixtureEnt::Serialize (mccore @18035f430) - WriteClass (u16 0xffff, u16 schema 2,
       u16 10, "FixtureEnt"), i32 kind, i32 level, i32 entity id, the CString file name (u8 length, 0xff + u16 when longer), u8 enabled.
       No part written by Mastercam with a FixtureEnt was available to compare (formats/simulator.md 15). */
    /* SIM-FIX2 (user decision 2026-12-19): OFF until a part saved by Mastercam with fixtures confirms the record - the fixtures stay in the
       session (and are read from Mastercam's parts), the part's own FixtureEnt records are kept as read */
    enum { FIX_WRITE = 0 };
    if (FIX_WRITE && F->fix_dirty) for (int k = 0; k < F->nfixt; k++) {
        const struct McFixt *x = &F->fixt[k]; size_t L = strlen(x->file), bn = 6 + 10 + 12 + (L < 0xff ? 1 : 3) + L + 1;
        uint8_t *t = xcalloc(4 + 0x68 + bn, 1); w32(t, (uint32_t)(0x68 + bn));
        head(t + 4, 0x4000, 1, 0x29, 0x9f, 1, next_eptr, now, next_idn++, major, minor, 0); next_eptr += 0x400;
        uint8_t *b = t + 4 + 0x68; w16(b, 0xffff); w16(b + 2, 2); w16(b + 4, 10); memcpy(b + 6, "FixtureEnt", 10); b += 16;
        w32(b, (uint32_t)x->kind); w32(b + 4, (uint32_t)x->level); w32(b + 8, (uint32_t)x->ent); b += 12;
        if (L < 0xff) *b++ = (uint8_t)L; else { *b++ = 0xff; w16(b, (uint16_t)L); b += 2; }
        memcpy(b, x->file, L); b += L; *b = x->on ? 1 : 0;
        put(&tpb, t, 4 + 0x68 + bn); free(t);
    }
    if (prb_seg == -2) {
        head(prb_new + 4, 0x4000, 1, 34, 0x9f, 1, next_eptr, now, next_idn++, major, minor, 0); next_eptr += 0x400; prb_new[4 + 0x56] = 1;
        put(&tpb, prb_new, prb_n); free(prb_new); prb_new = NULL; prb_seg = -1;
    }
    /* a Probe op is inserted at the arrow, so anywhere in the list: list_op_nslot (mccore 0x1800bf340, run by save_db) numbers the main list's ops
       +0x7e = 1 .. n in its order. (ours: done only when a Probe op was made here; the other new ops keep their numbers after the part's) */
    if (nprbp) for (int i = 0; i < F->nops; i++) {
        int32_t id = F->ops[i].id; for (int k = 0; k < nops; k++) if (ops[k]->op_index == i && opid0[k + 1] > opid0[k]) id = opid0[k];
        for (size_t o = 0; o + 4 <= opb.n; o += 4 + (size_t)rd32(opb.b + o)) if ((int32_t)rd32(opb.b + o + 4 + 0x68) == id) w16(opb.b + o + 4 + 0xe6, (uint16_t)(i + 1));
        for (int k = 0; k < m.nseg; k++) { const McwSeg *sg = &m.seg[k];
            if (sg->kind == SEG_ENT && sg->cls == 0x4000 && sg->sub == 1 && sg->len >= 4 + 0xe8 && (int32_t)rd32(m.d + sg->off + 4 + 0x68) == id) w16(m.d + sg->off + 4 + 0xe6, (uint16_t)(i + 1)); }
    }
    /* TMUI-6: the names FUN_1802a8ce0 rewrote at the part's open (SetOperation(op, 0, 1); core_ui cui_ncname.c ncn_rebase_stored) are NOT
       written into the stored records here (coordinator 2026-12-22, ship-fix: what Mastercam's save writes after that SetOperation is not
       checked against a Mastercam open + save, and an untouched stored op stays byte-identical - stored_feed_test, engrave_rt,
       lathe_params_test, probe_newapp_test). The rewritten names are used in memory: the naming rules and the post (nci_write.c
       nciw_view_rebase, cui_ops.c's NC programs) */
    /* (opid0: op_order_patch below) */
    if (cap) {                                                         /* nci_write: the records only, nothing is written */
        free(pslots); free(newtl); for (int k = 0; k < nted; k++) free(ted[k].base.holder_rz);
        free(ted); mcw_close(&m); free(geob.b); free(opb.b); free(tpb.b); free(tlb.b); free(refs); free(tlm_new); free(plm_new); free(lvl_new); free(prb_new); free(mtnew.b); free(noteb.b);
        for (int k = 0; k <= F->nsolids; k++) free(fbm_hist[k]); free(fbm_hist); free(fbm_hist_n);
        snprintf(msg, msgn, "%s", notes);
        return 1;
    }
    for (int k = 0; k < nops; k++) if (ops[k]->fbm && ops[k]->fbm->state == 1) {   /* the FBM Drill parents' records: per arc kind 0x27 (FUN_1800adf80), per child kind 0x17 (add_opid_op) */
        struct FbmOp *fb = ops[k]->fbm; fb->state = 2;
        for (int q = 0; q < fb->narc + fb->nwritten; q++) {
            uint8_t tr[4 + 0x388]; memset(tr, 0, sizeof tr); w32(tr, 0x388); uint8_t *t = tr + 4;
            head(t, 0x4000, 1, 2, 0x9f, 1, next_eptr, now, next_idn++, major, minor, 1); next_eptr += 0x400;
            w32(t + 0x68, (uint32_t)fb->id); w64(t + 0x88, (uint64_t)fb->eptr);
            if (q < fb->narc) {
                int tk = fb->arctool[q], sl = tk >= 0 && tk < F->ntools ? F->tools[tk].slot : 0;
                for (int u = 0; tk >= 0 && u < nnewtl; u++) if (newtl[u].from == &F->tools[tk]) sl = newtl[u].slot;
                w32(t + 0x6c, (uint32_t)fb->idn); w32(t + 0x70, (uint32_t)fb->ctime); w32(t + 0x74, 4); w32(t + 0x78, fb->scls); w64(t + 0x80, (uint64_t)fb->sptr); w16(t + 0x90, 0x27);
                w16(t + 0x98, (uint16_t)fb->link); w32(t + 0x9c, (uint32_t)sl); memcpy(t + 0xa0, fb->raw[q], 0x298);
            } else { w32(t + 0x70, (uint32_t)now); w16(t + 0x90, 0x17); w32(t + 0x98, (uint32_t)fb->child[q - fb->narc]); }
            put(&tpb, tr, sizeof tr);
        }
        uint8_t *e = opb.b + fb->at + 4; w32(e + 0xf0, (uint32_t)(fb->narc + fb->nwritten)); w32(e + 0x13c, (uint32_t)(fb->narc + fb->nwritten));
        refs = xrealloc(refs, sizeof(int32_t) * (nref + 1)); refs[nref++] = fb->idn;
    }
    if (y18) {   /* a Mastercam 2018 base: the new OP_ID / TP_ID records in its layout (formats/mcam_2018.md 3 / 4); the NCI pending ops'
                    record places follow (each earlier OP_ID record 8 bytes longer). The TL_ID records (tlb) keep their size (0x700 in both) */
        for (int u = 0; u < nnpend; u++) {
            size_t at = 0, grow = 0;   /* the records before this one: OP_ID ones grow as buf_2018 widens them (mcam_op_rec_2018), the
                                          others (a new lathe op's boundary records, ...) keep their size */
            while (at < npend[u].rec_at && at + 4 <= opb.n) {
                uint32_t n = rd32(opb.b + at); const uint8_t *r = opb.b + at + 4;
                if (n >= 0x30 && rd32(r) == 0x4000 && rd32(r + 0x2c) == 1) { uint8_t *w = xmalloc((size_t)n + 0x10); grow += mcam_op_rec_2018(r, n, w) - n; free(w); }
                at += 4 + (size_t)n;
            }
            npend[u].rec_at += grow; npend[u].recn += 8;
        }
        buf_2018(&opb); buf_2018(&tpb);
    }
    int anydel = 0; for (int k = 0; k < F->nents; k++) if (!F->ents[k].type && !F->ents[k].created && F->ents[k].idn) anydel = 1;
    /* operations of the base part no longer in the list (deleted / cut in the Toolpaths manager: COpMgrTree::OnDeleteKey's soft delete,
       made permanent by DeleteOperationsFromDb - the op's records go; formats/align_ops.md 1.4-1.5) */
    int32_t *gone = NULL; int ngone = 0;
    for (int i = 0; !fresh && i < m.nseg; i++) {
        const McwSeg *sg = &m.seg[i];
        if (sg->kind != SEG_ENT || sg->cls != 0x4000 || sg->sub != 1 || sg->len < 4 + 0xe8) continue;   /* the OP_ID records mcam_load reads */
        int32_t id = (int32_t)rd32(m.d + sg->off + 4 + 0x68); int in = 0;
        for (int k = 0; k < F->nops && !in; k++) in = F->ops[k].id == id && F->ops[k].raw && (!F->ops[k].made || made_not_saved(&F->ops[k]));   /* made = written anew above */
        for (int k = 0; k < nops && !in; k++) in = ops[k]->p.file_op_id == id;   /* replaced by an edited version: dropped below anyway */
        if (!in) { gone = xrealloc(gone, sizeof(int32_t) * (size_t)(ngone + 1)); gone[ngone++] = id; anydel = 1; }
    }
    int nrev = 0; for (int k = 0; k < F->nops; k++) if (F->ops[k].nci) nrev++;   /* NCI rewritten here (Reverse toolpath) */
    /* LT-1 (formats/part_tools.md 13): a new tool that came from a .tooldb (Up, FUN_18087bc00) is in the part's TlMgr in Mastercam (the
       assembly the library made for it, cloned, ResetIDs, numbered: part_tools_add); TlMgr::Serialize stores it with the part. Its TL_ID
       record (PartToolMgr vfunc +8 FUN_180aafc90) is the one written above with the same slot: on load the slot is in the archive, so
       FUN_1802ce370 does not run TlMgr::Add(tp_tool) for it (formats/mcam_write.md 8) and the library's columns (manufacturer ...) stay. */
    {   int nl = 0; for (int k = 0; k < nnewtl; k++) if (newtl[k].from && newtl[k].from->lib.ok) nl++;
        for (int i = 0; nl && i < m.nseg; i++) {
            const McwSeg *g = &m.seg[i];
            if (g->kind != SEG_ENT || g->cls != 0x4000 || g->sub != 33 || g->len < 4 + 0x57 || !m.d[g->off + 4 + 0x56]) continue;
            if (tlm_seg >= 0 && tlm_seg != i) break;
            PtNew *pn = xcalloc(nl, sizeof *pn); int c = 0;
            for (int k = 0; k < nnewtl; k++) if (newtl[k].from && newtl[k].from->lib.ok) {
                pn[c].t = newtl[k].from; pn[c].block = newtl[k].blk; pn[c].slot = newtl[k].slot; pn[c].mgroup = newtl[k].mgroup; c++; }
            const uint8_t *rb = tlm_new ? tlm_new + 4 : m.d + g->off + 4; size_t rn = tlm_new ? tlm_n - 4 : g->len - 4;
            uint8_t *o = NULL; size_t on = 0;
            int r = part_tools_add(rb, rn, major, pn, c, mc_systol.tol, &o, &on);
            if (r < 0) NOTE("%sthe part's tool manager archive could not be read: the library tools are written as TL_ID records only", notes[0] ? "; " : "");
            for (int k = 0; r >= 0 && k < c; k++)
                if (pn[k].result != PTN_OK) NOTE("%sT%d: not put into the part's tool manager archive (written as a TL_ID record only): %s", notes[0] ? "; " : "", pn[k].t->num, part_tools_add_why(pn[k].result));
            if (r > 0) { free(tlm_new); tlm_seg = i; tlm_n = 4 + on; tlm_new = xmalloc(tlm_n); w32(tlm_new, (uint32_t)on); memcpy(tlm_new + 4, o, on); }
            free(o); free(pn);
            break;
        }
    }
    free(pslots); free(newtl);
    for (int k = 0; k < nted; k++) free(ted[k].base.holder_rz);
    free(ted);
    if (toolnote[0]) NOTE("%s%s", notes[0] ? "; " : "", toolnote);
    if (tlb.n) { put(&tlb, tpb.b, tpb.n); free(tpb.b); tpb = tlb; tlb.b = NULL; }   /* TL_ID records first (their order is free) */
    int anydirty = 0; for (int i = 0; i < F->nops; i++) if (F->ops[i].regen || F->ops[i].stale) anydirty = 1;   /* a dirty stored op: its +0xfc byte */
    int anycmt = 0; for (int i = 0; i < F->nops; i++) if (F->ops[i].cmt_edited && F->ops[i].raw) anycmt = 1;   /* a stored op renamed in the tree (Op.cmt_edited) */
    for (int i = 0; i < F->nops; i++) if (F->ops[i].post_off_set) anycmt = 1;   /* a stored op whose posting was switched off here (Op.post_off_set) */
    /* ---- solids made here (user decision SOL-1, formats/solid_history.md 5; F->sldnew from core_ui cui_sldsave.c): per solid a SOLID_ID
       record with the geometry (section 12) and its SOLIDXMT segment in section 13 (sld_save_solids 0x1800c6b50 -> FUN_1800c6d20):
       u32 0x16c, the SOLIDXMT record, the XT (PK_PART_transmit; here viewer/occt/occt_xt.cpp), u32 N, the name, the McOpsFile
       (FUN_18026dc50). The file's version picks (major, solid ver, Parasolid): X9 0x12 -> (0x12, 0x1a, 27.0 = SCH_2700142_26105), 2017 0x13 ->
       (0x13, 0x1c, 28.0 = SCH_2800143_28002) - sld_save_solids' table, the corpus' 386 X9 / 394 2017 SOLIDXMT records. ---- */
    Buf sldb = { 0 }; int nsldw = 0, nsldref = 0; char sldwhy[400] = "", sflat[400] = "";
    if (F->nsldnew > 0) {
        int sver = major >= 0x13 ? 0x1c : 0x1a, pk = major >= 0x13 ? 28 : 27;
        double scale = mcam_is_metric(F) ? 1000.0 : 1000.0 / 25.4;   /* part units per metre (the XT is in metres) */
        uint32_t nid = 0; for (int k = 0; k < F->nsolids; k++) if (!F->solids[k].brep && !F->solids[k].xnew && F->solids[k].sid >= nid) nid = F->solids[k].sid + 1;   /* sld_N: unused id
            (an imported solid not saved yet has no id: F.solids[].brep) -
            (DAT_1803e80cc counts up from the largest read; the reader only matches ids, solid_history.md 5.1 [inferred]) */
        for (int k = 0; k < F->nsldnew; k++) {   /* the solids' eptrs first: a Boolean op names its tool solids by them (SldBooleanOp's list, formats/solid_boolean_save.md) */
            SldNew *sn = &F->sldnew[k];
            if (sn->hidden || sn->why[0] || !sn->body || !sn->nops) { sn->S = 0; continue; }
            if (!sn->S) { sn->S = next_eptr; next_eptr += 0x400; }   /* (SS-4: given earlier when an operation names it) */
        }
        for (int k = 0; k < F->nsldnew; k++) {
            SldNew *sn = &F->sldnew[k];
            if (sn->hidden) continue;
            if (sn->flat[0] && !sflat[0]) snprintf(sflat, sizeof sflat, "solid %d saved without its history (%s)", k + 1, sn->flat);
            if (sn->why[0] || !sn->body || !sn->nops) { if (!sldwhy[0]) snprintf(sldwhy, sizeof sldwhy, "solid %d: %s", k + 1, sn->why[0] ? sn->why : "no history"); nsldref++; continue; }
            uint32_t N = nid++;
            char key[32]; snprintf(key, sizeof key, "sld_%u", N);
            char xerr[300] = ""; size_t xn = 0; uint8_t *xt = NULL;
            if (sn->prim) {
                /* a Block / Cylinder (SldPrimitiveOp, formats/solid_primitive_save.md): the SOLIDXMT XT as an imported solid's, the records of sld_basic_primitive (FUN_1802656b0 over
                   the new body's edges and faces: kind 0 per edge / 0x34 per face, no refs - the same call as ps_import_solid) [ASSUMED: edges first, then faces, as the imported path];
                   no body copy */
                int ne = 0, nf = 0;
                xt = ocs_xt_ex(sn->body, scale, pk, key, NULL, 0, &xn, &ne, &nf, xerr, sizeof xerr);
                SldOp *op = sn->nops - sn->ntp == 1 && sn->ops[0].cls == SLD_CLS_PRIM ? &sn->ops[0] : NULL;   /* (+ SS-4's SldToolPOps after it) */
                if (!xt || !op) { if (!sldwhy[0]) snprintf(sldwhy, sizeof sldwhy, "primitive solid %d: %s", k + 1, xt ? "no op" : xerr); free(xt); nsldref++; continue; }
                free(op->e1); op->n1 = ne + nf; op->e1 = calloc((size_t)op->n1 + 1, sizeof *op->e1);
                for (int i = 0; i < op->n1; i++) { op->e1[i].id = 0x10000000ull + 0x30ull * (uint64_t)i; op->e1[i].kind = i < ne ? 0 : 0x34; }
                op->n2 = 0; op->n3 = 0;
            }
            else if (!sn->imported) xt = ocs_xt(sn->body, scale, pk, key, &xn, xerr, sizeof xerr);
            else {
                /* an imported solid = a brick (formats/solid_import_save.md 4): the SOLIDXMT XT, and the SldBodyOp's own copy of the body
                   (FUN_18026fa70: PK_ENTITY_copy, CNC/mcEntinfoPtr kind 0 on every edge / 0x34 on every face, the key "sld_N" + "_bo";
                   FUN_18026fc80 -> ps_save_body in the op version's Parasolid, FUN_18026e380: 0x1a -> 27.0, 0x1c -> 28.0 = the SOLIDXMT's).
                   One header DATE for both (equal in 301 / 317 corpus pairs: one save) */
                time_t tn = time(NULL); char date[64]; strftime(date, sizeof date, "%a %b %d %H:%M:%S %Y", localtime(&tn));
                char bkey[40]; snprintf(bkey, sizeof bkey, "%s_bo", key);
                int ne = 0, nf = 0, ne2 = -1, nf2 = -1; size_t bn = 0;
                xt = ocs_xt_ex(sn->body, scale, pk, key, date, 0, &xn, &ne, &nf, xerr, sizeof xerr);
                uint8_t *bx = xt ? ocs_xt_ex(sn->body, scale, pk, bkey, date, 1, &bn, &ne2, &nf2, xerr, sizeof xerr) : NULL;
                SldOp *op = sn->nops - sn->ntp == 1 && sn->ops[0].cls == SLD_CLS_BODY ? &sn->ops[0] : NULL;
                if (!bx || !op || ne != ne2 || nf != nf2) {
                    if (!sldwhy[0]) snprintf(sldwhy, sizeof sldwhy, "imported solid %d: %s", k + 1, !bx ? xerr : "the body op's XT differs from the solid's");
                    free(xt); free(bx); nsldref++; continue; }
                free(op->bxt); op->bxt = bx; op->nbxt = bn;
                /* the records (ps_import_solid 0x18004c3e0 -> FUN_1802656b0): one per edge (PK_BODY_ask_edges), then one per face, kind
                   0 / 0x34, op 0, no refs, x28 / b2c / b2d 0; ids 0x30 apart (one block) - ours: the base of cui_sldsave.c's rec_id(0, 0, i) */
                free(op->e1); op->n1 = ne + nf; op->e1 = calloc((size_t)op->n1 + 1, sizeof *op->e1);
                for (int i = 0; i < op->n1; i++) { op->e1[i].id = 0x10000000ull + 0x30ull * (uint64_t)i; op->e1[i].kind = i < ne ? 0 : 0x34; }
                op->n2 = 0; op->n3 = 0;
                /* TPR-5 (formats/model_prep_toolpaths.md 6): the SldToolPOps moved here (FUN_1801ff9f0 -> the list setters FUN_180275980 / FUN_1802757e0 /
                   FUN_180275af0 / FUN_180275ce0: per entity its record, FUN_180049740, and its box centre, ps_get_bbox_center): the id of the record just
                   numbered for the entity (edges first, then faces) and ocs_sub_center; an entity gone -> id 0 (its centre left) */
                for (int t = 1; t < sn->nops; t++) { SldOp *tq = &sn->ops[t];
                    for (int q = 0; q < tq->tp_ns; q++) { int en = tq->tp_ent[q], kd = tq->tp_kind[q]; double c[3]; uint64_t id = 0;
                        if (en == -2 || tq->tp_id_off[q] + 8 > tq->nraw || tq->tp_pt_off[q] + 24 > tq->nraw) continue;
                        if (en >= 0 && en < (kd ? ne : nf) && ocs_sub_center(sn->body, kd, en, c)) {
                            id = 0x10000000ull + 0x30ull * (uint64_t)(kd ? en : ne + en); for (int a = 0; a < 3; a++) wd(tq->raw + tq->tp_pt_off[q] + 8 * a, c[a]); }
                        w64(tq->raw + tq->tp_id_off[q], id); } }
                if (sn->fcol && sn->nfcol == nf && !sld_brick_colors(&xt, &xn, &op->bxt, &op->nbxt, op, ne, sn->fcol, nf, xerr, sizeof xerr)) {   /* mp-colors (cui_mpcolor.c) */
                    if (!sldwhy[0]) snprintf(sldwhy, sizeof sldwhy, "imported solid %d: face colours: %s", k + 1, xerr);
                    free(xt); nsldref++; continue; }
            }
            double lo[3], hi[3];
            if (!xt || !ocs_bbox(sn->body, lo, hi)) { if (!sldwhy[0]) snprintf(sldwhy, sizeof sldwhy, "solid %d: %s", k + 1, xt ? "no box" : xerr); free(xt); nsldref++; continue; }
            /* the ops: the file's layout and version, the solid's eptr, a Cut / Boss's target = the solid itself (187 / 187 user cuts),
               the chain entities' eptrs (MCAM_EPTR_TOKEN) */
            int64_t S = sn->S ? sn->S : (next_eptr += 0x400, next_eptr - 0x400); int32_t idn = sn->idn_pre ? sn->idn_pre : next_idn++;
            int bad = 0;
            for (int o = 0; o < sn->nops; o++) {
                SldOp *op = &sn->ops[o]; op->fver = sver;
                if (sn->vfile && op->ver != (uint32_t)sver && op->cls == SLD_CLS_BODY && op->bxt) {   /* SLN-5: the body op's copy in the op version's Parasolid
                       (FUN_18026fc80 -> ps_save_body, FUN_18026e380: 0x1a -> 27.0, 0x1c -> 28.0), re-encoded unmoved */
                    static const double I12[12] = { 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0 }; size_t bn = 0; int ne = 0, nf = 0; char w[300] = "";
                    uint8_t *bx = sld_body_copy_xform(F, op->bxt, op->nbxt, I12, pk, sn->bkey, &bn, &ne, &nf, w, sizeof w);
                    if (!bx || ne + nf != op->n1) { free(bx); if (!sldwhy[0]) snprintf(sldwhy, sizeof sldwhy, "solid %d: the body op's copy in Parasolid %d: %s", k + 1, pk, bx ? "its records differ" : w); bad = 1; }
                    else { free(op->bxt); op->bxt = bx; op->nbxt = bn; }
                }
                if (!sn->owned || sn->vfile) op->ver = (uint32_t)sver;   /* SLN-5: a history made here gets the file's version (2017 sld_new_thicken: 0x1c) */   /* a transformed copy keeps its ops' versions (TOMBSTONE: the copies' ops 14 in a 0x1c file, as the originals'; sld_copy_solid clones them) */
                op->solid_eptr = (uint64_t)S;
                if (op->tp_eptr_off && op->raw && op->tp_eptr_off + 8 <= op->nraw && op->tp_opid_off + 4 <= op->nraw) {   /* TPR-5: a moved SldToolPOp's
                       bytes: op+0x18 the solid, +0x34 its position (FUN_180268570 -> FUN_1802654e0), +0x3c the version */
                    w64(op->raw + op->tp_eptr_off, (uint64_t)S); w32(op->raw + op->tp_opid_off, (uint32_t)o);
                    if (op->tp_ver_off && op->tp_ver_off + 4 <= op->nraw) w32(op->raw + op->tp_ver_off, (uint32_t)sver); }
                if (op->cls == SLD_CLS_EXTRUDE) { SldExtP P; sld_extp_get(op->P, &P); P.target = op->type == SLD_OP_EXTRUDE ? 0 : (uint64_t)S; sld_extp_put(op->P, &P); }   /* a Cut / Boss target (a fillet has no P target) */
                for (int q = 0; q < op->ntool; q++) {     /* a Boolean's tool solids: SLD_TOOL_TOKEN(index of F->sldnew) -> that solid's eptr */
                    uint64_t t = op->tool[q]; int ti = (int)(t & 0xffffffff);
                    if (!(t >> 61) || ti < 0 || ti >= F->nsldnew || !F->sldnew[ti].S) { bad = 1; continue; }
                    op->tool[q] = (uint64_t)F->sldnew[ti].S;
                }
                if (op->cls == SLD_CLS_REVOLVE) {         /* SPE-6: a Revolve Cut / Boss's target = the solid itself (as the Extrude's; the corpus' 101 Revolve
                                                             Cuts hold their own solid), Create 0; the axis line (SLD_REVOLVE_PARAMS +0x10): MCAM_EPTR_TOKEN -> its eptr */
                    uint64_t tg = op->type == SLD_OP_REVOLVE ? 0 : (uint64_t)S, ax; memcpy(op->RP + 8, &tg, 8); memcpy(&ax, op->RP + 0x10, 8);
                    if (ax >> 62) { int ei = (int)(ax & 0xffffffff); if (ei < 0 || ei >= F->nents || !F->ents[ei].type || !F->ents[ei].eptr) bad = 1; else { ax = (uint64_t)F->ents[ei].eptr; memcpy(op->RP + 0x10, &ax, 8); } }
                }
                if (op->cls == SLD_CLS_TRIM) {            /* a Trim to Surface's surface (SLD_TRIM_PARAMS +0x38): MCAM_EPTR_TOKEN -> the surface's eptr */
                    SldTrimP tp; sld_trimp_get(op->TP, &tp);
                    if (tp.ent >> 62) { int ei = (int)(tp.ent & 0xffffffff); if (ei < 0 || ei >= F->nents || !F->ents[ei].eptr) bad = 1; else { tp.ent = (uint64_t)F->ents[ei].eptr; sld_trimp_put(op->TP, &tp); } }
                }
                for (int c = 0; c < op->nch; c++) for (int q = 0; q < op->cnt[c]; q++) {
                    uint64_t t = op->ent[c][q]; if (!(t >> 62)) continue;
                    int ei = (int)(t & 0xffffffff); if (ei < 0 || ei >= F->nents || !F->ents[ei].type || !F->ents[ei].eptr) { bad = 1; continue; }
                    op->ent[c][q] = (uint64_t)F->ents[ei].eptr;
                }
                for (int l = 0; l < 2; l++) { SldEptr *e = l ? op->e2 : op->e1; int n = l ? op->n2 : op->n1;
                    for (int i = 0; i < n; i++) for (int r = 0; r < 2; r++) { uint64_t *ref = r ? &e[i].ref2 : &e[i].ref1;
                        if ((*ref >> 61) == 1) {          /* SLD-N5: a Boolean's tool entity names (0x3d / 0x3e / 0x43 / 0x44): ref2 = the tool solid = SLD_TOOL_TOKEN -> its eptr */
                            int ti = (int)(*ref & 0xffffffff);
                            if (ti < 0 || ti >= F->nsldnew || !F->sldnew[ti].S) bad = 1; else *ref = (uint64_t)F->sldnew[ti].S;
                            continue; }
                        if (!(*ref >> 62)) continue;
                        int ei = (int)(*ref & 0xffffffff); if (ei < 0 || ei >= F->nents || !F->ents[ei].eptr) { bad = 1; continue; }
                        *ref = (uint64_t)F->ents[ei].eptr; } }
            }
            if (bad) { if (!sldwhy[0]) snprintf(sldwhy, sizeof sldwhy, "solid %d: a chain entity is gone", k + 1); free(xt); nsldref++; if (!sn->idn_pre) next_idn--; continue; }
            SldOpsHdr oh = { 0, sn->expanded, N, (uint32_t)sn->nops, (uint64_t)S };   /* +0x0c 0: Mastercam trusts the XT (807 / 807 corpus) */
            size_t obn = 0; uint8_t *ob = sld_opsfile_write(&oh, sn->ops, sn->nops, &obn);
            if (!ob) { if (!sldwhy[0]) snprintf(sldwhy, sizeof sldwhy, "solid %d: history not writable", k + 1); free(xt); nsldref++; if (!sn->idn_pre) next_idn--; continue; }
            /* SOLID_ID (class 0x10000, len 0x100; sld_init_solid_ent 0x1800bd5c0): the header as the geometry's (head(): sel 0x81, the
               attributes), +0x68 i32 body tag (runtime: 0), +0x70 u16 flags = 1 (init), +0x78 / +0x90 the box in part units = Parasolid's
               metre box x 1000 (test-cube: -5.000000000000001 = -0.005 x 1000; ours: OCCT's tight box), +0xa8 N; the rest 0
               (runtime fields, formats/solid_history.md 5.4) */
            uint8_t sr[4 + 0x100]; memset(sr, 0, sizeof sr); w32(sr, 0x100);
            uint8_t *e = sr + 4;
            head(e, 0x10000, 0, 0, sn->color ? sn->color : 1, sn->level ? sn->level : 1, S, now, idn, major, minor, 1);
            w16(e + 0x70, (uint16_t)(1 | (sn->tool ? 4 : 0)));   /* flags: 1 init, 4 = a tool solid (sld_solid_is_tool 0x1800ccef0: ent+0x70 |= 4) */
            if (sn->orphan) e[4] &= (uint8_t)~0x85;            /* SS-2: its Boolean target deleted - FUN_180276c80 turns sel bits 0x80 / 1 / 4 off (write_ent_sel);
                                                                  [ASSUMED: save_db writes the entity's sel bits as they are in memory] */
            for (int a = 0; a < 3; a++) { wd(e + 0x78 + 8 * a, (lo[a] / scale) * scale); wd(e + 0x90 + 8 * a, (hi[a] / scale) * scale); }
            w32(e + 0xa8, N);
            put(&geob, sr, sizeof sr); newgeo++;
            /* section 13: u32 0x16c, SOLIDXMT (+0x00 0x20000, +0x48 major, +0x49 solid ver, +0x68 "sld_N", +0x168 xt size), the XT, u32 N,
               the name (0x100 bytes from ver 0x1c, else 0x40), the ops */
            uint8_t xr[4 + 0x16c]; memset(xr, 0, sizeof xr); w32(xr, 0x16c);
            w32(xr + 4, 0x20000); xr[4 + 0x48] = (uint8_t)major; xr[4 + 0x49] = (uint8_t)sver;
            snprintf((char *)xr + 4 + 0x68, 0x100, "%s", key); w32(xr + 4 + 0x168, (uint32_t)xn);
            uint8_t tr[4 + 0x100]; memset(tr, 0, sizeof tr); w32(tr, N);
            size_t nl = sver > 0x1b ? 0x100 : 0x40; snprintf((char *)tr + 4, nl, "%s", sn->desc);
            /* reverse DB order (FUN_1800c6d20 walks DAT_1803e8130 backwards): a later solid's segment goes first */
            Buf one = { 0 }; put(&one, xr, sizeof xr); put(&one, xt, xn); put(&one, tr, 4 + nl); put(&one, ob, obn);
            put(&one, sldb.b, sldb.n); free(sldb.b); sldb = one;
            free(xt); free(ob); nsldw++;
            sn->idn_pre = idn; sn->S = S;                     /* TPR-5: the stored TP records re-pointed to it name these (below) */
        }
    }
    int anysolid = 0; for (int k = 0; k < F->nsolids; k++) if (!F->solids[k].xnew && (F->solids[k].edited || F->solids[k].hedit || F->solids[k].cedit || (F->solids[k].deleted && F->solids[k].xt_bak))) anysolid = 1;
    int moddim = 0; for (int k = 0; k < F->ndnew; k++) if (F->dnew[k].on && rd64(F->dnew[k].E + 0x20)) moddim = 1;
    int anyattr = 0; for (int k = 0; k < F->nents; k++) if (F->ents[k].type && !F->ents[k].created && F->ents[k].attr_edited) anyattr = 1;   /* Home > Attributes (core_ui cui_attr.c) */
    int nnote_ed = 0;                                                  /* part notes de-associated by a Delete (core_ui cui_dim.c, DM-4): record + entries */
    for (int k = 0; k < F->nnotes; k++) { int e = F->notes[k].ent; if (F->notes[k].edited && e >= 0 && e < F->nents && F->ents[e].type && !F->ents[e].created) nnote_ed++; }
    if (nnote_ed) anyattr = 1;
    for (int k = 0; k < F->nsurfs; k++) if (F->surfs[k].edited) anyattr = 1;
    int nip = 0; for (int k = 0; k < F->nops; k++) nip += F->ops[k].nci_inplace && F->ops[k].raw;
    if (!nip && !nlkept && !added && !newgeo && !newdim && !newnote && !moddim && !fresh && !(F->ntpord && !strcmp(src, F->path)) && !anydel && !nrev && !ntoolw && !F->stock_dirty && !F->grp_dirty && !F->nmga && !F->nmgov && !F->nmgdel && !F->nlsg && !F->nlsc && !F->op_order && !F->grp_order && !anydirty && !anycmt && !anysolid && !anyattr && !lvl_new && !prb_new && !nsldw && !(FIX_WRITE && F->fix_dirty)) { mcw_close(&m); free(prb_new); free(geob.b); free(sldb.b); free(opb.b); free(tpb.b); free(refs); free(tlm_new);
        free(gone); free(mtnew.b); free(noteb.b); free(npend); for (int k = 0; tlc && k < nops; k++) free(tlc[k]); free(tlc); snprintf(msg, msgn, "nothing to add%s%s%s%s", notes[0] ? ": " : "", notes, sldwhy[0] ? "; solids not written: " : "", sldwhy); return 0; }
    /* ---- records left out: part geometry deleted here; Mastercam operations replaced by an edited version (their OP,
       TP and NCI records - NCI positions are reset when Mastercam loads, formats/mcam_write.md) ---- */
    char *keep = xmalloc(m.nseg); int ndel = 0, ndropped = 0;
    int32_t *dropped_ids = xmalloc(sizeof(int32_t) * (size_t)(2 * nops + ngone + 1)); int ndi = 0;   /* every replaced original, no limit */
    for (int k = 0; k < nops; k++) if (ops[k]->p.file_op_id > 0 && !lathe_kept(ops[k])) dropped_ids[ndi++] = ops[k]->p.file_op_id;
    for (int k = 0; k < nops; k++) if (ops[k]->fbm && ops[k]->fbm->state == 2 && ops[k]->fbm->file_id > 0 && !id_in(dropped_ids, ndi, ops[k]->fbm->file_id))
        dropped_ids[ndi++] = ops[k]->fbm->file_id;   /* a regenerated FBM Drill parent: its stored OP / TP / NCI records go, the new ones are written above */
    for (int k = 0; k < ngone; k++) dropped_ids[ndi++] = gone[k];
    free(gone); int nopgone = ngone;
#define DROPPED(id) id_in(dropped_ids, ndi, (id))
    int in_dropped = 0, in_rev = 0, ninsv = 3;
    int ipseg[64], nipseg = 0;                                         /* the kept records of the regenerated Block Drill ops (nci_inplace) */
    int lkw_seg[256], lkw_op[256], lkw_s0[256], nlkw = 0, nlkw_w = 0;              /* the kept lathe ops whose new section is written (lathe_kept_nci); s0: the
                                                                          stored section's -2 segment (-1 none) */
    /* operations whose NCI was rewritten here (nci_reverse.c): their section is replaced by the rewritten one and their
       OP_ID record gets +0x148 = 1 (15095 NCI edited) / +0xfc = 0 (15086 dirty), as bnci_reverse sets them */
    /* every insertion this save can make, sized once: geometry / ops / toolpaths (3), one per rewritten NCI section (nrev), the memory
       table, the new notes' records, the TlMgr archive (3), the rebuilt level-name record (1) */
    McwInsert *insv = xmalloc(sizeof(McwInsert) * (size_t)(3 + nrev + 3 + 1 + 1)); int nlcw = 0, nrevw = 0, nprgw = 0, nmxw = 0, nxfw = 0;   /* (nprgw: of them Probe regenerations; nmxw: of those the Multiaxis Curve ones, mx_curve5ax_regen.c) */
    uint8_t *wide[64]; int nwide = 0;   /* rewritten sections widened to the 2018 layout (freed after the build) */
#define REVOP(id) rev_op(F, (id), dropped_ids, ndi)
    for (int i = 0; i < m.nseg; i++) {
        keep[i] = i != tlm_seg && i != plm_seg && i != lvl_seg && i != prb_seg;         /* the TlMgr / level / PROBE_DATA records: replaced (inserted below) */
        const McwSeg *sg = &m.seg[i];
        if (FIX_WRITE && F->fix_dirty && sg->kind == SEG_ENT && sg->cls == 0x4000 && sg->sub == 0x29) { keep[i] = 0; continue; }   /* the FixtureEnts: rewritten (above) */
        if (sg->kind == SEG_ENT && sg->cls == 0x40 && sg->len == 4 + 0x810)   /* a dimension rewritten here (Align, core_ui cui_draft_pick.c): its body */
            for (int k = F->ndnew - 1; k >= 0; k--) if (F->dnew[k].on && rd64(F->dnew[k].E + 0x20) && rd64(F->dnew[k].E + 0x20) == rd64(m.d + sg->off + 4 + 0x20)) {
                memcpy(m.d + sg->off + 4 + 0x68, F->dnew[k].E + 0x68, 0x810 - 0x68);
                /* the aPoints' slots naming entities by session token (MCAM_EPTR_TOKEN: geometry a Move made, core_ui cui_dim.c
                   dim_follow_move): their eptrs, given by this save */
                { uint8_t *e = m.d + sg->off + 4; static const int apo[7][4] = { { 0x70, 0x108 }, { 0x68, 0x100, 0x198, 0x230 }, { 0x68 }, { 0x68 }, { 0x68 }, { 0x70, 0x108, 0x1a0, 0x238 }, { 0x70, 0x108, 0x1a0 } };
                  int ty = e[0x308] < 7 ? e[0x308] : 0;
                  for (int j = 0; j < 4 && apo[ty][j]; j++) for (int sl = 0; sl < 2; sl++) { uint64_t t = (uint64_t)rd64(e + apo[ty][j] + 0x28 + 0x18 * sl);
                      if ((t >> 62) == 1) { int x = (int)(t & 0xffffffffull); w64(e + apo[ty][j] + 0x28 + 0x18 * sl, x < F->nents ? (uint64_t)F->ents[x].eptr : 0); } } }
                break; }
        if (nmv && sg->kind == SEG_ENT && sg->cls == 0x40 && sg->len == 4 + 0x810) dim_change_eptr(m.d + sg->off + 4, mv_old, mv_new, mv_base, nmv);   /* df_change_eptr (above),
                                                                     after a replacement's body */
        if (sg->kind == SEG_ENT && sg->cls == 0x4000 && sg->sub == 1 && sg->len >= 4 + 0x149 && REVOP((int32_t)rd32(m.d + sg->off + 4 + 0x68))) {
            const Op *ro = REVOP((int32_t)rd32(m.d + sg->off + 4 + 0x68));
            uint32_t o8 = m.major == 0x14 ? 8 : 0;   /* a 2018 record: fields from +0xf0 on 8 later (mcam_op_rec; Op.raw is the 2017 layout) */
            nciedit_record(ro, m.d + sg->off + 4, sg->len - 4, o8);   /* feeds / speed edited here (bnci_update.c) */
            /* the "NCI edited" mark (op +0xe0) and not dirty: Reverse toolpath's alone (nci_reverse.c). bnci_update @180139200 sets neither (before
               2026-12-16 also written for a patched op, which Mastercam then showed as edited) */
            if (!ro->nci_regen && (ro->nrev || (ro->raw && ro->raw_n > 0x148 && ro->raw[0x148]))) { m.d[sg->off + 4 + 0x148 + o8] = 1; m.d[sg->off + 4 + 0xfc + o8] = 0; }
            /* batch 11: post values edited here (cam_postvals.c pv_nci_rewrite): the record's post fields as the op holds them -
               CoolantPageBase / CannedTextPageBase / MiscellaneousValuesPageBase MapToOpEnt write op +0x330, +0xae8..+0xb11, +0x780..+0x7ff */
            if (ro->postv && ro->raw) {
                static const int PVR[3][2] = { { PV_COOL_OLD, 2 }, { PV_MISC_SET, PV_MISC_REAL + 80 - PV_MISC_SET }, { PV_CAN_ON, PV_CAN + 40 - PV_CAN_ON } };
                for (int q = 0; q < 3; q++) if ((uint32_t)(PVR[q][0] + PVR[q][1]) <= ro->raw_n && (uint32_t)(4 + o8 + PVR[q][0] + PVR[q][1]) <= sg->len)
                    memcpy(m.d + sg->off + 4 + o8 + PVR[q][0], ro->raw + PVR[q][0], (size_t)PVR[q][1]);
            }
        }
        if (sg->kind == SEG_ENT && sg->cls == 0x4000 && sg->sub == 1 && sg->len >= 4 + 0x100 + (m.major == 0x14 ? 8 : 0) && regen_op(F, (int32_t)rd32(m.d + sg->off + 4 + 0x68))) {
            uint32_t o8 = m.major == 0x14 ? 8 : 0;   /* a 2018 record (mcam_op_rec) */
            m.d[sg->off + 4 + 0xfc + o8] = 1; m.d[sg->off + 4 + 0xff + o8] = 0; }   /* Mark2dHSTOpsRefMachStockDef4Regen: op +0x94 = 1, +0x97 = 0 */
        if (nlkept && sg->kind == SEG_ENT && sg->cls == 0x4000 && sg->sub == 1 && sg->len >= 4 + 0x2938)
            for (int k = 0; k < nops; k++) if (lathe_kept(ops[k]) && ops[k]->p.file_op_id == (int32_t)rd32(m.d + sg->off + 4 + 0x68)) { lathe_kept_patch(ops[k], m.d + sg->off + 4, sg->len - 4, m.major == 0x14 ? 8 : 0);
                if (!cap && lathe_kept_nci(ops[k], F, m.major, (int)rd32(m.d + sg->off + 4 + 0x6c)) && nlkw < 256) { lkw_seg[nlkw] = i; lkw_s0[nlkw] = -1; lkw_op[nlkw++] = k; } break; }
        { int lk = 0; for (int k = 0; k < nlkseg && !lk; k++) lk = lkseg[k] == i; if (lk) { keep[i] = 0; continue; } }
        if (m.major != 0x14 && sg->kind == SEG_ENT && sg->cls == 0x4000 && sg->sub == 1 && sg->len >= 4 + 0x100 && xf_nosec_op(F, &m, (int32_t)rd32(m.d + sg->off + 4 + 0x68)) >= 0) {
            if (nipseg < 64) ipseg[nipseg++] = i; }                    /* a regenerated Transform without a section: as below */
        if (nip && m.major != 0x14 && sg->kind == SEG_ENT && sg->cls == 0x4000 && sg->sub == 1 && sg->len >= 4 + 0x100 && inplace_op(F, (int32_t)rd32(m.d + sg->off + 4 + 0x68)) >= 0) {
            if (nipseg < 64) ipseg[nipseg++] = i; }                    /* a regenerated Block Drill's record: kept, its NCI fields set below */
        /* a stored op renamed in the Toolpaths manager (core_ui cui_misc.c op_set_comment): OnEndlabeledit @180361440 writes the
           comment into the op's record (strcpy0(record + 0x6e, text, 0x78); UpdateListAndDB -> rewrite_ent): the kept record's 0x6e..0xe5 */
        if (sg->kind == SEG_ENT && sg->cls == 0x4000 && sg->sub == 1 && sg->len >= 4 + 0x6e + 0x78)
            for (int k = 0; k < F->nops; k++) if (F->ops[k].cmt_edited && F->ops[k].raw && F->ops[k].raw_n >= 0x6e + 0x78 && F->ops[k].id == (int32_t)rd32(m.d + sg->off + 4 + 0x68)) {
                memcpy(m.d + sg->off + 4 + 0x6e, F->ops[k].raw + 0x6e, 0x78); break; }
        /* a stored op whose posting was switched here - a Transform's Disable posting (CreateBnci f_gen.k2.c l.296-300: op +0xe8 = 1,
           SetOperation) or the Toolpaths manager's toggle (PostGhostSelectedOperations, core_ui cui_dirty.c op_toggle_posting): record +0x150 */
        if (sg->kind == SEG_ENT && sg->cls == 0x4000 && sg->sub == 1 && sg->len >= 4 + 0x151 + (m.major == 0x14 ? 8 : 0))
            for (int k = 0; k < F->nops; k++) if (F->ops[k].post_off_set && F->ops[k].raw && F->ops[k].raw_n > 0x150 && F->ops[k].id == (int32_t)rd32(m.d + sg->off + 4 + 0x68)) {
                m.d[sg->off + 4 + 0x150 + (m.major == 0x14 ? 8 : 0)] = F->ops[k].raw[0x150] ? 1 : 0; break; }
        if (sg->kind == SEG_NCI && sg->sub == -2 && sg->len >= 2 + 0x20 + op8) {   /* op id +0x1c (2018: +0x24, formats/mx_display.md 6) */
            const Op *ro = REVOP((int32_t)rd32(m.d + sg->off + 2 + 0x1c + op8));
            if (ro && nrevw >= nrev) ro = NULL;                  /* (ours: a second section of the same op is kept as stored - insv has nrev slots) */
            in_rev = ro != NULL;
            uint8_t *rb = ro ? ro->nci : NULL; size_t rn = ro ? ro->nci_n : 0;
            if (ro && m.major == 0x14) {   /* Op.nci is the 2017 record layout: a 2018 part stores its own (mcam_nci_widen, formats/mx_display.md 11) */
                const char *why = NULL; uint8_t *wb = mcam_nci_widen(ro->nci, ro->nci_n, &rn, &why);
                if (!wb) { NOTE("%soperation %d: its rewritten toolpath is not saved (%s) - the stored one is kept", notes[0] ? "; " : "", ro->id, why); ro = NULL; }
                else { rb = wb; if (nwide < 64) wide[nwide++] = wb; }
            }
            if (ro && ro->prb_tool && m.major != 0x14 && nwide < 64) {   /* a Probe op with another probe's new tool: its TL_ID's idn (given by this save) into the tool texts' +8 */
                int32_t tid = 0, sl = 0;
                for (int k = 0; k < m.nseg && !sl; k++) { const McwSeg *q = &m.seg[k];    /* its kept record, patched above */
                    if (q->kind == SEG_ENT && q->cls == 0x4000 && q->sub == 1 && q->len >= 4 + 0x2938 && (int32_t)rd32(m.d + q->off + 4 + 0x68) == ro->id) sl = (int32_t)rd32(m.d + q->off + 4 + 0x5ac); }
                for (size_t o = 0; sl > 0 && o + 4 <= tpb.n && !tid; o += 4 + (size_t)rd32(tpb.b + o)) {
                    const uint8_t *c = tpb.b + o + 4; if (rd32(c) == 0x4000 && rd32(c + 0x2c) == 3 && (int32_t)rd32(c + 0x2cc) == sl) tid = (int32_t)rd32(c + 0x34); }
                if (tid) {
                    uint8_t *cb = xmalloc(rn); memcpy(cb, rb, rn); wide[nwide++] = cb; rb = cb;
                    for (size_t o = 0; o + 14 <= rn && rd16(cb + o); o += 2 + (size_t)rd16(cb + o)) { int g = (int16_t)rd16(cb + o + 2);
                        if (((g >= 20001 && g <= 20009 && g != 20008) || g == 20020 || g == 20021) && !rd32(cb + o + 10)) w32(cb + o + 10, (uint32_t)tid); }
                }
            }
            if (ro) { insv[ninsv].before = -1; insv[ninsv].bytes = rb; insv[ninsv].len = rn; ninsv++; nrevw++; nprgw += ro->nci_regen != 0; nmxw += ro->nci_regen && ro->opcode == 29; nxfw += ro->nci_regen && ro->opcode == 4; nlcw += ro->nci_regen && ((ro->opcode >= 0x3c && ro->opcode <= 0x48) || ro->opcode == 0xc9 || ro->opcode == 0xca); }
        }
        /* a part solid deleted here (Delete, formats/solid_delete.md): its SOLID_ID record (0x10000, idn at +0x34) and its SOLIDXMT record
           (0x20000, name at +0x68) with the XT / history tail that follows go */
        if (sg->kind == SEG_ENT && (sg->cls == 0x10000 || sg->cls == 0x20000) && sg->len >= 4 + 0xac) {
            int hit = 0;
            for (int k = 0; k < F->nsolids && !hit; k++) { const Solid *so = &F->solids[k]; if (!so->deleted || so->xnew) continue;
                if (sg->cls == 0x10000) hit = so->idn && (int32_t)rd32(m.d + sg->off + 4 + 0x34) == so->idn;
                else hit = sg->len >= 4 + 0x168 && !strncmp((const char *)m.d + sg->off + 4 + 0x68, so->name, 0x100); }
            if (hit) { keep[i] = 0; ndel++; continue; }
        }
        if (sg->kind == SEG_SOLID_TAIL && i > 0 && m.seg[i - 1].cls == 0x20000 && !keep[i - 1]) { keep[i] = 0; continue; }   /* the XT / history of a deleted solid */
        /* the old records go; the new section goes in after its end record (so the header's NCI start stays put) */
        if (in_rev && sg->kind == SEG_NCI) { keep[i] = 0; if (sg->sub == -3) { in_rev = 0; insv[ninsv - 1].before = i + 1; } continue; }
        if (sg->kind == SEG_ENT && sg->cls == 0x4000 && (sg->sub == 1 || sg->sub == 2) && sg->len >= 4 + 0x6c && DROPPED((int32_t)rd32(m.d + sg->off + 4 + 0x68))) { keep[i] = 0; if (sg->sub == 1) ndropped++; continue; }
        /* tp_change_eptr: a kept TP record of a moved entity (same id, new record) points at the new record (+0x80 / +0xd0 eptr) */
        if (sg->kind == SEG_ENT && sg->cls == 0x4000 && sg->sub == 2 && sg->len >= 4 + 0xd8) {
            int32_t rid = (int32_t)rd32(m.d + sg->off + 4 + 0x6c);
            for (int k = 0; rid > 0 && k < F->nents; k++) if (F->ents[k].created && F->ents[k].type && F->ents[k].idn == rid) {
                int del = -1; for (int q = 0; q < F->nents && del < 0; q++) if (q != k && !F->ents[q].type && !F->ents[q].created && F->ents[q].idn == rid) del = q;
                if (del >= 0) for (int fo = 0x80; fo <= 0xd0; fo += 0x50)   /* the eptr fields that held the original's record */
                    if ((int64_t)rd64(m.d + sg->off + 4 + fo) == F->ents[del].eptr) w64(m.d + sg->off + 4 + fo, (uint64_t)F->ents[k].eptr);
                break;
            }
        }
        /* TPR-5: FUN_1801ff1b0 on a kept TP record (tp_repoint; the bricks are written above) */
        if (sg->kind == SEG_ENT && sg->cls == 0x4000 && sg->sub == 2 && sg->len >= 4 + 0x2d0
            && tp_repoint(F, m.d + sg->off + 4, sg->len - 4 >= 0x398 ? 0x10 : 0, NULL, NULL) < 0) { keep[i] = 0; continue; }
        /* tp_substitute_ent (mccore 0x180037f10; core_ui cui_srfedit.c): a kept TP record whose reference was re-pointed here (Untrim /
           Remove Boundary of a surface an op uses: TpRef.subst1 in force) names the new surface: +0x6c its id, +0x70 its +0x30, +0x80 its
           eptr; kinds 1 / 2 / 3 / 0x1b also +0xc8 / +0xd0 (0x10 later in a 0x398-byte record) */
        if (sg->kind == SEG_ENT && sg->cls == 0x4000 && sg->sub == 2 && sg->len >= 4 + 0xd8) {
            uint8_t *tr = m.d + sg->off + 4; int32_t top = (int32_t)rd32(tr + 0x68), tid = (int32_t)rd32(tr + 0x6c);
            for (int k = 0; tid && k < F->ntp; k++) {
                const TpRef *t = &F->tp[k]; if (t->op_id != top || t->ent != tid) continue;
                int ns = tp_ref_subst(F, t); if (ns < 0) break;
                int e = F->surfs[ns].ent; if (e < 0 || e >= F->nents || !F->ents[e].type) break;
                w32(tr + 0x6c, (uint32_t)F->ents[e].idn); w32(tr + 0x70, (uint32_t)F->ents[e].ctime); w64(tr + 0x80, (uint64_t)F->ents[e].eptr);
                int kd = (int16_t)rd16(tr + 0x90), sh = sg->len - 4 >= 0x398 ? 0x10 : 0;
                if ((kd == 1 || kd == 2 || kd == 3 || kd == 0x1b) && sg->len >= 4 + 0xd8 + sh) { w32(tr + 0xc8 + sh, (uint32_t)F->ents[e].idn); w64(tr + 0xd0 + sh, (uint64_t)F->ents[e].eptr); }
                break;
            }
        }
        if (sg->kind == SEG_NCI) {                       /* -2 starts an op's section (+0x1c op id), -3 ends it */
            const uint8_t *q = m.d + sg->off + 2;
            if (sg->sub == -2 && sg->len >= 2 + 0x20 + op8) { int32_t sid = (int32_t)rd32(q + 0x1c + op8);
                in_dropped = DROPPED(sid) || (m.major != 0x14 && inplace_op(F, sid) >= 0);
                for (int u = 0; !in_dropped && u < nlkw; u++) if (ops[lkw_op[u]]->p.file_op_id == sid) { in_dropped = 1; lkw_s0[u] = i; } }   /* (a kept lathe op's new section: below) */   /* 2018: +0x24; the in-place regenerated Block Drill (router-blockdrill; 2017 / X9 only) */
            if (in_dropped) keep[i] = 0;
            if (sg->sub == -3) in_dropped = 0;
            continue;
        }
        if (sg->kind == SEG_ENT && sg->cls == 0x100) {   /* a part surface: dropped when deleted here, rewritten when its record was edited here */
            for (int k = 0; k < F->nsurfs; k++) {
                const Surf *sf = &F->surfs[k]; int e = sf->ent;
                if (sf->idn != sg->id || e < 0 || e >= F->nents || F->ents[e].created) continue;
                if (!F->ents[e].type) { keep[i] = 0; ndel++; }
                else if (sf->edited && sf->n == sg->len - 4) memcpy(m.d + sg->off + 4, sf->rec, sf->n);
                break;
            }
            if (keep[i] && sg->len >= 4 + 0x2a) {   /* the surface curves made / deleted here on it: its +0x28 (cons_ref_delta) */
                uint8_t *rr = m.d + sg->off + 4; int dr = cons_ref_delta(F, (int64_t)rd64(rr + 0x20));
                if (dr) w16(rr + 0x28, (uint16_t)((int16_t)rd16(rr + 0x28) + dr));
            }
            continue;
        }
        if (sg->kind == SEG_ENT && (sg->cls == 0x400 || sg->cls == 0x80) && sg->len >= 4 + 0x28) {   /* a part surface curve deleted here: its CONS
                                                                      record and its uv curve's (delete of a surface curve: NOT DECODED; ours: both go) */
            int64_t ep = (int64_t)rd64(m.d + sg->off + 4 + 0x20); int gone = 0;
            for (int k = 0; k < F->nents && !gone; k++) {
                const Ent *en = &F->ents[k];
                if (en->type || en->created || en->cls != 0x400 || en->crv < 0 || en->crv >= F->ncrvs) continue;
                if (sg->cls == 0x400 ? en->idn == sg->id : (F->crvs[en->crv].n >= 0xe0 && (int64_t)rd64(F->crvs[en->crv].rec + 0xd8) == ep)) gone = 1;
            }
            if (gone) { keep[i] = 0; if (sg->cls == 0x400) ndel++; continue; }
        }
        /* a part curve whose attributes were changed here (core_ui cui_attr.c): colour +6, level +8, width +0x10, styles +0x18 / +0x1c
           (mastercam.dll FUN_18046a420 writes both style fields) */
        if (sg->kind == SEG_ENT && (sg->cls == 1 || sg->cls == 2 || sg->cls == 4 || sg->cls == 8 || sg->cls == 0x80) && sg->len >= 4 + 0x20)
            for (int k = 0; k < F->nents; k++) { const Ent *en = &F->ents[k];
                if (!en->type || en->created || (!en->attr_edited && !en->blank_edited) || en->idn != sg->id) continue;
                uint8_t *rr = m.d + sg->off + 4;
                if (en->blank_edited) rr[5] = (uint8_t)((rr[5] & ~1) | (en->blanked ? 1 : 0));   /* sel bit 0x100 (BlankEptr) */
                if (!en->attr_edited) break;
                rr[6] = (uint8_t)en->color; w32(rr + 8, (uint32_t)en->level); wd(rr + 0x10, en->width >= 1 ? en->width : 1.0);
                w16(rr + 0x18, (uint16_t)en->ln_style); w16(rr + 0x1c, (uint16_t)(en->type == E_POINT ? en->pt_style : en->ln_style)); break; }
        if (sg->kind == SEG_ENT && (sg->cls == 0x10 || sg->cls == 0x20 || sg->cls == 0x40) && sg->len >= 4 + 0x20)   /* a part note / dimension whose
                                                                      colour / level / attributes changed here (E_NOTE / E_DIM: the header as the curves') */
            for (int k = 0; k < F->nents; k++) { const Ent *en = &F->ents[k];
                if (en->type == E_NOTE && !en->created && en->idn == sg->id && en->nt >= 0 && en->nt < F->nnotes && F->notes[en->nt].edited && sg->len == 4 + 0x1c8)
                    memcpy(m.d + sg->off + 4 + 0x68, F->notes[en->nt].E + 0x68, 0x1c8 - 0x68);   /* de-associated here (DM-4): its body as changed */
                if (!ENT_DRAFTING(en->type) || en->created || !en->attr_edited || en->idn != sg->id) continue;
                uint8_t *rr = m.d + sg->off + 4; rr[6] = (uint8_t)en->color; w32(rr + 8, (uint32_t)en->level);
                note_attr_patch(rr, en); break; }
        if (sg->kind != SEG_ENT || (sg->cls != 1 && sg->cls != 2 && sg->cls != 4 && sg->cls != 0x10 && sg->cls != 0x20 && sg->cls != 0x40 && sg->cls != 0x100000)) continue;   /* a deleted
                                                                      part dimension (E_DIM: delete_ent, no memory-table entries) goes too; a deleted
                                                                      part mesh (PMESH_ID, its data inside the record's length) goes too; a deleted
                                                                      part note (E_NOTE): its record goes, its memory-table entries below */
        for (int k = 0; k < F->nents; k++) if (!F->ents[k].type && !F->ents[k].created && F->ents[k].idn == sg->id) { keep[i] = 0; ndel++; break; }
    }
    /* ---- header (sub 0x0d): referenced-geometry count, op count, setup / NCI offsets, max id ---- */
    uint8_t *H = m.d + m.seg[hdr].off + 4;
    for (int i = 0; i < m.nseg; i++)                                    /* geometry referenced by the kept ops too */
        if (keep[i] && m.seg[i].kind == SEG_ENT && m.seg[i].cls == 0x4000 && m.seg[i].sub == 2) {
            const uint8_t *t = m.d + m.seg[i].off + 4; int kind = (int16_t)rd16(t + 0x90);
            /* kind 4 too: [measured] the header's +0x6c equals the number of entities with a reference count (+0x38) > 0 in the 2017
               corpus parts with 3D ops, and those include the surfaces / solids named by kind 4 records (e.g. WATERLINE.mcam: 182 = its
               182 drive surfaces, no chain; formats/surface_selection.md 6 "S6") */
            if (kind == 7 || kind == 1 || kind == 4) { refs = xrealloc(refs, sizeof(int32_t) * (nref + 1)); refs[nref++] = (int32_t)rd32(t + 0x6c); }
        }
    int ndist = 0; for (int i = 0; i < nref; i++) { int seen = 0; for (int j = 0; j < i && !seen; j++) seen = refs[j] == refs[i]; if (!seen && refs[i]) ndist++; }
    McwInsert ins3[3] = { { first_geo_slot, geob.b, geob.n }, { op_slot, opb.b, opb.n }, { tp_slot, tpb.b, tpb.n } };
    memcpy(insv, ins3, sizeof ins3);
    /* the memory table rewritten when notes were made or deleted here: the base part's entries without those of the deleted part notes
       (mTableDeleteNote frees them, core_draft_rec2.c 2310-2370), the new notes' entries, the base part's terminator (id 0) */
    Buf mtb = { 0 }; int ndelnote = 0;
    for (int k = 0; k < F->nnotes; k++) { int e = F->notes[k].ent; if (e >= 0 && e < F->nents && !F->ents[e].type && !F->ents[e].created) ndelnote++; }
    if (mt_seg >= 0 && (mtnew.n || ndelnote || nnote_ed)) {
        const uint8_t *b = m.d + m.seg[mt_seg].off; size_t o = 0, L = m.seg[mt_seg].len;
        while (o + 0x28 <= L) {
            int32_t id = (int32_t)rd32(b + o); uint64_t sz = (uint64_t)rd64(b + o + 0x10);
            if (!id) break;
            int gone_mt = 0;
            for (int k = 0; k < F->nnotes && !gone_mt; k++) { int e = F->notes[k].ent;
                if (e < 0 || e >= F->nents || F->ents[e].type || F->ents[e].created) continue;
                for (int q = 0; q < F->notes[k].nmt && !gone_mt; q++) gone_mt = F->notes[k].mt[q].id == id; }
            const NoteMt *ed = NULL;                                   /* an entry of a part note de-associated here: its bytes as changed */
            for (int k = 0; k < F->nnotes && !gone_mt && !ed; k++) { int e = F->notes[k].ent;
                if (!F->notes[k].edited || e < 0 || e >= F->nents || !F->ents[e].type || F->ents[e].created) continue;
                for (int q = 0; q < F->notes[k].nmt; q++) if (F->notes[k].mt[q].id == id && F->notes[k].mt[q].n == sz) { ed = &F->notes[k].mt[q]; break; } }
            if (ed) { put(&mtb, b + o, 0x28); put(&mtb, ed->p, ed->n); }
            else if (!gone_mt) put(&mtb, b + o, 0x28 + (size_t)sz);
            o += 0x28 + (size_t)sz;
        }
        put(&mtb, mtnew.b, mtnew.n);
        put(&mtb, b + o, L - o);                                       /* the terminator as stored */
        keep[mt_seg] = 0;
        insv[ninsv].before = mt_seg; insv[ninsv].bytes = mtb.b; insv[ninsv].len = mtb.n; ninsv++;
    }
    free(mtnew.b);
    if (noteb.n) {                                                     /* the new notes' records: with the geometry, but not before the table */
        insv[ninsv].before = mt_seg + 1 > first_geo_slot ? mt_seg + 1 : first_geo_slot; insv[ninsv].bytes = noteb.b; insv[ninsv].len = noteb.n; ninsv++;
    }
    if (plm_new) { insv[ninsv].before = plm_seg; insv[ninsv].bytes = plm_new; insv[ninsv].len = plm_n; ninsv++; }
    if (tlm_new) { insv[ninsv].before = tlm_seg; insv[ninsv].bytes = tlm_new; insv[ninsv].len = tlm_n; ninsv++; }
    if (lvl_new) { insv = xrealloc(insv, sizeof(McwInsert) * (size_t)(ninsv + 1)); insv[ninsv].before = lvl_seg; insv[ninsv].bytes = lvl_new; insv[ninsv].len = lvl_n; ninsv++; }
    if (prb_new) { insv = xrealloc(insv, sizeof(McwInsert) * (size_t)(ninsv + 1)); insv[ninsv].before = prb_seg; insv[ninsv].bytes = prb_new; insv[ninsv].len = prb_n; ninsv++; }
    if (sldb.n) {                                                      /* the new solids' section 13 segments: after the part's own solids (section
                                                                          13 is in reverse DB order and the new SOLID_IDs come first in the DB),
                                                                          else before the setup record (ASSOC 7, section 14) */
        int at = -1;
        for (int i = 0; i < m.nseg; i++) if (m.seg[i].kind == SEG_SOLID_TAIL) at = i + 1;
        for (int i = 0; at < 0 && i < m.nseg; i++) if (m.seg[i].kind == SEG_ENT && m.seg[i].cls == 0x4000 && m.seg[i].sub == 7) at = i;
        if (at < 0) at = first_assoc;
        insv = xrealloc(insv, sizeof(McwInsert) * (size_t)(ninsv + 1)); insv[ninsv].before = at; insv[ninsv].bytes = sldb.b; insv[ninsv].len = sldb.n; ninsv++;
    }
#undef REVOP
    /* ---- the solids that got a whole-body SldToolPOp (see sldtoolp_whole_bytes): their XT + trailer + history segment rewritten with the
       ops appended. McOpsFile write FUN_18026dc50 (decomp/solid_history/h1_read_save_regen.c l.774-890): u8 +0xc, u8 +0xe, u32 +0x10,
       u32 +0x14 (history position, FUN_180267170: + 1 per appended op), u64 +0x20, u32 count (+0x38), then per op u32 type, u32 size
       (slot 19), the bytes (slot 21). The XT is not touched (a toolpath op adds no geometry). The solid's name edits (solid_patch, in
       place) go first so the copy has them. ---- */
    if (anysolid) { solid_patch(&m, F); anysolid = 0; }
    /* ---- part solids with an op of their history edited here (core_ui cui_pedit.c, formats/solid_history.md 10): as sld_save_solids writes
       every solid (FUN_1800c6d20) - the SOLIDXMT record with the XT's size (+0x168), then the XT of the current body (PK_PART_transmit; here the
       replayed body's, viewer/occt/occt_xt.cpp), u32 N and the name (the stored trailer), the McOpsFile (mc_save_opsfile: the stored ops with
       the edited op's P); the SOLID_ID record's box (+0x78 / +0x90, as for a solid made here). The rest of both records stays as stored. ---- */
    uint8_t *petail[64]; size_t petail_n[64]; int petail_seg[64], petail_ins[64], npet = 0;
    for (int k = 0; k < F->nsolids && npet < 64; k++) {
        const Solid *so = &F->solids[k]; if ((!so->hedit && !so->cedit && !fbm_hist[k]) || so->xnew || so->deleted || !so->ops_raw || (!so->xt && so->xt_size)) continue;   /* xt_size 0: a Pattern's tool solid, its history only (cui_pedit.c pe_pat_sync); cedit (mp-colors): colours changed, the box stays */
        const uint8_t *ops = fbm_hist[k] ? fbm_hist[k] : so->ops_raw; size_t opsn = fbm_hist[k] ? fbm_hist_n[k] : so->ops_n;   /* fbm_hist: a regenerated FBM Drill's history op (above) */
        for (int i = 0; i + 1 < m.nseg; i++) {
            const McwSeg *x = &m.seg[i], *t = &m.seg[i + 1];
            if (x->kind != SEG_ENT || x->cls != 0x20000 || x->len < 4 + 0x16c || t->kind != SEG_SOLID_TAIL) continue;
            uint8_t *se = m.d + x->off + 4;
            if (strncmp((const char *)se + 0x68, so->name, 0x100)) continue;
            size_t oxn = rd32(se + 0x168), nl = se[0x49] > 0x1b ? 0x100 : 0x40;
            if (oxn + 4 + nl > t->len) break;
            size_t nn = so->xt_size + 4 + nl + opsn; uint8_t *b = xmalloc(nn);
            if (so->xt) memcpy(b, so->xt, so->xt_size);
            memcpy(b + so->xt_size, m.d + t->off + oxn, 4 + nl); memcpy(b + so->xt_size + 4 + nl, ops, opsn);
            w32(se + 0x168, (uint32_t)so->xt_size);
            keep[i + 1] = 0;
            insv = xrealloc(insv, sizeof(McwInsert) * (size_t)(ninsv + 1)); insv[ninsv].before = i + 1; insv[ninsv].bytes = b; insv[ninsv].len = nn;
            petail[npet] = b; petail_n[npet] = nn; petail_seg[npet] = i + 1; petail_ins[npet] = ninsv; npet++; ninsv++;
            break;
        }
        for (int i = 0; i < m.nseg; i++) {
            const McwSeg *x = &m.seg[i];
            if (x->kind != SEG_ENT || x->cls != 0x10000 || x->len < 4 + 0xac) continue;
            uint8_t *e = m.d + x->off + 4;
            if ((int32_t)rd32(e + 0x34) != so->idn) continue;
            if (so->hedit && so->toolchg) w16(e + 0x70, (uint16_t)((e[0x70] | e[0x71] << 8) & ~4) | (so->tool ? 4 : 0));   /* sld_solid_is_tool 0x1800ccef0 / _is_not_tool 0x1800ccdd0: ent+0x70 bit 4 */
            if (so->hedit != 1 || !so->xt_size) break;   /* (2: only operation names changed - the box as stored) */
            for (int a = 0; a < 3; a++) { wd(e + 0x78 + 8 * a, so->hbox[a]); wd(e + 0x90 + 8 * a, so->hbox[3 + a]); }
            break;
        }
    }
    uint8_t *sldtail[64]; int nsldtail = 0;
    for (int u = 0; u < nnewsld; u++) {
        int done = 0; for (int w = 0; w < u; w++) done |= newsld[w].solid == newsld[u].solid;
        if (done) continue;
        const Solid *so = &F->solids[newsld[u].solid];
        for (int i = 0; i + 1 < m.nseg; i++) {
            const McwSeg *x = &m.seg[i], *t = &m.seg[i + 1];
            if (x->kind != SEG_ENT || x->cls != 0x20000 || x->len < 4 + 0x16c || t->kind != SEG_SOLID_TAIL) continue;
            const uint8_t *se = m.d + x->off + 4;
            if (strncmp((const char *)se + 0x68, so->name, 0x100)) continue;
            size_t at = rd32(se + 0x168) + 4 + (se[0x49] > 0x1b ? 0x100 : 0x40);   /* the ops block (formats/solid_history.md 1.2) */
            const uint8_t *src = m.d + t->off; size_t slen = t->len;    /* (the tail rebuilt above for an edited solid: that one, its insertion dropped) */
            for (int q = 0; q < npet; q++) if (petail_seg[q] == i + 1) { src = petail[q]; slen = petail_n[q]; insv[petail_ins[q]].len = 0; }
            if (at + 22 > slen) break;
            int nadd = 0, ncp = 0; for (int w = u; w < nnewsld; w++) if (newsld[w].solid == newsld[u].solid) nadd++;
            size_t nn = slen; for (int w = u; w < nnewsld; w++) if (newsld[w].solid == newsld[u].solid) {
                if (newsld[w].fbm) { uint8_t *fx; nn += 8 + newsld[w].fbm->sldop(0, 0, 0, newsld[w].fbm->sldpar, newsld[w].fbm->hole, newsld[w].fbm->nhole, &fx); free(fx); }
                else if (newsld[w].copy_of > 0) { ncp++; nn += slen - at; }   /* (room: not more than the whole block) */
                else nn += 8 + sldtoolp_write(NULL, 0, 0, 0, NULL, 0, 0, 0, newsld[w].nf, NULL, NULL, NULL); }
            uint8_t *b = xmalloc(nn); memcpy(b, src, slen);
            uint8_t *h = b + at; int64_t septr = rd64(h + 10);
            size_t o = slen;
            for (int w = u; w < nnewsld; w++) if (newsld[w].solid == newsld[u].solid && !newsld[w].copy_of) {
                if (newsld[w].fbm) { uint8_t *fx; uint32_t z = newsld[w].fbm->sldop((uint64_t)septr, (uint32_t)newsld[w].op_id, newsld[w].link, newsld[w].fbm->sldpar, newsld[w].fbm->hole, newsld[w].fbm->nhole, &fx);
                    w32(b + o, 0x1b); w32(b + o + 4, z); memcpy(b + o + 8, fx, z); free(fx); o += 8 + z; continue; }   /* UpdateSolidOperation FUN_1800c7360 */
                /* SS-5: the face list (sldtoolp_write = sldtoolp_whole_bytes for none: the corpus' 30 SldToolPOps rewrite byte for byte) */
                size_t z = sldtoolp_write(NULL, 0, 0, 0, NULL, 0, 0, 0, newsld[w].nf, NULL, NULL, NULL);
                w32(b + o, 0x18); w32(b + o + 4, (uint32_t)z);
                sldtoolp_write(b + o + 8, septr, newsld[w].op_id, 0x1c, NULL, newsld[w].link, newsld[w].whole, newsld[w].whole ? newsld[w].type : 0, newsld[w].nf, newsld[w].ids, newsld[w].pts, newsld[w].types);
                o += 8 + z;
            }
            w32(h + 6, rd32(h + 6) + (uint32_t)(nadd - ncp)); w32(h + 18, rd32(h + 18) + (uint32_t)(nadd - ncp));
            if (ncp) o = sld_put_copies(b, at, o, se[0x49], newsld, nnewsld, newsld[u].solid);
            nn = o;
            keep[i + 1] = 0;
            insv = xrealloc(insv, sizeof(McwInsert) * (size_t)(ninsv + 1)); insv[ninsv].before = i + 1; insv[ninsv].bytes = b; insv[ninsv].len = nn; ninsv++;
            if (nsldtail < 64) sldtail[nsldtail++] = b;
            break;
        }
    }
    for (int u = 0; u < nnewsld; u++) { free(newsld[u].ids); free(newsld[u].pts); free(newsld[u].types); }   /* SS-5's face lists */
    /* ---- the NCI sections of the ops computed here (formats/nci_save.md 4). bnci_section (mccore @180088880) deletes the op's old section
       and writes the new one at the end of the session NCI file (bnci_wr_sos seeks to the end, decomp/nciw/core_wr.c l.2785); save_db copies
       every valid section in that file's order (decomp/mccore_fileio.c l.1400-1490), each record by bnci_write_to_disk (+0x10 = its offset
       in the part file). So: the replaced ops' sections are left out (above, in_dropped), the new ones follow the kept ones; an NCI_ID
       record (ASSOC 5, all zero but its header: save_db l.1381-1387, measured 16 / 16 user parts) precedes them when the base has none.
       The op's record: +0xe8 / +0xec = the -2 / -3 positions (bnci_wr_sos / bnci_wr_eos: op +0x80 / +0x84; the loader resets them,
       FUN_1802cfb60), +0xfc = 0 (FUN_180103fb0, decomp/mccore_filter.c l.3554-3556: op +0x94 cleared after the -3 record). An op the
       writer refuses stays as before: dirty, no section. ---- */
    int nnciw = 0, nipw = 0, nipx = 0, nci_ins = -1, add_nciid = 0;   /* nipw: of them the regenerated stored Block Drills (nci_inplace) and Transforms (nipx of them) */ Buf ncib = { 0 }; size_t nci_X = 0;
    if (nnpend || nipseg || nprbp || nlkw) {
        int at = m.nseg; for (int i = 0; i < m.nseg; i++) if (m.seg[i].kind == SEG_NCI && m.seg[i].sub == 0x7fff) { at = i; break; }
        insv = xrealloc(insv, sizeof(McwInsert) * (size_t)(ninsv + 1)); nci_ins = ninsv;
        insv[ninsv].before = at; insv[ninsv].bytes = NULL; insv[ninsv].len = 0; ninsv++;
        nci_X = ins_out_off(&m, keep, insv, ninsv, nci_ins);           /* the block's place does not depend on its length */
        add_nciid = nci_id < 0;
        if (add_nciid) {   /* 0xb2 bytes; 0xba in a 2018 part (all 65 NCI_ID records of the 2018 twins; zero past the header as in 2017, formats/mcam_2018.md 2) */
            uint32_t nn = y18 ? 0xba : 0xb2; uint8_t r[4 + 0xba]; memset(r, 0, sizeof r); w32(r, nn); head(r + 4, 0x4000, 1, 5, 0, 0, 0, 0, 0, major, minor, 0); put(&ncib, r, 4 + nn); }
        size_t sec0 = ncib.n;
        /* the records the writers read (groups: 20016 material / 20018 group name, wr_views; planes: 20010 .. 20015): the part as this save
           writes them. A new part, or machine groups made / changed here: the base file has not those groups (before 2026-12-19 a new
           part's sections had no 20010 .. 20019 at all), so they come from the save's image without its ops (mcam_post_image, as
           POST-WO2's numbering) */
        const char *psrc = src && src[0] && !fresh ? src : NULL; char pimg[600] = "";
        int pmade = 0; for (int i = 0; i < F->nplanes_list; i++) pmade |= F->planes_list[i].made;   /* (and the lathe Tplanes made here) */
        if (!psrc || (!strcmp(src, F->path) && (F->nmga || F->grp_dirty || pmade))) {
            const char *td = getenv("TMPDIR"); char im[300];
            snprintf(pimg, sizeof pimg, "%s/apprenticecam-nciw-%d.mcam", td && td[0] ? td : "/tmp", (int)getpid());
            if (mcam_post_image(F, pimg, im, sizeof im)) psrc = pimg;
        }
        NciwPart *P = nciw_part_load(psrc);
        if (pimg[0]) remove(pimg);
        int metric = mcam_is_metric(F);
        /* the kept lathe ops whose new section the writer refuses (a Mill-Turn group's setup stock size, ...): the stored section stays where it was
           (keep[]; the loader resets +0xe8 / +0xec, FUN_1802cfb60), the op dirty as before; the block's place is computed again */
        for (int u = 0; u < nlkw; u++) {
            uint8_t *e = m.d + m.seg[lkw_seg[u]].off + 4; uint32_t en = (uint32_t)(m.seg[lkw_seg[u]].len - 4); const CamOp *op = ops[lkw_op[u]];
            uint8_t *e7 = e; if (y18) { e7 = xmalloc(en); en = mcam_op_rec(0x14, e, en, e7); }   /* the writer reads the 2017 layout */
            NciwOp no = { e7, en, NULL, 0, F, metric, 0, NULL, 0 }; NciwBuf sec = { 0 }; NciwStats st; memset(&st, 0, sizeof st); char e2[300] = "";
            int ok = en >= 0x2938 && lnciw_section_ids(F, ltl_idn, op->lf_uid, P, &no, op->m, op->nm, &LNCIW_EXTRA(op), &sec, &st, e2, sizeof e2);
            if (ok && y18) { const char *why = NULL; size_t wn = 0; uint8_t *wb = mcam_nci_widen(sec.b, sec.n, &wn, &why); if (!wb) { ok = 0; snprintf(e2, sizeof e2, "%s", why); } free(wb); }
            free(sec.b); if (y18) free(e7);
            if (ok) continue;
            int kept = 0; for (int i = lkw_s0[u]; i >= 0 && i < m.nseg; i++) { keep[i] = 1; kept = 1; if (m.seg[i].kind == SEG_NCI && m.seg[i].sub == -3) break; }
            NOTE("%s%s: its new toolpath is not saved (%s) - %s", notes[0] ? "; " : "", cam_op_label(op), en >= 0x2938 ? e2 : "short record",
                 kept ? "saved dirty with the stored one" : "it opens with the red X");
            e[0xfc + (y18 ? 8 : 0)] = 1;
            lkw_seg[u] = lkw_seg[nlkw - 1]; lkw_op[u] = lkw_op[nlkw - 1]; lkw_s0[u] = lkw_s0[nlkw - 1]; nlkw--; u--;
            nci_X = ins_out_off(&m, keep, insv, ninsv, nci_ins);
        }
        /* which ops: Mastercam's engines write a section-start block (bnci_wr_sof) + 1002 per pass - in the user parts 128 / 149 Contour,
           8 / 41 2D High Speed and 1 / 1 Pocket sections hold several (formats/nci_save.md 6) - and Reverse toolpath takes each 1000-1002 as
           one pass (formats/reverse_toolpath.md 3.3). Where an engine starts a new block is decoded for Drill only (bnci_drill: one
           bnci_wr_sof, at the first cycle, decomp/mcmill_all.c l.69999; nci_writer.md 10) and, ported with Move.sof (nci_save.md 7), for
           Pocket's section starts (wr_pock_toolpath l.316183) and the standard 2D Contour's passes (FUN_180045770 l.6732; NS-4) and the 2D High Speed Dynamic region path (nci_save.md 7.3) - CamOp.nci_blocks:
           the op went through them - the gate is lifted for those,
           and Thread Mill (FUN_180236810 l.386105: one block, at the first point's first pass; nci_save.md 7.4),
           Facing, Circle Mill, Helix Bore and Slot Mill (nci_save.md 7.5; the last three checked against mcmill.dll, tools/tests/hs_dll_oracle.py)
           (user decision NS-1: per op type where the block placement matches every corpus section whose moves regenerate identically).
           MCAMUI_SAVE_NCI=all (ours, testing) writes every op the writer takes */
        const char *sw = getenv("MCAMUI_SAVE_NCI"); int all = sw && !strcmp(sw, "all");
        int nkept = 0;
        for (int k = 0; k < nops; k++) if (ops[k]->fbm && ops[k]->fbm->state == 2 && !y18) {   /* a new FBM Drill parent: its section, not dirty (FUN_1800b80c0, mm l.128588-128600) */
            struct FbmOp *fb = ops[k]->fbm; uint8_t *e = opb.b + fb->at + 4; long base = (long)(nci_X + ncib.n); fb->state = 0;
            NciwOp no = { e, fb->recn, NULL, 0, F, metric, base, NULL, 0 }; NciwBuf sec = { 0 }; NciwStats st; memset(&st, 0, sizeof st); char e2[300] = "";
            if (nciw_section(P, &no, NULL, 0, &sec, &st, e2, sizeof e2)) { w32(e + 0xe8, (uint32_t)base); w32(e + 0xec, (uint32_t)(base + st.eos_off)); e[0xfc] = 0; put(&ncib, sec.b, sec.n); nnciw++; }
            free(sec.b);
        }
        for (int u = 0; u < nnpend; u++) {
            const NciPend *np = &npend[u]; const CamOp *op = ops[np->k]; const uint8_t *oldv = op->nci_op ? op->nci_rec : NULL;
            if (op->nci_op) op = op->nci_op;
            uint8_t *e18 = opb.b + np->rec_at + 4, *e = e18; uint32_t recn = np->recn;
            int oc_ = (uint16_t)rd16(e18 + 0x6c), lathe = ((uint16_t)(oc_ - 0x3c) <= 12 || (uint16_t)(oc_ - 0xc9) <= 0x23) && op->p.type != CAM_MANUAL;   /* op_is_lathe @1800c6060 */   /* a lathe op made here (LATHE_NCIQ): its moves are in the NCI frame */
            if (y18) { e = xmalloc(recn); recn = mcam_op_rec(0x14, e18, recn, e); }   /* the writer reads the 2017 layout (Op.raw's) */
            /* Manual Entry (17): bnci_manual_entry writes no section start (decomp/mcmill_all.c l.284762-284790: bnci_wr_1005 per
               line only); Point (19): bnci_point_toolpath one, at its first point (l.294030; gen_point's Move.sof, nci_blocks) */
            if (!all && !lathe && rd16(e + 0x6c) != 2 && rd16(e + 0x6c) != 17 && !((rd16(e + 0x6c) == 19 || rd16(e + 0x6c) == 3 || rd16(e + 0x6c) == 1 || rd16(e + 0x6c) == 134 || rd16(e + 0x6c) == 100 || rd16(e + 0x6c) == 102 || rd16(e + 0x6c) == 105 || rd16(e + 0x6c) == 106 || rd16(e + 0x6c) == 18) && op->nci_blocks)) { nkept++; if (y18) free(e); continue; }
            const uint8_t *t = tlc[np->k]; uint32_t tn = t ? 0x700 : 0;   /* its new TL_ID, another op's new one of its slot, else the part's */
            for (int q = 0; !t && q < nops; q++) if (tlc[q] && rd32(tlc[q] + 0x2cc) == rd32(e + 0x5ac)) { t = tlc[q]; tn = 0x700; }
            Move *mv = xmalloc(sizeof(Move) * (size_t)op->nm); memcpy(mv, op->m, sizeof(Move) * (size_t)op->nm);
            if (!lathe && !cam_op_top(&op->p)) for (int q = 0; q < op->nm; q++) {   /* world -> op coordinates (wpt_to_op, as nci_write.c nciw_view) */
                double w[3] = { mv[q].p.x, mv[q].p.y, mv[q].p.z }, c[3]; cam_plane_w2v(op->p.tplane, op->p.torg, w, c);
                mv[q].p.x = c[0]; mv[q].p.y = c[1]; mv[q].p.z = c[2]; }
            long base = (long)(nci_X + ncib.n);
            uint8_t *eo = NULL; if (oldv) { eo = xmalloc(recn); memcpy(eo, e, recn); mcam_op_vals_copy(eo, oldv); }   /* the section keeps the values it was made with */
            NciwOp no = { eo ? eo : e, recn, t, tn, F, metric, base, np->tp, np->tpn };
            NciwBuf sec = { 0 }; NciwStats st; memset(&st, 0, sizeof st); char e2[300] = "";
            if (op->p.type == CAM_MANUAL ? nciw_manual_section(P, &no, op->man_text, &sec, &st, e2, sizeof e2)
                : lathe ? lnciw_section_ids(F, ltl_idn, op->lf_uid, P, &no, mv, op->nm, &LNCIW_EXTRA(op), &sec, &st, e2, sizeof e2)   /* POST-LNCI: as the app's post
                                                                     (nci_write.c nciw_view): CLNciFmt's section, 20112 with Mastercam 2017's %MCAMDIR% */
                : nciw_section(P, &no, mv, op->nm, &sec, &st, e2, sizeof e2)) {
                if (y18) {   /* the section in the 2018 record layout (mcam_nci_widen; formats/mx_display.md 6), the -3 record's place in it */
                    const char *why = NULL; size_t wn = 0; uint8_t *wb = mcam_nci_widen(sec.b, sec.n, &wn, &why);
                    if (!wb) { NOTE("%s%s: toolpath not saved (%s) - it opens with the red X", notes[0] ? "; " : "", cam_op_label(op), why); free(sec.b); free(mv); free(e); free(eo); continue; }
                    long eos = -1; for (size_t o = 0; o + 4 <= wn; o += 2 + (size_t)rd16(wb + o)) { if ((int16_t)rd16(wb + o + 2) == -3) eos = (long)o; if (!rd16(wb + o)) break; }
                    w64(e18 + 0xe8, (uint64_t)base); w64(e18 + 0xf0, (uint64_t)(base + (eos >= 0 ? eos : 0))); e18[0xfc + 8] = 0;
                    put(&ncib, wb, wn); free(wb); nnciw++;
                } else {
                    w32(e + 0xe8, (uint32_t)base); w32(e + 0xec, (uint32_t)(base + st.eos_off)); e[0xfc] = 0;
                    put(&ncib, sec.b, sec.n); nnciw++;
                }
            } else NOTE("%s%s: toolpath not saved (%s) - it opens with the red X", notes[0] ? "; " : "", cam_op_label(op), e2);
            free(sec.b); free(mv); free(eo); if (y18) free(e);
        }
        /* a stored Router Block Drill regenerated here: Mastercam's bnci_regenerate -> bnci_section deletes the op's section and writes
           the new one at the end of the NCI file (above); the op's own record and tp records are not rewritten. Its record keeps every
           byte but +0xe8 / +0xec (the -2 / -3 positions) and +0xfc = 0 (as the new ops' above). The section: nci_write.c nciw_section ->
           blockdrill_section (mcmill bnci_multi_drill; formats/router_blockdrill.md), from the record as stored, the part's tp records of
           the op and its head (ASSOC 0x10 / 0x11 / 3) */
        for (int u = 0; u < nipseg; u++) {
            uint8_t *e = m.d + m.seg[ipseg[u]].off + 4; uint32_t en = (uint32_t)(m.seg[ipseg[u]].len - 4);
            int oi = inplace_op(F, (int32_t)rd32(e + 0x68)); const Op *so = oi >= 0 ? &F->ops[oi] : NULL;
            long base = (long)(nci_X + ncib.n);
            if (!so) {                                                   /* a Transform: the section made here (xfop_section: -2 .. -3) */
                int xi = xf_nosec_op(F, &m, (int32_t)rd32(e + 0x68)); if (xi < 0) continue;
                const Op *xo = &F->ops[xi]; long eos = 0;
                for (size_t o = 0; o + 4 <= xo->nci_n; o += 2 + (size_t)rd16(xo->nci + o)) { if ((int16_t)rd16(xo->nci + o + 2) == -3) eos = (long)o; if (!rd16(xo->nci + o)) break; }
                w32(e + 0xe8, (uint32_t)base); w32(e + 0xec, (uint32_t)(base + eos)); e[0xfc] = 0;
                put(&ncib, xo->nci, xo->nci_n); nnciw++; nipw++; nipx++; continue;
            }
            NciwOp no = { so->raw, so->raw_n, NULL, 0, F, metric, base, NULL, 0 };
            NciwBuf sec = { 0 }; NciwStats st; memset(&st, 0, sizeof st); char e2[300] = "";
            if (en >= 0x100 && nciw_section(P, &no, NULL, 0, &sec, &st, e2, sizeof e2)) {
                w32(e + 0xe8, (uint32_t)base); w32(e + 0xec, (uint32_t)(base + st.eos_off)); e[0xfc] = 0;
                put(&ncib, sec.b, sec.n); nnciw++; nipw++;
            } else { NOTE("%soperation %d: Router Block Drill toolpath not saved (%s) - it opens with the red X", notes[0] ? "; " : "", so->id, e2); e[0xfc] = 1; }
            free(sec.b);
        }
        for (int u = 0; u < nlkw; u++) {                                 /* the kept lathe ops regenerated here (lathe_kept_nci): the record as patched */
            uint8_t *e = m.d + m.seg[lkw_seg[u]].off + 4; uint32_t en = (uint32_t)(m.seg[lkw_seg[u]].len - 4); const CamOp *op = ops[lkw_op[u]];
            uint8_t *e7 = e; if (y18) { e7 = xmalloc(en); en = mcam_op_rec(0x14, e, en, e7); }   /* the writer reads the 2017 layout */
            long base = (long)(nci_X + ncib.n);
            NciwOp no = { e7, en, NULL, 0, F, metric, base, NULL, 0 }; NciwBuf sec = { 0 }; NciwStats st; memset(&st, 0, sizeof st); char e2[300] = "";
            if (en >= 0x2938 && lnciw_section_ids(F, ltl_idn, op->lf_uid, P, &no, op->m, op->nm, &LNCIW_EXTRA(op), &sec, &st, e2, sizeof e2)) {
                if (y18) {   /* the section in the 2018 record layout (mcam_nci_widen), the record's u64 -2 / -3 positions and +0x104 (as the new ops' below) */
                    const char *why = NULL; size_t wn = 0; uint8_t *wb = mcam_nci_widen(sec.b, sec.n, &wn, &why);
                    long eos = -1; for (size_t o = 0; wb && o + 4 <= wn; o += 2 + (size_t)rd16(wb + o)) { if ((int16_t)rd16(wb + o + 2) == -3) eos = (long)o; if (!rd16(wb + o)) break; }
                    w64(e + 0xe8, (uint64_t)base); w64(e + 0xf0, (uint64_t)(base + (eos >= 0 ? eos : 0))); e[0xfc + 8] = 0;
                    put(&ncib, wb, wn); free(wb);
                } else {
                    w32(e + 0xe8, (uint32_t)base); w32(e + 0xec, (uint32_t)(base + st.eos_off)); e[0xfc] = 0;
                    put(&ncib, sec.b, sec.n);
                }
                nnciw++; nlkw_w++;
            } else { NOTE("%s%s: toolpath not saved (%s) - it opens with the red X", notes[0] ? "; " : "", cam_op_label(op), e2); e[0xfc + (y18 ? 8 : 0)] = 1; }   /* (not after the pre-pass) */
            free(sec.b); if (y18) free(e7);
        }
        for (int u = 0; u < nprbp; u++) {                                /* the Probe ops made here: probe_nci.c probe_op_section on the record and the tool written above */
            uint8_t *e = opb.b + prbp[u].at + 4; const Op *x = &F->ops[prbp[u].op]; long base = (long)(nci_X + ncib.n);
            if (x->regen) continue;                                      /* (dirty: no NCI saved) */
            const uint8_t *t = NULL; char e2[300] = ""; uint8_t *sec = NULL; size_t sn = 0;
            if (prbp[u].tlk >= 0) for (size_t o = 0; o + 4 <= tpb.n; o += 4 + (size_t)rd32(tpb.b + o)) {
                const uint8_t *c = tpb.b + o + 4; if (rd32(c) == 0x4000 && rd32(c + 0x2c) == 3 && rd32(c + 0x2cc) == rd32(e + 0x5ac)) { t = c; break; } }
            if (y18) { NOTE("%sProbe operation %d: toolpath not saved (a 2018 part) - it opens with the red X", notes[0] ? "; " : "", prbp[u].op + 1); continue; }
            if (!mcam_probe_section_fn) { NOTE("%sProbe operation %d: toolpath not saved (no Probe writer in this program)", notes[0] ? "; " : "", prbp[u].op + 1); continue; }
            if (mcam_probe_section_fn(F, P, x->id, e, 0x2938, t, t ? 0x700 : 0, base, &sec, &sn, e2, sizeof e2)) { NOTE("%sProbe operation %d: toolpath not saved (%s) - it opens with the red X", notes[0] ? "; " : "", prbp[u].op + 1, e2); continue; }
            long eos = 0; for (size_t o = 0; o + 4 <= sn; o += 2 + (size_t)rd16(sec + o)) { if ((int16_t)rd16(sec + o + 2) == -3) eos = (long)o; if (!rd16(sec + o)) break; }
            w32(e + 0xe8, (uint32_t)base); w32(e + 0xec, (uint32_t)(base + eos)); e[0xfc] = 0; put(&ncib, sec, sn); free(sec); nnciw++;
        }
        free(prbp); prbp = NULL;
        nciw_part_free(P);
        if (nkept) NOTE("%s%d operation(s) written without their toolpath (where Mastercam starts a new NCI pass is NOT DECODED for their type)", notes[0] ? "; " : "", nkept);
        if (nnciw) { insv[nci_ins].bytes = ncib.b; insv[nci_ins].len = ncib.n; }
        else { ncib.n = 0; add_nciid = 0; }
        nci_X += add_nciid ? sec0 : 0;                                  /* the first section's offset */
    }
    for (int u = 0; u < nnpend; u++) free(npend[u].tp);
    free(npend); for (int k = 0; tlc && k < nops; k++) free(tlc[k]); free(tlc);
    /* the header's setup / NCI positions and max id: 2017 u32 +0x74 / +0x78 / +0x7c; a 2018 header (0x90 bytes) holds them as u64 +0x78 /
       +0x80 / +0x88 (+0x74 = 0) - measured on the 262 2018 twins: +0x78 = a record's offset, +0x80 = the first NCI record's offset (66 /
       66 parts with NCI), +0x88 = the largest ent idn (262 / 262), formats/mcam_2018.md 2 */
    uint8_t *Hs = H + (y18 ? 0x78 : 0x74), *Hn = H + (y18 ? 0x80 : 0x78), *Hi = H + (y18 ? 0x88 : 0x7c);
#define HPUT(p, v) do { if (y18) w64((p), (uint64_t)(uint32_t)(v)); else w32((p), (uint32_t)(v)); } while (0)
    uint32_t setup_pos = rd32(Hs), nci_pos = rd32(Hn);   /* the low halves (the files' offsets are < 4 GB) */
#define NEWPOS(pos) new_pos(&m, keep, insv, ninsv, pos)
    w32(H + 0x6c, (uint32_t)ndist);
    w32(H + 0x70, rd32(H + 0x70) + (uint32_t)added - (uint32_t)ndropped);
    if (setup_pos && setup_pos != 0xffffffffu) HPUT(Hs, NEWPOS(setup_pos));
    if (nci_pos && nci_pos != 0xffffffffu) HPUT(Hn, NEWPOS(nci_pos));
    if (nnciw) {   /* +0x78 = the first NCI record (bnci_restore seeks there): ours when no section of the base is left */
        int base_nci = nrevw > 0;
        for (int i = 0; i < m.nseg && !base_nci; i++) base_nci = keep[i] && m.seg[i].kind == SEG_NCI && m.seg[i].sub != 0x7fff;
        if (!base_nci || !nci_pos || nci_pos == 0xffffffffu) HPUT(Hn, nci_X);
    }
    HPUT(Hi, next_idn - 1);
#undef HPUT
#undef NEWPOS
#undef DROPPED
    if (F->stock_dirty) stock_patch(&m, F);
    if (F->grp_dirty) grp_patch(&m, F);
    if (lm_gflag) grp_flag_patch(&m, lm_gid, lm_gflag);
    if (anysolid) solid_patch(&m, F);
    size_t outn; uint8_t *out = mcw_build(&m, keep, insv, ninsv, &outn);
    {   /* every NCI record's +0x10 = its offset in the part: save_db writes each record with bnci_write_to_disk (decomp/mccore_fileio.c l.1488;
           nci_writer.md 2). The kept stored records move when records before them change (the reader overwrites +0x10 anyway,
           bnci_read_from_disk, formats/mcam_write.md 6) */
        uint32_t np = rd32(Hn);
        if (np && np != 0xffffffffu) for (size_t o = np; o + 2 <= outn; ) {
            uint16_t sz = rd16(out + o); if (!sz || o + 2 + sz > outn) break;
            if (sz >= 0x14) w32(out + o + 2 + 0x10, (uint32_t)o);
            o += 2 + (size_t)sz;
        }
    }
    if (!cap) out = op_order_patch(out, outn, F, ops, nops, opid0);
    free(opid0); free(ltl_idn);
    for (int u = 0; u < nwide; u++) free(wide[u]);
    for (int k = 0; k <= F->nsolids; k++) free(fbm_hist[k]); free(fbm_hist); free(fbm_hist_n);
    free(keep); free(mv_old); free(mv_new); free(mv_base); free(dropped_ids); free(insv); for (int u = 0; u < nsldtail; u++) free(sldtail[u]); for (int u = 0; u < npet; u++) free(petail[u]); free(mtb.b); free(noteb.b); free(sldb.b); free(ncib.b);
    int ok = 0;
    {   char tmp[4200]; FILE *o = snprintf(tmp, sizeof tmp, "%s.tmp", dst) < (int)sizeof tmp ? fopen(tmp, "wb") : NULL;
        if (o) { ok = fwrite(out, 1, outn, o) == outn; if (fclose(o) != 0) ok = 0; if (ok && file_replace(tmp, dst) != 0) ok = 0; if (!ok) remove(tmp); }
        if (!ok) snprintf(err, sizeof err, "cannot write %s", dst); }
    free(out);
    char dimnote[96] = "";
    if (newdim) snprintf(dimnote, sizeof dimnote, "%d new dimension(s), ", newdim);
    if (newnote) snprintf(dimnote + strlen(dimnote), sizeof dimnote - strlen(dimnote), "%d new note(s), ", newnote);
    char rednote[160] = "";   /* the ops written with their toolpath (NCI) open as they are; the others with the red X */
    if (nnciw - nipw - nlkw_w) snprintf(rednote, sizeof rednote, " (%d with their toolpath%s)", nnciw - nipw - nlkw_w, added > nnciw - nipw - nlkw_w ? ", the others open with the red X - regenerate them" : "");
    else if (added) snprintf(rednote, sizeof rednote, " (they open with the red X - regenerate them)");
    char prgnote[160] = ""; if (nprgw - nmxw - nxfw - nlcw) snprintf(prgnote, sizeof prgnote, ", %d Probe op(s) regenerated", nprgw - nmxw - nxfw - nlcw);   /* formats/probe.md 15.1 */
    if (nlcw) { size_t l = strlen(prgnote); snprintf(prgnote + l, sizeof prgnote - l, ", %d lathe op(s) with the approach / retract of a Backplot", nlcw); }   /* formats/lathe_nci_records.md 4.9 */
    if (nmxw) { size_t l = strlen(prgnote); snprintf(prgnote + l, sizeof prgnote - l, ", %d Multiaxis Curve op(s) regenerated", nmxw); }   /* formats/mx_curve5ax.md 10 */
    if (nxfw) { size_t l = strlen(prgnote); snprintf(prgnote + l, sizeof prgnote - l, ", %d Transform op(s) regenerated", nxfw); }   /* formats/transform_toolpath.md 8 */
    if (!ok) snprintf(msg, msgn, "%s", err);
    else snprintf(msg, msgn, "wrote %s: %d new entities, %s%d deleted, %d operation(s) added (%d replacing stored ones), %d operation(s) deleted, %d new tool(s), %d tool(s) rewritten, %d reversed%s%s%s%s%s%s", dst, newgeo, dimnote, ndel, added, ndropped - nopgone, nopgone, ntlw, ntoolw, nrevw - nprgw, prgnote, F->stock_dirty ? ", stock setup" : "", F->grp_dirty ? ", group settings" : "",
                  rednote, skipped || notes[0] ? ". " : "", notes);
    /* ours (the save's note): a regenerated stored Transform was counted as a Router Block Drill (found 2026-12-11, sess_post_test xform) */
    if (ok && nipw - nipx) { size_t k = strlen(msg); snprintf(msg + k, msgn - k, "; %d stored Router Block Drill toolpath(s) regenerated", nipw - nipx); }
    if (ok && nlkept > nlkw_w) { size_t k = strlen(msg); snprintf(msg + k, msgn - k, "; %d stored lathe operation(s) saved with their parameters (dirty: regenerate them in Mastercam)", nlkept - nlkw_w); }
    if (ok && nlkw_w) { size_t k = strlen(msg); snprintf(msg + k, msgn - k, "; %d stored lathe operation(s) saved with their new toolpath", nlkw_w); }
    if (ok && nipx) { size_t k = strlen(msg); snprintf(msg + k, msgn - k, "; %d stored Transform toolpath(s) regenerated", nipx); }
    if (ok && F->fix_dirty && !FIX_WRITE) { size_t k = strlen(msg); snprintf(msg + k, msgn - k, "; the fixtures set in Backplot/Verify Options are not written to the part (user decision SIM-FIX2: until a part saved by Mastercam with fixtures confirms the record)"); }
    if (ok && F->nmga) { size_t k = strlen(msg); snprintf(msg + k, msgn - k, "; %d machine group(s) made here written (machine_group.md 6)", F->nmga); }
    if (ok && (nsldw || nsldref)) { size_t k = strlen(msg);
        snprintf(msg + k, msgn - k, "; %d solid(s) made here written%s%d not written%s%s", nsldw, nsldw ? " (Parasolid XT + history) - " : ", ", nsldref, sldwhy[0] ? ": " : "", sldwhy);
        if (sflat[0]) { k = strlen(msg); snprintf(msg + k, msgn - k, "; %s", sflat); } }
    if (ok && !cap && major >= 0x13 && mcam_ext_mismatch(dst, major)) { size_t k = strlen(msg);   /* user decision 2026-11-19 (formats/user_decisions.md) */
        snprintf(msg + k, msgn - k, "\n\n%s", mcam_ext_warning()); }
    mcw_close(&m); free(geob.b); free(opb.b); free(tpb.b); free(refs); free(tlm_new); free(plm_new); free(lvl_new); free(prb_new);
    return ok;
#undef NOTE
}

/* a Mastercam 2017 part (major >= 0x13: a new part, whose base is the 2017 operation defaults library, or a 2017 source) saved under a
   .mcx-9 name: Mastercam's own Save As offers only *.mcam for a 2017 part (33207 "Mastercam 2017 Files (*.mcam)", mainwindow.cpp file
   types), so the name says X9 while the content is 2017. User decision 2026-11-19 (formats/user_decisions.md): warn, suggest .mcam, still
   save. The check and the text are ours (no Mastercam source). */
int mcam_ext_mismatch(const char *dst, int major) {
    size_t n = dst ? strlen(dst) : 0;
    return major >= 0x13 && n >= 6 && !strcasecmp(dst + n - 6, ".mcx-9");
}
const char *mcam_ext_warning(void) {        /* ours (no Mastercam source): user decision 2026-11-19 */
    return "Warning: this is a Mastercam 2017 part (.mcam content) saved under a .mcx-9 (Mastercam X9) name. "
           "Mastercam X9 cannot open it as an X9 part; save it with the .mcam extension instead.";
}

int mcam_save_with_ops(const char *src, const char *dst, const McamFile *F, CamOp **ops, int nops, char *msg, size_t msgn) {
    return mcam_save_part(src, dst, (McamFile *)F, ops, nops, msg, msgn);
}

/* Q19 "Save parameters to defaults file" (formats/opdlg_port_audit.md 22): the operation as Mastercam's dialog op (ToolpathDlg
   +0x20f0 after OnUpdateLocalOp) is handed to WriteOperationToDefaultsFile (mccore 0x180896fc0, decomp/b12/tpdlg_all.c l.6834).
   Here that op is the record this program's .mcam save writes for OP (mcam_save_part above), without the part-level fields the
   save adds (record header, ids, chain counts, group, tool slot allocation, tab / point / chain records): TMPL = OP's own stored
   record (OWN: an edited Mastercam op, the save's keep_seq) or the defaults file's op of its type (an op made here: the save's
   template too, find_op on the defaults library). E (0x2938 ent bytes) gets: the comment, the program # / sequence start and
   step of a new op (OMsetOperationToMachine, as the save), its planes, the holder reference of a new op (0), the op_tool_info
   block (the part tool's, its slot kept; the op's feeds / rpm / coolant) and op_fields_to_record. The caller then puts back the
   fields WriteOperationToDefaultsFile takes from the defaults file's op. Returns 0 (MSG) for a type the save does not write. */
int mcam_op_dialog_record(const McamFile *F, const CamOp *op, const uint8_t *tmpl, int own, uint8_t *e, char *msg, size_t msgn) {
    const CamParams *p = &op->p; int style, opcode = mcam_opcode_for(p, &style);
    msg[0] = 0;
    if (!opcode || p->type == CAM_OPTIROUGH) { snprintf(msg, msgn, "%s: this operation type is not written to Mastercam files here", cam_op_label(op)); return 0; }
    memcpy(e, tmpl, 0x2938);
    /* comment (op +6): the save's rule, except (ours) the name this program gave a new op itself before L-7 (core_ui open_params:
       "<type> <n>", "Chamfer <n>" / "Engrave <n>"; still in projects saved then), which is no comment of the user's: the defaults
       op keeps its own. A new op made now has none (InitOperation clears op +6, decision L-7) */
    {   char base[sizeof op->name]; snprintf(base, sizeof base, "%s", op->name);
        char *sp = strrchr(base, ' '); int auto_name = 0;
        if (sp && sp[1]) { const char *q = sp + 1; while (*q >= '0' && *q <= '9') q++; if (!*q) { *sp = 0;
            auto_name = !strcmp(base, cam_type_label(p->type)) || (p->type == CAM_CONTOUR && (!strcmp(base, "Chamfer") || !strcmp(base, "Engrave"))); } }
        if (!own && auto_name) { /* the template's comment kept */ }
        else { memset(e + 0x6e, 0, 0x78); if (!(own && !strcmp(op->name, cam_type_label(p->type)))) snprintf((char *)e + 0x6e, 0x78, "%s", op->name); }
    }
    if (!own && F->grp_rec) w32(e + 0x160, (uint32_t)F->grp_prog);
    if (!own && F->ctl_ok && seq_ok(F->ctl_seq[0]) && seq_ok(F->ctl_seq[1])) { w32(e + 0x164, (uint32_t)(int32_t)F->ctl_seq[0]); w32(e + 0x168, (uint32_t)(int32_t)F->ctl_seq[1]); }
    {   CamParams st; memset(&st, 0, sizeof st);
        int same = own && cam_planes_from_record_f(F, e, 0x2938, &st, NULL, 0)
                   && st.tplane == p->tplane && st.cplane == p->cplane && st.wcs == p->wcs
                   && !memcmp(st.torg, p->torg, sizeof st.torg) && !memcmp(st.corg, p->corg, sizeof st.corg) && !memcmp(st.worg, p->worg, sizeof st.worg)
                   && st.wofs == (p->wofs_manual && p->wofs >= 0 ? p->wofs : -1) && st.wwofs == p->wwofs && st.cwofs == p->cwofs;
        if (!same) cam_planes_to_record(e, p);
    }
    if (!own) w64(e + 0x1210, 0);
    {   Tool tool; const Tool *tl = NULL;                           /* the save's tool block, without a new TL_ID record / slot */
        tl = cam_params_tool(F, p);
        if (tl) { tool = *tl; tool.holder_rz = NULL; tool.holder_n = 0; }
        else {
            tool_new(&tool, p->tool_type ? p->tool_type : 10, p->tool_dia, p->tool_num, mcam_is_metric(F));
            free(tool.holder_rz); tool.holder_rz = NULL; tool.holder_n = 0;
            tool.rpm = p->rpm; tool.feed = p->feed; tool.plunge = p->plunge_feed;
            tool.slot = (int32_t)rd32(e + 0x5ac);
        }
        uint8_t blk[0x288];
        if (own && (int32_t)rd32(e + 0x5ac) == tool.slot && tl) memcpy(blk, e + 0x348, 0x288);
        else { tool_op_info(&tool, blk); memcpy(blk + 0x274, e + 0x5bc, 4); }
        wd(blk + 0x30, p->feed); wd(blk + 0x38, p->plunge_feed); w32(blk + 0x48, (uint32_t)p->rpm);
        if ((p->coolant != 0) != (rd16(blk + 0x50) == 16)) w16(blk + 0x50, (uint16_t)(p->coolant ? 16 : 8));
        memcpy(e + 0x348, blk, 0x288);
    }
    int keep_tabs = own && p->type == CAM_CONTOUR && p->tabs == 0 && e[0x1380];
    op_fields_to_record(F, op, e, 4 + 0x2938, own, 0, keep_tabs);
    (void)style;
    return 1;
}

/* a part drawn from File > New is written on the operation defaults library (new_base): its stored views (numbers 9.. ) are in the file, so they are in Mastercam's list (n_views) while the command runs. Loaded here once for such a part, so find_view_k sees them and a
   new view takes the next number */
void mcam_fresh_views(McamFile *f) {
    if (f->path[0] || f->nfviews) return;
    const McwFile *b = mcam_defaults_library(mcam_is_metric(f)); if (!b) return;
    for (int i = 0; i < b->nseg; i++) if (b->seg[i].kind == SEG_ENT && b->seg[i].cls == 0x200 && b->seg[i].sub == 0 && b->seg[i].len >= 4 + 0xb8) {
        const uint8_t *r = b->d + b->seg[i].off + 4;
        f->fviews = realloc(f->fviews, (f->nfviews + 1) * sizeof *f->fviews);
        f->fviews[f->nfviews].n = r[0x6a] | r[0x6b] << 8; memcpy(f->fviews[f->nfviews].m, r + 0x70, sizeof f->fviews[f->nfviews].m); f->fviews[f->nfviews].isnew = 0; f->nfviews++;
    }
}
