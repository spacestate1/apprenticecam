/* probe_regen.h - a stored Probe op's (opcode 150) moves regenerated from the part: the op's Renishaw program (PROBE_DATA record,
 * probe_data.c) -> viewer/probe_moves.c (Renishaw GenerateToolPath + mcprobe AddToolpathToMastercam). formats/probe_moves.md 7. */
#ifndef PROBE_REGEN_H
#define PROBE_REGEN_H
#include <stddef.h>
#include "mcam_load.h"
#include "probe_moves.h"

#ifdef __cplusplus
extern "C" {
#endif
struct NciwPart;

/* the moves of op op_id of a PROBE_DATA record body (also the archive tools/probe_wine/make_input.py writes) as mcprobe make_path
   writes them; home = op +0x870 (the no-path rapid); *mv malloc'd. Returns 0 ok, -1 failure / NOT DECODED (message in err): no
   program for the op, a statement type or branch probe_moves.c does not decode. */
int probe_regen_archive(const uint8_t *body, size_t n, int32_t op_id, const double home[3], PmvMove **mv, int *nmv, char *err,
                        size_t errn);
/* the same; *nopath (may be NULL) = make_path's no-path branch (probe_moves.h pmv_op_moves2) */
int probe_regen_archive2(const uint8_t *body, size_t n, int32_t op_id, const double home[3], PmvMove **mv, int *nmv, int *nopath,
                         char *err, size_t errn);
/* the op's whole NCI section (-2 .. -3, part-file format) as Mastercam's regeneration writes it (BNCIProbe -> make_path;
   nci_write.c nciw_probe_section; defined in probe_nci.c); BODY / N = the PROBE_DATA archive (NULL = F's); BASE = the file offset the section starts at.
   *sec malloc'd. 0 ok, -1 refused (err; nothing written). formats/probe.md 15 */
int probe_regen_section(const McamFile *F, const struct NciwPart *P, int op_index, const uint8_t *body, size_t n, long base,
                        uint8_t **sec, size_t *secn, char *err, size_t errn);
/* the same for F->ops[op_index] (a Probe op): the part's PROBE_DATA record, home = OP_ID record +0x8d8 */
int probe_regen_op(const McamFile *F, int op_index, PmvMove **mv, int *nmv, char *err, size_t errn);

/* one statement of a program checked as Renishaw's validator does (probe_moves.h pmv_validate): its errors, warnings and computed properties
   into SINK. A = the archive whose probe database holds the tips; UP its parent statement, CYCLE its Cycle (NULL none). 0 ok, -1 NOT DECODED */
struct PrbArchive; struct PrbStatement;
int prb_statement_validate(const struct PrbArchive *a, const struct PrbStatement *s, const struct PrbStatement *up, const struct PrbStatement *cycle,
                           const PmvSink *sink, char *err, size_t errn);
/* 1 = the Cycle's tip (prop 0xa) is in the probe database */
int prb_cycle_has_tip(const struct PrbArchive *a, const struct PrbStatement *cycle);

#ifdef __cplusplus
}
#endif
#endif
