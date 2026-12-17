/* Drill point sorting: Mastercam 2017 mcmill's 2D sort and Point to Point (formats/drill_sort.md).
   Decoded from decomp/mcmill_all.c: the dispatcher FUN_180076d20 (l.79917, method -> axis codes), the insertion sort
   FUN_180077970 + FUN_18006db40 (binary insertion) + FUN_18006bc30 (the comparator), the zigzag pass FUN_180077ba0,
   Point to Point FUN_180077480, the Rotary sorts 18..29 (comparator FUN_18006bf80, drill_pt_angle_rot @18006d100, zigzag
   FUN_180078490) and the Cross sorts 30..45 (start pick FUN_180072d60, comparator FUN_18006bde0, drill_pt_angle_cross
   @18006d020, zigzag FUN_180077fd0). Oracle: tools/peloader --dsort runs the DLL's dispatcher (tools/tests/drillsort_oracle.py). */
#ifndef DRILL_SORT_H
#define DRILL_SORT_H

typedef struct { double x, y, z; int id; double w[3]; /* the TP's own (world) position: the 2D zigzag's distances */ } DsPt;   /* a point in the op's plane coordinates (FUN_180072200: op coords);
                                                      id = the caller's payload (its index) */
enum { DSORT_OFF = 0, DSORT_P2P = 17, DSORT_MAX2D = 17, DSORT_ROT = 18, DSORT_CROSS = 30, DSORT_MAX = 45 };
/* the sort's values: drill_options DAT_1804f1810 (+0 method, +8 rotary angle in radians, +0x10 the cross sort's axis 0 X / 1 Y / 2 Z,
   +0x18 the cross sort's start point) and the picked Point to Point start; CENTER = the rotary zigzag's centre (FUN_180078490: the op's
   Cplane origin in the Cplane's view when op +0x620 is set, else 0) */
typedef struct { int method; double angle; int axis; double start[3]; double center[2]; } DsOpt;

/* the method's name: mcmillres string 2226 + method (2227 "X+  Y+" .. 2243 "Point to Point"); 0 = "Off" (2276).
   2244 .. 2255 the rotary and 2256 .. 2271 the cross methods; NULL for out-of-range values */
const char *drill_sort_name(int method);
/* the 2D sort page's 17 buttons (dialog 258 / 2798, ids 1515..1531): button i (0-based, id 1515 + i) -> method
   (CPtSort FUN_1801f3f70) and back (FUN_1801f4040; -1 = no button) */
int drill_sort_button_method(int i);
int drill_sort_method_button(int method);
/* the Rotary page's 12 buttons (dialog 348, ids 1594..1605; CPtSortRot FUN_1801f5e60 / FUN_1801f5f00) and the Cross page's 16
   (dialog 393, ids 1607..1622; CPtSortCr FUN_1801f4f90 / FUN_1801f5060): id -> method, 0 = not a method button */
int drill_sort_rot_method(int id);
int drill_sort_cross_method(int id);
/* 1 = the method asks for a start point (2283 "Select sorting start point"): 17, 30..45 */
int drill_sort_needs_start(int method);
/* the coordinates the points (and the start) must be given in: 0 the op's (wpt_to_op: 2D and rotary, FUN_180072200), 1 the TP
   record's own = world (cross, FUN_18006bde0 reads +0x98), 2 the op's view without its origin (17, world_to_view(op +0x572)) */
int drill_sort_frame(int method);
/* FUN_180070950: a drill point within tol_exref (3D) of Q (a cross sort's start must be one; else warning 2273 "Invalid Drill
   Point" and the pick again, FUN_180072d60). Its index or -1 */
int drill_sort_point_at(const DsPt *p, int n, const double q[3], double tol);
/* Filter out duplicates (drill_options +5): FUN_180072f90 - 1 when one of LIST's points lies within tol_exref of Q in the op plane's X / Y
   (frame 0): Q is then not added (the drill op; opcodes 0x1c / 0x71 test in 3D: not used here) */
int drill_dup_point(const DsPt *list, int n, const DsPt *q, double tol);
/* Depth filtering (drill_options +0x30: 1 "Use entity at lowest Z depth", 2 "highest"): FUN_18006d7e0 - each point with the first later one
   within tol_exref in the op's view X / Y (P in frame 2); the one of the two that is not the lowest / highest by the world Z (WZ) is deleted,
   equal ones: the earlier. Only a later point of TP kind 1 counts (KIND[i]; 27 = picked on a solid). DEL[i] = 1 to delete; returns the count */
int drill_depth_filter(const DsPt *p, const double *wz, const int *kind, int n, int mode, double tol, char *del);
/* the dispatcher FUN_180076d20: sorts P[0..n-1] in place. Returns 0, -1 for a method outside 1..45 (nothing done) */
int drill_sort_run(DsPt *p, int n, const DsOpt *o, double tol);
/* sorts P[0..n-1] in place by a 2D method 1..16 (tol = tol_exref). Returns 0, -1 for a method it does not take */
int drill_sort_2d(DsPt *p, int n, int method, double tol);
/* Point to Point (method 17): greedy nearest point from START (FUN_180077480; START = the picked "Select sorting start
   point", in the same coordinates) */
void drill_sort_p2p(DsPt *p, int n, const double start[3]);

#endif
