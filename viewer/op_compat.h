/* op_compat.h - Mastercam 2017's check of an operation against the machine of another machine group (mcmachinedef.dll
 * CCNCMachine::OpCompatibility @18006c220 and what it calls): does the machine run the op, which of its axis combinations
 * it gets, and which op values must change. Used by the drops into another machine group (core_ui/cui_opxmach.c).
 * Every rule cites its function (op_compat.c). Mill / router ops between machines that are not from MC extensions; the rest
 * is refused with ND set. */
#ifndef OP_COMPAT_H
#define OP_COMPAT_H
#include <stdint.h>
#include "mcam_load.h"

#define OPC_MAXCODE 128
typedef struct {
    int level;                 /* OpCompatibility's return: 5 compatible .. 0 not supported (op_compat_level_text) */
    int data;                  /* CCompatibilityData +0x3220: the lowest level a check recorded */
    int has_combo;             /* data +0x3228: the axis combination found on the target machine (0 = none) */
    int32_t combo_id; char combo[0x40]; int stream;
    int ncode; struct { int code; char combo[0x40]; } code[OPC_MAXCODE];   /* data +0x3230 / +0x3258 */
    uint8_t *cor; uint32_t n;  /* data +0x950: the op record with the corrections (malloc'd) */
    char nd[300];              /* not "" = a part of the check is NOT DECODED for this op / machine: nothing else is valid */
} OpCompat;

/* REC = the op's OP_ID record (2017 layout, N bytes); SRC_MG / TGT_MG the machine groups; F the part (all machine records);
   TGT = the part loaded with TGT_MG active (its control comp flags and coolant definition) */
void op_compat(const McamFile *F, const McamFile *tgt, int32_t src_mg, int32_t tgt_mg, const uint8_t *rec, uint32_t n, OpCompat *out);
void op_compat_free(OpCompat *c);
/* the record ranges op_compat's corrections touch: {offset, length} pairs; returns the count */
int op_compat_ranges(const uint32_t (**r)[2]);
int op_compat_is_multiax(int opcode);                                  /* op_is_multiax */
void op_compat_coolant(const McamFile *T, uint8_t *rec);               /* OMsetOperationToMachine's coolant step on the record */
const char *op_compat_level_text(int level);   /* CCompatibilityData::GetCompatibilityMsg @1800fe310 */
const char *op_compat_code_text(int code);     /* CCompatibilityData::GetErrorMsg @1800fe3f0 */
int op_compat_notool(int opcode, int p);       /* mccore op_is_notool(opcode, p) */
int op_compat_is_mill(int opcode), op_compat_is_router(int opcode), op_compat_is_lathe(int opcode), op_compat_is_wire(int opcode);
int op_compat_cross_face(int opcode);          /* mccore op_is_cross_or_face */
#endif
