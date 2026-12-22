/* lathe_nci.h - the lathe NCI move writer shared by the lathe toolpath ports (CLNciFmt::wr_lin_move 0x1800c27c0, gr_lin_move 0x1800bf810,
 * GetPlungeDirection 0x1800bcb30; formats/lathe.md 6.5). Contour frame: x = lathe Z, y = lathe X. */
#ifndef LATHE_NCI_H
#define LATHE_NCI_H
#include <stdint.h>
#include "lathe_finish.h"

typedef struct { double x, y; } P2;
typedef struct {
    LfinMove *m; int n, cap;
    P2 prev; int have_prev; int last_tc; double tol;
    const uint8_t *rec; int dir; int ttype;       /* the op's direction (GetPlungeDirection sVar7) and tool orientation (op +0x4b8) */
    void (*cut)(void *ctx, const LfinMove *mv, int have_prev, double px, double py); void *cctx;   /* every record cuts the stock before it is written
                                                     (gr_lin_move -> update_boundaries_linear 0x1800c14d0, the arcs' _arc 0x1800c1280); NULL = no components */
} W;
void lnw_push(W *w, LfinMove mv);
void lnw_ctour_flags(LfinMove *m, int from, int to);   /* CLNciFmt::AddCtourFlagsLathe 0x1800bc7b0 on moves FROM .. TO - 1 (lathe_finish.c) */
void lnw_gr_lin(W *w, int g01, P2 p, double feed, int ctf);
int lnw_plunge_dir(const W *w, double py0, double py1);
void lnw_wr_lin(W *w, int g, P2 p, double feed, int ctf);
void lnw_wr_arc(W *w, P2 p, P2 c, int cw, double feed, int ctf);
/* a lead in / out vector (prm_lathe_ee_vec at op + block; op = the entity record + 0x68): 0 none, 1 *v = the vector to use (the lead-in starts at
   point - v, the lead-out ends at point + v), -1 a form that is not ported (why) */
int lnw_ee_vec(const uint8_t *op, uint32_t block, double tol, P2 *v, const char **why);
int lnw_ee_vec_ext(const uint8_t *op, uint32_t block, double tol, P2 *v, const char **why);   /* the contour extension / added line made by the caller */
#endif
