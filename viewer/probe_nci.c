/* probe_nci.c - a Probe op's NCI section (formats/probe.md 15): probe_regen.c's moves written by nci_write.c's nciw_probe_section.
 * Its own file so probe_regen.c (linked by the probe tests) and nci_write.c (linked by the engine tests) need not link each other. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "mcam_load.h"
#include "nci_write.h"
#include "probe_regen.h"
#include "mcam_saveops.h"
#include "toollib.h"

/* the op's whole NCI section (formats/probe.md 15): BNCIProbe @1800028c0 -> make_path (moves: probe_regen_archive2) written by
   nci_write.c nciw_probe_section with the op's own OP_ID record (the in-memory op make_path's GetOperation reads; the op record a
   regeneration starts from). BODY / N = the PROBE_DATA archive to use (NULL = the part's). 0 ok, -1 refused (err). */
static int section_of(const McamFile *F, const NciwPart *P, int32_t id, const uint8_t *raw, uint32_t raw_n, const uint8_t *tl, uint32_t tln,
                      const uint8_t *body, size_t n, long base, uint8_t **sec, size_t *secn, char *err, size_t errn);
int probe_regen_section(const McamFile *F, const NciwPart *P, int op_index, const uint8_t *body, size_t n, long base,
                        uint8_t **sec, size_t *secn, char *err, size_t errn)
{
    *sec = NULL; *secn = 0;
    if (op_index < 0 || op_index >= F->nops) { snprintf(err, errn, "no op %d", op_index); return -1; }
    const Op *o = &F->ops[op_index];
    if (o->opcode != 150) { snprintf(err, errn, "op %d is not a Probe operation", o->id); return -1; }
    return section_of(F, P, o->id, o->raw, o->raw_n, NULL, 0, body, n, base, sec, secn, err, errn);
}
/* the save of a Probe op made here (mcam_saveops.c mcam_probe_section_fn): on the record it writes and, for a tool new in the part, its
   TL_ID record */
static int save_section(const McamFile *F, const NciwPart *P, int32_t id, const uint8_t *rec, uint32_t recn, const uint8_t *tl, uint32_t tln, long base,
                        uint8_t **sec, size_t *secn, char *err, size_t errn) {
    return section_of(F, P, id, rec, recn, tl, tln, NULL, 0, base, sec, secn, err, errn);
}
__attribute__((constructor)) static void save_hook(void) { mcam_probe_section_fn = save_section; }
static int section_of(const McamFile *F, const NciwPart *P, int32_t id, const uint8_t *raw, uint32_t raw_n, const uint8_t *tl, uint32_t tln,
                      const uint8_t *body, size_t n, long base, uint8_t **sec, size_t *secn, char *err, size_t errn)
{
    *sec = NULL; *secn = 0;
    if (!body) { body = F->probe_body; n = F->probe_n; }
    if (!body) { snprintf(err, errn, "op %d: the part has no PROBE_DATA record", id); return -1; }
    if (!raw || raw_n < 0x8d8 + 24) { snprintf(err, errn, "op %d: no OP_ID record", id); return -1; }
    double home[3]; memcpy(home, raw + 0x8d8, sizeof home);
    PmvMove *mv = NULL; int nmv = 0, nopath = 0;
    if (probe_regen_archive2(body, n, id, home, &mv, &nmv, &nopath, err, errn)) { free(mv); return -1; }
    NciwPt *pt = calloc((size_t)(nmv ? nmv : 1), sizeof *pt);
    for (int k = 0; k < nmv; k++) { pt[k].g = mv[k].g; memcpy(pt[k].xyz, mv[k].xyz, sizeof pt[k].xyz); pt[k].feed = mv[k].feed; }
    free(mv);
    uint8_t tr[0x700]; int32_t slot; memcpy(&slot, raw + 0x5ac, 4);
    if (!tl && !nciw_part_tl(P, slot, &tln)) {             /* a tool added here (ShowToolDialog's AddTool): its TL_ID as the save writes it */
        tln = 0;
        for (int k = 0; k < F->ntools; k++) if (F->tools[k].slot == slot) { memset(tr, 0, sizeof tr); Tool t = F->tools[k]; t.holder_rz = NULL; t.holder_n = 0; tool_tp_tool(&t, tr + 0x68); tl = tr; tln = sizeof tr; break; }
    } else if (!tl) tln = 0;
    NciwOp no = { raw, raw_n, tl, tln, F, mcam_is_metric(F), base, NULL, 0 };
    NciwBuf b = { 0 }; NciwStats st; memset(&st, 0, sizeof st);
    int ok = nciw_probe_section(P, &no, pt, nmv, nopath, &b, &st, err, errn);
    free(pt);
    if (!ok) { free(b.b); return -1; }
    *sec = b.b; *secn = b.n;
    return 0;
}
