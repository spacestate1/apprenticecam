/* fbm_sldop.h - the solid-history op a FBM Drill op makes: SldFeatureDrillOp, ops-history type 0x1b (formats/fbm_probe_stock_plan.md 1.5).
   NOT USED YET by the save: the parent op 0x88 and its child ops are not ported. */
#ifndef FBM_SLDOP_H
#define FBM_SLDOP_H
#include <stddef.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
typedef struct { int nface; const uint64_t *face; const double (*centre)[3]; } FbmSldHole;   /* per face: its name record's id (0 = none), its box centre */
/* the op's bytes as slot 21 writes them (ops version 0x1c, 64-bit): malloc'd into *out, the size returned */
uint32_t fbm_sldop_write(uint64_t solid_eptr, uint32_t op_id, int32_t link, const uint8_t params[0xa8], const FbmSldHole *h, int n, uint8_t **out);
/* a solid's ops block OPS (McOpsFile, N bytes) with its stored op 0x1b of link LINK rewritten as sld_detect_drill_end_edit does on a
   regeneration (formats/fbm_probe_stock_plan.md 1.14): the op's McOperation base and its kind / link kept, the 0xa8 detection parameters and the
   holes replaced. BASE_N[k] / OFF[k] / SIZE[k] = op k's base size, body offset and size (Solid.ops). The new block malloc'd in *out (its size in
   *outn); 0 + err when there is no such op */
int fbm_sldop_rewrite(const uint8_t *ops, size_t n, int nops, const int *type, const size_t *off, const size_t *size, const size_t *base_n, int32_t link,
                      const uint8_t params[0xa8], const FbmSldHole *h, int nh, uint8_t **out, size_t *outn, char *err, size_t errn);
#ifdef __cplusplus
}
#endif
#endif
