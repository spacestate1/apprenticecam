# Saving Solids > Simple primitives (Block / Cylinder) with their history - SldPrimitiveOp (2026-11-25)

Sources: decomp/solidprim/p1.c (read FUN_180287920, write FUN_180287b00, size FUN_180286f40, replay FUN_180287a50 -> sld_primitive), decomp/mcgeomsld_basic_primitive.c
(sld_basic_primitive 0x1800ac350, FUN_1802656b0 the records, ps_create_*), formats/bbox_toolplane.md C (the params of a block / cylinder). Rule 1: statements cite a function;
ASSUMED / NOT DECODED marked.

## 1. The op
- Type 0xf block, 0x11 cylinder (0x10 cone, 0x12 sphere, 0x13 torus have the same class). Record = McOperation base (FUN_1802649f0 / FUN_180266560: the same base as every op) +
  **SLD_PRIMITIVE_PARAMS, 0x90 bytes raw (op version >= 11; 100 / 0x68 / 0x78 byte packed forms below 8 / 8-9 / 10)**, nothing else: the size check FUN_180286f40 = base size + 0x90.
  No body copy (unlike SldBodyOp): the solid's own XT is the SOLIDXMT.
- Params (formats/bbox_toolplane.md C): +0 i32 type; +0x08 origin; +0x20 axis A; +0x38 ref B; block: +0x50 C (handedness: A . (B x C) > 0 = no mirror), +0x68 / +0x70 / +0x78 sizes along B /
  A x B / A; cylinder: +0x68 radius, +0x70 height, +0x78 / +0x80 start / end angle (degrees). Part units (Mastercam divides by 1000 / 39.37 before Parasolid).
  Block origin = the centre of the z-min face (verified on the real kernel: tools/peloader --ps, PK_BODY_create_solid_block puts the block centred in x / y with its base on z = 0).
- Cone 0x10, sphere 0x12, torus 0x13 (2026-11-25, inferred from ps_create_cone / sphere / torus and FUN_1800331f0 / FUN_180034720 / FUN_180035190): the per-type struct starts at p + 8
  (sld_primitive_tag: ps_create_block(p + 8) ...), so the readers' offsets are q = p + 8: origin q+0, vectors at q+0x18 / +0x30 / +0x48 (axis, ref, C), numbers from q+0x60: cone r0, r1, h,
  a0, a1 (p+0x68 ..); torus R (the larger), r, a0, a1 (p+0x68 ..); sphere: radius q+0x18 (= p+0x20), axis q+0x20, ref q+0x38, C q+0x50, angles q+0x68 / +0x70 (= p+0x70 / +0x78). **ASSUMED**: no
  real file has these ops to check the offsets, nor which vector slots a sphere / cone ignore; the cylinder's third vector slot (p+0x50) is left 0 (not read).

## 2. The records (names)
sld_basic_primitive: `FUN_18004a8f0(tag, &n, &list)` collects the new body's edges and faces; `FUN_1802656b0(op, n, list)` makes one McEptr record per entity: an entity without a record
(FUN_180049510 = 0, always true for a new body) gets kind **0 for an edge / 0x34 for a face**, op = the op's id, no refs - exactly the call ps_import_solid makes for an imported solid
(formats/solid_import_save.md). The order of the list (edges first, then faces, as the imported path) is ASSUMED; the ids are ours (as the imported path: 0x10000000 + 0x30 i).
A message 0x2a5 follows when entities were named this way (its text is not read).

## 3. Port
`SLD_CLS_PRIM` in viewer/sld_ops.c (read: exact 0x90 else raw; write), `build_prim_op` in core_ui/cui_sldsave.c (Solids tab block / cylinder frames and the Bounding Box's), the XT + records
branch `sn->prim` in mcam_saveops.c; tools/sld_hist.py reads the op (types 15 / 17). A body made of one primitive op is written as that op; a primitive followed by other ops is still
flattened (the later ops' names would refer to the primitive's records, whose Parasolid order is not verified).
Not verified against Mastercam opening such a part (no Mastercam here): the op's +0x40 / +0x41 (0 / 12 as every op), the display name (Block / Cylinder), the record order.
