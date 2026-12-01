# Delete of a part solid (2026-11-23; mastercam.dll / mcgeomsld.dll / mccore.dll 2017 builds of 2016-05-27, addresses as in the notes)

## Decoded
- Home > Delete Entities / the Delete key: mccadutil `delete_entities` -> mccore `delete_all_by_mask(4 selected, 0x1f1fff, 0, 1)` (formats/align_geo.md 1.1).
  The mask 0x1f1fff has bit 0x10000, the SOLID entity type: **selected solids are deleted by the same command as geometry**.
- Per entity `delete_ent` (mccore @180294860, decomp/mccore_delete_ent.c l.~192): type 0x10000 -> `sld_del_blank_solid(ent, blank_flag, really)`;
  and when really deleting, `sld_delete(ent, 0)`, after which the generic record removal runs (PurgeDbEnt ...).
- `sld_delete(ent *solid, char keep)` (mcgeomsld @1800b2d50, decomp/sld_delete.c):
  1. if solid flag +0x70 & 4 (the solid is a Boolean TOOL solid, sld_solid_is_tool): walk the SOLIDS array (DAT_1803e8128: +8 data
     DAT_1803e8130, +0x10 count DAT_1803e8138 - the array step 3 erases the solid from) backwards; for every other solid whose history
     (ent +0xb0, a live McOpsFile: FUN_18002a5a0) has an op naming this solid (FUN_18026b260(opsfile, eptr, 1): the ops' vtable +0x28 -
     SldBooleanOp FUN_1802770f0 = the tool list +0x98 / count +0x90, also SldPatternOp / SldTrimOp; the op is marked dirty) ->
     `mc_delete_operation(that solid, op index)` = FUN_180267ed0 removes the op from THAT solid's history (index 0 refused, message 0x11c).
     **Corrected 2026-11-29** (re-decompiled, ~/mastercam-re/work/sld_delete_2026-11-29/sld_delete.c): this loop was first read as "the operations (toolpaths)
     referencing the solid"; it is the Boolean-tool case only (section 11). Toolpaths go through the generic path (section 12);
  2. `mc_delete_opsfile(solid)` (its McOpsFile history, formats/solid_history.md);
  3. the solid's eptr leaves the solids array (FUN_1800988a0 erase);
  4. a Parasolid body (+0x68 != 0): `PK_ENTITY_delete`; with keep == 0 the tag is zeroed and the entity rewritten (rewrite_ent).
- `sld_remove_solid(DB_LIST_ENT*)` @1800c58b0 is the history-dialog variant (mc_delete_opsfile, solids array erase, FUN_18009f780).
- mastercam.dll GrSolid side: `DeleteFromGrSolidList` @18031ee20 / `DeleteGrObject` @18031eeb0 / `RemoveFromGrSolidList` @180326ef0 only drop the display object
  (GrDisplayList::DelObject / UnlinkObject on +0x45d0 of the GAF app object DAT_1809a8578).

## Ported (viewer/core_ui/cui_sel.c sld_part_delete / sld_delete_selected; undo U_SLDDEL in cui_undo.c)
- Selected part solids (whole-solid click, cui_chain.c sld_sel_*) are deleted by Delete / Home > Delete Entities; one undo step; Delete key gate
  also fires when only a solid is selected.
- A deleted solid keeps its index (ops reference solids by F.solids index): its XT / BRep move to Solid.*_bak, `deleted = 1`, nothing reads a
  geometry-less solid (display skips it, pickers / snaps / manager see none). Undo / Redo move them back.
- Writer (mcam_saveops.c): the solid's SOLID_ID (cls 0x10000, idn +0x34), SOLIDXMT (cls 0x20000, name +0x68) and the SEG_SOLID_TAIL (XT + trailer +
  history) are dropped; the reopened part has the same ops / tools and no solid. Project file: `SOLIDDEL sld_N`.
- Test: tools/tests/solid_delete_test.sh (test-exports/tram-contour.mcx-9) - delete / undo / redo, saved part, reopened part.

## NOT PORTED / open (user_decisions SD-1, ASSUMED - superseded 2026-11-29, section 12)
- ~~Step 1 ported as "the operations that reference the solid are deleted (ops_delete_list, Undelete)"~~: a misreading (step 1 above). Since
  2026-11-29 the operations are NOT deleted: they are marked dirty as validate_toolpath does for any deleted associated entity (section 12).
- Solids made in this session: selected and deleted since 2026-11-29 (section 9).
- sld_del_blank_solid and the blanked-solid case (a solid blanked with sel bit 0x100) NOT DECODED; the solid manager row / history dialog refresh
  after a delete reads the solid list (managers.cpp lists geometry-less solids until the next refresh).
- Dependent curves of the solid (sld_ok_to_delete_curve prompt) are the reverse direction (deleting a curve a solid uses) and unchanged.

## 4. Select All with solids (plan item 3, same day)
- Ctrl+A / Edit > Select All = mccore `SelectAllMask` @1804ebd10: `get_current_sel_mask` (@180657590) -> `FUN_1804e8520(mask)` -> `set_clr_sel_bits_sm(4, 0, 0, 1, mask, 1, 0)` over every
  entity `ent_matches_mask` accepts (Ctrl held: the toggle branch). Default mask type bits = 0x1f1fff, which includes the SOLID type 0x10000, so **Select All
  selects every visible part solid whole** (decomp/mccore_selectall.c). Ported: `sel_all` (cui_sel.c) selects the live, level-visible part solids.
- Delete after Select All is one undo step: the deleted solids ride in the entities' U_ENTS_DEL record (URec.sl). Test: solid_delete_test.sh "select all".
- NOT DECODED: the blanked-solid case (sel bit 0x100) and the Ctrl-held toggle branch of FUN_1804e8520 for solids.

## 5. The general-selection click and its modifiers (plan item 4; decoded, mostly NOT ported)
`FUN_1804e4550` (mccore @1804e4550, decomp/mccore_click2.c) = the selection button-down handler. Modifiers by GetAsyncKeyState: Ctrl 0x11, Shift 0x10, Alt 0x12; any of
them resets the selection lock mode (set_sel_lock_mode(0)). Lock mode (get_sel_lock_mode): 1 add, 4 toggle, 5 chain-from-3D-point (FUN_1804e8920), 3 / 6 window.
Normal mode (0), nothing held and no window in progress (*DAT_1813f5f38 == 0):
- solids: `GetSolidSelectionPickMask` + `SelectEntsOrderedSldMask` non-zero -> `FUN_1804e0390` (the solid face / body pick), else `FUN_1804dff70` (entity under the cursor,
  decomp/mccore_click.c) then `FUN_1804e8d50` = toggle the entity's selection bit 4 via FUN_1804e78f0 (the whole-solid click already ported);
- **Shift + click**: FUN_1804dff70 -> `FUN_1804e8d30(ent, pos)` -> FUN_1804e7400(ent, pos, on/off) (a pick with a position: the chain selection); on empty space
  map_cursor_to_3d -> FUN_1804e8920 (builds a CHAIN, CHAIN_HASH). For a solid this is its plain toggle - chains do not apply;
- **Ctrl + click**: no entity pick. Falls through to the window-selection start: FUN_1804e7890 (state 1, start point, highlight_GS_Mode(2), setSelectWinPoly(1)); the drag
  then selects by window / polygon; FUN_1804e2aa0 resets it. Ctrl + Shift: nothing.
**Shift + click PORTED 2026-11-29** (branch xf-translate-fix; user report "I hold Shift and select all the lines ... translate -30 but it only moves one line": the
Qt click ignored Shift, so a Shift + click selected the one line). FUN_1804e7400 -> FUN_1804e7440 decompiled (~/mastercam-re/work/xf_shift/, mccore): only an entity of
type mask 0x8f; chain_plane_filter = ces_plane_filter (config 6015), chain_ignore_depths = ces_ignore_depths (6016), in_chaining, colour / level masks DAT_1813c4cb1 / cb2,
chain_sel_mask = the selection mask with DAT_1813c4cbc & 0x8f; FUN_1801ddfb0(eptr, t, hash, 0) -> FUN_1801daec0 (add_chain's single chain from the entity); then
FUN_1804e80e0(chain, on) = set_clr_sel_bits_chains_sm: bit 4 set on every chain entity when the picked one was unselected (FUN_1804e8d30's bit-4 test), cleared when
it was selected. Port: core_ui `sel_shift_chain` (cui_sel.c, cam_chain = the add_chain port, cam_chain_all on), called by the Qt click (mainwindow.cpp viewClick) with
Shift and neither Ctrl nor Alt held - the general selection and select_ents' prompts (Transform's selection) alike, as both run this click. Tests: wf scenes
xf_shift_chain / _prompt / _toggle / _open, xf_noshift_one (test event `F:mods:shift`). 2026-11-30 (branch chain-masks, formats/chaining.md "Shift + click in
the general selection"): the colour / level filters come from the general selection's mask (get_current_sel_mask before in_chaining: cleared here, no filter);
the partial-chain state DAT_1813fb410 decoded and ported (its switch is always on: set by the static initializer, never written) - a second Shift click on
another entity of the chain just picked cuts it; Shift on empty space (FUN_1804e8920: the Area chains at the point) ported. Still: a point entity is
toggled as a plain click.
**The window in select_ents' prompts (2026-11-29):** select_ents (mccore @180611c70, ~/mastercam-re/work/xf_shift/xf_selents.c) runs the general
selection's pump FUN_1804e50a0 (thunk), so its prompts take this click and its Ctrl + drag window too; ported for Transform's selection prompt
(cui_xform.c xf_window_ok, sel_window_idle; Stretch keeps its own dbselwin_stretching window). Scenes xf_prompt_ctrl_window / xf_prompt_drag_window.
**Plain drag window (ours, user decision XF-2, APPROVED DEVIATION):** a left drag with no modifier that starts on empty space (pick_entity_gs
finds no entity or solid at the press) draws the same window once the mouse has moved 4 px (viewwidget.cpp pendWin); a press on an entity
stays a click. Scenes sel_drag_window / sel_drag_on_ent.
So "Ctrl+click adds a solid to the selection" is NOT what Mastercam does; the missing piece is **window selection in the general selection** (rubber band; modes Inside /
Intersect ... as the chaining window, formats/chain_window.md), including solids in it. NOT PORTED - needs the window state machine (FUN_1804e6750 / FUN_1804e0780 / the
drag handler) decoded first; parked.

## 6. Solid face colour (plan item 5; partly ported)
`SldGetFaceColor(face tag, uchar &colour)` (mcgeomsld @18009bd00, decomp/mcgeomsld_grsolid_color.c) returns where a face's colour comes from, by precedence:
1. **face attribute** (result 1): `FUN_1800486c0(face, &c)` reads a colour set on the Parasolid face itself;
2. **history operation** (result 2): walk the face's op references (FUN_180049740 list; entries 0x2d / 0x33 / 0x3e / 0x44 ... switch the current solid), `mc_get_operation`, and
   `FUN_180263a50(op, &c)` = the colour that operation gives the faces it made;
3. **the solid entity** (result 3): `ps_get_eptr(PK_FACE_ask_body)` -> get_ent_from_eptr -> ent +6 (the SOLID_ID record's colour = Solid.color).
Ported: tier 3 only - scene.c `solid_tri_color` / `draw_tris` draw each part solid's triangles in its own Solid.color (config 5052 stays the colour of solids made here and of
user bodies; new solids take it at creation, so a part whose solids are colour 8 draws as before). Tiers 1 and 2 NOT DECODED (FUN_1800486c0 / FUN_180263a50, the face attribute
name and the op colour field).
**Verified visually 2026-11-23 once sch_26105 was installed (formats/mcam_2020.md): `sldcolor:0,10` turns bracket4-dashed's body green. (Earlier note: the corpus parts (test-exports, user parts) were saved with Parasolid schema `SCH_2700142_26105`; the 2017 install media only ships schemas up to ~25xxx
(sch_*.s_t1 in Data1.cab, extracted to ~/mastercam-re/schema as .s_t), so solids cannot be meshed on this machine ("Parasolid schema file not found"). Test step `sldcolor:N,C` sets a
solid's colour for when a schema is available.

## 7. General-selection window (plan item 4 follow-up; ported 2026-11-23)
FUN_1804e6750(p1, p2) (decomp/mccore_winsel.c): scrn_to_uu both corners; get_current_sel_mask; clear bit 0x400 on every entity (set_clr_sel_bits(0, 0x400, .., 0x1f1fff));
`mark_window_sm(p1, p2, 0x400, 0, mask, 0, GetWindowSelectMode(), &flag)`; when something was marked `MCInputDef::SetSelectedEntitiesBIT(0x400)` and the marks are turned into
selected entities. The window modes are the chaining window's (win_sel_mode 1..5 Inside / In + Intrs / Intersect / Out + Intrs / Outside).
Ported: Ctrl + left drag in the view with no command running (`sel_window_idle`) draws the rectangle (viewwidget selWin) and on release `sel_window_done` adds the entities
`window_select` returns (the chaining window's code). Test: solid_delete_test.sh "general selection window" (test step `selwin:x0,y0,x1,y1`).
NOT PORTED: part solids inside the window (mark_window_sm's solid test NOT DECODED); Ctrl + Shift / Alt variants (polygon window: lock modes 3 / 6, FUN_1804e8790);
the exact rubber-band look; not run with a real mouse here (no display) - the release path is the script step's.

## 8. Face colour tiers 1 and 2 decoded (decomp/mcgeomsld_facecolor.c; not ported - no corpus data)
- Tier 1 `FUN_1800486c0(face, &c)` (mcgeomsld @1800486c0): `PK_ENTITY_ask_first_attrib(face, attdef DAT_1803daa84)` then `PK_ATTRIB_ask_nth_int(attrib, 0, 0, &v)`; the colour byte = v. The attribute
  definition is the Parasolid attribute formats/solid_history.md l.220 calls "mcColor" (an int field); present on a face only when its colour was set.
- Tier 2 `FUN_180263a50(op, &c)` (@180263a50) = `c = op[+0x41]; return op[+0x40]`: McOperation +0x40 = "this operation colours its faces", +0x41 = the colour. formats/solid_history.md 2.3 line 140
  stores both after the base (op version > 0xf); **0 / 12 in all 303 corpus ops** (+0x40 = 0: no op colour), new ops write 0 / 12. The face -> operations link is the pointer attribute of
  `FUN_180049740(face)` (attdef DAT_1803daa88): a list whose entries 0x2d / 0x33 / 0x3e / 0x44 switch the current solid, the others name an operation index (mc_get_operation(solid, idx)).
- Nothing in the user parts has a tier-1 attribute or a tier-2 colour, so every face resolves to tier 3 (the solid entity colour, ported). Port when a part with face colours exists:
  read the mcColor attribute from the XT per face (xt_mesh face -> attribute) and the +0x40 / +0x41 bytes into SolidOp.

## 9. Solids made in this session in the general selection (2026-11-29, branch sld-select-session)
In Mastercam every solid is a SOLID_ID entity: the general selection, Select All and Delete treat a solid made in the session exactly as one read from
the part (select_ent_univ -> FUN_180207a70 -> sld_pick_solid_from_cursor, FUN_1804e8d50, SelectAllMask's mask 0x1f1fff, delete_ent -> sld_delete; sections
1, 4, 5 above). Here the solids made in the session are not F.solids entries but the bodies `sbodies` (core_ui cui_feat.c) that `solids_rebuild` replays from
the feature list `feats` (EXTRUDE / PRIM / FILLET ... project lines). Before this change only F.solids were picked (cui_sldchain.c returned 2 for a body).

What was done (the least invasive way; "ours" where it is glue):
- **Pick** (cui_sldchain.c `sld_pick_gs_face_front`): the same ray pick over the edge sets the AutoCursor keeps (`ac_solid_body`: the bodies shown, then the
  part's solids); a hit on body b < nbodies is solid b of the session (kind 1) when the shown bodies are `sbodies` and the body is live (not a Boolean's tool,
  not deleted). `pick_entity` (cui_sel.c) takes it in the general selection with the front-most rule of FUN_180207a70 (`pick_sld_kind`); the drive / check
  prompt (mask 0x110100) still takes part solids only (its CamRef has no session solid).
- **Hover**: the solid entity auto-highlight (DrawAutoHighlight) - `hover_sld_kind` 1, which scene.c already draws for a whole body. With config 4037
  "Solids by faces?" on, Mastercam highlights the body's front face: NOT PORTED for a session solid, because scene.c draws a session body's triangles as one
  run (`scene_set_user_bodies`, no per-face ranges) - the whole body is highlighted (question SS-1 in TODO.md).
- **Selection bit 4**: `sld_bsel_is / sld_bsel_toggle` (cui_chain.c) per body index, cleared with the part solids' (Esc, `sld_sel_clear`, `ms_clear_sel`),
  counted by `sld_sel_count` (the Delete key gate); drawn with the part solids' selected look (cui_overlay.c `cui_sld_hl` kind 1). The click
  (`pick_entity_gs` + `sld_sel_toggle_gs`, mainwindow.cpp) flips it. Select All selects every live session solid (their level is not tested: this program
  draws them on every level).
- **Delete** (cui_sel.c `sld_body_delete_selected`): sld_delete for each selected session solid. Its first loop (operations referencing the solid) finds none:
  an operation here cannot reference a session solid (the drive / check picks take part solids only). The deletion is a feature (`ExFeat.delb`, project line
  `DELBODY <body>`, ours): replayed, it marks the body `deleted` (solid25.h `Body.deleted`, `BODY_GONE`) - it keeps its index because later features name
  bodies by index. A deleted body is not drawn, picked, snapped to, chained, listed in the Solids manager, offered as a target, exported (STEP / IGES) or written
  to the part (cui_sldsave.c `hidden`); a feature that modifies it is refused at replay. The delete features ride in the Delete's U_ENTS_DEL record (`URec.feat`)
  with the entities and part solids the same Delete took - one undo step; Undo pops them and replays.
- Tests: tools/tests/solid_scenes.txt `sx_*` (hover, click, second body, click twice, Esc, Select All, Delete + Undo + Redo + part save + project
  reopen + part reopen, Select All + Delete with a line + one Undo, a Block deleted / undone and saved, Cylinder / Sphere hover, wireframe display).

NOT PORTED / open:
- A Sphere (and any face that `xt_brep_topo` gives no triangles - faces without LINE / CIRCLE edges) is not picked, made here or read from a part alike
  (`sx_hover_sphere`): the pick's face list comes from that topology.
- Analyze of a selected / double-clicked session solid (the Solid properties dialog reads F.solids): the double-click takes nothing, Analyze with one session
  solid selected asks for an entity.
- A Boolean's target deleted: its tool solids stay hidden and are not written (Mastercam's handling of the tool solids when the target goes: NOT DECODED).
- Operations chained on a session solid's edges (solid chaining makes curves, not a solid reference here) are not deleted with it; Mastercam's
  FUN_18026b260(op, solid) test on such an op's chains is NOT DECODED here.
- Wireframe display: select_ent_univ runs its solid branch only with render_cfg 3 / 4 (decomp/mastercam_seluniv.c l.843: `render_cfg - 3U < 2`), so a
  solid (part or session) is not picked by that branch with shading off; whether Mastercam picks a solid by its edges in wireframe display through
  another path is NOT DECODED (`sx_wire`, `sh_hl_cube_wire`).

## 10. SS-1: the face hover of solids made in the session (2026-11-29, user decision SS-1)
- Mastercam: auto_highlight_solid_faces (config 4037 "Solids by faces?", default y) -> sld_get_highlight_face_on_body_from_cursor: the hovered
  solid's front face is AutoHighlighted, whatever the solid (ui.md "Shaded face highlight of solids").
- Ported for the session solids: their display mesh is now kept per face - `ocs_mesh_faces` (viewer/occt_solid.cpp) gives each face's triangle
  count in OpenCASCADE TopExp order, which is the order occt_xt.cpp writes the XT FACE nodes, i.e. the face order xt_brep_topo gives the pick
  (`sld_pick_gs_face_front`); bodies_show passes them to scene.c (`scene_set_user_body_faces`), draw_solid_mesh draws each face with its own
  look (`scene_sld_look(1, body, face)`), the hover asks the front face of the body as for a part solid. A body whose counts do not add up (a
  slab body, the Bounding Box panel's live solid) keeps the whole-body look. Test: sx_hover_face (top face 5 then side face 2),
  sx_hover_face_byfaces_off (config 4037 = n: every face), sx_hover / sx_hover_cyl / sx_click / sx_selall (per-face lines).

## 11. SS-2: a Boolean's tool solids when its target is deleted (2026-11-29, user decision SS-2; decomp ~/mastercam-re/work/sld_delete_2026-11-29: sld_delete.c, vtf.c, vt.txt, core_del2.c)
- delete_ent (type 0x10000) -> `sld_del_blank_solid(ent, 0 = delete, really)` (mcgeomsld 0x1800b28a0): the display list goes (FUN_1800b29f0),
  sel bit 0x80 off, HistDlg_removeSolid, and with a history `mc_del_blank_tools(ent)` 0x18002b7c0 -> FUN_180267e70: every op's vtable +0x120.
  McOperation's is empty (FUN_180263760); **SldBooleanOp's FUN_180276c80**: for each tool solid of the op (+0x98, count +0x90): its display list
  deleted, sel bits 0x80, 1 and 4 off (write_ent_sel), mc_del_blank_tools on it (its own tools), HistDlg_removeSolid. SldPatternOp has its own
  +0x120 (FUN_180283d20, not ported - no pattern deletes here).
- Then `sld_delete(target)`: the target is no tool, so step 1 does nothing; mc_delete_opsfile drops its history. **The tool solids are not
  deleted**: they stay SOLID_ID entities (flag 4) of the part, so save_db writes them.
- Ported (cui_sldsave.c sld_new_build): a deleted session body's Boolean features name its tools (FilFeat.frec); each is written as a tool solid
  (SOLID_ID +0x70 = 5) with `SldNew.orphan`: mcam_saveops.c clears sel bits 0x85 (0x81 -> 0x00) [ASSUMED: save_db writes the in-memory sel
  bits]; their own Booleans' tools follow (repeated until nothing changes). In the app they stay hidden (tool bodies: not drawn, picked, listed).
  Test: sx_bool_save (2 solids: target 0x81 flag 1, tool 0x81 flag 5), sx_bool_delete_target (1 solid: the tool, sel 0, flag 5).
- Not reachable here: deleting a TOOL solid (step 1 of sld_delete; tool solids are not selectable here, and sld_del_blank_solid asserts that a
  deleted solid is no tool - SOLIDS.CPP 0xffb, so it comes from another caller: NOT DECODED which). The reader does not hide a part's tool
  solids (flag 4) yet - a reopened part shows them (open, not new here).

## 12. SS-3: toolpaths of a deleted solid (2026-11-29, user decision SS-3)
- The decode (above and formats/align_geo.md 1.1 / 1.3): sld_delete deletes no toolpath. A solid used by toolpaths has TP records (kind 4,
  TP_ECLS_SOLID - also a chain picked on its edges / faces, whose TP record names the solid) counted at ent +0x38, so it is ent_is_assoc:
  delete_all_by_mask counts it for dialog 6561, "Delete only non-associative entities" skips it (FUN_180293220 l.330-346), "Delete all" deletes
  it and delete_ent sets perform_tp_cleanup, so validate_toolpath marks every op whose TP record went stale dirty (op +0x94) - **never deletes
  it** (FUN_1800425a0 always 0). The user's expectation "deleted with Undelete" is not what Mastercam does.
- Ported: `dirty_solid_users(kind, idx, mark)` (cui_dirty.c) = the ops using a solid: stored ops with a kind-4 TP record of it, ops made / taken
  over here with a drive / check reference to it or a chain picked on it - `Chain.src_solid` (ours: F.solids index + 1, or -(body + 1) for a
  session solid; set by solid chaining's make_chain, kept in the project as CHAIN ... L Q<n>) or `Chain.solid_idn`. delete_selected_ents counts
  such solids for dialog 6561 like used curves, "only non-associative" skips them, Cancel deletes nothing, "Delete all" marks the ops dirty
  (CAM_DIRTY_PARAMS / Op.regen, as dirty_ent_users) and deletes the solids. The earlier op deletion (ops_delete_list) is gone.
- Tests: sx_op_delete_all (dirty 1, the session solid deleted), sx_op_delete_nonassoc (kept, selected), sx_op_delete_cancel, sx_op_reopen_q (the
  chain's solid survives the project), sx_part_op_delete (bracket4-dashed: stored op 14 regen, the part solid deleted).
- Open: regenerating a dirty op whose solid chain's solid is gone still finds its curves (the Ent.gen copies stay); Mastercam's regeneration of
  a solid chain whose solid is deleted is NOT DECODED.

## 13. Analyze of a session solid
- Not ported: the Solid properties dialog (az_start_solid) reads F.solids (description, level, colour, edited); a session solid's are its
  features' (ExFeat.level / color, the name) and the dialog's write-back to them is NOT DECODED for this program's feature model.

## 14. SS-4: solids made in the session in the 3D toolpaths' drive / check selection (2026-11-29, user request)
Mastercam: select_ents(406 / 407, mask 0x110100) takes SOLID_ID entities - every solid, the session's included (they are SOLID_ID entities);
the picks, the Body / Face buttons (sld_pick_one_ent mask), the selection bit 4, tp_surf_list's kind 4 record (the solid's idn / eptr / stamp,
+0x9a the link) and sld_assign_toolp's whole-body SldToolPOp (FUN_1800b8880; link = FUN_18026a080 + 1) are the part solid's
(formats/surface_selection.md 1.4 / 2.1 / 7.7). Ported for the session solids the same way:
- Pick (cui_chain.c drv_click): a body or (Face button) a face of a session solid - the front-most hit among part and session solids
  (sld_pick_part_face -> 2 for a session solid, then sld_pick_gs_face_front); the pick list (MsPick.s = -(body + 2), ours), selection bit 4
  (sld_bsel_*), sld_sel_selected_solid_surfs / sld_sel_all_solid_surfs / sld_sel_all_unselected_solid_surfs include them; the faces are the
  topology's (XT FACE order, section 10). Hover: the tag (sld_identify_from_cursor) and the auto-highlight take them (kind 1); a body tag gets
  its edges in the select colour as a part solid's; a picked face is drawn Selected (cui_sld_hl kind 1).
- The reference (CamRef.sbody = body + 1, ours; index -1, idn 0): one per solid, the session solids first (they are later in the solid list
  sld_assign_toolp walks from the last). Project: `REF 10000 -1 0 <flags> <link> B<body>`.
- Generation: McamFile.ub (cui_feat.c ub_sync after every replay) gives the engines each session body's XT; c3_mesh_op meshes it with
  occt_mesh_xt exactly as a part solid's XT (cam3d_rough.c). Link 0: the drive role of a solid picked here (c3_solid_role). cam_cli has no
  session solids: such a reference is refused there ("not available here"). Single faces: refused as for part solids (cam2d.c, N13-6).
- Part save (mcam_saveops.c): the op's kind 4 record names the solid as written by this save (its eptr / idn given before its record,
  SldNew.idn_pre), lk = the new SldToolPOp's link; the SldToolPOp (97 bytes, sldtoolp_whole_bytes, as for a part solid) is appended to the new
  solid's history (op id = its position, link 1, 2 ... per op). Reopened, the op is a stored op on a part solid: regenerated through its
  TP records and the SldToolPOp (link) the same moves (sx4_part_save: 24455 / 24455).
- Delete of such a solid: section 12's referenced-entity dialog / dirty marking (dirty_solid_users counts CamRef.sbody).
- Tests (op_scenes.txt sx4_*): body / face / check picks, Raster / Waterline / Area Roughing (with a stock) / OptiRough on a session Extrude,
  a single-face pick refused, part save + reopen + regenerate, project save + reopen + regenerate, Delete -> dirty.
- Open: Area Roughing / OptiRough of a solid with no stock setup cut nothing ("nothing to cut", the same for the part solid after save +
  reopen - the engines' stock rule, not this change); the solid's other ops in the same save (a second op on the same solid: link 2 - not run
  against Mastercam); an X9 part gets the SldToolPOp with op version 0x1c (as the part-solid path, sldtoolp_whole_bytes).
