# Machine groups: mill, the first toolpath, router (decoded 2026-12-02)

The lathe machine group is in `formats/lathe_machine_group.md`. It decodes the path every type shares: the ribbon handler
`FUN_18026b210`, `FUN_18026d430` "UpdateToolpathGroup", `COpMgrTree::CreateGroup` @1803949e0 / @180395600, `InitGroup` @1803718e0,
`ReplaceTpGroupMachineDef` @1800f8bd0 and `SetAbandonedToolsToMachineGroup` @180257f10. This file covers what differs for a mill
group, what Mastercam does when the first toolpath is made on a part without a machine group, and the router group.

Decompiles made for this file (gitignored, branch mill-mgroup `decomp/mill_mgroup/`):

| File | Functions |
|---|---|
| `mc_newgrp.c` | mastercam.dll `OMgetActiveGroup` @180322e40, `OMcreateGroup` @180322c30, `FUN_1802a0040` (File > New, `OnNewDocument`), `FUN_1802a07c0` (after File > Open) |
| `mc_startprod.c` | `CMastercamApp::LoadStartupProduct` @18028fb60, `COpMgrTree::InitEmptyTree` @18037b960, `FUN_180264760` |
| `mc_grptoolbars.c` | `SetProdEnableBitsFromMachineType` @180258560, `FUN_180260fb0`, `OMsetGroupToolbars` @1803253f0 |
| `mc_omcreate.c` | `FUN_180319970` (`OMcreateGroup` → `COpMgrTree::CreateGroup` @180395600), `FUN_180321110` |
| `core_cfg16017.c` | mccore `FUN_1801d7920`: config 16017 → `StartupProduct` |
| `callers1.txt` | callers of `toolpath_init`, `OMcreateGroup`, `OMgetActiveGroup`, `product_number`, `RetrieveActiveGroup` in mastercam.dll |

The main checkout's dumps are cited by file and line: `decomp/opman_onrclick.c`, `decomp/opman_handlers_d1.c`,
`decomp/opman_tree_all.c`, `decomp/opman_helpers.c`, `decomp/mccore_ops.c`, `decomp/mccore_activegroup.c`,
`decomp/xformop/xform_assoc.c`, `decomp/align/core_oplist.c`.

## 1. Mill: Machine > Mill > Default and Groups > New Machine group > Mill

**Ribbon.** `FUN_18026b210` (lathe_mgroup `mc_machmenu3.c`) has one branch per type. They are the same code with different constants:

| Type | Branch | machDefFile | Product bits | UpdateToolpathGroup | Menus rebuilt |
|---|---|---|---|---|---|
| mill | items 0 .. n0-1 | `SetValue(path, 0, 1)` (config 25000) | `FUN_180260fb0(8)` | `FUN_18026d430(0)` | no |
| lathe | next n1 items | `SetValue(path, 1, 1)` (config 25001) | `FUN_180260fb0(0x20)` | `FUN_18026d430(1)` | `FUN_18026bb20` |
| wire | next n2 items | `SetValue(path, 2, 1)` (config 25003) | `FUN_180260fb0(0x10)` | `FUN_18026d430(2)` | no |
| router | next n3 items | `SetValue(path, 5, 1)` (config 25002) | `FUN_180260fb0(0x40)` | `FUN_18026d430(5)` | no |
| mill-turn | next n4 items | | | `FUN_18026b7c0` | |
| (last) Design | | | `FUN_180260fb0(4)` | | |

Item 0 of each branch, "Default", also sets `m_ReplacePostOpt = 0`.

`FUN_18026d430(type)` is type-agnostic (lathe_mgroup `mc_machmenu4.c` l.331-400). For a mill group it runs:
1. `OMcreateGroup(NULL, 0, 0, 0, 1)`: the machine group, no dialog.
2. `OMsetPostText`.
3. `SetAbandonedToolsToMachineGroup`.
4. `SetWCSToLatheDefault(VTL)`: called for every type. What it does to a mill machine (`DefaultLatheWCS` of a mill machine definition) is NOT DECODED.
5. `OMcreateGroup(NULL, 0, mgid, 0, 1)`: the toolpath group.
6. `ProjectFileMgr::UpdateGroup`.

**Toolpaths manager.** The New Machine group items are opmanres menu ids 3618 / 3619 / 3620 / 3621 (formats/opmanager_menu.md),
handled in `COpMgrTree::OnRclick` (decomp/opman_onrclick.c l.1576-1653):

| Case | Item | Type | What it does |
|---|---|---|---|
| 0xe22 | Mill | 0 | `m_TryToReplacePost = 1`, `CreateGroup(this, 0, 0, 0, NULL, 1)` (the sheet opens: EditGroup(id, 0)), then `CreateGroup(this, NULL, 0, id, 0, 1)` (the toolpath group). No VTL, no `SetWCSToLatheDefault`. |
| 0xe23 | Lathe | 1 | the same, plus VTL and `SetWCSToLatheDefault` (lathe_machine_group.md 2) |
| 0xe24 | Router | 5 | as 0xe22 with type 5 |
| 0xe25 | Wire | 2 | as 0xe22 with type 2 |

`SetAbandonedToolsToMachineGroup` runs only when creation failed (id < 1), in every case.

**CreateGroup / InitGroup for a mill group.** These steps depend on the type (decomp/opman_handlers_d1.c l.2111-2683; lathe_mgroup `core_grpadd.c`):
- `InitGroup` sets +0x19e8 = 0.
- `SetMachineDefName` takes `FullPath(machDefFile, 0)`: config 25000 "Mill Machine Definition" (`Mill Default.mcam-mmd` / `Mill Default mm.mcam-mmd`).
- The defaults file is the machine's `OpDfltsFile` or `FullPath(opDflts, 0)`: config 2303 "Mill Defaults Library".
- Coordinate display is the machine's `CoordDisp` (2 is only for lathe).
- Not mill-turn: `memset(+0x18a0, 0, 0x100)`.
- `CreateGroup` @1803949e0 calls `LATHEPROJECTCLASS::UnDefineComponents` for every type.
- `CreateGroup` @180395600 calls `SetGviewFromMachine` only for type 1 / 6. A mill group gets `OMsetGroupToolbars` only (@1803253f0: a workspace change when the machine's `UseTbState` is set).

**Abandoned tools.** `SetAbandonedToolsToMachineGroup` (decomp/opman_helpers.c l.142-330) does this for each tool assembly of the internal tool system:
1. `Cnc::Tool::CheckToolsMachineGroup(tp_tool)`.
2. If the tool's machine group (op_tool_info +0x274) is < 1 and the new group's machine is `CCNCMachine::Type` 1 or 3, or control type 4, the assembly is cloned, `SetMachineGroup(new group)` runs, and the clone replaces the original.

A mill group therefore takes the part's tools that have no machine group. A lathe group does not.

**The sheet.** For a mill group, the Machine Group Properties sheet built by `CGroupPg0`'s constructor (FUN_1801df8d0) includes the mill Stock Setup page `CGroupPg3` (1590). That page is ported.

## 2. The first toolpath on a part without a machine group

**File > New** is `FUN_1802a0040` (`OnNewDocument`, `mc_newgrp.c`):
1. `init_db`.
2. `CMastercamApp::LoadStartupProduct` (@18028fb60) reads the `StartupProduct` global. mccore `FUN_1801d7920` loads it from config 16017 "Startup product" (`core_cfg16017.c`). The values:

   | 16017 | Product bits |
   |---|---|
   | 0 | 8 mill |
   | 1 | 0x20 lathe |
   | 2 | 0x10 wire |
   | 5 | 0x40 router |
   | 6 | 0x100 mill-turn |
   | 3 | 0 Design |

3. If the bits are 0 or mill-turn, the bits become 4 and the type becomes 3 (no machine). Otherwise the type comes from `ProdEnableBitsToProductType`.
4. `FUN_180260fb0(bits)` sets the ribbon context.
5. If the type is not 3: `OMcreateGroup(NULL, type, 0, 0, 1)` and `OMcreateGroup(NULL, type, id, 0, 1)` make the machine group and toolpath group at once, with no dialog, plus `ProjectFileMgr::UpdateGroup`.

**The user's config has 16017 = 3** (`mcamx.config` l.586). In Mastercam:
- File > New gives a part with **no machine group** in the Design context, which has no Toolpaths tab.
- The Toolpaths manager's right-click shows **no menu**. `COpMgrTree::OnRclick` (decomp/opman_onrclick.c l.737-741) returns before `TrackPopupMenu` when `(GetProdEnableBits() & 6) != 0` and no group was clicked.
- `InitOperation` (decomp/mccore_ops.c l.201-202) returns at once when `(GetProdEnableBits() & 6) != 0`.

So with this config, Mastercam cannot make a toolpath on a new part until Machine > Mill / Lathe / Router has made a machine group.

**When a product is active and the group list is empty**, the toolpath code creates the group itself:
- The 16017 = mill case cannot reach this state at File > New, because `OnNewDocument` has already made the group. It is reached, for example, after the groups are deleted.
- `InitOperation` (mccore @180046660, decomp/mccore_ops.c l.224) first calls `TpGrpList::SetDefaultOperationGroup(0)` (@180901440, decomp/xformop/xform_assoc.c l.15759).
- That calls `OMgetActiveGroup(1)` (@180322e40). If the group list is empty, it runs `OMcreateGroup(NULL, product_number(), 0, 0, 0)` (the machine group, no dialog, no message), then `OMcreateGroup(NULL, type, id, 0, 1)` (its toolpath group).
- If the insert arrow is in a machine group (op_group +0x10c == 0), it then creates a toolpath group under it.
- `product_number()` (mccore @1808c4d20) maps the bits to a type: 0x20 → 1, 0x10 → 2, 0x40 → 5, 4 → 3, 2 → 4, 0x100 → 6, otherwise 0 (mill).
- `TpGrpList::RetrieveActiveGroupIndex(true)` (@1808ff710, decomp/mccore_activegroup.c) has the same fallback. `TpPartOpList::AddListAndInit` uses it when an op's group id is bad (decomp/align/core_oplist.c l.2528-2541).
- The last argument of `OMcreateGroup` is `CreateGroup`'s "parent from the insert arrow" flag (decomp/opman_handlers_d1.c l.2299). It does not change a machine group's record. `OMcreateGroup` is `COpMgrTree::CreateGroup` @180395600 (`mc_omcreate.c`), the same function the ribbon uses.

**The Toolpaths manager's Mill toolpaths menu** goes through `COpMgrTree::CreateNewOperation` (decomp/opman_tree_all.c l.11488-11515). It runs `DeleteBufferedOperations(3)` and then `ForceArrowIntoToolpathGroup` (@18035da30, l.17532):
- With the arrow outside any group (+0x37b4 == 0) and the tree flag `this[0x7428]` set, it calls `CreateGroup(this, NULL, product_number(), 0, 0, 1)` and posts opmanres 160, "Toolpath operations cannot reside in a Machine Group. A Toolpath Group has been created for you.", followed by the group name.
- With the arrow in a machine group, it creates a toolpath group under it and posts the same message.
- `CreateGroup` @180395600 maps types 3 / 4 (Design) to the type of the part's first operation, or to 0 (mill) (l.2741-2810).
- The meaning of `this[0x7428]` is NOT DECODED.

`COpMgrTree::InitEmptyTree` (@18037b960) makes a machine group of `product_number()` when the tree and the group list are both empty. Its callers are NOT DECODED.

## 3. Router

The router group uses the same code as the mill group, with type 5:
- the ribbon branch is `SetValue(path, 5, 1)` (config 25002 "Router Machine Definition", `Router Default.mcam-rmd` / `Router Default mm.mcam-rmd`), `FUN_180260fb0(0x40)` and `FUN_18026d430(5)`;
- the manager case is OnRclick 0xe24;
- InitGroup's defaults file is `FullPath(opDflts, 5)`: config 2403 "Router Defaults Library" (`router\OPS\Router_Inch.mcam-defaults` / `Router_MM.mcam-defaults`, both on the user's disk).

**Ported 2026-12-02 (branch router-mgroup): formats/router_machine_group.md.** A router group's operations take their defaults
from the group control's defaults file (`default_ops_get`, decomp/mccore_grpsettings.c l.4255+), which for a new group is config
2403. Mill groups keep config 2303.

## 4. The port (branch mill-mgroup)

| Piece | Where | What |
|---|---|---|
| base | `viewer/mcam_saveops.c` new_base(mg) | `mg` = 1 + the group type (0 = the library as it is, File > New's base unchanged). For a mill group it uses config 2303's library (`mcam_defaults_library`, the one File > New already uses). Its group block (today 10 groups: Machine Group-1, 2D Toolpaths, Wireframe Toolpaths and so on) is replaced by the machine group and its toolpath group, built by `lmg_record(type 0)` as InitGroup builds them. `mg_mdef` is "%MCAMDIR%" + config 25000. |
| into F | `core_ui/cui_grpprops.c` mg_create(type, menu) | The lathe code (`lmg_create` is now `mg_create(1, ·)`), generalised: the base is written to TMPDIR, read with mcam_load and transplanted by `mcam_take_mgroup`. `F.new_mgroup = 1 + type` (`mcam_load.h`, which replaces `new_lathe`). |
| ribbon | `viewer-qt/src/mainwindow.cpp` | "Mill" sets the Mill product, then calls `mg_create(0, 0)`. "Router" sets the Router product and calls `mg_create(5, 0)` (formats/router_machine_group.md). "Wire" sets its product (no group: NOT PORTED). "Design" (MTDesign, FUN_180260fb0(4)) sets the Design product. "Mill-Turn" (FUN_18026b7c0, NOT DECODED) switches the context only. |
| manager | `core_ui/cui_ops.c` CM_MGRP_MILL | Groups > New Machine group > Mill (0xe22) calls `mg_create(0, 1)`, which then opens the sheet on Files. The mill sheet shows its Stock Setup tab. |
| startup product | `cui_grpprops.c` mg_startup_machine / mg_new_part / prod_design / mg_product_after_open; `core_bridge.c` qc_new; `mainwindow.cpp` (session start, newPart) | §5 (user decision MMG-1 (a)). |
| first toolpath | `cui_grpprops.c` mg_first_op, called in `cui_ops.c` open_params | `SetDefaultOperationGroup` → `OMgetActiveGroup(1)`. It runs on a part with no group record and no operations (an empty group list) while the product is Mill. It makes the mill group silently, before the new op's defaults are read. It does not run when Stock Setup or the group sheet has already edited the library group (MMG-3). With the user's config 16017 = 3 it is not reached: File > New starts in Design, where no toolpath starts, and Machine > Mill makes the group itself. It is reached only when 16017 is a value LoadStartupProduct does not map (or is missing) - NOT DECODED, the Mill product without a group. |
| project | `gp_write_project` / `gp_read_project_line` | `MGROUP MILL` (as `MGROUP LATHE`). |
| refusals | mg_create | Until 2026-12-03 one message for every type: "A second machine group is not made here ... NOT PORTED" (LMG-7). LMG-7 changed: the group is added (§6). |

Abandoned tools: in memory, this program's part tools have no machine group. A tool is written with its op's machine group (mcam_saveops.c, op_tool_info +0x274 = op +0x5bc), and on a part with the new group that is the new group's id. This is the end state `SetAbandonedToolsToMachineGroup` gives a mill group.

Not ported:
- `ForceArrowIntoToolpathGroup`'s message 160 on the manager-menu route. Its `this[0x7428]` gate is NOT DECODED.
- `SetWCSToLatheDefault` on the ribbon's mill path. It is NOT DECODED for a mill machine.
- Wire and mill-turn groups.
- File > New with 16017 = 2 (a wire group) and an opened part without a machine group: Machine > Mill sets the product but makes no group (writing a group block into an opened part is NOT PORTED; message).
- A new Design part's save: Mastercam's groupless parts (179 of 793 sample parts, e.g. 2017 Multiaxis METRIC TUTORIAL 1) have no group block and none of the machine / control / tool records (ASSOC subs 12, 13, 15, 21-24, 26); this program still saves the defaults library's records and 10 groups for a new part without a machine group, as before. NOT PORTED.

The user's lathe decisions apply to mill unchanged:
- LMG-1: the machine and control records are the library's (group +0x1170 = the library's machine record 37).
- LMG-2: the library group's values.
- LMG-3: +0x148 is "".
- LMG-4: colour 12, +0x13c 0.
- LMG-5: the NCIPrefix rule, "Machine_Group-1".
- LMG-7: the refusal (changed 2026-12-03: §6).

Measured, for LMG-4: Mastercam's own new mill groups named with the hyphen rule ("Machine Group-1", 2017 Mill Advanced / Multiaxis training parts) carry +0x13c = 1 and the main colour (10, 138, ...). The groups named "Machine Group 1" carry 12 / 0.

### Byte compare: the saved mill machine group against Mastercam's

This compares group 1 of a new metric part (scene mmg_save_bytes; the stockplanes golden mmg_save_bytes.mmg_bytes.mcam) with group 1 of 2017 Handbook Volume 1 `MULTI HEIGHT ISLANDS.mcam` (a "Machine Group 1" mill group, inch). They differ only in these ranges:

| Offset | Why it differs |
|---|---|
| +0x11, +0x467 | "-" against " " / "_" in the name and NCI prefix (the user's naming rules). |
| +0x120..+0x127 | main_attrib's width: 1.0 against 0.1 (a session value). |
| +0x138 | the main level (a session value). |
| +0x140 | the file position. WriteFileGroups stores it; this save copies -1. |
| +0x36c.. | "Mill Default mm" (config 25000 metric) against "MILL DEFAULT". |
| +0x560..+0x663 | the 0xfe fill of the user's metric library. |
| +0x7d8.., +0x910 | the author's active planes when the group was made (plane 7). The new part's planes are Top. |
| +0x976..+0x97c | the CCNCMachine pointer (runtime). |
| +0x116c..+0x11e4 | metric library against inch: machine record id, feeds, material "ALUMINUM mm - 2024" against "NONE". |
| +0x1228, +0x1260, +0x1272..+0x1296, +0x1380..+0x15c0, +0x1698..+0x19e1 | the library group's values against InitGroup's hard-coded block. This is LMG-2, as for the lathe. +0x1380..+0x15c0 holds the metric library's stock boundary corners; Mastercam's has zeros. |

Every other byte of the 0x1ae0 is equal.

Before this port, a new mill part saved the library's whole group tree. That was 10 groups, with the ops in "2D Toolpaths" (id 3) and +0x355 paths from Mastercam X3. It now saves Mastercam's two groups, with the ops in "Toolpath Group-1" (id 2).

Scenes (stockplanes):
- mmg_ribbon, mmg_menu (the sheet with Stock Setup), mmg_first_contour, mmg_project, mmg_mixed (the LMG-7 refusals).
- mmg_save_reopen: the first Contour, then save and reopen. The part is saved under PARTS/ and is not byte-compared, because its
  binary NCI holds the save time (nci_write.c bnci_wr_eos _time32), which mcam_norm.py does not zero.
- mmg_save_bytes: the group block, byte-compared.

## 5. Startup product: config 16017 (user decision MMG-1 (a), 2026-12-02)

File > New (and the session start, which runs OnNewDocument) follows config 16017 "Startup product", as FUN_1802a0040 does (§2):

| 16017 | Product here | Machine group at File > New |
|---|---|---|
| 0 | Mill | mill group + Toolpath Group-1 (`mg_create(0, 0)`, the OMcreateGroup pair) |
| 1 | Lathe | lathe group + Toolpath Group-1 (`mg_create(1, 0)`) |
| 2 | Wire | none: the wire group is NOT PORTED |
| 5 | Router | router group + Toolpath Group-1 (`mg_create(5, 0)`, formats/router_machine_group.md) |
| 3, 6 | Design (bits 0 / 0x100 -> 4) | none |
| other / missing | Mill (LoadStartupProduct leaves the caller's bits: NOT DECODED) | none (first toolpath: §2) |

The user's value is 3 (both mcamx.config and mcamxm.config, l.586). The Design product does what Mastercam's does:
- The ribbon shows no context tabs. FUN_180260fb0 maps bits 4 to ribbon context 3, and the ribbon resource (viewer/ui/layout.txt) has
  context tabs only for Lathe, Mill, Mill-Turn, Wire and Router. So there is no Toolpaths tab.
- No toolpath starts (gallery_pick refuses; the script steps print "(no toolpath X: the Design product)"). InitOperation returns at once
  when `(GetProdEnableBits() & 6) != 0` (decomp/mccore_ops.c l.201-202).
- The Toolpaths manager's right-click shows no menu (`cm_menu_shown`; script "(no menu: ...)"). OnRclick returns before TrackPopupMenu
  when the product bits have 6 and no group was clicked (decomp/opman_onrclick.c l.737-741).

So the Toolpaths manager's Groups > New Machine group > Mill / Lathe can't make a new part's first group. In Design there is no menu,
and with a mill or lathe startup product the group already exists, so the item adds a second group (LMG-7: refused). Scenes
mmg_menu / lmg_menu show that ("(no menu ...)").

After File > Open (FUN_1802a07c0, decomp/mill_mgroup/mc_newgrp.c l.217-290), the product follows the part's first root machine group
whose machine definition names a known kind: .mcam-mmd (mill), -lmd (lathe), -rmd (router), -wmd (wire). This program reads the part's
machine group record (`grp_mdef`) and counts the older "mmd-9" / "lmd-9" names as the same kinds; MCMDFileExtension::Version's version
rule is NOT DECODED. A part without such a group calls FUN_180260fb0 with arguments the decompile lost (NOT DECODED), so the product
stays. A project (.mcamui) keeps its MACHINE line.
Which ribbon tab is current after the product changes is NOT DECODED (the ribbon's context call, vtable +0x28). This program leaves the
current tab alone: a session now starts on Home, with no context tab. Before, the Mill context shown at the start left Toolpaths
current (misc scene home_copyimage: tab=Home after opening BRACKET4).

Tests: the scenes run with the user's config. Every scene that starts a toolpath, Stock Setup or the manager menu on a new part (or on an
opened CAD file / groupless part) now has a `cmd:Mill` (Machine > Mill > Default) step after its `new` / `open`. That is 563 scenes
over 11 scene files (tools/tests: script scratchpad addmill.py rule), plus units_test.sh runs a and e. No test-only config override was
added. The harness has the `MCAMUI_TEST_CFG17027` / `17028` pattern, but the user asked for the real config, and Machine > Mill is
what a user of this config does. mmg_first_contour now shows the Design refusal instead of the auto-create.

Stock Setup now opens on the group Machine > Mill made, so its first values are that group's (mcam_take_mgroup copies the base's
group record: `stock_center` = group +0x1270, display and fit on, plane Top, mcam_load.c l.923). Before, these scenes opened Stock
Setup with no group (all zero). The stockplanes goldens changed with it (Centre on axis on, display / fit on).

A project (.mcamui) of a new part writes its group as `MGROUP MILL` / `MGROUP LATHE` after its `STOCK` line. doc_read now makes the
group before reading the project's other lines (cui_doc.c), so the group's base no longer overwrites the saved Stock Setup. This order
is ours: the project file is not Mastercam's.

MMG-3 with this: on a new part, Stock Setup can only be reached after Machine > Mill has made the group, so the auto-create guard
(`stock_dirty`) is reached only with a 16017 value this program does not decode.

## 6. A second machine group (branch mgroup-second, 2026-12-03; LMG-7 changed)

The user changed LMG-7 on 2026-12-03: Machine > Mill / Lathe / Router and Groups > New Machine group > Mill / Lathe / Router on a part
that already has a machine group now add one, as Mastercam does. Before, mg_create refused with a message.

### 6.1 What Mastercam does

The ribbon (`FUN_18026b210` → `FUN_18026d430`, formats/lathe_machine_group.md 1 step 5) and the manager menu (OnRclick 0xe22..0xe25,
decomp/opman_onrclick.c l.1576-1653) both call `COpMgrTree::CreateGroup` @180395600 twice: the machine group (parent 0), then its
toolpath group (parent = the new id). They never look at the groups the part already has. So:

| Step | Where | Effect on a part with groups |
|---|---|---|
| name | CreateGroupName @180395a70 → InitFileName @18035e560 (decomp/opman_handlers_d1.c l.10983-11040) | the rule's string + delimiter + counter from its start; the first name GetGroupPtr does not find. With the user's rules (config 22001-22005 / 22007-22011): "Machine Group-2", "Toolpath Group-2", ... (the first unused, over all groups). |
| id | list_grp_add_empty → InitGroup @1803718e0, TpGrpList::OpenID | the lowest id no group has (mc-test01: 3 and 4). |
| records | ReplaceTpGroupMachineDef (l.2440) → CCNCMachine::SaveToDb | the group's own machine and control records with the database's next ids, +0x1340 = the group id (mc-test01: 81..116, A22 116 +0x1340 = 3). |
| tree | AddGroup (l.2484), SortGroupListToMatchTree (l.2588) | the new group is the last root item; the list is written in tree order (mc-test01: 1, 2, 3, 4). |
| insert arrow | MoveInsertItem (l.2493; the toolpath group: l.2845 MoveInsertItem(-parent)) | the arrow moves into the new toolpath group: the new group is the active one. New ops go there (InitOperation → SetDefaultOperationGroup: mc-test01's 4 ops have +0x2f4 = 4, +0x5bc = 3). |
| selection | EnsureVisible + ReallySelectItem (l.2494-2495, @180365260: TVM_SELECTITEM) | the new group's item is selected. What that does to the op selection is NOT DECODED. |
| sheet | EditGroup(id, 0) only from the manager menu (param_3 = 0) | as for the first group. |

The part's other groups and ops are not touched. The views +0x708..+0x8a8 of the current root group are saved and restored around the
call (l.2160-2215 / l.2640-2675), so they do not change.

### 6.2 The port

| Piece | Where | What |
|---|---|---|
| entry | `core_ui/cui_grpprops.c` mg_create → mg_add | A part with a machine group (a new one made here, an opened part with a group record, or ops) gets another. An opened part WITHOUT a group record keeps its refusal (writing a group block into it is NOT PORTED). |
| group records | `mcam_saveops.c` mcam_mgroup_add | The base the first group's path writes (`mcam_mgroup_base_write`, i.e. new_base / lmg_record) supplies the two records. One builder: when MD-2 (branch mdef-read4) builds new groups from the machine definition, the second group gets it too. Patched: ids (OpenID), names (InitFileName with the user's rules), parent, NCIPrefix (+0x45a, LMG-5), +0x1170 = the new machine record. |
| machine records | mcam_mgroup_add → `mdef_save` (mdef_read.c, CCNCMachine::SaveToDb) + `mga_control` | The base's machine (the library copy, LMG-1) written with the part's next ids, +0x1340 = the new group id; the control (ASSOC 23 + its 12 pages, ASSOC 24) copied with RewriteLink's links (@18003b860, formats/control_def.md 6 on mdef-read4): control +0x6c own id, +0x70 first page, +0xf8.. page ids; page +0x70 previous, +0x74 next (the last: itself). |
| in F | `mcam_load.h` McamFile.mga / mgov / opgrp; `mcam_load.c` mcam_take_mgroup_add | F's active-group fields become the new group's (as mcam_take_mgroup). The previous active group's Stock Setup / Files edits are written into its record first (F.mgov). |
| active on reopen | `mcam_load.c` (branch mdef-ui4) | the last top-level group with +0x134 == 1 (LoadTree @18037e0c0, RetrieveInsertLocationGroupIndex @180901090, InitGroups @18030a8c0). The groups made here are appended last with +0x134 = 1, so the reopened part's active group is the last one made, the one active at the save. The tree (cui_mg_rows) lists the same +0x134 == 1 groups. |
| save | `mcam_saveops.c` mga_apply (in save_impl), op_groups | The group block gets the new records at its end; the machine records go after the part's last ASSOC 22; header setup / NCI offsets moved. An op made while an added group was active (CamParams.mg_tp, set in cui_ops.c gen_commit) is written with that group's ids; others as before. |
| tree | `cui_grpprops.c` cui_mg_rows / cui_mg_op_group; `viewer-qt/src/managers.cpp` refresh | Two or more root machine groups: each with its Properties ("Properties - " + its machine's comment, AppendGroupMachineDescription @180394980) and its toolpath groups, each op under its record's +0x2f4. One machine group: as before. |
| project | gp_write_project / cui_doc.c | `MGROUP2 MILL|LATHE|ROUTER` per added group, replayed after `MGROUP`. |
| tests | script step `mgtree` (cui_stock.c) | the groups, the active one, and the ops under each. |

### 6.3 Oracle: the user's mc-test01.mcam

Corpus parts with two or more root machine groups (Toolpaths manager groups, +0x134 = 1): mc-test01.mcam (mill + mill, made on the
user's install, inch), CONTROL HORN (custom names; 2017 / X9 / 2018) and NOSEPUCK ("Machine Group 1" / "Machine Group 2", the second
without a toolpath group). No part mixes mill and lathe groups. The test parts BRACKET4 and tramming-rod hold two mill groups each
(the tree now shows both; before, only the active one).

Scene mg2_oracle (a new inch part, Machine > Mill twice, saved) against mc-test01 (script: scratchpad oracle.py / gdiff.py / rdiff.py):

| Item | Mastercam (mc-test01) | Ours (mg2_oracle) |
|---|---|---|
| groups, file order | 1 MG-1 (par 0), 2 TG-1 (par 1), 3 MG-2 (par 0), 4 TG-2 (par 3) | the same |
| group 3 vs group 1 | id, name, +0x1170, +0x140 (file position), +0x978 (CCNCMachine pointer), + the user's Stock Setup edits | id, name, NCI prefix (LMG-5), +0x1170 |
| ops | +0x2f4 = 4, +0x5bc = 3 (all 4 ops made after the group) | an op made after the group: 4 / 3 (scene mg2_mill_lathe_router: 6 / 5 for the third group) |
| machine records | 36 ids right after the part's machine records (81..116): A29, 10 A12 (87 freed by the user's Stock edit, its new A12 is 117), 3 A21/A13 pairs, A15 x2, A26, A15, A23, 12 A24, A22 | 36 ids (174..209), same subs in the same order, 11 A12 (none freed) |
| A22 second vs first | +0x34, +0xe90, +0xe94 (control), +0xe98, +0xe9c, +0xea4 (component links), +0x1340 = 3 (the group id), +0x20 / +0x30 stamps, +0x6e, +0x135c | +0x34, +0xe90..+0xea4 the same fields, +0x1340 = 3, +0x20, +0x135c |
| A23 second vs first | +0x34, +0x6c own, +0x70 first page, +0xf8..+0x124 page ids, stamps | the same fields |
| A24 pages | prev / next chain 104..115, the last's next = itself | the same chain (197..208) |

Since branch mdef-read4 (MD-2: the base's machine is the definition file's, machine_def.md 8) the second group's records are the
definition's: 35 records (A29, 10 A12, 3 A21 / A13, A15 x2, A26, A15, A23, 12 A24, A22) in Mastercam's order, every record equal to
mc-test01's but for ids / links / eptr (+0x20) / creation stamps (+0x30) and MG2-7, with paths.conf `program` = the install folder
(MD-4a; unset, page 2's slack after the NC / NCI / chook paths stays the control file's).

The remaining differences are user decision MG2-7: Mastercam's second group was saved again after a Stock edit (formats/machine_def.md
6.3: that zeroes A22 +0x6e / +0x135c and stamps the session); our record is as SaveToDb writes a new one. The record contents
(library copy against Mastercam's .mcam-mmd) are LMG-1 / MG2-1.

Scenes (stockplanes): mg2_mill_lathe_router (new part: Mill + Contour, Lathe, Router + Pocket, save, reopen: three groups, the ops in
their groups), mg2_menu (Groups > New Machine group > Lathe, then Router, with the sheet), mg2_project (.mcamui round trip: MGROUP +
MGROUP2), mg2_opened (tramming-rod.mcx-9, an X9 part with two groups: a third, saved and reopened), mg2_mctest01 (the tree of the
user's part), mg2_oracle. lmg_second, mmg_mixed, rmg_menu and rmg_mixed were the LMG-7 refusal scenes: they now add the group.
