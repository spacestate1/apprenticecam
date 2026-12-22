# Mastercam UI (2017)

> **mcamui removed 2026-10-22.** The nuklear app (viewer/mcamui.c, its `*_ui.inc` files, viewer/mcamgl.c and the
> Nuklear library) was deleted in phase 9 of formats/qt_port_plan.md; references to them below are historical. The UI is
> the Qt app (viewer-qt/src), the shared behaviour is in viewer/core_ui/ (optree_text.inc stays: core_ui cui_optree.c
> includes it). The deleted sources: ~/mastercam-re/backups/pre_nuklear_removal_2026-10-22.tgz.

## Command index — `formats/ui_commands.tsv` (`tools/ft_index.py`)
All 19 function-table files (`*.ft`) parsed: **787 UI commands** -> category, name, DLL, entry point, icon/tooltip
resource ids. 385 entry points verified against DLL exports (35 not found by plain name, the rest are EXE/.NET).
Examples: "Dynamic Area" (the 2017 UI name for Dynamic Mill) = `MCMILL.DLL!hmm_2d_DynamicArea`; Dynamic Contour, Area,
Peel, Blend = `hmm_2d_*`; 3D HST (OptiCore, Core Rough, Waterline, Scallop, Raster, Hybrid, ...) = `MCMSURF.DLL!msurf_hmm_*`.
Key bindings: `mastercam.kmp` (`KEYMAP Mastercam <command> "<keys>"`).

## Toolpath dialogs -> operation fields — `formats/ui_fields_mcmill.tsv` (`tools/ui_map.py`)
Chain: dialog control id -> label (mcmillres RT_DIALOG, `tools/pe_dialogs.py` + `dialog_labels.py`) -> page member
(`DoDataExchange`: `DDX_ProcessEditReal` for MCReal edits, MFC DDX ordinals 3547 DDX_Check (binds checkboxes) / 3548 DDX_Control (binds UICombobox/Static objects; no value) / 3627 DDX_Radio (bound to the first radio of a group). Corrected 2026-10-13 from the control types: earlier output had these three mislabelled)
-> operation entity offset (load/save copies `page.member <-> *(page.opptr) + A`, pointer delta calibrated against the
MP-parameter offsets) -> MP parameter number(s) (`param@case`; the case depends on the opcode, 97 = 2D High Speed).

mcmill: 140 DDX pages, 1436 bound controls, 463 mapped to operation offsets; 175 dialogs with captions
(`exports/mcmillres_dialogs.tsv`). Fully mapped HST pages: 3205 "Dynamic Mill Cut Parameters", 3219 "Dynamic Pocketing
Entry Motion" (see `formats/dynamic.md`). Checkbox/radio pages that copy whole structs (e.g. 1337 "HST 2D Rest Material")
and custom pages without DDX (3299 "Dynamic Mill Contour Parameters") are not mapped by this method.
Combos bound by DDX_Control (kind `control`) are read and written through UICombobox virtual calls, so they are not mapped
automatically. Mapped by hand: page 3205 combo 3202 "Motion > Gap size, retract" → entity 0x16b9 (see dynamic.md).
Radio 3203/3204 (gap size Distance / % of tool diameter) → page int 0x13558.

## mclathe (2026-10-14)
- Full decompile `decomp/mclathe_all.c` (17,829 functions); dialogs `exports/mclatheres_dialogs.tsv` (160 dialogs);
  mapping `formats/ui_fields_mclathe.tsv`: 38 DDX pages, 419 controls, 40 mapped.
- Lathe pages do not copy page members to the op with `*(T*)(param_1+S) = *(T*)(op+A)`. Each MCReal is initialised
  by a virtual call: `(*(vtbl(param_1+M) + 0x348))(param_1+M, *(cur_op_exref + X), ...)`, where `cur_op_exref` is
  the global current operation (= op entity + 0x68). `ui_map.py` step 5 handles this.
- **Lathe Dynamic Rough cut page** = `CDynamicRoughCutPg`, dialog **6497 (0x1961)** "Cut Parameters"
  (page caption string "Dynamic rough parameters"):

| control | label | entity | engine use (`InitDynPockParameters`) |
|---|---|---|---|
| 6492 | Stepover [%] | 0x1238 | |
| 6491 | Stepover [abs] | 0x1230 | stepover distance → engagement acos(1 − s/R) |
| 6493 | Toolpath radius [%] | 0x1248 | |
| 1712 | Toolpath radius [abs] | 0x1240 | min toolpath radius (+0x40) |
| 818 / 819 | Stock to leave in X / Z | 0x1250 / 0x1258 | |
| 1048 | Linearization tolerance | 0x1260 | |
| 231/232 | Cutting method One-way / Zig-zag | | |
| 5387 | Rough Direction (combo) | | short 0x1228 = cut direction |
| 852 / 846 / 908 | Compensation type / direction / Roll cutter around corners | | |
| 1381 | Stock Recognition (combo) | | |

## Label pairing (`dialog_labels.py`, improved 2026-10-14)
- Combobox height is capped at 14, since the resource height includes the drop-down list.
- A left label must end within 30 units of the control.
- Stacked layouts take the label (possibly two lines) directly above the control.
- Paired edits around a unit static are tagged `[%]` (before the unit) and `[abs]` (after it). Other second controls
  in a row take the row label plus `[2]`.
- Otherwise the label falls back to the enclosing group-box caption.

## Keyboard view control (2026-10-14)
- Arrow keys are not in `mastercam.kmp`; the graphics window handles them in code. The step sizes are
  configuration items in `mcamxm.config`: **4026 Zoom Factor 0.0625, 4027 Unzoom Factor 0.0625, 4028 Pan Factor
  0.0625, 4029 Rotate Factor 5.0** (degrees). A press pans or zooms by that fraction of the screen, or rotates 5°.
- "Screen → View settings" page (mccoreres dialog 2558, handlers in mccore `FUN_1801a8960` / `FUN_1801b6200`, items
  0x80e9-0x80f2): max entities for dynamic rotation, free orbit, view snapping + snap tolerance, spaceball
  attraction, view / fit animation + delay, **useShfToSpin** (exported from mastercam.dll; Shift to spin),
  ReverseMouseWheel.
- `mastercam.dll` (the real main module; `mastercam.exe` is an 89 KB launcher) is now in the Ghidra project `mc2017`.
  `OnScreenPan` / `OnViewRotate` / `OnScreenZoom` are its view commands (`decomp/mastercam_viewcmds.c`). The WM_KEYDOWN
  message-map handlers found are edit / list controls, not the graphics window (`decomp/mastercam_keydown.c`).
- mcamui follows this: one step per press using these factors (read from the user's config when present), and a held
  key repeats smoothly at 30 steps/s after 0.25 s.

## Grid (mastercam.dll, decompiled 2026-10-14: `decomp/mastercam_grid.c`)
Settings struct `sel_grid` (exported, 0x1809a0430):

| offset | field | default (`set_default_grid(metric, colour)`) | config item (mcamxm.config) |
|---|---|---|---|
| +0x00 | spacing X (double) | 5 mm / 0.25 in | 23003 |
| +0x08 | spacing Y | 5 / 0.25 | 23004 |
| +0x10 | origin X (construction plane) | 0 | 23005 |
| +0x18 | origin Y | 0 | 23006 |
| +0x20 | size (total width) | 500 / 25 | 23007 |
| +0x28 | show (char) | off | (ShowGridOn/Off, OnToggleShowGrid) |
| +0x29 | snap enabled | off | (SnapToGridOn/Off, OnToggleSnapToGrid) |
| +0x2a | colour index | 8 | 5032 Grid color |
| +0x2b | snap mode: 1 Near, 2 Always | 2 | 23002 Snap |

- **Drawing** (`display_sel_grid`): nx = (short)(size/2 / dx), ny = (short)(size/2 / dy). The centre is the origin at the
  construction depth, mapped from the active construction plane (`view_to_world`, then `AddActiveOrigin`); the axes
  are the plane's X/Y scaled by the spacing. Six lines are drawn in GL style 2 (dashed), width 1: the X line through
  the origin, the bottom and top edges, the Y line through the origin, and the left and right edges. Then
  `glBegin(GL_POINTS)` puts one point at every node (2nx+1) x (2ny+1), in every viewport unless "active view only".
  Grid colour, or the background colour to erase.
- **Snapping** (`sel_grid_search`): the cursor is mapped to 3D (`map_cursor_to_3d`), then into plane coordinates. The
  offset from the origin is rounded to the nearest multiple of the spacing; a remainder of exactly half rounds away
  from zero. The node is projected back to the screen. It is used when it is within half the selection distance
  (`sel_dist`) of the cursor, or always when snap mode = 2. The grid size does not limit snapping.
- Settings dialog: mccoreres 1589 "Configuration - Screen Grid" (Spacing X/Y, Origin X/Y + Select, Snap Near/Always,
  Size).
- mcamui draws and snaps the same way (construction plane Top, depth 0), and reads 23002-23007 / 5032 from the user's
  config. Status bar: GRID / SNAP toggles and Grid... (2026-10-16: opens only the 1589 page "Configuration - Screen
  Grid" - Spacing X / Y 25213 / 25217, Origin X / Y 25211 / 25215 + Select 25203 greyed (picking NOT PORTED), Snap Near /
  Always 25208 / 25206, Size 25204; the rest of the Configuration dialog NOT PORTED; the earlier invented "Grid
  Settings" window with style / height / colour / presets is gone, `grid.style` / `at_floor` stay at their defaults,
  mcamui.c `draw_gridset`); the user's keymap (`CONFIG/mastercam.kmp`) binds **F9 = OnDisplayInfo** (info + axis lines through the origin), **Alt+F9 = OnWCSAxesToggle**, **Alt+G = OnScreenGrid** (grid on / off; off at start). Screen colours come from the config (`mcamxm.config` [COLORS]: 5007 gradient start = 111, 5009 end = 15, 5001 system origin, 5032 grid) through Mastercam's 256-colour palette (mastercam.dll @0x8a6440, 4-byte RGB entries; `formats/mastercam_palette.tsv`).

## File > New (mastercam.dll `init_db` @0x18033ae30, decompiled 2026-10-14: `decomp/mastercam_filenew.c`)
File > New is MFC command 4019 → `OnNewDocument` → `init_db`. It does the following:
1. `SaveDbIfChanged` (prompt).
2. `dbinit` (empties the database), then erases the graphics.
3. Viewports go to their default views (`vp_views_dflt`) and the graphics view to view 1, Top.
4. Active level 1, mask 0, `resetLevels`. Main attributes: width 1.0, style 1.
5. Construction depth 0, saved as the "previous" view/depth.
6. `init_assoc_globals`. With param_1, the product / machine defaults are reloaded (`CSystemProductFile::InitDefaults`,
   `ReloadConfiguration`).
7. File name empty, suffix ".mcam" (".emcam" for HLE), title cleared.
8. `OMinitOpManTree`, `BuildReservedPlanes`, `set_db_unchanged`.

The new part has no geometry, no operations and no machine group until one is chosen (config 25000 "Mill Machine
Definition" = Mill Default mm). New operations take their settings from the operation defaults library (config 2303:
`shared Mcam2017/Mill/Ops/Mill_MM.mcam-defaults`, a part-format file with one default op per type, including the five
2D High Speed styles at op +0x1228).

mcamui follows this:
- File > New gives an empty part, Top view, level 1, depth 0.
- Wireframe commands draw geometry (42 commands, formats/wireframe.md "Code"), plus Delete.
- The project stores it (`NEWPART`, `GEO`, `DEL` lines).
- Save as Mastercam part (2026-10-16, mcam_saveops.c; formats/improvisation_review.md EXPORT item 3) builds the file
  from Mastercam's operation defaults library (config 2303, by units; its machine group is config 25000's machine)
  emptied: geometry, solids, OP / TP / TL / NCI records, the ops' holder records and NCI dropped, TlMgr archive emptied.
  Then the geometry records (line 0x98, arc 0xd0, point 0x80, built from the decoded layout) and the operations are
  added. The user's other parts are no longer used as a base. NOT DECODED: thumbnail / description / history records
  of a new part (the library's are kept).

## File tab Info page (ribbonui.dll, decoded 2026-10-15 from disassembly)
- DDX (0x18006bbb0): Name 1171 = member +0x6920, Type 1172 +0x6b00, Folder Path 1177 +0x6ce0, Size 1170 +0x6ec0,
  Units 1174 +0x70a0, Descriptor edit 1173 +0x7280, Last Modified 1175 +0x7d18, Created 1176 +0x7ef8.
- Update routine 0x18006cda0: Name / Folder Path / Size start as ribbonuires 193 "Not saved yet". A host callback
  (global object 0x18012f510, vtable +0x30) fills {bool saved; CString name, type, folder; u32 size; u8 metric;
  CString descriptor; time modified; time created}. Saved: Name / Folder / Size (FUN_18006d480) / Descriptor /
  Last Modified. Not saved but named: Name / Folder / Size = 201 "Not saved in current version". Always: Type, Units =
  195 "Inch" / 196 "Metric", Created. Descriptor cue banner = 194 "Add descriptor" (saved) else 193. Name, Folder,
  Size, Descriptor, Modified, Created enabled only when saved; Type and Units always.
- Size (FUN_18006d480): < 0x400 -> 198 "%1!d! KB" with 1; < 1 MB -> KB = size >> 10; < 1 GB -> 199 MB (>> 20); else
  200 GB (>> 30). Dates (FUN_18006dba0): localtime + strftime(buf, 0x80, 197 "%a %b %d %H:%M:%S %Y").
- Host callback = mastercam.dll BackstagePageInfoManager (vtable 1805c1d80) slot 6 FUN_1800fa5b0, decoded 2026-10-15.
  CFileFind (MFC140 ordinals, sorted-name order: 491 ctor, 4507 FindFile, 4524 FindNextFile, 5270 GetFileName,
  6101 GetRoot, 5560 GetLength, 5547 GetLastWriteTime, 5026 GetCreationTime, 1117 dtor) on get_geo_filename.
  Found: saved = 1, name = GetFileName, type = FUN_1800fa440 = SHGetFileInfoA(path, 0, .., 0x410 TYPENAME |
  USEFILEATTRIBUTES).szTypeName (Windows shell association; empty path -> default_geo_filename + ".mcam", or
  ".emcam" when GetProdEnableBits & 1 or user type 5 / 1), folder = GetRoot, size = GetLength, metric = IsMetric,
  descriptor = FUN_1800fa390 (get_descr_info; copied when its pointer field is non-zero), modified = GetLastWriteTime,
  created = GetCreationTime. Not found: saved = 0, name = file name unless == default_geo_filename (then ""), type as
  above, folder "", size 0, modified 0, created = CMastercamInterface +0x8d8.
  apprenticeCAM: name / folder / size / units / dates done; type (no Windows shell), descriptor (get_descr_info record
  not read) and the unsaved created time (+0x8d8 meaning) NOT DECODED -> blank.

## UI chrome in mcamui (2026-10-16, formats/improvisation_review.md UI items 13, 14, 17, 20)
- **Toolpath galleries** (2026-10-19): the palette dropdown matches the original (ribbonuires.dll id 53925 & co:
  ENABLE_LABELS TRUE = the item name centred below the 64 x 32 icon, INITIAL_COLUMNS columns, borderless, opens under
  the expand arrow, closes on pick / Esc / outside click). Item tooltips show the name plus the description from
  `<config dir>/gallery_tips.tsv` (Mastercam text, not shipped; written by setup_from_install.py from the user's
  install, tools/gen_gallery_tips.py). Repeated item names within a gallery key icons / tips as `gallery|item#2`
  (2D Mill Drill x 2, 3D Mill Project x 2, lathe Rough / Finish / Groove). The 320 px tooltip wrap and the on-screen
  clamping of the palette are ours.
- **Commands not ported** (ribbon, menus, gallery, QAT, status-bar display buttons, keyboard): drawn greyed and do
  nothing (`run_local_x(t, 1)` probe); the old "Command" reverse-engineering window and the "<cmd>: not available in
  this program" / "%s is not available here" messages are gone. Wireframe names only match MCCAD*.DLL commands.
- **File dialogs** (mcamui.c `draw_file_dialog`, `FDT_*`; decomp/mastercam_filedlg.c): titles mccoreres 7283 "Open",
  7284 "Save As" (others 25549, 992, 653, 25550); Open filters (mccore OpenFile / FUN_1803552e0) 2860 "Mastercam Files
  (*.mcam)", 2875 "Mastercam X Files (*.mcx*)", 2857 "All Mastercam Files (*.mc*)" (default, remembered like
  DAT_1812dcd98), 2858 "All Files (*.*)"; Save As (SaveFile / FUN_180355810) 33207 "Mastercam 2017 Files (*.mcam)" +
  "All Files (*.*)"; tool libraries "TOOLDB Files (*.tooldb)" (PromptForFileToOpen "<EXT> Files" rule). Ours
  (intentional): "apprenticeCAM Project (*.mcamui)"; the window is a host file browser (path field, Up / Go, list
  with sizes). NOT DECODED / not reproduced: the Windows common dialog, the Import / Export filter lists
  (FUN_18034c200), the initial folder GetDefaultPath(".mcx") (the part's folder is used).
- **Unsaved changes prompt**: mccore save_on_exit (decomp/mccore_save_on_exit.c), mccoreres 7291 verbatim with
  "Mastercam" replaced by the program name; caption 5175 -> program name (intentional, as the title bar).
- **Keyboard window** (OnHelp, Alt+H): lists the user's keymap with each command's FT resource label (`cmd_label`).
  INTENTIONAL: Mastercam's OnHelp opens its CHM help, which is not ported.
- **Messages**: decoded ones use Mastercam's strings (e.g. opmanres 3964 "No operations were selected.  Please select
  at least one operation." for Backplot with no selection; duplicate tool number = TpToolList::WarnOfDuplicateToolNumbers
  title 5583, decomp/mccore_msg17.c); messages kept as this program's own are listed in formats/provenance_audit.md
  "Messages" (project / file errors, LinuxCNC post results, op generation failures, ...). Message box captions are the
  program name.

## Selection and AutoCursor in mcamui (2026-10-19)
(2026-10-21, Qt port phase 2: the code named below moved out of mcamui.c into `viewer/core_ui/` with the same names -
`pick_entity` / `pick_point_under` / selection / auto-highlight rule in cui_sel.c, `geo_snap` / `geo_ang_snap` /
Temporary Midpoints in cui_snap.c, `build_overlay` / `ov_entity` / stipples / `ov_fast_marker` (draw_fast_marker) in
cui_overlay.c - and both UIs call it; formats/qt_port_plan.md "Phase 2". Behaviour unchanged.)
Decoded from mastercam.dll / mccore.dll (decomp/mastercam_dlsearch.c, mccore_autocursor.c, mccore_autocursor2.c;
new dumps: decomp/mastercam_seluniv.c, mastercam_selpre.c, mastercam_acdlg.c (draw_fast_marker, doAutocursorDlg,
set_gl_style), mastercam_acok.c, mastercam_acinit.c, mastercam_acpk.c, mastercam_acbar.c, mastercam_accursor.c,
mastercam_acrclick.c, mastercam_acsave.c, mastercam_hlpaint.c, mastercam_hldraw.c, mastercam_hilite.c, mccore_dlg292.c,
mccore_wfhighlight.c, and for the Linking page pick mccore_tp_select_depth.c + mccore_tpsd_helpers.c +
mccore_getevent.c; the second round: decomp/mastercam_dlsearch_tpn.c (dl_search_fast_tpn + the tangent /
perpendicular helpers FUN_180131c50 / FUN_180131620), mccore_inters.c (intersect_ents, dataentr_inters, dataentr_ep),
mccore_tempmid.c + mccore_tempmid_at.c (Temporary Center Point / Temporary Midpoints)):
- **Pick rule (click selection)** = select_ent_univ (mastercam.dll 0x18020f4a0): aperture = the full sel_dist
  (view height / 30 at 522 px = 17.4 px, `SEL_APERTURE_PX`); the winner is the strictly nearest candidate, exact ties
  go to the first entity in display-list order; there is NO depth tie-break and NO click-to-cycle through coincident
  entities (nothing of the sort exists in the code). mcamui.c (now core_ui/cui_sel.c) `pick_entity` already implements exactly this (nearest
  2D screen distance, entity order = draw order). AutoCursor's own search (dl_search_fast) uses sel_dist * 0.5.
- **Auto-highlight (the dotted / thick hover line)**: on mouse moves mccore FUN_1804df930 -> mastercam.dll
  DrawAutoHighlight (0x18031f290) redraws the entity under the cursor in the auto-highlight colour (config 5000,
  default 15) with the wireframe line width raised to at least WfHighlightWidth (default 2.0, config 8033, clamp
  [1, 5]); dashed-style entities get a two-pass dash / inverse-dash (config 4056). It runs while an entity-selection
  prompt is active or for general pre-selection (FUN_1804e11e0 / TurnOnAutoHighlight; config 4036 and 4001, factory
  defaults both ON, .data initializers), and is off during point entry / geometry creation. mcamui.c:
  `autohl_active` (chaining, entity picks, idle), `hover_ent` tracked on mouse moves, drawn in `build_overlay`
  (overlay width 2.5 covers the 2.0 bump; a selected / chained entity keeps the select colour - ours).
- **The striped highlight** (2026-10-20; draw_ent_nolist 0x180331350, decomp/mastercam_hldraw.c:277-320): a
  highlighted OR selected wireframe entity with a non-solid line style (ent +0x18, loaded as `Ent.ln_style`; 1 =
  solid) and config 4056 "Use dashed on wireframe?" on is drawn in two passes: the entity's own stipple pattern in
  the highlight / select colour over the INVERSE pattern in the contrast colour (white 15, or black 0 when the
  colour's luma 0.30R + 0.59G + 0.11B > 0x7f; style 5: 0xfa on both passes). 4056 off = one pass, the highlight
  colour with the entity's own pattern. The stipple patterns come from set_gl_style (0x180226bc0): 2 = 0x3333,
  3 = 0x33ff, 4 = 0x333f, 5 = 0xffff, 6 = 0xaffa, 7 = 0xaaaa; the inverse bytes map to the 0xf8-0xfe specials (the
  exact bit-inverses). The pattern runs continuously along the entity like GL_LINE_STIPPLE in one begin; the bit
  factor (2026-10-20 decoded): (int)(x_pt_size / 2.9 + 0.5) px per bit, x_pt_size = the graphics viewport's pixel
  width / 90 integer-divided (view +0x1098, written by FUN_1801ceb50 / FUN_1803260f0 = resize / fit; the
  GetDeviceCaps ASPECTX value FUN_1801c0eb0 writes there first in FUN_1801d0a70 is overwritten; the hardcopy
  scale branch FUN_1801c0a50 x DAT_1809a6058 / 100 is not ported - no printing). mcamui: `ov_entity` /
  `ov_entity_pat` / `ln_stipple` / `stipple_px` in build_overlay (selection AND hover); solid entities are
  striped too, by FUN_180135ad0 - see "Stripes on a hovered / selected SOLID wireframe line" below. The BASE drawing honours line styles too
  (2026-10-20): draw_ent_nolist calls set_gl_style(ent +0x18) unconditionally (decomp/mastercam_hldraw.c:255-256),
  so a dashed entity is dashed in the plain view, highlighted or not. Core GL has no GL_LINE_STIPPLE: each polyline
  carries the style (`Poly.ln_style`), scene.c leaves the stippled ones out of the static draw and mcamui bakes
  their dash segments in screen px into the dash buffer (`scene_set_dash`, rebuilt by build_overlay on every view
  change, drawn depth-tested at the geometry width). The factory default of 4056 is ON (2026-10-20: the .data
  initializer of the flag DAT_18088f3e6 is 1 and only SetDashedWireHightlight writes it, from the config binding
  - no config key, no override; the user's config has y).
- **Stripes on a hovered / selected SOLID wireframe line** (2026-10-21; evidence: the user's X9 screenshot
  ~/Pictures/mc-highlite.png - a selected style-1 line = select-yellow dashes over near-black, period 16 px).
  DECODED: the per-entity draw FUN_180135ad0 (mastercam.dll 2017) - used by the auto-highlight (call 0x18031f4fd,
  highlighted flag 1, auto-highlight colour), the selected-list repaint (0x1801d54d1) and the display-list draw
  (0x18032b724, taken when the list node's +0x10 flag is set) - is NOT the draw_ent_nolist branch above:
  - two passes when highlighted / selected AND config 4056 on (GetDashedWireHightlight 0x180320760 =
    DAT_18088f3e6; pass start `neg; sbb; add 2` at 0x180135baa), else one pass, colour + own style;
  - pass 1 = the contrast colour (15, or 0 when luma > 0x7f - same formula), style s if s is 1 or 5
    (`(s - 1) & 0xfffb == 0`, 0x180135c6c), else ~s;
  - pass 2 = the highlight / select colour, ~s if s is 1 or 5 (0x180135c7c), else s.
  So a solid line = a solid contrast line under 0x3333 dashes (~1 = 0xfe -> set_gl_style 0x3333) at the
  set_gl_style factor; hover (colour 15) and select (14) both get black gaps (both lumas > 0x7f), only the dash
  colour changes. Style 5: solid contrast under 0xfa = 0x3333; styles 2-4, 6, 7 unchanged from above (inverse in
  contrast, own pattern in colour). X9 Mastercam.exe gives the same picture: its draw_ent_nolist (0x14027acbd) and
  the callers of its FUN_180135ad0 twin 0x1400fd650 (0x140167608, 0x14026c138) replace a highlighted entity's
  style with the word at 0x1407643c4 (.data init 2, only read) and the width with 0x1407643c8 (2.0); its two-pass
  (s != 1) is pass 1 contrast SOLID, pass 2 colour with that style 2 = 0x3333. mcamui: `ov_entity` follows
  FUN_180135ad0 (selection and hover); screenshots/2026-10-21_highlight_stripes_hover.png / _sel.png.
  Side notes from the search: `StippleHighlight` (data 0x180876679, init 1) is config 4053 "Use stipple on
  solids/surfaces?" (mccore binding 0x1801ba3c9, key 0xfd5) and only drives the GAF face highlight (UtRender
  props 0xb / 0xc stipple index -> glPolygonStipple in gafgr GrOGLPipe 0x10e964eb; masks from InitStippleData
  0x180322020 -> FUN_1801c8440) - decoded 2026-11-18, next item.
- **Shaded face highlight (GAF stipple)** (2026-11-18; dumps decomp/gafhl/: gafgr_stipple.c, gafgr_passes.c, gafgr_um2.c,
  mc_1801c8440.asm, mc_sequence.c / .asm, mc_229d90.asm, mc_dldraw.c, mc_ff40.c, mc_glow.c). A shaded surface is drawn by gafgr's
  GrOGLPipe from its GrRender (the dl node +0xa0, UseGAFSolids = mcgeomsld 0x1803baa7f, .data 1, never written - every
  reference in mastercam.dll reads it).
  - **The look = a stipple list** (GrOGLPipe::StippleData, pipe +0x650 masks / +0x668 lists, SetStippleData 0x10e83400). The
    pass loop (DrawTriangles 0x10e94c50 and the other Draw(GrTri*) / Draw(GrFace)) draws the same triangles once per pass
    while PrepTriangleState(pass, ...) 0x10e959e0 returns true. The list: GetStippleIdx 0x10e926d0 = the lowest set highlight
    flag bit k -> material k+1 (GetMaterialIdx 0x10e927c0: bit 1 = 1 auto-highlighted, bit 2 = 2 selected), its byte
    Material +0x94 = the stipple index of the UtRender prop 0xb + k; -1 or out of range = no list (a plain Materialize with
    the flags: the face lit in that material's colour). FUN_1801dbc80's prop set (mastercam_hlpaint.c:550-590): 0xb =
    auto_highlight_color, stipple `StippleHighlight ? 0 : -1`; 0xc = select_color, `? 1 : -1`; 0xd colour 7, 0xe / 0xf the
    check / drive colours, 0x10 result_color, 0x11 group_color, all -1.
  - **A pass = 6 bytes** r g b a, [4] = mask index (0xff none), [5] flags: 0x100 = the face's own material (the flag bit
    stripped: GetMaterialIdx again), else the entry's rgba; 0x200 = lit (Materialize, glMaterialfv), else a flat glColor4ubv
    with GL_LIGHTING off (bit 8 never set in the state word); 0x400 = glow (Glow type 1 / 2 only). A mask index with the
    pipe's user mask bit 0x20 (+0x254 = the display-list item's mask, GrOGLPipe::Draw 0x10e88190) sets the state bit 0x400 -> PrepOpenGLState 0x10e96380: glPolygonStipple(masks + idx * 0x80) +
    glEnable(GL_POLYGON_STIPPLE). An alpha != 0xff turns blending on (GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, 0x10e96418).
    Every pass keeps depth test + depth writes + glPolygonOffset(1, 1) (0x43 & the allowed mask +0x6c0); the scene's depth
    function is GL_LEQUAL (GrOGLPipe::Draw 0x10e88147), so the passes over the same triangles land.
  - **The draw items**: CallPipeOnList FUN_1801bcb90 draws the shaded scene through a GrSequence of display-list items
    (OglFactory::DspListItem(Mode, uint, ushort user mask, ...), built once by FUN_1801c11d0): render_cfg 3 -> the list
    {DAT_18099fec8, fee8, fde8, fe28}, render_cfg 4 -> {DAT_18099fea8, ff08, fe08, fe48}, indexed by the view +0x45a4.
    DAT_18099fea8 = four Mode 0 items with the masks 0xc, 0xa, 0x34, 0x32 (0x1801c5da6..0x1801c61b2). The mask bits
    (Draw(GrFace) 0x10e8a950, DrawTriangles, Draw 0x10e8ad00): 4 = triangles, 2 = lines, 8 = only faces with no
    highlight flag (vtable +0x188 & 3), 0x10 = only flagged faces, 0x20 = stipple allowed. So flagged faces are drawn after
    every other face and line, stippled; the other faces never are.
  - **InitStippleData** (0x180322020, a jump to FUN_1801c8440; called by DoShadeShaded / Outline / Wire / WireDimmed /
    WireHidden) with Glow type 0 (UsingGlowHighlighting 0x180329dc0 = StippleHighlight && DAT_18099fd9c && render_cfg 3 / 4;
    DAT_18099fd9c = registry GUI\Diagnostics "Glow type" 0..2, FUN_1801ce090, .bss 0; the user's hive has no such key):
    - mask 0 (0x1801c84a9..0x1801c8532) = the dwords {0, 0x22222222, 0, 0x88888888} x 8: row y mod 4 = 1 -> x mod 4 = 2,
      row 3 -> x mod 4 = 0, rows 0 / 2 empty (one pixel in 8); mask 1 (0x1801c8539..0x1801c85fc) = 0x3ff00ffc 0x3ec0037c
      0x3e80017c 0x1e000078 0x0e000070 0x030000e0 0 0 0 0 0x00c00300 0x00f00f00 0x00f81f00 0x00fc3f00 0x01cc3380 0x033c3cc0
      0x0ffc3ff0 0x0f7c3ef0 0x037c3ec0 0x01781e80 0x00700e00 0x00e00300 0 0 0 0 0x030000c0 0x0f0000f0 0x1f0000f8 0x3f8001fc
      0x33c003cc 0x3cf00f3c - no pass reads it;
    - list 0 (auto-highlight): {0,0,0,0, ff, 3} (the face lit in its own colour), {0,0,0,0x40, ff, 0} (flat black, alpha
      0x40), {auto_highlight_color rgb, 0x80, 0, 0} (flat, alpha 0x80, mask 0); glow: one pass {ahl rgb, ff, 0, 7};
    - list 1 (selected): {select_color rgb, ff, ff, 2} (lit in the select colour), {0,0,0,0xc4, 0, 0} (flat black, alpha
      0xc4, mask 0); glow: {select rgb, ff, 1, 7}. The colours are read when InitStippleData runs (Wd_colors).
  - **Which faces get the flags**: MaintainGrRenderSurface (0x180322560): visibility, render mode (render_cfg 1 -> 6, 2 -> 8 /
    0x17, 3 -> 1, 4 -> 3), SetGrRenderSelected(arg) (vtable +0x180, bit 2), SetGrRenderAutoHighlighted(the render is the
    auto-highlighted node DAT_1809a0c38's) (bit 1), SetGrRenderColor(colour; with glow the entity's own). **Corrected 2026-11-18
    (S-16)**: the first write-up took the flags from the per-entity loop FUN_18031f620 (Outline Shaded: skipped for surfaces;
    "Shaded: Selected from the entity") and from draw_ent's FUN_180229d90 (selected `(ent+4 & 4) == 1`, 0x180229f0f, never true; colour
    = the draw colour: hover ahl, selection select_color) - but FUN_18031f620 never reaches a surface in either shaded mode
    (render_cfg 3: display_ent_wireframe false; 4: bVar13), and every repaint FUN_1801dbc80 sets the flags again before it draws the
    GAF scene: FUN_18031f5c0 (0x1801dbeed) -> gl_Shade 0x1802252e0 -> FUN_1802298b0(0) -> MaintainGrRenderSurface(ent, render,
    **selected = the entity's selected bit**, colour = find_color(own, the selected bit stripped with StippleHighlight) = **the entity's
    own colour**), AutoHighlighted on the hovered node's render (MaintainGrRenderSurface's FUN_1802059d0 test, and FUN_1801dbc80 after
    FUN_1801bec50). The main GAF scene is drawn only inside FUN_1801dbc80 (callers of FUN_1801be830 / FUN_1801bcb90), so every frame
    shows these flags, in Shaded and Outline Shaded alike (formats/ui.md "Shaded vs Outline Shaded"). The look per flag state
    (GetStippleIdx 0x10e926d0: the lowest flag bit -> material 1 / 2 -> its stipple list; GetMaterialIdx 0x10e927c0: material 0 = the
    render's own UtRender):
    - hovered (AutoHighlighted), StippleHighlight: list 0 = lit in the own material with the flag bit stripped = **the entity's colour**,
      flat black alpha 0x40, flat auto_highlight_color alpha 0x80 through mask 0;
    - hovered + selected: list 0, the first pass with bit 1 stripped -> Selected left -> material 2 = **select_color** lit, then the
      same black 0x40 and auto_highlight_color 0x80 dots;
    - selected only: list 1 = lit in select_color, **flat black alpha 0xc4 through mask 0**;
    - config 4053 n (stipple index -1): no list, the face lit in material 1 (auto_highlight_color) / 2 (select_color) of the lowest flag.
  - **Ported** (scene.c `scene_srf_look` + the mesh shader's `flatc` / `stip` / `smask`, core_ui cui_overlay.c `cui_ent_hl`,
    config 4053 `cfg_stipple_hl`): solid_mode 1 (both shaded modes) as listed above; the flagged faces (hovered or selected) drawn after
    the others; mask 0 gl_FragCoord-indexed (the glPolygonStipple bit order), GL_LEQUAL for the passes. A picked surface counts as
    selected (ours, as before). Test: srf_scenes.txt srf_hl_* (step `srfhl`: look = autohl / selected / autohl-selected, -stipple).
    Before S-16 a hovered surface was lit in config 5000's colour and a selected one only recoloured (no dots) - corrected.
  - NOT DECODED / not ported: the translucent display (the pipe's alpha scaling +0x2f4 / +0x2f8), Glow type 1 / 2 (the glow
    shaders OglGlow1 / 2ShaderOp), meshes (GrPolygonalMesh), the frames between a draw_ent and the next repaint (FUN_180229d90's colour /
    flags would show only if the GAF scene were drawn without FUN_1801dbc80, which no caller does). Solids: next item.
- **Hover radius against wireframe (user decision SH-1, 2026-11-20, ours):** select_ent_univ (hover and click alike) lets any visible
  wire within sel_dist (17.4 px) beat the shaded face (candidates sorted by FUN_180203a70 = std::sort, first visible wins). On hover
  only, ours lets a wire win within 5 px (cui_sel.c SLD_HOVER_WIRE_PX / pick_sld_hover); clicks keep 17.4 px.
- **Shaded face highlight of solids** (2026-11-19, user report "when I mouse over solids it still doesn't highlight the surfaces"; dumps
  decomp/sldhl/: mccore_pump.c (PumpPreSelection, FUN_1804e50a0, FUN_1804e6250), mccore_mousemove.c (FUN_1804e55b0 = message 0x8032),
  mccore_gs.c (get_event's FUN_1804e9920, the idle click FUN_1804e4550, FUN_1804e0390, FUN_1804df190), mccore_selents.c (select_ents,
  SelectEntsOrderedSldMask), mcgeomsld_gaf1.c (drawAllSolids, sld_get_highlight_face_on_body_from_cursor, sld_pick_solid_from_cursor),
  mcgeomsld_gafsolid.c (FUN_18025a4a0 tag -> GrRender, MaintainGrSolid FUN_18025a620, FUN_18025a9c0, FUN_18025b140, FUN_180259810),
  mcgeomsld_pshilite.c (ps_hilight_edges, ps_unhilight_edges, ps_redraw_hilights, ps_reset_all_hilights, CreateNewGrSolid FUN_1802598d0),
  mcgeomsld_36fc0.c, gafgr_altrender.c + gafgr_vtslots.txt (GrFace / GrSolid SetAltRender / GetAltRender = vtable +0x180 / +0x188),
  callers.txt, mc_data.txt / mc_syms.txt, mc_seluniv.asm; earlier: decomp/mccore_autocursor.c, mcgeomsld_snap.c, mcgeomsld_hover.c,
  mastercam_acdlg.c, mastercam_selpre.c, mastercam_seluniv.c, mccore_dlg292.c).
  - **The flags are the surfaces' ones**: a GAF solid is a GrSolid (CreateNewGrSolid FUN_1802598d0) holding one GrFace per Parasolid face
    (list +0x70); the stipple passes read the face's GetAltRender (GrFace +0xc0 = vtable +0x188 & 3, the draw items' mask 8 / 0x10).
    GrSolid::SetAltRender (gafgr 0x10e72370) passes a changed flag to every face, so a flagged body = all its faces flagged. FUN_18025b140(tag,
    bit, on) / FUN_180259770(tag, on) find the tag's GrRender (FUN_18025a4a0: the body's GrSolid, or its GrFace for a face tag) and set
    the bit; FUN_180259770 sets bit 1 (SetGrRenderAutoHighlighted) and in the wireframe modes (render_cfg 1 / 2) also draw mask 3 + edge
    data (not ported: wireframe). The looks are the stipple lists of the item above (list 0 hovered, list 1 selected).
  - **Who sets them (hover)** - mccore FUN_1804df930 on every mouse move: idle (PumpPreSelection -> FUN_1804e50a0 case 0x8032 ->
    FUN_1804e55b0 -> FUN_1804df190 -> FUN_1804df930), select_ents (the same pump, mode 0x212) and point entry (get_event):
    (a) mfMODE & 0x7000 and an enabled-kind hit (get_event's solid modes) -> the solid tag; (b) render_cfg 3 (Shaded) and not translucent
    and sld_identify_from_cursor(.., highlight) hits -> the tag (needs the solid pick mask); (c) DrawAutoHighlight (when auto-highlight
    is on) with the current selection mask; then, if no entity is auto-highlighted, sld_identify_from_cursor(.., highlight) again.
    - **DrawAutoHighlight on a solid** (mastercam.dll 0x18031f290): FUN_18020d280 -> select_ent_univ; with shading on (MayBeHidden(3))
      its first call FUN_180207a70 ("SelectFace", mastercam_selpre.c) takes the shaded surface hit (gl_Hit_Surfs, mask 0x100) and then the
      solid under the cursor (mask 0x10000: sld_pick_solid_from_cursor(.., 1, true, ..)), the solid only when nearer the viewer (world_to_view
      z: surface z < solid z); that shaded candidate meets the wireframe candidates as the surface did. A hit SOLID_ID entity with
      **config 4037 "Solids by faces?"** = auto_highlight_solid_faces (mastercam.dll 0x18088522e, .data 1; the config dialog's key 0xfc5
      mccore_dlg292.c:74-75; the user's config y): `sld_get_highlight_face_on_body_from_cursor(cursor, solid)` (sld_select(cursor, 4) with
      the From back button forced off, the first face hit of that body; 0 -> FUN_180205990(1): nothing highlighted) ->
      SetAutoHighlightSolidsFace(face) -> FUN_180259770(face, 1): **that face** AutoHighlighted. 4037 off: the solid entity is the
      auto-highlighted node (DAT_1809a0c38) and MaintainGrSolid (FUN_18025a620, at sld_draw_solids) sets AutoHighlighted on its GrSolid
      when GetAutoHighlightEntity is this solid: **every face**.
    - **The solid pick mask** (GetSolidSelectionPickMask, mcgeomsld .data 0; set by get_event's solid modes FUN_1804e1340, sld_pick_one_ent =
      the allowed kinds less the Selection Bar buttons not checked, SelectEntsOrdered / DragOnEntity): sld_identify_from_cursor
      (mcgeomsld_snap.c:495) = sld_select with the mask, the first hit; a face hit becomes its body unless the mask has 4 (LAB_1800bd1c3);
      FUN_180099aa0(tag, type): a body (1) or face (4) tag flagged through FUN_180259770; at the repaint FUN_180098b20 draws a body / edge
      tag's topology as wire in select_color (FUN_180042a00) - a face tag gets nothing more. Idle: mask 0 -> (b) and the last call find
      nothing; only (c) highlights solids.
    So: **idle / general selection, shaded**: the front face of the solid under the cursor (4037 y), or the whole solid (4037 n), unless a
    wireframe entity within the aperture or a nearer shaded surface wins. **A solid selection with the Body / Face buttons** (the drive /
    check prompt): Shaded = the tag (Face on: the face; else the body, + its edges in select_color); Outline Shaded = (c) first (select_ents'
    mask 0x110100 takes solid entities: the 4037 rule), the tag only where (c) found nothing. **Select Target Body** (sld_pick_one_ent mask
    1, point entry: the auto-highlight is off, FUN_1804e11e0 TurnOffAutoHighlight) = the body tag. Wireframe edges win over solid faces
    only through select_ent_univ's candidate rule (they are candidates of (c); the tag paths (b) / last call erase the wireframe hover).
  - **Who sets them (selected)**: a face picked in a solid selection is kept in ps_hilight_edges' list (sld_sel_solid_surfs, solid
    chaining); ps_redraw_hilights -> FUN_180036fc0(tag, flag, colour -1): a face -> FUN_1800bc970(face, select_color, 0, 0) ->
    FUN_18025b140(face, 2, 1) = **Selected** (render_cfg 3 / 4 only; list 1), and its wire (sldFace_select_color) only when not shaded;
    ps_unhilight_edges clears it (FUN_18025b120(face, 0)), ps_reset_all_hilights clears every solid's flags (FUN_180259810). A whole
    solid selected (selection bit 4): MaintainGrSolid gives its GrSolid SetVisibility(1, render_cfg 4 ? 1 : selected ? 2 : 0) - the prop set
    index of the GrSolid's own list (built by FUN_18023a290 at CreateNewGrSolid) - and **no** Selected flag; that prop set's content is
    NOT DECODED. MaintainGrSolid's colour is the entity's own (sld_draw_solids passes ent +6; with Glow the select / ahl colour replaced by
    it).
  - **Ported** (core_ui cui_sel.c cui_hover_update / pick_entity `pick_sld_on`, cui_overlay.c `cui_sld_hl`, cui_chain.c `ms_sld_pick_mask` /
    `ms_face_picked`, cui_sldchain.c `sld_pick_part_face_front` / `sld_face_picked`; scene.c `draw_solid_mesh` / `gaf_face_draw` with the
    display mesh's face ranges (xt_mesh `fntri`, occt_brep_mesh_faces), cui_feat.c the bodies' ranges; config 4037 `cfg_sld_by_faces`):
    the rules above in the opaque shaded display (solid_mode 1, Shaded and Outline Shaded) for the part's solids (XT and imported OCCT) -
    the general selection (idle) and the drive / check prompt (Body / Face buttons) - and the solids made here as the Select Target Body
    tag (whole body); the selected faces of the drive / check prompt and of the solid chaining (list 1). The flagged faces are drawn after
    the solids' other triangles with the passes of the item above; "own colour" = this program's solid colour (config 5052, as the base
    draw - MaintainGrSolid's entity / face colours are not used by this program's solid display). The face under the cursor = this
    program's tessellation along the cursor ray (N13-3, as the drive prompt's face click). Test: solid_scenes.txt sh_hl_* (step `sldhl`;
    the shots' colour counts .px).
  - **Selecting a whole solid with no command running** (2026-11-19, coordinator answer to Q1; dumps decomp/sldhl/mccore_click.c,
    mcgeomsld_grsolid_build.c, mc_winpoly.c, mcgeomsld_inpoly.c): the idle pump's click (0x8030 -> FUN_1804e4550) with no solid pick mask
    -> FUN_1804dff70: the auto-highlighted entity (GetAutoHighlightEntity), else find_an_entity with the same mask -> FUN_1804e8d50 flips
    its selection bit 4 (FUN_1804e78f0). So a click on a shaded solid selects (or unselects) **the whole solid entity** - the same pick as
    the hover, whatever face config 4037 highlights. Ported: core_ui pick_entity_gs + the solids' bit 4 (cui_chain.c sld_sel_*: the bit
    sld_sel_selected_solid_surfs reads at the drive / check prompt), Qt MainWindow's idle click; Esc / sel_clear clears it
    (set_clr_sel_bits_all with 0x1f1fff); Analyze (F4) with exactly one selected solid and nothing else opens that solid's dialog.
    **Its look**: MaintainGrSolid (repaint, own colour) gives the GrSolid SetVisibility(1, render_cfg 4 ? 1 : selected ? 2 : 0); the
    GrSolid's prop sets are AddGrPropSets(obj, colour) (FUN_18023a290 -> FUN_180239cd0), whose set 2 differs in the line colour
    (select_color) - Shaded draws no solid lines, Outline Shaded uses set 1 - and no face flag was found (FUN_18023a290 sets Selected
    on a face only when FUN_180030a20(face), the hilite list). The selected-solid look is therefore **NOT DECODED**; decision
    (coordinator 2026-11-19): every face drawn Selected (stipple list 1, the existing select look). Window / polygon selection of
    solids (ent_in_polygon_view -> sld_in_polygon: sld_visible, not blanked, level mask; the body box's 12 edges all inside, else
    ps_tag_in_polygon on the rendered edges; ent_intersect_polygon -> sld_intersect_polygon = ps_tag_in_polygon == 0) is decoded but
    this program has no window selection in the general selection (only Window chaining, which takes no solids): not ported.
    Not ported: Delete of a selected solid (removing a part solid needs the part writer - mcam_saveops.c, another branch's file; the
    solid stays, still selected), Select All with solids (SelectAllMask's mask NOT DECODED), Transform of solids (the transforms take
    no solids), Ctrl+click (FUN_1804e4550: Ctrl sets lock mode 0 and starts no pick - the existing click ignores modifiers, unchanged).
    Tests: solid_scenes.txt sh_sel_*.
    **Fix 2026-11-19 (merge regression az_dbl_line)**: a wireframe candidate's depth point is the point on the entity at the cursor's
    parameter (select_ent_univ pt_on_ent_from_t(t) with t from t_on_line, decomp/mastercam_seluniv.c l.500-506) - pick_entity kept the
    segment's END VERTEX, so a long line lying on a solid's face (tramming-rod: the line's end 74 mm away, 42 mm deeper in view z than the
    face point under the cursor) lost to the solid, and its double-click opened the solid's dialog instead of the line's Analyze. Now
    the candidate point is the line's point at the cursor, and against a solid a wireframe candidate stays when that point is visible
    (IsPosVisible(pt, 1, -1, 1e-5), seluniv l.547: hidden only by a face nearer by more than |z * 1e-5 * 150|; cui_snap.c
    sld_pos_visible) - comparing the view z of the two different points failed for a line lying on a face in an oblique view.
    select_ent_univ's own resolution of listed wireframe candidates against a shaded one (FUN_18020f2f0 / FUN_180203a70) is not dumped.
    The surfaces keep their rule (wire wins when its view z >= the surface point's), with the corrected point. A double-click on the
    solid's face itself (no wireframe in the aperture): the first click selects the solid (FUN_1804dff70 -> FUN_1804e8d50), the
    double-click (0x802f -> FUN_1804e3a10 / FUN_1804e3af0) does not toggle again; this program then opens the solid's Analyze dialog as
    before (analyze_dblclick; how Mastercam's idle state turns the double-click into Analyze stays NOT DECODED). Tests: misc_scenes.txt
    az_dbl_line, az_dbl_solid, az_dbl_solid_face (misc_compare now keeps the "analyze solid" lines).
  - NOT DECODED / not ported: a whole selected solid's look (above), the
    translucent and wireframe displays (select_ent_univ's translucent solid pick l.842-866; FUN_180259770's draw mask 3 + edge data),
    the From back button of the solid selection, edge tags (mask 2) outside the solid chaining, faces of the solids made in this session
    (no face ranges: they are picked only as Select Target Body), get_event's solid modes (a) (no ported prompt uses them), the moment the
    drive prompt's highlight list is reset (here: shown while the prompt runs).
- **Shaded vs Outline Shaded** (S-15, 2026-11-18; dumps decomp/shade15/: handlers.c (the commands), repaint.c (the repaint's helpers,
  MaintainGrRenderSurface, FUN_180229d90), glshade.c (gl_Shade), gr_vis.c / gr_propset.c / gr_vt.txt / gr_mem.txt (gafgr GrRender /
  GrObject), callers.txt, refs.txt, f620.asm, mem.txt; S-16 / S-17: gr_push.c (GrPipe::Draw, CreateDfltProperties, UpdateProperties),
  gr_mat.c (GetStippleIdx / GetMaterialIdx / PrepTriangleState), ogl_vt.txt (GrOGLPipe vtable), srfrender.c (FUN_180136510,
  AddGrPropSets)):
  - **The commands** (mastercam.dll): the status bar's buttons (IDR_BCGP_IMAGE_STATUS_GROUP_5) post FT commands - OnStatusDisplayWireAll
    0x1804718a0 -> "OnShadeWire", OnStatusDisplayShadedOutlined 0x180471840 -> "OnShadeShadedOutline", OnStatusDisplayShadedAll
    0x1804717e0 -> "OnShadeShaded" (post_FT_command, module "Mastercam"); the View tab's buttons (layout.txt 53765..53775) are those FT
    commands. OnShadeShaded 0x180471490 / OnShadeShadedOutline 0x180471510 / OnShadeWire 0x180471660 = DoShadeShaded(1) 0x18046d440 /
    DoShadeShadedOutline(1) 0x18046d540 / DoShadeWire(1) 0x18046d680 + update_graphics. DoShadeShaded: gl_shading_on (gl_flags_on
    gl_shade_all, NotifyUserApp 0x27 when it was off), **render_cfg = 3, LastShadedMode = 3**, ps_del_lists, InitStippleData - no display
    list rebuild. DoShadeShadedOutline: render_cfg != 4 -> FUN_180130520(0) (clear the surfaces' dl nodes) ... FUN_180130af0 (rebuild),
    **render_cfg = 4, LastShadedMode = 4**. DoShadeWire: render_cfg == 4 -> the same clear / rebuild; gl_shading_on 0, render_cfg =
    (RENDER_CFG +8 & 4 ? 2 : 1), LastWireFlags = +8 & ~2 | 1 (Dimmed 0x18046d7d0: render_cfg 2, flags | 3; No Hidden 0x18046d8f0:
    render_cfg 2, flags & ~3). Check states (OnUpdateDisplay*): ShadedAll 0x1804724a0 render_cfg == 3, ShadedOutlined 0x1804724c0 == 4,
    WireAll 0x1804724e0 == 1, Dimmed / Hidden == 2 with +8 bit 2 set / clear. **OnShadeToggle** (Alt+S, 0x180471590): render_cfg 1 / 2
    -> LastShadedMode != 4 ? OnShadeShaded : DoShadeShadedOutline; 3 / 4 -> LastWireFlags bit 0 clear ? DoShadeWireHidden : bit 1
    clear ? OnShadeWire : DoShadeWireDimmed. **OnShadeTranslucentToggle** 0x1804715f0: only with gl_shading_on, flips
    gl_fulltime_translucent (kept through the wireframe modes); OnUpdateShadeTranslucentToggle 0x1804727d0: enabled with render_cfg > 2,
    checked = gl_fulltime_translucent.
  - **Persistence**: no config key - the user's mcamx.config has 8000..8006 / 8022..8034 and nothing for RENDER_CFG +0. LastShadedMode
    (0x1808a2838, .data **3**) is written only by DoShadeShaded / DoShadeShadedOutline and by mccore's ReadCfgFile, which copies
    render_cfg's mode into it (and RENDER_CFG +8 into LastWireFlags, .data 0) after reading the configuration
    (decomp/units/core_cfgcallers.c:254); render_cfg's .data mode is 4 (mcgeomsld export 0x1803b9c50, formats/extrude.md). Which
    DoShade* runs at start-up and whether the mode is saved anywhere else (registry, the part file) is NOT DECODED.
  - **What differs in the drawing** (both modes have gl_shading_on and gl_shade_all = 1, so every shaded-surface rule below holds):
    - **Surfaces' wireframe**: display_ent_wireframe 0x18032fed0 -> FUN_18032ff50 = `render_cfg == 4` under gl_shade_all. So in
      **Shaded** the repaint's per-entity loop FUN_18031f620 and the no-dl repaint FUN_1801d71d0 skip surfaces and draw_ent_nolist takes
      FUN_180229d90 (the GAF face only): **no surface lines at all**. In **Outline Shaded** the loop draws the surface's display-list points
      (the outline variant, FUN_18013a130 / FUN_18013a5e0) through FUN_180135ad0 **in surfaceEdgeColor** (0x18031f8fa..0x18031f925: class
      0x100 and render_cfg 4 -> bVar13 -> uVar14 = surfaceEdgeColor = mastercam.dll 0x1809a0b79, config **5054** "Surface edge color?"
      (colour dialog control 0x13be, decomp/mccore_sldchain_misc.c:54), .bss 0), set_gl_width(width, true, bVar13); case 8 of
      FUN_180135ad0: FUN_18013cf90 with surf_back_draw off in render_cfg 4. (Before S-15 this program drew that outline in the entity's
      colour - corrected.) dl_draw FUN_18032b420 (0x18032b5a2..) sends a surface to FUN_180229d90 in both modes (FUN_18032ff50 false, or
      FUN_18032ff40 = 1 and render_cfg > 2), never to FUN_180135ad0: a hovered / selected / chained surface gets **no line highlight**
      in either shaded mode (draw_ent 0x1803312e0 takes dl_draw with dl_is_on = 1; only its no-list branch draw_ent_nolist would draw
      the wire in render_cfg 4, FUN_18021e020). Before S-15 this program striped the surface's outline on hover / selection in Outline
      Shaded - corrected (cui_overlay.c ov_entity). **What the outline is** (S-17): the loop draws the node's records (FUN_180135ad0 case 8
      -> FUN_18013cf90: FUN_18013ea20 / FUN_18013edd0 hand out the polylines, each from a flag-0 record to the next), so in Outline
      Shaded it is the node's render_cfg 4 variant: an untrimmed surface its boundary lines (FUN_18013a130, the whole range as the
      spacing), a trimmed one **only its loops** (FUN_18013a5e0, decomp/chain_srfedge_dl2.c:75-85: render_cfg 4 and ent +0x6e bits 1 / 2
      clear -> return 1 right after the loops, FUN_1801395e0), unless +0x6e bit 1 or 2 asks for the flowlines too. A surface whose node
      is not built (+0x10 clear) goes to draw_ent_nolist(ent, the entity's colour) -> FUN_18021e020 (FUN_180238320 / FUN_180238ee0).
      Ported: scene.c build_surf_wire draws the cui_srfdl.c nodes (mcsrfdl.c, oracle-checked) in Outline Shaded, else mcs_wireframe in
      the entity's colour (before S-17: mcs_wireframe = FUN_180238ee0's loops + flowlines for a trimmed surface). A node keeps the
      variant of the mode it was built in (the DoShade* rebuild rules), as Mastercam's does.
    - **Solids' edges**: CallPipeOnList's draw sequence (FUN_1801c11d0): render_cfg 3 = DAT_18099fec8 = the display-list items of user
      masks **0xc and 0x34 only** (triangles: unflagged, then flagged + stipple); render_cfg 4 = DAT_18099fea8 = 0xc, **0xa**, 0x34, **0x32**
      (+ the line items); the other three render_cfg 4 lists (ff08 / fe08 / fe48) are render_cfg 3's (fee8 / fde8 / fe28) copied
      (FUN_1801bc480) plus one mask 0xa item. Mask bit 2 = lines. So **Shaded draws no edges** (the GAF solids' line sets), Outline Shaded
      does. The non-GAF sld_draw_solid (not used: UseGAFSolids = 1) agrees: its translucent outline pass (colour 0xc9) is `_render_cfg ==
      4` only, sld_draw_solids' outline pass `_render_cfg == 4` only.
    - **The GrRender of a surface** (MaintainGrRenderSurface 0x180322560): draw mask (vtable +0x1a8 = GrRender::SetDrawMask, +0x68; gafgr
      DRAW_FACES 1 / EDGES 2 / RADIALS 4 / VISIBLE 8 / HIDDEN / SELECTED 0x10 at 0x10fa46c8): render_cfg 3 -> **1 (faces)**, 4 -> **3 (faces +
      edges)**, 1 -> 6, 2 -> 8 / 0x17; SetVisibility (vtable +0xd0 = GrObject::SetVisibility 0x10ef7990: +0x61 = visible, +0x62 = the
      second argument) with render_cfg 4 -> **1**, else **selected ? 2 : 0**. **What the value does** (S-16): GrPipe::Draw 0x10f42250
      reads +0x62 through GetObjectVis 0x10f43670 as a prop-set index; a visible object with its own UtPropSetList (+8) takes that list
      (else the pipe's default list, GetDfltPropSetList 0x10f42f80) and, when 0 <= index < size, UtPropSetList::GetAt(index) is pushed
      (vtable +0x138 CreateDfltProperties 0x10e8e500, +0x140 UpdateProperties 0x10e8f400); no restore after the object. A surface's GrFace
      has its own list: FUN_180136510 builds it (GrFace(3) + AddTriangle only) and calls AddGrPropSets 0x18031da90, MaintainGrRenderSurface
      replaces it by SetGrRenderColor 0x180328970 (vtable +0x120) - both make the same **four prop sets** (cached per colour):
      0 = {UtLineStyle -1, UtLineWidth 1.4, UtAlpha 0xff 0xff 0x80, UtColor(colour)}, 1 = set 0 with UtColor(RENDER_CFG +0x12 = config 8027
      Outlined edge color), 2 = with UtColor(select_color), 3 = with UtColor(auto_highlight_color) + UtLineWidth 1.8; then
      UtRender(colour front, surf_back_color back, FaceMode 3) into **every** set (ReplaceOrAddProperty index 0x7fffffff). So the index
      changes only the LINE colour / width - the face's UtRender material and the alpha are the same in all four. UpdateProperties sets
      the highlight materials 1..7 only from props 0xb..0x11 (cases 0xb..0x11 -> pipe +0x4c0.. -> materials +0x780..), which these sets
      do not hold: the materials stay those of the view's prop set (FUN_1801ceca0). Lines of a GrFace: Draw(GrFace) 0x10e8a950 draws
      them only with draw mask bit 2 AND edge data (+0xb8); a surface's GrFace never gets edge data (only the solids' auto-highlight
      FUN_180259770 builds it). **So the value changes no pixel of a surface** in either mode (its line props are never used).
    - **The highlight flags are set by the same paths in both modes** (correcting the S-15 premise above, "In render_cfg 3 (Shaded) the
      repaint sets Selected from the entity"): (a) the per-entity loop FUN_18031f620 never reaches MaintainGrRenderSurface for a surface
      in either mode (render_cfg 3: display_ent_wireframe false; 4: bVar13); (b) draw_ent -> dl_draw / draw_ent_nolist -> FUN_180229d90:
      selected = `(ent+4 & 4) == 1` (never), colour = the draw colour - both modes; (c) **every repaint** FUN_1801dbc80 runs FUN_18031f5c0
      (0x1801dbeed, before the per-entity loop and before the GAF scene +0x45d0 is drawn by FUN_1801be830) -> gl_Shade 0x1802252e0 ->
      (gl_shade_color 1, not translucent) FUN_1802298b0(0): the shaded surfaces in two passes, the selected ones (ent+4 & 4) last, each
      MaintainGrRenderSurface(ent, render, **selected = the entity's bit**, colour = find_color(sel bits, own colour) with the selected bit
      stripped when StippleHighlight) - both modes; FUN_1801dbc80 then sets AutoHighlighted on the hovered node's render
      (FUN_1802059d0). The main GAF scene is drawn only inside FUN_1801dbc80 (callers of FUN_1801be830 / FUN_1801bcb90: FUN_1801dbc80,
      FUN_1801dadd0's +0x45d8-only path and glow passes, FUN_1801ce590), so when a frame shows the surfaces their flags are (c)'s: a
      selected surface Selected, a hovered one AutoHighlighted with its own colour - the looks under "Shaded face highlight (GAF stipple)"
      above, in both modes (S-16, ported).
  - **Ported** (scene.c `shade_cfg` / `scene_shade` / `scene_shade_toggle` / `scene_translucent_toggle` / `scene_render_cfg`, mainwindow.cpp
    status bar + View tab + Alt+S / Ctrl+T, cui_srfdl.c, config 5054 `cfg_srf_edge_color`): Shaded and Outline Shaded as two modes
    (solid_mode 1 / 2 = shading on, opaque / translucent; shade_cfg = the render_cfg 3 / 4 = LastShadedMode); the status bar's Outline
    Shaded button enabled, its check states and the Translucency button's enabled state as decoded; Alt+S from wireframe to the last
    shaded mode; translucency only with shading on and kept through wireframe; Shaded: no surface lines, no solid edges; Outline
    Shaded: the surfaces' outline (their display-list nodes: a trimmed surface's loops only) in config 5054; both: the decoded face
    highlight (S-16) and no line highlight on a hovered / selected surface; the surfaces' display-list nodes rebuilt
    on the DoShade* rules above and the refine rebuild skipped in render_cfg 3 (picking in wireframe after Outline Shaded -> Shaded ->
    Wireframe uses the outline nodes, as Mastercam's would). Start-up: Outline Shaded (ours, as before). Tests: srf_scenes.txt
    srf_hl_sh_* / srf_hl_osh_* (`shade:3|4`, `mcfn:OnStatusDisplay*`, the `srfhl` line's cfg, the shot's face / edge pixels).
  - NOT DECODED / not ported: the Dimmed / No Hidden wireframes (render_cfg 2) and so Alt+S's
    LastWireFlags choice (plain Wireframe here), the start-up mode and its persistence, set_gl_width's third argument (the outline width
    rule), the translucent display's alpha, Glow types.
- **AutoCursor snap** (`geo_snap`, core_ui/cui_snap.c, moved from mcamui.c): the decoded pass order of FUN_1804e1bb0 (decomp/mccore_autocursor2.c:381-800):
  1. **Tangent** (dl_search_fast_tpn, decomp/mastercam_dlsearch_tpn.c): needs the rubber-band anchor; with a line-like
     rubber band (types {0,17,35}) lines are refused (FUN_180131c50:604-609); never on the anchor's own entity
     (dlsearch_tpn:204-205). Pre-check: each angle (anchor->cursor drag, the tangent at the eval point) is folded to
     [0,pi] (exact 0 / pi -> 0, strictly within 1e-6) and the plain difference must be under sel_dist / radius
     (FUN_180131c50:651-699; for line entities with an arc-like rubber band the tolerance is 1 degree - not reachable
     here); the snap point is the exact tangent point from the anchor (tang_ent_thru_pt - not dumped; the tangent
     point nearer the cursor's closest point here). No distance re-test.
  2. **Feature points** (dl_search_fast, decomp/mastercam_dlsearch.c): point entities -> endpoints -> midpoints (arc:
     the mid-angle point) -> quadrants -> arc centres, aperture sel_dist * 0.5 (dVar6), each visible. Points and
     ends: the nearest (local_d078). Midpoint, quadrants and centre are an entity's numbered markers: the lower number wins at any
     distance, the same number by distance, and none beats an end (rank local_d098; mastercam_dlsearch.c:817-935, asm 0x180133c1e-39;
     corrected 2026-12-16, formats/drill_sort.md 14 - "one running distance for every kind" was wrong). ONLY WHEN NO
     feature hit (dlsearch:963,1256-1258): **intersections** of the two entities closest to the cursor
     (intersect_ents, decomp/mccore_inters.c: carrier intersection, no segment / sweep clamping in the search phase,
     the hit nearer the midpoint of the two closest-approach points; conics / solids excluded). Checkbox Intersect 337.
  3. **Origin**: the C-plane origin at the FULL sel_dist.
  4. **Temporary Center Point** (FUN_1807083e0 -> CalcAutoCursorTemporaryCenterPoint, decomp/mccore_tempmid.c:138-242):
     the centre of the bounding box of all displayed geometry (EntityMinMax per entity; arc extrema via the in-sweep
     quadrant points here); registry-persisted (ACTmpCtrPntActive) and force-enabled during point entry
     (mccore_getevent.c:100-104); always on here during picks (the registry default is NOT DECODED).
  5. **Temporary Midpoints** (mode 0x1A, checkbox 360): two captured slots, offered in slot order, first within
     sel_dist*0.5 wins (mccore_autocursor2.c:610-640). Capture = the **N** key during point entry (opmanres string 360
     "Temporary Midpoi&nts" -> the letter after '&', FUN_1800f44f0 decomp/mastercam_acpk.c), with the toggle / promote
     semantics of FUN_18001baa0 (decomp/mccore_tempmid.c:705-765: capturing a stored point removes it, a new one takes
     a free slot else overwrites the first); cleared when a point-entry command ends (FUN_180708450 via
     mccore_getevent.c:105-107). The original's third "live" slot and its hover tracking are NOT DECODED (not ported);
     here the capture point is the midpoint of the entity under the cursor via pick_entity (ours).
  6. **Perpendicular** (dl_search_fast_tpn do_p, FUN_180131620): the drag direction within sel_dist /
     |anchor->cursor| radians of the in-plane normal (CplaneZ x curve_tangent, :812-816) at the eval point - the
     anchor's own entity is evaluated AT THE ANCHOR (dlsearch_tpn:214-218), any other at the cursor's closest
     point; same [0,pi] fold + plain difference as the tangent pass (:792-844). Then, by param_6 (disasm
     0x180135264: the 6th stack arg = the anchor-entity compare; the solids path passes 1): on the anchor's OWN
     entity the snap is anchor + normal x the drag DISTANCE on the side nearer the cursor (:845-876; the side
     test compares the DIRECTED normal and anchor->cursor angles with a plain difference, no wraparound - the
     original's quirk), so dragging at ~90 deg to the previous segment snaps to exactly perpendicular and keeps
     the length; on any other entity it is the foot of the perpendicular from the anchor
     (createLinePerpToAnEntity + proj_pt_on_ent, :878-889). No distance re-test either way.
  7. **Grid** (sel_grid_search).
  8. **Horizontal / Vertical** (mode 0x19, checkbox 359; FUN_1804e1bb0:558-606): rubber-band types {0,17,32,35}, view
     coordinates at the anchor's depth, H = (Cx, Ay) preferred when |Cy - Ay| <= sel_dist, else V = (Ax, Cy); C-plane
     not edge-on (|dot(CplaneZ, viewZ)| > 1e-10; tangent / perpendicular use the SIGNED dot).
  9. **Nearest** (dl_search_fast_tpn do_n): the closest point on a line / arc within sel_dist * 0.5 (no helper, no
     anchor interaction, dlsearch_tpn:233).
  The tpn passes share one search (dl_search_fast_tpn @ 0x180134ba0): DL mask 0xC8E (no point entities), eligibility =
  cursor within sel_dist*0.5 of the closest point OR the entity is the anchor's (find_an_entity with mask 0x8E; via
  pick_entity here); the winner is the eligible candidate whose SNAP POINT is nearest the cursor in 2D (ties keep the
  earlier entity; the first eligible candidate is taken unconditionally - the running best starts at ~1e38,
  dlsearch_tpn:104-105,235-260). The anchor modes are gated on the command's rubber-band type (the init_rubber_band
  argument; masks: tpn {0,17,35} = 0x800020001, H-V {0,17,32,35} = 0x900020001, tangent also allows the arc-like
  {5,6,8,18,20} = 0x800160161). Per command (2026-10-20): Line Endpoints = 0 freeform / multi-line, 35 the +0x33
  mode, 17 a locked length, 16 a locked angle, 32 the arc-tangent drag (sketcher_line_1.c:2996-3028, 2321-2341; only
  0 is mapped here); the arc commands' types (Circle Edge Point 5 / 6, Circle Center Point 8 / 12, Arc Polar 20 / 8,
  Arc Endpoints / Arc 3 Points 18, Arc Tangent 10 - the init_rubber_band calls in sketcher_arc_*.c) enable only the
  tangent pass with the arc-rubber-band mechanic (anchor at rubber_band + 0x70, the reference direction rotated 90
  deg, perpendicular-foot result - FUN_180131c50:611-718), whose anchor semantics are NOT DECODED, so they get no
  anchor modes; Line Parallel / Perpendicular / Bisect set no rubber-band type in their decompiles. **Angular** (mode 0x18, checkbox 352 + degrees edit 289) is
  NOT in the pass function: the rubber-band consumers apply it (decomp/mccad_lines_helpers.c:1240-1300,
  FUN_18018f1b0): with an anchor and no snap hit, round the anchor->cursor angle to the step (half away from zero),
  keep the length; Ctrl suppresses; planar-in-Z only (|dz| < tol_exref - its value is NOT DECODED, 1e-6 here). mcamui:
  `geo_ang_snap`, gated on the Line command. The step is clamped to [1e-6, 90] degrees and made absolute by the dialog
  (mastercam_acok.c:30); the original's default step is NOT DECODED (1.0 here - ours).
  A snapped point gets `draw_fast_marker` (0x180331460): an axis-aligned square, half-size sel_dist * 0.15 view units,
  colour 15 (8 on a white background), width 1 - mcamui draws it in view space from vmat rows (plain colours, not XOR
  - ours); the grid-only snap keeps this program's cross marker (ours). Per-snap cursor glyphs (opmanres cursors
  261-714) are not ported (the OS cursor stays).
- **AutoCursor Settings** (FT command 3340 -> doAutocursorDlg -> opmanres dialog 779, layout from
  exports/opmanres_dialogs.tsv): two checkbox columns (Origin 333 / Center 334 / Endpoint 336 / Intersect 337 /
  Midpoint 339 / Quadrant 343 / Point 341; Angular 352 + edit 289 / Tangent 345 / Perpendicular 347 / Nearest 350 /
  Horizontal-Vertical 359 / Temporary Midpoints 360), Enable All 537 / Disable All 539, "Default to Fast Point mode"
  357, "Enable power keys" 362, OK (FUN_1800da800 commits) / Cancel / Help. Mode index <-> checkbox (fast_data arrays
  at +0x2A, decomp/mastercam_acinit.c / mastercam_acok.c): Origin = 1, Center = 2, Endpoint = 3, Intersect = 4,
  Midpoint = 5, Point = 6, Quadrant = 9, Tangent = 0x15, Perpendicular = 0x16, Nearest = 0x17, Angular = 0x18,
  H-V = 0x19, Temp Midpoints = 0x1A. mcamui: `show_acset` in draw_key_windows; all but Fast Point 357 / power keys 362
  are enabled (those two stay greyed); Enable / Disable All act on the ported ones (ours); the flags are session-only.
  [Superseded 2026-12-12 / 13: fast_data is the CFastData object (ctor mccore FUN_1804de710, registry "Auto Cursor" read
  FUN_1804e2bf0 / written FUN_1804e6af0, decomp/acbar/mccore_acreg.c) - defaults in cui_snap.c ac_snap and "AutoCursor bar"
  "Defaults"; 357 and 362 are live; the registry persistence itself is not ported (session-only).] Entry points here: the
  keymap (doAutocursorDlg) and the AutoCursor bar's Config button (see "AutoCursor bar"); the Screen config page button 9017
  is not ported.
- **Power keys** (FUN_1800f73c0, decomp/mastercam_acinit.c:180-367): with Fast Point off / on the typed-coordinate
  handling differs (not ported - no AutoCursor bar). The key letters come from the opmanres strings after a '&'
  (FUN_1800f44f0, decomp/mastercam_acpk.c): 3329-3335 + 3341 = "&Origin" O / "Arc &Center" C / "&Endpoint" E /
  "&Intersection" I / "&Midpoint" M / "&Point" P / "&Quadrant" Q / "Alon&g" G (command ids 0xA042-0xA04A, 0xA04E at
  DAT_180864980; 3336-3339 "Nearest" / "Relative" / "Tangent" / "Perpendicular" have no '&' = no key), and the 14th
  (string 360) is the Temporary Midpoints capture key **N** (ported, see above). NOT PORTED: the one-shot override /
  lock machinery behind the keys (FUN_1800ecc80, the AutoCursor_*_Lock commands 0xA042 lock variants, the override
  drop-down commands 3329-3374), Fast Point mode (357 / SetFastPointDefault, FUN_1807083e0's pass is the Temporary
  Center Point instead).
- **AutoCursor on solids** (2026-10-21; decomp/mcgeomsld_snap.c = mcgeomsld.dll sld_search_fast / ps_select /
  sld_select / sld_identify_from_cursor / sld_pick_*_from_cursor + sld_solid_extents etc., decomp/mccore_proj2d.c =
  mccore proj_2d_pt_to_curve / dist_to_finite_line / proj_iso_pt; with mastercam_dlsearch.c, mastercam_dlsearch_tpn.c,
  mccore_autocursor.c / mccore_autocursor2.c). There is NO separate solid pass: solids are display-list nodes (type
  0xe) inside the same passes as wireframe, and the snap point is returned like any other (FUN_1804e1bb0 writes the
  p_3d at param_3 + 0x5390, mccore_autocursor2.c:476-490 - so a solid vertex gives its own Z to the Linking page's
  Depth / Top of stock pick, point_proc_assoc in mccore_tp_select_depth.c:79).
  - **Where it is not**: sld_identify_from_cursor with psHit types body 1 / edge 2 / face 4 (corrected 2026-10-21, see
    "Solid selection hover highlight") and the mfMODE bits 0x1000 / 0x2000 / 0x4000 (mccore_autocursor.c:51-63,
    FUN_1804df930) is the mouse-move solid HOVER highlight of entity selection (it ends in EraseAutoHighlight /
    sld_search_fast_hilite), not the point snap; the dataentr_ep
    branch for ent type 0x10000 (sld_pick_endpoint_from_cursor / sld_pick_point_along_edge, mccore_inters.c:322-334)
    is the manual "Endpoint" data entry, not the AutoCursor.
  - **The edge pick** (ps_select 0x18004fbd0, mcgeomsld_snap.c:3-430): PK_BODY_pick_topols along the cursor ray (the
    cursor mapped at view depth 0 and +-10000 m, map_cursor_to_3d), maximum edge distance 10 / get_x_scr_scl = **10 px**
    (:229; get_x_scr_scl = view +0x768 = pixels per unit, mastercam_acsave.c:2347 / mastercam_viewrot.c:332), edges kept
    when their distance <= that (:349), at most 30 (0x1e); per hit psHit +4 = the edge tag, +0x10 = the edge's point
    nearest the ray, +0x28 = its distance from the ray's start in front of the view = the depth order. A body is only
    tried when the cursor lies in its view-space box +-10 px (FUN_1800cd000 / sld_solid_extents = the 8 corners of the
    body box through GetGView) - a pure cull, nothing within 10 px is lost. Back-faces button
    (GetSolidSelectionBackButtonChecked, flips the ray) not ported.
  - **Feature pass** (dl_search_fast -> sld_search_fast 0x1800c7bf0 for each solid node, mastercam_dlsearch.c:213-224;
    mcgeomsld_snap.c:1163-1650): the body's edge hits ordered front to back (:1316-1370), and per edge (the loop ends at
    the first edge that gives a hit, :1391-1392): PK_EDGE_ask_geometry (:1393: curve, class, the two vertex positions,
    the interval) -> **Endpoint** (fast_data[3]: the start vertex, then the end vertex when strictly nearer, :1403-1460),
    **Midpoint** (fast_data[5]: PK_CURVE_eval at (t0 + t1) / 2, :1461-1492), **Quadrant** (fast_data[9], circles - class
    0xbba - only: t = 0, pi/2, pi, 3pi/2 inside the interval, :1495-1550), every candidate IsPosVisible(item 2); the
    edge's nearest one is accepted when < sel_dist * 0.5 AND < the pass's running best (shared with the wireframe
    candidates, param_9 = local_d078) AND its mode is on (:1553-1556, 1601-1616: snap kind 3 / 5 / 9, the point in
    model units = Parasolid metres x 1000 or x 39.37). Else, for a circle edge, **Center** (fast_data[2]): when the
    edge's ray point (psHit +0x10) is within sel_dist * 0.5, nearer than the best and visible, the snap is the circle
    centre (PK_CIRCLE_ask, kind 2, :1557-1600). Then the next edge. The two front-most distinct edges (param_11) are the
    body's **intersection** candidates when it gave no feature hit and Intersect is on (mastercam_dlsearch.c:230-260:
    ps_edge_to_mc_curve_struct, proj_2d_pt_to_curve, < sel_dist * 0.5, IsPosVisible(2)); intersect_ents then takes the
    two closest curves (wireframe or edge) exactly as for wireframe, a solid's curve copied in for its ent
    (mastercam_dlsearch.c:1263-1400, kind 4).
  - **Tangent / Perpendicular / Nearest** (dl_search_fast_tpn, mastercam_dlsearch_tpn.c:296-367): only when the pass
    found nothing on wireframe: sld_select(cursor, 2 = edges, hits, 1) (0x1800c93a0, mcgeomsld_snap.c:1654-1990: every
    visible body, ps_select, edges whose point nearest the cursor - dist_to_finite_line + t_on_line, t NOT clamped - is
    hidden (MayBeHidden(2) + IsPosVisible(2)) dropped, then sorted by depth, edges first) and ONLY ITS FIRST EDGE:
    ps_edge_to_mc_curve_struct, proj_2d_pt_to_curve (mccore_proj2d.c: a line = the distance to the FINITE segment,
    the carrier parameter unclamped) < sel_dist * 0.5, eval_curve at that parameter, then FUN_180131c50 (tangent: a
    line with a line-like rubber band is refused, :604-609), FUN_180131620 with param_6 = 1 (the solids path, disasm
    0x180135264: anchor + normal x the drag distance), else Nearest (the point itself); the snap point IsPosVisible(2).
  - **IsPosVisible** (mastercam.dll 0x1802064a0, dlsearch_tpn.c:899-962) on every candidate (item 1 wireframe, 2
    solid): when MayBeHidden (0x180206ad0: render_cfg 3 / 4 = shaded and not (translucent selection + full-time
    translucent), or render_cfg 2 without bit 0 of +8) the face under the point's screen position (FUN_180207a70 ->
    sld_pick_solid_from_cursor) hides it when it is in front by more than |z * 1e-5 * 150| (z = the point's view depth).
  - Marker: the same draw_fast_marker square as any snap (FUN_1804ea8a0 also draws the snapped entity in the select
    colour - draw_ent_forced for wireframe, sld_search_fast_hilite for a solid edge; neither is ported, as before).
  - **Ported** (core_ui cui_snap.c geo_snap; edges from solid25.c `body_brep_edges`, kept by `ac_solids_set` from
    bodies_show): this kernel's bodies are Z slabs of polygon regions, so the Parasolid edges are rebuilt (ours): the
    outlines of the up / down cap faces at each slab height plus the vertical edges where the wall normals turn by more
    than EDGE_DEG (= what body_edges draws), merged through vertices where exactly two segments continue in line (one
    edge across stacked slabs / collinear splits), runs through horizontal vertices turning by < EDGE_DEG = a faceted
    curve (`curved`). Feature pass: Endpoint / Midpoint of the edges within 10 px, front to back, first edge with a hit
    per body, after the wireframe (display-list order), one running distance with the wireframe features; intersection
    candidates (straight edges in an XY plane); the tpn fallback (Perpendicular param_6 = 1 / Nearest) on the first
    visible edge; IsPosVisible for solid_mode 1 (shaded, opaque) against the slab bodies (body_hit). Changed for
    wireframe too (decoded, both apps): the feature pass is nearest-wins over all kinds (was: kind first), intersection
    candidates need sel_dist * 0.5 + visibility, and IsPosVisible(1) applies to the feature / tpn / intersection
    candidates when solids are shown shaded.
  - **Point picks and the cursor** (fix 2026-10-22, user report: the Linking "..." and the Extrude direction picks did not
    snap): the AutoCursor searches around the CURSOR (FUN_1804e1bb0 / dl_search_fast take the cursor position, ps_select
    maps the cursor at view depth 0 and +-10000 m - map_cursor_to_3d); geo_snap here re-projected the world point it was
    handed, the cursor on the construction plane (scene_pick), which is NOT the cursor when the view looks along that plane
    (Front / Back / Side views: the ray never meets it, so the search ran at the bottom of the view) - every click / hover
    now searches around the mouse (geo_snap_ptr: mcamui handle_click, Qt viewClick, geo_cursor_update, geo_click). And
    the AutoCursor marker (draw_fast_marker) ran only for the wireframe commands: the point picks that run point_proc /
    get_event with the AutoCursor (Linking "..." tp_select_depth -> point_proc_assoc, Analyze's new position, Stock Setup
    Select origin / corners, the Extrude panel's AutoCursor / direction picks) now snap and draw the marker on every mouse
    move (cui_snap.c pp_hover). A missed click still gives the construction depth. Not changed: the unsnapped
    construction-plane point in a view along the plane (NOT DECODED for this Top-only Cplane), the Alt+F12 rotation
    centre's hover (its click snaps the same way), a click where a wireframe line lies under a solid vertex in the Extrude
    direction pick takes the line (the event order of mask 0x4003 is NOT DECODED). Tests: solid_scenes.txt ss_lk_*,
    ss_ex_dir_*, ss_ex_autocursor_front, ss_wire_pt_front; stockplanes_scenes.txt st_corner_*_snap_front.
  - **Round edges** (2026-10-21, formats/extrude.md 4.9): the bodies made here now carry their chains' arcs, so
    body_brep_edges returns circle edges (`BEdge.arc` 1 = arc between two vertices, 2 = ring edge without vertex; centre,
    axis +Z, parameter 0 along +X, interval t0 .. t1 with t0 in [0, 2 pi)). geo_snap gives them the decoded circle-edge
    passes: feature pass Endpoint (the vertices; none on a ring edge - PK's ring-edge ends NOT DECODED), Midpoint at
    (t0 + t1) / 2, Quadrants at t = 0, pi/2, pi, 3pi/2 inside the interval, else the Centre fallback (the edge's
    point nearest the cursor within sel_dist * 0.5, nearer than the best, visible -> the centre, snap kind 2); the
    intersection candidates use the true arc (ge_arc); the tpn fallback evaluates the true arc (nearest point on the
    bounded arc in the view, dist_to_arc not dumped), with Tangent (FUN_180131c50 on a circle edge: no own-entity
    exclusion on this path), Perpendicular (param_6 = 1) and Nearest. Visibility of a point of a round edge is tested
    where the facet polygon lies at the same angle (the faces are faceted here, ours). Tests: tools/tests/solid_scenes.txt
    ss_cyl_top / ss_cyl_link / ss_cyl_click_quad / ss_cut_hole / ss_cut_through.
  - **The part file's solids** (2026-10-21, formats/xt.md "Edges"): their LINE / CIRCLE edges are read from the XT
    (xt_brep_edges) into the same BEdge form (cui_snap.c `part_edges_sync`: one edge set per solid after the Extrude
    bodies) and take every pass above; IsPosVisible also tests the part's display mesh (`part_hit`). Note (decoded
    rule, visible on parts whose wireframe lies on the solid's edges): a solid candidate must be STRICTLY nearer than
    the running best of the pass (shared with the wireframe, sld_search_fast :1553-1556), so on a wireframe arc lying
    on a circle edge the equal-distance solid Quadrant / Midpoint is refused and the circle's Centre fallback (the
    edge's ray point, nearer than the wireframe point) wins - solids are searched after the wireframe here (the
    display-list position of a part's solid among its entities is not tracked). Tests: ss_part_bracket4 /
    ss_part_nakto / ss_part_link (copies of the user's parts).
  - NOT PORTED / NOT DECODED on solids: faceted runs of unknown geometry (drafted bodies: end vertices only), Tangent on
    straight edges (refused anyway), Perpendicular on a vertical edge (CplaneZ x
    tangent = 0; FUN_180130980 on a zero vector NOT DECODED), intersections with vertical edges or between curves in
    different Z planes (intersect_ents' 3D path not dumped), PK_BODY_pick_topols' own hit order and its 30-hit cap
    (all hits kept, sorted front to back), the back-faces button, MayBeHidden with translucent solids
    (gl_translucent_selection's default NOT DECODED: no hiding in solid_mode 2), the snapped solid edge's highlight
    (sld_search_fast_hilite / FUN_1804ea8a0), part-solid edges on curve classes other than LINE / CIRCLE.
- **Solid selection hover highlight** (2026-10-21; decomp/mccore_autocursor.c = mccore FUN_1804df930, decomp/
  mcgeomsld_snap.c sld_identify_from_cursor, new dump decomp/mcgeomsld_hover.c: FUN_180099aa0 / FUN_180098b20 /
  FUN_180259770 / FUN_1800bc970 / FUN_180042a00 / FUN_18004e540, the selection-bar handlers, FUN_1800a44c0,
  sld_pick_one_ent, mccore FUN_1804e1340 / FUN_1804e15b0):
  - **Hit kinds** (psHit +0): 1 = body, 2 = edge, 4 = face. get_event's mode bits map to the solid pick mask in
    FUN_1804e1340: 0x1000 bodies -> mask 1, 0x2000 faces -> mask 4, 0x4000 edges -> mask 2 (+ the edge entity mask
    when 0x400000 is in the second word); sld_identify_from_cursor turns an edge whose curve fails the edge mask into
    its body when mask & 1, a face into its body when !(mask & 4); cursors 8 / 0x10 / 0x20 (body / edge / face).
    (Earlier notes said "face 1 / edge 2 / vertex 4": there is no vertex kind.)
  - **When**: FUN_1804df930 (every mouse move of point / entity input): (a) mfMODE & 0x7000 and a hit of an enabled
    kind (0x4000 edge, 0x2000 face (hit 4), 0x1000 body (hit 1)) -> EraseAutoHighlight (the wireframe hover goes), the
    solid hit stays highlighted; (b) else render_cfg == 3 (not full-time translucent) and a hit -> the same; (c) the
    wireframe auto-highlight (DrawAutoHighlight) as before; then, only when no wireframe entity is highlighted,
    sld_identify_from_cursor(.., highlight = true): a hit becomes the highlighted tag (FUN_180099aa0 + a repaint),
    no hit clears it. Every one of these needs the solid pick mask (GetSolidSelectionPickMask, mcgeomsld data
    0x1803e80ec = 0 in the image): it is set only by get_event with mode bits 0x7000 (FUN_1804e1340, restored after),
    sld_pick_one_ent (restored after each event), SelectEntsOrdered / DragOnEntity and the Selection Bar's solid
    buttons (OnSolidsSelectBody / Face / Edge, enabled only while such a selection is active - OnUpdateSolidsSelect*).
    So in **plain idle, point entry and chaining** (no solid selection; the chaining dialog's Solids button 351 is not
    ported) the mask is 0 and nothing on a solid is highlighted **through the pick mask**. (Corrected 2026-11-19: in the idle general
    selection the solid ENTITY is a DrawAutoHighlight candidate and config 4037 highlights its face - "Shaded face highlight of solids".) The one solid
    selection this program has is the Extrude panel's **Select Target Body** (sld 857, sld_pick_one_ent with mask 1 =
    bodies; FUN_1800a44c0 checks the Bodies button): hovering a body highlights it (hit type 1).
  - **Drawing** (sld_repaint_hilite_ents -> FUN_180098b20 for the highlighted tag): type != 4 -> FUN_1800bc970(tag,
    auto-highlight colour) fills a FACE in the auto-highlight colour (shaded render_cfg 3 / 4 only; a body is no face:
    nothing) and FUN_180042a00 draws the topol as wire (FUN_18004e540 render mode 1 -> PK_TOPOL_render_line) in the
    **select colour** (config 5033): a body = its edges in the select colour. No set_gl_style in the path - so not the
    FUN_180135ad0 stripes; no set_gl_width (the current width - NOT DECODED). Faces / bodies also get
    FUN_180259770 -> SetGrRenderAutoHighlighted on the GAF render object (its look = gafgr's stipple list 0, decoded under
    "Shaded face highlight (GAF stipple)"; for solids not ported).
  - **Ported** (core_ui, both apps): `sld_hover_body` (cui_sel.c cui_hover_update: while ex_mode && ex_pick == 2 the
    front body along the cursor ray, ex_pick_body = sld_select of bodies), drawn by build_overlay (cui_overlay.c) as
    the body's edges (body_edges) in config 5033's colour at the overlay's width. Test: tools/tests/solid_scenes.txt
    ss_hover_target (+ ss_hover_idle / ss_hover_chain: no solid highlight), `sldhover` dump step.
  - Solid chaining (2026-10-22, formats/chaining.md "Solid chaining"): FUN_1800c2da0 sets the pick mask (6 / 4 / 2)
    around read_cursor_pos, so while the Chaining dialog is in Solids mode the edge under the cursor is drawn in the
    select colour (core_ui cui_sldchain.c sld_hover_update / sld_overlay; the wireframe hover is off there).
  - NOT DECODED / left out: the GAF AutoHighlighted face / body look, the highlight width, face picks outside solid
    chaining (Trim to faces is not ported), the cursors 8 / 0x10 / 0x20, the
    part file's solids as targets (this kernel cannot modify them: ex_nvis), FUN_180073f60's list mode.
- NOT DECODED / not done: the power-key overrides + locks (only the N capture key is ported), the
  AutoCursor override drop-down, the Selection Bar (only its Select body / Select face buttons are ported, in the status bar during
  a 3D op's drive / check prompt: formats/surface_selection.md 6 "N13-8 / N13-9"), solid face / edge hover picks (sld_identify_from_cursor), the solid
  items listed under "AutoCursor on solids", splines / conics (no such entities here), arcs in non-XY planes for the
  tpn / intersection passes.

## Fast Point, panel access keys, key order (decoded 2026-12-12; tutorial video bs5zE-IUq14, Mastercam 2020 - guide only)
Ghidra dumps of this pass (scratch, not committed): mastercam.dll FUN_1800f0600, FUN_1800f4d80, FUN_1800f32b0, FUN_1800f0720,
CFastPointDlg FUN_180151b90 + vtable, FunctionPanelDialog::ProcessAccessKey (0x180188fc0); mccore parse_pnt (0x1806f3580), FUN_1806f3070,
Calc (0x1806f14d0); mccad FUN_1800df740 / FUN_1800df830. Already in the tree: decomp/mastercam_acinit.c FUN_1800f73c0,
decomp/align/mc_strrefs.c FUN_18026ad90, decomp/getevent/mccore_getevent_msgs.c FUN_1804e3b90, decomp/rubber/rb.c.
- **Key order** (the main frame's PreTranslateMessage FUN_18026ad90, mc_strrefs.c:99-160, every WM_KEYDOWN not kept by its focus
  exclusions): (1) the AutoCursor bar's FUN_1800f73c0, (2) FunctionPanelDialog::ProcessAccessKey, (3) VK_DELETE -> post
  `delete_entities` (unless the focus is in an MCDialogBar with +0x8a4 set), then Space with no edit focus repeats the last Recent
  Function, Esc / other keys are posted as 0x802a / 0x802b.
- **Fast Point** (FUN_1800f73c0): only while a point is asked for (mfMODE & 1, PointSelectionActive, RelativeSelectionActive), with
  Alt, Ctrl and Shift all up and not EmIsEditMode. The numeric pad 0x60-0x69 = '0'-'9', VK_OEM_MINUS / VK_SUBTRACT = '-', VK_OEM_PERIOD
  / VK_DECIMAL = '.'. With fast_data[10] ("Default to Fast Point mode", settings checkbox 357; 1 from CFastData's ctor and the
  registry - see "AutoCursor bar" "Defaults", corrected 2026-12-13) **off**: Space opens the entry empty; X / Y / Z go to the bar's coordinate fields
  (FUN_1800f32b0, which declines when the field is not visible); other keys go to the power keys (fast_data[0xb]). **On**: Space opens
  it empty; '-', '.', '0'-'9', X, Y, Z open it with that character. With the defaults (mode on) a digit starts the typed point, as in
  the video (the earlier reading "mode 0, Space only" took fast_data for .bss: wrong).
- **The entry** (command 0xa04f -> FUN_1800f4d80): CFastPointDlg = opmanres dialog **1588** (154 x 17 DLU, one Edit 291, no caption),
  DoModal at the graphics window's top-left + (2, 2) px. OK: `parse_pnt(text, default, out, &ok)` with default = the bar's last fast
  point x / y (+0x17b8 / +0x17c0) and z = the construction depth; ok -> the result becomes the last point and the bar's X / Y / Z
  fields, locked (FUN_1800f2c10(.., 1)), and 0x8030 is posted with the point's screen position -> get_event FUN_1804e3b90 takes the
  point through get_AC_point (the locked AutoCursor point): the typed point exactly. Not ok: nothing.
- **parse_pnt** (mill: CoordDisp() == 0): trim; empty -> not ok. If the first character is not one of "DdXxYyZz", "X " is put in
  front. Every ',' outside ( ) / [ ] becomes " <next letter> " (X -> Y -> Z; the scan stops after Z). Then fields: a letter of
  "DdXxYyZz" that does not follow a letter / '#' and is not followed by a letter starts a field; each field's text (trimmed, non-empty)
  goes to FUN_1806f3070: X -> x, Y -> y, Z -> z, D -> nothing (mill), the value = Calc(text, &v, **false**) (trim, then
  EvalToDouble without reports: see "The calculator" below), and ok = that field's result (the last field evaluated decides). Then view_to_world with the active Cplane and
  AddActiveOrigin. Examples: "0.15,-0.15" = X 0.15 Y -0.15; "5" = X 5 with the last Y; "y2" = only Y.
- **Port** (core_ui cui_snap.c `fp_key` / `fp_parse` / `fp_enter`, Qt acsettings.cpp `FastPointDialog`, mainwindow.cpp eventFilter):
  as above for the wireframe commands' point picks (geo_need() == 'p'); 357 is live in AutoCursor Settings; the fields through the
  calculator (cui_eval.c mc_eval, report off: only ConvertUnits' syntax error shows its box). CFastPointDlg (2nd pass): DoDataExchange
  FUN_180151ce0 = DDX_Text(291) + DDV_MaxChars(**40**); OnInitDialog FUN_180151d70 = CDialog's, SetWindowPos to the rect's top-left
  (SWP_NOSIZE | SWP_NOZORDER), and, the opening character not ' ', SetWindowText(that character), EM_SETSEL(1, 1) (the caret after
  it), EM_SCROLLCARET; returns 0; OnOK FUN_180151e70 = UpdateData + the text out. The bar's fields, power keys and the last point: see "AutoCursor bar"
  below (ported 2026-12-13); NOT DECODED: other Cplanes than Top / a non-zero active origin (none here). Tests: tools/tests/vid_input_test.sh fp_space /
  fp_digit / fp_expr / ev_fp / ev_unit / ev_syntax / ev_nd.
- **Panel access keys** (ProcessAccessKey 0x180188fc0): not in EmIsEditMode, not while another manager edits (FUN_180187280), with a
  function panel active (DAT_18099ded8): every WM_KEYDOWN (so never with Alt held, nor F10: those are WM_SYSKEYDOWN; Ctrl / Shift are
  not looked at) but Esc is passed as (char)wParam - the virtual-key code - to the top controller of s_stackActiveControllers
  (vtable +0x20) - the panel's WPF access keys (the '_' in the BAML texts:
  Rectangle "_Width:" W, "Heigh_t:" T, "_Anchor to center" A, "Create _surface" S) work as plain keys, no Alt (the video: W jumps to
  Width, the EvaluatorBox then selects its text - EvaluatorBox.cs:541-544). mccoreres 7043 (the Rectangle help line) names
  "[W] ... [H] defines rectangle height ... [P] ... [O]" - the BAML key of Height is T; the BAML wins here (the help text is not
  the control). The managed side (2nd pass; mccad.interop.dll / mccore.interop.dll, ilspycmd, -Module-.cs
  ManagedViewControllerImpl<..>::ProcessAccessKey(sbyte key), e.g. mccore.interop :10457-10478): text = new string({key, 0});
  IsNullOrWhiteSpace -> not taken; AccessKeyManager.IsKeyRegistered(hwndSource, text) -> AccessKeyManager.ProcessKey(hwndSource,
  text, false) and taken; else not taken. WPF's AccessKeyManager (PresentationCore of the .NET 8 WindowsDesktop pack, ilspycmd - the
  framework as the oracle): the key upper-cased; targets = the registered elements visible (every UI parent Visible: a collapsed
  expander's content is not) and enabled; ProcessKey takes the first enabled one, or the one after the focused one; isMultiple = more
  than one; Label.OnAccessKey focuses its Target, a ButtonBase (check box / radio) is clicked, only focused when isMultiple. So, as in
  2017: F1..F9 / F11 (VK 0x70..0x7A = 'p'..'z') and the numeric pad 1..9 (0x61..0x69 = 'a'..'i') reach the letters (F8 = W =
  Width, F5 = T = Height, F4 = S = Create surface, pad 1 = A = Anchor); Ctrl+A is A. Rectangle's expander headers ("Points",
  "Dimensions", "Settings") have no '_': no keys. Port: Qt GeoPanel::accessKey(char) + MainWindow accessKeyChar (the VK of the Qt
  key); ours: a Label's IsEnabled is taken as its box's. Tests: vid_input_test.sh rect_wneg / rect_akey / ak_fkey / ak_ctrl.
- **Delete / Esc** during a wireframe command: unchanged (Esc -> geo_escape = the command's get_event 2; Delete with a selection ->
  delete_entities as before; a Delete posted while a function runs is NOT DECODED here).

## The calculator: EvalToDouble (decoded 2026-12-12, branch vid-input; core_ui cui_eval.c)
Ghidra / ilspycmd of this pass (scratch, not committed): mastercam.dll EvalToDouble 0x18028a360, CMastercamApp::EvalToDouble 0x18028a380,
InitEvaluator 0x18028c640, FUN_1802821d0 / FUN_18027ea60 (make_shared<MCEval>), MCEval::vftable 0x180608df8, GetExpressionEvaluator
0x18028b320, LoadUICtrlStrings 0x18028fdc0; uictrls.dll UIEval::* (EvalToDouble x3, ExpandExpression, ExpandParameter, ConvertUnits,
GetUnitCnv + its table 0x180094150 and disassembly, CalcLenConvertStr / CalcAngleConvertStr, UIUnitsCnv::Length / Angle, ReportError
x3, FUN_180016e40 / FUN_1800170b0 / FUN_180017280 / FUN_1800174f0); mccore Calc 0x1806f14d0, MCEval::ExpandParameter 0x1804dda00;
managedui.interop.dll ExpressionEvaluatorAdapter; cncsoftware.controls EvaluatorBox.EvaluateValue.
- **Who uses it**: Fast Point (parse_pnt -> FUN_1806f3070 -> Calc(text, &v, false)); the WPF function panels' EvaluatorBox
  (EvaluateValue EvaluatorBox.cs:776-812 -> ExpressionEvaluatorAdapter -> the native IExpressionEvaluator = the same app+0x9f0
  object, slot 0 EvalToDouble(char *, double &, std::string &err): reports go into the string, which the panel ignores; failed ->
  HasSyntaxError, the value kept). The object is an **MCEval** (mastercam.dll) = UIEval (uictrls.dll) with mccore's ExpandParameter.
- **EvalToDouble(text, out, report)** (UIEval 0x1800157a0): *out = 0; several lines = the text has a '\n'; ExpandExpression; then the
  **VBScript** engine (CLSIDFromProgID(L"VBScript"), IActiveScriptParse::ParseScriptText): one line as an expression (flags 0x22),
  several as "Function result\r\n<text>\r\nEnd Function" then "result"; the VARIANT -> VariantChangeType(VT_R8).
- **ExpandExpression** (0x180015cc0): '#' + one or two digits, or '#' / '@' + a name (letter or '_', then letters / digits / '_'), or
  "{...}" (nested braces, the inside trimmed; no closing brace = false, nothing reported) -> ExpandParameter's text (textual: "2#Pi"
  = "23.1415926536"). MCEval::ExpandParameter: a '#' name -> LookUpNumberLetterDrill(the name after '#') (mcmill 0x18010c7b0 ->
  FUN_18010c6a0: the tool library's "Drill" tools named with 1-2 digits (FUN_18010b940) or one letter (FUN_18010b790), FUN_18010b110;
  so "Pi" / "RadToDeg" / "DegToRad" never match; reading the tool library here: NOT PORTED, #7 / #A refused);
  then UIEval's: "#Pi" "3.1415926536", "#RadToDeg" "57.295779513", "#DegToRad" "0.01745329252"; else "Unknown parameter" (report on).
- **ConvertUnits** (0x180014e60; the length base = m_pIsMetric() ? mm : inch, the angle base degrees; m_pIsMetric = mccore IsMetric:
  CMastercamApp FUN_18028c640 UIEval::SetIsMetricFunc(app+0x9f0, IsMetric_exref = MCCORE.DLL::IsMetric 0x1805fa070, DAT_18142d400 -
  the one units flag of formats/units.md 1, which opening a part switches to its units; ours mcam_is_metric(&F)): numbers (digits, '.', E / e with
  an optional sign; a second '.' -> "Syntax error", reported always), words, a ' or " right after a token / white space (one
  character). A word / quote right after a number (white space only between) is a unit (case-insensitive, exact length): km m cm mm
  yd f ft in um (lengths) and d ' " r g (degrees, minutes, seconds, radians, grads) -> "*<factor>": lengths "%.*g" 14 of
  UIUnitsCnv::Length(unit -> base) (in -> um is 25000.4 there: "1um" in an inch part = 1 / 25000.4), angles "%.*lf" 14 of Angle(unit ->
  degrees) - so "sin(30d)" is Sin(30) of VBScript, in radians. Unknown word -> "Unknown unit" (report on). Two numbers with white space
  only between get an operator: '-' when the text before the first one ended in a lone '-', else '+' ("1 1/2" = "1+ 1/2" = 1.5,
  "-1 1/2" = -1.5). "7 Mod 3" is therefore an unknown unit "Mod" ("(7) Mod 3" works).
- **ReportError** (0x1800167d0): "Expression error:" (opmanres 7200 + " error:"), "\n'<text>'", "\n<message>" (7023 "Syntax error",
  7202 "Unknown unit", 7203 "Unknown parameter"); with no error string an AfxMessageBox. The syntax error's text is "... " + the rest
  from the bad character.
- **Port** (cui_eval.c mc_eval): ExpandExpression / ExpandParameter / ConvertUnits / GetUnitCnv / ReportError as decoded, one line only.
  The VBScript part is ours and evaluates only what Microsoft's VBScript language reference states
  (learn.microsoft.com/en-us/previous-versions/<id>(v=vs.85), read 2026-12-12):
  - Operator Precedence (6s7zy3d1): Negation, then ^, then * and / (left to right), then \, then Mod, then + and - (left to right).
    Negation is above ^: "-2^2" = 4.
  - ^ (ze9sfe5f): left to right ("2^3^2" = 64); a negative number only to an integer power, else a run-time error.
  - - (3sezkcfw): subtraction and unary negation; / (dfhkc2hz): a floating-point result.
  - \ (bzydt0tx): the integer portion of the quotient ("-7\2" = -3); the operands are "rounded to Byte, Integer, or Long" - how is not
    stated, so only whole operands in the Long range. Mod (basszbdt): the integer remainder ("19 Mod 7" = 5 - in Mastercam "(19) Mod 7",
    see ConvertUnits); fractional operands "first rounded" (how: not stated) and negative operands (the sign: not stated) refused.
  - Functions (3ca8tfek): Abs (307330xe), Atn (kx6we9k6, radians), Cos / Sin / Tan (66bkzah2 / xh58wyhe / h35a1dxa, radians), Exp
    (aw8fzd30, an error over 709.782712893), Int / Fix (t4dseb50: Int(-8.4) = -9, Fix(-8.4) = -8), Log (5xkbf3yw, > 0), Sgn (6tzwaedx),
    Sqr (h2h9y284, >= 0, "Sqr(-4) generates a run-time error").
  - Numbers: plain decimals (digits, a fraction), as in those pages' examples.
  Refused with a NOT DECODED note (not stated there): unary +, a second \ or Mod in a row, division / \ / Mod by zero, 0 to a negative
  power, results out of range, the E form of numbers (so a ConvertUnits factor like "um" in an inch part, 3.93700787401575e-05, is
  refused too), every other operator / name / string / literal, an empty expression, several lines, the drill sizes and other
  spellings of #Pi... The stated run-time errors fail the evaluation with our note (the script site's OnScriptError message is NOT
  DECODED).
- **EvaluatorBox in GeoPanel**: blank = old value; Text's first character upper-cased among the selection cue hotkeys = the selection
  cue. The hotkeys = GetHotkeyFromMode of every SelectionCueMode (EvaluatorBox.cs:76-88) = the native SelectionCueProcessor's map
  (mccore CreateSelectionCueProcessor 0x180a413f0 -> ctor FUN_180a3f760; vtable 0x180e4bd18 +8 FUN_180a3fe10 reads it): 1 X, 2 Y, 3 Z,
  4 R, 5 D, 6 L, 7 S, 9 O, 10 T, 11 P, 12 W, 13 H, 14 Q, 15 B. Process (FUN_180a3ff80 -> ProcessSelcueMode, the pick) is NOT PORTED:
  refused with a note. So "Sqr(2)" / "Tan(1)" / "Log(2)" typed in a panel box start a selection cue in Mastercam (refused here); in
  Fast Point they are evaluated. An int box takes Math.Floor; a failure brings the old value back with a prompt-line note (Mastercam
  keeps the typed text and sets HasSyntaxError, whose look is NOT DECODED). Tests: vid_input_test.sh fp_expr / ev_fp / ev_unit /
  ev_syntax / ev_nd / ev_panel / ev_vb / ev_cue; MCAMUI_SCRIPT steps eval:TEXT / evalunits:N.

## AutoCursor bar (decoded and ported 2026-12-13, branch acbar)
Ghidra dumps (decomp/acbar/, not committed: decomp/ is git-ignored): acbar_range.c (mastercam.dll 0x1800eb000-0x1800f8400, every
CAutoCursorBar / CACLBtn / CACRealCombo / CACReal / CACMenuButton function), mainframe_bars.c (CMainFrame::OnCreate FUN_180265a20),
mccore_override.c / mccore_ovhelp.c / mccore_quad.c (FUN_180289f40 and its handlers), mccore_acpick.c (FUN_1804df190 mouse move,
FUN_1804e27d0 click), mccore_fastdata_ctor.c (CFastData FUN_1804de710), mccore_acreg.c (FUN_1804e2bf0 / FUN_1804e6af0, the "Auto Cursor"
registry key), mccore_prectol.c (prec_tol, make_rstr), mccore_psa.c (PointSelectionActive). Port: core_ui cui_acbar.c (state, rules),
viewer-qt/src/acbar.cpp (widgets), cui_geo.c geo_click / geo_cursor_update (the hooks), cui_snap.c (Fast Point shares the last point).
Test: tools/tests/acbar_test.sh (12 cases).
- **Layout** (FUN_1800ecdb0 / FUN_1800ecae0): title opmanres 3340 "AutoCursor"; ten buttons from table 0x1808648b0: 0xa038 X lock
  (CACLBtn), 0xa039 X field (CACRealCombo = a BCGP combo with a CACReal = MCReal edit), 0xa03a / 0xa03b Y, 0xa03c / 0xa03d Z, 0xa03e Fast
  Point (tooltip 1584), 0xa03f Settings (1585 "Config"), 0xa040 the override drop-down (CACMenuButton FUN_1800eeee0, 13 items), 0xa041 Help
  (57666, get_dialog_help 0x632). Lock labels 3550 "&X" / 3551 "&Y" / 3552 "&Z" (FUN_1800f2fe0; 3553 "&D" lathe), tooltips 1581-1583
  "X\nX coordinate" .. Drop-down: commands 0xa042..0xa04e, texts 3329 &Origin, 3330 Arc &Center, 3331 &Endpoint, 3332 &Intersection,
  3333 &Midpoint, 361 Midpoint 2 pts, 3334 &Point, 3335 &Quadrant, 3341 Alon&g, 3336 Nearest, 3337 Relative, 3338 Tangent, 3339
  Perpendicular; the current item DAT_180864944 = 3 (Intersection) at start. Ported: all of it as widgets; the images (mastercam.dll PNG
  0x6414.., 0x1920.., 0x16e2..) are not in the icon pack - the buttons show their tooltip text, Help a Qt glyph and stays disabled (help
  NOT PORTED); the combo's drop list contents NOT DECODED (a plain edit).
- **Where / shown**: CMainFrame::OnCreate creates the bar (+0xa130) and, in its ribbon branch, ShowControlBar(.., 0) - the shown place
  comes from the saved BCGP layout: NOT DECODED. check_AC_active (0x1800f4b30): active = mfMODE & 1 || PointSelectionActive ||
  RelativeSelectionActive; a floating bar (IsFloating, vtable +0x308) is shown only while active; a docked bar always (+0x1410 = 1), its
  commands enabled by FUN_1800f4370 (point entry; Settings / Help always; the drop-down = the current item's enable). **Ours**: the bar
  floats at the graphics window's top-right corner (over the view: no layout change) and follows the floating rule (shown while a
  point is asked for) - open question to the user (the status bar was tried first: too narrow at 1400 px once a status text shows). When the point entry ends (not active, +0x1411 == 0): FUN_1800f6ea0 clears every sticky flag and
  releases every lock.
- **Fields and locks**: bound values +0x17e8 / +0x17f0 / +0x17f8, lock bools +0x1800..; CACLBtn +0x98 locked, +0x99 sticky. The lock
  button's click (FUN_1800f0650): unlocked -> locked + sticky; locked -> both = !sticky. FUN_1800f2c10 sets the lock only (a soft lock).
  After each point pick the soft locks are released (FUN_1800f1a20). Text: make_rstr(v, prec_tol(-1)) (prec_tol: 3 places, one more
  while 10^-n > tol, max 12). The sticky field's colour (LockedFieldBackgroundColor vs CalculatorFieldBackgroundColor, FUN_1800f3530):
  config 5049 (0x13b9, default colour 12) / 5050 (0x13ba, default colour 18) as Mastercam colour numbers (mccore FUN_1801d3400 l.49 /
  112, setter FUN_1801b8500; Bolt Circle's combos use 5050: formats/wireframe.md); not shown here.
- **Tracking** (mccore FUN_1804df190 -> update_AC_point 0x1800f7a20 -> FUN_1800f7840): the snapped point (else the free point) minus the
  active origin, world_to_view, z = the construction depth when the construction view is not 3D; within the fields' min / max it becomes
  the AutoCursor point +0x17d0 and the value of each unlocked field. The rubber band goes to get_AC_point(.., false) when a field is
  locked. +0x17a0 (a suppress flag, ctor 0) NOT DECODED, taken as 0. A field that has the focus is not rewritten here (UpdateData's
  effect on a field being typed in: NOT DECODED).
- **The lock on the pick** (FUN_1804e27d0): get_AC_point(p, true) (FUN_1800f5c50): the AutoCursor point with each locked coordinate =
  its field, Z unlocked in 2D = the depth; any lock -> point kind 'K'; the soft locks released; save_AC_fast_point (FUN_1800f7030) always:
  the last fast point +0x17b8.. = the fields. Shift+click -> 0x80f2 Relative: NOT PORTED.
- **Typing** (CACReal::PreTranslateMessage FUN_1800f1130, the bar's FUN_1800f1180): Tab / Enter lock the field (FUN_1800f2c50). Tab:
  all three locked -> FUN_1800f7280 (0x8029 if an override pick runs, focus to the view, a click 0x8030 posted at get_AC_point's screen
  position = the locked point taken); else X -> Y -> Z -> X. Enter in X: Y unlocked -> Y, else Z unlocked -> Z, else the view; in Y: Z
  unlocked -> Z, else lock X if unlocked, the view; in Z: lock X and Y, the view; then all locked -> FUN_1800f7280. Esc -> the view.
  The commit (FUN_1800f1520 -> FUN_1800f61b0): "?" = a right click (its menu NOT PORTED); selection cues (SelectionCue) NOT PORTED;
  else UIEdit::Evaluate(text, &v, true) (the calculator, reporting); success -> the value and make_rstr text; failure -> ClueWnd
  "<min> to <max>" (opmanres 3231) and the old text (ours: a message; the fall-through store after it depends on Evaluate's output on
  failure: NOT DECODED, the old value kept). Ours: the commit runs at Tab / Enter / Esc and on focus-out of a changed text (Mastercam:
  at the kill-focus notification; which notification code takes which branch of FUN_1800f1520: NOT DECODED).
- **Keys** (FUN_1800f73c0, decomp/mastercam_acinit.c:180-367): Fast Point mode **off**: X / Y / Z -> FUN_1800f32b0 (layout 0: X
  +0x1808, Y +0x1820, Z +0x1838) and the key is taken (returns 1 whatever FUN_1800f32b0 does); without Shift it focuses the field's edit
  (FUN_1800f2b80, text selected). The handler returns at once with Shift / Ctrl / Alt held, so FUN_1800f32b0's Shift branch (the first
  time sets +0x99 and colours, else toggles the lock and posts the key as 0x802b) is **not reached from it**; its other caller
  FUN_1800f33f0 has no reference found (CallersOf / FindPtr: pdata only) - Shift+X / Y / Z: NOT DECODED, not ported. Power keys
  (fast_data[0xb]): the letter after '&' of each item (FUN_1800f44f0) but 0xa047 and 0xa04b..0xa04e: O C E I M P Q G ->
  GraphicsOverlayManager +0x120(kind 1 2 3 4 5 7 8 9) -> FUN_180b3d340 runs the function-table command "Mastercam.AutoCursor_<x>" (map
  of ctor FUN_180b356d0; the _Lock variants when IsAutoCursorLocked) -> the export AutoCursor_<x> -> FUN_1800f0ef0 -> WM_COMMAND 0xa042.. =
  the drop-down's one-shot override; no match and the Temporary Midpoints key -> AutoCursorTemporaryMidpointOnKey.
- **Defaults** (CFastData ctor FUN_1804de710): the dword at +8 = 0x01010000 -> fast_data[10] "FastPoint Default" = 1 and [0xb] "Use
  Power Keys" = 1, then FUN_1804e2bf0 reads both from the registry (the user's hive: 1, 1). Ours had Fast Point mode 0 (taken for .bss):
  fixed to 1 (cui_snap.c fp_default_mode), 362 "Enable power keys" now live (ac_power_keys). With the defaults: X / Y / Z / digits open
  Fast Point, the other override letters are power keys.
- **Commands** (ExecuteAutoCursorCommand FUN_1800ed5f0): only enabled ones; 0xa040 nothing (the menu opens); 0xa041 help; 0xa03f ->
  0x80f8 -> doAutocursorDlg; 0xa03e -> Fast Point (FUN_1800f0600); the lock buttons -> FUN_1800f0720; an override -> post 0x8028(0x80ea
  Origin, eb Center, ec Endpoint, ed Intersection, ee Midpoint, ef Midpoint 2 pts, f0 Point, f3 Quadrant, f9 Along, e9 Nearest, f2
  Relative, f6 Tangent, f7 Perpendicular), +0x1738 = the command, FUN_1800ecc80 (current item). While an override's pick runs
  (PointSelectionActive = the top process is 0x8050, BeginProcess in FUN_180289f40): 0x8029 is posted first (the message that ends a
  selection: get_event posts it for Enter in a solid selection, mccore_getevent_msgs.c:285-291) and the same command again stops there
  (so it cancels; the override lock +0x1412 / _Lock variants NOT PORTED); another command replaces the pick (FUN_18028ab90 also reposts a
  0x200 command event as 0x8028).
- **One-shot overrides** (mccore FUN_180289f40 from get_event's 0x8028): nested pick FUN_18028ab90 (get_event mask 0x4202, the handler's
  selection mask | 0x400000, until an entity event 2 / solid edge 0x4000; a click on nothing is no event; Esc / cancel -> fails); then
  update_AC_point(result), save_AC_fast_point, the rubber band to get_AC_point(.., false); success -> SetupPointEvent (the point is the
  pick: the locks are not applied to it); failure -> overlay kind 0, reset_AC_overrideLock, the command keeps asking. Ported: Origin
  (FUN_18028ba10: (0,0,0) + the active origin, at once), Center (FUN_18028a7e0: prompt mccoreres 10155, mask 4, FUN_180288f50 the arc's
  centre), Endpoint (FUN_18028a980: 1880, mask 0xd8e / 0xdde, dataentr_ep: end 2 when t1 + t2 <= 2t), Midpoint (FUN_18028b520: 1880, mask
  0xc8e, FUN_180289560 eval at (t1 + t2) / 2), Point (FUN_18028bcf0: 1872, select_ent mask 1, FUN_1802897a0), Quadrant (FUN_18028be80:
  10155, mask 4, FUN_180289800: the 0 / 90 / 180 / 270 degree points the arc spans, also +-360, the nearest to eval(t)) - for lines and
  arcs (and points). The pick's t: the click projected on the line / the arc's angle as a sweep fraction (select_ent takes it from the
  display-list chords: ours). NOT PORTED: splines / surfaces / notes / solid edges in those masks; Intersection (FUN_18028ad30 two picks
  + dataentr_inters), Midpoint 2 pts (FUN_18028b2e0), Along (sketcher_along_relative), Nearest (FUN_18028b6d0), Relative
  (SketcherRelativePositionGnomon), Tangent / Perpendicular (FUN_18028c180 / FUN_18028bb20, need the rubber band) - chosen, they show
  "NOT PORTED" on the prompt line; the cursor change (UpdatePointEntryModeCursor) and the overlay manager's marker.
- **Fast Point** shares the last point: its default X / Y = +0x17b8 / +0x17c0 (0, 0 from the ctor, then every pick); on success the
  fields = the point (soft locks), the click -> get_AC_point = the point, the soft locks released.
- Ours / not covered: point entry = this program's geo_need() == 'p' commands through geo_click's generic point path (the commands with
  their own click handlers - splines, drafting, slice / planes - do not see the locks); Top C-plane, origin 0; lathe layouts (+0x173c).

## Esc with no function running (decoded 2026-11-14; user report "in mastercam when I hit escape does it unselect everything")
Ghidra dumps of this pass (scratch, not committed): mastercam.dll FUN_18026ad90, COpMgrTree::PreTranslateMessage, CMastercamApp::Run /
PreTranslateMessage, GSUnSelectAll / OnUpdateGSUnSelectAll / FUN_1801a7d70; mccore.dll PumpPreSelection with its callees.
- **Where the key goes.** The main frame's PreTranslateMessage (mastercam.dll FUN_18026ad90) takes every WM_KEYDOWN that is not
  kept by its exclusions (frame flag +0x5a79, focus inside the frame children +0xa130 / +0x9bf8 [identity NOT DECODED], the ribbon
  controller, a manager editing a name, a UIEdit with FUN_1800f73c0, FunctionPanelDialog::ProcessAccessKey) and posts it as the
  thread message `0x802a` (Esc) / `0x802b` (any other key, wParam = the key). With the Toolpaths manager tree focused,
  COpMgrTree::PreTranslateMessage (@180364f70) posts Esc the same way (0x802a, 0x1b) unless its label edit is open. Nothing in
  mastercam.kmp binds Esc.
- **A function running** (a command, a prompt, a pick, chaining, a dialog's graphics pick): it reads the event in its get_event
  loop (mccore get_event's Esc case FUN_1804e34f0: a window / polygon selection being drawn is cancelled first when the event mask
  allows it, else Esc is returned to the function = its cancel). Modal dialogs have their own loop (Esc = IDCANCEL). The selection
  is NOT cleared by the key itself there (what each function does at its end is its own code).
- **No function running.** CMastercamApp::Run (@180294550, the idle message pump) passes the messages 0x8028..0x8038 to mccore
  `PumpPreSelection` (@1804e6890) only while `allow_preselection` is set (config 4001 "Allow pre-selection", mccore FUN_1801ba2f0
  case 0xfa1; ours cfg_presel, factory default on). PumpPreSelection -> FUN_1804e50a0 case 0x802a -> FUN_1804e3560:
  - a polygon selection being drawn (state DAT_1813f5f40, byte +1): its rubber band erased (FUN_1804e14d0) and reset
    (FUN_1804e2a40) - consumed;
  - a selection window being dragged (DAT_1813f5f38, count > 0): its focus rectangle erased (FUN_1804e1500 -> FUN_1804e0880) and
    reset (FUN_1804e2aa0) - consumed;
  - otherwise PumpPreSelection posts `0x8028` with wParam `0x8104` -> FUN_1804e6250 case 0x8104: FUN_1804e0710(&DAT_1813fb410) (the
    preselection event state: flags, its chains freed, its two arrays emptied) and FUN_1804e07a0 = **`set_clr_sel_bits_all(0, 4, 0,
    4, 0x1f1fff, 0, 0)`** (selection bit 4 off on every entity class of the general selection), `repaint_graphics()`,
    `gl_check_flush(false, false)`. The Selection Bar's buttons follow through their OnUpdate callbacks (FUN_1801a7d70).
  - Enter (0x802b, 0xd) in the idle pump posts 0x8028 / 0x8105 only in the selection lock modes 3 / 6 (end of a polygon).
- **Not touched by Esc**: the Toolpaths manager's selected operations (no op call in the path). The Selection Bar's own "Clear selection" button (GSUnSelectAll @1801aa180 -> WM_COMMAND 0xa012) is a
  separate route (its handler NOT DECODED here).
- **Ported** (2026-11-14): core_ui cui_sel.c `sel_escape_idle` (cfg_presel off -> nothing; else sel_clear + overlay redraw); Qt
  mainwindow.cpp eventFilter: Esc after the whole existing Esc chain, when `escIdle()` (no command / prompt / pick / drag / dialog
  state of ours, OK's computation not running, the main window active; a text field keeps the key as Mastercam's UIEdit
  exclusion) -> sel_escape_idle + refreshAll (the redraw and the ribbon's enabled states). Every earlier Esc case is unchanged.
  The window / polygon cancel branches have no counterpart (there is no idle window / polygon selection here) and the
  preselection event state has nothing to reset. Esc in a floating pane / non-modal window of ours: nothing (its routing NOT
  DECODED). Tests: tools/tests/misc_scenes.txt esc_unselect / esc_zoom_prompt / esc_presel_off / esc_chain_prompt (test steps
  `keyev:KEY` = the key through the window's whole key path, `presel:0|1`).


## EvaluatorBox focus (decoded 2026-11-29, RA-1)
The number box of the WPF function panels (Rectangle Width / Height, Solid Extrude Distance / Draft angle / Direction 1 / 2, Revolve
Start / End angle, Fillet Radius, Chamfer Distance / Angle, Pattern distances / angles ...) is `CNCSoftware.Controls.EvaluatorBox`
(cncsoftware.controls.dll; the views declare `internal EvaluatorBox ...EvaluatorBox`, e.g. mcgeomsld.ui SolidsExtrudeManagerView.cs l.25-39,
mccad.ui WireframeRectangleManagerView.cs). Decompiled with ilspycmd 9.1 on .NET 8 into ~/mastercam-re/dotnet/cncsoftware.controls;
`CNCSoftware.Controls/EvaluatorBox.cs`:
* OnApplyTemplate (l.397-453): the template's "ValueTextBox" gets GotKeyboardFocus, PreviewMouseLeftButtonDown, PreviewKeyDown, KeyDown,
  MouseWheel, PreviewTextInput (isTyping), PreviewLostKeyboardFocus, TextChanged handlers; the box's own GotFocus moves the keyboard focus
  into the text box.
* ValueTextBoxOnGotKeyboardFocus (l.541-544): `valueTextBox.SelectAll()` - every keyboard focus (click, Tab, code).
* ValueTextBoxOnPreviewLeftMouseButtonDown (l.546-553): when the text box is not keyboard-focused the press is `Handled` (the TextBox does
  not place a caret or start a drag selection) and `Focus()` is called - the first click leaves the whole value selected; a click in a
  focused box is the TextBox's own (caret).
* ValueTextBoxOnLostKeyboardFocus (l.532-539): EvaluateValue (the value is taken on focus loss, as our editingFinished); KeyDown Enter
  (l.563-586): EvaluateValue, then the EnterKeyCommand unless Ctrl is held.
* ValueTextBoxOnMouseWheel (l.602-609): with the spinner visible, Value +- StepValue; Increment / Decrement RepeatButtons likewise -
  NOT PORTED.
Port: viewer-qt/src/evalbox.h (EvalBoxFocus: the press on an unfocused box consumed + setFocus, FocusIn -> selectAll queued after
QLineEdit's own focusInEvent), on geopanel.cpp numRow, expanel.cpp value() + Distance, filpanel.cpp Radius / Distance 2 / Width / Ratio.
Test: misc scene rect_evalbox_click (real clicks / keys: first click selects all, typing 24 replaces "40.09"; a second click puts the
caret and typing appends).

## Solid faces in the general selection (decoded 2026-11-29, SF-1)
User question: can single faces of a solid be selected (yellow), several at once with Shift? Decoded answer, Mastercam 2017:
- **Idle general selection = whole solids.** The click handler (mccore FUN_1804e4550, decomp/sldhl/mccore_gs.c l.715-760) takes the
  face / body pick FUN_1804e0390 (sld_identify_from_cursor / sld_select with the pick mask, then ps_hilight_edges on the hit) only when
  BOTH GetSolidSelectionPickMask() and SelectEntsOrderedSldMask() are non-zero; otherwise FUN_1804dff70 + FUN_1804e8d50 toggle the whole
  SOLID_ID entity (already ported). SelectEntsOrderedSldMask returns DAT_18143017c, which only SelectEntsOrdered @180610b30 sets (a scoped
  0x4000 for its own run, FUN_18060ff30; RefsTo: no other writer, ~/mastercam-re/work/sld_actsel/refs_selmask.txt); its callers are
  Project / mcmill edge picks. So in the idle general selection that branch never runs: a click always takes the body.
- **The Selection Bar's solid buttons** (mcgeomsld OnSolidsSelectBody / Face / Edge / Loop / Partial, decomp/mcgeomsld_hover.c l.382-500;
  OnUpdateSolidsSelect* l.500-620) are enabled only while GetSolidSelectionActive (a solid selection: sld_pick_one_ent sets it,
  FUN_1800a44c0 l.807) or get_event runs with the mode bits 0x1000 / 0x2000 / 0x4000 (FUN_1804e1340, ...EnabledInGetEvent). **Activate
  solid selection** (OnSolidsSelectActivate @1800d10c0, OnUpdateSolidsSelectActivate @1800d1550) is enabled only while
  allow_solid_surfaces / allow_solid_surfaces_assoc is set (the 3D surface selection, decomp/surfsel) and runs sld_sel_solid_surfs /
  sld_sel_solid_chains for that prompt - it is not an idle mode. Nothing in the idle general selection selects single faces.
- **Where faces are selected**: the solid selections of commands - the 3D toolpaths' drive / check prompt (sld_sel_solid_surfs ->
  sld_array_pick with the faces array; ported N13-6 / N13-8, the Body / Face buttons in the status bar), the Constant Fillet / Chamfer /
  Draft / Shell picks (cui_fillet.c). There a click toggles the face (FUN_1800a92f0), a picked face is drawn Selected (yellow).
- **Shift + face** (sld_array_pick @1800a8e90, decomp/surfsel/mcgeomsld_surfsel_assign.c l.687; GetAsyncKeyState(VK_SHIFT) < 0 and
  ps_is_face): sld_add_tangent_face_sel @1800a8390 (~/mastercam-re/work/sld_actsel/tangent.c): the tangent set = FUN_1800a8570
  @1800a8570: the face, then for each of its edges (PK_FACE_ask_edges) not seen yet, PK_EDGE_is_smooth(edge, 1e-5) (tolerance .rdata
  0x1802ccba0 = 1e-5, disassembly 1800a8609 / 1800a8698) and, when smooth, every face of the edge (PK_EDGE_ask_faces) other than this
  one, recursively. If any face of the set is not in the faces array, all the missing ones are added (ps_hilight_edges), else all of
  them are removed (ps_unhilight_edges); with a body restriction (sld_array_pick's param_4, 0 in the drive / check prompt) only faces
  of that body. Shift + edge: sld_add_tangent_edge_sel (the Fillet's edges; already ported in cui_fillet.c).
- **Ported (2026-11-29)**: Shift + face in the drive / check prompt (core_ui cui_chain.c drv_click_mod / ms_shift_face / ms_pick_faces;
  Qt mainwindow.cpp passes the click's Shift). The smooth test is OpenCASCADE's BRepLib::ContinuityOfFaces >= G1 at 1e-5 rad standing in
  for PK_EDGE_is_smooth (ours: occt_solid.cpp ocs_tangent_faces_tol); part solids from their XT through xt_occt with the faces mapped back
  to XT FACE order (ocs_xt_tangent_faces), imported (STEP) part solids from their BRep, solids made here from their body.
- **SF-2 (2026-11-30)**: face picking in the idle general selection stays out ("keep Mastercam").
- **SF-3 (2026-11-30, ported)**: the solid feature pickers (cui_fillet.c: Constant Fillet, Chamfer, Draft, Shell, Variable Fillet, Face to
  Face) use the same rule through fl_shift_set: add the missing ones, remove only when all are picked; faces at 1e-5 (FL_TAN_TOL). Before,
  the set was removed whenever the clicked face / edge was picked, at 1e-10. Shift + edge: the add / remove rule is sld_add_tangent_edge_sel's
  (decoded); which edges are tangent: ps_edge_find_tangents @1800432e0 (decoded 2026-11-30, ~/mastercam-re/work/sld_actsel/edgetan.c) is a
  single Parasolid call, PK_EDGE_find_g1_edges(edge, 1e-6 / (1000 metric | 39.37007874015748 inch) = 1e-6 part units in metres, options
  NULL), its edges appended to the list without duplicates. The G1 walk is inside pskernel.dll (third-party, NOT DECODED - question SF-4):
  ocs_tangent_edges stands in (ours: tangents at the shared vertex parallel within 1e-6 rad, all such edges followed, branches and closed
  loops included, the start edge included). Scenes solid sf4_slot_edges (a slot's top loop: 4 edges, real Shift clicks), sf4_round_block
  (four rounded corners: the top loop 8 edges, then the bottom loop 16). Draft's face picks take Shift too (draftapp.c FUN_1801cab30 / FUN_1801cb6d0 call sld_array_pick). The Qt
  click reads the press's own Shift as well as the keyboard state (test events). Scenes solid sf3_fillet_faces (real Shift clicks),
  sf3_fillet_edges, sf3_chamfer_faces, sf3_draft_faces, sf3_shell_faces.

## Code: viewer/scene.c / scene.h (the graphics view)
Shared 3D view of mcamui (and mcamgl), OpenGL 3.3. Holds the loaded part `F`, its centre / extent (vertices are stored
relative to the centre), the Mastercam view state and the drawing.

| part | behaviour | source |
|---|---|---|
| `vmat`, `vcx` / `vcy`, `vht`, `ViewState`, `view_get` / `view_put`, `view_set_matrix` | CGraphicsView state: view matrix rows (screen right, up, to the viewer), screen centre (+0x6b8 / +0x6c0), view height (+0x760); parallel projection | decomp/mastercam_viewrot*.c, set_parms / FUN_1801dd950 |
| `STD_VIEW`, `view_std`, `view_number` | reserved views 1 Top .. 7 Isometric, 8 Axonometric; Matrix33::GetViewNo | ReservedPlanes::BuildStandardMatrices, decomp/mastercam_stdviews.c |
| `view_std_animated`, `view_anim_step`, `trans_box_mid`, `angle_diff`, `min_angle_diff` | animated change to a standard view (config 33006), StoredViews per reserved view, anim_delay x 12 steps of >= 17 ms eased 1 - cos | CGraphicsView FUN_1801ccd70 (decomp/mastercam_viewtrans.c), FUN_1801bdd00, MtTmat3d::GetAngleDiff / GetMinAngleDiff (gafmt) |
| `view_fit` | GetFitExtents: visible entities (+ toolpaths while fit_toolpath) in view coordinates, x 1.05, aspect; empty -> 250 mm / 10 in | FUN_180320770 |
| `zoom_to`, `view_zoom_push`, `view_unzoom_previous`, `view_unzoom`, `view_zoom_steps`, `view_wheel_run_end` | animated zoom (config 33007 / 33008, sin^2 easing), zoom history +0x38b0, Unzoom previous / 0.8, wheel notches x config 4026 | FUN_1801cc890, FUN_1801c92b0, FUN_180329a10, FUN_1803297c0, FUN_18032a080 |
| `view_rotate_free`, `view_rotate_begin` / `view_rotate_turntable`, `view_axis_rotate_begin` / `view_axis_rotate`, `view_rotate_keys`, `view_mean_depth` | free / turntable (config 33002) rotation, Ctrl / X / Y / Z axis rotation, Alt + arrow keys about the mean displayed point | FUN_1801b0bd0, decomp/mastercam_axisrot.c FUN_1801cf1c0, FUN_1803278f0 (decomp/mastercam_keyrot.c), FUN_18013dbd0 |
| `dynrot_start` / `dynrot_pick` / `dynrot_step` / `dynrot_end` (cui_sel.c) | Dynamic Rotation (right-click menu, OnViewDynamicRotation): pick the pivot (opmanres 1967 "Pick a point to begin dynamics.", AutoCursor point; Esc = nothing), then every cursor move with no button rotates as the middle drag (free / turntable by config 33002, Ctrl / X / Y / Z axes), any mouse button ends it (opmanres 1968 "Click a mouse button when done.") and keeps the view | FUN_1803aadb0 case 0x802a: DAT_18062d900 {0x802a, 8} -> FUN_1801d0b30(view, 8) -> "TFSINLERDMOCYJH#V-tfsA"[8] = 'D' -> gview_proc("D") (DAT_1809a877c = dynamic_orbiting ? -1 : 0) -> FUN_1801ac500 (point_proc, read_immed_cur_pos loop of FUN_1801cf670 = RotateObject's FUN_1801b0bd0), decomp/mastercam_dynrot2.c |
| `view_pan_px`, `view_pan_steps` | cursor pan; key pan steps x config 4028 x height | FUN_1801b0bd0 mode 1, FUN_180325ea0 |
| `GridSet grid`, `grid_defaults`, `grid_round`, `grid_z` | sel_grid (see "Grid" above); `style` / `at_floor` are ours and stay at their defaults | set_default_grid, sel_grid_search |
| `MC_PALETTE`, `mc_col` | Mastercam's 256-colour palette | mastercam.dll @0x8a6440, formats/mastercam_palette.tsv |
| `upload` | one vertex buffer: geometry in entity colour, toolpaths in config 5045 feed / 5046 rapid colour; solids mesh | config [COLORS] |
| `mesh_solids` | part solids meshed from Parasolid XT (xt_mesh); XT metres scaled x1000 or x1000/25.4 by matching the part's extents (ours, formats/robustness_review.md notes it); `solid_msg` summary | ours |
| `scene_set_user_solids`, `user_stock` | the Extrude bodies' triangles; `stock_lo` / `stock_hi` = bounding box of all solids (used only by Facing without chains; not drawn) | ours |
| `draw_point_markers` | point styles per entity: 1 world X/Y/Z lines +-vht/72, 3 plus, 4 X, 5 circle 21 x 18 deg, 6 square +-vht*0.01; width 1, entity colour; style 2 a 1 px point (size FUN_18021b780 NOT DECODED), 7 / 8 = the point + the thread / cut glyph (segment tables DAT_1808866a0 6 rows / DAT_180886960 14 rows x 0.01 vht in the view's x / y) | draw_3d_point_style @1803301c0, decomp/mastercam_pointstyle.c; draw_thread_point_no_off / draw_cut_point_no_off, decomp/mastercam_point_thread_cut.c (PP-1) |
| `bp_draw_tool`, `bp_draw_endpoints`, `bp_lv` / `bp_ln` | Backplot tool / holder, endpoints, motions | formats/backplot.md 13.3 / 13.4 / 14 |
| `draw_scene` | gradient background (config 5007 / 5009), F9 info axes, origin axes, grid (config 5032, dashed drop line to a floor grid), geometry + toolpaths, solids (config 5052; translucent mode alpha 0.38 NOT DECODED), backplot, simulation tool, overlay, corner view indicator | config [COLORS], formats/backplot.md |
| `scene_pick`, `scene_pixel_to_world`, `scene_to_screen`, `view_px_to_view`, `view_to_world3`, `world_to_view3` | cursor <-> world (on the grid / Z plane), V orthonormal | ours |
| `load_file`, `new_file`, `unload_file`, `scene_reupload`, `scene_set_center`, `scene_set_overlay` | part load (a failed open keeps the current part), File > New, rotation centre (Alt+F12), overlay lines | ours |

Ours / not from Mastercam: shader lighting of solids (headlight), the 48-segment simulation tool, the solid unit
guess, the corner view indicator letters. The fixed "+-0.5 cross" point marker of mcam_load.c is gone (point
polylines are the bare point).

## Linux paths (LP-PATH-1)

User decision LP-PATH-1 (2026-12-02, formats/user_decisions.md): the Linux build shows and accepts Linux paths; the saved .mcam keeps
Mastercam's Windows strings. The Windows build (viewer/platform.h `_WIN32`) is unchanged. An approved deviation from Mastercam's display.

Helpers (viewer/paths.h; tested by tools/tests/lp_path_test.sh, a fake Windows disk in a temporary folder):
- `path_for_display(stored)`: "X:\..." whose drive has a paths.conf `drive_x`, and "%MCAMDIR%..." / "<APP_DIR_SHARED>..." when a shared
  folder is known (paths.conf `shared`, else the imported copy <config dir>/shared) -> the host path `host_path()` gives (names
  case-matched to the disk where they exist, as written where they do not; a trailing separator kept). Not mappable (drive not
  configured, "\\server\...", a relative Windows name such as "Ops\Mill_MM.mcam-defaults") and Linux paths: shown unchanged.
- `path_from_user(typed, stored)`: the shown text given back unchanged -> the stored bytes. A Linux absolute path -> below the shared
  folder: the stored field's own token ("%MCAMDIR%" spelled as stored, or "<APP_DIR_SHARED>") when the field used one; else below a
  `drive_x` mount (the deepest) -> "X:\..." (the stored letter when it is the same drive, else upper case); the user folder has no token
  here and maps through its drive. Otherwise (no mount, relative, a Windows path typed) stored as typed.
- core_ui `ui_path(stored)` (cui_misc.c): `path_for_display` with a 64-entry cache, for the core texts and the Qt widgets.

Survey (2026-12-02; 22 places looked at). Shown through `ui_path` / stored through `path_from_user` (15):
1. Machine Group Properties > Files 296 Toolpath directory (control NCPrefix, e.g. "C:\Users\admin1\Documents\gcode-posts\") - gp_text
2. Files 604 Post (CCNCMachine::PostProcFile, "%MCAMDIR%mill\Posts\MPFAN.PST")
3. Files 625 Tool Library (ToolLibFile)
4. Files 627 Operation Library (OpLibFile)
5. Files 623 Operation Defaults (OpDfltsFile)
6. Files page check FUN_1801e2f70: "Invalid file name\n\n<OpDfltsFile / ToolLibFile>" (files_check)
7. Tool page > Select library tool (dialog 6410): the library label (opdlg.cpp ToolListDialog) and its test dump (tl6410)
8. Post with Mastercam post: "Not posted: the post ... was not found" (cui_ops.c post_ops_mp)
9. Tool Manager Report: "Tool Manager report: no template ..." (cui_toolmgr.c tm_report; config 31020 + "MSC\...rpx")
10. Nesting Results details: "<REPORT>\n(file not found)" (cui_nest.c ns_details; not upper-cased as Mastercam does - user decision LP-PATH-4)
11. Stock Setup 364 STL file combo (the file name of the shown path) and the browse dialog's start folder (mainwindow.cpp)
12. Stock Setup "Cannot open file: %s\nFile not found" (st_open)
13. Stock "File does not exist.\n\n%s" (stock_ok)
14. Stock model messages / dumps naming the STL file (stk_name)
15. Input: Stock Setup STL browse 1253 (st_browse_done): a picked Linux path below a drive mount is stored "C:\..." (LP-PATH-2: keep);
    the stored STL file is opened through host_path (LP-PATH-3: keep)
Looked at, nothing to change (7): Files 607 From file / 602 Control and the gpdump machine line (file names only, PathFindFileName);
the Tool Manager library path, its tooltip, report LIBNAME and messages (tlib.path is already a host path); window title, recent files,
backstage, File > Open / Save dialogs (the part's own Linux path); posted NC file names and Post messages (built from the part's folder);
Save parameters to defaults file messages (cui_defaults.c: host paths from lib_host); Create Letters folder (typed Linux); Toolpaths
manager labels / tooltips (names, no paths).
Not covered: messages from the Mastercam post engine (viewer/mp: the .pst's own include / output names); the Files page and the
material / holder files are not edited here, so they have no input side.

Read-only today: every path on the Files page is a machine / control value the save cannot write (CCNCMachine::SaveControlToDb is not
ported), so a typed Files-page path cannot be stored yet; when those fields become editable, take the text with `path_from_user(text,
<the stored value>)`. The only saved path field of the sheet is Stock Setup's STL file.

Tests: the suites copy the user's paths.conf, so the shown paths depend on the machine. tools/tests/golden_lib.sh `gold_put` turns the
paths.conf roots in the text outputs into tokens, the deepest first (shared -> `<SHARED>`, user -> `<USER>`, drive_x -> `<DRIVE_X>`;
MCAMUI_<KEY> overrides as the app takes them), so a golden reads e.g. `604='<SHARED>/mill/Posts/MPFAN.pst'` on any machine whose
paths.conf points at a copy of the shared folder. Scenes (stockplanes): lp_stl_drive (MCAMUI_DRIVE_C = the work folder: the picked
@D@/box_bin.stl is shown as box_bin.stl, stored and saved as "C:\box_bin.stl" - `stocksetup file stored` line, the saved part reopened;
an untouched second save is byte-identical), lp_stl_nodrive (a path under no mount: stored as typed), lp_files_nodrive (MCAMUI_DRIVE_C
empty: the toolpath directory stays "C:\...", the %MCAMDIR% paths still map).

## Where floating dialogs open (UI-1b, 2026-12-19, branch video-1yGH-d)

[code] MCDialog::OnInitDialog (mastercam 0x1802ec930), MCVertDialog::OnInitDialog (0x1802f5080) and MCPropertySheet::OnInitDialog
(0x1802f4730) end the same way: after UIDialog::OnInitDialog (its RestoreWindowPosition included) a dialog that is not WS_CHILD and
has UIDialog +0x1328 == 0 (only UIDialog's ctors write it: 0) is moved with SetWindowPos(NULL, left, top, 0, 0, SWP_NOSIZE |
SWP_NOZORDER) to the top-left of a window rect; if SetWindowPos fails, CenterWindow. The window: get_MainFrame() + 0xa140
(FUN_180262fd0, the managers' container) + 0x10 (FUN_18031a100) = the first MCDialogBar that FUN_180319630 creates (template 0x1434;
five more at +0xa6c8, +0xc3a0, +0xcc78, +0x18960, +0x209e8). FUN_180319c90 docks it (CBCGPFrameWnd::DockControlBar) and attaches
the other five to it (vtable +0x6d0 AttachToTabWnd), so its window rect is the managers' tab page. When the bar IsFloating (vtable
+0x308) or IsAutoHideMode (+0x3e0) (MCDialogBar vftable{for_CWnd}, Ghidra VtSlot) the main frame's window at +0x7e0 is used.
That is the frame's splitter: CMainFrame derives from CBCGPFrameWnd (an SDI frame, not MDI; ctor FUN_18025ea40 calls
CBCGPFrameWnd::CBCGPFrameWnd, bcgcbpro2430120.dll 0x1801b9360, whose own members end at +0x7a0), constructs a CSplitter (a
CBCGPSplitterWnd, ctor FUN_18012aa40) at +0x7a0, and +0x7e0 is that window's CWnd::m_hWnd (+0x40, as the frame's own
*(HWND *)(this + 0x40) in the same functions). CMainFrame::OnCreateClient FUN_1802670f0 creates it as the frame's client: a dynamic
splitter, at most 2 x 2 panes, style 0x50000001, id 0xe900 (AFX_IDW_PANE_FIRST), around the graphics view - ours: the graphics view.
The video 1yGH_giV-mQ (f_0412) shows Bolt Circle over the managers at the left, about 28 x 25 px further in than the pane's corner
(~(28,113) against ~(0,88) in the 1152 x 720 capture): unexplained - the code has no offset, the port follows the code.

Ours: MainWindow::placeMc / mcPanePos (the managers' dock area's current page). Dialogs whose OnInitDialog was checked to call one of
the three (Ghidra CallersOfQ over mastercam / mccore / mccad, 2026-12-19): Bolt Circle (mccad FUN_180063460, every Create), the
Chaining dialog (mccore FUN_1801ecfc0 -> MCVertDialog; afterwards the rect its DestroyWindow FUN_1801ec0c0 keeps in DAT_1813c4bb8,
for the session), Chain Manager CChainMgr (FUN_180206a20) and its Start point mover CChainStPt (FUN_180214570), Plane Selection
(FUN_180238a20; its own kept rect after the first), Toolpath parameters (ToolpathDlg::OnInitDialog mccore 0x180893000), the tool
filter (CToolFilt::OnInitDialog 0x180864970), Edit Common Parameters (mastercam FUN_180143a10), Assembly Has Changed 10293 (mccore
FUN_1808628e0).

The check (2026-12-19, video-1yGH-e): Ghidra RttiBases (each class's base classes from its RTTI hierarchy) and DlgInit (the
function in vtable slot 95 = CDialog::OnInitDialog - MCDialog / MCVertDialog have theirs there - or slot 92 of a sheet's
CPropertySheet vtable = MCPropertySheet::OnInitDialog, with the calls it makes) over mastercam / mccore / mccad / mccadutil /
mcgeomsld / mcmill / mclathe / mcmsurf / mcmachinedef / nesting (scripts in decomp/ui_dialog_place.c). Moved to the pane rule
(each: class, OnInitDialog -> base; extra moves after it noted):
- Chaining: Ref. face SRefFaceDlg FUN_18005d5e0 (mcgeomsld); Chaining Options CChainOptions FUN_1801f9470; Chain Feature Options
  ChainFeatureDlg FUN_1801f7340; the masks CEntMaskDlg FUN_1801f9500 / CSelMaskColorDlg FUN_18064df00 / CSelMaskLevelDlg
  FUN_18065baa0 (all mccore -> MCDialog).
- Drill points: Point toolpath PointToolpathDlg FUN_1804193c0 (mastercam -> MCVertDialog); Drill Point Selection
  CDrillPtSelection::OnInitDialog (mcmill -> MCVertDialog); Drill Point Manager CDrillPtMgr FUN_180086bc0; Sorting CPtSortTab
  FUN_1801f7280 (-> MCPropertySheet).
- Tools / ops: Tool list CToolList FUN_18086c4b0, Tool Manager CToolListBoth FUN_180879770 (mccore); Renumber CRenumbTl
  FUN_1804572a0; Dirty ops CDirtyOpsDlg FUN_18012f1a0; plane lists PlaneSelectListDlg FUN_18043d3d0 (842) / CUpdateViewDialog::
  OnInitDialog (10269); FBM Drill CFBM_DrillDlg FUN_1800ca2f0 (-> ToolpathDlg::OnInitDialog); Manual Entry CManEntry FUN_180199f10;
  Auto Drill's sheet CDrilProp FUN_180090860 (its ctor FUN_1800900e0 makes the CAutoDrl1 page; -> MCPropertySheet); Start Hole
  CDrlStart FUN_180092680; Transform CXformPg0 FUN_18025fcd0 / MtXformPropertySheet FUN_1802c6fd0 (-> MCPropertySheet); Stock Setup
  CGroupPg0 FUN_1801e09e0 (-> MCPropertySheet); HST chain options CHST2DChnOptionsDlg FUN_1802d0750 / colours CHST2DChnColorsDlg
  FUN_1802d0350; Flowline CEditFlow FUN_1800373d0 (mcmsurf).
- Lathe: the op sheets CLTpSheet::OnInitDialog 0x1801e5db0 / MtMiscOpPropSht FUN_180231590 (-> MCPropertySheet); Groove options
  CLGrooveOpt::OnInitDialog; Tool Selection CLatheToolSelectDlg::OnInitDialog; custom misc op CLMiscOpsCustom FUN_1800ca960; the
  sheet's buttons: CCfgMiscVal::OnInitDialog (mcmill), CCoolantDlg FUN_1800481d0 (mcmill), CLRefPt FUN_180a47330 (mccore, made by
  FUN_180a465b0), CLLeadInOut / CLLineDlg / CLEEArcDlg / CCanEntryExitDlg / MTAxisComboToolOriginDlg (mclathe); machine definition
  CMachineToolMgr FUN_18010e090 and CComponentDlg -> CTabDialog::OnInitDialog 0x18016ac10 (MCDialog's, then SetWindowPositions:
  its own SetWindowPos has flags 0x42 = SWP_NOMOVE).
- Analyze: every CAnalyze* dialog -> CAnalyzeDlg::OnInitDialog FUN_18007ea60 (mccadutil) -> MCDialog (Line / Arc / Spline then
  SetWindowPos with their own left / top: a height change only); Analyze Distance CAnalyzeDistance FUN_18007cf70 -> FUN_18007ea60.
- Pickers: Colors CColorDlg FUN_180119b30 (its first SetWindowPos is the child sheet's; then MCDialog::OnInitDialog; +0x140c0 = 0
  from sel_color_dialog, so no AlignWindowWithStatusBarPane); Levels CSelLevel FUN_1804769b0; Change Level CChangeLevelDlg
  FUN_180108590; Set All CAttrdlg FUN_1800e77f0 (its own SetWindowPos: flags 0x16 = SWP_NOMOVE).
- Nesting: CNestPropSht FUN_180066ba0 (-> MCPropertySheet), CCfgDlg FUN_18000bec0, CResultDlg FUN_18007f060.
- Fillet surface options CFilSurfOptDlg FUN_1800a6410: MCDialog's place, then the rect its OK (FUN_1800a6540, focus on OK)
  kept with GetWindowRect in DAT_1806a4850 when not empty (session only; Cancel does not keep it) - ours the same.
Left at the right-hand edge (UI-1), class not confirmed: Stock Model (stock_model_dialog -> stock_model_assoc ->
RunStockModelDialog: its dialog class not found; page 25600's OnInitDialog FUN_180221eb0 is only referenced from data), Screen Grid
(the Configuration page 1589), the probe dialogs (mcprobe.dll and Renishaw's PP_*.dll are not in the Ghidra projects), the Tool
wizard and Coolant (WPF windows, not MCDialog), the tool report viewer (ActiveReports, not a dialog); ours: About / Keys. Backplot /
Verify dialogs are another branch's. No clamping to the screen (Mastercam has none either).

