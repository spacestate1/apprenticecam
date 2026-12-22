# apprenticeCAM to-do list

The work queue in one place. Details live in the linked docs. The user's answers are in `user_decisions.md`.
When an item is done, mark it done here (with the commit) and record it in the doc it links to.

**Where we are now: `status_2026-12-16.md`.**

## 2026-12-22: session wind-down - where each line of work stops (all merged into master 021fe5f3; rg_m108 clean)
- Posting: next is post-lnci-31's list in formats/post_gaps.md 6.1 ("post-lnci-31" paragraph): DPM sort with bolt / grid points
  (FUN_18006dab0, answer (b): as Mastercam), depth filter / Add / Delete writers, Rough Z noise, breaks() with a user postblock,
  `vb = 1e3 + 2`, ApplyControlDefaultTypeValue / SetNciArrayEnum, the lathe home DLL harness; bug: cam_fileop.c reads a bolt /
  grid point's +0x98 as world (it is the view frame).
- Thread Mill video: formats/threadmill_video_compare.md 8 (TMUI-6a o-word subs blocked on nci_write.c drill_section using
  tp_get_all for Subprograms / 0x17 ops; point values lost in cam_op_from_file; not-started list there). TMUI-6c: check with a real
  Mastercam open + save whether the open-time NC name rewrite (FUN_1802a8ce0) is saved into untouched ops (ours: not saved).
- ModuleWorks DataModel 3: formats/mw_engine.md 10.bn (slice 2 cuts next, then GetMesh / Render, cylinder / revolved fills,
  turning, the DM1/DM3 choice FUN_180030940).
- UI fuzz: formats/ui_fuzz.md (campaigns FOCUS=toolpaths / opdlg / toolmgr / none, EXIT=N, ASan toolpaths not run; scripts in
  the session scratch fuzz5). Open: INTERRUPT_INLINE reader 0x18016ce20 (wireframe sketch commands end a pick as decoded now).
  The user's live config has no ui/ft_inline.tsv until tools/setup_from_install.py is rerun (the gate is then off: as before).
- Flaky: bad_input_test ".step files 0..9 together HANG" under full-run load (rg_m108); passes alone in 24 s (rg_m108b).

## 2026-12-19: planes suite traced (formats/planes_suite_trace.md; branch planes-suite, NOT merged)
- [x] 40/43 -> 2/43: 21 explained causes blessed; the chain depth now follows the chain's direction (chain_endpoint, R1); saved parts
  byte-reproducible under MCAMUI_TEST_TIME (tool GUIDs, XT DATE: E1).
- [x] R2 (done 2026-12-19, post-full-7 0a43320b, PL-1 (a)): ops in a Tplane other than Top lose their arc records (cam2d.c drops the tags after the plane mapping; the session post
  refits, the NCI writer writes chords). Mastercam keeps the arcs (NS-3). Then re-bless planes pl_view_arc_right / pl_bottom_save_reopen
  NC (the latter's golden already holds the expected program). Question PL-1.


## 2026-12-21: threadmill-video - thread milling tutorial QbnapVCwDZ8 (Mastercam Mill 2017, inch; formats/threadmill_video_compare.md; branch threadmill-video, NOT merged; comparison only)
- [x] Cut Parameters 1422 caption Climb / Conventional (FUN_180192d70 / FUN_180192c50, strings 0xa51 / 0xa52) - threadmill-ui (section 5 of the doc).
- [x] New tool from the op's Tool page (Define Tool > Finish) selected in the op (AddNewTool) - threadmill-ui.
- [x] Teeth / pitch from a thread-mill tool: init_op_tool_info (new op) and the Cut page's UWM_TOOL_CHANGED FUN_1801928d0 (pick); the uncited
  pitch line removed - threadmill-ui. Open: whether the Cut page is mapped before it is shown (the video's 2nd op).
- [x] Thread Mill page pictures 2824 / 2969 / 2825 - threadmill-ui; the ours "0 points defined!" line removed.
- [x] Drill Point Selection: Sorting for every point op (TMUI-1: the method in the op's own field, Thread Mill = bytes 2-3 of the
  allowance 0x1268), collapsed 277 / expanded 2300, Last, the manual button bitmap - threadmill-ui2. "Enter new NC name" decoded
  (PromptNewNciPath, config 22012 / 22013), not ported: question TMUI-2. Op dialog reals "%.6g" vs MCReal "%.*f": question TMUI-3.
- [x] TMUI-3 op page reals as make_mcreal_str (6 places; 3 on 3299 / 3301; Tool page) - threadmill-ui3. TMUI-1 (b) decoded: the Cut page exists
  only once shown (ActiveNewPage), ours already. Drill Point Selection Entities / Window Points - threadmill-ui3.
- [x] TMUI-4 (threadmill-ui4): Linking "Top of thread" minimum = Thread depth (UIEditReal::Validate / InvalidRealField tip); point ops'
  Toolpath Type page 2800 (type list, picture, counts, type switch = ChangeOperationType; drawn icons / pictures with no pack).
  Left on it: Point as the new type, a stored op's type change (its save), the Select / Remove buttons (tp_pt_mgr modes 0 / 2 / 0x10).
- [x] TMUI-5 (threadmill-ui5): Toolpath Type page Select / Remove (tp_pt_mgr 0 / 2 / 0x10, run_tp_pt_bar / run_tp_pt_delete_bar),
  switch to Point, a stored op's type change; Drill Point Manager for Circle Mill / Helix Bore / Thread Mill; Drill Point Selection
  Automatic / Edit... / Change at point / Subprograms... (dialog + records), Last kind 1 only; "Enter new NC name" + InitFileName(2)
  naming rules (TMUI-2); Multi Passes tree disabled state (FUN_180194820), QV Tool Length, disabled picture (AfxDrawGrayBitmap);
  Backplot part colour decoded as not existing (one tool colour; the orange = Quick verify).
- [x] TMUI-6 (threadmill-ui6, threadmill_video_compare.md 7): per-point jump / feed / dwell in the drill toolpath + LinuxCNC post (cam_drill_steps =
  bnci_drill); Subprograms references saved as Mastercam + set_subpgm_status + toolpath over the referenced points; stored NCI names rebased
  to the group's folder (FUN_1802a8ce0), IncrementFileName, Manual Entry named at start; QV Axis Combination row; Apply bitmap module = uictrls.
- [x] TMUI-7 (threadmill-ui7, threadmill_video_compare.md 8): int-m66 merged (kind 0x17 both models); TMUI-6b ported on the LinuxCNC post (a
  point's manual entry as comment before / after, Stop as M0 on a further point's block, coolant M9 / M8 / M7 on the next rapid / feed block;
  a further point's dwell not written, TMUI-7b); a Subprograms op saved (its 0x17 records are its items); the rebased NC names saved (withdrawn by ship-fix: TMUI-6c).
- [ ] TMUI-6c: does Mastercam's save write the names FUN_1802a8ce0 rewrote at open (SetOperation(op, 0, 1)) into untouched stored ops?
  Check with a Mastercam open + save of an X9 part from another machine (peloader or the user's Mastercam); ours keeps the stored bytes.
- [ ] TMUI-6 open: nci_write.c drill_section's point list for a Subprograms / 0x17 op must be tp_get_all's expansion (posting agent's file;
  "drill: no points" / "the referenced section's records do not follow these points") - then TMUI-6a (LinuxCNC o-word subs, mirroring
  Mastercam's 1018 / 1019 order; still refused); TMUI-7a (M0 kept) / TMUI-7b (no P on further points) decided; still refused on LinuxCNC: 1006 / 1007 / 1026 manual entry, canned text, parentheses; cam_op_from_file
  does not load a stored op's points' own values (TP +0x150..+0x2c6: cam_cli fileop / nciw-replace drop them); set_subpgm_status's regenerate
  of the referenced ops (ours leaves them dirty); Coolant / Canned Text buttons of "Drill change at point"; NC naming: mode 1 (default machine
  definition Comment), mill-turn (+0x250), ProdBits & 0x10, the rebase message box 5028 / 5253 / 5217, the NC folder at post (NCPrefix), prompt
  hooks for Auto Drill / Start Hole / FBM ops / lathe / Probe; Axis Combination page 6569 (decoded; SetOp*FromAxisCombo NOT DECODED);
  FUN_1801879e0 (decoded, not ported); tool profile import from level / file; Backplot Quick verify (decoded, backplot.md 13.5: port the band).
- [x] TMUI-5 (threadmill-ui5-twiz, toolmanager_ui.md 2.5b): preview scale bar + backdrop, RenderImportedToolInWizard kept, custom tool
  profiles stored (.tooldb / part archive / project), drawn, imported from .dxf, saved to a level.
- [ ] TMUI-6 tool profiles (toolmanager_ui.md 2.5c): tlcore gaps checked against tlcore.dll (bottom connector ported); save-to-level = hidden
  level (as ours) + 300-char name; Import from level and Mastercam file import decoded, not ported; STEP import decoded (silhouette kernel +
  STEP reader needed); DXF: layer names exact "CUT" / "NOCUT" case-insensitive, entity / unit / error-code rules decoded, the mcce.dll union
  (MCCECalcPockUnion) + ~7 helpers NOT DECODED, so ours still takes entities directly; row colours after a sort; delete_tool leaves
  TlProfileData rows; a wizard-made new tool is not written into an exported .mcam (0 new tools: existing limit).
- [x] Verify position bar coloured per operation (GrayOutColorProgressBar / UpdateOperationSlider; vf_bar, SimColorBar; scene sim_posbar).
- [x] **Backplot/Verify Options** ported 2026-12-18 (branch video-c2Yh-b, SIM-OPT1; formats/simulator.md 15). Left: the margins of source 2
  (FUN_180031bc0 overwrites them from 0x180060690, its writers NOT DECODED), how mcverify turns fixture levels into meshes (FUN_18003f070's
  virtual call; ours: the surfaces / solids / meshes on the levels), FixtureVisAlpha 0.5 (opaque here), the stock WCS of Scan toolpath(s) when
  the WCS is not Top, Mastercam's own stock model result (ours cuts its sources), a part written by Mastercam with a FixtureEnt to check the record,
  the fixture selection's highlight. Check against fixture (SIM-FIX1): ModuleWorks' McamCollisionChecker NOT DECODED - nothing until it is.
- [ ] Simulator Options window (options.baml): General (moves before / after, collision tolerance, check against fixture / workpiece,
  engine, interpolation step, adaptive quality, auto start) and Graphics. Decodable (baml + resx), not ported.
- [ ] Rapid / Total Time in the Simulator's Move List: ToolpathInfo.cs adds length / EnrichedMove::GetFeedRate - native mwsimstreammanager code,
  NOT DECODED (Backplot's Info shows them since 2026-12-18, SIM-TIME1: simulator.md 15.6).
- [ ] Workpiece / Tool Components / Initial Stock visibility (greyed): the workpiece entity list MachSim sends is NOT DECODED.
- [ ] Move List categories "Move Info / Toolpath Info / Verbose" (PropertyGrid categories in the video) - ours is a flat table.
## 2026-12-18: video-1yGH - basic drawing tutorial (Mastercam Design 2017, inch; formats/drawing_video_compare.md; branch video-1yGH, NOT merged)
- [x] Bolt Circle: the Arcs field is the hole DIAMETER (combo 0x2e5 = holeRadius x 2, FUN_1800637a0 / OnInitDialog FUN_180063460); master
  showed the radius.
- [x] Bolt Circle: Full Circle sync (FUN_1800650d0): angle = 360 / n with the number radio, n = ceil(360 / angle) with the angle radio
  (the two untexted radios 0x2828 / 0x2829, reset to the number radio at every start), Points and Arcs both off -> Arcs on.
- [x] Bolt Circle prompt: none after the base point pick, "Select position of base point" again after Apply (OnBoltCircle get_event
  sets its prompt to "" after every event; Apply reloads 5844).
- [x] Level Manager: double-click on a row's Number cell makes that level main (FUN_180248f50 -> FUN_180479c20).
- [x] A new part lists level 1 visible (init_db -> LevelData::resetLevels setLevel(1, 1, 1)); master showed it unchecked until an
  entity was stored.
- Test: tools/tests/vid_drawing_check.sh (regress_par.sh).
- [x] Point Position: Thread Point / Cut Point modes = point styles 7 / 8 (PP-1, video-1yGH-b; formats/wireframe.md Points, glyphs
  decomp/mastercam_point_thread_cut.c). Test: tools/tests/bolt_pp_check.sh 8.
- [ ] Thread / cut points in lathe ops (chain bit 0x10, chaining config 6010, change_thrd_cut FUN_18021ed20) NOT DECODED.
- [x] Bolt Circle as Mastercam's floating dialog 10266 (BC-1, video-1yGH-b): Rotary Axis group, removal lists, Reverse, the combos'
  typed values, BoltCircleParams.prm (config folder). Test: tools/tests/bolt_pp_check.sh.
- [x] Bolt Circle leftovers (BC-3, video-1yGH-c): OK / Apply / Help bitmaps, field colour config 5050, expressions (Evaluate DDX +
  clue), recent lists (saveRecentCombo: kept only when the Sketcher History key exists), 0x8000 rebuild codes (status_poll), the
  outside end drops. formats/wireframe.md Bolt Circle. Test: tools/tests/bolt_pp_check.sh 9-12.
- [ ] Bolt Circle NOT DECODED: the Cplane when not Rotary.
- [x] UI-1b (video-1yGH-d): MCDialog / MCVertDialog / MCPropertySheet::OnInitDialog's place = the managers' first bar's top-left
  (formats/ui.md "Where floating dialogs open"): Bolt Circle, Chaining (+ its kept rect), Chain Manager + Start point, Plane
  Selection (first time), Toolpath parameters, Tool filter, Edit Common Parameters, Assembly Has Changed. Test bolt_pp_check.sh 13.
- [x] UI-1b (video-1yGH-e): every other floating dialog checked (RTTI + OnInitDialog slot, formats/ui.md "Where floating dialogs
  open"); +0x7e0 = CMainFrame's CSplitter window around the graphics view (confirmed).
- [ ] UI-1b leftovers, class not confirmed (right-hand edge, UI-1): Stock Model (RunStockModelDialog's class), Screen Grid (Config
  page 1589), probe dialogs (mcprobe / Renishaw DLLs not in Ghidra), WPF Tool wizard / Coolant (their WindowStartupLocation).
- [x] Thread / Cut Points (PP-2): Wire EDM only (GetProdEnableBits 0x10 = machine type 5), mclathe imports none of it - nothing to port
  for Lathe; formats/wireframe.md Points.
- [ ] Planes manager: the fields under the list (Work offset, Color, X / Y / Z origin, Comment) NOT DECODED.
## 2026-12-18: video-c2Yh - simulation tutorial c2Yh0e5WCF8 (Mastercam Mill 2017, inch; formats/sim_video_compare.md; branch video-c2Yh, NOT merged)
- [x] Verify position bar coloured per operation (GrayOutColorProgressBar / UpdateOperationSlider; vf_bar, SimColorBar; scene sim_posbar).
- [x] **Backplot/Verify Options** ported 2026-12-18 (branch video-c2Yh-b, SIM-OPT1; formats/simulator.md 15). Left: the margins of source 2
  (FUN_180031bc0 overwrites them from 0x180060690, its writers NOT DECODED), the stock WCS of Scan toolpath(s) when the WCS is not Top,
  Mastercam's own stock model result (ours cuts its sources; SIM-SM1: kept with the amber note), the fixture selection's highlight. Check against
  fixture (SIM-FIX1): ModuleWorks' McamCollisionChecker NOT DECODED - nothing until it is.
- [x] Round 3 (branch video-c2Yh-c, 2026-12-19; simulator.md 15.3 / 15.4 / 15.6): SIM-FIX2 FixtureEnt writing switched off (`FIX_WRITE 0`);
  SIM-FIX3 the levels -> meshes rule decoded (machsim FUN_180832d30: mask 0x110100, not blanked, level in the list, no Boolean tool solid) and
  followed; fixtures three-state (CV_SHOW opaque = the default, CV_TRANSPARENT at FixtureVisAlpha 0.5); the cylinder's facet count decoded
  (FUN_1803bcf30 at the STL mesh tolerance); SIM-TIME2 Move List Rapid / Total Time = length / RapidFeedrate(op) (mcverify +0x860 -> sim +0x58).
- [ ] **Switch FixtureEnt writing back on** (`mcam_saveops.c FIX_WRITE`) once the user sends a part saved by Mastercam with fixtures and the record
  checks out against it (SIM-FIX2).
- [x] Fixture tessellation (SIM-MESH1, video-c2Yh-d; simulator.md 15.4): FUN_180831560 decoded - surfaces = generate_surf_triangles
  (make_surf_polygons) at the workpiece tolerance (ported: plm_mesh), meshes = their own triangles (copyPmeshToStlFile), solids = wr_stl ->
  sld_to_stl (Parasolid PK_TOPOL_render_facet). Blanked solids skipped (SOLID_ID sel +0x04).
- [ ] Fixture solids: Parasolid's facetting (sld_to_stl) is not portable - ours keeps the display's facets (amber note per solid). Surfaces of
  a kind other than NURBS / trimmed-on-NURBS: make_surf_polygons for them is NOT PORTED (plm_mesh) - display facets, counted in the note.
- [ ] Simulator Options window (options.baml): General (moves before / after, collision tolerance, check against fixture / workpiece,
  engine, interpolation step, adaptive quality, auto start) and Graphics. Decodable (baml + resx), not ported.
- [x] Rapid / Total Time in the Simulator's Move List (SIM-TIME2, video-c2Yh-c): GetFeedRate = mwCNCMove +0x30 = RapidFeedrate(op) for rapids
  (simulator.md 15.6). Left: an axis stored as an archive leaves them blank.
- [x] The Simulator's three-state boxes Tool / Stock / Initial Stock (SIM-VIS1, video-c2Yh-d): on / translucent / off with their alphas; Initial
  Stock drawn (Goldenrod). Workpiece: three-state but greyed (IsWorkpieceSet: the workpiece entities MachSim sends are NOT DECODED).
- [x] Workpiece (SIM-WP1, video-c2Yh-f; simulator.md 8 "The Workpiece"): the Verify session's AddWorkpiece decoded (BVNet slot 122
  FUN_1801efb40) and ported (vf_wp_build): box live, drawn, the Compare target.
- [ ] Workpiece in a turning session (FUN_18017cd30's spindle split) and the dump mode's STL (+0x4f0): not ported.
- [x] Blanked part solids hidden in the main view (round 5, video-c2Yh-e): draw_ent's UnBlanking gate (drawent.c l.52-54); draw, highlight,
  picks, hidden-point test. Left: Blank / Unblank of solids themselves (cui_delhome.c blank_type has no solid).
- [ ] Move List categories "Move Info / Toolpath Info / Verbose" (PropertyGrid categories in the video) - ours is a flat table.

## 2026-12-18: video-7V3VMkKbsn8 - chamfer / deburring tutorial (Mastercam 2020, inch; formats/chamfer_video_compare.md; branch video-7V3VMkKbsn8, NOT merged)
- [x] External corner break radius (0x1468) did nothing whenever the contour offset port ran: ctoff_port now breaks the chain entities first
  (two ccomp_pock_from_ctour offsets, FUN_180051990 l.56099-56113). Scene rt_cbrk_out (outside cut, b 3: corners R8). c09b6db2.
- [x] 2D chamfer page 2996: the tool picture 1793 (FUN_180156db0: 0x6546 / 0x6548 / 0x6547). c09b6db2.
- [x] BUG (ours): Verify refused ops whose tool number is >= 256 ("its tool has no usable definition"; cui_verify.c vf_tl[256] by tool
  number; cam_cli vsim had the same table and skipped those tools). Now a sorted table by tool number (vf_tl_at) / by tool index in
  cam_cli. Misc scenes verify_t319 / verify_t319_as_t1: T319 from the shared inch library verifies, 0.41 in3 removed as with T1.
  Audited: Backplot, the stock model and the lathe Verify keep no table by tool number (the renumber dialog's [256] tables are by tool
  index, F.tools holds at most 256 tools).
- [x] Solid chaining pick order: psHit +0x28 = |edge point - the ray's start at 10000 m in front of the view| sorted ascending
  (ps_select decomp/mcgeomsld_snap.c l.144-145 / 291-297 / 365-371, sld_select l.1838-1873); ours sorted by the view depth only, so
  the two edges of a 45 degree chamfer seen in the isometric view tied and the upper one won by its index. cui_snap.c SHit.key / kback
  (From back: the start behind the view). Chain scenes sc_chamfer_lower_edge / sc_chamfer_upper_edge.
- [x] get_chain_depth_op (mccore 0x18089eb70, decomp/mccore_chain_depth_op.c): after the chaining of Contour / Facing / Pocket / Slot /
  2D HST / Blend an ABSOLUTE depth becomes the chain's Z and an absolute top of stock is raised to calc_top_of_stock (no stock: the
  chain's Z). Ours kept the record's absolute depth: cui_ops.c hf_gcdo. Op scene gcdo_abs_depth. (2020's "-0.02 Absolute" = its
  defaults op has an absolute depth; 2017's inch defaults op has 0 incremental - version.)
- [x] Chain Manager: Rechain all and Reverse chain on solid chains work as in the video (the op dirty, regenerated from the other end).
- [x] (video-7V3-b) Toolpaths dirty after a NEW solid op (the tutorial's chamfer at 1:31): the new op is added by FUN_180262b50 ->
  FUN_180267170 (decomp/sld_regen/regen_rename.c l.1102-1222) at FUN_180268fd0's index - before the trailing toolpath ops (SldToolPOp,
  one per solid chain) when config 8000 sldAddBeforeToolp is set (default 1, mcgeomsld .data 0x1803baa63; the user's config: y) - and
  every active toolpath op after it is regenerated (FUN_18028f030 -> list_op_check_ent): every op using that solid goes dirty, the ops on
  other solids do not. cui_dirty.c dirty_after_new_sld_op (bodies made here, from feats_commit) / cui_pedit.c pe_new_regen (part solids).
  Solid scenes newfeat_dirty_8000y / _8000n. Open: a part solid's new op is still appended after its toolpath ops in the saved history
  (FUN_180267170's insert + FUN_1802654e0's renumbering of the later ops' records NOT PORTED); no test part with a stored SldToolPOp
  whose solid rebuilds here (buckle-v8 solids 7 / 11: the replayed XT does not read back).
- [x] (video-7V3-b) Chain Manager Start point (20) on a wire chain: move_chain_start's mover CChainStPt (mccoreres 1072) decoded and
  ported (formats/chain_manager.md 3.1 "20 Start point"; cui_chainmgr.c, Qt chainmgrdlg.cpp ChainStPtDlg; op scenes csp_closed /
  csp_open / csp_open_dyn / csp_solid_grey). Solid chains: the item is greyed (kind-2 item); a solid loop's Start point
  (sld_move_loop_start) NOT PORTED. Open: Move dynamic measures the parameter in XY (as the Chaining dialog's Dynamic), a chain's
  kind-0x1a first record (MIN = 1) does not exist here, AfxSuspendWindow shown as a disabled dialog.
- [ ] Not tried: Backplot stepping (6:23).
- Checks round 2: postreg 0/16, chamfer_formula ALL PASS, sess_post 0/10, save_reopen 0/52, verify_test / lathe_verify_test / stockmodel
  / stockmodel_ui OK, op / chain / misc / solid / wf / planes only baseline differences after blessing the get_chain_depth_op top-of-stock
  changes (chamfer_video_compare.md "Checks (round 2)").
- Differs by version (no action): Optimize cutter comp in control unchecked in 2020 (the 2017 inch defaults op has it on); the 2020
  chamfer page's Top / Bottom offset radios (2017: Tip offset); the corner fields greyed for 2D chamfer on master - fixed on int-m66
  (ctour-off-stock 9c3e4167); this branch cherry-picks cleanly onto int-m66.
- Checks (c09b6db2): postreg 0/16 (master tree and int-m66 + c09b6db2), chamfer_formula_test ALL PASS (both), contour_off_stock_test
  ALL PASS (int-m66 + c09b6db2), sess_post 0/10, save_reopen 0/52, op 8/1196: area_tool_recalc .nc / .txt (as rg_m69) and six 2D chamfer
  dialog dumps (dlg_comp_off, gen_chamfer, rt_comp_chamfer{,_opt,_wear}, rt_taper_chamfer: only the new "pic 1793" line, re-blessed);
  new scene rt_cbrk_out blessed (BLESS=name).


## 2026-12-17: tool-edit-fix - Edit tool from an op's Tool page, Regen Solid on part solids (branch tool-edit-fix, NOT merged)
- [x] Edit tool... (menu 1247) / Tool Manager Edit tool: dialog 10293 when more than one op uses the tool (AssemblyChangedProcessor FUN_180a449c0),
  the op dialog refreshed after the edit (SetSelectedTool / GetToolProperty: the stale diameter). opdlg_port_audit.md 18.8. Test tool_edit_test.
- [x] Solids manager: Regen Solid / Regen All Solids enabled as Mastercam's menu on part solids; Regen Solid replays the stored history
  (pe_regen_solid). solid_history.md 4.
- [x] TE-1 (keep ours) and SR-1 (Regen All as Mastercam: only marked solids) answered 2026-12-17, user_decisions.md.
- [ ] NOT PORTED: the needs-regen mark on a part solid's op when its geometry changes; Solid.regen set here is not saved.
- [ ] NOT DECODED: FUN_180a44f90's slot 0x200 branch; ACP with no machine group; the new assembly's D / H offsets (slot 1 add).

## 2026-12-16: Probing (branches prb-op, prb-stmt, prb-ui, prb-post; NOT merged into master)
- Done on the branches: new Probe op (MCAMUI_PROBE_NEW=1), statements + moves + conditions + validation (prb-stmt), Probing dialog + Select probe (prb-ui),
  stage-1 posting + Probing Post Tool (MCAMUI_PROBE_POST=1). prb-ui already holds prb-op and prb-post; prb-stmt is being merged into it, with the Condition
  Builder, the Update / Goto lists and the error marks. Then: regress3 on a test tree, bless lface_new / lface_edits / lface_project / tree_regen_planes
  (plane names in the op rows), merge into master. Gap list: probe_video_compare.md.
- Open: Tool Setting and Custom Macro statements; Probe database Import / Advanced; macro file wizard; the NC name of a part's first Probe op (InitFileName);
  material / plane / group names in the saved toolpath of a part made here; op record field +0xe4; comment_fx insert modes 1005-1056; Update naming a Plane after load.
- Needs Windows Mastercam 2017: stage-1 NC of Examples 1 and 2 (checklist 15), a new Probe op (17), whether the Post Tool takes our stage-1 NC,
  whether it opens our saved parts.
- New ops of every type go in at the red arrow in Mastercam; ours do so only for Probe. Separate task (changes many goldens).

## 2026-12-15: Thread / Helix / Slot / Circle Mill and saved toolpaths (committed 2026-12-16, branch master)
- New ops of Thread Mill, Facing, Circle Mill, Helix Bore and Slot Mill are saved with their toolpath. Thread, Helix, Slot and Circle checked against
  mcmill.dll (thread_dll_oracle.py, hs_dll_oracle.py; oracle_results.md); Facing against the stored parts.
- Open: Helix Bore's finish modes 0x12c0 / 0x12c1 and "control" compensation; a Helix finish pass with no roughing before it is not saved; Circle Mill's
  transitions (0x1338) and its linearised roughing helix are not varied by the oracle.
- HST Spiral / Radial: mchmm.dll runs them now (a harness error, hst_linker.md 37.2); first comparison 37.4: the passes agree, our links are SAFE ones.
- Next (user: "after that move to the others"): port the Spiral / Radial links (Radial = Raster's linker + the ring; Spiral's pass joining FUN_18037dc90); Pencil offset passes; Area Mill / Horizontal Area leftovers; clean up this file.

## 2026-12-13: int m60 - acbar (AutoCursor bar) merged (rg_m60)
- Merged into master through int-m60 after rg_m60: every suite / oracle / fileop line equal to rg_m59 (3D oracles identical, 410 fileop
  files identical); acbar_test all passed, vid_input_test all PASS. User decisions ACB-1..ACB-3 (user_decisions.md).
- Start Hole: ops-2d's 15 sh_* op goldens were never blessed (MISSING in rg_m59 / rg_m60); outputs reviewed and byte-identical in both
  runs - blessed (96979a87).

## 2026-12-13: acbar - the AutoCursor bar decoded and ported (branch acbar, not merged; formats/ui.md "AutoCursor bar")
- DONE: CAutoCursorBar decoded (decomp/acbar/, git-ignored): layout / texts, X / Y / Z fields with tracking (update_AC_point), locks
  (sticky by the button, soft by Tab / Enter / Fast Point; get_AC_point constrains the click; soft locks released after a pick), typed
  coordinates with Enter / Tab walking the fields and the point taken when all three are locked, the last fast point (ctor 0,0,0, then
  every pick), the override drop-down and power keys (one shot): Origin, Arc Center, Endpoint, Midpoint, Point, Quadrant ported; Fast
  Point and Config buttons. Port: core_ui cui_acbar.c, viewer-qt acbar.cpp, test tools/tests/acbar_test.sh (12 cases; fails when the
  lock is broken: checked).
- FIXED: CFastData's ctor sets "FastPoint Default" and "Use Power Keys" to 1 (was taken as .bss 0): Fast Point mode now defaults on,
  362 "Enable power keys" live. vid_input_test fp_space now expects mode 1.
- Suites (master 67c3144f vs acbar): wf 1/577 vs 1/577 (bbox_cyl_pushpull), misc 0/188 vs 0/188, chain 0/130 vs 0/130, op 17/1105 vs
  17/1105 (area_tool_recalc + 15 sh_* scenes with no golden, on both), ui_text_check (wf misc chain op) 35 vs 35, same lines. No goldens
  blessed.
- OPEN (user): where the bar sits (ours: floating at the view's top-right, shown only while a point is asked for; Mastercam's place is
  the saved BCGP layout, NOT DECODED); the Fast Point / power keys default change (decoded, affects keys typed in the view during point
  entry: digits / X / Y / Z open Fast Point, O C E I M P Q G are overrides); Shift+X / Y / Z (FUN_1800f32b0's Shift branch has no
  decoded caller); whether decomp/acbar should be committed (decomp/ is git-ignored).
- NOT PORTED: Intersection, Midpoint 2 pts, Along, Nearest, Relative, Tangent, Perpendicular overrides; the override lock (_Lock
  variants); splines / surfaces / solid edges in the overrides; field colours; the combo drop list; Help; "?" / selection cues in the
  fields; other C-planes / origins.

## 2026-12-12: int m59 - the last unmerged branches merged (ops-2d, stock-leave, leftovers, mf-picks, hst-linker3d; rg_m59)
- Merged into master through int-m59 (regress3 + the m58 extra tests + the branches' new oracles): ops-2d (island facing, Start Hole,
  ...), stock-leave (SL-1 / SL-2 and the stock-to-leave ports), leftovers (LT-1, HST page pictures, ps_oracle), mf-picks, hst-linker3d
  (HST Spiral / Radial linker: UNVERIFIED - no DLL / NCI check yet, hst_linker.md 37; user 2026-12-12: merge with the note kept).
- Code conflict resolved: master's FBM mcam_tpgroup_add_named (unique name, FUN_1801134e0) and ops-2d's Start Hole group (name as given,
  under a machine or toolpath group) - one tpgroup_add_impl with UNIQ, Start Hole's entry point = mcam_tpgroup_add_under. ops_delete_now
  drops the Transform source references as op_delete_db does.
- rg_m59 vs rg_m58: 3D oracles identical; wf 1/577, srf 0, chain 0, cad 3 (old). Every other diff traced to a branch and blessed (100
  files): SL-1 / SL-2 depths (incl. the 3 user-accepted X9 Face ops 1 mm deeper: BRACKET4 op 8, bracket4-dashed op 8, buckle-v8 op 41 -
  the only fileop changes), HST page pictures + the LT-1 save note, Island facing group live, Radial linker points, stale hst_pic_*
  defaults. Old failures left: area_tool_recalc, dfl_backup_reset, ex_save / ex_save_edit, gp_newop_seq, mgs_arrowtop_x9, bbox_cyl_pushpull.
  New tests: hst_isf 600/600 same, hst_ofs 300/300, hst_vfy 300/300, start_hole identical, pencil (link fixed: am_troch; failed on
  master too) OK, hst2d_levels 20/20 (island scenes: Linking Depth -10 for SL-2).
- drill-feed: already in master since a9140d6f (via hybrid-fbm; blessed with DRILL-1 in 6e500251) - the "HELD" note below is history.
- Dropped (user 2026-12-12): branch readable-saveops (713fcfe9, mcam_saveops.c readability refactor 1250 commits behind).
  OPEN, low priority: redo that refactor on current master as a pure extraction (object code identical, save_identity.sh).
- Still parked (user 2026-12-12: keep): srough (WIP, not buildable), wip-levels-ad5b822.

## 2026-12-12: vid-input - tutorial video bs5zE-IUq14 input findings (branch vid-input; formats/ui.md "Fast Point, panel access keys, key order", wireframe.md Rectangle)
- DONE: Fast Point (Space opens CFastPointDlg 1588 at the view's top-left; with "Default to Fast Point mode" 357 - now live - digits / - / . /
  X / Y / Z open it; parse_pnt ported: "x,y[,z]", letters X / Y / Z, the last point as default); panel access keys without Alt
  (ProcessAccessKey: W -> Width ...); Rectangle: negative Width / Height kept (-1e38 .. 1e38), made at once with a negative locked size,
  the rubber band dashed in colour 15 / 8 with the status "Width = ..; Height = ..", the prompt after the first corner = 5840 / 5845;
  Offset (entity): live preview, a distance change after the pick rebuilds it.
- DONE (2nd pass): the calculator (EvalToDouble = MCEval / UIEval + VBScript; ui.md "The calculator") in Fast Point and the panels'
  EvaluatorBox; CFastPointDlg OnInitDialog / DDV_MaxChars 40; the managed access-key rules (ProcessAccessKey (char)VK + WPF
  AccessKeyManager: Ctrl / Shift ignored, F-keys / pad keys reach letters); Offset's preview group / result marks.
- DONE (3rd pass, no guesses): the selection cue hotkeys decoded (mccore SelectionCueProcessor map: X Y Z R D L S O T P W H Q B);
  m_pIsMetric = mccore IsMetric (the system units flag) = mcam_is_metric; LookUpNumberLetterDrill decoded far enough (1-2 digit / one
  letter Drill tool names - #Pi never a drill); the VBScript stand-in cut to what Microsoft's VBScript reference states (ui.md "The
  calculator": negation above ^ so -2^2 = 4, \ / Mod on whole operands only, a second \ / Mod, unary +, E-form numbers, division by
  zero refused); Roll's commit no longer recolours to the main colour (FUN_18002c8a0, wf goldens roll_* may move); Offset Chains checked:
  built in the main colour, committed as built (no change).
- Final suites 2026-12-12 (master 6e500251 baseline vs vid-input 16bc0974, both with the screenshots/PARTS link): wf 1/558 vs 1/558
  (bbox_cyl_pushpull on both), chain 0/130 vs 0/130, misc 0/188 vs 0/188, op 2/1074 vs 3/1074 (area_tool_recalc .txt / .nc on
  both; dfl_backup_reset only in the branch run, which ran alongside the baseline run - alone it passes 2 of 2; cause not checked).
  vid_input_test.sh 19/19. No golden moved.
- int_m43 / rg_m58 "vid_input_test fails": not a code interaction - run_int_m58.sh passes an OUTDIR as $1, which the script took
  as the app path, so no case ran (the log was written 3 ms after the folder). Fixed: an executable argument = the app, any other =
  the output folder. Merged vid-levels + vid-solids + vid-wire + vid-inch into vid-input (code = int_m43 8fe66ad0): vid_input_test
  19/19 with an OUTDIR; wf 33/577, misc 9/188 = rg_m58's counts, all from the units work (3-decimal panels, inch grid 0.25 / 25),
  none from vid-input.
- NOT DECODED / OPEN: the AutoCursor bar (CAutoCursorBar: X / Y / Z fields and their locks, power-key overrides through
  GraphicsOverlayManager +0x120 / FUN_1800ecc80, the initial last point); drill sizes in expressions (the tool library read: NOT
  PORTED); VBScript beyond the cited rules (the rounding of \ / Mod operands, the E form, error messages); EvaluatorBox HasSyntaxError
  look (ours: old value back + note); the selection cue pick itself (ProcessSelcueMode) from a panel box; the original's mark after
  Offset Cancel (UndoTransTerminate's sel-bit undo); the result mark 8 of the Offset Chains / Roll previews; Cancel keeps the live
  rectangle in 2017 (decoded, unchanged - the video's Cancel is Mastercam 2020).

## 2026-12-12: vid-levels - tutorial bs5zE-IUq14 17:48-19:02 (Levels manager, Change Levels, right-click menu, Fit, empty Toolpaths tree)
- DONE: Levels manager in CSelLevel manager mode (formats/level_picker.md "Level Manager"): rows by the Display filter (main level
  always), solids counted, main level icon + yellow row, Number = main level (typing makes / selects it), Name renames the level, Display
  radios + range live. Toolpaths tree empty while no machine group exists (Design product, core_ui mg_none). Right-click menu items show
  their command images (FUN_1801c9660). Change Levels' script OK (chlevelok / setallok) closes the dialog (selrun_dlg).
- CHECKED, no change: Change Levels has no Name / Level set in 2017 (template 516); Fit's margin is 1.05 (GetFitExtents
  FUN_180320770, mastercam_fit2.c 674-675); the right-click menu opens at the click point - away from it only under the offscreen
  platform's default 800 x 600 screen (checked with an offscreen configfile screen of 1920 x 1200).
- DONE (2nd pass): Dynamic Rotation decoded and ported (formats/ui.md dynrot_*: FUN_1801d0b30(view, 8) -> gview_proc("D") ->
  FUN_1801ac500, decomp/mastercam_dynrot2.c); Boolean tool bodies: decomp confirms they are left out of the count (sld_solid_is_tool
  sets ent +0x70 |= 4, the bit FUN_18047c640 skips; formats/level_picker.md) - the part's tool solids now too (Solid.tool); textcheck
  scene tc_levels_mgr (the Levels tab with a named main level, Used-or-named and Range).
- REPORTED, no change: the Name column truncates "WIREFRAME" in the 1400 x 900 test window: FUN_180247e90's widths (u = width / 40,
  Name = width - 32u) are 2017's, kept. Level count 27 vs the video's 29: one is a tutorial-build miss (13:50-14:08 the video breaks the
  rectangle's bottom line at the notch corners, deletes the middle piece and draws a new one = 3 entities; our build kept the whole line
  and drew line 58 over it = 2); the second one not identified from the frames (the wireframe at 13:46 matches ours piece by piece).
- 2nd-pass final suites (260b80bc vs the same master baseline, mirror with the PARTS link): wf 1/558 (same), misc 1/188 (same),
  cad 3 failed (same 3), ui_text_check wf cad misc textcheck: 76 new vs the baseline's 75 - the one more is the reported WIREFRAME
  truncation of the new tc_levels_mgr scene (need 80, have 74 px; the decoded widths kept). No golden moved. vid_levels_check.sh 16
  checks 0 failed; dynrot_step broken on purpose: 1 failed (the rotation check).
- OPEN: Level set field, manager check boxes / toolbar / menus; the "Fit in isometric did not fit at first" report (see the
  final report of the branch).
- Final suites (530027e3 + the reverts, vs a master 6c5c5a6f baseline, both run from a copy of tools/tests with the same binary layout):
  wf 1/558 (same: bbox_cyl_pushpull), misc 1/188 (same: bp_test2_dlg), cad 3 failed (same 3), ui_text_check wf/cad/misc/textcheck: the
  same problem set as the baseline (45 and 75 lines, identical). No golden moved. New check tools/tests/vid_levels_check.sh 0 failed;
  broken on purpose (solids not counted, mg_none off, the dialog not hidden): 3 failed. Fit-in-isometric "did not fit at first": not
  reproduced (OnViewIsometric + OnScreenFit on the tutorial part fits with the 1.05 margin).

## 2026-12-12: vid-solids - the TITAN 1M tutorial's solid findings (branch vid-solids; formats/solid_history.md 4, solid_chamfer.md 2e)
- Re-test: Rectangle -> Extrude -> Break Two Pieces on a chain line -> Circle -> Extrude Cut works on master (the re-chain at regeneration).
- DONE: a broken chain under a solid op that cannot be re-chained (a chain line deleted): a new op no longer replays the history
  (feats_commit, the new op on the current bodies; undo / redo give the bodies back); Regen: the replay stops at the solid's first failed op,
  sld 288 + 255 boxes (207 on a project read), a failed first op leaves the solid listed without a body, a later one puts back the body as it was
  before the regen (FUN_1802677f0 / FUN_18026b6b0). Chamfer panel title sld 912 / 913 / 914; the chamfer messages' texts (317 / 319 / 321 / 344 / 299).
- OPEN: OCCT cannot build a chamfer whose distance reaches the radius of a round the edge chain runs over (the tutorial's 0.01 on R0.01): the
  344 box now names the cause; a build is NOT DONE (no OCCT option found). sld 317 / 319 / 321 not mapped from OCCT (as before).
- DONE (2nd pass): bbox Block / Cylinder, Solids > Simple, Delete of a solid made here, Model Prep's take-over: no replay, snapshot undo
  (From Surfaces / Thicken make part solids: never replayed). Solids manager: Stop Op bar (end / rollback position), failed overlay 139,
  not-editable images past the bar. Save refuses a no-body solid with a message; export / pick / chain / stock skip it (BODY_GONE).
  Undo of a solid op decoded (solid_history.md 4): whole entity records back + sld_regen_solid(eptr, 0) (no replay when clean).
- OPEN: how Mastercam's undo brings back the McOpsFile / Parasolid body (no hook found; ours: snapshot); moving the Stop Op bar of a solid made
  here; Regen from a rolled-back position (we replay all); the bbox's lines and its Block are two undo steps (as before, not checked vs Mastercam);
  writing a solid with ops and no body (refused).
- 2nd-pass final suites (e09feecf, vs the same master 6c5c5a6f baseline): solid 12/482 (ex_save, ex_save_edit .mcamui as the base + 10 MISSING
  vid_* goldens, new scenes, not blessed), wf 1/558 (bbox_cyl_pushpull, output identical to the base's), op 2/1074 (area_tool_recalc, as the base).
  No golden moved.
- Final suites (28569502 + rollback fix, vs a master 6c5c5a6f baseline run first): solid 10/480 (base 2/472: ex_save, ex_save_edit
  .mcamui - the same; + 8 MISSING goldens vid_*, new scenes, not blessed), wf 1/558 (base 1/558, bbox_cyl_pushpull, the same),
  op 2/1074 (base 2/1074, area_tool_recalc .nc / .txt, the same). No golden moved.

## 2026-12-12: vid-wire - wireframe fixes from the tutorial rebuild (branch vid-wire; formats/wireframe.md "Video rebuild fixes")
- DONE: Line Endpoints Tangent (arc-point, point-arc, two arcs, angle locked, angle + length candidates, live rebuild FUN_180190d10);
  Divide hits / record keeping (FUN_18004e810, FUN_18004d690, FUN_18004d0b0); Offset Contour panel per dialog 6460 + Join.
- DONE (2nd pass): Slot (FUN_1800204c0 + FUN_18001fe00); deliberate-break red checks (Tangent / Divide margin / Join: all scenes red);
  click-level scene ltan_click_arc; Multi-line after a tangent line decoded (no continuation).
- DONE (3rd pass): AutoCursor defaults per CFastData (Tangent / Perpendicular / Nearest / Angle off, step 15); Alt / Ctrl at the
  click for the Tangent pick; FUN_18004d690 single-hit both confirmed by disassembly; Slot's JoinEptrs branch; Multi-line tangent stays live.
- TODO: the Alt / Ctrl click rule in the generic geo_click path (all get_event commands); tangent to splines (tang_ent_* spline
  branches); rubber band 0x20's AutoHighlight over a second arc (rb.c); a cw arc's Divide pieces keep the ccw GE direction (as before).


## 2026-12-12: vid-inch (units, UNITS-1; formats/units.md 10-12)
- DONE (2nd pass): the mccad statics of Line Bisect / Perpendicular / Normal, Arc Tangent, Fillet / Chamfer Entities and Chains, Curve
  Flowline, Point Small Arcs traced to their commands and converted (cui_geo.c GEO_RV; units.md 12). Left: the surface primitives'
  FUN_18001cb70 block, FUN_1802d5a10 / FUN_1802085b0 / FUN_180124300 / create_letters / hatch spacing / notes (no command mapped here),
  mccadutil FUN_1800bb0d0 / FUN_1800d5e80 and mcgeomsld FUN_180298b70 (callers FUN_1800ae940 / FUN_1800cd160 / FUN_180293bf0 not
  identified); the analyze commands (FUN_18008b2b0 / FUN_18009dd90) are not ported.
- DONE (2nd pass): the Start / Exit page's start-up Configuration combo writes Startup-Units (mccore FUN_1801ad0c0 -> FUN_1801c6ed0,
  units.md 10); our coupling to Current: removed. Open: FUN_180170520's put-back branch (dlg+8 == 0) read as Cancel is a guess; UserCfg
  (the chosen file itself) is not kept - only matters once user-named configuration files exist here.
## 2026-12-12: vid-input - tutorial video bs5zE-IUq14 input findings (branch vid-input; formats/ui.md "Fast Point, panel access keys, key order", wireframe.md Rectangle)
- DONE: Fast Point (Space opens CFastPointDlg 1588 at the view's top-left; with "Default to Fast Point mode" 357 - now live - digits / - / . /
  X / Y / Z open it; parse_pnt ported: "x,y[,z]", letters X / Y / Z, the last point as default); panel access keys without Alt
  (ProcessAccessKey: W -> Width ...); Rectangle: negative Width / Height kept (-1e38 .. 1e38), made at once with a negative locked size,
  the rubber band dashed in colour 15 / 8 with the status "Width = ..; Height = ..", the prompt after the first corner = 5840 / 5845;
  Offset (entity): live preview, a distance change after the pick rebuilds it.
- DONE (2nd pass): the calculator (EvalToDouble = MCEval / UIEval + VBScript; ui.md "The calculator") in Fast Point and the panels'
  EvaluatorBox; CFastPointDlg OnInitDialog / DDV_MaxChars 40; the managed access-key rules (ProcessAccessKey (char)VK + WPF
  AccessKeyManager: Ctrl / Shift ignored, F-keys / pad keys reach letters); Offset's preview group / result marks.
- DONE (3rd pass, no guesses): the selection cue hotkeys decoded (mccore SelectionCueProcessor map: X Y Z R D L S O T P W H Q B);
  m_pIsMetric = mccore IsMetric (the system units flag) = mcam_is_metric; LookUpNumberLetterDrill decoded far enough (1-2 digit / one
  letter Drill tool names - #Pi never a drill); the VBScript stand-in cut to what Microsoft's VBScript reference states (ui.md "The
  calculator": negation above ^ so -2^2 = 4, \ / Mod on whole operands only, a second \ / Mod, unary +, E-form numbers, division by
  zero refused); Roll's commit no longer recolours to the main colour (FUN_18002c8a0, wf goldens roll_* may move); Offset Chains checked:
  built in the main colour, committed as built (no change).
- Final suites 2026-12-12 (master 6e500251 baseline vs vid-input 16bc0974, both with the screenshots/PARTS link): wf 1/558 vs 1/558
  (bbox_cyl_pushpull on both), chain 0/130 vs 0/130, misc 0/188 vs 0/188, op 2/1074 vs 3/1074 (area_tool_recalc .txt / .nc on
  both; dfl_backup_reset only in the branch run, which ran alongside the baseline run - alone it passes 2 of 2; cause not checked).
  vid_input_test.sh 19/19. No golden moved.
- NOT DECODED / OPEN: the AutoCursor bar (CAutoCursorBar: X / Y / Z fields and their locks, power-key overrides through
  GraphicsOverlayManager +0x120 / FUN_1800ecc80, the initial last point); drill sizes in expressions (the tool library read: NOT
  PORTED); VBScript beyond the cited rules (the rounding of \ / Mod operands, the E form, error messages); EvaluatorBox HasSyntaxError
  look (ours: old value back + note); the selection cue pick itself (ProcessSelcueMode) from a panel box; the original's mark after
  Offset Cancel (UndoTransTerminate's sel-bit undo); the result mark 8 of the Offset Chains / Roll previews; Cancel keeps the live
  rectangle in 2017 (decoded, unchanged - the video's Cancel is Mastercam 2020).

## 2026-12-11: chain-follow - Fillet / Chamfer / Trim on chained geometry (branch chain-follow; formats/chaining.md "Re-chaining at regeneration")
- DONE: chain_regen_op (op chains re-chained from their first entity at regeneration when the entities no longer meet) and McChainOp's
  re-chain for the solid features (cam2d.c cam_chain_regen / cam_chain_regen_solid). Mastercam's edit itself does not change any chain.
- DONE (2nd pass, 2026-12-12; chaining.md "Re-chaining at regeneration" 4): the branch loop's second add_chain (decoded: only its own
  entities used - ported); what the new chain keeps (name / role / number; Dynamic start / end, partial and sync / density marks dropped -
  decoded, ported; the old Dynamic refusal is gone); lathe ops' chain_regen_op (Finish / Rough / Groove, stored and new: the lathe trim
  FUN_180229180 ported, the "chain dropped" case refused with a message); op +0xa8 decoded (the Extrude's thin-wall flag; writer keeps 0,
  thin-wall saves stay refused); Undo after a step that made entities -> validate_toolpath (chain entries on the dead entities dropped,
  op dirty: cui_dirty.c tp_cleanup_after_undo).
- OPEN: +0xa8 for a closed thin-wall chain (pt_in_ctour side test of FUN_180097650's point) not ported - refused when a re-chain needs
  it; the header name FUN_180229180 writes for a lathe re-chain (ours keeps the old one); the header +0xa3 2D joint test (not carried by
  Chain; 0 in all corpus headers); the solid-chain (+0x10 / 0x10000) records' path; kind 7 point-node slots (no Chain field: none here).
- 2nd-pass final suites (8125350f, vs the same baseline dir): op 8/1074, wf 1/558, misc 0/188, solid 3/472. New against the 1st pass:
  MISSING rt_chain_follow_fillet_undo (.nc, .txt: new scene, not blessed); menu_undo.txt (after Undo of the Rectangle the Contour / Pocket
  on it show DIRTY: the ported validate_toolpath - op +0x94 = 1 when the TP records on the undone entities die; golden not blessed);
  dfl_backup_reset.txt (Break Through enabled after Reload from defaults: FLAKY - the same binary passed it once and failed it once;
  passed on the merge commit's code in its only run; cause not checked). 396/396 corpus chains unchanged. Undo check broken on purpose
  (cleanup disabled): the arc stays in the chain (dead) and the op is refused "uses deleted geometry" - red as expected.
- Final suites vs a master baseline (4c3f6536): op 4/1073 (base 2/1071), wf 1/558 (same), misc 0/188 (same), solid 3/472 (base 2/471). The only new lines are MISSING goldens rt_chain_follow_fillet (.nc, .txt) and ex_chain_follow_fillet (.txt): not blessed. 396/396 corpus chains unchanged (cam_cli chainregen).
## 2026-12-11: drill-feed (merged: in master since a9140d6f, approved as DRILL-1 2026-12-12)
- A Drill op's hole moves go at the op's feed (record 0x378), not its plunge rate (0x380). Mastercam's writers bnci_wr_81 / bnci_wr_100 (mccore,
  core_wr.c l.1640-1705 / l.831) take the point's own feed (TP +0x150) or the op's, the same for every cycle; plunge is never read. New ops too: the
  drill feed was min(tool feed, tool plunge), now the tool's feed (as saved to the part all along, record 0x378).
- tools/tests/drill_feed_oracle.py, every stored Drill op of 1466 sample / user parts (23 ops): before 8 equal 9 different, after 17 equal 0 different
  (1 refused: a tool plane; 5 without a stored NCI). Only drill, peck and tap cycles occur in those parts: the others rest on the decompile.
- The 9: user's parts buckle-v10 / v11 / v12 op 16 and test-cube-10mm op 2 F600 -> F299.97, tramming-rod op 3 F150 -> F100; training BLOCK (2017 and X9)
  op 4 F10 -> F25 (FASTER), op 6 (tap) F26.74 -> F25.
- Goldens: 38 op-suite files move (not blessed), only the plunge value of a new Drill op (T12: 397.9 -> 1000, the tool's); no posted program moves. misc: none.

## 2026-12-11: fillet-xform (branch)
- Fillet preview on a long history: history cache + worker thread (formats/solid_fillet.md, last section).
- Transform: stored ops regenerate, opcode 4 no longer Face; NEXT: the dialog (mcmillres 605-614) + a new op record, Mirror (TransformBnciLineByToolplane
  with a reflection), From plane, Method Coordinate, Create new operations (formats/transform_toolpath.md 8).
- Stock Model: View Stock Model with our Verify engine (formats/stock_model.md 8); NEXT: the dialog 25600 / 25601 (MapToDlg l.374948), other stock shapes.
## 2026-12-11: hybrid-fbm (branch hybrid-fbm)
- DONE: FBM Drill's hole detection, equal to Mastercam's DLL on 311 of 327 sample solids, the other 16 refused (fbm_probe_stock_plan.md 1.4).
- DONE: FBM Drill's tool choice and arcs -> drill ops -> depths; both equal to mcmill.dll under the peloader (fbm_probe_stock_plan.md 1.8). Not in the app.
- DONE: FBM Drill's spot drilling, chamfers at the top, coaxial holes, counterbores, equal to mcmill.dll; the spot clearance rod, equal to mcgeomsld.dll
  (1.8). Not in the app.
- DONE (cam_cli only): FBM Drill's parent op, children, tools, association records and history op written, reopened, children regenerated (fbm_probe_stock_plan.md
  1.10). Not checked against a Mastercam file.
- **FOUND, not changed (plain Drill ops, all branches): a stored Drill op regenerated here drills at its PLUNGE rate (record 0x380), not its feed (0x378).**
  Mastercam's own stored toolpath drills at the feed: buckle-v10 op 16 posts F300 as stored, F600 regenerated; test-cube-10mm op 2 F300 / F600;
  tramming-rod op 3 F100 / F150. cam2d.c gen_drill + cam_fileop.c params_from_record. Needs the user's yes (it changes NC output). FBM children use the feed.
- DONE (cam_cli only): the FBM Drill parent and children save clean with their NCI and the whole part posts; FIXED a child saved with another child's tool (1.11).
- QUESTION FBM-T: new FBM Drill tools keep the library's number as in Mastercam, so two may both be T1; our post refuses the program then (ours, safety).
- DONE: FBM Drill's parent regenerated (cam_cli fbm-regen and the app's Regenerate; old children out, parent in place, new children), a new op as a tree op in
  the app (test step fbmnew only); fbm_regen_test.sh, fbm_app_test.sh (fbm_probe_stock_plan.md 1.12).
- DONE (2026-12-11, fbm_probe_stock_plan.md 1.14): FBM Drill regeneration - the history op rewritten (sld_detect_drill_end_edit), a changed solid matched
  (FUN_1800c2a50 / FUN_1800c6400; fbm_match.c = mcmill.dll on 2500 pairs). NOT PORTED / refused: a moved hole (FUN_1800c6400's record rewrite), reverse planes,
  edited hole data (arc +0xdc), ops after the history op (the rolled-back body), the clean-op read path (sld_detect_read_drill_tpOp + sld_detect_drill_verify).
- DONE (0e2678c6): the children right after the parent (FUN_180117310) and the "FBM Drill" toolpath group (FUN_180113010), fbm_group_test.sh.
- DONE (2026-12-11, 41c8c263): record +0x158 = the edit count (mccore FUN_1800b7230 via edit_operation after FBM_DrillDialog): a new op counts 1, so a
  regeneration keeps its group (fbm_group_test.sh 0/3). The new group's parent (the root: MoveInsertItem + GetSelectedGroup) and the children's order
  (DetectSpawnedOperationIDs' insertion order) decoded: ours already did that (1.14).
- DONE (69eba6ee): FUN_1800c48d0's transform branch (Plane::CalcXmatrix) against Mastercam.dll under the peloader, fbm_match_moved_oracle.sh 2688 moved / 0 diff.
- DONE (2026-12-11): OkayToRunFbm (machine type mill 1 / router 3, else the registry "FBM\Allow Drill in lathe" Enable + product bit 0x20 = false here):
  ported, refused with a message (1.15). The dialog's check group boxes grey their buddies (UIGroupbox::SetBuddyCtl, 1.15).
- DONE (2026-12-11, fbm_probe_stock_plan.md 1.16): the .mcamui project keeps FBM Drill ops made here (FBMOP.. lines + the parent's XFOP line + the
  group's MGTPGF journal line; read back, nothing regenerated; a bad one is said and its children stay plain); tools/tests/fbm_project_test.sh.
- DONE (2026-12-11, fbm_probe_stock_plan.md 1.17): the app's post of a NEW FBM Drill op in its session = cam_cli post of its export = the reopened part's
  (was G81 F1000 / F531 on test-cube-10mm and a "G0 Z25." after the last G80): the session posted the children from their moves (plunge feed), the export
  from the NCI section the save writes (bnci_drill: the op's feed op +0x310). core_ui post_ops now posts FBM children from that section (nciw_view; the save's
  capture writes FBM children's records). tools/tests/sess_post_test.sh 0/6 (red 3/3 with the fix off). Side effect: the session now refuses, as cam_cli does,
  FBM tools sharing a number (BRACKET4) - before, the session posted them with no tool change between two different tools.
- DONE SP-1 (user decision 2026-12-12, fbm_probe_stock_plan.md 1.19; commits 41d9abc3, 76dd17df): a Drill / Auto Drill op made / edited here is posted
  in its session from the NCI section the save writes (bnci_drill: op feed, no bare "G0" after the last G80), as FBM children; the post of moves drops a
  zero-length line / rapid as ct_lin_mill does (the Transform source / any Contour made here posted "F3060." then "Y75." where the export has "Y75. F3060.");
  the save's note names a regenerated stored Transform as a Transform. tools/tests/sess_post_test.sh 0 of 10 (drill / autodrill / contour / xform counted).
- TODO (found 2026-12-11, not changed): a Transform's export saves the Transform op without NCI (dirty: cam_cli refuses until regenerated). Start Hole:
  the gallery item is off (no op to check; CAM_DRILL ops it would make take the drill route).
- NOT PORTED (decoded 1.16): the Edit path's arc list (+0x9c50 = the open-time regeneration of the stored op, FUN_1800d3640 -> FUN_1800d3ca0) and the
  OK writing those ops with the new record + the op dirty; ours still regenerates at once with the new record. Needs op +0x88 / dlg +0x32c0 / +0x43e8
  and a dry-run regeneration that leaves F alone.
- TODO FBM planes: SearchPlanePtr(M) / (M, P) tests decoded (1.16: named planes in PlaneID order, plane +0x120 == 0, matrix / origin IsEqual(.., 0.0));
  IsEqual decoded (1.18: mastercam.dll's own export; |d| < the points' tolerance, 2e-07 from the P3D ctors; Matrix33 + flag +0xc8). Next = who
  SetTol's a plane's matrix (5 callers, 1.18), plane +0x120, PlaneID +0x28 / +0x2c of our planes, then AssignViewNoToArc + the bottom chamfer's plane.
- TODO FBM dialog open (1.18): the open-time conditions decoded (record +0xf0 entries / 635 Automatic initial hole detection / wizard / edit count);
  NOT PORTED: the detection at open of a new op with 635 checked, the dry-run regeneration of an edited parent (+0x9c50) and the OK writing it dirty.
- NOT PORTED: the clean regeneration path (sld_detect_read_drill_tpOp; not reachable: our regenerations are dirty); the dialog's OK on unchanged settings
  (Mastercam compares its loaded arc list with the stored records; what fills it is not decoded: ours does nothing and says so, 1.15).
- TODO FBM: bottom chamfers + other planes decoded 1.14: next = mccore SearchPlanePtr's predicates FUN_1803f8570 / FUN_1803f6ee0 / FUN_1803f8520 /
  FUN_1803f6a00, then ReverseView / AssignViewNoToArc / the plane-dependent generation; the two-sided clash flag for the bottom chamfer tool.
- DONE: the FBM Drill dialog and command in the app (gallery item Mill toolpaths > FBM Drill enabled): solid pick before the sheet, the pages / stores / enable
  rules of 1.13, Detect, OK -> new op / an edited parent regenerated; fbm_dlg_test.sh 3 / 3 parts (fbm_probe_stock_plan.md 1.15). Still greyed there: the sort
  dialog, first unused level, 4th axis (FUN_1800c2830), the plane list, Hole Mapping, Circmill / Helix pages, tool picks, Clearance... / Retract..., Features buttons.
- (FBM-D1 settled 2026-12-11 by the decode above: no question left.)
- NOT DONE: FBM Drill's other planes / bottom chamfers (decoded part: 1.14), a moved hole on regeneration (FUN_1800c6400 rewrite),
  deep drilling (order: 1.12, 1.7);
  FBM Mill; HST Hybrid (hst_project_hybrid.md 2.6). All three stay greyed.
- FBM Drill: plain Drill ops without the parent op 0x88 = NO (deviates, not approved). Parent save + history op 0x1b decoded (1.5), the history op's writer
  checked against mcgeomsld.dll (tools/tests/fbm_sldop_oracle.sh); tool choice read (1.6); handoff order in 1.7. Hybrid stays refused.
- op_compare scene dfl_backup_reset is not deterministic (Break Through greyed or not in the dialog tree; 1 of 4 reruns of one binary differs); cause not checked.
- WANTED from the user: a part saved by Mastercam with one FBM Drill op (none in our corpus). XT translator: "unmapped entity types" refuses 8 sample solids.
## 2026-12-11: ops-2d - the greyed Mill 2D gallery items (branch ops-2d from 4f1367d6, merged int m59; formats/ops_2d_misc.md, formats/hst2d_taper.md)
- Done: Manual Entry (opcode 17), Point (opcode 19), 2D HST tapered walls for Dynamic Mill / Dynamic Contour (UNVERIFIED: no stored op has them).
- Done 2026-12-11 (branch ops-2d): spindle limit in the Mastercam post (S50 M3; mp_engine.md), Manual Entry / Point NCI saved, Dynamic Mill island depths.
- Done 2026-12-11 (branch ops-2d): a new tapping op's tap pitch in the NCI (post.md "Tap pitch"; both posts refuse a tap without one); a drill point's own depth
  (TP +0xe0) drills, its other own values refuse the edit (point_depth_test.sh).
- QUESTION TP-1: a left hand tap made with the tool wizard keeps a positive spindle speed. Both posts now refuse it. LIBRARY: mill_inch.tooldb's '7/8-14 TAPRH' has
  pitch 1/13.
- Auto Drill: ported (2026-12-11, ops_2d_misc.md 3.2; lists checked against mcmill.dll, the operations not checked against a Mastercam part). Open: arc views / 5 axis / sort by plane, the sheet's Home / Ref / Rotary / Planes / Misc buttons. Done 2026-12-11 (3.4): AutoDril.prm, Mastercam's finish list, dialog 184 for Tip comp, the closest-tool picker run from the DLL.
- Start Hole: ported 2026-12-11 (ops_2d_misc.md 3.5 walk with a DLL oracle, 3.6 the app). Open: ops / arcs in a plane other than Top (views table, sort by plane
  FUN_180015db0), To batch, the dialog comment's start value (which command last wrote cur_op), AutoDril.prm 0x1520 (holes as point entities, FindDbPoint
  FUN_18000f430: refused), the group drawn as a sub-group with one machine group; not checked against a Mastercam run. DONE 2026-12-11 (3.7): the arcs' delete
  (decoded: +0x3a / ent_is_assoc), arcs not blanked, +0x3a / +0x40 / +0x44 saved, DatabaseRemove's delete of +0x3a arcs with an op's purge, Select... library.
- 2D HST island facing (hst2d_taper.md): FUN_1801b33b0's arguments, FUN_1801ac310, FUN_1802b1c10, FUN_1801aef70 and the per-top runs read (the facing run = a Dynamic rest run, material from FUN_1801ad280's ext branch over this region's work items; verify_2d_operation_ext dumped). Still refused. 2026-12-11: FUN_1801b33b0 ported (rm_hst_face_strips, hst_isf_oracle.sh 300/300 vs mcmill.dll; Mastercam never returns with keep = 1 and a second region right of the first: must be refused), FUN_1802a3e20 read (a plain copy, no skip), FUN_1801ac310 decoded (sign rule; not ported). 2026-12-11 later (afa18e06): FUN_1801ac310 (rm_hst_face_tops_offset) and FUN_1801ac7e0 ApplyWallStock (rm_hst_wall_stock) ported, hst_ofs_oracle.sh 600/600 x 2 seeds vs mcmill.dll + mcce.dll (Mastercam keeps only the first top when |v| <= 1e-12); the production wall offsets (mcce_wall_region / mcce_grow_islands) match the DLL's orientation / order (300/300 x 2); McceBnd <-> RmB bridge (rm_of_mcce / rm_to_mcce). Next (hst2d_taper.md last section): verify_2d_operation_ext on our McceRec with an oracle, FUN_1801ad280's ext branch (pbmap_to_pbmap_bnds_ext to dump), the per-top runs in gen_dynamic_mcce (refusing FUN_1801b33b0's -2 hang / -3 crash), then a facing scene in hst2d_levels_test.sh. 2026-12-11 step 4: verify_2d_operation_ext ported (rm_verify_ops_ext; hst_vfy_oracle.sh vs mccore.dll under peloader --vfy: 300/300 x 2 seeds within 1e-9, mutation 200/300 red), FUN_1801ad280's ext branch (rm_hst_face_rest; pbmap_to_pbmap_bnds_ext was already ported = rm_map_trace), the per-top runs (cam2d_dyn.c hst_isf_level): **Dynamic Mill island facing generates** (UNVERIFIED: no Mastercam NCI), measured by hst2d_levels_test.sh isf / isfs. Still refused: Area / Peel facing, facing with taper / From outside (this[0x389] NOT DECODED) / containment / rest material / several wall-offset regions / an empty rest (work-item slot +0xa0 NOT DECODED). Next: a Mastercam NCI with island facing (oracle recipe), slot +0xa0, this[0x389].
- Start Hole / Auto Drill planes (ops_2d_misc.md 3.8): FUN_180015db0 read - sort by plane is no reorder in Mastercam 2017; Start Hole's any-op-in-another-plane refusal lifted. Checked 2026-12-11 on the mixed-plane corpus part and a Top / Front pair (3.8): no change. Open: the arcs' views table, Auto Drill arc views (fd305), group by plane (fd302 = 2), To batch.
- TODO: 2D HST island facing (hst2d_taper.md), check surfaces on the classic 3D ops (mcmsurf FUN_180290fb0 + about 40 uses of DAT_1805034a1), Manual Entry's
  Edit buttons, Point's Edit Point group.
- TODO (mp post): a home position of an op on a view that is not 1..8 (3 corpus parts refused; in views 1..5 op +0x578 = the view's matrix in every stored op, so world_to_view
  may be that matrix - guess); several machine groups; a mapped axis combination (CComponentGroup::MaxToolSpindleRPM @1800a14a0; no part).
- QUESTION PT-1: Point has no clearance / retract moves (as Mastercam): the first rapid goes straight to the first point.
- Transform: dialog, new op, translate / rotate, posting DONE (formats/transform_toolpath.md 10); NEXT: Mirror (fk_a300.c), From plane, several tool planes per
  source (FUN_1801422b0: a Pocket is refused), Create new operations.
- Transform 2026-12-11: Pocket source, Mirror, From plane, Copy source DONE (formats/transform_toolpath.md 11; `tools/tests/xform_nc_test.sh`; unchecked
  against Mastercam). NEXT: Assign new work offset (the iteration's base: run +0xd0, FUN_180147c60; and the post reading the 1016's offset), Create new
  operations (FUN_1801464b0 -> FUN_18011dcf0), Disable posting (source op +0xe8), Mirror of a YZ arc / by Tool plane, several sections per source.
- Transform 2026-12-11 (fillet-xform): Disable posting (source op +0xe8 POSTING OFF, honoured by the post) and Assign new work offset By instance (G5x per
  copy) DONE (formats/transform_toolpath.md 12; `tools/tests/xform_post_test.sh`). NEXT: Create new operations = mccore FUN_18011dcf0: DECODED 2026-12-11 (transform_toolpath.md 14,
  decomp/xformop/f_create.c), NOT PORTED - needs FUN_180122170 (the entity copy) and the other callees listed there; By toolplane DONE 2026-12-11 (the planes
  list ctx +0x57e0, transform_toolpath.md 15); Match existing offsets (mode 3: BuildWorkOffsetMap from the part's planes + GetMatchingWorkOffset, both ported
  for the MP post in mp/nci_ascii.c - reuse them); Assign new + Method Tool plane at the post; the post's -1 work offset; the Toolpaths manager's posting
  toggle (op +0xe8 back to 0) DONE 2026-12-11 (transform_toolpath.md 13, `tools/tests/post_toggle_test.sh`). Final suite 2026-12-11 (<scratch>): op 100/1022, misc 5/188, stockplanes 32/211 differ - the same lists as fx_final_1816; ui_text_check the same 36; xform_nc / xform_post / post_toggle / xform_wo_plane PASS; rt_pocket_spl_roughproj's message is now mccoreres 3964. QUESTION: rt_pocket_spl_roughproj (ROUGHPROJNCI's Pocket has +0x150 set) now posts nothing - bless? Stock Model / Transform dialogs: UI-4 font, bitmap buttons, ShowWindow rules DONE (ui_text_check clean).
- Transform 2026-12-11 (fillet-xform, 2nd pass): the two guesses of FUN_1801470f0's planes list removed by decoding (ctx +0x8a10 = param_3 +0x18; the
  Matrix33 +0xc8 bytes compared, an invalid tool plane matrix refused; GetPlanePtrByID(0) = no plane) and the call site corrected (d300 / a300, not
  CreateBnci); Match existing offsets (mode 3) DONE with the session's planes (transform_toolpath.md 16, `tools/tests/xform_wo_match_test.sh`).
  Post of Assign new + Method Tool plane: posted when every copy keeps Top at the world origin, else still refused (mcpost FUN_18003add0 / MP
  setmap NOT DECODED; transform_toolpath.md 12). Create new operations: FUN_180122170 + the regeneration route (RegenSelected -> bnci_regenerate per new
  op) decoded, NOT PORTED (transform_toolpath.md 14). Final suite 2026-12-11 (<scratch>): op 101/1022 (fx_final_2's list
  + dfl_backup_reset, which matches its golden on two reruns: flaky), misc 5/188 and stockplanes 32/211 the same lists; xform_nc / xform_post /
  post_toggle / xform_wo_plane / xform_wo_match PASS; xformop_test records equal 40348 / 40352.
- Transform QUESTION: Mirror of a source with compensation in Control: Mastercam's page (Reverse order greyed on for an NCI source) keeps G41, which would cut
  the wrong side; refused here. Keep refusing, or turn it as a real mirror needs?
- Stock Model 2026-12-11: editing / regenerating a stored op, hollow cylinder DONE (formats/stock_model.md 9; `tools/tests/stockmodel_ui_test.sh`).
- Transform QUESTION: Rotate by Tool plane posts plane-local coordinates on LinuxCNC (copies on top of the source): stored ops only warn - refuse too?
- Stock Model: dialog, new op, cylinder / solid / STL / planes DONE (formats/stock_model.md 9); NEXT: editing a stored op, solid / STL reference into .mcam.
- A failed fillet says which edge chain OpenCASCADE failed on (cause in OCCT itself: not known).

## 2026-12-10: solid-mesh - shaded part solids meshed through OCCT (user: "on 3D corners at some angles the mesh looks twisted"; branch solid-mesh, merged into master 2026-12-10 after regress3 m49b)
- Cause: viewer/xt_mesh.c ear-clipped a partial cylinder (a vertical corner fillet) in (R theta, h) with no interior points - long fan
  triangles whose chords cut inside the surface, normals twisting across each one; other face types were not drawn at all.
- Now scene.c mesh_solids -> occt_mesh_xt_display (occt_mesh.cpp): XT -> OCCT (xt_occt) -> BRepMesh (0.02 mm / 0.001 inch, 0.25 rad),
  surface normals per node, faces in xt_faces order (solid_face_ranges / sldtoolp face numbers unchanged). xt_mesh only for a face the
  translator leaves out (spliced in) or a solid it refuses; MCAM_XT_MESH=1 forces the old mesher, MCAM_MESH_TIME=1 prints the time.
  Meshes are cached by the XT's bytes (mesh_solids re-meshes all solids after every solid edit).
- Load time: the translator fits every INTERSECTION curve (~50 ms each; RASTER.mcx-9's 357 took 20 s against 0.01 s for xt_mesh), so a
  body with more than 100 of them stays on xt_mesh (MCAM_XT_OCCT_ALL=1 translates it anyway). TODO: mesh those in the background or
  speed up xt_occt icurve_build, then drop the limit (RASTER / HORIZONTAL show only 237 of 491 faces with xt_mesh).
- OURS: Mastercam's own display faceting (Parasolid's) is NOT DECODED; if it is ever ported (TMP.STL / FUN_1800587c0, see the
  bbox_cyl_pushpull note below), it replaces this.
- BUG (found 2026-12-10, m49b): sld_pick_part_face (cui_sldchain.c pick mode 4) can return a face other than the one its hit point
  lies on: TUTORIAL 3.mcam view 1, lnfacechk probe 4 -> face 6 with the hit point on face 4's surface (0.000000) and 0.091 from face 6's;
  the old xt_mesh picks do the same (probe 2 -> 6, probe 3 -> 1). Not caused by solid-mesh; lnorm_facepick re-blessed with it. Find why
  the hit point and the face index disagree (depth test vs pick triangles?).

## 2026-12-10: Area Mill to 100% (user) - linking status per family in formats/linking_status.md (keep its numbers current)
- area-link agent: chain ends at the node radius (shared code) + tie rule, start vertex, entry-helix refusals, role-5 entry chains.
- area-core agent: Core Roughing linker 0x1461, EnableTrimToBoundaries, ToolFlatRadius. Then the trochoidal mode (msurf-troch).
- core-3 (2026-12-11, area_mill.md 11.91-11.96): closed-piece entries, wall stock, entry / re-entry helix, small-piece ramp, silhouette, offsets refusal
  DONE. LEFT: a ramp on an open piece (FUN_180175c10, refused); grazing trim excursions of a few um (c4 + 1 mm stock, 11.94); several machining chains,
  entry / open chains, containment, MinProfileDiameter (refused); DLL cases for FUN_1801ae890 and kind 5 onto a closed piece; the layers' height setter.
## TOP PRIORITY (user, 2026-12-10): stock to leave for every toolpath op (branch stock-leave, merged int m59; formats/stock_to_leave.md)
- [x] Inventory per op (stock_to_leave.md 1-5).
- [x] Facing floor stock: set_depths' global for opcode 0x66 is never written (= 0) - no longer added (cam_fileop.c, mcam_saveops.c). Question SL-1 (X9 added it).
- [x] 3D HST Raster / Spiral / Radial / Scallop / Project: negative stock below the corner radius (FUN_18006e7cc mode 1) refused as the other styles.
- [x] Horizontal Area XY < Z: the near-flat triangle raise (FUN_180258310) on the default drive mesh too; horiz_test.sh link list fixed.
- [x] The +0x38 flag that clears a negative ToolThickness (mk l.87584-87594, FUN_18007a988) = hstJobIdDat +0x38 = 0 for every mcmsurf job: classic Pencil op 39 now takes a negative stock.
- [ ] 3D HST mode 1 / classic Pencil below the corner radius: FUN_1800f1860 decoded (tmpmmlu header +0x60 / +0x10, stock_to_leave.md 4); the drive is then mcmsurf's machine model tmpmm5.emm, built by run_mctutl_offset = runIFKernelOffset (interfacial IFOffset mesh offset, NOT DECODED; stock_to_leave.md 4) - refused until IFOffset is decoded (a project of its own).
- [x] Record offsets 0x13c0 / 0x13c8 / 0x12a0 = TP+0x318 / +0x320 / +0x220 decoded (mccore FUN_180923f60).
- [x] SL-1 answered (2017 kept); SL-2: the Linking page Depth = record 0x1a0 (cui_opdlg.c lk_dep_shift).
- [ ] 3D HST mode 2 (stock = -tool radius, ball tools): + 1e-5 in / 0.001 mm on both (decoded, not ported).
- [x] Waterline XY > Z with the Voronoi offset: ToolShaftRadius = UnAdjusted + XY - Z (stock_to_leave.md 6.3).
- [x] HST Pencil unequal XY / Z and bull tools (pencil.md 8): the grown bull, the exact bull drop (ours, as the ball's); flat tools still refused.
- [ ] Area Mill 0x2e0 in PackageSomething, and the 2D HST island depths / tapered walls that go through the same ComputeOffsetsAtDepth / FUN_1801ac7e0 (area-link agent); Peel / Dynamic Contour finish refusals (stock_to_leave.md 6).

## NEXT (user, 2026-12-07): Modify Feature > Create body / Remove and create body
## NEXT (user, 2026-12-07 / 2026-12-09): Modify Feature - every option and pick (Create body / Remove and create body DONE, merged int-m42)
User asked to work on these next (log seen: "Modify feature: NOT PORTED: Create body (PK_FACE_make_solid_bodies - its heal / output
lists NOT DECODED)" after picking solid 0 face 3 in Model Prep > Modify Feature with the default Operation 0 Create body).
- Decode + port Operation 0 Create body: FUN_1800ff070 (sld 838; PK_FACE_make_solid_bodies options 0x46a3, retry 0x46a1 -> new
  import-style solids, original untouched; failure sld 840 / caption 839). Open: the heal option and the output-list layout.
  **DONE (branch mf-remove-create, 784fe055, not merged; model_prep.md 9.2.2): one output list, heal 0x46a3; it fell out of option 2's
  decode and is ported with it (the feature bodies only, the original untouched).**
- Decode + port Operation 2 Remove and create body: FUN_1800ff720 (sld 841; PK_FACE_remove_to_solid_bodies; failure sld 843 / caption
  842; success new solids + FUN_1801ec0a0). **DONE (branch mf-remove-create, 784fe055, not merged; model_prep.md 9.2.1 / 9.2.3; PENDING
  MF-1..MF-4 in user_decisions.md). The existing scene mp_modfeat (its option-0 step) changes and needs a re-bless.**
  **2026-12-07 follow-up (user answers MF-1..MF-4): MF-1 decoded (model_prep.md 9.2.4: list A extra pieces = new solids, port ready;
  OCCT cannot heal a split -> MF-6 PENDING; which piece stays -> MF-5 PENDING), MF-4 refusal added (9.2.5), mp_modfeat re-blessed.**
- Both are MP-12 in model_prep.md 8.3 (now NOT PORTED messages). Kernel is OpenCASCADE (occt-kernel): map the Parasolid calls' results,
  check against Mastercam-saved parts where the same operation was done, if any exist in the sample sets.
- Also listed by the user: the "No faces selected" message on Apply without faces (check it matches Mastercam's behaviour for 53617).
  **DONE (branch mf-picks, 2026-12-09): FUN_1800ff360 returns silently on an empty list - no message now (model_prep.md 9.2.6).**
- 2026-12-09 (user: "get the Modify Feature function all implemented"; branch mf-picks): Ctrl-click same-radius holes (FUN_1801ec900),
  the other-body message sld 836, the set toggle (FUN_1801ebdc0) - DONE (model_prep.md 9.2.6; scenes mp_modfeat_ctrl / mp_modfeat_body).
  Double-click feature pick: decoded + ported with the MF-7 (a) stand-ins (9.2.7; scenes mp_modfeat_dbl / _dbl_boss / _dbl_slot).
  Left: the history-tree op pick (FUN_1801ec010: the faces carrying the picked operation's colour tag - needs an op pick in the Solids
  manager while Model Prep runs).

## 2026-12-10: leftovers - HST page pictures, tool archive, prb_edit chains (branch leftovers from master b9a9a5f8, merged int m59)
- DONE: 2D HST page pictures (video item 4.11): pages 2784 / 3205 / 3299 / 2826 / 2833 (hst2d_dialog_states.md 8; scenes hst_pic_*).
- Decoded, not ported: TlCoolant's 21 i32, TlAssemblyItem(), the model blob, TlToolMill v10's 16 dropped bytes (part_tools.md 3.8 / 10.4).
- QUESTION LT-1: port the library -> part assembly into the .mcam archive (an ISCAR tool keeps its manufacturer)? It means toollib.c
  keeping every TlAssemblyItem / TlTool / TlToolMill / TlHolder / TlOpParams / TlCoolant column, plus Mastercam's Up-button chain
  (Clone, ValidateCoolant, ResetIDs, FUN_180a965a0 numbering / offsets) and dropping the TL_ID record for that tool. Not a deviation,
  a large port: approve the scope.
- SLD-LOOP-1 (answered: build the harness, no stand-in): tools/peloader/ps_oracle.c (c3a41dbe, formats/solid_ps_oracle.md 5; LIC-1: the kernel
  asked no licence query). PK_EDGE_ask_faces face[0] = the first fin's face = the XT EDGE.halfedge loop's face on 1201 / 1201 edges of the
  probing part's 4 bodies. NOT ported: no Mastercam decode or document states the rule (the harness only checks), and op 1's stored
  loop-input edge (+8 = -69.456, -2.866, 0) matches no edge centre of any body, so op 1 names no edge we can find yet.
  Op 6 (edge pick, no replay) - what is missing: the solid (id 324) is SOLIDXMT / ops version 0x18; our history reader and replay need
  >= 0x19 (sld_names.cpp). The 0x18 layouts of the op records are NOT DECODED: tools/sld_hist.py runs 2-6 bytes short on every one of
  its 30 ops (Extrude + 29 Extrude Cut; e.g. Extrude 995 bytes), i.e. the < 0x19 branches of SldExtrudeOp::Read / McChainOp::Read
  (mcgeomsld) beyond the u32 SOLID_ID eptr; then the 30-op OCCT replay itself.
- Icon pack rebuilt 2026-12-10 (~/.config/mcamui/icons.pack from ~/mastercam-re/files): only the 8 new _BMPK_ images added, no image
  changed; misc suite 5/175 = master rg_m47's 5 (no mdef_* change, nothing blessed).
- Full op suite after the picture fix (2026-12-10): 92/1013 = rg_m47's 91 + dfl_backup_reset (the flaky Break Through item above: it failed
  in the full run and in 1 of 4 runs alone, passed 3 of 4 - not caused by the pictures as far as seen; still open).

## 2026-12-09: hst-ui - 2D HST dialog states vs the videos (branch hst-ui from hst-dialogs, not merged; formats/hst2d_dialog_states.md)
- DONE: tree disabled images per page (IsPageDisabled +0x3e8 of each HST2D page class), Peel 2784 615 / 3198 / 3199 handlers, Remove
  buttons live at count 0, Dynamic Contour 3418 live, the ShowWindow lists of 25602 / 3205 / 2833, 2833 1290 items (mccore
  CCutterCompComboBox::InitMill), ToolPageBase::Recalc case 0x86 on a tool pick, Recalculate values 5782 hidden (HSTRecalculateValues 1).
- DONE too: Break Through's tree state for every op (HSTBreakThruPage 0x180150dd0 per opcode); the Trochoidal check's evidence
  chain (dialog_states 1).
- Flaky 2026-12-09 (hst-finish full op run, not reproduced in regress3 m46 / m47): dfl_backup_reset showed the Contour tree's Break
  Through enabled instead of "(disabled)" only after the scenes before it (passes alone 3/3) - check the 0x180150dd0 port for state
  carried over from a previous dialog (cam_bt_offset / pending op).
- Open: the other 1290 combos' tsv rows (InitMill now decoded) and their disabled items (machine SupportsCtrlComp ...); whether the dialog
  runs GetToolProperty (-> Recalc) at open for a new op; rec 0x12c8's meaning for opcode 0x86 (RecalcOffsetTol writes it); page
  pictures (video item 4.11) DONE 2026-12-10 on leftovers (hst2d_dialog_states.md 8; open there: when 2784's InitPage runs again, 379's
  2215 / 2217 pictures, icon packs built before it lack the _BMPK_ files of 0x6403 / 0x6478-0x6483); tool diameter 3561 edit (read-only here: UpdateDbTool NOT DECODED).

## 2026-12-07: bp-test2 - the user's test2.mcamui Backplot cases (branch bp-test2 from master 59f8885a, not merged; formats/backplot.md 15)
- DONE: the Contour toolpath not drawn after Backplot closes (Top / Isometric, Fit ignoring it). Cause: scene.c drew and fitted only the
  Toolpaths Manager's anchor op (`sel`) whenever ops were selected - with ops 1 + 2 selected only op 1 (the drill) showed, before
  Backplot too. Mastercam's display does not follow the selection (COpMgrTree ctor @180373890 +0x7598 = 0, DisplayOperationBnci
  @18038ff50, LoadOperations @18037d500; Backplot restores repaint_toolpath + repaint_graphics at the end, backplot.md 1.1). Now every
  op is drawn and fitted (TP_OP_FILTERED: only mcamui's show:sim playback filters). Also settles the 2026-11-18 "to check" item
  (buckle-v12 with all ops selected drew ops 1-5 only).
- Rapids in Backplot: drawn whenever "Display rapid moves" (flag 4) is on (test2: 152 rapid segments incl. X -49.99) - not reproduced;
  flag 4 is off by default (FUN_66d80400). DONE: the toggles now carry over to the next Backplot of the session (GeometryModel ctor /
  dtor FUN_66d805c0 / FUN_66d80730, backplot.md 4.2); across runs: DONE (BPT2-1 answered 2026-12-07) - backplot.conf in our config
  folder, scene bp_test2_persist; op_compare.sh / post_identity.sh do not link the user's backplot.conf into their config copies.
- DONE: 14000 collapsed / expanded layout (body = client = window - caption - WS_THICKFRAME frame, width 154 DU = 231 px, collapsed
  panes hidden, OK / Help 54 x 29 at the bottom right; 16002 hidden per its template style). BPT2-2 answered 2026-12-07 (accepted): the
  sizing frame uses the Windows Vista+ 96 dpi metrics (4 + 4 px per side).
- Scenes (misc): bp_test2_close (tpshown before / during / after Backplot, Fit, Isometric), bp_test2_rapids (flag 4 and its carry-over),
  bp_test2_dlg (bpdlg geometry collapsed / expanded / bph:640); part tools/tests/data/bp_test2.mcamui. New test steps: `tpshown`
  (scene_tp_dump), `bpdlg` now prints body / OK / Help / tabs geometry; misc pick keeps `tpshown` / `bpdlg` lines.
- Suites vs rg_m40 (scratchpad bp-test2/rg): op 91/904 identical (every normalised file equal), misc 5/174 (= rg_m40's 5/171 + the 3 new
  scenes passing; every other file equal), stockplanes 22/205 identical (every file equal), ui_text_check 36 (new_1.txt identical).

## 2026-12-06: mx-pipeline - Multiaxis Curve: FUN_180045ff0's pipeline for the no-surface case (MC-1 (a); branch mx-pipeline from master 8818b3f3, not merged; formats/mx_curve5ax.md 9 / 10; MC-4 answered (b))
- DONE (5af4e1e6): tools/peloader `--c5full`: mcmultiax.dll's FUN_180054440 + FUN_180045ff0 run end to end on the TO POINT spline
  (no surfaces, so no gouge pass), FUN_180045ff0's input and every wr_five_axis record printed. 230 records, same codes / feeds as stored.
- DONE (71b2d0ee): viewer/mx_curve5ax_pipe.c `mx_c5_pipe` (test-only, like mx_curve5ax_pts.c): FUN_180045e20 records, FUN_180019720
  duplicates, FUN_1800377f0 / FUN_180037c80 (param_4 = 1) axis point, FUN_180040b70 old-style links (clearance / retract / feed plane,
  kinds 0x4000 / 0x8000, plunge feed). Checked: tools/tests/mx_curve5ax_test.sh "pipe": port = DLL bit for bit on TO POINT 2017 and 6
  op-field variants (also TO POINT X9 and 5 more variants by hand); op +0x141 = 0 refused. Every other setting refused with the field.
- TO POINT end to end vs stored (2017 op 1 = X9 op 1): 230 / 230 records, code + feed equal 230; kinds 2 differ (0x4000 / 0x8000 vs 0);
  clearance records 0.1 apart (2017 code 4.0, stored 4.1); cut tips max 0.0369 from point 7 (drive spline). Not at tolerance, so the
  refusal stays (MC-3) and the gallery item stays greyed (MC-2). PENDING MC-4 (user_decisions.md).
- DONE (MC-4 answered (b), MC-3 superseded for the decoded case): viewer/mx_curve5ax_regen.c - Regenerate of a stored Curve op inside the
  decoded branch (To point, no surfaces, one chain, inch, 2017 / X9, mx_c5_points + mx_c5_pipe accept it) rewrites the op's g 11 records
  in its NCI section (as Probe's: mcam_op_set_nci, nci_regen); app Regenerate (cui_dirty.c probe 3) and cam_cli fileop (--recs / --nci /
  --post / --mcam). Everything else refused with the reason. Gallery item still greyed (MC-2); post refuses the op (M-3), stored or not.
- Corpus: REGENERATED 2 / 42 (CURVE 5 AXIS TOOL AXIS CONTROL TO POINT .mcam op 1 and .mcx-9 op 1), 40 refused. vs stored: 230 / 230,
  10 bit-exact, code + feed equal, kinds 2 (0x4000 / 0x8000), link coordinates max 0.0738 (clearance 4.0 vs 4.1), cut max 0.0369 from cut
  point 7. App Regenerate + export = cam_cli --mcam byte for byte; reopen codec 230 / 230, nci_save_check clean.
- Suites vs rg_m36 after a9dcd01e (scratchpad mxpipe/rg): op 91/889, misc 5/163, tool 80/226 - same failing sets; mx_curve5ax OK (2
  regenerated); mx_rotary4 / mx_display logs identical; ui_text_check 36, new_1.txt identical; oracles3d.txt identical. The Curve ops in
  those suites (misc mx_bp_* / op suite: CURVE 5 AXIS CURVE TYPE 3D CURVES, tool axis Surface) are refused as before, output unchanged.
- Suites vs rg_m36 (scratchpad mxpipe/rg): op 91/889, misc 5/163, tool 80/226 - same failing sets; mx_curve5ax / mx_rotary4 /
  mx_display OK (rotary / display logs identical); ui_text_check 36, new_1.txt identical; regress3 3D oracles (oracles3d.txt) identical.
- Left (formats/mx_curve5ax.md 9.5): op +0x141 = 0 retract branch; FUN_180009020 new-style links (op +0x888); closed lead
  FUN_1800404b0 (op +0x14a8); safety zone / reference points; gouge passes (surfaces, op +0x136c); FUN_1800439f0 / FUN_180043f40 /
  FUN_180044710; the second output list (op +0x1374); 4-axis / 3-axis output; comp-to-tip shift (op +0x11d1 = 0); multi-pass; the chain
  Mastercam had for TO POINT (FUN_180048430 chains_from_db).
## 2026-12-06: test1-fixes - the user's test1.mcamui as problem cases: detected and reported (branch test1-fixes from master 4db2afeb, not merged; formats/x9_contour_flow_compare.md "T1"; T1-1..T1-3 answered)
- DONE: "Cutter compensation not successful" (mcmillres 2388) also when every pass fails (was "no usable chains", no box), on every
  path: new op OK, edited op OK + Regenerate / Regenerate dirty (dirty-edit path showed none), reopened project; once per pass at the
  first depth when FUN_18005b340 computes one depth (l.1530-1539; was once per depth). Op scenes t1_ccomp_new / _sld / _edit.
- DONE (ours): project ops with references not found in the part are kept (dirty, not computed, lines saved back) - were deleted from the project (one "Open" box with a count, no names, the op lost at the next save).
- DONE: the 2388 boxes on the Edit Common Parameters / Paste / Tool Manager (Renumber) regenerations and the preview (cui_ops.c gen_report; the preview reports once, its OK commit does not repeat it).
- TODO: solid-chained contour 188 moves before save, 190 after reopen (G line precision?).
- TODO: some engine errors ARE Mastercam strings (e.g. 2367 "Warning - not all boundaries are closed...", Facing 0xa5a, "The current top of
  stock or depth values are invalid", mcmsurfres 241) and now come in our "apprenticeCAM: ... was not generated" box; showing them as
  Mastercam's own box needs a per-error "decoded" mark set by the engines (CamOp). 34 op scenes re-blessed for the new box only.
- DONE T1-2: our box "apprenticeCAM: ..." for regeneration failures with no decoded message (all regeneration paths). DONE T1-3: our box at
  project open listing the ops with references not found. T1-1: no drill warning (as Mastercam). TODO: decode mccoreres 2912 / 5064's callers (not in mccore by FindImm).
## 2026-12-06: ccomp-audit - cutter compensation audited everywhere (branch ccomp-audit from master 4db2afeb, not merged; formats/cutter_comp_audit.md)
- DONE: the matrix op x item (types, side, NCI codes, leads, failure, post) against decoded Mastercam 2017 and the corpus' stored NCI
  (1388 part files scanned: 12 ops with codes, all Wear / left).
- DONE (WRONG, decoded fix): Contour wrote 140 (G40) at the end of every pass where "Exit on last depth cut only" (0x970) keeps the
  pass in compensation (FUN_180056be0 param_11, mcmill.dll 0x18005d0d4..): pass_cc_tag + Move.stopcc (the 1004 stays), nci_write /
  cam_filter / cam_smooth carry it. With Control on LinuxCNC the old G40 sat on the last cut move: a gouge of one radius per pass.
- DONE (WRONG, decoded fix): the post wrote G41 / G42 D on every code; the pst's sccomp is modal (pccdia, cc_pos$; MP run on BLOCK.mcam's
  NCI): nc_post.c Post.ccpos. No existing NC changes (no user op has codes; MCAM_CUTTER_COMP off by default).
- DONE (WRONG, fix): "Enter / Exit on first / last depth cut only" (0x928 / 0x970, + 0x992 / 0x993) were ignored on a Contour made in
  the dialog until the part was reopened (record edits not mirrored into lead_xflags): cui_opdlg.c pf_put mirrors them.
- NEW check: tools/tests/ccomp_nci_oracle.py 12 / 12 (master 8 / 12); op scene ct_cc_lastdepth.
- Suites vs rg_m37 (2026-12-06, scratchpad ccomp/rg): op 91/893 (rg_m37 91/891 + ct_cc_lastdepth's 2 files, failing set identical),
  misc 5/171, tool 80/226 - failing sets identical; lathe axis / cutoff / face / groove_new / groove / misc / point / thread / tool
  all OK; fileop 205 / 205 outputs identical; ui_text_check 36 (new_1.txt identical); regress3 ORACLES_ONLY oracles3d.txt
  byte-identical; ccomp_nci_oracle 12 / 12; nciw_oracle on the 4 Handbook comp parts: 342 / 478 records,
  the 1004 records 18 / 18 equal.
- post_identity.sh master 4db2afeb vs this branch (every env switch incl. MCAM_CUTTER_COMP=1, fileop regen, GUI): 10105 / 10105 runs,
  8774 / 8774 files identical - no NC change on the user's parts or the corpus.
- ANSWERED 2026-12-06 (all recommendations): CC-1 DONE - Circle Mill codes ported behind MCAM_CUTTER_COMP=1 (cam2d_ops.c cm_cc_tag,
  FUN_180042070 param_5 = the entry lead count; Control allowed and offered with the switch); CC-2 DONE - the post refuses Control +
  "Enter on first depth cut only" without "Exit on last depth cut only" at the second G41 / G42 (nc_post.c); CC-3 kept. cam_cli nciw
  takes fileop's --set / --rp / --rec. ccomp_nci_oracle 16 / 16 (+4 RULE: Circle Mill Wear / Control); scenes cm_cc_ctl, ct_cc_firstonly.
- Suites after CC-1 / CC-2 (0e49fd5f, scratchpad ccomp/rg2) vs rg_m37: op 91/896 (+5 files of the 3 new scenes; failing set identical),
  misc 5/171, tool 80/226 identical sets; lathe tests all OK; fileop 205 / 205 identical; ui_text_check 36 (new_1.txt identical);
  oracles3d.txt byte-identical. post_identity 2d9a6a65 (= master 4db2afeb, run above) vs 0e49fd5f: 10105 / 10105 runs, 8774 / 8774
  files identical - no NC change on the user's parts or the corpus.
- TODO (NOT DECODED): Helix Bore writer arguments (FUN_180145ba0 param_4..6); Peel / Dynamic Contour finish compensation records;
  Contour 3D with compensation; Tab Cutoff codes; lathe control compensation words (enter_contour).
## 2026-12-06: deftool - a new op's default tool, InitOperation rules 1 + 2 (user decision X9F-6 (b); branch deftool from master 4db2afeb; formats/default_tool.md)
- DONE: the three open items decoded (default_tool.md 1): rule 1's slot is the one default_ops_get leaves in op +0x544 - the slot of
  the part tool equal to the defaults op's tool (TlMgr::FindId(op_tool_info) 0x18073f360), else the lowest free slot (PartToolMgr
  +0x78) - so rule 1 = "the part tool equal to the defaults op's tool"; TlMgr::GetAssemblies = the +0x50 std::map<TlID> in
  TlID::operator< order; the retry's radius -1 passes only a corner radius within tol of -1 (asm 0x18073ffb4: finds nothing).
- DONE: ported (viewer/cam_fileop.c cam_default_tool / cam_default_tool_fit / cam_tool_order, cui_ops.c open_params): rules 1 and 2,
  rule 3 in GetAssemblies order with the active machine group and off in a router group. part_tools.c keeps each part tool's assembly
  ID and machine groups (Tool.asm_id / asm_mgroup / tool_mgroup). `cam_cli PART deftool` lists before / after per op type.
- Corpus check (381 parts read of 400 sample .mcam; the user's 17 parts): see default_tool.md 4. New ops' default tools change in
  parts with several mill tools (mostly rule 3's order), as decoded.
- ANSWERED 2026-12-06: the assembly-ID order with the changed rule 3 accepted; DT-2 (a) kept (no-ID tools last).
- DONE DT-1 (a): with config 17028 = y a new 2D mill op copies the previous op of its opcode (list_op_get_prev: exact opcode, the
  2D / 3D High Speed style, the active machine group, the greatest op id), comment cleared, its tool kept when the part holds its
  slot else rule 3; rules 1 / 2 only on the defaults path (default_tool.md 6; cui_ops.c prev_op_copy / newest_op_of).
- DT-3 answered (a): the 3D ops' / Engrave's copy (depth block, 0x84 buffer NOT DECODED) - later, with the 3D work; they stay on
  the defaults file's op.
- DONE DT-4 (a): a new op copied from a stored op (or from an op itself copied from one) is saved from that op's record
  (CamParams.src_op_id, project key P src_op_id; mcam_saveops.c from_src with InitOperation's resets); the Tab Cutoff op too.
- Left: the feeds after the +0x118 assignment (NOT DECODED); GetProdEnableBits & 6 (taken clear).
## 2026-12-07: sld-tprepoint2 - TPR-7 / TPR-8 (branch sld-tprepoint2 from sld-tprepoint b7fb0d34, not merged; formats/model_prep_toolpaths.md 6.5 / 6.6)
- DONE TPR-7: a stored op regenerates in the session after Model Prep replaced its solid (the moved SldToolPOp's brick and faces through
  sldtoolp_moved; a brick made here meshes picked faces from its BRep - also ops made here on its faces).
- DONE TPR-8: a brick made here lists Body + its moved Toolpath ops + Stop Op in the Solids manager (6 mp_* goldens and imp_body_slab gained the Body row).
- TPR-9 answered: edits with loop inputs stay refused.
- Scenes: tpr_part_stored_regen, tpr_cube_face_regen, tpr_bracket4_rows new; tpr_part_stored_push re-blessed (its in-session regenerate
  now succeeds).

## 2026-12-06: sld-tprepoint - Model Prep / Modify Feature / Remove History on a solid with toolpaths (MP-3; branch sld-tprepoint from master 4db2afeb, not merged; formats/model_prep_toolpaths.md; TPR-1..TPR-6 answered, PENDING TPR-7..TPR-9)
- DONE: decoded FUN_1800fa860 (Remove History), FUN_1801fd1e0 / FUN_1801fba70 (the toolpath input tracker), FUN_1801fe830 (re-point
  to the new body), FUN_1801fc1a0 / FUN_1801ec0a0 / FUN_1801fda90 (an edit: affected ops, dropped picks sld 307, regen dirties every
  op on the solid). Ported for the ops made here (cui_tprepoint.c): the "NOT PORTED: the solid has toolpaths" refusal is gone; Remove
  History re-points refs / picked faces / solid chains (nothing dirty), an edit dirties the solid's ops when one is affected, undo /
  redo restore the references. User's test1 (copy): Modify Feature removes the history, Contour re-pointed, nothing dirty; a push of
  the top face dirties it (scene tpr_user_test1).
- DONE (TPR-5, model_prep_toolpaths.md 6): a solid whose stored history holds Mastercam SldToolPOps (BRACKET4-like, buckle, CAD-files
  surface ops): Remove History / an edit moves them to the brick (FUN_180268570 link kept, FUN_1801ff9f0 ids = the brick's records + box
  centres, id 0 for an entity gone, FUN_1801fce90 drops an op with nothing left), the save writes them in the brick's history and
  re-points the TP records (FUN_1801ff1b0) - kept records and the copies of a regenerated stored op; undo / redo / project (TPMOVE).
  The body op's XT copy keeps the solid XT's node_ids (occt_xt.cpp), so a brick made here resolves its picked faces after reopening.
- DONE (TPR-4): FUN_18028e010 / FUN_18028da40 decoded (faces, edges, loop inputs = edge + end edge, SldChgAtPt edges); loop inputs carried
  by Remove History, an edit of them refused (TPR-9).
- DONE (TPR-6): a deleted TP record dirties its op (FUN_180041300: op +0x94); a dropped op / reference marks its op dirty.
- PENDING TPR-7 (stored op regenerate in the session after its solid was replaced: refused with the reason, works after reopening),
  TPR-8 (the brick's Solids manager rows before save), TPR-9 (edit with loop inputs). NOT DECODED: SldChgAtPt file form, PK_BB slots.
- Scenes: tpr_part_stored, tpr_bracket4_stored, mp_part_b4_tp re-blessed (they proceed now); new tpr_part_stored_rt / _push / _gone /
  _proj, tpr_bracket4_rt, tpr_buckle8_stored (buckle-v8 copied by solid_compare.sh).

## 2026-12-06: wl-angles - w-backup-cells (task W, 2026-11-12) merged onto master 70331321 (branch wl-angles, not merged; PENDING N9-2a)
- DONE: merge 594a75c5. The branch's decoded part (contact angle filter inputs, N9-2's condition) was already on master (d7c6433e,
  2026-11-13, refusal lifted then). Code conflicts (cam3d_finish.c, cam3d_rough.c) resolved to master: fibres_cells / wl_densify
  (ours) superseded by wv_loops (decoded, hst3d_port_plan.md 4.5); gen_waterline golden = master's (the branch's 3266 -> 8110
  re-bless was for its cell polygons, not applicable). Docs merged (branch paragraphs marked superseded; W-1 answered by N13-12 / W3).
- Oracle (wl-angles build = master's code): SWARF op 4 50..90 cut p95 0.006 / 0.005 in, 428 vs 425; MOLD BOTTLE op 4 0.014 / 0.013,
  602 vs 603; forced 0..90: ours->ref 0.269 / 0.305 (filter needed). Branch 2026-11-12: 0.131 / 0.002, 392; 0.194 / 0.002, 541.
- PENDING N9-2a (user_decisions.md 2026-12-06): confirm the lift of N9-2's refusal (recommended) or restore it. Default unchanged.
- Left: FUN_1801344c0's tool layers (NOT DECODED).



## 2026-12-06: mx-curve5ax4 - Multiaxis Curve (mx-curve5ax3, 2026-12-03) brought onto master 70331321 (merge 68c72ca1; formats/mx_curve5ax.md)
- DONE: `git merge --no-ff mx-curve5ax3`. Conflicts: build lists (viewer/Makefile, viewer-qt/CMakeLists.txt, tools/peloader/Makefile,
  horiz / pencil / sld_import test lists) unioned, each file once; viewer/mcam_load.[ch] TpRef: master's point name (+0x116, kinds 1 /
  27) and the branch's ref_idx (+0xe4, kind 8) both kept, read independently; docs / tsv both sides. cam_fileop.c (op 29 refusal) and
  peloader.c (`--c5`) merged without conflict.
- Oracle rerun on master: tools/tests/mx_curve5ax_test.sh log identical to the branch's last run (c5/suites_0359): 42 ops refused 42 /
  42, codec 37 / 37, axis rule 8 / 8, axis point 37 / 37, gen TO POINT x2 226 / 226 (tip max 0.0369), dll 222 / 222 (217 bit-exact).
  Save / reopen (the branch's savert.sh: open, Regenerate refused, add a line, export, reopen) on FROM POINT 2017, TO POINT 2017 / X9,
  PLANE X9, RELATIVE X9: nci_save_check clean, test output identical before / after on all 5.
- Suites vs rg_m35 (2026-12-06, scratchpad mxcurve4/rg): op 91/889, misc 5/163, tool 80/226 - same failing lists; every text output
  identical after the path / DATE / TIME / clock normalisation (NC files: header lines only); saved parts same size, only save-timestamp
  bytes. mx_display / mx_rotary4 / nci_display logs identical; regress3 3D oracles (oracles3d.txt) identical; ui_text_check 36 (rg_m35 36), new_1.txt and per-suite counts identical.
- No code change after the merge: the open items are not small. Remaining (unchanged from mx-curve5ax3): MC-1 / MC-2 / MC-3 PENDING;
  FUN_180045ff0 under peloader (needs the database / surfaces for the gouge passes); the chain Mastercam used for TO POINT
  (FUN_180048430 chains_from_db; why the NURBS link is split: NOT DECODED); links FUN_180040b70 / FUN_180009020; fixed step
  (FUN_18004c350 / FUN_18004c3e0 - only the two RELATIVE TO DIRECTION ops, which also need the Lines table, so nothing checkable alone);
  multi-pass; Lines / Surface / Chains axis; 3-axis output FUN_1800195f0; the Curve dialog (mcui5ax.dll) and defaults.
## 2026-12-06: x9-flow - the user's X9 video mc1.mp4 (Contour on a plate solid) vs 2017 vs ours (branch x9-flow from master 70331321, not merged; formats/x9_contour_flow_compare.md; X9F-1..5 answered, PENDING X9F-6)
- DONE: solid chaining hover face = GAF AutoHighlighted (stipple list 0); Face items of solids made here drawn Selected (chain scene sc_face_hover_plate).
- DONE: ctour_toolpaths keepOp ("Do you wish to keep this operation?") for a new Contour on its dialog's Cancel (failed generation: X9F-2).
- DONE (X9F-3 answered: decoded and ported): "Cutter compensation not successful" - one Warning box per pass whose offset fails (the
  pass skipped as before, NC unchanged), keepOp for a new Contour (FUN_18005b340 local_125c -> bnci_ctour -> FUN_180105130 ok 0). Op
  scenes ct_ccomp_warn / ct_ccomp_warn_no.
- DONE (X9F-5 answered (b)): the default tool decoded (InitOperation rules 1-4, FUN_18004bcf0, TlMgr::FindId) - 2017 takes only part
  tools. TODO X9F-6: decode rule 1's slot match, GetAssemblies' order and the retry's radius -1, then port rules 1-2.
- TODO: what RegenSelected does with the ok 0 after the warning; keepOp after an empty chaining. X9F-4 answered: the op stays made at OK.
- TODO: the solid selection cursors (cur_set_cursor 8 / 0x10 / 0x20) - cursor resources not extracted.
## 2026-12-06: statusbar2017 - the status bar (footer) as Mastercam 2017 (formats/statusbar.md; SB-1..SB-4 answered)
- DONE:
  - Z group: Select Z Depth "Z:" (OnScreenZDepth) + Set Z Depth (face "%.5f" of the cursor Z; popup = the Z combo, Enter = zd_set).
  - CPLANE / TPLANE / WCS popups: faces "CPLANE: name" (12 + ellipsis past 13), menu Named / separator / the seven planes,
    pick = SetActivePlane + PlanesFollowRules (0x13: Cplane -> Tplane).
  - Dimmed / No Hidden (render_cfg 2): commands, check states, OnShadeToggle, the GAF passes in draw_scene.
  - The two separators. Scenes misc statusbar_*.
- TODO:
  - SB-1: the AutoCursor snap point's Z on the Set Z face.
  - DONE: SB-3 decoded and ported (statusbar.md 3.1): toolpaths drawn last and depth-tested, plus a Dimmed alpha-0.5 pass.
  - The Z combo's expression evaluator / context menu / MRU (as on the Home tab).
  - DONE: pipe+0x268 decoded: 0 on screen, 1 in hardcopy / page setup / black and white (statusbar.md 3).

## 2026-12-05: drill-pmgr - Drill Point Manager, sort in the op plane (TAP-1), drill point Z (TAP-2) (branch drill-pmgr from master + drill-tap merged; formats/drill_point_manager.md, drill_sort.md 10-12; PENDING TAP-4..TAP-6)
- DONE:
  - TAP-1: sorting in the op's Tplane coordinates (drill_sort_holes; FUN_180072200 = wpt_to_op); Sorting... no longer Top only.
  - TAP-2: Hole.z (picks, stored ops, project, save); per-point R / depth / clearance as bnci_drill (cam_drill_hole_heights,
    gen_drill, nc_post, the G-code writer); non-Top holes keep their Z. Oracle drill_pointz_oracle.py (A 36 / 36 vs stored NCI,
    B 198 / 198 self-consistency); nciw_drill 28 / 28; post_identity 1125 / 1125 NC identical.
  - Drill Point Manager (dialog 2074): opened from the Geometry row; list / arrow buttons / 1140 pick / Re-Sort / Sort state;
    menu Add points, Sort options, Reverse (method off), Delete points; OK / close mark the op dirty. Scenes dpm_*, drill_pointz.
  - Mask on Arc (drill_point_manager.md 5): reference arc, arc picks + Enter, the radius-tolerance / view / full-circle rule
    (database arcs only, as 2017). Scene drill_mask_arc.
- TODO:
  - Mask on Arc: the window option (2511), post_warning's window.
  - DPM: Reselect all / Reselect 1 / Change at point / Rename (TP +0x116); bolt circle / grid patterns (Expand / Collapse /
    Explode); TAP-4 (the list after Add), TAP-5 (Reverse with sorting on: FUN_18006cdc0), TAP-6 (point names).
  - DPM for the other point ops (opcodes 0x12 / 0x6a methods at +0x12d2 / +0x125a; helix / circle / thread).
  - The Rotary / Cross sort pages and the Point to Point start pick (not started).
  - A Mastercam reference for incremental heights with points off Z 0 (no corpus op; oracle B is self-consistency only).

## 2026-12-05: drill-tap - drill / peck / tap videos (2rHWXQn4ZQ0 2017, pC5fj76y-tM 2021), drill point sorting, drill picks on solids (branch drill-tap from master b04c2922, not merged; formats/drill_sort.md; PENDING TAP-1..TAP-3)
Video notes and the comparison table: `~/mastercam-re/work/videos/tapping_notes.md`.
- DONE:
  - 2D sort methods 1-16 and the Point to Point engine (viewer/drill_sort.c).
  - Sorting dialog, 2D page, from the Drill Point Selection.
  - Record 0x126a read and written.
  - Drill picks on solid edges through the AutoCursor (Center = the hole's axis point).
  - Oracle drillsort_oracle.py.
  - Scenes drill_sort_zig / drill_sort_cancel / drill_pick_solid.
- TODO:
  - Drill Point Manager (mcmillres 2074, CDrillPtMgr FUN_180081390): DONE on drill-pmgr (see above).
  - Point to Point start-point pick (2283).
  - Rotary / Cross sorts: FUN_18006bf80 / 18006bde0 / 180078490 / 180077fd0 / 180072d60 NOT DECODED.
  - Draw path / Filter out duplicates / Depth filtering effects NOT DECODED.
  - The op-plane transform for sorting (TAP-1): DONE on drill-pmgr.
  - Drill point Z (TAP-2): DONE on drill-pmgr.
  - The face-pick result (TAP-3).
  - The TP kind 27 record for points picked on a solid.
  - The Toolpaths manager's right-drag drop menu (COpMgrDrop::DropIt; video "Copy after").
  - Mask on Arc (greyed).
## 2026-12-05: dyn-chains - Dynamic chains (branch dyn-chains = master int-m33 + dyn-video, not merged; formats/dynamic.md "The new-op flow with dialog 25671", dynamic_video_compare.md, chaining.md "2D High Speed chains by role"; PENDING DYN-V3)
Done: DYN-V1 - the Entry method combo lists all six. DYN-V2 - the Chain Options dialog 25671 at a new Dynamic Mill / Area Mill /
Dynamic Contour op (core_ui cui_hstchopt.c, Qt hstchoptdlg.cpp): panel 657 with role chaining, Stay inside / From outside and the
open-chain radios written at OK, "Don't show this dialog again this session", Cancel, the entry-method rule FUN_1802cdc70, the depth of
the first machining chain after it (FUN_1801ba400). Entry Motion 3219: chain count 3207, De-select... 3209 (delete_op_chain role 5).
Scenes dyn_hco_* (op suite); every 2D HST scene that chained from the gallery now drives the dialog (hco:3354 ... hco:1).
Left (biggest first):
- Engine: plan formats/hst2d_regions_decode.md 4. P1 containment with Stay inside DONE 2026-12-09 (path B; Area Mill, From outside
  (P4) and 0x17b8 with containment still refused). P2 open machining chain closed by a line (Stay inside, extension None)
  DONE 2026-12-09. P3 closed air chains and P4 containment From outside DONE 2026-12-09 (all unverified until the oracle parts
  arrive; P5 open air PORTED 2026-12-09 on branch hst-p5 (Dynamic Mill From outside only: the 1-line air of
  PrepareOpenMachPockBounds, OpenClosedMachPockBound, CloseOpenMachPockBoundWithAir + JoinA / JoinB over the DLL-exact
  MCCECalcEncasedOffset port (tools/tests/encoff_oracle.sh); unverified until the oracle parts arrive; open air with From outside off
  (this[1] forced) decoded (decode 1.11) and ported 2026-12-09 on branch hst-p5b: From outside's chain preparation and path A with
  Stay inside's +0x170 / kernel flags; base+0x88 is read only by Area Mill, PackageSomething l.5599 only by island depths (both
  refused); scene dyn_air_edge = recipe Part 1 op 4, unverified; the decode's other P5 refusals stay - decode section 4 P5); P7 custom entry (closed chains) and P8 center helix ported on
  hst-p578 2026-12-09, with the entry spindle speed NCI 1002 / 4 - formats/hst2d_entry_decode.md §6). P6 open chain extension to stock
  (Tangent / Shortest) DONE 2026-12-09 on branch hst-p6 (Dynamic Mill, rectangular Top stock through the ported Silhouette kernel;
  cylinder / solid / file stock, other planes, From outside without stock, the preview's extension and Area Mill refused; no oracle
  yet; Shortest on an end equally near two stock sides depends on the kernel port's entity order - check with recipe Part 2 op 4).
  Open air (6) chains: P5 above; entry (5) chains: open ones / slot width refused NOT DECODED. No
  corpus oracle: 1381 parts, 41 2D HST ops, every chain role 0 or 4, no open machining chain. Unit oracle route: peloader on mcmill.dll
  (tools/peloader/mccore_rem.c maps it) for BuildAirEntryPockBound / CloseOpenMachPockBound* / TraceOpenPockBound. NOT DECODED: the air
  dwell FUN_180071df0; the open-chain / slot-width retrace of the custom entry (FUN_180074940 + the 0x105 / clip of a zero-area loop).
- Chain Manager (chain_edit, CChainMgr, template mccoreres 2665): DONE on hst-dialogs 2026-12-09 (formats/chain_manager.md; core_ui
  cui_chainmgr.c, Qt chainmgrdlg.cpp; scenes cm_contour / dyn_cm_role / dyn_cm_hco / dyn_cm_entry): the Geometry row of Contour / Pocket
  (chain_edit_closed) / Face / Slot / Peel, the 2D HST Select buttons of a role with chains, Entry Motion Select... 3208. Left greyed
  (NOT DECODED): Resync all, Sort options (run_chain_sort_dlg), Analyze chains, Rechain single (chain_replace), Start point
  (move_chain_start), Edit tabs (FUN_180221150), Change at point (change_at_pt); solid sub-items (faces / edges / loops) not listed;
  the Sync Mode combo (no ported op type has a sync mode); chain_replace_names' rule (Rechain all keeps names by position here).
- Preview chains: decode formats/hst2d_preview_decode.md (2026-12-09); kinds / colours from FUN_1802cd780 (kind 0 = +0x360 M outlined in
  the containment colour, draw mask 1; kind 1 = +0x368 motion colour; kind 2 = +0x370 material colour + 45 deg crosshatch). PORTED 2026-12-09 (cam2d_dyn.c cam_hst_preview, mcce_dyn.c mcce_hpv_*,
  cui_hstprvw.c, scene.c scene_set_hpv; scenes dyn_prvw_*). Open: no oracle yet (compare with a Mastercam screenshot of the same part); the
  panel dtor's removal of the objects is assumed (not read); GrMachineRegion's SetPropSetIdx / two-colour UtColor NOT DECODED (one colour, set 0).
  Colours dialog 25672: DONE 2026-12-09 (cui_hstprvw.c), with the pickers' uictrls UIColorPickerBar drop-down (template 7025, 16 swatches +
  More... -> the Colors dialog; decomp/chn_prvw/uicolorpicker.c, user asked to decode it rather than accept the shortcut).
- hmm2d_geom_dialog: DONE on hst-dialogs 2026-12-09 (Geometry row -> Chain Options (0, 0, 0), changed -> dirty; scene dyn_hco_geom).
- Entry feeds / speeds stay greyed (air dwell FUN_180071df0 NOT DECODED; its NCI 1002 / 4 are written since hst-p578); Center helix on
  point live since hst-p578; the +0xa2 point-chain byte (DYN-V3).

## 2026-12-05: dyn-video - Dynamic Mill vs the tutorial videos (branch dyn-video from master b04c2922, not merged; formats/dynamic_video_compare.md, dynamic.md "Chain geometry panel"; PENDING DYN-V1, DYN-V2)
Done: the 2D HST Toolpath Type page = Chain geometry panel 657 (counts, Select for an empty role through chaining with the role,
Remove, Stay inside / From outside = record 0x1567, open chain extension 0x17c9 shown greyed); the ours-only "Machining region
strategy" combo on Cut Parameters removed; Cut Parameters 615 / 3198 distance edits live (FUN_180168180 / FUN_1801682b0), 3199 clamp
(GetMinRadK), 3438 shows the feed while 0 (FUN_180167050). Scenes dyn_chopt_avoid / dyn_chopt_remove.
Left (biggest first):
- Chain Options dialog 25671 at a new 2D HST op (FUN_1801ba400 -> FUN_1802d0b50; its OK FUN_1802d0930 with FUN_1802cdc70) - DYN-V2.
- Engine: air (role 6), containment (role 7), entry (role 5) chains; open machining chains with the stock extension 0x17c9
  (CloseOpenMachPockBound*, TraceOpenPockBound, BuildAirEntryPockBound: audit_2026-11-09_highspeed_2d.md B).
- Chain Manager (chain_edit) for a role that has chains; Preview chains (run_hst2d_chn_prvw) and its colours dialog.
- Entry Motion: the page's chain count 3207 / Select... 3208 / De-select... 3209 (handlers not decoded), Center helix on point,
  Entry feeds / speeds (greyed NOT DECODED), item 6 (DYN-V1).
- Check against decode (video re-read 2026-12-09, formats/drill_sort.md l.21): after Add points in the Drill Point Manager the
  2017 video lists the new Point 8 first although the insert arrow was at the end - where Add points inserts (insert arrow vs list
  head) is to be checked in the decompile, not taken from the video.
- DONE 2026-12-09 Area Mill Cut page tool-change recalculation (formats/hst2d_newop_defaults.md, FUN_180189520 / FUN_180189aa0):
  % 45, Max 0.45 D, Min 0.55 Max, 0x1588 55, Max radius 0.05 D, Profile tol 0.01 D, Offset tol min(0.2 r, 5 mm / 0.2 in), when the
  page was shown before the tool pick and group +0x11c0 is off (scene area_tool_recalc). Open: whether Mastercam maps the Cut page
  before it is opened (ToolpathDlg::MakePages / InitPages: NOT DECODED - an unshown page keeps the record's values here); the
  Recalculate values button 5782 and the tool-diameter kill focus (both post UWM_TOOL_CHANGED) not wired; the "use tool's step"
  branch's non-FBM writer NOT DECODED.
- 2026-12-09 hst-area (formats/area_mill.md 11.8): Area Mill Transitions 2826 - Plunge angle 1006 live in degrees (MCReal angle flag)
  and the Plunge rate / Feed rate radios 0x15c9 live (FUN_1802abad0 move-type-1 feed; scene rt_area_trans). Open, in order:
  (a) Entry helix 0x15ca = 1: DONE 2026-12-09 with the DLL oracle (area_mill.md 11.9; the mirrored-centre case and helices over
  50.1 mm per revolution stay refused);
  (b) Z clearance 1005: DONE 2026-12-09 (entry start = level + |top - level| + 0x15d8 + 0.1 mm, oracle + hmm_link.c l.4892-4899);
  (c) Skip pockets 1008: DONE 2026-12-09 with the DLL oracle (area_mill.md 11.9, tools/hmm_area_oracle.py): a region is dropped when its t = 0
  boundary's diameter <= 0x15f8; HST-AREA-b lifted, 1008 live; (d) From outside / Core Roughing: the weave slice region of the
  silhouette constraint, EnableTrimToBoundaries' default, FUN_1802efdd0 - still refused; oracle chain added 2026-12-09
  (hmm_area_oracle.py --core, area_mill.md 11.10: passes = island offsets trimmed to the model box, the Core Roughing linker 0x1461
  differs from Area Clearance linking - 2026-12-10 (branch area-core, area_mill.md 11.11): region box FUN_1802e9fb0, mode-0
  expansion FUN_1802a9c60, trim FUN_1802ef450 / FUN_1802efdd0 DECODED and ported as geometry (cam_cli areacore, areacore_oracle.sh);
  TODO: decode the 0x1461 linker (FUN_1803a0c50 kind 4: order, plunges at CoreRoughingExtensionOffset, leads), then lift the
  2026-12-10 (area-core, area_mill.md 11.61): piece order DECODED + DLL-checked 163 / 163 (kind-4 reversed pair direction, FUN_1801bd390
  param_4; open pieces scored by their start); ExtensionOffset default max(0.55 D, trim offset) and the plunge test FUN_1803a3310 decoded.
  Still NOT DECODED -> refused: trimmed pieces' pair list, the lead construction (0.55 lines / corner arcs), conventional milling (unchecked).
  2026-12-10 (area-core, 11.62): lead XY DECODED + DLL-checked (FUN_1801a6f70: line to the nearest 0x1d67 point, or a ProfileLinkRadius
  arc when that point is > 180 - LinkMinSmoothingAngle off straight ahead; areacore_leads.py); conventional order DLL-checked 24 / 24 on c5
  (prerequisites not reversed) but its mechanism NOT DECODED; pair lists are on the trimmed pieces (FUN_18026dde0 per pass spec).
  2026-12-10 (area-core, 11.63): prerequisite lists DLL-checked 163 / 163 from our pieces (overlap 0x1b10 3.267 + chain neighbour on the
  outer loop's side; per-loop t = 0 pass ids for Core); conventional = the linker's keys in reverse TAG 1 order (climb rule 24 / 24).
  TODO next: why island chains list outward (writer gives the chain's previous pass, 11.13 item 5); the lead Z (level + 1.0 rapid, + 0.1
  exit: not OffsetDistance / ProfileLinkClearance / LinkZClearance / RetractStyle); in-stock links on Core runs; then port + lift.
  2026-12-10 later: lead Z = level + max(1.0, h) approach / level + h exit, h = LinkRampHeightOffset + 0.1 (FUN_1801a73c0 hk l.15455-15484;
  DLL-checked 0 / 0.5 / 3; the 0.1 term NOT DECODED). Handoff with addresses: area_mill.md 11.63 item 7.
  2026-12-10 (area-core, 11.64): prerequisite direction DECODED (writer lists the chain predecessor on every chain; FUN_1802ed680 reverses
  all fragments when no t = 0 boundary-loop piece is in the output, which flips FUN_1801bd390's lookup: P waits for its predecessor, else
  its successor; 163 / 163 with that criterion). The 0.1 = linker +0x1240 (max(Stepdown, MachStepover), FUN_1801af3d0) DECODED: exit =
  level + RampHeightOffset + 0.1; the lead-in is not lifted (+0x1108 = LinkRetractStyle != 0); the rapid-down level + max(1.0, ...) is
  DLL-checked but its writer NOT DECODED.
  2026-12-10 (area-core, 11.65): in-stock links on Core DLL runs = Area Clearance's: kind-4 profile links onto closed pieces 32 / 33, entries
  32 / 33 (arealink-check AREALINK_CORE=1), c4's in-stock entry = the FUN_1801ab9a0 ramp re-entry (fragment 1 / 1); the rest are kind-2
  retracts with FUN_1801a73c0 leads. SAFE left: FUN_1801ae2d0 / ae890 (not hit on c2-c6).
  2026-12-10 (area-core, 11.66): Core Roughing linker PORTED (am_core_link), refusal lifted; DLL-only end to end (no corner NCI): plunges
  c2 22/22 c3 24/25 c5 22/24 c6 34/37 within 0.5 mm, retracts equal, c4 off (pass geometry). EnableTrimToBoundaries = true from the
  plan's own map (DLL-traced; filler NOT DECODED), trim-offset fallback max(0, MaxOffset - (D/2 - corner)) ported. TODO: the weave
  extension boundary's corners (FUN_180124580 fibre spacing), the Core ramp re-entry FUN_1801ab9a0, stock to leave in mode 0 (still
  refuses NAKTO op 3 and rt_area_core*), the c4 three-loop merge, the rapid-down writer.
  Next queue with starting addresses: area_mill.md 11.66 item 7 (handoff).
  2026-12-10 (area-core, 11.67): stock to leave on walls in mode 0 DECODED (PackageSomething d = +s, CHST2DStandard vtable +0x38 = 0;
  FUN_1801ac7e0 with From outside grows the region and the islands by s) and ported (am_core_geometry); DLL-checked on the offset layers
  (areacore_stock.py, c2-c5 x s 1 / 0.5: rules equal on the DLL's pieces, c5s1 p95 0.011, e2e 22/24 of 24). NAKTO op 3 generates.
  TODO: the zero-area medial-axis pass (c5s0.5: DLL 26 pieces, ours 24) in area_mill_passes_loops; s < 0 splitting the region (refused).
  2026-12-10 (area-core, 11.68): FUN_1801ae2d0 DECODED + ported for Core (not DLL-checked: no case); FUN_1801a9e50's branch read (the
  open-target FUN_1801adee0 try disagrees with the DLL on c5: region set +0x3b8 / kind NOT DECODED, retract kept). TODO: FUN_1801ae890's
  pick FUN_1801b3f90 (lambda via FUN_1801b5130); the ramp re-entry FUN_1801ab9a0 / FUN_180174910 placement on arcs (c4: 3.36 vs 3.3);
  the rapid-down writer (FUN_18019d5d0 / FUN_18019db50 from FUN_1801a1d70).
  2026-12-10 (area-core, 11.69-11.73): the ramp re-entry FUN_1801ab9a0 DECODED + ported (am_core_ramp: positions at STRAIGHT distance
  ScanForward walking back, FUN_18027e400; Z by the XY distance from the step's start, FUN_180174ff0) - DLL-checked on 1 + 1 + 22 re-entries
  (c4 RampHeightOffset 0 / 0.5, c2 / c3 / c6 with LinkMaxStayOnSurface 2); FUN_1801ae890's pick FUN_1801b3f90 DECODED + ported (least
  closest-pair distance among done pieces of the group; equal keys overwrite: scheduling-dependent, NOT DECODED); the open-target rule
  DECODED (FUN_1801c05c0 l.33673-33676: kind 5 onto an open piece, DLL-traced). TODO: (a) a DLL case where FUN_1801ae2d0 / ae890 SUCCEED
  (none of 66 traced calls did: our success path unchecked); (b) the rapid-down writers (level + max(1.0, h) after kind 2, level + 2h
  before a ramp re-entry, both DLL-measured; FUN_1801b0e90 / FUN_18019db50 -> FUN_1801d1e70 connect, hst_linker.md 15.2); (c) the closed
  target after an open piece: FUN_1804aa4c0 / FUN_1804aa460 (kind 4 on every DLL run); kind 5 onto a closed piece (FUN_1801aabe0);
  (d) a ramp fragment other than the target on Core (FUN_1801af630's candidates incl. open pieces, FUN_180175c10) - refused.
  2026-12-10 (area-core, 11.74-11.79): passes on the Voronoi chain, the chordal extension boundary, merge prerequisites, the t = 0 loop's
  direction; the lead rule CORRECTED (11.75: 11.62's returns 2 / 3 were swapped and its check did not test it); (a) one successful
  FUN_1801ae2d0 found and ported (closest pair over line / arc ends), FUN_1801ae890 still never succeeds; (b) DECODED; (c) DECODED, no DLL
  run reaches kind 5; the closed first piece FUN_1801a9740 DECODED + ported. LEFT: an FUN_1801ae890 success and a kind-5 closed target on
  the DLL; the silhouette plan 0x140b's weave box (1e-4); the extension writer's thinning (+0x4a8); the layers' height setter; (d).
  FOR AREA-LINK (not edited here): am_ramp_x places the ramp by n x ScanForward of PATH length and descends linearly; McHmm uses straight
  (chord) distance ScanForward per step and Z by XY distance from each step's start (11.69) - Area Clearance's ramps on arc pieces differ
  (c4: start 0.06 off); am_core_ramp (cam2d_area.c) is the decoded rule and can replace it.
  refusal; TODO: the rule-3 grid merge with two islands (oracle c4 max 2.56); stock to leave != 0 in mode 0 refused); (e) Trochoidal Motion 0x15ce: mcmsurf.dll
  ZRest.cpp - DONE 2026-12-11 (area-troch): ported, DLL oracle 105 / 105 (area_mill.md 11.97). Left: 0x15cf (temp files of another op), the
  offset mesh facets round outside corners (tpiftools; warned on the op when within tol).
- 2026-12-10 area-link (formats/area_mill.md 11.18-11.21): Area Clearance linking. DONE: next-pass candidates = the same-level closure
  (FUN_1801bd030 / FUN_1801bb970 groups, overlap d = 0x1b10, non-accurate test; LinkORAccurateClosestPair is not on this path) - ported;
  the entry advance stops at the fragment's end (FUN_18027ca10) - ported, entry misses 9 -> 3 of 148. TODO: (a) the tie rule between
  equidistant candidates (NOT DECODED, port first-found [inference]); (b) step 2 FUN_1801bfbd0; (c) the frag +0x98 +0xf flag's writer;
  (d) the ramp-end choice: FUN_1801b4780's sort key and FUN_1801adee0 (11.20); the 3 entry misses after a ramp on another pass;
  (e) island parts: one chain per boundary loop (not started); (f) our passes' start vertex vs the passes plan's (P0, 11.19).
  2026-12-10 later (11.22-11.24, 8d7092a8): (e) PORTED - rule-3 chains with the DLL's prerequisites in Area Clearance; open: the last pass
  of a chain before a merge (FUN_180557f60 zone loop + fit, l1 pass 3) NOT DECODED; ties between equal first candidates (l1 +-35);
  l4 thin passes near the neck. (a) DONE: the checker's reference (147 / 148). (f) measured 2 / 45, NOT DECODED (FUN_180557f60's
  first span). op_compare: the 9 changed Area Mill files BLESSED with the user's OK (2026-12-10).
  2026-12-10 (11.25, 97f63f22): the island chain's last pass before the merge DONE (l1 / l1s 22 / 22 passes, l1s order 22 / 22). Open:
  the node radius on the grid (l1 split chains end at 21.93 not 22 -> no tie at +-35, order mirrored); the tie rule (FUN_1801c9500's
  tree key); the start vertex (FUN_180554c70's edge order); l4 neck passes; FUN_1801bfbd0; frag +0xf flag writer; FUN_1801b4780 / FUN_1801adee0.
  2026-12-10 (11.26, 7ca13906): the chain end at the node's exact radius DONE in the shared chain code; the tie rule's key DECODED
  (FUN_1801c9500 / FUN_1801b4e40 unique-key map: the first candidate in the passes plan's order wins). Open: which Voronoi child is
  +0x48 (l1 split order, l1 still mirrored 8 / 22) and the start vertex (FUN_180554a20 site order) - NOT DECODED; the ramp onto
  near-point innermost passes in 3D Area Roughing (gen_arearough 17682 -> 56510 pts, not blessed, for the user). Next queue (scope
  2026-12-10): start vertex; entry-helix refusals (no start tangent, mirrored centre FUN_1801ac350, > 50.1 mm/rev); role-5 entry
  chains; FUN_1801bfbd0, the flag writer, the ramp-end sort / test.
  2026-12-10 (11.27-11.29): helix DropPerHelixRevolution (no cap, DLL trace) and the mirrored centre's direction DECODED, refusals
  lifted; zero start tangent still refused. Role-5 entry point in Area Mill DECODED + ported (LinkStartX / Y = the first-pass reference;
  Core Roughing still refused). The ramp for a pass below MinProfileRampDiameter (FUN_1801af630: sorted candidates, link test
  FUN_1801adee0) DECODED and DLL-checked (tiny/t1) - PORT OPEN in cam2d_area.c (rp rule, SAFE plunge) and cam3d_finish.c (am_ramp on
  every pass): needs the candidate availability (+0x200 / +0x250 / CTessToolpath group), the 3D macro's ramp parameters (mk FUN_180075b48)
  and the profile link in 3D. gen_arearough / gen_horizarea held until then (user, 2026-12-10). Start vertex: needs the Voronoi build
  (xoiDiagram, FUN_1805418d0..FUN_1805443a0): the +0x48 / +0x50 children and the walk's first site come from it (FUN_1805540e0
  hmm-vorlib l.13832-14254, FUN_180554a20 l.14276-14392).
  2026-12-10 (11.30-11.32): the tiny-pass ramp PORTED in 2D + 3D (area_mill_ramp_pick; arealink-check ramp fragments 26 / 26 vs the DLL;
  gen_arearough 17682 -> 10959 pts, gen_horizarea 2660 -> 2628 - HELD for the user's bless). McHmm's FUN_180555f60 at t > 0 PORTED in
  hmm_voronoi.c (hv_passes / hv_offset_specs; 1503 random specs identical to the DLL) and run on the DLL's own pocket loops
  (vorpass_oracle.sh): start vertex 83 / 83, order identical on l1 / l1s / l2 / l2s / l4 (l1 22 / 22). OPEN: (g) switch the generators
  to the Voronoi chain - needs our own pocket loops as McHmm gets them (3D: the weave + keep bytes as gen_waterline; 2D: what
  mcmill_hst2d gives McHmm - NOT DECODED), PosContactOnly for this plan (not traced); (h) the zero-tangent helix - DONE 2026-12-10 (11.40: FUN_18011a350
  DLL-checked 30000 / 30000 incl. 10000 C = P, hmmhelix_oracle.sh; line out / arcs / line back; refusal lifted; a one-point pass stays refused);
  (g3) 2026-12-10 (11.40): HST Area Roughing (Area Clearance) switched to the weave pockets + wlvor_pocket (flat tip / WeaveSubdivision / XY stock /
  Core keep the grid chain, labelled); NOT switched: cam2d_area.c (11.39's bounds / param_4 / slice Z NOT DECODED), Horizontal (keep bytes of the
  pushed pocket NOT DECODED); goldens gen_arearough 10959 -> 4241, sx4_gen_arearough 38 -> 52 pts BLESSED (user, 2026-12-10); LinkStartX / Y of the
  3D op DONE 2026-12-10 (11.41: -9999 / -9999 or the approximate start point 0x16bf, linkstart_oracle.sh 19 / 20 orders; gen_arearough 4241 -> 4058,
  sx4_gen_arearough 52 -> 57 pts NOT blessed - for the user); XY stock != Z stock on the Voronoi chain DONE 2026-12-10 (11.42: Eva +0xff8 = max(0, R - Rc + XY - Z), MaxRadius
  0.05 (D + 2 XY), areaweave_stock_oracle.sh pockets 15 / 15 identical, chains 5 / 5); the flat tip on it DONE 2026-12-10 (11.43: disc profile type 1, weave +0.005,
  areaweave_flat_oracle.sh pockets 14 / 14, orders 13 / 14); 2D Area Clearance on it DONE 2026-12-10 (11.44, areamill2d_oracle.sh);
  2D stored-NCI gap found and fixed, region in several pieces = one run each DONE 2026-12-10 (11.48-11.50), several machining chains (11.51); Horizontal Area's passes
  on the Voronoi chain, its REGION not McHmm's yet (11.52: FUN_180318bf0, FUN_1803fc9b0); Z stock > 0 checked (11.54);
  still on the grid chain: WeaveSubdivision (ball / bull; FUN_18040af10); several chains (Stay inside: any z, nested, contained, open by line) and the moves between pieces PORTED 2026-12-10 (11.59; From outside with several chains waits for the area-core merge; Dynamic Mill's depth copies are each their own group too: not changed); Eva +0xcb8 decoded (11.59); the blocked choice of the pass order ported, l4's 9999 / 9999 order fixed (11.60); Horizontal Area's region FIXED and DLL-checked 2026-12-10 (11.57; its pass order across levels NOT DECODED); 3D Area Clearance ramp start fixed (11.58; still open there: helix entry 0x16d0 ignored silently, LinkByZLevel false, pocket order); the DLL's Min / Max offset limits DONE 2026-12-10 (11.47; 2026-12-10 11.56: the recalc is a click on the tool, the selected one included - ported, the six D10 scenes no longer error); (g) step 1 done 2026-12-10 (area_mill.md 11.33): our weave pocket loops = the DLL's to 2.5e-11 with identical keep bytes on 7 models (areaweave_oracle.sh); the chain on them misses only on mirror ties (starts 29 / 116) - (g1) part 1 DONE 2026-12-10 (11.34): the drop float for float (hmm_weavedrop.h, 3.28M random triangles bit-identical to the DLL), inner loops gap 0, the chain on our loops starts 116 / 116 and orders 7 / 7 - part 2 2026-12-10 (11.36): the fill FUN_180289d90 / 180055b50 / 180057040 / 180289390 float for float (900k DLL cases identical), outer loops gap 0, l2 / l2s gap 0 overall; part 3 DONE 2026-12-10 (11.37): the last 20 wall vertices came from McHmm's STL loader - its number parser, weld, orientation walk and strip / fan order decide the triangles' order at the weave (covered test); ported as viewer/hmm_stlmesh.h (MSVC std::sort included), stlmesh_oracle.sh 67 / 67 meshes identical to the DLL, areaweave_oracle.sh gap 0 / words 0 / keep 0 on all 7 models - (g1) DONE; still NOT DECODED: binary STL, several solids, > 512000 triangles (refused), FUN_180289520's combine (not needed by the 7 models); (g2) FUN_1801b4b80's STL for 2D - the triangle layout DECODED 2026-12-10 (11.35: %f text, top face T = s a5 + a6, walls down to T - 50; a5 = 0); 11.38: the file is tmpCoreMill*.raw, McHmm reads it as Database Loader type 7 with one mesh build per Surface block in file order (DLL oracle; hsm_read_raw, stlmesh_oracle.sh 82 / 82), the areaclear2b*.tmp layer records and their arc tessellation read (mm l.459275-459588); 11.39 DONE 2026-12-10: the records' producer (FUN_18029d3e0 -> FUN_1802bc670), a6 per layer (50.0, 0.0 for the last layer under param_4 and near-floor horizontal layers), the write order, the frame FUN_1801b28c0 and mccore's TessellatePolygon (ear clipper, 3 tests) ported in viewer/mc_rawmodel.h, rawmodel_oracle.sh 9002 tessellations / frames / layers identical to mcmill.dll + mccore.dll; FUN_1801ae0e0 / FUN_1801afbb0 and the rb+ pass not reached (p9 = p10 = p11 = 0); still NOT DECODED for cam2d_area: the bounds S+0x90 / S+0xa0 per depth, param_4's source, the Z McHmm slices the model at; (g3) switch gen_arearough / cam2d_area once (g1) holds; (i) the candidate filter of
  FUN_1801af630 (+0x200 / +0x250 / group: taken as all, 3D per-level group [inference]); FUN_1801bfbd0; the frag +0xf flag writer.
  2026-12-10 (msurf-troch, area_mill.md 11.90): the --lmm licence stop is gone (LIC-1) but that harness runs mcmsurf's bnci_surface,
  not mcmill's Area Mill driver FUN_1802a1670, so it does not reach the trochoidal step. Read: the tmpCoreMill file chain (.raw ->
  EMM.tmp, .tmp kernel toolpath of 0x88-byte records -> Troch.tmp), the argument offsets, FUN_1802ce470's level loop (FUN_1802cf7f0)
  and FUN_1802cfe10's outline. Next: decode the 0x88-byte record, the .raw format (mcmill FUN_1801ae0e0 / FUN_1801afbb0 / FUN_1801b4b80),
  MutlConvertRawToEMMWithToolOffset, FUN_1802d1bc0 / FUN_1802d1060 / ZrestIsToolBuried / FUN_1802cefc0; then a peloader unit mode
  on a .raw + .tmp pair as the oracle; then the port. Page 1343 stays greyed, the refusal stays.
  2026-12-10 coordinator: build that harness mode (mcmill FUN_1802a1670 via its caller FUN_1802a5ca0's arguments, area_mill.md
  11.90 "The driver's entry"; LIC-1 answers logged), then decode / port the record and .raw formats, MutlConvertRawToEMMWithToolOffset,
  the burial map / ZrestIsToolBuried and the loop geometry; lift the refusal only with nothing inferred left. Commit per step. NOT STARTED
  beyond the entry map (the msurf-troch session ran out of room).
- **area-3 first level (2026-12-11, formats/area_mill.md 11.85)**: DONE: ExcludeFirstLevel + parents decoded and ported, area3d_first.sh. Open: OptiRough's first-level rule (cam3d_rough.c l.1579 vs mk l.89777 - no stored case); Core's first ramp start; area3d_first top0 order.
- **area-3 (2026-12-11, formats/area_mill.md 11.84)**: the merge blockers (a)-(d), 3D Area Clearance's multi-level order / LinkByZLevel / helix (area3d_order.sh), From outside with several
  chains, Dynamic's depth copies as groups DONE. OPEN: WeaveSubdivision; Area Mill air chains, stock-extended open chains and From outside containment (kernel mode 4, plan 0x1416);
  (Horizontal Area's order DONE 2026-12-11, 11.99; left there: 4 small pockets the DLL never cuts, Skip pockets 0x15f8 not read) the first pass's entry one entity too far (11.14); FUN_1801ae2d0 / FUN_1801ae890; small-tool ramps (D 3: 90 %).
- ISCAR HEM: ported on iscar-hem 2026-12-09 (formats/iscar_hem.md 7): tool manufacturer / IsVariablePitch read (libraries + parts), Tool
  page HEM / RCTF controls, CalcHemFeedSpeed, UpdateHemPrmsOnExit, HST combo 3242 / 3243, engine feed / rpm / stepover swap, machine
  max feed. Done after review: Save-to-defaults = UpdateLocalOp (made page only), the Tool Wizard "Manufacturer name:" combo, the project
  file keeps mfr / var_pitch. Open: the wizard's Add / Edit / Remove manufacturer buttons, the HST page Quick View feed / rpm,
  the asterisk font, a Mastercam oracle with an ISCAR tool (none in the corpus), the .mcam TlMgr entry of a new tool (TlCoolant
  21 i32, TlToolMill discarded bytes, model blob: NOT DECODED - iscar_hem.md 6).
- Tip comp 1310 on 3205: DONE 2026-12-09 - live on 3205 / 2784 (rec 0x2f8 honoured, picture 1359 = 0x6464 Center / 0x6465 Tip from
  HST2DCutParametersPageBase::InitPage l.229725). Decoded: the 2D HST generators call set_heights directly, never the tip wrapper
  FUN_18020d560 (heights + D/2), so the only effect is the NCI 1013 flag (nci_write.c tip_comp, already from the record). Area Mill's
  page 379 not confirmed to share that base - left greyed. Scene dyn_tipcomp. The Toolpath Type page's style list 25468 and picture 2201:
  DONE on hst-dialogs 2026-12-09 (scenes dyn_type_style / dyn_type_tree; Blend Mill item says NOT PORTED until its engine).
  - Blend Mill (style 4): ported on hst-blend 2026-12-09 (viewer/cam2d_blendmill.c; formats/hst2d_blend_mill.md 11), Unverified - no
    Mastercam NCI. Open: the 0x1239 comp_to_tip consumer, HEM override, non-Top planes, point chains, chain sync, the 3418 DDV range; an
    oracle part (a Blend Mill op saved by Mastercam with its NCI) would verify everything.
  - 2D HST finish passes FUN_180094540 (branches hst-finish 2026-12-09 / hst-finish2 2026-12-10, formats/hst2d_finish_passes.md): decoded for
    Peel / Dynamic / Blend / Dynamic Contour callers; **ported for Blend Mill** (bm_finish), **Peel Mill** (peel_finish: +0x340 walls from
    PreparePockBoundsPeel l.8243-8714, the group via FUN_18029f830 / OutputMotionToBnci; scenes rt_peel_finish*) and, 2026-12-10,
    **Dynamic Contour** (dc_finish + FUN_180045770's links, the 0x1290 = 0 skip rule l.49907-49927; page 3301 live but comp 0x5d0;
    scenes rt_dctour_finish*). 2026-12-10 also: Keep tool down 0x8c8 (FUN_180053e70 ported for Blend, no effect for Peel / DC), the
    finish blocks' overrides in their 1002 (Blend rpm 0x14c0; DC rpm 0x14c0 + feed 0x14b8; Move.dent 8 / 16), FUN_180094f20's catch
    (a failed pass fails a DC op), Depth Cuts 0x868 / 0x891 taken from the dialog for Blend / DC (hst_record patches only >= 0x1228).
    Open (refused, NOT DECODED): finish leads (FUN_180051990 with 0x8f0), Control / Wear comp codes, records 0x14b0 / 0x14c8; Peel:
    spindle override 0x14c5 (group sof blocks not written by the Peel port), side offsets in several pieces, several wall-stock pieces,
    partial end entities; DC: the roughing ctour after a finish pass is linked per FUN_180045770 (plunge_move to its first cutting record's
    end, 2026-12-10); the rapid-run links inside a roughing stay the DC roughing port (mcce_moves) as before; DC NCI save stays gated
    (NS-1: the per-pass section starts of the roughing are not decoded); the LinuxCNC post writes S at a mid-op rpm change (POST-S1). Peel record 1 (the rapid to the pass start) decoded 2026-12-09 (gr_lin_mill
    l.9686-9690) and kept as a translate rapid. Blend Mill solid chains: Solids-mode chains (OCCT / XT edge curves, cui_sldchain.c) now
    allowed per FUN_1801ba4c0 l.306338 + chain_it_sync param_6 = 0 (scene rt_blendmill_sld); file-loaded "Solid Chain" records (solid_idn > 0,
    the xt_top_loop correlation) stay refused unless resolved (below).
    - 2026-12-09 stored "Solid Chain" resolver (formats/mcam.md "Solid chains", resolver paragraph): DONE - SldToolPOp chain lists parsed
      (sldtoolp.c), the op by link = TP_BND +0x9c (now written back from Chain.solid_link), ExtractToolPChainInput's face path (one chain per
      loop, sld_loop_to_chain's fin walk) over the XT face (sld_face_of_pick) with occt_edges curves: cam_solid_chain_loops /
      cam_solid_chain_apply; Dynamic takes the resolved loops, Blend / the one-chain ops take a one-chain resolution, the correlation stays
      otherwise. cam_cli sldchains dumps it. Corpus: nothing resolves yet, no golden changed.
    - DONE 2026-12-09 (user decisions SLD-EDGE-a / -b / SLD-K): edge picks through the replay + an edge fingerprint map (ours), the face map's
      fallback tolerance (buckle-v6/7/8 op 31 now resolve: 3 chains per solid, Dynamic p95 0.000 through the fileop path), K chains per stored
      header (Chain.solid_sub; save writes the header only; the Chain Manager shows one row per header and moves / deletes its group).
      Direction: add_curve_to_chain's entry-end rule (chaining.md correction) with the PK fin order [inferred] - the chains equal the old
      correlation's loops (order, start, direction) on buckle.
    - OPEN: loop inputs (+0xd0): ps_get_loop_from_edge's face = ps_get_edge_faces' order, NOT DECODED (prb_edit op 1 refused); edge picks of
      ops version < 0x19 (no replay: prb_edit op 6 refused).
      2026-12-10 (leftovers): still NOT DECODED. ps_get_edge_faces (mcgeomsld 0x180048cf0) is PK_EDGE_ask_faces (face[0] / face[1]; one face
      with > 1 fin -> both the same), so the order is Parasolid's (pskernel.dll, third party). The pskernel oracle of
      formats/solid_ps_oracle.md (tools/peloader/ps_oracle.c) is not in this repo's history; building one is the only way found to observe
      the order. SLD-EDGE-a / -b do not cover either case. Question SLD-LOOP-1: build the pskernel harness (LIC-1 allows its licence
      answers) to read PK_EDGE_ask_faces' order, or accept a stand-in (e.g. the XT EDGE.halfedge fin's face first, ours) for op 1; op 6
      needs a stand-in for an edge pick without history (none approved).
    - OPEN: core_ui cui_sldchain.c loop_chain (interactive Solids-mode chains) still uses the old direction reading (outer clockwise); align it
      with the entry-end rule (goldens of the sld chain scenes will change).
    - OPEN: the Chain Manager's solid children (AddSolidChildrenToTree FUN_180200540), solid reverse (FUN_180209dd0) NOT DECODED: a resolved
      stored Solid Chain is not reversed there.
  - Mask on Arc (greyed): DONE on drill-pmgr.

## 2026-12-05: probe-dlgpost - Probing dialog gaps + posting decode (branch probe-dlgpost from master e440411f, not merged; formats/probe.md 16, probe_post1.md 1.6 / 2.4 / 2.5 / 5 / 5.3; PENDING PRB-30..PRB-33)
- DONE (b1fd1df5): PRB-9 - the stage-1 op data = SaveOperation's "v26" text. PRB-10 - the header's CS manager lines decoded (UpdateWcs,
  fixMatrix, Matrix33::OrthoNormalize(2), put_Origin / SetTransformationMatrix, CprgCSManager::Save) and written
  (viewer/mp/nci_ascii_probecs.c); the Wine harness does the same UpdateWcs (GetPlanes order, Tplane default, Ex2's open CS
  transaction waited for). Oracle (probe_post1_test.sh vs golden/probe/exN/stage1.nc): header 25 / 25 + 24 / 24 texts identical;
  op data 4 / 5 + 5 / 6. PRB-11 confirmed (DB text + splitting identical).
- DONE (8b2aa660): mcpost probe items decoded (tool list probe entries / queries, wrtt probe branches, comment_probe$ return 2, ReadNci +0x24da,
  the past-the-end record); ported: wrtt 1056 (skip with 0x20000 / pcomment_probe$ with 0x40000), comment_probe$ return 2 clears
  the one-shot no_spc$. Haas NC of Ex1 / Ex2 unchanged.
- DONE (8b2aa660): Probing dialog - string editor (edit flags & 1, ANSI filter, the Update 0x15 / Toolsetting 0xb invalid characters, 500
  characters), TOLERANCE editor (upper / lower with the 1e-4 change test and the swap, GD&T value), Apply enabled with no action (no
  handler in Mastercam), Help documented (MCProbe.chm context 101; disabled, PRB-32). Load step: Update 0xb == 5 for Point / Arc /
  Web-Pocket (axis flags, read-only states), 0xb == 1 read-only states, the Cycle copy where it changes nothing.
  Oracle (probe_edit_test.sh, 14 new Wine cases in probe_dlg_cases.txt): 13 / 13 moves MATCH, saved text 12 / 13 (the 13th: an Update
  naming a Plane, refused by our load step). All 56 cases: 35 / 35 MATCH, saved text 34 / 35.
- Goldens: stockplanes prb_edit (tolerance rows no longer "(read-only)", the old pdset:19=1 now refused for its format), new prb_edit_tol
  / prb_edit_str.
- TODO: Update naming a Plane (Plane slot 75 FUN_18012c650 regenerates the Plane at load; its property rewrites 0x10 / 0x11 / 0x13 /
  0x24..0x27 partly NOT DECODED) - stays refused for 0xb 1 and 5. The CS-manager part of 0xb == 5 (GetRotationAngle of the CS 0x1d
  names) and FUN_18003cd40 (the WCS text of a CS name) for the Cycle copy. Statement +0x44 (cf. probe.md 15.11).
- TODO: the "..." pickers (probe database for Cycle 0x9, CS selection for Cycle 0x29 / Update 0x1e / 0x20), GD&T type / material menus,
  leaving the Default / None tolerance state, the tree's label composition + icons (bitmap 104), the help pane's text table (CprpInfoViewer)
  - all NOT DECODED / not ported (PRB-33).
- TODO (posting, mcpost): the tool list's probe skip for first_tool$ / next_tool$ (Mastercam Ex1 first_tool$ 22, ours 1; Haas does not
  output it); the past-the-end record for every pending comment / parameter (non-probe posts); comment_fx mode 6; who sets tool-list
  flag 0x1000. UpdateWcs(true)'s machine axes (PRB-30). PRB-31 (op text after a load without generation).
- Suites vs rg_m31: op 91/858, misc 5/163 (the same DIFF sets as rg_m31), ui_text_check 36 (the same 36); probe_data / probe_moves / probe_post1 / probe_nci / probe_record / probe_newop / probe_newstmt / probe_newop_rec pass; probe_edit 56 cases 35 / 35 MATCH.
## 2026-12-05: sld-impat - Solids > Impression ported, Manual Pattern decoded (branch sld-impat from master 263093eb + mp-colors a75dd8f4, not merged; formats/solid_pattern.md "Impression" / "Manual Pattern"; PENDING SLN-10..SLN-14)
- DONE: Impression (ribbon 53589, FT SldImpression): chain (checks sld 657 / 508), body / face pick, depth from sld_find_extreme, prism minus
  the solid, the piece at the help point kept, a new brick "Impression" (one undo step, saved as one SldBodyOp). core_ui cui_sldimp.c,
  kernel sld_modelprep.cpp mpk_impression / mpk_extreme / mpk_face_uvmid; closed-form scenes imp_* in the solid suite.
- DONE: tools/sld_hist.py reads SldPatternOp (rd_pattern): 18 / 18 corpus ops read to the end.
- TODO (SLN-14): Manual Pattern port (decoded: instance picks FUN_1801b3c90, transforms FUN_1800e41f0, validator 2054 / 2055, SldPatternOp
  layout); button 53592 stays greyed.
- TODO (SLN-10): the Solid Selection dialog 1413 (Body / Face / Edge toggles) for Impression's pick.
- Suites vs rg_m31: solid 2/425 (rg_m31's 2 + 8 new imp_* goldens blessed), srf 0/141, wf 1/558, misc 5/163, rt3d 0/17, sld_color 0/1,
  ui_text_check 36 (the same set), parity_check OK (Impression now on).

## 2026-12-04: integration int-m28 (master f61bfa7c, tag v0.2.0) - follow-ups
- Merged: model-quickwins2, analyze2, srf-fillet, sld-xform-edit, model-prep, tabw-harness, lathe-cutoff4, lathe-parthandling4,
  tool-archive-write. rg_m28 vs rg_m27: every failing set identical, oracles3d identical.
- TODO (ui_text_check, rg_m28/ui_text_check/new_1.txt, 31 new): Analyze 2D Area (cui_anarea.c / anmeas dialog) - the "Make Center of
  Gravity Point" button clipped (needs 140 px, has 52) and five result edits 3-9 px narrow for 11-12 digit values; Lathe Chuck
  (lmisc) - "Custom Parameters..." button clipped (132 vs 108), Final / Original Position labels 1 px short; Custom Parameters
  (lmisccust) label rows flagged. Fix from the dialogs' resource sizes (no invented layout).
- TODO: wire tool_archive_delete_by_mgroup (tool-archive-write) into mcam_saveops.c mga_apply + cui_grpprops.c mg_group_delete (MG3-1).
- Next batch: tpm-delkey-group (Delete key on a group row), srf-next / sld-next / draft-next (agent branches started 2026-12-04).
## 2026-12-04: tpm-delkey-group - the Delete key on a group row (user: "I still cannot right click and delete" machine groups; branch tpm-delkey-group from master bbec6563; formats/align_ops.md 1.2)
- Finding: the right-click's group delete is Groups > Delete (works); the top-level Delete (3566) is greyed without selected ops - as
  Mastercam's OnRclick (opmanager_menu.md: ops<1 or sel<1 greys 3566). Not changed.
- DONE: OnDeleteKey step 7 - the Delete key with a group row current deletes the group when it has no ops (DeleteGroup's refusals
  3823 / 3824 kept). Scene mgs_delkey blessed (stockplanes).
- TODO (NOT DECODED): does a click on a toolpath group row select the group's ops in Mastercam (Selchanged -> SelectGroup)? Ours:
  sel = -1 (no op_selected), so Delete on a group with ops does nothing unless ops were already selected.
## 2026-12-04: draft-next - Drafting > Leader, Witness Line, Regenerate > Automatic (branch draft-next from master f61bfa7c, not merged; formats/drafting/notes.md 11, dimensions.md 7; PENDING DN-1, DN-2)
- DONE (c8396ef9): Leader (FUN_18003caa0, the ribbon's segmented mode) and Witness Line (FUN_1800408f0): DfCreateLeader /
  DfCreateWitness records (draft_note.c dn_make_wl), undo, save (aPoint slot tokens -> eptrs), project line NOTEW. Oracle
  draft_wl_test.sh: corpus 205 W_ID, DIFFER 0 (58 EQUAL, the rest explained as older-release bytes); app-made 6 / 6 EQUAL. Scenes
  note_leader_seg / note_leader_free / note_witness.
- DONE (991d6a7d): Regenerate > Automatic (DfRegenAuto toggle + DfCheckForRegen(false); cui_dim.c dim_regen_auto_cmd). Scene dim_regen_auto.
- Suites (991d6a7d) vs rg_m28: dim 0/93 (91 + 2 new goldens), note 0/41 (+9 new), wf 1/558, misc 5/163, cad 3 failed - the same
  failing sets as rg_m28; ui_text_check 36 (the 36 known).
- TODO: Regenerate All / Select / Validate (decoded: dimensions.md 7; NOT DECODED: the failure dialog FUN_1802fc570, the note
  regeneration FUN_180304c80; DN-1). The Automatic check mark (DN-2). Leader rubber band, aPointTestForSolid, AutoCursor kinds
  other than P / 1 / 2.
- TODO (not started, greyed): Cross Hatch, Smart Dimension, Multi-Edit, Break Into Lines, Ordinate Window (entry points listed in
  dimensions.md 7).

## 2026-12-04: sld-next - Solids From Surfaces, Thicken, sheet bodies in the XT writer, Remove Faces enabled (branch sld-next from master f61bfa7c, commit ba29f25d, not merged; formats/solid_from_surfaces.md, solid_thicken.md 4, occt_xt.md 12, model_prep.md 7; PENDING SLN-1..SLN-6)
- DONE: XT writer sheet bodies (viewer/occt/occt_xt.cpp; occt_xt.md 12): body_type 3, void region, one shell per OCCT shell, faces on both
  sides, laminar edges with dummy fins. Oracle: the 16 WORM GEAR SldBodyOp sheets (X9 + 2017) round trip 16 / 16 (area rel. diff <= 4e-15,
  valid); xt_canon of the 8 2017 copies: topology equal.
- DONE: MP-8 resolved - Model Prep Remove Faces runs; its sheets save / reopen (scene mp_rmface re-blessed: area 8000 kept).
- DONE: Solids > Create > From Surfaces (sld_do_stitching decoded: selection filter, panel struct / defaults, StitchSurfaces, the bad-body
  yes / no, dispose, laminar-edge curves; kernel mpk_stitch on OCCT sewing; command cui_modelprep.c MP_STITCH). Untrimmed NURBS surfaces and
  sheet solids; result saved as a brick (SldBodyOp). Scenes fs_block (12000.000000 exact, 6 / 12, save / reopen, undo / redo), fs_sheet
  (2600 area, 4 curves, Blank), fs_checks (sld 2046 / 2047); viewer/mp_kernel_test stitch cases (box, 5 faces, gap vs tolerance).
- DONE (partial): Solids > Modify > Thicken (MP_THICK -> cui_pedit.c pe_thicken: a SldThickenOp appended to the sheet's history, replayed with
  names). Scene thk_rmf: 10000.000000 exact, records = WORM GEAR's pattern (4 x 0x1a, 4 x 0x19, 4 x 0x2f, 1 x 0x31), saved .mcam / reopened with
  Body + Thicken; thk_rmf_both: Direction 2 (15000), sld 875 on a closed solid.
- DONE (fix): Model Prep picks on a session body kept only the last face (the body was taken again on every pick).
- Suites vs rg_m28: solid 12/384 before the bless = rg_m28's 2 (ex_save / ex_save_edit .mcamui) + mp_rmface .txt / .sldhist (MP-8: the sheet is
  made and saved now - re-blessed) + 8 new golden files (fs_block, fs_sheet, fs_checks, thk_rmf, thk_rmf_both - blessed); srf 0/129, wf 1/558
  (bbox_cyl_pushpull, as rg_m28), misc 5/163 (the same 5), rt3d 0/17. viewer/mp_kernel_test all ok.
- TODO / NOT PORTED: Thicken of B-surface sheets (OFFSET_SURF writer, SLN-4) and multi-face sheets (names NOT DECODED), Thicken edit / Both;
  From Surfaces on trimmed / non-NURBS surfaces (SLN-2); the panels (SLN-1). Not started this run: Impression, Manual Pattern, Drawing Layout,
  Split Solid Faces, Find Features / Modify Feature / Modify Fillet, Optimize / Repair Small Faces, Disassemble / Position, the Colors,
  MP-1..MP-7, the solid_xform.md leftovers (non-uniform scale, session solids, Boolean / Pattern / Sweep / Loft on part solids).
## 2026-12-05: dim-accuracy - dimension regeneration vs Mastercam 2017 (branch dim-accuracy from master 263093eb + draft-next3, not merged; formats/drafting/dimensions.md 13)
- DONE: DLL oracle tools/tests/draft_dregen_test.sh (peloader --dregen: mccore FUN_1803042b0 on each record); the 465 draft_regen_test
  DIFFERs classified (dimensions.md 13.3); DraftGlobalsFromDim + FUN_18030af70 clamps ported (dc_globals_dd / dc_fa_from_dim): NEITHER
  245 -> 31 of 1181; comparator masks wl+0x90 (52 records). draft_regen_test 532 / 236 / 413 before and after (same comparator).
- OPEN (NOT DECODED / not traced): CREATE_Relief_Groove #826 (lathe view: text mirrored about the dimension's midpoint), CREATE_ARC #265
  (text +1.0, 2 leader points for 4), WEDGE WITH ARC #299 (ap1).
- OPEN (oracle): the jogged CAVITY ordinates (DLL gives 2 leader points), CPLANE-NORMAL #32 / #33, BARRELCAM DRAWING #30941, CONICAL
  HELIX DRAWING #3698, CREATE_LINES #13, WEDGE WITH ARC #302 / #303: app = stored, the DLL run differs - an input the hooks miss.
- NOT PORTED: FUN_180308a70's font-index check (FUN_180365e60), the line-style globals DAT_1812ab030..034 of FUN_18030af70.
- 190 records (class D) are not reproduced by mccore 2017 itself (stored by another version / the creation path): Mastercam's
  behaviour, nothing to do.
## 2026-12-05: draft-next3 - Drafting > Break Into Lines ported; Multi-Edit, Cross Hatch, Ordinate Window decoded (greyed); Smart not started (branch draft-next3 from master e440411f, not merged; formats/drafting/dimensions.md 8, 9)
- PARTIAL (greyed): Multi-Edit (0x9485): the flow is decoded (dimensions.md 8), but it opens the Drafting Options dialog (mccoreres 280 +
  pages 306 / 308 / 310 / 312 / 314, 214 controls) in its multi-edit mode, whose page DDX / enable logic is NOT DECODED / NOT PORTED.
  TODO: decode CfgDimX_dialog's pages, then port FUN_180050580 + DfRegenMultiEdit; the second question string of FUN_180302cf0.
- DONE: Break Into Lines (break_draft_XH_CD): viewer/draft.c store mode + cui_dim.c dim_break_run, one undo step. Oracle
  tools/tests/draft_break_test.sh vs mccore save_draft_as_geo (peloader --dgeo): 2456 records EQUAL, 0 DIFFER, 10 SKIP (part views);
  value texts 746 / 746. Scenes dim_break, dim_break_all, dim_break_note, dim_break_none (new goldens).
- NOT DONE (greyed): Cross Hatch - decoded down to fill_hatch (dimensions.md 10); FUN_1808ed650 (the line generator), the pattern
  file hatch8.dat, dialogs 455 / 563 and XH_ID / CD_ID entities in the app remain. Ordinate Window - flow decoded (dimensions.md 11);
  dialog 2533's DDX, the placement helpers FUN_18003aaa0 / FUN_18003ae40 and the prompt strings remain. Smart Dimension - not started
  (create.md 11). PENDING DN-5 (unported drawing cases kept unbroken), DN-6 (selection mask).
- TODO / NOT PORTED: Break Into Lines of cross hatch / copious data (no such entity in the app yet), the selection mask, the Esc
  between entities; the text strokes are not DLL-checked (the peloader run has no CDrawString fonts).
## 2026-12-05: draft-next2 - Drafting > Regenerate All / Select / Validate (branch draft-next2 from master d0bf6ce0 + draft-next 162a7c47, not merged; formats/drafting/dimensions.md 7.3; PENDING DN-3, DN-4)
- DONE: decoded the failure dialog CNoRegen (FUN_1802fc570 / FUN_1802fa2b0, mccoreres 2610), FUN_1803046c0 / FUN_1803047c0 /
  FUN_1803047d0, the note / label / leader regeneration FUN_180304c80 (DfRemoveMTID, mTableCopyNote, DraftGlobalsFromNote, the font
  compare FUN_180302e20, FUN_180303a80's dropped 5th argument), and the end message's third counter (cleaned, DAT_1813d8cdc - DN-3).
- DONE: ported All / Select / Validate (cui_dim.c df_regen_db / dfr_note / rg_dialog, Qt hook_noregen_dialog, selection run SR_DFREGEN,
  one U_DRAFTEDIT undo step that now also restores notes). Scenes dim_regen_all / _select / _validate / _note / _fail_off / _fail_keep.
  Oracle draft_regen_test.sh (390 corpus parts): notes 1163 / leaders 122 without an unexplained difference; dimensions 1181: EQUAL
  488, NEAR 228, DIFFER 465 (the shared dc_calc_* engines; dimensions.md 7.3).
- TODO: the dimension regeneration engines' remaining differences (text placement, leader layout, the +0x7a2..+0x7a9 mode words) - one
  list with draft_create_test's. Config 15006 result marks; the selection mask 0x70 of Select; the entity drawn in the selection colour
  while CNoRegen is up; Automatic (rg_pass) and a Move still do not regenerate / re-point notes (df_change_eptr for notes NOT PORTED).
- Suites (52d2f4c2) vs rg_m28: dim 0/102 (93 + 9 new goldens), note 0/41, wf 1/558, misc 5/163, cad 3 failed - the same failing sets;
  ui_text_check 36 (the same 36).
- PENDING: DN-3 (show Mastercam's real cleaned count - implemented), DN-4 (a regenerated note keeps its memory-table ids -
  implemented).
- NOT DONE this branch: Cross Hatch, Smart Dimension, Multi-Edit, Break Into Lines, Ordinate Window - not decoded further (entry points
  in dimensions.md 7; Multi-Edit's regeneration DfRegenMultiEdit @180303750 and its de-associate question FUN_180302cf0 are in
  decomp/draft/regen_note.c).

## 2026-12-05: mp-colors - solid face / feature colours, Model Prep > Color (branch mp-colors from master e440411f, not merged; formats/model_prep.md 11; PENDING MP-18..MP-22)
- DONE: face colours read (XT CNC/mcColor, xt_mesh.c xt_face_colors; records b2c / b2d; op +0x40 / +0x41), shown (scene.c, the three
  SldGetFaceColor tiers), patched (xt_set_face_colors), saved (an XT solid's cedit rewrite; a brep brick's XT + op copy + records,
  sld_color.c sld_brick_colors), carried by Remove History, kept in the project file (SOLIDCOL / OCCCOL).
- DONE: the four Color commands (cui_mpcolor.c): Clear All (tree row or picks), Change Face (panel sld 896, Set / Remove, colour button,
  OK / OK+New / Cancel / Enter), Clear Feature / Set Feature (face pick or op row); one undo step per apply (MP-18). Ribbon + Solids
  manager menu. Scenes solid_scenes.txt mpc_* (8). Oracle sld_color_test.sh: 135 / 135 coloured faces = records, 51 / 51 face by face,
  patch round trip 11 / 11, brick writer 8 / 11.
- TODO: colours through the Model Prep kernels and regenerated histories (MP-19: BRepTools_History / FUN_1802662c0); session bodies
  (MP-20); history solids the replay does not name (MP-21, widen sld_names); Shift / Ctrl-click fillet chains, double-click features,
  Ctrl+A in Change Face (NOT DECODED); edge colours (FUN_180041940) not written; the 2018 XT schema (Parasolid 29+) to read 2018 parts.
- Suites (f0891af1) vs rg_m31: solid 2/417 (the same ex_save / ex_save_edit; +13 new mpc_* goldens), srf 0/141, wf 1/558 (the same
  bbox_cyl_pushpull), misc 5/163 (the same set), rt3d 0/17, ui_text_check 36 (the same 36; the new panel adds none).

## 2026-12-03: mgroup-switch3 - group delete follow-ups (branch mgroup-switch3 from cba8103b + master 83ae9e08; formats/machine_group.md 7.6 / 8; PENDING MG3-1)
- DONE (1): the "Delete group and all operations in the group?" branch: only a locked group (op_group +0x1ab8, set by
  MtMiscOpMgr::MakeOperations for the Mill-Turn misc ops' toolpath group) - Yes deletes its ops for good, No nothing; any other group
  with ops is refused (3823) as before (8.3). message_box_yes_no_str swaps text / caption. Scene mgs_delete_lock.
- DONE (2): a lathe root group's six component LBDRY records are deleted with it (FUN_180040190); UnDefine* are display only. Scene
  mgs_delete_lathe.
- DONE (3) decode: the tool-system +0x248 call = DeleteByMachineGroup (the group's part tool assemblies). MG3-1 answered (port it):
  branch tool-archive-write writes tool_archive_delete_by_mgroup(...); TODO: call it from the hooks in cui_grpprops.c mg_group_delete
  and mcam_saveops.c mga_apply after that merge.
- DONE (4): the arrow after a root-group delete: the last root group before it, else the first after it (disassembly; 8.1 step 4).
- DONE (5, item 2): 7.6 - the machine / control rewrite follows the sheet's OK only (also for a group no longer active: MGREC 5th
  field / GRPOK); a tree rename no longer rewrites them (OnEndlabeledit writes the name only).
- Suites (833a4b5b) vs rg_m23: misc 5/150, wf 1/545 identical sets; fileop 0/205; op 95/822 (rg_m23 91): ours-only l{cut,drl,fin,thr}_project
  .mcamui = the new GRPOK 1 line (the sheet was OKed, 7.6) - re-blessed; stockplanes 26/201 (rg_m23 18/173): gp_mppost_files /
  gp_mppost_off / gp_project_newpart / gp_project_part .mcamui (GRPOK 1, re-blessed); gp_tree_name / mgs_bracket4 / mgs_stock saved
  parts: a tree rename no longer rewrites the control pages (ASSOC 24) / components' stamps (ASSOC 12 +0x2a8) (7.6, re-blessed);
  new mgs_delete_lock / mgs_delete_lathe blessed.
- DONE (coordinator 2026-12-04): mgs_arrowtop_x9.mgs_atx.mcx-9 differed between runs in the new op's NCI -2 record +0x24 (bnci_wr_sos
  @180097170 copies the op ent's +0x30 save time; mcam_norm.py zeroes only ent +0x30 / TP +0x70). mcam_saveops.c save_time(): the
  save's record time goes through MCAMUI_TEST_TIME as nciw_eos_time does. Two runs byte-identical; golden re-blessed (only that
  4-byte field changed, now 1700000000). No other golden part holds a run-time -2 record (scan of ~/mastercam-re/regress/golden).
- TODO: MG2-6 (kept: recommendation "keep until asked"); the rest of MG2-9 (post text OMsetPostText, ShowCurrentLatheBoundaries,
  coordinate display, a slot plane the part lacks) - not started.

## 2026-12-04: model-quickwins2 - Turn Profile profile planes, BreakAtMidpoint, Slice, OK / Apply enable (branch model-quickwins2 from model-quickwins e99eabca + master fd46ba45, not merged; formats/interfacial.md 14.10; PENDING QW-2a, QW-3a, QW-4a, QW-4b)
- DONE QW-2: an axis off Top's X axis: CSpinBdryArcFitter::DefineNamedView (1800e1fb0) finds the plane (GetPlanes 1802b7530,
  SearchPlanePtr(Matrix33, P3D) 1803fd370) or adds one (Plane(M, P, 0) + MastercamPlanes::Add), its view (GetShortViewNo 1803e0b30 ->
  FindView 180428d00 / AddMCView), SetActivePlane(0, ProfileView), the axis rewrite of FUN_18020de20, FUN_18021ef60's depth after
  the converter; ActivePlaneSaveRestore 180436200 / Restore 180436fb0 put the C-plane back. Scenes wf_tprof_yaxis (was
  _axis_refused), wf_tprof_newplane, _newplane_apply.
- DONE QW-3: BreakAtMidpoint (mccadutil 18004b960) for lines / arcs (FUN_18004c400 / FUN_18004bca0 mode 2, find_view_from_ent
  1800151b0, find_view_orth_k 180015c80, t_on_line / t_on_arc). Scenes wf_tprof_break_line / _break_arc.
- DONE QW-4 Slice: FUN_18006f480 -> FUN_18006f2a0 (slice_sel_surfs_with_a_plane via cui_slice.c sl_slice_selected, FUN_18006ef50,
  FUN_18006f540 with s from asm 18006f58b). Scenes wf_tprof_slice_cone / _lower / _arc_full / _arc_upper.
- DONE item 6: the OK / Apply enable decoded (FUN_180072e50 / FUN_180072d50 = EnableWindow of items 0x3021 / 1; FUN_180073fd0,
  FUN_180072840); cui_ifk.c already behaved so (comment no longer "inferred").
- Goldens: wf_tprof_* / wf_silb_block blessed (new scenes; the fit / planes dump lines and " vw" on the ent lines).
- Suites vs rg_m25 (master fd46ba45 merged; out in the session scratchpad qw2_rg): wf 1/558 (bbox_cyl_pushpull, as rg_m25,
  output identical; the 13 tprof / silb scenes pass), srf 0/126, chain 0/129, solid 2/335, op 91/838, misc 5/153 = rg_m25's sets;
  fileop 205 files identical; stockplanes 22/197 = rg_m25's 19 + gp_tree_name / mgs_bracket4 / mgs_stock, whose outputs are byte-
  identical to rg_m25's: the shared part goldens (~/mastercam-re/regress/golden/stockplanes) were re-blessed 2026-12-03 23:59, after
  rg_m25 ran (23:22). Nothing re-blessed for them here.
- TODO (not done here): QW-4b solids / solid faces (Parasolid fitter path, run_mctutl_stitch) and a non-Top C-plane / WCS at the
  start (mucbTransformStl); QW-2a non-zero active origin (PlaneSearchFilter::Search 1803fd460, CreateTempPlane 1804368c0); QW-3a the
  spline helper FUN_18004c9c0; QW-H1 / H2 / H4 / H6 (the remaining duplicate matchers, EntIsAssoc codes 1 / 3 / 5 / 6, Blank on
  drafting / solids, Advanced Duplicates, Undelete Entity); QW-1 (c) MCCECalcOffset's core for the offset check
  (tools/tests/ifk_offchk_oracle.sh still 207 / 300).

## 2026-12-03: model-quickwins - Turn Profile / Silhouette Boundary, Trim to Plane, Home Delete / Blank, qt.svg warnings (branch model-quickwins from master 4464beba, not merged; PENDING QW-1..QW-7, QW-H1..QW-H6)
- DONE Wireframe > Shapes > Turn Profile and Silhouette Boundary enabled (paritydump on): viewer/ifk/ifk_cmd.c (mucbMakeIffSiluetBndy on
  the ifk ports, now linked into the app) + viewer/core_ui/cui_ifk.c (the mccad dialogs 0xc14 / 0xc16); formats/interfacial.md 14.8.
  Offset check = the N13-1 substitute, measured: tools/tests/ifk_offchk_oracle.sh seed 1 300 cases, 207 agree / 93 differ (all
  differences open or oppositely oriented curves the DLL drops; QW-1). Scenes wf_tprof_cone / _full_apply / _axis_refused,
  wf_silb_block / _none.
- DONE Surfaces > Trim to Plane enabled (Plane Selection port for get_plane_info; scenes srf_trimp_cmd / _none / _apply; the
  command's result equals the trimplane build on the same plane).
- DONE Home > Delete > Duplicates (basic) / Non-Associative, Display > Blank / Unblank (cui_delhome.c, branch model-quickwins-home
  merged in; scenes home_deldup / home_blank / home_delnonassoc). Advanced Duplicates and Undelete Entity stay greyed (QW-H6).
- DONE qt.svg "Invalid path data; path truncated." x4 at startup: two Inkscape arcs with d="" in icons_oss/colors.svg removed;
  tools/oss_icons.py drops such elements when it copies FreeCAD icons; 0 warnings at startup.
- Suites vs rg_m23 (qw/rg1): wf / srf only the new scenes (blessed); chain, solid, op, misc, fileop (0/205) identical; stockplanes
  +1 gp_tree_name.gptn.mcx-9: the shared part golden was re-blessed by int-m24 (machine group switching, 2026-12-03 23:59) after
  rg_m23; this branch predates int-m24 - resolves on a merge with master, not re-blessed here.
- TODO: QW-2 (decode MastercamPlanes::Add / SearchPlanePtr for Turn Profile axes off the Top X axis), QW-3 (BreakAtMidpoint helpers),
  QW-4 (Slice, solids, non-Top planes), QW-1 option (c) with the MCCE offset decode; QW-H1/H2/H6 (home_tab_plan.md).
## 2026-12-03: mgroup-switch2 - group delete (user bug), new ops at a machine group's top (branch mgroup-switch2 from a92ded6d; formats/machine_group.md 7.5 / 8)
- DONE: user bug "after deleting one machine group the right-click offers only Undelete": Groups > Delete was greyed on another
  group's rows and never deleted. Decoded DeleteGroup @180395fd0 / DeleteGroupNode / DeleteMachine and OnRclick's enable rule:
  Delete on every group row; the delete buffer is purged first (Undelete has nothing after a group delete - Mastercam keeps no group
  undelete); 3824 for the last machine group, 3823 for a group with ops; the group + direct children go with their machine / control
  records; the arrow moves (8.1). Ported (8.2); scenes mgs_delete / mgs_delete_x9.
- DONE: 7.5 - a new op with the arrow at a machine group's top makes a toolpath group under it (SetDefaultOperationGroup); scenes mgs_arrowtop(_x9).
- TODO (NOT PORTED, 8.2): the +0x1ab8 Yes/No delete-with-ops branch; lathe UnDefine* on a lathe group delete (stored boundaries stay);
  tool system slot 0x248 on delete (NOT DECODED); Rename of another machine group's toolpath group.
- Suites (20ceadeb) vs rg_m22: op 91/808, misc 5/150, wf 1/545 identical sets; fileop 0/205; stockplanes 30/197 (rg_m22 28/173):
  the rg_m22-only gp_* / lmg / mg2 / mmg / rmg diffs pass (int-m22 goldens); ours-only mgs_bracket4 / mgs_stock / mgs_tramming:
  after another group's page the arrow is at that machine group's top, no toolpath group active (7.5) - re-blessed; the new
  mgs_arrowtop(_x9) / mgs_delete(_x9) outputs blessed.
- TODO (still on the list): (2) MD-3 rewrite for a non-active renamed / Files-edited group; (3) MG2-6; (4) rest of MG2-9.

## 2026-12-03: mgroup-switch - another machine group made the active one (branch mgroup-switch from mgroup-second 50e55ce1, not merged; formats/machine_group.md 7; PENDING MG2-8..10)
- DONE (MG2-4): the Toolpaths manager's rules decoded (Selchanged / MoveInsertItem / UpdateSystemFromGroup / OnRclick): a click on a
  row under an op makes its group active (arrow after the op; new ops go into that toolpath group); another group's page opens its
  sheet; Groups > Rename on another group renames it. Group rows / Properties / op rows do not switch (as Mastercam).
- DONE (MG2-3): per-group project lines (MGREC + MGH hex, MGACTIVE); every group's Stock Setup / Files / name round-trips (project and
  saved part, scenes mgs_*).
- DONE: Doc file lists every machine group (cui_optree.c op_doc_file; `*.docfile` outputs in stockplanes_compare.sh).
- DONE: MG2-8 answered (follow Mastercam): the project reopens with the last group active (MGACTIVE dropped; another active group's
  edits go into its MGREC record); a switch does not mark the document changed. Re-blessed mgs_* (explained in the commit).
- DONE (MG2-9 part): planes on a switch (SetGroupViews / SetActivePlane from the group_views; machine_group.md 7.3; scene mgs_planes).
  Still NOT PORTED: writing the group_views into the records, coordinate display, post text, lathe boundaries.
- DONE: master (3e49955f, Merge int-m21) merged (f0ed6fde). Suites after it (scratchpad mg2/suites4) vs rg_m21: op 91/808, misc 5/150,
  wf 1/545 - same failing sets, common failing outputs byte-identical; fileop 0/205; stockplanes 20/188: rg_m21's 18 common failures
  byte-identical, mg2_mill_lathe_router / mg2_project fail in rg_m21 only (its outputs equal the goldens master re-blessed in the
  int-m21 merge), mgs_switch.txt / mgs_active_project.mcamui differ = master's CD-5 (op patch 5d4=01, project line RP 1492; blessed
  before the merge) - re-blessed. ui_text_check stockplanes: 3 problems, all known edits (the post labels: SS_PATHELLIPSIS, above).
- DONE: master (4464beba, Merge int-m22 = mdef-read4 MD-2 etc.) merged (3dfa4a4a). Suites after it (scratchpad mg2/suites5) vs rg_m22:
  op 91/808, misc 5/150, wf 1/545 - same failing sets; fileop 0/205; stockplanes 27/188 (rg_m22 28/173): the 10 part goldens failing
  only in rg_m22 pass here (master copied golden_mdef-read4's parts into the shared golden after rg_m22); 9 new mgs_* diffs, all
  int-m22: new groups built from the machine definition file (MD-2: 'Mill Default MM' / post MPFAN.PST, router MPROUTER.pst, new
  machine / control ids and record counts, the MGH records' +0x1170 machine id) and the MD-3 control rewrite on OK (mgs_bracket4.mcx-9:
  group 1's two control page records, post / set paths) - re-blessed (mgs_switch, mgs_active_project, mgs_bracket4, mgs_planes,
  mgs_stock; the re-run byte-identical to the suite run).
- DONE (decoded, coordinator 2026-12-03): (1) the document's modified flag (machine_group.md 7.4): Mastercam's flag (mccore
  DAT_1813cad29, set only by db_has_changed) is not set by a switch nor by another group's sheet opened and OKed / cancelled except
  in conditional cases (a plane added, a group without a machine, buffered deleted ops, changed lathe components / stock); the port
  marks nothing (as before - now cited). Found on the way: EditGroupPropertiesDlg calls OMmoveInsertItemIntoMachineGroup before the
  sheet, so another group's page makes that group the ACTIVE one and it stays active after OK or Cancel (the port restored the
  previous group: fixed, mg_sheet_done removed). Re-blessed mgs_stock / mgs_tramming / mgs_mctest01 / mgs_bracket4 / mgs_planes /
  mgs_active_project: after `mgpage` the edited group stays active (groups / grpprops / mgtree / planes lines; mgs_stock's later stock
  edit 77 goes to group 1, MACHINE Mill in its project; mgs_bracket4's part: group 1 active at the save, so grp_patch's MD-3 machine
  rewrite stamps group 1's 8 component records +0x2a8 = 189). (2) Plane::GetTypes @1803daec0 decompiled (Ghidra): slot k = PlaneType k
  (0 Cplane, 1 Tplane, 2 Gview, 3 WCS) - the port's order, now cited (7.3).
- TODO: with the arrow at another machine group's top (its page, 0xe7f) the toolpath group new ops go into is NOT DECODED
  (GetInsertItemInfo @180379ca0; the port: the group's first toolpath group). F.mgov keeps a group's record only: a rename / Files
  edit of a group while it is not active does not carry grp_patch's MD-3 machine rewrite (its components' +0x2a8) - only the active
  group's does.
- Suites (2026-12-03, scratchpad mg2/suites3) vs mgroup-second's own (suites2, the same base): op 91/808, misc 5/150, wf 1/545,
  stockplanes 18/173 + 14 new mgs_* outputs (blessed; a second run 0/14) - failing sets identical, common failing outputs byte-identical;
  fileop 0/205 vs rg_m20. Vs rg_m21 (int-m21): the same failing sets; 23 op outputs differ in content and rg_m21's mg2_mill_lathe_router
  / mg2_project fail there but pass here - all from int-m21's other merges (master fd9e8147 CD-5 etc., not in this base; suites2 =
  suites3 byte for byte). Merge master once int-m21 is in it and re-run.
## 2026-12-03: ctour-tab-start2 - tabs over the start as Mastercam (branch ctour-tab-start2 from ctour-tab-start 0f6ef4ee, not merged; formats/contour_100_plan.md "Tabs over the path's start" 2026-12-03 ctour-tab-start2 part; user_decisions.md TAB-1..5 answered, TAB-6..9 PENDING)
- DONE TAB-1 the writer's t < tol record-1 test; tab list order = copies at the head then mccore sort_tab_list (0x18022a0f0) ported.
- DONE TAB-4 Vertical tabs (Partial / Full) walked as the writer meets them (cam2d.c cut_path_vtabs: back-feed to a start inside the
  last span, a tab on a record already left drops the rest, record-1 over record ends one move); also on open chains.
- DONE TAB-3 combined path wherever a span meets a lead: entry / exit point lines, per-record feeds (lead feed override), per-record
  z (lead heights), Plunge after first move / Retract before last move as FUN_180045770.
- DONE TAB-5 Tab Cutoff over the start (cut_tab_cutoff, bVar50 record-1 / carried-over-end paths).
- DONE checked: tab_nci_cmp 69 / 69, contour NCI list 169 / 171 (as master); existing rt_tab* goldens unchanged; new scenes
  rt_tabs_ovl_vert / _full / _cut, rt_tabs_start_cut / _pt / _ldz / _ldz_ramp (13 goldens). Suites vs rg_m24: op 91 / 837, misc 5 / 150,
  wf 1 / 545 failing sets identical; stockplanes 19 / 173 = rg_m24's set + gp_tree_name.gptn (date stamp: run crossed midnight; every
  run's file differs there) - rg_m24's 2 MISSING mgs_* are scenes newer than this base; fileop 0 / 205.
- OPEN TAB-6 move-for-move check against the writer oracle (tabw-harness 6d0abc3c) once merged; TAB-7 / 8 / 9 decisions.

## 2026-12-03: ctour-tab-start - Contour tabs over the path's start (branch ctour-tab-start from master 0eeb5193, not merged; formats/contour_100_plan.md "Tabs over the path's start"; user_decisions.md TAB-1..6 PENDING)
- DONE the tab writer's tab list decoded (FUN_180056be0 l.7754-7838, mcmill.dll 0x180056f00-0x180057217; mccore move_along_pock_bound
  0x1805e5070, FUN_1805e4cd0 closed test) and ported (cam2d.c tab_list / tab_ent_ends): a span over a closed path's start = the tab
  carried over the end + a copy from the start of width w - d; the record-1 case (l.9786-9822, l.9398, l.9571) for Partial / Full x
  Vertical / Ramp; leads are part of the writer's bound (open: no split), cam2d.c pass_tabs_leads. The user's case (rectangle,
  5 automatic tabs, one over the start) generates; scenes rt_tabs_start* in op_scenes.txt.
- DONE checked: tab_nci_cmp 69 / 69 stored tab contours (incl. the 5 over the start; buckle-v11 / v12 op 19's copy width now from the
  entity ends, 2.964 = NCI); the contour NCI list 169 / 171 as master (the 2 TOOL AXIS CONTROL ops as before).
- DONE suites vs rg_m23: op 91 / 824, stockplanes 18 / 173, misc 5 / 150, wf 1 / 545 - failing sets identical; common outputs
  identical except lcut_new / lcut_page (rg_m23 = master 83ae9e08 with lathe-cutoff3, newer than this base) and print_window's
  time-stamped file name; fileop 0 / 205 differ. Only re-bless: the 16 new rt_tabs_start* goldens.
- OPEN TAB-5: Tab Cutoff over the start still refused (read, not ported, no oracle).
- OPEN TAB-6: no Mastercam NCI for a Vertical / Full tab over the start or one with leads - make one in Mastercam (rectangle 100 x 50,
  FLAT END MILL - 10, 5 automatic tabs, chain at 50,0) to check rt_tabs_start_*.
- OPEN leads with heights / feed override / entry-exit points / Retract before last move with a tab over the start refuse
  (g_tab_why 12): the bound's records for those not read.
## 2026-12-04: lathe-parthandling4 - Mill-Turn misc engines, chain, group flag, Custom Parameters (branch lathe-parthandling4 from lathe-parthandling3 30025bfe, not merged; formats/lathe_part_handling.md 12; PENDING LPH-6)
- DONE: 922 +0x30 / 923 +0x28 / +0x38 and the 1020 computed (ProcessChuck, EjectPart, TransferStock, FUN_1802114f0); lathe_misc_test 14/14
  per part, 0 stand-ins. ClassEnt ASSOC 0x25..0x28 read; mdef_machine_read_ro (reference positions / machining modes skipped).
- DONE: in-session chain of new misc ops (lmisc_chain) and MiscOpComponentsOK on it; Stock Transfer group flag on save (+0x16dd / +0x16dc).
- DONE: Custom Parameters... (766, template 2540) in core_ui + Qt.
- LEFT: LPH-6 (transferred stock copy's scale byte); Select picks (wait for lathe-cutoff4's point pick), Chuck Position..., Diameter only
  1551 (NOT DECODED); Stock Advance tool stop / pull (home / rapid code, lathe-cutoff4); post text page 0x35 labels (part post text NOT DECODED);
  reference positions / machining modes in the machine read / write (no definition file on the disc has them; the Mill-Turn tutorial parts do).

## 2026-12-03: lathe-parthandling3 - component moves + stock-after copies (branch lathe-parthandling3 from ea914545, not merged; formats/lathe_part_handling.md 11; LPH-1..5 answered)
Done: user answers LPH-1..5 recorded; TransferBoundaries / TransferComponent / CalcChuckOffset / ChuckIsClamped / EjectStock ported on the
misc op's components; FillInDbEnt LBDRY writer + SaveComponentsToDb on save (new misc op: six copies, op +0xb40..+0xb84 / +0xb3b; the next
new misc op in the same save reads them); oracle `cam_cli PART lbdry-check` (2017 / X9 TUTORIAL #1 50 equal / 26 differ, lathe.mcam_8 6 / 2,
millturn.mcam_8 8 / 8: every difference a component the op changes or an old-writer k 0xfe record); scene lph_copies. Suites vs rg_m23:
wf / misc / stockplanes failing sets identical; op +3 (lph_flip / lph_chuck_repos: the save no longer notes the copies as not written;
lph_copies new) re-blessed; fileop 205 / 205 identical; the 9 lathe tests OK. Left:
- [ ] 0xd6 Stock Transfer's group flag op_group +0x16dd / +0x16dc (a group-record patch; noted on save).
- [ ] the in-session NCI (lmisc_gen) of a second new misc op reads the stored components, not the first new op's (only the save chains).
- [ ] Stock Advance Use tool stop / Pull stock rapids: needs the lathe home-position machinery (get_lhome_pos_sys 0x1800bf540,
      add_rapid_from_prev_pt 0x1800bdc90, SendLToolHome) - shared with every lathe op's start / end rapids (lathe.md 6.5).
- [ ] LPH-2 / LPH-3 engines: ProcessChuck 0x180210570 (CalcChuckUnclampDist 0x18020f810 / CalcChuckAutoClampDist 0x18020f3e0, MoveChuck,
      CheckChuckInStock), FUN_1802114f0 - traced, not ported (stored values kept).
- [ ] Select picks / TransferSelectedGeometry, Custom Parameters, Chuck Position, Diameter only (LPH-5) - not started.

## 2026-12-03: lathe-parthandling2 - misc ops, second part (branch lathe-parthandling2 from 4c000824 + master 4464beba, not merged; formats/lathe_part_handling.md 10; PENDING LPH-1..5)
Done: the reopened-project op name (cui_doc.c / cui_ops.c put_op: cam_op_type_label, as add_op_at; lcut_project / lph_project re-blessed:
"Lathe Face" -> "Lathe Cutoff" / "Lathe Chuck"); lathe_product_level_ok decoded (mastercam.dll 4050) and ported (LPH-1: the SIM taken as
Lathe / Lathe level); Chuck Clamp / Un-clamp / Re-position distances (CalcChuckAutoClampDist / UnClampDist, MinYDistB1ToB2, the machine's
chuck jaws via mdef_read); Stock Advance From stock face and the 1020 stock size on the right spindle; Tailstock Auto (TailstockMinX,
CalcTailstockZPos) in the generator and the page (EnableZPosCtrls / MapToDlg / MapToOp); scenes lph_clamp / lph_advance_right; lph_refusals
re-blessed (Chuck Clamp now made). Suites vs rg_m22: wf / misc failing sets identical; op +9 explained and re-blessed (lcut / ldrl / lfin / lrgh / lthr / lph_project: the op name; lph_flip / lph_chuck_repos: the save note text; lph_refusals: Clamp made) + 2 new (lph_clamp, lph_advance_right); stockplanes -10 (the goldens master 4464beba re-blessed after rg_m22 ran), no new failure; fileop 205 / 205 identical; the 10 lathe tests OK (misc 28 / 28).
Left:
- [x] (lathe-parthandling3) the component moves and their saved stock copies: traced (lathe_part_handling.md 10.4: SaveComponentsToDb 0x180110b60 / FillInDbEnt
      after TransferBoundaries / TransferComponent), NOT PORTED - an LBDRY writer (0x90 header + 0x78 per entity) and the moves on
      lathe_bdry.c (record conversions exported); group +0x16dc / +0x16dd for Stock Transfer.
- [ ] Stock Advance Use tool stop / Pull stock rapids (lwr_sof_miscops 20800 / 1002, add_rapid_from_prev_pt, SendLToolHome, get_lhome_pos_sys).
- [ ] Select picks / TransferSelectedGeometry, the Custom Parameters dialog (GetMiscOpCustomParams: its CBCGPDialog not read), Chuck
      Position..., Diameter only (LPH-5).
- [ ] Tailstock Auto is not exercised: no part on the disc has a tailstock (needs a Windows-made part).
- [ ] an oracle for 214..219 (a Mastercam part with each misc op and its NCI).

## 2026-12-03: lathe-parthandling - Lathe Part Handling / misc ops (branch lathe-parthandling from master 3e49955f, not merged; formats/lathe_part_handling.md 9; PENDING LPH-1..5)
Done: stored Mill-Turn misc ops 232 / 233 / 234 / 236 regenerated by the app (lathe_misc.c + nciw_misc_section, the lathe bnci_wr_l1016 / l1020
decoded): 28 / 28 sections identical (cam_cli lmisc-nci, tools/tests/lathe_misc_test.sh); new Lathe misc ops 214..219 (menu Misc Ops, the page,
checks, record, save / project / reopen; scenes lph_*; lph_resave: the tutorial with its 14 misc ops regenerated and exported still
matches 14 / 14). Suites vs rg_m21: wf / op / misc failing sets identical (op +6 lph_* new, passing), stockplanes -3 (mg2_* re-blessed in
int-m21 after rg_m21 ran), fileop 205 / 205 identical, lathe tests as rg_m21 (groove / groove_new fail there too). Left:
- [x] (lathe-parthandling2) CalcChuckAutoClampDist / CalcChuckAutoUnClampDist for the Chuck Clamp / Un-clamp ops; [ ] the Mill-Turn 922 +0x30
      (ProcessChuck), 923 +0x28 / +0x38 (FUN_1802114f0) still from the stored record (LPH-2).
- [ ] the tool-less rapids of Stock Advance (Use tool stop / Pull stock: lwr_sof_miscops 20800 / 1002, add_rapid_from_prev_pt, SendLToolHome).
- [ ] the component moves (TransferBoundaries / TransferComponent / MirrorCtour / TranslateCtour on lathe_bdry.c) and where they are saved
      (UpdateOpStock / SaveComponentsToDb after bnci_section: NOT TRACED); group +0x16dc / +0x16dd (Stock Transfer).
- [ ] the Select... picks, the geometry transfer (Save_ent_idns_ToOp, TransferSelectedGeometry), the Custom Parameters dialog
      (GetMiscOpCustomParams 0x1800ca3e0), the Stock Advance Chuck Position sub-dialog, TailstockMinX / CalcTailstockZPos.
- [x] (lathe-parthandling2) lathe_product_level_ok decoded (LPH-1 stays PENDING: the SIM), the right-spindle stock for GetSetupStockSize / PartMinX.
- [ ] an oracle for 214..219: a Mastercam part with each misc op and its NCI (to be made on Windows).
- [ ] the Mill-Turn misc op wizard (MtMiscOpMgr, the Mill-Turn product) - out unless the user decides otherwise; mp: record 926 / 901..905.
- [x] (lathe-parthandling2) a project reopened listed a new lathe op as "Lathe Face": cui_doc.c now uses cam_op_type_label (as add_op_at).
## 2026-12-03: analyze2 - Home > Analyze 2D Area / Angle (branch analyze2 from srf-analyze c0e41d7b, not merged; formats/analyze_measure.md; PENDING SA-1..SA-9)
- DONE Analyze 2D Area (e7da9816): Analyze2dAreaStart -> mccadutil FUN_180088f00, CAnalyze2dArea 6502, compute_area_chains
  0x18006e120 + helpers; viewer/core_ui/cui_anarea.c. Oracle tools/tests/an_area_oracle.sh (peloader mccadutil.dll --area):
  120 / 120 bit-exact. Refused: splines, non-Top arcs, Dynamic chain ends; Save Data's dialog (SA-5).
- DONE Analyze Angle (bc47a40e): AnalyzeAngleStart -> FUN_180089010, CAnalyzeAngle 6496, the loop FUN_180071270, slot 115
  FUN_180071e40; 3D mode = mastercam.dll Plane::Plane(two lines) (CheckFlat2lines, GetMatrixFrom2lines, FindView / AddMCView);
  viewer/core_ui/cui_anangle.c; AnMeasDialog radios. Oracle tools/tests/an_angle_oracle.sh (peloader mastercam.dll --plane2l):
  278 / 278 bit-exact (the matrix; the angle arithmetic by scenes).
- DECODED (f5113208) closest_3d_curves' polyline method (SA-1; analyze_measure.md "The polyline method"); NOT PORTED: needs
  intersect_ents' tree (find_view_from_ents, check_ents_in_plane, ent_to_gt, t_on_gt, intersect_ents_spl), pt_on_ent_from_t /
  tan_on_ent_from_t, spline breaking, and a view-aware mccore_close.c oracle.
- TODO SA-2 markers 0x1b / 0x1c (GrMarker3d shapes not decoded); SA-3 solid edges; SA-4 planes other than Top (Distance /
  Position / Angle Cplane); SA-8 the 3 Points rubber band.
- TODO the rest of Analyze, most-used first: Chain, Contour, Check Solid, Solid Properties, Surface Area, Statistics, Draft
  Angle, Curvature, Test Surface, Dynamic, Toolpath (Start map in analyze_measure.md).
- Scenes (blessed, new goldens): misc an_area_rects / an_area_circles / an_area_esc / an_angle_lines / an_angle_points / an_angle_3d.
- Suites vs rg_m24 on bc47a40e (outputs: agent scratchpad an2_suites1): misc 11/160 = the baseline's 5 ecp / rename + the 6 new
  scenes (MISSING golden, then blessed); wf 1/545, srf 0/122, solid 2/335, op 91/808: the same DIFF lists as rg_m24 (op / stockplanes
  have fewer scenes than rg_m24: scenes merged after srf-analyze); stockplanes 19/173: the baseline's set plus
  gp_tree_name.gptn.mcx-9, whose output is byte-identical to rg_m24's - the shared external golden
  (~/mastercam-re/regress/golden/stockplanes) was re-blessed at 2026-12-03 23:59 by another branch; fileop 0/205 differ.

## 2026-12-03: srf-analyze - Home > Analyze Distance / Position (branch srf-analyze from master 4464beba, not merged; formats/analyze_measure.md; PENDING SA-1..SA-4)
- DONE Analyze Distance (5588a808, 159bad73, c9b00757).
  - Entry: AnalyzeBtwnPtStart -> mccadutil FUN_180089c70, the CAnalyzeDistance dialog 6479.
  - Code: viewer/core_ui/cui_anmeas.c, plus AnMeasDialog in viewer-qt/src/dialogs8.cpp.
  - Ported:
    - every point / line / Top-arc pair, with the closest_3d_curves kernels: close_3d_lines, close_3d_pt_line,
      FUN_180230360 (point-arc), FUN_18022fe20 (line-arc) and FUN_18022f3a0 (arc-arc), plus la_ints, aa_ints, proj_pt_ln and
      proj_pt_ar;
    - the special cases FUN_18007bfe0 (parallel lines) and FUN_18007bc30 (concentric Top arcs);
    - the Units / Precision combos and their formats (FUN_18007e090 / e600 / f5d0; config 29000-29002);
    - the editable positions (slots 113 / 116 / 115);
    - the temp line.
  - Oracle tools/tests/an_close_oracle.sh (peloader --close = mccore closest_3d_curves): 1169 / 1169 cases bit-exact.
- DONE Analyze Position (AnalyzePtStart -> FUN_18008a900, the CAnalyzePosition dialog 6478): X / Y / Z in the Units / Precision
  format.
- Scenes: misc_scenes an_dist_pts / an_dist_lines / an_dist_arcs / an_pos (new goldens). misc_compare now also compares the
  analyze distance / position / andlg lines.
- TODO SA-1: the closest_3d_curves polyline path (splines, arcs outside Top, lines not flat in 3D mode). Those pairs are refused
  now.
- TODO SA-2: the GrMarker3d 0x1b / 0x1c markers.
- TODO SA-3: solid-edge picks.
- TODO Analyze Angle: decoded in analyze_measure.md (the loop FUN_180071270, slot 115 FUN_180071e40, the radios' 0x8028 codes);
  port it next. The 3D mode needs mastercam.dll's Plane::Plane(two lines), which is NOT DECODED.
- DECODED Analyze 2D Area (201f265e; analyze_measure.md): FUN_180088f00, the CAnalyze2dArea slots, and compute_area_chains
  0x18006e120 with FUN_18006d8e0 / e710 / eae0 / f200. Port it next, with a peloader oracle on the compute_area_chains export.
- TODO the rest of Analyze, in this order: Chain, Check Solid,
  Solid Properties, Surface Area, Statistics, Contour, Draft Angle, Curvature, Test Surface, Dynamic, Toolpath. The
  Start-function map is in analyze_measure.md.
- TODO Surfaces part B: not started in this branch. It covers Fillet to Surfaces / Plane / Curves, Trim to Curves, Solids > From
  Surfaces, Sweep / Net / Fence, Blends, Fill Holes, Extend Trimmed Edges and Split.
- Suites vs rg_m23, run on c9b00757 (the outputs are in the agent scratchpad srfan/rg2). The failing sets match the baseline:
  - srf 0/122;
  - wf 1/545 (bbox_cyl_pushpull, as in the baseline);
  - chain 0/129;
  - solid 2/335 (the same two);
  - op 91/808, the same 91 DIFFs; rg_m23 has 822 scenes because it also includes the lathe cutoff (lcut_*) and lph_* scenes
    merged after 4464beba;
  - misc 5/154 (the baseline's 5 ecp / rename; the four new an_* pass);
  - stockplanes 18/173 (the same 18);
  - fileop: 205 / 205 .m files byte-identical.
## 2026-12-03: model-prep - Model Prep tab traced, 6 commands ported on OCCT (branch model-prep from master 4464beba, not merged; formats/model_prep.md; PENDING MP-1..8)
- DONE trace of all 19 Model Prep commands in mcgeomsld (formats/model_prep.md): common pre-check FUN_1801ec350 (dialog 1428),
  eligibility FUN_1800691b0, commit FUN_1801ec0a0 (body copy into the Body op: no op type of its own, result = brick), Remove
  History FUN_1800fa860, per-command entries / PK calls / panel defaults.
- DONE ported (viewer/sld_modelprep.cpp kernel + viewer/core_ui/cui_modelprep.c UI, ribbon FTs in mainwindow.cpp): Push/Pull
  (BRepOffset_MakeOffset on faces), Move (planar translations as offsets), Remove Fillets (BRepAlgoAPI_Defeaturing), Simplify
  (redundant topology; messages 835 / 892), Hole Axis (lines / points / circles per FUN_180107310 flags), Remove History; one
  U_MODELPREP undo record; result saved as one Body op and reopens (session .mcam and part .mcx-9).
- NOT PORTED (refused with a message): Remove Faces (kernel done, sheets cannot be saved - MP-8), solids with toolpaths (MP-3),
  Colors, Split Faces, Modify Fillet / Feature, Find Features, Optimize, Repair Small Faces, Disassemble, Position (still greyed).
- Tests: viewer/mp_kernel_test (all ok); 16 mp_* solid scenes (new goldens) incl. test-cube-10mm / NAKTO / BRACKET4 part solids.
- Suites vs rg_m23 (scratch suites1 / suites2): solid 2/359 (+18 new mp_* scenes, blessed) - ex_save / ex_save_edit as rg_m23;
  op 91/808, misc 5/150, wf 1/545 (bbox_cyl_pushpull): failing sets = rg_m23's, outputs identical but for the run paths;
  stockplanes 19/173 = rg_m23's 18 + gp_tree_name.gptn.mcx-9, whose output is byte-identical to rg_m23's (the shared external golden
  was re-blessed by another branch at 2026-12-03 23:59); fileop 0/205. Nothing re-blessed but the new mp_* goldens.
## 2026-12-03: tool-archive-write - part tool archive writer for every year, DeleteByMachineGroup (branch tool-archive-write from master 83ae9e08, not merged; formats/part_tools.md 12; MG3-1 "build the writer now"; PENDING TAW-1 / TAW-2)
- DONE the TlMgr writer (part_tools_write, part_tools.md 10) gets the 2018 layouts: corpus round trip (tools/tests/tlmgr_roundtrip.c -l) 1484 / 1502
  archives byte-identical (X8 2, X9 533, 2017 556, 2018 393), 0 different, 18 refused (lathe classes 7, pre-X9 schemas 10, major 0x1c 1).
- DONE DeleteByMachineGroup decoded (PartToolMgr +0x58 FUN_180ab2880 -> FUN_180ab2b90 transaction -> FUN_180aacb90 -> TlMgr::Delete +
  FUN_180ab1c90(slot, 1)) and ported: part_tools_delete_mgroup + viewer/tool_archive_write.c (tool_archive_delete_by_mgroup / _apply /
  _forget / _feedlock). tools/tests/tlmgr_mgdel_test.c: 413 group deletes in 406 parts, 0 failures, 4 rolled back as Mastercam.
- TODO (integrator, after mgroup-switch3 lands): mcam_saveops.c mga_apply's TODO (MG3-1) -> tool_archive_delete_by_mgroup(m, F->mgdel, ...) with
  the ops deleted with the groups as GONE_OPS; d.drop into doffs, segment d.seg replaced by d.rec (part_tools.md 12.3); core_ui
  mg_group_delete -> tool_archive_forget(F, &d). Then MG3-1 in user_decisions.md can be closed.
- TODO a part tool deleted in the Tool Manager (decoded, part_tools.md 10.4 / 12.4): the archive side is part_tools_delete_mgroup keyed by
  slot; the "used by operations" question and the op deletes need wiring.
- NOT DECODED: lathe tool classes (archives refused); the PartToolMgr +0x18 byte (TAW-2); a Mastercam-saved part after a group delete (no
  byte oracle for 12.2).
- Suites (2026-12-04, vs rg_m23): op 91 / 822, misc 5 / 150 - failing sets identical; stockplanes 19 / 173 = rg_m23's 18 + gp_tree_name.gptn.mcx-9,
  whose shared golden (~/mastercam-re/regress/golden/stockplanes) was re-blessed 2026-12-03 23:59 by another branch: our output is byte-identical
  (normalised) to rg_m23's; every failing output byte-identical to rg_m23's; fileop 205 / 205 files identical.

## 2026-12-03: mdef-read4 - control writer, MD-2 switch, MD-3a, MD-3 control (branch mdef-read4 from mdef-read3 7c354011 + master 2476f039 + master fd9e8147 (int-m20) + mgroup-second 50e55ce1 (with mdef-ui4), not merged; formats/control_def.md 6, machine_def.md 7-9, machine_group.md 6; MD-4a / MD-4b answered)
- DONE control writer viewer/ctrl_write.c (WriteControlToDB: new + rewrite paths, page-2 path rule byte-exact incl. slack, page-3 post
  list); oracle `ctrl_dump --write`: 199 identical corpus machines -> the user's 2 byte-exact, 186 differ only after path NULs (other
  hosts' folders), 11 + that host's tool library default name; 0 other fields.
- DONE MD-2: new machine groups from the definition file + control (mcam_saveops.c new_machine in new_base); `MDEF_CONTROL=1 mdef_dump
  --oracle`: mc-test01 machine 79 equal incl. the 13 control records (but the user-added Stock), the 3 exact groups equal but for
  their hosts' NC / NCI slack.
- DONE MD-3a (rewrite on every OK) and MD-3's control rewrite (cui_grpprops.c mg_rewrite -> ctl_rewrite).
- Suites vs rg_m18 (suites_mdef4): wf / srf / chain / solid / cad / misc / planes same failing sets, common outputs identical;
  fileop 0 / 205 differ; 3D oracles identical (sfcontour rerun alone: the 4 GB cap blocked its own 6 GB ulimit); lp_path 0 / 42;
  extra tests all OK. Re-blessed, all explained: stockplanes 29 (gp_* MD-3a: dirty 1, "group settings", control pages 2 / 3 by the
  page-2 rule; lmg / mmg / rmg MD-2: definition-file machine, later ids / eptrs shifted) - the 8 part goldens in
  ~/mastercam-re/regress/golden_mdef-read4/stockplanes (shared tree untouched: copy them over at merge); op 9 (srf_* ent ids +270,
  dfl_* op +0x168 = the control's sequence increment, 10 from the definition's control vs the library's 2).
- DONE master fd9e8147 merged: one MachTypeToCtrlType (ctrl_mdef.c ctrl_mdef_ctrl_type, the fuller cite; ctrl_write.c calls it);
  ctrl_mdef_test 724 / 724 machines + 94 / 94 definitions, writer run unchanged (199: 2 exact, 186 slack, 11 + tool library name).
- DONE MD-4a (paths.conf `program`, opt-in: MCDir / AppDir 1 / 7) and MD-4b decoded (user_decisions.md MD-4a / MD-4b; control_def.md
  defaults, machine_def.md 8.2 hidden default, ClassEnt: no disc lathe has a type-5 turret, control types unchanged).
- DONE mgroup-second merged (second groups, mdef-ui4 active group on open): a second group's machine is the base's, and the base is
  new_base -> new_machine, so second groups come from the definition file too (MG2-1 resolved, one builder). Its SaveToDb now stamps
  colour / level / version like the first's, and the control records get the session header (head(): 9f / level 1 / 13 45 .. 01 05).
  Oracle mg2_oracle vs mc-test01 (paths.conf program = C:\Program Files\mcam2017\): the second group's 35 records same subs / order,
  every record equal but ids / links / eptr / stamps and MG2-7 (A22 +0x6e / +0x135c), incl. the 13 control records and pg 2's slack.
  Found on the way: with `program` set the library SEARCH (MakeLibSearchPaths' AppDir(1)) "found" any name under the program folder
  (tool library -> "<program>\MILL_INCH.TOOLS-5"); host_exists_x: a file under a program folder absent from this host is NOT found
  for the machine writer's search, found for the control writer's stored-path checks (both as mc-test01).
- Suites vs rg_m20 (scratchpad suites_r5, regress3 + dim / tool / planes / rt3d / ui_text_check / lp / extra tests; 3D oracles at
  6 GB): wf / srf / chain / cad / misc / stockplanes / dim / tool same failing sets, common failing outputs identical but 3 (gp_mppost_*:
  GRPSET / GRPNAME / GRPCMT lines, MD-3a; gp_newop_seq: control page 3 rewritten, MD-3); solid 2 fewer; fileop 0 / 205; 3D oracles
  identical; rt3d 0 / 17, lp 0 / 42, writer oracles unchanged. Re-blessed (explained): op dfl_backup_reset / dfl_save_new / dfl_widget
  (+0x168 = 10 again: master's golden taken at the merge), planes pl_open_wcs_origin (mdef-ui4: TUTORIAL #1 opens with group
  'Integrex' active), stockplanes 15 (above). planes parts pl_bottom_save_reopen / pl_mapto_views / pl_view_arc_right (fail in the base
  too) now hold the definition machine (MD-2). ui_text_check 9 (base 7): + the lathe / router post path labels of Machine Group
  Properties (longer definition paths; the same truncation as the 2 mill ones already listed).
- Fixed after the merge: lathe_newop.c lfn_lathe_group took LATHE_NEWOP_TEST_MILLTURN's type-6 group only when it was not the active
  group; since mdef-ui4 it is the active one (TUTORIAL #1 group 1), so Lathe > Groove was refused (lathe_groove_new_test). Now a flag.
  lathe_groove_test's "stock" case: without the switch the current group is now group 1 (Mill-Turn), which GetActiveLatheGroup takes:
  the stock is loaded - the case checks op 4's moves without the switch (was: refused with group 3).
- Part goldens of this branch (~/mastercam-re/regress/golden_mdef-read4/stockplanes; copy to the shared tree at integration):
  gp_untouched_save.gpu.mcx-9, gp_ansi_text.gpa.mcx-9, gp_edit_roundtrip.gprt.mcx-9, gp_tree_name.gptn.mcx-9,
  gp_widgets_roundtrip.gpw.mcx-9, mmg_save_bytes.mmg_bytes.mcam, rmg_save_bytes.rmg_bytes.mcam, lmg_save_reopen.lmg_new.mcam,
  mg2_opened.tr_mg2.mcx-9, mg2_oracle.mg2_oracle.mcam.
## 2026-12-03: lathe-parthandling - Lathe Part Handling / misc ops (branch lathe-parthandling from master 3e49955f, not merged; formats/lathe_part_handling.md 9; PENDING LPH-1..5)
Done: stored Mill-Turn misc ops 232 / 233 / 234 / 236 regenerated by the app (lathe_misc.c + nciw_misc_section, the lathe bnci_wr_l1016 / l1020
decoded): 28 / 28 sections identical (cam_cli lmisc-nci, tools/tests/lathe_misc_test.sh); new Lathe misc ops 214..219 (menu Misc Ops, the page,
checks, record, save / project / reopen; scenes lph_*; lph_resave: the tutorial with its 14 misc ops regenerated and exported still
matches 14 / 14). Suites vs rg_m21: wf / op / misc failing sets identical (op +6 lph_* new, passing), stockplanes -3 (mg2_* re-blessed in
int-m21 after rg_m21 ran), fileop 205 / 205 identical, lathe tests as rg_m21 (groove / groove_new fail there too). Left:
- [ ] CalcChuckAutoClampDist 0x1800cbf80 / CalcChuckAutoUnClampDist 0x1800cc1d0 (BOUNDARYCLASS::MinYDistB1ToB2, ChuckMinRad / MaxRad, the
      machine definition's chuck jaws): the Chuck Clamp / Un-clamp ops and the Mill-Turn 922 +0x30 (ProcessChuck), 923 +0x28 / +0x38 (FUN_1802114f0).
- [ ] the tool-less rapids of Stock Advance (Use tool stop / Pull stock: lwr_sof_miscops 20800 / 1002, add_rapid_from_prev_pt, SendLToolHome).
- [ ] the component moves (TransferBoundaries / TransferComponent / MirrorCtour / TranslateCtour on lathe_bdry.c) and where they are saved
      (UpdateOpStock / SaveComponentsToDb after bnci_section: NOT TRACED); group +0x16dc / +0x16dd (Stock Transfer).
- [ ] the Select... picks, the geometry transfer (Save_ent_idns_ToOp, TransferSelectedGeometry), the Custom Parameters dialog
      (GetMiscOpCustomParams 0x1800ca3e0), the Stock Advance Chuck Position sub-dialog, TailstockMinX / CalcTailstockZPos.
- [ ] lathe_product_level_ok (LPH-1), the right-spindle stock (polygon 0x1d) for GetSetupStockSize / PartMinX.
- [ ] an oracle for 214..219: a Mastercam part with each misc op and its NCI (to be made on Windows).
- [ ] the Mill-Turn misc op wizard (MtMiscOpMgr, the Mill-Turn product) - out unless the user decides otherwise; mp: record 926 / 901..905.
- [ ] (existing, every new lathe op) a project reopened lists a new lathe op as "Lathe Face" until it is regenerated: cui_doc.c's project open
      adds it with cam_type_label(type), not cam_op_type_label(&p) (seen in lcut_project / lph_project goldens; left for a shared fix).

## 2026-12-03: mdef-read3 - Y18-5, MD-3 rewrite, MD-2 path (branch mdef-read3 from e113f94f + master 7ace2bf6 + mdef-control 7604f0b2, not merged; formats/machine_def.md 7-9, mcam_2018.md 9.1; PENDING MD-2 / MD-3a)
- DONE Y18-5 (6b7c2be1): masked TL_ID / TlMgr match in every year; corpus X9 429 -> 530 / 568 tools with TlMgr fields, 2017 423 -> 524
  / 536, 2018 306 unchanged (~/mastercam-re/work/y18_5).
- DONE MD-3 write side: CGroupPg0::OnOK @1801e0a40's machine half ported (mdef_rewrite, mdef_file_patch, mdef_mem_load); the app runs
  it from grp_patch through the UI hook mg_rewrite (X9 / 2017 parts). `mdef_dump --rewrite`: 19 groups byte-identical, 903 only the
  decoded machine id, 0 other; 236 not read (232 in 2018 parts). mdef_part_load walks past pre-2019 solids.
- TODO MD-3: WriteControlToDB (the control records of the OK, kept as stored now); 2018 machine groups (ASSOC 42 ClassEnt, unknown);
  editable A22 fields need the Files page's browse dialogs (NOT PORTED). MD-3a PENDING (rewrite on an unchanged OK).
- TODO MD-2: path decided = the definition file (machine_def.md 8); blocked on a WriteControlToDB port (AddBase / AddNewData, the
  page-2 normalisation = CD-3 (b)); then the hidden-default library settings, CreateComponentsFromMGData / FromMCExtensions, new_base
  -> mdef_save, oracles vs mc-test01 machine 79 / the 3 exact groups / lmg_* mmg_* rmg_* scenes.
- Suites vs rg_m17 (scratch suites_mdef3, ulimit 4 GB): wf / srf / chain / solid / op / cad / misc / planes same failing sets, common
  failing outputs byte-identical; stockplanes 19/164 as base, prb_edit.mcx-9 MISSING golden in base -> DIFF here (golden blessed
  after rg_m17; the 2 bytes are a time32 in the part's tail, 08:50 vs 12:10 - not this branch); fileop 0 / 205 differ; lp 0/42;
  units + the lathe / mx / nci / probe tests as base; 3D oracles identical (9 / 9; horiz / pencil link errors as in base).
## 2026-12-03: mgroup-second - a second machine group (branch mgroup-second from master 54e55a97, not merged; LMG-7 changed; formats/machine_group.md 6; PENDING MG2-1..7)
- DONE: Machine > Mill / Lathe / Router and Groups > New Machine group on a part with a group add one, as CreateGroup @1803949e0 /
  @180395600 does: names "Machine Group-N" / "Toolpath Group-N" (InitFileName, the user's rules), ids (OpenID), the group last in the
  list, the insert arrow into it (it becomes the active group: Stock Setup, Files, machine, new ops), its own machine / control records
  (mdef_save + RewriteLink's links, +0x1340 = the group id), new ops written in it (+0x2f4 / +0x5bc), save / reopen, project
  (MGROUP2), Toolpaths manager with every root group and each op under its own toolpath group (also for opened parts with several).
- DONE: oracle against mc-test01.mcam (machine_group.md 6.3): group order / ids / parents / names, ops' groups, machine record count,
  order and links identical; differences = MG2-7 (re-save stamps) and LMG-1 contents.
- TODO: (MG2-3 / MG2-4 / Doc file: done on mgroup-switch) a group added to an opened part without a group record or a 2018 part (MG2-6); ReallySelectItem's op
  selection (NOT DECODED).
- With MD-2 (branch mdef-read4): the second group takes the same builder (mcam_mgroup_base_write); check mg2_* scenes after the merge.
- Suites vs rg_m19 (2026-12-03, scratchpad mg2/suites1): op 91/808, misc 5/147, wf 1/545 - same failing sets, common failing outputs
  byte-identical; fileop 0/205 differ; stockplanes 19 -> 32/174 before re-blessing: prb_edit.mcx-9 now passes (re-blessed on master
  after rg_m19), lmg_second / mmg_mixed / rmg_menu / rmg_mixed = the LMG-7 refusals now adding the group (re-blessed), + 9 new mg2_*
  outputs (blessed; the mg2_mill_lathe_router part is saved under PARTS/, not byte-compared: two bytes of its binary NCI differ
  between runs). After the bless: the 14 scenes 0/13 differ on a second run. A stored op edited on a part whose ops span several
  toolpath groups now keeps its own group (MG2-5); none of the test / user parts has ops in more than one group.
- Merged mdef-ui4 (3848d16f, the active group on open = the last top-level group with +0x134 == 1): the groups made here are
  appended last with +0x134 = 1, so a reopen activates the last one made (cited in mga_apply / cui_mg_rows, machine_group.md 6.2).
  Suites after the merge (scratchpad mg2/suites2) vs rg_m19: op 91/808, misc 5/150, wf 1/545, stockplanes 18/173 - failing sets
  = rg_m19's (prb_edit.mcx-9 now passes), common failing outputs byte-identical, every mg2_* scene passes; fileop 0/205.

## 2026-12-03: mdef-read2 - causes of the differing groups, stamp / ConvertUnits / project tokens (branch mdef-read2 from mdef-read e1ac07d2 + master c682ed5e, not merged; formats/machine_def.md 3.1, 4, 5, 6.3; PENDING MD-2 / MD-3)
- DONE: the 228 differing corpus groups classified, every diff run one cause (machine_def.md 6.3; ~/mastercam-re/work/mdef_read2):
  re-saved after creation 228 groups / 1618 runs, user edit 25 / 216, another definition revision 186 / 2341, older Mastercam 64 /
  3166, install path 158 / 1075, our port 12 / 60 (the aggregate / drill block entity import, NOT PORTED). Exact stays 4 (+ 109
  other definition, 93 skipped).
- DONE (ported, cited): store_ent's version stamp rule (+0x48..+0x4e; +0x4a product_number only while CEntityIdNumbering's state is
  on), the file writer's A22 +0x1350 = 19.0, ConvertUnits (SetUnitConversionType + all component classes; 6 groups closer), the
  project-token pass (%PROJDIR%, TokensToPaths / PathsToTokens); oracle: the session product from most of the group's components (37
  groups closer), UNITS lines (5 groups made in a session of the definition's units).
- DONE (decoded, documented): the insert / holder catalog defaults (MCDir + <Prod>\Tools\<Prod>_Inch|_mm.lic|.lhc), SaveViewToDb's
  plane search, MakeDefaultAxisCombination (unreachable for the disc files), the re-save on open (ValidateMachineDefinitions /
  InitFromDb / RewriteToDb).
- NOT DECODED / NOT FOUND: the config -> dflt* binding (labels known, reader not found); ForcePathToCurrentDir (the catalog default
  when the file is missing: Mill / Router / Wire on the disc); CAxisCombination(-1)'s defaults; the ClassEnt ConvertUnits fields.
- TODO: the aggregate / drill block entity import (ASSOC 16 / 17 lists + ASSOC 3 tools through the tool system; ent +0x508) - needs
  the tool store; InitDynamics / FixMTPathsAndFiles / SaveChuckJawOrigins in InitFromFile (no difference traced to them).
- Suites vs rg_m17 (2026-12-03, scratchpad suites_mdef2; vs master c682ed5e only new mdef files + a Makefile target + docs): op 91/808,
  misc 5/131, wf 1/545, planes 36/43 - same failing sets, common failing outputs byte-identical; stockplanes 19/164 both, one entry
  changed: prb_edit.prb_edit.mcx-9 was MISSING golden in rg_m17 (08:19) and is DIFF here against the golden blessed at 08:50 from
  rg_m17's output - exactly 2 bytes at file offset 0x19a888, the current Unix time (13:19:31 vs 15:36:46 UTC) in the PRB-13 probe
  record that mcam_norm.py does not zero (TODO for PRB-13 / mcam_norm owner: zero it, or every later run differs); fileop 205/205
  identical; lp_path 0/42; lathe (3), mx_display, mx_rotary4, nci_display, probe_data / moves / post1, units_test pass. 3D oracles /
  rt3d not run (no app code changed).

## 2026-12-03: control definitions (MD-1 part 2; branch mdef-control from master fe7b2748, not merged; formats/control_def.md; PENDING CD-1..CD-5)
- DONE a3a09db5: viewer/ctrl_read.[ch] (API for mdef-read: ctrl_open / ctrl_open_mem, ctrl_select_file by (control type, post),
  ctrl_select_db by a part's control id, ctrl_fields / ctrl_structs / ctrl_params, ctrl_compare) + viewer/ctrl_dump (make ctrl_dump).
  Page header decoded (+0x6c post id, +0x70 / +0x74 chain, +0x78 type); the chain agrees with the id rule in all 1525 part controls.
- Oracle `ctrl_dump --compare CNC_MACHINES -q PART...` over 4914 corpus files: 903 machines, 199 identical (user mc-test01 2 / 2,
  CAD-files 197 / 616; ~/mastercam-re/files 0 / 216 and the shared libraries 0 / 69 = other installs' settings, see the doc 5).
- McamFile.ctl_prm (resolve_machine); xformop_test's OutputOpComment from the part (nc_output_ctrl +0x129), not hard-coded 1;
  "link field NOT DECODED" notes in mcam_load / mp_prm replaced.
- cb52af0a: new op's 0x5d4 = control comp +9 (InitOperation) ported but OFF unless MCAMUI_CD5_CTRLCOMP=1 (CD-5: on by default it
  changed 145 op scenes, rt_ramp_open_cc refused - open-chain Optimize not ported). Checked on a patched RESTMATERIAL copy: off ->
  0x5d4 = 1 (defaults op), on -> 0.
- Checks (scratchpad cd_run/rg2 vs overnight/rg_m16): op 91 / 806, misc 5 / 131, wf 1 / 545 - the same DIFF lists, the failing
  outputs byte-identical; stockplanes 19 / 164 (prb_regen gone = fixed after rg_m16; new MISSING output prb_edit.prb_edit.mcx-9 =
  the shared external golden blessed 08:50 by the PRB-13 work, master still gates that writer); fileop 205 / 205 identical; probe /
  lathe / mx / nci display tests OK as rg_m16. nciw_oracle 95741 / 97638 and nciw_drill 28 / 28 identical to a master cam_cli;
  pocket_regress 3 / 3 identical; xformop_test identical (the corpus Transform op is refused: the comment flag unexercised).
- TODO: CD-1..CD-5 answers; home position from tool +0xa needs GetToolChgPos (machine definition, mdef-read); lathe type 2 / 4 needs
  NumRotaryAxes; communication / nc_dialog / rotary / wire structs NOT DECODED; port ControlTokensToPaths / DetermineFilePathName
  when mdef-read writes a part's control (CD-3).
## 2026-12-03: control definitions 2 (branch mdef-control2 = mdef-control 7604f0b2 + master c682ed5e + mdef-read2; not merged)
- DONE ecdc9819: "Optimize cutter comp in control" on open chains (cam2d.c ct_offset / ctoff_port, FUN_180051990 l.56133-56148;
  mcce_ctour_reread = pock_bound_to_ctour -> ctour_to_pock_bound). The old refusal is gone; corner rounding / break on open chains
  still refused. tools/coff_back.c: the second offset over the 6528 open synthetic cases (tools/coff_cases.py) = 5258 DLL cases,
  5258 / 5258 exact (peloader + mcce.dll). User contour ops: tab_nci_cmp --writer 149 / 149, nci_save_oracle 149 / 149 same moves
  (none of the 149 takes the new path: no corpus contour op uses control comp - no Mastercam NCI for it).
- CD-5 with MCAMUI_CD5_CTRLCOMP=1: 145 op scenes change vs rg_m17, all explained, no refusal (user_decisions CD-5 update).
  Answered (all CD-1..CD-5 as recommended): the rule is on by default now, gate removed. Re-blessed 146 files, each changing
  only because the new op takes the control's comp +9 (0x5d4 = 1): op 122 (0x5d4 value / dialog check only), 13 .mcamui projects
  (the RP 1492 line), dfl_backup_reset / dfl_save_new / dfl_widget (defaults-file diff offset +1492), rt_comp_chamfer_opt /
  rt_tabcut_sep_cfgn (the 5d4 patch), rt_osc_cc / rt_ramp_cc / rt_ramp_open_cc ("Infinite look ahead" enabled with Optimize; the
  open chain now generates, 172 pts as before), rt_comp_chamfer .txt / .nc (the optimized control-comp path, 241 -> 61 pts);
  stockplanes rmg_first_contour.txt (the 5d4 patch). List: scratchpad cd_run/rg4/op_extra.txt. CD-1..CD-4: no code change (CD-1 /
  CD-3 as implemented, CD-2 / CD-4 closed above).
- Fix (found by the rule-on run): a reopened project's RP line for a record byte the new op already patched (cam_defaults' 0x5d4)
  was appended a second time (cam2d.c project load: now replaced in place); 6 more goldens re-blessed (dirty_ours, edit_save_reopen,
  op_sld_reopen .txt / .mcamui, rt_lead_exit_off, rt_tabcut_sep_pj: "5d4=01 5d4=01" -> "5d4=01", the saved project one RP line).
- Checks (scratchpad cd_run/rg3 rule off, rg6 rule on + re-blessed, vs overnight/rg_m17): op 91 / 808 (same list), stockplanes
  19 / 164 (prb_edit.mcx-9: golden blessed after rg_m17 ran; ours differs only in its _time32 save stamp), misc 5 / 131, wf 1 / 545
  (same lists, outputs identical), fileop 205 / 205 identical, probe / lathe / mx / nci tests as rg_m17. 23 op outputs of scenes
  already failing in rg_m17 now also carry 0x5d4 = 1 (not re-blessed: they fail for other reasons).
- DONE 2e3f3c8c: CD-4 closed (viewer/ctrl_mdef.[ch] NumRotaryAxes on mdef_read; tools/tests/ctrl_mdef_test.c 619 / 619 corpus
  machines, 92 / 92 disc definitions). CD-2 closed (every control holds tool +0xa = 0 -> the defaults op's home position stays, as
  implemented; GetToolChgPos's A26 data decoded in control_def.md 4).
- TODO: wire ctrl_mdef_ctrl_type into MD-1's new-part control; the tool +0xa = 2 / no-defaults-op GetToolChgPos branch (needs op
  +0x6d0 WCS origin / view transforms) when a control with 2 turns up.
## 2026-12-03: mdef-read - machine definition files and the machine group records (branch mdef-read from master fe7b2748, not merged; formats/machine_def.md; PENDING MD-2 / MD-3)
- DONE: format decoded (container, A22 / A12 / A38 ClassEnt archive / A13 / A21 / A26 / A15 / A29 links, load path InitFromFile
  @1800581d0, save order CCNCMachine::SaveToDb @18005b2c0, path fixing FixPathsAndFiles @180075520 / PathsToTokens with the in-place
  stale bytes); viewer/mdef_read.[ch] reader + mdef_save port, viewer/mdef_dump (make mdef_dump): all 224 definition files on the
  disc parse to the end and their machines are read (140 v12.41, 84 v13.45; mill / lathe / router / wire; 44 ClassEnt turrets).
- DONE: oracle (mdef_dump --oracle PART): mc-test01.mcam machine 79 and 3 corpus groups equal byte for byte apart from the Stock
  component added later; machine 116 + 228 corpus groups differ by later edits / other definition revisions / other installs' paths;
  109 groups come from definitions not on the disc; 93 skipped. Per-group list: ~/mastercam-re/work/mdef_read/orclass.tsv (+ oracle_both.txt, dump_all.txt); regenerate
  with `while read p; do viewer/mdef_dump --oracle "$p"; done` over the corpus parts.
- PENDING MD-2: switch new machine groups to mdef_save (needs mdef-control's control records; see mdef-read2 above for what is
  decoded now). PENDING MD-3: the edit / rewrite paths (RewriteToDb).
- TODO: reference positions / machining modes (no file on the disc has them: refused); the CDataStreams string id 0x964 -> resource
  0x8c3. (MakeDefaultAxisCombination, SaveViewToDb's plane search, store_ent's stamp: decoded in mdef-read2.)
- Suites vs rg_m16 (2026-12-03, scratchpad suites_mdef; app code unchanged, only new files + a Makefile target): op 91/806, misc
  5/131, wf 1/545 - same failing lists; stockplanes 19/164 vs 19/163: prb_regen now passes (golden re-blessed 05:43 by int-m16, in
  the base) and MISSING output prb_edit.prb_edit.mcx-9 (blessed into ~/mastercam-re/regress/golden at 08:50 by another branch's
  PRB-13 write; this branch still refuses that save, PRB-13 gate); fileop 205/205 identical; lathe_* (8) and mx_display /
  mx_rotary4 tests OK.

## 2026-12-03: the 2026-12-03 answers FL-4 / PRB-13 / Y18-3 / Y18-4 (branch dec-1203 from master c18bc98c, not merged)
- DONE PRB-13 "On by default": the PROBE_DATA record writer runs for every edited Probe program (MCAMUI_PRB13_WRITE removed, no
  opt-out); scene prb_edit saves (golden txt re-blessed: the MESSAGE line). Probe tests data / moves / nci / post1 / record / edit /
  newop / newstmt unchanged.
- MERGE STEP: stockplanes prb_edit now writes prb_edit.mcx-9 -> "MISSING golden prb_edit.prb_edit.mcx-9"; bless it into
  ~/mastercam-re/regress/golden/stockplanes (BLESS=prb_edit) after the merge (not done on the branch: master runs would then report
  "MISSING output").
- DONE Y18-3 "Ignore path + slack bytes" (2018 parts only): 129 / 129 2018 twin tools get their TlMgr fields (was 117). New question
  Y18-5 (the same mismatch in 11 tools of the 2017 twins; masked compare in both years: 111 / 113 twins equal on every field).
- DONE Y18-4 "Write 0": buf_2018 writes 0 in OP_ID u64 +0xe8 / +0xf0 for an op saved without its toolpath into a 2018 part.
- DONE FL-4 "Accept overlay": 3D Mill / Router gallery "Flowline" and Surface finish > Flowline enabled; sfflow_oracle as master
  (pointdev max 0.0004); new scene gen_sfflow_gal (gallery -> 141 -> generate -> .mcamui / .mcx-9 round trip, same moves).
  Left as before (labelled ours, still PENDING): FL-1 helpers, FL-2 row order (cut length 47 / 48), FL-3 gouge envelope, FL-5 / FL-6;
  the Flowline data dialog opens even when the new engine's analysis fails (Mastercam: no dialog; ours refuses at generation,
  cui_chain.c ms_flow_data note).
- Suites vs rg_m15: op 91/808 (base 91/801; +7 passing gen_sfflow outputs), stockplanes 19/164 (+ the MISSING golden above), misc 5/131,
  wf 1/545, srf 0/122: failing sets otherwise identical, every common failing output identical; fileop 205 / 205 identical.
## 2026-12-03: mdef-ui2 - the Manager on the part's machine group (branch mdef-ui2 from mdef-ui 9513383a + master c682ed5e + mdef-control cb52af0a, not merged; formats/machine_def_ui.md 2.4 / 3 / 4.1 / 4.2 / 6.1; MDU-1 / 3..6)
- DONE: Machine > Machine Definition enabled read-only (mode 1: the active group's definition file, found in the part's folder or as
  stored); test step `mdefgroup` = mode 0 from the part's own group records (mdef_part_load + mdef_machine_read(op_group +0x1170)).
  Checked on the 4 exact corpus groups (mc-test01, ROUGH POCKET_ FINISH FLOWLINE, ROUGH POCKET V HS AREA ROUGHING, CURVE 5 AXIS TOOL
  AXIS CONTROL TO POINT).
- DONE: the post list from the control file (GetPostFilesList <- GetInternalPostListFromFile; mdef-control's ctrl_posts) in both modes;
  CtrlDefFile found as FixPathsAndFiles step 3 (database folder + the control's folder).
- DONE: images (MDU-1): extract_icons.py packs mcmachinedefres (toolbar / 0x5c3 keyed 0xc0c0c0, the tree's 78 + 78 + state bitmaps
  keyed white); tree images by ImageIndex (groups ASSOC 13 ent +0xe0); Large / Small icons.
- DONE: the page of every tab (4.1: ParamsIDD / GeoIDD by GeoType / PosnOrientIDD / AdditionalParamsIDD, per class with addresses),
  41 page templates generated, shown read-only; ClassEnt types from the archive (all 54 disc ClassEnt components: turrets 303).
- DONE: the pages in the dialog font; BS_MULTILINE buttons wrap, SS_PATHELLIPSIS statics elide (655's long control paths) - the
  25 mdef text problems of the first ui_text_check run are gone. User answers 2026-12-03 ("yes on all", MDU-1..5) merged (8cd86279).
- DONE (mdef-ui3): the pages' values (MDU-6) - see the 2026-12-03 mdef-ui3 section.
- TODO: the MT turret subtree's grouping (RenderMtTurretChildrenToTree mode +0x398; no 307 component on the disc / corpus), the
  list views' item images, the sheet's own toolbar (FUN_180098c50, read-only), mode 2 (no group) and 2291's type chooser, Group
  Properties > Edit 467 (mode 0) in the ported Group Properties dialog.
- For mdef-read2: export FixPathsAndFiles' control search and the ClassEnt archive fields (type / HideInMW / GeoType) as API;
  cui_mdef_file.c repeats the archive walk to the type.

## 2026-12-03: mdef-ui - Machine Definition Manager UI, read-only (branch mdef-ui from master fe7b2748, not merged; MD-1 (3); formats/machine_def_ui.md; PENDING MDU-1..5)
- DONE: dialog 1177 (CMachineToolMgr) + sheet 1178 (CComponentDlg) decoded with addresses: controls / DDX, toolbar, title, visibility,
  unused groups, posts, context menus, buttons, the tree, the component type table (types / classes / strings / pages / tabs), where
  the definition is read and written. No Mastercam screenshots of the dialog exist: compared with the decoded templates.
- DONE: viewer/mdef_view.h (MdefView, what a reader fills), core_ui cui_mdef.c (rules; templates + menus generated by
  tools/gen_mdef_templates.py), viewer-qt mdefdlg.cpp; read-only. cui_mdef_stub.c = TEST STUB (hand-written fixtures
  tools/tests/data/mdef/*.mdv, test step mdefstub: only). New misc scenes mdef_mill / _group / _props / mdef_lathe_ext / mdef_library
  (blessed). Suites vs rg_m16: op, wf, misc identical (plus the 5 new scenes); stockplanes: prb_regen now passes (master's re-bless),
  prb_edit.mcx-9 MISSING = an external golden written 2026-12-03 08:50 by the PRB-13 work, not on this branch. ui_text_check:
  the same 7 new problems as rg_m16 (none in the new dialogs).
- DONE: mdef-read (b461b43b) merged; cui_mdef_file.c fills MdefView from a definition file through its reader (test step mdefopen:);
  six <windows> scenes mdef_disc_* blessed (mill, VTL lathe, router, wire, mill-turn lathe, the mill component library); the
  tree row order is now the display order (the 4 fixture scenes re-blessed for that only). misc rerun after the merge: 5/142, the
  same 5 pre-existing DIFFs, the 131 rg_m16 outputs byte-identical, the 11 mdef scenes pass.
- TODO: the current group's machine (mdef_part_load + its ASSOC 22) into MdefView, the control's posts (mdef-control), ClassEnt
  component types; then open from Machine > Machine Definition / Group Properties > Edit 467 and enable the menu (MDU-4 / MDU-5).
- TODO: decode the component pages (which page per tab, their DDX; CComponentDlg GeoIDD / CreateGeoDlg) and the MT turret subtree
  (AddMtTurretTreeItem); truncateFileNameString; ExpandTreeCtrl's stored state; Wd_colors index for mapped groups (MDU-3).
- TODO: extract the dialog bitmaps (MDU-1); editing + Save / Save As (OnMDFileSave) only after the read-only view matches (MDU-2).

## 2026-12-03: mdef-read - machine definition files and the machine group records (branch mdef-read from master fe7b2748, not merged; formats/machine_def.md; PENDING MD-2 / MD-3)
- DONE: format decoded (container, A22 / A12 / A38 ClassEnt archive / A13 / A21 / A26 / A15 / A29 links, load path InitFromFile
  @1800581d0, save order CCNCMachine::SaveToDb @18005b2c0, path fixing FixPathsAndFiles @180075520 / PathsToTokens with the in-place
  stale bytes); viewer/mdef_read.[ch] reader + mdef_save port, viewer/mdef_dump (make mdef_dump): all 224 definition files on the
  disc parse to the end and their machines are read (140 v12.41, 84 v13.45; mill / lathe / router / wire; 44 ClassEnt turrets).
- DONE: oracle (mdef_dump --oracle PART): mc-test01.mcam machine 79 and 3 corpus groups equal byte for byte apart from the Stock
  component added later; machine 116 + 228 corpus groups differ by later edits / other definition revisions / other installs' paths;
  109 groups come from definitions not on the disc; 93 skipped. Per-group list: ~/mastercam-re/work/mdef_read/orclass.tsv (+ oracle_both.txt, dump_all.txt); regenerate
  with `while read p; do viewer/mdef_dump --oracle "$p"; done` over the corpus parts.
- PENDING MD-2: switch new machine groups to mdef_save (needs mdef-control's control records; catalog defaults, config binding,
  project-token pass, ConvertUnits NOT DECODED). PENDING MD-3: the edit / rewrite paths (RewriteToDb).
- TODO: reference positions / machining modes (no file on the disc has them: refused); MakeDefaultAxisCombination; SaveViewToDb's
  plane search; store_ent's version stamp; the CDataStreams string id 0x964 -> resource 0x8c3.
- Suites vs rg_m16 (2026-12-03, scratchpad suites_mdef; app code unchanged, only new files + a Makefile target): op 91/806, misc
  5/131, wf 1/545 - same failing lists; stockplanes 19/164 vs 19/163: prb_regen now passes (golden re-blessed 05:43 by int-m16, in
  the base) and MISSING output prb_edit.prb_edit.mcx-9 (blessed into ~/mastercam-re/regress/golden at 08:50 by another branch's
  PRB-13 write; this branch still refuses that save, PRB-13 gate); fileop 205/205 identical; lathe_* (8) and mx_display /
  mx_rotary4 tests OK.
## 2026-12-03: control definitions (MD-1 part 2; branch mdef-control from master fe7b2748, not merged; formats/control_def.md; PENDING CD-1..CD-5)
- DONE a3a09db5: viewer/ctrl_read.[ch] (API for mdef-read: ctrl_open / ctrl_open_mem, ctrl_select_file by (control type, post),
  ctrl_select_db by a part's control id, ctrl_fields / ctrl_structs / ctrl_params, ctrl_compare) + viewer/ctrl_dump (make ctrl_dump).
  Page header decoded (+0x6c post id, +0x70 / +0x74 chain, +0x78 type); the chain agrees with the id rule in all 1525 part controls.
- Oracle `ctrl_dump --compare CNC_MACHINES -q PART...` over 4914 corpus files: 903 machines, 199 identical (user mc-test01 2 / 2,
  CAD-files 197 / 616; ~/mastercam-re/files 0 / 216 and the shared libraries 0 / 69 = other installs' settings, see the doc 5).
- McamFile.ctl_prm (resolve_machine); xformop_test's OutputOpComment from the part (nc_output_ctrl +0x129), not hard-coded 1;
  "link field NOT DECODED" notes in mcam_load / mp_prm replaced.
- cb52af0a: new op's 0x5d4 = control comp +9 (InitOperation) ported but OFF unless MCAMUI_CD5_CTRLCOMP=1 (CD-5: on by default it
  changed 145 op scenes, rt_ramp_open_cc refused - open-chain Optimize not ported). Checked on a patched RESTMATERIAL copy: off ->
  0x5d4 = 1 (defaults op), on -> 0.
- Checks (scratchpad cd_run/rg2 vs overnight/rg_m16): op 91 / 806, misc 5 / 131, wf 1 / 545 - the same DIFF lists, the failing
  outputs byte-identical; stockplanes 19 / 164 (prb_regen gone = fixed after rg_m16; new MISSING output prb_edit.prb_edit.mcx-9 =
  the shared external golden blessed 08:50 by the PRB-13 work, master still gates that writer); fileop 205 / 205 identical; probe /
  lathe / mx / nci display tests OK as rg_m16. nciw_oracle 95741 / 97638 and nciw_drill 28 / 28 identical to a master cam_cli;
  pocket_regress 3 / 3 identical; xformop_test identical (the corpus Transform op is refused: the comment flag unexercised).
- TODO: CD-1..CD-5 answers; home position from tool +0xa needs GetToolChgPos (machine definition, mdef-read); lathe type 2 / 4 needs
  NumRotaryAxes; communication / nc_dialog / rotary / wire structs NOT DECODED; port ControlTokensToPaths / DetermineFilePathName
  when mdef-read writes a part's control (CD-3).

## 2026-12-03: the 2026-12-03 answers FL-4 / PRB-13 / Y18-3 / Y18-4 (branch dec-1203 from master c18bc98c, not merged)
- DONE PRB-13 "On by default": the PROBE_DATA record writer runs for every edited Probe program (MCAMUI_PRB13_WRITE removed, no
  opt-out); scene prb_edit saves (golden txt re-blessed: the MESSAGE line). Probe tests data / moves / nci / post1 / record / edit /
  newop / newstmt unchanged.
- MERGE STEP: stockplanes prb_edit now writes prb_edit.mcx-9 -> "MISSING golden prb_edit.prb_edit.mcx-9"; bless it into
  ~/mastercam-re/regress/golden/stockplanes (BLESS=prb_edit) after the merge (not done on the branch: master runs would then report
  "MISSING output").
- DONE Y18-3 "Ignore path + slack bytes" (2018 parts only): 129 / 129 2018 twin tools get their TlMgr fields (was 117). New question
  Y18-5 (the same mismatch in 11 tools of the 2017 twins; masked compare in both years: 111 / 113 twins equal on every field).
- DONE Y18-4 "Write 0": buf_2018 writes 0 in OP_ID u64 +0xe8 / +0xf0 for an op saved without its toolpath into a 2018 part.
- DONE FL-4 "Accept overlay": 3D Mill / Router gallery "Flowline" and Surface finish > Flowline enabled; sfflow_oracle as master
  (pointdev max 0.0004); new scene gen_sfflow_gal (gallery -> 141 -> generate -> .mcamui / .mcx-9 round trip, same moves).
  Left as before (labelled ours, still PENDING): FL-1 helpers, FL-2 row order (cut length 47 / 48), FL-3 gouge envelope, FL-5 / FL-6;
  the Flowline data dialog opens even when the new engine's analysis fails (Mastercam: no dialog; ours refuses at generation,
  cui_chain.c ms_flow_data note).
- Suites vs rg_m15: op 91/808 (base 91/801; +7 passing gen_sfflow outputs), stockplanes 19/164 (+ the MISSING golden above), misc 5/131,
  wf 1/545, srf 0/122: failing sets otherwise identical, every common failing output identical; fileop 205 / 205 identical.

## 2026-12-02: y2018-archives - 2018 planes / TlMgr archives, 2018 3D OP_ID (branch y2018-archives from y2018-save 19a96abc; formats/mcam_2018.md 8-10; PENDING Y18-3 / Y18-4)
- DONE: MastercamPlanes schema 5 (ASSOC 36) = the schema-4 grammar: 397 / 397 2018 parts parse exactly (mcam_2018.md 8). Twin check:
  new Contour in 162 / 162 pairs now writes 20010-20015 (before 0); 153 byte-equal to the 2017 twin's converted records, 9 differ
  only in the op id (twins with different op counts). Y18-1 RESOLVED (Mastercam default).
- DONE: TlMgr 2018 class schemas read (TlAssemblyItem 12, TlTool 17, TlToolMill 13, TlHolder 7, TlAssembly 12, TlOpParams 2, TlProfile 3,
  new TlLocator / TlGraphicsFileCollection / TlAccessoryCollection 1): 106 / 106 2018 mill archives parse exactly (mcam_2018.md 9).
  117 / 129 2018 twin tools get their archive data (before 0); 111 / 113 matched tools equal on every field (the 2 others are other
  tools in the twins). The 12 others fail the exact TL_ID == TlMgr block check (Y18-3). The task premise (tools only in the archive)
  did not hold: 6 of the 7 parts have no tools at all in their 2018 twin; ASSOC 42 is machine axes, not tools.
- DONE: 3D OP_ID: opcode 0x84's tail path string has no NUL in 2018 (+7; 7/7 twins, 8/8 corpus), opcode 10 tails same bytes; 3D ops
  are no longer refused in 2018 parts (mcam_2018.md 10). Twin check: 14 / 25 twin 3D ops regenerate in both, all 14 record sizes =
  converted 2017, header / NCI ok, reopen the same; 11 fail in the port (8 both sides, 3 the 2018 XT solids).
- TODO: TlMgr writer for the 2018 schemas (tool edits in 2018 parts still not written); lathe TlMgr (tien.mcam); SystemPlanes 6
  (2019+); Y18-3 / Y18-4 answers; ASSOC 38 / 42, 0x200 sub 12 / 17 / 18, g 11 tail meaning (unchanged).
- Suites vs rg_m11 (2026-12-03, scratchpad y18a/suites1): op 91/798 (base 96: the 5 lgrv_* re-blessed after rg_m11; 88 common outputs
  identical), stockplanes 18/146, misc 5/131, wf 1/545, planes 36/43 - same lists; 3 planes outputs differ only in the save timestamp
  (DATE= string + time_t; rg_m10 vs rg_m11 differ the same way); fileop 205/205 identical; nci_display_test / mx_display_test OK, same
  counts. No suite golden uses a 2018 part, so the 2018 changes show only in the twin checks.

## 2026-12-03 (later still): Multiaxis Curve vs mcmultiax.dll under peloader (branch mx-curve5ax3 from mx-curve5ax2 2df9c968, not merged; formats/mx_curve5ax.md 8.4)
- DONE: tools/peloader/mcmultiax_c5.c (`--c5`): mcmultiax's FUN_1800482c0, CList, FUN_18004d520, FUN_1800562f0, FUN_180052da0 +
  FUN_180051dd0 + FUN_180056ae0 on the TO POINT spline (C5SPL from the port). 222 / 222 DLL parameters = the port's, 217 bit-exact: the
  stepping / tip / axis port = the DLL, so gaps 1 and 2 are in the drive spline (the chain Mastercam had) or FUN_180045ff0, not in
  FUN_180054440. Splitting the NURBS link 5.0 before its end makes point 7 match (hook, not kept); why that chain: NOT DECODED.
  tools/tests/mx_curve5ax_test.sh "dll" line (fails if a DLL parameter is not the port's).
- DONE: op +0x1365 = drw_3d_line only (FUN_180042b60); op +0x1366 ported (t -/+ tol at inside corners, start / end points after a start
  corner). FROM POINT / PLANE / FILTER (6 ops) now generate: all DIFF (op +0x136c gouge passes). Regenerate stays refused (MC-3 update).
- Suites vs rg_m14 (2026-12-03, scratchpad c5/suites_0359): op 91/801, misc 5/131, wf 1/545 - same failing lists; stockplanes 18/159 vs
  rg_m14 20/163 (rg_m14 has 4 more tests, its 2 extra failures mmg / rmg_save_reopen are among them); misc / wf / stockplanes failing
  outputs identical; 8 op failing outputs and 44 fileop .m files differ from rg_m14 but are identical to this line's own run before the
  change (suites_0318): rg_m14's tree (int_m14) has newer work this branch does not. mx_display / mx_rotary4 logs identical to rg_m14;
  mx_curve5ax_test OK (rg_m14 has no log; vs suites_0318: the 6 ops now generate + the "dll" line).
- TODO: FUN_180045ff0 under peloader (needs the database / surfaces for the gouge passes); the chain Mastercam used for TO POINT (FUN_180048430
  chains_from_db); links FUN_180040b70 / FUN_180009020; fixed step; multi-pass.

## 2026-12-03 (later): Multiaxis Curve cut points (branch mx-curve5ax2 from mx-curve5ax 7d80fc24, not merged; formats/mx_curve5ax.md 8)
- DONE: decoded + ported (mx_c5_points, a diagnostic): the chain as one spline (FUN_1800497f0 -> make_spline_from_chain), the node table
  FUN_18004d520 / FUN_1800562f0 / FUN_180053d00 / FUN_18004e870, the stepping FUN_180052da0 / FUN_180052b90 / FUN_180052930, the corners
  FUN_180053dc0 / FUN_18004e620, the point chain FUN_180051dd0 / FUN_180056ae0, the rotated From / To axis (FUN_1800533a0 param_3 is the
  offset, corrected), the main loop FUN_180054440 for one forward chain.
- Oracle (mx_curve5ax_test "gen"): TO POINT x2: 226 / 226 points, 0-6 bit-exact, then tip max 0.037. The spline = mccore's
  make_spline_from_chain (peloader, 551 / 551 lines); the gaps are the stepping on a straight spline span (point 7 on) and the
  From / To axis on curved spans (mx_curve5ax.md 8.2). FROM POINT / PLANE refused (op +0x1365 / +0x1366). Regenerate stays refused
  (MC-3 update).
- Suites vs rg_m13 (2026-12-03, scratchpad c5/suites_0318): op 91/801, misc 5/131, wf 1/545, stockplanes 18/159 - same failing
  lists, failing outputs identical; fileop 205 ops identical; mx_display_test / mx_rotary4_test OK, logs identical; mx_curve5ax_test OK,
  log identical except the new "gen" lines.
- TODO: run mcmultiax FUN_180054440 under tools/peloader on TO POINT (database / chain hooks) to settle both gaps; then FUN_180045ff0's output
  (comp to tip, codes, feed) and the links FUN_180040b70 / FUN_180009020; op +0x1365 / +0x1366 (FUN_180042b60); fixed step; multi-pass.
## 2026-12-03: Multiaxis Curve - decode + checks, no regeneration (branch mx-curve5ax from master 69fc25bf, not merged; formats/mx_curve5ax.md; PENDING MC-1..MC-3)
- DONE: decode of bnci_curve5ax @1800471f0 (mcmultiax) down to FUN_180054440: the op fields with the corpus values (mx_curve5ax.md 2),
  the tool axis FUN_1800533a0 (3), the tip formula FUN_180051f80 / FUN_180058da0 / FUN_180056400 (3.1), the step FUN_180052da0 (4),
  the records written (5). viewer/mx_curve5ax.[ch]: params, the axis (Plane / From / To), the axis point, the tip, the offset;
  mcam_load.c reads the kind 8 TP slot (+0xe4, TpRef.ref_idx) for the From / To point.
- DONE: tools/tests/mx_curve5ax_test.sh on the 42 corpus ops: regen refused with the reason (42), g 11 codec 37 / 37, tool-axis rule
  MATCH 8 / 8 checkable (max 1.0e-15), axis point MATCH 37 / 37 (max 5.3e-15); tip (informational) on TO POINT x2: 162 / 224 within 1e-5
  with the axis at the tip, the rest at corners / splines.
- Regenerate of a stored Curve op: refused (cam_fileop.c, "NOT PORTED - ..."), op kept as stored, saved as stored. Gallery greyed (MC-2).
- TODO: MC-1 (the FUN_180045ff0 pipeline + stepping + corners + links -> TO POINT regeneration); the Lines / Surface / Chains axis; the
  3-axis output FUN_1800195f0; the 4-axis / 5-axis op dialog (mcui5ax.dll) and the defaults; kinds 0x4000 / 0x8000; how the From / To
  axis is taken at the tip (3.1).
- Suites vs rg_m13 (2026-12-03, scratchpad c5/suites_0216): op 91/801, misc 5/131, wf 1/545, stockplanes 18/159 - same failing lists,
  failing outputs identical; fileop 205 ops (410 files) identical; mx_display_test / mx_rotary4_test OK, logs identical; mx_curve5ax_test
  OK. App save / reopen check on 5 Curve ops (mx_curve5ax.md 7): opens clean, op unchanged.
## 2026-12-02: y2018-save - saving into Mastercam 2018 parts, g 11 tail, 2018 record survey (branch y2018-save from master 0a7f87d0; formats/mcam_2018.md; PENDING Y18-1 / Y18-2)
- DONE: every record the save writes into a 2018 part is in the 2018 layout (mcam_2018.md 6): OP_ID +8 (mcam_op_rec_2018), TP_ID 0x398
  (16 bytes at +0x98, mcam_tp_rec_2018; measured on 2,701 twin records), NCI_ID 0xba, NCI records widened (mcam_nci_widen), header u64
  +0x78 / +0x80 / +0x88 (measured 262 / 66 / 262 twins). Fixed on the way (all pre-existing, 2018 parts only): the header was written
  with the 2017 offsets (setup / NCI position / max id corrupted on every save); an edited stored op was rebuilt from the defaults
  library's op (its 0x2940 record never matched); copied TP records patched 0x10 early (tab rewrite); a regenerated / reversed /
  deleted op's stored section was not found (-2 op id read at +0x1c, 2018: +0x24).
- DONE: g 11 2018 tail (three doubles at +0x78) measured per op on 343,018 twin records (mcam_2018.md 5): 0 in 42 ops, = the tip in 21,
  on the ball / at dia / 2 for flat tools in the rest - a tool-surface point, meaning NOT DECODED; kept (2017 +0x70) and written back:
  NCI round trip of all 87 2018 parts byte for byte (2,110,968 records); sections with g 11 are now widened instead of kept stored.
- DONE: record-kind survey of the 262 twins (mcam_2018.md 7): same / converted / unknown per kind with counts.
- Twin check (twinsave.py + savecmp.c, mcam_2018.md 6.1): new Contour 162 / 162 pairs header + NCI positions ok and record sizes =
  converted 2017; 144 reopen the same, the 18 others had different inputs (2018 tools only in the TlMgr archive -> default D6.0 tool,
  different chain 0, different tool numbering / op counts); regenerated stored op 6 / 6 ok. Every new-op section of a 2018 part lacks
  the 6 view records 20010-20015 (Y18-1).
- TODO (2018 layouts NOT DECODED, mcam_2018.md 7): MastercamPlanes archive schema 5 (ASSOC 36; Y18-1), TlMgr archive (ASSOC 33: tools
  of 2018 parts without TL_ID records not read, tool edits not written), 3D OP_ID records (+7 in 7 twins; 3D ops still refused in 2018
  parts), ASSOC 38 (+6), ASSOC 42 and 0x200 sub 12 (2018 only), 0x200 sub 17 / 18 sizes; the g 11 tail's meaning.
- Suites vs rg_m11 (2026-12-02, scratchpad y18/suites): op 91/798 (rg_m11 96: the 5 lgrv_* goldens int-m11 re-blessed after that run;
  the 88 common failing outputs identical), stockplanes 18/146, misc 5/131, wf 1/545 - same lists, failing outputs identical; fileop
  205/205 identical; nci_display_test / mx_display_test OK (same counts).
## 2026-12-02: Router Block Drilling (branch router-blockdrill from ctour-tab-rapid c188d0bd, not merged; formats/router_blockdrill.md)
- DONE: regeneration of stored Block Drill ops (opcode 306): mcmill bnci_multi_drill @18019d680 + FUN_18019fbd0 (head placement),
  FUN_1801a0ae0 / FUN_1801a0c40, mccore get_htl_list_ent_idn @18003be60 (head ASSOC 0x10 -> links 0x11 -> tools 3), bnci_wr_83
  @180091600, bnci_wr_20300 @180090a20; 81 +0xa8 / 100 +0xc8 = the hole diameter. viewer/nci_write.c blockdrill_section (nciw_section,
  `cam_cli PART nciw ID OUT`). The app / fileop regenerate of a 306 op stays refused: the CamOp save path would write it as a plain
  Drill (tried: reopened with T0, no toolpath) - TODO: a 306 save path (op record + the NCI section from blockdrill_section).
- Oracle: router.mcam_8 op 1: 204 / 204 NCI records after the 1002 byte-equal, 101 / 101 moves; 20300 / 20800 / 1002 equal.
- LEFT: the gallery item stays greyed - the Block Drill op dialog (aggregate pick, creation of the head ASSOC 0x10 / 0x11 / 3 records
  from the .mcam-rmd components) and Router_MM's op-306 defaults are NOT DECODED. Refused: rotary, subprogram, op_is_opid, solids,
  non-Top views, a machine group with stock (DAT_1804f1840 NOT DECODED). FUN_1801a0c40's replacing value UNVERIFIED (all 0 in the
  sample); multi-hole blocks not exercised (the sample's blocks hold one hole each). Generic sof stand-ins before the 1002 (tool
  assembly 20004-20007 / 20020 / 20021, 0xFE tail fills of 1013 / 1020 / 20001-20019, 1012 +0x2c, 1016, 1028) also differ here.
- DONE (after merging master 0a7f87d0+int-m12): the app's Regenerate of a stored 306 op + save (cui_dirty.c regen_prep, Op.nci_inplace,
  mcam_saveops.c): the record kept but +0xe8 / +0xec / +0xfc, tp / head records untouched, the old section dropped and the new one
  appended (Mastercam bnci_section). router.mcam_8 regenerate + save + reopen: tools/tests/blockdrill_save_cmp.py 9 / 9 (204 / 204
  records after the 1002). Scene op rbd_regen_save.
- New op (gallery item): still greyed - router_blockdrill.md 6: the defaults' head import (Router_Inch op 306 carries head 486,
  Router_MM none), BlockselectpgDlg (mccore @180ce96c0, not in the decomp), HSTMultiDrillPage, CToolProp::GetAggregateBlockIdn
  (decoded: picks the part's head of the block tool's slot) NOT DECODED / not ported.
- PENDING (user_decisions.md): RBD-1 active view = Top; RBD-2 undrillable points not deleted from the op; RBD-3 the display after
  Regenerate stays the stored toolpath until reopen.
- DONE: bnci_wr_1028 / 1029 head fields (op +0xb0 head + first link; router.mcam_8 op 1 both records now equal; NCI writer oracle over
  the user parts 93379 / 94897 = int_m12's cam_cli, no line changed).
- Regression vs rg_m12 (2026-12-03, scratchpad bd_suites_m12; master 0a7f87d0+int-m12 merged in): op 91/801 = rg_m12's 92/799 less
  rmg_oracle_regen (re-blessed on master after rg_m12) + rbd_regen / rbd_regen_save (pass); stockplanes 19/159 = rg_m12's 20/158 less
  rmg_sample / rmg_save_reopen (re-blessed on master) + rbd_gallery (display point counts 8 -> 400 from master's NCI display: re-blessed);
  misc 5/131, wf 1/545 same sets; every common failing output identical; fileop 0/205.
- Scenes: op rbd_regen (the app's refusal keeps the stored op: T2 8 pts), stockplanes rbd_gallery (router.mcam_8's group; Block
  Drilling greyed) - blessed new.
- Regression vs rg_p1 (2026-12-02, scratchpad bd_suites): op 92/793 = rg_p1's 91 + rbd_regen (then blessed); stockplanes 19/159 = rg_p1's
  18 + the first version of the new scene (replaced by rbd_gallery, blessed); misc 5/129, wf 1/545 same sets; every failing output
  identical to rg_p1's (88 + 18 + 5 + 1); fileop 0/205.
## 2026-12-03: part-plane regression fix (branch ctour-flat-fix from ctour-flat 59d0f94f, not merged)
- Integration (int_m16, stockplanes prb_regen): db61a890 took a part plane (id > 7) for every op type; prb_ex1.mcx-9 (Probing Example 1,
  plane id 9 = Top at (46.73, -56.48, 7.3), WCS the same) then generated face op 1 / contour op 6 20 mm off. Cause: not the plane - the
  ops' chains name a solid (id 136; no wireframe entity has it) and cam_chain_from_idns (cam_fileop.c) takes the solid's loop, not the
  edge Mastercam chained (the NCI: an r 6 pass round the r 10 hole at (84.46, -53.61), ent 602's place, depth -21 in the plane). Solid-edge
  chain resolution: NOT DECODED here.
- DONE 2f5a304e: a part plane is generated only for Contour on wireframe chains (what was oracled: WCS_EX-0, AEROSPACE, SWARF); other
  types and solid chains refuse as before db61a890 (CamParams.part_plane, cam_generate).
- prb_ex1 with ORACLE_FILEOP=1: ops 1 / 5 / 6 refused. Without it (the oracle's own --set path, no planes): face op 1 refused again;
  contour op 6 (20 mm, solid chain) and drill op 5 ("no drill points") are the same with a binary from before db61a890 (ctour-samples):
  not this regression.
- Checks: 149 / 149 user, 69 / 69 tab, 20 / 22 sample contour ops; pass oracle 149 / 149; sampled oracle identical to 74fb5b1c. Suites
  (rf/suites7): op 91 / 799, misc 5 / 131, wf 1 / 545 the same DIFF lists as rg_m14 / ctour-flat, fileop 205 / 0 differ; vs suites6 only
  run-to-run UI text.

## 2026-12-03: a chain nearly in the tool plane (branch ctour-flat from ctour-tplane 987ff113, not merged)
- Decoded: how Contour takes a chain in another tool plane (bnci_ctour decomp/mcmill_ctour.c l.1422-1475 and its callees).
  - check_chains_3d_view (decomp/mccore_chain_range.c l.6120-6334, the op's view): lines / arcs by their end Z in the tool view against
    the first entity's start Z within chain_plane_tol (config 1002); an arc whose view is not parallel by views_parallel
    (|z row . z row| > 0.9999996, decomp/xform/gaps/mc_views.c l.261-292); splines sampled 3..7 times, NURBS by control points. Any ->
    ctour_3d.
  - chain_to_ctour_array_break (mccore 0x180283120, decomp/mccore_spline_brk.c l.50-686) in the tool view: line ends world_to_2d;
    splines broken in 3D by FUN_180282bd0 and the points world_to_2d; an arc of a view parallel by views_parallel (or any arc whose
    z rows' dot is >= 2e-7 when not ctour_3d) an arc record: ends world_to_2d, centre view_to_world(arc view) -> world_to_view(tool
    view), sense flipped by a negative sweep and by a negative dot of the views' z rows (l.453-517); with ctour_3d any other arc
    FUN_180282870 (decompiled 2026-12-03, not in decomp/: n = round(|sweep| / sqrt(8 tol / r)), 0 -> 1, tol = **ctour_prm = record
    0x1228; points at equal arc length from the chained start by creep_along_ent, world_to_2d, recorded when > tol (config 1000) from
    the last record in x or y); without ctour_3d an arc whose view is perpendicular (dot < 2e-7) becomes a line record.
  - views_equal(C-plane, T-plane) (l.1428): equal -> set_depths(op, the first record's Z); else (2D only; ctour_3d -> warning 0x938)
    the C-plane must be parallel to the T-plane (warning 0x939 beyond 2e-7) and view_to_plane >= 0 (0x93a).
  - With ctour_3d and absolute depth: no 3D type (set_ctour_type l.354 only with incremental depth), not the narrow FUN_18005ef90 case,
    no connect_3d_moves (incremental only): the 2D contour loop on the projected records. Its 3D branches (FUN_18005b340 l.1870-1916:
    the next depth's reference = prev_gr_nci_pt's Z, adjust_depths_3d between depths and after the chain) are NOT DECODED (adjust_depths_3d).
- AEROSPACE / SWARF op 1 measured: the arcs' views 23 / 24 are 0.17 / 0.11 deg off the tool plane (|dot| 0.9999959 / 0.9999981, below
  0.9999996) -> ctour_3d; depth absolute (-131.7927) -> the 2D contour of the projected chain. (Not "nearly flat -> flattened": the
  chain is 3D for Mastercam, and absolute depth makes the 3D contour flat.)
- DONE 74fb5b1c (viewer/cam2d.c cam_generate / gen_contour / cam_chain_polyline, mcam_load.c mcam_spline_rec_xf): in another tool
  plane the spline records go to op coordinates, a parallel-but-not-exact arc becomes the projected arc, a non-parallel arc keeps its
  view in op coordinates and is broken as FUN_180282870; the chain test is check_chains_3d_view (ct_chain_3d_view, chain_plane_tol);
  a 3D chain with absolute depth runs the 2D contour - only with one chain and no depth cuts (adjust_depths_3d), else refused; with
  incremental depth refused (in another plane: NOT PORTED). AEROSPACE op 1 and SWARF 5-AXIS_RAILS-AEROSPACE PART op 1: 21 / 21 records.
  Sample contours 18 -> 20 / 22; 149 / 149 user, 69 / 69 tab ops.
- Checks at 74fb5b1c: tab_nci_cmp --writer 149 / 149 user, 69 / 69 tab, 20 / 22 sample contour ops (none worse); pass oracle
  (nci_save_oracle, 149 user ops) 149 / 149 same moves; sampled oracle 149 / 149 median 0.004 worst 0.006, 0 better 0 worse.
- Suites vs <scratch> (scratchpad rf/suites6): op 91 / 799, misc 5 / 131, wf 1 / 545 - the same
  DIFF lists as rg_m14; fileop 205 files, 0 differ from rg_m14. Against this branch's base run (suites5) no output changed in any
  suite beyond run-to-run UI text (timestamps, a print file name, a view height / view index in two wireframe UI logs, none compared);
  op/n tramming-rod NC files differ from rg_m14 as at the base (the ctour-ramp-fix / ctour-samples changes, explained there). Nothing
  re-blessed.
- PENDING: none.
- LEFT: TOOL AXIS CONTROL op 5 / 6 (incremental depth, compensation: the 3D contour with connect_3d_moves, NOT DECODED / NOT PORTED);
  Top plane still uses our CAM_SYS_TOL flatness test (cam_chain_3d), not chain_plane_tol / views_parallel - not changed here (no
  oracle op); a 3D chain with absolute depth and several chains / depth cuts (adjust_depths_3d) refused.

## 2026-12-03: sample contours on other tool planes (branch ctour-tplane from ctour-samples 2312144e, not merged)
- The 8 refused sample contour ops: their views name the part's own planes (ids > 7). Decoded: ProcessAssocOperation
  (decomp/mccore_tooladd.c l.326-327, 435-438) maps the view's plane id to the part's plane, and the NCI / engine frame is wpt_to_op
  (mccore 0x1800a5950, decomp/mccore_opview.c l.96-123: the Tplane rows . (p - the Tplane origin) - the WCS plays no part; the move
  writer mccore_moves.c l.330-365 subtracts the active origin in view coordinates the same way).
- DONE, one cause per commit; sample-part contour ops 14 -> 18 / 22 NCI-exact (WCS_EX-0_PROGRAMMED op 1 / 3, .mcam and .mcx-9):
  1. db61a890 a view naming a part plane (planes_list, same matrix + origin) is that plane: cam2d.c cam_planes_from_record_f (also the
     save path's same-planes test, mcam_saveops.c). A view differing from its plane (ConvertNoWorkOffset) or a missing id
     (SearchPlanePtr): still refused (NOT PORTED, none in the corpus).
  2. f1f81446 the next pass of a chain is approached at set_heights(its depth, its depth's top) (FUN_180045770 l.6113-6131 /
     l.6610-6616; set_heights(min, top) decomp/pocket_b6/decomp_comp_pock_bnds_more.c l.583-652): the incremental feed plane / retract on
     the depth cut above, not the depth just cut.
  3. 7f942e8f keep tool down (FUN_18005b340 l.1685-1700, FUN_180053e70): the link to the next pass's own start tested against that
     pass's path, the +- D/2 lines for Computer / Wear / Reverse wear (cc_in_computer); depth keep-down (op +0x829) only between
     depths when the depth copies make the passes (no taper, no per-depth entry / exit FUN_1801bfd20, no tabs: l.1530-1539).
- Each checked on the 149 user + 69 tab + 22 sample contour ops at the end of the three (149 / 149, 69 / 69, 18 / 22, none worse; the
  three were built and checked on the WCS ops one after the other, the full corpus once after the third).
- Pass oracle (nci_save_oracle, 149 user contour ops) 149 / 149 same moves; sampled oracle 149 / 149 median 0.004 worst 0.006, 0 better
  0 worse.
- Suites vs <scratch> (scratchpad rf/suites5, at 7f942e8f): misc 5 / 131, wf 1 / 545 the same files,
  identical outputs; fileop 44 / 205 differ - the ctour-ramp-fix / ctour-samples set (identical to this branch's base, suites4); op
  93 / 799 (rg_m13 91 / 801): the only outputs changed by this branch are rt_contour / w_pf_widgets .nc (multi passes at one depth,
  feed plane 10 incremental: the next pass approached at Z10 not Z10.5 - commit 2's rule, WCS_EX's NCI) - re-blessed 844b5009; the
  other differing outputs (tramming-rod NC, rt_* "N pts") are ctour-ramp-fix / ctour-samples changes already explained there.
- PENDING: none.
- LEFT, now refused for other reasons (planes read):
  - AEROSPACE op 1 / SWARF 5-AXIS_RAILS-AEROSPACE PART op 1 (Tplane id 53 rotated about Y at (27685.8, 0, 3532.05), WCS Bottom): the
    chain holds a spline curve and arcs whose planes are 0.1-0.2 deg off the tool plane (views 23 / 24); the NCI is flat lines at one
    depth. Tried (not committed): the spline record moved into op coordinates (parametric constant terms / NURBS control points through
    wpt_to_op) - then the arcs refuse it. How Mastercam flattens a chain that nearly lies in the tool plane (check_chains_3d's tolerance,
    chain_to_ctour_array_break in the chain's view, views_equal / view_to_plane, decomp/mcmill_ctour.c l.1422-1450) is NOT DECODED.
  - TOOL AXIS CONTROL op 5 / 6 (Tplanes id 52 / 9, arbitrary matrices at the origin): the chain holds arcs of another view (view 20,
    a 3D chain in the tool plane); moved into op coordinates it reaches the 3D contour with compensation, NOT DECODED also in Top
    (connect_3d_moves needs the offset records' chain entity / parameter, ccomp_pock_from_ctour).

## 2026-12-03: sample-part contours against the NCI (branch ctour-samples from ctour-ramp-fix af6b2390, not merged)
- tools/tests/tab_nci_cmp.py --writer (f9989318, 3ccaac4b): our moves as viewer/nci_write.c records them (ct_lin_mill's same-point
  rule and rapid split; cam_cli --moves-rec = --moves-full + sof / apl / cc + the point in the op's tool plane) and, for a tool plane
  other than Top, compared in that plane (the NCI's line records are tool-plane coordinates; mcam_ops converts only arcs). A001 op
  1 / 7 / 8 / 10 / 11 no longer show as mismatches: 149 / 149 user contour ops exact with --writer.
- DONE, one cause per commit, the 22 readable sample-part contour ops (2017 / X9 handbook files) 5 -> 14 / 22 exact:
  1. 6e4190f8 the op's end feeds up to the incremental feed plane over the last depth when clearance or retract is on
     (FUN_180045770 l.6983-6995): CHGREC_EX1_REV-A op 1.
  2. 8c7267df the op's end clear_moves to the clearance (not the retract height first): CONTROL HORN op 1.
  3. dacad1b8 an incremental top / depth on each chain's own z (bnci_ctour set_depths per chain, l.1470 / 1483 / 2089 / 2101):
     MULTI LEVEL POCKETS op 1.
  4. 1ad74325 clearance on (0x179) / only at start and end (0x319) read for the contour (ht_rel's clear_move height between chains).
  5. a7fdf3f5 an approach from above the retract height crosses there and goes down to the feed plane (rapid_xy_move + plunge_move):
     CLEARANCE PLANE op 1 (with 4).
  6. 3ccaac4b (comparator) TOOL AXIS CONTROL op 8, a side tool plane.
  (each in .mcam and .mcx-9 where both exist)
- After each: 149 / 149 user contour ops, 69 / 69 tab ops (--writer), none of the sample ops worse.
  7. 691d1f84 the per-chain depth shift (3) measured from the first chain's z, not the reader's dep_cz: an op made in the app has
     dep_cz 0 with its top / final already on chain 0 (op scene op_sld_reopen went to G1 Z97 for Z47); stored ops unchanged.
- Pass oracle (nci_save_oracle, the 149 user contour ops) 149 / 149 same moves; sampled oracle 149 / 149 median 0.004 worst 0.006,
  0 better 0 worse (as at 2346021e).
- Suites vs <scratch> (scratchpad rf/suites4, at 691d1f84): misc 5 / 131, wf 1 / 545 the same
  files, identical outputs; fileop 44 / 205 differ, identical to round 2's (no fileop part has a changed op); op 96 / 799 (rg_m12
  92): new dlg_link_rows / w_link_widgets .nc (the op's end G0 Z30 + Z40 -> G0 Z40 = 2) and pv_stored_changed / pv_stored_ok /
  pv_widget (tramming-rod op 5's toolpath hash: its end drops the same Z25 before Z60; tramming-rod op 4 / 5 match the stored NCI
  record for record) - re-blessed 1bf7b7ad; rmg_oracle_regen passes (as in round 2); the 4 tramming-rod NC files that fail in
  rg_m12 too changed only in that Z25 line - not re-blessed.
- PENDING: none.
- LEFT (NOT PORTED): 8 sample contour ops refused - tool planes that are not a system plane at the world origin (WCS_EX-0_PROGRAMMED
  op 1 / 3 in .mcam and .mcx-9, AEROSPACE op 1, SWARF 5-AXIS_RAILS-AEROSPACE PART op 1, TOOL AXIS CONTROL op 5 / 6): cam2d.c
  cam_planes_from_record; arbitrary planes (matrix + origin through tool / construction plane / WCS, save, post) are a feature of
  their own, not a contour cause.

## 2026-12-02: contour tab ops against the NCI (branch ctour-ramp-fix from ctour-tab-rapid c188d0bd, not merged)
- DONE: all 69 stored Contour ops with tabs (68 Ramp + router.mcam_8 op 2 Full) match their NCI record for record, kind + XYZ + feed
  (tools/tests/tab_nci_cmp.py --dedup; was 47 / 69). Four causes, one commit each:
  1. 407f855d 2D chamfer incremental heights: the reader moves a chamfer op's top to the final Z, ht_rel took the incremental
     values off that top (BRACKET4 / bracket4-dashed op 21: retract 19.5 between chains, was 24); CamParams.ht_dtop
     (contour_100_plan.md "2D chamfer: incremental heights").
  2. f80e4101 NS-3 arc tags: the sweep test with the radial test's closeness along the arc (buckle-v10 op 13, v11 / v12 op 14:
     the chord to the next ring entity a few 1e-9 past the arc's end went out as a G1) (nci_save.md 7.2).
  3. 6b97625c tab lengths and points along the ctour's true arcs (the tab writer FUN_180056be0 measures its entities; seg_tlen /
     seg_tpt) and helical arc records for ramps on arcs (NAKTO op 5, buckle-v6 / v7 / v8 op 16 / 30, v11 / v12 op 13 / 19)
     (contour_100_plan.md "measured along the ctour's entities").
  4. 47b2145b the offset input as Mastercam's ctour (chain_to_ctour_array_break 0x180283120 + ctour_to_pock_bound 0x1805d6020 /
     constr_ns_arc 0x1804b5c00: an arc's radius from its centre to the previous entity's end) and the pass polyline at entity ends
     (buckle-v6..v9 op 28, v11 / v12 op 18; formats/mcce_ctour_offset.md 4.1).
- Checks: user-part contour ops 135 / 149 NCI-exact (was 109), none worse; 22 readable sample-part contour ops unchanged; sampled
  oracle 149 / 149 median 0.004 worst 0.010, 2 better 0 worse; MCCE DLL oracle on the new inputs corpus 781 / 781, var 4800, syn 18000.
- Suites vs <scratch>: op 91 / 792, misc 5 / 129, wf 1 / 545 differ - the same files, identical
  outputs (nothing new, nothing re-blessed). fileop 44 / 205 differ, all Contour: 31 closer to the NCI (the ops above + buckle-v10 op
  12 130 -> 115 mismatches), 13 NCI-exact before and after (buckle-v10 op 4, v11 / v12 op 4 / 11 / 21, v6..v9 op 18 / 19, v9 op 43 /
  48) whose .m chord samples moved (ring vertices at entity ends; arc tags) with the same NCI records and the same sampled oracle.
- 2026-12-03, round 2 (master 4d10a615 merged in, 4ab33978; baseline rg_m12): the 14 user contour ops without tabs.
  - A001 op 1 / 7 / 8 / 10 / 11: no engine cause - through the NCI writer (tools/tests/nci_save_oracle.py) all 5 were already the
    stored section move for move; tab_nci_cmp reads the moves before the writer, whose same-point rule and rapid split
    (ct_lin_mill, nci_save.md 7.2) remove / split what it counts.
  - 4877c01d lead arcs = one arc record each (FUN_180051990's lead pieces; lead_in / lead_out wrote untagged chords): BRACKET4 /
    bracket4-dashed op 2 / 5, buckle-v9-back / buckle-v10-back op 1 (contour_100_plan.md "lead arc records").
  - 2cc848cf lead gouge check: the band (1 % of D) measured to the offset's true arcs, not the chords (BRACKET4 / -dashed op 9: lead
    line to x 8.9352, was 8.9342).
  - 2346021e closed ring: the start at the ring's own corner vertex (McceEnt.src_ent 0) when the start is a corner, and the ring's
    open closing joint is the depth link's, not the pass's (buckle-v10 op 12; nci_save.md 7.2).
  - Result: user contour ops 135 -> 144 / 149 tab_nci_cmp-exact, the other 5 (A001) same moves through the writer: **149 / 149
    contour sections reproduce Mastercam's NCI move for move** (nci_save_oracle; 140 at the merge). 69 / 69 tab ops; sample-part
    contour ops 1 -> 5 / 22, none worse.
  - Suites vs <scratch> (scratchpad suites2): misc 5 / 131, wf 1 / 545 the same files, identical;
    op 95 / 799 (rg_m12 92): new op_rename_empty / op_rename_new (.txt + .nc) / rt_arcf_b10_contour .nc = the lead arcs as G3 R10
    records (were 25 chords) and the display's point count of that op (63 -> 79) - re-blessed; rmg_oracle_regen now passes; 8 failing
    as in rg_m12 (rt_break_thru, rt_contour, rt_depth_cuts, rt_lead_adjust, rt_lead_b34fix, rt_lead_sides, rt_mp_spin,
    rt_tabcut_sep_rt) changed only in their "N pts" lines (lead arcs drawn as arcs) - not re-blessed (they fail for other reasons).
    fileop 44 / 205 differ, all Contour and all NCI-exact now (round 1's 44 less buckle-v11 / v12 op 14, plus BRACKET4 / -dashed op 9 and
    buckle-v10 op 12).
- LEFT: sample-part contour ops not exact (CHGREC_EX1_REV-A, CONTROL HORN, CLEARANCE PLANE, MULTI LEVEL POCKETS, AEROSPACE, ...;
  smpct list in the run notes), not examined; tab_nci_cmp could apply the writer's same-point / rapid-split rules (ours, a test tool).
## 2026-12-03 (night): 3D Flowline part 3 (branch srf-flowline3 from cde295ea, not merged; formats/surf_flowline.md 9, 11, M, N; PENDING FL-4..FL-6)
- DONE FL-d (part): dialog 141 Flowline data ported as the new-op step (viewer-qt/src/flowdlg.cpp, cui_chain.c ms_flow_data, script
  step flowdata:F,G[,E] / flowdata:cancel, goldens gen_sfflow_one / gen_sfflow_cancel), with the display decoded (appendix N): the
  boundary-pass file's lines and the G arrows (cam3d_sflow.c cam_sflow_preview; MCAMUI_FLOW_DUMP=1 prints them when scripted).
- DONE: bull / flat tools (appendix M): FUN_18059c680 mode 2 every branch, FUN_1805851e0, FUN_18003cd50's flat term, Tip / Center,
  FUN_18003f070's tilt; max short gap for h >= D / 2 fixed (pct x D / 2); Offset (F bit 1) without the gouge check.
- DONE: Plot edges (N 3.1) as overlay (colour 12 / 9 edges, connection end points).
- DONE FL-g (FL-4): answered 2026-12-03 "Accept overlay"; gallery / menu item enabled (branch dec-1203, surf_flowline.md 11).
- TODO FL-h (FL-5 / FL-6): the gouge machine model for non-ball tools (FUN_18007d780's flat shift) and DAT_1804e6614 (Offset + gouge).
- TODO FL-i: an oracle with a bull nose tool (none in the corpus has op 14 NCI with r < R).
- Regression (scratchpad rg3) vs rg_m14 (master 747f682f): failing sets identical in op (91, plus the 5 new gen_sfflow_* scenes passing),
  srf (0), wf (1), misc (5); changed outputs only the 10 op Contour 'N pts' lines and fileop the 44 Contour ops of master's
  ctour-ramp-fix (not in this branch; vs this branch's own base cde295ea: 0 changed outputs, fileop 0/205); 3D oracles identical
  (sfflow_oracle unchanged).

## 2026-12-03 (later): 3D Flowline part 2 (branch srf-flowline2 from 06b1fc25, not merged; formats/surf_flowline.md 4.1, 9-11, I-L; PENDING FL-1..FL-4)
- DONE FL-1: decoded the topology (FUN_180063620 boundaries, FUN_180056ef0 / FUN_180053540 connections and their 7a / 7c / 7e fields,
  FUN_18005cb60 orientation flood, FUN_180067260 / FUN_1800674d0 processing order, the edge map) and ported it
  (viewer/cam3d_sflow_topo.inc): per-surface dir / +0x82 / +0x84, keyed rows (band, line), fillers and the dedup, the partner flush of
  write_surfs_prior_to_band, the chain by end matching. F bit 0 = 0 (lines along the other parameter) is no longer refused; the 0x1360 /
  0x1368 refusal narrowed to Rib cut 0x1362 (they are read only with it, K 3). Oracle unchanged (pointdev max 0.0004 / 0.0001), the
  rows now come in Mastercam's order. Helper approximations still ours: FL-1 in user_decisions.md.
- DONE: new-op wiring (appendix K): opcode CAM_SFFLOW -> 0xe, default_op op 14, pages Tool / 999 / 1041 (opdlg_fields.tsv s1041 spliced
  into cui_opfields.inc by hand: regenerating the whole file from this branch's script changes unrelated pages, see below), live fields.
- DONE: internal consistency, tools/tests/sfflow_consistency.sh (X9 / 2018 copies identical; G = 0..3 the same point set; F = 0 generates).
- DONE (srf-flowline3; FL-4 closed 2026-12-03) FL-d (FL-4): port dialog 141 (Flowline data) into ms_post_next step 3 once the arrows' geometry (the new engine's boundary-pass
  files) and Plot edges are decoded; then decide the gallery item.
- TODO FL-e (FL-2): find the extra u ~= 1 line (A == -1) on 984 / 985 / 1134 (appendix L 3: zone steps / +0x168 of 984).
- TODO FL-f (FL-3): decode FUN_18006b400 / FUN_18006d7f0 / FUN_18006d320 / FUN_180071770, then port the slice envelope (appendix J 6).
- NOTE: tools/gen_opdlg_fields.py run on this branch drops / rewrites 126 entries of other pages (240, 1802-1807, 2997, 2998, 10502 ...)
  compared with the committed cui_opfields.inc: the committed file was generated by a different script / exports state. Not touched
  here; worth a look before the next full regeneration.

## 2026-12-03: 3D Flowline, classic op 14 (branch srf-flowline from master 4d10a615, not merged; formats/surf_flowline.md; PENDING FL-1..FL-3)
- DONE: decoded the engine the stored op runs. With Single row only off (rec 0x1350 = 0, Mastercam's default) msurf_flow calls
  FUN_1800666b0 -> FUN_180066740 (CFlowToolPath). The doc covers the record fields, make_raw_flowlines' scallop / chord lists
  (FUN_180581f00 mode branches, FUN_18059c680), zones / bands / rows (FUN_180054120, FUN_18005bda0, FUN_1800588b0), the lines
  (FUN_18003cd50: order, signs, trim cut), the join (FUN_180064f90), stage 2 (FUN_180076030 zigzag; FUN_180140d80 links, the type 1
  short gap) and the gouge envelope. The classic Single row only body is documented in appendix A only (not ported).
- DONE: port viewer/cam3d_sflow.c (CAM_SFFLOW, cam_cli sfflow; opcode 14 in cam_fileop / cam_cli saveref / mcam_saveops) and
  plm_raw_flowlines / plm_trim_loops in mcpartline_mesh.c. Oracle tools/tests/sfflow_oracle.sh on PROJECTBLEND op 12 (2017 and X9):
  oracle3d cut p95 0.026 / 0.053 (sampling); exact point-to-path max 0.0005 ref->ours, 0.0001 ours->ref.
- TODO FL-a: the gallery item stays greyed. To enable it, port the flowline-data step (set_flow_surf, the arrows dialog FUN_180045b20,
  cui_chain.c l.521) and the op-14 dialog pages / new-op defaults.
- TODO FL-b: decode FUN_180056ef0 / FUN_18005cb60 / FUN_180061f10 (FL-1) and write_surfs_prior_to_band (FL-2), then port the slice
  envelope of the gouge check (FL-3).
- TODO FL-c: still refused: Single row only (the classic body, appendix A), non-ball tools (FUN_1805851e0 / the flat terms), distance
  modes (FUN_18057e630), lines along u, reverse (0x1342 bit 1), check surfaces, 0x1360 / 0x1362 / 0x1368, link extension 0x1358.
- Corpus: one stored op 14 with NCI (PROJECTBLEND, 2017 + X9 copy); no op 8 (Flowline rough) with NCI.

## 2026-12-02: nci-display-fix2 - Top planes by plot_bnci, rotary axis, 2018 OP_ID (branch nci-display-fix2, from nci-display-fix; formats/mx_display.md 8, 10-12)
- DONE: ND-1..3 resolved by the Mastercam-default rule: one path for every plane - plane-2 arcs (-y, G3 = cw), no line from the tool
  change, drills 81 / 100 as plot_drill_move_wcs / plot_5ax_drill_move_wcs, nc_tol arc test (mx_display.md 8).
- DONE (part of ND-5): rotary axis type from the tool change (rotary_axis_bnci_to_params); type 2 drawn (millturn.mcam_8 ops 9-11 / 13,
  checked against Mastercam's setup sheet millturn.pdf), type 3 feeds drawn (mx_display.md 10).
- DONE: 2018 OP_ID layout (op +0x80 / +0x84 u64, fields from +0xf0 8 later; measured on 112 twin ops); Op.raw in the 2017 layout,
  save write-backs +8 (mx_display.md 11). Twins: NCI tool = slot tool 118/118 (before 0/118), regen 118/119 (before 53).
- DONE: post / post values / Reverse / Transform / bnci_update / mp nci_ascii read 2018 NCI normalized; the save widens a rewritten
  section back (mx_display.md 12). mp_cli on 2018 twins: BLOCK / CONTROL HORN / WCS_EX-0_PROGRAMMED NC = the 2017 NC (before: empty).
- TODO: type-3 rotary rapids (draw_rotary_line_wcs), type-1 wrapping, bp_simul_rot (ND-5 rest); g 11's 2018 tail (widen refuses a
  section with g 11 -> stored kept); new ops saved into a 2018 part still get 2017-layout OP_ID / NCI records; ND-4 PENDING.
- Suites vs rg_m9 (2026-12-02, <scratch>): op 209/793 -> 91/793 after re-blessing 118 scenes;
  stockplanes 66/146 -> 18/146 (48 re-blessed); planes 38/43 -> 36/43 (2 re-blessed: pl_bbox_tplane_part_ids, pl_view20_analyze_project);
  misc 5/131, wf 1/545 = rg_m9's lists; fileop 205/205 identical; nci_display_test / mx_display_test OK. Every re-blessed change is a
  stored op's drawn-point count (op lines / opsum tp): -1 per tool-change record (ND-2; checked per op = its 1002 count on BRACKET4,
  NAKTO-BRAKE-BRACKET / nakto_v20, tramming-rod, test-cube-10mm, thread-test, PROJECTLETTERS, ROUGHPROJNCI, Thread Milling, MXCURVE,
  saved-and-reopened new ops), Canned Cycle 8 -> 4 / Lathe Drill 7 -> 5 (ND-3), millturn.mcam_8 C-axis ops 0 -> 4 / 4 / 6 / 34 (ND-5,
  type 2). Record hashes (opsum rec) and every .nc / .mcamui output unchanged.

## 2026-12-02: NCI display fix - 2018 layout + tool planes (branch nci-display-fix, from mx-display; formats/mx_display.md 6-9; PENDING ND-1..ND-5)
- DONE: 2018 NCI records (u64 +0x10 / +0x18, every later field +8, measured on 75 2017 / 2018 pairs: 1,388,060 / 1,389,744 records equal)
  converted to the 2017 layout for the display, mcam_op_nci_section and Backplot / NCI extents (no more phantom ops; 2018 g 11 drawn).
  Every motion record (G0-G3, 81) in a non-identity tool plane and every lathe op goes through view_to_world (bp_nci_view + origin)
  with init_plot_vars' first-point rule (mccore plot_bnci / mastercam.dll plot_to_3d_pt_wcs / plot_to_3d_arc_wcs). Identity planes
  byte-identical. tools/tests/nci_display_test.sh: 662 ops, tool DIFF 0, seq DIFF 0, phantom 0; mx_display_test 397 ops / 2,206,228 OK.
- Suites vs rg_m9 (2026-12-02): op 142/793 -> 91/793 after re-blessing 51 lathe / mill-turn scenes (lathe.mcam_8 / millturn.mcam_8:
  only the ops' pts counts change - lathe ops now on the profile, plane-2 arcs in Mastercam's direction; millturn C-axis ops 9-11 / 13
  left out, ND-5); 91 = rg_m9's 95 minus the 4 re-blessed at f4af7df9. planes 38/43 -> 36/43 after re-blessing pl_open_cplane
  (WCS_EX-0_PROGRAMMED: view 1 + origin, 5 tool-change start points gone) and pl_open_wcs_origin (TURNING lathe ops). stockplanes 18/146
  (rg_m9's 19 minus gp_project_newpart, re-blessed at f4af7df9), misc 5/131 and wf 1/545 = rg_m9's lists. fileop 205/205 identical; mx_display_test / nci_display_test OK.
- TODO: the other NCI readers on 2018 parts (post_read_part / stored_events post, cam_xformop, nci_reverse, cam_postvals, bnci_update,
  mp/nci_ascii, mcam_saveops NCI copy); the 2018 OP_ID record's +8 at +0x6e (comment / order / slot / regen read 8 bytes early);
  g 11's 2018 tail (three doubles) NOT DECODED.
- TODO: Backplot of 3-axis records in a tool plane (backplotbnci not decoded); rotary wrapping (draw_wrapped_line_wcs; ND-5); lathe views
  > 18; the nc_tol arc test; Top-plane plane-2 arcs / +0x50 line / drill shape (ND-1..ND-3, need re-bless if answered "fix").

## 2026-12-02: stored multiaxis display (branch mx-display, from mx-rotary4; formats/mx_display.md; PENDING M-6)
- DONE: g 11 records drawn as mccore plot_bnci draws them (tip line, rapid / feed colour, 1013 / 1014 tool plane), Backplot motions +
  vectors (19019), the post refuses multiaxis ops (M-3), Verify skips g 11 motions. tools/tests/mx_display_test.sh: 283 ops / 1,299,497
  records OK. Scenes op mx_disp_rotary / mx_disp_curve, misc mx_bp_curve / mx_bp_curve_vectors (blessed).
- Suites vs rg_m9: wf 1/545 (same output), misc 5/131 (rg_m9's 5, outputs identical; +2 new pass), op 91/793 (rg_m9's 95 minus 4
  rt_*nurbs_cap / pock_spl_stepback re-blessed at the int-m9 merge f4af7df9 after the rg_m9 run; +2 new pass), fileop 205/205 identical.
  No user / suite part holds g 11 records, so no existing scene changed.
- Backplot tool tilt on 5-axis moves (FUN_66d78a00 matrix path) NOT DECODED - M-6; vector width / Length / Connect / Shade readers.
- DONE on nci-display-fix (section above): 2018 NCI layout in the display / backplot; 3-axis records through the tool plane.
- Rotary-axis wrapping (1000-1002 +0x80 != 0: rotary_axis_bnci_to_params / draw_wrapped_line_wcs), the same-tool path continuation between
  ops (draw_bnci 1002 case), 5-axis drill's 81 / 100 records along the tool axis (plot_bnci case 0x51), bp_cc_in_control (FUN_66d19c90 op).
## 2026-12-02: grooving tool outline, Lathe Point (branch lathe-grvtool from lathe-groove-bdry 9ffb5427; not merged)
- DONE: LATHETOOLCLASS::MakeGroovingToolGeo 0x180185db0 (lathe_toolgeo.c: GRVINSERTCLASS::MakeGeo / MakeSvk5NRGeo for inserts 'n' / 'r',
  SetGroovingPrm, MakeGroovingHolder -> MakeOffsetGroovingHolder 'O', CalcToolCenter for type 2; formats/lathe_groove_bdry.md 9).
  LATHE_GROOVE_TOUCH_NONE removed (Q-LGR6 moot): TUTORIAL #1 op 4 and the X9 twin op 6 regenerate 58 / 58 with the components and the tool.
- DONE (bug found by it): lathe_rapid_apply mixed the NCI frame with the view frame (prev_nc_pt); the moves are now turned to the view frame and back
  (lathe_groove_bdry.md 9.1). Upper-turret parts unchanged.
- DONE: Lathe Point (opcode 65, cam2d.c gen_lathe_point; lathe_thread_drill.md 3.3): TUTORIAL #1 op 6 (2017) and X9 op 8 MATCH (1 move each) with
  and without LATHE_NEWOP_TEST_MILLTURN; tools/tests/lathe_point_test.sh. Later points with components refused (ToolDiffRapid / ToolDiffLin in
  update_boundaries_point, CalcRapidPts, warning 0x2c3 FUN_18000b8e0: NOT PORTED for this op); later points without components UNVERIFIED.
- Q-LGR7: kept refused, +0xb80 is not set for the op during the groove bnci (lathe_groove_bdry.md 9.2).
- TODO: grooving inserts 'p' / 'u' (MakeSvk4PGeo 0x180188950 / MakeSvk4UGeo 0x180188c00) and the others (MakeTNGeo 0x18018a1e0); holders 'S'
  (MakeStraightGroovingHolder 0x180188100), 'I' / 'F' (MakeIDFaceGroovingHolder 0x180185f50 + RotateInsert Xform(-pi / 2)). The cutoff tool of
  the Point ops stops the start / end rapids at ModifyToolOrientAutomatic with a turret / B angle (warning only; the stored ops have no such move).
- Q-LGR8 (open, for the user): add_rapid_pts' -1 branch FUN_1801147c0 is interactive (Mastercam asks for an intermediate point, lathe_groove_bdry.md
  9.3). Keep refusing, or add the prompt to the Qt app's regeneration? CalcRapidPtsRhLh not read.
- Checks: lathe_*_test.sh all OK (groove: the origin-0 variant is now refused at make_one_cut's clearance split, expected with the tool touch);
  lathe_oracle.py lathe.mcam_8 / millturn.mcam_8: as before (lathe op 2: 85 / 84, the extra final G0 also from master's cam_cli - pre-existing).
  Suites vs rg_m9 (Qt app built in this tree, screenshots linked to the main checkout, fresh folder): wf 1/545 (same set), misc 5/129 (same
  set), stockplanes 18/146 (rg_m9 19: gp_project_newpart not reproduced), op 91/796 (rg_m9 95/791: the 4 nurbs-cap / spline-stepback pocket
  scenes no longer differ - fixed in this base, not by this branch; no new diff; lgrv_new / lgrv_gen_lathe equal); lathe_groove_new_test OK.
## 2026-12-02: router machine group (branch router-mgroup from master 3422cce3, not merged; formats/router_machine_group.md)
- DONE: Machine > Router > Default (FUN_18026b210 router branch: config 25002, FUN_180260fb0(0x40), FUN_18026d430(5)) and Groups > New
  Machine group > Router (OnRclick 0xe24) make a type-5 machine group + Toolpath Group-1 (mg_create(5, ·)); File > New with 16017 = 5;
  the first toolpath with the Router product. A router group's new operations take their defaults from the group control's
  OpDfltsFile (default_ops_get; = config 2403 Router_MM / Router_Inch for a new group); mill unchanged. `MGROUP ROUTER` project line.
  Router gallery items = the mill FT functions (enables equal to mill's); Saw / Block Drilling greyed.
- Oracle: router.mcam_8 (SST Samples Router.mcam, X9) op 2 Contour: fileop p95 0.000 / 0.000, max 0.142 in; app regenerate: feed moves
  22 / 22 identical, 4 rapids fewer (tab hop down to the feed plane, Contour tab engine, mill too).
- Scenes: stockplanes rmg_ribbon, rmg_menu, rmg_first_contour, rmg_pocket, rmg_save_reopen, rmg_save_bytes, rmg_project, rmg_mixed,
  rmg_gallery, rmg_sample; op rmg_oracle_regen.
- Regression vs rg_p1 (2026-12-02, scratchpad rmg_suites_2026-12-02): op 92/792 (= rg_p1's 91 + the new rmg_oracle_regen, blessed;
  88 common failing outputs identical), stockplanes 30/158 (= 18 + 12 new rmg_* goldens, blessed; 18 identical), misc 5/129, wf
  1/545, planes 36/43 same sets (3 saved parts differ only in their DATE stamps, as rg_m9 vs rg_p1), lp_path 0/42, fileop 0/205.
- PENDING (user_decisions.md): RMG-1 no mill fallback for a router group's missing defaults file; RMG-2 LMG-1..5 / LMG-7 applied to
  router (colour 12 / +0x13c 0 against the library's 10 / 1).
- DONE 2026-12-02 (branch ctour-tab-rapid from router-mgroup): the contour tab hop's rapid to the feed plane. A Full tab's end in a
  contour pass is mccore plunge_move after retract_move (rapid to the feed plane, plunge feed down); the lead at a tab's end was the
  Tab Cutoff pass's (formats/contour_100_plan.md "tab end - corrected 2026-12-02"). router.mcam_8 op 2: 37 / 37 NCI records (kind + XYZ +
  feed). Corpus: 69 stored Contour ops with tabs (1363 sample parts + 17 user parts + router.mcam_8), 1 Full (router op 2), 68 Ramp:
  only router op 2 changed (47 / 69 exact against the NCI, was 46); fileop 0/205 against rg_p1.
  Regression vs rg_p1 (scratchpad suites_ctr): op 97/792 = rg_p1's 91 (88 DIFF outputs identical + the 3 rt_pock_taper MISSING) + 6
  explained and re-blessed: rmg_oracle_regen.txt (221 -> 225 points, the 4 rapids), rt_tabs_full / rt_tabs_full_fp .txt + .nc (no lead
  at a contour pass's tab end; rapid to the feed plane, F = plunge), rt_tabs_b5 .nc (Partial descent at the plunge feed); misc 5/129
  and wf 1/545 same sets and outputs; fileop 0/205. rt_tabs_full* and the Partial descent feed: no stored op checks them (decode only).
- TODO: Saw (opcode 135, sawmill_assoc) and Block Drilling (opcode 306, multi_drill_assoc, NCI product 5): decode +
  port. cam_cli has no machine-group hook (CLI new ops take mill defaults).

## 2026-12-02: follow-ups from the int-m8 / int-m9 merges (master e11de49f; baseline rg_m9)
- Files page (Machine Group Properties): the Post label overflows with a long Linux path (ui_text_check, linux-paths LP-PATH-1); Mastercam
  shows the full path in a fixed label (FUN_1801e6720) - decide clip / elide (deviation: ask the user) or widen as Mastercam's dialog unit size.
- tools/tests/dim_compare.sh: BLESS=1 with SKIP_RUN=1 deletes the golden part dumps (it removes the written parts before checking SKIP_RUN).
- grp_defaults_file falls back to the shared Mill_MM / Mill_Inch defaults when a stored defaults path does not exist on this machine - ours,
  not decoded (pre-existing); ask the user (LMG follow-up).
- planes suite: 35/43 goldens stale on master already (rg_m8 run 2026-12-02); re-bless after checking each, separately from feature work.
- ui_text_check: 5 pre-existing problems on master (Plane Selection icon button, Chaining Options combo items, Lathe Rough "Entry amount:",
  the "Ruled/Lofted Surfaces" dock tab).
- Scene files with the Machine > Mill step but not in regress3: align, newop_audit, textcheck (rt3d / planes / tool were run 2026-12-02).
- Next for lathe on a new part: a tool source (L-10 "Show library tools", config 2351 Lathe Tool Library).

## 2026-12-02: Linux paths in the UI (branch linux-paths, not merged; user decision LP-PATH-1; formats/ui.md "Linux paths (LP-PATH-1)")
- DONE: paths.h path_for_display / path_from_user (tools/tests/lp_path_test.sh), core_ui ui_path; Machine Group Properties > Files
  (296 / 604 / 625 / 627 / 623 + "Invalid file name"), Select library tool 6410, the Mastercam-post refusal, Tool Manager / nesting
  report messages and Stock Setup's STL file show host paths; a picked STL below a drive mount is stored "C:\..." (scene lp_stl_drive:
  record +0x1271 = "C:\box_bin.stl", the untouched re-save byte-identical). golden_lib.sh turns the paths.conf roots into <SHARED> /
  <USER> / <DRIVE_X> in the text outputs; goldens re-blessed: stockplanes 16 (gp_* / lmg_menu), op 3 (dlg_tool_list*), tool 2
  (tm_open_starter / tm_open_noLib_ops) - each path text only.
- Suites vs rg_m8 (run <scratch>): wf 1/545, srf 0/122, chain 0/129, solid 2/335, misc 5/129, dim 0/91 -
  every output identical to rg_m8; op 94/780 (rg_m8 91: + the 3 dlg_tool_list* path goldens, re-blessed), stockplanes 40/138 (rg_m8
  18/132: + the 16 path goldens, re-blessed, + the 6 new lp_* outputs, blessed); units ALL PASS; fileop 205/205 identical; tool 82/226 vs
  rg_m5_x 80/226 (+ tm_open_starter / tm_open_noLib_ops, normaliser only, re-blessed).
- ANSWERED (user 2026-12-02): LP-PATH-2 keep, LP-PATH-3 keep, LP-PATH-4 the nesting report's "file not found" shows the host path
  as is (no upper-casing; implemented) - formats/user_decisions.md.
- Left: the Files page path fields are read-only (SaveControlToDb not ported): when they become editable, take the text with
  path_from_user(text, stored). st_file_rebuild (FUN_1801f2000) still checks the stored folder as written (a "C:\..." folder never
  rebuilds the name). The Files page decodes the shown host path as cp1252 (Cp1252::toQ) - a non-ASCII folder name from paths.conf / the
  disk (UTF-8) would show garbled. Messages of the Mastercam post engine (viewer/mp) are not mapped.
## 2026-12-05: probe-newop2 - new Probe op record, Web-Pocket error chain (branch probe-newop2 from master e440411f, not merged; formats/probe.md 15.12)
- DONE: probe_newop_rec 51 -> 53 (comment = GetOperationComment after edit_operation; +0x95 selected; File > Open clears +0x9b8 ..
  +0xae7 via op_paths_ok). Documented as session / UI state: +0x7e (Toolpaths Manager position at save), +0x96 (expanded), +0xd8
  (display). SetUserSafetyPlane: no caller in the install (closed).
- DONE: Web-Pocket parent-error chain (+0x44 = parent id; FUN_1800c8490 validation before generation; FUN_18013bc60 checks) ported
  in probe_moves.c wp_errors, replacing the wp_valid refusal. probe_newop_test 5 / 5 (was 4 / 5); new tools/tests/probe_wpvar_test.sh
  (Wine `paths`, default Web-Pocket with edited values) 5 / 5 MATCH.
- NOT DECODED: +0x94 cleared after regeneration, +0xc17, +0x930, +0x868 of copies, +0x80, the If statement's GetName (comment),
  the tool's slot / GeometryFile / DisplayType, op_paths_ok's NC re-path (file-system state).
- NOT PORTED: the arc filter block (session globals), init_misc_values (no post), the NC naming, the planes / GetMatchingWorkOffset;
  FUN_18013bc60's FUN_1801381a0 (prop 3) / FUN_1800505a0 (prop 5) checks; a Web-Pocket whose errors are on hidden properties only
  (refused).
- The Probe menu stays greyed (windows_checklist 17).

## 2026-12-02: Probe in the app (branch probe-ui from master 3422cce3; formats/probe.md 15)
- DONE A: Regenerate of a stored Probe op writes its whole NCI section (viewer/probe_nci.c + nci_write.c nciw_probe_section; core_ui
  cui_dirty.c probe_regen_index). `cam_cli PART probe-nci`, tools/tests/probe_nci_test.sh: not byte-identical to the stored sections -
  they were written by an older Mastercam / Renishaw (1013 mcamx8 library path, 1016 / 2000x layouts, circle-point bits); every
  Renishaw-computed point is bit-identical to Renishaw 2017 under Wine (141 / 141). 1040 / 1041 written as make_path does (PRB-12).
  Save + reopen of regenerated ops: sections identical (scene prb_regen).
- DONE B (partly): the Probing dialog (core_ui cui_probe.c, viewer-qt probedlg.cpp; Toolpaths manager edit of a Probe op opens it):
  tree + grid, LINEAR / DOUBLE / ANGLE / LONG / ENUM / POSITION edits, OK = program written back + comment + regeneration. Oracle
  tools/tests/probe_edit_test.sh --run: 22 / 22 edited cases (28 edits, 16 properties, Point / Plane / Circle / Web-Pocket / Cycle)
  Renishaw's moves == ours on our archives. NOT DECODED: what the ActiveX panes draw, TOLERANCE / string editors, the slot-55 handlers
  that unlock dependent properties (20 of the 42 Wine cases need them: refused), Apply / Help, the help pane.
- NOT DONE C: Toolpaths > Utilities > Probe stays greyed - new-op defaults (op record, statement class default values, names,
  ShowToolDialog, Probing configuration) NOT DECODED / not ported (probe.md 15.4, 15.5).
- NOT DONE D (edited programs): the project file does not replay probe edits. (The save of an edited program: DONE 2026-12-03, PRB-13
  "On by default".)
- FIXED: tools/tests/probe_wine_cases.sh's `eval "set -- $rest"` cut a position value at its first ';' on --run (now
  `set -f; set -- $rest; set +f`). Re-run of pg_grid / pc_circ / pg_tilt / pc_z8: 4 / 4 MATCH, archives identical to the existing
  ones (those were made without the bug).
- DONE (report): saved-text oracle for edits (probe_edit_test.sh step 5, tools/tests/probe_savecmp.py): 7 / 22 edited programs
  identical to Renishaw's SaveOperation text; 15 differ in visibility bits / two derived values set by the slot-55 handlers -> PRB-13
  cannot be lifted by this oracle (probe.md 15.3).
- DONE (decode, phase C): statement insert FUN_1800080a0, Cycle parent props 8 / 9 (safety plane, selected probe), default values =
  AddProperty helper stack arguments (Point checked by hand); Wine `newop` oracle + tools/tests/probe_newop_test.sh: Point / Plane /
  Circle / Cycle MATCH (no path), Web-Pocket now refused (wp_valid gate) where it made moves (probe.md 15.5).
- TODO (phase C): extend tools/probe_props.py to read each class's default / edit-flag / visibility arguments; build a new program
  from them and check it token by token against `newop`'s text; names / ids counters; then the Mastercam side (op record of
  init_operation(0x96), ShowToolDialog, Probing configuration registry values) - windows_checklist 17 for a real oracle.
- DONE (probe.md 15.6): Renishaw's load step ported (slot-55 handlers on (0x80, load) + the 70 visibility rules of the class inits,
  tools/probe_visrules.py -> viewer/probe_visrules.inc; probe_data.c prb_op_renishaw_load, used by cam_cli probe-edit and the Probing
  dialog): saved text 22 / 22 identical to Renishaw's (was 7 / 22), stored ops unchanged. Left: Update 0xb == 5 and Update -> Plane
  axis flags (refused NOT DECODED); the PROBE_DATA record length rule (PRB-13 (a)) still blocks the save.
- DONE: the shared harness exe rebuilt with `newop` (tools/probe_wine/build.sh, 2026-12-02).
- DONE (probe.md 15.7): the PROBE_DATA record writer (CProbeInterface::Serialize store branch, length 0x68 + body) behind
  MCAMUI_PRB13_WRITE=1; oracles: unedited parts == stored (v25 -> v26), 22 whole-part edits == Renishaw's text, 4 app saves round-trip.
  PRB-13 answered 2026-12-03 "On by default" (branch dec-1203: no switch). Harness `paths` now also writes SaveAsDatabase's file (dbsaved.RenPD).
- DONE (probe.md 15.8): property write order (CMap, 17 buckets, Park-Miller hash; 397 / 397 lines); every class's defaults read from
  the init's AddProperty helper arguments (tools/probe_x64sim.py, tools/probe_defaults.py -> viewer/probe_defaults.inc): all tokens of
  Point / Arc / Plane / Web-Pocket / Cycle / Side / End == the newop texts (Cycle 9 / 0x28 are program strings); names (max + 1 rule);
  port prb_new_statement / prb_new_name: Cycle / Point / Circle / Plane new ops == Renishaw's statement text (probe_newstmt_test.sh 4 / 4).
- DONE (probe.md 15.8): statement ids (FUN_1800d3ba0 largest + 1), Web-Pocket children (FUN_1801382d0 / FUN_18013a7d0): 5 / 5 new-op texts.
- DONE (probe.md 15.8): the new op's whole text (v26 header, "0", "", RENCDS; prb_new_op_text): 5 / 5 byte-identical to Renishaw's.
- DONE (decode, probe.md 15.9): op 150 has no defaults-file op (Mill_MM / Mill_Inch); ShowToolDialog's flow (probe DB -> Cycle prop 9,
  tool built from the probe's profile); the user's hive has no Mastercam Probing key.
- TODO (phase C, for the Probe menu; probe.md 15.9): set_op_prm_defaults(0x96) and probe_interface's op fill; port ShowToolDialog's
  probe DB read + tool creation; the CMCProbeDlg initial safety plane / approach distance (+0x4dc0 / +0x4db8); an oracle of a new
  op's record + NCI (windows_checklist 17); Web-Pocket child generation; an inch newop oracle.
- The TODO note "the two X9 sample parts cannot be re-saved" is outdated: Ex1 saves (with the tool manager archive warning).
- WAITING FOR THE USER: PRB-12 (PRB-13 answered 2026-12-03).
## 2026-12-02: probe Wine oracle (branch probe-wine from probe-port; formats/probe.md 13; PRB-3 (b) / PRB-4)
- DONE: tools/probe_wine harness runs the vendor Renishaw 2.1.0.26 DLLs unmodified under Wine (own prefix, null driver, systemd-run
  MemoryMax). Licence gate passed with Mastercam's own configuration (OEM string read at run time); no bypass.
- DONE (a)/(b): `paths` - all 6 stored probe ops with moves bit-identical to the stored NCI (137 points), 5 no-path ops agree.
- DONE (c): `stage1` (minimal, PRB_PST lines only) + `post` (CPostingEngine re-implemented, Renishaw post code) -> final NC for
  Ex1 / Ex2, 0 errors / warnings. Final NC stays local (RenPP-derived).
- DONE (d): make_input.py `--set OP:STMT:PROPID=VALUE` (checked on Ex1 op 7 Point1).
- TODO: re-run tools/probe_wine/setup.sh on the shared prefix (~/mastercam-re/work/probe/wineprefix) when no run is active: it
  registers MSXML6 (wineboot -u), needed by `post`. Until then use WINEPREFIX=~/mastercam-re/work/probe/wineprefix-post.
- TODO: run tools/probe_wine/make_local_secrets.sh in the main checkout after probe-wine (with its /local/ ignore rule) is merged.
- TODO: a real stage-1 NC from Mastercam (windows_checklist 15) to compare the PRB_PST text byte for byte with `stage1`.
- OPEN: UpdateWcs rotated planes (fixMatrix / FUN_18001c120) and GetPlanes order; op order of WriteProbeOperationData (archive
  order used).
## 2026-12-02: Probe phase 4 - stage-1 post (branch probe-post1, from probe-port 8b0fdd2c, not merged; formats/probe_post1.md)
- DONE (TEST-ONLY): the mcprobe NCI writers (header / footer / op start / op data, 250-character split) and the MP engine's probe paths
  (+0x1150 option word, probe comment lists, ReadContinue / ProbeSection, OutputNcProbe gating, probe command variables, validator
  branches). `mp_cli --probe-stage1` only; tools/tests/probe_post1_test.sh checks the structure. Output UNVERIFIED (no Mastercam oracle;
  windows_checklist 15). The probe-wine harness's stage-1 text agrees except for PRB-9 / PRB-10 (probe_post1.md 5.1).
- WAITING FOR THE USER: PRB-8 (probe ops on the app's posting path), PRB-9 (v25 stored vs v26 SaveOperation text), PRB-10 (CS manager
  lines), PRB-11 (DB text / line splitting) - user_decisions.md.
- NOT DECODED: IprgProgram::SaveOperation's text (PP_prgProgram); IprgCSManager::Save (header CS lines); the tool list's probe maps and
  wrtt's probe branches (mcpost); comment_probe$'s value output (CommandVariableOutput returning 2); ReadNci +0x24da where it is set.
- BUG (found here, not fixed to keep non-probe output identical): nci_ascii.c part_index stops at a group block (skips ng*0x1ae0 and
  ignores the 0x17-byte member entries; mcam_grp_block measures it) [fixed 2026-12-11 in mp/nci_ascii.c and mp_prm.c] - likely the cause of "machine of an undecoded group" warnings on
  such parts (the probing samples). Fix + re-bless after checking the affected outputs.
- DEVIATION kept narrow: mcpost sets +0x115c = 0 / +0x39a = 1 at the past-the-end record whenever comments are pending; the port does it
  only when probe comments are pending (probe_post1.md 5). Apply generally once its effect on non-probe NC is checked.
- Next: oracle (Mastercam stage-1 NC of Ex1 / Ex2), then decode SaveOperation / CS manager; merge probe-props' viewer/probe_data.h in
  place of nci_ascii_probe.c's reader.

## 2026-12-02: sld-rev-fix (formats/solid_revolve.md last two sections, formats/occt_xt.md 11)
- DONE: the Revolve Cut on a face of the target saves (XT writer: a seam = an edge its face uses both ways); scene rv_cut_face_save.
- DONE: Revolve asks for the axis line right after the first chaining (FUN_180151ce0 -> FUN_180150490, sld 456; Esc ends the command);
  the Revolve's own session values (type, start / end angle, Create a single operation; FUN_18014e490 / FUN_18014ea80) carried to the next
  Revolve; a Revolve no longer overwrites the Extrude's session. Scenes rv_axis_prompt, rv_axis_click.
- Left: the thin-wall session bytes (+0x38.., with thin-wall revolve: ps_swing_wire, NOT PORTED); the axis line projected to the plane when it
  is one of the chain's entities (FUN_180111cb0 -> FUN_18000d480 / FUN_18000b300); the pick parameter as Mastercam computes it (t_on_line of the
  cursor, unclamped); the axis arrow (rev_dir_arrow, drawn after the pick and in the panel) is not drawn here; Sweep / Loft still write the
  Extrude's session globals on OK (ex_end) - not checked against their apps' own session code.
## 2026-12-02: DM-7 3 Copy / Paste of dimensions, perpendicular / tangent regeneration (branch dim-copy-regen, not merged; formats/drafting/dimensions.md 6.3 / 6.4)
- DONE: what clears the reader's +0x7ca = 99 and re-links a pasted dimension: FUN_180290aa0, the pass File > Open and the Paste merge both
  run. It translates the slot eptrs through the merge's old / new pairs (not copied -> 0), clears +0x7ca, then FUN_1802f2480 turns dead
  aPoints into 'K' (all dead: not associative) and DfCheckForRegen regenerates. Ported in cui_misc.c copy_selected / paste_clip +
  cui_dim.c dim_clip_refs / dim_paste_make / dim_paste_fix (one undo step). Ghidra helper: tools/ghidra_scripts/FindDispCover.java.
- DONE: a Move of geometry regenerates perpendicular (FUN_1803056d0) and tangent (FUN_180305ca0) dimensions (cui_dim.c rg_dim ->
  draft_create_tan.c dc_regen_perp_aps / dc_regen_tangent_aps); they used to be refused.
- Scenes: dim_paste_alone, dim_paste_geo, dim_cut_paste, dim_tan_move (OFFSET.mcam, new @T@ part in dim_compare.sh), dim_tanperp_made.
- Suites vs master 3175518c goldens: dim 0/82 old outputs differ (9 new blessed); wf 1/545 (bbox_cyl_pushpull, the known one), misc 5/129
  (ecp_feed / ecp_heights / rename_tp_group / w_ecp / w_rename, the known baseline), note 0/32; draft_ui_test all pass; draft_tan_test
  RUN=1 as before (self-test tangent 40/40, perpendicular 13/24; corpus tangent records unchanged). fileop not run: cam_cli links neither
  core_ui nor draft_create_tan.c.
- Left: notes / leaders / labels on the clipboard and their merge fix-up (FUN_1802f43d0); aPointTestForSolid; aPoint kinds A I O R U in the
  regeneration (unchanged); a Mastercam-saved part with a pasted dimension to compare against (none in the corpus: every corpus D_ID has
  +0x7ca = 0 and nothing marks a pasted record) and with a perpendicular dimension (none in the corpus).
## 2026-12-02: greyed lathe toolpaths decoded (branch lathe-decode2, from master 3175518c; decode only, nothing ported)
- DONE (decode): Lathe **Dynamic Rough** (0x47) -> formats/lathe_dynrough.md (lathe_dynamic_rough 0x1801a2cc0, NewOperation 0x18027b060 chaining
  type 0, reset_lathe_op_prm_defaults case 0x47, page 6497 CDynamicRoughCutPg control map, prm_ldynamic + INCH / MM defaults, GenerateToolpath
  0x1802797a0 -> InitDynPockGeometry / InitDynPockParameters -> MCCECalcDynPock (our viewer/mcce_dyn.c) -> ReadToolpathData; corrections to
  formats/dynamic.md's lathe section).
- DONE (decode): **Part Handling** ops 0xd6..0xdb (Stock Transfer / Flip / Advance, Chuck, Tailstock, Steady Rest; CLMiscOpsTp) and the Mill-Turn
  misc ops 232 / 233 / 234 / 236 -> formats/lathe_part_handling.md (commands, prm blocks + dialogs 2525..2530, bnci_lmiscops 0x1800d2560 NCI
  900..905 / 911 / 912, TransferBoundaries 0x1800d07b0 / TransferComponent component moves). Oracle tools/tests/lathe_misc_oracle.py: the 2017 + X9
  Mill-Turn tutorials' 26 records 922 / 923 / 924 / 926 MATCH from the op records (computed fields not checked).
- DONE (survey decode): **Contour Rough** (0x48) and **Plunge Turn** (0xe0 / 0xe1) -> formats/lathe_plunge_contour.md.
- tools/tests/lathe_oracle.py: opcodes 71 / 72 labelled Dynamic rough / Contour rough (were "Canned rough / finish"; formats/opcodes.tsv).
- Blocked (L-1 / L-2: port only when matched to stored NCI): **no sample holds opcode 71, 72, 214..219 or 224 with NCI** (scanned 1588 files:
  ~/mastercam-re/files, <mastercam-samples> incl. the 2017 / 2018 / X9 emastercam lathe + mill-turn sets, shared Mcam2017,
  tools/tests/screenshots/PARTS; only the LATHE_INCH / LATHE_MM defaults records). Needed from Mastercam on Windows: a part with a Dynamic Rough,
  a Contour Rough, a Plunge Turn and each of Stock Transfer / Flip / Advance / Chuck / Tailstock / Steady Rest, saved with NCI.
- Next (after lathe-mgroup merges - the misc ops refuse without the machine group's stock / chuck / tailstock / steady-rest components, and
  Dynamic / Contour Rough / Plunge Turn refuse without the group stock): (1) the oracle parts above; (2) stored-op regenerate for Dynamic Rough
  (FindRemainingStock area-overlap mode, the 0x47 outer-boundary branches, McceParm fill -> mcce_dyn.c), then Contour Rough (lathe_plunge_contour.md
  1.7); (3) the misc ops' NCI 900..905 + component moves (lathe_bdry.c); (4) new-op UI commands (Turning tab / Lathe toolpaths menu: Dynamic Rough
  4419, Contour Rough 4447, Plunge Turn 4151, 3691..3696) - they touch cui_ops.c / mainwindow.cpp / lathe_newop.c, so after lathe-mgroup.
- NOT DECODED lists: lathe_dynrough.md 7, lathe_part_handling.md 8, lathe_plunge_contour.md 1.7 / 2.7. Questions: user_decisions.md L-17 / L-18.
## 2026-12-02: Pocket / Facing on flat spline chains (branch pock-spline; formats/chaining.md "Pocket / Facing on a flat spline chain")
- DONE: chains_to_pock_bounds -> break_and_append_ent's spline / NURBS branch ported (cam2d_pock.c pk_spl_recs: line records at **pock_prm =
  record 0x1228 for Pocket, record 0x1230 / tol for Facing; the last piece merged into the record before) for Pocket (all types incl. open
  pockets and islands) and the decoded Facing; check_chains_3d_view's curve branches (pk_spl_flat, chain_plane_tol on samples / control
  points) replace mcam_load's exact planar flag for these ops. Oracle: PROJECTLETTERS op 2 p95 0.004 in (finish LINE moves within 5e-5 in).
- Left: ROUGHPROJNCI op 1 (island = one closed NURBS) generates, but the Parallel Spiral adds loops around the island Mastercam does not
  cut (ours->ref p95 0.336 in): the pocket engine's offset / merge on this geometry (cam2d_pock_pspiral.c, ccomp_pock substitute) - not the
  records. Splines in a tool plane other than Top; Dynamic start / end inside a spline; HST 2D (CHST2DProcess, MCCE chain conversion) and
  the other families with spline chains (not decoded). What Mastercam's pocket engine does with a step-back bound (PS-1: arc centre /
  (0, 0) start, a gap in the bound): no stored op, unverified.
- Suites vs master rg_m7 (2026-12-02): op 91/788 (= rg_m7 91/780 + 8 new blessed golden files; the 91 DIFFs byte-identical to rg_m7 after normalising paths / dates), chain 0/129, wf 1/545 (bbox_cyl_pushpull, as rg_m7). After PS-1..3: op 91/791 (+3 blessed step-back goldens; the 91 DIFFs again identical to rg_m7 after normalising; PS-3 changes no scene - rt_pocket2d_nurbs_cap Area-chains the NURBS cap to the same chain), chain 0/129, wf 1/545; oracles unchanged (PROJECTLETTERS p95 0.002 / 0.004, ROUGHPROJNCI 0.012 / 0.336).
- PS-1 .. PS-3 answered / resolved 2026-12-02 (formats/user_decisions.md) and done: PS-1 the step back reproduced (arc centre, (0, 0) from
  the calloc'd record 0), PS-2 the bound Z at the chained start, PS-3 Area's spline bounds from pk_spl_recs (pk_area_polyline).

## 2026-11-30: from sld-save (int-m6)
- DONE 2026-12-02 (sld-rev-fix): A Revolve Cut whose profile seam lies on a face of the target (e.g. drawn on the block's bottom face) fails in the XT writer with a
  non-manifold edge (int-m6 the same); rv_cut_save avoids that geometry. Find where the seam edge is shared and fix the writer / the cut.
- DONE SPE-5 (sld-rev-axis): the Revolve panel's mapping decoded and ported (section "sld-rev-axis" below); SPE-8: the two-point axis removed.
## 2026-11-30: save-path items SPE-4 / SPE-6 / SLD-N5 (branch sld-save, on int-m6; formats/solid_history.md 10.8 - 10.10)
- DONE SPE-4 (0991d781): the XT writer's revolve failures - OpenCASCADE took near-axial profile lines for tolerant cylinders where Parasolid
  keeps cones (kernel: exact cones); apple / lemon tori written (ref p.58); closed B-curves in periodic form (ref p.35). Every replayable 2017
  corpus revolve round-trips (CAMSHAFT, WORM GEAR, CUSTOM APPLICATION PORT EXPERT, FLOW TOOL AXIS CONTROL SURFACE); pe_rev_camshaft /
  pe_rev_boss_xt now save and reopen. The read-back guard stays.
- DONE SPE-6 (7178f2c3): revolves made here saved as SldRevolveOp (layout from the 185 corpus ops); scenes rv_save, rv_cut_save, rv_axis_points.
- DONE SLD-N5 (534e6c58): Solids > Boolean names and saves the decoded 0x3d / 0x3e / 0x43 / 0x44; scene bl_save_reopen.
- Left (NOT DECODED): reversed revolve axes in SldRevolveOp (SPE-5, done on sld-rev-axis; two points removed, SPE-8); writing INTERSECTION curves; thin revolve.
## 2026-11-30: SLD-N3 boolean face splits in the history replay (branch sld-bool-splits; formats/surface_selection.md 7.14 - 7.17)
- DONE: Parasolid's merge of imprinted topology in the Cut / Boss replay (7.14, inferred rules), Boolean ops decoded (ps_handle_imprinted_entities,
  FUN_18004be00, FUN_18004b550; decomp/solid_history/h23_imprint.c) and replayed (7.15), Both directions as two named sweeps united (7.16).
  sld_names_test: replayed 570 -> 654, names differ 203 -> 134.
- Left (NOT DECODED): Parasolid's merge choice of coincident edges / which record survives (FUN_18004b550 compares Parasolid tags) - the 134
  remaining n1 differences (tool start edges split by OCCT, target / tool lateral edges overlapping); the 18 Both ops whose side faces stay
  unmerged; a second Boolean op in one history, Boolean tools made by Booleans, tool solids that do not replay (primitives, sweeps).
- Follow-up: the Solids > Boolean command's save still writes the ASSUMED tool names (0x34 / 0x18, solid_boolean_save.md 2); the decoded
  0x3d / 0x3e / 0x43 / 0x44 refer to the tool solid's records - writing them needs the tool's record ids in the save (not started).
- Questions for the user: see the branch report (merge rules inferred from data).
## 2026-11-30: the rest of the Chaining dialog (branch chain-rest; formats/chaining.md)
- DONE (1): Chain Feature 9990 + Chain Feature Options 9436 + config 6800-6814 (formats/chaining.md "Chain Feature"); scenes cf_* (chain suite).
  Left: splines / NURBS (FUN_1801f5890), a partial reference chain (FUN_1801f4ac0 / FUN_1801f2f30 / FUN_1801f3900), the candidates' ent +0x60
  test, CAttribs::GetValsFromEnt's switches, the stored sel bits 4 / 0x40 (taken as "already chained": ASSUMED).
- Next: (2) the entity / colour / level mask dialogs (CEntMaskDlg 6466; config 6018 / 6019 / 6025), (3) Break entities in Dynamic
  (FUN_1801e25e0 / 28e0, prompt 4230), (4) sync modes (FUN_180214c00 / FUN_180215cc0, config 6008), (5) Shift-click partial-chain state
  DAT_1813fb410 and Shift on empty space (FUN_1804e8920), sel_shift_chain's colour / level filters from the general selection mask
  (~/mastercam-re/work/sld_actsel/).
## 2026-11-30: SPE-3 item 4 - editing other op kinds of part solids (branch sld-part-edit4; formats/solid_history.md 10.7)
- DONE: stored Revolve / Revolve Cut / Revolve Boss: angles and Cut <-> Boss (pe_rv_patch), replay + 10.2 rewrite, undo / toolpaths / save /
  project; scenes pe_rev_*. Extrude Both directions / Draft edits run (no code change needed after sld-names2); scenes pe_draft_angle,
  pe_both_dist. Revolve / Sweep / Loft panels: no AutoOpType checkbox (BAML). Guard: an edit whose written XT does not read back is refused.
- NOT DECODED (refused): a revolve's new / reversed axis (the Revolve app's panel -> SLD_REVOLVE_PARAMS +0x10 / +0x18 / +0x30 mapping), its chain
  data (new chains / a reversed chain), the +0x30..+0x3f flags; the Revolve view model's EnableCutBoss / EnableSelectTargetBody (ours: the
  Extrude rules). (SldBodyOp: decoded 2026-12-17, see "2026-12-17: Edit Parameters on stored solid ops".)
- XT writer (occt_xt, not this branch): replayed revolves of CAMSHAFT / WORM GEAR / CUSTOM APPLICATION PORT EXPERT are written with an edge curve
  off its surface (5.4e-4 / 1.5e-4 / 1.1e-4 > tol 3.9e-5) even unedited; FLOW TOOL AXIS CONTROL SURFACE's revolve cuts need the lemon torus. Their
  edits are refused until the writer handles them.
- (Boolean, Pattern, Sweep DONE 2026-12-17, see "Edit Parameters on stored solid ops") WAITING for a replay: Loft, Trim (2026-12-03 sld-xform-edit: Shell, Thicken, Draft faces types 0-2, the primitives replayed - formats/solid_xform.md 5) (refused with pe_can_edit's message).
- DONE 2026-11-30 (2) (branch chain-masks): the Entity / Color / Level mask dialogs (6466 / 1066 / 6459) and the masks' effects - the
  chaining entity mask (joints, picks, Window / Area), the colour / level masks on picks (ent_matches_mask via get_current_sel_mask) and
  in Window / Area (FUN_1801f9e90); formats/chaining.md "Entity / colour / level masks"; chain scenes cm_*.
- DONE 2026-11-30 (5) (branch chain-masks): Shift + click's partial-chain state DAT_1813fb410 (always on), Shift on empty space
  (FUN_1804e8920), the filters from the general selection's mask (cleared: not ported); formats/chaining.md "Shift + click in the general
  selection"; wf scenes xf_shift_partial_* / _pending_reset / _empty_*; xf_shift_chain_toggle re-blessed (partial cut, as decoded).
  Left: a Shift click on a point entity (still a plain toggle); the messages 0x8029 / 0x802a / 0x802f that also end the pending state;
  the general selection's own masks (Selection Bar hard / maintained / one-time) - not ported, so their filters are always off.
- Suites on chain-masks vs master 338488ef (2026-11-30): chain 0/111 (master 0/101; the 101 shared outputs identical), wf 1/545
  (bbox_cyl_pushpull, the same output as master's 1/538; branch vs master differ only in the re-blessed xf_shift_chain_toggle), op 91/780
  (the same DIFF set as master, every output identical).
- (DONE 2026-11-30 on chain-dyn, see "CH-3 items 3 / 4" below) Next: (3) Break entities in Dynamic (FUN_1801e25e0 / 28e0, prompt 4230): Ghidra's decompile drops the loop's exit as "unreachable"
  (FUN_1801e79a0's out flags), decode from the disassembly (decomp/chain_masks/dynbreak_e25e0.asm: after the drag, with DAT_1813c4ca1 set
  FUN_18001e8b0(4230, Yes / No) -> FUN_1801fa290 breaks the entity at t; then the nodes past it lose bit 4 (FUN_1801ea020) and CHAIN
  +0x30 = t, FUN_1801e1eb0) - needs FUN_1801e79a0 / FUN_1801fa290 / FUN_1801e1eb0 and the global behind DAT_1813c4ca1 confirmed as
  chain_dynamic_break; (4) sync modes (FUN_180214c00 / FUN_180215cc0, config 6008).
## 2026-11-30: CH-3 items 3 / 4 - Break entities in Dynamic, sync modes (branch chain-dyn; formats/chaining.md "Break entities in Dynamic", "Sync modes")
- DONE (3): FUN_1801e25e0 (end) / FUN_1801e28e0 (start) / FUN_1801e2be0 (closed) decoded from the disassembly (decomp/chain_dyn/): with
  config 6007 the 4230 Yes / No, FUN_1801fa290 breaks the picked line / arc at t (the record keeps the part along the chain, a new
  entity the rest; closed: appended to the chain); cam_chain_dynamic's refusals and the end / start choice (<=) as decoded. Scenes cdb_*.
- DONE (4): sync modes 1 / 3 / 4 / 5 / 6 for chain_it_sync (Surfaces > Ruled/Lofted): the nodes on the chains (Chain.mark), the manual
  merge / End chain / density, the "section S of" prompt; the loft's sections (counts, sampling, filter, spans), 5621 / 5622. Scenes
  chain csy_*, srf srf_loft_sync_*.
- DONE (CH-4, same day): Sync by Branch (FUN_180214ce0, scenes csb_*, srf_loft_sync_branch*); the Dynamic break's undo decoded: none
  (ported: no undo record). Left / NOT PORTED: FUN_180215810 (mode 3
  spline split; no spline chains in Ruled/Lofted here); chain_sync_max; Start / End / Dynamic on a chain with sync nodes (refused);
  the broken entity's sel bits; undoing the step that made a broken entity leaves its rewritten piece here (index, not eptr).
- Suites after CH-4 (2026-11-30): chain 0/129 (3 csb_* new), srf 0/122 (3 new; srf_from_solid passes with the screenshots link), wf 1/545 (bbox_cyl_pushpull, as int-m6).
- Suites vs int-m6 cf132eeb (2026-11-30, before CH-4): chain 15/126 = the 15 new scenes only (int-m6 0/111; the 111 shared outputs identical), wf 1/545
  (bbox_cyl_pushpull, as int-m6), op 197/780 (int-m6 197/780, every output identical), srf 1/116 old (srf_from_solid, as int-m6) + 4 new.
- Question (report): a reversed end node broken in Dynamic gets CHAIN +0x30 = 1.0 (as decoded: the chain ends where that node begins).
## 2026-11-30: part-solid edits - what is left (branch sld-part-edit3; formats/solid_history.md 10 - 10.6)
- DONE on sld-part-edit3: SPE-3 (1) picks / chains / chain direction / Cut <-> Boss (87b35c99), (2) Variable / Face to Face Fillet edits
  (43365786), (3) an edit that removes a toolpath-picked face (sld 307, pick id 0, op+9 / +0xa = 1 / 0).
- (SPE-3 item 4: Revolve + Extrude Both / Draft DONE on sld-part-edit4, see the section above; the rest still waits for replays) WAITING: editing ops of other kinds of part solids - Revolve, Sweep, Loft, Shell, Draft, Boolean, Trim, Pattern, the
  Simple primitives. Each needs its stored-history replay in viewer/sld_names.cpp first; branch sld-names2 (another agent) is adding those
  replays and the shared-name face order - do not write a second replay. Once it lands: the edit hooks follow cui_pedit.c (load the stored op
  into the session command's panel in edit mode, write the panel back into the op - P in place or sld_op_write + pe_splice_op -, replay with
  the 10.2 rewrite, undo / toolpaths / save / project as 10).
- STILL REFUSED (not decoded / not ported): Create <-> Cut / Boss in an Extrude edit (Create greyed in edit mode, extrude.md 1.7); a stored
  chain not in the Top plane (this kernel extrudes along Z); a picked face / edge whose name is shared (Parasolid's order, SS-5 - sld-names2);
  the variable fillet's Dynamic radius placement; a chain toolpath (kinds 1 / 2) losing an entity in an edit; Mastercam's regeneration of a
  toolpath op whose face entry was set to 0.
- NOT CHECKED against Mastercam itself: no part written by these edits has been opened in Mastercam (none runs here).
## 2026-11-30: 3D / spline chaining gaps (CS-9 / 10 / 11 / 13; branch chain-3d; formats/chaining.md "CS-9 / CS-10 / CS-11 / CS-13 decoded")
- DONE: CS-11 the pick's parameter on arcs / splines / NURBS = select_ent_univ's display-list pick (store_curve_pl + FUN_18013ca40); a chain
  holding a tilted arc is oriented by the click. CS-9 (part) a flat spline chain in a 2D Contour (chain_to_ctour_array_break splines_ok = 1,
  tol record 0x1228). CS-13 Pocket on a 3D chain: check_chains_3d's warning 0x2309 (the engines' own test). CS-10 Area takes curves
  outside the C-plane with the 3D radio, bounds projected into the view (break_and_append_ent).
- Left: Contour with a spline first entity + entry at its midpoint, tabs on spline chains, Dynamic start / end in a spline (the records
  Mastercam reads vs our entities); Pocket on flat spline chains (break_and_append_ent at **pock_prm: decoded, the pocket engines read
  entities - not ported); Extrude / the wireframe chain functions with 3D / spline chains (CS-9 rest, not looked at); select_ent_univ's
  dist_to_* branches (no display-list node / UnBlanking); the exact break points of a tilted arc in Area's bounds (NURBS + brk_spline_const_err;
  ours: chords); no Mastercam-made Contour op on a spline chain here to check the generated path against (rt_ctour2d_nurbs_nolead UNVERIFIED).


## 2026-11-29: solid faces in the selection (SF-1; branch sld-activate-sel; formats/ui.md "Solid faces in the general selection")
- DONE: decoded that Mastercam 2017's idle general selection always takes whole solids (FUN_1804e4550's face branch needs
  SelectEntsOrdered's mask; the Selection Bar's solid buttons / Activate solid selection are enabled only inside solid selection prompts).
  Ported Shift + face in the 3D drive / check solid selection = the tangent faces (sld_add_tangent_face_sel / FUN_1800a8570, smooth at
  1e-5), part solids (XT order via xt_occt), imported solids and solids made here. Scenes op sf_shift_body / sf_shift_part /
  sf_shift_events (real Shift + click).
- SF-2 ANSWERED 2026-11-30: keep Mastercam (whole solid on a click in the general selection).
- SF-3 DONE 2026-11-30 (user: fix to Mastercam): the solid feature pickers' Shift rule and 1e-5 face tolerance as decoded (cui_fillet.c
  fl_shift_set), Draft faces take Shift. ps_edge_find_tangents decoded 2026-11-30 (branch sld-edge-tangent): one PK_EDGE_find_g1_edges call (tolerance 1e-6 part units); the
  walk is Parasolid's. SF-4 (question): decode pskernel.dll's PK_EDGE_find_g1_edges (the project has kept Parasolid third-party / NOT
  DECODED so far), or keep the OpenCASCADE stand-in?
## 2026-11-29: Editing ops of part solids (SPE-1, branch sld-part-edit; formats/solid_history.md 10)
- DONE (stored Extrude / Cut / Boss): Edit Parameters + double-click load the op into the Extrude panel; preview / OK replay the stored history
  with the edited P (names must stay as stored), undo / redo, .mcam save (XT + ops + SOLID_ID box), project SOLIDHIST, reopen. Scenes solid `pe_*`.
- DONE (SPE-2 item 1): stored Constant Fillet / Chamfer ops of part solids (solid_history.md 10.3); pick changes and Variable / Face to Face Fillets refused.
- DONE (SPE-2 item 2): edits that change the records (FUN_18026b6b0 / FUN_1802645c0 matching, solid_history.md 10.2). DONE (SPE-3 item 1, solid_history.md 10.4): pick changes, chains, chain direction, Cut <-> Boss. DONE (SPE-3 item 2, 10.5): Variable / Face to Face Fillet edits. DONE (SPE-3 item 3, 10.6): an edit that removes a toolpath-picked face (pick id 0, op+9 / +0xa = 1 / 0, sld 307); chain toolpaths refused; a 0 entry's regeneration in Mastercam NOT DECODED. NOT PORTED (refused): Create <-> Cut / Boss, a non-Top chain plane; (was refused before SPE-3: the op type, its chains or a
  chain's direction; solids whose history does not replay here.
- DONE (SPE-2 item 3): toolpaths using an edited solid are marked dirty (SldToolPOp regen -> list_op_check_ent, solid_history.md 10.1).

## 2026-11-29: Solids manager double-click (branch sld-tree-dblclick; formats/solid_history.md 9)
- DONE: decoded (mastercam.dll history tree message map: WM_LBUTTONDBLCLK -> FUN_1802304c0 -> FUN_18022d2b0 -> FUN_18022d320 = Edit
  Parameters) and ported: a double-click on an editable op row made here opens its edit (Extrude / Revolve / Sweep / Loft, the
  fillet-panel ops, Simple primitives); a solid row expands / collapses only. Scenes solid `sm_dblclk_*`.
- (Ops of a part's solid: since SPE-1, branch sld-part-edit - stored Extrude / Cut / Boss; see the section above.)
- NOT PORTED: the Bounding Box panel's Block / Cylinder modify mode.
- Fixed on the way (ours): QTreeWidget::itemDoubleClicked never fired in the Solids manager (the first click's itemClicked rebuilds the
  tree, dropping the view's pressed index), so the tree's own expand-on-double-click did not work either; both now from the viewport's
  double-click event.

## 2026-11-29: SS-5 follow-up - Fillet / Chamfer replay (branch sld-ss5; surface_selection.md 7.9.1)
- DONE: blends in the history replay (constant / variable fillet, chamfer, face to face), names checked; 251 / 889 solids replay (was 230),
  2458 faces uniquely named (was 2097).
- Open: a whole-body Raster on Thread Milling.mcam (inch) regenerates to fewer moves after save + reopen (139486 -> 133824; master the same) -
  find which written op field differs (not SS-5). One OCCT fillet failure in the corpus.

## 2026-11-29: SS-5 - face names of part solids (branch sld-ss5 from int-dimsld f754ffc9; formats/surface_selection.md 7.9)
- DONE: replay-based face names (viewer/sld_names.cpp), checked against Mastercam's stored pick points (22 exact); stored face picks regenerate
  (ours and Mastercam's, when the solid replays or is a brick); face picks on part solids saved for faces with unique names; save + reopen +
  regenerate = the same moves.
- Open (NOT DECODED): Parasolid's face / edge order (shared names: an Extrude's caps, bricks' faces cannot be SAVED); non-Extrude ops in the
  replay (revolve, loft, fillet, chamfer, body ...); OCCT boolean splits that differ from Parasolid's (NAMES_DIFF); the corpus' stored face picks
  (revolve / loft / 2018 brick) stay unresolved.

## 2026-11-29: N13-6 follow-up - picked solid faces for 3D ops (branch sld-select-session; formats/surface_selection.md 7.8)
- DONE: generation from picked faces (part and session solids), project round trip, part save of a session solid's face picks (SldToolPOp
  face list; the writer rewrites all 30 corpus SldToolPOps byte for byte).
- Still refused (NOT DECODED, SS-5): saving a PART solid's face pick (which McEptr record names an XT face), regenerating a reopened face pick
  (record -> face needs the Parasolid replay), a body picked whole and by faces in one op, faces of imported solids.

## 2026-11-29: solids made in the session in the 3D drive / check selection (SS-4, branch sld-select-session; not merged)
- DONE: picks (body / face / check), hover, the reference (CamRef.sbody, project REF ... B<n>), generation (McamFile.ub -> occt_mesh_xt),
  part save (kind 4 record + a new SldToolPOp in the new solid's history; reopen + regenerate = the same moves), project save / reopen, Delete
  (SS-3 dirty). formats/solid_delete.md 14; tests op_scenes sx4_*.
- Open: single solid faces stay refused for generation (as part solids, N13-6); cam_cli cannot read session solids.

## 2026-11-29: solids made in the session selectable / deletable (branch sld-select-session, from master 39fe375; not merged)
User: "I also cannot select solids still" (the solids made in the app). formats/solid_delete.md 9.
- DONE (not merged): a solid made here (Extrude / Revolve / ... / Solids > Simple bodies) is picked in the general selection like a part solid
  (select_ent_univ -> FUN_180207a70), hover-highlighted, selected / unselected by a click (FUN_1804e8d50), cleared by Esc, selected by Select All
  (SelectAllMask 0x1f1fff), deleted by Delete / Home > Delete Entities (sld_delete) with one undo step shared with the entities, not written to the part
  afterwards; the project keeps the deletion (DELBODY line). Tests: solid_scenes.txt sx_*.
- 2026-11-29 answered (user_decisions.md SS-1..3) and DONE on the same branch: SS-1 per-face hover (solid_delete.md 10), SS-2 a deleted Boolean
  target's tool solids written as tool solids with sel bits 0x85 off (11), SS-3 toolpaths of a deleted solid marked dirty, not deleted (12) - this
  REPLACES master's part-solid op deletion (SD-1: sld_delete's first loop is the Boolean-tool case, the earlier reading was wrong).
  Analyze of a session solid: NOT PORTED (13). Open: the reader shows a part's tool solids (flag 4); regenerating an op whose chain's solid is
  deleted (NOT DECODED); deleting a tool solid (sld_delete step 1: not reachable here).
- Questions for the user (answered, kept for the record):
  - SS-1: with config 4037 "Solids by faces?" on (the default), Mastercam's hover lights the solid's front FACE; for a solid made here this program
    lights the whole body (the scene draws a session body as one triangle run). Port per-face ranges for session bodies (scene.c / bodies_show), or accept?
  - SS-2: a Boolean's target solid deleted - its hidden tool solids are not written either. Mastercam's handling of the tool solids is NOT DECODED
    (sld_delete's mc_delete_opsfile path). Decode, or accept?
  - SS-3: operations chained on a solid's edges are not deleted with the solid (sld_delete's first loop: FUN_18026b260 on the op's chains is NOT DECODED
    for solid-edge chains). Decode next?
- Open (not asked; recorded): Analyze of a session solid (Solid properties dialog) NOT PORTED; a Sphere (faces with no LINE / CIRCLE edges) is not
  picked, part or session (xt_brep_topo gives its face no triangles); wireframe display picks no solid: select_ent_univ's solid branch needs
  render_cfg 3 / 4 (mastercam_seluniv.c l.843) and an edge pick of solids with shading off is NOT DECODED.


## Dimensions selectable / deletable (2026-11-29, branch dim-select-delete, not merged; formats/drafting/dimensions.md)
- DONE (not merged): part D_ID records and the dimensions made here are entities (E_DIM): click pick in the general selection (select_ent_univ's
  D_ID case, dp_distance), hover / selection highlight, Ctrl+A, Delete key / Home > Delete (delete_all_by_mask 0x1f1fff includes 0x40; delete_ent has
  no drafting step), undo / redo, the save (a deleted part record left out; a deleted made-here one not written), PROJECT-FORMAT 3 (DIM lines in
  entity order; older projects remapped). Blanked part dimensions (sel bit 0x100) are no longer drawn (draw_ent rule). tools/tests/dim_compare.sh.
- Questions for the user (nothing depends on an answer; each is left as it was):
  - DM-1 (answered 2026-11-29: decode and port): DONE - dialog 448 / config 15004, delete / de-associate / ignore (dimensions.md 4). Left: the other commands
    that delete entities, dialog 448's Help. Notes as dependents: DONE 2026-11-29 (DM-4, branch dim-dm3b).
  - DM-2 (answered 2026-11-29: hide them): DONE - not drawn / picked / in Ctrl+A on a hidden level (draw_ent's LevelData::isVisible).
  - DM-3 (answered 2026-11-29: all four in order, as far as decoded): (1) Home > Attributes DONE (colour / level / width / point style; not line style). (2) Hide / Unhide DONE. (3) window selection: DONE 2026-11-29 (branch dim-dm3b, dimensions.md 6.1). (4) Transform DONE 2026-11-29 (branch dim-xform, dimensions.md 6.2; Move keeps the id, children re-pointed (DM-6);
    a Move of geometry re-points / regenerates its dimensions (DM-7 1, dimensions.md 6.4; ordinates DM-7 2; open there: aPoint kinds A I O R U, notes; perp / tangent DONE 2026-12-02); views
    a new view by AddMCView (mcam_add_view, DM-6 (c)). Copy / Paste (DM-7 3): DONE 2026-12-02 (branch dim-copy-regen, see that section; the notes below are the history) - was NOT STARTED beyond leads (session ended 2026-11-30): leads found so far: Paste = runPaste ->
    merge_db2(file, ..) whose reader is FUN_1802a0a90 (not get_db's FUN_1802d5c80); FUN_18028f810 (+0x7ca = 99) is called by all three
    readers (FUN_1802d5c80, FUN_1802a0a90, FUN_1802b19a0); draw_dimension (the only +0x7ca test besides DimIsAssoc) has direct callers
    GetDraftWireframe / save_draft_as_geo and indirect ones - next: decompile FUN_1802a0a90 / FUN_1802b19a0 and the indirect draw_dimension
    callers (is the 99 ever seen by the display path), then the merge's eptr re-mapping of aPoint slots. EntFormat = a masked save_db part (6.3); still NOT DECODED: the post-merge clearing of +0x7ca = 99 / aPoint re-attachment and FUN_18029e4c0 for aPoints to unsaved geometry.
    Analyze, AutoCursor points, Fit extents stay NOT PORTED.
## 2026-11-29: Rectangle panel edits / OK-New (branch rect-apply-fix; formats/wireframe.md "Rectangle")
- DONE (not merged): user report "change the dimensions again and hit Apply: nothing". Decoded (sketcher_rect.c + asm): OK-New finalises
  the live rectangle (FUN_1801e34a0 zeroes the live flag) - later box changes do not resize it in Mastercam either; ported what deviated:
  the drawn size written into the boxes, a box change rebuilds from the boxes' values (one size alone works), OK-New with nothing live
  keeps typed sizes' locks, the prompt kept, the w x h rubber band at the cursor once both sizes are typed. Scenes misc rect_panel_edits /
  rect_sizes_first (real clicks / keys: new event steps activate / type / focus, the click focus in testhooks sendMouse).
- RA-1 DONE (2026-11-29, branch ra1-evalbox; user: "Install .NET + decode"): EvaluatorBox decoded with ilspycmd (formats/ui.md
  "EvaluatorBox focus"): SelectAll on every keyboard focus, and a left press on an unfocused box only focuses it (Handled) - so a first click
  then typing replaces the value. Ported (viewer-qt/src/evalbox.h) to the function-panel number boxes (geopanel.cpp), Solid Extrude / Revolve
  (expanel.cpp: distance, draft angle, thin-wall directions, revolve angles) and Fillet / Chamfer (filpanel.cpp: radius, distance 2, width,
  ratio). Not applied: the Pattern fields (pat_: instances / centre mixed, the views' EvaluatorBoxes not mapped index by index), the
  typed Trim / Draft plane fields (ours), Name / vector boxes (TextBox / MaskedTextBox in Mastercam), the MFC op dialogs. Mouse wheel /
  spinner step (ValueTextBoxOnMouseWheel, Increment / Decrement RepeatButtons, StepValue) also decoded there, NOT PORTED.
- RA-2 answered (2026-11-29): keep Mastercam's finalise-on-Apply (formats/user_decisions.md RA-2).


## 2026-11-29: Translate / selection (branch xf-translate-fix; formats/solid_delete.md 5, user_decisions.md XF-1 / XF-2)
- DONE: "translate -30 only moves one line" = Shift + click ignored (the chain selection FUN_1804e8d30 -> FUN_1804e7400 ported, sel_shift_chain).
- DONE: Ctrl + drag window in Transform's selection prompt (select_ents runs the general selection's pump); plain-drag window (XF-2, ours);
  Translate step arrows (XF-1, ours); -/+ Step buttons beside the Delta X / Y / Z boxes (XF-1 amendment, branch xf-panel-arrows).
- Open: (DONE 2026-11-30 on chain-masks: the partial-chain state DAT_1813fb410 and its switch, Shift + click on empty space, the colour /
  level masks DAT_1813c4cb1 / cb2 = the general selection's mask) Shift + click on a point; the window in the other select_ents prompts (selrun_kind, the wireframe commands' sel_list prompts) - only
  Transform's is wired.
- Open (XF-1): step arrows for Rotate / Scale / the other Transform commands were not asked for; the Z arrows are hidden in a view that
  looks along Z.


## Day run 2026-11-28: Solids
### Sphere / Cone / Torus + Thicken (branch solid-prim-thicken; formats/solid_primitive_save.md, formats/solid_thicken.md)
- DONE (not merged): SldPrimitiveOp decoded and checked on every Mastercam-saved part here with these ops (CUT PATTERN BOX, DRILL OUTPUT FORMAT, TUTORIAL 3,
  MSURF CUT PATTERN SURFACE, CURVE 5 AXIS, Elephant): P layout per type, C for every type, the names (faces 0x3c + index, edges 0x1e + their faces) -
  the earlier writer's kind 0 / 0x34 names and the cylinder's missing C were wrong and are fixed; ps_create_* checks / messages on the Solids path;
  Edit Parameters of a Simple primitive (modify_sld_*). SldThickenOp + ps_thicken_sheet_op decoded (WORM GEAR), the kernel on OCCT with the names,
  the record read / written.
- Q-SPT1 (question): Solids > Thicken needs a sheet solid, and this program has none to offer - its own solids are closed, part solids are not modified
  here (as Constant Fillet's part-solid refusal), From Surfaces / sheet import are not ported. Options: (a) port Solids > From Surfaces first (makes
  sheets as Mastercam does); (b) allow Thicken on a part's sheet solid whose history is one SldBodyOp brick (WORM GEAR's shape: the part solid becomes
  brick + Thicken, written back in place) - needs the part solid to become editable here, i.e. a general "modify a part solid" path; (c) leave the
  command greyed. Until then the ribbon button stays unhandled; the kernel, names and record are in and tested (sld_primthk_test.sh).
- Q-SPT2 (question): a Simple primitive with a start / end angle other than 0 / 360, or a pointed cone, is built but its face / edge names are NOT
  DECODED (ps_swing_sheet naming; MSURF's half cylinder shows faces 1..4 plus a 0x35 face) - the save keeps such a body as a brick (SldBodyOp), as
  for the other unnamed ops. OK, or decode the swept builders (FUN_180033e60 / FUN_180032e30 / FUN_180034720 / FUN_180035190) next?
- Q-SPT3 (question): in Edit Parameters, what Mastercam's modify mode disables in the Simple panels is NOT DECODED; the panels show as in create
  mode (the Solids / Surfaces radios included - switching to Surfaces while editing makes surfaces, not an edit). Decode FUN_18000ac90 / the
  dialogs' modify state, or grey the radios?
### Trim to Surface/Sheet, Draft Plane / Edge / Extrude (branch solid-trim-draft2, from master 2f60141; not merged)
- DONE: SldTrimOp / SldDraftFaceOp records (9 / 9 corpus ops byte-identical), the Trim / Draft names (0x40 / 0x3f, 0x41 / 0x42 / 0x1b), Trim by Plane and Draft
  to Face now saved with their history, Trim to Surface/Sheet and Draft Plane / Edge / Extrude ported (formats/solid_trim_plane.md, solid_draft.md "2026-11-28").
- Questions for the user (nothing below depends on an answer; each is refused / left as it was until decided):
  - TD-1 Trim to Surface: which side of a Mastercam surface is the sheet's front (FUN_1800f3150 -> StitchSurfaces / ps_surf_to_ps_sheet is NOT DECODED)?
    Ours keeps the side the NURBS's du x dv points to and ignores the surface's normal flag. Decode the conversion, or accept?
  - TD-2 Trim to Surface: surfaces other than NURBS (kinds 1 / 2 / 4 / 6 / 7 / 8) and "Use trimmed surface for trim" on a trimmed surface are refused (NOT
    PORTED, as N9-28). Port the conversion (mcsurf_tonurbs.c covers most kinds; the trimmed sheet needs the true trim curves) or keep refusing?
  - TD-3 The other side of a Split solid (Trim): PK_ENTITY_copy'd pieces become new solids whose history Mastercam builds in code not traced; saved here as a
    brick (SldBodyOp). Decode further, or accept the brick?
  - TD-4 Draft to Plane / Trim by Plane: the plane is typed (origin / normal) instead of get_plane_info's plane by line / by entities / named plane, and
    Make associative to plane (CreateNamedPlane, P+0x04 / +0x42 / +0x72) is not ported. Wire cui_plsel.c's psel_begin (cmd 0 only; the per-button cmd
    is not in psel_begin) or port the three pickers?
  - TD-5 Draft to Edge: OCCT's DraftAngle needs a neutral plane, so a hinge edge must lie in a plane at right angles to the draft direction (PK's isocline
    takes any edge); others are refused. Accept, or find another OCCT construction?
  - TD-6 Draft to Plane on faces of several bodies (Mastercam: one op per body): one body only here. Port the per-body ops?
  - TD-7 Draft to Face's start state now follows the decoded session (Propagate off, the angle / Reverse / direction kept from the last Draft of any mode),
    replacing the earlier "Propagate on (ours)". OK?

## 2026-11-28: lathe start / end-of-operation rapids with components (branch lathe-rapids, from master bb7d79c; not merged)
- DONE (not merged): Q-LRC1 continued. Decoded (formats/lathe_nci_records.md 4.8) and ported the component branch: TOOLPATHOPCLASS CalcRapidPts /
  CalcRapidPtsOdId / QuickTestRapidMoveOdId / QuickTestRapidMoveRhLh / CheckMoveNoCut / RapidPointClear / CalcHomePosPts / WriteHomePosPts /
  GetVirtualPoint (OD) / RapidAroundOtherSpindle, SendLToolHome, add_rapid_from_prev_pt / add_rapid_pts, init_prev_lathe_prms / lwr_tc /
  FUN_1801140f0 (viewer/lathe_rapid.c); mcmachinedef BOUNDARYCLASS (viewer/lathe_bdry.c), mccore cutter_comp_2d + OffsetCtourRec
  (viewer/lathe_ccomp2d.c), the lathe tool outline MakeLToolGeo -> MakeGeo -> DefineToolBoundary for GTB tools incl. the B-axis SetOpAngles branch
  (viewer/lathe_toolgeo.c), GetToolChgPos / TurningOpUsesBAxis (lathe_axis.c). Wired into cam2d.c gen_lathe_rough / finish / drill / face (cam_cli
  fileop and the app's regenerate share it). New decompiles in decomp/: mdef_boundaryclass.c, mdef_bdry_deep.c, mdef_bdry_core.c, mdef_bdry_sys.c,
  mdef_bdry_cadutil.c, mdef_ccomp2d.c, mdef_lrapid.c, mdef_toolchgpos.c, mccore_lrapid.c (+ asm notes).
  Oracle (lathe_oracle.md "2026-11-28"): lathe.mcam_8 ops 1 / 2 and millturn ops 2 / 5 / 8 MATCH (were CUT-MATCH); Face 1, Drill 3 / 14 still MATCH;
  4 / 7 still refused. lathe_axis / lathe_face / lathe_tool tests OK.
- Q-LR1..4 answered 2026-11-28 (formats/user_decisions.md) and DONE (commit 5045740): the stock cutting while the op is written is ported
  (update_boundaries_linear / _arc -> ToolDiffLinArc, DiffB1B2 / ArcStretch / B2CutB1 / B2TouchesB1), the lathe colours come from the
  configuration (defaults FUN_1803ba970), v_z = (0, 0) and the op's tool lookup (TlMgr::LatheIDBySlot) are decoded. End moves now from the rule:
  lathe.mcam_8 op 1 (the stored X 5.0 retract), millturn 2 / 4 / 5 (none, as stored). lathe_oracle.md "2026-11-28 later".
- Open: (1) lathe.mcam_8 op 2: the rule writes one end G0 (Z 3.76439, X 4.032; the same corner as its stored start move) where the stored op has
  none - not explained (the cut right stock has the stored after-stock's entity count; SendLToolHome is unconditional in bnci_lrough; the clearance
  pass runs on it - op[0xe8] = 0, op[0x95] = 1 is the condition FOR it, an earlier text here had that the wrong way round - and would add the retract).
  2026-12-17: millturn.mcam_8 op 8 is the same case, its stored after-stock was not cut by the move either (lathe_nci_records.md 4.8). Both DIFFERS.
  (2) DONE 2026-12-17: GetVirtualPoint for ID (ComputeWeirdIDCase); open: with a tailstock; (3) DONE: the drill / groove / thread outlines;
  open: custom tools; (4) DONE: SetCutoffState for Face; (5) FixBdry's fillet repair (mccadutil simple_fillet_gt); (6) DONE 2026-12-17: the
  questions (FUN_1801147c0, GetClearInitPoint, FUN_180113f20, PostToolCrashPrompt: 4.10), the start / end reference points; open: op[0xb3c] = 0
  (GetCurOpBdrys); (7) AdjustHomeClearanceMoves (the regeneration of op N strips / rewrites op N-1's home clearance moves) is not run by
  fileop nor by the app; Backplot's clearance pass makes the same moves again.
- Q-LR5 answered (user_decisions.md): keep the computed end move; DIFFERS until the cause is found. Investigation 2026-11-28, ruled out:
  (a) the stock: after replaying op 2's moves the cut right stock (polygon 2) equals op 2's stored after-stock lathe_bdry 175 entity by entity
      (5 lines, endpoints equal to 1e-6 in); the start stock = op 1's 171 (the 4-line rectangle Z 4..8, X 0.5..2). Its mirror (3) likewise.
  (b) last op: CLRoughTp::bnci_lrough calls SendLToolHome unconditionally after the exit moves (l.202184; no last-op test); the clearance
      post-pass (AdjustLatheClearanceMoves) skips the op (op[0xe8] = 0, op[0x95] = 1) and would add, not strip, a last op's retract (mode 4,
      or strip only with op[0xb92] = 1: it is 0); AdjustHomeClearanceMoves (the regeneration of op N) only changes op N-1; FUN_1801154a0
      (the strip) has no other caller; no last-op / end-of-file function found in mclathe (names searched: Last / Next / Eof). The mccore
      regeneration FUN_1801047d0 after generation was read only in part (bnci_wr_sos / GetOperation / SetOperation; no home-move code seen).
  (c) home / clearances: op 2's home = (Z 10, X 5) both from op +0x870 (868 = 0 so unused) and from its combination 48's ToolChgPos, equal to
      its stored 1002 home field; the clearances b78 / b80 = 0.03 / 0.015 in both lathe groups (1 and its child 2); the tool (B-axis, quadrant 2,
      orient 2) gives the stored start move (the same CalcHomePosPts corner X 4.032), so its outline and clearances agree at the start.
  The end point comes from CalcHomePosPts' GetYCoord over the right chuck (polygon 6: X 4.0 + b78 0.03 + t160 0.002 = 4.032). Not checked yet:
  whether the stored lathe.mcam_8 was regenerated with an older stock / chuck state or another Mastercam version (no evidence in the file read).

## 2026-11-28: lthcc1 make_subloops, Finish mode 'F', Rough remaining stock (branch lathe-subloops, from master bb7d79c; not merged)
- DONE: lthcc1 decoded in full and ported (formats/lathe_toolcomp.md 17; viewer/lathe_toolcomp.c ltc_lthcc1: break_arcs_tool_a, test_if_backside,
  make_subloops, insert_line, find_inters_subloops, intersect_sub_loop). Finish ('F', 0.0) and Rough (part 'R' 0.0; stock copy 'R' -1 / +1) call it;
  lathe_plunge.c lathe_backside (the identity test that refused) removed. millturn.mcam_8 op 4 Finish: MATCH (7 moves, max dev 9e-16).
  Only make_subloops' record-0 branch (tool angle +0x28 in (pi/2, pi) with the first flagged element back-flagged) is refused [N].
- DONE (goal 3): Mastercam's Finish offset is OffsetContour 0x180057d10 -> lthcc0 'F' -> LatheCutterComp0 0x1800b74e0, which tries
  ccomp_pock_from_ctour FIRST and OffsetCtourInfo only when it fails (lathe_toolcomp.md 18). So the ported OffsetCtourInfo is Finish's fallback, not
  its engine: lathe_finish.c now calls ltc_lthcc0('F') with the mcce substitute as the ccomp_pock callback (unchanged primary engine), the fallback,
  ShiftCtourInfo (stock X != Z) and OffsetContour's second lthcc0 for a negative stock; unbreak_ctour_arcs ported (a one-arc contour is no longer
  refused). Ops 5 / 8 still CUT-MATCH (same max dev). Unequal / negative Finish stock is no longer refused - no stored op has either (unverified).
- DECODED, NOT PORTED (goal 2): Rough remaining-stock mode (FindRemainingStock / FindOverlapAreas / FindFirst / NextOverlapArea / CheckCompDirection /
  RemoveAreasOfAir / RemoveAreasOfNoStock / FindAllSurfaceAreas / IntersectionCtourCtour, every this[0x120] reader) -> formats/lathe_rough_rest.md 12;
  the stock from the op's stock polygon (OuterBdryCtour / OpOuterBdryCtour / AdjustStockBdry / MakeOuterBdryCtour / SetLeadInOutLines; with
  corrections to lathe_rough_geometry.md 2.6) -> lathe_rough_rest.md 13. millturn.mcam_8 op 7 stays REFUSED. Still needed before a port can be
  checked on op 7: (1) read the MCMachineDef primitives already dumped in ~/mastercam-re/work/lathe/mdef/mdef_all.c (C3dLine::LineIntersect,
  line_arc_ints, arc_arc_ints, ln_ln_ints2, RotatePt, PtsTo2DArc, CheckPointOnBoundary) and decompile mccore arc_2d_to_3d / restrict_angle /
  is_turret_top / IsMetric; (2) CompStock in this mode always runs OptimizeCompInControl(type 1) -> ccomp_pock_from_ctour (Rough has no engine for
  it: only the Finish mcce substitute); (3) the multi-section rough (op 7's part has 3 sections; lathe_rough.c refuses > 1: section bridge,
  remove_stock_undercuts on the part remainder); (4) CLChainAndCtour::AdjustCtourRec 0x180010bd0 (part ends extended to the stock) read only in part.
- Question for the user (Q-LSL1): for (2), may Rough's OptimizeCompInControl on the stock use the same mcce_contour_offset substitute that Finish uses
  for ccomp_pock_from_ctour (a substitute, not Mastercam's engine), or should it stay refused until ccomp_pock is ported?

## Day run 2026-11-28 (user away; no input needed)
- Running: three Solids agents from master 2f60141 (brief <scratch>):
  solid-prim-thicken (Sphere / Cone / Torus solids + Thicken), solid-fillets2 (Variable + Face to Face Fillet, S17),
  solid-trim-draft2 (Trim to Surface/Sheet + Draft Edge / Plane / Extrude). Questions go to "Day run 2026-11-28: Solids".
- Queued for when they finish (user 2026-11-28, "add that to today's plan"): lathe NEW-op commands un-greyed on the Turning tab
  and the Toolpaths manager's Lathe toolpaths menu, Face (cui_lface.c / lathe_newop.c) as the model: per op the command entry
  (mclathe lrough / lfinish / ... -> init_operation -> chaining / point pick -> edit_lathe_operation), the new-op record from
  LATHE_INCH / LATHE_MM.mcam-defaults, the parameter page (template + control -> op byte map + CL*Prop init / validation / OK;
  undecoded sub-dialogs greyed), the engine on default settings, save / reopen / regenerate. Order: Finish -> Rough -> Drill
  (Finish first builds the shared lathe chaining + lathe_newop generalisation), then Cutoff; Groove / Thread need their engines
  ported first (lathe_groove_cutoff.md, lathe_thread_drill.md: decode only). Check: rebuild stored ops (lathe.mcam_8,
  millturn.mcam_8) through the new dialog and compare with lathe_oracle.py.

- DONE (branch lathe-new-finish, not merged): Lathe **Finish** as a NEW op (formats/lathe.md 12, formats/finish_dialog_fields.tsv): Toolpaths
  manager Lathe toolpaths > Finish (3677) and the Turning gallery's Finish -> the lathe chaining (lfinish / get_valid_chain / analyze_lchains
  type 3 / check_chains_3d_view, default mode Partial = chain_mode_default_lathe 7, the messages and the chaining loop) -> the sheet (tool page
  2452, Finish page 2454, Plunge Cut Parameters 2456 ported) -> lathe_finish.c; save / project / reopen / regenerate. The shared base for Rough /
  Drill: lathe_newop.c `lnop_*` (any opcode: InitOperation's source incl. the list_op_get_prev copy branch, reset_lathe_op_prm_defaults per opcode -
  0x42 / 0x3d done, the default tool of FUN_1801c9700, the tool page's opcode cases), cui_lface.c (one sheet per opcode table, the lathe
  chaining), lfacedlg.cpp (one instance per opcode). Next op = a table + its reset_lathe block + its page.
  Oracle (tools/tests/lathe_newop_oracle.py --save; millturn.mcam_8 rebuilt through the command): op 4 MATCH, ops 5 / 8 CUT-MATCH (the stored
  start G0 from the previous op is not made for a new op), the same after export / reopen / regenerate. op_compare (full): 122/706 differ = the 114 of rg_lr2 at master 2f60141 minus lface_new / lface_mclamp (re-blessed on master since) plus the 10 new lfin_* goldens before blessing - no scene that passes on master differs; lfin_* blessed (9 scenes, 10 files). lathe_oracle.py (stored ops) unchanged: all MATCH but millturn op 7 (refused, as before).
- Questions for the user (Day run 2026-11-28; nothing waits on them):
  - Q-LNF1: a new **Face** after an earlier Face is no longer refused: with config 17028 = y it copies that Face (InitOperation's list_op_get_prev
    branch, decoded now - lathe.md 12.2), as Mastercam. OK to keep (no golden scene covers it)?
  - Q-LNF2: entry / exit **point chains** of a new Finish generate (lathe_finish.c takes them) but the save refuses the op: mccore save_chain_op is
    not decompiled, so how it stores a point chain (TP kind 1 with or without a kind 6 header, its op +0x8c / +0xd4 counts) is NOT DECODED. Decompile
    save_chain_op (Ghidra, mccore) next?
  - Q-LNF3: the sheet shows the Finish Direction combo's four bitmap items as "[0]".."[3]" and the Plunge Cut Parameters bitmaps as their
    tooltip texts (4040..4043) - the pictures are Mastercam's (not in the repo). Keep, or extract them from the user's mclatheres.dll at run time
    like the ribbon icons?
  - Q-LNF4: the Plunge Cut Parameters dialog is drawn as a modal page 2 over the sheet's page area (tabs / OK / Cancel disabled while it is up),
    not a separate window. Keep?
  - Q-LNF5: millturn.mcam_8's machine group uses Feed Calculation "From material" with an X9 material record, so every new lathe op there is
    refused (L-16); the oracle sets the group to From tool first and types the stored feed. Anything to change in L-16 now that Finish needs it?
  - Q-LNF6: a stored lathe op regenerated here is listed in the tree as "Lathe Face" (the label of the lathe op type CAM_LFACE; pre-existing).
    Name it by its opcode (mcam_opcode_name) as the unregenerated row does?

- DONE (branch lathe-new-rough, from lathe-new-finish, not merged): Lathe **Rough** as a NEW op (formats/lathe.md 13, formats/rough_dialog_fields.tsv):
  Toolpaths manager Lathe toolpaths > Rough (3676) and the Turning gallery's Rough -> lathe_rough 0x1801a3d80 / CLRoughTp::lrough -> the lathe
  chaining type 1 (part chain + optional stock chain; analyze_lchains' state machine for both types, 2157 / 2159; RunLatheChainDlg's state prompts
  2151 / 2152 / 2153 / 2154 / 2150) -> the sheet (tool page 2505 with the plunge feed row, Rough page 2455 CLRoughProp, Plunge Cut Parameters on
  Rough's fields) -> lathe_rough.c; save / project / reopen / regenerate. reset_lathe_op_prm_defaults case 0x3c (block 0x1804b2f10 -> op +0x1218);
  RoughPgPrm::UpdateCtrlData. Greyed NOT DECODED: Overlap..., Angle..., comp type items, Semi Finish..., Lead In/Out..., Filter..., Tool Inspection,
  Chip Break..., Stock Recognition / Adjust Stock / Shorten pass (CAppBdry::InitVars). Refused: stock recognition other than "Disable" at OK, the
  engine's refusals (13.6; remaining stock per Q-LSL1), the save of entry / exit points and of a part + stock chain.
  Oracle (tools/tests/lathe_newop_oracle.py --save): lathe.mcam_8 op 1 CUT-MATCH, after reopen + regenerate MATCH; op 2 CUT-MATCH (after reopen only
  the start G0 differs: context, lathe.md 13.8); millturn.mcam_8 op 2 CUT-MATCH (feed workaround: group set to From tool, stored feeds typed), the
  same after reopen. Finish cases and lathe_oracle.py (stored ops) unchanged. op_compare (full): 112/717 differ = exactly the 112/706 of lathe-new-finish 7ec014c
  (the same scene files; no scene that passes there differs), the 11 new lrgh_* files pass (blessed).
- Questions for the user (Day run 2026-11-28, Rough; nothing waits on them):
  - Q-LNR1: OK in the Chaining dialog with no chain does nothing in the shared chaining (cui_chain.c case 1), but Mastercam's RunLatheChainDlg returns
    and lrough then posts 4737 "Error making toolpath." and deletes the op. Make the lathe chaining end there too (only the lathe commands)?
  - Q-LNR2: a Rough with a part + stock chain generates, but the save refuses it: the op's second chain count (op +0x90 = record +0xf8) for two
    chains is not measured (every stored Rough op has one chain; the mill ops' save writes the chain count there, "NOT DECODED"). Make a part +
    stock Rough in Mastercam to measure, or write the chain count as the mill save does?
  - Q-LNR3: lrough posts 4737 "Error making toolpath." on every failure, including Esc in the chaining and Cancel on the sheet (as decoded:
    lrough l.202376). Ported so - keep?
  - Q-LNR4: the rough direction combo shows its four bitmap items as "[0]".."[3]" and the page's pictures 822 / 941 are left out (as Q-LNF3).
  - Note (not a question): the shared lathe new-op files are edited by the Drill branch too (core_ui.h CM_* enum, cui_ops.c menu, mainwindow.cpp gallery,
    lathe_newop.c opname / lnop_supported, cam2d.c, mcam_saveops.c): expect small merge conflicts when both are merged - resolve by keeping both
    opcodes' cases.
- DONE (branch lathe-new-drill on lathe-new-finish, not merged): Lathe **Drill** as a NEW op (formats/lathe.md 14, formats/drill_dialog_fields.tsv):
  Toolpaths manager Lathe toolpaths > Drill (3682) and the Turning gallery's Drill -> InitOperation(0x40) + CLDrillTp::ldrill (no chaining, no
  point pick: the point is the Drill page's X / Z, made by its OnOK) -> the sheet (tool page 2452, Drill page 2453, custom parameters page 2471)
  -> lathe_drill_gen; save (with its point + TP record) / project / reopen / regenerate. Make_op_tool's drill branch ported (lathe_tool.c).
  Oracle (lathe_newop_oracle.py --save, the From tool feed workaround): op 3 MATCH (with T0303: the slot-310 tool's pick is refused, Q-LND2),
  op 14 MATCH, both also saved + regenerated; the copy case refused (Tplane, as Finish's). op_compare (full): 112/715 differ = the same
  112 files as on lathe-new-finish (112/706, run with its own build): every normalised output of the 706 identical, the 9 new ldrl_* files
  (8 scenes) blessed and passing. lathe_oracle.py (stored ops) and lathe_tool_test.sh: OK (millturn ops 3 / 14 now through Make_op_tool).
- Questions for the user (Lathe Drill, Day run 2026-11-28; nothing waits on them):
  - Q-LND1: the Drill page's cycle names, labels, tab texts and the post's enables come from the post text (CPostText pages 0x28 / 0x2b / 0x2e).
    The part's own post / control text is NOT DECODED (millturn.mcam_8: NONE.pst, DEFAULT.control-9), so the sheet shows the texts the code gives
    with no post text (mccoreres 7645.. / 8045.. / 8485..: "Drill/Counterbore", "First peck", "Simple drill - no peck", ..) and every control
    enabled. Keep, or decode the control file's post text first (the mill drill page has the same gap: nc_post.c's Generic Fanuc table)?
  - Q-LND2: millturn's T2020 (slot 310, op 3's drill, bottom turret) cannot be picked: its axis combination 1805 has no lathe Tplane in the part and
    LatheACTplanes::GenerateDefaultLatheTplane 0x1802b36d0 is NOT DECODED (the stored op 3 holds combination 1802). Decode it next?
  - Q-LND3: a new Drill on a part with stock gets both "From stock" checks on (FUN_18002a640, first activation) and its default retract is
    incremental, so bnci_ldrill would measure R from the stock face (GetMaxX / GetMinX of the stock polygon in the drill's band, YStatus) - NOT
    PORTED: the op is refused until 1376 is unchecked or R made absolute. Port the stock face search next?
  - Q-LND4: the point picks (Drill Point... = point_proc_assoc with its associated entity; Depth... / Clearance... / Retract Plane... =
    point_proc_2d + XY_to_lathe) and the Depth Calculator (CsinkDepthDlg) are greyed. Port the picks (the Face page's Finish Z... has the same
    gap)?
  - Q-LND5: OK without opening the Drill page: Mastercam makes no point and bnci_ldrill returns before writing NCI; whether the op is then kept
    with an empty toolpath or deleted (tp_get_all's ok with no TP record, then bnci_section's) is NOT DECODED - here OK is refused with the
    reason. Keep?
  - Q-LND6: op +0xf4 (the page the sheet reopens on) is set by the pages' OnSetPageFocus from their second activation (Drill page 1, custom page 2);
    the tool page's setter is not found and Face / Finish do not port it either - not ported for Drill. Port it for all three once the tool
    page's is found?
- DONE (branch lathe-new-cutoff on lathe-new-drill, not merged): Lathe **Cutoff** as a NEW op (formats/lathe.md 15, formats/cutoff_dialog_fields.tsv):
  Toolpaths manager Lathe toolpaths > Cutoff (3681) and the Turning gallery's Cutoff -> InitOperation(0x43) + CLCutoffTp::lcutoff: the cut point
  pick (get_cutoff_boundary: point_proc_assoc, prompt 4712 "Select cutoff boundary point:"; a point entity -> a new point 'P') -> the sheet (tool page
  2452, Cutoff page 2462 CLCutoffProp with InitializeXTangent / InitSecondaryFeedSpeed / MapToOp / the 4710 notice) -> lathe_cutoff_gen, now with
  make_final_cutoff_ctour in full (the end shapes, lthcc1 'G' / lthcc0 'C' / lthcc2_groove_rough, the lead in amount) and the retract; save (point +
  TP record) / project / reopen / regenerate. reset_lathe_op_prm_defaults case 0x43 (block 0x1804b3690 -> op +0x1270), CutoffPgPrm::UpdateCtrlData.
  Oracle: the only stored Cutoff on this machine is TUTORIAL #1 TURNING TOOLPATHS.mcam op 16 (emastercam 2017 Mill-Turn). The engine gives its cut
  moves bit for bit once the op's planes' origin, reference point return and stock mode are record-patched (tools/tests/lathe_cutoff_test.sh);
  unpatched it is refused (those three are NOT DECODED). Rebuilding it through the new command (lathe_newop_oracle.py case cut16) is refused: the
  part's machine group is not a lathe group. **The new-op path is UNVERIFIED against Mastercam.** Finish / Rough / Drill oracle cases and
  lathe_oracle.py unchanged. op_compare (full, 2026-11-28): 112/735 differ = exactly the 112 files that differ on lathe-new-drill (its merge run, 112/726); the 9 new lcut_* files (8 scenes) blessed and passing. lathe_axis / face / tool / cutoff tests OK.
- Questions for the user (Lathe Cutoff, Day run 2026-11-28; nothing waits on them):
  - Q-LNC1: the cut point pick takes only a point entity (point_proc_assoc then makes a new point 'P', as the stored op 16). Picking a line end, a
    centre, an intersection etc. is refused: point_proc_ap's type char for those and the TP association with the picked line / arc are NOT DECODED.
    Decode point_proc_ap next (the Drill Point... pick needs it too, Q-LND4)?
  - Q-LNC2: the only stored Cutoff (tutorial op 16) is in a machine group with op_group +0x19e8 = 0 (the Mill-Turn tutorial), on planes with an
    origin (-1.5434, 0, 0), with the reference point return and stock mode 2. The engine was checked by record-patching those bytes. Accept that as the
    oracle, or decode the mill-turn group / XY_to_lathe with an origin / SendLToolHome's reference point / stock mode 2 to check it unpatched?
    (A Cutoff made in Mastercam on lathe.mcam_8 or millturn.mcam_8 would check the new-op path directly.)
  - Q-LNC3: InitializeXTangent (the X tangent of a new op from the stock's minimum radius at the cut) is ported for the left stock (lathe_op_stock,
    YStatus / GetMinY); a part with a right-spindle stock (e.g. lathe.mcam_8) refuses the Cutoff page (StockDefined(1): NOT PORTED). OK?
  - Q-LNC4: the secondary spindle speed is validated against the CutoffPgPrm's +0x34, taken as the tool page's (both MaxLatheSpindleRPM(cur_op) when
    the sheet is made; NOT TRACED whether either changes later). Keep?
  - Q-LNC5: greyed: X Tangent Point... (point_proc_2d), Back Face Stock (the group's stock margins), Parameters... (Cutoff Chamfer 2465),
    Clearance Cut... (2479), Peck..., Canned text..., Lead In/Out... (2425), Filter... (2513), the From stock checks. As on the Drill sheet a greyed
    control answers "the control is greyed", not the NOT DECODED reason. Show the reason instead (all lathe sheets)?
  - Q-LNC6: the Cutoff engine refuses the toolpath filter (op +0x2d2, CLTpFilter not ported); the Face / Finish / Rough engines ignore it. Make them
    refuse it too?
  - Q-LNC7: Make_op_tool (lathe_tool.c) on the tutorial part's tools of ops 1 / 3 / 16 gives orientation 8 where Mastercam stored 1 (ops 2 / 4 match) -
    pre-existing, not cutoff code; investigate (the tool's user-defined quadrant / the machine's turret setup)?
  - Q-LNC8: the 4710 notice ("Retract moves are currently disabled ...") is shown at OK; when the generation then fails, only the failure message
    remains visible (cui_message keeps the last). Minor - keep?
- DONE (branch lathe-thread on lathe-new-cutoff, not merged): Lathe **Thread** (opcode 63). Stage A - the engine viewer/lathe_thread.c
  (formats/lathe_thread_drill.md 7): bnci_lthread / find_first_cut_from_ncuts / find_thread_rapid_pt / quad / thdarea / wr_thread_cycle -> the one G0
  to the thread start and the records 200 / 201 (layouts lathe_nci_records.md 2.3), hooked into cam2d.c for stored ops (cam_cli --lthread; lathe_oracle.py
  compares 200 / 201); the thread tool in Make_op_tool (lathe_tool.c: checked on the defaults files' Thread ops). Stage B - the NEW Thread op
  (formats/lathe.md 17, thread_dialog_fields.tsv): Lathe toolpaths > Thread (3678) / the gallery's Thread, the tool page, the Thread shape page 2457 and
  the Thread cut page 2458 (EnableControls from the control's page 10 lathe canned cycles flags, now read by mcam_load.c), save / project / reopen /
  regenerate, lthr_* scenes. **UNVERIFIED against Mastercam: no Thread op with stored NCI exists on this machine** (all parts searched; only the
  defaults files hold Thread records, without NCI). tools/tests/lathe_thread_test.sh (closed form: the defaults op by hand + 21 record edits + refusals).
  lathe_oracle.py, lathe_newop_oracle.py (existing cases), lathe_*_test.sh unchanged. op_compare (full, 2026-11-28): 112/743 differ = exactly the 112 files that differ on lathe-new-cutoff (its run 112/735); the 8 lthr_* files (7 scenes) blessed and passing.
- Questions for the user (Lathe Thread, Day run 2026-11-28; nothing waits on them):
  - Q-LNT1: there is no stored Thread with NCI here, so neither the engine nor the new op is checked against Mastercam. A Thread op made in Mastercam on
    lathe.mcam_8 or millturn.mcam_8 (saved with its toolpath; OD and ID, Canned and Longhand, one with a taper and one multi-start) would check both
    (lathe_oracle.py compares the G0 and every field of 200 / 201). Can you make one?
  - Q-LNT2: the thread passes are the post's (G32 / G76 from 200 / 201); Mastercam also draws the zigzag of calc_thd_pts (graphics / stock update only,
    no NCI). Here the toolpath shows the G0 alone. Port calc_thd_pts for the display (decoded in full) - it is not NCI?
  - Q-LNT3: lathe posting is out (decision P4) and the MP engine's rd200 / rd201 / pthread0$ (CPostThread::ProcessThread) are NOT DECODED, so a Thread
    would post nothing. Since 2026-11-28 (coordinator, safety) every post path refuses a Thread with that reason (lathe.md 17.9) instead of
    posting a program without it. Decode them when lathe posts are taken up?
  - Q-LNT4: UpdateFeedrate takes the tool page's spindle speed (CLTpSheet::SpindleSpeed = vfunc +0x18 of the tool page's PgPrm, its target not traced);
    here |op +0x328| (matches both defaults files: 200 / 20 TPI = 10, 2188 x 0.8 mm = 1750.4). Keep?
  - Q-LNT5: greyed: Select from table... (CLThreadTable: which thread table file it reads is in get_thread_table, not traced), Compute from formula...
    (CLThreadFml), Draw Thread..., the point picks, the allowance table (CAllowanceClass) and Multi Start... (FUN_180138ea0). Which first?
  - Q-LNT6: the stored Thread's start / end-of-operation rapids are refused (LATHEPROJECTCLASS::OpType / the threading tool's outline THDINSERTCLASS
    MakeGeo: NOT PORTED) - the op keeps its G0 with a warning. Decode them next?
  - Q-LNT7: the cut page's first cut when op +0x1240 < tol is 0.25 for inch and 0.01 for mm parts as decompiled (0x3fd0000000000000 / 0x3f847ae147ae147b
    by IsMetric) - the inch / mm values look swapped but are kept as read. OK?
  - Q-LNT8: lathe.mcam_8 / millturn.mcam_8 hold no thread tool, so the scenes pick their other lathe tools for the Thread (the tool page lists every
    lathe tool here; whether Mastercam's lists only thread tools for a Thread op is NOT CHECKED). Check / decode the list filter?

- DONE (branch lathe-groove from lathe-new-cutoff, not merged): the Lathe **Groove (Chain)** engine, opcode 68 with one chain (viewer/lathe_groove.c,
  formats/lathe_groove_cutoff.md 4): bnci_plunge_rough_single with the stock line it makes when there is no stock, groove_nc and the plunge-line code
  (cut table, centre-out / one-way order, wall lines, depth bands, pecks, backoff, retract, collision avoidance), and the finish (finish_chain_grv:
  OffsetChainGrooveCtour, SplitGrvCtour, tangent / perpendicular leads, BreakRapidMove, GrooveFinishRetract with its backoff test); lthcc0 mode 'G' with
  its hint, GetCutAngle for the groove opcodes, B2TouchesB1, ToolTouchesComponent (LrTouch) for lathe groups. Hooked into cam2d.c (gen_lathe_groove)
  with lathe_rapid.c's start / end rapids. Oracle: TUTORIAL #1 op 4 (the only stored Groove with NCI here) gives all 58 stored moves with the view
  origin and op +0xb68 record-patched and the components taken as none (tools/tests/lathe_groove_test.sh); unpatched it is refused. **Opcode 62 (1 point /
  2 points / 3 lines) is NOT ported** (no stored op to check; CGrooveShape's virtual slots are anonymous). **Stage B (the new Groove command): chain definition done 2026-12-02 (branch lathe-groove-new, see that section).**
  op_compare (full, 2026-11-28, with the PARTS link in the worktree): 112/735 differ - the same count as lathe-new-cutoff (112/735); none of the
  lface_* / lfin_* / lrgh_* / ldrl_* / lcut_* files is among them (the file list of the lathe-new-cutoff run was not kept, so the sets were compared by
  count only). lathe_oracle.py, lathe_newop_oracle.py --save and the lathe_*_test.sh tests unchanged / OK.
- Questions for the user (Lathe Groove, Day run 2026-11-28; nothing waits on them):
  - Q-LGR1: the oracle for op 4 needs three stand-ins: the view origin patched to 0, the stock flag op +0xb68 (3) patched to 0 (the stock line from the
    chain's top instead of GrvOuterBdryCtour - the chain ends lie on the stock radius there) and "no components" (the tutorial's machine group is a
    mill-turn group; the stored moves show no component split). Accept that as the check, or decode GrvOuterBdryCtour / OpOuterBdryCtour for the groove
    types (InitVars, SetGrvLeadInOutLines) and the mill-turn group's components next?
  - Q-LGR2: a lower-turret op (op 4's tool plane: X = -world y) is written in the NCI frame, so on screen its toolpath is mirrored against the geometry
    (the other lathe engines only take the upper plane, where both agree). Draw lathe moves in the view frame instead (the NCI frame then only for the
    oracle / post)?
  - Q-LGR3: a user-direction lead vector (prm_lathe_ee_vec +0x4a = 0) with a lower-turret tool: calc_manual_ee_vector 0x18003f5d0 takes the stored
    vector as is, the Face / Finish ports mirror its X (measured on the stored ops, lathe_finish.c lnw_ee_vec). The groove refuses that case. Which
    applies needs a stored op with such a lead - keep refusing?
  - Q-LGR4: opcode 62 (1 point / 2 points / 3 lines): no stored op with NCI on this machine (only the defaults' op 55). Port CGrooveShape (make_groove,
    groove_struct_to_ctour, trim_grv_bottom, the vtable slots +0x30 / +0x40 by disassembly), rough_one_groove_without_stock and finish_one_groove
    UNVERIFIED, or wait for a Groove made in Mastercam on lathe.mcam_8 / millturn.mcam_8?
  - Q-LGR5: stage B (Lathe toolpaths > Groove: CLGrooveTp::lgroove 0x18007e900, the definition dialog CLGrooveOpt, the picks per definition, the
    Groove shape / rough / finish pages) is not started. Next run, starting with the chain definition (the only checked engine)?
  - Q-LGR6: the oracle switch LATHE_GROOVE_TOUCH_NONE=1 (ToolTouchesComponent = -2 without loading the components) is an environment variable read by
    cam2d.c gen_lathe_groove, used only by lathe_groove_test.sh. Keep it there, or make it a cam_cli option?
    DONE 2026-12-02 (lathe-grvtool): moot - the switch is removed (MakeGroovingToolGeo ported; op 4 matches with the components).
  - Q-LGR7: the finish refuses compensation other than computer, a single-half pass (its retract point uses LATHETOOLCLASS +0xb80, the tool outline's
    clearance) and the backoff amount without op +0x15b8 (also +0xb80). Port the tool outline's clearance from lathe_toolgeo.c (ltg_make) next?
    2026-12-02: kept refused - during the groove bnci nothing sets +0xb80 for this op (its writers run only in MakeLToolGeo's callers / the
    clearance post-pass / the tool dialog), so its value there is whatever the last such call left: NOT DECODED (formats/lathe_groove_bdry.md 9.2).
## Overnight 2026-11-27 -> 11-28: Lathe Rough with compensation in the computer (branch lathe-rough-cc, from gh-sync)
- Start: gh-sync = master + SH-1 (3d575ce) + the GitHub tree 0986728 (a05ab19; work of 11-20..11-26 done in another checkout:
  its tests lathe_oracle.py / sld_oracle_replay.sh / loft_scene.sh / export_scene.sh / lathe_plunge_test.sh, webparts, schema_2017 and
  its user_decisions entries are NOT here). Build clean.
- Baseline: every local stored Rough op refuses "compensation type 0 ... NOT PORTED": lathe.mcam_8 ops 1 / 2, millturn.mcam_8 ops 2 / 7
  (~/mastercam-re/files). lathe_oracle.md open item 2 (26 of 32 web ops).
- Plan: (1) a stored-vs-regenerated lathe compare script (lathe_oracle.py again, local parts); (2) decode lthcc0 / lthcc1 / lthcc2_rough
  (+ make_subloops if a chain needs it) from decomp/mclathe_all.c into formats/lathe_toolcomp.md; (3) port into lathe_rough.c; (4) match
  the 4 ops move for move against their stored NCI; (5) then compensation in control (G41 / G42) if time. Not merged until regress3.
- DONE same night: gh-sync merged into master (405a3d5) after regress3 rg_ghsync: 3D oracles + 205 fileop outputs identical to
  rg_pcr4; 16 goldens re-blessed (ea15d58), each traced to a synced decoded change (Solids radio, tree overlays, draft direction,
  Draft saved, solid Delete, recalc marks dirty). Known stale goldens unchanged (misc 5, stockplanes 18, op 109, wf 1). Rebuilt.
- DONE (not merged, branch lathe-rough-cc): `tools/tests/lathe_oracle.py OUT PART|DIR ...` rewritten (stored NCI vs `cam_cli fileop --moves-full`,
  new cam_cli option; results MATCH / CUT-MATCH / DIFFERS / REFUSED; formats/lathe_oracle.md "2026-11-27"). Compensation in the computer for Rough:
  `viewer/lathe_toolcomp.c` (lthcc0 'R' -> LatheCutterComp0 -> OffsetCtourInfo / OffsetLatheCtour with the start / end rays, fillets and the loop
  removal; ShiftCtourInfo for stock X != Z; lthcc2_rough; break_arcs_into_q / break_arc_q) with the mccore / systypes primitives decompiled tonight
  (decomp/mccore_lathecc.c, decomp/systypes_ints.c), lathe_rough.c CompBoundaries / WriteCutList for cc 0; decode in formats/lathe_toolcomp.md 16.
  Result: lathe.mcam_8 ops 1 / 2 and millturn.mcam_8 op 2 give the stored cut moves (max dev 1e-12), CUT-MATCH: only the start / end-of-operation
  rapid differs (lathe_oracle.md open item 6). millturn.mcam_8 op 7 stays refused (remaining-stock mode + stock from the op's stock polygon: NOT
  DECODED, not compensation). Face / Drill (3 ops) still MATCH, Finish 5 / 8 still CUT-MATCH (the same start rapid), Finish 4 still refused (lthcc1).
  lathe_axis_test.sh / lathe_tool_test.sh OK; lathe_face_test.sh fails case 3 "entryexit: not refused" on gh-sync already (lathe_face.c ports the
  vectors since 11-26). No lathe_rough_test.sh / lathe_finish_test.sh / lathe_plunge_test.sh in this checkout.
- Changed behaviour (towards Mastercam, no stored op to check): Rough with compensation off now offsets through the same lthcc0 / OffsetCtourInfo
  (r = 0) instead of the ccomp_pock stand-in (offset_ct, removed), and its quadrant breaking uses the exact break_arc_q.
- Open: (1) the start / end-of-operation rapids (flag 0x200 add_rapid_pts corner from the previous op's end: decoded, not ported; 0x1000 / 0x800 /
  0x400 home-position moves with components: CalcHomePosPts / GetClearInitPoint NOT DECODED); (2) compensation in control (G41 / G42) for Rough - not
  started: no local stored Rough op uses it, so nothing to compare with; (3) [DONE 2026-11-28, section above] lthcc1's make_subloops (Finish 4 and any Rough whose chain has a segment
  behind the tool's edges); (4) FindCutPoints' cc-computer 'S' replacement of a stock cut end (refused); (5) [DONE 2026-11-28: Finish through ltc_lthcc0 'F'] lathe mode 'F' still uses the mcce
  substitute in lathe_finish.c (ccomp_pock_from_ctour first, OffsetCtourInfo as fallback - the fallback could now come from lathe_toolcomp.c).
- Questions for the user (not decided tonight): Q-LRC1: should `cam_cli fileop` (and the app's regenerate) take the previous operation's last NCI point
  to write the 0x200 start rapid as Mastercam does, or is CUT-MATCH the target for now? (Read tonight [D]: FUN_1801140f0 (called from
  init_prev_lathe_prms) seeks the NCI file to the previous op's section (op +0x80), bnci_read_sos, and walks its records to the -3, keeping the
  last 0 / 1 / 2 / 3 / 81 point through lathe_to_XY - so Mastercam takes the previous op's STORED last point; it starts from the op's home point
  op +0x870. Still missing for an exact port: the rest of init_prev_lathe_prms' conditions, ComponentsDefined, and BreakRapidMove's tolerance
  TOOLPATHOPCLASS +0x1b8 (value NOT DECODED).) Q-LRC2: update lathe_face_test.sh case 3 to expect the ported entry / exit vectors instead
  of a refusal? Q-LRC3: keep the cc-off Rough change above (it follows Mastercam's code path, but no stored cc-off op exists to confirm it)?
- 2026-11-28 user answers (formats/user_decisions.md Q-LRC1..3): Q-LRC1 port the 0x200 start rapid; Q-LRC2 update the test; Q-LRC3 keep.
  - Q-LRC2 DONE: lathe_face_test.sh case 3 now checks the entry / exit vector moves (LATHE FACE TEST OK). Q-LRC3: kept, nothing to do.
  - Q-LRC1 STOPPED at a decode gap, nothing ported (lathe_nci_records.md 4.7): decoded tonight - TOOLPATHOPCLASS +0x1b8 = 1e-4 in / 0.001 mm
    (InitTolerances 0x1801dd700), init_prev_lathe_prms in full (the previous op's stored end point only when lwr_tc says no tool change: millturn
    ops 2 / 5 / 8 yes; lathe.mcam_8 op 2 changes tool -> prev = home -> the 0x1000 home branch, so it is not a 0x200 case at all), lwr_tc,
    ComponentsDefined (polygons {0, 2, 4, 6, 8, 10} = stocks / chucks / ..: 1 on both local parts, which define a stock). Missing: with
    components defined, CalcRapidPts goes to CalcRapidPtsOdId, whose QuickTestRapidMoveOdId / GetYCoord / CheckRapidMove / CheckMoveNoCut test
    the tool's polygons 0x12 / 0x13 (BOUNDARYCLASS::Translate / Stretch, mcmachinedef.dll) against the TOOLPATHOPCLASS polygons 0xc .. 0x11
    (builder not found) - NOT DECODED, so the corner point cannot be written without guessing. Next step if wanted: decode those (mclathe
    0x1801de230, 0x1801dd3a0, 0x1801d9d40, 0x1801d9a70; mcmachinedef BOUNDARYCLASS::Translate / Stretch / the polygon tests) and the
    TOOLPATHOPCLASS polygon builder.

## Create Letters live until OK (2026-11-19, branch letters-live, not merged; user decision LET-1)
- DONE (not merged): click / arc pick / Top of Chain build the letters live; Apply rebuilds at the same placement with the panel's
  settings; another click / chain moves them; OK (Enter) commits one undo step; Esc / Cancel drops them. Letter geometry unchanged:
  the 17 wf_letters scenes (now ending with OK) are byte-identical to their goldens; 9 new scenes wm_let_l1_* (goldens in
  ~/mastercam-re/regress/golden/wf_letters, run with WF_SCENES=tools/tests/wf_letters_scenes.txt).

## Operation rename in the Toolpaths tree + new-toolpath audit (2026-11-19, branch op-rename, not merged)
- DONE: an op's label edit as Mastercam's (formats/opmanager_menu.md 3585 "Operation rename"): a click on the selected op's label
  (TVS_EDITLABELS, opmanres dialog 145 control 197) edits its comment (OnBeginlabeledit@1803609f0), OnEndlabeledit@180361440 writes it
  to record 0x6e (strcpy0 0x78: <= 119 bytes, empty clears, Esc keeps), part modified, op not dirty, row rebuilt (InitTvOpText). Core:
  cui_misc.c op_rename_begin / op_set_comment (stored ops: raw 0x6e + Op.cmt_edited -> the save patches the kept record, project
  line OPCOMMENT; ops of ours: CamOp.name). Op.comment / CamOp.name widened 64 -> 0x78. Tests: op scenes op_rename_* (steps
  tpslowclick:N / oprename:N, renameedit:TEXT / renameesc / ask:TEXT / askcancel).
- DONE (user answers Q1-Q3, Q5): op comments are ANSI (Windows-1252) as Mastercam stores them - the Qt op dialog Comment and the
  tree's label edit convert (cp1252.h), the loader keeps bytes >= 0x80; the group rows' slow-click rename (OnBeginlabeledit lParam -1,
  then 3585's rules); the edit starts only on a click on the label (TVHT_ONITEMLABEL); S3 below.
- Open: F2 / a keymap entry starting the label edit: NOT DECODED (user Q4: left out until decoded). Other places that show an op
  comment in the Qt app (Edit Common Parameters list, Backplot rows, Verify info, the op dialog's op lists) still read it as UTF-8:
  a non-ASCII comment shows wrongly there (display only).
- New-toolpath audit: formats/new_toolpath_audit.md (every Toolpaths-tab command: works / refused / broken). Fixed: S1 (Multiaxis
  Drill / Circle Mill started the 2D ops: greyed), S2 + the High Speed row texts (op_make_description's " (style)" for 0x84 / 0x86).
  - S3 DONE (user Q5): a project's op whose generation fails is kept, dirty, no moves (cam2d.c cam_load_ops_ord; scene op_keep_failed_3d).
  - B1 fixed 2026-11-19 (op-rename-b1): not a hang - am_grid_build's ring search took ~47 s per generation of a rectangle; see
    formats/new_toolpath_audit.md B1, scene op_areamill_reopen_regen.
  - B2 DONE: stored ops of the 3D ports' codes regenerate (cam_fileop.c cam_fileop_type3d / op_from_file_3d); Plunge corners as point
    TP records; new Multisurface Pocket's record with the T-1 block. tools/tests/rt3d_roundtrip.sh: 17 / 17 types move-identical
    before the save and after the .mcx-9 reopen, NC posted. (3D ops are still written without their NCI section: nci_save.md.)
  - Not ported (greyed): FBM Mill / Drill, Swept 2D / 3D, Revolved, Lofted, Ruled, Auto Drill, Start Hole, Manual
    Entry, Point; 3D Hybrid, Flowline; all 18 Multiaxis items; Utilities Stock Model, Probe, Multiaxis Linking, Toolpath Transform,
    Convert to 5-axis, Trim, Nesting.
## 2026-12-02: Probe phase 1 finished + C reader (branch probe-props from probe-port; formats/probe.md 3.1 - 3.1.2, 14)
- DONE decode: v-line N = number of top-level statements (SaveOperation FUN_1800b2430); header leading %X = the property collection's
  GetUnitMode (1 metric); header count = number of children (FUN_1800d0480(+0xf8)), statements nest depth first; G-Code Block writes
  its header only (FUN_1801deaa0); TOLERANCE fields = SprpTolerance / SprpLinearTolInfo / SprpGDTInfo (typelib) incl. kinds, GD&T
  types, edit flags; the "?" properties = registered by their class with name id 0 (46 stored, all hidden); enum items (47 AddEnumItem
  helpers, 165 tables, 436 items; 179 / 179 stored ENUM values named); units (FUN_18004be20 + NoUnitConvert FUN_180043820 call sites;
  angles degrees). probe.md 3.1.2: one table per statement type of the 11 ops (tools/probe_props_md.py).
- DONE C: viewer/probe_data.c / .h (archive, RENCDS decode / encode on the system zlib, statement tree, property lines, TOLERANCE,
  class registration + enum table viewer/probe_props_tab.inc from tools/probe_props_c.py, unit rule, names at run time, dumps), writer
  = byte-identical round trip; mcam_load keeps the PROBE_DATA record (probe_body); cam_cli PART probe [--props]; app step
  probedump[:props]. tools/tests/probe_data_test.sh: all checks pass, C tree == probe_data.py.
- PENDING PRB-7 (user_decisions.md): Renishaw's names quoted in probe.md's tables - OK in git?
- NEXT: phase 2 rest (op life cycle, BNCIProbe / make_path glue once phase 3 yields paths, Configure dialog 103); the probe DB fields
  (3.2, PP_pdbProbeDatabase); the 19 inline AddEnumItem functions; CprgCtrlIfStatement::GetName (op comment of an If op); v26 (2017
  re-save) format - needs a 2017 save of the sample parts (windows_checklist.md 15).
## 2026-12-02: Probe phase 3 - Renishaw cycle moves (branch probe-moves, not merged; formats/probe_moves.md)
- DONE: viewer/probe_moves.c (GenerateToolPath of Point, Plane type 1, Circle type 1, Web / Pocket + Side / End; the no-move types;
  mcprobe make_path / AddToolpathToMastercam incl. the "feed" codes 10 / 11 / 12 / -2 and the no-path home rapid). Oracle
  tools/tests/probe_moves_test.sh: 11 / 11 stored probe ops MATCH (6 with moves exact / <= 1.2e-13, 5 one-rapid).
- DONE: probe-props merged (C reader); viewer/probe_regen.c drives probe_moves.c from a part (11 / 11 MATCH from the parts) or an
  archive; Wine oracle of edited ops (tools/tests/probe_wine_cases.sh): 38 / 38 MATCH Renishaw. Circle retract height / outside /
  toolpath type 3 (OOMaths polyline) decoded; backoff = standoff (Cycle slot 55).
- NOT WIRED into the app's regeneration (decision needed, see the branch report): a regenerated Probe op needs its whole NCI section,
  and mcprobe's non-move records (WriteOpHeader, WriteProbingTrailer 1042 / 1043 / 999 / 152, the 1056 PRB_PST comments) are not
  decoded; the stored NCI also lacks make_path's 1040 / 1041 (X9 mcprobe differs). Probe ops cannot be edited here yet, so a
  regeneration would only reproduce the stored moves.
- NOT DECODED (probe_moves.md 4): Plane grid quad reorder / FitMinZone, Circle measurement types 2-4, other statement types,
  validation (no-path) rules, the Cycle's +0x6c, the Cycle's probe among several DB probes.

## 2026-11-30: Probe phases 0 / 1 (branch probe-port, not merged; formats/probe.md 3.1 / 3.1.1, PRB-1..6)
- DONE phase 0: Ghidra projects + full decompiles of PP_prgProgram, PP_pstPostProcessor, PP_ncpNCPostProcessor, PP_prsParser,
  PP_prpPropCollection, PP_pdbProbeDatabase, PP_cfgConfiguration, PP_FileUtilities (~/mastercam-re/work/probe/ghpp, dump/); typelibs (tlbdump/).
- DONE phase 1 (decode, tools/probe_data.py): RENCDS = 5-bit A-Z0-5 + zlib, NO key (11 / 11 lines re-encode byte-identical); statement
  headers + type names; property lines (53 / 53 rebuild, 269 / 269 numbers); TOLERANCE values (122 / 122); the probe DB uses the same tokens.
- Checked: the app (Qt, generic op path) already lists the probe ops with their stored names and NCI points (Probing Example 2: ops 1, 2,
  9, 11, 13, 14 "Probe"). The two X9 sample parts cannot be re-saved here (tool manager archive not readable: an X9 limitation, not probe).
- DONE 2026-12-02 (probe-props, section above): property ids per statement type, TOLERANCE fields, the v25 line's N.
- WAITING (user, PRB-4 (a), windows_checklist.md 15): the probing examples saved as 2017 .mcam + posted NC - needed for the round-trip save
  test of probe ops and the stage-1 post.

## Probe toolpath + Renishaw Productivity+ (PRB-1, 2026-11-19; branch probe-survey, not merged; formats/probe.md)
- DONE: survey + plan (formats/probe.md): mcprobe.dll is glue (op, NCI from Renishaw statement paths, PRB_PST comments for the MP post,
  NC post-processing tool); the program model, cycle moves and macro post are Renishaw COM DLLs (9.7 MB code, no symbols); the NC dialect
  rules are in "... Encrypted.RenPP" files. 11 distinct stored ops in 2 Mastercam sample parts (not the user's), no probing NC anywhere.
- WAITING FOR THE USER: probe.md section 9 (Q1 encrypted RenPP - recommended: stop at stage-1 NC for now; Q3 NC oracle from the Windows
  PC; Q4 Wine harness with Mastercam's OEM string). Then phases 0 -> 1 -> 2 -> 4 (tooling, part data + RENCDS decode, mcprobe port,
  stage-1 post), phase 3 (cycle moves vs the 11 stored NCI), UI.
- DONE 2026-12-03 (branch probe-newop): the Mastercam side of a new Probe op ported as far as decoded (viewer/probe_newop.c:
  set_op_prm_defaults(0x96), InitOperation's steps, ShowToolDialog's DB read / block / name lookup, the safety / approach registry
  defaults 25.0 mm / 1.0 in); oracle tools/tests/probe_newop_rec_test.sh vs the 11 stored Probe ops: 44 of 60 fields equal on all
  (probe.md 15.10). Not linked into the app; the Probe menu stays greyed.
- DONE 2026-12-03 (probe.md 15.11): OMsetOperationToMachine (+0xf8 / +0xfc / +0x100 / +0xae8), CtrlToolComp (+0x56c),
  GetToolChgPos (+0x870, identity WCS view), op +0x96, the plane step (+0xc98), the new tool through toollib.c tool_op_info
  (+0x330): 51 of the table's fields equal on all 13 rebuilds.
- NEXT (probe.md 15.11, NOT PORTED / NOT DECODED): the arc filter block +0x2b8 (session globals, FUN_18004dd30); init_misc_values
  (the post's misc values: no post); init_operation_nci_path / InitFileName naming; the active planes beyond system planes and
  GetMatchingWorkOffset; the new tool's slot / GeometryFile / DisplayType; the later writers of +0x930 / +0x9b8 / +0xc17 / +0xd8 /
  +0x7e / +0x96 / +0x868; who calls SetUserSafetyPlane; Web-Pocket with invalid values (the parent-error chain: +0x44 = parent id
  and the validation pass FUN_180051510 not established).
- WAITING (Windows): windows_checklist 17 (a real new Probe op's record + NCI) and the inch newop oracle - the remaining gate for
  the Probe menu (user decides).

## Generated op == saved op regenerated (2026-11-19, branch regen-consistency, not merged; formats/mcam_write.md 12)
- BUG (user, PCR rack rebuild): `cam_cli PART contour ... --engrave ... --mcam OUT` cut without leads, the saved op regenerated
  (GUI tpregen / `cam_cli OUT fileop ID`) with R10 arc leads 18 mm off the part. Root: `--engrave` (contour_type 2) is ours, not a
  Mastercam Contour mode (0x1308: 0 2D / 1 3D / 2 2D chamfer / 3 3D chamfer / 4 Ramp / 5 Remachining / 6 Oscillate; audit
  2026-10-26 coreui 1.7); the engine dropped the leads at generation while the save wrote the default op's Lead In/Out (0x8f0 on).
  FIXED: `--engrave` = a 2D contour with Compensation Off (0x5d0 = 4) and Lead In/Out off (0x8f0 = 0), set before generation.
- DONE: `tools/tests/regen_consistency.py OUTDIR [--nogui]` - every 2D op type cam_cli makes (contour 2D / chamfer / engrave mode,
  pocket, drill, face, slot, helix, circle, thread, dynamic, area, dyncontour, peel, engrave 416) on corpus parts, generated with
  --mcam, regenerated by `cam_cli fileop` and the Qt app's tpregen (`movesout:` step): moves + feeds must be identical. Fixed on the
  way (each cited in mcam_write.md 12): library tool number clash (slot), thread pitch / hand / ID-OD / direction not saved, retract
  rate (save + new op from the tool), 2D chamfer tip diameter lost on reload (TL_ID +0x3f8), compensation-off CCW chains (saved
  reversed + start kept), 2D HS feeds / gap from the default record, 2D HS fields not saved (stepover 0x1730, min radius, micro lift,
  plunge angle, back feed, gap), stored op coolant word not read, pocket zigzag / helix pitch not saved, drill clearance vs R
  plane, contour depth cuts / Multi Passes of a new op. Result: 34 cases (27 types / modes + 7 option sets) x fileop + GUI, 0 differ;
  the user's PCR op 4 (scratch copy) identical too.
- Open: the 3D types (optirough, srough ...) and lathe face are not in the test (their save paths need surface / solid references).
- Open (user decision 3, 2026-11-19): a library tool whose number a part tool already has - cam_cli keeps the library number (a
  second tool of that number in its own slot), the app renumbers it (cui_toolpage.c part_add_tool). Left as is until Mastercam's
  WarnOfDuplicateToolNumbers (machine group +0x11bc) is decoded; then both follow it.
- DONE (user decisions 2 / 4): contour_type 2 is gone from the engine, the save and the op dialog (`--engrave` and older projects'
  "Engrave" contours become Compensation Off + Lead In/Out off, cam2d.c cam_contour_engrave_compat); a Compensation Off closed chain
  is cut in its own chained direction as Mastercam does (was ours: CW), and the save keeps it as chained.

## Toolpath (NCI) saved with the part (2026-11-19, branch nci-save, not merged; formats/nci_save.md)
- DONE (not merged): decoded where the NCI lives / how it ties to the op / the dirty flag (save_db, bnci_restore, bnci_op_section_valid,
  FUN_180103fb0); the save writes the NCI section of ops computed here (nci_write.c) with record +0xfc = 0, NCI_ID when the base has
  none, tp_hdr +0x78, every NCI record's +0x10 = its offset. Tests tools/tests/nci_save_check.py (loader emulation),
  nci_save_oracle.py (15 move-identical user ops: 897 / 946 records equal within 2e-5, the rest = nci_writer.md 7 NOT DECODED).
- Open (user NS-1): only Drill sections by default - Mastercam writes a section-start block per pass in 128 / 149 Contour sections and
  Reverse toolpath reverses per block; ours (one block) reverses a multi-depth op as one pass (PCR op 3: full depth first).
  Decode the engines' bnci_wr_sof rule (Contour FUN_180218410 *param_4, Pocket, 2D HS) + markers -4..-7, then lift the gate.
- nci-passes (branch, not merged; formats/nci_save.md 7): per-pass section-start blocks decoded (FUN_180045770 for Contour / 2D HS,
  wr_pock_toolpath for Pocket) and ported (Move.sof); Pocket's gate lifted (1 / 1 move-identical corpus section), Contour (129 / 149
  placements, 149 / 149 counts, no move-identical section) and 2D HS (11 / 40) stay gated - user question NS-4. Left: Ramp / Oscillate
  blocks (FUN_1801fe8d0), NAKTO op 2's 2D HS join, Pocket Remachining's blocks, the -4..-7 markers.
- move-accuracy (branch, not merged; nci_save.md 7.1): Contour block placement 129 -> 146 / 149 (deeper cut elsewhere: block after the
  traverse - measured, the FUN_180045770 branch NOT DECODED; stay down also when the next depth is higher, l.6650-6667 + plunge_move).
  Left: 3 Contour sections (offset geometry: arcs vs chords, start 0.01, direction) and 2D HS motion (record counts differ nearly
  everywhere; buckle-v10/11/12 op 2, NAKTO op 2 mm off) - the Dynamic engine port; 2D HS gate closed.
- 2D HS Dynamic (branch hs-dynamic, nci_save.md 7.3): the engine input as true lines / arcs + the DLL-identical MCCECalcOffset for the
  wall / island offsets: block placement 11 -> 33 / 40, 6 sections move for move; NCI gate lifted for the Dynamic region path.
  Left: NAKTO op 2 region join, buckle-v10 / 11 / 12 op 2 region / entry selection, solid-chain regions (op 31), Dynamic Contour input.
- PARKED (user 2026-11-19, option b; mcce_port_plan.md 9.x): 5 late port / DLL differences (BRACKET4 / bracket4-dashed op 14,
  buckle-v10 op 10, buckle-v6 / v7 op 36): Mastercam shortens the last state-0/1 line step before an r=0.3 arc (FUN_18006db90 /
  FUN_18006d170, mcce_all.c l.61874-62200), the port takes the full step. Needs first: a peloader hook variant that patches a
  function entry and keeps a trampoline to the original (level-4 hooks fail: "no thunk for 0x3a140" - direct calls, no thunk),
  then a level-4 lockstep trace of those trial steps.
  Same rule seen on 2 of 7 Dynamic Contour test calls (nci_save.md 7.3).
  NS-7: being done on branch hs-steprule. NS-8: NAKTO op 2 region switch keeps the feed-plane link until decoded or a second
  example (windows_checklist.md 14).
- hs-dynamic later (nci_save.md 7.3): op 31 solid-chain regions DONE (XT edges); op end G0 to clearance; 19 / 40 2D HS sections move for
  move; NAKTO op 2 plunge at the region change fixed. Left: buckle-v9 op 46 (X9 vs 2017 / input, NOT DECODED), NAKTO op 2 region-change
  clearance + block and region-2 ramp start (NOT DECODED), buckle-v10/11/12 op 2 = Area Mill linker (area_mill.md 11.7), Dynamic
  Contour entity input DONE (gate closed until a stored DC NCI exists, windows_checklist.md 13).
- NS-3 DONE (branch move-accuracy, nci_save.md 7.2): Contour offsets carry their true arcs (ct_tag_arcs) and the NCI line writer drops
  same-point moves and splits diagonal rapids (ct_lin_mill @1808c9eb0): 112 / 149 Contour sections now regenerate move for move; PCR s8 ops 3 / 7 / 8 store arcs.
  Left: the start point at a rolled closing corner (buckle-v10 op 12, buckle-v11 / v12 op 18), NOT DECODED.
- At integration: regress3 - the +0x10 restamp changes the bytes of every saved part with NCI; the save message changed for saves
  with Drill ops.

## Solids on OpenCASCADE: save path + Extrude (2026-11-18, SOL-1..SOL-4; branch worktree-agent-a34e0d6f9f3a722e2, not merged)
- DONE (not merged): stage 1 - the XT writer in the build, Parasolid 27 (X9) / 28 (2017) output, `tools/tests/xt_roundtrip.sh` (formats/
  occt_xt.md 10); the C history serialiser `viewer/sld_ops.c` (`tools/tests/sld_ops_test.sh`: 2,988 / 2,988 corpus extrude ops and 1,150 /
  1,150 ops blocks byte-identical). Stage 2 - the Cut / Boss names decoded (formats/solid_history.md 3.2.1: n1 / n2 / n3, kinds 24 / 45 / 51,
  the 4 / 31 swap corrected), McChainOp xa0 = first entity reversed (2,894 / 2,894), every part save writes the solids made here (SOLID_ID +
  SOLIDXMT + XT + McOpsFile, solid_history.md 8), refusing bodies with NOT DECODED names (Both directions, Draft, Thin wall, primitives).
  Stage 3 - Extrude on OCCT (`viewer/occt_solid.cpp`, formats/extrude.md 7): exact arcs, every mode, Mastercam's names per op;
  `tools/tests/sld_replay_test.sh` replays every user solid's history: 277 / 295 ops make Mastercam's names, 83 / 108 volumes equal
  (buckle-v* chain gaps); `sld_kernel_test.sh` closed-form volumes; solid_compare `sv_*` scenes (new 2017 part, solid added to an X9 part,
  edited op regenerated + saved, refused draft, thin open).
- Regression vs rg_s3: solid 2 -> 61 + 5 new scenes (count word / exact volumes / edge order, extrude.md 7), chain 0 -> 19 (sc_*: solid
  chaining of bodies made here walks their XT now), stockplanes 16 -> 18 (exact cylinder volume; the Iso-plane stock box of a body: a
  pre-existing triangle-count bug in stock_bbox_sel fixed), wf 1 -> 3 (bbox_2d / bbox_cyl_z: exact cylinder volume), srf 0 / 92, fileop
  205 / 205 moves files identical to rg_s3. Goldens re-blessed for exactly those scenes (the baseline failures left as they were).
- Left: (a) Cut / Boss / edit on the part's own solids (convert a loaded solid's history into features: chains by eptr; Mastercam replays
  on edit) and edit of a reopened part solid's ops; (b) the names of Both directions / Draft / Thin wall (trace ps_sweep_wire,
  ps_thicken_sheet, ps_draft_extrude_faces, the Both union) so those solids can be written; (c) SldPrimitiveOp (Bounding Box solids);
  (d) writing SWEPT_SURF / SPUN_SURF instead of exact B-surfaces for extruded / revolved splines (the reader maps them since xtfix2; check
  what Mastercam writes for a spline extrude); (e) Boolean, Fillet / Chamfer (SOL-4 next); (f) delete solid25.c's slab kernel once the
  no-OCCT build is not needed; (g) decode Parasolid's face merge after booleans + its naming (SOL-5a) and chain_to_pock_bound's gap
  closing (SOL-5b); (h) the SOLID_ID attributes from main_attrib (dbput_solid). Not verified in Mastercam (no Windows): formats/windows_checklist.md should get "open sv_new_mcam.mcam /
  sv_x9_add.mcx-9, Regen, edit the Extrude".
## Constant Fillet decode (2026-11-18, branch worktree-agent-a351f00a68046add6, not merged; formats/solid_fillet.md)
- DONE (phase 1, decode only): Solids > Modify > Constant Fillet fully decoded - flow, selection -> edges, every panel control
  (defaults, limits, session persistence), PK_EDGE_set_blend_constant / PK_BODY_fix_blends options (field names from pskernel.dll's
  printers), result naming, the SldFilletOp history record (tools/sld_fillet.py: 858 corpus ops parse exactly), failures, OCCT mapping.
- DONE (phase 2, port, on int-s5 merged into the branch; user decisions SOL-F1..F5): the command, the panel, the pick, preview, OK / OK-New /
  Cancel / Esc, edit + replay, session, project lines, the SldFilletOp record (858 / 858 corpus ops byte-identical through viewer/sld_ops.c);
  solid_scenes fl_* / sv_fillet_* (solid_fillet.md 11).
- ANSWERED 2026-12-03 (sld-xform-edit, the user's request "port the missing replays ... then let the Modify commands work on them" = the replay first; formats/solid_xform.md 6): a fillet on a solid read from the part is refused ("not ported"): its faces / edges have no names until its history is
  replayed (solid_history.md 3.3) - port the replay with names first, or write the op with id 0 records (a deviation)?
- Open (user): SOL-F5 (smooth-edge test at OCCT's default angle) was decided by the main session - confirm.
- Left: mitered fillets name some rebuilt faces 0x34 (OCCT rebuilds a previous blend face without history; no corpus op is mitered);
  Variable / Face-to-Face Fillet (S17): done 2026-11-28, see "Day run 2026-11-28: Solids".

## Shaded face highlight (2026-11-18, branch worktree-agent-afdd857f29b50aa2a, not merged)
- DONE (not merged): decoded gafgr's GAF stipple highlight (GrOGLPipe stipple lists, InitStippleData masks / passes, the draw items'
  user masks, MaintainGrRenderSurface's flags; formats/ui.md "Shaded face highlight (GAF stipple)", dumps decomp/gafhl/) and ported
  it for surfaces in solid_mode 1 (scene.c scene_srf_look + mesh shader stipple, config 4053); srf_scenes.txt srf_hl_* (+ srf_compare.sh
  EV: column and .px colour counts).
- Open (user): this program's one shaded mode is render_cfg 4 (Outline Shaded); Mastercam's Shaded (render_cfg 3) differs for a
  selected surface (list 1: lit select colour + black alpha 0xc4 dots, the Selected flag set by the repaint). A separate mode would
  need the status-bar Shaded / Outline Shaded split (both are solid_mode 1 now).
- Left: translucent display, Glow type 1 / 2, meshes (formats/ui.md, same item).
- DONE (2026-11-19, branch solid-hover, not merged; user report "when I mouse over solids it still doesn't highlight the surfaces"):
  solids - decoded who flags a solid's GrFaces (formats/ui.md "Shaded face highlight of solids", dumps decomp/sldhl/): idle hover =
  DrawAutoHighlight's solid entity (select_ent_univ / FUN_180207a70), config 4037 "Solids by faces?" (y: the front face, n: every face);
  a solid pick mask (Body / Face buttons, Select Target Body) = sld_identify_from_cursor's tag; picked faces = Selected (list 1). Ported
  in the opaque shaded display for part solids (XT + imported STEP), the drive / check prompt, solid chaining Face items and the Extrude
  target body; solid_scenes.txt sh_hl_* (step sldhl + .px colour counts).
- DONE (same branch, coordinator answer Q1): a click with no command running selects / unselects the whole solid (FUN_1804dff70 ->
  FUN_1804e8d50); look = the existing select look (decision: the GrSolid prop set 2 look stays NOT DECODED); Esc clears it; Analyze opens
  a single selected solid. Left: Delete of a selected solid (part writer, mcam_saveops.c), Select All with solids, Transform of solids (DONE 2026-12-03 sld-xform-edit, formats/solid_xform.md),
  window selection in the general selection (none here), faces of solids made in this session (2026-11-29: whole session solids are picked / selected / deleted, branch sld-select-session; their faces still not - SS-1).
- Queued (coordinator answer Q2): Mastercam's per-solid / per-face colours in the solid display (MaintainGrSolid's entity colour,
  CreateNewGrSolid's SldGetFaceColor per face, FUN_18023a290) - needs the GrSolid / GrFace prop sets decoded; config 5052 stays until then.

## UI text fit (2026-11-17, user: "make sure text never overlaps anywhere in drop downs etc"; branch worktree-agent-a49c431a2f8fde47a)
- DONE (not merged): viewer-qt/src/textfit.cpp (combo popups as wide as their items; hand-placed text controls grow into free space,
  multi-line statics / BS_MULTILINE check boxes wrap; header-less trees scroll sideways; Win32 check box gap; the checker
  MCAMUI_TEXTCHECK) + tools/tests/ui_text_check.sh (SCALES="1 1.25 1.5", JOBS, SKIP_RUN; textcheck_scenes.txt = every op type's
  dialog pages, Lathe Face, ribbon tabs, managers). User decisions UI-2..UI-5 (formats/user_decisions.md): tool list columns fit
  their content, NOT DECODED / (ours) markers as colour + tooltip, Wine's Tahoma as the dialog font (viewer-qt/fonts), Quick View
  fit + status area scroll + edit tooltips; Mastercam's bitmap buttons (ECP, Tool Filter types, mcmsurf 999 / 1338) and decoded
  ShowWindow rules for stacked template controls (core_ui pf_hidden: 999, 242 / 1312, 240, 1802 / 1803, 2990 frames, 3205).
  UI-6: four controls nudged by a few px (user_decisions.md); Analyze's one-entity move decoded (32 / 64 px, window 68 px).
  Distinct problems 479 -> 2 at 100 / 125 / 150 % (op dialogs 215 -> 1); GUI suites as the baseline.
- Left (tools/tests/ui_text_known.txt): two values longer than their edit field (Misc Values name, a stock dimension) - they
  scroll with the whole value as tooltip, as UI-5 decided.
- The icon pack needs mcmsurfres bitmaps (tools/extract_icons.py now takes them): the user's ~/.config/mcamui/icons.pack was
  extended in place 2026-11-17 (backup icons.pack.bak-2026-11-17; old entries unchanged, 157 added).

## Where we are (2026-11-17, session master-cam-reverse lathe; master d90cee0, nothing pushed)
**master** (rebuilt 2026-11-16 22:19: build.sh + make -C viewer all) has, from this session:
- Lathe Face REGENERATION of stored ops (merge 63e02b1, L-1..L-4): viewer/lathe_face.c; millturn.mcam_8 op 1 = stored NCI 3/3 moves
  (tools/tests/lathe_face_test.sh). The LinuxCNC post refuses lathe ops (P4). Regenerated ops keep their Tplane label (L-4).
- Op comments as Mastercam (merge d90cee0): L-5 a regenerated / taken-over op keeps its stored comment; L-7 new ops start with an empty
  comment (our "<type> <n>" naming removed; Copy / Paste keeps the source's). Tree, dialog, post, project and saved part.
- New Lathe Face stage 1 (merge d90cee0, L-6 / L-8 / L-9): face from the stock + lathe stock (viewer/lathe_stock.c), engine only;
  test path `cam_cli PART lface - --lathe-defaults FILE`. formats/lathe.md 1-7, formats/face_dialog_fields.tsv.
- Lathe survey + Lathe Rough DECODE only (lathe.md 1-5): turnkernel.dll = CIMCO Edit's HSMWorks engine, not Mastercam's; mclathe.dll
  fully dumped (~/mastercam-re/work/lathe/dump/mclathe_all.c, Ghidra project work/lathe/gh); Rough's depth rule = stored NCI of 4 ops.

**2026-11-17 update:** int-l3 MERGED (c9a69f3) after regress3 rg_l3 (reboot mid-run; resumed from stockplanes): every suite = rg_l2, 7 lface_* scenes pass, fileop identical, 3D oracles identical; master rebuilt. Lathe toolpaths > Face is live. In flight on agent branches (not merged): L-12 spindle clamp + feed modes (worktree-agent-aaac568e0123b626e), Surfaces Extrude / Draft (worktree-agent-a4f5fddf971b042b2), Surfaces Set normals / Untrim / Remove Boundary (worktree-agent-aab335cc2a38c285b), Surfaces Trim x3 + Extend x2 (decode started).

**Chaining dialog + surfaces (user report 2026-11-17, branch worktree-agent-ab4658f97be21905b, not merged):** decoded in
formats/chaining.md "Surfaces in the Chaining dialog": Mastercam adds surfaces to the wireframe chaining mask ONLY in Single mode with
config 6026 "Allow surface edges in single mode" on (the user's config: n), never through the 3D radio; a click builds the surface edge
curve (build_edgecrv_on_surf) as a new entity and chains it. Ported: the mask / hover / click for untrimmed surfaces, the pick's (u, v) by
dist_to_surf (shading off; shading on refused), start values (msf_nurbs_splines 0), no undo record / kept on Cancel (as Mastercam).
User decisions CS-1..CS-4 (6026 was on; exactly as Mastercam; refuse rather than approximate; display list first).
**2026-11-17 (branch worktree-agent-aad5b6dedc7db6525):** the surface display-list points and the wireframe pick are PORTED
(viewer/mcsrfdl.c, core_ui/cui_srfdl.c; formats/chaining.md "The display-list points (port)"; oracle peloader mastercam.dll --sdl,
tools/tests/srfdl_oracle.sh: 2240 cases, 0 differ): real wireframe clicks on untrimmed surfaces chain the edge; the hover / general
selection of surfaces with shading off use the same pick. The shaded triangle cache's builder is found (make_surf_polygons(1, 1, ent,
gl_tolerance, 0, 0) = plm_mesh) and gl_Hit_Surfs decoded (chaining.md "The shading-on pick"), not ported. build_edgecrv_on_surf has an
oracle now (peloader mccore.dll --csurf ECV, tools/tests/ecv_oracle.sh: untrimmed 240 / 240 same; the 112 trimmed answers ready). Next:
**2026-11-17 (branch worktree-agent-a3488f3fce985a190, from ff7794a):** trimmed surfaces in the Chaining dialog are PORTED:
build_edgecrv_on_surf's trim walk (mcpartline.c ec_build_edgecrv_list, from the asm; ECV oracle 352 / 352 default folder, 928 / 928 on
Design + Mill Advanced Training + Handbook 2 / 3), dist_to_surf's FUN_1802de180 (mcsrfdl.c sdl_dist_trimmed; new oracle
tools/tests/dts_oracle.sh 1782 / 1782 and 5292 / 5292), eval_surf_const kinds 2 / 6 / 7 (srfdl oracle 1112 / 1112, kind 2/6/7 parts 0
differ); scenes ch_srf_trim_cap / _dts / _part / _part2 / _part_dts. formats/chaining.md "The trimmed walk (port)", "dist_to_surf's
trimmed branch (port)". Left:
- the shaded pick: **PORTED 2026-11-17** (branch worktree-agent-ae9afce64b219c18e; viewer/mcglhit.c, mccsurf.c cs_glhit_uv, cui_srfdl.c
  srfhit_pick; chaining.md "The shading-on pick (port)"): oracle = mastercam.dll's own gl_Hit_Surfs (tools/tests/glhit_oracle.sh) 6480 /
  6480 picks identical; shaded Single + 6026 clicks chain (ch_srf_shaded*). Left: the shading mesh (make_surf_polygons) of kinds 1 / 2 /
  4 / 6 / 7 / 8 and kind 10 on other bases, and PickShadedPolygonalMeshFromCursor (meshes: MCLoad*Mesh::Intersect in mccore): CS-20
  = not picked with shading on, a click says so - decode them to make them pickable. CS-21 ported (select_ent_univ's buffer = the hover's
  DAT_1809a0c28); left NOT DECODED: a wireframe candidate's parameter in that buffer (select_ent_univ l.540-716 t values).
- eval_surf_const of kind 4 (FUN_18042c080 / FUN_18042d9b0, dumped in decomp/chain_srfedge_const.c): no kind 4 surface in the corpus to
  check it; sdl_build refuses kind 4 - CS-6: refused until a kind 4 part exists (asked: windows_checklist.md section 9).
- CS-5..CS-8 answered (user_decisions.md); CS-5 done (the session node buffer, chaining.md "The node buffer (CS-5)").
- at integration: the msf_nurbs_splines writers (formats/chaining.md table: Curve Dynamic / Flowline / Slice / One Edge / Parting Line leave
  cfg_createNurbs; Constant Parameter / at Intersection restore) into one shared core_ui global.
- chaining a made curve the 2D core cannot (non-XY line, spline outside Engrave, NURBS): **PORTED 2026-11-17 (CS-7, branch
  worktree-agent-a120efd64780c3ea3)** for an operation's chaining - Mastercam's 0x8f mask (any plane), FUN_1801fa6e0 (C-plane radio),
  FUN_1801e8660 for every kind, the made edge curves chain (chaining.md "Curves outside the C-plane, splines and NURBS (CS-7)"). Contour
  takes 3D chains (the narrow 3D contour generated, rt_ctour3d_nurbs); other ops refuse tilted lines; Extrude / wireframe functions /
  Area keep the old rule with a message. Open: CS-9 (decode Extrude's / each wireframe function's handling), CS-10 (chain_area 3D),
  CS-11 (dist_to_arc / dist_to_spline / dist_to_nurbs's t), CS-12 (drawn lines' planar flag), CS-13 (Pocket & co. projection of 3D chains:
  chains_to_pock_bounds), Contour's 2D spline conversion (chain_to_ctour_array splines_ok 0). The bottom cap's NURBS not simplified to an
  arc: the DLL refuses it too (tools/tests/ecv_simp_oracle.sh: 318 / 318, 1655 / 1658 - the 3 = a harness flag), nothing to fix.
- RunLatheChainDlg's modes 1 / 2.

**2026-11-20:** SH-1 (user decision, approved deviation): solid face hover - a wire beats the face only within 5 px on hover
(Mastercam: the whole 17.4 px sel_dist, which left the PCR rack's wire-covered top face almost never highlighted). Working tree, NOT
committed (cui_sel.c, sh_hl_bracket goldens). TODO: commit on a branch after the user tries it; re-bless 7 stale .mcamui goldens
(ex_save, ex_save_edit, ecp_feed, ecp_heights, rename_tp_group, w_ecp, w_rename: PROJECT-FORMAT 2 / ACTPLANE / op names). Status:
formats/status_2026-11-20.md.

**2026-11-19 (night):** int-pcr4 MERGED (81ebbca, rebuilt 23:12): engrave remachining 36/36 (gate removed), live Create Letters (LET-1),
cam_cli.c readability, op rename + 3D reopen + Area Mill speed-up, solid hover / select + pick-point fix. regress3 rg_pcr4 / rg_pcr4b =
rg_pcr3 apart from tree_regen_comment (High Speed labels). Next: readability mcam_saveops.c / cam2d.c; solid Delete; Ctrl+click.

**2026-11-19 (evening):** int-pcr3 MERGED (ce4edab, rebuilt): Engrave engine bit-identical to estamp7, Engrave dll side, 2D-HS step
rule (port = mcce.dll 37/37), nc_post.c readability pilot. regress3 rg_pcr3 = rg_pcr2 apart from 10 Dynamic fileop ops (5 step rule,
5 last-bit). Status: formats/status_2026-11-19.md. Next: remachining gate, readability cam_cli.c / mcam_saveops.c / cam2d.c.

**2026-11-19 (later):** int-pcr2 MERGED (rebuilt): regen-consistency (cam_cli --mcam = fileop = GUI tpregen, 0/34), Contour / Pocket /
Dynamic NCI saved per pass (NS-4..6), contour true arcs + ct_lin_mill line writer (NS-3/5), Dynamic true-arc boundaries (hs-dynamic).
regress3 rg_pcr2: 3D oracles identical; fileop 39/205 = intended Dynamic + op 29 changes; op 111/668 (Dynamic / Peel / whole-arc
contour circles). Next integration: hs-steprule (port = mcce.dll on 37/37 Dynamic ops, NS-7/9), engrave-core, engrave-dll.

**2026-11-19:** int-pcr MERGED (116bcef, rebuilt): cam_cli comp / chain direction / Tabs page / entity ids (cli-opts, CLI-1..3),
imported STEP solids saved as bricks (imp-solid-save, SIS-1..3, 424/424 corpus body ops byte-identical), NCI saved with the part for
Drill ops (nci-save, NS-1..3). regress3 rg_pcr = rg_s6 apart from the save message / Drill NCI / NCI +0x10 restamp; cad two.step test
updated to the decoded naming. In progress on branches: nci-passes + move-accuracy (Contour / Pocket NCI, NS-4/5, arcs NS-3),
regen-consistency (cam_cli vs saved-op regen; engrave-mode leads), engrave-core (+ Wine estamp7 test oracle EG-2, rough C/D),
engrave-dll (wrap, remachining, dialogs). Open bug found on the PCR rebuild: cam_cli --engrave contour leads not saved with the op.

**2026-11-18 night:** int-s5 + int-s6 MERGED (cb16450, rebuilt): the solid save path (SOL-1..6: XT writer, McOpsFile history, Extrude on OCCT, colour / level at creation, exact booleans) and Constant Fillet (solids made here; SOL-F1..F5). regress3 rg_s6 clean (solid 2/127 = the known ex_save files; op_sld_contour_block / op_sld_pocket_hole re-blessed for the XT edge order; horiz / pencil source lists fixed). Next: named history replay of part solids (then Fillet / Cut / Boss on them), Boolean; open: windows_checklist.md 10 (open our solids in Mastercam); SOL-F5 smooth-edge test chosen by the main session (user may object).
**2026-11-18 evening:** int-s4 MERGED (a82b594, rebuilt): Shaded / Outline Shaded as two modes, the decoded shaded highlight in both, Outline Shaded trim loops only (S-15..S-17). regress3 rg_s4 = rg_s3 apart from the new / re-blessed srf_hl scenes. Running: the solid save path (SOL-1..4: XT writer + history + Extrude on OCCT), then Boolean / Fillet / Chamfer.
**2026-11-18 later:** int-s3 MERGED (fcd6eac, rebuilt): Surfaces > Offset + the shaded face highlight. regress3 rg_s3 = rg_s2 apart from the 9 new srf scenes (op lface_project.mcamui re-blessed for the moved ~/mastercam-re path). Next: S-15 (Shaded vs Outline Shaded as two modes).
**2026-11-18 (S-15, branch worktree-agent-a3a78fff9d3870e2a):** Shaded (render_cfg 3) and Outline Shaded (render_cfg 4) are two modes (formats/ui.md "Shaded vs Outline Shaded"): status bar / View tab / Alt+S (LastShadedMode) / Ctrl+T (only shaded, kept through wireframe) as decoded; Shaded draws no surface lines and no solid edges; Outline Shaded draws the surfaces' outline in config 5054 (was the entity colour). OPEN (question to the user): the decode does NOT support "Shaded: selected = list 1, Outline Shaded: recolour only" - the GrRender flags are set by the same paths in both modes (gl_Shade -> FUN_1802298b0 in every repaint sets Selected from the entity), and the only per-mode difference found there is MaintainGrRenderSurface's prop-set index (render_cfg 4: 1; 3: selected ? 2 : 0) into a one-entry UtPropSetList, which most likely changes nothing (an index past the list skips the prop push: GrPipe::Draw 0x10f42250 local_400 = 0) but is not fully decoded. If the gl_Shade path decides the frame, BOTH modes would show a selected surface with stipple list 1 (select colour lit + black 0xc4 dots) and a hovered one lit in its OWN colour (not config 5000) + black 0x40 + config 5000 0x80 dots - i.e. the pre-S-15 port (selected = recolour, hover pass 0 = 5000) would be wrong in both; both modes keep the pre-S-15 highlight until the user decides. To decode next: GrPipe::Draw 0x10f42250 after UtPropSetList::GetAt (what local_400 = 0 skips), and whether the face passes then still find materials 0xb / 0xc. Not ported: Dimmed / No Hidden (render_cfg 2, Alt+S's LastWireFlags choice), the start-up mode / persistence.
**2026-11-18 (S-16 / S-17, same branch):** DONE. The per-mode value (MaintainGrRenderSurface's SetVisibility index) selects one of the GrFace's four own prop sets (AddGrPropSets 0x18031da90 / SetGrRenderColor 0x180328970), which differ only in line colour / width; the face material is the same in all and a surface's GrFace has no edge data, so no pixel changes. Both shaded modes now show the gl_Shade-path highlight (selected: select colour + black 0xc4 dots; hovered: own colour + black 0x40 + config 5000 0x80 dots; hovered + selected: select colour + the hover passes). Outline Shaded draws the surfaces' display-list nodes (a trimmed surface: loops only, FUN_18013a5e0 l.75-85). The S-15 open question above is settled by this.
**2026-11-18 (bug, found by the Offset branch):** after Save As in the same session, a trimmed surface whose base was also made in that session no longer finds its base (the save renumbers the surface ids, the in-memory references are not updated); seen with Flat Boundary and Offset; reopening the saved file is fine.
**2026-11-18 (S-14):** Offset's ours-items to decode: the arrow drawing (shared with Change Normals), non-NURBS bases' stored normal, kind 8 header extents; Calculate (TessellateUntrimmed chord mode, GenGrid(chord) 0x180495000).

**2026-11-18 (open, PUB-2):** open-source stick-font fallback for Drafting (draft.c draft_fonts_load) and Create Letters (cui_wfmisc.c let_font_dir) when no Mastercam fonts are found: a reader for the bundled font (Hershey public-domain data or KiCad Newstroke CC0, licence file alongside), a message that it is a substitute; Mastercam's fonts always win. Then add it to tools/export_public.sh (it is the second allowed non-text file after tahoma.ttf).

**2026-11-18 (to check):** toolpath display vs selection - buckle-v12.mcx-9 with nothing selected draws every op's toolpath; with all 21 ops selected (selops:1..21) only ops 1-5's paths showed (offscreen MCP session). Check against Mastercam's rule for drawing selected / unselected ops before calling it a bug.

**2026-11-18:** int-s2 MERGED (bab7ab8, rebuilt): trim core matched to mccore (worktree-agent-a7c97f289ddaf4224), CS-7 chaining of curves outside the C-plane / splines / NURBS + CS-5 (worktree-agent-a120efd64780c3ea3), lathe feeds From defaults / User defined L-13..L-16a (worktree-agent-aaac568e0123b626e; From material still refused, L-16a search next). regress3 rg_s2 = rg_s1 apart from wf ccurve_tilt (-0 centre z, re-blessed); fileop 205 identical, 3D oracles identical. Still open: CS-9..CS-13 (uncommitted work in worktree-agent-a7b77ff864dc6a5be, 14 files), Trim to Plane shell, srfext oracle batch-order dependence. Stale branches with their work already in master: worktree-agent-a1b6bbd3194321d61, -a77f89982e67ec08e, -aa6a12a5b1ef82b0a, w-backup-cells.

**2026-11-17 later:** int-s1 MERGED (af7ab9e, rebuilt): UI text fit (ui_text_check.sh 479 -> 2), Surfaces Extrude / Draft / Set normals / Untrim / Remove Boundary / Extend (+ To plane via the Plane Selection dialog) / Trim to Surfaces, Ma trim core + march = DLL, Chaining surface edges (wireframe + shaded pick, trimmed edges). regress3 rg_s1 = rg_l3 apart from the branches' new scenes; oracles identical. Still on agent branches: lathe From-material converter search (worktree-agent-aaac568e0123b626e), face trimmer / BinaryPointsAtTol / pm_tess (worktree-agent-a7c97f289ddaf4224), NURBS / 3D-spline chaining CS-7 (worktree-agent-a120efd64780c3ea3, finished, not merged) + its follow-up CS-9..CS-13 (worktree-agent-a7b77ff864dc6a5be). Open: Trim to Plane command shell (build ported, greyed); Plane list 'Select plane icon' button bitmap (misc text-check overflow); srfext oracle 25/582 differ in a batch run vs 2 alone (order-dependent - look).

**In flight** (before 2026-11-17 update):
**In flight** (before 2026-11-17 update):
- New Lathe Face stage 2 = the UI (L-6 / L-8 / L-10..L-12): branch worktree-agent-ae2f66970f48c6949 (f09041f + a939804), test-merged as
  int-l3 (<scratch>, built), regress3 running -> rg_l3. Baseline to compare = int-l2's results
  (rg_l2 + reruns rg_l2b / rg_l2c): op 47, misc 5, solid 2, stockplanes 16, wf 1, srf / chain 0, cad 0 failed, fileop 0/205, units /
  horiz / pencil / blend / hst_rest / stockmodel pass, 3D oracles = rg_end. Stage 2 should add only its 7 lface_* op scenes (passing).
  If clean: `git merge --no-ff int-l3` into master + rebuild; then "Lathe toolpaths > Face" works in the app (lathe.mcam_8: right-click
  Toolpaths manager > Lathe toolpaths > Face > OK). Turning ribbon Face: only after Machine > Lathe.
- Stage 2 refuses / greys: T0202 (right spindle), a second Face, groups with group +0x11c0 set, Mill-Turn groups, point picks,
  sub-dialogs. Saves without stock-after copies (L-11). Part tools only (L-10).

**Next** (lathe, in order): spindle clamp + check after a spindle change (L-12, decode); the stock update writing a lathe op's stock
copies (op +0xb40..); the lathe .tooldb for "Show library tools" (L-10); millturn op 3's axis combination 1805 vs 1802 (unexplained);
then Lathe Rough regeneration (lathe.md 5 NOT DECODED list first). Windows reference parts wanted: windows_checklist.md item 7 (a new
Face from stock), plus Groove / Thread / Cutoff with NCI (L2). Open from before this session: N13-36 HST mesh flip (regress3 not run).

**Gotchas met this session** (integration via regress3, memory integration-regress3):
- A fresh integration tree needs `ln -s <main>/tools/tests/screenshots tools/tests/screenshots` (the test parts) BEFORE regress3; without
  it srf / op scenes that open BRACKET4 fail.
- tools/tests/horiz_test.sh and pencil_test.sh list viewer sources by hand: add every new viewer/*.c there (and Makefile, CMakeLists).
- A system package update during a run (2026-11-16 21:43, qt6-base / glibc / mesa) voids the GUI suites running then ("Bus error",
  libQt6OpenGLWidgets missing): rerun them; never bless output from that window.
- Targeted re-bless (SOLID_SCENES / SP_SCENES + BLESS=1) also rewrites a scene's other files (e.g. stale *.mcamui known differences):
  restore those, and remove anything written to ~/mastercam-re/regress/golden/<suite> that is not a saved part.
- Leftover worktrees of this session: .claude/worktrees/agent-a0d38af22da00ce86, agent-a945793fba8475c35, agent-a8b86f32bc2437725
  (merged), agent-ae2f66970f48c6949 (stage 2, in int-l3), and overnight/int_lface, int_l2 (merged), int_l3 - prune once int-l3 is merged.

## Plane Selection (get_plane_info, 2026-11-17; formats/plane_selection.md)
- DONE on its branch: the dialog 1085 + get_plane_info as a reusable module (viewer/core_ui/cui_plsel.c `psel_begin`, Qt
  viewer-qt/src/plseldlg.cpp), misc scenes psel_*. Not yet called by any command.
- Next (the callers' branches): Surfaces > Extend "To plane" (prompt mccadres 7457), Trim to Plane (worker +0xd0, reselect code 5), Curve
  Slice code 4 (cui_slice.c: replace the NOT PORTED message), Draft Surface - each calls `psel_begin` and disables its panel while
  `psel_open` (spec section 5 "Call interface").
- P-1..P-7 answered and done (user_decisions.md; second pass): stand-ins replaced by decoded behaviour, solid faces ported. Left
  (plane_selection.md 7): a clicked surface's (u, v) = the display-list pick FUN_18013cbc0 (port it once, shared with the chaining
  branch's CS-4), solid edges, expressions in the edits (UIEdit::Evaluate's evaluator), FUN_18031a100 (first-open position).

## TOP PRIORITY (N13-16, 2026-11-13): toolpath motion, fully ported (decode first, no stand-ins)
0. N13-30 / N13-33 HST drive mesh (formats/hst_linker.md 27; N13-33 pass 2026-11-14, branch worktree-agent-addd4274de5be6b70): behind
   MCAM_HST_MESH=1, OFF by default (user decision N13-33). Ported and DLL-matched (mccore.dll, peloader --msm): surface kinds 0, 1
   (parametric), 8 (offset) and 10 over them - corpus kind 0 / 10-over-0 919 + sample 2093, kind 1 / 10-over-1 560, kind 8 / 10-over-8 8
   identical (fill 161 + 3 + earlier 331 identical); refused: 2 degenerate kind 1 / 5 kind 0 (calc_surf_norm fails in the offset evaluation
   or the trim repair). Every surface drive of the corpus's HST ops is now ported; still refused with the switch on: the 10 solid-drive ops
   (Parasolid faceter, third-party), MULTIAXIS ROUGHING FALSE FLOOR op 6 (Cplane not Top), ops with record 0x1662 set (IFF path, none in
   the corpus). Decoded, NOT PORTED (no corpus HST drive needs them): kinds 2 / 4 / 6 / 7 (their eval_surf cases + eval_curve), the trim
   repair FUN_180586a50, polygon meshes (makePmeshStlModel -> make_stl_model / FUN_1803df720), the check model tmpmn5.emm (FUN_180220fe0's
   tmpmn5.tmp converted by mckernel FUN_1800f200c). Measured with the switch on (27.6):
   port (cut ref->ours p95 / ours->ref p95, off -> on): Waterline SWARF_METRIC 3 0.464 / 0.051 -> 0.457 / 0.052; SWARF 4 0.087 / 0.002 ->
   0.066 / 0.172 (the port's contact-angle normal from the mesh); MOLD BOTTLE 4 0.194 / 0.002 unchanged; Raster PARALLELSTEEP 5 (now the
   whole Mastercam mesh, its kind 1 surface included) seg_dist ref->ours p95 0.0006 -> 0.0007, ours->ref 0.0003 -> 0.0004; RESTPASSES 18
   0.0009 -> 0.0011, 0.0004 -> 0.0007. DLL harness (mchmm.dll on the op's mesh) vs the stored NCI, seg_dist p50 off -> on: SWARF_METRIC 3
   0.049 -> 0.0065 mm (levels = stored down to 13.238), SWARF 4 0.0025 -> 0.0002 in, MOLD BOTTLE 4 0.0037 -> 0.0003 in, PARALLELSTEEP 5
   p95 0.0003 both, max 0.0044 -> 0.0042, RESTPASSES 18 p95 0.0005 both. OptiRough TUTORIAL 7 op 5: off fails "nothing to cut" (as on master), on p95 0.124 / 0.121 mm, cut 21522 / 21444.
   N13-33a answered: N13-34 (off until the Waterline contact-angle filter uses Mastercam's weave contact).
   N13-34 pass (2026-11-14, branch worktree-agent-aa8e60cca3ef18e5b, formats/hst_linker.md 31): the weave contact word DECODED + PORTED (= the DLL vertex
   by vertex: MOLD BOTTLE op 4 38846 / 38846, SWARF op 4's weave 34620 / 34620), the window's degrees as mckernel writes them, the weave's fibre count
   (+ 1, FUN_180131690). Passes MOLD BOTTLE 98 = DLL (was 117); SWARF op 4 (bull) 62 off / 54 on vs 65: its passes are the Clipper offset filtered with
   the mesh normal (ours) - with the switch on its cut ours->ref p95 stays 0.171 (0.004 off), as on master. Default unchanged; question N13-34a (answered: N13-35, resume the Voronoi line).
   N13-35 pass (2026-11-14, branch worktree-agent-a722b6e517f8bf72d = W7 Voronoi + weave contact + master fb90997, formats/hst_linker.md 32,
   hst3d_port_plan.md 7 "W8"): bull-tool Waterline WIRED through mchmm's own chain (pockets FUN_18012b1e0, the filter's writer Eva +0x1440,
   FUN_180407c10's Voronoi offset + Corner rounding, the pass writer, the span rule). SWARF op 4 with the switch on = the DLL (65 / 65 passes,
   vertex for vertex); SWARF_METRIC op 3 with Corner rounding generates (27 / 28 passes = DLL). Left (refused, NOT DECODED): FUN_180407c10's
   fallback, WeaveSubdivision FUN_18040af10 (ball tools stay on the direct path), K+0x472's holder, XY != Z stock, the post-flush step of
   SWARF_METRIC 3's lowest level, the piece order. Question N13-35a (Waiting on the user).
   N13-36 / N13-37 pass (2026-11-14, branch worktree-agent-ae2b6e5dad11bd410, hst_linker.md 35, hst3d_port_plan.md 7 "W9"): FUN_180407c10's fallback
   + FUN_1803faee0's tolerance retry PORTED, = mchmm.dll (hmm_vorfix_oracle.sh 27 / 27, 100 / 100). The DLL itself never takes the fallback on
   gen_waterline: the port's pockets differ from the second level on - NEXT: decode FUN_1803fc9b0 (per-pocket weave spawning / "part N killed",
   hz l.1881-2240). N13-36 flip prepared but LEFT OFF (its regress3 not run - do that, explain, flip). Then FUN_18040af10, XY != Z stock, K+0x472.
1. M1 The general linker (replaces the SAFE link rule for every 3D op and 2D Area Mill): Waterline Linking Plan 0x141c (LinkByZLevel /
   LinkWaterlineDirectionStyle, FUN_180075b48), the Raster / Spiral / Radial linkers incl. spiral pass joining FUN_18037dc90.
   M1 status 2026-11-13 (branch worktree-agent-ae1376e089acdc726): DECODE ONLY, nothing ported, oracles unchanged - formats/hst_linker.md:
   mckernel's Link* parameters with record offsets (FUN_180075b48), the Waterline plan's defaults, the linker state, the order pipeline
   (clusters / FragOrderer / direction), the keep-down rule (XY gap < LinkMaxStayOnSurface + adjacency), the surface ramp length, the
   retract height rule and the vertical lead arcs (checked on the stored NCI). Stopped at: the adjacency graph, the connect path
   (FUN_1801d2bd0 / wander), the path height + ClearSurfaceBy's consumer, the lead gouge test FUN_18019a6a0, the helix first entry, and
   mccore's MCHSTKOTranslator (clearance / feed-plane rapids) - list of dumps to make in hst_linker.md 7. Raster / Spiral / Radial /
   FUN_18037dc90 / 2D Area Mill not started. Link baseline (tools/tests/link_stats.py): Waterline op 3 retracts ref 39 / ours 57,
   Raster PARALLELSTEEP op 5 ref 2 / ours 479.
   M1 second pass 2026-11-13 (branch worktree-agent-a0f9840255aff5e56): DECODE ONLY again, nothing ported, oracles unchanged -
   hst_linker.md 9: mccore's MCHSTKOTranslator adds no moves (every NCI rapid is a McHmm move of type 0; record / type map decoded); the
   retract polyline [end, (end, h), (start, h), start] (FUN_1801d62e0 / 1801d7210); LinkClearSurfaceBy enters the link height as the linker's
   layer offset (+0x1258 = ToolThicknessZ + ClearSurfaceBy + LinkMinThinningTolerance) added to the tool drop (FUN_1801cf500). Checked on op 3:
   the straight cutter drop + 25 is 30-70 below Mastercam's retract tops, so h is still NOT DECODED (tool assembly in the drop, or a non-straight
   connect). Raster op 5's links are stay-down loops of the connect FUN_1801d2bd0 (wander / smoothing NOT DECODED). Stopped at: the dumps listed
   in hst_linker.md 9.5 (LinPathRangeWorker FUN_180007050, the drop profile +0x208, FUN_1801d2110, the connect's layer arguments).
   M1 third pass 2026-11-13 (branch worktree-agent-a1c417d7c484c9a83): DECODE ONLY, nothing ported, oracles unchanged - hst_linker.md 10:
   the connect constructor's arguments from the disassembly (retract-height connect: mode 1, layer 1 for retract style 1, wander on; stay-down
   connect: layers 0 / 1, wander on, mode from the caller), the layer-1 drop profile (+0x2d0 = the cutter grown by ClearSurfaceBy +
   LinkMinThinningTolerance, default min(ClearSurfaceBy, 0.1); CToolDropPos with the side-profile pass), the TBB reduce (+0x30 = the highest
   dropped midpoint along the straight segment). Checked: stored Waterline retract tops = that inflated drop + ToolThicknessZ + 25.1 + exactly
   1.000 mm (37 links of SWARF_METRIC op 3 within 0.005, 17 of 18 of op 4 within 0.012); the 1.0 mm is NOT DECODED (candidates in hst_linker.md
   10.4), so (b) is not ported. Raster op 5's stay-down loop (a): the wander / FUN_1801cea60 / 1801dcc30 dumped, not read to the end; the
   connect mode for stay-down not traced. Next: hst_linker.md 10.6.
   M1 fourth pass 2026-11-13 (branch worktree-agent-a0949f106895e3a13): DECODE ONLY, nothing ported, oracles unchanged - hst_linker.md 11:
   the 1.0 mm is still NOT DECODED. Re-measured: a pure Z offset on the layer-1 node height (op 3 37/37 at 1.000 +- 0.009; op 4 17/18 at 1.000 +- 0.012
   once the profile's flat is R - Rc + XY - Z stock, its first link 0.67 = an inner maximum, likely the reduce's under-sampling). Decoded and
   ruled out: LinkerProtectThickness = LinkProtectThickness(MachiningPasses, ToolThicknessZ) = ToolThicknessZ here (built-in 1802a8120), so
   the protect model adds nothing; the linker's own tool LinkerToolThickness / LinkerToolCornerRadius (kind-7 defaults, 0.02 % narrower);
   ToolShaftRadius default (+ XY - Z stock); MinThinningTolerance / radial growth variants; end lifts; no other FP 1.0 in the height chain.
   Stay-down connect mode = the link kind (1 -> TBB reduce, 3 -> + surface-ramp extras). Next: hst_linker.md 11.3 (CToolDropPos +0x58 = 1
   side pass vs profile +0x90, the kind-7 toolbox in FUN_1802f2340, the reduce tolerances emitter +0x70 / +0x78), then the Raster wander.
   M1 fifth pass 2026-11-13 (branch worktree-agent-a8f7046d8bdac620d, hst_linker.md 12): FIRST PORT. (b) DECODED + PORTED for Raster: the
   stay-down link is the kind-3 surface-ramp connect (FUN_1801d2110): a cubic Bezier from the pass end to the next start with tangent handles
   SurfaceRampTangentFactor = MachStepover (Raster plan default FUN_1803adb40), subdivided by bisection in t (FUN_1801cd970 / FUN_1801cf230:
   SurfaceRampMaxDeviation 0.005 mm in XY, then StepMinHorizontalChange / StepMachTolerance from the plan's +0xcb8 block); 473 / 473 links of
   PARALLELSTEEP op 5 reproduced to 4.4e-7 in. gen_raster uses it when the XY gap < LinkMaxStayOnSurface and SurfaceRampStyle is 1; lifted /
   colliding links, SurfaceRampStyle 0 and retracts keep SAFE. PARALLELSTEEP op 5 retracts 479 -> 2 (ref 2), cut length 3154 -> 2553 (ref 2543),
   ours->ref p95 0.037 -> 0.034; RESTPASSES op 18 retracts 374 -> 2 (ref 2), length 1241 -> 985 (ref 978). (a) the Waterline 1.0 mm: still NOT
   DECODED (12.1: LinkWanderInitialOffset, the style-2 +1.0 gate, unit constants ruled out). Left: the Raster retract (style 2: LinkZClearance
   or path + 1.0 - its +0x30 drop is decoded, the leads / clearance moves are not ported), lifted links (FUN_1801d3a60 / 1801d4270 / 1801d3c20 /
   FUN_18019a310), the kind-1 straight connect with the wander, FragOrderer's order, then Waterline / Spiral / Radial.
   Checked vs master run rg_new5: fileop 205 / 205 identical; op_compare 54/635 vs master 47/635, the 7 new = the Raster scenes' point counts and
   posted NC (gen_raster, s4_check_trim(_stock) .txt / .nc, s4_pick_check / drive) - goldens re-blessed. NOT MERGED.
   M1 sixth pass 2026-11-13 (branch worktree-agent-aad7f1e8b6ac4cb3a, hst_linker.md 13): DECODE ONLY, nothing ported, code / oracles unchanged.
   Decoded: LinkRetractStyle 2 retracts go to LinkZClearance (all 138 stored style-2 links of 5 ops, Raster and Waterline); the lead arcs are
   linearised by mccore FUN_1809187f0 with n = ceil(sweep / acos((r - 0.45 cut tol) / r)) (checked on 4 ops); approach moves at the plunge rate,
   exit moves at the feed (measured); the lead test FUN_18019a6a0's arguments (layers 0, node base Z = centre Z - 1.1 R). Corpus: no Spiral /
   Radial op has stored NCI; no third style-1 Waterline op exists. Blockers: the lead rotation / fallback in FUN_18019e010 and its base Z
   FUN_18019ab50, FragOrderer FUN_1801b9d70, the lifted / kind-1 stay-down links. N13-21 (user, 2026-11-13): the lead test runs strictly on our
   own values exactly as the code does (no forced "tie = accepted"); an arc may come and go with rounding.
   M1 seventh pass 2026-11-13 (same branch, hst_linker.md 14): PORTED for Raster (LinkRetractStyle 2, clearance on + absolute): the retract link
   (XY gap >= LinkMaxStayOnSurface), the first approach and the final exit with the vertical leads (slope-following arcs, lead test FUN_18019a6a0
   strict on our values, mccore's segment count), LinkRampHeightOffset moves, LinkZClearance; blocked / undecided leads keep SAFE (the rotation /
   straight fallback of FUN_18019e010 is NOT DECODED). PARALLELSTEEP 5 / RESTPASSES 18: final exit ported, first approach SAFE (its flat-start tie
   comes out "blocked" on our values); no corpus op has a ported inter-pass retract (op 19's passes are not ported). FragOrderer: Raster's
   LinkSimpleOrder = (0x16c0 == 0) is false on the corpus ops, the graph order is NOT DECODED; FUN_1801b9d70 (nearest by squared 3D distance) decoded.
   M1 eighth pass 2026-11-13 (same branch, hst_linker.md 14.5): DECODE ONLY. Raster passes carry no adjacency edges (the grid plan writes only
   (pass, -1) / (-1, pass); real edges come from EvaAxiallyOffsetPassesPlan's FUN_18031f660); the next-pass chain FUN_1801b90d0 -> FUN_1801bfbd0 /
   FUN_1801c0320 -> FUN_1801b9820 (first pass: nearest to the start point, then the last candidate ending within LinkMaxStayOnSurface of its start;
   later: nearest start to the previous end) decoded. Left before porting the order: FUN_1801bff00, FUN_1801bf440, Raster's clusters, the +0x1107
   stack, LinkStartX / Y, the zigzag direction pass FUN_1803a1ec0 without edges. Lead fallback / FUN_1801cea60: not reached (budget).
   M1 tenth pass 2026-11-13 (branch worktree-agent-ab740920dbea41a1b, hst_linker.md 16): mchmm.dll RUNS under tools/peloader (--hmm: mchmm +
   tbb + the real VC120 runtime / mfc120u, cooperative threads; no licence code in mchmm, none touched). The whole engine runs our macros
   (CreatePlan statements as mckernel's CMacroWriter writes them) and returns passes and linked toolpaths through the CMCHstExtractTag messages.
   tools/hmm_oracle.py + MCAM_HMM_DUMP (gen_raster) run it on the port's mesh and parameters; with the port's 18 parameters the DLL does not yet
   reproduce PARALLELSTEEP op 5 (retracts 597 vs 2): next = write the full Raster / linking macro as mckernel does (FUN_180071314 /
   FUN_180075b48), then use the DLL for 15.5 (order, blocked leads, Waterline exit). Measured with it: Raster direction groups = raster lines
   (every second line reversed, passes of the line together); the first pass depends on LinkStartX / Y but is not the plain nearest start.
   Port unchanged.
   M1 eleventh pass 2026-11-13 (branch worktree-agent-a38204f05adf8e30c, hst_linker.md 17): mckernel's macro writer for the DLL oracle
   (tools/hmm_macro.py: FUN_18007d7c8 / FUN_180071314 / FUN_180075b48 on the op record; K -> record map from mccore FUN_1809232b0 / FUN_180923f60 /
   FUN_180923d30; LinkStartX / Y = -9999 without a start point, mcmsurf FUN_1800199d0 - DECODED; containment as Create2DBoundary). The DLL
   REPRODUCES PARALLELSTEEP op 5 (stored vertices within 0.0044 in of the DLL path, retracts 2 / 2) and RESTPASSES op 18 (within 0.0019);
   Waterline TUTORIAL 2 SWARF op 4 close (retracts 42 / 42, p95 0.013 in); SWARF_METRIC op 3 NOT reproduced (loops 0.3 mm out, lowest 4 levels
   full loops, retracts 2 vs 39: input mesh / containment suspected). Port vs DLL: op 5 links agree except the first approach (the port's pass
   starts 0.013 farther out and 0.0003 below the floor, so its strict lead test ties - a passes-plan difference); op 18's last line in another
   order / direction. Not written: tool body (Cnc::Tool +0x98), rest material (op 19). Next: hst_linker.md 17.5. Port code unchanged.
   M1 twelfth pass 2026-11-13 (branch worktree-agent-a97d7ce5e70b70a5f, hst_linker.md 18): the DLL's passes feed the port's linker
   (hmm_oracle.py --passes, MCAM_HMM_PASSES, tools/tests/pass_cmp.py / link_cmp.py). PORTED for Raster: lines on the ConstraintBoundaries' range
   (the Bounding Box plan's box without a containment: RESTPASSES 18's 0.005 in shift and its extra line), pass ends bisected to the tight Z
   window (FUN_180361bd0 second loop: PARALLELSTEEP 5's first pass 0.013 out / 0.0003 low), the direction pass FUN_1803a2750 on the line key,
   LinkRFMinPassLength. Port passes = DLL passes (478 / 372, ends within 0.00008 in); the port's linker on the DLL's passes = the DLL's links
   (477 / 371 stay-down links + exit) except the first approach (strict lead tie by 2 ulps, N13-21). Op 18 port vs NCI p95 0.0070 -> 0.0009,
   op 5 ours->ref max 0.015 -> 0.004. Pass order PORTED: FUN_1801b9820 (first pass: start point + LinkMaxStayOnSurface walk; then the
   nearest start) over the passes FUN_1801bf440 lets through, the prerequisites MEASURED with the DLL (the overlapping passes of the previous
   raster line; the +0x340 writer and the overlap margin NOT DECODED) - 5 synthetic DLL orders + ops 5 / 18 reproduced. Waterline op 3: the DLL macro now carries the check plans (0x141f,
   mk l.93590); remaining DLL-vs-NCI difference = level Z pushes on our mesh + check method 0 in the record. Next: hst_linker.md 18.7.
   M1 thirteenth pass 2026-11-14 (branch worktree-agent-ac5d0720f4db84798, hst_linker.md 19): HARD-RULE FIX: the pass-order prerequisites
   are DECODED and ported (the measured "previous line, closed intervals" rule and its guessed margin are gone): the grid plan's virtual +0x20
   FUN_180013ab0 -> FUN_1802ed2c0 joins consecutive raster lines (edge i -> i-1); FUN_1801ba430 / FUN_1801ba970 (LinkHeadNorthwards true ->
   FUN_180184200) + FUN_1801c98a0 give each pass the overlapping passes of the previous line holding passes; the overlap test FUN_1801c2300 /
   FUN_18027a8d0 (XY, ends of the pass with fewer points, alternating nearest points) at LinkORAdjacentLevelOverlap = 1.5 x MachStepover.
   Checked: 5 / 5 synthetic DLL orders (the old rule 1 / 5), ops 5 / 18 order equal. N13-27 done: the Raster linker runs in mm. NEW finding:
   for Raster (no horizontal leads) Mastercam does not run FUN_18019e010 / the lead test FUN_18019a6a0 at all (traced: 0 calls); the approach /
   exit / retract leads come from the connect path FUN_1801db250 / FUN_1801dab60, whose collision steps are NOT DECODED - per user decision
   N13-29 every Raster lead falls back to SAFE until they are decoded (a drop guard briefly on the branch was removed). Ops 5 / 18: first
   approach / exit SAFE again (port vs NCI max 0.0750). The connect path's collision engine is traced and mapped
   (hst_linker.md 19.6: FUN_1801cece0 / FUN_1801ce270 / FUN_1801cf7b0 ...), NOT DECODED yet - next step. New tool: peloader --hmm HMM_TRACE (call tracer). Open: 19.5.
   M1 fourteenth pass 2026-11-14 (branch worktree-agent-aa1d21ab8b233e49a, hst_linker.md 20): N13-29 step 4 - the Raster lead connect's collision
   handling DECODED + ported (c3_lc_*): FUN_1801d7450's top drop, FUN_1801cece0's arc refinement (FUN_1801ce270 -> FUN_180252d90 step criteria +
   FUN_180252a70 from the disassembly, the 90 deg rule, FUN_1801cc840 splits at FUN_180060d70 midpoints, each dropped by FUN_1801cf7b0), the merge
   FUN_1801e0ee0 / FUN_1801cfda0 and FUN_1801d9330. = DLL node by node on ops 5 / 18 (62 / 62 calls each, 1e-13 mm). The first approach and the
   final exit leave SAFE when no node rises (N13-29's condition met for them); a rise (FUN_1801cc840's lifted branch, FUN_1801d7450's node removal,
   FUN_1801d87b0 / 1801d76a0), a retract between passes (FUN_1801a1d70, not traced) and stock to leave (the linker's tool profile) keep SAFE.
   Ops 5 / 18 vs NCI max 0.1086 / 0.1216 -> 0.0078 / 0.0063; link_cmp 479 / 373 equal (0.00015); stay-down 477 / 371 unchanged. Open: 20.4
   (the rise branches, the stay-down guard -> the same engine, retract leads). HMM_TRACE :l / :r / :R.
   M1 fourteenth pass 2026-11-14 (branch worktree-agent-a819e97273f4ddcb9, hst_linker.md 21): WATERLINE. DLL vs stored NCI: SWARF op 4
   p95 0.013 / 0.014, retracts 42 / 42; MOLD BOTTLE op 4 p95 0.013 / 0.024, retracts 71 / 71; SWARF_METRIC op 3: the level push is DECODED -
   CZInflexions takes every vertex / near-flat edge height of the mesh (FUN_1804a2270 -> FUN_1804a2040 / FUN_1804a20b0), our tessellation
   has them in the windows (the port left them out; N13-30: now applied); with the snap off (hmm_macro HMM_NO_INFLEXIONS, testing) the DLL's
   levels = the stored ones (p50 0.049 -> 0.0036). The Waterline pass order DECODED (region graph FUN_180400db0 / FUN_1803fe090 probe
   containment, FragOrderer lists at 2.2 x ToolShaftRadius, next pass, FUN_1801b9490 prerequisite resolution, closed-pass entry with the
   surface-ramp trim) and checked with the DLL (model 65 / 65 op 4, 98 / 98 MOLD BOTTLE) - PORTED (wl_link; ops without checks, LinkByZLevel
   false, direction style 0). Rapid XY op 4 81.5 -> 63.9 (ref 51.2), MOLD BOTTLE 204 -> 105 (ref 84). Links still SAFE. Open: 21.5.
   M1 fifteenth pass 2026-11-14 (same branch, hst_linker.md 22): N13-30 applied (Waterline levels with FUN_1804a2270's edges / vertices: the
   port's levels = the DLL's on our mesh, mean 0.0050 / 0.0004 / 0.0001 on ops 3 / 4 / MOLD BOTTLE; seg p50 vs NCI 0.0047 -> 0.059 / 0.0005 ->
   0.0025 / 0.0004 -> 0.0039 until the tessellation task). MCAM_HMM_PASSES + MCAM_HMM_WLGRAPH: the port's linker on the DLL's input orders
   65 / 65 and 98 / 98 as the DLL. Open: hst_linker.md 22.3 (link_cmp for Waterline, the passes-plan splits, the links).
   M1 fifteenth pass 2026-11-14 (branch worktree-agent-a148b2c2960cf643b, hst_linker.md 23): the Raster stay-down links run the DLL's connect
   engine (FUN_1801cf230 = FUN_1801ce270 on nodes + curve points, FUN_1801cd970's drop of each new node, kind 1 = the mode-1 connect, lifted nodes
   kept up to SurfaceRampMaxVerticalChange; our chord guard removed): ops 5 / 18 22900 / 11130 calls = mchmm.dll, toolpaths unchanged; the retract
   between passes (FUN_1801a1d70 -> FUN_1801d69f0: exit / approach lead connects + FUN_1801990c0's height) PORTED (our 1 mm guard removed); the
   linker's tool with stock (LinkerToolThickness, FUN_1802f5270) measured + ported, also the narrowed stockless profile and the linker's own drop;
   synthetic cases shared with the DLL (MCAM_MESH_STL / MCAM_TC): valley 3572 / 3572 stay-down calls, 366 / 366 lead, 344 / 344 height calls,
   80 / 84 links equal (4 within 0.0001). Check surfaces: the protect model FUN_1803a46d0 is NOT PORTED -> every link SAFE. Open (23.7): the lead
   rise branches FUN_1801d8240 / 1801d7b00 before the decoded fallback FUN_1801d8630 (wall case traced), the stay-down rise retry FUN_18019a310,
   the kind-1 wander FUN_1801dde40, the protect drop.
   M1 sixteenth pass 2026-11-14 (branch worktree-agent-ade6ca1381ef88939, hst_linker.md 24): the check surfaces' protect drop FUN_1803a46d0
   PORTED (linker +0x7c0 = the 0x141f plan's check model, LinkerProtectThickness = OverThickness = the check stock, the protect profile = the
   linker's tool grown by P - ToolThicknessZ, FUN_1803a3f50 / 1803a4130): ops with checks no longer keep every Raster link SAFE; synthetic
   valley + check strip (MCAM_MESH_STL + new MCAM_CHK_STL): 176 / 176 stay-down links call by call = mchmm.dll (also with check stock / Z stock),
   flat + strip: FUN_1803a46d0 4591 / 4591, every link equal. The stay-down rise branch of FUN_180199220: the pass-extension tries FUN_18019a310,
   the mode-1 retry and the hand-off to the retract PORTED (2361 / 2361 calls; 31 links retried straight, 22 retracts as the DLL); kept SAFE: both
   extensions taken (the extension loop's connect / moves NOT DECODED, the 80 deg valley's 4 links), a split retry. 3 Raster check scenes re-blessed,
   fileop 0 / 205. Open (24.4): the lead attempts FUN_1801d8240 / 1801d7b00 before the vertical fallback (every blocked lead of the check cases),
   the extension loop, the kind-1 wander FUN_1801dde40.
   M1 seventeenth pass 2026-11-14 (branch worktree-agent-a612a1432f1dc328a, hst_linker.md 25): the stay-down extension loop of FUN_180199220
   (both pass extensions taken) PORTED: the new connect between the extension ends on the extension frags' tangents, repeated while it rises, the
   extension moves + connect emitted, else retry / retract; = mchmm.dll call by call on 9 synthetic valleys (v80 2432 / 2432 ... 89 deg 8532 /
   8532; 12 links emitted with their extensions on hl / hm / hn, every link equal). The lead attempts before the vertical fallback TRACED (23.2:
   FUN_1801a1d70 calls FUN_1801d69f0 twice; FindBetterArc FUN_1801d8240 fails, FUN_1801d7b00 stores the trim, LinkMaxAllowedTrimming / pass length
   decide the second call's FUN_1801d8630 vertical leads) and decompiled (x11), NOT PORTED: they need the arc fitting FUN_180171b50 + helpers and
   FUN_1801dbf80 (the c45 family's 26 / 29 / 25 retracts stay SAFE). The wander FUN_1801dde40 decompiled, no case (23.3). Regression vs a fresh
   master build: fileop 0 / 205; op_compare 7 Raster files changed (the flat-loft scenes' edge links now extended, 419 / 419 calls = DLL on the
   scene's mesh) and re-blessed, then 47 / 636 = master; checktrim ok. Open: 23.5.
   M1 seventeenth pass 2026-11-14 (branch worktree-agent-a19e9e70bbe455091, hst_linker.md 26): WATERLINE SURFACE RAMP DECODED + PORTED
   (wl_ramp_link): FUN_1801c3dd0's pieces (P's extension, N's ramp piece), the connect curve FUN_1801dd430 (the pieces blended with LinkSurfaceRamp-
   Smooth's smoothstep), the Raster reduce on it (SurfaceRampMaxDeviation 0.0005 mm) and the closed-closed wander hull FUN_1801dde40 / 1801de1f0 /
   1801e0d70. SWARF op 4 on the DLL's passes: 7 ramps emitted = mchmm.dll node by node (1e-5 mm); 14 keep SAFE (a lifted node: the node wander
   FUN_1801d4990, NOT PORTED), 1 (open -> closed branch, NOT PORTED). Own passes: retracts op 4 71 -> 53 (ref 42), MOLD BOTTLE 118 -> 105 (ref 71).
   The 40 retracts (FUN_1801a1d70 with horizontal leads: FUN_1801a1240's side from the toolpath grid, the 10 deg helix lead-in, the lead retries)
   are mapped, NOT DECODED: SAFE. Passes-plan difference (weave contact word): not started. Open: hst_linker.md 26.4.
   M1 eighteenth pass 2026-11-14 (branch worktree-agent-a394c48013b4bcc61, hst_linker.md 28): EVERY WATERLINE SURFACE RAMP = THE DLL.
   PORTED: the node wander FUN_1801d4990 / 1801d4840 (c3_sd_wander; connect +0x80 = the emitter box's min Z = the passes' lowest Z, traced)
   and the mode-3 post-checks FUN_1801d3a60 / 1801d4270 / 1801d3c20 / 1801d39e0 (c3_sd_wcheck), the open -> closed ramp (FUN_18027b580: the open
   pass's closed toolpath item). On the DLL's passes: SWARF op 4 22 / 22 ramps node for node (was 7), MOLD BOTTLE 27 / 27 closed -> closed (+ the
   first, whose test item is 1e-4 mm off). Own passes: ramps op 4 21 (0 SAFE), MOLD BOTTLE 21 (0 SAFE); retracts op 4 53 -> 50 (ref 42),
   MOLD BOTTLE 105 -> 97 (ref 71). Still SAFE: the retracts with leads (FUN_1801a1240's side needs the passes plan's toolpath grid data GridC
   0x1e / 0x1f - not in the port), approach / exit, style 1's +1.0, the passes-plan difference. Open: hst_linker.md 28.6.
   M1 twenty-first pass 2026-11-14 (branch worktree-agent-a9c0ae11b074b90d4, hst_linker.md 34): THE BLOCKED WATERLINE LEADS PORTED
   (wl_retract = FUN_18019e010's rounds, read from the disassembly + HMM_TRACE: the out / in checks' blocked results with the step-0 retry, the
   rotation of the lead-out tangent point (1/6 of the angle, 6 rounds), the ramp lead-in FUN_180176760 along the next pass's item, the lead-out
   fallback FUN_18019d5d0 -> FUN_1801dab60's vertical lead + offset). DLL passes: SWARF op 4 links = DLL 37 -> 49 / 57 (retracts emitted 14 ->
   27, every comparable one = the DLL), MOLD BOTTLE 47 -> 69 / 90 (retracts 5 / 8 / 21 and the final exit included); ramps unchanged (22 / 22, 27 / 28). Own passes
   vs NCI: op 4 ref->ours p95 0.0138 -> 0.0110 (max 0.50 -> 0.17), MOLD BOTTLE 0.0239 -> 0.0132 (max 0.50 -> 0.21); ours->ref up (the offset
   line the NCI drops, the extra passes). DECODED: the parent map FUN_1801af3d0 reads = FUN_180182e20's CFragAdjacency map (direct edges with
   toolpaths, = wl_vtop). Also merged M1s (Raster) - its synthetic cases byte-identical. Open: hst_linker.md 34.4 (FUN_18019db50,
   nonzero retry steps, the NCI's offset line, op 3's +1.0).
   STOPPED (session wound down) after merging master c59ce7c: build clean, DLL-pass checks and the Raster synthetic cases re-run equal; the
   regress3 run of the merged tree was not completed (the pre-merge run of 159de30 = master rg_new17 + gen_waterline). Op 3's +1.0 and the
   NCI exit offset line not started (hst_linker.md 34.4).
   M1 twentieth pass 2026-11-14 (branch worktree-agent-a7ddf1635849485e0, hst_linker.md 30): THE WATERLINE RETRACT WITH HORIZONTAL LEADS PORTED
   for the clean path (viewer/cam3d_finish.c wl_retract): FUN_180176540's side / centre on the region loops, FUN_18019e010's helix top / start,
   tangent point, the checks FUN_18019bba0 / FUN_18019c7c0 / FUN_1801d3530 (read from the disassembly with block-coverage traces, HMM_TRACE :n),
   the vertical leads + FUN_18019a6a0, the writers. On the DLL's passes every clean DLL link equals the DLL (SWARF op 4: approach + 14 retracts
   15 / 15; MOLD BOTTLE op 4: approach + 18 retracts 19 / 19, link_cmp <= 0.0005 in), the blocked ones keep SAFE. Own passes vs NCI: op 4
   ref->ours p95 0.103 -> 0.014 in, plunges at feed 49 -> 69 (ref 69); MOLD BOTTLE ref->ours p95 0.118 -> 0.024; ours->ref p95 0.004 -> 0.012
   (leads on the port's extra upper-level passes, 22.2c). Left (30.4): the blocked lead-out rotation + fallback FUN_18019d5d0 (retracts 16-40,
   exit), the lead-in retries / FUN_180176760 (retract 15), local_fe1 with n = 0, the NCI's missing exit offset line, op 3's +1.0.
   M1 nineteenth pass 2026-11-14 (branch worktree-agent-a2083b8a0dffed7d6, hst_linker.md 29): DECODE ONLY (harness: HMM_TRACE `:g`), the port
   and the oracles unchanged, the Waterline retracts still SAFE. DECODED: FUN_1801a1240 returns 1 for Waterline but its FUN_180176540 (Ghidra
   lost the arguments) writes the lead circle's centre and side: left normal first, kept when MeasureInterior2D(C) >= R - 0.012 inside the
   ToolBoxSet of the toolpath's GridC 0x1e = the region's full (unfiltered, arc-fitted) Waterline loop at that level (traced: centres = the
   DLL's arc centres); the helix top (max(z + RampHeightOffset, FUN_1801af3d0 = the parent level's Z, or RampHeightOffset + plan +0x1240 + z),
   capped by LinkZClearance +0x1e8), the helix start FUN_18019afc0, the tangent point FUN_18019b180, the arc / helix writers FUN_18019b590 /
   FUN_18011a350. Op 4's links classified: approach + retracts 1-14 = the clean path, retract 15 mixed, 16-40 + exit = blocked lead-out
   (FUN_18019d5d0 / FUN_180176760, not read). Style 1's +1.0: mckernel's linking block = hmm_macro's (no missing input); the two-macro form
   spins in the harness; stock written into the linking plan changes nothing - still open. Item 4 (passes-plan difference) moved to another
   agent (N13-34). Next: hst_linker.md 29.4.
   M1 eighteenth pass 2026-11-14 (branch worktree-agent-aec0e44b919baf8b9, hst_linker.md 28): the retract leads' attempts PORTED (viewer/
   cam3d_hstlink.c: FUN_1801dbf80's pass nodes, FindBetterArc FUN_1801d8240 with FUN_180171b50 / 180172020 / 1801725b0 / 180172950 and the
   FUN_1801d8b30 check, FUN_1801d7b00, the trim fit test and second FUN_1801d69f0 call of FUN_1801a1d70, the vertical lead FUN_1801d8630): c45
   400 / 400 arc fits = mchmm.dll, its 26 lead-blocked retracts now equal the DLL (c45s / c45z likewise). The wander FUN_1801dde40 PORTED for
   mode-1 connect paths (kind-1 links, the mode-1 retry, the extension loop) with FUN_180007eb0's 0x80 marks / FUN_1801d0240: ridge cases
   w1 / w2 / w3 every link = DLL. Regression (regress3 vs master rg_new16): all suites = master except op +4 s4_check_trim files (vertical leads + wander, re-blessed, 128 / 136 fits = DLL on the scene mesh), fileop 0 / 205, 3D oracles identical. Not ported (SAFE): the pass trimming of a fitting lead (FUN_1801a44a0 / 1801a47b0), LinkTrimmingStyle 2, the
   rising first approach / final exit, the wander's arc branch. Open: 28.4.
   M1 twentieth pass 2026-11-14 (branch worktree-agent-a054bf162af18f8d9, hst_linker.md 33): RASTER. PORTED, call for call = mchmm.dll on the
   synthetic cases: (1) the first approach / final exit leads that rise (FUN_180194140 / FUN_180197b80: attempts, fit test, second call,
   FUN_1801d8630), and an arc refinement that rises takes the same FUN_1801d76a0 path (FUN_1801cc840's rise -> FUN_1801d9330 = 1; in
   FindBetterArc a bad fit); (2) the pass trimming of a fitting trim (FUN_1801a44a0 / FUN_1801a47b0 -> FUN_180170f00 / FUN_1801713f0, the fitted
   arc [T', C', Q] or FUN_1801d7b00's Q) for retracts, first approach and final exit; (3) LinkTrimmingStyle 2 (FUN_1801db570 / 1801daf90 with
   param_4: FUN_1801d7b00 only). Checked: s4_check_trim (DLL passes) 136 / 136 fits, 17 / 17 vertical leads; e1 465 / 465 fits, 4 / 4 trims; e2 250 /
   250, 50 / 50 trimming arcs exact; e3 277 / 277, 56 / 56 (first approach trimmed); s4 at 10 mm 85 / 85, 17 / 17 (final exit, one-node leads);
   e4 / e5 (style 2) 70 / 70, 64 / 64 and 72 / 72, 14 / 14, 50 / 50 vertical leads, e5 180 / 180 links equal. Other synthetic cases unchanged.
   Regression (regress3 of 8604280 = this branch after merging master 4249f6a, against the orchestrator's master run rg_new17): wf 1 / 524, srf 0 / 37, chain 0 / 63, solid 2 / 83, cad 0 failed, misc 5 / 90, stockplanes 16 / 125, op 47 / 637 - every DIFF list = master's; the normalised op outputs = master's except the 4 s4_check_trim .txt / .nc files of the M1r branch (its re-blessed goldens, unchanged here: their own passes have no rising first approach / final exit and no fitting trim at 1 mm); fileop 0 / 205; unit tests = master; 3D oracles identical; checktrim_test all ok (stops 35 / 65, 34 / 66); PARALLELSTEEP op 5 / RESTPASSES op 18 byte-identical to M1r. No golden re-blessed.
   Not done: (4) the wander's arc branch FUN_1801de3a0 - no Raster path reaches it (the mode-1 connects that wander hold line nodes only; the
   lead connects run without the wander flag): Waterline's mode-3 / arc paths, left to the Waterline linker work. Open: hst_linker.md 33.6
   (FUN_1802810a0's +0x30 / +0x38 array, the closed-pass count, the neighbour frag, arc nodes in the walk).
   M1 ninth pass 2026-11-13 (branch worktree-agent-a955d3fd54b685b7a, hst_linker.md 15): DECODE ONLY, code / oracles unchanged. Raster = plan
   kind 1: its direction pass is FUN_1803a2750 (groups of consecutive passes with equal frag +0x70, odd groups reversed with the group order
   reversed), not FUN_1803a1ec0; one cluster (ClusterEnablePreOrder false); with no graph edges the group (FUN_1801bff00) is empty and the
   filter (FUN_1801bf440 -> FUN_1801be020) never blocks, so the order is the nearest-start chain of FUN_1801b9820 over all passes, passes under
   LinkRFMinPassLength 0.02 mm dropped (FUN_1801c48d0). Not ported: frag +0x70 of a Raster pass, the start point object (K + 0x10), the entity
   key order are NOT DECODED. Blocked leads: FUN_18019e010's retry / rotation are no-ops for Raster (no horizontal lead) and a blocked lead
   goes to FUN_18019db50 / FUN_18019d5d0 (a lifted connect seeded from the pass, FUN_1801dbf80 / 1801db570 / 1801db820 decoded); its
   FUN_1801cece0 / 1801e0ee0 / 1801d76a0 / curl branch and FUN_1801ce270 (also needed by the node removal FUN_1801cea60, otherwise decoded)
   M1 2026-12-10 (branch hst-linker3d; formats/hst_linker.md 37 / 38).
   - Spiral / Radial decode: their linking plans are Raster's. Spiral's SurfaceRampMaxVerticalChange defaults to 1e6, and the Radial graph is a
     ring (FUN_180381760).
   - viewer/hmm_linker.c / .h: the shared linker code, moved without change.
   - grid_link: gen_raster's linker, now shared; Raster output byte-identical on PARALLELSTEEP 5 and RESTPASSES 18 / 19.
   - **Radial ported on grid_link with the ring edge: UNVERIFIED, no DLL / NCI check.** No stored Radial op exists, and mchmm.dll's Radial /
     Spiral passes plans fail in the peloader harness: ConstraintBoundaries is empty at evaluation, hst_linker.md 37.2.
   - Left: the harness error (37.2); Spiral, which stays SAFE until its pass joining FUN_18037dc90 is decoded; the Radial passes' end refinement
     (Raster's raster_bisect; the grid plans share the evaluator). Then the Raster / Waterline open items (hst_linker.md 34.4).
   are NOT DECODED, so blocked leads keep SAFE. Waterline exit offset move: not the retract style (FUN_1801dab60), still open.
2. M2 Dynamic Mill guided planner FUN_1800f1080 (484 functions / 39.9k lines with shared kernels; call-tree map in mcce_port_plan.md
   9 "M2 stage 1"): every stage is ported (MCCE_CTOURGUIDE=0 MCCE_GUIDED=1; the default D-3 branch never calls it, in the DLL
   either). 2026-11-13 (branch worktree-agent-a2db03d796f74efe5, stage 2): FUN_18012f2b0, FUN_1801270e0, FUN_1800a9490,
   FUN_180146c10 ported; outputs byte-identical. 2026-11-13 M3 (branch worktree-agent-ae8225a36b873ef64, mcce_port_plan.md 9
   "M3"): the region boolean FUN_180153b30 / FUN_18015b2e0 / SoPockUnionAr / core FUN_180162010 ported, 262/262 unit cases
   DLL-identical (tools/tests/sobool_oracle.sh), wired into the planner (gp oracle: cuts 0 -> 78 equal + 20 box-only,
   traps 100/101, channel 96, search / post / rotate_back 101/101). Evidence (call counters, peloader MCCE_COUNT): P+0x261
   is the registry's bUseCtourGuide (not in the op; default 0, absent in the user's hive), so mcce.dll's own default routes
   every link of ops 3 / 10 / 32 / 36 / 42 / v12 22 / v9 51 through FUN_1800f1080 (M2 stage 1's "never calls" was about our
   D-3 default only, corrected). Planner path vs the X9 NCIs: 0.202 / 0.705 (default ctour-guide 0.111 / 0.643).
   2026-11-13 M2 links (branch worktree-agent-ad10432c899f82051, mcce_port_plan.md 9 "M2 links"): isect() = FUN_180134270 (DLL-exact),
   the link smoothing's MCCECalcContourOffset (FUN_180048840, flags 0x101) = the mcce_ctour.c port, its two SoPockUnionAr paths ported:
   ct link oracle 108 -> 142/146 (left: 4 both-fail calls, stale box only), new coffct_oracle.sh 43063/43063 passes exact, coff oracle
   syn 18000/18000; planner channel equal on same input. NCI 0.111 / 0.643 unchanged (8 ops slightly better, none worse).
   2026-11-13 N13-17: the target stays the contour guide (D-3); the guided planner stays behind MCCE_GUIDED.
   MERGED 8479656 (rg_new5 vs rg_new6: only the Dynamic ops with routed links change; 37 ops p95 median 0.111 -> 0.110, worst 0.643;
   14 Dynamic / Dynamic Contour / Peel op scenes re-blessed b8072b0). M4 cleanups merged with it.
   LEFT: the NCI gap is upstream - the link region sets S1/S3/S4 need MCCECalcOffset (FUN_1800d48b0 frame ring, FUN_180152cb0 for
   several outer-derived rings); planner gp.23 of buckle-v10 10 (cut circles' entity boxes before the 1e-4 shrink, FUN_1800e9c60).
   2026-11-13 M2 offset (branch worktree-agent-a8fe68dcaeede06c4, mcce_port_plan.md 9 "M2 offset"): MCCECalcOffset ported DLL-exact
   (viewer/mcce_offset.inc: nest groups, frame ring FUN_1800d48b0, FUN_1800d3d30 + FUN_180152cb0 / FUN_18015b1c0, tail FUN_1800d3b60, all
   FUN_1800da1c0 flag bits); unit oracle tools/tests/off_oracle.sh (peloader --off, MCCE_OFFDUMP from --dyn) 1411 / 1411 identical (200
   synthetic, 1211 of the DLL's own calls at 21 sites); S1 / S3 / S4 through it by default (MCCE_DLLOFF=0 old), FUN_180050410 corner skip on
   S1 ported. Dynamic NCI 37 ops: median 0.110 -> 0.075 (gap in the distribution), worst 0.643 =; 9 better / 11 worse / 17 same (question
   under "Waiting on the user"); mcce.dll on our input: v12 10 / 17 / 23 records agree to 443 / 262 / 540 (was 0); ct link oracle 141 / 146
   (4 stale-box + v8 42 call 21: smoothing pass choice); fileop 205: only the 37 Dynamic ops change.
   LEFT: v8 42 call 21 (FUN_18004a070 distance choice); v12 10 after record 443; the other region sets (tool-centre region, region
   builder, local window sets) still Clipper / own offset - their MCCECalcOffset calls are already identical in the unit set; C+0x340 by
   Clipper; planner gp.23 of buckle-v10 10 (cut circles' entity boxes before the 1e-4 shrink, FUN_1800e9c60) not started.
   2026-11-13 M2 sets (branch worktree-agent-a036f5997a1cd06b5, mcce_port_plan.md 9 "M2 sets"): DONE v8 42 call 21 (it was not the
   distance choice: FUN_180113300's verdict, mcce_dyn's PtInSh now the DLL-exact mcce_ctour.c one); DONE v12 10 record 443's broken path
   (FUN_18001c510 makes a zero-length trial the walked candidate-path piece); region builder A1 / A2 / material / bull / sliver filter and
   C+0x3c0 / 0x3e8 through the DLL offset + boolean (MCCE_DLLRG default 6). Dynamic NCI median 0.075 -> 0.072, worst 0.643 =, 14 better /
   0 worse; ct link oracle 144 / 145 (1 stale box), coffct 15130 exact, off 1383 / 1383, sobool 60 / 60; fileop 205: only Dynamic ops.
   Opt-in: the tool-centre region (MCCE_DLLRG=7: DLL-identical initial material, but 20 ops worse) and the window sets (MCCE_DLLWIN=1:
   worst 0.643 -> 0.436, median 0.072 -> 0.084; question below). The N13-18 "worse" ops vs mcce.dll on the same input: v12 23 / v11 1 /
   v10 1 port = DLL; v9 46 0.164 vs DLL 0.163; v11 / v12 10 0.324 vs DLL 0.277 (needs the tool-centre region).
   LEFT: the window target list (FUN_180066ad0; v12 17 commit 555 with DLLWIN), the re-entry target after a state-2 air exit (v12 10 record
   1460 / v6 32 record 500 with DLLRG=7), the material subtraction's entity splits (FUN_180037790), the measure-flag 0x20 accumulation
   (FUN_180030de0; flags only), S2 with C+0x340, planner gp.23.
   2026-11-13 M2 window targets (branch worktree-agent-ae0659c76810ed991, mcce_port_plan.md 9 "M2 window targets"): DONE the window target
   list (v12 17 commit 555): the DLL's target came from FUN_180059ca0's path target, whose Q (FUN_18005a8a0 MCCECalcContourOffset 0x100) was
   our own polyline offset; now the DLL-exact mcce_ctour.c port (CVe overload, open P kept open). Op 17 with DLLWIN: every commit = DLL,
   0.396 -> 0.071. DONE (by the same fix) the re-entry target after the state-2 air exit with bit 1: with DLLWIN + DLLRG=7 v6 32 is
   commit-for-commit the DLL's, v12 10 now first differs at commit 6538. Default: 37 ops byte-identical. MCCE_DLLWIN=1: 0.071 / 0.436
   (was 0.084 / 0.436; 11 better / 0 worse). MCCE_DLLWIN=1 MCCE_DLLRG=7: 0.062 / 0.435 (ok 2), vs default 21 better / 3 worse (v8 / v9 42
   0.242 -> 0.435 = mcce.dll's own result on that input; NAKTO 2 0.351 -> 0.354, DLL 0.390); mcce.dll on the same input: 27 / 37 ops every
   commit equal, p95 equal on 29, median / worst 0.062 / 0.435 both (question under "Waiting on the user"). New traces: MCCE_TRACE_WIN
   (WT / GT target lists, port + peloader), MCCE_TCDBG.
   Also: MCCE_DLLRG bit 8 = the start regions M / AIR (FUN_18008f4a0 / FUN_180090fa0 / FUN_180090ae0) through the DLL ports: with
   MCCE_DLLRG=15 MCCE_DLLS2=1 v12 10's region-builder offset inputs equal the DLL's byte for byte; DLLWIN + DLLRG=15 + DLLS2 0.062 / 0.435,
   v11 / v12 10 0.260 (DLL 0.277). Unit oracles: off 202 / 202, sobool 60 / 60, coffct 15130 / 15130, ct link 144 / 145; fileop 205: only
   the 37 Dynamic ops differ from master.
   2026-11-13 N13-24: window sets (MCCE_DLLWIN) and the tool-centre region (MCCE_DLLRG=7) ON by default (MCCE_DLLWIN=0 / MCCE_DLLRG=6 =
   the old behaviour); default now 0.062 / 0.435 (ok 2); fileop 205: only the 37 Dynamic ops change vs master f57f39e (rg_new8).
   2026-11-13 M2 bit-exact (mcce_port_plan.md 9 "M2 bit-exact"): the measure's area sum = FUN_180126ac0 (step drift at commit 1 1.5e-12 ->
   7e-15); NAKTO 2's entry = bit 8 (region order) + MCCE_DLLENT (FUN_18007ca70 DLL offset) + MCCE_MEDAX: records = DLL to 17114.
   2026-11-13 N13-25: MCCE_MEDAX, MCCE_DLLENT, MCCE_DLLRG=15 and MCCE_DLLS2 on by default (=0 / MCCE_DLLRG=7 = the N13-24 behaviour).
   2026-11-14 DONE: CalcMedAx P-P bisector end-normal sign fixed (mcce_engines.md 6.15.1): with MCCE_MEDAX on, OptiRough TUTORIAL 7
   op 5 had failed "nothing to cut" since c8fbf89 (centre outside the region); port = mcce.dll's MAE list on that region. The 3D
   oracles were not in the integration run: <scratch> adds them (hst3d metric + inch).
   LEFT: the material subtraction's entity splits (FUN_180037790 / FUN_180036250; v11 / v12 10: with bit 8 + DLLS2 the material is equal
   to commit 67, then a 6.3e-8 bridge line the DLL keeps - the step positions drift by 1.5e-12 from commit 1 (FP order), so bit-exact
   step arithmetic first), then v10 10 commit 6608 / v8 42 commit 6622; plunge-entry centre (BRACKET4 14 = DLL with MCCE_MEDAX=1); NAKTO 2 entry region
   (record 0 in every configuration); S2 by default from the DLL boolean (MCCE_DLLS2); measure-flag 0x20; planner gp.23.
   2026-11-13 M2 bit-exact measure + order mode 1 (branch worktree-agent-a4228046a72d825d2, mcce_port_plan.md 9 "M2 bit-exact measure +
   order mode 1"): DONE the 1.3e-14 commit-0 width (crossings = CalcEntIntersect gp_ent_isect; swept-region cap angles from the scaled
   normal), DONE the commit-20 refinement step (FUN_1801270e0's segment term x * (r * r), disasm 0x180127289), plus tangent vectors
   (FUN_18008e710 / FUN_1801204a0 / FUN_18011ffd0), candidate length sqrt, GetNearestArcPt / FUN_1800acd50 exact, measure flags ORed
   (the "mf 0x20" difference), FUN_180036250 collinear merge exact: MCCE_MEASX (default on; p95 of all 37 ops unchanged). v12 10 is
   bit-equal to mcce.dll through commit 6537 (was 1.5e-12 at commit 1). DONE the coarse divergences: all four (v11 / v12 10 6538, v10 10
   6608, v8 / v9 42 6622) are order mode 1 FUN_180055190 taking the NEAREST instead of the FARTHEST points (FUN_18013caf0) -
   MCCE_ORD1, ON by default (user decision N13-26; =0 the old rule): all 37 ops / 56 engine calls equal mcce.dll record for record and commit for
   commit, p95 port = DLL on all 37 (0.062 / 0.435); v10 10 0.171 -> 0.144, v11 / v12 10 0.260 -> 0.277 (= DLL). New traces
   MCCE_TRACE_SW (SW / LP / PS / LI / LK / TAN lines, tags, nrec) both sides, MCCE_NOMEMO.
   LEFT: v12 10 (MCCE_ORD1=1) commit 6538's re-entry point 1.8e-15 off (boundary target); mcce_ctour.c sh_orient_t's area is not the
   piecewise FUN_1801270e0 sum; plunge-entry / NAKTO items above are now DLL-equal with the N13-25 defaults.
3. M3 mcmill boundary building for from-outside ops (CHST2DProcess / PackageMachiningRegion S1 / S2 / S3, plan section 5 item 25):
   cause of buckle op 31 (the mcce.dll oracle showed the engine itself matches). MERGED 9c728e2 (rg_base5 vs rg_new5 clean).
   2026-11-13 (branch worktree-agent-a2e2b41b8da1e5076, formats/dynamic.md "Nested regions" / "Region-to-region link"): S1 / S2 / S3,
   the region order, the wall-stock offsets and the islands were already decoded and ported (2026-11-07 / 11-09). Op 31's remaining
   difference was not the region but its top of stock: HasOuterPocket (the decompile drops the depth-cut setter's arguments; read
   from the disassembly 0x1802b05ae-0x1802b0701) gives a region nested in another region that region's z as top of stock (feed
   plane / depth list / engine P+0x78 / group header). Ported (`outer_pockets`), with the depth writer FUN_180045770's group link
   between regions (`hst_group_link`: clear_move / retract_move, plunge_move). Oracle: op 31 (v6 / v7 / v8) ours->ref p95 0.111 /
   0.111 / 0.069 -> 0.060 / 0.060 / 0.059, max 3.501 / 3.501 / 2.501 -> 0.226; the other 34 Dynamic + 3 Area ops unchanged.
   Left (no user op needs them; all refused with a message): containment chains (role 7: PackageChains l.4737-4835 =
   MCCECalcPockUnion + MCCECalcPockIntersect, mcce boolean cores NOT DECODED, Clipper substitutes only), air / entry chains (roles
   6 / 5) and open machining chains (CloseOpen* / TraceOpenPockBound / BuildAirEntryPockBound, ~2000 lines unread); the links
   between depth copies of one region (whether CHST2DWorkItemDCS FUN_1802b11f0 writes a group per copy: not read) and Area Mill
   Core Roughing (NAKTO 3, McHmm FUN_1802ef450, not mcmill). The Solid Chain loops stay CORRELATED (Parasolid rollback).
4. M4 DONE 2026-11-13 (e9a6f04): the heap-layout-dependent "invalid coordinates" bug (buckle-v8 op 32 / v10 op 10 / v9 op 42) was
   the Dynamic Mill tessellation-cache heap-use-after-free fixed by ef3f42b (2026-11-05, mcce_dyn.c tess_get / g_tess_pin); this
   item had not been closed. Re-checked on 6fd69c8: the 3 ops export + regen identical (v8 32 2710 moves, v10 10 10109, v9 42 10045)
   under MALLOC_PERTURB_ 0/1/85/165/255, ASan+UBSan and -ftrivial-auto-var-init=pattern; fileop of all 205 user-part ops
   byte-identical across HEAD / pattern / zero auto-init / MALLOC_PERTURB_ 165 / 1 + tcache off / ASan; ASan: no reports.
   e9a6f04: md_d6d50 rewritten without the freed-pointer alias (gcc -Wuse-after-free gone; it was a false positive, same walk),
   and UBSan's zero-length NULL qsort / memmove / memcpy (mcce_dyn.c isect, region_next; mcam_write.c mcw_build) guarded.
   Output unchanged (dynamic oracle 37 ops p95 median 0.111 worst 0.643, identical before / after).
Orchestration handed over to session master-cam-reverse-1e on 2026-11-13 (user).

Main branch: master (since 2026-11-12, fast-forwarded to toolpaths2 b09df6f; toolpaths2 is retired). Agent branches merge into master.

- Test suites (2026-11-12, after the N13 / lost-branch / S2 / S3 merges; all suites compared with a run on 18d75e5): pre-existing, not from
  today's merges: planes 25/38 stale goldens, stockplanes 16/125, op 51/596, misc 5/87, tool 76/226; draft_ang / draft_circ /
  draft_create / draft_ord / draft_tan print a compile error; engrave_test.sh fails on a missing OUTDIR/engrave folder. To review
  (bless with reasons or fix) - none of these are run by the usual regression.

## Lathe decoding + porting (L-1, amended by L-2 2026-11-16: op by op, ported once decoded and matched to stored NCI; posts stay out, P4; formats/lathe.md)
- L1 mclathe.dll in Ghidra (`~/mastercam-re/work/lathe/gh`, project `lathe`, script work/lathe/import.sh); first dump
  CLRoughTp / CLFinishTp / CLFaceTp + callees -> work/lathe/dump/lrough_finish_face.c. Then: prm_lrough / ctour_rec layouts,
  the lathe op records in a part file, Groove / Thread / Cutoff / Drill. Each op ported once decoded and matched to stored NCI (L-2).
  2026-11-16: whole DLL dumped (work/lathe/dump/mclathe_all.c); Lathe Rough decoded in lathe.md 5 (prm_lrough at op+0x11c0,
  depth rule = stored NCI of 4 sample ops); its NOT DECODED list = next (entry / exit, lthcc*, build_lctour, zigzag).
  2026-11-16 (user request "the most basic lathe toolpath decoded and implemented"): **Lathe Face (opcode 66) decoded and
  ported** - lathe.md 6, viewer/lathe_face.c (CAM_LFACE; cam_cli fileop + the app's Regenerate). millturn.mcam_8 op 1 = its
  stored NCI (3 / 3 moves, max dev 2e-15; tools/tests/lathe_face_test.sh, also self-consistency edits and refusals). The
  LinuxCNC post now refuses lathe ops (stored or regenerated). Next for Face: (a) the face from the stock boundary
  (GetFaceBoundaryFromStock + BOUNDARYCLASS / the machine group's lathe stock - every defaults-library Face uses it, so a NEW
  Face op needs it), (b) entry / exit vectors (CLEntryExit rotate_tp_vec / calc_arc_pts / CalcEEPoints, shared with Rough),
  (c) corner strategies, (d) the first-move home branch of add_rapid_from_prev_pt / SendLToolHome components (needs a Face
  NCI that shows them), (e) what loads pclsLTool's turret (TopTurret) before bnci_lface, (f) a Face op dialog, the lathe NCI
  records (lwr_sof, SetBNciInfo) and the save. More stored Face ops from Mastercam (L2) would turn the self-consistency
  checks into oracle checks.
  L-3: three Face behaviours are CORRELATED (lathe.md 6.7a; trace next: FixLatheToolOrigin / SetActiveTurret callers for the
  turret, add_rapid_from_prev_pt's home branch for the first move, mccore ccomp_pock for the face-line offset).
  L-4 done 2026-11-16: a regenerated / taken-over op's Toolpaths manager row keeps the stored op's WCS / Tplane (optree_text.inc,
  InitTvOpText @1800c3350; CamParams.tplane_rec_id for Lathe Face); scene tree_regen_planes (op_compare.sh).
  L-5 done 2026-11-16: a regenerated / taken-over stored op keeps its own comment (op +6 = record 0x6e; none = none) - before, the
  takeover (cam_op_from_file, cam_cli) put the type name in CamOp.name, so the tree row gained " - Contour" / " - Lathe Face" and
  the LinuxCNC post / cam_cli --nc a "( CONTOUR )" line; the .mcam save already wrote no comment. Scene tree_regen_comment.
  L-7 done 2026-11-16 (user: "Match Mastercam"): a NEW op starts with an empty comment (cui_ops.c open_params, cam_cli new op;
  InitOperation clears op +6; every Mill_MM.mcam-defaults op has none); our "<type> <n>" naming removed. Copy / Paste keeps the
  source's comment (list_op_copy @1800b8700).
  L-6 "New Face end to end" (lathe.md 7):
  - Stage 1 DONE 2026-11-16 (decode + engine, branch worktree-agent-a8b86f32bc2437725): the Face command / InitOperation flow (7.1),
    the lathe stock = machine group components + LBDRY records + each op's stock-after copies (7.2, viewer/lathe_stock.c), the face
    from the stock + per-pass stock clipping (7.3, viewer/lathe_face.c), the dialog's two pages with a 51-row control -> field map
    (7.4, formats/face_dialog_fields.tsv), lathe tools (7.5); `cam_cli PART lface - --lathe-defaults FILE` makes a new Face from
    LATHE_INCH op 56 (self-consistency only, lathe_face_test.sh section 4). Open: the Windows reference (windows_checklist.md 7),
    the default Finish Z of a new op on a plain lathe, OpActiveSpindle / TopTurret (CORRELATED), mccore intersection helpers (NOT
    TRACED), a new Face after an earlier Face (InitOperation's lathe copy branch), the bottom turret / right spindle (mirror polygons).
  - Stage 2 DONE 2026-11-16 (L-8; lathe.md 8): Lathe toolpaths > Face (menu 780 / Turning ribbon) on a lathe group -> the two-page
    dialog (core_ui cui_lface.c, Qt lfacedlg.cpp), the part tool list + Make_op_tool (lathe_tool.c, byte-identical to lathe.mcam_8's
    ops), the axis combination + default Tplane (lathe_axis.c, 11 / 12 stored ops), reset_lathe_op_prm_defaults' bytes, the active
    planes, Finish Z (InitZFinEd), the save with the two point entities (lathe_newop.c, mcam_saveops.c); op_compare scenes lface_*.
    Open (lathe.md 8.8): "Show library tools" default on (library lathe tools not read), the stock-after-op copies (UpdateOpStock's
    stock update NOT DECODED, not written), max spindle clamp / ValidateSpindleSpeeds, the right spindle / bottom turret, point picks
    and the sub-dialogs (greyed), millturn op 3's combination (1805 vs 1802).
  - (was) Stage 2 (UI, after the cui_ops.c / optree_text.inc op-comment work lands): Lathe toolpaths > Face command (lathe group only), the
    Face dialog (tool page 3911 + Face page 5361), the lathe tool list (LTL_ID records + Lathe_Inch.tooldb TlToolLathe; Make_op_tool -
    Rotate_ltool_rec / Xlate_t_center NOT DECODED), saving the op with its two point entities (LfIn.made) and its stock copies
    (op +0xb40..: UpdateOpStock NOT DECODED), the active planes and reset_lathe_op_prm_defaults' bytes.
  L-12 DONE 2026-11-17 (lathe.md 9): the tool page's machine checks DECODED + PORTED for a new Face - the spindle clamp (MapToDlg,
    MaxLatheSpindleRPM = the combination's part-list chuck), the spindle-change check (ValidateSpindleSpeeds() from GetToolProperty),
    UpdateToolFeedInfo, RunMachineDefChecks after every feed / speed edit (feed limits from the machine record, italics, the 3275
    warning); scenes lface_rspindle (re-blessed: max italic) / lface_mclamp (new). Refused now: group +0x119c != 0 (feeds / speeds
    from material: CalcFeedSpeed NOT DECODED; from defaults / user defined: NOT PORTED) - millturn.mcam_8's group has 1. Open: the
    3275 "Turn off warning for session" check box (not offered), EnableFeedRateLock on a re-pick, list arrow keys.
  L-13..L-15 DONE 2026-11-17 (lathe.md 9.5): feed calculation From defaults / User defined ported; the 3275 session check box;
    EnableFeedRateLock (config 17027) on a re-pick; the Face sheet cancelled when the part closes. From material (L-13 next item):
    lathe.md 11 - CalcFeedSpeed decoded, NOT PORTED: the 0x388-byte (older minor version) part material record's layout is not
    traced (measured: 0x18 bytes fewer before +0x1b8, matches millturn ops 7 / 8), the inch-material / metric-tool feed branch.
    L-16 pass (lathe.md 11.1): feed branch settled from the asm (/ 25.4 whenever units differ); converter trace: none in the X9
    read path (mcprvverfile FUN_180065720 / FUN_18005e7f0) nor in mccore's material code - X9 bytes kept in place as traced;
    open: search mastercam.dll / mclathe file-open passes, or accept the as-traced reading (question L-16a). Still refused.
  Next lathe items (L-10..L-12, 2026-11-17): (1) DONE (L-12 above);
  (2) the stock update that writes a lathe op's stock-after copies (op +0xb40..) - DECODE STARTED 2026-11-17 (lathe.md 10: writer
  SaveComponentsToDb 0x180110b60, the per-move ToolDiffLinArc 0x1801e03a0 -> mcmachinedef BOUNDARYCLASS DiffB1B2 / Stretch / ArcStretch;
  next: the mccore / mastercam caller, the tool boundary polygons 0xc / 0xd, the polygon engine, oracle LBDRY 174 of lathe.mcam_8); (3) the lathe .tooldb (Lathe_Inch.tooldb TlToolLathe) for
  "Show library tools"; (4) millturn op 3's axis combination 1805 vs stored 1802 (unexplained).
- L2 lathe parts with stored toolpaths from Mastercam 2017 (Windows): the oracle; none on this machine.
- turnkernel.dll = CIMCO Edit's HSMWorks turning engine (not Mastercam's): surveyed, frozen Python extracted, not pursued.

## Overnight 2026-11-12 -> 11-13 (user: "make a plan for the night ... tackle some new areas that need decoding"; merge if clean)
At most 3 agents at once (RAM), builds serialised by ~/mastercam-re/build.lock, shared brief <scratch>
MERGED into master 2026-11-13: S7 (33befd2), R (461f677), K + T (bcffd61), A + B + S (28a7d10; check vs bcffd61: fileop 205/205 identical,
  GUI suites same differences as master, op +8 new scenes pass, units / blend / hst_rest ALL PASS, cad 0 failed, checktrim_test all ok).
  B (Body / Face Selection Bar buttons, worker-thread generation): the buttons sit in our status bar - the Selection Bar position is NOT
  DECODED (question for the user). W (Waterline) merged af7177d (vs 28a7d10: SWARF_METRIC op 3 ours->ref p95 0.315 -> 0.051, cut 9972
  vs 10239; SWARF inch op 4 angles 50..90 now generates; all GUI suites + fileop identical to master).
  V line (NOT merged, parked behind N13-16): mchmm Voronoi stages 1-4 incl. Corner rounding + CPipeThinToolpath writer modes 0/1/2,
  all identical to mchmm.dll (hmm_voronoi_oracle.sh) on branch worktree-agent-a82f3c31073064da1; not wired - the Waterline pass
  consumer in Linking Plan 0x141c and the Eva +0x15c0 tool-holder condition are NOT DECODED (hst3d_port_plan.md 7 "W7").
- V. S7 merged-tree check (base f02a6d9 vs c236b04: oracles, extra corpus ops, regression), then merge S7 into master + oracle_record.
  (The first check at 20:12 used stale binaries: the base had no Qt app, the S7 tree's binaries predated its merge commit. Redone.)
- K. Pocket finish Keep tool down 0x126a (FUN_1801cd200 / wr_pock_toolpath keep-tool-down sections): blocks 7 corpus 3D-pocket ops + BLOCK.
  K DONE 2026-11-12 (branch worktree-agent-abc570c9b9166bf63; formats/pocket_engine_b6.md "Keep tool down 0x126a"): FUN_1801cd200's
  condition, op code 4 (wr_pock_toolpath's -97 / -98 markers: the finish link at once, else pending lVar19 for 0x891; the roughing's
  depth markers FUN_1801ede50 / FUN_1801ef830 with the entry off) and op code 0xe (Surface rough levels: the link at once inside the
  pocket's tool-centre bounds, the FUN_1801c3b20 / FUN_1801bf680 retry through FUN_1801edcd0's bound, plunge_move with the tool down;
  machine_pocket's order, no wr_pock_toolpath sort); record 0x891 read for Pocket; dialog 3004 / 3030 1377 live. BLOCK op 3 (2017 / X9)
  generates (ours->ref p95 0.202, the finish link = NCI records 121-123; the rest is the known helix centre). Corpus op 10: 6 of 7 generate
  (CONTOURFINISH1 2, FINISHSCALLOP 1, LEFTOVER 16, RESTPASSES 16, STEEPSHALLOW 4, CURVE 5 AXIS 1; numbers in pocket_engine_b6.md);
  PROJECTBLEND 7 now stops on a bad gls_offset of its level region (ours, safety refusal; it hung there before this refusal).
  Left: Remachining 0x126a (its own writer branch), Surface rough depth cuts + 0x891 + entry off (pock_rough_start_pt), the levels /
  slice of op 10 themselves (FINISHSCALLOP's Z levels differ from Mastercam's: sr_levels).
  Checks against f02a6d9 (master base): fileop 205 / 205 identical; pocket_regress 7 identical + BLOCK x2 (refused -> generated);
  op_compare 60/622 vs master 47/622: the 13 new = only the two Keep tool down controls (no longer "NOT DECODED", the Finishing one
  live) - goldens re-blessed (.txt only); srough_oracle.sh (finish now on) p95 0.079 / 0.049 -> 0.030 / 0.052, cut length 1772 -> 2459
  (ref 2472). The open pocket's existing refusal "keep tool down between depth cuts with the entry off" (cam2d_pock_open.c) now
  sees 0x891 (it was never loaded for Pocket ops before).
- R. Contour Remachining (mccore pbmap engine + rest material, FUN_1800550c0; formats/contour_remachining.md).
  R DONE 2026-11-12 (branch of agent R, formats/contour_remachining.md last section): corpus has no type 5 op (194 contour ops scanned: 176 / 2 / 16 of
  types 0 / 1 / 2), so no oracle.py measurement exists; mcmill.dll's lead builder FUN_180050de0, FUN_1801c2b30 and the gouge check FUN_1801c46f0 now run
  in the peloader oracle against the port (850 cases, 0 differences); compensation Off ported (side = record 0x5d2, no comp codes); Control + taper +
  gouge check ported (the depth's offset chain kept). Left: chains with trimmed ends (chain_to_pock_bound's FUN_1805d4060 not decompiled), points /
  splines / 3D chains, verify_2d_operation on moves generated here (no NCI markers), GetProdEnableBits bit 0x10 (NOT DECODED); the driver
  FUN_1800550c0 itself has no oracle (needs the DB / NCI). Also fixed (all contour types, UpdateLocalOp FUN_180157e30 l.240808-240811): switching
  Compensation to Off keeps the last direction in 0x5d2, and back from Off restores it (scene gen_ct_remach_off_right).
- After S7 is merged: A. N13-10 HST check trimming plan 0x141f (Edit Passes to Surfaces); B. N13-8 Body / Face toggle + N13-9
  post-dialog 3D generation on the worker thread.
  A DONE 2026-11-13 (branch of agent A, formats/surface_selection.md 8.3): Edit Passes to Surfaces 0x141f decoded in mchmm.dll
  (CTrimPassesToSurfacePlan / EvaTrimPassesToSurfacePlan, decomp/hst3d_trimsurf.c: the trimmer FUN_1803503e0, the drop test FUN_180351ee0, the
  0.5 mm sampling FUN_1803538c0, the bisection FUN_180356f50, the intervals FUN_1803574d0, TrimmedOutPasses = the complement FUN_1803569d0;
  mckernel's parameters FUN_180070e8c, OverThickness = record 0x12a8 check stock) and ported (viewer/cam3d_checktrim.c) for HST Waterline,
  Raster, Spiral, Radial, Project: the passes are cut where the stock-inflated tool touches a check. Validated: analytic self test
  (tools/tests/checktrim_test.sh); TUTORIAL 2 SWARF_METRIC op 3 now generates (NOT a method-1 reference, its 0x172c = 0) and agrees with its
  NCI far better than method 0: cutting ours->ref p95 0.315, length 9933 vs 10239 (merged 13.36 / 11507, drive only 1.27 / 10473). No DLL
  oracle (mchmm is not loadable by tools/peloader). Left (refused): negative check stock (tmpmmlu +0x160), holder check (0x16d7) with checks;
  not ported: mcmsurfres 0x97 (check stock = Z stock warning, FUN_1800202d0 ms l.23081; text not located), Detect Top Check Surfaces.
- As slots free: W. Waterline Corner rounding (ProfileSmoothing) + contact angle filter inputs (FUN_18040b6f0) + inch Waterline cut
  length; S. Scallop "Use boundaries as drive curves, then collapse" (0x16e1: plan 0x1445 fed by Shallow Area Detection 0x140a).
  S 2026-11-13: the stand-ins of the first port were withdrawn (S-1 answered: decode first); 0x16e1 = 1 is refused at the cell classification.
  2026-11-13: FUN_18004cb90 DECODED (rotating calipers: for line loops the XY hull diameter = largest vertex distance); FUN_18026c540's
  structure DECODED (crossing pairing FUN_18026a990, contact test FUN_1802f3a80 on both crossings of each pair, split on
  AreaDetectContactNormalChange via FUN_180252a70; scallop.md 10.6). Port blocked: it works on the CWeave's fibre crossings and the
  drop's contact records - porting it means porting the CWeave engine (off.c, 134 functions) + FUN_180222920's contact record; the 2D
  path stands in for the same engine. NEXT (multi-session): port the CWeave; until then 0x16e1 = 1 stays refused.
  S 2026-11-12 (branch of agent S, formats/scallop.md 10): CDetectShallowAreasPlan 0x140a decoded (EvaAreaDetectShallowPlan FUN_18031dd90:
  toolbox, weave, contour groups, MinDiameter 0x1b49 = 1.0 mm filter, z + ToolThicknessZ; defaults FUN_18030fc80; McHmm lengths are mm) and the
  3D plan's first offset (Mach3DBoundaryTolerance 0.1 mm, x 1.5 retries); ported in gen_scallop (the default op now generates; the op's angle
  limits go to the detection, so TUTORIAL 2 SWARF op 5 / MOLD BOTTLE op 6 run: ref->ours p95 0.014 in, cut length 313 / 336 vs 320 / 343).
  2D path byte-identical. Left: the weave cell classification FUN_18026c540 and MeasureCurveDiameter FUN_18004cb90 (ours stand in, labelled);
  MULTIAXIS ROUGHING FALSE FLOOR op 6 needs a non-Top tool plane (id 52) for the HST engines (measured only through the MCAM_SC_PLANE test
  harness: p95 0.006 in); Scallop's contact angles use the same Eva window as Waterline (FUN_1802f2340) but in the area detection, not FUN_18040b6f0.
- T. STL import (user 2026-11-12: "get it queued for translation and incorporation"): locate and decode Mastercam 2017's File > Open /
  Merge of .stl (ASCII and binary; which entity type it creates, its options dialog / config items), port it into CAD import
  (formats/cad_import.md) with display / pick / save as Mastercam does. Today STL is read only as stock (cui_stock.c) and as the
  Simulator Compare target; the surface -> STL writer (ifk_surfpoly.c) is internal.
  T DONE 2026-11-12 (branch of agent T, formats/cad_import.md 7): mcstl.dll decoded (Ghidra project ~/mastercam-re/work/stlimp/gh, dumps there);
  File > Open of .stl: config 3019 n (default) = one PMESH_ID mesh entity (StoreSTLFileAsSTLMesh: CreateSTLEntryFromFile / FromStream
  enhanced form, box FUN_1805cc560), shown (outlines / shaded), picked, deleted / undone, saved to .mcam (FUN_1802c72c0 + WriteEntryToStream:
  "MASTERCAM STL DATA" binary STL) and read back, project MESH lines; 3019 y = lines (rd_stl with its duplicate test). The Stock Setup's STL
  reader moved to viewer/stl_mesh.c (shared). cad_compare.sh section 5: 18 new checks pass; fileop 0/205 differ vs the base tree.
  Left (NOT PORTED / NOT DECODED, written in the doc): the save of a mesh whose colour bytes differ (WriteEnhancedSTL's MSVC std::sort
  FUN_1808bef00 - decompiled in work/stlimp/dump/core_match.c, portable), IFF / MCO meshes (kinds 2 / 3) from parts, the STL Options dialog
  (mcstlres "STL Read Parameters"), transform / copy / analyze / AutoCursor / window selection / attribute writes of meshes, Esc in the lines
  import. No corpus part has a PMESH_ID record, so the written record is UNVERIFIED in Mastercam (add to formats/windows_checklist.md).
- Found 2026-11-12: OptiRough "Core (from outside) is NOT DECODED: cut as Pocket (the region walls); stand-in, ours" (TUTORIAL 7 op 5)
  is an improvised stand-in (hard rule): decode it or refuse.
- Found 2026-11-13 (agent S): the generating Scallop 2D path stands in for Mastercam's CWeave engine (off.c, ~134 functions) with our
  height-field grid - also an improvised stand-in under the hard rule. For the user: refuse it until CWeave is ported, or keep it meanwhile?

- W (2026-11-13, branch worktree-agent-a4adbad5598fa732f, hst3d_port_plan.md 7): DONE the contact angle filter's three inferred inputs decoded
  (evaluator chain FUN_18040ea00 -> FUN_1803f9c20 -> FUN_1802eb170 -> FUN_1802f2340; DAT_1809bf1a0 = acos(-1) x 0.5; PassesJoinGaps in McHmm mm via
  job +0x80 = 25.4), N9-2's refusal lifted (TUTORIAL 2 SWARF op 4, MOLD BOTTLE op 4 generate); the inch "10 % short" cut length = Mastercam's links
  (8-10 % off the levels); Corner rounding FUN_180557f60 decoded, not ported. The own cell polygon method was NOT approved (user 2026-11-13:
  decode first) and removed. W2 DONE 2026-11-13: McHmm's weave loop traversal decoded and ported for Waterline (cam3d_rough.c wv_loops;
  hst3d_port_plan.md 4.5 "Weave -> loops (decoded 2026-11-13)" and 7): the recess of SWARF op 4 is matched, MOLD BOTTLE op 4's ambiguous cells
  go through the decoded probe (FUN_18012a140 / FUN_1801127c0). (a) DONE 2026-11-13 (branch worktree-agent-a6c0de7878cb94835): the weave box + boundary fill ported (FUN_180289d90 read:
  hst3d_port_plan.md 7 "The weave box and the boundary fill"; cam3d_rough.c wv_fill, gen_waterline's fibre ranges); the clipped contact flag
  (0x80000000) travels through the weave to the loop vertices; BRACKET4's default Waterline generates; SWARF op 4 / MOLD BOTTLE op 4 unchanged.
  The flags drop the containment outline only where the passes are the weave's own loops (Fo = 0). NOT PORTED: with a flat-radius offset the
  flags must reach the passes through the mchmm Voronoi offset (W3 stage 3) - until then those passes are clipped to the containment by
  wl_inside (master's rule), and refused where that cannot drop the fill's outline (BoundaryOutwardsOffsetRad <= Fo); flat tips keep wl_inside;
  the x 1.1 on BoundaryOutwardsOffsetRad (Eva +0x208 profile decoded) and FUN_180271070's re-fitted box (the inflexion levels' XY box) ported. (b) wv_loops for OptiRough / Area Roughing / Horizontal / srough; (c) the angle filter on the wv_loops vertices before the flat-radius offset
  (W3 stage 3). W3 (Voronoi library, Corner rounding; user decision N13-12): stage 1 DONE 2026-11-13 - the construction ported (viewer/hmm_voronoi.c, not yet called by an engine), identical to mchmm.dll record for record on 395 oracle cases (tools/tests/hmm_voronoi_oracle.sh, peloader --hmmvor); stage 2a DONE (the offset radius push FUN_18054a640, the region labels FUN_18054b480, same oracle); stage 2b DONE (W4: the region copy FUN_18054ec00 and its finishing, 358 copies identical); stage 3 DONE (W4: the offset loops FUN_180557f60 without Corner rounding, through a recorded pass writer: 401 loops / 7767 writer calls identical; not wired); stage 4 DONE (W5: the Corner rounding block of FUN_180557f60, its element arcs and flag split with mchmm's arc library: oracle mode corner, seeds 1-5, 401 loops / 9060 writer calls identical with msvcr120's libm; not wired); wiring: the input side decoded (FUN_18040b6f0 writes the loops with their keep bytes through the writer at Eva +0x1440, FUN_180123330 turns element +0x14 -1 into the 0x40000000 site flag, param_9 = 0 for Waterline), the output side: W6 2026-11-13 ported the pass writer CPipeThinToolpath + its flush FUN_18011ca00 into TGridC records with no thinning (mode 0) and line thinning (mode 1), DLL-identical (viewer/hmm_pipethin.c, oracle modes pipe0 / pipe1; FUN_180120e60 is a straight-line split, not a span drop); W7 2026-11-13: Waterline runs template mode 2 (ThinArcEnable defaults true for 0x1436), the arc thinning FUN_180122380 / FUN_18011f6a0 ported and DLL-identical (oracle mode pipe2); the span drop rule decoded (span i-1 -> i dropped when vertex i's bits are exactly 0x40000000, every consumer found) and the flag rule's dependence on Eva +0x15c0 (PosContactOnly && ToolHolderDefinition && !WeaveSubdivision: then both ends must be kept, as master's direct path; else only the end vertex); still NOT DECODED: which consumer reads the Waterline passes (Waterline Linking Plan 0x141c), Eva +0x15c0's holder condition for our ops, the build-failure fallback, FUN_18040af10 (WeaveSubdivision 0x1bc2), wv_loops' start node - both gen_waterline refusals stay; hst3d_port_plan.md 7 "W7".

- W DONE 2026-11-12 (branch worktree-agent-a4adbad5598fa732f, hst3d_port_plan.md 7, oracle_results.md waterline row):
  (2) the contact angle filter's three inferred inputs decoded (the evaluator chain FUN_18040ea00 -> FUN_1803f9c20 -> FUN_1802eb170 ->
  FUN_1802f2340; DAT_1809bf1a0 = acos(-1) x 0.5; PassesJoinGaps in McHmm mm via job +0x80 = 25.4), so N9-2's refusal is lifted:
  TUTORIAL 2 SWARF op 4 and MOLD BOTTLE op 4 generate (ours->ref p95 0.002 in both). (3) the "10 % short" inch cut length is Mastercam's
  links (8-10 % of its cut length off the levels; on the levels ours 392 vs 390 and 541 vs 543); fixed on the way: the weave polygons
  filled recesses narrower than the fibre spacing (fibres_cells, Waterline only) and the filter had no vertices on long sides
  (wl_densify). (1) Corner rounding FUN_180557f60 decoded as far as the decompile goes (inputs, element types, radius rules, merge,
  keep test, defaults) but NOT PORTED: needs the Voronoi graph of the level loops and the return values of FUN_180557520 /
  FUN_180556ec0 (disassembly) - question W-1 below. Left: the shallow-floor rings of SWARF_METRIC op 3 (NOT DECODED), the
  Waterline linker 0x141c, FUN_1801344c0's tool layers, fibres_cells for the other c3_slice users (OptiRough, Area Roughing,
  Horizontal, srough: the same recess fill; changes their oracles, run them first).
  Merged into wl-angles 2026-12-06 (branch w-backup-cells, see "2026-12-06: wl-angles" below): its decoded part (2) was already on master
  (d7c6433e); fibres_cells / wl_densify and the gen_waterline re-bless (3266 -> 8110) not taken - superseded by wv_loops (plan 4.5, decoded).

## 3D toolpath surface selection (N13-2, 2026-11-12; user: full flow, agents)
- S1 decode: Mastercam's Toolpath/surface selection (mcmsurf msurf_assoc @1800167c0, FUN_18001bcf0, containment FUN_18001cff0 / FUN_18001b640,
  surf_sel_bits, msurf_ent_count, the dialog handlers, the sld_* solid face helpers, the .mcam drive / check / containment records)
  into formats/surface_selection.md with a staged port plan. Then S2.. port stages by agents, merged after the full regression.
  S1 DONE 2026-11-12 (decode only, formats/surface_selection.md): msurf_assoc order, drive / check selection (FUN_18001bcf0: config
  Drive None/Prompt/All, Check None/Prompt/Unselected, mask 0x110100), solid / face picks (mcgeomsld sld_*, SldToolPOp link id at TP +0x9a),
  containment (role 2 chains), the per-op dialogs 112-132 / 1519 and their handlers, TP record layout checked on 908 parts (+0x74 is the
  selection class, the entity class is +0x78; 2018 records shift +0x10 from +0x98; flag 4 = check). Found: stored ops' check surfaces are
  machined as drive and solid refs dropped (mcam_load.c / cam3d_rough.c). Port stages S2-S7 in section 6; questions SS-1..SS-4 below.
- S3 DONE 2026-11-12 (solid face identity, read-only; formats/surface_selection.md 7): SldToolPOp read (FUN_18028e9d0 / FUN_180274c80),
  face id -> McEptr record (FUN_18026a240, post-load slot 1), sld_num_of_surfaces_in_toolp's counts, GetToolPSurfSelections' lists;
  viewer/sldtoolp.c/.h (API for S2 / S4: solid idn + link id -> (XT face, type) list), xt_faces() in xt_mesh.c, SolidOp.base_n.
  Corpus (tools/tests/sldtoolp_test.sh, expected output checked in): 30 solid refs, 30 links resolve, 16 of 22 whole-body refs mapped
  to all XT faces (6 of 2018: schema 28101 missing), 10 of 10 picked face ids resolve to their McEptr record, 0 mapped to an XT face:
  NOT DECODED (needs a Parasolid history replay) -> SS-5 below. No peloader oracle (the readers call Parasolid). S6 notes in 7.7.
- S2 DONE 2026-11-12 (data model + .mcam load; formats/surface_selection.md 6 "S2" status): TpRef ecls +0x78 / eptr / flags / link,
  2018 TP records read 0x10 later from +0x98 (all kinds: also fixes 2018 chain / index / rev / role, points, stock model source op);
  CamOp.ref (CamRef list, side file REF lines, DRIVE / DSURF still read) replaces drive[16] / dsurf[256]; cam_refs_from_tp,
  cam_op_set_drive; c3_mesh_op / blend_drive_from_tp take drive refs only (check surfaces left out until S7), solids by their
  SldToolPOp (S3: whole body by body type; face picks refused, N13-7), mesh / CAD-file drives refused. New `cam_cli PART tprefs`.
  Verified: tprefs = raw records on all 908 corpus parts, counts = table 2.7 (its Waterline drive count corrected 102 -> 145);
  fileop 410 / 410 identical; 3D oracles identical except waterline TUTORIAL 2 SWARF_METRIC op 3 (43 check surfaces no longer
  machined: cutting ours->ref p95 13.36 -> 1.27, cut length 11507 -> 10473 vs Mastercam 10239); Benchmark 3_0 op 2 Horizontal Area
  now generates from its solid (was "no drive"), ops 4 / 6 still refused (OptiRough Stepup NOT DECODED).
  Left for S4: chain roles (2 / 3) of chains picked here; S7: check surfaces / containment in the engines.
- S7 DONE 2026-11-12 (engines use check surfaces / containment; formats/surface_selection.md 8): check refs meshed with the drive for HST
  styles 0 / 1 / 3 / 4 / 6 (bnci_surface 0x172c = 0 -> FUN_180258310(2), warning 282 / 287); refused for Waterline / Raster / Spiral /
  Radial / Project (kernel Edit Passes to Surfaces 0x141f NOT DECODED), ops 10 / 0x83 -> mcmsurfres 249, other classic ops + Blend refused;
  containment = every chain of the op (HST Project: role 2), open chains closed (FUN_180128390), stored ops read their TP chains
  (c3_containment). Parallel 5 / 11 trims its lines to the containment (FUN_180133860 / FUN_180205770; oracles: PARALLELSTEEP op 1 ours->ref p95 0.057 ->
  0.044, length 2775 -> 2594 vs 2557; LEFTOVER op 17 p95 0.095 -> 0.050, 1135 -> 972 vs 977). Next: Radial containment, the 0x141f evaluator (DONE 2026-11-13, A above)
  (mchmm) for HST finishing checks, the classic check model (FUN_180290fb0 solvers). Question SS-8 below.
- S6 DONE 2026-11-12 for X9 / 2017 (formats/surface_selection.md 6 "S6" status): 3D ops are written to .mcam (own record or the defaults
  op, with the variable tail), their kind 4 references kept (stored op) or built (picked here: tp_surf_list + store_ent_assoc), op +0xf0 /
  +0x151 / +0xff, header +0x6c with kind 4 entities; a solid picked here as a whole body gets a new 97-byte SldToolPOp in its history
  (link = max + 1). The OptiRough refusal is gone. Refused with NOT PORTED: rolled-back histories, histories with FBM / lathe toolpath ops,
  solids not in the part, deleted references, 2018 parts. tools/tests/surfref_save_test.sh (+ expected): 2017 kind 4 1380 / 1380 kept,
  1375 / 1380 built (+0x70 stale stamps), read back 36 / 36; Windows check formats/windows_checklist.md 4.
  Follow-ups: (1) S4: a face pick on a solid (CamRef has no face list yet) must be refused at save (N13-6: McEptr id of a face NOT
  DECODED); S4's CamRef order should follow tp_surf_list (surfaces / meshes in DB order, then solids; drive, then check). (2) All TP
  writers (kinds 1 / 6 / 7 / 30): header level = main_level (store_ent_assoc, decoded) instead of 1; colour = tp_linear_color (its
  configuration item not located: decode); kind 7 attributes = main_attrib. (3) 2018 TP record +0xc4 and solid +0x74 0x10000: decode
  before 2018 parts are written. (4) A stored 3D op edited here (cam_op_from_file does not take 3D ops yet) - only the saveref test
  path and ops made here reach the writer.
- S4 DONE 2026-11-12 (the pick flow; formats/surface_selection.md 6 "S4" status): msurf_assoc's order in core_ui cui_chain.c (config
  17017-17023, dialog 100, Drive / Check None / Prompt / All / Unselected, check-over-drive conversion, containment chaining role 2 with
  msurf_op_has_tcbs decoded, S5 hook, picks after the op dialog (N13-4), 241 once, 427 on Esc / Cancel / failure), solid body / face
  picks (own ray, N13-3) into CamOp.ref + new CamOp.rface (side file RFACE); face-pick ops refused at generate until S7. Questions
  SS-6 / SS-7 below (answered N13-8 / N13-9, done 2026-11-13: the Selection Bar's Select body / Select face buttons in the Qt app,
  the generation after the picks on the worker thread with the progress window). Scenes op_scenes s4_*. Left: the Selection Bar
  itself (place, other controls) and the buttons' starting state are NOT DECODED (surface_selection.md 6 "N13-8 / N13-9").

## Overnight 2026-11-11 (no user input; user: "pick a few areas ... overnight ... get going on them")
Agents in worktrees off toolpaths2 (ef028b7+), merged by the main session after its regression run:
- O1 Curve Parting Line (parting_line mccore 0x180566740): decode, port, peloader DLL oracle, wf scenes.
  O1 DONE 2026-11-11, merged 997bece: ported for untrimmed NURBS surfaces (viewer/mcpartline.c, mcpartline_mesh.c,
  core_ui/cui_partline.c; formats/wireframe.md "Curve Parting Line"); oracle tools/peloader --partline: 615 / 615 cases (205 records x 3 view / angle settings)
  with the bit-identical mesh and nodes, chains equal, curve coefficients within 3.2e-11; 14 cpart_* scenes. Refused (NOT PORTED): trimmed surfaces,
  kinds other than 0, solid faces; not done: live colour, Esc colour prompt, the per-surface prompts.
- O2 Curve Surface (project_chains_onto_surfs): decode, port, wf scenes. DONE 2026-11-11, merged: kernel
  viewer/mccsurf.c (the msf march, start search, thinning, ordering, links, joins), surface curves (CONS 0x400) loaded / drawn / saved /
  deleted, the command (cui_csurf.c), oracle `peloader --csurf` 2513 / 2575 runs the same (62 differ: march / join details not traced),
  scenes csurf_*. Refused: non-NURBS surface kinds, curves used by operations, FUN_180531890 (NOT DECODED). formats/wireframe.md
  "Curve Surface".
- N12-2 Curve Surface piece order through Mastercam's view: DONE 2026-11-12 (branch worktree-agent-a75fc5dc145b10eea): calc_surf_norm (with
  its stepping branch), find_view_k / make_view_k / AddMCView over the session view table, world_to_view; the oracle 2513 -> 2575 / 2575
  (eval_surf kind 0 and eval_nurbs as the DLL computes them, the projection's arithmetic order from the disassembly, MaNURBSpline::Length
  per knot span). Open: MaCubicSpline::Length (class 8 grid length, segment by segment through MaCubicCurve) NOT PORTED; whether Mastercam's
  undo removes a view find_view_k added NOT DECODED; the view-less first piece end (uninitialised view) NOT DECODED (refused).
- O3 Interfacial: CurveXferMC curve-file writer + the mcmsurf reader side (HBE, chains) for Turn Profile; then the
  Silhouette Boundary kernel (interfacial11 Silhouette::Run) on the ported Shell2D. App commands stay greyed (N11-5).
  Part 1 DONE (interfacial.md 9): curve file writer ported byte for byte (viewer/ifk/ifk_curvexfer.c, only closed chains
  are written), ReverseTransformation on IFF files, tools/tests/ifk_curvexfer_test.sh ALL PASS. Found: the kernel
  port's cone / sphere profiles (apex as two nodes) give 0 curves in the file - check with the oracle.
  Part 2 PARTIAL (interfacial.md 10): ported the STL box, axis frame + both axis transforms, the HBE back-transform,
  mucbTransformStl, the HBE records before the filter (tools/tests/ifk_mcside_test.sh ALL PASS). NOT DECODED / not
  ported: wr_stl's tessellation (make_surf_polygons, question IF-1), the arc fitter CSpinBdryArcFitter (mcmachinedef),
  the offset check, HBE -> chains (FUN_180232540, decoded in outline). The HBE filter is ported (ifk_hbefilter.c).
  Part 3 PARTIAL (interfacial.md 11): Silhouette::Run decoded in outline; input stage ported (ifk_silhouette_in.c,
  tools/tests/ifk_silhouette_test.sh ALL PASS); the i11 Shell2D is a different build (not reusable as is); the core
  PlaneCut (interfacial03) decoded in outline only - next FUN_18001bde0 (exact layer), then arrangement, Polygon2D,
  Stitch2D. No ifk_silhouette_run yet.
  2026-11-12 continuation: PlaneCut stage A DONE (interfacial.md 11.7: exact layer, cut, intersections, split;
  viewer/ifk/ifk_planecut.c, tools/tests/ifk_planecut_test.sh ALL PASS); stage B DONE (11.8: prune, angle sort,
  chains, test points, i11 classifier + Shell2D side path, Polygon2D nesting, curve tree ifk_pc_run; box, standing /
  lying cylinder, sphere, box with through hole PASS); stage C DONE (11.9: Stitch2D loop, zero-width
  pairs, Surfer binary tree curve writer, ifk_silhouette_run, ifk_cli --silhouette; end-to-end box / cylinders / sphere /
  box with through hole kept as child: ALL PASS). Silhouette Boundary kernel ported end to end; not checked against
  Mastercam (N11-5), commands stay greyed, IF-1 open. Left: oracle, mcmsurf chains (FUN_180232540), CSpinBdryArcFitter,
  MCCE offset check, make_surf_polygons (IF-1), Surfer::ReadFile call order.
  2026-11-12 IF-1 / N12-1 (interfacial.md 12): wr_stl -> surf_to_stl ported (viewer/ifk/ifk_surfpoly.c, ASCII STL text
  with MSVCR120's %f) on plm_mesh = make_surf_polygons for untrimmed NURBS (kind 0); DLL oracle tools/peloader --stl /
  --crtf (msvcr120.dll's own sprintf), tools/tests/ifk_surfpoly_oracle.sh (533 parts: 1060 / 1066 runs byte-identical, the rest 4 degenerate surfaces; %f same
  as msvcr120.dll on 2.68 M values) and ifk_surfpoly_test.sh
  ALL PASS. 2026-11-12 trimmed surfaces (kind 10 over a kind 0 base) ported (interfacial.md 12.8, viewer/mcpartline_trim*.inc):
  KINDS=10 oracle 822 / 846 corpus runs byte-identical, 14298 surfaces identical, 36 refused, none different; self-test
  with 6 synthetic trimmed surfaces. Left (NOT PORTED): the trim repair FUN_180586a50 / was_bad_trim_found (30 corpus
  surfaces: TUTORIAL 9, CURVE 5 AXIS SURFACE EDGE ...), the other kind 10 refusals of 12.8, kinds 1 2 4 6 7 8 and kind 10
  over them (1305 over kind 1, 391 over kind 2), degenerate surfaces (stale stack values: NOT DECODED), solids (Parasolid's
  PK_TOPOL_render_facet: third-party, not decodable here) and selected solid faces (ps_face_to_mc_surf, Parasolid),
  polygon meshes, binary STL; wiring into the app.
- N12-3 Turn Profile / Silhouette oracle: DONE 2026-11-12 (interfacial.md 13). `peloader tpiftools.dll --tpif spinsil|silbndy`
  runs Mastercam's own chain (tpiftools -> IF*.dll -> interfacial*.dll, real MFC120 / MSVCR120 / MSVCP120 from
  <windows> read only) the way mckernel does; the vendor security step runs unmodified and passes (GetCurrentHwProfileA
  answered like Windows). tools/tests/ifk_oracle_test.sh: 60 / 60, 400 / 400 and 600 / 600 random cases byte-identical
  curve files or the same fault / error (Turn Profile: cone / sphere apex fixed). Port fixes: walk-end union roots,
  EdgeQuadtree groups, pool address order (ifspinsil + interfacial11), Shell2D+0x68 commit / rollback, the NULL-vertex
  fault. Left (not decodable): pool blocks beyond 1000 records are assumed at increasing addresses (the heap's choice;
  seen differing once without output effect). Commands stay greyed: IF-1 (kind 0 done, trimmed surfaces / solids left), mcmsurf chains, arc fitter.
- N13 Turn Profile / Silhouette Boundary, the last Mastercam-side steps (interfacial.md 14, 2026-11-12, branch
  worktree-agent-a59d4620b6a5d421a): dialogs decoded (mccad 0xc14 / 0xc16: fields, defaults, hmmSiluetBndyDat mapping, run
  paths); HBE -> curves / chains FUN_180232540 ported (viewer/ifk/ifk_hbechain.c; oracle `peloader mcmsurf.dll --mcms`
  840 / 840 same structure, 592 byte-identical, rest = spline coefficient rounding of mcspline_fit.c); the HBE filter
  checked against the DLL (1000 / 1000 identical); FUN_18020c830 / FUN_18020cb90 ported (ifk_tpconv.c, 800 / 800); the
  offset check's bound ported (ifk_offchk.c), MCCECalcOffset's result NOT DECODED (question IF-2); CSpinBdryArcFitter
  decoded and ported (viewer/ifk/ifk_arcfit.c; oracle `peloader mcmachinedef.dll --arcfit` 3800 cases, 0 DIFF, byte-identical
  with msvcr120's libm; parts with solids NOT DECODED). Commands stay greyed; the wiring list is interfacial.md 14.8. Left: IF-2, BreakAtMidpoint's
  helpers (14.6), Slice (slice_sel_surfs_with_a_plane), the Parasolid fitter path (out of scope), views other than Top
  (ported, not oracle-checked), make_spline_coefs bit-exactness, chain_ignore_depths' run-time source.
- Main session: bbox_cyl_pushpull investigation (done: explained, see below); merges.
Rules: no improvisation (cite decompile), Mastercam default rule; open questions go to "Waiting on the user" below;
Ghidra only under `flock ~/mastercam-re/ghidra.lock`, builds only under `flock ~/mastercam-re/build.lock`.

## Where we are (2026-11-09, end of session; branch toolpaths2, merges up to 5e4562f, nothing pushed, nothing running)
- Last round: the user's list "lets get 1 through 5 working". Only part of it generates toolpaths:
  1. Pocket types: Constant Overlap Spiral and Facing generate. Island facing, Remachining and Open pocket not attempted (the
     work stopped there, nothing blocks them). Still refused: Facing with finish passes, roughing angle or chained entry; Morph Spiral.
     Stored BLOCK op stays refused (Keep tool down finish 0x126a); its helix centre does not match. (0x126a ported 2026-11-12, K: BLOCK generates.)
  2. Stock Model: stored ops are read only. Generation, Restmill and the 3D rest options stay refused (closed Interfacial kernel).
  3. Flowline, Restmill, Hybrid, Leftover, Parallel Steep / Shallow, Constant Scallop: nothing ported, sizes in surf_classic3.md 8.
  4. 3D accuracy: half tolerance on HST ops (FUN_18006dd68), Waterline contact angle filter (FUN_18040b6f0). Raster
     PARALLELSTEEP is the only clear gain. Inch Waterline cut length about 10 % short, shallow-floor rings still NOT DECODED.
  5. Contour: several result rings and near-180-degree corners done. General 3D contour and Subprogram not ported.
- Also done before that round: Contour Remachining with gouge check and the Entry / Exit combo; Extrude's target search (step 6,
  extrude.md 1.1; not compared with real Mastercam; the user's failing second hole was not reproduced from its log, so the log
  now prints `target search:`).
- Checks on the combined build 5e4562f: Contour 149/149 (median 0.004, worst 0.010), units ALL PASS, solid_compare 2/83 (ex_save /
  ex_save_edit, PROJECT-FORMAT 2 line, not from this work), op_compare 50/545 = baseline 46 + the 4 references below.
- Open questions are at the end of this file, under "Waiting on the user".

## Where we were (2026-11-06, end of session; branch toolpaths2 at a5b0366, nothing running, no claude worktrees)
- Checks at a5b0366: wf 0/225, srf 0/37, note 0/32, draft_ui OK. Earlier this session: units ALL PASS, nesting job 125/125
  (seeds default / 29 / 31 / 37), nip 67/67, rect 179/179, roundtrip 204/205 (NAKTO op 3 = Area Mill core roughing from
  outside, NOT DECODED), tool_compare 76/226 (same as the baseline before the merges, not investigated).
- Done this session (2026-11-05 / 06): nesting TrueShape glue, Delete (per-instance records), Details (rpx report), trims,
  level visibility, chains in any view, Esc (nest_ts_cancel via queued input); refusal of parts newer than 2018 (FV-1 / FV-2,
  MCAM_REFUSE_MAJOR); soft locks in every function panel / dialog with their decoded clearing points (fixed: a typed line
  length did nothing); radius zeroed at the commit, Simple surfaces made at once, Arc Endpoints / Arc Tangent candidates,
  Line rubber bands, Block / MFC lock buttons, Point Dynamic Along; mcce_dyn.c tess-cache use-after-free; oracle.py record
  types through fileop. Decisions NS-2, FV-1, FV-2, PJ-1 in user_decisions.md. X9 parts verified to open.
- Waiting on the user: the path of any X9 part that fails to open.
- DONE 2026-11-07 late (D-3, worktree branch of toolpaths2): Dynamic links in the bUseCtourGuide = 1 branch (connectors 4 / 5,
  strategy 5, link smoothing FUN_18004a070 / FUN_180049950 / FUN_180045c40, self-crossing test / loop removal) made the default,
  islands grown one by one (mcce_grow_islands); route() and arc_line_arc decode fixes; connector unit oracle
  tools/tests/mcce_ct_oracle.sh (peloader --ct). Dynamic oracle 0.204 / 0.546 -> 0.194 / 0.643 (ops 3 / 51 / 42 worse: the
  polygonal region sets fail FUN_1800458c0's 1-degree test, see mcce_port_plan.md handoff). Needs the user: keep the default
  or MCCE_CTOURGUIDE=0 until exact region sets. ANSWERED 2026-11-11 N11-2: keep the new default.
- DONE 2026-11-07 (user: yes to porting the greyed Trim / Break options): Break mode of Trim Break Extend (all 7 types) and Trim
  Many, Trim Many's Opposite side, Break Many's Create lines / Tolerance / Exact / Rounded / Keep / Blank (Blank undoable + saved as
  sel bit 0x100) - from new mccadutil dumps (trim_123, FUN_180049560, FUN_18004e810, FUN_18004c290..., formats/wireframe.md
  "Break mode"); 21 new wf scenes (trim_brk_*, trimmany_brk / _opp, breakn_*). Follow-up the same day: FUN_18005fa20 decoded in full
  (Trim 3 entities' break exact), the original's record kept by the piece Mastercam rewrites (mod_pair; every one-piece trim too),
  Break Many live (codes 4-9 rebuild, Esc commits) and on splines (creep / break_spline_const_error). Open: Break Many Tolerance +
  Create curves on a spline (break_spline_arcs biarcs + FilterEntities -> mccore FilterChains, the Filter command) - left as it is.
- Open, NOT DECODED / not ported: Point Dynamic with Along locked before the pick, Point Dynamic Reselect, Block re-asking
  a picked size; Line Endpoints Tangent mode; nesting Sort / Customize / Drag, report images, Nesting.xml writing, chains on
  a non-existing view plane, output when the Cplane is not Top, Level Manager main-visible check boxes; note hover speed;
  the 76 tool_compare differences; contour leftovers (Remachining, 3D contour, Tab Cutoff, Subprogram, MP spindle override,
  arc filter, Infinite look ahead); re-bless the 45 old screenshot goldens; unmapped icons.

## In progress
- 2026-11-08 Remachining: Lead In/Out gouge check ported (FUN_1801c46f0 / FUN_1801c3d70, contour_remachining.md), hand-worked tests only; the combo follows Mastercam's order (Ramp, Remachining, Oscillate).
- 2026-11-08 Extrude target search (FUN_1800d8d70, extrude.md 1.1 step 6) ported: cuts drawn on a face aim into the body. Touching = no clash is an inference (PsClashTest type 0); no real Mastercam comparison. Left: Automatically determine operation type (FUN_1800da050). `ex_save` / `ex_save_edit` references still lack the PROJECT-FORMAT 2 line (not from this change).
- CAD import (2026-11-08, worktree branch of toolpaths2, formats/cad_import.md, tools/tests/cad_compare.sh): File > Open of DXF (entity mapping from mcautocad.dll: points, lines, circles, arcs, ellipses, LW / 2D / 3D polylines, splines, INSERT), STEP (OCCT reader; solids as imported BRep solids: shaded, chained, 3D drive, saved in the .mcamui project; not writable to a Mastercam part: the save warns), IGES (OCCT reader, surfaces and wireframe, never solids as in Mastercam). Open: File > Merge of CAD files, the Options dialogs (500 / 1500 / 701) and DWG.MSK / IGES masks, DWG, binary DXF, text / dimensions / hatches / 3D DXF entities (skipped and reported), STEP / IGES file colours and levels, repair / stitching, a Parasolid XT writer for imported solids.
- Notes (2026-11-05, worktree branch of toolpaths2, formats/drafting/notes.md): part notes / labels / leaders as entities (display,
  pick, delete, undo, attributes, byte-exact save, memory-table writer), Drafting > Note Single / Multiple, the creation API
  `viewer/draft_note.h` (`mcam_note_create`; Geometry Nesting's sheet-name note uses it, its part labels are not ported). Next: labels and leader-only notes (CalcLabel's leader branch, add_a_leader,
  df_adjust_ldrs; FUN_18003caa0 / FUN_1800408f0); editing a note (dialog with DAT_18142cb14, FUN_1800457f0 drag-edit); window
  selection / Transform / Copy-Paste / Analyze of drafting entities; dimensions as entities (selection / delete of part D_ID records: DONE 2026-11-29, branch dim-select-delete, formats/drafting/dimensions.md);
  Load File / Add Symbol / Properties of dialog 452; which FunctionPanel button posts ids 23 / 24 / 25 (the panel is greyed during Note meanwhile, NT-2; notes.md 5.4).
- Geometry Nesting (2026-11-05, formats/nesting_addin.md §12): the property sheet / Configuration / Results, Add rectangular /
  chained parts and sheets, both engines (bit-exact ports), the write-back with undo, Optimized pairs, the sheet-name note,
  Results Copy / Copy Blank, scenes xf_nest_*. Next (each decoded / scoped in §12): part labels (get_ext + the label TrueShape
  run of FUN_180041d00), .nstx sessions / Save-Load defaults (86 [PARAMETERS] keys: a full CParam block; the .defx data folder
  is a user decision), groups / user clusters (FUN_180074fb0 NOT DECODED), multi-select lists, trims, reports, Details / Delete
  / Sort / Customize / Drag / Preview. Level names on OK: done 2026-11-05 (the level table, mcam_load.h).
  TrueShape glue review (2026-11-05, formats/nesting_engine.md §9) done: the DLL's C++ catch blocks (gen/eh.py), message
  arguments (gen/vaargs.py), cvt64 / pointer-cast generation checks, tmpnst cleanup, resource release on ts_fatal, per-sheet
  run arrays. Open: Esc during a run in the app (the engine hook `nest_ts_cancel` exists; the run is synchronous on the UI
  thread - needs an event-loop decision).
- Surfaces tab (branch `surfaces`, formats/surfaces_tab_plan.md, decisions S-1 / S-2): groundwork done (surfaces are entities: pick,
  highlight, delete, undo, save, project), Normals > Change and Create > Revolve live; mcsurf_build.c = put_surf_in_db's header fields
  (corpus-checked) + the line / arc / NURBS-curve -> NURBS and revolve conversions. Next: Extrude / Draft / Loft / Flat Boundary
  (decomp/surfcreate/create_cmds.c), then Normals Set / Orient, Untrim, Remove Boundary, Split, Offset, then From Solid (OCCT).
  Normals > Set, Modify > Untrim, Modify > Remove Boundary DONE 2026-11-17 (branch worktree-agent-aab335cc2a38c285b, cui_srfedit.c;
  surfaces_tab_plan.md "D."; refused / NOT PORTED: Untrim on non-NURBS or knot-regenerated bases and ratio >= 1000, Remove Boundary
  of an outer touching the base range (FUN_1808abe50); surfaces used by operations follow through tp_substitute_ent, decision S-9). Orient (Ma* coedge library), Split
  (FUN_180317570, make_constant_spline, trim_surf_to_cons) NOT DECODED, greyed.
  Create > Offset (OffsetSurfaces) DECODED + PORTED 2026-11-18 (branch worktree-agent-a08eb39b79019d4bc; surfaces_tab_plan.md "D. Offset",
  decomp/surfoffset/): offset_a_surface records (kind 8 + the trimmed copy), Copy / Move (Move blanks the original: delete_ent(.., 1, 1)),
  distance changes in place, Single flip / Cycle / Flip with the arrows, one undo step; scenes srf_offset_*. Open: Calculate and the
  analysis after a single flip (MinMaxPrincipalNormalCurvatures over GenGrid(chord) = TessellateUntrimmed's chord mode, not transliterated;
  greyed), the 0x8000 attribute events, the distance validator's limits; no DLL oracle of offset_a_surface's record yet (peloader: needs
  the DB stubs get_ent_from_eptr / put_surf_in_db / store_ent).
  Simple > Block / Cylinder / Sphere / Cone / Torus, Create > Flat Boundary, From Solid, Loft (Ruled / Lofted) DONE 2026-10-28 (Loft open: make_spline_coefs_closed, surface types 0 / 1) (surfaces_tab_plan.md "B. Simple"; the radius / height / corner picks decoded; open: the
  axis Line / Two points modes, the solid preview).
  Create > Draft and Create > Extrude PORTED 2026-11-17 (branch worktree-agent-a4f5fddf971b042b2, surfaces_tab_plan.md "C. Draft" /
  "C. Extrude"; scenes srf_draft, srf_extrude*). Open: Draft's Plane mode (get_plane_info / surf_slice) and the drafted-spline
  approximation FUN_1802647b0; Extrude's spline profiles, Axis Line / 2 Points, both directions with a taper (rm_ccomp_pock refuses the
  toggled-ccw bound; decision S-4); v_z_3d = (0, 0, 0) applied to view_k / eval_draft (decision S-3). Swept: decode
  started (surfaces_tab_plan.md "C. Swept"; the Ma* sweep classes in mccore NOT DECODED).
  Gaps filled 2026-10-28 (surfaces_tab_plan.md "Gaps filled"): exact NURBS derivatives, trimmed extents, spline profiles, the revolve
  arrow, window tests, Transform of kinds 0 / 1 / 10. Open: Copy / Paste, Analyze, AutoCursor, Bounding Box extents of surfaces, the
  curve-dependent kinds' Transform, a general-selection window (no entity type has one yet).
  Modify > Trim / Extend (2026-11-17, branch worktree-agent-a2cd0ddd2b8f13dcc, surfaces_tab_plan.md "E.", formats/surfaces_trim_decode.md):
  Extend PORTED for NURBS surfaces (mcsrfext.c + cui_srftrim.c G_SEXT; peloader --ext oracle 580 / 582 identical, scene srf_extend);
  NOT PORTED: Extend To plane / trimmed surfaces / other kinds / op substitution.
  Trim (2026-11-17, branch worktree-agent-a8054b51bc057f690): the Ma face-trimming core ported (viewer/mcsrftrim.c; peloader --trim
  oracle 203 / 209 + 241 / 242), Trim to Surfaces ported (kernel --trimss 118 / 141, the rest the surf / surf march; command G_STRIMS,
  scenes srf_trim_surfs / srf_trim_surfs_checks), Trim to Plane's build done but its button greyed until get_plane_info (S-11; scene
  srf_trim_plane through the test step trimplane), Trim to Curves NOT PORTED (~9 900 lines). Open: questions T-1..T-4
  (surfaces_tab_plan.md "E. Trim"); the surf / surf march differences on edge-tangent pairs (mcsrfint.c); Reselect buttons; unclamped
  regenerated-knot NURBS (mi_regen_knots).
  Surf / surf march + knot regeneration (2026-11-17, branch worktree-agent-a8e61ad47e05a14ae, surfaces_trim_decode.md "The surface /
  surface march matched to mccore"): EvaluateSrf (Bezier patches), PointMinDist, the hunting grid (GenGrid / TessellateUntrimmed),
  GetClosedInfo, GenCrvPoints fallback matched; march-level oracle (peloader --trimss/--trim TRIMSS_TRACE + ssmarch_cmp.py): every
  computed step identical on 792 / 792 fixed cases. MaNURBSurf DB constructor + knot regeneration exact (mi_db_knots; peloader --nbsdb:
  1969 records + the Simple Cylinder identical); the Trim command no longer refuses unclamped surfaces. Open: the trim-core differences
  after an identical march (TrimToLoopsNew / GenUVKeepPoint / part-loop facets; ~6 + 6 + 5 + 2 cases), MaCurve::BinaryPointsAtTol
  (iso_hunt) and GetEdgeInfo (is_edges) still approximations (18 regenerated-surface plane seeds differ), mcsrfcrv.c pm_tess, Curve
  Slice / Curve at Intersection loaders without the DB constructor, Simple Cylinder trims (DLL and port both > 60 s on several pairs).
  [All of these done 2026-11-17 (branch worktree-agent-a7c97f289ddaf4224, surfaces_trim_decode.md "The trim core matched to mccore"):
  trimmer-level oracle (TRIMSS_TRIM Z lines, tools/tests/trimcore_cmp.py); the four fixed sets identical in every trimmer step and output
  (0 / 209, 0 / 209, 0 / 242, 0 / 242, 0 / 60, 0 / 81) and in every march evaluation incl. the plane seed search; TRIM_DBCTOR sets incl.
  regenerated surfaces 0 / 594 planes, 0 / 90 pairs; BinaryPointsAtTol + GetEdgeInfo checks exact; Curve Slice / Curve at Intersection
  through the DB constructor; mcsrfcrv.c's hunting grid = GenGrid for NURBS; CurveFit's stale hunting points reproduced (the cylinder
  pairs' fitted curves = the DLL's). Open: IsSmooth / GetU/VListAtSlopeDiscontinuities (mi_pieces: iso-tangent approximations, the DLL's
  flow-line NURBS HasSharpNodes not ported), TessellateUntrimmed mode 0 (flow lines by chord height still pm_tess), the surf / surf seed
  search's evaluation order of the second surface's edge info vs its box (seeds identical), mcsrfcrv.c Curve All Edges' own loop
  normalisation (division, not UVTransform).]
  Extend Trimmed Edges ~4 500 lines (MaTrimmedEdgeExtend, MaPolyLine::Offset). Decisions S-10..S-13 (user_decisions.md; was E-1..E-4 in surfaces_tab_plan.md).
- Nothing running (2026-10-27 end of day). Master is clean: the full regression run_m27b (tolerance constants + XT pass 2)
  finished identical to the blessed baseline (op 0/406, stockplanes 0/125, scenes 1/46 = the clock shot, every oracle unchanged).
- Next (agreed with the user, not started - the two agents were stopped before writing anything):
  - Surfaces tab (all greyed today): A) groundwork for new surface records (session, display, undo, save as SURF_ID via
    put_surf_in_db) + Simple (Cylinder / Block / Sphere / Cone / Torus) + Extrude / Revolve / Loft / Draft / Flat Boundary;
    B) route Surfaces buttons by FT name (BUG: Surfaces > Offset matches the wireframe Offset label and runs it), Normals
    (Change / Set / Orient), Untrim, Remove Boundary, Split, From Solid; later Trim / Extend / Fillet / Blends / Fill Holes / Net /
    Fence / Sweep.
  - Drafting leftovers: Smart Dimension (its state machine, determine_hvp, FUN_1800442d0), Ordinate Window (dialog 2533 + set
    builders), the panel Mode change, '~' formatting pick; Align reproduces 20 / 60 CAVITY positions (create.md 9).
  - Thread Mill new-op clearance 50 mm: as Mastercam (user rule 2026-11-04, user_decisions.md).

## Done 2026-10-27 (session master-cam-reverse-04)
- Engrave: spline text chains (E_SPLINE, brk_spline_const_err, 9e78634); app path oracle recorded. Left: the engine port's
  vertex-density sensitivity (coaster op 2 16 / 17 passes).
- XT -> OCCT translator: pass 1 b5384b5 (24-byte h fields, cone / sphere / torus / offset / rolling-ball blends / intersections;
  343 / 821 solids) and pass 2 e54ffbc (tolerant edges, sheet bodies, swept / spun, periodic B-splines, speed; 449 / 821).
  Left (xt_occt_fixes.md 8): B-surface extension (13), fits > 10 um (8), RIB CUT / HS AREA (3), schema 28101 skipped (172).
- Drafting tab: Horizontal / Vertical / Parallel (41b25dc), Circular / Angular / Baseline / Chained / Tangent / Perpendicular / Point
  and Ordinate Horizontal / Vertical / Parallel / Add To Existing / Align with the shared drafting pick (merge 854d7a9).
- Thread Mill: Mastercam's bnci_threadmill ported (050624c), 307 / 307 NCI records; B8-6 was an oracle unit bug.
- Units: one IsMetric rule, File > Configuration units switch with the scale question (merge 854d7a9); system tolerances from the
  configuration items 1000-1008 / 7004 and ops after a switch per Mastercam (7d283bb); the uncited tolerance constants traced to
  the system tolerance, Analyze used the chaining tolerance (49591ae).
- Fixes: defaults loaders thread-safe (the op dialog's worker thread) and drafting on a new part metric (fa49bd4).
- Tests blessed for the intended units changes (91a8960). Oracle results recorded in tools/tests/oracle_history.tsv.
## Next in the main tree (after the dirty-op work)
0. (DONE 2026-10-24, branch `medax` at 81178b9 merged into master on top of dec2, formats/opdlg_port_audit.md 21) **Medial axes:**
   POCKMDL for Minimize tool burial (Q3), the CalcMedAx port and the Dynamic entry methods 1 / 2 / 4 (Q4); helix centre behind
   MCCE_MEDAX=1 (default off). Left: 2D engines below.
1. (DONE 2026-10-24, formats/opdlg_port_audit.md 20) **Decisions batch dec2** (user_decisions.md 2026-10-24):
   - Q1 remove the Dynamic first-record plunge (rebaseline the 37 Dynamic ops after the NCI check);
   - Q2 "unverified" note on Peel / Dynamic Contour;
   - Q5 Peel "nothing to cut" + the 0.17 mm wall case;
   - Q6 honour the stored arc filter flag;
   - Q9 fix the stored XZ arc read;
   - Q29 cutter comp Control only;
   - Q30 D<tool#>;
   - Q32 refuse stored control-comp toolpaths.
2. (DONE 2026-10-24 on branch `defs`, formats/opdlg_port_audit.md 22) **Save parameters to defaults file** (Q19; pristine copy, dated
   backups, ours "Reset defaults file to original" / "Restore a dated backup") and **Preview toolpath** (Q20). Left (NOT DECODED, refused
   with a message): ConvertFile (older defaults file), delete + append (oplib_save / FUN_1800697e0) for a version mismatch or a missing
   op type, the X9 -> 2017 op struct update (so stored ops of the user's .mcx-9 parts cannot be saved as defaults - decision S-D1).
3. **Follow-ups the user accepted on 2026-10-24** (user_decisions.md):
   - S-D1 DONE 2026-10-24 (opdlg_port_audit.md 22.8: X9 op update + the delete + append branch);
   - D2 port Mastercam's feed / speed NCI patch;
   - N1 ask before overwriting an existing NC file - DONE 2026-10-26 (align_status.md). Started 2026-10-24 (decomp/n1/): the Post dialog is mcpost.dll CPostDlg
     (mcpostres dialog "Post processing": NC / NCI file checkbox + Overwrite / Ask radios); OnInitDialog / OnOK map post_settings
     (mccore global 0x1812ab000, filled from the control: CCNCControl::GetPostSettings, mcmill FUN_180023fa0 l.26246) bytes
     [0] NCI save, [1] NCI radio (1 = first button), [2] NC save, [3] NC radio, [6] / [7] / [8] / [0xc] / [0xd] other options;
     the NCI file's prompt is mccore FUN_1800a1800 (mccoreres 7277 "File already exists, overwrite?\n%s", caption 5028);
     batch posting (CBatch::PostSelOps FUN_180023500) uses [7] / [2] / [6] + edit_filename. Left: the interactive post's use of
     [3] (FUN_180023fa0 packed copy local_cab8), the radio order in the dialog template, the control page offsets of
     GetPostSettings;
   - SIM1 read the user's MastercamSimulatorDefaults.xml, read-only.
4. **Solids tree / OCCT integration** (Q34, below).
5. Later: M2 / M3 Dynamic entry methods 4 / 5 (FUN_18015b2e0 / FUN_18015c370, FUN_180132200); N3 drill canned-cycle NCI
   records (bnci_drill 80 / 81 / 82).

## Queued
- NS-10 (2026-11-19, after the current integration and Engrave work): Dynamic Contour bit-exact march - buckle-v6 chain 6 stock 0.5
  (D 6, depth -3) parts from mcce.dll at commit 401 on a boundary graze decided by last-bit differences. Start: port FUN_18003e2f0's
  ramp split (l.37755-37790: FUN_18006f1c0 walk + FUN_180147a60 section) in the DLL's arithmetic (zprofile), then chase the next bit
  difference with MCCE_TRACE_PREC=17 commit lines / MCCE_DEBUG=4 records. Handoff: formats/mcce_port_plan.md 9.y (branch hs-steprule).
- **planes / stockplanes goldens stale (2026-11-12, formats/planes_archive.md 7.1)**: 30 / 43 and 16 / 125 differ already at fd4aed0 (PROJECT-FORMAT line, GEO order, Tab Cutoff greyed; the N9-27 pl_open_* scenes never blessed). Review each and re-bless; the wf / srf / chain / solid suites do not cover these.
- **Transform tab leftovers (2026-11-05, formats/wireframe.md "Transform")**: Roll's "Select an arc" (721: the roll origin / view V for a
  Cplane other than Top and Matrix33 AlignAxis / IsValid / Plane::CalcAndTransform not ported), Roll Type Splines (make_spline_from_pts /
  create_nurbs_from_points: no spline fitting here), the Roll cylinder outline and Ctrl seam split; Distribute's box reference lines and the
  edge pick 1251 (XfSaveReferenceLine's other arguments NOT DECODED); xform_del_duplicate (config 10019, off in the user's configuration:
  needs del_duplicate = Home > Delete Duplicates, not ported); AddMCView for an arc rotated / mirrored into a plane no view has (needs new
  planes saved with the part); the WfMgr hover highlight of Remove Item; prompt 3930's string (MFC resource-chain order).
- **Units (formats/units.md, branch `units` 2026-10-27)**: the switch (File > Configuration's Current: combo, `units:` step) and the
  IsMetric() helper are in. Left:
  - drafting (other agents' files): cui_draft.c `dr_metric` and scene.c draft_build's config 15007 to use `mcam_is_metric(&F)`;
  - DONE 2026-11-05 (formats/wireframe.md "Transform"): splines / surfaces scaled on "Scale current part". Left: solids (sld_xform_solid: DONE 2026-12-03 sld-xform-edit except a non-uniform scale, SXE-1..7)
    and sld_scale_sldBodies on "No" (this program's solids are Extrude features);
  - the "Units / All settings" prompt on open (CCfgChgDlg, mccoreres 1112) and the Units-only item list; other configuration files
    (Open / Save / Merge, the remembered per-units file);
  - wireframe panel values: per-units defaults + stored keys instead of RegisterVariable's ratio conversion of the session value;
  - DONE (branch `unitstp`, units.md 8 / 9): the system tolerances 1000-1008 + 7004 read from the current configuration (McSysTol),
    re-read on a switch / open; ops after a switch decoded (not converted; dirty only via the scaled geometry). Left from it:
    surf_step_chord_dev (1007) has no reader yet; the uncited 5e-5 / CAM_CHAIN_TOL sites listed in units.md 8 (cam3d_srough.c `tol`,
    cui_analyze.c, draft*.c TOL); File > New's ReloadConfiguration (init_db) and an open in other units do not re-read the front
    end's other configuration items; the save of an op computed in the other units is refused (Mastercam keeps its old NCI and
    1016 +0x44: write gen_units there); drill points made here are not associative (not scaled / dirtied by the scale);
  - cam_defaults_base's mm-only built-in values (used without a defaults library);
  - a saved part's copied records keep their old +0x4d units stamp.
### From the defs branch (opdlg_port_audit.md 22.6)
- DONE (22.8): the X9 -> 2017 op update and lib_save's append / lib_delete. Left: ConvertFile; init_operation_db's branch (redo_op_idn);
  lib_delete's reference counts (header +0x6c >= 1 / ASSOC 2 records - not in the shipped files).
- How Mastercam resolves a relative OpDfltsFile ("Ops\\Mill_MM.mcam-defaults", file_exists(path, 1)) - ours falls back to the reader's file.

### Solids tree to Mastercam's level (OCCT integration, occt_xt.md section 7, solid_history.md)
1. DONE 2026-10-24: the stored history of the part's solids in the Solids manager (mcam_load keeps each solid's ops block,
   formats/mcamui_dialogs.md 4). Left: Toolpath op names (sld_get_toolp_name), dirty / invalid overlays, tool solids of Boolean ops.
2. Move Extrude onto OCCT replay.
3. Save new solids (XT + history) into the .mcam (mcam_write.c), and keep the history block on load (mcam_load.c).
   This needs a real Mastercam 2017 open test of proof files A-D on Windows (occt_xt.md section 6).
4. Solids manager items, all greyed today:
   - Regen Solid, Remove History, Suppress, Highlight / Auto-Highlight, Rename, Duplicate, Attributes, Check,
     Recreate trimmed bodies;
   - rollback with the stop-op marker, drag to reorder features;
   - dirty marks on solids.
5. Decode Boolean / Fillet from sample parts, then the remaining Solids / Model Prep commands.
6. Related:
   - Build the Surfaces tab.
   - Fix Surfaces > Offset starting the wireframe Offset (needs a guard like Extrude's in mainwindow.cpp).
   - Replace the xt_mesh.c display mesher with OCCT's (it is wrong on 30 buckle solids). **DONE 2026-12-10 (branch solid-mesh, see the top).**
   - Fix xt_parse.py:82 (unknown node on about 17 sample files).

### Contour to 100 % (user 2026-10-28; formats/contour_100_plan.md)
- 2026-11-08 MCCECalcContourOffset port handles open chains (Retrace, forward-half pieces) and the one-closed-piece input split; Contour uses it for open chains, with look-ahead off too (branch work: D-4 / D-5 record closed chains only, needs the user's word). Left: the boolean for several result rings (corpus 3), FUN_1800cb710 beyond a retrace, FUN_1800cd350 tiny pieces.
- 2026-11-08 Pocket Constant Overlap Spiral (method 1, cam2d_pock_ovlp.c, mccore-pbmap oracle, BLOCK NCI cutting records exact: decompile-vs-NCI ring-closing record conflict flagged) and Pocket type Facing (no stored op: pk_face_*; combo 2101 selects it, its panel 3002 is not wired) done. Left: Island facing, Remachining and Open pocket refused (formats/pocket_engine_b6.md "Constant Overlap / Facing"), Facing panel 3002 wiring, Facing finish passes, the Keep tool down finish (0x126a) refused which also stops BLOCK from generating in the app.
- 2026-11-08 MCCECalcContourOffset port is the default for closed chains (D-4), gap closing / tail / loop removal in; Infinite look ahead off live for closed chains (D-5); Horizontal Area live with seven extra pockets (T-4). Next: open chains (FUN_18011d800 Retrace, FUN_1800cd350 end caps, FUN_1800cd7e0), the 23 of 781 corpus refusals left; then Remachining and general 3D contour.
- 2026-11-08 MCCECalcContourOffset partial port (viewer/mcce_ctour.c, closed chains, DLL oracle 0 mismatches, MCCE_CTOFF=1 off by default, formats/mcce_ctour_offset.md lists the remaining kernels: open chains, loop removal, gap closing, tail).
- Tabs (2026-11-04): automatic, manual (Position...), Full tabs, square point (make_geo_tabs) and the TP kind 30 write done; left:
  the writer's Ramp branch ported (Full + Ramp; a ramp whose carried height at an entity end leaves the move's line is refused -
  keeping the ctour entities through chain_offset would lift that), the square-point spline walk (needs length_ent / proj_pt_on_ent for splines). Overwrite edited tabs
  ported (per-tab values + edit_operation's rewrite, 2026-11-04); Infinite look ahead off refused (MCCE flag 0x20000 NOT DECODED). Chains in chain-number order (all op types). Accuracy: all 149 stored contour ops within 0.05 mm
  (exact corner start, lead gouge check). Then:
- 2026-11-04: Tab Cutoff (after each / after all chains), Ramp contour (Angle / Depth, closed chains), Oscillate (Linear), 3D types on
  flat chains done. Ramp/Oscillate leads (FUN_1801fcc30) and Multi Passes done. Left: (Ramp open chains / Plunge / One way and Oscillate High
  speed done), Remachining (FUN_1800550c0 + rest material), 3D contour (3D chains), Tab Cutoff as a separate op (opcode 0x82),
  (Use entry / exit point + point chains done 2026-11-04); post-side
  (as Generic Fanuc 3X Mill.pst, user rule 2026-11-04): Subprogram, MP spindle override, coolant aux; arc filter smoothing; Infinite look ahead off.
- 2026-11-07 "full contour options" (contour_100_plan.md 3): DONE 2D chamfer with Control / Wear / Reverse wear, Ramp / Oscillate with
  them (the lap writer's cc codes), Multi Passes spindle override (decoded: Mastercam writes nothing for it - live, no refusal); Tab
  Cutoff with Wear / Reverse wear now refused (its codes by record not placed). Left, each with what was found (plan 3): Remachining
  (mccore pbmap engine + rest material), 3D contour (connect_3d_moves; FUN_18005ef90 read, no oracle), Infinite look ahead off (MCCE
  0x20000), Subprogram (NCI 1018 / 1019 read; FUN_180045770's sub form + the post side), Tab Cutoff op 0x82 (dependent op creation
  FUN_180044170 read), Smoothing (PointDistribution_3D FUN_18093bcf0 located), Full tab over the path start, the ramp-tab / spline
  leftovers, Tab Cutoff with Control (bVar22) / Wear codes; Home / Ref. Points stay per Q16; the greyed pages.
- 2026-11-08 Remachining: ported (source 2 / 0 / 1, leads, dialog 2999; formats/contour_remachining.md status), real mccore.dll oracle 350 cases / 0 mismatches. Open: gouge check on Remachining leads (FUN_1801c3d70) not ported - refused.
- 2026-11-08: 3D contour (FUN_18005ef90 case) + Tab Cutoff op 0x82 done; connect_3d_moves case and tab edge cases left - formats/contour_3d_tabcutoff.md.
- 2026-11-08 MCCECalcContourOffset: several result rings and near-180-degree corners done (formats/mcce_ctour_offset.md 5.1 / 5.2): corpus 781/781, var 4800/4800, synthetic 17964/0/36. Left there: 24 self-intersecting inputs with several closed pieces (the real boolean FUN_180162010), 12 open-chain pieces within 1e-4 (FUN_1800cd350).
- General 3D contour (connect_3d_moves): NOT started; the record contents after the offset are read (formats/contour_3d_tabcutoff.md 1.1); no stored op can check it in the planes we run (5 stored Contour ops have chains not flat in world Z: 4 refused for their tool planes, 1 flat in its tool view).
- Contour Subprogram: NOT ported; engine side read (formats/contour_100_plan.md). Needs a user decision on the LinuxCNC form (M98 / M99, o-word subroutines, or expanded moves). No stored Contour op has it on.
- 2026-11-08 Tab Cutoff op 0x82 follows Mastercam: newest contour op / config 17028 n = defaults op, appended last, own dialog pages
  (3025), Paste / Edit Common / Tool Manager decoded (no child made) - formats/contour_3d_tabcutoff.md 2 "Follow Mastercam".
- 2026-11-08 Smoothing ported for Contour (line chains + lead arcs; chain arcs / rolled corners / other ops refused), Infinite look ahead off
  read but NOT DECODED for our offset: formats/contour_smoothing.md (section 5 = what is left).
- Batches: 1 Tabs (see above), 2 Multi Passes, 3 Depth Cuts, 4 Lead In/Out, 5 Cut
  Parameters, 6 Arc Filter, 7 Coolant, 8 Holder / Toolpath Type / Axis pages.
- Then: the Simulator holder (drawing + collision check; user said build it 2026-10-28).

### Simulation (Q33 approved; window done 2026-10-24 on branch sim, formats/simulator.md)
- DONE: Verify opens a copy of the Mastercam Simulator window (ubvs.dll WPF layout, labels, icons from the user's pack; the
  player run modes / stop conditions / speed / Move List / settings decoded from the managed code); our engine behind it.
- Open: the Options window (options.baml), the Simulator's Backplot mode, the greyed ModuleWorks features (simulator.md 7).
- Verify improvements:
  - DONE 2026-10-28 Compare (simulator.md 8): the tool window, bands, Options, Workpiece / STL target; our vertical deviation.
    Open: the 3D (non-vertical) deviation, Show Model, which entities MachSim sends as the workpiece;
  - DONE 2026-11-14 (user request "the cut area in yellow"; simulator.md 9): cut faces in the cut colour, uncut in StockColor. Decoded:
    Color Loop off -> Scheme[0] = Yellow #FFFF00 (UpdateColorScheme draw mode 12; not MillingFluteColor #DDBB00, the cutter's);
    Color Loop on -> per operation / per tool (ComputeToolColorIndex) Scheme[i % 12]. Color Loop button live; vfcolors test step.
    Open: the position bar's colour intervals (UpdateOperationSlider ColorIntervals), the Options page (Loop by / Loop colors),
    IsTheSameTool (ours: same tool number), which faces ModuleWorks counts as cut (ours: lowered cells + the wall on their low side);
  - solid, STL or cylinder stock;
  - holder collision check;
  - finer resolution for 3D finishing.

### Housekeeping
- tools/gen_opdlg_fields.py does not reproduce the hand edit of cui_opfields.inc's Canned Text lists (6548 3162-3165: flag 1); re-applied
  by sed after each regeneration - move it into the generator.
- golden_lib BLESS=1 with a custom scene list deletes golden files with prefix parts / proj (fix agent 2026-11-05).
- DONE (ef3f42b + e9a6f04, see M4): roundtrip buckle-v8 op 32 "invalid coordinates" heap-layout dependence; medax -Wuse-after-free.
- Note pick still rebuilds the notes document per hover; dragging re-renders all notes (needs a single-note path in scene.c).

### UI bugs (user reports 2026-10-25)
- DONE 2026-10-25 an extruded solid stayed drawn after opening another part: open_part (cui_doc.c) cleared the solids after load_file had
  uploaded the scene - now re-uploaded and re-fitted; solids_clear also drops the solids' edges. The right-click Mill toolpaths menu now starts the
  ported surface ops (Surface rough Pocket / Parallel, Surface finish Parallel, OptiRough, Area Roughing, Waterline, Raster).
- DONE 2026-10-25 Alt+1 etc.: the animation ran back and forth - each view input (main view + a second one) stepped the shared
  transition with its own clock (~210 ms apart); one process clock now (viewwidget.cpp). Test hooks: script step wait:MS, event F:mcfn:NAME.
- DONE 2026-10-25 Close (X): the prompt's close() ran inside closeEvent (Qt ignores the nested close); closeEvent accepts once quitting.
- DONE 2026-11-14 (user report "in mastercam when I hit escape does it unselect everything; in this it does not"; branch
  worktree-agent-aaf9f8986d8914440): Esc with no function running clears the general selection as Mastercam's idle pump does
  (main frame FUN_18026ad90 / COpMgrTree::PreTranslateMessage -> 0x802a -> CMastercamApp::Run -> mccore PumpPreSelection -> 0x8104 ->
  set_clr_sel_bits_all(0, 4, ..) + repaint; only with config 4001 Allow pre-selection on). formats/ui.md "Esc with no function running";
  core_ui sel_escape_idle, Qt MainWindow::escIdle; scenes misc esc_*. Left: the Selection Bar's Clear selection command 0xa012's
  handler, Esc in a floating pane (routing NOT DECODED). Regression (stopped at session end): misc 5/94 = master's 5 (rg_new17),
  the 4 new scenes pass; wf / chain / srf / solid / op / stockplanes / fileop NOT RUN yet on this branch - run them before merging.

### 3D toolpaths (hst3d_port_plan.md section 6)
- OptiRough:
  - DONE 2026-10-24: the ~8 mm outer band = the wall stock (record 0x13c0 / 0x13c8, hst3d_port_plan.md 6.6); tool containment;
  - DONE 2026-10-25: PosZLo / PosZHi (hst3d_port_plan.md 6.7); open: depth limits / stock-model range (record offsets NOT DECODED);
  - DONE 2026-10-25: Mastercam surfaces as drive geometry: NURBS + trimmed (hst3d_port_plan.md 6.8). DONE 2026-10-25 too: every surface
    kind (formats/surfaces.md), the surfaces' wireframe flowlines / outline, blanked wireframe hidden. Open: face picking on solids;
    the "Toolpath/surface selection" dialog; the gl_* shading settings' config keys; kind 4 / 7 untested (none visible in the corpus);
  - Core (machine from outside), Stepup, Zigzag, Skip pockets, cut-order optimisation, stock between levels;
  - save the op into .mcam.
- DONE 2026-10-25: classic Surface Rough Pocket (op 10) and Parallel (op 5) (formats/surf_rough.md 7 / 8). Open: mcmsurf's own High
  Speed pocket engine (the Mill_MM default op 10's method), run_mctutl_zcut, the parallel section / offset model, the gap motion types,
  the classic containment pick, thin wall / spring passes / facing, saving the ops; Radial / Project / Plunge / Restmill / Flowline /
  Contour; the classic Surface Finish ops.
- DONE 2026-10-25: HST Waterline (hst3d_port_plan.md 7). DONE 2026-11-08: contact angle filter FUN_18040b6f0 (hst3d_port_plan.md 7, inch ops 50..90 now generated; refused again by N9-2, generated again 2026-11-12 with the inputs decoded (task W); the 'arcs at convex rims' are Mastercam's lead arcs; open: FUN_1801344c0's tool layers), StepMachTolerance = 0.5 x 0x12a0 for every HST op. Open: ProfileSmoothing (Corner rounding), Add cuts, the linker. The extra low-level rings along shallow floors: rule NOT DECODED (plan 7 Investigation 2026-11-08).
- DONE 2026-10-25: HST Raster (hst3d_port_plan.md 8) and the classic Surface Finish Parallel op 11 (surf_rough.md 9). Use Z depths / Flute contact at the limits: DONE 2026-11-08 (plan 8). Open: the drop-cutter maths
  (CToolDropPos), Z-depth trimming, perpendicular fill, Down / Up Mill, the linkers.
- DONE 2026-10-25: HST Area Roughing (hst3d_port_plan.md 9): Area Clearance (the defaults' mode) decoded; Core = the same passes on a region
  open to the outside, kept inside the grown constraint boundary (measured). Open: Core's own pass region and FUN_1802ef450's trim without
  trim boundaries, Corner rounding (the loop smoothing FUN_180557f60), Add cuts, the inflexion levels (CZInflexions*), the Horizontal Area
  add-on (TP+0x475 = 2), the linker; the speed of area_mill_passes' 2e6-cell grid (about 15 s per level).
- DONE 2026-10-26: HST Spiral / Radial (hst3d_port_plan.md 10): line / spiral layout, parameters, pages 1338 / 1339. Open: no stored op to
  check against; the plan default far radius (Outer radius off), Spiral Zigzag, the Spiral / Radial linkers, the spiral pass joining FUN_18037dc90.
- 2026-10-26 "lets get all the surface icons working": the 12 greyed 3D gallery items.
  - DONE: Spiral, Radial (hst3d_port_plan.md 10), Scallop 2D plan (scallop.md 9; oracle p95 0.5 mm), classic Finish Contour op 15
    (surf_classic2.md 3; oracle: the 18 levels exact, p95 0.057 / 0.022 in), HST Project NCI / Curves (hst_project_hybrid.md 3), classic
    Rough Project op 7 NCI / Curves (surf_classic3.md 4).
  - DONE 2026-10-28 (branch toolpaths2): Pencil and Blend wired into the app (pencil.md 8, blend.md 6.1); Horizontal Area: the fibre
    toggle and the Eva+0x670 window decoded (horizontal_area.md 9.3 "Third pass"), the open-side trim still NOT DECODED (FUN_1803ffdb0 /
    FUN_1803fc9b0).
  - DONE 2026-10-28: Multisurface Pocket (T-1, surf_classic2.md 1.7) and Rough Plunge (T-2, unverified: no oracle; 2.9).
  - DONE 2026-10-28: Surface Finish Radial (op 12) and Finish Project (op 13) (surf_classic3.md 5, unverified). Left of the classic finish
    ops: Pencil 39 / Leftover 40 / Parallel Steep 41 / Shallow 42 / Constant Scallop 43 (the shared FUN_180133f10 engine, NOT DECODED) and Flowline 14.
  - DONE 2026-11-08: Horizontal Area generates (T-3 closed: the open side DECODED, horizontal_area.md 9.5; CAM_HORIZAREA, gallery item live, page 1327). Open: the seven small extra regions and level 0's inner passes on the oracle (RASTER op 2), the filter of region size, the links; flat tips / stock != 0 / containment unverified.
  - 2026-11-13 (answered: decode first): Scallop's default 3D plan (Shallow Area Detection) - plan decoded (scallop.md 10), the cell classification FUN_18026c540 not yet; refused.
  - 2026-11-08 scoping pass over Flowline 14 / 8, Hybrid, Leftover 40, Steep 41, Shallow 42, Constant Scallop 43 (surf_classic3.md 8): nothing ported, all stay greyed. Stored ops: one part each for 14, 43 and Hybrid, none for 8 / 40 / 41 / 42. Constant Scallop's default goes to FUN_180123090, not FUN_180133f10 (8.2). Closures 39k-132k decompiled lines (8.3). Smallest next piece (needs a decision, it would refuse the page's defaults and has no oracle): single-surface op 14 with Distance stepover and gouge check off (8.5).
  - 2026-11-13 classic finish engine (branch worktree-agent-a29137f82363a31e4, surf_classic3.md 9-11): FUN_180133f10 decoded (a frame / step / raster-count wrapper; mode -> FUN_1801cfb60 kinds read from the asm). Corrected 8.2: with the default config bnci_surface clears EMM for ball tools, so Constant Scallop 43 runs FUN_180133f10(6 + 5) -> FUN_1801cfb60, not FUN_180123090; classic Pencil 39 without check surfaces does not use the engine at all: McHmm's "Pencil Pass Macro" (plan 0x140f + Pencil Linker 0x1442). DONE: Surface Finish Pencil (op 39) generates on the HST Pencil's net (CAM_SFPENCIL, cam_cli sfpencil, Toolpaths manager Surface finish > Pencil kept GREYED by user decision N13-19 until the Pencil Linker 0x1442 is decoded - the same open item as HST Pencil's ours pass order / SAFE links; page 240); oracle PENCILSEAMS X9 op 1 with Parallel passes off: p95 0.0077 in, 100 % on Mastercam's centre passes; the stored op is refused (0x140d), the MM default too (bull tool, depth limits). Ours as HST Pencil's: pass order / SAFE links (linker 0x1442 NOT DECODED). Left: Leftover 40 / Steep 41 / Shallow 42 / Scallop 43 need FUN_1801cfb60 (48k lines, unread) - next: its kinds 6 / 7 against the CURVE 5 AXIS Scallop op; the Pencil Linker 0x1442 and the offsets plan 0x140d (both Pencils). Found: tools/gen_opdlg_fields.py no longer reproduces the committed viewer/core_ui/cui_opfields.inc (it drops the 2997 ramp / 2999 / 3146 rows), so page 240's rows were added by hand; the script needs those pages back before its next use.
  - 2026-11-13 classic finish engine, session 2 (surf_classic3.md 12): Constant Scallop 43 mapped end to end - bnci_surface -> machine
    model (FUN_18012a310) -> FUN_1801cfb60 kinds 7 / 6 (plain surfaces: the plane-section scanner FUN_1801ea7e0 of the inverse-offset
    tessellation, then the per-line stages FUN_180183310 / FUN_1801974e0 / FUN_180184cc0 / FUN_180182620 / FUN_180181a80 / FUN_18018fd80
    / FUN_1801a1a70 into the temp.rgn records; file formats in 12.2 / 12.3) -> FUN_1801d3ca0 (FUN_18018e630, the collapse / zone core
    FUN_1801b1ad0 54.9k, FUN_1801b0df0 order -> cut.tmp / msproj.tmp) -> FUN_180290fb0 links -> FUN_180136670 NCI (gr_lin_mill /
    gr_arc_mill). Port stages A-F with sizes in 12.5 (~100k decompiled lines in all); NOTHING PORTED, op 43 stays greyed. DLL oracle
    `peloader mcmsurf.dll --lmm` (tools/peloader/mcmsurf_lmm.c, case tools/lmm_case.py) maps mcmsurf + mccore and runs bnci_surface
    on the corpus op as far as the licence query FUN_180012d60 (SC-1). N13-22 (user: enter below bnci_surface, never touch licence
    code): lmm_setup repeats bnci_surface's setup step by step (surf_classic3.md 12.7, each step with its line) and calls FUN_1800135a0;
    its first step FUN_18029e890 -> mccore alloc_nc_all -> mccore 180020050 sizes the NC buffer from GetProdEnableBits() - licence code
    on every path of the engine (edge_setup / pl2MemBufSetup take that buffer), so the harness STOPS there as instructed; no NCI, no
    stage file. N13-23 (SC-2): no DLL stage oracle; port B-F from the code, internal-consistency checks per stage, end-to-end check
    against the stored NCI of CURVE 5 AXIS op 2. NEXT (not started): stage B, see surf_classic3.md 12.8.
  - 2026-11-13 classic finish engine, session 3 (surf_classic3.md 12.8 corrected, 12.9): the tessellation stand-in for stage A is withdrawn
    (N12-1's rule). Stage A decoded: mccore make_surf_model = the make_surf_polygons engine FUN_18057a980 with the offset arm (side test
    FUN_18058abd0, steps on the offset surface = FUN_180460cd0 in full, the two-side passes / merge, the grid outline loop FUN_18057dd40 /
    FUN_18058e180 / FUN_1805858b0, mode / box / counts); the model on disk is the grid (tmpmm1) + 0x78 records, triangles are rebuilt by
    fill_mach_model_buffer. PORTED: viewer/mcpartline_mesh.c plm_model (untrimmed kind 0, ball tools) and plm_ridge (check_for_ridge).
    DLL unit oracle `peloader mccore.dll --msm` (no licence code reached; arena = mccore's poly space, not alloc_nc_all's buffer):
    CURVE 5 AXIS op 2 6 / 6 surfaces bit-identical; corpus numbers in surf_classic3.md 12.10. LEFT for stage A: the tmpedg0 boundary
    edges (FUN_18059c040 / FUN_18059c520), tmpcrn0 / tmpmm2 / tmpmmx (FUN_180229ba0), trimmed surfaces in model mode, non-ball tools
    (FUN_1805851e0), the buffer readers (setup_ / fill_mach_model_buffer); then stage B. Op 43 stays greyed.
  - 2026-11-13 classic finish engine, session 4 (surf_classic3.md 12.11): DONE stage A pieces, each against the DLL: the tmpedg0 boundary
    edge records (FUN_18059c040 / FUN_18059c520, grid border cells and the outline loop's ears in FUN_180592030; viewer/mcpartline_mesh.c
    model_edges, mcpartline_trim3.inc): corpus 4283 surfaces / 635,537 records identical; FUN_180225000 / FUN_180224ec0 (tmpedg0 chained,
    tmpcrn0; viewer/cam3d_mmodel.c mm_corners) against mcmsurf's own function (`peloader mcmsurf.dll --lmm` CRN unit mode); tmpmm / tmpmm1
    (mm_record / mm_mm1_bytes) read back by mccore's own setup_ / fill_mach_model_buffer (`--msm` MMB lines) with the port's fill (mm_fill /
    plm_model_tris, with the outline loop: FUN_18057db70 / FUN_18057eeb0) identical. LEFT for stage A: tmpmmx / tmpmm2 (read, not ported), trimmed surfaces and non-ball tools in model mode. The small-arena layouts (border-only vertices,
    smaller fill blocks) depend on the alloc_nc_all buffer's licence-dependent size: the port assumes room (as plm_mesh); stage B must read
    whether the scan depends on the block size. Then stage B (FUN_1801e8360 phase A, FUN_1801ea7e0). Op 43 stays greyed.
  - 2026-11-14 classic finish engine, session 5 = stage B part 1 (surf_classic3.md 12.12, branch worktree-agent-a3930ec38ec4ff869):
    FINDING (FUN_1801e8360): the scan's triangles / pieces do not depend on the fill block split, but the ERRCHK groups and so the piece
    order handed to FUN_1801e7350's (unstable) qsort do; whether FUN_1801e5200 is order-sensitive on equal keys is open. N13-28: one
    block per surface assumed. DONE (viewer/cam3d_cscallop.c, driver viewer/cs_port): scanner setup, phase A FUN_1801e8360 (incl. the
    mode-1 passes and the counter quirk of 1801e9214), per-line triangle activation FUN_1801daa60 (kinds 10 / 11) + FUN_1801dba80 /
    FUN_1801dc360 / FUN_1801dbc50. DLL unit oracles (no licence code, no NC buffer): `--lmm` SCN (scn_cmp.py) and PHA (pha_cmp.py),
    corpus runner scn_oracle.sh; numbers in oracle_results.md. NEXT, in order: FUN_1801e7e20 + edge / corner groups (FUN_1801df420 /
    FUN_1801e0d10 / FUN_1801e1050 / FUN_1801e0ae0, FUN_1801ed160; FUN_1801df380, FUN_1801ec6b0 with the arc tables FUN_1801da800 /
    FUN_1801d9e20 / FUN_1801db440), then FUN_1801e7350 / FUN_1801e5200 (the estore: 0x68 nodes at DAT_1804ea4e0, head 5f0 / tail 5fc /
    free 600 / free count 604, capacity DAT_1804ea5e4 = min(0x7fff, pl2MemBufRemainFit) - overflow = error -7), FUN_1801e02b0,
    FUN_1801e0680, FUN_1801ed9b0; each unit-testable the same way (SCN mode can hook / call them). Op 43 stays greyed.
  - 2026-11-14 classic finish engine, session 6 = stage B part 2 (surf_classic3.md 12.13, branch worktree-agent-a0d962b5b292cdeee):
    DONE the edge and corner primitives, DLL-identical: FUN_1801e7e20 groups; activation FUN_1801df420 (FUN_1801e0d10 / FUN_1801e1050 with
    FUN_1801e74e0 / FUN_1801df770 / FUN_1801ea2e0 / FUN_1801e77c0) + edge quads FUN_1801e0ae0 / FUN_1801d9520, corners FUN_1801df380;
    FUN_1801db8c0's edge / corner sections FUN_1801e1ac0 (FUN_1801e0050 / FUN_1801ed4a0 / FUN_1801ecfb0 / FUN_1801db170, mccore
    UnitNormal / proj_pt_ln(_3d) / lp_ints), FUN_1801e2030, FUN_1801ec6b0 (FUN_1801dfd10, FUN_1801e4200) with the arc table
    (FUN_1801da800 / FUN_1801d9e20 / FUN_1801db440 / FUN_1801e9990 / FUN_1801e14c0); viewer/cam3d_cscallop_edge.c, cam3d_cscallop_sect.c.
    Oracle (SCN mode extended, scn_cmp.py / scn_oracle.sh): CURVE 5 AXIS model 11,727 lines, 14.76 M pieces + 1.8 M nodes identical;
    corpus sample 740 lines / 384,064 pieces identical. Kinds 4 / 5 (no normals) are not on the op 43 path (param_2 = 1, asm 1801d0255):
    NOT PORTED. FINDING (step 3): FUN_1801e5200 depends on the order of equal-lower-end pieces (the DLL's merge with batches reversed:
    248 / 740 corpus lines differ in the last bits) - covered by N13-28 (one fill block per surface = the DLL's order) + msvc_qsort.
    NEXT: port FUN_1801e7350 / FUN_1801e5200 (the harness runs the real merge: LMM_MERGE, "EST" / "WALL" per line), then
    FUN_1801e02b0, FUN_1801e0680, FUN_1801ed9b0, then the scanner's full per-line output (task step 4). Op 43 stays greyed.
  - 2026-11-14 classic finish engine, session 7 = stage B part 3 (surf_classic3.md 12.14, branch worktree-agent-a81a0a9e879d40f22):
    DONE, DLL-identical: the envelope merge FUN_1801e7350 / FUN_1801e5200 (from its disassembly), the estore / hint / batch helpers,
    the walls FUN_1801e01a0 / FUN_1801edb20, the cleanup FUN_1801e02b0 (FUN_1801e9ec0, FUN_1801e3190, FUN_1801e23f0 / FUN_1801e6a70 /
    FUN_1801e6fe0 / FUN_1801e2680), the line writer FUN_1801e0680 and the wall blocks FUN_1801ed9b0 (viewer/cam3d_cscallop_merge.c).
    Oracle (harness LMM_MERGE=1 / 4 runs the DLL's own functions; scn_cmp.py --merge / --full, scn_oracle.sh --full): CURVE 5 AXIS
    model 11,727 lines, 1.98 M list nodes and the 58 MB scan file identical; corpus sample 740 lines, lists, 2971 walls, scan and wall
    files identical. The scanner arguments and line positions are TEST values. LEFT in stage B: the scan file's 0x38 header
    (FUN_180229640) and the scanner's trailer (l.326713-326730), the in-line wall flush, containment. NEXT: stage C (12.2):
    FUN_1801cfb60's real scanner arguments and line placement, then its per-line stages. Op 43 stays greyed.
    Stage C started (12.15): the scanner's argument mapping read from the asm (stock / r / D = scanner p3 / p4 / p5, tol =
    msurf_chord_dev, lines / first / step = FUN_180133f10's uVar16 / dVar29 / dVar24); the unit oracle's tool values are equivalent to
    CURVE 5 AXIS op 2's real ball (same offsets), tol / corner deviation / frame / line positions are test values. NEXT: port
    FUN_180133f10's frame / step / lines with FUN_18012f9c0's extents, then the scan file header / trailer, then 12.2's per-line stages.
  - 2026-11-14 classic finish engine, session 8 = stage C parts 1-2 (surf_classic3.md 12.16 / 12.17; viewer/cam3d_cscallop_lines.c):
    DONE, DLL-identical: FUN_180133f10 before FUN_1801cfb60 (msurf_map's op 0x2b values, frame, step with FUN_180246570, the model turn
    FUN_18025dd50 / FUN_180261f40 / quarter turns FUN_1802619c0, extents FUN_18012f9c0, line count / first / step) - harness S1 mode runs
    the DLL's own FUN_180133f10(6 / 5) with FUN_1801cfb60 recorded (tools/tests/s1_cmp.py): CURVE 5 AXIS op 2 both modes, 120 lines,
    every argument and the model files identical. The scanner with the REAL arguments and lines (kind 7 and kind 6, with the kind 7
    scanner's in-place edge sort between them): 120 / 120 lines each, 113,956 / 114,004 pieces, the scan files identical (scn_cmp
    --full). The scan file's frame: header FUN_180229640, the scanner's trailer, FUN_18022c850's appendix + final header - the DLL's
    FUN_1801e7ad0 reads the port's trailer, the DLL's FUN_18022c850 on it gives the port's whole file byte for byte (apx_cmp.sh).
    NEXT: stage C item 3 = FUN_1801cfb60's per-line stages (12.2 steps 1-7) into temp.rgn. Checked (12.18, cfb_probe.sh): FUN_1801cfb60 cannot run
    whole in the harness - its node array comes from pl2MemBufRemainFit / pl2StackAlloc (the NC buffer, not emulated): build an SCN-like
    unit mode for the per-line functions (DAT_1804e9320 = 0x7fff per N13-28), then port FUN_180183310 onwards. Then stage D. Op 43 stays greyed.
  - 2026-11-14 classic finish engine, session 9 = stage C item 3, part (surf_classic3.md 12.19; viewer/cam3d_cscallop_cfb.c, viewer/cfb_port):
    under the orchestrator ruling (no pl2 answers, no NC buffer, a 0x7fff array only as a direct argument) the per-function unit modes
    CFBU / CFBA (tools/tests/cfbu_cmp.sh, cfbu_sample.sh). DONE, DLL-identical: the block walk FUN_180183310 (+ readers), FUN_180182070,
    FUN_180182620, FUN_180181a80, the code families - CURVE 5 AXIS op 2 both kinds (22,124 segments, 236 arrays / 22,340 nodes) and the
    corpus sample (730 lines, 81,925 segments, 595 arrays). DONE without a DLL oracle (they work on the global store DAT_1804e9328 from
    pl2StackAlloc): the line list FUN_180182e70 / FUN_180183080 / FUN_1801a2760, FUN_1801974e0 (asm twin of the scanner's verified
    cleanup, FUN_1801d7da0 from its asm), FUN_180184cc0 without walls, FUN_180181680. LEFT: FUN_18018fd80 (endpoint flags, ~1.5k lines;
    its 0x58 array callees FUN_1801cb640 / FUN_1801cdcf0 / FUN_1801cac00 are testable), FUN_180182de0 -> FUN_1801a1a70 (temp.rgn blocks),
    FUN_1801c9350 + the trailer, then the DLL's temp.rgn reader on the port's file; walls (FUN_1801b0c80 / the vcs branch) NOT PORTED;
    msurf_max_short_gap into cs_op43_params. Then stage D. Op 43 stays greyed. (SC-3 answered: N13-31.)
  - 2026-11-14 classic finish engine, session 10 = stage C item 3 continued (surf_classic3.md 12.20; viewer/cam3d_cscallop_fd80.c): under
    N13-31 (the harness points DAT_1804e9328 at its own 0x7fff-node array; still no pl2 answer / NC buffer / licence code) the CFBL mode.
    DONE, DLL-identical on op 2 both kinds, the 37-part corpus sample and synthetic files (tools/tests/cfb_synth.py): the list insert
    FUN_180182e70 / FUN_180183080 / FUN_1801a2760, FUN_1801974e0 (+ FUN_1801d7da0), FUN_180184cc0 (no walls), FUN_180181680; FUN_18018fd80
    ported (its pl2 arrays supplied by the harness, its callees FUN_180185e50 / FUN_1801c5620 / FUN_180182b00 / FUN_1801cad70 /
    FUN_1801cb510 / FUN_1801cdcf0 / FUN_1801cfa90 / FUN_1801c5a50 run by the DLL); the temp.rgn line block FUN_1801a1a70; NaN-faithful
    comparisons in the run straightening (also the scanner's); msurf_max_short_gap computed as msurf_map does (op 2 = the DLL's).
    LEFT: the temp.rgn frame (header FUN_18025d6d0, start offset / table, FUN_1801c9350, the trailer l.310888ff) and the DLL's reader on the
    port's whole temp.rgn; walls (FUN_1801b0c80 / FUN_180184cc0's vcs branch); stage D. Op 43 stays greyed.
  - 2026-11-14 classic finish engine, session 11 (surf_classic3.md 12.21-12.23; branch worktree-agent-a12a0228305dbdb27): DONE, DLL-identical:
    the temp.rgn frame (header, accumulated line position, FUN_1801c9350 wall copy, trailer, kind 7 header rewrite / kind 6 FUN_18022c850) -
    the port's whole temp.rgn of op 2 = FUN_18022c850's output and read back by the DLL (RGNR); lines with walls (FUN_1801b0c80, FUN_180184cc0's
    wall branch FUN_18015bca0 / FUN_1801c8080 from the asm) - synthetic 1200 cases and the corpus sample 37 / 37 (the 135 refused lines run).
    Containment FUN_180192af0: not on op 43's path (DAT_1804e8ffc = 0), not ported. Stage D mapped (12.23). LEFT: stage D port (12.23's
    stages), E, F. Op 43 stays greyed.
  - 2026-11-14 classic finish engine, session 12 (surf_classic3.md 12.25; branch worktree-agent-adde4357f5756b59b): DONE, DLL-identical: D1
    FUN_18018e630 (temp.rgn -> tmpemesh.tmp, both directions, the line-end / gap extension across the other direction's lines FUN_1801a9150
    and its callees, all from the asm); op 2 tmpemesh = temp.rgn (nothing extended), 40 synthetic files identical (peloader --lmm EMESH,
    tools/tests/emesh_cmp.sh). Resolved: tmpzone header +4 = the pass (FUN_1801ab410), tmpdzdat entries are addresses (asm). FUN_18018a640 (segment records, 12.27) = DLL on op 2 + 60 synthetic runs. LEFT (12.28):
    FUN_1801b88e0, FUN_18015d0f0, the zone pass FUN_180187850, FUN_1801b1ad0's frame, stage E, F. Op 43 stays greyed.
  - 2026-11-14 classic finish engine, session 13 (surf_classic3.md 12.29-12.31; branch worktree-agent-acc8de4ba17a25555): DONE, DLL-identical:
    D2 FUN_1801b4e80 sizes, FUN_1801a7fd0's in-memory arrays (N13-28), FUN_1801b88e0 (segment point / code / flag arrays), FUN_1801b84f0 (B
    flipped) - op 2 + 60 synthetic runs (pts_cmp.sh); FUN_18015d0f0's first part FUN_180150840 (records split by code class, FUN_180157620's
    jump tables read from the DLL) and FUN_18014d5c0 (pieces with a short gap merged) - op 2 + 84 mixed-code synthetic runs (em_synth.py mix,
    d15_cmp.sh). NOT PORTED: FUN_1801a7fd0's windowed arm (buffer-dependent), ctx +0x309 != 0 (ops 0x28..0x2a). LEFT (12.31): FUN_180149a20
    (closure 4678 lines; structure mapped), FUN_180146e60, FUN_18015c8f0, FUN_180186ff0, the zone pass (D5), FUN_1801b1ad0's frame (D3), E, F.
    Op 43 stays greyed.
  - 2026-11-14 classic finish engine, session 14 (surf_classic3.md 12.32-12.33): DONE, DLL-identical: FUN_180149a20 (the crossing pass of
    FUN_18015d0f0: gather FUN_18014aa50, FUN_18014a0a0 / FUN_180148d20 / FUN_180148f90 with FUN_180148960, FUN_180248a70, FUN_1802485d0 and
    the mccore segment helpers, merges FUN_180150ff0) - op 2 + 90 mixed synthetic runs (d15_cmp.sh D15_FULL) + 10,812 unit calls
    (D15_UNIT). Unexercised (ported from the asm): FUN_180150930's branch, results 6 / 7. LEFT (12.33): FUN_180146e60 (mapped), FUN_18015c8f0,
    FUN_180186ff0 / the zone pass (D5), FUN_1801b1ad0's frame (D3), E, F. Op 43 stays greyed.
  - 2026-11-14 classic finish engine, session 15 (surf_classic3.md 12.34-12.35): DONE, DLL-identical: FUN_180146e60 / FUN_1801470e0 (records
    cut where they cross the other direction's lines: FUN_180147980, FUN_1801aad80 / FUN_1801c9520 / FUN_1801c65e0, FUN_180149e90,
    FUN_1801498e0, FUN_18014a070, FUN_1801561e0 / FUN_1801aeac0, FUN_1801af5f0 / FUN_1801af0f0 / FUN_180166e50 / FUN_1801a9980 /
    FUN_180166480) and FUN_18015c8f0, so FUN_18015d0f0 is complete. Found: ctx +0x30a is 1 during FUN_18015d0f0 (asm 1801b2a9f; 12.33
    said 0); header n is read one past the array and is record 0's memory (pl2StackAlloc layout; the harness now lays headers and
    records out so); the DLL's LIFO free list is modelled (CsFree). Refused: a header-n chain through further freed memory (-101), the
    windowed arrays (N13-28), ctx +0x309 != 0. Unexercised: FUN_1801af0f0 cases 0 / 2 / 3 / 6, FUN_180149a20 results 6 / 7,
    FUN_180150930. LEFT (12.35): FUN_180186ff0 = the zone builder FUN_180187850 + FUN_180162dd0 (D5: closure 33,697 instructions, 322
    functions), FUN_1801c16d0 / FUN_1801597b0 / FUN_180192330, D3, E, F. Op 43 stays greyed.
  - 2026-11-14 classic finish engine, session 16 (surf_classic3.md 12.36-12.37): D5 started. DONE: a whole-function DLL oracle of the zone
    builder - harness D15_ZB runs mcmsurf's FUN_180187850 as FUN_180186ff0 calls it on the D15 records (FUN_1801b1ad0's FUN_18016a2a0 /
    FUN_1801588f0 setup, FUN_1801b3000, FUN_1800cde60 / FUN_1800ce4b0 repeated on harness memory per N13-31; every other pl2 / edge import
    trapped = refused); op 2: 1 zone, no trap; 75 / 75 synthetic runs complete; one-shot int3 call coverage (D15_ZBCOV): 104 functions run
    on op 2, 209 / 329 by any input. The D5 port plan Z0-Z9 (12.36). Z0 ported, DLL-identical (D15_ZU, d15_cmp.sh): FUN_1801bc5c0,
    FUN_1801c0320 (+ FUN_1801bec50 / FUN_1801c1c40 / FUN_1801c3490 / 3470 / 34b0), FUN_1801c32f0, FUN_1801beff0, FUN_1801be460 /
    FUN_1801bf0d0 / FUN_1801bd8a0 - op 2 + 135 synthetic runs. Found: tmpprojz.tmp / tmpdztmp.tmp hold heap addresses (compare by
    structure); FUN_180162dd0 refuses at FUN_1801469b0 (pl2, body to repeat). NOT DECODED: the zone files' record layout. LEFT (12.37): Z1-Z9
    (~33k instructions), FUN_180162dd0, D6, the unexercised-branch synthetic cases, D3, E, F. Op 43 stays greyed.
  - 2026-11-14 classic finish engine, session 17 (surf_classic3.md 12.38-12.40): D5 continued. DONE, DLL-identical: Z1 = the zone buffer
    and the zone files (viewer/cam3d_cscallop_zbuf.c: FUN_1801ab410 / FUN_1801aa460, FUN_1801a7d60, FUN_1801aa5e0 with FUN_1801c71b0 /
    FUN_1801c6ae0 / FUN_1801c7060 / FUN_1801c9be0, FUN_1801ad550 with FUN_180166550 / FUN_18015c3e0, FUN_1801aea00, FUN_1801a95e0,
    FUN_1801a9460, FUN_1801adec0) - harness D15_ZBLOG logs the DLL builder's calls and buffer, cfb_port D15_ZREP replays them,
    tools/tests/zbuf_cmp.sh: op 2 + 135 synthetic runs identical (380,226 calls, 1,783 zones, 76,650 file entries); Z2 part 1 =
    FUN_1801c24f0, FUN_1801716d0, FUN_18016e860, FUN_18016eb80 (+ FUN_180179f30 / FUN_180179e00 / FUN_18016ce00 / FUN_18017b790 /
    FUN_18017c490 / FUN_18016cdb0 / FUN_18016ca20), FUN_18015a830, FUN_1801aaea0's leaves FUN_1801b6000 / FUN_1801aed20 / FUN_1802537e0 (viewer/cam3d_cscallop_zcore.c) - harness D15_ZBUNIT (inputs / outputs
    per call), tools/tests/zcore_cmp.sh: op 2 + 135 runs, 18,792,119 calls identical except 1,078 FUN_1801aed20 calls on a record in no list (refused;
    likely header n, 12.34; the DLL returns 1). NOT DECODED: the zone header's +0x84 short (and
    byte +0xb) and the step's +4 / +0x2e bytes - Mastercam writes uninitialised stack there (the port writes 0; whether a reader uses
    them is to check with FUN_180162dd0). NOT PORTED (refused): the draw mode of FUN_1801aa5e0, FUN_18017c1c0 (never reached), the ctx
    +0x309 arm of FUN_18015a830. Not exercised: the buffer full (FUN_1801aea00). LEFT (12.40): FUN_1801aaea0's tree (rest of Z2), Z3-Z9,
    the Z1-list record helpers (FUN_1801be2f0, FUN_1801c3380, FUN_1801bfd90, FUN_18018b6e0, FUN_18022d010) with Z8, FUN_180162dd0, D6, D3,
    E, F. Op 43 stays greyed.
  - 2026-11-14 classic finish engine, session 18 (surf_classic3.md 12.41-12.43): DONE, DLL-identical: Z2 complete = FUN_1801aaea0 (its
    per-record FUN_1801aed20 / l_ints block is dead code), FUN_1801ab730, FUN_1801c2a10, FUN_1801bfbd0, FUN_1801aeb30, FUN_1801aba60
    (viewer/cam3d_cscallop_zcore.c); the 1,078 off-list FUN_1801aed20 records of session 17 settled = freed records reached through header n
    (harness names them by memory "? F dir slot" / "? P k"; the port tracks which record took a freed record's memory, CsFree / cs_zc_res) -
    zcore_cmp.sh op 2 + 135 synthetic runs 136 / 136 identical, 28,105,469 calls, none refused. Z3 started (viewer/cam3d_cscallop_zwalk.c):
    FUN_1801bed30, FUN_1801ab6d0, FUN_1801aef30, FUN_1801c5ef0, FUN_1801bf450 (the candidate gatherer, header n included), FUN_18016fb60 +
    FUN_18017a2c0 / FUN_180147900 (the candidates' grid cells), FUN_18017c2e0 - zcore_cmp.sh 136 / 136 identical, 37,760,572 calls;
    FUN_18015bf40 (the chooser) ported from the asm but reached by no input (unchecked); the end codes the builder
    writes during the walk are handed to the replay ("ZK" lines). NOT DECODED (inputs logged, needed by Z8): ctx +0x310 / +0x318 / +0x320
    (FUN_1801b1ad0's frame). Not exercised: FUN_1801bf450's full array (max 11 of 50 used). LEFT (12.43): the rest of Z3 (FUN_1801bca00
    own 762, FUN_18016a7b0, FUN_18015c2e0 chain, FUN_180180090, FUN_180179090, FUN_18017d8d0, the pool FUN_18017daa0 + FUN_18017d330
    tree), Z4-Z9, D6, D3, E, F. Op 43 stays greyed.
  - 2026-11-14 classic finish engine, session 19 (surf_classic3.md 12.44 / 12.45): DONE, DLL-identical (zcore_cmp.sh op 2 + 135 synthetic
    runs: 136 / 136, 39,499,422 calls, none refused): the rest of FUN_1801bca00's callees but the pool - FUN_18015c2e0 / FUN_1801bfdc0 / FUN_18015a1c0 / FUN_1801695c0 (the
    side test), FUN_18016a7b0 (the cell runs: FUN_18017c7c0, FUN_180175dc0, FUN_18016b610 / FUN_18016b4b0, FUN_18016c130 / FUN_18016d5c0 /
    FUN_18016e620 with the .data tables DAT_1804d4610 / 4670 / 46d0, FUN_18016c2c0), FUN_180179090 (FUN_18016e170, FUN_18016ab30,
    FUN_18016e5c0, FUN_18016c1a0), FUN_180180090 (the candidate score; FUN_1801be340, FUN_1801c2780, FUN_1801bd790, FUN_18017b8e0). Harness
    fix: ctx +0x2f0 = msurf_colaps_dist (FUN_1801b1ad0 asm 1801b1e07) was left 0.0. FUN_18015bf40: unreachable on op 43 (behind ctx +0x309
    != 0, asm 1801bd471), stays unchecked. LEFT (12.45): FUN_18017d8d0, the pool FUN_18017daa0 (+ FUN_18017d330 tree, ~4,800 instructions),
    FUN_1801bca00 whole; FUN_1801bf450's replace-the-farthest branch (needs > 50 ends in the box: no synthetic case yet); Z4-Z9, D6. Op 43
    stays greyed.
  - 2026-11-14 classic finish engine, session 20 (surf_classic3.md 12.46-): DONE, DLL-identical (zcore_cmp.sh op 2 + 135 synthetic runs
    136 / 136, 39,562,628 calls): the zonbuf pool FUN_18017d8d0 / FUN_18017d8a0 and the cell triangulation FUN_18017daa0 with its tree
    (FUN_180175ef0, FUN_18017c8a0 / FUN_1801863e0, FUN_180175f40 / FUN_180154fb0 / FUN_180154ea0, FUN_18017cb60, FUN_18017cc10 /
    FUN_18017eb50, FUN_18017d330 with FUN_18017d4c0 / d090 / d610 / ce10 / FUN_1801727c0 / 27f0 / FUN_18017eac0 / ea30, FUN_18017e750 /
    FUN_18017d950 / FUN_18017e5a0 / e9f0 / e0e0 / e370 / e180 / d8f0 / da50 / e210 / e2d0 / e0a0 / e070, FUN_18017ebb0). Found: the
    triangulation compares record addresses (FUN_18017e180); Mastercam's A records, B records and FUN_1801b86c0 pool come from one upward
    bump allocator (mccore edge_alloc 1805797c0 = pl2StackAlloc's), the port ranks records so.
    Also DONE: FUN_1801bca00 checked whole (cs_zw_walk, 12.47; zcore_cmp.sh 120 / 120 runs identical before the session ended, the last
    16 sweep runs (mixrun 110 v3 .. 115) still to rerun). Z3 complete. NOT committed: the Z4 FUN_180195fc0 port (draft from the asm, never
    run; 12.48). LEFT (12.48): check Z4, FUN_1801a7d10, Z5-Z9, D6; FUN_1801bf450's replace-the-farthest case. Op 43 stays greyed.
  - 2026-12-10 whole-op DLL oracle under LIC-1 (branch msurf-troch; surf_classic3.md 12.7 "Status 2026-12-10"): tools/peloader
    mcmsurf_lmm.c runs bnci_surface's setup with FUN_180012d60 and the whole FUN_1800135a0 on CURVE 5 AXIS op 2 (GetProdEnableBits = 8,
    product_level_ok_no_warn = level 6; every call logged). Result: 78 passes, 3 + 25421 moves, 708.765 in vs the stored 78, 3 + 25448,
    708.786 in (first point 0.02 in apart). Unit oracles rerun, unchanged. SC-4 (open): the whole run's stage-A files (tmpedg0 / tmpcrn0)
    differ from the stage-A input the unit oracles use (msm_case.py records through the port's stage A), and its temp.rgn differs at
    the line ends (~6e-8 in, 3 more points) - find which input differs (surface order / eptrs from lmm_case.py vs msm_case.py, msurf_map)
    before using the whole run's later files (tmpemesh, tmpzmesh, cut.tmp, msproj.tmp, op.bnci) as Z4-Z9 / D6 / E / F references; then
    whether the 27-move gap to the stored NCI is the harness or the stored file's Mastercam build.
  - 2026-11-08 Stock Model op 139 / Restmill 107 scoped (formats/stock_model.md): DONE reading stored Stock Model ops (viewer/stockmodel.c, cam_cli PART stockmodel: all stored fields, source ops; the 1 stored op in the corpus, Benchmark 3_0 op 5). Regeneration of 139 / 107 refused with a message (cam_fileop.c), items stay greyed. Left: the generation = Mastercam's third-party Interfacial sweep kernel (tpiftools ComputeMCSweep -> ifsweep.dll + interfacial*.dll, 16.8 MB, not decompiled), so all rest-material consumers (Restmill, HST rest roughing, OptiRough rest, stock-model heights) are blocked on it; the HMM path (registry "Use HMM 3D Stock Model", off by default) and the Restmill Z-cut family FUN_1802a14e0 / FUN_1802f9e00 are not decoded; no stored op 107 and no stored model mesh (kind 0x2c) anywhere in 1477 files, so no oracle. Needs a decision before any port (peloader oracle of ifsweep.dll, or our own engine = deviation).
  - Not yet (scoped 2026-11-08; surf_classic3.md 6): Flowline 14 / 8 (the only stored op, PROJECTBLEND op 12, has 6 drive surfaces -> msurf_flow, not the single-surface path; no op 8 anywhere), Restmill 107 (needs a rest-material source: an earlier rough op's stored data, a roughing tool's model or an STL; no stored op; surf_classic3.md 7), Hybrid (separate multi-session project, hst_project_hybrid.md 2.4).
- XT -> OCCT translator (the 3D ops' drive solids; formats/xt_occt_fixes.md 8, branch xtfix2 2026-10-27: corpus 343 -> 449 / 821 meshed).
  Open (8.12): build the measured B-surface extension (offset of the tangent-extended basis, 8.8; 13 solids); the blend / intersection
  fits that stay above 10 um near spine ends past 'L' limits (8 solids); RIB CUT / HS AREA blend-face edges; PORT 5 AXIS plane face
  (BRepMesh); sch_28101.s_t for the Mastercam 2018 parts (172 solids) - SKIPPED by the user (2026-10-27: "skip the schema if not really needed"): not in the 2018 install, the 2021 package in Downloads is an InstallShield download stub without program files; revisit only if 2018 solids matter.
- The general linker (replaces the SAFE link rule, also helps 2D Area Mill).
- The user is asked for Mastercam test parts: OptiRough on a solid drive with flat, bull and ball tools.

### 2D engines
- Pocket burial: DONE (medax batch, opdlg_port_audit.md 21 "Medial axis"): POCKMDL medial axis + link walk, zigzag burial. Left:
  FUN_1801e0f80's path around islands; methods 1 (pbmap) / 4 (Morph).
- Dynamic: CalcMedAx ported (mcce_medax.c); entry methods 1 / 2 ported, 4 refused unless FUN_18015b2e0's candidate is provably
  empty (decode FUN_18015b2e0 / FUN_18015c370), 5 refused (FUN_180132200). Helix centre MCCE_MEDAX: ANSWERED N13-25 (on by default,
  opdlg_port_audit.md 21 M.6). First-record plunge: DONE (dec2 Q1).
- Peel: "nothing to cut" with both extensions; the 0.17 mm wall stock case; closed chains; the "Peel" cut style (bnci_peel).
- Dynamic Contour: open chains, finish passes, tapered walls.
- Dynamic MCCE_EXACT (mcce_port_plan.md 9, status 2026-11-04): op 22 fixed by exact material geometry. Left before the switch:
  the tool-centre region built exactly. Findings 2026-11-04: exact tcr alone stalls buckle-v6 op 36 (2523 iterations) because
  region_sets' S2 = cur - offset(mat, R - r) through Clipper leaves chord-wide slivers along the walls that become targets; with
  region_sets / local_link exact too (930 exact calls, 17 s) the stall moves: the tool now sits exactly on the tcr boundary,
  an approach target (state 1, not blacklisted - FUN_180053cd0 only filters boundary targets) aims toward_material outward,
  the step is cut to length 0 by attach_direct, state 2 marches 3 air steps, the link picks the same target (missed 76 %).
  So an exact tcr exercises engine branches Clipper never reached; check state 1 / toward_material / the target builders
  against the decode before retrying. v6/v7/v8 op 32 and buckle-v11 op 1 slightly worse than off; the switch itself
  (user decision, goldens change).
  2026-11-07 (mcce_port_plan.md 9 "Status 2026-11-07"): exact model made the default on the kernel branch, the default since the user's decision D-2 (user_decisions.md 2026-11-07) (MCCE_MEASURE=clipper / MCCE_EXACT=0 =
  the old bridges); local windows FUN_18002a140 / FUN_180029c30 / FUN_1800331a0 and the marker order of FUN_18002fa30
  ported; 41 ops 125 s -> ~20 s CPU. Left: the Dynamic op goldens are NOT blessed (list in the plan); v6/v7/v8 op 32 and
  buckle-v11 op 1 still slightly worse than Clipper; the pass bytes of §6.1.7 (first-pass feed, FUN_180033cf0 /
  FUN_180035ff0 / FUN_180033b60, col_merge's pass test) not ported (no stored op uses the first-pass feed); the exact tcr.
  2026-11-07 accuracy pass (mcce_port_plan.md 9 "Status 2026-11-07 (accuracy ...)"): MCCECalcOffset output orientation decoded
  and applied (S1 tangents were reversed: entries ~1 mm off on 30 ops); exact model oracle 0.385 / 1.425 -> 0.321 / 1.473; the
  4 ops worse than Clipper are now better than it. Left, ranked: buckle op 31 side pockets (region order: the offset-core order
  feeding DetNestLvlShAr is NOT DECODED); Profile entry Chaikin pipeline (FUN_18014c250 / d5c0 / c820 / f740) + loop start by
  source index (needs source tracking in our offsets); exact link / target sets (MCCE_EXSETS=1: 11 better, 3 worse) need an
  exact tool-centre region, which still ends buckle-v6/v7 op 36 early (88.7 % missed) - find that stall; op 3 depth change.
  2026-11-07 second pass (mcce_port_plan.md 9 "second accuracy pass"): op 31 is a material divergence, not region order (needs
  a per-step trace of the original engine); ops 3 / 10 / 32 / 36 / 42 deviate mainly by Mastercam's link smoothing
  FUN_18004a070 (decoded: opening + closing with MCCECalcContourOffset at d = 10m … 0.1m) - next: decode MCCECalcContourOffset's
  core + FUN_180049150 / FUN_180049950 / FUN_180045c40 and port the smoothing; exact tool-centre region (MCCE_EXTCR=1) completes
  op 36 now but is worse overall; with MCCE_EXSETS=1 the state-2-away-from-material loop remains.
  2026-11-07 third pass: correction - the routed links of ops 3 / 10 / 32 / 36 / 42 / v12 22 come from the guided planner
  FUN_1800f1080 (413 functions, ~33k lines; top level decoded), not from FUN_18004a070 (connector 1 only: 1 link in the corpus).
  Next: decode the guided planner; then the MCCECalcOffset core (175 functions, ~14k lines) for loop order / start entity.
  2026-11-07 entry loop smoothing (mcce_port_plan.md 9 "Status 2026-11-07 (entry loop smoothing ...)"): ChaikinSmoothSh +
  FUN_18004ae80 ported (exact model); 0.321 -> 0.222 median (BRACKET4 14 / 16 -> 0.08, NAKTO 2 0.643 -> 0.372). Left there:
  the loop start by source index (FUN_1800da6a0; needs source tracking in our offsets) - BRACKET4's first ~5 mm of ramp;
  NAKTO op 2's second region: this+0x340's wavy (material) side 0.04 mm off -> largest clearance 3.084 vs Mastercam's ~3.124.
  2026-11-07 mcce.dll oracle (mcce_port_plan.md 9 "mcce.dll oracle"; tools/peloader --dyn, tools/tests/mcce_dll_oracle.sh):
  Mastercam's own engine runs on our engine inputs, 37/37 ops. **op 31 is NOT a material divergence**: the DLL on our input
  matches the port commit for commit and gives the same 1.473 vs the NCI - the cause is the engine input (mcmill boundary
  building, plan §5 item 25), next: decode CHST2DProcess / PackageMachiningRegion's S1 / S2 / S3 for from-outside ops and test
  candidates on the DLL. Port-side leads found by the oracle: Profile entry (BRACKET4 14/16: DLL p95 0.038/0.046 vs NCI, port
  0.33), arc steps on tool-centre-region arcs (ops 3, 10, 22, 36, 42, 51), the first-record entry offset (0.03-0.18 mm on most
  buckle ops), a state-2 step ending at half the DLL's length (ops 1, 17, 23, 32, 46), measure flag 4 near its tolerance.
- Thread Mill: DONE (threadmill 2026-10-26, mcmill_2d_engines.md 4): B8-6 was the oracle's sampling (lengths 22.442 vs 22.449 in), every
  stored op's NCI motion records equal Mastercam's. Left: the finish spindle override 0x12c5 (refused - needs a spindle change inside
  an op), the per-point base Z with 0x1250 = 1 (Hole has no Z), sld_get_toolp_point_data for solid points; no oracle for taper / OD /
  teeth / control compensation (ask the user for Mastercam parts with them).
- Feed / speed overrides: one opt-in design for all of them (B9-4).
- Arc filter: total-tolerance bookkeeping (KeepTolerancesConsistent), smoothing group.

### Post
- NCI writer, drill: canned cycles for ops made here DONE 2026-10-26 (nci_writer.md 10); per-point initial heights / canned text /
  manual entries and bolt circle / grid points ported 2026-11-13 (10.1, no Mastercam reference yet: windows_checklist.md 6). Left,
  refused (0 of the 50 corpus drill ops use them, the app cannot set them): rotary axis, subprograms (the LinuxCNC side needs the user's choice; N9-7 chose M98 / M99 for Contour),
  points from another op, the approach / retract reference points (FUN_180096820), solid points / arcs (tp_is_solid,
  get_solid_arc_point), the 5-axis drill 0x1c (20 corpus ops with NCI, but no engine generates it here).
- Each part's own embedded post text (B8-5).
- Misc integers from the post on new ops.
- Home / Ref. Points and canned-text editing (only if the user uses them).

### Op dialogs (leftovers)
- Holder / Rotary Axis / Axis Combination / Multihead pages.
- Toolpath Editor; Toolpath Type page.
- Planes origins / Select Point.
- Preview toolpath.
- Feed speed calculator.
- RCTF.
- Tool page tool fields.
- DONE 2026-11-14 (branch worktree-agent-a20b1a335566b4da1): Tool page list 25463 sorts on a header click (LVN_COLUMNCLICK ->
  OnListClickColumn 0x180889340 -> SortList), its own column set read / written under GUI\Mill Tool Display\Tool List Settings
  (formats/mcamui_dialogs.md "Tool page"). Left: menu 1247's View 32977-32979 / Arrange tools 32980 / 32981 (SortList 2 / 4) and
  the header's column chooser / width drags on this list (OnHeadingRightClick / HDN_TRACK, the same CMillToolListCtrl handlers as
  the Tool Manager's) are not wired on the Tool page.
- DONE 2026-11-14 (N13-32, branch worktree-agent-a87ce106b99a873fe): every tool list sorts on a header click, all decoded (no
  approved deviation needed): Tool List 6410's list 1762 (CToolList map 0x180df6000 -> 0x18086bdb0 -> SortList; settings under
  GUI\Mill Tool Library Selection, ours toollist.conf) and Edit Common Parameters' tool list 395 (mastercam.dll CEditCommonDlg
  0x1805cfa10 -> 0x180143b10 -> SortList; not kept), besides the Tool Manager and Tool page lists (formats/toolmanager_ui.md
  "Every CMillToolListCtrl list"). Left on those two: their right-click / view menus (Tool List menus 0x4ca / 0x4cb, commands
  0x80ba-0x80cb; ECP 0x180143388), ECP's LVSCW_AUTOSIZE_USEHEADER widths on columns 1..4, column chooser / width drags, the
  Tool List's CToolFilt filter.

### Other
- Windows build of the Qt app.
- Small leftovers:
  - stock curve-chord defaults;
  - Alt+F12 hover marker;
  - chaining auto modes (Chain Feature, Drill Point Selection);
  - panel keys 4-entry history.
- Lathe / wire posts: skipped for now (P4).

## Done 2026-10-26 (session master-cam-reverse-04, merged 8e61465)
- N3 drill canned-cycle NCI (nci_writer.md 10; drill ops made here post through a .pst); D2 BnciUpdate feed / speed patch
  (bnci_update.md; a refused patch marks the op dirty). Left: rotary / subprogram / per-point drill cases; 2D HST / tool-number patches.
- Drafting (formats/drafting/README.md): display of dimensions / notes / leaders from parts (stroke fonts from the install, %v values,
  config 15007 view rule); linear dimension creation core (create_port.md, oracle 533 / 706). Left: the Drafting tab commands (UI,
  needs create.md's flow), save into .mcam, other dimension types, TrueType text, the view table.
- Drafting tab, first commands (2026-10-26, branch drafting; create.md 7): Horizontal / Vertical / Parallel live in the app
  (cui_draft.c), saved as D_ID records into .mcam / kept in the project; tools/tests/draft_ui_test.sh. Left (each needs decoding
  first): Smart Dimension (its state machine branches), Note (FUN_18003d410: dialog 452, DfCreateLabel / CalcLabel + the memory
  table writer), the panel keys / Font / Edit text / Height / Options / Update / witness Both-Right-Left enum, the '~' formatting
  pick, AutoCursor kinds other than P / 1 / 2 as associative aPoints (t of arcs / midpoints / centres), the corner tie rule
  (display-list order), body+0x766 = 0x21 writer, drag-editing a dimension made here (selecting / deleting one: DONE 2026-11-29, branch dim-select-delete, formats/drafting/dimensions.md).
- Drafting > Ordinate (2026-10-27, branch draftord; create.md 8 / 9): Horizontal / Vertical / Parallel / Add To Existing / Align live
  (cui_draft_ord.c, draft_ord.c, the drafting pick draft_pick.c / cui_draft_pick.c). Left: Window (dialog 2533 controls / defaults,
  get_window, FUN_18003bdd0 / FUN_18003aaa0 / FUN_18003ae40, align_ordinate_quiet); the Mode event 0x10000000's sender; the '~' key
  state; the oc in a plain drag (panel id 17); the Align oracle's 40 / 60 differing corpus entries (create.md 9.3); TrueType / arc-arrow /
  styles 6, 7, 9 in the pick; DraftIsDirty's regeneration of a base; InitDIM's second aPoint / anchor bytes; leader style 1 / signed
  values / arrowhd 0 / parallel checked against Mastercam (no corpus samples).
- Drafting tab, Dimension group passes 2-3 (2026-10-27; create.md 10-13): Angular, Baseline, Chained, Tangent, Perpendicular, Point live
  (Baseline without increments' drag-edit included). Left: Smart Dimension (create.md 9 row); join db_pick_dim (the Baseline / Chained base
  pick) with the Ordinate branch's viewer/draft_pick.c dp_pick; EvalToDouble for typed values; the greyed panel ids (digits FUN_18012bca0,
  angular flip 0x10, tangent side id 18, maintain 26, the tangent angle id 8 decoded not wired); DfTurnOffApAssoc (tangent with DfAssoc off);
  arcs of other views; the perpendicular 180-degree offsets question (needs a corpus record); the drag-edit of picked dimensions.
- Drafting tab, Dimension group (2026-10-27, branch draftdim; create.md 8-9): Circular live (cui_draft_dim.c, draft_create_circ.c;
  oracle 132 / 164, click-path 18 / 22). Angular: calc ported + oracle 85 / 144 (draft_create_ang.c), button flow decoded, NOT wired:
  wire it (DcAngInput needs config 11000 / 11007 / 11016 / 11019 / 11020 / 14011 in the loader), decode FUN_180242fa0 (message 0x6987)
  and `get_angle` (line + typed angle). Left greyed, each to decode first: Tangent (cad state 6, calc_tangent_dimension / calc_tangent_eps,
  10 corpus records), Perpendicular (state 5, calc_perp_dimension), Point (calc_point_dimension + its value string FUN_180310700 for the
  display), Baseline / Chained (FUN_18003c3d0 + BaselineChainProc: needs the fresh-entity drag-edit FUN_180038c50 -> FUN_1800490a0 state
  0x62, message 0x69c0, DAT_1812d97fa), Smart (its branches + the drag-edit of a picked dimension). Circular leftovers: the arc phantom,
  arcs of other views (map_arc_to_parallel_view / constr_view_3d), the circular drag-edit (FUN_18004c290 / FUN_18004d840), FUN_180306330
  (taken as a 0..360 normalisation in the oracle), the n/255 text-width family (font version).
- Alignment with Mastercam (align_status.md): op Delete / Undelete / Cut / Copy / Paste, Delete-key / Ctrl+Z focus, ops off Undo,
  geometry delete dialog 6561, Move keeps ids, N1 NC Save As. Left: insert arrow for Paste, a stored op's copy (list_op_copy),
  mark_op_dependents, regenerating a chain with deleted geometry, X9 post settings offset.
- Engrave: estamp7.exe engine ported (engrave_engine.md, viewer/engrave.c; coaster oracle p95 0.0001 in) and wired into the app
  (CAM_ENGRAVE, pages 1802 / 1803, cam2d_engrave.c); spline chains 2026-10-26 (spline_chain.md: E_SPLINE entities, chain_to_ctour_array's
  breaking). Left: the engine port's dependence on vertex density (coaster op 2 loses a short rough pass with the decoded, coarser
  contours - spline_chain.md 6; ROOT CAUSE 2026-11-19, branch engrave-core, engrave_engine.md 10: an exact f32 tie in the hatch
  link FUN_004f3334 and a 0.0006 in segment of the app's spline breaking - needs Mastercam's own ENGCONT.LG1, windows_checklist
  11), the engine's 'C' / 'D' roughing and corner tool 'E' (NOT DECODED, refused), the other ops' spline handling (not Engrave's),
  wrap transformation (engrave.md 5a: refused), other rough styles.
  Done on branch engrave-dll (2026-11-19): sub-dialogs 1804 / 1805 / 1806 / 1807 / 10502 and the depth warning 1808, XY stock to
  leave, KorrekturVerf (core tool +0x94), every S field / header / old copy decoded, MWMSGMAP, LG1 tool header; Windows checks
  windows_checklist.md 12; questions E-DW1 / E-DW2 / E-T17 / E-2018 (engrave.md 9), all decided and done.
  Remachining (roughing-tool source): DONE 2026-11-20 (branch engrave-remach) - 36 / 36 bit-identical with estamp7 under Wine, gate
  removed. Left: "Previous operation" source (FUN_180219960's op choice).
  Engrave wrap (engrave.md 5a): to do - decode the mapping FUN_180203a50 / FUN_180205460 / FUN_180211380 (+ FUN_180204130 /
  FUN_180203f50 grids), the Geo manager buttons -> cases, the NCI the wrapped moves produce (+0x3710 path, 4 / 5-axis codes; reuse
  nci_write.c op_is_multiax), then a tool axis per move for this 2D-family op; generation stays refused until then.
- gen_opdlg_fields.py drift: rerunning it flips the four Canned Text lists (c6548 3162-3165) from status 1 to 0; the committed
  cui_opfields.inc keeps 1 (patched back by hand on 2026-10-26) - find which is right.
- Audits of deviations (formats/audit_2026-10-26_*.md): open items to decide with the user (Dynamic SAFE rapids, contour types
  refused, 3D finishing "unverified" note, inch thresholds, Engrave / stored-op questions, Qt look items).
- In progress (worktree ~/mastercam-re/work/wt_ncidrill): Blend (cam3d_blend.c), Pencil (cam3d_pencil.c), Horizontal Area
  (cam3d_horiz.c), Transform toolpath (cam_xformop.c), then Engrave / these wired into the app.
- Small leftovers: cam2d.c cam_tool_tip_length uses pi / 180 where mccore's constant is 0.01745329251994329 (one ulp less; the NCI
  writer uses Mastercam's); cui_ops.c post_ops_mp's comment still says drill canned cycles are NOT DECODED.

## Done 2026-10-24 (later)
- Double-click in the graphics window opens the properties dialog (points / lines / arcs / part solids); Analyze's solid dialog
  6494 with description / level / colour saved (formats/analyze.md 9). Left: the idle consumer of Mastercam's dblclk event (decode),
  the solid's display colour from its record, undo for the solid dialog.
- View cursor black on XWayland (cfbc5b8).

## Waiting on the user
- ANSWERED 2026-11-18 (user_decisions SOL-5a..d): SOL-5 (1) keep OCCT's faces, (2) keep the midpoint joints - both rules stay on the decode list; (3) fuzzy value 1e-5 m (implemented behind MCAM_OCS_FUZZY=1, not default - see SOL-6); (4) colour / level at creation (done).
- ANSWERED 2026-11-13 (user decision N13-12 / W3: option (a), port mchmm.dll's own Voronoi library; merged here 2026-12-06 from branch w-backup-cells) W-1 (2026-11-12, task W, hst3d_port_plan.md 7 "Corner rounding") Waterline Corner rounding (FUN_180557f60) works on McHmm's Voronoi
  graph of each level's loops (nodes with clearances, bisector / parabola edges); we have no such graph in the 3D code (area_mill.c is a
  clearance grid). Options: (a) port McHmm's own Voronoi construction (FUN_180407c10 -> FUN_1805475b0 / FUN_18054a440, the xoi library,
  hmm_vorlib.c ~22k lines) - large; (b) build the graph with our port of mcce's CalcMedAx (viewer/mcce_medax.c, Mastercam's other exact
  Voronoi; the diagram of a polygon is unique, but the construction and tolerances are mcce's, not McHmm's, and it is opt-in today
  (MCCE_MEDAX) for robustness); (c) leave Corner rounding refused (TUTORIAL 2 SWARF_METRIC op 3 is the only corpus Waterline with it).
  Either (a) or (b) also needs the disassembly of FUN_180557520 / FUN_180556ec0 (their results are lost in the decompile).
- SOL-6 (2026-11-18, user_decisions SOL-5c) The OCCT fuzzy value 1e-5 m breaks Through all cuts (the tool ends exactly 1e-5 m past the
  target and OCCT merges them; replay 277 -> 226 / 295 names, 83 -> 66 / 108 volumes; Mastercam's test-cube cut shows Parasolid did not
  merge). Options: (a) exact booleans as before (current default); (b) fuzzy 1e-5 m anyway (MCAM_OCS_FUZZY=1); (c) a smaller fuzzy value
  (ours, no source). Which?
- N13-35a (2026-11-14, formats/hst_linker.md 32, hst3d_port_plan.md 7 "W8") N13-35 switches MCAM_HST_MESH on once bull-tool Waterline follows the
  DLL. Done: SWARF op 4 with the switch on = the DLL's passes plan vertex for vertex (65 / 65 passes, 2705 / 2705 end points), cut p95 ref->ours /
  ours->ref 0.011 / 0.169 -> 0.005 / 0.002 in; SWARF_METRIC op 3 as stored (Corner rounding, refused before) now generates, 27 of 28 passes = DLL,
  on: 0.461 / 0.051 mm (off 0.446 / 0.529). With the switch on vs off (this branch) every Waterline op is better on ours->ref; slightly worse:
  SWARF_METRIC 3's cut ref->ours p95 0.446 -> 0.461 mm, Raster PARALLELSTEEP 5 seg p95 0.0006 / 0.0003 -> 0.0007 / 0.0004 in, RESTPASSES 18
  0.0009 / 0.0004 -> 0.0011 / 0.0007 in, OptiRough TUTORIAL 7 op 5 p95 1.020 / 1.032 -> 1.034 / 1.028 mm (N13-34, not touched here). Options:
  (a) switch MCAM_HST_MESH on now (Mastercam's own mesh; the small Raster / OptiRough moves are the mesh, as measured since N13-33);
  (b) keep it off until the Raster / OptiRough differences are explained; (c) on for Waterline only (a mixed rule: a deviation from both).
  Default unchanged (off) until answered.
- N13-35b (2026-11-14, formats/hst_linker.md 32.2) The BRACKET4 scene's default Waterline (gen_waterline, bull tool) is now REFUSED: on one pocket
  (Z -0.975) mchmm's Voronoi construction fails (the DLL too, on the same polygons), and FUN_180407c10's fallback (hmm_zprofile.c l.253-586:
  FUN_18011ce60 on the filter writer, FUN_18014c0a0, a second construction) is NOT DECODED. Before, the op ran our Clipper offset. Options:
  (a) keep the refusal and decode the fallback next (default); (b) let the old Clipper offset run for that case only (a stand-in: a deviation).
- ANSWERED 2026-11-14 (N13-35: off until bull-tool Waterline follows the DLL; resume the Voronoi line) N13-34a (2026-11-14, formats/hst_linker.md 33.6 / 31.7) N13-34 switches MCAM_HST_MESH on once Waterline's contact-angle filter uses Mastercam's weave
  contact. Done for the weave's own loops (ball tools: MOLD BOTTLE op 4 = the DLL vertex by vertex, 98 / 98 passes, cut ours->ref p95 0.002 on / 0.006 off).
  Not enough for bull tools: SWARF op 4's passes are the Clipper offset of the weave region by the flat radius, filtered at the polygon's vertices with
  the mesh normal (ours); with Mastercam's mesh its straight wall runs keep only their ends, so its cut ours->ref p95 is 0.171 on vs 0.004 off (the
  same on master; the links are not the cause). McHmm carries the keep flags through its Voronoi offset (W3 stage 3, not ported). Options: (a) keep
  the switch off until W3 stages 1-3 are ported (SWARF op 4 then follows the DLL); (b) switch it on now, accepting SWARF op 4's regression (every
  other measured surface-drive op is equal or better: SWARF_METRIC 3 ours->ref 0.53 -> 0.05 mm, MOLD BOTTLE 0.006 -> 0.002, Raster within 0.0003,
  OptiRough TUTORIAL 7 op 5 p95 1.020 / 1.032 -> 1.034 / 1.028 mm); (c) switch it on for ball-tool Waterline and the other styles, keep the old mesh for flat-radius Waterline (a mixed rule:
  a deviation from both). Default: (a).
- ANSWERED 2026-11-14 (N13-34: off until the weave-contact fix) N13-33a (2026-11-14, formats/hst_linker.md 27.5 / 27.6) N13-33 keeps MCAM_HST_MESH off "until the remaining surface kinds are ported".
  Now every surface drive of the corpus's HST ops is ported and DLL-matched (kinds 0, 1, 8, 10 over them); kinds 2 / 4 / 6 / 7, the trim
  repair and polygon meshes are decoded as far as 21.5 says but NOT PORTED (no corpus HST drive uses them; an op that has one would be
  refused with the switch on, as solid drives (Parasolid) and a non-Top Cplane are). Options: (a) keep it off until those are ported too
  (strict N13-33); (b) switch it on now, with those refusals (no stand-in: such an op fails with its NOT PORTED / NOT DECODED message
  instead of using the OCCT / mcs_mesh mesh). Measured (27.6): with the switch on the DLL harness reproduces the stored Waterline
  levels and paths (p50 0.0002-0.0003 in), OptiRough TUTORIAL 7 op 5 generates (p95 0.12 mm) where master's mesh fails "nothing to cut"
  (pre-existing), the port's own Waterline SWARF 4 gets worse (ours->ref p95 0.002 -> 0.172 in: its contact-angle normal from the mesh),
  Raster is unchanged within 0.0003 in. Default: (a).
- ANSWERED 2026-11-14 (N13-33: off until the remaining kinds are ported) N13-30a Make MCAM_HST_MESH the default?
- ANSWERED 2026-11-13 (N13-23: no DLL stage oracle; no licence answer, stub or buffer pre-allocation, the harness stays stopped;
  port stages B-F from the code and check end to end against the stored NCI) SC-2 (2026-11-13, formats/surf_classic3.md 12.7) Under N13-22 the mcmsurf oracle stops in mccore, not in mcmsurf: FUN_1800135a0's
  first step FUN_18029e890 (decomp/mcmsurf_all.c l.436954) calls mccore alloc_nc_all, which allocates mccore's global NC work buffer
  once (mccore 180020050, asm): size = 0x80000 bytes if GetProdEnableBits() & 6, else 0x117fba0 bytes. It is a memory size chosen from the
  product bits, not a refusal, but it is a licence query on the path, so per N13-22 the run stops (exit 5, "licence query reached from
  mccore 0x180020069"). Every stage needs that buffer (edge_setup, pl2MemBufSetup in the same function; the scanner uses
  pl2MemBufRemainFit / edge_mark). Nothing was worked around. Options: (a) stop here: no DLL stage oracle; the Constant Scallop port
  is checked only against the stored NCI (25451 moves) once all of stages A-F are ported; (b) another way you approve. Default: (a).
- ANSWERED 2026-11-13 (N13-22: option (b); never answer, patch, stub or emulate the licence check, stop at any licence code on the path;
  done: tools/peloader/mcmsurf_lmm.c lmm_setup - it stopped again, in mccore alloc_nc_all, see surf_classic3.md 12.7) SC-1 (2026-11-13, formats/surf_classic3.md 12.7) The mcmsurf.dll oracle of the classic finish ops (`peloader mcmsurf.dll --lmm`, Mastercam's
  own bnci_surface on a corpus op, so every stage of the Constant Scallop port can be checked against the DLL's own temp files and NCI) now
  runs into bnci_surface's product check FUN_180012d60 (decomp/mcmsurf_all.c l.12786ff): it asks Mastercam.dll GetProdEnableBits /
  product_level_ok_no_warn (the licence level: Mill 3 needed, else post_warning 0xed / 0xfb and no toolpath). Mastercam.dll is not loaded,
  so the harness must answer these imports. The tpif oracle's rule is "nothing in the licence code is patched, bypassed or emulated", so
  nothing was done. Options: (a) answer GetProdEnableBits / product_level_ok_no_warn as your installed licence does (Mill level 3),
  i.e. emulate Mastercam.dll's answer to the licence query inside the test harness only (the app itself never calls them); (b) do not
  touch the licence query: enter below bnci_surface (FUN_1800135a0 / the stage functions, as every other unit oracle calls engine
  internals), with the harness repeating bnci_surface's setup (read_appmch_cfg, the EMM decision, surf_sel_bits, msurf_map, ...) -
  more glue, so more risk that the harness differs from Mastercam; (c) neither: the scallop port is checked only against the stored NCI
  (no stage oracle). Default until you answer: (c); the harness stops at that import.
- ANSWERED 2026-11-14 (N13-27: option (b), the linker geometry in mm as mchmm does) M1-L1 (2026-11-13, M1 twelfth pass, hst_linker.md 18.3) The HST linker's lead test (N13-21: strict on our own values). With the passes plan
  now equal to mchmm.dll's, PARALLELSTEEP op 5 and RESTPASSES op 18 differ from the DLL (and the stored NCI) only in the first approach:
  at a flat pass start the test compares two values that are both R^2 (0.005625), and on the port's numbers one is 2 ulps larger, so the
  lead-in arc is "blocked" and the approach falls back to the SAFE plunge; the DLL keeps the arc. The DLL computes in mm (the macro's x 25.4),
  the port in the part's unit; the DLL's operation order alone did not change the result. Options: (a) keep N13-21 as is (SAFE first approach
  on these ops); (b) run the linker's geometry in mm as mchmm does (no deviation: Mastercam's own unit; the tie may then fall the DLL's way, or
  not - still strict on our values); (c) DEVIATION: treat an exact tie within a few ulps as clear. Default: (a) until answered.
- ANSWERED 2026-11-12 (N13-10: decode the method-1 path 0x141f and port it; refused until then) SS-8 (2026-11-12, S7, formats/surface_selection.md 8.1) Which check-surface method for HST Waterline / Raster / Spiral / Radial /
  Project: Mastercam takes it from the registry value "HST check trimming method" (mutlGetHstCheckTrimmingMethod; 1 = the kernel trims
  the passes to the checks, 0 = the checks are machined as drive; absent in your hive -> 1). Method 1's plan (Edit Passes to Surfaces
  0x141f) is NOT DECODED, so such ops are refused. The only corpus op with checks, TUTORIAL 2 SWARF_METRIC op 3 (Waterline, 43 checks),
  was generated by its author with method 0 (its record 0x172c = 0). Options: (a) refuse (default, as Mastercam on your machine would
  use method 1); (b) add the setting to our Configuration (default 1 = refuse; 0 = merge, as decoded); (c) DEVIATION: for a stored op,
  use the method its record 0x172c says (Mastercam recomputes it on regeneration). (a) is in place. Measured with method 0 forced
  (MCAM_HST_CHECK_TRIM=0, testing): SWARF_METRIC op 3 cutting ours->ref p95 13.36, length 11507 vs 10239 (drive only: 1.27 / 10473) -
  the stored NCI is NOT method 0's, so its 0x172c = 0 does not tell the method used; (c) is not supported by the data.
- ANSWERED 2026-11-12 (N13-8: bodies + a Body / Face toggle; DONE 2026-11-13, surface_selection.md 6 "N13-8 / N13-9") SS-6 (2026-11-12, S4, formats/surface_selection.md 6 "S4") A click on a solid in the drive / check prompt: body or face? Mastercam
  decides by the Selection Bar's solid buttons (OnSolidsSelectBody / Face toggle the pick mask); their state when the 3D toolpath
  selection starts is NOT DECODED. The port picks whole bodies (every 2017 corpus 3D op references whole bodies) and faces only via
  the core flag ms_sld_faces (script drvfacemode:1) - there is no button for it in the Qt app. Options: (a) keep bodies, add a
  Body / Face toggle to the Qt app as Mastercam's Selection Bar buttons (default proposal); (b) decode the Selection Bar state first.
- ANSWERED 2026-11-12 (N13-9: worker thread + progress; DONE 2026-11-13) SS-7 (2026-11-12, S4) Generation after the picks that follow the op dialog (plunge corners, blend / curve chains, start point) runs
  on the UI thread without the progress window the op dialog's OK uses (ours). OK, or move it to the worker thread (front-end work)?
- Note for the user (S4): the brief said "Esc at each prompt -> 427"; the decompile says Esc in the drive / check prompt deletes the new
  op at once without asking (msurf_assoc's cancel flag, LAB_180017532), and 427 is asked for the op dialog's Cancel, a failed pick
  after the dialog and a failed generation. The port follows the decompile.
- ANSWERED 2026-11-12 (N13-7: refuse with a message) SS-5 (2026-11-12, S3, formats/surface_selection.md 5 / 7.4) A stored solid face pick (SldToolPOp face list) names its face by an McEptr
  record; Mastercam finds the XT face only from the names a Parasolid replay of the history re-creates (FUN_180269310), using the stored
  box centre just to choose between faces of the same name. We cannot replay. (a) leave stored face picks unmapped (default: S2 / S4
  treat those faces as NOT DECODED - refuse to regenerate such an op, or skip the faces with a message); (b) DEVIATION: map each stored
  face to the XT face whose own box centre is nearest the stored point (Mastercam's tie-breaker over all faces; our box is not
  Parasolid's, so it can pick another face); (c) emulate the history replay (not feasible). Affects 10 faces in 8 corpus refs
  (5-axis CURVE / DRILL TIP tutorials, 2018 Propeller); whole-body refs (all 3D ops of the corpus) are not affected.
- ANSWERED 2026-11-12 (N13-3: yes, own ray test) SS-1..SS-4 (2026-11-12, N13-2 / S1, formats/surface_selection.md 5): SS-1 may a solid-face click be resolved by a ray against our own
  tessellation of each XT face (Mastercam's Parasolid pick sld_array_pick is NOT DECODED), the lists / types / storage staying as decoded?
  SS-2 move the start point / plunge corners / blend chains picks after the op dialog as Mastercam does (default), or keep T-2 (before)?
  SS-3 the Configuration - Toolpaths "Toolpath/surface selection" group (Drive / Check / CAD file / Containment / Show dialog): add it to
  our Configuration now or later (the flow reads it either way, Mastercam's defaults otherwise)? SS-4 ops with solid drive / check faces
  stay refused at save until the SldToolPOp writer is decoded (stage S6) - OK?
- ANSWERED 2026-11-12 (N13-1: option (b), the existing substitute with a measured agreement rate) IF-2 (2026-11-12, N13, formats/interfacial.md 14.3) Silhouette Boundary drops every kernel curve for which mcce.dll's
  MCCECalcOffset(1, -|10 x tessellation tol|, the curve as a pock_bound, mode 0x100) returns nothing. The bound is ported
  exactly (viewer/ifk/ifk_offchk.c); MCCECalcOffset's offset core is NOT DECODED (also for the MCCE port, which uses a
  Clipper / own-construction substitute: mcce_engines.md 6.13). Observed with the DLL: kept iff the loop is wider than
  2 x 10 tol with its orientation matching "no parent = CCW"; open curves dropped. Options: (a) decode the MCCE offset core
  (about 175 functions, mcce_port_plan.md) - the Mastercam default; (b) use the existing exact-offset substitute
  (mcce_dyn.c sl_offset_m) for this yes / no test, checked against the DLL with `peloader mcmsurf.dll --mcms` O cases;
  (c) keep Silhouette Boundary greyed until (a). Recommendation: (b) with a measured agreement rate, (a) later.
- ANSWERED 2026-11-12 (N12-1: decode it, no OCCT stand-in; PARTLY DONE 2026-11-12: untrimmed NURBS surfaces ported and matched to the DLL, interfacial.md 12; trimmed surfaces next, solids need Parasolid) IF-1 (2026-11-11, O3 Interfacial): Turn Profile / Silhouette Boundary tessellate the selection with Mastercam's own
  wr_stl -> surf_to_stl -> make_surf_polygons (mccore, formats/interfacial.md 10.2), written as an ASCII STL (float values
  printed with %f). make_surf_polygons (and how solids are turned into surfaces for it) is NOT DECODED, so the kernel
  input cannot match Mastercam yet. Plan by the Mastercam default rule: decode make_surf_polygons. Question: until then,
  may the kernel ports be fed from our OCCT tessellation for testing / a preview (a deviation), or must they stay
  unused until make_surf_polygons is ported?
The 2026-11-09 decisions are answered (`user_decisions.md` N9-1 to N9-7). Queue, none started:
- N9-2 DONE 2026-11-09: Waterline contact angle limits other than 0..90 refused again (MCAM_WL_ANGLES=1 = diagnostic only, waterline_oracle.sh).
- N9-5 DONE 2026-11-09: Pocket Constant Overlap keeps the ring-closing record (decompile / DLL; differs from the stored NCI). The entry moves too: the next ring starts from the record.
- N9-1 DONE 2026-11-09: references updated after N9-2 / N9-5: gen_waterline 2742 points, gen_arearough 21127, gen_spiral 2511, rt_pock_refused 88, and rt_pock_cospiral 271 (changed by N9-5). gen_waterline: only the tolerance changed in 341327b; measured 5404 points at tol 0.005, 2742 at 0.0125 (old reference 14182 not reproduced at 0.005, not explained).
- N9-3 DONE 2026-11-09 (merged e3fe08b): Pocket types 2 Island facing, 3 Remachining, 4 Open pocket generate; each with its refused cases in pocket_engine_b6.md. No stored op of these types: DLL pieces checked, the ops unverified against Mastercam. A provenance audit of this round is running.
- N9-4 Flowline: start (about 39k decompiled lines, 1 stored op).
- N9-6 / N9-24 Stock Model generation and Wireframe Silhouette Boundary / Turn Profile: decompile Interfacial (ifsweep.dll + interfacial*.dll) and tpiftools.dll. STARTED 2026-11-11 (N11-4): formats/interfacial.md. Turn Profile kernel decoded and ported (viewer/ifk, self-test tools/tests/ifk_spinsil_test.sh ALL PASS); not wired into the app; oracle deferred (N11-5). Next: CurveXferMC curve-file writer, the mcmsurf side (wr_stl -> chains), Silhouette Boundary (reuses Shell2D), then Stock Model.
- N9-7 Contour Subprogram on LinuxCNC: M98 / M99 (0 of 194 Contour-family ops use it).
- N9-8 / N9-9 / N9-10 DONE 2026-11-09 (merged e3fe08b): Contour Remachining clearance as % x D; FUN_1800cd350 ported, the collapse rule gone; Open pocket and Remachining inferred items with code decoded, the rest labelled in pocket_engine_b6.md.
- N9-11 to N9-14 (before Flowline): fix the audit findings (formats/audit_2026-11-09_pocket.md), the four Standard Pocket problems, Contour Remachining's 0x1278 and 25 / 1, Facing panel 3002; then an independent review.
- N9-16 Wireframe to 100 %: splines, curves on surfaces / solids, the other missing commands, and an accuracy audit of the live commands.

Known failing (identical on plain toolpaths2 1985764+): wf scene bbox_cyl_pushpull (cylinder r 70.0532 / centre 49.9739, 25.0464 after the push-pull; golden r 70, centre 50, 25). Bisected 2026-11-11: first bad d75f566 (decoded Rectangle order, N9-22), as recorded in formats/audit_2026-11-09_wireframe.md 2b: bcyl_fit (matches the decompile) depends on the points' visiting order; Mastercam's points for a solid come from its own facets (FUN_1800587c0, TMP.STL), ours from our mesh, so neither value is Mastercam's. Settled only when Mastercam's solid faceting is ported; the reference stays unblessed until then.

Stale reference (2026-11-11): ~/mastercam-re/regress/base (fileop_cmp) gives 164/189 differ on toolpaths2 997bece itself (outputs identical before and after the O2 merge, 205 files), i.e. the baseline predates accepted toolpath changes; it needs re-baselining with the reasons per op before fileop_cmp is useful again.

Still waiting on the user:
- ANSWERED 2026-11-12 (N12-2: build the view exactly; DONE, see the top) O2 Curve Surface (formats/wireframe.md "Curve Surface"): the ordering of a curve's pieces (project_chains_onto_surfs LAB_180569df8) measures
  the 2D distance in a view whose z is the surface normal, made by find_view_k(n, .., create) (it may also take an existing view within
  2e-7 of n). Ours computes the same distance as |d - (d.n) n| without views: equal up to rounding, it can only change a tie between two
  pieces' ends at tol. Keep it, or build Mastercam's view (find_view_k / make_view_k) exactly?
- Mastercam on Windows: the solid proof file test, test parts for 3D roughing, and D3 (does the dirty X show on expanded / selected ops?).
  Checklist for the user: formats/windows_checklist.md (N11-3). Q31 answered (N11-1), Dynamic default kept (N11-2).
- ANSWERED 2026-11-13 (N13-18: on by default) M2 offset (2026-11-13, branch worktree-agent-a8fe68dcaeede06c4, mcce_port_plan.md 9 "M2 offset"): the Dynamic Mill link region sets
  S1 / S3 / S4 now come from the DLL-exact MCCECalcOffset port (1411 / 1411 unit cases identical to mcce.dll); on by default, MCCE_DLLOFF=0
  gives the old Clipper / own construction. Against the X9 NCIs it is mixed per op: 9 ops better (v11 / v12 17 0.202 -> 0.072, v6/7/8 31 max
  0.226 -> 0.102), 11 worse (v11 / v12 10 0.331 -> 0.393, v9 46 0.150 -> 0.164, the rest +0.001..0.003; v11 1 / v12 23 max 0.086 -> 0.205,
  which is what mcce.dll's own engine gives on the same input). mcce.dll's engine on our input now agrees record for record much further
  (v12 10 / 17 / 23: first difference record 0 -> 443 / 262 / 540). Question: keep it on by default (it is what Mastercam computes; the
  remaining gaps are downstream, e.g. v12 10 after record 443), or keep the old sets until no op is worse at p95?

## Day run 2026-11-28: Solids

### S17 Variable Fillet / Face to Face Fillet (branch solid-fillets2; formats/solid_fillet.md 12 / 13)
- DONE: Variable Fillet decoded (panel, the radius items, the seven Vertices / Radius commands, record, sld_var_fillet -> BLECVR options) and ported
  (create / edit / save / reopen / undo; scenes vf_*); the 18 corpus variable fillet ops re-serialise byte for byte.
- DONE: Face to Face Fillet decoded (panel, the two selections, the hold lines, SldFXFOp type 0x1e record, PK_FACE_make_blend's inputs) and ported for
  Type Radius between faces that share edges (scenes fx_*); the 21 corpus SldFXFOp ops re-serialise byte for byte.
- Open (user) V-1: the law between the radius points. Parasolid's (BLECVR with option 0x3e85 for Linear, without for Smooth) is NOT DECODED; the port
  builds Linear = straight lines between the points (sampled into OCCT's UandR), Smooth = OCCT's smooth interpolation through the points. Accept, or
  another rule? (The tooltips speak of the "end condition at non-tangent edges", not of the law.)
- Open (user) V-2: an OCCT variable fillet failure shows SOL-F4's box (sld 538 + 665); Mastercam would show sld 565 for a BLECVR error or 538 (+665)
  for a fix_blends fault. Keep SOL-F4's box?
- Open (user) V-3: a radius 0 at an edge's end (Mastercam's dialog allows >= 0 there, min -tol) cannot be built by OCCT: refused "NOT PORTED". OK?
- Open (user) V-4: decode the marker slide (mcgeomsld FUN_180042bb0, used by Dynamic FUN_1801c2070(app, 0) and Position FUN_1801c4890) to enable
  Dynamic / Position; until then both are greyed in the panel and refused "NOT DECODED" by the core.
- Open (user) V-5: a variable fillet whose OCCT contour runs onto an unpicked tangent edge (Propagate along tangencies) is refused "NOT PORTED" (no
  radius points there; what Parasolid puts there is NOT DECODED). OK?
- Open (user) F-1: Face to Face Fillet is built only where the two selections meet along edges, as OpenCASCADE's edge blend of the common edges
  (the same rolling-ball surface, [inferred]); faces that do not meet, Width, Hold line, Continuous curvature and a help point are refused "NOT PORTED".
  Accept this subset? (Note: the only Mastercam op in the corpus has Continuous curvature on.)
- Open (user) F-2: an OCCT face-face failure shows a box captioned and worded sld 568 "Failed to create the face-face blend" (Mastercam adds the
  Parasolid error code / text, which OCCT has not). OK?
- Open (user) F-3: a blend face OCCT makes at a vertex where common edges meet gets kind 0x53 without refs (Parasolid's topols pair has no
  equivalent there). OK?

## sld-names2 (2026-11-30, formats/surface_selection.md 7.10-7.12) - open
- Shared names of an op before the last (Parasolid reorders a body's faces through later ops: 56 / 279 earlier ops out of order) - NOT DECODED.
- Shared EDGE names by order (no edge <-> XT matching yet).
- Boolean split / imprint naming (203 solids "names differ", e.g. BRACKET4, CURVE 5 AXIS op 1), Boolean ops (kind 0x3d tool copies), Thicken / Pattern /
  primitives after other ops / Sweep / Loft / Shell / Trim in the replay.
- Revolve reverse / thin flags (+0x30..+0x3f): which byte is which. DONE 2026-11-30 (sld-rev-axis, SPE-5): +0x30 reverse, +0x38 thin wall, +0x3c direction.
- Item 3: the corpus' SldToolPOp face picks (CURVE 5 AXIS, DRILL TIP) still do not replay (7.12).
- NEXT (user SLD-N3): Boolean face splits - first look and steps in formats/surface_selection.md 7.13 (BRACKET4 op 1: the replay has 8 extra records; hypothesis: Parasolid merges tool faces flush with target faces, named_boolean does not unify same-domain faces).

## sld-rev-axis (2026-11-30, SPE-5; formats/solid_revolve.md "Axis, Reverse Axis, flags", solid_history.md 10.11)
- DONE: the Revolve panel's axis decoded (mcgeomsld.interop ilspy + mcgeomsld SolidsRevolveApp / Dialog): +0x10 / +0x18 = the picked line and its
  pick parameter, Reverse Axis = +0x18 <= 0.5 ? 1.0 : 0.0, +0x30 reverse byte (no panel field), +0x38 Thin Wall, +0x3c direction, +0x40 / +0x48
  thicknesses, defaults (0 / 360, 0.1 / 0.1). Ported: Reverse Axis / Select Axis in part-solid Revolve edits, Reverse Axis revolves saved with
  history, the +0x30 replay. Scenes rv_revaxis_save, pe_rev_pinch_revaxis, pe_rev_selaxis, pe_rev_axis_refused.
- DONE SPE-8 (user: remove it): the two-point axis mode is gone from the Revolve command / panel (core + Qt): Select Axis takes a line only
  (FUN_180151660), Reverse Axis does nothing without one (FUN_180151030), the validator (sld 2060) wants a line; scene rv_axis_points dropped,
  pe_rev_axis_refused without its two-point step. A project written earlier with a two-point revolve still loads and regenerates; its save
  stays a brick. Thin-wall thicknesses: 0.1 / 0.1 in both units, from the stored data (SPE-8).
- Open: the axis selection before the panel when no axis is held (FUN_180151ce0 -> FUN_180150490: get_event right after the chaining) - here
  the panel opens with "(None)" and Select Axis.
- Open: thin-wall revolve (ps_swing_wire; replay and names NOT PORTED); the angles' session carry-over (FUN_18014ea80); the pick parameter as
  t_on_line unclamped (ours clamps to 0 .. 1); an axis line that belongs to the chain (FUN_180111cb0 projects it to the active plane:
  FUN_18000d480 / FUN_18000b300) - not ported; a part-solid revolve edit whose new axis line was drawn after opening (ours: refused).

## 2026-12-02: lathe machine group (branch lathe-mgroup; formats/lathe_machine_group.md)
- DONE: Machine > Lathe (ribbon) and Toolpaths manager Groups > New Machine group > Lathe make the lathe machine group and its toolpath group on
  a new part. The lathe toolpaths menu and the Turning gallery are then enabled. The group is saved as .mcam (the lathe base: new_base with
  lathe = 1), reopened by mcam_load, and replayed from the project's MGROUP LATHE line. Scenes lmg_ribbon_face, lmg_menu, lmg_save_reopen,
  lmg_project, lmg_second (op suite).
- NEXT BLOCKER (not started on this branch): a tool source for lathe ops on a new part - L-10 "Show library tools" / the lathe tool
  library (config 2351 Lathe Tool Library). A lathe op on such a part needs a tool. The part has no LTL_ID tools, and "Show library tools" / Select library tool is NOT PORTED
  (L-10), so Face / Finish are refused at OK.
- Later (LMG-1, user 2026-12-02): port CCNCMachine::SaveToDb of the config 25001 .mcam-lmd and its control (A12 / A13 / A15 / A21 / A22 / A23 / A24 / A26 records).
- Open (LMG-2): which step resets the lathe block (+0x1698..+0x189f) and the tool settings to InitGroup's hard-coded values in Mastercam's own
  new lathe groups (UnDefineComponents / CreateNewMachine / the sheet?).
- Open: NCIPrefix(op_group) (+0x45a), the default_to_groups_color config key, the "(((-)))" config string form and InitFileName's naming
  rules (config 22000-22011), SetGroupViews / SetWCSToLatheDefault (lathe planes), import_matl_ent from the machine's material library.
- Open: the toolpath group's +0x355 (Mastercam writes the expanded, untokenized path; the <APP_DIR_SHARED> expansion is NOT DECODED), and
  +0x1150 (-1 / -2 in the measured parts, unknown source).
- Open: a second machine group (LMG-7: refused, user 2026-12-02); the lathe group sheet's Stock Setup page (LMG-6: the sheet opens without it). The Properties row now shows "Properties - <machine comment>" for every
  part (AppendGroupMachineDescription), no longer "Properties - Mill Default" for all.
- FIXED 2026-12-02: the Files page's "Invalid file name \OPS\LATHE_MM.mcam-defaults" on the new lathe group. The control's page-2
  ent holds file_ctrl at +0x80 (CControlInterface::GetControlFiles @180049ec0, mccontrol_all.c l.49627: returns local_2958 + 0x80) in
  2017 / 2018 files (header +0x6a 0x13 / 0x14); mcam_load read every page-2 string (NC path, OpLibFile, OpDfltsFile, NCSuffix) from
  +0x8e, which is where X9 (0x12) files have them. Measured over 1691 page-2 records (PARTS, ~/mastercam-re/files, the 2017 shared
  folder, <cad-files>). lib_host's "mill\" retry (ours, it was covering the misread) removed.
  Open: X8 and older (0x11 and below): one measured record, base later still, not read correctly (as before).

## 2026-12-02: mill machine group and the first toolpath (branch mill-mgroup; formats/machine_group.md)
- Done:
  - Machine > Mill > Default and Groups > New Machine group > Mill (the sheet with its Stock Setup page) make the mill machine group and
    "Toolpath Group-1" on a new part.
  - The first toolpath on a new part without a group makes the same groups silently (OMgetActiveGroup(1)).
  - A saved new mill part now holds Mastercam's 2 groups, not the defaults library's 10.
  - `MGROUP MILL` is written in the project file.
- Answered (user 2026-12-02): MMG-1 (a) File > New follows config 16017 (the user's 3 = Design: no group, no toolpaths until Machine > Mill /
  Lathe; formats/machine_group.md 5); MMG-3 (a) kept.
- MMG-2 (user 2026-12-02): keep colour 12 / +0x13c 0 until the config setting behind it is decoded. TODO: decode default_to_groups_color's config key
  (Mastercam's "Machine Group-1" mill groups carry the main colour and +0x13c 1).
- TODO (MMG-1): a new Design part's save without a group block and machine / control / tool records (measured: 179 groupless sample parts);
  a machine group made on an opened part without one; File > New with 16017 = 2 (wire group; 5 = router done in router-mgroup); the product after opening a
  part without a known machine group (FUN_1802a07c0's FUN_180260fb0 call, arguments lost in the decompile); MCMDFileExtension::Version's
  version rule. Scene files not in the regression set (align, newop_audit, planes, rt3d, textcheck, tool) got the
  same cmd:Mill steps but their goldens were not re-run.
- NOT PORTED:
  - (DONE 2026-12-02, branch router-mgroup: the router group, formats/router_machine_group.md.)
  - ForceArrowIntoToolpathGroup's message 160 ("Toolpath operations cannot reside in a Machine Group...") on the manager's
    Mill toolpaths menu. Its gate this[0x7428] is NOT DECODED.
  - SetWCSToLatheDefault for a mill machine on the ribbon path (FUN_18026d430 calls it for every type). NOT DECODED.
  - InitEmptyTree's callers. NOT DECODED.
  - A second machine group (LMG-7), wire and mill-turn groups.

## 2026-12-02: Multiaxis Rotary 4-Axis (branch mx-rotary4; formats/mx_rotary4.md)
- Done: mcmultiax.dll (2017) in Ghidra (~/mastercam-re/work/mx/proj, full dump work/mx/dump/mcmultiax_all.c); chain bnci_rotary4ax ->
  mcmsurf bnci_surface decoded (formats/mx_rotary4.md 1-5); viewer/mx_rotary4.c: op fields, g 11 record codec, kind rule, axial NCI writer
  (FUN_1802c7ca0 + FUN_1802cd040); tools/tests/mx_rotary4_test.sh: codec / kind 13 / 13 ops, axial writer MATCH 667 / 667 (2 files).
  cam_cli / app: opcode 46 refused with the reason (cam_fileop.c).
- NOT PORTED (decision M-4 PENDING): the axial engine FUN_1802c86a0 + tmpmm2 + FUN_1802ca9d0 linking; the around engine (FUN_1802a14e0 /
  FUN_1802a0710 / FUN_18035d150) and its writer FUN_18029f160 / FUN_18029e8f0 with RapidAroundSafetyZone (mcmultiax @180029f90) -
  NOT DECODED, needed to explain the 51 / 41 links of DAMP op 5.
- NOT DECODED: msurf_slice_dist for op 46 (short-gap %); FUN_18007bc90 (record +0x0c flag); the Rotary op dialog / defaults (not in
  mcmultiax.dll; mcui5ax.dll not imported); safety zone on (no corpus op).
- TODO (M-5 PENDING): show stored g 11 records (mcam_load.c nci() skips them).
- Gallery Multiaxis items stay greyed; backplot with tool axes waits for a MATCHing regeneration (M-3).
- Suites vs rg_m9 (2026-12-02, offscreen): op 91/791 (rg_m9 95: the 4 that no longer differ are the pock-spline / nurbs_cap scenes
  re-blessed in f4af7df9 after rg_m9 ran; no new diff), wf 1/545 (same: bbox_cyl_pushpull), misc 5/129 (same list).
## 2026-12-02: new Lathe Groove, chain definition (branch lathe-groove-new; formats/lathe_groove_new.md, lathe.md 18) - Q-LGR5
- Done:
  - Lathe toolpaths > Groove (manager menu and the Turning gallery): lathe_groove 0x1801a3530 -> CLGrooveTp::lgroove 0x18007e900 ->
    get_groove_geometry 0x180085070. The Grooving Options dialog 2476 (Chain / Manual at the start, the point mode kept for the session), the lathe
    chaining type 1 with the 0x44 prompts (2151 / 5223), no chain or Cancel -> no op, no message.
  - The op: the 0x3e defaults record, op +0x11d8 = 3, opcode 0x44, reset_lathe_op_prm_defaults' lead block; the tool pick runs CalcGrooveAngle
    (op +0x11f0) and IntelliSetEEVector's groove branch; the tool page's finish feed / spindle rows on op +0x15d0.. (lnop_ffeed).
  - The sheet: tool page + Groove shape / rough / finish pages (tables generated from the templates and the three tsv files), their init / MapToDlg /
    MapToOp rules, OD / ID / Face / Back, the radios / combos / enables; the undecoded sub-dialogs greyed or refused with a citation.
  - gen_lathe_groove_new (cam2d.c) and the save (mcam_saveops.c, the Finish / Rough branch).
  - Oracle: TUTORIAL #1 op 4's 58 moves MATCH from a new Groove (tools/tests/lathe_groove_new_test.sh, lgrv_new_*); op scenes lgrv_new / lgrv_opts /
    lgrv_nochain / lgrv_mill_grey.
- PENDING (user_decisions.md): LGN-1 (the other four definitions shown enabled and refused), LGN-2 (the Mill-Turn test switch).
- TODO / NOT DECODED: 1 Point / 2 Points / 3 Lines / Multiple chains; the shape page's Plunge / Floor picks, CLAdjCtour, VerifyCorner; the rough
  page's Peck / Depth Cuts / Steps / Filter / Tool Inspection; the finish page's corner dwell (AnalyzeGrooveFloorCorners), back offset, Select
  Overlap, Lead In, comp combo items, wall backoff conversion; GrvOuterBdryCtour (Use stock for outer boundary is on by default when the group has
  a stock polygon, so on lathe.mcam_8 the engine refuses it); the engine's arc-in-contour plunge and finish rapid with components (lathe.mcam_8).
- Lathe Point (opcode 65): not started in this run.

## 2026-12-02: Lathe Groove - Use stock for outer boundary, arcs, components (branch lathe-groove-bdry from lathe-groove-new; formats/lathe_groove_bdry.md)
- DONE: GrvOuterBdryCtour 0x180036090 / OpOuterBdryCtour 0x180037a50 for opcode 0x44 (viewer/lathe_appbdry.c: InitVars groove path, FindOuterBdryPts,
  AdjustStockBdry, CalcBdryPtsNAngles, MakeOuterBdryCtour, SetGrvLeadInOutLines 0x180039200, AdjustCtourRec / AddLineToCtourRec 0x1800106a0,
  dist_pt_l mccore 0x1804b32a0). GetActiveLatheGroup 0x1801c4000 decoded: types 1 AND 6 (lathe_stock.c lathe_active_group; lathe_op_stock /
  lathe_touch_open / lathe_rapid_apply use it). ODTool 0x180153810 (lathe_tool.c). The view origin is no longer refused by the groove engine.
- Q-LGR1 oracle: TUTORIAL #1 op 4 with its stock flag (3) and view origin AS STORED: 58/58 moves, max dev 0 (the --rp 0xbd0:00 / 0x788:0 stand-ins
  and LATHE_GROOVE_TEST_ORIGIN0 are gone). Remaining stand-ins: LATHE_NEWOP_TEST_MILLTURN (LGN-2: which group is current) and
  LATHE_GROOVE_TOUCH_NONE (Q-LGR6: MakeGroovingToolGeo NOT PORTED).
- DONE (B): arcs met by plunge lines / moves (intersect_hline_ctour / line_ctour_intersect / TruncCtourAtY arc branches), finish arc records
  (wr_arc_move), TestPointWRTCtour with arcs, add_rapid_pts with components (CalcRapidPts; OpTypeFromGrooveAngle 0x18010fdf0 and the groove branch
  of GetPlungeDirection in lathe_rapid.c), check_backoff_collision's component test + CheckGrooveBackoffMove. lathe_touch_open now sets
  OpActiveSpindle (was left 0).
- DONE (C, UNVERIFIED): op scene lgrv_gen_lathe - a new Groove (chain) on lathe.mcam_8 generated end to end (182 moves, tool T1, components).
  lgrv_new re-blessed (was refused on the stock flag, now generates). millturn.mcam_8: no groove scene made (no chain picked - time).
  op_compare.sh skips "#" lines (scene comments).
- D (Lathe Point): bnci_lpoint re-read, formats/lathe_thread_drill.md 3.2 (the plain rapid is a gr_lin_move G0; update_boundaries_point's
  ToolDiffLin / ToolDiffRapid + warning 0x2c3 with components). NOT PORTED.
- TODO: MakeGroovingToolGeo 0x180185db0 (GRVINSERTCLASS MakeSvkGeo / MakeTNGeo, Offset / Straight / IDFace grooving holders, RotateInsert) - removes
  LATHE_GROOVE_TOUCH_NONE and makes the component paths reachable with grooving tools; add_rapid_pts' FUN_1801147c0 detour; CalcRapidPtsRhLh;
  opcodes 0x3e / 0xd4 and op +0x11d8 == 4 in CAppBdry; a millturn.mcam_8 groove scene; Lathe Point port (ToolDiffLin / ToolDiffRapid).
- Suites (worktree, vs rg_m9): op 95/798 (rg_m9 95/791) - +lgrv_new (explained above, re-blessed), -rt_face2d_nurbs_cap / rt_pocket2d_nurbs_cap /
  rt_pocket_spl_stepback_arc / _first (pass here: goldens re-blessed at f4af7df9 after rg_m9), +lgrv_gen_lathe (new, blessed); "MISSING golden
  mx_disp_curve / mx_disp_rotary" = stale files in the reused output folder (no such scenes in the repo). stockplanes 18/146 (rg_m9 19: gp_project_newpart
  re-blessed at f4af7df9). misc 5/129, wf 1/545: identical sets. lathe_*_test.sh all OK; lathe_oracle.py lathe.mcam_8 / millturn.mcam_8 unchanged.

## 2026-12-03: int-m16 follow-up
- prb_regen (stockplanes): Regenerate of prb_ex1 op 2 (tool plane id 9, a chain of a solid) is refused again (ctour-flat-fix 2f5a304e), but the
  refusal now comes from cam_generate, so cui_dirty.c regen_finish prints "%s: %s" with the stored op's empty name: the message starts ": a view
  on one of the part's planes ...". Golden re-blessed with that text; make regen_finish fall back to "operation N" when the name is empty.
- Solid-chain edge resolution in fileop (cam_chain_from_idns takes the solid's whole outline, not the chained edge): prb_ex1 contour op 6 is
  20 mm off and drill op 5 finds no points (both since before int-m16). How Mastercam resolves the chained edge is NOT DECODED.

## 2026-12-03: mdef-ui3 (branch mdef-ui3 from mdef-ui2 418a93cd; formats/machine_def_ui.md 4.3 / 6.2, machine_def_pages.tsv)
- DONE (MDU-6): the component pages show the component's values read-only: per page class DoDataExchange (vtable +0x210) + the fill
  (+0x380 from OnInitDialog +0x2f8) decoded for 43 pages (formats/machine_def_pages.tsv, cited); ported in cui_mdef_pages.c for 1224,
  1277, 1273, 1275, 1260, 1219, 1220, 1225, 1226, 1180, 2519, 1187, 1181, 1188, 1182, 1189, 1197, 1198, 1199, 1232, 1248, 1253,
  1268, 1269, 1184, 1185, 1266 + the shared geometry controls; checked against LATHE DEFAULT / ROUTER DEFAULT / the mill-turn
  advanced / WIRE DEFAULT (scenes mdef_pages_lathe / mdef_pages_router).
- DONE: reader API for mdef-read3 (commit 1008ea46, viewer/mdef_read.c/.h only): mdef_a38_params / mdef_comp_params (ClassEnt
  archive fields at their Params offsets) and mdef_ctrl_search (fix_paths' control search). mdef-read3 to adopt / keep at merge.
- DONE: menu rule tightened to MDU-4's wording (definition file found AND read); 30 / 34 corpus lathe / router / wire parts open
  their group's definition; no mill-turn corpus part.
- DONE in mdef-ui4 (was TODO, mcam_load): NESTING GEOM x3 and DRAWING #6 - mcam_load's active group (last parent-0 group) is one without a
  definition path, so Machine Definition is greyed. Which group Mastercam makes active on open is NOT DECODED.
- TODO: the values left empty (machine_def_ui.md 4.3): view / plane names (1224 134, 1226 / 1231 924), the axis pickers, 1226 879
  (ATC), 1271 / 1272 anchor points, 1228 / 1231 / 1267 tool / station entities, 2394 / 2396, 2378 / 2379, the lathe center's geo
  list (sld_solids_ok), 1266's axis combo.

## 2026-12-03: mdef-ui4 (branch mdef-ui4 from mdef-ui3 2813acbc; formats/machine_def_ui.md 4.3 / 6.3, machine_def_pages.tsv)
- DONE (mcam_load, f9c41019): the active machine group on open = the last top-level group with op_group +0x134 == 1
  (COperationsArray::InitGroups @18030a8c0 keeps only those in the op manager tree; COpMgrTree::LoadTree @18037e0c0 puts the insert
  arrow after the last item; RetrieveInsertLocationGroupIndex @180901090). 53 corpus parts change; NESTING GEOM x3 / DRAWING #6
  now open ROUTER DEFAULT (mdef-ui3's TODO resolved); TUTORIAL #1 TURNING TOOLPATHS now takes its mill-turn group 'Integrex' -
  what LATHE_NEWOP_TEST_MILLTURN simulated (LGN-2: the switch now only adds accepting a type-6 group in lfn_lathe_group).
- DONE: page values from outside the component record: view names 1224 134 / 1226 / 2379 924 (SearchPlanePtr's predicate
  FUN_1803f9ae0 decoded), the axis pickers (CAxisPickerCtrl drawn; 1220 / 1180 / 2519 slot hiding), 1226 / 2378 879 (ATC by component
  id), 1271 / 1272 anchors, 1228 (combo, block number, radios, stations tree), 1267 (all fields; no disc definition has a tool
  component - untested). New scene mdef_pages_vtl (VTL MULTI TURRET: the VTL remaps).
- TODO: still empty - 1231 (drill block's temporary tool library), 1228 station fields (need a selection), lathe tool descriptions
  (ltl_make_description port), 1266 955 (FUN_180083110), 2394 / 2396, 1183 / 1205 descriptions; FindOpenPocket / FindOpenFace /
  FindOpenPosition for out-of-range 1267 numbers. Matrix33::IsValid's checks (the +200 flag) not ported in plane_search_matrix.

## 2026-12-03: int-m21 follow-up
- ui_text_check: 3 new truncated labels in Machine Group Properties (stocksetup) for long post paths shown by the new mg2_* scenes
  (".../lathe/Posts/MPLFAN.pst" need 402 px, ".../mill/Posts/NONE.PST" 390, ".../router/POSTS/NONE.PST" 410; have 378). Check how
  Mastercam's dialog shows a path longer than the control (the label's style / PathCompactPath-like elision) and do the same.
  DONE (mgroup-switch): 604 (post) and 625 / 627 / 623 (library paths) of opmanres dialog 815 are statics with SS_PATHELLIPSIS (0x8000;
  style 0x50008000 / 0x50028200, tools/pe_dialogs.py PE_CSTYLE=1); UILabel (uictrls.dll SetLabelText @180022200) only sets the window
  text, the static control draws it with DT_PATH_ELLIPSIS. Ported (viewer-qt stockdlg.cpp pathEllipsis, core_ui sh_path_ellipsis):
  "..." before the last path separator, the head shortened until it fits (Wine's TEXT_PathEllipsify steps); the dumps keep the full text.

## 2026-12-03: Lathe Cutoff gaps + the B-axis tool orientation (branch lathe-cutoff2 from master 3e49955f; formats/lathe.md 15.9)
- DONE Q-LNC7 (Make_op_tool orientation 8 vs stored 1): SetOpAngles' B-axis branch (TurningOpUsesBAxis, op +0x520 .. +0x531, QuadrantFromOrientation,
  ModifyToolOrientAutomatic with the machine's combination / GroupByClass / MatchParams, the quadrant map, UpdateOrientFromOrientAngle, Get_ltool_rec's
  quadrant, CalcToolCenter's quadrant tail, TurretAngle) ported in lathe_tool.c with the part's machine context (lathe_axis.c la_lt_ctx_angles,
  `cam_cli PART ltoolctx OPID`). TUTORIAL #1 ops 1 2 3 4 6 16 byte-identical, op 21 = the spindle byte only; corpus scan (75 stored lathe ops):
  nothing else changed but op +0x530 on lathe.mcam_8 / LATHE_* .mcam-operations (LNC-2). Wired into the tool pick, the page updates and cam2d.
- DONE Q-LNC1: point_proc_ap's type char (MCEvent +0xd8 = the aPoint kind, SetupPointEvent) and point_proc_assoc's rule in viewer/tp_pick.c
  (shared; the Drill Point... pick of Q-LND4 can use it): point / intersection / origin -> a new point 'P'; a line end -> TP '1' / '2' on the line
  (save + project); the other kinds refused (LNC-1).
- DONE Q-LNC3: InitializeXTangent with the right stock (component 1, lathe_stock.c lathe_op_stock_comp).
- DONE (part) Q-LNC5: X Tangent Point... (OnTangentBtn: point_proc_2d, wcs_to_lathe; LNC-3). Back Face Stock: SetBackFaceStock decoded (lathe.md
  15.9.3) but CCNCMachine::ActiveStock / the group's +0x1709 / +0x1720 / +0x1778 NOT DECODED: still greyed. Parameters... / Clearance Cut... / Peck... /
  Lead In/Out... / Canned text... / Filter... / From stock: not reached this run (their dialogs and engine parts NOT DECODED): still greyed, the
  engine still refuses their switches.
- NOT DONE Q-LNC6 (CLTpFilter), Q-LNC2 (tutorial op 16 unpatched): not reached.
- Open: Q-LNC9: a stored TP '1' / '2' (line end) for a cutoff / drill point would check the line-end layout written here (none in the corpus).
- Checks (2026-12-03): lathe_tool / axis / cutoff / face / thread / point tests OK (groove / groove_new: the same FAILs as rg_m21); lathe_oracle and
  lathe_newop_oracle --save as before (lathe.mcam_8 op 2 / rgh2 saved+regen 85 vs 84 moves: the same on master 3e49955f's cam_cli). Suites vs rg_m21:
  op 98/813 (the 91 of rg_m21 + lcut_new (the refusal text; a new point keeps no entity) + lcut_page (920 now picks; Esc) + 5 new lcut_* scenes,
  all 7 blessed); stockplanes 18/173 (rg_m21's 21 less the 3 mg2_* re-blessed in int-m21); misc 5/150, wf 1/545 identical; fileop 410/410 identical.

## 2026-12-03: Lathe Cutoff, continued (branch lathe-cutoff3 from lathe-cutoff2 8f20b86f; formats/lathe.md 15.10)
- DONE Q-LNC5 Back Face Stock: CCNCMachine::ActiveStock (ActiveComp / FindComponentsByType / ActiveSpindle of the component's group, SetGroup's
  group membership from the file's records) + GeoType 4 + the active group's +0x1709 / +0x1720 / +0x1778 (lathe_axis.c la_back_face_stock,
  `cam_cli PART lbackstock SPINDLE`); 921 enabled, a refusal posts mclatheres 3801. Only TUTORIAL #1 spindle 0 gives a value (0.125; LNC-5).
- DONE Q-LNC5 Parameters... (2465 Cutoff Chamfer, CCutChamferDlg): the dialog as page 2 of the cutoff table (lface_sub 2), width / height /
  angle coupling, OK / Cancel; Select Chamfer Line... (OnChamflinePb, select_ent) greyed; SwapRadius not applied (LNC-4).
- LEFT Q-LNC5: Clearance Cut... (2479: CLClearanceCut DoDataExchange 0x18000ab70 / FUN_18000ac40 read, not ported; the engine's
  compute_clearance_cut NOT PORTED), Peck... (GetPeckParams), Lead In/Out... (2425), Canned text..., From stock (PtToStockDist): not reached.
- LEFT Q-LNC6 (CLTpFilter dialog 0x1801d18d0.. and the filter engine), Q-LNC2 (tutorial op 16 unpatched), tp_pick arc kinds: not reached.
- Checks (2026-12-03, vs rg_m22): lathe_tool / axis (+ 4 back-stock checks) / cutoff / face / thread / point tests OK; groove / groove_new: the FAILs
  of 8f20b86f's base (rg_m22 passes them: master fixes not in this branch). lathe_oracle as before. op 99/815: rg_m22's 91 + 6 lcut goldens (921
  enabled; lcut_page: 921's 3801 message, 898 enabled with Chamfer + the chamfer line) + 2 new (lcut_chamfer, lcut_bstock_none), all 8 blessed;
  stockplanes 18/173 (a subset of rg_m22's 28); misc 5/150, wf 1/545 identical sets; fileop 410/410 identical.
  DONE (mgroup-switch): 604 (post) and 625 / 627 / 623 (library paths) of opmanres dialog 815 are statics with SS_PATHELLIPSIS (0x8000;
  style 0x50008000 / 0x50028200, tools/pe_dialogs.py PE_CSTYLE=1); UILabel (uictrls.dll SetLabelText @180022200) only sets the window
  text, the static control draws it with DT_PATH_ELLIPSIS. Ported (viewer-qt stockdlg.cpp pathEllipsis, core_ui sh_path_ellipsis):
  "..." before the last path separator, the head shortened until it fits (Wine's TEXT_PathEllipsify steps); the dumps keep the full text.

## 2026-12-03: Surfaces > Fillet to Surfaces (branch srf-fillet from master a8cb5ba8; formats/surfaces_fillet_decode.md)
- DONE Fillet to Surfaces (fillet_surface_1): kernel viewer/mcsrftrim.c mi_fillet_surfs (MaSurfSurfFillet default path: Fillet, Find
  Multiples, Both Sides), the record mcsurf_build.c mcsb_nurb_new (create_nurb_surf_new as Make_nbs_type calls it; periodic bits from
  is_edges), the command cui_srftrim.c G_SFILS + cui_geo.c (two sets, panel 6516 + options 1111, live colour, rebuild on panel changes,
  OK / Apply commit in the main colour). Oracle tools/tests/srffil_oracle.sh (peloader --srffil): hand set 30 / 36 within 1e-12 (6 refused:
  ComputeConcaveCornerFillet); SURFACING 246 / 270 within 1e-6 (63 / 66 / 69: only a derivative at a zero-length first segment; the rest
  the offset / offset march - SF-4). Trim to Surfaces oracle after the shared changes (gen_unioned retry, curve_fit kept list): 0 / 60.
- LEFT (NOT PORTED, refused or greyed): Trim / Join / Rails / Center / Surface Curve / Extend / Roll Over Edges / Chamfer / Variable
  fillet / Pick Pair / reselect / Flip Normal / Analyze Max Radius, ComputeConcaveCornerFillet, delete_unwanted_fillets (SF-6), the X3
  path; the march differences of SF-4.
- LEFT Fillet to Plane (FUN_18009f470 + MaPlaneSurfFillet::GenFillets 0x18046a3d0 / ComputeFillets 0x1804681b0 - read, the same
  pipeline with a MaSurfPlaneIntersect; decode doc 5 "Next") and Fillet to Curves (MaCurveSurfFillet, tube surfaces): greyed.
- LEFT (not started on this branch, greyed): Solids > From Surfaces (sld_do_stitching), Trim to Curves, Sweep / Net / Fence, Two / Three
  Surface Blend, Three Fillet Blend, Fill Holes, Extend Trimmed Edges, Split.
- PENDING decisions SF-3 .. SF-6 (formats/user_decisions.md).
- Suites (2026-12-04, build 701f1ca9+) vs rg_m24: srf 3/125 (the three new fillet goldens, blessed), wf 1/545, chain 0/129, solid 2/335,
  op 91/822, misc 5/150 (all as rg_m24); stockplanes 22/197 (rg_m24 20: four shared mcx goldens re-blessed by other branches after
  rg_m24, our outputs byte-equal to rg_m24 but mgs_arrowtop_x9, whose 5 bytes at 0x2EA2C2 differ in every run); fileop 0/205.

## 2026-12-03: sld-xform-edit (branch sld-xform-edit from master 4464beba; formats/solid_xform.md, user_decisions.md SXE-1..7)
- DONE: Transform of part solids (all xform types through xf_make: Translate / Rotate / Mirror / Scale / ... copies and moves): sld_xform_solid
  (mcgeomsld 0x1800d04c0) + sld_copy_solid (0x1800b1fa0) + the op slots (FUN_1800d0240: vtable +0x108 / +0x100) ported in cui_sldxform.c; the copy
  replayed with the stored names (strict) and saved as a solid made here (SldNew, history kept); Move deletes the original in the same undo step;
  project lines XFSOLID / OH. Oracle TOMBSTONE.mcam (Rotate -90 of top vice / mid vice / bottom vs Mastercam's copies 57 / 56 / 55): ops equal
  except the name and the chain plane (SXE-7); op version and expanded byte fixed from it.
- DONE: replays Shell, Thicken, Draft types 0-2, the primitives (sld_names.cpp replay_more): sld_names_test 654 -> 688 replayed ops (28 more
  solids, no solid lost; golden re-blessed).
- DONE: a new Constant Fillet / Chamfer on a part solid (TODO "solids read from a part" answered by the request: the replay first): its history
  replayed, the op appended (cui_pedit.c pe_new_blend / pe_append_op), saved as an edited history (hedit). Scenes sx_pe_newfil / sx_pe_newcham.
- New solid scenes sx_xf_copy / move / rot / mirror / scale / nonuni / session, sx_pe_newfil / newcham. Suites vs rg_m23: srf, wf, misc, op
  identical; solid +the new scenes, fl_part_solid (the part solid now takes the fillet: re-blessed); stockplanes gp_tree_name.gptn.mcx-9 differs
  from the shared golden (re-blessed by another branch on 2026-12-03 23:59) but is byte-identical to rg_m23's output - not this branch.
- TODO: non-uniform scale of a history solid (5317 / 5318 + sld_make_brick_copy 0x1800bf4f0); session solids (SXE-1); Boolean / Pattern tool
  copies, Sweep / Loft slots (FUN_180285700, the sweep's slot not dumped); the mirrored thin extrude / revolve flags (vfunc 0x1f0 / 0x1e8);
  Draft / Trim associated to a plane (FUN_180264130); Move of a solid with toolpath ops (mc_op_modify_entity_selective); "Copy of " name and the
  chain-plane refresh seen in TOMBSTONE (SXE-7); the other Modify commands (Variable / Face-Face fillet, Shell, Draft, Trim, Boolean) on part
  solids; replays still missing: Sweep, Loft, Pattern, Trim, Draft to Extrude; 127 corpus solids replay with names differing in list n1.

## 2026-12-03: lathe-cutoff3, second part (after the user answers LNC-1..5; master 4464beba = int-m22 merged in)
- DONE: answers recorded (user_decisions.md); LNC-4 SwapRadius ported (spindle 1 swaps the radius rows of the Chamfer dialog).
- DONE Q-LNC5: Clearance Cut... 2479 (CLClearanceCut, FUN_18000ac40) and Peck... 2466 (GetPeckParams / CLathePeck, from the page and from the
  Clearance Cut dialog) as modal sub-pages 3 / 4 of the cutoff sheet; 900 / 904 enabled by their checks (lathe.md 15.10.3-4; scene lcut_clrpeck).
- DONE (part) Q-LNC2: stock mode 2 accepted (make_cutoff_toolpath's CopyGeo only feeds PtToStockDist); lathe_cutoff_test's op 16 oracle runs
  without the stock patch. Op 16 unpatched still needs XY_to_lathe with a Cplane origin and SendLToolHome / calc_lathe_ref_pt (op +0x292).
- LEFT: the engines behind them - compute_clearance_cut 0x180020700 (+ cutoff_comp_tool_width / _rad, test_if_backside), output_peck_moves
  0x180022fb0 (find_n_peck_cuts, output_one_peck_move, wr_cutoff_move with canned_pt_rec: needs wr_cutoff_ctour 0x180024450 ported as written);
  Lead In/Out... 2425 dialog; Canned text (get_cutoff_cantxt 0x180021530 / load_cantxt 0x180021950); From stock (PtToStockDist 0x1800202c0);
  CLTpFilter dialog (0x1801d18d0..) + the filter engine; tp_pick arc kinds; SendLToolHome 0x180114f90 (all lathe engines). No stored op in the
  corpus uses peck / clearance cut / canned text, so those engines would have no oracle.
- Checks (vs rg_m22, after the merge): all 8 lathe unit tests OK (groove / groove_new now pass with master's fixes); lathe_oracle / newop as
  before; op 92/816 = rg_m22's 91 + lcut_chamfer (the open-sub-dialog message text, re-blessed) - lcut_clrpeck new and blessed; stockplanes
  18/173 (rg_m22's 28 less the 10 part goldens fixed on master); misc 5/150, wf 1/545 identical sets; fileop 410/410 identical.
- 2026-12-03 (coordinator, next on lathe-cutoff3): wr_cutoff_ctour -> compute_clearance_cut / output_peck_moves (try peloader on mclathe.dll),
  the Cplane-origin conversion + SendLToolHome (all lathe engines) -> op 16 unpatched, Lead In/Out 2425, Canned text, From stock, CLTpFilter, arc
  picks. Read so far (not ported): lathe.md 15.10.6. Suites under flock ~/mastercam-re/suite.lock vs rg_m23.

## 2026-12-03: lathe-cutoff4 (branch lathe-cutoff4 from lathe-cutoff3 e131d892; formats/lathe.md 15.11 / 15.12)
- DONE (item 1): the Cutoff NCI functions ported as written - wr_cutoff_ctour 0x180024450, wr_cutoff_move 0x1800249b0 (secondary feed /
  spindle at a radius, 1025 canned text ids, the 1025-before-the-last-record rewrite), output_peck_moves 0x180022fb0, output_one_peck_move
  0x180022e10, find_n_peck_cuts 0x1800210b0, compute_clearance_cut 0x180020700 (+ cutoff_comp_tool_width / _rad), Up, Remove / AddWCSOrigin
  (viewer/lathe_cutoff.c). **Oracle: mclathe.dll itself** (tools/peloader --lcut, tools/tests/lathe_cutoff_dll_oracle.sh): 284 cases, 310
  calls, 918 writer calls equal bit for bit. lathe_cutoff_gen runs them: clearance cut, pecking, secondary feed / spindle no longer refused
  (lathe_cutoff_test.sh: 3 regression locks through cam_cli).
- DONE (item 2, part): calc_lathe_ref_pt 0x180115c10 and the start / end reference points (init_prev_lathe_prms +0x292b, add_rapid_from_prev_pt
  LAB_1800bdfaa + its home branch, SendLToolHome's op +0x292 G0) in lathe_rapid.c for every lathe engine (their op +0x292 refusals removed);
  the Cutoff accepts a view (Cplane / WCS) origin; the B-axis / two-point tool outline wired to lathe_tool.c's ModifyToolOrientAutomatic /
  GetXlateVector ports; the previous op's end point with a view origin (lathe_to_wcs); GetPlungeDirection 0x43. **Op 16 unpatched**: the 5 cut
  moves and the end reference point G0 equal the stored NCI bit for bit; the start has one extra G0 (0.125, 10) before G0 (-3, 10).
- KNOWN / LEFT (op 16 start): add_rapid_pts(op 6's end (0.125, 2.4), the start reference point (-3, 10)) - our CalcRapidPts gives one corner,
  Mastercam none. Trace CalcRapidPts (TOOLPATHOPCLASS) with this B-axis tool's boundary (a peloader run of add_rapid_pts would settle it).
- LEFT (item 2): the Face with a view origin - OutputOnePass adds it (ported) but TUTORIAL #1 op 1 then gives 71 moves against 11 stored: the
  Face's other origin-dependent inputs are not traced; still refused. Finish / Groove: no view-origin refusal hit on the corpus (Groove op 4 MATCH).
- LEFT (items 3-5, not started this branch): Lead In/Out 2425 dialog + engine (arcs / extensions / tangent / auto vectors: lnw_ee_vec refusals);
  Canned text (get_cutoff_cantxt 0x180021530 / load_cantxt 0x180021950 / set_canned_text 0x180023690; the NCI side is ported and DLL-checked:
  LcoCan); From stock (PtToStockDist 0x1800202c0: PartDefined / PartMinX / PartMaxX / PartMaxRad(x1, x2) = COMPONENTCLASS::MaxRad 0x18000d360
  (GetMaxY on the YStatus polygon), LATHETOOLCLASS::Width = +0x828 (x 25.4 when +0x810), ActiveTurret = +0x761; read by make_final_cutoff_ctour
  (prm +0x3e0: the lead-in end raised), the retract (prm +0x3e1) and compute_clearance_cut (prm +0x3e2)); CLTpFilter; tp_pick arc kinds
  (FUN_1804e1bb0: 'E' = dataentr_ep keeps dl_search_fast's t for an arc, 'M' FUN_180289560, 'C' FUN_180288f50, 'U' FUN_180289800 + a second
  slot from FUN_180245450 - the regeneration side of an associated arc point is not decoded).
- Checks: lathe unit tests all OK (axis, cutoff, face, groove, groove_new, point, thread, tool) + lathe_cutoff_dll_oracle OK; lathe_oracle.py
  (lathe.mcam_8, millturn.mcam_8, TUTORIAL #1): lathe / millturn as before (lathe op 2 85 / 84 pre-existing, millturn 7 refused), TUTORIAL op 4
  Groove / op 6 Point MATCH, op 16 Cutoff DIFFERS only by the extra start G0 above, ops 1 / 21 Face, 2 Rough, 3 Finish refused.
  Suites (bdf09efc vs rg_m23, flock suite.lock): op 93/816 = rg_m23's 91 + lcut_page / lcut_clrpeck, whose first OK the scenes expected
  refused (feed change at a radius / clearance cut NOT PORTED): their tails now end lfok;lfmoves:14 (5 pts - the move split at the change
  radius - and 63 pts) and are re-blessed; stockplanes 19/173 = rg_m23's 18 + gp_tree_name.gptn.mcx-9, whose output equals rg_m23's byte
  for byte (the external golden ~/mastercam-re/regress/golden/stockplanes was rewritten 2026-12-03 23:59 by another branch: not ours, not
  re-blessed); misc 5/150, wf 1/545 identical sets; fileop 410/410 identical.

## 2026-12-04: Surfaces > Fillet to Plane (branch srf-next from master f61bfa7c; formats/surfaces_fillet_decode.md 6)
- DONE Fillet to Plane (fillet_surface_3): kernel viewer/mcsrftrim.c mi_fillet_plane (MaPlaneSurfFillet::GenFillets 0x18046a3d0,
  ComputeFillets 0x1804681b0, ProjectToPlane, CheckForSurfOnNegativeSideOfPlane + RemoveDeletedSrfsFromDatabase; the plane intersection
  through mcsrfint.c plane_one -> mi_ss_hook) (7b6dcc89); the command cui_srftrim.c G_SFILP + cui_geo.c: select_ents 7494 / 7493,
  get_plane_info, the preview flag (Auto preview / Preview), codes 100 / 0x6d / 0x65 / 0x68 / 0x6b, Enter, panel 6524 + options 1111 in
  mode 2 (shared with Fillet to Surfaces). Oracle tools/tests/srffilp_oracle.sh (peloader --srffilp): SURFACING 352 cases, 347 within
  1e-6 (344 within 1e-9), delete lists 352 / 352. Scenes srf_fillet_plane, _apply, _none, _refuse.
- LEFT (NOT PORTED, refused / greyed): Trim, Join, Fillet off, Rails / Center / Surface Curve, Extend, Roll Over Edges, Chamfer,
  ComputeConcaveCornerFillet, Pick Pair, Flip Normal, Analyze Max Radius (FUN_18009d760 / FUN_1800aa360: the readout empty), Variable fillet;
  the 5 march differences of the oracle (as SF-4).
- LEFT (not started on this branch, greyed): Trim to Curves (~9 900 decompiled kernel lines, surfaces_trim_decode.md 2), Extend Trimmed
  Edges (decode 3.4: a dedicated pass), Fillet to Curves (MaCurveSurfFillet, not decoded), Split, Sweep, Net / Fence, Two / Three Surface
  Blend, Three Fillet Blend, Fill Holes.
- PENDING decisions SN-1 (options as a section, as SF-3), SN-2 (Fillet to Surfaces ignores the Auto preview flag that its loop has).
- Suites vs rg_m28: srf 0/134 (4 new scenes blessed), solid 2/376, wf 1/558, misc 5/163 - failing sets identical.
## 2026-12-05: sld-next2 (branch sld-next2 from master d0bf6ce0 + sld-next 78da66da merged; user decisions SLN-1 / SLN-4 / SLN-5)
- DONE (SLN-1): the From Surfaces and Thicken function panels (core_ui cui_sldpnl.c, the Qt GeoPanel generalised over a CuiPanelSrc: the
  wireframe panels unchanged, a second dock "Function panel" for mpp_src). From Surfaces: select_ents -> panel (rows "Surface N", Add
  Selection / Reselect All, Original surface, Tolerance, curves on open edges), OK / OK-New / Cancel, Enter = OK-New, validator 2046 / 2047,
  graphics picks ignored while the panel is up. Thicken: decoded selection (sld 875 then the command ends), Name / Direction / Target /
  Select Target / Direction 1 / 2 / Reverse / Auto preview, OK / Cancel, Enter = OK-New, validator 2001 / 2033 / 2034; OK stores the statics.
  formats/solid_from_surfaces.md 5, solid_thicken.md 5. Scenes fs_panel, thk_panel (new); fs_block / fs_sheet / fs_checks / thk_rmf_both
  re-blessed (the panel's extra OK and its dump lines; thk_rmf_both: a closed solid picked now ends the command, as FUN_18016dd70).
- DONE (SLN-5): ops of a history made here (Solid.vfile) get the saved file's version (0x1c / Parasolid 28 for .mcam, 0x1a / 27 for .mcx-9),
  the body op's copy re-encoded; thk_rmf.mcam.sldhist ver 26 -> 28 (re-blessed). solid_thicken.md 6.
- DONE (SLN-4, part): the offset face layout decoded from WORM GEAR and written (occt_xt.md 13): OFFSET_SURF + the basis owned by the sheet
  face + GEOMETRIC_OWNER ring. Thicken of a one-face B-surface sheet (every From Surfaces sheet) now works and saves exactly: 600.000000 /
  450.000000 (closed forms), reopened 450.000000. Edges of an offset face are checked within 1e-8 m.
- TODO (SLN-4 rest): a multi-face sheet (the names of an edge between two offset faces: NOT DECODED - no corpus op), Direction Both (unnamed).
- TODO: Impression and Manual Pattern - NOT DONE; the decode start is in formats/solid_pattern.md "Impression / Manual Pattern".
- TODO (NOT PORTED in the panels): list Remove / hover, the colour dialog, Thicken preview and its arrows, Help.
- PENDING: SLN-7 (the validator texts' WPF error template), SLN-8 (offset-face edges as B-curves vs INTERSECTION), SLN-9 (From Surfaces Enter =
  OK-New, inferred) - formats/user_decisions.md.
- Model Prep files (another agent's): cui_modelprep.c - mp_load_solid / mp_cur_solid / mp_drop_solid exports; MP_THICK branch of
  mp_take_solid -> mpp_thk_pick; fs_is_sheet / fs_apply non-static, fs_apply takes the panel's list; mp_ok STITCH / THICK -> mpp_enter and the
  thicken OK moved into mp_thk_apply; mp_end calls mpp_reset; mp_cancel asks mpp_esc first. sld_modelprep.cpp untouched.
- Suites (sldnext2/rg vs rg_m28): solid 2/387 (rg_m28's ex_save / ex_save_edit; 387 = 376 + sld-next's 10 + this branch's new goldens),
  srf 0/129, wf 1/558 (bbox_cyl_pushpull, as rg_m28), misc 5/163 (the same 5), rt3d 0/17. xt_roundtrip summary re-blessed: the sheet bodies
  of sld-next are now written (n26: 26 "no solid in the shape" WRITE_FAIL -> written, 24 of them REREAD_FAIL on tolerant edges as
  occt_xt.md 12 says; n28 alike), OK counts unchanged (WORM GEAR is not in the netx manifests: SLN-4 does not touch this suite).
## 2026-12-05: mp-next - Model Prep: Split Solid Faces, Modify Fillet, Modify Feature (Remove) ported; the rest decoded (branch mp-next from master d0bf6ce0 + sld-next 78da66da, commits 8cc08862 + the docs / goldens commit after it, not merged; formats/model_prep.md 8-10; PENDING MP-9..MP-17, MP-5 resolved)
- DONE: Split Solid Faces (sldSplitFace; SolidsSplitFaceApp decoded: panel defaults .bss 0 = Wireframe / U, prompts sld 962-965, picks,
  FUN_1801f4c40 PK_FACE_split_at_param, FUN_1801f4890 PK_CURVE_project; kernel viewer/sld_mpedit.cpp on BRepAlgoAPI_Splitter; UI
  viewer/core_ui/cui_mpedit.c MP_SPLIT). Flowlines U / V / Both and Wireframe (normal / along the cplane Z) on session bodies and part solids;
  saved / reopened as bricks. Scenes mp_split_flow / _flow_both / _wire / _wire_normal / _nothing / _ribbon, mp_part_cube_split.
- DONE: Modify Fillet (sld_modify_blend decoded; radius from the first pick, mfrad, radius 0 = remove; OCCT remove + re-fillet, MP-11):
  box edge r 2 -> 3 = 49806.858347 (closed form), -> 1 = 49978.539816, corner pair = filleted directly. Scenes mp_modfil / _zero / _plane.
- DONE (partial): Modify Feature - Remove (FUN_1800ffb70 PK_FACE_delete_2 heal = Defeaturing) + commit; Create body / Remove and create body
  NOT PORTED (MP-12). Scene mp_modfeat, mp_modribbon (both ribbon buttons).
- DONE: MP-5 resolved from the code (Remove Faces' Original solid default Delete: DAT_1803bac94).
- DONE (decode only, NOT PORTED, greyed): Find Features (MP-15), Optimize (MP-13), Repair Small Faces (MP-14), Disassemble / Position (MP-17),
  the Color group (MP-16; storage decoded: CNC/mcColor + records b2c / b2d, op +0x40 / +0x41). Notes: model_prep.md 9 / 10.
- Tests: viewer/mpe_kernel_test (make -C viewer mpe_kernel_test): 20 checks ok.
- TODO: MP-16 Colors (display tiers 1 / 2 first), MP-15 / MP-17 decode, MP-2 then MP-3 (toolpath re-pointing), the Split preview / Apply.
- Suites vs rg_m28: solid 2/401 (same 2 files as 2/376; +12 new mp_* goldens), srf 0/129, wf 1/558, misc 5/163, rt3d 0/17 - the failing
  file sets are identical to rg_m28 (no new failures).

## 2026-12-05: srf-next2 - fillet preview flag + Options dialog; Trim to Curves decoded (branch srf-next2 from srf-next2 = master + srf-next ad5e6e9f)
- DONE SN-2: Fillet to Surfaces follows the Auto preview flag (box off every run; nothing built until Preview / OK / Apply / Enter;
  apps.c l.2140-2231 / 2534-2604 / 2766-2878) (898c394e).
- DONE SN-1 / SF-3: the Options button of Fillet to Surfaces and Fillet to Plane opens the modal CFilSurfOptDlg (mccadres 1111): template
  layout, decoded enables (FUN_1800a62a0), OK -> statics (FUN_1800a6540 / 6700), close = IDCANCEL, the run's copy for the builds
  (FUN_1800a67b0 / 6920); Qt FilOptDialog; steps filopt / filoptdump / filoptdlg / filoptdlgset; new scene srf_fillet_options; the 4 other
  fillet scenes re-blessed (898c394e). Decode: formats/surfaces_fillet_decode.md 7 (also corrects section 6's dialog-3 handler addresses).
- DECODED, NOT PORTED: Trim to Curves by view (MaTrimSurfToCurvesByView: DoTrim, GenTabcylSrfs, TranslateDriveCurve, MaTabcylSurf::
  EvaluateSrf, MaCurve::Evaluate / reverse / transform, composite evaluation, GenUVKeepPoint's one-surface path): formats/
  surfaces_trim_decode.md 4 with the port plan; dumps decomp/surftrim/trim_crv_view.c, trim_crv_xf.c, trim_crv_vt.txt (gitignored).
- TODO Trim to Curves: (1) tabcyl ISrf kind in mcsrfint.c; (2) MaLine / MaCompositeCurve (GenUList, SetCurveSenses, EvaluateCrv,
  BreakAtSlopeDiscontinuities, hunting points + box), ReverseDerivatives' mirror; (3) mi_trim_to_curves_view on mi_trim_to_surfs' part side;
  (4) peloader --trimcrv oracle; (5) the command trim_surface_2 with Normal projection greyed. Still to read: MaSurface::Flowline 0x1804845f0
  / MaCurve::HasSharpNodes 0x180403000 (a tabcyl's IsSmooth), FUN_18000f1d0, GenUVKeepFromPCurve (several surfaces).
- PENDING SN-3 (Options dialog placement), SN-4 (panel greyed vs hidden while selecting).
- Suites vs rg_m28: srf 0/135 (srf_fillet_options new), solid 2/376, wf 1/558, misc 5/163 - failing sets identical; ui_text_check 36
  (identical; the multi-line check 3029 (BS_MULTILINE) is drawn as box + word-wrapped label).
- No oracle rows: no kernel changed (the builds get the same option values, from the run's copy instead of the statics).

## 2026-12-05: srf-trimcrv - Surfaces > Trim to Curves (branch srf-trimcrv from srf-next2; formats/surfaces_trim_decode.md 4.1)
- DONE kernel (53cf29b2): viewer/mccrvview.c (MaCurve::Evaluate with ReverseDerivatives' MirrorMatrix4x3 and TransformDerivatives, MaLine,
  MaCompositeCurve, hunting points / box / IsPointInView / IsCurveFlippingInView, AnalyzeCrvForMinMaxStepSize, GenTabcylSrfs +
  TranslateDriveCurve, MaTabcylSurf as an ISrf xev kind), mcsrfint.c BuildUnTrimmedIntersectionLoops (mi_ss_untrimmed), mcsrftrim.c
  mi_trim_to_curves_view (DoTrim, one part surface).
- DONE oracle (53cf29b2): tools/tests/srftrimcrv_oracle.sh (peloader --trimcrv / --mirror43): MirrorMatrix4x3 2000 / 2000 identical; DoTrim
  711 cases, 710 within 1e-9 (706 bit-identical), 1 crashes both sides (47 loops). Rows in oracle_history.tsv / oracle_results.md.
- DONE command: G_STRIMC (cui_srftrim.c, cui_geo.c), trim_surface_2 ungreyed: FUN_180323340's loop, the panel (surfacetrimtocurvesmanagerview
  .baml, defaults .data 0x18064f478), codes 4 / 5 / 6..10 / 0xd (the property -> code map decoded from the manager ctor 0x1802e1e84..),
  Apply / OK / Cancel, undo; new scenes srf_trimc_cmd / _apply / _reselect / _arc (blessed with their parts files).
- TODO / NOT PORTED: Normal projection (MaTrimSurfToCurvesOnSurf, MaSurfProjectedCurve; greyed); several surfaces (GenUVKeepFromPCurve
  0x1804c7a80 to decode; refused); arcs / splines / surface curves in the chains (MaCurve::LoadCurve kinds 4 / 8 / 0x80 / 0x400; refused);
  the 0x8000 codes (0x15 Cplane change rebuild); tp_substitute_ent; the IsEnabled rules of the check boxes; the case that crashes both sides.
- TODO (seen while decoding, not changed here): Trim to Surfaces' keep pick (FUN_18008eda0 / FUN_18008eb40) calls dyno_surf with param_4 0,
  cui_srftrim.c srf_trims_click starts ds_start(.., 3, 1, ..) (AutoCursor projection on) - fix and re-bless srf_trim_surfs.
- Suites vs rg_m29: srf 0/141 (4 new scenes + 2 parts files), solid 2/384, wf 1/558, misc 5/163 - failing sets identical; ui_text_check 36
  (identical list). No PENDING decisions added.

- Solids > Extrude, Cut: no direction arrow appears (user report 2026-12-09). FIXED 2026-12-09: the arrow drew from the chain start
  through the material (inside the cut, end-on in Top view); now GrArrow as decoded (formats/extrude.md sec. 3): blue, at chain start +
  Distance, screen-constant, last chain only.
  - Through all's arrow: DECODED 2026-12-09, no change needed - FUN_1800dfcb0's offset is the FUN_1800d9330 record length
    |app+0x2e10| (the arrow-drag accumulator, FUN_1800dc150) + the Distance field (+0x2c0), the method is never read: Through all keeps
    the arrow at chain start + the Distance box's value (ours already). The video's arrow at the chain start is not explained by the code.
  - "Automatically determine operation type": DONE 2026-12-09 (extrude.md 4.8): FUN_1800d96f0 / FUN_1800da960(.., 0, 1, 0) /
    FUN_1800d9d40 + sld_find_extreme (pairs = the body's (min, max) along each record) / FUN_1800d8ce0; runs on every panel change
    (dialog mode 2 from the ctor). viewer/occt_solid.cpp ocs_auto_body, cui_extrude.c ex_auto_type; scenes ex_auto_type(_mid, _top).
    Note: a boss from the top face comes out Create - the tool only touches the body, which counts as no clash under the PsClashTest
    inference already noted in extrude.md 1.1 step 6 (no real Mastercam run compared).

## 2026-12-10: work from the bulk decision answers (formats/user_decisions.md, same date) - queued behind Area Mill
- [ ] FL-1: decode the Flowline helpers FUN_180062ec0 (step clamps), FUN_1800550f0 (shared end edges), the run pairing, FUN_1800621d0 (edge-map secant search).
- [ ] FL-2: read 984's zone lists (+0x190 / +0x168), then port the extra u ~= 1 row line.
- [ ] FL-3: decode FUN_18006b400 / FUN_18006d7f0 / FUN_18006d320 and build a Flowline oracle part that lifts.
- [ ] MP-1: port the Model Prep panels from the BAML (~/mastercam-re/work/occt/plan/baml): Push/Pull and Move first.
- [ ] MP-2: Model Prep edits rewrite the solid in place (keep entity id / "sld_N" / Solids manager place).
- [ ] MP-3 (after MP-2): re-point toolpaths on the edited solid through BRepTools_History.
- [x] MP-6: superseded by the "decode when needed" revision below.
- [ ] QW-1 (c): decode MCCECalcOffset's core (replaces the substitute mcce_offchk_region).
- [ ] SA-1: port Analyze Distance's polyline path (intersect_ents tree, spline breaking).
- [ ] SA-2: decode the GrMarker3d marker table (0x1b / 0x1c) in mastercam.dll.
- [ ] SA-5: decode FUN_1800813e0 and port Analyze 2D Area's Save Data dialog.
- [ ] SA-6: keep Analyze 2D Area's chord height in the app's settings.
- [ ] SA-8: decode init_rubber_band; draw it in Analyze Angle and the other rubber-band users.
- Note: TODO.md still says PENDING for 89 decision ids that user_decisions.md records as answered / resolved / done; user_decisions.md is the authority.
- 2026-12-10 (later), "decode when needed" revisions (user_decisions.md): add to the queue above -
- [ ] FL-5: decode FUN_18007d780's flat shift (bull / flat tools in the Flowline gouge check).
- [ ] FL-6: decode DAT_1804e6614; port Offset with the gouge check.
- [ ] M-6: decode backplot.dll's tool tilt (FUN_66d78a00) and backplotbnci's g 11 transform.
- [ ] MG2-2: decode Mastercam's id allocation at creation (creation-order ids).
- [ ] MG2-5: decode ReallySelectItem of a new group item (op selection).
- [ ] MG2-6: port adding a group to a 2018 part / a part without a group record.
- [ ] MP-4: decode the PK_FACE_change options each Push/Pull / Move passes; map onto OCCT; report remaining differences.
- [ ] MP-6 (replaces the cylinder/torus/sphere rule): decode FUN_1801f2aa0 / FUN_1801f2ca0 and the Shift / Ctrl chains; the blend test is Parasolid -> question.
- [ ] MP-7: decode / port Hole Axis Join coaxial.
- [ ] ND-4: decode the tool-plane origin tolerance.
- [ ] QW-6: store then delete the on-axis profile lines as Mastercam.
- [ ] QW-7: decode the run-time source of chain_ignore_depths.
- [ ] SA-3: Analyze Distance solid-edge / face picks.
- [ ] SA-4: Analyze coordinates in other active planes.

## 2026-12-10: Verify fixes (user, VFY-1; branch verify-fixes)
Found by reading the code, not by running it: vf_cut skips g 11 moves silently; nc_motions gives tool-plane coordinates and Verify does not turn them to world; vf_start does not filter lathe ops; vf_stock_box falls back to the motions' box for non-rectangular stock; no holder check.
- [x] 1. Refuse / warn on 5-axis, rotary and lathe ops (formats/simulator.md 10). Real: they ran silently, removing nothing or nonsense.
- [x] 2. Tilted-plane ops cut in the right place, undercuts too (formats/simulator.md 13). Real: they cut in plane coordinates (AEROSPACE op 1 at X -386, part at 28012).
- [x] 3. Cylinder, STL, solid and turned box stock (formats/simulator.md 11). Real: every one of them was cut as a box around the moves.
- [x] 4. Holder / shank / shoulder collision checking, Collision Report and stop (formats/simulator.md 12). Real: no holder drawn or checked. Fixtures are still not checked.
- [ ] Backplot shows tilted ops in the wrong place (found 2026-12-10, not changed): stored ones in tool-plane coordinates (nc_motions), drills made here with plane heights (formats/simulator.md 13).

## 2026-12-10: when the running agents finish (user: "once done ... rebuild and bless everything")
- [ ] When area-link, area-core and verify-fixes are all done: test-merge, regress3 (m51), merge to master, rebuild the app, and bless every result those branches change (no further asking). Not blessed without saying so: a scene that crashes or is known wrong, and failures older than these branches (m47 baseline list).

- AUDIT 2026-12-10 of the Area Mill checks (formats/area_mill.md 11.81). Open:
  - area-link: arealink_order.py does not run our C (266 / 266 is the rule in Python); the C "port order" lines are l1 8 / 22, l4 4 / 12 and
    "port start vertex" 0-2 of 12-22. hmmhelix restates the sequence in the peloader instead of running am_helix_emit. Only 8 of the 26 small-pass
    ramp cases can fail. vorpass's denominator is min(DLL, ours). "first pass start" lines are not scored.
  - area-core: no independent check of the region expansion, of the wall-stock rule or of the closed first piece.
  - area-core: closed passes are entered 0.014-0.47 mm from the DLL's point (area_mill.md 11.82, NEW FAULT): start vertex of our loops, and passes up
    to 0.16 mm off the DLL's (c3 passes 1-3).
## 2026-12-11: today's grind (user: "do 1 and 2 today, my input is not needed, keep going")
Group 1: Area Mill leftovers (Core closed-pass starts + wall stock, ball WeaveSubdivision, From outside several chains, trochoidal), Backplot tilted planes, fillet preview freeze.
Group 2: tilted-plane / 4-axis posting, Stock Model op, Toolpath Transform, 3D Hybrid, Auto Drill / Start Hole / 2D Point / Manual Entry, FBM Mill / Drill, check surfaces on classic 3D, 2D HST island depths + tapered walls.
- Transform 2026-12-11 (fillet-xform, 3rd pass): Create new operations and geometry PORTED for sources made here (transform_toolpath.md 17,
  `tools/tests/xform_newops_test.sh` PASS 10/10): Coordinate / Tool plane (system planes at the world origin) / Copy source / By instance / By toolplane /
  Rotate / project reload. nc_post.c now writes a work offset change at any null tool change (ptlchg0$). NOT PORTED: stored-op sources, drill points,
  surfaces / solids, Mirror, Tool plane copies in planes of their own (MastercamPlanes::Add), mode 3. NEXT: mcpost FUN_18003add0 + MP setmap / toolpl
  (Tool plane post, section 12). Final suite (<scratch>): op 100/1022 (fx_final_3 101: dfl_backup_reset no longer
  differs), misc 5/188, stockplanes 32/211 - the same lists otherwise; xform tests / post_toggle PASS; xformop_test 40348 / 40352 as before.
Branches off int-m51: core-3, area-3, post-planes, ops-2d, fillet-xform (then stock-model, hybrid / check surfaces, hst2d-islands, fbm, trochoidal). Agent rules: <scratch>
- [x] Backplot: tilted ops where they are (formats/backplot.md 16). Real, both: AEROSPACE op 1 at X -386 (part at 28012); a drill made in the Front plane ran along world Z.
- [ ] G0-1 (PENDING, user): keep the interim "no G0 into uncut stock" of Area Mill / Area Roughing, or Mastercam's rapids (user_decisions.md, area_mill.md 11.98). Check too: gen_horizarea, rt_dctour_finish_depth G0 below the top of stock.

## 2026-12-11: tilted-plane / 4-axis posting (branch post-planes; formats/mp_engine.md "Tool planes")
- [x] MP engine: tool planes, rotary angle, 4-axis (g 11) moves and drill planes as mcpost.dll; post_rotary_oracle.sh 1440 / 1440.
- [ ] Decode rotary positioning / rolldie of drill points (rd100_proc l.20658-20850, FUN_180086600 turns); refused now.
- [ ] Decode the run-time chord_tol$ default without a part (mp_run.c SetDefaultValues).
- [ ] Decode FindMoveAngle (move_ang$) if a mill post reads it.
- [ ] Brief items still open: work offsets of a WCS other than Top on the Mastercam post (BuildWorkOffsetMap), indexed
      positioning against Mastercam NC files posted from the sample parts (most tutorial parts have no stored toolpaths), a
      write-up of the parts / posts / machine definitions on disk. Not proved on a machine: do not run rotary output yet.
- [ ] area-3 handoff 2026-12-11 (Area Mill leftovers): (1) Horizontal Area order: which region FUN_1803fe090 (hz l.2677) tests per flat; trace its rdx item and the +0x1e0 list on RASTER.mcam op 2 (area_mill.md 11.99). (2) air chains / open chains extended to the stock: plan 0x1416 - not started. (3) ball WeaveSubdivision: FUN_180252a70 / FUN_1802538d0 - not started, no Ghidra dump yet.

**area-3 handoff 2026-12-11 (b)**: plan 0x1416 (air chains, 11.84 (e)) not started; ball WeaveSubdivision: 11.101 (next: asm of FUN_180252a70, FUN_18005bd20); Horizontal Area: why the DLL
never cuts 4 small pockets on RASTER op 2, and Skip pockets 0x15f8 (11.99).

**area-3 handoff 2026-12-11 (c)**: G0 guard widened (11.102), Skip pockets ported (11.103), ball / bull Area Roughing on McHmm's passes (11.104). Left: plan 0x1416 and the links of open Area passes (11.105);
Waterline's WeaveSubdivision (11.104); bull-nose D 6 corner 2.95 order 14 / 40 and 4 ball D 3 passes 0.06 - 0.09 mm off (area3d_ball.sh); Area Roughing's Skip pockets 0x13e8 (11.103).

**fillet-xform 4th pass 2026-12-12**: (1) post_wcs_change for every op (aa0d8e46) checked with post_identity.sh, master 38929ec9 vs this branch
(user parts + net corpus, GUI runs off): see the result line below; every user part posts G54 only, so none can change (default post of all 17
byte-identical). The pst's full ptlchg0$ condition is `mi1$ > one & workofs$ <> prv_workofs$` (mi1$ > 1 = the gate pwcs has at a tool change,
where this post always writes G5x). QUESTION: the pst writes `G90 G5x X Y Z` (sgabsinc, pwcs, forced X Y Z) and the motion code on the next
prapidout line only if changed; ours "G0 G90 G5x X Y Z" on one line (kept from the 3rd pass). (2) DONE: without Keep the Transform op is
deleted (transform_toolpath.md 17, bnci_section -> ~BNCISection DeleteListAndDB); a kept one posted again (1005 only) refused NOT DECODED
(QUESTION: "(TRANSFORM)" or nothing). (3) FUN_18003add0 decoded (transform_toolpath.md 18): runs by default (post_settings[0xc] = 1), identity
for a WCS Top at the origin. Next: the 3X pst with a tool plane rotated about Z (MP setmap / toolpl, rotaxtyp$). TODO: our MP route keeps
post_settings[0xc] = 0 - parts with a WCS other than Top post differently from Mastercam there (CalcXmatrix not dumped).
Result 2026-12-12: post_identity.sh (master 38929ec9 vs branch afff6812+merge, GUI=0): 8759 / 8759 NC files and 10081 / 10081 runs identical
(1381 parts, 309 post); after this pass's nc_post.c refusal: default post of the 309 parts 0 differ. Final suite: op 2/1070 (area_tool_recalc only:
tool-page feed / speed after tppick, not explained, guess: not this branch - its code delta is Transform / post / op delete only), misc 0/188,
stockplanes 3/211 (all among the 3rd pass's 32), xform_newops / nc / post / wo_plane / wo_match / keep_post, post_toggle PASS, xformop_test
40348 / 40352 records equal (as before).
**area-3 handoff 2026-12-11 (d)**: Area Roughing Skip pockets DONE (area_mill.md 11.106, area3d_skip.sh); Core / 2D WeaveSubdivision gate lifted (11.107, areacore_subdiv_oracle.sh);
n6 order 14 / 40 cause found (11.108: the passes' start vertex at Z -2.975 is the mirror of the DLL's; next: the top nodes' clearances). Left: plan 0x1416 air chains + open-pass links
(11.105, not started); ball D 3 offsets (11.108 last item); Waterline's WeaveSubdivision; check Skip pockets 0x13e8 against a stored Mastercam NCI (BRACKET4's record has 13.2).


**area-3 handoff 2026-12-11 (e)**: Skip pockets 0x13e8 on 3D: no checkbox, never reset, reaches mckernel unchanged - PROVEN (area_mill.md 11.109); kept as ported. area3d_first /
order / ball now run with --rec 13e8=d:0. n6 order 14 / 40: two causes (11.110): the weave's last bits (1e-10) decide the mirror start vertex; and one entry where the DLL
enters at P0 (NOT DECODED, next: trace FUN_1801c05c0 / FUN_180279f90 at n6's 14 -> 13). Left: plan 0x1416 air chains + open-pass links (11.105, not started); ball D3 offsets
(11.108); Waterline's WeaveSubdivision.
**area-3 handoff 2026-12-11 (f)**: n6 order cause DECODED and ported (area_mill.md 11.111). The "P0 entry" is the ordinary rule. ExcludeFirstLevel's passes stay in the entry chain,
so area3d_first top0 is now 34 / 34. Step 2's tree joins parents only where passes overlap (a GUESS, Area Clearance only; FUN_1801bff00 still NOT DECODED). The weave is bit-exact
on McHmm's mesh (11.112, MCAM_AR_HSM, area3d_ball_hsm.sh: b3 128 / 128, n6 40 / 40). The 1e-10 and the ball D3 offsets were our mesh's last bits. Left: the stay-down /
retract link decision (rapids-down counts, FUN_1801ae2d0 / FUN_1801ae890, 11.111 last item); plan 0x1416 air chains (11.113: next FUN_180276d70); Waterline's WeaveSubdivision.
**area-3 handoff 2026-12-11 (g)**: (1) FUN_1801bff00 DECODED (area_mill.md 11.114): step 2 = the whole connected toolpath tree over every parent link; the toolpath is McHmm's Voronoi
region and its parents come from its t = 0 loops (our weave-pocket regions gave the strips of one pocket each other's parents). The overlap-filter guess is gone; area3d_first 5 / 5,
horiz_order / horiz_skip untouched (ANCB 0). (2) The stay-down / retract choice DECODED (11.115: FUN_1801aabe0 -> FUN_1801af250 -> FUN_1801ab030 / FUN_1801aae70) = ours; the remaining
rapids-down differences on n6 / b6 come from the ramp start FUN_180174910 on arc loops (the DLL's chord walk alternates between two points of a small loop, ours does not). Next: keep the
Voronoi passes' arcs in ArP and read FUN_180051ab0's root order. (3) Plan 0x1416: FUN_180276d70 = the parametric trim (0x1e61..0x1e63), not on the air-chain path (11.116). Next: plan
0x1416's defaults (0x1e61), the boundary trim EnableTrimToBoundaries 0x1b3f, the links of open passes.
**area-3 handoff 2026-12-11 (h)**: (1) The ramp placement on arcs DECODED and ported (area_mill.md 11.117): FUN_18027e400 takes the LARGER arc root when in [0, 1]; FUN_180174910 on a loop
smaller than ScanForward jumps to the farthest piece end (FUN_18027d740) and pushes equal counts, FUN_1801753f0 splits that drop. am_ramp_frag on the Voronoi passes' own arcs (ArP.ai):
n6 links 6 / 26 now go up as the DLL, DLL entries on ours 27022 / 27022. Left: n6 links 7 / 27 - the ramp start is the DLL's, but our am_profile_link fails its region test where the DLL
stays down (next: our T at Z -4.975 vs FUN_1801adee0's region); rapids down n6 DLL 12 / ours 14; b6 / b3 not compared link by link; the 2D callers still use am_ramp_x.
(2) Plan 0x1416: 0x1e61 default "false", 0x1b3f "true" (11.118) - the parametric trim is never reached; the boundary trim (FUN_1802ed680) and the open passes' links are NOT started.
**area-3 handoff 2026-12-12 (i)**: (1) DAT_1809bf198 read under peloader (HMM_PEEK) = 2.0 * M_PI exactly (area_mill.md 11.119). (2) Rapids down = DLL link by link (11.120): the profile
link's region = the FROM toolpath's Voronoi region (ar_link_region), two-point passes cut, entries / ramp-pick P on the arcs (am_enter_at_arc, area_mill_ramp_pick_ai), FUN_18027e040's
arc far point in the ramp wrap: ball_hsm b6 14/14, b3 9/9, n6 12/12, area3d_order 5/5 cases equal. Left: rapid heights (11.68 item 5); area3d_ball (our mesh) b6 12 vs 14 (our own
passes differ there). (3) The 2D Area Clearance ramps use am_ramp_frag on line pieces (am_ramp2d; the 2D passes carry no arcs - giving them their arcs is the next step); the
open-fragment bounce NOT ported (no open pass reaches a ramp). (4) Air chains NOT started: plan 0x1416's boundary trim FUN_1802ed680 and the open passes' links - still refused.
op_compare area_tool_recalc differs from its golden in this tree with or without the ramp switch (MCAM_AM_RAMPX=1 same NC); it came with the master merge (guess: toollib.c) - not blessed.


**fillet-xform 5th pass 2026-12-12** (after the 2026-12-12 answers XF-KEEP / WO-LINE): (1) XF-KEEP DONE: a kept Transform op with posting on
writes "(TRANSFORM)" (its 1005 text, pcomment2) at the next op's comment$ (nc_post.c post_xf_comments); no op after it: refused
(xform_keep_post_test.sh 3 checks). WO-LINE: unchanged. (2) DONE: the MP route runs FUN_18003add0 "Output Tplanes relative to WCS" (on, as
Mastercam's default; CalcXmatrix dumped: transform_toolpath.md 18): corpus nci_dump 1373 / 1381 identical (every user part), 8 net parts'
NCI change, MP output of all 8 identical; mp_tplane_rel_test.sh. Open: TUTORIAL 9 (2018) 1013 view 55 -> 53 (duplicate stored views,
FindView's first match - Mastercam's view table numbering unchecked). (3) DONE: mp.dll + Generic Fanuc 3X writes tool planes turned about Z
(any origin) as the Top program (post_tplane3x_oracle.sh 39 / 39); the LinuxCNC post now posts Transform Assign new + Tool plane copies
(each the source's plane-local program under its own G5x); refused: tilted planes, different planes under one offset (ours, safety).
QUESTION: cui_xformop.c xfop_post_unsafe still refuses a Rotate by Tool plane made here even with Assign new (a turned copy is cut unturned
at its offset unless the fixture is turned) - lift it for Assign new?
Final suite 2026-12-12 (this pass): op 2/1070 (area_tool_recalc only, as before), misc 0/188, stockplanes 3/211 (as before), xform keep_post /
nc / newops / post / wo_match / wo_plane, post_toggle PASS, xformop_test 40348 / 40352 (as before), mp_tplane_rel PASS, post_tplane3x_oracle
39 / 39, mp_oracle_parts: Test01 / BRACKET4 / test-cube / buckle-v8 v9 v10 100 %, v7 97.9 %, v6 / v11 / v12 / NAKTO low - unchanged by this
pass (the user parts' nci_dump output is byte-identical before / after, the MP engine untouched).

**fillet-xform 6th pass 2026-12-12** (after XF-ROT): (1) XF-ROT DONE (5c0dd3ce): cui_xformop.c xfop_post_unsafe no longer refuses a Rotate by
Tool plane with Assign new (prm +0x54 = 2): each copy's unturned program at its own G5x; tilt / same-offset refusals of nc_post.c kept.
xform_post_test rot_toolplane_wo ("G54 X60.;G55 X60.;G56 X60.;G57 X60.", 4 cuts; red with the lift undone), rot_toolplane_same (Increment 0:
refused "share G55"), rot_toolplane_nowo (refused). (2) DONE (997e0ea0, transform_toolpath.md 18): GetShortViewNo = FindView first match,
|d| < 2e-7 strict (tpv_find_short); no re-normalisation (PlaneBase::SetMatrix33 copies a valid matrix); File > Open renumbers stored views
through DbViewMap (store_db_ent / FindByMatrix / AddMCView) - the session numbers are not the part's, and the NCI's view numbers are not
remapped by any decoded path: a 1013 / 1016 naming a view the part does not store is refused NOT DECODED (corpus: TUTORIAL 9 only).
Open: mccore FUN_1802b19a0 (Ghidra times out) - does it remap NCI / op view numbers; init_db's n_views reset. (3) NOT DONE: Create new
operations for stored source ops (CInterrogateMastercamFile::Load + FUN_180120d90 remap), drill points (our Hole has no entity link: the
copy needs FUN_18011d930 over point entities and holes tied to them in save / project), Mirror (FUN_18011be60 record swaps at op +0x8f8 /
+0x992 / per-opcode fields need mapping to CamParams; the chain reversal FUN_18011c0b0 .. FUN_18011b060; Mirror's NCI path not ported either).
Final suite 2026-12-12 (6th pass, <scratch>): op 2/1070 (area_tool_recalc only, as before), misc 0/188,
stockplanes 3/211 (gp_newop_seq, mgs_arrowtop_x9 x2: all among the 3rd pass's 32, as the 5th pass), xform post / newops / keep_post / wo_match /
wo_plane / nc, post_toggle, mp_tplane_rel PASS, xformop_test 40348 / 40352 (as before), post_tplane3x_oracle 39 / 39.

## 2026-12-12 session close (master 762e69d6, GitHub aafdbc9)
- Merged: m57 (drill / session post / FBM / Transform), m58 (vid-levels, vid-solids, vid-wire, vid-input, vid-inch / UNITS-1). App rebuilt 16:52.
- Not merged: ops-2d (21 commits, island facing etc.) - DONE: merged in int m59 (see the m59 entry at the top).
- Open user questions: G0-1 (interim rapid guard), FBM-T refusal (two tools share a number), Mirror with G41/G42, TP-1 left-hand taps, a Mastercam part with an FBM Drill op; GitHub release v0.3.0 or not.
- Old failures still open: area_tool_recalc (unsteady), gp_newop_seq external golden (Mcam2017 path string), mgs_arrowtop_x9, bbox_cyl_pushpull, ex_save/ex_save_edit, tool 80, planes 36, ui_text 37, cad 3.
- User warnings: prove out tilted / rotary / trochoidal / Transform programs; rotate copies need turned work offsets; check drill F in older posts.

## 2026-12-16: drilling (branch drill3) and Probing follow-ups
- Drilling, open: the kind 27 solid-pick record on save (+0x2c8 / +0x2ca, FUN_180067150, sld_assign_pt_idx; such points are saved as plain points with their Z);
  Change at point (FUN_1800833f0, its dialog). Origin of the CONTROL HORN 'C' records with t 0.92592; whether
  the depth filter's deletion sets op +0x94.
- Probing, open: let users extract Renishaw's string table from their own DLL (as with the icons; without it properties cannot be picked from a list);
  compare the tolerance shape switch with Renishaw; write the material / plane / group name records in a new part's NCI section;
  Windows check of the Probing Post Tool on our NC (windows_checklist 15 / 17).
- Toolpaths manager drag, open: other machine groups (in work, OPD-4); Make subgroup / nested groups; tool-row drop (list_op_copy mode 3); copies of Transform /
  Stock Model / FBM / Trimmed ops.
- Tests: re-bless planes, ex_save, ex_save_edit, bbox_cyl_pushpull after a look at each; 3 cad_compare failures.
- DONE 2026-12-16, on master: Probing (prb-ui), gp arc box speed-up (OptiRough TUTORIAL 7 op 5 21.0 -> 7.6 s), drilling (drill3), dialog record kept when the defaults
  cache is dropped, Pocket "Keep tool down" reaching the engine when ticked. pf_roundtrip.py repaired (364 controls, 0 FAIL) and in regress_par.sh.
- Page test, open: rt_Contour_25_1111 (Tab edit, grey now) and rt_Dynamic_Mill_5_90007 are no longer walked: check that both are meant to be grey / hidden.
- Sorting dialog: the two depth filter choices "Use entity at highest / lowest Z depth" are cut off by 3-9 pixels.
- windows_checklist: an AutoCursor pick on the centre of a circle drawn smaller than 8.7 px in radius gives its 0 degree point (dl_search_fast, drill_sort.md 14):
  seen in the code only, not in a running Mastercam.

## 2026-12-16: lathe tutorial UGglae0T2IE
- Compared with ours: formats/lathe_video_compare.md (stock setup, library tools, use stock for Rough, stock update, Verify, post are missing; metric labels bug).

## 2026-12-16: Toolpaths manager drag, second part (opman-drag merged)
- FIXED: a stored op's feed / plunge / speed edited in its dialog was lost in a project and stayed old in the part's op record (bnci_update.md "Saved").
- Drops into another machine group: the refused cases are in opmanager_menu.md 8.3. Paste still stays inside its machine group.
- A 2D High Speed op regenerated here opens dirty from a project.
- Copied 2D chamfer contours are saved in a part without their toolpath (the save says so).
- pl_bottom_save_reopen / pl_view_arc_right: the saved part differs between two runs of the same build (5 to 1789 bytes): find out why.

## 2026-12-17 (int-m66: review follow-ups, large parts)

- A copied drill op on a solid loses its points' tie to the solid on save (BRACKET4 op 19, TP kinds 0x1b / 0x1c / 0x27); the holes are in the right place. Mastercam: list_op_copy, formats/solid_history.md section 11.
- LOAD-1 (the progress window while a part opens): not shown for a part given on the command line (the main window is not up yet) nor for a STEP / CAD import.
- POST-WO2: Automatic offsets with one WCS but different tool plane origins still all post as G54 (not checked).
- Some post refusals name the op id instead of its number in the list (check_values and others).
- planes suite: three .mcx-9 files differed on rev-save2 before 08d7f031 (same size, 5 to 1776 bytes), cause not looked at.

## 2026-12-17 (lathe-engines: the questions, the clearance pass, remaining stock, threads, new ops)
- DONE: "Tool Collision" / "Tool Clearance Violation" are asked while a lathe toolpath is computed, Regenerate too (PostToolCrashPrompt, FUN_18000b3c0: lathe_nci_records.md
  4.10). LGR-8 is the second one. Nobody to ask: a collision goes on, a clearance violation stops the op.
- DONE: the clearance pass runs when Backplot opens, on the selected ops, in their stored NCI (4.9). Mastercam runs it too before a batch post and a setup sheet, not
  before Verify: our post and setup sheet do not run it yet (an op posted without a Backplot has the rapids of its generation).
- DONE: remaining stock in Lathe Rough with several areas and sections (lathe_rough_rest.md; millturn op 7 MATCH); end moves of ID ops; the stock a Thread cuts
  (lathe_thread_drill.md 1.7; tien op 16's stored stock); ops made here get start / end moves, the questions, the stock and the end point of the one before and
  hand on theirs; the save writes their stock copies (lathe.md 19.9).
- Open: Q-LR5 (lathe.mcam_8 op 2, millturn op 8: one end rapid more than stored); C-axis drills: FUN_1800698a0 NOT PORTED (lathe_oracle.md);
  the tool picture in the questions is its outline only; the order of an op's questions (4.10); AdjustHomeClearanceMoves at regeneration is not run.
  (Q-LR5, entry points after a pick, the project: see the next 2026-12-17 lathe-engines section.)

## 2026-12-17 (lathe-engines: the rapids decoded, lathe_nci_records.md 4.11)
- DONE: the clearance pass at the post (CBatch::PostSelectedOperations: per NC file name, that file's ops selected, after the NC question), before the lathe
  post is refused (P4); a project (.mcamui) keeps a stored op's section changed by the pass (LATHENCI) and our ops' changed rapids (LATHERAP); the
  approach after a picked point with entry points (the pick goes into the chain's entry list) and the rapid lead after a pick (code -1, not a feed);
  the Finish's armed rapid before every pass / chain (CutAllSections +0x2940: CalcRapidPts on the stock as cut, 0x200).
- Q-LR5 decided "cause unknown" with the evidence (4.11 step 7): the files are converted from X5 .. pre-release X9; 2017 writes the move.
- Open: the setup sheet does not exist in the app (its pass to be added with it); lathe posting (P4) - the pass only changes the stored toolpath now;
  no part on hand has a Finish with entry points and a question (home in the stock makes every pick unclear): the picked entry point is untested;
  C-axis drills FUN_1800698a0 NOT PORTED; AdjustHomeClearanceMoves at regeneration not run; the order of an op's questions (4.10).

## 2026-12-17: group drops, what is left (OPD-7b done, c7fc871f)
- Lathe / wire ops in a group moved before / after a toolpath group unchanged (list_ltl_copy) and the lathe / wire compatibility checks: still refused.
- The tree can show two active toolpath groups after a drop on a machine group's row.
- Group drops have no undo (as in Mastercam; the warning says so).
- Wire ops in OPD-7b: same code as lathe, no scene.
- Opening TUTORIAL #1 TURNING takes about 14 s, 13.5 s of it mesh_solids (20 solids): the solids are meshed one after another.
## 2026-12-17: Edit Parameters on stored solid ops (branch solid-edit; formats/solid_history.md 10.12 - 10.15)
- DONE: Body, Boolean (type, name, tool list), circular Pattern of ops, Shell, Thicken, Draft faces, primitives, Sweep; an op of a Boolean's tool solid (the solids above are
  rebuilt); an op a Pattern repeats; ops without a stored name; a changed name in every panel. Solids of a part are meshed side by side.
- Not replayed, so every op of that solid stays refused: Loft (one sample, the airfoil: Parasolid's smooth surface through several sections, and its stored body is refused by our XT reader
  too, so nothing to compare with); Trim; a Sweep along a spline (FUN_1800f9680; PORT 5 AXIS); WORM GEAR's 20 Sweep cuts (OpenCASCADE finds no intersection of the swept groove with the
  cylinder, the cut changes nothing); a Boolean whose tool was itself made by a Boolean.
- Left in the panels: a Pattern's removed instances (FUN_180284fb0, op+0x1a8); Non-associative on a stored Boolean; other sections of a stored Sweep.
- Differs from Mastercam: an edit that leaves a solid above a tool body unbuildable is refused (Mastercam marks the op invalid); the preview does not hide a body just added as a tool; the type's
  name given to an op without one is not kept after Cancel.
- Untested, no sample: a tool body inside a tool body.
- Time: each of the four B-spline Booleans of TUTORIAL #1 TURNING takes 2 - 3 s (OpenCASCADE), so one replay of a main solid takes about 10 s on a quiet machine; the first edit in the app
  (double-click: the check replay, then OK: the edit replay, XT written, read back, meshed) took 16 s at load 10 (2026-12-17). Not looked at: keeping the check replay for the OK. HOUSING COVER opens in about 20 s: one solid,
  sampled blend surfaces, then refused (BLENDED_EDGE 447 is 0.147 mm off) and drawn by the other mesher.
- Accuracy: of 1160 replayed bodies, only the main solids of the TUTORIAL #1 TURNING parts are written with tolerant edges after an edit, three each: 0.0083, 0.0173, 0.0184 mm (occt_xt.md 14).
- Parts saved here give every ordinary solid's records the same ids (cui_sldsave.c body_base 0; Mastercam's are addresses): worked around when a solid becomes a tool (sld_opsblock_shift).
- sld_names_test was in no suite list, so its golden went stale from 2026-12-04 (71782273 made more faces match): in regress_par.sh now.
- No thread-sanitizer run of the solid meshing threads (the safety argument is in occt_mesh.cpp's comments).

## 2026-12-19: ModuleWorks engine (SIM-MW1, branch mw-engine; formats/mw_engine.md)
- DONE (mw-engine-2): grid init, cube / box-mesh fill, volume decoded and ported (viewer/mw_field.c; mw_field_oracle.sh 7/7 identical); --mwv NAILS / BOXMESH / STL.
- DONE (mw-engine-3): flat end mill linear cut, all kernels and both views (viewer/mw_cut.c; mw_cut_oracle.sh 23/23 nail-identical); verify.c hook behind MCAM_MW_ENGINE=1 (mw_engine.md 10).
- DONE (mw-engine-4): Mastercam's Verify precision (KinematicTree.UpdatePrecision, mw_precision; index 5 / factor 1 defaults); ball end mill linear cut, both views (mw_cut.c MW_BALL; mw_cut_oracle.sh 42/42 incl. after the end stamp); hook takes ball tools (profile test ours).
- Bull (mwvSolidTorusIntersector @180a99848): map in mw_engine.md 10.y (variant @1804e0540 -> ebdb0 / e5400 / e13b0, stamp @1804f1a60, 0x18-byte masks); decode + port next, same oracle cases.
- DONE (mw-engine-5): the Simulator's tool conversion (machsim @1808357b0 by tool type; mw_engine.md 10.z): VfTool.mw_kind replaces the profile test.
- mw_field_volume vs the engine's "current" (about 0.003 % on some stocks with identical nails): probably the change listener (+0x60) accumulating; not on the Verify path.
- PrecisionIndex 10 (adaptive, PrecisionAdjustmentFactor, DataModel 3): not handled (taken as 5).
- DONE (mw-engine-6): the Verify window's Precision slider (MainWindowViewModel.PrecisionIndex + ConfirmSimulationReset; mw_engine.md 10.z).
- Tool parts (MW-7, mw-engine-6): Mastercam's per-part behaviour (GetToolbehaviour, slot 141) and machsim's shaft / holder construction decoded (mw_engine.md 10.aa); next: oracle TOOL with parts, the sweepers (mwvToolPartContourToSISweepers @180a9d848), port, then the hook for np > 0.
- The "Cut" part settings (TurningFluteCut / ShaftCut / ArborCut / HolderCut, Lathe*Cut; all default true): no UI here yet.
- DONE (mw-engine-5): MW is Verify's default (MCAM_MW_ENGINE=0 = off); but moves with a tool part stamp (np > 0) still go to our engine, which in practice is most app tools (decision asked).
- DONE (mw-engine-5): arcs for flat + ball (CircularSweepCut linearised as the engine does, mw_cyl_arc; mw_engine.md 10.w; mw_cut_oracle.sh 78/78).
- Arc ArcData source (mwHelixMoveCreator: normal / sweep sign / CW flag +72): the hook's convention is ours (+n of the plane, signed sweep). Not found in the managed code (mwubvsproxy / mwsimstreammanager only copy or deserialise ArcData); it is filled natively in machsim's move stream (mwPostedTPCreator vtable @180cbcc18: its slots are not functions in the ghidra_machsim analysis). The oracle gives the same nails for sweep -a about +n and +a about -n, so the choice does not change the cut.
- DONE (mw-engine-7): trace snap @180329060 for linear moves (mw_engine.md 10.ab). Open: whether the arc chords go through it too.
- Tool parts (mw-engine-7): oracle TOOLS / BEHAV / CUTSIMLOG; the shaft = OneSide intersector with a cone sweeper (mwvConeSweeper @180a9b9e0) — port next; then the holder (mwHolderDefinition profile: @180372da0 contour @1803c3f50) in the oracle; moves whose parts stay above the stock already go through the port.
  2026-12-20 (mw-engine-12): the shrink of a collision-checked part = its element's collision tolerance (shaft: slot 103/104);
  Mastercam's UpdateParameters sets CollisionTolerance 0.006 (flute / shaft / arbor) and HolderCollisionTolerance 0. The cone
  sweeper's structure is mapped (mw_engine.md 10.ae); the port is not started. Open: are the 0.006 / 0 scaled for inch parts?
- DONE (mw-engine-12): ShowEdges lines (mw_mesh.c; mw_mesh_oracle compares the line groups) and the Verify ribbon's Show Edges.
- DONE (mw-engine-13): collision tolerances by units (CreateDefaults: 0.006 in = 0.1524 mm, holder 0; vf_set.coll_tol), MeshQuality
  (only a resend on change; mw_mesh_oracle 38/38), the edge lines drawn as SimStreamAbstractRenderer does (polygon offset 1, 1 on the
  faces, glLineWidth(LineWidthScale)); the shaft cone's call map + tools/tests/mw_cone_cases (mw_engine.md 10.af). Next: the cone port
  (10.af handoff), then the shaft through the port in verify.c, the holder, the bull, the stock rasterizer.
- DONE (mw-engine-14): the shaft cone for moves along X / Y, vertical moves and turns (viewer/mw_cone.c, oracle-only;
  tools/tests/mw_cone_oracle.sh 24/28, diagonals / ramps TODO: the plane normals' rotation @1805ccdf0 / @18054d8f0); Mastercam's shaft
  (GetCuttingDepth + 1e-7) is the flute's cylinder in the engine, so a shoulder that is not collision-checked no longer keeps a move
  out of the port (mw_engine.md 10.ag). Next: the holder / arbor, the bull, the stock rasterizer.
- DONE (mw-engine-15): the arbor Mastercam sends (machsim @18084a2f0 / @18084a820: shank type 0 a cylinder of ArborDiameter,
  L − ShoulderLength high above the mill's length), tools of several elements in the port (mw_cut.c MwTool: element order
  @18007f120, the whole-tool move filter @180053640 / @1802589d0), the chords' tolerance extent max(lx, ly) (@18011ae20 /
  @18039be60); tools/tests/mw_arbor_oracle.sh 31/31; verify.c runs flute + shaft + arbor through the port, an unchecked straight
  arbor no longer keeps a move out (mw_engine.md 10.ah). Second round: the history keeps the unsnapped move, the block clip,
  the material test @1803ebad0 and slot 1's early exit ported (mw_arbor_oracle 40/40, mw_mesh 42/42); a negative arbor (no
  true length), a shoulder diameter 0 and rapids whose shaft / arbor reach the stock go through our engine (not decoded). Next:
  the holder (collision tolerance 0) + collision checking, arbors of cones (shank types 1 / 2), the bull, the stock rasterizer.
- Move history (FUN_180269b60 from @1800ff580) and the upstream move filter (trace box vs stock, vertical retract): the nail's move word and Cut's result.
- DONE (mw-engine-15): block grid (field +0x50: max @1802fc5f0, clip @1802f9c30 -> @1802f9310 in the four ported kernels, material test @1803ebad0 / @1802fb530, early exit @1805beff0 / @1805beea0); the other clip callers come with their kernels.
- PARTLY (mw-engine-16): the holder (mw_engine.md 10.ai): oracle HOLDER (Mastercam's convertor + transform), mw_holder_cyls (cylinders,
  removing material: tools/tests/mw_holder_oracle.sh 35 / 42). OPEN before verify.c may use it: the collision-checked element path
  (@1800ff580 flags +0x92 / +0x93, FUN_18032ddd0, the nail callback; Mastercam's default holder is checked), the ASSOC 31 holder record
  Mastercam sends (tp_holder entries: points or {d1, d2, h}?), holder cones, TPL > OAL (general intersectors), the inch VOLUME case.
- PARTLY (mw-engine-19): the shaft / holder cone sweeper (mw_engine.md 10.al): constructor, side planes and the half rings decoded
  (viewer/mw_cone.c; X / Y / diagonal moves in the plane, vertical moves; mw_cone_oracle 24 / 28). OPEN: the two bottom disks
  (@180551fc0, @1804fe3d0, @1805c51b0) for cases_diag, the turn path @1805caae0 (still fitted), ramps (@1805c8ae0 path), cone arcs;
  then cone holders / tapered arbors through the port in verify.c.
- PARTLY (mw-engine-20): the cone's bottom disks (start, swept, turn, finish) and the turn path @1805caae0 decoded, the fitted turn
  order gone (mw_engine.md 10.am; mw_cone_oracle 34 / 37, diagonal turns included). OPEN, in order: ramps (mwvSIConeSweepProjection
  @1805c8ae0 / @1805c7650 and the three swept-cap surfaces @180551250 / @180551720 / @180550be0, dumped in work/mw/v_ramp.c), cone
  arcs (sweeper not mapped), then cone holders / tapered arbors through the port (decision: only once turns, ramps and arcs are all
  ported), then 10.ak's list.
- DONE (mw-engine-21): the cone's ramps (@1805c8ae0 with @1805c7650 / @1805c8130 / @1805c8970 / @1805cba90 and the X / Y / diagonal
  swept-circle writers @180520e60 / @180522250 / @18052b380), the checked shaft's shrunk cone (@180339130), the id switch
  (@1804bc150) and arcs (the arcs' intersector's own cone sweeper): mw_cone_oracle 66 / 66 (mw_engine.md 10.an). OPEN, in order:
  cone holders and tapered / reduced-neck arbors through the port in verify.c (an MwTool element backed by MwCone; inverted cones
  @1805c66f0 not ported; tramming-rod's holder against mwverifier.dll), then 10.ak's list. Flagged: @18052b380's 4-wide normal
  block not compared with the disassembly; the writers' scanner range clipped to the field (gdb: the move's box).
- DONE (mw-engine-23): cone solids in their own OneSide intersectors with a sweeper list (one intersector per solid), holder cones and
  tapered / reduced-neck arbors through the port in verify.c (inverted cones still ours), tramming-rod's holder = mwverifier.dll, the
  chamfer mill (type 12, mwChamferMill @180377600) through the port, degenerate disks (mw_engine.md 10.ap; mw_chamfer_oracle 23/28).
  buckle-v12: 3 moves left in our engine (a drill cycle + 2 retracts), BRACKET4: 121 (the type 24 thread mill). OPEN, in order
  (MW-9 / MW-10): drill canned cycles; the PCR racks (stock from a solid / STL, drill first); the thread mill; the chamfer's flute <= h
  split and the line chord tolerance of a checked chamfer element; a cutting cone's line after an arc (1-ulp normals); the CUT / ARC
  rc of short arcs (buckle replay: 240 results differ, volume 5438.81885 vs 5438.81836); inverted cones; bull; rapids + collision;
  Compare; 10.ak's rest. misc goldens verify_holder_miss / verify_stop_collision changed (the chamfer mill now through the port; not
  blessed: see the mw-engine-23 report).
- DONE (mw-engine-27): the border grid's epsilon (@18048b910, 1e-4 on the racks) and the face rasterizers' lane spacing dx'
  (@1804fde70 / @1804fe680): both racks' nails and rc = mwverifier.dll (the 96 rack's edge nail and the side-plane residual); a
  straight-shank end mill with a TaperLength value through the port (the racks' T5). Left (mw_engine.md 10.at): rapids whose shaft /
  arbor / holder reach the stock (rapid mode's element set-up, the checked shaft's shrink: racks 18 / 16, tramming-rod 3, buckle 2,
  BRACKET4 3); inverted cones (reversed-axis cone faces); the thread mill (machsim @18083ef80 / @18083dc20, BRACKET4 T8); buckle's
  short-arc rc; old tools' pending moves on screen; chamfer short / x_deep_c / arbor_c; chip-break pecks (NCI 81 +0x50 / +0x60, needs
  more than one nc_post.c line: asked); a stored op's peck 81; bull; Compare; 10.ak's rest.
- DONE (mw-engine-28): rapids through the port (@1800809d0 / @1802b1d30 split, @1802b6ba0 rapid tolerance, shrunk collision parts,
  rapidCollisionReportSuppressed); the engine's default collision tolerances 0.006 (x_deep_c / arbor_c pass); the chamfer's short flute;
  chip-break pecks (cycle 2, from bee42612's NcMotion.peck2 / cb_retract); Render's stamping of pending moves found (not taken: ids
  only). mw_rapid_oracle 24/24, mw_chamfer 28/28, mw_drill 22/24 (chipbreak known). Parts: only BRACKET4's thread mill (118) and the
  96 rack's 2 T6 rapids are ours. Left (mw_engine.md 10.au): inverted cones; the thread mill (machsim @18083ef80 / @18083dc20);
  short-arc rc / the chip-break's last rc; the general intersectors' shrink; a stored op's peck 81; .mcamui drill_peck2 /
  drill_cb_retract (posting agent's PKEYS); bull; Compare; stock from solid / STL; 10.ak's rest.
- DONE (mw-engine-29 / -30): inverted cones, the thread mill, settings slot 0x150 (the collision tolerance as @18083daa0's x), the
  general factory's shrink of a one-cylinder element, Render's stamping on a full redraw, SmoothAnimation's stamping (buckle's
  short-arc rc, chip-break). All six pcr-sorter / mine parts: 0 ours, volume, rc and every nail = DLL (mw_engine.md 10.aw). Left:
  helix_c (a full-turn helix's trace end); a stored op's peck 81 (nc_post.c, posting agent); bull; Compare; stock from solid / STL;
  the general factory's cones / steps; the other local/test-parts mill parts; 10.ak's rest.
- DONE (mw-engine-31): the op's holder on a profile tool (thread-test 0 ours), tools tp_build refuses through the port (approx), the
  ball peek crash (RASTER / HORIZONTAL), the stock from a mesh (@1805a7690 Rasterizer<2>: mw_stock_oracle 9/9; TUTORIAL 7 x2 and
  Thread Milling 0 ours = DLL); every local mill part through Verify with reasons (mw_engine.md 10.ax). Left: bull (4 training
  parts), center drill / tap (BLOCK, CONTROL HORN), X8 tools with ShoulderDiameter 0 (question), RESTMATERIAL outline, helix_c,
  general factory cones / steps, Compare, peck 81, 10.ak's rest. The mesh stock is behind MCAM_MW_MESH_STOCK=1 (OUR faceting of a
  solid / cylinder, not Parasolid's; the field's volume with empty nails): open question.
- DONE (mw-engine-32): the bull end mill (mwvSolidTorusIntersector, checked / shrunk torus included; mw_bull_oracle 41/41); the four
  bull parts (SWARF x2, CURVE 5 AXIS REVIEW, RASTER) 0 ours, replays = DLL (mw_engine.md 10.ay). Started: center drill / tap
  (oracle TOOLCD / TOOLTAP; the center drill's profile not explained yet). Left: center drill / tap (BLOCK, CONTROL HORN), mesh stock
  (STL on; Parasolid's faceting), X8 ShoulderDiameter 0 upgrade, RESTMATERIAL outline, helix_c, general factory cones / steps,
  Compare, peck 81, 4/5-axis, 10.ak's rest.
- DONE (mw-engine-33): center drill (mwCenterDrill @180378de0 / @180706e70) and tap (@18037d310, general intersectors, holder, the
  walker's disk classifier @1805c43c0) through the port; STL stock as a mesh without the env; RESTMATERIAL (shank type 0 from the
  fields); a stored op's peck 81 checked (55145850). BLOCK / CONTROL HORN / RESTMATERIAL 0 ours, replays = DLL (mw_engine.md 10.az).
  Left: X8 ShoulderDiameter 0 (TlMgr v6 archive; question), helix_c, the tap's corner (radius type 1), the plunge/level id tie,
  general factory cones / steps, Compare, 4/5-axis, solid / cylinder stock faceting, 10.ak's rest.
- DONE (mw-engine-35): machsim's double -> float stock mesh cast decoded (FUN_180178a80 cvtpd2ps); the cylinder stock (Options and Stock
  Setup, Top plane) as machsim's mesh through the port without MCAM_MW_MESH_STOCK; MW-VOL (no removed volume on the status line);
  MW-SOLID (a solid stock = OCCT BRepMesh at Parasolid's options of mcgeomsld FUN_180052730, approved approximation) (mw_engine.md
  10.bb). Left: Compare (mwvTargetComparisonHandler map in 10.bb), 4/5-axis (MULTIAXIS ROUGHING FALSE FLOOR: Handbook Volume 3
  Files), helix_c (not the end frame), the tap's corner, the id tie, the general factory's cones / steps, a cylinder in another
  stock plane, 10.ak's rest.
- DONE (mw-engine-36): a Stock Setup cylinder in any stock plane goes to Verify unrotated (GetStockSetupValuesInForUBVS); library
  tools' TruePhysicalLength = OverallLength (TlToolMill FUN_1807dd800) and shank 1 / 2 tools with the arbor contour through the port
  (st_verify_cyl's FLAT END MILL - 10); Compare's deviation decoded and ported for the port's field (mw_mesh.c, mw_compare_oracle.sh;
  mw_engine.md 10.bc). Left: Compare's residual (<= 6.1e-5 on some nails: Pulldown / kd-tree pruning), the type-16 display mesh's
  wall / bottom colours, the Workpiece target's tessellation; 4/5-axis (FALSE FLOOR); helix_c; the tap's corner; the id tie; the
  general factory's cones / steps; 10.ak's rest (lathe stock, machine simulation, stock save / load, remaining Verify options).
- DONE (mw-engine-43): the long rapid (b6.case): the engine's tolerances are box-relative (@1800f5550's block: the elements' and the
  split length L = the larger of SetCollisionTolerance and the box's largest side x 1e-4 (@1800f5c10), +0x18 = the box's largest
  coordinate x 1e-5); the general chamfer mill's contour (mwChamferMillApproximation @1808035f0) through the walker and
  mw_gen_offset (@1806525d0's short point removal, pieces below the cut): its rapids on the port. Left (mw_engine.md 10.bj, Next):
  lathe Verify on the engine (spindle mode slots 37 / 40 / 42 / 44 / 50, the lathe tools; the app's lathe_verify.c is another
  agent's), stock files (STL / .ssf, slots 266 / 267), remaining Verify options, machine simulation; the offsetter's near-collinear
  removal / arcs / overlaps stay guards.
- DONE (mw-engine-42): the general factory's shrink for the walker's contours (mw2dPolygonOffseter @1807a19a0 for a convex contour
  offset inwards: the raw lines, the arrangement's crossing parameters @18069d260, the axis split @1804c3360, the profile builder
  @1806fe4f0; mw_cut.c mw_gen_offset): every tap's rapid runs on the port (mw_tap_oracle +22 rapid cases); the stock's tolerance
  (@18011a3f0, 1e-6f x the box's largest side) for the rapid block's +0x10 / eps (was 6e-05 fixed). Left (mw_engine.md 10.bi): a long
  rapid at PRECISION 1.3 differs also for an end mill (scratch b6.case); the general chamfer mill's shrink (its contour in doubles: the
  sweepers are made from floats in verify.c); the offsetter's arcs / overlaps; 10.ak's rest (lathe stock, machine simulation, stock
  save / load, remaining Verify options).
- DONE (mw-engine-41): helix_c (an arc's trace never drills along the axis: IsDrillingAlongOrientation's sweep-helix slot is empty;
  mw_thread_oracle 34/34); the tap's corner radius (mwTapRHApproximation's contour, the arc polygonized with PRECISION x 0.1, cadcam's
  trig, the walker @18054bf90 as mw_tool_walk, the cone's ramp caps gated by the walker's exposure; mw_tap_oracle 32/32, the app ports
  it). PARKED (ENG-MX): 4/5-axis (use5axis / DataModel 3, MULTIAXIS ROUGHING FALSE FLOOR); oracle CUTQ kept. Left (mw_engine.md
  10.bh): the general factory's cones / steps (mw2dPolygonOffseter @1807a19a0: every tap's rapid is ours); 10.ak's rest (lathe stock,
  machine simulation, stock save / load, remaining Verify options).
- DONE (mw-engine-40): maxHandles' n decoded (the Pulldown output's triangle vector); Compare's type-16 display colours (cell
  colours compared as integers, @1802d1bd0 for multi-colour / steep triangles): mw_compare_oracle 18/18; the plunge / level id tie
  (tap 22/22, cdrill 20/20). 4/5-axis: SelectEngine's use5axis traced to mcamConvertors::mwSessionHandler slot 3 @1801960b0 (caller
  not found); both DataModels cut tilted moves in the oracle (CUTQ). Left (mw_engine.md 10.bg): use5axis's source, then the tilted
  path (DataModel 1 nail field and / or DataModel 3 mwvExtFieldWorkpiece) for FALSE FLOOR; helix_c; general factory cones / steps;
  10.ak's rest (lathe stock, machine simulation, stock save / load, remaining Verify options).
- PARTLY DONE (mw-engine-38): Compare's Pulldown pass - stage 1 (the consistency fixer @18063beb0 / @180638670) ported bit for bit
  (mw_mesh.c mw_pull_fix; tools/tests/mw_pulldown_oracle.sh 15/15); stages 2-5 decoded (mw_engine.md 10.be: face types by the 0.015
  band, components / seeds / region growing @18046cd50, the 3 filtered meshes with type-2 regions reversed, curtains per boundary
  edge @18046d450, join @1802ea9a0). Left: the boundary-edge container FUN_18046bba0 / FUN_1804743d0 and the face normal FUN_1802efbd0,
  then port stages 2-5 + feed the comparer; the kd-tree @18088dad0 + leaf cache; type-16 wall colours; fixtures via OCCT (answered:
  same mesher as the workpiece, MW-SOLID); 4/5-axis; helix_c, tap corner, plunge/level id tie, general factory cones / steps; 10.ak.
- DONE (mw-engine-37): Compare's residual decomposed (mw_engine.md 10.bd): the comparer measures against the Pulldown pass's OUTPUT
  mesh (@180475b70: consistency fixer @18063beb0, regions, curtains, @1802ea9a0) through DistCalcMesh's kd-tree with a per-leaf
  triangle bound cache (@180891280, decoded); with the DLL's own Pulldown mesh (oracle PULLDUMP) + that cache all 9 known cases are
  identical. Workpiece target / workpiece solids = MW-SOLID's OCCT mesh at the workpiece tolerance. Left, in order: port the Pulldown
  pass stage by stage (PULLDUMP files), the kd-tree build @18088dad0 + leaf cache, the type-16 wall colours; the fixtures' solids
  (same mesher: question); 4/5-axis (FALSE FLOOR); helix_c, tap corner, plunge/level id tie, general factory cones / steps; 10.ak's rest.
- verify.c bridge: the display mesh from the nails (MW-3) instead of nearest-nail columns (nearest nail kept as the bridge, Q2).
  - MW-8 (2026-12-19, mw-engine-8): ModuleWorks' display triangulation is ported (viewer/mw_mesh.c, mw_engine.md 10.ac):
    tools/tests/mw_mesh_oracle.sh 15 of 15 renders with the same triangles, positions and colours as mwverifier's Render.
    Open: (1) @1802d77b0's normal for steep triangles from the cutting move (the port uses the face normal; on a ball floor
    more than half the vertices); (2) the colour scheme (@1801b5c60 / @1801b42d0); (3) the edge lines (ShowEdges; done mw-engine-12);
    (4) verify.c: show and measure the field through mw_mesh.c instead of the columns (not hooked up yet).
    Decided 2026-12-19 (coordinator): Q1 (a) field only while every cut went through the port; Q2 (b) decode the colour scheme
    first; Q3 (b) port @1802d77b0 + the tool trace list first; also the re-sent sub-volumes and ShowEdges. Order and addresses:
    mw_engine.md 10.ac "Handoff".
- Mesh rasterizer for non-box stock meshes (@1805a7690 / @1805a5c50).
- Oracle: tool axes other than +Z.
- The mwgeolib Ghidra import (~/mastercam-re/ghidra_mw) was stopped part-way: re-run before decoding geometry.
- DONE (mw-engine-24): general intersectors for a tool without a true length (negative arbor; both PCR racks): flat + chamfer, the cylinder sweeper, moves of no length, the shared snap map (fixes the 1-ulp line-after-arc residual), old tools' pending moves stamped by the volume getter (mw_engine.md 10.aq; mw_general_oracle.sh 49/49). All six parts' replays: VOLUME = DLL.
- Open (mw-engine-24): drill tools / canned cycles (racks' T1, buckle op 7); thread mill type 24 (BRACKET4); PCR chamfer side-plane rows <= 3.4e-5 (@18052a060 lanes); buckle one ARC rc (move 12); general path for ball / bull (walker arcs); when Mastercam stamps an old tool's pending moves on screen.
- DONE (mw-engine-25): the racks' TruePhysicalLength 0 was our loader's (TL_ID tools: SetFromOldTool sets +0x870 = OverallLength); narrower shoulder (no neck / taper) stays in the 3-axis port (mw_engine.md 10.ar). Open: shoulder taper (racks' T5), drills first.
- DONE (mw-engine-26): drill tools (type 3) in the port, canned cycles expanded as mcverify does (rapids, R, Peck Drill pecks; mw_engine.md 10.as); racks' T1 and buckle op 7 no longer ours. Open: an edge nail of a plunge (@1805c54c0 row crossing, 10.as), chip break pecks (cycle 2: +0x60 not in NcMotion), a stored op's peck 81 (nc_post E_nci_mill_81 has no pecks), drill arbor_c (checked shaft shrink); next the shoulder taper (T5).
- MW lathe Verify (mw-engine-44, mw_engine.md 10.bk): oracle SETI / GETI / CALL0 (spindle slots) done; a revolved mill tool cuts the same in every spindle mode. What Mastercam sends for a lathe tool decoded (an extruded insert contour, thickness vector; machsim mwToolConvertorRevExt). Next: oracle TOOLEXT, the engine's turning cut of an extruded tool (SolidDispatcher @180a1ca28), SetLatheSpinState, port + lathe_verify.c hook + lathe rows in the per-part table; then stock STL / .ssf.
- MW lathe Verify (mw-engine-45, mw_engine.md 10.bl): oracle TOOLEXT builds the extruded lathe tool through machsim's converter (MCCore chaining answered in the harness). Turning happens only in DataModel 3 (dexel), and Mastercam picks DataModel 3 for every job with a lathe op (mcverify FUN_180030940, also multi-plane / rotary / slot-mill / solid-stock mill jobs). Next: check the six mill parts against that rule; DataModel 3 + turning port needs a user decision (ENG-MX parks DataModel 3 for mill); SetLatheSpinState -> listener +0xf0, SetLatheDefinition matrix; then stock STL / .ssf.
- MW-DM3 DataModel 3 port (mw-engine-46 / -47, mw_engine.md 10.bm / 10.bn): viewer/mw_dexel.c - Init, cube / box-mesh fill, the mesh import (@1805a0290, one thread) and AddVolume's box clip, volume - identical to the DLL record by record (tools/tests/mw_dexel_oracle.sh 21/21). The oracle has a real GL context (tools/peloader/mwv_gl.c): Render's triangles are the same with and without (one path to port). Next, in order: 3-axis cuts (the hit record into @180408010 decoded; the kernels' upper surface, the subtraction @1802f1e70 / @1802f11f0, the x / y fields); the dexel stock's GetMesh / Render (mwvExtFieldRenderManager); cylinder / revolved fills; turning (@1801eb360); the op-scan selection in verify.c / cui_verify.c (FUN_180030940, stock shape +0x1264, DAT_18005ff40); lathe_verify.c hook; DM3 rows in the per-part table.

## 2026-12-18: posting, second part (branch post-full-2; formats/post_gaps.md 5 / 6)
- POST-LNCI (in progress, post-full-5): the lathe NCI writer for lathe ops made / edited here. Done: the tool records (lt_bnci_records)
  and the section start to the first 1002 (nciw_lathe_sof), byte-identical on the corpus; the whole section (nciw_lathe_moves, home,
  RapidFeedrate, AddCtourFlagsLathe, lead flags) identical for the tutorial's Point / Face / Cutoff ops (lathe_toolnci_test.sh). Left
  (formats/post_gaps.md 6 (a)-(g)): Rough / Face / Groove flag words, multi-block sections, non-move records, float noise, tien's
  RapidFeedrate; then mp.dll and the app's post (lathe ops still "Not posted"). 2026-12-19: 20112 ToolPrefix (lt_tool_prefix) and the
  1011 / 1012 post text values (post_text.c, page 0x26) decoded and ported; open there: AllowMTPostTextChange's callers (MC extensions
  machines), the mill page 0x25 (cam_postvals.c still a Fanuc stand-in).
  2026-12-19 (post-full-7): FixClearanceCFlags' 0x400 (Face op 1 identical), Rough's lead 0x100, Groove's rough-block flags (this+0x40e6,
  add_end_cut_at_fpos) done; the Y (+0x28) signed zero (nci_write.c lathy) done. Next: Groove's finish blocks (decoded 2026-12-19:
  lwr_sof_opcode 0x1800c0960 = lwr_sof's records with 1013 written under opcode 0x3d and the 1002 at (0,0,0) until add_rapid_to_tool_change;
  finish_one_cut overrides op +0x30c / +0x310 +0x32e (op +0x15d0) / +0x328 +0x32d (op +0x15e1) around it) (finish_one_cut: lwr_sof_opcode 0x3d per cut - a Move block mark and the
  block's op overrides through to nciw_lathe_moves), tien's canned rough (1040), the non-move records, then mp.dll / the app's post.
  2026-12-19 (post-lnci-10): Groove finish blocks, thread 200 / 201, drill 82 / 81, the canned rough's profile section (1040 .. 1041) done;
  the app's post writes lathe ops (nciw_view -> lathe_nciw.c). Open (post_gaps.md 6.1 items 4-7): tien's 2018 ASSOC 42 machine
  components (RapidFeedrate / InitToPostText; user decision), Rough's Z noise, the save of regenerated stored lathe ops, the X8 Rough's
  last G0; mp_cli's coolant words M8 / M9 that mp.dll leaves out on the tutorial parts (MP engine).
- The shared GX golden pl_bottom.mcx-9 (planes, outside the repository) holds the chorded NCI from before PL-1: re-bless it (the
  saved part now carries the Contour's arc records).
- DONE (post-lnci-20, nci_write.c tp_push: the 2018 TP records narrowed; post_gaps 6.1 item 39): the 4 made-here drill ops of the 2018 Handbook BLOCK.mcam regenerate with heights of -1e20 (post_coverage_made.sh): not a quick
  find (the 2018 op's height fields as our drill engine reads them) - an engine / loader gap, not a posting one.
- METRIC_TUTORIAL_9 (2018): its tool / construction plane record names view 55, which the file does not store (Mastercam makes it
  in its session - where is NOT DECODED: the planes archive at load / AddMCView?). Still refused by nci_ascii (Tplanes relative to WCS).
- mp.dll writes an output variable that has no fmt with its name ("gcode$ 1001."), ours writes the value only ("1001.") - checked
  2026-12-19 with copies of MPLFAN (forced `*var` in a normal postblock and in pwrtt$): every such variable gets "name value". Our
  DressedFormattedNumberString (mp_out.c dressed) writes the name only for the `~` debug codes 0x387 / 0x388, as the decomp of
  @1800bb9a0 does (no fmt: the name only for those codes) - so mp.dll must give such a variable a fmt (prefix = its name?) or the
  debug code at parse time (ProcessPostBlock case 0xf, decomp/mcpost_parse.c l.48754: the modifier class '4' -> 0x387): NOT FOUND
  in a time-boxed look. No post on disk outputs an unformatted variable (post_coverage: 0 differences).
- DONE (post-full-4): POST-MG4 / MG5 (per-group names, cam_cli split), POST-NEXT 1 (material of made ops; a new part's sections
  get 20010 .. 20019), POST-NEXT 2 for posting (the capture of solid-chain ops). STILL OPEN: the save writing an op on solid-picked
  chains into the file (its SldToolPOp in the solid's history, NOT DECODED for writing).
- DONE (post-full-3): Q5 / Q6 / Q7 = POST-WO3 (warning), POST-MG2 (as Mastercam already), POST-MG3 (LinuxCNC: one file per group).

## Simulator view leftovers (sim-mainview, 2026-12-20; formats/simulator.md 6)
- SIMWF-1: decode MachSim FUN_18082e2d0's spline filter (ent +0xb5 == 3) and NURBS order test (+0xd1/+0xd2); ours sends every curve.
- SIMWF-2: the line-width > 5 message box (FUN_18082e870): decode its resource text, then port.
- SIMWF-3: the level gate get_wire_on_sim / get_wire_level (FUN_1808044b0 / FUN_180804640): decode, port.
- SIMWF-4: the Simulator's starting view (bracket4-dashed opens zoomed in with a large tool disc at move 0): decode
  UpdateViewFromMcam's initial fit and follow it (shared camera today).
