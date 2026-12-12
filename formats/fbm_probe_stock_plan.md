# FBM Drill, Probing, Stock Model - plan and survey (started 2026-10-28, branch toolpaths2)

User request 2026-10-28: "lets get the FBM drill stuff done and translated" + "and probing and stock model". Order: FBM Drill, then
Probing, then Stock Model. Rules as always: decoded code with citations, NOT DECODED / ours labelled.

## 1. FBM Drill (opcode 0x88 = 136)
Ghidra: mcmill.dll in ~/mastercam-re/ghidra (project mc2017); mcgeomsld.dll in ~/mastercam-re/ghidra_sld (project sld). Dumps (gitignored):
decomp/fbm/mcmill_fbm_entry.c (BnciFbmDrill, FBM_DrillAssoc / Dialog / SetDefaultParameters, OkayToRunFbm, RedetectFbmDrill, ...),
decomp/fbm/sld_detect.c (solidDetectDrillSuspects & the sdetect_* family, depth 2). decomp/mcmill_all.c holds every mcmill function.

### 1.1 Structure (survey)
- **Start**: ribbon / gallery "FBM Drill" -> mcmill FBM_DrillAssoc @1800a37a0: refused without the 3D product bits (GetProdEnableBits & 2 /
  & 4) or with no visible solid (sld_get_num_solids_visible < 1); product_level_ok(1); OkayToRunFbm(1, 1) @1800b0750; InitOperation(op,
  0x88); the parameters dialog (edit_operation -> FBM_DrillDialog @1800a3b70, CFBM_DrillDlg FUN_1800c7900, OnOK_Page FUN_1800ca3d0);
  then OMregenSelectedOperations -> BnciFbmDrill @1800a0650 (the generation; ~2500 lines).
- **Detection** (mcgeomsld, named symbols): solidDetectDrillSuspects @18006f350 / sld_detect_drill_suspects @18006e340 (the hole faces of
  the solid: sdetect_test_face_cyl / sdetect_test_face_cone / IsSolidFaceCone, sdetect_test_drill_face @18006d1c0, sdetect_combine_drill_data
  @18006c2c0, sdetect_create_view_info @18006ce20 / sdetect_create_min_max_info, the clash tests sdetect_clash_test_drill_faces /
  _spot_drill_clearance), DetectSolidHoleFeatures, default_drill_params (SDETECT_DRILL_PARAMS); results as sDetectDrill objects
  (AllocSdetectDrill) / SDETECT_DRILL_GEOM; stored with the op (sld_detect_create_drill_tpOp, sld_detect_read_drill_tpOp, *_begin_edit /
  _end_edit, sld_redetect_drill_suspects).
- **Operations** (mcmill, methods identified by their error strings - the functions are FUN_ addresses in mcmill_all.c):
  CFBM_Drill: AlignViewAxis FUN_18009ec60, AssignToolToHoleMap FUN_18009fcc0, AssignViewNoToArc FUN_1800a0030, AssignViewToArc
  FUN_1800a0460, CalculateDrillDepths FUN_1800a1080, CalculateOperationsDrillDepths FUN_1800a15e0, CheckArcThreadValue FUN_1800a1700,
  CombineCoaxialArcs FUN_1800a1ed0, CreateDefaultHoleMapFile FUN_1800a3340, FindDbLine FUN_1800a6010, FindDbPoint FUN_1800a6520,
  GetArcBelowChamfer FUN_1800a71a0, InitArc FUN_1800aa410, InitChamferArc FUN_1800ab8e0, InitCoaxialHighZ FUN_1800ac320,
  InitDeepDrillingArcs FUN_1800ac5d0, InitNewOperation FUN_1800ae130, InitOperationsFromArcList FUN_1800ae730, InitSpotOperations
  FUN_1800af1f0, ReadHoleMapFile FUN_1800b0cf0, RemoveSuppressedAndConflictingArcs FUN_1800b21f0 (two passes, the first only arcs with a
  parent: drops arcs FUN_18010d2e0 calls suppressed or FUN_1800fbaa0 >= 0 calls conflicting; refuses the main list), ReverseArc FUN_1800b3430,
  SortArcsForSpotDrilling FUN_1800b71e0, SortDepthPairsArray FUN_1800b75a0, SortPreviewOperationsAscending FUN_1800b7980,
  WriteFbmDrillParentOperation FUN_1800b80c0, Save / WriteFbmDrillToolpathOperation FUN_1800b8740, LoadTreeCtrlByPlane / ByTool
  FUN_1800e6f30 / FUN_1800e7c20. CFBM_DrillDetectUtils (BuildSarcListFromDetectedData FUN_1800c1160, CleanDetectedData FUN_1800c1830,
  LoadFromOperation FUN_1800c2a50, ReloadGeom FUN_1800c3ff0, ToolpathEntMatchesDetectedData FUN_1800c5cf0, UpdateSolidOperation
  FUN_1800c7360, ...). CFBM_Tools (AssignToolToArc FUN_1800fbd30, CalcTipLength FUN_1800fe930, CheckPreferredTools FUN_1800fed70,
  CheckTolerances FUN_1801001b0, InitMastercamToolIDs FUN_180100500, CreateTool FUN_180101730, ...). CFBM_DrillSolidWorksImport (SolidWorks
  hole wizard data: out of scope - no SolidWorks here).
- **Data files** (the install): fbm_drill_hole_map.map (the hole map: diameter ranges -> tools / cycles), fbmtooltable.csv.
- **Output**: a parent op 0x88 and child drill ops (spot / drill / deep drill per hole group), WriteFbmDrillParentOperation /
  WriteFbmDrillToolpathOperation; delete rule: the parent with children (opmanres 4041, formats/align_ops.md).

### 1.2 Mapping to this program (proposed)
- Detection on the part solid's B-rep = this program's XT -> OCCT model (viewer/occt/xt_occt.cpp), the PK_ face / edge queries of the
  sdetect_* code mapped to OCCT (as user decision S-1 does for the surfaces).
- The child ops = this program's Drill ops (CAM_DRILL, cam2d.c), so they post and simulate like the rest.
- Oracles: no stored FBM Drill op found in the local / internet scans (~/mastercam-re/work/hst3d/*scan.tsv): unverified unless a part turns up.

### 1.2a Detection, read so far (decomp/fbm/sld_detect.c)
- solidDetectDrillSuspects @18006f350: clears the output list; no params -> -1; no visible solid -> 0; more than one visible solid or no
  given solid -> sld_select_one_solid (prompt mcgeomsldres 0x1c9); the solid's tag -> FUN_18006a400(tag, list, params); empty entries
  removed; returns the count.
- FUN_18006a400 @18006a400: PK_BODY_ask_faces; the body box diagonal (PK_TOPOL_find_box); every face through sdetect_test_face_cyl;
  each cylinder -> sdetect_test_drill_face(face, body, diag, params, new sDetectDrill (0xf8 bytes, FUN_180069500)) - kept when it
  passes; then sdetect_clash_test_drill_faces(list, cyl faces, params, body, diag) -> FUN_180061a80 -> sdetect_create_view_info ->
  sdetect_create_min_max_info -> sdetect_combine_drill_data(list, params, 0).
- sdetect_test_face_cyl @1800671b0: PK_FACE_ask_oriented_surf is a cylinder (PK_CYL_ask) and, with param_2 = 1 (as called), the face's
  orientation flag is 0 (the face against its surface: a hole wall); keeps the face tag (+0) and the PK_CYL_sf (FUN_180066150 -> +8:
  location +0x20.., axis +0x38.., ref +.., radius +0x50).
- **SDETECT_DRILL_PARAMS** (0xa8 bytes) = the op's FBM block at op+0x1300 (record +0x1368): the detect call passes
  (CFBM_Drill+0x448)+0x140, and +0x448 is set by FUN_1800b4ee0 to the operation (op+0x11c0.. = the FBM block that
  FBM_DrillSetDefaultParameters @1800a3e20 clears, 0x1170 bytes). Confirmed on the shipped Mill_MM.mcam-defaults op 136 (record
  0x2938 bytes; its "Hole.map" path at record +0x1ea0 = op+0x1e38 as the defaults code writes). Fields (defaults code / file value):
  Named from the Hole Detection page (dialog 2795, class ctor FUN_1800df990, DoDataExchange FUN_1800dfca0, UpdateLocalOp
  FUN_1800e09f0, which writes the dialog's local op copy at (page+0x1560) + op offset + 0x20f0):
  | params | op | page control -> stored | use (decoded) | default (code) | Mill_MM op 136 |
  |---|---|---|---|---|---|
  | +0x00 dbl | 0x1300 | 664 Minimum diameter x **0.5** | r + tol < it / k -> no (k = 1000 metric, 39.37 inch) | tol x 1 (inch) / x 25 (metric) | 0.25 (= 0.5 dia) |
  | +0x08 dbl | 0x1308 | 665 Maximum diameter x 0.5 | r - tol > it / k -> no | 5e37 | 12.5 (= 25 dia) |
  | +0x10 byte | 0x1310 | 662 Include blind holes | blind holes kept (clash test) | 1 | 1 |
  | +0x18 dbl | 0x1318 | 0 | NOT READ | 0 | 0 |
  | +0x20 byte | 0x1320 | the main color | NOT READ | main color | 0 |
  | +0x21 byte | 0x1321 | 663 Limit search to plane (cleared when the plane has no view) | the axis must equal +0x22's Z (either sign; -Z = reversed), every drill gets view +0x22 | 0 | 1 |
  | +0x22 short | 0x1322 | 882 the plane's view number | that view | 1 (Top) | 1 |
  | +0x24 byte | 0x1324 | 2934 Include split holes | accept partial cylinders (no 0x1526 loop) | 0 | 0 |
  | +0x28 int | 0x1328 | Sweep angle 2935 Ignore / 667 Minimum / 668 Maximum (0 / 1 / 2) | 1: the smallest section angle >= +0x30; 2: partial faces only, the largest >= +0x30 | 0 | 0 |
  | +0x30 dbl | 0x1330 | 670 Angle | degrees | 0 | 190 |
  | +0x38 dbl | 0x1338 | 672 Step | the section sampling step | 0 | 0.5 |
  | +0x40 dbl | 0x1340 | Co-axial holes 673 (combo, mcmillres 2725..2727: 0 "From 1 plane" -> 1e38, 1 "From 2 planes" -> tol, 2 "From 1 plane if the gap is <=" -> 674 "times the drill diameter") | combine gap factor: same-radius pieces further apart than 2 x R x it stay separate (>= 1e38 - tol: no limit) | 1.0 | 1e38 |
  | +0x48 byte | 0x1348 | 2933 Include chamfers | (the arc builder's chamfer pass reads block +0x188 = op+0x1348) | 1 | 1 |
  Also on the page: 2894 Set normals toward tool plane on detect -> op+0x1d54 (int); 2895 Delete existing features on detect ->
  op+0x22f4 (int; = the FBM block +0x1134 the dialog's detect checks). 
- sdetect_test_drill_face @18006d1c0 (all read): the radius test above; FUN_180066b70(face) = 1 when **no** loop of the face is
  of PK_LOOP type 0x1526 (PK_FACE_ask_loops, FUN_180066c10 = PK_LOOP_ask_type == 0x1526; a full cylinder's end circles are such
  loops - the name of the type is not in our dumps) = the "partial" flag (+0x84); partial and +0x24 off -> no. The section test
  (+0x28 1 / 2): FUN_1800661a0(cyl, step, &min, &max): PK_FACE_find_uvbox; step = max(+0x38, curve_min_step) / k, at most half
  the v span; for v = v0 + step .. v1 - step: the surface point at (u0, v), a plane there with the cylinder's axis / ref,
  PK_FACE_intersect_surf(face, plane) -> each curve's length / radius = its angle (restrict_angle to (1e-6, 2 pi], in degrees),
  min / max over all; a PK failure -> 0 / 0 and the face fails. Then +0x21 (the view). Then the two ends: PK_FACE_find_extreme
  along +axis (ties: ref, axis x ref) and along -axis (ties: ref, the cross product), each point projected onto the axis line
  through the cylinder's location; the topology found at each extreme: an edge -> the face's loop on it (FUN_18006abe0: the
  edge's fins, the fin whose face is this face, its loop), kept when its type is 0x1526; a vertex -> its oriented edges, the
  first such loop. (Mastercam bug, kept: the -axis end's vertex case asks the +axis end's vertex.) The record: FUN_180065fd0
  adds the face to its face list; +0x28..0x38 = the +axis end and +0x40..0x50 = the -axis end, swapped when reversed (x k);
  +0x58 0; +0x60 = r x k (the **radius** in model units: 1000 or 39.37 x the metre radius; the arc code doubles it); +0x68.. the axis (negated when reversed); +0x80 reversed; +0x82 -1 (no view yet);
  +0x84 partial; +0xe8 / +0xec the two end loops (swapped when reversed); +0x98..+0xb0 0.
- sdetect_clash_test_drill_faces @18006b0d0 (param_5 = the body box diagonal): per drill its cylinder record (no record -> the
  whole test fails); two probe rods made with PK_BODY_create_solid_cyl(r', diag, basis): r' = r - 2 t when r > 2 t, r - t when
  t < r <= 2 t, else r (t = nc_tol / k); rod 1 based at the -axis end (+0x40) moved t along +axis, pointing +axis; rod 2 based at the
  +axis end (+0x28) moved t along -axis, pointing -axis (axis and ref negated) - each rod fills the hole and runs a body diagonal
  past the far end. Their 3 faces each go into one tool list (6 per drill: rod 2 at 6i, rod 1 at 6i + 3); PK_TOPOL_clash(the body,
  the rods); every clash of type 7, 1 or 2 clears a flag: tool index / 6 = the drill, (index / 3) % 2 = 0 -> A (rod 2: something
  past the -axis end), 1 -> B (rod 1: past the +axis end). Then per drill: A and B both clear (open at both ends) -> kept, +0x58 = 0;
  exactly one blocked -> +0x58 = 1 (blind): deleted when params +0x10 is off; with +0x21 on it must be open on the view side (not
  reversed: B, reversed: A); both blocked -> deleted. A kept drill whose +axis side is blocked (B) and not reversed is reversed
  (FUN_18006afa0) and +0x80 = 1: a blind hole points out of its open end. The rods are deleted after.
- FUN_180060500(face, faces, loops): for each of the face's 0x1526 loops, the edges of its fins, every face on those edges other than
  this one (each once) with that loop. FUN_180063b60(face, hole, cone_sf): PK_FACE_ask_oriented_surf + PK_CONE_ask; with hole = 1
  only a face against its surface (as for the cylinders).
- FUN_180061a80 (the cone pass): for each drill, its cylinder record; FUN_180060500(face, faces, loops) (NOT DUMPED: presumably
  the faces next to it with the loop they share) and each through sdetect_test_face_cone(face, 1, cyl, &half, &len, &same):
  FUN_180063b60 = the cone's PK_CONE_sf; with a cylinder given: the cone axis parallel to it (|dot| >= 0.9999996) and coaxial
  (the location's offset across the axis < tol / k) -> the half angle, `same` = 0 when antiparallel, then (the decompiler drops
  this jump; the disassembly at 180066f1a..180066f59 shows it) the cone face's extremes along its axis -> len = their distance
  along the cylinder axis x k. A cone found: +0xf0 = 1; on end loop +0xe8: +0x98 = the included angle 2 x half (deg, x 114.59),
  +0xa8 = len, negative angle when `same` (after flipping it when the cone axis is opposite the drill axis); on +0xec: +0xa0 /
  +0xb0, negative when not `same`.
- sdetect_create_view_info @18006ce20: +0x21 on -> every drill's view = +0x22. Else per drill: the first view 1..n_views whose Z
  equals the axis; failing that (not +0x58, not reversed) the first whose Z equals -axis -> that view and FUN_18006afa0 (reverse
  the drill: swap the ends +0x28 / +0x40, +0xb8 / +0xd0, the loops +0xe8 / +0xec, the cone data +0x98 / +0xa0, +0xa8 / +0xb0,
  negate the axis, +0x88 / +0x90 swapped and negated); none -> make_view_k(axis) + find_view_m(.., create 1) = a new view.
- sdetect_create_min_max_info @18006c9f0: per drill with a view, the solid's extent along that view's Z (FUN_180066690: every
  face's PK_FACE_find_extreme along +Z and -Z, world_to_view, min / max) -> +0x90 min, +0x88 max (cached per view in an
  SDETECT_VIEW_MIN_MAX list {view, min, max}, 0x18 bytes); a failure -> 0 / 0.
- sdetect_combine_drill_data @18006c2c0 (read, the branch detail to port from the source): copies the ends to +0xb8 / +0xd0
  (the overall extent); for each pair (i < j): FUN_18006a2b0 = coaxial (axes equal or opposite unless both +0x58; j's +axis end
  within tol of i's axis line); diameters differing by >= tol -> a "stepped" pair (FUN_18006aca0(larger-or-equal, other, 0):
  only the overall extents +0xb8 / +0xd0 widen); same diameter -> the gap between them in i's view (+0x40 limit above, and no
  other coaxial piece in between) and, unless called with param_3, FUN_18006aca0(i, j, 1) (the ends, loops and cone data of
  the outer pieces taken), j's faces appended to i, partial only when both are, j deleted; when the pieces' order says the
  merged hole points the other way: FUN_18006afa0 + +0x80 = 1 and its view looked up again as in the view pass.
### 1.2c The dialog pages -> op fields (UpdateLocalOp of each page: stores to (page+0x1560) + op + 0x20f0; controls from each
page class's DoDataExchange; an MCReal member's value is at member + 0xc00; labels from mcmillres dialogs)
- Hole Detection (2795): the params table above.
- Setup (369; UpdateLocalOp FUN_1800ea270, DDX FUN_1800e8d80): op+0x11d0 635 Automatic initial hole detection; +0x11dc the
  Sorting combo 650 (also op+0x22f0); +0x11e4 654 Subprograms (also op+0x22ec); +0x11e8 655 Absolute (vs 656 Incremental); +0x11e0
  the 4th-axis rotation axis (combo 652 / 0 when off); +0x1ca8..+0x1cab 3138 / 3139 / 3140 / 3142 (the create-points options, one
  check each - order NOT CHECKED); +0x1cac 3141 Level; +0x1348 2933 Include chamfers (the same field as the detection page's);
  +0x1d60..+0x1d70 the 2D-sort settings (NOT READ).
- Spot Drilling (2797; FUN_1800f1100, DDX FUN_1800ef960): op+0x13c8 683 Spot drilling; +0x13d0 686 Max. percentage of finished
  hole (default 80); +0x13d8 687 Max. depth (default 0.25 in / 6.25 mm); +0x13e8 688 Combine spot drill operations that share the
  same depth and retract values; +0x13e4 691 Use this tool for all spot drill operations (the tool: 692 / 693 / 697).
- Pre-Drilling (376; FUN_1800e6950, DDX FUN_1800e6180): op+0x1a88 718 Pre-drilling; +0x1a89 3026 Pre-drill pilot holes only;
  +0x1a90 699 Minimum diameter (default 0.25 in / 6.25 mm); +0x1a98 722 Increment (same default); +0x1aa0 723 Stock to leave (on)
  / +0x1aa8 721 its value (0.04 in / 1 mm).
- Tools (443; FUN_1800f3510, DDX FUN_1800f1c90): op+0x1bd8 726 Diameter matching tolerance (0.001 in / 0.025 mm); +0x1e30 3030 Use
  both inch and metric tools; +0x1be0 742 Use tools in part file; +0x1be4 744 Use tool library (its path op+0x1ad0); +0x1be8 2931
  Create as needed; +0x1bec 746 Create only standard sizes; +0x1bf0 747 Consider flute length; +0x1bf4 the 734 / 736 / 738 radio
  (one tool for all depths / one for each depth / length increments of); +0x1bf8 740 that % (default 25); +0x1c00 a combo (748 "If
  hole exceeds flute length"?, NOT CHECKED); +0x1c08 730 Tool tip match tolerance (degrees); +0x1c10 733 Allow flat end mill;
  +0x22e8 3334 Use Block Drill.
- Depths (455; FUN_1800c0650, DDX FUN_1800bead0): op+0x1c18 the clearance method (combo 760), +0x1c20 its value (762), +0x1c28
  clearance incremental (= method != 2, or 764 Incremental); +0x1c7c the retract method (761), +0x1c30 its value (767), +0x1c80 and
  +0x1c74 retract incremental (method != 2 or 775); +0x1c70 = +0x1c78 = 1; +0x1c2c 765 Use clearance only at the start and end of an
  operation; through holes: +0x1c38 768 (group), +0x1c3c 712 Additional break through, +0x1c40 the 714 Distance / 715 % of tool
  diameter radio (index: 0 Distance, 1 %), +0x1c48 769 the distance, +0x1c50 2930 the %; +0x1c58 753 "Avoid tool bottoming out by" combo, +0x1c5c 757 Distance /
  758 %, +0x1c60 759, +0x1c68 2929; blind holes: +0x1c88 770 (group), +0x1c8c 713 Additional break through, +0x1c90 716 Distance /
  717 %, +0x1c98 772, +0x1ca0 2931. The clearance / retract method combos (760 / 761): 0 "Solid height plus" (mcmillres 205), 1 "Stock model plus" (206), 2
  "Manual" (207), 3 "Top of hole plus" (144), 4 "Top of coaxial holes plus" (145); 753: 0 "No adjustment" (208), 1 "Adjust tap /
  ream up" (209), 2 "Adjust pre-drill down" (210).
- Deep Drilling (2796; FUN_1800be550, DDX FUN_1800bdc50): op+0x13a8 1000 Deep drilling; +0x13b0 684 "Use Deep Drilling when hole
  depth to diameter ratio is greater than" L/D (default 10); +0x13ac combo 677 the mode (0..3, see InitDeepDrillingArcs); +0x13b8 678 Primary face depth percentage (default
  50); +0x13c0 combo 679 Deep drilling cycle (default 2; the cycle InitNewOperation gives an op whose arcs are all deep-drill arcs).
- Circle mill / Helix bore / Hole milling pages (InitPage FUN_1800bc830 / FUN_1800dec20 / FUN_1800e5720): they do not store
  through (page+0x1560) like the others (the op+0x1f88..+0x2140 block FBM_DrillSetDefaultParameters fills is theirs; op+0x1fc8 / op+0x2108
  are the depth offsets the writer adds for circle mill / helix bore, op+0x1fd0 / op+0x2130 their pre-drill switches): field by field
  NOT MAPPED. (The stores found at op+0x1fc0..0x2270 by the same scan are FBM Pocket's pages, 0x11b.. classes.)
- Not mapped yet: Features (2799 = the 0xb590 manager), the circle mill / helix bore / hole
  milling pages, Hole Mapping.

### 1.2b Generation (mcmill, read so far)
- BnciFbmDrill @1800a0650: OkayToRunFbm(1, 1); a CFBM_DrillDlg work object (0xf8a8 bytes, FUN_1800c7900, not shown) and a
  0xb590-byte manager (FUN_1800cc810; +0x1560 = the dialog, +0xb230 = dialog + 0x9c50 = the CFBM_Drill); the op loaded
  (FUN_180114e60); its solid entity must be a SOLID_ID (0x10000) ("BnciFbmDrill() - invalid solid entity ID!"); NCI 1005 "FBM
  drilling toolpath" + eos; FUN_1800d4380 -> FUN_1800d3ca0(mgr, op, 1) (below); when it made ops: CFBM_DrillDetectUtils::
  UpdateSolidOperation FUN_1800c7360, WriteFbmDrillToolpathOperation FUN_1800b8740 (the child ops, with the file naming rules
  saved / zeroed / restored around it), the children with tool paths appended to the Toolpaths tree's list (+0x3660); when the
  root group's +0x11b8 is set, FUN_1800b2340(op).
- FUN_1800d3ca0 (regenerate from the stored detection; 272 lines): FUN_1800d1270; the op must be 0x88; the FBM tool library
  (CFBM_Tools::Load FUN_18010b9e0, 664 lines; "tool library does not exist!" when the op's library file is missing);
  CFBM_DrillDetectUtils::LoadFromOperation FUN_1800c2a50 (931 lines: the stored detection back from the solid op) - the stored
  counts must agree; the op's FBM block (0x1d0 x 8 bytes) copied to (CFBM_Drill+0x448); BuildSarcListFromDetectedData
  FUN_1800c1160; per stored hole (0x388-byte records: +0xea / +0x200 / +0xe8 shorts, +0xe0 / +0xdc / +0xe4 ids, the tool at +4
  through FUN_180109090) a CFBM_ReloadInfo; CheckCounts FUN_1800a1880; FUN_1800aa090(CFBM_Drill, op+0x29c, sarcs, n) (the
  operations from the arcs - presumably InitOperationsFromArcList's caller); FUN_1800a6ed0 -> the preview ops (0x318 bytes
  each), FUN_1800d00c0 per op ("%ld:%ld  %s..." progress), FUN_1800d43d0.
- The first run (detection) is the dialog's: FUN_1800d0940 / FUN_1800d4780 -> FUN_1800c1e90 -> FUN_1800c1b90 (copies the 0xa8
  params into (CFBM_Drill+0x448)+0x140, solidDetectDrillSuspects, CFBM_DrillDetectUtils FUN_1800c2270 / FUN_1800c5910 /
  FUN_1800c4890 / FUN_1800c7760; no holes -> warning mcmillres 0xea; a detect failure -> 0x12d) -> BuildSarcListFromDetectedData.

- The operations from the holes: FUN_1800aa090(CFBM_Drill, op, sarcs, n, reload_tools, make_ops, reload_info, params) (both
  paths): (CFBM_Drill+0x448) = the FBM block = **op+0x11c0** (0x1d0 x 8 bytes copied in; block +0x140 = the detection params, +0x910
  = the tool library path = op+0x1ad0, +0xa20 = op+0x1be0, +0xc70 = op+0x1e30 are CFBM_Tools::Load's arguments); the op must be
  0x88; CFBM_Tools::Load FUN_18010b9e0 when asked or not loaded; ReadHoleMapFile FUN_1800b0cf0 (339 lines); FUN_1800aab60 (the
  arcs: 666 lines - per detected hole InitArc FUN_1800aa410 (329) + FUN_18009e280, then per hole the hole-map class FUN_1800a8e20
  (1..11; < 5: a value 2 x radius (sarc +0x38) - (block +0xa18 + tol), 8 / 10 / 11 -> cycle kinds 5 / 7 / 8), the chamfers
  (GetArcBelowChamfer FUN_1800a71a0, InitChamferArc FUN_1800ab8e0 516), InitDeepDrillingArcs FUN_1800ac5d0 (1435),
  InitCoaxialHighZ FUN_1800ac320, CombineCoaxialArcs FUN_1800a1ed0, FUN_18010d880 (699), ...); then InitOperationsFromArcList
  FUN_1800ae730 (205: RemoveSuppressedAndConflictingArcs, InitNewOperation FUN_1800ae130, InitSpotOperations FUN_1800af1f0 324,
  CalculateOperationsDrillDepths, SortPreviewOperationsAscending); nothing made -> FUN_1800a1e10(.., 0). Roughly 8000 lines of
  mcmill in all, the tool choice (CFBM_Tools: GetClosestMatchingTool FUN_180105e20 299, ...) included: NOT READ YET.

- **The sarc** (0xe0 bytes, BuildSarcListFromDetectedData FUN_1800c1160: calloc n x 0xe0; detections with a view < 1 are
  dropped, "bad view_n"): sarc +0x00..+0xbf = sDetectDrill +0x28..+0xe7, sarc +0xc8 = (long) +0xe8, which CleanDetectedData FUN_1800c1830 has set to the hole's index (+0xec = -1; NULL entries and
  views < 1 dropped). After the detection FUN_1800c7760 turns +0x28 / +0x40 / +0xb8 / +0xd0 into **view coordinates** of the hole's
  view (world_to_view in place). So: +0x00 end 1,
  +0x18 end 2, +0x30 blind, +0x38 radius, +0x40 axis, +0x58 reversed, +0x5a view, +0x5c partial, +0x60 the solid's max / +0x68 min in
  the view, +0x70 / +0x78 the cone included angles at end 1 / end 2, +0x80 / +0x88 the cone lengths, +0x90 / +0xa8 the overall
  extent ends.
- **The hole map file** (ReadHoleMapFile FUN_1800b0cf0; CreateDefaultHoleMapFile FUN_1800a3340 makes an empty <fbm folder>\Hole.map
  when missing; the op's file is block +0xc78 = op+0x1e38, replaced by that default when it does not exist). Per line: the text
  from "//" on is dropped; empty lines skipped; split at "," (DAT_18031af68) into
  at most 10 fields, each parsed with atoi / atof into a 0x50-byte entry (defaults from CFBM_Drill +0x1d58..):
  | field | entry | meaning (the shipped file's header) |
  |---|---|---|
  | 0 | +0x48 byte | units: first char 'M' -> metric (empty: block flag) |
  | 1 | +0x08 short | hole type (1..11 kept) |
  | 2 | +0x10 dbl | diameter (> tol kept) |
  | 3 | +0x18 dbl | threads (pitch); types 2 / 3 must have >= tol, else "invalid thread value in 4th field" and the line is skipped |
  | 4 | +0x20 dbl | tip angle |
  | 5 | +0x28 dbl | length |
  | 6 | +0x30 byte | left hand |
  | 7 | +0x38 long | FBM tool ID |
  | 8 | +0x44 int | Mastercam tool ID |
  | 9 | +0x40 int | source |
  Exactly 10 fields needed (else "invalid format"). The tool: by the Mastercam tool ID in the FBM tool list (FUN_180109090(.., id, 1))
  checked by FUN_1800a9e70 -> source 1 and that tool's FBM id; else by the FBM tool ID (FUN_180108fa0) or AssignToolToHoleMap
  FUN_18009fcc0: the tool type for the hole type (Tap LH 5 -> the left-hand byte), GetClosestMatchingTool for D within +- the diameter
  matching tolerance (op+0x1bd8); none and a tap: threads needed ("invalid thread value"; FUN_1800fcd40 finds them), the tap drill
  size FUN_180108870 and a search for it (then FUN_18010a2f0's size); still none -> no tool; FUN_18009fc40 stores the result. +0x00 = the entry number (1-based); a second entry with the same diameter (within tol): "duplicate
  diameter entries"; FUN_1800b77a0 after (presumably the sort). Shipped data: ~/mastercam-re/files/fbm_drill_hole_map.map (12
  lines), fbmtooltable.csv (the FBM tool table: kind D / M / T..., diameter, number size, name, ..., units, ...).
- **The arc** (CFBM_Drill::InitArc FUN_1800aa410(CFBM_Drill, arc, sarc, parent, kind, plane, type, p8, p9, p10, p11, p12, p13);
  starts as a copy of the template at CFBM_Drill +0x46f8, **0x318** bytes, the stride of the arc list CFBM_Drill +0x4a18 / count +0x4a20): +0x00..+0xbf = the sarc (+0x38 radius, +0x5a view);
  +0xc0 the arc's own id; +0xc4 the parent arc id (p4, checked by FUN_1800a7720: "invalid parent arc ID!"); +0xc8 the tool id
  (p11); +0xcc the detection index (p5); +0xd0 short the **cycle kind** (p8); +0xd4 flags; +0xe0 short the hole type (p7); +0xe2 short the plane; +0xe4 short the view (from the sarc); +0xe8 the diameter 2 r; +0xf0 p12 when > 0; +0xf8 p9;
  +0x108 end 1 (view coords) / +0x120 the same in world (view_to_world), +0x138 / +0x150 end 2, +0x168 / +0x180 and +0x198 / +0x1b0 the
  extent ends; +0x100 = |z1 - z2| (the depth in the view); +0x258..+0x2d7 cleared. Ordered so end 1 is the higher (view Z): the
  view / world / extent pairs and the two cone (angle, length) pairs are swapped when end 2 is higher, and the same for the sarc
  copy at +0x00. The plane: p6 > 0 -> FUN_18009ffd0(arc, p6); else the arc's +0xe2 plane or the Toolpaths' selected plane when its
  view is compatible (FUN_180119570), else AssignViewNoToArc FUN_1800a0030; the rotary axis (GetRotaryAxisFromParameters >= 0 ->
  FUN_18009eaf0); p11 > 0 -> +0xc8 (after FUN_1800a8b20 / FUN_180111030 checks); the tool: CFBM_Tools::AssignToolToArc
  FUN_1800fbd30(tools, arc, kind = FUN_18010a4d0(type), kind == 5, p10, p13 or CFBM_Drill +0x4a10); CheckArcThreadValue
  FUN_1800a1700; FUN_1800b4ba0 (adds it).
- **FUN_1800aab60** (the arcs from the sarcs, 666 lines; param_4 = the reload info on a regenerate, 0 on a fresh run):
  1. every sarc -> InitArc(.., kind 1, type 0) -> a reference list (local_eb8, FUN_18009e280);
  2. per sarc ("%d-%d %s" progress, mcmillres 0xe4): the hole-map entry template (CFBM_Drill +0x1d58); the type = FUN_1800a8e20
     (fresh; a hole-map entry with an FBM tool > 0 gives the tool id) or the stored one; FUN_1800fba60 (a cone at end 2: > 0 =
     FUN_1800fea30(0, 2 r), else -1) > 0 -> the chamfer case: GetArcBelowChamfer FUN_1800a71a0, a trial InitArc, FUN_1800a59c0 ...
     (decides whether the hole keeps its tip: p9 = the end-2 cone length sarc +0x88 or 0; NOT FULLY READ); a reload tool id > 0 ->
     FUN_1800a8b20 and p9 = its +0x6c0; kind: type 1..4 -> 1 with p10 = 2 r - (block +0xa18 + tol), type 8 -> 5, 10 -> 7, 11 -> 8,
     else 1 (p10 = -1); p12 = the hole-map entry's +0x18 (threads) when > tol; then InitArc(arc, sarc, 0, kind, 0, type, view?, p9,
     p10, tool, p12, refs) and FUN_18009e280(arc, ...) adds it;
  3. chamfers: block +0x188 on and a chamfer length at either end (FUN_18010eb30 / FUN_18010eac0 > 0) -> the arc also into a
     chamfer list; each through InitChamferArc FUN_1800ab8e0 (two chamfer arcs; on a reload matched to the stored toolpath with
     ToolpathEntMatchesDetectedData); chamfers that fail -> a warning list (mcmillres 0x7d, FUN_1800a3490) unless suppressed;
  4. fresh: FUN_1800b0960; then FUN_1800aec80, InitDeepDrillingArcs FUN_1800ac5d0, InitCoaxialHighZ FUN_1800ac320,
     CombineCoaxialArcs FUN_1800a1ed0 (both over CFBM_Drill +0x4a10 = the arc list); reload: the stored extra arcs back
     (FUN_1800b4580, FUN_1800afc50); block +0xa28 > 0 -> FUN_18009e5e0 (when deep drilling made arcs) and CFBM_Tools FUN_18010d880.
     Returns the arc count (CFBM_Drill +0x4a20).
- Arc helpers: FUN_18009e280(CFBM_Drill, arc, new id, check, list = main list +0x4a10) adds an arc (a new id from FUN_1800a9030 when
  it has none, else found by FUN_1800a7710); FUN_1800b4ba0 registers it. GetArcBelowChamfer FUN_1800a71a0: a trial arc and
  FUN_1800a6ef0 = the arc directly under a chamfer (more than one: "this should not happen!").
- **InitCoaxialHighZ** FUN_1800ac320: per group of arcs at the same view X / Y (tol) in parallel same-direction views, every member's
  +0x210 = the group's highest top (+0x118).
- **CombineCoaxialArcs** FUN_1800a1ed0: clears +0x2d8..+0x317; per group of same-diameter (tol), same X / Y, same-direction arcs with
  more than one member: the deepest one (lowest bottom +0x148) gets +0x2d8 = 1, +0x2e0.. = the top member's top point (+0x108..),
  +0x2f8.. its extent point (+0x168..), +0x310 its +0x1c8; the top member (highest +0x118), when it is a pre-drill (kind 2) and not
  suppressed, is removed; a kind-1 top over a kind-2 bottom makes the bottom kind 1.
- FUN_1800b0960 (fresh runs): for the circle mill / helix bore arcs (types 8, 10) with tools: one common tool = the smallest-diameter
  tool of the same type among theirs (with consider flute length op+0x1bf0: long enough); every such arc whose diameter range
  (FUN_180105810) admits it takes it (+0xc8).
- **InitChamferArc** FUN_1800ab8e0(CFBM_Drill, hole arc, out top, out bottom): with a chamfer at the top (FUN_18010eb30 > 0): angle A =
  arc +0x1d8, the outer diameter Do = D (+0xe8) + 2 x the cone length (+0x1e8) x tan(-A / 2); the tool diameter FUN_1801054d0 (>= Do -
  tol, else "unable to get chamfer dia for top chamfer"); a chamfer arc: the hole's data with the top raised by the cone length, the
  bottom = top - the tip length of Do at A, radius Do / 2 (or the tool's / 2 when larger, the top raised by that tip length), not
  blind; InitArc(parent = arc +0xc0, index, type **7**, kind **4**, tip -A) twice around FUN_1800a5b00 (an existing chamfer arc of that
  size); +0x200 = Do; none -> +0xc0 = -1. The bottom chamfer (only when the top one is not blind - local flag) the same from
  ReverseArc(arc) with +0x1e0 / +0x1f0 ("unable to get chamfer dia for bottom chamfer"). Returns the count.
- **InitDeepDrillingArcs** FUN_1800ac5d0 (1435 lines; read at the flow level): candidates = arcs of hole type 1 and kind 1 or 2 whose
  length / diameter (+0x100 / +0xe8) >= the L/D limit op+0x13b0, with a tool (AssignToolToArc when none); kept when the mode op+0x13ac
  (combo 677) != 0 or the primary percentage op+0x13b8 is in (tol, 100). Per candidate, with the longer tools of its size
  (FUN_1801066e0 / FUN_180110470, stored to the part by StoreToolsInArrayToDb):
  (the mode = combo 677, items mcmillres 2733..2736 from the page's OnInitDialog FUN_1800bde20; the cycle combo 679 lists the
  machine's drill cycles, FUN_1800a8990)
  - mode 0 "Split through holes between faces": a primary arc from the top to op+0x13b8 (Primary face depth percentage) % of the
    length with the shortest tool whose flute length (+0x6d0) covers it, and a second arc **from the other face** (ReverseArc of a copy,
    flag +0x1fc = 1) for the rest with the shortest tool covering that; both added;
  - mode 1 "Drill to maximum and finish with a long tool" (with Create as needed): tools in length steps - one arc per tool, each to its flute length (capped by the hole), tools
    created when needed ("unable to create tool long enough!"); op+0x1bf0 = 1 / op+0x1bf4 = 0 forced;
  - mode 2 "Drill to maximum and warn user": a tool shorter than the hole -> the arc cut to the tool's length; else dropped from the candidates;
  - mode 3 "Cut entire hole with long drill": the first tool long enough replaces the arc's tool; else dropped;
  then per location the largest-diameter member is made kind 1; arcs that got no deep-drill treatment -> the warning mcmillres 0x7b.
  (The exact length bookkeeping of each mode: NOT READ.)
- **Cycle kinds** (arc +0xd0; FUN_1800b0940: 1..4 -> 1 = drilled, 5..8 -> 0 = milled, else -1): 1 the hole itself (types 1..4 and
  the rest), 2 pre-drill (FUN_1800aec80), 4 chamfer (InitChamferArc: type 7), 5 circle mill (type 8), 7 helix bore (type 10), 8
  block drill (type 11); 3 and 6: NOT SEEN YET (spot drilling / deep drilling are the candidates).
- **Pre-drilling** FUN_1800aec80 (block +0x8c8 = op+0x1a88 Pre-drilling on): for each arc with flags +0xd4 = 0: FUN_1800fda70(tools,
  arc, pilot-only op+0x1a89, ...) -> the pre-drill diameters (below); for a blind tapped hole (tool FUN_18010b9d0, or tool kind
  6) the bottom Z moves by op+0x1c5c mode 1: op+0x1c60, 2: op+0x1c68 % of the tool value, negated when op+0x1c58 = 2; per diameter a
  new arc: the parent's data with radius = d / 2, InitArc(parent = arc +0xc0, index arc +0xcc, plane arc +0xe2, type 1, kind 2,
  tip 118 deg) and added ("%ld %s", mcmillres 0xd3); the depth of the 2nd and later pieces when the previous diameter + tol < the
  hole's: NOT READ (lost in the decompile).
- **InitOperationsFromArcList** FUN_1800ae730 (progress mcmillres 0xd6): FUN_180103b50(tools); the arc list reordered: FUN_1800b66d0 by
  diameter (+0xe8) ascending, FUN_1800b6cc0 grouped by tool (+0xc8, in first-seen order), FUN_1800b6f50 grouped by plane (+0xe2)
  (< 1 -> fail); FUN_1800b41b0 clears every +0x1fa; then for each arc not yet used (+0x1fa = 0): skipped when
  FUN_18010d2e0(tools, arc) or FUN_1800fbaa0(tools, arc) >= 0 (both NOT READ; the latter -> FUN_18009f410 warning); the arc's tool =
  FUN_1800a8b20(arc +0xc8); no tool and a parent -> flag bit 0 off; with a tool (its +8 bit 0, or local flag) and flags 0:
  FUN_1800a7fe0 = the arcs with that tool (+0xc8) and plane (+0xe2); split by kind in the order **8, 1, 2, 3, 4, 5, 6, 7**
  (FUN_1800a7c10: +0xd0 = kind); in each, FUN_1800a7360 = the distinct (top Z +0x118, bottom Z +0x148, blind +0x30) triples (tol),
  sorted by SortDepthPairsArray FUN_1800b75a0; per triple FUN_1800a7830 = its arcs, RemoveSuppressedAndConflictingArcs FUN_1800b21f0 (two passes, the first only arcs with a
  parent: drops arcs FUN_18010d2e0 calls suppressed or FUN_1800fbaa0 >= 0 calls conflicting; refuses the main list),
  and **InitNewOperation** -> a preview op appended to CFBM_Drill +0x1bf0 ("%ld %s"). Each arc used: +0x1fa = 1, FUN_18009f410; flags
  != 0 -> FUN_1800fb230. After: InitSpotOperations FUN_1800af1f0, CalculateOperationsDrillDepths FUN_1800a15e0,
  SortPreviewOperationsAscending FUN_1800b7980 (the ops ordered by kind **8, 3, 2, 4, 1, 5, 6, 7** - block drill, spot,
  pre-drill, chamfer, drill, circle mill, -, helix bore -, each kind's ops through FUN_1800b7b50, NOT READ; a count mismatch -> "sort
  failed!"). So **one child op per (tool, plane, kind, top Z, bottom Z, blind)**.
- **The preview op** (0x130 bytes, ctor FUN_18009cf20; InitNewOperation FUN_1800ae130(CFBM_Drill, kind, plane, tool, arcs)): +0 id
  (FUN_1800a91d0: 1 + the largest id); +0x08 its arcs; +0x30 the views (FUN_1801148c0(plane, the first arc's view); none -> "no views
  defined!"); +0x58 the tools; +0x80 short the drill cycle: -1 for a milled kind, 0 for a drilled one; when every arc has +0x1fc or
  +0x25c set: op+0x13c0 (block +0x200, default 2); the tool: kinds 4 / 6 with a tool value > tol use it; kind 4 or milled ->
  FUN_180106570 (FUN_1801066e0 with the chamfer diameter +0x200 for types 7 / 9, minus the tools that interfere), else FUN_1801066e0
  (the matching tools list, 349 lines, NOT READ in detail); a drill tool (Cnc::Tool::is_drill_tool) -> its own cycle; kind 8 -> cycle 0; a tap
  (FUN_18010b9d0) -> cycle 3; +0x82 kind; +0x88 the description: FUN_1800ae4c0 builds a temporary operation (FUN_1800af8a0(.., op,
  2, 0), the active plane) and op_make_description.
- **InitSpotOperations** FUN_1800af1f0 (op+0x13c8 Spot drilling on; FUN_1800a1e10 first): old kind-3 preview ops removed; from the
  ops of kinds 1, 2, 5 (not 6) the root arcs (FUN_1800a81b0: the arc, or its parent when it has one and is not kind 1; each once);
  those where FUN_1800fbaa0(tools, arc, 0x20) >= 0 (the spot tool conflicts) are set aside and get flag 0x20 + the warning at the
  end; SortArcsForSpotDrilling FUN_1800b71e0: per plane, per hole location (view X / Y +0x108 / +0x110 within tol) the arc with the
  highest top (+0x118); per plane: its arcs (FUN_1800a8190), the spot tool CFBM_Tools::GetSpotDrill FUN_180109170 (none: "no tool
  defined!"), the depth groups (FUN_1800a7360 / FUN_1800a7830), in each the distinct diameters (FUN_1800a7560, +0xe8, sorted) and
  per diameter (FUN_1800a79f0) InitNewOperation(kind **3**, plane, spot tool) inserted at the front of the op list. So spot ops
  come first, one per (plane, depth group, hole diameter). (Combine spot ops op+0x13e8 / one tool op+0x13e4: read by GetSpotDrill /
  later - NOT CHECKED.)
- **CalculateOperationsDrillDepths** FUN_1800a15e0: empty preview ops dropped (FUN_1800b2160); per arc **CalculateDrillDepths**
  FUN_1800a1080(CFBM_Drill, preview op, arc) -> arc +0x238 clearance, +0x240 retract, +0x248 the stock top in the plane's view
  (FUN_1800a9c20), +0x250 depth (all view Z; start -1e38): the plane (arc +0xe2; none -> "unable to get named view!");
  - clearance by method op+0x1c18 with value op+0x1c20: 0 Solid height plus -> value + arc +0x1c8; 1 Stock model plus -> value + the
    stock top; 2 Manual -> value (absolute; with op+0x1c28 set it falls to method 0); 3 Top of hole plus -> value + the larger of
    FUN_1800a9cb0's two values (capped by the stock top); 4 Top of coaxial holes plus -> value + the smaller of FUN_1800a8c60(arc, 1)
    and the stock top; else method reset to 0 + "invalid clearance method!". Retract the same
    with op+0x1c7c / op+0x1c30 / op+0x1c80 ("invalid retract method!"); same incremental flags and clearance < retract -> warning
    "clearance adusted to retract level" (sic);
  - depth by kind: 1, 2, 5, 7, 8 -> the arc bottom (+0x148), FUN_18009e350; for the drilled ones (not 5 / 7) unless the parent arc is
    a chamfer-type: the tool's tip data (FUN_18010a360) on -> depth -= CalcTipLength FUN_1800fe930, and for a through hole (or arc
    +0x1f0 >= tol) with break-through on: depth -= the distance (data +0x10) or % x D (data +0x18); 3 (spot) -> the smaller top -
    FUN_1800fe690's spot depth, not below the bottom; 4 (chamfer) -> the bottom; others -> "unknown operation type!".
  FUN_1800b4c50 then collects each op's distinct clearance / retract / stock-top / depth values (+0x90 / +0xb8 / +0xe0 / +0x108 lists;
  SortRealArray, depths in the reverse order); FUN_1800a9260(.., 1, list) = the largest (-1: the smallest).
- **Tools** (CFBM_Tools = CFBM_Drill +0x450; its +0x10 = op+0x1ad0, so tools+0x108 = op+0x1bd8 diameter matching tolerance,
  +0x118 = op+0x1be8 Create as needed, +0x11c = op+0x1bec standard sizes, +0x120 = op+0x1bf0 consider flute length, +0x124 = op+0x1bf4
  the length radio, +0x138 = op+0x1c08 tip match tolerance). The kinds passed around are **Mastercam tool types** (viewer/toollib.c's
  names: 3 Drill, 4 Tap RH, 5 Tap LH, 6 Reamer, 7 Bore, 8 CBore, 9 CSink, 17 Taper mill, 19 Endmill3 Bull, 20 Block Drill, 22 Bradpt
  Drill): FUN_18010a4d0(tools, hole type) = the first tool type for it in the (hole type, tool type) table at tools +0xc8 / count +0xd0,
  filled by the CFBM_Tools constructor FUN_1800fa020 in this order: 1 -> 3 Drill, 22 Bradpt, 2 Spot, 1 Center; 2 -> 4; 3 -> 5; 4 -> 6;
  5 -> 7; 6 -> 10 Flat endmill, 8 CBore; 7 -> 9; 8 -> 10; 9 -> 12 Chamfer mill; 10 -> 10; 11 -> 3 (so the lookup gives 1 -> Drill,
  6 -> Flat endmill); FUN_18010b9d0(t) = t is 4 or 5 (a tap); FUN_18010b780(t) = t is 7 or 9.
  - Conflicts / suppression: FUN_1800fbaa0(tools, arc, mask) = the index of the arc's root (GetParentArc) in the warning list (tools
    +0x118 / +0x120, 0x318 entries, matched by +0xc0) with (mask = 0 or its +0xd4 & mask), else -1; FUN_18010d2e0 = the arc or its root
    has +0xdc bit 8 (suppressed).
  - **CFBM_Tools::Load** FUN_18010b9e0(tools, use part tools = op+0x1be0, 1, both units = op+0x1e30, library path = op+0x1ad0, op
    id): SetParentFbmOpId (the op must be FBM: "invalid FBM opcode"); (1) the part file's tools (the internal tool system's
    assemblies with a main tool; kept when both units is on or the tool's units match; checked by FUN_1800fcd90 / FUN_1800fcf90 (bad
    -> the warning text) / FUN_180103ff0 / FUN_18010b6a0 (already listed)) added with source 1 (3 for this op's own tools) when use
    part tools is on; (2) the tool library file (Cnc::Tool::TpLibToolList, when the file exists) added with source 2; (3) the
    nominal sizes table (CNominalSizes FUN_1800f7f40: <fbm folder>\FbmToolTable.xlsx through Excel when installed, else
    FbmToolTable.csv - FUN_1800f68d0): each size looked up with GetClosestMatchingTool and added with source 4 (FUN_1800fb6e0;
    unmatched sizes get GetDefaultToolTipAngle); (4) with Use Block Drill (op+0x22e8) the block drill tools (machine tool number
    9999) with source 1. Then FUN_1801073f0 / FUN_180100480 / FUN_180103730.
  - **FbmToolTable.csv** (FUN_1800f68d0; same reader as the hole map: "//" comments, "," fields, at most 10): 0 the type key: M ->
    10 (Flat endmill), D -> 3 (Drill), R -> 6 (Reamer), CS -> 9 (CSink), T -> 4 (Tap RH), else "unknown tool type" (0; with threads ->
    tap); 1 the outside diameter; 2 the size name; 3 the description; 4 threads; 5 the minor / tap drill diameter; 6 'Y' -> left hand
    (a tap becomes 5 Tap LH); 7 'M' -> metric; 8, 9 two values (NOT NAMED). Taps need 0 < tap drill < outside and threads >= tol
    ("BAD TAP DATA ..."); other non-endmill sizes with a minor >= the outside: "BAD DATA"; sizes in the other units converted; the
    largest diameter kept. Shipped: ~/mastercam-re/files/fbmtooltable.csv (no header; e.g. "D,0.0059,97,Drill,,,,I,0.02,0.005",
    "T,0.0118,,30-318 UNM,318,0.0083,,I,0.04,0.0125").
  - **AssignToolToArc** FUN_1800fbd30(tools, arc, tool type, type == 5, min dia, ...): arc tool +0xc8 = 0, flags +0xd4 = 0; threads (arc
    +0xf0 > 0) with a non-tap type -> warning; min dia > the hole -> warning, ignored; the needed length L = FUN_1800fd180 when consider
    flute length (or a CFBM flag) is on; hole types 8 / 10 (circle mill / helix bore): threads 0 and FUN_180105810(L) -> the target
    and min diameters; Create as needed + standard sizes: the target = FUN_180107fa0 (kind 4 chamfer: the standard size <= D - tol) or
    FUN_180108570 (the standard size >= D + tol, with the threads), dropped for a kind-1 tap when it differs from D by more than the
    diameter matching tolerance; else the target = D (arc +0xe8). The search record (target, min, max, L, threads, tip / angle
    tolerances, source mask, ...) -> GetClosestMatchingTool (hole type 11: FUN_180105a10); a pre-drill arc (kind 2) takes the found
    tool's diameter; not found -> one retry without the length (and the tip check only for types 7 / 9); found within the diameter
    tolerance -> the arc's tool (Create as needed: FUN_180111030 / FUN_180104cc0 first); else with Create as needed: the tip angle (arc
    +0xf8, > 180 -> 0), the length, ToolDiaInterferes FUN_1801119c0, **CreateTool** FUN_180101730 (below) -> the arc's tool; FUN_1800fc380 records the result / warnings.
  - Standard sizes: FUN_180108570(tools, type, D, threads) = the closest size **below** D from the part tools (FUN_180108800 source
    1), the library (source 2) and the nominal table (FUN_1800f60a0), with which one won (1 / 2 / 4); FUN_180107fa0 the same for the
    closest size **above**. Tip length FUN_1800fea30(D, angle) = tan(90 - angle / 2) x D / 2 (0 when either is ~0); CalcTipLength
    FUN_1800fe930(tool) by Mastercam tool type (+4): center drill 1 uses the larger of its two angles (+0x20 / +0x400); 2, 3, 4, 5, 9,
    12, 13, 21, 22 use |tool +0x3f8 - D|; the rest (0, 6, 7, 8, 10, 11, 14..20) 0; unknown types -> "unknown tool type!" (the exact
    case fall-through: NOT CHECKED). The tip / break-through data of an arc (FUN_18010a360): op+0x1c38.. for through holes, op+0x1c88..
    for blind ones ([0] on, [1] additional break through, [2] 0 distance / 1 %, +0x10 distance, +0x18 %).
  - The needed length FUN_1800fd180(tools, arc, list): from the arc top (the higher of +0x1c8 / +0x118) to its bottom (+0x148); with
    a list, extended by the coaxial arcs at the same location (FUN_180104980, other views through view_to_view) and - consider flute
    length on with "one tool for all depths" (op+0x1bf4 = 0) - by every arc of the same type and diameter (within the diameter
    tolerance; threads equal) (FUN_1801047b0); + the tip length for the arc's tip angle (arc +0xf8, > 180 -> 0; none: 90 deg, or 0 for
    hole types 8..10); + FUN_180107d30 (> tol); rounded up to a multiple of the length increment and at least a minimum (FUN_18010a200: the minimum from the nominal
    sizes table FUN_1800f5f70; the increment = op+0x1bf8 % x D when consider flute length is on with "Create tools in length increments
    of" (op+0x1bf4 = 2)).
  - **Pre-drill diameters** FUN_1800fda70(tools, arc, pilot only, out tool, out list): only kind 1, kind 5 with op+0x1fd0, kind 7 with
    op+0x2130; the arc's tool (none -> -1); its pilot diameter (tool +0x2a0; <= the diameter tolerance -> 0; with op+0x1be8 and
    op+0x1bec FUN_180108c90 computes one): taps (types 4, 5) need one above op+0x1bd8... (else the warning "%s\n\n" + mcmillres 0x103
    "Pilot hole diameter not defined in tool definition!" and -1); types 6..8 without one get 0.9 x D (warning 0x103 + 0x105 "Pilot
    hole diameter set at 90% of tool diameter"); the largest pre-drill = the pilot, or with Stock to leave (op+0x1aa0) D - 2 x
    op+0x1aa8; then from op+0x1a90 (Minimum diameter) in steps of op+0x1a98 (Increment, at least the diameter tolerance + tol) up to
    it, plus the largest itself; sizes >= the tool's D (or within the tolerance of it; not for flat endmills) dropped; sorted
    descending; without Create as needed (or a minimum <= tol) only sizes up to the largest existing Drill (FUN_180108220 type 3)
    stay; pilot only (op+0x1a89): only the pilot size stays; sizes above the root arc's diameter - tolerance dropped.
  - **GetSpotDrill** FUN_180109170(tools, out, arcs): spot drilling off -> none; "Use this tool for all spot drill operations"
    (op+0x13e4) with the tool op+0x1654 (it must be a spot type FUN_180111c80: type 2, or 1 when op+0x13f4 = 1) - else every spot-type
    tool; no candidates and not Create as needed -> "no spot drills exist!"; the spot depth per arc FUN_1800fe690(arc, angle) = min(
    the spot max depth op+0x13d8, the tip length of the spot diameter (when the max % op+0x13d0 <= 100), the tip length of op+0x13d0 %
    of it, the hole's length) (the diameter: the arc's, or a chamfer tool's when larger); the needed diameter per arc FUN_1801054d0 =
    the largest that does not interfere (ToolDiaInterferes; from 1.1 x D down in steps of 1/32 in or 1 mm), then snapped to standard
    sizes of CSink 9 / Drill 3 / Flat 10 / any (op+0x1bec); the tool: the smallest spot tool >= the needed diameter, or a created
    one (CreateTool type 2, 90 deg tip... the angle literal 0x4056800000000000 = 90); each hole checked with mcgeomsld
    sdetect_clash_test_spot_drill_clearance (the spot cone against the solid, NOT READ) - an interfering spot tool is replaced by a
    smaller one (FUN_180108800) or, failing, the arcs get flag 0x20 (mcmillres 247 "TOOL: spot drilling tool interferes with
    solid"); "cannot determine spot drill dia!" / "cannot create spot drill!".
  - **CreateTool** FUN_180101730(tools, type, D, threads, flute length, tip angle, left hand, out): tip <= tol -> the default
    (GetDefaultToolTipAngle FUN_180107090), > 180 -> 180; a tap needs threads >= tol ("invalid thread value"); a matching existing
    tool of that type is looked for first (within the diameter tolerance; chamfer mill 13: any size); a Mastercam tool entity (init_tl_ent,
    mill or drill kind) numbered by InitMastercamToolIDs FUN_18010a860: D, threads (<= tol -> 0), left hand, the flute length (<= tol ->
    2 x D for mill tools, 10 x D for drills), shoulder = 1.1 x flute, overall = 1.1 x shoulder; percentages 100 / 100; the default
    feed / speed block by FUN_1801072e0's class (NOT CHECKED in detail); chamfer mill 13: tip D x 1.1 ... flute D / 8, 45 deg; taper mill
    17 without an angle: 45 deg; then the holder (AdjustLengthForStickout), CFBM_Tools::StoreEntAssoc (into the part), added with
    source 3 (FUN_1800fb180) and listed in tools +0x58; a created tool whose pilot exists -> the warning mcmillres 0xe6 / 0xf9.
  - After the arcs (op+0x1be8 Create as needed): FUN_18009e5e0 lengthens each created tool (list CFBM_Drill +0x4a8) used by arcs to
    the longest need among them (flute = that, shoulder 1.1 x, overall 1.1 x, written back to the tool system); FUN_18010d880 then
    finalises the created tools' lengths (FUN_18010b400) rounded up to whole units (FUN_18010d770: up when the fraction >= 0.5, or
    any fraction when forced).
  - **GetClosestMatchingTool** FUN_180105e20(tools, out, search, arc, list = tools +0xe8): FBM tool records 0x6e8 bytes (+0 id, +8
    source bits 1 / 2 / 4, +0x10 short Mastercam tool type, +0x6b0 diameter, +0x6b8 thread, +0x6c0 tip angle, +0x6c8 the 2nd angle,
    +0x6d0 flute length, +0x2d8, +0x481 preferred); the window: max = min(search max, target... + tolerance tools +0xb60), none when
    max <= min - tol; taps without a thread value take FUN_1800fcd40's ("unable to determine thread value for %lf diameter"); per tool:
    the type must match (with tools +0x174c = 3, Drill 3 and Bradpt 22 count as one), the source mask must hit, D >= min, the
    length >= L, a tap's thread within tol, a bull mill's corner radius >= search +0x28, the tip / 2nd angle within tolerance
    (FUN_180111ba0; 180 / 90 count as 0), and D <= max + tol; the closest |target - D| wins; with several exact (tol) matches: for
    a through hole the first Drill (3), for a blind hole the first Bradpt Drill (22) (both via FUN_180108fa0), else the first
    preferred (+0x481).
- **The child operations** (WriteFbmDrillToolpathOperation FUN_1800b8740, 1827 lines; stack names read as op offsets, op = the
  0x2938 operation copy; op offsets as in viewer/cam_fileop.c's table: record = op + 0x68): WriteFbmDrillParentOperation
  FUN_1800b80c0 first (the parent op 0x88; < 0 -> fail); SetMachineGroupPtr; per preview op ("%ld - %ld"; no arcs / no views ->
  error): the first arc (and its parent arc via CFBM_Tools::GetParentArc when it has one; views must be parallel); the opcode from the
  kind: **kinds 1..4 -> 2 (Drill), 5..6 -> 0x12 (18, Circle mill), 7 -> 0x6a (106, Helix bore), 8 -> 0x132 (306, Block drill)**; the
  op made by FUN_1800af8a0 = InitOperation(op, opcode) with the plane active (so the **defaults-file op** of that type), op+0x1e28 =
  10.1, op+0xc94 = param; kind 3 ops listed (spot); the tool (FUN_18010ac40, or for block drill FUN_1800a4b80 / FUN_1800a4e50 /
  FUN_18010acb0) and its holder; the plane. For opcode 2 (or a milled kind via FUN_1800affd0 / FUN_1800b0490): the arc (reversed by
  ReverseArc when arc +0x1fa > 0 - NOT CHECKED), the stock (FUN_1800c2610, the stock box) for the top:
  - top of stock op+0x280 = (the arc top - the stock / 0 when the hole is not under the stock (bVar9)) + the hole top Z, op+0x288
    incremental = op+0x1c70; clearance op+0x108 = FUN_1800a9260(.., 1, preview +0x90), op+0x110 incremental = op+0x1c28 (then
    relative to the top), op+0x111 = 1, op+0x2b1 = op+0x1c2c; fails (<= -1e38) -> top + 2 in / 50 mm ("error in calculating
    clearance plane!"); retract op+0x118 = feed plane op+0x128 = FUN_1800a9260(.., 1, preview +0xb8), op+0x120 = op+0x130
    incremental = op+0x1c74, op+0x121 = 0 ("error in calculating feed plane!" -> arc +0x1c8 + 2 in / 50 mm); depth op+0x138 = the
    preview's first depth (+0x110[0]) (circle mill / helix bore: + op+0x1fc8 / op+0x2108 when not ...; helix: - a value from
    FUN_1800b0490), op+0x140 incremental = op+0x1c78; a tap (tool kind 3, FUN_18010a360 data): + the tip length FUN_1800fea30 and an
    extra (fixed or % of D), and for Drill op+0x1200 = 1 / op+0x11f8 = the extra (NOT CHECKED which drill field);
  - op+0xd0 = op+0xc90 = the parent op id; op+0x95 = 1; op+0xd8 = 1; op+0xe9 = not "independent of solid"; op+0x289 = op+0x28b = 0;
  - RewriteOperation FUN_180117730; then per arc of the preview op whose depth equals the op's: a drill point at its top (arc +0x120,
    world): init_tp_ent 'C' with a solid-feature toolpath header (init_tp_ent_header(.., 4, 0x1c, op id): view, the arc's
    +0xcc / +0x58 / +0x30 / +0x60 / +0x68 / +0x38 / +0x5c / +0x5a / +0x148, the top in view coords), or with "Create operations
    independent of solid" a DB point (FindDbPoint) and init_tp_ent 'P'; named "%s %d" (mcmillres 0x9d1, 1-based); store_ent_assoc;
    op+0x88 / op+0xd4 counted; op+0x94 = 1; RewriteOperation; op+0x11e0 > 0 with > 1 point -> sorted (FUN_1800711b0 /
    FUN_180075850, the sort method = op+0x11e0);
  - after all: the create-points geometry (FindDbPoint / FindDbLine for the 3138 / 3139 / 3140 options, coaxial points merged);
    FUN_1800a24a0; GroupOperations FUN_180115180; FUN_18010e4c0.
- **Hole types** (the names list built in the CFBM_Drill constructor FUN_18009c710, index = type): 0 Undefined (mccoreres 5014),
  1 Drill (mcmillres 195), 2 Tap RH (197), 3 Tap LH (199), 4 Ream (200), 5 Bore (201), 6 Counter bore (202), 7 Chamfer (203),
  8 Circle mill (265), 9 Circle Mill - Chamfer (268), 10 Helix bore (266), 11 Block Drill (338).
- The hole type of an arc, FUN_1800a8e20(CFBM_Drill, sarc, .., .., out entry): 1 by default; block +0x1128 on and FUN_1800a41e0(
  2 r, view) true with view 1 -> 11; FUN_1800aa020(block +0xd80) true -> 10 (block +0xd84 on) or 8, when the matching size limit
  (blind: block +0xd88 / +0xd90 with FUN_1800a86b0 >= 0, +0xda8 / +0xdb0 when < 0; through: +0xd98 / +0xda0) is on and <= 2 r + tol;
  still 1, blind, cone length at end 2 ~0 and FUN_1800a86b0 >= 0 -> 6; finally the hole map entry for 2 r (FUN_1800a1bd0) wins when
  its type > 0. Helpers NOT READ.
### 1.3 Next
Read (2026-10-28): detection, the arcs, the hole map, tools (load / match / create / standard sizes / spot / pre-drill / lengths),
the op building, depths, the child op writer, the dialog pages except the milled-hole pages and Features. Still open:
- FUN_1801066e0 (the matching-tools list) and FUN_1800b7b50 (the order within a kind) in detail; the exact length bookkeeping of
  the deep-drilling modes; sdetect_clash_test_spot_drill_clearance; the circle mill / helix bore child ops (FUN_1800affd0 /
  FUN_1800b0490) and their pages; the Features page (the 0xb590 manager: the list, hole-type reassignment); WriteFbmDrillParentOperation.
- **Port plan** (next step): detection on the OCCT model (each PK_ call above mapped: PK_FACE_find_extreme -> the face's extreme
  along a direction; the probe rods + PK_TOPOL_clash -> BRepAlgoAPI_Common of the rod with the body; loop type 0x1526 -> a closed
  circular edge loop on a full cylinder), labelled the S-1 stand-in; the hole map and FbmToolTable.csv read from the install copy;
  tools from this program's tool library; children as CAM_DRILL ops (opcode 2 from the defaults file), spot / pre-drill / chamfer /
  drill kinds in Mastercam's order; the milled kinds (circle mill 18, helix bore 106, block drill 306) NOT PORTED at first.

### 1.4 Detection port (2026-12-11, viewer/occt_fbm.cpp, viewer/fbm_drill.h; `cam_cli PART fbm-detect [RMIN RMAX]`)
- FUN_18006a400 ported on the OCCT body: the cylinder pass, the rod clash test (one BRepAlgoAPI_Common per face: a whole-body Common gave
  wrong hits), the cones (FUN_180061a80), view / min-max info and the co-axial combine. The face order is the shells' XT face chains;
  loop type 0x1526 = a loop winding round the axis (a guess from its use; the oracle agrees).
- **Refused with a message**: not limited to plane Top, the sweep angle test, co-axial limit other than 1e38, a solid the XT translator
  refuses, and a translated plane / cylinder / cone that lost a boundary loop (ours: TUTORIAL #1 TURNING's jaw, which otherwise showed
  1 of 2 holes silently).
- **Oracle**: tools/tests/fbm_detect_oracle.sh = Mastercam's mcgeomsld.dll on pskernel.dll under the peloader (tools/peloader/fbm_oracle.c;
  ps_oracle.c is commit c3a41dbe's, byte for byte). 327 distinct sample solids, radii 0.05 - 50 mm: 311 identical (holes, order, all
  fields to 2e-5), 0 different, 15 refused by our translator (6 of them on bodies where Mastercam finds holes: 9, 1, 1 and three copies of the jaw's 2),
  1 without a schema file. 5 made blocks x split off / on (drill points, chamfers, counterbores, slot-crossed, face-to-face blind, split):
  10 / 10 identical, 90 holes. Breaking the blind flag turns all 10 red.
- **Unchecked**: a drill point ending in an apex (our XT writer gives no apex vertex), other planes, view info beyond Top.
- Default op 136 (Mill_MM / Mill_Inch.mcam-defaults): Top plane on, blind on, split off, chamfers on, spot drill on (max 5 mm / 0.375 in),
  deep drill off, pre-drill off (MM) / pilot (inch), create tools on, tolerance 0.025 / 0.002, clearance / retract 25 / 10 mm, 1.0 / 0.5 in
  above the solid, through tip on, block drill / circle mill off.
- **Still greyed in the gallery.** Not ported: tool choice (FUN_1800fbd30, FUN_180108570, FUN_1800f60a0, FUN_1801066e0), the arcs / spot /
  chamfer / depths (1.2b), the dialog, and saving the parent op (WriteFbmDrillParentOperation FUN_1800b80c0, UpdateSolidOperation FUN_1800c7360:
  it also edits the solid's history). Question: may we make plain Drill ops without the 0x88 parent? FBM Mill (137): nothing decoded.

### 1.5 The parent op's save and the solid-history op (decoded 2026-12-11)
Needed because the children may not be made without Mastercam's parent (coordinator, 2026-12-11; the user has not approved plain Drill ops).
- **Order**, WriteFbmDrillParentOperation FUN_1800b80c0 (decomp/mcmill_all.c l.128279): nothing in a defaults file; old NCI / associations
  deleted on a regenerate (FUN_180113bd0); dirty = 1, the op stored; no solid op yet (CFBM_Drill +0x298 == -1): UpdateSolidOperation
  FUN_1800c7360; then per arc of the list CFBM_Drill +0x2a8 (its +0x6c == 0 and the arc found by its id +0x70) one association record
  (below); then the NCI: sos, 1005 "FBM drilling toolpath", eos; then the op stored clean.
- **Op record fields** (record = op + 0x68): op+0x11c0 u32 = the solid op's link id, op+0x11c8 = the solid's eptr, op+0x1e20 u32 = CFBM_Drill
  +0x288 (NOT NAMED); op+0x88 and op+0xd4 = the number of association records; op+0xe8 = 1; op+0x94 = dirty. The FBM block op+0x11c0..
  (0x1170 bytes) is the dialog's.
- **Association record** (TP_ID, 0x388 bytes; init_tp_ent_header, decomp/mccore_tptools.c l.193; FUN_1800adf80): +0x90 kind 0x27, +0x74 = 4,
  +0x68 op id, +0x88 op eptr, +0x6c / +0x70 / +0x78 / +0x80 = the solid's +0x34 / +0x30 / class / eptr; then +0x98 short the solid op's link id,
  +0x9c i32 the arc tool's +0x27c (0 = none), +0xa0 the arc's first 0x298 bytes (1.2b "The arc"); an arc with +0x25c set has its +0x270..
  over +0xb8... (arc +0x18, end 2). FUN_1800fcd80 edits the copied arc: NOT READ.
- **UpdateSolidOperation** FUN_1800c7360: first run -> mcgeomsld solidDetectCreateDrillToolpathOperation @18006f050; an existing one ->
  sld_detect_drill_begin_edit / _end_edit (not read). It refuses faces of more than one body.
- **SldFeatureDrillOp** (ops-history type 0x1b; ctor FUN_18027d320, size FUN_18027dba0, read FUN_18027dd60, write FUN_18027e980), ported in
  viewer/fbm_sldop.c: the McOperation base (45 bytes: no records, name "", version 0x1c, +0x40 = 0xc00); u32 3; i32 the link (sld_assign_toolp
  (3): the highest link of the solid's ops + 1); the 0xa8 detection parameters; i32 n holes; n x i32 face counts; per hole: its faces' name-record
  ids (u64, 0 = none), then their box centres (3 doubles each). The holes' faces are the cylinders only (sDetectDrill +0x10).
  **Oracle** tools/tests/fbm_sldop_oracle.sh: Mastercam's own reader takes all 333 bytes of our op and its writer gives the same bytes;
  a wrong size or offset turns it red. The test's values are made up: it proves the layout, not the values the op must hold.
- So slot 41 (FUN_18027dc60) = +0x90 / +0x94, the kind and the link: mcam_saveops.c sld_new_link still refuses a solid with such an op, and
  could read it now (NOT DONE: that file is being edited elsewhere).

### 1.6 Tool choice: corrections and details (2026-12-11, mcmill_all.c; ported in 1.8 except where 1.7 says)
- **Correction to 1.2b**: in AssignToolToArc, FUN_180108570(D + tol) gives the largest standard size **not above D**, FUN_180107fa0(D - tol)
  (chamfers) the smallest **not below D** (the 1.2b AssignToolToArc line has both the wrong way round). FUN_180108570 takes the nearest of
  part tools (1), library (2), nominal table (4); on equal distance the earlier one wins.
- op+0x1c00 (the combo 1.2c could not name) = how the tip must match, FUN_180111ba0: 0 within op+0x1c08 degrees, 1 the tool's tip >= the
  hole's, 2 <=. No tip wanted (< -tol) always passes.
- GetClosestMatchingTool FUN_180105e20, search record: +8 type, +0x10 target D, +0x18 min, +0x20 max, +0x28 corner radius, +0x30 length, +0x38
  thread, +0x40 left hand (tool +0x2d8 > 0), +0x48 / +0x50 tip and tolerance (kept only for drills and taper mills), +0x58 / +0x60 second angle and
  tolerance (dropped for drills), +0x6c source mask, +0x70 -1 / 1 source test FUN_1801119a0. Target and max are capped by the largest tool
  diameter (tools +0xb60). The nearest wins, strictly; of several exact ones with tools +0x174c = 3: the first Drill (through) / Bradpt (blind), else the
  first preferred; block drill tools (number 9999) skipped there.
- AssignToolToArc FUN_1800fbd30: a tool is taken when |its D - the hole's D| <= op+0x1bd8. Otherwise, with Create as needed, CreateTool - but
  not when the standard size differs from D by more than op+0x1bd8 or the new tool interferes (FUN_1801119c0). A retry without the length (and without
  the tip, but for types 7 / 9) is used only with Create as needed off. A pre-drill arc takes the found tool's D.

### 1.7 Handoff: what FBM Drill still needs, in order (the gallery item is greyed until the last)
Done: detection, tool choice, arcs -> drill ops (1.8); tools, child ops, parent op, association records, history op, saved and reopened (1.9, 1.10:
viewer/fbm_op.c, `cam_cli PART fbm-op OUT.mcam`).
1. Regenerate the parent: DONE for unchanged holes (1.12); a changed solid (FUN_1800c2a50's matching) NOT PORTED.
2. Posting a whole part that holds a parent is refused ("operation(s) .. have no toolpath to post"): what Mastercam's post does with an op 136 in the
   selection is NOT DECODED; the children alone regenerate and post. nci_write.c's drill section refuses kind 0x1c points (get_solid_arc_point
   @180070a10), so a saved child keeps the red X.
3. The app: the parent as a new tree op (today a FbmOp only lives from fbm_op_make() to the save), deleting a child / the parent (the parent's kind
   0x17 records are only repointed when a child is saved again), the dialog (1.2c), then the gallery item.
4. Refused by fbm_op_make(): the hole sizes only the nominal table has (length FUN_1800feab0), creating taps / reamers / bores / counterbores / end
   mills / chamfer mills (FUN_180108c90), tools with a pilot size as the drill, ops in groups by plane / tool, independent drill ops, group mode
   "From defaults" and "Use tool's step, peck, coolant", 2018 parts, solids whose stored names do not replay.
5. Other planes: AssignViewNoToArc FUN_1800a0030, and the chamfer at the bottom of a through hole (ReverseArc FUN_1800b3430 + the reversed plane
   FUN_18020abc0). Both may ADD a plane to the part. fbm_detect_xt() also refuses every plane but Top. Harness: mcViews / MastercamPlanes must become real.
**No stored op 136 exists in our corpus**: a part saved by Mastercam with one FBM Drill op would be the only check of the whole file format.

### 1.8 Generation: the port and its DLL checks (2026-12-11; not linked into the app yet)
- Harness: tools/peloader/mcmill_fbm.c, `peloader mcmill.dll --fbmt CASES` (the case commands are in its head comment). Patched out (so NOT checked):
  CreateTool, the tool into the part, plane lookups (one plane, Top, origin 0), the stock top (FUN_1800a1020 = none), the new tools' lengths
  FUN_18010d880, FUN_18009e5e0 (runs after deep drilling only), progress. The rod clash is answered from a clear radius per place, so its callers are
  checked here and the rod itself in fbm_detect_oracle.sh. GetProdEnableBits answers 0 (LIC-1).
- viewer/fbm_tools.c: closest tool, standard sizes, nominal table (1125 rows), needed length, AssignToolToArc, conflict flags, spot depth.
  tools/tests/fbm_tools_oracle.sh: queries identical. Mills only; a tap without a thread value is refused (FUN_18010a2f0 not read).
- viewer/fbm_gen.c: holes -> arcs -> coaxial -> pre-drill -> spot (FUN_1800af1f0, FUN_180109170, FUN_1800b71e0) -> top chamfer (FUN_1800ab8e0, its
  too-close test FUN_1800a5b00 / a44c0 = arc flag 0x10) -> combined -> sorted -> ops -> clearance / retract / top / depth.
  tools/tests/fbm_gen_oracle.sh: 0 different where not refused (about 12 % refused). The message / create / to-part calls are compared as an ordered stream.
- **Not exercised by it**: the HighZ raise of the top (FUN_1800ac320; taking it out leaves the check green). Not compared: the cycle, cones, threads.
- The spot clearance rod (mcgeomsld sdetect_clash_test_spot_drill_clearance @18006bbe0): fbm_rod_clears(). `FBM_SPOT=1 tools/tests/fbm_detect_oracle.sh`:
  540 tests on the made blocks (24 blocked, 516 clear), identical; red with half the radius.
- Break check: without the through tip + cone length, the tip rule, or with the chamfer factor 1.2 for 1.1, the oracles go red.
- fbm_gen() refuses (text in err): chamfer at the bottom of a through hole, one spot drill for all (op+0x224), a spot drill whose tool source is off, a
  chamfer tool that interferes (FUN_180106570 picks another), deep drilling that applies, circle mill / helix / block drill, tools with a pilot size,
  pre-drilling without create tools / minimum diameter. Chamfer warning 0x7d: only the flag (FbmGArc.warn), no text yet.

### 1.9 Tools, child ops, parent op: decoded (2026-12-11, mcmill_all.c; record offset = op offset + 0x68)
- **FBM tool record (0x6e8)** FUN_18010a5d0: +0 id, +8 source bits, +0x10 type, +0x18 = the tp_tool (0x698), +0x6b0 D, +0x6b8 thread (tp +0x18), +0x6c0 tip
  (type 1: the larger of tip and tp +0x400), +0x6c8 tip / 2, +0x6d0 flute (tp +0x290), +0x6d8 metric. tp +0x264 slot, +0x274 machine group, +0x288 pilot, +0x469 IsFBMTool.
- **CFBM_Tools::Load FUN_18010b9e0**. (1) part tools: both-units (op +0x1e30) or metric = system; machine group = the op's; FUN_1800fcd90 (taps 4 / 5: pilot > tol,
  D > pilot + tol, pitch > tol, else left out + warning 0x103 / 0x13b / 0x13a); FUN_1800fcf90 (no pitch for non-taps; a tip < 0 or |tip| = 180 -> default
  FUN_180107090: types 1, 2, 9 = 90; 3..6 = 118; else 180, + warning 0x167; types 6, 7, 10, 11, 14, 15, 18, 19 get tip 0); FUN_180103ff0 pilot; FUN_18010b6a0 router check.
  Source 1 (3 when IsFBMTool); taken only with use-part-tools (op +0x1be0) or IsFBMTool. (2) library op +0x1ad0 when the file exists: same checks, source 2, whatever op +0x1be4 says.
  (3) nominal sizes: each whose units match (or both-units): source 4 in EVERY case; an existing tool that matches (FUN_180105e20) only gives its tip and D.
  (4) block drill part tools 9999. tools +0xb60 = the largest D. FUN_1800fb030 refuses a slot already there.
- **CreateTool FUN_180101730**: tip < 0 or |tip| < tol -> default, > 180 -> 180; a tap without thread -> -1; the factory tool of the type; slot = lowest free, number = lowest unused in the
  group; then type, D, pitch, tip, hand, arbor = D, flute (<= tol: 2 D mill, 10 D drill), shoulder 1.1 flute, length 1.1 shoulder, pilot (types 4..8, 10: FUN_180108c90); type 13 and 17
  have their own sizes; feeds by CalculateFeedAndSpeedInOpToolInfo (mccore @180334170 -> FUN_1802e7b30: **always the group's material**; with none it asks the user); source 3, IsFBMTool = 1.
- **Library / nominal tool into the part FUN_180111030**: source & 1 -> unchanged; len > tol -> flute = len; source 4 or no flute: flute = max(FUN_1800feab0, FUN_1800fd900);
  new assembly; FUN_180110bf0 completes it (arbor = D, flute 10 D, shoulder 1.1 flute, length 1.1 shoulder when missing; IsFBMTool = 1); source |= 1.
- **Child writer FUN_1800b8740** per op of the preview: opcode 2 for kinds 1-4, the defaults-file op, InitOperation in the hole's plane. Record: 0x1e90 = 10.1, 0xcfc = kind, 0x15c = (kind == 3),
  0x1300 = block +0x24 != 0, 0x1301 = block +0x28 != 0, 0x1228 cycle, 0x2f8 = 0x1268 = 0x1260 = 0, 0x126a = block +0x20 (sort); copied from the parent: 0x7e8..0x867, 0x398, 0xb52..0xb7a
  (only when the machine does not take coolant from the post). Z0 = view z of the hole's p1 (chamfer / pre-drill arcs: their parent arc's). Top of stock 0x2e8 = Z0 + (chamfer: len1).
  Clearance 0x170 = lv[0], 0x178 = block +0xa68 (then - Z0 - delta), 0x179 = 1, 0x319 = block +0xa6c; feed plane 0x190 = retract 0x180 = lv[1], 0x198 / 0x188 = block +0xab4, 0x189 = 0;
  depth 0x1a0 = lv[3][0], 0x1a8 = block +0xab8 (then - Z0; taken BEFORE the tip is added); 0x2f1 = 0x2f3 = 0. Tip, op tool type 3 only: through block +0xa78 / blind +0xac8
  {on, brk, mode, +0x10 dist, +0x18 pct}: extra = brk ? (mode 0 dist : pct / 100 x D) : 0; 0x1268 = 1, depth += tip length + extra, 0x1260 = extra.
  0x151 = !independent (op +0x1ca8), 0x138 = 0xcf8 = the parent's id, 0xfd = 0x140 = 1. Only arcs within tol of the op's depth get points. Sort when block +0x20 > 0.
  Spot ops combine (FUN_1800a24a0) only with block +0x228.
- **Point record, TP kind 0x1c (0x388)**: +0x6c / 0x70 / 0x78 / 0x80 the solid's idn / ctime / class / eptr, +0x74 = 4, +0x88 op eptr, +0x90 0x1c; +0x98.. as a kind 1 point record (view coordinates,
  +0xb0 'C', +0xc8 solid idn, +0xd0 solid eptr); name "Point n" +0x116; +0x2c8 link, +0x2ca arc index (shorts); +0x2d0 world top xyz; +0x2e8 bottom z; +0x2f0 blind; +0x2f8 radius;
  +0x300 reversed; +0x302 view; +0x304 partial; +0x308 / +0x310 zmax / zmin. world_to_op (decomp/align/core_oplist.c l.4197) reads the point at +0x98 for kind 0x1c.
- **Order FUN_180115180**: spot 3, pre-drill 2, unknown, 1, 8, 5, 7, chamfer 4, 6; each by rising tool D, stable; then 0xcfc: 3 -> 2, 4..8 -> 1. block +0x1c: 0 = no groups.
- **Parent writer FUN_1800b80c0**: op +0x11c0 = the history link, +0x11c8 = solid eptr, +0x1e20 = solid idn, op +0xe8 = 1. One TP record kind 0x27 per arc, arc-list order: +0x98 link (short),
  +0x9c the arc tool's slot, +0xa0 the arc's 0x298 bytes = fbm_arc_raw(), **checked against mcmill.dll** (fbm_gen_oracle.sh, 1000 generations). Then add_opid_op (mccore @1800d69a0): per child one
  record of kind 0x17: +0x68 parent id, +0x88 parent eptr, +0x98 child id, +0x9c 0; parent record 0xf0 = 0x13c = arcs + children, 0xf4 = 0, 0xfc = 1 (dirty), 0xff = 0x2f2 = 0, 0x2f3 = 1.
  Parent and children are saved DIRTY by Mastercam itself.
- **History op FUN_1800c7360**: type 0x1b through sld_assign_toolp(3), link = highest + 1 (fbm_sldop.c).

### 1.10 The port of 1.9 (2026-12-11, viewer/fbm_op.c, mcam_saveops.c) and what is checked
- The default op 136 (metric), by block offset: 0x1c 0 (no groups), 0x20 16 (sort), 0x188 1, 0x208 1 (spot), 0x228 1 (spot combine), 0xa20 / a24 / a28 / a2c
  / a30 1, 0xa78 1 (through tip), 0xac8 0 (blind tip), 0xa68 / a6c 1, 0xab0 / ab4 / ab8 1, 0xac0 1; block +0x910 = the tool library's path.
- Spot combine FUN_1800a24a0: op j joins op i when plane, tool slot and record 0x170 / 178 / 179 / 190 / 198 / 1a0 / 1a8 agree; points appended, not re-sorted.
- A preview op holds COPIES of its arcs (FUN_1800b8740 reads +0x250 off the op's own array): an arc's depth is per op (FbmGOp.dep).
- The sort FUN_1800711b0 is the app's drill sort (viewer/drill_sort.c).
- Checked: the generation, the 0x298 arc bytes and the history op's bytes against Mastercam's DLLs (1.8 / 1.9 oracles). tools/tests/fbm_op_test.sh: save,
  reopen, child regeneration, child re-save, a second FBM op, on 5 parts - OUR round trip only.
- NOT checked against Mastercam: every byte of the parent / child / point / association records as WRITTEN (decoded, no stored example), CreateTool and the
  library tools' values, the coolant bytes (copied always; Mastercam leaves them out on a machine that takes coolant from the post), whether Mastercam
  opens such a part at all.
- Library tools keep the library's number unless the group numbers tools sequentially (FUN_18010a860): two new tools may both be T1.

### 1.11 NCI, clean save, whole-part post; the regeneration decoded (2026-12-11)
- A child's point (TP kind 0x1c) in the NCI: get_solid_arc_point @180070a10 -> FUN_180066990 (parent 0x88): view_to_world(tp +0x98, view tp +0x302); ported in
  viewer/nci_write.c drill_section for view 1, any other refused. The children save not dirty.
- The parent has an NCI section of its own: -2, 1005 "FBM drilling toolpath", -3 (FUN_1800b80c0, decomp/mcmill_all.c l.128588-128591); it saves not dirty.
- The whole part posts (nc_post.c): the parent adds nothing. This post writes no manual-entry comment (1005) of any op, so that text is not in the program.
- Tool numbers: FUN_18010a860 keeps the library's number unless the group's sequential flag (op_group +0x11b8) is on or the number is 0. So a new D5 and a new D7
  drill may both be T1 (3 of the 5 test parts), and a new tool may share a part tool's number. Posting is REFUSED then when an FBM child is posted (ours, safety).
- FIXED: a child could be saved with another child's tool (slot_owner took a slot given out in the same save for the part's own): 5 of 5 test parts had
  one such child in 0921ed81 / a03d7b9c (BRACKET4: the D7 drill op stored with the D8 spot drill, the D7 tool not written). fbm_op_test now checks each child's
  stored tool diameter. Parts made by those commits should be made again.
- BRACKET4's spots at Z-2.5 over the D5 holes below the D10.2 counterbores (top Z-8): the same 8 holes / 291 tools through mcmill.dll give the same 6 ops and
  depths. The counterbores get no tool there either, so the spot is at the part's top face; it cuts air only if the counterbore was milled before.
- Regeneration: BnciFbmDrill @1800a0650 (l.108195): the op's solid by record idn (missing -> "invalid solid entity ID!"), the 1005 section, then FUN_1800d4380 ->
  FUN_1800d3ca0: the tools, the stored arcs (FUN_1800c2a50: TP kind 0x27; bad ones deleted) matched with a new detection (FUN_1800c5cf0). Result > 0 ->
  the history op updated (FUN_1800c7360; a failure only warns), the children written again (FUN_1800b8740), the parent not dirty. The old children: FUN_1800b80c0 with its third
  argument set (the op exists) calls FUN_180113bd0 (CDependentOperations::DetectSpawnedOperationIDs; each child RemoveOperation, then its group if empty) and
  FUN_180118e10 (the parent's NCI section and TP records deleted), writes the parent's record and TP records anew, then FUN_1800b8740 makes new children.
  NOT PORTED: all of that in the save, and a changed solid (FUN_1800c2a50's second half) - next. The dialog and the gallery item are NOT DONE.

### 1.12 Regeneration of the parent, and the app (2026-12-11; viewer/fbm_op.c fbm_op_regen, mcam_saveops.c, core_ui cui_ops.c / cui_dirty.c)
- **What a regeneration is** (mm): BnciFbmDrill l.108195 -> the solid by record +0x1e88 (fill_in_ent_idn, class 0x10000, else the log text "BnciFbmDrill() - invalid
  solid entity ID!" and return, l.108280) -> FUN_1800d4380 l.148902 -> FUN_1800d3ca0 l.148632: the tools loaded again (FUN_18010b9e0), the stored arcs (TP kind 0x27)
  matched with the solid's holes (FUN_1800c2a50 l.136063), then FUN_1800aa090 l.116588: InitArcList FUN_1800aab60 + InitOperationsFromArcList FUN_1800ae730 on those
  holes, with the record's block copied over the op's (l.148720-148770) - the WHOLE generation again (fbm_gen), tools chosen again. So fbm_op_regen = fbm_op_make on the
  stored record and solid, provided the holes it starts from are the stored ones: it compares the stored top-level arcs' hole copies (arc +0x00..+0xc0 but the
  flag byte +0x58 and the cones +0x70 / +0x78) with the new detection's and REFUSES otherwise ("the solid's holes are not the ones the operation holds .. matching
  them (FUN_1800c2a50 / FUN_1800c5cf0) is NOT PORTED"). With equal holes the matching gives each stored arc its own hole, so it changes nothing.
- **The changed-solid half, read so far (NOT PORTED)**: FUN_1800c2a50 deletes bad 0x27 records (FUN_1800c1350 false: "LoadFromOperation() - deleted %d bad entities!"),
  FUN_1800c5aa0 re-points the record at the solid (eptr / idn changed: rewrites the op, FUN_180117730), FUN_1800c6400 (l.138853, ~900 lines: whether / how to detect again,
  NOT READ) > 0 -> FUN_1800c3ff0 detects again; then two passes over (detected hole x stored arc) with FUN_1800c5cf0's flags: pass 0 exact, pass 1 the stored arc's
  hole data (0xc0 bytes) copied over the detected one when it differs from +0x300; flags 2 / 0x20 / 0x40 = a changed hole (second loop); arc flag bits 1 / 2 keep
  +0x60 and, with FUN_1800c5cd0, the cone ends. Detected holes left unmatched are DROPPED with post_warning "%ld %s  %s" (mcmillres strings 0xc6, 299); stored
  arcs left unmatched: the same warning, their TP records deleted. Then the list is put back in database order ("unable to restore detected data in db order!!!").
  Next: FUN_1800c6400, FUN_1800c5cf0, FUN_1800c5cd0, a peloader case for FUN_1800c2a50 (tools/peloader/mcmill_fbm.c) before porting.
- **The history op** on a regeneration: FUN_1800c7360 with the op existing -> sld_detect_drill_begin_edit / _end_edit (NOT READ). Kept as stored: fbm_op_regen only
  proceeds with the stored holes and the stored record (its detection parameters +0x1368), so its content would not change.
- **The save** (FUN_1800b80c0 with the op existing, 1.11): the parent rewritten in place (its id, eptr, sequence, groups and planes kept; dirty 1 then clean with its
  -2 / 1005 / -3 section), its old OP / TP / NCI records dropped, its 0x27 and 0x17 records written anew, new children with new ids; the old children leave the list
  (FUN_180113bd0: RemoveOperation each; "then its group if empty" cannot apply: fbm_op_make refuses the ops in groups). Every save writes the FBM parents afresh (the
  app saves the same ops again: FbmOp.state reset).
- **The app**: Regenerate of a stored parent (cui_dirty.c regen_prep: job kind 5 -> cui_ops.c fbm_regen_index): old children (stored, taken over, or made by an earlier
  regeneration) out of the list, the parent keeps its place, the new children at the end (store_ent_assoc's place for a new op; NOT READ whether FUN_1800b8740
  moves them). A new op: fbm_new_op(solid) - the parent as a tree op made here (F.ops made = 1, opcode 0x88, record +0x1e88 = the solid's idn), its children after it;
  a made parent regenerates by fbm_op_make again; deleted, its children are not saved (refused with a note: no plain Drill ops). Reached only by the test step
  fbmnew:SOLID: the FBM Drill dialog (1.13) is not ported, so the gallery item stays greyed.
- **Checks** (OUR round trips, not Mastercam's): tools/tests/fbm_regen_test.sh (cam_cli fbm-op -> fbm-regen -> fbm-regen on 5 parts: same children, same parent id
  / link / solid, old children gone, saved clean, same NC or the same refusal; red with the stored parent kept, and with the hole match broken);
  tools/tests/fbm_app_test.sh (3 parts: the app regenerates cam_cli's op = cam_cli fbm-regen, the tree before / after, reopened; an op made in the app with
  fbmnew, regenerated before the save, exported = cam_cli fbm-op; red with the old children kept, and with a made parent's id lost).

### 1.13 The FBM Drill dialog: decoded (ported in 1.15) (2026-12-11; mm = decomp/mcmill_all.c, labels exports/mcmillres_dialogs.tsv, texts mcmillres_strings.tsv)
Op field = dialog offset - 0x20f0 (each page reaches the dialog through page+0x1560); record = op + 0x68. "Buddy" = a control tied to a check-box group box (that
buddies grey with the box: mccore, NOT READ - guess). Read by a sub-agent from the decomp and the DLL's message maps; not run against the DLL.
- **Corrections to 1.2c**: Setup 650 is the Grouping combo (+0x11dc: 0 None core 8910, 1 Plane 2731, 2 Tool 2730); +0x11e0 is the SORT method (1..17, 0 = the
  Sorting group 3146 off; 651 shows strings 2227..2243; 17 = Point to Point asks 2283 for a start point -> +0x1d60 3 doubles, shown in 3011); 4th axis = +0x22ec
  (658) / +0x22f0 (652: X / Y / Z / core 7583 Machine Definition); +0x11e8 = 1 Incremental (656); create-points order 3142 +0x1ca8, 3138 +0x1ca9, 3139 +0x1caa,
  3140 +0x1cab; 657 comment -> op+0x06 (UpdateLocalOp FUN_1800ea270 l.162881-162934, DDX FUN_1800e8d80 l.162043-162073). Tools: +0x1c00 = combo 727 "Hole
  bottom geometry" (1 "> geometry angle" 192, 2 "< geometry angle" 193; DDX l.169045, store l.170093).
- **Sheet** CFBM_DrillDlg (vftable 0x18031f148), pages FUN_1800c9500 (l.141128-141620) in order: Setup 369; Hole Detection 2795 (only when op+0x22f8 == 0, the
  "Wizard Holes" flag, l.141195 / l.142235); Hole Mapping 3156; Deep Drilling 2796; Spot Drilling 2797; Pre-Drilling 376; Hole Milling 3155; Circmill 3153;
  Helix Bore 3154; Tools 443 (in the order array only if op+0x11d4 != 0, l.141462 - its meaning NOT FOUND); Depths 455; slot 12 (no page made: NOT FOUND);
  Coolant (core 0x1992); Axis Combination (core 0x19a9); Misc Values (core 0x199b); Features 2799 (the 0xb590 manager). The tree's parents / labels: base
  ToolpathDlg, NOT READ (Hole Milling's SetTreeItemNextPage l.159870-159891 suggests Circmill / Helix under it - guess).
- **Enable rules** (by page): Setup (OnSetActive FUN_1800e99b0, FUN_1800e9c10): 635 hidden in wizard mode, 2933 shown only there; 658 enabled only with a rotary
  axis (FUN_1800c2830 >= 0), 652 / 3341 iff that and 658; 3050 / 3188 / 3141 / 3145 iff any of 3138..3140. Hole Detection: 669-672 iff the sweep radio > 0
  (l.156582); 882 iff 663; 674 / 675 iff 673 == 2; 664 / 665 stored halved (l.157068). Deep Drilling: 678 / 681 iff 1000 and 677 == 0 (l.132273). Spot: 693 / 697
  iff 691 (l.167160). Pre-Drilling (FUN_1800e6260 l.160426): 3026 iff 718; 699 722 719 720 717 723 iff 718 and not 3026; 721 iff that and 723. Hole Milling
  (FUN_1800e5400; block op+0x1f40..): each check its value; 3041 / 3042 / 875 / 878 iff any; Circmill greyed unless something checked and +0x1f44 == 0, Helix
  unless +0x1f44 == 1 (l.131695-131705, l.156124-156140). Circmill (FUN_1800bc460 l.131485): Single pass forces 1 finish pass and Rough off, etc. Tools
  (FUN_1800f1ed0 l.169083): 746 iff 2931; 734 / 736 / 738 / 740 / 999 / 749 iff 2931 and 747; one of 742 / 744 / 2931 stays on; the store is skipped unless
  label 3337 names an existing file (l.170107). Depths: 1345 / 763 / 764 iff 760 == 2 (Manual), 1052 / 774 / 775 iff 761 == 2 (else retract incremental); 757 /
  758 iff 753 > 0; 714 / 715 iff 768 and 712; 713 iff 770; 716 / 717 iff 770 and 713; "Stock model plus" with a bad stock: 2892 and the combo back to 0.
  Features (FUN_1800d1180): 698 / 703 / 660 iff the list has items, 704 iff a selection, 3013 iff 2953; 700 Preview (FUN_1800d7490: 0 ops -> core 2914).
- **Detect** (button 2218 -> FUN_1800ca250 l.141624: UpdateLocalOp, detection FUN_1800d0940 l.146619; 234 "0 features detected.", 301 "Invalid solid selection");
  the re-detect mark dlg+0x9c40 (set at open from op+0xf0 == 0, l.140003; FUN_1800cacf0).
- **OK** FUN_1800ca3d0 (l.141705-142090): the op's 0x27 records; every page's UpdateLocalOp; SetOperation; re-detect when marked (FUN_1800d0940(mgr, op, 1));
  regenerate when the preview op count or any preview op (memcmp 0x2e8 with the stored child) differs, or there are no children; FUN_1800c1ae0; with ops
  UpdateSolidOperation FUN_1800c7360; the 0x1100-byte block back to op+0x11c0; then (regenerating, or the op changed: memcmp_op) WriteFbmDrillToolpathOperation
  FUN_1800b8740.
- **NOT FOUND**: the tree layout, slot 12, op+0x11d4, op+0xf0's meaning, item 0 of combos 673 / 677 / 727 / 761 / 753 / 899 / 1290 (the decompiler drops them),
  some Circmill / Helix / Hole Mapping handler bodies, the Features right-click menus (0xb4d / 0xb4e), control 2953's meaning.
- **To port** (the gallery item stays greyed until then): the sheet with these pages from the templates (as lmiscdlg / cui_lmisc_tpl.inc), the decoded
  stores, the rules above, Detect and OK as above calling fbm_new_op / fbm_regen_index with the dialog's record (fbm_op_make takes a record already);
  the pages for what fbm_op_make refuses (circle mill / helix / block drill / deep drilling / groups) shown but their NOT PORTED settings refused at OK.

### 1.14 Regeneration decoded: the history op, the children's place and group, a changed solid; bottom chamfers and other planes (2026-12-11)
mm = decomp/mcmill_all.c; mcgeomsld dumped for this (DumpDecomp, ~/mastercam-re/ghidra_sld): sld_detect_drill_begin_edit @18006ded0, _end_edit @18006dfe0,
sld_detect_read_drill_tpOp @18006ea30, sld_redetect_drill_suspects @18006ef50, their FUN_180069e90 / FUN_18027e4a0 / FUN_18026c170 (local dump, not committed).
- **The regeneration is a DIRTY one**: RegenSelected -> bnci_regenerate marks every selected op dirty first (core_ui cui_dirty.c, decomp/dirty/core_regen.c
  l.704-724). FUN_1800c3ff0 (mm l.137031) reads the op's dirty byte (op +0x94 = record +0xfc; its 6th argument, @1800c2f69): dirty -> sld_redetect_drill_suspects
  (a new detection with the record's parameters, the history op's holes and parameters rewritten: FUN_18027e4a0 + op +0x98..+0x140); clean ->
  sld_detect_read_drill_tpOp (the history op's stored faces verified, sld_detect_drill_verify, no new detection) - the clean path is NOT PORTED: not
  reachable here (2026-12-11: every regeneration of ours is a dirty one - RegenSelected marks first, decomp/dirty/core_regen.c l.704-724; BnciFbmDrill is
  reached through mccore FUN_180105130 case 0x2f from bnci_section; nothing of ours calls the clean path). Both run on the body BEFORE the history op: FUN_180069e90 rolls the history back to it (FUN_18026c170(opfile, idx, 0, 1)) and forward after.
  Ours detects on the solid as it is, so fbm_op_regen refuses when the 0x1b op is not the last op of the history or the history is rolled back.
- **The history op** (UpdateSolidOperation FUN_1800c7360, mm l.139764; param_4 = 0 at BnciFbmDrill's call @1800a099f): an existing op -> begin_edit (history
  rolled back, the stored holes read and verified, then thrown away: FUN_1800c22c0(.., 0) mm l.135603) and end_edit(.., param_4 = 1, holes = CFBM_DrillDetectUtils
  +0x410, params = block +0x140 = record +0x1368): the op's hole list made again from +0x410 (FUN_18027e4a0: per hole its faces' name ids FUN_180049740 and box
  centres), op +0x98..+0x140 = the parameters; base, kind +0x90 and link +0x94 kept; the history rolled forward. +0x410 = FUN_1800c4890's world-coordinate copy of the
  detection list +0x2c0 (mm l.137479 / FUN_1800c1980 l.135135), made right after the detection and before the matching drops holes: ALL valid detected holes,
  detection order. PORTED: fbm_sldop_rewrite (viewer/fbm_sldop.c) from the save (mcam_saveops.c, the solid's SOLIDXMT tail rewritten as for an edited history);
  FbmOp.hole is that list. NOT PORTED: FUN_18026c170's solid-record flag bits (rewrite_ent +0x?? | 4 / | 1) - guess: transient.
- **The new children's place**: each appended (FUN_1800af8a0 -> InitOperation, insert-at-location 0, mccore_ops.c l.2678-2682; store_ent_assoc -> AddListAndInit),
  then GroupOperations FUN_180115180 (mm l.196685, called l.130349-130353) re-appends them in its order, then FUN_180117310 (mm l.198302-198387) MOVES them to right
  after the parent; the insert arrow after the last one (l.197177-197190). On a regeneration too (BnciFbmDrill -> FUN_1800b8740(.., 1), l.108430).
- **Their group** (InitOperation's group: SetDefaultOperationGroup(the parent's record +0x2f4), mm l.129085): then GroupOperations with block +0x1c == 0: when the
  parent's op +0xf0 (short, record +0x158) < 1 or its group is gone (l.196779-196791) FUN_180113010 (mm l.195161-195291) makes a NEW toolpath group in the root
  machine group of the parent's group: name core string 336 "FBM Drill" (core 33100 "Wizard Holes" with op +0x22f8), made unique by FUN_1801134e0 (':' -> '-',
  " - " / "--" -> "-", then "-%3d" with ' ' -> '0': "FBM Drill-001"...), OMcreateGroup(name, product_number(), machine group, 0, 0) (FUN_180113390); the parent moved
  into it (record +0x2f4, FUN_180117730), then every child (FUN_180117b30, l.196926). store_ent_assoc zeroes record +0x158 for a new op (decomp/mccore_tooladd.c
  l.7434), so a new FBM Drill always gets its own group. What op +0xf0 means is NOT FOUND (CToolProp::OnCommand saves / zeroes / restores cur_op +0xf0 round a
  feed calculation, mm l.394031-394041).
  **Ported** (commit 0e2678c6; mcam_saveops.c mcam_fbm_group, cam_cli fbm-op / fbm-regen / fbm-groups, the app's fbm_new_op / fbm_regen_index; tools/tests/fbm_group_test.sh
  0/3, five breaks each red). Details read for the port:
  - FUN_180113010 (mm l.195161-195291): local_291c = +0x6c, local_2830 = +0x158 (short), local_2694 = +0x2f4, local_628 = +0x2360 (byte; != 0 -> core 33100,
    @180113163); name LoadString 0x150 (disasm @18011311b), empty -> "FBM Drill" (DAT_180328c50); GetRootGroup(+0x2f4, 1) l.195214; group missing or +0x158 < 1
    (l.195247) -> FUN_1801134e0(name, ""). FUN_180113010's other branch (FUN_180116420, l.195268-195280) is not reached from GroupOperations (l.196784-196790;
    failure -> "unable to create main FBM group!" l.196788).
  - FUN_1801134e0 (l.195337-195380): name longer than 0x103 -> OMcreateGroupName(name, 1): NOT DECODED, refused. FUN_180113390 (l.195296-195334, disasm
    @1801133ff-1801134c0): OMcreateGroup(name, product_number(), root, 0, 0). COpMgrTree::CreateGroup @180395600 (decomp/opman_handlers_d1.c l.2683-2873) and the
    inner @1803949e0: with a parent the type is the root's +0x19e8 (l.2358-2360); CheckGroupName l.2341; the arrow goes into the new group (l.2493-2495).
    With the 5th argument 0 the new group's parent comes from the tree's drop-highlight / GetSelectedGroup(1) (l.2295-2321). **Decoded 2026-12-11**: CreateGroup
    @180395600 first does MoveInsertItem(-root, 1) (l.2845; decomp/opman_tree_all.c MoveInsertItem: a group item puts the insert arrow in that group, op 0);
    GetSelectedGroup(1) (mccore 18039add0) = GetArrowItem's group = the root; the drop-highlight item exists only during a drag. So the root machine group (ours). GroupByName's compare (decomp/opman_mccore_grpname.c) NOT READ; ours = exact, as mcam_tpgroup_add.
  - +0x158 < 1 with the parent's group missing: GetRootGroup(missing, 1) NOT DECODED, refused.
  - FUN_180117310 (l.198298-198387), gated by FUN_180114e60: MoveOperation(child, parentIdx+1+i) only when a non-child op lies between; then OMmoveInsertItem(last
    child, 1) (l.197177-197190). **Decoded 2026-12-11**: CDependentOperations::DetectSpawnedOperationIDs (mccore 1802ea240) adds the parent's TP kind 0x17
    records' ids (+0x98, in the file's order), then ops whose op +0xd0 is the parent (by op id); its IDArray (+0x170; ctor 1802e8e20 sets sort mode +0x194 = 0,
    no duplicates) keeps the insertion order; add_opid_op writes the 0x17 records in the child list's order. So the child list's order (ours).
  - **op +0xf0 (record +0x158) = the edit count, decoded 2026-12-11**: mccore FUN_1800b7230 (decomp/xformop/xform_assoc.c l.8199-8213): +1, past 0x7ffd -> 2;
    when > 0 op +0x9c (record +0x104) = 0. edit_operation (decomp/mccore_edit_operation.c) calls it when the op changed (l.2646-2653; the masked-only field
    classes l.1463-2329 hold no FBM block field) or is unchanged with +0xf0 == 0 (l.2708-2766). FBM_DrillAssoc runs edit_operation(cur_op, 1, ..) after
    FBM_DrillDialog (fe l.533-534; case 0x88 l.1074-1077 = SetDefaultOperationGroup + FBM_DrillDialog). So a new op makes its group while the count is 0
    (store_ent_assoc zeroed it), then counts 1; later regenerations (count >= 1, group present) keep the group. PORTED: viewer/fbm_op.c fbm_edit_count (cam_cli
    fbm-op, the app's fbm_new_op, the dialog's edit OK via cui_ops.c fbm_count_edit); mcam_fbm_group reads the record's count. fbm_group_test.sh expects the
    parent's +0x158 = 1 and a regeneration in the same group (0/3; red with the count dropped). GetProdEnableBits & 6 taken as clear (as elsewhere).
    New children keep the defaults' +0x158 (10).
- **A changed solid** (FUN_1800c2a50 LoadFromOperation l.136063-136969, FUN_1800c6400 l.138858-139757, FUN_1800c5cf0 l.138496-138850, FUN_1800c48d0 l.137492-137813,
  FUN_1800c5cd0 l.138477): PORTED in fbm_op_regen (regen_select) + viewer/fbm_match.c, for the Top view and no reverse plane:
  - the stored top-level arcs (TP 0x27, +0xc4 == 0) in record order; a stored arc with a reverse plane (+0x1f8 > 0), edited hole data (+0xdc != 0) or another
    view: refused (NOT PORTED); detected holes with view < 1 or radius <= tol dropped (FUN_1800c3ff0 l.137166-137188).
  - FUN_1800c6400 pass A (records outer, holes inner: flags 0 and not moved), pass B (needs the reverse plane: nothing), pass C (a remaining hole that is a
    remaining arc moved rigidly, FUN_1800c48d0): its record rewrite (planes, rewrite_ent_assoc; read roughly) is NOT PORTED - refused.
  - FUN_1800c2a50 block 1: holes outer, remaining records inner; pass 0 flags == 0, pass 1 flags == 0 or f2 == 0 (f2 = 0 without a reverse plane: so the first
    remaining record); the hole stays as detected; blocks 2 / 3 then have one side empty. Holes left: post_warning "%ld %s  %s" (count, mcmillres 198
    "features do not match existing solid and will be discarded.", 299 "Redetection is recommended."); else records left: the same with their count (they are
    not written again). The holes then in the matched records' database order (l.136891-136966) -> the generation (fbm_op_make's env.select).
  - **Oracle** tools/tests/fbm_match_oracle.sh: mcmill.dll's FUN_1800c5cf0 (calling FUN_1800c48d0) under the peloader (mcmill_fbm.c MATCH lines; Mastercam.dll's
    mcViews stubbed with a count) against fbm_match.c: 2500 random pairs (moved, tilted, deeper, swapped ends, flags) identical (final run 2026-12-11: 4967 pairs, 3 seeds); red when the 0x80 depth flag
    ignores FUN_1800c5cd0. **FUN_1800c48d0's transform branch** (Plane::CalcXmatrix @1803d7b90: R from the two view matrices, t = P2 - R P1) checked 2026-12-11
    (commit 69eba6ee): the peloader now loads Mastercam.dll itself for Plane / XfmMatrix / Matrix33 / P3D (thunks; tlcore.dll; _fpclass / CoCreateGuid answered,
    its static atexit patched) and mcViews holds 9 identity views; tools/tests/fbm_match_moved_oracle.sh: 4500 pairs, 2688 moved, 0 different (red with the
    translation dropped); fbm_match_oracle.sh 4967 pairs, 0 different. The loops / order of FUN_1800c2a50 / FUN_1800c6400 are ported from the decompile, not run.
- **Bottom chamfers** (item 1.7 5), decoded (sub-agent, mm cited): FUN_1800aab60 l.117412-117425 lists a hole for chamfers; InitChamferArc FUN_1800ab8e0 makes the
  bottom one when the hole is not blind and FUN_18010eac0 > 0 (l.118067-118068): Do = D + 2 len tan(-A/2), tip length FUN_1800fea30; the 0x318-byte arc copied and
  ReverseArc FUN_1800b3430 (l.123900-124040: FUN_18020abc0 l.357966-358025 = the view reversed by CSTpUtil::ReverseView (mccore 0x1806f0980: rows X' = -X + sZ,
  Z' = -Z - sX with s = sin(pi) = 1.2246e-16, find_view_m 2e-7 / AddMCView), ends swapped through view_to_view, axis negated, cones swapped); tool test
  FUN_1801054d0 with ToolDiaInterferes' OTHER clash flag (p5 = 0: the reversed copy's, our fbm_rod_clears gives one answer); dt < Do (no tol) -> "unable to get
  chamfer dia for bottom chamfer"; the sarc: z1 = R z1 + R len1, z2 = z1 - tl, blind 0, r = Do/2, +0x58 = 1, cones 0; InitArc twice (type 7, kind 4, tip -A;
  FUN_1800a5b00 between); its plane by the dialog's combo or AssignViewNoToArc on the reversed view. NOT PORTED, still refused: the plane needs AssignViewNoToArc.
- **Other planes**, AssignViewNoToArc FUN_1800a0030 (l.108008-108140): SearchPlanePtr(M_V) (decomp/mastercam_dynview.c l.1806), then SearchPlanePtr(M, hole top),
  then at the WCS origin; else a new Tplane (MastercamPlanes::Add, named "Plane", "Plane-1"...: formats/bbox_toolplane.md), FUN_1800a0460 converts the arc into the
  plane's view. NOT FOUND: SearchPlanePtr's match tests (mccore FUN_1803f8570 / FUN_1803f6ee0 / FUN_1803f8520 / FUN_1803f6a00 - next to dump), GetActiveOrigin_p_3d.
  Also plane-dependent and not ported: grouping by plane (FUN_1800b6f50, FUN_1800a7fe0), spot per plane (l.120962-121012), CalculateDrillDepths' plane origin and
  stock top per view (l.108792-108893, FUN_1800a9980). Every plane but Top stays refused (fbm_detect_xt, fbm_gen).
### 1.15 The FBM Drill dialog ported (2026-12-11; viewer/core_ui/cui_fbmdlg.c + cui_fbmdlg_tpl.inc from tools/gen_fbmdlg_tpl.py, viewer-qt/src/fbmdlg.cpp)
- **The command** (fe = decomp/fbm/mcmill_fbm_entry.c): Mill toolpaths > FBM Drill (cui_ops.c cm_items, CM_FBM) -> fbm_command = FBM_DrillAssoc (fe l.393-595):
  no visible solid -> "No solids exist in your current file." (post_warning 0x77); InitOperation(0x88) = the defaults file's op 136; then FBM_DrillDialog
  (fe l.600-690): a new op has no solid eptr, so **sld_select_one_solid (prompt mcmillres 0x11a "Select solid body") comes BEFORE the dialog** (ours: fbm_pick,
  a click on a part solid / step fbmpick; Esc = no op); a sheet body -> "FBM Mill can not process an open sheet solid" (0x14e, caption 0xcc "FBM", fs_is_sheet).
  OkayToRunFbm (fe l.814-895), **decoded 2026-12-11**: true when GetProdEnableBits & 0x48 or GetCurrentMachineType() is 1 / 3 (mccore @180325af0: the first
  k in 0..6 with CurMachineIsOfType(k), mastercam.dll @1802574a0 = CCNCMachine::Type == k; Type = machine +0xd8, decomp/mdef_grpprops_accessors.c l.895-904
  = record +0x68 = McamFile.mach_type; mill 1 / router 3); else the registry key get_REG_KEY + "FBM\Allow Drill in lathe" ("FBM\Allow Mill in lathe" for
  param 0; strings 0x18031a0d8 / 0x18031a0f8 from the disassembly at 1800b07ac) DWORD "Enable" (made 0 when new), true only with Enable != 0 and
  GetProdEnableBits & 0x20. The product bits are taken as clear, so that branch is false; FBM_DrillAssoc then returns silently (fe l.468-469), BnciFbmDrill
  writes nothing (fe l.64-65). PORTED: fbm_op.c fbm_okay_to_run (fbm_op_make and the command), refusing with a message (ours: not silent). FBM_DrillAssoc's settings after InitOperation (op +0x11c0 = -1, +0x11c8 = 0, +0x1d78..+0x1d81 = 1
  when all 0, +0x1e20 = 0, +0x1e28 = 10.1, fe l.470-480) are NOT applied to the dialog's record (the record = the defaults file's, as fbmnew / cam_cli fbm-op).
- **The sheet**: the pages of FUN_1800c9500 in order, listed flat (the tree's layout NOT FOUND): Setup 369, Hole Detection 2795 (only with op +0x22f8 == 0),
  Hole Mapping 3156, Deep Drilling 2796, Spot Drilling 2797, Pre-Drilling 376, Hole Milling 3155, Circmill 3153 / Helix Bore 3154 (tree items greyed by
  FUN_1800e5290), Tools 443 (only with op +0x11d4 != 0), Depths 455, the mccore pages Coolant / Axis Combination / Misc Values (listed, NOT PORTED), Features 2799.
  Every control's store re-read in the pages' DoDataExchange / UpdateLocalOp / MapToDlg (line numbers in cui_fbmdlg.c's table): the 1.2c / 1.13 offsets hold;
  new: Hole Detection stores op +0x1324 split, +0x1d54 2894, +0x22f4 2895, +0x1328 sweep radio, +0x1330 / +0x1338 angle / step, +0x12f8 the co-axial combo with
  +0x1340 = 1e38 / tol / 674 (l.157040-157060), +0x1318 = 0 and +0x1320 = main_color at OK; Hole Milling = the block op +0x1f40 (+4 radio, +8 / +0x18 / +0x28
  the three groups, +0x10 / +0x20 / +0x30 / +0x38 / +0x40 values; FUN_1800e5ea0 l.160321); Depths 766 has no store (greyed, NOT DECODED); the Tools page's store
  is skipped unless the library file exists (l.170107: ours restores the Tools fields at OK then, and says so in the note).
- **Enable rules** ported from Setup FUN_1800e9c10, Hole Detection FUN_1800dfe30 / FUN_1800e0390, Deep FUN_1800bdd50, Pre-Drilling FUN_1800e6260, Hole
  Milling FUN_1800e5400, Tools FUN_1800f1ed0 + the source checks' "one stays on" (FUN_1800f2700 / f2ce0 / f2d60, l.169416-169700), Depths FUN_1800bed00 /
  bed80 / bee70 / bef60 / befc0 / bf040 / bf120 (l.132887-133075). Setup 635 / 2933 hidden by the wizard flag (InitPage l.162179-162201).
  **Check group boxes' buddies, decoded 2026-12-11**: UIGroupbox (uictrls.dll) SetBuddyCtl(ctl, filtered) @18001f3e0, EnableBuddyCtls @18001ef20 (EnableWindow
  on every non-filtered buddy), SetCheck -> EnableBuddyCtls, a click -> EnableBuddyCtls(BM_GETCHECK), OnEnable. The pages' calls (all filtered false): Deep
  FUN_1800bde20 (mm l.132366-132375; box 1000), Depths FUN_1800bf1d0 (l.133182-133186; box 768), Setup FUN_1800e8fc0 (l.162123-162187; boxes 3146 / 654 /
  658), Spot FUN_1800efb30 (l.167228-167240; box 683), Hole Mapping FUN_1800e2670 / Helix FUN_1800dec20 (greyed whole here). Members mapped to ids by the
  DoDataExchange calls. PORTED: cui_fbmdlg.c buddy_off; the page rules that run after SetCheck (Depths FUN_1800bf120 / bed00, Deep FUN_1800bdd50) keep their
  ids. Not found: what makes these boxes check boxes (no ShowCheckbox call in mcmill: guess, the resource style); Spot 693 / 697 (FUN_1800efa90 re-enables
  them after SetCheck when 691 is set) stay greyed (their actions NOT PORTED).
- **OK with the settings unchanged** (FUN_1800ca3d0 l.141846-141920 / l.142105-142108): the dialog's arc list (+0x9c50, its count against +0x9c48 = the count at
  OnInitDialog l.141666) against the parent's TP kind 0x27 records (FUN_1800a8b30), each FUN_1800adf80 image (0x2e8 bytes) vs record +0x98; the op is written
  again (FUN_1800b8740) when they differ or memcmp_op(the op at the start, the op now) != 0. NOT PORTED: what fills +0x9c50 (LoadFromOperation's output) - a
  trial generation of ours differs in the arc's tool id (+0xc8: 4 against the stored 13 on test-cube-10mm), so it is not that list. Ours: nothing done, the
  status line says so. (Also seen: a parent made by cam_cli fbm-op keeps the defaults' +0x1320, which the dialog's OK sets to main_color: such a parent counts
  as changed at its first OK.)
- **Greyed "NOT DECODED / NOT PORTED"** (fbmdump prints why): 336 the sort dialog (FUN_1800bac20), 3145 first unused level (FUN_180115030), 658 / 652 / 3341 the
  rotary-axis test (FUN_1800c2830), 882 the plane list (the stored view number shown), all of Hole Mapping, Circmill, Helix Bore, the Spot tool choice
  692 / 693 / 697, Tools 3336 / 3342, Depths 766 / 1345 / 1052, the Features buttons; combo items whose string id the decompiler dropped (item 0 of 652 /
  673 / 677 / 727 / 761 / 753) show "N (its text NOT DECODED)", 679's names (FUN_1800a8990) likewise; "Stock model plus" refused in the combo (the stock test
  FUN_1800afc40 / message 2892 NOT DECODED here).
- **Detect** (FUN_1800ca250): fbm_detect_xt on the op's solid with the dialog's parameters; 0 -> "0 features detected." (234); refusals shown; the Features list
  shows OUR text per hole (Mastercam's columns NOT DECODED); > 0 clears the re-detect mark.
- **OK** (FUN_1800ca3d0): a new op -> fbm_new_op(solid, the dialog's record) (cui_ops.c; fbmnew passes NULL = the defaults); an existing parent (the tree's
  Parameters, open_op_params on opcode 0x88, stored or made here) -> its record replaced and fbm_regen_index (unchanged record: nothing). Whatever fbm_op_make /
  fbm_op_regen refuse (groups, independent points, deep drilling, circle mill / helix / block drill, both units, sweep / co-axial / plane detection settings,
  changed holes) is shown and the dialog stays open, nothing made.
- **Checks** (tools/tests/fbm_dlg_test.sh, OUR app against OUR cam_cli, not against Mastercam): per part the gallery item, the pick, two values set (Spot Max.
  depth 687, Clearance 762), OK, export = cam_cli fbm-op with the same block values (op list, each child's toolpath, NC) and != the defaults' toolpaths; reopened:
  the tree and the parent's parameters show the values; Regenerate in the app = cam_cli fbm-regen; the app's post = cam_cli post; the parent edited (687 again)
  = cam_cli fbm-op with that value and != before; refusals: Hole Milling Counter bores -> OK refused, no op; Esc at the pick -> no op. Results: see 1.14 below / TODO.md.
- **The gallery item FBM Drill is enabled** (cm_leaf_ok CM_FBM: a part open).
- **The .mcamui project** (2026-12-11, checked on test-cube-10mm: made in the dialog, saveas .mcamui, reopened, exported): the FBM parent, its TP records and
  its "FBM Drill" group are not in the project lines; reopened, the children are plain Drill ops in Toolpath Group-1. NOT PORTED: the save says so
  (cui_doc.c, a message); the .mcam export keeps them. Next: a project line for the FbmOp (parent record, arcs, holes, group) read back by the loader.
### 1.16 The .mcamui project keeps FBM Drill; the Edit path's arc list; SearchPlanePtr's tests (2026-12-11)
- **The project (ours: the project file is this program's format, no Mastercam source)**: cui_doc.c doc_write calls fbm_project_write (cui_ops.c) after the
  OP lines: per FbmOp (the parent of children written k-th) FBMOP (k0, made_id, file_id, file_link, solid + its idn, grp / mgrp / grp_new, nchild, seq0 / nseq,
  nold, narc, nhole, recn), FBMREC (the record the save writes, hex), FBMSLD (record +0x1368 detection parameters), FBMOLD (a regenerated stored parent's old
  children), FBMARC (tool index + the FBM_ARC_RAW arc) per arc, FBMHOLE (the history op's faces: name id + box centre) per hole, FBMKID (child k, its tool slot - FBM tools may share a number, the OP line names the tool by number only - its holes'
  arc indices). The parent tree op made here is its XFOP line (cui_xformop.c; its type label "FBM Drill", no Transform regeneration for opcode 0x88). The
  "FBM Drill" group made by mcam_fbm_group goes into the group journal as MGTPGF MID WIZ (cui_grpprops.c mg_fbm_group_journal; replayed in the journal's
  order with mg_fbm_group_replay, so its id is the same: ids are the lowest unused). doc_read: fbm_project_read in the TREE pass (children by
  dirty_camop_of_k), fbm_project_done checks counts / the solid's idn / the parent op / the group and attaches the FbmOp to its children; a stored parent's
  F.opgrp entry follows its group (as fbm_group_taken). Anything that does not read back: a message, its children stay plain Drill ops (never silent).
  Nothing is regenerated on open. The save's "NOT PORTED to the .mcamui" message is gone.
  Check: tools/tests/fbm_project_test.sh, 0 of 3 parts different (red with fbm_project_done skipped: the tree, the post; 3 parts: made with fbmnew, exported + saved; reopened: the tree, fbm-list, each child's fileop, fbm-groups, NC
  = before; saved again from the read-back state = the same; regenerated after the reopen = before; the app's post of the project = cam_cli post).
- **What fills the dialog's +0x9c50 list (item 6, decoded; mm = decomp/mcmill_all.c)**: +0x9c50 is the dialog's CFBM manager (ctor FUN_18009c710
  l.139990; FUN_1800b4ea0 / b4ec0 / b4ee0 l.140056-140058 give it the op +0x20f0, the dialog and +0x32b0); the Features page holds it as page +0xb230
  (l.141597). Its op list is mgr +0x2a0 (+0x2a8 pointers, count +0x2b0 = dlg +0x9f00); FUN_1800a8b30 (l.115355) lists each op's arc (FUN_1800a7720 on op
  +0x70; with param_3 only arcs with +0xc4 < 1), FUN_1800adf80 (l.119801) makes an arc's 0x2e8-byte TP image (mgr +0x1e58 block, +0x00 = mgr +0x298, the arc
  from +0x08). The list is filled at the dialog's open by the Features page's init FUN_1800d3640 (l.148361-148420): op +0x88 (dlg +0x2178) != 0 ->
  FUN_1800d3ca0(page, op id, 0, 1); else dlg +0x32c0 != 0 -> detection FUN_1800d0940; else dlg byte +0x43e8 == 0 -> nothing; else the edit count op +0xf0
  (dlg +0x21e0) == 0 -> FUN_1800d4780 (a detection, l.149059), else FUN_1800d3ca0(page, op id, 0, 1). FUN_1800d3ca0 (l.148632-148895) = the regeneration's
  load (1.12): tools loaded (param_4 1: always), LoadFromOperation FUN_1800c2a50 (the stored arcs matched with the solid's holes), the stored block copied
  over the dialog op's (mgr +0x448), FUN_1800aa090 (InitArcList + InitOperationsFromArcList). So the +0x9c50 list at open = the ops a regeneration of the
  stored op would make with its stored record; +0x9c48 = their count (OnInitDialog FUN_1800ca2f0 l.141666). At OK (FUN_1800ca3d0) the list is only made
  again by Detect / re-detect / Preview; the OK compares it with the stored TP 0x27 records and writes FUN_1800b8740(mgr, op) - the list's ops - when they
  differ or memcmp_op differs; edit_operation then (decomp/mccore_edit_operation.c l.2564-2590) marks a changed op dirty (op +0x94 = !op_is_oldnci).
  NOT DECODED here: the conditions' fields op +0x88, dlg +0x32c0, dlg byte +0x43e8; the args the decompiler drops at FUN_1800aa090 l.148851 (param_6:
  whether the ops are made). NOT PORTED: ours keeps 1.15 (unchanged record: nothing; changed: regenerated at once with the new record) - the decoded
  path writes the open-time ops with the new record and leaves the op dirty; porting it needs those fields and a dry-run regeneration that leaves F alone
  (fbm_op_make appends tools), so it stays as it is, said in TODO.md.
- **SearchPlanePtr's tests (item 10; Mastercam.dll dumped 2026-12-11, local <scratch>, not committed)**:
  SearchPlanePtr(M) @1803fd2a0 / (M, P) @1803fd370 walk the planes map (this +0x13e0, a std::map keyed by PlaneID: PlaneID::operator< @1803f46c0 = by
  +0x28 (int), then +0x2c (int), then the TlID GUID +0x10) from SearchFirstNamedPlanePtr @1803fc9f0 (lower bound of PlaneID(1, 2); FUN_1803f7220 when the
  first entry's kind +0x48 is 2) to the end; the first match wins. FUN_1803f9ae0 (M): Plane::CastNamedPlanePtr (PlaneBase kind +0x38 == 2) and byte
  plane +0x120 == 0 and Matrix33::operator==(plane +0x40, M) = IsEqual(.., 0.0); FUN_1803f98f0 (M, P): the same and P3D::operator!=(GetOriginInWorldCoordinates
  = plane +0x140, view +0x3c, P) false (IsEqual(.., 0.0)). NOT DECODED yet: IsEqual(Matrix33 / P3D, double 0.0) (not a function of mastercam.dll: no match in its Ghidra program - guess, an import from tlcore.dll; what tolerance 0.0 means), plane +0x120,
  the PlaneID +0x28 / +0x2c values of ours (UPlane / F.planes), GetActiveOrigin_p_3d's use in AssignViewNoToArc. Bottom chamfers / other planes stay refused.

### 1.17 The session's post of FBM children = the export's (2026-12-11)
- Found: a new FBM Drill op posted in its session G81 F1000 where cam_cli post of its export (and the reopened part) wrote F531 (test-cube-10mm), and a
  "G0 Z25." after the last G80 the export has not. Cause (checked): the LinuxCNC post of an op made here takes its events from its moves (nc_post.c
  camop_events: a drill's F = CamParams.plunge_feed = the tool's plunge, then a rapid to the clearance); the saved part's drill section is nci_write.c's
  port of bnci_drill (cycle record +0x40 = op +0x310, the op's feed = record 0x378; the rapid after the last 80 only with clearance on + op +0x2b1 or
  "up", l.1090-1096). cam_fileop.c already gave a reopened child plunge_feed = feed (a03d7b9c).
- Fix: core_ui post_ops (cui_ops.c) posts the CamOps with an FbmOp from the NCI section the save writes for them: nciw_view (the OP_ID / TP records of
  mcam_op_records_tp + nciw_section) over those ops only, nc_post_part on the view's part with the other ops as before (their NC unchanged). The save's
  capture (mcam_saveops.c) no longer refuses FBM parents ("only for a Mastercam 2017 part" stays for a 2018 base): the children's records name the parent
  by fb->id / idn / link as the real save; nothing is written. The Mastercam-post route (nciw_view of all ops) takes FBM sessions too now.
- With the children's records in the view, nc_post's FBM tool-number safety check (ours) applies in the session as in cam_cli: BRACKET4's FBM op (two
  tools numbered T1) is now refused in the session too - before, it was posted with no tool change between them.
- Check: tools/tests/sess_post_test.sh (session post / cam_cli post of the export / reopened post): fbm x 4, point, manual 0 of 6 different; red with
  the fix off (3 of 3: F1000 / F531). Drill / Auto Drill / Transform differ (QUESTION SP-1 in TODO.md: not changed, existing NC).

### 1.18 The open-time list's conditions; IsEqual (2026-12-11; decoded, not ported)
- **FUN_1800d3640's fields (item 6)**: the dialog's op is at dlg +0x20f0 (the op id passed to FUN_1800d3ca0 / FUN_1800d0940, mm l.148404-148417), so
  dlg +0x2178 = op +0x88 = record +0xf0, the op's TP entry count (the save writes it for a parent: narc + children, mcam_saveops.c; fbm-list "entries");
  dlg +0x32c0 = op +0x11d0 = Setup 635 "Automatic initial hole detection" (1.2 / cui_fbmdlg.c FB table); dlg +0x43e8 = op +0x22f8 = the Wizard Holes
  flag (cui_fbmdlg.c wizard()); dlg +0x21e0 = op +0xf0 = record +0x158, the edit count. So at open: a parent with entries -> FUN_1800d3ca0 (the
  regeneration's load with the stored record: the +0x9c50 list); none + 635 on -> the detection FUN_1800d0940; none + 635 off + not wizard -> nothing;
  wizard -> count 0: FUN_1800d4780 (detection), else FUN_1800d3ca0. A new FBM op (no entries) with the default record therefore gets the detection at
  open when 635 is checked - ours detects only on the Detect button (NOT PORTED, cui_fbmdlg.c). Still NOT DECODED: param_6 of FUN_1800aa090 (l.148851);
  NOT PORTED: the dry-run regeneration at open (fbm_op_make appends tools to F: it needs a copy of the tool list and the arcs' tool field +0xc8 mapped to
  the stored tools before the OK's comparison with the TP 0x27 records) and the OK writing the open-time ops with the op dirty.
- **IsEqual (item 10; mastercam.dll exports, objdump 2026-12-11)**: ?IsEqual@P3D@@ @180430170: same object -> true; tol <= 0 -> tol = this +0x20 (the
  point's own tolerance); true iff |dx| < tol and |dy| < tol and |dz| < tol (x / y / z at +0x08 / +0x10 / +0x18, mask 0x7fff.. at 0x1805b08b0 = fabs).
  ?IsEqual@Matrix33@@ @1804296d0: same object -> true; tol <= 0 -> tol = FUN_1804295a0 = the least of the rows' tolerances (+0x28 / +0x58 / +0x88);
  the rows (P3D at +0x08 / +0x38 / +0x68) each P3D::IsEqual(tol), and byte +0xc8 equal (Matrix33() sets it 0, @180427905; its meaning NOT DECODED).
  Every P3D ctor (@18042f740 (x, y, z), @18042f780 (double *)) sets +0x20 = 2e-07 (0x3e8ad7f29abcaf48) and +0x28 = 0; Matrix33() = identity rows of
  P3D(..) + a fourth P3D at +0x98. So SearchPlanePtr's IsEqual(.., 0.0) compares element by element to 2e-07 unless a SetTol changed the rows':
  ?SetTol@Matrix33@@ @18042aa30 has 5 callers in mastercam.dll - AddMCView (@18031dfed), one at 1803fa306 (Ghidra's nearest named function
  PlaneID::Serialize; not checked), Matrix33::FindView (@180428d98), Matrix33::Serialize (@18042d283 / @18042d2dd); ?SetTol@P3D@@ none. Which
  tolerance a part's plane matrix carries after those: NOT DECODED. Still open: plane +0x120, the PlaneID +0x28 / +0x2c of ours, AssignViewNoToArc.

### 1.19 Every drill op made here posts from its NCI section; zero-length moves (2026-12-12, user decision SP-1)
- core_ui post_ops (cui_ops.c NCI_POSTED): the CamOps with op_index and an FbmOp or type CAM_DRILL (Drill, Auto Drill's drills; Start Hole would be the
  same type) go through nciw_view (nci_write.c bnci_drill port: the cycle's F = op +0x310 = record 0x378; the rapid after the last 80 only with clearance
  on + op +0x2b1 or "up", l.1090-1096). The other ops post from their moves as before. Refused as a whole when nciw_view refuses ("Not posted: operation
  N (...): ..."). Consequence seen on regenerated user parts: the program's "(MATERIAL - ...)" line now appears (the drill section's 1020 record), as in
  Mastercam's stored post (test-cube-10mm regenerated = Mastercam's stored NC, 0 lines different; was 13).
- nc_post.c camop_events: a line / rapid of the moves is not written when it ends within the system tolerance (mc_systol_units(IsMetric()).tol) of the
  last point written, unless it starts a section (Move.sof), carries a cutter-compensation code, is an engine XY arc, or the op is Point (op 19) - the
  rule of ct_lin_mill @1808c9eb0 as nciw_section ports it (nci_write.c l.1403-1421). Before, the zero-length move after a plunge was posted as a feed-only
  block ("G1 Z0. F1000." / "F3060." / "Y75." against the export's "Y75. F3060."). Same motion.
- Check: tools/tests/sess_post_test.sh 0 of 10 (fbm x 4, point, manual, drill, autodrill, contour, xform); red with CAM_DRILL off (drill / autodrill:
  "G0" after G80) and before the nc_post change (contour / xform: "F3060."). User parts (copies, 2026-12-12, master 38929ec9 vs this branch): cam_cli post
  and the app's post of each part as stored: 0 lines different (19 parts, buckle1 without ops); the app's post after regenerating every op: only drill F (plunge -> op feed),
  the bare G0 after G80, the material comment, feed-only blocks merged into the next move and an F word restated after a drill.
- Save fix found by the suite (4a766849): a drill point's TP record took the sketch circle under a hole picked on a solid as its source, with that circle's Z
  (TP +0xa8 = 0 where the hole is at 10): the NCI's incremental depth then drilled to Z0. (drill_pick_solid). An entity is the source only at the point's Z now.
- Final suite (vs hfbm_fin3.w8Qo): op 218/1070 (140 NC with zero-length feed blocks merged; 24 drill NC without the bare G0; 52 dumps / projects whose
  drill plunge field is the tool's plunge 1000, not min(feed, plunge) - drill-feed e523f1e3; area_tool_recalc as before), misc 12/188 (Backplot / Verify
  of ops made here: fewer motions, the zero-length ones), solid 2/471 (as before). Not blessed.

## 2. Probing (op 150)
Surveyed 2026-11-19 (branch probe-survey): **formats/probe.md** - component map (mcprobe.dll + Renishaw Productivity+ 2.1.0.26 COM
DLLs), part / data file formats, data flow op -> NCI -> MP post (PRB_PST) -> Renishaw post -> NC, the stored ops (the "12" = 6 ops of
Probing Example 2_MM counted twice; with Probing Example 1_MM 11 distinct ops, Mastercam sample parts), oracle strategy, phased plan and
the user questions (encrypted .RenPP post rules = Q1). User decision PRB-1 (user_decisions.md).

## 3. Stock Model
Toolpaths > Stock Model = mcmill stock_model_dialog (layout.txt 53842 / 53915 / 53992). The stock model computation is probably the
verify engine (mcverify / the Simulator); not surveyed yet. No stored Stock Model op in the scans.
