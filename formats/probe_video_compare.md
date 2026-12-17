# Probing: two tutorial videos vs apprenticeCAM (2026-12-16)

Videos show where to look only (user rule 2026-12-05): nothing here is a source to port from. Both are **Mastercam 2020**; ours follows 2017, so a difference
may be the version. Seen from stills, not every frame. Files: `~/mastercam-re/work/videos/<id>/` (`still/`, `dsheets/`).
"Ours" = master d66ffe08: cui_probe.c, probedlg.cpp, probe_data.c, probe_moves.c, and a screenshot of `Probing Example 1` op 1 (Probing dialog, Web-Pocket).

- **A** = AXrC_qkNqXg "Productivity+ Tutorial - How To Setup Probe Logic" (16:55, inch): a full job - set Z, set X / Y, measure a hole, rework / good / scrap.
- **B** = ysY4G7r9a1k "What's New in Probing - Mastercam 2020" (4:28, metric): circle + WCS update, backplot, post, Post Tool.

## 1. New operation and probe tool
| step | video | ours |
|---|---|---|
| Toolpaths > Utilities > Probe | A 0:24, B 0:24 | greyed (user decision) |
| op in the tree first, "Tool does not exist!", 0.0K, then the tool dialog | B 0:28 | missing |
| Select probe: list (name / diameter / E.W.L.), outline, Edit / Create / Delete / Import, Advanced >> / << Simple (property grid + help) | A 0:34, B 0:28 | missing |
| Edit Probe: General + Stylus Parameters grid, outline, help | B 0:32 | missing |
| tool line "#25 - 0.2362 LOLLIPOP MILL - OMP40 PROBE"; a later Probe op goes straight to the dialog (no Select probe seen) | A 2:50, 3:02 | record ported, flow missing |
| op label ends in the first statement's name (Cycle1, Rework_Hole, Scrap) | A 15:00 | same for edited ops |

## 2. Probing dialog
| item | video | ours |
|---|---|---|
| two toolbars: cut / copy / paste, undo / redo, two more buttons, measured features, constructed features; Cycle, Update, G-code, calibration, tool setting, report, macro, If / ElseIf / Else, Goto, Label | A 0:56 | missing (empty band) |
| ElseIf / Else buttons grey unless the Then is selected | A 10:15 vs 11:26, 12:46 | missing |
| tree text "Inspection Cycle: Cycle1", "Measured Point: Measure_Z", "If: Hole.Diameter LT 0.787402-.005", "Goto: Rework_Hole" | A 1:18, 12:34 | bare names |
| tree icons, with a red mark on a statement with errors and on its If; a yellow mark on an empty Then / Else | A 1:36, 11:26, 13:38 | missing |
| context menu: Show Statement Dialog, Cut, Copy, Paste, Paste Special, Delete, Rename, Select All, Properties | A 1:06 | missing |
| rename in place; the Web-Pocket's children follow (Measure_XYSide1) | A 1:18, 3:16 vs 4:00 | missing |
| drag a statement in the tree (Goto into Else, G-code block before Goto) | A 14:38, 15:40 vs 15:50 | missing |
| grid: groups in the order Feature Definition, Toolpath, Toolpath (Advanced), Macro Mode Settings, Tolerance; P1 before P2 | A 3:16 | order as stored: P2 first, Tolerance second |
| property names | A 3:16 | BUG: "[MACRO REPORT PROP]Point 2 (P2)": the string's bracket prefix is shown |
| tolerance "<< Default Rectangular >>", "<< Default >>" | A 1:18, 5:12 | raw token (101#...) |
| vector in three columns; value editors inside the row, only the focused one | A 2:38, 4:40 | "x, y, z"; a tall combo box on every list row, cut off at the right |
| red X and red value on a bad row | A 3:16 | missing |
| "No Statement Selected or / No Properties Available", "No Visible Properties to Display" | A 0:56, 7:32 | missing |
| help pane: picture + text; hover text on a row | A 1:48, 2:00 | empty |
| "..." on the focused row: pick a point, feature list, label list, WCS | A 2:24, 4:00, 5:58, 14:50 | missing |
| buttons: green check, red X, blue plus, ? | A 0:56 | text buttons OK / Cancel / Apply / Help |
| the dialog hides while picking ("Select Point" / "Select a point" / "Select Solid Edge Arc/Line") | A 3:46, B 1:20 | missing |
| the op's toolpath is drawn when its dialog is opened again | A 5:36 | not checked |

## 3. Statements
| item | video | ours |
|---|---|---|
| Point, Circle, Web-Pocket, Cycle: new with defaults | A 1:06, 9:00, 3:16 | data side ported, no UI |
| Update, Label, Goto, If / Then, ElseIf, Else, G-Code Block: new with defaults | A 1:36, 7:32, 12:18, 10:15, 13:00, 15:40 | no defaults yet |
| Update: the rows change with Update/Set (Update / Set from Feature / Set Manual) and with the feature (Point: Z only; Web-Pocket: X and Y) | A 2:00, 2:38, 6:12 | load rule ported for the stored kinds |
| Update Type "Tool Diameter": Tool Offset ID, Index/Edge Number, Feature, Tool Offset Register Geometry / Wear, Null Band, Feedback | A 11:40 | reads, but not checked against the video |
| an Update made inside a Then starts as "Tool Diameter", at top level as "WCS Update" | A 11:40, 13:54 | check the decode |
| Condition Builder: two expressions, an operator, a tree of features and their values; right-click > Set Nominal Value; arithmetic typed behind it | A 10:26-11:02 | missing |
| inserting Goto with no free label gives a Goto and a new Label1 | A 14:12 (spoken at 12:18) | check the decode |
| labels are shared by all Probe ops of the part | A 14:50 | names are program-wide in ours |
| ElseIf moves no tool: generation | A 13:20 | REFUSED: probe_moves.c has If / Then / Else / Goto / Label / G-code but not ElseIf |
| G-Code Block editor pane ("G-Code Editor") instead of the grid | A 15:40 | missing |
| circle from a click on the hole's **face** | B 1:20 (2020 only, he says) | 2017 takes an edge / arc: do not port the face pick |

## 4. Posting
| item | video | ours |
|---|---|---|
| Post dialog, partial NCI question, Save As, then Probing Post Tool (RenMF, NC file, Run Macro File Wizard, Log / Errors, Strip NC / Process / Exit) | B 2:28-2:40 | missing (stage-1 text only, in a test tool) |
| Process -> log lines per statement, buttons grey, Exit becomes Done -> editor opens the NC | B 2:44-2:56 | missing |
| shipped "Default - Metric.RenMF" | B 2:40 (new in 2020) | 2017 has other files |

## 5. Also seen in our screenshot (no video needed)
Operations read "[WCS: ?] - [Tplane: ?]" in this part's Toolpaths tree (op 3: "[WCS: ?] - [Tplane: Top]"). Cause not looked at.

## 6. 2017 code to read for the new finds
PP_pvwProgViewer_all.c: CpvwIfConditionBuilder (l.25836-26830; dialog 3019 of PP_resResources_EN), CpvwProgramViewer::StartRename (l.46557), the menus
(TrackPopupMenu l.46687 / 55155 / 59376 / 68368 / 87714). Strings 3025 Paste Special, 3026 Rename, 3042 Show Statement Dialog, 3122-3124 Select nominal value.
So the Condition Builder, the menu and the nominal value exist in 2017 as well.
