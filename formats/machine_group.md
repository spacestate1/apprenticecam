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

## 7. Another group made the active one; per-group edits (branch mgroup-switch, 2026-12-03; MG2-3 / MG2-4)

### 7.1 What Mastercam does (decomp/opman_tree_all.c unless named)

Tree items (BuildAllItems @1800bd6b0 l.99-102; InitSelectedInfo @18039b840; the kind = the item's lParam, an op id > 0 = kind -2):

| Row | kind | Selchanged @18039be00 |
|---|---|---|
| machine group, toolpath group | -1 | SelectGroup (no arrow move) |
| op | -2 | SelectOperation (no arrow move) |
| Parameters / tool / geometry / toolpath | -3 / -4 / -5 / -6 | Edit...; the arrow moves (below) |
| other op children (drive / check / multi-surface / curve / comp geometry, the -7 lathe toggle) | -7..-0xd, -0x14..-0x1c | Edit...; the arrow moves |
| insert arrow | -0xe | |
| Properties | -0xf | nothing |
| Files / Tool settings / Stock setup | -0x10 / -0x11 / -0x12 | EditGroup(**(this+0x3638), page): the CLICKED row's machine group (TVI +0x68); no arrow move in Selchanged, but the sheet moves it (below) |

- The arrow moves only in Selchanged l.41525-41538: kinds -0x1c..-0x14 and -0xd..-3 (rows under an op), when the selected row's group
  differs from the previous selection's or from the arrow's (+0x430 / +0x4040 / +0x37b4): `MoveInsertItem(op id, 1)` - the arrow goes
  right after that op in its group (MoveInsertItem @1800c3b00 -> @1800c3c50, l.4558-4611). A negative id (a group) puts it at the
  group's top (after Properties in a machine group, l.4535-4548).
- MoveInsertItem then calls `UpdateSystemFromGroup(this, 1, GetGroupPtr(+0x37b0))` (l.4637-4639) = the arrow's machine group becomes
  the active one. UpdateSystemFromGroup @180368430 (l.24809): saves the planes into the previous root group (SetGroupViews), caches the
  group (+0x3a34), CreateNewMachine if it has none, machDefFile = +0x355, the product bit of its machine type (mill 8, lathe 0x20, wire
  0x10, router 0x40, mill-turn 0x100) via FUN_180260fb0(bit, 1) (the ribbon), menus / OMsetGroupToolbars / OMsetPostText, the planes
  from the group's view slots (+0x708, stride 0x68: SetActivePlane), ShowCurrentLatheBoundaries, NC suffix / prefix, EnableDisable-
  GroupsByProduct, MachineFileMap::InitFromMachineGroup, reserved planes / coordinate display. No stock call.
- EditGroup @180378ca0 posts EditGroupPropertiesDlg @1801e1f50 (decomp/mastercam_grpprops.c), which before the sheet calls
  OMmoveInsertItemIntoMachineGroup(the group) @180323c50 (Ghidra, mastercam.dll; not in the dumps): the group's machine group is not
  OMgetActiveMachineGroup -> OMmoveInsertItem(-group, 1) @180323c10 -> FUN_18031a2e0 -> MoveInsertItem(-group, 1, 0, 1) @1800c3b00:
  the arrow at the group's top and UpdateSystemFromGroup - the group becomes the active one before its sheet opens and stays active
  after OK or Cancel (OnEditGroupDone @1803977d0: toolbars, NC suffix map, UpdateTree only).
- So a click on another group's row, its Properties row, its toolpath group or an op row does NOT make it active; a click on one of
  its pages (Files / Tool settings / Stock setup) or on a row under one of its ops does. The Stock Setup / Files shown after it are the active group's (they are the group record's fields).
- Right-click (OnRclick @180361e80, decomp/opman_onrclick.c): no selection change, no arrow move; the Groups items act on the CLICKED
  group (Rename 0xe01 l.1496: ReallySelectItem + EditLabel of that item; Delete 0xe02 l.1505; New toolpath group 0xe10 l.1511). 3711 "Make
  machine group active" (0xe7f, l.1659: MoveInsertItem(-group)) is only in menu 952, used when GetProdEnableBits() & 6 (NOT DECODED).
- Toolpath display: per op (record +0x140; ToolpathDisplaySelectedOperations @18039e4d0); nothing ties it to the active group.
- DocFile (DumpItemArray): every item of the tree in display order - every machine group with its rows.

### 7.2 The port

| Piece | Where | What |
|---|---|---|
| switch | `core_ui/cui_grpprops.c` mg_switch | The active group's edits are written into its record (`mcam_saveops.c` mcam_mgroup_image -> mga_capture, kept in F.mgov with what was edited); the part image is read with the new group active (`mcam_load_active_grp`), its fields taken (`mcam_take_mgroup_switch`: machine, control, Stock Setup, Files / Tool settings, ids). The ribbon context by the group's type (+0x19e8: 0 Mill, 1 Lathe, 5 Router); the Stock shown is the new group's (stock_calc_store). |
| arrow | mg_arrow_after_op (Qt: a click on Parameters / tool / geometry / toolpath of an op) | the op's machine group becomes active; mg_tp_cur = the op's toolpath group: new ops go there (CamParams.mg_tp, written by op_groups with that group's machine group). |
| another group's page | mg_edit_group (Qt -33 rows) | the group made the active one (mg_switch), then its sheet; it stays active after OK or Cancel (EditGroupPropertiesDlg's OMmoveInsertItemIntoMachineGroup, 7.1). The toolpath group new ops go into with the arrow at the machine group's top (GetInsertItemInfo) is NOT DECODED: the group's first toolpath group. OnEditGroupDone's OMsetGroupToolbars is NOT PORTED. |
| Groups > Rename | cm_mgid (Qt: right-click on another group's row) -> mg_rename_other | the clicked group's name (+4). Delete / New toolpath group on another group: as before (refusal message / NOT PORTED). |
| save | mga_apply | F.mgov records over the group block (after the groups made here are appended); the active group's edits by stock_patch / grp_patch as before. |
| project (MG2-3, MG2-8) | gp_write_project / mg_project_capture / mg_project_replay | `MGREC id stock grp-plane grp` + `MGH` hex lines: each group record edited while it was active. The project reopens with the last group active, as Mastercam's part (user decision MG2-8): with another group active at the save its edits go into its MGREC record and no STOCK / GRPSET lines are written. Replayed after MGROUP / MGROUP2, before STOCK / GRPSET; the active group's fields are read from its MGREC record when it has one. |
| DocFile | `cui_optree.c` op_doc_file | two or more machine groups: each with Properties, its pages, its toolpath groups and their ops (cui_mg_rows). |
| tests | steps `mgarrow:N`, `mgpage:K,P`, `mgcm:K` (cui_stock.c) | scenes mgs_switch, mgs_stock, mgs_active_project, mgs_mctest01, mgs_tramming, mgs_bracket4 (+ the Doc file output, `*.docfile`). |

NOT PORTED (user decision MG2-9; planes: 7.3): post text, lathe boundaries,
coordinate display on a switch; SelectGroup on another group's row; slow-click rename of another group. The reopened part / project's
active group is the last one (Mastercam's rule, MG2-8), whatever was active at the save. A switch or another group's sheet opened and
cancelled does not mark the document changed (7.4).

Oracle (mgs_bracket4): BRACKET4's group 1 stock edited through its page (which makes group 1 the active one, 7.1), saved: group 1 +0x1230 = 123 /
25 / 12, group 3 unchanged (55 / 27 / 13), name "First" at +4; the project and the saved part give the same on reopen. mc-test01 /
tramming-rod: group 1's page shows its own record's stock (mc-test01: 0 / 0 / 0, group 3: 5 / 5 / 3.2 - as stored).

### 7.3 Planes on a switch (MG2-9)

UpdateSystemFromGroup @180368430 (decomp/opman_tree_all.c l.24809, lines +83 and +227..+278 of the function):
1. `SetGroupViews(the group left)` @180381ec0 -> TpGrpMgr::SetGroupViews @1808f7140 (decomp/mccore_dbread.c): for each PlaneType, the
   active plane combined with its origin (CombineActivePlaneAndOrigin) is found in the part's planes (or added) and written into the
   group's group_view +0x708 + k * 0x68 (i16 plane id, i16 view no, +8 matrix_33, +0x50 origin).
2. The new group: slot plane id 0 -> the active plane written into it (Plane::Convert; not for type 2), else CheckGroupView; then for
   each slot k: plane id > 0 -> `SetActivePlane(type k, id)`; failing that (no such plane) `SetActivePlane(type, matrix, origin)`.
   A plane of another coordinate display is first searched for with this display (SearchPlanePtr).

Port (`cui_grpprops.c` mg_load): the planes active when a group is left are kept per group for the session (step 1; the record's
group_views are not written - NOT PORTED, as for plane changes of the active group, cui_bbox.c); the new group's planes are those it
was left with, else its slots' plane ids (McGrpLathe.view, read by mcam_load) when the part has the plane. Plane::GetTypes' order is not
Plane::GetTypes @1803daec0 (Ghidra, mastercam.dll; not in the dumps): `types[TypeToInt(k)] = k` for k = 0..3, TypeToInt @1803dfa90
(decomp/mastercam_planetype.c) the identity below 4 - so slot k (+0x708 + k * 0x68) is PlaneType k: 0 Cplane, 1 Tplane, 2 Gview, 3 WCS.
The test / corpus parts' groups hold Top (1) in their slots (BRACKET4 / tramming-rod group 1: Gview slot 0). Scene mgs_planes: Cplane
Front + WCS Right in the router group, a switch to the mill group gives Top / Top, back to the router group Front / Right again.

### 7.4 The document's modified flag on a switch / another group's sheet (decoded 2026-12-03)

Mastercam's "changed" state is mccore's DAT_1813cad29: has_db_changed @1802c50f0 returns it, SaveDbIfChanged @180328480
(decomp/mastercam_filenew.c) prompts on it. Writers (Ghidra RefsTo): db_has_changed @1802c4750 (sets 1), set_db_unchanged @1802c5c70
and FUN_1802c33a0 (dbinit). Ghidra reverse call closure from db_has_changed over mccore + mastercam.dll (direct calls), checked along
the switch and the sheet:

| Call on the path | Reaches db_has_changed | Condition |
|---|---|---|
| UpdateSystemFromGroup -> SetActivePlane(type, id / matrix) | SetActivePlane @1802c9cc0 -> MastercamPlanes::Add @1802ae620 | only when no existing plane matches (a new plane is added) |
| SetGroupViews -> TpGrpMgr::SetGroupViews @1808f7140 | MastercamPlanes::Add | only when no plane of the coordinate display is found |
| CreateNewMachine (UpdateSystemFromGroup, GetGroupMachine) | via ValidateCoordinateDisplayType -> Add | only for a group with no machine (+0x978 == 0) |
| EditGroup -> DeleteBufferedOperations | DeleteOperationsFromDb | only with deleted operations buffered |
| EditGroupPropertiesDlg after DoModal (OK and Cancel) | SaveComponentsToDb / UpdateStockModelLatheBoundaryReferences @1800ae6a0 / Mark2dHSTOpsRefMachStockDef4Regen @1800ac9d0 / stock_ok | lathe components changed (SetupComponentsChanged); a changed boundary pair (param[0] != [2] or [1] != [3]); FUN_1801e1a20 sees a stock change; stock_ok -> stock_calc_geom only through an STL stock file conversion |
| MoveInsertItem / UpdateTree (InitTvItem -> subs_get_status, LoadTree) | DatabaseRetrieve -> DatabaseUpdate, read_ent_from_disk -> FUN_1802c62d0 | record repairs only (an address mismatch; an old record type 0x26 -> 0x29) |

So a switch, and another group's sheet opened and cancelled, leave the document unmodified unless one of those conditions holds; the
port marks nothing (`cui_grpprops.c` mg_load). The plane-adding case is NOT PORTED (the port does not add the plane, 7.3), so its
marking is not either.


### 7.5 A new operation with the insert arrow at a machine group's top (branch mgroup-switch2, 2026-12-03)
After another group's Properties page (7.1) the arrow sits at that machine group's top, in none of its toolpath groups. The next
operation: InitOperation's first call `TpGrpList::SetDefaultOperationGroup` @180901440 (decomp/xformop/xform_assoc.c l.15759) finds
`OMgetActiveGroup(1)` with +0x10c == 0 (a machine group) and calls `OMcreateGroup(NULL, grp[0x19e8], grp id, 0, 1)` - a new toolpath
group under it, no message; the arrow goes into it (MoveInsertItem(-new)) and the op and the ones after it are in it. Its record is
InitGroup's (the parent's bytes 0x148.., OpenID = the lowest unused id, CreateGroupName = "Toolpath Group-" + the first unused counter).
The Toolpaths manager's own toolpath menu goes through `ForceArrowIntoToolpathGroup` @18035da30 (opman_tree_all.c l.17532): the same
CreateGroup plus opmanres 160 "Toolpath operations cannot reside in a Machine Group. A Toolpath Group has been created for you." (that
menu is not ported). Port: core_ui `mg_new_op_tp` -> mcam_saveops.c `mcam_tpgroup_add` (F->mga entry with ng 1, saved by mga_apply;
the project's MGTPG line). Scenes mgs_arrowtop / mgs_arrowtop_x9.

### 7.6 The machine / control rewrite of a group that is no longer the active one (branch mgroup-switch3, 2026-12-03)
MD-3 / MD-3a: Machine Group Properties' OK (CGroupPg0::OnOK @1801e0a40) rewrites the group's machine and control in the database
right then (machine_def.md 7). The sheet only opens on the active group (another group's page makes it active first, 7.1), so a
group edited and then left had its rewrite done while it was active: the save now rewrites the machine / control of every group
whose sheet was OKed (F->mgov[].rewrite, from F->grp_rewrite when the group is left; mga_apply -> mach_rewrite) as it does for the
active group. A **rename in the tree** is not that path: OnEndlabeledit @180361440 (decomp/opman_tree_all.c) only copies the name into
the group's +4 (_mbsnbcpy_s 0x104), BuildAllItems - no machine / control write. So a rename alone (the active group's or another's,
mg_rename_other) marks the record (grp_dirty) without the rewrite (before: every grp_dirty rewrote the machine). Projects: GRPOK 1
(the active group) and the MGREC line's 5th field (1) keep the flag.

## 8. Groups > Delete; Undelete after a group delete (branch mgroup-switch2, 2026-12-03, user bug report)
### 8.1 What Mastercam does [code]
* Menu: OnRclick (decomp/opman_tree_all.c l.21183) greys 3585 Rename / 3586 Delete / 3600 New Toolpath group only when no group item
  was right-clicked (the drop-highlighted item, TVGN_DROPHILITE, with lParam -1 and a group of that name) or the item is disabled
  (UITreeCtrl::TreeItemDisabled, not modelled). Every group row - the active machine group, another machine group, any toolpath group
  - offers Delete. 3567 Undelete is never greyed (formats/align_ops.md 1.7).
* 0xe02 -> `DeleteGroup(GetSelectedGroup(0) id, 0)` @180396ab0 -> `COpMgrTree::DeleteGroup(item, 0)` @180395fd0
  (decomp/opman_handlers_d1.c l.3128):
  1. `DeleteBufferedOperations(3)` (this[0x7428]): the ops waiting for Undelete and the cut buffer are made permanent **first**. So the
     usual sequence "delete the group's ops, then delete the group" works (the ops no longer count), and **Undelete has nothing
     after a group delete** - a group delete itself is never buffered (no group undelete exists).
  2. fewer than 2 tree items, or a root group when fewer than 2 root groups (+0x134 == 1, +0x10c == 0) exist: post_warning
     opmanres 3824 "The Toolpath Manager must contain at least one group.  Group not deleted."
  3. `GetOpIdsFromGroup(item, ids, tree, 0)` @180397110: the ops at the first op level under the group (a machine group: its toolpath
     groups' ops). With ops: +0x1ab8 == 0 -> opmanres 3823 "You cannot delete groups that contain operations. ..." and nothing; else
     the Yes/No of 8.3 deleting the group's own ops for good. Then (with or without that Yes) an op in a direct child group
     (AllGroupsDirectChildOfGroup) -> 3823.
  4. the arrow, when its group (OMinsertInfo +0xc, GetInsertItemInfo @180379ca0: the toolpath group holding it, or the machine group
     at whose top it is) is the deleted group or a direct child: a toolpath group's -> MoveInsertItem(its parent's item) = the machine
     group's top; a root group's -> the last root group before it in the tree, or, when it is the first, the first root group after it
     (disassembly @1803965ee..1803966e9, Ghidra mastercam.dll: R13 = "deleted group seen", R12 = the candidate; a root item before it
     sets R12; the first root item after it with R12 still 0 sets R12 and leaves the loop; after it with R12 set: kept), then the
     arrow after the last item under that group (GetItemsUnderHitem).
  5. `TpGrpList::DeleteGroupNode` (mccore @1808fcb70) for each direct child, then the group: a root group's machine goes with
     `DeleteCNCMachine(&m, 1)` (mcmachinedef @1800f5af0) -> `CCNCMachine::DeleteMachine(1, 1)` @1800552a0: DeleteCtrl(1) (the control 23
     and its pages, DeleteCopyDB), the component groups (13 / 21), components (12 / 38), reference positions, machining modes, axis
     combinations (26 / 15), CDataStreams::DeleteEnt (A29) and the machine record (A22) - all removed from the database; a lathe
     root group (type 1 / 6): FUN_180040190(group) (mccore @180040190) deletes the LBDRY_ID records (ASSOC 10) of its six component ids
     (+0x16ac / +0x16b4 / +0x16bc / +0x16c4 / +0x16cc / +0x16d4, get_lbdry_ent + delete_ent_assoc), then LATHEPROJECTCLASS::UnDefinePart /
     UnDefineChuck (0 and 1) / UnDefineTailstock / UnDefineSteadyRest clear the lathe project's memory and display only
     (COMPONENTCLASS::UnDefine(0) @18000e320, mclathe: its record delete runs only with argument 1). Then the internal tool system's
     vtable +0x248 (ToolSystem vftable 0x180e600b8 slot 73 = FUN_180a991f0 -> its +0x28 object's +0x58; the same call is
     Cnc::Tool::TpPartToolList::DeleteByMachineGroup(group) @1808f05e0 / TpPartLToolList::DeleteByMachineGroup @1808ee710): the part's
     tools (assemblies) whose machine group (TlAssembly +0x4c, formats/part_tools.md 3.9) is this group are deleted.
  6. InitFromPointers, LoadTree, UpdateSystemFromGroup(1, NULL): the arrow's machine group is the active one. No message on success.
* The Delete key (OnDeleteKey, align_ops.md 1.2) on an empty highlighted group goes through the same DeleteGroup(id, 0).

### 8.3 A group with operations: the locked group's Yes/No [code]
The only group whose ops DeleteGroup deletes is a **locked** one, op_group +0x1ab8 != 0 (the same byte OpInLockedGroup /
InsertArrowInLockedGroup read: such a group's ops are greyed for Delete / Cut / Sort, formats/opmanager_menu.md). Its only writers
in the decompiled code: MtMiscOpMgr::MakeOperations @18022ee80 (mclathe, decomp/mclathe_all.c l.397695: the Mill-Turn misc ops
generator's toolpath group, `this+0x50`, set to 1 after its ops are made) and FUN_180241900 (l.411435, cleared to 0 when that group
is taken over again). The byte is part of the 0x1ae0 group record, so it is saved and read with the part. For a locked group
DeleteGroup calls message_box_yes_no_str(opmanres 3902, opmanres 28049, 2) (mccore @18001f050: MCMessageBox(param_2, style, param_1),
so the text is 28049 "Delete group and all operations in the group?" and the caption 3902 "Warning"; MB_YESNO | MB_ICONQUESTION,
Yes the default). No: nothing. Yes: the direct-child check (3823), the arrow (4.), then every op whose group (+0x28c) is this group:
DeleteOperation, and DeleteBufferedOperations(3) when any was deleted (for good, no Undelete), then 5. For any other group with ops
Mastercam refuses (3823): the user moves or deletes the ops first.

### 8.2 The port
core_ui cui_grpprops.c `mg_group_delete` / `mg_group_delete_cm` (cui_ops.c CM_GRP_DELETE; the Qt tree passes the row's group: cm_group
2 + cm_mgid a machine group, 1 / 3 + cm_gid a toolpath group of the active / another machine group). A group made here leaves F->mga
(a made-here machine group's toolpath group alone: ng 3); a stored one goes to F->mgdel, and the save (mcam_saveops.c mga_apply) drops
its record (+ members) from the group block and, for a root group, the machine / control records mgdel_machine finds (mdef_machine_read
+ ctrl_select_db). Projects: the MGROUP2 / MGTPG / MGDEL lines in the order they happened (replayed without the checks). After a
delete the tree keeps the every-group layout even with one machine group left.
The locked group (8.3): McGrpLathe.lock = the record's +0x1ab8 as read; Yes deletes its ops (ops_delete_list + the buffer purged).
A lathe root group's six boundary records are dropped with it (mcam_saveops.c mgdel_lathe; F->lbdry too).
NOT PORTED: the group's part tools (DeleteByMachineGroup: the TlMgr archive's assemblies of that group and their TL_ID records stay in
the saved part - user decision MG3-1 answered: ported on branch tool-archive-write as tool_archive_delete_by_mgroup, TODO hooks in mg_group_delete / mga_apply), the next database id after a delete (ours: after the image's highest id). Scenes mgs_delete /
mgs_delete_x9; mgs_delete_lock (the X9 Mill-Turn tutorial #1: its "Pickoff, Stock Pull, Cutoff - Upper" group 4; a scan of 49133 parts
(266220 groups) found +0x1ab8 set only in this group of tutorial #1, X9 and 2017 editions, and copies of them: No keeps it, Yes deletes it with its 16 misc ops); mgs_delete_lathe (Lathe.mcam
sample + a Mill group: the lathe group refused while it has ops, then deleted - its LBDRY 75..78 and lathe machine / control
records leave the saved part, the other boundary records stay). After a delete the toolpath group names stay as they were (the label
no longer falls back to "Toolpath Group-1" when one machine group is left).
