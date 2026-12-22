/* lathe_nciw.h - the NCI section of a lathe op computed here (POST-LNCI): lathe_nciw.c gathers what nci_write.c's lathe writers read */
#ifndef LATHE_NCIW_H
#define LATHE_NCIW_H
#include "nci_write.h"
/* what a lathe op writes besides its moves (from CamOp): a Thread's lthr_rec (200 / 201), a Drill's &ldrl_hz (82 / 81), a Canned Rough's
   profile section lcan / nlcan (1040 .. 1041); NULL / 0 = none */
typedef struct { const double *thr; const double *drl_hz; const Move *prof; int nprof; } LnciwExtra;
#define LNCIW_EXTRA(op) ((LnciwExtra){ (op)->lthr ? (op)->lthr_rec : NULL, (op)->ldrl ? &(op)->ldrl_hz : NULL, (op)->lcan, (op)->nlcan })
/* the 1011 / 1012 values InitToPostText gives the op (machine group MG, OPCODE): 1 = INTS / REALS set (0 for an MC extensions machine), 0 = ERR;
   the machine records from PD / PN (the part image the writers read, nciw_part_data) or, when NULL, from the part file */
int lnciw_post_misc(const McamFile *f, const uint8_t *pd, size_t pn, int32_t mg, int opcode, int32_t ints[10], double reals[10], char *err, size_t errn);
/* NO = the op's record (0x2938 bytes) and section base; M / NM = its moves in the NCI frame (p.x = lathe Z, p.y = lathe X); MCAMDIR = what
   %MCAMDIR% stands for in the machine's tool library path (20112 ToolPrefix). The whole section -2 .. -3 into OUT. 1 ok, 0 refused (ERR) */
int lnciw_section(const McamFile *f, const NciwPart *P, const NciwOp *no, const Move *m, int nm, const LnciwExtra *x, const char *mcamdir, NciwBuf *out,
                  NciwStats *st, char *err, size_t errn);   /* X: the records besides the moves (CamOp; NULL: none) */
/* Mastercam 2017's default shared folder (the %MCAMDIR% of a 2017 install), the one lnciw_section is given for ops made here */
#define LNCIW_MCAMDIR_2017 "C:\\Users\\Public\\Documents\\shared Mcam2017\\"
#endif
