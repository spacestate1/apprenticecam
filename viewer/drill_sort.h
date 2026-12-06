/* Drill point sorting: Mastercam 2017 mcmill's 2D sort and Point to Point (formats/drill_sort.md).
   Decoded from decomp/mcmill_all.c: the dispatcher FUN_180076d20 (l.79917, method -> axis codes), the insertion sort
   FUN_180077970 + FUN_18006db40 (binary insertion) + FUN_18006bc30 (the comparator), the zigzag pass FUN_180077ba0 and
   Point to Point FUN_180077480. Rotary (18..29) and Cross (30..45) sorts are NOT PORTED (FUN_18006bf80 / FUN_18006bde0 /
   FUN_180078490 / FUN_180077fd0 / FUN_180072d60 not decoded): drill_sort_2d refuses them. */
#ifndef DRILL_SORT_H
#define DRILL_SORT_H

typedef struct { double x, y, z; int id; } DsPt;   /* a point in the op's plane coordinates (FUN_180072200: op coords);
                                                      id = the caller's payload (its index) */
enum { DSORT_OFF = 0, DSORT_P2P = 17, DSORT_MAX2D = 17, DSORT_MAX = 45 };

/* the method's name: mcmillres string 2226 + method (2227 "X+  Y+" .. 2243 "Point to Point"); 0 = "Off" (2276).
   NULL for the rotary / cross methods (18..45: their strings 2244.. are not in this table) and out-of-range values */
const char *drill_sort_name(int method);
/* the 2D sort page's 17 buttons (dialog 258 / 2798, ids 1515..1531): button i (0-based, id 1515 + i) -> method
   (CPtSort FUN_1801f3f70) and back (FUN_1801f4040; -1 = no button) */
int drill_sort_button_method(int i);
int drill_sort_method_button(int method);
/* sorts P[0..n-1] in place by a 2D method 1..16 (tol = tol_exref). Returns 0, -1 for a method it does not take */
int drill_sort_2d(DsPt *p, int n, int method, double tol);
/* Point to Point (method 17): greedy nearest point from START (FUN_180077480; START = the picked "Select sorting start
   point", in the same coordinates) */
void drill_sort_p2p(DsPt *p, int n, const double start[3]);

#endif
