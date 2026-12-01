# Saving a Boolean with its history - SldBooleanOp (2026-11-25)

Sources: decomp/solidbool/b1.c (sld_boolean 0x18010d590), decomp/solid_history/h13_boolean_naming.c (FUN_18003e630), h6_op_readers.c (read FUN_1802771d0), FUN_180277930 (write), FUN_180276db0 (size),
FUN_180276ac0 (ctor), FUN_1802776a0 (tool list), sld_solid_is_tool 0x1800ccef0, FUN_180265610 / 1802655b0 / 180265420 / 1802656b0 (the lists). Rule 1; ASSUMED marked.
No part with a Boolean op is on this machine: nothing here is compared with a real file.

## 1. The op
- Type 0xb Remove / 0xc Common / 0xd Add (ctor FUN_180276ac0: op +0x30 = 0xd, then set to the real type by sld_boolean: `*(lVar15 + 0x30) = type`). Record = McOperation base + **i32 n + n x u64 = the tool solids'
  eptrs** (FUN_1802776a0 copies `param_6 + 8`, the array of tool solids' DB_LIST_ENT*; 4 bytes each below op file version 0x11, FUN_180277930 / FUN_180276db0). The base's n2 (tool names) is **not** set by
  sld_boolean (FUN_1802655b0 is not called); n3 (FUN_180265420) and n1 (FUN_1802656b0) are, as for every op. The op's name (FUN_180265610 -> +0x20) = the panel's name (default "Boolean Add / Remove / Common", sld 930-932).
- Tool solids: `sld_solid_is_tool` (called on each tool solid before the boolean) sets **SOLID_ID +0x70 |= 4** (u16 flags; the new solid has 1); the tools stay solids of the part with their own history; the Solids manager
  (HistDlg_removeSolid / mc_add_tool_to_dialog) shows them under the op. `ps_sel_tool_body` marks their edges / faces (mcEntSel, not saved).

## 2. The names
sld_boolean: snapshot of the target's records (FUN_18004a8f0) -> ps_boolean_* (FUN_18003e630: PK_BODY_boolean_2, every result edge without a name 0x8000018 with its two faces' records) -> FUN_18004b9b0 (split pieces 0x2d /
0x33) -> FUN_18004be00 / ps_handle_imprinted_entities -> FUN_18004a4b0 (n3) -> FUN_180265420 (n3) / FUN_1802656b0 (n1): the same pipeline as an Extrude Cut / Boss (solid_history.md 3.2.1) without the tool-name list.
Port (`ocs_boolean`, occt_solid.cpp): BRepAlgoAPI Fuse / Cut / Common one tool at a time with the history carried (`carry_hist`: Modified / IsDeleted, then UnifySameDomain's History), the target's records follow
their entities, `name_result` (mode 2) makes n1 (split pieces 0x2d / 0x33, new edges **0x18** with their faces' records, unnamed faces 0x34) and n3 (target records gone).
**Superseded 2026-11-30 (SLD-N5, formats/solid_history.md 10.10, surface_selection.md 7.15): the command and the save use the decoded 0x3d / 0x3e /
0x43 / 0x44 (ref1 = the tool solid's record, ref2 = the tool solid).** Before that: **ASSUMED**: the tools' own faces / edges that survive in the result get no copy of the tool solid's record (Mastercam would keep the tool solid's record pointer; a ref to another solid's record would not
resolve inside this solid's ops - the load turns refs into pointers by searching this solid's ops) - they are 0x34 / 0x18 here.

## 3. Writing
`SLD_CLS_BOOL` (sld_ops.c); `build_op` (core_ui/cui_sldsave.c) with the tool bodies' indexes as SLD_TOOL_TOKEN; `sld_new_build` writes each tool body as a solid of its own (SOLID_ID flag 4) when a written Boolean names it
(otherwise it stays hidden), the save (mcam_saveops.c) gives every solid its eptr before any op is written, then resolves the tokens. A primitive as the first op of a body (Boolean target / tool) is written
through the same names path (ocs_prim_ax makes its records: edges kind 0, faces 0x34). Not written (the target is saved as a brick, the tools stay hidden): Non-associative booleans (the Keep original target / tool
options), a tool without a writable history. tools/sld_hist.py reads the op (types 11 / 12 / 13: the tool eptrs). Tests: sld_boolean_test (named results), boolean_scene / sldsave_scene (re-blessed for those lines).
Not verified against Mastercam: the record kinds of tool-derived entities, the ops' +0x40 / +0x41 (0 / 12), whether the tool solids must be written before / after their target.
