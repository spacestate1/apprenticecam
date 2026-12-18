/* lathe_lib.c - the lathe tools of a .tooldb library as LATHETOOL bodies (see lathe_lib.h). All addresses: mccore.dll unless noted.
 *
 * The reader: crib_list_ltool_list 0x1803cc580 -> TlToolLibraryX::GetTools 0x1807b4300 -> TlToolLibrarySQL slot 7 FUN_1807f2f80: the IDs of
 * table TlToolLathe (FUN_1807f01a0), each object by FUN_1807f4de0 (ISO / custom class by the table that holds the ID; TlToolLathe row
 * FUN_1807e1a50, TlTool, TlAssemblyItem, the insert FUN_1807f4550 and holder FUN_1807f42b0) and stored in a TlMgr; then
 * TlToolLathe::SetToOldTool 0x1807a1780 (memset 0xa48) with TlHolderLathe::SetToOldHolder 0x18095fef0 (Grooving / Drill / Threading / Turning /
 * Boring) and TlInsert::SetToOldInsert 0x180973c50 (Grooving 0x18097c5d0, LatheDrill 0x180984850, Threading 0x18098b600, TurningBoring
 * 0x180990db0). TlAuxData rows (FUN_1807c3b30 ...) are written only when found. */
#include <sqlite3.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "lathe_lib.h"

static void w8(uint8_t *b, double v) { memcpy(b, &v, 8); }
static void w4(uint8_t *b, int32_t v) { memcpy(b, &v, 4); }

int ll_guid_cmp(const uint8_t *a, const uint8_t *b) {      /* Data1, Data2, Data3 as unsigned numbers, then the last 8 bytes (memcmp) */
    uint32_t x, y; memcpy(&x, a, 4); memcpy(&y, b, 4);
    if (x != y) return x < y ? -1 : 1;
    for (int o = 4; o < 8; o += 2) { uint16_t p, q; memcpy(&p, a + o, 2); memcpy(&q, b + o, 2); if (p != q) return p < q ? -1 : 1; }
    return memcmp(a + 8, b + 8, 8);
}

/* a text column (UTF-8 in the database; CString = the ANSI code page 1252 in the record), at most n - 1 bytes; the rest stays 0 */
static void put_text(uint8_t *b, int n, const char *s) {
    static const uint16_t HI[32] = { 0x20ac, 0, 0x201a, 0x192, 0x201e, 0x2026, 0x2020, 0x2021, 0x2c6, 0x2030, 0x160, 0x2039, 0x152, 0, 0x17d, 0, 0, 0x2018,
        0x2019, 0x201c, 0x201d, 0x2022, 0x2013, 0x2014, 0x2dc, 0x2122, 0x161, 0x203a, 0x153, 0, 0x17e, 0x178 };
    const uint8_t *p = (const uint8_t *)(s ? s : "");
    int k = 0;
    while (*p && k < n - 1) {
        uint32_t c = *p; int m = c < 0x80 ? 0 : c >= 0xf0 ? 3 : c >= 0xe0 ? 2 : c >= 0xc0 ? 1 : 0;
        if (m) c &= 0x3f >> m;
        p++;
        while (m-- > 0 && (*p & 0xc0) == 0x80) c = c << 6 | (*p++ & 0x3f);
        uint8_t o = '?';
        if (c < 0x80 || (c >= 0xa0 && c < 0x100)) o = (uint8_t)c;
        else for (int i = 0; i < 32; i++) if (HI[i] && HI[i] == c) o = (uint8_t)(0x80 + i);
        b[k++] = o;
    }
}
static void put_chars(uint8_t *b, int n, const void *s, int sn) { for (int i = 0; i < sn && i < n - 1 && ((const char *)s)[i]; i++) b[i] = ((const uint8_t *)s)[i]; }

/* ---- one row of TABLE by ID: columns by name ---- */
typedef struct { sqlite3 *db; sqlite3_stmt *aux; int bad; } Rd;
static sqlite3_stmt *row_of(Rd *r, const char *table, const uint8_t *id) {
    char q[96]; sqlite3_stmt *s = NULL;
    snprintf(q, sizeof q, "SELECT * FROM %s WHERE ID=?", table);
    if (sqlite3_prepare_v2(r->db, q, -1, &s, NULL) != SQLITE_OK) { r->bad = 1; return NULL; }
    sqlite3_bind_blob(s, 1, id, 16, SQLITE_STATIC);
    int rc = sqlite3_step(s);
    if (rc == SQLITE_ROW) return s;
    if (rc != SQLITE_DONE) r->bad = 1;
    sqlite3_finalize(s); return NULL;
}
static int col(Rd *r, sqlite3_stmt *s, const char *name) {
    int n = sqlite3_column_count(s);
    for (int i = 0; i < n; i++) if (!sqlite3_stricmp(sqlite3_column_name(s, i), name)) return i;
    r->bad = 2; return -1;      /* a column this version of the layout must have: never read as 0 */
}
static double cd(Rd *r, sqlite3_stmt *s, const char *n) { int c = col(r, s, n); return c < 0 ? 0 : sqlite3_column_double(s, c); }
static int ci(Rd *r, sqlite3_stmt *s, const char *n) { int c = col(r, s, n); return c < 0 ? 0 : sqlite3_column_int(s, c); }
static const char *ct(Rd *r, sqlite3_stmt *s, const char *n) { int c = col(r, s, n); return c < 0 ? NULL : (const char *)sqlite3_column_text(s, c); }
static int cg(Rd *r, sqlite3_stmt *s, const char *n, uint8_t id[16]) {
    int c = col(r, s, n); if (c < 0 || sqlite3_column_bytes(s, c) != 16) return 0;
    static const uint8_t nil[16]; memcpy(id, sqlite3_column_blob(s, c), 16);
    return memcmp(id, nil, 16) != 0;                        /* TlID::operator!=(DAT_180e8efe0) = the nil GUID */
}
/* TlAuxData (ID, Class, Tag): N bytes to AT; 1 = found. A row of another size is an error (the typed readers) */
static int aux(Rd *r, const uint8_t *id, const char *cls, const char *tag, void *at, int n) {
    sqlite3_reset(r->aux);
    sqlite3_bind_blob(r->aux, 1, id, 16, SQLITE_STATIC); sqlite3_bind_text(r->aux, 2, cls, -1, SQLITE_STATIC); sqlite3_bind_text(r->aux, 3, tag, -1, SQLITE_STATIC);
    int rc = sqlite3_step(r->aux);
    if (rc != SQLITE_ROW) { if (rc != SQLITE_DONE) r->bad = 1; return 0; }
    if (sqlite3_column_type(r->aux, 0) == SQLITE_NULL) return 0;
    if (sqlite3_column_bytes(r->aux, 0) != n) { r->bad = 3; return 0; }
    memcpy(at, sqlite3_column_blob(r->aux, 0), (size_t)n); return 1;
}
static int has(Rd *r, const char *table, const uint8_t *id) { sqlite3_stmt *s = row_of(r, table, id); if (!s) return 0; sqlite3_finalize(s); return 1; }

/* the position of an ANSI shape letter in its string; -1 = none */
static int ansi(const char *s, int code) { char c = (char)code; const char *p = c ? strchr(s, c) : NULL; return p ? (int)(p - s) : -1; }
static int ansi_drill(int code) {                           /* 0x180983fe0: the table is not the string's order */
    switch ((char)code) { case 'F': return 0; case 'G': return 1; case 'L': return 2; case 'P': return 3; case 'Q': return 4; case 'U': return 5; case 'X': return 6; default: return -1; }
}

static int rd_holder(Rd *r, const uint8_t *id, uint8_t *h) {                /* LHOLDER, body +0x318 */
    static const struct { const char *table; uint8_t type; const char *codes; } C[5] = {      /* the class: the table that holds the ID, FUN_1807f42b0 */
        { "TlHolderLatheGrooving", 2, "OSIF" }, { "TlHolderLatheDrill", 4, "" }, { "TlHolderLatheThreading", 1, "CFIAcfi" },
        { "TlHolderLatheTurning", 0, "ABCDEFGJKLMNQRSTUVWYab" }, { "TlHolderLatheBoring", 3, "FGKLPQUX" } };
    static const char *const D[10] = { "Length", "Width", "ShankWidth", "ShankHeight", "HeadLength", "HeadWidth", "ChamferWidth", "ChamferHeight",
        "EndCuttingEdgeAngle", "SideCuttingEdgeAngle" };
    int k = 0; while (k < 5 && !has(r, C[k].table, id)) k++;
    if (k == 5) return 0;
    sqlite3_stmt *s = row_of(r, "TlHolderLathe", id), *a = s ? row_of(r, "TlAssemblyItem", id) : NULL;
    if (!a) { sqlite3_finalize(s); return 0; }
    h[0] = C[k].type; put_chars(h + 1, 0x50, C[k].codes, (int)strlen(C[k].codes));
    w4(h + 0x60, ansi(C[k].codes, ci(r, s, "AnsiShapeCode")));
    put_text(h + 0x51, 0xc, ct(r, s, "InsertShapes"));
    for (int i = 0; i < 10; i++) w8(h + 0x68 + 8 * i, cd(r, s, D[i]));
    put_text(h + 0xb8, 0x50, ct(r, a, "Name"));
    uint8_t v = 0; aux(r, id, "TlHolderLathe", "VerticallyMountedTool", &v, 1);
    w4(h + 0x108, ci(r, s, "RoundShank") != 0); w4(h + 0x10c, ci(r, s, "LeftHandTool") != 0); w4(h + 0x110, v == 1); w4(h + 0x114, ci(r, a, "IsMetric") != 0);
    sqlite3_finalize(s); sqlite3_finalize(a);
    return 1;
}

static void dbls(Rd *r, sqlite3_stmt *s, uint8_t *b, int at, const char *const *n, int cnt) { for (int i = 0; i < cnt; i++) w8(b + at + 8 * i, cd(r, s, n[i])); }
static int rd_insert(Rd *r, const uint8_t *id, uint8_t *b) {                /* INSERT, body +0xa8 */
    static const char *const T[4] = { "TlInsertGrooving", "TlInsertLatheDrill", "TlInsertThreading", "TlInsertTurningBoring" };    /* FUN_1807f4550's order */
    static const char *const S[4] = { "GRVPnrpu", "FGKLPQUX", "CFIAcfiCFIAcfiCFIAcfi", "TRCDEMVABKWSHLOP" };
    int k = 0; sqlite3_stmt *x = NULL;
    while (k < 4 && !(x = row_of(r, T[k], id))) k++;
    if (k == 4) return 0;
    sqlite3_stmt *s = row_of(r, "TlInsert", id), *a = s ? row_of(r, "TlAssemblyItem", id) : NULL;
    if (!a) { sqlite3_finalize(x); sqlite3_finalize(s); return 0; }
    int code = ci(r, s, "AnsiShapeCode");
    put_chars(b, 0x50, S[k], (int)strlen(S[k])); w4(b + 0x50, k == 1 ? ansi_drill(code) : ansi(S[k], code));
    put_text(b + 0x9c, 0x50, ct(r, a, "Name")); w4(b + 0x140, ci(r, a, "IsMetric") != 0);
    w8(b + 0x58, cd(r, s, "ICDiameter")); w8(b + 0x68, cd(r, s, "Length")); w8(b + 0x70, cd(r, s, "Width"));
    w8(b + 0x80, cd(r, s, "CornerRadius")); w8(b + 0x90, cd(r, s, "Thickness"));
    aux(r, id, "TlInsert", "nICDiameter", b + 0x60, 4); aux(r, id, "TlInsert", "nWidth", b + 0x78, 4); aux(r, id, "TlInsert", "nCornerRad", b + 0x88, 4);
    aux(r, id, "TlInsert", "nThickness", b + 0x98, 4); aux(r, id, "TlInsert", "nMatl", b + 0x13c, 4);
    { char m[0x50]; if (aux(r, id, "TlInsert", "szMatl", m, 0x50)) put_chars(b + 0xec, 0x50, m, 0x50); }
    switch (k) {
    case 0: {
        static const char *const N[9] = { "CutLength", "ShankWidth", "EndLength", "NotchPointLocation", "EndAngle", "RoughDepthOfCut", "FinishDepthOfCut", "StockClearance", "BackoffPercent" };
        b[0x148] = 2; dbls(r, x, b, 0x150, N, 9); break; }
    case 1: {
        static const char *const N1[6] = { "Diameter", "ShankDiameter", "TipAngle", "FluteLength", "CutLength", "FluteAngle" };
        static const char *const N2[5] = { "ChamferHeight", "TipDiameter", "TipLength", "ShoulderLength", "Pitch" };
        static const char *const N3[5] = { "Peck1", "Peck2", "PeckClr", "Retract", "DwellTime" };
        b[0x148] = 4; b[0x150] = (uint8_t)ci(r, x, "DrillType"); dbls(r, x, b, 0x158, N1, 6); w4(b + 0x188, ci(r, x, "FluteCount")); dbls(r, x, b, 0x190, N2, 5);
        b[0x1b8] = (uint8_t)ci(r, x, "TapType"); dbls(r, x, b, 0x1c0, N3, 5); b[0x1e8] = (uint8_t)ci(r, x, "Cycle"); break; }
    case 2: {
        static const char *const N[8] = { "ThreadPitch", "NotchPointLocation", "LaydownHeight", "FlatWidth", "FirstDepthOfCut", "LastDepthOfCut", "FinishAllowance", "Pulloff" };
        b[0x148] = 1; w4(b + 0x150, ci(r, x, "InsertStyle")); w4(b + 0x154, ci(r, x, "ThreadType")); w4(b + 0x158, ci(r, x, "IsExternalThread") != 0);
        dbls(r, x, b, 0x160, N, 8); int16_t sc = (int16_t)ci(r, x, "SpringCuts"); memcpy(b + 0x1a0, &sc, 2); break; }
    default: {
        static const char XS[] = "ABCFGHJMNQRTUW";
        static const char *const N[5] = { "RoughDepthOfCut", "FinishDepthOfCut", "RoughOverlap", "FacingRetract", "FacingXOvercut" };
        uint8_t ty[4] = { 0 }; aux(r, id, "TlInsertTurningBoring", "bType", ty, 4);
        b[0x148] = ty[0]; w4(b + 0x1a0, ansi(XS, ci(r, x, "AnsiCrossSectionCode"))); put_chars(b + 0x150, 0x50, XS, 14); w8(b + 0x1a8, cd(r, x, "ReliefAngle"));
        aux(r, id, "TlInsertTurningBoring", "nReliefAngle", b + 0x1b0, 4); dbls(r, x, b, 0x1b8, N, 5); }
    }
    sqlite3_finalize(x); sqlite3_finalize(s); sqlite3_finalize(a);
    return 1;
}

static int rd_tool(Rd *r, const uint8_t *id, uint8_t *b) {
    static const struct { const char *tag; int at, n; } A[] = {             /* FUN_1807e1a50's tags ("p2TlCTr[1]" is its spelling), SetToOldTool's offsets */
        { "bSelected", 0x298, 1 }, { "fInverted", 0x768, 1 }, { "bActiveSpindle", 0x75a, 1 }, { "bActiveTurret", 0x759, 1 }, { "insert_pt", 0x848, 200 },
        { "holder_pt", 0x910, 200 }, { "nCompType", 0x840, 4 }, { "group", 0x9dc, 4 }, { "lToolOfs", 0x770, 8 }, { "lToolStation", 0x9d8, 4 }, { "uSlot", 0, 4 },
        { "p2HomePos[0]", 0x778, 8 }, { "p2HomePos[1]", 0x780, 8 }, { "p2TlCtr[0]", 0x830, 8 }, { "p2TlCTr[1]", 0x838, 8 }, { "rTurretAngle", 0x760, 8 },
        { "rPctMatlFdRev", 0x7f8, 8 }, { "rPctMatlCSS", 0x7f0, 8 }, { "nCoolant", 0x804, 2 }, { "sSlowFR.cFRType", 0x7c0, 1 }, { "sSlowFR.rFR", 0x7b8, 8 },
        { "sFastFR.cFRType", 0x790, 1 }, { "sFastFR.rFR", 0x788, 8 }, { "coolant_approach.select", 0xa08, 2 }, { "coolant_approach.type", 0xa0a, 1 },
        { "coolant_approach.output", 0xa0b, 1 }, { "coolant_approach.force", 0xa0c, 1 }, { "coolant_retract.select", 0xa10, 2 }, { "coolant_retract.type", 0xa12, 1 },
        { "coolant_retract.output", 0xa13, 1 }, { "coolant_retract.force", 0xa14, 1 }, { "ToolNumber", 0x76c, 4 }, { "SpindleSpeed", 0x7e8, 4 },
        { "HolderDirection", 0xa18, 2 }, { "cantxtCoolant", 0x9e0, 40 } };
    sqlite3_stmt *l = row_of(r, "TlToolLathe", id), *t = l ? row_of(r, "TlTool", id) : NULL, *a = t ? row_of(r, "TlAssemblyItem", id) : NULL;
    uint8_t ins[16], hol[16]; int ok = 0;
    memset(b, 0, LT_BODY_SIZE);
    if (a && cg(r, l, "InsertID", ins) && cg(r, l, "HolderID", hol)) {
        put_text(b + 4, 0x50, ct(r, a, "Name")); w4(b + 0x808, ci(r, a, "IsMetric") != 0);
        w4(b + 0x76c, ci(r, t, "ToolNumber")); w4(b + 0x9d8, ci(r, t, "ToolStation"));
        w8(b + 0x810, cd(r, l, "ToolClearanceAngle")); w8(b + 0x818, cd(r, l, "ToolRakeAngle")); w8(b + 0x820, cd(r, l, "ToolWidth")); w8(b + 0x828, cd(r, l, "ToolHeight"));
        for (size_t i = 0; i < sizeof A / sizeof *A; i++) aux(r, id, "TlToolLathe", A[i].tag, b + A[i].at, A[i].n);
        int8_t c; if (aux(r, id, "TlToolLathe", "fCSS", &c, 1)) w4(b + 0x7ec, c);
        if (aux(r, id, "TlToolLathe", "fCCW", &c, 1)) w4(b + 0x800, c);
        { char m[0x50]; if (aux(r, id, "TlToolLathe", "szMfgCode", m, 0x50)) put_chars(b + 0x54, 0x50, m, 0x50); }
        ok = rd_insert(r, ins, b + 0xa8) && rd_holder(r, hol, b + 0x318);
    }
    sqlite3_finalize(l); sqlite3_finalize(t); sqlite3_finalize(a);
    return ok;
}

void ll_free(LatheLib *L) { free(L->t); memset(L, 0, sizeof *L); }
static int by_guid(const void *a, const void *b) { return ll_guid_cmp(((const LlTool *)a)->id, ((const LlTool *)b)->id); }

int ll_load(const char *path, LatheLib *L, char *err, size_t errn) {
    memset(L, 0, sizeof *L);
    /* read only and immutable: nothing (journal, lock) is ever written next to the library */
    size_t n = strlen(path); char *u = malloc(3 * n + 40), *p = u; Rd r = { 0 }; sqlite3_stmt *s = NULL;
    if (!u) { snprintf(err, errn, "out of memory"); return 0; }
    p += sprintf(p, "file:");
    for (size_t i = 0; i < n; i++) if (strchr("%?# ", path[i]) && path[i]) p += sprintf(p, "%%%02X", (unsigned char)path[i]); else *p++ = path[i];
    strcpy(p, "?mode=ro&immutable=1");
    int rc = sqlite3_open_v2(u, &r.db, SQLITE_OPEN_READONLY | SQLITE_OPEN_URI, NULL);
    free(u);
    if (rc != SQLITE_OK) { snprintf(err, errn, "cannot open %s: %s", path, sqlite3_errmsg(r.db)); goto fail; }
    if (sqlite3_prepare_v2(r.db, "SELECT version FROM _Header", -1, &s, NULL) != SQLITE_OK || sqlite3_step(s) != SQLITE_ROW) { snprintf(err, errn, "%s is not a tool library", path); goto fail; }
    L->version = sqlite3_column_int(s, 0); sqlite3_finalize(s); s = NULL;
    if (L->version < 0x11) {        /* FUN_1807f4de0: < 7 the LATHETOOL blob, < 0x11 FixPreX8LatheTools, < 15 metric lengths not in inches */
        snprintf(err, errn, "%s is a lathe library of version %d: the conversion of libraries older than 17 (before X9) is NOT DECODED", path, L->version); goto fail; }
    if (sqlite3_prepare_v2(r.db, "SELECT Data FROM TlAuxData WHERE ID=? AND Class=? AND Tag=?", -1, &r.aux, NULL) != SQLITE_OK ||
        sqlite3_prepare_v2(r.db, "SELECT ID, (SELECT 1 FROM TlToolLatheISO i WHERE i.ID=t.ID) FROM TlToolLathe t", -1, &s, NULL) != SQLITE_OK) {
        snprintf(err, errn, "%s is not a lathe tool library (%s)", path, sqlite3_errmsg(r.db)); goto fail; }
    int cap = 0;
    while ((rc = sqlite3_step(s)) == SQLITE_ROW) {
        if (L->n == cap) { LlTool *q = realloc(L->t, sizeof *q * (size_t)(cap = cap ? 2 * cap : 64)); if (!q) { snprintf(err, errn, "out of memory"); goto fail; } L->t = q; }
        LlTool *t = &L->t[L->n];
        if (sqlite3_column_bytes(s, 0) != 16) { L->nskip++; continue; }
        memcpy(t->id, sqlite3_column_blob(s, 0), 16);
        if (sqlite3_column_int(s, 1) != 1 || !rd_tool(&r, t->id, t->body)) { L->nskip++; if (!r.bad) continue; }     /* a custom tool (TlToolLatheCustom) */
        if (r.bad) { snprintf(err, errn, r.bad == 1 ? "%s cannot be read: %s" : "%s has an unexpected layout%.0s", path, sqlite3_errmsg(r.db)); goto fail; }
        L->n++;
    }
    if (rc != SQLITE_DONE) { snprintf(err, errn, "%s cannot be read: %s", path, sqlite3_errmsg(r.db)); goto fail; }
    sqlite3_finalize(s); sqlite3_finalize(r.aux); sqlite3_close(r.db);
    qsort(L->t, (size_t)L->n, sizeof *L->t, by_guid);
    return 1;
fail:
    sqlite3_finalize(s); sqlite3_finalize(r.aux); sqlite3_close(r.db); free(L->t); L->t = NULL; L->n = 0;
    return 0;
}
