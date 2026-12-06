/* tool_archive_write - edits of the part's tool list that rewrite the TlMgr archive (ASSOC 33) and the TL_ID records (ASSOC 3).
 * Spec: ../formats/part_tools.md 12 (DeleteByMachineGroup), 10 (the archive writer, part_tools_write). */
#ifndef TOOL_ARCHIVE_WRITE_H
#define TOOL_ARCHIVE_WRITE_H
#include <stddef.h>
#include <stdint.h>
#include "mcam_write.h"
#include "mcam_load.h"

typedef struct {
    uint8_t *rec; size_t recn;  /* the rebuilt TlMgr record body (without its u32 length); NULL: the archive is unchanged */
    int seg;                    /* M's segment index of the TlMgr record (-1 none) */
    size_t *drop; int ndrop;    /* McwSeg.off of every TL_ID record deleted (FUN_180ab1c90 delete_ent) */
    int32_t *slots; int nslots; /* the slots of the assemblies deleted (a rolled-back group's are not listed) */
    int nops;                   /* OP_ID records patched (FUN_180ab1c90: the ops using a deleted tool) */
    int rolled_back;            /* groups whose delete Mastercam rolls back (an assembly without TL_ID record) */
} TaDel;

/* TpPartToolList::DeleteByMachineGroup (mccore 0x1808f05e0) for each of GROUPS in turn (TpGrpList::DeleteGroupNode, formats/
   machine_group.md 8.1 step 5, calls it for every group it deletes; a toolpath group's id names no assembly), on the part image M:
   - the archive: part_tools_delete_mgroup (part_tools.h) - each group one transaction, a rolled-back one leaves it as it was;
   - per deleted assembly, FUN_180ab1c90(slot, 1): the first TL_ID record (file order = get_ent_assoc from db_start) with ent +0x2cc ==
     slot and not deleted yet is deleted; every OP_ID record whose op_tool_info slot (ent +0x5ac) is that slot gets ent +0xfc = 1,
     ent +0x1200..+0x1213 = 0 and, FEEDLOCK (EnableFeedRateLock = config 17027) 0: its op_tool_info (ent +0x348, 0x288 bytes) zeroed,
     else ent +0x5ac = 0 - patched in M->d in place; ops whose id (ent +0x68) is in GONE_OPS (deleted with the group, not in Mastercam's
     database any more) are skipped. 2018 records: the fields from +0xf0 on 8 later (formats/mcam_2018.md).
   Returns 1 (D filled; free with ta_del_free), 0 when the archive cannot be read (lathe classes, other schemas: MSG says so, D empty,
   nothing patched). The caller replaces record D->seg with D->rec (when not NULL) and leaves out the records at D->drop. */
int tool_archive_delete_by_mgroup(McwFile *m, const int32_t *groups, int ngroups, const int32_t *gone_ops, int ngone, int feedlock,
                                  TaDel *d, char *msg, size_t msgn);
void ta_del_free(TaDel *d);

/* D applied to M (for a caller that does not merge it into its own build; mcam_saveops.c mga_apply can instead add D->drop to its
   doffs and replace record D->seg in its keep / insert lists): record D->seg replaced by D->rec, the records at D->drop left out, the
   header's setup / NCI positions moved with the bytes; M is replaced (mcw_open_mem). 0 on error (MSG). */
int tool_archive_apply(McwFile *m, const TaDel *d, char *msg, size_t msgn);

/* EnableFeedRateLock for part F: config 17027 of F's units (mcam_config_value), default true (FUN_1803bc8e0), as lathe_newop.c */
int tool_archive_feedlock(const McamFile *f);

/* the in-memory tool list after a group delete: F's tools whose slot is in D->slots leave F->tools (the Tool Manager no longer lists
   them). Returns the number removed. */
int tool_archive_forget(McamFile *f, const TaDel *d);
#endif
