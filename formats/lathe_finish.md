# Lathe Finish (opcode 61 = 0x3d; 0xca shares the lead in/out slot): decoded from mclathe.dll (DECODE only, nothing ported)

Status: DECODE (2026-11-24), read-only analysis, no port, no oracle check. Sources: `decomp/mclathe_all.c` (local only) and
`mccore` helper names; functions cited as `Name 0xaddr`. Style / conventions as formats/lathe.md sections 5 (Rough) and 6
(Face): ctour_rec = 0x60 bytes, 1-based (rec 1 = start point, array byte offset 0x60), +0 / +8 end point (x = Z, y = X),
+0x10 centre, +0x20 CW, +0x21 'L' / 'A'. NCI point = (X, Y, Z) = (y, 0, x), X is a radius (lathe.md 6.5).
**No sample file with a Finish op was available in this session** (millturn.mcam_8 ops 4 / 5 / 8 are Finish per lathe.md
section 3, but the file is not mounted): every value below is from code only; no default / sample column is given.
Labels: **by use** = inferred from where the field is read; **NOT DECODED** = function or branch not read.

## 1 Call path (`CLFinishTp::bnci_lfinish 0x18005b3e0`)
| step | what (as read) |
|---|---|
| entry | `lfinish 0x18005b890` (UI side: chain selection for opcode 0x3d with solid chains `sld_*`, `edit_lathe_operation`, then `bnci_section`) is not part of the cut. `bnci_lfinish`: `FixLatheToolOrigin`, `SetMtHomePos`, `DatabaseRetrieve` the op ent into a 0x2938 stack copy; op = ent+0x68, **prm_lfinish = op+0x11c0 = ent+0x1228**; tool `ltool_rec` = op+0x4b8 (ent+0x520). Failure of any step: warning 0x126b. |
| geometry | `FUN_1801ee540` (= CFinishTpGeometry::GetAllGeometry, FinishGeometry.cpp 0x8b): `chains_from_db_op(op chains)`; walks the chain list; **point entities (ent type 1) in front of a chain = that chain's entry points** (`world_to_view(op+0x73a)` -> p_2d list), the chain itself -> `lchain_to_ctour_array(chain, ctour, view op+0x73a, max 10000 recs, tol = op+0x11e0 = prm+0x20)` then geometry vtable +0x28 (CompPart-like, NOT DECODED), `TOOLPATHOPCLASS::ToolComp` only when op+0x56a == 2, `CLToolComp::corner_break_ctour 0x1800af640` with prm_lathe_corner_break = op+0x1350 (section 6). **Point entities after the last chain = the exit points** (geom+0xb0). If op+0xb68 (stock) is set an `OuterBdryCtour` is built (op+0x1250 ee, tol op+0x11e0) but it is only freed afterwards: the finish passes do not use it. |
| chain record | `OneChain` (0x20, array at geom+0x88, data geom+0x90, count geom+0x98): +0 -> entry-point list (+8 data of p_2d 0x10 each, +0x10 count), +8 ctour_rec*, +0x10 i32 rec count, +0x14 i32 capacity 10000, **+0x18 u8 side (0 / 1; = op+0x56a, or the `ToolComp` result when op+0x56a == 2)**. |
| init | `InitVariables 0x1800576a0` (section 3). Returns 0 for prm+0x188 > 3 (warning 0x126b). |
| per chain, 1st loop | `CLToolComp::apply_maximum_plunge_angle 0x1800b2be0(op, ltool, prm+0x168, prm+0x200, prm+0x208, prm+0x188, ctour, count)` then `CLToolComp::lthcc1 0x1800b5480(ctour, count, ltool, op+0x568, side, 'F', 0)` (section 5). |
| per chain, 2nd loop | `CutOneChain 0x180054340`. |
| end | G0 (`wr_lin_move` gcode 0) through every exit point (geom+0xb0 list), `SendLToolHome`, `ResetEELinePrm`. |

`CutOneChain`: `fmt` NCI position noted; for k = 1 .. prm+0 (i16, **number of finish passes**) `CutOnePass(k)`; then, only if
prm+0x210 && prm+0x241, `CutFinalPass`; then `CLNciFmt::AddCtourFlagsLathe(pos0, pos1)`.

`CutOnePass 0x180054430(k)` (FinishTp.cpp 0x125c / 0x12b9):
1. copy of the chain ctour; `r` = ltool_rec+8 if `cc_in_computer(op+0x568)` else 0.
2. stock (X, Z) = (prm+0x10, prm+0x18); **plus (prm+0x248, prm+0x250) when prm+0x210 && prm+0x241** (the extra stock the real final pass then removes).
3. `OffsetContour 0x180057d10` (section 4) -> the offset ctour for pass k.
4. `ProcessSections 0x180058b00`: **prm+0x210 == 0: exactly one section = the whole offset ctour** (SectionType 0x40 bytes: +0 int type = 3, +4 first rec = 1, +8 last rec = count, +0x2a u8 direction = op+0x56a, +0x38 u8 "no extend" = 0). prm+0x210 != 0: `FindSections`, `RemoveShortSections`, `OrderSections` (section 7).
5. for the ordered sections (one in the simple case): `OutputBufferedToolChange 0x1800589c0(dir)` (section 8); then the entry rapids: **k = 1: G0 to every entry point of the chain, in list order; k >= 2: G0 to the last entry point only**; no entry points: nothing. Then `CutAllSections 0x180053b40`.
6. when prm+0x212 is 1 / 2 and no section of the wanted type exists: warning 0x640e / 0x640f (section 7).

`CutAllSections 0x180053b40`: per ordered section, `GetSectionCtour` (copy of the section's recs), `AdjustSection` only when prm+0x210; sets
`fmt+0x2940 = 1` (meaning NOT DECODED: the "previous point is home" switch of lathe.md 6.5, set before every section); `OutputBufferedToolChange(dir)`;
a degenerate-arc clean-up over recs 2 .. n-1 (an 'A' rec with rec+0x40 == 1.0 followed by an 'A' rec whose chord is < tol and
whose chord differs from the previous one by < tol is deleted; exact intent NOT DECODED); then **`CutOneSection 0x180054920`**.

`CutOneSection(ctour, n, dir, noExtend)`:
1. unless noExtend: `ExtendPass 0x1800552d0` (section 6a). 2. `BufferPass 0x180052e90` (section 6) -> FinishPassType list (0x388 bytes each: +0 'L' / 'A' / 'T' / other, +4 gcode, +8 point, +0x18 centre, ...).
3. tool inspection `FUN_180050ed0` (prm_ltool_inspect = op+0x1438 = prm+0x278, on when that byte != 0; NOT DECODED).
4. op+0x56a is set to `dir` for the section and restored at the end.
5. start point = the first 'L' / 'A' entry's point; second point = the first following entry longer than tol; `CLEntryExit::enter_contour 0x18003f7d0` with lead-in prm_lathe_ee_vec = prm+0x28 (section 9).
6. every buffered entry is written: 'L' -> `wr_lin_move(gcode, point, feed, ...)`, 'A' -> `wr_arc_move(point, centre, feed, cw, ...)`, 'T' -> `CFinishToolInspection::DoToolInspectionRetract` (NOT DECODED), gcode 4 -> `wr_dwell_ss`, 0x3ed-0x3ef / 0x402 -> `bnci_wr_l1005`, 0x401 -> `bnci_wr_l1025` (manual-entry / canned-text records, section 6).
7. `force_rapid_between_pts(1)`; the last two distinct points of the buffer -> `CLEntryExit::exit_contour 0x180040080` with lead-out vec prm+0xc8.

## 2 prm_lfinish (op+0x11c0 = ent+0x1228)
NCI ids: `bnci_wr_lfinish_prm 0x1800c6750` (section `[lfinish]`) writes id -> op offset, then `FUN_1800c7960` (the common op header: tool, feeds, spindle, cc chars) and `FUN_1800c5560` (lead in/out ids 11001..11030 at **op+0x11e8 for opcodes 0x3d / 0xca**). Names from `formats/opparams/param_reference.tsv` (id + 10000); other names **by use**.

| prm+ | op+ | type | NCI id | meaning (source) |
|---|---|---|---|---|
| 0x000 | 0x11c0 | i16 | 10100 | **number of finish passes** (`CutOneChain` loop; Easy and full dialog `MapToOp` write it) |
| 0x008 | 0x11c8 | f64 | 10101 | **step between passes** (`OffsetContour`, sign matters, 4) |
| 0x010 | 0x11d0 | f64 | 10102 | stock to leave X ("Lathe finish: stock to leave in X") |
| 0x018 | 0x11d8 | f64 | 10103 | stock to leave Z |
| 0x020 | 0x11e0 | f64 | 10104 | line tolerance of the chain -> ctour conversion (`lchain_to_ctour_array`, `OuterBdryCtour`, `CAppBdry::InitVars`; dialog "Lintol"), **by use** |
| 0x028 | 0x11e8 | prm_lathe_ee | 11001.. | lead in vec = prm+0x28 (passed to `enter_contour` as `prm_lathe_ee_vec`), lead out vec = prm+0xc8 (= ee+0xa0), ee+0xf9 = prm+0x121 flag 11030; layout as lathe.md 5.2 (Z, X delta at +0 / +8 of the vec) |
| 0x168 | 0x1328 | u8 | 10122 | plunge struct +0: "start of cut: start compensated for tool width" (MP reference text); reader not seen |
| 0x170 | 0x1330 | f64 | 10123 | max incremental plunge angle (rad) (MP reference text); also read by `enter_contour` for opcode 0xca only |
| 0x178 | 0x1338 | u8 | 10124 | plunge selection 0..3 (`apply_maximum_plunge_angle`, section 5) |
| 0x179 | 0x1339 | u8 | 10125 | tool width compensation flag (plunge+0x11; 0 -> `RemoveLatheCtourBackPlungeAngle`) |
| 0x180 | 0x1340 | u8 | | Easy dialog: 1 = chain geometry from this op (`this+0x6ffc == 0`), **by use** |
| 0x184 | 0x1344 | i32 | | Easy dialog: id of the op whose chains are used when 0x180 = 0, **by use** |
| 0x188 | 0x1348 | i16 | | **direction** 0 / 1 / 2 / 3 (section 3): same four values as Rough prm+0 |
| 0x1a0 | 0x1360 | | | (corner-break struct, op+0x1350 + 0x10) |
| 0x1c0..0x1d8 | 0x1380.. | | | corner-break struct (section 6) |
| 0x200 | 0x13c0 | f64 | | passed to `apply_maximum_plunge_angle` as `param_4` (angle used by `RemoveLatheCtourFrontPlungeAngle`), **by use** |
| 0x208 | 0x13c8 | u8 | | `apply_maximum_plunge_angle` `param_5`: 0 -> front plunge angle removal runs, **by use** |
| 0x210 | 0x13d0 | u8 | | **section mode ("down cutting" dialog, combo value == 1)**: 0 = whole chain as one section (section 1 step 4); 1 = `FindSections` ... |
| 0x212 | 0x13d2 | i16 | | section order mode 0..4 (`OrderSections`: 0 Alternate, 1 OnlyWalls, 2 OnlyFlats, 3 WallsFirst, 4 FlatsFirst); 1 <-> 2 and 3 <-> 4 swapped when direction (prm+0x188) is 2 / 3 (`InitVariables`: this+0xb4) |
| 0x218 | 0x13d8 | f64 deg | | flat / wall classification angle (this+0xb8; `BreakIntoSections`: tolerance (prm+0x218 + 0.001) deg) |
| 0x220 | 0x13e0 | f64 | | minimum section length (this+0xc0; `RemoveShortSections`) |
| 0x228 | 0x13e8 | f64 | | section overlap distance (this+0xc8 unless 0x230 applies) |
| 0x230 | 0x13f0 | f64 | | section overlap as % of tool diameter op+0x4c0 (this+0xc8 = 0x230 * 0.01 * op+0x4c0 when 0x230 > tol and op+0x4c0 > tol; else this+0xc8 = 0x228); for order modes 1 / 2: this+0xc8 = 0 or -2 * prm+0x238 |
| 0x238 | 0x13f8 | f64 | | section extend / shorten amount (this+0xd0; `ShortenFlatSection`, `ShortenWallSection`, with `lthcc0`-style offsets); in order modes 1 / 2: negative -> this+0xd0 = 0 |
| 0x240 | 0x1400 | u8 | | use of 0x238 (this[0xd8]; forced 0 when the BOUNDARYCLASS polygons for the two stock edges are not defined) |
| 0x241 | 0x1401 | u8 | | **final pass on** (with 0x210: `CutFinalPass`; passes then carry the extra stock 0x248 / 0x250) |
| 0x248 / 0x250 | 0x1408 / 0x1410 | f64 | | extra stock X / Z added to the passes while 0x241 is on |
| 0x258 | 0x1418 | u8 | | final pass in the reverse direction (`CutFinalPass`: ctour reversed with `lreverse_ctour`, side flipped) |
| 0x259 | 0x1419 | u8 | | start extension on (`ExtendPass`) |
| 0x260 | 0x1420 | f64 | | start extension length (>= tol) |
| 0x278 | 0x1438 | u8 | | tool inspection on (`InitVariables` branch; prm_ltool_inspect) |
| 0x320 / 0x324 | 0x14e0 / 0x14e4 | i32 / u8 | | alternate tool offset number (op+0x14e0) and its on flag (op+0x14e4; dialog `this+0x7960` / `this+0x8560`), used by `OutputBufferedToolChange` (section 8), **by use** |
Dialog writers (`CLFinishProp::MapToOp 0x18004dda0`, "down cutting" `OnDownCuttingPb 0x18004e490`, Easy `CEasyLFinishProp::MapToOp 0x18004ac30`) also write op+0x888 (lead in/out enabled, control 0x330), op+0x568 (cc type, ent+0x5d0), op+0x56a (cc side), op+0x56b, op+0x56c (cc optimize in control), op+0x2d2, op+0x1350 (corner break on).
Op fields read by the code: feed op+0x310 (neg = per rev), feed-type char op+0x32e, spindle op+0x328 (+0x32d dir), op+0x30c (offset / register number, by use), tool type short op+0x4b8 (masks 0x14a = types 1,3,6,8 and 0xb4 = types 2,4,5,7 select side logic), tool diameter op+0x4c0, max rpm op+0x548, clearance op+0xb78 (if op+0xb69 and > tol, else machine group +0x16a0, minimum 2 tol: this+0xe0).

## 3 InitVariables (`CLFinishTp::InitVariables 0x1800576a0`)
- Direction prm+0x188 -> cut-frame angle a (rad), `TopTurret = LATHETOOLCLASS::TopTurret(pclsLTool)`:
  | dir | TopTurret | a |
  |---|---|---|
  | 0 | yes | 0 |
  | 0 | no | -pi |
  | 1 | yes | -pi |
  | 1 | no | 0 |
  | 2 | any | -pi/2 |
  | 3 | any | +pi/2 |
  this+0x88 / 0x90 = cos / sin(-a), this+0x98 / 0xa0 = cos / sin(a). (Used by `RemoveShortSections`, `BreakIntoSections` to rotate to the cut frame and back; the simple case (prm+0x210 = 0) never rotates.)
- this[0xe8] = op+0x56a, this[0xe9] = 1 (forces the first `OutputBufferedToolChange` to run `lwr_sof`).
- this[0xb1] = TopTurret ? 12 : 13 (boundary id), this[0xb0] = from `OpActiveSpindle` and `BOUNDARYCLASS::YStatus` (advanced sections only).
- this+0xe0 = clearance (section 2 last paragraph).
- If prm+0x278 (tool inspection): this+0x1f8.. filled for `CToolInspection` (spindle op+0x328 / dir op+0x32d, max rpm op+0x548, feed op+0x310).
- 2026-12-17: directions 2 / 3 are accepted by the port (lathe_finish.c): the simple case never rotates, only the plunge removal and OpType read the
  direction. Checked: tien.mcam id 7 (direction 2), 4 moves. The lead block's contour extension / added line (vec +0x48 / +0x90) is made by
  build_lctour's `AdjustCtourRec` (formats/lathe_groove_bdry.md 4) before the plunge removal; the vector is then the block's own (TUTORIAL #1 op 3,
  tien ids 7 / 12). Still refused: op +0xb68 (SetFinLeadInOutLines).

## 4 Pass offset (`CLFinishTp::OffsetContour 0x180057d10`) - DECODED
Arguments from `CutOnePass`: N = prm+0, k, step = prm+8, stock X = prm+0x10 (+0x248), stock Z = prm+0x18 (+0x250), r = ltool_rec+8 if cc computer else 0, side = OneChain+0x18, tool point p = ltool_rec+0x30.
1. m = (step >= 0) ? (N - k) : k. **d = m * step + r.** (Step >= 0: pass 1 is the roughest, pass N is at d = r.)
2. copy the chain ctour.
3. If (stock X >= 0 or -stock X <= d) and (stock Z >= 0 or -stock Z <= d): one call `CLToolComp::lthcc0 0x1800bc0b0(op, 'F', ctour, ..., offset = d, stock X, stock Z, side, ...)`.
   Otherwise (a negative stock larger than d): first `lthcc0(offset d, stock 0, 0, side)`, then `lthcc0(offset 0, stock -X, -Z, opposite side)`.
4. `lthcc0` -> `LatheCutterComp0 0x1800b74e0` ('F'): coincident points (1e-12) deleted (one record left: fails, ok = 0); **distance = |offset| + min(stock X, stock Z)**, `ccomp_pock_from_ctour(ctour, 1, n, distance, 'L' if side == 0 else 'R', 1, min fillet angle, ...)` (not decoded; for a line / arc chain it is the geometric offset to the left (side 0) / right (side 1) of the chain direction, as measured for Face in lathe.md 6.4); then `OffsetCtourInfo` (per-record flags); `ShiftCtourInfo` only when |stock X - stock Z| >= tol (anisotropic stock, NOT DECODED).
5. `lthcc2_finish 0x1800b03d0(ctour, n, op+0x568, r, p)`: only when `cc_in_computer`: every record point (and arc centre) is moved by (-p.x, -p.y) (`move_ctour_pt` adds the vector), then first / last record clean-up (`special_case`, deletion of a first / last line that doubled back; NOT DECODED in detail).
6. cc in control (`cc_in_control(op+0x568)`) and op+0x56c: `OptimizeCompInControl(ctour, n, op+0x568, side, op+0x4c0)` (NOT DECODED).
7. field +0x40 of records 1 .. n-1 set to 0.
`cc_in_computer(t)`: t in {0, 2, 3}; `cc_in_control(t)`: t in {1, 2, 3}; t == 4 (off) is neither (formats/mcmill_2d_engines.md 0.3a). Hence **cc off: r = 0 and `lthcc2_finish` is skipped, but `lthcc0` still runs with d = m*step (the stock offset still applies; `lthcc0` has no "type 4 = unchanged" test in this path)**.

## 5 Plunge / undercut / back-side preparation (once per chain, before the passes)
- `apply_maximum_plunge_angle` (prm+0x178 = mode): 1 -> skip the first block; 2 -> `RemoveLatheCtourUndercut`; 3 -> `RemoveLatheCtourPlunge`; 0 (anything else) -> both, then **return** (the angle removals below are skipped). After modes 1 / 2 / 3: `if prm+0x179 == 0: RemoveLatheCtourBackPlungeAngle`; `if prm+0x208 == 0: RemoveLatheCtourFrontPlungeAngle(max angle prm+0x200, ...)`. All four `RemoveLatheCtour*` functions NOT DECODED (they edit the ctour).
- `lthcc1 0x1800b5480`: **a no-op unless `cc_in_computer(op+0x568)` and ltool_rec+0x60 != 0** (tool has a front / back edge angle entry). Then: `break_arcs_tool_a` at the tool edge angles (ltool+0x40, and +0x50 when ltool+0x61), a back-side test per record (`test_if_backside`), `make_subloops` / `find_inters_subloops` (removal of loops the tool cannot follow), possible `lreverse_ctour`. NOT DECODED.

## 6 Buffering and NCI per pass (`BufferPass 0x180052e90(op, machine, ctour, n, cc, dir, list)`)
For rec i = 1 .. n of the section ctour: gcode = 1 for 'L', 2 for 'A' (arc direction from rec+0x20); `check_change` collects per-record contour flags (manual entry text, spindle, feed, dwell, canned text: `BufferManualEntry`, `BufferCannedText`, `BufferDwellSS`) - NOT DECODED beyond the buffer types in CutOneSection. Defaults per entry: feed = op+0x310 (neg = per rev), spindle = op+0x328 / +0x32d from rec 1 on. Flags: rec 2 |= 1 (first cut), rec n |= 2 (last); `cc_in_control` and i == n: flag 0x8c (control cancel; G40 side). `BufferLinear 0x180052bf0` / `BufferArc 0x1800528b0` append 0x388-byte entries ('L' = 0x4c / 'A' = 0x41).
Corner-break feed (opcode 0x3d only): when `prm_lathe_corner_break` (op+0x1350 on) and rec+0x4c == 1 (the record made by `corner_break_ctour`) and the rec is not the interior of an arc pair: cb+0x38 (op+0x1388) == 1 -> feed = cb+0x40 (op+0x1390), type from cb+0x48 (op+0x1398: 'R' per rev, 'M' per minute, else flag 1); == 2 -> feed from a revs-per-move limit cb+0x50 (op+0x13a0) via `CLNciFmt::revs_per_move`, applied only when i > 1 (details NOT DECODED).
Corner break prm (op+0x1350): +0 u8 on, +1 u8 mode (0 chamfer / 1 radius, **by use**), +8 f64 (mode 1 size), +0x10 / +0x18 deg (mode 1 angles), +0x20 f64 (mode 0 size), +0x30 f64 (mode 0 angle, x 2*pi/360 / 2), `corner_break_ctour 0x1800af640` itself NOT DECODED.

### 6a ExtendPass (`0x1800552d0`)
If prm+0x259 && prm+0x260 >= tol and rec 2 is a line (2026-12-17: a pass that starts with an arc is left alone: tien.mcam id 12): `CalcTanVector` at rec 1 -> rec 2; unit tangent t (needs length >= 2 tol); the **start point rec 1 is moved to rec1 - t * prm+0x260** (rec 2 'L': the start point moves back along the line; rec 2 'A' (0x41): a new 'L' rec is inserted at rec 1 and the new rec 1 is the extended point). Only the start is extended; **there is no end extension in `ExtendPass`**. Not run for sections with noExtend (+0x38 = 1, set by section code only).

## 7 Sections (prm+0x210 = 1): structure only
`FindSections 0x180057420`: rotate by prm+0x218 deg, `BreakArcsAtQuadrants`, rotate by -2 * that, break again, rotate back, then `BreakIntoSections 0x180052100`: rotate to the cut frame (this+0x88/0x90), arcs broken at quadrants, then per segment (dy, dx in the cut frame): direction s = sign(dy) (0 when |dy| <= tol or when atan2(dy, dx) is within (prm+0x218 + 0.001) deg of 0 / 180 deg); a new section starts when s changes. Section types: **0 and 1 = walls (s = +1 / s = -1), 2 and 3 = flats (s = 0)** (cross-check: `RemoveShortSections` measures the x extent for types 2 / 3 and the y extent for 0 / 1 against prm+0x220; `CutOnePass` order mode 1 needs a type < 2 section else warning 0x640e, mode 2 needs type >= 2 else 0x640f). `RemoveShortSections 0x180058e90` merges short sections into the neighbour. `OrderSections` dispatch: `OrderSectionsAlternate 0x180058210`, `OnlyWalls 0x1800586c0`, `OnlyFlats 0x180058570`, `WallsFirst 0x1800587d0`, `FlatsFirst 0x180058350` (bodies NOT DECODED). `AdjustSection 0x180051590` (per section, only prm+0x210): `ExtendSection 0x1800554a0` / `ShortenFlatSection 0x1800598b0` / `ShortenWallSection 0x180059d70` / `TrimCtourEnd*` / `FindPointClear*` / `FindClearPlungePoint 0x180055bc0` / `CombineSections 0x180053a10` - all NOT DECODED. Section field +0x28 u8 done flag (cleared in `CutAllSections` into +0x2b), +0x29 u8 skip flag, +0x2a u8 direction, +0x38 u8 noExtend.
`CutFinalPass 0x1800540d0` (prm+0x210 && prm+0x241): `OffsetContour(N=1, k=1, step prm+8, stock prm+0x10 / 0x18 only)`; `wr_lin_move` gcode 0 (rapid) to the last entry point of the chain; ctour reversed and side flipped when prm+0x258; `OutputBufferedToolChange`; `CutOneSection(..., noExtend = 0)`.

## 8 OutputBufferedToolChange (`0x1800589c0(dir)`)
Skipped when `this[0xe9] == 0` and (not `cc_in_control` or dir == this[0xe8]). Otherwise: when op+0x14e4 and the tool-type mask test (types 1,3,6,8: use op+0x14e0 when dir != 1; other types: use it when dir == 1) the register op+0x30c is replaced by op+0x14e0, op+0x56a := dir, `CLNciFmt::lwr_sof(op, machine, 1, ok)` (the tool change / start-of-operation records, `LATHETOOLCLASS::SetBNciInfo`), then op+0x56a and op+0x30c restored, this[0xe8] = dir, this[0xe9] = 0. So **the tool change is written before the first pass (this[0xe9] = 1), and again only when control compensation switches side (alternating flats / walls sections)**.

## 9 NCI per pass, simple case (as read; same helpers as Face lathe.md 6.5)
1. (first pass of the first section) `lwr_sof` via `OutputBufferedToolChange`.
2. entry rapids to the chain's entry points (k = 1: all; k >= 2: the last only).
3. `enter_contour(start = first 'L'/'A' point, next = first later entry > tol, cc, dir, vec = prm+0x28)`: lead-in enabled only when **op+0x888 != 0 and (vec[0x38] || vec[0x39] || vec[0x48])**. For opcode 0x3d `enter_contour` does NOT apply the start extension `calc_ext_pt` (that is for 0x3c / 0xd2 / 0xca). **Without lead-in:** `add_rapid_from_prev_pt(prev_nc_pt, start)`, then `wr_lin_move` with gcode `fmt+0x293e` (0xffff -> the passed 0 = G0) to the start point (a repeat of the rapid, shorter than tol: not written). With lead-in: `calc_manual_ee_vector` / `CalcEEPoints` (+ `rotate_tp_vec`, `calc_arc_pts`): rapid to the lead-in start, optional line, optional arc (`wr_arc_move`), then to the contour start with the entry feed (vec+0x50, `'S'` at vec+0x58 = same as cut feed op+0x310, 'R' negates = per rev); details NOT DECODED.
4. the buffered 'L' / 'A' entries as feed moves (gcode 1, feed op+0x310 / per entry override), start point = rec 1.
5. `force_rapid_between_pts(1)`, `exit_contour` with vec prm+0xc8 (lead-out when op+0x888; otherwise nothing is written, as Face 6.5).
6. the next pass starts at step 2 (rapid in), so the rapid between passes is `add_rapid_from_prev_pt` to the new start point (direct, no clearance plane; the retract / clearance this+0xe0 is used by the section code only, NOT DECODED where).
7. After the last pass of the last chain: G0 to the exit points, `SendLToolHome`.

## 10 What is decoded well enough to port (by code only, no oracle yet)
**Simple case = one chain, OD or ID (direction 0 / 1), prm+0x210 = 0 (no sections), prm+0x241 = 0 (no final pass), no tool inspection (prm+0x278 = 0), corner break off (op+0x1350 = 0), no per-record flags / manual entries, equal stock X = Z, positive stock, step >= 0, cc computer (op+0x568 = 0) or cc off (4) or control (1) with no optimisation (op+0x56c = 0), op+0x56a in {0, 1}:**
- passes k = 1 .. N (prm+0), pass k = the chain offset by d = (N - k) * prm+8 + (tool radius if cc computer, else 0) + stock (min(X, Z)) to side L (op+0x56a = 0) / R (1) of the chain direction (section 4; the geometric offset itself is `ccomp_pock_from_ctour`, not decoded: use the existing 2D offset of the port, as done for Face);
- cc computer: all points moved by -(ltool+0x30, ltool+0x38) (`lthcc2_finish`; the Face port does the same);
- optional start extension (prm+0x259, prm+0x260) along the first tangent;
- per pass: rapid to the entry points (k = 1 all, else last), rapid to the contour start (no lead-in) or lead-in per `enter_contour` (NOT DECODED for the finish vec; port the no-lead case only), feed moves along the records at op+0x310 (neg = per rev), exit; after the last chain exit-point rapids + home;
- refusal conditions to port: prm+0x210, prm+0x241, prm+0x278, op+0x1350, plunge mode prm+0x178 not equal to 1 together with prm+0x179 == 0 / prm+0x208 == 0 (the `RemoveLatheCtour*` edits are unknown; they are a no-op on a profile with no undercut / plunge / back-side, **by use**, not read), negative or unequal stock, op+0x56a == 2, cc wear / reverse wear or control optimisation, per-record contour flags.

## 11 NOT DECODED / functions still to read (priority order)
1. `ccomp_pock_from_ctour` (mccore / mclathe helper) and `ShiftCtourInfo` (offset geometry, fillets, min fillet angle `set_min_fil_angle(op+0x56b)`); `special_case` and `lthcc2_finish` first / last record cleanup.
2. `RemoveLatheCtourUndercut`, `RemoveLatheCtourPlunge`, `RemoveLatheCtourBackPlungeAngle`, `RemoveLatheCtourFrontPlungeAngle` (called from `apply_maximum_plunge_angle` with prm+0x168..): needed to know whether defaults change the chain.
3. `CLEntryExit::enter_contour 0x18003f7d0` lead-in branch for the finish ee vec (`calc_manual_ee_vector`, `CalcEEPoints`, `calc_arc_pts`, `rotate_tp_vec`; vec fields +0x20 / +0x30 / +0x38 / +0x39 / +0x48 / +0x50 / +0x58 / +0x59 / +0x60) and `exit_contour 0x180040080`; `CLNciFmt::add_rapid_from_prev_pt` home branch (`fmt+0x2940`, set to 1 by `CutAllSections`).
4. Section path: `BreakIntoSections` (type 3 / flat boundary cases), `OrderSections*`, `AdjustSection`, `ExtendSection`, `ShortenFlatSection`, `ShortenWallSection`, `TrimCtourEndDistance / ToHLine / ToVLine`, `FindPointClearOfFloor(2) / Wall(2)`, `FindClearPlungePoint`, `CombineSections`, `RemoveShortSections` merge rule, `CutFinalPass` (read, only the call structure is documented).
5. `lthcc1` body (`test_if_backside`, `make_subloops`, `find_inters_subloops`, `break_arcs_tool_a`); `corner_break_ctour 0x1800af640`; `OptimizeCompInControl`; `OffsetCtourInfo`; `cc_control_gcode_2` (G41 / G42 words).
6. `FUN_1801ee540` geometry vtable +0x28 call (CompPart-like), `ToolComp`, `lchain_to_ctour_array` flags; the `OuterBdryCtour` result (only freed).
7. `FUN_180050ed0` / `CFinishToolInspection::DoToolInspectionRetract`; prm+0x168 reader of "start of cut compensated"; `BufferPass` per-record flag decoding (`check_change`, `BufferManualEntry`, `BufferCannedText`); where this+0xe0 (clearance) is consumed.
8. Values: no Finish sample was available - read prm_lfinish of millturn.mcam_8 ops 4 / 5 / 8 (tools/lathe_prm.py needs a Finish field table) and compare the pass count / step with `tools/lathe_passes.py` to confirm section 4's `m * step` rule and the cc-computer offset (r), and the NCI of the first pass for the no-lead case.
