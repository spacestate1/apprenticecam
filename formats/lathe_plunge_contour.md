# Lathe Plunge Turn (opcode 224 = 0xe0) and Lathe Contour Rough (opcode 72 = 0x48): survey decode (2026-12-02)

Status: DECODE (survey level), nothing ported. **No oracle**: no sample on this machine with stored NCI holds opcode 224 / 225 or 72
(every sample set scanned 2026-12-02: ~/mastercam-re/files, <mastercam-samples> incl. the emastercam 2017 / 2018 Lathe
courseware - its PLUNGE-TURN.mcam has no operations -, tools/tests/screenshots/PARTS, shared Mcam2017); only the default records in
`shared Mcam2017/lathe/Ops/LATHE_INCH.mcam-defaults` (0xe0 op 163, 0x48 op 246) and `LATHE_MM.mcam-defaults` (0xe0 op 164, 0x48 op 313).
Per decision L-1 / L-2 neither op can be ported until a Mastercam-made op with NCI exists.

Sources: `~/mastercam-re/work/lathe/dump/mclathe_all.c` (= decomp/mclathe_all.c; functions cited `Name 0xaddr`, line numbers of that dump
in brackets where useful), mclatheres.dll strings (`tools/pe_strings.py`) and templates (`exports/mclatheres_dialogs.tsv`), the defaults
records (mcam_walk; op = record + 0x68). All offsets below are **op offsets** (record offset = op + 0x68). Labels: "as read" = from the
code cited; **NOT DECODED** = function seen, rule not read.

Opcode names: formats/opcodes.tsv (72 "Lathe Contour Rough" 4647, 224 / 225 "Plunge Turn" 11115). Menu commands (decomp/opman_create_map.tsv):
4151 `lathe_plunge_turn` (0xe0), 4447 `lathe_contour_rough` (0x48). Command labels (mclatheres 32864 / 32887): "Create Lathe Plunge Turn
Toolpath... / Pl&unge Turn..." and "Create Lathe Contour Rough Toolpath... / &Contour Rough...".

Note for tools/tests/lathe_oracle.py: its NAMES table labels 71 / 72 "Canned rough" / "Canned finish"; by formats/opcodes.tsv 71 is Lathe
Dynamic Rough and 72 Lathe Contour Rough (canned rough / finish are 202 / 201). Only a label; no op of either opcode is in its parts.

---------------------------------------------------------------------------------------------------------------------------------------

## 1 Contour Rough (0x48)

### 1.1 The command (`lathe_contour_rough 0x1801a2860`)
- `IsLatheOpSupported(0, 0x48)`, `MtJobSetupComplete(1)`, `CheckInsertInLockedGroup` (as the other lathe commands, lathe.md 12.1).
- **Stock required**: `LATHEPROJECTCLASS::StockDefined(0)` or `StockDefined(1)` (left / right spindle stock, lathe.md 7.2), else
  `post_warning(0x196c)` = mclatheres **6508** "Stock must be defined in machine group properties before a lathe contour rough toolpath can be
  generated." and nothing is made. (Dependency: the machine group's stock components - the lathe-mgroup branch.)
- `newOp = 1`; `init_operation(op, 0x48, 1, ok)`; `ActivePlaneSaveRestoreAll`; `lathe_toolpaths_start(op id)`; `ContourRoughTp` ctor +
  **`ContourRoughTp::NewOperation 0x18027f560`**; `succf_return` / `error_return`.
- NewOperation: `sld_init_solid_lathe_chains_selection(op +0x6d2, op +0x720)`; **`CLChainAndCtour::get_valid_chain(chains, opcode, type 0)`**
  (Rough uses type 1, Finish type 3 - lathe.md 12.3 / 13.1; what type 0 accepts in `analyze_lchains` is NOT DECODED here);
  `sld_clear_solid_lathe_chains_selection`; ok -> op +0x8c = 0, `save_chain_op`, `free_chains`, `edit_lathe_operation(0, op, 1, ..)` ->
  OK: DatabaseRetrieve, `UpdateListAndDB`, `bnci_section(op id, 1, 1, ok, 1)`; a failing bnci_section -> `post_warning(0x1281)` = 4737
  "Error making toolpath." but the op is **kept** (ok forced back to 1). Every earlier failure -> 4737 + `DeleteListAndDB` (asserts
  ContourRoughTp.cpp 0x70 / 0x78 / 0x94). Then `close_solid_chains_temp_file`.
- Chain prompt (`GetLatheChainPrompts` case 0x48, shared with 0x3d / 0xd3): 0x864 = 2148 "Select point or chain contour".

### 1.2 InitOperation tail
- `reset_lathe_op_prm_defaults 0x1801d3170` case 0x48 (dump l.331192): common part (op +0xb78 / +0xb70 = group +0x16a0 / +0x1698, op +0xb3c =
  op +0xb3a = 1, lathe.md 7.1) and **op +0x1248 .. +0x1387 (0x140 bytes) := block 0x1804b3e10**, filled by `init_lathe_op_prm_defaults
  0x1801d2630` (dump l.330886..330925): memset 0x140; +0x00 = -0.1 in / -2.0 mm (metric initial value 0xc000000000000000); +0x38 = 1; +0x58 'S';
  +0x60 = 0.02 in / 0.5 mm; +0xa0 = +0xa8 = 0.0707106781 in / 1.41421356237 mm (0x3fb21a1851eae031 / 0x3ff6a09e667f055a); +0xd8 = 1;
  +0xf8 'S'; +0x100 = 0.02 / 0.5. **The same pattern as the Rough (0x3c) and Finish (0x3d) blocks** (lathe.md 12.2 / 13.2); here it lands on
  Contour Rough's lead in / out `prm_lathe_ee` at op +0x1248.
- The defaults file source rule (default_ops_get / list_op_get_prev copy branch) is mccore's InitOperation, opcode-general (lathe.md 12.2).

### 1.3 The sheet
- edit_lathe_operation (0x1801c7480) tool page: opcode 0x48 falls to the **default** case: `toolpg_IDD` 0x994 = **2452** (0x1937 = 6455 with
  GetProdEnableBits() & 0x100, the Mill-Turn product) - the same tool page as Finish (lathe.md 12.4).
- CLTpSheet page creation (dump l.341556): `ContourRoughCutPg` (0x113c0 bytes; ctor 0x18027c460: `MCPropertyPage(0x1962)` = template **6498**
  "Contour Rough Parameters"), tab text `LoadString(0x196d)` = **6509** "Contour rough parameters", PSP flags 0xa8; `ToolPrmBase::SetPropSheet`
  on its `ContourRoughPgPrm` (page +0x21a8). `CLTpSheet::InitTabPages 0x1801e4170` case 0x48: op +0xf4 == 1 -> the sheet opens on this page
  (assert TpProp.cpp 0x61e).
- `OnSetActive 0x18027e400`: SetRestCtrls, LoadDirectionComboBox, UpdateData(FALSE), the sheet's help id +0xad90 = 0x1962.
- `OnInitDialog 0x18027dcc0`: SetDialogText (NOT DECODED), bitmaps 822 / 941 transparent, LoadDirectionComboBox, MapToDlg, EnableControls,
  SetBitmaps (NOT DECODED).

### 1.4 The Contour Rough page: control -> op field (DoDataExchange 0x18027cac0, MapToDlg 0x18027d180, MapToOp 0x18027d7a0)
MCReal value at member + 0xc00. Op = `cur_op`.

| control (6498) | label | page member | op field | rule (as read) |
|---|---|---|---|---|
| 5387 combo | Rough Direction | int +0x20cc (combo +0x49c8) | op +0x11c0 i16 | MapToDlg clamps 0..3; items = 4 bitmaps (resource ids 0xc37..0xc4e chosen by turret top/bottom, VTL and the tool's Orient in {1,4,5,8}: `LoadDirectionComboBox 0x18027ce90`), meaning NOT DECODED beyond `SetAbsRoughingAngle`'s 0 OD / 1 ID / 2 face / 3 back face (lathe.md 5.3, same function used, 1.6) |
| 231 / 232 radios | One-way / Zig-zag | byte +0x11352 | op +0x11c2 u8 | 0 one-way, 1 zig-zag |
| 818 edit | Stock to leave in X | MCReal +0x8370 | op +0x11c8 f64 | range -1e30..1e30 |
| 819 edit | Stock to leave in Z | +0x9168 | op +0x11d0 f64 | |
| 1048 edit | Linearization tolerance | +0x9f60 | op +0x11d8 f64 | MapToDlg raises it to tol; shown only for chains with splines (`check_chains_spline`, as Finish) |
| 1299 / 1300 edits | Entry amount / Exit amount | +0xad58 / +0xbb50 | op +0x11e0 / +0x11e8 f64 | min 0 |
| 5472 / 5473 radios | Constant offset / XZ offset | byte +0x11353 | op +0x11f0 u8 | 1 = constant (`OnConstantOffset` sets 1); EnableControls: 1 -> Offset 5477 on, X / Z offset off; 0 -> the reverse |
| 5477 edit | Offset | +0x12d0 | op +0x11f8 f64 | |
| 5478 / 5479 edits | X offset / Z offset | +0x4d8 / +0xc948 | op +0x1200 / +0x1208 f64 | |
| 5480 / 5481 edits | Minimum cut / Minimum air | +0xd740 / +0xe538 | op +0x1210 / +0x1218 f64 | readers NOT DECODED |
| 1403 check + 1402 button | Semi Finish... | check +0x2a98 | op +0x1228 u8 | button: `OnSemiFinishPb 0x18027e2a0` -> CLSemiFinish dialog (template NOT looked up) on op +0x122a i16, +0x1230 / +0x1238 / +0x1240 f64 |
| 816 check + 820 button | Lead In/Out... | check +0x29c0 | op +0x888 u8 | button: `GetEEPrm(sheet, op +0x1248, comp type idx, comp dir)` (`OnEEPb 0x18027dc70`) |
| 1046 button | Plunge Parameters... | bytes / doubles +0x11355.. | op +0x1388.. | `OnPlcutPb 0x18027df50` -> `FUN_1800e08c0` = CLPlungeParamsDlg (lathe.md 12.6) with (mode op +0x1398, angle op +0x1390, angle op +0x13a0, op +0x1388, op +0x1399, op +0x13a8) in the argument positions Finish passes (mode, back angle, front angle, start, back check, front check) |
| 1413 check + 1414 | Filter... | check +0x2660 | op +0x2d2 u8 | button `FUN_1801d1b30(sheet, op)` NOT DECODED |
| 5196 check + 5197 | Tool Inspection... | check +0x2b70 | op +0x13b0 u8 | button: `LatheToolInspectionDlg(.., op +0x13b0)` (prm_ltool_inspect); the check is greyed and cleared when the machine is `CCNCMachine::FromMCExtensions` |
| 5198 check + 5199 | Chip Break... | check +0x20d0 | op +0x1460 u8 | `OnChipBreakCb 0x18027db20`; button `FUN_18029a980(sheet, op +0x1460)` (prm_lathe_chip_break) |
| 852 combo | Compensation type | int +0xf334 | op +0x568 i16 | MapToDlg: 0 -> 0, 1 / 2 -> 2, 3 -> 3, other -> 4 (combo index; CCutterCompComboBox items NOT DECODED); MapToOp writes the index back |
| 846 combo | Compensation direction | int +0x20c8 | op +0x56a u8 | (op +0x56a != 0) |
| 908 combo | Roll cutter around corners | (combo +0x2d20) | op +0x56b u8 | clamped 0..2 |
| 5330 check | Optimize cutter comp in control | (+0x111a0) | op +0x56c u8 | enabled only for a new op with comp index 1 |
| 1381 combo + 271 button | Stock Recognition / Adjust Stock... | int +0xf330 | - | `SetRestCtrls 0x18027ea30`: index 2; not a new op -> combo and button disabled; new op -> button enabled = `CAppBdry::InitVars(.., op, op +0x1248, op +0x11d8)` (NOT DECODED). `OnAdjustStockPb 0x18027da70` -> `AdjustOuterBdry(op id, op, op +0x1248, op +0x11d8)` (NOT DECODED). `OnSelchangeRestDd`: op +0xb68 = 1, op +0x1458 = 0 |
| - | - | - | op +0xb68 = 1, op +0x1458 = 0 | MapToOp always (Use stock) |

### 1.5 prm_lcontour (op +0x11c0; `ContourRoughTp::GenerateToolpath 0x18027ee20` local `prm_lcontour` = ent +0x1228)
| prm+ | op+ | type | meaning (source) | INCH def. | MM def. |
|---|---|---|---|---|---|
| 0x000 | 0x11c0 | i16 | rough direction (page 1.4; GetAllGeometry passes it to SetAbsRoughingAngle) | 0 | 0 |
| 0x002 | 0x11c2 | u8 | zig-zag (RoughOneArea / RoughOnePass toggle this[0x1198]) | 0 | 0 |
| 0x008 / 0x010 | 0x11c8 / 0x11d0 | f64 | stock to leave X / Z (CompPart lthcc0 'R'; SemiFinish subtracts them) | 0.01 / 0.01 | 0.2 / 0.2 |
| 0x018 | 0x11d8 | f64 | tolerance passed to build_lctour / OuterBdryCtour / CAppBdry (as Rough prm+0x48) | 0.001 | 0.02 |
| 0x020 / 0x028 | 0x11e0 / 0x11e8 | f64 | entry / exit amount (+0x20 passed to DoToolInspectionRetract; rest NOT DECODED) | 0 / 0 | 0 / 0 |
| 0x030 | 0x11f0 | u8 | constant offset | 1 | 1 |
| 0x038 | 0x11f8 | f64 | offset (constant) | 0.1 | 2.0 |
| 0x040 / 0x048 | 0x1200 / 0x1208 | f64 | X offset / Z offset | 0.1 / 0.1 | 2.0 / 2.0 |
| 0x050 / 0x058 | 0x1210 / 0x1218 | f64 | minimum cut / minimum air | 0.1 / 0.1 | 2.0 / 2.0 |
| 0x068 / 0x06a | 0x1228 / 0x122a | u8 / i16 | semi finish on / passes | 0 / 1 | 0 / 1 |
| 0x070 / 0x078 / 0x080 | 0x1230 / 0x1238 / 0x1240 | f64 | semi finish step / stock X / stock Z (SemiFinish: OffsetContour(passes, step, X - prm+8, Z - prm+0x10)) | 0.1 / 0.01 / 0.01 | 2.0 / 0.2 / 0.2 |
| 0x088 | 0x1248 | prm_lathe_ee | lead in (+0 / +8 vector: Z, X) | (-0.1, 0) | (-0.1, 0) |
| 0x128 | 0x12e8 | (ee +0xa0) | lead out vector | (0.0707, 0.0707) | (0.0707, 0.0707) |
| 0x1c8 | 0x1388 | prm_lathe_plunge | +0 u8 start (1), +8 back angle, +0x10 u8 mode (1), +0x11 u8 back check, +0x18 front angle, +0x20 u8 front check (CompPart: `apply_maximum_plunge_angle(.., prm+0x1c8, op +0x13a0, op +0x13a8, dir, ..)`) | 1, 0, 1, 0, 0, 0 | same |
| 0x1f0 | 0x13b0 | prm_ltool_inspect | tool inspection on; +0x88 (op +0x1438) interval (InitVariables) | 0, 0.1 | 0, 2.0 |
| 0x298 | 0x1458 | u8 | cleared by MapToOp / stock recognition change; reader NOT DECODED | 0 | 0 |
| 0x2a0 | 0x1460 | prm_lathe_chip_break | chip break on; +0x28 (op +0x1488) amount | 0, 0.1 | 0, 2.0 |
Other op fields in both defaults records: op +0x888 = 1 (lead in/out on), op +0x2d2 = 0, op +0xb68 = 1, op +0x568 = 0, op +0x56a = 1,
op +0x56b = 1, op +0x56c = 1. (The MM record's lead vectors are the inch numbers -0.1 / 0.0707 - measured, unlike reset's -2.0 mm block,
which replaces them at InitOperation.)

### 1.6 The engine (`regen_lathe_contour_rough 0x1801a5330` -> `ContourRoughTp::GenerateToolpath 0x18027ee20`)
regen: `lathe_product_level_ok(0)`, GetProdEnableBits() & 0x120 else 0xefd warning, `update_graphics`, then GenerateToolpath:
1. `FixLatheToolOrigin`, `SetMtHomePos`, OpByID + DatabaseRetrieve (asserts ContourRoughTp.cpp 0xbc / 0xc4), `GetOpLatheMachine`.
2. **`ContourRoughGeometry::GetAllGeometry 0x18027fe00`** (ContourRoughGeometry is built on `CRoughTpGeometry`: its InitVariables,
   SetAbsRoughingAngle and the +0xd10..+0xd30 angle fields are Rough's, lathe.md 5.1):
   - stock polygon: op +0x541 == 0 -> index 0 (left) else 2 (right), +1 by `YStatus` / TopTurret (the Rough rule, lathe.md 7.2);
     `PolygonDefined` false -> 6508 (stock required) and fail.
   - chains from the op (`chain_regen_op`, `chains_from_db_op`); op +0xb68 set -> `OuterBdryCtour(op, op +0x1248, op +0x11d8, ..)` (the
     stock ctour; stored back with UpdateListAndDB); `build_lctour(op, op +0x1248, chains, ..., tol op +0x11d8, entry points this+0x80 /
     count +0x6c0, exit points +0x6c8 / +0xd08)` - Rough's builder. No part records -> 0x1282 warning (string NOT looked up).
   - op +0xb68 == 1 and no stock chain -> the OuterBdryCtour result is the stock ctour.
   - the stock polygon (scaled 1 / MathScale into polygon 0x19, `BdryEntsToCtourRecs`, shifted by the op's view origin op +0x720 through
     `world_to_view`) and the part's points (`CtourToPts`; a single line part: its mid point added): the first part point inside the stock
     (`CLatheToolpath::TestPointWRTCtour == 2`) -> `SetAbsRoughingAngle(op planes, 0, prm+0 direction, part, ..)` -> cos / sin; part and
     stock rotated into the cut frame, `find_2_ctour_range` (max height this+0xdf0), rotated back; **CompPart** + **CompStock**. No part point
     inside the stock -> 0x196b = **6507** "The chain is entirely outside of the stock boundary.  Contour rough toolpath cannot be generated."
   - `CompPart 0x18027fa30`: `apply_maximum_plunge_angle(op, tool, op +0x1388, op +0x13a0, op +0x13a8, dir, part)`, `lthcc1(part, tool,
     op +0x568, op +0x56a, 'R', 0)`, **`lthcc0(op, 'R', part, .., tool radius op +0x4c0, stock X prm+8, stock Z prm+0x10, op +0x56a, ..,
     -angle)`**, then cc-in-control + op +0x56c -> `OptimizeCompInControl`, `ExtendCtourStartEnd(.., 2 tol + tool radius)`.
   - `CompStock 0x18027fcc0`: stock ctour (>= 2 recs) copied, `OptimizeCompInControl(.., 1, ..)`, rotated into the cut frame,
     `break_ctour_arcs_q`, rotated back.
3. **`InitVariables 0x18027f1f0`**: turret polygon this[0x88] = 0xc / 0xd (top / bottom); clearance this+0x90 = op +0xb78 when op +0xb69 and
   > tol, else the machine group's +0x16a0, min 2 tol (as Rough); cut-frame cos / sin copied; tool inspection (prm+0x1f0) and chip break
   (prm+0x2a0) helpers primed with op spindle op +0x328 / +0x32d, max op +0x548, feed op +0x310, max height, stock boundary id.
4. `CLNciFmt::lwr_sof_opcode(op, machine, **0x3c**, ..)` - the start-of-operation record is written **as opcode 0x3c (Rough)**; G0
   (`wr_lin_move` gcode 0) through the entry points.
5. semi finish on (prm+0x68) -> the uncompensated part copied for SemiFinish; **`RoughOneArea 0x180281120`**; no cut made (this[200] == 0)
   -> `post_warning(0x1952)` = **6482** "No cuts were made, check the stock to leave amount."; else **`SemiFinish 0x180282270`**, G0 through
   the exit points, `SendLToolHome`, `AddCtourFlagsLathe`.

**Pass rule (RoughOneArea / RoughOnePass, as read) - Contour Rough is an offset ("pattern repeat") rougher, NOT Rough's horizontal-pass
RoughArea / RoughOneSection / FindSectionCutDepths:**
- In the cut frame: H = max(part range top, `GetMaxHeight` = the stock's max height) - part range bottom. step s = prm+0x38 (constant) or
  prm+0x40 (X offset) when prm+0x30 = 0. s >= tol: n = floor(H / s), n += 1 if H - n*s > 0.1 * s; s < tol: n = 1.
- Passes k = 0 .. n (n + 1 passes): `RoughOnePass(n, k)`: copy the compensated part and apply **(n - k) times `lthcc0(op, 'R', ..,
  0, dX, dZ, ...)`** with (dX, dZ) = (prm+0x38, prm+0x38) or (prm+0x40, prm+0x48) - so pass k is the part offset by (n - k) steps, the
  outermost first. The offset ctour is cut against the stock by `FUN_180283bc0` (a `ContourRoughTrimPass` with `DefineStockCtour`: the
  pieces inside the stock; NOT DECODED) -> segments; each segment `RoughOneSegment`. Zig-zag (op +0x11c2) with this[0x1198]: the segments in
  reverse order and each reversed (`CLChainAndCtour::Reverse`), comp side flipped (this[0x1199] = !op +0x56a); this[0x1198] toggles after a
  pass that cut. No segment: the whole offset contour is one segment when the previous pass cut.
- `RoughOneSegment 0x180281830`: comp type op +0x568 in {0, 2, 3} -> `xlate_lctour` by the tool offset (ltool +0x30 / +0x38, x negated);
  else `lthcc0(op, 'R', seg, .., -tool radius ...)`; `ExtendPass` (entry / exit amounts? NOT DECODED), `BufferPass(.., 4, ..)`, tool
  inspection (`FUN_1801efc80`, op +0x13b0), `RoughChipBreak::PreprocessBufferedPass` (op +0x1460); `enter_contour(lead in prm+0x88)`, the
  buffered 'L' / 'A' moves (`wr_lin_move` / `wr_arc_move`), 'T' = `DoToolInspectionRetract(.., prm+0x88, prm+0x20, prm+0x1f0, prm+0, ..)`,
  'C' = `DoChipBreak`; `force_rapid_between_pts`; `exit_contour(lead out prm+0x128)`. Same buffer / entry-exit / chip-break / inspection
  machinery as Rough's WriteCutList (lathe.md 5.1).
- `SemiFinish 0x180282270` (prm+0x68): `CLFinishTp::OffsetContour(passes prm+0x6a, step prm+0x70, X prm+0x78 - prm+8, Z prm+0x80 -
  prm+0x10)`, enter / exit_contour with prm+0x88 / prm+0x128 (as Rough's SemiFinish, lathe.md 5.1).

### 1.7 Shared with ported code / what a port needs
Shared and ported: lthcc0 / lthcc1 'R' (viewer/lathe_toolcomp.c), build_lctour, SetAbsRoughingAngle, enter / exit_contour, BufferPass,
CLFinishTp::OffsetContour (lathe_finish.c), the stock polygons (lathe_bdry.c), SendLToolHome / rapids (lathe_rapid.c).
NOT DECODED / not ported: `FUN_180283bc0` / `ContourRoughTrimPass::DefineStockCtour` (offset ctour clipped to the stock), `FUN_180283720`
(segment fetch), `ExtendPass 0x180280980`, `FindBufferedMove` / `FindCurrentMoves`, `apply_maximum_plunge_angle`, `OuterBdryCtour`,
`CAppBdry::InitVars` / `AdjustOuterBdry`, the minimum cut / minimum air readers, `analyze_lchains` type 0, the CLSemiFinish dialog, SetBitmaps /
SetDialogText, the combo item lists.

---------------------------------------------------------------------------------------------------------------------------------------

## 2 Plunge Turn (0xe0; 0xe1 handled by the same cases)

### 2.1 The command (`lathe_plunge_turn 0x1801a3b20`)
- `IsLatheOpSupported(0, 0xe0)`, `MtJobSetupComplete(1)`, `CheckInsertInLockedGroup`; **stock required**: StockDefined(0) or (1), else
  `post_warning(0x14a4)` = **5284** "Stock must be defined in machine group properties before a plunge turn toolpath can be generated."
- Once per session (DAT_180468d21) and while the registry setting "Plunge turn tool needed" allows (`ReadRegistryAnnoySetting`): an
  `AnnoyingDialog(3835 "Warning", 25551 "This toolpath requires a special plunge turn tool.\nUsing a tool not designed for this type of
  toolpath could damage the tool and/or the part.")`; its "don't show again" -> `WriteRegistryAnnoySetting(false, ..)`.
- `newOp = 1`, `init_operation(op, 0xe0, 1, ok)`; then **op +0x15b8, +0x1600, +0x1658, +0x16a0 := 0** (bytes; names NOT DECODED - inside
  prm_plunge_finish, 2.5); `lathe_toolpaths_start`; `FUN_180107540` = CPlungeTurnTp ctor + **`CPlungeTurnTp::PlungeTurnTpParameters
  0x1801075a0`**: `this+0x4b8` (a `CGrooveShape`, ctor 0x180105510) virtual slot +0x48 (op, 0, ok) = the geometry selection (NOT DECODED here;
  the Groove's CGrooveShape slots are "by use" only, lathe_groove_cutoff.md 1.8) -> `set_clr_sel_bits`, `edit_lathe_operation(0, op, 1, ..)`
  -> DatabaseRetrieve, UpdateListAndDB, `bnci_section(op id, 0, 1, ok, 1)`; failure -> DeleteListAndDB (no 4737 here).
- Chain prompts (`GetLatheChainPrompts` case 0x44 / 0xe0, shared with Groove (Chain)): mode 2 -> 0x867 = 2151 "Select the entry point or
  chain the inner boundary", 2152 "Chain the inner boundary", 2153 "Select the outer boundary or select the retraction point or select done",
  2154 "Select the retraction point or select done", 2150 "Chaining complete, select done"; other modes -> 2151, 2151, 5223 "Select the inner
  boundary or select the retraction point or select done" x3.

### 2.2 InitOperation tail
`reset_lathe_op_prm_defaults` has **no 0xe0 / 0xe1 case** (switch cases 0x3c, 0x3d, 0x3e, 0x42, 0x43, 0x47, 0x48, 0xc9 / 0xdc, 0xca, 0xce, 0xd0,
0xd2, 0xd3, 0xd4; dump l.330978..331475): only the common op +0xb78 / +0xb70 / +0xb3c / +0xb3a. The rest comes from the defaults record.

### 2.3 The sheet (four pages)
- Tool page: edit_lathe_operation case 0xe0 / 0xe1: `toolpg_IDD` 0x144b = **5195** "Tool parameters" (72 controls; 0x193b = 6459 with
  GetProdEnableBits() & 0x100).
- CLTpSheet (dump l.341874): `CPlungeTurnShapePg` (0xe3e0 bytes; `TurnShapePropertyPageBase(0x9a3)` = template **2467** "Groove Shape" - the
  Groove's shape page class base), tab 0x1492 = **5266** "Plunge turn shape parameters"; `CPlungeTurnRoughPg` (`FUN_1800f07f0`,
  `MCPropertyPage(0x144a)` = **5194** "Plunge Turn Roughing Parameters"), tab 0x1493 = **5267** "Plunge turn rough parameters";
  `CPlungeTurnFinishPg` (`FUN_1800e3fb0`, `MCPropertyPage(0x1449)` = **5193** "Plunge Turn Finishing Parameters"), tab 0x1494 = **5268**
  "Plunge turn finish parameters". InitTabPages case 0xe0 / 0xe1: op +0xf4 1 / 2 / 3 opens the shape / rough / finish page (asserts TpProp.cpp
  0x589 / 0x58e / 0x593); the rough page's `FUN_1800f32e0` sets op +0xf4 = 2, the finish page's `FUN_1800e5fe0` op +0xf4 = 3.
- **Shape page** (`CPlungeTurnShapePg::MapToDlg 0x1801046f0`, `MapToOp 0x180104c60`; template 2467): `GetGrooveShape` = **op +0x11c0** i16
  (the groove definition mode for 0xe0 / 0xe1, lathe_groove_cutoff.md 1.2); angle 870 = op +0x11d8 (restricted to -180..180, -180 -> 180;
  page +0x88e8 = 1e30 means "take the op's"), Width 931 = op +0x11e0 (0 -> 1.0 shown), Height 866 = op +0x11e8, "Use tool width" 1374 =
  op +0x12e0 (forced 0 and greyed unless mode 0 = one point). So the 0xe0 shape block is Groove 0x3e's (angle op +0x11f0, W +0x11f8, H
  +0x1200) moved by -0x18; the corner / taper fields at that shift are NOT checked (MapToDlg past l.177000 / MapToOp not read).
- **Rough page** (DDX `FUN_1800f0c90`, MapToDlg `FUN_1800f1b10`, MapToOp `FUN_1800f2150`; template 5194):

| control | label | op field | rule (as read) |
|---|---|---|---|
| 5254 check | Rough | op +0x12f8 u8 | rough on |
| 5253 check | Finish each groove before roughing next | op +0x12f9 u8 | |
| 5252 combo | Cut direction | op +0x1330 u8, op +0x12fb u8 | index 0 -> (1, 0), 1 -> (1, 1), 2 -> (0, 0), 3 -> (0, 1) (assert PlungeTurnRoughPg.cpp 0x2b1) |
| 112 edit / 5230 % | Depth of cut | op +0x1300 / op +0x1308 (%) | with a width base page +0xe6f8 > 1e-5: +0x1300 = % * 0.01 * base (base's writer NOT TRACED) |
| 200 edit / 5231 % | Minimum cut depth | op +0x1310 / op +0x1318 (%) | same; then if min > depth (abs or %) depth := min |
| 1055 / 5232 | Stock to leave in X / Z | op +0x1320 / +0x1328 | |
| 5236 + radios 5240 / 5241 | Plunge feed rate in/rev / in/min | op +0x14c8, op +0x14d0 'R' / 'M' | written only when it differs by > 1e-4 |
| 5237 + 5242 / 5243 | Turn feed rate | op +0x14e0, op +0x14e8 'R' / 'M' | |
| 5238 + 5244 / 5245 | Plunge spindle speed CSS / RPM | op +0x14d4 i32, op +0x14d8 (CSS = radio 0) | RPM mode: min(value, op +0x548) |
| 5239 + 5246 / 5247 | Turn spindle speed | op +0x14ec, op +0x14f0 | |
| 5233 / 5234 radios, 5235, 5256 / 5257 | Retraction Moves: Rapid / Feed rate, rate, in/rev / in/min | op +0x17a8 (0 rapid, 1 feed; `FUN_1800f2770` / `FUN_1800f2820`), +0x17b0, +0x17b8 | shared with the finish page |
| 963 / 971 / 973 radios, 979 | Spindle transition dwell None / Seconds / Revolutions | op +0x1342 i16, value -> op +0x1348 (s) or +0x1350 (rev) | |
| 5285 | Stock clearance | op +0x14f8 | |
| 5287 | Approach clearance | op +0x1500 | |
| 5290 check, 5289 % | Wide step cleanup: Cleanup steps, Maximum width | op +0x1358, op +0x1360 | |
| 5294 combo | Prevent hanging ring | op +0x1378 u8 | |
| 5251 check + 5248 | Filter... | op +0x2d2 | |
| 5250 check + 5249 | Tool Inspection... | op +0x1700 | |
`PlungeTurnRoughPgPrm::UpdateCutParams 0x1801b6de0` (unless `ToolPrmBase::m_rapRetrSel`): the angle behind prm pointer +0xc0 not 0 / 90 /
180 / 270 (within tol) -> the page int at +0xab88 (= the 5233 / 5234 Rapid / Feed radio int, `InitPtrs 0x1801b4400`) := 1 when it was 0, and
op +0x17a8 := 0 (as read; the two disagree - which wins at OK is NOT DECODED); grooving tool types 2 / 0x34 -> stock clearance :=
`GRVINSERTCLASS::StockClr`.

- **Finish page** (DDX `FUN_1800e43e0`, MapToOp `FUN_1800e5440`; template 5193):

| control | label | op field |
|---|---|---|
| 5258 check | Finish | op +0x1518 u8 |
| 5259 check, 5260 | Tool back offset number | op +0x1519 u8, op +0x151c i32 |
| 1055 / 5232 | Stock to leave in X / Z | op +0x1520 / +0x1528 |
| 5261 | Tool deflection backoff | op +0x1530 |
| 5282 | Approach clearance | op +0x1538 |
| 5285 | Stock clearance | op +0x16e0 |
| 5236 / 5240-5241, 5237 / 5242-5243 | Plunge / Turn feed rate | op +0x16b0 / +0x16b8 'R'/'M', op +0x16c8 / +0x16d0 |
| 5238 / 5244-5245, 5239 / 5246-5247 | Plunge / Turn spindle speed | op +0x16bc / +0x16c0 CSS, op +0x16d4 / +0x16d8 (RPM mode clamped to op +0x548) |
| 5252 combo | Cut direction | op +0x1540 u8 (index) |
| 5294 combo | Prevent hanging ring | op +0x16d9 u8 (engine: prm_plunge_finish +0x1c1, values 0..3, 2.6) |
| 963 / 971 / 973, 979 | Plunge dwell | op +0x1541, op +0x1548 (s) / +0x1550 (rev) |
| 5233 / 5234, 5235, 5256 / 5257 | Retraction Moves | op +0x17a8 / +0x17b0 / +0x17b8 (`FUN_1800e5880` / `FUN_1800e5910`) |
| 1413 check + 1414 | Filter... | op +0x2d2 |
| 908 combo | Roll cutter around corners | op +0x56b |
| 852 combo | Compensation type | (page int +0x8038; not written by MapToOp - NOT DECODED where it reaches op +0x568) |
| 816 check + 820 | Lead In... | NOT DECODED (not in MapToOp) |

### 2.4 Structures (`CPlungeTurnTp::PlungeTurnTpRegen 0x1801077a0` locals, ent offsets - 0x68)
| op+ | struct | |
|---|---|---|
| 0x11c0 | `prm_groove_shape` | +0 i16 definition mode (`GetAllGroovesGeometry 0x180105c90`: 0 one point -> `..OnePoint 0x180106ce0`, 1 / 2 -> `..TwoPoint 0x1801070e0`, 3 -> `..Boundary 0x180105d80`, 4 -> `..MultiChain 0x1801064c0`; other: assert PlungeTurnTp.cpp 0x491) |
| 0x12f8 | `prm_plunge_rough` | +0 rough on, +1 finish each groove before roughing (rough page above) |
| 0x1518 | `prm_plunge_finish` | +0 finish on (finish page above) |
| 0x1700 | `prm_ltool_inspect` | +0 tool inspection on |
| 0x540 / 0x568 / 0x888 | turret / comp type / - | Regen sets op +0x568 = 0 and op +0x888 = 0 in its copy before the geometry |
`GrooveType` (0x50 bytes, array CPlungeTurnTp+0x520, count +0x528; from `GeneratePlungeTurnRoughTp`): +0 entry points (p_2d, 1-based) /
+8 count, +0x10 part ctour / +0x18 count, +0x30 stock ctour / +0x38 count, +0x40 exit points / +0x48 count; finish reads +0x20 (ctour) and
+0x4c (u8). Classes: CPlungeTurnTp +0x88 = CPlungeTurnRoughTp, +0x308 = CPlungeTurnFinishTp, +0x4b8 = CGrooveShape.

### 2.5 Defaults (measured; LATHE_INCH op 163 / LATHE_MM op 164)
Shape: mode op +0x11c0 = 0 (one point), angle op +0x11d8 = 90, W op +0x11e0 = 0.25 / 5.0, H op +0x11e8 = 0.5 / 10.0, use tool width op
+0x12e0 = 0. Rough: on 1, finish-each 0, cut direction op +0x1330 / +0x12fb = 1 / 1 (combo index 1), depth 0.625 / 381.0 (%: 50), min 0.125 /
76.2 (%: 10), stock X / Z 0.02 / 0.01 (0.5 / 0.25), dwell mode 0 (1.0 s / 2.0 rev stored), cleanup 0 (max 80 %), hanging ring 0, plunge
feed 0.005 'R' (0.1), turn feed 0.008 'R' (0.1), spindles 600 CSS, stock clearance 0.03 (0.75), approach clearance 0.015 (0.5). Finish: on 1,
back offset 0 / no. 0, stock 0 / 0, deflection backoff 0.008 (0.2), approach 0.015 (0.08), cut direction 1, dwell 0 (0.1 s / 2 rev),
feeds 0.005 'R' (0.1), spindles 600 CSS, hanging ring 0, stock clearance 0.03 (0.75). Retraction feed 1, 0.01 'R' (0.2). Tool
inspection 0, filter 0, op +0xb68 = 3, op +0x568 = 0, op +0x56b = 2, op feed op +0x310 = 0.0001 / 0.001, op spindle op +0x328 = 0, tool
slot op +0x544 = 0. (In the MM record depth 381.0 / min 76.2 are 15.0 / 3.0 in x 25.4 - measured, the rule that made them NOT DECODED;
with a tool width the % fields replace them, 2.3.)

### 2.6 The engine (`regen_lathe_plunge_turn 0x1801a5ec0` -> `CPlungeTurnTp::PlungeTurnTpRegen 0x1801077a0`)
- regen: `lathe_product_level_ok(0)`, GetProdEnableBits() & 0x120 else 0xefd, `update_graphics`.
- PlungeTurnTpRegen: `FixLatheToolOrigin`, `SetMtHomePos`, `GetOpLatheMachine`, DatabaseRetrieve (assert 0x4b6); stock polygon
  `OpActiveSpindle` 0 -> 0x1b, else 0x1d, +1 when not the top turret (op +0x540); not defined -> 5284 and fail. Rough (op +0x12f8) or finish
  (op +0x1518) on, else nothing (fails at 0x4d5 assert path). `GetAllGroovesGeometry` -> the GrooveType list. Per groove i:
  - rough on: `CPlungeTurnRoughTp::GeneratePlungeTurnRoughTp 0x1800fa0c0(machine, op, tool, rough prm, inspect, shape, groove i, multi =
    (op +0x12f9 == 0 and count > 1), first, last = (finish off and i is the last))`;
  - finish now (finish on and (op +0x12f9 or count == 1)): `CPlungeTurnFinishTp::GeneratePlungeTurnFinishTp 0x1800ec030(.., groove i,
    first, 0, last)`.
  - then, finish on and op +0x12f9 == 0 and count > 1: a second loop finishing every groove (`.., first, 1, last`).
  `FreeGeometryMemory`.
- **Rough** (`GeneratePlungeTurnRoughTp`): op copy; `InitVariables 0x1800fc990`; `CompBoundaries 0x1800f5ac0` (part / stock ctours);
  the start-of-op record (`lwr_sof`) is written with the op's feed op +0x310 := plunge feed op +0x14c8 (negated unless op +0x14d0 == 'M'),
  spindle op +0x328 := op +0x14d4 (sign of the op's spindle direction kept; op +0x328 == 0 asserts 0x1df5), CSS op +0x32d := op +0x14d8;
  G0 through the entry points (first groove); **`GenerateToolpath 0x1800fa540`**: `FindCtourSections`, top / stock heights,
  per section (+0x1a8 array, 0x40 stride) `FindSectionCutDepths` -> `GenerateOnePass(pass, n, depth, ..)` (Esc aborts), `add_end_cut_position
  (op +0x1481, op +0x1428)`; no cut (this[0x128] == 0) -> 6482; `RetractFromGroove`; last groove: G0 through the exit points +
  `SendLToolHome`; `AddCtourFlagsLathe`. Failure -> 4737. The strategy functions `StrategyFlatTurn / FlatPlunge1 / FlatHangingRing /
  PocketTurn / PocketPlunge1 / WallBeforeTurn / WallBeforePlunge1 / WallBeforeHangingRing / WallAfterTurn / WallAfterPlunge1` (0x180100780 ..
  0x180101ff0), `CleanupWideStep 0x1800f5390`, `DoCleanupPass`: NOT DECODED. CPlungeTurnRoughTp has its own copies of Rough's section /
  depth helpers (`FindCtourSections 0x1800f7d80`, `FindSectionCutDepths 0x1800f9540`, `GetSectionCriticalDepths 0x1800fb210`,
  `SetStepsBetweenDepths 0x1800ffb70`, `SetImpliedBoundary 0x1800fee40`, `TrimCtourStart/EndDownToHeight`) - whether they equal CLRoughTp's
  (lathe.md 5.3 / 5.4) is NOT checked.
- **Finish** (`GeneratePlungeTurnFinishTp 0x1800ec030`): `InitVariables 0x1800ecb80`, `CompBoundaries 0x1800e7940` (lreverse_ctour by a
  rule NOT DECODED), `ProcessSections 0x1800ee210` = `FindSections 0x1800eb7c0` + `AddSinglePointFlatsSections`; `lwr_sof`; **`GenerateToolpath
  0x1800ec540`**: per section of type 2 / 3 / 4, `AnalyzeSection 0x1800e6c90` -> a case 0..14 -> 0 / 3 StrategyPocket, 1 / 2
  StrategyPocketPlunge1, 4 / 6 StrategyFlat or (clearance this+0x90 > tol and hanging-ring prm+0x1c1 = 1, or 2 with this+0x164 == 0, or 3
  with this+0x164 == 1) StrategyFlatHangingRing, 5 StrategyFlat1WithHangingRing (prm+0x1c1 == 0) else StrategyFlatPlunge1, 7 / 9 / 10
  StrategyWallBefore, 8 StrategyWallBeforePlunge0, 11 / 13 / 14 StrategyWallAfter, 12 StrategyWallAfterPlunge0 (assert
  PlungeTurnFinishTp.cpp 0x10af). The strategies, `AnalyzeSection`'s case rule, the retracts (`DoRetract*`), the tool deflection backoff
  (`BackoffFromFloor`): NOT DECODED.
- `CPlungeTurnCommon` (0x1800e12f0 ..): approach / clear-point helpers (`FindApproachPoints`, `FindClearPointBeforeFlat`,
  `GetTopOfStockAtPoint`, `IntersectH/VLineCtour`): NOT DECODED.

### 2.7 NOT DECODED (Plunge Turn)
The geometry selection (CGrooveShape slot +0x48) and `GetAllGroovesGeometry*`; every strategy; the depth / % rule's width base; the
op +0x15b8 / +0x1600 / +0x1658 / +0x16a0 bytes the command clears; the finish page's comp type and Lead In; the shape page's corners;
what op +0xb68 = 3 means; 0xe1 vs 0xe0 (same cases everywhere read; opcodes.tsv gives both the name 11115).

---------------------------------------------------------------------------------------------------------------------------------------

## 3 Next steps
1. Oracle data first (L-1 / L-2): a Mastercam 2017 part with a stored Contour Rough and a Plunge Turn op with NCI (Windows). Until then no port.
2. Contour Rough is the closer one to port: its engine is an offset loop over already-ported pieces (lthcc0 'R', build_lctour, enter / exit,
   OffsetContour, the stock polygons). Missing decode: `FUN_180283bc0` (ContourRoughTrimPass, the offset contour clipped to the stock),
   `ExtendPass`, `OuterBdryCtour`, `apply_maximum_plunge_angle`, `analyze_lchains` type 0.
3. Plunge Turn needs the CGrooveShape geometry (shared with Groove 0x3e, also not decoded) and ~10 rough / ~10 finish strategies (several
   thousand lines): a long decode.
4. A new-op command for either is lathe-mgroup-adjacent UI (cui_ops.c menu, mainwindow.cpp gallery): next step after a port, not here.
