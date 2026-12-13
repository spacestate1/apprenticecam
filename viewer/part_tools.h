/* part_tools - the part file's TlMgr archive (ASSOC_ID subtype 33): each tool's full definition, its holder and its
 * assembly. Spec: ../formats/part_tools.md (every layout decoded from mccore.dll / tlcore.dll, cited there). */
#ifndef PART_TOOLS_H
#define PART_TOOLS_H
#include "mcam_load.h"

/* REC / N = one ASSOC_ID record with subtype 33 (ent +0x2c) and ent +0x56 != 0 (spec 1). For each TOOLS[i] whose
   slot (TL_ID +0x2cc) names an assembly in the archive and whose TL_ID body TL_BODY[i] (ent +0x68, 0x288 bytes;
   NULL = record too short) equals that tool's legacy block (spec 1.1; Y18 != 0: equal apart from the library path and the bytes
   after the names' NULs, user decisions Y18-3 / Y18-5 - mcam_load passes 1 for every year), fill the TlMgr fields (spec 4) and set
   has_extras. Returns the number of tools filled, or -1 when the archive does not parse (nothing is changed). */
int part_tools_apply(Tool *tools, int ntools, const uint8_t *const *tl_body, const uint8_t *rec, size_t n, int y18);

/* every slot-table entry of the archive as a Tool (num / dia / type / name from TlTool / TlToolMill / TlObject,
   the rest as part_tools_apply). *OUT is xmalloc'd (free each holder_rz, then *OUT). Returns the count, -1 on error. */
int part_tools_list(const uint8_t *rec, size_t n, Tool **out);

/* TlID::operator< (tlcore 0x180004741): Data1 u32, Data2 u16, Data3 u16, then the Data4 bytes - TlMgr::GetAssemblies' order */
int part_tools_guid_less(const uint8_t *a, const uint8_t *b);

/* writing the archive back (spec 10). One PtEdit per part tool: NOW = the tool as edited here, BASE = the same tool as
   loaded from the part (mcam_load; BASE->slot names the assembly, spec 1.1); BLOCK_NOW / BLOCK_BASE = their op_tool_info
   (0x288 bytes, toollib.c tool_op_info, both from BASE's block): the TlTool level's block (TlTool::Serialize writes
   GetOpToolInfo) gets the bytes in which they differ. RESULT on return: PT_TOOL | PT_HOLDER bits for what changed, 0
   nothing, PT_NOSLOT (no assembly with that slot) or PT_CLASS (the type needs another tool class: not written). */
enum { PT_TOOL = 1, PT_HOLDER = 2, PT_NOSLOT = -1, PT_CLASS = -2 };
typedef struct { const Tool *now, *base; const uint8_t *block_now, *block_base; int result; } PtEdit;
/* REC / N as part_tools_apply. *OUT (xmalloc'd, *OUTN bytes) = the record body rebuilt: ent +0 up to the archive kept,
   then the archive as TlMgr::Serialize stores it, with the edits applied (no edits: the same bytes, spec 10.3).
   Returns the number of tools changed, -1 when the archive does not parse (*OUT NULL). */
int part_tools_write(const uint8_t *rec, size_t n, PtEdit *ed, int ned, uint8_t **out, size_t *outn);

/* DeleteByMachineGroup's archive side (spec 12; viewer/tool_archive_write.h is the caller): the assemblies whose TlAssembly +0x4c
   (MachineGroup) is MGROUP, in TlID order; for each, TL_DELETE(CTX, its slot) (NULL: none) = Mastercam's FUN_180ab1c90 (the TL_ID
   record); a 0 from it stops the loop and rolls the archive back. *SLOTS / *NSLOTS (may be NULL): the slots of the assemblies handled,
   in that order (xmalloc'd). Returns the number of assemblies deleted, with *OUT / *OUTN the record body rebuilt (ent +0 .. the archive
   kept, then the archive without them, their tool / holder objects and slot entries); 0 none of that group (*OUT NULL); -1 the archive
   does not parse; -2 rolled back (*OUT NULL; the TL_ID records TL_DELETE already took stay deleted, as in Mastercam). */
int part_tools_delete_mgroup(const uint8_t *rec, size_t n, int32_t mgroup, int (*tl_delete)(void *ctx, int32_t slot), void *ctx,
                             uint8_t **out, size_t *outn, int32_t **slots, int *nslots);
/* LT-1 (spec 13): library tools added to the part here (Up, FUN_18087bc00) written into the archive as Mastercam's Up + TlMgr::Serialize
   store them: per tool its TlAssembly (default holder assembly of SetupNewAssembly), main tool (its .tooldb rows, Tool.lib), "Default
   Holder", op params with the embedded coolant, TlManufacturer, and the slot-map entry. T = the tool, BLOCK = its TL_ID body as written
   (0x288 bytes: the TlTool level's GetOpToolInfo), SLOT / MGROUP = the TL_ID record's +0x2cc / +0x274. MAJOR = the file's major version
   (0x13 = 2017 only; the archive's classes must carry the 2017 schemas), TOL = the system tolerance (the reader's shank rule).
   RESULT: PTN_OK added, else a PTN_* reason (part_tools_add_why). Returns the number added (*OUT / *OUTN = the record body rebuilt, as
   part_tools_write), -1 when the archive does not parse. */
enum { PTN_OK = 1, PTN_YEAR = -3, PTN_OLDLIB = -4, PTN_PROFILE = -5, PTN_OPTYPE = -6, PTN_OPP = -8, PTN_CLASS = -9, PTN_SLOT = -10 };
typedef struct { const Tool *t; const uint8_t *block; int32_t slot, mgroup; int result; } PtNew;
int part_tools_add(const uint8_t *rec, size_t n, int major, PtNew *nw, int nn, double tol, uint8_t **out, size_t *outn);
const char *part_tools_add_why(int result);
#endif
