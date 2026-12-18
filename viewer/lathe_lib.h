/* lathe_lib.h - Mastercam 2017 lathe tool libraries (.tooldb): the tools as LATHETOOL / LTL_ID bodies (0xa48 bytes, lathe_tool.h), converted
 * as mccore.dll's TlToolLathe::SetToOldTool 0x1807a1780 does. Spec: ../formats/lathe_tool_library.md 1. Pure: no McamFile, no globals. */
#ifndef LATHE_LIB_H
#define LATHE_LIB_H
#include <stddef.h>
#include <stdint.h>
#include "lathe_tool.h"

typedef struct {
    uint8_t id[16];             /* the tool's GUID as stored (TlID) */
    uint8_t body[LT_BODY_SIZE]; /* LATHETOOL; lengths in inches also for a metric tool (library version >= 15) */
} LlTool;
typedef struct { LlTool *t; int n; int version; int nskip; /* tools left out: custom, or without insert / holder rows */ } LatheLib;

/* 1 = read; 0 = refused, ERR says why. The tools come in TlMgr order (the GUID map: GetLatheTools 0x180741fd0) */
int ll_load(const char *path, LatheLib *L, char *err, size_t errn);
void ll_free(LatheLib *L);
/* the order of TlID::operator< (tlcore.dll 0x1800fd390) on two stored GUIDs: < 0, 0, > 0 */
int ll_guid_cmp(const uint8_t *a, const uint8_t *b);
#endif
