/* sld_color - Mastercam's solid face / feature colours in the part's own data (mp-colors; formats/model_prep.md 10.5 / 11):
 *   face colour  = the Parasolid attribute CNC/mcColor on the face (xt_mesh.c xt_face_colors / xt_set_face_colors) + the McEptr record that
 *                  names the face: +0x2c = 1, +0x2d = the colour (FUN_180050a70; the saved record's b2c / b2d bytes);
 *   op colour    = McOperation +0x40 (set) / +0x41 (colour) (FUN_180265a90 / FUN_180262fd0 / FUN_180263a50; the op base's last two bytes).
 * Here: the ops block (Solid.ops_raw, formats/solid_history.md 2.3: per op u32 n1 + n1 x 38-byte records, u32 n2 + records, u32 n3 + n3 u64, the
 * name, ...; the base ends with +0x40 / +0x41 when ver > 0xf) patched in place, and the brick writer's colour step. */
#ifndef SLD_COLOR_H
#define SLD_COLOR_H
#include <stddef.h>
#include <stdint.h>
#include "mcam_load.h"
#include "sld_ops.h"

/* the XT's face colours in node order (xt_faces' numbering), -1 none; count or -1 (no schema / parse failure) */
int sld_xt_colors(const uint8_t *xt, size_t n, int **col);
/* xt_set_face_colors with the blob's own schema */
uint8_t *sld_xt_set_colors(const uint8_t *xt, size_t n, const int *want, int nwant, size_t *outn, char *err, size_t en);
/* op k of S (its ops_raw): the +0x40 / +0x41 bytes; returns 1 when set (*c = the colour) */
int sld_op_color(const Solid *S, int k, int *c);
void sld_op_color_set(Solid *S, int k, int on, int c);           /* FUN_180265a90 (on: +0x40 = 1, +0x41 = c) / FUN_180262fd0 (+0x40 = 0) */
/* the stored record with id ID in S's ops (lists n1 and n2): op index, list, entry; returns its bytes (38) or NULL */
uint8_t *sld_rec_find(Solid *S, uint64_t id, int *op);
/* FUN_180262e80 on every op (FUN_180267b10): b2c / b2d of every n1 / n2 record cleared */
void sld_rec_clear_colors(Solid *S);
/* the brick writer (mcam_saveops.c imported path): the written body's TopExp face p (= the writer's FACE node ordinal p) coloured fcol[p]
   (-1 none) in the SOLIDXMT XT and the body op's copy (PK_ENTITY_copy keeps attributes), and the records' b2c / b2d (FUN_1802656b0:
   FUN_1800486c0 of each face; the records in the copy's face-list order) */
int sld_brick_colors(uint8_t **xt, size_t *xn, uint8_t **bxt, size_t *bn, SldOp *op, int ne, const int *fcol, int nf, char *err, size_t en);
#endif
