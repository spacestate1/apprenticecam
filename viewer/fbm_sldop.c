/* fbm_sldop.c - the writer of SldFeatureDrillOp (type 0x1b). mcgeomsld solidDetectCreateDrillToolpathOperation @18006f050
   (decomp/fbm/sld_detect.c l.2667): ctor FUN_18027d320 over McOperation FUN_180261b90, FUN_18027e4a0 (the holes' faces), +0x90 = 3 | link << 32
   (sld_assign_toolp(3) -> FUN_18026a080: the highest link of the solid's ops + 1), +0x98 = the 0xa8 detection parameters, no records
   (FUN_180265420 / FUN_1802656b0 with 0). Written by slot 21 FUN_18027e980 over FUN_180266560; checked through Mastercam's own reader
   and writer: tools/tests/fbm_sldop_oracle.sh. */
#include "fbm_sldop.h"
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
static uint8_t *put(uint8_t *p, const void *v, size_t n) { memcpy(p, v, n); return p + n; }
uint32_t fbm_sldop_write(uint64_t eptr, uint32_t op_id, int32_t link, const uint8_t params[0xa8], const FbmSldHole *h, int n, uint8_t **out) {
    size_t sz = 45 + 8 + 0xa8 + 4; for (int i = 0; i < n; i++) sz += 4 + 32 * (size_t)h[i].nface;
    uint8_t *b = calloc(sz, 1), *p = b + 12; *out = b;              /* McOperation: i32 n1 = n2 = n3 = 0 */
    const uint32_t type = 0x1b, ver = 0x1c, kind = 3; const uint16_t len = 1;   /* the ctor's name "" */
    p = put(p, &len, 2) + 1 + 4 + 4;                                /* name, u8 +9..+0xc, u32 +0x10 */
    p = put(p, &eptr, 8); p = put(p, &op_id, 4); p = put(p, &type, 4); p = put(p, &ver, 4);
    *p++ = 0; *p++ = 0x0c;                                          /* u16 +0x40 = 0xc00 */
    p = put(p, &kind, 4); p = put(p, &link, 4); p = put(p, params, 0xa8); p = put(p, &n, 4);
    for (int i = 0; i < n; i++) p = put(p, &h[i].nface, 4);
    for (int i = 0; i < n; i++) if (h[i].nface > 0) { p = put(p, h[i].face, 8 * (size_t)h[i].nface); p = put(p, h[i].centre, 24 * (size_t)h[i].nface); }
    return (uint32_t)sz;
}
/* sld_detect_drill_end_edit @18006dfe0 (mcgeomsld; dumped 2026-12-11, formats/fbm_probe_stock_plan.md 1.14) with param_4 = 1, as UpdateSolidOperation
   FUN_1800c7360 calls it (mm l.139878): the op of the link found (FUN_18026a5c0 + FUN_18026a1c0, type 0x1b, else 0); FUN_18006a760 with no geometry
   (param_6 = 0: nothing); FUN_18027e4a0(op, holes): the op's hole list made again (count, per hole its faces' name record ids FUN_180049740 and box
   centres ps_get_bbox_center); op +0x98..+0x140 = the 0xa8 parameters; the op's other fields (base, +0x90 kind, +0x94 link) untouched. Slot 21 then
   writes it as fbm_sldop_write does. */
int fbm_sldop_rewrite(const uint8_t *ops, size_t n, int nops, const int *type, const size_t *off, const size_t *size, const size_t *base_n, int32_t link,
                      const uint8_t params[0xa8], const FbmSldHole *h, int nh, uint8_t **out, size_t *outn, char *err, size_t errn)
{
    *out = NULL; *outn = 0;
    for (int k = 0; k < nops; k++) {
        if (type[k] != 0x1b || size[k] < base_n[k] + 8 || off[k] < 8 || off[k] + size[k] > n) continue;
        int32_t lk; memcpy(&lk, ops + off[k] + base_n[k] + 4, 4); if (lk != link) continue;
        size_t body = base_n[k] + 8 + 0xa8 + 4; for (int i = 0; i < nh; i++) body += 4 + 32 * (size_t)h[i].nface;
        size_t nn = n - size[k] + body; uint8_t *b = malloc(nn), *p = b;
        memcpy(p, ops, off[k]); p += off[k]; uint32_t z = (uint32_t)body; memcpy(p - 4, &z, 4);
        memcpy(p, ops + off[k], base_n[k] + 8); p += base_n[k] + 8;
        memcpy(p, params, 0xa8); p += 0xa8; memcpy(p, &nh, 4); p += 4;
        for (int i = 0; i < nh; i++) { memcpy(p, &h[i].nface, 4); p += 4; }
        for (int i = 0; i < nh; i++) if (h[i].nface > 0) { memcpy(p, h[i].face, 8 * (size_t)h[i].nface); p += 8 * (size_t)h[i].nface; memcpy(p, h[i].centre, 24 * (size_t)h[i].nface); p += 24 * (size_t)h[i].nface; }
        memcpy(p, ops + off[k] + size[k], n - off[k] - size[k]);
        *out = b; *outn = nn; return 1;
    }
    snprintf(err, errn, "the solid's history has no FBM Drill op (type 0x1b) of link %d", link); return 0;
}
