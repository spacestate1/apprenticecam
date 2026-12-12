/* fbm_match.h - FBM Drill regeneration: a stored arc (TP kind 0x27 record +0xa0, 0x298 bytes) against a detected hole (its 0xc0-byte copy, sDetectDrill
   +0x28), as FUN_1800c2a50 / FUN_1800c6400 compare them (formats/fbm_probe_stock_plan.md 1.14). One view (Top), no reverse plane. Checked against mcmill.dll:
   tools/tests/fbm_match_oracle.sh. */
#ifndef FBM_MATCH_H
#define FBM_MATCH_H
#include "fbm_drill.h"
#ifdef __cplusplus
extern "C" {
#endif
void fbm_sarc_bytes(const FbmHole *x, unsigned char b[0xc0]);
int fbm_arc_c5cd0(const unsigned char *arc);                                   /* FUN_1800c5cd0 */
unsigned fbm_arc_flags(const unsigned char *arc, const unsigned char *hole, double tol);   /* FUN_1800c5cf0's flags */
int fbm_arc_moved(const unsigned char *arc, const unsigned char *hole, double tol);         /* FUN_1800c48d0 */
#ifdef __cplusplus
}
#endif
#endif
