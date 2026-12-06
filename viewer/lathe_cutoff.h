/* lathe_cutoff.h - the NCI-writing half of Mastercam 2017's Lathe Cutoff (mclathe.dll CLCutoffTp, CutoffTp.cpp), as written: wr_cutoff_ctour
 * 0x180024450, wr_cutoff_move 0x1800249b0, output_peck_moves 0x180022fb0, output_one_peck_move 0x180022e10, find_n_peck_cuts 0x1800210b0,
 * compute_clearance_cut 0x180020700, cutoff_comp_tool_width 0x180020a40, cutoff_comp_tool_rad 0x180020960, Up 0x180020490 (formats/lathe.md 15.11).
 * The CLNciFmt / mccore NCI writers they call are the caller's (LcoNci): lathe_finish.c gives the move writer of the lathe engines (lathe_nci.h),
 * tools/tests/lathe_cutoff_unit.c a recorder that prints every call - the same calls tools/peloader/mclathe_cut.c records from mclathe.dll itself
 * (tools/tests/lathe_cutoff_dll_oracle.sh). Frame: the op's view (p_2d x = lathe Z, y = lathe X). */
#ifndef LATHE_CUTOFF_H
#define LATHE_CUTOFF_H
#include <stdint.h>
#include "lathe_toolcomp.h"

typedef struct { double x, y; } LcoP;
typedef struct { double x, y; int16_t ids[20]; } LcoCan;   /* canned_pt_rec (0x40 bytes): p_2d at +0, the 1025 text ids at +0x12 */

/* the writers CLCutoffTp calls; ok = Mastercam's char *ok (0 = failed) */
typedef struct LcoNci {
    void *ctx;
    void (*lin)(void *ctx, int g, LcoP p, double feed, int p6, int p7, int16_t *flags, char *ok);   /* CLNciFmt::wr_lin_move 0x1800c27c0 */
    void (*arc)(void *ctx, LcoP p, LcoP c, double feed, int dir, int16_t *flags, char *ok);       /* CLNciFmt::wr_arc_move 0x1800c1910 (dir = rec +0x20) */
    void (*l1025)(void *ctx, const int16_t *ids, char *ok);                                       /* bnci_wr_l1025(op, 1, ids, ok) (mccore) */
    void (*l4)(void *ctx, double a, double speed, int dir, double radius, char *ok);               /* bnci_wr_l4 (mccore) */
    void (*dwell)(void *ctx, double t, int unit, int lim, int b32d, double y, char *ok);           /* CLNciFmt::wr_dwell_ss 0x1800c1f40 */
    /* wr_cutoff_ctour's re-read of the last record: bnci_bytes(fmt +0x292e), seek back, bnci_read_from_disk, seek back, bnci_wr_l1025(op, 1,
       ids), bnci_write_to_disk - the 1025 goes in front of the last record. Returns 0 when Mastercam's would fail (seek / read / write) */
    int (*l1025_before_last)(void *ctx, const int16_t *ids, char *ok);
    LcoP (*prev)(void *ctx);     /* prev_nc_pt (mccore) */
    int (*last_g)(void *ctx);    /* CLNciFmt +0x292e (the gcode of the last record written) */
} LcoNci;

typedef struct {
    const uint8_t *op;           /* the operation (= cur_op; the entity record + 0x68) */
    double tol;                  /* tol_exref */
    int metric;                  /* IsMetric() */
    LcoNci *w;
    int f92;                     /* CLCutoffTp +0x92: the feed / spindle change at the radius was written */
    int16_t f90;                 /* CLCutoffTp +0x90: the flags word passed to the move writers */
    const char *refused;         /* set when a path that is not ported is reached (the caller stops) */
} LcoTp;

/* RemoveWCSOriginFromPt / AddWCSOriginToPt (mcmachinedef 0x1800edcc0 / 0x1800ed6c0) with op_view op +0x6d0; 0 = the view is not one this port
   converts (world_to_view for views < 2 only: identity, Mastercam.dll 180341b30) */
int lco_rem_org(const uint8_t *op, LcoP p, LcoP *o);
int lco_add_org(const uint8_t *op, LcoP p, LcoP *o);
double lco_up(LcoTp *T, LcoP p);   /* CLCutoffTp::Up 0x180020490 (view op +0x6d0) */

void lco_wr_cutoff_move(LcoTp *T, int g, LcoP p, double feed, const int16_t *ids, int p6, int p7, int16_t *flags, char *ok);
void lco_find_n_peck_cuts(int mode, int number, double depth, double dist, double sign, int16_t *count, double *step);
void lco_output_one_peck_move(LcoTp *T, const uint8_t *pk, double sign, LcoP *p, int retract, int dwell, char *ok);
void lco_output_peck_moves(LcoTp *T, const uint8_t *pk, int nocan, LcoP start, LcoP end, double endy, const LcoCan *can, int ncan, int16_t *idx, char *ok);
/* ct = the contour (1-based records, 'L' / 'A'), n = its last record; can[ncan] is read (as Mastercam reads its array one past the count):
   room for ncan + 1 entries */
void lco_wr_cutoff_ctour(LcoTp *T, const uint8_t *prm, const LtcCt *ct, int n, double endy, const LcoCan *can, int ncan, char *ok);
/* prm = op +0x11c0, L = the ltool_rec (op +0x4b8), cc = op +0x568, side = set_cutoff_cutter_comp's side; a / b / c = the three points */
void lco_compute_clearance_cut(LcoTp *T, const uint8_t *prm, const uint8_t *L, int cc, int side, LcoP P, LcoP *a, LcoP *b, LcoP *c);
#endif
