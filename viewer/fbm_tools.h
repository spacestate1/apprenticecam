/* fbm_tools.h - FBM Drill's tool choice (mcmill.dll CFBM_Tools, decomp/mcmill_all.c; formats/fbm_probe_stock_plan.md 1.6 / 1.8).
   Checked against mcmill.dll by tools/tests/fbm_tools_oracle.sh. Tool types are Mastercam's (viewer/toollib.c: 3 Drill, 4 / 5 Tap, 6 Reamer, ...). */
#ifndef FBM_TOOLS_H
#define FBM_TOOLS_H
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
typedef struct {            /* the FBM tool record, 0x6e8 bytes */
    int64_t id;             /* +0x00 */
    int src;                /* +0x08: 1 in the part, 2 tool library, 4 nominal table */
    int type;               /* +0x10 */
    double rad;             /* +0x28 corner radius */
    double pilot;           /* +0x2a0 pilot diameter */
    int left;               /* +0x2d8 */
    int pref;               /* +0x481 preferred */
    double d, thr, tip, ang2, flute;   /* +0x6b0 / +0x6b8 / +0x6c0 / +0x6c8 / +0x6d0 */
    int metric;             /* +0x6d8 */
    int ref;                /* ours: the caller's tool index */
} FbmTool;
typedef struct {            /* one nominal size, 0x50 bytes (FbmToolTable.csv) */
    int type;               /* +0x18 */
    double d, minor, thr;   /* +0x20 / +0x28 / +0x30 (a tap's threads: per inch, or the pitch in a metric system) */
    int left, native;       /* +0x39 left hand, +0x3a the size's own units are metric */
    double minlen, inc;     /* +0x40 / +0x48 the length minimum and increment */
} FbmNominal;
typedef struct {            /* op +0x1bd8 ..: the Tools page (and what of the other pages the choice reads) */
    double dia_tol;         /* +0x1bd8 */
    int use_part, use_lib, create, standard, flute, len_mode;   /* +0x1be0 / e4 / e8 / ec / f0 / f4 */
    double len_pct;         /* +0x1bf8 */
    int tip_mode;           /* +0x1c00 */
    double tip_tol;         /* +0x1c08 */
    int both_units;         /* +0x1e30 */
    struct { int on, brk, mode; double dist, pct; } thru, blind;   /* +0x1c38.. / +0x1c88.. */
    int avoid, avoid_mode; double avoid_d, avoid_pct;              /* +0x1c58 .. +0x1c68 */
    double spot_pct, spot_max;                                     /* +0x13d0 / +0x13d8 */
    int deep;               /* +0x13a8 */
} FbmToolOpts;
struct FbmArc;
typedef struct FbmToolsCtx {
    FbmTool *t; int n, cap;
    FbmNominal *nom; int nnom;
    FbmToolOpts o;
    int metric; double tol;
    char err[160];          /* what this port does not decode (a refusal) */
    int spot_one;           /* op +0x13e4 "use this tool for all spot drill operations" */
    /* CreateTool FUN_180101730 -> the index of a new tool in t[] or -1; FUN_180111030 (a library tool into the part) -> its index or -1;
       ToolDiaInterferes FUN_1801119c0 -> 1 when the tool does not fit the hole
       (the rod of mcgeomsld sdetect_clash_test_spot_drill_clearance @18006bbe0: from the hole's top + len1 along its axis, against the solid) */
    int (*create)(struct FbmToolsCtx *, int type, double d, double thr, double flute, double tip, int left);
    int (*topart)(struct FbmToolsCtx *, int idx, double len);
    int (*interferes)(struct FbmToolsCtx *, const struct FbmArc *arc, double d);
    /* the pre-drill diameters FUN_1800fda70: their count (-1 refused) and the largest; NULL = none */
    int (*predrill)(struct FbmToolsCtx *, const struct FbmArc *arc, double *largest);
    int predrill_on;        /* op +0x1a88 */
    void (*msg)(struct FbmToolsCtx *, const char *);
    void *user;
} FbmToolsCtx;
typedef struct FbmArc {     /* the arc's fields the tool choice reads or sets */
    int64_t tool;           /* +0xc8 the tool id (0 none) */
    int id;                 /* +0xc0 */
    int kind, type;         /* +0xd0 cycle kind, +0xe0 hole type */
    double d, thr, tip;     /* +0xe8 / +0xf0 / +0xf8 */
    double x, y, top, bot;  /* view X / Y (+0x108 / +0x110), +0x118 the top, +0x148 the bottom */
    double ext_top;         /* +0x1c8 */
    double len2;            /* +0x1f0 the cone length at the bottom */
    int blind;              /* +0x30 */
    int flags;              /* +0xd4 the conflicts: 1 no tool, 2 flute too short, 8 needs a pre-drill, 0x10 chamfer, 0x20 spot drill */
    double depth;           /* +0x100 */
    double len1;            /* +0x80 the cone length at the top (the hole's) */
} FbmArc;
typedef struct { int type; double target, min, max, rad, len, thr; int left; double tip, tip_tol, ang, ang_tol; int mask, only; } FbmSearch;   /* CFBM_ToolMatchParameters */

int fbm_nominal_load(FbmToolsCtx *c, const char *path);              /* FUN_1800f68d0: the count, -1 no file */
void fbm_tools_add(FbmToolsCtx *c, const FbmTool *t);
void fbm_tools_free(FbmToolsCtx *c);
int fbm_tool_find(const FbmToolsCtx *c, int64_t id);                  /* FUN_180108fa0 */
int fbm_tool_closest(FbmToolsCtx *c, FbmSearch *s);                   /* FUN_180105e20: the index or -1 */
double fbm_std_below(const FbmToolsCtx *c, int type, double d, double thr, int *which);   /* FUN_180108570 */
double fbm_std_above(const FbmToolsCtx *c, int type, double d, double thr, int *which);   /* FUN_180107fa0 */
double fbm_tip_len(const FbmToolsCtx *c, double d, double angle);     /* FUN_1800fea30 */
double fbm_need_len(const FbmToolsCtx *c, const FbmArc *a, const FbmArc *all, int n);   /* FUN_1800fd180 (one view; all = NULL: the arc alone) */
void fbm_conflict(FbmToolsCtx *c, FbmArc *a, const FbmArc *under);      /* FUN_18010efe0: the arc's conflict flags (under = the arc a pre-drilled hole would need below, or NULL) */
int fbm_assign_tool(FbmToolsCtx *c, FbmArc *a, int tool_type, double min_dia, const FbmArc *all, int n);   /* FUN_1800fbd30 */
void fbm_spot_depth(const FbmToolsCtx *c, const FbmArc *a, double angle, double *depth, double *dia);      /* FUN_1800fe690 */
double fbm_need_dia(FbmToolsCtx *c, const FbmArc *a, double d, int p4, int p6);      /* FUN_1801054d0 (its 5th argument 1) */
int fbm_tool_below(const FbmToolsCtx *c, int type, int mask, double d);               /* FUN_180108800 -> FUN_180108290: the next smaller tool of the type, or -1 */
int fbm_src_mask(const FbmToolsCtx *c);                                                /* FUN_18010a390 */
#ifdef __cplusplus
}
#endif
#endif
