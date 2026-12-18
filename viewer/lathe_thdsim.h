/* lathe_thdsim.h - a lathe thread's NCI records 200 / 201 as the tool's moves: CSimulateThread::MakeThreadPoints (mccore 0x180259d90),
 * called through make_thread_points 0x18025ad00 by mcverify (records 200 / 201). */
#ifndef LATHE_THDSIM_H
#define LATHE_THDSIM_H
#include <stdint.h>
typedef struct { double z, x; int code; } LtThdPt;   /* thread_pt_rec: along the axis, across it (signed); +0x10: 3 rapid to the clearance,
                                                        0 plunge to the depth, 1 the threading pass, 2 retract */
/* R200 / R201 = the nci_bin records (code at +0), *O malloc'd; the count, 0 = none (a record that makes no sense, or too many points) */
int lathe_thread_points(const uint8_t *r200, const uint8_t *r201, LtThdPt **o);
double lathe_thread_lead(const uint8_t *r201);       /* +0x38: below 0 = threads per unit (|1 / lead|) */
#endif
