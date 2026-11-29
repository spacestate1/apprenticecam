# Solids > Modify > Thicken (Mastercam 2017, mcgeomsld.dll) - decode and port (2026-11-28)

Decoded from the Ghidra project `~/mastercam-re/ghidra_sld` (`DumpDecomp.java`; local dumps `decomp/solidthk/a1.c` (the op class, sld_do_thicken),
`decomp/solidthk/a2.c` (SolidThickenWithUI, the app ctor), `~/mastercam-re/work/occt/plan/sld_light.c` (sld_thicken, ps_thicken_sheet, ps_thicken_sheet_op);
not committed) and checked against the only Thicken ops on this machine: **WORM GEAR** (`emastercam-training/X9 | 2018/... Multiaxis Professional
Courseware Files/WORM GEAR .mcx-9 / .mcam`, 8 solids each: SldBodyOp (a sheet brick) + SldThickenOp + SldFilletOp). Rule 1: every statement cites
a function or that data; **NOT DECODED / [inferred] / ours** marked.

## 1. Command, parameters, record
- FT `sld_do_thicken` 0x18016b540 (ribbon 53603 "Thicken", Solids > Modify): `sld_solids_ok(1)`, `SolidsThickenApp` ctor FUN_18016bfa0, run FUN_180165170 (the
  run shared with Shell), dtor FUN_18016c230. Edit (op vtable slot 27 FUN_18028c1f0): `SolidThickenWithUI(P, name, &changed, op)` = the same app with the
  op (FUN_18016e0c0 loads P, FUN_180165270 the name; OK: FUN_18016d140 stores P, FUN_1801650b0 the name; `HistDlg_setOpName`).
- `SLD_THICKEN_PARAMS` (0x20 bytes, app+0x2bf0; op+0x90): **+0 u8 = 1** (the ctor sets app+0x2bf0 = 1; WORM GEAR: 1), +4 i32 **direction** (0 Direction 1, 1
  Direction 2, 2 Both; static default 0, WORM GEAR 0), **+8 Direction 1 thickness**, **+0x10 Direction 2 thickness** (`RegisterVariable(&DAT_1803e90c0 / 90c8,
  2.0, 0.1)`: 2.0 metric / 0.1 inch; WORM GEAR (inch) 0.1 / 0), +0x18 u8 (an old "reverse": SldThickenOp::Read folds it into the direction, `direction =
  1 - direction`, for an ops version < 0x14, then clears it). Name: sld 0x2d2 = 722 "Thicken".
- Prompts / messages (mcgeomsldres, `decomp/extrude/sldres_str.tsv`): 451 "Select sheet solid to thicken", 873 "Use dialog to modify thicken settings",
  875 "Thicken operation requires a sheet solid.", 567 "Thicken operation failed." (ps_thicken_sheet_op's `post_warning(0x237)` when PK_BODY_thicken_3 fails).
  Which app vfunc shows 451 / 875 is NOT DECODED (the SolidsThickenApp vtable was not dumped).
- Panel: the BAML `solidsfacethickenmanagerview` (`~/mastercam-re/work/occt/plan/baml/`, tools/baml_panel.py) is the only thicken panel of mcgeomsld.ui
  [inferred: it is this command's]: Basic tab - Operation: Name, Direction (Direction 1 / Direction 2 / Both radios), Target + Select Target Body; Thicken:
  Direction 1 (enabled for Direction 1 or Both), Direction 2 (Direction 2 or Both), Reverse button ("Reverses the direction and the thickness");
  Advanced tab - Automatically preview results, Preview.
- **`SldThickenOp`** (type 0x1d = 29; ctor FUN_18028c0b0, object 0xb0 bytes, P at op+0x90 from the static DAT_1803b9788; vtable 0x18030c8c8: size slot 19
  FUN_18028c150 = base + 0x20 (base + 0x16 for a file version 1 .. 9), read slot 20 FUN_18028c300, write slot 21 FUN_18028c4c0, replay slot 25
  FUN_18028c430 -> `sld_thicken(body, P, NULL, op, version, false)`, edit slot 27 FUN_18028c1f0, scale slot 33 FUN_18028c5e0 (both thicknesses x the
  transform's largest axis length)). Record = McOperation base (solid_history.md 2.3) + **P 0x20 bytes raw** (the 0x16-byte packed form {u8 +0, i32 +4,
  f64 +8, f64 +0x10, u8 +0x18} only below file version 10). WORM GEAR: 16 / 16 ops; their ops blocks re-serialise byte-identical (tools/tests/sld_ops_test.sh
  on the two WORM GEAR parts, X9 and 2018: 22 / 22 blocks).

## 2. The kernel (sld_thicken 0x18016b250, ps_thicken_sheet_op 0x180055d20)
- The body must be a sheet: `PK_BODY_ask_type` = 0x15e2 (PK_BODY_type_sheet_c), else nothing (returns 0).
- Thicknesses: front = P+0x10 and back = P+8, then direction 0 -> front 0, direction 1 -> back 0 (sld_thicken). `ps_thicken_sheet_op(op id, body, front,
  back, version)`: front + back < 1e-8 -> false; `PK_BODY_thicken_3(body, front / s, back / s, chord tolerance (surf_step_chord_dev / s))` with s = 1000
  (metric) or 39.37 (inch); the option block: version gates on one token (0x5b18 .. 0x5f0a for op versions < 8 .. >= 0x1c, NOT DECODED names).
  PK's front side is along the face normal, so **Direction 1 thickens against the sheet's normal, Direction 2 along it** [inferred from PK_BODY_thicken_3's
  argument order; not checked against a Mastercam-made solid's geometry].
- Names (ps_thicken_sheet_op's PK_TOPOL_track pass; FUN_180050bb0 kinds 0x800002f / 0x8000031 / 0x8000019 / 0x800001a) as WORM GEAR stores them (each op:
  n1 = 13 records, n2 = n3 = 0; the sheet = one face with 4 edges named by the brick: 4 x kind 0 + 1 x 0x34):

  | kind | entity | refs | WORM GEAR |
  |---|---|---|---|
  | 0x1a | an edge between two faces swept from sheet edges | the two faces' records | 4 (first in n1) |
  | 0x19 | an edge between a swept face and the offset face | (swept face, offset face) | 4 |
  | 0x2f | a face swept from a sheet edge (its laminar edge) | ref1 = that edge's record | 4 |
  | 0x31 | the offset copy of a sheet face | ref1 = the face's record | 1 |
  The sheet's own face and edges keep their records (op 0's). The order inside a kind and the order of the two refs of a 0x1a edge (ps_get_edge_faces)
  are Parasolid's (NOT DECODED; ours: OCCT's).

## 3. Port (viewer/occt_solid.cpp `ocs_thicken`, `ocs_brick_from_brep`; viewer/sld_ops.c `SLD_CLS_THICKEN`; tools/sld_hist.py `rd_thicken`)
- Kernel on OpenCASCADE (decision 2026-10-23): `BRepOffsetAPI_MakeThickSolid::MakeThickSolidBySimple(sheet, front or -back)`; Both = the sheet moved by
  `BRepOffsetAPI_MakeOffsetShape::PerformBySimple(-back)`, then thickened by front + back. The solid is reversed when OCCT returns it inside out (ours).
  Names as section 2, traced geometrically (a face on a sheet face = kept, at the thickness from one = 0x31, else swept from the sheet edge lying on it).
  **Both is built UNNAMED** (the sheet face moves; its names are NOT DECODED).
- Record: read / written as the base + 0x20 bytes (`SLD_CLS_THICKEN`, ops version >= 0x19); sld_hist.py prints P.
- Tests: `tools/tests/sld_primthk_test.sh` - a 10 x 6 sheet: Direction 1 (0.1) volume 6 below the sheet, Direction 2 (0.4) 24 above it, Both 30; the
  names of Direction 1 / 2 = WORM GEAR's (4 x 0x1a, 4 x 0x19, 4 x 0x2f, 1 x 0x31); zero thickness -> "Thicken operation failed."; a half-cylinder sheet
  r 5 thickened 1 outward = the half annulus.
- **The command is NOT PORTED** (TODO.md, Day run 2026-11-28): this program has no sheet solid to pick. Its solids are the features made here (always
  closed) and the part's solids, which it does not modify (as Constant Fillet's part-solid refusal, cui_fillet.c `fl_part_solid_msg`); Solids > From
  Surfaces and sheet import are not ported (STEP free shells become surfaces, cad_import.c). So create / edit / save / reopen are covered only at the
  kernel and record level above, not through the panel.
