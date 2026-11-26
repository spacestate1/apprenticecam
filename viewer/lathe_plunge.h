/* lathe_plunge - the plunge / undercut removal of a lathe contour (CLToolComp::apply_maximum_plunge_angle 0x1800b2be0 and the RemoveLatheCtour*
 * functions; formats/lathe_plunge_lthcc1.md) and lthcc1's test for segments behind the tool's edges. Contour frame: x = lathe Z, y = lathe X. */
#ifndef LATHE_PLUNGE_H
#define LATHE_PLUNGE_H
#include <stdint.h>
#include "mcce_ctour.h"

/* the contour e[0 .. n-1] (lines / arcs, connected) edited as the operation asks: op = the entity record + 0x68; plunge parameters at op + prm
   (Finish 0x1328), the front angle (radians) and its "off" byte, dir = the toolpath direction (0 OD, 1 ID). Returns the new count with *out malloc'd,
   -1 on an allocation failure or a contour that cannot be handled. */
int lathe_plunge_remove(const McceEnt *e, int n, const uint8_t *op, uint32_t prm, double front_angle, int front_off, int dir, double tol, McceEnt **out);
/* lthcc1 0x1800b5480 acts on the contour (a segment behind the tool's front or back edge) - what it then does (make_subloops) is NOT PORTED, so the
   caller refuses. 0 = lthcc1 leaves the contour as it is. */
int lathe_backside(const McceEnt *e, int n, const uint8_t *op, double tol);
#endif
