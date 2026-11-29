# Solids > Simple primitives (Block / Cylinder / Sphere / Cone / Torus) with their history - SldPrimitiveOp (2026-11-25, 2026-11-28)

Sources: decomp/solid_history/h6_op_readers.c (read FUN_180287920), decomp/solidthk/a1.c (2026-11-28: the packed-form converters FUN_180285dd0 / FUN_1802862a0 /
FUN_180286600, write FUN_180287b00, size FUN_180286f40, replay FUN_180287a50 -> sld_primitive 0x1800c3e30, edit FUN_1802878a0, the builders FUN_1800331f0 /
FUN_180034510 / FUN_180034720 / FUN_180035190), decomp/solidthk/a2.c (sld_modify_primitive 0x1800c0360), decomp/solidprim2/modify.c (mccad modify_sld_block /
cylinder / sphere / cone / torus), decomp/mcgeomsld_basic_primitive.c (sld_basic_primitive 0x1800ac350, sld_primitive_tag 0x1800c3ff0, ps_create_*, FUN_1802656b0),
formats/bbox_toolplane.md C. **Checked against every Mastercam-saved part on this machine that has these ops** (emastercam-training X9 / 2017 / 2018 sets under
<mastercam-samples>/net): Block - CUT PATTERN BOX, RESTMILL / RESTMATERIAL; Cone - DRILL OUTPUT FORMAT; Cylinder - TUTORIAL 3 (2 solids), MSURF CUT
PATTERN SURFACE; Sphere - CURVE 5 AXIS TOOL AXIS CONTROL PLANE (2), Elephant (2018); Torus - CURVE 5 AXIS. Rule 1: statements cite a function or that data; ASSUMED /
NOT DECODED marked.

## 1. The op and SLD_PRIMITIVE_PARAMS
- Type 0xf block, 0x10 cone, 0x11 cylinder, 0x12 sphere, 0x13 torus, one class (ctor FUN_180285cd0, 0x120 bytes, P at op+0x90). Record = McOperation base
  (FUN_1802649f0 / FUN_180266560) + **P 0x90 bytes raw** when the ops file version is >= 11 (FUN_180287920 tests McOpsFile+0x08, not the op's own +0x3c: the
  2017 / 2018 parts hold ops of version 8 in this raw form); packed 100 / 0x68 / 0x78 bytes below 8 / 8-9 / 10 (FUN_180285dd0 / FUN_180286600 / FUN_1802862a0
  convert them; the 0x68 form has no ref / C: the ref is make_view_k(A)'s first row, C = A x ref). Size FUN_180286f40 = base + 0x90.
- P (sld_primitive_tag passes P + 8 to ps_create_*; FUN_180286600's stores; sld_modify_primitive compares the same fields; **all confirmed on the parts above**):

  | type | +0 | +8 | then | numbers |
  |---|---|---|---|---|
  | block 0xf | i32 type | origin = the base face's centre | A +0x20, ref +0x38, C +0x50 | sizes along ref / A x ref / A at +0x68 / +0x70 / +0x78 |
  | cone 0x10 | | origin = the base centre | A, ref, C as the block | base radius +0x68, top radius +0x70, height +0x78, start / end angle +0x80 / +0x88 |
  | cylinder 0x11 | | origin = the base centre | A, ref, C | radius +0x68, height +0x70, start / end +0x78 / +0x80 |
  | sphere 0x12 | | centre | radius +0x20, A +0x28, ref +0x40, C +0x58 | start / end +0x70 / +0x78 |
  | torus 0x13 | | centre | A, ref, C | major +0x68, minor +0x70, start / end +0x78 / +0x80 |
  Angles in degrees, lengths in part units (ps_create_* divide by 1000 / 39.37 for Parasolid). +4 and the bytes after the last number are uninitialised
  in the X9-era ops (e.g. +4 = 54854376) and 0 in the 2018 Elephant op; written 0 here.
- **C** = A x ref, unit (FUN_180286600 -> FUN_180008f80) - every type stores it, the cylinder too (TUTORIAL 3: A (1,0,0), ref (0,1,0), C (0,0,1)). A cylinder made
  with a negative height has its axis negated but keeps the C of its frame (MSURF CUT PATTERN SURFACE: A (-0, 1, -0), ref (1, 0, 0), C (0, 0, 1)).
- The frames of the panels' axis radios (srf_prim_frame) match the data: Y axis = A (0,-1,0), ref (1,0,0) (Elephant's sphere); X axis = A (1,0,0), ref (0,1,0)
  (DRILL OUTPUT FORMAT's cone, TUTORIAL 3's cylinder); Z axis = A (0,0,1), ref (1,0,0) (the spheres / torus of CURVE 5 AXIS).

## 2. The records (names)
sld_primitive: sld_primitive_tag builds the body, `FUN_18004a8f0` lists its edges then faces, a new op gets them through `FUN_1802656b0`, which copies each
entity's own name (FUN_180049510) set by the builder - the kind 0 / 0x34 path there is only for an entity without a name (then message 0x2a5; never seen).
The builders name **every face 0x3c, ref1 = its index**, ref2 0 (ps_create_block: `FUN_180050bb0(face, 0x3c, 0, i)` in PK_BODY_ask_faces order; FUN_1800331f0 /
FUN_180034510 likewise) and **every edge 0x1e** (0x800001e) with **ref1 / ref2 = the records of its two faces** (ps_get_edge_faces). Measured indices (record
order = the XT's face order on the single-op solids CUT PATTERN BOX and DRILL OUTPUT FORMAT; the edge records' face refs agree):

| type | faces (index: face) | edges (n1 order, by their faces) |
|---|---|---|
| block | 1 +A (top), 2 -(A x ref), 3 -ref, 4 +(A x ref), 5 -A (base), 6 +ref | (2,1) (3,1) (4,1) (6,1) (3,2) (4,3) (6,4) (2,6) (6,5) (4,5) (3,5) (2,5) |
| cone, cylinder | 1 base cap, 2 top cap, 3 side | (3,1) (3,2) |
| sphere, torus | 1 the face | none |
n1 = the edges, then the faces 1, 2, ...; n2 = n3 = 0; op +0x40 / +0x41 = 0 / 12; name "Block" / "Cone" / ... or "" (Elephant's). The cylinder's face roles are
the cone's (identical records, TUTORIAL 3's solid has a later op, so its XT order is not the op's) [inferred]. **NOT DECODED**: a start / end angle other than
0 / 360 (the swept builders FUN_180033e60 / FUN_180032e30 / FUN_180034720 / FUN_180035190 name through ps_swing_sheet; MSURF's half cylinder has 9 edges, faces
1..4 and a 0x35 face) and a pointed cone (FUN_1800331f0's 3-point profile and its version remap of the indices).

## 3. Validation and messages (Solids path)
ps_create_cylinder: tol <= radius, tol <= height, |A| >= tol, 0 <= start / end <= 360, else sld 327 "Invalid geometry, failed to create to cylinder primitive."
(caption 201 "Error Processing Solid"); ps_create_cone: (tol < r_base or tol < r_top) and tol <= r_base and tol <= height, |A|, the angles, else 325 (cone);
ps_create_sphere: radius >= tol only, else 297 (sphere); ps_create_torus: tol <= minor <= major (and >= tol), |A|, no angle check, else 329 (torus).

## 4. Edit (op vtable slot 27 FUN_1802878a0 -> sld_modify_primitive -> mccad modify_sld_*)
The same panel loop in modify mode (FUN_18000aff0 / FUN_180032a00 ... with param 1), started from the op's values (sphere: radius, angles; cone: the Top
radius mode when the top radius > tol) and its frame (origin as the base point, A / ref / C); a new base point may be picked and the axis radios set a new
frame (event 0x13..0x15 -> FUN_180014ba0); OK writes the values back (FUN_18000abf0 / FUN_180031f80) and the op is replayed (sld_primitive with the op:
sld_replace_tag, the names again). What modify mode greys in the panels is NOT DECODED.

## 5. Port
- Panels: the Surfaces / Solids Simple panels (cui_geo.c, cui_surf.c `srf_prim_exec`) with the Solids radio make a feature `prim = 100 + kind`, pv = origin, A,
  ref, d[5], pv[14] < 0 = the axis was negated (project line `XPRIMC -1` after `PRIM2`). The Solids path checks / messages of section 3.
- Kernel: `ocs_prim_ax` (viewer/occt_solid.cpp; BRepPrimAPI) names the body as section 2 (faces identified by position, edges by their two faces); the swept /
  pointed forms are left unnamed. The Bounding Box's Block / Cylinder (prim 15 / 17) use the same names (`ocs_primitive` -> `ocs_prim_ax`).
- Edit Parameters (Solids manager): `geo_prim_edit` (cui_geo.c) opens the panel with the feature's values, origin and frame (kept while the axis radio is the
  loaded one); a click moves the base point; OK replaces the feature (one undo step), Cancel leaves it. The Bounding Box primitives' edit stays NOT PORTED.
- Save: `build_prim_op` (core_ui/cui_sldsave.c) writes P (C for every type, the frame's C kept for a negated axis) and the kernel's names; a body of one
  primitive op is written as that op (mcam_saveops.c `sn->prim`); an unnamed primitive or one followed by other ops is kept as a brick (cui_sldsave.c flatten,
  the reason in the save message). Read: `SLD_CLS_PRIM` in viewer/sld_ops.c; tools/sld_hist.py prints P per type.
- Tests: tools/tests/sld_primthk_test.sh - volumes and the names of a block / cylinder / cone / sphere / torus equal to the parts' ops above, a half cylinder
  unnamed; tools/tests/sld_ops_test.sh on the parts above: every ops block byte-identical; solid_compare scenes `sp_*` (create, edit, save, reopen, undo).
- Not verified against Mastercam opening such a part (no Mastercam here): the record ids (ours, as every op written here) and the edge order inside a block
  beyond the measured one.
