# Solids > Create > Rectangular / Circular Pattern (2026-11-25) - port status

Sources: formats/occt_3d_plan.md S16 (the panels' BAML: rect = Name, "Solid body boss" / "Solid body cut", Target, Selection, Results, Direction 1 / 2 (Instances, Distance, Angle, Reverse, Both, "Relative to direction 1"); circ = Instances, Center point,
Full circle / Arc, Angle, "Limit to total sweep angle", Reverse; sld 2002-2005, 2051-2055; `sld_pattern`, `PK_FACE_instance_tools`, SldPatternOp). The first port was rebuilt from the panel; the instance transforms were decompiled afterwards (below).

## Port
- Commands (ribbon Solids > Create > Rectangular / Circular Pattern, FTs sld_pattern_rect / sld_pattern_circ; the Solids menu) on the Boolean's pick code (core_ui cui_fillet.c, FL_PATR 8 / FL_PATC 9): pick the target body, then the source body(s), End Selection;
  the panel: Name, Type "Solid body boss" / "Solid body cut"; rect: Instances / Distance / Angle (degrees from +X, in XY) for Direction 1 and 2; circ: Instances, Center X / Y (the axis is +Z), Angle (the step) or Full circle.
- Every instance is a moved copy of the source bodies (the instance counts include the one at the source's own place); all copies are united to / cut from the target in one Boolean (`ocs_moved` + `ocs_boolean`); the sources become hidden tool bodies.
  A result that would be disjoint or destroy the target: "Failure generating boolean operation." (the Boolean's own messages are not shown). Limit 512 copies.
- The feature: FilFeat.pat[8] (project lines CHAMFER 8 / 9 ... + XPAT). Tests: tools/tests/pattern_scene.sh (closed forms 46000 / 54000 / 42000 / 46000 / 48000, refusals, undo / redo).

## Settled 2026-11-25 (the instance transforms: FUN_1800e4400 rect, FUN_1800e3fa0 circ)
- rect: n1 x n2 instances (i, j); direction k = (distance k, 0) rotated by angle k in the construction plane (angle 2 + angle 1 with "Relative to direction 1"); mode 1 reverses a direction, mode 2 (Both) repeats it negated; (0, 0) is skipped when params[0] == 1.
- circ: step = 360 / n (full circle), else the angle, or angle / (n - 1) with "Limit to total sweep angle" (n >= 2); Reverse negates; instance 0 (angle 0) skipped when params[0] == 1.
- Ported: all of the above for the body boss / cut case (the instance at the source's own place included, as params[0] != 1); the panel's checkboxes (FilFeat.pat[6] bits). Closed forms in pattern_scene.sh.

## NOT done
- Feature (face) patterns (PK_FACE_instance_tools; which params[0] value is which is read only as "== 1 skips the original"), Manual Pattern, Results / instance suppression, patterns in a construction plane other than Top, the initial values, names and validator texts.
- Writing a new SldPatternOp is not ported: the target is saved as a brick. Qt app only.

## Checked against the original resources (2026-11-25: strings + BAML)
- Names 878 "Rectangular Pattern" / 877 "Circular Pattern" (876 Manual); prompts 879 "Select the target body for the pattern operation.", 880 "Picking tool bodies to pattern...", 881 "Use dialog to modify the pattern settings."; validators 2002-2005 (rectangular:
  target body, result, instances at least 1, distance at least 0) and 2051 / 2053 (circular: a solid feature, instances greater than 0). Circular panel: Full circle / Arc, Angle, "Limit to total sweep angle", "Reverse direction", a Results list.
- The original selects "one or more solid **operations** or tool bodies" (sld 883) and refuses tool body operations (882): the port patterns bodies only.

## Impression (2026-12-05, branch sld-impat): PORTED
Decompiles (Ghidra ghidra_sld, not committed): ~/mastercam-re/work/sldimpat/imp_range.c (0x18023b7b0..0x18023dc00), misc1.c / misc2.c
(FUN_1800ba300, FUN_18000b800, FUN_18000b140, sld_find_extreme 0x1800b77e0), dis_bd10.txt (FUN_18023bd10's disassembly), mem1.txt
(MemDump 0x1803bacb0), psk_boolopts.s / psk_sel.s (pskernel's PK_BODY_boolean_o_t / selected_topolset printers 0x10354c60 / 0x103557a0).
Help: mcsolids/Solids_functions/Solid_Impression.htm.

The command (FT `SldImpression` 0x18023da70, ribbon 53589): SolidsImpressionApp (ctor FUN_18023b7b0 over SolidsNoHistAppBase FUN_1801dfb60,
vtable 0x180304a10), the common loop FUN_1801e0810: slot 6 FUN_18023ba70 = the selections, slot 7 FUN_18023b9d0 = the build. No panel, no
history op: the result is a NEW brick solid (sld_import_add_mc: one SldBodyOp) with description sld 510 "Impression"; the picked solid is
not changed.
1. Chain (FUN_18023c190): chain_1(sld 507 "Select chain for solid impression"). Esc / no chain: the command ends. FUN_18000b140 = every chain
   planar (get_chain_plane, each entity within nc_tol), else message_box_ok(sld 657 "Operation requires planar chain set.", caption sld 201
   "Error Processing Solid"); then the FIRST chain closed (CHAIN+8), else sld 508 "Chain must be closed for creation of a solid impression"
   (caption 201). A message: unselect_chains, free_chains, the command ends.
2. Solid (FUN_18023c250): the Solid Selection dialog 1413 (FUN_1801332b0 with DAT_1803bacb7 / b8 / b9 = 01 01 01: Body, Face, Edge on),
   SetCollectHitPointData(1), sld_array_pick(bodies, faces, NULL, .., prompt sld 509 "Select the solid body to imprint or a face on the solid
   body to signify the maximum extrusion distance for the imprint"). A body: its first body, the faces list emptied, the pick point = the hit
   point (FindInHitPointMap). Else a face: body = PK_FACE_ask_body(face 0), pick point = FUN_1800ba300(face 0) = the face's point at the centre
   of its uv box (PK_FACE_find_uvbox, PK_SURF_eval; x1000 / x39.37 to part units). Esc / nothing: the command ends.
3. Build (FUN_18023b9d0, one undo transaction; a failure = UndoTransTerminate):
   - FUN_18023bb10: n = chn_get_normal(chain 0) (failure: the active view's Z row), unit; C = FUN_18000b800(chain 0) = the first non-point
     entity's start in the chain's direction; n negated when (pick point - C) . n < 0.
   - FUN_18023bd10: sld_find_extreme(solid, faces (empty = all), n): PK_FACE_find_extreme per face in the view find_view_k(n) gives
     (formats/bbox_toolplane.md A; the view's k may be -n, then the point comes back negated); depth = |z_C - z_E| when viewZ . n >= 0 else
     |z_C + z_E| (disassembly 18023be8d..18023beb5) = |n . E - n . C|; depth <= tol_exref -> 1.0.
   - FUN_18023bf10 -> FUN_18023d3b0: the chains extruded (FUN_1800d38f0, ops version 0x1c) with SLD_EXTRUDE_PARAMS Create / Distance = depth /
     vector n, trim / reverse / both / split / draft / thin off; ps_sort_multiplane_chains_for_sheets failure -> sld 337 (caption 201), open
     chains -> sld 680; exactly one body must come out (local_168 == 1), else no result and no message. FUN_18023cd10: the prism's start cap
     = its face named 0x38 whose first edge is named 1 / 2 / 3 / 0x10 (formats/solid_history.md 3.2).
   - FUN_18023cfc0(prism, solid): neither a sheet (else no result, no message); copy = PK_ENTITY_copy(solid); PK_BODY_boolean_2(prism, 1,
     &copy) with function 0x3e1e (subtract), merge_imprinted 1, fence 0x4724, check_fa 0x5529, default_tol 1e-5, selected_topolset {target_select
     0x627c, tool_select 0x627c, split_action 0x622a}; when FUN_18023ce50 finds the prism's solid region (exactly 2 regions: region[1]) and the
     help point = (FUN_1800ba300(start cap) + n x tol_exref) / scale: select_type 1, one selector = that region, one help point, target_select
     0x627b [inferred: keep the piece of the target at the help point]. Report 0x5495 -> sld 559 (caption 553) / the failing edges
     highlighted; >= 2 bodies -> sld 671 "Boolean remove operation would result in a disjoint body," (caption 201); one body = the result.
   - FUN_18023c040: sld_import_add_mc(result), sld_set_description(sld 510), HistDlg remove / readd.

Port (viewer/core_ui/cui_sldimp.c; kernel viewer/sld_modelprep.cpp mpk_extreme / mpk_face_uvmid / mpk_impression):
- The chain through the shared Chaining dialog (chain_begin_geo + imp_chaining, cui_geo.c hands OK / Esc back, as Analyze 2D Area); the checks
  657 / 508 with ex_chain_plane. The pick and Enter run in cui_modelprep.c's frame (MP_IMPRESS): a click takes a face while the Face toggle
  is on, else the body (SLN-10); a session body is read as Hole Axis reads it (no history dialog).
- The prism: the extrude's grouping (feat_ocs_groups, Sweep path = any plane) and ocs_extrude Create with g.dir = n, dist = depth.
- The selective boolean: BRepAlgoAPI_Cut(prism, solid), UnifySameDomain, the solid holding the help point (BRepClass3d_SolidClassifier) is
  kept (SLN-12). The start cap: the planar face of the prism whose vertices lie in the chain plane (SLN-11). sld_find_extreme: the faces'
  tight boxes (BRepBndLib::AddOptimal) in a frame whose Z is n (SLN-13).
- The result: a new brick (mp_new_solid: main level, solid colour, description "Impression"), one undo step (U_MODELPREP); saved as every
  brick (cui_sldsave.c add_imported: one SldBodyOp).
- Script steps (ours): imp, impchain:N, impchainok, impchainesc, impline:x0,y0,z0,x1,y1,z1, mpset:impface= / impbody=, then mppick / mpface /
  mpok. Scenes imp_* in tools/tests/solid_scenes.txt (closed forms below).

Oracle: no Impression in the corpus (it leaves no op; a saved Impression is a plain brick). Closed forms (scenes imp_*), block 100 x 50 x 10:
- chain rectangle 40 x 30 at z 15, body pick: depth 15, result the slab 40 x 30 x 5 = 6000;
- the same chain, the top face picked: depth 5, the same slab = 6000;
- chain 120 x 30 at z 15 over the block's ends, body pick: slab 120 x 30 x 5 + two end pieces 10 x 30 x 10 = 24000 (one piece);
- open chain: sld 508; a part solid (test-cube-10mm): see the scene; saved and reopened (one SldBodyOp, the same volume).

## Replay of a stored Circular Pattern of features (2026-12-17, branch solid-edit; viewer/occt_solid.cpp ocs_pattern_replay, sld_names.cpp replay_pattern)
Decoded from mcgeomsld.dll (Ghidra project ghidra_sld): SldPatternOp vtable 0x18030bc08, slot 25 (regen) FUN_180284870, slot 27 (modify) FUN_180283f70,
sld_pattern 0x1800e7ae0, FUN_1800e6330, FUN_1800e4ad0, FUN_1800e5470, FUN_1800e3fa0.
- P+0 == 1 (features): op +0x198 holds the patterned ops' ids. At every regen the tool solids are made again from those ops (FUN_1800e4ad0: types 0 / 1
  Extrude FUN_1800e5470, 3 / 4 Revolve FUN_1800e5960, 6 / 7 Sweep FUN_1800e6090, 0x15 / 0x16 Loft FUN_1800e5720), the stored ones (op +0x188) deleted.
  Tool data +8 = the op is not a Boss -> subtract, else unite.
- Per tool, in order: PK_FACE_instance_tools with all the transforms. Instance 0 (the feature itself) is not in the list; the numbers in op +0x1a8 are
  left out (FUN_1800e6330's first loop). Transforms: FUN_1800e3fa0 (above, "circ").
- Names: a new face = 0x55, ref1 = the record of the face it copies, found by content (kind & 0x7ffffff, both refs) in the op's n1 list, nearest box
  centre first, each record once, then in its n2 list; ref2 = the transform's number. The new faces' edges lose their names; at the end every edge
  without a name = 0x54, refs = its two faces. No n2.
- Port: only Circular patterns of Extrude Cut / Boss ops (the only ones in the corpus). **Checked:** ops 3 (a Cut) and 6 (a Boss and two Cuts) of both
  main solids of TUTORIAL #1 TURNING TOOLPATHS give exactly the stored names (27 and 24 records). Op 17 (51 records)
  too, since the spline chain of op 11 and the Booleans 12 - 15 replay (solid_history.md 10.14).
- Editing the Pattern op, and an op a Pattern repeats: solid_history.md 10.14.

## Manual Pattern (2026-12-05, branch sld-impat): DECODED, NOT PORTED (the ribbon button 53592 stays greyed)
- FT `sld_pattern_manual` -> sld_do_pattern 0x1800e84b0(2): DAT_1803b9848 = 2; SolidsPatternApp (ctor FUN_1801b0940, vtable 0x1802f6f18:
  [3] start FUN_1801b1ae0, [4] loop FUN_1801b15c0, [5] end FUN_1801b1370, [6] FUN_1801b2430, [7] FUN_1801b47d0, [8] FUN_1801b1c70; run
  FUN_180165170). SLD_PATTERN_PARAMS (0x90) at app+0x228 from the session statics DAT_1803e9490 (bss zeros): P+0 0 body / 1 feature, P+8 the
  kind (2), P+0x10 / 0x28 / 0x40 the active view's X / Y / Z rows. Name sld 532 "Manual pattern"; panel SolidsManualPatternManagerDialog
  FUN_180192170, title sld 876 "Manual Pattern" (BAML solidsmanualpatternmanagerview: Name, Type "Solid body boss" / "Solid body cut",
  Target + Select, Selection (Add / Reselect All), Results (Add / Remove Selected Instances), Advanced: Automatically preview results,
  Preview). Loop prompt sld 890 "Create a pattern by adding instances to Results." while Results is empty (app+0x370 == 0), else 881.
- Results > Add (FUN_1801b2b60 -> FUN_1801b3c90): get_event prompt sld 797 "Select base position"; then a loop with a rubber band from the base,
  prompt sld 798 "Select position for the new instance or press Enter."; Enter / Esc end it; a point within tol of the base is ignored; else
  PK_TRANSF_create_translation((p - base) / scale), PK_TRANSF_ask -> SLD_PATTERN_MANUAL_TRANS (0x98: the 4x4 matrix, 16 doubles, + the base
  point) appended to app+0x360; with Automatically preview, sld_pattern(.., preview) at once; the panel's count updated.
- Validator FUN_18022cf30: sld 2001 (the name), 2054 "Manual pattern requires at least one solid feature" (Selection empty), 2055 "Manual
  pattern requires at least one result" (Results empty).
- sld_pattern 0x1800e7ae0, kind 2: FUN_1800e41f0 = the instance transforms: params[0] == 0 (body) first the identity (the source in place),
  then PK_TRANSF_create of each manual matrix; then FUN_1800e6330 as rect / circ (copies united / cut). The guard: kind 2 with params[0] == 1
  needs at least one manual transform.
- SldPatternOp (type 0x1f; ctor FUN_180283970, vtable 0x18030bc08; size slot 19 FUN_180283ec0, read slot 20 FUN_180284540, write slot 21
  FUN_1802854d0, replay slot 27 FUN_180283f70 -> sld_pattern): McSldEntOp, P (0x90) at op+0xf0, i32 n + tool body eptrs (8 bytes; 4 in old
  files), i32 n + ints (op+0x198: the patterned feature ops' ids when P+0 == 1), i32 n + ints (op+0x1a8), i32 n + SLD_PATTERN_MANUAL_TRANS.
  Circular P (FUN_1800e3fa0): +0x58 / +0x60 centre, +0x68 i32 instances, +0x70 angle (deg), +0x78 full circle, +0x79 limit to the sweep, +0x7a
  reverse. tools/sld_hist.py rd_pattern reads it: the corpus has 18 SldPatternOps (the TUTORIAL #1 TURNING parts, 6 files x 3): all
  Circular feature patterns (P+0 = 1, kind 1, 4 instances, 90 deg), every record read to its end. No Manual Pattern op in the corpus.
- What remains for the port: the command on the pattern framework (cui_fillet.c FL_PATR / FL_PATC: a third kind with a variable list of
  translations in FilFeat and in the project line), the panel (Results list, Add = the base / position picks with the rubber band, Remove),
  the validator texts, the closed-form scene. The existing rect / circ port saves the target as a brick (no SldPatternOp is written); the
  feature (P+0 == 1) case is not ported for any kind.
