# A new operation's default tool (Mastercam 2017 InitOperation)

User decision X9F-6 (b), 2026-12-06: decode the open items of formats/x9_contour_flow_compare.md "Default tool", then port rules 1
and 2 together. Branch deftool. Sources: decomp/mccore_ops.c (InitOperation @180046660), decomp/mccore_grpsettings.c
(default_ops_get @18004a600), decomp/mccore_tlserialize.c / mccore_tlmgr_slot.c (TlMgr), and functions decompiled this session with
tools/ghidra_scripts/DecompAt.java / DisasmAt.java on ~/mastercam-re/ghidra_core (addresses below are mccore.dll image addresses).

## 1. The three open items

### 1.1 What rule 1's slot is matched against
- InitOperation l.2124-2127: tool system vtable +0x30 (ToolSystem vftable 0x180e600b8 slot 6, FUN_180a9b380) with op +0x544.
  FUN_180a9b380: vtable +0x210 (FUN_180a9b8a0, called with mill = 1) = `TlMgr::IDBySlot(slot)` on the part's TlMgr
  (vtable +0x1c8 = PartToolMgr (+0x28) vfunc +0x90); then FUN_180504ef0 = the lookup of that TlID in the TlMgr +0x50 map (found and
  a TlAssembly -> true). `TlMgr::IDBySlot` (0x180742620, decomp/mccore_tlmgr_slot.c l.3-84): the first assembly in GetAssemblies
  order whose `TlObject::GetSlot` equals the slot; none -> the null TlID (DAT_180e8efe0), which the map does not hold.
- So op +0x544 is matched against **the part assemblies' TlMgr slots** (the slot table, part_tools.md 1.1; op +0x544 = record
  +0x5ac = the slot, list_op_by_tl). But the number it holds there is **not the defaults file's**: default_ops_get (l.4930-5047)
  replaces it before InitOperation looks:
  - tool system +0x158 (FUN_180a9ae20) = the part's `TlMgr::FindId(op_tool_info const &, long machine group)` (0x18073f360,
    decomp/mccore_tlserialize.c l.4230; compares at asm 0x18073f4e0-0x18073f5b0) on the defaults op's tool block (op +0x2e0) and
    the op's machine group (OMgetGrpMachineGroup of the default operation group): the first assembly in GetAssemblies order with
    a main tool, of that machine group (0 = any; TlAssembly::GetMachineGroup), whose main tool's `GetOpToolInfo` (TlToolEndmill
    vtable +0xa8 = 0x1807677b0) has the same IsMetric (+0x258), type (+4), radius type (+6), flutes (+0x52), D (+8) and corner
    radius (+0x10) within `tol` (|d| <= tol), for types 4 / 5 / 24 the same +0x18 and for types 12 / 16 / 17 / 21 (mask 0x231000)
    the same +0x20.
  - found: the op's tool block (op +0x2e0, 0x288 bytes) = that tool's GetOpToolInfo, so op +0x544 (block +0x264) = **that part
    tool's slot**; its feed / plunge / retract / rpm (+0x310 / +0x318 / +0x320 / +0x328) and +0x330 are put back to the defaults
    op's; the assembly ID goes to op +0x1198 (TlID -> GUID) and the holder to +0x11a8.
  - not found: tool system +0x250 (FUN_180a9c600 -> PartToolMgr vfunc +0x78 = FUN_180ab35c0) on the slot with mill = !op_is_lathe:
    for a mill op the search starts at 1 and takes the first slot not in the slot map that FUN_180ab4ea0 accepts - **the part's
    lowest free slot**; op +0x544 = it, op +0x1198..+0x11a8 = 0.
- Hence InitOperation's slot lookup finds the tool default_ops_get matched (the same assembly by its slot) or nothing (a free slot).
  Rule 1 = "the part tool equal to the defaults op's tool", not "the part tool in the defaults op's slot".
- InitOperation l.1993-2081 (no op copied from a previous op, a milling op, a milling op of the active machine group already in the
  op list): the same +0x30 lookup on op +0x544, with is_mill_tool(op +0x2e4), assigned through +0x118 - the same tool as rule 1.

### 1.2 The order of TlMgr::GetAssemblies
- `TlMgr::GetAssemblies` (0x180741a10) = FUN_180731900: the TlMgr +0x50 tree walked from its first node by in-order successor
  (the `+0x19` is-nil tests), keeping the objects `__RTDynamicCast` to TlAssembly. FUN_180504ef0 finds keys in the same tree with
  `TlID::operator<`, so the tree is a `std::map<TlID, ...>` and GetAssemblies returns the assemblies **in TlID::operator< order of
  their IDs**: Data1 (u32), Data2 (u16), Data3 (u16), then the 8 Data4 bytes (tlcore 0x180004741; part_tools.md 10.1 - the order
  the part archive's item list is stored in, checked on 24 files).
- Every search here walks this order: FindId(op_tool_info) (rule 1), FindId(TpToolSearchParams) (rule 2), IDBySlot, and rule 3
  (tool system +0x40 = FUN_180a9ba20 = GetAssemblies). It is neither the slot order nor the TL_ID record order of the file.
- An assembly made when the part loads from a TL_ID record without one (TlMgr::Add, formats/mcam_write.md "How a tool gets into
  the part's TlMgr on load") or added to the part gets a new TlObject ID (a v4 GUID, part_tools.md 10.1 `new_guid`): its place
  in the order is not known before (DT-2).

### 1.3 The retry's radius -1
- FUN_18004bcf0 (rule 2) fills TpToolSearchParams: +8 machine group, +0xc / +0x10 = -1, +0x14 type, +0x18 = op +0x2e8 (D),
  +0x20 = -1.0, +0x28 = op +0x2f0 (corner radius), +0x30 = -1, +0x38 = -1.0, +0x40 = 0, +0x48 / +0x50 / +0x58 = -1.0, +0x60 / +0x61
  = 1 / 0 metric, 0 / 1 inch (IsMetric), +0x62 = -1, +0x68 = tol, +0x70 = 1; no find -> +0x18 = +0x28 = -1.0 and FindId again.
- FindId (0x18073fda0) radius test, asm 0x18073ffb4-0x18073ffd9 (xmm8 = 0.0 from `XORPS XMM8,XMM8` at 0x18073fe45, xmm6 = |tol|):
  `|q - 0| < |tol|` passes; else `|q - r| < |tol|` passes (r = the tool's op_tool_info +0x10); else the assembly is skipped. The D
  test (0x18073ff46-0x18073ff64) is skipped when q < 0; the radius test has no such skip.
- So the retry with -1: the D is not tested, and the radius test passes only a tool whose corner radius is within tol of -1.
  **Decoded: the retry cannot match a tool with a corner radius >= 0** (none of the corpus tools has a negative one). Ported as
  decoded (it changes nothing in practice). A first search with q = 0 (a flat end mill, drill opcodes: +0x2f0 = 0) passes any
  corner radius.

## 2. The rules, as ported
InitOperation's tail (decomp/mccore_ops.c l.2123-2380), for the new op made from the defaults file's op (default_ops_get, the
source of a new op here: cui_ops.c pp_seed_params / cam_defaults):
1. **default_ops_get's match** (1.1): the part tool equal to the defaults op's tool. `cam_default_tool` rule 1.
2. **FUN_18004bcf0** (0x18004bcf0) when rule 1 found nothing: nothing when the part has no tools (tool system +0x120 =
   FUN_180a9bec0: no mill and no lathe tool IDs); the type by opcode - 1, 3, 0x12, 0x33-0x35, 0x69, 0x85, every other opcode
   < 0x37, and 100..200: 10 then correct_mill_type (0x18052c930: ball 11 with r := D / 2 when D - tol <= 2 r, bull 19 when r > tol,
   else flat 10); 2 and 0x37-0x39: drill 3 with radius 0; 0x87: 14; 0x132: 20 with radius 0; other opcodes (0x3a..99, > 200): no
   search. FindId (0x18073fda0, compares at asm 0x18073fe50-0x1807400ac): the first assembly in GetAssemblies order with a main tool,
   `+8 > 0 || GetMachineGroup != 9999`, `+8 <= 0 || op_tool_info +0x274 == +8`, type ==, |D - d| < tol (D >= 0), the radius test
   (1.3), IsMetric as the part's units, and for types 4 / 5 / 24 `|-1 - (+0x18)| < tol` (+0x38 = -1; never these types here).
   Found: assigned (tool system +0x118). `cam_default_tool` rule 2.
3. **The first part tool that fits** (l.2172-2300), only when GetProdEnableBits & 0x40 is clear (not a router group: product_number,
   cui_grpprops.c mg_first_op), the op still has no tool and the part has tools: GetAssemblies order, a main tool, the assembly's
   machine group == the active machine group's id (OMgetActiveMachineGroup), op_is_mill -> is_mill_tool, op_is_drill ->
   is_drill_tool. `cam_default_tool_fit` (before: the part's TL_ID order, any machine group, routers too).
4. None: op +0x544 = 0, +0x53c = -1 (l.2368-2374); OK gives mccoreres 3837 (unchanged).

Code: viewer/cam_fileop.c `cam_tool_order` / `cam_default_tool` / `cam_default_tool_fit`, called by core_ui cui_ops.c open_params;
the part's assembly ID and machine groups per tool (Tool.asm_id / asm_mgroup / tool_mgroup) from part_tools.c fill (TlAssembly
TlObject ID, TlAssembly +0x4c, TlTool +0x138); kept by slot when a project's tool list replaces the part's (cui_doc.c); cleared on a
tool added to the part (cui_toolpage.c). The part tool's op_tool_info fields are the Tool's (type, D, corner radius, flutes,
IsMetric) and the stored block's (+6, +0x18, +0x20) - TlTool::GetOpToolInfo starts from that block (mcam_write.md).
`cam_cli PART deftool [router]`: per op type the tool before (rule 3 alone, the part's order) and now, and the GetAssemblies order.

## 3. Not ported / not decoded
- **The previous op as the source (config 17028 = y)**: ported (DT-1 answered (a), section 6; DT-4 answered (a), section 7).
  Left: the 3D ops and Engrave (DT-3 answered: later, with the 3D work).
- **Tools without TlMgr data** (no assembly ID: a TL_ID record without an archive entry, a tool added here): their place in
  GetAssemblies order and their machine groups are not known; ours puts them after the others, in the part's order, and does not
  test their machine group. DT-2 answered (a): kept so.
- What tool system +0x118 (FUN_180a96b50, the assignment) does to the op's feeds and speeds: NOT DECODED. default_ops_get keeps
  the defaults op's feed / plunge / retract / rpm when it finds its tool; ours (unchanged) takes the picked tool's
  (fs_from_source, GetFeedsAndSpeedsFromTool).
- GetProdEnableBits & 6 (default_ops_get, FUN_18004bcf0 return at once): meaning NOT DECODED, taken clear (as cui_toolpage.c).
- An active machine group id we do not know (F.grp_id 0): the machine group is not tested (Mastercam always has one here:
  SetDefaultOperationGroup / mg_first_op).
- Checking with Mastercam's code under tools/peloader: not done - InitOperation and the TlMgr searches need the loaded part's
  ToolSystem / PartToolMgr / TlMgr objects (shared_ptr graphs built by the archive reader), which peloader does not build.

## 4. Check on parts (`cam_cli PART deftool`, 2026-12-06)
The user's 17 parts (<user-parts>): every mill op type (Contour, Pocket, Face, Slot, Helix, Circle, Thread Mill, Dynamic,
Area, Dynamic Contour, Peel, OptiRough, Engrave: 13 types) changes in the same way per part, by rule 3's order; Drill changes once:

| part | before (part order) | now | rule |
|---|---|---|---|
| A001 | T4 1mm-2-flute-endmill | T3 3mm-3flute Flat Endmill-alu | 3 |
| BRACKET4, bracket4-dashed | T12 3. FLAT ENDMILL | T10 4 Chamfer Mill (first of machine group 3 by assembly ID) | 3 |
| buckle1 | T3 3mm Flat Endmill 2flute | T13 1.5 Flat Endmill | 3 |
| buckle1, Drill | none | T20 10. DRILL (= the defaults Drill op's tool) | 1 |
| buckle-v6 .. v12, v9-back, v10-back | T3 3mm-3flute Flat Endmill-alu | T2 6 Flat Endmill | 3 |
| NAKTO-BRAKE-BRACKET | T214 5. FLAT ENDMILL | T2 6 Flat Endmill (machine group 3; T13 is group 1) | 3 |
| test-cube-10mm, thread-test, tramming-rod | - | unchanged | |

Mastercam sample parts (<mastercam-samples>, 400 .mcam, 381 read): 22 parts change, rule 1 picks in 153 op
type rows and rule 2 in 26; 268 parts hold no tool. Examples: Benchmark 3_0 Pocket T269 5/16 bull -> T256 1/2 ball (rule 1, the
Mill_Inch Pocket op's tool); Handbook Vol. 1 BLOCK T1 3/4 flat -> T2 3/8 flat (rule 3); Handbook Vol. 3 TRIANGULAR MESH TOOLPATHS
T2 3/8 ball -> T1 1/2 bull 0.125 (rule 3).

## 5. Op scenes re-blessed (2026-12-06; only these, each a new op's default tool and what follows from it)
- BRACKET4 scenes (new 3D / solid ops; T12 3 mm flat -> T10 4 mm chamfer mill, rule 3 in GetAssemblies order, machine group 3):
  gen_arearough, gen_hstproject, gen_optirough (+ its .mcamui), gen_optirough_refuse, gen_radial, gen_raster, gen_scallop,
  gen_scallop3d, gen_sfcontour, gen_sfproject, gen_spiral, gen_srmpocket, gen_srparallel, gen_srpocket, gen_srpocket_refuse,
  gen_srproject, gen_waterline, op_keep_failed_3d (+ .mcamui), s4_boss, s4_boss_cancel, s4_selbar_check, s4_selbar_face,
  s4_selbar_reset, s4_solid_body, s4_solid_check_body, s4_solid_check_unsel_faces, s4_solid_drive_to_check, s4_solid_face,
  s4_solid_face_click. The lines that change: tool_choice, the dialog's tool / D / feeds / offsets and the values computed from the
  tool (OptiRough's stepdowns, s4_solid_face's move count).
- gen_ct_remach_prev (new part, two library tools added): the Contour T5 D20 -> T6 D10 (rule 1 / 2: the defaults Contour op's
  D10 flat end mill).
- op_sld_part_face (BRACKET4 + a 10 mm flat end mill added here): the Contour T12 -> T1885 FLAT END MILL - 10 (rule 1 / 2).
No stored op's NC changed: op suite 91/891 with the same failing set as rg_m37 after the bless.

## 6. The previous op as the source (DT-1, user decision 2026-12-06: port it)
Decoded from decomp/mccore_ops.c (InitOperation @180046660) and ~/mastercam-re/work/c3d_a045/lp.c (list_op_get_prev @1800be800):

**When.** Every mcmill command makes its op with init_operation (mccore_ops.c l.2689-2712: InitOperation(op, opcode, planes, 1,
-1 or the style, read defaults 0, ok); e.g. the Contour command mcmill_all.c l.50016, 2D High Speed l.306710 with the style).
l.330-336: redo_op_idn < 1 (a new op; Reload / RegenOp set it) and an active machine -> list_op_get_prev(copy, 0, opcode,
&local_d7c7, machine id, style); config 17028 = n (DAT_1812aceb0 = 0) -> local_d7c7 = 0; in_defaults_dlg -> 0 (l.396).

**Which op is "previous"** (lp.c l.375-535): of the main op list, the ops whose opcode (op +4) is the new op's exactly; for
opcode 0x84 also op +0x1654 (record 0x16bc) and for 0x86 op +0x11c0 (record 0x1228) equal to the style argument (`(ushort)bVar1
!= param_6` skips); whose root machine group (TpGrpList::RetrieveRootMachineGroup(op +0x28c)) is the active machine's id; of
those the one with the greatest op id (op +0: `*param_1 < *piVar11` keeps the higher). Not the op above the insert arrow, not the
last in the tree: the newest made. The whole op (0x28d0 bytes) is copied.

**What is copied, what is reset** (the mill branch, local_d7c2 = 0):
- l.553-1386: the copy is taken whole and the comment cleared (memset(op +6, 0, 0x78)) - the `default:` case (l.698), which the 2D opcodes
  take; the surface ops with a depth block also copy it (ManageSrfDepthsPtr::CopyDepths l.555-621) and opcode 0x84 its +0x1508
  buffer and the axis combination (l.623-697); opcodes 0xd6-0xec (l.750-1386) (multiaxis / misc) reset their own fields.
- l.1397-1403 (LAB_1800479d4): with the copy default_ops_get is not called (cVar13 = 0, local_d7c3 = 0), so the block of
  l.1635-1660 (sequence numbers op +0xfc / +0x100, op +0x930 .. +0x950, FUN_18004c890) does not run and rules 1 and 2 do not run.
- The tail, as for the defaults op: the NC name op +0x170 from the newest op of any opcode (l.1416-1430); op +0x56c from the
  control's comp settings (l.1471); the machine group op +0x28c; the new op id (l.1698), the opcode, op +0x7e / +0x28a = 0;
  init_operation_db; init_misc_values (l.1721); op +0x990 / +0xc1c / +0xb98 = 0, op +0xc17 = 1; a drill op op +0x568 = 4; the
  active planes (InitOperationViewsToActivePlanes l.1773); the machine group's modal heights from the last op of the list
  (LAB_180048cda, l.2086-2122: reached on this path too); op +0x540 = 1.
- The tool (l.2124-2127): the copied op +0x544 looked up in the part (tool system +0x30 -> TlMgr::IDBySlot, 1.1). Found: nothing
  else is done - the op keeps the copied tool block (op +0x2e0 .. +0x568) with its feeds and speeds. Not found and not a router
  group: rule 3 (l.2172+). Rules 1 and 2 need local_d7c3 (l.2144), which only default_ops_get sets.

**Ported** (core_ui cui_ops.c prev_op_copy / newest_op_of, open_params; cui_grpprops.c cui_mg_op_machine):
- with 17028 = y (the user's config; MCAMUI_TEST_CFG17028 in tests) the previous op is found as above among the stored ops (record
  opcode, the style bytes, the stored id) and the ops made here (save opcode, newer than every stored op in the order made; a dirty
  op as edited; the machine group of the op's toolpath group, an op whose group is not known is taken);
- its parameters (CamParams: an op made here its own, a stored op cam_op_from_file or its dirty edit) are the new op's, with the
  comment empty, the ours-only identity fields reset (stored id, make order, Tab Cutoff link, toolpath group) and the tab list
  emptied (tabs are saved with the chains); the active planes; its heights evaluated from its record at the new op's chain Z
  (heights_from_record, with the group's modal override; an op made here: the record its save writes, mcam_op_record_heights),
  and the Linking / Tool page switches from that record (+ an own op's Tool page patches). Facing without chains takes the stock
  boundary again; the contour command's variant is kept (as on the defaults path);
- the tool: the part tool of the copied op's slot (a stored op: record +0x5ac; an op made here: its tool, as its dialog finds it),
  its feeds kept; not in the part -> rule 3 (cam_default_tool_fit, not for a router group) with that tool's feeds;
- a stored source this program cannot read (cam_op_from_file refuses it): the new op is not made and the status line says why
  (as the Tab Cutoff op and the lathe ops do).
- the Tab Cutoff op's source (cutoff_source) now uses the same finder, so it also tests the machine group.

**After the chaining: get_chain_depth_op** (mccore 0x18089eb70, decomp/mccore_chain_depth_op.c, 2026-12-18): the chaining commands
(ctour_toolpaths decomp/mcmill_ctour.c l.550, face_assoc, pock_assoc, slotmill, the 2D High Speed / Blend chainers; decomp/mcmill_all.c
l.102541, 317187, 368461, 306322, 306350, 488680) run it on the new op: the first chain's start in op coordinates; an ABSOLUTE depth
(op +0x140 = record 0x1a8 off) becomes that Z (op +0x138); an absolute top of stock (op +0x288 off) is raised to calc_top_of_stock's
value (the stock's top; no stock: the chain's Z) when that is higher. Ported: cui_ops.c heights_from_record (hf_gcdo, set by
pp_seed_heights / prev_op_copy for those op types with a chain). Test: op scene gcdo_abs_depth.

**Not ported:** the NC name copy, init_misc_values, the tool change position, op +0x990 / +0xc1c / +0xb98 / +0xc17 (no fields
here; as for the Tab Cutoff op); the 3D ops and Engrave (DT-3). The record the new op is saved from: section 7 (DT-4).

**Check on parts** (`cam_cli PART deftool`, the "prev op" column: the stored op list_op_get_prev takes for each 2D op type, its
tool by slot, 2026-12-06). The user's parts: in every part with a stored op of the type, the new op's tool is now that op's tool
and differs from the defaults path's in 29 of 43 rows (16 parts) - e.g. BRACKET4 Face / Dynamic Mill T10 4 Chamfer Mill -> T12 3. FLAT
ENDMILL (ops 8 / 16), Thread Mill T10 -> T8 Thread Mill - 4.8 (op 19); buckle-v10 Contour T2 -> T3 (op 15); test-cube-10mm
Contour T3 -> T10 (op 4); A001 Contour T3 -> T4 (op 12); several Drill rows T- (none) -> the endmill the part's Drill op cuts
with. No source refused. Sample parts (381 read): 17 parts have such a source in 31 rows, 7 with another tool; 6 rows (Benchmark
4_0: 5 types, CHAIN BREAKER Contour) are refused because cam_op_from_file cannot read the source op (chains beyond its limits /
missing, a tool plane other than the system planes, no chains) - there the new op is not made.

**Op scenes after DT-1** (the second new op of a type in a scene now copies the first; only these re-blessed, stored ops' NC
unchanged - every NC diff starts after the new op's tool change):
- bracket_contour (BRACKET4: the new Contour copies stored op 21 - depth -4.5, depth cuts, tabs), gen_pock_remach_prev (the second
  Pocket copies the first: depth -5), gen_ct_remach_prev (the second Contour copies the first, tool T5 D20 kept: was T6 D10 by
  rule 1 / 2), op_sld_part_face (+ its NC / project: the Contour copies BRACKET4 op 21, T10 4 Chamfer Mill, was T1885),
  rt_b12_force_tc / rt_b12_force_tc_default (the second Contour carries the first one's Tool page record patches), rt_tabcut_sep_newest
  (+ NC: the second Contour copies the first one's Tabs / Tab Cutoff 3, so it is cut with tabs and gets its own Tab Cutoff op),
  dfl_widget (the second Contour copies the op kept by the first dialog's Cancel + keepOp, not the defaults just saved).
- dfl_save_new / dfl_backup_reset: run with MCAMUI_TEST_CFG17028=n (op_scenes.txt) so they keep testing a new op made from the
  saved defaults file; their goldens are unchanged.
- ss_part_link (solid suite: the BRACKET4 Contour copies stored op 21, depth -4.5 in the three dialogs).

## 7. The copied op's record (DT-4, user decision 2026-12-06: keep the source op's record)
InitOperation copies the previous op whole (0x28d0 bytes, section 6) and changes only what its tail resets, so the new op's
record is the source's but for those fields. Here:
- CamParams.src_op_id (cam2d.h; project key `P src_op_id`, written when not 0): the stored op the new op was copied from -
  prev_op_copy sets it to the stored source's id, or, for a source made here, to the stored op that one replaces (file_op_id) or was
  itself copied from (its src_op_id); 0 when the source was made here from the defaults file. The Tab Cutoff op's source
  (cutoff_source) sets it the same way.
- The save (mcam_saveops.c, from_src): a new op (file_op_id 0) of a 2D opcode with src_op_id starts from that op's full OP_ID
  record in the base part (opcode checked; a Tab Cutoff op: the contour it was made from), else from the defaults library's op as
  before. It is written as a new op (keep_seq 0: new id / idn / eptr / stamp, the comment, its place in the tree, program and
  sequence numbers, planes, holder +0x1210 = 0, dirty) and with InitOperation's resets on the copy (op +X = record +X + 0x68):
  op +0x28a = 0 (l.1701), op +0x540 = 1 (l.2124), op +0x990 = 0, op +0xc1c = 0, op +0xb98 = 0, op +0xc17 = 1 (l.1725-1728), a
  drill op op +0x568 = 4 (l.1755); every field CamParams holds is written from it as for any op.
- The heights of a source made here (prev_op_copy, grp_modal_record's predecessor): its record is the one its save starts from -
  the stored op it replaces or was copied from, else the defaults op.
- Not done (no field here, as before): init_misc_values (op +0x784 / +0x7b0 are the source's), the NC name copy.

**Checks (2026-12-06).** `cam_cli PART dt4copy IDS OUT` (ours, tests: each stored op made again as a copy - src_op_id, no
comment - generated and saved with the part) on the user's parts of section 4 (A001 12,13; BRACKET4 21,8,19,16; buckle-v10
15,16,10,2; buckle-v12 21,16,23; buckle-v8 40,41,42; NAKTO-BRAKE-BRACKET 5,2,3; test-cube-10mm 4,2; thread-test 3,4;
tramming-rod 5,3,1): every saved part reopens with the new ops (tools/mcam_ops.py), tools/tests/nci_save_check.py finds no op
that would open dirty, and each new op's record differs from its source's only in the header (eptr / stamp / idn), the id, the
tree place +0xe6..+0xef, the comment (cleared), the dirty flag +0xfc, the holder +0x1210, op +0x540 where it was not 1, and bytes of
the tool block (+0x3ad..+0x416, +0x458..+0x51b) that the save writes from the part tool (mcam_write.md: the op's block = the
TL_ID body but for bytes after string NULs; which of the two Mastercam keeps there is not checked).
- op_sld_part_face.op_sld_part_face.mcamui (DT-4): the project keeps the copied op's source, `P src_op_id 21`.
- Suites after DT-4 (vs rg_m37): fileop 205/205 identical; op 91/891, chain 0/130, solid 2/425, misc 5/171, tool 80/226 (the same
  failing sets); ui_text_check 36 identical; post_identity (master 4db2afeb vs deftool, GUI runs off: the old tree's Qt app was not
  built) 8750 / 8750 files and 10081 / 10081 runs identical.
