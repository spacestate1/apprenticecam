# A new Probe operation, the Mastercam side (2026-12-16, branch prb-op)

Follows probe.md 15.9 - 15.12 (the op record and its fill order), which it corrects where noted. The dumps made for this work lie with
the other ones in ~/mastercam-re/work/probe/dump/ (prbop_core_a.c, prbop_core_b.c, prbop_mc_a.c, prbop_mc_b.c). No Probe op made new by Mastercam 2017 exists here:
"stored" = the 13 rebuilds of the sample parts' Probe ops (tools/tests/probe_newop_rec_test.sh), made by Mastercam X9.
The menu item is live (PRB-8, user decision 2026-12-16); the Windows checks are still to be done. Enable rule: none of its own, OnRclick has no
EnableMenuItem for 33462 (0x82b6; decomp/opman_tree_all.c l.21140-21515); the item is in the Mill and Router popups only. The ribbon button
(Toolpaths > Utilities > Probe, Mill and Router; viewer/ui/layout.txt, function probe_interface) runs the same command.

## 1. Fields open in probe.md 15.10 - 15.12
| op + | result | source | stored |
|---|---|---|---|
| +0x94 dirty | cleared at the end of the op's regeneration (record +0xfc = 0), then UpdateListAndDB | mccore FUN_180103fb0, the end of bnci_section (decomp/mccore_filter.c l.3531-3563) | 13/13 (the saved record) |
| +0x80 / +0x84 | file positions of the op's NCI records -2 / -3; -1 at creation, given by the save | mcam_write.md | written by our save |
| +0xf0 | the edit count: a new op has 0, edit_operation makes it 1 (FUN_1800b7230; it clears +0x9c) | decomp/mccore_edit_operation.c l.2708-2766, decomp/xformop/xform_assoc.c l.8199 | Ex2 ops 9 and 10 hold 1 |
| +0x290 | 0. mcprobe writes 1 in its own copy of the op after edit_operation (l.2657); that copy is not stored, bnci_regenerate goes by the op id | mcprobe_all.c l.2640-2660 | 0 |
| +0xc17 | 1 stays (InitOperation l.1728); no 2017 code clears it | probe.md 15.12 | 0/13: an X9 difference |
| +0x868 | 1 for a mill machine (CCNCMachine::Type 1). probe.md 15.10 gave the test a wrong type | InitOperation l.1662-1696 | 0/13: X9 |
| +0x930 | 1 (defaults) | 15.12 | 9/13 |
| +0xe4 | NOT DECODED: 15 in all later ops of Ex1, 2 / 3 / 1 in Ex2; 0 here. Not a field InitOperation sets | searched: decomp/*.c, the probe dumps, for a write at op +0xe4 | - |

## 2. Arc filter block op +0x2b8 .. +0x2df
FUN_18004c890 -> FUN_18004b6c0 copies the filter_* globals. Their initial values in mccore's data: 0.001f, 0.005f, 100.0, 100, arcs in XY 1, the rest 0.
Only FUN_18004dd30 writes them (an op's block -> the globals, when that op's NCI is filtered); of all installed DLLs and EXEs only mccore.dll holds the
name filter_max_error. So a new op has these values until an op was filtered in the session, then that op's. Ported: the initial values
(prb_arc_filter_defaults). Stored: 11/13 (Ex2 equal; Ex1's two from defaults hold a filtered op's). The session part is not ported (our filter keeps no
such globals).

## 3. Names and misc values
- **NC / NCI name**: OMsetOperationToMachine rebuilds a non-empty name with FUN_1801df580 = build_filename_s(op +0x170, 0x104, NCIPrefix(group), suffix):
  path and extension new, base name kept. Ours copies the name as it is. The FIRST op of a part gets its name from init_operation_nci_path @1805bdbb0 ->
  COpMgrTree::InitFileName @18035e560 (the user's naming rules): NOT PORTED, the name stays empty.
- **init_misc_values**: CMiscInit::InitMiscVals @1801a2790 (mcmill_all.c l.291293). Without a post text InitToPostText returns 0 and InitToOpDefaults copies
  only from a default op of opcode 150 (none in the defaults files): nothing changes. With a post the values would come from it: NOT PORTED.

## 4. The probe database
A part without Probe ops takes <shared>\common\PROBEDATA\Probe Database\ProbeDatabase 2.1.RenPD (InitAndLoadPrbDB @180015530). The installed file is text
"Version 0.8", LF lines, the same property ids as the "Version 2 2" text in the parts: "~" id "," digit "|" value (db_line08). Ours stores the file's text
unchanged in the part; Renishaw re-saves it as Version 2 2. Renishaw's own loader takes it (section 9). The installed sample probe has carousel number -1,
so its tool gets number -1: that is the file's value.

## 5. The tool
- ShowToolDialog @180019050 (mcprobe_all.c l.16830-17480): Cancel, or the probe that is current already (_wcsicmp, l.16842) -> returns 0, nothing
  changed. Else the new name goes into property 9 of every Cycle and property 1 of every Calibration; the caller's tool block is the base (l.17065), the
  probe's values go in; a tool of the probe's name in the part (_mbscmp) -> that tool's block, none -> CreateNewFromOldTool + AddTool and its block back.
- Callers: probe_interface l.2608 (a new op without tool), probe_tool_dialog l.1872, InitializeTool l.15075, and the Probing dialog's property 9 button
  (FUN_18000f6a0 l.10571-10660): the result goes into the dialog's tool (+0x18d0), at OK into the op.
- AddTool = ToolSystem vtable 0x180e600b8 slot 40, FUN_180a96440 / FUN_180a962a0: adds the assembly and copies the resulting tool back. Slot = the first open
  one (OpenSlot, mcam_write.md 8). DisplayType = 3. GeometryFile = the base block's +0xce, so empty for a new op from defaults; the LOLLIPOP file name of
  the stored ops comes from their older tool blocks.
- Ported: viewer/probe_newop.c (block), core_ui/cui_probenew.c: probe_tool_choose(name) for the Select probe dialog's OK, probe_tool_follow(op) at the
  Probing dialog's OK. Only a choice in that dialog changes the tool, no other edit. A stored op is saved with its record kept but for the
  tool block and the edit count.

## 6. Planes and work offset
InitOperationViewsToActivePlanes: the active planes; +0x92 of each view = the plane's +0x330. When the Tplane has none, MastercamPlanes::GetMatchingWorkOffset
@1802b6290 (decomp/mastercam_opviews_init.c l.318-330): BuildWorkOffsetMap with flags 7, mode 1, conflicts allowed = the planes, the ops' Tplane views in id
order, the stored NCI. Ported on viewer/mp/wo_map.inc (match_wo); the NCI nodes are left out (their op's view is in the map).
**Tree rows "[WCS: ?]"** (Example 1): our fault. Only plane ids 1 - 7 were named and Example 1 uses planes 9 and 52. InitTvOpText (decomp/opman_tree_all.c
l.4144-4216): the name of any plane found, "[WCS]" when there is none. Fixed in viewer/optree_text.inc.

## 7. The flow (probe_interface @180003940, mcprobe_all.c l.2400-2690)
1. init_operation(0x96): from the newest Probe op of the machine group (list_op_get_prev: the highest id), else from the defaults.
2. The op's slot holds a tool -> no dialog; else ShowToolDialog. Its result is not tested: Cancel there leaves an op without a tool.
3. operation_manager(op, 2): the op is in the list at the insert arrow (AddListAndInit @180905b70), the arrow then after it.
4. edit_operation = the Probing dialog. The comment = the first statement's name.
5. Cancel, or bnci_regenerate = 0 -> OMdeleteOperation. A program without a path (Label only) is a success: one move to the home point.
Ours: viewer/core_ui/cui_probenew.c (probenew_open / _ok / _cancel). Only new Probe ops use the arrow; our other new ops still go to the end of the list.
The tool step (cui_probenew.c probenew_tool_done): "Select probe" (cui_probedb.c) opens for an op without a tool; ours has the op in the list already then
and keeps the Probing dialog hidden. OK: the probe's tool at once. Cancel: the zeroed block l.2605-2640 copies, so tool 0, type 0, slot 0, then the Probing
dialog all the same. **OK on the probe that is selected already, decoded 2017:** the same as Cancel - ShowToolDialog @180019050 compares the name with the selected
probe's (_wcsicmp, mcprobe_all.c l.16842) and returns before it fills the tool, so after a new op was cancelled, choosing the same probe again gives an op
without a tool, and with a single probe in the database the op can never get one. From the code, not seen running. **Ours (approved deviation PRB-37): OK
always gives the op the chosen probe's tool**, in the tool step and from a Cycle's "..." in the dialog (probe_tool_waits: an op that has that tool already is
left alone); Cancel gives none, as Mastercam. Ours keeps the machine group id
(+0x554, part of the zeroed block; who sets it again: NOT FOUND). RunProbeDialog l.2123-2125 writes the selected probe's name into the op's tool name.
bnci_regenerate has no check for a tool; what the section writer does in Mastercam without one: NOT DECODED, ours writes the toolpath with tool 0.
A probe changed in the dialog after the tool step leaves the first one's tool in the part's list (AddTool ran for it).

## 8. Save and project
- .mcam (viewer/mcam_saveops.c): the record, a TL_ID for a new tool, a PROBE_DATA record (ASSOC 34) when the part has none, the program's ops in list order,
  +0x7e renumbered 1..n for all ops (list_op_nslot 0x1800bf340), the NCI section (probe_nci.c). 2018 parts: no toolpath saved, with a note.
- .mcamui: "PROBE n" + "PB" lines = the program record when it was edited; "PROBEOP id [probe]" = stored ops to regenerate; new ops are XFOP lines.
- (Fixed 2026-12-19, POST-NEXT 1 / 2) A part made here used to save NCI sections without the part's material name and the plane / group names
  (1020, 20010 - 20019); the save now writes them as Mastercam does, and probe_newpath_test.sh expects the saved section = the regeneration.

## 9. Tests
tools/tests/probe_newapp_test.sh (the app offscreen, the saved file read back), probe_newpath_test.sh (a part's first op from Select probe to the reopened
file). Renishaw's own program (Wine harness, copied prefix, run by hand) loaded
both saved archives: 9 of 9 ops, moves equal, and its re-saved text equal after renumbering ids.
**Not proved**: that Mastercam 2017 opens these files, and any field of the record against a 2017-made op (section 1's X9 differences).
