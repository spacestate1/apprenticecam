/* lathe_opcmp.h - what edit_lathe_operation (mclathe.dll 0x1801c7480) does with the operation when its parameter sheet closes with OK: is it
 * changed, and does the change make it dirty (formats/lathe.md 19.2). OLD / NEW = the op records (ent, 0x2938 bytes, op +X = record +X + 0x68). */
#ifndef LATHE_OPCMP_H
#define LATHE_OPCMP_H
#include <stdint.h>
#include "mcam_load.h"
enum { LOC_SAME = 0,      /* not changed: the op in the part stays as it was, the pages' own clean-ups are lost with it */
       LOC_RECORD = 1,    /* changed, nothing the toolpath depends on: the whole record is written, op +0x97 = 0, not dirty */
       LOC_DIRTY = 2 };   /* changed: op +0x94 = 1, +0x97 = 0 (or a change of the tool numbers / feeds / speeds alone - see lathe_opcmp.c) */
int lathe_op_compare(const McamFile *f, const uint8_t *old, const uint8_t *nw);
#endif
