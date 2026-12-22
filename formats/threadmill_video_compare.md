# Thread milling tutorial QbnapVCwDZ8 against ours (2026-12-21)

Video: "Mastercam Tutorial: Thread milling toolpath" (GIANG THE TOOL, 38:54, uploaded 2017-02-22), **Mastercam Mill 2017**
(title bar "Mastercam Mill 2017 E:\MASTERCAM TRAINING\THREAD MILL\F.mcam", 1:18), inch part, machine "Mill Default MM". It makes
two Thread Mill ops on a block: **1-12 UNF** (straight, ID) and **3/4-14 NPT** (taper 1.79 deg, ID), each with a new thread-mill
tool made in the Define Tool wizard, then Backplot and Verify (Mastercam Simulator). No posting is shown. There is no spoken
English and the auto subtitles could not be fetched (HTTP 429 twice), so everything below is read from the frames; about a third of
the video is a browser (Google image searches of thread mills, an Iscar catalogue page), skipped here.

Rule (user decision 2026-12-05, formats/user_decisions.md): the video only shows where to look. Nothing here is a source for ported
behaviour; each gap names the function / resource to decode. Ours follows 2017, the video is 2017, so differences are real.

Files (outside git): `~/mastercam-re/work/videos/QbnapVCwDZ8/` - `QbnapVCwDZ8.mp4` (720p m3u8 stream 232: the 1080p https formats
answered 403), `still/f_NNNN.jpg` = one frame per 3 s, **frame N at (N - 1) x 3 s**; `sheets/s_NN.jpg` (40 frames each),
`mid/p_A_B.jpg` (two full frames stacked); `ours/*.png` = our offscreen shots, `ours/ours_post.nc` = our LinuxCNC post of the op.

How ours was tried: the user's `viewer-qt/build/apprenticecam` (built 2026-12-21 08:24, master 20b5e6f8 era) through
tools/mcp_apprenticecam.py, offscreen, scripted, scratch XDG_CONFIG_HOME, on a **copy** of the 2017 courseware "Thread Milling.mcam"
(inch; one stored Thread Mill op, a solid with a 1.781 hole). Opened the stored op's dialog (every page dumped with `opctl`), then made
a new Thread Mill op as the video does: gallery Thread Mill, pick the hole, Tool page > new tool (wizard type 24 Thread Mill, TPI 12,
D 0.5, OAL 2, CL 0.5), pick it, allowance 0.005, Multi Passes 3 x 0.01 + 2 x 0.005, depth -0.6 incremental, OK, Backplot, Verify,
Post.

## 1. Step by step

| # | Video | Mastercam (video) | Ours | Verdict |
|---|---|---|---|---|
| 1 | 5:12-5:51 | Toolpaths tab > 2D gallery > Thread Mill (Holemaking group: Thread Mill, FBM Drill, Auto Drill, Start Hole) | gallery item "Thread Mill" (2D Mill Toolpaths Gallery) | same |
| 2 | 5:51 | first op of the group: **"Enter new NC name"** box (path + name, OK / Cancel / Help) | the same box (opmanres 1639) and naming rules (3.1) | same (threadmill-ui5-ncname; Probe / lathe / Auto Drill not hooked) |
| 3 | 5:57-7:42 | **Drill Point Selection** (collapsed form): Manual (arrow), Automatic, Entities, Window Points, Mask on Arc, Diameter (grey) / Tolerance 0.001, Subprograms..., Last, Sorting..., Edit..., Unselect, Unselect all, OK, Help. Prompt "Select points, press Escape when finished"; **Entities** -> "Select entities, Press <Enter> when done." + End Selection / Clear Selection buttons in the view; the arc of the hole picked | the same dialog 2300, always **expanded** (Pattern / Grid / Bolt Circle block shown); Automatic, **Entities**, Window Points, Subprograms, Last, **Sorting (Thread Mill)**, Edit, Help greyed; a pick on the solid's hole edge gives its centre + diameter (d 1.7812) | different: Entities / Window / Automatic / Last NOT PORTED; expanded / collapsed state |
| 4 | 7:57 | op dialog opens on **Toolpath Type**: Drill, Circle Mill, Point, Helix Bore, Thread Mill icons; "Point geometry (1)" and "Arc geometry (1)" with select / disable buttons; animated picture | Toolpath Type greyed; a new op opens on the page used last (s_ActivePage, here Lead In/Out) | missing (Toolpath Type page NOT PORTED) |
| 5 | 8:00 | Tool page: list (#, Assembly Name, Tool Name), Tool diameter, Corner radius, Tool name, Tool #, Length / Diameter offset, Head #, Spindle direction, Feed / Spindle, FPT / SFM, Plunge / Retract (grey with Rapid Retract), Force tool change, Comment, Select library tool..., Filter Active / Filter..., To batch | the same page (tp: controls 25463, 3561...) | same |
| 6 | 8:15-10:21 | right click > Create new tool > **Define Tool** wizard: type grid (Milling: End, Bull, Ball, Face, Radius, Chamfer, Slot, Taper, Dove, Lollipop, Engrave, **Thread Mill**, Barrel, High Feed, Custom; Holemaking ...) > **Define Thread Mill** | wizard type 24 "Define Thread Mill" with the same rows, defaults TPI 20, OD 0.25, OAL 2.5, CL 1, shoulder 1.5 / 0.2, shank 0.25, taper 45 / 0.025 (as the video), Thread form combo with the same 7 forms | same rows / defaults; preview different (section 3.3) |
| 7 | 10:21-11:15 | Finish: the tool is added **and picked** in the op: QV Thread Mill - 0.5, D 0.5, F 2.5, S 500, offsets 2 | Finish adds T2 (F 2.5, S 500, H2 / D2 - the same values) but the op's tool **stays the old one** until the row is clicked (tppick) | different: new tool not selected |
| 8 | 11:15 | Cut Parameters: **Thread pitch 0.083333** = 1 / TPI of the new tool | after the pick, pitch 0.0833333 | same value; our rule (cam2d.c `if (t->pitch > 0) p->thread_pitch = t->pitch`) has **no cited source** |
| 9 | 30:33 | 2nd op (NPT tool TPI 14, CL 0.5): Number of active teeth **7** (= CL 0.5 / pitch 0.071429), pitch 0.071429 | teeth stay 1 with a 0.5 CL / 1/12 pitch tool | missing / NOT DECODED (teeth from the tool) |
| 10 | 11:15-15:42 | Cut Parameters page (section 3.4): picture changes with the focused field; OD -> "Minor thread diameter"; direction caption **Climb / Conventional milling** follows ID / OD, hand, direction | the controls, order, ranges and the Major / Minor label are the same; **no picture**; caption fixed "Climb milling"; compensation combo Computer / Off only | different (pictures, caption, combo) |
| 11 | 14:21 | Compensation type **Wear** picked | Control / Wear / Reverse Wear only with MCAM_CUTTER_COMP=1 (B7-4 / CC-1) | user decision (DEV 3) |
| 12 | 16:03 | Lead In/Out: arc clearance 0.1, line length 0 (grey), Start at center, Perpendicular entry, Helical top / bottom; top-view picture | same controls, values, enable rule (1670 grey with Start at center); no picture | same except picture |
| 13 | 16:30-18:12 | Multi Passes: off -> tree item gets the red **disabled** icon, all greyed, blank picture; on -> green tick; Rough 3 x 0.01, Finish 2 x 0.005, spring 0; Override Feed Speed (Feed Rate / Spindle Speed) | same controls and group enable; Spindle Speed check **greyed** (in-op spindle change refused, mcmill_2d_engines 4.3); no picture; tree has no edited / disabled icons | different (icons, picture, spindle override) |
| 14 | 18:21-18:33 | Linking: Clearance plane 0.25, Use clearance only at the start and end, Feed plane 0.1, Top of thread 0, Thread depth -0.5 -> -0.6, Absolute / **Incremental**; picture on the left | same template 2837, same picture (mcmillres BMP 25741), same values | same |
| 15 | 18:33-18:45 | OK: the op in the tree ("#2 - 0.5000 THREAD MILL - THREAD MILL - 0.5", "Geometry - (1) Points", "Toolpath - 10.5K"); helix in the graphics | op 2 made, 64 motions, helix drawn | same (tree text not compared) |
| 16 | 19:09-20:36 | Backplot: thread mill drawn as a shank + an **orange disc** (the cutting length), panel with the option buttons | Backplot panel the same buttons; tool drawn grey / translucent with the wider cutting part | different colour (tool shading) |
| 17 | 19:27 | reopening the op: Multi Passes picture switches to a 3D view of the passes when "Number of rough passes" has focus | no pictures | missing (pictures) |
| 18 | 21:48 | ID + Top to bottom -> "Conventional milling"; Linearize helixes on -> Tolerance enabled; toolpath 10.5K -> 96.3K | Tolerance enable the same; caption stays Climb | caption different |
| 19 | 23:15-25:18 | teeth edited; tool edited from the op tree (double click the tool row) -> **Edit Tool** wizard (Define Tool Geometry / Finalize Properties), CL 0.5; the op goes dirty (red X) | tool edit from the tree / Tool page exists (Edit Tool wizard); not run here | not checked |
| 20 | 28:12-31:12 | 2nd op: Thread form **American National Pipe Thread**, TPI 14; taper angle 1.79; Wear; picture of the taper | taper angle 0x12a8 honoured by the engine (DLL oracle, mcmill_2d_engines 4.9) | same engine; dialog as 10 |
| 21 | 34:15-34:48 | Define Thread Mill preview toolbar: **"Import and link to custom geometry from a file."** -> Windows file dialog, a vendor .stp picked; the preview turns into the imported (teal) profile | no preview toolbar | missing (decoded in toolmanager_ui.md 2.5, NOT PORTED) |
| 22 | 36:45-38:48 | Verify in Mastercam Simulator: threads cut in yellow; **ZX Clipping Plane** (Clip Front / Clip Back / Off), "Paused due to the following stop conditions ... on operation change", **True Thread** in Quality, Move List with Move Info / Toolpath Info / Verbose (Compensation Wear / Right) | our Simulator: Verify runs (removed 0.01 in3 on the part's solid), Move List flat; Clipping and True Thread greyed | different (ModuleWorks features NOT PORTED, simulator.md) |
| 23 | - | not shown | LinuxCNC post: T2 M6, S500, G43 H0 Z.25, Z.1, G1 Z-.6, entry line + arcs, 5 radial passes of G3 helices (ours/ours_post.nc) | not compared (engine already 1:1 with Mastercam, below) |

Toolpath shape: not measurable from the video. Ours is ported function by function from bnci_threadmill and checked record for record
against the 7 stored corpus ops and 1200 DLL-run variants (taper, OD, 1-5 teeth, linearize, multi passes, leads, compensation in
control): mcmill_2d_engines.md 4.8 / 4.9. The video adds no case the DLL oracle does not cover, except the finish spindle override.

## 2. What matches
The page set and order of the op tree (bar Axis Combination), every control of Cut Parameters (2824), Lead In/Out (2969), Multi
Passes (2825) and Linking (2837) with the same ids, labels, order and enable rules, the Major / Minor diameter label switch and the
"diameter greyed for an arc picked at its centre" rule, the Linking picture, the thread-mill tool type in the Define Tool wizard with
the same rows, thread forms and defaults, the tool's feed / speed / offsets, the pitch taken from the tool, the toolpath itself,
Backplot, Verify and post.

## 3. Dialogs: layout, behaviour, ours

Cross-check note: `formats/thread_dialog_fields.tsv` is the **lathe** thread dialog (templates 2457 / 2458, CLThreadShape /
CLThreadCut), not the mill Thread Mill pages; the mill pages are in mcmill_2d_engines.md 4.7 (controls 1647..1723, 1264..588,
1668..1671, 1650..1656). Every control listed there is on our pages (opctl dumps below).

### 3.1 Enter new NC name (5:51, frame f_0118)
Small box: title "Enter new NC name", the folder path as a label ("C:\Users\Administrator\Documents\my mcam201..."), an edit with the
name selected, OK / Cancel / Help. Comes before the point selection for the first op of an empty group.
Ours (**ported**, branch threadmill-ui5-ncname, TMUI-2): viewer/core_ui/cui_ncname.c + viewer-qt mainwindow.cpp hook_ncname_dialog.
- When: InitOperation's step 2 (decomp/mccore_ops.c l.1480-1632; OpMgrFileNameNCPromptMade reset l.258) at the start of a new op
  command - gallery_pick for the 2D chain / point ops (before the chaining / Drill Point Selection: Mastercam's ctour_toolpaths & co.
  work on an op InitOperation made before), the 3D ops at their init_operation_surface (cui_chain.c ms_to_dialog). open_params hands
  the name to the op: CamParams.nci_name = op +0x170 (record +0x1d8), written by the save (mcam_saveops.c op_groups, unchanged) and kept
  by nci_write.c (its "previous op's name" copy, step 1 l.1416-1430, now only when the op has no name).
- Name: init_operation_nci_path @1805bdbb0 -> COpMgrTree::InitFileName(2) @18035e560 (opman_handlers_d1.c l.11075-11264): source
  22014 = 0 part name / 2 the insert arrow's toolpath group / 3 the newest op with NCI in the machine group (none: the l.11264-11423
  fallback: +0x434 = 1, +0x438 = 0, +0x430 = 1, again with +0x430 = 0, then "C:\Mcamx\T.mcx") / 4 the string 22015; Trim; bad
  characters -> '_' (GetBadPathCharacters @1803484c0, asm: " * / : < > ? \ |); SetFileSuffix @180353cb0 (asm: PathRenameExtensionA
  with "." + suffix); the prompt when 22012 != 0, except with 22013 = 0 when the machine group already has an op with NCI;
  add_prefix_suffix(NCIPrefix, nci_suffix). nci_suffix = ".nci" (mccore .data 0x1812e86f0). NCIPrefix = the active machine group's
  control NCI folder (mcam_saveops.c mcam_nci_dir); the box's label NCPrefix(NULL) = the control's NC folder shown through ui_path (as
  Machine Group Properties 296). OK -> build_filename_s(name, NCI folder, ".nci"); Cancel -> InitFileName fails -> the previous op's
  name stays (step 1) - except in the mode 3 fallback, whose second try (+0x430 = 0) names it without asking (as decoded).
- Box: opmanres 1639 at its template positions (178 x 73 du, static 25326 SS_WORDELLIPSIS, edit 25961 max 256, OK / Cancel / Help
  greyed); OnOK FUN_1802fc550: trimmed, a name with \ / : * ? " < > | -> the opening text put back silently, IDOK.
- Config 22012-22016 read with mcam_config_value at each new op (the user's: 1 / 0 / 3 / "NC Group" / 0 -> asked for the first op
  with NCI of a machine group, as the video; later ops take the newest op's name without asking).
- NOT DECODED / left out: IncrementFileName @18034d9c0 (22016 = 1, make unique: the name is left as it is; 22017-22019 not read);
  mode 1 (CCNCMachine::Comment of the default machine definition file: no name); the mill-turn branch (insert group +0x19e8 == 6,
  FUN_18002b490); geo_filename of a part never saved (such a part is not named, as before); the image's values of 22012-22014 when the
  configuration has none (no naming). Ours: a part's first op on a new part makes its machine group at open_params (after the
  chaining), so no group exists at the command start (no prompt). Not hooked: Manual Entry, Auto Drill / Start Hole / FBM, the
  lathe ops, Probe (their init_operation calls are not routed here).
- NC output: the post (cui_ops.c, unchanged) groups by op +0x170 and writes <base of op +0x170>.<NC suffix> in the part's folder;
  a new op's name now follows the rules (before: the previous op's, or none = "<part>-mcamui.nc").
  Seen (scene tmui_ncname_rules, thread-test.mcx-9 made by another user in X9): the stored ops carry
  "C:\Users\admin1\Documents\my mcamx9\MILL\NCI\T.nci", the new op "C:\Users\<user>\Documents\my mcam2017\MILL\NCI\T.nci"
  (this host's NCIPrefix): two NCI groups, both posted to T.NC (the second replaces the first, or the N1 Save As asks). Open
  question TMUI-2b (whether Mastercam rebases stored names to NCIPrefix on open is NOT DECODED).
- Script steps: ncname:TEXT, ncnameok (default), ncnamecancel, ncrule:KEY=VALUE, ncnamedump; scenes tmui_ncname* (op_scenes.txt).

### 3.2 Drill Point Selection, mcmillres 2300 (5:57-7:42, f_0120-f_0155; ours ours/ours_pointsel.png)
Mastercam: collapsed form (a down-arrow button at the title expands to Pattern / Grid / Bolt Circle). Buttons top to bottom: Manual
(arrow image, pressed), Automatic, Entities, Window Points; group: Mask on Arc, Diameter (grey, 1.0), Tolerance (yellow MCReal,
0.001); Subprograms... / Last, Sorting... / Edit..., Unselect / Unselect all (grey until a point); OK, Help. Prompts in the view's
prompt bar: "Select points, press Escape when finished" (manual), "Select entities, Press <Enter> when done." (Entities, with the
End Selection / Clear Selection buttons). Picked arcs get a dashed highlight.
Ours: the same controls, always expanded; live: manual picks, Mask on Arc + Tolerance, Unselect / Unselect all, OK; greyed:
Automatic, Entities, Window Points, Subprograms, Last, Edit, Help, and Sorting for Thread Mill (live for Drill only). No prompt text
seen in our shot. The manual button has no image (NOT DECODED, mcamui_dialogs.md l.483).
Needs: tp_pt_mgr's Entities / Window Points / Automatic / Last branches (decomp/mcmill_all.c @18007a6c0, FUN_18008b0d0), the
expand / collapse state, Sorting for the other point ops.

### 3.3 Define Tool wizard - Define Thread Mill (8:15-10:21, 34:15; f_0166-f_0208, f_0686; ours ours/ours_tw_thread.png)
Mastercam (WPF): left "Current Step:" list (Select Tool Type / Define Tool Geometry / Finalize Properties; Edit Tool shows only the
last two), title "Define Thread Mill", sub-caption, two collapsible groups (chevrons): **Overall dimensions** - Thread form (combo:
Unified National, Metric, Acme, Acme truncated (Stub), American Buttress Pull, American Buttress Push, American National Pipe
Thread), Threads per inch, Outside diameter, Overall length, Cutting length; **Non-cutting geometry** - Shoulder length, Shoulder
diameter, Shank diameter, three shank-style icon buttons (straight / tapered / reduced neck), Taper angle + Taper length with a link
icon. Right: preview with a toolbar (import from level, save to level, **import from file**, break link, reset profile, render menu,
"Scalable" check) and a shaded 3D tool (Mastercam watermark), the hovered dimension drawn with arrows and a scale bar ("0.7947 in").
The preview's threaded part follows Cutting length (one tooth at CL 0.083333, 10:21 vs a stack at CL 0.5). Help / Cancel / Back /
Next / Finish. Finish closes the wizard, adds the tool and selects it in the op.
Ours: the same rows, order, labels, defaults and thread forms (viewer/toolwiz.c rows_thread, threadmillview.baml); groups not
collapsible, shank styles as text buttons ("Straight Shank" / "Tapered Shank" / "Reduced Neck Shank"), a flat outline preview with
no toolbar, no dimension arrows, no scale bar; Help greyed. Finish adds the tool to the part but the op keeps its old tool.
Needs: the GAF toolbar and custom-profile import (decoded: toolmanager_ui.md 2.5, CustomFileClick ...), the 3D preview; for step 7
the op dialog's "new tool from the Tool page" path (ToolPageBase create-tool -> select, mccore toolpage decomp).

### 3.4 Cut Parameters, template 2824 (11:15-15:42, 21:48, 30:33; f_0226-f_0315, f_0437, f_0612; ours ours/ours_cut.png)
Layout (both): Number of active teeth, Thread pitch, Thread start angle, Allowance (overcut), Taper angle, Compensation type combo;
group ID thread / OD thread + Major thread diameter; group Right-hand / Left-hand thread; group Machining direction Top to bottom /
Bottom to top + caption; Linearize helixes, Tolerance (grey unless linearize or taper). Mastercam draws MCReal edits yellow
(pitch, start angle, allowance, taper, tolerance), the MCInt teeth white.
Behaviour seen in Mastercam:
- a picture on the right follows the focused control: teeth (tool side view with three red marks), pitch (helix with arrows on a
  stepped block), allowance (top view of the hole with red arrows), taper (tapered helix with red lines), ID / OD (3D part with an
  inner / outer helix), direction (3D part with a helix). Decompile: MCUIBitmap at page +0xdf5 / +0x6fa8, SetBitmap 0x651f (init,
  FUN_180192050) and 0x6524 / 0x6525 / 0x6526 / 0x6527 in the focus handlers FUN_180192530 / FUN_1801926a0 / FUN_1801926e0 /
  FUN_180192610 (decomp/mcmill_all.c l.279150-279420) - not mapped to controls yet.
- OD -> label "Minor thread diameter" (ours: same, FUN_180192db0, strings 0xa53 / 0xa54).
- the caption under Machining direction: "Climb milling" (ID, RH, bottom to top) / "Conventional milling" (ID, RH, top to bottom
  21:48; OD, RH, bottom to top 14:33). Decompile: FUN_180192d70 sets control 0x58e (1422) to mcmillres string 0xa52 - (FUN_180192c50
  != 0); FUN_180192c50 = (page +0x52c0 == 1), inverted when +0x53a8 == 1, inverted when +0x51d8 == 1 (the three radio groups).
  **Ours: always "Climb milling"** (static 1422 never updated).
- Major thread diameter greyed after an arc pick (both; ours FUN_180192050 / FUN_180191ee0 rule, cui_opdlg.c l.3031).
- tool picked -> pitch from the tool (both values agree; ours uncited) and, for the NPT tool, teeth = 7 (ours: unchanged).
- the dialog is modeless: moved around to look at the part while open (12:15-14:21).
Ours in addition: an "(ours)" marker next to the compensation combo and a status line "N circle(s), diameter D" / "0 points
defined!" (static 90003, ours). On the stored op of Thread Milling.mcam it says "0 points defined!" although the op has its point:
the count skips points whose diameter comes from 0x1298 (Hole.d = 0, point mode 0x50) - misleading, Mastercam has no such line.

### 3.5 Lead In/Out, template 2969 (16:03, f_0322-f_0327; ours ours/ours_lead.png)
Both: Entry / exit arc clearance (0.1), Entry / exit line length (0, grey while Start at center is on), Start at center (on),
Perpendicular entry (off), Helical entry/exit at top of thread (on), at bottom of thread (on). Mastercam: top-view picture of the hole
with the entry arcs and a red arrow (the clearance). Ours: same controls / values / enable; no picture.

### 3.6 Multi Passes, template 2825 (16:30-18:12, 19:27; f_0331-f_0368, f_0390; ours ours/ours_multi.png)
Both: Multi Passes check (group check), Rough: Number of rough passes (1), Stepover for rough passes (0.1 video / 0.012 the inch
part's stored op); Finish: Number of finish passes (0), Stepover (0.05 / 0.006), Number of spring passes (0); Override Feed Speed:
Feed Rate / Spindle Speed checks with their edits. Mastercam: unchecked -> every control grey, a blank grey picture and the red
"disabled" icon on the tree item; checked -> the green "edited" tick; picture: top view with the rough (cyan) / finish (red) circles,
a 3D view of the passes with "Number of rough passes" focused (19:27). Ours: same controls and group enable; Spindle Speed check
greyed (decoded 0x12c5 / 0x12c0, refused: no spindle change inside an op); no picture; the tree shows neither the tick nor the
disabled icon (the legend "= edited / = disabled" is drawn but never used on Thread Mill pages).

### 3.7 Linking Parameters, template 2837 (18:21-18:33, f_0368, f_0372)
Both: picture on the left (tool over a threaded hole with red leader lines), Clearance plane 0.25, "Use clearance only at the start
and end of operation", Feed plane 0.1, Top of thread 0, Thread depth, one Absolute / Incremental pair for the depth. Ours: the same,
picture mcmillres BMP 25741 (opctl). No difference seen. (Our shot of this page was not saved; opctl dump only.)
**Corrected (threadmill-ui3)**: the page showed NO picture in either icon mode (pf_pic had no case for static 2940; the 25741 above was the
generic Linking page's). Decoded: HSTThreadmillLinkPage ctor FUN_180193610 (ToolpathPageBase 0xb15 = 2837): CButton 1059, MCReal 1650 / 1651 /
1653 / 1654 (all 6 places), MCRbutn 1655 (count 2, MapToDlg FUN_1801939a0), MCUIBitmap 2940; InitPage FUN_1801938e0 SetBitmap 0x6530 (25904)
on the first InitPage only; message map 0x18034d7f0 = EN_KILLFOCUS of 1650 / 1651 / 1653 / 1654 -> FUN_180193bc0: UpdateData(TRUE), Top of
thread's MCReal minimum (+0xbf0) = Thread depth's value, CWnd::UpdateWindow on Top when depth > top, SetPageDataChanged(1) (vtable +0x388,
mccore import). No enable / grey rule, no per-field picture, no associative / Select buttons, one Absolute / Incremental pair (0x1250) - ours
has the same controls and the radio (batch 8). Ported now: the picture (cui_opdlg.c pf_pic case 2940). NOT ported: Top's minimum = depth - what
MCReal does with a value below its minimum is UIEditReal::Validate (uictrls 0x180013de0), its message not decoded (question TMUI-4).

### 3.8 The op dialog frame (all pages)
Mastercam tree: Toolpath Type, Tool, Holder, Cut Parameters (Lead In/Out, Multi Passes), Linking Parameters (Home / Ref. Points),
Planes (WCS), Coolant, Canned Text, Misc Values, Axis Control (**Axis Combination**, Rotary Axis Control); ticks on edited pages;
Quick View Settings: Tool, Tool Diameter, Corner Radius, Feed Rate, Spindle Speed, Coolant, **Tool Length**, Length Offset,
Diameter Off..., Cplane / Tpl..., **Axis Combin... Default (1)**; buttons OK / Cancel / **Apply (+, live after an edit)** / Help.
Ours: Axis Combination missing from the tree; Toolpath Type, Holder, Axis Control, Rotary greyed; QV without Tool Length / Axis
Combination; no edited / disabled icons; the + button greyed throughout; a "Defaults file (ours)" caption in the toolbar row.

### 3.9 Backplot (19:09-20:36, f_0384, f_0413; ours ours/ours_backplot_tool.png)
Mastercam: the VCR bar over the view, the small Backplot panel (expand arrow, option buttons, OK / Help); the thread mill drawn
shaded with an orange disc / stack for its cutting length. Ours: the same bar and buttons, the details pane (Details / Info) when
expanded; the tool drawn grey translucent. Needs: the backplot tool colours for the cutting part (Backplot tool rendering).

### 3.10 Mastercam Simulator - Verify (36:45-38:48, f_0736-f_0778; ours ours/ours_verify.png)
Mastercam: Verify tab groups Operations, Toolpath, Display, Vectors, Analyze, Clipping (3/4, XY / YZ / ZX Clipping Plane with
Clip Front / Clip Back / Off), Quality (Accurate Zoom, Reset Zoom, Show Edges, Turbo Mode, True Thread); a yellow stop-condition
balloon "Paused due to the following stop conditions. Press Play, Step or Fast Forward button to continue. - on operation change";
Move List grouped (Move Info / Toolpath Info / Verbose). Ours: our Simulator with the Home tab, Verify mode, flat Move List,
Clipping / True Thread greyed (ModuleWorks, simulator.md 3.1 / 15). Not new: already listed in sim_video_compare.md.

### 3.11 Message boxes
None seen in the video apart from the stop-condition balloon. Ours: none either (the op made without warnings).

## 4. Gaps, ranked (what each needs)
1. **Cut Parameters direction caption** "Climb / Conventional milling": ours always says Climb; Mastercam flips it with ID / OD,
   hand and direction (half of the 8 cases are Conventional). Decoded already: FUN_180192d70 / FUN_180192c50 (above) + the radio handlers that call it; needs the strings 0xa51 / 0xa52
   read from mcmillres and the call sites checked. Small.
2. **New tool not selected after Define Tool > Finish** from the op's Tool page (Mastercam picks it, QV and feeds follow). Needs the
   Tool page create-tool path (mccore ToolPageBase, decomp/mccore_toolpage.c) traced to its select call.
3. **Teeth (and pitch) from the thread-mill tool**: Mastercam set Number of active teeth to 7 = CL / pitch for the NPT tool (30:33);
   ours leaves it and our pitch-from-tool line in cam2d.c is uncited. Needs: find where op +0x11c0 (rec 0x1228) / +0x11f0 (0x1258)
   are written at a tool pick for opcode 100 (CToolProp / HSTThreadmillCutPage UpdateCtrlData-like code near l.278941-279112, or
   mccore init_op_tool_info); the decompile's other writes (l.84418 / 121647 / 203001 ...) are other ops.
4. **Page pictures** on Cut Parameters (per focused control), Lead In/Out and Multi Passes (on / off, per control). Needs the bitmap
   id per control from the focus handlers (FUN_180192530 / 1801926a0 / 1801926e0 / 180192610 for 2824; the HSTThreadmillLeadIOPage /
   HSTThreadmillMultipassPage classes near l.279838 / 280524) and the bitmaps from mcmillres.
5. **Toolpath Type page** (hole-op type switch + Point / Arc geometry counts and buttons): TreeStyleDlgBase::ChangeOperationType and
   the point-op type page, NOT PORTED for every op.
6. **Drill Point Selection**: Entities (arc / point entities with Enter), Window Points, Automatic, Last; Sorting for Thread Mill; the
   collapsed form. tp_pt_mgr branches (@18007a6c0 / FUN_18008b0d0).
7. **Enter new NC name** prompt for the first op (InitFileName).
8. **Define Thread Mill preview**: GAF toolbar incl. "Import and link to custom geometry from a file" (decoded in toolmanager_ui.md 2.5,
   not ported), 3D shaded preview with dimension callouts and scale bar, collapsible groups, shank-style icons.
9. **Op tree / frame**: edited / disabled icons on page items (Multi Passes off), Axis Combination page and QV rows Tool Length / Axis
   Combination, the Apply (+) button.
10. **Backplot** tool colour for a thread mill's cutting part (orange in Mastercam).
11. Ours-only status line "0 points defined!" on a stored op whose points have no circle diameter - misleading; either count every
    point or drop the line (it is ours, no Mastercam source).
12. Already known / decided, not new: compensation Control / Wear / Reverse Wear behind MCAM_CUTTER_COMP=1 (DEV 3); finish-pass spindle
    override refused; Simulator Clipping / True Thread / grouped Move List (sim_video_compare.md).

## 5. Status (branches threadmill-ui, threadmill-ui2, threadmill-ui3, 2026-12-21)
| gap | status | source / where |
|---|---|---|
| 1 Climb / Conventional caption | **DONE** | FUN_180192d70: control 1422 = mcmillres 0xa52 - FUN_180192c50 (2641 "Climb milling" / 2642 "Conventional milling"); FUN_180192c50 = (hand 0x12a0 == 1) ^ (direction 0x12a2 == 1) ^ (OD 0x1290 == 1). cui_opdlg.c pf_emit |
| 2 Define Tool from the op's Tool page selects the tool | **DONE** | ToolPageBase::AddNewTool (mccore 0x180882990, decomp/mccore_toolpage.c l.2897-2903): FillList + SetSelectedTool(new slot) + UWM_TOOL_CHANGED. Ours ran it only when the front end rebuilt the Tool page (tp_new_tool_done from opdlg.cpp buildTool); now cui_toolwiz.c tw_finish calls it, tw_cancel clears otp_wait_new |
| 3 teeth / pitch from the tool | **DONE** | (a) new op: init_op_tool_info (mccore 0x18004c100, decomp/mccore_toolfilt.c l.5575-5586): tool type 0x18 + opcode 100 -> teeth 0x1228 = (short)ceil(cutting length tp_tool +0x290 / pitch), pitch 0x1258 = IsMetric ? tp_tool +0x18 : 1 / +0x18 (cam2d.c cam_init_op_tool_thread, called by cui_opdlg.c pf_newop_tool_steps). (b) tool pick / new tool: HSTThreadmillCutPage UWM_TOOL_CHANGED FUN_1801928d0 (run-time map FUN_180191fd0): op tool type 24 -> teeth = ceil(GetCuttingDepth / TlToolMill +0x970), pitch only when teeth > 1, pitch edit read only iff teeth > 1; only when the Cut page was shown in the dialog (+0x1570, as pf_area_mapped) (cui_opdlg.c pf_thread_tool_changed). Pitch read only also from OnSetActive FUN_180192720 (teeth > 1) and the teeth kill-focus FUN_180192570 (type 24 and teeth > 1). (c) the uncited `if (t->pitch > 0) p->thread_pitch = t->pitch` removed from cam2d.c cam_params_from_tool and cam_fileop.c cam_defaults_from_file (GetToolProperty copies op_tool_info only) |
| TMUI-3 op page numbers | **DONE** (threadmill-ui3) | every MCReal edit shows make_mcreal_str (mccore 0x1804dd8d0): "%.*f", trailing zeros cut to one after the point, "$$$$$$$$$$$$$$$" at 1e38. Places (DDX_ProcessEditReal 0x1804dbd20): MCReal +0xd94 when > 0 - 6 from MCReal::MCReal(void) 0x18050f570 and from the virtual Init(v, min, max, -1) 0x18050faa0 (all of mcmill / mcmsurf but HSTCtourWallPage 3306 / 3307 and HSTFinCtourPage 3314 / 3316: 3; the dropped stack argument read from the disassembly), SetPrecision 0x180510820 only on the Planes page. Ours: core_ui mcreal_str (cui_ecp.c), cui_opdlg.c pf_num / pf_places (template pages), cui_toolpage.c (Tool page 3561 ... 3581: 6, HEM 10210: 4 from ToolPageHEM::InitHemCtrls). Not changed: the lathe pages (mclathe Init calls with other places, e.g. CLFaceProp::InitZFinEd n_places_an, not mapped), the Quick View ("%g", GetDisplayString) |
| TMUI-1 (b) Cut page before it is shown | **decoded, no change** | ToolpathDlg::OnInitDialog 0x180893000 -> MakePages (TreeStyleDlgBase 0x18090a700 -> ToolpathDlg 0x1808926a0) only adds page objects (AddPage vtable +0x538 = 0x180895050); InitPages(0) -> TreeStyleDlgBase::InitPage 0x18090a480 skips pages without a window; ActiveNewPage 0x18088f870 creates a page (MakePage +0x550) and runs its InitPage only when it is activated (+0x1570 == 0); ToolpathDlg::OnToolChanged 0x180894a20 sends UWM_TOOL_CHANGED only to pages with +0x1570. So teeth follow a picked tool only when the Cut page was shown in that dialog - ours already (pf_thread_mapped). The video's 2nd op: the dialog opened on the Cut page (s_ActivePage) |
| 4 page pictures | **DONE** (2824 / 2969 / 2825) | message maps read from mcmill.dll (2824 static 0x180478090, 2969 0x18034d180, 2825 0x18034dda0), one-instruction EN_SETFOCUS handlers disassembled. 2824 (bitmap +0x6fa8): InitPage 0x651f; focus 1647 0x651f, 1659 0x6520, 1660 0x6521, 1661 0x6522, 1723 0x6523; click 1677 0x6524, 1678 0x6525, 1690 0x6526, 1691 0x6527. 2969 (+0x3180): InitPage 0x652a; focus 1668 0x652a, 1670 0x652b; click 1714 0x652c, 1711 0x652d, 1645 0x652e, 1671 0x652f. 2825 (+0x7e38): InitPage 0x648b, MapToDlg 0x648c when 0x8a8 on (FUN_1801943b0); focus 1264 0x648a, 1267 0x6485, 1271 0x6488, 1275 0x6489, 580 0x6484; clicks do not change it. Ours: the bitmaps from the user's icon pack (mcmillres_BMP_*), picture set at the dialog's open / first show. Not ported: how a disabled MCUIBitmap (2825's buddy of the unchecked group) draws - the video's "blank grey" picture |
| 5 Toolpath Type page for the hole ops | **part DONE** (threadmill-ui4) | template 2800 generated into cui_opfields.inc (tools/gen_opdlg_fields.py PAGES; only its rows added - the generator no longer reproduces the committed file as a whole, so the rest was left as committed). Page = HSTPtBasedPage (ctor FUN_180186790): list 25468 items InitMethodMap FUN_180186eb0 (opcodes 2 / 0x12 / 0x13 / 0x6a / 100, names mccoreres 5022 / 4343 / 4423 / 4397 / 4394), images opmanres PNG 0x61e6..0x61ea (24 x 24; not in the user's pack - tools/extract_icons.py extracts 25057-25061 only - so the pack mode shows names only until the pack is rebuilt); picture 2201 UpdateExampleBitmap FUN_180187920 0x654e..0x6552; counts 1166 / 1167 FUN_180187b20 ("(%i)" of op +0xd4; 1167 empty for 0x13). **Type switch ported** (cui_ops.c pp_change_type): CheckForType FUN_180186950 -> TreeStyleDlgBase::UpdateTree 0x18090a790 -> ChangeOperationType 0x180909ab0 (init_operation(new opcode, read defaults 0): DT-1 previous op or the defaults op; then the old op's id, tool, tool block record 0x348..0x5d0, holder block, NC name, geometry; no toolpath). **threadmill-ui5 (TMUI-5)**: Point as the new type ported: list_op_copy(old, new, 4) (mccore 0x1800b8700, decomp/align/core_oplist.c l.1934-2256) leaves a drill point TP's +0xd8 at init_tp_ent's -1e38 (mccore 0x18004d5a0, decomp/mccore_tptools.c l.171; the selection's stores l.78017 / 78057 / 78162 write no motion code) and bnci_point_toolpath (@1801a6d90, l.294036) takes (int)+0xd8 & 0xffff = 0: every point a rapid (Hole.mode 0); op_geom_compatible NOT DECODED (taken as compatible). A stored op's type change ported: mcam_saveops.c (retype) writes it from the new type's base (DT-1 previous op / defaults library) with the old record's place +0xe6, tool info block 0x348..0x5d0, holder block 0x1200..0x1210 and NC name 0x1d8. Select / Remove live (cui_opdlg.c pt_type_push): 880 / 881 / 883 = tp_pt_mgr modes 0 / 2 (same branch, l.82859) = the Drill Point Manager on the dialog's op (cui_drillpm.c dpm_open_pending; the dialog suspended, SetPageDataChanged(1) after); 882 = mode 0x10 = the Drill Point Selection, its picks appended (case 0x13 l.77800-77820, +0x88 += picks); for a Point op 880 = run_tp_pt_bar(1, ..) (picks appended), 881 = run_tp_pt_delete_bar (l.295424 -> FUN_1801a7230: prompt 2561 "Select point to delete", the nearest point deleted, again while points remain, Esc ends); 882 / 883 greyed for Point (FUN_1801878c0). A method set in these selections is kept for a drill op only (tp_pt_mgr l.82946-82949; the others' op is read back from its entity at l.82881-82937). Not ported: FUN_1801879e0 (called when dialog +0x2184 is set; NOT DECODED). Default icons: drawn list images and example pictures (opdiagram.cpp typeIcon / pttype). Scene op_scenes.txt tmui_type |
| 6 Drill Point Selection | **part DONE** (threadmill-ui2) | **Sorting for every 2300 op (TMUI-1, decoded)**: SetControlsState @18008d700 greys Sorting 336 (and Last 334, Subprograms, Mask on Arc) only with DAT_1804f17ed (Reselect 1); the method lives in the op: FUN_1800711b0 (l.75789-75798) loads it at every store of picked points, ShowSortingDialog (l.94886-94896) / FUN_180073610's sort case (l.91549-91557) write it (op dirty): opcode 0x12 Circle Mill +0x12d2 (record 0x133a), 0x6a Helix Bore +0x125a (0x12c2), any other +0x1202 (0x126a); tp_pt_mgr's end write (l.82946-82949) and its load at open (l.82870-82873) are Drill only. For Thread Mill 0x126a is bytes 2-3 of the allowance double 0x1268: Mastercam stores the method there, ours too (cui_chain.c pt_sort_to_op: an 8-byte patch of 0x1268 with those bytes; an allowance edit afterwards replaces it, as MapToOp does). Effect on the allowance: a denormal for 0, else a change in the last mantissa bits (2^-36 relative): no NC change. **Collapsed / expanded**: newDialog @18008e050 template 0x115 (277, 152 x 236) / 0x8fc (2300) by +0xc650 = DAT_1804fbe51 (bss: collapsed at the session's first selection; forced collapsed with DAT_1804f17ed, ctor l.93547-93551), OnExpandBtn @18008c6b0 flips it; ours DrillDialog::rebuild + the UIVertDialog title icon. **Manual button image**: SetButtonBitmaps @18008d5e0: mcmillres BMP 0x984 (2436) on 2954 and on 344, static 3010 BMP 0x11b (283). **Last**: OnLastPb @18008c940 -> FUN_18006fe50(op, 5) (l.74866-75056): list_op_get_prev (mccore 0x1800be800: same opcode, greatest op id below the op's, any group); dirty -> warning 0x95e "Previous drill operation needs to be regenerated!"; else its points not already in the list appended, then stored (case 0x13). Ours cui_chain.c drill_last (the op's line / arc records, kinds 2 / 3, not ported). **Entities / Window Points (threadmill-ui3)**: OnEntitiesPb / OnWindowPtsPb -> FUN_180073610 cases 5 / 6 -> FUN_18006fe50(op, 3 / 4) -> FUN_180065d70: Entities = SelectEntsOrdered (mask 0x8f, prompt mccadres 2380 + 4847 + 8924), the picks in order: point 'P', line / spline ends 'E' (TP +0xb8 0 / 1), arc centre 'C'; Window Points = mcmillres 2511, get_window_corners, mark_window_sm with sel_mask_type type word 1 (points only), Inside, database order; duplicates filter, 0x962 / 0x95f messages; ours cui_chain.c drill_ents_*, the save links an 'E' point to its curve (mcam_saveops.c mcam_hole_src). Not ported: solid edges (ps_edge_to_mc_curve_struct), the selection bar's End / Clear Selection. **Automatic / Edit... / Subprograms... (threadmill-ui5-dps, TMUI-5)**: Automatic = FUN_18006e0e0 (three point picks 2382-2384, search, 'P', not sorted); Edit... = FUN_180075be0 / FUN_180075e50 -> CDrillChangeAtPt 2299 (OK FUN_18007bbb0), also the Drill Point Manager's Change at point (19, FUN_1800833f0); Subprograms... = case 0x10 -> CSelOpDlg 320 (kind 0x17 records, op +0x34): see formats/drill_point_manager.md 7 / 8 (toolpath of own feed / dwell / jump / manual entry / stop and of subprograms: NOT PORTED / NOT DECODED, refused); Last copies kind 1 points only (FUN_18006fe50 case 5). Open: Last's line / arc records; the Drill Point Manager for non-Drill ops (decoded: FUN_180088350 writes the method per opcode 0x12 +0x12d2 / 0x6a +0x125a / else +0x1202; cui_drillpm.c dpm_open still refuses them) |
| 7 Enter new NC name | **DONE** (threadmill-ui5-ncname, TMUI-2) | see 3.1: cui_ncname.c (InitOperation step 2 -> init_operation_nci_path @1805bdbb0 -> COpMgrTree::InitFileName(2) @18035e560 -> PromptNewNciPath @180365070, dialog opmanres 1639), config 22012-22016; IncrementFileName / mode 1 / mill-turn NOT DECODED |
| 8 Define Thread Mill preview | **part DONE** (threadmill-ui4-twiz) | toolmanager_ui.md **2.5a**. (a) GAF toolbar (tooldefinepageview.baml): the five Ribbon buttons + the Render split button + «Scalable», WizardStrings tooltips, CanExecute of GeometryPageViewModel / ToolWizardPageViewModel (cui_toolwiz.c tw_gaf_*); Break link (warning BreakToolProfileLink, CustomDisplayType 3), Reset (OnDropProfileClick), Render Mastercam / Imported (RenderImportedToolInWizard, session only), Scalable ported; level import / save to level / file import (CustomFileClick -> LoadCustomToolProfileFromFileIntoTool: native RetrieveCustomProfileFile / RetrieveCustomProfileFromFile / MCDXFToToolProfile.dll) decoded, greyed NOT PORTED. Icons: pack `uxshared_*.png` (tools/extract_icons.py uxshared_icons), else ours drawn. (b) groups as UXSharedResources AdvancedExpander (thread mill / non-cutting views: BasicContent only). (c) shank styles as 16 px image buttons with tooltips, the taper tab's LinkedFields. (d) the preview: tp_build profile split at CuttingDepth / ShoulderLength in the config colours 5064 / 5063 / 5062, background 5007 -> 5009 (5041), the focused box's AddDimensionLines line (toolwiz.c tw_dim_line), Top view. Approximated: the shading, the gradient direction, arrows / leaders, the fit; not drawn: the scale bar (native, NOT DECODED), watermark. Test: tool_scenes w_wiz_tm_define / w_wiz_tm_gaf / w_wiz_adv_groups; shot img/tmui4_default_define_thread_mill.png **threadmill-ui5-twiz (toolmanager_ui.md 2.5b):** scale bar and backdrop (ours without the pack), RenderImportedToolInWizard kept (toolmanager.options), custom profiles stored (.tooldb TlProfileData, part archive, project TOOLPROF), drawn (rendered / outline), imported from .dxf (layers CUT / NOCUT; the DLL NOT DECODED), saved to a level (Select Level); level import and STEP / Mastercam file import still NOT DECODED (the video's .stp import, row 21, stays missing). Shots img/tmui5_preview_*.png |
| 9 op dialog frame | **partly DONE (threadmill-ui5)** | **Tree icons**: image list 16x16 from mccoreres 1477 / 1509 / 1498 (OnInitDialog, decomp/mccore_tpdlg_frame.c ~l.970-1003); SetTreeClean / Dirty / Disabled 0x18089bb10 / bbb0 / bcc0 only from OnPageDataChanged 0x180893c70 (lParam 1 dirty, 2 disabled, else clean). The red icon of an unchecked Thread Mill Multi Passes: the page's own SetPageDataChanged override FUN_180194820 (vftable 0x18034d988 +0x388, ~l.280890) posts 2 while group 2945 is off, only once the page has a window; callers InitPage FUN_1801941a0 (0), 2945 / 586 / 588 clicks and the edits' EN_CHANGE (1), Apply's SetAllPagesDataChanged(0) - ported (cui_opdlg.c pp_page_changed; so Apply is not enabled by edits under an unchecked group). **QV Tool Length**: [rbp+0x268] = tool record +0x298 = OAL (decomp/mccore_tpdlg_qvdata.c l.80-150) - ported (row 6). **Disabled picture**: UIBitmap::DrawItem 0x1800019d0 -> RenderDisabledBitmap 0x180001ea0 -> mfc120 ordinal 2129 = AfxDrawGrayBitmap 0x18027dd68 (mask = neither the (0,0) colour nor white; BTNFACE fill; BTNHIGHLIGHT at +1,+1 then BTNSHADOW) - ported for the 2825 picture 2941 (greyed with 2945; opdlg.cpp grayBitmap; default-icons mode: our diagram through the same rule). **Apply (+)**: bitmap 7004 via UIDialog::AddDefaultBitmapButtons 0x1800094f0 (the module handle +0x14d8 NOT DECODED; pack key as before). Open: QV Axis Combination 8536 (HSTAxisComboSelectPage::GetCustomizableData 0x1803b0d80 = CAxisCombination::Name of the machine's combination op +0x11bc) and the Axis Combination page 6569 (CAxisComboSelectTreeCtrl from MCMachineDef.dll, its Load NOT DECODED) - not ported |
| 10 Backplot cutting-part colour | **decoded: no such colour** | the 2017 backplot tool has one colour: backplotbnci FUN_67d16db0 builds one profile list (no per-segment colour), backplot.dll FUN_66d35aa0 / FUN_66d37370 draw every tool segment in ModelVisualOptions +0x40 (bp_tool_color) and the holder in +0x38; config 5062 / 5063 / 5064 (shank / shoulder / cutting) are read only by mccore Cnc::Tool::AssemblyProjectionApp FUN_180b65680, not by backplot / backplotbnci / mcverify. The orange in the video sits where the tool has swept = most likely Backplot Quick verify in bp_verify_color 138 (255,102,0) - Quick verify NOT DECODED (backplot.md 13.5), not ported |
| 11 "0 points defined!" | **DONE** | the ours status line (PFO_HOLES on 2824 / 25592 and the row page) removed: Mastercam's pages have none |
Test: op_scenes.txt tmui_cut / tmui_newtool / tmui_sort (threadmill-ui2: collapsed / expanded, Sorting on a Thread Mill op, Last).
threadmill-ui2 checks: postreg 0/16; thread_oracle worst 0.013 mm (as 4.8), nciw thread ops all records equal, thread_dll_oracle seed 1
300 / 300; suites as baseline (op: area_tool_recalc x2) except ui_text_check 44 (baseline 43): the new one is the Thread Mill Cut page's
allowance edit showing "3.23791e-319" after a sort (the method in bytes 2-3 of the 0x1268 double); since threadmill-ui3 (TMUI-3)
it shows "0.0" as Mastercam's make_mcreal_str does.
threadmill-ui3 test scene: op_scenes.txt tmui_ents (Entities / Window Points on Thread Mill and Drill, save + reopen).
threadmill-ui4 (2026-12-21): TMUI-4 Top of thread minimum (scene tmui_valid), Toolpath Type page 2800 (scene tmui_type), lathe page
numbers at the MCReal's places (TMUI-3a, branch threadmill-ui4-lathe, formats/lathe.md 19.11), Define Thread Mill page (gap 8, branch
threadmill-ui4-twiz, toolmanager_ui.md 2.5a). Checks on the merged tree: postreg 0/16; thread_dll_oracle seed 1 300 / 300; thread_oracle worst
0.01305 mm (as before); nciw thread ops all records equal (BRACKET4 / bracket4-dashed 18 / 19, thread-test 2 / 4); op 2/1216 (area_tool_recalc,
baseline) after blessing 74 scenes (the point ops' Toolpath Type tree item no longer grey; pw_* page 1 now the 2800 page) and the lathe
branch's 22 (number text only); chain 0/132, misc 0/217, opdrag 0 failed, tool 80/235 (the LIB.sql baseline), save_reopen, pf_roundtrip
and the lathe suites rc 0; ui_text_check 43: the 13 Tool page feed edits and the Sorting group title accepted in ui_text_known.txt (user
answer 2 (a) / template layout), + "American National Pipe Thread" in the Define Thread Mill Thread form combo (decoded 150 px; question).
No NC changed.

### 6. Default icons (no icon pack) - threadmill-ui3, 2026-12-21
User request: every picture the Thread Mill and hole-op pages show with the pack must have a drawn picture of ours with no pack (same place and
size, the same idea, never Mastercam's bitmaps). Ours (viewer-qt/src/opdiagram.cpp, chaindlg.cpp), drawn from the live values:
| Place | Pack picture (by the decoded rule) | Ours with no pack |
|---|---|---|
| Cut Parameters 2824 static 2944 | 0x651f teeth, 0x6520 pitch, 0x6521 start angle, 0x6522 allowance, 0x6523 taper, 0x6524 / 0x6525 ID / OD, 0x6526 / 0x6527 right / left hand (pf_tmc_pic) | tmcut: the tool with its active teeth bracketed; the thread in section (ID hole / OD stud, teeth one pitch apart) with the tool's helix (near side solid, far dotted), the pitch dimension, the taper line; plan views for the start angle (arc from 0) and the allowance (offset path, arrows) |
| Lead In/Out 2969 static 2942 | 0x652a arc clearance, 0x652b line length, 0x652c start at center, 0x652d perpendicular entry, 0x652e / 0x652f helical at top / bottom (pf_tml_pic) | tmlead: plan of the entry (line + arc onto the path circle, from the centre / perpendicular), dimensions; section with the helical ramp at the top / bottom (red when on, dotted when off) |
| Multi Passes 2825 static 2941 | 0x648b / 0x648c off / on, 0x648a / 0x6485 rough number / stepover, 0x6488 / 0x6489 finish number / stepover, 0x6484 spring passes (pf_tmm_pic) | tmmulti: one path circle per pass (rough green, finish purple, spring dashed), the focused kind red, stepover dimensions |
| Linking 2837 static 2940 | 0x6530 (InitPage FUN_1801938e0; was missing in both modes) | tmlink: the thread mill above the tapped hole, levels C / F / T / D with leaders to the rows |
| Drill Point Selection title | uictrls icons 7021 / 7022 (expand / contract) | an arrow down / up |
| Drill Point Selection manual / Pattern position buttons | mcmillres 2436 (a pointer) | a pointer arrow |
| Drill Point Selection pattern picture 3010 | mcmillres 283 | a target in quarters |
| Sorting dialog (2D / Rotary / Cross buttons, start picture) | mcmillres 0x96f.. / 0x162.. / 0x18c.., 0x112, keyed 0xc0c0c0 | each method run by our decoded sort (drill_sort_run) on sample points - a 4 x 3 grid, two rings, a cylinder about X seen from its end - joined in their order, the first red; a red plus |
**Also fixed with the pack**: the Sorting dialog's buttons showed the method names - the key "mcmillres_BMPK_N" (no "#file:", no ".png") never
matched the pack; the start picture the same. Now the pack's bitmaps (BMPK, else BMP keyed 0xc0c0c0).
**Toolpath Type page (threadmill-ui4, TMUI-4 gap 5)**: no pack - the list's five 24 x 24 images and the example picture 2201 drawn by
opdiagram.cpp (typeIcon / pttype: Drill and Helix Bore and Thread Mill in section with the tool, Circle Mill and Point in plan); with the pack -
the example pictures mcmillres_PNG_25934..25938 (in the pack), the list images opmanres_PNG_25062..25066 only after the pack is made again
with tools/extract_icons.py (it now extracts them; the user's current pack lacks them, so the list shows names only). Shot (ours, no pack):
formats/img/tmui4_default_type_page.png.
Shots (default icons, ours only): formats/img/tmui3_default_thread_pages.png (Cut: teeth, pitch, start angle, allowance, taper, OD, left hand; Lead: arc clearance, perpendicular, start at center, helical top / bottom; Multi Passes off / on), tmui3_default_link.png, tmui3_default_dps_sort.png (Drill Point Selection expanded + a Rotary sort column). The pack-mode
shots compared against them are not committed (Mastercam bitmaps).
threadmill-ui3 checks: postreg 0/16; thread_oracle worst 0.013 mm (as before), nciw thread ops all records equal (BRACKET4 18 / 19,
thread-test 2 / 4), thread_dll_oracle seed 1 300 / 300; suites misc / chain / opdrag / post_oracle / sess_post / stored_feed rc 0,
save_reopen 0 / 52, op 322 differ before the bless = 317 number-text-only + 4 Thread Mill files gaining the Linking picture line
(blessed) + area_tool_recalc (baseline) + tmui_ents (new); pf_roundtrip blessed (probe values follow the "0.0" text, 0 FAIL);
ui_text_check 57 (baseline 43): +13 Tool page feed edits whose 6-place text ("338.988376") is wider than the 40-unit edit
(Mastercam's edit scrolls the same text), +1 Sorting "Sort Method" group title over the first bitmap button.

### 7. threadmill-ui6 (TMUI-6, 2026-12-22): the user's answers 1-7 and the rest of "What is left"
Decodes made for this branch (Ghidra / objdump, scratch; the addresses are the evidence) and what was ported:
| item | status | source / where |
|---|---|---|
| 1 stored NCI names from another machine (TMUI-2b, answer (c)) | **decoded, ported (naming + post grouping)** | Mastercam rewrites them at open: the open finish FUN_1802d1b60 (~/mastercam-re/work/probe/dump/mccore_file_open_finish.c) l.413 FUN_1802cc350 = op_paths_ok(op, 0, msg, 1) - a folder that does not exist -> build_filename_s(name, NCIPrefix(group), ext) (dfltNCIPrefix when the group's is missing; the box mccoreres 5028 / 5253 / 5217 once per open); l.733 FUN_1802a8ce0, always - an op +0x170 folder that differs (CompareNoCase) from its group's CCNCMachine::NCIPrefix(1) gets that folder + base + ext, SetOperation(op, 0, 1). Also COpMgrTree::LoadTree / PostSelected -> ValidateNciPaths (op_paths_ok(op, 1)) and CheckOpPath (AddListAndInit). The NC file at post: build_filename(NCI name, the group's NC folder NCPrefix(NULL), NC suffix) (CBatch FUN_180023fa0 l.26480 / FUN_180023500 l.25676) - the NCI name's folder is not used. Ours: cui_ncname.c ncn_rebase_stored (the active group's folder; another group's NCIPrefix not read) on every read of a stored op's name (naming rules, cui_ops.c post grouping): thread-test.mcx-9's X9 names and a new op's now make one program T.NC. Not ported: the message box; the save of the rewritten name (a re-saved stored op keeps its record's bytes); the NC folder at post (ours: the part's folder, as before) |
| IncrementFileName / mode 1 / mill-turn | **IncrementFileName ported**; mode 1 and mill-turn decoded, not ported | IncrementFileName @18034d9c0 (asm 0x18034dba4-0x18034dbce): "" -> "-", the last delimiter (case-sensitive), none -> base + delim + INC, else every digit after it + INC (LONG_MAX -> fail), folder / extension put back, exists = file_exists; InitFileName (opman_handlers_d1.c l.11088-11141) loops (always one bump) while the file exists or the base equals an op's NCI base (OMgetNciPathsFromOperations, CompareNoCase); delimiter 22017 (inside "((( )))"), increment 22019; 22018 not passed (cui_ncname.c ncn_increment). Mode 1: CCNCMachine::Comment (machine +0xe35) of FullPath(machDefFile, product_number()) (opman_handlers_d1.c l.11201-11214) - the default machine definition file's reader is not here: NOT PORTED (no name, as before). Mill-turn (init_operation_nci_path @1805bdbb0, decomp/xformop/xform_assoc.c l.46687-46775): insert group +0x19e8 == 6 with a name at +0x250 -> build_filename_s(group +0x250, NCIPrefix(g), ".nci"), no rules / prompt; the function returns early with ProdBits & 0x10 once prompted - NOT PORTED (no mill-turn groups) |
| prompt for other commands | **Manual Entry hooked**; the others decoded, not hooked | InitOperation calls init_operation_nci_path in both branches: every init_operation caller is named (no-NCI opcodes 0x51 / 0x67 / 0x8b / 0x68 / 0x88-0x8a: ""). Manual Entry manual_entry_assoc -> init_operation(0x11) (mcmill l.285099) - ported (cui_manual.c manual_open_new). Auto Drill: the temporary op at command start (FUN_180090b10 l.96848, opcode 2; 0x68 with the param_1 flag: none) and each made op (FUN_18000d0f0 -> operation_manager(0xb) -> init_operation); Start Hole: the dialog ctor init_operation(2), its name to the template op (l.98956-98958); FBM parents 0x88 / 0x89 none, their generated ops (FUN_1800af8a0, FUN_180123f90) by the rules; every mclathe command; Probe init_operation(0x96) - NOT HOOKED here yet |
| 2 Subprograms (answer (c)) | **decoded; references saved as Mastercam; toolpath ported; posting refused (question)** | add_opid_op @mccore 1800d69a0: one kind 0x17 TP record per id (no duplicates), tp +0x9c = the status (short, > 2 -> 0), ent +0xf0 += n, +0x13c = +0xf0, +0xfc dirty, +0x2f2 = 0, +0x2f3 (op +0x28b) = !op_is_xform. subs_get_status @1800d7590 = the first 0x17 record's +0x9c. set_subpgm_status(status, ids, n, only_on 0, regen 1) @1800d7030: on each REFERENCED plain drill op op +0x1298 = (status != 0), +0x1299 = (status == 2), dirty -> bnci_regenerate_op (an op with references: its 0x17 records' +0x9c, recursive). tp_get_all @1800360e0 (decomp/surftrim/trim_crv_closure.c l.64905-65062): the referenced ops' TP records in reference order, the first of each tp +0x92 = 1. bnci_drill (l.69657-70300): a reference not a drill op fails; not yet a subprogram -> marked and fails; else the op's own cycle over those points, after each 81 a copy of the referenced op's 1018 (+0x14 its id, +4 this op's id), its 1019 before each 80. Ours: mcam_saveops.c (+0x9c, +0x13c, +0x2f2 / +0x2f3), cui_drillchg.c dsub_flag_fn (record patches 0x1300 / 0x1301 on the referenced ops through op_edit_ids), cam2d.c gen_drill (the points from cam_set_op_points_fn = cui_ops.c cui_op_points). Not ported: nci_write.c's section E (op_is_opid still refused: the posting agent's file), the LinuxCNC form of a subprogram (question TMUI-6a), the MP post's drill 1018 field 1 (sub_prg_no$ never written by a drill path: unverified) |
| 3 per-point jump / feed / dwell / coolant / stop / text (answer (a)) | **motion ported; extras refused in the LinuxCNC post** | cam2d.c cam_drill_steps = bnci_drill's loop (l.69734-70282, as nci_write.c drill_section): a point's own jump height stays in the running cycle (newc = local_2c63 && tp[0x92] = 0) drilled from B, then 80, rapids at A over it and the next point and back to b78 over the next (l.70157-70193); its own feed / dwell into its 81 / 100 (bnci_wr_81 / bnci_wr_100, else op +0x310 / +0x11e8). gen_drill and nc_post.c camop_events_at both take the steps (the LinuxCNC post already writes a further point's own F). Coolant (+0x160), Stop (+0x162), manual entry (+0x163), canned text (+0xed): no motion; the Mastercam post path writes them (nci_write.c); the LinuxCNC post refuses an op with them by name (question TMUI-6b) |
| 4 tlcore gaps (answer (a)) | **checked against tlcore.dll** | SplitSegmentAt{Y,X}ValueIntoProfiles 0x1801316a0 / 0x180131210: TrimAt(V, true) -> LO, (V, false) -> HI, HI unless TlObject::operator== (ours right); the arc split angle 0x18013185f / 0x1801313cf: Y pi/2 (Crossing90) else 3pi/2, X 0 (Crossing360) else pi (ours right; Mastercam recurses without a limit); ExtendToYValue 0x18012e760: PointsEqualTol(end, (0, end.y)) <= tol, else a line from the end (ours right); AddHorizontalConnectors 0x18012d830: the bottom connector Line(0, m, P.x, m) at index 0 when |P.x| >= tol (m = the old first segment's MinY; AddToBottomOfProfile 0x18012dc00 shifts the profile only by the clone's MaxY = 0) - **ported** (toolprofile.c tpc_split) |
| 5 save to level hidden (answer (b)) | **as Mastercam** | LevelData::setLevel(n, visible, create) 0x180246ba0 (decomp/levels/mastercam_leveldata.c l.146-210): setLevel(n, 0, 1) = a hidden, appended, not active level; setName 0x180246f10 cuts to 300 characters (ported: cui_toolwiz.c tw_save_level) |
| 6 DXF layer names (answer (b)) | **decoded; import not changed** | tlcore lambda FUN_18013c580 (decomp/native_agent/tl_all.c l.245699) compares the upper-cased layer names with "CUT" / "NOCUT" (.rdata 0x1801f31ec / 0x1801f31f0); MCDXFToToolProfile.dll the same with _stricmp (0x1800298a1 / 0x1800298c6). The DLL: invisible entities skipped; LINE, ARC, CIRCLE (0..2pi), LWPOLYLINE / 2D POLYLINE (lines + bulge arcs), 3D POLYLINE (lines), INSERT / MINSERT (the block, transformed); units by the drawing's measurement (inch drawing in a metric tool x25.4, metric in inch / 25.4); codes 51 no entities, 53 NOCUT missing, 52 CUT missing, 54 the same, 55 not closed, 63 more than one boundary; each layer chained into closed boundaries and the two joined by mcce.dll MCCECalcPockUnion - NOT DECODED (with ~7 chaining / cleanup helpers), so ours still takes the entities directly (toolmanager_ui.md 2.5b) |
| 7 scale bar font (answer (b)) | **ported** | gafut UtFont::GetLogHeight 0x11253090 (UtHeightMode 2): -h is a CAP height; GetCapFactor 0x11253cc0 = (tmAscent - tmInternalLeading) / tmHeight at lfHeight -250 (0.55 when it fails); lfHeight = (int)(-h s / capF - 0.5); LoadFont 0x112540b0 weight 700. Text placement GrText::GetExtent 0x10f2bb7c..0x10f2bbea: the number alignment 5 (bottom-centre on the bar), the units 3 (top-centre). Ours: toolwiz.cpp gafScaleBar (capF from the font Qt maps Tahoma bold to) |
| QV Axis Combination row | **ported** | HSTAxisComboSelectPage::GetCustomizableData 0x1803b0d80 (decomp/mccore_tpdlg_qvdata.c l.435-512): slot 12, label mccoreres 8536, CAxisCombination::Name of AxisCombinationFromID(machine, op +0x11bc, 0) (the id's, else index 0); only with a machine (cui_opdlg.c pp_axcombo_name) |
| Axis Combination page 6569 | **decoded, not ported** | template 6569 435 x 294 du, one tree 8987 (84, 7, 266, 210; TVS_HASLINES / LINESATROOT / SHOWSELALWAYS); InitPage 0x1803b0f40: AxisCombinationsFromOpType (a part holding and a tool holding component, not mapped, EnoughMachineAxes: XYZ ABC XBC YAC ZAB XY+A XY+B XZ+A XZ+C YZ+B YZ+C for mill / router); CAxisComboSelectTreeCtrl::Load 0x18001cff0 (mcmachinedef): bold combination rows (image 1, lParam the combination), children "Programmable axes: %s" (mdefres 1876, labels joined ", " 2135 or "NONE"), "Part holding component: %s" (1874), "Tool holding component: %s" (1875), image 2, colour RGB(202,168,173); images mcmachinedefres 1584 / 1585 / 2376; left click on another combination's icon / label -> NM_CLICK -> OnNMClickAxisComboTc 0x1803b1120: op +0x11bc, SetOp*FromAxisCombo + SetMillingOpPlanes(op, 1) (NOT DECODED), UWM_PLANES_CHANGED, the QV row, SetPageDataChanged(1); right click selects only; context menu 2336 / 2358 Show / Hide axes and components |
| Apply bitmap module | **decoded** | both UIDialog ctors set +0x14d8 from uictrls' AFX_EXTENSION_MODULE (DllMain -> AfxInitExtensionModule, mfc120 ordinal 2187): 7003 / 7005 / 7004 / 7006 come from uictrls.dll itself - the pack key uictrls_BMPK_7004 was right |
| FUN_1801879e0 (dialog +0x2184) | **decoded, not ported** | +0x2184 = op +0x94 (dirty); copies op +0x80..+0xf7 and +0x11c0..+0x137f into the OnInitDialog snapshot (+0x49c0) after the 2800 page's point buttons when the op is dirty: Cancel then keeps the new points |
| Tool profile import from level / file | **decoded, not ported** | toolmanager_ui.md 2.5c |
| Backplot Quick verify | **decoded, not ported** | backplot.md 13.5 (TMUI-6) |

### 8. threadmill-ui7 (2026-12-22): TMUI-6a / 6b, the Subprograms op through the save, the rewritten NC names saved
| item | status | source / where |
|---|---|---|
| merge int-m66 (post-lnci-28/29 kind 0x17 "points from op") | **done** | two models of the same TP kind 0x17 records: CamOp.opref_* (a STORED op's records, kept in place through the save) and CamParams.sub_* (a Subprograms... op made here). A Subprograms... op is tp_del_all (FUN_180073610 case 0x10): its stored records are neither copied (nptrec, opref_copy skipped) nor counted; its new records' +0x98 go through opref_keep (the after-loop renumbering). cam2d.c gen_drill drills a stored op's references in file order between its points (tp_get_all); without a front end (cam_cli) the referenced points come from cam_op_from_file. cui_drillchg.c dsub_flag_fn skips an op with stored references too (op +0x28b) |
| a Subprograms... op was never saved | **fixed** | mcam_saveops.c: a point op with no points of its own was left out ("no chains / points"); its kind 0x17 records are its items (add_opid_op) |
| Mastercam post of a Subprograms op (section E) | **found, not ported (posting agent)** | the op now saves; nci_write.c drill_section then refuses "drill: no points": it takes the op's OWN tp records, while bnci_drill's walk of the referenced sections (drill_ref_list) needs the points tp_get_all gives (the referenced ops' TP records in place of each kind 0x17 record: tp_get_all @1800360e0 l.64905-65062 op_is_subpgm branch). BLOCK.mcx-9 op 5 with references to ops 4 / 6 (subprograms on) fails the same way ("the referenced section's records do not follow these points"), and drill_dll_oracle's opid family gives the DLL the same own-records list, so its 30 / 40 "both write none" agree on that input. Needs: drill_section's point list from the expansion (nci_write.c, the posting agent's file) |
| TMUI-6a LinuxCNC o-word subprograms | **not ported (blocked on section E)** | MPFAN.pst psub_call_s$ / psub_st_s$ / psub_end_s$ (l.1790-1805: "M98 P" sub_prg_no$ + 1000, "O" sub_prg_no$ ... "M99", merged after M30 unless subs_before, peof$ l.1081-1099) are driven by the 1018 / 1019 records bnci_drill writes; their order for a Subprograms op can be read only once Mastercam's NCI of such an op is written (row above). Still refused by name |
| TMUI-6b a point's own text / stop / coolant / dwell on LinuxCNC | **ported** | checked against mp.dll (peloader --mcpost) on our NCI of the tmui6_pp part: a point's manual entry (1005 inside the cycle, pos 0 before / 2 after its 81 / 100) is MPFAN's pcomment2 "(" ucase(scomm$) ")" on its own line - ours "( HELLO )" there; its coolant is the V9 coolant$ (flag bits 8 / 0x10 / 0x20 / 0x40) that MPFAN writes with pscool on the NEXT rapid / feed block when it changed (mp.dll: "N180 Z30. M9") - ours the same (only with MCAM_COOLANT=1, as every coolant code of this post); its Stop: bnci_wr_100 +0x70 bit 1 (a first point's 81 carries none), which MPFAN does not write (mp.dll: no M00) - ours " M0" at the end of the further point's block, where MPFAN's pcan1 puts cstop$ (user decision TMUI-7a: kept); a further point's own dwell: MPFAN's pdrill_2$ writes none - ours none either (user decision TMUI-7b). drill_dll_oracle CASES=ptown (new): the points' own Stop / coolant (tp +0x162 / +0x160) in our 81 / 100 = mcmill bnci_drill's, 20 / 20. Still refused: a manual entry with the move (1007) or as code (1006 / 1026), a parenthesis in the text, canned text (1025), any other flag bit |
| rewritten NC names saved | **withdrawn (ship-fix 2026-12-22)** | the save writes stored records unchanged again (untouched stored ops byte-identical: stored_feed_test, engrave_rt, lathe_params_test, probe_newapp_test failed with it); what Mastercam's save writes after FUN_1802a8ce0's SetOperation(op, 0, 1) is NOT CHECKED against a Mastercam open + save (TODO TMUI-6c). In memory the rewritten names are used everywhere they are read: cui_ncname.c ncn_rebase_stored now takes each op's OWN machine group's NCIPrefix (decomp/mccore_dbread.c l.7096-7166: GetRootGroup(op +0x28c) +0x978 -> NCIPrefix(1)), noted when the group is active (open / mg_load, first read kept); nci_write.c nciw_view_rebase gives the post (bnci_to_nci's NC file grouping by op +0x170, AssignToolChanges, 15107) the rewritten names - stockplanes gp_mppost_refused was two programs in one T.NC without it |

Checks (threadmill-ui7 head): postreg 0/16; thread_oracle 7 ops worst 0.01305 mm (= history); thread_dll_oracle seed 1 200 / 200; nciw_oracle
thread ops = history (thread-test op 3 9/11 as before); drill_dll_oracle test-cube op 2 seed 1 60 / 60, BLOCK op 5 opid / opids seed 2 40 / 40
(30 both none), ptown seed 1 20 / 20; TMUI scenes 0/10 (tmui6_pp blessed: it now posts). A stored NCI's point flags checked by hand (BLOCK op 4,
bits set in its 100 records): Stop -> "N112 X3.5 M0", flood when already on -> nothing, as pscool. The regress_par suite list was stopped at
the session's end (chain rc=0 done; op / misc / ui_text_check / lathe not finished): run it before merging.
