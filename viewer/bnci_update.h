/* bnci_update - Mastercam 2017's BnciUpdate (mccore): the NCI patch of an operation whose dialog changed only feeds / spindle speed /
 * coolant / D / H offsets / program and sequence numbers - its toolpath is kept (user decision D2; bnci_update.c for the sources). */
#ifndef BNCI_UPDATE_H
#define BNCI_UPDATE_H
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "mcam_load.h"

typedef struct { long records; long minarc; } BnciuStats;   /* records rewritten; feeds raised to MinArcFeedRate */

/* SEC = an op's NCI section (u16 size + record each, file format), patched in place. OLDOP / NEWOP = the operation before / after the
   dialog (record + 0x68). MINARC = MinArcFeedRate when the machine's AdjustArcFeedrates is on, else -1. 1 = patched (or nothing to
   patch), 0 = Mastercam would refuse (DontAllow) or a case NOT PORTED (ERR): the op is marked dirty instead. */
int bnciu_patch(uint8_t *sec, size_t n, const uint8_t *oldop, size_t oldn, const uint8_t *newop, size_t newn, double minarc,
                BnciuStats *st, char *err, size_t errn);
/* the app: stored op INDEX of F gets NEWREC (its OP_ID record with the dialog's values) and its section patched (mcam_op_set_nci) */
int bnciu_apply(McamFile *f, int index, const uint8_t *newrec, uint32_t newn, double minarc, BnciuStats *st, char *msg, size_t msgn);
/* ours: the same, and the change kept in Op.xm_log as a project line "NCIEDIT id minarc off:hex ..." (the record bytes that changed), replayed in order
   on open; the part save writes those bytes into the op's record (mcam_saveops.c nciedit_record) */
int bnciu_apply_logged(McamFile *f, int index, const uint8_t *newrec, uint32_t newn, double minarc, BnciuStats *st, char *msg, size_t msgn);
int bnciu_replay(McamFile *f, int index, const char *line, char *msg, size_t msgn);
/* the next "off:hex" of a line at *P: 1 = *OFF and the hex digits *H (NH of them) */
static inline int bnciu_log_run(const char **p, uint32_t *off, const char **h, size_t *nh) {
    while (**p == ' ') (*p)++;
    char *e; if (**p < '0' || **p > '9') return 0;
    unsigned long v = strtoul(*p, &e, 10); if (*e != ':') return 0;
    *off = (uint32_t)v; *h = ++e; *nh = strspn(e, "0123456789abcdef"); *p = e + *nh;
    return *nh >= 2 && !(*nh & 1);
}
#endif
