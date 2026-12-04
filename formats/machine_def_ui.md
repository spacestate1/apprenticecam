# Machine Definition Manager (Machine > Machine Definition) - the dialog

User decision MD-1 part (3) (formats/user_decisions.md 2026-12-03). The file formats (.mcam-mmd / -lmd / -rmd, the component
library .mcam-gmd, .mcam-control) belong to the `mdef-read` / `mdef-control` work; this file decodes the dialog: its templates,
controls, toolbar, menus, the tree, the property sheets, every handler and where the dialog reads / writes the definition.

Sources (all Mastercam 2017):
- mcmachinedef.dll (base 0x180000000): full decompile `~/mastercam-re/work/mp/prm/mcmachinedef_all.c` (Ghidra project
  `~/mastercam-re/ghidra_mdef`, line numbers `l.N` below), objdump of the DLL, the message map read from the DLL bytes.
- mcmachinedefres.dll: `tools/pe_dialogs.py` (templates; `PE_CSTYLE=1` adds the control styles, 2026-12-03),
  `tools/pe_menus.py` (menus), `tools/ui_res_extract.py` (string table). Generated into `viewer/core_ui/cui_mdef_tmpl.inc` by
  `tools/gen_mdef_templates.py`.
- mccore.dll: `RunMachineDefinitionManager` @0x1803de660 (Ghidra `ghidra_core` DumpDecomp, 2026-12-03).
- The Group Properties Files page Edit button (467): formats/grpprops_tabs.md (FUN_1801e5080).
No screenshot of Mastercam's dialog exists in the project (tools/tests/screenshots, the corpus docs): the Qt dialog is checked
against the decoded templates only.

## 1. Entry points

| caller | call | mode (`iVar18` in MachineDefinitionMgr) |
|---|---|---|
| Ribbon Machine > Machine Type > Machine Definition (layout.txt button 53728, FT `RunMachineDefinitionManager`, MCCORE.DLL) | mccore `RunMachineDefinitionManager` @0x1803de660: `MachineDefinitionMgr(NULL, NULL, NULL)` | 1 if a machine group is active (`OMgetActiveMachineGroup`), else 2 |
| Group Properties > Files > Machine - Toolpath Copy > Edit (467) | mastercam FUN_1801e5080: `MachineDefinitionMgr(group, 0, sheet)` | 0 |

`MachineDefinitionMgr(op_group*, CCNCMachine*, CWnd*)` mcmachinedef @0x180105f80 (l.207281):
- a group with `+0x10c > 0`: returns at once (nothing shown).
- **mode 0** (a group given; Group Properties): `CopyGroupFileMapToGlobal`, the machine = the caller's or
  `NewCNCMachineFromTpGroup(group)`; the dialog edits the group's own copy; flag `+0xa4a0 = 1` (the dialog's "group machine" mode).
- **mode 1** (ribbon, active machine group): the group's definition path `group +0x355`. `GroupMachineIsHiddenDefault` -> warning
  2290 "The system default machine cannot be edited." and nothing else. Otherwise the file is looked up in the database folder
  and as stored; missing -> yes/no 2291 "The machine definition file: %1 for the machine group: %2 does not exist. Edit another
  machine definition?" (title 2286) -> FUN_180122fc0 (machine type choice, dialog 1218 "CNC Machine Types"). Then FUN_180105590
  (the replace check), `mdmFile` = the path, the current part saved to a temp database (`COpMgrTree::SaveTempDb` /
  `save_temp_db`, "EditMachineTool"), `OpenMachineDefFile(path)` **opens the definition file as the current database**
  (`dbinit()` when no file), `machDefFile` = path; machine = `NewCNCMachineFromEnt(0)` (`mdFileSaved = 1`), else
  `NewCNCMachineFromDb(1, type)` (`mdFileSaved = 0`).
- **mode 2** (ribbon, no machine group): `NewCNCMachineFromEnt(0)` on the current database; failing that the type chooser,
  `machDefFile` = `mdmFile` of the product, the same open / NewCNCMachineFromDb fallback.
- Licence: product bits (`productBitsOK` / `SetProdEnableBitsFromMachineType`) else warning 2284 "This machine type is not
  enabled on your SIM."; a Mastercam-Extensions machine without the MT licence -> warning 1999.
- The dialog: `CCNCMachine::UnlockDb`, `AfxSuspendWindow(parent)` (not the main frame), `CheckDisplayLevels`, the dialog object
  FUN_180105a90 (ctor FUN_180108430), `+0xa748` = the machine, `+0xa4a0` = (mode 0), DoModal (vtable +0x2f0),
  `DeleteGeoOnLevel(DAT_1803683ac)`.
- After: mode 1 restores the part (`RestoreTempDb` / `restore_temp_db`, `machDefFile` restored) and, with OK and a machine of the
  group's product type, asks 1691 "Replace group machine with %1 in %2" -> `ReplaceTpGroupMachineDef(..., m_TryToReplacePost = 1)`,
  `OMupdateGroupName`, `OMsetGroupToolbars`, `OMsetPostText`. Mode 0 with OK: FUN_180106b60 (the group's machine updated).
  Always: `LoadMachineTypeMenu`, `RestoreToolpathMenu`, `repaint_graphics`.

## 2. Dialog 1177 "Machine Definition Manager - " (CMachineToolMgr, MachineMgrDlg.cpp)

Template 568 x 370 DLU (MCDialog(0x499, parent, 0xe) FUN_180108430 l.208906, resizable: `CResizer` +0x1408, FUN_18010f630
PreInitDialog). Controls (template order; member from DoDataExchange FUN_180109ef0):

| id | class | x, y, w, h | text | member / role |
|---|---|---|---|---|
| 2406 | Static | 233,32,63,8 | Description: | |
| 548 | Edit | 305,29,254,14 | | UIEditString +0x8ea0: `CCNCMachine::Comment` (0x78 chars); EN_KILLFOCUS (0x200) FUN_18010e3b0: modified -> dirty |
| 1000 | Check | 305,48,191,10 | Machine was defined using Mastercam Extensions | UIButton +0x5bf0, int +0x8e98 = `FromMCExtensions`; FUN_18010cc40 |
| 647 | Group | 233,63,328,82 | Control Definition | |
| 348 | BmpBtn | 240,76,18,16 | (Browse...) | UIBitmapButton +0x7ae0, bitmap 0x5c3; FUN_18010d5e0 |
| 655 | Static | 263,80,291,8 | (path) | UILabel +0x9c10 = `CtrlDefFile` (full path) |
| 651 | Group | 240,96,314,43 | Post-processor | |
| 661 | Static | 247,108,33,8 | Folder: | |
| 618 | Static | 285,108,263,8 | (folder) | UILabel +0x9ee8 = the selected post's folder (`reduce_filename`, trailing `\` removed) |
| 509 | ComboBox | 271,122,250,110 | | UICombobox +0x1550, int +0x8e88 = selection; CBN_SELCHANGE FUN_18010ed20 |
| 511 | Static | 16,29,98,8 | Unused Component Groups | |
| 123 | ListView | 7,41,209,99 | | UIListCtrl +0x4ea0 (the unused groups, 4) |
| 2405 | Group | 7,152,209,187 | Component File | |
| 381 | BmpBtn | 17,166,18,16 | (Open...) | UIBitmapButton +0x6b20, bitmap 0x5c3; FUN_18010ce60 |
| 378 | Static | 16,186,195,8 | (path) | UILabel +0xa1c8, DDX_Text of CString +0xa1c0 = the component library path |
| 124 | ListView | 16,199,191,133 | | UIListCtrl +0x5548 (the library's components, 5) |
| 2408 | Static | 233,152,320,14 | Hidden anchor point control for resizing | (hidden) |
| 2407 | Static | 233,152,72,9 | Machine Configuration | |
| 917 | TreeView | 233,165,328,173 | | CMDMMachineTreeCtrl +0x8aa0 (6) |
| 629 | Check | 222,348,58,10 | Workspace: | int +0x8e94 = `UseTbState` |
| 619 | ComboBox | 283,347,135,75 | | UICombobox +0x31f8, int +0x8e8c; CBN_SELCHANGE FUN_18010f0f0 |
| 1 | Button | 445,344,36,18 | OK | FUN_18010e9d0 |
| 2 | Button | 485,344,36,18 | Cancel | (MFC OnCancel) |
| 9 | Button | 525,344,36,18 | Help | |

The two bitmap buttons carry bitmap 0x5c3 (1475) with transparency 0xc0c0c0 (OnInitDialog FUN_18010e090).

### 2.1 Toolbar (CToolBar +0xa4b8, created in OnInitDialog by FUN_18010bb50, docked above the controls: `RepositionBars(0xe800, 0xe8ff)`)
Buttons 24 x 24, image list from bitmaps (`ImageList_AddMasked`, mask 0xc0c0c0); tooltips from the string table. In the
group-machine mode (`+0xa4a0`) the first six entries (New, Open, Save, Save As, separator, Jog) are left out; the 457 entry only
with `IsMTUserAn(0|1|2)`:

| # | cmd | bitmap | tooltip (string) | handler |
|---|---|---|---|---|
| 0 | 392 | 0x5b1 | 2021 Initialize the database to start building a new CNC machine. | FUN_18010dbb0 New |
| 1 | 394 | 0x5b2 | 2022 Load a machine definition from a file. | FUN_18010dd30 Open |
| 2 | 396 | 0x5b3 | 2023 Save the current machine definition file. | FUN_18010dfa0 Save |
| 3 | 398 | 0x5ab | 2011 Save machine definition file with a new name. | FUN_18010e010 Save As |
| 4 | 0 | - | separator | |
| 5 | 518 | 0x59f | 2143 Manually move the machine axes. | FUN_18010e4e0 (RunSimulation "JogMachine") |
| 6 | 407 | 0x5b4 | 2024 View the entire machine in the graphics window. | FUN_18010f530 (MCSolidMenuDisplay) |
| 7 | 409 | 0x5b5 | 2025 View the currently selected component group in the graphics window. | FUN_18010f480 (DrawGroup) |
| 8 | 411 | 0x5b6 | 2027 View the currently selected machine component in the graphics window. | FUN_18010f3e0 (DrawComponent) |
| 9 | 415 | 0x5ba | 2029 Change graphical user interface options. | FUN_18010f5e0 (options dialog 1179, FUN_180177d40) |
| 10 | 0 | - | separator | |
| 11 | 400 | 0x5ac | 2012 Edit general machine parameters. | FUN_18010e660 (`CCNCMachine::GetGenParams`) |
| 12 | 363 | 0x5bb | 2030 Edit the control definition. | FUN_18010d390 (`CControlInterface::MDMControlDialog`) |
| 13 | 418 | 0x5ca | 2019 Edit machine reference positions | FUN_18010ecf0 (`EditReferencePositions`) |
| 14 | 455 | 0x61c | 2136 Edit axis combinations | FUN_18010cb90 (`EditAxisCombinations`) |
| 15 | 457 | 0x9e8 | 2487 Convert Components with solid geometry to use MCO Meshes | FUN_18010d2d0 (dialog 2393, `ConvertSolidComponentsToMCO`) |
| 16 | 481 | 0x663 | 1974 Define names for data streams. | FUN_18010f100 (`EditStreamNames`) |
| 17 | 0 | - | separator | |
| 18 | 456 | 0x61f / 0x620 | 2137 Set password protection | FUN_18010e3f0 (`GetPassword` / `UnlockDb`); its image is the locked / unlocked one by `mdIsLocked` |

The message map (0x1802119c0 onward, AFX_MSGMAP_ENTRY read from the DLL) also routes 2359-2371 to the same handlers
(2363 OK, 2359 New, 2360 Open, 2361 Save, 2362 Save As, 2364 Jog, 2369 Gen. params, 2371 Ref. positions, 2367 / 2366 / 2365
view component / group / machine, 2368 options). Running inside SolidWorks: 518 / 407 / 409 / 411 disabled, 619 / 629 hidden.

### 2.2 Filling the dialog (MapToDlg FUN_18010c690 l.211443, OnInitDialog FUN_18010e090)
- Title (InitDlgTitle FUN_18010b420): the template caption `+0xa7f0` ("Machine Definition Manager - ") followed by
  - a group machine (`TpGroup` set): the group's name (`group + 4`), format `"%s%s"`;
  - no group, `mdFileSaved`: machine type 0 -> string 1887 with `genericMachDefFile` (truncated to 40 chars) and the lock text;
    other types `"%s%s %s"` = caption + `machDefFile` of the product (truncated to 40, `truncateFileNameString`) + (`mdIsLocked` ?
    2276 "(Read-only)" : "");
  - not saved: 1692 "File not saved" (type 0: through format 1887).
- 548 = `CCNCMachine::Comment`; 1000 checked = `FromMCExtensions`, enabled by FUN_1801099d0 (no group, type 2 or 0, MT licence,
  box not yet checked).
- `PostTextGroupChange` (not in the group mode), image lists FUN_180109660 (list views: 32 / 16 px, bitmaps @0x1803195b0 /
  @0x1803196f0, 49 + 78 entries), the unused groups FUN_18010ae90, the tree `CMDMMachineTreeCtrl::Build`, the library columns
  FUN_18010b680.
- Component library: with Mastercam Extensions the active file map's metric / inch entry (`MachineFileMap::FileName(9 | 8)`),
  else `compLib` (`CSystemFile::FullPath(compLib_exref)`); loaded by FUN_18010c3c0 (LoadComponentLibrary: the file, then
  FUN_18010ac10 reads its components into the global list @0x180368580); a failed load clears the path. 124 is enabled only with
  a path.
- 655 = `CtrlDefFile`; the posts FUN_18010a690 (2.4); the workspace FUN_18010b990 (2.6); FUN_18010a0d0 shows / hides (2.5).

### 2.3 Unused Component Groups (123; FUN_18010ae90 / AddAvailableGroup FUN_180109270)
The candidate (machine type, class, group type) list is `machGUIParams +0x58` (CMachineInterfaceParams::InitGroupInfo
@0x1800ff100): for every machine type 0..6 and class 0..3, 100, 101 the group types `GetFirstLastGroupTypes` @0x1800fe4d0 gives:

| machine type | class 1, 2, 3, 100, 101 | other classes |
|---|---|---|
| 1, 4, 6 | 0 | 0 |
| 2 | class 1, 3, 100: 1000..1001; class 2, 101: 1000..1004 | 0 |
| 3 | class 1, 2, 100, 101: 2000..2000; class 3: 2000..1999 (none) | 0 |
| 5 | class 1, 100: 3000..3000; class 2, 101: 3000..3001; class 3: 3000..2999 (none) | 0 |
| 0 | 0 | 0 |

(class 0 always gives type 0..0.) The list shows every entry of the machine's type (all types when the machine type is 0) that
the machine has not installed (`IsGroupInstalled(class, type)`), skipping duplicates (LVM_FINDITEM on the encoded class/type);
AddAvailableGroup keeps an entry only when machine type 5 or 0, or group type < 3000, and not (class 3, type 0); mapped groups
(class 100 / 101) only with `DisplayMappedParams`. Item text = `CComponentGroup::Descriptor` = the default name + 1885 " (Mapped)"
for a mapped group; image = `ImageIndex`; item data = `EncodeClassAndType`. Lathe / mill-turn machines (type 1 / 3) name class 0
1743 "Tool Changer Group".

Default group names (CComponentGroup::SetDefaultName @0x1800a25d0; strings 1716-1743; VTL = `CCNCMachine::VTL`):

| class | type | name |
|---|---|---|
| (no params) | | 1716 Custom Component Group |
| 0 | any | 1717 Miscellaneous Components Group |
| 1, 100 | 0 / 1000 / 1001 / 2000 / 3000 | 1733 Mill Table Group / 1734 Left (VTL: 1738 Lower) Spindle Group / 1735 Right (VTL: 1739 Upper) Spindle Group / 1736 Router Table Group / 1737 Wire Table Group |
| 2, 101 | 0 | 1718 Mill Spindle Group (machine type 4: 1719 Cutting Head Group, 6: 1720 Sinker Head Group) |
| 2, 101 | 1000 / 1001 / 1002 / 1003 / 1004 | 1721 Upper Left / 1723 Lower Left / 1722 Upper Right / 1724 Lower Right Tools Group (VTL: 1727 / 1729 / 1728 / 1730), 1725 Fixed Tools Group |
| 2, 101 | 2000 / 3000 / 3001 | 1726 Router Head Group / 1731 Upper Wire Guide Group / 1732 Lower Wire Guide Group |
| 3 | 0 / 1000 / 1001 | 1740 Pallet Changer Group / 1741 Tailstock Group / 1742 Steady Rest Group |

Double click on an item (NM_DBLCLK 123, FUN_18010d7f0): `AddGroup(class/type)` into the machine and the tree, the tree's root
expanded, the list rebuilt. NM_RCLICK (0xfffb) on 123 / 124 / 917 = the context menus (2.7). Drag and drop between the lists and
the tree: `BeginTVDrag` / `DropSelectedGroups` / `InsertFileComponent` (LVN_BEGINDRAG 0xff93, TVN_BEGINDRAG 0xfe69, WM_MOUSEMOVE /
WM_LBUTTONUP).

### 2.4 Post-processor (509 / 618; FUN_18010a690, FUN_18010ed20)
Machine type 0: nothing. Otherwise `CCNCControl::GetPostFilesList` (array of 0x21c-byte `file_postlist_ctrl`, path at +0x14);
entries whose path is "none" (and, in the group mode, files that do not exist) are dropped. Each item = the file's name + extension
(`reduce_filename`); the selection = the item equal (case-insensitive) to `PostProcFile`, else item 0 (and `PostProcFile` is set to
it). No post at all: one item "" (DAT_1801f29b4) and `PostProcFile` = the product's default post folder + the default post
extension. 618 = the folder of `PostProcFile`. Selecting another post: if its path differs, `ReadControlTypePostFromFile` (when
the control has a database copy, `GetControlCall & 4`, after yes/no 2004 "Replace existing control definition for this machine?"
/ 1860); `PostProcFile` = the post; 618 updated; dirty. No posts in the list: warning 2094.

Where the list comes from (decoded 2026-12-03): `GetPostFilesList` @180038680 copies the control's array `this+0x1e0` (count
`+0x200`), filled only by `GetInternalPostListFromFile` @180037360 from the control FILE (the page-3 records of the control type,
"NONE" paths left out; ctrl_read.c `ctrl_posts`). Both ways a machine gets its control open that file: from a definition file
`CCNCMachine::InitCtrlFromFile` @1800574e0 -> `ReadControlTypePostFromFile(CtrlDefFile, "NONE", MachTypeToCtrlType)`; from a part
(the group's machine, mode 0) `InitCtrlFromDb` @1800573f0 -> `ReadControlTypePostFromDB` @18003a260, which reads the part's pages
and then `OpenControlRead(CtrlDefFile)` + `GetInternalPostListFromFile`. CtrlDefFile is the path `FixPathsAndFiles` @180075520
leaves (InitFromDb @180057e30 / InitFromFile @1800581d0 call it; formats/machine_def.md 5 step 3: the name with ".mcam-control"
in GetDbFileFolder, the control's own folder, ... then the name as written). The control type: `MachTypeToCtrlType` @180076420
(lathe: 4 with rotary axes = type-5 components, `NumRotaryAxes` @18006c0b0, else 2).

### 2.5 Visibility (FUN_18010a0d0)
Machine type 0 or Mastercam Extensions: 647, 655, 348, 661, 651, 618, 509 are hidden and 2407 / 917 move up to 647's top (the
tree takes the freed height); otherwise shown and moved back (FUN_18010a0d0 l.210070-210140, `+0xa93c` remembers the state).
629 and 619 are **always hidden** (ShowWindow 0 on 0x275 / 0x26b). 1000 enabled as 2.2.

### 2.6 Workspace (629 / 619; FUN_18010b990, FUN_18010f140)
Items = `Workspaces_GETNAME(i)` for `Workspaces_GETSIZE()`; selection = the item equal to `TbState`; machine type 0 or no
workspaces: unchecked and disabled. 629 toggles via UpdateData + refill. (Both are hidden, 2.5.)

### 2.7 Context menus (OnContextMenu FUN_18010d030, commands FUN_18010f880 l.213468)
Menu by where the click is (`+0xa8c0` = the control): 123 -> 2344 (Icons / List / Details, view styles of the list), 124 -> 2346
(View Icons / List / Details, Sort by Name / Type; its "List" item 0x8051 removed), 917 -> 2345 (empty: Expand / Collapse all,
Large / Small icons), 2340 (a component), 2341 (the machine base), 2347 (a group). Menu 2340 items (`FUN_18010b0a0` enables them
for the component):

| command | text | action |
|---|---|---|
| 32794 (0x801a) | Properties... | `CMachineTreeCtrl::EditComponent` (3) |
| 32805 | Rename | `RenameItem` (label edit; TVN_ENDLABELEDIT FUN_18010d8a0: empty = old name, at most 0x77 chars, " (Mapped)" stripped) |
| 32795 / 32800 / 32941 | Delete / Delete component and all children / Delete all children | FUN_180109d80, `DeleteComponentChildrenFromTreeAndDb` |
| 32796 / 32804 | View... / View component group... | `DrawComponent` / `DrawGroup` |
| 32861 / 32862 | Expand all / Collapse all | `ExpandAll` / `CollapseAll` |
| 32847 / 32848 | Large / Small icons | the tree's image size (`DAT_1803683c4`) + Build |
| 32813 .. 32926 | Add component > ... | `CreateComponent(type)`, types in 3.1 |
| 32945 | Dump machine (Debug only) | |

Menu 2341 (machine base): Properties (32802, `EditMachineBase` = EditComponent), Rename (32807), View (32803). Menu 2347 (group):
Add component, Rename (32806), Remove (32801, confirm 2049), View (32804). Keys in the tree (TVN_KEYDOWN FUN_18010e340): Space =
`SetTreeItemState` (the shown-in-machine check), Delete = FUN_180109d80, `O` = EditComponent. NM_DBLCLK in the tree:
`CMDMMachineTreeCtrl::OnLButtonDblClk` (properties). The state image (check box) = shown in the machine window (`HideInMW` = 0 ->
state 2, else 1; groups: `AllCompsAreHidden`).

### 2.8 Buttons
- **348 Browse (control)** FUN_18010d5e0: file dialog (extensions `MCCDFileExtension(0x13)`, title 2096 "Control Definition Files"),
  `CtrlDefFile` = the file, `ctrlDef` = it, `InitCtrlFromFile`, 655 updated, dirty.
- **381 Open (component library)** FUN_18010ce60: `SelectMachineDefFile(path, types {0,1,2,3,5}, ...)`, LoadComponentLibrary;
  failure -> warning 107 (incompatible library), else `compLib` = the file.
- **1000** FUN_18010cc40: checked -> `ConvertToMtComponents`, `SaveToDb`, title, Build; toolbar 418 / 481 enabled by the box;
  the library list cleared and disabled, 378 emptied; FUN_18010a0d0.
- **OK** FUN_18010e9d0: UpdateData + FUN_18010c960 (description, Mastercam Extensions, workspace, the tree's expanded state into
  the machine). File mode (`+0xa4a0 = 0`): not dirty -> `SaveToDb` (unless locked); dirty -> yes/no/cancel 2054 / 2053 "Machine
  Definition File Not Saved": yes = Save (FUN_18010dfa0), no = `SaveToDb`, cancel = stay. Group mode, dirty: no valid axis
  combination -> warning 2263; an axis combination outside every machining mode -> warning 2253; else `TpGroupCompatibility` (+
  FUN_180163130 dialog 1237 "Dropped Operation Compatibility" when < 5), when > 1: the control's database copy rewritten
  (`WriteControlToDB`), `FixPathsAndFiles`, `SaveToDb`, `UpdateOperations`, `UpdateAxisCombinations`. Then `OnOK`.
- **Cancel**: MFC default (EndDialog 2); MachineDefinitionMgr restores the part in mode 1.
- **New** FUN_18010dbb0: dirty and unlocked -> yes/no/cancel 2075 / 2074 (or 1963 / 1962 when the database has geometry); yes =
  Save; `dbinit`, `mdIsLocked = 0`, machine type chooser FUN_180122fc0, `CreateMachine(type)`, FUN_18010b2b0 (refill everything,
  `mdFileSaved = 0`), title.
- **Open** FUN_18010dd30: the same save prompt; `SelectMachineDefFile(machDefFile or genericMachDefFile, +0xa750 types, title 2073 /
  2058)`; `MDFileMachineType` -> product bits (0: 0x178, 1: 8, 2: 0x20, 3: 0x40, 5: 0x10) else warning 2285 "Selected file is not a
  machine definition file."; FUN_180110350 (open the file into the database + machine), refill, title, `CheckDisplayLevels`.
- **Save** FUN_18010dfa0: with `mdFileSaved`: FUN_18010c960, `SaveToDb`, `OnMDFileSave(machine, dlg)` (writes the file), Build;
  else Save As. **Save As** FUN_18010e010: `SaveToDb`, `OnMDFileSaveAs(machine, &moved, dlg)`, title, refill.

## 3. The tree (917; CMDMMachineTreeCtrl::Build @0x180150ec0 l.261338, CMachineTreeCtrl MachineTreeCtrl.cpp)
- No machine or no `MachineBase`: the tree disabled, background 0xc0c0c0, warning 1864 "The machine definition is invalid. The
  machine base is missing. Components cannot be added to this machine."
- Root = the machine base component: text `CMachineComponent::Name`, image = its `ImageIndex` (vtable +0xf8), state image as 2.7.
- Children of the root, in `FirstGroup` / `GetNext` order: the component groups (AddGroup @0x180150af0): text =
  `Descriptor` (name + " (Mapped)"), image = `ImageIndex`, mapped groups drawn in `Wd_colors[DAT_1803683bd]`; mapped groups are
  left out unless `DisplayMappedParams`; machine type 1 / 3: class 0 renamed 1743 "Tool Changer Group".
- Components (AddComponents @0x18012a970, depth first: first child vtable +0x50, next sibling +0x70, starting with the machine
  base's first child): each under its parent component's item, or - when the parent is the machine base - under its group's item
  (AddComponent @0x18012a4e0). Text = `Name`; a tool (type 201) "T%1!d! - %2" (string 106) with its tool number, inside a tool
  locator (parent type 207) "Station %1!d!: %2!s!" (137). Image = `ImageIndex` (4.2).
- MT turrets (307, `MTTurretComponent`): `AddMtTurretTreeItem` @18012aec0 adds the turret item (vtable +0x2e8) and then
  `RenderMtTurretChildrenToTree` @18012f510: the item's children deleted, the turret's tool locators collected (FUN_180125340(..,
  0xcf = type 207)); the tree's mode `+0x398`: 4 -> nothing more; < 2 -> each locator under the turret item + `AddMultiStationToolLocator`;
  otherwise the locators grouped by turret index position (TurretIndexPosition / TurretIndexPositionInfo, a sorted map) - the grouping,
  and where `+0x398` is set, NOT DECODED. No disc definition and no corpus part holds a type 307 component (2026-12-03), so the port
  still leaves 307 rows out.
- The ClassEnt (ASSOC 38) components: the factory type is the archive's u32 after the two CStrings (MdComponent::Serialize
  @180186b70: +0x78, then +0x7c = machine_component_type +0x7c, the field ASSOC 12 keeps at ent +0xe4). On the disc all 54 are
  type 303 (Lathe Upper / Lower Turret, VTL [Upper / Lower] Turret; first tag CMachineComponent, second MdComponent), so they show
  "Turret" and its image and pages; their HideInMW / GeoType are inside the archive: NOT DECODED (0 / -1).
- Then `ExpandTreeCtrl` (the stored expanded state), the root selected.

### 3.1 Component types (ComponentFactory::MakeComponent @0x1801b4e70; menu 2340 -> CreateComponent(type); TypeStrID; ImageIndex; InitDialogIDs)

| type | class | Add menu (cmd) | type string (TypeStrID) | image | pages (InitDialogIDs) |
|---|---|---|---|---|---|
| 1 | CStockComponent | Stock... (32842) | 1774 Stock | 0x31 | geo + 1277 |
| 2 | CMiscComponent | Miscellaneous... (32811) | 1744 Miscellaneous | 0x32 | geo + 1224 |
| 3 | CMachineBaseComponent | - | 1745 Machine Base | 0x33 | geo + 1224 |
| 4 | CLinearAxisComponent | Linear axis... (32813) | 1746 Linear Axis | 0x34 | geo + 1219 + 1224 |
| 5 | CRotaryAxisComponent | Rotary axis... (32814) | 1747 Rotary Axis | 0x35 | geo + 1220 + 1224 |
| 6 | CGuideBushingComponent | Guide bushing... (32824) | 1757 Guide Bushing | 0x48 | geo + 1224 |
| 100 | CRectTableComponent | Machine table... (32815) | 1748 Machine Table | 0x36 | geo + 1224 |
| 102 | CWireTableComponent | Wire EDM table... (32818) | 1750 Wire EDM Table | 0x41 | geo + 1224 |
| 103 | CFixtureComponent | General fixture... (32817) | 1751 General Fixture | 0x49 | geo + 1224 |
| 106 | CChuckComponent | Chuck... (32821) | 1754 Chuck (params +0x4a8 = 1: 1756 Collet Chuck) | 0x37 | 1188 + 1181 + 1224 |
| 107 | CChuckJawsComponent | Chuck jaws... (32846) | 1755 Chuck Jaws (or 1802 Collet) | 0x44 | 1199 |
| 201 | CToolComponent | Tool... (32843) | 1775 Tool | 0x46 | geo + 1267 + 1224 |
| 203 | CMultiHeadComponent | Router spindle... (32835) | 1768 Router Spindle | 0x3f | 1232 + 1233 + 1273 |
| 204 | CMultiHeadPiggyComponent | Router piggyback spindle... (32839) | 1761 Router PiggyBack Spindle | 0x40 | 1232 + 1233 + 1273 |
| 205 | CUpperGuideComponent | Wire EDM upper guide... (32840) | 1772 Upper Wire Guide | 0x42 | geo + 1253 + 1224 |
| 206 | CLowerGuideComponent | Wire EDM lower guide... (32841) | 1773 Lower Wire Guide | 0x43 | geo + 1224 |
| 207 | MdToolLocator | Tool Locator ... (32926) | 1758 Tool Locator | 0x4a | geo + 2396 |
| 301 | CToolSpindleComponent | Tool spindle... (32830) | 1763 Tool Spindle | 0x39 | geo + 1224 |
| 303 | CTurretComponent (MTTurretComponent when 1000 is checked: 307) | Turret... (32832) | 1765 Turret | 0x3a | 1187 + 1224 |
| 304 | CAggregateComponent | Aggregate... (32833) | 1766 Aggregate | 0x3d | 1229 + 1228 + 1272 |
| 305 | CDrillBlockComponent | Drill block... (32834) | 1767 Drill Block | 0x3e | 1231 + 1230 + 1271 |
| 306 | CGangToolComponent | Gang tool... (32844) | 1776 Gang Tool | 0x47 | 1268 + 1224 |
| 307 | MTTurretComponent | - | (as 303) | | 1180 + 2394 + 1187 + 1224 |
| 400 | CATCComponent | ATC... (32829) | 1762 Automatic Tool Changer | 0x38 | 1225 + 1224 |
| 401 | CTailstockComponent | Tailstock... (32836) | 1769 Tailstock | 0x3b | 1182 + 1189 + 1224 |
| 402 | CLatheCenterComponent | Tailstock center... (32837) | 1770 Center | 0x45 | 1197 |
| 403 | CSteadyRestComponent | Steady rest... (32838) | 1771 Steady Rest | 0x3c | 1198 + 1224 |
| 404 | MdMTTailstock | (0x809f) | 2516 MT Tailstock | 0x4b | geo |

"geo" = CMachineComponent::InitDialogIDs @0x18008cd80: the geometry pages 1184 Block, 1266 Cylinder, 1185 Extrude, 1186
Revolved, 1183 Solid, 1205 STL (one of them is shown, by the component's geometry type: InitGeoTypes @0x18008cfc0 lists the
geometry types 0, 1, 2, 7, 3, 4, 5, 6 - the type -> page pairing is NOT DECODED). Unlisted classes' `InitDialogIDs` call the
base first, then append theirs. Other type numbers (e.g. 200) are NOT DECODED.

## 4. Component properties (dialog 1178 "Machine Component Manager - ", CComponentDlg)
`CMachineTreeCtrl::EditComponent` @0x18012d7f0: the selected item's component (a clone when the component is attached to
entities, vtable +0xb0 / +0x8), its `Edit(parent, 0)` (vtable +0x2a8); OK -> the tree item's text / image refreshed, tool
locators re-laid out. `CMachineComponent::Edit` @0x180089470: `InitComponentDefDlg` @0x18008c4f0 = `GetParams`, `new
CComponentDlg` (FUN_1800982c0: `CTabDialog(pages +0xbc0, tab titles +0xc18, 0x49a, tab ctrl 0x1c1)`), DoModal; Cancel ->
`SetParams(saved copy)`.
Template 289 x 230 DLU: 4294901759 Static (7,40,26,8) "Name:", 833 Edit (36,37,142,14), 449 Tab (7,61,275,134), OK (166,204),
Cancel (206,204), Help (246,204). Tab titles (InitTabIDs @0x18008d140): 2079 "Parameters", 2080 "Geometry", 2081
"Position/Orientation On Machine"; the overrides (mcmachinedef_all.c l.116777-324542): CChuckJawsComponent / CLatheCenterComponent
2080 only; CFixtureComponent / CGuideBushingComponent / CLowerGuideComponent / CMachineBaseComponent / CMiscComponent /
CRectTableComponent / CStockComponent / CWireTableComponent 2080 + 2081; MdToolLocator 2079 + 2080; CTurretComponent 2079 + 2080 +
2081; MTTurretComponent 2079 + 2525 "Tool Locator Positions" + 2080 + 2081; the other classes the base's three.
`CTabDialog::OnInitDialog` @0x18016ac10: a UITabCtrl (CBCGPTabWnd) over the template's tab control 0x1c1, GetCtrlData, InitTabText
@0x18016a9c0 (one child window per title, `AddTab`), SetWindowSizes / SetWindowPositions (OK / Cancel / Help re-placed).

### 4.1 The page of each tab (decoded 2026-12-03, branch mdef-ui2)
The sheet's constructor FUN_1800982c0 creates (through the component's vtable) the parameters page `+0x16f0` (CreateParamsDlg
+0x228), the additional page `+0x16f8` (CreateAdditionalParamsDlg +0x240), the class geometry pages `+0x1708 / +0x1710`
(CreateGeoDlg FUN_180098910) and the position page `+0x1700` (CreatePosnOrientDlg +0x298), plus two sets of the six generic
geometry pages (FUN_180153940 / FUN_180163780 / FUN_180165bf0 / FUN_18002d5a0 / FUN_1800d1590 / FUN_1800def20 / FUN_18015e390).
A tab change (FUN_180099240 -> FUN_180099f10) calls `ShowTabDlg(tab, SW_HIDE / SW_SHOW)` (vtable +0x210):
`CMachineComponent::ShowTabDlg` @18008fcf0 looks the tab's title id up (`+0xc20`, the InitTabIDs list) - 2079 (0x81f) -> the
parameters page (FUN_180099bc0, template `ParamsIDD` +0x220), 2080 (0x820) -> the geometry page of `GeoType` (FUN_180099cc0 ->
FUN_180099790), 2081 (0x821) -> the position page (FUN_180099df0, template `PosnOrientIDD` +0x290); `CTurretComponent::ShowTabDlg`
@1800cf7d0 adds 2525 (0x9dd) -> the additional page (FUN_180099ac0, `AdditionalParamsIDD`); `CChuckJawsComponent` @180097bf0 /
`CLatheCenterComponent` @1800a6c70 show the geometry page only.

| | Parameters (`ParamsIDD`) | Geometry when GeoType = 1 (`GeoIDD`) | Position/Orientation (`PosnOrientIDD`) |
|---|---|---|---|
| base `CMachineComponent` | 0 (none) @18008dd10 | 0 @18008b7b0 | 1224 "Position Orientation Page" @18008dd20 |
| 1 Stock | - | - | 1277 "Stock Position Page" @1800bb990 |
| 4 Linear axis | 1219 @1800a8b30 | - | 1224 |
| 5 Rotary axis | 1220 @1800af1c0 | - | 1224 |
| 106 Chuck | 1181 @180092a90 | 1188 @180091510 | 1224 |
| 107 Chuck jaws | - | 1199 @180095060 | 0 @180096c70 |
| 201 Tool | 1267 @1800c6b40 | 1269 @1800c1cc0 | 1224 |
| 203 Router spindle | 1232 @1800ac390 | 1233 @1800abc60 | 1273 @1800ac3a0 |
| 204 Router piggyback | 1248 @1800ad080 | 1249 @1800ac950 | 1275 @1800ad090 |
| 205 Upper wire guide | 1253 @1800d0b40 | - | 1224 |
| 207 Tool locator | 2396 (MdToolLocator @18018b380) | - | 1224 |
| 301 Tool spindle | 1226 (0x4ca); with Mastercam Extensions 0x94b under a turret / 0x94a under an ATC (@1800ca1c0) | - | 1224 |
| 303 Turret / 307 MT turret | 1180 / 2519 (type 307) @1800ceb50 | 1187 @1800cdcf0 | 1224 |
| 304 Aggregate | 1228 @180084b70 | 1229 @180083f50 | 1272 @180084b80 |
| 305 Drill block | 1231 @18009b730 | 1230 @18009aa70 | 1271 @18009b740 |
| 306 Gang tool | 1268 @18009da10 | - | 1224 |
| 400 ATC | 1225 @180085920 | - | 1224 |
| 401 Tailstock | 1182 @1800be210 | 1189 @1800bd6e0 | 1224 |
| 402 Lathe center | - | 1197 @1800a5930 | 0 @1800a6770 |
| 403 Steady rest | 1198 @1800b8fd0 | - | 1224 |

2525 (MT turret): 2394 "Turret Positions Page" (MTTurretComponent::AdditionalParamsIDD @1801a8230). The geometry page by GeoType
(`CMachineComponent::GeoType` @18008b7c0 = params +0x248 = ASSOC 12 ent +0x2b0; FUN_180099790): 0 -> 1260 "No Geometry Dialog", 1 ->
the class's `GeoIDD`, 2 -> 1183 Solid, 3 -> 1184 Block, 4 -> 1266 Cylinder, 5 -> 1185 Extrude, 6 -> 1186 Revolved, 7 -> 1205 STL.
Measured on the 76 disc definitions: GeoType 0 in every ASSOC 12 component but the 22 tailstocks (1). (The per-class page lists of
3.1 are `InitDialogIDs`; they differ from the tab pages for 204 and 303 / 307 and are not what the tabs show.)

The sheet's own toolbar (OnInitDialog FUN_180098c50): commands 518 / 407 / 409 / 411 / 415 with bitmaps 0x59f / 0x5b4 / 0x5b5 /
0x5b6 / 0x5ba (24 x 24, ImageList_AddMasked 0xc0c0c0) and tooltips 2143 / 2024 / 2035 / 2037 / 2029; the first (Jog) left out when the
machine has a toolpath group (and for types 1 / 106 / 107 / 401 / 402 / 403 outside the manager when not all axis geometry is
defined); 518 disabled without Mastercam Extensions. NOT PORTED (the sheet is read-only, MDU-2).

The pages' values: 4.3. The GeoType of ClassEnt (ASSOC 38) components: the archive's Params +0x248 (machine_def.md 2.2; mdef_read.c
mdef_a38_params, 2026-12-03: 0 in all 54 on the disc). NOT DECODED: Turret() / ATC() for the tool spindle's Mastercam-Extensions
pages, CTabDialog::SetWindowSizes' exact sheet geometry.

### 4.3 The pages' values (decoded 2026-12-03, branch mdef-ui3; MDU-6)
Per control: formats/machine_def_pages.tsv (page class, ctor, DoDataExchange, OnInitDialog and fill function per page; every
control with its source, record offset, transformation and enable rule, cited). The dispatch: a page's OnInitDialog (vtable +0x2f8)
runs the base FUN_1800bc690 (MCDialog::OnInitDialog) and then the class's fill, vtable +0x380 ("MapToDlg"); DoDataExchange is +0x210,
the write-back +0x388. The sheet creates each page window from the component's `ParamsIDD` / `GeoIDD` (FUN_180099bc0 l.119828 /
FUN_180099cc0 l.119870), not from the id a page ctor passes (1197's ctor passes 1189, the piggyback's 1232 / 1233).
- The values come from the component's machine_component_type (Params = ASSOC 12 ent +0x68; ClassEnt: the archive's fields),
  subclass parameters at UParams = Params +0x4a0. MCReal edits SetValue(v, min, max, n) (the limits printed 0x2a16a1b1 are +-1e38),
  MCByte / MCShort / MCLong integers, DDX_Check / DDX_Radio / DDX_CBIndex / DDX_CBString as listed.
- Pages that change the component when they open (the port shows the changed value, the record stays as read): 1224 zeroes RefPt /
  InitPt and sets InitXform to the Top view when GeoType is 0 (every disc component but the tailstocks: all six edits 0, 829 checked
  and disabled, the rest of the page greyed); 1220 clamps InitAngle into the travel limits, raises / lowers the reposition angles to
  them and snaps IndexAngle (0 without indexing, else 360 / int(360 / v)); 1188 sets OD / thickness <= 0.001 to 1.0; 1181 981 /
  1182 480 cleared unless GeoType 1; 1199 1110 cleared when the radio is not 0 or the machine has no stock; 1266 sets a length
  < 0.002 to 2.0. Not ported because they write the database or files: 1228 when the component has no aggregate entity (the fill
  creates one: the page is then left empty), 1231 (a temporary tool library), 1183 / 1205 (clear a missing entity id); 1267 / 1268
  rewrite out-of-range tool position numbers (FindOpenPocket / FindOpenFace / FindOpenPosition: NOT DECODED, those edits left empty).
- Other sources than the record: 1219 335 / 458 = the machine's MaxLinearFeedrate (A22 ent +0x188 / +0x190) when its
  UseMaxLinearFeedrate (ent +0x1a0) is set, 627 shown only then; 1219 / 1220 955 items by the machine type; 1180 296 / 946 / 911 /
  949 / 912 / 915 only without Mastercam Extensions; the geometry combo 137 lists the class's InitGeoTypes (no selection when the
  GeoType is not in it: 1233 / 1249 / 1229 / 1230 at GeoType 1).
- Ported (viewer/core_ui/cui_mdef_pages.c): 1224, 1277, 1273, 1275, 1260, 1219, 1220, 1225, 1226, 1180, 2519, 1187, 1181, 1188,
  1182, 1189, 1197, 1198, 1199, 1232, 1248, 1253, 1268, 1269, the shared geometry controls (137 / 843 / 239), 1184, 1185, 1266
  (but its 955 axis combo). The texts of the combos from the string table (cui_mdef_str.inc, generated).
- Since mdef-ui4 (6.3) also: 1224 134 / 1226 924 / 2379 924 view names (SearchPlanePtr over the part's planes); the axis pickers
  1219 450, 1220 336 / 340, 1180 / 2519 336 / 338 (CAxisPickerCtrl drawn, the slots the pages hide after the first paint); 1226 /
  2378 879 (ATC(true): the component id at Params +0x218 against the spindle's UParams +8); 1271 / 1272 anchors (ASSOC 16 / 17);
  1228 (type combo, block number, the radios, the stations tree); 1267 (tool library path, tool description / type, ATC / turret /
  gang names and numbers, the enables - no definition on the disc has a tool component, so no scene shows it).
- Left empty (NOT DECODED, or outside the component record): 1231 924 and the 1231 tool tree (the drill block's temporary tool
  library); 1228's station fields (shown for a selected station; the root is selected at open); a lathe tool's description
  (ltl_make_description: no port) on 1267 861 / in 1228's tree; the translucency trackbar 846 (ours: no slider); 2394 / 2396 (turret
  positions, tool locator stations: object +0xc98.. outside the body, station interface not identified; no disc definition has
  them); 2378 / 2379's other fields (the Mastercam-Extensions spindle pages, not reached: 4.1); 1197 / lathe center geo list
  (sld_solids_ok); 1266 955 (FUN_180083110: component type 1 / 0x6b / 0x192 with machine type 2 and a toolpath group - not
  followed further); 1183 / 1205 entity descriptions.

Other dialogs of the manager (templates only, behaviour NOT DECODED): 1179 Options, 1191-1196 / 1256-1258 / 1234 general
machine parameter pages (`GetGenParams`), 1200 / 1201 Copy / Move, 1202 Add Component, 1203 / 1204 warnings, 1208-1213
machining modes, 1215 / 1223 / 1240 / 1246 axis combinations, 1217 / 1241 / 1242 / 1278 reference positions, 1218 machine
types, 1235-1239 / 1247 replace / save group machine, 1244 / 1245 password, 1259 block creation, 1270 / 1276 / 1281 / 1282 /
2380 tools on the machine, 1279 display level conflict, 1280 data stream names, 2393 MCO conversion.

### 4.2 Images (decoded 2026-12-03)
- The tree (`CMachineTreeCtrl::BuildTVImageLists` @18012b590): two image lists of 78 bitmaps, `ImageList_AddMasked(.., 0xffffff)`
  (white clear): 32 x 32 from the u32 table @0x1803195b0 (1296 .. 2539) and 16 x 16 from @0x1803196f0 (1315 .. 2538), mcmachinedefres
  BITMAP ids. `CMDMMachineTreeCtrl::Build` @180150ec0 sets the 32 px list when `DAT_1803683c4` = 0 (.bss: 0 at start), the 16 px list
  otherwise; menu 32847 Large icons sets 0, 32848 Small icons 3 (FUN_18010f880 / FUN_18001aea0), then Build. An item's image = its
  `ImageIndex` (components: the class constant of 3.1; groups: `CComponentGroup::ImageIndex` @1800a0380 = object +0x80 = ASSOC 13
  ent +0xe0, 0 .. 29 on the disc).
- The state images (`CMDMMachineTreeCtrl::BuildStateImageLists` @180151320): 0x5bf / 0x5c0 / 0x5c1 (32 x 16) and 0x611 / 0x612 / 0x613
  (24 x 12), white clear. Ours: the Qt check box (the same two states).
- The list views (FUN_180109660): 123 (`+0x4ee0`) gets the first 49 entries of both tables (32 px LVSIL_NORMAL, 16 px LVSIL_SMALL),
  124 (`+0x5588`) all 78; `ImageList_Add` without a mask. Which image an unused group / library item shows: NOT DECODED (FUN_18010ae90
  / FUN_18010ac10 item data).
- Toolbar 2.1 and the bitmap buttons (0x5c3): `ImageList_AddMasked` / `SetTransparencyColor` 0xc0c0c0.
- The images come from the user's own mcmachinedefres.dll through the icon pack (tools/extract_icons.py:
  `mcmachinedefres_BMPK_<id>.png` 192,192,192 clear, `mcmachinedefres_BMPW_<id>.png` white clear); without the pack the letters stay.

## 5. Where the definition is read and written (cited; the formats are mdef-read's)
| step | function |
|---|---|
| file -> database | `OpenMachineDefFile(path)` (mode 1), FUN_180110350 (Open button) |
| database -> machine | `NewCNCMachineFromEnt(0)`, `NewCNCMachineFromDb(1, type)`, `NewCNCMachineFromTpGroup(group)` (mode 0) |
| machine -> database | `CCNCMachine::SaveToDb(0)` (OK, Save, Save As, 1000) |
| database -> file | `OnMDFileSave(machine, dlg)` / `OnMDFileSaveAs(machine, &moved, dlg)` |
| component library | FUN_18010c300 / FUN_18010ac10 into the list @0x180368580 (each entry: vtable +0x10 name, +0xf8 image, +0x100 type string) |
| control | `CtrlDefFile`, `InitCtrlFromFile`, `GetPostFilesList`, `ReadControlTypePostFromFile`, `WriteControlToDB` |

## 6. Our port (2026-12-03, branch mdef-ui)
- `viewer/mdef_view.h`: the interface a reader fills (`MdefView`: the CCNCMachine values the dialog shows - type, Mastercam
  Extensions, VTL, DisplayMappedParams, lock / saved, the toolpath group's name, the file, Comment, CtrlDefFile, PostProcFile, the
  control's post list (+ FileNameIsNone per post), the component library and its components (name + factory type), and the tree's
  nodes: the machine base, the groups (class / type), the components (factory type, parent, HideInMW, tool number, station,
  TypeStrID variant)); `md_start(view, group)` opens the dialog on it.
- `viewer/core_ui/cui_mdef.c`: the decoded rules on top of it - the title (2.2), visibility (2.5), the unused groups (2.3), post
  items / folder (2.4), tree rows (3), type strings / pages / tabs (3.1, 4), the toolbar (2.1), the context menus (2.7) - read-only:
  every editing control, the toolbar and the context-menu commands but Properties / Expand all / Collapse all are greyed (MDU-2).
  Templates and menus: `cui_mdef_tmpl.inc`, generated by `tools/gen_mdef_templates.py` (tools/pe_dialogs.py PE_CSTYLE=1 + pe_menus.py)
  from mcmachinedefres.dll; the list 124's columns: 1889 "Name" (55 %) / 1890 "Type" (45 %) (FUN_18010b680); both list views
  are LVS_ICON in the template (123 0x50810108, 124 0x5081000c), the tree TVS_HASBUTTONS | HASLINES | LINESATROOT.
- `viewer/core_ui/cui_mdef_file.c` (after merging mdef-read b461b43b): `mdv_from_file` fills the view from a definition file through
  mdef-read's reader (viewer/mdef_read.c). Fields (formats/machine_def.md 2): machine ASSOC 22 Type +0x68, VTL +0x6c
  (CCNCMachine::VTL @18007bce0 object +0xdc; the 4 VTL lathes on the disc 1, the 18 other lathes 0), FromMCExtensions +0x158,
  control +0x8ac, post +0x9b1, comment +0xdc5, DisplayMappedParams 0 (InitFromFile); groups ASSOC 13 name = CComponentGroup::Name
  @1800a1830 (object +8 = ent +0x68), class / type = CComponentGroupParams::Class / Type @1800a3250 / @1800a3b20 (the first
  parameter list ASSOC 21, ent +0x68 / +0x6c), the group's first component ent +0xe8 = the component SetGroup @18008f410 gives the
  group (CCNCMachine::InitGroupsFromFile @180058970; 256 / 256 top-level components on the disc have one); components ASSOC 12
  type ent +0xe4, HideInMW object +0x264 = ent +0x2ac (Params = object +0x20 @18008dcf0; 0 in all 772 on the disc), the chuck's
  TypeStrID switch UParams +8 = ent +0x510 (3 in all 50 chucks: "Chuck"). NOT DECODED / not read: ClassEnt (ASSOC 38) component
  types (no type string), tool numbers / stations (no tool / locator / MT turret component in any disc file), the control's post
  list (mdef-control; 509 empty, 618 = PostProcFile's folder), the lock (password), the component library setting (compLib).
  Test step `mdefopen:PATH[,group]`; scenes `mdef_disc_*` (MILL DEFAULT, VTL MULTI TURRET, ROUTER DUAL TABLE FIXED GANTRY - 5X5
  DRILL BLOCK, WIRE DEFAULT, LATHE MULTI AXIS MILL - TURN ADVANCED 2 - 4 - B, ALL MILL COMPONENTS.MCAM-GMD).
- `viewer/core_ui/cui_mdef_stub.c`: **TEST STUB** - fills an `MdefView` from a fixture text file (tools/tests/data/mdef/*.mdv,
  written by hand for the tests); it parses no Mastercam file and is reachable only from the test step `mdefstub:`.
- `viewer-qt/src/mdefdlg.cpp`: dialog 1177 (FloatDlg; the toolbar at the client's top left, the controls at their template
  positions, the compact layout of 2.5) and the properties sheet 1178 (name, the tab titles; the pages: an empty frame, MDU-3).
- Test steps: `mdefstub:FIXTURE[,group]`, `mdef` (cui dump), `mdefsel:ROW`, `mdefprops[:ROW]`, `mdeftab:I`, `mdefpropsclose`,
  `mdefok`, `mdefcancel`; through the widgets `mdefset:917=ROW|menu=ROW,CMD|tb=CMD|ID` and `mdefdlg` (dump). Scenes `mdef_*`
  (tools/tests/misc_scenes.txt).
- Menu (mdef-ui): Machine > Machine Definition and Group Properties > Edit greyed until a reader opens the current group's definition
  (MD-1 (1), MDU-4); mdef-ui2 enables the ribbon command (6.1).

### 6.1 mdef-ui2 (2026-12-03)
- **The ribbon command** Machine > Machine Definition (FT RunMachineDefinitionManager, mode 1) is enabled, read-only, when a machine
  group is active and its definition file (op_group +0x355 = `F.grp_mdef`) is found in the part's folder or as stored
  (`md_ribbon_ok` / `md_run_ribbon`, cui_mdef_file.c); then the dialog shows that file as Mastercam does (it opens the file as the
  database). Greyed: no machine group (mode 2), a file not found (2291 + the type chooser), `GroupMachineIsHiddenDefault` (2290) -
  NOT PORTED. Group Properties > Edit (467, mode 0) stays greyed (cui_grpprops.c); its view is the test step `mdefgroup`:
  `mdv_from_part(part, F.grp_mach, F.grp_name)` reads the group's own machine records (ASSOC 22 / 13 / 21 / 12 / 38) of the part
  through mdef-read's `mdef_part_load` + `mdef_machine_read(.., op_group +0x1170)`; the title shows the group's name.
- **Posts** (2.4): both views read the control file's post list through mdef-control's reader (`ctrl_open` + `ctrl_posts` of
  `ctrl_type_of_machine(type, type-5 components)`); the control file found as FixPathsAndFiles step 3 from the database folder (the
  definition file's folder in mode 1, the part's folder in mode 0) and the control's own folder (`find_ctrl`; the product-default
  folders GetPath(machDefFile) / the default control folder / AppDir(1) left out: not known here); 655 shows the found path.
- **Images** (4.2) through the icon pack; the tree's Large / Small icons menu commands work (they only change the image size).
- **Pages** (4.1): the sheet shows the current tab's page template read-only (`md_props_page`; the 41 page templates are generated
  into cui_mdef_tmpl.inc); the values stay empty (the pages' DDX NOT DECODED, MDU-6).
- **ClassEnt types** (3): the archive's type (all 54 disc turrets: 303); since mdef-ui3 all the archived Params fields (6.2).
- **Template styles**: the generator keeps BS_MULTILINE (0x2000, flag 4: buttons 500 "= Position On Component / Stock" of 1224 /
  1277, the text wrapped at word breaks) and SS_PATHELLIPSIS (0x8000, flag 8: 1177's 655 / 618 / 378 and 1277's 119; DrawText's
  DT_PATH_ELLIPSIS: the text after the last separator kept, "..." for the end of what precedes it). The page controls get the
  templates' dialog font (UI-4) like the rest of the dialog. ui_text_check: no mdef text problem left.
- Checked on the 4 corpus groups mdef-read matched exactly (~/mastercam-re/work/mdef_read/orclass.tsv): mc-test01.mcam, ROUGH
  POCKET_ FINISH FLOWLINE.mcam, ROUGH POCKET V HS AREA ROUGHING.mcam, CURVE 5 AXIS TOOL AXIS CONTROL TO POINT.mcam (all Mill
  Default): mode 1 and mode 0 give the same tree but for the user-added Stock component the parts hold (EXACT-BUT-USER-ADDED-
  COMPONENT), 509 = MPFAN.PST (default.mcam-control's mill list), 618 = the shared mill/Posts folder. Scenes `mdef_part_ribbon`,
  `mdef_part_group`, `mdef_part_5ax`, `mdef_nogroup`, `mdef_disc_vtl_pages`.
- Wanted from mdef-read2 (not edited here): an exported FixPathsAndFiles control search (`fix_paths` is static) and the ClassEnt
  archive's fields (type / HideInMW / GeoType) as reader API; cui_mdef_file.c repeats the archive walk to its type only.

### 6.2 mdef-ui3 (2026-12-03)
- **Page values** (4.3, MDU-6): `md_page_value` / `md_page_items` / `md_page_enabled` / `md_page_visible` (cui_mdef_pages.c) from the
  component's Params image (`MdvNode.params`); the Qt sheet fills edits, check boxes / radios (not auto-exclusive: a page holds
  several groups), combos and statics; the dump prints the values (`=text`, `(text)*` checked, `{a|*b}`, `(g)` greyed). Scenes
  `mdef_pages_lathe` / `mdef_pages_router` (every row, every tab of LATHE DEFAULT / ROUTER DEFAULT).
- **Reader API** (commit 1008ea46, for mdef-read3 to adopt): `mdef_a38_params` / `mdef_comp_params` (ClassEnt fields at their Params
  offsets, incl. HideInMW +0x244 and GeoType +0x248) and `mdef_ctrl_search` (fix_paths' control search, factored out; mdef_dump
  --oracle unchanged on all 338 corpus groups). cui_mdef_file.c uses both (its own archive walk and control search removed).
- **The menu** (MDU-4): enabled when the active group's definition file is found AND mdef_machine_read reads it (cached per path and
  mtime). Checked on the 34 corpus parts with lathe / router / wire groups (orclass.tsv): 30 open their group's file (20 LATHE
  DEFAULT, 9 ROUTER DEFAULT / MM, 1 WIRE DEFAULT); 4 (NESTING GEOM x3, DRAWING #6) are greyed: the group mcam_load takes as the
  active one (the last parent-0 group, mcam_load.c l.1225) has no definition path (op_group +0x355 empty) - mcam_load's rule, not
  the menu's. No corpus part has a mill-turn group. (Fixed in mdef-ui4, 6.3: the rule was wrong; the four now open ROUTER DEFAULT.)

### 6.3 mdef-ui4 (2026-12-03)
- **The active machine group when a part opens** (mcam_load.c, commit f9c41019). Mastercam: `RetrieveActiveGroupIndex` ->
  `RetrieveInsertLocationGroupIndex` @180901090 -> the op manager's insert arrow; `COpMgrTree::LoadTree` @18037e0c0 (param 0) puts the
  arrow after the last op / group item in tree order (`BuildAllItems` @1800bd6b0), and only groups with op_group `+0x134` == 1 (the
  machine / toolpath groups; 4 = pattern) enter the tree (`COperationsArray::InitGroups` @18030a8c0). So: the last top-level group
  with +0x134 == 1 (falling back to the old rule when there is none). The nesting / level-named groups have 0 or 5. 53 corpus parts
  change: NESTING GEOM x3 / DRAWING #6 now take Machine Group-1 (ROUTER DEFAULT opens: 6.2's four greyed parts), TUTORIAL #1
  TURNING TOOLPATHS takes its mill-turn group 'Integrex' (what LATHE_NEWOP_TEST_MILLTURN simulated: LGN-2). mcam_saveops.c's
  grp_patch picks the same group.
- **View names** (1224 134, 1226 / 2379 924): `MastercamPlanes::SearchPlanePtr(Matrix33)` @1803fd2a0 walks the plane map from
  `SearchFirstNamedPlanePtr` @1803fc9f0 (PlaneID(1, 2)) with find_if predicate FUN_1803f9ae0 (Ghidra 2026-12-03, mastercam.dll): a
  named plane, not hidden (+0x120), `Matrix33::operator==` @180427ee0 = `IsEqual(m, 0)` @1804296d0: |a - b| < GetTol (min of the
  rows' P3D tol: 2e-7 as P3D::P3D sets it) per element, and the two invalid flags (+200) equal - taken as equal (both matrices valid;
  IsValid's checks not ported). The plane order = the planes manager's rows (ids 1-7, then the part's planes by id: cui_planes.c
  `plane_search_matrix`). `SetToolOrientViewStr`: GetPlanePtrByID(ToolXformID) when not 0.
- **Axis pickers**: `md_page_axis` (value + shown slots) / `md_axis_slot`; the Qt `AxisPicker` paints as DrawItem (4.3 TSV rows).
- **Other records**: MdefView keeps copies of the definition's ASSOC 3 / 8 / 16 / 17 records (`MdvRec`) and the machine's tool
  library paths (+0xab6 / +0xbbb); 1228's tree via `md_page_tree` (QTreeWidget, root selected), the group boxes of 1267 get their
  title from the value. Strings: cui_mdef_str.inc now also has the mccoreres texts (MD_CSTR: 994, 5462 / 5463, 8910-8919).
- Scenes: mdef_pages_router (1228 / 1271 / 1272 / 1226 879 / pickers) and mdef_pages_lathe (1180 / 1219 / 1220 pickers, 1226) re-blessed;
  new mdef_pages_vtl (VTL MULTI TURRET: the VTL remaps); mdef_disc_vtl_pages re-blessed (pickers, 1224 134).
- **Suites** (vs rg_m19 / mdef-ui3's run): wf / srf / chain / solid / op / cad / misc / fileop (205 files) / stockmodel / the 3D
  oracles identical; stockplanes 4 more: prb_regen / prb_edit / prb_edit_cancel / prb_edit_wp - Probing Example 1_MM's group line
  now 'Machine Group 1' instead of 'VICE-2MASTERCAM BRANDED1' (that group and VISE1 are top-level with +0x134 = 0, Mastercam leaves
  them out of the op tree); nothing else in those scenes changes. Re-blessed.
