# Drill point sorting (Mastercam 2017 mcmill)

Decoded 2026-12-05 (branch drill-tap) from `decomp/mcmill_all.c`. The guides were the videos "Mastercam 2017 - #08 - Drill &
Tap Holes" (2rHWXQn4ZQ0) and "Drill Operations for Tapping - Mastercam 2021" (pC5fj76y-tM), with notes in
`~/mastercam-re/work/videos/tapping_notes.md`. Everything below cites the code. The videos only showed where to look.
Code: `viewer/drill_sort.c/.h` (the engine), `viewer/core_ui/cui_chain.c` (the Sorting... button, `drill_sort_*`),
`viewer-qt/src/chaindlg.cpp` `DrillSortDialog`. Test: `tools/tests/drillsort_oracle.py`.

## 1. Where the method lives
* Each op has a method (short) at **op +0x1202**, which is **record 0x126a** (record = op struct + 0x68). Opcode 0x12 uses
  +0x12d2 and opcode 0x6a uses +0x125a instead (FUN_1800711b0 l.75774).
* The session's `drill_options` is DAT_1804f1810:
  * +0 method, +2 last method (set at the Sorting dialog's OK when > 0; Re-Sort in the Drill Point Manager uses it).
  * +4 Draw path, +5 Filter out duplicates, +8 rotary angle (radians), +0x10 the cross-sort value, +0x30 Depth filtering
    (combo 572: 2276 Off / 2277 lowest Z / 2278 highest Z).
  * Session defaults (tp_pt_mgr l.82775-82787): method 0, Draw path 1, Filter out duplicates = (product bits & 0x120) == 0.
* When the Drill Point Selection runs for opcode 2, tp_pt_mgr (l.82870-82880) loads the op's method first.
  * If the dialog changed the method, it sets DAT_1804f1868 = 0xffff and marks the op dirty. On OK it writes op +0x1202
    (l.82611).
* FUN_1800711b0 sorts (FUN_180076d20) only when DAT_1804f1868 (the method last sorted with) differs from the op's
  method. So points added later with the same method stay where they were added. The 2017 video shows the old points
  not re-sorted at 6:42 (Point 8, 3, 1, 4, 5, 2, 6, 7 after Add points; the old order 3, 1, 4, 5, 2, 6 kept), but Point 8
  is listed first although the insert arrow was at the end (re-read 2026-12-09, was: The 2017 video shows this at 6:40.)
* Corpus (net, 1366 files):
  * Every 2017 / X9 drill op (opcodes 2 / 0x1c) has 0x126a = 0, except type 0x1c ops in the Handbook Volume 3 "DRILL
    TOOL AXIS CONTROL PLANE" (2017, X9, and 2018 at +8 = 0x1272) and "DRILL TIP CONTROL PROJECTED POINT" (X9). Those
    have **17 = Point to Point**.
* Ours:
  * `CamParams.drill_sort` is read from 0x126a (cam_fileop.c; values above 45 read as 0, as FUN_180076d20 does) and
    written back (mcam_saveops.c) for Drill ops.
  * A new op starts at 0 (the gallery pick resets it). This is the default op's value, but we do not read the defaults
    file for it.

## 2. Methods (FUN_180076d20 l.79917)
Names = mcmillres string 2226 + method. Axis codes: 1 = +X, -1 = -X, 2 = +Y, -2 = -Y, 3 = Z. MOVE = the axis along a row
(uVar6). ROW = the axis the rows are ordered by (uVar4).

| method | name | MOVE | ROW | after the sort |
|---|---|---|---|---|
| 1-4 | X+ Y+, X+ Y-, X- Y+, X- Y- | ±1 | ±2 | - |
| 5-8 | X ZIG± Y± | ±1 | ±2 | zigzag FUN_180077ba0 |
| 9-12 | Y+ X+, Y+ X-, Y- X+, Y- X- | ±2 | ±1 | - |
| 13-16 | Y ZIG± X± | ±2 | ±1 | zigzag |
| 17 | Point to Point | - | - | FUN_180077480 |
| 18-29 | rotary (2244-2255 ...) | various | | FUN_180078490 for some: NOT PORTED |
| 30-45 | cross | various | | FUN_180072d60 first, FUN_180077fd0 for some: NOT PORTED |

The full per-method table is in the dispatcher. Each sign follows the name (e.g. 2 "X+ Y-" = MOVE +X, ROW -Y). Values
above 0x2d are set to 0.

## 3. The 2D sort (FUN_180077970)
* The points come from FUN_18006caf0, in 0x388-byte entries; coordinates are at entry +0x98.
* For each point i = 1..n-1, FUN_18006db40 finds its place among 0..i-1 and FUN_180071520 moves it there.
* Esc aborts with 2400 "Drill: sorting terminated". Progress text: FUN_180077150.
* Comparator FUN_18006bc30(a, b, K1 = ROW, K2 = MOVE). Coordinates are in op-plane coordinates (FUN_180072200:
  FUN_180072240, which resolves view-dependent points to world, then wpt_to_op). "a after b":
  * If |a.K1 - b.K1| >= tol_exref: the result is sign(K1) * (a.K1 - b.K1) > 0.
  * Otherwise: if K2 = 0 the result is false; else sign(K2) * (a.K2 - b.K2) > 0.
* Insertion FUN_18006db40:
  * If the point is not after p[0], it goes to 0.
  * If it is after p[i-1], it goes to i.
  * Otherwise binary search: mid = (lo + hi) / 2. If the point is after p[mid], lo = mid; else hi = mid. When hi - lo = 1,
    it goes to hi.

## 4. Zigzag (FUN_180077ba0, methods 5-8 / 13-16)
* Walk the sorted points.
* A row is a run whose ROW coordinate stays within tol_exref of the run's first point. A difference > tol_exref (strict)
  ends the row; the last point also ends its row.
* For a row of 2 or more points after the first row: take the world 3D distance from the previous row's last point to
  this row's first point and to its last point. If the last is strictly nearer, reverse the row (FUN_180076340).

## 5. Point to Point (FUN_180077480, method 17)
* It prompts 2283 "Select sorting start point" (point_proc_assoc), unless a start point is passed in (that is the
  FBM case).
* The start point is converted with world_to_view(op +0x572).
* Then it repeatedly takes the point strictly nearest (3D, view coordinates; best starts at 1e38, ties keep the earlier
  point) to the current point.
* The picked start point is not stored in the op.

## 6. The Sorting dialog (point_sort_dialog @1801f7890)
* Sheet CPtSortTab (FUN_1801f6a40), caption 2275 "Sorting".
* Pages: 2D sort 258 (CPtSort), Rotary sort 348, Cross sort 393 (the last only without product bit 0x10). The active page
  is chosen by the method: 1-17 2D, 18-29 rotary, 30-45 cross.
* CPtSort controls:
  * BTN1..BTN18 = ids 1515..1532 (bitmap check buttons). Images come from FUN_1801f3e90 (mcmillres bitmaps 0x96f..0x97e,
    0x985, 0x10f). Tooltips are the method names (FUN_1801f42a0). BTN18 is disabled.
  * Button -> method (FUN_1801f3f70): BTN1..4 = 1, 5, 9, 13; BTN5..8 = 2, 6, 11, 15; BTN9..12 = 3, 7, 10, 14;
    BTN13..16 = 4, 8, 12, 16; BTN17 = 17 (Point to Point).
  * A click (FUN_1801f4b20) presses that method. Clicking the pressed one again sets 0.
* OK (FUN_1801f6da0) on the 2D page: options +0 = the method, +4 / +5 = the checks, +8 = 0, +0x10 = 0, +0x30 = the combo.
* In the Drill Point Selection the dialog is reached through Sorting... 336 (FUN_180073610 case 0xd). In the Drill Point
  Manager it is reached through Sort options (FUN_180088350): that stores the method into the op and re-sorts at once.

## 7. Ours (2026-12-05)
* The engine ports methods 1-16 and 17 as decoded. Rotary and cross are refused (-1).
* The Drill Point Selection's Sorting... is live for the Drill op and opens `DrillSortDialog` (2D page only; Rotary / Cross
  tabs greyed).
* Greyed:
  * Point to Point: the start-point pick is not ported.
  * Draw path, Filter out duplicates, Depth filtering: their effects are NOT DECODED.
  * Help.
* At the Drill Point Selection's OK, a changed method sorts every picked point in the op plane's coordinates (TAP-1, section 10).
* The op stores the method (record 0x126a).
* Script steps: `drillsort`, `drillsortbtn:N`, `drillsortok`, `drillsortcancel`, `drillsortdump`.
* The Drill Point Manager (dialog 2074) re-sorts an existing op, ours or stored: formats/drill_point_manager.md (2026-12-05).
* Not ported:
  * The rotary / cross sorts.
  * The Point to Point start pick.

## 8. Oracle
`tools/tests/drillsort_oracle.py`:
* Corpus Point to Point ops: the stored order is reproduced from the reversed points with start = the stored first point,
  4 / 4. These are weak checks: 3 distinct parts, and the start pick is not stored.
* Self-checks of methods 1-16 on a 3 x 3 grid with one row's Y within tol_exref: 16 / 16. They check the decoded rules
  against the names, not Mastercam output: no 2D-sorted op exists in the corpus.

## 9. Drill points picked on solids (2026-12-05, user request "snap to the center of holes in solids")
* **Mastercam 2017, as decoded.** The Drill Point Selection's manual mode gets every pick from point_proc_assoc
  (mcmill @1800722f0, decomp/mcmill_all.c l.76674). That calls point_proc_ap, the AutoCursor point entry, with no
  separate solid code.
  * A point whose entity is a solid (type 0x10000) is kept with sld_add_last_fastPoint_toolp (l.76796). This writes the
    op's TP kind 27 record ("picked on a solid", tools/mcam_ops.py).
  * The AutoCursor on solids is formats/ui.md "AutoCursor on solids" (mcgeomsld sld_search_fast, mcgeomsld_snap.c:1163-1650):
    * The edges within 10 px of the cursor ray are taken front to back.
    * Per edge, an Endpoint, Midpoint or Quadrant within sel_dist / 2 wins.
    * Else, for a circle edge whose nearest point lies within sel_dist / 2, the snap is the **circle's centre** (kind 2,
      :1557-1600).
  * So a click on a hole's edge gives the hole's axis point at that edge's Z: the top edge when it is the front-most edge
    under the cursor. A click near one of the edge's quadrant points gives that quadrant instead.
  * A click on the hole's cylindrical face away from its edges gives no edge feature. What point_proc_ap then returns
    (a free point / the face point) is NOT DECODED (TAP-3).
  * The 2017 video (2rHWXQn4ZQ0) picks wireframe points only. The 2021 video picks holes on a solid through the 2021
    Hole Definition panel, which is not 2017.
* **Ours:**
  * In the Drill Point Selection, a click on no wireframe point or arc runs the AutoCursor (cui_snap.c geo_snap, which
    now reports a solid-edge winner in `geo_snap_sld` / `geo_snap_sld_r`). A winner on a solid edge (End / Mid / Quad /
    Center) adds its point (core_ui `drill_pick_snap`), with d = the circle's diameter for a Center.
  * A click on a wireframe point or arc keeps the existing rule: the point, or the arc's centre.
  * The hole keeps its x / y / z (TAP-2, section 11): with incremental depths the posted Z follows the edge's Z.

## 10. The sort's coordinates (TAP-1, 2026-12-05)
* **Mastercam:** FUN_180077970 compares the points through FUN_180072200 = FUN_180072240 (a view-dependent point to world)
  then wpt_to_op (mccore @1800a5950: world_to_view(p - op origin +0x5c0, op view +0x578)), decomp/mcmill_all.c l.76640-76672.
  So every method sorts in the op's Tplane coordinates (X / Y of the Tplane, Z along its normal). The zigzag's 3D distances
  (FUN_180077ba0) are the same in any frame.
* **Ours:** core_ui `drill_sort_holes(holes, n, method, tpl)` converts each point with `plane_w2v(tpl->tplane, tpl->torg)` and
  calls `drill_sort_2d`. The Drill Point Selection's OK passes the new op's active Tplane (InitOperation, `planes_set_active`);
  the Drill Point Manager passes the op's own planes. Sorting... is no longer limited to Top.

## 11. The points' Z (TAP-2, 2026-12-05)
* **Mastercam:** the TP point record keeps the point's world XYZ (+0x98). bnci_drill (decomp/mcmill_all.c l.69483-70300) per
  point, with p = the point in op coordinates (section 10's transform):
  * top = op +0x280 (record 0x2e8), + p.z when op +0x288 (record 0x2f0) is set (l.69827-69829);
  * R = op +0x128 (record 0x190), + top when op +0x130 (record 0x198) (l.69830);
  * clearance C = R; with op +0x111 (record 0x179) C = op +0x108 (record 0x170), + top when op +0x110 (record 0x178)
    (l.69831-69833);
  * depth = op +0x138 (record 0x1a0), + p.z when op +0x140 (record 0x1a8), minus the tip compensation (bnci_drill_depth
    l.70407-70421);
  * a point whose start height differs from the tool's height ends the cycle (80), moves up over the previous point or over
    the new point (l.69880-69899, l.69962-70119), then starts a new 81; equal heights give 100 records.
* **Ours:**
  * `Hole.z` (cam2d.h) = the world Z: Drill Point Selection picks (wireframe point / arc centre / the AutoCursor point on a
    solid edge), stored ops (cam_fileop: the TP's +0xa8, or the arc / point entity's Z), the project file (`HOLE x y d z num`,
    z / num written only when not 0) and the save (TP +0xa8: the entity's Z, or the hole's own when it has no entity).
  * The op's heights are resolved against the first point's Z (as before: params_from_record's cz). `cam_drill_hole_heights`
    gives each point's R / depth / clearance from its Z minus the first point's, by the rules above; `cam_drill_rebase`
    moves the resolved heights when a reorder (sort, Drill Point Manager) puts another point first.
  * gen_drill (cam2d.c), the LinuxCNC post's drill events (nc_post.c: per-point depth and R; with canned cycles a Z word when
    the depth changes, G80 + rapids + a new cycle when R changes) and the legacy G-code writer follow it. With every point at
    one Z the moves and the NC are unchanged (post_identity: 1125 / 1125 NC files equal, section 12).
  * Non-Top tool planes: the refusal "points / circles in a tool plane whose Z is not the world Z" is gone; the holes are
    converted to the op frame with their Z.
* The corpus has no drill op with incremental heights and points off Z 0 (all 6 ops with Z != 0 are Handbook Vol 1 BLOCK
  ops 4-6, 2017 and X9, Z -0.65, absolute).

## 12. Oracle (TAP-2)
`python3 tools/tests/drill_pointz_oracle.py [OUTDIR]`:
* A. The stored NCI of BLOCK 2017 / X9 ops 4-6 vs this program's regeneration from the part (cam_cli fileop: the app's path):
  per point x, y, depth and R: **36 / 36 equal**.
* B. Self-consistency (no Mastercam data): BLOCK 2017 with the op's incremental flags patched (top 0x2f0, R 0x198, depth
  0x1a8, alone and together; and the same with points 2 / 4 moved to Z -0.3, so the heights change between points): the app
  path vs this program's bnci_drill port (cam_cli nciw) vs the rule above written out: **198 / 198 points equal**.
* nciw_drill_oracle.py stays 28 / 28. post_identity.sh (old = the merge a3385572, new = this branch; user parts + test parts +
  BLOCK copies, every post switch): 1125 / 1125 NC files identical; the only stdout difference is the synthetic Z-mix part's
  move count (its op cannot be posted: op 1 uses cutter compensation in control).
  * Mask on Arc (greyed) and the TP kind 27 record on save are NOT PORTED.
  * Script steps (tests): `drillholes` (the picks) and `sldcircles` (every solid's circle edges). `chainat:X,Y,Z` takes
    an optional Z.
* **Scene** `drill_pick_solid` (op_scenes): a 100 x 50 plate with holes D10 at (50, 25) and D6 at (20, 25), extruded
  10.
  * Iso view; clicks at 45 degrees on each hole's top edge (Z 10). Both picks are kind 5 (Center) at exactly the top
    edge circle centres (50, 25, 10) / (20, 25, 10), i.e. the `sldcircles` 0.13 / 0.15 centres, with d 10 / 6.
  * A click off the solid adds nothing.
  * The post drills X50 Y25 and X20 Y25.
* **Oracle:** none from Mastercam. The net corpus has no drill op with kind 27 points (1366 files scanned).
