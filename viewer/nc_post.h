/* nc_post - the LinuxCNC post: a whole part (Mastercam's stored toolpaths + operations made here) to G-code in the
 * format of the user's proven LinuxCNC (4020 router) programs. See nc_post.c and ../formats/post.md. */
#ifndef NC_POST_H
#define NC_POST_H
#include <stdio.h>
#include "cam2d.h"
typedef struct {
    const char *style;        /* "r180" (2024+ programs: R arcs, pieces <= 180 deg) or "ij-quad" (I/J, quadrant pieces) */
    const char *progname;     /* program name in the header (default: the part file name) */
    const char *only;         /* NULL = all ops; else only[i] != 0 posts F.ops[i] */
    char *warn;               /* a warning about the program written, "" none (WARNN bytes); NULL: it goes to stderr */
    size_t warnn;
    const char *mat_from;     /* NULL; else (POST-MG3, one machine group of several posted): when the ops posted carry no material (all made
                                 here), the material line comes from these ops' stored sections, as the one program of all groups did */
} NcPostOpts;
/* 1 = written; 0 + err otherwise. Ops in F.ops order; camops[j]->op_index says which ones were made / edited here. */
/* cutter compensation in control (G41 / G42 D / G40, batch 5): only with the environment switch MCAM_CUTTER_COMP=1 (ours, like
   MCAM_H_OFFSET; formats/post.md "Cutter compensation in control"); off = the dialog offers Computer / Off and the post refuses
   any op carrying compensation codes */
int nc_cutter_comp_on(void);
/* batch 8: MCAM_DRILL_CYCLES=1 (ours, formats/post.md "Drill cycles") posts Tap (G84 / G74) and Bore #1 (G85 / G89 P) (a Drill/Counterbore dwell, G82 P, is posted without it: POST-G82);
   off = today's output (G81 / G83 / G73; other cycles refused) */
int nc_drill_cycles_on(void);
/* batch 11: MCAM_COOLANT=1 (ours, formats/post.md "Coolant") posts each operation's coolant (the Coolant page: Flood M8 / Mist M7 / off
   M9, before / with / after as the stock Generic Fanuc 3X Mill.pst places them); off = today's output (no coolant words) */
int nc_coolant_on(void);
int nc_force_tc_on(void);           /* batch 12: MCAM_FORCE_TOOL_CHANGE=1 (formats/post.md "Force tool change") */
/* the drill page's post text (page 0x27, entry cycle x 12 + k): the label, *on = 0 when the post disables the control */
const char *nc_drill_text(int cyc, int k, int *on);
/* 1 when op OP (F.ops index I) made here can go through this 3-axis post: its tool plane is its WCS, its work offset known; else 0 + ERR */
int nc_op_postable(const CamOp *op, char *err, size_t errn, int i);
int nc_post_part(FILE *out, McamFile *f, CamOp **camops, int ncamops, const NcPostOpts *o, char *err, size_t errn);
/* Backplot motion list (formats/backplot.md): the post's own motions, in program order */
enum { NCM_RAPID = 0, NCM_LINE = 1, NCM_CW = 2, NCM_CCW = 3, NCM_DRILL = 4, NCM_TOOL = 5 };
typedef struct {
    int kind, op_index, tool, rpm, plane, cyc;
    double a[3], b[3], c[3];          /* start, end, arc centre */
    double feed, rplane, peck;        /* feed < 0: rapid */
    double init;                      /* NCM_DRILL: the initial height (EV init: NCI 81 +0x98 / 100 +0x68; ops made here the cycle's): Verify's
                                         drill expansion starts and ends there (mcverify FUN_18000e1b0, mw_engine.md 10.as) */
    double r, a0, sweep, len;         /* arcs: radius, start angle, signed sweep in the plane; length */
    int has_ax; double ax[3];         /* a stored g 11 move: its tool-axis point (world; formats/mx_display.md 3) */
    int frame;                        /* nc_motions_fr: the motion's tool plane, an index into its frames (0 = world) */
    int spec;                         /* nc_motions_fr: NCS_* of a stored op's records */
    double lead;                      /* nc_motions_fr / _bp: above 0 = a threading pass (NCI 200 / 201, lathe_thdsim.h) and its lead */
    double peck2, cb_retract;         /* NCM_DRILL: the subsequent peck (NCI 81 +0x50 = op ent +0x1238) and the chip-break retract
                                         (81 +0x60 = ent +0x1248); ops made here: CamParams.drill_peck2 / drill_cb_retract */
    double peck_clr, dwell;           /* NCM_DRILL: a stored 81's peck clearance (+0x58 = ent +0x1240; ops made here: 0, not in CamParams) and dwell (+0x38;
                                         made here: CamParams.drill_dwell). A stored NCI 100 point carries its 81's cycle / pecks / dwell */
    int part, pa[4]; double pd;       /* nc_motions_fr: a part handling record (NCI 922 Spindle Clamping .. 926 Turret Park: PART = its code, kind NCM_TOOL,
                                         no motion of the tool): +0x18 i16 spindle, +0x1a i16, +0x1b u8, +0x28 u8; +0x38 the distance (formats/lathe_part_handling.md 6.2) */
} NcMotion;
/* a tool plane: world = m^T p + o (rows of m = the plane's X / Y / Z axes in the world) */
/* user decision POST-MG4 (ours, approved): the file name suffix of one machine group's LinuxCNC program when a part's groups are posted
   one by one: " - <NAME>" (the part file "<part> - <NAME>.nc"); a path separator / control character / ':*?"<>|' in NAME becomes '_';
   an empty NAME: " - Machine Group <GN>" (GN = the group's place among those posted) */
void nc_post_group_suffix(const char *name, int gn, char *out, size_t n);
typedef struct { double m[9], o[3]; } NcFrame;
enum { NCS_LATHE = 1, NCS_BAD_VIEW = 2, NCS_ROTARY = 4 };   /* a lathe op's 1013; a view that is NOT DECODED (McamNciView.bad); a rotary axis
                                                               (the tool change's +0x80, formats/mx_display.md 10) */
int nc_motions(const McamFile *f, CamOp **camops, int ncamops, const char *only, NcMotion **out);   /* ONLY: NULL or per F.ops */   /* count; *out malloc'd */
/* as nc_motions for Verify: each motion in its op's tool plane (stored ops: the NCI's 1013 / 1014 view, formats/mx_display.md 7;
   ops made here: their Tplane), *FR (malloc'd) = the planes by NcMotion.frame, (*FR)[0] = the world. A motion in another plane than the one
   before starts at its own end (formats/mx_display.md 7.1: no line between planes). */
int nc_motions_fr(const McamFile *f, CamOp **camops, int ncamops, const char *only, NcMotion **out, NcFrame **fr, int *nfr);
/* the same for Backplot (formats/backplot.md 16): a motion in another plane starts where the one before ended, as backplot.dll FUN_66da0f60 */
int nc_motions_bp(const McamFile *f, CamOp **camops, int ncamops, const char *only, NcMotion **out, NcFrame **fr, int *nfr);
void nc_frame_world(const NcFrame *f, const double p[3], double w[3]);   /* w = m^T p + o */
void nc_motion_point(const NcMotion *m, double t, double *p);
/* Stock Setup "NCI extents" (mastercam.dll FUN_1801ef250 -> mccore get_bnci_extents -> FUN_1800fda60): the box of the
   active (first) machine group's toolpaths. top_inc[j] = camops[j]'s top of stock is incremental (record +0x2f0); tol =
   config 1000, chord = curve_chord_dev (config 1006). Returns FUN_1800fda60's count (0 = nothing: no tool change seen);
   *undecoded = 1 when a record needed a rule that is NOT DECODED (it was left out). */
int nc_extents(const McamFile *f, CamOp **camops, int ncamops, const int *top_inc, double tol, double chord, double box[6], int *undecoded);
#endif
