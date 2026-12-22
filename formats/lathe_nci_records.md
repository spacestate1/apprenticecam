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
`view_to_world(p, A.view) + A.origin`, then minus B... as listed there).
**Corrected 2026-12-17**: with the flag false (every NCI writer) A's origin is NOT added: **out = R_B (R_A^T p - B.origin)**; only the flag true path
(`MapPtBetweenViews 0x1800edaf0`) is R_B (R_A^T p + A.origin - B.origin). Checked on TUTORIAL #1 op 1 (view origin X -1.5434, tool plane origin 0: the
stored Z are the view coordinates, nothing added) and op 21 (tool plane origin Z 27.766694: stored Z = world - 27.766694).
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
| +0x20 / +0x28 / +0x30 | f64 x 3 | **X, Y, Z = `XY_to_lathe(p)`** (Y is 0 for a plain XZ lathe, but a signed zero: world_to_view 0x180341b30 sums `(m[3] w.x + m[4] w.y) + m[5] w.z`, so 0 times a negative coordinate is -0 - TUTORIAL op 2, tool plane 13 rows (0,-1,0)(0,0,-1)(1,0,0), w.z = +0: Y = -0 exactly where Z < 0; an arc's +0x30 = -Y. Checked 2026-12-19, nci_write.c lathy) |
| +0x38 | f64 | feed (rapid moves: `RapidFeedrate(op)` when gcode 0 and feed 0; negative feed = per rev, as the op's op+0x310) |
| +0x40 | i16 | flag word argument (`*param_6`, cleared to 0 after the write). Values seen at call sites: 0x200 rapid path points (`add_rapid_pts`), 0x400 clearance / home path (`SendLToolHome`, home moves), 0x800 / 0x1000 home-position points (`WriteHomePosPts`; 0x1000 = point at the home position), and 1 / 2 (second / last entry record, formats/lathe.md 6.5) [D values, meaning U] |
Checked 2026-12-19 (Ghidra DecompAt of mccore 0x180094fb0 / 0x180094ce0; nci_write.c nciw_lathe_moves; cam_cli PART lsec-nci): both writers copy
their arguments as listed (+0xc = 1, +4 cur_op, larc +0x18 = 2); the flag word is the caller's. Its bits as stored: 1 / 2 (the pass's 2nd /
last record), 0x100 (enter_contour 0x18003f7d0 / exit_contour 0x180040080: the lead line when the vector has one, this +0x18), 0x400
(exit_contour's G0 after the lead, the engines' retracts), 0x200 / 0x800 / 0x1000 (4.x), 0x2000 (canned), 0x4000 / 0x8000
(**CLNciFmt::AddCtourFlagsLathe 0x1800bc7b0(pos0, pos1)**: reads the records back from pos0 to pos1 and adds 0x4000 to the first 1 / 2 / 3
record, 0x8000 to the last - one record gets 0xc000; called by every engine: bnci_lface / bnci_lrough / make_cutoff_toolpath over the whole op,
CLFinishTp::CutOneChain per chain, the groove and canned writers per cut / groove / profile). wr_lin_move's corner (a move in both axes, not
gcode 1 / -1): the corner record gets (flag & 1), the move (flag & 0x2000) | (flag & 0x80). The rapid feed: **RapidFeedrate 0x1800ffaa0**
(mcmachinedef, decomp/mdef_lrapid.c) = the smallest CLinearAxisComponent::MaxFeedrate(metric) (UParams +0x1a0 + 8 * metric) of the op's axis
combination's LinAxComp(1) / (2) (and (3) for a mill op), default 300 / 7500 - TUTORIAL #1: 1181 (axis 2; axis 1 1299, axis 3 1024 not read).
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
| 1013 (0x3f5) | `bnci_wr_l1013 0x180093600` | +4 op id (no +8), +0xc 1, +0x18 `cc_control_gcode(op+0x568)`, +0x20 f64 op+0x4c0, +0x32 i16 view op+0x572, +0x38 `world_to_view(op+0x5c0, view op+0x572)`, +0x50 `FUN_1800a1ea0(opcode)`, +0x52 string op+0x336 ("" -> the empty default), +0x158 op id. **Differs from the mill 1013** (mill: +0x20 op+0x2e8 16 bytes, +0x30 tip comp, ...). [Note: the opcode temporarily put into op+4 by `lwr_sof_opcode`, 3.2] |
| 1014 (0x3f6) | `bnci_wr_l1014 0x1800937a0` | +4 / +8 op id, +0x18 .. +0x58 = the 9 doubles of view `mcViews[op+0x572]` (+8 .. +0x48 of the view record) |
| 1016 (0x3f8) | `bnci_wr_l1016 0x180093900` | as the mill 1016 (formats/nci_writer.md section 3: +0x1c op+0x2e4, +0x1e opcode, +0x20 matrix of op+0x628, +0x40 cc_computer_gcode, +0x44 IsMetric, +0x48 op[0x541], +0x5c op[0x540], +0x60 op+0x544, +0x68 op+0x5d8 (plane id), +0x70 TapPitchCalculate ...) |
| 1017 (0x3f9) | `bnci_wr_l1017 0x180093bd0` | +4 / +8 op id, +0x18 .. = the 9 doubles of `mcViews[1]` (the Top view, +8 .. of its record) |
| 1020 (0x3fc) | `bnci_wr_l1020 0x180093fe0` | +4 / +8 op id, +0x18 ..+0x40 stock sizes (the same block the mill 1020 builds), +0x70 (int)(char)op[0x289], +0x74 op+0x548 (int), +0x96 material name (`OMgetOpMaterialName`, "NONE" if unknown or not in the material list); the earlier blocks (+0x18 .. +0x68, stock size values from a local block) not mapped here [N] (same positions as the mill 1020 by the offsets above) |
| 1025 (0x401) | `bnci_wr_l1025 0x1800941e0(op, char flag, short *src, ok)` | +4 / +8 op id, +0xc 1, **+0x18 .. +0x3f = 40 bytes copied from `src` (five 8-byte chunks at src+0, +8, +0x10, +0x18, +0x20; callers pass op+0xaea) only when flag (op[0xae8]) != 0**, else zeros; 0x42 bytes |
| 1027 (0x403) | `bnci_wr_l1027 0x180094310` | wrapper: the mill `bnci_wr_1027(op, ok)` |
| 20800 (0x5140) | `bnci_wr_l20800 0x180094700` | +0xc `FUN_18007bc90(opcode)`, +4 / +8 op id, +0x18 f64 = 0 (the mill 20800 writes `FUN_1800a1280` here); 0x22 bytes |
| 1040 / 1041 | `bnci_wr_1040 0x1800903b0 / bnci_wr_1041 0x1800904b0` (mccore; via `CLNciFmt::set_hidden_toolpath 0x1800c0fc0`) | hidden-toolpath ("ignore block") start / end: written when fmt+0x292c changes 0 -> 1 / 1 -> 0; +4 / +8 = op id, +0xc = 0, nothing else [D: decomp/nciw/core_wr_1040.c, Ghidra DumpDecomp 2026-12-19]. FixClearanceCFlags skips a 1040 .. 1041 block (bnci_read_ignore_end, decomp l.367230) |
`bnci_wr_views` (20010 .. 20019) is the shared mill / lathe writer. **Tool records** `Cnc::Tool::WriteLToolInfoToNci 0x18015d6f0` -> `LATHETOOLCLASS::SetBNciInfo 0x180156570(op)`: reads the tool (`GetInternalToolSystem`, slot op+0x544) and writes in this order
20001 (0x4e21), 20002 (0x4e22), 20100 .. 20112 (0x4e84 .. 0x4e90; 20100 after `SetOpAngles(op)`; some written only for the tool type from `ToolType`: 20105 for types 0 / 3 / '2' / '5', 20106 for 1 / '3', 20107 for 2 / '4',
20108 / 20109 for 4 / '6', 20110 for 5, 20111 / 20112 for 5 ...). Record 20000 (0x4e20) is filled by `SetBNci20000` but **no write of 20000 is visible** in the function (the buffer is cleared again before the first write; the write may be inside `SetBNci20000`) [N]. Field layouts of all these: [N] (`SetBNci20000/20001/20002/20100..`).

**2.5.1 The tool record fields (2026-12-19, decomp/mclathe_all.c l.235886-236300, Cnc::Tool::LATHETOOLCLASS / INSERTCLASS)** [D; ported, see the last lines]
- 20000 (SetBNci20000 @180155860): ToolType 5 (custom): CUSTOMLTOOLCLASS::GeoPath + GeoFile (0x103 bytes); else ToolPrefix(NULL) + "NONE".
- 20001 (@180155940): Name(), 0x78 bytes.  20002 (@180155970): MfgCode() with all spaces stripped, "NONE" when that is empty, 0x78.
- 20100 (@180155a20): +0 long Slot; +4 byte ToolType(0,1); +5 ActiveTurret; +6 ActiveSpindle; +0x10 long ToolNum; +0x14 ToolOfs (longs);
  +8 double TurretAngle(0,1) computed with the op angles cleared (ClearOpAngles, then this +0xbb8 .. +0xbe0 restored).
- 20101 (@180155b40): +0 / +8 GetFastFR (LATHEFR: double + byte), +0x10 / +0x18 GetSlowFR, +0x1c long SpdlSpeed, +0x20 byte CSS,
  +0x28 PctMatlCSS, +0x30 PctMatlFdRev, +0x38 byte IsCCW, +0x3a short Coolant, +0x3c byte Metric.
- 20102 (@180155bf0): +0 short Orient(0,1,0); +8 / +0x10 GetAngles; +0x18 Width; +0x20 Height; +0x28 p_2d GetToolCenter; +0x38 byte
  CenterComp.
- 20103 (INSERTCLASS @180155c60): the insert's name (this +0xa4) with spaces stripped, else the string @18030f9e0, 0x78.
- 20104: INSERTCLASS::SetBNciGenPrm @180156520 (+0 byte Shape, +0x28 short MatlIndex (> 5 -> 0), +0x2a short Type, +0x2c byte Metric),
  then +8 ICDiameter (GTB @180155d60; THD @180155e10: Style 2 only; GRV @180155d10 / LDRILL @180155dc0: 0), +0x10 Length (THD: Style 1
  only), +0x18 CornerRad, +0x20 Thickness. By ToolType(): 0 / 3 GTB, 1 THD, 2 GRV, 4 LDRILL; 5 (custom): nothing (written zero).
- 20105 GTBINSERTCLASS @180155ea0 (ToolType(0,1) 0 / 3 with flag 0; '2' / '5' (custom turning / boring) flag 1: +0 'X', +8 0): +0 byte
  XSection, +8 ReliefAngle, +0x10 RghDOC, +0x18 FinDOC, +0x20 OverlapAmt, +0x28 Retr, +0x30 XOvercut.
- 20106 THDINSERTCLASS @180155f30 (1 flag 0; '3' flag 1: only Pitch and the DOCs): +0 int Style, +4 int ThdType, +8 byte External,
  +0x10 Pitch (< tol -> 1.0), +0x18 PointLoc (Style 1, else 0), +0x20 Height, +0x28 FlatWidth, +0x30 FirstDOC, +0x38 LastDOC,
  +0x40 FinPassAllowance, +0x48 Pulloff, +0x50 short NSpringCuts.
- 20107 GRVINSERTCLASS @180156020 (2 flag 0; '4' flag 1: the first five 0): +0 CutLgth, +8 ShankWd, +0x10 EndLgth, +0x18 PointLoc
  (Shape 'P'), +0x20 Angle (Shape 'V'), +0x28 RghDOC, +0x30 FinDOC, +0x38 StockClr, +0x40 BackoffPct.
- 20108 LDRILLTOOLCLASS @180156100 (4 / '6', flag 0): memset 0x70; +0 DrillType, +8 Diameter, +0x10 ShankDia, +0x18 TipAngle (not
  DrillType 4 / 5 / 6), +0x20 FluteLgth, +0x28 CutLgth, +0x30 FluteAng, +0x38 int NumFlutes, +0x40 ChamferHt (6 / 7 / 8), +0x48 TipDia /
  +0x50 TipLgth (2 / 4), +0x58 ShoulderAng (2, else 0), +0x60 Pitch / +0x68 TapType (7 / 8; Pitch < tol is set to tol).
- 20109 LDRILLTOOLCLASS @1801562c0 (4 / '6'): +0 Cycle, +8 Peck1, +0x10 Peck2, +0x18 PeckClr, +0x20 Retr, +0x28 Dwell.
- 20110 HOLDERCLASS @180156330: the holder name (+0xc0) unstripped, "NONE" when blank; ToolType 5: "NONE".
- 20111 HOLDERCLASS @1801563e0 (not 5; ToolType 4 first sets Width / ShankHt / ShankWd 0 and RoundShank): +0 byte Shape, +8 Length
  (halved when +0x71c), +0x10 Width, +0x18 ShankWd, +0x20 ShankHt, +0x28 HeadLen, +0x30 HeadWd, +0x38 ChamfWd, +0x40 ChamfHt, +0x48
  EndCE, +0x50 SideCE (degrees), +0x58 RoundShank, +0x59 LH, +0x5a Vertical, +0x5b Metric.
- 20112: custom: CUSTOMLTOOLCLASS::SetBNci20112 (this +0xad0); else ToolPrefix(NULL) (a mastercam.dll CString: the lathe tool folder) +
  "NONE", 0x103.
  ToolPrefix (mastercam.dll 0x180161690, decoded 2026-12-19) = FUN_180157980(&DAT_18099db80, group, 0, 0, 0, 0xb): with a machine
  (FUN_1801585c0) CCNCMachine::ToolLibFile(IsMetric()) (mcmachinedef 0x18007bb00: object +0xb26 inch / +0xc2b mm = machine record
  +0xab6 / +0xbbb), else CSystemProductFile::FullPath(toolLib / dfltInch- / dfltMetricToolLib); reduce_filename leaves the folder
  (with its last '\'). The loaded machine's path has "%MCAMDIR%" expanded (TokenToPath), so the folder is the writing install's.
  Checked (lathe_toolnci_test.sh pfx): 32 ops of 4 parts identical with MCAMDIR = that release's shared folder; millturn.mcam_8 stores
  C:\mcamx8\, not its machine's tool library folder (another library on the machine that wrote it). Ported: lathe_tool.c lt_tool_prefix
  (the no-machine branch refused).
- Correction to the lines above: 20002 / 20103 / 20110 strip the spaces of a 0x50 copy only to test for blank; the name copied is the
  unstripped one ("CNMG 12 04 08" in tien.mcam).
- Lengths: the no-argument getters scale inches by 25.4 by their class's Metric (LATHETOOLCLASS +0x810, INSERTCLASS +0x148, HOLDERCLASS
  +0x11c; GetToolCenter by INSERTCLASS's). Body offsets: LATHETOOLCLASS +X = body +X-8, INSERTCLASS +X = body +0xa0+X, the insert
  subclasses' +0x998 record +X = body +0x1f8+X, HOLDERCLASS +X = body +0x310+X.
- Header: +4 op id, +8 = the tool system's record (GetInternalToolSystem vfunc +0x168(op +0x544)) +0x34 = the tool's LTL_ID entity id
  (all 40 corpus ops), +0xc = 1. The class state is the one MakeGeo left (pclsLTool after MakeLToolGeo: CalcEndCE / SideCE / chamfers, SetToolCenter's
  inch conversion): with the raw LTL body 20102's centre and 20111's holder angles / chamfers differ.
- Port: viewer/lathe_tool.c `lt_bnci_records` (custom tools refused); checked by `cam_cli PART ltoolnci` against the stored records
  (tools/tests/lathe_toolnci_test.sh).

### 2.5.3 The canned rough's profile section (write_canned_profile 0x1801d12a0; ported 2026-12-19, nci_write.c nciw_lathe_moves)
After the op's moves and SendLToolHome, inside the same -2 .. -3: 1040; **999** (+4 op id, +0x18 op id, +0x1c 0xc9, +0x1e op[0x11b8]; +0xc not set
by the 2017 writer - tien's 2018-written records have 1); the start chain of lwr_sof_opcode(0xc9, first 0) with op +4 = 0xc9 (1013 / 1016 carry
0xc9); the G0 to the profile's start (it completes the 1002); **1018** (bnci_wr_l1018 0x180093d30: +8 op id, +0xc 1, +0x18.. the 0xa8-byte
nci_mill_1018 argument: +0x1c op id, +0x28 1); the same G0 again (get_previous_move + bnci_write_to_disk); the profile (flags 1 / 2 + 0x4000 /
0x8000: AddCtourFlagsLathe from the 999); **1019** (bnci_wr_l1019 0x180093ea0: the argument's first 0x14 bytes at +0x18: +0x1c op id, +0x28 1);
1041. [D]

### 2.6 Byte counts (`nciw_bytes`)
0 / 1: 0x4a, 2 / 3: 0x62, 4: 0x32, 0x51: 0xb2, 0x52: 0xba, 200: 0x52, 201: 0x7a, 1002 / 1000 / 999..: 0x92 (1002), 1003: 0x32, 1005: 0x309, 1008: 0x93, 1025: 0x42, 20800: 0x22.

### 2.5.2 1011 / 1012 from the post text (CMiscInit::InitToPostText, decoded 2026-12-19)
With op[0x780] = 0 the lathe 1011 / 1012 carry `CMiscInit::InitToPostText(opcode)` (mcmill 0x1801a29b0): the CPostText is
`pCPosttxtCD` (the Control Definition manager's) else `pCPosttxt`, the machine group's (OMsetPostText 0x180325bd0 ->
`CPostText::PostTextGroupChange` mcpost 0x18002cfb0: key file +0x408 = the machine's **CtrlDefFile**, text +0x410 = its
**PostProcFile** read by CParsePost::OpenPostFile, type +0x42a = `CCNCMachine::MachTypeToCtrlType` mcmachinedef 0x180076420:
lathe 2, with rotary axes 4 (mill-turn), router 1, wire 3, else 0). Page 0x26 when `PickLathePage(opcode)` (0x3c..0x48, 0xc9..0xec),
else 0x25; ints = GetMiscIntValueFromIndex(page, 1..10), reals = GetMiscReal{Inch,Metric}ValueFromIndex(page, 12..21) by IsMetric().
Page 0x26 is filled by `ManageTextMisc_L` 0x18002abb0 for type 2 / 4 only: `SetControlTypeKey` 0x18002e920 makes
`[CTRL_LATHE|KEY]` (type 4: `CTRL_MT_LATHE`) with KEY = the control file's name upper-cased without extension (`DEFAULT` when it is
NONE) and `[...|DEFAULT]`; `ScanForMajorHeaderInFile` 0x18002ddb0 marks which are there (line prefix); `InitSetMiscTextArrayIx`
0x18001e010 (merge default off) scans the key's header if found, else DEFAULT's; `ArrayIndexToColumnRow` (11 rows a column): index i
= row i % 11 of `[misc integers]` / `[misc reals]`; `ScanForTextInFile` 0x18002e040: after the major header the minor one (a `[CTRL_`
line ends the search), then the line whose number is the row (a `[` line ends it); `CPostStringUtil::ParseTextLine` 0x18014d600:
`N. "text"//v`, reals `//inch//metric`; no value = 0. A machine **FromMCExtensions** (CCNCMachine +0x1c8 = record +0x158): the
part's read starts with SuppressMTPostTextChange (mccore DbProcess FUN_1802d4c70) and ends in FUN_1802cd740: AllowMTPostTextChange
(+0x428 = 1, also CPostText::InitClass's default) and PostTextGroupChange for an active MC-extensions machine -> +0x418 = 1, and
ScanForMajorHeaderInFile / ScanForTextInFile return before reading: every value 0 (decoded 2026-12-19; the tutorials' stored 0).
Ported: viewer/post_text.c (page 0x26); tools/tests/post_text_test.sh (MPLFAN / DEFAULT / type 4 = tien's stored 2 0 ...; Generic
Fanuc 2X Lathe 2; NONE.pst 0; the rules). cam_cli PART lsof-nci / lsec-nci with LTN_PT=1 take them from the post text: the corpus parts'
machines are a NONE post (lathe.mcam_8, millturn.mcam_8: 0 = stored), MC extensions (the tutorials: refused) or not readable (tien).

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
- (2026-11-27) `FUN_1801140f0 0x1801140f0(op id, p_2d &pt)` [D]: pt := `world_to_view(op +0x870)` (that op's home point); if the NCI file is open and
  op[0x94] == 0: seek to the op's section (op +0x80), `bnci_read_sos`, then read records to the -3 (a 0x410 ends via `bnci_read_ignore_end`): each 0 / 1
  record -> pt := `lathe_to_XY(point)`, 2 / 3 -> the same after undoing the (X, Z, -Y) permutation, 81 -> its second point; 200 / 201 (thread) have their
  own lines (not transcribed). So the previous operation's end point is read from its **stored** NCI, not regenerated.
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
d == 0: `to.y <= from.y` -> B else A; d == 1: `from.y < to.y` -> B else A; d == 2: `to.x <= from.x` -> B else A; d == 3: `from.x < to.x` -> B else A; any other d (-1 / 4): with `top = is_turret_top(op[0x540])`, `ot = LATHEPROJECTCLASS::OpType(false)`: when `to.y <= from.y`: A if (top and ot == 0) or (not top and ot == 1) ... as read: `to.y <= from.y`: **(top && ot == 0) || (!top && ot == 1) -> A, else B**; `to.y > from.y`: **(top && ot == 0) || (!top && ot == 1) -> B, else A**. (`this+0x1b8` = 1e-4 in / 0.001 mm: InitTolerances, 4.7.)
### 4.7 The 0x200 start rapid: what decides it (2026-11-28, user decision Q-LRC1) [D unless marked]
- **`TOOLPATHOPCLASS +0x1b8`** = `TOOLPATHOPCLASS::InitTolerances 0x1801dd700`: 1e-4 (0x3f1a36e2eb1c432d) in inch, 0.001 (0x3f50624dd2f1a9fc) in metric.
- **`init_prev_lathe_prms 0x1800bfcb0`** in full: fmt+0x292b := op[0x150]; walk back from the op's index in the main op list: an op of opcode 0xec stops
  the walk when its axis combination's tool group (`CCNCMachine::AxisCombinationFromID(op +0x11bc)` -> `ToolGroup`) equals the op's; a lathe misc op
  without tool (`op_is_lathe_misc_no_tool`) or opcodes 0xe6 / 0xe9 / 0xeb (mask 0x29 = bits 0, 3, 5 on opcode - 0xe6) set TOOLPATHOPCLASS +0x251 = 1 and are
  skipped; any other op with a tool (`op_is_notool(.., 1) == 0`) stops the walk (no-tool ops are skipped). If the op found is in the same machine
  group (`OMgetOpMachineGroup`): prev tool number := its op +0x2e0, prev tool offset := +0x30c, previous op id := its id, prev turret := +0x540; same
  tool number but a different op[0x541] or op[0x540] -> tool -1 / offset -1 / op id 0x7fffffff and **prev_nc_pt := home**; then (+0x251 := 0
  unless the same tool and turret / spindle); prev_ltool_pos; **if `lwr_tc(op) == 0` and the previous op is a lathe op: prev_nc_pt :=
  FUN_1801140f0(previous op id)** (its stored NCI end point, 4.4), else prev_nc_pt := home (`get_lhome_pos_sys`). Not found / another group:
  -1 / -1 / 0x7fffffff and home.
- **`CLNciFmt::lwr_tc 0x1800c0cb0`**: a tool change iff prev tool number != op +0x2e0, or op[0x289] != 0, or prev turret != op[0x540].
  Local parts: millturn ops 2 (tool 1 after op 1's tool 1), 5 (2 after 2) and 8 (44 after 44) have no tool change -> their 0x200 corner starts from
  the previous op's stored end point (measured: millturn op 2's corner (Z 1.082, X 0.79072) = (op 1's last Z, op 2's first X)). lathe.mcam_8 op 2
  (tool 2 after tool 1) has one -> prev = home -> the at-home branch of 4.1 (flag 0x1000, WriteHomePosPts): not a 0x200 case.
- **`LATHEPROJECTCLASS::ComponentsDefined 0x18010c570`**: 1 when any of the project's boundary polygons `bCompBdrys[0 .. 5]` is defined; the table is
  {0, 2, 4, 6, 8, 10} (initialiser `FUN_1800c8da0 0x1800c8da0`, also bGrCompBdrys {0x1b, 0x1d, .., 0x25}). Polygon 0 / 2 = the left / right stock
  (lathe.md 7.2, StockDefined), 4 / 6 the chucks: **a machine group with a stock makes it 1** [U: from the polygon roles; the run-time load is
  GetComponentsFromDb]. Both local parts define a left stock (lathe.mcam_8 LBDRY 75, millturn 1816).
- **`TOOLPATHOPCLASS::CalcRapidPts 0x1801d8dd0`**: ComponentsDefined 0 -> `BreakRapidMove` (4.6). Else: with the top turret the TOOLPATHOPCLASS
  polygons 0xc / 0xe / 0x10 (bottom: 0xd / 0xf / 0x11) must all be defined (else 0 points); then, unless `p2Equal(from, to, +0x1b8)` or (the move is
  shorter than 2 * +0x1b8 in x or y and `CheckMoveNoCut`), `CalcRapidPtsOdId 0x1801d8fa0` (OpType < 2) or `CalcRapidPtsRhLh`. `CalcRapidPtsOdId`:
  `QuickTestRapidMove` for the op type and the other type - both pass -> BreakRapidMove's corner, returning `|dy| >= tol` as the count; otherwise
  tool-orientation variants (orient 1 / 4 / 5 / 8 -> type 2, else 3), `GetYCoord`, `CheckRapidMove` and the turret / direction corner rules.
- **NOT DECODED (why the start rapid is not ported, 2026-11-28)**: `QuickTestRapidMoveOdId 0x1801de230` / `RhLh` (they translate and stretch the
  tool polygons 0x12 / 0x13 - `BOUNDARYCLASS::Translate` / `Stretch` in mcmachinedef.dll - and test them against the component polygons),
  `GetYCoord 0x1801dd3a0`, `CheckRapidMove 0x1801d9d40`, `CheckMoveNoCut 0x1801d9a70`, and where the TOOLPATHOPCLASS polygons 0xc .. 0x13 are built.
  With a stock defined every local op goes through them, so writing BreakRapidMove's corner would be a guess.
  -> 2026-11-28 (branch lathe-rapids): decoded and ported, 4.8.

### 4.8 The component branch of the start / end rapids (2026-11-28, branch lathe-rapids; port viewer/lathe_rapid.c, lathe_bdry.c, lathe_toolgeo.c) [D unless marked]
Sources: decomp/mclathe_all.c (TOOLPATHOPCLASS, TpOpClass.cpp), decomp/mdef_bdry_deep.c + mdef_boundaryclass.c (mcmachinedef BOUNDARYCLASS,
Ghidra `~/mastercam-re/ghidra_mdef` program `mdef`, DumpDecomp depth 6), decomp/mdef_lrapid.c (OpActiveSpindle, RemoveWCSOriginFromPt,
lathe_to_XY, RapidFeedrate), decomp/mdef_toolchgpos.c (GetToolChgPos), decomp/mccore_lrapid.c (op_is_lathe / op_is_notool / op_is_oldnci /
is_turret_top). Polygon numbers are BOUNDARYCLASS polygon indices (0x4b polygons, 0x68 bytes each, the class pvBdryMgr shared by
TOOLPATHOPCLASS +8, LATHETOOLCLASS +0xa50 and LATHEPROJECTCLASS +0: the InitClassPtrs of each). The polygons are in **scaled** units
(MathScale = BOUNDARYCLASS +0x18 = 1000, InitTolerances 0x180037620): every caller multiplies its p_2d by MathScale before Translate / Stretch.

**Polygons**
- 0 / 2 / 4 / 6 / 8 / 10 = the components (bCompBdrys, FUN_1800c8da0): `GetComponentsFromDb 0x18010d120` loads component k (k = 0 left stock,
  1 right stock, 2 left chuck, 3 right chuck, 4 tailstock, 5 steady rest: by use of GetCurBoundaries / TailstockDefined / the group fields)
  from the lathe_bdry entity whose id is the op's +0xb40 / +0xb44 / +0xb48 / +0xb4c / +0xb50 / +0xb84 (an op's) or the machine group's
  +0x16ac / +0x16b4 / +0x16bc / +0x16c4 / +0x16cc / +0x16d4: GetFrom_lbdry(2k), EndptsOK, StartBdryAtXYLimit(2k, 0, 1), Mirror(2k -> 2k + 1)
  (the mirrored half: 1 / 3 / 5 .. "\x01\x03\x05\a\t\v"), Scale(2k -> 2k + 0x1b, 1 / MathScale) and Mirror(2k + 0x1b -> 2k + 1 + 0x1b) (the
  graphics copies), Valid -> Validate / Invalidate. Which op's: `GetPrvOpBdrys 0x18010dc40` -> `GetPrvOpBdrysOpIdn 0x18010deb0` = the last op
  before this one in the active lathe group with lathe boundaries (+0xb40 / +0xb44), else the group's. Called by lathe_toolpaths_start
  0x18019fe10 (every regeneration) and the CTpLatheClearance passes.
- 0xc / 0xd (top / bottom turret) = the tool outline, 0xe / 0xf = it offset by LATHETOOLCLASS +0xb78, 0x10 / 0x11 = offset by +0xb80
  (`LATHETOOLCLASS::DefineToolBoundary 0x18017ca50`: GetFromBdryEnts(0x16, the tool's entities +0xb08 / +0xb60, Orient(0,1,0)),
  Scale(0x16 -> 0xc, MathScale), QuadrantArcs, EndptsOK, the clearances raised to >= 0.001 in / 0.02 mm, OffsetCtour(0xc -> 0xe, S * b78),
  OffsetCtour(0xc -> 0x10, S * b80)). Built by `LATHETOOLCLASS::MakeGeo 0x180184c70` -> MakeGTBToolGeo / MakeLToolEnts / PositionGeo /
  MakeInsertnHolderTPEnts (the insert + holder outline; lathe_toolgeo.c), called by `TOOLPATHOPCLASS::CheckToolChange 0x1801da1b0` in lwr_sof
  (3.1 step 2), WriteHomePosPts and Cnc::Tool::MakeLToolGeo 0x1801c1400. The clearances b78 / b80 = the machine group's +0x1698 / +0x16a0
  (`SetToolClearanceValues(op_group *) 0x18015ad40`; no group: 0.05 / 0.01 in, 1.25 / 0.25 mm), kept only when >= 0.001 in / 0.02 mm - 1e-12
  (`SetToolClearanceValues(double, double) 0x18015acd0`).
- 0x12 = a translated copy of one tool polygon, 0x13 = 0x12 swept along a vector (`Stretch 0x18003c960`: the entities and their translated
  copies, FUN_180155ea0 / FUN_180156090 join them, `FindOuterBoundary 0x180157a00`; a vector shorter than BOUNDARYCLASS +0x28 = 0.001 in /
  0.025 mm is a plain Translate). 0x16 = scratch (the extent box of MakeExtentBdry).

**Tests**
- `RapidPointClear 0x1801df0c0` = 1 when `B2InB1(k, 0x13)` is 0 for k = 0 .. 11 (B2InB1 0x18002f630: the extents overlap
  (B2RectInB1Rect) and a vertex / an intersection midpoint of one lies inside the other (TestPoint == 2)).
- `ToolIntersectsComponent 0x1801e0c40(p)`: Translate(0xc + !top, 0x12, S * (p - WCS origin)); the first k in 0 .. 9 with B2InB1(0x12, k), else -2.
- `CheckMoveNoCut 0x1801d9a70(a, b)`: p2Equal(a, b, +0x1b8) -> 1; else the outline 0xc / 0xd at a swept to b, RapidPointClear.

**`CalcRapidPts 0x1801d8dd0(from, to, type, out1, out2)`** (the 4-argument overload 0x1801d8d60 uses type = OpType(true)): ComponentsDefined 0
-> BreakRapidMove (4.6). Else 0 when polygon 0xc / 0xe / 0x10 (top; bottom 0xd / 0xf / 0x11) is not defined, when p2Equal(from, to, +0x1b8), or
when the move is shorter than 2 * +0x1b8 in x or in y and CheckMoveNoCut says it is clear. Then type < 2 -> `CalcRapidPtsOdId 0x1801d8fa0`, else
`CalcRapidPtsRhLh 0x1801d94c0` (-1 -> CalcRapidPtsOdId with OpType(false)) [D, ported 2026-12-17].
**`CalcRapidPtsOdId`**: out1 = out2 = 1e30. If `QuickTestRapidMove(type)` and `QuickTestRapidMove(type == 0)` (the other of OD / ID) both pass:
**BreakRapidMove's corner** (4.6; returns its 0 when it gives none, else |dy| >= tol). Only the first passes: its corner, count |dy| >= tol. The first
fails: with |dy| >= tol and type == OpType(true) the other type's QuickTest passing gives its corner; otherwise the tool-orientation type
(Orient 1 / 4 / 5 / 8 -> 2, else 3) QuickTest - QuickTestRapidMove sends types 2 / 3 to QuickTestRapidMoveRhLh, then
the same with +0x250 = 0, then GetYCoord (type / the other) -> up to two points at the found X and CheckRapidMove on each leg [D, ported, not reached].
**`QuickTestRapidMoveOdId 0x1801de230(type, from, to, &corner)`**: false when |dx| < 2 * +0x1b8. The polygon for the Z legs: +0x250 == 0 or |dx|
< 2 * b80 -> the outline 0xc (offset 0); |dx| >= 2 * b78 -> 0xe (offset b78); else 0x10 (offset b80). |dy| < tol: one Z leg from (from.x +- off,
from.y) to (to.x -+ off, to.y) (the offset shortens the leg at both ends). Else X first when (type 2: to.x <= from.x; type 3: from.x < to.x;
types 0 / 1 moving away from the axis (from.y < to.y): top and type 0 or bottom and type 1; moving in: the opposite): the X leg is the outline
0xc at (from.x -+ +0x1b8) from from.y to to.y, then the Z leg at to.y -> corner (from.x, to.y); Z first: the Z leg at from.y, then the outline 0xc
at (to.x +- +0x1b8) from from.y to to.y -> corner (to.x, from.y). Each leg = Translate(poly, 0x12, S * start), Stretch(0x12, 0x13, S * end -
S * start), RapidPointClear.
`GetYCoord 0x1801dd3a0` / `GetODYCoord 0x1801dc4e0` / `GetIDYCoord 0x1801dbb40` (the X of a Z leg above / below every component between the
two Z: GetMinY / GetMaxY of the components over [min x + d, max x - d], d = +0x1b8 (or |dx| / 3), minus the swept 0xf / 0xe outline's extent and
+0x160 = 0.002 in / 0.05 mm (InitTolerances)) and `CheckRapidMove 0x1801d9d40` (the outline 0x10 / 0x11 from a + (b - a) * (b80 + +0x1b8) / |b - a|
swept by b - a: the decompile re-stores the full vector after subtracting the shift, l.336285) are ported but only reached after RhLh.

**`CalcRapidPtsRhLh`** (types 2 face / 3 back): CalcRapidPtsOdId with x and y swapped: the other type is 3 / 2; counts are |dx| >= tol; the
tool-orientation type is 0 for Orient 1 / 2 / 5 / 6, else 1; then `GetXCoord 0x1801dd0d0`: `GetRightXCoord 0x1801dc9d0` (type 2) / `GetLeftXCoord
0x1801dc1a0` (type 3) look at the active spindle's stock only (bCompBdrys2[0 / 1]: GetMaxX 0x180034c60 / GetMinX 0x180035a40 between the two heights), then
the leg along X at that Z and the leg to it must be clear; two points (z, from.x), (z, to.x). The last resort is one corner: type 2 (from.z, to.x) when
from.z > to.z, else (to.z, from.x); type 3 the other way round. Every leg is checked with CheckRapidMove.

**Start of the op (add_rapid_from_prev_pt, 4.1) with components**: not at home -> add_rapid_pts -> CalcRapidPts as above (n == -1 ->
FUN_1801147c0's detour [N]); at home -> ToolIntersectsComponent(first point) must be -2 (else warnings 0x194a .. 0x194d, op fails), then
`WriteHomePosPts 0x1801e0f90(op, 1, home, first point, &fmt+0x293c = 1)`: GetCurBoundaries 0 or op[0xb3c] == 0 -> 1, nothing; MakeGeo;
+0x168 := 0xc + !top; `GetClearInitPoint 0x1801db500(first point, 1)` = the outline +0x168 translated to the point (polygon 0x13),
RapidPointClear: clear -> 0x464 and the point kept (not clear: the user is asked for a point, FUN_18000b3c0 / point_proc_2d [interactive, refused]);
`CalcHomePosPts(home, first point)`; the points this+0x1c0.. (count +0x240) written **last to first** as G0 with flag 0x1000; -1 -> the
dialog loop again [refused].
**End of the op (`SendLToolHome 0x180114f90`, 4.5) with components**: `WriteHomePosPts(op, 0, home, prev_nc_pt, &0)` -> CalcHomePosPts(home, last
point) (no GetClearInitPoint), failure -> FUN_180113f20's dialog [refused]; then each point first to last as G0 flag 0x800 (param_3 = 0 from
every bnci_* caller, e.g. CLRoughTp::bnci_lrough l.202184). No move to the home position itself (the tool change is the post's).
**`CalcHomePosPts 0x1801d84f0(home, target)`**: count := 0; a = home, e = target (WCS origin removed); +0x168 / +0x169 = 0xc / 0xe (+ !top);
+0x16d = OpType(false); -1 when 0xc or 0xe is undefined; `GetCurBoundaries 0x1801dba50` 0 -> 0 (it picks +0x16a = the stock of the op's
spindle: left 0 / 1 (by YStatus) when OpActiveSpindle == 0 and polygon 0 is defined, else 2 / 3; +0x16b the chuck 4 / 5 or 6 / 7); the stock
half on the tool's side (top: YStatus 1) is mirrored in when needed (asserts 0x1371 / 0x1376); `MakeExtentBdry 0x1801dd9b0`: polygon 0x16 =
the box (min x - c, -(max y + c)) .. (max x + c, max y + c) over +0x16a / +0x16b / +0x16c, c = S * b78; the outline 0xc at the target swept to
the home position: when it meets the box (B2InB1(0x16, 0x13)) the corner points come from `GetVirtualPoint 0x1801dcd20` (param 1 = home, 2 = target;
OD: y = max (bottom turret) / min (top) of the two y; x = the home's, or when it is outside the box (scaled) the box edge on its side minus the
outline 0xc's opposite extent; ID (2026-12-17): ComputeWeirdIDCase 0x1801da260 for a back-boring bar, else the lower / higher of GetMaxIDRapidY / GetMinIDRapidY;
a tailstock: y at least 1.1 x clearance +0xb78 off the center there, polygon 8, or its mirror 9 for a bottom turret) and CalcRapidPts(target, virtual point) with the fall-backs of l.335390-335440 (the other op type, the box's
end, OpType(false / true) from the target to home), the corner rule of l.335445 (OD, 2 points: the second dropped unless it is beyond the home
y on the tool's side); then `RapidAroundOtherSpindle 0x1801deee0` (only when the other spindle's stock / chuck or the tailstock exists).

**Previous point, home**: `init_prev_lathe_prms` and `lwr_tc` as 4.7; `FUN_1801140f0` as 4.4 (records 0 / 1: (X, Y, Z) at +0x20 -> (Z, X); 2 / 3:
+0x20 / +0x28 / +0x30 = (X, Z, -Y) -> (Z = +0x28, X = +0x20); 81: the point at +0x88; 1000 .. 1002: the op's +0x870 / +0x878; 200 / 201 / 902:
own lines [refused]). `get_lhome_pos_sys` op[0x868] == 0 -> `CCNCMachine::GetToolChgPos 0x180069b20(op, out, 2, NULL)`: the op's axis
combination's ToolChgPos (CAxisCombination::GetToolChgPos 0x1800143b0: MachinePosition this +0x1ec8 + 0x308 * metric, axes 1 / 2 / 3 at +0x100 /
+0x120 / +0x140), built by the CAxisCombination ctor 0x1800109e0 from the machine_position structs at this +0x80 / +0x370 = record body +0x78 /
+0x368: **axes = body +0x170 / +0x190 / +0x1b0 (inch), +0x460 / +0x480 / +0x4a0 (metric)** [D; measured: lathe.mcam_8 combination 42: 10 / 5 = the
stored 1002 home field X 5 Z 10], plus the view origin (AddWCSOriginToPt3D).
`OpActiveSpindle 0x1800f7b50` (mcmachinedef) = `CCNCMachine::ActiveSpindle(PartGroup of the op's combination op +0x11bc) != 0` (0xff "none"
counts as 1). `LATHEPROJECTCLASS::OpType 0x18010f9c0` (+0x1c = 0: the registry value "Use X4 lathe tool collision method" under
...\Configurations\Variables\Toolpaths, read by InitClassPtrs 0x18010e710, is absent from the user's hive -> 0): Rough 0x3c by op +0x11c0, Finish
0x3d by op +0x1348 (`OpTypeFromCutDir 0x18010fcc0`: 0 OD, 1 ID, 2 / 3 face directions (with param false: by turret and Orient)), Drill 0x40 -> 1,
Face 0x42 -> op[0x1210] != 0.
**Post passes**: `AdjustLatheClearanceMoves 0x180208b90` (Backplot, batch post, setup sheet): 4.9.
`AdjustHomeClearanceMoves 0x180113a90` is called by the op regeneration FUN_1801047d0 (mccore, decomp/xformop/xform_assoc.c l.25240): for the previous lathe op of the group (FUN_180114690) it strips (same tool, FUN_1801154a0) or rewrites (FUN_180113580) that op's home clearance moves [N: not ported].
**The stock is cut while the op is written** [D]: every `gr_lin_move` runs `CLNciFmt::update_boundaries_linear 0x1800c14d0` (components defined
and op[0xb3c]): `TOOLPATHOPCLASS::ToolDiffRapid` (G0, the start point moved 0.002 in / 0.05 mm along the move) or `ToolDiffLin(1, ..)` (feed)
subtract the swept tool from the stock polygon (`ToolDiffLinArc 0x1801e03a0`: Stretch / ArcStretch, B2CutB1, DiffB1B2) and a hit on another
component -> `PostToolCrashPrompt`. So SendLToolHome works on the stock as cut by the op. `CLatheOpsToBdrys::ProcMove 0x1800d4970` replays a stored
NCI section through the same ToolDiffRapid / ToolDiffLin (the op's after-stock boundaries). (2026-11-28, user decision Q-LR1: ported.)
The switch is `update_lbdrys_for_op` (mccore): the op regeneration FUN_1801047d0 (decomp/xformop/xform_assoc.c l.25235-25252) runs
`AdjustHomeClearanceMoves(op)`, `GetPrvOpBdrys(op)`, `MakeLToolGeo(op)`, then `update_lbdrys_for_op = op[0xb3c]` (param_1 + 0xbcc, the op at
param_1 + 0x90); when 0 it loads `GetCurOpBdrys(op)` (the op's own stored boundaries, 0x18010d770) and ToolDiffLinArc returns -1 at once
[not ported: refused]. Every local lathe op has op[0xb3c] = 1. `ToolDiffLinArc` [D, ported]: the tool outline 0xc / 0xd at the move's start,
Stretch (line; a component of the vector below tol * 0.1 / MathScale is zeroed) or ArcStretch (arc, the arc scaled) -> 0x13, kept in 0x14; for
each component pair k = 0, 2 .. 10 that is defined: the half on the tool's side (YStatus / TopTurret) is aligned (StartBdryAtXYLimit, with
cur_op +0x541 swapped for the op's own spindle's stock when +0x242 says so), DiffB1B2(half, 0x13), 0x13 restored, the half mirrored to the other,
DiffB1B2(other, 0x13); a cut is legitimate only for the op's own stock (feed moves: the spindle's stock halves are struck off the crash list, and for
an ID op whose tool is not type 4 the half on the tool side is put back - l.340409-340450); the graphics copies +0x1b rescaled. Result -2 nothing,
-1 the stock cut, >= 0 a crash: `PostToolCrashPrompt 0x1801ddd60` -> FUN_18000b8e0 asks (dialog 0x992, skipped in the testing system's
"ToolCollision" mode): control 0x590 goes on (1: the record is written, the stock stays as cut), 0x52c stops the toolpath. The port goes on and says so
in the op's warning (2026-12-17; tien.mcam id 15 - a pull-back of 0.05 mm flush with the slot's walls counts as one - is stored complete). ToolDiffRapid: ToolDiffLin(0, ..) then, when nothing was met and
+0x250, ToolTouchesComponent(end). `SetCutoffState 0x1801df290`: +0x242 = 1; feed moves of 0x3d / 0x3e / 0x43 / 0x44 / 0xdd: op[0xb80]; Face 0x42
by LHTool 0x180150bf0 (Orient(0, 1, 0) = 2, 3, 6, 7): +0x242 = 0 when op +0x541 is 0 with a left hand tool or 1 with another [D, ported 2026-12-17].
Check (entity counts): after replaying the generated moves, the cut stock polygon has as many entities as the op's own stored after-stock
lathe_bdry record (op +0xb40): lathe.mcam_8 op 1 11 (170), op 2 right stock 5 (175); millturn op 2 14 (2122), 4 23 (2126), 5 21 (2128),
8 33 (2132). 2026-12-17, geometry too (`cam_cli PART fileop N --stock-after`, in lathe_stored_test.sh): all six copies have the same entities as Mastercam's,
within 1e-12, for 38 of the 40 local ops (not: tien 16, a thread; millturn 7, refused). A cutoff with op +0xb80 = 2 needs CLCutoffTp::make_cutoff_toolpath
0x1800220e0's CopyGeo first: the own spindle's stock halves (0 / 1 or 2 / 3; the other's when the own is not defined) go to the other spindle, +0x242 = 2
then cuts them back from the far side: the cut off part stays, as the other spindle's stock (TUTORIAL #1 op 16) [D, ported].
The tool lookup behind op +0x544 [D, user decision Q-LR4]: SetInfo(NULL, slot) -> GetInternalToolSystem() vtable +0x20 = ToolSystem
FUN_180a9b440 (mccore vftable 0x180e600b8) -> vtable +0x210 FUN_180a9b8a0 -> the part's TlMgr (+0x1c8) `TlMgr::LatheIDBySlot 0x1807427d0`:
the first lathe tool whose `TlObject::GetSlot` equals the slot, its TlID; FUN_180a93840 takes that id from the tool map only as a TlToolLathe
(decomp/mccore_toolsys_get.c, mccore_toolsys_id.c, mccore_tlmgr_slot.c). The lathe colours of MakeEntList [D, Q-LR2]: config 5014 / 5016 / 5018
(mccore FUN_1801d3400), defaults 116 / 138 / 14 (FUN_1803ba970). cutter_comp_2d's hint `&v_z` [D, Q-LR3] = mccore 0x181371c98 = (0, 0): past the
raw size of .data (zero-filled), never stored to.
`CLNciFmt::GetPlungeDirection` for opcode 0x40 (Drill): `(op[0x541] != 0) + 2` [D].
`QuickTestRapidMoveRhLh 0x1801de890` (types 2 / 3) [D, ported]: |dy| < 2 * +0x1b8 -> false; polygon for the X legs: +0x250 == 0, or |dx| < 2 * b80,
or |dy| < 2 * b80 -> 0xc (offset 0); 2 * b78 <= |dy| -> 0xe (b78); else 0x10 (b80). |dx| < tol: one X leg shortened by the offset at both ends. Type 3:
from.x < to.x -> X first at from.x + +0x1b8; from.x > to.x -> Z first. Type 2: from.x < to.x -> Z first; from.x > to.x -> X first at from.x - +0x1b8.
X first: the X leg (that polygon) from from.y to to.y, then the outline 0xc at to.y +- +0x1b8 (type 3: + when from.y <= to.y; type 2: - when
from.y < to.y) from from.x to to.x -> corner (from.x, to.y). Z first: the outline 0xc at from.y from from.x to to.x shortened by the X-leg
polygon's offset, then that polygon at to.x from from.y to to.y (shortened) -> corner (to.x, from.y).

**Port (2026-11-28, viewer/lathe_rapid.c + lathe_bdry.c + lathe_ccomp2d.c + lathe_toolgeo.c; cam2d.c gen_lathe_rough / finish / drill / face)**
Ported: everything above marked [D, ported] plus CalcRapidPts / OdId / QuickTest OdId and RhLh / CheckMoveNoCut / RapidPointClear /
ToolIntersectsComponent / BreakRapidMove / GetPlungeDirection (0x3c / 0x3d / 0x47 / 0x48 / 0xd2 / 0xd3 / 0x40) / CalcHomePosPts / GetVirtualPoint
(OD) / MakeExtentBdry / GetCurBoundaries / RapidAroundOtherSpindle / GetClearInitPoint (first pass) / WriteHomePosPts / SendLToolHome /
add_rapid_from_prev_pt / add_rapid_pts / init_prev_lathe_prms / lwr_tc / FUN_1801140f0 / get_lhome_pos_sys (868 = 0 / 1) / GetPrvOpBdrys /
GetComponentsFromDb / OpType / OpActiveSpindle / TurningOpUsesBAxis; the BOUNDARYCLASS methods (lathe_bdry.h), cutter_comp_2d 0x180167d50 +
OffsetCtourRec 0x1800e8640 (lathe_ccomp2d.c), the GTB tool outline (lathe_toolgeo.c: types 0 / 3, inserts C / D / E / M / V, the standard holders,
the B-axis SetOpAngles branch), the stock cutting above. Not ported (each refused with a message; the cut moves are kept and the message is the
op's warning): op[0xb3c] = 0 (GetCurOpBdrys); a start / end reference point (op +0x150 / +0x292); custom tool outlines; FixBdry's fillet repair (mccadutil simple_fillet_gt - an exact fillet passes); views other than Top. Debug: LATHE_RAPID_DEBUG=1 / 2
prints the QuickTest legs / CalcHomePosPts decisions and the stock entity counts before / after the replay (3: the cut stock) (ours).

`CLNciFmt::GetPlungeDirection 0x1800bcb30(op, y_from, y_to)` (static; per opcode): opcodes 0x3c / 0x3d / 0x47 / 0x48 / 0xca / 0xd2 / 0xd3: s = op+0x11c0 (0x3c, 0xd2, 0x47, 0x48), op+0x11c2 (0xca) or op+0x1348 (0x3d, 0xd3); s == 2 -> 2, s == 3 -> 3; s == 0 / 1 with tool type op+0x4b8 in {1, 2} -> 1; with type >= 5 or 0: compares |y| after `RemoveWCSOriginFromY`: if |y_from| <= |y_to|: s == 0 -> `y_to > 0`, s == 1 -> `y_to <= 0`; else the same with y_from; otherwise (types 3 / 4) -> 0. Opcodes 0x3e / 0x44 / 0xd0 / 0xd4: groove angle op+0x11f0 (deg, tol): -90 -> 0, 90 -> 1, 0 -> 2, 180 -> 3, else by tool type (the tail of the function: 1 / 2 -> 1, 3 / 4 -> ... [N], function read to this point); opcode 0x42 (formats/lathe.md 6.5): stock face != -1 ? 3 : 2. Other opcodes: the remaining cases of the switch [N].

**ID moves, drill cycles, threads (2026-12-17)**: an ID op's `GetVirtualPoint` uses ComputeWeirdIDCase 0x1801da260 (a back-boring bar: 0x18010b550, 0x180111a60)
and the XY limits of BOUNDARYCLASS (`StartAtXYLimit`). `wr_ldrill_cycle 0x1800c2150`: a depth equal to the stock's extreme Z at X 0 (GetMinX of polygon 0,
op +0x541: GetMaxX of polygon 2) is cut 1e-7 past it; the cycle's end point is its **clearance point** (record 81 +0x88 .. +0x98; `GetLastOpToolPt 0x18020a2b0`), not the
depth: the end rapids and the next op start there. `wr_thread_cycle 0x1800c2c50` cuts the stock at some of calc_thd_pts' 0x1800be7c0 points only (the first one or
two teeth, the root points of the last six, the way out): lathe_thread.c lathe_thread_cuts; the tool outline is THDINSERTCLASS::MakeGeo 0x180185690.
**millturn.mcam_8 op 8** (ID Finish): the rule writes one end G0 (Z 1.032, X 0.12) that the stored op does not have, and the stock stored after the op was not cut by
it either - the same as lathe.mcam_8 op 2 (Q-LR5): the computed move is kept, the op is listed as DIFFERS. Read: `SendLToolHome 0x180114f90` works on the op of the main list
and writes nothing when that copy's +0xb3c is 0; `AdjustHomeClearanceMoves 0x180113a90` (regenerating the next op) takes the 0x800 moves out when the next lathe op
keeps the tool and writes them again when it changes. Neither explains the stored ops (op +0xb3c = 1, the tool changes), so nothing was adapted.
Traced again 2026-12-17 (Q-LR5, section 4.11 step 6): the cause is not in the 2017 code; the files are converted from older versions.

### 4.9 The clearance pass: CTpLatheClearance (TpLatheClearance.cpp) [D, ported 2026-12-17: lathe_rapid.c clearance_pass]
`AdjustLatheClearanceMoves 0x180208b90` -> `CTpLatheClearance::AdjustLatheClearanceMoves 0x180208c00` rewrites the **stored NCI** of lathe ops. Called by
Backplot (`COpMgrTree::BackplotSelected 0x180352030`, after the dirty operations warning), by the batch post (mcmill `CBatch::PostSelOps 0x180023500`) and
by the setup sheet (mccore `setup_sheet 0x180341050`); **not** by Verify (`COpMgrTree::VerifySelected 0x180368c80`) and not by a regeneration. It does not
mark the op dirty: the section is moved to the end (MoveOpBnciToEOF), its G0 records taken out / added, the op's section positions (+0x80 / +0x84)
updated (UpdateListAndDB(.., false, true)) - so the next save has the changed toolpath. Its list = the main op list without the
ops whose op +0xe8 != 0 (not posted) or **op +0x95 == 0 (not selected in the Operations Manager)**, sorted (SortOperations(6)). So the stored
approach / retract of an op depends on which ops were selected when the user last ran a backplot / batch post / setup sheet. Ops that are
dirty (+0x94) are skipped by FindLatheToolChanges and UpdateClearanceMoves. (An earlier text here had the
test the wrong way round and said the local parts are untouched.)
1. `FindLatheToolChanges 0x1802093c0`: the ops without a tool are skipped (`op_is_notool(c, 0)`, the lathe misc ops 0xe6 .. 0xec without tool). Per op
   with a tool, against the one before it: a tool change unless both are lathe ops of the same machine group with the same op +0x11b8, the same
   tool library name (+0x170, 0x103 characters, case ignored), no forced change, the same tool number op +0x2e0, and the same slot +0x544 or the same
   turret side (`CompareOpsTC 0x180208d20`). Forced (`SetForceToolChangeStatus 0x18020b470`): op +0x289, or - walking back in the machine group over
   the misc ops - the same tool number on the same turret +0x540 with another spindle side +0x541 or **a misc op in between**.
   Approach: 1 from home (a change, or the first op), 2 from the previous op, 3 suppressed (previous op +0xb92). Retract of the previous op: 4 to home,
   5 to the next op, 6 suppressed. The last op: 4 (6 with +0xb92).
2. `UpdateClearanceMoves 0x18020c310` per op: both changed -> `FixApproachCFlags 0x180209810` (the last leading G0 of the first 0x1000 / 0x200 run
   before a cut: flags 0); approach: the leading run of G0 with flag 0x1000, then 0x200, deleted (`StripApproachFromHomeMoves 0x18020b890` /
   `..FromPrevMoves 0x18020bb40`), then 1: CalcHomePosPts' points in reverse order, flag 0x1000 (`AddApproachFromHome 0x180207cb0`, the stock before the
   op), 2: CalcRapidPts from the previous op's last point, flag 0x200 (`AddApproachFromPrev 0x180208180`), 3: nothing.
   Retract: the first run of G0 with flag 0x800 deleted (`StripRetractClearanceMoves 0x18020bdf0`), 4: WriteHomePosPts' points, flag 0x800
   (`AddRetractToHome 0x1802086b0`: the op's own after-stock; not for a Cutoff with op +0x11d8 = 0; a failure of CalcHomePosPts writes nothing and is
   not reported).
Measured: TUTORIAL #1 TURNING TOOLPATHS.mcam op 16 (Cutoff): stock / chuck misc ops 7 - 15 between it and op 4 force a tool change, so the 0x200
corner of its generation is gone (8 stored moves); in the .mcx-9 of the same part no op is selected and op 18 keeps the generation's moves.
3. `UpdateToolChangeRapid 0x18020c600` (after an approach was made again): the 1000 .. 1002 record's point (+0x58) = the first tool point after it (0 / 1:
   +0x20 ..; 2 / 3: +0x20, +0x30, +0x28; 81: +0x88 ..; another record: an assert).
The port: the app runs it when Backplot opens (cui_backplot.c bp_start -> cui_latheask.c lathe_clearance_backplot -> lathe_rapid.c lathe_clearance_ops) on the
selected, posted, clean lathe ops in program order: a stored op's section is rebuilt (kept records byte for byte, an added G0 = a copy of one of the
op's own G0 records with its point and flags; measured in the four test parts: the G0 records of an op differ only in +0x10, the point and +0x40) and
goes into the next save, an op computed here gets its moves changed. The part counts as changed when a section changed. Refused, the op left as it
is, with a message: a tool plane with an origin, a Thread computed here, an op whose section has a 0x410 record. A project file (.mcamui) keeps the
result (2026-12-17, cui_latheask.c lathe_moves_write / _read): `LATHENCI id n` + `NH` lines = a stored op's changed section, `LATHERAP` + `LR` lines = the
rapids before the first and after the last cut of an op computed here, put back on its recomputed moves when the moves from its first to its last cut
are the same; a part save (Save As .mcam) writes the changed section (mcam_saveops.c, nci_regen) and our ops from their moves, as Mastercam's save
keeps the stored NCI. The post (2026-12-17): `CBatch::PostSelectedOperations FUN_180023fa0` asks the NC name (Cancel: nothing) and then, per NC file
name (op +0x170, case ignored), selects that file's ops only (OMunselectOpIds / OMselectOpIds) and runs `PostSelOps FUN_180023500`, whose first call is
AdjustLatheClearanceMoves - before any op is posted. The app: post_ops (cui_ops.c) after the NC file question, lathe_clearance_post (one pass per NC
file name with that file's ops as the selection); a lathe post itself is still refused afterwards (nc_post.c, user decision P4), so the pass only
changes the ops' stored toolpath; the Mastercam-post path (post_ops_mp) refuses lathe machines before it. Mill / router ops are never in the pass
(postreg: the 16 reference programs unchanged). The setup sheet (`setup_sheet 0x180341050`: the pass after the "no op selected" check) is not
in the app (the menu entry only): to be added with it. cam_cli (no Backplot) runs the pass after the generation of an op the part
stores as selected (lathe_clearance_at_gen), since the stored NCI it is compared with went through one; the app does not.

### 4.10 The questions while a lathe toolpath is computed [D, ported 2026-12-17: lathe_rapid.c lr_ask, cui_latheask.c, viewer-qt latheaskdlg.cpp]
**Tool collision**: `PostToolCrashPrompt 0x1801ddd60` -> FUN_18000b8e0 (dialog 2450 "Tool Collision", the tool drawn at the place). Texts mclatheres 701
"Tool collision with stock! Continue writing toolpath?", 702 chuck, 703 tailstock, 704 steady rest; buttons OK (the default) and Cancel (also Esc).
Also while regenerating. OK: the toolpath goes on. 737 / 738 (the other spindle's stock): a message only, then as Cancel. In the testing system: goes on.
**No way clear of the components**: FUN_18000b3c0 (dialog 2449 "Tool Clearance Violation", "Rapid move violates tool clearance boundary!"), buttons
Select New Point (0x464), Ignore Warning (0x4c8), Quit Toolpath (0x52c), no default. Asked by `GetClearInitPoint 0x1801db500` (the home position),
FUN_1801147c0 (`add_rapid_pts 0x1800be1a0`, CalcRapidPts -1: the rapid between two points; only when the tool at the start point is clear itself) and
FUN_180113f20 (SendLToolHome, the end). Select New Point: prompt mclatheres 705 "Select new rapid position", then the test again with the picked point.
Ignore: the move is written as it is. The testing system answers Quit.
**Cancel / Quit**: the generator returns ok = 0. The op's old NCI is already deleted (bnci_delete_section 0x180085840), so the op has no toolpath and
stays dirty; `bnci_regenerate 0x180087bc0` posts mccoreres 5410 "ERROR - Error Regenerating Operation!" with the op and leaves its loop: the ops after it
are not computed.
**Without a user** (cam_cli, a script without `latheask:`): the testing system's answers - a collision goes on with a warning, a clearance violation
refuses the op. Script steps: `latheask:ok,cancel,select@X@Y,ignore,none,quit`, `latheaskleft`.
**Ours / not ported**: the tool is drawn as its outline lines; the order of the questions of one op can differ (the generator's clearance questions come
before its collision questions, Mastercam asks along the toolpath); the texts for a
point the pass moved itself (this +0x251) are not ported: the code that sets it was not found.

### 4.11 A lathe op's rapids in order (2026-12-17, the whole chain; [D] each step)
1. **Start point.** `lwr_sof 0x1800c00c0` writes the tool change / start records; `CLNciFmt +0x2940 = 1` (armed) and the previous NC point
   = the home position (op +0x868 / +0x870, `GetHomePos`; 4.4). Port: lathe_rapid.c lathe_rapid_apply (lr_open: the op list, the components, the tool).
2. **Approach (the generator's first move).** `wr_lin_move 0x1800c27c0` / `wr_arc_move` call `add_rapid_from_prev_pt 0x1800bdc90` first. Previous point =
   home: the start reference point (`calc_lathe_ref_pt 0x180115c10`, op +0x150; 4.2), then `CalcHomePosPts 0x1801d84f0` / `GetClearInitPoint 0x1801db500`
   (the corners round the components, flag 0x1000; no components: `BreakRapidMove`; 4.6 / 4.8). Previous point = the last op's end and armed:
   `add_rapid_pts 0x1800be1a0` (CalcRapidPts on the stock as cut, flag 0x200; 4.7). No clear way: the question (4.10, dialog 2449); a picked point
   replaces the target (param_4) and sets +0x293e = 1. Port: lathe_rapid.c (calc_home_pos_pts, add_rapid_pts_o, lr_ask, first_after_question).
3. **The first record after a picked point.** `CLEntryExit::enter_contour 0x18003f7d0` (Rough, Finish, Face, the Cutoff without clearance cut) hands a copy
   of its target, so with +0x293e = 1 its first record goes to its own point as a feed: the lead's feed (prm_lathe_ee_vec +0x58 'S' = op +0x310, 'R' = -|+0x50|
   per rev, else |+0x50|) when op +0x888 and the vector / arc / extension, else op +0x310. The second record (the contour start after a manual vector) is
   **not** changed: wr_lin_move's own add_rapid_from_prev_pt runs first and resets +0x293e to 0xffff when the previous point is not home, so it is code -1
   (rapid, no corner) when +0x49 (rapid lead) is set, else a feed. A Finish with entry points (`CutOnePass 0x180054430`: pass 1 a G0 to every entry point,
   later passes / `CutFinalPass 0x1800540d0` the last one, all before enter_contour, through wr_lin_move with code 0) asks for the first entry point: the
   picked point is written by wr_lin_move as a G0 and is stored into the chain's entry list (param_4 is the list element), so every later move to that entry
   point goes to the picked point. Port: lathe_rapid.c first_after_question, cam2d.c lfin_run (made again with the picked entry point), lathe_rough.c
   (code -1 / 1, not changed by a pick), lathe_groove.c enter_contour.
4. **Between passes / sections / chains.** `CutAllSections 0x180053b40` sets +0x2940 = 1 before every section, so each enter_contour (and the move to an
   entry point) runs add_rapid_pts from the last point: CalcRapidPts on the stock as cut so far, corners flag 0x200. Rough: RoughArea /
   do_semi_finish_pass arm it (lathe_rough.c can_rapid); Groove: lathe_groove.c add_rapid_from_prev; Finish (2026-12-17): lathe_finish.c fin_rapid with the
   components of lathe_touch_open (no machine group components: the plain moves, with a note on the op). Pass-to-pass rules of Dynamic Rough, Groove
   and Cutoff: lathe_dynrough.md, lathe_groove_cutoff.md.
5. **Retract and home.** Every generator ends with `SendLToolHome 0x180114f90(op, machine, 0)`: the end reference point (op +0x292, calc_lathe_ref_pt), then
   `WriteHomePosPts 0x1801e0f90` (CalcHomePosPts from the last point, all points flag 0x800). Nothing when op +0xb3c = 0 or GetCurBoundaries fails,
   CalcHomePosPts gives 0 / -1, or a Cutoff with op +0x11d8 = 0 (4.5). When the **next** lathe op is generated, `AdjustHomeClearanceMoves 0x180113a90`
   takes this op's 0x800 moves out (`StripHomeClearanceMoves FUN_1801154a0`: same tool) or writes them again (FUN_180113580: another tool).
   The only writers of 0x800 in mclathe 2017 are these three and AddRetractToHome (step 6); all use WriteHomePosPts / CalcHomePosPts.
6. **The clearance pass** (4.9): Backplot, the batch post (per NC file) and the setup sheet run `AdjustLatheClearanceMoves 0x180208b90` on the selected,
   posted, clean lathe ops: FindLatheToolChanges / CompareOpsTC decide approach 1 / 2 / 3 and retract 4 / 5 / 6, UpdateClearanceMoves strips and
   writes the 0x1000 / 0x200 / 0x800 runs again in the stored NCI, without making the op dirty. So a stored op's rapids are those of its generation as
   changed by the last pass run with it selected.
7. **Questions left.** (Q-LR5) lathe.mcam_8 op 2 and millturn.mcam_8 op 8 (both ID ops ending beside the right chuck) have no end 0x800 move; the 2017
   chain above writes one (G0 (3.7644, 4.032) and G0 (1.032, 0.12)) at the generation and again in the pass: op +0xb3c = 1 and stock copies stored
   (op 2: 174 .. 177, op 8: 2132 / 2133), CalcHomePosPts = 1 at both places (CalcHomePosPts' main branch, B2InB1(0x16, 0x13)), the next lathe op
   changes the tool (op 2 is the last op; op 8 -> C-axis drill id 11 -> lathe op 14 T3: CompareOpsTC = change -> retract 4). Without the move the
   straight way home goes through the chuck box (Z 3.97 .. 8.53, X to 4.03). The files are not 2017 files: header ent +0x6a = 12 3f 02 01 05 (major 18;
   2017 = 13 45, the X9 tutorial 12 41, tien = 14 4a (2018)), and they carry CNC Software's setup-sheet sample paths (`...\my mcamx9\Lathe\NCI\LATHE.NCI`,
   "Original Import File name" from McamX5 / X6 / X7 / X8 builds): converted from older versions up to a pre-release X9. No X9 / X8 mclathe to read,
   so **the cause is unknown**; any Backplot, post or setup sheet of these ops in 2017 writes the move, so ours is what 2017 would post. Bisect: millturn
   op 8 was "equal" before f640e34a only because the ID end moves (ComputeWeirdIDCase) were refused then. tien op 15's extra corner: rows 14 / 15 have one
   tool but two NC files (ttc.nci / ttc 2.nci): a tool change; the generation writes the 0x200 corner, the pass with op 15 selected takes it out (equal
   after that pass: MATCH-ALONE). The TUTORIAL op 16: the stock / chuck misc ops before it force a tool change (4.9).

The 40 stored lathe ops (tools/tests/lathe_stored_test.sh, 2026-12-17). Start / end = the stored G0 flags of the leading / trailing rapids
(0 = the generator's own move, 0x1000 home approach, 0x200 approach from the previous op / a corner, 0x400 clearance, 0x800 home, 0x2000 canned).
| part | op ids | kind | start / end | result | why |
|---|---|---|---|---|---|
| lathe.mcam_8 | 1 | Rough T1 | 0 / 0x800 | equal | the corner round the other spindle's stock (RapidAroundOtherSpindle 0x1801deee0) |
| lathe.mcam_8 | 2 | Rough T2 (ID) | 0x1000 0x400 / - | **differs**: ours + end G0 0x800 | step 7 (Q-LR5) |
| millturn.mcam_8 | 1 - 5 | Face, Rough, Drill, Finish x2 | 0 or 0x200 0x400 / - | equal | same tool / pass results as stored |
| millturn.mcam_8 | 7 | Rough T44 | 0x1000 0x400 / - | equal | the next op has the same tool: the home retract stripped (FUN_1801154a0) |
| millturn.mcam_8 | 8 | Finish T44 (ID) | 0x200 0x400 / - | **differs**: ours + end G0 (1.032, 0.12) 0x800 | step 7 (Q-LR5) |
| millturn.mcam_8 | 14 | Drill T3 | 0 / - | equal | |
| tien.mcam | 1 - 6 | Canned Rough T1 | 0x2000 0x400 / 0x400 0x2000 | equal | one tool: approach 2, retract 5 |
| tien.mcam | 16, 7 - 12 | Thread, Finish T3 x6 | 0 or 0x200 0x400 / - | equal | one tool; the pass with 11 / 12 (rows 12, 13) checked in lathe_ask_test |
| tien.mcam | 14 | Groove T5 | 0 / 0x400 | equal | |
| tien.mcam | 15 | Groove T5 | 0x400 / 0x400 | equal after the pass with it alone | two NC files: a tool change (step 7) |
| tien.mcam | 13 | Cutoff T9 | 0 / 0 | equal | |
| TUTORIAL ... .mcam (2017) | 1, 2, 3, 4, 6, 16, 21 | Face, Rough, Finish, Groove, Point, Cutoff, Face | 0 (16: 0 0x200 0) / 0 or 0x400 | equal | op 16: misc ops before it force a tool change |
| TUTORIAL ... .mcx-9 | 1, 2, 4, 6, 8, 18, 23 | the same | 0 / 0 or 0x400 | equal | no op selected in the file: the generation's moves |
37 equal, tien 15 equal after the pass with it selected, 2 differ (step 7).

## 5 What a port can write exactly now / open
**Can write exactly (field layout + source of every value):** `llin` 0 / 1 and `larc` 2 / 3 records (2.1); 1002 (2.2) with its first position taken from the first following record (4.3); `l4` dwell with the rev -> seconds rules (2.2); 200 / 201 (2.3, argument values per lathe_thread_drill.md); 81 / 82 (2.4); the start chain order (3.1) and field sources for 1011 / 1012 / 1014 / 1017 / 1013 / 1016 / 1003 / 1005 / 1008 / 1025 / 20800 (2.5). NCI X is the **radius**; the NCI point of a contour (x = Z, y = X) is `R_B (R_A^T (x, y, zorigin) + A.origin - B.origin)` = (X, 0, Z) for the measured tool plane. The first move of an op with no components and no reference point is the plain G0 (4.1); the last is nothing (4.5). A start reference point (op[0x150]) gives a G0 to it, then the `BreakRapidMove` corner, then the first move (4.1, 4.6).
**Open:** (a) DONE 2026-12-19 (2.5.1; 20000 is not written); the start chain 3.1 is ported (nci_write.c nciw_lathe_sof) and byte-identical
on the 2017 / X9 corpus parts up to the 1002 (its first point / home and the post text misc values taken from the stored records); (b) the lathe 1020 / 1013 offsets only partly listed (2.5), check against the mill versions before writing; (c) the meaning of the ten doubles of 82, and `CalcRapidPts` with components, `WriteHomePosPts` internals, `GetPlungeDirection` for the remaining opcodes (4.6); (d) who writes the lathe section's `-2` / `-3` records (not mclathe: the caller of `bnci_lface` etc., not found in the dumps); (e) the arc plane code 2 / (X, Z, -Y) permutation and the l4 `radius` argument are not checked against an NCI oracle; (f) the units are the part's (no conversion in any writer); sign of Z / X is whatever `XY_to_lathe` yields for the tool plane (the stored plane id 9 "LATHE UPPER LEFT 1" is measured, other planes refused by the port).
