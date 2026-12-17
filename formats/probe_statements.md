# Renishaw's statements: new statements, checks, moves (branch prb-stmt, 2026-12-16)

The statements of a Probe op's Renishaw program (PP_prgProgram.dll, dump `~/mastercam-re/work/probe/dump/PP_prgProgram_all.c`; every address
below is in it unless another DLL is named). Code: viewer/probe_data.c (text, defaults, insert, rename, load step), viewer/probe_moves.c
(GenerateToolPath and the property checks), viewer/probe_expr.c (lists, conditions, validation), viewer/probe_regen.c. Text format: probe.md 3.1.

## 1. Coverage

"New" = built with Renishaw's defaults, children and name. "Check" = errors, warnings and computed values. "Moves": an address = ported;
"none" = the class writes no move. vt 9 = GenerateToolPath, the checks are the class's validator. All types read and write (probe.md 14).

| type | statement | in the insert menu | before: new / moves | now: new / load step / check / moves (vt 9) | oracle |
|---|---|---|---|---|---|
| 1001 | Point | yes | yes / yes | yes / yes / yes (131ab0) / 132350 | metric, inch; undercut |
| 1002 | Line | yes | no / no | yes / yes / yes (120090) / 123110 | metric, inch |
| 1003 | Circle | yes | yes / full circle | yes / yes / yes (118590) / 118fe0: Circle, Centre and Angles, Start and End | metric, inch |
| 1004 | Plane | yes | yes / yes | yes / yes / yes (12a960) / 1306f0 | metric |
| 1005 | 2D Corner | yes | no / no | yes / yes / yes (1051a0) / 109680 | metric, inch |
| 1006 | 3D Corner | yes | no / no | yes / yes / yes (10d870) / 10ec40 | metric, inch |
| 1007 | Web / Pocket + 1009 Side, 100A End | yes | yes / yes | yes / yes / yes (13a660) / 13ca70, 133bf0, 11b040 | metric, inch |
| 1008 | PCD | yes | no / no | yes / yes / yes (125a30) / 126710 | metric, inch |
| 1101-1104 | constructed Point, Line, Circle, Plane | yes | no / no | yes / yes / only "too few children" (1543e0, 146bd0, 13fec0, 14bad0) / none | metric |
| 1201 | Cycle | yes | yes / none | yes / yes / yes (1e04f0) / none | metric, inch |
| 1203 | Update | yes | no / none, load step partly | yes / yes, but a CS that has to be known (probe.md 16.3) / yes (1ebc30), but the machine file / none | metric, inch |
| 1204, 1208, 1209 | NC Block, Print, Save | yes | no / none | yes / yes / Print, Save: the file name only / none | metric |
| 1205 | G-Code | yes | no / none | yes / yes / NOT DECODED (1def80) / none | metric |
| 1206, 1207 | Report, its Statement References | yes | no / none | yes / yes / yes (1f6db0, 1fc3a0) / none | metric |
| 120C, 120D | Position Reference, Reference | yes | no / none | yes / yes / only "no name" / none | metric; 1 property differs (2) |
| 1300-1303, 1304 | If, Then, Else, Else If, While | yes | no / none | yes / yes / yes (7) / none | metric, inch |
| 1307, 1308 | Goto, Label | yes | no / none | yes / yes / yes (15ac90) / none | metric |
| 1400-1406 | Calibration and its steps | yes | no / no | yes / touch trigger / yes (1746d0) / 164f10, 168bc0, 1608e0, 15f990 for a touch trigger probe in macro mode | metric, inch |
| 120B | Tool Setting | yes | no / no | NOT DECODED: its properties come from a `.RenTS` file | - |
| 120E, 1212 | Custom Macro | yes | no / no | NOT DECODED: from a `.RenCM` file | - |
| 120F, 1210, 1211 | Custom Profile, Surface, Lathe Update | no | no / no | NOT DECODED | - |
| 1600-1605 | scanned features | no (scanning probe) | no / no | NOT DECODED | - |

A statement that is not decoded is refused with its number and "NOT DECODED" - no guessed moves are written.

## 2. The script oracle

`tools/probe_wine/run.sh script ARCHIVE SCRIPT SAFETY PROBE OUTDIR` drives Renishaw's DLLs under Wine through their COM API, many cases in one
run; `tools/tests/probe_script.c` runs the same script on our C code; `tools/tests/probe_script_test.sh` compares the statement tree with ids
and names, refusals, errors and warnings (as a set), selection lists, SaveOperation's text token by token and the moves (1e-6).
Commands: `case L`, `op N`, `unit 2`, `ins TYPE SEL` (the dialog's insert), `create TYPE REF WHERE`, `can`, `setl / setd / sets / setp STMT PROP
VALUE`, `name`, `del`, `info`, `errs`, `props`, `sel STMT PROP`, `echo`, `gen`. `@` = the last new statement.

Result 2026-12-16: **138 of 139 cases identical**, 3222 moves, none refused (the messages of G-Code, Print,
Tool Setting, macro and scan statements are not compared: probe_script_test.py NOCHECK). The difference: menu/reference, property 5 of a new Reference is
k1 in ours and k2 in Renishaw's (what sets it: NOT DECODED). Digits typed beyond 4 decimals (5 in inch) stay
in memory until the op is saved, as in Renishaw's.

## 3. Rules of the classes

- **Unit**: the probe database is metric; an inch program gets the tip radii / 25.4 (PP_pdbProbeDatabase CpdbProbe::GetProbeProfile 18002d7a0).
  Inch lengths are saved with 5 decimals, the rest with 4. The fourth number of a new op's first line is the unit mode.
- **Computed values**: GenerateToolPath writes properties back: Circle 1, 9, 0x22, 0x23 (and 0xd / 0xe, 3 / 4, 6 for arcs), Line 9 and 0x14, 2D
  Corner 0x18, 0x22, 0x23, 3D Corner 0xb, Web / Pocket 0x17, Plane 0x10 / 0x11. Our load step runs the same code and stores them.
- **Circle as an arc** (measurement type 0xf): 2 Centre and Angles, 3 Start and End. 180118fe0 gets the angles or the points from the other,
  180118780 checks the two radii (0.01 mm), 180115380 takes the start / end distances + the tip off the angles; the points are evenly spaced
  between them (18010f930). Less than 180 degrees measured gives W0011 (1801161e0, 180115dc0). Type 4 (1801167f0) is not in the property's list of
  values, so the dialog cannot set it, and Renishaw's DLL did not come back from generating it in the harness: refused.
- **2D Corner** that fails the stylus reach check keeps the moves made so far.
- **Calibration** (touch trigger, System Type macro): Offsets 4 points in the order 0, 180, 90, 270 degrees, twice when the artefact is Probed;
  Radius 12 points; Length 2 touches from above; Artefact Find 3 points, only when Probed. What can be calibrated depends on the artefact
  (180170ce0): Ring Gauge 2, 3, 6; with reference surface all; Sphere 2, 4, 5; Reference Surface 1 - another choice becomes the first
  allowed of 5, 4, 3, 2, 6, 1. A Sphere moves the Radius step behind the Length steps (1801732e0). A step that is not used has 0x87 = 0.
  The two Updates inside are left as created (a *stored* Calibration has no oracle: none of our parts holds one). NOT DECODED, refused: a
  scanning probe, the CNC plug-in mode, a database with more than one tip.
- **Not checked anywhere**: the inspection depth against the stylus working length (0x2b9, 1801381a0).

## 4. Inserting

- `prb_insert_statement` = mcprobe 1800080a0 (the menu): a feature without a Cycle around it gets a new Cycle, in the same Cycle when that one's
  plane is the current one; an Else If / Else needs a selected Then / Else If; Then belongs to an If.
- `prb_create_statement` = IprgProgram::CreateStatement (180096810): climbs from the place given to the first holder that takes the type.
  `prb_accepts` = the class's CanCreate (vtable +0x58). A refused If branch may leave a new empty If behind: work on a copy.
- Children made with a statement (vtable slot 69): Web / Pocket 2 Side + 2 End, If: Then, Goto: a Label after it, Calibration 8.
- With nothing selected, in an op that is not the program's last, Renishaw stores the new statement but does not walk it: no moves.
- A selected If does not mean "into its Then": select a statement inside the Then, or drag.
- The defaults come from the classes (probe_defaults.inc); Productivity+ can also store defaults of the user (not read).

## 5. Names

`prb_rename_statement` = IprgStatement::SetName (1800c7780, checks 180041070): 1 to 64 letters, digits or `_`, no digit first, accents dropped, unique
whatever the case; an If's name is its condition, a Goto's its Label. The children of a Web / Pocket and a Calibration are renamed with it.
**The statements that name the old one keep the old name** - so Renishaw's 2017 code behaves, and the check then reports it.

## 6. Selection lists (`prb_selection`)

For If / Else If property 1 (Condition Builder), Update 5 (Feature) and 2 (Value), Goto 1 (Label). Order, texts and nominals as Renishaw's.
- An Update's features by its type 0xb (1801e4fc0): position slots 68 + 62, length 64, diameter 67, angle 75.
- The names of the properties are Renishaw's strings. Without the user's string table (prb_names_load) a property cannot be chosen from a list, and a
  condition that names one counts as not decoded instead of as an error.
- Nominals are in the unit of the statement that uses them. A constructed feature's own nominal is NOT DECODED: shown without one.
- Renishaw offers a Circle's Radius but not its Diameter until the op was generated once; ours always gives the state after generating.

## 7. Conditions (`prb_condition_check`)

PP_prsParser. Operators GT GE LT LE EQ NE, AND OR NOT, + - * /, sin cos tan asin acos atan sq sqrt abs; any case; angles in degrees.
- A `STATEMENT.Property` must be a measured property of a statement in the program; a later one is accepted.
- Machine variables (#n, Rn, Qn, VCn) and &RETURN_CODE are worth 0 while programming.
- `.InTol` is always an error while programming (needs a measured result, 180040e10); "ContactPositions.InTol" is accepted.
- NOT is read but has no effect in Renishaw's evaluation; ours does the same.

## 8. Validation (`prb_validate`)

Errors (red) and warnings (yellow) per statement and property, only of visible properties (18004c6c0). They come from the code that makes the moves
(probe_moves.h PmvSink, `pmv_validate`), so a mark and a missing path have one cause. The output UNDECODED counts the statements that cannot be
judged: G-Code, constructed features with enough children, named Position References / References, Print / Save beyond the file name. An
Update's and the G-Code's checks against the machine file are not made.
