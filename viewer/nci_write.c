/* nci_write - port of Mastercam 2017's binary NCI writers (mccore.dll) for operations made here (see nci_write.h,
 * ../formats/nci_writer.md). Every record is built as its writer builds it: memset(0x370), the gcode, the fields, then
 * bnci_write_to_disk (+0x10 file position, +0x14 bnci_bytes, the u16 size + the first bytes-2 bytes).
 *
 * Sources (Mastercam 2017 x64 VAs; decompiles in decomp/nciw/core_wr.c (Ghidra DumpDecomp 2026-10-24), decomp/b11/core_b11.c /
 * core_b11b.c, decomp/native_agent/core_wr81.c, decomp/mccore_bnci.c, decomp/mccore_cc.c):
 *   bnci_write_to_disk @18009d930, bnci_bytes @18003a800, FUN_18007bc90 (the +0xc flag), bnci_wr_sos @180097170,
 *   bnci_wr_sof @180096f30, bnci_wr_1011 @18008e240, _1012 @18008e3d0, _1013 @18008e540, _1014 @18008eb40, _1016 @18008ed40,
 *   _1017 @18008f1c0, _1025 @18008f9a0, _1027 @18008fad0, _1028 @18008fd30, _1029 @1800900f0, _1020 @18008f6a0,
 *   bnci_wr_tool @180098ca0, bnci_wr_views @180099bf0, _20800 @180090ba0, _1002 @18008d7c0, FUN_1800a0d70 (home),
 *   rotary_axis_op_param_to_bnci @1805ff0d0, bnci_wr_0 @18008d6b0, bnci_wr_lin @180094e50, bnci_wr_arc @1800917d0,
 *   bnci_wr_1004 @18008db90, bnci_wr_eos @180092820, cc_control_gcode_2 @18009dde0, cc_computer_gcode_2 @18009dce0,
 *   FUN_18011be20, FUN_1800a1280, op_is_* (core_wr.c), mcmill bnci_face @180097230 / FUN_1801e32a0 (gr_lin_mill: one line
 *   record per move).
 * "ours" marks glue that is not Mastercam's; [ND] marks a value written with a stand-in because its source is NOT DECODED
 * (counted in NciwStats.not_decoded, listed in nci_writer.md). */
#include "lathe_axis.h"
#include "nci_write.h"
#include "mcam_grp.h"
#include "toollib.h"
#include "feedspeed.h"
#include "mp/nci_ascii.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <unistd.h>
#include <ctype.h>
#include <time.h>

#define NB 0x370                                        /* sizeof(nci_bin) (the writers' memset) */

static int16_t I16(const uint8_t *b, int o) { int16_t v; memcpy(&v, b + o, 2); return v; }
static int32_t I32(const uint8_t *b, int o) { int32_t v; memcpy(&v, b + o, 4); return v; }
static double D(const uint8_t *b, int o) { double v; memcpy(&v, b + o, 8); return v; }
static void W16(uint8_t *b, int o, int16_t v) { memcpy(b + o, &v, 2); }
static void W32(uint8_t *b, int o, int32_t v) { memcpy(b + o, &v, 4); }
static void WD(uint8_t *b, int o, double v) { memcpy(b + o, &v, 8); }

/* ------------------------------------------------------------------------------------------------ op type tests (mccore) */
static int op_is_lathe(int op) { return (uint16_t)(op - 0x3c) <= 12 || (uint16_t)(op - 0xc9) <= 0x23; }     /* @1800c6060 (nci_ascii.c) */
static int op_is_wire(int op) { return (uint16_t)(op - 0x4a) <= 9; }                                          /* @1800c76c0 (nci_ascii.c) */
static int rec_flag(int op) { return op_is_lathe(op) ? 1 : op_is_wire(op) ? 2 : 0; }                         /* FUN_18007bc90 */
static int op_is_router(int op) { return op == 0x132; }                                                        /* @1800c6fe0 */
static int op_is_drill(int op) { return ((uint16_t)op <= 0x39 && ((0x380000010000004ULL >> (op & 0x3f)) & 1)) || op == 0x132; }   /* @1800c5e80 */
static int op_is_multiax(int c) {                                                                              /* @1800c6700 (nci_reverse.c) */
    switch (c) { case 0x1c: case 0x1d: case 0x2d: case 0x2e: case 0x30: case 0x31: case 0x6e: case 0x70: case 0x71: case 0x9a: return 1; }
    return 0;
}
static int op_is_msurf(int c) {                                                                                /* @1800c62b0 (nci_reverse.c) */
    switch (c) { case 5: case 6: case 7: case 8: case 9: case 10: case 0xb: case 0xc: case 0xd: case 0xe: case 0xf: case 0x1c:
    case 0x1d: case 0x27: case 0x28: case 0x29: case 0x2a: case 0x2b: case 0x2c: case 0x2d: case 0x2e: case 0x30: case 0x6b:
    case 0x6d: case 0x6e: case 0x70: case 0x71: case 0x83: case 0x84: return 1; }
    return 0;
}
static int op_is_xform(int c) { return c == 4 || c == 0x50 || c == 0x6c || c == 0x9a; }                       /* @1800c7700 */
static int op_is_no_refpt(int c) {                                                                             /* @1800c6970 (op_is_chook /
                                                                       op_is_solid_ctrl not ported: their opcodes are not made here) */
    switch (c) { case 4: case 0x11: case 0x14: case 0x2f: case 0x45: case 0x46: case 0x4d: case 0x50: case 0x51: case 0x52: case 0x67:
    case 0x6c: case 0x8b: case 0x9a: return 1; }
    return 0;
}
static int op_is_oldnci(int c) {                                                                               /* @1800c6dd0 (op_is_chook: not
                                                                       made here); 0 = the op's own views are written */
    if (op_is_msurf(c)) return 0;
    if (c >= 0x132) return c != 0x132;
    switch (c) {
    case 1: case 2: case 3: case 4: case 0x11: case 0x12: case 0x13: case 0x15: case 0x16: case 0x18: case 0x19: case 0x1a: case 0x1b:
    case 0x1c: case 0x1d: case 0x30: case 0x33: case 0x34: case 0x35: case 0x37: case 0x38: case 0x39: case 0x3c: case 0x3d: case 0x3e:
    case 0x3f: case 0x40: case 0x41: case 0x42: case 0x43: case 0x44: case 0x47: case 0x48: case 0x4a: case 0x4b: case 0x4c: case 0x4d:
    case 0x4e: case 0x4f: case 0x50: case 0x51: case 0x53: case 100: case 0x65: case 0x66: case 0x67: case 0x68: case 0x69: case 0x6a:
    case 0x6c: case 0x6e: case 0x6f: case 0x70: case 0x82: case 0x85: case 0x86: case 0x87: case 0x88: case 0x89: case 0x8a: case 0x8b:
    case 0x96: case 0x9a: case 0xc9: case 0xca: case 0xce: case 0xd0: case 0xd2: case 0xd3: case 0xd4: case 0xd6: case 0xd7: case 0xd8:
    case 0xd9: case 0xda: case 0xdb: case 0xdc: case 0xe0: case 0xe1: case 0xe6: case 0xe7: case 0xe8: case 0xe9: case 0xea: case 0xeb:
    case 0xec: return 0;
    }
    return 1;
}
static int op_is_contour(int c) { return c == 1 || c == 0x33 || c == 0x34 || c == 0x35 || c == 0x85; }        /* [ND] op_is_contour body not
                                                                       dumped: the contour family of nci_reverse.c op_is_subpgm case 1 */

/* ------------------------------------------------------------------------------------------------ bnci_bytes @18003a800 */
size_t nciw_bytes(int g) {
    switch ((int16_t)g) {
    case 0: case 1: case 0x3fb: case 20104: case 20109: case 20200: return 0x4a;
    case 2: case 3: case 0x3f6: case 0x3f9: case 0x404: case 20005: case 20006: case 20008: case 20502: return 0x62;
    case 4: case 0x388: case 0x3eb: return 0x32;
    case 0xb: case 0x53: case 900: case 0x38a: case 20106: return 0x72;
    case 0x50: case 0x3ec: return 0x1c;
    case 0x51: case 0xa06: case 20701: return 0xb2;
    case 0x52: case 0xa2a: case 0xaf5: case 0xaf6: case 0xaf7: case 0xaf8: return 0xba;
    case 100: case 0x9c4: return 0xd2;
    case -99: case -0x5f: case 200: case 0x385: case 20105: return 0x52;
    case -0x62: case -0x61: case -9: return 0x26;
    case -0x60: case -10: case -7: case -6: case -5: case -4: case 20100: return 0x3a;
    case -8: case 0xa8c: return 0x152;
    case -3: case 999: case 20009: return 0x22;
    case -2: case 0x389: return 0x2a;
    case 0xc9: case 0x386: case 0x403: case 20111: return 0x7a;
    case 2000: case 0x7d1: case 0x7d2: case 0x837: case 0x838: case 0x8ac: case 0xa8d: case 0xafc: case 0xb40: case 20108: return 0x8a;
    case 0x387: case 0x390: case 0x3f4: case 0x401: case 0x408: case 0x410: case 0x411: return 0x42;
    case 0x38f: case 0x3f3: case 0x405: case 0x407: case 20107: return 0x6a;
    case 0x393: case 0x394: return 0x94;
    case 0x399: case 0x39a: case 0x39d: return 0x1ca;
    case 0x39b: return 0x1d2;
    case 0x39c: return 0x1da;
    case 0x39e: return 0x272;
    case 0x3b6: return 0x5e;
    case 1000: case 0x3e9: case 0x3ea: case 0x8c0: case 20001: case 20002: case 20003: case 20020: case 20021: case 20103: case 20110:
    case 0x5015: return 0x92;
    case 0x3ed: case 0x3ee: case 0x3ef: case 0x402: case 0x412: case 0x413: case 0x41c: case 0x420: return 0x309;
    case 0x3f0: case 20010: case 20011: case 20012: case 20013: case 20014: case 20015: case 20016: case 20017: case 20018: case 20019: return 0x93;
    case 0x3f5: case 0xaf0: return 0x162;
    case 0x3f8: case 0x834: case 0x85c: case 0x884: case 0x9ce: case 0x9cf: case 0x9dd: case 0x9e2: case 0x9e3: case 0x9e4: case 0x9ec:
    case 0xa2b: case 0xa2c: case 0xa2d: case 0xa2e: case 0xa3c: case 20007: return 0x82;
    case 0x3fa: return 0xc2;
    case 0x3fc: return 0xea;
    case 0x41a: return 0x156;
    case 0x41b: case 0x41d: case 0x41f: case 0x4f4c: return 0x11f;
    case 0x833: case 0x899: case 0x89a: return 0x9e;
    case 0x836: case 0xa90: case 0xa91: case 0xb0e: case 0xb18: case 0xb19: case 0xb1a: case 0xb1b: case 0xb1c: case 0xb1d: case 0xb1e:
    case 0xb1f: case 0xb41: return 0x84;
    case 0x83e: case 20004: return 0xca;
    case 0x87a: case 0x89b: case 0x89d: case 0x89f: return 0x9c;
    case 0x898: return 0xaa;
    case 0x89c: return 0xae;
    case 0x89e: return 0xfa;
    case 0x8a0: case 0x8b2: return 0xa2;
    case 0x8ad: case 0x8ae: case 0x8af: case 0x8b3: return 0x86;
    case 0x8b0: return 0x96;
    case 0x9d1: case 0x9d2: case 0x9e5: case 0xa01: case 0xa28: return 0xda;
    case 0x9e0: case 0x9e1: case 0xa03: case 0xa0a: case 0xa0b: case 0xafb: return 0xe2;
    case 0x9ef: return 0xf2;
    case 0xa14: case 0xa19: case 0xa1a: return 0x10a;
    case 0xa34: case 0xa8b: case 0xaf1: return 0x7f;
    case 0xa8e: return 0x7e;
    case 0xa8f: return 0x372;
    case 0xafa: return 0x8e;
    case 0xb10: return 0x8c;
    case 0xb20: return 0xa6;
    case 0xb23: case 0xb24: return 0x85;
    case 0xb55: return 0x212;
    case 0xb56: return 0x21a;
    case 10000: return 0x44;
    case 20000: return 0x126;
    case 20101: case 20102: return 0x5a;
    case 20112: return 0x11d;
    case 20800: return 0x22;
    }
    if (g >= 0xb54 && g <= 0xb67) return 0x20e;                 /* 0xb54, 0xb57 .. 0xb67 (0xb55 / 0xb56 above) */
    return 0;
}

/* ------------------------------------------------------------------------------------------------ the part index (ours) */
typedef struct { const uint8_t *r; uint32_t n; int sub; int32_t id; } PRec;
struct NciwPart {
    uint8_t *d; size_t len;
    PRec *pr; int npr;
    const uint8_t **grp; int ngrp;                               /* op_group records (0x1ae0 each) of the sub 0xF arrays */
    McamPlaneInfo *pl; int npl;                                   /* the planes archive */
    const uint8_t **ent; int nent;                                /* every entity record (ent +0x20 = its eptr: get_ent_from_eptr) */
};
/* the op's TP records as the drill writers read them (the 2017 layout): a Mastercam 2018 part's 0x398-byte record (its fields from +0x98 on
   0x10 later, mcam_load.c mcam_tp_rec) narrowed into a copy - read in place before post-lnci-20, so a regenerated drill op of a 2018 part
   (Handbook BLOCK.mcam ops 4-6) took its points and heights 0x10 off (Z -1e20) */
static void tp_push(const uint8_t ***tps, int *ntp, const uint8_t *e, uint32_t n) {
    if (n == 0x398) { uint8_t *c = malloc(0x388); mcam_tp_rec(e, n, c); e = c; }
    else { uint8_t *c = malloc(0x388); memcpy(c, e, 0x388); e = c; }
    *tps = realloc(*tps, sizeof **tps * (size_t)(*ntp + 1)); (*tps)[(*ntp)++] = e;
}
static void tps_free(const uint8_t **tps, int ntp) { for (int i = 0; i < ntp; i++) free((void *)tps[i]); free(tps); }
const uint8_t *nciw_part_data(const NciwPart *P, size_t *n) { *n = P ? P->len : 0; return P ? P->d : NULL; }
NciwPart *nciw_part_load(const char *path) {
    NciwPart *P = calloc(1, sizeof *P);
    FILE *in = path && path[0] ? fopen(path, "rb") : NULL;
    if (!in) return P;
    fseek(in, 0, SEEK_END); long L = ftell(in); fseek(in, 0, SEEK_SET);
    if (L > 0) { P->d = malloc((size_t)L); P->len = fread(P->d, 1, (size_t)L, in); }
    fclose(in);
    if (mcam_part_newer(P->d, P->len)) { free(P->d); P->d = NULL; P->len = 0; return P; }   /* a newer release's part: not read (mcam_grp.h) */
    /* the record framing of nci_ascii.c part_index (mcam_load's): u32 length + record; 0x200 sub 0xF is followed by
       its op_group array, sub 0xE by the material table, 0x20000 (Parasolid) by its blob */
    const uint8_t *d = P->d; size_t len = P->len, off = 0; int cap = 0, gcap = 0;
    while (off + 4 <= len) {
        uint32_t n; memcpy(&n, d + off, 4);
        if (n == 0 || off + 4 + n > len) break;                   /* the binary NCI tail */
        const uint8_t *rec = d + off + 4;
        if (n >= 0x28) {
            if (P->nent % 256 == 0) P->ent = realloc(P->ent, (size_t)(P->nent + 256) * sizeof *P->ent);
            P->ent[P->nent++] = rec;
        }
        if (n >= 0x70 && I32(rec, 0) == 0x4000) {
            if (P->npr == cap) { cap = cap ? 2 * cap : 256; P->pr = realloc(P->pr, (size_t)cap * sizeof *P->pr); }
            P->pr[P->npr++] = (PRec){ rec, n, I32(rec, 0x2c), I32(rec, 0x34) };
            if (I32(rec, 0x2c) == 36 && rec[0x56] && !P->pl) {    /* MastercamPlanes (mcam_load.c) */
                P->pl = calloc(64, sizeof *P->pl);
                P->npl = mcam_planes_list(rec + 0x68, n - 0x68, P->pl, 64);
                if (P->npl < 0) P->npl = 0;
            }
        }
        off += 4 + n;
        if (n >= 0x6a && I32(rec, 0) == 0x200) {
            uint16_t sub; memcpy(&sub, rec + 0x68, 2);
            if (sub == 0xF && off + 4 <= len) {
                int ng = 0; size_t gl = mcam_grp_block(d + off, len - off, NULL, 0, &ng);   /* the records and their member entries (mcam_grp.h) */
                const uint8_t *gr[256];                                                    /* (the first 256 groups) */
                if (gl && ng > 0) { mcam_grp_block(d + off, len - off, gr, 256, &ng); if (ng > 256) ng = 256; } else ng = 0;
                for (int k = 0; k < ng; k++) {
                    if (P->ngrp == gcap) { gcap = gcap ? 2 * gcap : 16; P->grp = realloc(P->grp, (size_t)gcap * sizeof *P->grp); }
                    P->grp[P->ngrp++] = gr[k];
                }
                off = gl ? off + gl : len;
            } else if (sub == 0xE) {
                while (off + 0x28 <= len) {
                    int32_t id; uint64_t sz; memcpy(&id, d + off, 4); memcpy(&sz, d + off + 0x10, 8); off += 0x28;
                    if (id == 0) break;
                    if (sz > len - off) { off = len; break; }
                    off += sz;
                }
            }
        } else if (n >= 0x16c && I32(rec, 0) == 0x20000) {
            uint8_t ver = rec[0x49]; uint32_t xs; memcpy(&xs, rec + 0x168, 4);
            if (xs > len - off) break;
            off += xs + 4 + (ver > 0x1b ? 0x100 : 0x40) + 1 + 1 + 4 + 4 + 8;
            if (off + 4 > len) break;
            uint32_t cnt; memcpy(&cnt, d + off, 4); off += 4;
            for (uint32_t i = 0; i < cnt && off + 8 <= len; i++) { uint32_t z; memcpy(&z, d + off + 4, 4); if (8 + (size_t)z > len - off) { off = len; break; } off += 8 + z; }
        }
    }
    return P;
}
void nciw_part_free(NciwPart *P) { if (!P) return; free(P->d); free(P->pr); free(P->grp); free(P->pl); free(P->ent); free(P); }
static const PRec *prec(const NciwPart *P, int sub, int32_t id) {
    for (int i = 0; i < P->npr; i++) if (P->pr[i].sub == sub && P->pr[i].id == id) return &P->pr[i];
    return NULL;
}
const uint8_t *nciw_part_tl(const NciwPart *P, int32_t slot, uint32_t *n) {   /* TL_ID: ASSOC sub 3, slot +0x2cc (mcam_saveops.c) */
    for (int i = 0; i < P->npr; i++) if (P->pr[i].sub == 3 && P->pr[i].n >= 0x2d0 && I32(P->pr[i].r, 0x2cc) == slot) { *n = P->pr[i].n; return P->pr[i].r; }
    return NULL;
}
static const uint8_t *group_by_id(const NciwPart *P, int32_t id) {             /* TpGrpList::GroupByID */
    for (int i = 0; i < P->ngrp; i++) if (I32(P->grp[i], 0) == id) return P->grp[i];
    return NULL;
}
void nciw_part_group_name(const NciwPart *P, int32_t id, char *out, size_t n) {
    if (!n) return; out[0] = 0;
    const uint8_t *g = P ? group_by_id(P, id) : NULL;
    if (g) { size_t k = 0; while (k + 1 < n && k < 0x104 && g[4 + k]) { out[k] = (char)g[4 + k]; k++; } out[k] = 0; }
}
/* OMgetGrpMachineGroup: the group's machine group = the root of its +0x10c parent chain (mcam_saveops.c "a nested toolpath
   group's root: follow the parents"; formats/mcam_write.md 2) */
static const uint8_t *machine_group_of(const NciwPart *P, int32_t id) {
    const uint8_t *g = group_by_id(P, id);
    for (int hop = 0; g && I32(g, 0x10c) != 0 && hop < 16; hop++) { const uint8_t *u = group_by_id(P, I32(g, 0x10c)); if (!u) break; g = u; }
    return g;
}
static const McamPlaneInfo *plane_by_id(const NciwPart *P, int id) {           /* GetPlanePtrByID(PlaneID(id, 2)) */
    for (int i = 0; i < P->npl; i++) if (P->pl[i].cls == 2 && P->pl[i].id == id && P->pl[i].is_plane) return &P->pl[i];
    return NULL;
}

/* ------------------------------------------------------------------------------------------------ writer state */
typedef struct {
    const NciwPart *P; const NciwOp *o; NciwBuf *out; NciwStats *st;
    const uint8_t *op; uint32_t opn;        /* operation = record + 0x68 */
    const uint8_t *tl; uint32_t tln;        /* the TL_ID record image */
    int32_t opid; int opcode;
    int rpm_ovr;                            /* Circle Mill: op +0x328 as FUN_180042070 left it at the op's block (Move.rpm4 of the first move), else 0 */
    int cfeed;                              /* ... and its feed: Move.dent 32 = op +0x1288 (circle feed), 64 = op +0x1298 (finish feed) */
    int in_finish;                          /* mcmill pock_in_finish while this block is written (Pocket finish sections, Move.sof 2) */
    int dyn_entry;                          /* mccore dynEntry while this block's 1002 is written (2D High Speed, Move.dent 4) */
    int fin_ovr;                            /* 2D High Speed finish passes (Move.dent 8 / 16 >> 3): the block written while the finish overrides hold op +0x328 /
                                               op +0x310 (formats/hst2d_finish_passes.md 6): 1 = rpm op +0x1458 when op +0x145d, 2 = feed op +0x1450 when op +0x145c */
    long sec0;                              /* op +0x80: the file position of the section's start (its -2, sos), -1 before it */
    double unroll_ang;                      /* bnci_drill local_2be0: unroll_x / unroll_y's previous angle (0 at the op's start) */
    MpSessViews *V;                         /* the rotary drill (FUN_1800698a0): the session's mcViews (find_view / world_to_view / view_to_world
                                               read it instead of the reserved views and the op's matrices); NULL elsewhere */
} W;
static void nd(W *w, const char *fmt, const char *what) {         /* ours: a stand-in value */
    w->st->not_decoded++;
    size_t L = strlen(w->st->note);
    if (L + strlen(what) + 4 < sizeof w->st->note && !strstr(w->st->note, what)) snprintf(w->st->note + L, sizeof w->st->note - L, fmt, L ? "; " : "", what);
}
#define ND(what) nd(w, "%s%s", what)
static uint8_t ob(const W *w, int off) { return off >= 0 && (uint32_t)off < w->opn ? w->op[off] : 0; }
static int16_t oh(const W *w, int off) { return off >= 0 && (uint32_t)off + 2 <= w->opn ? I16(w->op, off) : 0; }
static int32_t oi(const W *w, int off) { return off >= 0 && (uint32_t)off + 4 <= w->opn ? I32(w->op, off) : 0; }
static double od(const W *w, int off) { return off >= 0 && (uint32_t)off + 8 <= w->opn ? D(w->op, off) : 0; }
static void ocp(const W *w, uint8_t *r, int roff, int ooff, int n) {           /* memcpy(r + roff, op + ooff, n) */
    for (int i = 0; i < n; i++) r[roff + i] = ob(w, ooff + i);
}
static uint8_t tb(const W *w, int off) { return w->tl && off >= 0 && (uint32_t)off < w->tln ? w->tl[off] : 0; }
static void tcp(const W *w, uint8_t *r, int roff, int toff, int n) { for (int i = 0; i < n; i++) r[roff + i] = tb(w, toff + i); }
/* _mbsnbcpy_s(dst, size, src, count): at most count bytes of src (to its NUL), then a NUL (single-byte text) */
static void mbcpy(uint8_t *dst, const char *src, size_t count) { size_t n = 0; while (n < count && src[n]) { dst[n] = (uint8_t)src[n]; n++; } dst[n] = 0; }
static void mbcpy_op(const W *w, uint8_t *dst, int ooff, size_t count) {
    size_t n = 0; while (n < count && ob(w, ooff + (int)n)) { dst[n] = ob(w, ooff + (int)n); n++; } dst[n] = 0; }
static void mbcpy_tl(const W *w, uint8_t *dst, int toff, size_t count) {
    size_t n = 0; while (n < count && tb(w, toff + (int)n)) { dst[n] = tb(w, toff + (int)n); n++; } dst[n] = 0; }

static void rec0(W *w, uint8_t *r, int gcode) {                   /* memset(0x370), gcode, +4 op id (+0xc set by the caller) */
    memset(r, 0, NB); W16(r, 0, (int16_t)gcode); W32(r, 4, w->opid);
}
/* bnci_write_to_disk @18009d930: 1000 / 1001 -> 1002; +4 = cur_op when 0; +0x10 = file position, +0x14 = bnci_bytes; the u16
   (bytes - 2) and the first bytes - 2 bytes of the record */
static void put(W *w, uint8_t *r) {
    if ((uint16_t)(I16(r, 0) - 1000) < 2) W16(r, 0, 0x3ea);
    if (I32(r, 4) == 0) W32(r, 4, w->opid);
    size_t sz = nciw_bytes(I16(r, 0));
    if (!sz) { ND("a record of unknown size"); return; }
    NciwBuf *b = w->out;
    W32(r, 0x10, (int32_t)(w->o->base + (long)b->n)); W32(r, 0x14, (int32_t)sz);
    if (b->n + sz > b->cap) { b->cap = (b->n + sz) * 2 + 4096; b->b = realloc(b->b, b->cap); }
    uint16_t u = (uint16_t)(sz - 2); memcpy(b->b + b->n, &u, 2); memcpy(b->b + b->n + 2, r, sz - 2); b->n += sz;
    w->st->records++;
}

/* ------------------------------------------------------------------------------------------------ views (mastercam.dll) */
/* find_view_m(matrix, &vno, 1, &found): the view number of a matrix. Ours: the reserved views 1..8 (mcam_std_view) within
   1e-9; any other matrix: the op_view's stored number at VNO_OFF [ND: Mastercam's session view table / new view numbers] */
static int find_view(W *w, int moff, int vno_off) {
    double m[9]; for (int k = 0; k < 9; k++) m[k] = od(w, moff + 8 * k);
    if (w->V) return mp_session_views_find(w->V, m);              /* the session table (find_view_m create, mastercam 180337b10) */
    for (int v = 1; v <= 8; v++) {
        double s[9]; if (!mcam_std_view(v, s)) continue;
        int eq = 1; for (int k = 0; k < 9 && eq; k++) eq = fabs(s[k] - m[k]) < 1e-9;
        if (eq) return v;
    }
    ND("find_view_m of a view other than the reserved 1..8 (the op's stored view number)");
    return oh(w, vno_off);
}
/* world_to_view(p, vno): the view's rows . p; views < 2 (and 1 Top) the identity (core_ui/cui_stock.c, mastercam.dll
   world_to_view 0x180341b30) */
static void world_to_view(W *w, int vno, const double p[3], double out[3], int moff) {
    double m[9];
    if (vno < 2) { memcpy(out, p, 3 * sizeof *p); return; }
    if (w->V) mp_session_views_m(w->V, vno, m);                   /* mcViews[vno] (the identity past the table) */
    else if (!mcam_std_view(vno, m)) for (int k = 0; k < 9; k++) m[k] = od(w, moff + 8 * k);   /* [ND] a session view: the op's matrix */
    for (int i = 0; i < 3; i++) out[i] = m[3 * i] * p[0] + m[3 * i + 1] * p[1] + m[3 * i + 2] * p[2];
}
/* make_reals_0(double *, n) @mccore 18013ac10 (objdump 18013ac10-18013ac6a; the p_3d / matrix_33 overloads @18013ac00 / 18013abe0 jump to it with
   n 3 / 9): each value with 0 < |v| < 1e-9 (the double @0x180cf41e8) or |v| > 1e64 (@0x180d0d968) becomes +0; an exact zero (also -0) stays */
static void make_reals_n(double *p, int n) { for (int k = 0; k < n; k++) { double a = fabs(p[k]); if ((a < 1e-9 && a > 0) || a > 1e64) p[k] = 0; } }
static void make_reals_0(double *p) { make_reals_n(p, 3); }

/* ------------------------------------------------------------------------------------------------ the section start */
static void wr_1011(W *w) {                                         /* @18008e240 */
    uint8_t r[NB]; rec0(w, r, 0x3f3); W32(r, 8, w->opid);
    if (!ob(w, 0x780)) {                                            /* CMiscInit::InitToPostText (reals = post text entries 12-21) */
        for (int i = 0; i < 10; i++) WD(r, 0x18 + 8 * i, 0);       /* cam_postvals.c pv_misc_value: 0 for 12-21 */
    } else ocp(w, r, 0x18, 0x7b0, 80);
    put(w, r);
}
static void wr_1012(W *w, double (*misc)(int)) {                   /* @18008e3d0 */
    uint8_t r[NB]; rec0(w, r, 0x3f4); W32(r, 8, w->opid);
    if (!ob(w, 0x780)) { for (int i = 0; i < 10; i++) W32(r, 0x18 + 4 * i, (int32_t)misc(i + 1)); }   /* InitToPostText ints 1-10 */
    else ocp(w, r, 0x18, 0x784, 40);
    put(w, r);
}
static int16_t cc_control_gcode(int16_t type, int dir) {           /* cc_control_gcode_2 @18009dde0 */
    if ((uint16_t)(type - 1) < 2) return dir == 0 ? 0x29 : 0x2a;
    if (type != 3) return 0;
    return dir != 0 ? 0x29 : 0x2a;
}
static int16_t cc_computer_gcode(int16_t type, int dir) {          /* cc_computer_gcode_2 @18009dce0 */
    if ((type & 0xfffc) == 0 && type != 1) return dir == 0 ? 0x29 : 0x2a;
    return 0;
}
static int op_is_point(int c) {                                     /* @1800c6f80 (decomp/mccore_toolfilt.c) */
    unsigned u = (unsigned)(c - 100);
    return op_is_drill(c) || c == 0x12 || (u <= 0xd && ((0x2041u >> (u & 0x1f)) & 1));
}
/* op_is_tip_comp @1800c7380 (decomp/mccore_op_is_tip_comp.c): the op's tip-comp byte; op 0x13 / op_is_point ones not listed
   before them (and every 'old NCI' type) point at the static comp_to_tip = 1 */
static int tip_comp(W *w) {
    int c = w->opcode;
    if (op_is_msurf(c)) return ob(w, c == 0x84 ? 0x290 : 0x11d1);
    if (op_is_oldnci(c)) return 1;
    if (op_is_drill(c)) return ob(w, 0x1200);
    if (op_is_contour(c) || c == 0x82 || c == 3) return ob(w, 0x11c9);
    if ((uint16_t)(c - 0x66) < 0x21 && ((0x100000019ULL >> ((c - 0x66) & 0x3f)) & 1)) return ob(w, 0x290);
    if (c == 0x12) return ob(w, 0x11d0);
    if (c == 0x13 || op_is_point(c)) return 1;
    if (c == 0x15) return ob(w, 0x121a);
    if (c == 0x16) return ob(w, 0x1210);
    if (c == 0x1b || c == 0x19 || c == 0x1a) return ob(w, 0x11d8);
    if (c == 0x18) return ob(w, 0x11d0);
    if (c == 0x65 || c == 0x96) return ob(w, 0x290);
    if (c == 0x87) return ob(w, 0x11c9);
    return -1;                                                      /* NULL (op_is_chook ops: not made here) */
}
static void wr_1013(W *w, int16_t fn_a1ea0) {                       /* @18008e540 */
    uint8_t r[NB]; rec0(w, r, 0x3f5); W32(r, 8, w->opid);
    int tc = tip_comp(w); W16(r, 0x30, (int16_t)(tc == 1));
    if (op_is_oldnci(w->opcode)) ND("1013 of an 'old NCI' operation type (FUN_1800a5a90)");
    W16(r, 0x18, w->opcode == 3 && !w->in_finish ? 0 : cc_control_gcode(oh(w, 0x568), ob(w, 0x56a)));   /* pocket: 0 unless pock_in_finish (l.6932) */
    ocp(w, r, 0x20, 0x2e8, 16);
    /* the tool library path op +0x3ae (FUN_1800db520 fills an empty one / a missing file - NOT DECODED: kept); "" -> "NONE" */
    char lib[0x106]; size_t n = 0; while (n < 0x105 && ob(w, 0x3ae + (int)n)) { lib[n] = (char)ob(w, 0x3ae + (int)n); n++; } lib[n] = 0;
    if (!lib[0]) { ND("1013 tool library path (FUN_1800db520)"); snprintf(lib, sizeof lib, "NONE"); }
    mbcpy(r + 0x52, lib, 0x101);
    W32(r, 0x154, oi(w, 0x550));
    uint8_t b = ob(w, 0x54c); r[0x158] = b > 3 ? 0 : b;
    int v = find_view(w, 0x578, 0x572);
    W16(r, 0x32, (int16_t)v);
    double org[3] = { od(w, 0x5c0), od(w, 0x5c8), od(w, 0x5d0) }, ov[3]; world_to_view(w, v, org, ov, 0x578);
    WD(r, 0x38, ov[0]); WD(r, 0x40, ov[1]); WD(r, 0x48, ov[2]);
    W16(r, 0x50, fn_a1ea0);
    put(w, r);
}
static void wr_m33(W *w, int gcode, int moff) {                    /* 1014 @18008eb40 (Tplane +0x578) / 1017 @18008f1c0 (Cplane +0x628) */
    uint8_t r[NB]; rec0(w, r, gcode); W32(r, 8, w->opid);
    if (op_is_oldnci(w->opcode)) ND("1014 / 1017 of an 'old NCI' operation type (the active view)");
    if (gcode == 0x3f9 && w->opcode == 3) moff = 0x578;             /* pocket: op +0x620 = op +0x570 (the Tplane view) first */
    ocp(w, r, 0x18, moff, 72);
    put(w, r);
}
/* TapPitchCalculate @18007e500 (decomp/nciw/core_wr.c l.4506-4614): 0 unless a drill-type op (op_is_drill, 0x40, 0x68, 0x88); the tool
   of slot op +0x544 in the internal tool system -> its assembly's main tool, RTDynamicCast to TlToolThreading (FUN_180077210, the type
   descriptor @0x1813281d0: not a threading tool = 0); +0x970 ThreadPitch in the program's units: IsMetric() and an inch tool x 25.4,
   inch and a metric tool / 25.4. (The lathe drills' branch, the insert's pitch, is not here: wr_l1016.)
   Ours: the tool system = the part's tools by slot (Tool.pitch: the TlMgr archive's +0x970, else TlToolThreading::SetOpToolInfo of the
   TL_ID, mcam_load.c), or the new tool's TL_ID record (tp_tool +4 type, +0x18 pitch, inch: threads per inch, +0x258 IsMetric). *KNOWN = 0
   when the tool is in neither (0 returned) */
static int op_taps(int op) { return op_is_drill(op) || op == 0x40 || op == 0x68 || op == 0x88; }
static double tap_pitch(W *w, int metric, int *known) {
    *known = 1;
    if (!op_taps(w->opcode)) return 0;
    const Tool *t = NULL;
    const McamFile *f = w->o->f;
    for (int i = 0; f && !w->o->tl && i < f->ntools; i++) if (f->tools[i].slot >= 0 && f->tools[i].slot == oi(w, 0x544)) { t = &f->tools[i]; break; }
    int type, met; double v;
    if (t) { type = t->type; met = t->is_metric != 0; v = t->pitch; }
    else if (w->tl && w->tln >= 0x68 + 0x259) {
        type = I16(w->tl, 0x6c); met = w->tl[0x68 + 0x258] != 0; v = D(w->tl, 0x80);
        if (!met && v > 1e-9) v = 1.0 / v;                            /* TlToolThreading::SetOpToolInfo (decomp/mccore_tooladd.c) */
    } else { *known = 0; return 0; }
    if (type != 4 && type != 5 && type != 24) return 0;               /* TlToolThreading: taps and thread mills (toollib_net.md 1) */
    if (!isfinite(v) || v <= 0) return 0;
    return metric && !met ? v * 25.4 : !metric && met ? v / 25.4 : v;
}
static void wr_1016(W *w, int metric) {                             /* @18008ed40 */
    uint8_t r[NB]; rec0(w, r, 0x3f8); W32(r, 8, w->opid);
    W32(r, 0x18, w->opid); W16(r, 0x1c, oh(w, 0x2e4)); W16(r, 0x1e, (int16_t)w->opcode);
    W16(r, 0x40, w->opcode == 3 && !w->in_finish ? 0 : cc_computer_gcode(oh(w, 0x568), ob(w, 0x56a)));   /* pocket: 0 unless pock_in_finish (core_wr.c l.962) */
    int32_t wo = oh(w, 0x602); if (wo < -1) wo = -1;                /* FUN_18011be20(&w, -1) */
    W16(r, 0x42, (int16_t)wo); W16(r, 0x44, (int16_t)(metric != 0)); W16(r, 0x46, oh(w, 0x332));
    W16(r, 0x48, ob(w, 0x541)); ocp(w, r, 0x50, 0x2f8, 8); W32(r, 0x58, oi(w, 0x53c)); W16(r, 0x5c, ob(w, 0x540));
    W32(r, 0x60, oi(w, 0x544)); W32(r, 0x64, 0); W16(r, 0x68, oh(w, 0x5d8)); W16(r, 0x6a, oh(w, 0xb90));
    int known; WD(r, 0x70, tap_pitch(w, metric, &known));
    if (!known) ND("1016 tap pitch (the op's tool is not in the part)");
    if (op_is_oldnci(w->opcode)) ND("1016 of an 'old NCI' operation type");
    int pock = w->opcode == 3;                                      /* op +0x620.. = op +0x570.. (the Tplane view) */
    int v = find_view(w, pock ? 0x578 : 0x628, pock ? 0x572 : 0x622);   /* ms_tp_type 0x2e (5-axis) uses op +0x6d8: not made here */
    W16(r, 0x20, (int16_t)v);
    double org[3] = { od(w, pock ? 0x5c0 : 0x670), od(w, pock ? 0x5c8 : 0x678), od(w, pock ? 0x5d0 : 0x680) }, ov[3];
    world_to_view(w, v, org, ov, pock ? 0x578 : 0x628);
    WD(r, 0x28, ov[0]); WD(r, 0x30, ov[1]); WD(r, 0x38, ov[2]);
    if (!op_is_xform(w->opcode)) { W32(r, 0x64, w->opid); W32(r, 0x78, w->opid); }
    put(w, r);
}
static void wr_1025(W *w) {                                         /* @18008f9a0 (bnci_wr_sof: op[0xae8], op + 0xaea) */
    uint8_t r[NB]; rec0(w, r, 0x401);
    if (ob(w, 0xae8)) ocp(w, r, 0x18, 0xaea, 40);
    put(w, r);
}
static void wr_1027(W *w) {                                         /* @18008fad0 */
    uint8_t r[NB]; rec0(w, r, 0x403); r[0xc] = (uint8_t)rec_flag(w->opcode); W32(r, 8, w->opid);
    if (op_is_oldnci(w->opcode)) ND("1027 of an 'old NCI' operation type");
    ocp(w, r, 0x18, 0x6d8, 72);
    int v = find_view(w, 0x6d8, 0x6d2);
    double org[3] = { od(w, 0x720), od(w, 0x728), od(w, 0x730) }, ov[3];
    world_to_view(w, v, org, ov, 0x6d8);
    WD(r, 0x60, ov[0]); WD(r, 0x68, ov[1]); WD(r, 0x70, ov[2]);
    put(w, r);
}
static void view_to_world(W *w, int vno, const double p[3], double out[3], int moff);
static void wr_1028(W *w) {                                         /* @18008fd30 (decomp/b11/core_b11b.c) */
    uint8_t r[NB]; rec0(w, r, 0x404); W32(r, 8, w->opid);
    if (oi(w, 0xa0)) ND("1028 / 1029 axis-combination component (get_assoc_ent_ent_idn 0x12)");
    double z[3] = { 0, 0, 1 }, d[3] = { 0, 0, 1 };                  /* local_7f88.. / local_7f70.. (1.0 defaults) */
    const PRec *h = oi(w, 0xb0) ? prec(w->P, 0x10, oi(w, 0xb0)) : NULL;   /* the head (op +0xb0, ASSOC 0x10): router Block Drill */
    if (oi(w, 0xb0) && !h) ND("1028 head record (op +0xb0) not in the part");
    if (h && h->n >= 0x190) {
        int kind = h->r[0xe1];
        W32(r, 0x18, kind);                                         /* local_7f90 lo = head +0xe1 */
        W32(r, 0x50, I32(h->r, 0x188));                             /* local_7f58 = head +0x188 */
        W16(r, 0x5c, h->r[0x18c]);                                  /* local_7f4c = head +0x18c (byte) */
        const PRec *L = I32(h->r, 0x168) > 0 ? prec(w->P, 0x11, I32(h->r, 0x168)) : NULL;   /* the first link (head +0x168) */
        if (I32(h->r, 0x168) > 0 && (!L || L->n < 0x160)) ND("1028 head's first link not in the part");
        if (L && L->n >= 0x160) {
            W32(r, 0x1c, I32(L->r, 0xe4));                          /* local_7f90 hi = link +0xe4 */
            double ct = cos(D(L->r, 0x148) * 0.01745329251994329), st = sqrt(1.0 - ct * ct);   /* tilt +0x148, rotation +0x140 */
            double cr = cos(D(L->r, 0x140) * 0.01745329251994329), sr = sin(D(L->r, 0x140) * 0.01745329251994329);
            d[0] = cr * st; d[1] = sr * st; d[2] = ct;
            if (kind == 3) {                                        /* view_to_world(.., GetActiveViewNo(1)): ours Top (RBD-1) */
                double t[3]; view_to_world(w, 1, d, t, 0x578); memcpy(d, t, sizeof t);
                view_to_world(w, 1, (double[3]){ 0, 0, 1 }, z, 0x578);
            }
            W32(r, 0x54, L->r[0x15b]);                              /* local_7f54 lo = link +0x15b (byte) */
        }
    }
    WD(r, 0x20, z[0]); WD(r, 0x28, z[1]); WD(r, 0x30, z[2]);
    WD(r, 0x38, d[0]); WD(r, 0x40, d[1]); WD(r, 0x48, d[2]);
    put(w, r);
}
static void wr_1029(W *w) {                                         /* @1800900f0 (decomp/b11/core_b11b.c) */
    uint8_t r[NB]; rec0(w, r, 0x405); W32(r, 8, w->opid);
    if (oi(w, 0xa0)) ND("1029 axis-combination shifts (get_assoc_ent_ent_idn 0x12 / 0xc)");
    const PRec *h = oi(w, 0xb0) ? prec(w->P, 0x10, oi(w, 0xb0)) : NULL;   /* the Block Drill head (op +0xb0) */
    if (h && h->n >= 0x16c && I32(h->r, 0x168) > 0) {               /* get_assoc_ent_ent_idn(0x10) ok and its first link > 0 */
        const PRec *L = prec(w->P, 0x11, I32(h->r, 0x168));
        if (!L || L->n < 0x108) ND("1029 head's first link not in the part (link fields 0)");
        memcpy(r + 0x30, h->r + 0xe8, 24);                          /* local_7f38.. = head +0xe8 (3 doubles) */
        if (L && L->n >= 0x108) memcpy(r + 0x48, L->r + 0xf0, 24);  /* local_7f20.. = link +0xf0 */
        memcpy(r + 0x60, h->r + 0x148, 2);                          /* local_7f08 = head +0x148 (short) */
        W16(r, 0x62, h->r[0xe3]);                                   /* local_7f06 = head +0xe3 (byte) */
    }
    put(w, r);
}
static void wr_1020(W *w) {                                         /* @18008f6a0 */
    uint8_t r[NB]; rec0(w, r, 0x3fc); W32(r, 8, w->opid);
    const uint8_t *g = group_by_id(w->P, oi(w, 0x554));            /* OMgetOpMachineGroup(op id): op +0x554 (record +0x5bc) */
    if (!g) { ND("1020 machine group not found (stock fields 0)"); }
    else { memcpy(r + 0x18, g + 0x1230, 48); memcpy(r + 0x48, g + 0x1690, 2); }
    double v[3] = { od(w, 0x978) - od(w, 0x960), od(w, 0x980) - od(w, 0x968), od(w, 0x988) - od(w, 0x970) };
    if (ob(w, 0x958) && (uint16_t)(oh(w, 0x95a) - 2) < 2 && fabs(v[0]) < 1e-12 && fabs(v[1]) < 1e-12 && fabs(v[2]) < 1e-12) {
        int16_t a = oh(w, 0x95c); if (a == 1) v[0] = 1; else if (a == 2) v[1] = 1; else if (a == 3) v[2] = 1; }
    WD(r, 0x50, v[0]); WD(r, 0x58, v[1]); WD(r, 0x60, v[2]);
    W32(r, 0x70, (int32_t)(int8_t)ob(w, 0x289));
    /* CCNCMachine::MaxToolSpindleRPM(op, NULL) @18006b850 (lathe_axis.c). Not printed: bnci_to_string takes the post-time value */
    int32_t rpm = 0; char why[220];
    if (w->o->f && la_op_tool_spindle_max(w->o->f, w->o->rec, w->o->recn, &rpm, why, sizeof why)) W32(r, 0x74, rpm); else ND("1020 MaxToolSpindleRPM");
    /* OMgetOpMaterialName: the machine group's material +0x11d0; TpMatList::MaterialByName [ND: the part's material table is
       not read - a non-empty name is taken as found]; none -> "NONE" */
    const uint8_t *mg = g;
    const char *mat = mg && mg[0x11d0] ? (const char *)mg + 0x11d0 : "NONE";
    char mb[0x52]; snprintf(mb, sizeof mb, "%.*s", 0x50, mat);
    mbcpy(r + 0x96, mb, 0x50);
    put(w, r);
}
static void wr_tool(W *w) {                                          /* bnci_wr_tool @180098ca0 (param_2 = op id) */
    /* T = the tool's ent image (the internal tool system's vtable +0x168 fill, ours: the part's TL_ID record of slot op +0x544);
       T +0x34 = its ent idn (+8 of the tool records) */
    uint8_t r[NB]; int32_t idn = w->tl && w->tln >= 0x38 ? I32(w->tl, 0x34) : 0;
    if (!w->tl) ND("the tool's TL_ID record (20001-20009 tool fields 0)");
    rec0(w, r, 20001); r[0xc] = (uint8_t)rec_flag(w->opcode); W32(r, 8, idn);   /* tool comment: op +0x336 */
    mbcpy_op(w, r + 0x18, 0x336, 0x77); put(w, r);
    rec0(w, r, 20002); r[0xc] = (uint8_t)rec_flag(w->opcode); W32(r, 8, idn);   /* mfg: T +0x340 */
    mbcpy_tl(w, r + 0x18, 0x340, 0x77); put(w, r);
    rec0(w, r, 20003); r[0xc] = (uint8_t)rec_flag(w->opcode); W32(r, 8, idn);   /* chuck: T +0x3b8 */
    mbcpy_tl(w, r + 0x18, 0x3b8, 0x77); put(w, r);
    rec0(w, r, 20004); r[0xc] = (uint8_t)rec_flag(w->opcode); W32(r, 8, idn);   /* tool info 1 */
    tcp(w, r, 0x18, 0x68, 4); tcp(w, r, 0x1c, 0x6c, 2); tcp(w, r, 0x1e, 0xbc, 2); tcp(w, r, 0x20, 0x6e, 2);
    tcp(w, r, 0x28, 0x70, 8); tcp(w, r, 0x30, 0x78, 8); tcp(w, r, 0x38, 0x80, 8); tcp(w, r, 0x40, 0x88, 8);
    tcp(w, r, 0x50, 0x98, 8); tcp(w, r, 0x58, 0xa0, 8); tcp(w, r, 0x60, 0xa8, 8); tcp(w, r, 0x68, 0xb0, 4); tcp(w, r, 0x6c, 0xb8, 2);
    tcp(w, r, 0x6e, 0xba, 2); tcp(w, r, 0x70, 0x4d8, 8); tcp(w, r, 0x78, 0x4e0, 8);
    ND("20004 / 20006 / 20007 tool-assembly fields (TlAssembly components, holders)");
    put(w, r);
    /* 20005 (a drill tool found in the tool system, Cnc::Tool::is_drill_tool(T +0x6c)) / 20006 (else) */
    int ttype = (int16_t)(tb(w, 0x6c) | tb(w, 0x6d) << 8);
    int drill = ttype >= 1 && ttype <= 9;                         /* [ND] is_drill_tool: the drill-family types 1..9 (tooltypes_mill.tsv) */
    rec0(w, r, drill ? 20005 : 20006); r[0xc] = (uint8_t)rec_flag(w->opcode); W32(r, 8, idn);
    tcp(w, r, 0x18, 0x438, 2); tcp(w, r, 0x20, 0x440, 8); tcp(w, r, 0x28, 0x448, 8); tcp(w, r, 0x30, 0x450, 8); tcp(w, r, 0x38, 0x458, 8);
    if (!drill) tcp(w, r, 0x40, 0x460, 8);
    tcp(w, r, 0x48, 0x468, 8); tcp(w, r, 0x50, 0x470, 8);
    if (drill) tcp(w, r, 0x58, 0x478, 8);
    put(w, r);
    rec0(w, r, 20007); r[0xc] = (uint8_t)rec_flag(w->opcode); W32(r, 8, idn);   /* tool info 3 */
    for (int k = 0; k < 7; k++) tcp(w, r, 0x18 + 8 * k, 0x2f0 + 8 * k, 8);
    tcp(w, r, 0x50, 0x328, 2); W16(r, 0x68, (int16_t)(int8_t)tb(w, 0x2c0));
    put(w, r);
    rec0(w, r, 20008); r[0xc] = (uint8_t)rec_flag(w->opcode); W32(r, 8, oi(w, 0xa0));   /* head info 4 */
    if (oi(w, 0xa0)) ND("20008 head component (get_assoc_ent_ent_idn 0x10)");
    WD(r, 0x28, 1.0);
    put(w, r);
    rec0(w, r, 20009); W32(r, 8, idn);                              /* tool info 5: flag 0 */
    W32(r, 0x18, oi(w, 0x550)); r[0x1c] = ob(w, 0x54c);
    put(w, r);
    rec0(w, r, 20020); r[0xc] = (uint8_t)rec_flag(w->opcode); W32(r, 8, idn);   /* the main holder's name [ND: tool system] */
    put(w, r);
    rec0(w, r, 20021); r[0xc] = (uint8_t)rec_flag(w->opcode); W32(r, 8, idn);   /* the assembly's name [ND: tool system] */
    ND("20020 / 20021 holder and assembly names (TlAssembly)");
    put(w, r);
}
static void wr_views(W *w) {                                         /* bnci_wr_views @180099bf0: one buffer, stale bytes kept */
    uint8_t r[NB]; memset(r, 0, NB);
    r[0xc] = (uint8_t)rec_flag(w->opcode); W32(r, 4, w->opid); W32(r, 8, w->opid);
    static const int VOFF[3] = { 0x688, 0x5d8, 0x738 };             /* Cplane / Tplane / WCS plane ids */
    for (int k = 0; k < 3; k++) {
        const McamPlaneInfo *p = plane_by_id(w->P, oh(w, VOFF[k]));
        if (!p) p = plane_by_id(w->P, 1);
        if (!w->P->npl) ND("the part's planes archive (plane names)");
        if (!p || !p->b360) continue;
        W16(r, 0, (int16_t)(20010 + 2 * k)); mbcpy(r + 0x18, p->name, 0x78); put(w, r);
        W16(r, 0, (int16_t)(20011 + 2 * k)); mbcpy(r + 0x18, p->s358, 0x78); put(w, r);
    }
    const uint8_t *mg = machine_group_of(w->P, oi(w, 0x28c));
    if (mg) {
        const char *mat = (const char *)mg + 0x11d0;
        W16(r, 0, 20016); mbcpy(r + 0x18, mat, 0x78); put(w, r);
        /* the material's comment: TpMatList::MaterialByName(name) +0x50, else "". The part's list = its ASSOC sub 4 records (McamFile.mdrec,
           name at +0, the comment at +0x50; IndexByName = _mbsicmp: formats/lathe.md 11) */
        const char *cm = "";
        if (mat[0] && w->o->f) {
            const McamFile *f = w->o->f; char nm[0x51]; snprintf(nm, sizeof nm, "%.*s", 0x50, mat);
            for (int i = 0; i < f->nmdrec; i++) {
                if (f->mdrec[i].sub != 4 || f->mdrec[i].n < 0xa0) continue;
                char b[0x51]; snprintf(b, sizeof b, "%.*s", 0x50, (const char *)f->mdrec[i].body);
                if (!strcasecmp(b, nm)) { cm = (const char *)f->mdrec[i].body + 0x50; break; }
            }
        } else if (mat[0]) ND("20017 material comment (no part loaded: the material table)");
        { char c[0x51]; snprintf(c, sizeof c, "%.*s", 0x50, cm); W16(r, 0, 20017); mbcpy(r + 0x18, c, 0x78); put(w, r); }
        memset(r, 0, NB); W16(r, 0, 20018); r[0xc] = (uint8_t)rec_flag(w->opcode); W32(r, 4, w->opid);   /* +8 not set again: 0 */
        const uint8_t *g = group_by_id(w->P, oi(w, 0x28c));
        char t[0x400] = "";
        if (g) { snprintf(t, sizeof t, "%.*s", 0x100, (const char *)g + 4);
                 if (g[0x980]) { size_t L = strlen(t); snprintf(t + L, sizeof t - L, ": %.*s", 0x300, (const char *)g + 0x980); } }   /* ": " @0x180cff780 */
        mbcpy(r + 0x18, t, 0x78); put(w, r);
        W16(r, 0, 20019); mbcpy(r + 0x18, "", 0x27); put(w, r);     /* op_is_wire: DAT_1813106d0; else "" */
    }
}
static void wr_20800(W *w) {                                         /* @180090ba0 */
    uint8_t r[NB]; rec0(w, r, 20800); r[0xc] = (uint8_t)rec_flag(w->opcode); W32(r, 8, w->opid);
    double v = 0; int c = w->opcode;                                /* FUN_1800a1280 */
    if (c == 0x1d || c == 0x6f) v = od(w, 0x14a0); else if (c == 0x2d || c == 0x70) v = od(w, 0x1518); else if (c == 0x2e) v = od(w, 0x1570);
    else if (c == 0x30) v = od(w, 0x14f0); else if (c == 0x6e) v = od(w, 0x1638); else if (c == 0x71) v = od(w, 0x1440);
    WD(r, 0x18, v);
    put(w, r);
}
static void wr_1002(W *w, const double first[3]) {                  /* @18008d7c0 */
    uint8_t r[NB]; rec0(w, r, 0x3ea); W32(r, 8, w->opid);
    W32(r, 0x18, oi(w, 0xf8)); W32(r, 0x1c, oi(w, 0xfc)); W32(r, 0x20, oi(w, 0x100)); W32(r, 0x24, oi(w, 0x2e0));
    W32(r, 0x28, oi(w, 0x308)); W32(r, 0x2c, oi(w, 0x30c));
    /* +0x30: view_to_plane(Cplane view, Tplane view) when the views differ (or its result >= 0) [ND: view_to_plane; equal views -> 0] */
    int tv = find_view(w, 0x578, 0x572), cv = find_view(w, 0x628, 0x622);
    if (tv != cv) ND("1002 plane of a Cplane other than the Tplane (view_to_plane)");
    W16(r, 0x30, 0);
    /* +0x38 (decomp/nciw/core_wr.c l.7696-7705): op +0x1630 (record 0x1698 Ramp spindle speed) for opcode 0x86 with op[0x11c0] == 0 (style 0, Dynamic
       Mill), dynEntry and op[0x1654] (record 0x16bc entry feeds / speeds); dynEntry = FUN_180045770's -10 before the pass's first record (Move.dent 4,
       cam2d_dyn.c; formats/hst2d_entry_decode.md 3.1). Opcode 0x84 with dynEntry and op[0x1682]: op +0x1510 - its -10 is not written here [ND] */
    if (w->opcode == 0x84 && ob(w, 0x1654) == 1 && ob(w, 0x1682)) ND("1002 rpm of an opcode 0x84 op with an entry spindle speed (dynEntry)");
    if (w->opcode == 0x86 && ob(w, 0x11c0) == 0 && w->dyn_entry && ob(w, 0x1654)) W32(r, 0x38, oi(w, 0x1630));
    /* the finish passes' blocks (Move.dent 8 / 16): FUN_180045770 (decomp/mcmill_all.c l.49907-49924) sets op +0x310 = ctour_prm +0x230 (op +0x1450)
       with +0x23c (op +0x145c) and op +0x328 = ctour_prm +0x238 (op +0x1458) with +0x23d (op +0x145d) for a finish ctour (marker +0x33) before its
       wr_sof; Blend Mill's FUN_1800349c0 l.37768-37776 the rpm only, before its finish block's wr_sof */
    else if ((w->fin_ovr & 1) && ob(w, 0x145d)) W32(r, 0x38, oi(w, 0x1458));
    else if ((w->fin_ovr & 1) && w->opcode == 0x6a) W32(r, 0x38, oi(w, 0x1230));   /* Helix Bore's finish pass: FUN_180143fb0 l.228279-228284 puts it in op +0x328 */
    else W32(r, 0x38, w->rpm_ovr ? w->rpm_ovr : oi(w, 0x328));
    if ((w->fin_ovr & 2) && ob(w, 0x145c)) ocp(w, r, 0x40, 0x1450, 8); else ocp(w, r, 0x40, w->cfeed & 64 ? 0x1298 : w->cfeed & 32 ? 0x1288 : 0x310, 8);
    W16(r, 0x48, oh(w, 0x330));
    WD(r, 0x50, first[0]); WD(r, 0x58, first[1]); WD(r, 0x60, first[2]);
    /* FUN_1800a0d70 (mill, not a transform op): make_reals_0(world_to_view(home op +0x870 - Tplane origin op +0x5c0, view op +0x572)) */
    double h[3] = { od(w, 0x870) - od(w, 0x5c0), od(w, 0x878) - od(w, 0x5c8), od(w, 0x880) - od(w, 0x5d0) }, hv[3];
    world_to_view(w, oh(w, 0x572), h, hv, 0x578); make_reals_0(hv);
    WD(r, 0x68, hv[0]); WD(r, 0x70, hv[1]); WD(r, 0x78, hv[2]);
    int16_t ra = 0;                                                 /* rotary_axis_op_param_to_bnci(op + 0x958) */
    if (ob(w, 0x958)) {
        int16_t t = oh(w, 0x95a), ax = oh(w, 0x95c);
        if (t == 1) ra = oh(w, 0x99a) == 1 ? (oh(w, 0x998) == 1 ? 1 : -1) : (oh(w, 0x998) != 1 ? -2 : 2);
        else if (t == 2) ra = ax == 1 ? 0x15 : ax == 2 ? 0x16 : ax == 3 ? 0x17 : 0;
        else if (t == 3) ra = ax == 1 ? 0xb : ax == 2 ? 0xc : ax == 3 ? 0xd : 0;
    }
    W16(r, 0x80, ra);
    if (ob(w, 0x958) && oh(w, 0x95a) == 1) ocp(w, r, 0x88, 0x990, 8);
    r[0x35] = ob(w, 0xc1c);
    put(w, r);
}
/* bnci_wr_0 @18008d6b0 (ent NULL): the drill op's first rapid */
static void wr_0(W *w, const double p[3]) {
    uint8_t r[NB]; rec0(w, r, 0); WD(r, 0x20, p[0]); WD(r, 0x28, p[1]); WD(r, 0x30, p[2]); WD(r, 0x38, -2.0); put(w, r);
}

/* ------------------------------------------------------------------------------------------------ the block drill head (htl_list) */
/* mccore get_htl_list_ent_idn @18003be60 (decomp/nciw/core_wr.c l.4815-4990): from the op's head entity (op +0xb0, ASSOC sub 0x10:
   +0x168 the first link, +0x190 the diameter tolerance bnci_multi_drill keeps in DAT_18047afb0) along the links (ASSOC sub 0x11:
   +0x130 next, +0x138 the tool's ent idn, +0xe4 -> htl +0x6dc, +0xf0 -> htl +0x698, +0x108 the spindle offset -> htl +0x6b0); a link
   whose tool record (ASSOC sub 3) has the selection bit 1 off is skipped; a missing link / tool ends the list. htl +0 .. +0x697 = the
   tool (ent +0x68); htl +0x6c8 the running number of the tools that are not type 0x14 (the block itself). formats/router_blockdrill.md 1.3 */
typedef struct {
    const uint8_t *t;                                               /* the tool record image (tool = t + 0x68) */
    double off[3];                                                  /* htl +0x6b0 (link +0x108) */
    int16_t idx;                                                    /* htl +0x6c8 */
    int32_t e6dc;                                                   /* htl +0x6dc (link +0xe4) */
    int32_t v440;                                                   /* htl +0x440 (tool +0x440): bnci_multi_drill zeroes it when every entry has the first's */
} BdHtl;
static int16_t bh_type(const BdHtl *h) { return I16(h->t, 0x68 + 4); }
static double bh_dia(const BdHtl *h) { return D(h->t, 0x68 + 8); }
static int bd_htl(const NciwPart *P, int32_t head, BdHtl **out, double *dtol) {
    *out = NULL; if (dtol) *dtol = 0;
    if (!head) return 0;
    const PRec *h = prec(P, 0x10, head);
    if (!h || h->n < 0x198) return 0;
    if (dtol) *dtol = D(h->r, 0x190);
    int n = 0; int16_t seq = 0;
    for (int32_t link = I32(h->r, 0x168), hop = 0; link && hop < 4096; hop++) {
        const PRec *L = prec(P, 0x11, link);
        if (!L || L->n < 0x13c) break;
        const PRec *T = prec(P, 3, I32(L->r, 0x138));
        if (!T || T->n < 0x700) break;
        int32_t next = I32(L->r, 0x130);
        if ((I16(T->r, 4) & 1) && I32(T->r, 0) == 0x4000 && T->sub == 3) {   /* sel_bit_is_on(ent, 1), ASSOC sub 3 */
            *out = realloc(*out, sizeof **out * (size_t)(n + 1));
            BdHtl *e = &(*out)[n++]; memset(e, 0, sizeof *e);
            e->t = T->r;
            for (int k = 0; k < 3; k++) e->off[k] = D(L->r, 0x108 + 8 * k);
            e->e6dc = I32(L->r, 0xe4); e->v440 = I32(T->r, 0x68 + 0x440);
            if (bh_type(e) != 0x14) e->idx = seq++;
        }
        link = next;
    }
    return n;
}
/* _mbsnbcpy_s(dst, size, src, count) as the stored 20300 / 1013 records show it: the text, its NUL, then 0xFE to the buffer's end
   (measured: router.mcam_8 op 1 20300 +0x68 .. +0x11c) */
static void mbcpy_fe(uint8_t *dst, size_t size, const char *src, size_t count) {
    size_t n = 0; while (n < count && n + 1 < size && src[n]) { dst[n] = (uint8_t)src[n]; n++; }
    dst[n++] = 0; while (n < size) dst[n++] = 0xfe;
}
/* bnci_wr_20300 @180090a20 (decomp/nciw/core_wr.c l.1262-1305; bnci_wr_sof for op_is_router): when op +0xb0 > 0, "%f " (@0x180d00a4c,
   read from mccore.dll) of every head tool's diameter (htl +8) but type 0x14, in list order; +4 / +8 the op id */
static void wr_20300(W *w) {
    if (oi(w, 0xb0) <= 0) return;
    uint8_t r[NB]; memset(r, 0, NB); W16(r, 0, 0x4f4c); W32(r, 4, w->opid); W32(r, 8, w->opid);
    BdHtl *h = NULL; int n = bd_htl(w->P, oi(w, 0xb0), &h, NULL);
    char s[0x1000] = ""; size_t L = 0;
    for (int i = 0; i < n && L + 64 < sizeof s; i++) if (bh_type(&h[i]) != 0x14) L += (size_t)snprintf(s + L, sizeof s - L, "%f ", bh_dia(&h[i]));
    free(h);
    mbcpy_fe(r + 0x18, 0x105, s, 0x104);
    put(w, r);
}

/* FUN_1800a1ea0(opcode) @1800a1ea0 (decomp/nciw/core_misc.c): the byte table @0x1800a20f4 (opcode - 1, 0x132 entries, read from
   mccore.dll) through the switch's values; the opcodes not listed give 0 */
static int16_t fn_a1ea0(int op) {
    static const int16_t T[][2] = { {1,2},{2,3},{3,4},{4,15},{5,14},{6,14},{7,14},{8,14},{9,14},{10,14},{11,13},{12,13},{13,13},{14,13},
        {15,13},{18,2},{19,15},{21,5},{22,8},{23,2},{24,6},{25,7},{26,10},{27,9},{28,16},{29,17},{30,2},{31,2},{32,2},{33,2},{34,2},{35,2},
        {36,2},{37,3},{38,4},{39,13},{40,13},{41,13},{42,13},{43,13},{44,14},{45,13},{46,13},{48,18},{50,2},{51,2},{52,2},{53,2},{54,3},
        {55,3},{56,3},{57,3},{60,101},{61,102},{62,103},{63,104},{64,105},{65,106},{66,102},{67,102},{68,103},{71,101},{72,101},{80,15},
        {100,2},{102,19},{105,2},{106,2},{107,14},{108,15},{109,13},{110,20},{111,21},{112,22},{113,23},{130,2},{131,14},{132,13},{133,2},
        {134,2},{135,2},{150,25},{201,102},{202,101},{206,102},{208,103},{209,102},{210,101},{211,102},{212,103},{214,107},{215,108},
        {216,109},{217,110},{218,111},{219,112},{220,101},{224,101},{225,101},{226,114},{306,3} };
    for (size_t i = 0; i < sizeof T / sizeof T[0]; i++) if (T[i][0] == op) return T[i][1];
    return 0;
}
static void wr_4(W *w, double dwell, double rpm) {                  /* bnci_wr_4 @180090e30 (core_wr.c l.1463-1521) */
    uint8_t r[NB]; memset(r, 0, NB); W16(r, 0, 4); W32(r, 4, w->opid); r[0xc] = (uint8_t)rec_flag(w->opcode);
    WD(r, 0x18, dwell); WD(r, 0x20, rpm); put(w, r);
}
static double misc_default(int idx) { return idx == 1 ? 2 : 0; }   /* cam_postvals.c pv_misc_value (batch 11: the post text's "//2") */
/* wpt_to_op @1800a5950 (decomp/mccore_opview.c l.96-123): world_to_view(p - op +0x5c0, find_view_m(op +0x578)), make_reals_0 */
static void wpt_to_op(W *w, const double p[3], double out[3]) {
    int v = find_view(w, 0x578, 0x572);
    double d[3] = { p[0] - od(w, 0x5c0), p[1] - od(w, 0x5c8), p[2] - od(w, 0x5d0) };
    world_to_view(w, v, d, out, 0x578); make_reals_0(out);
}
/* DAT_1813755a4: set once, by the first bnci_wr_sof of the session, to the bytes from that op's section start to the end of its section
   start block (file position - op +0x80); mccore never resets it. Ours: the first sof of this process */
static long nciw_first_sof;
/* FUN_180096820(op, approach) (decomp/nciw/core_wr.c l.2554-2620, "bnci_wr_refpt"): the approach (op[0x150], point op +0x158, feed -3)
   or retract (op[0x292], point op +0x298, feed -4) reference point as a G0 record: +4 / +8 the op id, +0xc 0, the point wpt_to_op,
   +0x38 the feed field. Not for op_is_no_refpt / lathe ops (and the product bits 6, not here). The approach point only while the file
   position - op +0x80 <= bnci_bytes(0) + DAT_1813755a4 (op +0x80 >= 0): written by the op's first section start block, not by a
   later pass's */
static void wr_refpt(W *w, int approach) {
    if (op_is_no_refpt(w->opcode) || op_is_lathe(w->opcode)) return;
    if (!approach) { if (!ob(w, 0x292)) return; }
    else {
        if (!ob(w, 0x150)) return;
        if (w->sec0 >= 0) { long pos = (long)(w->o->base + (long)w->out->n); if ((long)nciw_bytes(0) + nciw_first_sof < pos - w->sec0) return; }
    }
    double p[3] = { od(w, approach ? 0x158 : 0x298), od(w, approach ? 0x160 : 0x2a0), od(w, approach ? 0x168 : 0x2a8) }, q[3];
    wpt_to_op(w, p, q);
    uint8_t r[NB]; memset(r, 0, NB); W32(r, 4, w->opid); W32(r, 8, w->opid);
    WD(r, 0x20, q[0]); WD(r, 0x28, q[1]); WD(r, 0x30, q[2]); WD(r, 0x38, approach ? -3.0 : -4.0);
    put(w, r);
}
static void sof(W *w, const double first[3]) {                     /* bnci_wr_sof @180096f30 */
    wr_1011(w); wr_1012(w, misc_default);
    wr_1013(w, fn_a1ea0(w->opcode));
    wr_m33(w, 0x3f6, 0x578); wr_1016(w, w->o->metric); wr_m33(w, 0x3f9, 0x628);
    wr_1025(w); wr_1027(w);
    if (!op_is_lathe(w->opcode) && !op_is_wire(w->opcode)) { wr_1028(w); wr_1029(w); }
    wr_1020(w);
    if (!op_is_lathe(w->opcode) && !op_is_wire(w->opcode)) wr_tool(w);
    wr_views(w);
    if (op_is_router(w->opcode)) wr_20300(w);
    wr_20800(w);
    wr_1002(w, first);
    if (op_is_drill(w->opcode) && !op_is_multiax(w->opcode) && !ob(w, 0x150)) wr_0(w, first);
    if (nciw_first_sof < 1 && w->sec0 >= 0) nciw_first_sof = (long)(w->o->base + (long)w->out->n) - w->sec0;   /* DAT_1813755a4 */
    if (!op_is_multiax(w->opcode)) wr_refpt(w, 1);   /* FUN_180096820(op, 1) (or msurf_use_old_rotary4ax with opcode 0x2e: multiaxis, not written here) */
}
/* ISCAR HEM (formats/iscar_hem.md 5): the engines write their NCI while the op holds the prm_hem feed / spindle speed (bnci_pock, bnci_face,
   bnci_slotmill, bnci_circmill, the 2D High Speed writers swap op +0x310 / +0x328 before and restore them after) - the record read here is
   a copy with the same swap (feedspeed.c hem_swap_record); one per thread, kept for the next op */
static _Thread_local uint8_t *hem_rec; static _Thread_local uint32_t hem_cap;
static void w_init(W *w, const NciwPart *P, const NciwOp *o, NciwBuf *out, NciwStats *st) {
    memset(w, 0, sizeof *w); w->P = P; w->o = o; w->out = out; w->st = st; w->sec0 = -1;
    w->op = o->rec && o->recn > 0x68 ? o->rec + 0x68 : NULL; w->opn = w->op ? o->recn - 0x68 : 0;
    if (w->op) {
        HemPrm h;
        if (hem_read(o->rec, o->recn, &h) && hem_override(&h)) {
            if (hem_cap < o->recn) { uint8_t *b = realloc(hem_rec, o->recn); if (b) { hem_rec = b; hem_cap = o->recn; } }
            if (hem_cap >= o->recn) { memcpy(hem_rec, o->rec, o->recn); hem_swap_record(hem_rec, o->recn); w->op = hem_rec + 0x68; }
        }
    }
    w->opid = w->op ? I32(w->op, 0) : 0; w->opcode = w->op ? (uint16_t)I16(w->op, 4) : 0;
    w->tl = o->tl; w->tln = o->tln;
    if (!w->tl && w->op) w->tl = nciw_part_tl(P, oi(w, 0x544), &w->tln);
}
static void sos(W *w) {                                             /* bnci_wr_sos @180097170 (+0x18 = 1: the section is valid) */
    w->sec0 = (long)(w->o->base + (long)w->out->n);                 /* op +0x80 */
    uint8_t r[NB]; memset(r, 0, NB);
    W16(r, 0, -2); r[0xc] = (uint8_t)rec_flag(w->opcode); W32(r, 4, w->opid); r[0x18] = 1; W32(r, 0x1c, w->opid);
    W16(r, 0x20, (int16_t)w->opcode); W32(r, 0x24, I32(w->o->rec, 0x30));
    put(w, r);
}
void nciw_sof(const NciwPart *P, const NciwOp *o, const double first[3], NciwBuf *out, NciwStats *st) {
    W w; w_init(&w, P, o, out, st); sos(&w); sof(&w, first);
}

/* ------------------------------------------------------------------------------------------------ drill (mcmill bnci_drill) */
/* Sources: mcmill bnci_drill @180067cf0 / bnci_drill_depth @1800694d0 / get_drill_direction @18006f650 / drill_view_to_op_view
   @18006d620 / tp_ent_is_control @1800799c0 (decomp/mcmill_all.c l.69483-70440, 73106, 74498, 81976); mccore bnci_wr_80 @1800910d0,
   bnci_wr_81 @1800911d0, bnci_wr_82 @1800914d0, bnci_wr_100 @18008df60, bnci_wr_lin @180094e50 (decomp/nciw/core_wr.c, core_misc.c),
   op_is_opid @1800c6f30 (decomp/ncidrill/core_opid.c). bnci_drill's ent offsets are the op's + 0x68 (written here as op offsets).
   The path ported: opcode 2 (Drill), points (tp kind 1) - from geometry or a bolt circle / grid (view-dependent) - with their own
   depths / feeds / retract / clearance / initial heights (tp +0xd8), canned text (tp +0xed: 1025) and manual entries (tp +0x163:
   1005 / 1006 / 1007 / 1026). Since post-lnci-23 also the rotary axis of type 1 (op +0x958 / +0x95a 1:
   unroll_x / unroll_y) and the subprogram records (+0x1298: 1018 / 1019), checked against mcmill.dll's bnci_drill by
   tools/tests/drill_dll_oracle.py. Since post-lnci-26 the rotary types 2 / 3 (drill_section_rot); post-lnci-27 points from another op
   (op_is_opid: +0x28b, the referenced sections' records walked beside the points: drill_ref_list). Refused (formats/nci_writer.md 7):
   other rotary types, points from another op with a rotary type 2 / 3, entities other than points, a view-dependent point with tp +0xec. */
#define DTOL (mc_systol.tol)                                        /* tol_exref (config 1000: McSysTol, mcam_load.h) */
static int dne(double a, double b) { return fabs(a - b) >= DTOL; }  /* the decompile's ABS(tol) < ABS(a - b) || == */
static int d_unset(double v, double s) { return fabs(v - s) < DTOL; }   /* ABS(v - s) <= tol && != tol */
static double d_ovr(double v, double dflt) { return v == 0.0 || v >= 1e38 || v <= -1e38 ? dflt : v; }   /* a point's own value */
static int32_t rec_idn(const uint8_t *e) { return I32(e, 0x34); }  /* ent +0x34 (the record's ent idn) */

static void wr_1018(W *w, const uint8_t *n) {                       /* bnci_wr_1018 @18008f440 */
    uint8_t r[NB]; rec0(w, r, 0x3fa); r[0xc] = (uint8_t)rec_flag(w->opcode); W32(r, 8, w->opid); memcpy(r + 0x18, n, 0xa8); put(w, r);
}
static void wr_1019(W *w, const uint8_t *n) {                       /* bnci_wr_1019 @18008f590 */
    uint8_t r[NB]; rec0(w, r, 0x3fb); r[0xc] = (uint8_t)rec_flag(w->opcode); W32(r, 8, w->opid); memcpy(r + 0x18, n, 0x14); put(w, r);
}
static void wr_80(W *w) {                                           /* bnci_wr_80: +8 the op's ent idn */
    uint8_t r[NB]; memset(r, 0, NB); W16(r, 0, 0x50); W32(r, 4, w->opid); W32(r, 8, rec_idn(w->o->rec)); put(w, r);
}
static void wr_82(W *w, const double *v) {                          /* bnci_wr_82: the 10 custom drill parameters */
    uint8_t r[NB]; memset(r, 0, NB); W16(r, 0, 0x52); W32(r, 4, w->opid); W32(r, 8, rec_idn(w->o->rec));
    for (int k = 0; k < 10; k++) WD(r, 0x18 + 8 * k, v ? v[k] : 0);
    put(w, r);
}
static void wr_rapid(W *w, const double p[3]) {                     /* bnci_wr_lin(0, ent, 0, -2.0, p, 0): +0xc FUN_18007bc90 */
    uint8_t r[NB]; memset(r, 0, NB); W32(r, 4, w->opid); r[0xc] = (uint8_t)rec_flag(w->opcode);
    WD(r, 0x20, p[0]); WD(r, 0x28, p[1]); WD(r, 0x30, p[2]); WD(r, 0x38, -2.0); put(w, r);
}
/* bnci_wr_1005 @18008dc90 (decomp/nciw/core_wr.c l.5250): one record of gcode G per line of TEXT (lines end at '\n' / '\r', a run
   of them is one break; the text's end gives the last, possibly empty, line): +4 / +8 op id, +0xc FUN_18007bc90(op +4) (objdump
   0x18008dd0b: ecx = op +4), the line at +0x18 (_mbsnbcpy_s, 0x2ee bytes at most). The record is cleared once before the loop:
   bytes of a longer earlier line stay after a shorter one's NUL (as the 20010-20019 buffer, section 3 of formats/nci_writer.md) */
static void wr_1005(W *w, int g, const uint8_t *text, size_t textn) {
    uint8_t r[NB]; memset(r, 0, NB); W16(r, 0, (int16_t)g); r[0xc] = (uint8_t)rec_flag(w->opcode); W32(r, 4, w->opid); W32(r, 8, w->opid);
    size_t k = 0; int end = 0;
    do {
        uint8_t line[0x2ef]; size_t n = 0;
        while (k < textn && text[k] != '\n' && text[k] != '\r' && text[k] && n < 0x2ee) line[n++] = text[k++];
        if (k >= textn || !text[k]) end = 1;
        else while (k < textn && (text[k] == '\n' || text[k] == '\r')) k++;
        memcpy(r + 0x18, line, n); r[0x18 + n] = 0;
        put(w, r);
    } while (!end);
}
/* FUN_18009d8a0 @18009d8a0 (decomp/nciw/core_misc.c l.196; its 5th argument is the stack byte the callers set: tp[0x2c6]): a
   point's manual entry tp +0x164 when tp[0x163]: position tp +0x2c4 0 / 2 -> 1005 (0x3ed; 1006 0x3ee with tp[0x2c6]), 1 -> 1007
   (0x3ef; 1026 0x402 with tp[0x2c6]), any other position -> 1005 */
static void pt_text(W *w, const uint8_t *tp) {
    if (!tp[0x163]) return;
    int16_t pos = I16(tp, 0x2c4); int g = 0x3ed;
    if (pos == 1) g = tp[0x2c6] ? 0x402 : 0x3ef;
    else if ((pos == 0 || pos == 2) && tp[0x2c6]) g = 0x3ee;
    wr_1005(w, g, tp + 0x164, 0x2c4 - 0x164);
}
/* bnci_wr_81 / bnci_wr_100 call FUN_18009d8a0 before their records when (u16)tp +0x2c4 < 2, after them when it is 2 */
static void pt_text_before(W *w, const uint8_t *tp) { if (tp[0x163] && (uint16_t)I16(tp, 0x2c4) < 2) pt_text(w, tp); }
static void pt_text_after(W *w, const uint8_t *tp) { if (tp[0x163] && I16(tp, 0x2c4) == 2) pt_text(w, tp); }
/* bnci_wr_1025(op, 1, tp + 0xee) @18008f9a0: a point's own canned text (bnci_drill: when tp[0xed], before its 81 / 100) */
static void wr_1025_pt(W *w, const uint8_t *tp) {
    uint8_t r[NB]; rec0(w, r, 0x401); memcpy(r + 0x18, tp + 0xee, 40); put(w, r);
}
/* bnci_wr_0(ent, 0, p, 0) @18008d6b0 with a tp entity: written only when ent +0x74 is 1, 2 or 4 ((v - 1) & ~3 == 0, v != 3);
   +4 cur_op, +8 ent +0x34, +0x20 p, +0x38 -2.0 (+0xc 0) */
static void wr_0_ent(W *w, const uint8_t *tp, const double p[3]) {
    int32_t v = I32(tp, 0x74);
    if (((uint32_t)(v - 1) & 0xfffffffcu) != 0 || v == 3) return;
    uint8_t r[NB]; rec0(w, r, 0); W32(r, 8, I32(tp, 0x34));
    WD(r, 0x20, p[0]); WD(r, 0x28, p[1]); WD(r, 0x30, p[2]); WD(r, 0x38, -2.0); put(w, r);
}
/* bnci_wr_81(ent, p, q, idn, B, R, top, pz, custom, tp +0x150, tp +0x158, tp +0x160, tp[0x162], tp[0x163], ..): 82 first, then 81 */
static void wr_81(W *w, const uint8_t *tp, const double p[3], const double q[3], double B, double R, double top, double pz, double dia) {
    double cust[10];
    if (ob(w, 0x1258)) for (int k = 0; k < 10; k++) cust[k] = od(w, 0x1208 + 8 * k);   /* ent[0x12c0] ? ent +0x1270 : zeros */
    pt_text_before(w, tp);                                          /* core_wr.c l.1680-1683 */
    wr_82(w, ob(w, 0x1258) ? cust : NULL);
    uint8_t r[NB]; memset(r, 0, NB); W16(r, 0, 0x51); W32(r, 4, w->opid); W32(r, 8, rec_idn(tp));
    W16(r, 0x18, oh(w, 0x11c0));                                    /* the cycle (ent +0x1228) */
    WD(r, 0x20, p[0]); WD(r, 0x28, p[1]); WD(r, 0x30, p[2]);
    double v158 = D(tp, 0x158), v150 = D(tp, 0x150);
    WD(r, 0x38, v158 <= -1e38 ? od(w, 0x11e8) : v158);             /* ent +0x1250 */
    WD(r, 0x40, v150 <= -1e38 || (v150 < DTOL && -DTOL < v150) ? od(w, 0x310) : v150);   /* the feed (ent +0x378) */
    ocp(w, r, 0x48, 0x11c8, 0x20);                                  /* ent +0x1230 .. +0x124f */
    WD(r, 0x68, B - pz); WD(r, 0x70, R - pz); WD(r, 0x78, top - pz);
    ocp(w, r, 0x80, 0x11f0, 8);                                     /* ent +0x1258 */
    WD(r, 0x88, q[0]); WD(r, 0x90, q[1]); WD(r, 0x98, q[2]);
    int16_t f = I16(tp, 0x160); W16(r, 0xa0, (int16_t)(f != -1 ? (f | 0x4001) : 0x4001));
    WD(r, 0xa8, dia);                                               /* param_18: bnci_drill 0, bnci_multi_drill the hole's diameter */
    put(w, r);
    pt_text_after(w, tp);                                           /* core_wr.c l.1717-1723 */
}
/* bnci_wr_100(ent, p, q, p.z, B, R, pz, tp +0x150, tp +0x158, tp +0x160, tp[0x162], tp[0x163], .., idn, last, top, Tplane matrix, 0) */
static void wr_100(W *w, const uint8_t *tp, const double p[3], const double q[3], double B, double R, double pz, int16_t last, double top, double dia) {
    pt_text_before(w, tp);                                          /* core_wr.c l.807-810 */
    uint8_t r[NB]; memset(r, 0, NB); W16(r, 0, 100); W32(r, 4, w->opid); W32(r, 8, rec_idn(tp));
    WD(r, 0x20, p[0]); WD(r, 0x28, p[1]); WD(r, 0x30, p[2]);
    WD(r, 0x38, B - pz); WD(r, 0x40, R - pz);
    double v158 = D(tp, 0x158), v150 = D(tp, 0x150);
    WD(r, 0x48, v158 <= -1e38 ? od(w, 0x11e8) : v158);
    WD(r, 0x50, v150 <= -1e38 ? od(w, 0x310) : v150);
    WD(r, 0x58, q[0]); WD(r, 0x60, q[1]); WD(r, 0x68, q[2]);
    int16_t f = I16(tp, 0x160), fl = tp[0x162] ? (int16_t)(last | 1) : last;
    if (f != -1) fl = (int16_t)(f | last);
    W16(r, 0x70, fl);
    WD(r, 0x78, top - pz);
    double m[9]; for (int k = 0; k < 9; k++) m[k] = od(w, 0x578 + 8 * k);   /* ent +0x5e0: the Tplane matrix */
    make_reals_n(m, 9);                                             /* make_reals_0(matrix_33 &) @18013abe0 */
    for (int k = 0; k < 9; k++) WD(r, 0x80 + 8 * k, m[k]);
    WD(r, 0xc8, dia);                                               /* the last real: bnci_drill 0, bnci_multi_drill the hole's diameter */
    put(w, r);
    pt_text_after(w, tp);                                           /* core_wr.c l.851-854 */
}
/* view_to_world(p, vno): the transpose of world_to_view (vno < 2: the identity) */
static void view_to_world(W *w, int vno, const double p[3], double out[3], int moff) {
    double m[9];
    if (vno < 2) { memcpy(out, p, 3 * sizeof *p); return; }
    if (w->V) mp_session_views_m(w->V, vno, m);                   /* mcViews[vno] (the identity past the table) */
    else if (!mcam_std_view(vno, m)) for (int k = 0; k < 9; k++) m[k] = od(w, moff + 8 * k);   /* [ND] a session view: the op's matrix */
    for (int i = 0; i < 3; i++) out[i] = m[i] * p[0] + m[3 + i] * p[1] + m[6 + i] * p[2];
}
/* tp_pt_is_viewdep(tp_point = tp + 0x98, 0) @18007a5e0 (decomp/mcmill_all.c l.82558): the point type char tp +0xb0 is 'B' (bolt
   circle) or 'G' (grid) and the short tp +0xe8 > 0 */
static int viewdep0(const uint8_t *tp) { return (tp[0xb0] == 'B' || tp[0xb0] == 'G') && I16(tp, 0xe8) > 0; }
/* tp_pt_is_viewdep(.., 1): tp +0xd0 (the source's eptr) 0 -> 0; get_ent_from_eptr fails -> the char test above; the source an ASSOC
   tp record (0x4000, sub 2) that tp_ent_is_control -> tp +0xe8 > 0; any other entity -> 0. Ours: get_ent_from_eptr = the part
   file's record whose ent +0x20 is the eptr. A source not in the file (a geometry entity made here, not saved yet) takes the char
   test as a missing one does: the save writes 'C' for every point made here (mcam_saveops.c), so 0 as Mastercam's geometry
   source. *amb is set when such a source meets a 'B' / 'G' point (the caller refuses) */
static int tp_kind_control(int16_t k) { return k == 2 || k == 3 || k == 5 || k == 6 || k == 0x16 || k == 0x17 || k == 0x29; }   /* tp_ent_is_control @1800799c0 */
static int viewdep1(W *w, const uint8_t *tp, int *amb) {
    int64_t e; memcpy(&e, tp + 0xd0, 8);
    if (!e) return 0;
    for (int i = 0; i < w->P->nent; i++) {
        const uint8_t *q = w->P->ent[i]; int64_t qe;
        memcpy(&qe, q + 0x20, 8);
        if (qe != e) continue;
        if (I32(q, 0) != 0x4000 || I32(q, 0x2c) != 2 || !tp_kind_control(I16(q, 0x90))) return 0;
        return I16(tp, 0xe8) > 0;
    }
    if (!w->o->tp) return viewdep0(tp);                             /* the part's own records: a missing source */
    if (viewdep0(tp)) *amb = 1;
    return 0;
}
/* the point in the Tplane (bnci_drill l.69757-69766, l.69825-69831): world = tp +0x98, a view-dependent point's view_to_world(tp +0x98,
   op +0x572); p = world_to_view(world - op +0x5c0, op +0x572) */
/* get_solid_arc_point(tp_entity, out, NULL) @180070a10 (decomp/mcmill_all.c l.75371-75486) and FUN_180066990 @180066990 (l.68484):
   only a kind 0x1c point (tp +0x90) whose op's parent (op +0xd0) is an op of opcode 0x68 or 0x88 ((opcode - 0x68) & 0xffdf == 0):
   0x88 -> view_to_world(tp +0x98, the short tp +0x302); 0x68 -> the same with Z = op +0x138 when op[0x140] is 0, else tp +0x2e8 when
   the parent's +0x11ec is 0 and the tool type op +0x2e4 != 2, else tp +0x2e0. Returns 1 (out = the world point) or 0 (not taken:
   the caller's tp +0x98 / view-dependent rule). -1: the view is a session view other than the op's (its matrix is not read here) */
static int parent_opcode(W *w, const uint8_t **rec) {
    int32_t id = oi(w, 0xd0); *rec = NULL;
    if (!id) return 0;
    for (int j = 0; j < w->P->npr; j++) if (w->P->pr[j].sub != 2 && w->P->pr[j].n > 0x1258 && I32(w->P->pr[j].r, 0x68) == id) {
        *rec = w->P->pr[j].r; return (uint16_t)I16(w->P->pr[j].r, 0x6c); }
    return 0;
}
static int solid_arc_point(W *w, const uint8_t *tp, double out[3]) {
    if (I16(tp, 0x90) != 0x1c) return 0;
    const uint8_t *par; int pc = parent_opcode(w, &par);
    if (((pc - 0x68) & 0xffdf) != 0 || !par) return 0;
    double p[3] = { D(tp, 0x98), D(tp, 0xa0), D(tp, 0xa8) };
    if (pc != 0x88) {                                               /* l.75461-75477 */
        p[2] = D(tp, 0x2e0);
        if (!ob(w, 0x140)) p[2] = od(w, 0x138);
        else if (!par[0x11ec + 0x68] && oh(w, 0x2e4) != 2) p[2] = D(tp, 0x2e8);
    }
    int v = I16(tp, 0x302); double m[9];
    if (v >= 2 && !mcam_std_view(v, m) && v != oh(w, 0x572)) return -1;
    view_to_world(w, v, p, out, 0x578);
    return 1;
}
/* mccore unroll_x @1805fd620 / unroll_y @1805fd8d0 (decomp/xform/mccore_roll.c l.392-620): the point in view VNO, its angle about the view's
   y (unroll_x: atan2(x, z)) or x axis (unroll_y: atan2(y, z)) less pi/2 (negated when NEG), taken within pi of *PREV (when *PREV < 1e38), then
   the unrolled coordinate (+-1 by DIR) x R x angle - R x ZERO, the other one kept, z = the distance from the axis - R; each coordinate |v| < 1e-12
   -> 0; back to world. R < 1e-12: the point as it is */
static void unroll_xy(W *w, int ax_y, const double p[3], double out[3], double R, int dir, double zero, int vno, double *prev, int neg) {
    if (!(1e-12 <= R)) { out[0] = p[0]; out[1] = p[1]; out[2] = p[2]; return; }
    double v[3]; world_to_view(w, vno, p, v, 0x578);
    double d = ax_y ? sqrt(v[1] * v[1] + v[2] * v[2]) : sqrt(v[2] * v[2] + v[0] * v[0]);
    double s = dir ? 1.0 : -1.0;
    double a = (ax_y ? atan2(v[1], v[2]) : atan2(v[0], v[2])) - 1.570796326794896;
    if (neg) a = -a;
    if (*prev < 1e+38) {
        for (; a - *prev < -3.141592653589793; a += 6.283185307179586) ;
        for (; 3.141592653589793 < a - *prev; a += -6.283185307179586) ;
    }
    *prev = a;
    double q[3];
    if (ax_y) { q[0] = v[0]; q[1] = s * R * a; } else { q[0] = s * R * a; q[1] = v[1]; }
    q[2] = d - R;
    for (int k = 0; k < 3; k++) if (fabs(q[k]) <= 1e-12 && fabs(q[k]) != 1e-12) q[k] = 0.0;
    if (ax_y) q[1] = q[1] - R * zero; else q[0] = q[0] - R * zero;
    view_to_world(w, vno, q, out, 0x578);
}
static void drill_pt(W *w, const uint8_t *tp, int vd, double out[3]) {
    double wp[3] = { D(tp, 0x98), D(tp, 0xa0), D(tp, 0xa8) };
    if (solid_arc_point(w, tp, wp) == 1) ;                          /* bnci_drill l.69757-69766 */
    else if (vd) { double v[3] = { wp[0], wp[1], wp[2] }; view_to_world(w, oh(w, 0x572), v, wp, 0x578); }
    /* l.69767-69820: rotary type 1 (op +0x958, +0x95a == 1) with unroll (+0x9a8): the point less the WCS origin (op +0x720 = the op_view at +0x6d0, +0x50) unrolled by
       unroll_x (+0x99a == 1) or unroll_y, radius +0x990 / 2, direction +0x998, zero angle +0x9a0 (CCNCMachine::FromMCExtensions 0: every
       machine definition here), the op's view +0x572, negated by +0xc1c; then the origin back. Without +0x9a8 only an MCExtensions machine
       (FUN_180274e20 / FUN_180276120) moves the point - not one of ours */
    if (ob(w, 0x958) && oh(w, 0x95a) == 1 && ob(w, 0x9a8)) {
        double q[3] = { wp[0] - od(w, 0x720), wp[1] - od(w, 0x728), wp[2] - od(w, 0x730) }, u[3];
        unroll_xy(w, oh(w, 0x99a) != 1, q, u, od(w, 0x990) * 0.5, ob(w, 0x998) != 0, od(w, 0x9a0), oh(w, 0x572), &w->unroll_ang, ob(w, 0xc1c) != 0);
        wp[0] = u[0] + od(w, 0x720); wp[1] = u[1] + od(w, 0x728); wp[2] = u[2] + od(w, 0x730);
    }
    double p[3] = { wp[0] - od(w, 0x5c0), wp[1] - od(w, 0x5c8), wp[2] - od(w, 0x5d0) };
    world_to_view(w, oh(w, 0x572), p, out, 0x578);
}
/* mccore tool_tip_length @1800a5440 (objdump 0x1800a54bc..0x1800a5501): D > tol and angle > tol: tan((90 - angle x 0.5) x K) x
   (D x 0.5), K = the double @0x180d018a8 = 0.01745329251994329 (one ulp under pi / 180: cam2d.c's
   cam_tool_tip_length uses pi / 180 - the depths differ in the last bit, CONTROL HORN.mcx-9 op 4) */
static double tip_length(double dia, double ang) {
    if (!(dia > DTOL) || !(ang > DTOL)) return 0;
    return tan((90.0 - ang * 0.5) * 0.01745329251994329) * (dia * 0.5);
}
/* bnci_drill_depth @1800694d0 (l.70302-70440; its top-of-stock argument is not read). Incremental (+0x140): + the point's z in the
   Tplane: world_to_view(tp +0x98 - op +0x5c0, op +0x572), a view-dependent point's tp +0xa8 as it is (l.70407-70421) */
static double drill_depth(W *w, const uint8_t *tp, int vd) {
    if (!d_unset(D(tp, 0xe0), 1e38)) return D(tp, 0xe0);            /* the point's own depth (tp_entity +0x78) */
    double z = od(w, 0x138);
    if (ob(w, 0x140)) {                                             /* incremental: from the point (get_solid_arc_point's or tp +0x98) */
        double wp[3] = { D(tp, 0x98), D(tp, 0xa0), D(tp, 0xa8) };
        solid_arc_point(w, tp, wp);
        /* l.70374-70404: rotary type 1 with unroll - the same unroll as the point's (drill_pt), its angle starting at 0 for each call (local_118) */
        if (ob(w, 0x958) && oh(w, 0x95a) == 1 && ob(w, 0x9a8)) {
            double q[3] = { wp[0] - od(w, 0x720), wp[1] - od(w, 0x728), wp[2] - od(w, 0x730) }, u[3], a0 = 0.0;
            unroll_xy(w, oh(w, 0x99a) != 1, q, u, od(w, 0x990) * 0.5, ob(w, 0x998) != 0, od(w, 0x9a0), oh(w, 0x572), &a0, ob(w, 0xc1c) != 0);
            wp[0] = u[0] + od(w, 0x720); wp[1] = u[1] + od(w, 0x728); wp[2] = u[2] + od(w, 0x730);
        }
        if (vd) z += wp[2];
        else {
            double p[3] = { wp[0] - od(w, 0x5c0), wp[1] - od(w, 0x5c8), wp[2] - od(w, 0x5d0) }, v[3];
            world_to_view(w, oh(w, 0x572), p, v, 0x578); z += v[2];
        }
    }
    double c = 0;
    if (ob(w, 0x1200)) {                                            /* tip comp: breakthrough, + the tip for drill tools but types 6-8 */
        int16_t tt = oh(w, 0x2e4);
        c = !tool_is_drill(tt) || (uint16_t)(tt - 6) < 3 ? od(w, 0x11f8) : tip_length(od(w, 0x2e8), od(w, 0x300)) + od(w, 0x11f8);
    }
    return z - c;
}
/* world_to_op(op, tp_entity, out) @1800a5690 (decomp/align/core_oplist.c l.4119): kinds 1 / 0x1b: a view-dependent point
   (tp_pt_is_viewdep(.., 0)) tp +0x98 - world_to_view(op +0x5c0, find_view_m(op +0x578)); else and kinds 2 / 3 wpt_to_op
   @1800a5950 (decomp/mccore_opview.c l.96): world_to_view(p - op +0x5c0, find_view_m(op +0x578)), make_reals_0. any other kind leaves OUT as it is ("unknown pt id"). find_view_m resets op +0x572 to the view it
   finds when that differs and is > 1: ours keeps the op's (find_view returns the stored number unless a reserved view matches) */
static void world_to_op(W *w, const uint8_t *tp, double out[3], int *nd) {
    int16_t k = I16(tp, 0x90);
    int v = find_view(w, 0x578, 0x572);
    if ((k == 1 || k == 0x1b) && viewdep0(tp)) {
        double o[3] = { od(w, 0x5c0), od(w, 0x5c8), od(w, 0x5d0) }, ov[3];
        world_to_view(w, v, o, ov, 0x578);
        for (int j = 0; j < 3; j++) out[j] = D(tp, 0x98 + 8 * j) - ov[j];
    } else if (k == 1 || k == 0x1b || k == 2 || k == 3) {
        double p[3] = { D(tp, 0x98) - od(w, 0x5c0), D(tp, 0xa0) - od(w, 0x5c8), D(tp, 0xa8) - od(w, 0x5d0) };
        world_to_view(w, v, p, out, 0x578); make_reals_0(out);
    } else if (k == 0x1c) {                                         /* l.4201-4212: tp +0x98 + world_to_view(op +0x5c0, the view) */
        double o[3] = { od(w, 0x5c0), od(w, 0x5c8), od(w, 0x5d0) }, ov[3];
        world_to_view(w, v, o, ov, 0x578);
        for (int j = 0; j < 3; j++) out[j] = D(tp, 0x98 + 8 * j) + ov[j];
        make_reals_0(out);
    } (void)nd;
}
/* ---- points from another operation (op_is_opid @mccore 1800c6f30: op +0x28b for a Drill; decomp/ncidrill/core_opid.c) */
/* TpOpList::OpByID: the op's record (OP_ID, record from byte 0) - the session's (w->o->f: Op.raw) or the part's */
static const uint8_t *op_rec_by_id(W *w, int32_t id, uint32_t *n, const Op **so) {
    *so = NULL;
    if (w->o->f) for (int j = 0; j < w->o->f->nops; j++) if (w->o->f->ops[j].id == id && w->o->f->ops[j].raw) {
        *so = &w->o->f->ops[j]; *n = w->o->f->ops[j].raw_n; return w->o->f->ops[j].raw; }
    for (int j = 0; j < w->P->npr; j++) if (w->P->pr[j].sub != 2 && w->P->pr[j].n >= 0x2938 && I32(w->P->pr[j].r, 0) == 0x4000 && I32(w->P->pr[j].r, 0x68) == id) {
        *n = w->P->pr[j].n; return w->P->pr[j].r; }
    return NULL;
}
/* bnci_drill_section(id, &list, &n) @mcmill 18006b510 (decomp/mcmill_all.c l.71566-71700): the referenced op's section read from its -2
   (bnci_read_sos @mccore 180087a10, decomp/xformop/xform_assoc.c: DatabaseRetrieve, the record's +0xe8 session file position (< 0: fails),
   a -2 with +0x1c == id and +0x18 != 0; else FUN_180085cc0 searches the file - NOT PORTED: refused) with bnci_read_from_disk @180087720 (decomp/mccore_bnci_io.c l.425: u16 n, n bytes
   into a zeroed 0x370 buffer, memcpy(rec, buf, buf +0x14) - the record buffer keeps the bytes past a shorter record - and +0x10 = the u16's
   position) up to the -3 or a failed read; every record from an 81 (0x51) up to the next 80 (0x50, not kept) appended (0x370 bytes each).
   A dirty op (op +0x94) is regenerated first (bnci_regenerate_op): ours takes the section rewritten here (Op.nci), else refuses. 1 ok, 0
   bnci_drill_section returns 0 (no section: *FAIL = 1, bnci_drill then frees the list twice - refused by the caller), -1 refused (ERR) */
static int drill_ref_section(W *w, int32_t id, const uint8_t *r, const Op *so, uint8_t **rl, int *nrl, int *fail, char *err, size_t errn) {
    const uint8_t *sec = NULL; size_t secn = 0, pos0 = 0; *fail = 0;
    if (so && so->nci) { sec = so->nci; secn = so->nci_n; }
    else {
        if ((so && so->regen) || r[0xfc]) { snprintf(err, errn, "drill points from operation %d, which is dirty: Mastercam regenerates it first (bnci_regenerate_op) - not here", id); return -1; }
        /* the stored record's +0xe8 is no position here: File > Open's FUN_1802cfb60 sets it to -1 (decomp/mccore_tooladd.c, formats/mcam_write.md
           4) and bnci_restore @180133f40 (decomp/mccore_bnci.c) gives it the -2's place in the session NCI file it copies the part's sections
           into (l.3878-3915 of the dump: the -2 / -3 positions, the op's records). So the op's section: the part's NCI tail (after the NCI_ID
           record, ASSOC sub 5) from its first -2 with +0x18 != 0 and +0x1c == the id (bnci_restore's search, l.1578-1585) - the session file's
           copy of it read in order (bnci_restore's main copy loop: NOT DECODED in full) */
        const uint8_t *d = w->P->d; size_t L = w->P->len, at = 0; int have = 0;
        for (int i = 0; i < w->P->npr && !have; i++) if (w->P->pr[i].sub == 5) { at = (size_t)(w->P->pr[i].r - d) + w->P->pr[i].n; have = 1; }
        int found = 0;
        while (have && at + 2 <= L) {
            uint16_t u; memcpy(&u, d + at, 2);
            if (!u || u > 0x6e0 || at + 2 + u > L) break;
            if (u >= 0x20 && I16(d + at + 2, 0) == -2 && d[at + 2 + 0x18] && I32(d + at + 2, 0x1c) == id) { found = 1; break; }
            at += 2 + (size_t)u;
        }
        if (!found) { *fail = 1; return 0; }                            /* bnci_read_sos fails: no section */
        sec = d + at; secn = L - at; pos0 = at;
    }
    uint8_t buf[NB]; memset(buf, 0, sizeof buf);
    size_t o = 0; int first = 1, on = 0;
    while (o + 2 <= secn) {
        uint16_t u; memcpy(&u, sec + o, 2);
        if (!u || u > 0x6e0 || o + 2 + u > secn) break;                 /* a failed read: the list so far */
        uint8_t t[NB]; memset(t, 0, sizeof t); memcpy(t, sec + o + 2, u < NB ? u : NB);
        uint32_t sz = (uint32_t)I32(t, 0x14); memcpy(buf, t, sz < NB ? sz : NB); W32(buf, 0x10, (int32_t)(pos0 + o));
        o += 2 + u;
        if (first) {                                                    /* bnci_read_sos: the op's -2 */
            first = 0;
            if (!(I32(buf, 0x1c) == id && buf[0x18] && I16(buf, 0) == -2)) { snprintf(err, errn, "drill points from operation %d: its section is not at its record's place (bnci_read_sos's search FUN_180085cc0 is NOT PORTED)", id); return -1; }   /* (a section rewritten here: Op.nci) */
            continue;
        }
        int16_t g = I16(buf, 0);
        if (g == -3) break;
        if (g == 0x51) on = 1;
        else if (g == 0x50) { on = 0; continue; }
        if (!on) continue;
        *rl = realloc(*rl, (size_t)(*nrl + 1) * NB); memcpy(*rl + (size_t)*nrl * NB, buf, NB); (*nrl)++;
    }
    if (first) { *fail = 1; return 0; }                                 /* no -2: bnci_read_sos fails */
    return 1;
}
/* bnci_drill l.69665-69712: tp_get_just_opid(op id, 1, 1, ..) @mccore 180037690 - the op's tp records of kind 0x17 (+0x90), their op ids
   (+0x98) without duplicates, in list order (an id whose op is missing stays listed on a Mill product) - then for each: OpByID must be a drill
   op (op_is_drill) else *ok = 0 (the writers after it set ok again: NOT DECODED, refused); a referenced op without its subprogram (op[0x1298] 0)
   is switched on (DatabaseRetrieve, +0x94 dirty, +0x1298 = 1, +0x1299 = subs_get_status(this op) == 2, rewrite_ent_assoc) and this write
   fails: Mastercam regenerates the referenced op and comes back (the caller's order: NOT DECODED, refused); else bnci_drill_section.
   1 the list (RL / NRL, possibly empty), 0 a section not found before any record (local_2c68 cleared), -1 refused (ERR) */
static int drill_ref_list(W *w, const uint8_t **tps, int ntp, uint8_t **rl, int *nrl, char *err, size_t errn) {
    int32_t ids[256]; int nid = 0;
    for (int i = 0; i < ntp; i++) {
        if (I16(tps[i], 0x90) != 0x17) continue;
        int32_t id = I32(tps[i], 0x98), dup = 0;
        for (int k = 0; k < nid; k++) dup |= ids[k] == id;              /* param_3: id_exists_in_array */
        if (!dup && nid < 256) ids[nid++] = id;
    }
    for (int k = 0; k < nid; k++) {
        uint32_t n = 0; const Op *so; const uint8_t *r = op_rec_by_id(w, ids[k], &n, &so);
        if (!r || !op_is_drill(I16(r, 0x6c))) { snprintf(err, errn, "drill points from operation %d, which is %s: bnci_drill sets *ok = 0 and writes on (NOT DECODED)", ids[k], r ? "not a drill operation" : "not in the part"); return -1; }
        if (!r[0x68 + 0x1298]) { snprintf(err, errn, "drill points from operation %d, which has no subprogram: Mastercam turns it on and regenerates it first (the caller's order is NOT DECODED)", ids[k]); return -1; }
        int fail = 0, q = drill_ref_section(w, ids[k], r, so, rl, nrl, &fail, err, errn);
        if (q < 0) return -1;
        if (fail) {                                                     /* l.69703-69707: local_2c68 = 0, free(list), break - the list freed again
                                                                           at the end (l.70300 on): harmless only when it is still NULL */
            if (*rl) { snprintf(err, errn, "drill points from operation %d, which has no NCI section: bnci_drill_section fails after another op's records (Mastercam frees the list twice)", ids[k]); return -1; }
            return 0;                                                   /* the points as a drill of its own (local_2c63 stays 1) */
        }
    }
    return 1;
}
static int drill_section_rot(W *w, const uint8_t **tps, int ntp, const int *use, char *err, size_t errn);
static int drill_section(W *w, char *err, size_t errn) {
    if (w->opcode != 2) { snprintf(err, errn, "drill operation type %d: only Drill (2) is ported (bnci_drill)", w->opcode); return 0; }
    /* bnci_drill l.69657-69673: op[0x958] with the rotary type +0x95a 2 / 3 (or FromMCExtensions with +0xc1d / +0xb98) -> FUN_1800698a0;
       type 1: unroll_x / unroll_y of every point (l.69767-69820) */
    const int rot = ob(w, 0x958) && (uint16_t)(oh(w, 0x95a) - 2) < 2;   /* FUN_1800698a0 (opcode 2 here, not 0x37; FromMCExtensions 0) */
    if (ob(w, 0x958) && oh(w, 0x95a) != 1 && !rot) { snprintf(err, errn, "drill with a rotary axis of type %d: NOT DECODED (get_drill_direction / "
        "drill_view_to_op_view's rotary views)", oh(w, 0x95a)); return 0; }
    if (rot && !w->o->f) { snprintf(err, errn, "drill with a rotary axis of type %d: the session's views are not known here (no part)", oh(w, 0x95a)); return 0; }
    /* op[0x1298] (ent +0x1300): the subprogram records. set_n1018(op, op +0x1299, -1) @mccore 1800a4a60 (decomp/xformop/wo.c l.3-45):
       subpgm_n1018 (0xa8 bytes) zeroed, +4 the op id, +0x1a = op +0x1299 != 0, +0x1c = -1 (bnci_drill's local_2bf0); +0xc counts the
       1018s. bnci_wr_1018 @18008f440: 0x3fa, +0xc FUN_18007bc90, +4 / +8 the op id, +0x18 .. +0xc0 = subpgm_n1018; bnci_wr_1019 @18008f590:
       0x3fb, the same header, +0x18 .. +0x2c = its first 0x14 bytes (decomp/nciw/core_wr.c l.1101-1257) */
    uint8_t n1018[0xa8]; memset(n1018, 0, sizeof n1018); W32(n1018, 4, w->opid); W16(n1018, 0x1a, ob(w, 0x1299) != 0); W16(n1018, 0x1c, -1);
    /* local_2c68 op_is_opid (+0x28b), local_2c63 (l.69666-69667: subprogram on, or points from another op), local_2c65 (a 1018 is open) */
    int c68 = ob(w, 0x28b) != 0; const int c63 = ob(w, 0x1298) != 0 || c68; int c65 = 0;
    if (c68 && rot) { snprintf(err, errn, "drill points from another operation with a rotary axis of type %d (FUN_1800698a0 l.70624-70675): NOT PORTED", oh(w, 0x95a)); return 0; }
    /* op[0x150] (ent +0x1b8): bnci_wr_sof's FUN_180096820 reference point (wpt_to_op of op +0x158) and bnci_drill's rapid at the first
       point when the clearance op +0x108 != 0 and <= its start height (l.69936-69942); ours: FUN_180096820's position test against the
       section start (op +0x80, DAT_1813755a4) is not decoded */
    /* ours (safety, 2026-12-11; Mastercam writes the 0 and posts a zero lead): a tapping cycle (op +0x11c0 = 3 Tap, 7 Rigid tapping) whose pitch is
       not known is not written - neither the 1016's tap pitch (+0x70) nor the threads the posts divide by (n_tap_thds$ = op +0x2f8) */
    if (oh(w, 0x11c0) == 3 || oh(w, 0x11c0) == 7) {
        int known; double tv = od(w, 0x2f8);
        if (!(tap_pitch(w, w->o->metric, &known) > 0) || !isfinite(tv) || !(tv > 0)) {
            snprintf(err, errn, "a tapping cycle and the tool has no thread pitch - the tap would break. Use a tap, or set the tool's pitch and regenerate"); return 0; }
        double rp = w->tl && w->tln >= 0x6e ? I16(w->tl, 0x6c) == 5 ? -1 : 1 : 0;
        if (rp && oi(w, 0x328) == 0) { snprintf(err, errn, "a tapping cycle with spindle speed 0"); return 0; }
        if (rp * oi(w, 0x328) < 0) { snprintf(err, errn, "a %s-hand tap with the spindle turning %s", rp < 0 ? "left" : "right", rp < 0 ? "clockwise (set a negative spindle speed)" : "counterclockwise"); return 0; }
    }
    /* the op's tp entities in list order: the save's (o->tp) or the part's records */
    const uint8_t **tps = NULL; int ntp = 0;
    if (w->o->tp) {
        for (uint32_t off = 0; off + 4 <= w->o->tpn; ) {
            uint32_t n = (uint32_t)I32(w->o->tp, (int)off); if (!n || off + 4 + n > w->o->tpn) break;
            const uint8_t *e = w->o->tp + off + 4;
            if (n >= 0x388 && I32(e, 0) == 0x4000 && I32(e, 0x2c) == 2 && I32(e, 0x68) == w->opid) { tp_push(&tps, &ntp, e, n); }
            off += 4 + n;
        }
    } else for (int i = 0; i < w->P->npr; i++) {
        const PRec *q = &w->P->pr[i];
        if (q->n >= 0x388 && q->sub == 2 && I32(q->r, 0x68) == w->opid) { tp_push(&tps, &ntp, q->r, q->n); }
    }
    int16_t last = -1;                                              /* local_2c24: the points (tp +0x90 == 1) - 1 */
    for (int i = 0; i < ntp; i++) if (I16(tps[i], 0x90) == 1) last++;
    /* which entities bnci_drill takes (l.69738-69742): not tp_ent_is_control and (tp_is_solid or not tp_pt_is_viewdep(.., 1) or
       !tp[0xec]). Kinds other than 1 (solid points 0x1b / solid arcs 0x1c: get_solid_arc_point @180070a10, tp_is_solid - mccore,
       not decompiled; lines / surfaces of the 5-axis drill) are refused */
    int *vd = calloc((size_t)(ntp ? ntp : 1), sizeof *vd), *use = calloc((size_t)(ntp ? ntp : 1), sizeof *use), npt = 0;
    for (int i = 0; i < ntp; i++) {
        int16_t k = I16(tps[i], 0x90);
        if (tp_kind_control(k)) continue;
        if (k == 0x1c && !rot) {   /* a feature-based drill point: solid_arc_point (get_solid_arc_point @180070a10; FUN_1800698a0 does not call it) */
            double tmp[3];
            if (solid_arc_point(w, tps[i], tmp) < 0) { snprintf(err, errn, "drill: a solid arc point in session view %d (not the op's Tplane): its matrix is not read here", I16(tps[i], 0x302)); goto refuse; }
        } else if (k != 1 && k != 0x1c) { snprintf(err, errn, "drill: a drill entity of kind %d (not a point) is NOT DECODED here", k); goto refuse; }
        int amb = 0;
        vd[i] = viewdep1(w, tps[i], &amb);
        if (amb) { snprintf(err, errn, "drill: a bolt circle / grid point (tp +0xb0) whose source entity is not in the part file: NOT DECODED"); goto refuse; }
        if (vd[i] && tps[i][0xec]) { snprintf(err, errn, "drill: a view-dependent point with tp +0xec set (tp_is_solid, mccore): NOT DECODED"); goto refuse; }
        use[i] = 1; npt++;
    }
    if (!npt) { snprintf(err, errn, "drill: no points"); goto refuse; }
    /* op_is_opid: tp_get_just_opid + bnci_drill_section of the referenced ops (l.69665-69712): the local_2c50 / local_2c60 record list */
    uint8_t *rl = NULL; int nrl = 0;
    if (c68) { int q = drill_ref_list(w, tps, ntp, &rl, &nrl, err, errn); if (q < 0) { free(rl); goto refuse; } if (!q) c68 = 0; }
    if (rot) {
        int ok = drill_section_rot(w, tps, ntp, use, err, errn);
        tps_free(tps, ntp); free(vd); free(use);
        return ok;
    }

    /* bnci_drill's loop (l.69734-70226). c28 local_2c28 (points since the last cycle restart), c54 local_2c54 (no point taken yet),
       c48 local_2c48 (sof written), c5a local_2c5a (the point's own initial height), up / down local_2c67 / local_2c64, b78
       local_2b78 (the tool's height before a change). A dVar35 (start height), B dVar3 (the tool's height), C dVar32 (clearance),
       R dVar8 (retract), top dVar9, pz dVar1; cur local_2c18, prev local_2b58, q local_2c40. drill_view_to_op_view (non-rotary: the
       same view) leaves the points as they are.
       Points from another op (c68): the referenced ops' records RL (NRL of them) walked beside the points - ir iVar27 (the last record
       taken, -1 at the start), i26 iVar26, i28 iVar28 (the record index the end reads); c5b local_2c5b (a 1018 of the list is open), c62
       local_2c62 (a 1019 of the list was taken), b10 bVar10 (the 81 taken was followed by a 1018 of the list). A cycle restarts where the
       list's does (its 1019 / 81 after the last record) and goes on (a 100) while a list 1018 is open (l.69970-69990); the 81 needs the
       list's 81 next, the 100 its 100 (else the loop stops: break, l.69924-69926 / 70143-70147); the 1018 / 1019 written are the list's
       records with +4 = this op's id (subpgm_n1018 +4) and the 1018's +0x14 = the list op's id (+0x1c's short), l.70160-70169 / 70182-70189.
       FAIL (LAB_1800692d4, *ok = 0): the end finds no record after the last (l.70236-70237) or a list 1018 closed by no list 1019 */
#define RG(k) I16(rl + (size_t)(k) * NB, 0)
#define RP(k) (rl + (size_t)(k) * NB)
    int c28 = 0, c54 = 1, c48 = 0, up = 0, down = 0, ndw = 0;
    int ir = -1, i26 = -1, i28 = -1, c5b = 0, c62 = 0, b10 = 0;
    double A = 0, B = 0, C = 0, b78 = 0;
    double cur[3] = { 0, 0, 0 }, prev[3], q[3] = { 0, 0, 0 };
    for (int i = 0; i < ntp; i++) {
        const uint8_t *tp = tps[i];
        i28 = ir;
        if (!use[i]) continue;
        c28++;
        const int cann = tp[0xed] != 0;                             /* local_2ba8 = tp[0xed] ? tp + 0xee : NULL */
        memcpy(prev, cur, sizeof prev);
        drill_pt(w, tp, vd[i], cur);
        double pz = cur[2];
        double top = od(w, 0x280); if (d_unset(top, -1e38)) top = 0;   /* ent +0x2e8 top of stock (+0x2f0 incremental) */
        if (ob(w, 0x288)) top += pz;
        double R = d_ovr(D(tp, 0x148), od(w, 0x128)); if (ob(w, 0x130)) R += top;   /* retract ent +0x190 (+0x198) */
        C = R;
        if (ob(w, 0x111)) { C = d_ovr(D(tp, 0x140), od(w, 0x108)); if (ob(w, 0x110)) C += top; }   /* clearance ent +0x170 (+0x178, on +0x179) */
        cur[2] = drill_depth(w, tp, vd[i]);
        int newc = 0, c5a = 0;
        if (d_unset(D(tp, 0xd8), -1e38)) {                          /* l.69860-69873 */
            A = R;
            if (ob(w, 0x111) && (!ob(w, 0x2b1) || c54)) A = C;      /* ent +0x319: clearance at the start / end only */
        } else { newc = 1; c5a = 1; A = D(tp, 0xd8); }             /* the point's own initial height */
        if (c28 == 1) { newc = 1; memcpy(prev, cur, sizeof prev); B = A; }
        else {                                                      /* l.69880-69899 */
            int ne = dne(B, A);
            if (ne) b78 = B;
            down = ne && A < B; up = ne && B <= A;
            newc = (newc || !ne) ? (c63 && tp[0x92]) : 1;           /* own height or the same height: local_2c63 && tp[0x92] (l.69900-69906) */
        }
        if (c68 && !newc && !(nrl - 1 <= ir || (RG(ir + 1) != 0x3fb && RG(ir + 1) != 0x51))) newc = 1;   /* l.69971-69976: the list restarts here */
        if (newc && c5b && ir < nrl - 1 && RG(ir + 1) != 0x3fb) { up = down = 0; A = B; newc = 0; }   /* l.69979-69985: a list 1018 open */
        if (!newc) {                                                /* LAB_1800686e3: the next point of the cycle */
            if (cann) wr_1025_pt(w, tp);
            int16_t lastf = last <= (int16_t)i ? (int16_t)-0x7ffe : 0;
            i26 = ir;
            if (c68) { i26 = ir + 1; if (nrl <= i26) { i28 = i26; goto end; } if (RG(i26) != 100) { i28 = ir; goto end; } }   /* l.69924-69926 */
            q[0] = cur[0]; q[1] = cur[1];
            if (up || down) q[2] = B; else { q[2] = A; B = A; }
            wr_100(w, tp, cur, q, B, R, pz, lastf, top, 0.0);
        } else {                                                    /* LAB_1800686a9: a new cycle */
            if (!c48) {
                c48 = 1; q[0] = cur[0]; q[1] = cur[1]; q[2] = A;
                sof(w, q);
                /* decomp/mcmill_all.c l.70003-70008: opcode 2 / 0x37 with the approach point (op[0x150]) and a clearance op +0x108 != 0
                   at or below the section start point: a G0 at that point */
                if ((w->opcode == 2 || w->opcode == 0x37) && ob(w, 0x150) && od(w, 0x108) != 0 && od(w, 0x108) <= q[2]) wr_rapid(w, q);
                B = A;                                              /* l.69944-69960 / 70010-70015: B = C when C == A, a rapid to R when ... */
                if (!dne(C, A)) {
                    B = C;
                    if ((!ob(w, 0x111) || ob(w, 0x2b1)) && (oi(w, 0x88) != 1 || (c68 && !c65)) && dne(R, C)) { q[2] = R; wr_rapid(w, q); B = R; }
                }
            }
            if (!c54) {                                             /* l.69962-70119 */
                if (c68) {                                          /* l.70025-70035 */
                    if (nrl <= ir + 1) { i28 = ir + 1; goto end; }
                    if (RG(ir + 1) == 0x3fb) { c62 = 1; ir++; } else c62 = 0;
                }
                if (c65) {                                          /* l.70038-70054 */
                    c65 = 0;
                    if (c63) {
                        const uint8_t *pn = n1018;
                        if (c68 && b10) { W32(RP(ir), 0x1c, I32(n1018, 4)); pn = RP(ir) + 0x18; }
                        wr_1019(w, pn);
                        if (c68 && b10 && !c62) goto fail;
                        c5b = c62 = b10 = 0;
                    }
                }
                wr_80(w);
                if (!c5a) {
                    if (up) {
                        q[0] = prev[0]; q[1] = prev[1]; q[2] = A; wr_rapid(w, q); B = A;
                        q[0] = cur[0]; q[1] = cur[1]; wr_rapid(w, q);
                    } else {
                        q[0] = cur[0]; q[1] = cur[1];
                        if (!down) q[2] = A;
                        else { q[2] = B; wr_rapid(w, q); q[2] = A; wr_rapid(w, q); }
                    }
                    up = down = 0; B = A;
                } else { q[0] = cur[0]; q[1] = cur[1]; q[2] = A; B = A; }
            }
            if (cann) wr_1025_pt(w, tp);
            wr_81(w, tp, cur, q, B, R, top, pz, 0.0);
            i26 = ir;
            if (c68) {                                              /* l.70143-70156: the list's 81 next, then its 1018 or not */
                if (nrl <= ir + 1 || RG(ir + 1) != 0x51) { i28 = ir + 1; goto end; }
                if (nrl <= ir + 2) { i28 = ir + 2; goto end; }
                if (RG(ir + 2) == 0x3fa) { b10 = 1; i26 = ir + 2; } else { b10 = 0; i26 = ir + 1; }
            }
            if (c63 && !c65) {                                      /* l.70157-70172 */
                if (!c68 || !b10) { W16(n1018, 0xc, I16(n1018, 0xc) + 1); wr_1018(w, n1018); }
                else {
                    uint8_t *x = RP(i26); W16(x, 0x2c, I16(x, 0x1c)); W32(x, 0x1c, I32(n1018, 4));
                    wr_1018(w, x + 0x18); c5b = 1;
                }
                c65 = 1;
            }
        }
        if (up || down) {                                           /* l.70175-70222: back up at this point, over to the next */
            if (c65) {
                c65 = 0;
                if (c63) {
                    const uint8_t *pn = n1018;
                    if (c68 && b10) { W32(RP(i26), 0x1c, I32(n1018, 4)); pn = RP(i26) + 0x18; }
                    wr_1019(w, pn); c5b = c62 = b10 = 0;
                }
            }
            wr_80(w);
            q[2] = A; wr_0_ent(w, tp, q);                           /* q[2]: FUN_18000b7e0(&local_2c40, 2) (objdump 0x18006911e) */
            if (i < oi(w, 0x88) - 1 && i + 1 < ntp) {
                const uint8_t *nx = tps[i + 1];
                world_to_op(w, nx, q, &ndw);
                q[2] = A; wr_0_ent(w, nx, q);
                if (c5a && d_unset(D(nx, 0xd8), -1e38)) { q[2] = b78; wr_0_ent(w, nx, q); }
            }
            c28 = 0; up = down = 0;
        }
        c54 = 0;
        ir = i26; i28 = ir;
    }
end:
    if (ndw) ND("world_to_op of a solid arc point (kind 0x1c)");
    {                                                               /* l.70234-70262 */
        int c12 = c62;
        if (c68) {
            if (nrl <= i28 + 1) goto fail;
            if (RG(i28 + 1) == 0x3fb) { i28++; c12 = 1; } else c12 = 0;
        }
        if (c65 && c63) {
            const uint8_t *pn = n1018;
            if (c68 && b10) { W32(RP(i28), 0x1c, I32(n1018, 4)); pn = RP(i28) + 0x18; }
            wr_1019(w, pn);
            if (c68 && b10 && !c12) goto fail;
        }
    }
    if (c28 > 0) {                                                  /* l.70263-70292 */
        wr_80(w);
        if ((ob(w, 0x111) && ob(w, 0x2b1)) || up) {
            q[0] = cur[0]; q[1] = cur[1]; q[2] = C;
            if (ob(w, 0x111) && ob(w, 0x2b1) && A < C) { wr_rapid(w, q); B = C; }
            if (up && dne(B, A)) { q[0] = cur[0]; q[1] = cur[1]; q[2] = A; wr_rapid(w, q); }
        }
    }
    tps_free(tps, ntp); free(vd); free(use); free(rl);
    return 1;
fail:
    snprintf(err, errn, "drill points from another operation: bnci_drill fails (*ok = 0, LAB_1800692d4) - the referenced section's records do not follow these points");
#undef RG
#undef RP
    free(rl);
refuse:
    tps_free(tps, ntp); free(vd); free(use);
    return 0;
}

/* ------------------------------------------------------------------------------------------------ router block drill (opcode 0x132) */
/* Port of mcmill bnci_multi_drill @18019d680 (decomp/mcmill_all.c l.287066-288650), its head placement FUN_18019fbd0 @18019fbd0
   (l.288658-289520), FUN_1801a0ae0 / FUN_1801a0c40 (l.289522-289857: the spindle mask / the +0x6dc value), FUN_18019d610 (l.287046:
   the tolerance compare); mccore bnci_wr_83 @180091600 (Ghidra 2026-12-02, ~/mastercam-re/work/blockdrill/core_wr83.c). The ent
   offsets of bnci_multi_drill are the op's + 0x68 (written here as op offsets). formats/router_blockdrill.md 1-2. */
static const uint8_t *ent_by_eptr(const NciwPart *P, int64_t e) {   /* get_ent_from_eptr: the part record whose ent +0x20 is E */
    if (!e) return NULL;
    for (int i = 0; i < P->nent; i++) { int64_t q; memcpy(&q, P->ent[i] + 0x20, 8); if (q == e) return P->ent[i]; }
    return NULL;
}
/* ------------------------------------------------------------------------------------------------ the rotary drill (types 2 / 3) */
/* Port of mcmill FUN_1800698a0 @1800698a0 (decomp/mcmill_all.c l.70449-71560), entered from bnci_drill l.69643-69657 when op[0x958] and
   the rotary type op +0x95a is 2 or 3 (opcode not 0x37; CCNCMachine::FromMCExtensions 0 - every machine definition here), with
   get_drill_direction @18006f650 (l.74498-74725), FUN_18006de60 (l.73463: the axis against the Tplane's rows), FUN_18007a550 (l.82531:
   the point's source entity), get_bolt_grid_view_n @18006f300 (l.74330), get_drill_depth @18006f430 (l.74401), drill_view_to_op_view
   @18006d620's rotary branch (l.73106-73183), FUN_18002dca0 (l.32752: normalise), MCMachineDef RemoveWCSOriginFromPt3D @1800edc50
   (decomp/mdef_lrapid.c l.53), SysTypes operator*(ret, a, b) @180002a10 (objdump: ret_ij = ((0 + b_i0 a_0j) + b_i1 a_1j) + b_i2 a_2j).
   The views are the session's mcViews (w->V: the table after File > Open, nci_ascii.c tpv_build; find_view_m with create adds n + 1).
   ent offsets of the decompile are the op's + 0x68 (written here as op offsets); the op views are rewritten in a copy of the op record
   (Mastercam: the op ent bnci_drill was given - whether its caller keeps them is not decoded; the record saved here is the original). */
static _Thread_local MpSessViews *rv_cache; static _Thread_local const McamFile *rv_f; static _Thread_local long long rv_mt, rv_sz;
static _Thread_local char rv_path[1024];
static MpSessViews *rv_views(const McamFile *f) {               /* one table per loaded part: views added by one op's writer stay (mcViews) */
    if (rv_cache && rv_f == f && rv_mt == (long long)f->file_mtime && rv_sz == (long long)f->file_size && !strcmp(rv_path, f->path)) return rv_cache;
    mp_session_views_free(rv_cache);
    rv_cache = mp_session_views_new(f); rv_f = f; rv_mt = (long long)f->file_mtime; rv_sz = (long long)f->file_size;
    snprintf(rv_path, sizeof rv_path, "%s", f->path);
    if (getenv("NCIW_SESSION_VIEWS")) {                           /* the table for tools/tests/drill_dll_oracle.py (the DLL's mcViews) */
        FILE *o = fopen(getenv("NCIW_SESSION_VIEWS"), "w");
        if (o) {
            int n = mp_session_views_n(rv_cache);
            fprintf(o, "NVIEWS %d\n", n);
            for (int v = 1; v <= n; v++) { double m[9]; mp_session_views_m(rv_cache, v, m); fprintf(o, "VIEW %d", v); for (int k = 0; k < 9; k++) fprintf(o, " %.17g", m[k]); fputc('\n', o); }
            fclose(o);
        }
    }
    return rv_cache;
}
static double rv_dot(const double *a, const double *b) { return a[1] * b[1] + a[0] * b[0] + a[2] * b[2]; }   /* the decompile's order */
static void rv_norm(double *p) {                                  /* FUN_18002dca0 */
    double l = sqrt(p[0] * p[0] + p[1] * p[1] + p[2] * p[2]);
    if (l == 0.0) { p[0] = p[1] = p[2] = 0.0; return; }
    p[0] = p[0] / l; p[1] = p[1] / l; p[2] = p[2] / l;
}
static void rv_m(W *w, int v, double m[9]) { mp_session_views_m(w->V, v, m); }
static void rv_w2v(W *w, const double p[3], int v, double out[3]) { world_to_view(w, v, p, out, 0x578); }
static void rv_v2w(W *w, const double p[3], int v, double out[3]) { view_to_world(w, v, p, out, 0x578); }
/* ent +0x5d8 / +0x688 (op +0x570 Tplane, +0x620 Cplane op_views): flag 1, number V, matrix mcViews[V] +8 (0x48 bytes); the origins stay */
static void rv_set_views(W *w, uint8_t *op, int v) {
    double m[9]; rv_m(w, v, m);
    op[0x570] = 1; W16(op, 0x572, (int16_t)v); memcpy(op + 0x578, m, sizeof m);
    op[0x620] = 1; W16(op, 0x622, (int16_t)v); memcpy(op + 0x628, m, sizeof m);
}
/* drill_view_to_op_view(p, v, op, out), rotary branch: world = view_to_world(p, v); find_view_m(op +0x578, create) -> u (op +0x572 = u
   when it differs and u > 1); out = world_to_view(world, u) */
static void rv_d2o(W *w, uint8_t *op, const double p[3], int v, double out[3]) {
    double wp[3]; rv_v2w(w, p, v, wp);
    double m[9]; memcpy(m, op + 0x578, sizeof m);
    int u = mp_session_views_find(w->V, m);
    if (u != I16(op, 0x572) && u > 1) W16(op, 0x572, (int16_t)u);
    rv_w2v(w, wp, u, out);
}
/* FUN_18006de60(wcs view, tool view, a): a = view_to_world(a, wcs view); 1 / 2 / 3 when a is the tool view's row 0 / 1 / 2 (dot >
   0.9999996; < -0.9999996: a negated, the same class), else 0 */
static int rv_axis_class(W *w, int wv, int tv, double a[3]) {
    double t[3]; rv_v2w(w, a, wv, t); memcpy(a, t, sizeof t);
    double m[9]; rv_m(w, tv, m);
    for (int r = 0; r < 3; r++) {
        double d = rv_dot(a, m + 3 * r);
        if (d <= 0.9999996) {
            if (-0.9999996 <= d) continue;
            a[0] = a[0] * -1.0; a[1] = a[1] * -1.0; a[2] = a[2] * -1.0;
        }
        return r + 1;
    }
    return 0;
}
/* get_bolt_grid_view_n(tp_point, &v): the source (tp +0xd0) a tp record (0x4000, +0x2c 2) of kind (+0x90) 2 / 3 -> its +0xd8 view, in the
   session's numbering: File > Open's FUN_1802a9560 (mccore; post-lnci-24 scratch core_remap.c l.363-375 / 450-460) collects each op's tp
   records of kinds 2 / 3 (+0xd8), 0x1c (+0x302), 0x27 (+0x184), 0x28 (+0xb0) and rewrites them by FindByOldViewNo as the op views (tpv_old).
   Returns 1 (a bolt / grid source), 0 (none) */
static int rv_bolt_view(W *w, const uint8_t *tp, int *v) {
    int64_t e; memcpy(&e, tp + 0xd0, 8);
    const uint8_t *s = ent_by_eptr(w->P, e);
    if (!s || I32(s, 0) != 0x4000 || I32(s, 0x2c) != 2 || (I16(s, 0x90) != 2 && I16(s, 0x90) != 3)) return 0;
    *v = mp_session_views_old(w->V, I16(s, 0xd8));
    return 1;
}
/* the point in world (FUN_1800698a0 l.70753-70768, get_drill_depth l.74455-74461): a bolt circle / grid point's view_to_world */
static int rv_world_pt(W *w, const uint8_t *tp, double out[3]) {
    double p[3] = { D(tp, 0x98), D(tp, 0xa0), D(tp, 0xa8) }; int bv;
    int b = rv_bolt_view(w, tp, &bv);
    if (b < 0) return -1;
    if (b) rv_v2w(w, p, bv, out); else memcpy(out, p, sizeof p);
    return 0;
}
/* get_drill_direction(op, tool view, tp_point, &view) - the rotary branch (op[0x958], opcode != 0x37, type != 1; GetProdEnableBits 0,
   no MCExtensions machine): 0 ok, -1 refused (ERR) */
static int rv_direction(W *w, uint8_t *op, int tv, const uint8_t *tp, int *view, char *err, size_t errn) {
    double a[3] = { D(op, 0x978) - D(op, 0x960), D(op, 0x980) - D(op, 0x968), D(op, 0x988) - D(op, 0x970) };
    rv_norm(a);
    int cls = rv_axis_class(w, I16(op, 0x6d2), tv, a);
    *view = 1;
    /* FUN_18007a550: the source entity by tp +0xd0 (get_ent_from_eptr); its idn +0x34 != tp +0xc8 or not found -> fill_in_ent_idn */
    int64_t e; memcpy(&e, tp + 0xd0, 8);
    if (!e) return 0;                                             /* found 0: view 1 */
    const uint8_t *s = ent_by_eptr(w->P, e);
    /* fill_in_ent_idn(tp +0xc8, ..) @mccore 180033fc0 -> find_ent_idn(idn, ent, 0, &ok) @180033fd0 (decomp/ncidrill/core_fillidn.c): get_raw_ent
       -> get_db_ent @1802c8450 (core_getdbent.c) from db_start with the mask 0x19058f and sel 1: the first DB entity (ours: the part's records
       in file order, as loaded) whose type & 0x19058f, type != 0x4000, (u16 +4 & 1) == 1 and +0x34 == the idn; none: found 0 -> view 1 */
    if (!s || I32(s, 0x34) != I32(tp, 0xc8)) {
        s = NULL;
        for (int i = 0; i < w->P->nent && !s; i++) {
            const uint8_t *q = w->P->ent[i]; uint32_t t = (uint32_t)I32(q, 0);
            if ((t & 0x19058f) && t != 0x4000 && (I16(q, 4) & 1) && I32(q, 0x34) == I32(tp, 0xc8)) s = q;
        }
        if (!s) return 0;
    }
    double M[9];
    if (I32(s, 0) == 4 && I16(op, 0x95a) == 2) {                   /* an arc and type 2: the arc's view */
        /* the arc's view as File > Open gives it: FUN_1802d3ad0 (decomp/mccore_dbread.c l.3555-3568) GetNewViewNo(+0xc8), not a valid number -> 1 */
        int av = mp_session_views_gnv(w->V, I16(s, 0xc8));
        if (av < 0) { snprintf(err, errn, "rotary drill: an arc view number the part gives two matrices (GetNewViewNo's FUN_1803e56c0 order: NOT DECODED)"); return -1; }
        if (av < 1) av = 1;                                         /* 0: "unable to find new view" (ValidViewNumber(0) false) */
        double n[9]; rv_m(w, av, n); const double *z = n + 6;
        if (4e-07 < fabs(rv_dot(a, z)) || cls == 3) { *view = av; return 0; }
        if (cls < 2) {
            M[0] = a[0]; M[1] = a[1]; M[2] = a[2];
            M[3] = z[1] * a[2] - z[2] * a[1]; M[4] = z[2] * a[0] - z[0] * a[2]; M[5] = z[0] * a[1] - z[1] * a[0];
            rv_norm(M + 3);
        } else {
            M[3] = a[0]; M[4] = a[1]; M[5] = a[2];
            M[0] = z[2] * a[1] - z[1] * a[2]; M[1] = z[0] * a[2] - z[2] * a[0]; M[2] = z[1] * a[0] - z[0] * a[1];
            rv_norm(M);
        }
        M[6] = z[0]; M[7] = z[1]; M[8] = z[2];
        *view = mp_session_views_find(w->V, M);
        double p[3] = { D(tp, 0x98) - D(op, 0x720), D(tp, 0xa0) - D(op, 0x728), D(tp, 0xa8) - D(op, 0x730) }, q[3];
        rv_w2v(w, p, *view, q);
        if (0.0 <= q[2]) return 0;
        /* operator*(ret, M, diag(1, -1, -1)) = diag . M, summed as SysTypes does */
        static const double Dg[9] = { 1, 0, 0, 0, -1, 0, 0, 0, -1 };
        double R[9];
        for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++) { double x = 0.0; for (int k = 0; k < 3; k++) x += M[3 * k + j] * Dg[3 * i + k]; R[3 * i + j] = x; }
        memcpy(M, R, sizeof M);
    } else {                                                      /* the direction from the axis to the point */
        double p[3] = { D(tp, 0x98), D(tp, 0xa0), D(tp, 0xa8) }, v[3], o[3], r[3];
        int wv = I16(op, 0x6d2);
        rv_w2v(w, p, wv, v);
        double org[3] = { D(op, 0x720), D(op, 0x728), D(op, 0x730) };
        rv_w2v(w, org, wv, o);                                    /* RemoveWCSOriginFromPt3D(v, op_view +0x6d0) */
        v[0] = v[0] - o[0]; v[1] = v[1] - o[1]; v[2] = v[2] - o[2];
        int ax = I16(op, 0x95c);
        if (ax == 1) v[0] = 0.0; else if (ax == 2) v[1] = 0.0; else v[2] = 0.0;
        rv_v2w(w, v, wv, r);
        double l = sqrt(r[0] * r[0] + r[1] * r[1] + r[2] * r[2]);
        if (l == 0.0) r[0] = r[1] = r[2] = 0.0; else { r[0] = r[0] / l; r[1] = r[1] / l; r[2] = r[2] / l; }
        if (sqrt(r[0] * r[0] + r[1] * r[1] + r[2] * r[2]) < DTOL || cls == 3) { *view = I16(op, 0x572); return 0; }
        if (cls < 2) {
            M[0] = a[0]; M[1] = a[1]; M[2] = a[2];
            M[3] = a[2] * r[1] - a[1] * r[2]; M[4] = a[0] * r[2] - a[2] * r[0]; M[5] = a[1] * r[0] - a[0] * r[1];
            rv_norm(M + 3);
        } else if (cls == 2) {
            M[3] = a[0]; M[4] = a[1]; M[5] = a[2];
            M[0] = a[1] * r[2] - a[2] * r[1]; M[1] = a[2] * r[0] - a[0] * r[2]; M[2] = a[0] * r[1] - a[1] * r[0];
            rv_norm(M);
        } else return 0;
        M[6] = r[0]; M[7] = r[1]; M[8] = r[2];
    }
    *view = mp_session_views_find(w->V, M);
    return 0;
}
static int drill_section_rot(W *w, const uint8_t **tps, int ntp, const int *use, char *err, size_t errn) {
    uint8_t *op = malloc(w->opn); memcpy(op, w->op, w->opn);
    const uint8_t *op0 = w->op; w->op = op;
    w->V = rv_views(w->o->f);
    /* FUN_1802a9560 at File > Open: the op's view numbers by FindByOldViewNo (as nci_ascii.c home_pos) */
    static const int vo[3] = { 0x572, 0x622, 0x6d2 };
    for (int k = 0; k < 3; k++) W16(op, vo[k], (int16_t)mp_session_views_old(w->V, I16(op, vo[k])));
    int ok = 0;
    const int tv = I16(op, 0x572);                                /* local_2b20 = GetOperationViewNo(op_view +0x570) */
    uint8_t n1018[0xa8]; memset(n1018, 0, sizeof n1018); W32(n1018, 4, w->opid); W16(n1018, 0x1a, ob(w, 0x1299) != 0); W16(n1018, 0x1c, -1);   /* set_n1018 */
    const int sub = ob(w, 0x1298) != 0; int c65 = 0;              /* local_2bbc, local_2bbd */
    int16_t last = -1;                                            /* local_2b80 */
    for (int i = 0; i < ntp; i++) if (I16(tps[i], 0x90) == 1) last++;
    int n = 0, view = 1, pview = 1, sofw = 0, up = 0, down = 0;   /* local_2ba8, local_2bc4, local_2bba, local_2bb1, local_2bbe, local_2bb3 */
    double cur[3] = { 0, 0, 0 }, prv[3] = { 0, 0, 0 }, q[3] = { 0, 0, 0 }, qq[3], pp[3];   /* local_2b70, local_2ae0, local_2ba0, local_2af8, local_2ab8 */
    double H = 0, A = 0, C = 0, R = 0, top = 0, pz = 0, depth = 0;   /* dVar8, dVar9, dVar2, dVar6, dVar7, dVar3, local_2ac8 */
    for (int i = 0; i < ntp; i++) {
        const uint8_t *tp = tps[i];
        if (!use[i]) continue;
        n++;
        const int cann = tp[0xed] != 0;
        memcpy(prv, cur, sizeof prv); pview = view;
        if (rv_direction(w, op, tv, tp, &view, err, errn) < 0) goto out;
        if (n == 1) rv_set_views(w, op, view);
        double wp[3];
        if (rv_world_pt(w, tp, wp) < 0) { snprintf(err, errn, "rotary drill: a bolt circle / grid view the session renumbers (not decoded for tp records)"); goto out; }
        double d[3] = { wp[0] - D(op, 0x5c0), wp[1] - D(op, 0x5c8), wp[2] - D(op, 0x5d0) };
        rv_w2v(w, d, view, cur);
        pz = cur[2];
        top = D(op, 0x280); if (d_unset(top, -1e38)) top = 0;
        if (op[0x288]) top = top + pz;
        R = d_ovr(D(tp, 0x148), D(op, 0x128)); if (op[0x130]) R = R + top;
        C = R;
        if (op[0x111]) { C = d_ovr(D(tp, 0x140), D(op, 0x108)); if (op[0x110]) C = C + top; }
        /* get_drill_depth(op, tp_entity, view, top, &depth) */
        if (d_unset(D(tp, 0xe0), 1e38)) {
            double g[3], gv[3];
            if (rv_world_pt(w, tp, g) < 0) { snprintf(err, errn, "rotary drill: a bolt circle / grid view the session renumbers"); goto out; }
            double e[3] = { g[0] - D(op, 0x5c0), g[1] - D(op, 0x5c8), g[2] - D(op, 0x5d0) };
            rv_w2v(w, e, view, gv);
            depth = D(op, 0x138);
            if (op[0x140]) depth = depth + gv[2];
            double c = 0.0;
            if (op[0x1200]) {
                int16_t tt = I16(op, 0x2e4);
                c = !tool_is_drill(tt) || (uint16_t)(tt - 6) < 3 ? D(op, 0x11f8) : tip_length(D(op, 0x2e8), D(op, 0x300)) + D(op, 0x11f8);
            }
            depth = depth - c;
        } else depth = D(tp, 0xe0);
        cur[2] = depth;
        A = D(tp, 0xd8);
        if (d_unset(D(tp, 0xd8), -1e38)) { A = R; if (op[0x111] && (!op[0x2b1] || n == 1)) A = C; }
        int newc;
        if (n == 1) { newc = 1; pview = view; memcpy(prv, cur, sizeof prv); H = A; }
        else {
            up = down = 0;
            if (!dne(H, A)) {
                if (sub && tp[0x92]) newc = 1;
                else if (!op[0x958] || I16(op, 0x95a) != 2) newc = 0;
                else {                                            /* type 2: a new cycle when the tool axis turns (l.70847-70907) */
                    double ax[3] = { D(op, 0x978) - D(op, 0x960), D(op, 0x980) - D(op, 0x968), D(op, 0x988) - D(op, 0x970) }, mc[9], mp[9];
                    rv_m(w, view, mc); rv_m(w, pview, mp);
                    double dc = fabs(rv_dot(ax, mc + 6));
                    if (4e-07 <= dc) {
                        newc = 1;
                        if (0.9999996 < dc && 0.9999996 < fabs(rv_dot(ax, mp + 6))) newc = rv_dot(mc + 6, mp + 6) <= 0.9999996;
                    } else newc = 4e-07 <= fabs(rv_dot(ax, mp + 6));
                }
            } else if (H <= A) { up = 1; newc = 1; }
            else { down = 1; newc = 1; }
        }
        if (newc) {                                               /* LAB_18006a2ce */
            if (!sofw) {
                sofw = 1;
                q[0] = cur[0]; q[1] = cur[1]; q[2] = A;
                rv_d2o(w, op, q, view, qq); sof(w, qq);
                H = A;
                if (!dne(C, A)) {
                    H = C;
                    if ((!op[0x111] || (op[0x2b1] && I32(op, 0x88) != 1)) && dne(R, C)) {
                        q[2] = R; rv_d2o(w, op, q, view, qq); wr_rapid(w, qq); H = R;
                    }
                }
            }
            if (n > 1) {
                if (c65) { c65 = 0; if (sub) wr_1019(w, n1018); }
                wr_80(w);
                if (!up) {
                    q[0] = cur[0]; q[1] = cur[1];
                    if (!down) {
                        q[2] = A; H = A;
                        if (view != pview) { rv_set_views(w, op, view); sof(w, q); }
                    } else {
                        q[2] = H;
                        if (view == pview) wr_rapid(w, q); else { rv_set_views(w, op, view); sof(w, q); }
                        q[2] = A; wr_rapid(w, q); H = A;
                    }
                } else {
                    q[0] = prv[0]; q[1] = prv[1]; q[2] = A;
                    if (view == pview) { wr_rapid(w, q); H = A; }
                    else { rv_set_views(w, op, pview); sof(w, q); }
                    q[0] = cur[0]; q[1] = cur[1]; q[2] = A;
                    if (view == pview) wr_rapid(w, q); else { rv_set_views(w, op, view); sof(w, q); }
                    H = A;
                }
            }
            if (cann) wr_1025_pt(w, tp);
            wr_81(w, tp, cur, q, H, R, top, pz, 0.0);
            if (sub && !c65) { W16(n1018, 0xc, I16(n1018, 0xc) + 1); wr_1018(w, n1018); c65 = 1; }
        } else {                                                  /* LAB_18006a309: the next point of the cycle */
            if (cann) wr_1025_pt(w, tp);
            int16_t lastf = last <= (int16_t)i ? (int16_t)-0x7ffe : 0;
            q[0] = cur[0]; q[1] = cur[1]; q[2] = A;
            rv_d2o(w, op, q, view, qq); rv_d2o(w, op, cur, view, pp);
            wr_100(w, tp, pp, qq, A, R, pz, lastf, top, 0.0);
            H = A;
        }
    }
    if (c65 && sub) wr_1019(w, n1018);                            /* l.71377-71392 */
    if (n > 0) {                                                  /* l.71393-71540 */
        wr_80(w);
        if ((!op[0x111] || !op[0x2b1]) && !up) {
            if (op[0x292] && view != pview) {
                rv_set_views(w, op, view);
                double p2[3] = { cur[0], cur[1], H }, p3[3];
                sof(w, p2);
                rv_d2o(w, op, p2, view, p3); wr_rapid(w, p3);
            }
        } else {
            q[0] = cur[0]; q[1] = cur[1]; q[2] = C;
            rv_d2o(w, op, q, view, qq);
            if (op[0x111] && op[0x2b1] && A < C) {
                if (view == pview) { wr_rapid(w, qq); H = C; }
                else {
                    rv_set_views(w, op, view);
                    double p2[3] = { cur[0], cur[1], H }, p3[3];
                    sof(w, p2);
                    if (op[0x292]) wr_rapid(w, p2);
                    rv_d2o(w, op, q, view, p3); wr_rapid(w, p3);
                }
            }
            if (up && dne(H, A)) {
                q[0] = cur[0]; q[1] = cur[1]; q[2] = A;
                rv_d2o(w, op, q, view, qq); wr_rapid(w, qq);
            }
        }
    }
    ok = 1;
out:
    w->op = op0; w->V = NULL; free(op);
    return ok;
}
static int bd_teq(double a, double b, double t, int metric) {       /* FUN_18019d610: t < 1e-4 -> 1e-4 inch / 0.002 mm; |a - b| < t */
    if (t < 0.0001) t = metric ? 0.002 : 0.0001;
    return fabs(a - b) <= t && t != fabs(a - b);
}
static int lt_tol(double d) { return fabs(d) <= fabs(DTOL) && fabs(DTOL) != fabs(d); }   /* ABS(d) <= ABS(tol) && != */
typedef struct { double c[3], r; int32_t idn; } BdPt;              /* FUN_18019fbd0's point: the arc ent (+0x98 centre, +0xb0 radius) + the tp idn */
typedef struct { int *sp, nsp; BdPt *pt; int npt; int cnt, sum; double dx, dy; } BdBlk;   /* the 0x70 candidate / block (+8 spindles,
                                                                       +0x30 points, +0x58 count, +0x5c index sum, +0x60 / +0x68 dx / dy) */
static void bd_free(BdBlk *b, int n) { for (int i = 0; i < n; i++) { free(b[i].sp); free(b[i].pt); } free(b); }
/* FUN_18019fbd0(op, htl): the head positions. PTS = the op's arcs in tp order (in the active view's 2D coordinates: ours requires
   view 1 = the active view, see the caller), H the head list. Returns the blocks in drilling order; *warn = 1 when a point is left
   (no candidate drills a hole: post_warning 0x95d and break) */
static BdBlk *bd_place(BdPt *pts, int npt, const BdHtl *H, int nh, int first, double dtol, int metric, int av,
                       int32_t op53c, int bv13, double zst, int *nblk, int *warn) {
    BdBlk *blk = NULL; int nb = 0; *warn = 0;
    double prev[2] = { 0, 0 };                                      /* local_ff70 */
    while (npt > 0) {                                               /* do { ... } while (0 < lVar27) */
        const BdPt p0 = pts[0];                                     /* local_f7f8 / local_52f8: the first point left */
        BdBlk *cand = NULL; int nc = 0;
        for (int a = first; a >= 0 && a < nh; a++) {                /* the anchor spindle: from the first non-0x14 entry on (+0x6e8 next) */
            double ref[2] = { p0.c[0] - H[a].off[0], p0.c[1] - H[a].off[1] };   /* local_ffb0 */
            BdBlk c; memset(&c, 0, sizeof c);
            for (int s = first; s < nh; s++) {                      /* every spindle (puVar24 from local_ffc8) */
                if (!(H[s].v440 == av || H[s].v440 == 0)) continue;
                for (int j = 0; j < npt; j++) {
                    const BdPt *q = &pts[j];
                    if (!H[s].t[0x68 + 0x43c] || !bd_teq(bh_dia(&H[s]), q->r * 2.0, dtol, metric)) continue;
                    if (!bd_teq(ref[0] + H[s].off[0], q->c[0], dtol, metric)) continue;
                    if (!bd_teq(ref[1] + H[s].off[1], q->c[1], dtol, metric)) continue;
                    if (!lt_tol(p0.c[2] - q->c[2])) continue;       /* the same z as the first point */
                    if (bv13 && ((q->c[2] <= zst && bh_type(&H[s]) != 3) || (zst < q->c[2] && bh_type(&H[s]) != 0x16))) continue;
                    c.pt = realloc(c.pt, sizeof *c.pt * (size_t)(c.npt + 1)); c.pt[c.npt++] = *q;
                    c.sp = realloc(c.sp, sizeof *c.sp * (size_t)(c.nsp + 1)); c.sp[c.nsp++] = s;
                    c.cnt++; c.sum += j;                            /* local_ffe0 += the point's index */
                    break;                                          /* LAB_1801a0513: the next spindle */
                }
            }
            c.dx = prev[0] - ref[0]; c.dy = prev[1] - ref[1];
            cand = realloc(cand, sizeof *cand * (size_t)(nc + 1)); cand[nc++] = c;
        }
        (void)op53c;
        int best = -1;                                              /* the pick (l.289230-289260) */
        for (int i = 0; i < nc; i++) {
            if (i == 0) best = 0;
            BdBlk *c = &cand[i], *b = &cand[best];
            if (c->cnt == b->cnt) {
                if (fabs(c->dx) <= fabs(b->dx) && fabs(b->dx) != fabs(c->dx)) { best = i; b = c; }
                if (fabs(c->dy) <= fabs(b->dy) && fabs(b->dy) != fabs(c->dy)) { best = i; b = c; }
                if (c->cnt == b->cnt && c->sum < b->sum) best = i;
            } else if (b->cnt <= c->cnt) best = i;
        }
        if (best < 0 || cand[best].cnt == 0) { *warn = 1; bd_free(cand, nc); break; }
        BdBlk B = cand[best]; cand[best].sp = NULL; cand[best].pt = NULL;
        prev[0] = B.pt[0].c[0] - H[B.sp[0]].off[0]; prev[1] = B.pt[0].c[1] - H[B.sp[0]].off[1];
        for (int k = 0; k < B.npt; k++)                             /* the drilled points leave the list (FUN_18019c920) */
            for (int j = 0; j < npt; j++)
                if (lt_tol(B.pt[k].c[0] - pts[j].c[0]) && lt_tol(B.pt[k].c[1] - pts[j].c[1]) && lt_tol(B.pt[k].c[2] - pts[j].c[2])) {
                    memmove(pts + j, pts + j + 1, sizeof *pts * (size_t)(npt - j - 1)); npt--; break;
                }
        blk = realloc(blk, sizeof *blk * (size_t)(nb + 1)); blk[nb++] = B;
        bd_free(cand, nc);
    }
    *nblk = nb;
    return blk;
}
/* bnci_wr_83(ent, p, q, off, mask, s, s2) @180091600: +4 op id, +8 ent +0x34, +0x18 p - off, +0x30 q - off, +0x48 off, +0x60 mask,
   +0x64 s (the spindle tool's +0x25c), +0x68 (int) s2 (FUN_1801a0c40) */
static void wr_83(W *w, const double p[3], const double q[3], const double off[3], int32_t mask, int16_t s, int16_t s2) {
    uint8_t r[NB]; memset(r, 0, NB); W16(r, 0, 0x53); W32(r, 4, w->opid); W32(r, 8, rec_idn(w->o->rec));
    for (int k = 0; k < 3; k++) { WD(r, 0x18 + 8 * k, p[k] - off[k]); WD(r, 0x30 + 8 * k, q[k] - off[k]); WD(r, 0x48 + 8 * k, off[k]); }
    W32(r, 0x60, mask); W16(r, 0x64, s); W32(r, 0x68, (int32_t)s2);
    put(w, r);
}
static int blockdrill_section(W *w, char *err, size_t errn) {
    const int metric = w->o->metric;
    /* refusals (the paths bnci_multi_drill shares with bnci_drill that are not ported there either, formats/nci_writer.md 10) */
    if (ob(w, 0x958)) { snprintf(err, errn, "block drill with a rotary axis: NOT DECODED (bnci_multi_drill unroll / views)"); return 0; }
    if (ob(w, 0x1298)) { snprintf(err, errn, "block drill subprogram: NOT DECODED (bnci_multi_drill 1018 / 1019)"); return 0; }
    if (ob(w, 0x28b)) { snprintf(err, errn, "block drill points from another operation (op_is_opid): NOT DECODED"); return 0; }
    BdHtl *H = NULL; double dtol = 0; int nh = bd_htl(w->P, oi(w, 0xb0), &H, &dtol);
    if (!nh) { snprintf(err, errn, "block drill: the op has no block drill head (op +0xb0 %d: no ASSOC 0x10 / 0x11 head list) - Mastercam's post_warning 0x96d", oi(w, 0xb0)); return 0; }
    int bv8 = 0; for (int i = 0; i < nh; i++) if ((int)(int16_t)H[0].v440 != H[i].v440) bv8 = 1;   /* l.358-369 */
    if (!bv8) for (int i = 0; i < nh; i++) H[i].v440 = 0;
    /* the active view (FUN_18019fbd0 GetActiveViewNo(1), the session's) - ours: 1 (Top); every hole arc must be in view 1 (with the
       active view 1 FUN_18019fbd0 converts nothing) and the op's Tplane Top (get_drill_direction: the op's view) - RBD-1 PENDING */
    const int av = 1;
    if (oh(w, 0x572) != 1) { snprintf(err, errn, "block drill: a Tplane other than Top - the drill direction / view conversions are NOT DECODED here"); free(H); return 0; }
    /* the op's tp list (the part's records whose +0x68 is the op id, file order; or the save's) */
    const uint8_t **tps = NULL; int ntp = 0;
    if (w->o->tp) {
        for (uint32_t off = 0; off + 4 <= w->o->tpn; ) {
            uint32_t n = (uint32_t)I32(w->o->tp, (int)off); if (!n || off + 4 + n > w->o->tpn) break;
            const uint8_t *e = w->o->tp + off + 4;
            if (n >= 0x388 && I32(e, 0) == 0x4000 && I32(e, 0x2c) == 2 && I32(e, 0x68) == w->opid) { tp_push(&tps, &ntp, e, n); }
            off += 4 + n;
        }
    } else for (int i = 0; i < w->P->npr; i++) {
        const PRec *q = &w->P->pr[i];
        if (q->n >= 0x388 && q->sub == 2 && I32(q->r, 0x68) == w->opid) { tp_push(&tps, &ntp, q->r, q->n); }
    }
    /* l.373-417: a tp whose entity no head spindle drills is deleted from the op (delete_ent_assoc); full circles (A_ID 4) of a spindle's
       diameter (FUN_18019d610 with the head's tolerance), op +0x53c == the tool's +0x25c, active (+0x43c), the tool's +0x440 the arc's
       view or 0. Solid entities (0x10000) are refused */
    BdPt *pts = NULL; int npt = 0, ndel = 0;
    int first = -1; for (int i = 0; i < nh; i++) if (bh_type(&H[i]) != 0x14) { first = i; break; }
    for (int i = 0; i < ntp; i++) {
        int64_t ep; memcpy(&ep, tps[i] + 0x80, 8);
        const uint8_t *e = ent_by_eptr(w->P, ep);
        if (!e) { snprintf(err, errn, "block drill: tp %d's entity is not in the part file (get_ent_from_eptr)", I32(tps[i], 0x34)); goto refuse; }
        if (I32(e, 0) == 0x10000) { snprintf(err, errn, "block drill: a solid hole (0x10000 entity): NOT DECODED"); goto refuse; }
        int keep = 0;
        if (I32(e, 0) == 4) {
            for (int s = 0; s < nh && !keep; s++) {
                if (oi(w, 0x53c) != I32(H[s].t, 0x68 + 0x25c) || bh_type(&H[s]) == 0x14 || !H[s].t[0x68 + 0x43c]) continue;
                if (!lt_tol(fabs(D(e, 0xc0)) - 6.283185307179586)) continue;
                if (!bd_teq(bh_dia(&H[s]), D(e, 0xb0) * 2.0, dtol, metric)) continue;
                if (H[s].v440 == I16(e, 0xc8) || H[s].v440 == 0) keep = 1;
            }
        }
        if (!keep) { ndel++; continue; }
        if (I16(e, 0xc8) != av) { snprintf(err, errn, "block drill: a hole arc in view %d (FUN_18019fbd0 converts it to the session's active view: NOT DECODED here)", I16(e, 0xc8)); goto refuse; }
        pts = realloc(pts, sizeof *pts * (size_t)(npt + 1));
        BdPt *p = &pts[npt++]; for (int k = 0; k < 3; k++) p->c[k] = D(e, 0x98 + 8 * k);
        p->r = D(e, 0xb0); p->idn = I32(tps[i], 0x34);
    }
    if (!npt) { snprintf(err, errn, "block drill: no hole the head can drill (Mastercam: post_warning 0x95d)"); goto refuse; }
    if (ndel) ND("block drill: holes no spindle drills (Mastercam deletes them from the op: delete_ent_assoc)");
    if (first < 0) { snprintf(err, errn, "block drill: the head has no drill (every tool of type 0x14)"); goto refuse; }
    /* FUN_18019fbd0's stock test (l.288738-288746): the machine group's +0x1264 == 0, its stock +0x1230 / +0x1238 / +0x1240 > tol and
       DAT_1804f1840 > 0 (not decoded) */
    {
        const uint8_t *mg = machine_group_of(w->P, oi(w, 0x28c));
        if (mg && I32(mg, 0x1264) == 0 && D(mg, 0x1230) > DTOL && D(mg, 0x1238) > DTOL && D(mg, 0x1240) > DTOL) {
            snprintf(err, errn, "block drill: a machine group with stock (FUN_18019fbd0's stock-depth test with DAT_1804f1840: NOT DECODED)"); goto refuse; }
        if (!mg) ND("block drill: the op's machine group (stock test) not found");
    }
    int nb = 0, warn = 0;
    BdBlk *blk = bd_place(pts, npt, H, nh, first, dtol, metric, av, oi(w, 0x53c), 0, 0.0, &nb, &warn);
    if (warn) ND("block drill: holes left that no head position drills (post_warning 0x95d)");

    /* bnci_multi_drill's loop (l.287495-288620): cnt local_b5b8, sofd local_b5b4, up / down local_b5cf / local_b5cb, A dVar9 (start
       height), B dVar10 (the head's height), C dVar2, R dVar6, top dVar7, pz the point's z; cur local_b568, q local_b588, prev local_b4b0 */
    int cnt = 0, sofd = 0, up = 0, down = 0;
    double A = 0, B = 0, C = 0, R = 0;
    double cur[3] = { 0, 0, 0 }, q[3] = { 0, 0, 0 }, prev[3] = { 0, 0, 0 };
    for (int b = 0; b < nb; b++) {
        BdBlk *k = &blk[b];
        int m = 0;                                                  /* the master: the first spindle without an x / y offset, else 0 */
        for (int s = 0; s < k->nsp; s++) if (lt_tol(H[k->sp[s]].off[0]) && lt_tol(H[k->sp[s]].off[1])) { m = s; break; }
        int32_t mask = 0; for (int s = 0; s < k->nsp; s++) mask += (int32_t)pow(2.0, (double)H[k->sp[s]].idx);   /* FUN_1801a0ae0 */
        int32_t c40 = H[k->sp[0]].e6dc;                             /* FUN_1801a0c40 (l.289641-289770): the first entry's +0x6dc, replaced when an entry's |off| + tol < the first's (x and y); the value taken then is the decompile's reused uVar6 - read as the entry's +0x6dc, UNVERIFIED (0 in every sample entry) */
        for (int s = 1; s < k->nsp; s++) {
            const BdHtl *f0 = &H[k->sp[0]], *x = &H[k->sp[s]];
            if (fabs(x->off[0]) + DTOL < f0->off[0] && fabs(x->off[1]) + DTOL < f0->off[1]) c40 = x->e6dc;
        }
        int si = m, pi = m;                                         /* the copies local_6188 (spindle) / local_b458 (point) */
        double off[3];
        for (int i = 0; i < k->npt; i++) {
            if (i > 0 && i != m) { si = i; pi = i; }               /* i == m: the copies are kept (as the decompile) */
            const int master = i == 0;
            if (i == 0 || i != m) for (int j = 0; j < 3; j++) off[j] = H[k->sp[si]].off[j];
            const BdPt *pt = &k->pt[pi];
            int ti = -1;                                            /* the tp of the point's idn (l.287878-287896) */
            for (int t = 0; t < ntp; t++) {
                int amb = 0;
                if (tp_kind_control(I16(tps[t], 0x90))) continue;
                int vd = viewdep1(w, tps[t], &amb);
                if (vd && tps[t][0xec]) continue;
                if (I32(tps[t], 0x34) == pt->idn) { ti = t; break; }
            }
            if (ti < 0) { snprintf(err, errn, "block drill: the tp of hole %d not found", pt->idn); bd_free(blk, nb); goto refuse; }
            const uint8_t *tp = tps[ti];
            double dia = 0;
            { int64_t ep; memcpy(&ep, tp + 0x80, 8); const uint8_t *e = ent_by_eptr(w->P, ep); if (e) dia = D(e, 0xb0) * 2.0; }
            cnt++;
            const int cann = tp[0xed] != 0;
            memcpy(prev, cur, sizeof prev);
            int nd2 = 0; world_to_op(w, tp, cur, &nd2);             /* b5b0 == 0 (no rotary): world_to_op(op, tp_entity, cur) */
            if (nd2) { snprintf(err, errn, "block drill: world_to_op of this point kind: NOT DECODED"); bd_free(blk, nb); goto refuse; }
            double pz = cur[2];
            double top = od(w, 0x280); if (d_unset(top, -1e38)) top = 0;
            if (ob(w, 0x288)) top += pz;
            R = D(tp, 0x148); if (R == -1e38) R = od(w, 0x128);
            if (ob(w, 0x130)) R += top;
            C = R;
            if (ob(w, 0x111)) { C = D(tp, 0x140); if (C == -1e38) C = od(w, 0x108); if (ob(w, 0x110)) C += top; }
            cur[2] = drill_depth(w, tp, 0);                          /* bnci_drill_depth(op, tp_entity, top, &depth) */
            A = D(tp, 0xd8);
            if (d_unset(A, -1e38)) { A = R; if (ob(w, 0x111) && (!ob(w, 0x2b1) || cnt == 1)) A = C; }
            int newc;
            if (cnt == 1) { memcpy(prev, cur, sizeof prev); newc = 1; B = A; up = down = 0; }
            else {
                up = down = 0;
                if (!dne(B, A)) newc = 0;
                else { up = B <= A; down = !up; newc = 1; }
            }
            if (!newc) {                                            /* LAB_18019f4cd: the next point of the cycle */
                if (cann) wr_1025_pt(w, tp);
                q[0] = cur[0]; q[1] = cur[1]; q[2] = A;
                world_to_view(w, av, off, off, 0x578);
                if (master) wr_83(w, cur, q, off, mask, (int16_t)I32(H[k->sp[si]].t, 0x68 + 0x25c), (int16_t)c40);
                wr_100(w, tp, cur, q, A, R, pz, 2, top, dia);       /* sVar16 = 2: local_b53e (-1) < the count */
                B = A;
                continue;
            }
            /* LAB_18019e9d4: a new cycle */
            if (!sofd) {
                sofd = 1; q[0] = cur[0]; q[1] = cur[1]; q[2] = A;
                sof(w, q);
                B = A;
                if (!dne(C, A)) { B = C; if ((!ob(w, 0x111) || ob(w, 0x2b1)) && dne(R, C)) { q[2] = R; wr_rapid(w, q); B = R; } }
            }
            if (cnt > 1) {                                          /* LAB_18019ec4b */
                wr_80(w);
                if (!up) {
                    q[0] = cur[0]; q[1] = cur[1];
                    if (down) { q[2] = B; wr_rapid(w, q); q[2] = A; wr_rapid(w, q); }
                    else q[2] = A;
                } else {
                    q[0] = prev[0]; q[1] = prev[1]; q[2] = A; wr_rapid(w, q);
                    q[0] = cur[0]; q[1] = cur[1]; q[2] = A; wr_rapid(w, q);
                }
                B = A;
            }
            /* LAB_18019f251 */
            if (cann) wr_1025_pt(w, tp);
            world_to_view(w, av, off, off, 0x578);
            if (master) wr_83(w, cur, q, off, mask, (int16_t)I32(H[k->sp[si]].t, 0x68 + 0x25c), (int16_t)c40);
            wr_81(w, tp, cur, q, B, R, top, pz, dia);
        }
    }
    if (cnt) {                                                      /* l.288585-288618 */
        wr_80(w);
        if ((ob(w, 0x111) && ob(w, 0x2b1)) || up) {
            q[0] = cur[0]; q[1] = cur[1]; q[2] = C;
            if (ob(w, 0x111) && ob(w, 0x2b1) && A < C) { wr_rapid(w, q); B = C; }
            if (up && dne(B, A)) { q[0] = cur[0]; q[1] = cur[1]; q[2] = A; wr_rapid(w, q); }
        }
    }
    bd_free(blk, nb);
    tps_free(tps, ntp); free(pts); free(H);
    return 1;
refuse:
    tps_free(tps, ntp); free(pts); free(H);
    return 0;
}

/* ------------------------------------------------------------------------------------------------ the section */
/* the -3 record's _time32 (bnci_wr_eos @180092820 writes _time32()). MCAMUI_TEST_TIME (tests only: golden_lib.sh) fixes it so two saves
   of the same scene compare byte for byte - the value Mastercam writes is the save time either way */
static int32_t nciw_eos_time(void) { const char *t = getenv("MCAMUI_TEST_TIME"); return t && *t ? (int32_t)strtol(t, NULL, 10) : (int32_t)time(NULL); }
int nciw_section(const NciwPart *P, const NciwOp *o, const Move *m, int nm, NciwBuf *out, NciwStats *st, char *err, size_t errn) {
    W ww, *w = &ww; w_init(w, P, o, out, st);
    if (!w->op || w->opn < 0x1588) { snprintf(err, errn, "no operation record"); return 0; }
    if (op_is_router(w->opcode)) {                                  /* mcmill bnci_multi_drill: 83 + the canned-cycle records, from the
                                                                       op's points and head (M not used) */
        sos(w);
        if (!blockdrill_section(w, err, errn)) return 0;
        goto eos;
    }
    if (w->opcode == 0x88) {                                        /* FBM Drill's parent op: sos, this 1005, eos (FUN_1800b80c0, mm l.128588-128591; BnciFbmDrill 0x1800a0650) */
        sos(w); static const uint8_t tx[] = "FBM drilling toolpath"; wr_1005(w, 0x3ed, tx, sizeof tx - 1);
        goto eos;
    }
    if (nm < 1) { snprintf(err, errn, "no toolpath"); return 0; }
    if (op_is_lathe(w->opcode) || op_is_wire(w->opcode)) { snprintf(err, errn, "lathe / wire operations are not written (P4)"); return 0; }
    uint8_t r[NB];
    sos(w);
    if (op_is_drill(w->opcode)) {                                   /* mcmill bnci_drill: the canned-cycle records 80 / 81 / 82 / 100 */
        if (!drill_section(w, err, errn)) return 0;
        goto eos;
    }
    double first[3] = { m[0].p.x, m[0].p.y, m[0].p.z };
    if (w->opcode == 0x69) {                                        /* Slot Mill: FUN_1802177f0 (decomp/mcmill_all.c l.366949-366954) - the clearance height op +0x108
                                                                       (used or not), + the first record's z when op +0x110 (incremental) */
        double z1 = first[2]; for (int k = 0; k < nm; k++) if (!m[k].rapid) { z1 = m[k].p.z; break; }
        first[2] = od(w, 0x108) + (ob(w, 0x110) ? z1 : 0);
    }
    w->in_finish = nm > 0 && m[0].sof == 2;   /* pock_in_finish of the op's first section (Move.sof 2) */
    w->dyn_entry = (m[0].dent & 4) != 0;      /* dynEntry (Move.dent 4) */
    w->fin_ovr = (m[0].dent >> 3) & 3;
    if (w->opcode == 18) {
        if (m[0].rpm4) wr_4(w, 0, m[0].rpm4);                       /* FUN_180042070: bnci_wr_4 before wr_sof (l.46507-46517) */
        w->rpm_ovr = m[0].rpm4; w->cfeed = m[0].dent & 96;
    }
    sof(w, first);
    w->dyn_entry = 0; w->fin_ovr = 0; w->rpm_ovr = w->cfeed = 0;
    /* 2D High Speed entry feeds / speeds (formats/hst2d_entry_decode.md 3, 3.1): OutputMotionToBnci (decomp/mcmill_all.c l.468269-468296) reads
       LoadDynPockParm's third argument - [1] op +0x1608 (record 0x1670 Dwell before cut spindle speed), [3] op +0x1630 (record 0x1698 Ramp spindle
       speed), both 0 without op[0x1654] (record 0x16bc) - and the op rpm op +0x328; NCI 4 before the first record after an entry (Move.dent 2) when
       [3] != 0 and != the rpm (l.468490-468494, pass type local_53a 0). Dynamic Mill (style 0) moves only carry the marks (cam2d_dyn.c) */
    int dyn4 = w->opcode == 0x86 && ob(w, 0x1654) && oi(w, 0x1630) != 0 && oi(w, 0x1630) != oi(w, 0x328);
    /* the moves: one record each (mcmill gr_lin_mill -> bnci_wr_lin; the engines' arc records -> bnci_wr_arc). The markers -4 .. -7
       and the contour flags +0x40 / +0x58 the Mastercam engines write are NOT DECODED here (engine-specific; bnci_to_nci skips the
       markers): flags 0, no markers */
    ND("contour flags / section markers -4..-7 of the engine");
    if (o->f && o->f->ctl_arcfeed) ND("arc feed adjustment (AdjustArcFeedrates, calc_arc_feed)");
    /* ct_lin_mill @1808c9eb0 (Ghidra 2026-11-19, formats/nci_save.md 7.2): a line / rapid record is written only when x or y differs from
       prev_nc_pt or the depth from cur_depth by more than tol, or when DAT_18143d5be forces it - the move after a section-start block
       (stored: "1002 (p) 0 (p)"); arcs set prev_nc_pt too */
    double ltol = mc_systol_units(o->metric)->tol, px = 0, py = 0, pz = 0; int have = 0, force = 1;
    for (int k = 0; k < nm; k++) {
        const Move *q = &m[k];
        if (k > 0 && q->sof) force = 1;
        if (w->opcode == 0x86 && ob(w, 0x1654) && (q->dent & 1) && !(q->dent & 4) && !(k > 0 && q->sof) && k > 0)
            ND("the ramp spindle speed of an entry that does not start a pass (FUN_180045770 drops the -10 / sets dynEntry with no wr_sof)");
        if (k > 0 && q->rpm4) wr_4(w, 0, q->rpm4);
        if (dyn4 && (q->dent & 2)) {                                 /* bnci_wr_4(op +0x1608, (double) op rpm) @180090e30 (core_wr.c l.1463-1521) */
            if (k > 0 && q->sof) ND("an NCI 4 that is the first record of a pass (FUN_180045770 holds it until after the block, mm l.49236-49305)");
            wr_4(w, od(w, 0x1608), (double)oi(w, 0x328));
        }
        if (w->opcode != 0x13 && !(q->arc > 0 && !q->rapid && k > 0 && q->apl == 0) && !force && have && !q->cc
            && fabs(q->p.x - px) <= ltol && fabs(q->p.y - py) <= ltol && fabs(q->p.z - pz) <= ltol) {   /* (no record) */
            if (q->stopcc) { uint8_t z[NB]; rec0(w, z, 0x3ec); W32(z, 8, w->opid); put(w, z); }   /* stop_cc is the loop's, not the record's */
            continue;
        }
        /* ct_lin_mill's split of a rapid that changes both xy and depth (gcode 0, feed not -4, cur_depth valid): first ll_lin_move to the new
           point at the current depth when it goes down, else to the current point at the new depth - never diagonal; written before a
           queued section-start block (stored: "0 (old, 8) 0 (old, 10) [S 1002 (new, 10)] 0 (new, 10)") */
        if (w->opcode != 0x13 && q->rapid && have && (fabs(q->p.x - px) > ltol || fabs(q->p.y - py) > ltol) && fabs(q->p.z - pz) > ltol) {
            int down = q->p.z <= pz; double ex = down ? q->p.x : px, ey = down ? q->p.y : py, ez = down ? pz : q->p.z;
            memset(r, 0, NB); W16(r, 0, 0); W32(r, 4, w->opid); WD(r, 0x20, ex); WD(r, 0x28, ey); WD(r, 0x30, ez); WD(r, 0x38, -2.0);
            put(w, r); px = ex; py = ey; pz = ez;
        }
        if (k > 0 && q->sof) {                                       /* a pass's own section-start block (formats/nci_save.md 7): the same
                                                                        bnci_wr_sof as the op's first, at the pass's approach point */
            double fp[3] = { q->p.x, q->p.y, q->p.z }; w->in_finish = q->sof == 2; w->dyn_entry = (q->dent & 4) != 0; w->fin_ovr = (q->dent >> 3) & 3; sof(w, fp); w->dyn_entry = 0; w->fin_ovr = 0;
        }
        if (q->arc > 0 && !q->rapid && k > 0 && q->apl == 0) {      /* an engine arc record: its chords -> one bnci_wr_arc */
            int en = k, stc = q->stopcc; int16_t cc = q->cc, ctf = (int16_t)q->ctf;
            while (en + 1 < nm && m[en + 1].arc == q->arc && !m[en + 1].rapid) { en++; if (m[en].cc) cc = m[en].cc; ctf |= (int16_t)m[en].ctf; stc |= m[en].stopcc; }
            memset(r, 0, NB); W16(r, 0, q->cw ? 2 : 3); W32(r, 4, w->opid);
            W16(r, 0x18, 0); W16(r, 0x1a, cc);
            WD(r, 0x20, m[en].p.x); WD(r, 0x28, m[en].p.y); WD(r, 0x30, m[en].p.z);
            WD(r, 0x38, q->cx); WD(r, 0x40, q->cy); WD(r, 0x48, m[en].p.z);
            WD(r, 0x50, q->feed); W16(r, 0x58, ctf);   /* the contour flags (Move.ctf: Thread Mill) */
            /* +0x5a (bnci_wr_arc param_9; gr_arc_mill -> ct_arc_mill pass 0): 1 for a full circle - the engines' callers that set it are
               NOT DECODED; [inferred from the stored NCI: in every user part (630 / 14483 XY arcs) it is 1 exactly when the arc ends where
               it starts] - without it the post reads a zero-length arc (thread mill helices posted as G1 Z) */
            r[0x5a] = fabs(m[en].p.x - m[k - 1].p.x) < 1e-6 && fabs(m[en].p.y - m[k - 1].p.y) < 1e-6;
            put(w, r);
            if (cc == 140 || stc) { uint8_t z[NB]; rec0(w, z, 0x3ec); W32(z, 8, w->opid); put(w, z); }   /* stop_cc: bnci_wr_1004 (Move.stopcc) */
            px = m[en].p.x; py = m[en].p.y; pz = m[en].p.z; have = 1; force = 0;
            k = en; continue;
        }
        if (q->arc > 0 && q->apl != 0) ND("an XZ / YZ arc (written as its chords)");
        memset(r, 0, NB); W16(r, 0, q->rapid ? 0 : 1); W32(r, 4, w->opid);   /* bnci_wr_lin */
        W16(r, 0x18, (int16_t)q->cc);
        WD(r, 0x20, q->p.x); WD(r, 0x28, q->p.y); WD(r, 0x30, q->p.z);
        WD(r, 0x38, q->rapid ? -2.0 : q->feed);                      /* G0: -2 unless -2 / -3 / -4 already */
        W16(r, 0x40, (int16_t)q->ctf);                               /* the contour flags (Move.ctf: Thread Mill) */
        put(w, r);
        px = q->p.x; py = q->p.y; pz = q->p.z; have = 1; force = 0;
        if (q->cc == 140 || q->stopcc) { uint8_t z[NB]; rec0(w, z, 0x3ec); W32(z, 8, w->opid); put(w, z); }
    }
eos:                                                                /* bnci_wr_eos @180092820 */
    if (!op_is_multiax(w->opcode)) wr_refpt(w, 0);                  /* FUN_180096820(op, 0), the retract reference point, before bnci_wr_eos (mccore_filter.c l.3539-3546) */
    st->eos_off = (long)out->n;
    memset(r, 0, NB); W16(r, 0, -3); r[0xc] = (uint8_t)rec_flag(w->opcode); W32(r, 4, w->opid); W32(r, 0x18, w->opid);
    W32(r, 0x1c, nciw_eos_time());                              /* _time32 */
    put(w, r);
    return 1;
}

/* ------------------------------------------------------------------------------------------------ Probe ops (opcode 150) */
/* A Probe op's section as mcprobe writes it inside mccore's regeneration frame (formats/probe.md 15):
   -2 bnci_wr_sos, then mcprobe CProbeInterface::make_path @18001c400 (~/mastercam-re/work/probe/dump/mcprobe_all.c l.18974):
   - with moves: AddToolpathToMastercam @180012bc0 (l.12801) calls WriteOpHeader @18001ad10 (l.18006) before its first point =
     bnci_wr_sof(op, SToolGenInfo point) once (the flag is cleared), then each point through mccore wr_nci_3d_pt @1808ce600 ->
     ll_lin_move @1808ca690 -> bnci_wr_lin(gcode, zeroed ent, cc 0, feed, p, 0) (output_binary_nci set; the queued
     section-start block FUN_1808cd860 is the 1002 nciw's sof writes). The first point = the SToolGenInfo point = M[0].
   - no path (SToolGenInfo first still set, l.19080-19087): bnci_wr_1005(op, 0x410, "") -> one 1040 record, WriteOpHeader
     (bnci_wr_sof at the home point op +0x870), bnci_wr_lin(0, zeroed ent, 0, -2.0, home, 0), bnci_wr_1005(op, 0x411, "").
   Then -3 bnci_wr_eos. No tolerance filter (that is ct_lin_mill's, not wr_nci_3d_pt's): every point is a record. */
int nciw_probe_section(const NciwPart *P, const NciwOp *o, const NciwPt *m, int nm, int nopath, NciwBuf *out, NciwStats *st,
                       char *err, size_t errn) {
    W ww, *w = &ww; w_init(w, P, o, out, st);
    if (!w->op || w->opn < 0x1588) { snprintf(err, errn, "no operation record"); return 0; }
    if (w->opcode != 150) { snprintf(err, errn, "not a Probe operation"); return 0; }
    if (nm < 1) { snprintf(err, errn, "no point"); return 0; }
    uint8_t r[NB];
    sos(w);
    if (nopath) {
        static const uint8_t empty[1] = { 0 };
        wr_1005(w, 0x410, empty, 0);
        double h[3] = { m[0].xyz[0], m[0].xyz[1], m[0].xyz[2] };
        sof(w, h);
        memset(r, 0, NB); W16(r, 0, 0); W32(r, 4, w->opid); r[0xc] = (uint8_t)rec_flag(w->opcode);
        WD(r, 0x20, h[0]); WD(r, 0x28, h[1]); WD(r, 0x30, h[2]); WD(r, 0x38, -2.0); put(w, r);
        wr_1005(w, 0x411, empty, 0);
    } else {
        double first[3] = { m[0].xyz[0], m[0].xyz[1], m[0].xyz[2] };
        sof(w, first);
        for (int k = 0; k < nm; k++) {                              /* bnci_wr_lin @180094e50 */
            memset(r, 0, NB); W16(r, 0, m[k].g ? 1 : 0); W32(r, 4, w->opid); r[0xc] = (uint8_t)rec_flag(w->opcode);
            WD(r, 0x20, m[k].xyz[0]); WD(r, 0x28, m[k].xyz[1]); WD(r, 0x30, m[k].xyz[2]);
            double f = m[k].feed;
            if (!m[k].g && fabs(f + 2.0) >= fabs(mc_systol.tol) && fabs(f + 3.0) >= fabs(mc_systol.tol) && fabs(f + 4.0) >= fabs(mc_systol.tol)) f = -2.0;
            WD(r, 0x38, f);
            put(w, r);
        }
    }
    if (!op_is_multiax(w->opcode)) wr_refpt(w, 0);                  /* FUN_180096820(op, 0), the retract reference point, before bnci_wr_eos (mccore_filter.c l.3539-3546) */
    st->eos_off = (long)out->n;                                     /* bnci_wr_eos @180092820 */
    memset(r, 0, NB); W16(r, 0, -3); r[0xc] = (uint8_t)rec_flag(w->opcode); W32(r, 4, w->opid); W32(r, 0x18, w->opid);
    W32(r, 0x1c, nciw_eos_time());
    put(w, r);
    return 1;
}

/* ------------------------------------------------------------------------------------------------ Manual Entry (opcode 0x11) */
/* bnci_manual_entry's section: -2 bnci_wr_sos, one bnci_wr_1005 per line of LINES (each ended by '\n'; cam2d.c gen_manual) with the gcode
   1006 when op +0x14b8 (record 0x1520) is 0x3ee, else 1005 (decomp/mcmill_all.c l.284762), -3 bnci_wr_eos; no section start (the frame:
   decomp/mccore_filter.c l.3547) */
int nciw_manual_section(const NciwPart *P, const NciwOp *o, const char *lines, NciwBuf *out, NciwStats *st, char *err, size_t errn) {
    W ww, *w = &ww; w_init(w, P, o, out, st);
    if (!w->op || w->opn < 0x1550) { snprintf(err, errn, "no operation record"); return 0; }
    if (w->opcode != 0x11 || !lines) { snprintf(err, errn, "not a generated Manual Entry operation"); return 0; }
    uint8_t r[NB];
    int g = oh(w, 0x14b8) == 0x3ee ? 0x3ee : 0x3ed;
    sos(w);
    while (*lines) { const char *e = strchr(lines, '\n'); size_t n = e ? (size_t)(e - lines) : strlen(lines); wr_1005(w, g, (const uint8_t *)lines, n); lines += n + (e != NULL); }
    if (!op_is_multiax(w->opcode)) wr_refpt(w, 0);                  /* FUN_180096820(op, 0), the retract reference point, before bnci_wr_eos (mccore_filter.c l.3539-3546) */
    st->eos_off = (long)out->n;
    memset(r, 0, NB); W16(r, 0, -3); r[0xc] = (uint8_t)rec_flag(w->opcode); W32(r, 4, w->opid); W32(r, 0x18, w->opid);
    W32(r, 0x1c, nciw_eos_time());
    put(w, r);
    return 1;
}

/* ------------------------------------------------------------------------------------------------ lathe misc ops */
/* bnci_wr_l1016 @180093900 (decomp/nciw/core_wr.c l.2032): written when GetProdEnableBits() & 6 == 0 (taken: the stored sections hold it);
   +0xc = 1, +4 / +8 / +0x18 op id, +0x1c op +0x2e4, +0x1e opcode, +0x20 find_view_m(op +0x628) (no origin, unlike the mill 1016),
   +0x40 cc_computer_gcode(op +0x568), +0x42 op +0x602 (as read), +0x44 IsMetric, +0x46 op +0x332, +0x48 op[0x541], +0x50 op +0x2f8,
   +0x58 op +0x53c, +0x5c op[0x540], +0x60 op +0x544, +0x68 op +0x5d8 (its plane checked: GetPlanePtrByID / CheckOperationPlane - not
   ported, the id as read), +0x6a op +0xb90, +0x70 TapPitchCalculate, +0x64 / +0x78 op id unless op_is_xform */
static void wr_l1016(W *w, int metric) {
    uint8_t r[NB]; rec0(w, r, 0x3f8); r[0xc] = 1; W32(r, 8, w->opid);
    W32(r, 0x18, w->opid); W16(r, 0x1c, oh(w, 0x2e4)); W16(r, 0x1e, (int16_t)w->opcode);
    W16(r, 0x20, (int16_t)find_view(w, 0x628, 0x622));
    W16(r, 0x40, cc_computer_gcode(oh(w, 0x568), ob(w, 0x56a)));
    W16(r, 0x42, oh(w, 0x602)); W16(r, 0x44, (int16_t)(metric != 0)); W16(r, 0x46, oh(w, 0x332));
    W16(r, 0x48, ob(w, 0x541)); ocp(w, r, 0x50, 0x2f8, 8); W32(r, 0x58, oi(w, 0x53c)); W16(r, 0x5c, ob(w, 0x540));
    W32(r, 0x60, oi(w, 0x544)); W16(r, 0x68, oh(w, 0x5d8)); W16(r, 0x6a, oh(w, 0xb90));
    if (op_is_drill(w->opcode)) ND("lathe 1016 tap pitch (TapPitchCalculate)");
    WD(r, 0x70, 0);
    if (!op_is_xform(w->opcode)) { W32(r, 0x64, w->opid); W32(r, 0x78, w->opid); }
    put(w, r);
}
/* bnci_wr_l1020 @180093fe0 (Ghidra DecompAt 2026-12-03, mccore project ghidra_core): +0xc = 1, +4 / +8 op id; LATHEPROJECTCLASS::
   GetSetupStockSize(op[0x541], &len, &dia, &centre) 0x18010e090 -> +0x18 len, +0x20 = +0x28 dia, +0x30 / +0x38 / +0x40 the centre p_3d
   (x, 0, 0); +0x58 .. +0x68 0; +0x70 (int)(char)op[0x289]; +0x74 op +0x548; +0x96 OMgetOpMaterialName (TpMatList::MaterialByName; NULL or
   not found -> "NONE"), _mbsnbcpy_s 0x50. SETUP = len, dia, centre x (lathe_misc.c); MAT = the material name (NULL = none) */
static void wr_l1020(W *w, const double setup[3], const char *mat) {
    uint8_t r[NB]; rec0(w, r, 0x3fc); r[0xc] = 1; W32(r, 8, w->opid);
    WD(r, 0x18, setup[0]); WD(r, 0x20, setup[1]); WD(r, 0x28, setup[1]); WD(r, 0x30, setup[2]);
    W32(r, 0x70, (int32_t)(int8_t)ob(w, 0x289)); W32(r, 0x74, oi(w, 0x548));
    char mb[0x52]; snprintf(mb, sizeof mb, "%.*s", 0x50, mat && mat[0] ? mat : "NONE");
    mbcpy(r + 0x96, mb, 0x50);
    put(w, r);
}
/* the section of a lathe misc op (formats/lathe_part_handling.md 5 / 6; viewer/lathe_misc.c builds the op's own records): -2 bnci_wr_sos,
   the start records - NCIW_SOF_MT: CLNciFmt::lwr_sof_mt_miscops_no_tool 0x1800c0550 = bnci_wr_l1016, bnci_wr_l1020 (the Mill-Turn
   RegenOperation's, e.g. CMtSpindleGripTp::RegenOperation 0x1802108c0); NCIW_SOF_LMISC: CLNciFmt::lwr_sof_miscops 0x1800c0180 without a
   tool (op_is_lathe_misc_with_tool 0) = bnci_wr_l1016, bnci_wr_1025(op[0xae8], op +0xaea) @18008f9a0, bnci_wr_l1020 - then RECS (NRECS
   records of 0x370 bytes, gcode at +0, each through bnci_write_to_disk), -3 bnci_wr_eos */
int nciw_misc_section(const NciwPart *P, const NciwOp *o, int sofk, const double setup[3], const char *mat, const uint8_t *recs, int nrecs,
                      NciwBuf *out, NciwStats *st, char *err, size_t errn) {
    W ww, *w = &ww; w_init(w, P, o, out, st);
    if (!w->op || w->opn < 0x1588) { snprintf(err, errn, "no operation record"); return 0; }
    uint8_t r[NB];
    sos(w);
    wr_l1016(w, o->metric);
    if (sofk == NCIW_SOF_LMISC) wr_1025(w);
    wr_l1020(w, setup, mat);
    for (int k = 0; k < nrecs; k++) { memcpy(r, recs + (size_t)k * NB, NB); put(w, r); }
    if (!op_is_multiax(w->opcode)) wr_refpt(w, 0);                  /* FUN_180096820(op, 0), the retract reference point, before bnci_wr_eos (mccore_filter.c l.3539-3546) */
    st->eos_off = (long)out->n;                                     /* bnci_wr_eos @180092820 */
    memset(r, 0, NB); W16(r, 0, -3); r[0xc] = (uint8_t)rec_flag(w->opcode); W32(r, 4, w->opid); W32(r, 0x18, w->opid);
    W32(r, 0x1c, nciw_eos_time());
    put(w, r);
    return 1;
}
/* ------------------------------------------------------------------------------------------------ the lathe section start (POST-LNCI) */
/* CLNciFmt::lwr_sof_opcode 0x1800c0960 (formats/lathe_nci_records.md 3.1): 1011 1012 1013 1014 1016 1017 1025 1027 1020, the tool records
   (WriteLToolInfoToNci), bnci_wr_views, 20800, 1002 - each lathe writer of decomp/nciw/core_lathe_wr.c */
static void wr_l1011(W *w, const NciwLathe *L) {                    /* bnci_wr_l1011 0x180093300 */
    uint8_t r[NB]; rec0(w, r, 0x3f3); r[0xc] = 1; W32(r, 8, w->opid);
    if (ob(w, 0x780)) ocp(w, r, 0x18, 0x7b0, 80);
    else for (int i = 0; i < 10; i++) WD(r, 0x18 + 8 * i, L->misc_real ? L->misc_real(L->misc_page, i + 12) : 0);   /* InitToPostText 12-21 */
    put(w, r);
}
static void wr_l1012(W *w, const NciwLathe *L) {                    /* bnci_wr_l1012 0x180093490 */
    uint8_t r[NB]; rec0(w, r, 0x3f4); r[0xc] = 1; W32(r, 8, w->opid);
    if (ob(w, 0x780)) ocp(w, r, 0x18, 0x784, 40);
    else for (int i = 0; i < 10; i++) W32(r, 0x18 + 4 * i, L->misc_int ? (int32_t)L->misc_int(L->misc_page, i + 1) : 0);   /* InitToPostText 1-10 */
    put(w, r);
}
static void wr_l1013(W *w, int opc) {                               /* bnci_wr_l1013 0x180093600 (op +4 := OPC around it: lwr_sof_opcode's param_3) */
    uint8_t r[NB]; rec0(w, r, 0x3f5); r[0xc] = 1;
    W16(r, 0x18, cc_control_gcode(oh(w, 0x568), ob(w, 0x56a)));
    ocp(w, r, 0x20, 0x4c0, 8);
    char t[0x106]; size_t n = 0; while (n < 0x104 && ob(w, 0x336 + (int)n)) { t[n] = (char)ob(w, 0x336 + (int)n); n++; } t[n] = 0;   /* "" -> DAT_180d00db4 */
    mbcpy(r + 0x52, t, 0x103);
    int v = oh(w, 0x572);
    double org[3] = { od(w, 0x5c0), od(w, 0x5c8), od(w, 0x5d0) }, ov[3]; world_to_view(w, v, org, ov, 0x578);
    WD(r, 0x38, ov[0]); WD(r, 0x40, ov[1]); WD(r, 0x48, ov[2]);
    W16(r, 0x32, (int16_t)v);
    W16(r, 0x50, fn_a1ea0(opc));                                    /* FUN_1800a1ea0(op +4 = the dispatch opcode) */
    W32(r, 0x158, w->opid);
    put(w, r);
}
static void wr_l1014(W *w, int gcode) {                             /* bnci_wr_l1014 0x1800937a0 (mcViews[op +0x572]) / l1017 0x180093bd0 (mcViews[1]) */
    uint8_t r[NB]; rec0(w, r, gcode); r[0xc] = 1; W32(r, 8, w->opid);
    if (gcode == 0x3f6) ocp(w, r, 0x18, 0x578, 72);                 /* ours: the op's Tplane matrix for view op +0x572 */
    else { static const double I3[9] = { 1, 0, 0, 0, 1, 0, 0, 0, 1 }; for (int k = 0; k < 9; k++) WD(r, 0x18 + 8 * k, I3[k]); }
    put(w, r);
}
static void wr_l1025(W *w) {                                        /* bnci_wr_l1025 0x1800941e0(op, op[0xae8], op +0xaea) */
    uint8_t r[NB]; rec0(w, r, 0x401); r[0xc] = 1; W32(r, 8, w->opid);
    if (ob(w, 0xae8)) ocp(w, r, 0x18, 0xaea, 40);
    put(w, r);
}
static void wr_l20800(W *w) {                                       /* bnci_wr_l20800 0x180094700: +0x18 = 0 */
    uint8_t r[NB]; rec0(w, r, 20800); r[0xc] = (uint8_t)rec_flag(w->opcode); W32(r, 8, w->opid);
    put(w, r);
}
static void wr_l1002(W *w, const double first[3], const double home[3], double ss, int16_t dir) {   /* bnci_wr_l1002 0x180092d60 */
    uint8_t r[NB]; rec0(w, r, 0x3ea); r[0xc] = 1;
    W32(r, 0x18, oi(w, 0xf8)); W32(r, 0x1c, oi(w, 0xfc)); W32(r, 0x20, oi(w, 0x100)); W32(r, 0x24, oi(w, 0x2e0)); W32(r, 0x28, oi(w, 0x30c));
    WD(r, 0x30, oi(w, 0x548) < 1 ? 5000.0 : (double)oi(w, 0x548));
    W16(r, 0x38, oh(w, 0x4b8)); W32(r, 0x40, (int32_t)ss); ocp(w, r, 0x48, 0x310, 8); W16(r, 0x50, oh(w, 0x330));
    WD(r, 0x58, first[0]); WD(r, 0x60, first[1]); WD(r, 0x68, first[2]);
    WD(r, 0x70, home[0]); WD(r, 0x78, home[1]); WD(r, 0x80, home[2]);   /* CLNciFmt::get_lhome_pos_nci 0x1800bf4d0: the caller's */
    W16(r, 0x88, dir);
    put(w, r);
}
/* lwr_sof_opcode's records (decomp/mclathe_all.c l.132769: 1011 1012 1013 (op +4 := OPC) 1014 1016 1017 1025 1027 1020, WriteLToolInfoToNci,
   bnci_wr_views, code_ss, 20800, fmt +0x2938 := GetPosition, 1002 with FIRST); returns the 1002's offset in the section (add_rapid_to_tool_change
   rewrites its +0x58 .. from the next move) */
static long lsof_body(W *w, const NciwLathe *L, int opc, const double first[3]) {
    uint8_t r[NB];
    wr_l1011(w, L); wr_l1012(w, L); wr_l1013(w, opc); wr_l1014(w, 0x3f6); wr_l1016(w, w->o->metric); wr_l1014(w, 0x3f9);
    wr_l1025(w); wr_1027(w); wr_l1020(w, L->setup, L->mat);
    for (int k = 0; k < L->ntool; k++) { memcpy(r, L->tool + (size_t)k * NB, NB); put(w, r); }
    wr_views(w);
    /* code_ss 0x1800bf030(op +0x328 rpm, op[0x32d] css): ss = |rpm|, negative for CSS; dir = the sign of rpm */
    int32_t rpm = oi(w, 0x328); double ss = rpm < 0 ? -(double)rpm : (double)rpm; if (ob(w, 0x32d)) ss = -ss;
    int16_t dir = rpm < 0 ? -1 : rpm > 0 ? 1 : 0;
    wr_l20800(w);
    long at = (long)w->out->n;
    wr_l1002(w, first, L->home, ss, dir);
    return at;
}
int nciw_lathe_sof(const NciwPart *P, const NciwOp *o, const NciwLathe *L, NciwBuf *out, NciwStats *st, char *err, size_t errn) {
    W ww, *w = &ww; w_init(w, P, o, out, st);
    if (!w->op || w->opn < 0x1588) { snprintf(err, errn, "no operation record"); return 0; }
    sos(w);
    lsof_body(w, L, w->opcode, L->first);
    return 1;
}

/* the lathe section's moves and its end (POST-LNCI 3). M in the NCI frame of a lathe op computed here (CamOp.lrec: p.x = lathe Z, p.y = lathe X,
   lathe_rapid.c lr_plane); each move one record (formats/lathe_nci_records.md 2.1): bnci_wr_llin 0x180094fb0 - 0 / 1, +0x18 the cutter comp
   argument, +0x20 / +0x28 / +0x30 XY_to_lathe (X, 0, Z), +0x38 feed, +0x40 the flag word; bnci_wr_larc 0x180094ce0 - 2 CW / 3 CCW, +0x18 the plane
   code 2, +0x1a the comp argument, +0x20 / +0x28 / +0x30 the end (X, Z, -Y), +0x38 / +0x40 the centre (X, Z), +0x50 feed, +0x58 the flag word.
   Then -3 bnci_wr_eos @180092820. The other records the engines write between the moves (Move carries none of them: canned 1025 / 4 / 1009,
   200 / 201, 81 / 82, the canned rough's records) are refused */
/* XY_to_lathe 0x1800ee0e0 (mcmachinedef; flag false) = wcs_to_lathe 0x1800ee4d0: out = world_to_view(view_to_world(p, A) - B.origin, B), p lifted
   to z0 = world_to_view(A.origin, A).z (A = op +0x6d0, B = the tool plane op +0x570). Its Y (record +0x28; an arc's +0x30 = -Y, wr_arc_move) is
   0 for a lathe plane, but its SIGN is IEEE's: world_to_view 0x180341b30 sums (m[3] w.x + m[4] w.y) + m[5] w.z (view_to_world 0x180341520 the
   identity for A < 2), so 0 * a negative coordinate gives -0 (TUTORIAL op 2, tool plane 13 = rows (0,-1,0)(0,0,-1)(1,0,0): Y = -0 exactly where
   Z < 0). Here w is rebuilt from the record's X / Z (the rows of a lathe tool plane are signed unit vectors, so exactly) and w.z = z0 - B.origin.z.
   Returns 0 when the planes are not of that form (Y then +0, as before) */
typedef struct { int ok; double m[9]; int c0, c2; double s0, s2, wz; } LathY;
static void lathy_init(W *w, LathY *L) {
    memset(L, 0, sizeof *L);
    int va = oh(w, 0x6d2), vb = oh(w, 0x572);
    if (va >= 2) return;                                             /* view_to_world of a view >= 2: not needed by the corpus [ND] */
    if (vb < 2) { double I[9] = { 1, 0, 0, 0, 1, 0, 0, 0, 1 }; memcpy(L->m, I, sizeof I); }
    else if (!mcam_std_view(vb, L->m)) for (int k = 0; k < 9; k++) L->m[k] = od(w, 0x578 + 8 * k);
    double ao[3] = { od(w, 0x720), od(w, 0x728), od(w, 0x730) }, az[3];
    world_to_view(w, va, ao, az, 0x6d8);
    L->wz = az[2] - od(w, 0x5d0);
    L->c0 = L->c2 = -1;
    for (int c = 0; c < 3; c++) { if (fabs(L->m[c]) == 1) { L->c0 = c; L->s0 = L->m[c]; } if (fabs(L->m[6 + c]) == 1) { L->c2 = c; L->s2 = L->m[6 + c]; } }
    if (L->c0 < 0 || L->c2 < 0 || L->c0 == 2 || L->c2 == 2 || L->c0 == L->c2 || fabs(L->m[5]) != 1) return;
    for (int c = 0; c < 3; c++) { if (c != L->c0 && L->m[c] != 0) return; if (c != L->c2 && L->m[6 + c] != 0) return; if (c != 2 && L->m[3 + c] != 0) return; }
    L->ok = 1;
}
static double lathy(const LathY *L, double X, double Z) {
    if (!L->ok) return 0.0;
    double v[3]; v[2] = L->wz;
    v[L->c0] = X == 0 ? 0.0 : L->s0 * X; v[L->c2] = Z == 0 ? 0.0 : L->s2 * Z;   /* (a zero of w: +0, x - x in round to nearest) */
    return L->m[3] * v[0] + L->m[4] * v[1] + L->m[5] * v[2];
}
static void wr_lmove(W *w, const Move *mv, double rapid_feed, int16_t ctf, const LathY *L) {
    uint8_t r[NB];
    if (!mv->arc) {
        rec0(w, r, mv->rapid ? 0 : 1); r[0xc] = 1;
        W16(r, 0x18, (int16_t)mv->cc);
        double fd = mv->rapid && mv->feed == 0.0 ? rapid_feed : mv->feed;   /* gr_lin_move 0x1800bf810: gcode 0 and feed 0 -> RapidFeedrate(op) */
        WD(r, 0x20, mv->p.y); WD(r, 0x28, lathy(L, mv->p.y, mv->p.x)); WD(r, 0x30, mv->p.x); WD(r, 0x38, fd); W16(r, 0x40, ctf);
    } else {
        rec0(w, r, mv->cw ? 2 : 3); r[0xc] = 1;
        W16(r, 0x18, 2); W16(r, 0x1a, (int16_t)mv->cc);
        WD(r, 0x20, mv->p.y); WD(r, 0x28, mv->p.x); WD(r, 0x30, -lathy(L, mv->p.y, mv->p.x)); WD(r, 0x38, mv->cy); WD(r, 0x40, mv->cx);
        WD(r, 0x50, mv->feed); W16(r, 0x58, ctf);
    }
    put(w, r);
}
/* the op record as CLGrooveTp::finish_one_cut 0x180063f90 has it while it calls lwr_sof_opcode(op, machine, 0x3d, 1) (decomp/mclathe_all.c
   l.71160-71192): op +0x30c := prm_groove_finish +0x20 in the cases of prm +0x24 (NOT PORTED: the engine refuses it), else op +0x30c; op[0x15d0]:
   op +0x310 := op +0x15d8 (sign bit flipped when op[0x15e0] == 'R'), op[0x32e] := (op[0x15e0] == 'S'); op[0x15e1]: op +0x328 := op +0x15e4,
   negated when the old op +0x328 < 0, op[0x32d] := op[0x15e8]. 0 = refused (ERR) */
static int groove_finish_rec(const NciwOp *o, uint8_t *cp, char *err, size_t errn) {
    memcpy(cp, o->rec, o->recn); uint8_t *O = cp + 0x68;
    if (O[0x1430 + 0x24]) { snprintf(err, errn, "Lathe Groove finish block: the finish's second tool offset (prm +0x24) NOT PORTED"); return 0; }
    if (O[0x15d0]) { double f = D(O, 0x15d8); if (O[0x15e0] == 'R') f = -f; memcpy(O + 0x310, &f, 8); O[0x32e] = O[0x15e0] == 'S'; }
    if (O[0x15e1]) { int32_t r = I32(O, 0x15e4); if (I32(O, 0x328) < 0) r = -r; memcpy(O + 0x328, &r, 4); O[0x32d] = O[0x15e8]; }
    return 1;
}
/* the offset of the section's last 1002 record (the one fmt +0x2938 points at), -1 none */
static long last_1002(const NciwBuf *b) {
    long at = -1;
    for (size_t k = 0; k + 4 <= b->n;) { uint16_t u; memcpy(&u, b->b + k, 2); if (I16(b->b + k + 2, 0) == 0x3ea) at = (long)k; k += 2u + u; }
    return at;
}
int nciw_lathe_moves(const NciwPart *P, const NciwOp *o, const NciwLathe *Lt, const Move *m, int nm, double rapid_feed, NciwBuf *out, NciwStats *st, char *err, size_t errn) {
    W ww, *w = &ww; w_init(w, P, o, out, st);
    if (!w->op || w->opn < 0x1588) { snprintf(err, errn, "no operation record"); return 0; }
    for (int i = 0; i < nm; i++) {
        if (m[i].rpm4 || m[i].stopcc || (m[i].dent && m[i].dent != 200 && m[i].dent != 81 && m[i].dent != -1)) { snprintf(err, errn, "move %d: a record other than a lathe move (rpm4 / stopcc / dent) NOT PORTED", i + 1); return 0; }
        if (m[i].dent == 200 && (!Lt || !Lt->thr)) { snprintf(err, errn, "move %d: the thread cycle's values are missing", i + 1); return 0; }
        if (m[i].dent == 81 && (!Lt || !Lt->drl_hz)) { snprintf(err, errn, "move %d: the drill cycle's hole Z is missing", i + 1); return 0; }
        if (m[i].sof && (m[i].sof != 0x3d || w->opcode != 0x44)) { snprintf(err, errn, "move %d: a section-start block with opcode %d in an op %d NOT PORTED", i + 1, m[i].sof, w->opcode); return 0; }
    }
    /* FixClearanceCFlags (CTpLatheClearance 0x180209bf0) is run when the op is made, before any clearance pass: lathe_rapid.c
       lathe_fix_clearance_cflags; the moves come here with its flags (cam2d.c lathe_start_end_rapids) */
    LathY L; lathy_init(w, &L);
    uint8_t r[NB];
    long tc = last_1002(out);                                        /* fmt +0x2938, fmt +0x292e = 0x3ea: the 1002 the next move completes */
    uint8_t *cp = NULL;
    for (int i = 0; i < nm; i++) {
        if (m[i].dent == -1) continue;                               /* wr_ldrill_cycle's Zc -> Zr and Zr -> depth lines: draw_llin_move only */
        if (m[i].sof) {                                              /* a block inside the section (LfinMove.blk; lathe_groove.c finish_one_cut) */
            if (!Lt) { snprintf(err, errn, "move %d: a section-start block without the section's start records", i + 1); free(cp); return 0; }
            if (!cp) cp = malloc(o->recn);
            if (!groove_finish_rec(o, cp, err, errn)) { free(cp); return 0; }
            const uint8_t *op0 = w->op; w->op = cp + 0x68;
            static const double z3[3] = { 0, 0, 0 };                 /* bnci_wr_l1002's first position (0, 0, 0) until add_rapid_to_tool_change */
            tc = lsof_body(w, Lt, m[i].sof, z3);
            w->op = op0;
        }
        int16_t ctf = (int16_t)m[i].ctf;
        wr_lmove(w, &m[i], rapid_feed, ctf, &L);
        if (tc >= 0) {                                               /* add_rapid_to_tool_change 0x1800be5e0 (gr_lin_move / wr_arc_move while fmt +0x292e
                                                                        == 0x3ea): the 1002's +0x58 .. +0x68 := XY_to_lathe(the move's point) */
            double v[3] = { m[i].p.y, lathy(&L, m[i].p.y, m[i].p.x), m[i].p.x };
            memcpy(out->b + tc + 2 + 0x58, v, 24);
            tc = -1;
        }
        if (m[i].dent == 200) {                                      /* CLNciFmt::wr_thread_cycle 0x1800c2c50 after its G0: bnci_wr_l200 0x1800943b0, bnci_wr_l201
                                                                        0x180094520 (decomp/nciw/core_lathe_wr.c l.1374 / l.1452; +4 cur_op, +0xc 1) */
            const double *t = Lt->thr;
            rec0(w, r, 200); r[0xc] = 1;
            W16(r, 0x18, (int16_t)t[0]); WD(r, 0x20, t[1]); WD(r, 0x28, t[2]); W16(r, 0x30, (int16_t)t[3]); WD(r, 0x38, t[4]); WD(r, 0x40, t[5]);
            W16(r, 0x48, (int16_t)(int8_t)t[6]); W16(r, 0x4a, (int16_t)t[7]);
            put(w, r);
            rec0(w, r, 0xc9); r[0xc] = 1;
            for (int k = 0; k < 10; k++) WD(r, 0x18 + 8 * k, t[8 + k]);
            W16(r, 0x68, (int16_t)t[18]); r[0x6a] = (uint8_t)(int8_t)t[19]; WD(r, 0x70, t[20]);
            put(w, r);
        }
        if (m[i].dent == 81) {                                       /* CLNciFmt::wr_ldrill_cycle 0x1800c2150 (decomp/mclathe_all.c l.133709) after its G0 to (Zc, X):
                                                                        bnci_wr_l82(ent, ent +0x1280) then bnci_wr_l81(ent, (depth, X), (Zc, X), A, R) (formats/lathe_nci_records.md 2.4) */
            /* the displayed lines after it (Move.dent -1): Zc -> Zr rapid, Zr -> depth feed; a zero-length one is not there */
            int k = 0; while (i + 1 + k < nm && m[i + 1 + k].dent == -1 && k < 2) k++;
            const uint8_t *O = w->op; double X = m[i].p.y, zc = m[i].p.x, zr = zc, dp = zc, hz = *Lt->drl_hz;
            if (k == 2) { zr = m[i + 1].p.x; dp = m[i + 2].p.x; }
            else if (k == 1 && m[i + 1].rapid) zr = dp = m[i + 1].p.x;
            else if (k == 1) dp = m[i + 1].p.x;
            rec0(w, r, 82); W32(r, 8, I32(o->rec, 0x34)); r[0xc] = 1;
            if (O[0x1268]) memcpy(r + 0x18, O + 0x1218, 80);          /* the ten doubles only when ent[0x12d0] */
            put(w, r);
            /* A / R: |Zc| / |Zr|, the sign flipped when (v - hole Z) * (v - depth) <= -1e-12 (GetProdEnableBits() bit 8 clear: as measured) */
            double A = fabs(zc), R = fabs(zr);
            if ((zc - hz) * (zc - dp) <= -1e-12) A = -A;
            if ((zr - hz) * (zr - dp) <= -1e-12) R = -R;
            rec0(w, r, 81); r[0xc] = 1;
            W16(r, 0x18, I16(O, 0x11c0)); WD(r, 0x20, X); WD(r, 0x28, 0.0); WD(r, 0x30, dp); WD(r, 0x38, D(O, 0x11e8)); WD(r, 0x40, D(O, 0x310));
            for (int k = 0; k < 4; k++) WD(r, 0x48 + 8 * k, D(O, 0x11c8 + 8 * k));
            WD(r, 0x68, A); WD(r, 0x70, R); WD(r, 0x80, D(O, 0x11f0)); WD(r, 0x88, X); WD(r, 0x90, 0.0); WD(r, 0x98, zc);
            put(w, r);
            i += k;
        }
    }
    if (Lt && Lt->nprof > 0) {
        /* CLatheToolpath::write_canned_profile 0x1801d12a0 (decomp/mclathe_all.c, after bnci_lcanrgh's SendLToolHome l.194547-194565):
           set_hidden_toolpath(op, 1) 0x1800c0fc0 -> bnci_wr_1040 0x1800903b0 (fmt +0x292c was 0); the 999 record (+0x18 op id, +0x1c 0xc9, +0x1e
           op[0x11b8]); op +4 := 0xc9 around lwr_sof_opcode(op, machine, 0xc9, 0) (the start chain, its 1002 completed by the next move:
           add_rapid_to_tool_change); prev_nc_pt := 1e38; enter_contour's move to the start; get_previous_move, bnci_wr_l1018 0x180093d30
           (+0x1c op id, +0x28 1), that move written again; the profile (vftable +0x30); exit_contour; bnci_wr_l1019 0x180093ea0 (the same
           fields); AddCtourFlagsLathe (in CamOp.lcan's flags); set_hidden_toolpath(op, 0) -> bnci_wr_1041 0x1800904b0.
           bnci_wr_1040 / 1041 (decomp/nciw/core_wr_1040.c): +4 / +8 op id, +0xc 0 */
        const Move *pf = Lt->prof; int np = Lt->nprof;
        if (np < 2 || !pf[0].rapid || !pf[1].rapid) { snprintf(err, errn, "the canned profile section does not start with its start point twice"); free(cp); return 0; }
        rec0(w, r, 0x410); W32(r, 8, w->opid); put(w, r);
        rec0(w, r, 999); W32(r, 0x18, w->opid); W16(r, 0x1c, 0xc9); W16(r, 0x1e, ob(w, 0x11b8)); put(w, r);
        if (!cp) cp = malloc(o->recn);
        memcpy(cp, o->rec, o->recn); W16(cp + 0x68, 4, 0xc9);
        const uint8_t *op0 = w->op; int opc0 = w->opcode; w->op = cp + 0x68; w->opcode = 0xc9;
        static const double z3[3] = { 0, 0, 0 };
        tc = lsof_body(w, Lt, 0xc9, z3);
        for (int i = 0; i < np; i++) {
            wr_lmove(w, &pf[i], rapid_feed, (int16_t)pf[i].ctf, &L);
            if (tc >= 0) { double v[3] = { pf[i].p.y, lathy(&L, pf[i].p.y, pf[i].p.x), pf[i].p.x }; memcpy(out->b + tc + 2 + 0x58, v, 24); tc = -1; }
            if (i == 0) { rec0(w, r, 0x3fa); W32(r, 8, w->opid); r[0xc] = 1; W32(r, 0x1c, w->opid); W16(r, 0x28, 1); put(w, r); }
        }
        rec0(w, r, 0x3fb); W32(r, 8, w->opid); r[0xc] = 1; W32(r, 0x1c, w->opid); W16(r, 0x28, 1); put(w, r);
        w->op = op0; w->opcode = opc0;
        rec0(w, r, 0x411); W32(r, 8, w->opid); put(w, r);
    }
    free(cp);
    st->eos_off = (long)out->n;                                     /* bnci_wr_eos @180092820 */
    memset(r, 0, NB); W16(r, 0, -3); r[0xc] = (uint8_t)rec_flag(w->opcode); W32(r, 4, w->opid); W32(r, 0x18, w->opid);
    W32(r, 0x1c, nciw_eos_time());
    put(w, r);
    return 1;
}

/* the material name of the machine group (the root of the op's group op +0x28c; OMgetOpMaterialName's body is not dumped - the stored
   misc ops (op +0x554 = 0) carry their machine group's material, cam_cli lmisc-nci) +0x11d0; NULL = none */
const char *nciw_op_material(const NciwPart *P, const uint8_t *op) {
    const uint8_t *g = machine_group_of(P, I32(op, 0x28c));
    return g && g[0x11d0] ? (const char *)g + 0x11d0 : NULL;
}

/* ------------------------------------------------------------------------------------------------ Q24 naming */
void nciw_check_suffix(const char *in, char *out, size_t outn) {  /* CPostFileUtil::CheckNcSuffix @180077610 */
    char t[0x110]; snprintf(t, sizeof t, "%s", in ? in : "");
    char *a = t; while (*a == '.' ) a++;                            /* Trim('.') (@0x18020fea8 ".") */
    size_t L = strlen(a); while (L && a[L - 1] == '.') a[--L] = 0;
    while (*a && isspace((unsigned char)*a)) a++;                    /* Trim() */
    L = strlen(a); while (L && isspace((unsigned char)a[L - 1])) a[--L] = 0;
    if (!*a) { if (outn) out[0] = 0; return; }
    snprintf(out, outn, ".%s", a);                                  /* Format(".%s" @0x180215538) */
}
void nciw_nc_name(const uint8_t *oprec, uint32_t n, const char *dir, const char *suffix, char *out, size_t outn) {
    /* reduce_filename: the base name of op +0x170 (record +0x1d8), no directory, no extension */
    char nci[0x106] = ""; size_t k = 0;
    while (k < 0x104 && 0x1d8 + k < n && oprec[0x1d8 + k]) { nci[k] = (char)oprec[0x1d8 + k]; k++; } nci[k] = 0;
    const char *b = nci; for (const char *p = nci; *p; p++) if (*p == '\\' || *p == '/' || *p == ':') b = p + 1;
    char base[0x106]; snprintf(base, sizeof base, "%s", b);
    char *dot = strrchr(base, '.'); if (dot) *dot = 0;
    size_t dl = strlen(dir);
    const char *sep = !dl || dir[dl - 1] == '/' || dir[dl - 1] == '\\' ? "" : "/";   /* ours: no folder = the current one */
    /* build_filename: suffix without a leading '.' gets one */
    snprintf(out, outn, "%s%s%s%s%s", dir, sep, base, suffix && suffix[0] && suffix[0] != '.' ? "." : "", suffix ? suffix : "");
}

/* ------------------------------------------------------------------------------------------------ the app's ops (ours: glue) */
#include "mcam_saveops.h"
#include <sys/stat.h>
static const char *ncname_of(const uint8_t *rec, uint32_t n, char *b) {   /* op +0x170 (record +0x1d8) */
    size_t k = 0; while (k < 0x104 && 0x1d8 + k < n && rec[0x1d8 + k]) { b[k] = (char)rec[0x1d8 + k]; k++; } b[k] = 0; return b;
}
void nciw_view_free(NciwView *v) {
    if (!v) return;
    for (int i = 0; i < v->nbufs; i++) free(v->bufs[i]);
    free(v->bufs); free(v->G.ops); memset(v, 0, sizeof *v);
}
static void keep_buf(NciwView *v, void *p) { v->bufs = realloc(v->bufs, sizeof *v->bufs * (size_t)(v->nbufs + 1)); v->bufs[v->nbufs++] = p; }
int (*nciw_xform_fn)(McamFile *g, McamFile *vf, int index, uint8_t **out, size_t *outn, char *err, size_t errn);   /* cam_xformop.c xfop_from_view (set by core_ui
   cui_xformop.c: the command line tools make no Transform ops) */
extern int mcam_post_image(const McamFile *F, const char *path, char *msg, size_t msgn) __attribute__((weak));
#include "lathe_nciw.h"
/* TMUI-6: the part's open finish FUN_1802d1b60 -> FUN_1802a8ce0 (decomp/mccore_dbread.c l.7096-7166) rewrote every stored op's +0x170
   (record +0x1d8) whose folder is not its own machine group's NCI folder (GetRootGroup(op +0x28c) -> CCNCMachine::NCIPrefix(1)) in the
   database (SetOperation(op, 0, 1)), so everything that reads op +0x170 after it - bnci_to_nci's NC file grouping (mp/nci_ascii.c,
   [N] _mbsicmp(op +0x170)), AssignToolChanges, the post's 15107, InitOperation's copy into a new op - sees the rewritten name. Ours keeps
   the part's records as read (the save writes them unchanged); the view carries the rewritten name (mcam_nci_rebase_fn = core_ui
   cui_ncname.c ncn_rebase_stored: each op with its own machine group's folder; a new op's name is in that folder already). Without it a
   stored op named in another machine's folder and a new op named in this host's were two NC files in one stream (the stored ops' 1003 /
   end of program, then the new op without its start: stockplanes gp_mppost_refused) */
static void nciw_view_rebase(NciwView *v) {
    if (!mcam_nci_rebase_fn) return;
    for (int i = 0; i < v->G.nops; i++) {
        Op *o = &v->G.ops[i]; char nb[0x420];
        if (!o->raw || o->raw_n < 0x5c0) continue;
        int32_t g = (int32_t)(o->raw[0x5bc] | o->raw[0x5bd] << 8 | o->raw[0x5be] << 16 | (uint32_t)o->raw[0x5bf] << 24);   /* its machine group */
        mcam_nci_rebase_fn((const char *)o->raw + 0x1d8, 0x104, g, nb, sizeof nb);
        if (strnlen(nb, 0x104) >= 0x104 || !strncmp(nb, (const char *)o->raw + 0x1d8, 0x104)) continue;
        uint8_t *c = malloc(o->raw_n); memcpy(c, o->raw, o->raw_n);
        memset(c + 0x1d8, 0, 0x104); memcpy(c + 0x1d8, nb, strlen(nb));
        keep_buf(v, c); o->raw = c;
    }
}
int nciw_view(McamFile *F, CamOp **camops, int ncamops, int metric, NciwView *v, char *err, size_t errn) {
    memset(v, 0, sizeof *v);
    v->G = *F;
    v->G.ops = malloc(sizeof(Op) * (size_t)(F->nops + 1)); memcpy(v->G.ops, F->ops, sizeof(Op) * (size_t)F->nops);
    int n = 0; CamOp **mine = malloc(sizeof *mine * (size_t)(ncamops + 1)); int *at = malloc(sizeof(int) * (size_t)(ncamops + 1));
    for (int i = 0; i < F->nops; i++) for (int j = 0; j < ncamops; j++) if (camops[j]->op_index == i) { mine[n] = camops[j]; at[n++] = i; }
    int nmade0 = 0; for (int i = 0; i < F->nops; i++) nmade0 += F->ops[i].made && F->ops[i].opcode == 4;
    if (!n && !nmade0) { free(mine); free(at); nciw_view_rebase(v); return 1; }
    uint8_t **rec = calloc((size_t)n, sizeof *rec), **tl = calloc((size_t)n, sizeof *tl); uint32_t *recn = calloc((size_t)n, 4), *tln = calloc((size_t)n, 4);
    uint8_t **tp = calloc((size_t)n, sizeof *tp); uint32_t *tpn = calloc((size_t)n, 4);   /* drill points (bnci_drill's tp list) */
    struct stat sb; const char *src = F->path[0] && stat(F->path, &sb) == 0 ? F->path : NULL;
    char msg[700] = "";
    int ok = !n || mcam_op_records_tp(src, F, mine, n, rec, recn, tl, tln, tp, tpn, msg, sizeof msg);
    /* OPD-6 (cam2d.h CamOp.edit): a clean op whose record has other values than its NCI - the section from the op, its record as the save writes it */
    uint8_t **vrec = calloc((size_t)n + 1, sizeof *vrec); int nkv = 0; CamOp **kv = malloc(sizeof *kv * (size_t)(n + 1)); int *kat = malloc(sizeof(int) * (size_t)(n + 1));
    for (int k = 0; k < n; k++) if (mine[k]->edit && !mine[k]->dirty) { mine[k]->edit->op_index = mine[k]->op_index; kv[nkv] = mine[k]->edit; kat[nkv++] = k; }
    if (ok && nkv) {
        uint8_t **r2 = calloc((size_t)nkv, sizeof *r2), **t2 = calloc((size_t)nkv, sizeof *t2); uint32_t *rn2 = calloc((size_t)nkv, 4), *tn2 = calloc((size_t)nkv, 4);
        ok = mcam_op_records(src, F, kv, nkv, r2, rn2, t2, tn2, msg, sizeof msg);
        for (int q = 0; q < nkv; q++) { if (ok && !r2[q]) ok = 0; vrec[kat[q]] = r2[q]; free(t2[q]); }
        free(r2); free(t2); free(rn2); free(tn2);
    }
    free(kv); free(kat);
    /* the groups / planes the writers read: a new part, or machine groups made / changed here - the save's image without its ops
       (mcam_post_image, as mcam_saveops.c does for the save's own sections) */
    char pimg[600] = "";
    if (mcam_post_image && (!src || (F->nmga || F->grp_dirty))) {
        const char *td = getenv("TMPDIR"); char im[300];
        snprintf(pimg, sizeof pimg, "%s/apprenticecam-nciv-%d.mcam", td && td[0] ? td : "/tmp", (int)getpid());
        if (mcam_post_image(F, pimg, im, sizeof im)) src = pimg; else pimg[0] = 0;
    }
    NciwPart *P = nciw_part_load(src);
    if (pimg[0]) remove(pimg);
    long base = 0x40000000L;                                         /* ours: positions past any stored record */
    for (int k = 0; ok && k < n; k++) {
        CamOp *op = mine[k]; int i = at[k];
        if (!rec[k]) { snprintf(err, errn, "operation %d (%s) is not written by the save (%s)", i + 1, cam_op_label(op), msg[0] ? msg : "no record"); ok = 0; break; }
        if (!op->nm && !op->man_text) { snprintf(err, errn, "operation %d (%s) has no toolpath - regenerate it first", i + 1, cam_op_label(op)); ok = 0; break; }
        if (op->gen_units && op->gen_units - 1 != (metric != 0)) {   /* 1016 +0x44 = IsMetric(): moves computed in the other units (CamOp.gen_units) */
            snprintf(err, errn, "operation %d (%s)'s toolpath was computed in %s and the part is now in %s - regenerate it first", i + 1, cam_op_label(op),
                     op->gen_units == 2 ? "mm" : "inch", metric ? "mm" : "inch"); ok = 0; break; }
        /* the TL_ID record: the save's new one, another op's new one with this slot, or the part's */
        const uint8_t *t = tl[k]; uint32_t tn = tln[k];
        for (int q = 0; !t && q < n; q++) if (tl[q] && I32(tl[q], 0x2cc) == I32(rec[k], 0x5ac)) { t = tl[q]; tn = tln[q]; }
        /* op +0x170: InitOperation (mccore_ops.c l.1416-1430) copies the previous op's NC name (list_op_get_prev of the active
           machine) into a new op; ours: the op before it in the tree that has one; an edited Mastercam op keeps its own */
        if (op->p.file_op_id <= 0 && !op->p.nci_name[0]) {   /* (a name init_operation_nci_path gave it: kept, core_ui cui_ncname.c) */
            char b[0x106];
            for (int q = i - 1; q >= 0; q--) {
                const Op *po = &v->G.ops[q];
                if (po->raw && po->raw_n > 0x1d8 + 0x104 && ncname_of(po->raw, po->raw_n, b)[0]) { memcpy(rec[k] + 0x1d8, po->raw + 0x1d8, 0x104); break; }
            }
        }
        Move *m = malloc(sizeof(Move) * (size_t)op->nm); memcpy(m, op->m, sizeof(Move) * (size_t)op->nm);
        int lathe = op_is_lathe((uint16_t)I16(rec[k], 0x6c)) && op->p.type != CAM_MANUAL;   /* its moves are in the NCI frame already (CamOp.lrec) */
        if (!lathe && !cam_op_top(&op->p)) for (int q = 0; q < op->nm; q++) {   /* world -> op coordinates (nc_post.c camop_events) */
            double w[3] = { m[q].p.x, m[q].p.y, m[q].p.z }, c[3]; cam_plane_w2v(op->p.tplane, op->p.torg, w, c);
            m[q].p.x = c[0]; m[q].p.y = c[1]; m[q].p.z = c[2]; }
        NciwOp no = { rec[k], recn[k], t, tn, F, metric, base, tp[k], tpn[k] };
        NciwBuf sec = { 0 }; NciwStats st; memset(&st, 0, sizeof st); char e2[300] = "";
        int r;
        if (op->p.type == CAM_MANUAL) r = nciw_manual_section(P, &no, op->man_text, &sec, &st, e2, sizeof e2);
        else if (lathe) {                                            /* POST-LNCI: CLNciFmt's section (lathe_nciw.c); the tool folder of 20112 with
                                                                        Mastercam 2017's %MCAMDIR% */
            McamFile *G = cam_lathe_part_now_op(F, op->lf_uid, I32(rec[k], 0x68));   /* the part as the engines saw it: a regenerated
                                                                        stored lathe op is core_ui's own op in its place (Op.lf_raw / lf_id; lathe_misc.c
                                                                        finds it by its id), this op under its id in this record */
            r = lnciw_section(G, P, &no, m, op->nm, &LNCIW_EXTRA(op), LNCIW_MCAMDIR_2017, &sec, &st, e2, sizeof e2);
            cam_lathe_part_free(G);
        } else r = nciw_section(P, &no, m, op->nm, &sec, &st, e2, sizeof e2);
        free(m);
        if (!r) { free(sec.b); snprintf(err, errn, "operation %d (%s): %s", i + 1, cam_op_label(op), e2); ok = 0; break; }
        W32(rec[k], 0xe8, (int32_t)base); W32(rec[k], 0xec, (int32_t)(base + st.eos_off));   /* op +0x80 / +0x84 (bnci_wr_sos / _eos) */
        if (vrec[k]) mcam_op_vals_copy(rec[k], vrec[k]);
        Op *o = &v->G.ops[i];
        o->raw = rec[k]; o->raw_n = recn[k]; o->id = I32(rec[k], 0x68); o->opcode = (uint16_t)I16(rec[k], 0x6c);
        o->nci = sec.b; o->nci_n = sec.n; o->stale = 0;
        keep_buf(v, sec.b); keep_buf(v, rec[k]); rec[k] = NULL;
        v->nstandin += st.not_decoded;
        if (st.note[0] && !v->note[0]) snprintf(v->note, sizeof v->note, "%s", st.note);
        base += (long)sec.n + 0x1000;
    }
    /* the Transform ops made here (core_ui cui_xformop.c): their source references by the ids of the records above, and their sections written
       anew from those ops' sections (Mastercam's bnci_section -> BnciXform reads the sources' NCI); the part itself is not changed */
    int nmade = 0; for (int i = 0; i < F->nops; i++) nmade += F->ops[i].raw && F->ops[i].opcode == 4;   /* a stored Transform too: its source may have been regenerated here */
    if (ok && nmade && F->ntp) {
        TpRef *tr = malloc(sizeof *tr * (size_t)F->ntp); memcpy(tr, F->tp, sizeof *tr * (size_t)F->ntp); keep_buf(v, tr); v->G.tp = tr;
        for (int t = 0; t < F->ntp; t++) {
            int md = 0; for (int i = 0; i < F->nops; i++) md |= (F->ops[i].made || (F->ops[i].raw && F->ops[i].opcode == 4)) && F->ops[i].id == tr[t].op_id;
            if (!md || tr[t].kind != 23) continue;
            if (tr[t].src_uid) tr[t].chain = -1;                          /* its source gone: refused in from_part */
            for (int k = 0; k < n; k++) if (tr[t].src_uid ? mine[k]->p.xf_uid == tr[t].src_uid : (mine[k]->p.file_op_id > 0 && mine[k]->p.file_op_id == tr[t].chain))
                { tr[t].chain = v->G.ops[at[k]].id; break; }
        }
        for (int i = 0; ok && i < F->nops; i++) if (F->ops[i].made && F->ops[i].opcode == 4 && !F->ops[i].regen && F->ops[i].nci) {
            uint8_t *xs = NULL; size_t xn = 0; char e2[300] = "";
            if (!nciw_xform_fn || !nciw_xform_fn(&v->G, NULL, i, &xs, &xn, e2, sizeof e2)) { snprintf(err, errn, "operation %d (Transform): %s", i + 1, e2); ok = 0; break; }
            v->G.ops[i].nci = xs; v->G.ops[i].nci_n = xn; keep_buf(v, xs);
        }
    }
    for (int k = 0; k < n; k++) { free(rec[k]); free(tp[k]); free(vrec[k]); if (tl[k]) keep_buf(v, tl[k]); }
    free(vrec);
    free(tp); free(tpn); free(rec); free(tl); free(recn); free(tln); free(mine); free(at); nciw_part_free(P);
    if (!ok) { if (!err[0]) snprintf(err, errn, "%s", msg); nciw_view_free(v); return 0; }
    nciw_view_rebase(v);
    return 1;
}

