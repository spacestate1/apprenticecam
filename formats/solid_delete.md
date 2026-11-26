# Delete of a part solid (2026-11-23; mastercam.dll / mcgeomsld.dll / mccore.dll 2017 builds of 2016-05-27, addresses as in the notes)

## Decoded
- Home > Delete Entities / the Delete key: mccadutil `delete_entities` -> mccore `delete_all_by_mask(4 selected, 0x1f1fff, 0, 1)` (formats/align_geo.md 1.1).
  The mask 0x1f1fff has bit 0x10000, the SOLID entity type: **selected solids are deleted by the same command as geometry**.
- Per entity `delete_ent` (mccore @180294860, decomp/mccore_delete_ent.c l.~192): type 0x10000 -> `sld_del_blank_solid(ent, blank_flag, really)`;
  and when really deleting, `sld_delete(ent, 0)`, after which the generic record removal runs (PurgeDbEnt ...).
- `sld_delete(ent *solid, char keep)` (mcgeomsld @1800b2d50, decomp/sld_delete.c):
  1. if solid flag byte +0x70 bit 2: walk the global op list (DAT_1803e8130 / count DAT_1803e8138) backwards; every entry that is an operation
     (FUN_18002a5a0) and references this solid (FUN_18026b260(op data, solid eptr, 1) >= 0) -> `mc_delete_operation`;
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

## NOT PORTED / open (user_decisions SD-1, ASSUMED)
- Step 1 is ported (2026-11-23, replaces the refusal): the operations that reference the solid (`sld_part_ops`: stored TP kind-4 records of the solid, ours with a drive / check
  reference) are deleted with it through the Toolpaths manager's delete (`ops_delete_list`, no prompt - mc_delete_operation asks none), so Undelete (the manager's
  undo) brings them back; Undo in the view restores the solid only (ASSUMED: Mastercam's undo of a solid delete vs. the op delete buffer NOT DECODED). The saved part drops
  the operations' records too. The unused-tool removal and mark_op_dependents of the permanent delete stay NOT PORTED (as for ops). Test: bracket4-dashed (1 referencing op).
- Solids made in this session (feature history, U_FEAT) are not F.solids entries: Delete does not reach them (Undo removes them).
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
