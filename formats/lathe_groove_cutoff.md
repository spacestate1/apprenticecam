# Lathe Groove (opcode 62 = 0x3e, chain variant 68 = 0x44) and Lathe Cutoff (67 = 0x43): decode (2026-11-24)

Status: Groove (Chain) 0x44 single chain PORTED 2026-11-28 (section 4: rough + finish, checked against the one stored op with patched bytes);
Groove 0x3e (1 point / 2 points / 3 lines) still DECODE ONLY; Cutoff PORTED 2026-11-28 (section 2.9, formats/lathe.md 15). Sources: `decomp/mclathe_all.c` (functions cited as `Name 0xaddr`;
print with `python3 tools/decomp_fn.py decomp/mclathe_all.c 'REGEX'`), `formats/lathe.md` sections 5 and 6 (style, `ctour_rec`,
`ltool_rec`, `wr_lin_move`), `formats/opparams/param_reference.tsv` (ids; the writer ids below are the MP parameter number,
MP id = 10000 + id for the 3xx / 7xx ids).
Labels: **by use** = inferred from how the code uses the field; **NOT DECODED** = function seen but its rule not read.
(2026-11-24: no oracle data then. 2026-11-28: the stored Groove ops found on this machine - section 4.1.)

Opcode map as read (the opcode -> regen table itself lives in mastercam.dll, not in this dump): `regen_lathe_groove 0x1801a59b0`
-> `CLGrooveTp::bnci_lgroove 0x180079630` (opcode 0x3e; the task statement's 62); `regen_lathe_plunge_rough 0x1801a5da0` ->
`CLGrooveTp::bnci_lplunge_rough 0x180079b60` (the chain variant, 0x44 = 68 by the task statement and by
`GetLatheChainPrompts`, which gives 0x44 / 0xe0 the chain prompts); `regen_lathe_cutoff 0x1801a5440` -> `CLCutoffTp::bnci_lcutoff
0x180020560` (67 by the task statement). 0xd0 / 0xd4 / 0xe0 / 0xe1 are further groove variants (see 2.8), not decoded here.

Coordinates as in lathe.md 5.3: a lathe `ctour_rec` / `p_2d` is **x = Z, y = X** (the part's radius side), the op's view is
op+0x6d0. All angles in these ops are degrees in the op, radians only inside `sin` / `cos` of the code.

## 1 Groove (0x3e): where the code is

### 1.1 Call path (`CLGrooveTp::bnci_lgroove 0x180079630`)
| step | what (as read) |
|---|---|
| load | `DatabaseRetrieve` the op ent into a 0x2938 copy; op = ent+0x68. `FixLatheToolOrigin`, `SetMtHomePos`, machine group, `GetOpLatheMachine`. |
| points | the geometry object `this+0x40e8` (`CGrooveShape`) virtual slot +0x30 (`load_groove_points`-like; not traced) fills the groove point array (`p_3d`, stride 0x18) and its count. |
| direction | `set_post_cut_direction 0x180084a10` writes ent+0x1250 (= op+0x11e8, short) from the groove angle op+0x11f0 (degrees, tol 1e-12): 90: top turret 1 / bottom 0; 270 or -90: top 0 / bottom 1; 0 or 360: 2; 180 or -180: 3; any other: 4 (the writer `bnci_wr_lgroove_prm` id 306 shows a different code from the angle: -90 0, 90 1, 0 2, 180 3, other 4). |
| clearance | if op+0x15b8 is not 1 or 2: op+0x15b0 := op+0xb78 when (op+0xb69 and op+0xb78 > tol) else machine group +0x16a0; op+0x15b8 := 2 (stored back with `UpdateListAndDB`). opcode 0xd4 only: when the op's opcode (ent+0x...) is 0xd4, op+0x1610-area flag set and op+0x15c8 and the tool-inspection mode are 0, a groove-variant default is set (op+0x15b0 := 2, a second value := 0.3333 * a field); variant, NOT DECODED. |
| rough | op+0x1310 (rough on) -> virtual slot +0x40 = `rough_all_grooves 0x180082410` (by use; the slot table is anonymous) with prm_groove_rough = op+0x1310 |
| finish | op+0x1430 (finish on) and (rough off or op+0x1311 == 0 = "finish each groove after roughing" off): op+0x1455 == 0 -> slot +0x50 = `finish_all_grooves 0x18007cdf0`, else slot +0x48 = `finish_each_groove 0x18007cef0` (by use, same pairing as `bnci_plunge_rough_multi`) |
| end | `SendLToolHome`. |

`rough_all_grooves 0x180082410(op, machine, prm_rough, prm_finish, tool, points, count, ok)`: `this+0x228 := prm+0x4a`; for g = 0,
step 1 when op+0x11d8 == 0 else 2, while g <= count: `set_cut_direction(op+0x11d8, prm+2, 0, angle)` (2.3);
`CGrooveShape::make_groove(points, g, op, shape)`; `groove_struct_to_ctour` (CGrooveShape virtual slot +0x28) -> the groove
`ctour` (1.2); `rough_one_groove`; then, if finish on (op+0x1430) and prm+1 (op+0x1311): `finish_one_pass_one_groove` for pass 1 .. op+0x1432.
`finish_all_grooves`: for pass 1..op+0x1432, for every groove (same g stepping): `finish_one_pass_one_groove` (pass-major). `finish_each_groove`:
for every groove, passes 1..op+0x1432 (groove-major). `finish_one_pass_one_groove 0x18007d980`: `make_groove` + `groove_struct_to_ctour`;
op+0x1431 (start on positive side) -> `lreverse_ctour`; virtual slot +0x38 (= `CLFinGrvTp::finish_one_groove 0x180070760`).
`rough_one_groove 0x180083600`: `LATHEPROJECTCLASS::ComponentsDefined` and op+0xb68 (stock) both set -> `rough_one_groove_with_stock 0x180083710`,
else `rough_one_groove_without_stock 0x1800840d0`.

### 1.2 Groove geometry (from 1 point / 2 points): `CGrooveShape`
`make_groove 0x180087d40(points, g, op, shape)`: groove definition type = op+0x11d8 (short; for opcodes 0xe0 / 0xe1 op+0x11c0):
**0 = one point -> `make_one_pt_groove 0x180087e50`; 1 = two points -> inline below; other (3 / 4 = chain, by use of `bnci_lplunge_rough`
and `CLGrooveOpt` radios 1pt / 2pt / 3line / 2bdry / multichain) -> `make_chain_groove 0x180087d30`**.
`lgrv_shape` (0x150 bytes, memset 0): +0 angle (= op+0x11f0), +8 p_2d corner point, +0x18.. a copy of op+0x11d8..+0x290, so
shape+0x18+k = op+0x11d8+k: **+0x38 width W = op+0x11f8 (id 331), +0x40 height (depth) H = op+0x1200 (id 332), +0x48 taper of wall 1 = op+0x1208 (id 333,
degrees), +0x50 taper of wall 2 = op+0x1210 (id 334)**, +0x58 + 0x38 * i (i = 0..3) four `prm_lathe_corner` = op+0x1218 / +0x1250 / +0x1288 /
+0x12c0 (ids 335..339, 340..., 345..., 350...: +2 type 0 square / 1 radius / 2 chamfer / 3 chamfer + radius; +8 corner / top radius;
+0x18 chamfer angle; +0x20 width-or-height flag; +0x28 chamfer width or height; `make_grv_corner 0x180087db0`).
- **1 point** (`make_one_pt_groove`): rotate the picked point P about `this+8` by -angle -> (xp, yp). width W := op+0x11f8, **or**, when op+0x12f8
  ("make groove same width as tool", id 13172) is set: W := tool grooving width (`GrvToolWidth`), if < tol the tool width, if < tol 2 * nose radius;
  when W >= tol: angle 0 or 180 (|angle| tol): W += 2 * (stock X op+0x1328); angle +-90: W += 2 * (stock Z op+0x1330) (written back to op+0x11f8). shape+8 :=
  rotate-back by +angle of **(xp - H, yp + W)**. So in the groove frame the picked point is the outer corner of wall 1 (y low), the groove
  extends W toward +y and H toward -x.
- **2 points** (inline in `make_groove`, also `make_two_pt_groove 0x180088130`): both points rotated by -angle: shape+0x40 = |x2' - x1'| (depth H),
  shape+0x38 = |y2' - y1'| (width W); shape+8 = a rotated-back corner (its value is lost in the decompilation: by use it is the groove-frame
  (x low, y high) corner).
- `groove_struct_to_ctour 0x180086fd0`: groove frame = rotate by -angle. (x1, y1) = rotated shape+8; x_top = x1 + H; y_lo = y1 - W; y_hi = y1.
  Eight line / corner records are built (taper: wall 2 top y = y_hi + tan(taper1) * H + 1e-11, wall 1 top y = y_lo - tan(taper2) * H - 1e-11; corners via
  `chamfer_ln_2d` / `fillet_line_line_2d`; top ends are extended by the corner sums), duplicate points removed, the result rotated by +angle, then
  `trim_grv_bottom` (NOT DECODED), and the flag fields +0x28..+0x48 of every record cleared.
  **Square groove, no taper, no corners (by use of the code above): 4 records in the groove frame: rec 1 = (x_top, y_hi + 1e-11) (start), L to (x_floor, y_hi),
  L to (x_floor, y_lo), L to (x_top, y_lo - 1e-11) (end), x_floor = x_top - H**. Start = the high-y wall.

### 1.3 Frame of the roughing code (x = plunge axis, y = across the groove)
All of `groove_nc` / `make_cuts_to_depth` work in the frame rotated by -angle (op+0x11f0) (`rotate_lctour(cos(-a), sin(-a))`): **x is the depth axis (larger x =
outside / the stock top, the tool plunges toward smaller x), y runs across the groove width**. The groove `ctour` (ctour 1) starts at the high-y wall
(`set_groove_ctour_dir 0x180084920`: rotated by -a, if end.y > start.y the ctour is reversed with `lreverse_ctour`, flag char set; then rotated back).
ctour 2 = the outer boundary (the stock top line).
- **Without stock** (`rough_one_groove_without_stock 0x1800840d0`): first `ModifyLToolRecForRoughing 0x180078060`: nose radius <= tol -> a copy of the tool record with
  radius 1e-6 / width -2e-6 and the reference point recomputed; a tool whose second angle (+0x28) is not >= pi/2 is treated as square (+0x28 = pi/2, back edge cleared).
  Then ctour 1 is rotated by -a, its range taken, `lthcc1(..'G')`, `lthcc0(op, 'G', ctour1, stock X = prm+0x18, stock Z = prm+0x20, ..., tool nose radius = ltool+8)`,
  `lthcc2_groove_rough 0x1800b0e80` (only cc in computer: every record moved by -(ltool+0x30, ltool+0x38), the tool reference point; `special_case` for end lines).
  Fails with warning 0x126c when < 2 records after comp, 0x126c when < 3 records or |start.x - end.x| > 0.9 * (xmax - xmin) of the groove (rotated frame).
  **ctour 2 is made here: 2 records (L) at x = x_p + prm+0x30 (stock on top, id 329) (+ ltool+8 when `ToolCompStatus` == 1), from y = ctour1[1].y to y = ctour1[n].y**
  (x_p = rotated ctour-1 start x before comp), then `ExtendGrvOuterBdry` (NOT DECODED, lengthens both ends).
  After the cut: `add_end_cut_at_fpos`, a final `do_retract_move` to the last groove position with the top limit 1e38, `AddCtourFlagsLathe`.
- **With stock** (op+0xb68 and a part/stock defined): ctour 2 from `GrvOuterBdryCtour` (op+0x1468 lead vectors, op+0x11e0 tolerance): NOT DECODED (also what sets
  this+0x40c8 / +0x40c9, "stock has a wall at start / end").
- Both versions write the start of file section with `lwr_sof` (op+0x568 comp temporarily 0).

### 1.4 prm_groove_rough = op+0x1310 (ent+0x1378); writer `bnci_wr_lgroove_prm 0x1800c6910` (`[lgroove]`)
id = writer id (MP id = 10000 + id; 13xxx names in the TSV are "(was 103xx)" of the same fields, matched by the "(was ...)" text). Names marked * are by use.
| op+ | prm+ | type | id | meaning |
|---|---|---|---|---|
| 0x1310 | 0x00 | u8 | 308 (13356) | rough on |
| 0x1311 | 0x01 | u8 | | finish each groove right after roughing it (13130; `rough_all_grooves`, `bnci_lgroove`) |
| 0x1312 | 0x02 | i16 | 309 (13357) | cut direction setting (input of `set_cut_direction`): 2 = center-out zigzag; 0 / 1 start side; 3 = chain-variant |
| 0x1318 | 0x08 | f64 | 301 (13358) | step amount across the groove (used when step type 1) |
| 0x1320 | 0x10 | i16 | (13128) | number of steps (step type 0) |
| 0x1322 | 0x12 | u8 | (13129) | step type: 0 = number of steps, 1 = amount, 2 = % of tool width (`groove_nc`) |
| 0x1328 / 0x1330 | 0x18 / 0x20 | f64 | 302 / 303 | stock to leave X / Z (13359 / 13360) |
| 0x1338 | 0x28 | f64 | 310 (13361) | stock clearance between cuts: the approach point is x_outer + this; retract x = min(x_top, limit) + this |
| 0x1340 | 0x30 | f64 | 329 | amount of stock on top of the groove (ctour 2 position) |
| 0x1348 | 0x38 | f64 | 311 (13362) | backoff percent of step (`do_rough_backoff_move`) |
| 0x1358 | 0x48 | u8 | 312 | peck on |
| 0x135a | 0x4a | i16 | (this+0x228) | peck type: 0 none, 1 number, 2 increment, 3 decreasing increment (TSV 10744); the writer id for the type is not in this function |
| 0x135c | 0x4c | u8 | 313 | peck on first plunge only |
| 0x135e | 0x4e | i16 | 315 | peck number |
| 0x1360 | 0x50 | f64 | 316 | peck increment (first increment for type 3) |
| 0x1368 | 0x58 | f64 | 318 | last peck increment (type 3) |
| 0x1370 | 0x60 | i16 | 319 | peck retract type: 0 none, 1 absolute x, 2 incremental |
| 0x1378 | 0x68 | f64 | (10742) | peck retract absolute x (read in `output_groove_peck_move`) |
| 0x1380 | 0x70 | f64 | 320 | peck retract incremental amount |
| 0x1388 | 0x78 | i16 | | dwell type 0 none, 1 all pecks, 2 last peck (`MapToOp`: radio ? 2 : 0 when peck params off) |
| 0x1390 | 0x80 | f64 | 321 | dwell value |
| 0x1398 | 0x88 | i16 | | dwell units (0 seconds, 1 revolutions; `wr_dwell_ss`) |
| 0x13a0 | 0x90 | u8 | 322 | do depth cuts |
| 0x13a1 | 0x91 | u8 | 323 | 1 = depth by increment (op+0x13a8), 0 = by number (op+0x13b2) |
| 0x13a8 | 0x98 | f64 | 325 | depth cut increment |
| 0x13b0 | 0xa0 | u8 | | * depth dialog flag (retract type radio of `CLGrooveDepth`; read in `groove_nc` / `do_retract_move` as "retract to a fixed clearance each depth") |
| 0x13b2 | 0xa2 | i16 | 324 | depth cut number |
| 0x13b4 | 0xa4 | u8 | 13372 | zigzag between depth cuts |
| 0x13c0 | 0xb0 | u8 | 13122 | clean up stair steps (`remove_step`) |
| 0x13c8 | 0xb8 | f64 | 13123 | minimum step to clean |
| 0x13d0.. | 0xc0.. | | 13124..13126 | step-removal arc radius / sweep / arc-on (`remove_step`, NOT DECODED) |
| 0x13e8 | 0xd8 | f64 | | step percent of tool width (step type 2) |
| 0x13f0 / 0x13f8 / 0x1400 | | u8 / f64 / char | | first-plunge feed on / value / type ('M' per minute, else 'R' per rev: feed = -value) |
| 0x1401 / 0x1408 / 0x1410 | | u8 / f64 / char | | first-plunge retract feed on / value / type |
| 0x11c0 | | u8 | 326 (13370) | retract moves: 1 = rapid, 0 = feed |
| 0x11c8 / 0x11d0 | | f64 / char | 327 / 328 | retract feed / type ('M' per minute else per rev -> value negated) |
| 0x1418 / 0x1420 | | f64 | | tool-inspection related (NOT DECODED) |
| 0x1610 + 0x1635..0x163c | | | | tool inspection on + options (`DoToolInspectionRetract` / `Approach`, NOT DECODED) |
Groove-definition block (not part of prm): op+0x11d8 i16 definition type; op+0x11e0 f64 (id 305, spline linearization tolerance, 13363; passed to `build_lctour` /
`GrvOuterBdryCtour`); op+0x11f0 f64 groove angle (id 307); op+0x11f8 / +0x1200 / +0x1208 / +0x1210 W / H / tapers; op+0x12f8 u8 "same width as tool";
op+0x1468 prm_lathe_ee lead in / out.
Feed: plunge and cut feed op+0x310 (neg = per rev); op+0x328 spindle; tool `ltool_rec` op+0x4b8 (lathe.md 6.2); op+0x4c0 tool-size value used by `check_backoff_depth`.

### 1.5 Rough: levels, pecks, depth cuts (`groove_nc 0x18007dc60`)
Input: ctour 1 (n1 records), ctour 2, angle a, direction dir (= `set_cut_direction` result), all in the groove frame. Let y0 = ctour1[1].y, y1 = ctour1[n1].y,
span = y1 - y0 (negative: the ctour starts at the high-y wall; if y0 < y1 and |span| >= tol -> warning 0x126c, abort).
1. **Step across the groove** (`dVar15` step amount, `n` intervals, `dy` signed step):
   - step type 2: step = (sqrt(ltool+0x40^2 + ltool+0x48^2) + 2 * ltool+8) * prm+0xd8 * 0.01 (by use: tool width = front-edge vector + 2 nose radius); else step = prm+0x08.
   - step type 0 and prm+0x10 = N > 0: N-1 == 0 -> dy = span / 2, n = 0 and dir forced 2 (one plunge at the middle y0 + span/2); N >= 2 -> n = N-1, dy = span / n.
   - else: |span| < tol -> n = 0, dy = 0 (single plunge, dir 2); otherwise n = round(|span| / step) (half away from zero, at least 1); if |span| - n*step > tol, n += 1; dy = span / n.
   - plunge lines at **y_k = y0 + k * dy, k = 0..n** (n+1 lines, wall lines included, subject to the first / last skip flags below).
2. **Order** (`find_cuts_to_depth 0x18007c160`, dir): 0 -> k = 0..n (from the start wall); 1 -> k = n..0; 2 -> centre-out: c = n div 2, s = (n odd ? +1 : -1) before the
   first toggle, idx_0 = c, then s := -s and idx_j = idx_{j-1} + j * s (alternating sides, outward); n == 0 -> one line at y0 + dy. `set_cut_direction 0x180084890(def type, setting, reversedFlag, angle)`: setting 2 -> 2; def type 3 / 4 and setting 3 -> (flag ? 1 : 0);
   else (angle <= 45 or angle >= 225) -> 1 - setting, else setting. With depth cuts on and zigzag (prm+0xa4): dir toggles 0 <-> 1 after each depth band (unless dir == 2).
3. **Cut table** (`find_cut_top_bottom 0x18007bfa0`, `intersect_hline_ctour 0x18007e510`): for every plunge line y: the intersection of the line y = const with ctour 1 (the **smallest x** hit =
   groove floor; retried at y + tol up to 10 times) and with ctour 2 (smallest x hit = stock top). Entry (0x28 bytes) = {outer point (x_o, y), floor point (x_f, y), direction +-1}. The line is kept
   when x_f < top limit and x_o > bottom limit and x_f <= x_o - tol (limits: top = max x of ctour 2 (1e38 first band), bottom = -1e38 or the depth band edge; with prm+0xb0 off); x_o is clamped
   to the top limit, x_f raised to the bottom limit. Missing intersection -> warning 0x126f. Vertical wall lines of ctour 1 (`find_horizontal_lines`: consecutive records with equal y, i.e. walls parallel to the plunge
   axis) inside an interval add extra levels (`filter_vert_lines`). First / last skips: `this+0x40ca` / `0x40cb` (set in `groove_nc` to "stock has no wall at start / end" unless (op+0xb68 == 0 and prm+0x30 > 0)
   or prm+0xb0): the first / last line is skipped under conditions on the first / last ctour segment (rule only partly read: skipped when the segment is not parallel to the plunge axis; NOT DECODED exactly).
   `ProcessCutDepths 0x180078220` / `SortCutDepths 0x180078cf0`: only for groove angle 0 / 180 (face grooves, with `GetFaceStartRange`, NOT DECODED): entries sorted by |x_f| (descending when prm+2 == 0 else ascending), the
   run nearest the face start moved to the front, direction flags set from the y sign (-1 / +1) of consecutive entries; the message box 0x1951 / 0xefb when the face start range is outside the groove.
4. **Depth cuts** (`find_groove_depth 0x18007c940`, prm+0x90 on): top = max x of ctour 2, bottom = min x of ctour 1; increment mode (prm+0x91): needs prm+0x98 > tol else 1 band; n = round((top - bottom) / inc) >= 1;
   number mode: needs prm+0xa2 > 1 else 1 band; n = prm+0xa2. band depth = (top - bottom) / n. Band j (j = 1..n): top limit = previous bottom limit (1e38 first), bottom limit = top - j * depth; each band runs the whole
   cut table with these limits; **n bands are cut in order from the stock top down**. After the loop, when op+0x11e8 == 4 and prm+0xa0, or op+0x11c0 == 0: a `do_retract_move` with prm+0xa0 forced 0.
5. **One plunge line** (`make_one_cut 0x18007f860`, `make_cuts_to_depth 0x18007eec0` loops over the table):
   - the line is cut only when x_f - tol <= top limit.
   - approach point A = (x_o + prm+0x28, y).
   - **first line of the op**: G0 (rapid, gcode 0, flags 0) to A. Later lines: (when a previous position exists) B = (max(x_prev, A.x), y_prev): move to B then to A: rapid (NCI -1 with the 0x400 flag) when op+0x11c0 = 1, else feed
     op+0x11c8 (G1); with a part defined (`ToolTouchesComponent`) the move to A is split at the tool-clearance distance prm+0x28 and written at feed op+0x310 (details NOT DECODED).
   - `add_collision_avoidance_moves 0x180078e70` when an earlier position exists and the path to A crosses ctour 1 (`line_ctour_intersect`): raises x in steps of 0.05 in (1.25 mm) until clear; then two moves.
   - **plunge** `cut_current_plunge 0x18007b360`: peck type 0 -> `output_groove_peck_move 0x180080710` to the floor point at feed op+0x310 (or the first-plunge feed op+0x13f8 on the first line when op+0x13f0 on),
     then dwell (`wr_dwell_ss(value op+0x1390, units op+0x1398)`) when op+0x1388 != 0 and value > 0 and (last peck or type 1). Pecking: `find_n_peck_cuts 0x18007cc00(type, number prm+0x4e, increment prm+0x50, span = x_start - x_f)`:
     type 1: n = number, step = span / n; type 2: n = max(1, round(span / increment)), step = span / n. Peck j = 1..n goes to x = x_f + (n - j) * step (the first peck is span - step deep, the last is the floor);
     after every peck except the last, if retract type prm+0x60 > 0: type 2 and |op+0x1380| > tol -> move to x = x_peck + op+0x1380; type 1 and op+0x1378 != 0 -> move to x = op+0x1378 (rapid when op+0x11c0 = 1 else retract feed).
     Type 3 (`find_peck_remainder 0x18007ccd0(start, floor, first, last)`): increments interpolate linearly from prm+0x50 (at the start) to prm+0x58 (at the floor), counted until the floor is reached; the code then
     compares with the last increment and may drop one peck and spread the rest (as read; odd, NOT verified). Peck-on-first-plunge-only (prm+0x4c): later lines use peck type 0.
   - **backoff** `do_rough_backoff_move 0x18007bcf0`: when the step direction value (+-1, 0 for the first line) is non-zero, prm+0x38 >= tol, `check_backoff_depth` (previous plunge point reaches at least 0.29 * op+0x4c0 deeper, min tol)
     and no collision: G1 at op+0x310 to (x_f + prm+0x38/100 * |dy|, y + prm+0x38/100 * dir * |dy|) (diagonal up and away from the wall just cut).
   - **retract** `do_retract_move 0x18007ba30`: x_o' = smallest-x intersection of y (current y) with ctour 2; x_r = min(x_o', top limit) + prm+0x28 (with depth cuts on and prm+0xa0 off: the first computed x_r of the pass is reused for every line);
     if x_r + tol < current x nothing; else move to (x_r, y): op+0x11c0 = 1 -> rapid (NCI -1, flag 0x400), else G1 at the retract feed op+0x11c8 (negated unless type 'M'). The position is remembered for the next line.
   - **stair-step cleanup** (prm+0xb0 on and a previous plunge point within `get_prev_plunge_pt` of this one): `remove_step 0x180080cd0` (826 lines; NOT DECODED) replaces backoff + retract.
   - bookkeeping: `this+0x40c4` counts lines; tool inspection every op+0x163c lines (NOT DECODED).
6. **Simple case that is fully read**: square groove / ctour 1 as in 1.2, no tool inspection, no stair cleanup, no depth cuts, peck off, no stock: plunge lines at y_k, G0 to A for the first line, plunge G1 to (x_f, y_k) at op+0x310, retract to (x_r, y_k)
   (rapid when op+0x11c0 = 1), lateral move at x = max(x_r_prev, A.x) to the next line. Only the groove compensation (`lthcc0` 'G', 1.3) and `ExtendGrvOuterBdry` are missing to give the exact x / y values.

### 1.6 Finish (`CLFinGrvTp::finish_one_groove 0x180070760`, prm_groove_finish = op+0x1430)
prm_groove_finish (writer ids 360..381): op+0x1430 u8 finish on (360); +0x1431 u8 start on positive side (361); +0x1432 i16 number of passes (364); +0x1438 f64 stepover (365); +0x1440 / +0x1448 f64 stock X / Z (366 / 367);
+0x1450 u32 (tool offset number used for the finish SOF, `lwr_sof_opcode(0x3d)`; by use); +0x1454 u8 use it; +0x1455 u8 finish each groove (370, multiple passes); +0x1458 f64 (380, amount to lengthen the 1st cut = `find_first_cut_pt` prm+0x28);
+0x1460 f64 (381; groove finish overlap amount 13134, prm+0x30); op+0x1468 / +0x1470.. prm_lathe_ee lead in (`prm+0x38`) and the second lead (`prm+0xd8`). Finish feed / spindle override: op+0x15d0 on, +0x15d8 value, +0x15e0 char ('R' per rev -> negative,
'S' surface feed), +0x15e1 on, +0x15e4 speed, +0x15e8 CSS flag. Slow-down on the last pass: op+0x15b9, +0x15c0, +0x15c8 (`wr_contour_groove_finish`, NOT DECODED).
Rules read:
- op+0xb68 -> `OuterBdryCtour` extends the entry / exit lengths by op+0xb80-related values and the nose radius (bdryEntryLgth / bdryExitLgth); NOT DECODED beyond that.
- cc comp type op+0x568 (computer / control / wear), side op+0x56a; contour compensated by `lthcc1(.. 'F')` then offset `loffset_contour1 0x180071ae0` (NOT DECODED) with pass k stepover, stock X / Z.
- the groove contour is split at the floor: `find_groove_floor_index 0x1800700e0` (first and last record of the floor = the run with the smallest x), `find_first_cut_pt 0x18006fb40` / `find_second_cut_pt 0x1800702a0` choose the split point on the floor:
  gap = |y(floor start) - y(floor end)|; **first cut reaches** `((prm+0x30)/2 + gap/2 - tool width/2) + nose radius` from the first wall (when finish prm+0x1b9 == 1; otherwise the lengthen value prm+0x28 is used directly); a record is inserted at that y when needed.
  The two half contours are cut as two separate finish sections (SOF opcode 0x3d for each), first the half given by op+0x1431 (start on positive side), each `enter_contour` (lead vectors prm+0x38 for the first, prm+0xd8 for the second) -> `wr_contour_groove_finish` -> `groove_finish_retract 0x1800716a0`.
- retract height `find_retract_height 0x180070180`: |x_first_entry - x_contour_start| (rotated by -angle) if positive, raised to prm+0x138 when prm+0x131, never below `op+0xb80`-related value (the tool group's retract); `groove_finish_retract` writes G0 (rapid flag 0x400) or G1 at op+0x11c8 when op+0x11c0 = 0 to (x_start + height, y), via `check_groove_finish_backoff` (NOT DECODED) a short feed move first.
- if the two halves are written as one (floor width < tol, `test_fin_passes`, NOT DECODED) a single section is written.

### 1.7 Chain variant (opcode 0x44, `bnci_lplunge_rough 0x180079b60`)
- dispatch: op+0x11d8 == 4 -> `bnci_plunge_rough_multi 0x180079c60` (rough: `rough_all_grooves_multi_chain 0x1800826a0` (429 lines), finish: `finish_all_grooves_multi_chain 0x18007ced0` / `finish_each_groove_multi_chain 0x18007cfd0` on op+0x1455 -> `finish_grooves_multi_chain 0x18007cff0` (289 lines): NOT DECODED), else `bnci_plunge_rough_single 0x180079df0`.
- **single chain** (`bnci_plunge_rough_single 0x180079df0`): `set_post_cut_direction`, clearance as 1.1; if neither rough (op+0x1310) nor finish (op+0x1430): fail. `this+0x228 := op+0x135a`. op+0xb68 -> `GrvOuterBdryCtour` (stock ctour).
  `alloc_nc`, `chains_from_db_op`, `CLChainAndCtour::build_lctour(op, ee op+0x1468, chains, ... tolerance op+0x11e0 ...)` -> ctour 1 (groove / part chain), ctour 2 (stock side), the entry point list and the exit point list
  (G0 moves through them before / after: `wr_lin_move(0 = G0)` for entry points after `lwr_sof`, for exit points after the cut). ctour 2 empty -> synthesised as in 1.3 with x = ctour1 xmax + prm+0x30.
  Both rotated by -angle (op+0x11f0), `set_groove_ctour_dir` for both (end y lower than start), `ExtendGrvOuterBdry` on ctour 2, `set_cut_direction`. Rough: copy of ctour 1 kept for the finish; `break_ctour_arcs_q`; `remove_ctour_undercuts`;
  `ModifyLToolRecForRoughing`; `lthcc1 'G'` (ctour 1) and `'R'` (ctour 2); `lthcc0 'G'` / `'P'` as 1.3; `lthcc2_groove_rough`; `lwr_sof`; entry list; `groove_nc` (1.5, same code); `add_end_cut_at_fpos`; `AddCtourFlagsLathe`.
  Finish: `finish_chain_grv 0x180063da0` (op+0x1430): for definition types 3 / 4 with op+0x15f8: undercuts removed (`remove_ctour_undercuts` in the groove frame); `finish_one_pass 0x1800644f0` for pass 1..op+0x1432: `OffsetChainGrooveCtour 0x1800635f0` (pass offset), `SplitGrvCtour 0x180063710` (two half contours around the groove floor), `FindEntryPt 0x180062d70`, `finish_one_cut 0x180063f90` per half (SOF 0x3d,
  `enter_contour` with prm+0x38 / +0xd8 vectors) - structure only, NOT DECODED in detail.
- The roughing of the single-chain variant is therefore **the same engine as the 1 point / 2 point groove** (`groove_nc` and children); only the contour source differs.

### 1.8 Groove NOT DECODED
`lthcc0` mode 'G' / 'P' / 'R' offsets (groove compensation with stock X / Z and nose radius) and `lthcc1`; `ExtendGrvOuterBdry`; `trim_grv_bottom`; `GrvOuterBdryCtour` / `OuterBdryCtour` / the stock cases; `make_chain_groove`, `get_groove_chain`, `CGrooveShape::make_two_pt` rotated corner (lost in the decompilation); `load_groove_points`; `remove_step`; `GetFaceStartRange` / face grooves
(angle 0 / 180); `rough_all_grooves_multi_chain` and `finish_grooves_multi_chain`; `loffset_contour1 / 2`, `find_second_cut_pt`, `test_fin_passes`, `check_groove_finish_backoff`, `wr_contour_groove_finish`; tool inspection; canned groove cycles (`add_canned_groove_cycle_start`, `bnci_lcanned_groove 0x180061f10`); opcode variants 0xd0 / 0xd4 / 0xe0 / 0xe1; the exact first / last-line skip rule (`this+0x40ca / 0x40cb`);
`CGrooveShape` virtual slots (anonymous vtable: slots +0x28 / +0x30 / +0x38 / +0x40 / +0x48 / +0x50 are assigned by use only); NCI X radius vs diameter (as lathe.md).

## 2 Cutoff (opcode 0x43): where the code is

### 2.1 Call path (`CLCutoffTp::bnci_lcutoff 0x180020560`)
| step | what (as read) |
|---|---|
| load | `FixLatheToolOrigin`, `SetMtHomePos`; `tp_get_all` (the op's geometry: **one point entity**, ent+0x98, count must be 1: `local_2888 == 1`); `GetOpLatheMachine`. prm_lcutoff = **op+0x11c0** (`bnci_wr_lcutoff_prm 0x1800c5d20` `[lcutoff]`). |
| point | P = `world_to_view`(point, op+0x6d2) (the op's view). `OpActiveSpindle`: spindle 0 -> P.x -= op+0x15a8, else P.x += op+0x15a8 (by use: the cutoff location offset in Z; the sign by the active spindle). |
| toolpath | `make_cutoff_toolpath 0x1800220e0(ent, op, prm, P, ok)` |
| end | `SendLToolHome`; `draw_ofs_ctour_disable`. |
`lcutoff 0x180021780` (edit UI) and `get_cutoff_boundary 0x180021180` (selects the cut point, asks "point_proc_assoc") are UI, not read. `Up(op_view, P)` = -1 when the WCS-relative y of P < 0 else +1: **the cut direction toward the axis** (stock above or below the centre line).

### 2.2 prm_lcutoff = op+0x11c0 (writer ids; MP id = 10000 + id)
| prm+ | op+ | type | id | meaning |
|---|---|---|---|---|
| 0x000 | 0x11c0 | f64 | 701 | y (X) the cut ends at (by use: end y of the cut line; centre line = 0); `make_cutoff_ctour` end point y |
| 0x008 | 0x11c8 | u8 | 711 | cut tool to: 0 = front radius, 1 = back radius (10711) |
| 0x010 | 0x11d0 | f64 | 712 | lead in amount (extends the start by this along the end taper direction, 2.4) |
| 0x018 | 0x11d8 | i16 | 750 | retract after cut: 0 none, 1 absolute, 2 incremental |
| 0x020 | 0x11e0 | f64 | 752 | retract absolute amount |
| 0x028 | 0x11e8 | f64 | 751 | retract incremental amount |
| 0x030.. | 0x11f0.. | prm_lathe_peck | 702 / 703 / 704 / 706 / 709 / 740..744 | **peck of the cut** (see 2.5) |
| 0x078 | 0x1238 | u8 | 713 | chamfer / end shape defined |
| 0x07a | 0x123a | i16 | 760 | shape type (1 = radius-like, 2 = chamfer by angle; see 2.4) |
| 0x080 | 0x1240 | f64 | 761 | corner / top radius |
| 0x088 | 0x1248 | f64 | 762 | bottom radius |
| 0x090 | 0x1250 | f64 | 714 | chamfer angle (radians in the op, `tan(pi/2 - angle)`; by use) |
| 0x098 | 0x1258 | u8 | 715 | 0 = size is width, 1 = height |
| 0x0a0 | 0x1260 | f64 | 716 | chamfer width or height |
| 0x0b0 | 0x1270 | prm_lathe_ee_vec | | lead in vector (`enter_contour`) |
| 0x150 | 0x1310 | prm_lathe_ee_vec | | lead out vector (`exit_contour`, `add_end_cut_position`; flag prm+0x1a9) |
| 0x1f0 | 0x13b0 | u8 | 718 | do clearance cut |
| 0x1f8 | 0x13b8 | f64 | 719 | clearance amount X: the clearance cut's end y -= Up * this (by use) |
| 0x200 | 0x13c0 | f64 | 720 | clearance amount Z: x += dir * this |
| 0x208 | 0x13c8 | f64 | 721 | clearance cut start y offset (10721 "lead in amount") |
| 0x210.. | 0x13d0.. | prm_lathe_peck | 722..732 | **peck of the clearance cut** (same layout) |
| 0x258 | 0x1418 | u8 | | canned text on (13039; `load_cantxt`, `output radius` list: NOT DECODED) |
| 0x3e0 / 0x3e1 / 0x3e2 | 0x15a0.. | u8 | | "to stock" switches: 0x3e0 adds the stock distance to the end y, 0x3e1 to the start y, 0x3e2 to the clearance cut (`PtToStockDist`) |
`prm_lathe_peck` (stride: +0 u8 on, +2 i16 type 0 none / 1 number / 2 increment / 3 decreasing, +6 i16 number, +8 f64 increment (first), +0x10 f64 last increment, +0x18 i16 retract type (0 none, 1 absolute, 2 incremental), +0x20 f64 absolute, +0x28 f64 incremental,
+0x30 i16 dwell type (0 none, 1 all pecks, 2 last peck), +0x38 f64 dwell, +0x40 i16 dwell units (1 = the dwell value is used as is, else seconds by `find_dwell_time`)).
Feed: op+0x310; spindle op+0x328 (+0x32d dir / CSS); tool comp op+0x568 type, op+0x56a side. Feed / spindle change below a radius: op+0x15b0 = radius, op+0x15b8 / op+0x15b9 = feed / spindle change on, op+0x15c0 = new feed, op+0x15c8 = new spindle speed,
op+0x15cc = direction (`wr_cutoff_move 0x1800249b0`).

### 2.3 Geometry of the cut line (`make_cutoff_ctour 0x180021ac0(prm, side, P, ctour, n)`)
side = `set_cutoff_cutter_comp 0x1800242d0`: cc in computer -> side := op+0x56a, radius := ltool+8; cc in control -> side := op+0x56a, radius 0; else side := ' ' (0x20), radius 0. dir sign = Up(P), flipped when side == 0.
- **No end shape** (prm+0x78 == 0, the case of the plain cutoff): **2 records: rec 1 = P (start, record index 1), rec 2 = line to (P.x, prm+0x00)**: a straight radial cut at constant Z from P to y = prm+0x00. `n = 2`.
- With a chamfer / end shape (prm+0x78, valid angle 0 < angle < pi/2 when type 2): records are built from P going along Z by the chamfer width (+ dir) and along y by the chamfer height with an arc (bottom / top radius prm+0x80 / +0x88, `tan(angle/2)` fillets), then the vertical to prm+0x00; type 1 (radius-like): 3 records: P -> (P.x + dir*prm+0x80, P.y)..: see the function (not ported here), NOT DECODED beyond the structure.

### 2.4 Compensation and end points (`make_final_cutoff_ctour 0x180022820`)
1. `PtToStockDist 0x1800202c0`: when no part is defined 0; else (part max radius over [x - tool width (- extra op+0x13c0 when op+0x13b0), x] clipped to the part x range, ±1e-5) * Up - |P.y|. (`PartMaxRad`, `Width` NOT DECODED here.)
2. `make_cutoff_ctour`; `lthcc1(ctour, n, tool, op+0x568, side, 'G', 0)`; `lthcc0(op, 'C', ctour, 1, ..., r = nose radius (0 when not cc computer), stock 0, 0, ...)` (mode 'C' = cutoff comp: NOT DECODED); `lthcc2_groove_rough` (cc computer: all records moved by -(ltool+0x30, +0x38)).
3. **End y**: the last record's y := (y -/+ r) - ltool+0x38 +/- r = y - ltool+0x38 for either orientation group (orientation ltool+0, side) - the nose radius cancels; stored in `*param_8` (the end y used later by the peck code). Then, if the tool has a back edge (ltool+0x60) and prm+8: for prm+8 == 0 (front radius) with back edge and ltool+0x48 > 0 (or the mirrored combination) the end y is moved by |ltool+0x48| (toward the centre for orientation group A, away for group B); prm+8 == 1 mirrored with
   ltool+0x48 < 0. (Orientation groups: ltool+0 in {1 with side 1, 2 with side 0, 3 with side 0, 4 with side 1, 5, 6}: group A, subtract; other: group B, add.)
4. When the 2nd record is a line (not an arc, record+0x21 != 'A'): if |rec1.y| < |P.y| - 1e-12 the start is pulled back along the line to y = P.y (x interpolated).
5. **Lead in amount** L = prm+0x10 > 1e-12: dx = L, dy = 0; with an end shape of type != 1 and 0 < angle < pi/2 - tol: dx = L * sin(angle), dy = L * cos(angle). Rec 1 (a line) is moved: x += dx * dirZ (dirZ = Up, negated when side == 0 ... `param_7` = Up), y += dy * Up; if rec 2 is not a line a new record is inserted first. With prm+0x3e0: `rec1.y += |stock dist| * Up` (and x += |stock dist| * dirZ / tan(pi/2 - angle) for a tapered end).
6. `PtToStockDist` is also added to the start y with prm+0x3e1 (`param_3[0x3e1]` in `make_cutoff_toolpath`).

### 2.5 Output (`make_cutoff_toolpath 0x1800220e0`, `wr_cutoff_ctour 0x180024450`)
1. When op+0xb80 == 2 (stock mode) the boundary classes are copied (`BOUNDARYCLASS::CopyGeo`) by spindle (op+0x541): not read.
2. `lwr_sof(op, machine, new section)`.
3. **Clearance cut (prm+0x1f0)**: `compute_clearance_cut 0x180020700`: A = (P.x + dirZ * prm+0x200 (dirZ = Up flipped when side), P.y + Up * prm+0x208 + stock distance (prm+0x3e2));
   B = (A.x, y_end) with y_end = P.y (type 0 no taper) / P.y - |prm+0x80| * Up (type 1) / P.y - tan(pi/2 - angle) * |prm+0xa0| * Up (type 2 by width) or P.y - |prm+0xa0| * Up (by height), then y_end -= Up * prm+0x1f8; C = (A.x, ...) the point the tool returns to
   (`param_8` = A). In cc computer: `cutoff_comp_tool_width 0x180020a40` (back edge shifts: x += ltool+0x40 / +0x50, y -= ltool+0x48 / +0x58 depending on `test_if_backside`) and `cutoff_comp_tool_rad 0x180020960` (y -/+ nose radius per orientation; x +/- 2 r for tools 2 / 3 and 1) apply.
   Moves: **G0 to A, then G1 to B at op+0x310** (or `output_peck_moves` with the clearance peck prm+0x210 when its on-flag is set), **then G0 back to the A-side point C**. If |A.y| > |end y of the final cut| the A.y is limited to the final cut's end y.
4. `CLEntryExit::enter_contour(.. prm+0xb0 lead in ..)`: **G0 (rapid, `add_rapid_from_prev_pt`) to the first record + lead in vector**, then
5. `wr_cutoff_ctour`: for records 2..n: lines `wr_cutoff_move(G1)` at op+0x310; arcs `wr_arc_move`. With the cut peck (prm+0x30 on, `output_peck_moves`) the final line (the radial cut) is replaced by pecks (2.6); the last record is dropped from the main loop when peck is on, the last
   segment is a vertical line (|dx| <= tol) and not an arc (`param_4 -= 1`). Canned text points (op+0x1418) are inserted between moves by radius (NOT DECODED).
   `wr_cutoff_move`: G1 moves cross the radius op+0x15b0 (when op+0x15b8 or op+0x15b9 is on and |op+0x15b0| > tol): the move is split at y = +-op+0x15b0 (sign of the move's y), feed changes to op+0x15c0 for the rest; with op+0x15b9 a spindle-speed record (`bnci_wr_l4`, speed op+0x15c8, direction op+0x15cc, sign by op+0x328) is written at the split.
6. `add_end_cut_position(prm+0x1a9, prm+0x150)`, `exit_contour(last rec, previous rec, prm+0x150 lead out)`.
7. **Retract after the cut** (prm+0x18 != 0): type 1: y = |prm+0x20| * Up; type 2: y = |prm+0x28| * Up + stock distance (prm+0x3e0 only) + P.y (`param_4`.y); written as **G0 at (prev x, y)** (`this+0x250` flag cleared around it), `AddCtourFlagsLathe`.

### 2.6 Pecking of the cut (`output_peck_moves 0x180022fb0`, `output_one_peck_move 0x180022e10`, `find_n_peck_cuts 0x1800210b0`, `find_dwell_time 0x180020fb0`)
Start point S (the end of the straight part), end point E (the cut's end), end y e = y_end. dir = +1 when S.y > 0 else -1 (the sign of the cut's y).
- type 1: n = number (prm+6), step = (S.y - e) / n. type 2: n = max(1, round((S.y - e) * dir / increment)) (the code multiplies the distance by dir, `find_n_peck_cuts` arg `param_5`), step = (S.y - e) / n. **Peck j = 1..n goes to y = e + (n - j) * step** (first peck = one step deep from S, last = e).
  Type 3: y_j = y_{j-1} - dir * ((1 - t) * first + t * last), t = (S.y - y_{j-1}) / (S.y - e), clamped so that dir * y >= dir * e; last when |y - e| < tol.
- per peck: `wr_cutoff_move(G1, (S.x, y_j))` at op+0x310; dwell when peck+0x38 != 0: dwell type 1 (all) or type 2 and last peck (or the remaining distance < tol): `wr_dwell_ss(value peck+0x38, units peck+0x40, ...)`; `find_dwell_time 0x180020fb0` (seconds from a revolutions count and the spindle speed; units 1 returns the value unchanged) is not on the output path read here; the writers pass value + units to `wr_dwell_ss`.
  else value * 60 / rpm style: seconds = value * 60 / rpm... (`dwell = value*60` when spindle dir flag 0; when CSS: value * 2 pi * radius / (surface speed / 60)); not used by the output path read here (the writers pass value + units to `wr_dwell_ss`).
- after a non-last peck, retract (peck+0x18 != 0 and not last): type 1: y = `latheX_to_wcsY(peck+0x20)`; type 2: y += dir * peck+0x28; G1 at op+0x310.
- last peck done: when the cut start / end lie on opposite sides of the centre line, the remaining canned points are flushed and a final move to E is written when not already beyond it.

### 2.7 Simple case fully read (plain cutoff)
No end shape, no clearance cut, no peck, no retract, cc off (or the nose radius cancelling per 2.4 step 3): in the lathe frame (x = Z, y = X) with P (after the spindle offset op+0x15a8): lead-in rapid to P + lead-in vector (prm+0xb0, from the section's `enter_contour`), then a **single G1 at op+0x310 to (P.x, prm+0x000 - ltool+0x38 [cc computer: with the tool-reference shift -(ltool+0x30, ltool+0x38) of `lthcc2_groove_rough`])**, lead out by prm+0x150. The Z of the cut is P.x - (ltool+0x30) with comp; without comp P.x.

### 2.8 Cutoff NOT DECODED
`lthcc0` mode 'C' / `lthcc1`; the end shape (chamfer / radius types 1 and 2) record construction in detail (`make_cutoff_ctour` branches read for structure only); `cutoff_comp_tool_width` / `_rad` orientation case table (read, not transcribed to a port);
`PtToStockDist` helpers (`PartMaxRad`, `PartMinX`, `Width`); `load_cantxt` / `unload_cantxt` / `set_canned_text` / `GetCannedTextAtRadius` / `draw_cutoff_cantxt` (canned text at radii, ids 13031..13041); op+0xb80 == 2 stock-mode `CopyGeo`; `lcutoff` / `get_cutoff_boundary` UI; `swap_canned_pts`; `proj_pt_cutoff_ctour` (used by the canned text points); the meaning of op+0x15a8 (read as the Z offset by use); `CLEntryExit::enter_contour` / `exit_contour` internals (as lathe.md 5.6);
NCI numbers (SOF fields) written by `lwr_sof`; units of prm+0x90 (radians vs degrees as stored: the code takes `tan(pi/2 - prm+0x90)` so it is radians in memory; the MP "Chamfer angle" id 714 is likely degrees in the UI).

### 2.9 2026-11-28: ported (branch lathe-new-cutoff; formats/lathe.md 15)
- **Checked against a stored op**: TUTORIAL #1 TURNING TOOLPATHS.mcam op 16 (emastercam training 2017; the only stored Cutoff found) regenerated with
  its planes' origin / op +0x292 / op +0xb80 record-patched (tools/tests/lathe_cutoff_test.sh): the 5 cut moves equal the stored NCI bit for bit.
- Corrections to 2.4 / 2.5 / 2.7 (read in full now): lthcc0 'C' is lthcc0's non-'F' path (OffsetCtourInfo; lathe_toolcomp.md 10) and offsets the
  radial line by the nose radius toward the comp side, so with computer compensation the cut's Z is P.x (op 16: +0.016 by lthcc0, -0.016 by
  lthcc2_groove_rough), not P.x - ltool+0x30. lthcc2_groove_rough (0x1800b0e80): v = -(ltool+0x30, +0x38); rec 1 / rec n by special_case 0x1800b11f0
  when their element is a line (a vertical line: (v.x, 0) - y unchanged; a horizontal one: (0, v.y); both ends equal: (v.x, 0) for code < 5 else
  (0, v.y); else v), else moved by v; the middle records by v. The end y: group A y - r - t38 + r, group B y + r - t38 - r; then with the front edge
  flag (ltool +0x60) and prm +8 = 0: group A subtracts |ltool +0x48| when it is > 0, group B adds it when < 0 (prm +8 = 1: the signs swapped).
  The lead in amount: (dx, dy) = (0, L), or (sin a, cos a) L for an end shape of type != 1 with tol <= a <= pi/2 - tol; rec 1 += (dx * (side 0 ?
  -Up : Up), dy * Up) when rec 2 is a line, else a line record is inserted first (insert_ctour_rec 0x1800186e0).
- The retract (prm +0x18, make_cutoff_toolpath after exit_contour): 1 -> y = |prm +0x20| * Up, 2 -> y = |prm +0x28| * Up + (prm +0x3e1 ?
  PtToStockDist : 0) + P.y; a **G0** (wr_cutoff_move gcode 0) at (prev_nc_pt.x, y). op 16: G0 X 1.275 = 1.175 + 0.1.
- make_cutoff_ctour read in full (lathe.md 15.6; lathe_finish.c co_make_ctour): type 1 (corner radius prm +0x80 >= tol) -> 3 records (line start at
  P.x + sd r80, a CW / CCW arc to (P.x, P.y - s r80), the line); other types (chamfer; type 2 checks tol <= angle <= pi/2 - tol and size >= tol) ->
  the chamfer of width d7 / height d8 (prm +0x98 picks which of prm +0xa0 is given, the other through tan(pi/2 - angle)) with an optional top
  radius (prm +0x80: a tan((pi/2 - a) / 2) fillet arc) and bottom radius (prm +0x88: a tan(a / 2) arc), then the line to prm +0. sd = Up,
  negated for side 0; an arc's cw = (sd * s <= 0).
- The UI (lcutoff / get_cutoff_boundary / CLCutoffProp) is read: lathe.md 15.1 - 15.5, cutoff_dialog_fields.tsv.
- Still NOT DECODED / NOT PORTED (refused): the clearance cut (compute_clearance_cut, cutoff_comp_tool_width / _rad), pecking (output_peck_moves),
  canned text, the feed / spindle change at a radius, PtToStockDist (its helpers), stock mode 2's CopyGeo, compensation in control (the G41 / G42
  words), planes with an origin / other views.

## 4 Groove (Chain), opcode 0x44, one chain: ported 2026-11-28 (branch lathe-groove; viewer/lathe_groove.c)

### 4.1 Stored Groove ops on this machine (searched 2026-11-28)
Searched for OP_ID records with opcode 62 / 68 (and 0xd0 / 0xd4 / 0xe0 / 0xe1) in ~/mastercam-re/files (all files, also the hash-named ones),
`<windows>/Users/Public/Documents/shared Mcam2017`, `<windows>/Users/*/Documents` (every *.mcam), <mastercam-samples> and
tools/tests/screenshots/PARTS:
| part | op | opcode | NCI | use |
|---|---|---|---|---|
| emastercam 2017 Mill-Turn `TUTORIAL #1 TURNING TOOLPATHS.mcam` | 4 | 68 (chain, op +0x11d8 = 3) | 58 moves | **the oracle** (4.6) |
| github longnbk4 `tien.mcam` | 14, 15 | 68 | none stored | (record length 0x2940: a later version's layout; no NCI) |
| LATHE_INCH / LATHE_MM .mcam-defaults, Lathe_Inch / Lathe_MM .mcam-operations | 55 | 62 | defaults | (also 0xd0 / 0xd4 / 0xe0 defaults) |
**No stored opcode 62 op with NCI exists here**: the 1 point / 2 point / 3 line groove cannot be checked. (The 904 / 920 / 556-byte records with
opcode 62 / 68 in the mill training parts are mill ops of another layout, not lathe.)

### 4.2 The call path as ported (`CLGrooveTp::bnci_lplunge_rough 0x180079b60` -> `bnci_plunge_rough_single 0x180079df0`)
Read in full (corrects / completes 1.7):
1. `set_post_cut_direction`; the clearance block (op +0x15b8 not 1 / 2 -> 2 with op +0x15b0 = op +0xb78 or the group's, stored back); this+0x228 = op +0x135a.
2. op +0xb68 (stock) -> `GrvOuterBdryCtour` (NOT PORTED: refused); `build_lctour` (for 0x44 op +0x888 is replaced by the four extension flags op +0x14b0 /
   +0x14f8 / +0x1550 / +0x1598 around the part's AdjustCtourRec: refused when one is set). A chained stock (build_lctour's 2nd contour) wins over the
   stock boundary; neither -> **the stock line**: in the groove frame two records at x = max x of the chain + prm +0x30, y = the chain's first / last y.
3. Both contours in the view frame: `set_groove_ctour_dir` (stock line first, then the chain: the reversed flag of the chain is kept), the stock line
   `ExtendGrvOuterBdry 0x180033fd0` in the groove frame (a record in front and one after, each 4 |yn - y1| beyond the ends), `set_cut_direction(op
   +0x11d8, prm +2, reversed, angle)`.
4. Rough (op +0x1310): a copy of the chain contour kept for the finish; `break_ctour_arcs_q`; in the groove frame `remove_ctour_undercuts`
   (refused when an element rises) and `ModifyLToolRecForRoughing(op, xmax - xmin, tool)` (tool angle +0x28 below pi/2 -> square: +0x61 / +0x18 /
   +0x50 / +0x58 = 0, +0x28 = pi/2; nose radius < tol: NOT PORTED); back in the view frame `lthcc1(chain, tool, 0, 0, 'G')` and `lthcc1(stock line, ...,
   'R')` (compensation type and side passed as 0); the hint = the chain's (min x, mid y) in the groove frame turned back; `lthcc0(op, 'G', chain, r = nose
   radius, stock X / Z prm +0x18 / +0x20, side 0, useCutAngle 1, angle pi/2 - a, hint)`, `lthcc0(op, 'P', stock line, r, 0, 0, side 0, 0, 0, 0, v_z)`,
   `lthcc2_groove_rough` for both (cc type 0 = computer); `lwr_sof` (op +0x568 = 0 around it); the entry points; `groove_nc` in the groove frame (1.5);
   `add_end_cut_at_fpos`; the tool record restored.
5. Finish (op +0x1430): `finish_chain_grv` (4.4) on the kept copy; then the exit points; `SendLToolHome`.
lthcc0 mode 'G' (lathe_toolcomp.c, 2026-11-28): this+0x50 = the mode, this+0x58 = the hint; `LineLineIntersect 0x1800b3fa0` in mode 'G' returns, for two
lines that are each other reversed (every end within tol), the end of the first nearer the hint and skips the l_hv_ints shortcuts; `intersect_subloops`
passes the hint only in mode 'G'; `GetCutAngle 0x1800b6c50` for 0x3e / 0x44 / 0xd0 / 0xd4: the ends turned by -a, start.y < end.y -> a + pi/2, end.y <
start.y -> a - pi/2.

### 4.3 The rough (`groove_nc` and below), as ported - additions to 1.5
- `find_cuts_to_depth 0x18007c160`: dir 0: start 0, step +1; dir 1: start N, step -1; dir 2: start N div 2, the step sign flipped before every line
  (initial +1 for N odd, -1 even), idx_k = idx_(k-1) + k * s. **The wall lines**: idx 0 is skipped when this+0x40ca and (|y_0 - y_1| >= tol or the
  first element is not along the plunge axis: |y(rec 1) - y(rec 2)| >= tol), idx N likewise with this+0x40cb and the last element; this+0x40ca /
  0x40cb = !this+0x40c8 / !0x40c9 (GrvOuterBdryCtour's "stock wall at start / end", 0 without it) unless (op +0xb68 == 0 and prm +0x30 > 0) or prm +0xb0.
  TUTORIAL op 4 (V groove, 45 deg walls): the compensated chain is 4 records (1.18, -1.2462) (0.63, -1.7962) (0.63, -3.0538) (1.18, -3.6038) in the
  groove frame, N = 13 intervals of -0.18135, lines 1 .. 12 cut, the two wall lines skipped.
- Levels of one line: y_k, then the horizontal lines of the chain strictly between y_k and y_k + dy above the bottom limit (`filter_vert_lines`), taken
  in order for s = +1, backwards otherwise. `find_cut_top_bottom`: the floor = the smallest-x hit of y with the chain (intersect_hline_ctour: an element
  along the line gives both its ends; 10 retries at y + k tol), the outer point the same with the stock line; cut when floor < top, outer > bottom and
  floor <= outer - tol (stair cleanup: outer > bottom only).
- `make_cuts_to_depth 0x18007eec0`: per cut, the peck type (prm +0x48 off -> 0; else this+0x228 for the first cut of the band or without "first plunge
  only"); the first cut of a later band first goes from the previous position to (prev x, outer y) (collision avoidance, G0 / retract feed).
  `ProcessCutDepths` acts only for angle 0 / 180 with >= 2 cuts (refused).
- `make_one_cut 0x18007f860`: A = (outer x + prm +0x28, y). The first line of the first band: a G0 (gcode 0) to A. Otherwise with the rapid flag set
  (op +0x11c0, for the first cut of a band only when prm +2 == 2): B = (prev x, A y) when prev x >= A x else (A x, prev y); `ToolTouchesComponent`
  at B (-2 = no component touched) -> a rapid (gcode -1) to B (retract feed when op +0x11c0 = 0); when |A - B| > tol the same at A. A touched
  component makes a split (ported 2026-12-17, lathe_groove.c clearance_split): farther than prm +0x28 + tol from prev_nc_pt -> the rapid / retract feed
  move ends prm +0x28 before the target (towards prev_nc_pt), then a G1 at op +0x310 goes on; at A the test is A, then B (either clear -> the plain
  move), and the code adds the offset to B, not A (0x1800800ea: -0x80(%rbp)) - kept. The test runs on the stock as cut by the records written so far
  (update_boundaries_*: lathe_nci.h W.cut -> lathe_rapid.c lathe_touch_cut). Checked: tien.mcam id 15 (30 moves; its start corner: lathe_oracle.md 2026-12-17). Without the rapid flag but op +0x11c0 set: a rapid to B, then a G1
  to A at op +0x310.
- `output_groove_peck_move 0x180080710`: plunge feed = first-plunge feed (op +0x13f8, negated unless op +0x1400 = 'M') on the first cut of a band when
  op +0x13f0, else op +0x310; retract feed op +0x1408 (first cut, op +0x1401) / op +0x11c8 (op +0x11c0 = 0) / a rapid; a later peck first returns to
  the last peck + op +0x1338 when the tool is higher; the peck retract (op +0x1370 2: + op +0x1380, 1: op +0x1378) is a G0 (gcode 0) or G1. Dwell
  (op +0x1388) -> wr_dwell_ss: refused.
- `do_rough_backoff_move`: only when the cut's direction value is not 0 (the first cut of a band has 0), prm +0x38 >= tol, `check_backoff_depth`
  (get_prev_plunge_pt: the neighbour plunge in the y-sorted list reaches within max(0.29 r, tol)) and `check_rough_backoff_collision`; then a G1 at
  op +0x310 to (x + b |dy|, y + b dir |dy|), b = prm +0x38 / 100.
- `do_retract_move`: x = min(stock line hit, top limit) + prm +0x28 (with depth cuts and prm +0xa0 = 0: the first value of the pass, kept); nothing
  when that is below the current x - tol; a rapid (op +0x11c0) or G1 at the retract feed.
- `add_collision_avoidance_moves`: the move at max(prev x, A x) from A.y to prev.y crossing the chain (ends excluded) is raised by prm +0x28 (min 0.05 in
  / 1.25 mm) until clear, then two moves.

### 4.4 The finish (`finish_chain_grv 0x180063da0` -> `finish_one_pass 0x1800644f0`), as ported
- Per pass: the chain copy, reversed when (start.y < end.y in the groove frame) != prm +1 ("start on positive side"); `OffsetChainGrooveCtour
  0x1800635f0` = `lthcc1(c, tool, op +0x568, this+0x4161 = prm +1, 'F')` + `loffset_contour 0x180064c00`: hint = the contour's (mid x, min y) in the
  frame turned by pi/2 - a; offset = k * stepover + r (k = passes - pass for stepover >= 0, r = nose radius in the computer); `lthcc0(op, 'G', c, offset,
  stock X, stock Z, side prm +1, 0, 0, pi/2 - a, hint)` (a negative stock larger than the offset: a two-step 'F' path, refused); `lthcc2_finish
  0x1800b03d0` (ctour version: special_case with code -1 at the ends; a last vertical / horizontal line shorter than the move deleted; a first element
  turned back deleted).
- `SplitGrvCtour 0x180063710`: span = |y1 - yn| (groove frame); split distance d6 = span / 2 when op +0x15e9 == 1, else prm +0x28 (op +0x1458); overlap
  prm +0x30 (op +0x1460) (both corrected for compensation in control with op +0x1454, refused); h1 = the pass from the prm +1 side, h2 = h1 reversed;
  h1 cut (`TruncCtourAtY`) at y1 + s d6, h2 at y1 + s (d6 - overlap), s = prm +1 ? +1 : -1; `FindGrooveFloorCorners` only feeds the last-pass slow-down
  (op +0x15b9, refused).
- The retract points: `FindEntryPt 0x180062d70` = `CLEntryExit::find_first_enter_contour_pt 0x1800405f0` with the lead block prm +0xd8 (prm +1 set) /
  prm +0x38 and side this+0x4162, for **h2 (used after cut 1) and h1 (used after cut 2)**: p0 - v (`calc_manual_ee_vector 0x18003f5d0`: mode +0x4a 1 =
  the first element's tangent scaled to |ee vector|, 2 = that turned by -+90 deg, 0 = the stored vector).
- `finish_one_cut 0x180063f90` (cut k: lead block prm +0x38 / +0xd8, side prm +1 / !prm +1): the finish feed override (op +0x15d0: op +0x310 :=
  op +0x15d8, negated for 'R'; 'S' = surface speed, refused); `enter_contour 0x18003f7d0`: Q = p0 - v, `add_rapid_from_prev_pt` -> `add_rapid_pts`
  -> `CalcRapidPts`: with no components `BreakRapidMove` (the corner by `GetPlungeDirection` for the groove opcodes: angle -90 -> 0, 90 -> 1, 0 -> 2,
  180 -> 3, else by the tool orientation; corner (prev x, Q y) or (Q x, prev y)), a G0 to Q, the lead-in G1 to p0 (a rapid with ee +0x49);
  `wr_contour_groove_finish 0x1801d0e00` (records 1 .. n at the finish feed); `FindRetrHt` = max(groove x of the cut's start, of the retract point);
  `GrooveFinishRetract 0x180063210`: `check_groove_finish_backoff 0x18006f630` (amount op +0x15b0 (op +0x15b8 = 2) or op +0x15b0 % of the tool's +0x10
  (op +0x15b8 = 1); direction prm +1 ? -1 : +1, negated for cut 2 - DAT_1802e9f60 = (-1, -1), mclathe.dll .rdata) with `check_backoff_collision
  0x1801ce1e0` (the points P + (d, -+d dir) tested with `TestPointWRTCtour` - the pass closed by a line from its end to its start, BOUNDARYCLASS
  TestPoint: back off toward the one inside when only one is), then a rapid / retract-feed move to (height, y).
- Cut 1 is made when the pass spans >= tol in y (else only when there is no h2); cut 2 when h2 has >= 2 records.

### 4.5 Output frame
The engine writes view-frame points; the NCI points are `XY_to_lathe` (formats/lathe_nci_records.md 1.1) with the op's planes: (Z, X) = (row 3, row 1) of
the tool plane matrix applied to the view point (the Top view, origins 0). TUTORIAL op 4's tool plane (id 13, rows (0,-1,0) (0,0,-1) (1,0,0), a
lower-turret plane) gives Z = x, X = -y: the chain at y -0.625 .. -1.175 is cut at NCI X 0.625 .. 1.175 as stored. So the moves cam_cli shows for such an
op are the NCI's, mirrored against the geometry on screen (the other lathe engines only take the upper plane where both agree).

### 4.6 Oracle (tools/tests/lathe_groove_test.sh)
TUTORIAL #1 op 4 regenerated with three EXPLICIT stand-ins for parts that are not decoded: the view origin (-1.5434, 0, 0) record-patched to 0, op +0xb68
(stock flag, value 3) patched to 0 (the stock line from the chain's top instead of GrvOuterBdryCtour), and ToolTouchesComponent / CalcRapidPts taken
as "no components" (LATHE_GROOVE_TOUCH_NONE=1: the part's machine group is a mill-turn group whose components are not loaded here; the stored moves show
no clearance-distance split and no component corner). Result: **all 58 stored moves** (47 rough, 11 finish: kind, point within 1e-4, feed) - max
deviation 6.6e-8, the rough's clearance X (the chain's top is 1.17499993, the stock 1.175). Unpatched the op is refused (the stock boundary).
Also checked there (against the decoded rules, not Mastercam): rough only, backoff 0, cut direction 0, 3 steps, peck by number 2; refusals.

### 4.7 Still NOT DECODED / NOT PORTED (refused)
GrvOuterBdryCtour (OpOuterBdryCtour's groove-type InitVars, SetGrvLeadInOutLines / AdjustCtourRec), the chain extensions, entry / exit points,
several chains (op +0x11d8 = 4), undercuts (remove_ctour_undercuts with a rising element, the finish's op +0x15f8), arcs met by the plunge lines /
moves, face grooves with several plunges (ProcessCutDepths), remove_step, tool inspection, dwell, ToolTouchesComponent / CalcRapidPts / the backoff
test with components (ported for lathe groups), the LATHETOOLCLASS +0xb80 clearance
(finish with one half; the backoff amount without op +0x15b8), compensation other than computer in the finish, the slow-down, surface-speed feeds,
the reference point, the filter, views other than Top / origins, and all of opcode 0x3e (CGrooveShape, rough_one_groove_*, finish_one_groove).

## 3 Summary for a port
- **Port-ready (exact simple case)**: Cutoff 2.7 (single radial G1 from the cut point, with lead in / out vectors from `enter_contour` / `exit_contour`, optional peck 2.6 and retract 2.5 step 7); Groove rough 1.5 step 6 (plunge lines, step count rule, order, plunge / retract / backoff / peck / dwell rules) once the compensated ctour 1 / ctour 2 are known.
- **Missing for exact coordinates**: `lthcc0` 'G' / 'P' / 'C' / 'R' offsets, `ExtendGrvOuterBdry`, `trim_grv_bottom`, stock cases, finish.
- **Functions still to read, in order**: `CLToolComp::lthcc0 0x1800bc0b0` (modes 'G', 'P', 'C', 'R'), `lthcc1 0x1800b5480`, `ExtendGrvOuterBdry`, `GrvOuterBdryCtour`, `trim_grv_bottom 0x180088c00`, `remove_step 0x180080cd0`, `loffset_contour1 0x180071ae0` / `loffset_contour2 0x180071f30`, `find_second_cut_pt 0x1800702a0`, `test_fin_passes 0x180072370`, `check_groove_finish_backoff 0x18006f630`, `CLatheToolpath::wr_contour_groove_finish`, `rough_all_grooves_multi_chain 0x1800826a0`, `finish_grooves_multi_chain 0x18007cff0`, `CGrooveShape::make_chain_groove` / `get_groove_chain`, `CLNciFmt::wr_dwell_ss`, `add_canned_groove_cycle_start`, `CLEntryExit::enter_contour 0x18003f7d0`.
