# UI fuzzing (ours, tests only)

The app's own UI fuzzer (`viewer-qt/src/uifuzz.cpp`, enabled by `MCAMUI_FUZZ=SEED` or `MCAMUI_FUZZ_REPLAY=LOG`) drives the
Qt app with a seeded random sequence of user input and logs every step before it runs, so a crash, sanitizer report or hang
replays exactly. Nothing of Mastercam's behaviour is involved; a fix for a finding may not change behaviour against Mastercam
(where the right behaviour is not decoded the fix only makes the path safe: refuse / no-op, noted in the table).

## How it works

- One step per timer tick (25 ms); each step runs from its own single-shot timer, so steps also run inside modal loops
  (QDialog::exec, QMenu::exec, file dialogs, drags) as a user's input would.
- Input goes through QtGui's platform entry points (`qt_handleMouseEvent` / `qt_handleKeyEvent`, the ones QTest uses):
  modality, popups closing on an outside click, focus, shortcuts and double clicks (virtual timestamps: 1 s between steps,
  20 ms inside a double click) are Qt's own.
- A step is chosen by kind: a ribbon / menu command whose button or menu entry is shown (`act`), a click on a place of a
  window (a kind first - tree / table / list rows, the graphics view, buttons, tabs, inputs, menu items - then one place of
  it; left / right / middle, sometimes Ctrl / Shift / Alt, 18 % double clicks, tree expand arrows, drags between two rows of
  one view), a click on an entity of the part (`viewent`), keys (Esc, Enter, Delete, Ctrl+Z / Y, F keys, Alt keys, letters),
  typed text (numbers, junk), a wait, `open` another part copy, `new`. With a popup or modal window up, the input goes there
  only (popups: also clicks outside); a file dialog is answered with a part copy (Open), a file in the run's out/ (Save) or
  Cancel.
- A computation's progress window (an op's OK, a solid's rebuild, a solid's OpenCASCADE translation: g_regen_busy, input to that
  window alone) gets a step now and then while it is up (about one a second: its Cancel / other buttons, Esc, a wait), logged as
  `busy` + the step and replayed while such a window is up; the other steps wait until the computation ends.
- MCAMUI_FUZZ_FOCUS=opdlg / toolmgr (ui_fuzz.sh FOCUS=..., ui_fuzz.py --focus): whenever no other window is modal, 65 % of the steps go
  to the focus window when it is up (70 % clicks on its pages / controls / buttons, typed values, keys, waits) or open it: opdlg - an
  op's Parameters row in the Toolpaths Manager (an op row's arrow first expands it), toolmgr - the Tool Manager command.
- MCAMUI_FUZZ_FOCUS=toolpaths: making toolpaths. With no tool window up: a new op from an enabled gallery item of the active
  machine's tabs (`gal` step, MainWindow::fuzzGallery: 2D / 3D / drill on a mill part, the Turning / Milling galleries on a lathe part),
  the Toolpaths Manager's toolbar (Regenerate, Backplot, Post selected, Select all, Simulate, Lock, Toggle; Verify one time in ten), an
  op's Parameters row (the op dialog then gets the opdlg steps, OK / Cancel more often: 30 %), a click / right-click on a manager row.
  With a tool window (FloatDlg: Chaining, Drill Point Manager, Backplot ...) or a chaining up (cam_mode / ms_phase): entity picks, its
  controls (its OK half the time), Enter, Esc; after 40 steps there without getting on, Esc / its Cancel a quarter of the time. Post
  and save outputs go to the run's out/ (the sandbox).
- A message box / question shown by a computation (gen_end's "... was not generated", latheaskdlg) while g_regen_busy is still set
  takes ordinary steps (F15), as a user answers it; only a progress window gets the `busy` steps.
- MCAMUI_FUZZ_RSS=MB (ui_fuzz.py --env): the watchdog also stops the app when its resident size goes past MB (outcome MEMORY,
  with the UI thread's backtrace) - a plain-build stand-in for ASan's hard RSS limit when minimising a memory blow-up.
- MCAMUI_FUZZ_EXIT=N (ui_fuzz.py --exit N, ui_fuzz.sh EXIT=N; fuzz-ui4): from step N on the program may be ended - a `close` step
  (0.6 % of the steps outside a modal window: QWindow::close, the platform's close event = the window manager's X / Alt+F4, which Qt
  refuses while a modal window blocks the main one) and the Exit / Close window commands (ribbon, backstage, the ribbon's own close
  button). MainWindow::closeEvent then asks the unsaved-changes question (mccore save_on_exit text) when the part has changes; the
  fuzzer's next steps answer it (Yes -> the Save As dialog, answered with a file in out/ or Cancel; No). The run ends "quit" when the
  program ends (its whole shutdown ran: a crash or sanitizer report in it is a finding). Without the switch the main window's close is
  refused (logged) and those commands are left out, as before; with it the other seeds' sequences are unchanged before step N.
- Hangs: a watchdog thread; no timer tick for MCAMUI_FUZZ_HANG seconds (90, ASan 240) or a toolpath computation running
  longer than MCAMUI_FUZZ_BUSY (300 / 600) logs `HANG` and sends SIGABRT to the UI thread (backtrace of where it hangs).
- Plain builds print a backtrace on a fatal signal (`CRASH signal N`), symbolised by the runner with addr2line; ASan / UBSan
  builds print their own reports.
- Log: `N<TAB>KIND<TAB>FIELDS<TAB># what it hit`. Widgets are found again by window (class | object name | title) and the
  path of class | object name | index below it; rows by their texts (then their indexes), tabs / menu items by text.

## Running

    tools/tests/ui_fuzz.sh OUT [SEEDS] [STEPS]          # plain build; PARTS="...", JOBS=2
    ASAN=1 tools/tests/ui_fuzz.sh OUT 1-10 600           # viewer-qt/build-asan (built under the build lock if missing)
    tools/tests/ui_fuzz.py replay   --part P --log RUN/steps.log --out DIR [--asan --app viewer-qt/build-asan/apprenticecam] [--gdb]
    tools/tests/ui_fuzz.py minimize --part P --log RUN/steps.log --out DIR [--extra OTHER_PARTS]
    FOCUS=opdlg tools/tests/ui_fuzz.sh OUT 1-4 600        # most steps in the op dialogs (toolmgr: the Tool Manager; toolpaths: making toolpaths)
    tools/tests/ui_fuzz.py replay ... --env K=V           # a switch of the app for the replay (e.g. MCAM_SURF_NOCAP=1: F9's crash, XTOCC_TIME_LIMIT=30)
    EXIT=200 tools/tests/ui_fuzz.sh OUT 301 800          # the main window's close / Exit fuzzed from step 200 on (runs end "quit")
    tools/tests/ui_fuzz_regress.sh OUT                   # the minimised cases (tools/tests/ui_fuzz_cases/*.steps) must end "ok"
                                                         # (also in the full regression: regress_par.sh suite ui_fuzz_regress; an
                                                         # "asan: 1" case runs on the plain build when there is no ASan build;
                                                         # "# expect: quit" for a case that ends the program, "# stderr: TEXT"
                                                         # lines: the app's stderr must hold each - a message the case checks)

Every run is sandboxed with bwrap: the whole file system read-only except the run's own folder (copies of paths.conf and
the parts, a link to a copy of icons.pack, out/, TMPDIR, XDG dirs), offscreen, no DISPLAY; plain runs under ulimit -v 6 GB,
ASan runs in a systemd user scope (MemoryMax) with hard_rss_limit_mb. OUT/results.tsv: part, seed, steps run, outcome
(ok / quit / CRASH / ASAN / UBSAN / HANG / TIMEOUT), signature, time, run folder.

## Runs

| campaign | build | parts | seeds | steps | result |
|---|---|---|---|---|---|
| c1 (2026-12-21) | plain, first fuzzer | BRACKET4, A001, PCR-ECCENTRIC, PCR-FEED-CRANK, mill.mcam_8, lathe.mcam_8 | 1-6 | 300 | 36 runs: 20 ok, 16 quit (the main window's Close button: refused since), no crash |
| a1 | ASan + UBSan | BRACKET4, PCR-ECCENTRIC, lathe.mcam_8, A001 | 1-4 | 500 | 16 runs: F1 x3, F2 x1, rest ok |
| a2 | ASan + UBSan | PCR-RACK-56-9MM.mcamui, tien.mcam, router.mcam_8, buckle-v12 | 11-14 | 600 | 16 runs: F3, F4, F1 x2, F2 x3, rest ok |
| p1 | plain | BRACKET4, PCR-RACK-56-9MM.mcamui, tien.mcam, PCR-FEED-CRANK, millturn.mcam_8, NAKTO-BRAKE-BRACKET | 21-26 | 1000 | 36 runs: F5 x5, rest ok |
| p2 | plain | lathe-geometry ANALYZE / BREAK, wire / solidslayouttemplate / mill.mcam_8 (+ a 2018 part, refused at startup: see below) | 31-33 | 800 | 15 runs ok |
| a3 | ASan + UBSan, F1-F5 fixed | BRACKET4, tien, PCR-RACK-56-9MM.mcamui, lathe.mcam_8, NAKTO-BRAKE-BRACKET, lathe-geometry ANALYZE | 41-44 | 800 | 24 runs: F6 x1, rest ok |
| p3 | plain, F1-F5 fixed | thread-test, tramming-rod, buckle-v12, lathe-geometry CHAMFER / LEVELS / CUSTOM TOOL PART, PCR-ECCENTRIC, router.mcam_8 | 51-54 | 1000 | 32 runs: F7 x1, rest ok |
| a4 | ASan + UBSan, F1-F5 fixed | PCR-BASE-PLATE, PCR-FEED-BLADE, buckle-v9, lathe-geometry FILLET / CHAIN, millturn.mcam_8 | 61-63 | 800 | 18 runs ok |
| p4 | plain, F1-F5 fixed | A001, PCR-GRADER-END-HEAD, buckle-v10, lathe-geometry JOIN / CREATE_Relief_Groove, cview.mcam_8, PCR-RACK-96-10MM-SOLID-ENGRAVED | 71-74 | 1200 | 28 runs: F7 x2 (A001 72; Relief_Groove 74, minimised to 15 steps, ok with the F7 fix), rest ok |
| a5 | ASan + UBSan, F1-F7 fixed | BRACKET4, tien, tramming-rod, PCR-FEED-CRANK, mill.mcam_8, lathe-geometry CREATE_Relief_Groove | 81-84 | 1000 | 24 runs: 23 ok, 1 HANG (F8, mill.mcam_8 seed 84) |
| p5 | plain, F1-F7 fixed | lathe-with-toolpaths TUTORIAL #1 TURNING TOOLPATHS, lathe-geometry MIRROR / OFFSET / TRIM / PLUNGE-TURN, bracket4-dashed | 91-93 | 1000 | 18 runs: F9 x1 (PLUNGE-TURN 92), rest ok |
| p6 (fuzz-ui2) | plain, F1-F7 fixed + F8 / F9 first cut | all 35 part copies (mine/*, pcr-sorter/*, regen-bug/*.mcamui, mastercam-samples/*; the 2018+ ones left out) | 101 | 700 | 35 runs: 31 ok, F10 x1 (bracket4-dashed), F9 as a HANG x1 (cview: 100 s of meshing), F11 x2 (6mm-hole, 6mm-hole2); seed 102 void (the binary relinked under it) |
| p7 | plain, F8-F11 fixed | the same 37 copies | 102-103 | 700 | 74 runs ok |
| a6 | ASan + UBSan | A001, BRACKET4, buckle-v12, NAKTO, thread-test, PCR-FEED-*, PCR-ECCENTRIC, mastercam-samples/* | 111 | 600 | 15 runs: 14 ok, F12 x1 (PCR-ECCENTRIC) |
| a7 | ASan + UBSan, F8-F12 fixed | A001, bracket4-dashed, buckle-v9, tramming-rod, test-cube, PCR-ECCENTRIC / GRADER-END-TAIL / RACK-56.mcamui, 6mm-hole, lathe / cview / router / wire / solidslayouttemplate | 131 | 700 | 14 runs: 13 ok, F14 x1 (RACK-56: the 6 GB RSS limit) |
| o1 | plain, FOCUS=opdlg (first cut: the dialog got few steps) | pcr-sorter/*.mcam, lathe / millturn / router.mcam_8, tien | 121 | 500 | 13 runs ok |
| o2 | plain, FOCUS=opdlg | PCR-DECK-PLATE, PCR-FEED-CRANK, millturn, router, tien, lathe | 122-123 | 600 | 12 runs: 11 ok, F13 x1 (PCR-DECK-PLATE 123) |
| t1 | plain, FOCUS=toolmgr | PCR-DECK-PLATE, millturn, tien, BRACKET4 | 141-142 | 500 | 8 runs ok (44-205 steps each in the Tool Manager) |
| tp1 (fuzz-ui3) | plain, F1-F14 fixed + FUZZ-LOAD, FOCUS=toolpaths (first cut) | all 40 part copies (mine/*, pcr-sorter/*, regen-bug/*.mcamui, mastercam-samples/*, lathe-with-toolpaths/*) | 201 | 600 | 40 runs: 38 ok, F15 x2 as a HANG (both millturn copies; a fuzzer limit) |
| p8 | plain, same | all 40 part copies (mine/*, pcr-sorter/*, regen-bug/*.mcamui, mastercam-samples/*, lathe-with-toolpaths/*) | 221 | 700 | 40 runs ok |
| p9 | plain, same | all 40 part copies (mine/*, pcr-sorter/*, regen-bug/*.mcamui, mastercam-samples/*, lathe-with-toolpaths/*) | 222 | 900 | 40 runs: 39 ok, F16 x1 (TUTORIAL #1 TURNING TOOLPATHS, step 700) |
| tp2 | plain, F15 / F16 fixed, FOCUS=toolpaths | all 40 part copies (mine/*, pcr-sorter/*, regen-bug/*.mcamui, mastercam-samples/*, lathe-with-toolpaths/*) | 202 | 700 | 40 runs ok |
| ta1 | ASan + UBSan, F15 / F16 fixed, FOCUS=toolpaths | all 40 part copies (mine/*, pcr-sorter/*, regen-bug/*.mcamui, mastercam-samples/*, lathe-with-toolpaths/*) | 211 | 500 | 40 runs ok (2 re-run after the run folder name fix: EXIT139 from a space / '#' in ASAN_OPTIONS log_path) |
| a8 | ASan + UBSan, same | all 40 part copies (mine/*, pcr-sorter/*, regen-bug/*.mcamui, mastercam-samples/*, lathe-with-toolpaths/*) | 231 | 800 | 40 runs ok |
| ta2 | ASan + UBSan, same, FOCUS=toolpaths | all 40 part copies (mine/*, pcr-sorter/*, regen-bug/*.mcamui, mastercam-samples/*, lathe-with-toolpaths/*) | 212 | 700 | 40 runs: 30 ok, F17 x10 (UBSan memcpy NULL: cui_ops 827 x6, 1930 x2, 1339 x1, lathe_rapid 1816 x1) |
| tp3 | plain, same, FOCUS=toolpaths | all 40 part copies (mine/*, pcr-sorter/*, regen-bug/*.mcamui, mastercam-samples/*, lathe-with-toolpaths/*) | 203-204 | 900 | 80 runs ok |
| a9 | ASan + UBSan, F15 / F16 fixed (before F17) | all 40 part copies (mine/*, pcr-sorter/*, regen-bug/*.mcamui, mastercam-samples/*, lathe-with-toolpaths/*) | 232 | 1000 | 40 runs: 38 ok, F17 x2 (cui_ops 1339, the RACK .mcamui copies) |
| ta3 | ASan + UBSan, F15-F17 fixed, FOCUS=toolpaths | all 40 part copies (mine/*, pcr-sorter/*, regen-bug/*.mcamui, mastercam-samples/*, lathe-with-toolpaths/*) | 213 | 700 | 40 runs: 37 ok, F18 x2 (both lathe.mcam_8 copies, step 332), F19 x1 (tramming-rod, step 277) |
| p10 | plain, F15-F17 fixed | all 40 part copies (mine/*, pcr-sorter/*, regen-bug/*.mcamui, mastercam-samples/*, lathe-with-toolpaths/*) | 223 | 1200 | 40 runs ok |
| ta4 | ASan + UBSan, F15-F18 fixed, FOCUS=toolpaths | all 40 part copies (mine/*, pcr-sorter/*, regen-bug/*.mcamui, mastercam-samples/*, lathe-with-toolpaths/*) | 214 | 800 | 40 runs: 39 ok, F19 x1 (thread-test, step 665; ok after the F19 fix) |
| tp4 | plain, F15-F17 fixed, FOCUS=toolpaths | all 40 part copies (mine/*, pcr-sorter/*, regen-bug/*.mcamui, mastercam-samples/*, lathe-with-toolpaths/*) (stopped after 21) | 205 | 1000 | 21 runs: 20 ok, F19 x1 (cview.mcam_8, step 265; ok after the F19 fix) |
| tp4 (rest, fuzz-ui4) | plain, F19 decoded, FOCUS=toolpaths | the 19 parts tp4 did not run (mine/buckle-v7 .. regen-bug/6mm-hole) | 205 | 1000 | 19 runs ok (tp4 complete: 40 runs, F19 x1) |
| e1 | plain, F18 / F19 decoded, MCAMUI_FUZZ_EXIT=200 | all 40 part copies (mine/*, pcr-sorter/*, regen-bug/*.mcamui, mastercam-samples/*, lathe-with-toolpaths/*) | 301 | 800 | 40 runs: 39 quit, 1 ok; the unsaved-changes question answered after a close in 10 runs, the Save As dialog in 7 |
| p11 | plain, same | all 40 part copies (mine/*, pcr-sorter/*, regen-bug/*.mcamui, mastercam-samples/*, lathe-with-toolpaths/*) | 224 | 1000 | 40 runs ok |
| e2 | plain, same, FOCUS=toolpaths, EXIT=300 | all 40 part copies (mine/*, pcr-sorter/*, regen-bug/*.mcamui, mastercam-samples/*, lathe-with-toolpaths/*) | 302 | 900 | 40 runs: 26 quit, 14 ok; the question in 13 runs, Save As in 4 |
| a10 | ASan + UBSan, same | all 40 part copies (mine/*, pcr-sorter/*, regen-bug/*.mcamui, mastercam-samples/*, lathe-with-toolpaths/*) | 233 | 700 | 40 runs ok |
| ae1 | ASan + UBSan, same, EXIT=250 (the shutdown under ASan) | all 40 part copies (mine/*, pcr-sorter/*, regen-bug/*.mcamui, mastercam-samples/*, lathe-with-toolpaths/*) | 303 | 700 | 40 runs: 38 quit, 2 ok; the question in 3 runs, Save As in 1 |
| ta5 | ASan + UBSan, same, FOCUS=toolpaths | all 40 part copies (mine/*, pcr-sorter/*, regen-bug/*.mcamui, mastercam-samples/*, lathe-with-toolpaths/*) | 215 | 700 | 40 runs ok |
| a11 | ASan + UBSan, same | all 40 part copies (mine/*, pcr-sorter/*, regen-bug/*.mcamui, mastercam-samples/*, lathe-with-toolpaths/*) | 234 | 900 | 40 runs ok |
| p12 | plain, fuzz-ui5 8f8255eb (the INLINE table from the scratch config: --ft-inline) | 120 part copies (+ mill-downloaded, lathe-geometry 2017/X9; 22 newer than 2017 skipped) | 241 | 700 | 35 runs ok - stopped at session end (no crash, no hang) |
| a12 | ASan + UBSan, same | same | 235 | 600 | 36 runs ok - stopped at session end (no sanitizer report) |

In all (the table): 434 + 541 + 299 = 1274 runs, about 330000 + 440000 + 206700 steps; 19 findings, F1-F19 fixed (F15 in the fuzzer; F16-F19 on fuzz-ui3, F18 / F19 decoded on fuzz-ui4). fuzz-ui4's runs (the close / Exit paths included) found nothing new.

Seen and left alone: UBSan "misaligned address ... NCollection_TListNode / handle" inside OpenCASCADE's BRepMesh (its
NCollection_IncAllocator hands out 4-byte aligned blocks; vendor headers, every BRepMesh run, harmless on x86-64).

FUZZ-LOAD (the user's answer 2b, ours): the open's "Building solids" step (scene.c mesh_solids, LOAD-1b: the part solids' XT ->
OpenCASCADE display translation) has a Cancel in the open's progress window now (mcam_load.h load_step_c; the window's other steps
keep no Cancel, as LOAD-1 decided). Cancel = ocs_abort_set(1): the translations still running or to come in that step stop at their
next check and fail with "cancelled" - the path of a solid the translator refuses (mesh_xt_occt 0): that solid is shown by xt_mesh
(planes / cylinders, the rest of its faces missing, as without OpenCASCADE), its mesh is not cached (display_keep), so a later use
(Model Prep, a Solids edit, the next mesh_solids) translates it again. mill.mcam_8: 120 s at the open (XTOCC_TIME_LIMIT) -> 0.3 s
after the Cancel. Tests: MCAMUI_LOAD_TEST=cancel (Cancel at the step's 3rd tick), case t02_open_solids_cancel (Esc as a busy step).
The fuzzer's busy steps reach that window too.

Not covered yet / open: the op dialogs are modal, so New / Open cannot run under them. (Closing the main window and Exit: fuzzed since
fuzz-ui4, MCAMUI_FUZZ_EXIT.) Toolpath chaining for a new op (cam_mode / ms_phase) is now ended by geo_part_closing -> cui_chain.c
chain_part_closing on New / Open / Close (ours, NOT DECODED: Mastercam's own close path for it is not decoded): the op being made
is dropped quietly - not chain_cancel / ms_escape, which would ask the 3D op's keep question or reopen the op dialog over the new
part (t01_chaining_after_new).

A part from a newer release than 2017 is refused with a message box while the app starts, before the fuzzer runs (EXIT143
after the runner's kill): ui_fuzz.py leaves such parts out of the run (and of the extra part copies), by the same header test as
the app (viewer/mcam_grp.h mcam_part_newer). Two parts of the same file name in different folders get run folders named with
their folder.

## Findings

| # | crash | steps (case) | backtrace frame | cause | fix commit | status |
|---|---|---|---|---|---|---|
| F1 | UBSan: int16 / int32 stores to odd offsets (0x165, 0x169, 0x1bd) of the Nesting CParam block | Transform > Geometry Nesting opened (f01_nest_misaligned, 1 step; lathe.mcam_8 seed 2, A001 seed 2/4, buckle-v12 13, ASan) | cui_nest_ini.inc:221 cp_duptool_mode, :265 params_copy | CPI / CPS / CPD cast `cp + offset` to aligned types; the DLL's block has odd offsets (harmless on x86, undefined behaviour) | 967de77d | fixed: the macros go through 1-byte-aligned may_alias types (same bytes) |
| F2 | UBSan: memcpy(dst, NULL, 0) | Post selected operations, then a typed answer (f02_post_lathe_part_now, 2 steps; BRACKET4 seed 3, router 14, buckle-v12 14, PCR-RACK-56 13) | cam2d.c:6368 cam_lathe_part_now (from cui_latheask.c lc_begin / lathe_clearance_post, post_ops_lcnc) | a part without lathe boundaries / ops: f->lbdry / f->ops NULL with count 0 | 8d5d9698 | fixed (cam2d.c is the posting agents' file: the two memcpy calls only guarded by their counts) |
| F3 | ASan heap-use-after-free READ 4 | Analyze Distance started (view menu), a first pick, File > New (No to saving), a click in the graphics (f03_analyze_after_new, 20 steps; tien.mcam seed 11) | cui_anmeas.c:362 an_kind <- an_closest <- an_compute <- an_pick <- MainWindow::viewClickIn; freed by mcam_free <- unload_file <- doc_close <- qc_new | the Analyze Distance / Position / Angle / Area command (an_cmd) survived the document: its first pick keeps `&F.ents[e]` | 945fa02b | fixed: cui_geo.c geo_part_closing (the hook that already ends the running wireframe command and the Analyze dialog on New / Open / Close) also calls an_end(); an_compute takes the picks' geometry from their entity numbers |
| F4 | ASan heap-use-after-free READ 8 | Wireframe > Curve Slice, a click into its number box, a key, then another command (Relief Groove) (f04_geopanel_rebuild_focus, 4 steps; tien.mcam seed 12) | geopanel.cpp:201 numRow's editingFinished lambda <- QLineEdit::focusOutEvent <- QScrollArea::takeWidget <- GeoPanel::rebuild; freed by GeoPanel::rebuild (delete items_) | rebuild deleted the panel's items, then took the old body out of the scroll area: that hides it, the box with the focus sends editingFinished and its handler reads its deleted item | 917a3ecc | fixed: the old body's signals are blocked before the items are deleted (retire.h's rule, applied before takeWidget); a value typed into the previous command's box is not applied (the order is NOT DECODED, safe no-op) |
| F5 | SIGSEGV (UBSan: member access within null pointer of type Solid) | One Distance Chamfer, an edge of the part solid, File > New (No), Enter (f05_chamfer_after_new, 5 steps; p1 seed 23 / 25 on 4 parts) | cui_pedit.c:833 pe_fl_apply_cb <- cui_fillet.c fl_preview / fl_accept <- MainWindow::syncFillet / eventFilter | the Solids commands survived the document: a part solid's edit keeps ex_pe_si, F.solids of the new part is empty | 945fa02b | fixed: geo_part_closing also cancels Fillet / Chamfer etc. (fl_cancel), Extrude (ex_cancel), Model Prep (mp_end) and a Surfaces command (srf_end), as it already ended the wireframe commands |
| F6 | ASan global-buffer-overflow WRITE 4 | Show Grid, Alt+F8 (Screen Grid), a spacing of 1 typed (f06_grid_dashes_overflow, 5 steps; lathe-geometry ANALYZE seed 43) | scene.c:1539 draw_scene (the dotted grid's outline and axis dashes) | 6 lines of up to 900 dashes (2 vertices each) into a static buffer of 8192 vertices; the loop only checked n < 8000 per line | 6a590ba3 | fixed: the buffer is drawn and reused when full (the same lines drawn) |
| F7 | SIGSEGV | a click on an op's Geometry row in the Toolpaths Manager (the Chain Manager opens), File > New (f07_chainmgr_after_new, 2 steps; tramming-rod seed 53, A001 seed 72) | cam2d.c:1162 cam_chain_polyline <- cui_chain.c:1788 chain_arrows <- ViewOverlay::paintEvent | the Chain Manager (a floating window here, not modal) stayed up over the new part: its chains' entity numbers index the new, shorter F.ents | c7dfafc3 | fixed: geo_part_closing calls cm_part_closing (new, cui_chainmgr.c): the dialog goes as a Cancel of the whole edit, nothing committed, the op dialog dropped as pp_cancel drops it (ours; what Mastercam does is NOT DECODED - its chain_edit loop is modal) |
| F8 | HANG (the UI thread busy > 90 s plain, > 240 s ASan) | Model Prep > Modify Feature, a click on the part solid of mastercam-samples/mill.mcam_8 (a5 seed 84, step 364; f08_modfeat_xt_cancel: 4 steps + a busy Esc, XTOCC_TIME_LIMIT=30) | xt_occt.cpp:579 foot <- refine <- icurve_build <- make_edge <- xtocc::build <- occt_solid.cpp ocs_from_xt <- cui_modelprep.c solid_brep / part_body / mp_click | the part solid's XT -> OpenCASCADE fit ran on the UI thread with its own time budget (XTOCC_TIME_LIMIT, 120 s): bounded, longer than the fuzzer's hang limit; one pick converts several bodies | (this branch) | fixed (FUZZ-F8): xtocc::build runs through run_hook = sld_slow_run (occt_solid.cpp xt_run_on_worker) on a worker on its own copies (the schema, the XT bytes; the result moved back and applied on the UI thread); after 250 ms a progress window with Cancel (the regen one: input held, g_regen_busy refuses commands, so no other OCCT call runs then); Cancel = ocs_abort -> xt_occt tick() throws -> Result.cancelled, not cached (sld_names.cpp xt_props, occt_mesh.cpp display_keep); the conversions after a cancel in the same UI event are refused at once (mainwindow.cpp g_slow_latch, cleared by the next event loop turn); off the UI thread (LOAD-1 workers), in a paint, scripted: in place as before. Every caller goes through xtocc::build, so all are covered (ocs_from_xt, occt_mesh display_build, sld_names xt_props, the XT checks) |
| F9 | SIGSEGV (plain, under the 6 GB address-space cap; also at 13 GB: 12 GB RSS) | Surfaces > Torus, a centre, radius 1000 (minor 10), Fast Point entries (p5 seed 92; f09_torus_huge_shading, 9 steps) | NCollection_IncAllocator::IBlock (OCCT) <- BRepMesh_CircleTool / BRepMesh_Delaun <- BRepMesh_IncrementalMesh <- occt_mesh.cpp mesh_surf <- mcsurf.c mcs_mesh <- scene.c mesh_surfs (main thread) <- cui_surf.c srf_prim_exec | confirmed: the torus (9810 across) at Mastercam's shading chord height 0.001 in needs about 44 million triangles; OCCT's IncAllocator does not check its malloc, so the out-of-memory is a SIGSEGV (no exception to catch). The same surface at 1000 x 0.5 (cview seed 101) meshed for 100 s on the UI thread (HANG) | (this branch) | fixed (FUZZ-F9, ours, display only): occt_mesh.cpp occt_display_deflection - a surface more than 2e5 chord heights across gets coarse trial meshes; the estimated count is capped at 500000 triangles and at what the mesher makes in 1 s at the trial's rate; the chord height is raised to fit; refused ("too large to shade") when even that needs more than half the memory left (MemAvailable / RLIMIT_AS). The geometry, its picks, toolpaths stay exact. MCAM_SURF_NOCAP=1 turns it off (shows the crash) |
| F10 | SIGSEGV (plain) | Solids > Sphere, a centre, a radius of 99999 typed (bracket4-dashed seed 101, 493 steps; f10_sphere_huge_shading, 3 steps) | NCollection_IncAllocator (OCCT) <- BRepMesh <- occt_solid.cpp:1737 ocs_mesh_faces <- solid25.c body_mesh_faces <- cui_feat.c bodies_show <- feats_apply_pushed <- cui_surf.c srf_prim_exec | F9 for a solid: a sphere 2e5 mm across meshed at the display tolerance 0.02 mm (solid25.c occ_defl) = ~50 million triangles | (this branch) | fixed as F9: ocs_mesh_faces / ocs_mesh and occt_cad.cpp mesh_of (the B-rep blobs' display) go through occt_display_deflection (shaded at 5.5 mm there) |
| F11 | EXIT137 (the runner's 1500 s kill; the app idle) | none: regen-bug/6mm-hole.mcamui, 6mm-hole2.mcamui at start-up (p6 seed 101) | - | the fuzzer's own: the part's open shows "Problem regenerating chain." / "Error reapplying operation." (the app's decoded message boxes, a solid op that fails to replay: the part's known regen bug) before the fuzzer starts, and nothing answered them | (this branch) | fixed in the fuzzer: UiFuzz::beforeOpen answers a message box shown before the fuzzer starts with its default button (stderr "uifuzz: the start-up message box ... answered"), the same in a replay (f11_startup_regen_box, 1 step) |
| F12 | UBSan: null pointer passed to memmem | (a6 seed 111 on PCR-ECCENTRIC, 600 steps; f12_analyze_solid_no_xt, 114 steps after 95 minimiser runs: Extrude / Cylinder / undo / redo, then Analyze of a solid) | xt_occt.cpp:171 parse <- occt_mesh.cpp occt_xt_body_type <- cui_analyze.c az_sfill | a solid with neither B-rep nor XT bytes (made here) analysed: parse(NULL, 0) | (this branch) | fixed: parse refuses empty data first (the same "no XT header" as before); Analyze shows what it showed before for such a solid |
| F13 | SIGSEGV | a double click in the Toolpaths Manager right of a row's item (o2 seed 123 on PCR-DECK-PLATE, step 416; reproduced on fuzz-ui3 by hand: f13_tpm_dblclick_beside_row, 1 step - the tree's one column, its header hidden, is narrower than the viewport, so a double click at 97 % of the viewport's width on a row's height has no item; the fuzzer's empty-space clicks get there only at some x) | managers.cpp:128 the itemDoubleClicked lambda (it->data, the disassembly: a load through `it` = NULL) <- QTreeView::mouseDoubleClickEvent | QTreeView emits doubleClicked for the index under the point even when it is invalid (a row at that height, no item at that x; QAbstractItemView's own handler refuses an invalid one, QTreeView's override does not); QTreeWidget passes itemFromIndex = NULL | (fuzz-ui2) | fixed: the itemDoubleClicked / itemClicked handlers return on a NULL item; a fuzz run prints "(F13: a double click with no item)" when the guard is reached (the case's check). The other QTreeWidget itemDoubleClicked handlers (mdefdlg.cpp md_props(-1), probegrid.cpp take(NULL), probedlg.cpp) were already safe |
| F14 | ASan hard RSS limit (6 GB; plain: 3.5 GB for a few seconds) | Rectangle, a huge size typed into its Fast Point entry (a7 seed 131 on PCR-RACK-56-9MM.mcamui; f14_rect_band_overlay, 42 steps, MCAMUI_FUZZ_RSS=1500) | cui_overlay.c ov_pt <- ov_seg_pat <- cui_geo.c geo_ov_extra (the rectangle rubber band, stipple 0x3333) <- build_overlay | the band's stipple walk makes 2 points per dash over the band's whole length in pixels (millions) | (this branch) | fixed (ours, nothing visible changes): ov_seg_pat dashes only the segment's part on the screen (2 px margin), the pattern position advanced over the rest, so the dashes on the screen are the same |
| F15 | HANG busy (the fuzzer's own) | FOCUS=toolpaths: Milling (Lathe) > 3D Scallop, a pick, Enter, OK (tp1 seed 201 on millturn.mcam_8 x2, step 111; f15_gen_end_message_busy, 4 steps + the answer) | mainwindow.cpp:1564 MainWindow::message (QMessageBox) <- cui_message <- cui_ops.c gen_end <- OpDialog::runJob <- MainWindow::runPendingGen | the computation's failure message ("Scallop was not generated: ... Shallow Area Detection ... NOT PORTED") is modal while g_regen_busy is still set (runJob clears it after gen_end; the input hold is off then, so a user answers it): the fuzzer only gave steps to a progress window while g_regen_busy, nothing answered the box | (this branch) | fixed in the fuzzer: a modal window that is not a progress window takes ordinary steps while g_regen_busy (UiFuzz tick); the app unchanged |
| F16 | SIGSEGV | File > New, Wireframe > Create Letters, its Font combo set to TrueType Font (p9 seed 222 on TUTORIAL #1 TURNING TOOLPATHS.mcam, step 700; f16_letters_truetype_rows, 4 steps) | geopanel.cpp:273 op_text (static_cast<QLineEdit *> of another row's widget) <- cui_wfmisc.c wm_let_panel <- GeoPanel::walk <- GeoPanel::edited | wm_let_panel adds the "TrueType: NOT PORTED" note row for font 15 during the walk that applies the combo: the items after it shift by one until the panel is rebuilt, and the walk's widget updates cast item k's widget to the kind of the op walked there | (this branch) | fixed (ours, UI glue): the panel's widget updates check the item's kind (geopanel.cpp itemIs; a shifted item is left until the rebuild); wm_let_panel bumps geo_panel_layout when the font goes to / from TrueType (the panel is rebuilt with the note row) |
| F17 | UBSan: null pointer passed as argument 2 (memcpy(dst, NULL, 0)) | ASan FOCUS=toolpaths ta2 seed 212: 10 runs - an op's Parameters row + Preview toolpath (cui_ops.c:827 gen_begin, x6; f17_preview_no_holes, 2 steps), the stored Lathe Rough's sheet OK + a Geometry row (cui_ops.c:1930 camop_clone <- cui_drillpm.c dpm_source, x2; f17_drillpm_clone_empty, 3 steps), cui_ops.c:1339 (open_op_params, PCR-RACK-56), a new Lathe Cutoff (lathe_rapid.c:1816 lathe_rapid_apply_view <- cam2d.c lathe_start_end_rapids, tien; f17_lathe_cutoff_rapids_empty, 6 steps) | (as named) | F2's kind: an op without holes / moves (NULL, count 0) copied with memcpy; harmless on x86, undefined behaviour | (this branch) | fixed: those copies only with a count (cui_ops.c l.450 open_params, 827, 1339, 1930-1931; lathe_rapid.c l.1816-1818 - the posting agents' file, the three memcpy calls only guarded) |
| F18 | SIGSEGV (ASan: SEGV, its report cut short by a nested fault) | FOCUS=toolpaths: Turning > Cutoff (it waits for its cut point), the stored Lathe Rough's Parameters row, an op dialog Cancel, then a click in the graphics (ta3 seed 213 on both lathe.mcam_8 copies, step 332; f18_cutoff_pick_over_stored_sheet, 12 steps) | cui_lstored.inc:131 ls_pick_row (memcpy from lf_rec = NULL) <- cui_lface.c pick_row <- sheet_open <- cui_lcutoff.inc lco_click <- MainWindow::viewClickIn | the pending cut point pick (lco_pick 1) survived the stored op's sheet opening (which stays hidden while lco_pick, mainwindow.cpp syncMisc); the later pick opened the new Cutoff's sheet over the stored one: sheet_open freed lf_rec, pick_row took the stored path (ls.on) | 3c21291f, decoded d38b13ef (fuzz-ui4) | fixed as Mastercam (fuzz-ui4, see "F18 decoded" below): a command during the pick ends it as its Esc (no op, no message) and then runs - the Parameters row (EditLatheOperation), a gallery item / new lathe op; Cutoff again beeps and the pick goes on; while a lathe sheet is up (modal) no ribbon command, op Parameters or gallery item starts. Cases f18b / f18c |
| F19 | SIGSEGV (ASan: SEGV in the zero page) | an Engrave's chaining (its OK keeps the chains for Last), File New / Open, a later chaining's Last (ta3 seed 213 tramming-rod.mcx-9 step 277, ta4 seed 214 thread-test.mcx-9 step 665, tp4 seed 205 cview.mcam_8 step 265; f19_last_chain_after_new, 12 steps) | cam2d.c:1162 cam_chain_polyline (f->ents[c->ent[0]]) <- cui_chain.c chain_arrows <- ViewOverlay::paintEvent | Last's chains (cui_chain.c last_chains) outlived the part whose entities they name; Last copied them into the new part's chaining | 844417b9, decoded 458688fa (fuzz-ui4) | fixed as Mastercam (fuzz-ui4, see "F19 decoded" below): Last = lastchn.tmp - emptied by init_db only (New, an importer's Open), kept by a 2017 part's Open and by a part's closing; Last reads it as FUN_1801e7be0: 4186 "There are no entities in the last chain" when empty, 4183 "The last chain is invalid" and nothing added when a record's entity does not read back (deleted, or another part's). Cases f19 (New: 4186), f19b (2017 Open: 4183), f19c (deleted: 4183) |

## F18 decoded (fuzz-ui4, 2026-12-22)

Dumps (decomp/, git-ignored): getevent/mastercam_runpump_ft.c (RunPump, FUN_180236950, is_FT_item_inline, post_FT_command, CMastercamApp::Run /
PreTranslateMessage / OnIdle), getevent/mastercam_ftcmd_mainfrm.c (FUN_18016a760 runs an FT command, FUN_180268220 the frame's 0x8015 handler,
FUN_1802630d0 its message map, FUN_18026a330 the ribbon's update handler), getevent/mastercam_ft_enable_inline.c, getevent/mccore_pointproc_process.c,
getevent/mastercam_mainfrm_msgmap.txt; read: mclathe_all.c, opman_tree_all.c, mastercam.ft (the user's installation copy).

- **The sheet is modal**: edit_lathe_operation (mclathe 0x1801c7480, mclathe_all.c l.322656-322941) runs a CLTpSheet owned by the main frame
  with mfc120 Ordinal_3916 (= CPropertySheet::DoModal, formats/lathe.md l.760; not re-checked against mfc120.dll): EnableWindow(owner, FALSE)
  + RunModalLoop - the ribbon and the docked Operations Manager take no input. Ours (the sheet is a tool window, LfaceDialog): invoke (ribbon /
  QAT / keymap), openOpParams and the gallery items do nothing while show_lface; the new lathe ops already refused (F18 first cut).
- **The cut point pick**: lathe_cutoff 0x1801a2a20 -> CLCutoffTp::lcutoff 0x180021780 -> get_cutoff_boundary 0x180021180 (prompt 4712) ->
  point_proc_assoc -> point_proc_ap -> FUN_1804eaab0: get_event mask 1. A ribbon button is WM_COMMAND 0xa06b+n -> the frame's range handler
  0x180268390 posts 0x8015 (the ribbon is not greyed: FUN_18026a330 reads only the command's enable byte); the Operations Manager's
  Parameters row is COpMgrTree::Selchanged case -3 -> EditSelectedOperation 0x18035c6b0 -> post_FT_command "EditOperation" /
  "EditLatheOperation" (opman_tree_all.c l.16825-16858; no "function running" guard there). get_event's pump RunPump (mastercam
  0x180236b30) peeks the 0x8015 and asks FUN_180236950:
  - a command that is not INLINE (function table byte +0x37, is_FT_item_inline 0x18016cdd0; mastercam.ft: no toolpath command, lathe_cutoff,
    EditOperation / EditLatheOperation are INLINE) and not the running one -> set_ft_requesting_exit(1), get_event returns 2 -> point_proc's
    ok 0 -> lcutoff deletes the new op (DeleteListAndDB, error_return, newOp 0; no message: Esc's path) -> the queued 0x8015 runs the command
    (FUN_180268220 -> FUN_18016a760);
  - the same command (GetCurrentProcessID == GetFTProcessID) -> removed, 0x8016 -> MessageBeep(0), the pick goes on;
  - windows suspended / FTLockDown (not INLINE): removed + beep; an exit already requested and not honoured: opmanres 3848 "Exit current
    function before running new command. Function not responding to MC_EXITFUNC request."; an INLINE command runs nested in the pick.
- **Ours** (cui_lcutoff.inc lco_command): open_op_params (every op's Parameters), the gallery items (galleryPick, Auto Drill, Start Hole), the new
  lathe ops (lface / lfinish / lrough / ldrill / lthread / lgroove_open) end the pick as Esc first; lcutoff_open during its own pick beeps
  (cui_hooks.beep = QApplication::beep) and returns. A fuzz run prints "cutoff pick: ended by another command (as Esc)" / "... the same
  command again (beep)" (the cases' checks). lco_click's refusal while a sheet is up stays as a defensive no-op (that state cannot occur in
  Mastercam).
- fuzz-ui4 left open: the other ribbon commands during the pick, the X Tangent Point pick, FTLockDown - decoded on fuzz-ui5 ("get_event
  commands" below). Still open: the frame flags +0x5e48 / +0x5e50 of the 0x8015 handler (FUN_180268220 runs nothing while either is set),
  FUN_1801703e0.

## get_event commands (fuzz-ui5, 2026-12-22)

Dumps (decomp/getevent/, git-ignored): mccore_suspendwindow.c (AfxSuspendWindow 0x18001caf0, AfxResumeWindow 0x18001c700, AreWindowsSuspended
0x18001cd20), mastercam_ftlockdown.c (FTLockDown 0x18009c660 / ~ 0x18009c710), mastercam_ft_parse.c / mastercam_ft_parse2.c (the .ft reader:
keyword table 0x180872b60, tokenizer FUN_18016ca30, FUN_18016e400), mccore_inline_users.c (EnableInlineUndoRedo, BeginProcess / EndProcess);
callers of AfxSuspendWindow / FTLockDown in all the DLLs of the mc2017 project (scratch list; 419 call sites).

| what | decoded | source |
|---|---|---|
| INLINE | the .ft keyword table 0x180872b60 (35 words: APPLICATION, MODAL_CLEAR, CATEGORY, FUNC_DLL, RES_DLL, FUNCTION, WINCMD, PARAM, CALL_FUNC, COMMAND, ENABLED, CHECKED, INLINE (12), INTERRUPT_INLINE (13), NOTASK (14), HIDDEN (15), RIGHT_MOUSE, FEED_SPEED_MENU, ...); FUN_18016e400: 12 -> the entry's byte +0x37 (is_FT_item_inline), 13 -> +0x38, 14 -> +0x39 (FUN_18016a760: no BeginProcess), 15 -> +0x3a, 9 COMMAND -> +0x34 and +0x37 | mastercam_ft_parse2.c l.489-506 |
| INTERRUPT_INLINE | byte +0x38 is read only by 0x18016ce20, which nothing calls (no call, jump or pointer to it in mastercam.dll): for the pump these commands are not INLINE | objdump of mastercam.dll |
| the pump | RunPump 0x180236b30 -> FUN_180236950 per 0x8015: (1) an exit already requested and the command not INLINE: removed, MCMessageBox 3848, dropped; (2) AreWindowsSuspended or FTLockDown::m_mode 1: not INLINE -> removed + 0x8016 (MessageBeep); (3) the same command as GetCurrentProcessID / GetFTProcessID: removed + beep; (4) INLINE: dispatched nested; else set_ft_requesting_exit(1), get_event returns 2, the 0x8015 stays queued and runs after the function (FUN_18016a760 clears the request at its start and end) | mastercam_runpump_ft.c l.166-285, 905-981 |
| 3848 | only reached when a function that got get_event 2 waits in get_event again inside the same command (the queued 0x8015 is seen with the request still set) | the same |
| AfxSuspendWindow | walks from the window up to the main frame: each disabled + hidden (ShowWindow(param_3)), its parent enabled and activated; a CSuspendedWindow pushed (AreWindowsSuspended = the stack not empty); AfxResumeWindow pops it, shows and re-enables | mccore_suspendwindow.c |
| X Tangent Point | CLCutoffProp::OnTangentBtn 0x18001ea00: AfxSuspendWindow(sheet, 0, 0), point_proc_2d (2164), AfxResumeWindow(0, 9): during the pick the ribbon / manager work, but a command that is not INLINE only beeps; an INLINE one (views, zoom, Analyze ...) runs nested and the pick goes on | mclathe_all.c l.21994-22040 |
| FTLockDown | FTLockDown(mode) saves m_mode and sets it, the destructor restores it. Mode 1 around the lathe questions FUN_18000b3c0 (2449 Tool Clearance Violation) / FUN_18000b8e0 (2450 Tool Collision), FUN_18005c160, RunMiscOpMgr (mclathe); nothing in mastercam.dll itself | mastercam_ftlockdown.c, mclathe_all.c l.8539, 8847, 65475, 395624 |
| EnableInlineUndoRedo | mccore 0x1802df270: UndoEvent / RedoEvent made INLINE (set_FT_item_inline) while an object lives, restored after; its users in the CAD DLLs are not listed - NOT DONE | mccore_inline_users.c |

The flags are the user's own (Mastercam's .ft files, not committed): tools/gen_ft_inline.py writes `<config dir>/ui/ft_inline.tsv` (entry, flags,
.ft file, FCAT, FNAME; mastercam.ft first), run by tools/setup_from_install.py; MCAMUI_FT_INLINE = another file. Without the table the app
says so once on stderr ("ft_inline: ... not found") and every command runs as before (fuzz-ui4's behaviour: the F18 Cutoff rules stay).

Ours (viewer/core_ui/cui_ftgate.c ft_command, called by MainWindow::ftGate from invoke (ribbon / menus), mcFunction (QAT, keys, the right-click
menu), the gallery items (their toolpath command by FCAT "... Toolpaths" + FNAME; the Turning items lathe_face ...), Auto Drill (pro_drill),
Start Hole (start_hole_dialog) and an op's Parameters (EditOperation)):
- suspended windows (cui_windows_suspended; each state cites its own AfxSuspendWindow): the Cutoff's X Tangent pick, Bolt Circle's picks,
  Nesting Results Delete, the Probing picks, Machine Group Properties / the Machine Component Manager picks (st_pick), the Linking page "...",
  Contour Tabs Position..., the op dialog's Hide, the Drill Point Manager's picks, the Chain Manager's Move dynamic, wait_for_space, the 2D HST
  chain Select, the chain feature pick, the chain masks' Same as pick (Qt side). FTLockDown: a lathe question up (cui_lathe_ask).
- the waits with their get_event-2 path here: the Cutoff's cut point (lco_command(0): no op, no message), Analyze Distance / Position / Angle /
  2D Area (an_end), Dynamic Rotation's pivot (dynrot_end), Construction Depth's point (the depth stays), Change Normals' loop (srf_cmd:
  srf_end - before, every ribbon command ended it, an INLINE one too; now only one that is not INLINE, and also one from a key / the QAT).
  The others (wireframe, Solids, chaining, Xform ...) keep their own switch on a new command (geo_end ...): NOT DONE through the gate.
- a command missing from the table (ours, or no FT name) runs as before. 3848 is shown (and the command dropped) if a wait is still there after
  its exit path - cannot happen with the list above.
- Not mirrored: an INLINE command run during a wait is not nested in it here - both run side by side, and a graphics click goes to whichever of
  ours MainWindow::viewClickIn checks first.
Fuzz runs print "ft_gate: ..." lines (MCAMUI_FTGATE_LOG=1 outside the fuzzer); cases g01-g04.

## F19 decoded (fuzz-ui4, 2026-12-22)

decomp/mccore_chain_range.c, decomp/mastercam_filenew.c, decomp/mastercam_filedlg.c, decomp/levels/mccore_dbinit_open.c,
~/mastercam-re/work/cadimp/dump/core_import.c. Last's chains are a file, lastchn.tmp in the temp folder:

| when | function | what happens to lastchn.tmp |
|---|---|---|
| a chaining ends (OK) | cleanup_chaining 0x1801e15f0 -> FUN_1801ea2b0 (l.13674) | written only when the list has chains (number_of_chains != 0): count, 0x50, 0x40, then each CHAIN (0x50 bytes) and its CHAIN_ENT records (0x40 bytes: the entity's DB eptr). An empty list leaves the previous file |
| File > New | init_db 0x18033ae30 (mastercam_filenew.c l.154) -> delete_last_chain_file 0x1801e1c00 (l.7213) | rewritten with a count of 0 |
| File > Open, a CAD file or a part of an older release | DoFileOpen 0x1803475b0 (mastercam_filedlg.c l.789-852: version below the current one -> LAB_180347d55) -> FUN_1803463b0 -> FUN_180345830 (the importer, core_import.c l.184) -> init_db | rewritten with a count of 0 |
| File > Open, a 2017 part | DoFileOpen -> FUN_1803509a0 -> dbinit 0x1802c4770 (mccore_dbinit_open.c) | untouched: it keeps the closed part's eptrs |
| Last | FUN_1801ed6b0 -> FUN_1801e7be0 (l.11906) | no file / count 0 -> post_warning 0x105a (mccoreres 4186 "There are no entities in the last chain"); a curve record whose eptr does not read back (get_ent_from_eptr) or whose entity is not live (sel bit 1) -> 0x1057 (4183 "The last chain is invalid"), nothing added; else every chain appended, its entities drawn selected. +0x1f2b4 (Last used) is set after the read whatever it found; with it set and chains in the list: 4211 and no read |

Ours (cui_chain.c): chain_keep_last = FUN_1801ea2b0 (skips an empty chaining now), chain_last_file_delete = delete_last_chain_file (scene.c
new_file; load_file for a part whose major is below 0x13 - the importer's path; open_cad goes through new_file), chain_last_read = FUN_1801e7be0.
The records name entities by index here, so they carry the part (scene_part_gen) they were made on. After a 2017 part's Open Mastercam's
reader follows the closed database's eptrs (get_ent_from_eptr -> fill_in_ent reads the pointer as it is: freed memory, undefined - not
mirrorable); ours takes the reader's own failure branch for an entity that does not read back: 4183, nothing added. Not mirrored: the
entities of the records before the failing one are drawn selected by Mastercam's reader (write_ent_sel | 4) although nothing is added.
The part's closing (geo_part_closing -> chain_part_closing) no longer touches Last. A 2018 part (opened here by FV-1; Mastercam 2017 refuses
it with 5280) counts as a 2017 Open.
