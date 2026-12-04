# Multiaxis Rotary 4-Axis (opcode 46 = 0x2e): decode and port status (branch mx-rotary4, 2026-12-02)

User decisions M-1 (classic multiaxis ops first), M-2 (Rotary 4-Axis first), M-3 (toolpath with tool-axis vectors + backplot + save,
no 4 / 5-axis post) - formats/user_decisions.md "2026-10-28".

**Result in one paragraph.** The Rotary op is not a mcmultiax.dll engine: mcmultiax's `bnci_rotary4ax` only checks the surfaces and
calls **mcmsurf.dll `bnci_surface`**, the classic surface engine. Its cut points come from one of two engines picked by op +0x139a: the
"axial" engine (XSurfPly.cpp, ~10k decompiled lines + the tmpmm2 machine model, NOT PORTED) or the classic z-level engine shared with
Surface Rough Pocket / Finish Contour (~150k lines of closure, NOT PORTED). What is ported and checked (`viewer/mx_rotary4.c`,
`tools/tests/mx_rotary4_test.sh`): the op fields the chain reads, the NCI g 11 record (13 / 13 ops, every record), and the axial NCI
writer with its approach / retract links (1 op in 2 files: 667 / 667 records MATCH). **No op is regenerated**: cam_cli / the app refuse
opcode 46 with the reason; the stored NCI stays as stored. Backplot with tool axes (M-3) and the gallery item stay off (section 7).

Citation key: **ms l.N** = `decomp/mcmsurf_all.c` line N (main checkout, not in git); **mx l.N** =
`~/mastercam-re/work/mx/dump/mcmultiax_all.c` line N; **core** = `~/mastercam-re/work/mx/dump/core_wr5ax.c` (mccore). "op +X" = the
operation struct, **record = op + 0x68** (the .mcam OP_ID record). NOT DECODED = not read from code.

## 0. Ghidra project (step 1)

- mcmultiax.dll was in no project. File: `~/mastercam-re/files/mcmultiax.dll` (Mastercam 2017: 728,576 bytes, 2016-05-27, md5
  91af476994dc1b6960e519c83aff9118; the <windows> copies are X5 (2010) / X9 (2015) builds). Copied with mcmultiaxres.dll to
  `~/mastercam-re/work/mx/`.
- Project `~/mastercam-re/work/mx/proj/mx.gpr` (headless import + full analysis, `~/mastercam-re/work/mx/run_import.sh`, log
  `import.log`; JAVA_TOOL_OPTIONS / MAXMEM=2G / ulimit -v 4000000 under the ghidra.lock). One run.
- Dump `~/mastercam-re/work/mx/dump/`: `mcmultiax_all.c` (DumpDecomp ".": all 1316 functions, 0 failed, 3.0 MB), `symbols.txt`
  (SymList), `core_wr5ax.c` (a second, small read-only run on ~/mastercam-re/ghidra_core: wr_five_axis, bnci_wr_5ax, op_is_multiax +
  callees; `run_core5ax.sh`). Convention as the other modules: dumps outside git (decomp/ is .gitignored).
- Strings: `tools/pe_strings.py ~/mastercam-re/work/mx/mcmultiaxres.dll` (470 "Select Tool Pattern Surface(s)", 612 "No pattern
  surface selected").

## 1. The call chain (regeneration of a stored op)

| step | function | where | what |
|---|---|---|---|
| 1 | `bnci_rotary4ax(long op_id, char *ok)` @18006e780 (export ordinal 30) | mx l.68582 | user type 5 / 1 or `chk_fiveaxis_ok(1)` (licence), `operation_manager(op, 5 / 2)` with op +0xa8 / +0xac zeroed, then FUN_18006e360 |
| 2 | FUN_18006e360 @18006e360 | mx l.68317 | `tp_get_all` (op + its geometry refs) into a 0x2938 record copy; `surf_sel_bits_c5` selects the drive surfaces; none -> `GetSurface(op, 470 "Select Tool Pattern Surface(s)")` (mx l.68499), still none -> warning 612 "No pattern surface selected" (mx l.68502); else `bnci_surface(op_id, ..)` (MCMSURF.DLL import) |
| 3 | `bnci_surface` @1800110b0 | ms l.11781 | the classic surface regen; for 0x2e in the op-type switch (ms l.12667-12693) -> FUN_1800135a0 (ms l.13212) -> stage 1 FUN_18012a960, stage 2 FUN_18012e440 (formats/surf_rough.md 1) |
| 4 | `msurf_map` @180205a90, case 0x2e | ms l.340323-340355 | op fields -> engine globals (section 2) |
| 5a | op +0x139a != 0 ("axial"): stage 1 **FUN_1801296d0** | ms l.197750-197753, l.196845 | rotary frame FUN_180129b40, pass count / angles (section 3), then **FUN_1802c86a0** (ms l.460313, "XSurfPly.cpp", reads `tmpmm2.tmp`) |
| 5b | stage 2 **FUN_1801295b0** -> FUN_1802ca9d0 | ms l.199472-199478, l.196816, l.461387 | links the cut lines into `flow.tmp`, then **FUN_1802c7ca0(4)** (ms l.461653: `(param_7 != 0) + 3`) = the NCI writer (section 4) |
| 6a | op +0x139a == 0 ("around"): stage 1 **FUN_1802a14e0(1, ..)** | ms l.197604-197606 (case 10 / 0x83 label, reached by `goto` from l.197751) | the classic z-level slicer (Pocket / Contour family) |
| 6b | stage 2 **FUN_1802a0710** | ms l.199479-199484 (fall-through of case 0x2e into 9 / 10 / 0xf / 0x6b / 0x83) | -> FUN_180302350 -> ... FUN_18035d930 -> **FUN_18035d150** (ms l.541680: rotary mapping, dampening, through-a-point) -> FUN_18029f160 / FUN_18029e8f0 (section 5) |
| 7 | `wr_five_axis` @1808ce0a0 -> `bnci_wr_5ax` @180090f40 | core | the g 11 record (section 4.1) |

`op_is_multiax` (mccore @1800c6700, core l.87): 0x1c 0x1d 0x2d **0x2e** 0x30 0x31 0x6e 0x70 0x71 0x9a (= viewer/nci_write.c's table).
`GetSafetyZone` (mx l.23284): the Rotary op's m5_safety_zone is at **op +0x1588** (first byte = on; 0 in all 13 corpus ops).

## 2. Op parameters read (record = op + 0x68), with the 13 oracle ops' values

| op | type | read by | meaning (from the code) | AXIAL (2) | DAMP 5 / 7 / 9 (6) | NORMAL (2) | THROUGH (3) |
|---|---|---|---|---|---|---|---|
| +0x139a | u8 | msurf_map l.340342, FUN_18012a960 l.197751, FUN_18012e440 l.199473 | != 0: axial engine; 0: around | 1 | 0 | 0 | 0 |
| +0x1368 | u8 | l.340327 msurf_prompt_st_pt (cleared for axial l.340350; FUN_18035d150 l.541931: != 0 -> FUN_1802a0430 tool axis through a point) | through a point | 0 | 0 | 0 | 1 |
| +0x136a | i16 | l.340328 msurf_cutting_method, l.340330 rough_one_way = (== 1) | cut method | 1 | 1 | 1 | 1 |
| +0x136c | u8 | l.340331 rough_climb = (== 0) | climb off | 0 | 0 | 0 | 0 |
| +0x1370 | f64 deg | l.340335 DAT_1805034b8 = x pi / 180 | angle (use NOT DECODED) | 0 | 0 | 0 | 0 |
| +0x1378 | f64 | l.340336 DAT_1804d7278; FUN_18035d150 l.541922: > tol -> FUN_180336490 | dampening length | 0.1 | 2 / 0.2 / 0.002 | 0.1 | 0.1 |
| +0x1398 | i16 | FUN_180129b40 l.197049 (FUN_18022c7e0 returns it unchanged) | rotary axis: 0 no swap, 1 / 2 swap the frame rows (l.197075-197150) | 0 | 0 | 0 | 0 |
| +0x13a0 / +0x13a8 / +0x13b0 | f64 deg | l.340352-340354 -> DAT_1804d7268 (step), DAT_1805034a8 (start), DAT_1804d7270 (sweep), axial only; defaults 3 deg (0.05235987755982988 l.340338), 0, pi | axial step / start / sweep | 10 / 0 / 360 | 0 | 0 | 0 |
| +0x13b8 | f64 | FUN_1802c7ca0 l.460055-460057 (axial: <= 0.001 -> dia / 2), l.460186; FUN_18029f160 l.437292-437298 (around: <= tol -> dia / 2, then < tol -> 3.0) | tool-axis point distance (axis point = tip + unit x this) | 1 | 1 | 1 | 0.25 |
| +0x11d8 | f64 | l.340325 msurf_chord_dev = x 0.3 | tolerance | 0.01 | 0.001 | 0.001 | 0.001 |
| +0x11d1 | u8 | l.340016 comp_to_tip | compensate to tip | 1 | 1 | 1 | 1 |
| +0x2e8 / +0x2f0 | f64 | tool dia / corner radius | | 4 / 0.25 | 0.5 / 0.25 | 0.25 / 0.125 | 0.1875 / 0.09375 |
| +0x108 / +0x110 / +0x111 | f64 / u8 / u8 | FUN_1802cd040 l.462829, FUN_18029f160 | clearance / incremental / on | 2 / 1 / 0 | 2 / 1 / 0 | 2 / 1 / **1** | 2 / 1 / 0 |
| +0x118 / +0x120 / +0x121 | | same | retract / incremental / on | 0.25 / 1 / 1 | 0.25 / 1 / 1 | 0.25 / 1 / **0** | 0.25 / 1 / 1 |
| +0x128 / +0x130 | | same | feed plane / incremental | 0.1 / 1 | same | same | same |
| +0x141 | u8 | FUN_1802cd040 l.462909, FUN_18029f160 | rapid retract | 1 | 1 | 1 | 1 |
| +0x310 / +0x318 / +0x320 | f64 | init_feedrate (FUN_1802c7ca0 l.460199), plunge (l.462897), op+800 (l.462996) | feed / plunge / retract feed | 20 / 20 / 20 | 6.4176 x3 | 200 / 25 / 200 | 6.1609 x3 |
| +0x1220 / +0x1228 / +0x1230 | u8 / f64 / f64 | msurf_map l.339993-339995, l.340443-340475; FUN_18029f160 l.437327-437331 | short gap: use % / value / % | 1 / 0.15 / 3 | same | same | same |
| +0x1588 | m5_safety_zone | GetSafetyZone mx l.23300 | safety zone (byte 0 = on) | 0 | 0 | 0 | 0 |

AXIAL = ROTARY 4 AXIS AXIAL CUT op 1 (2017 .mcam, X9 .mcx-9); DAMP = ROTARY 4 AXIS (AXIAL) DAMPENING LENGTH ops 5 / 7 / 9; NORMAL =
ROTARY 4 AXIS NORMAL TO SURFACE op 1; THROUGH = ROTARY 4 AXIS THROUGH A POINT op 1 (+ the X9 "ROTARY 4 AXS THROUGH A POINT"). X9 and
2017 twins hold the same values and the same NCI (tools/tests/mx_rotary4_test.sh prints both). The op dialog that writes these fields
(the Rotary op's parameter pages) is not in mcmultiax.dll (no reference to +0x139a there): NOT DECODED, see 7.

## 3. Axial engine (stage 1, FUN_1801296d0 ms l.196845) - decoded frame only

- FUN_180129b40(msurf_cut_angle) (ms l.197025): the Cplane rows rotated by the angle, the rotary axis' frame swap (op +0x1398), the
  frame passed to FUN_1802c86a0.
- Pass count (l.196930-196935): `n = (int)ceil(|sweep / step| - 1e-06)`; **+1 when |sweep| <= 6.283184307179586 and !=** (the
  constant is 2 pi - 1e-6: a full 360 deg sweep has no closing pass); start reduced into [0, 2 pi) (l.196936-196939); angle step =
  sweep / n (before the +1, `dVar3 / dVar16`). AXIAL: 360 / 10 -> 36 passes - the stored NCI has 36 code-12 pass starts.
- With a containment (DAT_1805039d4, tmptc.tmp) the per-pass extents come from FUN_18025f2d0 (l.196950-196975).
- FUN_1802c86a0 (ms l.460313, 1074 lines, closure ~10k lines incl. FUN_1802bf830 / FUN_1802cb590 / FUN_1802c50d0): reads
  `tmpmm2.tmp` (the machine model's second file; formats/surf_classic3.md 12.11 "tmpmm2 not ported"), sets tool offsets
  (DAT_18051cdd0 = param_7 x 0.9 ...), allocates edge buffers and drops the tool along each rotated line. **NOT PORTED / not decoded in
  detail.** Its output is the line set that FUN_1802ca9d0 links (FUN_1802c6ab0 / FUN_1802cc780) into `flow.tmp`: NOT PORTED.

## 4. The axial NCI writer (PORTED, MATCH)

### 4.1 The g 11 record (bnci_wr_5ax @180090f40 core l.3-85, wr_five_axis @1808ce0a0 core l.113-227)
Payload (0x370 zeroed, 0x70 bytes stored - measured on every record of the 13 ops):
`+0x00 i16 11 | +0x04 i32 op (cur_op) | +0x0c u8 FUN_18007bc90(..) | +0x10 / +0x14 file offset / size (bnci_write_to_disk) | +0x18 3d tip
| +0x30 3d tool-axis point | +0x48 f64 feed (-2.0 = rapid) | +0x50 i16 code | +0x52 i16 kind | +0x58 3d unit tool axis`.
- wr_five_axis takes world points, writes them `world_to_view(view 1 = Tplane)` minus the Tplane origin when on (core l.165-185);
  the three vectors likewise. All 13 ops have Tplane = Top, origin 0 (their 1014 records): the port refuses nothing here but supports
  only that case (MxR4Move = Tplane coordinates).
- **kind (+0x52)** (core l.193-202): s = 1 for codes 10..19, 2 for 30..39, else 0; +0x52 = 0 if the caller's param_6 = -1, s if 0,
  else param_6. Text NCI (output_binary_nci == 0) is `"%d\n%s\n", 11, FUN_1808ca8a0(..)` (not ported: binary only, as the part file).
- bnci_to_string (decomp/mccore_bnci_str.c l.756-757) reads the same fields back: `nci_str_w5ax(+0x50, +0x18, +0x30, +0x48, +0x52)`.
- **Checked** (mx_rotary4_test "codec"): every stored g 11 record of the 13 ops (21,744 records) re-encoded from its decoded fields =
  the stored bytes +0x18..+0x53 and +0x58..+0x6f. +0x54..+0x57 are not written by bnci_wr_5ax's fields (padding; stored bytes vary).

### 4.2 Codes
| code | writer | meaning |
|---|---|---|
| 11 / 12 | FUN_18029f160 / FUN_1802c7ca0 (+10 at a pass start, l.460089-460091) | first point of a pass (plunge feed op +0x318) |
| 21 / 22 | +20 (l.460158) | cut point |
| 31 / 32 | +30 (l.460155) | last point of a pass (axial: the record after it is not a point / a too long gap) |
| 41 / 42 | code + 30 in FUN_1802cd040 (l.462857, l.462888), 0x29 in FUN_18029f160 | rapid approach along the tool axis (-2.0) |
| 51 / 52 | code + 10 at the exit (l.462962), 0x33 in FUN_18029f160 / FUN_18029c2b0 | rapid retract along the tool axis |
The units digit: 1 = around (FUN_18029f160 writes 0xb / 0x15 / 0x1f / 0x29 / 0x33), 2 = axial (FUN_1802c7ca0(4)), 3 = the other
FUN_1802c7ca0 callers (param_1 not 3 / 4).

### 4.3 FUN_1802c7ca0 (ms l.459965-460265): flow.tmp -> points
- flow.tmp records = rd_temp_pt (ms l.~398000, 0x20 bytes: 3 f64 + i16 marker). A point (marker 0 / -4) is followed by its
  tool-direction point; markers -2 new pass, -3 break, -1 gap, -100 end.
- Code = 2 (axial) + 10 at a pass start (bVar4 / bVar7), else look ahead: the record after this point's direction point is a point (0) ->
  +20; a gap (-1) shorter than msurf_max_short_gap (the gap measured between the two points moved by op +0x2f0 along their axes when
  comp_to_tip is 0, l.460106-460151) -> +20; else +30.
- Axis point = tip + unit(dir - tip) x op +0x13b8 (inline unit with sum order y, x, z, l.460170-460193); the final flush after -100
  uses FUN_18002dcd0's unit (x, y, z) (l.460238-460250). Feed = init_feedrate (op +0x310).
- If the stream does not end with -100 (read error / Esc) nothing more is written (no flush, l.460069-460071).

### 4.4 FUN_1802cd040 (ms l.462767-463032): the delayed writer with the links
It holds one point (+0 valid, +1 the op's first point, +8 tip, +0x20 axis point, +0x38 feed, +0x40 code) and writes it when the next
comes; u = unit(held axis point - held tip) is the axis vector of the held record **and of its link records** (so the stored link
records' +0x58 differs from unit(their own axis point - tip) in the last bits: 50 of AXIAL's 108 code-42 records - measured).
- Held code 11 / 12 (pass start): rapid `held + u x d`, code + 30, with d = the op's first point: clearance (op +0x108) if on, else
  retract (op +0x118) if on; later passes: retract if on (else no rapid, param_6 -1). Then the feed plane rapid at `held + u x op +0x128`
  when |op +0x128| > tol and (retract on or the op's first point). The held point is written at the plunge feed op +0x318, kind 1.
- Held code 31 / 32 (pass end) or the final flush: a feed-plane point `held + u x op +0x128` (code = the held code, feed op +0x320) when
  ((rapid retract off and retract on) or final) and |op +0x128| > tol - the held point is then written with code - 10; then, when
  clearance or retract is on, the retract rapid `held + u x d` (code + 10, -2.0) with d = retract (not final; none when retract is off)
  or clearance / retract (final).
- Distances are along the tool axis, the incremental flags (+0x110 / +0x120 / +0x130) are not read here.
- **Checked** (mx_rotary4_test "axial-writer"): AXIAL op 1, both files: the stored code 12 / 22 / 32 points as flow.tmp (pass = -2,
  point + its stored axis point as the direction point, -100 at the end; the last pass without its feed-plane exit point) through the
  port: 667 / 667 records, codes / kinds / feeds exact, positions within 4.4e-16 (539 bit-exact; the others differ in the last bit
  because the direction points are rebuilt from the stored axis points). The final pass' exit (22, 32 at +0.1, 42 at +0.25) and the
  pass-to-pass links (32, 42 at +0.25, 42 at +0.25 / +0.1, 12) are as stored.
- Not exercised by any corpus op: gap markers (refused: msurf_max_short_gap for 0x2e with op +0x1220 = msurf_slice_dist x % and
  msurf_slice_dist is not set by msurf_map's case 0x2e - NOT DECODED), clearance on (op +0x111 = 0 in AXIAL), retract off.

## 5. Around (op +0x139a = 0) - decoded in part, NOT PORTED

- Cut points: FUN_1802a14e0(1) / FUN_1802a0710 (the classic z-level engine; closures 45,693 / 103,960 decompiled lines) -> FUN_180302350
  -> FUN_18035d930 -> FUN_18035d150 (ms l.541680-541995): per point `rotate_pt` by the pass angle, `view_to_world`, the tool-axis point
  from FUN_180332430; dampening (op +0x1378 > tol: FUN_180333960 / FUN_180336490, l.541922-541930), through a point (op +0x1368:
  FUN_1802a0430, l.541937); the pass's first point (code 0xb) is re-emitted with code 0x1f at the pass end (l.541978) - measured: DAMP /
  THROUGH passes end on their start point.
- FUN_18029f160 (ms l.437225-437590) writes with a one-point delay: tip = point - op +0x2f0 x (axis point - point) with comp_to_tip
  (l.437275-437289), axis point at op +0x13b8 (rule above), the approach (0x29) from FUN_18029cd90 (ms l.435843: incremental -> the
  value; absolute -> the distance along the axis to the Tplane height), short links (distance < op +0x1228, or op +0x1230 x dia with op
  +0x1220) skip the retract, Rotary4AxisSafetyZone (mx l.27932) / FUN_18029c2b0 (ms l.435348: RapidAroundSafetyZone mx l.26055, 1836
  lines, closure 6.7k) between passes, the retract 0x33 at feed -2 or op +0x320. FUN_18029e8f0 (ms l.436975) is the final flush.
- **Measured contradiction (why not ported)**: DAMP op 5's passes are 0.497 apart (< op +0x1230 x dia = 1.5) and still have a retract
  (51) and approach (41) between them, which FUN_18029f160's short-link test would skip: the link comes through FUN_18029c2b0 /
  RapidAroundSafetyZone (its array of [previous point, approach point] gets an interior point written as 0x33 even with the safety zone
  off). That function is NOT DECODED, so the around writer is not ported.
- Checked on the stored records: +0x58 = unit(axis point - tip) bit for bit on every record of the 11 around ops (FUN_18029f160 normalises
  its own pair, l.437510-437530); kind as 4.1 with FUN_18029f160's param_6 = (retract on) - 1 for every point (ms l.437301; NORMAL, retract off: its 48 codes 11 / 31 after the first have kind 0), 1 for the op's first point (first entry, l.437368), 0 for the links and for the last point (final flush FUN_18029e8f0, l.437059-437060) - checked on all 11 around ops.

## 6. Oracle results (tools/tests/mx_rotary4_test.sh, 2026-12-02)

| op | moves | regen | codec | kind | unit (links) | NCI writer |
|---|---|---|---|---|---|---|
| AXIAL CUT op 1 (2017) | 667 | REFUSED | 667 / 667 | 667 / 667 | 617 / 667 (50 links) | **MATCH 667 / 667** (539 bit-exact, max 4.4e-16) |
| AXIAL CUT op 1 (X9) | 667 | REFUSED | 667 / 667 | 667 / 667 | 617 / 667 (50) | **MATCH 667 / 667** |
| DAMPENING LENGTH op 5 / 7 / 9 (2017) | 1327 / 1350 / 1384 | REFUSED | all | all | all | around: NOT PORTED |
| (AXIAL) DAMPENING LENGTH op 5 / 7 / 9 (X9) | same | REFUSED | all | all | all | NOT PORTED |
| NORMAL TO SURFACE op 1 (2017, X9) | 5318 | REFUSED | all | all | all | NOT PORTED |
| THROUGH A POINT op 1 (2017, X9 x2) | 2185 | REFUSED | all | all | all | NOT PORTED |

No op MATCHes as a toolpath: the cut points (the engines) are not ported, so every one is refused. "MATCH" above is the NCI writer layer
only, fed with the stored cut points.

## 7. Not done (and why)

- **Regeneration**: both engines NOT PORTED (sections 3, 5). Estimated work: axial = FUN_1802c86a0's closure (~10k lines) + tmpmm2
  (FUN_180229ba0 / mccore make_surf_model's second file; the classic finish stage A port, viewer/msm_port, covers tmpmm / tmpedg0
  only) + FUN_1802ca9d0's linking (~4.7k); around = the z-level engine (shared with Surface Rough Pocket, which our cam3d_srough.c
  approximates: p95 0.03-0.1 in, not exact) + FUN_18035d150 + RapidAroundSafetyZone.
- **Backplot with tool axes (M-3)**: gated on a MATCH (none). The stored-NCI display / backplot of g 11 records (M-5): done on branch
  mx-display, formats/mx_display.md.
- **Gallery item / new op**: stays greyed (cam2d.c cam_type_from_gallery returns 0 for the Multiaxis galleries). Missing: the engine,
  and the op dialog / defaults: the Rotary parameter pages are not in mcmultiax.dll (it has only the regen entries bnci_*5ax /
  bnci_rotary4ax and helpers); mcui5ax.dll (the survey's multiaxis UI DLL) was not imported. The defaults record (Mill_*.mcam-defaults
  op 46) not read.
- Open questions to the user: formats/user_decisions.md "2026-12-02 (Rotary 4-Axis)" (PENDING M-4).
