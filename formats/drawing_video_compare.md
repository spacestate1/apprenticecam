# Basic drawing tutorial 1yGH_giV-mQ against ours (2026-12-18)

Video: "MasterCAM 2017 Basic Drawing Part 1" (Sean Parnell, 14:26, uploaded 2018-01-24), **Mastercam Design 2017** (Demo/Home Learning
Edition), **inch**, no part: an empty new file. The same version as ours, so every difference is ours to explain. Videos show where to
look only (user rule 2026-12-05): each fix below is ported from the decompile, the video only pointed at it. Files:
`~/mastercam-re/work/videos/1yGH_giV-mQ/` (720p video, `still/f_NNNN.jpg` = one frame per 2 s, frame N at (N-1) x 2 s, auto-subtitles
`.en.srt`, `subs_compact.txt` = the subtitles per 15 s). The 1080p https formats answered 403 to yt-dlp; the m3u8 720p stream (232) worked.

What it teaches: the 2017 screen (ribbon, managers, Planes G / WCS / C / T all on Top), the Levels manager (name level 1, make level 2
with Number + Tab, name it, double-click level 1 to make it main again), the Wireframe tab, F9 (axes), Point Position (Point / Thread
Point / Cut Point modes, clicks in space), deleting (click + Delete, window + Delete, right-click > Delete Entities, Home > Delete
Entities), AutoCursor Fast Point (1,1,0 / 2,2,0 / -1,-1,0 / -2,-2,0 / -3,-3,0 / 1,-3,1), and Bolt Circle (centre at the origin, radius
5, 8 -> 4 -> 3 -> 6 holes, hole size 0.5 -> 1, Apply).

How ours was tried (offscreen, worktree build of master 38680567 + this branch, scratch XDG_CONFIG_HOME with copies of paths.conf and
icons.pack): scripts `<scratch>` (outputs in `run/`), scenes
`new;askyes:1;units:0` (an inch part) + the steps below. Test: `tools/tests/vid_drawing_check.sh` (in regress_par.sh).

## Step by step

| # | Step | Video | Mastercam (video) | Ours | Status |
|---|---|---|---|---|---|
| 1 | The opening screen: ribbon, Planes manager on the left, Top for G / WCS / C / T | 1:15-2:45 | Planes manager list Name / G / WCS / C / T / Offset; Work offset, Color, X / Y / Z origin, Comment under the list | Planes manager list with the same columns (opmanres 1948 ...); the fields under the list NOT DECODED (managers.cpp PlanesManager); our first tab is Toolpaths (the video is Mastercam **Design**: no Toolpaths product) | same list; the fields under it missing (not needed here) |
| 2 | Levels manager: Name "Geometry" for level 1 | 4:45 | Number 1, Name typed, the row shows it at once | lmgrset:name= renames at every key (FUN_180477b20) | same |
| 2a | A new part's level 1 row | 4:40 (f_0141) | Visible X, Entities 0 | **master: Visible unchecked** - a new part had no level record until an entity was stored (mcam_new_empty). init_db -> LevelData::resetLevels (decomp/mastercam_filenew.c 92, 441-462) does setLevel(1, visible, 1) | FIXED (scene.c new_file) |
| 3 | Number 2 + Tab: level 2 made and main; named "Circle Geometry" | 5:00-5:25 | the row appears, 0 entities, blue check (main) on it | level_mgr_set_main (FUN_180477e30): row 2, main, Visible on | same |
| 4 | Double-click level 1's Number cell: level 1 main again | 5:30-5:45 | the main mark moves to row 1 | **master: nothing** (the manager's double-click was not ported). LevelListCtl::OnNMDblclk FUN_180248f50 (decomp/level_picker d3.txt 1871-1910) posts OnDoubleClick for subitem 0; CSelLevel FUN_180479c20 (d3.txt 1268-1300, manager mode): Number / Name / Level set from the row, SetMainLevel(n), the row's Visible cell drawn on (r9d = 1, mastercam.dll 180479d28), UpdateData(FALSE) | FIXED (managers.cpp cellDoubleClicked, core_ui level_mgr_dblclick) |
| 5 | Wireframe tab: Points / Lines / Arcs / Splines / Shapes / Curves / Modify groups | 5:50 | 2017 ribbon | the same layout (viewer/ui/layout.txt) | same |
| 6 | F9: the axes through the origin | 6:45 | two lines across the view, the gnomon | OnDisplayInfo (mainwindow.cpp F9): the same lines | same |
| 7 | Point Position: Mode Point / Thread Point / Cut Point, Reselect greyed | 7:30 (f_0232) | the three radios live, Point on | Point on; **Thread Point and Cut Point greyed** (cui_geo.c: the point kinds' entity flags not ported) | FIXED (PP-1, video-1yGH-b: point styles 7 / 8) |
| 8 | Clicks in space drop points | 7:45 | a point per click, the command stays | a point per click (FUN_180196d20 live per click) | same |
| 9 | Delete: click a point + Delete key; window (left drag) + Delete | 8:30-9:15 | the entities go | click + Delete removes it; a plain drag from empty space draws the window (user decision XF-2, APPROVED DEVIATION - 2017's decomp: Ctrl, FUN_1804e4550 - the video does it without Ctrl), Delete removes the three points | same (window: XF-2) |
| 10 | Right-click in the view: mini toolbar + menu (Zoom Window, Unzoom 80%, Dynamic Rotation, Fit, Top / Front / Right / Isometric (WCS), GView, Delete Entities, Analyze Distance, Analyze Entity Properties) | 9:05 (f_0277) | as listed | the same menu from CONFIG/default.mtb (viewMenu) with the mini toolbar | same (menu not exercised in this run) |
| 11 | AutoCursor Fast Point: 1,1,0 Enter; 2,2,0; -1,-1,0; -2,-2,0; -3,-3,0; 1,-3,1 | 9:30-12:00 | a box at the view's top left; a point per entry | the Fast Point entry (CFastPointDlg, FUN_1800f4d80): six points at exactly those coordinates (also tools/tests/vid_input_test.sh) | same |
| 12 | Bolt Circle: the MFC dialog (res 0x281a) floats over the manager | 12:45 | dialog with icon fields | ours: the function panel with the dialog's fields (labels = the decoded parameter names, formats/wireframe.md 2223) | FIXED (BC-1, video-1yGH-b: the floating dialog 10266; OK / Apply / Help bitmaps and field colours NOT DECODED) |
| 13 | Base point: the origin; prompt | 13:00 (f_0390) | "Select position of base point" before the pick, **no prompt after it** | master kept the prompt after the pick and after panel changes it vanished; OnBoltCircle's get_event sets its prompt string to "" after every event (Ordinal_1502 with DAT_18040a2d8 "", mccad disasm 180065701-18006570d; decomp/mccad_cmds/OnBoltCircle.c 126-127) and only Apply (0x66 / 0x67, :224) loads 5844 again | FIXED (cui_geo.c geo_take / geo_panel_button) |
| 14 | Radius 5 (inch default 5) | 13:10 | 5 = the guide circle's RADIUS (holes 5 in from the centre, measured on f_0419: 219 px / 43.8 px per inch) | radius 5 (FUN_180063900: combo 0x2e4 = boltRadius +0x28 as typed) | same |
| 15 | Number 8 -> 4 -> 3 -> 6: the angle field (greyed) follows | 13:25-13:40 | angle shows 45 -> ... -> 60.0 | **master: the angle stayed 45** (greyed). FUN_1800650d0 (the dialog's sync, mccad): with Full Circle and the number radio the angle combo = 360 / n and angleBetween = it; 360 - angle < tol -> 360 | FIXED |
| 15a | The two untexted radios beside Number / Angle (Full Circle only) | 13:20 (f_0402) | # radio on, angle radio off | **master: missing**, the angle always greyed with Full Circle. 0x2828 / 0x2829 (+0x14228, OnInitDialog FUN_180063460 sets 0 at every open): radio 1 = the angle typed, n = ceil(360 / angle); the number combo enabled when !Full or radio 0, the angle when !Full or radio 1 | FIXED |
| 16 | The Arcs size 0.5 -> 1 | 13:40-13:55 | default 0.5, "a half-inch diameter"; with 1 the holes are r 0.5 (f_0419: 22 px) | **master: the field showed the radius (0.25)**. Combo 0x2e5 shows holeRadius x 2.0 and stores the value x 0.5 (spin FUN_1800637a0, OnInitDialog FUN_180063460: +0x7b80 = +0x15a0 x 2.0): a DIAMETER | FIXED |
| 17 | Points and Arcs both off | - | - | FUN_1800650d0 checks Arcs again; master let both be off (nothing made) | FIXED |
| 18 | Apply: the 6 holes stay, the prompt again | 13:55 (f_0419) | 6 circles d 1 at 60 degrees, "Select position of base point" | the same circles (r 0.5 at 0, 60, ... 300 degrees), the prompt again (fixed, 13) | same |

Not shown / not checked: the Planes manager's fields under the list (1), the right-click menu's items in this run (10), the purple Top
plane square at the origin when the Planes row is selected (f_0228: the plane display, not decoded here).

## Fixes (branch video-1yGH)
- Bolt Circle hole size = diameter: cui_geo.c panel field `hd` = hole_dia (FUN_1800637a0 l.114 / 119, FUN_180063460).
- Bolt Circle Full Circle sync and radios: geo_bolt_rad (0 at every start, FUN_180063460), the panel's two untexted radios, the angle
  = 360 / n (radio 0) or n = ceil(360 / angle) (radio 1), 360 - angle < tol -> 360, Points / Arcs both off -> Arcs (FUN_1800650d0); the
  build steps by the angle with radio 1.
- Bolt Circle prompt: none after the base point pick, 5844 again after Apply (OnBoltCircle.c 126-127, 143-160, 213-229).
- Level Manager double-click on a Number cell (FUN_180248f50 -> FUN_180479c20): level_mgr_dblclick.
- A new part's level 1 listed visible: new_file -> mcam_level_set(&F, 1, 1) (LevelData::resetLevels).
- Decompiles used: `video-1yGH/bolt_dlg*.c`, `bolt_init.c` in the scratch folder above (mccad.dll via ~/mastercam-re/ghidra_cad:
  DecompAt FUN_180061e70 (message map), FUN_1800612a0 (DDX), FUN_180063460 (OnInitDialog), FUN_1800650d0, FUN_180063700 / 37a0 / 3870 /
  3900 / 39b0 / 3a60 / 3bd0 / 3c40, FUN_180062f70, FUN_180063090).

## Left
- Point Position's Thread Point / Cut Point: DONE in video-1yGH-b (PP-1: point styles 7 / 8, their glyphs; lathe use NOT DECODED).
- Bolt Circle: DONE in video-1yGH-b (BC-1): the floating dialog 10266 with all its controls, the Rotary Axis group, Remove / Reset
  Items, Reverse, the combos' typed values, BoltCircleParams.prm (formats/wireframe.md Bolt Circle). Rows 7 and 12 now "same" except
  the OK / Apply / Help bitmaps and the field colours (NOT DECODED) and the dialog's place (ours to the right of the view).

## Checks (branch video-1yGH)
postreg 0/16; regress_par (with its build; ONLY op misc chain solid opdrag wf sess_post_test save_reopen_test stored_feed_test
verify_test vid_drawing_check vid_levels_check vid_input_test): op 2/1204 (area_tool_recalc .nc / .txt, baseline), solid 2/559 (ex_save /
ex_save_edit, baseline), wf 1/577 (bbox_cyl_pushpull, baseline), misc 0/196, chain 0/132, opdrag 0/202, sess_post 0/10, save_reopen 0/52,
stored_feed 0/4, verify_test OK, vid_levels_check / vid_input_test / vid_drawing_check 0 failed. No golden re-blessed. (A first run
without `F.lvl_dirty = 1` in new_file changed wf xf_nest_levels: the new part's level list was no longer "changed" after the first
entity; with it the level record of a new part is written from the session list as before.)
