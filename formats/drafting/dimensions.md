# Dimensions as entities (E_DIM): select, delete, undo, save (2026-11-29)

Mastercam 2017 (mccore.dll / mastercam.dll, Ghidra VAs). The record layout is `records.md` 2, the drawing `draw.md`, the pick
`create.md` 9 (select_ent_univ's drafting cases, viewer/draft_pick.c). This file is what the program does with a dimension as an
entity of the general selection - the counterpart of `notes.md` 2-3 for the N_ID / W_ID records.
Code: `viewer/mcam_load.{h,c}` (F.dims, the E_DIM Ents, mcam_new_dim_ent), `viewer/core_ui/cui_dim.c` (pick / highlight / delete /
redraw / the `diments` test dump), `cui_sel.c` (pick_entity, Ctrl+A, Delete), `cui_undo.c` (ent_off / ent_on), `cui_draft_pick.c`
(skip_rec: a deleted part record is not drawn), `cui_draft.c` / `cui_draft_ord.c` (the Ent of a dimension made here, the project
lines), `cui_doc.c` (PROJECT-FORMAT 3), `mcam_saveops.c` (a deleted part record left out). Tests: `tools/tests/dim_compare.sh`
(dim_scenes.txt, golden tools/tests/golden/dim).

## 1. Status

| | |
|---|---|
| part dimensions (D_ID records) | entities: picked by click in the general selection (hover highlight, selection pattern), selected by Ctrl+A, deleted (Delete key / Home > Delete entities), undone / redone, the deletion saved (record left out of the .mcam, `DEL idn` in the project) |
| dimensions made here (Drafting > Dimension / Ordinate) | the same; the made dimension is an entity from its store_ent on (undo of the creation takes the entity too); a deleted one is not written to the .mcam, and keeps its entity index in the project (GEO 0 placeholder line) |
| a part dimension rewritten here (Align / drag-edit replacement) | one entity with its part record; deleting it switches the replacement off with it, Undo brings both back |
| Home > Attributes (DM-3 1) | colour, level (Change Level move), width, point style; Set All likewise; not line style (section 2) |
| Hide / Unhide (DM-3 2) | Alt+E: unselected dimensions hidden (not drawn, not picked) and shown again (section 2) |
| levels (DM-2) | a dimension on a hidden level is not drawn, not picked, not in Ctrl+A (section 2) |
| deleting what a dimension references (DM-1) | dialog 448 / config 15004: the dependent dimensions deleted, de-associated or left (section 4) |
| window selection (DM-3b) | the general selection's window takes dimensions by Mastercam's inside / touching tests (section 6.1) |
| Transform (DM-5 / DM-6) | Translate / Mirror / Scale / Rotate / Move to Origin of dimensions; a new view added as AddMCView does (section 6.2) |
| Copy / Paste (DM-7 3) | dimensions on the clipboard; pasted ones re-associated to the pasted geometry, 'K' for the rest (section 6.3) |
| NOT PORTED | polygon selection, notes on the clipboard, Analyze, AutoCursor points, Bounding Box / Fit extents, |

## 2. The entity (E_DIM = 0x40)

* Every D_ID (0x40) record whose length is 0x810 becomes a `struct McDim` (`McamFile.dims`: the record copy) and an Ent of type
  `E_DIM`, added after the meshes so every earlier entity index (project files) stays (ours: the Ent order is this program's index
  space). Ent identity / colour / level / width / styles from the header (+0x34 / +6 / +8 / +0x10 / +0x18 / +0x1c); `blanked` = sel bit
  0x100 (corpus: 2 of 1181 D_ID records carry 0x101). Ent.dm = the F.dims index.
* A dimension made here (cui_draft.c dr_store - store_ent of the drag entity, cad_linear.c:989-1031; cui_draft_ord.c when the store's
  transaction commits) gets an E_DIM Ent (`mcam_new_dim_ent`, created) with Ent.dm = -2 - its F.dnew index and DraftNew.eid = the Ent.
  A part record's replacement (cui_draft_pick.c: the part record's eptr at +0x20) has no Ent of its own (eid -1): it is drawn / picked
  instead of the part record and belongs to the part's Ent.
* No memory-table entries: the corpus' 1181 D_ID records (147 files) have no leader array (wl +0x19) and no chained leader (wl +0x84)
  in any of their four witness / leader slots (scan 2026-11-29), so a dimension owns nothing but its record (unlike a note,
  mTableDeleteNote, notes.md 2).
* Drawn by the drafting layer as before (scene.c draft_build for the part's records, scene_draft_session for F.dnew), not from the Ent.
  A deleted or blanked part dimension is skipped (cui_draft_pick.c skip_rec -> cui_dim.c dim_part_hidden, found by its eptr): draw_ent
  draws an entity only with sel bit 0x100 off (mastercam.dll 0x1803312e0, decomp/surfdraw/drawent.c 52-54; the rule notes.md 2 applies
  to notes). Before 2026-11-29 the two blanked corpus dimensions were drawn.
* Pick (cui_dim.c dim_pick): select_ent_univ's D_ID case = viewer/draft_pick.c dp_distance (decomp/draft/ord_mc_seldim.c 576-660: the
  drawn text strokes, witness / leader polylines, arrowheads; the graphics view or iso_view_dimensions, config 15007; the view at ent
  +0x328), the aperture sel_dist; the nearest drawn dimension competes with the wireframe and the notes by screen distance in
  pick_entity, where surfaces are candidates (the general selection; the commands keep their masks). The Drafting commands' own pick
  of an existing dimension (cui_draft_pick.c: Ordinate Add To Existing / Align) skips deleted / blanked ones too.
* Levels (user decision DM-2, 2026-11-29): mastercam.dll draw_ent draws an entity only when LevelData::isVisible(ent +8)
  (decomp/surfdraw/drawent.c 116 / 144) - so a dimension on a hidden level is not drawn, not in the display list the picks /
  SelectAllMask walk. Here: cui_dim.c dim_shown / dim_part_hidden / dim_dnew_drawn (ENT_LV_SHOWN: not blanked, level visible) gate
  the part's records (skip_rec), the dimensions made here (dr_scene and the Ordinate command's draws), the general pick, the
  Drafting commands' pick (cui_draft_pick.c) and Ctrl+A; a level shown / hidden in the Levels manager (core_bridge qc_level_vis_click)
  or by Geometry Nesting's isolate / restore redraws the drafting (dims_refresh). Before 2026-11-29 the drafting layer drew every
  level. Test step mainlevel:N (ours: the Home ribbon's level field).
* Attributes (user decision DM-3 1, 2026-11-29; cui_attr.c, sources in its header: mastercam.dll FUN_1804670d0 / FUN_180467430 /
  FUN_180466d70 over the selection by mask, CAttribs::UpdateEnt / FUN_18046a420 writing the header): colour (mask 0x1f1fff), width
  (0x1f1ffe), point style (0x1f1fff; writes +0x18 and +0x1c) and Change Level / Set All's level apply to a D_ID (0x40 in the mask);
  line style does not (0x1f078e has no 0x40), in Set All too. cui_dim.c dim_attr_put writes the header (+6, +8, +0x10, +0x18,
  +0x1c) into every copy of the record (F.dims, a live replacement, a made-here F.dnew record); a part record changed here is drawn
  from its copy with the session's records (dim_attr_extra; skip_rec hides the file's), and the save rewrites the part record's header
  from the Ent as for notes (mcam_saveops.c). Undo / redo: U_ATTR. Change Level onto a hidden level hides the dimension (DM-2). The
  copy of Change Level (Copy mode, translate_silent) is NOT PORTED for any entity.
* Hide / Unhide (user decision DM-3 2, 2026-11-29): Alt+E = mastercam.dll OnHide @18046ef00 (decomp/mastercam_hidezoom.c): select_ents
  (mask 0x1f1fff, the dimensions included), then FUN_180132b20 marks every display-list node that is not selected (sel bit 4) as hidden
  (state 1) whatever its class (0x200000 excepted); again Alt+E = FUN_1801356d0 clears the mark (a node whose level is not visible is
  dropped from the list, so it stays undrawn). Here: cui_sel.c hide_toggle marks the unselected dimensions in ent_hidden (no ent_off:
  their records stay switched on) and cui_dim.c dim_vis keeps them out of the drawing, the picks and Ctrl+A while any_hidden; the drafting
  is redrawn both ways.
* Highlight: the dimension's drawn strokes (draft_render_records of its record alone, cui_dim.c dim_segs) through the selection /
  auto-highlight pattern (cui_overlay.c), as a note's.
* Ctrl+A (SelectAllMask): get_current_sel_mask's 0x1f1fff includes 0x40 - every live, unblanked dimension is selected.
* Delete = Home > Delete entities / the Delete key: delete_all_by_mask(4, 0x1f1fff, 0, 1) (formats/align_geo.md 1.1) - the mask
  includes 0x40. delete_ent (DbDel.cpp, decomp/align/geo_core_a.c l.120-340) has no drafting-specific step for a D_ID: it is erased
  (draw_ent_erase; the view test of l.152-157 = get_gr_view_n / iso_view_dimensions), its sel bit 1 turned off, the undo record put
  (put_special_undo 2). A dimension is not an associated entity for dialog 6561 (ent_is_assoc counts TP / plane references, +0x38 /
  +0x54). Undo / redo as the wireframe (U_ENTS_DEL / U_ENTS_ADD); Undo of the creation (U_DRAFT) switches the Ent with its record.

## 3. On disk

* A deleted part dimension: its record is left out of the written part (the deleted-curve rule, by ent_idn; mcam_saveops.c) - the
  header's counts as for any deleted entity. A deleted dimension made here is not written (F.dnew on = 0).
* The project (.mcamui, ours): PROJECT-FORMAT 3. A deleted part dimension = `DEL idn` (as any part entity). A dimension made here =
  its `DIM ENT0 ENT1 HEX` line written in entity order among the GEO lines (doc_write -> dr_write_ent), so reading the project gives
  its entity the same index; a deleted one = the `GEO 0 ...` placeholder line of any deleted entity made here. A part record's
  replacement: its DIM line after the entities (dr_write). An ordinate's base reference (ENT1 = -2 - base) is renumbered to the base's
  place among the DIM lines written (-1 when the base is not written).
* Older projects: PROJECT-FORMAT 2 (and 1) were written when part dimensions were not entities - read with every index from the first
  part dimension on moved up by the part's dimension count (cam2d.h cam_load_remap_from2 / by2, after format 1's note shift); their
  DIM lines come after all GEO lines, so the dimensions made there get their entities after every other entity made there.

## 4. Deleting what a dimension references (user decision DM-1, 2026-11-29; decompiles decomp/dimassoc/)

* **When**: mccore delete_ent (decomp/align/geo_core_a.c l.120-129) with param_3 = 0 - the Delete command's (delete_all_by_mask ->
  FUN_180293220 -> delete_ent(eptr, 1, 0, 0, ..)) - calls FUN_1802f03b0 (assoc1.c) before anything else, unless in_xform. Here:
  cui_sel.c delete_selected_ents -> cui_dim.c dim_assoc_before_delete for every entity it deletes (dimensions included: an ordinate
  base has its children as dependents). Other commands that delete entities (Trim, Break, ...: their delete_ent / replace_ent
  arguments) are NOT PORTED for this.
* **Dependents** (DfDraftDependentOnEnt @1802f0850; DfDbGet / FUN_18028ed40 over the association table DAT_1813c8220 built by
  FUN_18028eb90 + FUN_1802f14b0, or the scan FUN_1802f0860 - both from FUN_1802f1570): the live (sel bit 1) drafting entities whose
  list holds the entity's eptr. A D_ID's list (FUN_1802f0ff0, assoc2.c): the two entity slots (aPoint +0x28 / +0x40, FUN_1802f0fb0)
  of its aPoints - linear +0x70 / +0x108, angular +0x68 / +0x100 / +0x198 / +0x230, circular / ordinate / point +0x68, perpendicular
  +0x70 / +0x108 / +0x1a0 (+0x238 when E[0x68] > 1), tangent +0x70 / +0x108 (+0x1a0 when E[0x68] > 2) - and for an ordinate whose
  DfOrdType (@1802f1710) is 0 (a child of a live zero ordinate) the base's eptr +0x108. A dimension made here: its F.dnew ent[]
  (linear ent[j] = the aPoint at +0x70 + 0x98 j, circular / ordinate ent[0] = +0x68, an ordinate's base ent[1] = -2 - index) and the
  slots' session tokens count the same. Notes / labels / leaders (user decision DM-4, 2026-11-29): FUN_1802f11a0 (assoc2.c) - from the
  leader at +0x100 when its on byte is set, along the chain (+0x84), every wl of kind < 2 whose points are a memory-table aPoint array
  (+0x19; the array +0x20, +0x1a points): each aPoint's two slots. Inline leader points are not associative.
* **The decision**: DfDeleteDrwSetting = config 15004 "Associativity rules for the entire drawing?" (writer FUN_1801d0ec0(0x3a9c,
  .., 0x3f8, DfDeleteDrwSetting), core_cfgdraft.c:772; startup 0, text4.c:148; the user's mcamxm.config: 0; read once per session
  here, the reader taken as the writer's mirror as in create.md 5):
  * 0: dialog mccoreres 448 "Warning" (CDfWarn; FUN_1802fc450 / ctor FUN_1802fa200, decomp/dimassoc/dfwarn.c): DDX_Radio groups
    3576 "For this entity" (0 Delete associated drafting entity / 1 Keep drafting entity, delete association / 2 Ignore associated
    drafting entity) = DAT_1813d5530 (only the dialog writes it: RefsTo 2026-11-29, .bss 0 -> the first dialog shows Delete) and 3582
    "For the entire drawing" (0 Always notify / 1 Delete all / 2 Keep all, delete associations / 3 Ignore all) = DfDeleteDrwSetting;
    OnInitDialog FUN_1802fb630 / OnOK FUN_1802fbcf0. OK: the entity choice is applied (0 delete, 1 de-associate, 2 nothing) and the
    drawing setting kept for the next ones; Cancel: FUN_1802f03b0 returns 4 and delete_ent leaves the entity (the others go on).
    Help: NOT PORTED. Qt: mainwindow.cpp hook_dfwarn_dialog; tests: step dfwarn:E,D / dfwarn:cancel / dfwarn:setting=N.
  * 1: delete the dependents (FUN_1802f0720: delete_ent of each with param_3 0 - their own dependents asked in turn; iso_view_dimensions
    forced on while erasing); 2: de-associate them (FUN_1802f05a0); 3: nothing.
* **Delete**: the dependents go in the same undo step as the entity (U_ENTS_DEL).
* **De-associate** (FUN_1802f05a0 -> FUN_1802f20a0, assoc1.c): +0x7ca = 0; each listed aPoint whose slot +0x28 or +0x40 is the entity
  (FUN_1802f1fb0) becomes 'K' at aPoint2Plane(its point, view +0x328, depth +0x320) = Point2Plane @180023da0 (world_to_view, z =
  depth, view_to_world) through aPointInitWorld @1800243e0 (kind, point after aPointTestTol, slots / +0x58 / +0x60..+0x8f reset, the
  other bytes kept); an ordinate whose base +0x108 is the entity: +0x108 = 0, +0x123 = 0; rewrite_ent when aPointsEqual (@180025190:
  kind, point, +0x58 vectors, slots) differs - always for a referencing aPoint. Here: a part dimension gets a replacement record
  (cui_draft_pick.c), a dimension made here is rewritten with its ent[] reference cleared; the transaction rides on the Delete's undo
  step (URec.dtx). DfRedrawAssoc (@1802f1dc0, after the delete) only redraws.
* **De-associate a note** (FUN_1802f22f0, assoc1.c): nothing for kind 3 (+0x68) or a leader off; +0x1a0 = 0; every aPoint of the
  chain's arrays that references the entity becomes 'K' at Point2Plane(its point, view +0x88, depth +0x80) - in the memory table's own
  data. Here: Note.edited; the Delete's note transaction (URec.ntx) keeps the record and entries before it for Undo; the save writes the
  part note's body and those entries over the file's (mcam_saveops.c). **Delete a note** dependent: as a dimension (delete_ent, its
  record and memory-table entries left out, notes.md 3.3).
* **Ignore**: the dimension keeps the reference. The save writes it as the entity's eptr when it has one (a part entity: its record's
  +0x20, the pointer Mastercam writes), else 0 (ours: an entity made here and deleted has no eptr in the file); either matches no
  record. The 2026-10-26 rule (a made-here dimension whose geometry was deleted was not written) is gone.
* Ent +0x28 (EntIsAssoc code 1, delete_all_by_mask's "Delete associated entities?" 7359 path, align_geo.md 1.1): 0 in every corpus
  D_ID record (scan 2026-11-29), so a dimension never takes that path.

## 6. Window / polygon selection, Transform, Copy / Paste (user decision DM-3 3 / 4, 2026-11-29): decoded in part, NOT PORTED

### 6.1 Window selection (DM-3 3; ported 2026-11-29, branch dim-dm3b)
mastercam.dll ent_in_polygon_view @18020bcf0 / ent_intersect_polygon @18020c720 / FUN_18020cd60 (decomp/surfpick/winsel2.c, decomp/dimassoc/
winsel_dim.c) take a D_ID only in the graphics view (+0x328 = get_gr_view_n, or iso_view_dimensions) and test:
* inside (FUN_180209c00): each drawn witness / leader slot - wit1 +0x378 when on, +0x7a2 != 0 and +0x7ac in {1, 3}; wit2 +0x410 with
  +0x7a4 / +0x7ac in {2, 3}; ldr1 +0x4a8 with +0x7a6 / +0x7ae in {1, 3}; ldr2 +0x540 with +0x7a8 / +0x7ae in {2, 3} - point by point
  (FUN_180212640: kind < 2 inline view points through view_to_world, FUN_180212940; a memory-table array FUN_180212830 - none in a
  dimension, so not inside; kind 2 the arc broken by break_arc_3d, step pi/2 in its own view else pi/8, FUN_180212740), and the four
  corners of each of the three text boxes (FUN_18020e980);
* any (FUN_18020a000: FUN_180212f90 per slot, FUN_18020ece0 the box edges through FUN_18020d530): a slot's polyline or a box edge
  touching the window.
The boxes: FUN_1802098e0 box 0 = the value text (DfCheckForTokens; viewer/draft.c draft_dim_text) with the main font +0x5d8 at +0x638;
box 1 = tolerance 1 (+0x738, font +0x6a8, at +0x708) when +0x7b8 > 0, box 2 = tolerance 2 (+0x761 at +0x720) when +0x7b8 == 2, else the
value text's again; the corners are get_ext's (draft_create.c dc_text_box, a port of FUN_180316750's stroke-font path after the extents:
FUN_18031de00 with FUN_18031ef90 - the corner arguments (0, 0) / (255, 0) / (0, 255) / (255, 255) read from the disassembly 0x18031deed..,
Ghidra drops them -, FUN_18031cb80, the +0x78..+0x90 adjustment, FUN_18031e380's mirror swap and rotation by the text angle about the
position) ordered by DAT_18087bfe4 = {0, 1, 3, 2}, z = the position's (FUN_1800ebef0(pos, 2): the p_3d's third component).
Here (cui_dim.c dim_win_rect, called by sel_window_done - the general selection's window, incl. the plain drag of the integration tree):
the window is the screen rectangle and the world points are projected, as window_select does for the wireframe; the modes as there
(1 inside, 2 any, 3 any and not inside, 4 not inside, 5 not any). Ours / not ported: FUN_18020ece0 hands the box edges in the view's
x / y - taken through view_to_world as the corners (the same for a dimension in the graphics view); a box that cannot be laid out (no
fonts, TrueType text - FUN_180316d40 -, a value format NOT PORTED) leaves the dimension out; the polygon variant of the general
selection is not ported for any entity; Window chaining never takes drafting (its mask). Test steps selwinw (a window between world
points), dimbox (the boxes).

### 6.2 Transform (DM-5; ported 2026-11-29, branch dim-xform)
mccore xform_ent (decomp/xform/mccore_xform.c 572-690) sends a D_ID to FUN_1808d6c80 -> FUN_1808d67d0(E, 0, matrix, kind, scale, 0, ..)
(decomp/dimassoc/xform_dim.c, xform_arc.c, reset_dim.c, dfvalue.c); XformEntCompatibleMask 0x1009ff holds 0x40, so the Transform commands
take dimensions (cui_sel.c sel_list while a transform runs). Ported in core_ui cui_dim.c dim_xform_rec, called by cui_xform.c xf_ent (every
Transform command that goes through it: Translate, Mirror, Rotate, Scale, ... and Move to Origin, the units change's scale of the
database):
* kind < 2 (mirror / rotate): FUN_1808d3250 - the view's matrix times the transform's, rows normalized, a mirror's third row = row 0 x
  row 1, compared with the views 1 .. n_views in number order (the 18 built in, mcam_load.c STDV / STDV2, then the part's: stored and made
  here) within tol; no match -> AddMCView(matrix, 2e-7) (DM-6 (c)): mcam_add_view - the next number above the highest in use, kept in
  F.fviews (isnew), written by the save as a DB_ID 0x200 subtype 0 view record (0xb8 bytes: +0x6a number, +0x70 the rows; before the
  geometry), and by the project as a "VIEW n m0 .. m8" line (ours) before the entity lines. A rotation by a general angle now makes a view
  (e.g. Top rotated 30 degrees: view 19). The drafting code finds any view through mcam_view_any (the built-in ones, then the open
  part's - mcam_views_src, scene.c), so dimensions / notes in a part's own views (stored ones too) are drawn, picked and regenerated.
  Its angle output is always 0 (the text angle is not changed: the view carries the rotation);
* the placement +0x310 through view_to_world (old view) / xform_pt / world_to_view (new view), copied to +0x360..+0x377;
* the four witness / leader slots (FUN_1808dbe80): inline points per point (FUN_1808dc310), an arc's centre / view / start / radius
  (FUN_1808dc120 -> FUN_1808dc000), a scale's arrow length / width x |s|; memory-table arrays: none in a dimension;
* the texts (FUN_1808d6680 -> FUN_1808dbdb0): the value text +0x638 and the tolerance lines +0x708 / +0x720, the font angle restricted to
  0..2 pi (+0), a scale's height x |s|; the new view +0x328;
* the type's aPoint points through xform_pt (linear +0x78 / +0x110, angular four, circular +0x70 with its radius +0x118 x |s|, ordinate /
  point +0x70, perpendicular three (+ +0x240), tangent two (+ +0x1a8), a scale's tangent radii +0x250 / +0x258 x |s|);
* df_value -> +0x338 (the linear formats: the leader starts' distance; a radial circular: r or 2 r; an ordinate child: its leader start
  projected on the base's leader line), a scale's +0x330 / |s|;
* DimIsAssoc (FUN_180023970 per aPoint: kinds 1 2 A C E M P R U with a live slot 0, I with slot 0 or 1, O) -> DfTurnOffOrdAssoc +
  DfTurnOffApAssoc(E, 0) (every counted aPoint 'K' at Point2Plane in the new view, +0x7ca = 0);
* DfResetEnt (DraftGlobalsSave / FromDim, the type's regeneration): linear FUN_180246d70 = FUN_180251290 (the orientation re-derived from
  the leader line) + FUN_18023d590; angular FUN_180246960 = df_angular_set_ep_angles + FUN_18023d590 + FUN_180020470; circular
  FUN_180246a90 (a quadrant style: DfHvpAngle from the leader line, DfGetCircularArc - the record's own arc after the associations went -,
  determine_cl -> +0x108 / +0x110) + FUN_18023d590; ordinate FUN_180246e50 = FUN_18023d590; point FUN_180247000 = calc_point_dimension at
  the placement (core_ui cui_draft_pt.c dp_reset_point, the session globals from the record); perpendicular FUN_180246e60 (+0x2d8 / +0x2d2
  from the P1 -> P2 line and its angle to the leader line) and tangent FUN_180247230 (+0x240 from the leader line, the side choices tried
  until the tangent points meet the witness bases) + FUN_18023d590 cases 5 / 6 (draft_create_tan.c). FUN_18023d590 types 0 - 4:
  draft_create.c dc_reset_offsets. Oracle: tools/tests/draft_reset_test.sh (each corpus record reset as stored): linear 699 / 710, angular
  135 / 144, circular 390 / 390, ordinate 153 / 153, tangent 1 / 1 equal; no point / perpendicular records in the readable corpus. The 20
  others (DM-6 (b), 2026-11-29; 9 distinct records, the rest copies in the X9 / 2017 / 2018 courseware) are each traced to a stored value
  the regeneration does not reproduce by its decoded code - none is a bug of the port; the oracle counts them per class:
  - B (8: SURFACING_7 #2, SURFACING_8 #0 / #1 / #5): H / V linear dimensions of two points on a vertical / horizontal line, the leader
    line parallel to P1 -> P2. The creation collapses the parallel code 2 to H / V for aligned points (calc_linear_dimension l.931-940,
    stored 0 / 1); FUN_180251290 (core_calcdim.c) sets 2 whenever df_angle_between_lines(leader, P1 -> P2) is 0 or 180 (no collapse):
    Mastercam's reset writes 2 too. The offsets / placement are equal; the drawing is the same. In the corpus all 399 other parallel-
    leader records store 2 (tools: a corpus count of (parallel, stored code)).
  - D (3: AXIS SUBSTITUTION - CREATING A CONICAL HELIX DRAWING #4, record version 19 / 69): a stored parallel code 2 for two vertically
    aligned points - a combination the creation never writes (it collapses to V). The reset's offsets go through calc_linear_angle, which
    takes the aligned pair as V (90 degrees) and turns the offset frame; the stored offsets are in the unturned frame (-3.059, 3.993 vs
    our 3.993, ...). The placement +0x310 is equal.
  - A (3: Lathe ANALYZE #3): a negative angular ratio +0x2f0 (-0.5); FUN_180020470 divides two df_angle_between_lines_rads values, both
    absolute, so no regeneration gives a negative ratio: the record comes from another path.
  - C (6: TUTORIAL 4 #1, 4AXIS INDEX_A AXIS #1): the angular ratio 0.5 vs ours 0.499982 - the creation stores 0.5 from its snapped
    (bisector) cursor, FUN_180246960 recomputes it from the placement +0x310 (equal to the stored one), as ported.
  With -v the oracle lists each as "explained A..D"; anything else as "differs".
* The result: a new dimension made here (xform_store_ent; XfApplyColorLevelToResult's level / colour). A Move (user decision DM-6;
  xform_store_ent's move path, decomp/xform/mccore_xform.c 1316-1440): FUN_1808d1df0 stores the transformed record with store_ent - a new
  record, so a new eptr (the record is not rewritten at its old place: Mastercam does not keep the eptr either) - and xform_swap_idn gives
  it the original's id; df_change_eptr(old, new) (when drafting outside the selection references the old record, FUN_1802f4e80) re-points
  the references: FUN_1802eff80 (decomp/paste/change_eptr.c) on every dimension - the aPoints' slot eptrs (FUN_1802efe80) and an
  ordinate's base +0x108 when the moved one was a zero ordinate (DfOrdType 1; FUN_1802efe60), then DirtyOrdChildren(new base): its
  children +0x123 = 1, regenerated by DfRegenerateAsap (6.4, DM-7 2); then delete_ent of the original. Ours: core_ui cui_xform.c xf_dim writes the original's id into the new record's
  +0x34 (kept by the project's DIM line; mcam_new_dim_ent takes it as Ent.idn), the save (mcam_saveops.c: mv_old / mv_new,
  dim_change_eptr) writes it with that id while the original is deleted and re-points the part's and the session's records; in the
  session an ordinate child of a moved base resolves to the moved record (cui_dim.c dim_base); the dirtied children are regenerated (6.4). The units change's scale of the database
  (xf_scale_all) is a Move as well. Not done here: a Move of geometry re-points the dimensions that reference it (the same df_change_eptr)
  and regenerates them - NOT PORTED (DfRegenEnt; formats/TODO.md).
* Not ported: DfXformEptrs (only reached with param_6 set: not from xform_ent), Stretch (its window selection leaves drafting out), notes /
  labels / leaders.
Test steps: DIMXF_DEBUG=1 prints each refused dimension (ours).

### 6.3 Copy / Paste (DM-5, DM-7 3): decoded, ported 2026-12-02 (branch dim-copy-regen)
* The "EntFormat" clipboard (mastercam.dll OnEditCopy / OnEditCut, decomp/align/mc_keys2.c 232-300): the selection written as a part
  file - a temp MCFile, save_db(file, .., with mask: set_save_with_mask(1), DAT_1809a6808 = 1) - whose bytes are the clipboard data; a
  Cut then deletes the selection (delete_all_by_mask(4, 0x1f1fff)). Paste (FUN_180267ca0, mc_keys2.c 330-460): the bytes back into a temp
  file, mccadutil runPaste(file, cut) -> FUN_180105610 (decomp/mccadutil_paste.c): the Paste panel, then the file merged (the reader
  FUN_1802d5c80, decomp/mccore_dbread.c). So the clipboard holds the records themselves, drafting included (save_db's get_raw_ent mask
  0x3f1fff holds 0x10 / 0x20 / 0x40 / 0x1000).
* save_db with the mask (decomp/paste/merge_draft.c, save_db l.890-960): each saved record goes through FUN_18029e4c0 and FUN_1802bbf60;
  an entity used by toolpaths loses that use, with mccoreres 5630 "Warning: only geometry will be cut / copied - associated toolpath
  entities will not be put on clipboard." once. FUN_18029e4c0 (merge_draft.c 3-38; DM-6 (a), correcting the earlier reading) is not an
  eptr translation: it enters the record's entity id +0x34 in the id list (FUN_18029f4b0 / FUN_18029df20) and logs "Duplicate entity
  ID: #%ld" for a repeat. Nothing in the save rewrites an aPoint's slot eptrs: a dimension is written with the eptrs it holds.
* The read of a drafting record - every read, File > Open and the Paste merge alike (get_db -> FUN_1802d5c80, disassembly
  1802d5da8-1802d5dd0: FUN_180300cc0, then FUN_18028f810 unconditionally) - marks it +0x7ca = 99 (D_ID) / +0x1a0 = 99 (N_ID / W_ID),
  which draw_dimension / draw_note skip and DimIsAssoc treats as not associative; then the view through the reader's DbViewMap
  (FUN_1802e5da0: the four slots' views, a bad view -> 1), the aPoints' plane ids through GetDbPlaneIdMap (FUN_1802f13e0 / FUN_1802f1f80
  -> FUN_1802f25c0 / FUN_1802f2bc0, decomp/paste/planeids.c), FUN_18029e4c0's id registration, store_ent; duplicate ids renumbered after
  the read (+0x3b98, FUN_1802d1b60 l.1687).
* What clears the 99 (decoded 2026-12-02; the earlier search missed it because the pass reads the record into a local copy): FUN_180290aa0
  (mccore, decomp/mccore_dbread.c 6479-6885). File > Open runs it (FUN_1802d1b60 l.1773) and so does the Paste merge (FUN_1802a0a90,
  decomp/paste/merge_read.c 1515-1518: FUN_180290aa0(1, the old / new file, the first merged entity)). Found with
  tools/ghidra_scripts/FindDispCover.java (any memory operand covering body +0x762 / ent +0x7ca: only the creators, FUN_18028f810 and
  InitDIM's word write at body +0x761), then by reading the callers of the merge. From the first merged drafting record on (DfDbStart /
  DfDbGet), each record's references go through the (old eptr, new eptr) pairs the merge wrote (wr_old_new_eptrs; lookup FUN_180290910 /
  FUN_180290960: a value that is not an old eptr -> 0, 0x7fffffff -> 0; FUN_180292260 sets it and a dirty flag); then +0x7ca = 0 and
  write_ent when dirty. For a D_ID (l.6693-6830): the values +0x400 +0x498 +0x530 +0x5c8 +0x790 (0 in all 1717 corpus records), then by
  type both slots (+0x28 / +0x40) of the aPoints - 0: +0x70 +0x108; 1: +0x68 +0x100 +0x198 +0x230; 2 / 4: +0x68; 3: +0x68 and the base
  +0x108; 5: +0x70 +0x108 +0x1a0 +0x238; 6: +0x70 +0x108 +0x1a0.
* Then FUN_1802f2480 over every live drafting entity: FUN_1802f4080(D, &changed, 1) runs FUN_1802f3ff0(ap, 1, 1, view +0x328, depth
  +0x320) on each counted aPoint. aPointTestForSolid: an aPoint on a solid -> 'K', slots cleared. FUN_1800250b0 decides if the aPoint is
  alive: kinds 1 2 A C E M P R U need slot 0 alive (CheckEptrAlive); I needs both; K O V are always alive; other kinds are not. A dead
  aPoint -> FUN_1802f1fb0(ap, view, depth, 0): 'K' at the point moved to the view plane (aPoint2Plane). Every counted aPoint dead ->
  DfTurnOffApAssoc (FUN_1802f20a0(D, 0): +0x7ca = 0, each 'K'; FUN_18028ee40, an association cache). A changed record is rewritten
  (write_ent). Notes go through FUN_1802f43d0. If anything changed or a dimension was partly dead, or FUN_1802f0480 finds a dirty zero
  ordinate (DirtyOrdChildren), DfCheckForRegen(false) -> DfRegenDatabase. This is not gated by DfRegenAuto.
* Result: a pasted dimension stays associative with the PASTED copies of the geometry copied with it. A reference to geometry that was
  not copied becomes 'K' (a fixed point); with none left the dimension is not associative. The source dimensions and geometry are
  untouched. The pasted dimension is drawn where the original is (the merge does not move records). The Paste panel's attribute
  overrides stay off for dimensions, as for geometry (cui_misc.c: the panel's options are NOT DECODED).
* Ours: core_ui cui_misc.c copy_selected (dimensions now go to the clipboard: the record and its references by entity, cui_dim.c
  dim_clip_refs), paste_clip (the source -> pasted entity map; dimensions made by dim_paste_make, then dim_paste_fix = FUN_180290aa0's
  D_ID case + FUN_1802f2480 + DfCheckForRegen; one undo step U_ENTS_ADD with the drafting transaction). A pasted reference is the pasted
  entity's session token (the save resolves it, as for any dimension made here); an ordinate's base, if pasted too, is the pasted base.
  Cut = Copy + Delete as before (dialog 448 for the dimensions that stay on the cut geometry).
* NOT PORTED: notes / leaders / labels on the clipboard (copy_selected leaves them out; FUN_1802f43d0); aPointTestForSolid (no aPoint
  here references a solid); FUN_18028ee40 (ours has no association cache: dim_refs scans the records).
Scenes (dim_compare.sh): dim_paste_alone (one GUSSET dimension pasted alone: every aPoint 'K', refs none, written), dim_paste_geo (a line
and two of its dimensions: the pasted ones reference the pasted line - one of them also a line that was not copied, now 'K'; the pasted
line moved: they follow (6.4); undo / redo; written and reopened: the written records reference the written copy), dim_cut_paste (Cut:
dialog 448 for the dimensions left on the line, Paste, undo of both).

### 6.4 Dimensions following moved geometry (DM-7 1; ported 2026-11-30, branch dim-open)
A Move (Transform with Move, the first copy) of geometry that dimensions reference: xform_store_ent (decomp/xform/mccore_xform.c 1316-1440)
calls df_change_eptr(old, new) when drafting outside the selection references the old record (FUN_1802f4e80); its D_ID case FUN_1802eff80
(decomp/paste/change_eptr.c) re-points the aPoints' slot eptrs (FUN_1802efe80) - the dimension stays associative with the moved entity -
and DAT_18143d678 = 1; FUN_1808d8820 then (l.3008-3012) DfRegenerateAsap: DfRegenAuto (config 15005 "Automatic?", y) -> DfCheckForRegen(1)
-> FUN_1803038e0 (any DraftIsDirty) -> DfRegenDatabase(0, 0, 0, 0, 0, undo) (decomp/dimregen/regen.c, regen2.c): every live drafting
entity through DfRegenEnt(E, first, 0, 0) = DraftIsAssoc + DraftIsDirty + FUN_1803042b0 (DraftGlobalsFromDim, the type's regeneration into
a copy, FUN_1803047c0 writes the body back). Each type's regeneration updates its aPoints first (FUN_180303a80 -> FUN_180024750 /
FUN_180024870 aPointUpdateWithEnt, decomp/dimregen/apupdate.c, dataentr.c) and computes only when one changed:
* aPoint kinds ported: '1' / '2' / 'E' on a line / arc (the parameter +0x30 clamped to curve_t1t2 = 0 .. 1; dataentr_ep: 'E' takes the
  end nearer t and becomes '1' / '2'), 'C' (an arc's centre), 'M' (eval_curve at 0.5), 'P' (a point), 'K' / 'V' (kept); the entity
  gone or of the wrong class: 'K' at its point (FUN_180303a80's failure branch). NOT PORTED (the dimension refused, left as it was, the
  Move's message says so): 'A' 'I' 'O' 'R' 'U', splines / surfaces / solids. Corpus kinds: K 1031, '1' 889, '2' 516, C 451, P 326, E 133,
  M 70, O 33, I 17, U 3.
* types: linear FUN_1803049e0 (the cursor = the anchor +0x1a8 of the updated aPoints + the offsets turned by calc_linear_angle, depth
  +0x370; calc_linear_dimension), angular FUN_180303b70 (df_angular_set_ep_angles of the updated aPoints, FUN_180020320's point + offsets,
  ang_code2quad(+0x2e8); calc_ang_dimension), circular FUN_180303e20 (DfGetCircularArc: the associative arc when its view is the
  dimension's - parallel but another view: map_arc_to_parallel_view NOT PORTED, refused -, else from the record; regenerated when the
  aPoint or the arc (view, radius 1e-10, start / sweep 1e-6) changed; the cursor by the offsets' angle + hvp normalised (FUN_180306330,
  decomp/dimregen/misc.c) at the radius adjusted by the change; calc_circular_dimension; a changed style is not valid - DfRegenDatabase's
  param 1 = 0 means no question), point FUN_180305b40 (core_ui cui_draft_pt.c dp_regen_point), ordinate (DM-7 2, below).
  perpendicular FUN_1803056d0 and tangent FUN_180305ca0 (ported 2026-12-02, below).
* perpendicular (FUN_1803056d0, decomp/dimregen/regen2.c ~1256-1360): the (mode != 1) + 3 aPoints refreshed (FUN_180303a80); none
  changed -> nothing; mode > 1 with two lines that intersect -> not valid (DAT_1813d8ce4 = 0x6991); else DfHvpAngle = the first line's
  orientation angle, the cursor from the anchor + offsets, calc_perp_dimension (viewer/draft_create_tan.c dc_regen_perp_aps).
* tangent (FUN_180305ca0): DfGetTangentArc of the record BEFORE the refresh (the associative arc of a parallel view, else rebuilt from
  the record); the (mode > 2) + 2 aPoints refreshed; regenerated when an aPoint changed or the arc differs from the record (radius 1e-10,
  start / sweep 1e-6, view: arc 1 +0x250 / +0x260 / +0x270, arc 2 (mode 1) +0x258 / +0x268 / +0x278, +0x328); DfMaintainTang, then
  calc_tangent_eps and calc_tangent_dimension (dc_regen_tangent_aps). DfRegenEnt passes param 3 = 0: the cursor is the regeneration's
  (DAT_1813d8cd2 = 0), not the placement.
  Checked: the parts written after the moves regenerate fully equal through tools/tests/draft_tan_test (the tangent / perpendicular
  oracle; perpendicular equal as the oracle's "Ctrl held" case before a move, as at creation). OFFSET.mcam's tangent dimension (an
  older record: trailing zeroes off, text '.250' stored) is written '.2' / '.3' after the moves - the record's own format (3 digits,
  trailing zeroes off), as draft_tan_test's "equal with trailing zeroes on" shows for the unmoved record.
* ordinates (DM-7 2; FUN_1803042b0 case 3, FUN_1803053a0, FUN_180305130, DraftIsDirty / FUN_1802ef500, decomp/dimregen/regen.c,
  regen2.c): DraftIsDirty of a zero ordinate (DfOrdType 1) whose aPoint moved runs DirtyOrdChildren (its children +0x123 = 1); a dirty
  child regenerates through its base - FUN_1803053a0 computes only for a record with +0x123 set and never for a zero ordinate, then
  FUN_180305130 takes every child of that base: the aPoint updated, the leader's first points +0x4c8 / +0x4e0 and the placement +0x310,
  the text point = the updated aPoint + the offsets moved to the text start / end by FUN_180255830 (h_txt_aln +0x122), the orientation
  from +0x5e8 (types 1 / 2), calc_ordinate_dimension with the base record (draft_ord.c do_calc_ordinate; +0x123 back to 0). A zero
  ordinate itself is never recomputed: its regeneration is not valid and, still dirty, FUN_1803046c0 clears DfRegenAuto (so moving the
  geometry under a base ordinate regenerates its children against the base as it is and turns automatic regeneration off - as decoded);
  a child or another ordinate whose aPoint moved without +0x123: the same. A Move of the base dimension itself (DM-6): df_change_eptr's
  FUN_1802efe60 re-points the children (in the session: dim_base, a made child's ent[1]; at the save mcam_saveops.c mv_old) and
  DirtyOrdChildren marks them; DfRegenerateAsap then regenerates them against the moved base (cui_dim.c dim_follow_move: the base pairs
  of the Move too; the save no longer sets +0x123 itself). Ours: the children computed one by one against their base (FUN_180305130
  does them in database order from the first dirty one - the same records).
* a regeneration that fails (not valid) leaving the entity dirty: FUN_1803047d0 -> FUN_1803046c0 (decomp/dimregen/misc2.c): with
  DfRegenDatabase's param 1 = 0 it only clears DfRegenAuto - the record stays as it was (re-pointed, dirty) and later edits no longer
  regenerate (ours: until the program restarts; the Move's message says so).
Ours: core_ui cui_dim.c dim_follow_move (rg_*), called by cui_xform.c xf_make for a Move with its (original, moved) pairs after the
originals are deleted; the records go through the drafting edit transaction into the Move's undo step (URec.dtx, cui_undo.c U_ENTS_MOD);
the save writes them as the part records' replacements / the session's (slot eptrs of entities made here: session tokens the save
resolves). Not done: the dimensions only re-pointed or transformed themselves (a transformed dimension's DAT_18143d678 = 1, case 0x40's
local_2b07, NOT DECODED: no regeneration for it); notes / leaders on moved geometry (df_change_eptr's N_ID case FUN_1802f0260, the note
regeneration FUN_180304c80) NOT PORTED; other editing commands that call DfRegenerateAsap (trim, drag ...) not wired.
Scenes: dim_geo_move (GUSSET's line under 4 dimensions moved: undo / redo, part written, project reopened and written again - equal),
dim_geo_move_all, dim_geo_copy (a copy: nothing follows), dim_geo_move_ord (ordinates: refused, message), dim_geo_move_ang (ROTATE's
angular dimension), dim_tan_move (OFFSET.mcam's tangent dimension: each arc moved, written), dim_tanperp_made (two tangent and one
perpendicular dimension made here, an arc and a line moved, undo / redo, written).

## 5. Tests (2026-11-29)
`tools/tests/dim_compare.sh OUTDIR` (dim_scenes.txt, 9 scenes, golden tools/tests/golden/dim): load, pick + delete + undo / redo + export +
reopen (GUSSET PLATE), hover highlight with a selection (EV: scene), Ctrl+A + delete + undo, a Horizontal dimension made here (pick, delete,
undo of the delete, undo / redo of its creation, project + part written and reopened), a made dimension deleted before the project is
saved (its GEO 0 placeholder keeps the next line's index), a part dimension deleted in a project (DEL idn), a PROJECT-FORMAT 2 project
(GEO / DIM / DEL lines remapped past the part's dimensions), Align on FIXTURE PLATE's ordinates then a replaced dimension deleted / undone
(the replacement goes and comes back with it). Other suites on the branch: the PROJECT-FORMAT line (2 -> 3) in 39 project goldens and
the made-here entity indices in 4 note scenes (CREATE_LINES has 9 dimensions, now entities before them) re-blessed; nothing else changed
against the last regress3 run (rg_lgt2) / master's planes and tool runs.

DM-1 scenes (2026-11-29): dim_assoc_delete / _keep / _ignore / _cancel / _setting (GUSSET PLATE: a line under several dimensions, each
answer of dialog 448, the drawing setting kept and preset), dim_assoc_made / _made_del (a Horizontal dimension made here: de-associated,
the project and part written and reopened; deleted with its line, undone), dim_assoc_ord_base (FIXTURE PLATE's X zero ordinate: its
children deleted with it, then de-associated: +0x108 / +0x123 cleared). The parts dump shows each aPoint's kind, slot flags and
point, +0x7ca and an ordinate's base. Other suites: unchanged against the first commit's run.

DM-2 scenes (2026-11-29): dim_level_hidden (REINFORCING PLATE: its 22 dimensions on level 2 hidden - not drawn, not picked, not in
Ctrl+A - and shown again), dim_level_made (a dimension made here on a level then hidden). diments prints the drafting layer's counts
("drafting: ..." for the part's records, "made here drawn N"). Other suites: unchanged against the DM-1 run.

DM-3 1 scenes (2026-11-29): dim_attr_part (GUSSET PLATE: colour, width, line style refused, point style, Change Level; undo / redo; written
and reopened), dim_attr_made (a made dimension's colour / width through the project and the part), dim_attr_level_hidden (Change Level
to a level then hidden: not drawn, not picked). The parts dump adds each record's width and styles.

DM-7 3 / perp-tangent scenes (2026-12-02): dim_paste_alone, dim_paste_geo, dim_cut_paste (6.3), dim_tan_move, dim_tanperp_made (6.4).
Other suites: see formats/TODO.md 2026-12-02.

DM-3 2 scene (2026-11-29): dim_hide (GUSSET PLATE: one dimension and a line kept, the other nine dimensions hidden - not drawn, not picked
- and shown again).

DM-4 scenes (2026-11-29): dim_note_delete / _keep / _ignore (ROTATE.mcam: two labels whose leader's first aPoint references a line; dialog 448
delete / keep / ignore, undo, the written part's leader aPoints, reopened). diments lists the notes that reference entities ("note ent").
Other suites (on int-dimsld f754ffc9's build + this item): unchanged against the earlier runs (wf 1/536, misc 5/128 = baseline).

DM-3b window scenes (2026-11-29): dim_win_inside / _partial / _cross / _outside (GUSSET PLATE: a window round everything, one round two texts
in modes inside / in + intersect / outside; the text boxes listed) and dim_win_hidden (a hidden level's dimensions not taken). Other suites
(note, wf, chain, misc, solid) unchanged against the DM-4 run.

DM-5 Transform scenes (2026-11-29): dim_xf_translate (copies of linear / circular dimensions, undo / redo, written and reopened), dim_xf_move
(Move, project saved and reopened), dim_xf_mirror (view 17), dim_xf_scale, dim_xf_rotate (30 degrees: refused, no built-in view), dim_xf_ord
(FIXTURE PLATE ordinates), dim_xf_ang (ROTATE.mcam's angular dimension).
DM-6 Move scenes (2026-11-29): dim_xf_move (the moved dimensions keep their ids through the project), dim_xf_move_ord (FIXTURE PLATE's
base ordinate moved alone: its children re-pointed in the session and the written part, regenerated against the moved base (DM-7 2), undo / redo, project, written again).
The parts dumps print each record's id and resolve an ordinate's base pointer to the base's id.
DM-6 (c) scene: dim_xf_rotate (geometry + two dimensions rotated 30 degrees: view 19 made, written in the part (the parts dump lists views
above 18) and in the project's VIEW line; project reopened and written again - equal; the written part reopened).
