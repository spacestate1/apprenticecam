# planes suite: trace of the 40 failing scene outputs (2026-12-19, branch planes-suite)

`tools/tests/planes_compare.sh` (26 scenes, 43 compared files; 44 in the integration run rg_m81, whose tree posts one more NC)
was reported as failing 40/43 "since about rg_m60". It was older than that: the earliest run kept (rg_m22, 2026-12-03) was already
36/43, and 28 of the 43 golden files were still the initial import's (8606ae47, 2026-10-24: the nuklear mcamui outputs), never
re-blessed when the Qt app changed. rg_m58 (2026-12-12) added the four pl_open_* text files (grid, UNITS-1 below); rg_m61 (42/43)
was a broken run (BRACKET4's NC missing). Transitions per file were read from the kept runs rg_m22..rg_m81 (md5 of each normalised
output per run), the causes before rg_m22 from the commits that blessed the same change in the other suites (git log -S on
tools/tests/golden) and from the code.

Result on this branch: **2/43 differ**, both from one known deviation (R2 below). Before: 40/43.

## Causes

Every cause below was checked as Mastercam's behaviour (decompile, a user decision, or both). "Right" = the new output is the
correct one and the golden was blessed.

| id | change in the outputs | commit(s) | verdict |
|----|-----------------------|-----------|---------|
| C1 | op comment empty: `name ""`, op rows `Contour ""`, project `OP 1 `, NC `( CONTOUR 1 )` gone, `Contour failed` / `Drill failed` instead of `Contour 1 failed` | 39052cc7 (2026-11-16) | right: L-7, InitOperation clears op +6 |
| C2 | a `[step]` + `groups` line after the scene's `cmd:Mill` | a498e077 (2026-12-02) added `cmd:Mill` to the scenes | right: MMG-1 (a), File > New starts in Design (config 16017) |
| C3 | rectangle entity order: lines start at (0,50) +X clockwise (`GEO`, entity dumps, `CHAIN 1 2:1@...`, `XCHAIN`) | N9-22 (2026-11-09, b0201320 and the branch before it) | right: FUN_18026e060, user chose the decoded order |
| C4 | op dialog tree: `Tab Cutoff(disabled)`, `Break Through(disabled)` | fae608b0 / 83c25b1c (2026-11-04), 1632be4a (2026-12-09) | right: HSTBreakThruPage::IsPageDisabled 0x180150dd0 |
| C5 | op patch `5d4=01`, project `RP 1492 0 01` | 1dd23330 (2026-12-03) | right: CD-5 answered (Optimize cutter comp in control) |
| C6 | drawn point counts of ops made here: Contour 137 -> 245 (outside corner arcs), pl_bbox_tplane_op 62 -> 61, pl_view_arc_right 248 -> 240; the cut is the same | 6fe3907f (2026-11-08) | right: D-4, MCCECalcContourOffset port (149 / 149 oracle) |
| C7 | drawn point counts of BRACKET4's stored ops (15247 -> 15246 ...) | baea1e36 (2026-12-02) | right: ND-2 / ND-3 (Mastercam's drawing rules) |
| C8 | Contour saved with its toolpath: save message `(1 with their toolpath)`; the reopened op has its toolpath (243 pts, not `T0 0 pts DIRTY`), OK with nothing changed keeps it clean (`dirty=0 camops=0`); the reopened op keeps Coolant On (`cool 1`, qv `Coolant=On`; was lost as Off) | 34ccbd1f (2026-11-19) + NS-4 (a) (2D Contour gate lifted) | right: save_db / bnci_section; NS-1..NS-4 |
| C9 | pl_drill_front_refused: the Drill in the Front Tplane is generated (7 pts), no longer refused | 6f71afc9 (2026-12-05); the scene's pick moved to the circle's centre in 64de5662 | right: TAP-1 / TAP-2 (drill in the op plane). The scene name is historical |
| C10 | 3D-chain refusals: `a 3D chain with compensation ... (ccomp_pock_from_ctour)`, `a 3D chain in another tool plane with incremental depth: NOT PORTED`, plus the labelled box line `MESSAGE: apprenticeCAM: Contour was not generated: ...` | 9d2b2a1a (2026-11-08), 77228a0d (2026-11-17), 74fb5b1c (2026-12-03), b79bb63b (2026-12-06) | right: the reasons of the still-refused cases (NOT PORTED stays NOT PORTED) |
| C11 | Cancel in a new Contour's dialog keeps the op (`op 1 Contour "" T5 0 pts DIRTY`) | e311ec43 / b36b25ac (2026-12-06) | right: X9F-2 (a), ctour_toolpaths keepOp (mcmillres 392 / 2755) |
| C12 | Dynamic Mill: Chain Options dialog 25671 at the new op (scene steps `hco:`), `Select 2D HST machining chain 2` gone, Toolpath Type page live (not grey), Stock `(disabled)` | fe7cb754, 37a784f2, 43b8ecc3 (2026-12-05), dbc6905f (2026-12-09) | right: DYN-V2; HST tree states |
| C13 | NC: a feed-only block merged into the next move (`N114 Y15. F3060.`) | hybrid-fbm 76dd17df / 41d9abc3 (2026-12-12) | right: SESS-NC (Mastercam's NCI writer, ct_lin_mill). The `(MATERIAL ...)` header of ops made here (in rg_m81's tree) is POST-NEXT, not on master yet |
| C14 | an inch part (CHAIN.mcam, WCS_EX-0_PROGRAMMED.mcam, TUTORIAL #1) opens with the inch grid `0.25 / 25` | 3981c79e (2026-12-12), first in rg_m58 | right: UNITS-1; opening an inch part reads mcamx.config, set_default_grid(IsMetric) (formats/units.md) |
| C15 | the 2026-12-17 save / reopen / post review fixes: reopened part posts the op's Manual work offset G56 (was G54 in rg_m22..65), Dynamic Mill retract rate R300 (was 0), project `TOOLLIB`, `PX lead_sw_rec`, `GEOATTR` with 5 fields; `mfr=` on project TOOL lines (6a91f7c6, 2026-12-09) | ca3f9d69, fd460ae9, 04e7970c, 6d239933, b8e87a36 (2026-12-17, first in rg_m66) | right (bug fixes) |
| C16 | new Contour on a chain at Z 25: Top of stock 25 absolute, clearance / retract 50, NC `Z50.` / `Z35.` | 74528057 (2026-12-18, rg_m74) | right: get_chain_depth_op (decomp/mccore_chain_depth_op.c) on new ops |
| C17 | pl_view_arc_project (no Mill command in the scene) saves `MACHINE Design` | a498e077 (2026-12-02) | right: MMG-1 (a) |
| C18 | pl_open_project_keep saves `MACHINE Lathe`: CHAIN.mcam's active machine group is a lathe group | 94fee106 (2026-12-03) | right: UpdateSystemFromGroup @180368430 |
| C19 | project lines `PROJECT-FORMAT 3`, `MGROUP MILL`, `ACTPLANE` with 7 values, `XATTR` | 791b86a2 (2026-11-29), b96a12f1 (2026-12-02), 068fd706 (2026-11-12), 6875c2e8 / 51c4b6f8 (2026-11-18) | right (project format) |
| C20 | solids made here are OpenCASCADE bodies: the bbox solid's volume is exact (500000.0133 -> 500000.0000); the export writes the solid (`7 new entities ...; 1 solid(s) made here written (Parasolid XT + history)`) | bf66a4d4 (2026-11-18) | right: SOL-1..3 |
| C21 | pl_refuse_auto_nontop: refusal reason | 9c2ef4f6 (2026-12-19, already in the golden) | right: POST-WO2 |

## Fixed here

- **R1 regression: the chain depth ignored the chain's direction** (exposed by C3). `op_chain_depth` (core_ui cui_planes.c, the
  Planes page's Tplane change) and the stored op's chain Z (cam_fileop.c) took the first entity's own start point. Mastercam's
  get_chain_depth_op takes chain_endpoint(chain, 0): the first chain curve's ENTERED end - FUN_1801e61d0(ent, CHAIN_ENT +0x18) reads
  ent +0x80 (a line's end) when the curve is traversed reversed, else +0x68 (decomp/mccore_chain_depth_op.c, decomp/mccore_chain_range.c
  l.10554). With the N9-22 order the picked line (100,0)-(0,0) is traversed reversed, so a Contour moved to the Right / isometric
  Tplane got depth 100 / 57.735 instead of 0 (pl_copy_buttons, pl_quickview: `fin 100`, `cz 100.0000`). Now the reversed line's end.
  An arc keeps its centre as before (its +0x80 when reversed: the arc's layout there NOT DECODED). Same rule, not changed (core_ui
  files of the posting work): cui_ops.c heights_from_record and cui_opdlg.c hf_from_op take the first entity's world Z without
  the direction - the same for flat chains, different only for a 3D first line.
- **E1 test environment: saved parts were never byte-reproducible.** Every run changed pl_bottom_save_reopen.pl_bottom.mcx-9,
  pl_mapto_views.plv.mcx-9 and pl_view_arc_right.pl_va.mcx-9 (rg_m22..rg_m81 all different): the TlMgr archive's new GUIDs
  (part_tools.c new_guid = CoCreateGuid, random) and the Parasolid header's `DATE=` (occt_xt.cpp). With MCAMUI_TEST_TIME (set by
  golden_lib.sh, already used for the record times) both are now fixed: the GUIDs from a splitmix64 sequence seeded by it, the date
  = that time in UTC. Without the variable nothing changes. Two runs now give identical files.
- E2 configuration: checked - stockplanes_compare.sh gives every scene a fresh XDG_CONFIG_HOME with a COPY of paths.conf /
  gallery_tips.tsv (icons.pack linked, read only; c6a7352b), MCAMUI_DEFAULTS an empty folder. The grid / units / startup product
  come from Mastercam's own configuration files under paths.conf's `shared` folder (read only), not from ~/.config/mcamui.

## Remaining (2 files, one cause)

- **R2: arcs of an op in a Tplane other than Top are not kept as arc records.** cam2d.c's generation in another plane maps the
  moves back to world and drops the arc tags ("the arc tags are gone in another plane: the post refits"). The session post then
  refits arcs from the chords (nc_post.c fit_arc) and the NCI writer writes the chords as lines (nci_write.c). Mastercam's NCI has
  the engine's arc records (NS-3: "Mastercam stores arcs"); its full-circle contour is two 180-degree arcs (BRACKET4 op
  10MM-HOLES stored NCI: `G3 X10.6 R3.6` / `X3.4 R3.6`).
  - pl_view_arc_right.pl_va-mcamui.nc: the circle offset (MCCE: one full circle, identical to mcce.dll under peloader --coff) is
    posted as three 119-degree refitted arcs and a 2-degree G1. Golden left as it was (the old refit: four arcs of uneven radius);
    the other changes in this file are C1 / C13 / C16 and the exact radius (C6).
  - pl_bottom_save_reopen.pl_bottom-mcamui.nc: the part saved and reopened posts its Contour in the Bottom Tplane as 240 G1 chords.
    The golden is the expected program: the same op's session post (pl_bottom_save_reopen.-mcamui.nc, arcs) under the reopened
    part's header lines. The saved part golden pl_bottom.mcx-9 (outside the repository) holds today's chorded NCI.
  - Fixed on post-full-7 (PL-1 (a)): cam2d.c keeps the arc tags (centres in op coordinates), camop_events / nci_write.c write them;
    world-frame consumers drop them (camop_events to_op = 0). Was:
  - Fix (not done here: cam2d.c's plane mapping plus nc_post.c / nci_write.c, where the posting work is): keep the engine's arc
    records in the op frame through the mapping (Move.cx / cy / cw are the view's), so both the session post and the NCI writer
    write them; then re-bless these two files and the other suites' Tplane programs. Question PL-1 in the report.

## Scenes

C6 counts only where the drawn point count of an op made here changed; C1 / C2 / C4 / C5 are in nearly every new-part scene.

| scene | causes | done |
|-------|--------|------|
| pl_front_solid_post | C1 C2 C4 C5 C6 C13 | blessed |
| pl_refuse_tplane_ne_wcs | C1 C2 C4 C5 C6 | blessed |
| pl_refuse_auto_nontop | C1 C2 C4 C5 C6 (C21 already in) | blessed |
| pl_auto_top_g54 | C1 C2 C4 C5 C13 | blessed |
| pl_copy_buttons | C1 C2 C4 C11, R1 (depth 100 / 57.735 -> 0 again) | fixed + blessed |
| pl_wofs_rules | C1 C2 C4 C5 | blessed |
| pl_dynamic_manual | C1 C2 C4 C12 | blessed |
| pl_bottom_save_reopen | C1 C2 C4 C5 C6 C8 C13 C15 (G56), R2, E1 | blessed; NC of the reopened part = expected (fails: R2) |
| pl_project_reopen | C1 C2 C3 C4 C5 C6 C13 C15 C19 | blessed |
| pl_drill_front_refused | C1 C2 C9 | blessed |
| pl_b4_edit_top | C1 C4 C7 C12 C15 (R300) | blessed (its NC was unchanged) |
| pl_quickview | C1 C2 C4 C11, R1 | fixed + blessed |
| w_pl_widgets | C1 C2 C4 C10 | blessed |
| pl_wcs_to_tplane_resets | C1 C2 C4 C5 | blessed |
| pl_manual_minus1_select | C1 C2 C4 | blessed |
| pl_mapto_views | C1 C2 C3 C4 C5 C8 C15 C19, E1 | blessed |
| pl_view_arc_right | C1 C3 C4 C5 C6 C13 C16 C20, R2, E1 | blessed but its NC (R2) |
| pl_view_arc_top_refused | C1 C2 C3 C4 C10 C16 | blessed |
| pl_bbox_tplane_op | C1 C2 C3 C4 C5 C6 C13 C15 C19 | blessed |
| pl_view_arc_project | C3 C15 C17 C19 C20 | blessed |
| pl_view20_analyze_project | C15 (mfr=, GEOATTR) C19 | blessed (its .txt was unchanged) |
| pl_bbox_tplane_part_ids | - | unchanged, passing |
| pl_open_named, pl_open_cplane, pl_open_wcs_origin | C14 | blessed |
| pl_open_project_keep | C14 C18 | blessed |
