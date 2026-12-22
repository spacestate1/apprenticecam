# Simulation tutorial c2Yh0e5WCF8 against ours: Backplot, Verify, Machine Simulation (2026-12-18)

Video: "MASTERCAM SIMULATION OVERVIEW" (Jesse Trinque, 42:02, uploaded 2020-04-03, made for an RPI manufacturing class),
**Mastercam Mill 2017** (Simulator backstage: version 19.0.11004.0, build 2016-09-09), **inch**, machine "GENERIC HAAS 3 - AXIS VMC".
Videos show where to look only (user rule 2026-12-05): nothing here is a source to port from. Files:
`~/mastercam-re/work/videos/c2Yh0e5WCF8/` (video, `still/f_NNNN.jpg` = one frame per 5 s, frame N at (N-1) x 5 s; `hi/` = single
frames named by time; `transcript.txt` = the auto subtitles, de-duplicated, per 30 s). Chapters (from the video): 0:00 accurate
simulation overview, 3:04 tooling and holder, 15:25 fixturing, 20:13 stock, 22:37 verification and analysis, 26:59 stock model and rest
milling, 31:09 advanced verification, 33:25 finishing and collision checks, 39:32 machine simulation.

**The part and the program.** A mould block with one cavity (solid, level 1 "Part"), a drawn stock solid (level 2 "Stock"), a Kurt 6"
vise merged from GrabCAD (level 2000 "KURT 6" VISE", level 999 "vise wf"). Ops: 1 Surface High Speed Dynamic OptiRough, T1 0.5 bull
(1/16 corner, 4" OAL, 2.25 flute, custom CAT40 ER32 collet holder built segment by segment); 2 Stock model "after roughing" (source op 1,
initial stock = Stock Setup); 3 Dynamic OptiRest, T2 0.25 bull, rest from the stock model; 4 Waterline, T3 0.125 ball, shrink-fit holder,
0 stock to leave.

**Which simulators.** All three of Mastercam 2017's are shown: **Backplot** (classic, the docked VCR bar; 3:45, 23:10), **Verify** (the
Mastercam Simulator window, 23:40-38:30) and **Machine Simulation** (Machine tab > Machine Simulation, the separate MachSim product
window, 39:30-41:30). The user's "from 20 min" covers stock setup, Verify and Machine Simulation; the Backplot use is at 3:45 / 23:10.

How ours was tried: offscreen, scratch config (copies of paths.conf / icons.pack), branch `video-c2Yh`. We do not have the video's part;
stand-ins: `tramming-rod.mcx-9` ops 1 + 2 (two roughing ops on a solid, our Verify / Backplot scenes' part) and `BRACKET4.mcx-9` with
the holder-crash contour of scene verify_holder_crash (holder driven into the stock). Scenes and outputs:
`<scratch>` (scenes.txt, run*/).

## Ranked: what matters for checking a program before it runs on the machine

Both simulators together, most important first (the user runs a LinuxCNC 4020 router: crashes into the vise / clamps and the holder
are what cost money).

| # | Feature | Video | Mastercam 2017 (video) | Ours | Status |
|---|---|---|---|---|---|
| 1 | **Holder / shank in the stock** shown red, Collision Report rows "95723 - 95939 Holder - In-Progress-Stock" | 35:15 | the 1/8 ball's shrink-fit holder rubs the cavity wall: red faces, three report rows | Verify: the same check, colour and rows (formats/simulator.md 12): scene vid_holder_crash reports "Holder - In-Progress-Stock" ranges | same (ModuleWorks tolerances NOT DECODED) |
| 2 | **Fixtures in Verify**: Toolpaths manager "Backplot/Verify Options" > Fixtures tab (Fixtures on, Levels list with checks / Solids / File), then the vise shows in the Simulator (Visibility > Fixtures) | 36:40-37:10 | level 2000 ticked; the vise is drawn grey under the stock | **missing**: the toolbar button (33521, `OMUBVSOptions`) does nothing; the Fixtures box is live only for a lathe's chuck (simulator.md 14); a mill fixture is never drawn | MISSING - decoded in part (below), TODO |
| 3 | **Collision against the fixture**: Simulator File > Options > General > Collision Checking "Check against fixture" / "Check against workpiece" (both off by default) | 37:20 | shown, left off ("for calculation purposes") | missing: the Options window is greyed (options.baml decodable, not ported); no fixture to check | MISSING |
| 4 | **Start Verify from a stock model** (Backplot/Verify Options > Stock: Stock Setup / Box / Cylinder / Solid / File / **Stock model**) so a rest op can be verified alone | 31:45-32:10 | "after roughing" picked: Verify starts with op 1's result, op 3's link moves only cut cusps | missing: Verify always takes the active machine group's Stock Setup (simulator.md 11); our "View Stock Model" (stock_model.md 8) shows a stock model op alone but cannot seed a Verify run | MISSING - TODO |
| 5 | Stop Conditions: Collision, Tool Change (+ Operation Change, Tool Inspection, X / Y / Z Change, Specify Values) | 37:30 | the split button's menu | all live except Tool Inspection and Specify Values (greyed) | same (2 greyed) |
| 6 | **Compare** (Verify tab > Analyze > Compare): target Workpiece, bands +-0.01 / 0.02 / 0.04, Refresh; corners show 0.04 left | 26:00, 32:55, 37:50 | colours on floors **and walls** (green walls, blue fillet line) | ported (simulator.md 8) but the distance is **vertical** (our engine's columns): walls are not measured as ModuleWorks does | differs (engine) |
| 7 | Stock from a drawn stock solid (Stock Setup > Solid), stock display off | 21:00-21:45 | the solid picked as stock | Verify cuts the solid's columns (simulator.md 11, scene st_verify_solid) | same |
| 8 | Move List: Toolpath Info Feed / Rapid / **Total Time** (36 min 21 s feed, 2.1 s rapid, 36 min 23 s total) | 23:45 | rapid moves carry Feed Rate 500 | Feed Time shown; Rapid Time / Total Time **blank** (the Simulator's rapid rate NOT DECODED; Backplot's Info tab also leaves rapid / total time out: backplot.md 13.6, machine offsets NOT DECODED) | MISSING (cycle time) |
| 9 | Workpiece visibility (the part, translucent) to see what is left | 23:50, 25:00 | Workpiece check box + Focus | ported (round 6, SIM-WP1): live when a workpiece was sent, three-state (simulator.md 8); Focus Workpiece not ported | box DONE |
| 10 | Tool Components visibility (Holder / Shank / Shoulder / Cutting Length) | 24:00 | popup with check items | greyed | MISSING |
| 11 | Initial Stock visibility | 24:00 | check box | greyed | MISSING |
| 12 | Backplot with the tool and holder (the default "hockey puck" holder in red; the custom holder later) | 3:45, 23:10 | classic Backplot: docked VCR bar, mini dialog, tool white, holder red | classic Backplot (bpdlg), tool + holder (display flag 8, default holder red idx 12): scene vid_bp_holder | same |
| 13 | Backplot Info: cycle time | (not shown) | - | feed time only (see 8) | (see 8) |
| 14 | Color Loop: cut colour per operation, and the **position bar coloured per operation** | 34:30 | yellow / blue / purple bar segments, the simulated part dark, the rest light | Color Loop was live; the position bar was a plain slider. **FIXED** here (below) | FIXED |
| 15 | Machine Simulation (Machine tab > Machine Simulation > Simulate): machine model (3AXGEN_VMC), Workpiece / Fixture / Stock choices, Axis Control, travel limits, collisions with the machine, Create Presentation | 39:30-41:30 | MachSim's own window (Mastercam 2017 has it: the separate Machine Simulation product, MachSim.DLL / mwmachsim*) | not present: the Simulator's "Simulation" mode is hidden as in Mastercam (IsCNCSimVisible), MachSim is ModuleWorks and not ported | MISSING (third-party engine) |
| 16 | Simulator Options dialog (General: moves before / after 10 / 10, collision tolerance 0.006, save STL tolerance 0.001, simulation engine 3 / 5-axis, interpolation step 0.04, Disable Adaptive Quality, Enable Auto Start; Graphics page) | 37:20 | File > Options | greyed (options.baml decodable, not ported; simulator.md 7) | MISSING |
| 17 | Record / Recording Options, Create Presentation (an .exe for people without Mastercam) | 34:45, 41:30 | mentioned | greyed | MISSING (not useful here) |
| 18 | Stock model op made from op 1, shown / hidden with T | 27:00-28:30 | an op "Stock model - after roughing", 25500 triangles | ours makes / edits the op and shows it with our engine (stock_model.md 8-9); rest consumers refused | differs (engine) |
| 19 | Move List grouped in categories "Move Info" / "Toolpath Info" / "Verbose" | 23:45 | PropertyGrid categories | flat table. **FIXED** here (bold category rows, mainwindow.baml twMoveInfo Category attributes) | FIXED |
| 20 | Rapid moves' Feed Rate in the Move List | 23:45 | "Rapid Linear Move", Feed Rate 500.000 | blank on rapids (the rate's source NOT DECODED, see 8) | MISSING |
| 21 | Tool page "Edit projection" (drag the holder along the tool against the part) | 14:00, 29:30 | right click on the tool page | not checked here (tool setup, not simulation) | not checked |

Not about the simulators but in the video: tool from an MSC catalogue as a custom bull mill (overall 4, flute 2.25, shoulder, shank),
custom holder segments (1.8 x 2, 1.97 x 1.13), Merge of a GrabCAD vise, Transform > Dynamic to put the vise on the part, Model Prep >
Change face colour.

## Fixed on branch video-c2Yh

- **The position bar** (Verify window, the row under the viewport). ubvs mainwindow.baml: a `GrayOutColorProgressBar` (ZIndex 1,
  BorderThickness 4,0,4,0) under the position `Slider` (ZIndex 2) in one grid cell. `MainWindowViewModel.UpdateOperationSlider`
  (ilspy ubvs/UBVS/MainWindowViewModel.cs l.5418-5486): one ColorInterval per operation with moves, Value = moves so far - 1, colour
  Scheme[0] / Scheme[i % n] / Scheme[max(toolColorIdx, 0) % n]; bar value = SimulationProgressValue = SimulatedPosition.OverallMoveNumber.
  `ColorProgressBar.OnValidateColorIntervalsProperty` / `UpdateBarValue` / `ShouldPlaceMarker` (ColorProgressBar.cs): segments as wide as
  their moves, grey 0.5 frame, simulated part in the colour, a 2 px black marker, the rest in the colour with v x 1.2 (max 1), s x 0.3
  (`ModuleWorks.Util.ColorConversion` RGBtoHSV / HSVtoRGB, mwmanagedutil.dll, ilspy `~/mastercam-re/dotnet/mwmanagedutil/ColorConversion.cs`).
  GrayOutPosition is set only by Restrict Drawing (greyed here), so it stays null. Code: `viewer/core_ui/cui_verify.c` vf_bar /
  vf_bar_light, `viewer-qt/src/simwin.cpp` SimColorBar; script step `vfbar`. Ours: the moves are our steps (as the Move ID).
  Yellow #FFFF00 gives the light #FFFFB2, as the video's bar (23:45 before the run, 25:00 after).

- **Move List categories.** mainwindow.baml `twMoveInfo` PropertyGrid: Category "Move Info" on Move ID .. Tool Tip Position, "Toolpath
  Info" on Feed Length .. Total Time, "Verbose" on Coolant .. Spindle Speed (labels MainWindowXaml.resx
  MoveListToolWindow{MoveInfo,ToolpathInfo,Verbose}PropertyGridPropertyItem_Category). Ours: a bold spanning row before each group
  (Actipro's category look / expander NOT DECODED). `simdump` leaves the category rows out (the sim_* goldens are unchanged); step
  `simcats` lists them (scene sim_posbar).

## Round 6 (branch video-c2Yh-f, 2026-12-19): SIM-WP1 the Workpiece

- **Decoded:** Verify gets its workpiece at the session's start from machsim's session handler -> mwMachsimObjectBVNet slot 122
  (FUN_1801efb40): every visible, unblanked surface, solid (no Boolean tool) and mesh, minus the Backplot/Verify Options fixtures (by level
  or id), meshed at the workpiece tolerance and sent through the listener's AddWorkpiece (mwubvsproxy slot 31, token 0x60003cf). Details
  in simulator.md 8 "The Workpiece".
- **Ported (row 9):** the Workpiece box is live when a workpiece was sent (three-state, #BFBFBF, alpha 0.5 translucent, off by default);
  the Compare "Workpiece" target is that mesh. Not done: turning sessions; solids keep the display's facets (Parasolid, as the fixtures).
- Screenshots: sbs/r6_workpiece_on.png (stock off, workpiece on), sbs/r6_workpiece_trans.png (translucent) - scratch. New scenes
  sim_workpiece, sim_workpiece_fix (a fixture level takes the solid out: no workpiece, box greyed). Decompiles:
  ~/mastercam-re/work/sim_decomp/ubvsopt/round6/.
- Checks: postreg 0/16; op 2/1204, solid 2/559 (baseline), chain 0/132, opdrag 0/224, verify_test / lathe_verify_test OK, sess_post 0/10,
  save_reopen 0/52; misc 17/212 blessed - 15 only move WorkpieceVisibility from greyed to live (IsWorkpieceSet: the part has a solid),
  sim_workpiece / sim_workpiece_fix are new.

## Round 5 (branch video-c2Yh-e, 2026-12-19): blanked solids, the Workpiece list

- **Blanked solids:** hidden in the main view too, as Mastercam's draw_ent (mastercam.dll 0x1803312e0, decomp/surfdraw/drawent.c l.52-54: the
  UnBlanking gate comes before the solid branch). Not drawn, highlighted or picked, and they no longer hide points behind them.
- **Workpiece (row 9):** the entity list is decoded (simulator.md 8): by default every unblanked surface, solid (no Boolean tool) and mesh,
  meshed as the fixtures. Which call sends it in a Verify session is still NOT DECODED, so the Workpiece box stays greyed.
- **Checks:** postreg 0/16; suites op 2/1204 and solid 2/559 (the baseline diffs), chain 0/132, misc 0/210, opdrag 0/202, verify_test and
  lathe_verify_test OK, sess_post 0/10, save_reopen 0/52. No golden changed: none of the 119 parts in local/test-parts has a blanked solid
  (MCAM_3D_DEBUG lists them). Screenshots sbs/r5_unblank_a.png (BRACKET4 shaded) and r5_unblank_b.png (the same during UnBlank: the
  solid, not blanked, is hidden as Mastercam shows only the blanked entities then) - scratch. Decompiles: ~/mastercam-re/work/sim_decomp/
  ubvsopt/round5/ms_wp*.c.

## Round 4 (branch video-c2Yh-d, 2026-12-19): SIM-VIS1, SIM-MESH1

- **SIM-VIS1:** Tool, Stock and Initial Stock cycle on / translucent / off as Fixtures, each at its own alpha (MillingToolAlpha / LatheToolAlpha,
  StockAlpha, InitialStockAlpha 0.5); the Initial Stock box is live (the stock before cutting, Goldenrod). Workpiece is three-state but stays greyed
  (no workpiece is passed). Screenshots: sbs/r4_shot_vis_trans.png, r4_shot_vis_init.png, r4_shot_vis_lathe.png (scratch).
- **SIM-MESH1:** the fixture mesher is decoded (simulator.md 15.4). Surfaces are now faceted at the workpiece tolerance by our make_surf_polygons
  port, meshes use their own triangles as Mastercam; solids go through Parasolid in Mastercam (not portable) and keep the display's facets - the
  amber note now names only those (and any surface kind whose facetting is not ported). Blanked solids are skipped.

## Round 3 (branch video-c2Yh-c, 2026-12-19): the user's answers SIM-FIX2, SIM-TIME2, SIM-SM1, SIM-FIX3

Decode in formats/simulator.md 15.3, 15.4, 15.6.
- **SIM-FIX2:** the save writes no FixtureEnt and keeps the part's own ones as read (`mcam_saveops.c FIX_WRITE 0`); reading and the session
  fixtures stay; the save's message says the fixtures were not written. Waiting for a part saved by Mastercam with fixtures.
- **SIM-FIX3:** the "undecoded call" is the machsim listener: the fixture spec goes to the project settings and FUN_180832d30 picks the
  entities - mask 0x110100, not blanked, level in the list, no Boolean tool solid. Ours now follows that choice; only the tessellation is ours
  (the display's facets; Mastercam's at the workpiece tolerance is NOT DECODED): the Verify note and the level list's tool tip say so.
- **Fixture drawing:** not "half-transparent by default". RenderableMesh.Draw uses FixtureVisAlpha only for CV_TRANSPARENT; the shipped default
  is CV_SHOW, i.e. opaque. The ribbon's Fixtures box is three-state (on / translucent / off); ours now is too, translucent at 0.5.
  Screenshots: sbs/r3_shot_fix_opaque.png, sbs/r3_shot_fix_trans.png (scratch).
- **Cylinder facets:** machsim FUN_1803bcf30 at the STL mesh tolerance: n = max(10, (int)(2 pi / (2 acos(1 - tol / R))) * 5), at most
  (int)(2 pi R / tol) and 360. Replaces the 64 sides.
- **SIM-TIME2:** GetFeedRate = the move's mwCNCMove +0x30; a rapid carries RapidFeedrate(op) (mcverify +0x860 -> sim object +0x58); Rapid Time
  = rapid length / that feed, Total Time = feed + rapid time. The rapid move's Feed Rate row shows it (12 500 mm/min on the test parts).
- **SIM-SM1:** unchanged (the amber note stays).

## Round 2 (branch video-c2Yh-b): the user's answers SIM-OPT1, SIM-FIX1, SIM-TRAV1, SIM-TIME1

The whole decode is in formats/simulator.md 15. (The earlier note here gave the stock shapes as "1 box, 2 solid ..": wrong - verifyVars
+0x10c / session +0x47c are 0 box, 1 cylinder, 2 solid, 3 file, 4 stock model; and source 2 is the dialog's min / max, not the scanned
extents.)

- **Backplot/Verify Options ported** (rows 2 and 4): toolbar 800 button 33521 opens dialog 10455 with the Stock and Fixtures pages from their
  templates, every control's enable rule (FUN_180a1f750 / FUN_180a205c0 / FUN_180a21fe0), the init (FUN_180a20b10, the tolerance clamps), the
  buttons (Scan toolpath(s), Use Stock Setup values, Pick stock corners, the solid pick, Browse), the OKs (FUN_180a21460, FUN_180a22700).
  The values go to verify.conf in our config folder (the BPT2-1 precedent: the registry value names). Verify starts from them when they were
  saved for this part (FUN_18002de40): box, cylinder, solid, STL file, stock model. The stock model's result is ours (our engine cuts its
  source operations from its initial stock); the margins are not applied (FUN_180031bc0 overwrites them: NOT DECODED).
- **Fixtures** (row 2): FixtureEnt read from and written to the .mcam (ASSOC 0x29; FixtureEnt::Serialize), the page's levels list / solid selection /
  file, and drawn in the Simulator in FixtureColor #808080 while Fixtures is on. No Mastercam part with a FixtureEnt was available: the record is
  checked against Serialize only.
- **Check against fixture** (row 3, SIM-FIX1): decoded up to ModuleWorks' McamCollisionChecker (native, NOT DECODED) - not ported, no check of ours.
- **Travel limits** (row 15, SIM-TRAV1): nothing done.
- **Cycle time** (rows 8, 13, 20, SIM-TIME1): Backplot's Info shows Rapid and Total time from the machine's axis MaxFeedrate (LinAxComp UParams
  +0x1a0 / +0x1a8), machine Type and the control's nc_path_linear_ctrl; avg_tool_change is a BSS double nothing writes (0). The Simulator's
  Rapid / Total Time stay blank: EnrichedMove::GetFeedRate is native mwsimstreammanager code, NOT DECODED.

## Round 1 questions (answered 2026-12-18: SIM-OPT1, SIM-FIX1, SIM-TRAV1, SIM-TIME1 in formats/user_decisions.md)

- **Q1 Backplot/Verify Options + fixtures.** Port the dialog (Stock + Fixtures tabs) and the stored FixtureEnt, draw the fixture in the
  Simulator, and verify from a chosen stock (Box / Cylinder / Solid / File / Stock model)? Options: (a) all of it, decoding the pages'
  handlers first; (b) Stock tab only (stock model / box / solid / file as Verify's start), fixtures later; (c) leave it.
- **Q2 Collision against the fixture.** ModuleWorks' check is not decoded. Options: (a) ours: test the tool / holder against the fixture
  solids with our column engine and report "Holder - Fixture" rows, labelled ours (a deviation that needs approval); (b) only draw the
  fixture, no check (as Mastercam with "Check against fixture" off, its default); (c) nothing.
- **Q3 Machine travel limits** (the Machine Simulation part, 40:40): MachSim is third-party. Options: (a) ours: a check of the moves'
  min / max against the machine definition's axis limits, labelled ours; (b) leave it.
- **Q4 Cycle time.** Rapid / Total Time stay blank in Verify and Backplot until the rapid rate's source is decoded. Options: (a) decode
  the machine definition offsets for RapidMoveTime (backplot.md 13.6) and use them in both; (b) leave it.

## Checks (branch video-c2Yh)
- postreg 0/16.
- Suites (NOBUILD, ONLY op misc chain solid opdrag verify_test lathe_verify_test sess_post_test save_reopen_test): op 2/1204
  (area_tool_recalc, baseline), solid 2/559 (ex_save / ex_save_edit, baseline), chain 0/132, misc 0/197, opdrag 0 failed, verify_test OK,
  lathe_verify_test OK, sess_post 0/10, save_reopen 0/52. After the Move List categories (rebuilt): misc 0/197 again.
- New scene `sim_posbar` (misc_scenes.txt, golden blessed: new scene): the bar's intervals at the start, mid-run, the end, with Color
  Loop (op 2 Blue #0000FF / light #B2B2FF) and by tool number (both ops T2: one colour), and the category rows.
- Side by side (video frame | ours): `<scratch>` -
  verify_window_bar, holder_collision, backplot_holder, compare_vs_ours, bpverify_options_stock, bpverify_options_fixtures,
  machine_sim_vs_ours.
