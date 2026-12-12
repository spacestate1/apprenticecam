# Multiaxis Curve (classic "Curve 5-axis", opcode 29 = 0x1d): decode and port status (branch mx-curve5ax, 2026-12-03)

**Update 2026-12-06 (branch mx-pipeline):** the pipeline FUN_180045ff0 for one pass without surfaces is ported and equals the DLL
(section 9); by user decision MC-4 (b) the two TO POINT ops (2017 / X9) now regenerate with the 2017 code's output, every other Curve
op stays refused with its reason (section 10). The paragraph below is the state of 2026-12-03.

User decisions M-1 (classic multiaxis ops first), M-3 (toolpath with tool-axis vectors + backplot + save, no 4 / 5-axis post) -
formats/user_decisions.md "2026-10-28". Rotary 4-Axis (formats/mx_rotary4.md) is the template: same g 11 record, same refusal path.

**Result in one paragraph.** Unlike Rotary, Curve is a mcmultiax.dll engine (`bnci_curve5ax` @1800471f0), but its closure is large:
300 functions / 37,463 decompiled lines inside mcmultiax (mccore's eval_curve / project_chains_onto_surfs / tp_* not counted), and the
second half - FUN_180045ff0, the gouge-check / link / output pipeline every classic multiaxis op shares - needs the drive / check
surfaces and solids (every corpus op but TO POINT (2017 + X9) and the two X9 RELATIVE TO DIRECTION ops has surfaces or a solid in its geometry). What is ported
and checked tonight (`viewer/mx_curve5ax.c`, `tools/tests/mx_curve5ax_test.sh`): the op fields with their oracle values (section 2),
the tool-axis rule of FUN_1800533a0 for the Plane / From point / To point controls with the 4-axis zeroing (**MATCH on all 8 corpus ops
with those controls, every g 11 record, max 1.0e-15**), the axis point of FUN_18004df90 / FUN_180056ae0 (**MATCH on all 37 ops with g 11
NCI, max 5.3e-15**), and the g 11 record codec (37 / 37 ops, every record). **No op is regenerated**: cam_cli / the app refuse opcode 29
with the reason; the stored NCI stays as stored (displayed / backplotted / saved by the existing mx-display paths). Gallery item stays
greyed (section 7).

Citation key: **mx l.N** = `~/mastercam-re/work/mx/dump/mcmultiax_all.c` line N (the mcmultiax.dll 2017 dump made for Rotary,
formats/mx_rotary4.md 0; no new Ghidra run was needed). "op +X" = the operation struct, **record = op + 0x68**. NOT DECODED = not read
from code.

## 1. The call chain (regeneration of a stored op)

| step | function | where | what |
|---|---|---|---|
| 1 | `bnci_curve5ax(long op_id, char *ok)` @1800471f0 (export ordinal 25) | mx l.43872-43915 | resource handle swap, FUN_180048210 (licence: `chk_fiveaxis_ok(0)` or `product_level_ok_curve5ax_no_warn`, mx l.44507-44522), `operation_manager(op, 5 / 2)` with op +0xa8 / +0xac zeroed, then FUN_180048430 |
| 2 | FUN_180048430 @180048430 | mx l.44593-45339 | `tp_get_all`, `make_tool_shape`, FUN_1800482c0 (op fields -> globals, mx l.44551-44590); Tplane / Cplane matrices (`find_view_m` op +0x628 / +0x578, warning 0x261 when they differ); surface selection when op +0x1300 = 1 or +0x12fc = 2 (warning 0x262 when none); the curves: +0x12fc = 0 `chains_from_db` (l.44793-44812), = 2 the surface edges of the selected surfaces (FUN_180007fe0, FUN_180049990, l.44814-44866); with the Surface control and chains: `project_chains_onto_surfs` (l.44963, distance op +0x1330, chord dev = op +0x1318 or surf_step_chord_dev by op +0x1310, tolerance max(dia x 0.01, tol, op +0x1328)), then the projected pieces ordered and oriented (l.44985-45300); then FUN_1800472e0 (edge-pair matching) and FUN_180054440 |
| 3 | FUN_180054440 @180054440 | mx l.52398-53380 | per curve: the tip offset (l.52599-52606), the axis length (l.52607-52610), the two angles' cos / sin (l.52611-52616), multi-pass counts from op +0x800.. / +0x840.. (l.52579-52586, depth / multi passes - NOT DECODED in detail), FUN_180057ef0 (l.52621: the control's input: lines table / from point / to point / chains), FUN_180058080 (l.52624, lines control), the stepping loop (FUN_180052da0 l.52931) with the per-point FUN_180056ae0 / FUN_1800533a0, FUN_18004e620 / FUN_180051dd0 / FUN_180053dc0 (curve evaluation helpers), then FUN_180045ff0 on the point arrays (l.53294) and FUN_18004f530 (l.53320) |
| 4 | FUN_180052da0 @180052da0 | mx l.51582-51877 | the step along the curve (section 4) |
| 5 | FUN_180056ae0 @180056ae0 | mx l.53730-53886 | stores point i: DAT_1800b6010[i] = tip, DAT_1800b6018[i] = tip + unit(dir) x len (the axis point), DAT_1800b6020[i] = the unit vector; dir as FUN_1800533a0 for the from / to point controls; 4-axis zeroing (l.53802-53830) |
| 6 | FUN_1800533a0 @1800533a0 | mx l.51892-52196 | the tool axis (section 3) |
| 7 | FUN_180045ff0 @180045ff0 | mx l.43264-43770 | the classic multiaxis pipeline: FUN_180045e20 (points -> BnciRec list), FUN_180019720, FUN_18001e330, output-format pass (op +0x12f8 = 0: FUN_180046fc0; else FUN_1800377f0), gouge checks FUN_18001b2e0 / FUN_1800170e0 against `surf_sel_bits_c5` sets 1..4 (op +0x136c, +0x1358 >= 0, l.43467-43686), FUN_180040b70 (links), comp_to_tip off: tip and axis point moved by op +0x2f0 along the axis (l.43690-43716), then FUN_1800195f0 (3-axis, g 0 / 1) or FUN_1800185d0 (4 / 5-axis, g 11) (l.43719-43750) |
| 8 | `wr_five_axis` / `bnci_wr_5ax` (mccore) | formats/mx_rotary4.md 4.1 | the g 11 record |

## 2. Op parameters (record = op + 0x68), with the oracle values

42 ops (section 6): A = the 2017 ops 1-18 of tools/tests/mx_curve5ax_test.sh's list, X = the X9 ops 19-42 (twins of the 2017 parts plus
LASER TRIM CUT, ENTRY EXIT, FILTER, RELATIVE TO DIRECTION).

| op | type | read by | meaning (from the code) | corpus values |
|---|---|---|---|---|
| +0x12f8 | i32 | FUN_180045ff0 l.43359 / l.43424 / l.43719; FUN_1800533a0 l.52177 | output format: 0 3-axis (FUN_1800195f0, g 0 / 1), 1 4-axis (the +0x1378 component zeroed), 2 5-axis | 0: 4 ops (OUTPUT FORMAT op 1, 3D CURVES op 5, 2017 + X9), 1: 6, 2: 32 |
| +0x12fc | i32 | FUN_180048430 l.44771 / l.44793 / l.44814 / l.44887 | curve type: 0 3D curves (the op's chains), 2 surface edges (one / all); 1 NOT DECODED | 0: 31, 2: 11 |
| +0x1300 | i32 | FUN_180057ef0 l.54514; FUN_1800533a0 l.51955; FUN_18004df90 l.48751; FUN_180048430 l.44771 / l.44908 | tool-axis control: 0 Lines, 1 Surface, 2 Plane, 3 From point, 4 To point, 5 Chains | 0: 4, 1: 28, 2: 2, 3: 4, 4: 2, 5: 2 |
| +0x1304 | i32 | FUN_180048430 l.44867 | 0: DAT_1800b6178 = Cplane (+0x622), else -1; passed to project_chains_onto_surfs as `!= -1` (l.44963): the projection kind (Tplane / normal) - name NOT DECODED | 1 only in X9 LASER TRIM CUT op 4 |
| +0x1310 | u8 | FUN_180052da0 l.51640 / l.51774 / l.51794; FUN_180048430 (DAT_1800b0d20) | step: 0 curvature step, 1 fixed step +0x1318 | 1 only in the two RELATIVE TO DIRECTION ops |
| +0x1318 | f64 | FUN_180052da0 l.51658; project_chains_onto_surfs' chord | fixed step | 0.05 everywhere |
| +0x1320 | f64 | FUN_180052da0 l.51644 / l.51652 (max_step_exref) | max step | 0.1; 0.025 in CHAINS (2017, X9) |
| +0x1328 | f64 | FUN_180052da0 l.51649; FUN_180048430 (projection tolerance) | the chord height of the curvature step | 0.001 everywhere |
| +0x1330 | f64 | FUN_1800482c0 -> max_distance_exref | projection distance | 1 everywhere |
| +0x1338 | f64 | FUN_1800482c0 -> DAT_1800b6158; FUN_180054440 l.52599-52606 | offset amount (applied when +0x1340 != 0 and |amount| > tol): offset = -(+0x1340) x +0x1338 | 0 / 0.0625 / 0.09375 / 0.125 / 0.25 / 0.3125 |
| +0x1340 | i16 | FUN_1800482c0 (1 -> op +0x56a = 1, -1 -> 0; op +0x568 4 -> 0) | offset direction (-1 / 0 / 1); the left / right naming NOT DECODED | -1: 16, 0: 22, 1: 4 |
| +0x1348 / +0x1350 | f64 deg | FUN_180054440 l.52611-52616 | two angles (cos / sin kept); their use NOT DECODED (lead / lag and side tilt by name only) | 0 everywhere |
| +0x1358 | f64 | FUN_180045ff0 l.43660 (>= 0: the surface gouge pass) | NOT DECODED | 0 / -0.1 / -0.125 / -0.5 |
| +0x1360 | u8 | FUN_180048430 -> FUN_180054440 param_7 | NOT DECODED | 1 everywhere |
| +0x1365 | u8 | FUN_180054440 (FUN_180042b60(.., 4) after the point helpers) = drw_3d_line(tip, axis point): draw the points (8.4) | decoded (display only) | 0 / 1 |
| +0x136c | i16 | FUN_180045ff0 l.43467-43535 / l.43649 / l.43690 | != 0: extra gouge passes over the surfaces; also gates the comp_to_tip shift | 0 / 1 |
| +0x1370 | f64 | FUN_180054440 l.52607-52610 | axis point distance (< 0.001 -> tool dia / 2) | 1; 1.5 (CHAINS); 5 (FILTER) |
| +0x1378 | i16 | FUN_1800533a0 l.52177-52193; FUN_18004df90 l.48773 | 4-axis: the rotary axis (0 x, 1 y, 2 z), its component zeroed | 0: 38 ops, 1: 4 (3D CURVES ops 3 / 5, 2017 + X9) |
| +0x137a | u16 | FUN_1800533a0 l.51958 (bit 1, lines), FUN_180054440 l.52690 (bit 4), l.53172 (bit 8, chains) | flags - meanings NOT DECODED | 0 / 1 (X9 RELATIVE op 1) |
| +0x1380 / +0x1388 / +0x1390 | f64 | FUN_1800533a0 l.52056-52060 | Plane control: the tool axis | (0, 0, 1) default; (-0.18846, -0.72820, 0.65894) PLANE |
| +0x11d1 | u8 | FUN_180045ff0 l.43690 | compensate to tip (0: tip + axis point moved by op +0x2f0 along the axis) | 1 everywhere |
| +0x2e8 / +0x2f0 | f64 | tool dia / corner radius | | |
| +0x108 / +0x118 / +0x128 / +0x141 | | FUN_180009020 (retract / feed plane / rapid retract), FUN_180040b70 | clearance / retract / feed plane | clearance 1 / 4 / 10, retract 0.25, feed plane 0.1, all on |
| +0x12a0..+0x1564 | | FUN_18003ba90 / FUN_1800377f0 / FUN_180042c70 | the shared classic multiaxis block (limits, gouge / tilt, filter): FUN_18003ba90 copies it - NOT DECODED | X9 RELATIVE ops 1 / 10 and FILTER ops have non-zero values at +0x13f0..+0x147c |

## 3. The tool axis (FUN_1800533a0, PORTED for 2 / 3 / 4)

`FUN_1800533a0(tip, t, angle, ref_vec, out)` (mx l.51892-52196), by op +0x1300:
- 0 Lines: FUN_180052810(t) finds the segment of the line table DAT_1800b6068 (0x50-byte rows built by FUN_180043190 / FUN_1800571c0
  from the op's kind 8 line references) and blends its two rows' vectors by the parameter (l.51955-52049: FUN_180052810 l.51957; bit 1 of +0x137a: the
  interpolation with a cross-product frame, l.51958-52046). NOT PORTED.
- 1 Surface: falls to `viewz(Tplane)` here (l.52065); the surface normal comes from FUN_180051f80 / FUN_18004e620 (the
  projection path). NOT PORTED.
- 2 Plane: op +0x1380 / +0x1388 / +0x1390 (l.52056-52060).
- 3 From point: DAT_1800b60c8 - tip; 4 To point: tip - DAT_1800b60e0 (l.52131-52140). The points: FUN_180057ef0 (l.54529 / l.54532) ->
  FUN_180042e60 @180042e60 (mx l.40875-40998): the op's TP record of kind 8 whose +0xe4 = 0 (from) / 1 (to) -> `tp_get_assoc_ent` +
  `tp_calc_pt(ent, rec +0xc8, rec +0xe8..)`; or a kind 0x1b record's stored point (+0x98); then `WCSWorldToViewPoint`. Ported for a
  point entity (its coordinates; tp_calc_pt's other entity kinds NOT DECODED) with WCS = world (all corpus ops). mcam_load.c now reads
  the kind 8 slot as TpRef.ref_idx.
- With |param_3| > tol and a non-4-axis output (l.52063-52128): **param_3 is the offset (not an angle; corrected 2026-12-03, branch
  mx-curve5ax2)**. From / To: dir = ctrl - P (To: P - ctrl), rotated about ref_vec (the tangent) by asin(offset / r) (To: negated) with
  FUN_18000aa40 (Rodrigues, mx l.6288-6318), r = the distance across ref_vec in the view of `find_view_k(ref_vec)`. Exercised by the TO
  POINT ops (offset 0.0625): PORTED in mx_c5_points (c5_axis); on their line records the tip from it is within 1.8e-14 .. 3.3e-13.
- 5 Chains: the nearest point on the chain entities DAT_1800b6058 (FUN_18004f1d0, l.52144-52164), dir = that point - tip. NOT PORTED.
- Then 4-axis (op +0x12f8 = 1): component op +0x1378 set to 0 (MCAssert if > 2), and FUN_180005ca0 (mx l.3219-3244): v / sqrt(x x +
  y y + z z), 0 -> 0.

FUN_18004df90 @18004df90 (mx l.48731-48812) / FUN_180056ae0 (mx l.53730-53886) - **the axis point**: dir = from point - tip / tip - to
point / (the given point - tip) for the other controls; 4-axis zeroing; unit; axis point = tip + unit x len, len = op +0x1370 (< 0.001 ->
dia / 2).

**Checked** (mx_curve5ax_test "axis" / "axpt"): every g 11 record (cut points and the approach / retract links) of the 8 ops with
Plane / From / To control: our axis from the stored tip = the stored +0x58 within 1.0e-15 (bit-exact on 0-15 records per op: the stored
axis is unit(axis point - tip) of the written record - "unit" 75-333 bit-exact per op - so the last bit follows the writer's own
recomputation). Axis point = tip + stored axis x len on all 37 g 11 ops within 5.3e-15 (bit-exact 4-502 per op).

### 3.1 The tip from the curve point (decoded; PORTED as mx_c5_tip, checked on 2 ops, not exact)

- FUN_180051f80 @180051f80 (mx l.51064-51236): the side vector = unit(axis x tangent) (FUN_180005ca0, l.51210-51236); the tangent is
  negated when DAT_1800b60b1 = 0 (l.51148-51155: the entity walked backwards; FUN_180054440 sets DAT_1800b60b1 = 1 for a forward
  entity, l.52779-52791).
- FUN_180058da0 @180058da0 (mx l.55040-55090): the two angles op +0x1348 / +0x1350 (degrees): axis' = unit(cos a axis + sin a side);
  side' = unit(axis' x tangent); axis'' = unit(cos b axis' + sin b tangent).
- FUN_180056400 @180056400 (mx l.53402-53443): tip = curve point + offset x side' + op +0x1358 x axis'' (DAT_1800b0d28 = op +0x1358,
  set at l.44567 for opcode 0x1d, also FUN_180036870 l.33313-33320); axis point = tip + len x axis''.
- The offset: FUN_180054440 l.52599-52606: -(op +0x1340) x op +0x1338 (0 if |+0x1338| <= tol); the multi-pass terms of l.52640-52680
  are left out (one pass in every corpus op).

**Checked** (mx_curve5ax_test "tip", informational): only the 2 To point ops (2017 / X9 copies of one part) qualify (3D curves, no
Surface control, op +0x136c = 0, Tplane = Cplane = top). For each of the 224 cut records, the chain parameter whose tip is closest to
the stored tip:
- with the axis taken at the curve point (FUN_1800533a0 called with the curve point): residual max 0.0516, p95 1.4e-3, 0 records
  within 1e-5. The p95 is the size of the error you get by evaluating the To point axis at the curve point instead of at the
  offset tip.
- with the To point axis taken at the tip itself (a fixed point: axis = unit(tip - to point), tip = mx_c5_tip(axis), iterated):
  162 / 224 records within 1e-5 (straight runs 1e-10 .. 4e-6), p95 3.2e-4, max 0.0517. The rest are the records at entity changes
  (corners) and on the two splines, where the stepping (FUN_180052da0, the bisection of l.52990-53290) and the corner handling
  (FUN_180053dc0 / FUN_18004e620) choose points that are not the closest tip.
- So **how** Mastercam arrives at the axis evaluated at the tip is NOT DECODED: FUN_180051dd0 (l.52841) / FUN_180056ae0 hand the tip
  and the axis point to each other, and the order of those calls was not traced to the end. mx_c5_tip is the decoded formula. The
  fixed-point loop exists only in the test, as a measurement; it is not ported.

## 4. The step (FUN_180052da0, decoded; PORTED in mx_c5_points, section 8)

mx l.51640-51658: op +0x1310 = 0: `R = 1 / curve_curvature(curve, t)` (mccore); flat or curvature <= 1e-6 -> step = op +0x1320; else step
= min(op +0x1320, 2 sqrt(R^2 - (R - op +0x1328)^2)) (the chord of height +0x1328); op +0x1310 = 1: step = op +0x1318. The step is then
walked along a pre-built (t, arc length) list of the curve (`param_2` nodes, 0x40 bytes: t, length, point; l.51660-51860, FUN_180052b90 /
FUN_180052930 interpolate t, FUN_18004c350 / FUN_18004c3e0 insert nodes), in the direction of DAT_1800b60b1. The list's construction
(FUN_18004d520 / FUN_1800562f0 / FUN_180051dd0, mx l.48349 / l.53380 / l.51008): decoded 2026-12-03, section 8.
**Measured** (stored tips, codes 1x / 2x -> 2x / 3x): max spacing = op +0x1320 on the 3D-curve ops without offset (3D CURVES ops 1 / 3,
FROM POINT: 0.1000, CHAINS 0.0249 < 0.025); larger on the projected / offset ops (to 0.16 on SURFACE EDGE ALL, 0.39 on X9 LINES), smaller on
the fixed-step ops (RELATIVE: 0.042 < 0.05, an inside offset of 0.3125): consistent with the step being taken on the drive curve before
the offset / projection - an observation, not a decode.

## 5. Records written (measured on the stored NCI)

- g 11 only (output 4 / 5-axis): codes 12 (pass start, kind 1), 22 (cut), 32 (last cut, kind 2), 42 (approach, rapid -2 or feed when an
  entry arc), 52 (retract). The units digit 2, as Rotary's axial writer, from FUN_1800185d0 (not read). Kind +0x52 is 0 / 1 / 2 as
  formats/mx_rotary4.md 4.1, but 6 ops (SPLIT TRIMMED SURFACE, TOOL AXIS CONTROL SURFACE, 5X_TEST_PIVOT LOCATION, RELATIVE TO DIRECTION;
  2017 + X9) have one record with 0x4000 and one with 0x8000 (its writer NOT DECODED; the codec carries them as stored).
- Links: first approach at clearance + feed plane along the first point's axis (4.1 / 1.1 with clearance 4 / 1), then feed plane 0.1;
  the mirror at the end - but 10 (not 10.1) with clearance 10 (5X_TEST_PIVOT LOCATION) and 4 in RELATIVE TO DIRECTION: the clearance's
  reference NOT DECODED (FUN_180040b70 / FUN_180009020, mx l.39573 / l.5390). ENTRY EXIT / SURFACE EDGE ALL: entry / exit arcs as feed
  4x / 5x records (FUN_180009020's arc branch, NOT DECODED).
- 3-axis output (+0x12f8 = 0): g 0 / 1 records only (FUN_1800195f0 @1800195f0, mx l.14862, NOT PORTED).

## 6. Oracle results (tools/tests/mx_curve5ax_test.sh, 2026-12-03)

The 42 opcode-29 ops of the corpus scan (<scratch> row 5 counted 41 "with NCI": 37 g 11
+ 4 g 0 / 1; LINES (2017) op 1 has no NCI). Per op: regen REFUSED (all), codec = all records (37 / 37), axis MATCH (8 / 8 checkable),
axpt MATCH (37 / 37). Full table: section 6.1 is the script's output (see formats/oracle_results.md "Multiaxis Curve").

| part (2017 / X9) | op | g 11 | ctl | out | axis (max) | axpt (max) |
|---|---|---|---|---|---|---|
| TOOL AXIS CONTROL CHAINS | 1 | 49 / 49 | Chains | 5 | NOT PORTED | MATCH |
| SPLIT TRIMMED SURFACE | 2 | 67 / 67 | Surface | 5 | NOT PORTED | MATCH |
| TOOL AXIS CONTROL FROM POINT | 1 | 335 / 335 | From | 5 | **MATCH 1.0e-15** | MATCH |
| SURFACE EDGE ALL | 1 / 3 | 363 x2 | Surface | 5 / 4 | NOT PORTED | MATCH |
| TOOL AXIS CONTROL PLANE | 1 | 79 / 79 | Plane | 5 | **MATCH 4.4e-16** | MATCH |
| SURFACE EDGE ONE | 1 | 98 / 98 | Surface | 5 | NOT PORTED | MATCH |
| TOOL AXIS CONTROL SURFACE | 1 | 209 / 209 | Surface | 5 | NOT PORTED | MATCH |
| TOOL AXIS CONTROL LINES | 1 | - / 189 | Lines | 5 | NOT PORTED | MATCH |
| TOOL AXIS CONTROL TO POINT | 1 | 230 / 230 | To | 5 | **MATCH 4.4e-16** | MATCH |
| OUTPUT FORMAT | 1 / 3 / 5 | g01 276 / 277 / 277 | Surface | 3 / 4 / 5 | NOT PORTED | MATCH |
| 3D CURVES | 1 / 3 / 5 | 360 / 360 / g01 | Surface | 5 / 4 / 3 | NOT PORTED | MATCH |
| 5X_TEST_PIVOT LOCATION | 2 | 163 / 163 | Surface | 5 | NOT PORTED | MATCH |
| SURFACE EDGE ONE MULTIPLE SURFACES | 1 | 152 / 152 | Surface | 5 | NOT PORTED | MATCH |
| X9 LASER TRIM CUT | 4 | 526 | Surface | 5 | NOT PORTED | MATCH |
| X9 ENTRY EXIT | 1 | 323 | Surface | 5 | NOT PORTED | MATCH |
| X9 FILTER | 1 / 3 | 335 / 161 | From | 5 | **MATCH 4.4e-16** | MATCH |
| X9 RELATIVE TO DIRECTION-1 LINE | 1 / 10 | 108 / 108 | Lines | 5 | NOT PORTED | MATCH |

No op MATCHes as a toolpath: the stepping / tip / gouge / link engines are not ported. "MATCH" above is the tool-axis / axis-point layer,
fed with the stored tips.

## 7. Not done (and why) - see formats/user_decisions.md MC-1..MC-3

- **Regeneration**: the stepping (section 4) is small, but every corpus op goes through the shared FUN_180045ff0 pipeline (gouge checks
  against the op's surfaces / solid with FUN_18001b2e0 / FUN_1800170e0, the links FUN_180040b70 + FUN_180009020, FUN_1800185d0's output;
  closure in mcmultiax ~15k lines) and most through `project_chains_onto_surfs` (mccore) or the surface edges. The smallest candidate:
  TO POINT (2017 + X9: 3D curves, no surfaces, To point control - ported - offset +0x1340 = 1 x 0.0625) and the two X9 RELATIVE TO
  DIRECTION ops (no surfaces, Lines control, fixed step: also the Lines table FUN_180043190 / FUN_1800571c0 / FUN_180058080, ~900 lines);
  both still need the curve's (t, length) list, the offset, FUN_180045ff0's pipeline (its gouge passes find no surfaces there) and the links.
- **Backplot with tool axes / save / reopen**: the stored ops are displayed and backplotted by the mx-display paths (formats/mx_display.md;
  scenes mx_disp_curve, mx_bp_curve*), the refused op stays as stored and is saved as stored (the save's NCI segment copy) - nothing new.
  Checked 2026-12-03 in the app (open, Regenerate, add a line, export, reopen) on FROM POINT 2017, TO POINT 2017 / X9, PLANE X9, RELATIVE
  X9: tools/tests/nci_save_check.py: every section valid (opens clean); mx_curve5ax_test on the exported op = on the original.
- **Gallery item / new op**: stays greyed (cam2d.c cam_type_from_gallery returns 0 for the Multiaxis galleries). Missing: the engine (above)
  and the op dialog / defaults: the Curve parameter pages are in mcui5ax.dll (not imported; the survey's multiaxis UI DLL), the defaults
  record (Mill_*.mcam-defaults op 29) not read.
- NOT DECODED list: +0x12fc = 1; +0x1304 / +0x1360 / +0x137a names (+0x1340 / +0x1348 / +0x1350 / +0x1358: section 3.1); how the From / To axis comes to be taken at the tip (3.1); the 0x12a0..0x1564
  block; FUN_180045ff0's pipeline beyond section 9 (the kind values 0x4000 / 0x8000 and the clearance reference of the first approach: decoded in 9.2).

## 8. The cut points (branch mx-curve5ax2, 2026-12-03): mx_c5_points, a diagnostic

Decoded and ported (viewer/mx_curve5ax_pts.c, test-only: not linked into the app / cam_cli), for a 3D-curve op with Plane / From / To control, one forward chain:
- **The curve**: FUN_1800497f0 (mx l.45340-45402) turns each chain into ONE parametric spline (class 8) with mccore
  `make_spline_from_chain(chain, op +0x1328, 0, 0, ...)` = mcsc_spline (viewer/mcspline_chain.c, oracle spline_chain_oracle.sh); t runs
  over [0, nseg], evaluated with mcs_spline_eval_d (eval_curve / eval_spline). curve_curvature = |d1 x d2| / |d1|^3, flagged at
  |d1| < 1e-6 (mccore dump work/mx/dump/core_c5.c).
- **The node table** FUN_18004d520 (l.48349-48530): t = 0, then t = k / 3 + i - 1 (i = 1 .. nseg, k = 1 .. 3); s = the cumulative chord;
  node = next, prev, t (+0x10), s (+0x18), point (+0x20), corner flag (+0x38). FUN_1800562f0 (l.53380-53401) sets the flags with
  FUN_180053d00 (l.52210-52233): a corner = the angle between the tangents at t -/+ tol in (6, 174) degrees; FUN_18004e870
  (l.48998-49121): at the start / end within tol of a closed curve, the end's tangent before and the start's after.
- **The step** FUN_180052da0 (l.51582-51877, curvature mode op +0x1310 = 0): h as section 4; walk the nodes while the s difference
  < h - tol and no corner; land on the node when |s_node - (s + h)| <= tol (or a corner node); else FUN_180052b90 (l.51522-51581): bisect
  t on [the previous loaded node, the node] until |chord - h| <= tol (20 tries); then FUN_180052930 (l.51429-51521): the midpoint within
  op +0x1328 of the chord, else t1 = t0 + 0.95 (t1 - t0); the new node is inserted with s = s_next - |p_next - p_new|.
- **The point** FUN_180051dd0 (l.51008-51028) = FUN_180051f80 (tangent, axis at the curve point, side = unit(axis x tan)) + FUN_180058da0
  + FUN_180056400 (tip = P + offset side' + tipd axis''); FUN_180056ae0 (l.53730-53886): b6010 = tip, b6018 = tip + unit(dir) len
  (dir = tip - ctrl (To) / ctrl - tip (From) / axis point - tip), b6040 = t. The axis with the offset: section 3 (rotated).
- **Corners** FUN_180053dc0 (l.52234-52318): outside = ((sB - sA) offset) . (tA + tB) < 0; FUN_18004e620 (l.48950-48997): the corner point
  with the bisector as the reference, FUN_180058f10, offset / cos(half angle).
- **Main loop** FUN_180054440 (forward, one chain): the start corner point (closed curve with an offset), the plain start point; per step:
  a plain point, or at an outside corner the points at t -/+ tol, at an inside corner t - tol, the corner point, t + tol (op +0x1366 = 0; != 0: 8.4);
  the end point only when forward of the last kept point; then the start corner point again.
- Refused (err): not 3D curves; control other than Plane / From / To; fixed step (+0x1310 = 1); multi-pass (op +0x1365 / +0x1366: ported,
  8.4; refused until mx-curve5ax3)
  (FUN_180042b60 / the corner variant NOT DECODED); an outside start corner.

### 8.1 Oracle (tools/tests/mx_curve5ax_test.sh "gen", informational)

All 8 Plane / From / To ops run since mx-curve5ax3 (op +0x1365 / +0x1366 ported, 8.4); the 6 besides TO POINT differ from point 0
(op +0x136c != 0: FUN_180045ff0's gouge passes, not ported). Until mx-curve5ax2 only the 2 TO POINT ops (2017 op 1, X9 op 1: one part) ran.
TO POINT: 226 / 226 cut points (= the stored codes 12 / 22 / 32 count). Points 0-6 (the start corner point, the start, the line steps to
t = 1) **bit-exact** (tip <= 4.4e-16). From point 7 (the spline from the NURBS entity, chain link 2 reversed) they differ: tip max 0.0369,
p95 0.0347; axis max 6.6e-3.

### 8.2 Why (measured; settled by 8.4: the drive spline, not FUN_180054440): two gaps

Tools: C5FIT=1 makes the test fit each stored tip to our tip curve (the plain point at t, golden section) and print the residual and
the parameter; C5CASE=file dumps the chain as a CHNS case of tools/spline_chain_cases.py. Measured 2026-12-03 (further experiments with
temporary hooks, not kept, are noted as such).

- **The spline is not the difference.** mccore's own make_spline_from_chain on this chain (tools/peloader --splfit, as
  spline_chain_oracle.sh) = mcsc_spline: all 551 output lines identical. Checked against the decompile, no difference found: the node
  table FUN_18004d520 (class 8 branch l.48486-48527), eval_curve / eval_spline / eval_poly (core_c5.c: floor(t) segment, power basis
  [power][dim], as mcs_spline_eval_d), the bisection FUN_180052b90, FUN_180052930's argument order (l.51809-51818: forward
  DAT_1800b60b1 = 1 passes (current t, new t), as c5_chord; backward, not ported, passes them swapped).
- **Gap 1, the stepping on a straight spline span** (points 7-16). The stored tips lie on our tip curve within 1e-15 (the tip model is
  right there; vs the exact NURBS 1e-10), but at other parameters: point 7 ours t = 1.131673, Mastercam's 1.131723. Mastercam's chord
  from point 6 is 0.100016276042, exactly the value the bisection gives on the 0.5-long line before t = 1 (ours on this span:
  0.099979). Under the decoded code that means a span after t = 1 with speed 0.5 where ours has 0.759. Not reproduced by: other fit /
  system tolerances (1e-5 .. 2e-3); the reversed chain's fit (temporary hook); splitting the NURBS link so that its first piece is
  0.5 long (temporary hook). Open candidates: the chain Mastercam rebuilds (FUN_180048430 l.44793-44810: init_chaining, chain_regen,
  chains_from_db, from the database, not from the TP records as the test does) is not the stored op's; or a stepping detail not seen.
- **Gap 2, the tip / axis on a curved span** (points 17-52). The stored tips are 2e-5 .. 6e-4 off our tip curve at any parameter, and
  the residuals are the same to 3 digits with the forward and the reversed-chain fit (different Hermite pieces, 45 / 43 segments), so
  this looked like the tip / axis model - but 8.4 shows mcmultiax's own FUN_180051dd0 gives our tips bit for bit at the same
  parameter on the same spline, so it is not (the two fits of ours share the error: both are of our chain). A check against the exact NURBS (the curve point at distance |offset| from
  tip - tipd x axis, normal to the stored axis) gives the same 1e-4 there and 1e-10 on the straight span.
- A third candidate for both: the points pass through FUN_180045ff0 before they are written (mx l.43418-43560: FUN_180045e20,
  FUN_180019720, FUN_18001e330, FUN_1800377f0 (4 / 5-axis, op +0x1378), FUN_18003dbf0, FUN_18001ec70, the filter FUN_180044710 /
  FUN_180043f40 (op +0x14d0) when on); the comp-to-tip shift (l.43690-43716) is off here (op +0x11d1 = 1). Whether those passes move
  points is NOT DECODED.
- Done in 8.4 (branch mx-curve5ax3): FUN_180054440's own functions under tools/peloader.

### 8.4 mcmultiax.dll's own cut points (branch mx-curve5ax3, 2026-12-03): the port = the DLL on the same spline

tools/peloader/mcmultiax_c5.c (`peloader mcmultiax.dll --c5 SPLREC OPREC TOL CX CY CZ [OUT]`) maps mcmultiax.dll with mccore /
systypes / mcce and makes FUN_180054440's calls for one forward curve, with mcmultiax's own code: FUN_1800482c0 (the op globals from
cur_op = OP record + 0x68), the CList of FUN_18004bed0, FUN_18004d520 (node table), FUN_1800562f0, then the start point and repeated
FUN_180052da0 (step) + FUN_180051dd0 (tip / axis) + FUN_180056ae0 (store) until its end flag; offset and len as l.52599-52610. The
drive spline is the record our make_spline_from_chain gives (mx_curve5ax_pts.c writes it with C5SPL=file; = mccore's own, 8.2).
Mastercam.dll is not mapped: Planes / views answered by the harness (Top view, the identity; find_view_k: a view with z = the vector),
mfc120 #3095 / #4642 (CPlex) by the harness. Corners (FUN_180053dc0 / FUN_18004e620) are not driven.

Result on TO POINT 2017 (tools/tests/mx_curve5ax_test.sh "dll" line, tools/tests/mx_curve5ax_dll.py): the DLL makes 222 plain points;
**every one of its 222 parameters is one of the port's** (bit-equal t), and 217 points are bit-exact, 3 within 1.4e-17, the last (t2 =
44) differs only because the port's last point there is the start corner point (not driven in the harness). So FUN_180052da0 /
FUN_180052930 / FUN_180052b90 / FUN_180051dd0 / FUN_1800533a0 / FUN_180056ae0 as ported = the DLL; **gaps 1 and 2 are not in
FUN_180054440**. Its point 6 is t = 1.131673177 as ours, not Mastercam's stored 1.131723.

What is left: the spline handed to FUN_180054440 (or a pass after it). FUN_1800497f0 (l.45340-45403) is make_spline_from_chain(chain,
op +0x1328, ...) + get_ent_from_eptr, nothing else, so the difference is the **chain** Mastercam had (FUN_180048430: init_chaining /
chain_regen / chains_from_db, from the database at generation time) - or FUN_180045ff0's passes (8.2, not run: they need the database
and the surfaces). Measured (temporary hook, not kept): splitting link 1 (the reversed NURBS, knot range 0 .. 7.592940657) at
7.592940657 - 5 makes the fit's first step 0.5 (= 0.1 x 5) and the stored point 7 then matches (first difference at point 8, tip max
0.0326 instead of 0.0369); capping the fit step at 0.5 everywhere does not (227 points, max 0.0985). 2.592940657 is no knot: it
lies inside the NURBS's straight part (x = 3.57, y = -(t - 0.09997), knots 0.586 .. 3.241, at (3.57, -2.49297, 0)), no geometric feature; why
Mastercam's chain would have a piece 5.0 long there is NOT DECODED (one guess, unverified: the NURBS was edited after the op was
generated). Gap 2's tips need the same unknown spline.

op +0x1365 / +0x1366 (item 3): every +0x1365 use calls FUN_180042b60 (l.40768) = drw_3d_line(tip, axis point): drawing only, no
effect on the points; +0x1366 (DAT_1800a8fc1) leaves out the t -/+ tol points of an inside corner (l.53002 / l.53022), the plain start
point after a start corner point (l.52901) and then the end point (l.53120, with the cut-back of l.53135-53145 when the last plain
point did not go forward). Both ported in mx_c5_points; the 6 ops refused by them now generate (FROM POINT x2, PLANE x2, FILTER op 1 / 3;
all DIFF from point 0: all 6 have op +0x136c != 0, FUN_180045ff0's gouge passes, and FILTER op 3 the filter too - 332 points, 158
stored; section 8.3).

### 8.3 Not ported (so Regenerate stays refused, MC-3)

FUN_180045ff0's output (the comp-to-tip shift l.43690-43716, codes 12 / 22 / 32, flags, feed), the links (FUN_180040b70 l.39573-40415 /
FUN_180009020 l.5390-6201: the 42 / 52 approach and retract along the axis at clearance + feed plane), the gouge checks, the 3-axis
output. The MC-3 rule (lift the refusal only when every sample op of a tool-axis kind matches at tolerance) is not met by any kind.

## 9. The pipeline FUN_180045ff0 for one pass without surfaces (branch mx-pipeline, 2026-12-06; user decision MC-1 (a))

### 9.1 The DLL end to end under peloader (`--c5full`)

`peloader mcmultiax.dll --c5full SPLREC OPREC TOL CX CY CZ [OUT]` (tools/peloader/mcmultiax_c5.c) runs mcmultiax's own FUN_180054440
(l.52398-53380) for the TO POINT op's spline (the record of 8.4), which calls FUN_180045ff0 (l.43264-43770) itself. The harness gives
tp_get_all the op record and one empty TP record, `surf_sel_bits` / `surf_sel_bits_c5` count 0 surfaces (so no gouge pass runs),
FUN_180042e60 the control point, display calls (cleartextall, drw_3d_line, repaint, ...) are no-ops, Mastercam.dll's planes the
identity (Top). init_feedrate / plunge_rate are set to op +0x310 / +0x318 as mccore make_tool_shape (@180312050, in_assoc_mode branch:
the tool block op +0x2e0, l.166-167 of its decompile) does; FUN_18004d1e0(1, 1) allocates the curve arrays as FUN_180054440's caller.
Printed: `PIPE` + `IN tip axp` (FUN_180045ff0's input, hooked at its entry and then run), every `wr_five_axis` call as
`REC code kind feed tip axp u` (%a). gdb: FUN_180045ff0's param_7..13 = 1,0,0,1,1,1,1; FUN_180040b70's param_5..11 = 1,0,0,1,1,1,1,
param_12 = 0.

Result on TO POINT 2017: 230 records - 42 42 12 22 x 224 32 52 52, the same count / codes / feeds as the stored NCI.

### 9.2 What the pipeline does on this branch (decoded; ported in viewer/mx_curve5ax_pipe.c, `mx_c5_pipe`)

1. **FUN_180045e20** (l.43181-43261): one record per point, code 12 first, 22, 32 at the segment end (the last point); a tip
   `pt_equal` (|d| < tol per axis) to the previous kept one is left out unless the segment end or a 12 is pending. FUN_180018370
   (l.14130-14208): tip and axis point snapped in place by FUN_18001ede0 (|c| < tol -> 0), feed = init_feedrate, kind 0, u =
   (axp - tip) / sqrt(x x + y y + z z).
2. **FUN_180019720(list, pts, 5, 0)** (l.14905-15134) with FUN_18001feb0 (l.19527: opcode 0x1d -> op +0x1328): a record whose tip and
   axis point are both closer than op +0x1328 to the previous kept one is removed (a 3x after a 2x / 1x first gives that one its code
   and kind; a 1x is kept). A lone / repeated 1x (l.14945-14983) is refused in the port (not reached on one pass).
3. **FUN_1800377f0(list, out == 2, op +0x1378, NULL, n, 0, 1)** (l.43428) -> FUN_180037c80 per record (l.34094) with param_4 = 1 and,
   for opcode 0x1d (l.34033-34043), param_9 = op +0x13e0, param_10 = param_11 = 0: v = axp - tip, n = v / sqrt(y y + x x + z z)
   (l.34506-34517), n again through FUN_180005ca0 (l.34985), axp = |axp - tip| x n + tip (l.34996-35021). Tip and u unchanged. This is
   the 1-ulp axis-point difference between the DLL's records and a plain unit(axp - tip).
4. FUN_1800446b0, FUN_18003dbf0 / FUN_18003dba0 (WCS = world here), FUN_18001ec70, FUN_1800442f0 -> FUN_1800404b0 (returns: op +0x14a8 =
   0, l.39309-39322), FUN_180043bd0 (codes where the output flag changes; all on here): no change to the records on this branch.
5. **FUN_180040b70** (l.39577-40413) with op +0x888 = 0 (the old-style links; op +0x888 != 0 -> FUN_180009020): clearance op +0x108
   (on: op +0x111), retract op +0x118 (on: op +0x121), feed plane fp op +0x128; copies by FUN_18001f140 (before, l.19005-19060) /
   FUN_18001e020 (after, l.18233-18291): mode 1 along unit(u), mode 2 along unit(axp - tip); code, feed -2 (rapid), kind 0.
   - First 1x record c1 (l.39801-39893), link code 1x + 30: |fp| > tol: p2 = copy before c1 at fp along u (l.39829), then before p2 a
     copy at **clearance - fp** (l.39845) or retract - fp (l.39839) along axp - tip; neither on: a copy after p2 at 0 (l.39835).
     |fp| <= tol: clearance (l.39811) then retract (l.39819) copies, p2 = the last (or c1). p2 kind |= **0x4000** (l.39856); c1 kind
     |= 1 (l.39877), c1 feed = op +0x318 when a link was added (l.39879).
   - Last 3x record c3 (l.39897-40033), link code 3x + 20: kind = 2 (l.39918); with op +0x141 set (l.39941-39943): |fp| > 0 -> copy
     after c3 at fp along u (l.39947); then a copy after it at clearance - fp (l.39963) or retract - fp (l.39959); the record after c3
     (c3 when fp = 0) kind |= **0x8000** (l.40032).
   - adjust2safezone returns with the safety zone off (GetSafetyZone, op +0x14e8 = 0: l.28880-28884); checkrefpt returns with the
     reference points off (op +0x150 / +0x292: l.29118-29128); FUN_180021f50 (rapids around the zone) adds nothing.
6. FUN_1800185d0 / FUN_18001ed40: every record with output on written in order (wr_five_axis).

So on this branch the clearance record is at **clearance** (4.0) along the axis from the tip (fp along u, then clearance - fp), the
feed-plane records carry kind 0x4000 / 0x8000, and the first cut record has the plunge feed.

### 9.3 Check (tools/tests/mx_curve5ax_test.sh "pipe")

The port on the DLL's own input (`mx_curve5ax_test --pipe OPREC DLLOUT PORTOUT`) against the DLL's records, every field bit for bit:

| op variant (TO POINT 2017 + fields) | DLL records | port |
|---|---|---|
| as stored (clr 4 on, retr 0.25 on, fp 0.1, +0x141 1) | 230 | bit-exact |
| clearance off (+0x111 0) | 230 | bit-exact |
| clearance off, retract 1.75 | 230 | bit-exact |
| clearance and retract off | 229 | bit-exact |
| fp 0 | 229 | bit-exact |
| fp 0, clearance and retract off | 226 | bit-exact |
| fp 0.5 | 230 | bit-exact |
| op +0x141 = 0 | 230 | refused (NOT DECODED) |

(Also checked by hand, not in the script: clearance 2.5, fp 0 with only clearance / only retract, fp 3e-5 (between 0 and tol), fp -0.2:
bit-exact.) The port's own points (mx_c5_points) through the port's pipeline against the DLL end to end: 230 / 230 records, 227
bit-exact, the rest within 1.6e-17.

### 9.4 TO POINT end to end against the stored NCI (2017 op 1 and X9 op 1: the stored NCI is the same bytes)

Port = DLL (9.3). Against the stored records: 230 / 230 records, codes and feeds equal on all 230; kinds differ on 2 (the DLL's
0x4000 / 0x8000 feed-plane records, stored 0); **link tips: the clearance records differ by 0.1** (DLL / port at 4.0 from the tip,
stored at 4.1 = clearance + feed plane); **cut tips max 0.0369** (from cut point 7: the drive spline, 8.2 / 8.4). So the TO POINT op
does not regenerate at tolerance from Mastercam 2017's code: the stored NCI was not written by this code path (the link survey over
the corpus: ops with op +0x888 / +0x1418 flags show clearance alone, e.g. 5X_TEST 10.0, RELATIVE 4.0; most others clearance + feed
plane - which Mastercam version / path wrote them is NOT DECODED). Regenerate stays refused (MC-3); PENDING MC-4.

### 9.5 Not done

op +0x141 = 0 (the retract branch l.39974-40033 makes 2 records the port does not explain yet); the new-style links FUN_180009020 (op
+0x888); the closed-curve lead FUN_1800404b0 (op +0x14a8); the safety zone / reference points; the surface gouge passes (op +0x136c,
surfaces); FUN_1800439f0 (op +0x1398 / +0x13b0 / +0x13c8); FUN_180043f40 (op +0x14d0); FUN_180044710 (op +0x13e9); the second output
list (op +0x1374); 4-axis (FUN_180037c80's other branches, op +0x13e0 limits FUN_18003ba90) and 3-axis output (FUN_1800195f0); the
comp-to-tip shift (op +0x11d1 = 0, l.43690-43716); multi-pass / several chains. mx_c5_pipe refuses each with the field.

## 10. Regenerate of a stored Curve op (user decision MC-4 (b), 2026-12-06; branch mx-pipeline)

The user chose to regenerate with Mastercam 2017's code output (= mcmultiax.dll's, sections 8.4 / 9), accepting the differences from
the stored NCI. viewer/mx_curve5ax_regen.c:

- **What runs**: the op's chain (its one role-0 chain, TP kind 7 references) -> mx_c5_points (FUN_180054440's points, 8) with the To
  point (TP kind 8 slot 1, a point entity) -> mx_c5_pipe (FUN_180045ff0's records and links, 9) -> the g 11 records (bnci_wr_5ax's layout,
  mx_rotary4.c mx_r4_encode; the stored kind = wr_five_axis's rule mx_r4_kind) replace the stored g 11 records of the op's NCI section in
  place, in order; the -2 / 1011..1029 / 20001 / -3 records stay as stored; +0x10 / +0x14 = the file position / byte count continuing
  the stored first g 11 record's (bnci_write_to_disk). The section is put in place as a Probe op's regeneration does (mcam_op_set_nci,
  Op.nci_regen; the save writes it, mcam_saveops.c; the record's NCI-edited / dirty bytes left as they are).
- **Where**: the app's Regenerate (core_ui cui_dirty.c regen_prep / regen_finish, as the Probe op) and `cam_cli PART fileop ID`
  (`--recs F` the records as wr_five_axis receives them, `--moves-full F`, `--nci F`, `--post F`, `--mcam F`). Editing the op's
  parameters stays refused (cam_fileop.c: no CamOp; the Curve dialog / defaults NOT DECODED, MC-2: the gallery item stays greyed).
- **Refused with the reason** (the stored NCI stays): any tool-axis control but To point (Plane / From point were never checked end to
  end); surfaces / solids on the op (TP kind 4); more than one chain; no point entity for the To point; a tool changed here (Op.stale);
  a 2018 part; a metric part; mx_c5_points' refusals (curve types, fixed step, multi-pass, an outside start corner); mx_c5_pipe's (9.5:
  op +0x141 = 0, +0x888 new-style links, +0x14a8 closed lead, +0x14e8 safety zone, +0x150 / +0x292 reference points, +0x136c surfaces,
  +0x1398 / +0x13b0 / +0x13c8, +0x13e0, +0x13e9, +0x14d0, +0x1374 second list, 4- / 3-axis output, +0x11d1 = 0 comp-to-tip); a g 11
  count different from the stored one, a g 11 record of another size or other records between them (the section's other records for
  that: NOT DECODED).
- **Post**: none - there is no 4 / 5-axis post (decision M-3): nc_post refuses the op ("operation 1 is a multiaxis operation (5-axis
  moves): there is no 4 / 5-axis post (decision M-3)"), stored or regenerated, so nothing is posted from either NCI.

### 10.1 Corpus ops that regenerate (tools/tests/mx_curve5ax_test.sh "regen")

Of the 42 corpus Curve ops, exactly 2: **CURVE 5 AXIS TOOL AXIS CONTROL TO POINT.mcam op 1 (2017)** and **CURVE 5 AXIS TOOL AXIS
CONTROL TO POINT.mcx-9 op 1 (X9)**; the other 40 are refused with their reason. Both against their stored NCI (the same bytes in both
files): 230 / 230 records, codes and feeds equal on all 230; 10 records bit-exact; kinds differ on 2 (the feed-plane records 0x4000 /
0x8000, stored 0); the clearance records 0.1 apart along the axis (2017 code 4.0 from the tip, stored 4.1; per coordinate max 0.0738);
cut tips per coordinate max 0.0369 / axis points 0.0416 from cut point 7 (the drive spline, 8.2). The regenerated records = the DLL's
(peloader --c5full) on 227 / 230 bit-exact, the rest within 5.6e-17. Saved (cam_cli --mcam or the app's Regenerate + export, identical
files) and reopened: the section reads back bit-exact (codec 230 / 230), tools/tests/nci_save_check.py: opens clean.
