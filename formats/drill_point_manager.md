# Drill Point Manager (Mastercam 2017 mcmill, dialog 2074)

Decoded 2026-12-05 (branch drill-pmgr) from decomp/mcmill_all.c, decomp/opman_tree_all.c and the mcmillres resources. The video
2rHWXQn4ZQ0 0:02-1:16 / 6:29-6:44 (~/mastercam-re/work/videos/tapping_notes.md A1) was the guide only. Code: viewer/core_ui/cui_drillpm.c
(model), viewer-qt/src/drillpmdlg.cpp (dialog), the Toolpaths manager's geometry row (managers.cpp `geomRow`).

## 1. How it opens
* A click on an op's Geometry row: COpMgrTree::Selchanged case -5 (opman_tree_all.c l.42221) -> EditSelectedGeometry (l.15851)
  -> mcmill `tp_pt_mgr(this, op, 0, 1, op[0x28b] == 0, ..)` (l.16706; also l.15416 / l.22142) for opcodes 2, 0x12, 0x37-0x39,
  0x4b, 100, 0x6a.
* tp_pt_mgr with param_3 = 0 (mcmill_all.c l.82859-82881): FUN_1800711b0(op, 1, 0); for opcode 2 the drill options
  DAT_1804f1810 get +0 = +2 = op +0x1202 (record 0x126a, the sort method); FUN_18008b0d0 runs the dialog; a changed method ->
  DAT_1804f1868 = 0xffff and op +0x94 = 1 (dirty). With the dialog's OK the op's DB record +0x1202 = the options' method
  (l.82946-82952).
* Ours: the drill op (CAM_DRILL) only; the other point ops keep their methods elsewhere (+0x12d2 opcode 0x12, +0x125a 0x6a):
  not opened.

## 2. The dialog (CDrillPtMgr: ctor FUN_180081390, vftable 0x180314e28, message map 0x1803151b0)
* Template 2074 (177 x 183): tree 25475, bitmap buttons 1140 / 25229 / 25226 / 25228 / 25227, "    Sort state:" 579, texts 575 /
  577, Re-Sort 576, OK, Help. Tooltips (FUN_180085a70): 25532 "Select item from graphics screen" (1140), 25536 "Move insert arrow
  up one item" (25229), 25533 "Move insert arrow down one item" (25226), 25535 "Position insert arrow after item" (25228), 25534
  "Scroll window so insert arrow is visible" (25227). Button bitmaps (FUN_1800855a0): 0x984, 0xfb, 0xfd, 0xff, 0x101 (which
  member holds which control: NOT DECODED, the template order assumed).
* OnInitDialog FUN_180086bc0: the menu (FUN_180085770), images, the fill FUN_180085bf0(this, -1), the arrow selected
  (FUN_180084e30(this, 1)), the sort state (FUN_180088460).
* The fill (FUN_180085bf0): the tree cleared; one item per TP record of the op (kinds 1 / 0x1b; 'B' / 'G' bolt circle / grid
  patterns as groups, FUN_180082640 / FUN_180082920 - never made here); the arrow item (no data) appended last (FUN_180082d70),
  or at index param_2.
* An item's label (FUN_180083070): the TP's name +0x116; empty -> mcmillres 2883 "unnamed drill point" + " " + the dialog's
  counter +0x65a0 (1 from the ctor, +1 per unnamed item, never reset: a refill numbers on).
* Sort state (FUN_180070c00): 575 = 2287 "On" when the options' method > 0, else 2288 "Off"; 577 = the method's name, or with
  Off the last method's (2226 + last), 116 "None" when last < 1.

## 3. Controls and menu
* 25229 / 25226 (FUN_180086f90 / FUN_180086c50): FUN_180084e30(this, 1) selects the arrow first, so these always move the arrow:
  removed (FUN_180084190) and inserted one row up / down (FUN_180082c00); down stops at the last row.
* 25228 (FUN_180086ed0): the arrow after the selected point (the point stays selected). 25227 (FUN_180086e20): the arrow
  selected and scrolled into view.
* 1140 (FUN_180087970 -> FUN_180075e50): a graphics pick; the nearest point within sel_dist (world_to_2d in the graphics view)
  is selected in the tree.
* Re-Sort 576 (FUN_180087710): with last >= 0: options method = last, FUN_1800711b0(op, 1, 1), refill.
* FUN_1800711b0(op, 1, 1) (every sort here): DAT_1804f1868 = -1, the options' method = op +0x1202 (opcode 2), and when it differs
  from DAT_1804f1868 and the op's list entry has +0x88 > 0, FUN_180076d20 sorts every point (method 0: its default case, no
  sort). So a sort always uses op +0x1202, which only Sort options writes here. +0x88 = the TP point count (corrected 2026-12-16).
* Context menu (FUN_180085770; ids / strings): 10 Add points... (1291), 11 Reselect all (1294), 12 Sort options... (1296),
  13 Reverse (1313) | 14 Delete points... (1297) | 15 Expand all (1309), 16 Collapse all (1311), 17 Explode pattern (1312) |
  18 Reselect 1 (1298), 19 Change at point... (1299) | 21 Rename (1303).
* Enable rules (FUN_1800867f0, WM_CONTEXTMENU): everything grey while busy (+0x66ba). Selected item = the arrow: Add / Sort /
  Reverse on, Reselect 1 / Change at point / Rename grey. Else Add / Sort / Reverse grey iff the Drill Point Selection is up
  (DAT_1804fbe48); Change at point only for a drill, non-multiaxis op; Rename on. Reselect all / Delete grey only when busy.
  Expand / Collapse grey without pattern items; Explode only on a pattern; Reselect 1 grey on a pattern or the arrow.
* 10 Add points (FUN_180082e40): busy; a method on -> options last = method, method = 0; the TP after the arrow; FUN_180071300 ->
  tp_pt_mgr(this, op, 1, 1, 1, ..) = the Drill Point Selection, its points inserted before that TP; refill with the arrow after
  them (FUN_180085bf0(this, added + arrow)); FUN_1800711b0(op, 1, 1) - which reloads the method from op +0x1202 and sorts every
  point when it is on. The tree is not filled again after that sort; but the selection's own case 0x13 has already sorted the stored list
  (DAT_1804f1868 = 0xffff) before the fill, so the rows show the **sorted** order (TAP-4, corrected 2026-12-16).
* 11 Reselect all (FUN_180087ec0): FUN_180083780 deletes every point, then Add points.
* 18 Reselect 1 (FUN_180087d90): the selected item deleted (FUN_180084430, with DAT_18043ed30 = 0: its sorts ask for no start point), the arrow at
  its row, Add points in one-pick mode (DAT_1804f17ed: the selection closes itself after the pick, OnManualPb l.93888; Mask on Arc, Sorting.. grey),
  the new point named as the old one (FUN_18007b260). With a method on it is then sorted like any added point.
* 19 Change at point (FUN_1800833f0): the point's own heights / feeds dialog (CDrillChangeAtPt 2299, +0x1560 = 1): section 7.
* 12 Sort options (FUN_180088350): point_sort_dialog on the options (formats/drill_sort.md 6); op +0x1202 = the options'
  method; FUN_1800711b0(op, 1, 1); refill; a method > 0 becomes the last one.
* 13 Reverse (FUN_180087f20): FUN_1800711b0(op, 1, 1); FUN_180077290 reverses the TP list (FUN_18006cdc0 writes it) and with a
  method on shows 2386 "Point sorting turned OFF" (title 2289 "Toolpath Point Manager"), options method = 0, DAT_1804f1868 =
  0xffff; op dirty; FUN_1800711b0(op, 1, 1) again; refill. The second call loads the method from op +0x1202 again, and nothing here clears that
  (FUN_18006cdc0 / FUN_180071a70 rewrite TP records only), so with a method on the reversed list is **sorted again**: only ties turn round, and the
  message is wrong (TAP-5, decoded 2026-12-16).
* 14 Delete points (FUN_180084350): busy; FUN_180074b90(op, 0, ..): get_event picks (2380 "Select points to delete, <ESC> to
  quit"), each the nearest point (FUN_180075e50) marked deleted; Esc ends; FUN_1800711b0(op, 1, 1); refill.
* 21 Rename: TVM_EDITLABEL; the end (FUN_180086aa0) cuts the text at 0x28 chars and rewrites the TP's +0x116.
* OK (FUN_180087640) / the close box (FUN_1800867a0) post 0x409 (FUN_180084a80): every list change was written to the database
  at once, so both keep the points; only OK writes the method (section 1).

## 4. Ours (2026-12-05)
* Ported: the list (labels, arrow), 1140, 25229 / 25226 / 25228 / 25227, Re-Sort, the Sort state, the menu with the decoded
  enable rules, Add points (the Drill Point Selection inserts at the arrow), Sort options (the Drill Point Selection's Sorting
  dialog), Reverse with the method off, Delete points (picks, Esc), OK / close. The op: ours -> its points changed in place and
  dirty; stored -> marked dirty with the changed points (op_mark_dirty_edit, CamOp.holes_edited: the save writes fresh TP
  records). A reorder that changes the first point moves the resolved heights (`cam_drill_rebase`, drill_sort.md 11).
* Since 2026-12-16: Reselect all, Reselect 1, Rename, Reverse with a method on (as decoded), Point to Point / rotary / cross sorts with their start pick
  (the dialog waits, dpm_busy 5). Scenes dpm_rev_sorted, dpm_reselect, dpm_start_esc; step `dpmrename:TEXT`.
* Greyed (NOT PORTED): Expand / Collapse / Explode grey by the decoded rules (no pattern items are made here). Help.
* The sorts nobody asked for (since 2026-12-16, user decision): section 6.
* Ours: a Rename of a stored op's point marks the op dirty (its points are rewritten through the edit path); Mastercam does not.
* Labels: an op made here shows "Point n" (the name its save writes, mcam_saveops.c;
  Mastercam: the selection's case 0x13, mcmillres 2513 + a counter, mcmill_all.c l.77996-78000 / l.78036-78040); a stored op shows its TP names (TpRef.name), or "unnamed drill point N".
* Script steps (cui_dpm_script): dpm:OP, dpmdump, dpmup / dpmdown / dpmafter / dpmshow, dpmsel:ROW, dpmresort, dpmmenu,
  dpmact:ID, dpmpick, dpmesc, dpmok, dpmclose; Qt: dpmdlg (the dialog's rows). Scenes: op_scenes.txt dpm_arrow, dpm_sortopt,
  dpm_add, dpm_delete, dpm_reverse, dpm_pick, dpm_stored.

## 5. Mask on Arc (Drill Point Selection)
* CDrillPtSelection::OnMaskOnArcPb (@18008ca30): FUN_180066e70((Tolerance 0x3100 + tol_exref) * 0.5) = the radius tolerance
  DAT_1804f6ae8; FUN_180073610 case 8 -> FUN_18006ebc0(1, ..): select_ent 2282 "Select arc to match" (an arc), its radius ->
  Diameter 0x2308 = 2 r; case 9 -> FUN_18006ebc0(0, ..): select_ents 2510 "Select arcs, press Enter when finished" (or the
  window 2511 "Pick window corners"), mask arcs only (set_clr_sel_bits 0x1f1fff, get_ent type 4). An arc is taken when its
  view is parallel to the reference arc's (views_parallel), |r - r_ref| < the radius tolerance, and both are full circles or
  neither (|sweep| within tol_exref of 2 pi); its centre (view_to_world) becomes a point (init_tp_ent 'C'). None taken ->
  post_warning 0x95f. Defaults (RegisterVariable): Diameter 20.0, Tolerance 0.02 (SaveDialogData keeps them).
* Solid hole edges: FUN_18006ebc0 walks database arcs only (type 4); a solid's circle edges are not candidates in 2017.
* Ours (2026-12-05, core_ui cui_chain.c `drill_mask_begin` / `drill_mask_end`): the button starts the reference pick (an arc;
  Diameter shown = 2 r), then arc picks collect the selection and Enter matches them in database order by the rule above (the
  Tolerance field is editable). The view test is views_parallel (mccore @1803418c0, decomp/xform/gaps/mc_views.c:265): |dot of
  the two views' normals| > 0.9999996. Not ported: the window corners option (2511), post_warning's window (the text goes to the status line).
  Scene drill_mask_arc. Solid hole edges are not matched (2017 does not either).

## 6. Sorts without a change of the op (2026-12-16, user decision: follow Mastercam)
FUN_1800711b0(op, .., force) (decomp/mcmill_all.c l.75776) compares op +0x1202 with DAT_1804f1868, the method of the session's **last** sort, whatever op
that was (0xffff at first, l.82787; also after Reverse with a method on, after a close with the method changed, l.82877-82881, and before the sort of new
picks). Not forced, it sorts only when they differ; forced, it always sorts. The op must have points (+0x88 > 0). Method 0 sorts nothing, but becomes the last one.
The session's depth filter (> 0) runs before each of these.
* **Opening the manager** (tp_pt_mgr l.82861): not forced. So an op whose stored order is not its method's is put in order, unless the last sort of
  the session had the same method. A Point to Point / cross method asks for its start point before the dialog appears; Esc: not sorted.
* **Add points cancelled** (FUN_180082e40, l.88186): forced. The list is not filled again, so the labels stay while the points behind them change.
* **Sort options cancelled** (FUN_180088350, l.91290-91320): point_sort_dialog's result is not looked at. The old method is stored again, forced sort, refill.
* **What the op keeps:** the sorted records are written at once (FUN_18006cdc0 -> rewrite_ent_assoc(.., 0), decomp/mccore_dbread.c), so the close box and OK both
  keep the new order. The op is not dirty and keeps its NCI: the posted program changes only when the op is regenerated. OK marks it dirty for op +0x94
  set, or a changed sum over the point records (FUN_18008a9b0, FUN_180089d20), taken as the dialog comes up, after the opening sort; the sum does not see an order.
* Opening a part and regenerating call none of this: the stored order stays.
* Ours: `drill_sorted_m` (DAT_1804f1868), `op_points_order` (cui_dirty.c). An op made here keeps its toolpath's order in `CamOp.holes` and the list's order in
  `Hole.ord` (project line HOLEORD; a regeneration applies it). A stored op: `McamFile.tpord` (project line TPORDER); the save permutes the records, each place
  keeping its eptr (+0x20), as FUN_180071a70 does. FBM Drill's own forced sort (FUN_1800b8740 l.130160) sets `drill_sorted_m` too.
* Ours: points deleted by the depth filter in one of these sorts make the op dirty, as any deletion does (DeleteToolpathEntities -> delete_ent_assoc with its
  update flag, decomp/surftrim/trim_surf_closure.c); whether that call sets op +0x94 was not followed.
* Scenes: dpm_open_sort (a stored op: close, OK, post, save, project), dpm_open_sort_ours, dpm_open_sort_z, dpm_cancel_add, dpm_cancel_opts, dpm_open_start.

## 7. Edit... / Change at point: Drill change at point (2299) (threadmill-ui5-dps, TMUI-5; core_ui cui_drillchg.c, Qt chaindlg.cpp DrillChgDialog)

* Edit... (CDrillPtSelection::OnEditPb @18008c410, l.94011; greyed only by Reselect 1): the picks stored first (case 0x13), FUN_180075be0
  (l.79047) prompt 2286 "Select point to edit", FUN_180075e50 (l.79168) the list's nearest point (sel_dist; Esc = none); its record among the
  op's kind 1 records (a solid point 0x1b never matches: nothing); the selection hidden, CDrillChangeAtPt (FUN_18007b4e0, without product bit 8)
  with +0x1560 = 0. Drill Point Manager 19 (FUN_1800833f0, l.88358): the selected item (kinds 1 / 3 / 5), the manager suspended, +0x1560 = 1,
  afterwards DAT_1804fbdfd = the dialog's changed flag. Menu enable (FUN_1800867f0 l.90448): op_is_drill and not op_is_multiax, not on the arrow.
* Template 2299 (188 x 449): checks 273 Jump height / 1349 Clearance / 282 Retract / 1401 Depth / 292 Feedrate / 1411 Dwell, edits 270 / 279 / 285 /
  314 / 290 / 316, toggles 276 / 1345 / 287 / 1100 / 289 / 294 (+0xc820..+0xc825; handlers flip and FUN_1802c99d0 redraws: on = BMP 0x10c 268
  "subsequent", off = 0x10a 266 "selected"), labels 390 / 392 / 394 (2552 Abs / 2553 Incr from op +0x110 / +0x130 / +0x140, FUN_1802c8e60), 1355
  Stop, 378 Coolant, Manual Entry 297 + text 299 + Before / With / After 301 / 303 / 305 + As comment / As code 307 / 309, 311 + Canned Text 312.
  Message maps read from mcmill.dll (0x180313720 / base 0x180379cc0).
* Load (FUN_18007c2a0 -> FUN_1802c95f0): checks and toggles off; each value the record's when set (+0xd8 jump > -1e38 else 0, +0x140 / +0x148 /
  +0x150 / +0x158 else op +0x108 / +0x128 / +0x310 / +0x11e8, +0xe0 < 1e38 else op +0x138, with op +0x140 shown minus the point's view Z);
  1349 greyed when op +0x111 off or op +0x2b1 on; stop +0x162, coolant +0x160, canned block +0xee (check on when its first short is set).
* Enable (FUN_1802c8fb0 + FUN_18007c1f0): edit + toggle with their check; Feedrate / Dwell / Manual Entry / Stop / Coolant only with +0x1560;
  Canned Text with 311.
* OK (FUN_18007bbb0 / FUN_1802c9ea0): from the picked record on, each checked field into the picked record and, with its toggle on, into every
  later one; Stop / coolant / manual entry / canned text into the picked record only; a check off clears nothing; changed = values or toggles
  differ from the load.
* Ours: Hole.own (cam2d.h HoleOwn) + has_dep / dep; saved into the TP point record (mcam_saveops.c tp_own_write) and the project file (HOLEOWN
  line). Toolpath: own clearance / retract honoured (cam_drill_point_heights, as bnci_drill l.69830-69833 and nci_write.c drill_section's d_ovr);
  **TMUI-6**: own jump height / feed / dwell ported (cam2d.c cam_drill_steps = bnci_drill's loop l.69734-70282: a jump point stays in its cycle,
  drilled from B, then 80 and the rapids at the jump height over it and the next point, back to the previous height over the next; feed / dwell
  into its 81 / 100), used by gen_drill and the LinuxCNC post's events. Checked through the Mastercam post (MPFAN.pst, scene tmui6_pp): point 2
  "( HELLO )" (manual entry as comment, before), "X40. F123." (own feed), "G80 / Z30. / X70. / Z25." (jump 30) then a new G81 - the LinuxCNC
  post writes the same motion. Own coolant / stop / manual entry / canned text: no motion; written by nci_write.c for a Mastercam post; the
  LinuxCNC post refuses an op with them (stored_events marks the 1005-1007 / 1026 / 1025 records after the op's first 81, a 100's +0x70 stop /
  coolant bits, an 81's +0xa0 other than 0x4001; camop_events_at's op of ours by its HoleOwn) - question TMUI-6b. Coolant (run_coolant_dialog) and Canned Text
  (CannedTextDialog) buttons greyed: NOT PORTED. A stored op whose points have own values is still refused by cam_fileop ("stays as stored").
  The defaults shown for a new op: the defaults op record of its type (the op in Mastercam is InitOperation's).

## 8. Subprograms... (threadmill-ui5-dps, TMUI-5; core_ui cui_drillchg.c, Qt chaindlg.cpp SelOpDialog)

* OnSubprogramsPb @18008d010 (l.94446) -> FUN_180073610 case 1, case 0x10 (l.77608-77777); enable = case 0xf (l.77590-77598): op given, list
  empty or DAT_1804f17a6 (tp_pt_mgr's 4th argument, 1 from the manager's Add points), not tp_pt_mgr mode 0x10 (Toolpath Type page Select,
  Auto Drill), op_is_drill or opcode 0x4b. Rule failed: post_warning 2512 "Drilling operation is required".
* oplist_dialog @1801a96b0 (l.295817): not opened with fewer than 2 opcode-2 ops counting the op (or none without it); CSelOpDlg template 320
  "Select drill operations" (tree 1987 filtered to opcode 2, radios 541 Absolute / 542 Incremental, Incremental first: FUN_1801a9330); OK
  FUN_1801a9580: the ids, status 1 Absolute / 2 Incremental.
* OK: tp_del_all (every TP record of the op), add_opid_op (one kind 0x17 record per op: +0x68 op id, +0x88 op eptr, +0x98 the referenced id),
  set_subpgm_status (NOT DECODED), op +0x34 = status (short, record 0x9c), then case 0x13 and the selection closes. Cancel (result 0): nothing,
  the selection stays.
* Ours: CamParams sub_on / sub_n / sub_id / sub_status, the 0x17 records in the save, SUBPGM line in the project file. **TMUI-6** (decoded:
  formats/threadmill_video_compare.md 7 row 2): the 0x17 records' +0x9c = the status (add_opid_op @1800d69a0), the op's +0x13c / +0x2f2 / +0x2f3;
  set_subpgm_status @1800d7030 on the referenced ops (record patches 0x1300 / 0x1301, the ops dirty: Mastercam regenerates them at once -
  ours leaves them dirty); the toolpath = the op's cycle over the referenced ops' points (tp_get_all @1800360e0; cam2d.c gen_drill via
  cam_set_op_points_fn). Posting: the Mastercam post path still refuses it (nci_write.c op_is_opid: section E not ported), the LinuxCNC post refuses
  it (question TMUI-6a). Not ported: the earlier choice's pre-selection (DAT_1804ff928 from the list case
  0x10 frees), the tree's group nodes (ours a flat list of the part's opcode-2 ops), Subprograms in the manager's Add points (greyed).
