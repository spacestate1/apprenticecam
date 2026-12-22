# Lathe toolpaths: where the code is (survey 2026-11-16)

Status: survey (1-4), Lathe Rough decoded (5), Lathe Face decoded and ported (6, 2026-11-16: viewer/lathe_face.c), a new
Face op (7, L-6 stage 1: decode + engine - the face from the stock, the lathe stock: viewer/lathe_stock.c). Decision
P4 ("Lathe / wire: skip for now", user_decisions.md): lathe posts still skipped (the LinuxCNC post refuses lathe ops).
2026-12-02 (lathe-decode2): Dynamic Rough -> lathe_dynrough.md, Part Handling ops -> lathe_part_handling.md, Contour Rough /
Plunge Turn -> lathe_plunge_contour.md (decode only; no NCI oracles). Stage 2 (the UI: menu, Face dialog, lathe tool pick, saving) is on branch worktree-agent-ae2f66970f48c6949 / int-l3, under
regress3 on 2026-11-17 (its section 8 arrives with that merge). Session status: formats/TODO.md "Where we are (2026-11-17)".

## 1 turnkernel.dll is NOT Mastercam's lathe engine
`~/mastercam-re/files/turnkernel.dll` (x86, 9.8 MB, MSVCR80): HSMWorks ApS `com::hsmworks::camkernel` (C++, RTTI names) +
a statically linked **Python 2.4.2** interpreter (847 exports, all `Py*` except `entry`, `getBuild`, `getDate`, `getProduct`,
`getVendor`, `getVersion`, `setNativeExceptionHandler`, `setStdErrPath`, `setStdOutPath`; exports/turnkernel.dll.tsv).
- Loaded only by `cnccalc.dll` (x86, string `\TurnKernel.dll`), which is loaded only by CIMCO components
  (`cimcoedit.exe`, `cimcodnc.exe`, `cyclemacro.dll`, `ncbaseclient.dll`, `editorconfig.dll`, `inspectdll.dll`): it is the
  turning engine of CIMCO Edit's cycle macros (the bundled NC editor), not of Mastercam's lathe operations.
  mclathe.dll (x64) does not import it and cannot load an x86 DLL in-process.
- Embedded Python: a 114-module `PyImport_FrozenModules` table (file offset 0x912f68). Extracted by
  `tools/frozen_extract.py DLL hsmkernel.LatheRoughingOp OUTDIR` -> `~/mastercam-re/work/turnk/pyc` (+ index.tsv);
  decompiled with pycdc (Decompyle++, built in `~/mastercam-re/oss/pycdc`) -> `work/turnk/py` (78 / 114 complete; the
  other 36 incomplete, try/except) and disassembled -> `work/turnk/das` (all 114).
  Packages: hsmkernel (50: Lathe{Roughing,Grooving,Cutoff}Op, Lathe*Parameters*, the HSM 3D ops), roughsteel (12),
  freesteel (8), exsteel (5), stdlib.
- The lathe modules are thin wrappers: LatheRoughingOp maps ~60 parameters onto `camkernel.TurningProfileParameters` and
  calls the C++ `camkernel.TurningProfile(...).generate()`. Useful only as a parameter list for HSMWorks turning.

## 2 mclathe.dll: Mastercam's lathe operations
`~/mastercam-re/files/mclathe.dll` (x64, 5 MB, MFC 120; imports MCCore, MCMill, MCCE, MCPost, MCMachineDef, TlCore ...),
6986 exports with full C++ names (exports/mclathe.dll.tsv). Exported methods per toolpath class:
CLRoughTp 70, CLGrooveTp 69, CPlungeTurnRoughTp 64, CLMiscOpsTp 52, CLFinishTp 46, CPlungeTurnFinishTp 41, CLCutoffTp 30,
CLPointTp 24, CDynamicRoughTp 22, CLathePinchTurnTp 16, CLFaceTp 14, ContourRoughTp 13, CPlungeTurnTp 10,
CMtSpindleGripTp 10, CLCanRoughTp 10, CLFinGrvTp 9, CMtTailstockTp 8, CLCanPatternTp 8, CLThreadTp 6, CLCanFinishTp 5,
CLDrillTp 4. Parameter structs in the signatures: `prm_lrough`, `ctour_rec`, `l_inters_rec`, `RoughPassType`.
Resources: mclatheres.dll. Template part: lathe.mcam_8; machines lathe_default.lmd, lathe_*_slant_bed*.lmd; posts
generic_fanuc_2x_lathe.pst, generic_haas_tl_2x_lathe.pst.

## 3 Oracle data on hand (tools/list_ops.py)
| file | lathe ops with stored NCI |
|---|---|
| `<windows>/Users/Public/Documents/shared Mcam2017/common/reports/SST/Samples/Lathe/Lathe.mcam` (same bytes as `~/mastercam-re/files/lathe.mcam_8`, major 0x12) | op 1, 2 Lathe Rough (60); 267 NCI records |
| `~/mastercam-re/files/millturn.mcam_8` | op 1 Face (66), 2 / 7 Rough (60), 3 / 14 Lathe Drill (64), 4 / 5 / 8 Finish (61); + C-axis drills, 2 Contours; 685 NCI records |
| `.../shared Mcam2017/lathe/Ops/LATHE_INCH.mcam-defaults`, `LATHE_MM.mcam-defaults` | default records (no NCI) of every lathe op: 60-67, 71, 72, 201-219, 224 |
| `.../lathe/Ops/Lathe_Inch.mcam-operations`, `Lathe_MM.mcam-operations` | operations library |
Still wanted from Mastercam (Windows): Groove, Thread, Cutoff and more Rough / Finish variants with NCI.
(2026-11-28: the emastercam 2017 Mill-Turn `TUTORIAL #1 TURNING TOOLPATHS.mcam` holds a Groove (Chain) op 4 (68) and a Cutoff op 16 (67) with NCI, both
checked with patched bytes: formats/lathe_groove_cutoff.md 4 / 2.9. Still wanted: a Groove 1 point / 2 points (62) with NCI, any Groove / Cutoff in a
lathe machine group.)

## 4 Ghidra (L1, 2026-11-16)
Project `~/mastercam-re/work/lathe/gh` (name `lathe`), full auto-analysis in 127 s (work/lathe/import.sh, import.log).
- `work/lathe/dump/lrough_finish_face.c`: CLRoughTp / CLFinishTp / CLFaceTp and their callees (depth 1), 288 functions,
  32.7k lines. Drivers (the op's NCI generation, as bnci_* in mcmill): `CLRoughTp::bnci_lrough` 0x180126a80,
  `CLFinishTp::bnci_lfinish` 0x18005b3e0, `CLFaceTp::bnci_lface` 0x180045c80. Rough core: RoughArea 0x1802016b0 ->
  RoughOneSection 0x180201ff0 -> RoughOnePass 0x1801f4720, CompBoundaries 0x1801fa550, SemiFinish 0x1802029e0;
  chip break RoughChipBreak::DoChipBreak 0x18029c090. Face: CompRough / GenerateRough, CompFinish / GenerateFinish.
- `work/lathe/dump/mclathe_all.c`: every function (DumpDecomp ".").
Re-dump: `analyzeHeadless work/lathe/gh lathe -process mclathe.dll -noanalysis -readOnly -scriptPath tools/ghidra_scripts
-postScript DumpDecomp.java OUT.c REGEX [max] [calleeDepth]`.

## 5 Lathe Rough (opcode 60): decoded
Status: DECODE (L2, 2026-11-16), not ported. Sources: `work/lathe/dump/lrough_finish_face.c` (DumpDecomp, callees depth 1)
and `mclathe_all.c`; functions cited as `Name 0xaddr`. Tools: `tools/decomp_fn.py DUMP REGEX` (print functions),
`tools/lathe_prm.py FILE..` (prm_lrough fields of every opcode-60 record), `tools/lathe_passes.py FILE` (pass levels in a
part's stored NCI).

### 5.1 Call path (`CLRoughTp::bnci_lrough 0x180126a80`)
| step | what (as read) |
|---|---|
| load | `DatabaseRetrieve` the op ent into a 0x2938 stack copy (`local_2a38`); op = ent+0x68, **prm_lrough = ent+0x1228 = op+0x11c0** (`local_1810`), tool `ltool_rec` = op+0x4b8 (`this+0x88` = `local_2518`). Asserts RoughTp.cpp 0x151 / 0x165 / 0x16c. |
| flags | `this[0x120]` ("remaining stock" mode, name not traced) = 1 when opcode in {0x3c, 0xd2, 0xdc} and op+0xb68 == 1 and prm+0x2e8 == 1. If prm+0x30 (cut method) == 2: prm+0x10, +0x20, +0x2e0 forced 0. `this[0x111]` = turret-top XOR (prm+0x200 == 1). |
| geometry | `CRoughTpGeometry::GetAllGeometry 0x1801ed430`: chains -> `build_lctour` (part ctour + stock ctour, entry / exit point lists geom+0x80 / +0x6c8, counts +0x6c0 / +0xd08); `SetAbsRoughingAngle 0x1801edd40` -> absolute angle geom+0xd10 and side char geom+0xd0c ('D','U','L','R'); cos/sin(-a) at +0xd18/+0xd20, cos/sin(a) at +0xd28/+0xd30 (copied by `InitVariables 0x1801264f0` to this+0x170..0x188, this+0x108, this[0x112]). No sections -> warning 0x6410. |
| init | `InitVariables`: this[0x91] = abs(prm+0x2e0) > 0.01; this[0x110] = rough angle prm+0x28 not in {0,90,180,270,360} (compared as degrees here, but `SetAbsRoughingAngle` adds +-pi/2 / pi to it as radians: both readings agree only at 0, the value in every sample); clearance this+0x520 = op+0xb78 if op+0xb69 and > tol, else machine group +0x16a0, min 2*tol; tool-inspection (prm+0x210) and chip-break (prm+0x318) helpers set up with op feed op+0x310 / spindle op+0x328. |
| start | `CLNciFmt::lwr_sof`; G1 through the geometry's entry points (geom+0x80, count +0x6c0). |
| per section i of geom (stride 0x28: +0 / +4 part ctour first / last index, +8 / +0xc stock first / last) | `copy_ctour` part -> `local_c8`, stock -> `local_c0` (rec 1 type forced 'L'); stock range found in the rotated frame (`rotate_lctour` by this+0x170/0x178, `find_ctour_range`, rotate back); **`CompBoundaries 0x1801fa550`** (assert 0x286), part must keep >= 2 recs (0x28d); **`RoughArea 0x1802016b0`**; **`SemiFinish 0x1802029e0`**. |
| end | G1 through exit points (geom+0x6c8, count +0xd08); `SendLToolHome`; linked op (prm+0x1f8) not semi-finished -> `bnci_wr_2600(0x7d01)`; `AddCtourFlagsLathe`. Pinch-turn link (prm+0x1f8, op id prm+0x1fc): spindle direction must match the linked op (else warning 0x1069); if linked op+0x11d2 == 1 and its +0x11e8 != 0, op feed op+0x310 and plunge feed prm+0x50 are doubled for the run. |

`RoughArea 0x1802016b0`: zigzag flag this[0x90] = prm+0x30 != 0; `set_overlap_angle 0x1801fa230` -> this+0x100;
`FindCtourSections 0x1801f21e0`; implied-boundary start insert (5.3); top = max y of part / stock -> this+200; records the
indexes of horizontal 'L' recs (dy <= tol, length > tol) in this+0x98; then `RoughOneSection(s)` for s = 1 and every later
section whose flag (+0) is 0. Between sections in zigzag a `RetractMove` + G1 (feed from `FindFeedrate`). After the last:
`add_end_cut_position(prm[0x151], prm+0xf8)`; if no part defined, a rapid to (prev x, max(top, prev y) + 0.25*doc).

`RoughOneSection 0x180201ff0`: `FindSectionCutDepths` -> CutDepthsType list (0x20 bytes: +0 entry height, +8 cut depth,
+0x10 exit height, +0x18 char "critical depth" flag); for each pass k: `RoughOnePass(k, n, entry, cut, overlap-depth,
exit, ...)` (overlap-depth = 1e38 except cut method 2); Esc (`KeyPress(0x1b)`) aborts. With this[0x91] (prm+0x2e0) a pass
that tilted (RoughOnePass `*param_8`) moves the next entry / exit height to that pass's end + overlap (prm+0x18).

`RoughOnePass 0x1801f4720` (930 lines; structure only): `find_inters_4_boundary` at entry height, cut depth, exit height
-> `filter_by_section_entr / _retr`, `FindCutPoints` (start / end `l_inters_rec` of the cut); prm+0x2e0 tilt: angle =
atan2(prm[0x2e0] * 0.02 * doc, pass length), used only if 0.001 deg < |angle| < 20 deg and length > 3 * doc (boundaries
rotated about the pass mid point, `RotateAllBoundaries`); `make_entry_moves` / `make_cut_moves` / `make_retract_moves`
fill the pass buffer (this+0x198, 0x28-byte entries, count this+0x1b8); duplicate / collinear buffer points dropped;
sections whose end point lies on this pass are marked done (+0x38); `WriteCutList 0x1801f6c60`. In zigzag the direction
flag this[0x218] toggles after each pass.

`WriteCutList`: zigzag back pass -> `InvertCutList`; cc mode 0 -> `xlate_lctour` by the tool offset; `BufferPass` ->
`ShortenBufferedPass` -> `ExtendBufferedPass` (start by prm+0x1b0, end by prm+0x2b8, both skipped for zigzag; `calc_ext_pt`
along the tangent, fallback `calc_ext_pt_cutdir` with direction prm+0 / angle prm+0x28) -> tool inspection (`FUN_1801efc80`,
prm+0x210) -> `RoughChipBreak::PreprocessBufferedPass 0x18029c910` (prm+0x318); then `CLEntryExit::enter_contour` with
lead-in prm+0x58 (negated for the zigzag back pass), the buffered 'L' / 'A' moves, 'T' = `DoToolInspectionRetract`,
'C' = `RoughChipBreak::DoChipBreak 0x18029c090`, `exit_contour` with lead-out prm+0xf8.

`SemiFinish 0x1802029e0` (only if prm+0x1d8): prm+0x1da passes (>= 1) of `CLFinishTp::OffsetContour(step prm+0x1e0,
stock X prm+0x1e8, Z prm+0x1f0 (minus prm+0x38 / +0x40 in this[0x120] mode))` on the uncompensated part copy made in
CompBoundaries; `enter_contour` (prm+0x58), vtable slot +0x30 (cut, NOT DECODED which function), `exit_contour` (prm+0xf8);
pinch-turn link: `bnci_wr_2600` + `wr_dwell_ss` per pass.

`DoChipBreak 0x18029c090` (opcodes 0x3c / 0x48 only): `ChipBreakDwell`; cb+0x20 == 0: retract `cb+0x28` via
`GetRetractPoint` and back (two G1); else `exit_contour` with lead-out then `enter_contour` with lead-in (prm+0x1b0
zeroed meanwhile). `prm_lathe_chip_break` = prm+0x318 (op+0x14d8).

### 5.2 prm_lrough (ent+0x1228, op+0x11c0)
NCI ids: `bnci_wr_lrough_prm 0x1800c7190` writes `[lrough]` params id -> op offset; the MP parameter reference
(`formats/opparams/param_reference.tsv`, id + 10000) names them. Lead in/out ids 11001-11030: `FUN_1800c5560` (op+0x1218 for
opcodes 0x3c / 0x42). Other names are **by use** (function cited). Values: `tools/lathe_prm.py` on LATHE_INCH.mcam-defaults
op 45, Lathe.mcam ops 1 / 2, millturn.mcam_8 ops 2 / 7.

| prm+ | type | NCI id | meaning (source) | defaults | Lathe 1 | Lathe 2 | mt 2 | mt 7 |
|---|---|---|---|---|---|---|---|---|
| 0x000 | i16 | 10214 | rough direction: 0 OD, 1 ID, 2 face (angle - 90 deg, side 'L'), 3 back face (+90 deg, 'R') (`SetAbsRoughingAngle`; MP ref text says "0 = ID, 1 = OD" but code + samples: op "OD ROUGH RIGHT" is 0, the bore op mt 7 is 1) | 0 | 0 | 0 | 0 | 1 |
| 0x008 | f64 | 10200 | depth of cut (`set_steps_between_depths`) | 0.1 | 0.1 | 0.1 | 0.05 | 0.05 |
| 0x010 | u8 | 10215 | equal steps | 1 | 1 | 1 | 1 | 1 |
| 0x018 | f64 | 10201 | overlap amount (added to entry / exit heights, `add_cut_depths`) | 0.01 | 0.01 | 0.01 | 0.01 | 0.01 |
| 0x020 | u8 | 10216 | use overlap | 1 | 1 | 1 | 1 | 1 |
| 0x021 | u8 | 10220 | MP: "use advanced parameters" (not read by the rough code) | 0 | 0 | 0 | 0 | 0 |
| 0x028 | f64 | 10204 | rough angle (`SetAbsRoughingAngle`, `InitVariables`) | 0 | 0 | 0 | 0 | 0 |
| 0x030 | u8 | 10213 | cut method: 0 one way, !=0 zigzag (`GetSectionCriticalDepths`); value 2 has its own pass pairing in RoughOneSection, name NOT DECODED | 0 | 0 | 0 | 0 | 0 |
| 0x038 / 0x040 | f64 | 10202 / 10203 | stock to leave X / Z (`lthcc0` in CompBoundaries; 0 in this[0x120] mode) | .01/.01 | .01/.01 | .01/.01 | .01/.005 | .01/.005 |
| 0x048 | f64 | 10205 | passed to `build_lctour` / `OuterBdryCtour` (name not traced) | 0.001 | | | | |
| 0x050 | f64 | 10221 | plunge feed (neg = per rev; `FindFeedrate`) | -0.005 | -0.005 | -0.005 | -0.00787 | -0.00591 |
| 0x058 | prm_lathe_ee | 11001.. | lead in: +0 / +8 entry vector (Z, X) delta (11001 / 11002) | (-0.1,0) | (-0.1,0) | (0.1,0) | (-0.1,0) | (-.0354,.0354) |
| 0x0f8 | (ee+0xa0) | 11011 / 11012 | lead out vector (Z, X) delta | (.0707,.0707) | same | (-.0707,.0707) | (.0707,.0707) | (.0354,-.0354) |
| 0x151 | u8 (ee+0xf9) | 11030 | flag passed to `add_end_cut_position` | 0 | 0 | 0 | 0 | 0 |
| 0x198 | u8 | 10222 | implied boundary: needs 0x198 && 0x1a9 && 0x1a8 in {1,2} (`SetImpliedBoundary 0x1801fb750`); set to 1 in this[0x120] mode | 0 | 1 | 1 | 1 | 1 |
| 0x1a0 | f64 | 10223 | (3 deg in rad; reader not in the dump, NOT DECODED) | 0.05236 | = | = | = | = |
| 0x1a8 / 0x1a9 | u8 | 10224 / 10225 | implied boundary mode / enable | 0/0 | 0/0 | 0/0 | 0/0 | 1/0 |
| 0x1b0 | f64 | | extend pass start (`ExtendBufferedPassStart`; also zeroed during re-entries) | 0.1 | 0.1 | 0.1 | 0 | 0 |
| 0x1b8 | u8 | 10226 | 1 = never use plunge feed (`FindFeedrate` op[0x1378]) | 0 | 0 | 0 | 0 | 0 |
| 0x1b9 / 0x1c0 / 0x1c8 | u8 / f64 deg / u8 | | overlap angle on / angle / ignore insert angles (`set_overlap_angle`) | 0/10/0 | 0/10/0 | | | |
| 0x1d0 | f64 | | minimum cut depth (`set_steps_between_depths`, `AdjustFinalDepth`, critical depths) | 0.001 | 0.001 | 0.001 | 0.001 | 0.001 |
| 0x1d8 / 0x1da | u8 / i16 | | semi finish on / passes | 0/1 | 0/1 | 0/1 | 0/1 | 0/1 |
| 0x1e0 / 0x1e8 / 0x1f0 | f64 | | semi finish step / stock X / stock Z | .1/0/0 | .1/0/0 | .1/0/0 | .1/.01/.01 | .1/.01/.01 |
| 0x1f8 / 0x1fc / 0x200 | u8 / i32 / u8 | | linked (pinch turn) op on / op id / turret flag (bnci_lrough, `PinchTurnStartOfPass`) | 0 | 0 | 0 | 0 | 0 |
| 0x210 / 0x298 | u8 / f64 | | tool inspection on / interval (`InitVariables`) | 0/0.02 | 0/0 | | | |
| 0x2b8 | f64 | | extend pass end (`ExtendBufferedPassEnd`) | 0 | 0 | 0 | 0 | 0 |
| 0x2e0 | f64 | | pass tilt percent (RoughOnePass atan2 rule; this[0x91]) | 0 | 0 | 0 | 0 | 0 |
| 0x2e8 | u8 | | with op+0xb68 -> this[0x120] | 0 | 0 | 0 | 0 | 1 |
| 0x2e9 / 0x2f0 / 0x2f8 / 0x300 / 0x308 | u8 / f64 / f64 / u8 / f64 | | variable depth on / depth at range top / at range bottom / incremental mode / increment (`SetPecksBetweenDepths`, `FindPeckDepths`, `FindIncrementalDepths`) | 0/0/0/0/0 | 0/.05/.1/0/.005 | = | = | = |
| 0x318 / 0x338 / 0x340 | u8 / u8 / f64 | | chip break on / retract mode / retract amount (`DoChipBreak`) | 0/0/0.1 | 0/0/0 | | | |
Op fields read: feed op+0x310 (neg = per rev), spindle op+0x328 (+0x32d dir), feed-type chars op+0x32e / +0x32f, cc
op+0x568 / +0x56a / +0x56c, view op+0x6d0 (WCS for `RemoveWCSOriginFromY`).

### 5.3 Inputs and coordinates
- **ctour_rec** (0x60 bytes, 1-based, rec 1 = start point; formats/nesting_addin.md): +0 / +8 end point, +0x10 centre,
  +0x20 CW, +0x21 'L' / 'A'. Lathe: **x = Z, y = X** (lead-in (-0.1, 0) in Lathe op 1 = NCI move dZ -0.1; lead-out
  (0.0707, 0.0707) = dZ +0.0707, dX +0.0707; mt 7 (-0.0354, 0.0354) = dZ -0.0354, dX +0.0354). Whether NCI X is radius
  or diameter is not established here; depths and NCI X share units (5.5).
- **Cut frame**: every contour is rotated by -a (a = absolute rough angle, `SetAbsRoughingAngle`): dir 2 / 3 -> a =
  angle -+ pi/2; dir 0 / 1: a = angle when (dir 0 and the part's |y max| > |y min|, i.e. above the axis) or (dir 1 and
  below), else angle + pi ('U'). In the cut frame passes are horizontal lines y = depth stepped downwards.
- **CompBoundaries 0x1801fa550**: stock ctour reversed if its ends meet the part's the other way round, `remove_stock_undercuts`
  in the cut frame, `AdjustStockCtour`, `lthcc1` (side -1 for dir 0/1, +1 for 2/3); prm+0x1d8 -> uncompensated part
  copy for SemiFinish; part `lthcc0(..., stock X prm+0x38, Z prm+0x40, ...)`; stock `lthcc0` likewise; `lthcc2_rough`;
  part trimmed at start / end down to max(boundary point y, stock top) + tool radius (`TrimCtourStart/EndDownToHeight`);
  stock ctour shifted by r = tool +8 (`xlate_lctour`; part range after `RemoveWCSOriginFromY`): dir 0: +r in y above the
  axis (|ymax| > |ymin|), -r otherwise; dir 1: the opposite (-r above, +r below); dir 2: +r in x; dir 3: -r in x; implied boundary
  (`SetImpliedBoundary` -> `HandleImpliedStockBoundaries 0x1801fb050`, not decoded); cut-direction sign this+0x220 = +1 if
  part end x > start x else -1; arcs broken at quadrants; cc-in-control `OptimizeCompInControl`.
- **Sections** (`FindCtourSections 0x1801f21e0`, array this+0xd8, 0x40 bytes, 1-based, count this+0xf8): a new section
  starts where dy changes sign; +0 u8 1 = rising section (skipped by RoughArea), +8 min y, +0x10 max y, +0x18 end point,
  +0x28 'P', +0x2c ctour index, +0x30 section no., +0x38 done flag. rec -> section map this+0x1c8 (i16).
- **l_inters_rec** (0x20; `add_inters 0x1801feea0`): +0 point, +0x10 type 'P' part / 'C' stock / 'I' implied boundary,
  +0x14 ctour index, +0x18 section. `find_inters_4_boundary 0x1801ffb00`: intersections of y = depth with implied
  boundary, part and stock; retried at y -1e-5, +1e-5, -1e-4, +1e-4 until the count is even; sorted along the cut
  direction; duplicate / extra stock / extra inters removed.

### 5.4 Depth rule
`FindSectionCutDepths 0x1801fc800` (doc = prm+8, min = prm+0x1d0):
- |doc| < tol: one pass at the section min.
- Critical depths (`GetSectionCriticalDepthsOneWay 0x1801fd140`): section min, then the y of every horizontal 'L' rec of
  the section (`GetCtourRoughSection`) that is > previous + min + tol and < section max - tol, then section max; list
  reversed (top first). ZigZag (`0x1801fd650`): both directions of the section, 'L' recs within 5 deg of horizontal, sorted
  and de-duplicated (detail NOT DECODED).
- Which list is stepped: **equal steps on and no tilt (prm+0x2e0 = 0)**: if overlap off and > 2 critical depths ->
  per segment: n = floor(span / doc); if span - n*doc < min (min < tol -> 2 tol) steps = span / (n+1) else doc, last step
  to the critical depth; **otherwise (overlap on, or <= 2 depths) one `set_steps_between_depths(top, bottom)`** (critical
  depths ignored). Equal steps off: overlap off and variable depth off -> `set_steps` between each pair of critical
  depths; else top -> bottom.
- `set_steps_between_depths 0x1801fe970` (span = top - bottom > doc; n = floor(span / doc); m = min(prm+0x1d0, doc - tol),
  2 tol if prm+0x1d0 < tol): **equal steps: n += 1 if span - n*doc > m; n passes of span / n.** Not equal: rest =
  span - n*doc; rest < tol -> n passes of doc; rest <= m -> n+1 passes of span/(n+1); else n passes of doc + one of rest.
  Variable depth (prm+0x2e9): `SetPecksBetweenDepths` -> `FindPeckDepths` (pass depth interpolated linearly between
  prm+0x2f0 at range top and prm+0x2f8 at range bottom) or `FindIncrementalDepths` (prm+0x300: start at 0x2f0, change by
  prm+0x308 per pass toward 0x2f8), then `AdjustFinalDepth` (last step < min -> spread).
- `add_cut_depths 0x1801fe700` one way: entry = exit = previous depth + overlap (prm+0x18) if use overlap, else entry =
  previous depth, exit = new depth. Zigzag: odd / even passes swap entry and exit sides.

### 5.5 Output and oracle check
- Moves: `BufferMoveLinear` / `BufferPass` buffer 'L' / 'A' records; `CLNciFmt::wr_lin_move 0x1800c27c0` /
  `wr_arc_move 0x1800c1910` write them (NCI 0 rapid, 1 feed, 2/3 arcs plane 2, as tools/nci_decode.py shows).
- **Feed (`FindFeedrate 0x1801f3620`)**: G0 -> 0; a feed move going "into" the cut side (side char 'D' and dy < -tol, 'U'
  dy > tol, 'L' dx < -tol, 'R' dx > tol, world coords) gets the plunge feed prm+0x50 / type op+0x32f, unless prm+0x1b8
  or forced (WriteCutList's lead-in calls force); else op feed op+0x310 / type op+0x32e. Check: in mt 7 (ID, 'U') the only
  moves at -0.0059 (= prm+0x50) are two in-pass moves with dX > 0; every other feed move is -0.0118 = op+0x310.
- **Pass levels** (`tools/lathe_passes.py`):

| op | doc | passes | step (NCI X) | span = n * step | floor(span/doc)+1 | top check |
|---|---|---|---|---|---|---|
| Lathe 1 (OD) | 0.1 | 17 | -0.09455 const | 1.60735 | 16+1 = 17 | pass 1 exit climbs to X 2.3430 = 2.24842 + 0.09455 |
| Lathe 2 (OD) | 0.1 | 14 | -0.09715 const | 1.3601 | 13+1 = 14 | pass 1 exit to 2.1640 = 2.06685 + 0.09715 |
| mt 2 (OD) | 0.05 | 9 | -0.04578 const | 0.4120 | 8+1 = 9 | pass 1 exit to 0.8365 = 0.79072 + 0.04578 |
| mt 7 (ID) | 0.05 | 7 (+ a later section) | +0.04915 const | 0.3441 | 6+1 = 7 | pass 1 returns to X 0.1200 = 0.1691 - 0.04915 |
All four agree with the equal-steps + overlap rule (one top -> bottom split, remainder > min cut 0.001 -> n+1 equal
steps), with ctour y = NCI X up to a constant tool offset. They do not separate floor+1 from ceil (no sample has a
remainder <= min cut).
- **Overlap**: each pass k >= 2 ends by following the contour up to previous level + 0.01 (Lathe 1: exits 2.2584 =
  2.24842+0.01, 2.1639 = 2.15387+0.01; Lathe 2: 2.0768 = 2.06685+0.01); pass 1 stops at the stock top, not top + 0.01
  (clip location NOT DECODED).
- **Pass skeleton** (Lathe 1): rapid to (entry start Z 0.4916, X level), feed lead-in (-0.1, 0) to Z 0.3916, feed cut,
  feed up the contour to the exit height, feed lead-out (+0.0707, +0.0707), rapid along Z back to 0.4916, rapid in X to
  the next level. Lead-in / lead-out vectors = prm+0x58 / prm+0xf8 exactly in all four ops.

### 5.6 NOT DECODED (next to read)
- `FindCutPoints 0x1801f2a90`, `filter_by_section_entr/_retr/_cut`, `make_entry_moves 0x1801f8990`,
  `make_retract_moves 0x1801f8d90`, `FindEntryDirection` / `FindRetractDirection`: exact entry / exit point choice and
  the contour-following climb (5.5 overlap); where pass 1's exit is clipped to the stock top.
- `BufferPass 0x1801f1100` / `BufferMoveLinear 0x1801f0b80` / `ShortenBufferedPass*` / `InvertCutList`; the rapid pair
  between passes (`CLEntryExit::enter_contour 0x18003f7d0` / `exit_contour 0x180040080`, `CLatheToolpath::RetractMove`).
- `CRoughTpGeometry`: `build_lctour`, vtable +8 / +0x10 (`CompPart` / `CompStock`), `DefineStockCtour`,
  `FindRemainingStock`, `OuterBdryCtour`; stock from op+0xb68 / this[0x120] mode; `HandleImpliedStockBoundaries`.
- Tool comp `CLToolComp::lthcc0 0x1800bc0b0`, `lthcc1 0x1800b5480`, `lthcc2_rough 0x1800b1060`, `remove_stock_undercuts`.
- Zigzag details (`GetSectionCriticalDepthsZigZag 0x1801fd650`, cut method 2), tilt (prm+0x2e0) pass geometry,
  `RotateAllBoundaries`, `PinchTurnStartOfPass 0x1801f42c0`, SemiFinish cut (vtable +0x30), tool inspection
  (`CRoughToolInspection::DoToolInspectionRetract 0x1801238f0`, `FUN_1801efc80`), chip break `AddBufferedChipBreak` /
  `AdjustChipBreak` / `ChipBreakDwell`.
- Readers of prm+0x1a0 (id 10223), prm+0x48 (id 10205), prm+0x21; contour flags (`AddCtourFlagsLathe 0x1800bc7b0`);
  NCI X radius vs diameter; prm+0x28 units.

## 6 Lathe Face (opcode 66): decoded and ported
Status: DECODE + PORT (L1 Face, 2026-11-16). Engine `viewer/lathe_face.c` (pure; glue `gen_lathe_face` in viewer/cam2d.c,
`cam_op_from_file` case `CAM_LFACE` in viewer/cam_fileop.c). Oracle `tools/tests/lathe_face_test.sh` (6.7). Sources:
`work/lathe/dump/lrough_finish_face.c` / `mclathe_all.c` (mclathe.dll) and `work/lathe/dump/core_lathe.c` (mccore.dll:
`is_turret_top 0x1800344b0`, `cc_in_computer 0x18009de10`, `cc_in_control 0x18009de30`, `ccomp_pock_from_ctour 0x1805d5e50`;
DumpDecomp on `~/mastercam-re/ghidra_core`, -readOnly). Field dump: `tools/lathe_face_prm.py FILE..`. (A tlcore.dll project,
`work/tlcore/gh`, was made looking for `LATHETOOLCLASS::TopTurret`: it is in mclathe.dll, 0x18015cd80.)

### 6.1 Call path (`CLFaceTp::bnci_lface 0x180045c80`)
| step | what |
|---|---|
| load | `DatabaseRetrieve` -> ent (0x2938), op = ent+0x68, tool `ltool_rec` = op+0x4b8. Assert FaceTp.cpp 0x707 when rough (op+0x11c0) and finish (op+0x11d0) are both off. cc in control (op+0x568 1..3) with no retract: warning 0x14aa unless the op+0x1630.. conditions hold (not needed: refused) |
| geometry | `CFaceTpGeometry::GetAllGeometry 0x1801e8990` (6.3) |
| init | `CLFaceTp::InitVariables 0x1800445e0`: signs this+0x98 / +0xa0 (6.3), this[0x93] = `GetOpStockBoundary`, this+0xb0 = retract gcode (0xfffd = -3 when prm+0x40, else 0xfffb = -5) |
| rough | `GenerateRough 0x180204c50`: prm+0 off -> nothing; else `lwr_sof` (tool change), fmt+0x2940 = 1; corner off -> `RoughStrategy0 0x180204e60`, on -> RoughStrategy1..5 by op+0x1398 (NOT DECODED) |
| finish | `GenerateFinish 0x1802046b0`: prm+0x10 off -> nothing; finish feed override op+0x139a (op+0x310 = op+0x13a0, negated when op+0x13a8 = 'R'; op+0x32e = (op+0x13a8 == 'S')); spindle override op+0x13a9 (`wr_dwell_ss`); `lwr_sof` when rough is off; corner off -> `FinishStrategy0 0x180203090`, on -> FinishStrategy1..3 by op+0x1399 (NOT DECODED); overrides restored after |
| end | no pass written (this[0x92]) -> warning 0x1281; `SendLToolHome 0x180114f90`; `AddCtourFlagsLathe` |

Corner "on" (GenerateRough / GenerateFinish / MakeContour): op+0x1358 and not (op+0x135a == 0 and op+0x1360 < tol) and not
(op+0x135a == 1 and (op+0x1378 deg outside (tol, pi/2 - tol) rad or op+0x1388 < tol)). `MakeContour 0x1801ea1e0` builds the
corner contour (type 0: L, arc, L; type 1: angled line + optional radii op+0x1368 / op+0x1370), used only by the corner
strategies.

### 6.2 prm_lathe_face (op+0x11c0 = ent+0x1228)
NCI ids from `bnci_wr_lface_prm 0x1800c6550` (`[lface]`; +10000 = the MP names of formats/opparams/param_reference.tsv); lead
in / out by `FUN_1800c5560` (ids 11001..). Values: millturn op 1 / LATHE_INCH.mcam-defaults op 56 / LATHE_MM op 2.

| prm+ | type | id | meaning (MP name; use) | mt 1 | inch | mm |
|---|---|---|---|---|---|---|
| 0x00 | u8 | 10603 | rough on (GenerateRough) | 0 | 0 | 0 |
| 0x08 | f64 | 10604 | rough max stepover (RoughStrategy0) | 0.1 | 0.1 | 2 |
| 0x10 | u8 | 10606 | finish on (GenerateFinish) | 1 | 1 | 1 |
| 0x18 | f64 | 10608 | finish stepover ("amount of each cut") | 0.1 | 0.01 | 0.25 |
| 0x20 | i16 | 10607 | finish passes | 1 | 1 | 1 |
| 0x28 | f64 | 10609 | stock to leave | 0 | 0 | 0 |
| 0x30 | f64 | 10614 | lead-in amount: pass start y += -this[0xa0] * it | 0.1 | 0.1 | 2 |
| 0x38 | f64 | 10612 | retract amount: after each pass, x -= this[0x98] * it | 0.1 | 0.1 | 2 |
| 0x40 | u8 | 10613 | retract rapid (1: gcode -3 = G0; 0: -5 = G1 at op+0x310) | 1 | 1 | 1 |
| 0x48 | f64 | 10601 | overcut: pass end y += this[0xa0] * it | 0 | 0 | 0 |
| 0x50 | u8 | 10615 | cut away from the centre line (= op+0x1210: swaps geom +0xb0 / +0xc0, the signs, the stock face) | 0 | 0 | 0 |
| 0x58 / 0xf8 | prm_lathe_ee_vec | 11001.. | lead in / out vectors: used only with op+0x888 (6.5) | (0,-0.1) / (0.1,0) | same | (0,-2) / (2,0) |

Op fields: op+0x88 face geometry source (2 = the op's points), op+0xb68 face from stock, op+0x888 entry / exit on, op+0x540
turret (= ltool_rec+0x88), op+0x568 / +0x56a / +0x56b compensation type / direction / `set_min_fil_angle` mode, op+0x310 feed
(neg = per rev), op+0x328 rpm, op+0x32e surface feed, op+0x292 (SendLToolHome: a `calc_lathe_ref_pt` move), op+0x720 view
origin, op+0x6d0 / +0x6d2 view (op_view, ent 0x738) and op+0x570 tool plane (ent 0x5d8).
`ltool_rec` (op+0x4b8; `LATHETOOLCLASS::Get_ltool_rec 0x18014f920`): +0 orientation (quadrant), +8 nose radius, +0x10 / +0x18
width / height, +0x20 / +0x28 angles (rad), +0x30 / +0x38 tool centre -> reference point (OutputOnePass), +0x40 / +0x48 front
edge, +0x50 / +0x58 back edge (`FUN_1801c20e0` / `FUN_1801c2290`, not read), +0x61 back edge defined, +0x88 turret.

### 6.3 Geometry and signs
- `GetAllGeometry`: op+0xb68 == 1 with a stock polygon, or op+0x88 != 2 -> `SetMaxMinPtsFromOp` / `GetFaceBoundaryFromStock`
  (BOUNDARYCLASS stock, `GetOpXStockLimits`; makes the two point entities): **NOT DECODED, refused**. Else `tp_get_all`: the op's
  two point associations (TP kind 1; millturn op 1: (1.007, 0.8365, 0) and (0.982, 0, 0), mode 'P'), minus op+0x720,
  `world_to_view(op+0x6d2)`: geom+0xa8 = the larger x, +0xb8 = the smaller, swapped when `GetOpStockFace` == 1.0; geom+0xb0 =
  the y of larger |y|, +0xc0 the other, swapped with op+0x1210. Then `MakeContour`.
- `GetOpStockFace 0x1801e9e10`: top = TopTurret (`LATHETOOLCLASS::TopTurret 0x18015cd80` = `is_turret_top(pclsLTool+0x761)`,
  mccore: value in {1, 3, 4}). top: op+0x56a == 0 -> (op+0x1210 ? 1 : -1), else (op+0x1210 ? -1 : 1); not top: op+0x56a != 0 ->
  (op+0x1210 ? 1 : -1), else (op+0x1210 ? -1 : 1). **pclsLTool's turret is taken as the op's op+0x540**: `SetActiveTurret`
  writes +0x761 (tool dialogs, `MakeFromMillTool` from tool +0x260); what loads the op's tool into pclsLTool before bnci_lface
  is NOT TRACED - **CORRELATED** (6.7a): millturn op 1 has op+0x540 = 1 (top) -> -1 -> the face at x 0.982 = the stored NCI Z.
- `InitVariables` signs: geom+0xc0 + geom+0xb0 <= 0: this+0x98 = op+0x56a == 0 ? (op+0x1210 ? -1 : 1) : (op+0x1210 ? 1 : -1),
  this+0xa0 = op+0x1210 ? -1 : 1; else this+0x98 = op+0x56a == 0 ? (op+0x1210 ? 1 : -1) : (op+0x1210 ? -1 : 1), this+0xa0 =
  op+0x1210 ? 1 : -1 (mt 1: -1 / -1).
- `GetToolEdgeComp 0x180044440` + `TestFrontBackEdge 0x180044a10` on P3 = (b8, b0), P4 = (b8, c0) give the front / back edge
  flags (orientation masks 0xb4 / 0x14a; ported literally); a flag adds ltool_rec+0x40 (front) / +0x50 (back) to the pass x and
  +0x48 / +0x58 to the end y. mt 1: both 0.

### 6.4 Passes
- Contour of one pass: rec 1 = (b8, b0), rec 2 = (b8, c0) (FinishStrategy0 / RoughStrategy0), + edge x. CompFinish
  0x180202f60 / CompRough 0x1802049d0 (offset): op+0x568 == 4 -> unchanged; else `CLToolComp::lthcc0 0x1800bc0b0` ->
  `LatheCutterComp0 0x1800b74e0` ('F'): coincident records deleted (one left: fails), `ccomp_pock_from_ctour(|r| + min(stock X,
  stock Z))` to side 'L' (op+0x56a 0) / 'R' (1), r = ltool_rec+8 (0 when op+0x568 == 1); **CORRELATED** (6.7a): ccomp_pock is not decoded -
  for the 2-record line the offset is the line moved to the left (L) / right (R) of its direction (millturn op 1: the line
  (0.982, 0.8365) -> (0.982, 0) moved +0.03125 in x: NCI Z 0.982 = 1.01325 - 0.03125). `ShiftCtourInfo` only when stock X !=
  stock Z (never: both = the offset). CompRough with op+0x56b and offset > tol: lthcc0(r 0, offset) then lthcc0(r, 0) - the
  same total for one line.
- Ends: rec 1 y += -this[0xa0] * r (twice when op+0x568 == 1), += -this[0xa0] * prm+0x30; rec n y += this[0xa0] * prm+0x48
  (+ the edge y).
- `FinishStrategy0`: k = 1..prm+0x20 at offset (n - k) * prm+0x18 + prm+0x28.
- `RoughStrategy0`: allowance A = prm+0x28 (+ prm+0x20 * prm+0x18 when finish is on); span = |b8 - a8| - A; span < -tol -> no
  rough pass; < tol -> 0; step = prm+8: span >= 0.9 step -> n = trunc(span / step), +1 when span - n step > tol, at least 1,
  passes of span / n; else one pass. Pass k at offset (n - k) * (span / n) + A.
- Stock clipping `GetStockStartEndHeight 0x180044240` returns 0 when op+0xb68 == 0 (nothing changes); the stock case is refused.

### 6.5 NCI written per pass
- `OutputOnePass 0x180044760`: the contour moved by -(ltool_rec+0x30, +0x38) when op+0x568 is computer / wear / reverse wear
  (`(cc & ~3) == 0 && cc != 1`), plus `world_to_view(op+0x720)`; `enter_contour 0x18003f7d0` (op+0x888 == 0: no vectors -
  `add_rapid_from_prev_pt`, then `wr_lin_move(gcode fmt+0x293e or 0)`: G0 to rec 1); `wr_lin_move(1, rec i, op+0x310, flags 1 for
  rec 2 / 2 for the last)` for i = 1..n (rec 1 again: shorter than tol, not written); `exit_contour 0x180040080` writes nothing
  without op+0x888. Then the retract: |prm+0x38| > tol -> `wr_lin_move(this+0xb0, (prev.x - this[0x98] * prm+0x38, prev.y),
  op+0x310)`.
- `CLNciFmt::wr_lin_move 0x1800c27c0`: not written when shorter than tol unless the last record is the tool change (fmt+0x292e in
  1000..1002); gcode 0 / -1 / -3 / -4 -> G0 (RapidFeedrate), others G1; gcode not 1 / -1, fmt+0x293c clear and both coordinates
  changing by tol or more -> two moves: via (prev.x, p.y) for -3 / -5, or when `GetPlungeDirection 0x1800bcb30` (opcode 0x42:
  stock face != -1 ? 3 : 2) is 2 and p.x <= prev.x / 3 and prev.x < p.x; else via (p.x, prev.y). `gr_lin_move 0x1800bf810`:
  coordinates within tol / 10 of the previous point's snap to it; shorter than tol not written (unless after the tool change).
- NCI point (`XY_to_lathe`, mccore, not decoded): measured on millturn op 1 (view Top, tool plane rows (0,1,0) (0,0,1) (1,0,0) at
  the origin, plane id 9 "LATHE UPPER LEFT 1"): NCI (X, Y, Z) = (y, 0, x) - the tool plane's rows applied to world (x, y, 0).
  X is the radius here (stock diameter 1.673: 0.8365 + lead-in 0.1 = X 0.9365). 2026-12-17: origins of the view and of the tool plane are
  accepted (formats/lathe_nci_records.md 1.1; TUTORIAL #1 ops 1 and 21, left and right spindle: the stock component by spindle); other plane rows refused.
- NOT DECODED, taken as measured (**CORRELATED**, 6.7a: the first move): the first entry's `add_rapid_from_prev_pt` home branch (fmt+0x2940 set by lwr_sof: home
  position `get_lhome_pos_sys`, `calc_lathe_ref_pt`, `add_rapid_pts`, `WriteHomePosPts`, components op+0xb3c) - millturn op 1
  writes nothing there (the G0 to rec 1 follows the tool change, whose first position is rec 1); fmt+0x293c (prev point = home)
  taken as never true for the later entries; `SendLToolHome`'s components branch (`ComponentsDefined` -> `WriteHomePosPts`) -
  millturn op 1 ends at the retract. The tool change / -2 / 20000 records (`lwr_sof`, `LATHETOOLCLASS::SetBNciInfo 0x180156570`)
  are not written here (moves only).

### 6.6 Port (viewer/lathe_face.c) and refusals
Generates for: exactly two face points, or op+0xb68 with a left-spindle stock (section 7.3, since L-6); op+0x568 0 or 4; op+0x888 0; corner off; op+0x32e 0;
no finish spindle override; finish feed override plain or 'R'; op+0x292 0; Top view at the origin and the measured tool plane;
the 2017 record (0x2938). Everything else refuses with a NOT DECODED / NOT PORTED message. Moves are world (Z, X, 0) with
CamParams.tplane = 5 (the same rows) so `cam_cli fileop --moves` / the app show them in the lathe XZ plane; the G1 feed = the
NCI value (negative = per rev). No arc filter / smoothing (BNCISection::PostProcess for lathe NOT DECODED). The app: Regenerate
(cui_dirty.c) takes it over like any stored op; its parameter dialog, edit-all, the tool manager's regeneration and the save
(mcam_opcode_for: no opcode, "type not exported yet") leave it alone / refuse; the LinuxCNC post refuses any lathe op (nc_post.c,
the `op_is_lathe` rule @1800c6060), stored or regenerated.

### 6.7 Oracle (tools/tests/lathe_face_test.sh)
- millturn.mcam_8 op 1 (the only stored Face): 3 moves G0 (X 0.9365, Z 0.982), G1 (X -0.03125, Z 0.982) F-0.012, G0 (X -0.03125,
  Z 1.082); ours the same 3 moves and kinds, max deviation 2.2e-15 (p95 the same).
- Self-consistency (record edits, NOT oracle matches): 3 finish passes of 0.01, rough on with 2 passes + finish, overcut / stock /
  lead-in / retract at feed, compensation off, no retract - the moves follow 6.4 / 6.5 as written out in the script.

### 6.7a CORRELATED (decision L-3: kept, matched to millturn op 1, NOT traced)
Three behaviours of the port rest on the one stored Face, not on traced code. They are marked CORRELATED at their code sites
in viewer/lathe_face.c and stay until traced or confirmed by more Face NCI.

| behaviour | port | what is not traced | trace next |
|---|---|---|---|
| face side (GetOpStockFace's TopTurret) | the op's own turret byte op+0x540 (ltool_rec+0x88) stands for pclsLTool+0x761 | what loads the op's tool into pclsLTool before bnci_lface | `FixLatheToolOrigin` (mccore, bnci_lface's first call) and the callers of `LATHETOOLCLASS::SetActiveTurret 0x180155790` |
| first move | straight G0 to the first pass start | the rapid from the home position add_rapid_from_prev_pt can write after lwr_sof (fmt+0x2940) | `CLNciFmt::add_rapid_from_prev_pt 0x1800bdc90` home branch: `get_lhome_pos_sys`, `add_rapid_pts`, `TOOLPATHOPCLASS::WriteHomePosPts` |
| compensation of the face line | the 2-record line moved sideways by the distance, to the left ('L') / right ('R') of its direction, ends not extended | mccore `ccomp_pock` (the pocket offset ccomp_pock_from_ctour calls) | `ccomp_pock` (mccore, after `ctour_to_pock_bound` in `ccomp_pock_from_ctour 0x1805d5e50`) |

### 6.8 NOT DECODED (Face)
- (The face from the stock: decoded and ported since, section 7.)
- Corner strategies (RoughStrategy1..5 0x180205430.., FinishStrategy1..3, `CompToolCenterRad 0x180044060`, MakeContour use),
  entry / exit vectors (`rotate_tp_vec`, `calc_arc_pts`, `calc_manual_ee_vector`, `CalcEEPoints`), cc in control / wear codes,
  `feedrate_from_surface_finish`, the spindle override record, the home / reference-point moves (6.5), `XY_to_lathe` for other
  planes, `ccomp_pock` beyond a single line, the parameter pages (CLFaceProp), the lathe NCI records and a lathe post.

## 7 New Lathe Face: what Mastercam does (L-6 stage 1, 2026-11-16)
Status: DECODE (7.1-7.5) + engine PORT (7.6: face from the stock, the lathe stock, a new op from the defaults record through
cam_cli). No UI (stage 2). Sources: `work/lathe/dump/mclathe_all.c` (mclathe.dll), `work/lathe/mdef/mdef_all.c` (mcmachinedef.dll,
every function: DumpDecomp of `~/mastercam-re/ghidra_mdef`, -readOnly), `decomp/mccore_ops.c` (InitOperation), disassembly
`work/lathe/dump/fs0_dis.txt` / `rs0_dis.txt` (FinishStrategy0 / RoughStrategy0). Record offset = op offset + 0x68.

### 7.1 The command: a new Face op
- `lathe_face 0x1801a3290` (the ribbon / menu command): `IsLatheOpSupported(1, 0x42)`, `MtJobSetupComplete(1)`,
  `CheckInsertInLockedGroup`; `newOp = 1`; `init_operation(op, 0x42, 1, ok)` (mccore InitOperation); `lathe_toolpaths_start(op id)`;
  `FUN_180045f90` = CLFaceTp ctor + `CLFaceTp::lface 0x180046000` -> `edit_lathe_operation` (the dialog, 7.4) -> on OK
  `UpdateListAndDB` + `bnci_section` (the NCI: `bnci_lface`, section 6); cancel / failure -> `DeleteListAndDB`. **No chaining**: the
  face geometry is the stock (op +0xb68 "Use stock") or two picked points (op +0x88 = 2, "Select points").
- InitOperation (decomp/mccore_ops.c): memset 0x28d0, `set_op_prm_defaults`; with an empty op list (or "read defaults")
  `default_ops_get(0x42, op, group)` = the first Face of the machine group's defaults file (the lathe control's OpDfltsFile;
  lathe.mcam_8 names `%MCAMDIR%LATHE\OPS\LATHE_INCH.defaults-9` = `shared Mcam2017/lathe/Ops/LATHE_INCH.mcam-defaults`, op 56;
  LATHE_MM op 2); else `list_op_get_prev` (the newest op of the same opcode in the active machine, kept when config 17028 "Get
  defaults from previous operation?" = y; contour_3d_tabcutoff.md) - its lathe branch NOT DECODED. Lathe-only steps:
  `FUN_1800b6f00(0, &previous_op_idn)`, `reset_lathe_op_prm_defaults 0x1801d3170` (op +0xb70 / +0xb78 = group +0x1698 / +0x16a0,
  op +0xb3c = op +0xb3a = 1; for 0x42 op +0x1218..+0x1357 (the entry / exit vectors) := mclathe .data 0x1804b3550, 0x140 bytes),
  `AddWCSOriginToPt3D(op +0x870)`, the active planes (`InitOperationViewsToActivePlanes`); `op_is_no_refpt` clears the reference
  points. `lathe_toolpaths_start 0x18019fe10`: `LATHEPROJECTCLASS::GetPrvOpBdrys(op id)` (the stock the op sees, 7.2),
  `set_prev_tool_info`, `BackupComponents`.
- The defaults record (LATHE_INCH op 56, measured): op +0xb68 = 1 (Use stock), op +0x88 = 2, no points, Finish Z op +0x13b8 = 0,
  finish on (1 pass of 0.01), rough off, its own tool T5 (ltool_rec r 0.03125, reference point (0.03125, 0.113379)), turret 1, the
  planes of millturn op 1 (Top view, the lathe tool plane; plane id 54 in the defaults file).

### 7.2 The lathe stock (machine group components, LBDRY records)
- **Part file**: the machine group record (op_group, mcam_grp.h) holds six component boundary ids at +0x16ac, +0x16b4, +0x16bc,
  +0x16c4, +0x16cc, +0x16d4 (stride 8; `LATHEPROJECTCLASS::GetComponentsFromDb 0x18010d120` local_78[0..5]); each names an LBDRY_ID
  record (ASSOC subtype 10) by ent id. lathe.mcam_8 group 1 (+0x19e8 = 1): 75 / 76 (left / right stock: 4-line rectangles), 77 / 78
  (left / right chuck); millturn.mcam_8 group 2: 1816 (left stock), 1817 (left chuck). k0 / k1 = the left / right stock:
  `StockDefined 0x1801114c0` = PolygonDefined(0 / 2) and GetFrom_lbdry's stock rule (index 0 -> LeftSpindle, 2 -> RightSpindle); the
  index table `bCompBdrys` itself (mcmachinedef .bss, set at run time; its initialiser was not found) is read from those as {0, 2,
  ..}, with `local_60` = {1, 3, 5, 7, 9, 11} the mirror indices. k2 / k3 = the chucks (record shapes); k4 / k5 empty here.
- **Every lathe op keeps its own copies** at op +0xb40, +0xb44, +0xb48, +0xb4c, +0xb50, +0xb84 (GetComponentsFromDb from an op): the
  stock AFTER the op (measured: millturn op 1 Face 2120 = the group's 1816 with the face moved from Z 1.007 to 0.982; lathe.mcam_8
  op 1 / op 2 Rough: 170 / 174 = the turned profiles). The LBDRY header's +8 = the owner op id (0x7fffffff = the group).
- `lathe_bdry` (LBDRY ent +0x68; `BOUNDARYCLASS::GetFrom_lbdry 0x1800346d0`): +0 i32 entity count, +4 u8 boundary index (0 / 2),
  +5 u8 valid, +8 i32 owner op, +0x28 f64 1000, +0x90 the entities (`tp_ent`, 0x78 each: +0 i32 type 2 line / 4 arc, +0x10 p_3d start,
  +0x28 p_3d end; arcs (a_3d): +0x40 centre, +0x58 radius, +0x60 start angle, +0x68 sweep (rad), view +0x70 = 1). x = lathe Z, y =
  lathe X (radius), times 1000: GetComponentsFromDb scales polygon k into k + 0x1b by 1 / MathScale (`Scale 0x18003b060`,
  `ScaleBdryEnt 0x180046c20`; MathScale = BOUNDARYCLASS +0x18 = 1000, `InitTolerances 0x180037620`) and mirrors it (about y = 0) into
  its mirror index + 0x1b. So **polygon 0x1b = the left stock, 0x1c its mirror, 0x1d / 0x1e the right stock**.
- **Which stock a new op sees** (`GetPrvOpBdrys 0x18010dc40` -> `GetPrvOpBdrysOpIdn 0x18010deb0`): the active lathe group's ops
  (GetOpsInGroup) from the last to the first; after the op itself (a new op is already in the list, at its insert place) the first
  op with lathe boundaries (`OpHasLatheBoundaries 0x18010f890`: op +0xb40 / +0xb44) -> its stored copies; a Stock Model op with lathe
  stock goes to a second slot (`IsStockModelOpWithLatheStock`); none -> the group's (0x7fffffff). lathe.mcam_8: a new Face after op 2
  faces op 2's stock 174. `GetCurOpBdrys 0x18010d770` (error_return, edit_lathe_operation) does the same from the insert location.
- `GetOpStockBoundary 0x1801e9d60`: `OpActiveSpindle(op)` (mcmachinedef 0x1800f7b50: the axis combination op +0x11bc -> its part
  group's ActiveSpindle; the machine definition NOT DECODED) 0 -> YStatus(0x1b) with TopTurret: top -> 0x1b + (status != 1), bottom
  -> 0x1b + (status != -1); 1 -> the same on 0x1d; `PolygonDefined` 0 -> 0xff (no stock).
- BOUNDARYCLASS queries (mcmachinedef): `MinX 0x180039150` / `MaxX 0x180038cf0` / `MinY` / `MaxY` (raw: last argument 1) = the extents
  `SetExtents 0x18003b710` keeps (BdryEntMinX / MinY / MaxX / MaxY over the entities; arcs through break_arc_3d); `YStatus
  0x18003d790` (the entities' min / max y, each beyond tol votes its sign; mixed -> 0); `GetMaxY 0x180034fb0` / `GetMinY 0x180035db0`
  (bdry, x1, x2, limit, out, raw): the greatest (least) y below (above) the limit of the boundary's intersections with the vertical
  lines x = x1 and x = x2 (`IntersectLine 0x180037730` -> `IntersectLineBdry 0x180045e80`, the line from MinY - 1 to MaxY + 1; only
  x1 when |x1 - x2| <= tol), plus (two lines only) each entity's max (min) y point (`BdryEntMaxYPt 0x180040110` / `BdryEntMinYPt
  0x180040750`: a line's end with the greater (lesser) y, the second end on a tie; an arc's break_arc_3d point) with x in [x1, x2].

### 7.3 Face from the stock (`CFaceTpGeometry`, op +0xb68 = 1)
- `GetAllGeometry 0x1801e8990`: op +0xb68 == 1 and GetOpStockBoundary != 0xff -> `SetMaxMinPtsFromOp`, `GetFaceBoundaryFromStock(op,
  1, 1)` (it rewrites the op's two point entities), re-read; op +0x88 != 2 -> the same pair again (it returns at once when op +0xb68
  is 0); then the point path of 6.3. No stock and no points: the FaceGeometry.cpp 0x4ff assert (fails).
- `GetOpXStockLimits 0x1801e9e70` (polygon 0x1b..0x1e): stock face (GetOpStockFace) 1 -> [MinX, MaxX - 0.002], else [MinX + 0.002,
  MaxX] (0.002 in either unit); no polygon -> (-1e30, 1e30).
- `SetMaxMinPtsFromOp 0x1801eac20` (geom +0x88 / +0x90 / +0x98 / +0xa0; the ctor 0x1801e8450 sets +0x88 = +0x90 = 0, +0x98 = +0xa0 =
  1e30): with fewer than 2 op points, +0x88 is kept when inside the limits, else the near end (op +0x56a 0: hi) / the far end (1: lo);
  +0x98 = hi (0x1b / 0x1c; 0x1d / 0x1e: lo); +0x90 / +0xa0 = MinY / MaxY (0x1b, 0x1d) or MaxY / MinY. With points: +0x88 = the
  smaller x (stock face -1) / the larger (1), +0x98 the other; +0x90 = the y of smaller |y|, +0xa0 the other. Then +0x88 clamped.
- `GetFaceBoundaryFromStock 0x1801e9410` (op, param_2, param_3): param_2 and op +0xb68 == 0 -> return. op +0xb68 = 0 (copy); no
  polygon -> with param_2 and op points: op +0x88 = +0xd4 = 2, the points kept; else fail. param_3 0 -> +0x88 clamped to the limits;
  1 -> SetMaxMinPtsFromOp. +0x98 = MaxX (stock face -1) / MinX (1). Over [min, max] of (+0x88, +0x98): top turret -> +0xa0 =
  GetMaxY(.., 1e30), +0x90 = GetMinY(.., -1e30); bottom -> the other way. Points A = (+0x88, +0x90), B = (+0x98, +0xa0) ->
  view_to_world(op +0x6d2) + op +0x720; when they differ from the op's (`GetFaceTpPoints`, `FaceTpPointsEqual`): `DeleteOpPts`, two
  new point entities (`create_point_ent`, `init_tp_ent(.., 1, 1, 'P', ..)`, `store_ent_assoc`); op +0xb68 = 1, op +0x88 = +0xd4 = 2
  (op +0x94 set when replaced), `UpdateListAndDB`. So the face runs at x = +0x88 (the finish Z) from the stock's outer y to its
  inner y there; +0x98 = the stock face (rough passes span the two).
- **Stock clipping per pass** (`GetStockStartEndHeight 0x180044240`, from FinishStrategy0 / RoughStrategy0): op +0xb68 on; YStatus of
  this[0x93] 1 -> start = GetMaxY, end = GetMinY over [x, xprev] (swapped with cut away from the centre, prm +0x50); -1 -> the other
  way; 0 -> nothing; start not found -> no change. The pass's first / last record y += (start - rec1.y) / (end - recn.y), after
  CompFinish / CompRough, with the lead-in / overcut terms of 6.4. Probe x: finish `((n - k) * step + prm+0x28 - tol) * -this[0x98] +
  rec1.x`; rough `((n - k) * step - tol + prm+0x28) * -this[0x98] + rec1.x` (the finish allowance NOT included); xprev = the previous
  pass's probe x, the first pass's own for the first - from the disassembly (XMM10 / XMM12 reloaded after each call at 0x1802032b6 /
  0x180205183; the decompiler merged that register with the y delta).
- NOT TRACED (taken as the geometric result within tol, lathe_stock.c): mccore `ln_ln_ints2` / `line_arc_ints` / `AddIntPt` (the
  intersections) and `break_arc_3d` (an arc's ends + quadrant points). CORRELATED (not traced): OpActiveSpindle taken as 0 (left) -
  millturn op 1's own stock copy (2120) is component k0 with its face moved; the TopTurret of pclsLTool = op +0x540 (6.7a).

### 7.4 Face dialog (decode only; control -> field table: formats/face_dialog_fields.tsv)
Source: `work/lathe/dump/mclathe_all.c` (mclathe.dll), templates `exports/mclatheres_dialogs.tsv`, strings
`tools/pe_strings.py mclatheres.dll`. op +X = record +X+0x68.

**Sheet.** `edit_lathe_operation 0x1801c7480` builds a `CLTpSheet` (1801e13b0). For opcode 0x42 the tool page template is
`toolpg_IDD` 0xf47 = **3911** "Tool parameters" (0x193a = 6458 when `GetProdEnableBits() & 0x100`, the Mill-Turn product;
edit_lathe_operation switch). `CLTpSheet::InitTabPages 0x1801e4170`: pages in order (1) the tool page (`CLToolProp
0x1801a62d0`, tab title string 0x82d = 2093 "Toolpath parameters"; `CLToolPropMt` in Mill-Turn), (2) `CLFaceProp
0x180041170` = template 0x14f1 = **5361** "Face Parameters"; the sheet opens on the Face page when op+0xf4 == 1, else on
the tool page. No other pages (coolant, planes, reference points, misc values, canned text are buttons of the tool page).
For a new op (`newOp`) the sheet ends with `UpdateCtrlData(true)`.

**Face page controls** (`CLFaceProp::DoDataExchange 0x180041810`, `OnInitDialog 0x1800426d0`, `MapToOp 0x180042070`; edit
values are the MCReal / MCInt member +0xc00 / +0xbf8): Entry amount 795 -> op+0x11f0; Rough stepover check 809 -> op+0x11c0,
edit 787 -> op+0x11c8; Finish stepover check 811 -> op+0x11d0, edit 796 -> op+0x11d8, Max finish passes 793 -> op+0x11e0
(i16, 1..32000, < 1 forced 1); Overcut 800 -> op+0x1208; Retract 802 -> op+0x11f8; Rapid retract 929 -> op+0x1200; Stock to
leave 790 -> op+0x11e8; Cut away from center line 1018 -> op+0x1210; Comp type combo 852 -> op+0x568 (init: 0..3 kept, other
-> 4); Comp direction combo 846 (788 Left / 791 Right) -> op+0x56a; Roll cutter combo 908 (813 None / 814 Sharp / 815 All) ->
op+0x56b (init min(v, 2)); Lead In/Out check 816 -> op+0x888 (button 820 -> dialog 2425); Filter check 1413 -> op+0x2d2
(button 1414); Corner check 5383 -> op+0x1358 (button 5368 -> CFaceCornerDlg). Edit minimums (MCReal init, OnInitDialog):
0 for the stepovers, retract and entry; -1e30 for stock to leave and overcut. Mutual rule (`OnRoughStepCb 0x180042d40` /
`OnFinishStepCb 0x1800425e0`): clearing one of rough / finish while the other is off turns the other on.

**Face geometry source.** Radios 1339 "Select points" (index 0) / 1340 "Use stock" (index 1) -> page+0x7f68 -> **op+0xb68 =
(index != 0)** (MapToOp, OnOK 0x180042c40). `SetRestCtrls 0x180043710` (called by OnSetActive and OnOK):
- new op (`newOp`), Z not yet edited (page+0x847c == 0) and `FindPartFace 0x180041ba0` finds a part face (machine group ->
  `MTPg3Params::GetPartFaceZ`, != 1e30; mill-turn machines from MC extensions only): Finish Z = wcsX_to_latheZ(face) when inside
  the edit range, op+0xb68 = 1;
- "Use stock" (1340) is enabled only when `CFaceTpGeometry::GetOpStockBoundary` != 0xff (a stock polygon 0x1b..0x1e exists);
  op+0xb68 == 0 with no op points and a stock polygon -> op+0xb68 = 1; no stock polygon -> op+0xb68 = 0;
- op+0xb68 1: Select Points (1338) off, Finish Z button 1343 and edit 1342 on, edit range = the op's stock X limits
  (`GetOpXStockLimits`) converted with wcsX_to_latheZ, +-tol, the value snapped to an end within 1e-7 and rounded to n_places.
**Finish Z** (edit 1342) = **op+0x13b8** (lathe Z in tool-plane coordinates, MapToOp); button 1343 (`OnSelectZPb 0x180042ea0`):
prompt string 6473 "Select finish Z position.", point_proc_2d, `XY_to_lathe(op+0x6d0, op+0x570)`, clamped into the range.
`InitZFinEd 0x180041d90`: SetMaxMinPtsFromOp + GetOpXStockLimits, value = wcsX_to_latheZ(geom+0x88) (or the given Z).
**OnOK 0x180042c40**: op+0xb68 from the radio, SetRestCtrls, MapToOp; when op+0xb68: geom+0x88 = latheZ_to_wcsX(Finish Z);
then `GetFaceBoundaryFromStock(op, PointsDefined, 0)` - param_3 0: geom+0x88 is clamped to GetOpXStockLimits (not reset by
SetMaxMinPtsFromOp) and the two face point entities are (re)made from the stock at that X (section 7.3). So the face of a
"Use stock" Face is **Finish Z (op+0x13b8)**, defaulting to the machine group's part face (new op) - the defaults records
hold 0 there (LATHE_INCH op 56, LATHE_MM op 2, millturn op 1: op+0x13b8 = 0.0, measured).
`FacePgPrm::UpdateCtrlData 0x1801b5d10` (runs on every tool change through CLTpSheet::UpdateCtrlData): new op with Z not
edited -> Finish Z := 1e30, `DeleteOpPts`, geom +0x88..+0xa0 := 1e30, InitZFinEd(op+0x13b8), SetRestCtrls.
`FacePgPrm::UpdateCutParams 0x1801b6750`: for tool types 0 / 3 / 50 / 53 (`CutParamToolType`, mask 0x24000000000009) the
insert's (`GTBINSERTCLASS` at LATHETOOLCLASS+0xad8) RghDOC -> op+0x11c8, FinDOC -> op+0x11d8, XOvercut -> op+0x1208, Retr ->
op+0x11f8 (unless the op is canned). `FacePgPrm::SetDefaultCC 0x1801b5460` (on a tool orientation change): comp direction
op+0x56a = (op+0x1210 != 0) for a right-hand tool on the top turret or a left-hand tool not on it, else (op+0x1210 == 0);
then `SetEEVectors(op+0x1218, op+0x1288)`.
(The comp type items and the Lead In/Out dialog: section 19.) NOT DECODED: the Filter and Corner sub-dialogs, `MTPg3Params::GetPartFaceZ` (mccore/mcmachinedef: which group field is the part face), SetEEVectors,
`ToolPrmBase::ToolOrientChanged`, the GTBINSERTCLASS DOC fields of the lathe tool records.

### 7.5 Lathe tools (decode only)
- **Tool page** `CLToolProp` (template 3911) on `CLToolPropBase` / `CLtlPgCmn` (page+0x2a980). The list (830) is the part's
  lathe tools from the tool system (`TlMgr::GetLatheTools`, `CLtlPgCmn::InitToolList 0x1801ac400` / FillListCtrl); with "Show
  library tools" (2229, page+0x22370) the group's lathe tool library is read too (`ToolLibrary(group)` ->
  `crib_list_ltool_list`, tools not in the part added with `list_ltl_add`). Lathe tools in the part: LTL_ID (assoc subtype 8,
  LATHETOOL 0xa48) records (lathe.mcam_8: 2, idn 90 / 120; millturn.mcam_8: 6) loaded through `TlMgr::Add(LATHETOOL)`
  (formats/mcam_write.md "How a tool gets into the part's TlMgr"). The library named in lathe.mcam_8 / millturn.mcam_8:
  `%MCAMDIR%Lathe\Tools\Lathe_Inch.tooldb` (file offset 0x711a9 / strings) = `shared Mcam2017/lathe/Tools/lathe_inch.tooldb`
  (SQLite: TlToolLathe 76 rows, TlToolLatheISO 76, TlToolLatheCustom 0, inserts in TlInsert* tables; lathe_mm.tooldb, plus
  legacy Lathe_Inch/MM .LIC / .LHC catalogs). The lathe tables are not read by viewer/toollib.c (formats/tooldb.md is mill only).
- **Default tool of a new Face** (`CLToolPropBase::OnInitDialog 0x180263a50` -> `CLtlPgCmn::InitLTool 0x1801abdc0`): newOp ->
  `FUN_1801c9700`: the last lathe op of the **same opcode (0x42)** before the new op in the op list; its tool (op+0x544 slot)
  is selected. None -> list row 0 (`this+0x2b724 = 0`, the first row in the list's sort order; GetSortOrder default NOT
  DECODED). Empty list -> no tool (fLToolDefined 0); what OK does then is NOT DECODED.
  `MapToDlg` -> `CLtlPgCmn::GetToolProperty 0x1801ab7f0` (only when newOp): `LATHETOOLCLASS::SetInfo(tool)` (pclsLTool),
  `SetLToolAngles`, **`Make_op_tool(op+0x2e0)`**, op+0x520 / +0x528 / +0x530 / +0x531 = pclsLTool +0xbc8 / +0xbd0 / +0xbd8 /
  +0xbd9; the axis combination from the tool (`AxisComboFromLatheToolInfo`), op+0x11bc = its id, `SetOpDefaultTplane`,
  active spindle / turret / mode / stream from the axis combination (mcmachinedef, NOT DECODED); op+0x868 == 2 -> home
  op+0x870 = `GetHomePos`. So the defaults record's embedded tool (LATHE_INCH op 56: T5) is replaced by the selected part tool.
- **`LATHETOOLCLASS::Make_op_tool 0x180152060`** (op_tool_info = op+0x2e0, 0x288 bytes, cleared except +0x268): +0 tool number
  (op+0x2e0), +4 tool type (op+0x2e4), +0x10 nose radius (= ltool +8; drills: dia / 2 or insert radius), +0x2c offset
  (op+0x30c), +0x30 fast feed (op+0x310, negated for 'R' per rev), +0x38 slow feed (op+0x318), +0x48 rpm (op+0x328, negated
  when not CCW), +0x4d CSS (op+0x32d), +0x50 coolant (op+0x330), +0x56 name (op+0x336, 0x78), +0x258 metric (op+0x538),
  +0x25c station (op+0x53c), +0x260 turret (**op+0x540**), +0x261 spindle (op+0x541), +0x264 slot (op+0x544), +0x270 = 0x100,
  +0x274 = active machine group id (op+0x554); **+0x1d8 ltool_rec (op+0x4b8)** = `Get_ltool_rec 0x18014f920` (orientation,
  corner radius, width, height, angles deg->rad from +0x818 / +0x820, tool centre) then `Rotate_ltool_rec` and
  `Xlate_t_center` (NOT DECODED: they set the ltool_rec +0x30.. reference point the engine uses).
- Tool page -> op on OK (`CLToolPropBase::MapToOp 0x1802624a0`, CLToolProp::MapToOp 0x1801a6de0): Make_op_tool again for the
  selected tool, then the edits: tool # 182 -> op+0x2e0, offset 188 -> op+0x30c, station 1417 -> op+0x53c, rpm 231 -> op+0x328
  (sign rules in the TSV), CSS radio -> op+0x32d, max rpm 237 -> op+0x548, feed 224 + units radio -> op+0x310 (in/rev
  negative) / op+0x32e (micro-in), Face finish feed 5190 / 5191 / radio -> op+0x139a / +0x13a0 / +0x13a8 ('R' or 'M'), finish
  spindle 5195 / 232 / radio -> op+0x13a9 / +0x13ac / +0x13b0, comment 260 -> op+6, home combo 1372 -> op+0x868, force tool
  change -> op+0x289, to batch -> op+0x291, stock update -> op+0xb3c, tool display -> op+0x930.
- NOT DECODED: LATHETOOL (0xa48) field layout / `LATHETOOLCLASS::SetInfo`, Rotate_ltool_rec / Xlate_t_center, the list sort
  order, `ToolLibrary(group)` field, "Select library tool..." and the tool-definition dialogs, axis-combination rules. (2026-12-16: the library, the sort
  and "Select library tool..." are decoded: lathe_tool_library.md.)

### 7.6 Port (stage 1, engine only) and checks
- `viewer/lathe_stock.c` (new): LBDRY -> polygon 0x1b (`ls_from_lbdry`: GetFrom_lbdry + Scale), extents, YStatus, GetMaxY / GetMinY,
  and `lathe_op_stock` (GetPrvOpBdrysOpIdn + GetComponentsFromDb component 0). `viewer/mcam_load.c` keeps the LBDRY records
  (`McamFile.lbdry`) and every group's component ids (`McamFile.lgrp`).
- `viewer/lathe_face.c`: GetAllGeometry's stock branch (SetMaxMinPtsFromOp, GetOpXStockLimits, GetFaceBoundaryFromStock: the bnci path
  and the Face page's OK path), GetStockStartEndHeight in both strategies; `LfIn.made` returns the two face points it made (for the
  save, stage 2). Refused: the bottom turret / mirrored polygon 0x1c, the right spindle, a stock arc shorter than tol (ScaleBdryEnt's
  min_arc_length rule), Stock Model ops with lathe stock, boundary entities other than lines / arcs.
- `viewer/cam2d.c gen_lathe_face`: a new op (no file op) = the lathe defaults Face record (`cam_lathe_default_record`, cam_fileop.c:
  shared lathe/Ops/LATHE_INCH|MM.mcam-defaults, or cam_cli `--lathe-defaults FILE`) + record patches; the stock of `lathe_op_stock`;
  the Face page's OK path with Finish Z = op +0x13b8 (latheZ_to_wcsX from the measured plane, 6.5: wcs x = Z). Refused: a part that
  already has a Face (InitOperation's previous-op copy; lathe branch not decoded). Kept from the record, NOT as Mastercam (stage 2):
  the tool (Mastercam: Make_op_tool from the part's lathe tool, 7.5), the planes (Mastercam: the active planes), the bytes of
  reset_lathe_op_prm_defaults (7.1), the default Finish Z (Mastercam: FacePgPrm::UpdateCtrlData sets 1e30 for a new op, then
  InitZFinEd; FindPartFace only on Mill-Turn machines - the value the page shows on a plain lathe is NOT DECODED; the record's 0 is used).
- cam_cli: `cam_cli PART lface - [--lathe-defaults FILE] [--rec OFF=TYPE:VALUE ..] --moves OUT` makes a new Face in the active lathe
  group; `cam_cli PART fileop ID [--rp ..]` regenerates a stored one (op +0xb68 now from the stock).
- Checks (tools/tests/lathe_face_test.sh): **SELF-CONSISTENCY, not Mastercam oracles** - no Face-from-stock NCI exists here.
  millturn op 1 with op +0xb68 = 1 gives its stored NCI again (the stock rebuilds the op's own two points: max dev as section 6.7);
  a new Face in lathe.mcam_8 (stock 174 after op 2): G0 X0.95066 Z0 / G1 X0.38662 Z0 / G0 X0.38662 Z0.1 (the face at Z 0 from X
  0.93276 down to the 0.5 bore, in T5's reference point); Finish Z -0.25 + rough on: 3 rough passes of 0.08 + the finish, each start
  X on op 2's 0.647 slope. Refusals: a new Face in millturn (an earlier Face exists), a bottom-turret tool. The Mastercam-made
  reference to ask for: formats/windows_checklist.md 7.
- Stage 2 (UI): the Lathe toolpaths > Face command (7.1: no chaining; the active machine group must be a lathe group), the two-page
  dialog (tool page 3911, Face page 5361; control -> field map formats/face_dialog_fields.tsv, 51 rows), the lathe tool list (LTL_ID
  records, Lathe_Inch.tooldb TlToolLathe) and Make_op_tool, saving the new op with its two point entities (`LfIn.made`) and its own
  stock copies (op +0xb40.., the stock after the op: written since 2026-12-17, 19.9).

## 8 New Lathe Face: the UI path (L-6 stage 2, L-8, 2026-11-16)
Status: PORT (the menu / ribbon command, the two-page dialog, the tool pick, the planes, Finish Z, the save) - SELF-CONSISTENCY,
no Mastercam-made new Face to compare with (windows_checklist.md 7). Code: viewer/lathe_newop.c (the record), viewer/lathe_tool.c
(Make_op_tool), viewer/lathe_axis.c (axis combination + default Tplane), viewer/core_ui/cui_lface.c (command + dialog),
viewer-qt/src/lfacedlg.cpp (Qt sheet), cam2d.c gen_lathe_face (`CamParams.lf_new`), mcam_saveops.c (the save).

### 8.1 The command
- Toolpaths manager MENU 780 (opmanres) position 1 "Lathe toolpaths" = Rough 3676 .. Face 3680 .. C Axis (pe_menus.py); OnRclick
  greys the popup unless the arrow's machine group type (+0x19e8) is 1 (lathe) (opmanager_menu.md 2). Face 3680 -> FT
  `lathe_face` (decomp/opman_create_map.tsv) = mclathe `lathe_face 0x1801a3290`; the Turning ribbon tab's General gallery "Face"
  is the same command (cmd_labels.tsv `lathe_face` "Create Lathe Face Toolpath..."). Here: Face and (since 2026-11-28, sections 12 / 13)
  Finish and Rough enabled on a lathe group; the other lathe items greyed (not made here); Mill-Turn groups (type 6, menu 1119) refused.
- Refused at the command (lfn_can_start): [until 2026-11-28: an earlier Face - now InitOperation's copy branch, section 12.2]; machine
  group +0x11c0 != 0 (ToolPrmBase::CutParamToolType 0x1801b3450 -> FacePgPrm::UpdateCutParams 0x1801b6750 takes the insert's
  GTBINSERTCLASS RghDOC / FinDOC / XOvercut / Retr = this +0x998 block: NOT DECODED); no lathe defaults file.

### 8.2 The record (lfn_build)
InitOperation(0x42): the defaults file's Face (default_ops_get), op +6 cleared (L-7); the defaults file's lathe stock ids op
+0xb40..+0xb50 / +0xb84 cleared (they name LBDRY records of the defaults file); `reset_lathe_op_prm_defaults 0x1801d3170`: op
+0xb70 / +0xb78 = group +0x1698 / +0x16a0, op +0xb3a = op +0xb3c = 1, op +0x1218..+0x1357 := the block
`init_lathe_op_prm_defaults 0x1801d2630` fills at 0x1804b3550 (.bss, zero in the file; disassembly 0x1801d2ab5..0x1801d2b64):
+0x08 -0.1 in / -2.0 mm, +0x38 = 1, +0x58 'S', +0x60 0.02 / 0.5, +0xa0 0.1 / 2.0, +0xd8 = 1, +0xf8 'S', +0x100 0.02 / 0.5, the rest 0;
`op_is_no_refpt(0x42)` (mccore 0x1800c6970) false; `InitOperationViewsToActivePlanes 0x1802b8830` (Cplane +0x6d0, Tplane
+0x570, WCS +0x620 := the active planes, work offset -1); `AddWCSOriginToPt3D(op +0x870)`.

### 8.3 The tool page and the tool pick (CLtlPgCmn::GetToolProperty 0x1801ab7f0)
- List (InitToolList 0x1801ac400 / FillListCtrl 0x1801ab1a0): the part's LTL_ID tools of group 0 or the op's group (body
  +0x9dc), sorted by SortLItems 0x1801b0d20 case 0 (tool number * 10000 + offset); columns 721 Number "T%.2d%.2d", 722 Tool Name,
  723 Insert Info (4701 "R%s"), 724 Turret (4704 Top / 4705 Bottom); widths 56 / 135 / 62 / 44 (ReadToolPageDisplayInfo
  0x180177900 defaults, no registry key). No earlier Face -> row 0 (InitLTool 0x1801abdc0 / FUN_1801c9700).
- Make_op_tool (lathe_tool.c; oracle: lathe.mcam_8 ops 1 / 2 byte-identical 0x288 bytes, millturn ops 1 2 4 5 7 8 equal but
  for the tool page's later edits; tools/tests/lathe_tool_test.sh): SetOpAngles (with the B axis since 2026-12-03, 15.9.1), Get_ltool_rec,
  Rotate_ltool_rec, Xlate_t_center / GetXlateVector, every getter cited in lathe_tool.c.
- Slot changed -> `AxisComboFromLatheToolInfo 0x180066d60` (lathe_axis.c; the machine = ASSOC 22, combinations ASSOC 26 in the
  ASSOC 15 list, groups ASSOC 13 / params 21 / components 12): op +0x11bc; oracle 11 / 12 stored ops (lathe.mcam_8 ops 1 / 2:
  42 / 48; millturn op 3's drill differs - open); op +0x541 / +0x540 / +0x11b8 from the combination; no rotary 3 / 9 -> op
  +0x520 / +0x528 / +0x530 = 0; id changed -> `SetOpDefaultTplane 0x1801af890`: `PrevTurningOpSpindleReference 0x1802509c0`
  (the nearest earlier lathe op with the same combination: its Tplane id) else the combination's first ACT plane
  (`GetDefaultACTplaneId 0x1802b3ee0`, ACT list = the part planes whose matrix is the combination's AC matrix), `GetACTplanePtr
  0x1802b3e50` -> Plane::Convert into op +0x570. lathe.mcam_8: plane 9 "LATHE UPPER LEFT [TOP] 1" (= both stored ops').
- `FacePgPrm::UpdateCtrlData 0x1801b5d10`: OKToUpdate (op +0x531 == 0), ToolOrientChanged 0x1801b5960 (first call: changed) ->
  SetDefaultCC 0x1801b5460 (op +0x56a) + IntelliSetEEVector 0x1801b4860 (op +0x1218 / +0x1288).
- Tool page -> op (CLToolPropBase::MapToOp 0x1802624a0): tool # / offset / station / feed (|value|, in/rev = negative, micro-in =
  op +0x32e) / finish feed + units ('R' / 'M') / rpm (|value|, the sign Make_op_tool gave) / CSS / finish spindle / max spindle /
  force tool change / to batch / stock update / tool display / comment (op +6) - the bytes of formats/face_dialog_fields.tsv.

### 8.4 The Face page and Finish Z
- Made on its first activation (the sheet opens on the tool page): OnInitDialog 0x1800426d0 -> `InitZFinEd(1e30)` 0x180041d90 on
  a fresh CFaceTpGeometry (+0x88 = 0): SetMaxMinPtsFromOp keeps 0 inside GetOpXStockLimits, else the near / far end (op +0x56a);
  the value snapped to an end within 1e-7; the MCReal range = the limits +- tol (vfunc +0x348(value, min - tol, max + tol, places),
  disassembly 0x180041e09..0x180041fb0 - the decompile drops the value). `SetRestCtrls 0x180043710`: FindPartFace only for MC
  extension machines (FromMCExtensions = machine +0x1c8, InitFromMCExtensionsFile 0x180058790); "Use stock" enabled with a stock
  polygon. So the default Finish Z on lathe.mcam_8 = 0.0 (range -3.998 .. 0 for T0101).
- OK: lf_new 2 (the page was opened: CLFaceProp::OnOK -> GetFaceBoundaryFromStock(op, PointsDefined, 0) at Finish Z) / 1 (never
  opened: no OnOK, the bnci path GetAllGeometry). Point picks (Select Points 1338: GetFaceBoundary; Finish Z... 1343:
  point_proc_2d + XY_to_lathe) are refused with a NOT DECODED message; the sub-dialogs (Filter, Corner, Tool display, Stock update, Canned text,
  Library origin, Tool angle, Define home, Tool filter) and the home combo's texts are greyed. (Axis combination: 19.10. Lead In/Out, Coolant, Misc.
  Values, Ref. Points and the comp type work since 2026-12-17: 19.6.) ("Select library tool..." works since 2026-12-16.)
- Refused at OK (gen): the tool's combination on the right spindle (op +0x541 = 1: polygon 0x1d NOT PORTED), plus stage 1's.

### 8.5 The op made here (CamParams.lf_new, lf_slot; project lines `P lf_new` / `P lf_slot`)
The op's record = lfn_build(tool slot) + its planes + record patches (the dialog's bytes that differ from the tool pick's record);
the generator (cam2d.c gen_lathe_face) and the save rebuild it from those, so a project reopens to the same record.

### 8.6 The save (mcam_saveops.c)
The record as built (new op id / ent id / eptr / seq, the comment, OMsetOperationToMachine's +0x160..+0x168, dirty op +0x94, op
+0x11a8 = 0, op +0x88 = op +0xd4 = 2, op +0xb68 = 1, the base's groups), two point entities (create_point_ent) and two TP kind 1
records 'P' (init_tp_ent(.., 1, 1, 'P'), store_ent_assoc; name "unnamed drill point" as millturn op 1's - measured). No NCI (the
op is dirty, as every op saved here). The op's stock-after-op copies (written since 2026-12-17, 19.9; before: not: op +0xb40.. LBDRY records;
`LATHEPROJECTCLASS::UpdateOpStock 0x180112400` stores the BOUNDARYCLASS polygons 0 / 2 that the stock update computes - that
computation is not decoded); the save's note says so.

### 8.7 Checks (op_compare.sh scenes lface_*)
lface_new (menu, dialog dump, OK, moves, export .mcam, reopen, regenerate: same moves G0 X1.03279 Z0 / G1 X0.46875 Z0 / G0
X0.46875 Z0.1 with T0101), lface_project (project round trip), lface_edits (Finish Z -0.25 + rough 0.08; out-of-range Finish Z
and Select Points refused), lface_nopage (OK without the Face page: the bnci path, same moves), lface_rspindle (T0202's
combination 48 is on the right spindle: refused), lface_mill_grey (BRACKET4: the item greyed, the command refused).

### 8.8 Open questions (deviations to approve)
- "Show library tools" (2229): Mastercam's default is on (ReadToolPageDisplayInfo, no registry key) - the library's lathe tools
  (Lathe_Inch.tooldb TlToolLathe, not read here) would join the list and may tie with T0101 on the sort key (the tool system's
  "already in part" check vfunc +0x170 NOT DECODED). Here: part tools only, the check greyed. DONE 2026-12-16: lathe_tool_library.md 2.
- The stock-after-op copies (8.6): written since 2026-12-17 (19.9).
- Max spindle speed / ValidateSpindleSpeeds: DECODED and PORTED 2026-11-17 (L-12, section 9).

## 9 The tool page's machine checks: spindle speed clamp, the spindle-change check, feed limits (L-12, 2026-11-17)
Status: DECODED + PORTED for a new Lathe Face (viewer/lathe_axis.c la_lathe_rpm_limits / la_combo_spindle / la_machine_feed_limits,
viewer/lathe_newop.c lfn_build_st / lfn_machine_checks / lfn_repick_checks, core_ui/cui_lface.c). Sources: mclathe.dll
(work/lathe/dump/mclathe_all.c; vtables and CToolModWarning from the Ghidra project `lathe`), mcmachinedef.dll
(work/lathe/mdef/mdef_all.c). SELF-CONSISTENCY: no Mastercam-made new Face to compare with; lathe.mcam_8's two chucks give 0 ..
10000 rpm, so a plain new Face is unchanged (lface_new / lface_project / lface_edits / lface_nopage identical).

### 9.1 The machine's limits
- Spindle: `ToolPrmBase::GetSpeedMax(true, 1) 0x1801b36f0` = `CCNCMachine::MaxLatheSpindleRPM(cur_op, NULL) 0x18006b6c0` on
  `ToolPrmBase::Machine 0x1801b4b10` = OMgetActiveMachine; `GetSpeedMin(mode) 0x1801b3760`: mode 0 (CSS) 0, mode 1 (RPM)
  `MinLatheSpindleRPM(cur_op, NULL) 0x18006bb80`. The combination = `AxisCombinationFromID(op +0x11bc, 0) 0x180061250` (an id not
  in the machine -> its combination 0; no combination -> 0x7fffffff / 0). `CAxisCombination::PartComps 0x180017160` (the part
  list, CompListIsPart 0 then 1) -> `MaxLatheSpindleRPM(CObArray *) 0x18006b790`: the first chuck (component Type 0x6a) whose
  `CChuckComponent::MaxSpindleSpeed 0x180092a50` (UParams +4 = component body +0x4a4; UParams 0x180092f20 = Params +0x4a0) is not
  0x7fffffff, none -> 0x7fffffff; Min `0x18006bc40`: `MinSpindleSpeed 0x180092a80` (body +0x4a0), the first other than -1, none
  -> 0. No part list: `PartGroup 0x1800171b0` = GroupByClass(1) for an unmapped combination = NULL -> 0x7fffffff / 0
  (`0x18006b770` / `0x18006bc30`). lathe.mcam_8 / millturn.mcam_8: both chucks 0 .. 10000, every combination 0 .. 10000.
- Feed: `GetFeedMin / GetFeedMax(mode) 0x1801b3630 / 0x1801b3570` (IsMetric): mode 0 per rev `CCNCMachine::OpFeedPerRev
  0x180077520`, 1 per minute `OpFeedPerMin 0x180077500`, 2 -> 0 / 1e30. `OpFeedRates(metric) 0x180077550` = machine this +0x218
  (inch) / +600 (metric) = machine record body +0x140 / +0x180: +0 per-minute (min, max), +0x10 per-rev (min, max). Both parts:
  inch per minute 0.0001 .. 500, per rev 0.0001 .. 100; metric 0.001 .. 12500 / 0.001 .. 1000.

### 9.2 The checks
- `ToolPrmBase::ValidateSpindleSpeed(MCLong &, mode, max, reset, &changed) 0x1801b7a10`: ToolPgPrm +0x34 := max; value <
  GetSpeedMin(mode) -> the min; else value > max in mode 1 -> max; a change -> the field's font := the italic one (ToolPrmBase
  +0x48, made by `InitFonts 0x1801b3af0` with lfItalic 1) and changed; no change with reset -> the plain font (+0x38) if italic.
- `ToolPrmBase::ValidateFeedrate(MCReal &, mode, &changed) 0x1801b77a0`: outside [GetFeedMin, GetFeedMax] -> the bound (italic,
  changed), inside -> the plain font.
- `CLToolPropBase::ValidateSpindleSpeeds(force, reset, &changed) 0x180266830`: force or GetSpeedMax < max -> max := GetSpeedMax
  (field +0x1f9b8, italic font +0x2b780; the plain one +0x2b770), else with reset the plain font; then (opcode not 0xe0 / 0xe1)
  ValidateSpindleSpeed of the rpm (+0x1ec50, mode +0x22364 = (op +0x32d == 0)); case 0x3e / 0x42 / 0x44 / 0xd0 also the finish rpm
  (+0x28960, mode +0x28ad0 = (op +0x13b0 != 1)) - for Face even with "Finish spindle speed" off. `ValidateSpindleSpeeds()
  0x180266810` = (true, true).
- `CLToolPropBase::ValidateFeedrates 0x1802665e0`: the feed (+0x1d068, mode +0x22360: op +0x32e -> 2, else 1 for feed >= 0,
  0 below) and, case 0x42, the finish feed (+0x23ea8, mode +0x26e30 = the radio index; MapToDlg: op +0x13a8 != 'R').
- `CLToolPropBase::RunMachineDefChecks(reset) 0x180265a60`: nothing while page +0x2b790 is set (CLToolProp ctor .. the end of
  OnInitDialog) or re-entered (DAT_1804b641c); MapToOp, ValidateSpindleSpeeds(false, reset), ValidateFeedrates; a change ->
  UpdateData(FALSE) and, unless DAT_1804b641d, `FUN_1801af210` = CToolModWarning (`FUN_1801a9100`: MCDialog 0xccb = **3275**
  "Tool Settings Modified"; OnInitDialog `FUN_1801ad7a0` puts string **2424** (0x978) in static 503; DoDataExchange `FUN_1801aa3c0`:
  check 500 "Turn off warning for session..." -> dialog +0x1550 -> DAT_1804b641d).

### 9.3 When they run
- **Opening** (new op): CLToolProp ctor 0x1801a62d0: page combination +0x2b768 = AxisCombinationFromID(op +0x11bc, 0) (the
  defaults file's id; else AxisCombinationFromOpType), ToolPgPrm ctor: +0x34 = MaxLatheSpindleRPM. `CLTpSheet::InitTabPages
  0x1801e4170` ends with UpdateCtrlData(true) (before the pages exist). `CLToolPropBase::OnInitDialog 0x180263a50` -> MapToDlg
  (`CLToolProp::MapToDlg 0x1801a6dd0`): feed and (Face) finish feed clamped to their mode's limits, max = op +0x548, 0 or >
  GetSpeedMax -> GetSpeedMax (plain clamps, no font); GetToolProperty -> `CLtlPgCmn::GetToolProperty 0x1801ab7f0`: Make_op_tool;
  the tool's combination id != op +0x11bc -> op +0x11bc := it, ActiveSpindle(new) != ActiveSpindle(+0x2b768) -> ValidateSpindleSpeeds();
  +0x2b768 := new; ... `CLTpSheet::UpdateCtrlData 0x1801e61b0` -> list[0] = ToolPgPrm (`CLTpSheet::SpindleSpeed 0x1801e6150` calls
  list[0]'s vfunc +0x18 = ToolPgPrm::SpindleSpeed) -> `ToolPgPrm::UpdateCtrlData 0x1801b6320`: (+0x2928 EnableFeedRateLock off or
  +0x2929 "edited" off) -> vfunc +0x10 = `ToolPgPrm::UpdateToolFeedInfo 0x1801b76b0`: `GetToolFeedInfo 0x1801b37b0` (group +0x119c
  0: the tool's SpdlSpeed / CSS / GetFastFR = Make_op_tool's values) into the fields, ValidateSpindleSpeed(rpm, mode, +0x34, true),
  ValidateFeedrate(feed). MapToDlg's closing RunMachineDefChecks is a no-op (+0x2b790 still 1). So the rpm is checked against
  +0x34 = the max after the spindle check, or MaxLatheSpindleRPM of the defaults id's combination when there was none.
  lathe.mcam_8: the defaults id 3455 is not in the machine -> combination 42 (index 0, left spindle); T0101 -> 42: no check; T0202
  -> 48 (right spindle): forced, max 10000 shown in italics.
- **Another tool picked** (`OnClickToolbmpsLb 0x180263460`): GetToolProperty (the spindle check against the previous combination),
  UpdateToolFeedInfo, UpdateData(FALSE), SetFeedrateFromSS (thread only), ValidateFeedrates - no warning.
- **Edits**: every feed / speed handler ends with RunMachineDefChecks(true): OnKillfocusFeedrateEd 0x1802641c0, OnInRevRb /
  OnInMinRb / OnSurfaceFinishRb 0x180265470, OnFinishFeedCb 0x180263740 (when checked), OnFinishFeedEd 0x180263790,
  OnFinishFeedPerRevRb / PerMinRb / SurfaceFinishRb 0x180263820, OnKillfocusSpindleSpeedEd 0x180264260, OnCSSRb 0x1802632a0,
  OnRPMRb 0x180264980, OnFinishSSCb 0x180263880 (when checked), OnFinishSSEd 0x1802638d0, OnFinishCssRb / OnFinishRpmRb 0x180263850,
  OnKillfocusMaxSSEd 0x180264200 (also the list arrows ListUp / Down / Left / Right, not ported here).
- **OK**: `CLToolProp::OnOK 0x1801a7a10` = MapToOp only (no check): the record keeps what the fields hold.

### 9.4 Port
lfn_build_st: the opening sequence on the record (the record = the page's fields: rpm |op +0x328| with Make_op_tool's sign, max op
+0x548, feed |op +0x310| with MapToOp's sign rule, finish feed op +0x13a0, finish rpm op +0x13ac); lfn_repick_checks: the pick of
another row (max / finish fields kept from the dialog); lfn_machine_checks: RunMachineDefChecks after the controls above
(cui_lface.c runs_checks), the warning as a message box with string 2424. The italic fields: LfnSpeedSt.italic, shown by the Qt
sheet (italic font) and the dump (" (italic)"). lfn_can_start / lfn_build refuse a group +0x119c of 1 (9.5, 9.6).
Scenes: lface_rspindle (the max field italic after T0202), lface_mclamp (max 20000 -> 10000, RPM 15000 -> 10000, in/min 600 ->
500, finish rpm 12000 -> 10000, max 8000 -> rpm and finish rpm 8000; five warnings; OK, export, reopen, regenerate).

### 9.5 L-13 .. L-15 (2026-11-17)
- Feed calculation (group +0x119c, `GetToolFeedInfo 0x1801b37b0`), PORTED for 0 / 2 / 3: 2 From defaults = `set_op_prm_defaults` +
  `default_ops_get(opcode, op, group)` (the defaults file's op, InitOperation's source): rpm = its +0x328 as stored, RPM mode = (its
  +0x32d == 0), feed = |its +0x310|, per-minute mode = (its +0x310 >= 0); 3 User defined: feed = group +0x11a0, rpm = (long) group
  +0x11b0, RPM mode, the feed's mode not written (the field keeps MapToDlg's / the dialog's). The group values are the live ones
  (Group Properties' Tool Settings page, cui_grpprops.c F.grp_fs_mode / grp_feed / grp_rpm, for F.grp_id). Note: lathe.mcam_8's
  group holds +0x11a0 = 3600, +0x11b0 = 0.01 (as stored; the code reads +0x11a0 as the feed) - followed as read (L-16, the
  Mastercam-default rule). 1 From material: section 11.
- "Turn off warning for session..." PORTED: CToolModWarning's check box (DoDataExchange `FUN_1801aa3c0` DDX_Check 500 -> +0x1550,
  OK `FUN_1801adf00` = UpdateData(TRUE) + OnOK) -> DAT_1804b641d, a static never reset: no further warning in the session. Here
  cui_hooks.message_check (Qt: QMessageBox + QCheckBox; scripts: step `lfwarncheck:0|1`).
- EnableFeedRateLock DECODED + PORTED: mccore global (export `?EnableFeedRateLock@@3_NA` @ 0x181376eda) = config item 17027 "Lock
  Feedrates?" (ReadCfgFile setter `FUN_1801bac10` case 0x4283; default true in `FUN_1803bc8e0`; the config dialog `FUN_1801b14f0`;
  the user's mcamxm.config: y). ToolPgPrm ctor 0x1801b2320: +0x2928 = it, +0x2929 = (newOp == 0); +0x2929 = 1 in OnKillfocusFeedrateEd /
  OnFinishFeedEd / OnKillfocusSpindleSpeedEd / OnFinishSSEd / OnKillfocusPlungeFREd. ToolPgPrm::UpdateCtrlData skips
  UpdateToolFeedInfo when both are set: a re-pick keeps the edited rpm / feed (the spindle check then validates the kept rpm).
  Tests: MCAMUI_TEST_CFG17027 (ours) stands in for the file's value.
- The part closing with the sheet up (crash fixed): Mastercam's sheet is modal (`edit_lathe_operation 0x1801c7480`: a stack
  CLTpSheet run by MFC Ordinal_3916 = DoModal) so no part closes under it; here doc_clear_ops cancels it (lface_cancel, as its Cancel).
- Scenes: lface_fs_defaults, lface_fs_user, lface_warnoff, lface_lock, lface_nolock, lface_close.

### 9.6 NOT DECODED / NOT PORTED
- Group +0x119c = 1 From material: `LATHETOOLCLASS::CalcFeedSpeed 0x18014c540` - section 11; refused until ported.
- A mapped combination without a part list, a chuck max of -1: `CComponentGroup::MaxLatheSpindleRPM 0x1800a1370` /
  FindComponentsByType (the group's component tree) NOT DECODED, refused.
- The list arrow keys (ListUp / ListDown / ListLeft / ListRight: GetToolProperty + RunMachineDefChecks): no key handling here.
- MapToOp's rpm sign rules beyond Make_op_tool's CCW sign (OpActiveSpindle != the tool's spindle, |op +0x528| >= 90, op +0x2b3):
  kept as before (OpActiveSpindle not traced; with lathe.mcam_8's T0101 on combination 42 the extra rules would not apply).
- Mode 2's rpm as stored may be negative (the record keeps |rpm| with the tool's sign): not met in the defaults files here.

## 10 The stock update: a lathe op's stock-after copies (op +0xb40..) - DECODE STARTED (2026-11-17), nothing ported
What writes them: `LATHEPROJECTCLASS::SaveComponentsToDb(group, op id) 0x180110b60`: for the six component boundaries of
`bCompBdrys` (the BOUNDARYCLASS polygons; `PolygonDefined`), the op's old LBDRY record (get_lbdry_ent) is deleted, a new one made
by `BOUNDARYCLASS::FillInDbEnt` and stored (store_ent_assoc, sub 10); the ids go to op +0xb40 / +0xb44 / +0xb48 / +0xb4c / +0xb50 /
+0xb84 (0 where the polygon is not defined), op +0xb3b = 1 unless a stored record had its +0x67 set; UpdateListAndDB. With op id
0x7fffffff the same six go to the group's +0x16ac / +0x16b4 / +0x16bc / +0x16c4 / +0x16cc / +0x16d4 (the group stock, 7.2).
`UpdateOpStock 0x180112400` writes polygons 0 / 2 into op +0xb40 / +0xb44 of every lathe op of a group. Callers inside mclathe:
only the Mill-Turn misc ops (`MtChuckPrm::MakeOperation 0x18021f150`, `MtPointPrm::MakeOperation 0x18023c610`, `FUN_180240a40`)
and ValidFlagSetupComponents (group stock); the import name `?SaveComponentsToDb@LATHEPROJECTCLASS` is in mccore.dll,
mastercam.dll and mcmachinedef.dll - the call after a lathe toolpath is made is in one of them: NOT TRACED (next).
What computes the polygons (per NCI move, while the toolpath is written, only with op +0xb3c "Stock update" on):
`update_lathe_boundaries 0x1800c1870` -> `CLNciFmt::update_boundaries_linear 0x1800c14d0` / `_arc 0x1800c1280` /
`CLPointTp::update_boundaries_point 0x18010aa80`: (components defined, op +0xb3c) a rapid's start moved 0.001 in / 0.05 mm
along the move; `TOOLPATHOPCLASS::BackupGrComponents 0x1801d7800`, `ToolDiffRapid 0x1801e0bf0` / `ToolDiffLin 0x1801e0300` /
`ToolDiffArc 0x1801e0220` -> `ToolDiffLinArc 0x1801e03a0`: the tool's boundary (polygon 0xc top / 0xd bottom turret) translated to
the move start into 0x12, `BOUNDARYCLASS::Stretch` (line) / `ArcStretch` (arc) along the move into 0x13, CopyGeo 0x13 -> 0x14;
for each stock boundary of `bCompBdrys2`: `StartBdryAtXYLimit`, `DiffB1B2(stock, 0x13)` (the stock minus the swept tool),
`B2CutB1` (a crash: `PostToolCrashPrompt 0x1801ddd60`). The polygon engine is mcmachinedef.dll's BOUNDARYCLASS
(work/lathe/mdef/mdef_all.c: DiffB1B2 0x180032460 282 lines + FUN_180153d00 / FUN_180157090 / FUN_180157a10 (383) / FUN_180158b70..;
Stretch 0x18003c960 + FUN_180155ea0 / FUN_180156090; ArcStretch 0x18002f150 + FUN_180155070 (600) / FUN_180155f80; StartBdryAtXYLimit
0x18003c4e0; Translate 0x18003d080; YStatus 0x18003d790; MathScale = 1000) - a few thousand lines, arcs included.
Oracle: lathe.mcam_8 op 2's stored stock copy (LBDRY 174, Z -4 .. 0) after ops 1 / 2 from the group stock; millturn.mcam_8's ops.
Next: (1) the mccore / mastercam caller of SaveComponentsToDb after a lathe toolpath (and whether the BOUNDARYCLASS polygons it
saves are the ones ToolDiffLinArc left); (2) where polygons 0xc / 0xd (the tool's boundary, holder included?) are built from
LATHETOOLCLASS; (3) BOUNDARYCLASS::DiffB1B2 and its helpers, Stretch / ArcStretch; (4) port + check against LBDRY 174.

## 11 Feed calculation "From material" (group +0x119c = 1, L-13) - DECODED except the part material's record layout; NOT PORTED (refused)
`GetToolFeedInfo 0x1801b37b0` mode 1: `LATHETOOLCLASS::CalcFeedSpeed 0x18014c540(opcode, group +0x11d0 material name, group id)` changes
the picked tool (pclsLTool), then the mode-0 reads (SpdlSpeed(IsMetric), CSS, GetFastFR(IsMetric)).
- **Material** (loop while not found): `TpMatList::MaterialByName` of the group's name upper-cased (CString MakeUpper); the part's
  list = its ASSOC sub 4 records (store_ent_assoc(.., 4, ..) in get_setup_matl; now loaded into McamFile.mdrec); the compare
  `IndexByName 0x1808fa5f0` = MFC120 ordinal 2863 = a tail call of MSVCR120 `_mbsicmp` (mfc120.dll export RVA 0x37440, IAT
  0x2aad88): case-insensitive. Not found -> mccore `get_setup_matl 0x1800d35b0` (GetProdEnableBits() & 6 -> none; the group's
  name, "NONE" / empty -> the material picker mlib_select (UI); in the part list -> it; else `import_matl_ent 0x1800704b0` ->
  `import_ent(name, 4, MatlLibrary(group), ..)`: the library's material records of sub 4 with selection bit 1 whose name
  `_stricmp`-matches (FUN_180067b50), stored into the part; else mlib_select), then MaterialByName again. None -> group +0x119c := 0
  (written to the group) and the tool is left as it is (mode 0 values). The group's material name := the found one's.
- **Tool fields** (LATHETOOL body = LATHETOOLCLASS this + 8): rpm +0x7e8 (SetSpdlSpeed 0x18015a890: metric tool with CSS -> / 0.3048,
  dRound, kept if >= 0), CSS flag +0x7ec (SetCSS 0x1801570a0), fast feed +0x788 / 'R' +0x790 (SetFastFR 0x180157880: metric tool ->
  / 25.4), Metric +0x808, PctMatlCSS +0x7f0, PctMatlFdRev +0x7f8; insert MatlIndex = INSERTCLASS +0x144 (0x1801529c0, > 5 -> 0) =
  body +0x1e4 (INSERTCLASS at this +0xb0, lathe_tool.c B_INS convention).
- **Formula** (material struct offsets, 0x3a0 layout): metric material = +0xc8 != 0; tool type t (ToolType(1, 0)); insert index i:
  t 1 thread: flag +0x2d0+i -> pct = +0x2e0+8i, feed pct 100; t 4 drill: flag +0x2d6+i -> +0x340+8i, feed pct +0x370+8i (not for drill
  types 7 / 8); other: flag +0x2d0+i -> speed pct +0x2e0+8i, feed pct +0x310+8i; flag off -> 100 / 100. Per opcode: Face 0x42 / 0xcc /
  0xcd: css% = +0x250, feed% = +0x2a0; rough 0x3c / 0xca / 0xcb / 0xd2: +0x248 and (type 3: +0x288, slow% +0x290; else +0x270, slow%
  +0x278); groove 0x3e / 0x43 / 0x44 / 0xd0 / 0xd1 / 0xd4: +0x258, +0x2a8; thread 0x3f: +0x260; drill 0x40: +0x240 and per drill
  type +0x2b8 / +0x2c8 / +0x2c0 / 1 / +0x2b0; default: +0x250 and (type 3 / '5': +0x298, else +0x280). Not drill-RPM: SetCSS,
  css = +0x238 * speed%/100 * css%/100 * PctMatlCSS/100 -> metric material, inch tool: / 0.3048; inch material, metric tool: *
  0.3048; (long) -> SetSpdlSpeed. Feed = +0x268 * feed%/100 * opfeed%/100 * PctMatlFdRev/100, mode 'R'; a metric material with an
  inch tool / 25.4 - the decompile also divides for an inch material with a metric tool (LAB_18014cd0a reached from both
  branches): the disassembly is not read (NOT DECODED). Rough ops also set the slow feed (+0x268 * feed pct * slow% * PctMatlFdRev).
- **NOT DECODED, so not ported**: the record layout of a part's material saved at an older minor version - millturn.mcam_8's material
  806 "STEEL meter - 4140 - 400 BHN" has a 0x388-byte body (mcprvverfile FUN_180063b10: body 0x388 when record +0x48 < 0x12 or
  +0x49 < 0x40, else 0x3a0) and the reader that turns it into the 0x3a0 struct is not traced. Measured, not decoded: the body
  matches the 0x3a0 struct with 0x18 bytes missing between +0x100 and +0x1b8 (23 instead of 26 tool-type feed percentages; the six
  cutter-material flags at +0x1b8 instead of +0x1d0); read that way, CalcFeedSpeed gives millturn ops 7 / 8 (Rough / Finish with
  slot 29, a type-3 tool) exactly their stored rpm 295 (CSS 90 m/min / 0.3048) and feed 0.01181 in/rev (0.4 mm * 75 %), and op 2's
  feed 0.01575; ops 1 / 2 / 4 / 5 have rpm 400 / 600 (edited or made otherwise). Also not decoded: the "/ 25.4" branch above,
  GetProdEnableBits, the material picker (UI). Until decided: group +0x119c = 1 stays refused (lfn_can_start).

### 11.1 L-16 follow-up (2026-11-17): the converter trace and the feed branch
- **The feed branch, from the disassembly** (mclathe 0x18014ccf6..0x18014cd0e, the slow feed 0x18014cd76..0x18014cd8f; divisor
  .rdata 0x1802f7858 = 25.4): sil = metric material; `test sil; je` -> inch material: tool Metric() != 0 -> divide; metric
  material: tool Metric() == 0 -> divide. So the feed is divided by 25.4 whenever the material's and the tool's units differ
  (both directions), as the decompile showed - DECODED. (Then SetFastFR / SetSlowFR divide again for a metric tool.)
- **The 0x388-byte material record - converter traced, none found.** millturn.mcam_8 / lathe.mcam_8 are X9 files (header +0x6a /
  +0x6b = 0x12 / 0x3f); the material record 806 has record version +0x48 / +0x49 = 0x12 / 0x3f. Read path: mccore read_ent_from_disk
  -> mcprvverfile `ReadPrevVerEntFromDisk 0x180003560` (major 0x12) -> `FUN_180065720` (ReadVX9EntFromDisk): the whole record read
  into a 0x2938 buffer, `FUN_180063b10(rec, 1)` = fixed size 0x388 for class 0x4000 sub 4 when +0x48 < 0x12 or +0x49 < 0x40 (no
  variable part: the record is 0x68 + 0x388), then `FUN_18005e7f0` = the X9 -> 2017 ent update: a copy of all 0x2938 bytes, then
  changes only for class 0x200 sub 0x13, class 0x4000 sub 1 (operations by opcode) and sub 0x18, class 0x10000 - nothing for sub 4.
  mccore's own reader `FUN_1802c62d0` (2017 files) also reads the record bytes as they are; `bytes_per_ent` / `assoc_sizeof` give
  0x3a0 for sub 4 with no version case. Also read without a material conversion: TpPartMatList::DatabaseRetrieve 0x1808fb070,
  TpMatList::CreateCopy, init_material 0x18004bac0, get_setup_matl, import_matl_ent / import_ent (FindImm 0x388 / 0x3a0 over
  mccore: no other material user). So, as far as traced, Mastercam 2017 keeps an X9 material's 0x388 bytes in place and
  CalcFeedSpeed reads them at the 2017 offsets: for millturn's material that gives a Face CSS% of +0x250 = 0.4 (the X9 base
  feed), i.e. a few rpm - while the stored ops (made by X9, whose struct is the 0x388 layout) carry X9's results. Not ported:
  porting that reading would be "as traced" but its result is implausible, and a converter elsewhere (mastercam.dll / mclathe
  file-open passes not searched) is not ruled out. Question for the user (L-16a). Group +0x119c = 1 stays refused.


## 11.2 From material PORTED (2026-11-24; user request "get the not done working")
- `lt_calc_feed_speed` (lathe_tool.c) = LATHETOOLCLASS::CalcFeedSpeed 0x18014c540 on a copy of the picked tool body (the tool object Mastercam changes), from
  the part's material record of the 0x3a0 layout (`lfn_material`: the group's material name, case-insensitive, among the part's ASSOC sub 4 records): SetCSS,
  rpm = base CSS x tool-material speed % x the op class's CSS % x PctMatlCSS %, units converted (metric material + inch tool: / 0.3048; inch + metric: x 0.3048),
  SetSpdlSpeed (a metric tool in CSS stores ft/min), feed per rev = base x tool-material feed % x op class feed % x PctMatlFdRev %, / 25.4 when the material's and
  the tool's units differ, SetFastFR (the tool's own / 25.4), mode 'R'. Face (0x42 / 0xcc / 0xcd), Rough (0x3c / 0xca / 0xcb / 0xd2), Groove (0x3e / 0x43 /
  0x44 / 0xd0 / 0xd1 / 0xd4) and the default branch; the **disassembly question is settled** (the "/ 25.4" test is material metric xor tool metric, as read in
  11.1). Wired into the new Face's tool page (lathe_newop.c: GetToolFeedInfo mode 1 = CalcFeedSpeed changes the tool, then the mode-0 reads) and into
  `lfn_recalc_fs` (calc_lathe_op_fs: rpm = SpdlSpeed(IsMetric) signed by IsCCW (tool body +0x800: 0 -> negative), feed = GetFastFR(IsMetric) negated for 'R',
  CSS flag, Rough: the smaller-magnitude of the feed and op +0x1210). Test: tools/tests/lathe_matfs_test.sh (closed form).
- **Still refused** (the reason is shown): a drill tool (LDRILLTOOLCLASS fields at this + 0xaf8 not decoded), the thread op 0x3f (reads op +0x11d8 / SetRPM) and the
  drill op 0x40, a material not in the part (import_matl_ent from the group's library + the material picker), and an **X9 0x388-byte material record**
  (L-16 / L-16a: no converter found - the as-traced reading is not used). millturn.mcam_8 / lathe.mcam_8 are X9 parts, so they stay refused; a 2017 part
  with a 0x3a0 record works. No lathe part is on this machine (<data-disk> not mounted): the formula is checked against closed forms only, not against stored ops.

## 12 New Lathe Finish (opcode 61) and the shared base of the new lathe ops (2026-11-28, branch lathe-new-finish)
Status: PORT - the command, the lathe chaining, the two-page sheet with the Plunge Cut Parameters dialog, generation through the existing
engine (lathe_finish.c), save / project / reopen / regenerate; checked against the stored Finish ops of millturn.mcam_8 (12.8). Sources:
`decomp/mclathe_all.c` (= work/lathe/dump/mclathe_all.c), `decomp/mccore_ops.c` (InitOperation), `decomp/mccore_chain_range.c`
(RunLatheChainDlg, check_chains_3d_view), `~/mastercam-re/work/c3d_a045/lp.c` (list_op_get_prev), objdump of mclathe.dll (init_lathe_op_prm_defaults,
CLFinishProp::OnInitDialog), templates / control styles of mclatheres.dll (exports/mclatheres_dialogs.tsv; the style words: tools/pe_dialogs.py
with the control style printed), strings `tools/pe_strings.py mclatheres.dll`, the message map 0x180301640. Control -> op field map:
finish_dialog_fields.tsv. Code: viewer/lathe_newop.c (opcode-general: `lnop_*`), viewer/core_ui/cui_lface.c (both sheets, the lathe chaining),
viewer/lathe_tool.c (IDTool, DefaultCCFromCutDir), cam2d.c (gen_lathe_finish_new / lfin_run), mcam_saveops.c, viewer-qt/src/lfacedlg.cpp (one
instance per opcode).

### 12.1 The command
- Toolpaths manager MENU 780 > Lathe toolpaths > Finish = 3677 -> FT `lathe_finish` (decomp/opman_create_map.tsv); the Turning tab's General
  Lathe Turning gallery item "Finish" (occurrence 1) the same. `lathe_finish 0x1801a33e0`: IsLatheOpSupported(1, 0x3d), MtJobSetupComplete,
  CheckInsertInLockedGroup (NOT DECODED: taken as passed, as for Face), newOp = 1, `init_operation(op, 0x3d)`, lathe_toolpaths_start,
  `FUN_18005b800` = CLFinishTp + `CLFinishTp::lfinish 0x18005b890`, then succf_return / error_return.
- lfinish: chain_mode_default <- chain_mode_default_lathe (mccore .data 0x1812d3bfc = **7, Partial**; swapped back after); in_assoc_mode;
  sld_init_solid_lathe_chains_selection; `CLChainAndCtour::get_valid_chain 0x1800184d0`(chains, 0x3d, type 3); sld_chains_to_toolp_op; none ->
  ok = 0 (DeleteListAndDB); else op +0x8c = 0, `save_chain_op`(op, chains, ..) and `edit_lathe_operation(0, op, localOp = 1, ..)` -> on OK
  UpdateListAndDB + bnci_section.
- Here: the same checks as Face (lnop_can_start: lathe machine group, the group's +0x11c0 / +0x119c rules, a defaults file with the opcode),
  then the source (12.2), then the chaining (12.3), then the sheet.

### 12.2 InitOperation for a lathe op (both Face and Finish now)
- Source: an empty op list or config 17028 = n -> `default_ops_get(opcode)` (the lathe defaults file's first op of the opcode: LATHE_INCH op 46,
  LATHE_MM op 54 for Finish); 17028 = y (the user's config; the image's static 1) -> `list_op_get_prev`: the op of exactly this opcode in the active
  machine (RetrieveRootMachineGroup(op +0x28c)) with the greatest op id, copied whole (0x28d0 bytes) by the switch's default case, the comment op +6
  (0x78) cleared; then LAB_18004770e: **GetProdEnableBits() & 0x120** -> op +0xb40 / +0xb48 (8 bytes each), +0xb50 (4) = 0, op +0xb68 = 0,
  op +0xb58 = op +0xb60 = -1.0. The bits are set for every lathe op: RunLatheChainDlg asserts without them (mccore_chain_range.c l.16297-16300) and
  edit_lathe_operation refuses without them (op_error_current_product). An op made here as the source (it would be the newest) is refused: its
  record is not kept for that. CamParams.lf_src = the stored op copied (project line `P lf_src`).
  **Changed for Face**: a new Face after an earlier Face was refused ("lathe branch NOT DECODED"); it now takes this copy branch.
- `reset_lathe_op_prm_defaults 0x1801d3170` case 0x3d: op +0x11e8 .. +0x1327 (0x140 bytes) := init_lathe_op_prm_defaults' block 0x1804b32d0
  (disassembly 0x1801d2923 .. 0x1801d29e8): zero, +0x00 -0.1 in / -2.0 mm, +0x38 = 1, +0x58 'S', +0x60 0.02 / 0.5, +0xa0 = +0xa8 = 0.0707106781 in /
  1.41421356237 mm (0x18031b6e8 / 0x18031b6f8), +0xd8 = 1, +0xf8 'S', +0x100 0.02 / 0.5. (Stored millturn ops 4 / 5 / 8: +0x1288 / +0x1290 =
  0.07071, an X9 part; the defaults record holds 0.0707106781.) The rest of the tail as Face (8.2).
- Default tool row (InitLTool -> `FUN_1801c9700`): of the op list, the last lathe op of the class - 0x3d: opcode 0x3c / 0x3d or 0xc9 / 0xca /
  0xce / 0xd2 / 0xd3; 0x42: 0x42 - its slot (op +0x544) -> GetSortOrder (row, not found -> 0). millturn.mcam_8: op 8 -> T4444.

### 12.3 The lathe chaining (core_ui cui_lface.c lfinish_open / lop_chains_done; geo_chaining with lop_chaining, as Geometry Nesting)
- `RunLatheChainDlg 0x1801ee400`(chains, 0x3d, 3, ..): the prompt `GetLatheChainPrompts 0x180011f90` case 0x3d = mclatheres 2148 "Select point
  or chain contour"; the mode chain_mode_default_lathe (cui_chain.c chain_dlg_init with cfg_chain_mode swapped). Points are chained in Point mode
  (a picked point entity, or a new one at the cursor); a point chain in front of a chain is its entry point, the points after the last chain the
  exit points (CFinishTpGeometry::GetAllGeometry, lathe_finish.c).
- `CLChainAndCtour::analyze_lchains 0x180016030`(chains, type 3, view = GetActiveViewNo(3), 0): per CHAIN, the first entity a point ->
  counted (at most 100 before the first chain, 100 after: 2161 "Too many points chained.  Try again"); a chain: `check_chains_3d_view` (each line /
  arc end within chain_plane_tol of the chain's first, arcs in a parallel view; else 2156 "The contour does not lie in the contruction plane"),
  state 2 (type 3 keeps it: any number of chains, points between them); no chain: 2175 "Chain not found.  Try again". With param_4 0 the text
  goes to post_warning and get_valid_chain frees the chains and runs the chaining again - here the message and a new chaining.
- Refused: chains picked on a solid (sld_chains_to_toolp_op, solid lathe chains: NOT PORTED); splines in a chain (the engines take lines / arcs).
- op +0x8c after save_chain_op = the chain count (millturn ops 4 / 5 / 8: 1 chain -> 1); whether a point chain counts is NOT DECODED - it matters
  only when it decides op +0x8c > 1 (12.5): then OK is refused.

### 12.4 The tool page (template 2452)
edit_lathe_operation's switch: opcode 0x3d -> default case, toolpg_IDD 0x994 = **2452** (0x1937 = 6455 with GetProdEnableBits() & 0x100: the
Mill-Turn product, not taken - as Face). The controls of 3911 at 2452's positions; the template does not show 25197 and the finish feed / finish
spindle / plunge feed rows (no WS_VISIBLE, parked at x 436..442): left out. CLToolPropBase::MapToDlg touches the finish feed only for 0x42 (0x3e /
0x44 / 0xd0: op +0x15d0..; 0x3c / 0xd8: the plunge feed); ValidateSpindleSpeeds 0x180266830 / ValidateFeedrates 0x1802665e0 add the finish rpm /
feed only for 0x3e / 0x42 / 0x44 / 0xd0 (lathe_newop.c vss / vfeeds by the op's opcode). The tool pick: Make_op_tool etc. as Face (8.3);
`FinishPgPrm::UpdateCtrlData 0x1801b5e20` -> SetEEVectors(op +0x11e8, op +0x1288) (IntelliSetEEVector, opcode 0x3d: the general branch);
CutDirFromTool / SetDefaultCC / UpdateCutParams write page members (12.5).

### 12.5 The Finish page (template 2454, CLFinishProp; finish_dialog_fields.tsv)
- Made on its first activation (the sheet opens on the tool page, op +0xf4 != 1). `OnInitDialog 0x18004e890`: op +0x11c0 < 1 -> 1; newOp and
  op +0x8c > 1 -> op +0x56a = 2; the comp direction index (0 -> 0, 2 -> 2, other -> 1), roll min(v, 2), finish direction clamp 0..3; op +0x11e0
  below tol -> tol; the back offset check = op +0x14e4, EnableControls: not a groove tool -> 0 (greyed; groove tools: CPostText NOT DECODED -
  refused); `OnSetActive -> SetRestCtrls 0x18004f7f0`: CAppBdry::InitVars (NOT DECODED) decides "Extend contour to stock" - with op +0xb68 = 0
  (both defaults records, and the copy branch clears it) both outcomes leave 0; otherwise refused at OK.
- Edits: finish stepover / stock X / stock Z (MCReal -1e30 .. 1e30), passes (MCInt 1 .. 32000), the finish direction (4 bitmap items: shown as
  [0] .. [3]; OnSelFinishDir: a change with comp direction != 2 -> SetDefaultCC = DefaultCCFromCutDir into a comp direction index < 2), comp
  direction (788 Left / 791 Right / 804 Auto), roll (813 / 814 / 815), checks Corner Break 1400 / Down cutting 5366 / Lead In/Out 816 / Filter
  1413 / Optimize 5330 (enabled with comp type index 1).
- A tool picked while the page exists (`FinishPgPrm::UpdateCtrlData` on the page members): ToolOrientChanged (not its first call) ->
  CutDirFromTool (LATHETOOLCLASS::IDTool 0x18014ffb0 with 1) into the finish direction, FinishPgPrm::SetDefaultCC 0x1801b55d0; UpdateCutParams:
  op +0x14e4 = 0 (groove tools refused).
- OK: CLFinishProp::OnOK -> MapToOp 0x18004dda0 (the record holds the controls); not opened: no MapToOp (the page members' tool-pick values are
  lost: OnInitDialog would have reloaded them from the op).
- (Comp type and Lead In/Out...: 19.6.) Greyed, NOT DECODED: Corner Break..., Down cutting...,
  Filter (CLTpFilter), Tool Inspection (check + dialog), Extend contour to stock / Adjust Contour Ends (CAppBdry), Tool back offset (post text).
  Linearization tolerance (1047 / 1048) is shown only for chains with splines (check_chains_spline): never here.

### 12.6 Plunge Cut Parameters (template 2456, CLPlungeParamsDlg, OnPlcutPb -> FUN_1800e08c0): PORTED
Mode radios 1322..1325 = none / all / relief / undercut (message map 0x180301640: OnPlungeNoneRb / AllRb / OdRb / FaceRb = 0..3) -> op +0x1338;
the bitmaps above them shown by their tooltips 4040..4043 (InitToolTip); front check 5328 = (op +0x13c8 == 0), front angle 140 = op +0x13c0 in
degrees; back check 5329 = (op +0x1339 == 0), back angle 139 = op +0x1330; start radios 926 / 930 = (op +0x1328 != 0); angles 0..180; OK writes the
radians only when they differ by more than 1e-12. EnableControls 0x1800e0540 (mode 1 / 2: the start radios only while the back check is off).
Here a modal page 2 over the sheet's page area (Qt: the tabs and the sheet's OK / Cancel disabled while it is up).

### 12.7 The op made, generation, save, project
- CamParams: type CAM_LFACE (the lathe op type), lf_new 1 / 2 (page not opened / opened), lf_opcode 0x3d, lf_src, lf_slot, the planes, the record
  patches (the dialog's bytes against the tool pick's record); CamOp.chains = the chained list (points included). Project lines `P lf_opcode` /
  `P lf_src` (only when not 0) and the CHAIN lines.
- Generation (cam2d.c gen_lathe_finish_new -> lfin_run, shared with the stored ops): the record (lnop_record) + the chains -> lathe_finish.c.
  Its start / end rapids: cam2d.c lathe_rapids_new (2026-12-17: the new op appended to the machine group's list, then the stored ops' code).
- Save (mcam_saveops.c): the record, op +0x88 = TP records, op +0x8c = chains, op +0xd4 = records - chains, record +0xf0 / +0xf4 / +0xf8 (as
  millturn op 4: 7 / 1 / 6 and 7 / 1 / 1), one kind 6 header + kind 7 per entity per chain (the mill ops' layout), op +0x94 dirty (no NCI), the
  stock-after copies not written (as Face). **Refused**: an op with entry / exit point chains (save_chain_op's records for a point chain: NOT
  DECODED - mccore save_chain_op is not decompiled here).
- The tree / messages name the op "Lathe Finish" (cam_op_type_label). (A stored lathe op regenerated here is still listed as "Lathe Face" - the
  label of the lathe op type; unchanged.)

### 12.8 Checks
- `tools/tests/lathe_newop_oracle.py OUT [--save]`: millturn.mcam_8 ops 4 / 5 / 8 rebuilt through the command (chain by its first / last entity in
  Partial mode, the tool by slot, the dialog values the stored op differs in from LATHE_INCH op 46 in engine fields: feed (tool page), plunge
  mode all + start on the back corner (via the back check, as EnableControls allows), op 5 / 8 finish stepover 0, op 8 finish direction 1 / comp
  direction Left / Lead In/Out off), MCAMUI_TEST_CFG17028=n. The group's Feed Calculation is set to From tool first (its From material with the
  X9 material record is refused, L-16). Result (2026-11-28): op 4 **MATCH** (7 moves, max dev 9.6e-7: the exit vector 0.0707106781 vs the stored
  0.07071), op 5 **CUT-MATCH** (13 moves; the stored op's start G0 comes from the previous op, not made for a new op), op 8 **CUT-MATCH** (13
  moves, max dev 1.3e-15); the same after export / reopen / Regenerate. The copy case (17028 = y: op 8 copied) is refused by the engine: the
  copied op keeps op 8's axis combination, so the tool pick does not run SetOpDefaultTplane and the Tplane stays the active one (Top here) - the
  Mastercam result there depends on the user's active Tplane.
- op_compare scenes lfin_new (menu, chaining, dump, OK, moves, export, reopen, regenerate), lfin_plunge (the sub-dialog's enable rules, a
  greyed start radio, an out-of-range angle), lfin_project (project round trip), lfin_dirs (finish direction -> default comp direction, op 8),
  lfin_copy (the copy branch), lfin_chainerr (no chain: 2175 and the chaining again), lfin_points (an entry point; save refused),
  lfin_mill_grey (BRACKET4: greyed / refused), lfin_material (From material X9: refused).

## 13 New Lathe Rough (opcode 60) (2026-11-28, branch lathe-new-rough, on lathe-new-finish)
Status: PORT - the command, the lathe chaining type 1 (part + optional stock chain) with its state prompts, the two-page sheet (tool page 2505
with the plunge feed row, Rough page 2455, Plunge Cut Parameters 2456 on Rough's fields), generation through the existing engine (lathe_rough.c,
lathe_toolcomp.c), save / project / reopen / regenerate; checked against the stored Rough ops of lathe.mcam_8 and millturn.mcam_8 (13.8). Sources
as section 12 (decomp/mclathe_all.c, decomp/mccore_chain_range.c, objdump of mclathe.dll / mccore.dll, mclatheres templates with their style
words / strings). Control -> op field map: rough_dialog_fields.tsv. Code: lathe_newop.c (opcode 0x3c cases), core_ui/cui_lface.c (LF_CTLS_RGH,
lrough_open, the chaining's type / prompts, the Rough page), cui_chain.c (the prompt hook), cam2d.c gen_lathe_rough_new, mcam_saveops.c,
viewer-qt lfacedlg.cpp (instance 0x3c), mainwindow.cpp (the Turning gallery's Rough), cui_ops.c (Lathe toolpaths > Rough).

### 13.1 The command
- Toolpaths manager MENU 780 > Lathe toolpaths > Rough = 3676 -> FT `lathe_rough` (decomp/opman_create_map.tsv); the Turning tab's General Lathe
  Turning gallery item "Rough" (occurrence 1; cmd_labels `lathe_rough` "Create Lathe Rough Toolpath..."). `lathe_rough 0x1801a3d80`:
  IsLatheOpSupported(1, 0x3c), MtJobSetupComplete, CheckInsertInLockedGroup (NOT DECODED: taken as passed, as Face / Finish), newOp = 1,
  `init_operation(op, 0x3c)`, lathe_toolpaths_start, `FUN_180127780` = CLRoughTp + `CLRoughTp::lrough 0x180127800`, succf_return / error_return.
- lrough: sld_init_solid_lathe_chains_selection; `get_valid_chain`(chains, 0x3c, **type 1**); sld_clear_solid_lathe_chains_selection; ok -> op +0x8c
  = 0, save_chain_op, free_chains, `edit_lathe_operation(0, op, 1, ..)` -> OK: DatabaseRetrieve, UpdateListAndDB, bnci_section. Every failure (the
  chaining cancelled or ended with no chain - get_valid_chain returns without analyze_lchains when the list is empty -, the sheet cancelled,
  bnci_section failing) ends in `post_warning(0x1281)` = mclatheres 4737 **"Error making toolpath."** and DeleteListAndDB (decomp l.202376).
  lrough does not swap chain_mode_default itself; RunLatheChainDlg does (mccore_chain_range.c l.16310 / l.16789): Partial (7) as for Finish.
- Here: lnop_can_start / lnop_source as Finish (12.1 / 12.2). The shared chaining ignores OK with no chain (cui_chain.c case 1), so the 4737
  paths are the chaining's Esc (lop_chain_end) and the sheet's Cancel / close box (lface_cancel_btn).

### 13.2 InitOperation for Rough
- Source as 12.2: config 17028 = n -> the defaults file's Rough (LATHE_INCH op 45 / LATHE_MM op 53); = y -> list_op_get_prev's newest Rough of the
  active machine (lathe.mcam_8: op 2) with the copy branch's clears. Both defaults records have op +0xb68 = 0 (no stock recognition).
- `reset_lathe_op_prm_defaults 0x1801d3170` case 0x3c (jump target 0x1801d323a): op +0x1218 .. +0x1357 := the block 0x1804b2f10 (2 x 0x80 at
  0x1801d3250 + 0x40 at 0x1801d3811), filled by init_lathe_op_prm_defaults at 0x1801d26b7 .. 0x1801d27b4: memset 0x140, +0x00 -0.1 in / -2.0 mm,
  +0x38 = 1, +0x58 'S', +0x60 0.02 / 0.5, +0xa0 and +0xa8 0.0707106781 in / 1.41421356237 mm, +0xd8 = 1, +0xf8 'S', +0x100 0.02 / 0.5 - the Finish
  block's values (12.2) at Rough's offset (lead-in vector op +0x1218, lead-out op +0x12b8).
- Default tool row: FUN_1801c9700 case 0x3c = the Finish class (opcode 0x3c / 0x3d, 0xc9 + the 0x623 bits): lathe.mcam_8 -> op 2's slot 1 (T0202).

### 13.3 The lathe chaining, type 1 (cui_lface.c lop_chain_begin / lop_prompt / analyze_lchains / lop_chains_done)
- `analyze_lchains 0x180016030` with type 1 (decomp l.15920-16010): state 0 -> the first chain -> 2; a point after a chain -> 3; a second chain in
  state 2 -> 3 (the stock chain, bVar3); a chain in state 3: no point after the chains yet -> 2159 "No more than two chains allowed.  Try again",
  else 2157 "No points allowed between the first and second chain. Try again"; points before the first chain / after the chains at most 100
  (2161); no chain 2175; check_chains_3d_view 2156; types 2 / 0 (2160 / 2158) not used here. The messages loop back into the chaining (12.3).
  Type 3 (Finish) keeps its behaviour (the same function: state 2 kept).
- The prompt (RunLatheChainDlg, disassembly 0x1801ee8a8 .. 0x1801ee8fc; the five strings passed at 0x1801ee775 .. 0x1801ee794): opcodes 0x3d /
  0x3e / 0xd3 / 0x48 the first string always; others by the state r12w: 0 = 2151 "Select the entry point or chain the inner boundary", 1 = 2152
  "Chain the inner boundary", 2 = 2153 "Select the outer boundary or select the retraction point or select done", 3 = 2154 "Select the retraction
  point or select done", other = 2150 "Chaining complete, select done" (GetLatheChainPrompts 0x180011f90 case 0x3c). The state after each pick
  (l.16700-16749): FUN_1801ebff0 counts a new chain's points / lines + arcs / splines; a point chain 0 -> 1, 2 / 3 -> 4; a chain without points
  (Rough) < 2 -> 2, 2 -> 3. Here counted again over the chains picked (cui_chain.c chain_prompt_upd -> lop_prompt).
- The chains go to the op as picked (points included). Generation: the first non-point chain is the part, the second the stock (gen_lathe_rough_new,
  as gen_lathe_rough reads the stored TP records); entry / exit points refused (build_lctour's lists NOT PORTED, as for stored ops).

### 13.4 The tool page (template 2505)
edit_lathe_operation case 0x3c: toolpg_IDD 0x9c9 = **2505** (0x1939 only with GetProdEnableBits() & 0x100: Mill-Turn, not taken). The controls of
2452 at 2505's positions plus the plunge feed row (rough_dialog_fields.tsv): 1303 checked when op +0x1378 == 0 (MapToDlg 0x180261ba0 case 0x3c),
1302 = |op +0x1210| clamped into [GetFeedMin, GetFeedMax] of its mode, radios 1304 / 1305 / 1306 = the mode (op +0x32f -> 2, else op +0x1210 >= 0);
EnablePlungeFeedrate 0x180260df0 (1302 / radios with 1303); MapToOp 0x1802624a0: op +0x1378 = !1303, op +0x1210 signed by the mode, op +0x32f =
(mode == 2); the handlers (OnPlungeFeedrateCb 0x1802648a0, OnKillfocusPlungeFREd 0x180264230 - the edited flag ToolPgPrm +0x2929 -, OnPlunge*Rb)
run RunMachineDefChecks; ValidateFeedrates 0x1802665e0 case 0x3c validates the plunge feed (italic). The finish feed / finish spindle rows,
1873 and 25197 are not WS_VISIBLE (x 434..441): left out.
`RoughPgPrm::UpdateCtrlData 0x1801b6170` at the tool pick: OKToUpdate (op +0x531 == 0), SetLToolAngles, ToolOrientChanged -> CutDirFromTool into the
page's rough direction (+0xd808) and SetDefaultCC 0x1801b56a0 into its comp direction (+0xd804, index < 2) - page members (InitPtrs 0x1801b4560
from the CLRoughProp ctor; lost when the page is not yet made: OnInitDialog reloads both from the op) -, SetEEVectors(op +0x1218, op +0x12b8) on
the op (IntelliSetEEVector, the general branch); UpdateCutParams 0x1801b6ee0: CutParamToolType -1 (group +0x11c0 == 0) -> nothing.

### 13.5 The Rough page (template 2455, CLRoughProp 0x11f7b0; rough_dialog_fields.tsv)
- Made on its first activation. `OnInitDialog 0x180121400`: the depth cuts radios (op +0x14a9 Incremental, +0x11d0 Equal steps, else Auto); the
  checks and their buttons' enabling (overlap 211, semi finish 1403, filter 1413, tool inspection 5196, chip break 5198); the MCReal ranges; the
  rough direction index clamp(op +0x11c0, 0, 3); roll min(op +0x56b, 2); comp type index (op +0x568 0..3, else 4); comp direction index (op +0x56a
  != 0); the angle in degrees [-89, 89]; the plunge members; op +0x1208 < tol -> tol; op +0x14b0 / +0x14b8 / +0x14c8 at or below tol -> 0.05 / 0.1
  / 0.005 in (1.0 / 2.0 / 0.1 mm); the variable depth row shown; EnableControls; UpdateDialogText. OnSetActive -> `SetRestCtrls 0x180122e70`:
  CAppBdry::InitVars (NOT DECODED) enables 1381 / 1382 / 253; a new op with op +0xb68 == 0 gets index 3 "Disable stock recognition" with either
  outcome -> 1381 / 253 / 271 greyed with that index shown.
- `EnableControls 0x180120280` by the cutting method (5439: 6478 One way / 6479 Zig zag straight / 6480 Zig zag downward) and Incremental: entry /
  exit amount for method 0 only; the overlap check and Equal steps off for method 2 (Equal steps -> Auto); 112 / 200 shown without Incremental,
  821 / 823 with it; 252 with Incremental, 113 with 252; variable depth for methods 0 / 1 without Incremental. UpdateDialogText 0x180123090: 5485 /
  5486 = 6516 / 6517 or (Incremental) 6514 / 6515.
- Handlers: OnSelRoughDir 0x1801222a0 (a change -> RoughPgPrm::SetDefaultCC), OnSelchangeCompDirection, OnSelRollOpt, OnSelchangeCompType (5330 with
  index 1), OnKillfocusAngleEd, OnPlcutPb 0x1801220e0 -> FUN_1800e08c0 on op +0x1368 mode / +0x1360 back angle / +0x1480 front angle / +0x1358 start
  / +0x1369 back off / +0x1488 front off (the 12.6 dialog, PORTED). A tool picked with the page up: rough direction = CutDirFromTool, comp
  direction = DefaultCCFromCutDir (index < 2).
- OK: `OnOK 0x180121f30 -> MapToOp 0x180120b80`: op +0x11e1 = 0; the stock recognition index 3 -> op +0xb68 = 0, +0x14a8 = 0 (other indices run
  CAppBdry::InitVars first: refused); Incremental -> op +0x1390 = min(op +0x14b0, op +0x14b8). Not opened: no MapToOp.
- Greyed, NOT DECODED: Overlap... (FUN_18011f050), Angle... (FUN_180117ba0), Semi
  Finish... (CLSemiFinish 0x9da), Filter... (CLTpFilter), Tool Inspection (check + dialog), Chip Break... (FUN_18029a980),
  Stock Recognition 1381 / Adjust Stock... / Shorten pass (CAppBdry::InitVars). The pictures 822 / 941 and the rough direction bitmaps are not
  shown ([0]..[3]); Linearization tolerance only for splines (refused): left out.

### 13.6 Generation (cam2d.c gen_lathe_rough_new)
The record (lnop_record) + the chains -> lathe_rough.c (the engine of the stored Rough ops). Its refusals stand (lathe_rough.c l.731-773): every
option of the defaults record is ported (one way, Equal steps, overlap on with op +0x11d8 = 0.01 in / 0.2 mm, compensation in the
computer, plunge mode 0, stock recognition off, lead-in / lead-out vectors, entry amount); refused with their message when set: zig zag methods,
Auto depth cuts or the overlap check off (only Equal steps with overlap is ported, l.754), rough angle != 0, face directions 2 / 3, variable
depth, Incremental, semi finish, tool inspection, pinch, chip break, remaining stock (user decision Q-LSL1), shorten pass, exit
amount, the overlap angle option, the implied stock option, negative stock, surface-speed feeds, the reference point return, compensation types 1..3,
entry / exit points. No start / end-of-operation rapids for a new op (12.7); after save and reopen it gets them.

### 13.7 Save, project
CamParams lf_opcode 0x3c (project `P lf_opcode 60`). Save as the Finish branch (12.7): one kind 6 header + kind 7 per entity; op +0x88 / +0x8c /
+0xd4 and record +0xf0 / +0xf4 / +0xf8 as the stored Rough ops hold them (lathe.mcam_8 op 1: 5 / 1 / 4 and 5 / 1 / 1, op 2: 2 / 1 / 1; millturn
op 2: 9 / 1 / 8 and 9 / 1 / 1). **Refused**: entry / exit point chains (12.7) and a part + stock chain (op +0x90 = record +0xf8 for two chains: no
stored Rough op has two; NOT DECODED).

### 13.8 Checks
- `tools/tests/lathe_newop_oracle.py OUT --save` (cases rgh1 / rgh2 / rgh_mt2: the chain by its first / last entity, the tool by slot, the values
  the stored op differs in from LATHE_INCH op 45 in fields the engine reads). lathe.mcam_8 op 1 needs no edits; op 2 comp direction Left (846 = 0;
  the lead vector signs come from the tool pick's SetEEVectors). millturn.mcam_8 op 2: **the feed workaround of Finish** - the group's Feed
  Calculation set to From tool first (its From material with the X9 0x388-byte material record is refused, L-16), then the stored feed 0.01575
  in/rev, plunge feed 0.00787, rpm 400, max 5000 typed; on the Rough page depth of cut 0.05, stock in Z 0.005, entry amount 0. Not set (not read by
  the engine in these ops): op +0x1358 start of cut (stored 1; the engine reads the mode op +0x1368 = 0), op +0x1488 front off (millturn op 2 stored
  1; with mode 0 the relief block is not run and the dialog greys the check), op +0x56c (stored 1, comp type 0).
  Result (2026-11-28): rgh1 (lathe op 1) **CUT-MATCH** (106 moves, max dev 2.6e-11; the stored final G0 is an end-of-operation move, not made for a
  new op), after export / reopen / Regenerate **MATCH** (107 moves); rgh2 (lathe op 2) **CUT-MATCH** (83 moves); after reopen 84 moves, all equal
  but move 1: the new op follows stored op 2 with the same tool, so its start G0 comes from op 2's end (init_prev_lathe_prms) where the stored op 2
  (after op 1, a tool change) starts from home - a difference of context, the cut moves are equal; rgh_mt2 (millturn op 2) **CUT-MATCH** (65
  moves, max dev 9.6e-7: the lead vector 0.0707106781 against the X9 part's 0.07071), the same after reopen (its start G0 from the previous op
  is set aside). The Finish cases unchanged (fin4 MATCH, fin5 / fin8 CUT-MATCH, fin4_copy refused); lathe_oracle.py on the stored ops unchanged
  (all MATCH but millturn op 7, remaining stock).
- The copy case (17028 = y: lathe.mcam_8 op 2 copied) is refused by the engine as Finish's (12.8: the copied axis combination leaves the Tplane).
- op_compare scenes lrgh_new, lrgh_page, lrgh_project, lrgh_dirs, lrgh_chainerr, lrgh_stock, lrgh_copy, lrgh_mt, lrgh_material, lrgh_mill_grey.

## 14 New Lathe Drill (opcode 64 = 0x40) (2026-11-28, branch lathe-new-drill on lathe-new-finish)
Status: PORT - the command, the sheet (tool page 2452, Drill page 2453, custom parameters page 2471), generation through the existing engine
(lathe_finish.c lathe_drill_gen), save / project / reopen / regenerate; checked against millturn.mcam_8 ops 3 / 14 (14.8). Sources:
`decomp/mclathe_all.c` (lathe_drill 0x1801a2b70, FUN_18002aed0, CLDrillTp::ldrill 0x18002af40, CLDrillProp = FUN_180027520 .. FUN_18002a750,
CLDrlCust 0x180026a00 .., CLTpSheet::CLTpSheet case 0x40 / InitTabPages, edit_lathe_operation, FUN_1801c9700, reset_lathe_op_prm_defaults,
Make_op_tool 0x180152060 / Get_ltool_rec / CalcToolCenter / SetInfo, the LDRILLTOOLCLASS getters), `decomp/mcpost_parse.c` (CPostText
ManageTextDrill_L / ManageTextCustom_L / ManageTextDesc_L), objdump of mclathe.dll (the MCReal ranges, the message map 0x1802e7c20, the radio
handlers, "%f" at 0x1802e8040), templates exports/mclatheres_dialogs.tsv, strings exports/mccoreres_strings.tsv. Control -> op field map:
drill_dialog_fields.tsv. Code: viewer/core_ui/cui_ldrill.inc (included by cui_lface.c), lathe_newop.c (opcode 0x40 cases, lnop_drill_planes_ok,
lnop_stock_defined), lathe_tool.c (the drill branch), cam2d.c gen_lathe_drill_new, mcam_saveops.c, lfacedlg.cpp (a third instance).

### 14.1 The command: no chaining, no point pick
- Toolpaths manager MENU 780 > Lathe toolpaths > Drill = 3682 -> FT `lathe_drill` (decomp/opman_create_map.tsv); the Turning gallery's
  "Drill" (occurrence 1; cmd_labels lathe_drill). `lathe_drill 0x1801a2b70`: IsLatheOpSupported(1, 0x40), MtJobSetupComplete,
  CheckInsertInLockedGroup (NOT DECODED: taken as passed, as Face / Finish), newOp = 1, `init_operation(op, 0x40)`, lathe_toolpaths_start,
  `FUN_18002aed0` -> `CLDrillTp::ldrill 0x18002af40`: DatabaseRetrieve, its copy's +0xf0 = op +0x88 = 0 and +0x13c = op +0xd4 = 0,
  UpdateListAndDB, `edit_lathe_operation(0, op, localOp 1, ..)`; OK -> UpdateListAndDB + bnci_section, else DeleteListAndDB.
- **There is no chaining and no point pick in the command.** The drill point is the Drill page's X / Z: its OnOK (`FUN_180029810`) makes a
  point entity there (lathe_to_world((X, 0, Z)), create_point_ent in assoc mode, char 'P') and the op's TP record (init_tp_ent(.., 1, 1, 'P',
  ..), store_ent_assoc); "Drill Point..." (`FUN_1800295b0`, point_proc_assoc) picks one instead (NOT PORTED: greyed). The page not opened
  (its OnOK not run): no TP point -> bnci_ldrill writes no NCI (here: the op is refused with that message). `CLDrillTp::tp_pt_ldrill
  0x18002b170` (point_proc_assoc on an existing op) is the "edit the geometry" path, not the command's.
- Here: lnop_can_start(0x40) (the lathe group, +0x11c0 / +0x119c rules, a defaults file with the opcode), lnop_source, the sheet.

### 14.2 InitOperation and the defaults
- The defaults files' op: LATHE_INCH op 1, LATHE_MM op 1 (opcode 64). Measured (op +): clearance +0x108 0.25 in / 5 mm, +0x110 1 (incremental),
  +0x111 1 (on); +0x118 0; R +0x128 0.1 / 2.0, +0x130 1; depth +0x138 0, +0x140 1; cycle +0x11c0 0; pecks / dwell / shift 0; breakthrough
  +0x11f8 0.25 / 5.0; tip comp +0x1200 0; point +0x1208 / +0x1210 0; +0x1269 / +0x126a 0; +0xf4 0.
- The copy branch (config 17028 = y, list_op_get_prev) as 12.2. `reset_lathe_op_prm_defaults 0x1801d3170` for 0x40: the switch's default case
  (only the common head: +0xb70 / +0xb78, +0xb3c / +0xb3a). `op_is_no_refpt(0x40)` false (nci_write.c's port of 0x1800c6970).
- Default tool (FUN_1801c9700 case 0x3f / 0x40 / 0x42): the last op of the same opcode; millturn.mcam_8: op 14 -> slot 40 (T0303).

### 14.3 The sheet (CLTpSheet case 0x40)
- Pages: the tool page 2452 (toolpg_IDD default case, as Finish), the Drill page `FUN_180027520` (MCPropertyPage 0x995 = 2453 "Drill
  Parameters"; tab text = post text page 0x2e entry cycle + 1) and the custom page `CLDrlCust` (0x9a7 = 2471; tab text page 0x2b entry
  cycle x 12 + 1; not made for a FromMCExtensions machine). The sheet opens on the page op +0xf4 names (InitTabPages: 1 Drill, 2 custom, else
  the tool page; the defaults hold 0, a copied op its own).
- The post text: CPostText pages 0x28 (ManageTextDrill_L: cycle x 12 + k, defaults mccoreres 0x1ddd = 7645 + 11 c + k - 1 for 20 cycles),
  0x2b (ManageTextCustom_L: 8045 + 11 c ..), 0x2e (ManageTextDesc_L: 8485 + c). Shown here: those defaults (combo items "Drill/Counterbore",
  "Peck Drill", ..; labels "First peck", "Subsequent peck", "Peck clearance", "Retract amount", "Dwell", "Shift"; buttons "Depth...",
  "Clearance...", "Retract..."; tabs "Simple drill - no peck" / "Simple drill custom parameters", "Peck drill - full retract" / "Peck drill
  custom parameters", ..) with every post-controlled control enabled (SetDlgControlTextFromIndex: no text -> default, enabled). **The part's
  own post / control text is NOT DECODED** (millturn.mcam_8 names NONE.pst and DEFAULT.control-9): Q-LND1.

### 14.4 The tool page and the drill tool
- The tool pick as Finish (12.4) with Make_op_tool's LDRILLTOOLCLASS branch now ported (lathe_tool.c): the drill data LDRILLTOOL =
  INSERTCLASS::DrillPtr (INSERTCLASS +0x158; SetInfo case 4 copies body +0xa8 to INSERTCLASS +8) = body +0x1f8: DrillType +0, Diameter +8,
  TipAngle +0x18, NumFlutes +0x38, Pitch +0x60. op_tool +8 = Diameter(IsMetric), +0x10 = DrillType 5 ? CornerRad : 0, +6 = 0 / 2 / 1 by
  +0x10, +0x52 flutes, +0x20 tip angle; Get_ltool_rec radius = dia / 2; CalcToolCenter has no type-4 branch (centre 0). Taps (DrillType > 6:
  Pitch / NumThreads) refused. lathe_tool_test.sh: millturn ops 3 / 14 now match Make_op_tool except the fields the tool page / the axis
  combination write (feed, rpm, turret).
- A drill tool for a Face / Finish op stays refused (its pages' updates with a drill are not checked). DrillPgPrm::UpdateCtrlData
  0x1801b5c60 -> UpdateCutParams 0x1801b6620: CutParamToolType is -1 with group +0x11c0 == 0 (lnop_can_start's rule) -> nothing.
- millturn.mcam_8's T2020 (slot 310, the stored op 3's tool, bottom turret): its axis combination 1805 has no lathe Tplane in the part
  (LatheACTplanes::GenerateDefaultLatheTplane NOT DECODED): the pick is refused (the pre-existing refusal of la_default_tplane). Since 2026-12-16 such
  a pick gets a generated plane (lathe_tool_library.md 3.2).

### 14.5 The Drill page (template 2453) and the custom page (2471)
- Members / DDX (FUN_1800279f0) and the handlers (message map 0x1802e7c20): drill_dialog_fields.tsv. OnInitDialog `FUN_180028fd0`: the combo
  (FUN_18002a580), `FUN_1800282c0` (values from the op: absolute ones through wcsX_to_latheZ, X / Z from the TP point or op +0x1210 / +0x1208
  with +0xc5da = 1), breakthrough Init(op +0x11f8, 0, 1e30), the tip check. MCReal ranges (disassembly 0x180028413..): -1e38 .. 1e38, dwell
  0 .. 1e38; X / Z MCReal::MCReal's +-1e38.
- OnSetActive `FUN_18002a210`: `FUN_18002a640` - with a stock polygon (PolygonDefined(OpActiveSpindle ? 2 : 0); here lathe_op_stock, the
  right spindle refused) both From stock checks enabled and, the first time for a new op, checked (+0xc5d9); op +0x130 / +0x110 = 0 (the op's
  bytes) greys 1376 / 1375; `FUN_180028090` (a Tplane change since the page was made: MapPtBetweenViews - NOT PORTED, refused); the combo's
  selection; OnSelchangeCycleCombo (op +0x11c0, the labels / tab texts).
- Handlers: 934 enables 917 / 901 / 903 / 905; 903 / 905 and 764 / 765 set the radio and grey / enable (with the polygon) 1375 / 1376; 767 / 769
  convert the depth between absolute and incremental by Z; 915 enables 1272 / 1274; 748 EN_CHANGE with 934 off copies "%f" of the value into
  901; 751 / 752 / 753 / 755 / 757 write the op at kill-focus.
- OnOK `FUN_180029810` + MapToOp `FUN_1800286f0` (14.1; +0x280 = 0, +0x288 = 1, +0x11e0 only when it differs by > 1e-12, +0x11f8 only with
  the tip check, the From stock flags only with the polygon).
- Custom page: check 1343 = op +0x1268 (OnInitDialog reads op +0x1258, OnSetActive then op +0x1268), 10 edits op +0x1218 + 8k (OnSetActive /
  OnKillActive), enabled with the check (the post's enable: default on); labels "c+1-Drill parameter #k+1".
- Greyed: Depth... / Clearance... / Retract Plane... (FUN_18002a750: point_proc_2d + XY_to_lathe: NOT PORTED), Drill Point... (point_proc_assoc:
  NOT PORTED), Depth Calculator (CsinkDepthDlg: NOT DECODED). Op +0xf4 by OnSetPageFocus (FUN_18002a2b0 / CLDrlCust: from a page's
  second activation op +0xf4 = 1 / 2, the tool page 0 at once): for an op that exists (19.2), NOT PORTED for a new op. The planes: the page and the save
  take only the planes of the stored drill ops (Cplane Top, Tplane the lathe plane at the origin: lnop_drill_planes_ok); there
  wcsX_to_latheZ / latheZ_to_wcsX keep a value and lathe_to_world((X, 0, Z)) = world (Z, X, 0); other planes refused.

### 14.6 Generation
- cam2d.c gen_lathe_drill_new: the record (lfn_record) and the point (Z, X, 0) from op +0x1208 / +0x1210 (lf_new 2 = the page made it) ->
  `lathe_drill_gen` (formats/lathe_thread_drill.md 2): G0 (Zc, X), Zc -> Zr, G1 to the depth. No start / end-of-operation rapids for a new op
  (as a new Finish; the drill tool's outline for them, MakeDrillingToolGeo, is not ported: the stored drill ops get none either).
- lathe_drill_gen refused every op with op +0x1269 / +0x126a set; now only where bnci_ldrill reads them (+0x126a with an incremental feed
  plane, +0x1269 with an incremental clearance in use) - the stock face search (GetMaxX / GetMinX of the polygon) is still NOT PORTED. A new
  op on a part with stock gets both flags from the From stock checks (14.5): with the defaults (incremental R) it is refused until 1376 is
  unchecked or R made absolute (scene ldrl_fromstock).

### 14.7 Save / project / reopen
mcam_saveops.c: the record (TP counts as millturn ops 3 / 14: op +0x88 = 1, +0x8c = 0, +0xd4 = 1; record +0xf0 / +0xf4 / +0xf8 = 1 / 0 / 0; no
point: 0), op +0x94 dirty, the point entity + its TP kind 1 record 'P' "unnamed drill point" (the Face points' layout; op 3's TP +0xe8 holds an
earlier edit's value - init_tp_ent keeps it from the old TP, a new op's is 0). Stock-after copies not written (as Face / Finish). Project lines:
the generic `P lf_new` / `P lf_opcode` / `P lf_slot` / record patches. Reopened, the op is a stored drill op (gen_lathe_drill: its TP point).

### 14.8 Checks
- `tools/tests/lathe_newop_oracle.py OUT --save` drill cases (feed workaround as 12.8: the group set to From tool, the stored feed typed):
  drl3 (op 3) **MATCH** 2 moves, also after export / reopen / regenerate - with T0303: the slot-310 tool pick is refused (14.4; since 2026-12-16 the pick is taken and the Drill page refuses its lower plane, the case picks T0303); the moves do not
  depend on the tool with tip comp off. drl14 (op 14) **MATCH** 3 moves (T0303 = its own tool), also saved + regenerated. drl14_copy (17028 = y,
  op 14 copied, opens on the Drill page by its op +0xf4 = 1): refused - the copy keeps op 14's axis combination, the pick sets no Tplane, the
  op's Tplane stays the active Top (the same finding as Finish's copy case, 12.8). Finish cases unchanged.
- lathe_oracle.py (stored ops) unchanged: millturn ops 3 / 14 MATCH.
- op_compare scenes ldrl_new (menu, dumps, the T2020 refusal, the op-3 values with T0303, OK, moves, export, reopen, regenerate), ldrl_nopage
  (OK without the Drill page: no point, refused), ldrl_project (op 14's values, project round trip), ldrl_page (the handlers, ranges, greyed
  picks, the cycle -> labels / tabs, the custom page), ldrl_fromstock (the From stock refusal), ldrl_copy (the copy: refused), ldrl_mill_grey,
  ldrl_material (From material X9: refused). Full op_compare 2026-11-28: 112/715 differ - the same 112 files that differ on lathe-new-finish
  (112/706 with its own build), every other normalised output identical to it; the 9 ldrl_* files pass.

## 15 New Lathe Cutoff (opcode 67 = 0x43) (2026-11-28, branch lathe-new-cutoff on lathe-new-drill)
Status: PORT - the command with its cut point pick, the sheet (tool page 2452, Cutoff page 2462), generation through lathe_finish.c lathe_cutoff_gen
(make_final_cutoff_ctour decoded and ported, the retract after the cut), save / project / reopen / regenerate. **The new op is UNVERIFIED against
Mastercam**: the only stored Cutoff on this machine (15.8) sits in a machine group the command refuses; the engine was checked on that stored op
with record-patched planes (15.8). Sources: `decomp/mclathe_all.c` (lathe_cutoff 0x1801a2a20, FUN_1800216f0, CLCutoffTp::lcutoff 0x180021780,
get_cutoff_boundary 0x180021180, bnci_lcutoff 0x180020560, make_cutoff_toolpath 0x1800220e0, make_final_cutoff_ctour 0x180022820, make_cutoff_ctour
0x180021ac0, set_cutoff_cutter_comp 0x1800242d0, Up 0x180020490, wr_cutoff_ctour 0x180024450, wr_cutoff_move 0x1800249b0, CLToolComp::lthcc2_groove_rough
0x1800b0e80 / special_case 0x1800b11f0, CLCutoffProp 0x18001b580.., CutoffPgPrm 0x1801b1c20.., CLTpSheet::CLTpSheet / InitTabPages case 0x43,
reset_lathe_op_prm_defaults case 0x43, FUN_1801c9700, COMPONENTCLASS::MinRad / MinX / Defined, LATHEPROJECTCLASS::PartMinRad / StockDefined),
`decomp/mcmill_all.c` (point_proc_assoc 0x1800722f0, tp_pt_undefined 0x18007ae20), objdump of ~/mastercam-re/files/mclathe.dll (the message map
0x1802e63f0, the CutoffPgPrm vtable 0x180318668, init_lathe_op_prm_defaults' block 0x1804b3690 and its constants, the dropped arguments of
OnInitDialog), mclatheres.dll strings (tools/pe_strings.py: 4712, 4710, 2102, 2164, 3801, 744..749) and template 2462 (exports/mclatheres_dialogs.tsv).
Control -> op field map: cutoff_dialog_fields.tsv. Code: viewer/core_ui/cui_lcutoff.inc (included by cui_lface.c), lathe_newop.c (opcode 0x43 cases,
lnop_cutoff_validate / lnop_cutoff_xtangent), lathe_finish.c lathe_cutoff_gen, cam2d.c gen_lathe_cutoff_new, mcam_saveops.c, lfacedlg.cpp (a fifth
instance), mainwindow.cpp (the gallery's Cutoff, the pick's click / Esc), cui_ops.c (Lathe toolpaths > Cutoff), cui_snap.c (the pick's AutoCursor).

### 15.1 The command and the cut point
- Toolpaths manager MENU 780 > Lathe toolpaths > Cutoff = 3681 -> FT `lathe_cutoff` (decomp/opman_create_map.tsv); the Turning gallery's "Cutoff"
  (occurrence 1). `lathe_cutoff 0x1801a2a20`: IsLatheOpSupported(1, 0x43), MtJobSetupComplete, CheckInsertInLockedGroup (NOT DECODED: taken as
  passed, as Face / Finish / Drill), newOp = 1, `init_operation(op, 0x43)`, lathe_toolpaths_start, `FUN_1800216f0` = CLCutoffTp + `lcutoff`.
- `CLCutoffTp::lcutoff 0x180021780`: vfunc +0x38 = `get_cutoff_boundary 0x180021180`(op, 0, ok): restore_cursor, the prompt
  `LoadString(0x1268)` = mclatheres **4712 "Select cutoff boundary point:"**, in_assoc_mode, `point_proc_assoc`(.., create 1, .., param_6 0, ..);
  Esc -> ok = 0 -> lcutoff deletes the op (DeleteListAndDB, no message). A point -> DatabaseRetrieve, `init_tp_ent(.., 1, 1, type, point, ..)`,
  store_ent_assoc, the op copy's +0xf0 = op +0x88 = 1, +0xfc = op +0x94 = 1, +0x13c = op +0xd4 = 0, UpdateListAndDB; then `edit_lathe_operation(0,
  op, localOp 1, ..)`; OK -> DatabaseRetrieve, UpdateListAndDB, bnci_section; failure -> DeleteListAndDB.
- `point_proc_assoc` (mcmill 0x1800722f0) with create 1 and param_6 0: when the picked entity is a point (class 0x10000) or tp_pt_undefined(type)
  (types I / K / L / O / R / V or none), a NEW point entity is made at the point (create_point_ent) and the type is 'P'; other picks keep the picked
  line / arc with point_proc_ap's type char. Here: a click runs the AutoCursor (geo_snap) and viewer/tp_pick.c (15.9.2) decides: a point entity,
  an intersection or the origin -> the new point 'P' (the stored op 16 of 15.8 has exactly that: its own point entity at op 1's point); a line's
  start / end -> the line kept, '1' / '2'; the other AutoCursor kinds are refused (their kind / t: NOT DECODED). The pick is a mode of its own
  (lco_pick: the live AutoCursor marker, Esc).
- Here: lnop_can_start(0x43) (the lathe group and its +0x11c0 / +0x119c rules, a defaults file with the opcode), lnop_source, the pick, the sheet.

### 15.2 InitOperation and the defaults
- The defaults files' op: LATHE_INCH op 5, LATHE_MM op 8 (opcode 67). Measured (op +, inch / mm): X tangent +0x11c0 0; cut to +0x11c8 0 (front radius);
  entry amount +0x11d0 0.1 / 2.0; retract +0x11d8 2 (incremental), absolute +0x11e0 0, incremental +0x11e8 0.1 / 2.0; peck block +0x11f0 off (type 2,
  0.15 / 3.0 increments); end shape +0x1238 off (radii +0x1240 / +0x1248 0.003 / 0.1, angle +0x1250 pi/4); clearance cut +0x13b0 off (0.1 / 2.0 values);
  "to stock" +0x15a0..2 off; back face stock +0x15a8 0; secondary radius +0x15b0 0, feed / spindle change +0x15b8 / +0x15b9 off, +0x15c0 0.0001 / 0.001;
  lead in / out op +0x888 on; compensation +0x568 0 (computer), +0x56a 1 (Right), +0x56b 2 (roll All); op +0xb80 1; op +0xf4 0.
- `reset_lathe_op_prm_defaults 0x1801d3170` case 0x43: op +0x1270 .. +0x13af := init_lathe_op_prm_defaults' block 0x1804b3690 (2 x 0x80 + the common
  0x40 tail; disassembly 0x1801d2b74 .. 0x1801d2c43): lead in (+0x00 / +0x08) = (-0.0707106781, -0.0707106781) in / (-1.41421356237, ..) mm, +0x38 = 1,
  +0x58 'S', +0x60 0.02 / 0.5; lead out (+0xa0 / +0xa8) = (0, 0.1) in / (0, 2.0) mm, +0xd8 = 1, +0xf8 'S', +0x100 0.02 / 0.5. These replace the defaults
  records' own vectors ((0, -0.1) and (0, 0.1) inch).
- The copy branch (config 17028 = y): lnop_source as 12.2 (no lathe-group part here has a stored Cutoff to copy: not exercised).
- Default tool row: `FUN_1801c9700` has no case 0x43 -> no op -> InitLTool's LAB_1801abf63: row 0.
- `CutoffPgPrm::UpdateCtrlData 0x1801b5bf0` at a tool pick: OKToUpdate 0x1801b4b50 (ToolPrmBase's + the five page pointers that InitPtrs 0x1801b3cf0
  sets from the CLCutoffProp ctor - the sheet's page object exists from the start), SetLToolAngles, ToolOrientChanged -> vfunc +0x18 (vtable
  0x180318668: +0x18 = `CutoffPgPrm::SetDefaultCC 0x1801b53a0`: the page's comp direction member +0x17ba0 (index < 2) = 1 when (op +0x541 == 0 and
  TopTurret) or (op +0x541 == 1 and not TopTurret), else 0 - applied while the Cutoff page exists; its OnInitDialog reloads it from the op) and
  `SetEEVectors(op +0x1270, op +0x1310)` (IntelliSetEEVector, opcode 0x43: the general branch; lathe_newop.c lfn_tool_step).

### 15.3 The sheet (CLTpSheet case 0x43)
The tool page 2452 (edit_lathe_operation's default case, as Finish / Drill) and the Cutoff page `CLCutoffProp` (MCPropertyPage 0x99e = 2462 "Cutoff
Properties"; tab text `LoadString(0x836)` = 2102 **"Cutoff parameters"**, PSP flags 0xa8). InitTabPages case 0x43: op +0xf4 == 1 -> the Cutoff page
first, else the tool page. The tool page's groove / cutoff tools: Make_op_tool covers tool type 2 (lathe_tool.c; CalcToolCenter's groove branch;
a groove tool with lead-tip compensation refused, as before). Measured against the tutorial's stored op_tool_info (lathe_tool_test.c on its ops):
ops 2 / 4 identical, ops 1 / 3 / 16 differ in the orientation (ours 8, stored 1) and the vectors that follow from it - a pre-existing difference of
lathe_tool.c on that part (Q-LNC7), not of the cutoff code.

### 15.4 The Cutoff page (template 2462; cutoff_dialog_fields.tsv)
- Made on its first activation: `OnInitDialog 0x18001db20` (cutoff_dialog_fields.tsv, the order in 15.5): the Tplane copy, the checks / buttons'
  states, the corner index min(op +0x123a, 2) (1 -> |op +0x1240| >= tol; 0 -> op +0x1238 = 0 written), the peck / clearance / chamfer copies,
  `InitializeXTangent` (newOp), the edits' MCReal ranges, the retract radios' enables, the cut-to radios, the comp combos, `InitSecondaryFeedSpeed`.
- Handlers (message map 0x1802e63f0): the retract radios (914 with Absolute, 918 with Incremental), the corner radios (SetCornerCtrls: 1158 with
  Radius), cut to 906 / 907, the clearance / peck / canned text / lead in-out / filter checks (their buttons greyed here), 5300 / 5301 with their rows,
  the comp direction / roll combos, and RunMachineDefChecks for 224 / 231 / 405 / 416 / 420 / 421 (CutoffPgPrm::ValidateFeedrate / ValidateSpindleSpeed:
  lnop_cutoff_validate; a change -> the "Tool Settings Modified" notice). The 405 / 416 labels by units: 744 / 745 "inch/rev" / "inch/min", 747 / 749 mm.
- OK: `OnOK 0x18001e560` -> UpdateData + `MapToOp 0x18001cf90` (the order in cutoff_dialog_fields.tsv; the absolute values through latheX_to_wcsY =
  identity on the measured planes, written only when they differ by more than tol; the peck block copied over op +0x11f0 when 899 is checked - its on
  byte included -, else op +0x11f0 = 0; the chamfer block written with the Chamfer radio: size or angle < tol -> no end shape, a radius -> type 3,
  else 2; the secondary speed's sign rules: !IsCCW, the tool's ActiveSpindle != op +0x541, |op +0x528| >= 90); then op +0x11d8 == 0 ->
  `post_warning(0x1266)` = mclatheres **4710** "Retract moves are currently disabled. If the part is not cut off, a tool crash may occur when the tool
  returns to the home position!" (a notice; the op is made). The page never opened: no MapToOp, the defaults' values stand.
- Greyed: X Tangent Point... (point_proc_2d, prompt 2164: NOT PORTED), Back Face Stock (SetBackFaceStock 0x18001ee40: the group's stock margins
  +0x1709 / +0x1720 / +0x1778: NOT PORTED), Parameters... (CCutChamferDlg 2465), Clearance Cut... (CLClearanceCut 2479), Peck... (GetPeckParams),
  Canned text... (get_cutoff_cantxt), Filter... (CLTpFilter 2513) - NOT DECODED (Lead In/Out...: 19.6); the From stock checks 5297 / 5298 (PartDefined /
  PtToStockDist NOT PORTED; OnInitDialog's clearing of op +0x15a0..2 with no part is not ported: the engine refuses them set); the comp type combo (its
  items: 19.6). The pictures 912 / 913 / 941 are left out. Not ported: op +0xf4 by OnSetPageFocus (as Drill, Q-LND6); the
  Tplane changed since the page was made (MapPointsToTplane): refused.

### 15.5 InitializeXTangent, InitSecondaryFeedSpeed
- `InitializeXTangent 0x18001cc40` (newOp): nothing unless StockDefined(0) or (1) (PolygonDefined 0 / 2, 7.2); the cut point's x; spindle 0 when
  PartMinX(0) < x < PartMaxX(0) (the type-1 component +0x20 = the left stock: its polygon's extents), spindle 1 likewise (the right stock, component
  1 = op +0xb44 / group +0x16b4: lathe_stock.c lathe_op_stock_comp, 2026-12-03), else nothing; r = `PartMinRad`(spindle, x) = COMPONENTCLASS::MinRad(x, x) 0x18000d6d0: YStatus(polygon) == 1 ->
  GetMinY(x, x, -1e30) (the mirrored polygon: refused, as lathe_face.c), not found -> -1e30; ||r| - 1e30| >= tol -> op +0x11c0 = latheX_to_wcsY(r)
  (identity here). Ported with lathe_stock.c (lathe_op_stock, ls_ystatus, ls_get_min_y).
- `InitSecondaryFeedSpeed 0x18001c8c0`: maxY = |Y| of the cut point (1e30 without); newOp and |op +0x15b0| < tol -> op +0x15b0 = |Y| / 2; above maxY ->
  maxY (both written); 225's range [0, maxY]; the feed row from op +0x15c0 (mode = its sign), newOp with a zero feed -> |op +0x310| and its mode; the
  speed row from |op +0x15c8| (mode op +0x15cc), newOp with 0 -> |op +0x328|, mode (op +0x32d == 0); then ValidateSpindleSpeed(prm, prm +0x34) /
  ValidateFeedrate. The CutoffPgPrm's +0x34 is taken as the tool page's (both ToolPrmBase ctors read MaxLatheSpindleRPM(cur_op) when the sheet is
  made; whether either changes later is NOT TRACED: Q-LNC4).

### 15.6 Generation (lathe_finish.c lathe_cutoff_gen; formats/lathe_groove_cutoff.md 2)
- `bnci_lcutoff`: P = the point in the view (Top), P.x -/+ op +0x15a8 (back face stock) by op +0x541. `make_cutoff_toolpath`: Up(P);
  `make_final_cutoff_ctour`: `make_cutoff_ctour` (the plain line, or the end shapes - corner radius, chamfer with / without radii: decoded in full,
  lathe_groove_cutoff.md 2.3), **lthcc1 'G'** and **lthcc0 'C'** (lathe_toolcomp.c: 'C' takes lthcc0's non-'F' order - OffsetCtourInfo, the
  ccomp_pock fallback refused when reached; lathe_toolcomp.md 10 - the mode is read only for 'G'), `lthcc2_groove_rough` (special_case for end lines),
  the end y by orientation group with the front edge (prm +8 front / back radius), the start pulled back to P.y, the lead in amount (along the chamfer
  for type != 1, a line inserted before an arc). Then enter_contour (op +0x888 vectors: lnw_ee_vec), wr_cutoff_ctour (lines G1 / arcs G2 / G3 at op
  +0x310), exit_contour, and **the retract** (prm +0x18): 1 -> G0 to Y |prm +0x20| * Up, 2 -> G0 to |prm +0x28| * Up + P.y, at the last NCI x.
- `cutoff_comp_tool_width` / `_rad` are used only by the clearance cut (compute_clearance_cut): not reached by the defaults; the clearance cut is
  refused. `PtToStockDist` is read only with the "to stock" switches: refused when set.
- Refused (lathe_cutoff_gen, with the reason): compensation other than computer (in control / wear / reverse wear: enter_contour's G41 / G42 NOT
  PORTED; off: not checked), the clearance cut, pecking, canned text, the feed / spindle change at a radius, the "to stock" switches, stock mode 2
  (op +0xb80), surface-speed feed, the reference point return (op +0x292), the filter (op +0x2d2), planes other than the measured ones, a lead in /
  out other than a user vector at the op feed. No start / end-of-operation rapids for a new op (as Finish / Drill); a stored Cutoff gets none either
  (gen_lathe_cutoff does not call lathe_rapid.c; its GetPlungeDirection for the cutoff is NOT PORTED).

### 15.7 Save / project / reopen
mcam_saveops.c: the record, op +0x88 = 1, +0x8c = 0, +0xd4 = 1 (as the stored op 16), op +0x94 dirty, the new point entity at the cut point (its z =
the picked point entity's) + its TP kind 1 record 'P' in op 16's layout (no name, +0xd8 / +0xe0 -1e38 / 1e38, +0x140..+0x158 -1e38, +0x160 i16 -1).
Stock-after copies not written (as the others). Project: the generic lf_* lines and the cut point as the op's HOLE line. Reopened, the op is a stored
Cutoff (gen_lathe_cutoff: its TP point).

### 15.9 Additions 2026-12-03 (branch lathe-cutoff2)
#### 15.9.1 The B axis in Make_op_tool (Q-LNC7)
- `SetOpAngles 0x180159950` (SetLToolAngles): TurningOpUsesBAxis 0x1801780f0 (the op's combination op +0x11bc has a rotary component on WCS axis 3
  or 9) -> LATHETOOLCLASS +0xbc8 = op +0x520, +0xbd0 = op +0x528, +0xbd9 = op +0x531, +0xbd8 = op +0x531 ? op +0x530 : `QuadrantFromOrientation
  0x180154450`(Orient(1, 1, 1)), +0xbe0 = 0; otherwise all 0 and +0xbe0 = op +0x2b3; both: +0xbdc = op +0x11bc. `Orient 0x180153db0`(p1, p2, p3) ->
  `ModifyOrient 0x180152a50`: p3 = 1 -> `ModifyToolOrientAutomatic 0x180152a90` (the machine's axis combination, GroupByClass(2), MatchParams(2,
  0x3e9 / 0x3eb), the angle +0xbc8 + the turret angle +0x768), else `ModifyToolOrientWithUserDefinedQuadrant 0x1801531f0` (ToolQuadrantToOrientMap
  FUN_18028ad30); `UpdateOrientFromOrientAngle 0x18015d360` when |+0xbd0| > 90 (CanForceTurningOrient 0x18014da80). Get_ltool_rec 0x18014f920
  recomputes +0xbd8 (bd8 != 0, !bd9); CalcToolCenter 0x18014d0f0's quadrant tail switches on +0xbd8; TurretAngle 0x18015cda0 = +0x768 + +0xbc8 +
  OffsetAngle(Orient(1, 0, 0), +0xbd8). GetToolProperty 0x1801ab7f0 then writes op +0x520 / +0x528 / +0x530 / +0x531 from the class.
- Cause of Q-LNC7: TUTORIAL #1 ops 1 / 3 / 6 / 16 / 21 are on combination 9081 (B Axis, WCSAxis 3) with op +0x520 = 90: the base orientation 8 is
  turned by the automatic rule into quadrant 1 and the map gives orientation 1 (stored). Ported in lathe_tool.c (Ls state, orient_s, set_op_angles,
  lt_op_angles) with the context from the part's machine (lathe_axis.c la_tool_auto_orient / la_lt_ctx_angles; `cam_cli PART ltoolctx OPID`); used by
  the tool pick (lathe_newop.c lfn_tool_step: op +0x520..+0x531 from the class), the page updates (cui_lface.c tool_ctx) and the groove facts (cam2d.c).
- Corpus (every stored lathe op with a tool, 75 ops in 992 files, scratch run): TUTORIAL #1 ops 1 2 3 4 6 16 byte-identical, op 21 differs only in
  op_tool_info +0x261 (the spindle SetOpActiveSpindleFromAxisCombo writes after Make_op_tool); millturn ops as before (the tool page's edits);
  lathe.mcam_8 ops 1 / 2 and the LATHE_INCH / LATHE_MM .mcam-operations ops: combination 42 has "Lathe B Axis Arm" (WCSAxis 3), so a 2017 pick writes
  op +0x530 = the quadrant (ours 1 / 2) where those files hold 0 (files converted from older releases; their tools were not picked in 2017) - every
  other byte as before. tools/tests/lathe_tool_test.sh: the tutorial ops (exact / edited spindle), lathe.mcam_8 as "noquad".
#### 15.9.2 The associative point pick (Q-LNC1; viewer/tp_pick.c, shared with the Drill Point... pick of Q-LND4)
- `point_proc_ap 0x1804eabc0` -> FUN_1804eaab0: the type char = MCEvent +0xd8, which `MCEvent::SetupPointEvent` (mastercam.dll 0x1802efad0) sets to
  the aPoint's kind byte (aPoint +0), 'R' when aPoint +0x58 is set; the point = MCEvent +0xe0 (aPoint +8). The kind from FUN_1804e1bb0 (codes 1 'O'
  no entity, 2 'C', 3 'E', 4 'I' two entities, 5 'M', 6 'P', 7 'L', 8 'R', 9 'U', 10 / 0x15..0x1a 'K', 0xb 'V', 0x1f '1', 0x20 '2'), with
  aPointSaveEntSel(slot 0) unless K / O / V; decoded with t (dl_search_fast): a point 'P' t 0, a line start '1' t 0 / end '2' t 1.
- `point_proc_assoc` (create 1, param_6 0): tp_pt_undefined(kind) (I K L O R V) or a point entity -> a new point, 'P'; otherwise the entity of the
  event's slot 0 (get_ent_from_eptr) is kept with the kind and t = the slot's t (+0x30 / +0x38) -> init_tp_ent: TP +0xb0 = toupper(kind), +0xb8 /
  +0xc0 = t, +0xc8 / +0xd0 the source; store_ent_assoc.
- Here: point entity / intersection / origin -> the new point 'P' (its z = the snapped point's: CamParams.lco_z); a line end -> TP '1' / '2' on the
  line (CamParams.lco_type / lco_src / lco_t, project lines `P lco_*`), the save writes init_tp_ent's layout on the line; arc ends, centres,
  midpoints, quadrants, nearest, free positions: refused (kind / t NOT DECODED). Unverified against a stored TP with '1' / '2' (none in the corpus).
#### 15.9.3 X Tangent Point... (Q-LNC5)
- `CLCutoffProp::OnTangentBtn 0x18001ea00`: prompt mclatheres 0x874 = 2164 "Select tangent point.", `point_proc_2d` (mclathe 0x1800267a0: point_proc
  with 'K' = any AutoCursor point, its position; clean_pt = a repaint; world_to_view(GetActiveViewNo(3) = the WCS)), V2ToV3, wcs_to_lathe(op +0x6d0,
  op +0x570) -> its X into the page's +0x12658 (902). Here (lco_pick 2, the sheet hidden): the op's planes are the measured ones (lc_init), the WCS
  must be Top (else refused), X = the point's y. Escape keeps the value.
- Back Face Stock and Parameters... (2465): 15.10 (lathe-cutoff3). Clearance Cut... (2479), Peck..., Canned text...,
  Filter... (2513), the From stock checks: still greyed (their dialogs / PtToStockDist NOT DECODED; the engine refuses their switches).

### 15.10 Additions 2026-12-03 (branch lathe-cutoff3)
#### 15.10.1 Back Face Stock (Q-LNC5; lathe_axis.c la_back_face_stock)
- `CLCutoffProp::OnBackStockPb 0x18001d670`: `SetBackFaceStock 0x18001ee40` returns 0 -> post_warning(0xed9) = mclatheres 3801 "Unable to compute
  back stock amount from stock definition.\n Stock must be cylindrical with left/right margins defined."; 1 -> the page's +0x16c30 (903) set.
- SetBackFaceStock: the page's machine (+0x18588) must exist; spindle = OpActiveSpindle(NULL) (cur_op +0x541); `CCNCMachine::ActiveStock
  0x180066470` = `ActiveComp 0x180066190`(type 1, spindle) = `FindComponentsByType 0x180069090` from the MachineBase
  (`CMachineComponent::FindComponentsByType 0x18008aca0`: pre-order - the component, its first child (ent idns +0xc), its next sibling (+4); the
  base's own siblings are not walked) -> the first component of Type (params +0x7c) 1 whose `ActiveSpindle(CMachineComponent) 0x1800663f0` =
  `ActiveSpindle(CComponentGroup) 0x180066320`(its Group, +0xa80) is the spindle. The group: class 1 type 1000 / class 2 type 0x3ea / 0x3eb -> 0;
  class 1 type 0x3e9 / class 2 type 1000 / 0x3e9 -> 1; else 0xff.
- +0xa80 is set by `CMachineComponent::SetGroup 0x18008f410` on a group's first component and (recursively) all of its children. In the file: the
  Machine (ASSOC 22) body +0xe30 = the base component, +0xe34 = the first group (ASSOC 13); a group's body +0x80 = its first component, +0x88 = the
  next group; its params chain (ASSOC 21: class +0, type +4) from body +0x7c. A component that is no group's first inherits its parent's group.
  (The component's MdComponentId +0x218 / group +0xa5 hold 1 for every record in the corpus - not the link.)
- Then `CMachineComponent::GeoType 0x18008b7c0` (params +0x248) must be 4 (cylinder) and the active machine group (OMgetActiveMachineGroup) +0x1709
  != 0 -> +0x1720 (spindle 0) / +0x1778 (else) (McGrpLathe g1709 / g1720 / g1778, mcam_load.c).
- Results (tools/tests/lathe_axis_test.sh, `cam_cli PART lbackstock SPINDLE`): lathe.mcam_8 +0x1709 = 0 (refused); millturn spindle 0 +0x1709 = 0,
  spindle 1 no stock component; TUTORIAL #1 spindle 0 -> 0.125, spindle 1 its stock component GeoType 6 (refused). No stored op holds a value made
  by the button, so there is no oracle beyond the decode.
#### 15.10.2 The Cutoff Chamfer dialog (2465, CCutChamferDlg; page 2 of the cutoff table, lface_sub 2)
- `OnChamferBtn 0x18001d7e0` (enabled with corner Chamfer, SetCornerCtrls): the page's angle (radians) x 57.29577951308233 -> `FUN_180007280`
  (DoModal; IDOK copies back angle, height-mode byte, size, top r, bottom r), then x 0.01745329251994329.
- Controls (DoDataExchange 0x180007470): 935 angle [0, 90], 944 height, 931 width, 939 top radius, 937 bottom radius ([0, 1e30]); radios 927 Width
  / 923 Height (+0x5d78 = op +0x1258). OnInitDialog 0x1800077f0: width mode -> width = size, height = HeightFromWidth(size, angle), 931 on / 944
  off; height mode the other way. `HeightFromWidth 0x180007590` = w / tan(a), `WidthFromHeight 0x180008040` = tan(a) * h, both 0 for a <= 0 or
  a >= 90. OnWidthRb 0x180007d00 / OnHeightRb 0x180007760 / OnKillfocusAngleEd 0x180007b20 / HeightEd 0x180007ba0 / WidthEd 0x180007c00 recompute
  the other side; `OnOK 0x180007c50`: size = the height (mode 1) or the width; mode = IsDlgButtonChecked(923).
- `SwapRadius 0x180007e80` (OpActiveSpindle != 0): the top / bottom radius edits and labels (939 / 937, 947 / 948) swap rows - ported (LNC-4
  answered: lcut_ctl_y; the Qt sheet moves them).
- Not ported: `OnChamflinePb 0x180007610` (Select Chamfer Line...: FUN_18003b940 = select_ent with prompt 4640 "Select line defining cutoff
  chamfer:", the line's vector from the picked end, world_to_view(op +0x6d2), RemoveWCSOriginFromPt3D; angle = acos(|y| / |v|), width / height =
  the components): greyed. the picture 1133 (bitmap 0xa9c / 0xa9b): left out.
#### 15.10.3 The Clearance Cut dialog (2479, CLClearanceCut; page 3, lface_sub 3)
- 904 enabled by the 1197 check (`OnClrCutCb 0x18001d890`); `OnClrCutPb 0x18001d8c0` -> `FUN_18000ac40`(page +0x18650 X increment, +0x18658 Z
  increment, +0x18660 entry, +0x17bb8 From stock, +0x185e0 the 0x48-byte peck block): DoModal, copied back on IDOK only.
- `DoDataExchange 0x18000ab70`: 865 entry, 942 X increment, 943 Z increment (MCReal [0, 1e30]), 899 the peck check (+0x5d98), 5297 From stock
  (+0x5da0). `OnInitDialog 0x18000ae90`: the check = the block's on byte, 940 enabled by it; PartDefined(OpActiveSpindle) == 0 -> 5297 off (here
  greyed: PtToStockDist NOT PORTED). `OnPeckCb 0x18000b030`, `OnPeckPb 0x18000b060` = GetPeckParams(0, the block), `OnOK 0x18000afd0`: the block's on
  byte = the check. The page's MapToOp writes them to op +0x13b8 / +0x13c0 / +0x13c8 / +0x15a2 / +0x13d0 (with 1197 on).
#### 15.10.4 The Peck Parameters dialog (2466, CLathePeck; page 4, lface_sub 4)
- `GetPeckParams 0x1800d99e0`(show 1163, prm_lathe_peck *): DoModal on a copy, copied back on IDOK. From the page: `OnPeckBtn 0x18001e5e0`(0,
  +0x18598), then the block's on byte 0 -> 899 off, 900 greyed (also after Cancel); 900 enabled by 899 (`OnPeckCb 0x18001e640`).
- prm_lathe_peck (0x48): +0 on, +2 i16 mode (1 number, 2 depth, 3 depth + last increment), +4 first plunge only, +6 i16 number, +8 depth, +0x10
  last increment, +0x18 i16 retract (0 / 1 absolute / 2 incremental), +0x20 absolute, +0x28 incremental, +0x30 i16 dwell (0 none / 1 all / 2 last),
  +0x38 dwell time, +0x40 i16 seconds 0 / revolutions 1.
- `DoDataExchange 0x1800d9710`, `OnInitDialog 0x1800d9c50` (number < 1 -> 1, mode 0 -> 1, depth / last increment <= 1e-4 -> 1e-4; the retract check
  = |the shown amount| >= tol for mode 1 / 2), `EnablePeckCtrls 0x1800d98c0` / `EnableRetrCtrls 0x1800d9950` / `EnableDwellCtrls 0x1800d9840`, the
  Abs / Inc radios show the stored amount (`OnRetractAbsRb 0x1800da170` / `OnRetractIncRb 0x1800da1d0`), `OnKillfocusRetractAmtEd 0x1800d9f50`
  stores it, `OnOK 0x1800d9fc0` (on = 1; with incremental retract and |depth| < tol: on = 0).
- The engine still refuses op +0x11f0 (output_peck_moves 0x180022fb0) and the clearance cut (compute_clearance_cut 0x180020700): NOT PORTED.

#### 15.10.5 Stock mode 2 (Q-LNC2, part)
- `make_cutoff_toolpath 0x1800220e0`: op +0xb80 == 2 -> BOUNDARYCLASS::CopyGeo of the stock boundaries by OpActiveSpindle / PolygonDefined and the
  project flags +0x244..+0x247; the copies are read only by `PtToStockDist 0x1800202c0` (prm +0x3e0..+0x3e2 = the From stock switches, still
  refused). No longer refused: TUTORIAL #1 op 16 now runs with its stored stock mode (lathe_cutoff_test: the 5 cut moves equal the stored ones).
  Op 16 unpatched still stops at its Cplane origin (-1.5434: XY_to_lathe NOT DECODED) and op +0x292 (SendLToolHome 0x180114f90 /
  calc_lathe_ref_pt 0x180115c10, shared by every lathe engine: NOT PORTED).
#### 15.10.6 Decode notes for the next steps (read, NOT PORTED; handoff 2026-12-03)
- `wr_cutoff_ctour 0x180024450`(op, prm, ctour, n, end y, canned_pt_rec[] (0x40 each: p_2d at +0, y +8, the 1025 text ids at +0x12), count,
  ok): sign = (ctour[1].y > 0 ? 1 : -1); with peck on (prm +0x30) and the last record not an arc ('A' at rec +0x21) and |x(n) - x(n-1)| <= tol: n
  -= 1. The canned index starts at 8 when count <= 0 (none), else 0. Per record i = 1..n: gcode = (rec +0x19 != 'L') + 1; for a line: write every
  canned point not yet written whose sign * y >= sign * rec.y with wr_cutoff_move(G1, its text ids) - except the first canned point at prev_nc_pt
  (within tol, and fmt +0x292e < 4): then the last NCI record is re-read (bnci_bytes / bnci_read_from_disk), its canned text written before it
  (bnci_wr_l1025) and re-written; then wr_cutoff_move(gcode, rec). For an arc: the canned points on it first (bnci_wr_l1025 + CLNciFmt::wr_arc_move
  to the point, centre rec +0x10, direction rec +0x18), then wr_arc_move to the record. After the loop, peck on and n reduced:
  output_peck_moves(op, prm +0x30, 0, rec n, rec n_orig, end y, canned, count, &index, ok).
- `wr_cutoff_move 0x1800249b0`: the secondary feed / spindle change (op +0x15b8 / +0x15b9 at radius op +0x15b0; once, flag this +0x92): a G1 that
  crosses the radius is split there (wr_lin_move to the crossing), a spindle change writes bnci_wr_l4(0, +/- |op +0x15c8| (op +0x15cc), sign of
  op +0x328, radius); later G1 moves use op +0x15c0 as the feed. The 1025 text ids (param_5) go out first (bnci_wr_l1025). Minimum step: 0.01 in /
  0.25 mm.
- `output_peck_moves 0x180022fb0`: mode != 3: find_n_peck_cuts 0x1800210b0 (mode, number, depth, y(start) - end y, sign -> count, step); each peck
  y = (count - k) * step + end y; mode 3: y -= ((1 - t) * depth + t * last inc) * sign with t = (start.y - y) / (start.y - end y), clamped at the
  end y. Canned points passed on the way are written; dwell 1 = every peck, 2 = only at the end (|p - end| < tol); output_one_peck_move
  0x180022e10 (retract unless the last peck: prm +0x18 != 0). At the last peck the remaining canned points and (crossing y = 0) the end point.
- `compute_clearance_cut 0x180020700`(prm, ltool, cc, side, P, &a, &b, &c): Up(P) (negated for side 1); with prm +0x3e2: d = PtToStockDist(P);
  a = (P.x + up' * prm +0x200, P.y + up * prm +0x208 + d); b.x = a.x; b.y = P.y (prm +0x7a 0) / P.y - |prm +0x80| * up (1) / P.y - tan(pi/2 -
  prm +0x90) * |prm +0xa0| * up (else, prm +0x98 0) / P.y - |prm +0xa0| * up; then b.y -= up * prm +0x1f8; computer comp: cutoff_comp_tool_width
  0x180020a40 (test_if_backside) and cutoff_comp_tool_rad 0x180020960 (code 1 / 7 (mask 0xfffa): y - r else y + r; codes 1&side 1 / 4&side 0:
  x -= 2r; 2&side 0 / 3&side 1: x += 2r); c = a.
- `make_cutoff_toolpath 0x1800220e0`: stock mode 2 CopyGeo (15.10.5); P's stock distance with prm +0x3e1 (PtToStockDist 0x1800202c0); the
  retract after the cut (prm +0x18 1 / 2) written with wr_cutoff_move G0 at op +0x378 with this+0x18 +0x250 = 0 around it.
- Op 16 unpatched: SendLToolHome 0x180114f90 (op +0x292; Cutoff with op +0x11d8 == 0 returns at once) and calc_lathe_ref_pt 0x180115c10; the
  Cplane origin: XY_to_lathe / RemoveWCSOriginFromPt (op +0x6d0) as used by wr_cutoff_move.
### 15.11 The Cutoff NCI functions, ported (2026-12-03, branch lathe-cutoff4)
- `viewer/lathe_cutoff.c` (header lathe_cutoff.h) ports, as written in mclathe.dll (CutoffTp.cpp): `wr_cutoff_ctour 0x180024450`,
  `wr_cutoff_move 0x1800249b0`, `output_peck_moves 0x180022fb0`, `output_one_peck_move 0x180022e10`, `find_n_peck_cuts 0x1800210b0`,
  `compute_clearance_cut 0x180020700` with `cutoff_comp_tool_width 0x180020a40` / `cutoff_comp_tool_rad 0x180020960`, and `Up 0x180020490`.
  RemoveWCSOriginFromPt / AddWCSOriginToPt (mcmachinedef 0x1800edcc0) are ported for views 0 / 1 (world_to_view = the identity, Mastercam.dll
  0x180341b30); other views refuse. The NCI writers are a sink (`LcoNci`: wr_lin_move, wr_arc_move, bnci_wr_l1025, bnci_wr_l4, wr_dwell_ss,
  the 1025-before-the-last-record rewrite, prev_nc_pt, the last gcode), so the same code runs in the app and in the oracle.
- **Oracle** `tools/tests/lathe_cutoff_dll_oracle.sh`: tools/peloader `--lcut` (tools/peloader/mclathe_cut.c) loads the real mclathe.dll
  (+ mcmachinedef, mccore, systypes, mcce, the VC 2013 runtime), patches CLNciFmt::wr_lin_move 0x1800c27c0 / wr_arc_move 0x1800c1910 /
  wr_dwell_ss 0x1800c1f40 and the bnci_* imports with recorders, sets tol / prev_nc_pt / cur_op / pNciBinFileClass and calls the five functions
  by their exports on the cases of `tools/tests/lathe_cutoff_cases.py`; `tools/tests/lathe_cutoff_unit.c` runs the port on the same cases with the
  same recorder (`lathe_cutoff_case.h`). Result: **284 cases, 310 calls, 918 writer calls: equal bit for bit** (L4 21, 1025 98, dwell 118, the
  1025 rewrite 1, arcs 6; peck modes 0..3, dwell 1 / 2, retract types, the secondary feed / spindle crossing in both directions, metric / inch,
  clearance with every end-shape type and computer compensation on every tool orientation / side).
- **The engine** (lathe_finish.c lathe_cutoff_gen) now follows make_cutoff_toolpath 0x1800220e0 after the contour: the clearance cut (prm +0x1f0:
  compute_clearance_cut; a.y / c.y raised to rec 1's y when |a.y| < |rec1.y|; G0 a, G1 b or the clearance peck block prm +0x210 (output_peck_moves,
  index 8), G0 c), enter_contour, this +0x90 = 1, wr_cutoff_ctour (with pecking prm +0x30 and the secondary feed / spindle op +0x15b8 / +0x15b9),
  exit_contour, the retract with wr_cutoff_move G0. The NCI records other than moves (1025 canned text, 4 spindle change, 1009 dwell) are LfinMove
  entries with `nci` set (lathe_finish.h); the move lists of cam2d.c skip them. No longer refused: pecking, the clearance cut, the feed / spindle
  change at a radius. Still refused: canned text (op +0x1418, load_cantxt), the From stock switches (op +0x15a0..2, PtToStockDist), lead in / out
  other than a plain vector, a tool plane with an origin, views other than Top.
- **The view origin**: the Cplane / WCS origin (op +0x720 = view op +0x6d0 +0x50) enters the Cutoff only through Up / wr_cutoff_move's crossing
  radius / compute_clearance_cut (RemoveWCSOriginFromPt) - bnci_lcutoff's P is world_to_view of the point, no origin removed - so a view origin is
  accepted now (the tool plane's origin op +0x5c0, which XY_to_lathe subtracts for the NCI, must still be 0).

### 15.12 The reference points (calc_lathe_ref_pt), shared by the lathe engines (2026-12-03)
- `calc_lathe_ref_pt 0x180115c10`(op, start, p, &out): out = p. Start (param 1, op +0x150): w = world_to_view(op +0x158); RemoveWCSOriginFromPt3D
  (mcmachinedef 0x1800edc50) when op +0x2b0 bit 0x01; bit 0x02 sets x (+ p.x when bit 0x01... as written: the incremental flag of the start
  point is bit 0x01), bit 0x04 sets y. End (op +0x292): op +0x298 the same way with bits 0x20 / 0x40, incremental with bit 0x10.
- Start: `init_prev_lathe_prms 0x1800bfcb0` sets fmt +0x292b = op +0x150; `add_rapid_from_prev_pt 0x1800bdc90` (LAB_1800bdfaa) with +0x292b:
  ref = calc_lathe_ref_pt(op, 1, target); add_rapid_pts(prev_nc_pt, ref); G0 to ref (gr_lin_move, flags 0); +0x292b = 0; then
  add_rapid_pts(prev_nc_pt, target). From the home position (WriteHomePosPts) the home moves go to ref first.
- End: `SendLToolHome 0x180114f90` (Cutoff with op +0x11d8 == 0 returns at once): with op +0x292, ref = calc_lathe_ref_pt(op, 0, prev_nc_pt),
  fmt +0x2940 = 1, wr_lin_move G0 to ref; then the ComponentsDefined home path. add_rapid_from_prev_pt with +0x2940 and prev_nc_pt not at home
  goes to LAB_1800bdfaa: add_rapid_pts(prev_nc_pt, ref) (CalcRapidPts' corners, 0x200) before the G0.
- Ported in `viewer/lathe_rapid.c` (calc_lathe_ref_pt, add_rapid_pts, the start and end branches; checked on op 16 only) for every engine that calls
  lathe_start_end_rapids (Face, Finish, Rough, Groove, Cutoff, Drill, the new ops); the engines' own op +0x292 refusals are gone. Refused (NOT
  PORTED): the start reference point at prev_nc_pt (add_rapid_to_tool_change / the direct bnci_wr_llin), the end reference point from the home
  position, and an end G0 that moves in both Z and X (wr_lin_move's GetPlungeDirection split, not modelled).
- **Op 16 unpatched** (TUTORIAL #1 TURNING TOOLPATHS, no record patch: the Cplane origin -1.5434 and op +0x150 / +0x292 as stored): ours
  G0 (0.125, 10), G0 (-3, 10), G0 (0.125, 10), G0 (0.125, 1.375), the 5 cut moves, G0 (0.125, 1.275), G0 (0.125, 2.4); stored G0 (-3, 10),
  G0 (0.125, 10) [0x200], then the same. **The cut and the end reference point equal the stored NCI bit for bit; the start has one extra G0**:
  the previous op (op 6, Lathe Point, the same tool T3: no tool change) ends at (0.125, 2.4), and our add_rapid_pts(prev, (-3, 10)) gets one
  CalcRapidPts corner (0.125, 10) where Mastercam writes none (KNOWN, not traced: CalcRapidPts with this B-axis tool's boundary).
  What made the rapids reach op 16:
  - the tool outline of a B-axis tool (op +0x520 = 90): lathe_toolgeo.c's ModifyToolOrientAutomatic 0x180152a90 now takes the machine lookups
    of lathe_tool.c / lathe_axis.c (la_lt_ctx_angles -> la_tool_auto_orient: LToolMachineGroup mccore 0x1803cb940) through LtgIn.have_ctx /
    auto_grp, and GetXlateVector 0x18017fe80 with two-point compensation (CompStatus 3) calls lathe_tool.c's port (lt_tool_xlate_vector:
    Get_ltool_rec, FUN_1801c20e0 / FUN_1801c2290, Rotate_ltool_rec, the box corner by Orient(1, 1, 0));
  - the previous op's end point (FUN_1801140f0 -> lathe_to_XY 0x1800ee240 = lathe_to_wcs 0x1800ee270 with param_5 false): view_to_world(tool
    plane) + the tool plane's origin, then world_to_view(view) - the view's origin is not read, so it no longer refuses (a tool plane origin
    still does);
  - GetPlungeDirection 0x1800bcb30 for the Cutoff (0x43): is_turret_top(op +0x540) != 0.
- `cam_cli` with `LATHE_NO_RAPIDS=1` (ours, for the engine tests) leaves the start / end rapids out: lathe_cutoff_test.sh's closed-form cases
  check the engine's moves alone.
### 15.8 Checks
- Stored Cutoffs searched (over ~/mastercam-re/files, the shared Mcam2017 folder, <mastercam-samples>, tools/tests/screenshots/PARTS:
  1133 files read): opcode 67 only in LATHE_INCH / LATHE_MM (.mcam-defaults / .mcam-operations) and **TUTORIAL #1 TURNING TOOLPATHS.mcam op 16**
  (emastercam-training 2017 Mill-Turn). That op: stored NCI G0 (-3, 10), G0 (0.125, 10) [flag 0x200], G0 (0.125, 1.375), G1 (0.125, 1.275), G1 (0.125,
  -0.040919), G1 (0.125, 0.059081), G0 (0.125, 1.275), G0 (0.125, 2.4) [the reference point] (Z, X); its prm block equals LATHE_INCH op 5's except
  the lead in vector (0, -0.1) and op +0x15d0; comp direction Left; Cplane / WCS origin (-1.5434, 0, 0); op +0x292 = 1; op +0xb80 = 2.
- `tools/tests/lathe_cutoff_test.sh`: op 16 with the planes' origin, op +0x292 and op +0xb80 patched (cam_cli --rp): its 5 cut moves equal the stored
  moves 3..7 **bit for bit** (2 leading / 1 trailing stored G0 set aside: start of operation, reference point). Closed-form cases (retract absolute /
  none, entry amount 0, lead in / out off, back face stock, X tangent, back radius) derived from the decode, a corner-radius case as a regression lock
  (lthcc1 'G' not derived by hand), and the refusals. LATHE CUTOFF TEST OK.
- `tools/tests/lathe_oracle.py` with the tutorial part added to the local run: op 16 REFUSED (stock mode 2; also its planes and reference point);
  every other op unchanged (lathe.mcam_8 1 / 2, millturn 1 / 2 / 3 / 4 / 5 / 8 / 14 MATCH, millturn 7 refused).
- `tools/tests/lathe_newop_oracle.py --save`: case cut16 (op 16 rebuilt through the command) **REFUSED**: the tutorial's active machine group is not a
  lathe group (op_group +0x19e8 = 0): Lathe toolpaths > Cutoff is greyed there (lfn_lathe_group). So **the new-op path is UNVERIFIED**: no lathe-group
  part on this machine holds a Cutoff. The Finish / Rough / Drill cases unchanged (rgh1 CUT-MATCH / MATCH, rgh2 CUT-MATCH (after reopen: the start G0
  of context, 13.8), rgh_mt2 / fin5 / fin8 CUT-MATCH, fin4 / drl3 / drl14 MATCH, fin4_copy / drl14_copy refused).
- op_compare scenes lcut_new (menu, a midpoint pick refused, a point entity taken, dumps, comp Left, OK, export, reopen, regenerate: the same 5 moves),
  lcut_page (ranges, radios, secondary rows, greyed controls, the feed change refused at OK, retract None -> 4710), lcut_project, lcut_corner,
  lcut_nopage, lcut_esc, lcut_mill_grey, lcut_material.
- Full op_compare 2026-11-28: 112/735 differ - exactly the 112 files that differ on lathe-new-drill (its merge run 112/726); the 9 lcut_* files pass.

## 17 New Lathe Thread (opcode 63 = 0x3f) (2026-11-28, branch lathe-thread on lathe-new-cutoff)
Status: PORT - the engine (formats/lathe_thread_drill.md 7), the thread tools in Make_op_tool, the command, the sheet (tool page 2452, Thread shape page
2457, Thread cut page 2458), save / project / reopen / regenerate. **UNVERIFIED against Mastercam**: no Thread op with stored NCI exists on this machine
(lathe_thread_drill.md 7), and no lathe-group part holds a Thread (no lathe_newop_oracle.py case). Section 16 is left to the Groove branch. Sources:
`decomp/mclathe_all.c` (lathe_thread 0x1801a44d0, CLThreadTp::lthread 0x18013f980, CLThreadShape 0x180139070 .. 0x18013c990, CLThreadCut 0x180136060
.. 0x180137ac0, ThreadShapePgPrm / ThreadCutPgPrm 0x1801b22c0 .., CLTpSheet::CLTpSheet / InitTabPages case 0x3f, reset_lathe_op_prm_defaults,
FUN_1801c9700, Make_op_tool / Orient / CalcToolCenter / Get_ltool_rec / SetInfo, the THDINSERTCLASS getters), mcmachinedef.dll (CCNCMachine::DoThread*
/ DoFirstStart* 0x180073d10 .. 0x180074df0, CtrlLatheCannedCycles 0x180072f70; Ghidra project ghidra_mdef), mccontrol.dll (CCNCControl::GetCycles_L
0x180036c50, AddNcCycles 0x1800317a0), mccore.dll (Real2Str 0x18036bb20 disassembled: sprintf "%*.*f" at 0x180d48c50, StripTrailing0s 0x18036bc00),
the message maps read from mclathe.dll (0x18030dc20 shape, 0x18030c720 cut: the AFX_MSGMAP_ENTRY tables GetThisMessageMap points to), templates
2457 / 2458 (exports/mclatheres_dialogs.tsv), strings mclatheres.dll (tools/pe_strings.py: 2029 .. 2032, 2038 / 2040 / 2042, 2050 .. 2062, 2105, 2107,
735, 741, 742). Control -> op field map: thread_dialog_fields.tsv. Code: viewer/lathe_thread.c (engine), viewer/core_ui/cui_lthread.inc (included by
cui_lface.c), lathe_tool.c (the thread tool), lathe_newop.c (opcode 0x3f cases), mcam_load.c (control page 10), cam2d.c gen_lathe_thread,
mcam_saveops.c, lfacedlg.cpp (a sixth instance), mainwindow.cpp (the gallery's Thread), cui_ops.c (Lathe toolpaths > Thread).

### 17.1 The command
Toolpaths manager MENU 780 > Lathe toolpaths > Thread = 3678 -> FT `lathe_thread` (decomp/opman_create_map.tsv); the Turning gallery's "Thread"
(occurrence 1). `lathe_thread 0x1801a44d0`: IsLatheOpSupported(1, 0x3f), MtJobSetupComplete, CheckInsertInLockedGroup (NOT DECODED: taken as passed,
as the other lathe ops), newOp = 1, `init_operation(op, 0x3f)`, lathe_toolpaths_start, FUN_18013f910 -> `CLThreadTp::lthread 0x18013f980`:
`edit_lathe_operation(0, op, localOp 1, ..)` at once - **no chaining, no pick** (a thread has no geometry: bnci_lthread reads the record alone);
OK -> DatabaseRetrieve, the op copied back, UpdateListAndDB, bnci_section; failure -> DeleteListAndDB.

### 17.2 InitOperation and the defaults
- The defaults files' op: LATHE_INCH op 3, LATHE_MM op 6 (opcode 63). Measured (inch): OD (op +0x11c8 1), 20 TPI (op +0x11d0 -20), major 0.25 / minor
  0.1887, start 0 / end -1, angles 30 / 60, NC type Canned (op +0x1238 1), first cut 0.01, 5 cuts by number (op +0x12ab 1, +0x12a8 5), equal area,
  accel 0.2 (not computed), clearance 0.1, spring cuts 1, lead-in 29 deg, op +0x310 10 (= 200 rpm / 20 TPI: UpdateFeedrate), op +0x328 (i32) 200,
  op +0x88 / +0x8c / +0xd4 0, record +0xf0 / +0xf4 / +0xf8 0, op +0x94 1, op +0xf4 0.
- `reset_lathe_op_prm_defaults 0x1801d3170`: 0x3f is the switch's default case (the common head only). Default tool (FUN_1801c9700 case 0x3f): the last
  op of the same opcode (lnop_prev_tool_slot). The copy branch (config 17028 = y) as 12.2.

### 17.3 The sheet (CLTpSheet case 0x3f)
The tool page 2452, the Thread shape page (CLThreadShape, MCPropertyPage 0x999 = 2457, tab text 0x839 = 2105 **"Thread shape parameters"**) and the
Thread cut page (CLThreadCut, 0x99a = 2458, tab 0x83b = 2107 **"Thread cut parameters"**), PSP flags 0xa8. InitTabPages case 0x3f: op +0xf4 1 -> the
shape page first, 2 -> the cut page, else the tool page. The pages are made on their first activation (OnInitDialog); a page never opened writes
nothing at OK (its OnOK does not run). Their OnSetPageFocus set op +0xf4 from the second activation: not ported (as Drill, Q-LND6).

### 17.4 The thread tool (Make_op_tool's THDINSERTCLASS branch; lathe_tool.c)
THDINSERT = INSERTCLASS::ThdPtr 0x18015cb90 = INSERTCLASS +0x158 (SetInfo case 1 copies body +0xa8 to INSERTCLASS +8: body +0x1f8): ThdType +4,
External +8, Pitch +0x10 (inch), FlatWidth +0x28, FirstDOC +0x30, LastDOC +0x38, FinPassAllowance +0x40, Pulloff +0x48, NSpringCuts +0x50 (i16).
Orient case 1: the holder shape char ((char)H + 0xbf) & 0xd7 == 0 and H != 'a' (A / I / i) -> the groove I / F rule, else type 0's. CalcToolCenter case
1: a = ThdType 5 / 6 ? -FlatWidth / 2 : 0, the radius = CornerRad. Make_op_tool: +0x10 = the ltool_rec radius, +0x18 = IsMetric ? Pitch : 1 / Pitch.
**Checked:** lathe_tool_test.sh on the defaults files' Thread ops (LATHE_INCH op 3 slot 56 "OD THREAD RIGHT": pitch 10 TPI, orientation 1, radius
0.01444, centre (0, 0.01444); LATHE_MM op 6 slot 81): Mastercam's stored op_tool_info equals ours except the feed / rpm the pages wrote. lathe.mcam_8 /
millturn.mcam_8 hold **no thread tool**: the scenes below use their other tools (whether Mastercam's tool page lists only some tool types for a Thread
op is NOT CHECKED - the list shows every lathe tool, as for the other ops here).
- ThreadShapePgPrm::UpdateCtrlData 0x1801b6250 at a pick while the shape page exists: ToolOrientChanged -> the orientation index from Orient(1, 1, 0)
  (< 1 or > 4 -> Face, 1 / 2 -> TopTurret != 0, 3 / 4 -> TopTurret == 0) and Negative X = !TopTurret (lt_orient_top). ThreadCutPgPrm::UpdateCtrlData ->
  UpdateCutParams 0x1801b7000: the THDINSERT DOC values only with CutParamToolType 1 (machine group +0x11c0 != 0: refused by lnop_can_start) - nothing.

### 17.5 The Thread shape page (2457) and the Thread cut page (2458)
Every control, its member, range, handler and MapToOp line: thread_dialog_fields.tsv. In short:
- Shape: lead (|op +0x11d0|) with the threads/inch - inches/thread radios (OnPitch*Rb invert the value; OnLeadEd writes op +0x11d0 at once), included /
  thread angles (the ID <-> OD swap thread = included - thread on an orientation change), major / minor / depth (each recomputes the other), the adjusted
  diameters (SetAdjusted, Real2Str at n_places_an = config 29003), start / end, the orientation combo (ID / OD / Face/Back), Negative X, taper (degrees),
  the large / small end radios (enabled with a taper, not Face), the allowances (the check, two allowances, tolerance). SetPositionText for Face: the
  position buttons' texts, minor / Negative X hidden, the allowance check cleared and greyed.
- Cut: NC code format (Longhand / Canned / Box / Alternating), last cut, spring cuts, equal area / depths, first cut / number of cuts, clearance, overcut /
  pulloff / acceleration clearance with inches / revs radios (LeadToLength / LengthToLead by op +0x11d0's pitch), Compute (|op +0x328| x pitch / 450),
  lead-in angle (-89.9 .. 89.9; OnSetActive / OnKillActive move it through op +0x12b0), finish pass allowance, the multi-start check.
- EnableControls by the format and **the machine's control**: CCNCMachine::DoThread* / DoFirstStart* = CtrlLatheCannedCycles() bytes (thread_dialog_fields.tsv
  last row) = CCNCControl::GetCycles_L (control +0x5b06) = the part's control page 10 (AddNcCycles: control +0x1020 -> ent +0x80, the cycles at ent +0x3a6;
  mcam_load.c F.ctl_lcyc). lathe.mcam_8 / millturn.mcam_8 (Generic Default): all flags 1. No page 10: the cut page refused.
- OK (the pages' OnOK in page order): shape MapToOp (incl. UpdateFeedrate: op +0x310 = (op +0x310 > 0 ? the tool page's spindle speed : -1) / threads per
  length - CLTpSheet::SpindleSpeed = vfunc +0x18 of the tool page's PgPrm, taken here as |op +0x328| (consistent with both defaults files: 200 / 20 = 10,
  2188 x 0.8 = 1750.4); ComputeThreadZClearance with op +0x1252), then cut MapToOp (the pulloff 0 when the format has none).
- Greyed: Select from table... (CLThreadTable: the thread table file), Compute from formula... (CLThreadFml), Draw Thread... - NOT PORTED; the four point
  picks (151 / 152 / 157 / 158) - NOT PORTED; Select From Table... (CAllowanceClass) and Multi Start... (FUN_180138ea0) - NOT DECODED. The pictures 845 /
  1282 are left out. A Tplane changed since the shape page was made (MapPointsToTplane): refused. Planes other than the measured ones: refused.

### 17.6 Generation
cam2d.c: a new op (lf_opcode 0x3f) -> lfn_record -> `gen_lathe_thread` (the stored ops' path: lathe_thread_gen, the G0 + records 200 / 201 in CamOp.lthr_rec),
the start / end-of-operation rapids since 2026-12-17 (19.9). Reopened, the op is a stored Thread (the rapids as any lathe op's). Script `lfmoves:N` lists the two records after the moves.

### 17.7 Save / project / reopen
mcam_saveops.c: the record as Drill's, **no TP records** (no geometry), op +0x88 / +0x8c / +0xd4 = 0 and record +0xf0 / +0xf4 / +0xf8 = 0 (the defaults'
Thread records), op +0x94 dirty; stock-after copies not written (as the others). Project: the generic lf_* lines / record patches.

### 17.8 Checks
- tools/tests/lathe_thread_test.sh (engine, closed form), lathe_tool_test.sh (the thread tool: the defaults files' ops), lathe_oracle.py with the 200 / 201
  comparison (no stored Thread with NCI: not exercised on a stored op).
- op_compare scenes lthr_new (menu, the three pages' dumps, OK, the G0 + records, export, reopen, regenerate: the same), lthr_page (the shape page's
  handlers: range refusal, pitch radio, major / minor / depth, taper -> the diameter radios, allowances, ID / Face / OD; the cut page: Box (lead-in greyed),
  Compute, revs, number of cuts, refusals, greyed buttons), lthr_cut (equal depths, first cut, spring cuts, overcut / pulloff unit radios, multi-start
  check, negative lead-in, Longhand), lthr_project (project round trip), lthr_nopage (OK without the pages: the defaults' values), lthr_mill_grey,
  lthr_material (From material: refused as the other lathe ops).
- lathe_newop_oracle.py --save (the existing cases): unchanged - rgh1 CUT-MATCH / MATCH, rgh2 CUT-MATCH / DIFFERS after reopen (13.8), rgh_mt2 / fin5 /
  fin8 CUT-MATCH, fin4 / drl3 / drl14 MATCH, fin4_copy / drl14_copy / cut16 refused. No Thread case: no lathe-group part has a Thread.
- Full op_compare 2026-11-28: 112/743 differ - exactly the 112 files that differ on lathe-new-cutoff (its run 112/735); the 8 lthr_* files pass.

### 17.9 Posting a Thread is refused (ours, safety; coordinator request 2026-11-28)
Thread posting is NOT DECODED (the NCI records 200 / 201: the MP engine's rd200 / rd201, pthread0$, CPostThread::ProcessThread), so a Thread
would otherwise post nothing and the program would lack its threads without a word. Every post path now stops with that reason and writes no
program: the LinuxCNC post (nc_post.c post_collect_events: a Thread - stored opcode 63, or an op whose CamOp holds the cycle records - gets its
own message before the general lathe refusal of decision P4; reached by cam_cli post / fileop --post and the Qt app's Post), the G-code writer
(cam2d.c cam_write_gcode: cam_cli fileop --nc / chain --nc, an "(ERROR: ...)" line and FAILED on stderr), the MP engine (nci_ascii.c
mp_nci_write_part_env: a selected opcode-63 op fails the NCI conversion - mp_post_part (the app's Mastercam-post path) and mp_cli on a part;
mp_nciloop.c: an ASCII NCI 200 / 201 record stops the run with an error, mp_cli exit 1, no program). Checks: lathe_thread_test.sh section 3
(cam_cli post --ops 6, fileop --nc, mp_cli part and .nci), op scene lthr_post (the app's Post of a new Thread). Post outputs unchanged:
post_identity.sh (old build = lathe-thread before this change, new = with it) 8645 / 8645 NC files and 10105 / 10105 runs identical;
misc_compare 5/126 differ = the same 5 project files as lathe-new-cutoff's run (post_selected's NC identical); op_compare 112/744 = the same 112.
Then (coordinator, 2026-11-28) the G-code writer refuses EVERY lathe op (CAM_LFACE): a Thread its own message, any other lathe op decision P4's
message, worded and ordered as the LinuxCNC post's ("operation N is a lathe operation (Lathe Face): lathe posts are not supported here (decision
P4) - leave it out of the post"), an "(ERROR: ...)" line + FAILED on stderr, no G-code. lathe_thread_test.sh: --nc on millturn.mcam_8 op 1 (Face)
and lathe.mcam_8 op 1 (Rough) refused. post_identity.sh against the binaries saved just before: 8645 / 8645 NC files, 10105 / 10105 runs
identical; misc_compare the same 5 / 126; op_compare 112/744 = the same 112.

## 18 New Lathe Groove, chain definition (opcode 62 = 0x3e made, 68 = 0x44 after the chain) (2026-12-02, branch lathe-groove-new)

See formats/lathe_groove_new.md: Lathe toolpaths > Groove (lathe_groove 0x1801a3530 -> CLGrooveTp::lgroove 0x18007e900 -> get_groove_geometry
0x180085070), the Grooving Options dialog 2476 (Chain only; the other definitions refused, PENDING LGN-1), the lathe chaining type 1 as Rough,
the 0x3e defaults op, the tool pick (CalcGrooveAngle, IntelliSetEEVector's groove branch, the groove's finish feed fields op +0x15d0..), the
three pages 2467 / 2468 / 2469 (formats/groove_*_dialog_fields.tsv), gen_lathe_groove_new and the save. Oracle: a new Groove on TUTORIAL #1
TURNING TOOLPATHS.mcam with op 4's chain, tool and overlap = op 4's 58 stored moves (tools/tests/lathe_groove_new_test.sh, with test-only
stand-ins: the Mill-Turn group PENDING LGN-2, op 4's tool plane made active, the view origin 0, no components).

## 19 The parameters of an operation that exists (2026-12-17, branch lathe-pages)

Double click, the Parameters node and the context menu on a stored lathe / Mill-Turn operation: `edit_operation -> edit_lathe_operation 0x1801c7480`
with newOp 0 (cui_ops.c open_op_params; until this branch "the lathe pages are NOT PORTED"). The pages are those of sections 7, 12-18 and
lathe_part_handling.md 10, on the op's own OP_ID record.

### 19.1 Opening
- cui_lstored.inc `lface_open_stored`: opcodes 0x3c Rough, 0x3d Finish, 0x3f Thread, 0x40 Drill, 0x41 Point, 0x42 Face, 0x43 Cutoff, 0x44 Groove, 0xca Canned
  Rough; cui_lmstored.inc `lmisc_open_stored`: 0xd6..0xdb and 232 / 233 / 234 / 236. The sheet starts on the page op +0xf4 names (CLTpSheet::InitTabPages).
- The op's machine group is the active one while the sheet is open (edit_operation); the op's library slot (op +0x544) is the selected list row.
- Lathe Point has the tool page only. Where newOp == 0 differs from a new op the page code tests `ls.on` and cites the function.

### 19.2 OK, Cancel
The sheet works on a copy of the record; opening and Cancel change nothing. OK writes what the pages that were shown hold, their own clean-ups too
(user decision LATHE-P2, "Same as Mastercam"). A page that was never shown has no window and writes nothing (CLTpSheet::InitTabPages 0x1801e4170 makes
only the page op +0xf4 names).

**Is the op changed, is it dirty** (viewer/lathe_opcmp.c): edit_lathe_operation 0x1801c7480 after the sheet's OK:
- changed = `memcmp_op`(old, new, 1, 0) (mccore 0x1800c2060), or the comment op +6 differs, or the three values op +0xba5 / +0xbad / +0xbb5 do (asm
  0x1801c83bc). Not changed: the op in the part stays as it was, clean-ups included. Equal within tol (p-values, feeds, Face's +0x13b8) is no change.
- changed: the whole record is written, op +0x97 = 0. `FUN_1800c3bb0` decides the rest: op +0x94 = 1 (dirty; asm 0x1801c88e9, the C text has lost it), with
  op +0xb39 = +0xb3a = 1 for a misc op; or the NCI is patched in place (FUN_1800ad6d0: only tool numbers, feeds, speeds, Misc. Values or coolant
  differ) - NOT PORTED for the lathe, so the op is dirty here; or neither: the op stays clean (only op +0xf4, the comment, op +0x170 .. differ).

**What a page rewrites without an edit**

| Page | op + | Function |
|---|---|---|
| any, from its second activation | 0xf4 = the page number; the tool page at once 0 | OnSetPageFocus: Face 0x180043160, Finish 0x18004f2c0, Rough 0x180122750, Canned Rough 0x18011adc0, Cutoff 0x18001e9b0, Drill FUN_18002a2b0 / 0x1800272a0, Thread 0x18013bcb0 / 0x180137a20, Groove FUN_1800f32e0 / 0x180075b70 / 0x18006eef0, tool page 0x1802653a0 |
| any: enabled, visible real edits | the value = its text, 6 places (Face's Finish Z: n_places_an, config 29003) | DDX_ProcessEditReal 0x1804dbd20, UIEditReal::Validate (uictrls 0x180013de0) |
| tool page, opening | 0x570 = 1; 0x11bc = its combination's id; 0x868 > 2 -> 0 (lathe group); 0x310, Rough 0x1210, the finish feed of Face / Groove into the machine's feed limits; 0x548 0 or above GetSpeedMax -> GetSpeedMax; no rotary axis 3 / 9: 0x520 = 0x528 = 0x530 = 0; Mill-Turn Drill: by spindle and turret | 0x1801a6eb0 / 0x1802678b0, MapToDlg 0x180261ba0 |
| tool page, OK | 0x2e0 .. 0x568 made anew from the part's tool (numbers, feed, speed kept); 0x520 / 0x528 / 0x530 / 0x531; 0x540 / 0x541 / 0x11b8 of the combination; the sign of 0x328; 0xb92; 0xae8; checks as 0 / 1; the comment's tail 0; Thread 0x1258 | MapToOp 0x1802624a0 / 0x180267710, 0x1802603c0 |
| Face | 0x11e0 >= 1; 0x568 outside 0..3 -> 4; 0x56b <= 2; 0x13b8 from the points; 0xb68 by points / stock; checks | 0x1800426d0, 0x180041d90, 0x180043710, 0x180042070 |
| Finish | 0x11c0 >= 1; 0x568; 0x56a; 0x56b; 0x1348 0..3; 0x11e0 >= tol; 0x14e4 0 without a groove tool; checks | 0x18004e890, 0x18004dda0 |
| Rough | 0x11c0 0..3; 0x568; 0x56b; 0x1208, 0x14b0, 0x14b8, 0x14c8 defaults; 0x11e1 = 0; Incremental: 0x1390 = min(0x14b0, 0x14b8); no stock recognition: 0xb68 = 0x14a8 = 0; checks | 0x180121400, 0x180120b80 |
| Canned Rough | 0x11c2 0..3; 0x568; 0x56b; 0x1348; checks | 0x18011a370 |
| Cutoff, Thread, Drill, Groove | as 14, 15, 17 and lathe_groove_new.md (MapToDlg / MapToOp); Drill op +0x94 = 1 only with X / Z touched | |
| Mill-Turn pages | the stream, the spindle without a second chuck, the motion of a chuck without a linear axis, the sync checks by type | 19.3 |

Ours: a value that differs from the stored one in its last bits only (<= 1e-12) stays as stored: the expression evaluator behind the edits is NOT DECODED
and our arithmetic has its own last bits (tien.mcam op 13 has op +0x15b0 = 12.250000000000002 after Mastercam's own OK).

Not found or not ported, so not written: the stock checks' state through CAppBdry::InitVars (op +0xb68 / +0x14a8 of Finish, Rough with stock
recognition, Canned Rough: kept); ToolOfs for Finish op +0x14e0 = 0; op +0x2b3 other than 0 / 1 (the turret's IndexedToolAxis); a custom tool's
block; the edits' places in Misc. Values, Reference Points and the Canned Rough lead tab; Groove with corner dwell is still refused. Outside the op record:
CLtlPgCmn::OnOK 0x1801ad840 gives the part's tool the op's number, offset and station, and CLToolPropBase::OnOK 0x180264530 evens out the work
offsets of the lathe planes and drops unused generated ones.

A tool picked: `lfn_stored_pick` (Make_op_tool on the op's record); Mill-Turn groups: 19.10. Not ported: CalcToolNumUsed 0x18014d760 (group with
sequential tool numbers, op_group +0x11b8, on - TUTORIAL #1 - and no op uses the tool's slot: the tool gets the first free number of the turret); the tool
keeps its number.

### 19.3 The lathe misc and Mill-Turn part handling ops
- CMtSpindleGripPg 5363 (232), CMtSpindleMovePg 5342 (233), CMtSpindleSyncPg 5343 (234), CMtTurretPg 5344 (236): MapToDlg / EnableControls / MapToOp as
  cited in cui_lmstored.inc. Parameters start at op +0x11c0. New Mill-Turn misc ops still have no command (L-17).
- They have no toolpath of their own: the section is made from the record, which takes the change at once (op_dirty_org keeps the original).

### 19.4 Points
Drill X / Z and the Face Finish Z are not in the record but in the op's TP points (CLDrillProp::OnOK FUN_180029810, CLFaceProp::OnOK ->
GetFaceBoundaryFromStock, when they differ by tol or more). They go into CamOp.holes, and gen_lathe_face (cam2d.c) hands the engines a copy of the part's tables with them.

An op regenerated here stays readable for the ops after it (Op.lf_raw: its record with the changes, its last point for their rapids), but without its lathe
boundaries op +0xb40 / +0xb44: they hold the stock its old toolpath left, the new one is not computed. A later op then takes the stock before it.

### 19.5 Saving
mcam_saveops.c: the stored OP_ID record with the patches written over it, every other byte kept. A project (.mcamui) holds the same patches. An engine that
refuses to regenerate does not matter for the save: the op stays dirty with its values.

### 19.6 The sheet's dialogs (cui_lsub.inc, cui_lsub_tpl.inc from tools/gen_lsub_tpl.py)
| Dialog | Button | Template | Decompiled |
|---|---|---|---|
| Coolant | 1735 | mcmill 300 | run_coolant_dialog 0x18004b380 |
| Misc. Values | 451 | mcmill 25514 | CCfgMiscVal 0x1801a47d0 |
| Reference Points | 448, check 268 | mccore 10412 | CoreLatheRefPoints2dDlg 0x180a46850 |
| Lead In/Out | 820, Cutoff 911 | 2425 + 2497 / 2498 | GetEEPrm 0x18003b510 |
| Lead In/Out, Canned Rough | 820 | 2511 + 2509 / 2510 | FUN_18003b300, CLCanEEVec 0x18003aa30 / 0x18003ad70 |
| New Contour Line | 1262 | 2496 | FUN_180030de0 |
| Entry/Exit Arc | from the lead tab | 2520 | FUN_180031690 |

- The two lead blocks (0xa0 bytes each, entry then exit) start at op +0x1218 (Face, Rough), +0x11e8 (Finish, Canned Rough), +0x1270 (Cutoff), +0x1468 (Groove).
- Compensation type 852: CCutterCompComboBox::InitLathe (mccore 0x18016b690): Computer, Control, Wear, Reverse Wear, Off.
- OK writes every value of the dialog (19.2): Misc. Values' OK sets op +0x780 = 1 (OnMiscvalPb 0x18016a550), Lead In/Out saves both tabs (EEVectorsOK
  0x180040ac0). Reference point X is shown as a radius (Mastercam doubles it for CoordDisp 2 only).
- Greyed: Misc. Values' 1640 / 1641 / 1642 (the post's text page and defaults are not read; the labels are the numbered ones); Reference Points' Select...
  (10488 / 10501) and From Machine (10504: MapRefPtsToOp NOT PORTED); the lead tab's dial 137 / resolution 239; New Contour Line's Define... (1190).

### 19.7 Canned Rough (opcode 0xca, CLCanRgh 0x180119a40 .. 0x18011b1d0, template 2475, tab text 2123)
| Control | op + |
|---|---|
| 112 Depth of cut / 818, 819 Stock to leave X, Z | 0x11c8 / 0x11d0, 0x11d8 |
| 2069, 5335 Clearance X, Z / 5351 Exit length | 0x1368, 0x1370 / 0x1328 |
| 5387 Rough Direction (s16, 0..3) | 0x11c2 |
| 852, 846, 908, 5330 compensation | 0x568, 0x56a, 0x56b, 0x56c |
| 816 Lead In/Out / 820 | 0x888 / blocks 0x11e8, 0x1288 |
| 1046 Plunge Parameters | 0x1348, 0x1340, 0x1358, 0x1338, 0x1349, 0x1360 |

Greyed, values kept: 5332 Extend contour to stock (+0xb68, CAppBdry::InitVars NOT DECODED), 1092 PERMANENTLY change to longhand (+0x11c0,
change_lcanrgh_to_lrough NOT PORTED), 271 Adjust Contour Ends, 5360 Display profile. Not shown: the post's output line 5356 (UpdateFormatLabel),
1048 Linearization tolerance (+0x11e0; Mastercam shows it only for chains with splines).

### 19.8 Checks
tools/tests/lathe_params_test.sh (in regress_par.sh), on copies of TUTORIAL #1 (2017), millturn / lathe .mcam-8 and tien.mcam (2018): every stored lathe sheet
on all its pages: opening and Cancel (nothing to save), OK without an edit (exactly the bytes the script lists, each with its function); per op kind and per dialog an edit, saved as a part and through
a project, with lathe_rec_cmp.py `--expect` proving that only the listed bytes of that one op differ; a tool change; a regeneration with and without an
engine. Only in the saved bytes checked, not against Mastercam: nothing here was run in Mastercam.

(The engines' refusals seen here - TUTORIAL #1 ops 2 and 3, Finish direction 2 - are gone since branch lathe-engines, 2026-12-17.)

### 19.9 Regenerating a stored op (2026-12-17, branch lathe-engines)
- Again: the generated op takes the stored one's place, so it keeps that one's record (Op.lf_raw, lf_id, lf_nm); the next Regenerate reads the record from
  there. Every way one of our ops enters the part goes through `camop_to_tree` (Regenerate, undo, project load, copy).
- Side: the engine's moves are in the tool plane (x = lathe Z, y = lathe X); a lower turret's plane has X pointing down. `cam_lathe_world` turns them
  with the op's tool plane (op +0x570: rows +8, origin +0x50) for the drawing, Verify and the previous op's end point; the post has its own path.
- Stock for later ops: the op's components after its moves (`CamOp.lb`, checked against Mastercam's stored copies, lathe_oracle.md 2026-12-17) are in the
  part as LBDRY bodies (ids LF_LB_ID) that its record's +0xb40 .. point to. Ops of one Regenerate are made one after the other in list order, so that each
  sees the stock and the end point of the one before. An op without one (refused) leaves +0xb40 empty; later ops then take an earlier op's.
- Ops MADE here (2026-12-17) are in that list too: their record is CamOp.lrec, their number CamOp.lf_uid (from LF_UID0 up; a copy gets its own), their machine
  group the active lathe group's until the save. So a new op gets the start / end-of-operation moves, the questions, the stock and the previous tool point like a
  stored one; computed again it sees the ops before its place (cam2d.c gen_lathe_face). The dialogs read the same stock (lathe_newop.c op_stock).
  The save writes the stock copies of each (mcam_saveops.c LATHE_LB). The lathe misc ops made here (a stock flip, ..) hand on their components the same way
  (lathe_misc.c lmisc_gen), and take a cutting op's (lmisc_chain).
- A new op stopped at a question (Cancel / Quit): mccore FUN_1801031c0's "Toolpath generation failed.  Do you want to save operation?" (mccoreres 4425): Yes
  keeps it without a toolpath, dirty; No leaves nothing.
- Saving: no NCI of a lathe op is written (nci_write.c); the file keeps the op's old NCI and the op is marked dirty.
- A regenerated canned rough draws its passes only; Mastercam's stored drawing also has the profile of the cycle.
- Questions (tool collision, no way clear of the components) and what their Cancel / Quit leaves: lathe_nci_records.md 4.10. Backplot's clearance pass on the
  selected ops: lathe_nci_records.md 4.9. Checks of both: tools/tests/lathe_ask_test.sh.
- Checks: tools/tests/lathe_regen_test.sh (in regress_par.sh): five regenerations with a project save and reopen between equal cam_cli's, drawn on the
  stored side (two lower-turret ops); every lathe op of TUTORIAL #1 and tien.mcam regenerated twice, the same moves.

### 19.10 Mill-Turn: the tool change and the Axis Combination dialog (2026-12-17, branch lathe-pages)
The machine of a Mill-Turn group comes from MC extensions (`CCNCMachine::FromMCExtensions`: the machine body +0xf0, stored in the part's own copy of the
machine definition; neither the .mcam-mmd nor the tooldb is needed). What a tool change of such an op does, `CLtlPgCmn::GetToolProperty 0x1801ab7f0`:

- The axis combination is the OP's, never the tool's: `AxisCombinationFromID(op +0x11bc)`. A tool change therefore never moves an op to another spindle
  or turret, and the Tplane stays: the list shows only the tools of the combination's turret. Another spindle / turret is chosen with the button 1740.
- Tool slot unchanged, or the new tool's turret (LATHETOOL +0x759) = the old one's (op +0x540): op_tool_info +0x2e0 .. and the angles only.
- Another turret (an op that has a tool of the other turret; both are listed then): op +0x541 / +0x540 / +0x11b8 / +0x2b3 from the combination,
  op +0x520 / +0x528 / +0x530 = 0 without a rotary component 3 / 9. Then the pages' UpdateCtrlData, as in a lathe group.
- The list: `CLToolPropMt::OnInitDialog 0x1802678b0` (ShowUpperOnly / ShowLowerOnly / ShowUpperAndLower, MatchTopTurret 0x18016cf80); cui_ltoollib.inc
  `llb_turret`. Only with the list's filter on.

**Dialog 6461 "Axis Combination / Spindle Origin"** (FUN_18026e2d0, d0d0, e490, f1d0, f730, f880, ec10; cui_lsub.inc LS_AXIS; lathe groups have it too):
- Left list 5450: the machine's combinations in its order, as Lower / Upper Left / Right; a spindle's are listed by the bytes +2, +0x98 and +0xba of the
  group's MC Extensions block (op_group +0x18a0, `McGrpLathe.mcx`; a block of zeros lists all).
- Right list 2010: the planes of the combination (LatheACTplanes: not hidden, not a WCS, the matrix of the combination's axes; the op's Cplane taken off:
  Plane::operator-= = SubtractPlane, mastercam.dll 0x1803df620 - its origin does not matter, a turned Cplane is refused). Another combination selects
  its default plane: the previous op's of the same combination, else the group's own plane id (mcx +0x90: lower left, upper left, lower right, upper right;
  `AxisComboTplaneVId`), else the first.
- OK (FUN_18026ec10): op +0x11bc; op +0x570 (0xb0 bytes) = Plane::Convert of the plane: view number (FindView over the 18 built-in views: 13 for the
  lower turret), matrix, origin, id +0x5d8, work offset +0x602. With another combination, `CLToolPropBase::OnAxisComboPb 0x180262ef0` /
  `CLToolPropMt::OnAxisComboPb 0x180267720`: op +0x2b3, +0x11b8, +0x540, +0x541; the angles 0 without a rotary component 3 / 9 (Mill-Turn Drill: +0x528 0,
  +0x520 180 / 0, the quadrant +0x530); another spindle: ValidateSpindleSpeeds(1, 1); UpdateCtrlData of the pages; another turret: the list is
  filtered, the tool is kept if it is listed, else the first row is picked; none left: OK ends as Cancel. op +0x328 takes its sign at the sheet's OK
  (MapToOp 0x1802624a0: the tool's spindle is not the op's).
- A tool for the other spindle keeps its angle: op 21 of TUTORIAL #1 has op +0x528 = 180 from the Tool Angle dialog, which is not ported.
- Shown, not editable (they change the plane itself, for every op that uses it): X / Z, Select..., work offset, display mode, the context menu. Without a
  plane for the combination and with the Cplane away from the origin, OK is refused.

A page opened before the Tplane changed converts its points: `MapPtBetweenViews 0x1800edaf0` (Cutoff 914 0x18001ce70, Drill FUN_180028090, Thread
0x180139be0; `lf_view_map`).

Checked against the stored ops (tools/tests/lathe_axis_test.sh): from each op's own combination the turret, spindle, stream, +0x2b3 and the default Tplane (id,
matrix, origin) are the record's in 7 of 7 ops of TUTORIAL #1 2017 and 7 of 7 of X9. millturn.mcam_8 (a lathe group of an old version): 8 of 8 but the
plane id, every op there has its own copy of the plane. lathe_params_test.sh: op 1 moved to the lower left combination has op 2's Tplane block and tool
block byte by byte, moved to the upper right one op 21's Tplane block.

KNOWN (engine, not the pages): a regenerated Lathe Face on the right spindle is drawn and verified one tool plane origin too far (TUTORIAL #1 op 21, unedited:
stored X 22.969 .. 23.069, regenerated 50.735 .. 50.835): lathe_face.c leaves its moves in the world, `cam_lathe_world` (cam2d.c) adds op +0x5c0 again.
Rough and Finish give tool plane coordinates and are right. Regenerating after a combination change stays refused where the engine does not take the plane.

### 19.11 The pages' number text: MCReal places (TMUI-3a, 2026-12-21, branch threadmill-ui4-lathe)
An MCReal edit shows make_mcreal_str(value, places) (mccore 0x1804dd8d0: "%.*f", trailing zeros cut to one after the point; |v| >= 1e38
"$$$$$$$$$$$$$$$"), places = MCReal +0xd94 (DDX_ProcessEditReal mccore 0x1804dbd20). MCReal::MCReal(void) (mccore 0x18050f570) sets 6, the virtual
Init(v, min, max, short places) (vtable +0x348, mccore 0x18050faa0) the 4th argument when > 0 (-1 keeps 6), SetPrecision 0x180510820 1..16.
Ours: mcreal_text (cui_ecp.c) - cui_lface.c fmt_d (all lathe sheets and their sub-dialogs) / fmt_finz, cui_lmisc.c, cui_lmstored.inc. Was "%.4f"
(zeros cut in cui_lface.c, not cut in cui_lmisc.c). The values typed are parsed as before; the OK-time rounding to these places (ls_r, cui_lstored.inc)
was already there.

mclathe as a whole (decomp/mclathe_all.c, Ghidra mc2017 / mclathe.dll; scratchpad script VcallArgs.java: every CALL [reg + 0x348] with the RCX load
and the [RSP + 0x20] store before it, the stored register traced back): 524 call sites, every places argument a register set by `OR reg, -1` (= -1,
the 18 stores before a branch checked in the disassembly: InitFRCtrls 0x18003d45f, MapToDlg 0x1800688b8 / 0x18006a609 / 0x18006dc95, OnInitDialog
0x1800a7d04, ReInitDialog 0x1800a8546, MapToDlg 0x180215b10 / UpdateMotion 0x180216cd0 (DI)), except two: CLFaceProp::InitZFinEd 0x180041d90 (asm
0x180041fa8 `MOVZX EDX, word ptr [n_places_an]`) and CLFaceProp::SetRestCtrls 0x180043710 (asm 0x180043b19), both on CLFaceProp +0x1038 = Finish Z
1342. The 27 direct MCReal::Init calls all pass -1; mclathe imports no SetPrecision, no MCReal(.., places) constructor (NNNF / NNNDDF) and no
MCRealAn; every numeric edit on these pages is DDX_ProcessEditReal (MCReal) or an integer DDX (MCInt / MCShort / MCLong: "%d", unchanged); the
DDX_Text (Ordinal_3646) ones are the comment and other strings. So: 6 places everywhere, Finish Z n_places_an (config 29003; ours cfg_places, 4
when not read - as ls_r).

| Page (ours) | Control ids (real edits) | DDX (MCReal) | Init (places) | Places |
|---|---|---|---|---|
| Tool page 3911 / 2452 / 2505 (all ops) | 224 feed, 1302 plunge feed, 5191 finish feed | CLToolProp 0x1801a67b0, CLToolPropBase 0x180260750, CLToolPropMt 0x180267060 | -1: CLToolPropBase::MapToDlg 0x180261eef / 0x180262020 | 6 |
| Face 5361 | 795 787 796 800 802 790 | CLFaceProp::DoDataExchange 0x180041810 | -1: OnInitDialog 0x18004288a .. 0x180042a04 | 6 |
| Face 5361 | 1342 Finish Z | CLFaceProp +0x1038 | *n_places_an: InitZFinEd 0x180041fb0, SetRestCtrls 0x180043b28 | n_places_an |
| Finish 2454 | 796 818 819 | CLFinishProp 0x18004d750 | -1: OnInitDialog 0x18004ea27 .. 0x18004ed7b | 6 |
| Rough 2455 | 112 821 113 200 823 818 819 5352 1299 1300 1161 (angle, degrees) | CLRoughProp 0x18011fef0 | -1: OnInitDialog 0x180121639 .. 0x180121cae | 6 |
| Canned Rough 2475 | 819 818 2069 5335 112 5351 | CLCanRgh 0x180119280 | -1: OnInitDialog 0x18011a435 .. 0x18011a7d5 | 6 |
| Plunge Cut Parameters 2456 | 140 139 | CLPlungeParamsDlg 0x1800e0400 | none in the class (ctor 6; any Init in mclathe -1) | 6 |
| Cutoff 2462 | 851 914 918 902 903 1158 225 224 (231 MCLong) | CLCutoffProp 0x18001c410 | -1: OnInitDialog 0x18001de63 .., InitSecondaryFeedSpeed 0x18001ca67 | 6 |
| Cutoff Chamfer 2465 | 931 944 935 939 937 | CCutChamferDlg 0x180007470 | none in the class (6) | 6 |
| Clearance Cut 2479 | 865 942 943 | CLClearanceCut 0x18000ab70 | none in the class (6) | 6 |
| Peck Parameters 2466 | 954 956 1164 979 (952 MCShort) | CLathePeck 0x1800d9710 | -1: OnInitDialog 0x1800d9d37 .. 0x1800d9eb1 | 6 |
| Drill 2453 | 750 777 779 901 748 1272 751 752 753 755 757 770 | FUN_1800279f0 (CLDrillProp) | -1: FUN_1800282c0 0x18002843b .., FUN_180028fd0 0x18002907f | 6 |
| Drill custom 2471 | 1168 1170 1171 1173 1174 1176 1178 1179 1180 1182 | CLDrlCust 0x180026c80 | none in the class (6) | 6 |
| Groove Shape 2467 | 870 1048 / 866 873 868 876 875 871 878 931 | TurnShapePropertyPageBase 0x180287990 / GrvShapePropertyPageBase 0x180284c50 | -1: CLGrooveShape MapToDlg 0x180089219 (R14D), Grv MapToDlg 0x180285b3e .. | 6 |
| Groove Rough 2468 | 1052 1053 1054 1057 1055 1056 1124 1133 1138 979 5447 5448 | CLGrooveRgh 0x180073630 | -1: MapToDlg 0x1800746cc .. 0x180074bea | 6 |
| Groove Finish 2469 | 1097 1098 1099 1124 979 1096 1095 1700 | CLGrooveFin 0x18006ca60 | -1: MapToDlg 0x18006d988 .., OnDwellRevsRb / OnDwellTimeRb | 6 |
| Thread Shape | 827 831 832 828 829 833 836 837 838 883 881 882 | CLThreadShape 0x180139640 | -1: OnInitDialog 0x18013b17e .. 0x18013b3d5 | 6 |
| Thread Cut | 849 848 862 800 859 860 851 858 | CLThreadCut 0x180136550 | -1: OnInitDialog 0x1801371ee .. 0x180137373 | 6 |
| Lead In/Out 2425 (+ 2497 / 2498) | 1177 189 183 169 257 (239 MCShort) | CLLeadInOut 0x18003c550 | -1: InitCtrls 0x18003d0c1, InitEditBoxesRect 0x18003d3b3, InitFRCtrls 0x18003d46e | 6 |
| Canned Lead In/Out 2511 | 1177 | CLCanEEVec 0x18003a9b0 | none in the class (6) | 6 |
| New Contour Line 2496 / Entry/Exit Arc 2520 | 1183 1185 / 863 867 | CLLineDlg 0x180030f20 / CLEEArcDlg 0x180031630 | none in the class (6) | 6 |
| Axis Combination / Spindle Origin 6461 | 5433 5435 | FUN_18026de50 | (6; any Init in mclathe -1) | 6 |
| Misc. Values (mcmill 25514) | 1579 .. 1591 (1568 .. 1578 MCInt) | CCfgMiscVal::DoDataExchange (mcmill 0x1801a3480) | CCfgMiscVal calls no Init / SetPrecision (decomp/mcmill_all.c); ctor 6 | 6 |
| Reference Points (mccore 10412) | 10483 10486 10496 10499 | FUN_180a46aa0 (CLRefPt, ctor FUN_180a465b0) | none: the values written straight into the MCReals (+0x4400 / +0x51f8 / +0x5ff0 / +0x6de8, FUN_180a46f60 by WldXYZToNCXZ); no MCReal::Init / SetPrecision / vtable +0x348 call in the dialog's functions 0x180a465b0 .. 0x180a47b00 (Ghidra ghidra_core/mccore dump, 2026-12-21); ctor 6 | 6 |
| Stock transfer / flip / advance, Chuck, Tailstock, Steady rest (misc ops, cui_lmisc.c) | 1514 1515 1553 .. 1569 / 1543 1544 1547 1548 / 1052 1634 1635 | CLStockXfer 0x18012c690, CLStockFlip 0x18012a960, CLBarFeed 0x1800055d0, CLChuckClamp 0x180009080, CLTailstock 0x180133a90, CLSteadyRest 0x180129de0 | -1: each class's MapToDlg (e.g. 0x18012d056, 0x18012b0a9, 0x18000602f, 0x18000972a, 0x180133e70, 0x180129efa) | 6 |
| Custom Parameters 2540 | 1679 1682 .. 1698 (1654 .. 1675 MCInt) | FUN_1800ca200 | -1: FUN_1800ca4c0 0x1800ca669 .. 0x1800ca7c8 | 6 |
| Mill-Turn Spindle grip / move / sync, Turret (stored ops, cui_lmstored.inc) | 5392 / 1937 5415 / 5397 5398 1937 / 5433 .. 5436 | CMtSpindleGripPg 0x1802147c0, CMtSpindleMovePg 0x1802157b0, CMtSpindleSyncPg 0x180217520, FUN_180242a70 (the only DDX of 5433 .. 5436) | -1: MapToDlg 0x180214ccc, 0x180215d3c .., UpdateMotion 0x180216da4 .., 0x180217d87 .. | 6 |

NOT DECODED: none - every real edit the lathe pages / dialogs of ours show is in the table. Not checked here (no fmt_d there): the Stock setup / chuck dialogs
(cui_lstock.c prints only) and the lathe tool library (cui_ltoollib.inc).
