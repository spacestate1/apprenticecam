# Lathe NCI records and the start / end-of-operation moves (decode, 2026-11-24)

Status: DECODED from code, no oracle on this machine (no Thread / lathe Drill op with stored NCI is mounted; formats/lathe_thread_drill.md).
Labels: **[D]** read in the decompile, **[U]** by use (a field's meaning inferred from where its value comes from), **[N]** not decoded.
Sources: mccore.dll (Ghidra project `~/mastercam-re/ghidra_core`, project name `mccore`), mcmachinedef.dll (project `ghidra_mdef`, name `mdef`),
decomp/mclathe_all.c. Re-dump (mccore): `analyzeHeadless ~/mastercam-re/ghidra_core mccore -process mccore.dll -noanalysis -readOnly
-scriptPath tools/ghidra_scripts -postScript DumpDecomp.java OUT.c '^bnci_wr_l(200|201|81|82|4|1002|...)$' 60 0` (the project name is `mccore`, not `ghidra_core`;
`bnci_wr_larc` / `bnci_wr_llin` are not labelled: `DecompAt.java OUT 180094cc0 180094f60`). Nothing Mastercam-made is in this file: names, addresses, rules.

Conventions: record offsets are in the 0x370-byte record buffer every writer `memset`s (`bnci_write_to_disk` writes `bnci_bytes(gcode) - 2` bytes after a u16 length,
formats/nci_writer.md section 2; byte counts below are `nciw_bytes` of viewer/nci_write.c = `bnci_bytes 0x18003a800`). All writers below start with
`*ok = 0; if ((GetProdEnableBits() & 6) == 0) { write }` (nothing is written when product bits 2 / 4 are set; by use those are the non-lathe products) [D].
`p_2d` in the lathe engines = (x, y) with **x = lathe Z, y = lathe X** (the contour frame; formats/lathe.md 5.3 / 6.5). "cur_op" = the global `_cur_op` (op id).

## 1 Coordinates: contour p_2d -> NCI X / Y / Z, radius or diameter

### 1.1 `XY_to_lathe(p_2d, op_view A, op_view B, p_3d &out, bool)` is in **mcmachinedef.dll** `0x1800ee0e0` (not mccore) [D]
Called everywhere as `XY_to_lathe(pt, op+0x6d0, op+0x570, out, false)`: A = the op's view / WCS record (view id at +0x2 = op+0x6d2, origin at +0x50 = op+0x720),
B = the tool plane record (view id op+0x572, origin op+0x5c0). The (x, y) point is lifted to 3D at z = the view-A z of A's own origin (the decompile shows the dead
`world_to_view(A.origin)` supplying z), then `wcs_to_lathe 0x1800ee4d0` (flag false):
`out = world_to_view( view_to_world(p, A.view) - B.origin_pt , B.view )` with `view_to_world(p, A.view)` first moved by +A.origin (`lathe_to_wcs 0x1800ee270` is the inverse:
`view_to_world(p, A.view) + A.origin`, then minus B... as listed there). Written out: world = R_A^T p + A.origin; out = R_B (world - B.origin).
Family (same dll): `world_to_lathe 0x1800ee560` (world - view.origin -> view), `wcsX_to_latheZ 0x1800ee450` (input (v, 0, 0)), `wcsY_to_latheX 0x1800ee490` (input (0, v, 0)): both return **out.z / out.x
respectively** (`wcsX_to_latheZ` returns the 3rd component, `wcsY_to_latheX` the 1st), `latheX_to_wcsY 0x1800ee1c0` (input (v,0,0), returns the 2nd component), `latheZ_to_wcsX 0x1800ee200`
(input (0,0,v), returns the 1st). With the measured tool plane rows (0,1,0) (0,0,1) (1,0,0) (formats/lathe.md 6.5) that is NCI (X, Y, Z) = (y_w, 0, x_w) [D formula, plane values from the corpus].
**No factor 2 anywhere in this chain.**

### 1.2 Radius or diameter
- **NCI X is the radius** [D: no scaling in `XY_to_lathe` / `wcs_to_lathe`; the writers below store `XY_to_lathe`'s output unchanged; U: matches the measured millturn op 1, X = 0.9365 for stock diameter 1.673].
- Diameter is a display / entry mode: `LatheXIsDiameter 0x18001a190` (mccore) = `CoordDisp() == 2`; `CCNCMachine::CoordDisp 0x18007f260` (mcmachinedef) = a short at machine params +0x1264
  (0 = X, 1 = (R, per `LatheXIsRadius` / `LatheXIsX` exports), 2 = diameter). The only conversion seen is the inverse direction for input:
  `CCNCMachine::NCXZToWldXYZ 0x180080200` (X, Z entered in the machine's display convention -> world): `if (CoordDisp == 2) X *= 0.5`, assert for values outside 0..2.
  Backplot notes (formats/backplot.md): the NCI manager page shows lathe X x2 when `LatheXIsDiameter`. So the **post** (or the display) doubles X, the file holds the radius [U; the post side NOT read here].
- `bnci_wr_l4`'s constant-surface-speed dwell uses the point's X as a radius (circumference 2 pi r, see 2.6) [D formula; which caller value is passed: see 2.6].

## 2 Record layouts (mccore exports; all `[D]` unless marked)
Common: `+0` i16 gcode, `+4` i32 op id, `+0xc` u8 = 1 (lathe flag; the mill versions write `FUN_18007bc90(opcode)` or 0), `+8` i32 only where listed.
`lwr_sof` etc. write ids 1000 .. in the same numbering as mill (1011 = 0x3f3 ...), see 3.

### 2.1 Motion
**`bnci_wr_llin 0x180094fb0` (gcode 0 rapid, 1 feed)**, record 0x4a bytes (same as mill 0 / 1):
| off | type | value |
|---|---|---|
| +0 | i16 | gcode argument (callers pass only 0 or 1: `gr_lin_move` passes `gcode & 0xffff`; `wr_lin_move` maps its gcodes 0 / -1 / -3 / -4 to 0, others to 1) |
| +4 | i32 | cur_op |
| +0x18 | i16 | cutter comp argument (`gr_lin_move`'s `param_5`, the raw argument, not the one zeroed for non-control comp) |
| +0x20 / +0x28 / +0x30 | f64 x 3 | **X, Y, Z = `XY_to_lathe(p)`** (Y is 0 for a plain XZ lathe) |
| +0x38 | f64 | feed (rapid moves: `RapidFeedrate(op)` when gcode 0 and feed 0; negative feed = per rev, as the op's op+0x310) |
| +0x40 | i16 | flag word argument (`*param_6`, cleared to 0 after the write). Values seen at call sites: 0x200 rapid path points (`add_rapid_pts`), 0x400 clearance / home path (`SendLToolHome`, home moves), 0x800 / 0x1000 home-position points (`WriteHomePosPts`; 0x1000 = point at the home position), and 1 / 2 (second / last entry record, formats/lathe.md 6.5) [D values, meaning U] |
`gr_lin_move 0x1800bf810` writes it only when |each of the 3 coordinates| <= 1e9 (else assert 0x987) and after `update_boundaries_linear`; then `prev_nc_pt := p`, fmt+0x2930 := fmt+0x292e, **fmt+0x292e := (gcode != 0)** (0 = last record was rapid, 1 = feed). If fmt+0x292e == 0x3ea (tool change just written) `add_rapid_to_tool_change` runs first (4.3).

**`bnci_wr_larc 0x180094ce0`**, record 0x62 bytes (mill arc layout without the +0x48 copy of the end z):
| off | type | value |
|---|---|---|
| +0 | i16 | 2 = CW, 3 = CCW (`wr_arc_move`: `3 - (cw != 0)` then flipped to 2 when the transformed arc's z-component test `(puVar10[5]) <= 0` fails, see 2.1a) |
| +4 / +0xc | | cur_op / 1 |
| +0x18 | i32 | **2** (constant, the plane code; mill: caller value 0 XY / 1 XZ / 2 YZ per backplot.md) |
| +0x1a | i16 | cutter comp argument |
| +0x20 / +0x28 / +0x30 | f64 x 3 | end point, caller's p_3d |
| +0x38 / +0x40 | f64 x 2 | centre, caller's p_2d (**absolute**, not relative to the start) |
| +0x50 | f64 | feed |
| +0x58 | i16 | flag word (cleared after the write) |
| +0x48 | f64 | **not written** by the lathe writer (the mill `bnci_wr_arc` writes the end z here too) |
`CLNciFmt::wr_arc_move 0x1800c1910` builds the arguments: end = `XY_to_lathe(end)`, then **p_3d = (X, Z, -Y)** i.e. (out.x, out.z, out.y with the sign bit flipped) and centre p_2d =
(out.x, out.z) of `XY_to_lathe(centre)` [D; decompiler stack order x = local_260, y = local_258, z = local_250; the permutation is identical for end and centre]. So for the plain lathe plane an arc record carries
**+0x20 = X (radius), +0x28 = Z, +0x30 = -0.0 (negated Y), centre +0x38 = X, +0x40 = Z**, plane code 2, while a line carries (X, 0, Z). [U: why the lathe arc is stored as (X, Z) with plane 2:
the arc lies in the tool plane's XZ; the record layout is consumed by the post as a plane-2 arc; not verified against an oracle.]
2.1a Direction: `uVar12 = 3 - (param_6 != 0)` where `param_6` is the caller's `cw` flag (so cw != 0 -> 2); then `matrix_33 R = (arc frame from arc_2d_to_3d) x (rows of the op's view A: op+0x6d8 ..)`;
if the resulting `R[5] <= 0` (a z-flip of the frame) the direction is swapped (`if R[5] <= 0 and R[5] != 0: uVar12 = (uVar12 != 2) ? 2 : 3` as read: it becomes 2 when it was not 2... exact text: `bVar13 = uVar12 != 2; uVar12 = 3; if (bVar13) uVar12 = 2;`, i.e. **R[5] < 0 -> code 2 unless it already was 2, in which case 3**).
For an arc in the plain lathe XZ plane (R[5] > 0): code 3 for `cw == 0` else 2 [D]; the swap only for a mirrored view.
`wr_arc_move` also: `constr_ns_arc` / `constr_arc_new(prev_nc_pt, end, centre, cw, nc_tol)` -> radius r, sweep a; sweep +-2 pi -> 0 (full circle written as sweep 0 for the test); `|r * a| < tol` -> nothing written (ok = 1);
`add_rapid_from_prev_pt(prev, end)` first (4.1); feed from `feedrate_from_surface_finish` when fmt+0x2943; `|r * a| < min_arc_length` -> a line `gr_lin_move(1, end)` instead;
`SetCutoffState(3 - cw)`, tool-shift / comp (`ApplyToolShiftToArcMove` when op+0x568 == 1, comp argument kept only then), then `bnci_wr_larc`, `prev_nc_pt := end`, fmt+0x2930 := fmt+0x292e, **fmt+0x292e := (code != 2) + 2** (2 for CW, 3 for CCW).

### 2.2 Tool change / speed
**`bnci_wr_l1002 0x180092d60(op, machine, p_3d pos, double speed, short dir, ok)`**, gcode 1002 (0x3ea), 0x92 bytes:
| off | type | value |
|---|---|---|
| +4 | i32 | op id (op+0) |
| +0x18 / +0x1c / +0x20 | i32 x 3 | op+0xf8 / +0xfc / +0x100 (NC-name numbers: same trio the mill 1002 writes at +0x18) |
| +0x24 | i32 | op+0x2e0 (tool number) |
| +0x28 | i32 | op+0x30c (tool offset number) |
| +0x30 | f64 | max spindle rpm op+0x548 (**5000.0 when op+0x548 < 1**) |
| +0x38 | i16 | op+0x4b8 (the tool record's tool number short) |
| +0x40 | i32 | `(int) speed` (speed from `code_ss`, 2.7; negative for CSS) |
| +0x48 | f64 | op+0x310 (feed) |
| +0x50 | i16 | op+0x330 |
| +0x58 / +0x60 / +0x68 | f64 x 3 | first position (the argument `pos`, see 4.2) |
| +0x70 / +0x78 / +0x80 | f64 x 3 | home position in NCI coordinates `CLNciFmt::get_lhome_pos_nci 0x1800bf4d0` (4.4) |
| +0x88 | i16 | spindle direction argument (-1 / 0 / +1 from `code_ss`) |
(`add_rapid_to_tool_change` rewrites +0x58.. of this record, 4.3.)

**`bnci_wr_l4 0x180094820(double dwell, double speed, short dir, double radius, ok)`**, gcode 4, 0x32 bytes; +4 cur_op, +0xc 1:
- `+0x18` f64 = **time in seconds**: dwell >= 0: dwell as given. dwell < 0 (revolutions): 0 when |speed| < tol; speed <= 0 (CSS) inch: `radius * 31.41592653589793 * dwell / speed`,
  metric: `radius * 0.37699111843077515 * dwell / speed` (= 10 pi r / v in ft/min; 0.12 pi r / v in m/min); speed > 0 (rpm): `dwell * -60 / speed`.
- `+0x20` f64 = speed argument, `+0x28` i16 = direction argument. `wr_dwell_ss 0x1800c1f40(dwell, short rev_flag, long rpm, char css, double radius, ok)` = `code_ss` (2.7), `rev_flag == 1` -> dwell := -|dwell|, `bnci_wr_l4`,
  then (when fmt+0x292e != 0x3ea) fmt+0x2930 := fmt+0x292e, **fmt+0x292e := 4**.
  Callers pass `radius` = param_5 (the groove / cutoff dwell code: formats/lathe_groove_cutoff.md; whether it is |X| of the current point: not traced here [N]).

**`code_ss 0x1800bf030(long rpm, char css, double &ss, short &dir)`** [D]: rpm == 0x7fffffff -> repeat the remembered values (fmt+0x2920 double, +0x2928 short); else ss = |rpm|, negated when `css != 0` (op+0x32d: constant surface speed
= **negative speed in NCI**); dir = -1 / 0 / +1 by the sign of rpm; both remembered.

### 2.3 Thread cycle: `bnci_wr_l200 0x1800943b0` + `bnci_wr_l201 0x180094520` (argument lists: formats/lathe_thread_drill.md 1.6)
**200** (0xc8), 0x52 bytes; +4 = **cur_op** (global, not an argument), +0xc = 1:
| off | type | arg (name from the caller `wr_thread_cycle`) |
|---|---|---|
| +0x18 | i16 | a1: spring cuts (op+0x1298) |
| +0x20 | f64 | a2: spring stock (op+0x1290) |
| +0x28 | f64 | a3: pulloff (op+0x1280) |
| +0x30 | i16 | a4: starts (negated when multi-start with op+0x12b9 == 0; 1 when single) |
| +0x38 | f64 | a5: clearance (op+0x1268) |
| +0x40 | f64 | a6: lead-in angle, radians (op+0x12b0 x 0.017453) |
| +0x48 | i16 | a7: equal-depth flag (char sign-extended to short, op+0x12aa) |
| +0x4a | i16 | a8: number of cuts (op+0x...) |
**201** (0xc9), 0x7a bytes; +4 cur_op, +0xc 1:
| off | type | arg |
|---|---|---|
| +0x18 / +0x20 / +0x28 / +0x30 | f64 x 4 | a, b, c, d (the view-transformed thread end coordinates: Z start, Z end, radius at start, radius at end, as picked in lathe_thread_drill.md 1.6) |
| +0x38 | f64 | lead (op+0x11d0) |
| +0x40 | f64 | first cut |
| +0x48 | f64 | last cut (op+0x1248) |
| +0x50 | f64 | accel |
| +0x58 | f64 | a1, radians |
| +0x60 | f64 | a2, radians |
| +0x68 | i16 | NC output type (op+0x1238) |
| +0x6a | i8 | face flag (stored as a byte at +0x6a; the next byte is 0) |
| +0x70 | f64 | e (the C point's radius coordinate) |
Both records are written back to back (200 then 201) after the G0 to the thread start. Unit / sign: the values are written as given by the caller, no conversion in the writers (the caller's units: op values in the part's units, angles already in radians). 200 and 201 write **no op id from an argument and no tool info**. The field *names* for a..e are the argument order of `l201`; their geometric roles are U (lathe_thread_drill.md 1.6).

### 2.4 Drill cycle: `bnci_wr_l82 0x180094ba0` then `bnci_wr_l81 0x1800949c0` (this order, `wr_ldrill_cycle`)
**82** (0x52), 0xba bytes: +4 = ent+0x68 (op id), **+8 = ent+0x34**, +0xc = 1; +0x18 .. +0x68 = **10 doubles copied from `ent+0x1280` (= op+0x1218 ..)**, **but only when ent[0x12d0] (= op+0x1268, a flag byte directly after the 10 doubles) != 0; otherwise the ten doubles are 0**.
(The mill `bnci_wr_82` copies the ten doubles always and writes +0xc = 0.) Meaning of the 10 doubles (the custom drill cycle's parameters): [N].
**81** (0x51), 0xb2 bytes:
| off | type | value |
|---|---|---|
| +4 | i32 | ent+0x68 (op id) |
| +0x18 | i16 | ent+0x1228 (= op+0x11c0, the drill cycle index) |
| +0x20 / +0x28 / +0x30 | f64 x 3 | first point: **(p2.y, 0, p2.x)** of the argument `(depth, X)`: **(X, 0, depth Z)** (arguments are already lathe coordinates, no `XY_to_lathe`) |
| +0x38 | f64 | ent+0x1250 (= op+0x11e8, dwell). (mill: argument override) |
| +0x40 | f64 | ent+0x378 (= op+0x310, feed). (mill: argument override unless <= tol) |
| +0x48 / +0x50 / +0x58 / +0x60 | f64 x 4 | ent+0x1230 / 0x1238 / 0x1240 / 0x1248 (= op+0x11c8 first peck, +0x11d0 subsequent peck, +0x11d8 peck clearance, +0x11e0 chip-break retract) |
| +0x68 | f64 | argument `A` (the lathe Z of the clearance plane Zc, with the sign rule of lathe_thread_drill.md 2.3) |
| +0x70 | f64 | argument `R` (feed plane Zr, same sign rule) |
| +0x78 | f64 | 0 (mill: third argument minus the reference) |
| +0x80 | f64 | ent+0x1258 (= op+0x11f0, shift) |
| +0x88 / +0x90 / +0x98 | f64 x 3 | second point: **(p3.y, 0, p3.x)** of the argument `(Zc, X)`: **(X, 0, Zc)** |
| +0xa0 / +0xa4 | i16 / i16 | 0 / 0 (mill: 0x4001 or'ed with the caller flag at +0xa0; extra argument at +0xa8) |
Note +0xc and the zeros: the lathe 81 is the mill record with the lathe's fixed fields; its `A` / `R` are **not** reduced by a reference (mill: `param - param_8`).
`wr_ldrill_cycle`'s call: `l81(ent, (depth, X), (Zc, X), A, R)` with p_2d = (lathe Z, lathe X) here (the p_2d passed in is in lathe coordinates, **x = Z, y = X** as everywhere); A and R:
`|Zc|` / `|Zr|`, sign bit flipped when `(v - param_3.y) * (v - depth) <= -1e-12` (only when `GetProdEnableBits() bit 8` is clear) [D; param_3 = (X, Z_hole): param_3.y is the hole's Z].
Both records sit before the post's own canned-cycle generation; the cycle expansion is the post's (as for mill).

### 2.5 Smaller records written by the start-of-op chain (same gcode numbers as mill; lathe variants in mccore)
| gcode | export | content (record offsets) [D] |
|---|---|---|
| 1003 (0x3eb) | `bnci_wr_l1003 0x180092f40` | +4 op id, +0xc 1, +0x18 = `get_lhome_pos_nci` (home point, 3 doubles); 0x32 bytes (not used by `lwr_sof`) |
| 1005 (0x3ed) | `bnci_wr_l1005 0x180093050(op, gcode, text, ok)` | one record per text line (split at CR / LF, empty lines skipped, > 0x2ee chars aborts): +0 gcode argument, +4 op id, +0xc 1, text at +0x18 (0x2ef bytes); 0x309 bytes |
| 1008 (0x3f0) | `bnci_wr_l1008 0x1800931f0` | +4 op id, +0xc 1, text at +0x18 (copied with `_mbsnbcpy_s(.., 0x79, text, 0x2ee)`: 120 chars); 0x93 bytes (operation comment) |
| 1011 (0x3f3) | `bnci_wr_l1011 0x180093300` | +4 / +8 op id, +0xc 1, +0x18 .. +0x68 = op+0x7b0 .. (10 doubles) when op[0x780] else `CMiscInit::InitToPostText(opcode)` reals |
| 1012 (0x3f4) | `bnci_wr_l1012 0x180093490` | same pattern, +0x18 .. = op+0x784 .. ints / `InitToPostText` ints |
| 1013 (0x3f5) | `bnci_wr_l1013 0x180093600` | +0x18 `cc_control_gcode(op+0x568)`, +0x20 f64 op+0x4c0, +0x32 i16 view op+0x572, +0x38 `world_to_view(op+0x5c0, view op+0x572)`, +0x50 `FUN_1800a1ea0(opcode)`, +0x52 string op+0x336 ("" -> the empty default), +0x158 op id. **Differs from the mill 1013** (mill: +0x20 op+0x2e8 16 bytes, +0x30 tip comp, ...). [Note: the opcode temporarily put into op+4 by `lwr_sof_opcode`, 3.2] |
| 1014 (0x3f6) | `bnci_wr_l1014 0x1800937a0` | +4 / +8 op id, +0x18 .. +0x58 = the 9 doubles of view `mcViews[op+0x572]` (+8 .. +0x48 of the view record) |
| 1016 (0x3f8) | `bnci_wr_l1016 0x180093900` | as the mill 1016 (formats/nci_writer.md section 3: +0x1c op+0x2e4, +0x1e opcode, +0x20 matrix of op+0x628, +0x40 cc_computer_gcode, +0x44 IsMetric, +0x48 op[0x541], +0x5c op[0x540], +0x60 op+0x544, +0x68 op+0x5d8 (plane id), +0x70 TapPitchCalculate ...) |
| 1017 (0x3f9) | `bnci_wr_l1017 0x180093bd0` | +4 / +8 op id, +0x18 .. = the 9 doubles of `mcViews[1]` (the Top view, +8 .. of its record) |
| 1020 (0x3fc) | `bnci_wr_l1020 0x180093fe0` | +4 / +8 op id, +0x18 ..+0x40 stock sizes (the same block the mill 1020 builds), +0x70 (int)(char)op[0x289], +0x74 op+0x548 (int), +0x96 material name (`OMgetOpMaterialName`, "NONE" if unknown or not in the material list); the earlier blocks (+0x18 .. +0x68, stock size values from a local block) not mapped here [N] (same positions as the mill 1020 by the offsets above) |
| 1025 (0x401) | `bnci_wr_l1025 0x1800941e0(op, char flag, short *src, ok)` | +4 / +8 op id, +0xc 1, **+0x18 .. +0x3f = 40 bytes copied from `src` (five 8-byte chunks at src+0, +8, +0x10, +0x18, +0x20; callers pass op+0xaea) only when flag (op[0xae8]) != 0**, else zeros; 0x42 bytes |
| 1027 (0x403) | `bnci_wr_l1027 0x180094310` | wrapper: the mill `bnci_wr_1027(op, ok)` |
| 20800 (0x5140) | `bnci_wr_l20800 0x180094700` | +0xc `FUN_18007bc90(opcode)`, +4 / +8 op id, +0x18 f64 = 0 (the mill 20800 writes `FUN_1800a1280` here); 0x22 bytes |
| 1040 / 1041 | `bnci_wr_1040 / 1041` (via `CLNciFmt::set_hidden_toolpath 0x1800c0fc0`) | hidden-toolpath start / end markers: written when fmt+0x292c changes 0 -> 1 / 1 -> 0 [D: calls only; layouts NOT read] |
`bnci_wr_views` (20010 .. 20019) is the shared mill / lathe writer. **Tool records** `Cnc::Tool::WriteLToolInfoToNci 0x18015d6f0` -> `LATHETOOLCLASS::SetBNciInfo 0x180156570(op)`: reads the tool (`GetInternalToolSystem`, slot op+0x544) and writes in this order
20001 (0x4e21), 20002 (0x4e22), 20100 .. 20112 (0x4e84 .. 0x4e90; 20100 after `SetOpAngles(op)`; some written only for the tool type from `ToolType`: 20105 for types 0 / 3 / '2' / '5', 20106 for 1 / '3', 20107 for 2 / '4',
20108 / 20109 for 4 / '6', 20110 for 5, 20111 / 20112 for 5 ...). Record 20000 (0x4e20) is filled by `SetBNci20000` but **no write of 20000 is visible** in the function (the buffer is cleared again before the first write; the write may be inside `SetBNci20000`) [N]. Field layouts of all these: [N] (`SetBNci20000/20001/20002/20100..`).

### 2.6 Byte counts (`nciw_bytes`)
0 / 1: 0x4a, 2 / 3: 0x62, 4: 0x32, 0x51: 0xb2, 0x52: 0xba, 200: 0x52, 201: 0x7a, 1002 / 1000 / 999..: 0x92 (1002), 1003: 0x32, 1005: 0x309, 1008: 0x93, 1025: 0x42, 20800: 0x22.

### 2.7 Comparison with the mill writers (decomp/nciw/core_wr.c)
- 81 / 82: identical field order (cycle index +0x18, first point +0x20, dwell +0x38, feed +0x40, pecks +0x48..+0x60, A +0x68 / R +0x70, shift +0x80, second point +0x88); lathe differs in: +0xc = 1, first / second points are (X, 0, Z) from p_2d, +0x78 = 0, +0xa0 / +0xa4 = 0 (mill 0x4001 | flag, caller value), dwell and feed are read from the ent (no override arguments), A / R not reduced; 82 copies its ten doubles only when ent[0x12d0] != 0 and sets +8 = ent+0x34 (as the mill).
- 0 / 1 (llin) = mill 0 / 1 layout without the +0x58 / +0x5a extras the mill writes (`bnci_wr_lin`: +0x20 point, +0x38 feed, +0x40 flags); lathe has no `FUN_1800871e0`-style plane post-processing.
- arc: see 2.1 (no +0x48 copy; plane fixed 2; (X, Z, -Y) permutation).

## 3 Start of operation: `CLNciFmt::lwr_sof 0x1800c00c0(op, machine, char first, ok)`
`lwr_sof` dispatches: `op_is_mt_misc(opcode)` -> assert; `op_is_lathe_misc(opcode)` -> `lwr_sof_miscops 0x1800c0180`; else `lwr_sof_opcode 0x1800c0960(op, machine, opcode, first, ok)`.

### 3.1 `lwr_sof_opcode` order [D]
1. `LATHEPROJECTCLASS::ComponentsDefined()` == 0 -> fmt+0x293c := 0.
2. `init_prev_lathe_prms(op id, machine, fmt+0x2941)` (4.5), then `TOOLPATHOPCLASS::CheckToolChange(machine, prev_ltool_pos, op+0x2e0, op+0x30c)`: false -> `*ok = 0`, **nothing written**. With no components defined it is true after `MakeGeo`; with components: same tool and turret and op[0x289] == 0 -> `CheckNullToolChange`, else `CheckToolAtHomePos`.
3. fmt+0x2940 := `first` (the third argument).
4. Records, each aborting on failure: **1011, 1012, 1013** (with op+4 temporarily := the `opcode` argument so the 1013 carries the dispatch opcode), **1014, 1016, 1017, 1025** (`op[0xae8]`, `op+0xaea`), **1027, 1020**, then the **tool records** (`WriteLToolInfoToNci`: 20001, 20002, 20100 .. 20112, 2.5), then **`bnci_wr_views`** (20010 .. 20019).
5. `code_ss(op+0x328 rpm, op[0x32d] css)` -> (speed, dir); **`bnci_wr_l20800`**; fmt+0x2938 := file position (SysFile position of the **1002 record to come**: used by `add_rapid_to_tool_change`); **`bnci_wr_l1002(op, machine, (0, 0, 0), speed, dir)`**: the first position written is **(0, 0, 0)** (placeholder, rewritten by the first move, 4.3).
6. `CBackOfsCCToolShift::SetToolOfs(op+0x30c)`, `ResetToolShiftVector`; the main op list entry with the same +0x7e short gets `[0x289] := op[0x289]`; globals `previous_op_idn := op id`, `prev_tool_n := op+0x2e0`, `prev_tofs_n := op+0x30c`; **fmt+0x292e := 0x3ea (marker "last NCI record = tool change")** (the decompile writes the dword `0x3f803ea` at fmt+0x292e: fmt+0x2930 := 0x3f8 as a side effect, the previous-record marker is not otherwise used there); fmt+0x2941 := 1.
So the written order is: `1011 1012 1013 1014 1016 1017 1025 1027 1020 20001 20002 20100.. 20010.. 20800 1002` [D]. (No -2 / sos here: the section start / end `-2` / `-3` are written by the caller framework, not by mclathe: **[N]**, see 5.)
No tool-change moves are written by lwr_sof: the 1002 record is the tool change (its position = the first move after it, 4.3).

### 3.2 `lwr_sof_miscops` (misc ops without cutting: opcodes with `op_is_lathe_misc`)
Without a tool (`op_is_lathe_misc_with_tool` false): `1016, 1025, 1020` only. With a tool: fmt+0x2940 := 1, fmt+0x292b := 1, then `1011, 1012, 1013, 1014, 1016, 1017, 1025, 1027, 1020`, tool records, `bnci_wr_views`. Then for opcode 0xe2 (stock / chuck moves with home): `get_lhome_pos_sys`, `20800`, fmt+0x2938 := position, `bnci_wr_l1002(op, machine, home_sys, 0.0, 1)`; for opcode 0xd8 with op[0x1224] in {1, 2}: first position = (op+0x11c8) or (stock face Z (`LATHEPROJECTCLASS::StockFaceZ`) +- op+0x1228, minus op+0x5c0) -> `20800`, 1002. Then the same bookkeeping as 3.1 step 6 (fmt+0x292e := 0x3ea ...).
`lwr_sof_mt_miscops_no_tool` (1016 + 1020 only) and `lwr_sof_mt_miscops_with_tool` (full list, `CheckToolChange`, 1002 position = `(p - op+0x5c0)`) are the millturn variants (not reached through `lwr_sof`: `op_is_mt_misc` asserts there).

## 4 First / last moves of an operation

### 4.1 `CLNciFmt::add_rapid_from_prev_pt 0x1800bdc90(op, machine, p_2d &prev, p_2d &target, ok)` (called first by `wr_lin_move` / `wr_arc_move`) [D]
Fields: fmt+0x292b = "op reference point still to do" (set by `init_prev_lathe_prms` := op[0x150], or 1 for misc ops with tool); fmt+0x292c = hidden toolpath (everything is skipped when set); fmt+0x2940 = "first move of the op pending" (set by `lwr_sof`, consumed here); fmt+0x293c = "previous point is the home position"; fmt+0x293e = short (0 = at home, -1 = not, later 1 when a break move was written).
1. `get_lhome_pos_sys` -> home (x, y). distance(prev, home) < tol -> flag word 0x1000 and **fmt+0x293c := 1** (else 0x200 and 0); fmt+0x293e := `(byte)fmt[0x293c] - 1` (0 when at home, -1 when not).
2. fmt+0x2940 == 0 -> **return** (nothing written: later moves never write anything here). Esc -> ok = 0. Else fmt+0x2940 := 0.
3. **Not at home** (flag 0x200): if fmt+0x292b: `calc_lathe_ref_pt(op, 1, target) -> R` (4.2); if |prev_nc_pt - R| < tol: when fmt+0x292e == 0x3ea `add_rapid_to_tool_change(R)` (the 1002 position := R), `bnci_wr_llin(0, 0, RapidFeedrate, XY_to_lathe(R), 0)` (a G0 to R), fmt+0x2930 := 0x292e, 0x292e := 0; then `add_rapid_pts(prev, R)`, fmt+0x292b := 0, `gr_lin_move(0, R, RapidFeedrate, flags 0)` (G0 to R). Then (all cases of the not-home branch) `add_rapid_pts(prev, target)` and fmt+0x293c := 0.
4. **At home** (flag 0x1000): if `op[0xb3c] == 0` (no components for the op) or `ToolIntersectsComponent == -2`: R := target when fmt+0x292b == 0 or op[0x150] == 0, else `calc_lathe_ref_pt(op, 1, target)`; `TOOLPATHOPCLASS::WriteHomePosPts(op, write = 1, home, R, &fmt+0x293c)` (4.4; **returns 1 and writes nothing when no polygons / op[0xb3c] == 0**), fmt+0x293e := (293c == 0); if fmt+0x292b: `gr_lin_move(0, R)` G0 to R (flags 0), fmt+0x292b := 0, prev := R, then continue as step 3's tail (`add_rapid_pts(R, target)`); otherwise **target := R** (unchanged when no ref point) and fmt+0x292b := 0 and return (no extra move: the caller writes the move to the target). With components that the tool intersects: warning 0x194a .. 0x194d, `ok = 0`.
**Result for an op with no components and no start reference point (op[0x150] == 0): nothing is written by `add_rapid_from_prev_pt`; the first record after the 1002 is the caller's move to the first point** (matches millturn op 1, formats/lathe.md 6.7a). Because fmt+0x292e == 0x3ea, that first move rewrites the 1002 position (4.3) and is written even when zero length.
With a start reference point (op[0x150]): first a G0 (record 0, flags 0) to R, then the `add_rapid_pts` legs from R to the target (4.6), then the caller's move.

### 4.2 `calc_lathe_ref_pt 0x180115c10(op, char start, p_2d &in, p_2d &out)` -> char changed [D]
out := in. start != 0 and op[0x150]: P = `world_to_view(op+0x158, view op+0x6d2)` (op+0x158 = 3 doubles); else (end) requires op[0x292] and P = `world_to_view(op+0x298, ...)`, otherwise **returns 0, out = in**.
Flag word at op+0x2b0 (start: bits 1 / 2 / 4, end: bits 0x10 / 0x20 / 0x40 plus the shared test of bit 1): `if (flags & 1) P = RemoveWCSOriginFromPt3D(P)`; start: `if (flags & 2) { changed = 1; if (flags & 1) P.x += out.x; out.x = P.x }`, `if (flags & 4) { changed = 1; if (flags & 1) P.y += out.y; out.y = P.y }`; end: bits 0x20 / 0x10 / 0x40 in the same pattern: **`if (flags & 0x20) { changed = 1; if (flags & 0x10) P.x += out.x; out.x = P.x }`, `if (flags & 0x40) { if (flags & 0x10) P.y += out.y; out.y = P.y; changed = 1 }`** (the code's test for the 2nd component of the end point is `flags & 0x10` for the increment and `flags & 0x40` for the use). So the reference point may fix only the contour x (Z), only y (X), or both, absolute or incremental to the incoming point [D; meaning of bit 1 = both "WCS-relative" and "incremental", as the code shows; U].

### 4.3 `add_rapid_to_tool_change 0x1800be5e0(view B, view A, p_2d &target)` [D]
Requires fmt+0x2938 != -1 and the record there to be gcode 1000 .. 1002; reads it, sets its **+0x58 .. +0x68 := `XY_to_lathe(target)`** (the decompile writes the converted point into the buffer at +0x58), seeks back `bnci_bytes(0x3ea)` and rewrites it. Called by `gr_lin_move`, `wr_arc_move` and `add_rapid_from_prev_pt` whenever fmt+0x292e == 0x3ea (the previous record is the tool change). So **the 1002's first position = the first record's point** (llin / larc end, or the ref point R).

### 4.4 Home position
- `get_lhome_pos_sys 0x1800bf540(op, machine, p_3d &out)` [D]: out.xy := op+0x870 / +0x878 first; by `op[0x868]`: **1** -> `world_to_view(op+0x870 as p_3d, view op+0x6d2)` (a point the op stores); **2** -> the tool's home: `LATHETOOLCLASS::GetHomePos(IsMetric)` of the tool in slot op+0x544 (the tool record is swapped in with `SetInfo` and restored), `V2ToV3`, `AddWCSOriginToPt3D(view op+0x6d0)`; **other (0)** -> `CCNCMachine::GetToolChgPos(machine of the op, op, out, 2, NULL)` (the machine definition's tool change position; machine = `OMgetOpMachine`).
- `get_lhome_pos_nci 0x1800bf4d0` = `wcs_to_lathe(home_sys, A = op+0x6d0, B = op+0x570)` -> the +0x70 .. field of the 1002 and of the 1003.
- `init_prev_lathe_prms 0x1800bfcb0(op id, machine, char swap)`: fmt+0x292b := op[0x150]; walks back in the main op list for the previous op (skipping lathe misc ops without tool; opcode 0xec compares the axis combinations' tool groups): if that op is in the **same machine group**: prev tool number / tool offset / op id / turret (op+0x540) := its values and, when the tool number is the same but turret / side op[0x541] or op[0x540] differs: tool number := -1, tool offset := -1, previous op id := 0x7fffffff, **`prev_nc_pt := home`**; otherwise (a different tool or no tool change needed) `prev_nc_pt` is left as written by that op's last move (`FUN_1801140f0` restores it when the tool change is not needed and the previous op is a lathe op). No previous op in the group, or a different group: tool := -1 / -1, op id := 0x7fffffff, **prev_nc_pt := home** (`get_lhome_pos_sys`).
- `TOOLPATHOPCLASS::WriteHomePosPts 0x1801e0f90(op, write, home p_2d &, from p_2d &, ok)`: needs an active lathe group; **returns 1 immediately when `GetCurBoundaries() == 0` or `op[0xb3c] == 0`** (no components defined / not checked: nothing written); otherwise computes the rapid detour points (`CalcHomePosPts` / `GetClearInitPoint` loop, count in this+0x240, points in this+0x1c0..) and, when `write != 0`, writes each as `gr_lin_move(0, pt, feed 0, flags 0x800 (to home: 0x1000 when the first point flag says OD / ...))` in order or reversed. `CalcHomePosPts`, `GetClearInitPoint`, the boundary polygon tests: [N] (only matter with components).

### 4.5 End of operation: `SendLToolHome 0x180114f90(op, machine, char x)` (global wrapper `send_ltool_home 0x180115db0(op, prev p_2d)`) [D]
1. `OpByID`; opcode 0x43 with op+0x11d8 == 0 -> returns 1 at once (no end moves for that cutoff case).
2. Copy of the op list entry with +4 := the argument op's opcode, [0x150] := the argument op's [0x150], [0x292] := the argument op's [0x292] (the end ref flag).
3. **If op[0x292]** (end reference point): `calc_lathe_ref_pt(op, 0, prev_nc_pt, R)`; fmt+0x2940 := 1; **`wr_lin_move(gcode 0 = G0, R, feed 0, cc 0, flags 0)`** (a G0 to the end reference point: it first runs `add_rapid_from_prev_pt` with fmt+0x2940 = 1, so the rapid detours of 4.1 / 4.6 apply).
4. **If `ComponentsDefined() == 0` -> return 1: nothing more.** So for an op with no components and no end reference point **nothing is written after the last cutting move** (the section end -3 comes from the caller, [N]).
5. With components: home := `get_lhome_pos_sys`; loop `WriteHomePosPts(write = 0, home, prev)` (user prompts `FUN_180113f20`: 0x464 / 0x4c8 / 0x52c) and then `gr_lin_move(0, ...)` G0 records to the collected points (flags 0x400 clear-of-component retract moves, 0x800 moves to the home position) and a final move to the home position. [Component-dependent: NOT needed for a project without components; not decoded further.]
`FUN_1801154a0` (`StripHomeClearanceMoves`, RapidPt.cpp) later removes these home clearance records from the section again when components exist; irrelevant otherwise.

### 4.6 `add_rapid_pts 0x1800be1a0(op, from, to, ok)` and `BreakRapidMove` (no components)
`*ok = 1`; nothing when fmt+0x292c or either coordinate of `from` is 1e38 (the "no previous point" sentinel). Both points have the WCS origin removed, `TOOLPATHOPCLASS::CalcRapidPts(from, to, out1, out2)`; points + WCS origin; n > 0: `gr_lin_move(0, out1, RapidFeedrate, flags 0x200)`, n > 1: `gr_lin_move(0, out2, ...)`. (n == -1 = component collision handling `FUN_1801147c0`, [N].)
`CalcRapidPts 0x1801d8dd0` with **no components** -> `TOOLPATHOPCLASS::BreakRapidMove 0x1801d7a80(op, from, to, out)`: returns 0 (no extra point) when |dy| < tol or |dx| < tol (a pure axis move), or `p2Equal(from, to, this+0x1b8)`, or |dx| < 2 * this+0x1b8; otherwise 1 with the **corner** out := either **A = (to.x, from.y)** (Z first) or **B = (from.x, to.y)** (X first), chosen by `d = GetPlungeDirection(op, from.y, to.y)`:
d == 0: `to.y <= from.y` -> B else A; d == 1: `from.y < to.y` -> B else A; d == 2: `to.x <= from.x` -> B else A; d == 3: `from.x < to.x` -> B else A; any other d (-1 / 4): with `top = is_turret_top(op[0x540])`, `ot = LATHEPROJECTCLASS::OpType(false)`: when `to.y <= from.y`: A if (top and ot == 0) or (not top and ot == 1) ... as read: `to.y <= from.y`: **(top && ot == 0) || (!top && ot == 1) -> A, else B**; `to.y > from.y`: **(top && ot == 0) || (!top && ot == 1) -> B, else A**. (`this+0x1b8` = a rapid tolerance of the TOOLPATHOPCLASS: value [N].)
`CLNciFmt::GetPlungeDirection 0x1800bcb30(op, y_from, y_to)` (static; per opcode): opcodes 0x3c / 0x3d / 0x47 / 0x48 / 0xca / 0xd2 / 0xd3: s = op+0x11c0 (0x3c, 0xd2, 0x47, 0x48), op+0x11c2 (0xca) or op+0x1348 (0x3d, 0xd3); s == 2 -> 2, s == 3 -> 3; s == 0 / 1 with tool type op+0x4b8 in {1, 2} -> 1; with type >= 5 or 0: compares |y| after `RemoveWCSOriginFromY`: if |y_from| <= |y_to|: s == 0 -> `y_to > 0`, s == 1 -> `y_to <= 0`; else the same with y_from; otherwise (types 3 / 4) -> 0. Opcodes 0x3e / 0x44 / 0xd0 / 0xd4: groove angle op+0x11f0 (deg, tol): -90 -> 0, 90 -> 1, 0 -> 2, 180 -> 3, else by tool type (the tail of the function: 1 / 2 -> 1, 3 / 4 -> ... [N], function read to this point); opcode 0x42 (formats/lathe.md 6.5): stock face != -1 ? 3 : 2. Other opcodes: the remaining cases of the switch [N].

## 5 What a port can write exactly now / open
**Can write exactly (field layout + source of every value):** `llin` 0 / 1 and `larc` 2 / 3 records (2.1); 1002 (2.2) with its first position taken from the first following record (4.3); `l4` dwell with the rev -> seconds rules (2.2); 200 / 201 (2.3, argument values per lathe_thread_drill.md); 81 / 82 (2.4); the start chain order (3.1) and field sources for 1011 / 1012 / 1014 / 1017 / 1013 / 1016 / 1003 / 1005 / 1008 / 1025 / 20800 (2.5). NCI X is the **radius**; the NCI point of a contour (x = Z, y = X) is `R_B (R_A^T (x, y, zorigin) + A.origin - B.origin)` = (X, 0, Z) for the measured tool plane. The first move of an op with no components and no reference point is the plain G0 (4.1); the last is nothing (4.5). A start reference point (op[0x150]) gives a G0 to it, then the `BreakRapidMove` corner, then the first move (4.1, 4.6).
**Open:** (a) the 20000 / 20001 / 20002 / 20100 .. 20112 tool record field layouts (`SetBNci200xx`), whether 20000 is written; (b) the lathe 1020 / 1013 offsets only partly listed (2.5), check against the mill versions before writing; (c) the meaning of the ten doubles of 82, and `CalcRapidPts` with components, `WriteHomePosPts` internals, `GetPlungeDirection` for the remaining opcodes (4.6); (d) who writes the lathe section's `-2` / `-3` records (not mclathe: the caller of `bnci_lface` etc., not found in the dumps); (e) the arc plane code 2 / (X, Z, -Y) permutation and the l4 `radius` argument are not checked against an NCI oracle; (f) the units are the part's (no conversion in any writer); sign of Z / X is whatever `XY_to_lathe` yields for the tool plane (the stored plane id 9 "LATHE UPPER LEFT 1" is measured, other planes refused by the port).
