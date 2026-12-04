# Lathe Dynamic Rough (opcode 71 = 0x47): command, record, dialog, engine (decode 2026-12-02, branch lathe-decode2)

Status: **DECODE only, nothing ported.** No stored Dynamic Rough with NCI exists in any sample on hand (scan 2026-12-02 of
`~/mastercam-re/files`, `<mastercam-samples>` incl. the emastercam 2017 / 2018 / X9 Lathe and Mill-Turn files,
the shared Mcam2017 samples, `tools/tests/screenshots/PARTS`: opcode 71 occurs only in `lathe/Ops/LATHE_INCH|LATHE_MM.mcam-defaults` and
`Lathe_Inch|Lathe_MM.mcam-operations`, all without NCI), so decision L-1 / L-2 (port only once matched to stored NCI) blocks a port.
Sources: `~/mastercam-re/work/lathe/dump/mclathe_all.c` (= main checkout `decomp/mclathe_all.c`; functions cited `Name 0xaddr`, Ghidra line
numbers `l.N` of that dump), objdump of `~/mastercam-re/files/mclathe.dll` where Ghidra hid data, the message map of the page read from the
DLL bytes (0x1803317e0, 32-byte AFX_MSGMAP_ENTRY), template 6497 (`exports/mclatheres_dialogs.tsv`), strings `tools/pe_strings.py
mclatheres.dll`, `decomp/mcce_all.c` (ClearCeParm), the defaults records (measured, 3). Labels: **[D]** read in code, **[U]** by use / by
name, **[N]** NOT DECODED. Offsets: `op+X` = operation offset (record offset = X + 0x68); `prm+X` = `op+0x11c0+X` (`prm_ldynamic`, record
0x1228 + X). Lathe 2D: p_2d x = lathe Z, y = lathe X (radius), lathe.md 5.3.

This extends / corrects `formats/dynamic.md` "Lathe Dynamic Rough -> CDynPockParm" (see 6.3 for the three corrections).

## 1 The command

- Menu: Toolpaths manager MENU 780 > Lathe toolpaths item **4419** -> FT `lathe_dynamic_rough` (`decomp/opman_create_map.tsv`), cmd label
  "Create Lathe Dynamic Rough Toolpath..." (`viewer/ui/cmd_labels.tsv`).
- `lathe_dynamic_rough 0x1801a2cc0` (l.293523) [D]: `IsLatheOpSupported(0, 0x47)` - **first argument 0**, as the C-axis ops 0x33..0x39,
  Contour Rough 0x48 and Plunge Turn 0xe0, while Face / Rough / Finish / Drill / Cutoff / Thread pass 1 (l.293346 .. l.294732);
  IsLatheOpSupported is an import, the meaning of the argument **[N]**. Then `MtJobSetupComplete(1)`, `CheckInsertInLockedGroup` (as the
  other new lathe ops, lathe.md 12.1), then **a stock check no other new lathe op has**: `LATHEPROJECTCLASS::StockDefined(0)` (left) or
  `StockDefined(1)` (right) must hold, else `post_warning(0x1958)` = mclatheres **6488 "Stock must be defined in machine group properties
  before a lathe dynamic rough toolpath can be generated."** and nothing is made. Then `newOp = 1`, `init_operation(op, 0x47, 1, ok)`,
  `ActivePlaneSaveRestoreAll`, `lathe_toolpaths_start(op id)`, `CDynamicRoughTp::NewOperation`, `succf_return` / `error_return`.
- `CDynamicRoughTp::NewOperation 0x18027b060` (l.452340) [D]: `sld_init_solid_lathe_chains_selection(op+0x6d2, op+0x720)`;
  `CLChainAndCtour::get_valid_chain(chains, opcode, **type 0**, ok)`; `sld_clear_...`; ok -> op+0x8c = 0, `save_chain_op`, `free_chains`,
  `edit_lathe_operation(0, op, localOp 1, ..)`; OK -> `DatabaseRetrieve`, copy, `UpdateListAndDB`, `bnci_section(op id, 1, 1, ok, 1)`.
  Any failure -> `post_warning(0x1281)` = 4737 "Error making toolpath.", `DeleteListAndDB` (with `mark_lops_for_regen` cleared around it),
  `close_solid_chains_temp_file`. Same shape as `CLRoughTp::lrough` (lathe.md 13.1).
- Chaining type 0 [D]: `CLChainAndCtour::get_lathe_op_chain_type 0x180018110` case 0x47 (with 0xca / 0xce) returns 0;
  `analyze_lathe_chains 0x180015e60` case 0x47 -> flag 0; `analyze_lchains 0x180016030` with type 0: up to 100 point chains before the
  contour (entry points), **exactly one contour** (a second chain -> 0x86e = 2158 "No more than one chain allowed.  Try again"), up to
  100 point chains after it (retraction points); > 100 points -> 2161; a chain off the construction plane -> 2156; no chain -> 2175.
  Prompts `GetLatheChainPrompts 0x180011f90` case 0x47 (with 0xca / 0xce): 0x86b = **2155 "Select the entry point or chain the contour"**,
  0x865 = 2149 "Chain the contour", the third empty (`Ordinal_4130`), 0x86a = **2154 "Select the retraction point or select done"**.
  No stock chain: the stock is the machine group's (4.2).
- Regenerate: `regen_lathe_dynamic_rough 0x1801a5670` [D]: `lathe_product_level_ok(0)`; `GetProdEnableBits() & 0x120` else 0xefd = 3837
  "Current machine does not support lathe."; `update_graphics`; `CDynamicRoughTp::GenerateToolpath(op id)`. Its caller (the op-regenerate
  dispatch) is outside mclathe **[N, not traced]**.

## 2 InitOperation and the defaults

- `reset_lathe_op_prm_defaults 0x1801d3170` case 0x47 (disassembly 0x1801d3736 .. 0x1801d37a1, then the common 0x40 tail at 0x1801d3811)
  [D]: after the shared head (op+0xb78 / +0xb70 = group +0x16a0 / +0x1698, op+0xb3c = op+0xb3a = 1), **op+0x2d2 := 1** (Filter on), then
  **op+0x1208 .. +0x1347 (0x140 bytes; = prm+0x48 ..) := the block at 0x1804b3cd0**.
- That block is filled by `init_lathe_op_prm_defaults 0x1801d2630` at 0x1801d2f9a .. 0x1801d3068 [D, objdump]: memset 0x140; +0x00
  -0.1 in (xmm8 = 0x18031b720) / xmm14 mm; +0x08 0 (xmm15); +0x38 = 1; +0x58 'S'; +0x60 0.02 in (xmm6) / 0.5 mm (xmm7); +0xd8 = 1; +0xa0 and
  +0xa8 0.0707106781 in (xmm12) / 1.41421356237 mm (xmm10); +0xf8 'S'; +0x100 0.02 / 0.5. **The same values as the Rough block**
  (lathe.md 13.2; the xmm constants as cited there and in viewer/lathe_newop.c rough_ee_defaults). So lead-in vector (prm+0x48, +0x50) =
  (-0.1, 0) in / (-2.0, 0) mm, lead-out vector (prm+0xe8, +0xf0) = (0.0707, 0.0707) in / (1.414, 1.414) mm.
- `save_lathe_op_prm_defaults 0x1801d3930` case 0x47 (l.331696) copies op+0x1208.. back into 0x1804b3cd0 (the next new op inherits the last
  values); its caller **[N]**.
- `set_lathe_op_prm_defaults 0x1801d4060` case 0x47 (l.332976): hard-coded values (op+0x11c0 = 1, op+0x11c2 = 1, op+0x11c8 0.1 / 2.0,
  op+0x11d0 50, op+0x11d8 0.1 / 2.0, op+0x11e0 50, stock 0.01 / 0.2, op+0x11f8 0.001 / 0.02, op+0x1360 = 0, semi finish off / 1 pass,
  op+0x888 = 1, lead in (-0.0707, -0.0707) in / (-1.414, -1.414) mm, op+0x1358 = 1, op+0x1348 = 1, filter op+0x2d0 = 0x1010064 /
  op+0x2b8 0.001 / op+0x2c0 0.01 / op+0x2c8 1000 ...; inch / mm by the `IsMetric() == 0` branch order; op+0x1410 inch and op+0x13f0 are
  register-reused in the decompile **[N]**). Exported; its caller is outside mclathe **[N]** - it is overwritten whenever the defaults file
  has an opcode-71 op (both lathe defaults files do), so it matters only without one.
- The source record (InitOperation, lathe.md 12.2): config 17028 = n -> the defaults file's opcode-71 op (LATHE_INCH op 245 / LATHE_MM op
  246); = y -> the newest opcode-71 op of the active machine (copy branch).

## 3 prm_ldynamic and the other op fields (with defaults)

Measured (`python3` + `tools/mcam_walk.py`, script in the session scratchpad; same values in the `.mcam-operations` libraries' ops 245 /
246). "Readers" cite the function that uses the field. Names come from the page labels (template 6497, 5) where a control maps to the field.

| op+ | prm+ | type | meaning (source) | INCH 245 | MM 246 |
|---|---|---|---|---|---|
| 0x11c0 | 0x00 | i16 | rough direction 0..3 (page combo 5387 "Rough Direction"; `SetAbsRoughingAngle` as Rough lathe.md 5.3: 0 OD, 1 ID, 2 face, 3 back face; `InitVariables` angle 0 / -pi / -pi/2 / +pi/2, other values fail) | 0 | 0 |
| 0x11c2 | 0x02 | u8 | cutting method: 0 One-way (radio 231), 1 Zig-zag (232) -> CDynPockParm flag 4 CE_BIDIR_MILL | 1 | 1 |
| 0x11c8 | 0x08 | f64 | stepover distance (edit 6491) -> `CalcLnEngAng(R, s)` | 0.09375 | 2.499995 |
| 0x11d0 | 0x10 | f64 | stepover % of the tool radius op+0x4c0 (edit 6492, 2 .. 180) | 50 | 50 |
| 0x11d8 | 0x18 | f64 | toolpath radius (min toolpath radius, edit 1712) -> Parm+0x40 | 0.09375 | 2.499995 |
| 0x11e0 | 0x20 | f64 | toolpath radius % of op+0x4c0 (edit 6493) | 50 | 50 |
| 0x11e8 / 0x11f0 | 0x28 / 0x30 | f64 | stock to leave X / Z (edits 818 / 819; CompPart `lthcc0`, SemiFinish) | 0.01 / 0.01 | 0.2 / 0.2 |
| 0x11f8 | 0x38 | f64 | linearization tolerance (edit 1048, >= tol; `OuterBdryCtour`, `build_lctour`, `AdjustOuterBdry`) | 0.001 | 0.02 |
| 0x1208 .. | 0x48 .. | prm_lathe_ee | lead in (vector +0 / +8); +0x38 = 1, +0x58 'S', +0x60 (ee layout as Rough, lathe.md 5.2) | (-0.1, 0) | (-0.1, 0) (!) |
| 0x12a8 .. | 0xe8 .. | (ee+0xa0) | lead out vector (+0xa0 / +0xa8) | (0.0707, 0.0707) | (0.0707, 0.0707) (!) |
| 0x1348 | 0x188 | prm_lathe_plunge | Plunge Parameters (button 1046 -> `FUN_1800e08c0(op+0x1358, op+0x1350, op+0x1428, op+0x1348, op+0x1359, op+0x1430)`; argument order as Finish's call, lathe.md 12.6): +0 start 0x1348, +8 angle 0x1350, +0x10 mode 0x1358, +0x11 check 0x1359; front angle / check op+0x1428 / op+0x1430 (= prm+0x268 / +0x270, passed to `apply_maximum_plunge_angle` as frontAngle / frontOff) | start 1, angle 0, mode 1, check 0; 0 / 0 | same |
| 0x1360 | 0x1a0 | prm_ltool_inspect | tool inspection on (check 5196; dialog 5197 `LatheToolInspectionDlg`); interval op+0x13e8 = prm+0x228 (`InitVariables`) | 0, 0.1 | 0, 2.0 |
| 0x1408 | 0x248 | u8 | semi finish on (check 1403) | 0 | 0 |
| 0x140a / 0x1410 / 0x1418 / 0x1420 | 0x24a / 0x250 / 0x258 / 0x260 | i16 / f64 | semi finish passes / step / stock X / stock Z (button 1402 -> `FUN_180123440`; `SemiFinish`) | 1 / 0.1 / 0.01 / 0.01 | 1 / 2.0 / 0.2 / 0.2 |
| 0x2d2 | | u8 | Filter on (check 1413, dialog 1414 `FUN_1801d1b30`); tolerance op+0x2b8 (`FitLine`) | 1, 0.001 | 1, 0.025 |
| 0x568 / 0x56a / 0x56b / 0x56c | | | comp type (852) / comp direction (846: 788 Left, 791 Right) / roll around corners (908: 813 None, 814 Sharp, 815 All) / optimize in control (5330) | 0 / 1 / 1 / 1 | 0 / 1 / 1 / 1 |
| 0x888 | | u8 | lead in/out on (check 816; button 820 -> `GetEEPrm(op+0x1208, ..)`) | 1 | 1 |
| 0x4c0 | | f64 | tool radius (ltool_rec +8) | 0.1875 | 4.99999 |
| 0x310 / 0x328 | | | feed (every move, `BufferMove`) / spindle | -0.002 / 200 | -20 / 15 |
| 0x541 | | u8 | selects the stock polygons: 0 -> 0x1b.. (left), else 0x1d.. (right) (`GenerateToolpath`, `GetEntireStockContour`) | 0 | 0 |

(!) The MM defaults record carries the INCH lead vectors; for a new op `reset_lathe_op_prm_defaults` replaces them by the 2.0 / 1.414 mm block (2).
prm_ldynamic is 0x248 bytes in the stack copy of GenerateToolpath (`local_b4c0[584]`) but the semi-finish / plunge fields at prm+0x248..0x270
are read through the same pointer: the struct boundary **[N]** (irrelevant for a port: the record offsets are what matter).
No `bnci_wr_l*_prm` writer exists for opcode 0x47 (the list l.135922 .. l.136528): no [ldynamic] parameter records in the NCI; the lead
in / out NCI params come from `FUN_1800c4430` / `FUN_1800c5560` case 0x47 (op+0x1208 / op+0x12a8).

## 4 The engine: `CDynamicRoughTp::GenerateToolpath 0x1802797a0` (l.451436)

### 4.1 Call path [D]
| step | what |
|---|---|
| setup | `FixLatheToolOrigin`, `SetMtHomePos`, `DatabaseRetrieve` (asserts DynamicRoughTp.cpp 0x61f / 0x626); op = ent+0x68, prm = op+0x11c0, tool = op+0x4b8 |
| stock | `PolygonDefined(op+0x541 ? 0x1d + (TopTurret == 0) : 0x1b + (TopTurret == 0))` else 6488 (1) |
| init | `InitVariables 0x18027ae00`: machine (`OMgetOpMachine`, assert 0x70); the cut-direction angle and the tool inspection helper (this+0x90: spindle op+0x328 / +0x32d, max op+0x548, feed op+0x310) are set **only when prm+0x1a0 (tool inspection) is on**; this[0x1a9] = side from `YStatus(0 or 2)` and TopTurret, this[0x1a8] = 0xc + (TopTurret == 0) |
| geometry | `CDynamicRoughGeometry::GetAllGeometry` = `FUN_180278220` (4.2); area count geom+0x18 < 1 -> `post_warning(0x1959)` = **6489 "No areas of remaining stock found."** |
| start | `lwr_sof_opcode(op, machine, **0x3c**, 1)`: the 1013 record carries opcode 0x3c (Rough) (lathe_nci_records.md 3.2); G0 (`wr_lin_move` gcode 0) through the entry points geom+0x80 (count geom+0x6c0) |
| per area i | Esc aborts; `GetAreaCtours` (4.3) -> `GetCutDirection` -> `InitDynPockParameters` (4.4) -> `InitDynPockGeometry` (4.3) -> `RoughArea` = `MCCECalcDynPock(parm, S1, S2, 0, 0, tmpfile, 0)` == 0 -> `ReadToolpathData` (4.5) -> per pass: `FilterToolpath`, `AddToolInspection`, `OutputToolpath` (4.6) -> `SemiFinish` (4.7) |
| end | G0 through the exit points geom+0x6c8 (count geom+0xd08); `SendLToolHome(op, machine, 0)`; `AddCtourFlagsLathe(start pos, end pos)` |

### 4.2 Geometry: `FUN_180278220` (= CDynamicRoughGeometry::GetAllGeometry by its assert text "DynamicRoughGeometry.cpp", l.450344) [D]
The object is a `CRoughTpGeometry` with the vtable `CDynamicRoughGeometry` (`FUN_180277e80`). Ghidra shows two arguments; the third
(`param_3` = prm_ldynamic, read as `*param_3`, `param_3+0x24` -> prm+0x48, `+0x1c` -> prm+0x38, `+0xc4` -> prm+0x188, `+0x134` -> prm+0x268,
`[0x138]` -> prm+0x270, `+0x14 / +0x18` -> prm+0x28 / +0x30) is the r8 left by the preceding `InitVariables(this, op, prm)` call **[U: the
register hand-over not checked in the disassembly]**.
1. `CRoughTpGeometry::InitVariables`; `chain_regen_op`, `chains_from_db_op` (none -> assert 0xaf).
2. **`OuterBdryCtour(op id, op, prm+0x48, prm+0x38, ..)` always** (Rough needs op+0xb68; here no gate); `build_lctour(op, prm+0x48, chains,
   1, part, stock, .., 1, prm+0x38, entry pts geom+0x80, exit pts geom+0x6c8, counts +0x6c0 / +0xd08)`; build fails -> assert 0xc6; no part
   recs -> 0xcc. If the chained stock has < 1 rec the OuterBdryCtour contour is copied in as the stock.
3. `SetAbsRoughingAngle(geom, op view block op+0x6d0..0x77f, 0, prm+0)`; cos / sin(-a) at geom+0xd18 / +0xd20, cos / sin(a) at +0xd28 / +0xd30.
4. `CRoughTpGeometry::DefineStockCtour`.
5. CompPart = `FUN_180277f20`: copy part -> `CLToolComp::apply_maximum_plunge_angle(op, tool, prm+0x188, prm+0x268, prm+0x270, prm+0, ..)`
   -> `lthcc1(.., op+0x568, op+0x56a, 'R', 0)` -> `lthcc0(op, 'R', .., 0.0, stock X prm+0x28, stock Z prm+0x30, op+0x56a, 0, 1, 0,
   -geom+0xd10, v_z, ok)` -> `OptimizeCompInControl` when cc in control and op+0x56c.
6. CompStock = `FUN_180278110`: (stock count > 1) copy, `OptimizeCompInControl` (same rule), arcs broken at quadrants in the cut frame.
7. **`CRoughTpGeometry::FindRemainingStock(op, tool, 1)`**: always the overlap-area mode (decoded: lathe_rough_rest.md 12.2 - 12.11; in
   Rough this mode needs op+0xb68 and prm+0x2e8). The area list (geom+0x10, count geom+0x18; 0x28-byte OneArea) gives per area the part
   range +0 / +4 and stock range +8 / +0xc.
The 0x47 branches of the CAppBdry (OuterBdryCtour) helpers are **not** Rough's: `GetEntryAngleFromOp 0x180035250`, `GetExitAngleFromOp
0x1800354f0`, `GetPerpCutAngleFromOp`, `GetTanCutAngleFromOp` take the Finish (0x3d) branch for 0x47; `GetOpDir 0x180035770` takes the Groove
(0x3e / 0x44) branch; `InitVars 0x1800366c0` the Rough one (l.38508 / l.38568). lathe_rough_rest.md 13 decoded the 0x3c branches only:
the 0x47 OuterBdryCtour **[N]**.

### 4.3 The engine's boundaries [D]
- `GetAreaCtours 0x180279fb0`: part recs area+0 .. area+4 (geom+0x40) -> P (rec 1 type 'L'), arcs broken at quadrants; stock recs area+8 ..
  area+0xc (geom+0x60) -> S (rec 1 'L'); with semi finish (prm+0x248) a copy of P for SemiFinish.
- `GetCutDirection 0x18027a320`: P rotated by -a; flag = (first point x <= last point x) -> CDynPockParm flag 1 (CE_CLIMB_MILL); rotated back.
- `InitDynPockGeometry 0x18027a6f0`:
  1. `CloseTwoCtours 0x180278ec0`: if the ends of P and S do not meet (both start-start / end-end and start-end / end-start pairs >= tol),
     the shortest of the four gaps is closed by appending the other contour's end record (and `insert_ctour_rec` on S) - structure [D],
     each branch's record copy not tabulated.
  2. A = P followed by S (`insert_ctour`, S reversed first when P's start is within tol of S's start); A must close (assert 0x447).
  3. `GetEntireStockContour 0x18027a3c0`: E = the whole stock polygon - op+0x541 == 0: 0x1b + (YStatus(0x1b) side vs TopTurret), else 0x1d..;
     if polygon 0x1f + .. (op+0x541 == 0) / 0x21 + .. (else) is defined it is offset by 2 tol (`BOUNDARYCLASS::OffsetCtour` -> 0x19) and
     `UnionB1B2(stock, 0x19)` -> 0x1a is used instead (which component 0x1f / 0x21 are - by the index pattern of lathe.md 7.2 the chucks -
     **[U]**); `BdryEntsToCtourRecs`, closed (assert 0x3c9), shifted by `world_to_view(op+0x720, view op+0x6d2)`.
  4. `GetClearanceContour 0x18027a200`: R = the 5-record rectangle round E's range grown by **100 in / 2500 mm** on every side.
  5. Polygons: 0x16 := E (`SetDirCW`), 0xc saved in 0x18, 0xc := A (`ForceDirCCW`), **E' = `DiffB1B2Tol(0x16, 0xc, 2 tol)`** (E minus A;
     fail -> assert 0x46a), 0xc restored.
  6. A, E', R shifted by **-(op+0x4e8, op+0x4f0)** = -(ltool_rec +0x30, +0x38), the tool centre vector (lathe_toolcomp.md 2.4).
  7. `ctour_to_pock_bound` + `build_pock_bound_info`: R -> b0; E' reversed -> b1 (island flag pock_bound[2] = 1); E' mirrored
     (`mirror_ctour(0, ..)`) -> b2 (island); A reversed -> **S2**. **S1** = b1, linked b1 -> b2 -> b0 (next +0x60, prev +0x58).
  So the motion set is the big rectangle with the rest of the stock (E minus the area) and its mirror image across the axis as islands,
  the material set is the area A.

### 4.4 `InitDynPockParameters 0x18027acb0` -> mcce::CDynPockParm [D]
`ClearCeParm` (mcce 0x180005a51, decomp/mcce_all.c l.10301: zeroes the block but +0x38 = pi/2, +0x58 = -1, +0x110 = 1e-4), then:
| Parm | value | mcce name (formats/mcce_engines.md B.1) |
|---|---|---|
| +0x08 | 0x2142 \| 4 (prm+2) \| 1 (GetCutDirection) \| 8 (IsMetric) | 0x2 CE_BEG_END_DN, 0x40 **CE_START_FACING**, 0x100 CE_ENTRY_HELIX_ONLY, 0x2000 CE_RAMP_ANG; 4 CE_BIDIR_MILL; 1 CE_CLIMB_MILL; 8 CE_METRIC |
| +0x20 | 1 | order mode |
| +0x28 | op+0x4c0 | tool radius R (corner radius +0x30 stays 0) |
| +0x38 | `CalcLnEngAng(R, prm+8)` = acos(1 - s/R) | engagement (defaults: 60 deg) |
| +0x40 | prm+0x18 | min toolpath radius |
| +0x110 / +0x58 | 1e-4 in / 0.0025 mm; x 20 | chain tolerance / sliver |
| +0x50 = +0x70 | max(\|prm+0x48, +0x50\|, \|prm+0xe8, +0xf0\|) | approach distance = entry pitch = the longer of the lead-in / lead-out vectors (defaults 0.1 in) |
| +0xe0 | 10.0 | gap size |
| +0x48 | 99.99 | micro lift |
Everything else stays at ClearCeParm's value: first pass offset, **plunge angle +0x68 = 0 although CE_RAMP_ANG is set**, top / depth /
Z clearance 0, helix / trochoid radii 0, **all feeds +0xb0..+0xd8 = 0**. What the engine does with those zeros on this input: **[N]** (our
mcce_dyn.c was checked only with mill parameters, dynamic.md "C port").

### 4.5 `ReadToolpathData 0x18027bb30` [D]
`MCCEReadDynPockHd` (count; < 2 -> nothing), then entities 1..n by `MCCEReadDynPockEnt` (pock_chn, 0x88; `+0x78` = Z relative to the cut
level, mcce_engines.md "pock_chn"). Per entity a flag word: entity 2 |= 1, the last |= 2, else 0. An entity whose Z != 99.99 (beyond 1e-12)
cuts: if the previous ones were lifted, a new pass starts (pass array `CArray<FinishPassType>`, 1000 slots, stride 0x28) and the **last
lifted entity is buffered first as a G0 to its end**; the very first entity (no held one) is buffered as a G0 to its end; the entity
itself at feed (`BufferMove` 'L' -> `BufferLinear(1, end)`, 'A' -> `BufferArc(end, centre +0x18, cw = sweep +0x38 < 0)`). A lifted entity
(Z == 99.99 = the micro lift): the first one after a cut is buffered at feed, the others only held. Feed of every move = op+0x310. So the
engine's micro-lift links become: one feed move up the link, then a G0 to the last link point; the Z itself is dropped.
FinishPassType (0x388 bytes): +0 type 'L' / 'A' / 'T', +2 gcode, +8 end p_2d, +0x18 centre, +0x28 cw, +0x2a / +0x2c i16 (flag word; the
second **[N]**), +0x30 feed.

### 4.6 Per pass [D]
- `FilterToolpath 0x180277920` (only op+0x2d2): windows of buffered 'L' points; `FitLine 0x180277ad0` = max distance of the inner points from
  the chord (with the overshoot rule: (max end distance - chord) x 2) <= op+0x2b8 -> extend; else `DeleteCollinearPoints 0x1802778f0`
  (removes records first+1 .. last-1) on the run found.
- `AddToolInspection 0x180278850` -> `FUN_180050ed0(this+0x90, prm+0x1a0)` (the Finish tool-inspection inserter, 'T' records) **[N here]**.
- `OutputToolpath 0x18027b370`: a leading 'T' -> `CFinishToolInspection::DoToolInspectionRetract`; 'L' -> `wr_lin_move(gcode +2, end +8,
  feed +0x30, +0x2c, cc +0x2a)` (the first move with gcode 0 sets fmt+0x2940); 'A' -> `wr_arc_move(end, centre, feed, cw +0x28, ..)`; 'T' ->
  `FindBufferedMove` x 3 + `DoToolInspectionRetract`; then `force_rapid_between_pts(1)`. **No lead-in / lead-out moves** are written around
  the passes (`enter_contour` / `exit_contour` only in SemiFinish).

### 4.7 `SemiFinish 0x18027bf10` [D]
Only with prm+0x248: `CLFinishTp::OffsetContour(op, P copy, .., passes prm+0x24a, k, step prm+0x250, stock X prm+0x258 - prm+0x28, stock Z
prm+0x260 - prm+0x30, r = ltool+8 if cc in computer else 0, ltool+0x30, op+0x568, op+0x56a)` per pass k = 1 .. max(prm+0x24a, 1);
`enter_contour(lead in prm+0x48)`, vtable +0x30 (the cut, **[N]** which function, as Rough's SemiFinish lathe.md 5.1), `exit_contour(lead out
prm+0xe8)`; cc in control -> `adjust_cancel_cc`.

## 5 The sheet (`edit_lathe_operation` / `CLTpSheet`)
- Tool page: `edit_lathe_operation 0x1801c7480` default case -> toolpg_IDD 0x994 = **2452** (0x1937 with GetProdEnableBits() & 0x100), as
  Finish (lathe.md 12.4); `CLTpSheet::CLTpSheet 0x1801e13b0` default case: `CLToolProp` (0x2f9a8; CLToolPropMt with the Mill-Turn bit).
  Tool filter `CLtlPgCmn::SetToolFilter 0x1801afd60` case 0x47 (with 0xe7): `CLToolFilter::SetType(1 in the third class only)` [D] (which
  inserts the third class admits **[N]**). **OK check** `CLTpSheet::OnCommand 0x1801e5000` case 0x47: `LATHETOOLCLASS::SetInfo(op+0x544)`;
  `Width() > tol` -> `post_warning(0x195a)` = **6490 "Lathe dynamic rough only supports button tools.  Select a different tool."**, OK refused.
- Second page: `CDynamicRoughCutPg` (ctor `FUN_1802757c0`, 0xe890 bytes, `MCPropertyPage(0x1961)` = template **6497 "Cut Parameters"**), tab
  text 0x195e = **6494 "Dynamic rough parameters"**, PSP flags 0xa8; `InitTabPages 0x1801e4170` case 0x47 adds it (this+0xb0b0) and opens on
  it when op+0xf4 == 1. Handler 0x8002 (`0x180277330`) sets op+0xf4 = 1 from the second activation on.
- Methods (unnamed in the dump; by their contents and the message map 0x1803317e0): DoDataExchange `FUN_180275c00`, MapToDlg
  `FUN_180276290`, MapToOp (OK) `FUN_180276640`, OnInitDialog `FUN_180276a00`, OnSetActive `FUN_1802771d0`, EnableControls `FUN_180275e50`,
  the direction bitmaps `FUN_180275fc0`, the picture update `FUN_180277560`, the combo strings `FUN_180277640`.
- Control -> member -> op (MCReal value = member + 0xc00) [D]:

| ctrl | label (6497) | member | op field (MapToDlg / MapToOp) | rules |
|---|---|---|---|---|
| 6492 / 6491 | Stepover: % / distance | 0xbe90 / 0xb098 | op+0x11d0 / op+0x11c8 | % range 2 .. 180; distance range R x 0.02 .. R x 1.8 (0 .. 1e30 if R <= tol); kill-focus keeps them in step (6491 -> % = d / R x 100, `0x180276da0`; 6492 -> d = % x 0.01 x R, `0x180276e00`); OK with R > tol stores d = % x 0.01 x R |
| 6493 / 1712 | Toolpath radius: % / distance | 0xda80 / 0xcc88 | op+0x11e0 / op+0x11d8 | 0 .. 1e30; the same pairing (`0x180276ce0` / `0x180276d40`) |
| 818 / 819 | Stock to leave in X / Z | 0x6688 / 0x7480 | op+0x11e8 / op+0x11f0 | 0 .. 1e30 |
| 1048 | Linearization tolerance | 0x8278 | op+0x11f8 | >= tol (raised to tol on open); 1047 / 1048 shown only for chains with splines (`check_chains_spline`) |
| 231 / 232 | Cutting Method One-way / Zig-zag | 0xe88a | op+0x11c2 = 0 / 1 | picture 0x6444 / 0x6443 |
| 5387 | Rough Direction (bitmap combo) | 0x907c | op+0x11c0 clamped 0..3 | items: 4 bitmaps from the table 0xc37..0xc4e picked by TopTurret, `VTL()` and tool orientation in {1, 4, 5, 8} - the exact item / bitmap order **[N]**; a change with the tool page made -> `FUN_1801b5420` |
| 852 | Compensation type | 0x9074 | op+0x568 | MapToDlg: 0 -> 0, 1..3 -> 0, else 4 (as read; the combo's item data, `CCutterCompComboBox` vfunc +0x300, **[N]**); 4 -> picture 0x107; Optimize 5330 / 5331 enabled only for localOp and index 1 |
| 846 | Compensation direction (788 Left, 791 Right) | 0x9078 | op+0x56a | picture 0x105 + index |
| 908 | Roll cutter around corners (813 / 814 / 815) | 0xe888 | op+0x56b clamped 0..2 | |
| 5330 | Optimize cutter comp in control | 0xaee8 | op+0x56c | |
| 1403 / 1402 | Semi Finish... | 0xdb0 | op+0x1408 / dialog `FUN_180123440(op+0x140a, +0x1410, +0x1418, +0x1420)` | button enabled with the check |
| 816 / 820 | Lead In/Out | 0xcd8 / 0xc00 | op+0x888 / `GetEEPrm(op+0x1208, op+0x568, op+0x56a)` (dialog 2425) | |
| 1046 | Plunge Parameters... | | `FUN_1800e08c0` (3, op+0x1348) | |
| 1413 / 1414 | Filter... | 0x978 | op+0x2d2 / `FUN_1801d1b30(op)` | |
| 5196 / 5197 | Tool Inspection... | 0xe88 / 0xf60 | op+0x1360 / `LatheToolInspectionDlg(machine, op, op+0x1360)` | both disabled and op+0x1360 := 0 when the machine is `FromMCExtensions` |
| 1381 (group 1382 "Stock Recognition") | 25617 "Remaining stock", 4026 "Use stock for outer boundary", 4027 "Extend contour to stock only", 4028 "Disable stock recognition" | 0x49e0 / int 0x9070 (DDX) | **not mapped to the op** | disabled on every activation (`FUN_1802778b0`) |
| 271 | Adjust Stock... | | `AdjustOuterBdry(op id, op, op+0x1208, lintol)` after MapToOp's subset (`FUN_1802768a0`) | **[N]** AdjustOuterBdry |

## 6 Port assessment (not started; decision L-1 / L-2)
### 6.1 What our code already has
- `viewer/mcce_dyn.c` `mcce_calc_dyn_pock(parm, s1, n1, s2, n2, NULL, 0, ..)` is the MCCECalcDynPock port (mcce_port_plan.md); the lathe
  call is S1 = motion (b1, b2, b0) / S2 = material (A), no third set - the same calling shape as Peel (dynamic.md "C port"). The McceParm
  fill would be 4.4 (not `mcce_parm_from_record`, which is mill's LoadDynPockParm).
- Ported lathe pieces it would sit on: lathe_bdry.c (BOUNDARYCLASS incl. DiffB1B2, SetDirCW, BdryEntsToCtourRecs), lathe_toolcomp.c (lthcc0 /
  lthcc1 'R'), lathe_plunge.c (apply_maximum_plunge_angle), lathe_finish.c (OffsetContour for SemiFinish), lathe_rough.c (ctour helpers,
  SetAbsRoughingAngle, wr_lin / wr_arc output), lathe_rapid.c (start / end G0, SendLToolHome).
### 6.2 What a port still needs (each a refusal until decoded)
1. **An oracle**: a Mastercam-made Dynamic Rough with NCI (none on hand). Without it nothing can be matched (L-1 / L-2).
2. `CRoughTpGeometry::FindRemainingStock` mode 1 port (decoded, lathe_rough_rest.md 12; the tangent / overlap splitting cases there are
   still [N]) and `DefineStockCtour`.
3. `OuterBdryCtour` for opcode 0x47 (CAppBdry's 0x47 branches differ from the decoded 0x3c ones, 4.2) and `AdjustOuterBdry`.
4. `CloseTwoCtours` branch-by-branch record copy; `BOUNDARYCLASS::OffsetCtour`, `UnionB1B2`, `DiffB1B2Tol`, `ForceDirCCW`,
   `CtourRecsToBdryEnts` (mcmachinedef; check which are in lathe_bdry.c); mccore `ctour_to_pock_bound` / `build_pock_bound_info`,
   `mirror_ctour`; the identity of polygons 0x1f / 0x21.
5. The mcce engine with the lathe's parameter block (zero feeds, zero plunge angle with CE_RAMP_ANG, START_FACING, micro lift 99.99) and
   the MCCEReadDynPockHd / Ent output order vs our McceRec list.
6. The tool-inspection inserter `FUN_180050ed0` / `DoToolInspectionRetract` (only with prm+0x1a0; default off), the SemiFinish vtable +0x30
   cut (only with prm+0x248; default off).
7. New-op UI (command, type-0 chaining, the 6488 stock check, the 6490 button-tool check, the page): NOT in this branch (collides with
   lathe-mgroup); after an oracle.

### 6.3 Corrections to formats/dynamic.md "Lathe Dynamic Rough -> CDynPockParm"
- Flag 0x40 in 0x2142 is CE_START_FACING (mcce_engines.md B.1), not "stay inside".
- "The byte at 0x13c8 enables the stock-shape options, with a double at 0x1450": record 0x13c8 = op+0x1360 = **tool inspection on**,
  record 0x1450 = op+0x13e8 = its interval (InitVariables, page 5196 / 5197).
- "approach = entry pitch = longer of two XZ vectors (probably lead-in/out)": confirmed - the lead-in vector op+0x1208 and lead-out vector
  op+0x12a8 (prm_lathe_ee, NCI writers FUN_1800c4430 / FUN_1800c5560 case 0x47).

## 7 NOT DECODED (summary)
IsLatheOpSupported's first argument; the op-regenerate caller; `set_lathe_op_prm_defaults` / `save_lathe_op_prm_defaults` callers; the
0x47 OuterBdryCtour branch and AdjustOuterBdry; CloseTwoCtours' per-branch copies; polygons 0x1f / 0x21; FinishPassType +0x2c; the SemiFinish
vtable +0x30; `FUN_180050ed0`; the comp-type combo item data; the Rough Direction bitmap order; the stock recognition combo (not stored);
the engine's behaviour on the lathe parameter block.
Note (outside this op): `tools/tests/lathe_oracle.py` NAMES labels 71 / 72 "Canned rough" / "Canned finish"; formats/opcodes.tsv names them
Lathe Dynamic Rough / Lathe Contour Rough.
