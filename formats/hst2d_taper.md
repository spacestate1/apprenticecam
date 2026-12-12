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
- Island facing (0x1740), every style: the loop l.5835-6064.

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
box and added to the islands (FUN_1801ac1a0), arcs as chords within argument 4. Not read: the arguments 4-6 at the call (lost by the decompiler: the
disassembly near 0x1802b2bxx), FUN_1801ac310, FUN_1802b1c10 and FUN_1801aef70 (this+0x16b).

## Test
tools/tests/hst2d_levels_test.sh: the posted NC's wall per level against the formula, and over / round the island per level. Broken on purpose once (taper x 0.9, the
island list not filtered): 8 of 12 checks red.
