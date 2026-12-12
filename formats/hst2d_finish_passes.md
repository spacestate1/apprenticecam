# 2D High Speed finish passes (FUN_180094540): Peel Mill (style 3), Blend Mill (style 4), Dynamic Contour (style 2)

Decoded 2026-12-09 from `decomp/mcmill_hst2d_dyn.c` l.4515-4882 (= `decomp/mcmill_all.c` l.99557-99924), the helpers next to it, and
the disassembly of mcmill.dll (`objdump -d -M intel`), which gave the stack arguments the decompile lost. "l.N" = decomp/mcmill_all.c.
Op offsets are op +X; the record offset is X + 0x68. The page is HST2DPeelFinishPassesPage, mcmillres dialog 2833 (styles 3 / 4).

Port: `viewer/cam2d_blendmill.c` (`fin_prm` / `fin_pass` shared, `bm_finish`, `bm_fin_reverse`, `bm_fin_write` and the level loop of
`gen_blendmill`; Peel: `peel_fin_wall`, `peel_fin_recs`, `peel_finish`, called from cam2d_dyn.c `gen_peel_mcce`; Dynamic Contour: `dc_finish` / `dc_link_*`, called from `gen_dyncontour_mcce`, section 5).

## 1. FUN_180094540(bound, top, z, level, last, plunge_retract, count)

| arg | meaning |
|---|---|
| param_1 | the wall: a pock_bound (copied, `copy_pock_bound("DynCtourFinPasses.cpp", 0xe9)`) |
| param_2 | top of stock (only passed on to FUN_1801afb70) |
| param_3 | z, the depth of the passes |
| param_4 / param_5 | this level / the last level |
| param_6 | plunge_move / retract_move around each pass (1) or not (0) |
| param_7 | int *: += records written - 1 per pass (may be NULL) |

`FUN_180094f20` (0x180094f20, disassembly only) is a try wrapper: it sets its 8th argument (an ok flag) to 1 and calls FUN_180094540 with
arguments 1-7 unchanged. FUN_180094540 reports a failure by throwing (`_CxxThrowException`), which the wrapper catches.

Steps:
1. Gate (l.4597-4599): style op +0x11c0 (0x1228) in 2..4, op +0x11d9 (**0x1241**, Finish pass group) on, and op +0x1228 (**0x1290**) set
   or level == last. The page shows 0x1290 inverted ("Machine finish passes only at final depth" checked = 0x1290 = 0).
2. Copy the bound. **FUN_180095000** ("MovStartPtToMidPt") runs when leads are on (op +0x888 = 0x8f0) with the midpoint start (op +0x928
   = 0x990) on a closed bound, or when the first entity's parameter (+0x68) lies strictly inside (tol, 1 - tol). It copies the first entity
   to the end and moves the start: with leads + midpoint to parameter 0.5; otherwise to the first entity's +0x68 (SetEntBegPt, and the
   copy's end with SetEntEndPt when closed). chain_to_pock_bound (mccore 0x1805d40f0) sets +0x68 to the chain's start parameter or 1 minus
   it, so for whole first entities it is 0 or 1 and nothing moves.
3. `pock_bound_to_ctour(bound, recs, 1)`: record 1 = the start, records 2..n+1 = the entity ends (0x60-byte ctour records, z at +0x40).
4. For each pass i = 0 .. n-1, n = op +0x1718 (**0x1780**, Number of passes), on a fresh copy of the records:
   - **d** = (cc_in_computer(op +0x568 = 0x5d0) ? D / 2 (op +0x2e8) : 0) + (n - i - 1) x op +0x1720 (**0x1788**, Spacing); plus the
     wall stock op +0x278 (0x2e0) for style 4, or for style 3 when the stock > 0 (l.4683-4693).
   - **side** (l.4709-4718): 'L'; for styles 3 / 4 'R' when op +0x1206 (**0x126e**, Cutting method Conventional); other styles 'R' when
     op +0x56a (0x5d2) == 1.
   - closed = start within nc_tol of the last record.
   - `FUN_1800518b0(recs, &z, &n, d, maxn, level == 1, level == last, 1, 1, 0, &pt, 0, &closed, comp op +0x568, &n_entry, &n_exit, side,
     &ok)`. The wrapper (disassembly 0x1800518b0-0x180051980) calls **FUN_180051990(recs, recs, &z, &n, n, d, maxn, ..., side, 0, &ok)**:
     the contour's offset + leads routine (section 2). ok = 0 -> throw.
   - Records 1..n: z += z.
   - Feed override: op +0x145c (**0x14c4**) -> op +0x310 = op +0x1450 (**0x14b8**); spindle override op +0x145d (**0x14c5**) -> op +0x328
     = op +0x1458 (**0x14c0**). Both restored after the pass (CAutoRestore).
   - Keep tool down (op +0x860 = **0x8c8**) and the previous NCI point farther than nc_tol from the start: the link gouge test
     FUN_180053e70(uncompensated ctour, 0, start, ..); when it fails FUN_1801afb70(0, ..) (heights only).
   - param_6: `plunge_move(op, start, z, &down, first, 1, 1, &ok)`; `down` starts 0, `first` starts 1.
   - `bnci_wr_ctour_marker(1, 1, 1, z, top, 0, 0, 1, n_actual_depth_cuts, 0)`; `FUN_1801afb60(0x40 | (8 when the link test passed))`
     returns 1 and writes no motion.
   - **FUN_180056be0**(nc_file, recs, z, n, 0, 0, 0, &first, n_entry, n_exit, 0, z, &tabs (none), **1**, ..): the contour pass writer with
     the finish flag. It writes records 2..n; record 1 is where the plunge went. With param_5 = 0 it clears `first` (decomp/mcmill_ctour.c
     l.8099-8115), so only the first pass's plunge_move rapids to the clearance / retract height. Feed (l.8117-8124): op +0x13f0 when op
     +0x13fc is set (records **0x1458 / 0x1464** on the HST record, read literally), else op +0x310 (the override above or the op feed).
   - `*count += n - 1`.
   - param_6: `retract_move(op, prev point, z, ..)`.
   - **FUN_180094fb0**(op, i, level, last) (l.99950): i < n - 1 -> op +0x860 (0x8c8); otherwise depth cuts (op +0x800 = 0x868) and level
     != last -> op +0x829 (0x891); else 0. When 0: **FUN_1801afb70**(0x80 on the last pass of the last level, ..) = `set_heights(z, z)`
     (unless flag 0x80 and last pass) then `set_heights(z, top)`: no motion, only the heights the next retract / plunge use.

## 2. FUN_180051990 for this caller (l.55862-56680)

Arguments as above: param_8 = level == 1, param_9 = level == last, param_10 = param_11 = 1, **param_12 = 0**, param_16 = comp type,
param_19 = side, param_20 = 0. ctour_prm = op +0x1220 for opcode 0x86 with style < 5 (set_ctour_prm l.48480), so ctour_prm +X is record
X + 0x1288.

- Lead flags (l.55946-56045) all need op +0x888 (0x8f0, Lead In/Out on). local_196 / bVar21 (the "use entry / exit point" records) need
  param_12, 0 here. **With leads off** only the offset runs and n_entry = n_exit = 0 (DAT_1804f16fc = 2, DAT_1804f1700 = n).
- Offset (l.56080-56160), when not (param_16 == 1 and D > tol and op +0x56c and ctour_prm +0xe0 in {0, 2, 4, 5}): if |d| > 1e-12 or
  ctour_prm +0x228 (0x14b0) > tol or ctour_prm +0x240 (0x14c8) > tol: `ccomp_pock_from_ctour(recs, 1, &n, d, side, ctour_prm +0x10
  (0x1298), set_min_fil_angle(op +0x56b = 0x5d3), &ok)` (plus extra calls for +0x228 / +0x240). Else ok = 1 only for param_16 == 4 (Off);
  otherwise ok stays 0 and FUN_180094540 throws.
- ccomp_pock_from_ctour (mccore 0x1805d5e50, decomp/mccore_ccomp_pock.c): ctour_to_pock_bound, `ccomp_pock(b, &out, d, side, minfil,
  p6, 0, 0)`, and the **first** bound of the result back to records (ok = 1); no result -> ok = 0.
- With leads on: double_up / ccomp_pock for the lead room, FUN_1801c24a0 lead pieces, FUN_180054420, FUN_1800566e0 / FUN_180050a10
  (overlap), FUN_1801c46f0 (gouge check), adjust start / end: **NOT DECODED for this caller** (read, not checked against the contour port).

## 3. Blend Mill (style 4): FUN_1800349c0 l.37766-37796, walls from dcGetCrvs

After each level's last pass (and its retract when the method retracts), when 0x1241 is on:
1. Spindle override (0x14c5 -> op +0x328 = 0x14c0) once for the block.
2. `wr_sof` when no depth cuts (op +0x800 = 0x868 off), op +0x1228 (0x1290) set, or level (local_5368) == last (local_5374[0]).
3. For each wall of DAT_1804a8240 (dcGetCrvs, formats/hst2d_blend_mill.md 4.6): `retract_move(prev NCI point, z, ..)`,
   `bnci_wr_ctour_marker(1, 1, 1, z, top, 0, 0, 1, n_actual_depth_cuts, 0)`, **FUN_180094f20(wall, top_of_stock, z, level)** - the
   decompile shows four arguments; from the disassembly at 0x18003548d: last = local_5374[0] (the depth count, 1 without depth cuts),
   **param_6 = 1** (r13b), count = [rbp-0x20], ok = local_5378 (not read afterwards) - then `retract_move(prev NCI point, z, ..)` again.
   retract_move (mccore 0x18089f390) does not test the tool-down flag: when the tool is already up and Rapid retract is off it writes a feed
   move to the feed plane and a rapid back up (copied).
4. level + 1 (only when finish passes are on).
5. Then the writer's clear_move / retract_move at the last Blend pass point, as before.

Walls (dcGetCrvs l.36695-36967): the Blend passes' compensation adds n x spacing to the wall stock; for comp Off / Outside a second offset
per chain (d2 = D / 2 + d + s for Outside, -D / 2 for Off); W = those or the extended chains; G48 / G50 (reversed) by the side flag vs
0x126e; one wall for Left / Right, two for Off / Inside / Outside. Comp direction >= 5 makes no walls.

**Ported** (cam2d_blendmill.c): everything above with leads off, comp type Computer (0) or Off (4), records 0x14b0 / 0x14c8 zero. Each
finish pass: plunge_move (bm_plunge), the records 2..n at z (lines; arcs as one arc record each), retract_move (bm_retract), then
set_heights(z, top) unless FUN_180094fb0. The ctour marker and FUN_1801afb60 write no motion; the Blend port writes no markers.
Spindle override (2026-12-10): l.37768-37777 set op +0x328 = op +0x1458 before the finish block's wr_sof, so that block's 1002 carries
record 0x14c0 as its rpm (Move.dent 8 -> nci_write.c W.fin_ovr -> wr_1002 +0x38); restored after the walls (l.37790-37793). The feed
override is not applied there (op +0x310 is set only inside FUN_180094540, after the wr_sof: the passes' feed).
Keep tool down (2026-12-10, record 0x8c8 = op +0x860): FUN_180094540 l.4770-4790 call FUN_180053e70 (l.57488-57600) when the pass start is
farther than nc_tol from prev_gr_nci_pt. FUN_180053e70 only computes: ctour_to_pock_bound of the wall, then bound_line_inters (mccore
0x1805e2120, max 0x32) with the link P -> S, or with cc_in_computer the two lines beside it at +-D/2 (rotate_pt + l_offset, l.57534-57541);
it fails when a crossing has t in (0, 1) and is farther than nc_tol from both line ends (l.57566-57580). Failed: FUN_1801afb70 =
set_heights(z, z), set_heights(z, top) (decomp/mcmill_hst2d_dyn.c l.6053-6066) before the plunge_move; passed: the heights stay, and after a
pass with i < n-1 FUN_180094fb0 returns op +0x860, skipping the set_heights (cam2d_blendmill.c fin_kd_ok; the crossings use cam2d_pock_zz.c
zz_bound_line, Pocket's port of the same routine). The dialog keeps 637 hidden (MapToDlg l.231168), so only a stored op reaches it.
Depth Cuts flags (2026-12-10): op +0x800 / +0x829 (records 0x868 / 0x891) are read from the Depth Cuts page's values (CamParams
mc_depth_on / mc_keep_down); hst_record patches only the HST block (>= 0x1228), so before this a new op's finish block test used the
defaults op's 0x868. The LinuxCNC post (ours) writes no S word for a 1002 inside an op; the NCI (save, .pst post) carries the override.

**Refused** (op->error, "NOT DECODED" / "NOT PORTED"): Lead In/Out on (0x8f0); comp type Control / Wear / Reverse Wear (FUN_180051990's
param_16 == 1 branch and the writer's 41 / 42 / 140 codes); 0x14b0 / 0x14c8 set; a second wall offset in several pieces; finish with comp direction >= 5. A ccomp_pock_from_ctour without result ends the wall
silently, as Mastercam's throw does (the caller ignores the ok flag).

[inference] The extension lines dcGetCrvs puts before / after the chains are new pock_bound entities whose +0x68 is read as 0
(RecordBoundaries_Add_PockBnd's entities), so FUN_180095000 does not run for them either.

The page (cui_opdlg.c BLMI, pf_en_rule): 2916, 627 / 620, 628 / 621, 630, 3312, 3314, 1819 live for Blend Mill; the group's buddies
(MapToDlg FUN_180149450 l.231136-231144: 627, 620, 628, 621, 630, 637, 3312, 3314, 1290) need the group; 620 / 621 also their check
(FUN_180148f60); 1819 is no buddy and always enabled (formats/opdlg_fields.tsv corrected for 630 / 637 / 1819). 637 (hidden) and 1290
(items NOT DECODED) stay greyed.

No Mastercam NCI of Blend Mill exists, with or without finish passes: unverified (formats/hst2d_blend_mill.md 8).

## 4. Peel Mill (style 3) and Dynamic Mill: FUN_18029cb90 (CHST2DDynamic::Execute, vtable 0x1803775c8 slot 1)

Calls at 0x18029d12a / 0x18029d1a3: `FUN_180094540(bound, top_of_stock, z = param_7, level = param_9 (r15w), last = n_depth_cuts, 0,
&local_b0c)` when its finish flag param_5 != 0 - **param_6 = 0**: no plunge / retract. Bounds: the +0xf0 / +0xf8 list (slot 0x28 of
the work item = the finish bounds) when not empty, else the +0x90 bound. The NCI goes to a temp file ("locBnci.tmp") and
**FUN_18029f830** (ConvertBinaryNciToTranslateFormat) turns it into 0x88-byte translate records (type 4 line / 6 arc at +0x7c, flags +0x80:
2 feed / 0 rapid, feed +0, end +8), skipping markers and other codes, adds the ActiveOrigin and appends one group (FUN_1802bd100, header
depth = the lowest z). OutputMotionToBnci then writes the records and links the groups (hst_group_link).

CHST2DProcess::PackageSomething (decomp/mcmill_hst2d.c l.5480) calls Execute at 0x1802b262d with param_5 = 1, top (xmm11), z =
FUN_1802ca590(dc, level) (xmm13), level; the second call at 0x1802b2e80 passes param_5 = 0. For Peel the finish bounds are CHST2DProcess
+0x340: the two side chains with the user extensions, built in PreparePockBoundsPeel l.8244-8714.

### 4.1 The +0x340 finish walls (PreparePockBoundsPeel l.6630-6657, 6823-6836, 8243-8714)

local_260 = [first, second]: one chain -> ccomp_pock(chain, dR, 'R') and ccomp_pock(chain, dL, 'L') (set_min_fil_angle(2)); two chains ->
the chains' bounds, or their offsets by |this +0x150| when the wall stock <= -tol. Finish Climb (0x126e = 0): wall 1 = the second reversed,
wall 2 = the first; Conventional: the first reversed, the second. Reversed: entities in reverse order (lines swap ends, arcs start += sweep,
sweep negated), the exit line E + T(1) x extX -> E first and the entry line S -> S - T(0) x extE last; forward: S - T(0) x extE -> S first,
E -> E + T(1) x extX last. A line only when its entity is not a point and ext > this +0x48 (record 0x1288). extE / extX = the roughing's
entry / exit extensions. Finish on: this +0x150 += n x spacing (l.6849-6852) - the roughing's wall stock (with the default spacing 10 the
roughing band of rt_peel_finish vanishes: as decoded).

### 4.2 The finish group

Per pass FUN_180094540 with param_6 = 0: FUN_180056be0's record 1 = code param_5 = 0 (a rapid) to the start at z (mcmill_ctour.c
l.8092-8110), written by gr_lin_mill(code 0, record 1's point, .., depth) at l.9686-9690 (param_14 = 1 -> bVar50 / cStack_12b47 = 0,
l.7718-7719; tab list param_13 = &local_148 = 0, FUN_180094540 l.4600 -> the no-tab path), so FUN_18029f830 keeps it as a type-4 rapid, then the pass at the finish feed (op +0x13f0
when 0x1464, else op +0x310 = 0x14b8 with 0x14c4, else the feed). OutputMotionToBnci writes the group like the others (sVar15 = 3, rapids
too); the port hands it to mcce_moves after the roughing records, at the first level's z, and the depth copies copy it, dropping it below the
last level unless 0x1290 (l.4331-4334; dialog 630 is the inverse). Pass offsets as in section 3 with the wall stock 0x2e0 added only when > 0
(l.4683-4693, style 3).

Keep tool down (0x8c8, 2026-12-10): l.4770-4790 run FUN_180053e70 whatever param_6 is, but it only computes (section 3) and its result
only picks FUN_1801afb60's flag (returns 1, no motion, decomp/mcmill_hst2d_dyn.c l.6044-6049) and whether FUN_1801afb70 sets heights; with
param_6 = 0 no plunge_move / retract_move reads them and FUN_18029f830 keeps only motion records: no effect on the group - no longer refused.

**Refused** (NOT DECODED / NOT PORTED): everything section 3 refuses; the spindle override 0x14c5 (OutputMotionToBnci l.4526-4528 writes
bnci_wr_4(0, op +0x1458) after the finish group's marker; FUN_180045770 holds it until after the group's first record (decomp/mcmill_all.c
l.49236-49305) and gives the group's wr_sof the override rpm (l.49907-49924) - the Peel port writes no group blocks); a side offset in several pieces; a side at distance 0; chains with partial first / last entities;
more than one wall-stock piece (which Execute call writes the finish).

## 5. Dynamic Contour (style 2)

FUN_1801b58f0 l.11533-11537 (call at 0x1801b64e8, args from the disassembly): after each wall-stock piece's MCCECalcDynPock output
(FUN_1801b07d0), when op +0x11d9 (0x1241): `FUN_180094f20(piece = local_2dd8 (the bound after FUN_1801ac7e0), top_of_stock, pock_depth,
level = sVar21 (di), last = *0x180303310 = n_depth_cuts, 0, &count)`. Without tapered walls n_depth_cuts is set to 1 for the loop
(l.11373-11385), so level == last and the finish is written at the first level; FUN_1800451f0 (decomp/mcmill_all.c l.48660-48830) then copies
everything to the further depths, the finish ctour included (its marker byte +0x32 = 0: Z shifted; marker layout from mccore
bnci_wr_ctour_marker, ~/mastercam-re/work/ctour100/mc_marker.c). FUN_180094540 for style 2: no wall-stock term (l.4683-4693), side 'R' when
op +0x56a (0x5d2) == 1, else 'L' (l.4722-4730). The roughing keeps room for the passes through CDynPockParm +0x100 / +0x108 = n / spacing
(LoadDynPockParm l.13303-13306; prep_ctour W = n x spacing, already ported).

Since 2026-12-10 the ok flag is known: FUN_180094f20 is FUN_180094540's try wrapper; its catch funclets (0x1802de090 / 0x1802de0b5, from
the .pdata / FuncInfo tables) set *param_8 = 0, and for this caller param_8 = FUN_1801b58f0's success flag (r15, stored at 0x1801b64a7;
0x1801b64ed jumps to LAB_1801b6719 when it is 0): a pass without ccomp_pock_from_ctour result fails the op (the port: op->error).

### 5.1 FUN_180045770's links (decomp/mcmill_all.c l.48858-49960, read 2026-12-10)

FUN_1801b58f0 l.11596 calls FUN_180045770(1, 0, ..), which rewrites the op's temp NCI ctour by ctour, in file order (FUN_180044d00 lists every
marker, no filter; the sort FUN_1800451a0 is skipped for opcode 0x86, l.49012-49014). Marker layout (bnci_wr_ctour_marker, mccore
0x180091d80): +0x18 group, +0x1a, +0x1c depth index, +0x20 depth, +0x28 top, +0x30, +0x32 (0: Z shifted by the copies), +0x33 finish flag
(local_bea), +0x34 n_actual_depth_cuts (local_bc4), +0x36 (local_bba). FUN_1801b07d0 (l.300263-300610, the roughing writer) writes
marker (1, 1, 1, depth, top, 0, 0, 0, n_actual, 0) at the first non-rapid record after a rapid run, then the records; rapid records only
call FUN_1801afb70 (set_heights), and with its flag 0x10 (always from FUN_1801b58f0) there is no final one. FUN_180094540 writes
(1, 1, 1, z, top, 0, 0, 1, n_actual, 0). n_actual = FUN_1801ba5d0's count (calc_depth_cuts' arithmetic, = the port's depth count).

- Every marker: set_heights(depth, top) (l.49101).
- A finish marker (+0x33 != 0) is processed only when ctour_prm +8 (op +0x1228 = record 0x1290) != 0, or its depth index == n_actual, or
  op +0x800 (record 0x868, depth cuts) == 0; else the whole ctour is skipped (l.49907-49927). **This is the 0x1290 = 0 case**: with depth
  cuts the finish passes are written only at the last depth. Processed: op +0x310 = ctour_prm +0x230 (op +0x1450, record 0x14b8) when
  +0x23c (0x14c4), op +0x328 = ctour_prm +0x238 (op +0x1458, record 0x14c0) when +0x23d (0x14c5); both restored at the next non-finish
  ctour (l.49136-49147).
- The ctour's first record (bVar14, l.49500-49730): when it is not the first ctour, the tool is down, (group or +0x30 changed, or +0x36 = 0 -
  always here) and the record's end is farther than nc_tol from the last point: ctour_prm +0xe0 (0x1368) 1 / 3 adjust local_bd0 (3D; not
  this op), set_heights(bd0, bd0), retract_move (same group; else clear_move / retract_move per op +0x111 / +0x2b1), set_heights(depth,
  top) (l.49620-49680). Then wr_sof (l.49682) and plunge_move(record end, depth, cVar31) (l.49685-49725; cVar31 = 1 for the first ctour
  only), unless the tool is down, |bd0 - depth| <= tol and the end is within tol of prev_gr_nci_pt (cancel_q_1000: no block, no move). The
  first record itself is not written.
- End (l.49933-49950): set_heights(last depth, start top), init_depth = depth + op +0x128 (not below the depth) when (op +0x111 or +0x121)
  and op +0x130, clear_move at the last point.

**Ported** (cam2d_blendmill.c dc_finish / dc_link_in / dc_link_out / dc_link_end, cam2d_dyn.c gen_dyncontour_mcce): per depth copy k and
wall-stock piece, the piece's roughing (trailing rapid records dropped when a finish follows) then, when kept by the rule above, the passes
(fin_prm style 2, fin_pass) linked as above, the passes' blocks with the overrides (Move.dent 8 | 16 -> nci_write.c W.fin_ovr: rpm op
+0x1458 with op +0x145d, feed op +0x1450 with op +0x145c), marker top = the previous copy's depth (FUN_1800451f0). After a pass: the
retract and wr_sof before the next roughing ctour (the op's rpm / feed back) and FUN_180045770's end clear_move after the last.
Keep tool down 0x8c8: no motion effect (param_6 = 0; FUN_180045770 retracts on +0x36 = 0 whatever 0x860 is). Page 3301 is live (cui_opdlg.c
DCT) except the comp type 0x5d0.

The roughing ctour after a finish pass (2026-12-10, dc_link_out): FUN_1801b07d0 writes nothing for its leading rapid records, so the
ctour's first record is the first cutting one; FUN_180045770 sets heights (depth, top), retracts as above, wr_sof, and with local_bf1 = 0
(op +0x888 leads off, l.49088-49095; leads are refused with finish passes anyway) plunge_move(that record's end, its own z dVar6, cVar31)
(l.49704-49715; cVar31 l.49684-49695 = 0 here) in place of the record, unless the tool is down at that point within tol (cancel_q_1000,
l.49724). The records after it are written as they are; the further rapid runs inside a piece's roughing (each a new ctour of
FUN_1801b07d0) keep the existing Dynamic Contour roughing port (mcce_moves), as without finish passes - not changed here.

**Refused**: everything section 3 refuses; pieces whose entities are not known (dc_finish ne = 0); tapered walls (the FUN_180050910 path).
Unverified: no Mastercam NCI of a Dynamic Contour with finish passes. Scenes rt_dctour_finish, _2p (2 passes + overrides), _depth (depth
cuts, last depth only), _alldepth (3319 off = 0x1290 on).
