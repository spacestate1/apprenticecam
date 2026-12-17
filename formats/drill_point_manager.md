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
* 19 Change at point (FUN_1800833f0): the point's own heights / feeds dialog: not decoded further.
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
* Greyed (NOT PORTED): Change at point; Expand / Collapse / Explode grey by the decoded rules (no pattern items are made here). Help.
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
