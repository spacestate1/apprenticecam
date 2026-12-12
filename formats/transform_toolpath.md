# Transform toolpath (Toolpaths > Transform, opcode 4) - Mastercam 2017

Code: `viewer/cam_xformop.{h,c}` (engine: the transform op's NCI section from its source ops' NCI), oracle
`tools/tests/xformop_test.{c,sh}`. Decompiles (Ghidra headless, read-only, 2026-10-26) in
`decomp/xformop/` (gitignored): `xform_assoc.c`, `bncixform.c`, `core_range.c` (mccore 0x18013d000-0x180151200, the
CBnciXfm engine), `core_range2.c` (0x180151200-0x180158000, CBnciXfmCalcXm / CBnciXfmCalcTransformOperationXM),
`helpers.c` / `helpers2.c`, `mc_view.c` / `mc_ops.c` (mastercam.dll find_view_m, view_to_world, Plane::Transform ...),
`sys_ops.c` (systypes operator*), `wo3.c` (WorkOffsetUtil::GetNumberingMode), `mill_pages.c` / `mill_base.c` (mcmill
dialog pages), `cc_*.txt` / `vx_dis.txt` (register arguments the decompiler lost), `run.sh` (the headless command).
`clean.py` collapses the unrolled struct copies for reading (check the raw file before relying on a collapsed block:
`local_1795 = 1` in FUN_180140f50 hid in one).

## 1. Entry and flow
- Menu 3630 -> mcmill `xform_toolpath_dialog` @1801a2640 -> mccore `xform_assoc` @18014efb0 (`xform_assoc.c`): the selected
  ops become `BnciXformPreSelectedOperations`, `init_operation(&cur_op, 4 (0x50 wire))`, `edit_operation` (the dialog,
  mcmill `run_xform_sheet` @18024d760 -> FUN_18025f890 property sheet), `bnci_section(op)`.
- `bnci_section` of an `op_is_xform` op (4 / 0x50 / 0x6c / 0x9a) -> `BnciXform(op id)` @18013f900 -> (C-hook "bncixf" if
  loaded) FUN_18013fb40: context ctor FUN_18013dac0, FUN_1801482e0 (copy of the op at ctx+0x2cf8, so prm = ctx+0x3eb8;
  the flags below), setup FUN_1801422b0, then FUN_180144480 (**CBnciXfm::CreateBnci**, the NCI) when ctx+0xa604 < 0,
  else FUN_1801464b0 ("Create new operations"); the -2 / -3 records around it are bnci_section's.
- Defaults: `init_operation_xform` @18004cdb0 (copies the previous transform op's prm, else per type below).

## 2. Parameters: prm_xform = op +0x11c0 (0x2b8 bytes; part record +0x1228)
Dialog pages (mcmillres.dll, `tools/pe_dialogs.py`): 606 "Type and Methods" (CXformPg1, save FUN_180261b60, base
CXformPg1Base FUN_1802834a0 / DDX FUN_180282fa0 + FUN_180260d30), 608 Translate (CXformPg2), 612 Rotate (CXformPg3, save
FUN_1802659b0), 614 Mirror (CXformPg4). Page 2 is chosen by +0x00 (FUN_18025f890).

| prm | control / meaning | source |
|---|---|---|
| +0x00 i16 | Type: 0x10 Translate (25478), 0xd Rotate (25479), 8 Mirror (25480) | FUN_180261ae0, FUN_1802834a0 |
| +0x02 i32 | 0 | init_operation_xform |
| +0x06.. | (op +6) comment 1113 | FUN_1802834a0 |
| +0x17 | Work offset numbering By instance (3370) = 1, By toolplane (3371) = 0 | FUN_180261b60 |
| +0x18 | Custom parameters (1651) on: 1031 / 1032 values ints +0x1c..+0x28, doubles +0x30..+0x48 | FUN_180262060, FUN_1802620c0, CreateBnci |
| +0x50 | Remove comments (3338) | FUN_1802834a0 |
| +0x51 | Source: 0 NCI (3331), 1 Geometry (3332) | FUN_180261b60 |
| +0x52 | Keep this transform operation (2140) (with +0x67) | FUN_180261b60 |
| +0x54 i16 | Work offset numbering 0 Automatic (2132), 1 Maintain source's (2133), 2 Assign new (2134); with +0x60 -> 3 | FUN_180261b60, GetNumberingMode @mastercam 1804477d0 |
| +0x58 / +0x5c i32 | Start (2137) / Increment (2138) | FUN_180261b60 |
| +0x60 | Match existing offsets stored in planes (2139) | idem |
| +0x61 | Unique subprograms (1458) | idem |
| +0x62 | Disable posting in selected source operations (2129) | idem |
| +0x63 | Copy source operations (2089): the untransformed instance is output too | idem; CreateBnci |
| +0x64 | Group NCI output by: 1 Operation type (3097), 0 Operation order (3098) | idem; BuildRunList |
| +0x65 | Incremental (1644) / Absolute (1643) | FUN_1802834a0 |
| +0x66 | Save planes (2146) (Tool plane method) | FUN_180261b60 |
| +0x67 | Create new operations and geometry (1451) | idem |
| +0x68 | Method: 0 Tool plane (1896), 1 Coordinate (1897) | idem |
| +0x69 | Subprogram (1463) | FUN_1802834a0 |
| +0x6a | Include origin (2145) (Tool plane method) | FUN_180261b60 |
| +0x70 i16 | page method: Rotate 0xe about the origin / 0xf about a point (FUN_1802659b0); Translate 0x11 Rectangular, 0x12 Delta (polar), 0x13 Between points, 0x14 Between planes; Mirror 9 X, 10 Y, 0xb line, 0xc two points, 0x15 polar (FUN_1801482e0, Init) | |
| +0x72 | the page's plane group box checked (Rotation / Mirror plane; Translate: planes) | FUN_1802659b0; Init |
| +0x74 / +0x76 i16 | # instances (Rotate; Translate X / Y) | Init |
| +0x78 3d | Rotate centre (method 0xf); Translate / Mirror points (+0x78 .. +0x90) | Init |
| +0x90 f64 | Rotate angle step | Init (this+0x1280) |
| +0x98 9d, +0xf8 view | Rotate plane matrix | Init (this+0x1288) |
| +0x101 | Rotate "Total sweep" (step / #) | FUN_1802659b0 (+0xd140), Init |
| +0x102 | Rotate method Translate (CalcRotateT); the page writes 0 | FUN_1802659b0 |
| +0x111 | Mirror: subprogram allowed | op_is_subpgm |
| +0x120 f64 | Rotate: angle of the first rotated instance (the page's angle combo +0x10f80) | FUN_1802659b0, CalcRotateR |
| +0x2b0 | Include WCS (2147) | FUN_180261b60; FUN_18014dd60 |

Defaults (init_operation_xform): Mirror +0x70 = 10, +0x72 = 1, +0x110 = 0x101, +0x130 = 45; Rotate +0x70 = 0xe, +0x74 = 3,
+0x90 = +0x120 = 90; Translate +0x70 = 0x11, +0x74/+0x76 = 2/2, +0x78 = +0x80 = 1, +0xb8 = 1, +0xc0 = 45, +0x228 = +0x230 = 1,
the plane matrix at +0x118 = identity; the type's plane = the active Tplane (+0x60 its view); +0x54 = lathe bit; +0x67 = 0,
+0x68 = (type == 8), +0x69 = 0.

Context flags (FUN_1801482e0): a600 = +0x68, a606 = +0x64, a604 = -1 / 0 / 1 (new ops, + keep), a602 = -1 / 0 / 1 (+0x63,
+0x62), a608 = GetNumberingMode, 0x5670 = +0x50, 0x5671 = +0x63 && +0x62, 0x5664 / 0x5668 / a5fe per type (Rotate 1 / 1 /
8; Translate 0x5668 = 3, 0x5664 = 3 or 1 with +0x72 (0x14: 1), a5fe = 0 / 2 / 4 / 6 (+1 with Include origin) for
0x11..0x14; Mirror 0x5664 = 0, a5fe = 9 / 10 / 12 / 13 / 11 for 9 / 10 / 0xb / 0xc / 0x15).

## 3. Source operations
- TP_ID records of the transform op with ent +0x90 = 0x17 (23), +0x98 = source op id (FUN_180140bd0 via
  CDependentOperations::Detect(op, 4)); in Operations Manager order (SortIDsByOpMgrTreeOrder, not for nesting).
  Measured: CHAIN BREAKER (2017) one ref +0x98 = 1; TUTORIAL 9 (2018) two refs, op id at +0xa8.
- Setup FUN_1801422b0 reads each source's NCI (1018 / 1019 removed), splits it into sections per tool / construction /
  WCS plane set (1013 / 1014 / 1016 / 1017 / 1027), each section (CBnciXfmSection, 0x2d0) with its instance list.

## 4. Instances (CBnciXfmCalcTransformOperationXM::Init @180152a80; x_matrix = 9 doubles rows + translation)
- Per source op its view: op +0x572 when `!op_has_no_view && op[0x570]`, else find_view_m of its first 1014; the target
  view = find_view_m(the page plane) when +0x72, else the same. ViewNumberOK: 1 .. n_views - 1.
- **Rotate** (0xe / 0xf): `CalcRotateR(# = +0x74, step = +0x90 (/ # with +0x101), start = +0x120, view, centre = +0x78 if
  0xf else 0)` @180151660: # + 1 matrices, angles 0, start, start + step, ...: in the view R = [[c, s, 0], [-s, c, 0],
  [0, 0, 1]], t = (s cy + (1 - c) cx, (1 - c) cy - s cx, 0) (c = the centre in view coordinates); ViewXmToWorld @180154cc0:
  view < 2 as is, else M = V^T . R . V, t = V^T t (operand order from `vx_dis.txt`; systypes `operator*(a, b)` = b . a,
  `sys_ops.c`). Rotate method Translate (+0x102) = CalcRotateT with the NCI extents (not ported).
- Init drops the first (identity) matrix unless +0x63, but FUN_180140f50 calls it on a copy with op[0x1223] = 1, so the
  section keeps all # + 1 (FUN_18013f150: make_reals_0 on the 12 doubles: |x| < 1e-9 -> 0).
- **Translate Rectangular** (0x11): from view = the source's (prm +0x111 "From plane": +0x118 matrix, not ported), to view
  = find_view_m(prm +0x180) with +0x72, else the same; vec = prm +0xa0 - prm +0x88 (VectorSubtract3D @180154c40);
  CalcTranslateDataRectangular @180152450: grid (i dx, j dy, 0), j (Y, +0x76) outer, i (X, +0x74) inner, dx = +0x78,
  dy = +0x80 (/ # with +0xc9 Total distance), # < 1 -> 1; CalcTranslateXMs @1801525e0: p0 = view_to_world(grid[0], from),
  per point p = view_to_world(grid[k], from), Plane::CalcXmatrix(from matrix, p0, to matrix, p) @mastercam 1803d7b90:
  M = F^T . T (operator*(T, F^T), `cxm_dis.txt`), t = p - p0 . M, plus vec when |vec| > tol (this +0xa8 = 0,
  ZeroMemberVariables); sorted grid (+0xc8, SortGridPts) not ported. The identity (grid[0]) is kept the same way
  (FUN_180141ff0 sets op[0x1223] = 1 on its copy). ctx 0x5664 = 3 (1 with +0x72).
- Delta / Between points / Between views (Init 0x12..0x14), Mirror (CalcMirrorX / Y / A / Line / Points): read, not ported.

## 5. Run list and the NCI (CreateBnci FUN_180144480)
- BuildRunList FUN_180141400: +0x64 set: for each source op (Manager order), each instance; else for each instance
  number, each source op. The instances are numbered from 1 per section (run +0x1e0); run +0x1e4 = (+0x63 Copy source).
- Per run: **number 1 (the identity) is skipped unless +0x63** (CreateBnci, `plVar32[0x78] != 1` / `[0x79]`).
- Each run writes: **999** (+0x18 source op id, +0x1c its opcode, +0x1e op[0x11b8]); then the source's section records
  (ReadSection; 0x38f / 0x390 removed; Remove comments: a further list, not decoded) each with +4 = the transform op id,
  through `FUN_18014a290(rec, x_matrix = run +8, view, source op id)` [cc_gen.txt]:
  - **1016**: +0x18 = the transform op id, +0x78 (+0x68 when rec[0xc] & 2) = the source op id; work offsets
    FUN_1801470f0: +0x42 < -1 -> -1; mode 0 (Automatic) -> -1; mode 1 keeps it; modes 2 / 3 assign / match (not ported).
  - before the **1020**: the source op's comment (op +6, 0x78 bytes) as a **1008** (+0x18 text) once per run when the
    control's OutputOpComment (CCNCMachine) and not Remove comments; after the 1020: **1031** (0x407: +0x18 4 doubles prm
    +0x30.. with custom parameters, else 0), **1032** (0x408: 4 ints prm +0x1c..), then **1018** (first 1020 of the run).
  - end of the run: **1019**.
  - Method Tool plane (a600 = 0) = **TransformBnciLineByToolplane** FUN_18014d300:
    - 1014: AdjustNciMatrixAndOrigin FUN_18013f3b0 on its matrix with the saved 1013's origin (+0x38, view coordinates) /
      view (+0x32); then the saved 1013 is rewritten at its file position (the 1013 gets the new view and origin).
    - 1017: the same with the saved 1016's +0x28 origin / +0x20 view; the saved 1016 rewritten.
    - 1027: only with Include WCS (+0x2b0): its matrix and +0x60 origin.
    - 83: view_to_view (not ported). Every other record: written as is when Include origin (+0x6a), else
      **TransformBnciLineByCoordinate** FUN_18014a300 (below).
    - Saved records (1013 / 1014 / 1016 / 1017 / 1027) are reset per run (FUN_180148970).
  - AdjustNciMatrixAndOrigin: view = find_view_m(matrix, create); world origin = view_to_world(origin, view); Plane;
    **Plane::Transform** @mastercam 1803df750: identity matrix and |t| < tol -> unchanged, else matrix = plane . M
    (MultiplyMatrix33 [cc_mm.txt] + OrthoNormalize), left-handed -> row 0 negated, Include origin -> origin = xform_pt;
    view = GetViewNo (find / add); origin = world_to_view(world origin, new view).
  - TransformBnciLineByCoordinate for the point records (FUN_180132ca0, mill: G0 / G1 / 20 / 21 / 30 / 31 +0x20; G11
    +0x18, +0x30, +0x58; 81 +0x20, +0x88; 83 +0x18, +0x30; 100 +0x20, +0x58; 1002 +0x50): world = view_to_world(p, source
    1013 view) + view_to_world(its origin) (BnciWorldPoints FUN_180128890), p' = xform_pt(world, M) - the new 1013 origin
    (world), local = world_to_view(p', the new 1013 view). Arcs (constr_ns_arc / xform_ent / direction rules), 4-axis
    arcs, 201 and 1015 take other branches (not ported). Records without points are written as is.
- **1018** (bnci_wr_1018 @18008f440, struct at record +0x18; global subpgm_n1018 zeroed by set_n1018): +0x1c transform op
  id, +0x20 source op id, +0x28 i16 instance number, +0x2a i16 = 2 unless subpgm_on (op_is_subpgm of the transform op:
  +0x69 && !+0x67 && (type != 8 || +0x111)), +0x30 i16 = run +0x1e4, +0x32 = +0x65 (incremental), +0x34 i16 = ctx 0x5664,
  +0x36 i16 = 2 with Coordinate, 1 with Tool plane + incremental, else 0 (Mirror: a5fe - 9 / 1 / 2 rules), +0x38 the
  instance matrix, +0x80 its translation (0x5664 != 0; else prm +0x110.. in the plane view), +0xb8 0.
  **1019** (bnci_wr_1019 @18008f590): +0x18 0, +0x1c op id, +0x20 source op id, +0x28 number, +0x2a 2 / 0.
- Records are written with bnci_write_to_disk (+0x10 position, +0x14 bnci_bytes; +4 = cur_op if 0); +8 keeps the
  source's value.
- find_view_m @mastercam 180337b10: views 1 .. n_views in order, mx33_match (each element within 2e-7, mccore @180017880);
  not found -> AddMCView @18031df40 = view n_views + 1.

## 6. Ported (viewer/cam_xformop.c)
`xfop_section(op, sources, views, opts)` -> the -2 .. -3 section (2017 layout); `xfop_from_part(McamFile, index)` reads
the sources and their stored NCI from a 2017 / X9 part. Ported: Type Rotate (0xe / 0xf, any view) and Translate
Rectangular (0x11, any from / to view; **no oracle**: no corpus Translate has stored NCI - a self-check runs the TUTORIAL 9
sources through a 2 x 2 grid, `XF_SYNTH_TRANSLATE=1 tools/tests/xformop_test.sh`: 1018 translations (100,0) (0,50)
(100,50) per source, identity skipped), Method Tool plane,
Source NCI, Group by op type / operation order, Copy source operations, work offsets Automatic / Maintain, Include
origin on (records copied) or off (point records transformed), Include WCS, custom parameters, subprogram flag in 1018.
The control's OutputOpComment is an input (`XfOpts.output_op_comment`: where Mastercam stores it is not decoded).

Refused with the reason (never approximated): opcodes 0x50 / 0x6c / 0x9a; Create new operations (+0x67); Method
Coordinate (+0x68); Source Geometry (+0x51); Remove comments (+0x50); Type Mirror; Translate other than Rectangular, From
plane (+0x111), sorted grid (+0xc8); Rotate method Translate;
work offset Assign new / match planes; sources that are transforms, manual entries, have 1018 / 1019, or more than one
tool plane; arcs / 4-axis arcs / 201 / 1015 / 83 when the motion must be transformed (Include origin off); a source
whose op +0x572 view differs from its 1014's (op_is_solid_ctrl not decoded).

## 7. Oracle (2026-10-26, `tools/tests/xformop_test.sh`)
Corpus (`<mastercam-samples>/net`, every part scanned for opcodes 4 / 0x50 / 0x6c / 0x9a): 3 parts with
a Transform op - CHAIN BREAKER 2017 / X9 (Translate rectangular 2 x 2, **no stored NCI**), TUTORIAL 9 (2018 Multiaxis
Essentials, op 3: Rotate 3 x 90 degrees about the origin, Top, Tool plane, Include origin off, group by op type, two Flow
5-axis sources, 12849 + 523 G11 moves). TUTORIAL 9 is a **Mastercam 2018** file: the test reads it with the measured
2018 layout (records: +0x10 int64 position, +0x18 byte count, fields from +0x20 = 2017's +0x18; OP_ID offsets >= 0x88
8 further, the TP_ID source op at +0xa8) and compares in 2017 layout.

Result: **40348 / 40352 records byte-equal** (all bytes but +0x10 and the -2 / -3 time stamps; +0x14 = stored size),
gcode sequence identical (6 runs: 999, 1011 .. 1029, 1008, 1020, 1031, 1032, 1018, 20001 .. 1002, the G11 moves, 1019),
all 40116 G11 moves identical. The 4 others: the first copy of each source, 1013 +0x32 / 1016 +0x20 = the view of the
90-degree plane: Mastercam numbered it **55**, ours 53 = the part's highest stored view (52) + 1. Mastercam's session
had views 53 / 54 that the part does not store (the views find_view_m adds during load / other operations' regen are
not decoded: 2018 planes archive v5 is not parsed either), so the number of an added view is NOT DECODED; matching
views (9, 18) agree.

## 8. NOT DECODED / NOT PORTED
- The number an added view gets (session view table, section 7); Matrix33 tolerance in Plane::Transform's identity
  test and GetViewNo (taken as find_view_m's 2e-7); OrthoNormalize (exact rotations need none; a non-orthonormal
  product is counted).
- OutputOpComment's storage; the Remove comments gcode list (FUN_180144480 local_3938); op_is_solid_ctrl.
- Translate Delta / Between points / Between planes, From plane, SortGridPts; Mirror
  (CalcMirror*, cutter compensation / direction flips FUN_18008d4b0, arc direction rules), Rotate method Translate
  (CalcRotateT, CInterrogateMastercamFile::CalcBnciExtents), Method Coordinate (FUN_18014a300 for every record incl.
  1013 .. 1027), arcs in TransformBnciLineByCoordinate, work offset Assign new (WorkOffsetUtil map, FUN_18011ad00),
  Create new operations (FUN_1801464b0), Source Geometry (FUN_18014a0a0), nesting (0x6c), transforms of transforms
  (FUN_180147760 / FUN_180147e50), several plane sections per source, Save planes (FUN_180146a00: planes added to the part).
- No corpus part has stored NCI for Translate / Mirror or a 2017-made Transform: Translate Rectangular is ported from the
  decompile alone (no oracle), Mirror and the other Translate methods have none either.

## 9. In the app, stored ops (2026-12-11)
- A stored Transform op regenerates (Toolpaths manager, Regenerate): `cam_xformop.c xfop_regen_index` writes its section anew from its source ops'
  sections (as Probe / Multiaxis Curve: `Op.nci`, written by the save; new tool planes go into the part, `mcam_add_view`). Refused (the stored toolpath
  stays): a dirty source op, a source made in this session (no section before the save), every case of section 6's list.
  Before: `cam_fileop.c` mapped opcode 4 to Face, so Regenerate would have put a **Face** toolpath on a Transform op (the Face defaults were not touched:
  op 102 comes before op 4 in all four defaults files).
- Check: `tools/tests/xformop_part_test.sh` (the app's path, xfop_from_part): TUTORIAL 9 (2018) 40352 records, 40348 equal, the same 4 view numbers
  different as in section 7. `xformop_test.sh` runs again (its own 2018 shift is gone: mcam_load normalises those records): same 40348 / 40352.
- Also ported from CBnciXfmCalcTransformOperationXM::Init (core_range2.k.c l.1078-1191): Translate **Delta** (0x12), **Between points** (0x13), **Between
  planes** (0x14). Read from the decompile only: **no stored example, not checked**. "From plane", sorted grid, Mirror stay refused.
- `n_views` = 18 built-in views (decomp/mastercam_stdviews_init.c:28): a plane that is added gets a number above 18, as mcam_add_view.
- The dialog and new ops: section 10.

## 10. The dialog and new Transform ops (2026-12-11)
- `viewer/core_ui/cui_xformop.c` + `viewer-qt/src/xformopdlg.cpp`, ribbon Toolpath Transform, right-click menu. Templates mcmillres 606 / 608 / 612 / 614
  (605, 607, 609-611, 613 do not exist). Defaults: `init_operation_xform` @18004cdb0. Script: `xfop xtset:ID[=V] xtpage:N xtsrc:N,.. xtok xtcancel xtdump`.
- New op = a "made" raw op (opcode 4, kind 0x17 refs). The sources may be made in this session: their sections are generated on the fly
  (`nciw_xform_fn`). Saved to .mcam dirty without a section; after reopen + Regenerate the next save appends the section (2017 / X9 parts; a 2018 part: not).
- Method **Coordinate** ported (fn_a300.c l.577-880, 1219-1330, 1990-2035): plane records unchanged, points rotated. Refused: arcs out of plane 0, a
  rotation that tilts the tool axis. Greyed or refused (more in section 11): Create new operations, Subprogram, Assign new WO, Rotate-Translate, sorted grid.
- **Posting risk**: Rotate by Tool plane (the Mastercam default) makes a new tool plane per copy, and the LinuxCNC post writes the section's plane-local
  coordinates, so every copy posts on top of the source. Ops computed here: the post is refused with the reason (use Coordinate). Ops stored in a part: warning only.
- The post (nc_post.c) took a second tool of the same op for a depth pass (no tool change): a Transform of sources with two tools ran on the wrong tool. Fixed.
- Checks (ours, no Mastercam example): posted NC against the transformed posted source - translate 3 x 2 (150 / 80): 84 of 84 cuts, deviation 0; rotate 3
  copies (30 + 75 deg) by Coordinate: 56 of 56, deviation 0.0006 (post rounding); no rapid XY move below the clearance in either. Breaking the code (the plane
  origin + 1, matrix + 0.1) drops TUTORIAL 9 to 40336.

## 11. Pocket sources, Mirror, From plane, Copy source (2026-12-11) - no Mastercam example: UNCHECKED against Mastercam
- **Several 1014 in one source** (f_setup.k.c FUN_1801422b0): a 1027 closes a set of plane records; a new section is made only when the op id, the 1016's
  +0x64, the tool plane view or its world origin differ from the last section's. A Pocket repeats the same set: one section, now a source. Differing sets: refused.
- **Mirror** (type 8; Init in core_range2.k.c): +0x70 = 9 X, 10 Y, 0xb line, 0xc two points, 0x15 polar; the line in view +0x108 (+0x72 on) through +0x118
  (X / Y / polar) or +0x78 / +0x90; R = 2 u u^T / |u|^2 - 1 in the view (CalcMirrorPoints @180151290). Defaults: Y, Reverse order on, 45 deg, Coordinate.
  Page 614: edits 3276 / 3277 write +0x120 / +0x118, 3278 +0x130. Only Method Coordinate is ported.
- **Arc direction** (FUN_18014a300 = fk_a300.c, then the length test FUN_18012ffc0): XY always turned; YZ turned unless about Y; XZ never by the table, only by the
  length test (over 1 % off) - so Mastercam leaves a half / full XZ circle turning the wrong way about Y: refused here. An arc out of XY with another line: refused. A YZ arc: refused (none of our programs has one to prove it on).
  Arc records hold their plane's (u, v, depth): plane 1 = y, z / x, plane 2 = x, z / -y (reading them as x, y, z posted garbage; found by the posted-NC test).
- **G41 / G42**: Mastercam swaps them (bnci_toggle_comp FUN_18008d4b0) only with "Reverse order" (+0x111) OFF. It is on by default and the page greys it for an NCI
  source, so a G41 source would keep G41 on the mirrored path: refused here (QUESTION). Swapped when the stored +0x111 is 0.
- **From plane** (+0x111, plane block +0x118): the shift is along that plane's axes; the source's own plane records are kept. Refused: arcs with another tool plane
  in Method Coordinate.
- **Copy source operations** (+0x63): the identity copy is written too, so the source's cuts are posted twice unless the source's posting is switched off
  ("Disable posting", +0x62) - section 12.
- **Not ported**: Create new operations (FUN_1801464b0 -> FUN_18011dcf0 copies the source geometry). Assign new work offset: section 12.
- Check: `tools/tests/xform_nc_test.sh OUTDIR` - the posted copies against the mirrored / shifted posted source, read by its own NC reader
  (arcs at 1/4, 1/2, 3/4, G17 / G18 / G19).

## 12. Disable posting and Assign new work offsets (2026-12-11) - posted-NC proof `tools/tests/xform_post_test.sh`, no Mastercam NC of these
- **Disable posting** (2129 = 0x851, prm +0x62): page 606's enable FUN_1802615b0 (decomp/xformop/mill_pages.c l.1007-1016) enables it only while Copy source
  2089 (+0x63) is checked and unchecks it when Copy source goes off. ctx 0x5671 = +0x63 && +0x62 (f_reset.c l.170-176); CreateBnci (f_gen.k2.c l.296-300) then
  sets each source op's op +0xe8 = 1 when it was 0 and saves it (SetOperation, OMrefreshOperation). op +0xe8 = record +0x150 is "POSTING OFF" (opmanres 3063,
  opman_tree_all.c l.3161 / 3679); bnci_to_nci posts only ops with +0xe8 == 0 (mccore_bnci_nci.c l.281: `(char)plVar27[0x3a]`, long = 4 bytes -> +0xe8).
  Ours: cui_xformop.c xfop_post_off_sources (after a regen of a made or stored Transform) sets CamParams.post_off (session op; saved as record +0x150 and the
  project's `P post_off`) or the stored record's +0x150 (Op.post_off_set; the save patches the kept record, the project replays `POSTOFF id`); nc_post.c
  post_collect_events leaves every op with it out (stored parts with +0x150 set too - before they were posted). The Toolpaths manager's posting toggle
  switches it on again (section 13).
- **Work offsets Assign new** (2134 = 0x856, +0x54 = 2): Start 2137 / Increment 2138 (edit shorts -> +0x58 / +0x5c), By instance 3370 (+0x17 = 1) /
  By toolplane 3371 (+0x17 = 0); enabled with Assign new (mill_pages.c l.912-926), By toolplane only in Method Tool plane (Coordinate forces By instance,
  l.896-905). FUN_1801470f0 by instance -> FUN_18011ad00 (wo_util.c): (short)(increment x iteration + start), once per iteration; below 0 -> -1 + warning
  0x71 (FUN_18011be20). The iteration = run +0xd0 = CXmArray entry +0x70 (FUN_180147c60), set by FUN_18013f150 in FUN_180140f50 to the instance's index
  (identity = 0); CreateBnci (l.181-186, 996-1002) subtracts 1 once the identity run was left out (no Copy source). So copy k (0 = identity) gets
  start + increment x (k - (Copy source ? 0 : 1)). Ported in cam_xformop.c (1016 +0x42). The post (nc_post.c) writes a Transform's runs' 1016 +0x42 as
  G(54 + n) / G54.1 P(n - 5) (Generic Fanuc 3X Mill.pst pwcs l.840-860) at its tool change, and at a copy's null tool change "G0 G90 G5x X Y Z" when it
  changes (ptlchg0$ l.717-722); every other op's work offset as before.
- **Refused**: (By toolplane: ported, section 15; Match existing offsets +0x60: ported, section 16), the post of Assign new with Method Tool plane when a copy is in a plane of its own (another 1014 matrix, 1013 origin or 1027 WCS than
  Top at the world origin: Include origin, Rotate) - how Mastercam's post writes it is NOT DECODED [2026-12-12: decoded and lifted for planes turned
  about Z, section 19]: mcpost's Post pre-pass FUN_18003add0 (rewrites
  1013 / 1014 / 1016 / 1017 / 1027 relative to planes, behind a Post dialog check box: formats/mp_engine.md) and the MP's CPostRunFiveAxis setmap /
  toolpl (viewer/mp/mp_nciloop.c: NOT DECODED); the MP route here does not convert a Transform op at all ("no NCI positions", tried 2026-12-11).
  Since 2026-12-11 the copies that all keep Top at the world origin (Method Tool plane without Include origin: a Translate) are posted, as Method
  Coordinate's (nc_post.c section_all_top; xform_post_test wo_toolplane / wo_byplane), a copy below 0 at the post (what the post makes of -1 is NOT DECODED; the pst's pwcs would give G53).
- **Unchecked**: the Fanuc pst writes the work offset only with misc integer 1 (mi1$) > 1; our LinuxCNC post always writes G5x (as its G54 for every op).
- **Corpus effect** (final suite 2026-12-11): the 2017 Handbook Vol 2 part ROUGHPROJNCI.mcam has its Pocket op's record +0x150 set, so the post now leaves it
  out (op_compare rt_pocket_spl_roughproj moved, NOT blessed; since section 13 the message is mccoreres 3964). No Mastercam NC of that part to confirm.

## 13. The Toolpaths manager's posting toggle (2026-12-11) - `tools/tests/post_toggle_test.sh` (12 checks)
- **Command**: toolbar 804 button 0x823f "Toggle posting on selected operations" (opmanres 33343; COpMgrToolBar::OnButtonPress, decomp/opman_toolbar.c
  l.189-201: noMachineDef(1), then FT OMpostGhostSelectedOperations) and the tree's keymap 'P' (ExecuteKeymap case 0x50 -> OMOnPKey -> OnPKey,
  decomp/opman_tree_all.c l.17438, l.20697-20702) = COpMgrTree::PostGhostSelectedOperations(-1) @18039bbd0 (l.41320-41396). The selected ops (none:
  nothing, no message); mode -1: the new state = the FIRST selected op's op +0xe8 == 0 (l.41350); every selected op with another value gets it (op +0xe8,
  and DatabaseRetrieve / record +0x150 / UpdateListAndDB); Refresh of the changed ops. A stored value other than 1 counts as set (char != 0; toggled -> 0).
  Not ported: noMachineDef (GetProdEnableBits() & 4 -> opmanres 134; the license bits are 0 here) and RestoreNciOnSelectedOps(0) (list_op_restore_bnci,
  the NCI on disk). Ours: core_ui cui_dirty.c op_toggle_posting (refused while the op dialog is up); Qt toolbar "Toggle posting" and P in the tree.
- **Tree** (InitTvItem): case -2 (l.3663-3729) - an unselected op with +0xe8 gets image 0x1d (29, the ghost), unless dirty (+0x94, 0x13 wins); the
  selected branch does not read +0xe8 (image 5). Case -6 (l.3160-3162): the toolpath row's "%.1lfK" becomes opmanres 3063 "POSTING OFF"
  ("Toolpath - POSTING OFF - Program # n"; Doc file the same). Ours: optree_text.inc otx_post_off / otx_path_row, viewer-qt managers.cpp.
- **Post**: bnci_to_nci leaves the ops out without a word (l.281) and counts only the posted ones (local_3328); none posted -> post_warning(0xf7c) =
  mccoreres 3964 "No operations were selected.  Please select at least one operation." (decomp/mccore_bnci_nci.c l.535-538). Ours: nc_post.c and
  mp_post.c give 3964 when nothing was posted and an op was left out for POSTING OFF (else their own "no toolpaths to post", unchanged). Mastercam
  does not name the ops it left out: neither do we; the tree shows them.
- **Kept**: an op made here = CamParams.post_off (record +0x150 at the save, `P post_off` in the project); a stored op = Op.raw[0x150] with
  Op.post_off_set (the save writes the byte either way, the project `POSTOFF id` / `POSTOFF id 0`).
- **Corpus** (cam_cli PART postoff, 1358 readable parts of <mastercam-samples>, 900 ops; 26 parts newer than 2018 not read): op +0xe8
  set only in ROUGHPROJNCI (2017 / 2018 / X9 Handbook Vol 2: op 1 Pocket, value 1). The user's parts (17 in <user-parts> - buckle-v6..v12,
  BRACKET4, test-cube-10mm, NAKTO-BRAKE-BRACKET ... - 205 ops; <data-disk>/CAM-posts and Documents/cad, 20 ops): none. A raw scan (tools' mcam_walk)
  also finds an OP_ID record id 16 (Surface Rough Pocket) with +0x150 = 7 in LEFTOVER / RESTPASSES (2017, 2018, X9) that our loader does not list
  as an op (guess: not in the op list of the file; not checked).

## 14. Create new operations (prm +0x67): CBnciTransform::TransformOperation decoded, NOT PORTED (2026-12-11)
Ghidra (flock, mccore) 0x18011dcf0 + 40 callees -> decomp/xformop/f_create.c (FC); the caller FUN_1801464b0 = decomp/xformop/f_alt.k.c (FA).
- **Caller** (FA 15-175): GetProdEnableBits & 6 must be 0; the Transform op's own 1005 / eos records; BuildRunList; per run (source x instance; nesting
  0x6c skips) a 0xa8-byte block -> `this+0x8a50` (FC 326-364): +0 source op id, +4 Transform op id, +0x10.. the run matrix, +0x70 ctx+0x5664 (0 Mirror,
  1 Rotate, 1/3 Translate), +0x78 a600 method (0 Tool plane, 1 Coordinate), +0x80 run+0xc8 angle, +0x88 / +0x89 Include origin / WCS, +0x8a / +0x8b
  ctx+0x566e / 0x566f (not decoded), **+0x8c = 1 always** (new-op mode), +0x90 the previous new op id (first: the Transform op), +0x94 / +0x95 Remove
  comments / Copy source && Disable posting, +0x98 run+0xd0 iteration, +0xa0 -> ctx+0x5680 work-offset state. TransformOperation returns 1 / 0 / -1;
  the new id is this+0x68 (FA 133), collected; then the run list emptied (FUN_1801497f0), FUN_18014dd70 (UpdatePinchTurn: 0x3c / 0xd2 / 0xdc ops),
  ids appended to ctx+0x68.
- **Refusals** (-1): Transform op missing / not op_is_xform (FC 306-318); mode > 4 or method not 0/1 (FC 399-403); source missing (FC 406); source dirty
  op+0x94 (FC 408-418, DebugStr only); not manual entry and op_has_no_view (FC 420-472; manual entry 0x11 / 0x45 / 0x4d: InitOperationViewsToActivePlanes,
  T view copied over C / WCS); CInterrogateMastercamFile::Load of the source (its record, tp entities, geometry, tools, NCI, planes) fails (FC 477-490);
  no geometry and not manual -> 0 (FC 1613).
- **New op** (FC 513, 750-803): id = OMgetNextOpId; the LIVE source op record copied (GetOperationEnt); op+0x80..+0xf8 from the library copy, op+0x80 /
  +0x84 = -1 (no NCI), op+0xe8 = 0 (posting on), op+0xc9 = 0, op+0xe0 = 0, op+0x28c = the Transform's +0x28c, op+0x9b8 cleared (non-wire); with
  +0x8ae5 the SOURCE gets op+0xe8 = 1 (FC 762-765, as CreateBnci's Disable posting). +0x8ada: FUN_18011d6d0 toggles one per-opcode byte (FC 799-801,
  guess cut direction). FUN_18011b8d0 (surface depths copy), FUN_18011d510 = store_ent_assoc (adds the op). MoveOperation after the previous new op
  (FC 1104-1107). Planes: Tool plane method -> FUN_180120160 TransformPlanesInOperation (Plane::Transform of WCS / T / C, SearchPlanePtr else
  MastercamPlanes::Add, the view's work offset +0x92 by numbering mode: -1 / keep / FUN_18011ad00 else the planes table else start + increment x count /
  GetMatchingWorkOffset); Coordinate -> By instance FUN_18011ad00 into op+0x602 / +0x6b2 (FC 1205-1220). Parameter points FUN_180120ad0 (op+0x158 /
  +0x298 xform_pt), FUN_1801174a0, FUN_180116f90 (Rotate: angle fields), Mirror FUN_18011be60 (field swaps, prm +0x138), SetOperation.
- **Geometry** (FC 514-746): a file-referenced model (tp kind 4, +0x78 0x40000: convert_xm_to_tmat + FUN_18011a640); solids -> FUN_180118750
  (CreateSolidToolpathEntities: chains / boundaries / drive surfaces rebuilt from the solid); then FUN_18011d930 TransformGeometry: every library
  geometry entity except solids copied by FUN_180122170 (the transformed copy, new id; NOT IN f_create.c), old/new id pairs kept; any failure -1.
- **Tp entities** (FC 1453-1462, FUN_180120d90 UpdateToolpathEntities): kinds 0x1b / 0x1c / 0x25-0x2a refuse; each tp entity gets the new op id,
  xform_pt of its points, the first matching old->new geometry id pair (slots by kind: 1-3 +0x6c/+0xc8, 7 +0x6c/+0xf0/+0x168, 8 +0x6c/+0xcc, ...),
  stored as a new entity; Mirror: chains reversed (reverse_chain / replace_op_chain) and a point entity for some ops (FUN_180119f40 / FUN_180122560).
- **No NCI**: with +0x8c set it returns 1 at FC 1464-1466; bnci_regenerate_op and the section copy (FC 1468-1599) are the +0x8c == 0 path only. The new
  ops are left with op+0x80 / +0x84 = -1 (dirty; how Mastercam regenerates them afterwards is NOT DECODED).
- **Port needs** (not in f_create.c): FUN_180122170 (the entity copy), FUN_180117c90, FUN_18011a640, FUN_18011d8b0, FUN_180117cf0, FUN_18011a9d0,
  FUN_18011c7c0, FUN_180120c30, FUN_18011ff30, FUN_1801174a0, FUN_180116a70, FUN_18011c9b0, FUN_18011bb30, FUN_18011ab90, the Mirror chain helpers
  FUN_18011c0b0 / c0f0 / c280 / c320 / c520 / FUN_1801223b0 / FUN_180122490 / FUN_18011b060; lost arguments (FUN_18011d930's counter, FUN_18011d510's
  assoc type, FUN_180116f90 param_5, FUN_180120160 param_3 / 4) need the disassembly. Ours keeps refusing Create new operations (cam_xformop.c).

- **Decoded 2026-12-11 (2nd pass), still NOT PORTED**:
  - FUN_180122170 (decomp/xformop/f_122170.c l.1-38), the geometry copy of TransformGeometry: a solid record (ent +0 == 0x40000) -> store_ent(ent,
    .., 1, main colour, main level, main attributes); any other entity -> xform_setup(x_matrix, type) when type < 5, then xform_store_ent(ent, &ok,
    NULL) - Mastercam's Xform transform-and-store, already ported for the geometry Xform functions (core_ui cui_xform.c). A stored copy records
    (ent +0x34, ent +0x20, 0) into ctx +0x37f8 by FUN_18011c7c0 (the old / new id pairs UpdateToolpathEntities reads).
  - The regeneration: BnciXform @18013f900 (decomp/xformop/bncixform.c l.561-655) appends FUN_18013fb40's new op ids (ctx +0x68) to the Toolpaths
    manager's IDArray COpMgrTree +0x3660; COpMgrTree::RegenSelected @1803653e0 (decomp/opman_tree_all.c l.22954-23430) clears it before the
    regeneration and afterwards, when it is not empty: if the first new op's op +0xd0 parent is an opcode 0x88 op, selects the new ops,
    bnci_regenerate(0, 1, 1, !power_user, 1) and restores the selection (l.23354-23401); else each new op bnci_regenerate(id, 2, 0, !power_user, 1)
    (l.23405-23430) - each new op is regenerated as an operation of its own type from its (transformed) chains, planes and parameters.
  - So a port = FUN_18011dcf0's new op record (section 14 above) + the geometry copies (cui_xform.c's xform_store_ent) + the tp entities' id
    remap + TransformPlanesInOperation + our own regeneration of each new op by its type (camop engines), proven by posted NC per source type.
    The callees listed under "Port needs" are still not dumped; Create new operations stays refused (cam_xformop.c).

## 15. Work offsets "By toolplane" and the planes list (2026-12-11) - `tools/tests/xform_wo_plane_test.sh`, xform_post_test wo_neg / wo_byplane
FUN_1801470f0 [decomp/xformop/fk_FUN_1801470f0.c] at each run's 1016, from TransformBnciLineByToolplane FUN_18014d300 (fk_d300.c l.32-37) / ByCoordinate
FUN_18014a300 (fk_a300.c l.535-544): param_2 = the saved 1013 (ctx +0x8688), param_3 = ctx +0x89f8 = the last 1014 those functions copied there as written
(fk_d300.c l.293-296, fk_a300.c l.427-450; the disassembly passes R8 = RSI + 0x89f8 at 18014d682 / 18014ab92, decomp/xformop/disp_89f8.txt), param_4 =
the 1016. (Corrected 2026-12-11: CreateBnci's own call f_gen.k2.c l.705 is the Source Geometry path only - local_8db8 exists only when ctx +0x3f09 and
FUN_18014a0a0 > 0, l.256-270 / 815-828 - refused here.) Assign new (a608 = 2, prm +0x60 off - GetNumberingMode, wo3.c):
- By instance (prm +0x17 = ctx +0x3ecf): FUN_18011ad00 (section 12). Taken unless it is below 0 (-1 after FUN_18011be20's warning 0x71).
- Else (By toolplane, or By instance below 0): the planes list ctx +0x57e0 (0xb0-byte entries: +2 view, +8 Matrix33, +0x50 world origin, +0x68 plane id,
  +0x92 work offset) is searched for the run's plane = the saved 1014's matrix (+0x18) and view_to_world(the saved 1013's +0x38, view +0x32) with
  Plane::MatrixAndOriginAreEqual @1803dbed0 (Matrix33 / P3D operator== = IsEqual(.., 0.) = 2e-7 per component and, for the matrix, the +0xc8 "invalid"
  bytes equal (Matrix33::IsEqual @1804296d0, decomp/xformop/plane_ctor.c l.3275-3300); decomp/xformop/plane_eq.c). The list's Plane is Plane(Matrix33,
  P3D, 1) @1803d6590 (plane_ctor.c l.2854-2895): PlaneBase::SetMatrix33 @1803e1020 takes the matrix only when IsValid (plane_valid.txt l.364-385), else
  Plane::Init's stays - NOT DECODED, so a run whose ctx +0x8a10 is not valid is refused; then every entry is valid and both bytes are 0. Found:
  its number. Not found: WorkOffsetUtil::GetMapNodeByFilePosition - the map is built only in mode 3 (FUN_180140bd0, decomp/xformop/t.c l.43-52), so
  empty - then start + increment x (the list's size) (FUN_18011be20), and the run's plane is appended (FUN_18011c8f0) with the matrix ctx +0x8a10 -
  the same bytes as the lookup's param_3 +0x18 (param_3 is ctx +0x89f8; was a guess before 2026-12-11). The list belongs to the BnciXform call's stack
  context (bncixform.c local_a748), one generation. Entries made here have plane id 0 (the 0xb0 bytes cleared); PlaneID(0, class 2) is not IsValid
  (id < 1: decomp/mastercam_viewanim.c l.339-372) and GetPlanePtrByID returns no plane (plane_ctor.c l.3062-3190), so the 1016's +0x68 is not written
  (was a guess). Ours: cam_xformop.c case 0x3f8. Effects: a Translate by Tool plane keeps one plane without Include origin (all copies = start) and
  one per copy with it; a By instance number below 0 now gets the list's number (xform_post_test wo_neg: G55 twice, no longer refused).
- The post of Assign new with Method Tool plane stays refused (section 12); mode 3 "Match existing offsets": section 16.
- The same numbering in the new-op path: TransformPlanesInOperation FUN_180120160 (section 14).

## 16. Work offsets "Match existing offsets stored in planes" (prm +0x60, mode 3) (2026-12-11) - `tools/tests/xform_wo_match_test.sh` (4 checks)
- **The map**: FUN_180140bd0 (decomp/xformop/t.c l.43-52), only in mode 3: CInterrogateMastercamFile::LoadForPlanes(void) @1803c6140 =
  Load(void) @1803c4db0 with InitMasks' +0xad = 1 (decomp/xformop/f_122170.c l.41-52; LoadForPlanes clears +0xac / +0xae / +0xaf / +0xb1 only), which
  copies Planes_exref - the session's planes, not the file on disk (load_for_planes.c l.1182-1199). BuildParameters FUN_18013d9a0(1, 0, 0, 1, 1, 0, 1, 0)
  (core_range.c l.476-500: planes only, automatic 0, number 0, matching mode 1, allow conflicts 1, start 0, step 1, no op lists); BuildWorkOffsetMap ->
  MapAddPlanes: GetPlanes @1802b7530 (named planes, id order, Plane +0x120 == 0) with +0x330 >= 0 -> node kind 4 -> MapAdd (CheckForConflict, the
  vector, the map). Ours: core_ui cui_planes.c planes_xf_list = the Planes manager's rows (pmgr_row_ids) with their work offsets (planes_mgr_row's rule:
  a plane made or restored here its +0x330, a system plane the part archive's - BARRELCAM DRAWING's Top has 5 - else -1), cam_plane_matrix, origin;
  hook cam_xformop.h xfop_planes_fn (NULL in cam_cli / tests: refused). Tolerances 2e-7: P3D() for a plane made here, and all 878 corpus archives
  (899 parts, 22680 matrix rows, 7560 origins, scan 2026-12-11) store 2e-7. Plane +0x120 is not in the archive: taken 0 (as nci_ascii.c).
- **The number** (fk_FUN_1801470f0.c l.43-183): as mode 2 (section 15) - By instance / the planes list / start + increment x size;
  GetMapNodeByFilePosition @180446c20 (plane_ctor.c l.3492-3540) needs a node whose +0x5d4 equals the 1016's file position (> -1): plane nodes keep the
  WorkOffsetNode constructor's -1 (MapAddPlanes does not set it), so never found - then l.140-153: GetMatchingWorkOffset(Matrix33(ctx +0x8a10), the
  run's world origin, exact false, conflicts false, mg 0) @1804471c0; a number >= 0 replaces the copy's and its plane is NOT appended to the list (bVar1
  cleared). The WorkOffsetUtil core is shared with the MP post's RenumberWorkOffsets port: viewer/mp/wo_node.inc / wo_map.inc (moved verbatim from
  nci_ascii.c; MPFAN output of BLOCK / WCS_EX-0_PROGRAMMED unchanged).
- **Dialog**: 2139 = DDX 0x85b -> prm +0x60 (mill_pages.c l.698), enabled with Assign new (l.948-949).
- **Proof** (our C code, broken on purpose once: red): WCS_EX-0_PROGRAMMED (2017 Handbook Vol 1: planes G54 work offset 0 at X5, G55 1 at X20), op 1
  in G54, Translate by Tool plane with Include origin, 3 instances 15 apart: By toolplane start 3 -> copy 1 (X20 = G55) 1, copy 2 3 (without Match: 3, 4);
  By instance -> 1, 4. No Mastercam NCI of these: UNCHECKED against Mastercam.
- Also decoded 2026-12-11: Matrix33::IsLeftHand @180429890 = (row 0 x row 1) . row 2 <= 0 (the disassembly: RCX row 0, R8 row 1 into v_cross_3D =
  this x param; plane_valid.txt l.1-30) - removes the "taken as row 1" guess of nci_ascii.c's wo_m_bad.


## 17. Create new operations and geometry (prm +0x67): PORTED for sources made here (2026-12-11, 3rd pass) - `tools/tests/xform_newops_test.sh`
Callees dumped: decomp/xformop/f_create2.c (33 functions of section 14's list, Ghidra DecompAt), the disassembly of FUN_18011dcf0 + FUN_180120160
decomp/xformop/fc_dis.txt (DisasmAt 18011dcf0-180120ad0).
- **Page 606** (FUN_1802615b0, mill_pages.c l.925-1018; DDX l.697 / 705): 1451 = 0x5ab -> +0x67, 2140 = 0x85c -> +0x52 "Keep this transform operation"
  (enabled only with +0x67); checking 1451 checks and greys Save planes 0x862 (+0x66), greys the Source radios 0xd03-0xd05 and sets Source = Geometry
  (+0x51 = 1, page +0xb2b0) with message_box_ok_str(mcmillres 335 "Changing your transform source from 'NCI' to 'Geometry'", title 2581) when it
  changes; it also unchecks / greys 0x673 (1651, no binding here) and calls FUN_180262060 (not decoded). +0x51 / +0x50 are read by CreateBnci only
  (core_range.c l.6240), not by the new-op path.
- **The Transform op** (FA 21-37): its section = bnci_wr_1005(op, 0x3ed, op_make_description(op, 0, .., 0x4f) = "Transform") + bnci_wr_eos (no -2,
  no copies) when it has no NCI; with Keep (+0x52 = rec 0x127a, FA local_174e): op +0x94 = 0 and op +0xe8 = 1 (POSTING OFF), SetOperation.
  **Without Keep the Transform op is deleted** (corrected 2026-12-12; the earlier "it stays" was wrong: FA / FUN_18013fb40 / xform_assoc do not
  delete it, bnci_section does): bnci_section (xform_assoc.c l.392-423) = BNCISection ctor FUN_180102420, run FUN_180105130, dtor FUN_1801028c0.
  FUN_180105130 case 3 (l.5636-5672): BnciXform(op, &failed); failed ops returned (BnciXform copies the context's IDArray, filled only when FA
  returns 0: FUN_18013fb40 `IDArray::Add(ctx, op)`) -> section +10 = 0, nothing deleted; else with op +0x1227 (Create new operations; nesting
  0x6c: op +0x1371 / +0x1372) on and op +0x1212 (Keep) off: section +0x2980 = the op id, +10 = 1. Single copies that fail do not stop it (FA
  f_alt.c l.194-199: DebugStr only). The dtor calls FUN_1801031c0 (l.24172-24325): +9 == 0 (cleanup not done yet; ctor l.7415 zeroes +8 / +9)
  and +0x2980 > 0 -> TpPartOpList::DeleteListAndDB(id, true, false) (l.24213-24227; param_2 = DatabaseRemove: out of the database, no undo
  buffer; param_3 false = mark_op_dependents not called, l.3715-3990). bnci_section returns to xform_assoc before the new ops are regenerated
  (l.241-255), so they stay. Ours: cui_xformop.c xfop_new_ops -> cui_ops.c op_delete_db (take_op + free_buf, its kind 23 / 4 references
  dropped); the callers (sheet OK, regen_finish) find the op gone by id. ctx a604 = -1 / 0 / 1 (f_reset.c l.148-152).
- **A kept Transform op posted again** (its posting toggled on): its section = 1005 description + eos. Mastercam: bnci_to_nci writes no 999 for
  an xform op and copies the 1005 (mccore_bnci_nci.c l.995-1006), no 1008 (no tool change); the MP hands a 1005 to pcomment$ (viewer/mp/mp_nciloop.c
  comment_post_call), the stock pst's pcomment2 writes "(" ucase(scomm$) ")" e$ (Generic Fanuc 3X Mill.pst l.610-612) = "(TRANSFORM)". Where the
  MP's comment trigger puts that block: the pst has comment$ in postblocks, so the MP's comm_mode is 1 (viewer/mp/mp_nciloop.c
  comment_in_postblock) and the 1005 waits in the comment buffer for the next comment$ = psof$ / ptlchg$ / ptlchg0$ of the next op (pst l.692 /
  711 / 744), ahead of that op's 1008. **User decision XF-KEEP (2026-12-12): our LinuxCNC post writes "(TRANSFORM)" there** (nc_post.c
  section_comments + post_xf_comments: the 1005 text upper-cased, pcomment2's "(" ")" without spaces, right before the next op's own comment /
  tool change / same-tool blocks). No posted op after it (peof$ has no comment$; the MP's end-of-file flush not decoded): refused.
  `tools/tests/xform_keep_post_test.sh` (3 checks: kept / kept_on "(TRANSFORM)" once, the program otherwise identical to the kept one /
  kept_last refused; red with the ptlchg0$ call removed).
- **Runs** (FA 43-151): the same setup and BuildRunList as the NCI path (ours: xfop_section with the capture, cam_xformop.c xfop_runs_from_view);
  per run (opcode 4): run +0x1e4 (Copy source) -> a new op; else number 1 skipped (bVar2) and the iteration (run +0xd0) - 1. Block for FUN_18011dcf0:
  +0x88 / +0x89 = Include origin / WCS (FUN_18014df80 / dd60), +0x8a / +0x8b = ctx 0x566e / 0x566f = prm +0x111 / +0x112 for Mirror only
  (f_reset.c l.214-216), +0x98 iteration, ctx +0x56a0 = By instance flag (!nesting && prm +0x17 && a608 >= 2), ctx +0x5680 = the iteration.
- **New op** (FC 750-803): a copy of the LIVE source record; op +0x80 / +0x84 = -1, op +0xe8 = 0, op +0xc9 = 0, op +0xe0 = 0, op +0x28c (rec 0x2f4) = the
  Transform op's, op +0x9b8 cleared (non-wire); MoveOperation after the previous new op (FC 1104-1107, the first after the Transform op).
  Ours: camop_clone of the source CamOp (its parameters = its record), file_op_id -> src_op_id (the save's record base), mg_tp = the Transform op's
  +0x2f4 when it is a group made here else the part's default, inserted after the previous new op (cui_ops.c camop_put_at).
- **Geometry** (FUN_18011d930, f_create2.c l.1887-2150): each library geometry entity (the source's chained entities, once) -> FUN_180122170 with
  xform_setup(x_matrix, ctx +0x5664: 1 Rotate, 3 Translate) on the first only, then xform_store_ent; the entity's own record (level, colour; the
  background colour -> main_color, l.2066-2071); a failure fails the whole new op (-1). Old / new pairs -> UpdateToolpathEntities' remap (FUN_180120d90:
  the first matching pair; chains keep their order and direction for Translate / Rotate). Ours: cui_xform.c xf_copy_ent (xf_ent_m, the x_matrix
  transposed: Mastercam's xform_pt is p . M + t).
- **Planes, Coordinate** (FC 1205-1220): with the By instance flag: FUN_18011ad00 (start + increment x iteration) into op +0x602 (Tplane +0x92) and
  op +0x6b2 (Cplane +0x92); below 0 -> warning 0x71 and the new op is not made (-1). Else unchanged.
- **Planes, Tool plane** = TransformPlanesInOperation FUN_180120160 (f_create2.c l.2393-2750; param_3 = block +0x88 Include origin, param_4 = +0x89
  Include WCS, param_5 = ctx +0x8af0 -> the work-offset state, param_6 = the 3 Planes, from the call at 18011f218-18011f24a): for WCS (only with
  Include WCS), Tplane, Cplane: Plane::Transform(plane, M, true) (@mastercam 1803df750, mc_view.k.c: returns the view number, > 0 also when
  unchanged); a new Plane(type 3 / 1 / 0) with that matrix and the transformed origin (Include origin) or the plane's own; SearchPlanePtr(matrix,
  origin) else MastercamPlanes::Add (named by FUN_18011bb30); the work offset by GetNumberingMode: -1 / 0 -> -1, 1 the op_view's own, 2 By instance
  (FUN_18011ad00, >= 0 taken), else the planes list ctx +0x57e0 (MatrixAndOriginAreEqual, entries >= 0), else start + increment x the list's size
  (FUN_18011be20 below 0 -> warning 0x71, -1) and the op_view appended (FUN_18011c8f0: R8 = the op_view, 1801208f4); 3: GetMatchingWorkOffset after
  a local (local_c8) NOT DECODED. A new plane: SetWorkOffset, the plane ids list +0x89e8, MastercamPlanes::Set. op_view = Plane::Convert, +0x92 = n.
  Ported: the system planes at the world origin (SearchPlanePtr finds a system plane first: the lowest ids); a plane of its own (Rotate by Tool
  plane, Include origin) refuses the whole Transform before anything is made (MastercamPlanes::Add for a new op: NOT PORTED); mode 3 refused.
- **Parameters**: FUN_18011ff30 (plane vectors: opcodes 0x1c / 0x1d / 0x2d / 0x2e / 0x6e-0x71 only), FUN_180120ad0 (reference points op +0x158 /
  +0x298 with op +0x150 / +0x292 - an op made here has none), FUN_1801174a0 / FUN_18011c9b0 (fields by opcode; for opcodes 1, 2, 0x12, 0x64, 0x66,
  0x69, 0x86 none), FUN_180116f90 (|run +0xc8 angle| >= tol: opcode 3 Pocket op +0x11e8 rough angle += the angle (radians) unless the Rotate page's
  plane prm +0x98 and the op's Tplane are not parallel), FUN_180116a70 (opcode 0x84 only), FUN_18011d6d0 (with ctx 0x566e: Mirror only).
- **Regeneration**: xform_assoc (decomp/xformop/xform_assoc.c l.237-255) after bnci_section: with +0x67 each new op bnci_regenerate(id, 2, 0, 0, 1)
  (RegenSelected: section 14). Ours: camop_regen per new op (its engine), failures leave the op dirty and are reported.
- **Refused** (NOT PORTED, nothing made): a stored op as source (its library copy and tp entity remap), surfaces / solids / solid chains
  (FUN_180118750), drill points (not kept with their entities here), manual entry (InitOperationViewsToActivePlanes), Mirror (FUN_18011be60 and
  the chain reversal FUN_18011c0b0 .. FUN_18011b060), a plane of the part's own, Tool plane copies in a plane of their own, mode 3.
- **Project**: the new ops are ops of the project; on reading it, a clean new-op Transform gets its 1005 + eos section only (not made again).
  Regenerating the Transform op (dirty source, edit) makes new ops again, as Mastercam's BnciXform does (OMgetNextOpId each time).
- **Unchecked**: XfApplyColorLevelToResult's state for this call (the dialogs' attributes; ours: the entity's own as the record copy says).
- **Post** (nc_post.c post_wcs_change, Generic Fanuc 3X Mill.pst ptlchg0$ l.717-722): a work offset change at a null tool change is now written for
  every op (was: only a Transform's copies) - the new ops are ordinary ops with their own work offsets. Changes the NC of any program whose
  consecutive same-tool ops have different work offset words (before: the first op's G5x was kept - wrong). The pst's full condition is
  `mi1$ > one & workofs$ <> prv_workofs$`: mi1$ > 1 is the same gate pwcs (l.840-860) has at a real tool change, where this post always writes
  the G5x word (the user's proven format), so only the workofs$ half applies here. The pst's block is `sgabsinc, pwcs, pfxout, pfyout, pfzout`
  (no motion code; prapidout / plinout follow with `sgcode only if changed); ours writes "G0 G90 G5x X Y Z" on one line - kept from the earlier
  Transform pass, listed as a QUESTION, not changed. Checked 2026-12-12 (post_identity.sh master 38929ec9 vs this branch, user parts + net corpus):
  every user part posts G54 only, so none can change; see the TODO entry for the corpus result.
- **Proof** (`tools/tests/xform_newops_test.sh`, 10 checks, our C code broken on purpose once: the x_matrix not transposed in xf_copy_ent -> rotate
  red): Coordinate / Copy source / By instance G55, G57 / Tool plane By instance and By toolplane / Rotate 90-180-270 / project reload; refused:
  Tool plane + Include origin, Mirror. Without Keep the Transform op is deleted (nokeep: 3 ops left, all posted; red with the delete disabled).
- **Not done**: section 12's Tool plane post (mcpost FUN_18003add0, MP CPostRunFiveAxis setmap / toolpl) - not decoded this pass.

## 18. The Post pre-pass FUN_18003add0 "Output Tplanes relative to WCS" (decoded 2026-12-12)
- **Runs by default.** Gate: `post_settings[0xc]` (FUN_1800394e0, decomp/mcmill_all.c l.40486-40488) = the Post dialog 25518 check box
  109 "Output Tplanes relative to WCS" (mcpostres template; CPostDlg::DoDataExchange l.2731 DDX id 0x6d -> this +0x24a8, OnInitDialog
  mcpost_msg.c l.4144-4150 shows post_settings +0xc, 1 without a settings block; OnOK l.4509-4510 stores it). Its default is **1**
  (default_post_settings, the control definition's post settings: formats/align_geo.md 4.1, mc-test01's control 1 too). Our MP route keeps
  it 0 until 2026-12-12 (now on, below).
- **What it does** (decomp/mcmill_all.c l.41990-42224, mill branch, product bit 0x10 off): per op section (param +0x18 list, each its
  CBnciReadWrite at +0x30), records in order; the latest 1013 / 1014 / 1016 / 1017 / 1027 kept; when all five are there (lathe: 1017
  not needed): Pt = Plane(1014 matrix +0x18, view_to_world(1013 +0x38, view 1013 +0x32), type 1); Pw = Plane(1027 matrix +0x18,
  view_to_world(1027 +0x60, find_view_m(1027 matrix)), type 3); `Pt -= Pw`; 1014 matrix = Pt's, 1013 +0x32 = Pt.GetShortViewNo(true),
  1013 +0x38 = world_to_view(Pt origin, that view). The same for the construction plane: Plane(1017 matrix, view_to_world(1016 +0x28,
  view 1016 +0x20), 1) -= Pw -> 1017, 1016 +0x20, 1016 +0x28. Then the five pointers are cleared (the next group).
- **Plane::operator-=** (mastercam.dll @1803d74d0 -> SubtractPlane @1803df620 -> SubtractMatrix33AndOrigin @1803df470; dumped
  2026-12-12 with DumpDecomp from ~/mastercam-re/ghidra mc2017): Pw's matrix == Matrix33() (= identity, Matrix33::Matrix33 @180427890,
  decomp/mastercam_plane_convert.c l.1002-1012) and its world origin == P3D() -> nothing changes (FindViewNo only); else CalcXmatrix(this,
  W, wO, identity, 0) and Plane::Transform(this, X, true). **CalcXmatrix** @1803d7b90 (dumped 2026-12-12: decomp/xformop/plane_sub.c,
  disassembly plane_sub_dis.txt): Ghidra drops operator*'s third operand; the disassembly (1803d7c51-1803d7cc4) passes ret = [rbp+0x70],
  a = param_3 (identity), b = [rbp+0x20] = W's rows transposed, and SYSTYPES operator*(ret, a, b) = b . a, so R = W^T; t = param_4 (P3D())
  - wO . R (1803d7cca-1803d7d83, t_j = -sum_i wO_i R[i][j]). With xform_pt (p . R + t) X maps a world point to (p - wO) . W^T = its
  WCS coordinates; Plane::Transform: M' = M . R (MultiplyMatrix33(X.m, M) = operator*(X.m, M)), origin' = xform_pt(origin, X).
- **Ported 2026-12-12** (viewer/mp/nci_ascii.c tplanes_relative_to_wcs, between assign_tool_changes and renumber_work_offsets, in place
  in the route's copy of the part file; always on, the Post dialog is not ported). Corpus (1381 parts, nci_dump before / after): 1373
  identical (all the user's parts); 8 change their NCI: WCS_EX-0_PROGRAMMED 2017 / 2018 / X9 (WCS Top at (5, 10.237, -2.487): the
  1013 / 1016 origins become 0 0 0), TUTORIAL #1 TURNING 2017 / X9, AEROSPACE, SWARF 5-AXIS (WCS not Top), TUTORIAL 9 (2018, WCS Top
  at the origin: 1013 / 1016 view 55 -> 53, the first stored view with the same matrix - FindView's first match, if Mastercam's view
  table holds the part's views under the same numbers: unchecked). MP output (Generic Fanuc 3X, mp_cli) of all 8 before / after:
  identical but the file name / date. FALSE FLOOR (2017 / 2018): rewritten in the last bits only, NCI text identical. Refused (NOT
  PORTED): a section rewritten here (Op.nci) whose planes would change. Unchecked: the Plane ctor's handling of the stored matrix
  (written back as stored when the WCS is Top at the origin), FindView's row tolerance (2e-7 as find_view_m).
  Proof `tools/tests/mp_tplane_rel_test.sh` (2 checks; red with the call removed).
- **View lookup and tolerance decoded (2026-12-12, 6th pass)**; dumps in a scratch folder (not kept): mccore store_db_ent @1802c5dd0,
  mastercam.dll DbViewMap::* (Add 1803e9800, FindByMatrix 1803ed510, GetNewViewNo 1803ee1e0, DbViewMapNode ctor 1803e81b0 / FindNewViewNo
  1803edb80, FromMcViews 1803edc30), Matrix33::operator< / RemoveNoise / SetTol / CheckAndFixMatrix, P3D::P3D(p_3d) @18042f700.
  (a) GetShortViewNo(true) = FindView (decomp/mastercam_findviewk.c l.647-760): identity first, then views 1..n in number order, the
  **first** match (two views with one matrix: the lower number); equal = P3D::IsEqual per row, **|d| < 2e-7 strict** (plane_ctor.c
  l.3470-3490; the tol is P3D(p_3d)'s 0x3e8ad7f29abcaf48 = 2e-7, Matrix33::GetTol = the smallest row tol). find_view_m (mx33_match) is
  |d| <= 2e-7. The port's lookup (nci_ascii.c tpv_find_short) now uses the strict test for GetShortViewNo, <= for find_view_m.
  (b) **No plane re-normalisation**: Plane(Matrix33, P3D, type) -> PlaneBase::SetMatrix33 @1803e1020 copies a valid matrix as it is
  (Matrix33::operator=) and caches FindViewNo(m, type != Gview) at +0x11c (decomp/xformop/plane_valid.txt l.364-390); an invalid matrix
  is not set. (c) **The session view numbers are not the part's**: File > Open puts each stored view record (DB_ID 0x200 sub 0)
  through DbViewMap (store_db_ent: FindByMatrix after Matrix33::RemoveNoise(1e-7, DbViewMap +0x48); a new node's number = FindView(add
  false) - a reserved / already present view - else GetNewViewNo -> FindNewViewNo(true) = AddMCView n_views + 1) and rewrites the
  record's +0x6a; two stored views with one matrix share one node (one session number); entity view numbers are remapped by
  FUN_1802d2f90 / FUN_1802a0a90 (arcs, notes, ...). No decoded path remaps the NCI's 1013 +0x32 / 1016 +0x20 (the only other caller,
  mccore FUN_1802b19a0, still times out in Ghidra), and whether init_db resets n_views to 18 is unchecked. So TUTORIAL 9's 55 / 53 is
  session numbering, not decodable from the part: **the rewrite now refuses (NOT DECODED) a section whose 1013 / 1016 names a view the
  part neither reserves nor stores** (before: read as the identity). Corpus (1380 parts, nci_dump): only TUTORIAL 9 hits it (op 3,
  already refused for its machine group). Where the view is stored the port keeps the part's numbers (session renumbering unknown;
  the NC output depends only on the matrices / origins: the 8 changed parts' MP output identical). mp_tplane_rel_test t9_view55
  (red with the refusal disabled).
- **Consequence:** with the WCS Top at the world origin (every user part; a Transform copy without Include WCS keeps its source's WCS)
  the pre-pass leaves every matrix and origin as it was (the view numbers looked up again only), so the Tool plane copy post depends only on
  the MP's handling of a 1014 other than Top: CPostRunFiveAxis SetInitialToolplaneMatrix / setmap / toolpl (viewer/mp/mp_nciloop.c
  l.1556-1620, partly ported on master since; the header's NOT DECODED line is older) with the pst's rotaxtyp$ / mi4$ settings, and
  the Generic Fanuc 3X Mill.pst's handling of the resulting axis$ / c$ (no rotary axis on a 3-axis post). **Next:** what the 3X pst does
  with a tool plane rotated about Z only (Rotate by Tool plane about the Top origin) - its rotaxtyp$ default and whether ptlchg$ / pwcs
  write anything for c$; until then section 12's refusal stays.

## 19. The 3-axis post of a tool plane turned about Z; Tool plane copies posted (2026-12-12)
- **What Mastercam's post writes** (proof `tools/tests/post_tplane3x_oracle.sh`, mp.dll + mcpost.dll through tools/peloader --mcpost, the stock
  Generic Fanuc 3X Mill.pst unchanged, mc-test01's NCI varied by post_rotary_gen.py): every op's 1014 replaced by a turn about Z (0 / 45 / 90,
  90 / 180 / 270, 30 / -30 / 350, -90 / -135.5 / 10.123, 0 / 12.5 / 359 degrees, with and without the drill records' planes) and also with the
  1013 / 1016 origins moved (100 50 0, -20 7.5 10): **mp.dll writes the Top program line for line** (only the program number line, the NCI file
  name, differs). Turns about X / Y too (no rotary words: rotaxtyp$ 0). Our MP engine matches mp.dll on all 39 programs. In the MP:
  CPostMath::tpmap maps x$ only for rotaxtyp$ 2 / 4 and map_top writes x4$ only (viewer/mp/mp_nciloop.c); setmap / toolpl give matm1$ /
  axis$ / c$, which the 3X pst never writes; its pxyzcout takes x$ = the NCI's plane-local point.
- **Consequence for Transform "Tool plane" copies** (TransformBnciLineByToolplane, section 5: points plane-local in the copy's plane):
  Mastercam's 3-axis post writes each copy as the source's plane-local program, under its own work offset (Assign new); FUN_18003add0
  (section 18) changes the plane records only. The LinuxCNC post (nc_post.c) writes a stored section's points as they are too
  (stored_events), so the refusal of section 12 is **lifted** for planes turned about Z (section_tplanes_about_z: every 1014's Z row
  (0, 0, 1)); a plane that tilts the tool axis stays refused (3-axis post). **Ours (safety)**: copies in different planes (1014 matrix +
  1013 origin) under one work offset (Start / Increment giving the same number) are refused - they would be cut in the same place
  (section_wo_planes_distinct). cui_xformop.c xfop_post_unsafe (a Rotate by Tool plane made here) is **lifted for Assign new** by user
  decision XF-ROT (2026-12-12, "Post like Mastercam"): each copy's plane-local program, unturned, at its own G5x - the user sets turned work
  offsets on the machine. Without Assign new it still refuses (one offset for every turned copy).
- `tools/tests/xform_post_test.sh`: wo_toolplane_org1 (Translate by Tool plane + Include origin, Start 1 / Increment 1: "G54 X60.;G55 X60.;
  G56 X60.", 3 cuts; red with section_tplanes_about_z returning 0), wo_toolplane_org / wo_byplane_org (Start / Increment 0: refused, one
  G54 for different planes); rot_toolplane_wo (Rotate by Tool plane # 3 at 90, Assign new By instance Start 1 / Increment 1: "G54 X60.;
  G55 X60.;G56 X60.;G57 X60.", 4 cuts; red with xfop_post_unsafe ignoring Assign new), rot_toolplane_same (Increment 0: refused, "share G55"),
  rot_toolplane_nowo (no Assign new: refused).
