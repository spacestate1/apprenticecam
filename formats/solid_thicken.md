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
  (Superseded 2026-12-04 by section 4: sheet solids now exist - From Surfaces, Remove Faces.)

## 4. The command (2026-12-04, branch sld-next; core_ui cui_pedit.c `pe_thicken`, cui_modelprep.c MP_THICK)
- Ribbon 53603 (FT `sld_do_thicken`) -> mp_start(MP_THICK), prompt sld 451. A click / `mppick` takes a part solid that is a sheet
  (`fs_is_sheet` = sld_thicken's PK_BODY_ask_type 0x15e2 test); anything else -> sld 875 "Thicken operation requires a sheet solid." [which app
  vfunc shows 451 / 875: still NOT DECODED]. Enter = the panel's OK -> `pe_thicken(si, direction, t1, t2, "Thicken")`.
- As sld_thicken (`sld_new_thicken(body, P, name)`): the same solid entity, one op more. A sheet kept as an imported-style brick (Solid.brep: From
  Surfaces / Remove Faces) is first given its brick history (`pe_brick_hist`): one SldBodyOp = the body's XT copy with CNC/mcEntinfoPtr and the
  records of ps_import_solid (one per edge, then one per face, kind 0 / 0x34) - what the part save writes for it (mcam_saveops.c imported path).
  Then a SldThickenOp (P: +0 1, +4 direction, +8 / +0x10 the thicknesses, +0x18 0; name sld 722; id = FUN_180268fd0's next id; op version =
  the last op's) is appended (cui_pedit.c `pe_append_op`, as a Fillet on a part solid) and the history replayed with its names
  (`pe_commit_raw` -> `pe_regen`, ocs_thicken of section 3); one undo step (U_PEDIT; undo goes back to the brick's one-op history - the same
  solid as saved). Refused / failed: the solid goes back to the brick it was (ours) and the reason is shown.
- Values: the panel (section 5); `mpset:thkdir= / thk1= / thk2=` before the command set the statics it starts from (defaults direction 0 and RegisterVariable's 2.0 (metric) / 0.1 (inch)).
- Results (solid suite): `thk_rmf` - a 100 x 50 sheet (Remove Faces of 5 of a box's faces), Direction 1, 2.0: volume 10000.000000 exact
  (100 x 50 x 2), 6 faces / 12 edges, the box z 0 .. 2 (against the sheet face's normal -Z, section 2's inference); records n1 = 13: 4 x 0x1a,
  4 x 0x19, 4 x 0x2f, 1 x 0x31 - the WORM GEAR pattern; saved as .mcam and reopened: Body + Thicken ops, volume 10000 again; undo / redo.
  `thk_rmf_both`: Direction 2, 3.0: z -3 .. 0, 15000; a closed solid picked: sld 875.
- NOT PORTED:
  - a sheet with more than one face: the names of an edge between two offset faces (and of a vertex-only contact) are not in WORM GEAR's ops
    (NOT DECODED) -> the replay refuses ("a face / edge of the result was not traced to the sheet"), the sheet is kept.
  - [lifted 2026-12-05, section 6 / occt_xt.md 13] a B-surface sheet (every From Surfaces sheet: ps_surf_to_ps_sheet makes B-surfaces): OCCT offsets it to a Geom_OffsetSurface, which the XT
    writer does not write (an XT OFFSET_SURF over a basis surface owned by no face: its owner / GEOMETRIC_OWNER layout is NOT DECODED here; the
    corpus OFFSET_SURFs (RASTER.mcam: check 'U', true_offset 0, scale null, owner = the body) are blend spines, not face surfaces). Refused with
    the writer's message (scene fs_checks).
  - Both (direction 2) is replayed unnamed (section 3) -> refused by the replay.
  - Edit of the op from the Solids manager (SolidThickenWithUI): ported 2026-12-17 (solid_history.md 10.12).
- [changed 2026-12-05, SLN-5: section 6] Op version: the brick op takes the part's version (0x1c for a 2017 file, 0x1a for X9; sld_save_solids' table); a new part (an X9 template)
  gives 0x1a ops even when saved as .mcam - as a solid made in X9 and opened in 2017 (Mastercam 2017 itself would write 0x1c: sld_new_thicken
  passes 0x1c).

## 5. The panel (2026-12-05, branch sld-next2, decision SLN-1; core_ui cui_sldpnl.c, Qt GeoPanel over `mpp_src`)
Sources: SolidsThickenApp (vtable 0x1802e9a80; run FUN_180165170 -> slots +0x18 / +0x20 / +0x28), the selection FUN_18016dd70, the panel
FUN_18016d200 (title sld 0x368 = 872 "Thicken", prompt 0x369 = 873), the loop FUN_18016c570, the end FUN_18016c420, the dialog
SolidsFaceThickenManagerDialog (ctor FUN_180185b30 over SolidsDialogBase FUN_1801569e0; P -> panel FUN_180186440, panel -> P FUN_180186180,
TargetName FUN_180186540, property codes FUN_180186280 / FUN_1801863d0), the validator FUN_18021d5a0 / FUN_18021da50, the view model
MCGeomSld.Interop.SolidsFaceThickenManagerViewModel (OnReverseCommand) and solidsfacethickenmanagerview.baml. Decompiles:
~/mastercam-re/work/sldnext2/thk*.c, vt*.txt (not committed). The "which vfunc shows 451 / 875" of section 4 is now decoded (FUN_18016dd70).
- Selection: sld_select_one_solid(prompt 451, mask 0x10000). Not a sheet: UnSelect, MessageBoxA(sld 875, caption sld 722 "Thicken", 0x40) and the
  command ENDS (FUN_18016c8b0 returns). Esc ends it.
- Panel values: the statics DAT_1803e90b8.. (direction, Direction 1, Direction 2), name sld 722 "Thicken", Target "Target face" (literal,
  FUN_180186540). OK stores P back into the statics (FUN_18016c420, only when it was built).
- Codes: 0x2bd OK, 0x2c0 OK-New (Enter without a modifier, FUN_180156ec0 -> dialog +0x3b0; restarts sld_do_thicken), 0x2be Cancel, 0x2bf
  Preview, 0x2c1 property change, 0x321 Select Target (FUN_18016d5c0: prompt 451 again; not a sheet / Esc = the previous target, no message).
- Validator: sld 2001 "Name cannot be blank" (Name, and TargetName), 2033 "Direction 1 must be greater than 0" (direction 0 / 2 and t1 < tol),
  2034 the same for Direction 2 (direction 1 / 2). OK greyed while any is set.
- Reverse (view model): direction != Both -> direction = (direction + 1) % 2; then Direction 1 / Direction 2 swapped.
- Rows (BAML): Basic tab - Operation (Name, Direction 1 / Direction 2 / Both, Target + Select Target Body), Thicken (Direction 1 enabled for
  direction 0 / 2, Direction 2 for 1 / 2, Reverse); Advanced tab - Preview (Automatically preview results = DAT_1803bac10, shared with the
  solid panels: ours ex_autoprev; Preview button). Buttons OK, Cancel (no OK-New button; Enter still does OK-New).
- NOT PORTED: the preview (sld_thicken(.., true): the Preview button greyed, the automatic preview not run), the dynamic arrows (GrArrow drag,
  FUN_18016d880 / FUN_18016dc50; FUN_18016cf40 = face 0's centre and normal), Help.
- Script steps: `mpok` (the panel's OK), `mpenter`, `mppbtn:N` (0 OK, 1 OK-New, 2 Cancel, 6 Select Target, 7 Reverse), `mppdump`, `mppanel`,
  `mpset:thkdir= / thk1= / thk2= / thkname= / thktarget=` (into the panel while it is up).
- Scene `thk_panel`: see section 6.

## 6. SLN-4 / SLN-5 (2026-12-05, branch sld-next2)
- SLN-4: the offset face layout is decoded from WORM GEAR and written (occt_xt.md 13). A B-surface sheet (From Surfaces) now thickens, saves and
  reopens: `fs_checks` 20 x 15 sheet, Direction 1 2.0 (the default): 600.000000 exact; `thk_panel` Direction 1 1.5: 450.000000 exact, x 38.5 ..
  40 (against the face normal +X), reopened from .mcam: 450.000000. Edges of an offset face more than 1e-8 m off it are still refused (the
  writer's message; Mastercam writes INTERSECTION curves there: NOT PORTED, PENDING SLN-8).
- Still refused: a sheet with more than one face (the names of an edge between two offset faces / a vertex-only contact: NOT DECODED - no
  corpus op has them; WORM GEAR's sheets are all one face), and Both (unnamed replay).
- SLN-5: a history made here (Solid.vfile: pe_brick_hist, i.e. From Surfaces / Remove Faces / import bricks, and the Thicken after it) gets the
  version of the file the save writes: ops 0x1c and the body op's copy in Parasolid 28 for .mcam, 0x1a / 27 for .mcx-9 (mcam_saveops.c: the copy
  re-encoded with sld_body_copy_xform, identity). A transformed copy keeps its ops' versions (TOMBSTONE). `thk_rmf.mcam.sldhist`: ver 26 -> 28
  (both ops). Our project file keeps the flag (SOLIDVFILE line after XFSOLID, ours).
- `thk_panel` also covers the panel: Reverse (Direction 1 -> 2, the thicknesses swapped; Both stays Both), the validator (Name blank: 2001,
  Direction 1 = 0: 2033, OK greyed and refused), Select Target (a second sheet taken; Esc = the previous target back, no message), OK.
- `thk_rmf_both`: a closed solid picked now ENDS the command after sld 875 (FUN_18016dd70; before: the command stayed waiting).
