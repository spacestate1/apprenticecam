# 2D HST tapered walls and island depths (2026-12-11, branch ops-2d)

**No Mastercam check exists**: none of the 1,861 sample parts holds an opcode 134 op with tapered walls (record 0x136a with 0x1370 / 0x1738),
island depths (0x868 & 0x892) or island facing (0x1740). The port follows the decompile only; an op generated with it carries the UNVERIFIED warning.

## Records and state
- 0x136a Tapered walls, 0x1370 wall angle, 0x1738 island angle (radians), 0x358 tool corner radius, 0x2f8 tip compensation.
- CHST2DProcess::SetParams (decomp/mcmill_hst2d.c l.9241-9340): +0x98 = 0x136a with depth cuts on and an angle above tolerance; +0xa0 / +0xa8 the angles;
  +0x150 wall stock; +0x160 / +0x168 corner radius / tip flag (call sequence: SetOperationID l.9200).
- ComputeOffsetsAtDepth @18029f010 = FUN_180050910: `tan(a) * (zref - z) + (stock + r) / cos(a) - r`, with z raised by r when the tip flag is set.
- PackageSomething l.5609-5745: one engine run per level, no depth copies (l.15759); the region from FUN_1801ac7e0 with the wall value; the islands each by
  their own value (FUN_18029f110: island z + 0x18, island angle), applied by FUN_180299f90 ApplyWallStockMachiningIslands.

## Ported
- Dynamic Mill: cam2d_dyn.c gen_dynamic_mcce (the existing per-level path). Dynamic Contour: gen_dyncontour_mcce, the chain offset per level.
- Dialog: Depth Cuts 25602, 1381 / 1252 live with the Depth cuts group (cui_opdlg.c).

## Refused, with a message (NOT DECODED)
- With rest material / From outside, containment chains, open machining chains, an island offset that turns inwards, Dynamic Contour finish passes.
- Area and Peel with tapered walls (cam_fileop.c); island depths with Area / Peel, with From outside / rest material, or with open machining chains.
- Island facing (0x1740) for Area / Peel, and for Dynamic Mill with the combinations listed in the last section (Dynamic Mill island facing itself is generated since 2026-12-11, last section).

## Island depths, Dynamic Mill (2026-12-11, UNVERIFIED as above)
this+0x56 = depth cuts (0x868) and "Use island depths" (0x892): the depth-cut object's +0x12 makes the engine run at every level (FUN_1802ca5f0), no copies; at each
level an island whose z + this+0x88 (record 0x1778, Stock above islands; SetOperationID l.9200 argument 16) is below level + tol is not avoided (l.5669-5702).
The dialog's Use island depths check is live for Dynamic Mill. Before this, the dialog's 0x892 was not passed to the generator (hst_patch_off), so a project
holding it would not have been refused. The LinuxCNC / Mastercam posts see ordinary levels.

## Island facing: what FUN_1801b33b0 does (read, not ported)
At a level, after the main run, every island top between it and the level above is cut, lowest first (l.5837-6063): the islands with that top are the pockets, offset by
ComputeOffsetsAtDepth's value + overlap (0x1760 % of the diameter, this+0x90; + 2 x the tolerance 0x1288 + 1.5 D with this+0x16b, FUN_1801ac310); the higher islands
are avoided; and FUN_1801b33b0(&regions, &islands, &tops) turns everything outside the machining regions into islands. mcmill_all.c l.302055-303150: with the
last argument 0 only the largest region stays and the others become islands; regions narrower than 2 x argument 4 are dropped (none left: the first top is dropped); a box =
the bounds of all three lists + argument 4 + argument 5 + 1; the box outside the regions is cut into strips at the middle x of each region, each strip closed along the
box and added to the islands (FUN_1801ac1a0), arcs as chords within argument 4. **Arguments 4-6** (read 2026-12-11 from the disassembly of mcmill.dll 0x1802b2c69-0x1802b2ca6): arg 4 (xmm3) = this+0x48, the tolerance.
Arg 5 ([rsp+0x20]) = this+0x90, the overlap. Arg 6 ([rsp+0x28], a byte) = (-this+0x48 > xmm7). xmm7 = [rbp-0x70] = local_4c8, the wall offset
from ComputeOffsetsAtDepth (loaded at 0x1802b2aaa), so arg 6 = "the wall offset turns inwards beyond the tolerance".
**FUN_1801ac310(&tops, v, 1e-12)** (decomp/mcmill_hst2d.c l.17553): a bound with |v| <= 1e-12 is kept as it is. Otherwise FUN_1801abf80 sets the
direction from the sign of v, MCCECalcOffset(1, |v|, bound, .., 0x101, 0, 1e-6, 1e-6) offsets it, and the results are linked in its place.
Island facing is still refused (no stored op to check against; the pieces below are read, the port is not written).

## Island facing: the per-top engine runs (read 2026-12-11, branch ops-2d; NOT PORTED)
Sources: decomp/mcmill_hst2d.c l.5835-6064 (PackageSomething), the disassembly of mcmill.dll 0x1802b2d7f-0x1802b2ed7 (call arguments Ghidra lost),
decomp/mcmill_all.c (functions below) and decomp/mccore_verify_ext.c (new dump: mccore verify_2d_operation_ext @1805e8bf0, verify_pock_bound_ext,
pbmap_verify_line_ext / _arc_ext; DumpDecomp on ~/mastercam-re/ghidra_core).
- **this+0x16b** = SetParams param_2 == 0 (l.9350-9352): the Dynamic Mill path. Area (param_2 1) and Peel (2, which also clears +0x56) never set it.
- **Which tops, per level** (l.5655-5702, l.5837-5900): dVar22 = the level, dVar6 = the lowest island z + this+0x88 (record 0x1778) above level + tol;
  dVar7 = the level above (top of stock for level 1). While dVar23 < dVar6 (dVar23 starts at the level) and dVar6 < dVar7 - tol: copies of all islands
  (local_418) and of the region (local_448); every island whose z + 0x88 lies within tol of dVar6 moves to the tops list (prepended), one below it is
  dropped, one above it stays an island and the lowest of those above becomes the next dVar6 (dVar23 holds it); the loop runs again for it.
- **Offsets** (taper off, l.5904-5920): ComputeOffsetsAtDepth(this, wall stock +0x150, region z, dVar6, ..) -> local_4c8 (wall) / local_498 (island);
  FUN_1801ac7e0(&region, &islands, local_4c8, local_498) when either is above 1e-12; tops: FUN_1801ac310(&tops, local_498 + this+0x90 overlap +
  (0x16b: 2 x this+0x48 tol + 1.5 x this+0x60 D), 1e-12). With taper the FUN_18029f110 branch (l.5921-5950) - refused with taper anyway.
- **FUN_1801b33b0(&region, &islands, &tops)** for style 0 / 1 and (this[1] == 0 or (0x16a and not 0x55)) (l.5951-5960): see above; the islands it
  adds get z = dVar7 + tol (above every top).
- **Per top** (l.5966-6058, asm 0x1802b2d7f-0x1802b2ed7): tops ++ islands joined (local_4d0), uVar18 = the number of tops; for each top in turn
  (uVar19 = the tops still after it): the top is cut off the list (the region); with 0x16b **FUN_1801aef70(1, uVar19, 0, &rest, &hidden)**
  (HideUnhideFacingIslands, PeelMill.cpp: the first uVar19 bounds of the rest - the other tops - go to `hidden`, so the islands are only the true islands
  and FUN_1801b33b0's strips; param_5 = &[rbp+0x30], Ghidra dropped it); vtable +0x18 islands, +0x10 the one top; with 0x16b **FUN_1802b1c10(this+0x180,
  top, local_4c0, xmm3 = dVar6, [rsp+0x20] = this+0x48 tol, [rsp+0x28] = this+0x60 D)**; vtable +8 run(local_4b0, xmm2 = xmm12, r9 = 0: no rest
  bound, stack: 0, xmm11, dVar6, xmm12, word [rbp-0x80]); FUN_1801aef70(0, ..) puts the hidden tops back in front. +0x20 / +0x28 / +0x30 (entry
  chains etc.) keep the main run's values. local_4c0 (0x16b) = the level's main-run region list after its wall offset (l.5823-5829 keeps local_4f0).
- **FUN_1802b1c10** (hst2d l.18114): a 0x80-byte facing record: two temp files (FUN_1802aadf0 / FUN_1802a1550: file 0 = the top, file 1 = local_4c0),
  +0x50 = dVar6, +0x58 = tol, +0x60 = D, +0x68 / +0x6c = FUN_1802a7160's range, +0x70 = work-item count - 1, +0x74 = 1, +0x78 = FUN_1802a7d50 + 1
  (the index the facing run's work item will get); pushed on the deque this+0x180+0xa0 (FUN_1802c1d90).
- **The record's use**: the Dynamic work-item maker FUN_1802b1430 (mm l.469632-469645) pops the deque's front into the new work item (+8). Its run
  FUN_1802a5580 (mm l.461484) calls **FUN_1802a7d70** (mm l.463012) when item+8's +0x78 = item+0x20: the range's toolpath files (FUN_1802b94a0 ->
  FUN_1802a3e20(process, +0x68, +0x6c, ..)), then **FUN_18029c8c0** (mm l.455491) -> **FUN_1801ad280**(file, dVar6, top, .., 2 tol + 1.5 D,
  local_4c0, 0, D, op, 1, 3, op, 0, 0, 0, &empty, file4, file0) (mm l.298173, the "ext" branch: param_10 = 1, param_11 = 3) -> FUN_1801aec30
  (point loops, sort_pock_bounds 0.025 / 0.001) written to item+0x50 = **the facing run's rest material** (MCCECalcDynPock's material, mm l.461488-461510;
  empty -> item+0xa0).
- **FUN_1801ad280 ext branch**: map band = the top's y range grown by 4/7, cell 0.045 mm / 0.00177 in; for each top bound that is ccw (pock_ccw),
  reverse_pock_bound(the first bound of local_4c0) (asm 0x1801ad51e-0x1801ad553: the decompile is right, the region is reversed once per ccw top);
  cut = verify_2d_operation_ext(op, dVar6 + nc_tol, 0, map, D/2, file4, file0) - mccore @1805e8bf0: the work items' group files, each group's
  0x28-byte header z (+0x10) <= dVar6 + nc_tol, its 0x88-byte entities types 1-4 swept as lines / arcs with D/2 (the first after a group start
  skipped); the outside band: each local_4c0 bound MCCECalcOffset(1, 2 tol + 2 D, .., 0x3f, 0.57 deg) and verify_pock_bound_ext with that radius;
  rest = fill(top) - cut, traced with D/2 (pbmap_to_pbmap_bnds_ext), written as point loops (param_15 = 0: no verify_pbmap_bounds_ext).
- **FUN_1802a7160** (mm l.462555): the range = from the entry after the last one of the marker file (+0x62) to FUN_1802a7d50 (the last work item);
  the marker is appended by FUN_1802ae0b0 from FUN_1802ae080 after each PackageMachiningRegion (mm l.469741). So: every work item of this machining
  region so far (its levels and the earlier tops); the z test keeps the level and the lower tops.

**Port plan (next)**: in cam2d_dyn.c gen_dynamic_mcce's per-level path (isld): after a level's run, the tops above it as above; FUN_1801b33b0 (mm
l.302055-303150) still to port (the strips); the rest via the hst_rest_level pieces with our McceRec of this region (z <= top + nc_tol) as the
group files, the region reversal by the ccw count (orientation of mcce_offset_bnd's output to be checked against the DLL first); then
mcce_calc_dyn_pock(region = the top, islands, S2 = the rest). FUN_1802a3e20 (the group file writer) to be read for the first-entity skip.

## Test
tools/tests/hst2d_levels_test.sh: the posted NC's wall per level against the formula, and over / round the island per level. Broken on purpose once (taper x 0.9, the
island list not filtered): 8 of 12 checks red.

## Island facing: FUN_1801b33b0 ported, FUN_1802a3e20 / FUN_1801ac310 read (2026-12-11, branch ops-2d; facing still refused)
- **FUN_1801b33b0 = viewer/cam2d_remach.c rm_hst_face_strips** (RmB = pock_bound), line by line from decomp/mcmill_all.c l.302055-303150 with the
  arguments Ghidra lost taken from the disassembly (cited in the code). What it does, in order: no region -> the tops list freed; keep (arg 6) 0 and
  several regions -> the largest pock_ccw area stays, the others are prepended to the islands; regions narrower than 2 tol (either way) freed, none
  left -> the first top freed; the box of the three lists (a bound's max is only looked at when it does not lower the min - as the DLL) grown by
  tol + overlap + 1; the split x's = each region's box middle, sorted (one within 6e-12 of another skipped); each region (consumed): the end points
  of its lines and the chord points of its arcs (mcce::ApxArcWithLnSegs(tol, arc, v, false): the n points after the start, decomp/mcce_all.c
  l.3186-3244), reversed when byte +3 (ccw) is clear, points within 1e-12 of a split x moved right by 2e-12, every edge crossing a split x split
  there (flag 1, the scan restarts), the loop copied from the last crossing with every crossing twice; then per strip [left, right] the pieces
  whose ends both lie on its sides are chained up the left side (lowest start above) / down the right side (highest below - the DLL compares
  all[t].y, t = the position in the piece list, mcmill.dll 0x1801b46cc) with the box corners where no piece follows, each closed loop made a
  bound of lines (FUN_1801ac1a0 "AddSplitChain": +2 = 1, info + bbox) and prepended to the islands.
- **Mastercam 2017 does not return** when a second region's middle x is above every earlier one (only reachable with arg 6 = 1, the wall offset
  turned inwards): the append at the array's size (0x1801b39e3) leaves the counter equal to the new size and 0x1801b3a0f-0x1801b3a15 appends
  again without end (seen under peloader: memory grows until stopped). The port returns -2 there; a caller must refuse.
- **Oracle**: tools/tests/hst_isf_oracle.sh [WORK] [SEED] [N] - mcmill.dll's own function (peloader --remach, command HSTS, a 5 s watchdog for
  the non-returning cases) and the port on tools/hst_isf_cases.py (lines, arcs, circles, stars, L / U and comb shapes, both directions, narrow
  regions, keep 0 / 1); the three lists after the call compared line by line (%.17g). Seed 20261211 x 300: 300 identical (39 never return, 1401
  bounds out). Red: MUTATE=1 (the port's overlap + 0.25) 242 of 300; the box rule broken 21 of 300. The right side's all[t] quirk is not reached
  by seed 20261211 (made "correct": still 0 different); the comb shapes were added for it: seed 7 x 300 (with combs): 300 identical
  (54 never return, 3 crash, 1451 bounds out); the quirk made "correct" there: 12 of 195 different (red).
- **Mastercam 2017 crashes** (access violation, mcmill.dll 0x1801b36c4 reads NULL + 0x60) when every region is dropped as narrower than 2 tol
  and the tops list is empty; the oracle script writes "HSTS crash" for the DLL's SIGSEGV, the port returns -3 there. (In PackageSomething the
  tops list is not empty when FUN_1801b33b0 is called - guess from l.5837-5900, not checked.)
- **FUN_1802a3e20** (mm l.460301-460580): a copy, no geometry. From the work items' index file (std::string at process +0; 4-byte count, then
  0x28-byte headers: +0 entity count, +4 byte offset) it reads headers [arg 2, arg 2 + arg 3) and appends each one's entity block (count x 0x88
  bytes at the offset, FUN_1802a04c0) to the file arg 4; with arg 5 it also writes the headers (a 4-byte count first) with +4 = the new
  offset (FUN_1802a7b10). No entity is skipped here: the "first after a group start" skip is verify_2d_operation_ext's.
- **FUN_1801ac310(&tops, v, 1e-12)** (mm l.297608-297770), all of it decoded from the decompile (not ported, no oracle): nothing at all when
  cur_op +0x11c0 = 2; each bound taken off the list: |v| <= 1e-12 kept as it is; v > 1e-12: MCCECalcOffset(1, v, bound, 0x101, 0, 1e-6, 1e-6),
  of the results only the largest pock_ccw area kept (byte +2 = 0, info, bbox; no result: the bound kept); v < -1e-12: byte +2 = 1,
  FUN_1801abf80(bound, v) (direction / frame from the bbox diagonal: not read further), the same offset with |v|, then the results kept only
  when there are two or more, the largest area dropped and the rest (+2 = 0, info, bbox) put in front of the list. So the "offset direction
  vs the DLL" question of the plan is answered for the sign rule; whether our mcce_offset_bnd output order / orientation matches is not checked.
- **Still refused (NOT DECODED here)**: the per-top loop of gen_dynamic_mcce (rest material from verify_2d_operation_ext over the work items'
  files, FUN_1801ad280 ext branch, MCCECalcDynPock per top). Next: port FUN_1801ac310 on RmB with an HSTS-like oracle command (needs the MCCE
  offset under peloader: mcce.dll is loaded there), then the McceBnd <-> RmB bridge for the per-top runs; hst2d_levels_test.sh then gains a
  facing scene. No posted-NC level measure of facing exists yet (nothing generates it).

## Island facing: FUN_1801ac310 / FUN_1801ac7e0 ported, wall offsets checked, bridge (2026-12-11, branch ops-2d; facing still refused)
- **FUN_1801ac310 = viewer/cam2d_remach.c rm_hst_face_tops_offset** (the tops' offset, PackageSomething l.5913-5920 with tol 1e-12): ported line by
  line from decomp/mcmill_all.c l.297617-297780; the dummy box gets |v| (mcmill.dll 0x1801ac5b3-0x1801ac5bd). The pock_bound MCCECalcOffset wrapper
  (decomp/mcce_all.c l.6692-6745) is hso_offset: CopyPockBndsToShAr (dir = ccw ? 1 : -1, +0x54 = the island byte), viewer/mcce_offset.inc,
  CopyShArToPockBnds (ccw = dir == 1, island = +0x54 & 1, the bbox; +0 valid / +1 / +4 / gid / entity +0 all 0 - seen under peloader).
  **Mastercam quirk**: with |v| <= 1e-12 only the FIRST top survives - each later bound is linked in front of the head but *param_1 is never moved
  (l.297647-297658; seen under peloader). With 0x16b (Dynamic Mill) v >= 1.5 D, so it needs Area (style 1) with island offset + overlap = 0.
- **FUN_1801ac7e0 ApplyWallStock = rm_hst_wall_stock** (l.297784-298170): islands first, each alone: di > tol MCCECalcOffset(di), every piece +2 = 1
  (no info), appended in order; di < -tol AddDummyOuter + offset, the box dropped, the rest +2 = 1, info + bbox; then the region list: grown keeping the
  largest piece when (dw > 0) == cur_op +0x14ff (record 0x1567) (asm 0x1801acba5 / 0x1801acf38: the box call gets d / |d|), else the dummy box keeping
  every piece but the box (fewer than two results: NO region). Style 2 (MCCECalcContourOffset 0x105) and a dummy box with more than one region bound
  (AddDummyOuter overwrites +0x60) are refused by the port.
- **Oracle**: tools/tests/hst_ofs_oracle.sh [WORK] [SEED] [N] - peloader --remach commands HSTO (FUN_1801ac310 with cur_op +0x11c0 = style) and HSTW
  (FUN_1801ac7e0 with +0x11c0 / +0x14ff), mcmill.dll calling mcce.dll's own MCCECalcOffset (DllMain run), against tools/remach_port.c on
  tools/hst_ofs_cases.py (ofs*: 1-4 tops, island byte 0 / 1, v of both signs and within 1e-12, style 0 / 1 / 2; wal*: one region, 0-4 islands, both
  values of both signs, From outside 0 / 1). Seeds 20261211 and 7, 600 cases each: 600 identical (%.17g). Red: MUTATE 512 / 600, the largest pick
  reversed 97 / 300, the grow rule reversed 265 / 600.
- **Step 2 answered (orientation / order of the production offsets)**: tools/hst_wall_cmp.c (run by the oracle script) feeds the wal* cases to what
  gen_dynamic_mcce runs - mcce_dyn.c mcce_wall_region (region) and mcce_grow_islands (islands) - and compares each output bound with rm_hst_wall_stock's
  by list position: count, ccw byte, signed area (1e-6 rel.), start point (1e-6). Both seeds: 300 / 300 same for region and islands. Red: the
  dummy-box outputs reversed in mcce_dyn.c: 123 region / 85 island cases differ. So local_4c0 (the main run's region list after the wall offset) has
  the DLL's orientation, and FUN_1801ad280's "reverse the first bound once per ccw top" can work on our region as is.
- **Step 3, the bridge**: rm_of_mcce / rm_to_mcce (cam2d_remach.c; McceBnd entities <-> RmB, the chord polyline as cam2d_dyn.c hst_bnd_poly); the
  wall check builds its McceBnd inputs through it, each checked by the round trip: 901 / 901 unchanged.
- **Still NOT PORTED (facing stays refused, every style)**: step 4 - the per-top loop of gen_dynamic_mcce. What is in place for it: the tops per level
  (read, l.5655-5702 / 5837-5900), ApplyWallStock, the tops offset, the strips (FUN_1801b33b0, -2 / -3 = Mastercam hangs / crashes: the caller must
  refuse with that message), the bridge, and the sweep / fill / trace helpers (rm_verify_line / rm_verify_arc are pbmap_verify_line_ext / _arc_ext,
  FUN_1805cd650 / FUN_1805cd2c0 / FUN_1805d3340 ported). Next, in order: (a) verify_2d_operation_ext (decomp/mccore_verify_ext.c l.59-520) on our
  McceRec instead of the work items' group files - which headers (z <= dVar6 + nc_tol), which entities (types 1-4, the first after a group start
  skipped) - with an oracle (peloader: write the group files in the DLL's 0x28 / 0x88-byte format, call the export); (b) FUN_1801ad280's ext branch
  (map band, the ccw-top reversal, the outside band MCCECalcOffset 0x3f 0.57 deg + verify_pock_bound_ext, fill - cut, pbmap_to_pbmap_bnds_ext with
  D/2, FUN_1801aec30) - pbmap_to_pbmap_bnds_ext is not dumped yet; (c) the per-top runs in gen_dynamic_mcce (HideUnhideFacingIslands, the run at
  dVar6, the facing work item's place in the work-item list and its group link); (d) a facing scene in hst2d_levels_test.sh measuring the posted NC
  per level (the top's z + stock above islands, the area cut over each top).

## Island facing: step 4 - verify_2d_operation_ext, FUN_1801ad280's ext branch, the per-top runs (2026-12-11, branch ops-2d; Dynamic Mill generated, UNVERIFIED)
- **verify_2d_operation_ext = viewer/cam2d_remach.c rm_verify_ops_ext** (decomp/mccore_verify_ext.c l.59-520, mccore @1805e8bf0). Files: param_6 = the
  header file (opened at 0x1805e8e87 with [rbp-0x10] = param_6), param_7 = the records (0x1805e8e30). Headers whose z (+0x10) <= nc_tol + param_2, their
  records in order; the record at the stack frame: +0x7c type, +0x80 "cut" (the switch reads local_29dc / local_29d8 = +0x7c / +0x80 of the 0x88 bytes
  read into local_2a58). The previous end point starts at 0 and carries across headers; every record of types 1-6 moves it (cut or not; other types
  do not). Cut lines (1 end +0, 2 end +0x18, 4 end +8, 5 end +0x20) swept from the previous end with param_5, except the first cut record after a
  header start; cut arcs (3: end +0x18, centre +0x30, normal z +0x58; 6: +0x20 / +0x38 / +0x60) constr_arc_new(previous end, end, centre, cw = normal z
  < 0, nc_tol) - **not** skipped when first. constr_arc_new (decomp/mccore_filter.c l.4789-4877) has no sweep negation (that is constr_ns_arc).
  Not ported (refused upstream / not reached): the operation's transform (local_23f0 + FUN_1805e82e0) and GetProdEnableBits & 6.
- **Oracle**: tools/tests/hst_vfy_oracle.sh [WORK] [SEED] [N] - peloader --vfy (tools/peloader/mccore_vfy.c: mccore.dll with the real msvcr120 /
  msvcp120 / mfc120, their DllMain run, so the function reads the files through its own std::fstream; GetMainOpList / DatabaseRetrieve answered
  with zeros, GetProdEnableBits 0) against tools/hst_vfy_port.c on tools/hst_vfy_cases.py (1-5 headers, 0-25 records of types 0-7, cut 0 / 1 / 2,
  header z at / around the limit, arcs with radius mismatches and zero / full sweeps). Seed 20261211 x 300: 300 same within 1e-9 (239 bit-exact; the
  rest differ in the last bit: msvcr120's sin / cos / atan2 vs glibc, as tools/remach_cmp.py allows); seed 7 x 300: 300 (254 bit-exact). Red:
  MUTATE=1 (the first-cut-line skip removed) 200 / 300 different.
- **The group files our port builds** (cam2d_dyn.c hst_grps_add): one group per engine run - FUN_1802b8010 writes the records and FUN_1802bd100 the
  header at its end (mcmill.dll 0x1802b8b63-0x1802b8ba7: header +0x10 = xmm11 = the work item's +0xe8 = FUN_1802b1430's param_7 = FUN_18029cb90's
  param_7 = the run's level z, 0x18029cf73 / 0x18029ce2e). The records from the engine output as FUN_1802b8010 makes them (decomp/mcmill_hst2d_dyn.c
  l.3128-3414): kind (hst_rec_kinds) != 0 = cut; bVar4 (true before the first record, and on a feed record after a rapid) adds a line record to a
  line's start; a flat arc (first record, or |end z - previous end z| <= op +0x1220 + 1e-12) or op +0x1563 set -> one arc record (FUN_1802bafe0 /
  FUN_18029a3e0: normal z -1 for a negative sweep), a helical one -> ApxArcWithLnSegs points. **FUN_1802b8010's param_2 is the operation** (the
  DatabaseRetrieve ent + 0x68, mm l.461455-461469), so op +0x1220 / +0x1563 = **records 0x1288 / 0x15cb** (the first try read record 0x1220 = 0:
  a 1e-12 chord tolerance - caught by the facing scene, which crashed).
- **FUN_1801ad280 ext branch = rm_hst_face_rest** (mm l.298173-298584 as FUN_18029c8c0 mm l.455491-455560 calls it; FUN_1801aec30 mm l.299272-299388):
  z + nc_tol; band = the top's bbox y range +- 4/7 of its height, cell 0.045 mm / 0.00177 in; per ccw top the first region bound reversed; cut =
  rm_verify_ops_ext(z, D / 2) (so headers up to the top's z + 2 nc_tol); each region bound offset alone by D / 2 + 2 tol + 1.5 D (MCCECalcOffset
  0x3f, 0.5729577951308232 deg: hso_offset_f, the mcce_offset port) and swept with that radius; fill(top) - cut, traced with D / 2 (rm_map_trace =
  pbmap_to_pbmap_bnds_ext, already ported and checked through its wrapper pbmap_to_pbmap_bnds by remach_oracle.sh - nothing new to dump: the
  wrapper only passes NULL as the memory pool, pb l.1570-1586), traced twice (param_15 = 0; the second written), each ring's points -> a bound of
  lines (prepended) -> sort_pock_bounds(0.025 / 0.001). Composed of oracle-checked pieces; the composition itself has no DLL oracle (FUN_1801ad280
  needs GetOperationPtr and the temp files under peloader: not attempted).
- **The facing run's engine call** (mcmill.dll 0x1802b2e4f-0x1802b2e80): FUN_18029cb90(base, S3 = the main run's entry list, param_3 = xmm12 = 0,
  S2 = r9 = 0, param_5 = 0, param_6 = xmm11 = the level's top of stock, param_7 = xmm8 = dVar6, param_8 = 0); param_5 = 0 sets flags &= ~0x10,
  |= 0x40 and parm +0x50 (approach) = 0.1 x +0x28 (R) (dyn l.144-147). S2 = the rest (work-item slot +0x50); when the rest is empty the slot +0xa0
  (FUN_18029cb90's param_6 = the first of base+0x118) is used: NOT DECODED -> refused.
- **SetParams l.9303 and l.5597-5602**: this+0x56 = (0x868 && 0x892) || 0x1740, so island facing alone runs the per-level path; local_4d5 (facing) is
  cleared with this[1] (From outside, style < 2) unless this[0x389] (PackageChains l.5030-5033): From outside is refused with facing.
- **Ported in gen_dynamic_mcce** (hst_isf_level, after each level's run and its group): the tops of l.5837-5900 (the islands copied prepended, within
  tol of dVar6 -> tops, below -> dropped, above -> kept and the next dVar6), rm_hst_wall_stock (wall = island = the wall stock, ComputeOffsetsAtDepth
  without taper), rm_hst_face_tops_offset(stock + overlap + 2 tol + 1.5 D), rm_hst_face_strips (-2 Mastercam hangs / -3 crashes: refused with that
  message), per top (the other tops hidden) the rest, the engine run, its moves as its own group (hst_group_link) and its group for the next tops.
  The dialog's Island facing group 3013 (with 3304 Overlap and 25196 Stock above islands) is live for Dynamic Mill.
- **Refused** (NOT DECODED here): Area / Peel island facing; facing with tapered walls (the FUN_18029f110 branch), From outside, containment / open
  machining chains, rest material, a wall offset giving several regions (local_4c0 as a list), an empty rest (slot +0xa0).
- **Measured** (tools/tests/hst2d_levels_test.sh scenes isf / isfs: 100 x 50 box, circle r 10 island at z -4.5, levels -3 / -6 / -9, D 10, wall stock 1;
  Stock above islands 0 / 0.5): the posted NC cuts over the island at -3, round it at -6 / -9, and has one more level at -4.5 / -4.0 whose tool centres
  lie 3.2 .. 16.0 from the island axis (the rest ends where the level -6 run cut: r 11 + D / 2), posted after the level -6 run. Broken on purpose
  (the facing rest without the level's groups: rm_hst_face_rest given 0 groups): 2 of 20 checks red (isf / isfs facing, tool centre to 21.05). No Mastercam NCI with island facing exists: the op
  carries the UNVERIFIED warning.
