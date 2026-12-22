# Chain Manager (mccore `chain_edit` / `chain_edit_closed`, class CChainMgr) — decode 2026-12-09

Source of every statement: the dumps in `decomp/chain_manager/` (made 2026-12-09 from ghidra_core / mccore.dll, read-only):

| file | what |
|---|---|
| `range_1fc000_212000.c` (**R** below; "R l.N" = its line) | DumpRange of every function 0x1801fc000-0x180212000 (CHAINMGR.cpp: all CChainMgr methods) |
| `chain_edit_depth2.c` (**C**) | chain_edit + callees depth 2 (chain_regen, chain_regen_op, FUN_180210e90, FUN_1801fd5d0, change_at_pt, FUN_18020f190) |
| `chain_edit_closed.c` | chain_edit_closed 0x18021bdf0 |
| `named.c` (**N**) | op_is_synced, reverse_chain, chain_it_sync, resync_op_chains, chain_redo, chain_replace_names, delete_op_chain, replace_op_chain |
| `outside.c` (**O**) | FUN_180220670 (GrTemp draw), FUN_180219760 (draw one chain), FUN_18021ed20 (thread/cut), FUN_18021f3e0 (Reset chain) |
| `vtable.txt`, `syms.txt` | CChainMgr::vftable 0x180d2b888 (112 slots), RTTI / assert-name strings |
| `msgmap_180d2bc10.txt` (+ `msgmap.py`) | the AFX_MSGMAP_ENTRY table (GetMessageMap = vtable[12] -> FUN_180204040 returns {base, 0x180d2bc10}) |
| `disasm_menu_and_draw.asm`, `disasm_insert.asm`, `disasm_stubs.asm` | string / image ids the decompiler dropped (menu builder, InsertItem calls, LAB_18020e800) |
| `callers_180210e90.txt` | FUN_180210e90's callers: chain_edit 0x18021bdbb, chain_edit_closed 0x18021c006 (+2 data refs) |
| `imagelist_strip.png` | the tree image list (bitmaps below, extracted from mccoreres.dll with tools/pe_resources.py), then 5532, 5545, 1068, 1069, 1113, 1114 |

Strings are mccoreres (exports/mccoreres_strings.tsv), the template is mccoreres dialog 2665 (exports/mccoreres_dialogs.tsv).
Globals: cur_op = 0x181377a10 (formats/surf_flowline.md), so DAT_181377a14 = op +4 (opcode), DAT_181377aa4 = **op +0x94 (dirty)**,
DAT_181377a9c = op +0x8c, DAT_181377f7a = op +0x56a, DAT_181378d28 = op +0x1318 (Tabs on), DAT_181378f89 = op +0x1579.

## 1. Entry points and the modeless loop

- `chain_edit(CWnd*, short role)` 0x18021bd50 (C l.7-38): sets the MCCoreRes resource handle, **chain_regen()** (= chain_regen_op(cur_op_ptr),
  C l.61-88: walks the op's chains, eptr_valid / rewrite_ent_assoc / delete_tp_chain / save_chain on stale ones, C l.238-870 - its
  rules NOT DECODED here), then `FUN_180210e90(parent, 0, role)`, then EraseArrows(true).
- `chain_edit_closed(CWnd*, long op_id)` 0x18021bdf0 (chain_edit_closed.c l.52-161): loads op `op_id` into cur_op / cur_op_ptr
  (OpByID + DatabaseRetrieve), chain_regen(), `FUN_180210e90(parent, 1, 0xff)`, EraseArrows(true). Called by EditSelectedGeometry2
  case 3 (decomp/opman_tree_all.c l.15421-15425: opcode 3 unless op +0x1392 is 3 / 4).
- `FUN_180210e90(parent, char closed_only, short role)` (C l.97-212):
  1. returns unless `op_is_chained(op +4)`; repaint_graphics; clears the std::set DAT_1813c77e8 (the highlighted-entity set, nodes freed
     by FUN_18020cbd0); `DAT_1813c4e98 = role`.
  2. `GrTemp_AddFunc(LAB_18020e800)`, GrTemp_SetBuffer(id, 1) (section 6).
  3. If no dialog yet (DAT_1813c4ea0 == 0): `new CChainMgr` (0x6a98 bytes, ctor FUN_1801fd5d0) - **modeless** (CBCGPDialog::Create(2665),
     R l.1023); `dlg +0x1550 = closed_only`; DAT_1813c4e91 = 1; loop `get_event(.., 0x200, ..)`:
     - get_event returns 2 -> delete the dialog (vtable+8), clear the globals, stop;
     - an event of kind 0x200 with code **200** -> same (the dialog's DestroyWindow posts it, section 5);
     - code **0xc9** -> `FUN_18020f190(dlg, 1, 1)` (hide), `change_at_pt(&DAT_1813c4eb0)` (or `wchange_at_pt` when GetProdEnableBits & 0x10),
       `FUN_18020f190(dlg, 0, 0)` (show). DAT_1813c4eb0 is the chain header ent the menu's Change at point loaded (section 3, id 18).
  4. GrTemp_Remove(id).
  The dialog talks to the loop by `PostMessageA(NULL, 0x8028, code, 0)` (R l.4780 code 200, R l.3676 code 0xc9); 0x8029 (posted
  before deferred actions) breaks a running select_ent.
- Callers (role): COpMgrTree::EditSelectedGeometry2 (opman_tree_all.c l.15405 `chain_edit(MainFrame, 0xff)` for opcodes 1, 0x15, 0x16,
  0x18-0x1b, 0x33-0x35, 0x66, 0x67, 0x69, 0x82, 0x85 - keeps op +0x95 across the call; l.15787 the 0x86 Peel/Blend path, 0xff);
  mcmill: 2D HST Chain geometry Select buttons when the role has chains (mcmill_all.c l.488974 role 6, l.489085 role 4, l.489266 role 7,
  l.489377 role 5, l.489557 role 0; the count shorts at +0xc2da.. decide, l.488969); Entry Motion Select... FUN_18016a800 (l.253458,
  role 5); others l.3704 (role = its argument), l.236533 / 245589 / 246209 (0xff). Saw ops use a separate CSawChainMgr (saw_chain_edit).
- After return, EditSelectedGeometry2 (l.15789-15811): op +0x1150 = chain_tol; if chain_tol changed: op +0x94 = 1 and UpdateListAndDB;
  then COperationsArray::MarkDependentOps(op id, op +0x94, ..) and Refresh. The Chain Manager itself never regenerates the toolpath.

## 2. The dialog (CChainMgr)

### 2.1 Members (ctor FUN_1801fd5d0, R l.974-1037; DDX FUN_180203060, R l.4789-4804)

| offset | what |
|---|---|
| +0x1550 | closed_only (chain_edit_closed) |
| +0x1558 | CComboBox 886 "Sync Mode" (HWND +0x1598) |
| +0x1630 | UITreeCtrl 25475 (HWND +0x1670) |
| +0x18f0 / +0x28b0 / +0x3870 / +0x4830 / +0x57f0 | UIBitmapButton 25384 / 25229 / 25226 / 25227 / 25228 |
| +0x67b0 | UIMenu (the context menu, HMENU +0x67b8) |
| +0x6818 / +0x6828 | CImageList tree / drag image |
| +0x6838 | drag image list in use; +0x6840 CArray of dragged items (+0x6848 data, +0x6850 count) |
| +0x6868 / +0x6870 | drop target item / drop "after" flag; +0x6871 dragging; +0x6872 "modified" (written by most edits, never read in R) |
| +0x6878 | shift-click anchor item; +0x6880 selected-item count |
| +0x68b0 / +0x68b8 / +0x68c0 / +0x68c8 | saved cursor / cursors 0x6287, 0x6288 (MainApp resources) / IDC_NO (LoadCursorA 0x7f88) |
| +0x6920 | sync mode (short, -1 = the op type has none); +0x6922 "combo hidden" |
| +0x6928 | CToolTipCtrl |
| +0x6a38.. +0x6a78 | the 5 button CBitmaps |
| +0x6a88 | dialog hidden (FUN_18020f190); +0x6a89 "select from graphics" running |
| +0x6a90 | pointer to the GrTemp id |

Tree item data (0x70 bytes, operator new(0x70)): +0 kind, +8 chain-header eptr, +0x10 selected, +0x14 chain number (header +0x98);
solid kinds use +0x18 solid eptr, +0x20, +0x24 roll index, +0x28 lathe display, +0x34 renamed, +0x38 SldChgAtPt*.

| kind | inserted by | text | image (normal / selected = +1) |
|---|---|---|---|
| 1 wire chain | FUN_1801ff600 (R l.2290) | chain header +0xa4 (the chain's name, e.g. "Chain 1") | 0 / 1 (disasm_insert.asm 1801ff672: R9D = 0) |
| 2 solid chain | FUN_180200d90 (R l.3280) | header +0xa4 | 2 / 3 (180200dff) |
| 3 face | FUN_1801ffde0 (R l.2598) | its name, else 4259 "Face" | 6 |
| 4 single edge | FUN_1801ff710 (R l.2342) | its name, else 4258 "Single edge" | 4 |
| 5 loop / 6 partial loop | FUN_1802002a0 / FUN_180200090 (R l.2790 / 2697) | 4260 "Loop" / 4261 "Partial loop" | 8 / 10 (FUN_1802002a0's choice NOT DECODED) |
| 7 empty | FUN_1801ffc60 (R l.2539) | 4262 "empty" | 12 |
| 8 linked edges (group of kind 4) | FUN_1801ff910 (R l.2415) | its name, else 17 "Linked edges" | 4 |
| none (lParam 0) | FUN_1801fffe0 (R l.2671) | "" - **the insert arrow** | 14 |

Image list (FUN_1802040e0, R l.5455-5560): CImageList::Create(bitmap 189, 16, ..) + ImageList_AddMasked of 5527, 25030, 25031, 669,
5528, 671, 5529, 673, 5530, 675, 5531, 25050, 5533, 1067 (mask 0xffffff) -> 0 chain, 1 chain selected, 2/3 solid "S", 4/5 edge,
6/7 face, 8/9, 10/11 loop kinds, 12/13 red X, 14 red arrow (imagelist_strip.png). Drag image list: bitmap 5532 (stacked pages).
Kinds 1 and 2 are "chain level" (FUN_18020f2c0 = kind - 1 < 2, R l.12772); 3..8 are solid sub-items.

### 2.2 OnInitDialog FUN_180206a20 (vtable[95], R l.6804-6897)

1. MCDialog::OnInitDialog, InitializeAutoTips.
2. role != 0xff -> **FUN_180210840** (R l.13550-13694): tp_get_chains(op, .., `~role`) = the op's chains of every *other* role
   (tp_get_chains: a role with bit 0x8000 means "role != ~arg", decomp/mccore_tabs.c l.1689 / l.1762); renumbers their headers (kind 6, +0x98)
   and their kind-7 records 1..n in order, rewrite_ent_assoc each changed one; if any changed: **op +0x94 = 1** and the op record
   rewritten. `DAT_1813c4e9c = n` (the other roles' chain count; the role's own chains are numbered after them, section 2.4).
3. App icon (WM_SETICON); drag state cleared.
4. FUN_18020be80 (R l.10452): combo items 4200-4206 = None, by Entity, by Branch, by Node, by Point, Manual, Manual/density;
   CB_SETCURSEL(max(sync mode, 0)).
5. FUN_1802042f0: the context menu (section 3). 6. FUN_1802040e0: image lists. 7. **FUN_180205020(dlg, -1)**: fill the tree.
8. Button bitmaps and tooltips (CToolTipCtrl::AddTool):

| control | bitmap | tooltip | handler (msgmap) |
|---|---|---|---|
| 25384 | 5545 (pointer arrow) | 25532 "Select item from &graphics screen" | FUN_1802076c0 |
| 25229 | 1068 (up) | 25536 "Move insert arrow &up one item" | FUN_180206fb0 |
| 25226 | 1069 (down) | 25533 "Move insert arrow &down one item" | FUN_180206db0 |
| 25227 | 1113 (up/down) | 25534 "Scroll window so insert arrow is &visible" | FUN_180206e60 |
| 25228 | 1114 (bent arrow) | 25535 "Position insert arrow &after item" | FUN_180206ee0 |
| 1 OK | - | - | FUN_180205f10 |
| 9 Help | - | - | (not in the map: MCDialog) |

PreInitDialog override FUN_180207cb0 (vtable[99], R l.7468-7580): **FUN_18020bd90** (R l.10407) reads the sync mode:
`+0x6920 = *op_is_synced(&cur_op)` or -1; a stored mode > 6 becomes 0 in the op (DatabaseRetrieve / UpdateListAndDB).
op_is_synced (N l.3-48): opcode 0x15 -> op +0x121c, 0x18 +0x11d2, 0x19-0x1b +0x11da, 0x30 +0x13cc, 0x4f +0x145e, 0x6d +0x13da,
0x86 with op +0x11c0 == 4 -> +0x1744; other ops NULL. With -1 the static 2992 and combo 886 are hidden and the tree and the five
buttons move up by (tree top - combo top); then CResizer::Init.
PreTranslateMessage FUN_180208090 (vtable[69], R l.7582): tooltip relay; Enter / Esc go to the label edit control while one is open.

### 2.3 Message map (0x180d2bc10, msgmap_180d2bc10.txt)

| message | handler | what |
|---|---|---|
| WM_COMMAND 25384 / 25229 / 25226 / 25227 / 25228 / 1 | above | buttons |
| WM_COMMAND 10-27 | section 3 | context menu |
| WM_COMMAND 2992 | 0x180207ca0 = `ret` | nothing |
| TVN_SELCHANGEDA (-402) | 0x1802075d0: *pResult = 0; FUN_1802112f0(dlg, itemNew.hItem) | click selection (2.5) |
| TVN_SELCHANGINGA (-401) | FUN_1802075e0 (R l.7251) | with Ctrl / Shift down: refuses (1) a selection mixing chain-level and solid sub-items, or sub-items of different chains |
| TVN_ITEMEXPANDINGA (-405) | FUN_180207070 (R l.7013) | refuses expand/collapse with Shift / Ctrl, and collapse of a kind-2 item whose toolpath can roll (sld_can_roll_toolp) |
| TVN_ITEMEXPANDEDA (-406) | 0x180207060 = `ret` | nothing |
| TVN_KEYDOWN (-412) | FUN_180207120 (R l.7052) | **Insert (0x2d) = Add chain, Delete (0x2e) = Delete chain** |
| TVN_BEGINDRAGA (-407) | FUN_180205d20 (R l.6348) | drag start (2.6) |
| WM_MOUSEMOVE / WM_LBUTTONUP | FUN_180207250 / FUN_180207170 (R l.7107 / 7072) | drag / drop |
| TVN_ENDLABELEDITA (-411) | FUN_180206890 (R l.6729) | Rename (id 24) end |
| WM_CONTEXTMENU | FUN_180206020 (R l.6473) | section 3 |
| WM_CLOSE | FUN_180205fc0 (R l.6455) | section 5 |
| WM_USER+10 (0x40a) | FUN_180201360 (R l.3499) | deferred action DAT_1813c4e94: 1 OK, 2 OnCancel, 3 select-from-graphics, 4 up, 5 down, 6 visible, 7 after |

Every button / OK / close first checks +0x6a89: while "select from graphics" runs it posts 0x8029 (ends the pick), stores its code in
DAT_1813c4e94 and posts WM_USER+10 to itself, so the action runs after the pick loop unwinds.

### 2.4 Filling the tree: FUN_180205020(dlg, keep) (R l.5858-5925)

1. FUN_180201cf0 (closed-only check, R l.3946: with +0x1550, list_op_get_chains(op, 0xff) and FUN_180201b70(chains, 1) = post_warning
   **4263 "All selected chains must be closed."** when a chain is open (CHAIN +8 == 0) and not a point chain - a warning only);
   FUN_180201c00 frees every item's data (FUN_180202f30: solid toolpath unroll / lathe display clear); DeleteAllItems.
2. keep == 0: the insert arrow first.
3. get_ent_assoc over cur_op_ptr's associated records: every **chain header** (kind +0x90 == 6) of this op (+0x68 == op id) whose role
   (+0xe0) == role, or any role when role == 0xff: FUN_180204e70 (R l.5779) says "solid chain" when the header's first record
   (header +0x80) has +0x74 == 0x10000 -> FUN_180200d90 (kind 2 + its children, FUN_180200540 CChainMgr::AddSolidChildrenToTree),
   else FUN_1801ff600 (kind 1). Each goes after FUN_1802038e0 (R l.5150) = the last root item whose number (+0x14) <= its number, i.e.
   the tree is ordered by chain number. keep > 0: the arrow goes after the item inserted when the root count reaches keep.
4. keep == -1 (or not placed): the arrow last.
5. **FUN_1802096d0** (R l.8508-8685) renumbers: root items in tree order get numbers base + 1, base + 2, .. (base = DAT_1813c4e9c when
   role != 0xff, else 0), stored in item +0x14; a header whose +0x98 differs gets the new number and rewrite_ent_assoc, and so do its
   following records (+0x9c of them; FUN_180223160 filters the record kind; +0x68 op id and the old number must match). Any change:
   **op +0x94 = 1** and the op record rewritten. So the database chain order always follows the tree order.
6. FUN_180210560(dlg, 0, 0) (R l.13475): EraseArrows, then per root item: kind 2 -> FUN_180203190 (solid loop / face / edge arrows),
   kind 1 -> DrawChainArrow(header, 1, 1) (start arrow) and, when header +0xa1 (closed) == 0, DrawChainArrow(header, 1, 0) (end arrow).

Chain header record fields used (ent offsets; the port writes the same, viewer/mcam_saveops.c l.2905-2909): +0x68 op id, +0x80 first
entity record eptr, +0x90 kind 6, +0x98 chain number, +0x9c entity count, +0xa1 closed, **+0xa2 a flag that disables Reverse /
Start point / Change at point (meaning NOT DECODED)**, +0xa4 name (40 chars), +0xe0 role. Entity records: kind 7, +0x74 0x10000 =
solid, +0x80 the entity eptr, +0x98 chain number.

### 2.5 Selection (CChainMgr::ourSelectItem FUN_18020f4a0, R l.12806; FUN_1802112f0, R l.14002)

The tree is multi-select by hand: item +0x10 = selected, +0x6880 = count, the item image moves to the "selected" one (+1) and back.
Plain click: clear all (FUN_180211240) and the highlight set, select the item. Ctrl: toggle. Shift: range from the anchor +0x6878
(FUN_1802102a0). Selecting a kind-1 chain redraws its entities in select_color and puts them in the set DAT_1813c77e8
(FUN_180219760(header, 0, 1, 0), O l.116-338: draws the chain's records trimmed to the partial start / end t, draw_chn_ent);
deselect draws them in tp_linear_color. Kind 2..8: solid highlights (ps_hilight_edges / sld_hilight_loop). Then repaint_graphics.

### 2.6 Insert arrow and drag & drop

- Insert arrow = the root item with no data (FUN_180203c30 finds it). Position (FUN_180203850, R l.5119) = its 1-based root index
  = the number the next added chain gets. Up (25229): re-inserted after the item two before it (FUN_180203d70; none -> first);
  Down (25226): after the item after it (FUN_180203cd0; none -> last); Visible (25227): TVM_ENSUREVISIBLE; After item (25228): after
  the caret item (if it has data). Each re-inserts with FUN_1801fffe0 and ensures it visible (R l.6899-7012).
- Drag (FUN_180205d20): only a selected item (TVM_SELECTITEM 9 test); drag image = CreateDragImage for one item, image list 5532 for
  several; cursor IDC_NO until over a valid target. FUN_180201200 (R l.3437): valid when the target is of the same level (chain vs
  solid sub-item), not inside a linked-edges group, not one of the dragged items, and (sub-items) has the same parent. Hovering:
  the target is drop-highlighted (TVGN_DROPHILITE) and +0x6870 picks before / after (cursor 0x6288 / 0x6287); hovering the tree
  edges scrolls by 10 px. Drop (FUN_180207170): chain level -> **FUN_1802059a0** (R l.6222-6324): each dragged item is
  deleted and re-inserted (same text / images / data, expansion kept, solid children rebuilt) after the target (or before it:
  after its previous sibling / first), then FUN_1802096d0 renumbers the database (2.4 step 5); +0x6872 = 1. Sub-items -> FUN_180205240
  (solid order, NOT DECODED in detail).

## 3. The context menu

Built once (FUN_1802042f0, R l.5563-5766; string ids from disasm_menu_and_draw.asm 180204337-180204dee), shown at the cursor by
WM_CONTEXTMENU FUN_180206020 (R l.6473-6727) only for the tree and not while dragging. First the item under the cursor becomes the
selection (TVM_HITTEST; the caret item -> FUN_1802112f0 click logic, another item -> TVM_SELECTITEM).

| order | id | text (string) | built when | greyed when (FUN_180206020) | handler (msgmap) |
|---|---|---|---|---|---|
| 1 | 10 | &Add chain (4245) | always | a linked-edges child is selected | FUN_1802004d0 |
| 2 | 11 | C&hange side (4249) | always | never | FUN_180201430 |
| 3 | 12 | Rechain al&l (4253) | always | never | FUN_1802081c0 |
| 4 | 13 | Res&ync all (4254) | always | the op has no sync mode (+0x6920 < 0) | **none in CChainMgr's map** |
| 5 | 27 | Reverse chains order (117) | always | fewer than 2 chains (kind-1 roots + children of kind-2) | FUN_18020a010 |
| 6 | 14 | &Sort options... (4273) | always | never | FUN_18020bf70 |
| 7 | 17 | Analy&ze chains (4255) | always | never | FUN_180201140 |
| - | separator | | | | |
| 8 | 15 | &Delete chain (4246) | always | nothing selected | FUN_180201e30 |
| - | separator | | | | |
| 9 | 16 | Rechain sin&gle (4252) | always | selected count != 1, or a linked-edges child | FUN_180208150 |
| 10 | 19 | Re&verse chain (4247) | always | see below | FUN_1802099e0 |
| 11 | 20 | Start &point (4248) | always | see below | FUN_180201770 |
| 12 | 21 | &Edit tabs (4266) | GetProdEnableBits & (0x10 / 0x40 / 8 / 0x100) | see below | FUN_180203440 |
| - | separator | | | | |
| 13 | 18 | Cha&nge at point... (4250) | always | see below | FUN_180201590 |
| 14 | 25 | Multi-Select (4243), checked = multi_select_mode | GetProdEnableBits & 0x10 (LoadChangeAtPointSettings first) | not a contour op (and opcode != 0x3d) | FUN_180205cd0 |
| 15 | 26 | Reset Chain (4244) | GetProdEnableBits & 0x10 | see below | FUN_1802093b0 |
| - | separator | | | | |
| 16 | 24 | Rena&me (4251) | always | selected count != 1 | FUN_180201730 |

Ids 22 (FUN_180201a60, wire Change Thread/Cut, string 4265 "Change &Thread/Cut" exists) and 23 (FUN_180203700, "Entity properties"
4272) are in the message map but not in the menu. GetProdEnableBits bits: meaning NOT DECODED (the port takes 0x10 as off, formats/
remachining notes); bit 0x10 selects the `w*` (wire) variants everywhere below.

Enable rules in detail (R l.6528-6725): with exactly one item selected and a data item:
- kind 7 "empty": jumps to the EnableMenuItem block with the initial values (R l.6562 -> l.6683): only Add chain, Multi-Select and
  the never-greyed items (11 / 12 / 14 / 17) stay enabled, Reverse chains order by its count.
- solid sub-item (kinds 3..6, 8): Change at point enabled for kinds 3-5; Start point enabled only for kind 5 with item +0x30 == 0;
  Reset chain (0x10) enabled when sld_get_num_sldChgAtPt(item +0x38) >= 1.
- kind 1 / 2 with header +0xa2 == 0, op not synced, kind 1: Change at point and Start point enabled; Edit tabs enabled when the
  product bits allow and opcode is 1, 0x85 or 0x4a and product_level_ok_no_warn(4) (or (1) with bit 0x10). (Bit 0x10: Reset chain from
  the op's kind-7 wire change points, R l.6578-6610.)
- then: op_is_contour(op) false and opcode != 0x3d -> Change at point and Multi-Select greyed.
- Reverse chain: enabled when some selected item is a solid sub-item, or a chain-level item has header +0xa2 == 0 and the op is not
  synced; greyed when a linked-edges child is selected.

### 3.1 Handlers, step by step

Common wrapper: **FUN_18020f190(dlg, hide, a, b, c)** (C l.1448-1484): hide=1 -> ShowWindow(SW_HIDE), +0x6a88 = 1, b -> FUN_180203820
(ps_reset_all_hilights, EraseArrows(false), update_graphics), a -> FUN_180211170 (unroll solid toolpaths), b -> arrows redrawn, c ->
DAT_1813c4e92 = 1; hide=0 -> b: FUN_180203820 + arrows (FUN_180210560), DAT_1813c4e92 = 0, ShowWindow(SW_SHOW), +0x6a88 = 0; both end in
close_solid_chains_temp_file. (Some call sites show fewer arguments in the decompile; the missing ones are NOT DECODED.)

- **10 Add chain** FUN_1802004d0 (R l.2875): caret item is a solid sub-item -> FUN_1801feb50 (CChainMgr::AddAChild, R l.1865-2288:
  solid edge / face / loop picking into a solid chain, SetSolidChainingUseFace; detail NOT DECODED); else **FUN_1801fe6c0** (R l.1721-1863):
  1. pos = insert-arrow position; FUN_18020bd90 (sync mode). Sync mode 5 / 6 (Manual, Manual/density) -> post_warning **4257 "Chains have
     been manually synced.  Use the "rechain all" option."**, return.
  2. hide (FUN_18020f190(1,1)).
  3. Not synced (-1): mill / wire op -> sld_init_solid_chains_selection(); lathe op -> sld_init_solid_lathe_chains_selection(active
     view 3, its origin); lathe (opcode != 0xd5): chain_mode_default swapped with chain_mode_default_lathe for the pick.
     `chain_it_point(4236 "Add Chain:", &new)`. If pos <= op +0x8c: every header (kind 6) and kind-7 record of the role with number >= pos
     gets number + (count of new chains), rewrite_ent_assoc. closed_only and an open chain -> 4263 and the new chains are dropped
     (free_chains). sld_chains_to_toolp_op; **save_chain(new, pos, 1, "", NULL, role, &ok, 0)**.
  4. Synced (mode 0-4): chains_from_db(role, &old); g_chain_sync_mode = mode; chain_it_sync(NULL, &new); closed-only check as above;
     no new -> nothing; no old -> all = new; else append_chains(&old, new), resync_chains(&all, mode) (non-zero = failure: skip);
     the op's sync short = mode; **replace_op_chain(op, all, role, 1, &ok)** (new chains appended at the end, the arrow ignored).
  5. free, refill (FUN_180205020(-1)), the arrow moved after root item pos (FUN_1802039a0), show.
  Then update_graphics(1, 1).
- **11 Change side** FUN_180201430 (R l.3545-3647): hide; **op +0x56a = !op +0x56a** (the compensation direction, viewer/lathe_tool.c
  l.472); **op +0x94 = 1**; rewrite the op record; arrows; show; FUN_180210420 (re-highlight selected chains).
- **12 Rechain all** FUN_1802081c0 (R l.7641-7695): hide; removes the GrTemp draw func; tp_get_all(op) (the old records, for names);
  **chain_redo(opcode, role, &ok)** (N l.320-445): bit 0x10 + change-at-point data -> yes/no 4239 (title 5438); not lathe: synced with
  mode != 0 -> chain_it_sync, else sld_init_solid_chains_selection + chain_it_point(4236); lathe -> GetValidLatheChain; chains picked ->
  **delete_op_chain(op, role)** + **save_chain(chains, 0, 1, "", NULL, role, &ok, 0)** (+ bit 0x10 thread/cut points;
  update_quick_finish_chains for lathe). ok: synced op gets g_chain_sync_mode (SetOperation if changed) and
  **chain_replace_names(op, old records)** (the old names carried over); refill keeping the arrow. GrTemp func re-added; show.
- **13 Resync all**: no handler in CChainMgr's map (WM_COMMAND 13 falls to MCDialog::OnCmdMsg) - NOT DECODED.
- **27 Reverse chains order** FUN_18020a010 (R l.8936-9144): moves root item i (i = 1..n-1) before the first root item through
  FUN_1802059a0 (= reversed order, database renumbered); then inside each kind-2 item reverses its children the same way
  (FUN_180205240) and restores its expansion.
- **14 Sort options...** FUN_18020bf70 (R l.10506-10688): hide; sld_reset_toolp_assignment on kind-2 items; chains_from_db(role);
  snapshot cur_op; chain_sort_options_assoc(1); **run_chain_sort_dlg**; OK -> sort_chains(&chains); chain_sort_options_assoc(0); op
  changed (memcmp 0x28d0) -> op record rewritten (no +0x94 write here); **replace_op_chain(op, chains, role, 1, ..) always** (also
  after Cancel); refill; show. (The sort dialog itself: NOT DECODED here.)
- **17 Analyze chains** FUN_180201140 (R l.3402): hide; list_op_get_chains(op, 0xff); **analyze_chain(dlg, chains)**; show; arrows.
  (analyze_chain: NOT DECODED here.)
- **15 Delete chain** FUN_180201e30 (R l.4001): first selected is a solid sub-item -> FUN_180201fd0 (R l.4072-4721, solid parts; NOT
  DECODED); else **FUN_180201e80** (R l.4023-4070): hide; for every selected chain-level item: get the header,
  **delete_tp_chain(header, 1, NULL)**; refill keeping the arrow; +0x6872 = 1; show.
- **16 Rechain single** FUN_180208150 (R l.7615): forces chainSelectModeSingle = 1 for the call; solid sub-item -> FUN_180208a90
  (CChainMgr::RechainSelectedChild, NOT DECODED); else **FUN_180208930** (R l.7920-7970): hide; EraseArrows; DAT_1813c4e90 = 1 (the
  draw func stops drawing the op's chains); **chain_replace(header, role, &ok)**; ok -> +0x6872, refill keeping the arrow; show.
- **19 Reverse chain** FUN_1802099e0 (R l.8687): solid sub-items -> FUN_180209dd0 / FUN_18020a600 (NOT DECODED); a kind-2 item whose
  children include a linked-edges group -> its children through FUN_18020a600; else **FUN_180209c80** (R l.8800-8834): hide; for each
  selected chain-level item with header +0xa2 == 0 and the op not synced: **reverse_op_chain(&cur_op, 1, header)**, item eptr updated,
  kind 2 -> FUN_1802106e0 (children rebuilt); +0x6872; show. Then click-select again, re-highlight, arrows.
- **20 Start point** FUN_180201770 (R l.3725): chain-level -> **FUN_1802017c0** (R l.3747): hide; **move_chain_start(dlg, header, &ok)**;
  move_chain_start (mccore 0x180225de0, decomp/mccore_move_chain_start.c, 2026-12-18): a chain whose first record is from a solid
  (assoc kind 0x10000) is refused with only debug_str "cannot move st. pt. of chain from solid!" (l.133) - nothing changes; a wire
  chain runs the modeless mover **CChainStPt** (2026-12-18, mccore FUN_180213df0 ctor, template mccoreres 1072 "Chaining" 143 x 145 du:
  groups "Start" / "End", buttons 795 / 799 / 803 / 807 / 809, OK, Help; DAT_1813c7888; message map 0x180d2c880): MIN = 1 when the first
  record is kind 0x1a else 0, MAX = count - 1, S = MIN, E = MAX, SP / EP = header +0xd0 / +0xd8. 795 Move start backward
  (FUN_180214950): SP > 1e-12 -> SP = 0 only, else S - 1 if S > MIN else S = E. 799 forward (FUN_180214a50): S + 1 if S < E else S = MIN;
  SP = 0. 807 / 809 the same on E (FUN_180214380: E - 1 if S < E else E = MAX; FUN_180214480: E + 1 if E < MAX else E = S; EP = 0),
  disabled when header +0xa1 (closed) is set (FUN_180214ba0). 803 Move dynamic (FUN_180214240 -> FUN_180220db0, prompt 5437 "Position
  arrow and click to accept"; enabled when GetProdEnableBits & 0x10 is clear): every mouse event takes the nearest record curve within
  sel_dist (proj_2d_pt_to_curve) as S / SP and redraws the arrow, a click ends (accepted), Esc restores S / SP. Changed parameters are
  rewritten into the header at once. OK = vtable +0xd0 (FUN_1802140f0: post 0x8028 + DestroyWindow); Esc / close (vtable +0x310 =
  FUN_180214210 -> FUN_180214220): S = MIN, then the same close (E and the parameters kept). Tooltips 327 / 329 / 331 / 332 / 333,
  bitmaps 1071 / 1070 / 5705 (OnInitDialog FUN_180214570). The exit: S == MIN and E == MAX -> ok 0; else records S..E stored again in
  order, header +0x80 = record S, +0xd0 = SP, an open chain's count = E - S + 1, MIN..S-1 deleted (open) or appended (closed), E+1..MAX
  deleted, the tabs re-indexed; ok 1. Ported: core_ui cui_chainmgr.c (cm_sp_*), Qt chainmgrdlg.cpp ChainStPtDlg; scenes csp_*;
  ok -> item eptr = the rewritten header's, +0x6872; show. Kind 5 loop (one selected, +0x30 == 0) -> FUN_1802018c0:
  sld_show_loop_arrow + **sld_move_loop_start**, FUN_18020c250 (CChainMgr::UpdateSldData).
- **21 Edit tabs** FUN_180203440 (R l.4919-4982): Tabs off (op +0x1318; wire op +0x1579) -> run_tab_dlg_no_edit (mcmill
  0x180234390); Cancel -> stop; OK -> **op +0x94 = 1**, tabs on. Then for a selected kind-1 chain: hide, FUN_180221150(header, &ok)
  (the tab editor: NOT DECODED), item eptr updated, show.
- **18 Change at point...** FUN_180201590 (R l.3649-3705): kind 1 -> header into DAT_1813c4eb0 and PostMessage(0x8028, 0xc9): the
  chain_edit loop runs **change_at_pt** (C l.959-1358: select_ent on the chain, "Selected entity appears in chain N times. Which
  instance..." 4461-4463, get_b_int, rewrite_ent_assoc; NOT DECODED in detail) with the dialog hidden. Kinds 3-5 ->
  **sld_change_at_point**(kind, +0x20, +0x24, loop, &cur_op, &item +0x38) and UpdateSldData, re-highlight.
- **25 Multi-Select** FUN_180205cd0 (R l.6326): toggles multi_select_mode + menu check, SaveChangeAtPointSettings.
- **26 Reset Chain** FUN_1802093b0 (R l.8350): kind 1 -> FUN_18021f3e0 (O l.466-: yes/no 4899 "Delete all change at point data for this
  chain?" title 5438 "Change at Point", then set_wire_chg_pts(.., 0, 0, NULL) on each kind-7 record with change points); kinds 3-5 ->
  sld_delete_all_chgAtPt(item +0x38, &cur_op).
- **24 Rename** FUN_180201730 (R l.3707): TVM_EDITLABEL on the first selected item. End (TVN_ENDLABELEDIT FUN_180206890, R l.6729):
  empty text ignored; cut to 40 characters; item text set; chain level -> copied to **header +0xa4** (_mbsnbcpy_s 0x28) and
  rewrite_ent_assoc; sub-item -> item +0x34 = 1 and UpdateSldData of its parent.
- 22 (not in menu) FUN_180201a60: bit 0x10 only, kind 1: FUN_18021ed20 (change_thrd_cut, O l.339) thread / cut point.
- 23 (not in menu) FUN_180203700: post_warning "Sorry, but 'Entity properties' hasn't been implemented yet!" (literal), or 4209.

### 3.2 Select from graphics (25384, FUN_1802076c0, R l.7280-7466)

Fewer than 2 tree items: clear the selection and select the caret item. Otherwise: hide; clear the highlight set (saved copy);
prompt 4256 "Select a chain"; +0x6a89 = 1; loop select_ent(4209 "Select chain", mask 0x1008f, ..) until Esc / done: the op record
(kind any) with +0x6c == the picked entity's +0x34 and +0x68 == op id -> its header (+0xa0) -> the root item with that number is
selected (plain-click semantics) and made visible; set_clr_sel_bits(0, 4, 0, 4, 0x1f1fff); nothing found -> the old highlight set
restored; show.

## 4. Role argument

- DAT_1813c4e98 = role. 0xff: the tree lists every chain of the op (any +0xe0), numbering starts at 1, the draw func draws every chain
  record of the op. role r: OnInitDialog renumbers the other roles' chains 1..n first (FUN_180210840, op dirty if anything moved),
  the tree lists only headers with +0xe0 == r, numbered n+1.. (FUN_1802096d0), Add chain / Rechain all / Sort / Rechain single save
  with role r (save_chain(.., r, ..), chain_redo(.., r, ..), replace_op_chain(.., r, ..), chain_replace(.., r, ..)), and the draw func
  draws only records following a header of role r (O l.40-48).
- Analyze chains always takes role 0xff (list_op_get_chains(op, 0xff)), so does the closed-only check.
- mcmill's FUN_1802cddc0 does the same "other roles first" with ResequenceOtherChainTypes(role) before chaining a role (mcmill_all.c
  l.488662).

## 5. Closing

- OK FUN_180205f10 (R l.6427): returns while hidden; if the combo's selection != +0x6920 -> **FUN_180209430(dlg, sel)** (R l.8382):
  synced op only: g_chain_sync_mode = sel; tp_get_all (names); hide when sel > 4; **resync_op_chains(op, sel, &ok)**; ok ->
  chain_replace_names; refill. Then DestroyWindow (vtable +0xd0). The combo has no CBN_SELCHANGE handler: the mode applies at OK only.
- Esc = OnCancel FUN_180205ea0 (vtable[98], R l.6405) / WM_CLOSE FUN_180205fc0: DestroyWindow without the combo. Enter = OnOK
  FUN_1802075b0 (vtable[97]): EndDialog(1) unless hidden / picking.
- DestroyWindow override FUN_180203000 (vtable[26], R l.4769): ps_reset_all_hilights, EraseArrows(true), FUN_180201c00 (item data
  freed), FUN_180201cf0 (closed-only warning 4263 once more), **PostMessage(NULL, 0x8028, 200, 0)** -> the chain_edit loop deletes the
  dialog and returns; close_solid_chains_temp_file; MCDialog::DestroyWindow.
- There is no undo: every menu action writes the database at once (save_chain / replace_op_chain / delete_tp_chain / reverse_op_chain
  / rewrite_ent_assoc); Esc only drops a changed Sync Mode.
- Dirty: the dialog writes **op +0x94 = 1** itself in FUN_180210840 (role renumber), FUN_1802096d0 (renumber), Change side, and Edit
  tabs' enabling; delete_op_chain writes op +0x94 (the CONCAT14(1, ..) store at 0x181377aa0, N l.670) under a
  condition not traced; whether save_chain / replace_op_chain / delete_tp_chain / reverse_op_chain / chain_replace / move_chain_start
  mark the op dirty is NOT DECODED here. Nothing regenerates: the caller (EditSelectedGeometry2) only marks dependents
  (MarkDependentOps with op +0x94) - the toolpath shows dirty in the tree.

## 6. GrTemp draw func LAB_18020e800 (disasm_menu_and_draw.asm 18020e800-18020e832)

`if (DAT_1812d3c20) FUN_180220670(role = DAT_1813c4e98, mode = DAT_1813c4e92 ? 2 : 0, skip = DAT_1813c4e90, &set DAT_1813c77e8)`.
DAT_1812d3c20 is cleared while FUN_180203820 / DestroyWindow reset the highlights. FUN_180220670 (O l.1-114): walks the op's records
(+0x68 == op id, +0x74 != 0x10000: wire only); a header (kind 6 or 0x29) of the role (or any, 0xff) gives the current chain number;
each entity record (kind 7 or 0x2a) of that number: mode 2 -> all "selected" (and not drawn at all when skip = Rechain single is
running); else selected = its entity eptr (+0x80) is in the set. The entity is drawn with **draw_chn_ent(ent, select_color or
tp_linear_color, selected)** (mode 1 = draw_ent in its own colour: no caller passes 1). So while the manager is open every chain of the
role is drawn in the toolpath-linear colour and the tree-selected chains in the selection colour, on every repaint; arrows
(DrawChainArrow) come from FUN_180210560, not from the draw func.

## 7. The port (2026-12-09, branch hst-dialogs)

core_ui `cui_chainmgr.c` (state, rows, menu enable rules, actions; script steps cmgeom / cmrole / cm / cmclick / cmdrop / cmrename /
cmpick / cmdump) and Qt `chainmgrdlg.cpp` (template 2665 with the Sync Mode row hidden, the tree with the image list, the five bitmap
buttons, OK, Help greyed, the context menu, in-place Rename, drag & drop, Insert / Delete keys). Entry: the Toolpaths Manager's
Geometry row (Contour 1 / 0x82, Pocket 3 - chain_edit_closed unless type 0x13fa is 3 / 4 -, Face 0x66, Slot 0x69, 2D HST Peel), the
2D HST Chain geometry Select buttons of a role with chains (op dialog page and Chain Options dialog), Entry Motion Select... 3208.
The op's chains are `pending.chains` in chain-number order; a role's manager first moves the other roles' chains in front
(FUN_180210840). Chain names: `Chain.name` (header +0xa4) read from stored ops and written back (mcam_saveops.c; empty = "Chain n").
"+0xa2" = a point chain (decision DYN-V3). Change side = `pf_change_side` (record 0x5d2 as the op dialog's direction combo / Dynamic
Contour side). Graphics: the role's chains in tp_linear_color = config 5045 (as formats/mx_display.md 2 ports it), the selected
ones in the select colour, the start / end arrows (cui_chain.c chain_arrows). Greyed with the reason as tooltip: 13, 14, 16, 17, 18,
20, 21; 25 / 26 not built (GetProdEnableBits 0x10 off). Not listed: solid sub-items (kinds 3-8).

## 7a. What existed before the port

- No Chain Manager. The op tree's geometry row (viewer-qt/src/mainwindow.cpp l.1046) opens the 2D HST Chain Options
  (core_ui cui_hstchopt.c hco_geom_open) or the Drill Point Manager (cui_drillpm.c); the 2D HST role Select buttons are greyed when
  the role has chains (cui_opdlg.c l.2774 hst_push_live), Entry Motion Select... greyed (cui_opdlg.c l.2831).
- Chaining: cui_chain.c (Chaining dialog, chain_it_point-like flow, sync modes cfg_sync_mode / sync_auto / sync_manual, hst_chsel_begin /
  hst_chsel_ok = FUN_1802cddc0 + save_chain(role)); role removal = cui_opdlg.c hst_push (delete_op_chain(op, role)).
- Data: `Chain` (viewer/cam2d.h l.13-35: ent / rev / closed / role / avoid / solid_idn / partial / cut0 / cut1 / pick_t / sync nodes);
  no chain name (mcam_saveops.c l.2909 writes "Chain n" / "Solid Chain n" from the index), no +0xa2 flag; op->chains order = chain
  number. Reverse inner chains / start at point exist only as Chaining options (cam_chain_reverse_inner, cam_chain_start_at_point).
- Not ported: change_at_pt, tabs editor (FUN_180221150), analyze_chain, run_chain_sort_dlg / sort_chains, chain_replace,
  reverse_op_chain, resync_op_chains / chain_replace_names, DrawChainArrow, draw_chn_ent colours (move_chain_start: ported 2026-12-18).

## NOT DECODED

1. Menu id 13 "Resync all": no handler in CChainMgr's message map; MCDialog's map not checked.
2. Chain header +0xa2 (disables Reverse / Start point / Change at point / reverse_op_chain).
3. chain_regen_op's rules (C l.238-870) - what is repaired / re-saved on open.
4. The solid-chain parts: AddAChild FUN_1801feb50, solid Delete FUN_180201fd0, RechainSelectedChild FUN_180208a90, RechainAllSolid
   FUN_180208350 (no caller found in R), solid reverse FUN_180209dd0 / FUN_18020a600, FUN_180205240 (sub-item drop), UpdateSldData
   FUN_18020c250, AddSolidChildrenToTree FUN_180200540, FUN_1802002a0's loop / partial-loop choice, FUN_180203190 (solid arrows).
5. Internals of the mccore calls: save_chain, replace_op_chain, delete_tp_chain, reverse_op_chain, chain_replace,
   resync_op_chains, chain_replace_names, analyze_chain, run_chain_sort_dlg / sort_chains / chain_sort_options_assoc, change_at_pt /
   wchange_at_pt, FUN_180221150 (tab editing), FUN_18021ed20, DrawChainArrow; which of them set op +0x94, and the exact condition in
   delete_op_chain.
6. GetProdEnableBits bits 0x10 / 0x40 / 8 / 0x100 and product_level_ok_no_warn(4 / 1) meanings (gate Edit tabs, Multi-Select, Reset
   Chain, the w* variants).
7. Arguments FUN_18020f190 gets at the call sites where the decompile shows only 2-3 (R: 19 such calls).
8. The record filter FUN_180223160 in the renumber walk; the record kinds 0x29 / 0x2a the draw func also accepts.
9. +0x6872 "modified": written by edits, no reader found in R (DAT_1813c4ea0 is deleted on close).
10. Help (id 9) behaviour (MCDialog) and the Help topic.
11. Cursors 0x6287 / 0x6288 images (MainApp resources, not extracted).

## Port plan

| piece | the core needs |
|---|---|
| open (chain_edit(role), chain_edit_closed) | `cui_chainmgr.c`: modeless panel state (role, closed_only, sync mode from the op's sync short = op_is_synced table 2.2), opened from the op-tree geometry row for the EditSelectedGeometry2 opcode list, from the 2D HST Select buttons (role 0/4/5/6/7) and Entry Motion Select... (role 5); on open renumber the other roles first (FUN_180210840) |
| tree model | rows = the op's chains of the role in chain order (op->chains order), text = a new `Chain.name` (default "Chain n" / "Solid Chain n" as mcam_saveops.c), icons 0/1 wire, 2/3 solid (imagelist_strip.png), plus the insert-arrow row; multi-select with Ctrl / Shift; renumber = op->chains order |
| buttons | select-from-graphics (pick an entity -> select its chain), arrow up / down / visible / after item |
| Add chain / Insert key | run the existing Chaining flow (cui_chain.c, prompt 4236) and insert the new chains at the arrow position with the role; synced ops: sync chaining + append + resync; refuse in Manual / Manual-density (4257); closed-only check 4263 |
| Delete / Delete key | remove selected chains |
| Rechain all / single | chain_redo / chain_replace: re-chain and replace (names carried over) - needs chain_replace decoded |
| Reverse chain / Reverse chains order / drag & drop / Rename | reverse Chain (ent order + rev flags; reverse_op_chain NOT DECODED for partial / cut0 / cut1), reorder op->chains, name field |
| Change side | toggle the op's comp direction (op +0x56a) and mark dirty |
| Start point | PORTED 2026-12-18 (3.1 "20 Start point": the CChainStPt mover) |
| Change at point / Edit tabs / Analyze / Sort options | each needs its own decode (NOT DECODED list) - grey them until then |
| Sync Mode combo | 4200-4206; applied at OK through resync_op_chains (cui_chain.c sync code) |
| graphics | while open: draw the role's chain entities in tp_linear_color, selected ones in select_color; start arrow per chain, end arrow for open chains |
| close | OK / Esc / close box; op dirty when chains changed (EditSelectedGeometry2's MarkDependentOps path already exists in the op tree code) |
