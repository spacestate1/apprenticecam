# Lathe plunge / undercut removal, lthcc1 and corner break: decode notes (2026-11-24)

Scope: three groups of mclathe.dll functions shared by Finish / Rough / Groove: (1) `CLToolComp::apply_maximum_plunge_angle` and
the `RemoveLatheCtour*` functions, (2) `CLToolComp::lthcc1` (back-side removal), (3) `CLToolComp::corner_break_ctour` and
`CLChainAndCtour::OptimizeCompInControl`. Source dump `decomp/mclathe_all.c` (local only; no text copied here). Addresses are
mclathe image addresses. Labels: **[D]** read in the dump, **[U]** by use, **[N]** not decoded. Read-only analysis, no code
changed, no oracle on this machine (the sample .mcam files are not mounted).
Companion docs: `formats/lathe_toolcomp.md` (CLToolComp overview, sections 9 / 10 are refined here), `formats/lathe_finish.md`
(5, 10, 11), `formats/lathe_rough_geometry.md` (2.4, 12). Frame everywhere: ctour x = lathe Z, y = lathe X; ctour_rec as in
`lathe_toolcomp.md` 2.1 (rec i at base + i*0x60, rec 1 = start, +0 / +8 end x / y, +0x10 / +0x18 centre, +0x20 CW byte,
+0x21 type 'L' / 'A', +0x28 / +0x30 / +0x38 attributes, +0x4c int marker).

## 0. Summary: when is each function the identity

| function | unchanged (identity) when | notes |
|---|---|---|
| `apply_maximum_plunge_angle` | plunge selection (prm_lathe_plunge +0x10) = 1 **and** (back flag +0x11 != 0 or tool width +0x10 / height +0x18 test fails) **and** front flag != 0 (section 2); or the per-function conditions below | selection 0 never runs Back / Front |
| `RemoveLatheCtourPlunge` | selection in {1, 2}; or cut-frame x range < 1e-12; or the cut-frame profile never descends (section 4.1 predicate P) | changes: flatten to a horizontal line (replaces the whole contour by one line if both end points are at the profile's max y) |
| `RemoveLatheCtourUndercut` | selection in {1, 3}; or cut-frame x range < 1e-12; or the profile, seen in the tilted "undercut frame" of the table 4.2, never descends along the scan path | same edit family, different frame |
| `RemoveLatheCtourBackPlungeAngle` / `...FrontPlungeAngle` | selection 0; (Back: +0x11 != 0; Front: char param != 0); cut-frame x range < 1e-12; tool width (or height) <= 1e-12; or no descent in the angle-tilted frame (4.3) | Front works on the reversed contour |
| `RemoveLatheCtourUndercutAngle` | **no caller found in the dump (dead code)** | decoded for completeness |
| `lthcc1` | `cc_in_computer(op+0x568)` false; or ltool +0x60 == 0; or every segment has front flag = back flag = 0 (then only arcs may be split, geometry identical) | section 5 |
| `corner_break_ctour` | prm +0 == 0; size < tol; n <= 2; no interior vertex in the angle window (chamfer: also not an axis-parallel right angle) | section 6 |
| `OptimizeCompInControl` | `compType != 1` or d < tol; otherwise offset-out-then-back by d (identity on features wider than d) | section 7 |

"Descends" and the tables are defined below. The common edit made by every `RemoveLatheCtour*` is the scan of section 3; if the
scan never finds an undercut candidate whose horizontal ray hits the rest of the profile, the contour is unchanged except for
floating point noise of the two rotations (cos / sin of multiples of pi/2 are not exact) and for the break-at-quadrants /
rejoin round trip of the arcs (**[U]** `rejoin_ctour_arcs` merges the pieces back; read, not simulated).

## 1. Helpers (decoded)

- **find_absolute_angle1(dir)** 0x1800b2db0: dir 2 -> -pi/2, 3 -> +pi/2, 0 -> 0, other (1) -> pi. **find_absolute_angle2(dir)**
  0x1800b2de0: dir 2 -> +pi/2, 3 -> -pi/2, 0 -> 0, other -> pi. [D]
- **is_ctour_negative(c, &n, op_view = op+0x6d0)** 0x180018800 [D]: `find_ctour_range`; `ya = RemoveWCSOriginFromY(ymax)`,
  `yb = RemoveWCSOriginFromY(ymin)`; true if `|ya - yb| < 1e-12 && ya < 0`; else true iff `|ya| < |yb|` (strictly, `|ya| <= |yb|` and
  not equal). When true every RemoveLatheCtour* swaps `dir` 0 <-> 1 (the ID / negative-y contour is handled as the other direction).
- **find_ctour_range(c, n, &xmax, &xmin, &ymax, &ymin)** 0x180017b00 [D]: n < 2 asserts. Starts from rec 1, then every rec 2..n end point; arcs
  (type 'A') are first rebuilt (`constr_arc_new`) and broken at the quadrant points (`break_arc_q`, step pi/2, so the extremes
  of the arc are included). Output order is (xmax, xmin, ymax, ymin).
- **rotate_lctour(c, &n, cos, sin)** 0x1800190f0 [D] with mccore `rotate_pt` (0x1804b4550, [D]): CCW rotation of every end point and arc centre
  about the origin by atan2(sin, cos): `x' = x c - y s`, `y' = y c + x s`. "Rotate by -a" is the call `(cos a, -sin a)`.
- **lreverse_ctour(c, n)** 0x180018a50 [D] (= `reverse_ctour`, `CLChainAndCtour::Reverse`): reverses the record order; each element keeps its
  type and centre, the CW byte of an arc is inverted, rec n gets type 'L' before the swap loop (so rec 1 ends 'L').
- **mirror_ctour(1, c, n)** 0x180018aa0 [D]: x -> -x for every end point and arc centre, arc CW byte inverted (`mirror_ctour(0, ...)` does the same for y).
- **backup_ctour / break_ctour_arcs_q / rejoin_ctour_arcs**: backup = `copy_ctour` into a calloc'd array; break = every arc split at the
  quadrant points of the current frame (records inserted); rejoin deletes the inserted records whose pieces still coincide with a backed-up arc (1e-12). [D structure]
- **get_angle_ctour_move(A, B, flag)** 0x180017e60 [D]: tangent direction in [0, 2pi) of the move A -> B: line = chord direction; arc B (centre B+0x10, CW B+0x20)
  = tangent at B's end (flag 1) or at A's end point = B's start (flag 0), rotated +/-90 degrees by the CW byte; 0 when the vector is shorter than 1e-6.
- **get_angle_between_ctour_moves(A, B, C)** 0x180017d60 [D]: `in = get_angle_ctour_move(A, B, 1)`, `out = get_angle_ctour_move(B, C, 0)`. If both are within 1e-6
  of 0 / 2pi: 0. If `in` is near 0 / 2pi: `out > pi ? out - 2pi : out`. If `out` is near 0 / 2pi: `in > pi ? 2pi - in : -in`. Otherwise the **raw difference
  `out - in`** (not normalised: range (-2pi, 2pi)). Positive = counter-clockwise turn at B in the frame of the call.

## 2. apply_maximum_plunge_angle 0x1800b2be0

```
apply_maximum_plunge_angle(this, op, ltool_rec* tool, prm_lathe_plunge* prm, double frontAngle, char frontOff, short dir, ctour_rec* c, long* n)
```
[D] Dispatch on `s = prm[0x10]` (u8):

| s | calls |
|---|---|
| 1 | nothing in the first block, then the second block |
| 2 | `RemoveLatheCtourUndercut`, then the second block |
| 3 | `RemoveLatheCtourPlunge`, then the second block |
| 0 or >= 4 | `RemoveLatheCtourPlunge`, `RemoveLatheCtourUndercut`, **return** (no Back / Front) |

Second block: `if prm[0x11] == 0: RemoveLatheCtourBackPlungeAngle(...)`; `if frontOff == 0: RemoveLatheCtourFrontPlungeAngle(..., frontAngle, '\0', ...)`.
(The functions repeat the gates: Plunge runs for s not in {1, 2}; Undercut for s not in {1, 3}; Back needs s != 0 and prm[0x11] == 0; Front needs s != 0 and its char param == 0.)

### 2.1 prm_lathe_plunge layout and meaning
| off | type | meaning | evidence |
|---|---|---|---|
| +0x00 | u8 | "start of cut compensated for tool width" (NCI 10122 / Rough 10222 (was) / 10522) | [U] reader not seen in these functions |
| +0x08 | f64 | **back plunge angle** (rad; NCI 10123 "max incremental plunge angle", Rough 10523): `e` in 4.3 | [D] read by Back only |
| +0x10 | u8 | **plunge selection** 0..3. Dialog `CLPlungeParamsDlg` radio: None = 0, All = 1, OD = 2, Face = 3 | [D] dialog OnPlunge*Rb sets 0 / 1 / 2 / 3 |
| +0x11 | u8 | "back angle off": 1 = checkbox unchecked (dialog stores `BM_GETCHECK == 0`), so **0 = Back runs** | [D] OnOK |

Meaning of the selection (dialog names + the code): the dialog lists the plunge cuts that are *allowed*; the code removes what is not allowed:
0 "None" allowed -> remove plunges and undercuts; 1 "All" -> remove neither (the angle limits only); 2 "OD" -> remove undercuts only;
3 "Face" -> remove plunges only. [U for the naming, D for the code].
Where the struct lives: Finish `prm+0x168` (= op+0x1328; +0x170 angle, +0x178 selection, +0x179 flag); the front angle is `prm+0x200` (op+0x13c0, f64) with its off flag
`prm+0x208` (op+0x13c8 = 1 when the dialog "front angle" checkbox is unchecked). Rough `prm+0x198` (= op+0x1358; NCI ids 0xde..0xe1 = 10222..10225 written to
op+0x1358 / 0x1360 / 0x1368 / 0x1369 [D]); front angle op+0x1480, off flag op+0x1488 (**the writer / dialog of these two Rough fields was not found; values NOT KNOWN**).
Finish dialog mapping `CLFinishProp::MapToOp 0x18004dda0` [D]: 0x1338 <- selection, 0x1330 <- back angle edit, 0x13c0 <- front angle edit, 0x1328 <- start flag,
0x1339 <- back-off flag, 0x13c8 <- front-off flag.

### 2.2 Callers (decoded argument patterns)
| caller | prm struct | frontAngle / frontOff | dir |
|---|---|---|---|
| `CRoughTpGeometry::CompPart` 0x1801ebd30 | prm_lrough+0x198 | op+0x1480 / op+0x1488 | prm+0 |
| `ContourRoughGeometry::CompPart` 0x18027fa30 | prm+0x1c8 | op+0x13a0 / op+0x13a8 | prm+0 |
| `FUN_180277f20` (another Rough-family CompPart, ~l.450251) | param_3+0xc4 | param_3+0x134 / param_3[0x138] | *param_3 |
| `CLFinishTp::bnci_lfinish` 0x18005b3e0 (per chain, ~l.64907, before `lthcc1(..., 'F', 0.0)`) | locals filled by InitVariables from prm+0x168 | prm+0x200 / prm+0x208 | prm+0x188 |
| `CLatheToolpath::find_canned_profile` 0x1801ceb80 (~l.327808) | op type 0xca: op+0x13a0, op+0x13c0 / op+0x13c8, dir op+0x122a. **Any other op: a local struct {+0 = 0, +8 = 0.0, +0x10 = 1, +0x11 = 1} and frontOff = 1 -> the call is a no-op** | | |
Groove does **not** call apply_maximum_plunge_angle (only `lthcc1` with modes 'G' / 'R' / 'F', and `remove_stock_undercuts` / `TrimCtourEndToHLine` in the canned cut-off code).
All direction values passed are the toolpath direction 0 OD / 1 ID / 2 face / 3 back face (Rough prm+0, Finish prm+0x188).

### 2.3 Default values that make them run (from `formats/lathe.md` 5.2 table; sample files not available here)
- Rough, defaults file and the samples Lathe 1 / Lathe 2 / millturn op 2: selection (+0x1a8) = 0, flag (+0x1a9) = 0, start (+0x198) = 0 / 1 / 1 / 1, angle (+0x1a0) = 0.05236 rad (3 degrees):
  **only `RemoveLatheCtourPlunge` and `RemoveLatheCtourUndercut` run** (dir 0 for the OD ops). millturn op 7 (bore, dir 1): selection 1, flag 0: Plunge / Undercut are skipped, **Back runs with
  e = 0.05236 rad**, Front runs iff op+0x1488 == 0 (value unknown).
- Finish: no sample; the dialog defaults are not decoded ([N]). The same code path applies.

## 3. The scan engine (shared by all RemoveLatheCtour*): `remove_stock_undercuts_right_to_left` / `_left_to_right`

Callers always use the 5-argument form `r2l(char sentinel, c, &n, char f)` 0x1800b3ac0 -> 0x1800b3b80 and `l2r(sentinel, c, &n, f)` 0x1800b3660
(the 5-arg `l2r` [D] = `mirror_ctour(1)`; `r2l(sentinel, c, n, f == 0)`; `mirror_ctour(1)`). The generic `remove_stock_undercuts` 0x1800b3570 (no sentinel, called by CompRough
on the stock contour: `r2l(0, ..., b)` then `l2r(0, ..., b)` with b = x_n < x_1, only if |x_1 - x_n| >= tol) uses the same engine. The six-argument `l2r` 0x1800b3750 is a hand-mirrored copy that is not called by the decoded users.

**r2l(sentinel, c, &n, f)** [D]:
1. `backup_ctour`; `break_ctour_arcs_q` (arcs split at the quadrant points of the current frame).
2. `if f == 0: lreverse_ctour` (so the scan path is start -> end when f != 0, end -> start otherwise).
3. `if sentinel: n += 1; rec n = (x of rec n-1, 1000.0), type 'L'` (a vertical segment rising to y = 1000: "open above").
4. State `canStart = true`, `prevLeft = true`. For j = 2 .. n (n is re-read; the loop index is not advanced by an edit beyond the normal `j+1`), segment j = rec j-1 -> rec j:
   - `nonDesc = (y[j-1] - tol <= y[j])`; `dx = x[j] - x[j-1]`.
   - if `|dx| >= tol`: `left = (x[j] < x[j-1])`; else (vertical): if `nonDesc`: `left = true` else `left` is undefined and the segment goes to the "descending, not left" rule.
   - `nonDesc`: `canStart = true` (nothing else). `prevLeft = left`.
   - descending and `left`: candidate if `j == 2`, or (`canStart` and (`prevLeft` or `turn(rec j-2, rec j-1, rec j) >= 0`)) with `turn = get_angle_between_ctour_moves`; if `canStart` and neither holds: `canStart = false`; if `!canStart`: not a candidate.
   - descending and not left (or vertical descending): candidate if `j == 2` or (`canStart` and `prevLeft` and `turn >= 0`); otherwise `canStart = false`, `left = false`.
   - after a candidate (edit or not): `left = prevLeft` (state unchanged); `prevLeft = left`.
   - **candidate action** `find_end_of_undercut_forward(c, n, j, &P, &end, 1, &found)` 0x1800b3080: the ray `R = (x[j-1], y[j-1]) -> (-10000.0, y[j-1])` (absolute x = -10000, i.e. towards -x; flag 0 would be +10000); for k = j+1 .. n the first segment k (rec k-1 -> rec k, line or arc rebuilt with `constr_ns_arc`)
     that meets R at a point lying on both (`l_ints` + `pt_on_line` x2 for a line; `la_ints` + `pt_on_arc(tol)` + `pt_on_line` for an arc; for an arc with two hits the **second** hit wins if it is on both, else the first) gives `P` and `end = k`. A horizontal segment collinear / parallel to R gives no hit **[U]**.
     If found: `RemoveLatheCtourUndercutForward(c, &n, &j, P, end)` 0x1800b2a30: `shift = end - j`, minus 1 unless `|P - rec[end]| < tol`; records j+1.. are overwritten by records `+shift` (all 12 qwords copied, so arcs keep centre / CW / attributes);
     **rec j becomes type 'L' with end point P and its int at +0x4c cleared**; `n -= shift`. Net: the segment j and everything up to the crossing point P are replaced by the horizontal line (x[j-1], y[j-1]) -> P at level y[j-1]; the rest of segment `end` (P -> rec end) stays as rec j+1 (an arc keeps its centre, so its start moves to P).
5. `if sentinel and rec n.y == 1000.0 (exact)`: `n -= 1` (the sentinel is dropped, also when it was cut).
6. `if f == 0: lreverse_ctour`; `rejoin_ctour_arcs`; free the backup.
(`RemoveLatheCtourUndercutBackward` 0x1800b28d0 / `find_end_of_undercut_backward` 0x1800b2e10 are the mirror pair used only by `remove_ctour_undercuts` 0x1800b3320 / 0x1800b33c0, which has no caller in the decoded Finish / Rough / Groove paths; [D] structure only.)

**Effect in words**: scanning from the chosen end, every maximal downward step (y falling along the scan) whose start level y0 is met again later by the profile to the left (or by the sentinel wall at the far end when the end y is below y0) is cut out and replaced by the flat line at y0.

**l2r(sentinel, c, &n, f)** is the same in the x-mirrored frame: scan path start -> end iff **f == 0** (end -> start iff f != 0), candidates are segments descending (y falling) while x **increases** along the scan, rays go to +x.

**Sufficient "unchanged" predicate for the scan (testable)**: in the frame of the call, with the arcs broken at the quadrant points of that frame, walk the scan path (r2l: start -> end iff f, l2r: start -> end iff !f): if for every consecutive pair of points `y[j] >= y[j-1] - tol` (the profile never descends along the scan path) no candidate exists and the contour is unchanged. A port that implements the state machine above does not need this shortcut. (The necessary-and-sufficient condition is "no candidate has a hit": e.g. a descending segment whose level y0 is never crossed to its left and whose far end is above y0 also leaves the contour unchanged.)

## 4. The RemoveLatheCtour* functions

Common prologue [D] (Plunge, Undercut, UndercutAngle, Back, Front): null op / tool / prm -> MCAssert (LatheCC2.cpp) and return.
`neg = is_ctour_negative(c, n, op+0x6d0)`; if neg: dir 0 <-> 1. `a1 = find_absolute_angle1(dir)`; `rotate_lctour(-a1)` (the **cut frame F0**); `find_ctour_range` -> (xmax, xmin, ymax, ymin).
`if xmax - xmin < 1e-12`: rotate back and **return (unchanged)** (all points on one vertical line of F0).
Then (everything except Plunge) `goesLeft = (x_n < x_1)` in F0 (strict, `x_n <= x_1 && x_1 != x_n`), measured before the next rotation; rotate back to the original frame.

### 4.1 RemoveLatheCtourPlunge 0x1800b1d90 (selection not in {1, 2}) [D]
After the range test: `x1 = rec 1.x`, `xn = rec n.x` in F0.
- If **both** end points are within tol of ymax (`|y_1 - ymax| < tol && |y_n - ymax| < tol`): replace the contour by the single line rec 2 = (x_n, y_1), type 'L', `n = 2` (arcs and middle points are lost; rec 2's other fields keep their old values).
- Else: `xn < x1 ? r2l(1, c, n, true) : l2r(1, c, n, false)` in F0 (both mean: scan path start -> end).
- rotate back by +a1 (`cos(2pi - a1), -sin(2pi - a1)`).
**Predicate P (unchanged)**: selection in {1, 2}, or (F0 x-range < 1e-12), or the F0 profile has y non-decreasing along the contour from rec 1 to rec n (within tol), or the scan finds no hit (section 3). Note the end-point-at-ymax case **changes** any contour with n > 2 or an arc (it flattens every groove / plunge between two walls of equal top height into the straight line between the end points).
F0 for the common directions: dir 0 (after the negative swap) = the original frame, y = ctour y (lathe X); dir 2 / 3: rotated by -(-pi/2) / -(pi/2), so y_F0 = -x (dir 2)... computed by the code, not tabulated here: use `rotate(-a1)`.

### 4.2 RemoveLatheCtourUndercut 0x1800b2000 (selection not in {1, 3}) [D]
After the range test: `goesLeft` (F0), rotate back, `a2 = find_absolute_angle2(dir)`, then **frame angle phi = a2 +/- pi/2** by orientation `o = tool+0` (u16) and dir:
`t = o - 4` (dir 1), `o - 2` (dir 3), `o - 1` (dir 0, 2); `z = ((t & 0xfffb) == 0)` (true for t in {0, 4}); dir 1, 2: `phi = a2 - pi/2` if z else `a2 + pi/2`; dir 0, 3: `phi = a2 + pi/2` if z else `a2 - pi/2`.
`rotate_lctour(+phi)`, `find_ctour_range`; if **both** end points are within tol of ymax: replace by the line rec 2 = (x_n, y_1), n = 2 (as 4.1). Else call `r2l(1, c, n, goesLeft)` if (dir 1, 2: z; dir 0, 3: !z) else `l2r(1, c, n, goesLeft)`; rotate back by -phi.
Table (phi in units of pi, y' = the frame's y after `rotate(+phi)`: y' = x sin phi + y cos phi; scan engine) for dir after the negative swap and orientation o = 1..8:

| dir | o=1 | 2 | 3 | 4 | 5 | 6 | 7 | 8 |
|---|---|---|---|---|---|---|---|---|
| 0 | +0.5 y'=x l2r | -0.5 y'=-x r2l | -0.5 -x r2l | -0.5 -x r2l | +0.5 x l2r | -0.5 -x r2l | -0.5 -x r2l | -0.5 -x r2l |
| 1 | 1.5 -x l2r | 1.5 -x l2r | 1.5 -x l2r | 0.5 x r2l | 1.5 -x l2r | 1.5 -x l2r | 1.5 -x l2r | 0.5 x r2l |
| 2 | 0 y r2l | 1 -y l2r | 1 -y l2r | 1 -y l2r | 0 y r2l | 1 -y l2r | 1 -y l2r | 1 -y l2r |
| 3 | -1 -y r2l | 0 y l2r | -1 -y r2l | -1 -y r2l | -1 -y r2l | 0 y l2r | -1 -y r2l | -1 -y r2l |

(o outside 1..8 behaves as "not z" in every dir.) The reversal flag of the engine is `goesLeft` of F0 (path start -> end iff goesLeft for r2l, iff !goesLeft for l2r).
**Predicate U (unchanged)**: selection in {1, 3}; or F0 x-range < 1e-12; or the profile has y' non-decreasing along the scan path chosen by the table (within tol); or no hit. So a contour whose **axial coordinate is monotone** in the direction given by the table (dir 0 OD, o = 2..4 / 6..8: x non-increasing along the contour for r2l with goesLeft... see the sufficient predicate of section 3) is not edited. The edit is an overhang (undercut) removal: the part of the profile folded back under a horizontal-in-that-frame ray is replaced by the ray.

### 4.3 RemoveLatheCtourBackPlungeAngle 0x1800b13d0 and RemoveLatheCtourFrontPlungeAngle 0x1800b1880 [D]
Gates: Back: `prm[0x10] == 0` or `prm[0x11] != 0` -> return. Front: `prm[0x10] == 0` or its char param != 0 -> return; then `reverse_ctour` (the whole function works on the **reversed** contour and reverses back at every exit).
After the prologue (dir swap, F0, range test, `goesLeft`, rotate back, `a2 = find_absolute_angle2(dir)`), with `o = tool+0`, `W = tool+0x10` (width), `H = tool+0x18` (height), `A20 = tool+0x20`, `A28 = tool+0x28`, `e0 = prm+8` (Back) or the front angle argument (Front), `M = (o in {1,3,6,8})`:
- `side = (dir < 2) ? (o < 5) : (o > 4)`.
- `side`: if `W <= 1e-12` return (unchanged). `A = M ? (goesLeft ? A20 : pi - A28) : (goesLeft ? pi - A28 : A20)`; `e = max(0, A - e0)`; `phi = a2 - e`; engine = r2l.
- `!side`: if `H <= 1e-12` return (unchanged).
  - M, goesLeft: `d = max(A20 - e0, -pi/2)`; `phi = a2 - (d + pi/2)`; r2l.
  - M, !goesLeft: `e = max(0, pi/2 - A28 - e0)`; `phi = a2 + e`; l2r.
  - not M, goesLeft: `e = max(0, pi/2 - A28 - e0)`; `phi = a2 - e`; r2l.
  - not M, !goesLeft: `d = max(A20 - e0, -pi/2)`; `phi = a2 + d + pi/2`; l2r.
- `rotate_lctour(+phi)`; range; if **not** (both end points within tol of ymax): `r2l(1, c, n, goesLeft)` or `l2r(1, c, n, goesLeft)` as selected; else the 2-record line replacement (rec 2 = (x_n, y_1), n = 2). Rotate back by -phi (Front also reverses back).
Meaning: the same undercut removal as 4.2 but in a frame tilted so that a descent steeper than the tool's relief angle (insert angle A20 / A28 minus the allowed plunge angle e0) counts as an undercut; `e0` = back plunge angle prm+8 (Rough default 3 degrees = 0.05236 rad) / the front angle argument.
Note the ymax test is inverted w.r.t. 4.1 / 4.2 (here: line replacement when **both** end points are within tol of ymax, else scan; the same rule, written as `|y - ymax| >= tol` in the code).
**Predicate for unchanged**: as 4.2 with the tilted frame: gate failures above, or y' (frame `phi`) non-decreasing along the scan path.

### 4.4 RemoveLatheCtourUndercutAngle 0x1800b2400 [D, dead code]
Gate `(prm[0x10] & 0xfd) == 0` (selection 0 or 2... i.e. returns for 0 and 2, runs for 1 and 3); frame `phi = a2 +/- pi/2` as 4.2 then `+/- d` where `d = max(0, pi/2 - A28)` (side true: needs H > 1e-12) or `max(0, A20)` (needs W > 1e-12), sign by orientation mask 0x14a; engine choice as 4.2. **No caller in the dump** (neither direct nor through the family); ignore for ports.

## 5. lthcc1 0x1800b5480

```
lthcc1(this, ctour_rec* c, long* n, ltool_rec* tool, short compType (op+0x568), u8 side (op+0x56a), char mode, double extra)
```
Call sites (all pass literal modes): 'R' = rough part / stock, 'F' = finish / groove finish, 'G' = groove / cut-off canned; `extra` = 0.0 everywhere except CompRough's stock call (~l.357591): -1.0 for rough dir 0 / 1, +1.0 for dir 2 / 3. Groove / many 'F' calls pass compType = 0 and side 0 (see l.86501, 91168, 91464, 91694). [D]

### 5.1 Gates and prologue [D]
1. **Return at once** unless `cc_in_computer(compType)` ({0, 2, 3}) **and** `tool[0x60] != 0`. `tool[0x60]` (front edge defined) is set when `width - 2*nose_radius > tol` (`viewer/lathe_tool.c edge_a`, FUN_1801c20e0); `tool[0x61]` (back edge defined) when `height != 0 && a2 >= a1 && height - 2 r > tol` (FUN_1801c2290). So a tool whose insert is not wider than its corner radii is never touched; an ordinary insert (width > 2 r) activates lthcc1 for cc in computer.
2. `break_arcs_tool_a(c, n, theta)` with `theta` = direction of `(tool+0x40, tool+0x48)` (FUN_180015a70) and, if `tool[0x61]`, again with the back vector `(tool+0x50, tool+0x58)`. **break_arcs_tool_a 0x1800b4750** [D]: every arc is rebuilt (`reconstruct`) and split at the arc angle `theta - pi/2` if that angle lies strictly inside the arc (margin: `radius * angular distance > tol`, `CheckAngleBetweenAngles`), else at `theta + pi/2` if inside, else not split (**at most one split point per arc per call**, i.e. the points where the arc tangent is parallel to the tool edge, on one side). The geometry is unchanged, the record count grows; the pieces are NOT rejoined afterwards.
3. `d = rec n end - rec 1`; `proj = (o < 5) ? d.x * tool[0x40] : d.y * tool[0x48]` (o = tool+0). If `|proj| >= tol^2`: `reverse = (proj < 0)`; else `reverse = (side != 1)`, inverted when o in {2, 4, 5, 7} (mask 0xb4, o < 8). If `reverse`: `lreverse_ctour`.
4. `dirFlag` (u8): for o in {1, 3, 6, 8} (mask 0x14a): side 1 -> `reverse`; side 0 -> `!reverse`; other side -> 1. For all other o: side 1 -> `!reverse`; side 0 -> `reverse`; other -> 1.
5. Per segment j = 2..n: `test_if_backside(tool, rec j, rec j-1, dirFlag, &front_j, &back_j)`; table[j] = (back_j, front_j) (2 bytes each, table[0..1] unused).
6. If `n == 2` and both flags of segment 2 are 0: only re-reverse (if reversed), free, return (**identity**). Else `make_subloops`, `find_inters_subloops`, then: if `flagA` the first record is dropped (records shift down, n -= 1); if `flagB` (`reverseTail`) n -= 1; re-reverse if reversed.

### 5.2 test_if_backside 0x1800b64c0 [D]
With `P = rec j` (param 2), `Q = rec j-1` (param 3): `dirFlag == 0: v = P - Q`, else `v = Q - P`; components with `|c| < tol` set to 0.
- `cF = v.y * tool[0x40] - v.x * tool[0x48]`; if `|cF| >= 1e-12`: `front = (cF > 1e-12)`, inverted to `(cF <= 1e-12)` for o in {2, 4, 5, 7}; else `front = 0`.
- If `tool[0x61] == 0`: `back = 0`, done. Else the same with `tool[0x50] / tool[0x58]` -> `back`.
- If both set: if `tool+0x28 > pi/2`: `front = 0` (done). Else `ang = atan2(v.y, v.x)` in [0, 2pi) (0 for |v|^2 < 1e-12); with `a = tool+0x20`, tol = model tolerance: clear **back** or **front** by orientation window:
  - o = 2: `ang <= pi - a - tol` -> clear back; `ang >= pi + tol` -> clear back; between -> clear front.
  - o = 3: `ang <= pi - tol` -> clear back; `ang >= a + pi + tol` -> clear back; between -> clear front.
  - o = 4: (`ang < tol` -> ang = 2pi) `ang <= 2pi - a - tol` -> clear back; `ang >= 2pi + tol` -> clear back; between -> clear front.
  - o = 5: `ang <= pi/2 - a - tol` -> clear back; `ang >= pi/2 + tol` -> clear back; between -> clear front.
  - o = 6: `ang <= pi/2 - tol` -> clear back; `ang >= a + pi/2 + tol` -> clear back; between -> clear front.
  - o = 7: `ang <= 3pi/2 - a - tol` -> clear back; `ang >= 3pi/2 + tol` -> clear back; between -> clear front.
  - o = 8: `ang <= 3pi/2 - tol` -> clear back; `ang >= a + 3pi/2 + tol` -> clear back; between -> clear front.
  - other (1): (`ang > 2pi - tol` -> ang = 0) `ang < a` -> clear front, else clear back.

### 5.3 make_subloops 0x1800b5890 / find_inters_subloops 0x1800b4960 / insert_line / intersect_sub_loop
- **With every flag 0 these do nothing** [D, traced]: `make_subloops` copies nothing, sets its two out flags to 0 (the 'F' / 'G' initial first-record flag is only set from a flagged segment 2; the trailing blocks need a flagged last / first segment); `find_inters_subloops` stays in its idle state 0xd and never calls `intersect_sub_loop`.
- (2026-11-28: decoded in full and ported - formats/lathe_toolcomp.md 17; the table is back = [2 j], front = [2 j + 1].) Otherwise (outline): `make_subloops` walks the segments; a run of flagged segments (front flag -> front vector `tool+0x40 / +0x48`, back flag -> back vector `tool+0x50 / +0x58`) is bracketed by `insert_line` (a new 'L' record at the boundary, copying the attributes +0x28..+0x38 or `abs(1 - rec+0x30)`) and `move_ctour_pt` (the boundary record is moved by the edge vector; an arc keeps its centre moved with it); the first segment in mode 'F' / 'G' (flagA) and the last one are handled specially (flagged first segment: the first record is replaced; mode 'R' + first segment: tests `tool+0x28 ~ pi/2` and an extra ltool double at **+0x68 ~ pi/2 (1e-6)**; `extra == +-1.0` or `tool[0] > 4` chooses which coordinate of rec 1 is moved by `tool+0x58 / +0x50`; the tail adds a last record when `0 <= tool+0x20 < pi/2` and the last segment is front flagged, or for mode 'G' when the last flagged segment is not the final one). `find_inters_subloops` is a state machine (0xb front-flagged first, 0xc back-only, 0xd none; 0x15..0x17 pending; 0x1f..0x21 resolve) that calls `intersect_sub_loop(c, 2, i, j, k, &P, &a, &b, &found)` (O(n^2) search with `ints_on_gt2`, tolerance nc_tol) and, when found, replaces rec a by P and deletes the records between (the self-loop created by the shifted edges).
- `ltool_rec +0x68` is therefore a double used as an angle (probably a second back-edge angle): **NOT in `lathe_toolcomp.md` 2.4 and not produced by `viewer/lathe_tool.c`** (open item).

### 5.4 Identity predicate for lthcc1
`lthcc1` leaves the contour geometrically unchanged iff `!cc_in_computer(compType)` or `tool[0x60] == 0`, or for **all** j = 2..n (after the arcs are broken at the two tangent-to-edge points) `front_j == 0 && back_j == 0` with the formulas of 5.2 and the `dirFlag` of 5.1. With a non-zero front edge vector this means: every segment direction `v` (chord of each piece, sign by dirFlag) satisfies `cross(v, F) <= 1e-12` for o not in {2,4,5,7} (or `> -1e-12`... exactly: flagged iff `cross > 1e-12`, inverted for the 0xb4 orientations), where `F = (tool+0x40, tool+0x48)`; segments parallel to F (|cross| < 1e-12, e.g. a wall along the front edge direction) are never flagged. A port that cannot evaluate `make_subloops` must **refuse** any contour with at least one flagged segment; if no segment is flagged, `lthcc1` is a no-op up to the arc splitting (the splitting does not change the geometry and the later offset treats the pieces as the same arc; if the port keeps arcs whole it is equivalent except for `ctour` record counts).
For typical tools the front edge exists (tool[0x60] = 1 as soon as width > 2 r), so the flags **must** be evaluated: do not assume lthcc1 is a no-op for a finish with cc in computer.

## 6. corner_break_ctour 0x1800af640 (prm_lathe_corner_break = op+0x1350, 'Break the corners' of Finish)

Only caller: `FUN_1801ee540` (= CFinishTpGeometry::GetAllGeometry), after `lchain_to_ctour_array` + the vtable hook, on each chain ctour, **before** any pass / cc: `corner_break_ctour(geom, c, &n, op+0x1350 [= ent+0x13b8], side)` with `side = op+0x56a` (when it is 2, `TOOLPATHOPCLASS::ToolComp(chain, n+1)` decides 0 / 1 first). [D]

### 6.1 prm_lathe_corner_break
| off | type | NCI id | meaning |
|---|---|---|---|
| +0x00 | u8 | 13176 | enable |
| +0x01 | u8 | 13177 | type: 1 = radius corners, 0 = chamfer |
| +0x08 | f64 | 13178 | radius size (type 1) |
| +0x10 | f64 deg | 13179 | maximum angle to put a radius on (type 1) |
| +0x18 | f64 deg | 13180 | minimum angle to put a radius on (type 1) |
| +0x20 | f64 | 13181 | chamfer height (distance on both legs) (type 0) |
| +0x28 | f64 | 13182 | radius on the chamfer (type 0; < tol = none) |
| +0x30 | f64 deg | 13183 | chamfer angle tolerance (type 0) |
| +0x38 / +0x40 / +0x48 | | 13184..13186 | feed mode / feed / feed type for the break (read by the NCI writer, `lathe_finish.md` line 120) |

### 6.2 Algorithm [D]
1. Return (unchanged) if `prm[0] == 0`; if type != 0 and `radius(+8) < tol`; if type == 0 and `chamfer(+0x20) < tol`; or if `n <= 2`.
2. Turn window (radians, then `if side == 0` both bounds negated, then sorted to `lo <= hi`): type 1: `{pi - prm+0x10 * pi/180, pi - prm+0x18 * pi/180}`; type 0: `{pi/2 - prm+0x30 * 0.034906585, pi/2 + prm+0x30 * 0.034906585}` (note the factor 2 * pi/180).
3. Output array `out` (size 100 or 2n): `out[1] = c[1]`; `prev = c[1]`, `cur = c[2]`. For i = 3 .. n (`next = c[i]`): `turn = get_angle_between_ctour_moves(prev, cur, next)` (section 1; raw difference, CCW +).
   - `turn <= lo - 1e-6` or `turn >= hi + 1e-6`: append `cur` unchanged.
   - else **type 1 (radius)**: A = prev -> cur (line, or `constr_ns_arc` with cur's centre / CW; failure -> append cur unchanged), B = cur -> next likewise from next's record. Fillet of radius `prm+8` by element types: line-line `fillet_line_line_2d(A, B, &arc, r, 0, 1, &ok)`, line-arc `fillet_line_arc_2d(A, B, &arc, side, r, &ok)`, arc-line `fillet_arc_line_2d(...)`, arc-arc `fillet_arc_arc_2d(...)` (`side` = the uchar param). If `!ok` append cur unchanged. Else `(p0, p1) = arc_endpoints(arc)`: append **two** records: (1) a copy of `cur` with its end point replaced by `p0` (type / centre / CW of cur kept, so an arc is shortened), (2) a copy of `cur` with type 'A', end point `p1`, centre = the fillet centre, CW byte = `(side != 1)`, and the int at +0x4c set to 1 (marker used by the corner-break feed, `lathe_finish.md` 120).
   - **type 0 (chamfer)**: both cur and next must be lines ('L'), else append cur unchanged. `tola = prm+0x30 * pi/180 + 1e-6`; `in = get_angle_ctour_move(prev, cur, 1)`, `out = get_angle_ctour_move(cur, next, 0)`. Right-angle test: if `|pi/2 - in| < tola` or `|3pi/2 - in| < tola` (incoming vertical): if `out` is not within tola of 0 / 2pi then `|pi - out| >= tola` -> unchanged (outgoing must be horizontal: near 0, 2pi or pi). Else (incoming not vertical): incoming must be near 0 / pi / 2pi (else unchanged) and outgoing near pi/2 or 3pi/2 (`|pi/2 - out| >= tola` then `|3pi/2 - out| >= tola` -> unchanged). I.e. only **axis-parallel right-angle corners** (one leg along Z, one along X) get a chamfer.
     - `prm+0x28 < tol` (pure chamfer): `chamfer_ln_2d(A, B, &L, d, d, 0, 1, &ok)` with `d = prm+0x20`; if ok append `cur` with end -> L.p0 and a second copy of cur with end -> L.p1 and +0x4c = 1 (a line); if not ok append cur unchanged.
     - else (chamfer + radius): `chamfer_ln_2d(A, B, &L, d, d)`, `fillet_line_line_2d(A, L, &a1, prm+0x28, 0, 1)`, `fillet_line_line_2d(L, B, &a2, prm+0x28, 0, 1)`; any failure -> cur unchanged. Else append four records: line (cur copy, end = a1 start), arc a1 ('A', end = a1 end, centre a1, CW = `side != 1`, +0x4c = 1), line (cur copy, end = a2 start, +0x4c = 1), arc a2 (same rules).
   - `prev = cur; cur = next` (the original next, not the modified one).
4. After the loop append `c[n]` (last record) unchanged, `memcpy` back, `n = count`. Vertices 2..n-1 only; rec 1 and rec n are never broken; a closed chain's seam is not treated.
**Unchanged predicate**: `prm[0] == 0`, size below tol, `n <= 2`, or no interior vertex with `turn` inside the window (type 0: and axis-parallel legs), or a fillet / chamfer that fails (radius too large for the adjacent elements: decided in mccore `fillet_*_2d`, `chamfer_ln_2d`: **NOT DECODED**). Sample ops have op+0x1350 off (`lathe_finish.md` 10), so nothing was verified against an NCI. The window uses the raw angle difference: a turn that wraps (e.g. incoming 10 degrees, outgoing 350 degrees) is evaluated as +340 degrees, not -20 degrees.
Open: the fillet / chamfer primitives (`fillet_line_line_2d`, `fillet_line_arc_2d`, `fillet_arc_line_2d`, `fillet_arc_arc_2d`, `chamfer_ln_2d`, `arc_endpoints`, `constr_ns_arc`): standard 2D geometry, mccore, not read; the meaning of the `side` argument in the arc fillets.

## 7. OptimizeCompInControl 0x180014d60 [D]

```
CLChainAndCtour::OptimizeCompInControl(c, &n, short compType, u8 side, double d)
```
Runs only when `compType == 1` (compensation in control, **exactly 1**) and `d >= tol`. Callers (`CompPart`, finish chains, groove, face) additionally require `cc_in_control(compType)` and op+0x56c (the "optimize" flag) and pass `d = op+0x4c0` (the tool size value).
`(c1, c2) = side == 0 ? ('L', 'R') : ('R', 'L')`. `ccomp_pock_from_ctour(c, 1, &n, d, c1, lookAhead = 1, minFilAngle = pi, &ok)`; **if ok**: `ccomp_pock_from_ctour(c, 1, &n, d, c2, lookAhead = 0, minFilAngle = pi, &ok)`.
So the contour is offset by d to side c1 with mitred corners (min fillet angle pi = "None" corner mode) and offset back by d to the opposite side: a morphological open / close of the contour by d. Identity for contours on which the double offset is exact (straight lines and mitred corners; arcs on the c1 side with radius > d; no feature narrower than about d); features narrower than d collapse; if the first offset fails (`ok == 0`) the contour is left as is (ccomp_pock_from_ctour leaves it intact on failure; see `lathe_toolcomp.md` 3.1). Mccore `ccomp_pock_from_ctour` contract: `lathe_toolcomp.md` 3.1.
For compType 0 (computer) / 4 (off) / 2 / 3 it is never called: **identity**.

## 8. What a port can do now / open items

Port-ready (decoded): `apply_maximum_plunge_angle` dispatch and gates; the scan engine (section 3) and `RemoveLatheCtourPlunge` / `Undercut` / `BackPlungeAngle` / `FrontPlungeAngle` (sections 4.1-4.3) given the mccore primitives `l_ints`, `la_ints`, `pt_on_line`, `pt_on_arc`, `constr_ns_arc`, `get_angle_between_ctour_moves`; `corner_break_ctour` for lines (types 0 and 1, line-line fillets and chamfers) apart from the `fillet_*_2d` / `chamfer_ln_2d` arithmetic; `OptimizeCompInControl` on top of the existing `ccomp_pock_from_ctour` substitute; `test_if_backside` and the lthcc1 prologue.
Refuse (not decoded exactly): `lthcc1` only in make_subloops' record-0 branch (2026-11-28: the rest ported, lathe_toolcomp.md 17); `corner_break_ctour` arcs / fillet failures; Rough defaults for op+0x1480 / 0x1488 (front angle and its off flag); the Finish dialog defaults of prm_lathe_plunge.
Open: (1) `ltool_rec +0x68` (a double read by make_subloops, role as an angle, not produced by `lathe_tool.c`); (2) `rejoin_ctour_arcs` exactness (does a no-edit round trip restore the original record list?); (3) tolerances of `pt_on_line` / `pt_on_arc` / `l_ints` for the hit tests (the ray at y0 meeting a segment end point exactly); (4) whether `RemoveLatheCtourUndercutAngle` and `remove_ctour_undercuts` are reachable through a vtable (no direct caller); (5) the writer of the Rough front-angle fields op+0x1480 / 0x1488 and the Finish defaults; (6) values of `tol_exref`; (7) which tool orientations o = 1..8 mean which hand (the tables above are by code, the physical reading is **[U]**); (8) the semantic reading "plunge = descent along the contour" for the Plunge frame relies on the contour direction chosen by the caller (`OuterBdryCtour` direction test, not decoded).
