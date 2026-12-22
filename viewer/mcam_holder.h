#ifndef MCAM_HOLDER_H
#define MCAM_HOLDER_H
#include "mcam_load.h"
/* An operation's holder record (ASSOC subtype 31; formats/mw_engine.md 10.aj), read-only: mccore Cnc::Tool::HolderGetHolder
 * (0x18071ab30) -> HolderGetEnt (0x18071aaf0): get_assoc_ent_ent_idn(0x1f, op +0x11a8), the op's ent +0x1210 (the raw record's,
 * 64 bits). tp_holder = the body (ent +0x68): +0 short 3n, +2 short n, +4 short, +6 / +8 the library path's / name's length + 1,
 * +0x10 / +0x18 / +0x20 pointers (stale in the file); in the file the n sections follow from body +0x30 (TlHolder::SetFromOldHolder
 * 0x18072af70: 24-byte triples), then the two strings. A section is {a, b, h}: the diameter at its top, at its bottom, its height,
 * section 0 at the spindle (mcverify FUN_1800065d0, the conversion Verify sends: mw_cut.c mw_holder_profile).
 * Fills SEC (3 doubles each, at most MAX) and *IDN; returns the count, 0 when the op names no record (or it is not in the file:
 * a new op, mcam_saveops.c zeroes +0x1210), -1 when the record does not read. */
int mcam_op_holder(const McamFile *f, int op_index, double *sec, int max, int32_t *idn);
#endif
