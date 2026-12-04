# Router machine group (decoded and ported 2026-12-02, branch router-mgroup)

This file covers Machine > Router > Default and Groups > New Machine group > Router, and the first Router toolpaths. It lists what
Mastercam 2017 does differently for a router group than for a mill group (formats/machine_group.md), and what this program ports.

Short answer: a router group is a mill group with type 5, plus a different machine definition (config 25002) and a different defaults
library (config 2403). The Router ribbon galleries call the mill toolpath functions. The only router-only toolpaths are Saw and Block
Drilling, and they stay greyed here.

## 1. Decode

### 1.1 The product slots: config 25002 and 2403

`CSystemProductFile` keeps one value per product, in the order of `g_prodTypes`. The mastercam.dll export `?g_prodTypes@@3PAEA`
@18086a858 holds the bytes `00 01 05 02`: mill 0, lathe 1, router 5, wire 2. InitDefaults @180159ff0 (decomp/mastercam_filenew.c
l.625) fills the slots from consecutive config keys. So for group type 5 (slot 2):

| File | Config key | The user's value (mcamxm.config) |
|---|---|---|
| machine definition (`machDefFile`) | 25002 "Router Machine Definition" (l.745) | `<APP_DIR_SHARED>CNC_Machines\Router Default mm.mcam-rmd` |
| operation defaults (`opDflts`) | 2403 "Router Defaults Library" | `<APP_DIR_SHARED>Router\Ops\Router_mm.mcam-defaults` |
| tool library | 2401 | `Router_mm.tooldb` |
| post | 2405 | `MPRouter.pst` |

Mill uses 25000 / 2303, and lathe uses 25001 / 2353. The rule is 25000 + slot and 2303 + 50 * slot.

### 1.2 Machine > Router > Default

FUN_18026b210, the router branch (decomp/lathe_mgroup/mc_machmenu3.c l.127-133):
- `CSystemProductFile::SetValue(&machDefFile, path, 5, 1)` (config 25002);
- `FUN_180260fb0(0x40)`, the router ribbon context;
- `FUN_18026d430(5)`, which makes the machine group and its toolpath group (the mill code path with type 5, formats/machine_group.md 1).

There is no dialog. Groups > New Machine group > Router is OnRclick case 0xe24 (opmanres 3620; decomp/opman_onrclick.c l.1628-1640):
`CreateGroup(this, 5, ...)`, then the toolpath group with parent = the new group. This is case 0xe22 (Mill) with type 5.

### 1.3 InitGroup @1803718e0 with type 5

decomp/lathe_mgroup/core_grpadd.c:
- Type 5 is kept. Only types 3, 4 and > 6 are replaced by `product_number()` (l.199-205).
- The group's defaults file is its machine's `OpDfltsFile(units)`; when that is empty, `FullPath(opDflts, type)`. For type 5 that is
  config 2403 (l.483, l.512).
- Type-specific code exists only for types 1 (lathe) and 6 (mill-turn). Type 5 takes the mill path.

### 1.4 Where a new operation's defaults come from

`default_ops_get` @18004a600 (decomp/mccore_grpsettings.c l.4255+), called from InitOperation:
1. It reads `OpDfltsFile(OMgetGrpMachineGroup(group))`: mastercam.dll @18015cb70 (~/mastercam-re/work/defs_decode/mc_grpdefaults.c), the
   control's defaults file for the part's units.
2. It checks `file_exists`.
3. It reads the op from `oplib_list`.

So a router group's new operations take their defaults from the router control's file, not from config 2303.

Measured: the router library's control (Router_MM.mcam-defaults, control page 2) names:
- inch: `%MCAMDIR%router\OPS\Router_Inch.mcam-defaults`;
- metric: `%MCAMDIR%router\OPS\Router_MM.mcam-defaults`.

For a new group this is the same file as config 2403.

### 1.5 Machine Group Properties

EditGroupPropertiesDlg @1801e1f50 (decomp/mastercam_grpprops.c l.831-856): type 5 gets the mill pages: 0x32f Files, 0x635 Tool
settings, and 0x636 Stock Setup (1590). Only types 1, 6 and 2 get other pages. Here `cui_stock.c` already shows Stock Setup for
every type except 1 and 6.

### 1.6 Toolpaths manager

formats/opmanager_menu.md l.72: when the insert arrow's group has machine type 5, the Mill, Lathe and Wire toolpath popups are greyed.
"Router toolpaths" (popup 3) is the router list. Here it already exists as an alias of the mill list (cui_ops.c, `CM_ALIAS`), enabled
when the product is Router (`cm_router`).

### 1.7 The Router galleries: same functions as mill

The ribbon XML (~/mastercam-re/ui/ribbonuires/BCGP_RIBBON_XML/IDR_BCGP_RIBBON_XML) has IDC_RouterContext 54108 at l.13801. The router
gallery items are at l.14138-15098. Every router item calls the same FT function as its mill item (`ctour_assoc`, `drill_assoc`,
`pock_assoc`, `face_assoc`, `hmm_2d_*`, `msurf_*` ...). Only two functions are router-only:

| Item | FT function | Here |
|---|---|---|
| Saw | `sawmill_assoc` (opcode 135) | greyed: NOT PORTED |
| Block Drilling | `multi_drill_assoc` (opcode 306) | greyed: the op dialog / defaults NOT DECODED (the stored op's NCI is written by cam_cli nciw since 2026-12-02; the app keeps the stored op: router_blockdrill.md) |

Measured with this program (`paritydump` in the Mill and Router contexts): every item of the 2D, 3D and Multiaxis router galleries has
the same enable as the mill gallery item of the same name. The only differences are Saw and Block Drilling (off).

### 1.8 The product bits and the NCI product code

`product_number` @1808c4d20 (decomp/router_mgroup/core_prodcode.c l.159+) maps the product bits: 0x20 → 1, 0x10 → 2, 0x40 → 5,
4 → 3, 2 → 4, 0x100 → 6, else 0. Machine > Router sets 0x40, so the product is 5.

`init_nci_product_code` @1800a13a0 (core_prodcode.c l.3-60) picks the NCI product from the operation's opcode, not from the group:
- lathe ops → 1;
- wire → 2;
- `op_is_router(opcode)` → 5. `op_is_router` @1800c6fe0 is `opcode == 0x132` (Block Drill) only (l.155);
- otherwise 0, or 6 with FromMCExtensions.

So a Contour in a router group writes mill NCI (product 0). This program's NCI writer is unchanged: router groups have no new opcodes.

### 1.9 Measured: the router libraries, the machine definitions and the sample

Router_MM.mcam-defaults (shared Mcam2017/router/OPS):
- group 1: type 5, "Machine Group-1";
- +0x355 `%MCAMDIR%CNC_MACHINES\ROUTER DEFAULT MM.mcam-rmd`;
- machine record 751 (CCNCMachine type 3, "ROUTER DEFAULT MM"), material "WOOD mm", colour 10, +0x13c 1;
- machine tools `%MCAMDIR%Router\Tools\Router_mm.Tooldb`, post NONE.PST, control DEFAULT.mcam-control.

Router_Inch.mcam-defaults: group 1 type 5, machine 465 "ROUTER DEFAULT", post MPROUTER.pst.

The default operations in Router_MM are opcodes 1, 2, 3, 102, 416, 18, 100, 105, 106, 5-15, 39-44, 109, 131, 132 (x15), 134 (x5),
135 Saw, 306 Block Drill, and the 5-axis ops. They are not the mill ones. In Mill_MM against Router_MM, the Contour (opcode 1) has
78 bytes that differ, in 18 ranges (record +0xe6, +0x100, +0x158, +0x1fb..+0x212, +0x2f4, +0x39c, +0x419..+0x426, +0x437,
+0x5ac..+0x5b1, +0x9b0..+0x9b6, +0xd21..+0xd23, +0xd44..+0xd45, +0xdbe..+0xdbf, +0xe00..+0xe06, +0xe4e, +0xe66, +0x1200..+0x1211,
+0x1224..+0x1225). Opcodes 2, 3, 102 and 131 differ in the same way. What each field means is not decoded here.

The machine definition ROUTER DEFAULT MM.MCAM-RMD names:
- control `%MCAMDIR%CNC_MACHINES\DEFAULT.CONTROL-5`;
- post `router\POSTS\MPROUTER.pst`;
- materials ROUTER.MATERIALS-5.

The sample `shared Mcam2017/.../SST/Samples/Router/Router.mcam` (= ~/mastercam-re/files/router.mcam_8, file version 0x12, X9):
- group 3: type 5 "Machine Group", +0x355 `%MCAMDIR%CNC_Machines\ROUTER DEFAULT.rmd-9`, machine 1103, "WOOD inch", colour 10, +0x13c 1;
- group 4: type 5 "Toolpath Group", parent 3;
- op 1: opcode 306 Router Block Drill; op 2: opcode 1 Contour (4 tabs);
- control opdef `%MCAMDIR%ROUTER\OPS\ROUTER_INCH.defaults-9` / `ROUTER_MM.defaults-9`.

## 2. The port

| Piece | Where | What |
|---|---|---|
| library per type | `viewer/mcam_saveops.c` `typed_library` / `mg_library` / `mcam_router_library` | The lathe-only library cache is now one cache per slot. It reads config 2303 + 50 * slot (`mg_slot`: g_prodTypes {0, 1, 5, 2}). The mill library is `mill_library` (config 2303, the old `mcam_defaults_library`). |
| base | `mcam_saveops.c` new_base | A router base (`mg` = 6) uses the router library (config 2403) and the machine definition key 25002 (`mg_mdef_key` = 25000 + slot). Its group block is replaced by the machine group and its toolpath group, as for mill and lathe (`lmg_record(type 5)`). |
| ribbon | `viewer-qt/src/mainwindow.cpp` "Router" | Sets the Router product, calls `mg_create(5, 0)`, then shows the Router context. |
| manager | `core_ui/cui_ops.c` CM_MGRP_ROUTER | Groups > New Machine group > Router (0xe24) calls `mg_create(5, 1)`. |
| startup | `cui_grpprops.c` mg_new_part / mg_first_op | With config 16017 = 5, File > New makes a router group. The first toolpath on a part without a group, with the Router product, makes a router group (OMgetActiveGroup(1) with product 5). |
| defaults of new ops | `mcam_saveops.c` `mcam_defaults_library` + hook; `cui_grpprops.c` `mg_defaults_hook`; `cui_ops.c` default_op; `cam_fileop.c` defaults_file | When the active machine group is type 5 (`F.stock_gtype`), the operation defaults come from the group control's OpDfltsFile for the units (`F.ctl_opdef[metric]`, §1.4), opened on this host with `lib_host`. Mill groups are unchanged (config 2303). |
| group defaults file | `cui_grpprops.c` grp_defaults_file | For a router group whose control file is missing, there is no defaults file. The mill fallback is not used (RMG-1). |
| sheet | (unchanged) | Type 5 gets the mill pages, Stock Setup included (§1.5). |
| project | `gp_write_project` / `cui_doc.c` | `MGROUP ROUTER` (with `MACHINE Router`). |
| galleries | (unchanged: same FT functions) | Router gallery items run the mill commands. Saw and Block Drilling stay greyed. |
| refusals | mg_create | As for mill and lathe: until 2026-12-03 a second group was refused (LMG-7); now it is added (formats/machine_group.md 6). |

The user's lathe and mill decisions LMG-1..5 and LMG-7 are applied to router unchanged (RMG-2):
- the library's machine and control records (751 "ROUTER DEFAULT MM", control 738);
- the library group's values;
- colour 12 and +0x13c 0, although the library and the sample have 10 and 1;
- "Machine_Group-1";
- the refusal of a second group.

### 2.1 Checks

- **New router group** (scene rmg_ribbon): group 1, machine 751 'ROUTER DEFAULT MM', control DEFAULT.mcam-control (id 738), tools
  'Router_Inch.Tooldb' / 'Router_mm.Tooldb', material WOOD mm.
- **The saved group** (dbg export, grpdiff against Router_MM's group 1): of 0x1ae0 bytes, only these differ:
  - +0x136..+0x143: colour, +0x13c and the file position (LMG-4);
  - +0x363..+0x471: the +0x355 path. Ours is config 25002's `%MCAMDIR%CNC_Machines\Router Default mm.mcam-rmd`; the library's is
    upper-case, with older bytes after its NUL;
  - +0x978: the runtime CCNCMachine pointer.
- **Against the sample's group 3:** the differences are the X9 inch library (machine 1103, WOOD inch, the 0xfe fill), the name rule
  ("Machine Group"), the colour, the author's planes, and the `ROUTER DEFAULT.rmd-9` path.
- **Op defaults:** a Contour made in a router group, then saved. Of the 78 bytes where Mill_MM's and Router_MM's default Contour
  differ, the saved op has 68 equal to Router_MM and 2 equal to Mill_MM. The same Contour in a mill group has 69 equal to Mill_MM and
  1 equal to Router_MM. The rest are fields the dialog or chain sets.
- **Feeds and speeds:** in this test the same library tool gives S10790 F3060.04 in both groups, from the tool. Whether Mastercam
  computes other values with the router group's WOOD mm material is not checked (no Mastercam run).
- **Save and reopen** (rmg_save_reopen, rmg_save_bytes): the part reopens with the type-5 group and its op.
- **Project** (rmg_project): `MGROUP ROUTER` is written, and the reopened part has the router group.

### 2.2 Oracle: the stored router Contour

Router.mcam (router.mcam_8) op 2, a Contour in a router group, inch, 4 tabs:

| Path | Result |
|---|---|
| `ORACLE_FILEOP=1 tools/oracle.py router.mcam_8` (cam_cli fileop, the stored op record) | cut motion p95 0.000 / 0.000, max ref->ours 0.002, ours->ref 0.142 in; cut length 49 / 49 |
| app: open, Edit params, regenerate, export (scene rmg_oracle_regen; scratchpad nci_cmp.py, 0.01 sampling) | 22 / 22 feed moves, deviation 0.0000 both ways. Total moves 33 against Mastercam's 37. |
| `tools/oracle.py` --set path | p95 0.293 ours->ref, max 0.625, length 53 / 49. This path rebuilds the op from mill defaults plus `--set`, so it does not carry the stored tab settings. The fileop path is the faithful one. |

Ours had 4 fewer moves because of the tab hops. After each tab, Mastercam rapids from Z 0.25 down to the feed plane Z 0.1; ours
omitted that rapid. This came from the Contour tab engine, not the router group. Fixed 2026-12-02 (branch ctour-tab-rapid; formats/
contour_100_plan.md "tab end - corrected 2026-12-02": mccore plunge_move at a Full tab's end): `cam_cli fileop` op 2 now gives
37 / 37 NCI records, kind + XYZ + feed.

The block drill (op 1, opcode 306) is refused: "Router Block Drill operations can't be regenerated here yet".

## 3. Not ported / not decoded

- Saw (opcode 135, `sawmill_assoc`) and Block Drilling (opcode 306, `multi_drill_assoc`): engines and dialogs NOT PORTED. They stay
  greyed.
- The NCI product 5 of a Block Drill (no Block Drill engine here).
- A second machine group on a part: ported 2026-12-03 (formats/machine_group.md 6). A group added to an opened part without a group record: NOT PORTED (message).
- The Multisurface Pocket (op 131) record shift (user decision T-1) is applied to the router library's record as it is to mill's.
  This is measured, not assumed: in Router_MM and Router_Inch, op 131's bytes 0x1300-0x165f equal Mill_MM's and Mill_Inch's
  (0 bytes differ, and 0x1320-0x13c7 is all zero). So the shipped records have the same 8-byte offset (scratchpad op131.py).
- `cam_cli` has no machine group hook: CLI runs take mill defaults. The fileop path reads the stored op record, so the router oracle
  is not affected.
