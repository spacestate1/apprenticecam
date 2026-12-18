# Solids > Model Prep (Mastercam 2017, mcgeomsld.dll)

Decoded 2026-12-03 (branch model-prep) from Ghidra dumps of mcgeomsld.dll (project ~/mastercam-re/ghidra_sld, image base
0x180000000; dumps in ~/mastercam-re/work/modelprep/: mp_d2..mp_d6.c, r_apps.c 0x1801da000-0x1801f9800, r_blend.c
0x1800fa000-0x18010a000, r_misc.c 0x180157000-0x180165000, callers2.txt, mem.txt), the BAML panels
(~/mastercam-re/work/occt/plan/baml/solids*managerview.txt) and mcgeomsldres strings (exports/mcgeomsldres_strings.tsv; "sld N").
Port: viewer/sld_modelprep.cpp (kernel on OCCT), viewer/core_ui/cui_modelprep.c (commands), viewer-qt mainwindow.cpp (ribbon).

## 1. The common flow: Model Prep edits only bricks, and its result is a brick

- **No history op.** The 2017 op factory FUN_180267440 knows op types 0..0x1f only; none is a Model Prep type. A Model Prep edit
  changes the body of the solid's Body op and nothing else.
- **Brick = op 0 a SldBodyOp (type 0xe), then only toolpath ops (SldToolPOp 0x18).**
- **FUN_1801ec350 (pre-check, called at the selection of every editing app):** FUN_1800691b0 with mustBeBrick; a solid with history
  gets dialog 1428 "Solids history detected" (buttons 184 "Remove history", 179 "Keep history and exit"; text "The selected Solid body
  contains Operations in the Solids history tree, making it invalid for this function. Would you like to remove Solid body history and
  continue? Undo will restore Solid body history but will remove all Model Prep changes."). "Remove history" calls
  sld_remove_history_trace 0x1800fa830 -> FUN_1800fa860 (sec. 2). Callers (callers2.txt): FUN_1801f2ca0 (Remove Fillets / Modify Fillet
  selection), FUN_180100230 (Modify Feature), FUN_1801eb0e0, FUN_1801ec630, FUN_1801e0570, FUN_1801e0050 (Push/Pull / Move apps),
  FUN_1801f60e0 (Split Face), FUN_180261180 (Optimize), FUN_180295e70 (Repair Small Faces).
- **FUN_1800691b0 (eligibility; args body, ent, ops, op0, caption, mustBeBrick, skipType):** not rolled back (ent+0x70 bit 4) and
  selectable; mustBeBrick: op0 type 0xe, else sld 661 "Not an imported solid body."; body type solid 0x15e1 (or, without mustBeBrick, a
  Thicken op), else sld 342 "Operation can not be performed on sheet body solids."; every op active (+0x14 >= count) and not dirty /
  invalid / suppressed (+9 / +0xa / +0xc / +0x10), else sld 231 "Solid contains dirty, invalid, or suppressed operations.". Also called
  by sld_detect_fillet / sld_detect_hole (Find Features).
- **FUN_1801ec0a0 (commit after the kernel edit):** FUN_1800691b0 with mustBeBrick = 1; FUN_180069020 renames the body (every edge kind
  0, every face kind 0x34, FUN_180050bb0); FUN_1802656b0 sets the Body op's n1 list; the old body copy is deleted and the new one stored
  (FUN_18026fa70 -> op+400); FUN_18026c590 sets dirty; the toolpath ops are re-checked through PK_BB events (FUN_1801fd1e0 /
  FUN_1801fe5a0 / FUN_1801fc1a0: 0x138a / 0x138c delete / modify); sld_regen_solid. Callers: Modify Fillet FUN_1800fc8c0, Modify Feature
  FUN_1800ff360, Remove Fillets FUN_180101160, Push/Pull FUN_1801e4960, Move FUN_1801edf00, Split Face FUN_1801f5360, Simplify
  FUN_1801f9150, Optimize FUN_18025f2e0, Repair Small Faces FUN_180294570. Not called by Remove Faces (new solids), Hole Axis
  (wireframe), the Color group (attributes), Disassemble / Position.
- So a saved Model Prep result is the same brick an import makes: one SldBodyOp with the edge records kind 0 and face records 0x34
  and the body XT copy (formats/solid_import_save.md) - exactly what ocs_brick_from_brep / cui_sldsave.c add_imported write.

## 2. Remove History (sld_remove_history_task 0x1800faf80)

- Prompts sld 808 "Select the solid(s) that are to have their history removed." / 809 "Press Enter to remove the history from selected
  solids. Press Escape to exit."; sld_remove_history_array 0x1800fa750 loops FUN_1800fa860 over the picks.
- FUN_1800fa860: toolpaths affected -> yes / no box sld 983 "Some toolpaths will require geometry re-selection\nWould you like to proceed
  with the history removal?" titled 982 "Remove solid history"; PK_ENTITY_copy_2 with tracking; sld_convert_tags_to_mc_ents (the brick
  via the import path); attributes / description copied; idnSwap keeps the old idn; FUN_1801fe830 moves the toolpath ops; the old
  solid is deleted; face / edge ids remapped by PK_ENTITY_ask_identifier / PK_PART_find_entity_by_ident.

## 3. The commands

| command (button id, FT, entry) | app / panel | flow and kernel calls | commit |
|---|---|---|---|
| Push/Pull (53614, sldPushPullOffset 0x1801f7f60) | app ctor FUN_1801e38e0 (vtable 0x1802fe650), run loop FUN_1801e0810 (slots 6 / 7 / 8); panel solidspushpullmanagerview: Maintain fillet radius, Snap to AutoCursor, Repair faces, Revert model; Advanced: Grow (Automatically / moving / non-moving / do not grow), Step (None / All boundary edges / If cannot extend or merge / Pierce) | apply FUN_1801e4f40: PK_FACE_change(nfaces, faces, changes), tol 1e-8; change 0x562d = offset by distance / 1000 (metric) or / 39.37007874015748 (inch); optional 0x5631 radius change (app+0x354 Maintain fillet radius); step tokens from app+0x35c (0 / 1 / 2 / 3 -> 0x5726 / 0x5728 / 0x5729 / 0x5727); grow tokens 0x5e39..0x5e3c from app+0x358 (0x5e38 in a fillet case); app+0x355 -> 0x5f28 / 0x5f29; fillet faces flagged in the selection first removed by FUN_1800fdf00; failure -> FUN_18004f490 message. Defaults (ctor: app+0x354 = DAT_1803baca8, +0x35c = DAT_1803bacb0; mem.txt): +0x354 1 (maintain fillet), +0x355 1, +0x358 3, +0x35c 1 | FUN_1801e4960 -> FUN_1801ec0a0 |
| Move (53615, sldPushPullMove 0x1801f76e0) | app FUN_1801ed4e0 (vtable 0x1802fee08); panel solidsmovemanagerview: Move / Copy, the Push/Pull options; gnomon prompts sld 944 / 952 / 966 / 969-980 | apply FUN_1801ee470: PK_FACE_change with a PK_TRANSF (FUN_1801ef320); Copy: PK_BODY_boolean_2 (FUN_1801eeb90) | FUN_1801edf00 -> FUN_1801ec0a0 |
| Split Solid Faces (53616, sldSplitFace 0x1801a4460) | app FUN_1801f3d90 (vtable 0x1802ff3a0); prompts sld 961-965 | PK_FACE_make_sheet_bodies, PK_CURVE_project, PK_FACE_split_at_param (FUN_1801f4770..0x1801f6340) | FUN_1801f5360 -> FUN_1801ec0a0 |
| Modify Feature (53617, sld_modify_feature 0x180100350) | panel solidsmodifysolidfeaturemanagerview (Create body / Remove / Remove and create body) | remove FUN_1800ffb70: PK_FACE_delete_2 with options {2, 0x5f0a, 0x46a4, 0x102, 0x5f29}, retried with 0x46a1; solid pieces united by PK_BODY_boolean_2 (0x3e1e); failure sld 812 "Could not complete removal" / 811 "Remove Feature" | FUN_1800ff360 -> FUN_1801ec0a0 |
| Modify Fillet (53618, sld_modify_blend 0x1800fe090) | prompt sld 824 | FUN_1800fc8c0 -> FUN_1800fd270: PK_FACE_change with a radius | FUN_1800fc8c0 -> FUN_1801ec0a0 |
| Remove Faces (53619, sld_do_face_removal 0x1801dcc30) | app SolidsRemoveFacesApp (ctor FUN_1801dacf0, vtable 0x1802fd068), prompt sld 446 "Select faces to remove"; panel solidsremovefacesmanagerview: Original solid Keep / Blank / Delete, Create curves on open edges, Preview | apply FUN_1801dbab0 -> FUN_1801dbd30 -> FUN_18002ff10: the faces must be on one body (PK_FACE_ask_body); a solid with ops other than toolpaths -> dialog FUN_180182930 (Cancel ends the command); FUN_18002fc40: PK_ENTITY_copy_2 (tracking 0x138c / 0x138a), PK_BODY_set_type(copy, 0x15e2 sheet) when 0x15e1; PK_FACE_delete_from_sheet -> sheet bodies, each a new solid by sld_import_add_mc; description = the solid's, else sld 784 "solid "; toolpath faces moved FUN_1801fe830; Original solid option (*param_4 1 / 2) -> delete_ent with put_special_undo | none (new solids) |
| Remove Fillets (53620, sld_remove_blend 0x1801016b0) | panel ISolidsRemoveSolidFilletsManager (solidsremovesolidfilletsmanagerview: Cap ends of fillets being removed); prompt sld 820 | blend identification PK_FACE_identify_blends (FUN_1801f2aa0 / FUN_1801f2ca0, tokens 0x56e0 / 0x56e3); apply FUN_180101160 -> FUN_1800fdf00 = PK_FACE_delete_blends(n, faces); a fillet that fails: sld 341 "The highlighted fillet could not be removed. Continue?" | FUN_180101160 -> FUN_1801ec0a0 |
| Remove History (53621, sld_remove_history_task 0x1800faf80) | sec. 2 | | the new brick |
| Simplify Solid (53622 / 53623, sld_simplify 0x1801097a0) | SolidsSimplifyApp ctor 0x1801f8960 (vtable 0x1802ff8c8; Ghidra names it _Order_node_base); prompt sld 832; title 833 | FUN_1801f98a0: PK_BODY_simplify_geom(body, 1, ...) or PK_FACE_simplify_geom(faces, {1, 1}) -> sld 834 "Number of simplifications made = "; FUN_1801f9bf0: PK_TOPOL_delete_redundant_2({1, 0x5f17, 0x5f20}); removed = (faces + edges before) - (faces + edges after) -> sld 835 " redundant faces/edges removed", shown by FUN_1801f9680 (get_event loop: Enter keeps, Escape drops); nothing -> sld 892 "No potential simplifications were found." | FUN_1801f9150 -> FUN_1801ec0a0 |
| Optimize (53624, SldOptimize 0x1802609c0) | ctor 0x18025f000 (Ghidra: _Order_node_base); title sld 884 | FUN_18025fab0: PSB_TOPOL_optimise | FUN_18025f2e0 -> FUN_1801ec0a0 |
| Repair Small Faces (53625, SldRepairSmallFaces 0x1802934a0) | panel solidsrepairsmallfacesmanagerview (tolerances, sld 2067-2072) | PSB_BODY_remove_small_entity (FUN_180294a10) | FUN_180294570 -> FUN_1801ec0a0 |
| Find Features (53626, sld_do_feature_detect 0x1801cfc50) | panel ISolidsFindFeaturesManager; title 893 | sld_detect_fillet 0x180067b00 / sld_detect_hole 0x180068260 on a copy (both FUN_1800691b0) | (creates ops / removes features) |
| Hole Axis (53613, sld_do_hole_axis 0x180107a60) | DetectSolidHoleFeatures 0x180103760, SDetectSelectHoleAxis 0x180104e20; panel ISolidsHoleAxisManager (solidsholeaxismanagerview); prompts sld 253 / 254; title 886 | sec. 4 | none (wireframe) |
| Disassemble (53627, sld_do_solid_disassemble 0x180164640) | app 0x1802e8880 (slots 0x180157e30..0x180160020); title 902 | PK_TOPOL_find_box, PK_BODY_transform_2 | NOT DECODED further |
| Position (53628, sld_do_solid_position 0x1801597c0) | app 0x1802e82d0 | as Disassemble | NOT DECODED further |
| Colors: Clear All / Change Face / Clear Feature / Set Feature | sld_pick_and_clear_all_color 0x1800d19a0, SldChangeFaceColor 0x1801085b0 (panel ISolidsChangeFaceColorManager, prompts sld 793 / 794), sld_pick_and_clear_operation_color 0x1800d1b50, sld_pick_and_set_operation_color 0x1800d1d10 | SldSetFaceColor 0x18009bf10 / SldGetFaceColor 0x18009bd00 / SldClearFaceColor 0x18009bcc0 (face attributes); mc_op_setOpColor 0x18002d320 | attributes, no commit |

## 4. Hole Axis (DetectSolidHoleFeatures 0x180103760)

- Hole detection FUN_180104cd0(face): sdetect_test_face_cyl(face, 1, cyl) (a cylinder face); FUN_180066b70(face) = split (less than a
  full turn) -> record byte +4; a split hole is taken only when Allow split holes (DAT_1803bab48) is on; FUN_180104880 fills the record;
  FUN_1801041e0 further checks (NOT DECODED).
- Record (0x58 bytes, FUN_180104880): +0 face tag, +4 split, +8 radius x 1000 / 39.37007874015748 (part units), +0x10 the cylinder axis
  (unit), +0x28 a = the extreme of the face along -axis (PK_FACE_find_extreme) projected on the axis, +0x40 b = the extreme along +axis
  projected; both in part units.
- Wireframe FUN_180107310(holes, settings, final): bottom = a - dir * settings[1] (Extend bottom), top = b + dir * settings[0] (Extend
  top); axis line (type 2) bottom -> top when +0x10 (Axis lines; the preview passes final = 0 and always draws it); a point (type 1) at top
  when +0x12 and (+0x13 or +0x15), at bottom when +0x12 and (+0x14 or +0x15); full circles (type 4) of the hole's radius in the view of
  the axis (make_view_k / find_view_m, an existing view with that Z first) at top when +0x16 and (+0x17 or +0x19), at bottom when +0x16
  and (+0x18 or +0x19); everything with the main colour / level / attributes (store_ent).
- Session defaults (mcgeomsld .data, mem.txt): DAT_1803bab48 = 1 (Allow split holes); DAT_1803bab50 extend top 0.0, +8 extend bottom
  0.0, +0x10 axis 1, +0x11 1 (Join coaxial), +0x12 points 1, +0x13 top 1, +0x14 0, +0x15 0, +0x16 circles 1, +0x17 top 1, +0x18 0, +0x19 0.
- No FUN_1801ec350 call: Hole Axis works on any solid (history kept).

## 5. Port status (2026-12-03)

| command | here | OCCT | notes |
|---|---|---|---|
| Push/Pull | PORTED (cui_modelprep.c MP_PUSH) | BRepOffset_MakeOffset, skin mode, intersection join, SetOffsetOnFace per picked face | distance by ask_real / mpset:dist (MP-1); Maintain fillet radius (0x5631), grow / step / repair tokens NOT PORTED (MP-4) |
| Move | PORTED for translations of planar faces (MP_MOVE) | the same offset by v . n | rotations, non-planar faces, Copy mode NOT PORTED (refused); vector by mpset:vec (MP-1) |
| Remove Fillets | PORTED (MP_RMFIL) | BRepAlgoAPI_Defeaturing | PK_FACE_identify_blends not ported: any picked face is removed (MP-6); Cap ends NOT PORTED |
| Remove Faces | PORTED (MP_RMFACE, mpk_delete_faces_sheet: the remaining faces grouped by shared edges, one shell each; 2026-12-04 sld-next: MP-8 resolved - the XT writer writes sheet bodies, occt_xt.md 12, so the sheets save and reopen) | | Blank, Create curves on open edges NOT PORTED; FUN_18002ff10's own history dialog (FUN_180182930) NOT DECODED; default Original solid = Keep (MP-5) |
| Simplify Solid | PORTED for PK_TOPOL_delete_redundant_2 (MP_SIMPL) | ShapeUpgrade_UnifySameDomain | PK_BODY_simplify_geom: spline faces OCCT's ShapeAnalysis_CanonicalRecognition finds analytic are counted and reported NOT PORTED; result committed without the Enter / Escape confirmation (MP-1) |
| Hole Axis | PORTED (MP_HOLE) | cylinder faces, internal (outward normal towards the axis); faces on one axis with one radius are one hole (ours) | Join coaxial, live-axis reversal, Ctrl-click same diameter NOT PORTED; the axis direction is the cylinder surface's (Parasolid's for a part solid read from its XT; ASSUMED equal to sdetect_test_face_cyl's) |
| Remove History | PORTED (MP_RMHIST; also dialog 1428 from every editing command) | the body's shape -> brick | solids with toolpaths refused (MP-3) |
| Modify Feature, Modify Fillet, Split Solid Faces, Find Features, Optimize, Repair Small Faces, Disassemble, Position, Colors | NOT PORTED (greyed) | | decoded above to the kernel call |

Saved result: the solid is kept as an imported-style brick (Solid.brep), written by the part save as one SldBodyOp (records kind 0 / 0x34,
the XT copy; cui_sldsave.c add_imported); the solid it replaces is deleted in the same undo step (MP-2: Mastercam keeps the entity).

## 6. Tests (2026-12-03)

- viewer/mp_kernel_test (make -C viewer mp_kernel_test): the kernel on closed-form shapes - push / pull a box face (75000 / 35000),
  Move dz 2 (60000), an in-plane move refused, a hole wall offset (r 5 -> 6: 50000 - 360 pi), the hole face healed (50000), hole
  detection (r 5, length 10, not split; a boss is not a hole), fillets removed (50000, 6 faces), Remove Faces' sheet (5 faces, no
  solid), Simplify of two fused boxes (6 faces, removed = before - after), nothing to simplify on a box, the face at a point. All ok.
- Solid suite scenes mp_* (tools/tests/solid_scenes.txt): session bodies through dialog 1428 (Remove history / Keep history and exit),
  Push/Pull + save .mcam + reopen (one Body op, volume kept), undo / redo, Move, a hole wall, Remove Fillets + save / reopen, Remove
  Faces (refused, MP-8), Simplify (nothing found), Hole Axis (script and ribbon, extend / both circles, undo), Remove History (ribbon,
  undo restores the history), part solids: test-cube-10mm Push/Pull and Remove History + save .mcx-9 + reopen (617.588499 /
  557.588499 kept, one Body op), NAKTO-BRAKE-BRACKET Remove History of both solids + save / reopen (volumes / faces / edges as the
  stored XT: 7217.906570 16 / 42, 1215.010959 4 / 6), BRACKET4 (toolpaths: refused, MP-3), test-cube's hole (r 1.5, axis +Z: top =
  the opening at z 0), a click pick in the graphics (mp_click_push, MCAMUI_EVENTS).
- No corpus oracle with Model Prep history exists: Model Prep writes no op type of its own, so a Mastercam part edited by it is an
  ordinary brick. The oracle used is the stored XT (volume / faces / edges before = after a Remove History + save + reopen).

## 7. sld-next (2026-12-04)
- MP-8 resolved: Remove Faces runs (the sheets are written as XT sheet bodies, occt_xt.md 12). Scene mp_rmface now makes the sheet and saves /
  reopens it (5 faces, area kept).
- Fix: a session body already taken by Remove Faces / Hole Axis kept only the last pick (mp_pick_world / mp_pick_ray took the body again on every
  pick, emptying the face list); now a taken body keeps its picks (scene thk_rmf picks 5 faces of an extrude).
- Solids > Create > From Surfaces (MP_STITCH, formats/solid_from_surfaces.md) and Solids > Modify > Thicken (MP_THICK, solid_thicken.md 4) run
  in this module's command frame.
- Split Solid Faces, Find Features / Modify Feature / Modify Fillet, Optimize / Repair Small Faces, Disassemble / Position, the Colors: still NOT
  PORTED (decoded to the kernel call in section 3; no further decode this run). MP-1..MP-7 unchanged.


## 8. mp-next (2026-12-05): the rest of Model Prep

Code: kernel viewer/sld_mpedit.cpp (+ sld_mpedit.h, test viewer/mpe_kernel_test.cpp), UI viewer/core_ui/cui_mpedit.c; the commands run in
cui_modelprep.c's frame (mp_start / picks / dialog 1428 / mp_ok -> mp_replace = FUN_1801ec0a0) through hook lines (MP_EXT0 and up, core_ui.h).

### 8.1 Split Solid Faces (53616, sldSplitFace 0x1801a4460)

- App SolidsSplitFaceApp (ctor FUN_1801f3d90, vtable 0x1802ff3a0; slots 6 FUN_1801f4660 start, 7 FUN_1801f4460 run loop, 8 FUN_1801f4400
  end). Start: sld_solids_ok, "Faces" selection button on, panel ISolidsSplitManager (FUN_1801f50c0; solidssplitmanagerview.baml; title
  0x3c1 = sld 961 "Split Solid Face").
- Panel (app+0x2e0..): Type (+0x2e0: 0 Wireframe, 1 Flowlines), Project using construction plane (+0x2e4), Extend to edge (+0x2e5),
  Flowlines U / V / Both (+0x2e8: 0 / 1 / 2). Copied in the ctor from DAT_1803e9320 / DAT_1803e9328, which are .bss and never written
  (RefsTo 2026-12-05: reads only - the ctor and the static copy at FUN_180004570+0x330 into 0x1803e9458): every run starts at 0 =
  Wireframe, off, off, U. Buttons Reselect face / Reselect position (events 0x6b / 0x6c). Key N (0x4e) in Flowlines with a face cycles
  U -> V -> Both -> U (FUN_1801f5a40).
- Prompts (FUN_1801f6270): Wireframe sld 962 "Select geometry and face to split\nUse dialog to modify split face settings"; Flowlines
  without a face 964 "Select face to be split", with a face 963 "Select position on face where split is to occur", with a position 965 "Use
  dialog to modify split face settings".
- Picks (run loop FUN_1801f4460): event 0x2000 a face (FUN_1801f5d40 -> FUN_1801f60e0: PK_FACE_ask_body, FUN_1801ec350 pre-check =
  dialog 1428, the face replaces app+0x208); event 2 / 0x10 a wireframe curve / several (FUN_1801f4110 / FUN_1801f41e0: toggled in
  app+0x218); event 0x4000 a solid edge (FUN_1801f5ba0: ps_edge_to_mc_curve_struct + ClosetStore = a temporary curve; Shift: the tangent
  chain, sld_add_tangent_edge_sel); event 1 a click (FUN_1801f5b10 -> FUN_1801f6340: sld_select at the cursor; a hit on the face (psHit type
  4) or on one of its edges (type 2) -> FUN_1801f5610 PK_TOPOL_range_vector (the nearest point) -> PK_SURF_parameterise_vector -> (u, v) at
  app+0x2d0 / 0x2d8); event 0x100 mouse move: the same as a live preview.
- Apply (FUN_1801f5360): needs (Flowlines) a face and a position or (Wireframe) a face and at least one curve, else does nothing.
  Flowlines FUN_1801f4c40: PK_FACE_split_at_param(face, u, 0x5636) for U / Both, (face, v, 0x5637) for V; Both then splits the face and every
  new piece at v. Wireframe FUN_1801f4890: ps_curve_to_ps_curve of each curve, PK_CURVE_ask_interval, PK_CURVE_project(curves, intervals,
  the face, options: tolerance 1e-6, direction = the active plane's Z row (FUN_1801f5fa0) + bidirectional when Project using construction
  plane, tokens 0x623e / 0x6237 (else 0x6240 / 0x6234), Extend to edge 0x62fd (else 0x62fc), the others fixed); no projected curve =
  failure. Errors through FUN_18004f490(1, err, 0xc9). Commit FUN_1801ec0a0 (the brick's body). Panel events (FUN_1801f5750): 0x67 OK
  (apply, end), 0x69 Apply (apply, continue), 0x68 Cancel. Enter (key 0xd) applies (FUN_1801f5a40; whether it also ends depends on an event
  field +0x150 NOT DECODED - here Enter = OK).
- Port (cui_mpedit.c MP_SPLIT, sld_mpedit.cpp mpe_split_param / mpe_split_curves): Flowlines - the nearest point of the face
  (BRepExtrema), its (u, v) (ShapeAnalysis_Surface::ValueOfUV), the iso line(s) as edges on the surface, BRepAlgoAPI_Splitter; Wireframe -
  lines / arcs (OcsSeg) projected by BRepProj_Projection along the cplane Z (both ways) or BRepOffsetAPI_NormalProjection (normal), then the
  splitter. The result must be one valid solid, same volume, more faces. NOT PORTED (refused with a message): Extend to edge, spline
  curves, solid edges as curves (event 0x4000), curves that do not divide the face (what Parasolid's imprint leaves then is not decoded),
  Apply-and-continue (no panel: MP-1), the live preview. (u, v) are OCCT's surface parameters - Parasolid's for planes / cylinders read
  from XT, OCCT's own frame on a session body (MP-9).

### 8.2 Modify Fillet (53618, sld_modify_blend 0x1800fe090; r_blend.c 2742-3100)

- Panel SolidsModifySolidFilletsManagerDialog (ctor FUN_1801addb0, title sld 889 "Modify Solid Fillets"): Radius; Advanced "Automatically
  preview results" + Preview. Session values DAT_1803e9428 <- 0x1803bab38 by the static initializer 0x180004830: radius 0.5, preview on; OK
  stores them back (FUN_1801ae5d0). While the list is empty the loop sets the radius to 0 and greys it; the first pick sets it to the
  picked fillet's radius (x 1000 metric / x 39.37007874015748 inch, FUN_1801ae660).
- Prompt sld 824 "Select fillets to modify: \n- Click or Shift-click to select tangent fillet faces\n- Ctrl-click to select all fillet faces
  with a matching radius"; faces only (mask 0x2a08). A pick -> FUN_1801f2ca0(p7 = 1): the first pick FUN_1801ec350 (dialog 1428); another
  body -> sld 817 "All fillets must be from the same solid" (caption 816 "Modify Fillet"); click = PK_FACE_identify_blends(face, 0x56e3,
  {.. 0x56cc ..}) the tangent blend chain (a non-planar face with no blend: the face itself); Ctrl = every blend of the body with the picked
  radius (FUN_1801f2aa0, 0x56ce); all candidates already listed -> removed, else added.
- Apply (OK 0x67 + leave, Apply 0x69 + stay, Enter): FUN_1800fc8c0 -> FUN_1800fc730: radius >= tol_exref -> FUN_1800fd270 PK_FACE_change
  (change 0x5631 = blend radius, radius / 1000 or / 39.37...); radius < tol -> FUN_1800fdf00 PK_FACE_delete_blends (no cap) = remove; a PK
  error -> sld 201 and the radius back to the old one; success -> FUN_1801ec0a0; the list cleared, radius 0. (A failing local check rolls
  back but returns success: the unchanged body is committed - as coded.)
- Port (MP_MODFIL; sld_mpedit.cpp mpe_fillet_radius / mpe_blend_radius): the picked faces (cylinder / torus; a plane -> sld 201); the radius
  from the first pick (cylinder radius / torus minor radius), mpset:mfrad=R; OCCT: the faces removed (Defeaturing) and the edges between
  their tangent supports re-filleted at R (MP-11); radius 0 = mpk_delete_faces_heal. mpe_kernel_test: box edge r 2 -> 3: 49806.858347
  (closed form 50000 - (9 - 9 pi / 4) 100), -> 1: 49978.539816, a two-fillet corner 2 -> 3 = the box filleted at 3 directly (49712.876019).

### 8.3 Modify Feature (53617, sld_modify_feature 0x180100350; r_blend.c 4128-4400)

- Panel SolidsModifySolidFeatureManagerDialog (ctor FUN_1801ac530): Operation 0 Create body / 1 Remove / 2 Remove and create body;
  DAT_1803e9408 (.bss 0 = Create body; stored back by FUN_1801acad0 at OK - session-sticky).
- Prompt sld 813 "Select feature to be modified or removed: \n- Click to select a single face\n- Double-click to select a feature\n-
  Ctrl-click to select all holes with a matching diameter"; a click toggles the face (FUN_1801eb0e0; the first face: FUN_1801ec350 dialog
  1428 whatever the option; another body -> sld 836 "All faces must be from the same solid body", caption 906 "Modify feature"); Ctrl
  FUN_1801ec900 (hole radius test FUN_1801ec810: sec. 9.2.6, ported); double click = the feature (FUN_1801eaac0 / FUN_1801ea8d0: sec. 9.2.7).
- Apply FUN_1800ff360 (OK 0x908, Apply 0x90a, Enter): 0 Create body FUN_1800ff070 (sld 838; PK_FACE_make_solid_bodies 0x46a3 / retry 0x46a1
  -> new import-style solids, the original untouched; failure sld 840 / caption 839); 1 Remove FUN_1800ffb70 (PK_FACE_delete_2 heal 0x46a4 /
  retry 0x46a1, solid pieces united back, sheets deleted; failure sld 812 "Could not complete removal" / caption 811 "Remove Feature";
  success FUN_1801ec0a0); 2 Remove and create body FUN_1800ff720 (sld 841; PK_FACE_remove_to_solid_bodies; failure sld 843 / caption 842;
  success new solids + FUN_1801ec0a0).
- Port (MP_MODFEAT): Remove = mpk_delete_faces_heal (as Remove Fillets) + the commit; mpset:mfopt=0/1/2 (session-sticky, default 0).
  Remove and create body and Create body: PORTED 2026-12-07 (branch mf-remove-create; MP-12 answered: OCCT stand-in, sec. 9.2.1-9.2.3):
  the original healed by the Remove path + committed as option 1 (toolpaths re-checked the same way), the feature bodies (Boolean
  differences of the healed body and the original) added as new import-style bricks at the main level / solid colour; Create body adds
  them only. Differences from Parasolid: MF-1..MF-6 (answered). Ctrl matching holes, the other-body message 836 and the set toggle:
  ported 2026-12-09 (sec. 9.2.6); the double-click feature pick: ported 2026-12-09 (sec. 9.2.7, MF-7).

### 8.4 Find Features, Optimize, Repair Small Faces (decoded, NOT PORTED - MP-15 / MP-13 / MP-14)

- Find Features (sld_do_feature_detect 0x1801cfc50, r_ff.c): panel (title sld 893) Create operations / Remove features, Create a single
  operation, Fillets / Holes, Include blind holes, Minimum / Maximum; session DAT_1803e97a0 <- 0x1803bac40: Fillets + Create operations, 0.0 /
  5.0 (the same numbers in inch and metric), blind on, single on; one visible solid is taken without a pick (FUN_1800bd290). Each solid is
  copied (sld_copy_solid), detected on the copy (toolpaths moved by tp_change_eptr, the original deleted). sld_detect_fillet 0x180067b00:
  FUN_1800691b0 (no brick needed), rolled back to op 1, fillet faces = cylinders (radius in [min, max] in metres, less than a full turn
  FUN_180066b70, the 180-degree test FUN_1800661a0), tori (minor radius), blend surfaces (both radii), then faces between two same-radius
  fillet neighbours; grouping FUN_1800607f0 NOT DECODED; Create operations = sld_fillet ops (version 0x1c); message caption sld 765, "%d" +
  sld 782 " fillet edges detected.". sld_detect_hole 0x180068260: recognition FUN_18005ff70 NOT DECODED.
- Optimize (SldOptimize 0x1802609c0): prompt sld 837 "Undo is unavailable for this function.\nSelect entire body or specific faces to
  optimize"; picks grouped per body, FUN_1801ec350 each; sld 907 "Optimizing selection"; FUN_18025fab0 PSB_TOPOL_optimise(body or faces,
  {5, 0x280b 1e-5, 0x2815 1e-5, 0x282b, 0x2820, 0x2850, 0x2878}) -> sld 904 "Number of optimizations made = " + n (panel title sld 884
  "Optimize solid") or sld 903 "No potential optimizations were found."; committed by FUN_1801ec0a0 whatever the answer.
- Repair Small Faces (SldRepairSmallFaces 0x1802934a0): prompt sld 916 "Select a solid body for small face removal" (one solid,
  FUN_1801ec350); panel title sld 996; values (DAT_1803e9a70, static initializer FUN_180006c20 -> FUN_180293af0): Small faces / Small edges /
  Spikes / Sliver faces / Gashes all on, tolerances 0.001 mm / 0.0001 in, Gashes aspect ratio 4.0; analysis in a rolled-back mark (sld 921),
  PSB_BODY_remove_small_entity (order Spikes, Small edges, Small faces, Sliver faces, {1, 1e-6}, Gashes; values / 1000 or / 39.37, the aspect
  ratio too); results list sld 925 / 927 / 984-994; repair sld 922, PK_REGION_make_solid for a sheet split in two, FUN_1801ec0a0.

### 8.5 Disassemble, Position, Colors (decoded in part, NOT PORTED - MP-17 / MP-16)

- Disassemble (sld_do_solid_disassemble 0x180164640, title sld 902): params DAT_1803bab80 (Move, Automatic placement, X+, spacing 25 mm / 1
  in when < 0, base level 1000, Increment level numbers on, Move wireframe on, the rest off, the active plane); per solid the largest planar
  face (area > 0.001) laid face down, X along its longest linear edge (or the longer box side), thickness = the Z extent; Automatic: the next
  solid moved along the direction by its half extent + spacing; XformBetweenXM per solid, levels named by the description or "Thickness = "
  (sld 2967). NOT DECODED: Sort by thickness packing (FUN_18015ec40 / FUN_18015fef0), the Ctrl+Shift mode (FUN_18015d840), P+1.
- Position (sld_do_solid_position 0x1801597c0): sld 4205 first mating face -> frame A = sld_get_face_view (planar faces); gnomon (sld 4206,
  4201-4204); sld 4207 second face -> frame B with rows 0 / 2 negated; sld 4208; XformBetweenXM(A -> B), Ctrl = copy. NOT DECODED: the gnomon,
  the derivative order of PK_SURF_eval_with_normal in sld_get_face_view.
- Colors: face colour = attribute "CNC/mcColor" (one int; SldSetFaceColor 0x18009bf10 -> FUN_180050a70) + the face's entinfo record +0x2c = 1,
  +0x2d = colour (the saved n1 record's b2c / b2d); op colour = McOperation +0x40 flag / +0x41 colour (FUN_180265a90 / FUN_180262fd0 /
  FUN_180263a50 - the SldOp x40 / x41 bytes); SldGetFaceColor 0x18009bd00 order: face attribute, the op of the face's first record, the solid's
  colour. Change Face (SldChangeFaceColor 0x1801085b0, title sld 896 "Modify Solid Face Color"): Set (default) / Remove with main_color,
  prompts sld 793 / 794; Clear All (sld 457 "Select solid body"; every op flag, record bytes and mcColor cleared); Set / Clear Feature (sld 845;
  a face's op or a History tree op; Set opens the colour dialog on solidColor). No brick requirement; no undo record found.
- The full decode notes (every address / string / default): sec. 9 (Find Features, Modify Feature, Modify Fillet) and sec. 10 (Optimize,
  Repair Small Faces, Disassemble, Position, Colors).

## 9. Decode notes 2026-12-05: Find Features, Modify Feature, Modify Fillet

(The Ghidra scratch dumps named below were session files; the addresses are mcgeomsld's.)

Sources: ~/mastercam-re/work/modelprep (r_blend.c, r_ff.c, r_apps.c, mp_d2.c, mp_d4.c), fresh Ghidra runs in
<scratch> (mb.txt = disasm 0x1800fe090-0x180100c00, ff070.txt,
ffdet.c, ffcrit.c, m2/m3 memory, r2/r3 refs), BAML ~/mastercam-re/work/occt/plan/baml/*.txt, strings exports/mcgeomsldres_strings.tsv ("sld N").
"pmark" = FUN_18004f970 (make a Parasolid mark) / FUN_18004f660 (roll back to it) / FUN_18004e410 (finish it). FUN_18004f490(1, err, 0xc9)
= the PK error check: non-zero error -> message (sld 201 "Error Processing Solid" as its default text) and returns non-zero.
Raw Parasolid tokens are given as numbers; their PK names are NOT DECODED here (no PK header available).

--------------------------------------------------------------------------------------------------------------------------------
### 9.1. Modify Fillet (53618, sld_modify_blend 0x1800fe090; r_blend.c 2742-3100)

#### Panel (SolidsModifySolidFilletsManagerDialog, ctor FUN_1801addb0 mp_d2.c 8152; resource 0x3a5 / 0x607; BAML
solidsmodifysolidfilletsmanagerview)
- Basic tab: "Radius" EvaluatorBox {Radius}, IsEnabled={EnableRadius}.
- Advanced tab: "Automatically preview results" CheckBox {Preview}; "Preview" Button (enabled by Preview).
- Panel struct read by FUN_1801ae3f0 (mp_d2.c 8266): +0 double radius (vm slot 0x28), +8 byte preview (vm slot 0x48).
  FUN_1801ae660 sets the radius (slot 0x30); FUN_1801ae3d0 enables / disables the radius (slot 0x40).
- Session values {radius, preview} at DAT_1803e9428: FUN_1801ae620(panel, &DAT_1803e9428) in the ctor (slot 0x30 radius, slot 0x50
  preview); initialised by the static initializer (0x180004830: 16 bytes copied from 0x1803bab38 = double 0.5, byte 1) -> defaults
  radius 0.5, Automatically preview ON; OK (FUN_1801ae5d0) stores the panel back (session-sticky). The radius shown at start is overridden by the loop: while the list is empty the radius is 0 and disabled
  (sld_modify_blend: `if (local_3000 < 1) { radius = 0; FUN_1801ae3d0(panel, 0); }` each event).
- Panel title / caption string: FUN_1801ae300 -> CreateInFunctionPnl with sld 0x379 = 889 "Modify Solid Fillets".

#### Flow
- sld_solids_ok(1) (else exit 3); ps_reset_all_hilights; set_clr_sel_bits(0,4,0,4,0x10000) (faces only);
  SetSolidSelectionFacesButtonChecked(1).
- Prompt sld 0x338 = 824 "Select fillets to modify: \n- Click or Shift-click to select tangent fillet faces\n- Ctrl-click to select all
  fillet faces with a matching radius". get_event(prompt, ev, mask 0x2a08, 0, 1, ...); HistDlg_enable(1).
- Face pick (event 0x2000) -> FUN_1801f2ca0(app, face, list, &radius_out, p5, p6 = 0, p7 = 1) (disasm mb.txt 0x1800fe453-0x1800fe492:
  p5 = (event dword [RBP+0x260] != 0) - the modifier flag; by prompt 824 that is Ctrl; the exact event field is NOT DECODED).
  FUN_1801f2ca0 (r_apps.c 18533):
  - p7 = 1: first pick -> FUN_1801ec350 (the brick pre-check, dialog 1428 "Solids history detected"); a later pick on another body ->
    message_box_ok(sld 0x331 = 817 "All fillets must be from the same solid", caption 0x330 = 816 "Modify Fillet") and nothing.
  - p5 = 0 (click / Shift-click): PK_FACE_identify_blends(1, {face}, 0x56e3, opts {6, 0x56cc, 0, 0, 0x2198, 1, tol 1e-6
    (0x3eb0c6f7a0b5ed8d), 1, 0x5e60, 0, 0, 0x5f0a, 0x62b6, 0x637f, 0x6389}) -> every blend face of the result's chains is a candidate;
    no blend found and the face is not planar (FUN_1801f2970: PK_PLANE_ask fails) and the list is not empty -> the face itself.
  - p5 != 0 (Ctrl): FUN_1801f2aa0 (r_apps.c 18412) gets the picked face's blend radius (identify_blends 0x56e0 on the face), then
    identify_blends over ALL faces of the body with option 0x56ce and the range (radius, radius) -> every blend with that radius.
  - Toggle: when every candidate is already in the list they are removed (unhighlighted); otherwise the missing ones are added and
    highlighted. When the current radius is <= 1e-8 it is set to the found blend radius (metres).
- After the pick: if the radius was 0 it becomes the picked blend's radius and the panel shows radius * 1000 (metric) or
  * 39.37007874015748 (inch) (FUN_1801ae660); FUN_1801ae3d0(panel, 1) enables the radius. With Automatically preview on and a
  non-empty earlier list and a picked radius different from the current one, FUN_1800fc730 is called (the preview path; the exact
  condition reads `bVar19 = preview && n_before > 0 && picked_r != cur_r; bVar19 = !bVar19; if (!bVar19) preview` - kept as decoded).
- Panel events (event 0x200, code at ev+0x158): 0x67 OK -> FUN_1800fc8c0 (apply + commit) and leave; 0x68 Cancel -> leave;
  0x69 Apply (OK + New) -> FUN_1800fc8c0 and stay; 0x6a Preview button -> preview; 0x6b and 0x8104 -> clear the list, unhighlight,
  radius 0; 0x6c (Automatically preview toggled) -> preview when on; 0x6d (radius edited) -> preview.
- Enter (event 8, key 0x0d) -> FUN_1800fc8c0; leaves when ev field local_2d68 != 0 (else stays). Event 0x800 (select_ent_univ
  fails = nothing under a click) -> FUN_1800fc8c0.
- On leave: rollback to the last pmark when not accepted; DestroyInFunctionPnl; HistDlg_enable(0).

#### Apply (FUN_1800fc8c0 r_blend.c 1458 -> FUN_1800fc730 r_blend.c 1394)
- radius >= tol (system tol_exref): PK_FACE_change on every listed face (FUN_1800fd270 r_blend.c 2024): one change per face,
  change type 0x5631 (blend radius) with the new radius = panel radius / 1000 (metric) or / 39.37007874015748 (inch) (Parasolid metres);
  the call is skipped (returns ok) when radius < 1e-8. Options: tolerance FUN_1800769a0(body) (initial 1e-8 = 0x3e45798ee2308c3a when
  that fails), {5, 0x56b9, ..., 0x4809}, the repair block {0xf, 1, 0x47a5, ...,0x5884, ..., 0x58cb, 0x5f0a, 0x5d20, 0x5e38, ..., 0x5ed8,
  0x5f00, 0x5f28, ..., 0x60f4, 25000, 0x6392}. Error -> FUN_18004f490 message (sld 201) and failure; the local check result != 0x53ca
  -> the problem edges highlighted, FUN_18004f490(2, check) message, rollback, (returns success: the rolled-back body is committed).
  On failure FUN_1800fc730 resets the panel radius to the original radius (orig_m * 1000 or * 39.37...).
- radius < tol (0): the fillets are REMOVED - FUN_1800fdf00 (PK_FACE_delete_blends(n, faces); nothing deleted or an error ->
  rollback + sld 201) - i.e. Modify Fillet with radius 0 = Remove Fillets (no cap option here: arg 0).
- Success -> FUN_1801ec0a0 (the Model Prep commit: the body becomes the brick's body, toolpath ops re-checked); the list and the
  highlights are cleared, a new pmark started, radius back to 0.

--------------------------------------------------------------------------------------------------------------------------------
### 9.2. Modify Feature (53617, sld_modify_feature 0x180100350; r_blend.c 4128-4400)

#### Panel (SolidsModifySolidFeatureManagerDialog, ctor FUN_1801ac530 mp_d2.c 8836; resource 0x3a5 / 0x606; BAML
solidsmodifysolidfeaturemanagerview)
- Basic tab, "Operation" Type radio {FeatureOption}: "Create body" / "Remove" / "Remove and create body". FUN_1801ac950 (slot 0x28)
  returns it: 0 = Create body, 1 = Remove, 2 = Remove and create body (FUN_1800ff360's switch, below).
- Initial value: FUN_1801acb10(panel, DAT_1803e9408) in the ctor; DAT_1803e9408 is read only there and written only by FUN_1801acad0
  (0x1801acae9; the panel storing its value back). Its image value is 0 (MemDump 0x1803e9400: all 00, bss) -> default = Create body;
  session-sticky afterwards.
- Panel caption: FUN_1801ac880 (string NOT DECODED here); title sld 888 "Modify Solid Feature" exists (id use not traced).

#### Flow
- sld_solids_ok(1); faces-only selection (set_clr_sel_bits 0x10000); FUN_18009b470(1) (NOT DECODED: a selection mode on).
- Prompt sld 0x32d = 813 "Select feature to be modified or removed: \n- Click to select a single face\n- Double-click to select a
  feature\n- Ctrl-click to select all holes with a matching diameter". get_event(prompt, ev, mask 0xab08, 0, 1, ...).
- Face pick (0x2000), the modifier dword ev[+0x210] (disasm mb.txt 0x1801006d4):
  - 0 (click): FUN_1801eb0e0(sel, face, list, single = 1, check = 1) (r_apps.c 12549; disasm mb.txt 0x1801006f8-0x180100714):
    with check = 1 and an empty list -> FUN_1801ec350 pre-check (dialog 1428) on the face's body, whatever the option (Keep history and
    exit ends the command: local_3288). A face of another body -> message_box_ok(sld 0x344 = 836 "All faces must be from
    the same solid body", caption 0x38a = 906 "Modify feature"). single = 1: the face toggled in the list (FUN_1801ebdc0).
  - != 0 (Ctrl): FUN_1801ec900 (r_apps.c 13718): FUN_1801ec810 gives the picked face's hole radius (sec. 9.2.6); every face
    of the body with FUN_1801ec810 true and |r - r0| < tol_exref goes through FUN_1801ebdc0 (sec. 9.2.6); then FUN_1801ec630 = the pre-check.
  - Double click (event 0x800 right after a 0x2000 on face F): FUN_1801eb0e0(F, single = 1) (undo the first click's toggle) then
    FUN_1801eb0e0(F, single = 0) = the whole feature: FUN_1801eaac0 / FUN_1801ea8d0 (feature recognition from the face) - sec. 9.2.7.
  - A history-tree pick (event 0x8000, code 0x2f) -> FUN_1801ec010: sld_add_all_color_sel(list, body, 1) (the faces of the picked
    operation) then the pre-check FUN_1801ec630.
- Panel events (0x200, code ev+0x158): 0x908 OK -> FUN_1800ff360 then leave; 0x909 Cancel -> leave; 0x90a Apply -> FUN_1800ff360,
  stay; 0x90b option changed -> when it goes from Create body (0) to Remove / Remove and create body, FUN_180100230 runs the brick
  pre-check FUN_1801ec350 on the listed faces' body (Keep history and exit -> leave); 0x8104 -> clear list + highlights.
- Enter (event 8, 0x0d) -> FUN_1800ff360; leaves when ev local_2fb8 != 0. Event 0x800 with nothing (select_ent_univ fails) ->
  FUN_1800ff360.

#### Apply (FUN_1800ff360 r_blend.c 3333), on the listed faces (all on one body):
- 0 Create body (FUN_1800ff070; disasm ff070.txt): status text sld 0x346 = 838 "Creating solid body from solid feature";
  PK_FACE_make_solid_bodies(n, faces, 0x46a3, 1, &nb, &bodies, &checks); on error rollback and again with 0x46a1. Each result body
  that is not the original, whose check != 0x46b7 and that is not a sheet (0x18003e5f0 = ps_body_is_sheet): PK_ENTITY_copy ->
  sld_convert_tags_to_mc_ents(1, &copy, 1.0, 1, 0, 0) (a new Mastercam solid, as an import = a brick); the result body deleted.
  Then FUN_180050b70(opfile+0x18). Success = the original is still a body AND at least one solid was added; otherwise rollback +
  message_box_ok(sld 0x348 = 840 "Could not complete body creation", caption 0x347 = 839 "Create body from feature").
  NO commit of the original (no FUN_1801ec0a0): the original solid is unchanged, no brick requirement.
- 1 Remove (FUN_1800ffb70 r_blend.c 3690): PK_FACE_delete_2(n, faces, {2, 0x5f0a, heal 0x46a4, 0x02 / 0x01 bytes = 0x0102, 0x5f29});
  error -> rollback, retry with heal 0x46a1 and the first byte 1. Tracking records 0x53ff: new bodies other than the original, split
  into solids (PK_BODY_ask_type 0x15e1) and others. Solids -> PK_BODY_boolean_2(original, solids, {0x11, function 0x3e1e (unite),
  ..., 0x5528, ...}). The others are deleted. Failure (PK error or the original no longer a body) -> rollback + message_box_ok(sld
  0x32c = 812 "Could not complete removal", caption 0x32b = 811 "Remove Feature"). Success -> sld_dirty, then FUN_1801ec0a0 (commit).
- 2 Remove and create body (FUN_1800ff720 r_blend.c 3540-3689): status sld 0x349 = 841 "Creating solid body from solid feature and
  removing feature"; PK_FACE_remove_to_solid_bodies(n, faces, 0x46a3 / retry 0x46a1) -> two body lists with checks: list A (bodies !=
  original, check != 0x46b7, not sheet) copied + sld_convert_tags_to_mc_ents as new solids; list B each: check 0x46b7 or a sheet ->
  deleted and the whole command fails, else copied + added as a new solid. Failure -> rollback + message_box_ok(sld 0x34b = 843 "Could
  not complete body creation or feature removal", caption 0x34a = 842 "Create body from feature and Remove feature"). Success ->
  sld_dirty + FUN_1801ec0a0 (commit of the original with the feature removed).

#### 9.2.1 Remove and create body, full decode (2026-12-07, branch mf-remove-create; objdump of mcgeomsld.dll 0x1800ff720-0x1800ffb6c,
scratch copy mf-remove-create/ff720.txt; r_blend.c 3540-3689 is Ghidra's text of the same function, which drops the PK call's outputs)
- Entry: param_1 = the face list (+8 tags, +0x10 count), param_2 = the pmark, param_3 (r14d) = the original body tag (FUN_1800ff360:
  PK_FACE_ask_body of the first face), param_4 (r12) = the solid entity. Status text sld 841 (Ordinal_8010(.., 0x349) ->
  UpdateStatusBarText), hourglass. sld_get_opfile(param_4) (0x1800bba50) and FUN_18026a1c0(opfile, 0) (op 0) must both exist, else
  the command fails (no PK call, straight to the message).
- The call (0x1800ff7f3-0x1800ff842), arguments in order: ecx = n faces, rdx = faces, r8d = 0x46a3, r9d = 0x46a3 (the same token twice:
  two heal tokens), [rsp+0x20] byte 1 (local check on), then six outputs: [0x28] &nA, [0x30] &bodiesA, [0x38] &checksA, [0x40] &nB,
  [0x48] &bodiesB, [0x50] &checksB. Error -> FUN_18004f660 (roll back to the pmark) and the same call with 0x46a1 / 0x46a1. Then
  FUN_18004f490(1, err, 0xc9): an error of the second call shows sld 201 "Error Processing Solid" and the command fails.
- List A (0x1800ff8f5-0x1800ff993): an entry equal to the original (cmp r14d at 0x1800ff8fd) is skipped untouched - so list A is the
  original's side (the healed original, and any further pieces it fell into); every other entry: check != 0x46b7 and not a sheet
  (0x18003e5f0 ps_body_is_sheet) -> PK_ENTITY_copy, sld_convert_tags_to_mc_ents(1, &copy, 1.0 (0x1802cd170), 1, 0, 0),
  sld_get_last_solid_added (0x1800bb070), get_ent_from_eptr; a non-zero answer (no entity) deletes the copy; then the entry itself is
  PK_ENTITY_delete'd (0x1800ff984). A failed check / sheet in list A is only dropped: it does not fail the command.
- List B (0x1800ff9c2-0x1800ffa87): the bodies made of the removed faces. An entry with check 0x46b7 or a sheet: deleted, the command
  fails (sil = 0) and the loop stops at the next entry. Else PK_ENTITY_copy -> (r15b = 1) sld_convert_tags_to_mc_ents as above, the
  entry deleted. After the loop, r15b (a list B copy made) -> FUN_180050b70(opfile+0x18) (the solid's partition current again,
  formats/extrude.md 4.7). The four arrays are PK_MEMORY_free'd.
- End: status " ", cursor back. Success = no failure AND ps_is_body(original) (0x18004c940) -> sld_dirty(param_4, 1) (0x1800b3840);
  **no count of new solids is required** (unlike Create body). Failure -> FUN_18004f660 (roll back: the copies and new solids go with
  the mark) + message_box_ok(843, 842, 3).
- New solids (sld_convert_tags_to_mc_ents -> sld_convert_CArray_tags_to_mc_ents 0x1800b06b0, decomp/solid_history/h7_brick_bodyop.c):
  with param_3 = 1 each body moves to a new partition (FUN_1800414f0 / FUN_18004cfe0) and gets sld_solid_from_tag + mc_create_body_op
  = an import-style brick (one SldBodyOp, no history); level = main_level (current main level), colour = solidColor (or the body's
  "SDL/TYSA_COLOUR" attribute via FUN_1800a0ab0 - unless convImportIgnoreColors; a copy of a Mastercam body has none, NOT DECODED
  whether it could); no description, no attributes of the original are copied (FUN_1800ff720 copies nothing after get_ent_from_eptr).
  No toolpath ops: the tracker (below) covers the original only.
- The caller FUN_1800ff360 option 2 (r_blend.c 3333) is the same code as option 1: pmark FUN_18004f970, toolpath tracker FUN_1801fd1e0(..,
  solid, 1) + FUN_1801fe5a0 (bulletin board), the kernel, FUN_18004e410, then on success FUN_1801fc1a0 and the commit FUN_1801ec0a0(app,
  &body, tracker, 0) (formats/model_prep_toolpaths.md 3: the original re-named as a brick, its toolpath ops checked through the board
  events - picks on the removed faces gone, every op on the solid dirty when one is affected), then FUN_180014740 (list cleared). So the
  original keeps its entity and stays a history-less brick (it already was one: the pick's FUN_1801ec350 pre-check, dialog 1428); the
  new solids are separate brick entities after it. Undo: the pmark only rolls back failures; the undo record of a committed edit is the
  Model Prep one (FUN_1801ec0a0's path, as every Model Prep edit; its exact UndoTrans calls are not in these functions).
- 0x46a3 vs Remove's 0x46a4: the PK_FACE_heal_t names / meanings are NOT DECODED (no PK header); option 2 never uses 0x46a4.

#### 9.2.2 What this settles for Create body (FUN_1800ff070, disasm 0x1800ff1ab-0x1800ff35e re-read 2026-12-07)
- PK_FACE_make_solid_bodies(n, faces, 0x46a3, byte 1, &nb, &bodies, &checks): one heal token, the local check, ONE output list (its
  three outputs at [rsp+0x20] / [0x28] / [0x30]). The output layout is therefore settled: one list of the bodies made from the faces;
  entries equal to the original, check 0x46b7 or sheets are skipped (never fail the command). r14b = 1 only when get_ent_from_eptr
  answers 0 after sld_convert_tags_to_mc_ents (a solid really added); success needs ps_is_body(original) AND r14b. FUN_180050b70 is
  called whatever was added. No tracker, no commit: the original body is not changed. The heal token is the same 0x46a3 as option 2.
- So Create body = option 2's list B without touching the original: ported with it (below).

#### 9.2.3 Port (mf-remove-create): OCCT mapping (MP-12 answered 2026-12-05: option b)
- Kernel sld_mpedit.cpp mpe_feature_bodies: H = mpk_delete_faces_heal(body, faces) (BRepAlgoAPI_Defeaturing = the Remove path, for
  PK_FACE_remove_to_solid_bodies' healing of the original); feature bodies = the solids of BRepAlgoAPI_Cut(H, body) (a pocket / hole:
  the material that fills it) and BRepAlgoAPI_Cut(body, H) (a boss / rib: the material it adds), each passed through
  ShapeUpgrade_UnifySameDomain, each solid one body (Parasolid: one body per connected piece of the removed faces). Parasolid's
  0x46b7 check = BRepCheck_Analyzer: an invalid piece fails Remove and create body (list B) and is skipped in Create body.
- UI (cui_mpedit.c mf_bodies, cui_modelprep.c mp_ok / mp_replace_x): option 2 -> the healed H replaces the original through the Remove
  commit (tpr_begin / tpr_commit = FUN_1801fd1e0 / FUN_1801fc1a0 + FUN_1801ec0a0) and the feature bodies become new brick solids
  (main level, solid colour, no description) in the same undo step, after it. Option 0 -> the feature bodies only (one undo step), the
  original untouched; none -> sld 840 / 839. Messages: kernel failure -> sld 201 then 843 / 842 (840 / 839); a failed check -> 843 only.
- Where OCCT differs (user_decisions.md 2026-12-07, MF-1..MF-5): MF-2 (accepted) the feature bodies come from the Boolean difference,
  not from the removed faces themselves - same solid for a closed feature (hole, pocket, boss), but faces the Booleans split are
  re-merged by UnifySameDomain and the face / edge layout can differ from Parasolid's; MF-3 (accepted) one OCCT healing method for
  0x46a3 (and its 0x46a1 retry) and Remove's 0x46a4; MF-1 / MF-5: sec. 9.2.4; MF-4: sec. 9.2.5.

#### 9.2.4 MF-1: a removal that splits the body (decoded 2026-12-07)
- Option 2 (FUN_1800ff720, disasm 0x1800ff8f5-0x1800ff993): Mastercam itself never chooses a piece. The body that keeps the original's
  Parasolid tag (param_3, the PK_FACE_ask_body answer before the call) stays the original solid entity: in list A it is skipped
  untouched (cmp r14d, 0x1800ff8fd), and FUN_1800ff360 commits it with FUN_1801ec0a0 (local_res20 = that same tag). Every other list A
  body (check != 0x46b7, not a sheet) becomes a separate new import-style solid, made before list B's; failed / sheet pieces are dropped
  (deleted, no failure). If the original tag is no longer a body after the call (it is not among the survivors), ps_is_body(param_3)
  fails at 0x1800ffaf3 -> roll back + sld 843: the command fails, nothing is kept. Several list A pieces are therefore: one original
  (the tag's) + new solids; the toolpath tracker follows the original only, so picks on faces that went to a new piece no longer
  resolve on the committed body (dropped, sld 307, as any lost face).
- Option 1 (FUN_1800ffb70, r_blend.c 3690): the tracking records (0x53ff) of PK_FACE_delete_2 list the new bodies; those != the original
  and still bodies are sorted: solids (PK_BODY_ask_type 0x15e1) -> PK_BODY_boolean_2(original, solids, {0x11, unite 0x3e1e, ...,
  0x5528, ...}) - "united back": the pieces stay ONE Mastercam solid (the unite's own result code is not checked); other types are
  PK_ENTITY_delete'd. The same ps_is_body(original) test decides success / sld 812.
- NOT DECODED: which piece Parasolid leaves the original tag on when a body splits (Parasolid's own rule; nothing in mcgeomsld chooses,
  no PK documentation here). Ported as MF-5 (ours): the first solid of the healed shape in OCCT's order stays the original
  (mpe_feature_bodies: hs[0]); the others become new solids, then the feature bodies (cui_mpedit.c mf_bodies, the mp_ok output lists
  them first). Option 1 keeps every piece in one solid, as the unite does.
- OCCT limit: BRepAlgoAPI_Defeaturing cannot heal a removal that disconnects the body - a rib / web joining two halves (mpe_kernel_test:
  fused blocks + rib, its 4 faces; solid scene mp_modfeat_rib_split: slots cut beside a rib, its two side walls) is refused by OCCT,
  so both options show sld 201 and then 843 / 812, nothing changed. The list A code path is checked in mpe_kernel_test on a body that
  is already two solids (a box with a hole + a second box in one shape): the hole removed -> the first box stays the original (20000),
  the second is a new solid (20000), then the plug (785.398163). MF-6 (PENDING): reproducing Parasolid's split.

#### 9.2.5 MF-4: a removal OCCT cannot do (user 2026-12-07: refuse it)
- BRepAlgoAPI_Defeaturing answers faces it cannot remove with the input unchanged and the warning BOPAlgo_AlertUnableToRemoveTheFeature.
  mpk_delete_faces_heal now takes that warning (and every other failure) as the PK call's error: err sld 201 "Error Processing Solid"
  (FUN_18004f490(1, err, 0xc9)). Callers: Remove (option 1, FUN_1800ffb70) -> sld 201, then rollback + sld 812 "Could not complete
  removal" / caption 811 "Remove Feature"; Remove Fillets (FUN_180101160 -> FUN_1800fdf00) and Modify Fillet radius 0 (FUN_1800fdf00):
  rollback + sld 201 only - FUN_1800fdf00's own failure is FUN_18004f490(1, err, 0xc9) with no other box (its "nothing deleted without
  an error" case shows no message at all: not distinguishable on OCCT, given the 201 of the error case); Remove and create body / Create
  body: 201 then 843 / 840. Earlier the Remove Fillets failure text was 812 (Modify Feature's) - fixed to 201.
- Effect on existing scenes: tpr_face_raster_gone (Remove of a blind hole's wall alone) and tpr_user_test1 (Remove of one face of the
  user's part) had committed an UNCHANGED body (the same volume before / after); both now refuse with 812 and the later steps run on the
  unremoved solid (same volumes). Scene mp_remove_refuse: Remove Fillets, Remove, Modify Fillet radius 0 on a box's top face.
- Checks: viewer/mpe_kernel_test (through hole r 5, blind hole r 5 depth 4, boss r 5 h 5 on a 100 x 50 x 10 box: original back to 50000,
  feature = pi r^2 h), solid scenes mp_modfeat_rc / _cb / _rc_boss / _rc_fail, tpr_modfeat_rc_contour. No Mastercam sample part can be
  checked: a Model Prep result saves as an import-style brick (one SldBodyOp), indistinguishable from an import, and no sample names
  the operation.

--------------------------------------------------------------------------------------------------------------------------------
#### 9.2.6 The picks: click, Ctrl, the empty Apply (decoded + ported 2026-12-09, branch mf-picks)
- Sources: r_apps.c FUN_1801eb0e0 / FUN_1801ebdc0 / FUN_1801ec900 / FUN_1801ec810 / FUN_1801ec630; mp_d5.c FUN_180066b70; mp_d6.c
  FUN_180066c10; r_blend.c FUN_1800ff360 / sld_modify_feature; objdump of mcgeomsld.dll 0x180100350-0x180100c00 (the call sites' arguments,
  scratch copy mfpick/mf.a.txt with the import names).
- Event 0x2000 (a face): ev field local_2fb8 == 0 -> FUN_1801eb0e0(sel, face, list, single = 1 (r9b), check = 1) (0x1801006f8-0x180100714);
  != 0 (Ctrl) -> FUN_1801ec900(face) (0x1801006f1).
- FUN_1801ebdc0(set, list) - every face toggle goes through it: if EVERY face of the set is already in the list, all of them are removed
  (unhighlighted); otherwise the faces not yet listed are added (the listed ones stay). One face = a plain toggle. Ported: cui_modelprep.c
  mp_toggle_set (mp_toggle_face = a set of one).
- FUN_1801eb0e0 with check = 1: an empty list -> the FUN_1801ec350 pre-check (dialog 1428) on the face's body, whatever body it is; a
  non-empty list and a face of another body (PK_FACE_ask_body differs) -> message_box_ok(sld 836 "All faces must be from the same solid
  body", caption 906 "Modify feature"), nothing toggled. Ported (mp_mf_pick): every solid / session body is pickable in Modify Feature
  (the other Model Prep commands keep their one-body filter); a pick on another body with faces listed shows 836, with none listed the
  pick takes that body (mp_take_solid: dialog 1428 / Remove History as for the first pick).
- FUN_1801ec900 (Ctrl): r0 = FUN_1801ec810(picked face) - false -> nothing at all (no pre-check). The body = the list's first face's
  body (a non-empty list: even when the picked face is on another body - no 836 here) or the picked face's (empty list). Every face of
  that body (PK_BODY_ask_faces) with FUN_1801ec810 true and |r - r0| < tol_exref is collected; the set goes through FUN_1801ebdc0; a list
  that was empty and is not now -> FUN_1801ec630 (= the FUN_1801ec350 pre-check on that body; Keep history and exit empties the list).
  restore_cursor. Note: r and r0 are PK_CYL_ask radii (Parasolid metres) compared with tol_exref (the system tolerance as stored);
  ported as is (mp_mf_ctrl: radii / (1000 metric, 39.37007874015748 inch) against cfg_sys_tol).
- FUN_1801ec810(face, &r): PK_FACE_ask_oriented_surf -> PK_CYL_ask must succeed (a cylinder), the orientation flag 0 (the face normal
  against the surface's: Parasolid's cylinder normal points away from the axis, so a face pointing towards it - a hole), and
  FUN_180066b70(face) false; r = the PK_CYL_sf_t radius (+0x48). FUN_180066b70 = no loop of the face has PK_LOOP_ask_type 0x1526
  (FUN_180066c10; the winding loop of a face that goes all the way round a periodic surface) - so a hole face is taken only when it is a
  full turn. Ported: sld_modelprep.cpp mpk_hole_radius / mpk_hole_radii (OCCT: a cylinder face whose normal points to the axis, as
  mpk_holes; full turn = the face's u range >= 2 pi).
- FUN_1800ff360 with an empty list returns at once (LAB_1800ff6e3): no message, the command goes on. Ours had "No faces selected" (not a
  Mastercam string; the TODO item of 2026-12-07) - now nothing for Modify Feature.
- Qt: the click passes Shift (1) / Ctrl (2) (mainwindow.cpp, as Constant Fillet's Shift); script step mppickc:x,y,z = a Ctrl-click.
  Scenes (solid): mp_modfeat_ctrl (empty OK, Ctrl on a plane face, two r 5 holes added / removed as one set, r 3, Remove of three),
  mp_modfeat_body (836 on a second solid, then the second solid taken once the list is empty).
- Not ported here: the history-tree pick (event 0x8000, code 0x2f -> FUN_1801ec010: sld_add_all_color_sel(list, body, 1) = the faces
  carrying the picked operation's colour tag, then the pre-check) - our Solids manager offers no op pick while Model Prep runs. The panel's
  option change 0x90b from Create body to Remove / Remove and create body runs FUN_180100230 (the same pre-check on the listed faces'
  body): ours asks dialog 1428 at the first pick whatever the option (as FUN_1801eb0e0 does), so the body is already a brick by then.

#### 9.2.7 Double-click: the whole feature (decoded + ported 2026-12-09, branch mf-picks; MF-7 answered (a))
- Event flow (disasm 0x1801008a8-0x1801008fc): event 0x800 right after a 0x2000 on face F (not Ctrl): FUN_1801eb0e0(F, single = 1,
  check = 1) (undoes the click's toggle), then FUN_1801eb0e0(F, single = 0, check = 1). Event 0x800 with no such face -> select_ent_univ;
  nothing selected -> FUN_1800ff360 (Apply).
- FUN_1801eb0e0 single = 0: clear the boundary lists (sel+0x10 boundary loops, sel+0x38 boundary edges) and FUN_1801eaac0(F) (clears
  the visited fins sel+0x60 and visited loops sel+0x88, then FUN_1801eab10(F)); if any boundary loop or edge was found ->
  FUN_1801ea8d0(F, body, out) - false -> nothing; then out goes through FUN_1801ebdc0 (no boundary at all -> an empty set: nothing).
- FUN_1801eab10(face) (recursive flood, disasm 0x1801eab10-0x1801eae6c): for each loop (PK_FACE_ask_loops) and each fin of it
  (PK_LOOP_ask_fins): the fin is marked visited; mate = PK_FIN_ask_next_of_edge(fin) (the fin on the other face); mate already visited
  -> skip, else mark it; mloop = PK_FIN_ask_loop(mate); mloop already visited -> skip, else mark it. If mloop is an inner loop
  (FUN_1801eae70: PK_LOOP_ask_type 0x1525 or 0x1529) -> mloop is a boundary loop (the feature sits in a hole of that face), not crossed.
  Else FUN_1801eb440(mloop, mate) true -> not crossed (it added boundary edges); else the face of mloop (PK_LOOP_ask_face) is crossed into.
  After the loops: FUN_1801eab10 on every face crossed into.
- FUN_1801eb440(mloop, mate) (disasm 0x1801eb440-0x1801eb79c): NF = the face of mloop, E = the mate's edge. nb = FUN_1801f2aa0(NF)
  (PK_FACE_identify_blends(1, {NF}, 0x56e0, opts {6, 0x56cc, .., 0x2198, tol 1e-6, 0x5e60, .., 0x5f0a, 0x62b6, 0x637f, 0x6389}) finds a
  blend containing it) AND PK_EDGE_is_smooth(E, 1 degree = 0.017453292519943295). For every other fin i of mloop (index of the mate = m):
  face2 / loop2 across it; if face2 is a blend (FUN_1801f2aa0): its edge must be smooth (1 degree) and FUN_1801eb380(NF, face2, edge)
  false; else: nb false. Then loop2 an outer loop (FUN_1801eaeb0: type 0x1524 or 0x1528) -> i recorded under loop2 (FUN_1801ea650:
  per loop2, the fin indices in order). FUN_1801eaef0(records, m, nfins): over the records (last loop2 first), pairs of consecutive
  indices (and the last with the first): a < m < b with b - a - 1 the smallest, or a wrapped pair (a >= b) with (a < m or m < b) and
  b - a + nfins the smallest (strict <). Found -> the edges of mloop's fins strictly between a and b (cyclic; the mate's edge among them)
  and the edges of loop2's fins strictly between mate(fin b) and mate(fin a) (PK_FIN_ask_next_in_loop from mate(b) until mate(a)) are
  boundary edges (FUN_1801ea860: added once each); returns true.
- FUN_1801eb380(NF, face2, edge): both PK_FACE_ask_surf + PK_ENTITY_ask_class -> FUN_180063380(edge, NF, class NF, class face2):
  FUN_1800610c0(edge, NF, &other, a[2], b[2]) must be true, then face2's class: 0xfa2 cylinder -> b[1]; 0xfa4 -> true; 0xfa5 torus ->
  a[1]; 0xfa6 B-surface -> true; 0xfa7 blend -> a[1]; other -> false; and NF's class: cylinder -> b[0]; 0xfa4 / 0xfa6 -> true; torus /
  blend -> a[0]; other -> false.
- FUN_1800610c0(edge, face, &other, a[2], b[2]) (disasm 0x1800610c0-0x180061598): PK_EDGE_ask_faces = 2 (ordered: face first; other =
  the second), PK_EDGE_ask_fins = 2 (ordered: the fin on face first); each fin's PK_FIN_ask_geometry interval [lo, hi] (sorted); tolerance
  per fin = |hi - lo| x 0.001; at t = lo, lo + 0.5 (hi - lo), hi of each fin's own interval: PK_FIN_find_surf_parameters -> (u, v) on
  its face; a[k] = u stays within the tolerance of the first sample, b[k] = v does; after each sample PK_EDGE_is_smooth(edge, 1 degree)
  must hold (else false). So a[k] / b[k] = the edge runs along a u = const / v = const line of face k.
- FUN_1801ea8d0(F, body, out): the edges of every boundary loop (PK_LOOP_ask_edges; an error -> false) join the boundary edges (unique);
  PK_BODY_find_facesets(body, n, edges, {1, 0x3e22, 0, 1 seed = &F, 0}, &sets); the body's face count <= the first set's count (the
  whole body) -> false; else every face of every set goes to out; out empty -> false.
- Ported (MF-7 (a)): sld_mpedit.cpp mpe_feature_faces (MfTopo / MfWalk: eab10, eb440, the FUN_1801eaef0 search, FUN_1801eb380 /
  FUN_180063380 / FUN_1800610c0 as mf_eb380 / mf_610c0, then the faceset); cui_modelprep.c mp_mf_eb0e0 (the two FUN_1801eb0e0 calls),
  a double-click on nothing -> mp_ok (FUN_1800ff360). Qt: the click's last_clicks >= 2 passes 4; script step mppickd:x,y,z = a click then
  the double. Scenes (solid): mp_modfeat_dbl (through hole -> its wall; again -> off; rectangular pocket -> 4 walls + floor; a plain face
  -> nothing; Remove -> 49214.601837 = the box with its hole), mp_modfeat_dbl_boss (boss side + cap; Remove and create body -> 50000 +
  392.699082 = pi 5^2 5), mp_modfeat_dbl_slot (a slot open on the front face: the FUN_1801eb440 search closes it along the front face ->
  3 walls + floor; the feature body 1600 = 20 x 20 x 4).
- The OCCT stand-ins (MF-7 (a)): loops = a face's wires (BRepTools::OuterWire outer, the others inner), fins = the wire's coedges in
  order (BRepTools_WireExplorer), next_of_edge = the same edge on the other face; Parasolid's periodic faces have winding loops (type
  0x1526) where OCCT has one wire with a seam edge - the seam split off to make two winding pseudo-loops; PK_EDGE_is_smooth = the two
  faces' normals within 1 degree at samples along the edge; PK_FIN_find_surf_parameters = the edge's p-curve on the face (OCCT's
  cylinder / torus u, v are Parasolid's); PK_BODY_find_facesets = the faces reachable from F without crossing the boundary edges.
  PK_FACE_identify_blends has no OCCT equal: a face is a blend when it is a cylinder or torus meeting at least two other faces with
  smooth (1 degree) edges (MP-6 (b)'s rule); class 0xfa4's surface type is NOT DECODED (between cone and torus): no OCCT face gets it, nor
  0xfa7 (OCCT has no blend surfaces); spheres / cones / others are "other". PK_EDGE_is_smooth: the outward normals at 5 points along the
  edge; PK_FIN_find_surf_parameters: the edge's p-curve on the face at the fin interval's start / middle / end.
- **A double-click that finds no face (checked 2026-12-17 in the disassembly of FUN_1801eb0e0 / FUN_1801ebdc0):** Mastercam shows nothing. With no
  boundary loop around the face (FUN_1801eaac0) the empty set goes through FUN_1801ebdc0, which changes nothing and returns 0; when
  FUN_1801ea8d0 fails (the feature would be the whole body) nothing is called at all. There is no message in either branch, and the double-click's
  first half has already taken back the single click's face: nothing stays selected. So an outer face of a plain block, or any face of a lone
  Revolve, gives no feature. Corpus: TUTORIAL #4 PINCH TURN face 4 -> 0 faces; TUTORIAL #1 TURNING TOOLPATHS solid 5 face 4 -> 5 faces (scenes
  pe2_pinch_modfeat, pe2_tutorial1).

### 9.3. Find Features (53626, sld_do_feature_detect 0x1801cfc50; r_ff.c 570-1000)

#### Panel (FUN_1801ce600, ISolidsFindFeaturesManager; BAML solidsfindfeaturesmanagerview; title sld 0x37d = 893 "Find Features")
- Operation Type: "Create operations" / "Remove features"; CheckBox "Create a single operation" (enabled by Create operations);
  Features Find: "Fillets" / "Holes"; CheckBox "Include blind holes" (enabled by Holes); Radius "Minimum", "Maximum" (EvaluatorBox).
- Session struct (0x40 bytes) at DAT_1803e97a0 (copied in at entry, stored back after OK, r_ff.c sld_do_feature_detect):
  +0 int type: 0 = Fillets + Create operations, 1 = Fillets + Remove features, 2 = Holes + Create operations, 3 = Holes + Remove
  features (from FUN_1801cef30: FeaturesFind = (type > 1), OperationType = Remove when (type & ~2) != 0; and the detect calls: fillet
  "create" flag = (type == 0), hole "create" flag = (type == 2));
  +8 double Minimum, +0x10 double Maximum; +0x18 byte Include blind holes; +0x19 byte Create a single operation;
  +0x20.. colour (main_color) / level (main_level) / attributes (main_attrib) - overwritten from the current main values at OK.
  (Slot order of FUN_1801cef30: 0x30 OperationType, 0x40 CreateASingleOperation, 0x50 FeaturesFind, 0x60 IncludeBlindHoles, 0x70 Minimum,
  0x80 Maximum - the BAML's binding order.)
  Initial bytes: static initializer 0x180005120 copies 0x1803bac40..0x1803bac7f into it: type 0 (Fillets, Create operations),
  Minimum 0.0, Maximum 5.0 (part units, the same number for inch and metric), Include blind holes 1, Create a single operation 1,
  +0x20 double 0.5 (copied into the hole params +0x18: the hole sketch offset), +0x28 colour 10, +0x2c level 1, +0x30 1.0
  (attributes; colour / level / attributes are replaced by main_color / main_level / main_attrib at OK).
- SDETECT_FILLET_PARAMS (local copy of DAT_1803b9fe8: 0.0, 10.0, 01 01): +0 min, +8 max, +0x10 create ops (= type 0), +0x11 single op
  (session +0x19). SDETECT_HOLE_PARAMS (copy of DAT_1803b9fb0: 0.0, 5.0, 01 01 01, ..., 0.5, 10, 1, 1.0): +0 min, +8 max, +0x10 blind
  (session +0x18), +0x11 create ops (= type 2), +0x12 single op (session +0x19), +0x18 sketch offset (session +0x20), +0x20 colour,
  +0x24 level, +0x28.. attributes (main values). Min / max are compared in Parasolid metres: value / 1000 (metric) or / 39.37007874015748.

#### Flow
- sld_solids_ok(1); HistDlg_enable(1); FUN_1800bd290 (a preselected solid?) else sld_array_pick(list, ..., prompt) - the prompt
  string id NOT DECODED (Ordinal_8010 with the id in a register; not in the decompile). Escape / nothing -> exit.
- Panel; get_event(mask 0x208); 0x321 OK -> run; 0x322 Cancel; 0x323 Apply -> run, then post_FT_command("Mastercam",
  "sld_do_feature_detect") (restart); Enter (8 / 0x0d) -> run, restart when ev local_53c8 == 0.
- Run: the panel read (FUN_1801ceb50), struct stored to the session; FUN_1800cebc0; for each picked solid (last first):
  sld_copy_solid -> a copy with the original's attributes (colour, level, ..., name copied, local_5258 |= 1), lists deleted, rewritten;
  sld_detect_fillet(copy body, fillet params) or sld_detect_hole(copy body, hole params); success -> tp_change_eptr (toolpaths moved
  original -> copy) and the ORIGINAL deleted (delete_ent); failure -> the copy deleted. So the result is a new solid entity.

#### sld_detect_fillet 0x180067b00 (mp_d2.c 5377)
- FUN_1800691b0 eligibility (no mustBeBrick: any solid without dirty / suppressed ops); status sld 0x302 = 770 "Performing solid
  fillet detection"; a history with more than one op is rolled back to op 1 first (FUN_18026c060(opfile, 1)) and re-applied after
  (FUN_18026c060(opfile, n + count)) - i.e. detection works on the Body op's body and the new ops are inserted after it.
- FUN_180061e00 (mp_d2.c 15165): all faces; FUN_18005f8b0 (ffdet.c 158) collects fillet faces by surface class:
  0xfa2 cylinder (FUN_180061720, ffcrit.c 349): PK_CYL_ask radius r with min <= r <= max (metres), FUN_180066b70(face) true (the face is
  less than a full turn), and (sdetect_test_face_cyl fails, or FUN_1800661a0(.., curve_min_step * 10) fails, or its angle <= 180 - tol);
  0xfa5 torus (FUN_180061970): PK_TORUS_ask minor radius in [min, max] and the face has loops;
  0xfa7 blend surface (FUN_1800615a0): PK_BLENDSF_ask, both |radii| in [min, max], FUN_180066b70 true; radius = |first|.
  Second pass: other faces (B-surfaces etc.) accepted when at least 2 smooth-edge neighbours (FUN_1800610c0: PK_EDGE_is_smooth, fins'
  surface parameters) are already fillets with the same radius (|r - r0| <= tol). Then sorted by radius (smallest first); status sld 0x303 = 771
  "Searching for fillet interdependencies."; dependencies FUN_1800607f0; groups per operation; faces removed per group (sld 0x305 =
  773 "Grouping fillet operation number " + n) ... status sld 0x306 = 774 "Regenerating solid without fillets.".
- FUN_180069020 renames the body (brick naming). Create operations (+0x10): per group (sld 0x307 = 775 "Creating fillet operation
  number " + n) sld_fillet(edges of the group, params, version 0x1c) -> a SldFilletOp in the history. Remove features: only removed.
- Final message_box_ok_str(caption sld 0x2fd = 765 "Solid Feature Detection", text "%d%s" count + sld 0x30e = 782 " fillet edges
  detected.") - count = sum of the groups' edge counts (0 on failure).

#### sld_detect_hole 0x180068260 (mp_d2.c 5808)
- Same frame: FUN_1800691b0; status sld 0x30a = 778 "Performing solid hole detection."; rollback to op 1; FUN_180062bb0 (mp_d2.c
  16436): the hole recognition FUN_18005ff70(body, list, {min, max, blind, ...}) (NOT DECODED: the criteria), then per hole (sld 0x30b
  = 779 "Removing hole for operation cut number " + n) PK_FACE_delete(faces, heal 0x46a4 / retry 0x46a1); pieces united back
  (PK_BODY_boolean_2 0x58fc...).
- Create operations (+0x11): per hole a circle (store_ent type 4, radius from the hole, at the hole's top + param +0x18 along the axis,
  view of the hole, colour / level / attributes from the params) is chained and sld_extrude'd as a Cut (an extrude op re-making the
  hole; through: depth = |b - a| + param +0x18 when the hole record's +0x58 byte is set (blind?), else through-all (1, 1.0)) - the
  extrude parameter block is copied from DAT_1803b97d0..0x1803b983c (NOT DUMPED). Message " holes detected." (sld 781).
- The hole criteria, the blind-hole handling and the extrude parameter defaults: NOT DECODED.

--------------------------------------------------------------------------------------------------------------------------------
### 9.4. Memory / defaults (MemDump fmem.txt / fmem2.txt, m2.txt; static initializers disasm init.txt / init2.txt)
- Modify Fillet DAT_1803e9428 <- 0x1803bab38: `00 00 00 00 00 00 e0 3f 01 ..` = radius 0.5, preview 1.
- Modify Feature DAT_1803e9408: bss 0 (Create body); written only by FUN_1801acad0 (panel OK: stores the option, posts 0x908).
- Find Features DAT_1803e97a0 (0x40) <- 0x1803bac40: `00.. | 00.. | 00 00 00 00 00 00 14 40 (5.0) | 01 01 .. | 0.5 | 0a 00 00 00 01 00 00
  00 | 1.0 ...` (see sec. 3).
- Find Features preselection FUN_1800bd290: exactly one visible solid (sld_get_num_solids_visible() == 1) -> it is taken without a pick.

### 9.5. NOT DECODED (summary)
- Modify Feature: the double-click recognition is decoded (9.2.7), its Parasolid calls have no exact OCCT equal (MF-7); the Ctrl hole
  test FUN_1801ec810 is decoded and ported (9.2.6).
- Find Features' hole recognition FUN_18005ff70, the blind-hole rule, FUN_180062bb0's dependency ordering, the Cut extrude parameter
  block DAT_1803b97d0.. (dumped bytes in fmem.txt, meaning not mapped), the fillet grouping FUN_1800607f0 / FUN_180060360 in detail,
  sld_array_pick's prompt id.
- Every PK token's name (0x46a1/0x46a3/0x46a4 heal / method tokens, 0x56cc/0x56ce/0x56e0/0x56e3 identify-blends options, 0x5631 the
  radius change), and the exact behaviour of PK_FACE_remove_to_solid_bodies' two output lists.
- Which MCEvent field is the Ctrl modifier (ev+0x210 in Modify Feature, [RBP+0x260] in Modify Fillet) - the prompts 813 / 824 say Ctrl.

## 10. Decode notes 2026-12-05: Optimize, Repair Small Faces, Disassemble, Position, Colors

Sources: ~/mastercam-re/work/modelprep r_opt.c, r_rep.c, r_misc.c, r_col.c, r_col2.c, r_blend.c, mp_d2/d4/d5.c, vt.txt; fresh
Ghidra dumps in <scratch>: rep2.c (0x180294e00-0x180299800), opt2.c
(0x180261000-0x180261c00), dis_mgr.c (0x180203500-0x180205800), vt2.txt (vtables), m2/m3.txt (memory), r1/r3/r4.txt (refs), d6.txt.
Strings: exports/mcgeomsldres_strings.tsv ("sld N"). BAML: ~/mastercam-re/work/occt/plan/baml/*.txt.

### 10.1. Optimize (SldOptimize 0x1802609c0, button 53624)

- App: SolidsOptimizeApp (ctor 0x18025f000 - Ghidra calls it Concurrency::_Order_node_base; vtable 0x180309288), run by the common app
  loop FUN_1801e0810. Slot 6 FUN_18025f260 (start: sld_solids_ok(1), selection mask 0x10000 solids, HistDlg_enable(1)); slot 7
  FUN_18025f230 = FUN_18025fe40 (pick) then FUN_18025f2e0 (apply); either fails -> app+0x1c1 = 0 (the command ends). Slot 8
  FUN_18025f1f0 cleanup.
- Selection FUN_18025fca0 (r_opt.c l.638): a selection toolbar FUN_1801332b0(.., 1, 1, 0, ..), prompt **sld 837 "Undo is unavailable
  for this function.\nSelect entire body or specific faces to optimize"**, sld_array_pick(faces, edges/bodies...) - returns 1 when not
  escaped and at least one pick. FUN_1802616c0 -> FUN_180261180 (opt2.c l.82) groups the picks into one SolidsByBodySelection per body
  (+8 body tag, +0xc = whole body picked, +0xd = changed, +0x10 CArray faces, +0x38 CArray edges): bodies first (whole), then faces
  by PK_FACE_ask_body, edges by PK_EDGE_ask_body (an edge on a picked face is dropped, FUN_1802610c0). Then, per body (last first),
  **FUN_1801ec350 pre-check (dialog 1428 "Solids history detected"; a removed history replaces the body tag)**; refusing ends the command.
- Apply FUN_18025f2e0 (r_opt.c l.160): wait cursor, prompt **sld 907 "Optimizing selection"**; for each body: toolpath tracking
  (FUN_1801fd1e0 / FUN_1801fe5a0 as every Model Prep edit), FUN_18025fab0; if the body's +0xd was set -> **FUN_1801ec0a0 commit**
  (the brick's body replaced, sec. 1 of model_prep.md). After all bodies, nothing changed -> message panel with **sld 903 "No potential
  optimizations were found."** (FUN_18025f890 with that text).
- FUN_18025fab0 (r_opt.c l.528): **PSB_TOPOL_optimise(n, topols, opts, results)** - topols = the body (n 1) when the whole body was
  picked, else the picked faces only (the edge list is not passed); nothing to do when no faces. Options struct: version 5, then
  token 0x280b, double 1e-5 (0x3ee4f8b588e368f1), token 0x2815, double 1e-5, tokens 0x282b, 0x2820, 0x2850, 0x2878. (PSB_ = Parasolid
  Bodyshop; the token names / meanings are NOT DECODED - no Bodyshop header.) results: [0] = count, +0x10 = an array of edge tags.
  count > 0: text = sld 904 "Number of optimizations made = " + count (format DAT_1802effd8 = "%s%d"), every result edge
  highlighted, repaint, the message panel FUN_18025f890; **+0xd = 1 whatever the answer**; PSB_TOPOL_optimise_r_f.
- Message panel FUN_18025f890 (r_opt.c l.427): title **sld 884 "Optimize solid"**, panel FUN_1801f85c0 (vfunc 0x2d0 with 0x485), then
  get_event(.., 0x200, ..) loop: returns 1 on panel button event 0x89d / 0x89e or when get_event clears its flag; returns 0 when
  get_event returns 2 (Escape). Same pattern as Simplify's FUN_1801f9680 (r_apps.c, string 0x341 = 833). Return 0 stops the loop over
  bodies and ends the command, but the body whose +0xd was set is still committed (FUN_18025f2e0 tests +0xd after the call): the
  optimisation is kept either way; the only "undo" is none (sld 837).
- OCCT: no equal of PSB_TOPOL_optimise (closest: ShapeUpgrade_UnifySameDomain / ShapeFix; NOT the same operation - deviation).

### 10.2. Repair Small Faces (SldRepairSmallFaces 0x1802934a0, button 53625)

- App SolidsRepairSmallFacesApp (ctor FUN_180293c20 r_rep.c l.516, vtable 0x18030d790): slot 6 FUN_180294240 (start: clear
  selection, mask 0x10000, HistDlg_enable(1), FUN_180295e70 selection), slot 7 FUN_180293f40 (panel loop), slot 8 FUN_180293f00.
- Selection FUN_180295e70 (rep2.c l.731): prompt **sld 916 "Select a solid body for small face removal"**, sld_pick_one_ent(1, ..)
  one solid (or the History tree selection: sld_get_tag_from_solid of HistDlg_getFirstSelection); then **FUN_1801ec350(.., last arg 1)**
  (dialog 1428 / brick check; history removed -> the new tag).
- Parameters: app+0x260 (11 values, FUN_180293af0 r_rep.c l.441 layout; manager setters with property names in rep2.c FUN_180297780..):
  | app | panel property (BAML solidsrepairsmallfacesmanagerview) | default |
  |---|---|---|
  | +0x260 byte | SmallFaces "Small Faces" | 1 |
  | +0x268 double | SmallFacesTolerance | 0.001 metric / 0.0001 inch |
  | +0x270 byte | SmallEdges "Small Edges" | 1 |
  | +0x278 double | SmallEdgesTolerance | 0.001 / 0.0001 |
  | +0x280 byte | Spikes | 1 |
  | +0x288 double | SpikesTolerance | 0.001 / 0.0001 |
  | +0x290 byte | SliverFaces "Sliver Faces" | 1 |
  | +0x298 double | SliverFacesTolerance | 0.001 / 0.0001 |
  | +0x2a0 byte | Gashes | 1 |
  | +0x2a8 double | GashesTolerance | 0.001 / 0.0001 |
  | +0x2b0 double | GashesAspectRatio "Aspect Ratio" | 4.0 |
  | panel | Preview "Automatically preview results" (Advanced tab) | NOT DECODED (manager ctor not read) |
  Session copy DAT_1803e9a70 (same layout): static initializer FUN_180006c20+0xa0 (d6.txt) runs FUN_180293af0 on it (all flags 1,
  tolerances 0.001 metric / 1e-4 inch by IsMetric at load, aspect 4.0); FUN_180298b70 (SaveRestoreLastParams ctor) RegisterVariable's
  the tolerances (0.001, 0.0001) and aspect (4.0, 4.0) and loads the panel from the session copy (FUN_180298d30); FUN_180298cd0 (dtor)
  stores the panel back into DAT_1803e9a70. Validator messages (sld 2067-2072): "Small faces tolerance must be greater than 0", "Small
  edges ...", "Spikes ...", "Sliver faces ...", "Gashes tolerance ...", "Gashes aspect ratio must be greater than 0" (string ids only;
  the validator body FUN_18029a5e0 not read).
- Panel: title **sld 996 "Repair Small Faces"** (FUN_180294390, ISolidsRepairSmallFacesManager, CreateInFunctionPnl). Buttons OK (0x67),
  Cancel (0x68), OK+New = Apply (0x69), 0x6a / 0x6b / 0x6c (preview / Automatic preview changes -> FUN_1802961c0), 0x6d (a Results
  row picked -> FUN_1802960c0 highlights that face / edge), 0x6e (Verify selection button -> FUN_180296240 sld_fit_screen_to_tags).
- Start of the loop: params from the panel (FUN_180298860), the auto-preview flag (manager slot 0xd8), FUN_1802948e0 = analysis
  (prompt **sld 921 "Searching for removable small faces"**, FUN_180294a10 inside a Parasolid mark that is rolled back:
  FUN_18004f970 / FUN_18004f660 / FUN_18004e410), results highlighted (FUN_1802942c0), list filled (FUN_180295080).
  Preview off (FUN_1802961c0 with 0): the list shows **sld 995 "**Press <Preview> to see results**"**.
- OK: if found (+0x25c) -> FUN_180294570 = repair (below); exit. Apply: repair, then re-select (FUN_180295e70) and re-analyse.
  Cancel: exit.
- FUN_180294a10 (r_rep.c l.1204) = **PSB_BODY_remove_small_entity(body, opts, tracking, results)**; opts: version 5, then five
  {flag byte, tolerance double, 0, 0} groups and one fixed group, in this order: Spikes (+0x280 / +0x288), Small edges (+0x270 / +0x278),
  Small faces (+0x260 / +0x268), Sliver faces (+0x290 / +0x298), {1, 1e-6} (always on, fixed), Gashes (+0x2a0 / +0x2a8, aspect
  +0x2b0); token 0x286f, 1e-6 last. Every tolerance and the aspect ratio are divided by 1000 (metric) or 39.37007874015748 (inch)
  (Parasolid metres; the aspect ratio too - as coded). Results per entry: type 0x3e9 small edge, 0x3ea small face, 0x3eb / 0x3f1
  sliver face, 0x3ec spike, 0x3ef gash; the entities of an entry whose status is 0x3ed are listed (+0x1f8 tags, +0x220 types) and
  counted (+0x248 faces, +0x24c edges, +0x250 spikes, +0x254 slivers, +0x258 gashes). Result: count > 0; +0x25c = list non-empty.
- Results list FUN_180295080 (rep2.c l.122): one row per entity, "%d - Small face" (925), "%d - Small edge" (927), "%d - Spike edge"
  (984), "%d - Sliver face" (985), "%d - Gash" (986), other "%d - Mysterious entity" (987); then "====== TOTALS ======" (988) and
  "%d Small faces found" (989) / "%d Small edges found" (990) / "%d Spike edges found" (991) / "%d Sliver faces found" (992) /
  "%d Gashes found" (993) for non-zero counts; nothing at all -> "No small entities found" (994).
- Repair FUN_180294570 (r_rep.c l.981): prompt **sld 922 "Removing small faces"**, toolpath tracking, FUN_180294a10 for real (failure:
  the mark rolled back, nothing); a sheet body that had 1 region and now has 2 -> PK_REGION_make_solid on both regions; **FUN_1801ec0a0
  commit (last arg 1)**.
- OCCT: no equal of PSB_BODY_remove_small_entity (ShapeFix_Wireframe::FixSmallEdges / ShapeUpgrade_RemoveInternalWires /
  ShapeFix_FixSmallFace are different algorithms - deviation needed).

### 10.3. Disassemble (sld_do_solid_disassemble 0x180164640, button 53627; title sld 902 "Disassemble")

- Entry (r_misc.c l.9216): app FUN_18015bf40 (SolidsDisassembleApp, vtable 0x1802e8880). **Ctrl+Shift held at start ->
  FUN_18015d840** (a different mode, NOT DECODED). Else the session params DAT_1803bab80 get the active plane's origin (+8), matrix
  (+0x40) and id (+0x88); spacing (+0x28) < 0 -> 25.0 metric / 1.0 inch; params copied into the app (FUN_180161b80 -> app+0x4b8);
  run FUN_180160df0; on success params copied back (FUN_1801603f0) and, with the OK+New flag, post_FT_command("sld_do_solid_disassemble").
- Params (P = app+0x4b8 = DAT_1803bab80, .data initial bytes m3.txt; names from the manager property strings dis_mgr.c l.805-1283 and
  the BAML; the P->manager copy function was not read, so the name <-> offset pairing is from use in r_misc.c):
  | P | use (r_misc.c) | .data default |
  |---|---|---|
  | +0 byte | OperationType: UndoXformTransCommit(P+0) and XformBetweenXM(.., move flag) - 1 = Move | 1 (Move) |
  | +1 byte | used at l.4703 / 6371 (NOT DECODED which control; DisplayBoundingBox candidate) | 0 |
  | +4 int | PlacementBy 0 Automatic / 1 At origin on levels / 2 Manual (BAML order; l.6869-7071) - reset to 0 by FUN_180161a30 | 0 |
  | +8 p_3d | start point (active plane origin at start) | plane origin |
  | +0x20 int | Direction 0 X+ / 1 Y+ / 2 X- / 3 Y- (l.4922-4950) | 0 |
  | +0x28 double | Spacing (<= tol -> 25 mm / 1 in, FUN_180161a30) | -1e38 -> 25 / 1 |
  | +0x30 byte | SortByThickness (l.4906, 6454) | 0 |
  | +0x31 byte | UseLevels "Move to Levels" (l.7562) | 0 |
  | +0x34 int | BaseLevel (< 1 -> 1000) | 1000 |
  | +0x38 byte | IncrementLevelNumbers | 1 |
  | +0x39 byte | IncrementLevelsBy (1 = Same thickness: level shared per thickness, name "Thickness = " (sld 2967) + value) | 0 (Solid body) |
  | +0x3a byte | MoveWireframe (sld_get_dependencies moved to the level) | 1 |
  | +0x3b byte | CreateViewsheets | 0 |
  | +0x40 matrix_33 | Plane (view matrix of the active plane) | active plane |
  | +0x88 int | plane id | active plane |
- Per solid (FUN_18015cc10, r_misc.c l.3803): the face = the largest-area planar face with area > 0.001 (FUN_180160300:
  sld_is_surf_planar + sld_compute_area, first of equal areas); its frame sld_get_face_view (sec. 4) with rows 0 and 2 negated (the
  face's outward normal becomes -Z: the face lies down), origin the face's uv-box mid point; X aligned to the face's longest linear edge
  (sld_get_longest_linear_edge, FUN_18015d630) unless that edge is shorter than half the larger of the X / Y extents, else to the longer
  box side; thickness = the Z extent in that frame (sld_solid_extents_3d_view); solids kept in a list sorted by thickness
  (FUN_18015fe90 / FUN_180162e10).
- Placement (Automatic, FUN_18015e550 l.4878): in the plane's view coordinates, the next position = the previous one moved along the
  Direction by |extent|/2 + Spacing (X for X+/X-, Y for Y+/Y-), the new solid's frame -> (position, plane matrix); with Sort by
  thickness a "next to point/edge" packing (FUN_18015ec40, FUN_18015fef0, debug "SolidsDisassembleApp::CalcNextToPoint... Edge has
  already been used.") - NOT DECODED in detail. Commit per solid FUN_1801620b0 (l.7430): XformBetweenXM(solid, from frame, to frame,
  move); levels (UseLevels or At origin): level = BaseLevel (+ counter when IncrementLevelNumbers or At origin), Same thickness reuses
  the level of that thickness; LevelData::setName = the solid's description (or "Thickness = <t>"), level made visible; Move wireframe;
  Create viewsheets (CreateCopySheet named after the level, plane copied).
- Prompts: sld 2965 "Select solid bodies to disassemble:\n - Click to select a single body\n - Window-select to select multiple bodies",
  2966 "Select origin", 2968 "Select solid body to disassemble", 2962 "Select the point to translate to" (Manual).
- Kernel: none of its own (XformBetweenXM = an entity transform; bounding boxes sld_solid_extents_3d_view). Port: a solid transform
  (cui part solid xform) is enough for Automatic without sorting; the sort packing is NOT DECODED.

### 10.4. Position (sld_do_solid_position 0x1801597c0, button 53628)

- App FUN_180157a60 (SolidsPositionApp, a WfMgrApp, vtable 0x1802e82d0); loop FUN_180158f60 (r_misc.c l.1478):
  1. **sld 4205 "Select first mating face"** (FUN_180158e60: get_event 0x2000 = a face) -> frame A = sld_get_face_view(face) (only a
     planar face; else beep Ordinal_2221(0x250)).
  2. Gnomon at A (FUN_180158320, SelRefGnomon 0x1e4f, edit modes restricted): **sld 4206 "Modify mating point or select second mating
     face. Press Ctrl to place a copy"**; the gnomon drags / rotates frame A (origin / translation / axis / rotation edits; prompts 4201
     "Pick new origin position", 4202 "Pick new translation position", 4203 "Pick entity to align to", 4204 "Pick new rotation position").
     Enter finishes; Escape (0x1b) cancels the command.
  3. **sld 4207 "Select second mating face"** -> frame B = sld_get_face_view, then **rows 0 and 2 negated** (X and Z flipped: the faces
     face each other, Y kept), gnomon again (**sld 4208 "Modify mating point, press Enter to finish, or select an additional part to
     mate"**), B rows 0 / 2 negated back for the display and once more for the move.
  4. XformBetweenXM(solid of face A, A, B', move = (event field local_398 == 0) - the Ctrl state; Ctrl -> a copy); the moved solid
     stays selected for the next pair; loop.
- sld_get_face_view (mp_d2.c l.19280): sld_is_surf_planar(face) must say planar; PK_FACE_find_uvbox mid (u, v);
  PK_SURF_eval_with_normal at it; matrix rows = (Sv, Su, N) when the face/surface sense flag (sld_is_surf_planar's 3rd output) is set,
  else (-Su, -Sv, -N) - rows normalised; point x 1000 / 39.37 (part units). The derivative order of PK_SURF_eval_with_normal's output
  (S, Sv, Su vs S, Su, Sv) is ASSUMED from Parasolid's documented layout (NOT VERIFIED against a run).
- Not decoded: the gnomon edit details (CncGaf::GrRefGnomon), XformBetweenXM's internals (mccore).

### 10.5. Colors

#### Storage (the answer to "how is a colour stored")
- **Face colour = Parasolid attribute "CNC/mcColor"** (attdef tag DAT_1803daa84, created in ps_open_parasolids 0x18004d370; formats/
  solid_import_save.md l.16: h4_attdefs.c l.250-256): one int field = the colour index. Set FUN_180050a70 (mp_d5.c): delete any old
  one (FUN_180041c40 = PK_ENTITY_delete_attribs(face, mcColor)), PK_ATTRIB_create_empty + PK_ATTRIB_set_ints(attr, 0, 1, [colour]);
  then the face's entinfo record (FUN_180049740) gets +0x2c = 1, +0x2d = colour (= the n1 record's b2c / b2d bytes in the saved op,
  solid_import_save.md l.76). Clear: the attribute deleted, +0x2c/+0x2d = 0 on the face's records. Get FUN_1800486c0 =
  PK_ENTITY_ask_first_attrib(mcColor) + PK_ATTRIB_ask_nth_int.
- Our XT writer already knows "CNC/mcColor" (formats/occt_xt.md l.53: Options::face_color -> type 9000 int field, owners face/edge,
  first in the face's attribute chain as sample 0104).
- **Op colour = McOperation +0x40 (has colour) / +0x41 (colour index)**: FUN_180265a90 sets 1 / c, FUN_180262fd0 clears +0x40,
  FUN_180263a50 reads. These are the saved op bytes "u8 op+0x40, u8 op+0x41 (ver > 0xf; 0 / 12 in all 303 user ops: NOT DECODED)" of
  formats/solid_history.md l.140 - now decoded: +0x40 = op colour set flag, +0x41 = the op colour (12 with the flag 0 = unused).
- Display order SldGetFaceColor 0x18009bd00 (r_col2.c l.790): 1 = the face's mcColor attribute; 2 = the colour of the op of the face's
  first entinfo record whose kind is not 0x2d/0x33/0x3e/0x44/... (FUN_180263a50 flag set); 3 = the solid entity's colour.
- After a change FUN_1800a1e90 (mp_d5.c): the solid regenerated for display (FUN_1800b2ab0) + rewrite_ent. No undo record found in
  these paths (NOT DECODED whether undo covers them).

#### Change Face (SldChangeFaceColor 0x1801085b0, r_blend.c l.9971; panel solidschangefacecolormanagerview, title sld 896 "Modify Solid
Face Color")
- Panel: Type "Set color" / "Remove color" (local_32a4: 0 Set = default) and a Color button (Select color -> sel_color_dialog on
  **main_color** (the system/wireframe colour, restored at the end) -> Wd_colors). Start colour = main_color.
- Prompt **sld 793** (Set) / **sld 794** (Remove): "Select faces to be set to the current system color: \n- Click to select a single
  face\n- Double-click to select a feature\n- Shift-click to select tangent fillet faces\n- Ctrl-click to select all fillet faces with
  a matching radius" / "Select faces to clear face color: ..." (same list).
- Picks (event 0x2000 face): plain click toggles the face in the list (FUN_1801080c0, highlighted); Shift / Ctrl -> FUN_1801f2ca0
  (fillet chains: tangent fillet faces / same-radius fillets, as Remove Fillets); double click (0x800) -> FUN_1801eb0e0 feature faces;
  Ctrl+A (0x8000 key 0x2f) -> sld_add_all_color_sel.
- Apply FUN_1801081b0: every listed face SldSetFaceColor(face, main_color) (Set) or the mcColor attribute deleted (Remove), then the
  list cleared. Triggers: panel OK (0x322: apply + exit), Apply/OK+New (0x324: apply, continue), Enter (key 0xd: apply; exits when the
  event's flag says so), 0x323 Cancel (list dropped, exit), 0x325 type changed (prompt switched), 0x321 colour button.
- Pre-check: FUN_18011b010 (selection setup) only; no brick requirement (attributes only - model_prep.md sec. 1).

#### Clear All (sld_pick_and_clear_all_color 0x1800d19a0, r_col.c l.22)
- A solid selected in the History tree (FUN_1800bd290 -> tag) -> that solid; else prompt **sld 457 "Select solid body"**,
  select_ents(mask 0x10000 solids, multi). Per solid mc_op_clearAllColor(eptr, 0) (mp_d4.c): every op's +0x40 cleared
  (FUN_180267b70), every record's +0x2c/+0x2d cleared in every op's lists (FUN_180267b10 -> FUN_180262e80: the lists at op+0x44/0x48,
  +0x50/0x58, +0x60/0x68, +0x70/0x78, +0x80/0x88), FUN_180041940(body): mcColor deleted on all edges and faces; the Body op's stored body
  (op type 0xe, FUN_18026e410) the same; display regen + rewrite_ent.

#### Clear Feature / Set Feature (sld_pick_and_clear_operation_color 0x1800d1b50 / sld_pick_and_set_operation_color 0x1800d1d10)
- Set Feature first opens the Colors dialog on **solidColor** (sel_color_dialog(solidColor, 1)); solidColor is restored on exit.
- Loop: prompt **sld 845 "Select solid operation in Solid History Tree or by selecting a face.  Press Esc to exit."**; FUN_1800a7540
  picks a face (-> mc_get_face_op(face) = the op that made it) or an op in the History tree (mc_get_operation(solid, op index));
  Clear: mc_op_clearOpColor (op +0x40 = 0); Set: mc_op_setOpColor(solid, op, solidColor) (op +0x40 = 1, +0x41 = colour); then display
  regen + rewrite_ent(.., 2) + HistDlg_selectOp. Escape ends.

### 10.6 Not decoded (summary)
- PSB_TOPOL_optimise and PSB_BODY_remove_small_entity token meanings (Bodyshop), and any OCCT equivalent (both need user decisions).
- Repair panel's Preview default; validator body; FUN_18029a5e0.
- Disassemble: the Ctrl+Shift mode (FUN_18015d840), the Sort-by-thickness packing (FUN_18015ec40 / FUN_18015fef0), FUN_18015d630's
  X alignment details, P+1 byte's control, the P->manager copy (name pairing inferred from use).
- Position: gnomon editing, XformBetweenXM internals, the PK_SURF_eval_with_normal derivative order.
- Colours: undo of the colour changes; the exact entinfo kind set used by SldGetFaceColor's op lookup (bitmask 0x410001 over kinds
  0x2d..0x43 plus 0x3e/0x44 / 0x33).

## 11. Colors ported (branch mp-colors, 2026-12-05; user decision MP-16 "port per-face display colours next, then the four Color commands")

### 11.1. The data in the part (what was checked)
- XT side (viewer/xt_mesh.c `xt_face_colors`, `xt_set_face_colors`): the face's first ATTRIBUTE whose ATTRIB_DEF identifier is "CNC/mcColor",
  its INT_VALUES[0] low byte (FUN_1800486c0). The patcher does what FUN_180050a70 / FUN_180041c40 do to the body: every mcColor attribute
  of the face unlinked from the owner chain and the definition chain (POINTER_LIS_BLOCK of BODY.attribute_chains) and dropped with its
  INT_VALUES; a set adds one ATTRIBUTE (node_id = BODY.highest_node_id + 1) at the head of the face's chain and of the definition's chain,
  the definition (ATTRIB_DEF type 9000, actions [0,0,0,0,3,6,0,0], owners face + edge, fields [int] + ATT_DEF_ID) created with the first
  one and appended to the list. Layout taken from Mastercam's own data: Solids_6 EXERCISE.mcam sld_39 (9 faces coloured after the solid
  was made: node_ids 2530..2538 = the highest, mcColor first in each face chain, the newest at the head of its type chain, the list
  [mcEptrPtr, mcColor]). Ours [inferred]: a definition whose last attribute goes is removed from the list (no corpus body without a
  coloured face has the definition); deleted node indices are reused. Edges: the patcher reads / writes face colours only (Mastercam's
  commands set faces only; FUN_180041940's edge clear has nothing to clear in the corpus - NOT VERIFIED for other parts).
- Records: the face's McEptr record +0x2c = 1, +0x2d = colour (the serialized record's last two bytes b2c / b2d). A brick's (op 0 a
  SldBodyOp, then only SldToolPOps) face record = op 0's n1 record nedges + p for the face at list position p (xt_body_order; formats/
  surface_selection.md 7.10). A history solid's: the record the replay names the face with (viewer/sld_names.cpp) [ASSUMED to be
  FUN_180049740's chain head] (MP-22).
- Op colour: the McOperation base's last two bytes (+0x40 flag, +0x41 colour; read FUN_180263a50, set FUN_180265a90, clear FUN_180262fd0
  keeps +0x41).
- Oracle tools/tests/sld_color_test.sh (sld_color_test.cpp) over the 33 corpus parts that name CNC/mcColor (2026-12-05): 65 solids read,
  11 with colours (+7 whose XT schema - Parasolid 29+ of 2018 parts - is not shipped: not read). XT coloured faces 135 = coloured records
  135; on every one of the 11 solids the colours of the coloured faces equal the coloured records' colours (multiset); face by face: 51
  of 51 records mapped (bricks: 3 solids, 42 faces; the 4 history solids are not replayed by sld_names: their 84 faces are checked as
  multisets only); patch round trip (every colour removed, then set again: the same colours on the same faces, xt_occt reads both) 11 / 11;
  brick writer (the body written as a brick with the colours, read back: colours per TopExp face, and the records of the op copy) 8 / 11 -
  sld_7189 (TUTORIAL #3 MULTIAXIS, in the .mcam and the .mcx-9: 2) is not read by xt_occt at all, sld_54 (IMPELLER) has one revolved face
  whose written box centre is not the nearest to its own (the XT writer's surface box; the colours are equal); 8 written XTs are not
  re-read by xt_occt (tolerance), so on those the face-to-face check is skipped and the colour lists / records are compared. The XT bytes themselves (xt_canon.py, 2 solids): every
  geometry double bit-equal, only node indices and the attribute chain order differ (chains are unordered, ref p.3).

### 11.2. Display (scene.c)
SldGetFaceColor's three tiers per face: 1 the face colour (XT: the mesh's face order = FACE node order; brep solid: Solid.fcol in TopExp
order), 2 the colour of the face's op when its +0x40 is set (core_ui cui_mpcolor.c face_opcol: a brick's op 0; a history solid through the
record of 11.1, kinds 0x2d / 0x33 / 0x3d / 0x43 / 0x3e / 0x44 - where the decomp steps to the next record of the face's chain, not kept here
- fall to tier 3), 3 the solid's colour. A coloured solid is drawn face by face (draw_tris splits its runs at face ends).

### 11.3. Save, session, project
- XT solid: the commands patch Solid.xt / ops_raw and set Solid.cedit; the save rewrites the SOLIDXMT tail like an edited history (hedit)
  but keeps the stored SOLID_ID box (mcam_saveops.c).
- Brep solid (imported / Model Prep result): Solid.fcol / opc; the brick save (cui_sldsave.c add_imported -> mcam_saveops.c
  sld_brick_colors) colours the SOLIDXMT XT and the SldBodyOp copy (PK_ENTITY_copy keeps attributes) - the writer's FACE nodes are in TopExp
  order (occt/occt_xt.cpp) - and the records b2c / b2d (FUN_1802656b0 calls FUN_1800486c0 per face); Set Feature sets the body op's
  +0x40 / +0x41.
- The project file (cui_doc.c): SOLIDCOL name xtbytes opsbytes + CH hex lines; OCCCOL name opc n colours (ours).

### 11.4. Through the solid ops
- Remove History (FUN_1800fa860: PK_ENTITY_copy_2 keeps attributes): the new brick gets the face colours (mpc_carry); op colours are not
  carried (the history is gone).
- Mastercam's other ops keep colours by the attribute class (class 6: split = propagate, merge = combine, change / transform = do nothing,
  XT ref p.100): a Model Prep edit, a Boolean target's surviving faces keep theirs; FUN_180277340 (Boolean regen) and FUN_180284870
  (Pattern) call FUN_180041940 on the tool bodies (tool face colours dropped); a regen re-applies colours from the records (FUN_1802662c0).
  Here: the Model Prep kernels (viewer/sld_modelprep.cpp, sld_mpedit.cpp) run on OCCT without face history: their result drops the
  colours (NOT PORTED, MP-19); a history regenerated here (cui_pedit.c) rebuilds the XT from OCCT: its colours are not re-applied (MP-19).

### 11.5. The commands (core_ui cui_mpcolor.c; ribbon 53629-53632, the Solids manager's Model Prep submenu)
- Clear All: the solid of the Solids manager's selected row (FUN_1800bd290), else prompt sld 457 and solid picks + Enter (select_ents mask
  0x10000); per solid mc_op_clearAllColor: faces' mcColor, every record's +0x2c / +0x2d, every op's +0x40, the Body op copy's colours
  (sld_op_write splice).
- Change Face: the panel "Modify Solid Face Color" (sld 896; Type Set / Remove, Color button -> the Colors dialog on main_color, restored at
  the end), prompts sld 793 / 794, a click toggles a face (FUN_1801080c0), Enter / OK+New apply and continue, OK applies and ends, Cancel /
  Esc drop the list. NOT PORTED: Shift / Ctrl-click fillet chains (FUN_1801f2ca0), double-click features (FUN_1801eb0e0), Ctrl+A
  (sld_add_all_color_sel, NOT DECODED); a solid made in this session (MP-20); a history solid whose face record the replay does not name
  (refused per solid, MP-21).
- Clear Feature / Set Feature: Set opens the Colors dialog on solidColor first (restored at the end); prompt sld 845; a face pick -> its op
  (mc_get_face_op: record kinds 0x3e / 0x44 name another solid - refused) or a Solids manager op row; +0x40 cleared / +0x40 = 1, +0x41 =
  solidColor. A brep solid's op = its one SldBodyOp (Solid.opc).
- Undo: one step per apply (ours, MP-18; Mastercam's paths push none - NOT DECODED).
- Script steps: mp:clrall | chface | clrfeat | setfeat, mpcpick:x,y,z, mpcface:S,F, mpcop:S,K, mpctype:0/1, mpcbtn:CODE, mpcenter, mpcdump, mpcsmsel:KIND,IDX
  (a Solids manager row selected). Scenes (tools/tests/solid_scenes.txt mpc_*): Change Face set + save + reopen (cube), Remove + undo /
  redo, Cancel, Clear All by pick (TUTORIAL #6, brick) + undo / redo + save, Clear All on the tree-selected solid, Set / Clear Feature on
  Solids_6 EXERCISE (history; its op 1 face pick refused, MP-21) + save, Remove History carrying the colours then Change Face / Set Feature
  on the brep brick + save (sld_brick_colors), the project file (SOLIDCOL).

