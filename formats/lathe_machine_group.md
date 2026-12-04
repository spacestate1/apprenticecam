# Lathe machine group: how Mastercam 2017 creates one (decoded 2026-12-02)

Two entry points create a lathe machine group. With one, a part can use the lathe toolpath commands without being opened as a lathe part.

| Entry point | Code path | Dialog |
|---|---|---|
| Ribbon **Machine > Lathe > Default** (layout button 53722) | mastercam.dll `FUN_18026b210` (lathe branch) | none |
| Toolpaths manager **Groups > New Machine group > Lathe** | opman `COpMgrTree::OnRclick` case 0xe23 | Machine Group Properties |

The decomp is in two places:
- in the main checkout: `decomp/opman_*.c` and `decomp/mccore_grpsettings.c`;
- in this branch's dumps, `decomp/lathe_mgroup/` (gitignored):
  - `core_grpadd.c` and `core_initgroup2.c` (mccore);
  - `mdef_replace.c` and `mdef_mgdata.c` (mcmachinedef);
  - `mc_machmenu*.c` (mastercam.dll).

## 1. Ribbon: Machine > Lathe > item

`FUN_18026b210` (mc_machmenu3.c; called from `MTCommand` @1802731b0):

1. `FUN_180271830` maps the clicked item to a path. Item 0 "Default" is `CSystemProductFile::FullPath(&dfltMachDefFile, 1)`. The last item runs `RunMDMenuManager`. Any other item comes from the registry list.
   - `FUN_180270ab0` builds the popup:
     - "Default" (string 0x88);
     - the registry list items;
     - a separator;
     - "Manage list" (string 0xfda).
     - The item ids are 0xbf00 + n.
   - An invalid file shows warning 0xc5f and falls back to the default (`FUN_180271ba0`).
2. `CSystemProductFile::SetValue(&machDefFile, path, 1, 1)`, which sets config 25001 for the session.
3. `FUN_180260fb0(0x20)` sets the product enable bits and switches the ribbon to the lathe context. The bits are:

   | Bit | Product |
   |---|---|
   | 8 | mill |
   | 0x20 | lathe |
   | 0x10 | wire |
   | 0x40 | router |
   | 0x100 | mill-turn |

   `SetProdEnableBitsFromMachineType` is @180258560.
4. "Default" sets `m_ReplacePostOpt = 0`.
5. `FUN_18026d430(1)` ("UpdateToolpathGroup", MainFrm.cpp) runs these steps:
   1. `OMcreateGroup(NULL, 1, 0, 0, 1)`: `CreateGroup` with `param_4 = 0`. This creates the machine group, **with no dialog**.
   2. `OMsetPostText`, `SetAbandonedToolsToMachineGroup`, then `CCNCMachine::SetWCSToLatheDefault(VTL)`.
   3. `OMcreateGroup(NULL, 1, mgid, 0, 1)`: creates the child toolpath group.
   4. `ProjectFileMgr::UpdateGroup` and the MCIOF defaults.
6. `FUN_18026bb20` rebuilds the menus. Then `InvalidateRect` and `UpdatePlanesMgrBar`.

The ribbon **always creates a new machine group**. If the part already has one, the result is a second machine group.

## 2. Toolpaths manager: Groups > New Machine group > Lathe

`COpMgrTree::OnRclick` case 0xe23 (decomp/opman_onrclick.c l.1597-1627; disassembly 0x180363a3c-0x180363aed):

1. VTL is set from `OMgetActiveMachine`, and `m_TryToReplacePost = 1`.
2. `CreateGroup(this, 1, 0, 0, NULL, 1)` is called with `param_3 = 0`, so `EditGroup` opens **Machine Group Properties**.
3. If the id is above 0, `CreateGroup@180395600(this, NULL, 1, id, 0, 1)` makes the child toolpath group, with no dialog.

The `SetAbandonedTools`, `SetWCSToLatheDefault` and `ProjectFileMgr` branch after it runs only when the id is 0 or less, that is, when creation failed.

## 3. CreateGroup @1803949e0 (opman_handlers_d1.c l.2111)

1. `CreateGroupName` @180395a70 picks the name. `param_2 = 0` is a machine group (string 3963 "Machine Group 1"); 1 is a toolpath group (3283 "Toolpath Group 1").
   - It first applies `COpMgrTree::InitFileName` @18035e560 with the naming rules:

     | Config keys | Rule |
     |---|---|
     | 22000 / 22006 | prompt |
     | 22001 / 22007 | mode: 0 file name, 1 machine comment, 2 string |
     | 22002 / 22008 | string |
     | 22003 / 22009 | delimiter |
     | 22004 / 22010 | increment start |
     | 22005 / 22011 | increment value |

   - Then it uses the first unused name.
   - With the user's config ("Machine Group", "(((-)))", 1, 1), the names are **"Machine Group-1"** and **"Toolpath Group-1"**.
   - The fallback is "%s %d" from the string. The parts saved with that fallback show "Machine Group 1".
2. `CheckGroupName`.
3. `list_grp_add_empty(name, parent, 1, 1, type, 0, &ok)`, which calls `InitGroup` (§4).
4. For a machine group only:
   1. `KillGrBoundaries` and `LATHEPROJECTCLASS::UnDefineComponents` (mclathe @180111c20: UnDefinePart, Chuck, Tailstock and SteadyRest on the lathe project object).
   2. `ReplaceTpGroupMachineDef(&grp, NULL, 0, 1, this, 0, 1)` (§5), or `VerifyAndReplace…`.
   3. `CreateNewMachine` @180352d80.
   4. `SetGroupViews`.
5. `AddGroup`, then `MoveInsertItem` moves the insert arrow into the new group. Then `+0x132 = 1`.
6. The tree's Properties row reads "Properties" (opmanres 3825) + " - " + `CCNCMachine::Comment` (`AppendGroupMachineDescription` @180394980).
7. `EditGroup(id, gtype 6 ? 2 : 0)` runs when `param_3 = 0`.
8. The overload @180395600, for a new root lathe or mill-turn group:
   - `SetGviewFromMachine(+0x7da)`;
   - the active plane is written into +0x7d8;
   - `OMsetGroupToolbars`.

**Undo:** neither CreateGroup nor InitGroup calls any undo function, so creating a group cannot be undone.

## 4. The group record: InitGroup @1803718e0 (core_grpadd.c)

The record is the 0x1ae0-byte `op_group`. The steps, in order:

1. `memset(0, 0x1ae0)`, then `+0x19e8 = type` (0 mill, 1 lathe, 2 wire, 5 router, 6 mill-turn).
2. **With a parent** (a toolpath group): copy the parent machine group's bytes 0x148..0x1a67 (l.206-247), then go to step 6.
3. `SetMachineDefName` (FUN_180374240):
   - `+0x355 = FullPath(machDefFile, type)`, which is config 25001 for a lathe;
   - the fallbacks are dfltMachDefFile and the hidden default;
   - `+0x1170 = 0`.
4. **The defaults file**:
   - It is the machine's `OpDfltsFile(units, 0)` (mcmachinedef @180077340: the control's GetDefaultInchFile / GetDefaultMetricFile).
   - Otherwise it is `FullPath(opDflts, type)`: config 2353 "Lathe Defaults Library".
   - `TpGrpList::GetExternalGroups(path, 1)` (@1808fd620) reads the file's groups, writes the path into each group's +0x148, and keeps the groups with +0x134 == 1.
   - The first group in file order is copied over bytes 0x148..0x1a67 and 0x19f0..0x1ab7. In LATHE_INCH this is id 11, "Lathe Inch Operation Defaults".
5. **Material** (+0x11d0):
   - If the part has no material of that name, `import_matl_ent` reads it from the machine's material library.
   - If that fails and +0x119c == 1, the result is +0x119c = 0 and the material "NONE".
6. `SetGroupViews(…, -1)`. Then +0x8a8..+0x90f = +0x840.. (the stock view).
7. Identity and flags:
   - name at +4;
   - id = `OpenID` (the lowest unused id from 1);
   - `+0x10c = parent`;
   - `+0x130 = param_4`, `+0x132 = 1`, `+0x134 = param_5`;
   - `+0x120 = main_attrib`;
   - `+0x136 = default_to_groups_color ? default_groups_color : main_color`;
   - `+0x138 = main_level`;
   - `+0x13c = !default_to_groups_color`;
   - `+0x140 = -1`, `+0x1ab9 = 0`.
8. `InitGroupTpName`: `+0x45a = NCIPrefix(group)`. Then `CheckGroupPaths`.
9. With no parent: `+0x978 = 0` (the CCNCMachine pointer), `+0x1170 = 0`, `+0x250 = ""`.
10. Coordinate display: 2 for a lathe, or the machine's CoordDisp. Then `SetGroupViews` again.
11. `+0x16ac..+0x16e2 = 0`: the six component boundary ids and flags.
12. If the group is not mill-turn: `memset(+0x18a0, 0, 0x100)`.
13. Only if no defaults group was found: the hard-coded block (l.528-755):

    | Offset | Value |
    |---|---|
    | +0x1178 | 0 |
    | +0x119c | 0 |
    | +0x11b8 | 1 |
    | +0x11d0 | "NONE" |
    | stock setup | 0 |
    | +0x1698 / +0x16a0 | 0.05 / 0.01 inch (1.25 / 0.25 mm) |
    | +0x16e8..+0x1880 | the lathe stock, chuck and tailstock defaults (inch / mm pairs) |

`TpGrpList::WriteFileGroups` (@180901d40, mccore_grpsettings.c l.1666) writes the record as it is in memory. For root groups it first runs `PathToToken` on +0x355 and +0x55f. Every write also stores the file position at +0x140.

### Measured: Mastercam 2017's own new lathe groups

The 2017 Lathe Professional Courseware has parts made with a new lathe group (the default-name fallback "Machine Group 1"): CHAMFER.mcam, CREATE_ARC.mcam, TRIM.mcam and ANALYZE CHAIN.mcam. The Mill and Router courseware TRIM.mcam is another. These records show:

| Field | Value |
|---|---|
| +0x355 | `%MCAMDIR%CNC_Machines\LATHE DEFAULT.mcam-lmd`, followed by the rest of the expanded path after the NUL (PathToToken shortens it in place) |
| +0x45a | `Machine_Group_1` |
| +0x148 | `""` |
| six group_views (+0x708 .. +0x910) | plane 1 / view 1, identity matrix |
| +0x116c, +0x11a5, +0x11b0 | equal to the library group's (so the library group *was* copied) |
| +0x1698..+0x189f, +0x11b8 = 1, "NONE" | the step-13 hard-coded values, with the library's "STEEL inch - 1030 - 200 BHN" tail left after the "NONE" NUL |
| +0x1150 | -1 (machine group), -2 (toolpath group). This field is not written by any decoded step. |

The step that resets the lathe block after the copy is NOT DECODED. It might be `UnDefineComponents`, `CreateNewMachine` or the Properties sheet. See open question LMG-2.

Four of these parts have **no toolpath group**. ANALYZE CHAIN has one. Both decoded entry points make one.

## 5. ReplaceTpGroupMachineDef @1800f8bd0 (mcmachinedef, mdef_replace.c)

1. The path is `machDefFile FullPath(type)` (config 25001). `GroupMachineFromMDFile` @1800f6340 loads it.
   - The old machine's chuck UParams +0x58 is kept within limits.
   - For a hidden default (`GroupMachineIsHiddenDefault` @1800f6870), the library paths come from the dflt* system files.
2. `CCNCMachine::CreateComponentsFromMGData` @180053890 creates the lathe chuck, stock and tailstock components only when they are defined or the group's component ids are set (`CreateLatheChuckJawsFromMGData` @180053c90, `CreateLatheStockFromMGData` @180053f40). A new group has neither, so **no stock, chuck or tailstock** is created.
3. `CCNCMachine::SaveToDb(1)` @18005b2c0 writes the machine to the part:

   | Records | Content |
   |---|---|
   | DataStreams | |
   | ASSOC 12 | components |
   | MdComponents | |
   | ASSOC 13 | component groups |
   | ASSOC 26 | axis combinations |
   | | reference positions, machining modes |
   | ASSOC 23 / 24 | control, from the machine's control file |
   | ASSOC 22 | machine params |
   | ASSOC 15 | entity index lists |

   - Measured in CHAMFER.mcam: A12×17, A13×7, A15×9, A21×7, A22, A23×2, A24×24, A26×4, A33, A36, A38×2, A7.
   - `LATHE DEFAULT.MCAM-LMD` itself has A12×19, A13×8, A15×25, A21×8, A22, A26×12, A29×2, A33, A36, A38×2, A7. So SaveToDb is not a copy of the .mcam-lmd.
4. Then:
   - `+0x355 = path`;
   - `+0x1170 = Machine_ent_idn`;
   - `OMrefreshGroup`;
   - `SetWCSToLatheDefault(VTL)` @18007a440, which calls `DefaultLatheWCS` / `SetDefaultCplane`. This changes the active planes, may add planes, and writes the group's +0x8a8 view;
   - `UpdateAxisCombinations`;
   - `AutoLoadTools` @180072190, which calls `LoadToolsUsedInOps` (no tools for a new group).

## 6. Tools, abandoned tools

`SetAbandonedToolsToMachineGroup` @180257f10 (opman_helpers.c l.142) reassigns abandoned tools only for machine Type 1 (mill), Type 3 (router) or control type 4. A new lathe group therefore has **no tools**. The lathe sheets list the part's LTL_ID tools. "Show library tools" is NOT PORTED (decision L-10). As a result, a Face on a new lathe group opens with an empty tool list and is refused at OK. Making a lathe op on a new part needs a tool source.

## 7. A second machine group

The ribbon (§1) always adds a machine group, and the manager menu does too. A part that already has a machine group gets a second one, and the insert arrow moves into it. The tree then shows two machine groups. Ported 2026-12-03 (branch mgroup-second, LMG-7 changed): formats/machine_group.md 6.

## 8. The port (2026-12-02, branch lathe-mgroup)

| Piece | Where | What |
|---|---|---|
| base image | `viewer/mcam_saveops.c` new_base(lathe = 1) | The lathe defaults library (config 2353) is the base, as the mill new part takes config 2303 (formats/mcam_write.md 9). It drops geometry, ops, TP refs, tools, NCI and holders as the mill base does, plus LTL_ID 8 and LBDRY_ID 10, and empties the TlMgr. The group block is replaced by two records built by `lmg_record`, which follows §4 step by step and cites each step. |
| group records | `lmg_record` | Machine group: id 1, "Machine Group-1", bytes 0x148.. from the library group (step 4), +0x148 "", +0x355 = "%MCAMDIR%" + config 25001, measured views, +0x45a = the name with blanks → '_', +0x1170 = the library's machine record, components and the mill-turn block zeroed. Toolpath group: id 2, "Toolpath Group-1", parent 1, bytes 0x148..0x1a67 from the machine group (step 2). |
| into F | `core_ui/cui_grpprops.c` lmg_create | The base is written to TMPDIR and read with mcam_load. `mcam_take_mgroup` (mcam_load.c) moves its group, stock, machine and control state into F. `F.new_mgroup = 2` (1 + the type; it was `new_lathe` until the mill port, formats/machine_group.md), so the save uses the lathe base. |
| ribbon | `viewer-qt/src/mainwindow.cpp` | "Lathe" calls lmg_create(0), then the lathe context. |
| manager menu | `core_ui/cui_ops.c` CM_MGRP_LATHE | Groups > New Machine group > Lathe calls lmg_create(1), which then opens the Machine Group Properties sheet on Files (EditGroup(id, 0)). For lathe and mill-turn groups the sheet leaves out the lathe Stock Setup tab (`cui_stock.c` st_stock_page_shown, Qt stockdlg.cpp; LMG-6 (b)). |
| tree | `cui_grpprops.c` grp_props_label | "Properties - " + the active machine's comment (every part; a new part: the defaults library's machine), was "Properties - Mill Default" for all. |
| project | `gp_write_project` / `gp_read_project_line` | A `MGROUP LATHE` line, replayed before the ops. |
| refusals | lmg_create | (until 2026-12-03) A part with a group record, a path or ops got a message: a second machine group was NOT PORTED. Now it gets another group (machine_group.md 6); only an opened part without a group record is refused. |

Deviations, all answered by the user on 2026-12-02 (formats/user_decisions.md): LMG-1 to LMG-5 and LMG-7 kept as listed, LMG-6 changed to (b):

| Id | Deviation |
|---|---|
| LMG-1 | The machine and control records come from the library; SaveToDb of the .mcam-lmd and its control is not ported. |
| LMG-2 | The lathe block (+0x1698..) and the tool settings come from the library, not the measured hard-coded values. |
| LMG-3 | +0x148 is "". |
| LMG-4 | The colour is 12 and +0x13c is 0. |
| LMG-5 | The NCIPrefix rule. |
| LMG-6 | The menu opens the Properties sheet without the lathe Stock Setup tab, which is not ported. |

Files page check (fixed 2026-12-02): the sheet said "Invalid file name \OPS\LATHE_MM.mcam-defaults" when it opened and on OK.
mcam_load read the control's page-2 strings 0xe bytes late in 2017 files. CControlInterface::GetControlFiles (mccontrol @180049ec0,
`~/mastercam-re/work/mp/prm/mccontrol_all.c` l.49627) returns the page's ent +0x80 as file_ctrl. CCNCMachine::OpDfltsFile (@180077340)
reads file_ctrl +0x61e (inch) / +0x722 (metric). In 2017 / 2018 files (header +0x6a 0x13 / 0x14) the strings sit at ent +0x80. In X9 files
(0x12) they sit at +0x8e, which is where the loader read every version. Measured over 1691 page-2 records: every 2017 / 2018 OpDfltsFile at
+0x80 + 0x61e is a %MCAMDIR% path, a drive path or empty. lib_host's "mill\" retry was ours and only covered the misread, so it is removed.

Also NOT PORTED:
- SetWCSToLatheDefault and SetGroupViews' plane additions;
- the material import;
- a toolpath group's expanded +0x355 path. Mastercam writes the child's untokenized path; ours writes the token.

### Byte compare: the saved machine group record against CHAMFER.mcam's group 1

The record compared is from scene lmg_save_reopen: a metric new part saved as .mcam. It differs from CHAMFER.mcam's group 1 only in these ranges:

| Offset | Why it differs |
|---|---|
| +0x11, +0x467 | the name and NCI prefix: "-" (the user's naming rules) against " " / "_" (the courseware author's). |
| +0x138 | the main level, 1 against 2 (a session value). |
| +0x140 | -1 against the file position. WriteFileGroups stores the position; this save copies -1. |
| +0x36c.. | the machine definition name. Ours is config 25001 metric "Lathe Default mm"; CHAMFER has "LATHE DEFAULT" plus the PathToToken tail after the NUL. |
| +0x560..+0x663 | the user's LATHE_MM library has a 0xfe fill after the +0x55f NUL; the courseware author's has zeros. |
| +0x978, +0x1a04 | runtime pointers and garbage. They vary between Mastercam's own parts too (CREATE_ARC, ANALYZE CHAIN). |
| +0x1150 | 0 (the library's) against -1. The source is not decoded. |
| +0x116c, +0x11b0, +0x11d5 | metric library against inch library: machine ids, feeds, the material-name tail. |
| +0x1228 / +0x1260 / +0x1270 / +0x1376, +0x1698..+0x1898 | LMG-2: the library group's values against InitGroup's hard-coded block. |

Every other byte of the 0x1ae0 is equal.
