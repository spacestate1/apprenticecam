/* cui_grpprops.c - Machine Group Properties > Files and Tool Settings (the sheet's first two pages), shared by the front ends.
 *
 * Decoded 2026-10-22 (formats/grpprops_tabs.md), ported 2026-10-23. The sheet is mastercam.dll EditGroupPropertiesDlg
 * (decomp/mastercam_grpprops.c; caption opmanres 3851) built by CGroupPg0's ctor FUN_1801df8d0 (decomp/mastercam_grpsheet.c):
 * for a mill group (op_group +0x19e8 = 0) the pages are Files (CGroupPg1, opmanres dialog 0x32f = 815), Tool Settings
 * (CGroupPg2, 0x635 = 1589; 0x669 = 1641 is the wire page) and Stock Setup (CGroupPg3, 1590, cui_stock.c). There is no 4th
 * page for a mill group: Safety Zone (0x637) is built only for an Agie wire machine and the tree's Safety zone item is gated by
 * RunningSafetyZone() @180442a40 = return false (decomp/mastercam_safetyzone_editgroup.c) - it is not shown here.
 *
 * Files page (CGroupPg1, decomp/mastercam_grppg1_files.c): DDX FUN_1801e3940, OnInitDialog FUN_1801e4410, load (PrmToDlg)
 * FUN_1801e61b0, dialog -> group FUN_1801e3850, the comment switches FUN_1801e3240 / FUN_1801e3790, the name's kill focus
 * FUN_1801e4910 (':' -> '-'), OnOK FUN_1801e5590 with the check FUN_1801e2f70 (empty name -> opmanres 3857 "Invalid group
 * name"). Tool Settings page (CGroupPg2, decomp/mastercam_grppg2_toolset.c): DDX FUN_1801eb5e0, group -> page FUN_1801ec2d0,
 * page -> group FUN_1801eb2b0, enable rules FUN_1801eb790, control values FUN_1801eb070 / FUN_1801eb210, From material
 * FUN_1801ebd40, OnOK FUN_1801ec1b0. The sheet's OK: CGroupPg0::OnOK FUN_1801e0a40 (decomp/mastercam_grpprops.c l.331: the
 * name through TpGrpList::CheckGroupName, decomp/opman_mccore_grpname.c; the copy written back over the group).
 *
 * Ported (editable; the group record only, saved by mcam_saveops.c grp_patch): group name (+4) and comment (+0x980),
 * Program # (+0x1178), Feed Calculation (+0x119c) and its user values (+0x11b0 / +0x11a0 / +0x1188 / +0x1180), the override
 * switches (+0x115c..+0x1168), the toolpath configuration switches (+0x11b8..+0x11c4). Their effects on new operations / tools:
 * the program # and sequence numbers of a new op (OMsetOperationToMachine, mcam_saveops.c), the "override with modal values"
 * copy (InitOperation, grp_modal_record below), sequential tool numbers (PrepareNewToolByMachine, grp_assign_seq).
 * Shown read-only (the machine / control records, which the save cannot patch yet: CCNCMachine::SaveControlToDb is not
 * ported): toolpath directory, description, from file, control, post, the library paths, the four comment switches, Adjust
 * feed on arc move, minimum arc feed, sequence start / increment, the material name (the part's material list - the ASSOC
 * 0xE table - is not loaded, so FUN_1801eb000's rule cannot run). NOT PORTED (greyed): the machine's Edit (467) / Replace
 * (463), the toolpath-directory browse (1255), the tool library browse / Tool Manager / load tools (1258 / 1266 / 751), the
 * operation library / defaults browse + edit (1260 / 1264 / 1257 / 1262), the lathe tool manager (635), Material Edit /
 * Select (481 / 479), Apply / Help.
 * NOT DECODED: GroupMachineIsHiddenDefault (the "System Default" texts, opmanres 3168), truncateFileNameString(40) (names are
 * shown whole), CSystemProductFile's %MCAMDIR% expansion / version suffix (paths shown as stored), FileNameIsNone's red text
 * (DAT_1805d5528 = "NONE": FileNameIsNone itself is not decoded, the stored post is shown), the %MCAMDIR% expansion
 * FUN_1801e2f70's file checks see (files_check: ours, the program's shared-folder rule), MultiTaskingIsValid (751 greyed), TpGrpList::IndexByName's comparison (exact here), the
 * consumers of +0x11c0 / +0x11c4 and WarnOfDuplicateToolNumbers (+0x11bc stored only), tp_tool_offset (the D / H rule of
 * part_add_tool is kept). */
#include "core_ui.h"
#include "../mcam_saveops.h"
#include "../mdef_read.h"
#include "../ctrl_write.h"
#include <time.h>
#include <ctype.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <ctype.h>
#include "../paths.h"
#include <unistd.h>

#define NEG1 4294901759u                                  /* the templates' -1 (0xFFFEFFFF) statics / group boxes */
/* ours (user decision P2, formats/user_decisions.md "Post engine"): the machine group's "Post with Mastercam post (.pst)" switch
   (F.grp_mppost). Mastercam's Files page has no such control: it shows the post read-only (686 / 604: CColorStaticST, FUN_1801e6720
   = CCNCMachine::PostProcFile; decomp/mastercam_grppg1_files.c) and always posts with it. The check box sits in the same
   "Machine - Toolpath Copy" box, on the free right half of the Edit / Replace row (no template control there); its id is not an
   opmanres one. Default off = the LinuxCNC post (nc_post.c). */
#define GP_MPPOST 0x7a01u
/* ---- opmanres dialog 815 "Group Page 1 Dlg" (exports/opmanres_dialogs.tsv), in template order; roles from DDX FUN_1801e3940 */
const StCtl GP_815[] = {
    { 705,   STR_STATIC, 14, 6, 60, 8, "Group name" },
    { 292,   STR_EDIT,   82, 4, 220, 12, "" },               /* UIEditString +0xe00 -> group +4 */
    { 672,   STR_STATIC, 14, 22, 60, 8, "Toolpath directory" },
    { 296,   STR_EDIT,   82, 20, 220, 12, "" },              /* UIEdit +0x1b70: NCPrefix(1) (control page 2) */
    { 1255,  STR_BMPBTN, 307, 20, 16, 14, "" },              /* UIBitmapButton +0xac98, bitmap 0x3a1 (929) */
    { NEG1,  STR_STATIC, 14, 36, 60, 8, "Group comment" },
    { 25126, STR_EDITML, 82, 36, 220, 28, "" },              /* CString +0xdf8 -> group +0x980 (DDV max 1999) */
    { 673,   STR_GROUP,  14, 71, 310, 87, "Machine - Toolpath Copy" },
    { 684,   STR_STATIC, 19, 88, 28, 8, "Edit" },
    { 467,   STR_BMPBTN, 51, 85, 16, 14, "" },               /* +0x8b68, bitmap 0xd92 (3474) */
    { 685,   STR_STATIC, 72, 88, 49, 8, "Replace" },
    { 463,   STR_BMPBTN, 126, 85, 16, 14, "" },              /* +0xbc58, bitmap 0x370 (880) */
    { 675,   STR_STATIC, 17, 103, 50, 8, "Description" },
    { 601,   STR_LABEL,  72, 103, 245, 8, "" },              /* CString +0xde8: CCNCMachine::Comment */
    { 676,   STR_STATIC, 17, 114, 50, 8, "From file" },
    { 607,   STR_LABEL,  72, 114, 245, 8, "" },              /* CString +0xde0: the machine definition's file name */
    { NEG1,  STR_ETCH,   19, 127, 300, 1, "" },
    { 677,   STR_STATIC, 17, 133, 50, 8, "Control" },
    { 602,   STR_LABEL,  72, 133, 245, 8, "" },              /* CString +0xdf0: CtrlDefFile's file name */
    { 686,   STR_STATIC, 17, 144, 50, 8, "Post" },
    { 604,   STR_LABEL,  72, 144, 245, 8, "" },              /* UILabel (CColorStaticST) +0x28e0: PostProcFile */
    { GP_MPPOST, STR_CHECK, 150, 87, 170, 10, "Post with Mastercam post (.pst) (ours)" },   /* ours, see GP_MPPOST */
    { 678,   STR_GROUP,  14, 161, 310, 47, "Tool Library" },
    { 1258,  STR_BMPBTN, 256, 180, 16, 14, "" },             /* +0x3ca8, 0x370 */
    { 625,   STR_LABEL,  30, 177, 220, 22, "" },             /* UILabel +0x558: ToolLibFile(units) */
    { 1266,  STR_BMPBTN, 275, 180, 16, 14, "" },             /* +0x4c68, 0xd92 (mill) */
    { 751,   STR_BMPBTN, 294, 180, 16, 14, "" },             /* +0x6be8, 0xbe0 (3040) */
    { 680,   STR_GROUP,  14, 212, 310, 47, "Operation Library" },
    { 1260,  STR_BMPBTN, 256, 225, 16, 14, "" },             /* +0x9b28, 0x370 */
    { 627,   STR_LABEL,  30, 228, 220, 22, "" },             /* UILabel +0x830: OpLibFile(units) */
    { 1264,  STR_BMPBTN, 275, 225, 16, 14, "" },             /* +0x2c10, 0xd92 */
    { 687,   STR_GROUP,  14, 263, 310, 47, "Operation Defaults" },
    { 1257,  STR_BMPBTN, 256, 276, 16, 14, "" },             /* +0xccf0, 0x370 */
    { 623,   STR_LABEL,  30, 279, 220, 22, "" },             /* UILabel +0xb08: OpDfltsFile(units) */
    { 1262,  STR_BMPBTN, 275, 276, 16, 14, "" },             /* +0x7ba8, 0xd92 */
    { 683,   STR_GROUP,  14, 315, 310, 46, "Output comments to NC file" },
    { 466,   STR_CHECK,  38, 328, 124, 10, "Output operation comments to NC" },   /* nc_output_ctrl +0x129 */
    { 476,   STR_CHECK,  38, 344, 110, 10, "Output machine name to NC" },         /* +0x12d */
    { 468,   STR_CHECK,  172, 328, 110, 10, "Output group name to NC" },          /* +0x12b */
    { 465,   STR_CHECK,  172, 342, 124, 10, "Output group comments to NC" },      /* +0x12a */
    { 635,   STR_BMPBTN, 307, 52, 6, 6, "" },                /* +0x5c28, 0x37e (894): LatheToolManager */
    { 0, 0, 0, 0, 0, 0, NULL }
};
/* ---- opmanres dialog 1589 "Group PG2 Dlg"; roles from DDX FUN_1801eb5e0 */
const StCtl GP_1589[] = {
    { 688,   STR_STATIC, 24, 26, 56, 8, "Program #" },
    { 293,   STR_EDIT,   84, 24, 58, 12, "" },               /* MCLong +0xd70 -> group +0x1178 */
    { NEG1,  STR_GROUP,  24, 44, 144, 190, "Feed Calculation" },
    { 469,   STR_RADIO,  32, 60, 62, 10, "From tool" },      /* DDX_Radio +0xd68 -> group +0x119c */
    { 470,   STR_RADIO,  32, 74, 64, 10, "From material" },
    { 471,   STR_RADIO,  32, 90, 64, 10, "From defaults" },
    { 475,   STR_RADIO,  32, 106, 64, 10, "User defined" },
    { 695,   STR_STATIC, 48, 123, 64, 8, "Spindle speed" },
    { 312,   STR_EDIT,   114, 120, 40, 12, "" },             /* MCReal +0x52b8 -> group +0x11b0 */
    { 694,   STR_STATIC, 48, 141, 64, 8, "Feed rate" },
    { 311,   STR_EDIT,   114, 138, 40, 12, "" },             /* +0x44c0 -> +0x11a0 */
    { 700,   STR_STATIC, 48, 159, 64, 8, "Retract rate" },
    { 314,   STR_EDIT,   114, 156, 40, 12, "" },             /* +0x60b0 -> +0x1188 */
    { 702,   STR_STATIC, 48, 177, 64, 8, "Plunge rate" },
    { 316,   STR_EDIT,   114, 174, 40, 12, "" },             /* +0x6ea8 -> +0x1180 */
    { 473,   STR_CHECK,  30, 198, 114, 10, "Adjust feed on arc move" },   /* +0xc88: AdjustArcFeedrates(1) */
    { 692,   STR_STATIC, 46, 214, 64, 8, "Minimum arc feed" },
    { 310,   STR_EDIT,   112, 212, 40, 12, "" },             /* +0x36c8: MinArcFeedRate */
    { NEG1,  STR_GROUP,  176, 136, 142, 78, "Advanced options" },
    { 499,   STR_CHECK,  186, 152, 130, 10, "Override defaults with modal values" },   /* +0x778 -> +0x115c */
    { 501,   STR_CHECK,  196, 167, 84, 10, "Clearance height" },   /* +0x5c8 -> +0x1160 */
    { 502,   STR_CHECK,  196, 182, 84, 10, "Retract height" },     /* +0x4f0 -> +0x1164 */
    { 504,   STR_CHECK,  196, 198, 84, 10, "Feed plane" },         /* +0x6a0 -> +0x1168 */
    { 1213,  STR_GROUP,  176, 44, 142, 83, "Toolpath Configuration" },
    { 1239,  STR_CHECK,  186, 58, 122, 10, "Assign tool numbers sequentially" },   /* +0xbb0 -> +0x11b8 */
    { 1384,  STR_CHECK,  186, 74, 122, 10, "Warn of duplicate tool numbers" },     /* +0xad8 -> +0x11bc */
    { 1290,  STR_CHECK,  186, 90, 122, 10, "Use tool's step, peck, coolant" },     /* +0xa00 -> +0x11c0 */
    { 1291,  STR_CHECK,  186, 103, 122, 18, "Search tool library when entering a tool number" },   /* +0x850 -> +0x11c4 */
    { 689,   STR_GROUP,  176, 226, 142, 50, "Sequence #" },
    { 690,   STR_STATIC, 196, 241, 32, 8, "Start" },
    { 297,   STR_EDIT,   240, 239, 40, 12, "" },             /* MCReal +0x28d0: nc_output_ctrl +0 */
    { 691,   STR_STATIC, 196, 260, 40, 8, "Increment" },
    { 304,   STR_EDIT,   240, 257, 40, 12, "" },             /* MCReal +0x1ad8: nc_output_ctrl +8 */
    { NEG1,  STR_GROUP,  24, 284, 294, 33, "Material" },
    { 477,   STR_EDIT,   29, 297, 172, 12, "" },             /* CString +0xd60 -> group +0x11d0 */
    { 481,   STR_BUTTON, 205, 297, 50, 14, "Edit..." },
    { 479,   STR_BUTTON, 259, 297, 50, 14, "Select..." },
    { 580,   STR_HIDDEN, 327, 247, 6, 14, "" },              /* "Leave these hidden controls alone" */
    { 554,   STR_HIDDEN, 329, 270, 10, 10, "" },
    { 0, 0, 0, 0, 0, 0, NULL }
};

/* the pages' copies (CGroupPg1 / CGroupPg2 members, filled from the group / machine / control at open) */
static struct {
    char name[0x105], comment[2000], ncdir[0x105], desc[0xd0], from[0x105], ctrl[0x105], post[0x105];
    char toollib[0x105], oplib[0x105], opdef[0x105], material[0x52];
    int ncout[4], arcfeed, prog, fs, ovr[4], tcfg[4];
    double rpm, feed, ret, plg;
    char prog_t[32], rpm_t[32], feed_t[32], ret_t[32], plg_t[32], minarc_t[32], seq_t[2][32];
    char cmt_lf[2000];                                     /* the comment as the front end edits it (LF line ends) */
    int visited[3];
    int mppost;                                            /* ours: GP_MPPOST (F.grp_mppost) */
} gpp;
static const McamFile *gp_src;                                   /* where the values come from: the part, or (a new part with no
                                                              machine group) the operation defaults library the save starts
                                                              from (mcam_saveops.c new_base: config 2303, cui_toolpage.c tl6410_mach) */

static const char *base_name(const char *p) {             /* PathFindFileName ('\\' or '/') */
    const char *a = strrchr(p, '\\'), *b = strrchr(p, '/'); const char *s = a > b ? a : b; return s ? s + 1 : p;
}
static void real_t(char *b, size_t n, double v) { ecp_real_str(b, n, v); }   /* make_mcreal_str */
static void cmt_to_lf(void) {                              /* CRLF (the Windows edit control's line ends) -> LF */
    size_t k = 0; for (const char *s = gpp.comment; *s && k + 1 < sizeof gpp.cmt_lf; s++) if (*s != '\r') gpp.cmt_lf[k++] = *s;
    gpp.cmt_lf[k] = 0;
}

/* FUN_1801e61b0 (Files PrmToDlg) + FUN_1801ec2d0 (Tool Settings group -> page) on the sheet's copy of the group */
void gp_open(void) {
    memset(&gpp, 0, sizeof gpp);
    gp_src = F.grp_rec ? &F : tl6410_mach();
    const McamFile *s = gp_src && gp_src->grp_rec ? gp_src : NULL;
    int met = tp_metric();                                 /* page +0x550 = IsMetric() (CGroupPg1 ctor) */
    if (s) {
        snprintf(gpp.name, sizeof gpp.name, "%s", s->grp_name); snprintf(gpp.comment, sizeof gpp.comment, "%s", s->grp_comment);
        gpp.prog = s->grp_prog; for (int k = 0; k < 4; k++) { gpp.ovr[k] = s->grp_ovr[k]; gpp.tcfg[k] = s->grp_tcfg[k]; }
        snprintf(gpp.from, sizeof gpp.from, "%s", base_name(s->grp_mdef));   /* PathFindFileName(machDefFile = group +0x355) */
    }
    if (s && s->have_grp) {
        gpp.fs = s->grp_fs_mode; gpp.rpm = s->grp_rpm; gpp.feed = s->grp_feed; gpp.ret = s->grp_retract; gpp.plg = s->grp_plunge;
        snprintf(gpp.material, sizeof gpp.material, "%s", s->grp_material);
    }
    if (gp_src && gp_src->mach_ok) {
        snprintf(gpp.desc, sizeof gpp.desc, "%s", gp_src->mach_comment);
        snprintf(gpp.ctrl, sizeof gpp.ctrl, "%s", base_name(gp_src->mach_ctrl));
        snprintf(gpp.post, sizeof gpp.post, "%s", gp_src->mach_post);           /* FUN_1801e6720: the full path */
        snprintf(gpp.toollib, sizeof gpp.toollib, "%s", gp_src->toollib[met]);  /* FUN_1801e3f20 (Type 5 wire: PowerLibFile) */
        real_t(gpp.minarc_t, sizeof gpp.minarc_t, gp_src->mach_minarc[met]);    /* MinArcFeedRate: Dynamics +0x30 / +0x34 by IsMetric */
    }
    if (gp_src && gp_src->ctl_ok) {
        snprintf(gpp.ncdir, sizeof gpp.ncdir, "%s", gp_src->ctl_ncpath);         /* NCPrefix(1) */
        snprintf(gpp.oplib, sizeof gpp.oplib, "%s", gp_src->ctl_oplib[met]);    /* FUN_1801e3ea0 */
        snprintf(gpp.opdef, sizeof gpp.opdef, "%s", gp_src->ctl_opdef[met]);    /* FUN_1801e3db0 */
        for (int k = 0; k < 4; k++) gpp.ncout[k] = gp_src->ctl_ncout[k] != 0;   /* FUN_1801e3240 */
        gpp.arcfeed = gp_src->ctl_arcfeed != 0;                                 /* FUN_1801eb070: AdjustArcFeedrates(1) */
        real_t(gpp.seq_t[0], sizeof gpp.seq_t[0], gp_src->ctl_seq[0]); real_t(gpp.seq_t[1], sizeof gpp.seq_t[1], gp_src->ctl_seq[1]);
    }
    gpp.mppost = F.grp_mppost;                                                  /* ours (GP_MPPOST) */
    snprintf(gpp.prog_t, sizeof gpp.prog_t, "%d", gpp.prog);                    /* MCLong::Init(v, 0, 0x7fffffff) */
    real_t(gpp.rpm_t, sizeof gpp.rpm_t, gpp.rpm); real_t(gpp.feed_t, sizeof gpp.feed_t, gpp.feed);
    real_t(gpp.ret_t, sizeof gpp.ret_t, gpp.ret); real_t(gpp.plg_t, sizeof gpp.plg_t, gpp.plg);
    cmt_to_lf();
}
/* a stored library path on this host (ours: Mastercam's %MCAMDIR% expansion is NOT DECODED - the rule of cui_toolpage.c
   tl6410_machine_lib, the shared folder, measured; an old versioned suffix -> the 2017 one as GetCurVerExtFromPrvVerExt
   @1803486a0 does for materials, formats/feeds_speeds.md; for .defaults-N by filter mccoreres 2800's list) */
static void lib_host(const char *m, int dflt, char *out, size_t n) {
    char p[1100]; snprintf(p, sizeof p, "%s", m); out[0] = 0;
    if (!p[0]) return;
    if (dflt) {
        static const char *old[] = { ".defaults-9", ".defaults-8", ".defaults-7", ".defaults-6", ".defaults-5", ".defaults" };
        char *dot = strrchr(p, '.');
        for (size_t i = 0; dot && i < sizeof old / sizeof *old; i++) if (!strcasecmp(dot, old[i])) { snprintf(dot, sizeof p - (size_t)(dot - p), ".mcam-defaults"); break; }
    }
    if (path_is_windows(p) && isalpha((unsigned char)p[0]) && p[1] == ':') { host_path(p, out, n); return; }
    const char *q = p; if (!strncasecmp(q, "%MCAMDIR%", 9)) q += 9;
    char t[1200]; snprintf(t, sizeof t, "<APP_DIR_SHARED>%s", q); host_path(t, out, n);
    /* (removed 2026-12-02: an earlier "mill\" retry for a relative name. That name ("Ops\Mill_MM.mcam-defaults") was mcam_load reading the
       control's file_ctrl 0xe bytes late in 2017 files; read at GetControlFiles' ent +0x80, every stored name is a %MCAMDIR% / drive path) */
}
/* Q19: OMgetGrpDefaultsFile(0) (mastercam.dll 0x180322fe0, ~/mastercam-re/work/defs_decode/mc_grpdefaults.c): the active
   machine group's OpDfltsFile (0x18015cb70 -> FUN_180157980: the machine's control, by IsMetric) when it is not empty, else none.
   Here: the part's control (its machine group), else the defaults library's (a new part, as gp_open), on this host by lib_host
   (ours: the %MCAMDIR% / old-suffix rule above). CCNCMachine::OpDfltsFile (mcmachinedef 0x180077340,
   ~/mastercam-re/work/defs_decode/mdef_opdflts.c) returns the control's string as stored (file_ctrl +0x61e inch / +0x722 metric);
   read at GetControlFiles' ent +0x80 (mcam_load) it is a %MCAMDIR% or drive path in every measured part and library. When it does
   not name an existing file on this host (a drive path from another PC), ours = the file this program takes new operations from
   (cui_ops.c default_op: shared mill/Ops/Mill_MM or Mill_Inch.mcam-defaults by the units). "" = none. */
static int mg_active_type(void);
void grp_defaults_file(char *out, size_t n) {
    out[0] = 0;
    const McamFile *s = F.ctl_ok ? &F : tl6410_mach();
    if (!s || !s->ctl_ok) return;
    const char *v = s->ctl_opdef[tp_metric()];
    if (!v[0]) return;                                  /* OMgetGrpDefaultsFile: an empty OpDfltsFile -> none */
    lib_host(v, 1, out, n);
    /* a router group: the mill fallback below (ours, its question open in the to-do list) is not extended to router without the
       user's approval (RMG-1, formats/user_decisions.md): "" = none */
    if (!file_exists(out) && mg_active_type() == 5) { out[0] = 0; return; }
    if (!file_exists(out)) site_file(out, n, "shared", tp_metric() ? "mill/Ops/Mill_MM.mcam-defaults" : "mill/Ops/Mill_Inch.mcam-defaults");
}
/* FUN_1801e2f70 (Files page, run by PrmToDlg FUN_1801e61b0 when the page is set up and by OnOK FUN_1801e5590), its message
   through post_warning: an empty group name -> opmanres 3857 "Invalid group name" + DAT_1805d89a8 ("\n\n", mastercam.dll
   .rdata, decomp/mastercam_grppg1_sep.txt) + the name; else 3858 "Invalid file name" + "\n\n" + OpDfltsFile(units) when
   file_exists fails on it, else (machine Type 5: PowerLibFile - wire, NOT PORTED) + ToolLibFile(units) (the stored string,
   CCNCMachine::ToolLibFile @18007bb00 = machine +0xb26 / +0xc2b) when file_exists fails on it; nothing when both exist.
   Which file is checked: lib_host above (ours). The control focused by the return value (0x124 / 0x12f / 0x134): not ported. */
static void files_check(void) {
    if (!gpp.name[0]) { cui_message("apprenticeCAM", "Invalid group name\n\n%s", gpp.name); return; }
    if (!gp_src) return;
    char h[1200];
    if (gpp.opdef[0]) { lib_host(gpp.opdef, 1, h, sizeof h); if (!file_exists(h)) { cui_message("apprenticeCAM", "Invalid file name\n\n%s", ui_path(gpp.opdef)); return; } }
    if (gp_src->mach_ok && gp_src->mach_type == 5) return;
    if (gpp.toollib[0]) { lib_host(gpp.toollib, 0, h, sizeof h); if (!file_exists(h)) cui_message("apprenticeCAM", "Invalid file name\n\n%s", ui_path(gpp.toollib)); }   /* LP-PATH-1: shown as a host path */
}
void gp_visit(int page) {
    if (page < 0 || page > 2) return;
    if (page == 0 && !gpp.visited[0]) files_check();          /* the page is set up: OnInitDialog -> PrmToDlg */
    gpp.visited[page] = 1;
}
int gp_visited(int page) { return page >= 0 && page < 3 && gpp.visited[page]; }

const StCtl *gp_table(int page) { return page == 0 ? GP_815 : page == 1 ? GP_1589 : NULL; }
const StCtl *gp_ctl(int page, unsigned id) { const StCtl *t = gp_table(page); for (; t && t->text; t++) if (t->id == id) return t; return NULL; }
/* the bitmap of a UIBitmapButton (FUN_1801e4410 SetBitmap; opmanres bitmaps) */
int gp_bitmap(int page, unsigned id) {
    if (page != 0) return 0;
    switch (id) {
    case 1255: return 0x3a1;
    case 467: case 1264: case 1262: case 1266: return 0xd92;  /* 1266: 0x37f only for a lathe page 0x358 */
    case 463: case 1258: case 1260: case 1257: return 0x370;
    case 751: return 0xbe0;
    case 635: return 0x37e;
    }
    return 0;
}
int gp_shown(int page, unsigned id) {
    const StCtl *c = gp_ctl(page, id);
    if (!c || c->role == STR_HIDDEN) return 0;
    /* 1266 hidden when CCNCMachine::MachTypeToCtrlType == 2 (lathe; FUN_1801e4410): shown for a mill machine */
    return 1;
}
int gp_enabled(int page, unsigned id) {
    if (!gp_shown(page, id)) return 0;
    if (page == 0) switch (id) {
        case 292: case 25126: return 1;                        /* the group's name / comment */
        case 296: return 0;                                    /* the control's NC path: not saved here (SaveControlToDb NOT PORTED) */
        case 466: case 476: case 468: case 465: return 0;      /* the control's nc_output_ctrl: read-only here */
        case 1255: case 467: case 463: case 1258: case 1266: case 1260: case 1264: case 1257: case 1262: case 635: return 0;   /* NOT PORTED */
        case 751: return 0;                                    /* MultiTaskingIsValid / NumToolsUsedInOps: NOT DECODED */
        case GP_MPPOST: return 1;                              /* ours: always (Post refuses when the group has no usable post) */
        default: return 1;                                     /* statics, labels, group boxes */
    }
    /* FUN_1801eb790: 310 = 473 checked; 580 / 481 = a material name; 501 / 502 / 504 = 499 checked; Feed Calculation 3 (User
       defined): 694 / 311 / 695 / 312 / 314 / 316 */
    switch (id) {
    case 293: case 469: case 470: case 471: case 475: case 499: case 1239: case 1384: case 1290: case 1291: return 1;
    case 501: case 502: case 504: return gpp.ovr[0] != 0;
    case 694: case 311: case 695: case 312: case 314: case 316: return gpp.fs == 3;
    case 473: case 310: case 297: case 304: return 0;        /* the control / machine records: read-only here */
    case 477: return 0;                                        /* FUN_1801eb000 needs the part's material list (not loaded) */
    case 481: case 479: return 0;                              /* edit_material / list_matl_select: NOT PORTED */
    }
    return 1;
}
int gp_checked(int page, unsigned id) {
    if (page == 0) switch (id) {
        case 466: return gpp.ncout[0]; case 465: return gpp.ncout[1]; case 468: return gpp.ncout[2]; case 476: return gpp.ncout[3];
        case GP_MPPOST: return gpp.mppost;
    }
    if (page == 1) switch (id) {
        case 469: return gpp.fs == 0; case 470: return gpp.fs == 1; case 471: return gpp.fs == 2; case 475: return gpp.fs == 3;
        case 473: return gpp.arcfeed;
        case 499: return gpp.ovr[0] != 0; case 501: return gpp.ovr[1] != 0; case 502: return gpp.ovr[2] != 0; case 504: return gpp.ovr[3] != 0;
        case 1239: return gpp.tcfg[0] != 0; case 1384: return gpp.tcfg[1] != 0; case 1290: return gpp.tcfg[2] != 0; case 1291: return gpp.tcfg[3] != 0;
    }
    return 0;
}
char *gp_text(int page, unsigned id) {
    if (page == 0) switch (id) {
        case 292: return gpp.name; case 25126: return gpp.cmt_lf;
        case 601: return gpp.desc; case 607: return gpp.from; case 602: return gpp.ctrl;
        /* the paths as the UI shows them (ours: user decision LP-PATH-1, ui_path; read-only fields, the stored text is gpp's) */
        case 296: return (char *)ui_path(gpp.ncdir); case 604: return (char *)ui_path(gpp.post);
        case 625: return (char *)ui_path(gpp.toollib); case 627: return (char *)ui_path(gpp.oplib); case 623: return (char *)ui_path(gpp.opdef);
    }
    if (page == 1) switch (id) {
        case 293: return gpp.prog_t; case 312: return gpp.rpm_t; case 311: return gpp.feed_t; case 314: return gpp.ret_t; case 316: return gpp.plg_t;
        case 310: return gpp.minarc_t; case 297: return gpp.seq_t[0]; case 304: return gpp.seq_t[1]; case 477: return gpp.material;
    }
    return NULL;
}
/* an edit's text on kill focus (DDX on UpdateData) */
void gp_edit(int page, unsigned id, const char *t) {
    if (!gp_enabled(page, id) || !t) return;
    if (page == 0 && id == 292) {                              /* FUN_1801e4910: CString::Replace(':', '-') */
        snprintf(gpp.name, sizeof gpp.name, "%s", t);          /* _mbsnbcpy_s(+4, 0x105, .., 0x104) at OK */
        for (char *p = gpp.name; *p; p++) if (*p == ':') *p = '-';
        return;
    }
    if (page == 0 && id == 25126) {                            /* DDV_MaxChars 1999 (EM_LIMITTEXT); LF -> CRLF (ours: the edit
                                                                  control's line ends) */
        size_t k = 0;
        for (const char *s = t; *s; s++) {
            if (*s == '\r') continue;
            if (*s == '\n') { if (k + 2 > 1999) break; gpp.comment[k++] = '\r'; gpp.comment[k++] = '\n'; }
            else { if (k + 1 > 1999) break; gpp.comment[k++] = *s; }
        }
        gpp.comment[k] = 0; cmt_to_lf();
        return;
    }
    if (page != 1) return;
    char *dst = gp_text(1, id); if (!dst) return;
    snprintf(dst, 32, "%s", t);
    char *e;
    if (id == 293) {                                           /* MCLong::Init(v, 0, 0x7fffffff): taken when it parses in range
                                                                  (its out-of-range handling NOT DECODED: the text stays) */
        long v = strtol(t, &e, 10); if (e != t && v >= 0 && v <= 0x7fffffff) gpp.prog = (int)v;
        return;
    }
    double v = strtod(t, &e); if (e == t || !isfinite(v)) return;
    switch (id) { case 312: gpp.rpm = v; break; case 311: gpp.feed = v; break; case 314: gpp.ret = v; break; case 316: gpp.plg = v; break; }
}
void gp_click(int page, unsigned id) {
    if (page == 0 && id == GP_MPPOST && gp_enabled(page, id)) { gpp.mppost = !gpp.mppost; return; }   /* ours */
    if (!gp_enabled(page, id) || page != 1) return;
    switch (id) {
    case 469: gpp.fs = 0; break;
    case 471: gpp.fs = 2; break;
    case 475: gpp.fs = 3; break;
    case 470:                                                  /* FUN_1801ebd40: UpdateData(TRUE) -> 1; a material "NONE" / empty
                                                                  opens Select (FUN_1801ebf50, list_matl_select: NOT PORTED - as
                                                                  cancelled, FUN_1801eb980 returns -1 and nothing changes); the
                                                                  member is then set to 0 but UpdateData(TRUE) reads the radio back,
                                                                  still From material (as decompiled) */
        gpp.fs = 1; break;
    case 499: gpp.ovr[0] = !gpp.ovr[0]; break;                 /* BN_CLICKED -> enable rules (FUN_1801eb790) */
    case 501: gpp.ovr[1] = !gpp.ovr[1]; break;
    case 502: gpp.ovr[2] = !gpp.ovr[2]; break;
    case 504: gpp.ovr[3] = !gpp.ovr[3]; break;
    case 1239: gpp.tcfg[0] = !gpp.tcfg[0]; break;
    case 1384: gpp.tcfg[1] = !gpp.tcfg[1]; break;
    case 1290: gpp.tcfg[2] = !gpp.tcfg[2]; break;
    case 1291: gpp.tcfg[3] = !gpp.tcfg[3]; break;
    }
}

/* a new part has no machine group record: the one the save starts from (mcam_saveops.c new_base = the operation defaults
   library, config 2303; cui_toolpage.c tl6410_mach) becomes the part's, with every value it holds. 0 = none (no library) */
static int grp_ensure(void) {
    if (F.grp_rec) return 1;
    const McamFile *s = tl6410_mach();
    if (!s || s == &F || !s->grp_rec) return 0;
    F.grp_rec = 1; F.grp_id = s->grp_id; F.grp_mach = s->grp_mach;
    snprintf(F.grp_name, sizeof F.grp_name, "%s", s->grp_name); snprintf(F.grp_comment, sizeof F.grp_comment, "%s", s->grp_comment);
    snprintf(F.grp_mdef, sizeof F.grp_mdef, "%s", s->grp_mdef);
    F.grp_prog = s->grp_prog; for (int k = 0; k < 4; k++) { F.grp_ovr[k] = s->grp_ovr[k]; F.grp_tcfg[k] = s->grp_tcfg[k]; }
    if (!F.have_grp && s->have_grp) {
        F.have_grp = 1; F.grp_fs_mode = s->grp_fs_mode; F.grp_rpm = s->grp_rpm; F.grp_feed = s->grp_feed; F.grp_retract = s->grp_retract; F.grp_plunge = s->grp_plunge;
        snprintf(F.grp_material, sizeof F.grp_material, "%s", s->grp_material);
    }
    free(F.grp_names); F.grp_names = NULL; F.ngrp_names = 0;
    if (s->ngrp_names > 0) { F.grp_names = calloc((size_t)s->ngrp_names, sizeof *F.grp_names);
        if (F.grp_names) { memcpy(F.grp_names, s->grp_names, (size_t)s->ngrp_names * sizeof *F.grp_names); F.ngrp_names = s->ngrp_names; } }
    return 1;
}
/* the Toolpaths manager's machine group label = the group's name (InitTvItem -1 shows op_group +4; COpMgrTree::LoadTree on
   open, ChangeGroupNameInTree after a rename): one source, F.grp_name. No part / a new part without a group record: the
   group the save starts from (the defaults library's, "Machine Group-1" in both shipped libraries), else "Machine Group-1"
   (ours: the label's earlier default) */
int mg_active_tp(void);
static int mg_rows_kept;                /* (defined below) */
static int mg_ntp(void) { int n = 0; for (int i = 0; loaded && F.lgrp && i < F.nlgrp; i++) n += F.lgrp[i].tpg && F.lgrp[i].parent != 0; return n; }   /* toolpath groups in the tree */
void grp_name_sync(void) {
    const McamFile *s = F.grp_rec ? &F : loaded ? tl6410_mach() : NULL;
    snprintf(mach_grp_name, sizeof mach_grp_name, "%s", s && s->grp_rec ? s->grp_name : "Machine Group-1");
    /* a machine group made here on a part with one (machine_group.md 6): the active group's first toolpath group (the tree's row -1);
       another part after it: the label as before ("Toolpath Group-1"). An opened part with several groups keeps the label as before
       (its tree rows take the names from the part, cui_mg_rows) */
    static int tp_multi;
    int tp = -1, nm = 0;
    for (int i = 0; loaded && F.lgrp && i < F.nlgrp; i++) {
        if (F.lgrp[i].tpg && F.lgrp[i].parent == 0) nm++;
        if (tp < 0 && F.grp_rec && F.lgrp[i].tpg && F.lgrp[i].parent == F.grp_id && i < F.ngrp_names) tp = i;
    }
    {   /* the toolpath group holding the insert arrow when it is not the first (a switch, a toolpath group made here: mg_active_tp) */
        int32_t at = mg_active_tp();
        for (int i = 0; at > 0 && loaded && F.lgrp && i < F.nlgrp && i < F.ngrp_names; i++) if (F.lgrp[i].id == at) tp = i;
    }
    if ((nm >= 2 || mg_rows_kept || mg_ntp() >= 2) && tp >= 0 && F.nmga) { tp_multi = 1;   /* (after a group delete the names stay: mg_rows_kept) */ snprintf(tp_grp_name, sizeof tp_grp_name, "%s", F.grp_names[tp]); }
    else if (tp_multi) { tp_multi = 0; snprintf(tp_grp_name, sizeof tp_grp_name, "Toolpath Group-1"); }
}
int32_t mg_tp_cur;                      /* the toolpath group holding the insert arrow after a switch (mg_switch), 0 = the default rule */
static struct { int32_t id; int act[4], org[4]; } mg_views[64]; static int nmg_views;   /* the planes each group left active (mg_load) */
int32_t mg_arrow_top;                   /* the machine group whose top holds the insert arrow (its page made it active, mg_edit_group); 0 none */
/* ours: the project's group lines in the order they happened (gp_write_project): MGROUP2 / MGTPG (a group made here) and MGDEL (a group
   deleted, machine_group.md 8) - ids are handed out as the lowest unused (OpenID), so a replay must make and delete in the same order */
static char (*mg_jl)[32]; static int nmg_jl;
static void mg_journal3(const char *nm, int a, int b, int c) { char (*n)[32] = realloc(mg_jl, sizeof *mg_jl * (size_t)(nmg_jl + 1)); if (!n) return; mg_jl = n; snprintf(mg_jl[nmg_jl++], 32, "%s %d %d %d", nm, a, b, c); }
static void mg_journal(const char *fmt, int v) { char (*n)[32] = realloc(mg_jl, sizeof *mg_jl * (size_t)(nmg_jl + 1)); if (!n) return; mg_jl = n; snprintf(mg_jl[nmg_jl++], 32, fmt, v); }
static int mg_rows_kept;                /* a group was deleted here: the tree keeps the rows of every group (cui_mg_rows) */
static void mg_part_changed(void) {
    mg_tp_cur = 0; mg_arrow_top = 0; nmg_views = 0; nmg_jl = 0; mg_rows_kept = 0;
    /* one machine group with several toolpath groups: LoadTree @18037e0c0 (decomp/opman_tree_all.c l.30769-30811) puts the insert arrow after the last
       op or group row of the tree (the group's for an empty last group) */
    int nm = 0, last = -1; for (int i = 0; loaded && F.lgrp && i < F.nlgrp; i++) if (F.lgrp[i].tpg) { if (F.lgrp[i].parent) last = i; else nm++; }
    if (nm == 1 && mg_ntp() >= 2) mg_tp_cur = F.lgrp[last].id;
    grp_name_sync();
    if (loaded) ncn_groups_open();                       /* the open's FUN_1802a8ce0: the active group's NCI folder (cui_ncname.c) */
}
__attribute__((constructor)) static void grp_hook(void) { scene_part_changed = mg_part_changed; }
/* the Toolpaths manager's Rename of the machine group (cui_misc.c ask_ok, after its OnEndlabeledit rules): the group's name */
void grp_set_name(const char *nm) {
    if (!grp_ensure()) { snprintf(mach_grp_name, sizeof mach_grp_name, "%s", nm); return; }   /* no group anywhere: the label only (ours) */
    if (strcmp(F.grp_name, nm)) {
        for (int k = 0; k < F.ngrp_names; k++) if (!strcmp(F.grp_names[k], F.grp_name)) { snprintf(F.grp_names[k], 0x105, "%s", nm); break; }
        snprintf(F.grp_name, sizeof F.grp_name, "%.*s", 0x104, nm); F.grp_dirty = 1;
    }
    grp_name_sync();
}
/* TpGrpList::CheckGroupName(name, true) (mccore @1808fc3d0, decomp/opman_mccore_grpname.c): an empty (or blank after Trim)
   name -> -1 (no message); mccoreres 5014 "Undefined" -> post_warning 4159, 2; a name IndexByName finds -> post_warning
   "%s\n\n%s" (4161, the name), 1; else 0. post_warning's caption: the program's name (formats/provenance_audit.md
   "Intentional deviations"). Ordinal_2863's case rule: case-insensitive, as the Toolpaths manager rename (cui_misc.c);
   IndexByName: an exact match among the part's groups (its comparison NOT DECODED). */
static int check_group_name(const char *nm) {
    const char *a = nm; while (*a == ' ' || *a == '\t') a++;
    size_t n = strlen(a); while (n && (a[n - 1] == ' ' || a[n - 1] == '\t')) n--;
    if (!n) return -1;
    if (!strcasecmp(nm, "Undefined")) { cui_message("apprenticeCAM", "Naming a group 'UNDEFINED' is not allowed."); return 2; }
    for (int k = 0; gp_src && k < gp_src->ngrp_names; k++)
        if (!strcmp(gp_src->grp_names[k], nm)) { cui_message("apprenticeCAM", "Group already exists with the same name.\n\n%s", nm); return 1; }
    return 0;
}
/* the sheet's OK for the visited pages (MFC: PSN_APPLY to every page that was created) */
void gp_ok(void) {
    if (!gpp.visited[0] && !gpp.visited[1]) return;
    if (gpp.visited[0] && gpp.mppost != F.grp_mppost) { F.grp_mppost = gpp.mppost; doc_dirty = 1; }   /* ours (GP_MPPOST): not a group
                                                                  record field - the part saves unchanged; kept in the project */
    const McamFile *s = gp_src && gp_src->grp_rec ? gp_src : NULL;
    if (!s) return;                                            /* no machine group anywhere (no defaults library): nothing to write */
    char name[0x105]; snprintf(name, sizeof name, "%s", s->grp_name);
    char comment[2000]; snprintf(comment, sizeof comment, "%s", s->grp_comment);
    int prog = s->grp_prog, fs = s->grp_fs_mode, ovr[4], tcfg[4]; double rpm = s->grp_rpm, feed = s->grp_feed, ret = s->grp_retract, plg = s->grp_plunge;
    for (int k = 0; k < 4; k++) { ovr[k] = s->grp_ovr[k]; tcfg[k] = s->grp_tcfg[k]; }
    if (gpp.visited[0]) {                                      /* FUN_1801e5590: FUN_1801e3850, then FUN_1801e2f70 */
        snprintf(name, sizeof name, "%.*s", 0x104, gpp.name); snprintf(comment, sizeof comment, "%.*s", 1999, gpp.comment);
        files_check();                                         /* FUN_1801e2f70's warning (the OK continues) */
    }
    if (gpp.visited[1]) {                                      /* FUN_1801eb2b0 */
        if (!gpp.ovr[1] && !gpp.ovr[2] && !gpp.ovr[3]) gpp.ovr[0] = 0;
        if (!gpp.ovr[0]) gpp.ovr[1] = gpp.ovr[2] = gpp.ovr[3] = 0;
        for (int k = 0; k < 4; k++) { ovr[k] = gpp.ovr[k]; tcfg[k] = gpp.tcfg[k]; }
        prog = gpp.prog; fs = gpp.fs; feed = gpp.feed; rpm = gpp.rpm; ret = gpp.ret; plg = gpp.plg;
    }
    /* CGroupPg0::OnOK: a changed name goes through CheckGroupName; refused -> the original */
    int renamed = 0;
    if (strcmp(name, s->grp_name)) {
        if (check_group_name(name)) snprintf(name, sizeof name, "%s", s->grp_name);
        else renamed = 1;
    }
    int ch = strcmp(name, s->grp_name) || strcmp(comment, s->grp_comment) || prog != s->grp_prog || fs != s->grp_fs_mode
             || rpm != s->grp_rpm || feed != s->grp_feed || ret != s->grp_retract || plg != s->grp_plunge;
    for (int k = 0; k < 4; k++) ch |= ovr[k] != s->grp_ovr[k] || tcfg[k] != s->grp_tcfg[k];
    if (!ch) {
        /* MD-3a (user decision 2026-12-03, follow Mastercam): CGroupPg0::OnOK rewrites the machine and its control on every OK
           (machine_def.md 7), so the save patches the group even when no field changed. Whether Mastercam then marks the
           document modified is NOT DECODED (rewrite_ent_assoc @1800347e0 sets no such flag): doc_dirty is left as it was. A part
           without its own group (the library's, s != &F) has nothing to rewrite */
        if (s == &F) F.grp_dirty = F.grp_rewrite = 1;
        return;
    }
    if (s != &F && !grp_ensure()) return;                    /* a new part: the group the save starts from (new_base) */
    for (int k = 0; renamed && k < F.ngrp_names; k++) if (!strcmp(F.grp_names[k], F.grp_name)) { snprintf(F.grp_names[k], 0x105, "%s", name); break; }
    snprintf(F.grp_name, sizeof F.grp_name, "%s", name); snprintf(F.grp_comment, sizeof F.grp_comment, "%s", comment);
    F.grp_prog = prog; F.grp_fs_mode = fs; F.grp_rpm = rpm; F.grp_feed = feed; F.grp_retract = ret; F.grp_plunge = plg;
    for (int k = 0; k < 4; k++) { F.grp_ovr[k] = ovr[k]; F.grp_tcfg[k] = tcfg[k]; }
    F.grp_dirty = F.grp_rewrite = 1; doc_dirty = 1;
    grp_name_sync();                                           /* COpMgrTree::ChangeGroupNameInTree */
}

/* ---- the settings' effects on new operations / tools */
/* +0x11b8 of the active machine group (TpPartToolList::PrepareNewToolByMachine, mccore_tooladd.c l.6819) */
int grp_assign_seq(void) { return F.grp_rec && F.grp_tcfg[0] != 0; }
/* op_is_milling (mccore @1800c6190, decomp/mccore_toolfilt.c) */
static int op_is_milling(int c) {
    switch (c) {
    case 1: case 3: case 5: case 6: case 7: case 8: case 9: case 10: case 0xb: case 0xc: case 0xd: case 0xe: case 0xf: case 0x12:
    case 0x13: case 0x14: case 0x15: case 0x16: case 0x17: case 0x18: case 0x19: case 0x1a: case 0x1b: case 0x1d: case 0x1e:
    case 0x1f: case 0x20: case 0x21: case 0x22: case 0x23: case 0x27: case 0x28: case 0x29: case 0x2a: case 0x2b: case 0x2c:
    case 0x2d: case 0x2e: case 0x30: case 0x33: case 0x34: case 0x35: case 100: case 0x65: case 0x66: case 0x67: case 0x68:
    case 0x69: case 0x6a: case 0x6b: case 0x6c: case 0x6d: case 0x6e: case 0x6f: case 0x70: case 0x71: case 0x83: case 0x84:
    case 0x85: case 0x86: case 0x87: case 0x88: case 0x89: case 0x8a: case 0x8b: return 1;
    }
    return 0;
}
/* InitOperation (mccore 0x180046660, decomp/mccore_ops.c l.2088-2122): a new milling op whose predecessor (the last op of the
   op list) is milling, with the active machine group's +0x115c set, copies the predecessor's clearance (op +0x108 value,
   +0x110 incremental, +0x111 on) when +0x1160, retract (+0x118 / +0x120 / +0x121) when +0x1164, feed plane (+0x128 value,
   +0x130 incremental) when +0x1168 = record +0x170 / +0x178 / +0x179, +0x180 / +0x188 / +0x189, +0x190 / +0x198 - value and
   flags as they are. Here: the defaults op's record the new op is made from (cui_ops.c heights_from_default_op) with those
   bytes replaced by the predecessor's record bytes. A stored op: its record. An op made / edited here: the bytes the save
   would write for it (mcam_saveops.c mcam_op_record_heights: its own stored record or the defaults op it is made from,
   through the save's height rule, then its record patches), so its kept flags (clearance off, incremental values, Drill's
   R plane flag) are copied as they would be stored. NULL = no copy. The record stays valid until the next call. */
static uint8_t *modal_rec, *modal_pred;
const uint8_t *grp_modal_record(const uint8_t *base, uint32_t n, int new_opcode) {
    free(modal_rec); modal_rec = NULL; free(modal_pred); modal_pred = NULL;
    if (!F.grp_rec || !F.grp_ovr[0] || F.nops <= 0 || !op_is_milling(new_opcode) || !base || n < 0x1a0) return NULL;
    int last = F.nops - 1; const CamOp *c = NULL;
    for (int j = 0; j < ncamops; j++) if (camops[j]->op_index == last) c = camops[j];
    int st, pc = c ? mcam_opcode_for(&c->p, &st) : F.ops[last].opcode;
    if (!op_is_milling(pc)) return NULL;
    const uint8_t *pr = NULL; uint32_t prn = 0;
    if (!c) { pr = F.ops[last].raw; prn = F.ops[last].raw_n; }
    else {
        const uint8_t *pb = NULL; uint32_t pbn = 0;
        {   int32_t bid = c->p.file_op_id > 0 ? c->p.file_op_id : c->p.src_op_id;   /* the record its save starts from (DT-4: a copied op's source) */
            pb = mcam_op_stored_rec(&F, bid, &pbn); if (pbn != 0x2938) pb = NULL; }   /* full OP_ID (the save's rule) */
        if (!pb) { const Op *d = default_op(cam_base_type(&c->p), mcam_is_metric(&F)); if (d) { pb = d->raw; pbn = d->raw_n; } }
        if (!pb || pbn < 0x1a0) return NULL;
        modal_pred = malloc(pbn); if (!modal_pred) return NULL;
        mcam_op_record_heights(&F, c, pb, pbn, modal_pred);
        pr = modal_pred; prn = pbn;
    }
    if (!pr || prn < 0x1a0) return NULL;
    modal_rec = malloc(n); if (!modal_rec) return NULL;
    memcpy(modal_rec, base, n);
    uint8_t *r = modal_rec;
    if (F.grp_ovr[1]) memcpy(r + 0x170, pr + 0x170, 10);          /* +0x170 value, +0x178 inc, +0x179 on */
    if (F.grp_ovr[2]) memcpy(r + 0x180, pr + 0x180, 10);
    if (F.grp_ovr[3]) { memcpy(r + 0x190, pr + 0x190, 8); r[0x198] = pr[0x198]; }
    return modal_rec;
}

/* ---- the project file (ours: the GRPSET / GRPNAME / GRPCMT lines, as the STOCK line of cui_doc.c) */
/* ---- a new machine group (formats/machine_group.md; the lathe sections are formats/lathe_machine_group.md). Mastercam: the ribbon's
   Machine > Mill / Lathe > Default (mastercam.dll FUN_18026b210 mill branch: SetValue(&machDefFile, path, 0, 1), FUN_180260fb0(8),
   FUN_18026d430(0); lathe branch: type 1, FUN_180260fb0(0x20), FUN_18026d430(1); decomp/lathe_mgroup/mc_machmenu3.c) -> FUN_18026d430
   "UpdateToolpathGroup" (mc_machmenu4.c l.331-400: OMcreateGroup(NULL, type, 0, 0, 1) = the machine group with no dialog, OMsetPostText,
   SetAbandonedToolsToMachineGroup, SetWCSToLatheDefault, then OMcreateGroup(NULL, type, mgid, 0, 1) = its toolpath group) and the
   Toolpaths manager's Groups > New Machine group > Mill / Lathe (COpMgrTree::OnRclick 0xe22 / 0xe23 = menu ids 3618 / 3619,
   decomp/opman_onrclick.c l.1576-1627: CreateGroup(this, type, 0, 0, NULL, 1) - the machine group, then the toolpath group, then
   EditGroup(id, 0) = the Machine Group Properties sheet). Both build the groups with CreateGroup (@1803949e0) / InitGroup (@1803718e0):
   here the part's group state is read from the base the save starts from (mcam_saveops.c new_base). Not undoable: CreateGroup records
   no undo (decoded: no undo call in CreateGroup / InitGroup). Ported only for a part with no machine group record and no operations
   (a new part); a second machine group (Mastercam adds one to an open part, whatever its type) is NOT PORTED (user decision LMG-7:
   refused, one message for every type). MENU = 1 from the manager's menu: CreateGroup's EditGroup(id, 0) (opman_handlers_d1.c EditGroup
   @180378ca0, page 0 = Files) opens the Machine Group Properties sheet; a mill group's sheet has its Stock Setup page (CGroupPg3, 1590,
   ported), a lathe group's lathe Stock Setup page is NOT PORTED and left out (cui_stock.c st_stock_page_shown; user decision LMG-6 (b),
   2026-12-02). Mill specifics: no SetWCSToLatheDefault on the manager path (0xe22 has no VTL / SetWCSToLatheDefault, l.1576-1596); the
   ribbon's FUN_18026d430 calls it for every type - what it does to a mill machine (DefaultLatheWCS of a mill machine) is NOT DECODED
   and not ported (as for the lathe: formats/lathe_machine_group.md 8); SetAbandonedToolsToMachineGroup (@180257f10,
   decomp/opman_helpers.c l.142-330) gives the tools whose machine group is gone (op_tool_info +0x274 < 1 after CheckToolsMachineGroup)
   to the new group when its machine is CCNCMachine::Type 1 / 3 or control type 4 - this program's part tools carry no machine group
   in memory: a tool is written with its op's machine group (mcam_saveops.c, op_tool_info +0x274 = op +0x5bc), which is this group's.
   Returns 1 when made. */
static const char *mg_type_name(int type) { return type == 1 ? "lathe" : type == 5 ? "router" : "mill"; }
/* the active machine group's type (op_group +0x19e8 of the group holding the insert arrow, mcam_load stock_gtype): 5 = router. The
   operation defaults readers ask it (mcam_saveops.c mcam_defaults_group_hook): a router group's new operations take the file its
   control names (default_ops_get -> OpDfltsFile(group) = CCNCMachine::OpDfltsFile(units): the control's file_ctrl +0x61e inch / +0x722
   metric, mcam_load ctl_opdef; formats/router_machine_group.md 1.4), on this host by lib_host; "" when it does not exist (RMG-1: the mill
   fallback of grp_defaults_file is not extended to router). 0 without a group */
static int mg_active_type(void) { return loaded && F.stock_rec ? F.stock_gtype : 0; }
static int mg_defaults_hook(int metric, char *path, size_t n) {
    int t = mg_active_type();
    if (path && n) {
        path[0] = 0;
        if (t == 5 && F.ctl_ok && F.ctl_opdef[metric ? 1 : 0][0]) { lib_host(F.ctl_opdef[metric ? 1 : 0], 1, path, n); if (!file_exists(path)) path[0] = 0; }
    }
    return t;
}
/* MD-3: CGroupPg0::OnOK's machine half over the saved part (mcam_saveops.c grp_patch -> mdef_rewrite, machine_def.md 7). A machine
   the reader does not follow (2018 parts: the ClassEnt components are ASSOC 42, formats/mcam_2018.md - unknown) is left as stored */
/* MD-3: SaveControlToDb @18005ae70 -> WriteControlToDB over the stored control (ctrl_rewrite_db): the in-memory control is the part's
   own (InitCtrlFromDb -> ReadControlTypePostFromDB reads the pages from the part), the post list the machine's control definition
   file (OpenControlRead + GetInternalPostListFromFile; not found -> none); records rewritten in place (same lengths) */
static int ctl_rewrite(uint8_t *d, size_t n, int32_t mach) {
    CtrlDef *pd = ctrl_open_mem(d, n); if (!pd) return 0;
    int ok = 0;
    for (int i = 0; i < pd->nmach; i++) {
        if (pd->mach[i].id != mach) continue;
        CtrlView old; if (ctrl_select_db(pd, pd->mach[i].ctl_id, &old) != 12) break;
        static McamHostEnv h; mcam_ctrl_host_env(&h); const CtrlWriteEnv env = h.ctl;   /* mcam_saveops.c: the host (MD-4a) */
        CtrlDef *fd = NULL;
        if (pd->mach[i].ctrl_file[0]) { char h[2048], err[256]; host_path(pd->mach[i].ctrl_file, h, sizeof h); fd = ctrl_open(h, err, sizeof err); }
        CtrlOutRec out[13];
        if (ctrl_rewrite_db(&old, &old, fd, old.ctype, pd->mach[i].post, &env, out, NULL, 0) == 13) {
            for (int k = 0; k < 13; k++) {
                const CtrlRec *r = k ? old.pg[k - 1] : old.ctl;
                size_t off = (size_t)(r->r - pd->buf);
                if (r->n == out[k].len && off + r->n <= n) memcpy(d + off, out[k].ent, r->n);
            }
            ok = 1;
            ctrl_out_free(out, 13);
        }
        if (fd) ctrl_free(fd);
        break;
    }
    ctrl_free(pd);
    return ok;
}
static int mg_rewrite(uint8_t *d, size_t n, int32_t mach) {
    ctl_rewrite(d, n, mach);                                  /* CGroupPg0::OnOK: SaveControlToDb first */
    mdef_file f; char err[256];
    if (!mdef_mem_load(&f, d, n, err, sizeof err)) return 0;
    mdef_machine *m = calloc(1, sizeof *m); int ok = 0;
    if (m && f.major <= 0x13 && mdef_machine_read(m, &f, mach)) {
        mdef_rewrite_opts o = { (uint32_t)time(NULL), 0, NULL, NULL }; mdef_saved out;
        if (mdef_rewrite(m, &o, &out, NULL, 0)) {
            ok = 1;
            for (int i = 0; i < out.n; i++) { const mdef_rec *r = &f.rec[out.rec[i].ref]; if (r->len == out.rec[i].len && r->off + 4 + r->len <= n) memcpy(d + r->off + 4, out.rec[i].ent, r->len); }
        }
        mdef_saved_free(&out);
    }
    free(m); mdef_file_free(&f);
    return ok;
}
void mg_install_hooks(void) { mcam_defaults_group_hook(mg_defaults_hook); mcam_machine_rewrite_hook(mg_rewrite); }
/* a machine group made on a part that already has one (formats/machine_group.md 6; user decision LMG-7 changed 2026-12-03): Mastercam's
   CreateGroup makes another root group and its toolpath group, and the insert arrow moves into the new toolpath group (MoveInsertItem,
   decomp/opman_handlers_d1.c l.2493 / l.2845), so it is the active group: the ops made from now on are in it (InitOperation ->
   SetDefaultOperationGroup: the insert arrow's group) and its machine / control / Stock Setup are the ones the operations and the
   dialogs read. The group is built as the first one (the same base, mcam_mgroup_base_write, read with mcam_load), then added to the
   part with its own ids, names and machine records (mcam_saveops.c mcam_mgroup_add); F's active-group fields become the new group's
   (mcam_take_mgroup_add). The ops and their selection stay as they are: what the tree's ReallySelectItem of the new group item
   (l.2495) does to the op selection is NOT DECODED. */
static int mg_add(int type, int menu) {
    char tmp[1100], msg[600]; const char *td = getenv("TMPDIR");
    snprintf(tmp, sizeof tmp, "%s/apprenticecam-mgroup-add-%d.mcam", td && td[0] ? td : "/tmp", (int)getpid());
    if (!mcam_mgroup_base_write(type, mcam_is_metric(&F), tmp, msg, sizeof msg)) { cui_message("Machine group", "The %s machine group cannot be made: %s", mg_type_name(type), msg); return 0; }
    McamFile T; memset(&T, 0, sizeof T);
    int ok = mcam_load(&T, tmp);
    if (!ok || !T.grp_rec) { if (ok) mcam_free(&T); remove(tmp); cui_message("Machine group", "The %s machine group cannot be made: its base does not read back", mg_type_name(type)); return 0; }
    if (!mcam_mgroup_add(&F, type, tmp, msg, sizeof msg)) { mcam_free(&T); remove(tmp); cui_message("Machine group", "The %s machine group cannot be made: %s", mg_type_name(type), msg); return 0; }
    remove(tmp);
    const struct McMgAdd *a = &F.mga[F.nmga - 1];
    mg_journal(type == 1 ? "MGROUP2 LATHE" : type == 5 ? "MGROUP2 ROUTER" : "MGROUP2 MILL", 0);
    mcam_take_mgroup_add(&F, &T, a); mcam_free(&T);
    mg_tp_cur = 0;                                             /* (the arrow: the new group's toolpath group, mg_active_tp) */
    snprintf(tp_grp_name, sizeof tp_grp_name, "%s", a->tname);
    snprintf(machine, sizeof machine, "%s", type == 1 ? "Lathe" : type == 5 ? "Router" : "Mill");   /* the ribbon context of the active group */
    grp_name_sync();
    if (msg[0]) snprintf(cam_msg, sizeof cam_msg, "%s", msg);
    doc_dirty = 1;
    if (menu) st_open(0);                                      /* EditGroup(id, 0): the sheet on its Files page */
    return 1;
}
/* the toolpath group holding the insert arrow (CamParams.mg_tp of a new op: cui_ops.c gen_commit): after a switch (mg_switch) the
   one it moved into, else the active group's when it was made here, else 0 (the save's default group, as before) */
int mg_active_tp(void) {
    if (!loaded || (mg_arrow_top && mg_arrow_top == F.grp_id)) return 0;   /* (the arrow at the machine group's top: in no toolpath group) */
    if (mg_tp_cur > 0) return mg_tp_cur;
    for (int a = 0; a < F.nmga; a++) if (F.mga[a].ng != 1 && F.mga[a].mid == F.grp_id) return F.mga[a].tid;
    return 0;
}
/* the Toolpaths manager of a part with two or more machine groups (COpMgrTree::LoadTree / AddGroup: every root group of the Toolpaths
   manager, +0x134 == 1 and no parent, with its toolpath groups under it, in the group list's order; each op under its toolpath group,
   record +0x2f4). One machine group: 0, the tree as before (one machine group, one toolpath group, every op). OUT[k]: depth 0 a machine
   group, 1 a toolpath group (a nested one is listed under its machine group); active = the group F's fields are (the insert arrow's).
   Only groups with op_group +0x134 == 1 are tree items (COperationsArray::InitGroups @18030a8c0, decomp/opman_opsarray.c). On open
   the active one is the last top-level such group (LoadTree @18037e0c0 / RetrieveInsertLocationGroupIndex @180901090, branch
   mdef-ui4, mcam_load.c); a group made here is appended last with +0x134 = 1 (mga_apply), so after save / reopen it is still the
   active one, as right after it is made (MoveInsertItem). */
static int32_t mg_root(int32_t id) {
    for (int hop = 0; hop < 32; hop++) {
        int k = -1; for (int i = 0; i < F.nlgrp; i++) if (F.lgrp[i].id == id) k = i;
        if (k < 0) return 0;
        if (F.lgrp[k].parent == 0) return id;
        id = F.lgrp[k].parent;
    }
    return 0;
}
int cui_mg_rows(CuiMgRow *out, int max) {
    if (!loaded || !F.lgrp) return 0;
    int nm = 0; for (int i = 0; i < F.nlgrp; i++) if (F.lgrp[i].tpg && F.lgrp[i].parent == 0) nm++;
    /* one machine group: every op under the one toolpath group; with two or more toolpath groups each is a row, as LoadTree shows them */
    if (nm < 2 && !(nm == 1 && (mg_rows_kept || mg_ntp() >= 2))) return 0;
    int32_t dtp = mg_active_tp(); if (!dtp && nm == 1) { dtp = F.nopgrp ? F.opgrp[0].tp : 0; for (int i = 0; !dtp && i < F.nlgrp; i++) if (F.lgrp[i].tpg && F.lgrp[i].parent) dtp = F.lgrp[i].id; }   /* (cui_mg_op_group's default) */
    int n = 0;
    for (int i = 0; i < F.nlgrp && n < max; i++) {
        if (!F.lgrp[i].tpg || F.lgrp[i].parent != 0) continue;
        CuiMgRow *r = &out[n++]; memset(r, 0, sizeof *r);
        r->id = F.lgrp[i].id; r->depth = 0; r->active = r->id == F.grp_id;
        snprintf(r->name, sizeof r->name, "%s", i < F.ngrp_names ? F.grp_names[i] : "");
        /* the Properties row: opmanres 3825 "Properties - " + the group's CCNCMachine::Comment (AppendGroupMachineDescription @180394980):
           the active group's as before, another's from its machine record (+0x1170 -> ASSOC 22, +0xdc5) */
        if (r->active) snprintf(r->props, sizeof r->props, "%s", grp_props_label());
        else {
            const char *c = NULL;
            for (int k = 0; F.lgrp_mach && k < F.nmdrec && !c; k++) if (F.mdrec[k].sub == 22 && F.mdrec[k].idn == F.lgrp_mach[i] && F.mdrec[k].n > 0xdc5 - 0x68) c = (const char *)F.mdrec[k].body + 0xdc5 - 0x68;
            char cm[0xd0] = ""; if (c) snprintf(cm, sizeof cm, "%.*s", 0xcf, c);
            snprintf(r->props, sizeof r->props, "Properties - %s", cm[0] ? cm : "Mill Default");
        }
        for (int j = 0; j < F.nlgrp && n < max; j++) {
            if (!F.lgrp[j].tpg || F.lgrp[j].parent == 0 || mg_root(F.lgrp[j].id) != F.lgrp[i].id) continue;
            CuiMgRow *t = &out[n++]; memset(t, 0, sizeof *t);
            t->id = F.lgrp[j].id; t->depth = 1; t->active = r->active && mg_arrow_top != F.grp_id && F.lgrp[j].id == (dtp ? dtp : t->id);
            int made = 0; for (int a = 0; a < F.nmga; a++) if (F.mga[a].tid == t->id) made = 1;
            snprintf(t->name, sizeof t->name, "%s", t->active && made ? tp_grp_name : j < F.ngrp_names ? F.grp_names[j] : "");
        }
    }
    return n;
}
/* the toolpath group op I is shown under (its id; 0 = none known): a stored op's record +0x2f4 (as read, McamFile.opgrp, also for one
   taken over here), an op made in a group made here its CamParams.mg_tp, any other op made here the part's default group - the one the
   save writes (mcam_saveops.c my_group: the part's first op's group, else its first toolpath group) */
static int mg_index(int32_t id);
int cui_mg_op_group(int i) {
    if (!loaded || i < 0 || i >= F.nops) return 0;
    for (int j = 0; j < ncamops; j++) if (camops[j]->op_index == i) {
        if (camops[j]->p.mg_tp > 0) return camops[j]->p.mg_tp;
        if (camops[j]->p.file_op_id > 0) for (int k = 0; k < F.nopgrp; k++) if (F.opgrp[k].id == camops[j]->p.file_op_id) return F.opgrp[k].tp;
        if (F.nopgrp) return F.opgrp[0].tp;
        for (int k = 0; k < F.nlgrp; k++) if (F.lgrp[k].parent != 0) return F.lgrp[k].id;
        return 0;
    }
    for (int k = 0; k < F.nopgrp; k++) if (F.opgrp[k].id == F.ops[i].id) return F.opgrp[k].tp;
    if (F.ops[i].made && F.ops[i].opcode == 150 && F.ops[i].raw) { int32_t g; memcpy(&g, F.ops[i].raw + 0x2f4, 4); return g; }   /* a Probe op made here: its record's */
    if (F.ops[i].made && F.ops[i].raw && F.ops[i].raw_n >= 0x5c0) {   /* a Transform / Stock Model op made here: its record's own group (it is not in opgrp: before 2026-12-16 such an op had no row in a tree with several groups) */
        int32_t g; memcpy(&g, F.ops[i].raw + 0x2f4, 4); if (mg_index(g) >= 0 && F.lgrp[mg_index(g)].parent != 0) return g;
        if (F.nopgrp) return F.opgrp[0].tp;                             /* none: the part's default group, as the save writes (my_group) */
        for (int k = 0; k < F.nlgrp; k++) if (F.lgrp[k].parent != 0) return F.lgrp[k].id;
    }
    return 0;
}
/* the root machine group op I is in: RetrieveRootMachineGroup(op +0x28c) as list_op_get_prev tests it (DT-1, cui_ops.c prev_op_source) -
   the root of its toolpath group (cui_mg_op_group); 0 = not known */
int32_t cui_mg_op_machine(int i) { int32_t g = cui_mg_op_group(i); return g ? mg_root(g) : 0; }
/* another group made the active one (formats/machine_group.md 7; the Toolpaths manager's click, COpMgrTree::Selchanged ->
   MoveInsertItem): MID the machine group, TP the toolpath group the insert arrow goes into (0: its first). The active group's edits
   are kept in its record (mcam_mgroup_image -> mga_capture, F.mgov), then the part image is read with MID as the active group
   (mcam_load_active_grp) and its fields taken: machine, control, Stock Setup, Files / Tool settings. Returns 1 when it switched */
static int32_t mg_first_tp(int32_t mid) {
    for (int j = 0; j < F.nlgrp; j++) if (F.lgrp[j].tpg && F.lgrp[j].parent != 0 && mg_root(F.lgrp[j].id) == mid) return F.lgrp[j].id;
    return 0;
}
static int mg_is_root(int32_t mid) {
    for (int i = 0; i < F.nlgrp; i++) if (F.lgrp[i].id == mid && F.lgrp[i].tpg && F.lgrp[i].parent == 0) return 1;
    return 0;
}
static int mg_load(int32_t mid, int32_t tp);
int mg_switch(int32_t mid, int32_t tp) {
    if (!loaded || !F.lgrp || !mg_is_root(mid)) return 0;
    if (tp <= 0 || mg_root(tp) != mid) tp = mg_first_tp(mid);
    if (mid == F.grp_id) {                                   /* the active group: the arrow only moves (another of its toolpath groups) */
        int cur = mg_active_tp() ? mg_active_tp() : mg_first_tp(mid);
        if (tp && (tp != cur || mg_arrow_top == mid)) { mg_tp_cur = tp; mg_arrow_top = 0; grp_name_sync(); }
        return 0;
    }
    mg_arrow_top = 0;
    return mg_load(mid, tp);
}
/* MID's record (with the edits kept in F.mgov) made the active group's fields (mg_switch; mg_project_replay for the group a part opens with) */
static int mg_load(int32_t mid, int32_t tp) {
    /* the planes (UpdateSystemFromGroup @180368430, decomp/opman_tree_all.c l.24809): first SetGroupViews(the group left) @180381ec0
       -> TpGrpMgr::SetGroupViews @1808f7140 (decomp/mccore_dbread.c): the active plane + origin of each type (CombineActivePlaneAndOrigin)
       into its group_views +0x708 + type * 0x68. Kept here per group for the session (writing them into the group record is NOT PORTED, as
       for the active group's own plane changes, cui_bbox.c) */
    if (F.grp_id) {
        int v = 0; while (v < nmg_views && mg_views[v].id != F.grp_id) v++;
        if (v < 64) { if (v == nmg_views) nmg_views++; mg_views[v].id = F.grp_id; for (int t = 0; t < 4; t++) { mg_views[v].act[t] = plane_active[t]; mg_views[v].org[t] = plane_active_org[t]; } }
    }
    char tmp[1100], msg[600]; const char *td = getenv("TMPDIR");
    snprintf(tmp, sizeof tmp, "%s/apprenticecam-mgroup-switch-%d.mcam", td && td[0] ? td : "/tmp", (int)getpid());
    if (!mcam_mgroup_image(&F, tmp, msg, sizeof msg)) { remove(tmp); cui_message("Machine group", "The machine group is not made the active one: %s", msg); return 0; }
    McamFile T; memset(&T, 0, sizeof T);
    mcam_load_active_grp = mid;
    int ok = mcam_load(&T, tmp);
    mcam_load_active_grp = 0;
    remove(tmp);
    if (!ok || !T.grp_rec || T.grp_id != mid) { if (ok) mcam_free(&T); cui_message("Machine group", "The machine group is not made the active one: the part image does not read back"); return 0; }
    mcam_take_mgroup_switch(&F, &T); mcam_free(&T);
    F.stock_dirty = F.stock_plane_dirty = F.grp_dirty = F.grp_rewrite = 0;  /* (the edits are in the group records, F.mgov: the save writes them) */
    for (int o = 0; o < F.nmgov; o++) if (F.mgov[o].id == mid) { F.stock_dirty = F.mgov[o].stock_dirty; F.stock_plane_dirty = F.mgov[o].stock_plane_dirty; F.grp_dirty = F.mgov[o].grp_dirty; F.grp_rewrite = F.mgov[o].rewrite; }
    mg_tp_cur = tp;
    /* UpdateSystemFromGroup @180368430 (decomp/opman_tree_all.c l.24809; MoveInsertItem calls it with the arrow's machine group,
       l.4637-4639): the product bit of the group's machine type (mill 8, lathe 0x20, router 0x40, wire 0x10) is switched on
       (FUN_180260fb0(bit, 1): the ribbon context) - op_group +0x19e8 here (McGrpLathe.gtype: 0 / 1 / 5; another type keeps the
       context, NOT DECODED). The planes: below. The post text, the lathe boundaries and
       the coordinate display it also sets are NOT PORTED (user decision MG2-9) */
    for (int i = 0; i < F.nlgrp; i++) if (F.lgrp[i].id == mid) {
        int t = F.lgrp[i].gtype;
        if (t == 0 || t == 1 || t == 5) snprintf(machine, sizeof machine, "%s", t == 1 ? "Lathe" : t == 5 ? "Router" : "Mill");
    }
    /* then the new group's planes (l.24809+227..+278): for each type 0..3 (Plane::GetTypes @1803daec0, Ghidra mastercam.dll:
       types[TypeToInt(k)] = k for k = 0..3, TypeToInt @1803dfa90 = identity below 4 (decomp/mastercam_planetype.c) - so slot k is
       PlaneType k: 0 Cplane, 1 Tplane, 2 Gview, 3 WCS) the slot's plane id > 0 -> SetActivePlane(type, id); an id the part does not
       have -> SetActivePlane(type, the slot's matrix / origin) NOT PORTED (the plane stays; Mastercam adds a plane there when none
       matches - MastercamPlanes::Add, which marks the document changed);
       id 0 -> the active plane is written into the slot (Plane::Convert; not for type 2) and stays active. The plane's coordinate display
       conversion (SearchPlanePtr with the display type, l.24809+246..+259) is NOT PORTED. A group already left in this session gets the
       planes it was left with (its slots as SetGroupViews wrote them) */
    {
        int v = 0; while (v < nmg_views && mg_views[v].id != mid) v++;
        if (v < nmg_views) for (int t = 0; t < 4; t++) { plane_set_active(t, mg_views[v].act[t]); if (t != 2) plane_set_active_org(t, mg_views[v].org[t]); }
        else for (int i = 0; i < F.nlgrp; i++) if (F.lgrp[i].id == mid)
            for (int t = 0; t < 4; t++) if (F.lgrp[i].view[t] > 0 && plane_exists(F.lgrp[i].view[t])) plane_set_active(t, F.lgrp[i].view[t]);
    }
    stock_calc_store();                                      /* the Stock Setup shown: the active group's */
    for (int a = 0; a < F.nmga; a++) if (F.mga[a].tid == tp)  /* a toolpath group made here: its label (mg_add) */
        for (int i = 0; i < F.nlgrp && i < F.ngrp_names; i++) if (F.lgrp[i].id == tp) snprintf(tp_grp_name, sizeof tp_grp_name, "%s", F.grp_names[i]);
    grp_name_sync();
    ncn_group_note();                                    /* its control's NCI folder, for its stored ops' names (cui_ncname.c, FUN_1802a8ce0) */
    /* the document is not marked changed, as in Mastercam: its modified flag (DAT_1813cad29 in mccore: has_db_changed @1802c50f0,
       read by SaveDbIfChanged @180328480) is set only by db_has_changed @1802c4750 (Ghidra RefsTo: its one writer besides dbinit /
       set_db_unchanged). On the switch (MoveInsertItem -> UpdateSystemFromGroup -> SetGroupViews) and around the sheet
       (EditGroup, EditGroupPropertiesDlg after OK or Cancel, OnEditGroupDone) the calls that reach it are all conditional:
       MastercamPlanes::Add @1802ae620 when a plane must be created (SetActivePlane @1802c9cc0 / TpGrpMgr::SetGroupViews when no plane
       matches), CreateNewMachine for a group without a machine, DeleteBufferedOperations with deleted ops buffered, the lathe
       setup components / stock boundaries when changed (SetupComponentsChanged, UpdateStockModelLatheBoundaryReferences @1800ae6a0
       on a changed pair), Mark2dHSTOpsRefMachStockDef4Regen when FUN_1801e1a20 sees a stock change, and record repairs in
       DatabaseRetrieve / read_ent_from_disk (formats/machine_group.md 7.4). The edits kept in F.mgov were marked when they were made */
    return 1;
}
/* a Properties page of a group that is not the active one (COpMgrTree::Selchanged kinds -0x10..-0x12, decomp/opman_tree_all.c
   l.41732-41761): EditGroup @180378ca0 (the clicked row's machine group id, page) posts EditGroupPropertiesDlg @1801e1f50
   (decomp/mastercam_grpprops.c), which before the sheet calls OMmoveInsertItemIntoMachineGroup(the group) @180323c50 (Ghidra,
   mastercam.dll): when the group is not the active machine group, OMmoveInsertItem(-group, 1) -> COpMgrTree::MoveInsertItem(-group, 1, 0,
   1) @1800c3b00 -> @1800c3c50: the arrow at the group's top (after Properties, l.4535-4548) and UpdateSystemFromGroup(1, that group)
   (l.4637-4639) - the group becomes the active one, whether the sheet is OKed or cancelled, and stays active (nothing after DoModal moves
   the arrow back; OnEditGroupDone @1803977d0 only sets the toolbars, the NC suffix map and reloads the tree). The toolpath group new ops
   go into with the arrow at the machine group's top (GetInsertItemInfo @180379ca0, OMinsertInfo +0xc = the machine group) is NOT
   DECODED: mg_switch's first toolpath group of the group, as for the switches before */
int mg_edit_group(int32_t mid, int page) {
    if (loaded && mid != F.grp_id && mg_is_root(mid)) {
        if (!mg_switch(mid, 0)) return 0;
        mg_arrow_top = mid; mg_tp_cur = 0; grp_name_sync();  /* MoveInsertItem(-group): the arrow at the group's top, in none of its toolpath groups */
    }
    st_open(page);
    return 1;
}
/* the toolpath group of an operation being made (cui_ops.c, a new op): with the insert arrow at the active machine group's top, Mastercam
   makes a new toolpath group under it and the arrow goes into it - TpGrpList::SetDefaultOperationGroup @180901440 (InitOperation's
   first call, decomp/mccore_ops.c l.224; decomp/xformop/xform_assoc.c l.15759): OMgetActiveGroup(1) is a machine group (+0x10c == 0) ->
   OMcreateGroup(NULL, its type, its id, 0, 1), no message (the Toolpaths manager's own toolpath menu goes through
   ForceArrowIntoToolpathGroup @18035da30, decomp/opman_tree_all.c l.17532, which creates it the same way and posts opmanres 160 "Toolpath
   operations cannot reside in a Machine Group. A Toolpath Group has been created for you." + the name - that menu is not ported).
   Formats/machine_group.md 7.5. Else the arrow's toolpath group (mg_active_tp) */
int mg_new_op_tp(void) {
    if (loaded && mg_arrow_top && mg_arrow_top == F.grp_id) {
        int32_t tid = 0; char msg[600];
        mg_arrow_top = 0;
        if (!mcam_tpgroup_add(&F, F.grp_id, &tid, msg, sizeof msg)) cui_message("Toolpath group", "The toolpath group is not made: %s", msg);
        else {
            mcam_take_tpgroup_add(&F, &F.mga[F.nmga - 1]);
            mg_journal("MGTPG %d", F.grp_id);
            mg_tp_cur = tid; snprintf(tp_grp_name, sizeof tp_grp_name, "%s", F.mga[F.nmga - 1].tname);
            grp_name_sync();
        }
        mg_arrow_top = 0;
    }
    return mg_active_tp();
}
/* Groups > Rename on a machine group that is not the active one (OnRclick 0xe01, decomp/opman_onrclick.c l.1496: the clicked group's
   item, ReallySelectItem + EditLabel - no arrow move): its name. cm_mgid = the right-clicked machine group (0: the active one) */
int32_t cm_mgid;
const char *mg_group_name(int32_t mid) {
    for (int i = 0; loaded && i < F.nlgrp && i < F.ngrp_names; i++) if (F.lgrp[i].id == mid) return F.grp_names[i];
    return mach_grp_name;
}
void mg_rename_other(int32_t mid, const char *nm) {
    int32_t bid = F.grp_id, btp = mg_tp_cur, bat = mg_arrow_top; char bm[32]; snprintf(bm, sizeof bm, "%s", machine);
    if (!mg_switch(mid, 0)) return;
    grp_set_name(nm);
    mg_switch(bid, btp); mg_tp_cur = btp; mg_arrow_top = bat; snprintf(machine, sizeof machine, "%s", bm); grp_name_sync();
}
/* the active group is not the one the part opens with (the last top-level group of the tree, mcam_load.c / mga_apply) */
int mg_switched(void) {
    if (!loaded || !F.lgrp || !F.grp_rec) return 0;
    int32_t last = 0; for (int i = 0; i < F.nlgrp; i++) if (F.lgrp[i].tpg && F.lgrp[i].parent == 0) last = F.lgrp[i].id;
    return last && F.grp_id != last;
}
/* doc_write, before its STOCK line: the project reopens with the LAST group active, as Mastercam reopens its part (user decision MG2-8,
   2026-12-03: follow Mastercam). When another group is active, its edits go into its record (F.mgov: the MGREC lines) and the STOCK /
   GRPSET lines - which apply to the active group on reading - are not written. Returns 1 then */
int mg_project_capture(void) {
    if (!mg_switched()) return 0;
    if (F.stock_dirty || F.grp_dirty) {
        char tmp[1100], msg[600]; const char *td = getenv("TMPDIR");
        snprintf(tmp, sizeof tmp, "%s/apprenticecam-mgroup-proj-%d.mcam", td && td[0] ? td : "/tmp", (int)getpid());
        if (!mcam_mgroup_image(&F, tmp, msg, sizeof msg)) cui_message("Machine group", "The active group's edits are not kept in the project: %s", msg);
        remove(tmp);
    }
    return 1;
}
/* doc_read (cui_doc.c): the project's MGREC / MGH lines into F.mgov (gp_write_project). The active group is the one the part opens with
   (MG2-8; an MGACTIVE line of an earlier project is ignored); when its record is among them, its fields are read from it */
void mg_project_replay(FILE *f) {
    char line[2048]; int cur = -1, at = 0;
    rewind(f);
    while (fgets(line, sizeof line, f)) {
        int id, a, b, c;
        if (!strncmp(line, "MGREC ", 6) && sscanf(line + 6, "%d %d %d %d", &id, &a, &b, &c) == 4) {
            int o = 0; while (o < F.nmgov && F.mgov[o].id != id) o++;
            if (o == F.nmgov) { F.mgov = realloc(F.mgov, sizeof *F.mgov * (size_t)(F.nmgov + 1)); F.nmgov++; }
            int rw = 0; sscanf(line + 6, "%*d %*d %*d %*d %d", &rw);   /* (the 5th: the sheet was OKed, 7.6; older projects: none) */
            memset(&F.mgov[o], 0, sizeof F.mgov[o]); F.mgov[o].id = id; F.mgov[o].stock_dirty = a; F.mgov[o].stock_plane_dirty = b; F.mgov[o].grp_dirty = c; F.mgov[o].rewrite = rw;
            cur = o; at = 0;
        } else if (!strncmp(line, "MGH ", 4) && cur >= 0) {
            for (const char *q = line + 4; at < 0x1ae0 && q[0] && q[1] && q[0] != '\n'; q += 2) { unsigned v; if (sscanf(q, "%2x", &v) != 1) break; F.mgov[cur].rec[at++] = (uint8_t)v; }
        }
    }
    for (int o = 0; o < F.nmgov; o++)                       /* a group renamed while it was not the active one: the tree's name (+4) */
        for (int i = 0; i < F.nlgrp && i < F.ngrp_names; i++) if (F.lgrp[i].id == F.mgov[o].id && F.mgov[o].grp_dirty)
            snprintf(F.grp_names[i], 0x105, "%.*s", 0x104, (const char *)F.mgov[o].rec + 4);
    for (int o = 0; o < F.nmgov; o++) if (loaded && F.mgov[o].id == F.grp_id && mg_is_root(F.grp_id)) { mg_load(F.grp_id, 0); mg_tp_cur = 0; break; }
}
/* a click on a row under op I (Parameters, tool, geometry, toolpath: COpMgrTree::Selchanged kinds -0xd..-3 / -0x1c..-0x14,
   decomp/opman_tree_all.c l.41525-41536): MoveInsertItem(the op's id, 1) puts the insert arrow after the op in its group (l.4558-4611)
   and UpdateSystemFromGroup(1, the arrow's machine group) makes that group the active one (l.4637-4639). The op row, a group row,
   Properties and its pages do not move the arrow */
void mg_arrow_after_op(int i) {
    if (loaded) probenew_arrow(i);                      /* where a new Probe op goes (cui_probenew.c) */
    if (!loaded || !F.lgrp) return;
    int32_t tp = cui_mg_op_group(i), mid = tp > 0 ? mg_root(tp) : 0;
    if (mid > 0 && mid != tp) mg_switch(mid, tp);
}
/* the K-th (1-based) machine group of the Toolpaths manager (tests), 0 none */
int32_t mg_root_k(int k) {
    for (int i = 0; loaded && F.lgrp && i < F.nlgrp; i++) if (F.lgrp[i].tpg && F.lgrp[i].parent == 0 && --k == 0) return F.lgrp[i].id;
    return 0;
}
/* tests: the tree of a part with two or more machine groups (step mgtree) */
void mg_tree_dump(void) {
    CuiMgRow r[64]; int n = cui_mg_rows(r, 64);
    if (!n) { printf("    mgtree: one machine group\n"); return; }
    for (int k = 0; k < n; k++) {
        printf("    mgtree %s%s %d '%s'%s", r[k].depth ? "  toolpath group" : "machine group", r[k].active ? " (active)" : "", r[k].id, r[k].name, r[k].depth ? ":" : "");
        if (!r[k].depth) printf(" | %s", r[k].props);
        else for (int i = 0; i < F.nops; i++) if (cui_mg_op_group(i) == r[k].id) printf(" %d", i + 1);
        putchar('\n');
    }
    for (int a = 0; a < F.nmga; a++)
        if (F.mga[a].ng == 1) printf("    mgtree made here: toolpath group %d '%s' under %d\n", F.mga[a].tid, F.mga[a].tname, F.mga[a].mid);
        else printf("    mgtree made here: type %d groups %d / %d machine %d control %d records %zu bytes\n", F.mga[a].type, F.mga[a].mid, F.mga[a].tid, F.mga[a].mach, F.mga[a].ctl, F.mga[a].recsn);
    if (mg_arrow_top) printf("    mgtree insert arrow at the top of machine group %d\n", mg_arrow_top);
}
int mg_create(int type, int menu) {
    if (!loaded && cui_hooks.new_part) { cui_hooks.new_part(); if (F.new_mgroup == 1 + type) return 1; }   /* File > New made it (16017) */
    if (F.path[0] && !F.grp_rec && !F.new_mgroup) {
        cui_message("Machine group", "The %s machine group is not made here: this part was opened without a machine group (Mastercam adds one to it; NOT PORTED).", mg_type_name(type));
        return 0;
    }
    if (F.new_mgroup || F.path[0] || F.grp_rec || F.nops > 0) return mg_add(type, menu);   /* a part with a machine group: another one */
    char tmp[1100], msg[600]; const char *td = getenv("TMPDIR");
    snprintf(tmp, sizeof tmp, "%s/apprenticecam-mgroup-base-%d.mcam", td && td[0] ? td : "/tmp", (int)getpid());
    int metric = mcam_is_metric(&F);
    if (!mcam_mgroup_base_write(type, metric, tmp, msg, sizeof msg)) { cui_message("Machine group", "The %s machine group cannot be made: %s", mg_type_name(type), msg); return 0; }
    McamFile T; memset(&T, 0, sizeof T);
    int ok = mcam_load(&T, tmp);
    remove(tmp);
    if (!ok || !T.grp_rec) { if (ok) mcam_free(&T); cui_message("Machine group", "The %s machine group cannot be made: its base does not read back", mg_type_name(type)); return 0; }
    mcam_take_mgroup(&F, &T); mcam_free(&T);
    F.new_mgroup = 1 + type;
    snprintf(machine, sizeof machine, "%s", type == 1 ? "Lathe" : type == 5 ? "Router" : "Mill");
    grp_name_sync();
    if (msg[0]) snprintf(cam_msg, sizeof cam_msg, "%s", msg);
    if (menu) st_open(0);                                      /* EditGroup(id, 0): the sheet on its Files page */
    return 1;
}
int lmg_create(int menu) { return mg_create(1, menu); }
/* the first toolpath of a part without a machine group (formats/machine_group.md "First toolpath"): InitOperation (mccore @180046660,
   decomp/mccore_ops.c l.224) starts with TpGrpList::SetDefaultOperationGroup(0) (@180901440, decomp/xformop/xform_assoc.c l.15759), which
   calls OMgetActiveGroup(1) (mastercam.dll @180322e40, decomp/mill_mgroup/mc_newgrp.c): an empty group list -> OMcreateGroup(NULL,
   product_number(), 0, 0, 0) (the machine group, no dialog, no message) and OMcreateGroup(NULL, type, its id, 0, 1) (its toolpath group).
   product_number (mccore @1808c4d20) = the active product: 0 mill here (core_ui machine "Mill", the context a new part starts in). The
   group is made as Machine > Mill makes it (mg_create; OMcreateGroup = COpMgrTree::CreateGroup @180395600 -> @1803949e0 in both). Only
   for a part without a machine group record and without operations (the group list is empty); a part in another context (Router,
   Wire: their groups are NOT PORTED) keeps the defaults library's groups as before. Called where a new operation is initialised
   (cui_ops.c open_params). Returns 1 when a group was made. */
/* ---- the active product (Mastercam's product enable bits; formats/machine_group.md "Startup product").
   File > New (and the session start, which runs it) is OnNewDocument (mastercam.dll FUN_1802a0040, decomp/mill_mgroup/mc_newgrp.c):
   CMastercamApp::LoadStartupProduct (@18028fb60, decomp/mill_mgroup/mc_startprod.c) maps the StartupProduct global - config 16017
   "Startup product" (mccore FUN_1801d7920 l.29, decomp/mill_mgroup/core_cfg16017.c) - 0 -> bits 8 (mill), 1 -> 0x20 (lathe),
   2 -> 0x10 (wire), 5 -> 0x40 (router), 6 -> 0x100 (mill-turn), 3 -> 0 (Design). Bits 0 or 0x100 become bits 4, type 3 (no machine);
   FUN_180260fb0(bits) sets the ribbon context (8 -> context 0, 0x20 -> 1, 0x10 -> 2, 0x40 -> 5, 0x100 -> 6, else 3 = Design: the
   ribbon resource has no context tabs for it, viewer/ui/layout.txt); a type other than 3 gets OMcreateGroup(NULL, type, 0, 0, 1) +
   its toolpath group at once. With the Design product: COpMgrTree::OnRclick shows no menu when no group was clicked
   ((GetProdEnableBits() & 6) != 0, decomp/opman_onrclick.c l.737-741) and InitOperation returns at once (decomp/mccore_ops.c
   l.201-202): no toolpath until Machine > Mill / Lathe makes a group. Values 2 / 5 (a wire / router group: NOT PORTED) give that
   context without a group; a value LoadStartupProduct does not map (4, 7.., or no 16017 in the config) leaves the caller's bits -
   NOT DECODED: the Mill context without a group, as before. machine[] holds the product: "Mill", "Lathe", "Wire", "Router",
   "Design". */
static int startup_product(void) {
    char v[32] = ""; mcam_config_value(loaded ? mcam_is_metric(&F) : 1, 16017, v, sizeof v);
    return v[0] ? atoi(v) : -1;
}
const char *mg_startup_machine(void) {
    switch (startup_product()) {
    case 0: return "Mill"; case 1: return "Lathe"; case 2: return "Wire"; case 5: return "Router";
    case 3: case 6: return "Design";                             /* bits 0 / 0x100 -> 4: no machine */
    default: return "Mill";                                      /* NOT DECODED (see above) */
    }
}
void mg_new_part(void) {
    int sp = startup_product();
    snprintf(machine, sizeof machine, "%s", mg_startup_machine());
    if (sp == 0) mg_create(0, 0);                                /* OMcreateGroup(NULL, 0, 0, 0, 1) + the toolpath group */
    if (sp == 1) mg_create(1, 0);
    if (sp == 5) mg_create(5, 0);                                /* router (router-mgroup): OMcreateGroup(NULL, 5, ...) + its toolpath group */
}
int prod_design(void) { return !strcmp(machine, "Design"); }
/* no machine group at all (the Toolpaths tree empty): the Design product's part before Machine > Mill / Lathe / Router made a group -
   File > New with config 16017 = 3 makes none (FUN_1802a0040 step 5, formats/machine_group.md 2 / 5), and nothing in Design makes one
   (InitOperation returns at once, decomp/mccore_ops.c l.201-202); a part read without a group record likewise. COpMgrTree then
   holds no item (InitEmptyTree's callers NOT DECODED: not run here) */
int mg_none(void) { return loaded && prod_design() && !F.grp_rec && !F.new_mgroup && F.nops == 0 && ncamops == 0; }
/* after File > Open (FUN_1802a07c0, decomp/mill_mgroup/mc_newgrp.c l.217-290): the first root machine group (+0x134 == 1,
   +0x10c == 0) whose machine definition (+0x355) names a known kind (MCMDFileExtension::Version for kinds 1 .mcam-mmd / 2 .mcam-lmd /
   5 .mcam-rmd / 3 .mcam-wmd) sets machDefFile of that kind, product 8 / 0x20 / 0x40 / 0x10. Here: the part's machine group record
   (mcam_load: grp_mdef); older versions' "mmd-9" / "lmd-9" counted as the kinds (MCMDFileExtension::Version's version rule is
   NOT DECODED). No such group: FUN_180260fb0 is called with arguments the decompile lost - NOT DECODED: the product stays. */
void mg_product_after_open(void) {
    if (!loaded || !F.grp_rec || !F.grp_mdef[0]) return;
    const char *d = strrchr(F.grp_mdef, '.'); if (!d) return;
    char e[32]; snprintf(e, sizeof e, "%s", d + 1); for (char *c = e; *c; c++) *c = (char)tolower((unsigned char)*c);
    const char *m = strstr(e, "mmd") ? "Mill" : strstr(e, "lmd") ? "Lathe" : strstr(e, "rmd") ? "Router" : strstr(e, "wmd") ? "Wire" : NULL;
    if (m) snprintf(machine, sizeof machine, "%s", m);
}
int mg_first_op(void) {
    /* product_number() (mccore @1808c4d20, decomp/router_mgroup/core_prodcode.c): bits 0x40 -> 5 (router), else 0 here (mill) */
    int type = !strcmp(machine, "Mill") ? 0 : !strcmp(machine, "Router") ? 5 : -1;
    if (!loaded || F.new_mgroup || F.path[0] || F.grp_rec || F.nops > 0 || ncamops > 0 || type < 0) return 0;
    /* not when the part's group state was already edited here (Stock Setup / the group sheet on the library group): in Mastercam that
       state lives in a machine group, which a part without one cannot have, so no decoded order covers it; making the group now would
       drop the edits (open question MMG-3, formats/user_decisions.md) */
    if (F.stock_dirty || F.stock_plane_dirty || F.grp_dirty) return 0;
    return mg_create(type, 0);
}
/* the machine group's Properties row: opmanres 3825 "Properties" + " - " + CCNCMachine::Comment (COpMgrTree::AppendGroupMachineDescription
   @180394980, decomp/opman_tree_all.c l.36613): the active group's machine (F.mach_comment, the machine record +0xdc5), a new part's
   = the defaults library's (tl6410_mach, the group the save starts from). No machine read: the label this program showed before */
const char *grp_props_label(void) {
    static char b[300];
    const McamFile *s = F.mach_ok ? &F : loaded ? tl6410_mach() : NULL;
    if (s && s->mach_ok && s->mach_comment[0]) snprintf(b, sizeof b, "Properties - %s", s->mach_comment);
    else snprintf(b, sizeof b, "Properties - Mill Default");
    return b;
}

void gp_write_project(FILE *f) {
    if (F.new_mgroup) fprintf(f, "MGROUP %s\n", F.new_mgroup == 2 ? "LATHE" : F.new_mgroup == 6 ? "ROUTER" : "MILL");   /* ours: the machine group made here (mg_create) */
    /* ours: the machine groups added after it (MGROUP2, mg_add; machine_group.md 6), the toolpath groups made under machine group N
       (MGTPG N, mg_new_op_tp, 7.5) and the groups deleted (MGDEL id, 8), in the order they happened (mg_jl) */
    for (int k = 0; k < nmg_jl; k++) fprintf(f, "%s\n", mg_jl[k]);
    /* MG2-3 (ours): the records of the groups edited while they were the active one (F.mgov, mcam_saveops.c mga_capture), in hex
       (formats/machine_group.md 7). The project reopens with the last group active (MG2-8: as Mastercam); doc_read replays these before
       STOCK / GRPSET, which apply to that group (not written when another group is active: mg_project_capture) */
    for (int o = 0; o < F.nmgov; o++) {
        if (F.mgov[o].rewrite) fprintf(f, "MGREC %d %d %d %d 1\n", F.mgov[o].id, F.mgov[o].stock_dirty, F.mgov[o].stock_plane_dirty, F.mgov[o].grp_dirty);
        else fprintf(f, "MGREC %d %d %d %d\n", F.mgov[o].id, F.mgov[o].stock_dirty, F.mgov[o].stock_plane_dirty, F.mgov[o].grp_dirty);
        for (int k = 0; k < 0x1ae0; k += 400) { fputs("MGH ", f); for (int j = k; j < k + 400 && j < 0x1ae0; j++) fprintf(f, "%02x", F.mgov[o].rec[j]); fputc('\n', f); }
    }
    for (int k = 0; k < F.nopgrp; k++) if (F.opgrp[k].moved) fprintf(f, "OPGRP %d %d %d\n", F.opgrp[k].id, F.opgrp[k].tp, F.opgrp[k].mg);   /* ours: a stored op dropped into another toolpath group (cui_opdrag.c) */
    if (F.grp_mppost) fprintf(f, "GRPMPPOST 1\n");           /* ours (GP_MPPOST): only when on, so older projects read the same */
    if (!F.grp_dirty || mg_switched()) return;
    fprintf(f, "GRPSET %d %d %.17g %.17g %.17g %.17g %d %d %d %d %d %d %d %d\n", F.grp_prog, F.grp_fs_mode, F.grp_rpm, F.grp_feed, F.grp_retract, F.grp_plunge,
            F.grp_ovr[0], F.grp_ovr[1], F.grp_ovr[2], F.grp_ovr[3], F.grp_tcfg[0], F.grp_tcfg[1], F.grp_tcfg[2], F.grp_tcfg[3]);
    fprintf(f, "GRPNAME %s\n", F.grp_name);
    if (F.grp_rewrite) fprintf(f, "GRPOK 1\n");             /* ours: the sheet was OKed (the save's machine / control rewrite, 7.6) */
    fputs("GRPCMT ", f);                                       /* \\ \r \n escaped */
    for (const char *p = F.grp_comment; *p; p++) { if (*p == '\\') fputs("\\\\", f); else if (*p == '\r') fputs("\\r", f); else if (*p == '\n') fputs("\\n", f); else fputc(*p, f); }
    fputc('\n', f);
}
int gp_read_project_line(const char *line) {
    if (!strncmp(line, "MGROUP ", 7) || !strncmp(line, "MGROUP2 ", 8) || !strncmp(line, "MGREC ", 6) || !strncmp(line, "MGH ", 4) || !strncmp(line, "MGTPG ", 6) || !strncmp(line, "MGDEL ", 6)
        || !strncmp(line, "MGACTIVE ", 9) || !strncmp(line, "MGTPGF ", 7) || !strncmp(line, "MGSH ", 5) || !strncmp(line, "MGMOVE ", 7) || !strncmp(line, "MGCOPY ", 7)) return 1;   /* made by doc_read before the project's other lines (cui_doc.c, mg_project_replay) */
    if (!strncmp(line, "OPGRP ", 6)) {
        int id = 0, tp = 0, mg = 0;
        if (sscanf(line + 6, "%d %d %d", &id, &tp, &mg) == 3 && mcam_mgroup_parent(&F, tp) == mg)
            for (int k = 0; k < F.nopgrp; k++) if (F.opgrp[k].id == id) op_stored_group(id, tp, mg);
        return 1;
    }
    if (!strncmp(line, "GRPMPPOST ", 10)) { F.grp_mppost = atoi(line + 10) != 0; return 1; }
    if (!strncmp(line, "GRPOK ", 6)) { if (F.grp_rec) F.grp_rewrite = atoi(line + 6) != 0; return 1; }
    if (!strncmp(line, "GRPSET ", 7)) {
        int a[10]; double v[4];
        if (sscanf(line + 7, "%d %d %lf %lf %lf %lf %d %d %d %d %d %d %d %d", &a[0], &a[1], &v[0], &v[1], &v[2], &v[3], &a[2], &a[3], &a[4], &a[5], &a[6], &a[7], &a[8], &a[9]) == 14) {
            if (!grp_ensure()) return 1;                       /* a new part: the defaults library's group (as gp_ok) */
            F.grp_prog = a[0]; F.grp_fs_mode = a[1]; F.grp_rpm = v[0]; F.grp_feed = v[1]; F.grp_retract = v[2]; F.grp_plunge = v[3];
            for (int k = 0; k < 4; k++) { F.grp_ovr[k] = a[2 + k]; F.grp_tcfg[k] = a[6 + k]; }
            F.grp_dirty = 1;
        }
        return 1;
    }
    if (!strncmp(line, "GRPNAME ", 8) && F.grp_rec) { snprintf(F.grp_name, sizeof F.grp_name, "%s", line + 8); F.grp_name[strcspn(F.grp_name, "\r\n")] = 0; grp_name_sync(); return 1; }
    if (!strncmp(line, "GRPCMT ", 7) && F.grp_rec) {
        size_t k = 0;
        for (const char *p = line + 7; *p && *p != '\n' && *p != '\r' && k + 1 < sizeof F.grp_comment; p++) {
            if (*p == '\\' && p[1]) { p++; F.grp_comment[k++] = *p == 'r' ? '\r' : *p == 'n' ? '\n' : *p; }
            else F.grp_comment[k++] = *p;
        }
        F.grp_comment[k] = 0; return 1;
    }
    return 0;
}

/* ---- dump (both pages) and the stored group */
static void dump_str(const char *s) {                     /* control characters and ANSI bytes >= 0x80 escaped (the dumps stay ASCII) */
    putchar('\''); for (; *s; s++) { unsigned char c = (unsigned char)*s; if (c == '\r') fputs("\\r", stdout); else if (c == '\n') fputs("\\n", stdout); else if (c >= 0x80) printf("\\x%02x", c); else putchar(c); } putchar('\''); }
void gp_dump(void) {
    printf("    grpprops group rec %d id %d mach %d name ", F.grp_rec, F.grp_id, F.grp_mach); dump_str(F.grp_name);
    printf(" comment "); dump_str(F.grp_comment);
    printf(" prog %d fs %d rpm %g feed %g ret %g plg %g ovr %d %d %d %d tcfg %d %d %d %d dirty %d tree ", F.grp_prog, F.grp_fs_mode, F.grp_rpm, F.grp_feed,
           F.grp_retract, F.grp_plunge, F.grp_ovr[0], F.grp_ovr[1], F.grp_ovr[2], F.grp_ovr[3], F.grp_tcfg[0], F.grp_tcfg[1], F.grp_tcfg[2], F.grp_tcfg[3], F.grp_dirty);
    dump_str(mach_grp_name);
    if (F.grp_mppost) printf(" mppost 1");                     /* ours (GP_MPPOST): printed only when on - the earlier dumps stay */
    putchar('\n');
    printf("    grpprops machine id %d '%s' ctrl '%s' post '%s' tools '%s' | '%s' minarc %g %g control id %d ok %d seq %g %g %g ncout %d %d %d %d arcfeed %d\n",
           F.mach_id, F.mach_comment, base_name(F.mach_ctrl), base_name(F.mach_post), base_name(F.toollib[0]), base_name(F.toollib[1]), F.mach_minarc[0], F.mach_minarc[1],
           F.ctl_id, F.ctl_ok, F.ctl_seq[0], F.ctl_seq[1], F.ctl_seq[2], F.ctl_ncout[0], F.ctl_ncout[1], F.ctl_ncout[2], F.ctl_ncout[3], F.ctl_arcfeed);
    if (F.ctl_pgfb) printf("    grpprops control pages by file order (no id match): %x\n", F.ctl_pgfb);   /* resolve_machine's fallback */
    if (!show_stock_setup || st_page > 1) return;
    int pg = st_page;
    printf("    grpprops page %d visited %d %d %d:", pg, gpp.visited[0], gpp.visited[1], gpp.visited[2]);
    for (const StCtl *c = gp_table(pg); c->text; c++) {
        if (c->id == NEG1 || !gp_shown(pg, c->id)) continue;
        if (c->id == GP_MPPOST && !gp_checked(pg, c->id)) continue;   /* ours: listed only when checked (the earlier dumps stay) */
        const char *t = gp_text(pg, c->id);
        int chk = c->role == STR_CHECK || c->role == STR_RADIO;
        if (!t && !chk && gp_enabled(pg, c->id)) continue;
        printf(" %u", c->id);
        if (chk && gp_checked(pg, c->id)) printf("[x]");
        if (t) { putchar('='); dump_str(t); }
        if (!gp_enabled(pg, c->id)) printf("(g)");
    }
    printf("\n");
}
/* doc_read: an MGTPG line (gp_write_project) - the toolpath group made under machine group MID, made again in the project's order */
void mg_tpgroup_replay(int32_t mid) {
    int32_t tid = 0; char msg[600];
    if (!loaded || !mg_is_root(mid) || !mcam_tpgroup_add(&F, mid, &tid, msg, sizeof msg)) return;
    mcam_take_tpgroup_add(&F, &F.mga[F.nmga - 1]);
    mg_journal("MGTPG %d", mid);
    if (mid == F.grp_id) { mg_tp_cur = tid; snprintf(tp_grp_name, sizeof tp_grp_name, "%s", F.mga[F.nmga - 1].tname); }
    grp_name_sync();
}

/* ours: FBM Drill's toolpath group (mcam_fbm_group -> FUN_180113010, formats/fbm_probe_stock_plan.md 1.14) in the group journal, so that a
   project makes it again in the same order as the other groups (ids are the lowest unused): MGTPGF MID WIZ (WIZ: the "Wizard Holes" name,
   record +0x2360). cui_ops.c fbm_group_taken journals it; doc_read replays it with mg_fbm_group_replay */
void mg_fbm_group_journal(int32_t mid, int wiz) {
    char (*n)[32] = realloc(mg_jl, sizeof *mg_jl * (size_t)(nmg_jl + 1)); if (!n) return;
    mg_jl = n; snprintf(mg_jl[nmg_jl++], 32, "MGTPGF %d %d", mid, wiz ? 1 : 0);
}
int32_t mg_fbm_group_replay(int32_t mid, int wiz) {
    int32_t tid = 0; char msg[600];
    if (!loaded || !mg_is_root(mid) || !mcam_tpgroup_add_named(&F, mid, wiz ? "Wizard Holes" : "FBM Drill", &tid, msg, sizeof msg)) return 0;
    mcam_take_tpgroup_add(&F, &F.mga[F.nmga - 1]);
    mg_fbm_group_journal(mid, wiz);
    grp_name_sync();
    return tid;
}
/* Start Hole's group (mcmill FUN_1800936c0 l.98928-98954; formats/ops_2d_misc.md 3.6): the group named NAME (TpGrpList::GroupByName), else a
   new one under the group holding the insert arrow (RetrieveActiveGroup), else under the machine group (list_grp_add_empty; ours:
   mcam_tpgroup_add_under). *MADE = 1 when made now. The new ops go into it (the insert arrow: mg_tp_cur). 0 = none (cui_message said why) */
int32_t mg_named_group(const char *name, int *made) {
    *made = 0;
    if (!loaded) return 0;
    for (int i = 0; i < F.nlgrp && i < F.ngrp_names; i++) if (F.lgrp[i].parent && !strncmp(F.grp_names[i], name, 0x104)) return F.lgrp[i].id;
    int32_t par = mg_active_tp();
    if (par <= 0 && F.nops > 0) par = cui_mg_op_group(F.nops - 1);   /* one machine group: the insert arrow is after the last op, in its group */
    if (par <= 0) par = F.grp_id;
    int32_t tid = 0; char msg[600];
    if (!mcam_tpgroup_add_under(&F, par, name, &tid, msg, sizeof msg)) { cui_message("Toolpath group", "The group \"%s\" is not made: %s", name, msg); return 0; }
    mcam_take_tpgroup_add(&F, &F.mga[F.nmga - 1]);
    mg_journal("MGSH %d", par);
    grp_name_sync(); *made = 1;
    return tid;
}
/* doc_read: an MGSH line - Start Hole's group made under PAR, made again in the project's order */
void mg_starthole_replay(int32_t par) {
    int32_t tid = 0; char msg[600];
    if (!loaded || !mcam_tpgroup_add_under(&F, par, "Drill Start Holes", &tid, msg, sizeof msg)) return;
    mcam_take_tpgroup_add(&F, &F.mga[F.nmga - 1]);
    mg_journal("MGSH %d", par); grp_name_sync();
}
/* the group made by mg_named_group taken back (no op went into it: TpGrpList::DeleteGroupNode, l.99178) */
void mg_named_group_undo(int32_t tid) {
    mcam_group_forget(&F, tid);
    if (nmg_jl > 0 && !strncmp(mg_jl[nmg_jl - 1], "MGSH ", 5)) nmg_jl--;
    grp_name_sync();
}

/* ---- Groups > Delete (formats/machine_group.md 8). OnRclick 0xe02 (decomp/opman_tree_all.c l.22189): DeleteGroup(GetSelectedGroup(0)
   id, 0) @180396ab0 -> COpMgrTree::DeleteGroup(item, 0) @180395fd0 (decomp/opman_handlers_d1.c l.3128):
   1. DeleteBufferedOperations(3) (this[0x7428] set: Mastercam itself) - the deleted ops waiting for Undelete and the cut buffer are made
      permanent first, so Undelete has nothing after a group delete (and the ops deleted just before no longer count as the group's);
   2. fewer than 2 tree items, or a root group (+0x10c == 0) when the part has fewer than 2 root groups of the Toolpaths manager
      (+0x134 == 1): post_warning opmanres 3824 "The Toolpath Manager must contain at least one group.  Group not deleted.";
   3. GetOpIdsFromGroup(the item, .., 0) @180397110: the ops of the first level under the group that holds ops (a machine group: the ops
      of its toolpath groups). With ops: when the group's +0x1ab8 is 0 opmanres 3823 "You cannot delete groups that contain operations.
      ..." and nothing; else (a locked group: the Mill-Turn misc ops' group, machine_group.md 8.3) the Yes/No (text 28049 "Delete group and
      all operations in the group?", caption 3902 "Warning") deletes the group's own ops for good. Then any op in a direct child group -> 3823;
   4. the group and its direct child groups (AllGroupsDirectChildOfGroup) go: TpGrpList::DeleteGroupNode @1808fcb70 (mccore) - for a root
      group DeleteCNCMachine(machine, 1): its machine and control records leave the database (mcam_saveops.c mgdel_machine); a lathe
      root group's six component boundary records too (FUN_180040190, mgdel_lathe; UnDefine* only clear the lathe project's display);
      the tool system's +0x248 = DeleteByMachineGroup deletes the group's part tools (MG3-1: port pending, TODO hook below);
   5. the insert arrow, when its group (OMinsertInfo +0xc, GetInsertItemInfo @180379ca0) is the group or one of its direct children:
      a toolpath group's -> its parent's item (MoveInsertItem: the machine group's top); a root group's -> the last root group before it in
      the tree, the first one after it when it is the first (disassembly @1803965ee..1803966e9), after the last item under it
      (GetItemsUnderHitem: its last toolpath group here); then InitFromPointers / LoadTree / UpdateSystemFromGroup(1, NULL):
      the arrow's machine group is the active one (mg_switch).
   No message on success, no undo: the group delete is not in the delete buffer (Undelete brings back only ops, formats/align_ops.md 1.7).
   The menu item: greyed only when no group item was right-clicked (or it is disabled - UITreeCtrl::TreeItemDisabled, not modelled:
   never), so it is offered on every group row, the active group's or another's (OnRclick l.21183). */
int32_t cm_gid;                         /* the right-clicked group row's id (0: the active machine group for cm_group 2 / the arrow's toolpath group for 1) */
static int mg_index(int32_t id) { for (int i = 0; loaded && F.lgrp && i < F.nlgrp; i++) if (F.lgrp[i].id == id) return i; return -1; }
static int mg_has_ops(int32_t gid) {    /* GetOpIdsFromGroup(.., 0) > 0: an op shown under the group (in it or in a group under it) */
    if (!cui_mg_rows((CuiMgRow[1]){{0}}, 1)) return F.nops > 0;   /* (one machine group: every op is under its one toolpath group) */
    for (int i = 0; i < F.nops; i++) { int32_t t = cui_mg_op_group(i); for (int hop = 0; t > 0 && hop < 32; hop++) { if (t == gid) return 1; int k = mg_index(t); t = k >= 0 ? F.lgrp[k].parent : 0; } }
    return 0;
}
static int32_t mg_last_tp(int32_t mid) {
    int32_t t = 0; for (int j = 0; j < F.nlgrp; j++) if (F.lgrp[j].tpg && F.lgrp[j].parent != 0 && mg_root(F.lgrp[j].id) == mid) t = F.lgrp[j].id;
    return t;
}
int mg_group_delete(int32_t gid, int replay) {
    if (!replay) op_buffers_purge(3);                               /* 1. DeleteBufferedOperations(3) */
    int k = mg_index(gid);
    if (!loaded || !F.grp_rec || k < 0 || !F.lgrp[k].tpg) {         /* (no group record here: the label only - the defaults library's group) */
        if (!replay) cui_message("Toolpath Manager", "The Toolpath Manager must contain at least one group.  Group not deleted.");
        return 0;
    }
    int root = F.lgrp[k].parent == 0, nroot = 0, del_ops = replay;
    for (int i = 0; i < F.nlgrp; i++) if (F.lgrp[i].tpg && F.lgrp[i].parent == 0) nroot++;
    if (!replay) {
        if (root && nroot < 2) { cui_message("Toolpath Manager", "The Toolpath Manager must contain at least one group.  Group not deleted."); return 0; }   /* 3824 */
        /* 3. ops under the group: a locked group (+0x1ab8, McGrpLathe.lock) asks message_box_yes_no_str(opmanres 3902, 28049, 2) - MCMessageBox
           text 28049, caption 3902 "Warning", Yes / No, Yes the default (core @18001f050 swaps its two strings) - Yes deletes the group's own
           ops for good (DeleteOperation each, then DeleteBufferedOperations(3)); else 3823. Then any op in a direct child group: 3823 */
        if (mg_has_ops(gid)) {
            if (!F.lgrp[k].lock) { cui_message("Toolpath Manager", "You cannot delete groups that contain operations.\n\nMove the group's operations to another group and try again."); return 0; }   /* 3823 */
            if (cui_hooks.ask_yes_no && !cui_hooks.ask_yes_no("Warning", "Delete group and all operations in the group?")) return 0;
            del_ops = 1;
        }
        int cops = 0;
        for (int j = 0; !cops && j < F.nlgrp; j++) if (F.lgrp[j].parent == gid) cops = mg_has_ops(F.lgrp[j].id);
        if (cops) { cui_message("Toolpath Manager", "You cannot delete groups that contain operations.\n\nMove the group's operations to another group and try again."); return 0; }   /* 3823 */
    }
    /* 5. the arrow first (the switch reads the part image, which still has the group) */
    int32_t arrow = mg_arrow_top == F.grp_id ? F.grp_id : mg_active_tp() ? mg_active_tp() : mg_first_tp(F.grp_id);
    int ka = mg_index(arrow), in = arrow == gid || (ka >= 0 && F.lgrp[ka].parent == gid);
    if (in && root) {
        int32_t prev = 0, next = 0; int seen = 0;
        for (int i = 0; i < F.nlgrp; i++) if (F.lgrp[i].tpg && F.lgrp[i].parent == 0) {
            if (F.lgrp[i].id == gid) seen = 1; else if (!seen) prev = F.lgrp[i].id; else if (!next) next = F.lgrp[i].id;
        }
        int32_t to = prev ? prev : next, tp = to ? mg_last_tp(to) : 0;
        if (to) { mg_switch(to, tp); if (!tp) { mg_arrow_top = to; mg_tp_cur = 0; } else { mg_tp_cur = tp; mg_arrow_top = 0; } }
    } else if (in) { mg_arrow_top = F.lgrp[k].parent; mg_tp_cur = 0; }
    if (del_ops) {                                                  /* (the Yes above: the ops whose group +0x28c is this one, for good) */
        int *idx = malloc(sizeof(int) * (size_t)(F.nops + 1)), n = 0;
        for (int i = 0; idx && i < F.nops; i++) if (cui_mg_op_group(i) == gid) idx[n++] = i;
        if (n) { ops_delete_list(idx, n); op_buffers_purge(2); }
        free(idx);
    }
    /* 4. the direct children, then the group (DeleteGroup's list: the children, then the group) */
    for (int again = 1; again; ) {
        again = 0;
        for (int j = 0; j < F.nlgrp; j++) if (F.lgrp[j].parent == gid) { mcam_group_forget(&F, F.lgrp[j].id); again = 1; break; }
    }
    mcam_group_forget(&F, gid);
    /* TODO (MG3-1 answered 2026-12-03: port it; branch tool-archive-write): DeleteGroupNode's tool system +0x248 =
       TpPartToolList::DeleteByMachineGroup(id) @1808f05e0 for each node deleted above (the children, then GID): drop the part's tools
       of that machine group from F.tools here - tool_archive_delete_by_mgroup(...) once that branch is merged (machine_group.md 8.1) */
    mg_journal("MGDEL %d", gid);
    mg_rows_kept = 1;
    if (mg_tp_cur && mg_index(mg_tp_cur) < 0) mg_tp_cur = 0;
    grp_name_sync();
    if (!replay) { doc_dirty = 1; cam_msg[0] = 0; if (cui_hooks.ops_changed) cui_hooks.ops_changed(); }
    return 1;
}
/* ---- a group dragged in the Toolpaths manager (cui_opdrag.c). The group list's order is the tree's (SortGroupListToMatchTree, decomp/opman_tree_all.c
   l.33564) and the file's (WriteFileGroups): F.lgrp / grp_names / lgrp_mach here, written by the save when F.grp_order is set */
static int mg_list_ok(void) { return loaded && F.lgrp && F.lgrp_mach && F.grp_names && F.ngrp_names == F.nlgrp; }
static void mg_list_move(int from, int to) {
    struct McGrpLathe g = F.lgrp[from]; int32_t m = F.lgrp_mach[from]; char nm[sizeof F.grp_names[0]]; memcpy(nm, F.grp_names[from], sizeof nm);
    int d = from < to ? 1 : -1;
    for (int i = from; i != to; i += d) { F.lgrp[i] = F.lgrp[i + d]; F.lgrp_mach[i] = F.lgrp_mach[i + d]; memcpy(F.grp_names[i], F.grp_names[i + d], sizeof nm); }
    F.lgrp[to] = g; F.lgrp_mach[to] = m; memcpy(F.grp_names[to], nm, sizeof nm);
    F.grp_order = 1;
}
/* COpMgrDrop::MoveGroup @180349610 (l.8261): the group out of the list, then in at the target's place (Move before) or after it (Move after, and a
   toolpath group dropped on its machine group: after its record = the group's first toolpath group; 180349c10-180349c28). The parent: the
   target's (l.8599-8606; a machine group's row: the machine group, param 5), so the group can change its machine group (its ops: cui_opxmach.c);
   nested groups are refused in cui_opdrag.c */
int mg_group_move(int32_t src, int32_t tgt, int before, int replay) {
    int a = mg_index(src), b = mg_index(tgt);
    if (!mg_list_ok() || a < 0 || b < 0 || a == b) { if (!replay) cui_message("Toolpath Manager", "The group is not moved: the part's group list is not read here."); return 0; }
    int32_t par = F.lgrp[a].parent > 0 ? mg_root(tgt) : 0, op = F.lgrp[a].parent;
    if (par > 0 && par != op) {
        F.lgrp[a].parent = par;
        for (int i = 0; i < F.nmga; i++) if (F.mga[i].ng == 1 && F.mga[i].tid == src) F.mga[i].mid = par;
    }
    if (a < b) b--;                                                 /* the target's index without the source */
    mg_list_move(a, before ? b : b + 1);
    mg_journal3("MGMOVE", src, tgt, before); grp_name_sync();
    return 1;
}
/* COpMgrDrop::CopyGroup @1803457b0 (l.5691) without its ops: a new group with SRC's settings and parent at the end of the list; Copy before puts it
   in front of the target (l.5928-5948), Copy after leaves it at the end. Returns its id */
int32_t mg_group_copy(int32_t src, int32_t tgt, int before, int replay) {
    int32_t tid = 0; char msg[600] = "";
    if (!mg_list_ok() || mg_index(src) < 0 || mg_index(tgt) < 0 || !mcam_tpgroup_copy(&F, src, tgt, &tid, msg, sizeof msg)) {
        if (!replay) cui_message("Toolpath Manager", "The group is not copied: %s", msg[0] ? msg : "the part's group list is not read here"); return 0; }
    if (!mg_tp_cur && !mg_arrow_top) mg_tp_cur = mg_active_tp() ? mg_active_tp() : mg_first_tp(F.grp_id);   /* the insert arrow stays where it is (list_grp_add_empty moves none) */
    mcam_take_tpgroup_add(&F, &F.mga[F.nmga - 1]);
    if (before) mg_list_move(F.nlgrp - 1, mg_index(tgt));
    mg_journal3("MGCOPY", src, tgt, before); grp_name_sync();
    return tid;
}
int32_t mg_arrow_group(void) { return mg_arrow_top == F.grp_id ? F.grp_id : mg_active_tp() ? mg_active_tp() : mg_first_tp(F.grp_id); }   /* the insert arrow's group */
int mg_drag_replay(const char *line) {
    int s, t, b;
    if (sscanf(line, "MGMOVE %d %d %d", &s, &t, &b) == 3) { mg_group_move(s, t, b, 1); return 1; }
    if (sscanf(line, "MGCOPY %d %d %d", &s, &t, &b) == 3) { mg_group_copy(s, t, b, 1); return 1; }
    return 0;
}
/* the menu item (cui_ops.c CM_GRP_DELETE): the right-clicked group row */
static int32_t mg_cm_gid(void) { return cm_group == 2 ? (cm_mgid ? cm_mgid : F.grp_id) : cm_gid ? cm_gid : (mg_active_tp() ? mg_active_tp() : mg_first_tp(F.grp_id)); }
void mg_group_delete_cm(void) { mg_group_delete(mg_cm_gid(), 0); }
/* the Delete key on a group row (COpMgrTree::OnDeleteKey step 7, formats/align_ops.md 1.2): GetOpIdsFromGroup(group) empty ->
   DeleteGroup(id, 0) (the menu's path above, with its refusals); a group with ops: not deleted (only its selected ops go) */
int mg_delete_key_group(void) {
    if (!cm_group) return 0;
    int32_t gid = mg_cm_gid();
    if (mg_has_ops(gid)) return 0;
    return mg_group_delete(gid, 0) ? 1 : -1;
}
