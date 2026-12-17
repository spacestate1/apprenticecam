# The Probing dialog and the dialogs around it (Mastercam 2017, branch prb-ui, 2026-12-16)

Sources: `mcprobe_all.c` (mcprobe.dll, CMCProbeDlg), `PP_pvwProgViewer_all.c` (Renishaw Productivity+ 2.1.0.26: the tree and statement
controls), `PP_prpPropCollection_all.c` (the grid), `PP_prgProgram_all.c` (statements), `PP_pdbProbeDatabase_all.c`; all in
~/mastercam-re/work/probe/dump. Resources: mcproberes / PP_resResources_EN tables in ~/mastercam-re/work/probe/res, type libraries in
../tlbdump. FUN_ addresses are the dumps'. Numbers of strings are PP_resResources_EN ids unless "core" / "mcproberes" is said.
Port: viewer/core_ui/cui_probe.c (model, grid), cui_probeedit.c (insert, undo, clipboard, rename, drop), cui_probepick.c (graphics picks),
cui_probedb.c (probe database, Configuration, help text), cui_probesel.c (lists, conditions, Show Statement Dialog, marks; rules: probe_expr.c,
probe_statements.md), viewer-qt/src/probedlg.cpp, probegrid.cpp, probesubs.cpp. Tests: tools/tests/probe_dialog_test.sh, probe_job_test.sh.
**2020 videos were used only to see where to look.**

## 1. Layout, toolbars, commands
- Layout FUN_180011140: the rebar on top; the tree W/3 wide; grid and help pane share the rest (x = W/3 + 2), half the height each; the
  buttons from the right (Help right end W - 11, gap 11, y = H - hOK - 11). The dialog is resizable (OnSize FUN_18000fcb0); ours by its
  lower right corner. Smallest size: NOT DECODED (CMCProbeDlg has no WM_GETMINMAXINFO handler; MCDialog not followed); ours 200 x 140 dialog units.
- The rebar's bands (AddBar style 0xa0: no chevron) keep their full width and wrap to a new row when the next does not fit, so every button can be
  reached at any width. Ours also wraps inside a band wider than the dialog, which only the text buttons shown without the icon pack are.
- Rebar FUN_180008e60, mcproberes TOOLBARs of 24 x 24 images (mask 0xc0c0c0), tool tip = the string of the command id (FUN_18000fe60):

| toolbar | commands | images normal / grey |
|---|---|---|
| 3001 edit | 32785 cut, 32786 copy, 32787 paste, sep, 32783 undo, 32784 redo | 3002 / 3003 |
| 3019 config | 32813 configure, 32820 import / attach, 32815 solid edge | 3021 |
| 3004 measure | 32791 point, 32792 line, 32793 circle, sep, 32794 plane, 32795 2D corner, 32796 3D corner, sep, 32797 web / pocket | 3005 / 3006 |
| 3007 constructed | 32798 point, 32822 line, 32799 circle, 32800 plane | 3008 / 3009 |
| 3010 misc | 32801 cycle, sep, 32802 update, 32803 G-code, sep, 32804 calibration, 32805 tool setting (drop-down), sep, 32806 report, 32807 custom macro (drop-down) | 3011 / 3012 |
| 3013 control | 32808 if, 32809 else if, 32810 else, 32811 goto, 32812 label | 3014 / 3015 |

- Undo / redo FUN_18000e510 / e3c0 (an edit box with the focus gets EM_UNDO first); cut, copy, paste go to the focus window; their enabling
  FUN_180010020 / ffc0 / 10080, CanUndo / CanRedo.
- Else / Else If (FUN_18000ad00): exactly one statement selected, and it is a Then. So an Else has to be made before the Else Ifs.
- Buttons: UIDialog::AddDefaultBitmapButtons @1800094f0 (uictrls bitmaps 7003 OK, 7005 Cancel, 7004 Apply, 7006 Help). OK FUN_18000e960, Cancel
  FUN_18000c000. Apply has no handler; Help stays disabled (PRB-32).
- Tool Setting popup: FUN_18000fd70, commands 48800-48999 -> FUN_18000e830; submenus FUN_18000b4b0 (Fanuc 0x82, Siemens 0x83, Okuma 0x84,
  Heidenhain 0x85, built by FUN_180005140 / 5a50 / 5720 / 5470). Custom macros: FUN_18000c240, 38000-39000 -> FUN_18000c590, enabled when the
  macro folder gave some (FUN_18000b450). **NOT PORTED** (greyed): they need the .RenTS / .RenCM files (probe.md 3.5) and statements
  120B / 120A, which are stream B's. Import / Attach (FUN_18000c7c0 -> FUN_180006370): **NOT DECODED** (not traced), greyed.

## 2. Insert
FUN_1800080a0 (through stream B's prb_insert_statement; which types are known: prb_new_statement_known). Undo group "statement creation". The
Cycle parent made on the way gets prop 8 = the safety plane and prop 9 = the selected probe (FUN_1800115a0). A feature goes into the selected
Cycle only when the Cycle's coordinate system (prop 0x28) is the active Tplane's name (IprgCSManager DefaultCSName, UpdateWcs @18001a4b0);
otherwise a new Cycle after it.
Edit flags 3 set on a new statement (FUN_180011660: "in place" + "..."): Point 7,8; Line 24,25,11; Circle 2,7,8,23,d,e; Plane 1-4,24-27; 2D
Corner 1-3,21-23; 3D Corner 1-3,12; Web-Pocket 1,2,21-23; Calibration 13,1a (hex). A stored op of the samples keeps its own flags: e.g. its
Web-Pocket 0x23 has no "...".

## 3. Geometry
- Point 32791 / solid edge 32815: FUN_18000c7e0 (get_event until Enter; a point is made as a point entity; edges by sld_convert_tag_to_edges).
  Line FUN_18000bf80, Circle FUN_18000bf00: select_ents, then FUN_1800101e0, which is also run when the dialog opens with geometry selected.
- World -> the statement's coordinate system FUN_180006e90 (unknown name: unchanged). Point: 7 = the point, 8 = 7 + approach in z. Line: 0x24, 0x25
  = the ends; equal world Y -> 0xb = 3. Arc: 0x23 = 2 r, 2 = centre; an open arc: m = |sweep| * 0.1, start floor(m + start), end ceil(end - m),
  above 360 both - 360 -> 3 / 4.
- "..." FUN_18000f6a0: Web-Pocket 0x23 = the distance of two points (FUN_1800097a0); a position or vector = one point (FUN_180009b30); a Circle's 2 /
  0x23 = an arc, which fills both; a length 8 / 0x11 = a point (FUN_180009ef0); Cycle 9 = ShowToolDialog.
- **Mastercam bug** (asm 0x18000a024-0x18000a085, 0x18000a314-0x18000a34d, buffer rsp+0xf0 zeroed at 0x180009fae): in FUN_180009ef0's length
  case the picked z is loaded and then overwritten by the z of the transformed (0,0,0). The pick is never used, and Esc writes a value too (that z,
  or diameter 0 for the arc). **Ours deviates, approved by the user (PRB-34)**: the z of the picked point in the statement's coordinate
  system is stored, and Esc leaves the value alone (the arc's diameter too).
- AddAssocReference (statement <-> entity): NOT PORTED.

## 4. The tree
- Row FUN_1800888a0: icon (bitmap 104, 47 of 16 x 16, GetStatementIconIndex) + "<type>: <name>" + overlay 3015 (1 error, 2 report, 3 warning, 4
  measurement warning; FUN_180089bb0). 1 and 3 are shown: a statement's own (prb_validate), else one of its children's; tool tip = its messages, for a
  child's string 3007 / 3008 (FUN_180089790, 180089890). 2 and 4 need a measurement: NOT PORTED. The images are cut from the user's own DLL by
  tools/extract_icons.py into his icon pack; nothing is shipped.
- Context menu 0x1800630c0, handler 0x1800578c0, ids 2200-2236, strings 3017-3042, 3125-3147. First item, bold:
  Show Statement Dialog (5.5); a double click (FUN_180058060) is the same. String 3080 ("properties") is used nowhere in the DLL: not in the menu.
- Rename FUN_180088610 / FUN_18008a740: the type stays in front, 64 characters. Paste names FUN_180097c20 / FUN_180092720.
- Drag and drop FUN_18005e750; place FUN_18002f500: upper / lower third = before / after, middle = onto. Link (Ctrl + Shift) NOT PORTED; references to
  a statement renamed by a paste are not updated (NOT PORTED).

## 5. The grid
- Order = registration order of the class, under its categories (FUN_180007250, FUN_180005300); the hidden categories = the last argument of
  FUN_18003eed0. "[MACRO REPORT PROP]" is a marker in the strings and is not shown. Number keys FUN_18002da30, tolerances FUN_18002e650, positions in
  three fields FUN_18005a380. The editor exists on the current row only (FUN_180057580). Edit flags: 1 in place, 2 "...", 0x200 tolerance menu, 0x400
  feature list, 0x1000 coordinate system, 0x2000 probe.
- "..." dispatcher of the statement control, FUN_18007e440 (PP_pvwProgViewer l.73202-74470):

| row | opens | here |
|---|---|---|
| flag 0x200 | tolerance menu FUN_1800766f0 | 5.1 |
| flag 0x400 (Update 5, 2) | CpvwPropertySelector under the row, FUN_180077b00 | 5.2 |
| Cycle 9, Calibration 1, Custom profile 2 | probe database | 6 |
| Cycle 0x29, Update 0x1e / 0x20, Calibration 0x1d | co-ordinate system list, FUN_180076230 -> ShowSelectionDlg (dialog 2134) | the plane names; its other columns and "Create New CS" NOT PORTED |
| If / ElseIf 1 | Condition Builder (dialog 3019) | 5.3 |
| Save 1, scan 3 | file name (txt / csv), scan path points 3595 | NOT PORTED |

### 5.1 Tolerance menu
Items FUN_180074940: 3105, 3102, 3099 (none / default / custom), the state ticked. Commands: 10104 FUN_180077f80 none on, default off; 10101
FUN_180078340 the reverse; 10107 FUN_180078b80 both off. The values are not touched, so "custom" starts from what the token holds. The first
selected statement's tolerance goes to all selected ones, undo string 3106. Kind 3 and a GD&T true position have the rectangular / true
position pairs (FUN_180074a90, 10102 / 10103 / 10105 / 10106). The change between the shapes:
FUN_180078700 to rectangular (value v -> +v / -v on X, Y, Z; edit flags 7 when the true position's has bit 4, else 0), FUN_18007b920 back (edit
flags 4 when X's has bit 1; value = the smaller of X's upper and |lower|, compared at 4 decimals in mm, 5 in inch; type 1). The other fields (active, nominal, datums) are
what the property's record in memory holds for that shape: 0 after reading a stored text (FUN_18003f6d0 clears all and fills the stored shape only).
Ours writes that. For a statement made since the dialog was opened the record still holds the class's registered values: **NOT DECODED**, the two items are
greyed. From the code; not compared with a run of Renishaw's program.

### 5.2 Lists of other statements (Update 5 and 2, Goto 1)
CpvwPropertySelector (FUN_180077b00, 180074d70, tree FUN_18006f4a0, names FUN_18006bc80) under the row, as wide as the value, 4 to 8 lines, above the row when there is more
room; gone when it loses the focus. A statement with its icon, below it its properties; lines at the root only when a statement has any; nothing to
choose: string 3079, greyed. Double click, Enter, menu "Select" 3121. The choice goes into every selected statement (FUN_180075950, undo
string 3110). "Select nominal value" 3122 is in the menu here too, but FUN_180075950 does not look at it: the reference is set all the same. What is listed:
probe_statements.md 6.

### 5.3 Condition Builder (dialog 3019, If / Else If 1)
CpvwIfConditionBuilder: FUN_18002e0b0 splits the condition (prb_cond_split) and fills the operators in the order LT LE EQ GE GT NE; a choice in a list
replaces the whole text of its box, by the nominal value with 3122 (FUN_18002d240 / 18002d300). The boxes do not take {}[]\:@~=&^%$ and others
(pd_cond_refused). OK FUN_18002cf10: the first empty part gets the focus and a box: title 3115 / 3119 / 3116, text 3118 (3117 when the lists are empty), 3120 for the
operator; the condition's syntax is not checked there (the marks do). Undo string 3138.

### 5.5 Show Statement Dialog (dialog 3020)
FUN_180049a00 -> CpvwDlgMgr FUN_18002b7a0: for one or more selected statements of one type whose class has a dialog (HasDialog, vtable +0x168; not: Side, End, NC
Block, G-Code Block, Statement Reference, 1210, Then, Else, While, Label, the Calibration's steps, an Update in a Calibration); for If / Else If it is the Condition
Builder. The grid, the help pane, OK, Cancel (undoes what was done in it). "Save as defaults" 3081 stores in Renishaw's configuration
("System\Page-StatementDefaults26"): **NOT PORTED**, greyed.

### 5.6 Marks in the grid
FUN_180056a60: a value in error is red, tool tip string 32014 with the message (several statements: 32013); a warning has only the tool tip. A closed
category FUN_18003c0b0: red + 32004 with an error in it, tool tip 32016 with a warning.

### 5.4 Help pane
Text by (statement type, property; property 0 = the statement), registered in each class's constructor with FUN_18003d2e0: viewer/probe_help.inc, ids
only, made by tools/probe_helptab.py (556 rows). No help function was found in Side, End, NC Block, G-Code Block, Statement reference,
Print, Custom macro, Tool setting, Then, Else, For, Goto and 1600-1603: empty there.
Texts chosen by the state (Point 4: 928 / 1125) are not in the table. CprpInfoViewer (FUN_18002af50, 18002b6f0): a group
box titled 32005 around the text. The pictures are enhanced metafiles in Renishaw's DLLs: NOT PORTED.

## 6. Probe database
- The part stores the database text (probe.md 3.2); the app edits that copy and writes it back into the part at the dialog's OK. Mastercam's
  shared "ProbeDatabase 2.1.RenPD" is read for a part's first Probe op only (probe_newop.md 4) and never written. Its text is "Version 0.8"; the dialog
  reads and edits that form too and writes it back in the same form (cui_probedb.c line08: the token's digit = the Version 2 2 bits without 4, read
  off the two texts of the same probe).
- Main dialog 14009 (FUN_1800173b0): name; GetNominalRadius(1) x 2; GetEWL(1); "%.*f" with 4 places in mm, 5 in inch. Catalogue stylus: radius and EWL
  from ProbeCatalogue.RenPC [Styli]. Custom stylus (FUN_180034270; A ball, B length, C stem, E, F holder, R = 1.75 / 3.5 / 5 mm by the thread):
  A/2 >= R: B + extension; else with k = (F - E) / (R - C/2): (B - F) + k (A/2 - C/2).
- ShowToolDialog @180019050: the selected probe = CProbeInterface +0x60 = the program's first Cycle's or Calibration's (SetProbeSelected @180018ad0;
  with neither, the name before stays). The same name again (_wcsicmp, l.16842): nothing. A different one goes into +0x60, prop 9 of every Cycle and
  prop 1 of every Calibration, and the op's tool follows (cui_probenew.c probe_tool_choose, used at the Probing dialog's OK by probe_tool_follow).
  A Cycle made by an insert gets +0x60 as its prop 9. Whether a new part clears +0x60: NOT DECODED, ours clears it. A new op's tool step:
  probe_newop.md 7.
- Edit Probe 14011: properties and defaults l.21590-22530; checks FUN_180027500 (strings 14050, 14172, 14073, 14070, 14065, 14037, 14038, 14173, 14174),
  names 14054 / 14161 / 14063. Create FUN_180018170: a new CpdbProbe + tip 1 of radius 3, then Edit Probe. Delete asks 14028.
- The catalogue (PRB-35): beside the Configuration's Probe Database File, else the user's shared Mastercam folder's common\PROBEDATA\Probe Database,
  where InitAndLoadPrbDB @180015530 reads it; read only, nothing is copied. $PROBE_CATALOGUE (tests) replaces both. Without it the diameter / EWL of a catalogue
  stylus show as empty and the module is read-only.
- NOT PORTED: Import, the Advanced view (picture, calibration data 14010), Duplicate Probe 14014, the SPRINT rows (their visibility rule NOT
  DECODED).
- Questions: a name changed in Edit Probe (not in Create): box 14126 / 14125, once for each time the dialog is open (FUN_18001e680). OK and Cancel with a changed
  database: 14024 / 14023 Yes / No / Cancel (FUN_1800173b0, 180018f20). Yes: Mastercam writes the database file; ours keeps it in the part only. No: as it was. When
  the chosen probe was only in the dropped changes, ours closes without a choice (the 2017 code's way: NOT DECODED).
- Typed numbers (PP_prpPropCollection SetPropertyDouble 180048b00): all digits stay in memory, the stored text has 4 decimals (5 in inch).

## 7. Probe Configuration (mcproberes 103)
CConfigDlg FUN_180024f10, load FUN_1800252c0, save FUN_180025750, init FUN_180025cd0. Four paths and two distances (defaults 25 mm / 1 in, @180013860),
in Mastercam under the registry key "Mastercam Probing V2.1\Configuration". **Ours**: `<app configuration folder>/probing.cfg`, same value names.
The distances apply to the dialog even after Cancel (FUN_18000c6d0 copies them back whatever DoModal returns). The .RenMF, NC and macro paths are only
kept: nothing reads them yet.
