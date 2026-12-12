/* mx_curve5ax_regen - Regenerate of a stored Multiaxis Curve op for the decoded branch (MC-4 (b); formats/mx_curve5ax.md 10) */
#ifndef MX_CURVE5AX_REGEN_H
#define MX_CURVE5AX_REGEN_H
#include "mcam_load.h"
#include "mx_curve5ax.h"
/* the op's NCI section (2017 layout, malloc) with its g 11 records regenerated; RECS (optional) = the pipeline's records. 0 = refused
   (err = the reason: a setting outside the decoded branch), the stored NCI untouched */
int mx_c5_regen_section(const McamFile *F, int index, uint8_t **sec, size_t *n, MxC5Recs *recs, char *err, int errn);
/* the same, then the section put in place (mcam_op_set_nci; Op.nci_regen = 1, regen / stale cleared, as a Probe op's). 1 = done */
int mx_c5_regen_index(McamFile *F, int index, char *err, int errn);
#endif
