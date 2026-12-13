/* start_hole - Mastercam's Start Hole arc walk: mccore bnci_create_zfeed_arcs @1801303f0 (formats/ops_2d_misc.md 3.5), on the
   binary NCI (0x370-byte records as bnci_read_section gives them: the records between the section start -2 and end -3, without
   1018 / 1019). Pure C: the views come through ShViews. tools/tests/start_hole_oracle.sh runs mccore's own function on the same
   records (tools/peloader --zfeed). */
#pragma once
#include <stdint.h>
typedef struct {
    const uint8_t *nci; int n;   /* the op's NCI records; NULL = no NCI (skipped, as bnci_read_section's NULL buffer) */
    int fail;                    /* bnci_read_section answered "not ok": the walk stops there, the arcs made so far are kept (l.210-223) */
    int missing;                 /* OpByID gave no op: skipped */
    int opcode, dirty;           /* op +4, op +0x94 (a dirty op is skipped) */
    double clr; int clr_inc, clr_on;   /* op +0x108 / +0x110 / +0x111: the clearance */
    double ret; int ret_inc;     /* op +0x128 / +0x130: the retract */
    double dia;                  /* op +0x2e8: the tool diameter (a 20004 line comes first) */
    double m[9], org[3];         /* op +0x578 (the tool plane's matrix) / +0x5c0 (its origin, world) */
} ShOp;
typedef struct {
    int (*find_view)(void *u, const double m[9]);                       /* mastercam find_view_m: the view number of a matrix */
    void (*w2v)(void *u, const double w[3], int view, double v[3]);    /* world_to_view */
    void (*v2w)(void *u, const double v[3], int view, double w[3]);    /* view_to_world */
    void *u;
} ShViews;
typedef struct { double c[3], r; int view; float zclr, zret; } ShArc;   /* store_ent's a_3d: centre (view coordinates), radius, view; ent +0x40 / +0x44 */
/* bnci_create_zfeed_arcs(ids, n, colour 4, MODE, EXTRA_R, EXTRA_DEP): the arcs in the order Mastercam stores them (malloc'd *OUT),
   the count (= its return value). MODE: 0 keep the lower of one place, 1 the higher, 2 both ends (Start Hole: 2). TOL = the system tol. */
int sh_zfeed_arcs(const ShOp *ops, int nops, int mode, double extra_r, double extra_dep, double tol, const ShViews *v, ShArc **out);
/* the records of one section in the file layout ([u16 size][record]..., from its -2 record) as bnci_read_section(.., p9 = 1) loads them:
   0x370 each, zero-filled; the -2 record and everything from the -3 on left out, 1018 / 1019 too. malloc'd, *N the count */
uint8_t *sh_section_records(const uint8_t *sec, size_t len, int *n);
