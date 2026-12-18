# Lathe Rough (opcode 60): geometry / boundary half - decode notes (2026-11-24)

Status: DECODE only, nothing ported. Source: `decomp/mclathe_all.c` (local-only), functions cited as `Name 0xaddr`.
Extends `formats/lathe.md` 5 (read that first); the tool-compensation engine is `formats/lathe_toolcomp.md` (another agent), only
its call contract is recorded here (section 10). Labels: "by use" = inferred from how a value is used; NOT DECODED = not read.
`tol` = `*tol_exref`, the system tolerance (value not read here). Numeric literals below are the code's own.

## 0. Summary: what is ready to port, what blocks it

Decoded to a portable rule (target case: OD / ID, one way, equal steps + overlap, no tilt, stock = chained stock or op stock
polygon or none, cutter comp in control / off, part of lines and arcs):
- SetAbsRoughingAngle (2.3), the cut frame, `DefineStockCtour` (2.5, remaining-stock mode only), CompPart / CompStock / FindRemainingStock
  skeleton (2.4), `CompBoundaries` step order, signs and trims (3), `FindCtourSections` (4), `RoughArea` (5), `RoughOneSection`
  (6), `FindSectionCutDepths` / `GetSectionCriticalDepthsOneWay` / `set_steps_between_depths` / `add_cut_depths` (7, checked against
  lathe.md 5.4: it holds, details added), the whole intersection layer (8: `find_inters_4_boundary`, `find_ctour_hline_inters`,
  `test_intersection`, `sort_inters`, `remove_*`, `filter_by_section_*`), `FindCutPoints` one way (9), `RoughOnePass` decision
  flow and `make_entry_moves` / `make_cut_moves` (10).
Blocks (all listed in 12): the cc-off / in-control case needs the part and stock offset by stock-to-leave only (lthcc0, contract in
11); `apply_maximum_plunge_angle` (RemoveLatheCtourPlunge / Undercut / Back / FrontPlungeAngle) runs in CompPart with the default
settings (prm+0x1a8 = 0) and is NOT DECODED; `remove_stock_undercuts` (NOT DECODED, no-op for monotone contours);
the stock polygon -> stock ctour (`OuterBdryCtour`: CalcEEAngle, AdjustStockBdry, InitEETanAngles NOT DECODED); the tail of
`make_retract_moves` (partly read) and `find_end_of_along_cut` / `BufferCutAlongCtour` / `BufferMoveLinear` (contour following
of the retract); one oracle discrepancy for pass 1 (10.6). Without those the passes' moves cannot be reproduced; the boundary,
section and depth parts can.

## 1. Data layouts (as used here)

- **ctour_rec** 0x60 bytes, 1-based (rec i at base + i*0x60, rec 1 = start point, slot 0 unused): +0 / +8 end point x / y,
  +0x10 / +0x18 arc centre, +0x20 CW flag, +0x21 type 'L' / 'A'. x = lathe Z, y = lathe X (lathe.md 5.3). A copy to a new array
  keeps rec 1 and forces its type byte (+0x21 of rec 1 = +0x81 of the array) to 'L' (bnci_lrough after `copy_ctour`).
- **find_ctour_range(ctour, n, &xmax, &xmin, &ymax, &ymin)** 0x180017b00 (argument order read from its writes: p3 max x, p4 min x,
  p5 max y, p6 min y): bounding box of rec 1 and every record end point; every arc is first cut at its quadrant points
  (`break_arc_q`, step pi/2) and those points are included. `find_2_ctour_range` = union of two ctours (a ctour with 0 records is
  skipped; outputs start at 0.0). n < 2 asserts.
- **cut frame**: `rotate_lctour(ctour, n, c, s)` with (c, s) = (cos(-a), sin(-a)) = geom +0xd18 / +0xd20 = CLRoughTp +0x170 / +0x178
  (to the cut frame) and (cos a, sin a) = geom +0xd28 / +0xd30 = +0x180 / +0x188 (back to the world). a = geom +0xd10 = CLRoughTp
  +0x108. In the cut frame passes are horizontal lines y = depth, depth stepped downwards ("D" frame).
- **section** (CLRoughTp +0xd8 array of 0x40 bytes, 1-based, element 0 unused, count i16 at +0xf8): +0 u8 rising flag, +8 min y,
  +0x10 max y, +0x18 / +0x20 end point of the section's last record (x / y), +0x28 'P', +0x2c index of that last record,
  +0x30 section number, +0x38 done flag. Rec -> section map: i16 array at +0x1c8 (index = record number).
- **l_inters_rec** 0x20 (CArray at +8 data, +0x10 count; 1-based): +0 / +8 point, +0x10 type ('P' part, 'C' stock, 'I' implied
  boundary, 'S' stock re-intersection), +0x14 ctour record index ('P' only, else 0), +0x18 section number (`add_inters`:
  map[record] for 'P', 0 otherwise).
- **CutDepthsType** 0x20: +0 entry height, +8 cut depth, +0x10 exit height, +0x18 u8 "critical depth" flag.
- **pass buffer** (this+0x198, entries 0x28 bytes, count i16 at +0x1b8, 1-based): +0 / +8 point, +0x10 type char, +0x14 record,
  +0x18 section, +0x1c u8 "along the contour" flag, +0x1e GCODE (1 = G1), `add_to_list 0x1801f7f40`.
- **OneArea** 0x28: +0 / +4 first / last record of the part ctour, +8 / +0xc first / last record of the stock ctour (CArray at geom +8).
- CRoughTpGeometry (the object `GetAllGeometry` fills; vtable +0): raw part ctour +0x30 (count i32 +0x38), comp part +0x40 (+0x48),
  raw stock +0x50 (+0x58), comp stock +0x60 (+0x68), +0x70 (+0x78) spare; areas CArray +8 (count at +0x18); entry points +0x80
  (count +0x6c0), exit points +0x6c8 (count +0xd08), side char +0xd0c ('D','U','L','R'), angle +0xd10; each ctour buffer is
  `AllocCtourRecMemNormal(0x7d1)` (2000 records, `InitVariables 0x1801ed8b0`).

## 2. GetAllGeometry 0x1801ed430 (ent = the op record, op = ent+0x68, prm = ent+0x1228, tool = ent+0x520, param_2 = remaining-stock flag this[0x120])

### 2.1 Order
1. `InitVariables` (buffers), `close_solid_chains_temp_file`, `chain_regen_op`, `chains_from_db_op(op list entry, 0xff)`. No chain -> fail.
2. If op+0xb68 != 0 (ent+0xbd0): `OuterBdryCtour(op id, op, prm+0x58 lead in/out block, prm+0x48 (double), 0, 0, 0, &n)` -> a ctour of the
   op's stock polygon boundary (2.6); if it returned one, the op is stored again (`TpPartOpList::UpdateListAndDB`; OuterBdryCtour writes
   a modified copy of the op back, see 2.6).
3. `CLChainAndCtour::build_lctour(op, prm+0x58, chains, 1, part buf, stock buf, &part n, &stock n, buffer capacity, 1, prm+0x48,
   entry pts, exit pts, &nEntry, &nExit, &ok)`; chains freed; `ResetEELinePrm`. !ok -> assert 0x5b9. part n < 1 -> warning 0x1282.
4. Stock from the op's stock polygon: if op type (op +4 / ent+0x6c) != 0xca and op+0xb68 == 1 and the chained stock has < 1 record and
   OuterBdryCtour returned a ctour: that ctour is copied into the stock buffer (+0x50) (count = its n). **A chained stock wins over
   the polygon**; with neither, stock count is 0 (no stock boundary at all; RoughArea then uses the part's top only).
5. `SetAbsRoughingAngle(op_view = ent+0x738.., prm+0x28 angle (ent+0x1250), direction prm+0 (i16), raw part, part n, &angle +0xd10, &side +0xd0c)`; cos / sin of -a and a stored (+0xd18..+0xd30).
6. If param_2 (this[0x120]) != 0: `DefineStockCtour`. Then vtable +8 `CompPart(op, prm, tool, param_2)`, vtable +0x10 `CompStock(...)`, `FindRemainingStock(op, tool, param_2)`.

### 2.2 build_lctour 0x180016980 (chain state machine, param_4 = 1)
Walks the op's chains in order with state s = 0 / 1 / 2 / 3. A chain whose first entity is a point entity (`ent type 1`): in state 0 it is an **entry point**
(`world_to_view(.., op view +0x6d2)`, appended to the entry list; count limit = capacity, else fail); in states 2 and 3 an **exit point**
(state -> 3). Any other chain: state 0 -> the **part**: `lchain_to_ctour_array(chain, part buf, view, capacity, 1, &n, &flag, ..., prm+0x48)`;
then for op types 0x44 / 0xe0 the op byte +0x888 is temporarily set from four flag bytes (not relevant to rough), vtable +0x28 of the
CLChainAndCtour (a part-validation / "make ccw" hook, NOT DECODED which) is called on (part, &n, op); state 2. State 2 -> the **stock**
chain: same conversion into the stock buffer, count -> stock n, state 3. A third contour chain, or a second part after state 3, fails.
Result ok = 1 for param_4 == 1 whenever no step failed (param_4 == 0 / 2 add count requirements, not used by rough).
So the op's chain list for a rough op = [entry points] part [stock] [exit points].
`lchain_to_ctour_array` (chain -> records, coordinates in view; the 5th argument prm+0x48 is a tolerance-like double, id 10205):
NOT DECODED.

### 2.3 SetAbsRoughingAngle 0x1801edd40 (decoded)
`ang` = prm+0x28 (radians as written), dir = prm+0 (i16):
- dir 2: a = ang - pi/2, side 'L'. dir 3: a = ang + pi/2, side 'R'. (no range test)
- dir 0 / 1: (x range, y range) = `find_ctour_range` of the raw part; both y values pass `RemoveWCSOriginFromY(.., op_view)` (the WCS origin offset removed).
  With ymax, ymin: above = (|ymax - ymin| >= 1e-12) ? (|ymin| < |ymax|) : (ymax > 0).  (equal absolute values -> not above)
  dir 0: above -> a = ang, 'D'; else a = ang + pi, 'U'.   dir 1: above -> a = ang + pi, 'U'; else a = ang, 'D'.
  (matches lathe.md 5.3; the equal-|y| tie and the flat case were not stated there.)

### 2.4 CompPart 0x1801ebd30 / CompStock 0x1801ebf60 / FindRemainingStock 0x1801ed1e0 (param_4 = this[0x120])
- **CompPart**: `copy_ctour(raw part -> comp part)`; `CLToolComp::apply_maximum_plunge_angle(op, tool, prm+0x198 [prm_lathe_plunge], op+0x1480 (double), op+0x1488 (char), prm+0 dir, comp part, &n)`
  (0x1800b2be0; selector prm+0x1a8: 1 -> neither remove step; 2 -> `RemoveLatheCtourUndercut`; 3 -> `RemoveLatheCtourPlunge`; any other value,
  incl. the default 0 -> both; then if prm+0x1a9 == 0: `RemoveLatheCtourBackPlungeAngle`; if op+0x1488 == 0: `RemoveLatheCtourFrontPlungeAngle(op+0x1480)`;
  **all NOT DECODED**: they edit the part contour for tool reach); then `lthcc1(part, &n, tool, op+0x568, op+0x56a, 'R', 0.0)`; **`lthcc0` only when param_4 != 0**
  (remaining-stock mode; arguments: `'R'`, r = 0.0, stock X / Z = prm+0x38 / +0x40, side op+0x56a, flags (0, 1, 0), angle -geom+0xd10, hint (0,0));
  then if `cc_in_control(op+0x568)` and op+0x56c: `OptimizeCompInControl(part, n, op+0x568, op+0x56a, op+0x4c0)` (NOT DECODED).
  So in the normal mode the comp part is the raw part after the plunge step, lthcc1 and OptimizeCompInControl; the stock-to-leave offset happens in CompBoundaries (3).
- **CompStock**: stock n < 2 -> nothing. Else copy raw -> comp stock; if param_4: `OptimizeCompInControl(stock, .., 1, op+0x56a, op+0x4c0)`;
  `rotate_lctour` to the cut frame, `break_ctour_arcs_q` (arcs split at the quadrant points of that frame), rotate back.
- **FindRemainingStock**: `delete_ctour_coincident_pts(comp part, tol)` and the same for the comp stock (coincident consecutive points removed).
  param_4 == 0: ONE area {1, n part, 1, n stock} (= part and stock whole; the area list of 5.1 then has one element). param_4 != 0: `FindOverlapAreas`
  (0x1801ecff0 ... FindFirstOverlapArea / FindNextOverlapArea / RemoveAreasOfAir / RemoveAreasOfNoStock: decoded 2026-11-28, lathe_rough_rest.md 12).

### 2.5 DefineStockCtour 0x1801ec090 (only when this[0x120] != 0 and stock n < 2; remaining-stock mode, NOT target, decoded fully)
Part (raw, +0x30) rotated to the cut frame; range (xmax, xmin, ymax, ymin); first record (x1, y1) and last record (xn, yn) read in the cut frame; part rotated back.
If |ymax - ymin| >= tol and |xmax - xmin| >= tol: stock = (x1, y1) 'L'; if |y1 - ymax| > tol: add (x1, ymax); add (xn, ymax); if |yn - ymax| > tol: add (xn, yn) (all 'L'); stock n must be >= 2 else n = 0; then rotated to the world.
I.e. a one-sided "step" envelope at the part's top between its first and last x.

### 2.6 Stock polygon -> stock ctour: OuterBdryCtour 0x1800381a0 -> `CAppBdry::OpOuterBdryCtour 0x180037a50` (partly decoded; 2026-11-28: decoded in full with corrections, lathe_rough_rest.md 13)
- `InitVars 0x1800366c0` (op type 0x3c / 0x47 / 0xca / 0xce / 0xd2 / 0xd5: chains -> `build_lctour` again, so the part ctour is rebuilt; types 0x3d / 0x48 / 0xd3 use a given ctour). Needs the lathe stock: spindle `OpActiveSpindle`, polygon
  index `bdryIndex` = 0x1b (left spindle) or 0x1d (right); +1 when `YStatus(bdryIndex)` is -1 with the turret on top, or +1 with the turret at the bottom (the same mirror rule as lathe.md 7.2); no polygon -> fail.
  `odOp` from the op's direction (prm+0 for 0x3c family, +0x2628 field for 0x3d / 0xca) else from the tool; `rhOp` from the tool orientation (1, 4, 5, 8).
  Stock = `BOUNDARYCLASS::ExportBdryEnts(bdryIndex)` (tp_ent array, lathe.md 7.2), part = `CtourRecs2BdryEnts`, shifted by minus the WCS origin and imported as boundary 0x19. `FindOuterBdryPts`, `AdjustStockBdry` (482 lines, NOT DECODED).
- `FindOuterBdryPts 0x180034940` (decoded): `TestPoint` of the part's start and end point against the stock polygon (0 outside, 2 on, else inside); `IntersectBdrys(stock, part)` (<= 100 points).
  0 intersections: fails only if the start point is outside. 1: classified by testing the intersection chain entity's start / end against the polygon; the point becomes the start (entry) or end (exit) intersection; the other side's angle is set to -1.
  >= 2: the intersection nearest (Euclid) to the part's start point (end point) is the start (end) intersection, unless that point was "on" the polygon (TestPoint 2), in which case the angle is not reset; `InitEETanAngles` (NOT DECODED).
- `FindOuterBdry 0x180034830`: after FindOuterBdryPts, `CalcBdryPtsNAngles` for the start and for the end (a ray from the part start / end point along the lead-in / lead-out angle (`CalcEEAngle`, `DecodeAngle`; NOT DECODED) of length 2 * (stock width + height) intersected with the polygon: the nearest hit is the start / end intersection) then `MakeOuterBdryCtour`.
- `MakeOuterBdryCtour 0x1800373e0` (decoded): rec 1 = the lead-in point (`_DAT_1804a11b0`) only when `AngleValid(entryAngle)` (angle >= 0 or exactly -2 / -3 / -4 within tol); then the start intersection, then every stock entity from the one holding the start intersection to the one holding the end intersection, in the direction (+1 / -1) given by comparing the two entity indices (equal entity: by the parameter order of the two points), as 'L' records or arcs ('A', centre, CW = sweep < 0; entities reversed when the walk goes against their direction), skipping a point equal (tol) to the previous one; then the end intersection (line or arc end), then the lead-out point (`_DAT_1804a1230`) when `AngleValid(exitAngle)`. Points are shifted back by the WCS origin (`AddWCSOriginToPt`).
- `OpOuterBdryCtour` post-process (decoded): if entry angle valid the first record is dropped (`records shift down`, count - 1); if the exit angle is valid and the op type is 0x3c / 0xd2 / 0xca, the last record is dropped unless a direction test on the part's end vector, the exit angle (the 4-way test on OpDir / turret top giving `bVar8`) says otherwise; the result is `AllocCtourRecMemNormal(n + 1)` records. `SetLeadInOutLines(this, prm+0x58 block, ...)` then **rewrites the op's lead in / lead out block** and the whole op copy is written back to the op (`UpdateListAndDB` in 2.1 step 2). The direction test details: NOT DECODED beyond this sentence.
- Consequence for the port: the stock-polygon case needs CalcEEAngle / DecodeAngle / AdjustStockBdry / InitEETanAngles and the lead rewrite. Chained stock (any ctour) does not.

## 3. Glue in bnci_lrough before CompBoundaries (per area i, lathe.md 5.1 gives the loop) and CompBoundaries 0x1801fa550

### 3.1 Inputs prepared by bnci_lrough (normal mode, this[0x120] == 0)
- part c8 = comp part records [first .. last] of the area, stock c0 = comp stock records [first .. last] of the area (both via `copy_ctour`, rec 1 type forced 'L').
- rawStart / rawEnd = rec 1 and rec n of the **raw** part (geom +0x30), p_2d each (passed as CompBoundaries param_5 / 6). In remaining-stock mode: rec 1 / rec n of c8 instead.
- max / min points (param_7 / 8) = (xmax, ymax) / (xmin, ymin) of c8 (+ c0 when the raw stock count >= 2) in the WORLD frame (`find_ctour_range` / `find_2_ctour_range`); used only by the implied boundary.
- `top` (CompBoundaries param_4) = max of ymax over c8 and c0 **in the cut frame** (c8 rotated by (+0x170, +0x178), range, rotated back by (+0x180, +0x188); same for c0; the larger y).
- semi finish copy buffer and the stock-copy buffer: allocated by `alloc_nc` (4 ctour buffers of 0x60-byte records).

### 3.2 CompBoundaries (params: part P (c8, n), stock S (c0, m), stock copy K (count kn), semi-finish copy F (count fn), r out, top, rawStart, rawEnd) - step by step
1. `r` (= *param_3) = ltool_rec+8 (tool nose radius) **if `cc_in_computer(op+0x568)`, else 0.0**. (cc "in control" and cc off both give r = 0.)
2. flags: `firstIsArc` = P rec 2 type == 'A'; `lastType` = P rec n type.
3. If m > 0: if |P rec n - S rec 1| < tol, or |P rec 1 - S rec m| < tol (distance of end points): `lreverse_ctour(S)` (the stock must run from the part's start side to its end side). If still m > 0: rotate S to the cut frame, `remove_stock_undercuts(S, &m)` (NOT DECODED; no-op for stock without overhangs), rotate back, `copy_ctour(S -> K)`.
4. If kn > 0: `AdjustStockCtour 0x1801fa3b0` (decoded): needs kn >= 3; K in the cut frame; ranges (xmax, xmin, ymax, ymin); while rec 2.y and rec 1.y differ by < tol and xmin < rec 1.x < xmax (strict): delete rec 1 (stop when n < 3); then while |rec n.y - rec n-1.y| < tol and xmin < rec n.x < xmax: delete rec n; K rotated back. Then `lthcc1(K, &kn, tool, op+0x568, op+0x56a, 'R', extra)` with extra = **-1.0 when prm+0 < 2 (OD / ID), +1.0 for faces**.
5. If prm+0x1d8 (semi finish): `copy_ctour(P -> F)` (uncompensated, world frame, kept for SemiFinish).
6. `lthcc0` on P: mode 'R', first = 1, r, stock X = prm+0x38, Z = prm+0x40 (**0 / 0 in remaining-stock mode**), side op+0x56a, flags (0, 1, `m > 0`), angle = -this+0x108, hint (0,0). Failure (ok = 0) -> CompBoundaries fails (assert 0x286 in bnci). Then if kn > 0: `lthcc0` on K, same r / stock / side / angle, flags (0, 0, 0).
   Both calls offset by `|r| + min(stockX, stockZ)` (11): **with cc off or in control, r = 0 and P and K are still offset by the stock-to-leave**.
7. `lthcc2_rough(P, &n, op, tool, side char this[0x112], rawStart, rawEnd, firstIsArc, lastType == 'A')` (updates rawStart / rawEnd in place, by use; contract in 11).
8. Rotate P to the cut frame; y of rawStart in the cut frame (rawStart rotated by the same rotation) -> hs; **`TrimCtourStartDownToHeight(P, &n, max(hs, top) + r)`** (n < 2 afterwards: assert 0x2f2); same with rawEnd -> he: **`TrimCtourEndDownToHeight(P, &n, max(he, top) + r)`**; assert 0x2ff; rotate P back.
   - Both trims do nothing when (P ymax - P ymin) < tol. Start trim (h = height): loop while n > 1: y1 = rec 1.y, y2 = rec 2.y; stop if y1 < y2 + tol (the first piece is not descending); if y1 > h + tol and y2 > h + tol: (n == 2: stop) delete rec 1 and loop; else stop if |y2 - h| < tol, or both <= h + tol, or h <= y2; if y2 < h < y1: the first record is cut so that rec 1 lies on y = h (line: x = x2 + (x1 - x2) * (h - y2) / (y1 - y2), assert 0x16e if |y1 - y2| < tol; arc: ra = mean of centre-to-start and centre-to-end distance, x = cx -+ ra * cos(asin((h - cy) / ra)) (minus when the arc's CW flag is 0), rec 1.y = h) and rec 1 type forced 'L'.
   - End trim: loop while n > 1: stop if y_n < y_(n-1) + tol (the last piece is not rising); if y_n <= h + tol or y_(n-1) <= h + tol if y_n > h + tol and y_(n-1) > h + tol it deletes rec n (unless n == 2) and loops; else it stops if |y_(n-1) - h| < tol, both <= h + tol, or h <= y_(n-1); if y_(n-1) < h < y_n the last record is cut at y = h (same formulas, new end point (x, h)); assert 0x1ea for a degenerate line.
9. `find_ctour_range(P)` in the world frame: ymax, ymin -> `RemoveWCSOriginFromY` -> the **stock translation (x, y)** applied to S with `xlate_lctour(S, m, v)`:
   `ymax`, `ymin` as above (WCS origin removed), `r` = step 1, `above` = |ymax - ymin| >= 1e-12 ? |ymin| < |ymax| : ymax > 0 (so equal |ymax| and |ymin| counts as below; flat part: ymax <= 0 counts as below)
   - dir 0: v = (0, +r) when above, (0, -r) otherwise.
   - dir 1: v = (0, -r) when above, (0, +r) otherwise.
   - dir 2: v = (+r, 0). dir 3: v = (-r, 0). any other direction: assert 0x340.
   (lathe.md 5.3 sign table confirmed; the translation is of the **uncompensated stock S**, not of K.)
10. If this[0x120]: prm+0x198 = 1. `SetImpliedBoundary` (only acts when prm+0x1a8 in {1, 2} and prm+0x1a9 != 0 and prm+0x198 != 0; NOT in the samples (0x1a9 = 0), `HandleImpliedStockBoundaries 0x1801fb050` NOT DECODED).
11. Rotate P to the cut frame; if kn > 0 rotate S and K too. **Cut direction sign** this+0x220 = +1 when P rec n.x > P rec 1.x, else -1.
12. Implied-boundary start record (only when 0x1a8 in {1,2} && 0x1a9 && !0x198 ... skipped otherwise; RoughArea repeats a similar test).
13. `break_ctour_arcs_q` on P, and when kn > 0 on S and K; then (kn > 0) `trim_ctour_start(P rec 1, K, &kn)` and `trim_ctour_end(P rec n, K, &kn)` (clip K to the part's end points; NOT DECODED beyond the names).
14. cc in control and op+0x56c: `OptimizeCompInControl(P, ...)` (NOT DECODED).
Result: P, S, K in the **cut frame**; P compensated + trimmed; S = stock shifted by r; K = stock offset by lthcc1 / lthcc0 (the stock the cuts intersect, 8); F in the world frame.
2026-11-27: re-read in full for compensation in the computer and ported (viewer/lathe_rough.c + viewer/lathe_toolcomp.c): formats/lathe_toolcomp.md 16.4;
checked on lathe.mcam_8 ops 1 / 2 and millturn.mcam_8 op 2 (formats/lathe_oracle.md).

## 4. FindCtourSections 0x1801f21e0 (decoded; P in the cut frame, arcs already broken at quadrants)
Section 1 starts with min = max = rec 1.y; map[1] = 1; sec = 1; dirCur = 0. For i = 2 .. n:
- dy = y_i - y_(i-1). If tol < |dy| <= 0.001 and |x_i - x_(i-1)| >= 0.001: with the unit vector u = (dx, dy)/len and w = (sign dx, 0): if |cross(u, w)| < tol then dy = 0 (a long, nearly flat record counts as horizontal).
- if dirCur == 0 and |dy| > tol: dirCur = sign(dy). `next` = sign of (y_(i+1) - y_i) (0 when |.| <= tol; no flat rule; only for i < n).
- section.min = min(section.min, y_i); section.max = max(...); section.rising = (dirCur == +1); done = 0; map[i] = sec.
- if i < n and next != 0 and dirCur != 0 and next != dirCur: close the section (end point = record i's end point, record index i, section number, type 'P'), sec++, start a new element with min = max = y_i, dirCur = 0.
After the loop the last section gets end point = rec n end point, index n. Element +0x40 (section 1 flag) etc. as in 1. So a section is a maximal run of records whose y changes in one direction (flat records are allowed anywhere); rising sections are skipped by RoughArea (except section 1).

## 5. RoughArea 0x1802016b0 (params: machine, P, &n, S, &m, K, &kn, pdef, op, prm) - decoded for one way
1. zigzag = prm+0x30 != 0 (this[0x90]); `set_overlap_angle 0x1801fa230` -> this+0x100: if prm+0x1b9 == 0 (default): **pi when P rec n.x >= rec 1.x, else 0**; else from prm+0x1c0 (degrees) and the tool angles (+0x10 / +0x14 of ltool: `*(u16 *)tool` orientation in {1,3,6,8} uses (pi/2 - (a - tool+0x20)) etc.), capped at pi/2; NOT fully transcribed.
2. `find_2_ctour_range(P, S)` -> (xmax, xmin) and **ymax (local), ymin** passed to the section depth code as `hi` / `lo`.
3. `FindCtourSections`. If exactly 1 section and (section.max - section.min) < tol: that section's flag := 1.
4. Implied boundary start record: only if prm+0x1a8 in {1,2} && prm+0x1a9 && !prm+0x198 (not in the target).
5. `top` (this+200) = ymax of P; if m > 0 (K count kn > 0 is the test in the code: "0 < *param_7"): mode 0: ymax of S; if top + tol < ymax(S): top = ymax(S). Remaining-stock mode: max over K and S. this+0x360 = top.
6. horizontal-record list this+0x98 (count i16 at +0xc0): for i = 2..n: 'L' records with length > tol and |y_i - y_(i-1)| < tol, entry = record index i.
7. `RoughOneSection(s)` for s = 1; then repeatedly the next section s' > s with flag == 0 (the scan stops at the section count). After each: `this[0x26b] = 1`; this+0x280.. = prev pt; zigzag: `RetractMove`... + a G1 (not the target). When no further section: `add_end_cut_position(prm+0x151, prm+0xf8)`; if !pdef (bnci's flag) and the part group has no part (`PartDefined`): rapid to (prev x, max(top, prev y) + 0.25 * doc) rotated back, shifted by the tool vector; `force_rapid_between_pts`. Between sections: the prev point (this+0x270) + (section end y or prev y, whichever larger) + 0.25 * doc is stored (this+0x290 / 0x298) for the next section's start (this[0x26a] = 1).

## 6. RoughOneSection 0x180201ff0 (s = param_11; decoded for one way, no tilt)
- start record (this+0x228, an l_inters_rec): s == 1: P rec 1 point, 'P', record 1, section 1; **section 1's max y := top** (`elem[1] +0x10 = this+200`); this[0x268] = 0. s > 1: section (s-1)'s end point (type 'P', record = its +0x2c, section number = (s-1)'s number + 1); this[0x268] = 1. this[0x269] = (s != section count). `*param_12` := the next section index >= s with flag == 0 (or the last).
- `FindSectionCutDepths(prm, P, n, s, list, &count, hi, lo)` (7). For pass k = 1 .. count: (Esc aborts) entry = list[k].+0, cut = list[k].+8, exit = list[k].+0x10; one way, no linked op: `RoughOnePass(k, count, entry, cut, 1e38, exit, ..., tilt flag = 0)`. Zigzag cut method 2 and the linked (pinch turn) op swap / modify entry and exit (prm+0x1f8, `this[0x111]`): NOT target. Tilt (this[0x91]): after a pass the next entry / exit heights are replaced by the pass end + overlap: NOT target.
- Per-section pass memory: this[0x1ea] = "last pass of the previous call had a retract" flag, buffer count reset (this+0x1b8 = 0) before every pass.

## 7. Depth rule - exact (FindSectionCutDepths 0x1801fc800, checked against lathe.md 5.4)
Inputs: doc = prm+8, minc = prm+0x1d0, overlap = prm+0x18, useOv = prm+0x20, equal = prm+0x10, var = prm+0x2e9, tilt = this[0x91] (prm+0x2e0 > 0.01), this[0x518] (read only, never written in the rough group of the dump; by use 0).
1. |doc| < tol: ONE pass, entry = cut = exit = section.min (list count 1, flag 0).
2. critical depths c[] (`GetSectionCriticalDepthsOneWay 0x1801fd140`; minc2 = max(minc, tol)):
   - s == section count and section flag == 0 -> c = [section.max, section.min] (the code saves max first, then min, and returns before the reversal; so c[0] = max, c[1] = min, top first).
   - else: `GetCtourRoughSection(.., mode 1)` -> contour R: if s == 1 and section 1 flag != 0: the whole part; otherwise the part's records from the **end record of the section** (+0x2c) to the part's end (if the section is rising: from the previous section's end), recs copied starting at old index (e-1): R rec 1 = old rec e's end; R rec 1 type 'L'; then `remove_stock_undercuts_right_to_left(1, R, ..)` when R's last x < first x ... (cases: end x < start x -> right_to_left(1, .., 1); else left_to_right(1, .., 0); NOT DECODED, no-op for a monotone remainder). If R has < 2 records the list stays empty (assert 0x276).
     save section.min; for each 'L' record j of R with |y_(j-1) - y_j| < tol: if y_j < section.max - tol and y_j > last saved + minc2 + tol: save y_j; if |section.max - last saved| >= tol: save section.max; then the list is reversed (top first).
   So with overlap ON the list only supplies c[0] = section.max (for section 1: top) and c[count-1] = section.min.
3. choose how to step (list c, count cn):
   - `A` = (equal && !tilt) || !useOv || var.
   - not A (equal off or tilt, overlap on, var off): `set_steps_between_depths(c[j-1], c[j])` for every pair, each followed by marking the last pass "critical" (+0x18 = 1).
   - A and (equal == 0 || tilt): if !useOv and !var: pairwise as above; else (useOv): `set_steps_between_depths(c[0], c[cn-1])`.
   - A and equal && !tilt (**target**): if !useOv and cn > 2: for each consecutive pair (hi, lo), span = hi - lo: if span > doc: nn = trunc(span / doc); m = minc < tol ? 2 tol : minc; step = (span - nn * doc < m) ? span / (nn + 1) : doc; `add_cut_depths(hi, hi - step)`, then nn - 1 more `add_cut_depths(prev cut, prev cut - step)`, then `add_cut_depths(prev cut, lo)`; else (span <= doc) `add_cut_depths(hi, lo)` and mark critical. Otherwise (useOv, or cn <= 2): `set_steps_between_depths(c[0], c[cn-1])`.
4. `set_steps_between_depths(top, bottom)` (0x1801fe970): span = top - bottom; var -> `SetPecksBetweenDepths` (NOT target). If doc < span: nn = trunc(span / doc) (i16); m = min(minc, doc - tol) when minc >= tol, else 2 tol.
   - equal: if m < span - nn * doc then nn += 1; step = span / nn; pass 1 = `add_cut_depths(top, top - step)`, pass j = `add_cut_depths(cut_(j-1), cut_(j-1) - step)` (each cut depth is the previous cut minus step, accumulated in floating point; the bottom is NOT snapped).
   - not equal: rest = span - nn * doc: rest < tol: nn passes of doc (no final pass); rest <= m: nn + 1 passes of span / (nn + 1); else nn passes of doc then `add_cut_depths(last cut, bottom)`.
   - span <= doc (also span == 0): one `add_cut_depths(top, bottom)`.
5. `add_cut_depths(prev, cut)` (0x1801fe700) one way: useOv: entry = exit = prev + overlap; else entry = prev, exit = cut. (Zigzag: odd / even passes swap and use the previous element's exit / entry: not target.) Pass numbers are the list indices (1-based); the list is what `RoughOneSection` loops over.
Consequences: the first pass of section 1 has entry = exit = top + overlap, which is above top + tol, so 8's `find_inters_4_boundary` finds nothing at that height (only the implied boundary) - see 10.

## 8. Intersection layer (decoded)
### 8.1 find_inters_4_boundary 0x1801ffb00(part P, stock K, n, kn, h, list, &count)
- If h > top + tol (top = this+200): count = 0, only the implied-boundary intersections (none unless implied boundary) -> returns true with an empty list (even count).
- Else try heights h, h - 1e-5, h + 1e-5, h - 1e-4, h + 1e-4 (the first that gives an even count after the cleanup wins; failure at all five -> returns false, count 0). For each height: count = 0; `find_inters_implied_boundary` (lines this+0x128 / +0x148 only written by HandleImpliedStockBoundaries (NOT DECODED), assumed no hit in the target); `find_ctour_hline_inters(P, h, 'P')`; if kn > 0 `find_ctour_hline_inters(K, h, 'C')`.
  If count == 2 and rec 1 and rec 2 are both 'I': next height. Else `sort_inters(sign)` with sign = -1 when P rec 1.x <= P rec n.x else +1; if count == 3 and types (I, C, I): count = 0, next height; `remove_duplicate_inters`, `remove_extra_stock_inters`, `remove_extra_inters`; even count (n/2 - floor(n/2 + tol) <= tol) -> done (but count == 2 with both 'I' is reset to 0 and false); odd -> count = 0, next height.
- `sort_inters 0x180200c00`: exchange sort so that **x increases along the part's direction** (descending sign * x): records with |dx| >= tol are ordered by x; equal x (|dx| < tol): 'C' before 'P'; both 'P': smaller ctour record index first. Then if the last three points all coincide (< tol) the last one is swapped with the one two before (tail clean-up, partially read).
- `remove_duplicate_inters`: for consecutive records closer than tol: an 'I' next to a 'C' removes the 'I'... (I / C / P cases handled; only 'I' related in the target = none): by use no-op without implied boundary.
- `remove_extra_stock_inters`: scanning the sorted list with a state machine P -> C -> P: when a 'C' lies between two 'P's, that 'C' record is removed (done twice, forward then reverse scan: removes the last such 'C' seen). So a stock hit between two part hits is dropped.
- `remove_extra_inters`: removes odd-man-out records: (I, C) / (C, I) pairs at the ends; for 4 records with a leading non-P and three P... (the case "C, P, P, P" at the part ends: if the 2nd record coincides with the part's start and the 4th with its end and the height within tol of the part end height, two records are removed); trailing/leading 'P' triple clean-ups at the part's first / last point. Only partially transcribed; exact conditions in 0x180200420 (NOT fully transcribed).
### 8.2 find_ctour_hline_inters 0x1801ff410(ctour, n, h, type, list, &count)
- base = count. If n == 2 and rec 2 is a horizontal 'L' (|dy| < tol) and |rec 1.y - h| < tol: add rec 1 and rec 2 points (record 2) and return.
- hline = from (-10000, h) to (10000, h) when ctour rec n.x <= rec 1.x else reversed; dprev = dlast = 0.
- for i = 2..n (S = end of rec i-1, E = end of rec i, dy = E.y - S.y): if |dprev| >= 1e-12: dlast = dprev.
  - 'L', not horizontal (|dy| >= tol): P = S if |h - S.y| < tol; else E if |h - E.y| < tol; else `l_ints(hline, segment)` (no hit: skip); keep only if `pt_on_line2(P, segment)`; then `test_intersection`.
  - 'L', horizontal: dy := 0. i == 2 and |h - rec1.y| < tol: add rec 1 point (record 2). i == n and |h - E.y| < tol: if dlast > 1e-12 and a point was added by this call, drop the last added one; add E (record n).
  - 'A': arc from (S, E, centre, CW) (`constr_arc_new`); only when arc length radius * sweep >= tol: P = S if |h - S.y| < tol; else E if |h - E.y| < tol; else `la_ints` (two candidates, the one `pt_on_arc(1e-6)` is used, else skip); `test_intersection`.
  - dprev := dy at the end of each iteration (0 for a horizontal 'L').
### 8.3 test_intersection 0x180201170(P, c = dy of this record, p = dy of the previous record, l = dy of the last record with |dy| >= 1e-12 before, S = start point of this record, i, type)
E = 1e-12, d = |S - P|, "base" = the count at the start of the call:
1. i == 2: add; stop.
2. d < tol and c < 0 and |l| <= E: stop (nothing). d < tol and c > 0 and |l| <= E: add; stop.
3. d < tol and c*p < -E (direction reverses at this vertex) and count > base: count -= 1 (the previous hit cancels); stop.
4. d < tol and c*p > E: stop (already counted at the previous record).
5. d < tol and |p| <= E and c > E and l > E: (if count > base: count -= 1); add; stop.
6. d < tol and |p| <= E and c < -E and l < -E: stop.
7. d < tol and |p| < E (strict) and c < -E and l > E and type == 'P': (count > base: count -= 1); stop (no add).
8. otherwise add.
(add = `add_inters(P, record i, type)`.)
### 8.4 filters
- `filter_by_section_cut 0x1801fefa0(list, count, s, &start, &end, &valid)`: scans i = 1 .. count-1 for the first record whose section number == s; start = it, end = record i+1; none -> invalid. Then: invalid if (start is 'P' and section[start.section] is rising) or (end is 'P' and section[end.section] is NOT rising); else valid.
- `filter_by_section_entr 0x1801ff110(list, count, s, last, ctour, n, &rec, &found)`: first record with section == s; found; if it is 'P' on a rising section: found = (s == 1 && last) ? (|P rec 1 - rec| < tol) : false.
- `filter_by_section_retr 0x1801ff260(list, count, s, &rec, &found)`: scanning i = 1..count: a record with section number > s on a rising section is taken at once; otherwise the LAST record (i == count) is taken if it is not 'P'; first taken wins. Then found = false when the taken record is 'P' on a non-rising section.

## 9. FindCutPoints 0x1801f2a90 (one way, no tilt; list at height h; s = section; returns start C0, end C1, found)
nP / nC = counts of 'P' / 'C' records in the list; list count cnt.
- s == 1: cnt < 2 -> `filter_by_section_cut`. Else if nP != 0 or nC != 2: if rec 1 is 'P' -> general path (below); else C0 = rec 1, C1 = rec 2, found. Else (nP == 0 and nC == 2): C0 = the first 'C', C1 = the last 'C', found.
- s > 1 (and the s == 1 general path): cnt < 2, or rec cnt is 'P': `filter_by_section_cut`. Otherwise (rec cnt not 'P'): if the last section (index nsec) is rising and s == nsec - 1, or the last section is not rising and s == nsec: C0 = rec cnt - 1, C1 = rec cnt, found; else `filter_by_section_cut`.
- found and |C1 - C0| < tol: found = 0. If C1 is 'C' and cc is in computer (and one way): the stock translated by r (S) is intersected with the same height (`find_ctour_hline_inters(S, h, 'S')`) and C1 := the last 'S' hit when that hit lies on the same side of C0 as C1 (x compare); final |C1 - C0| < tol -> found = 0. (zigzag start-side twin: not target.)
  Ported 2026-12-17 (lathe_rough.c find_cut_points). In RoughOnePass `cutFound = 1` without FindCutPoints is for k == N only; until then the port set it for
  every pass, also where FindCutPoints finds no cut.

## 10. RoughOnePass 0x1801f4720 (one way, no tilt; pass k of N; entry height e, cut height c, exit height x; section s)
1. **Entry record E**: `find_inters_4_boundary(e)`. If s == 1 and cnt > 1 and rec 1 is not 'P': E = rec 1 (found). Else `filter_by_section_entr(s, k == N)`; if not found: if section.max - tol < e and section.max - tol < start-record.y (this+0x230): E = the section start record (found).
2. **Cut C0, C1** when k != N: `find_inters_4_boundary(c)` + `FindCutPoints`. (the cut height param 6 = 1e38 means no second cut height; tilt branch skipped). When k == N (the last pass of the section) no cut points are computed and the pass is entry + retract only.
3. **Retract record R** when |x - c| >= 1e-12 or k == N: `find_inters_4_boundary(x)`; then
   - s == 1: cnt < 2 -> `filter_by_section_retr`. rec 1 'P' on a non-rising section 1 -> the general path below. rec 1 'P' with section 1 rising, or rec 1 not 'P': R = (cnt >= 3 and |rec 2 - rec 1| < tol) ? rec 3 : rec 2 (cnt == 2: rec 2); found.
   - general path: cnt > 1 and rec cnt not 'P' and (the last section is rising and s == nsec - 1, or not rising and s == nsec): R = rec cnt, found. Else `filter_by_section_retr`.
   - k == N only: if |x - c| < tol and (s != nsec or no R or R is 'P'): R := the end record of section s (section not rising) or of section s - 1 (rising; s == 1: P rec 1), found.
   - k == N only: if E and R both found and |R - E| < 1e-12: both dropped. One way: if E not found, R found and R is 'P': E := the end record of section s - 1 (s == 1: section 1's end record, only if section 1 is not rising), found. If R not found and E found and E is 'P': R := (s == nsec ? section s end record : section s+1 end record), found. After this E and R must both be found, else both cleared.
   When |x - c| < 1e-12 and k != N: R not computed (found = 0).
4. **Moves into the pass buffer** (this+0x198; count reset to 0 per pass): `make_entry_moves 0x1801f8990` (one way): E is replaced by the section start record when E is not 'P' and (C0 is 'P' or k == N) (s == 1: if the stock hit at the start record's height is not 'P', farther than tol, and the start height differs from top by > tol, that stock point is added first); then **E is added to the buffer only when it is a 'P' (part) record**. `make_cut_moves`: adds C0 (along flag set when its record index > 0) and C1 (flag 0) - when k != N. `make_retract_moves 0x1801f8d90` when R found: if k < N and C1 is not 'P': adds R' = (C1.x, C1.y) (the cut simply ends); otherwise (cut ends on the part, or k == N) a loop that follows the part section by section: adds each section's end point with the "along the contour" flag (buffer +0x1c = 1), re-intersecting at the exit height with the stock translated by r (`find_ctour_hline_inters(S, y, 'S')`) while cc is in computer, until it reaches R (added with flag 0); sections whose end lies on the pass are marked done (+0x38) (`RoughOnePass`: any section whose end point's y is within tol of C1.y and whose x lies between C0.x and C1.x). The remaining ~60 lines of the loop (stop conditions after `filter_by_section_retr`) were read only as structure: NOT DECODED in detail.
5. After the moves: duplicate consecutive buffer points (< tol) and collinear triples with equal y (|dy| < tol on all three) are removed; the previous-pass link point (this+0x290) is prepended by `move_lin` when the section started a new area; `WriteCutList` (lathe.md 5.1). One way: this[0x1ea] = 1.
5a. Along-flag moves: `BufferPass 0x1801f1100` turns buffer entries into moves: flag 0 -> `BufferMoveLinear`; flag 1 -> `BufferCutAlongCtour` (follows the part contour between the previous and this point); the last entry in one way uses `find_end_of_along_cut(.., overlap angle this+0x100, prev pt, horizontal list this+0x98)` to find where the climb along the contour stops (this is where overlap is applied). NOT DECODED.
6. **Open item (oracle)**: lathe.md 5.5 says pass 1 of Lathe 1 climbs to the stock top. Read here: pass 1 has e = x = top + overlap (> top + tol), so `find_inters_4_boundary` returns nothing, R is not found, and no contour-following retract is made for pass 1 from this code path. The climb must therefore come from the other branches (E / R fallbacks via the section end records, or `BufferPass` / `find_end_of_along_cut`). NOT RESOLVED. A port must test this against the NCI of Lathe 1 / Lathe 2 before relying on 10.3.

## 11. Contract for the (not yet decoded here) tool compensation engine - what the Rough geometry expects
(`formats/lathe_toolcomp.md` decodes the engine; summary of the call sites in this file)
- `lthcc1(ctour, &n, tool, op+0x568, op+0x56a, 'R', extra)` on the part (extra 0.0, CompPart) and on the stock copy (extra -1.0 for OD / ID, +1.0 for faces): returns at once unless cc is in computer. For cc off / in control: identity.
- `lthcc0(op, 'R', ctour, 1, &n, &arcs, r, stockX, stockZ, side, 0, 1, flag, -a, (0,0), &ok)`: offsets the contour to `side` by |r| + min(stockX, stockZ) (+ a second shift for unequal stocks). Expected outputs: a 1-based ctour in the same frame, count updated, ok = 1; rec 1 must not be an arc (the engine asserts). **For the target: r = 0 (cc off / in control) so the part is offset by the stock-to-leave only** (prm+0x38 / +0x40 as read in 3.2; 0 / 0 in remaining-stock mode). `flag` = (stock count > 0) for the part, 0 for the stock copy.
- `lthcc2_rough(P, &n, op, tool, side char, startPt&, endPt&, firstIsArc, lastIsArc)`: no-op unless cc is in computer; otherwise adjusts the first / last LINE record and updates startPt / endPt (the points that CompBoundaries then uses for the trim heights). Target: identity, startPt / endPt stay the raw part's first / last points.
- `OptimizeCompInControl(ctour, n, op+0x568, side, op+0x4c0)`: only when cc is in control and op+0x56c: NOT DECODED here.
- `apply_maximum_plunge_angle` (not in the lthcc family): see 2.4; its effect is required for parts with undercuts or plunge faces; it is NOT a no-op for the default settings in general but is expected to leave a contour that is already reachable unchanged (by use, NOT verified).

## 12. NOT DECODED / unresolved (checklist for the port)
1. `apply_maximum_plunge_angle` family (RemoveLatheCtourPlunge, Undercut, BackPlungeAngle, FrontPlungeAngle; readers of prm+0x1a0 / 0x1a8 / 0x1a9 / op+0x1480 / op+0x1488).
2. `remove_stock_undercuts`, `_left_to_right`, `_right_to_left`, `find_end_of_undercut_forward`, `RemoveLatheCtourUndercutForward` (stock in CompBoundaries, part remainder in the critical depths). Safe refusal rule for a port (inference, not code): refuse contours in the cut frame whose x reverses against the cut direction while y falls.
3. `OuterBdryCtour` internals: CalcEEAngle, DecodeAngle, InitEETanAngles, AdjustStockBdry, SetLeadInOutLines (the lead-in / out rewrite of the op), the direction test in OpOuterBdryCtour; `build_lctour`'s vtable +0x28 hook, `lchain_to_ctour_array`.
4. `make_retract_moves` loop tail, `find_end_of_along_cut`, `BufferCutAlongCtour`, `BufferCutAlongEnt`, `BufferMoveLinear`, `ShortenBufferedPass*`, `FindEntryDirection`, `FindRetractDirection`, `move_lin`.
5. `remove_extra_inters` / `remove_duplicate_inters` exact conditions (only the shape is recorded); the tail of `sort_inters`.
6. `trim_ctour_start` / `trim_ctour_end` (K clipped to the part's ends), `OptimizeCompInControl`, `HandleImpliedStockBoundaries`.
7. Zigzag (`GetSectionCriticalDepthsZigZag`, cut method 2), tilt, linked pinch turn, remaining-stock areas (`FindOverlapAreas`...), semi finish geometry.
8. Value of `tol_exref` (the system tolerance) and `nc_tol_exref`; this[0x518] / this[0x519] initial values (never written in the rough group); unit of the contour y (radius vs diameter).
9. Oracle check of 10.6 (pass 1 exit).
