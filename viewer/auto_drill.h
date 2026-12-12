/* auto_drill - Mastercam's Auto Drill kernel (mcmill.dll CAutoDrl1, decomp/mcmill_all.c FUN_18000d2a0 l.10924; formats/ops_2d_misc.md 3):
   the arcs picked -> the spot drill, pre-drill, finish and chamfer operations. Pure: the part's tools, the library and the two
   questions come through AdrCtx. tools/tests/auto_drill_oracle.sh compares the lists with the DLL's own functions. */
#pragma once
/* the options block DAT_1804fd080 (offsets in the comments), kept in the AutoDril .prm there */
typedef struct {
    int finish;                  /* fd080: 0 Drill, 1 / 2 Tap RH coarse / fine, 3 / 4 Tap LH, 5 Reamer, 6 Bore, 7 End Mill, 8 Spot Drill */
    int nowarn;                  /* fd083 Suppress 'Accept closest matching tool' prompts */
    int spot;                    /* fd084 */
    double spot_max, spot_dia;   /* fd088 (negative), fd090 */
    int chamfer; double chamfer_size;   /* fd098 0 none / 1 with the spot / 2 its own op; fd0a0 */
    int pre; double pre_min, pre_inc, pre_stock; int pre_stock_on;   /* fd1b2, fd1b8, fd1c0, fd1c8, fd1e0 */
    int pre_tip; double pre_bt;  /* fd1d0 / fd1d8 */
    double dia_tol;              /* fd2e8 */
    int fin_tip; double fin_bt;  /* fd2f0 / fd2f8 */
    int make_arcs; double arc_dia;   /* fd306 / fd308 */
    int keep_top;                /* the temporary op's +0x11ec ("From top arc" 2191): which of two concentric arcs stays */
} AdrOpt;
typedef struct { double x, y, z, r; int view, src, del; } AdrPt;   /* the 0x350 record: +0x30 / +0x38 / +0x40, +0x48, +0x60, SRC = the caller's hole, +0x78 */
typedef struct { int type; double dia, pitch, tip, pilot, root; int ref; } AdrTool;   /* tp_tool +4, +8, +0x18, +0x20, +0x288, +0x408 */
typedef struct {
    AdrOpt o; int metric; double tol;   /* tol = the system tolerance */
    AdrTool *part, *lib; int npart, nlib;   /* LIB sorted by adr_lib_sort */
    int (*add)(void *u, int libref);    /* put the library tool into the part: its new part tool (AdrTool.ref), -1 = not */
    int (*ask)(void *u, const char *msg);   /* Yes / No, the caption "Tool library search failed" */
    void (*warn)(void *u, const char *cap, const char *msg);
    double (*tip)(double dia, double ang);  /* mccore tool_tip_length */
    const char *libname; void *u;
} AdrCtx;
enum { ADR_SPOT, ADR_PRE, ADR_FIN, ADR_CHAMFER };
typedef struct { int role, tool; double depth; int depth_set; int tip_comp; double bt; int *pt; double *dep; int n; } AdrOp;   /* TOOL = the part tool's ref; DEPTH (spot / chamfer
                        only; DEPTH_SET 0: the op keeps its own) = -tip from each arc's Z; PT = the points (AdrPt.src), DEP = each one's own depth from its Z */
void adr_defaults(AdrOpt *o, int metric);
int adr_tap_dia(AdrCtx *c, double dia, double *drill, double *thread);   /* FUN_180010860 */
void adr_lib_sort(AdrTool *t, int n);                                    /* FUN_18000c6f0 */
int adr_find(AdrCtx *c, int mode, int type, double dia, double thread, int add, AdrTool *out);   /* FUN_180017830 */
int adr_pick(AdrCtx *c, int type, double dia, double thread, int ask, AdrTool *out);             /* FUN_1800104b0 */
void adr_sort(AdrPt *p, int n);                                          /* FUN_1800159a0 */
int adr_concentric(const AdrCtx *c, AdrPt *p, int n, int view, int pre);   /* FUN_1800142f0 (arc views off): the count left; PRE the pre-drill list */
int adr_predrill(AdrCtx *c, AdrPt *p, int n, AdrPt **out);               /* FUN_180012ae0: the pre-drill points (malloc'd); P's radii may move (taps) */
int adr_run(AdrCtx *c, AdrPt *p, int n, int view, AdrOp **out);          /* FUN_18000d2a0: the operations in order (adr_free), 0 = no points left */
void adr_free(AdrOp *o, int n);
