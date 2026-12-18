# Solids > Create > Boolean (Mastercam 2017, mcgeomsld.dll) - decode and port

Decoded / ported 2026-11-24 (Ghidra project `~/mastercam-re/ghidra_sld`; local dump `decomp/solidbool/`, not committed). Rule 1: every statement cites a function; **NOT DECODED / [inferred] / ASSUMED** marked.

## 1. Command and kernel
- FT `sld_do_boolean` 0x18010e5c0 -> `SolidsBooleanApp` (FUN_1801a1980 / FUN_1801a1b80); the panel (formats/occt_3d_plan.md S7, solidsbooleanmanagerview.baml): Name, Type Add / Remove / Common, Target,
  Tool Bodies list (Add Selection / Reselect All), Non-associative (Keep original target solid, Keep original tool solid), Preview. Prompts sld 442 (target), 935 (tools), 934 (panel); names sld 930 / 931 / 932
  "Boolean Add / Remove / Common"; validator sld 2037 "Boolean requires at least one tool body". Defaults (type, the keep options) are NOT DECODED: Add, both off (ASSUMED).
- `sld_boolean` 0x18010d590 (op type 0xb Remove, 0xc Common, 0xd Add; bodies[0] = the target, the rest the tools): `ps_boolean_cut / _isect / _union` (0x18003ed10 / ee10 / ef10 -> FUN_18003e630, PK tokens 0x3e1e / 0x3e1d /
  0x3e1f) = `PK_BODY_boolean_2`; no resulting body: sld 658 "Boolean operation would destroy target" (0x292); add / remove / common failures sld 539 / 553 / 554, disjoint result sld 668 / 671 / 672. Afterwards
  `ps_handle_imprinted_entities`, the target's op gets a new `SldBooleanOp` (ctor FUN_180276ac0, 0xa0 bytes: op type +0x30 = the type, the tool solids FUN_1802776a0); the tools become tool solids
  (`ps_sel_tool_body`, `sld_solid_is_tool`: the Solids manager moves them under the op, `HistDlg_removeSolid`).
## 2. Port
`ocs_boolean` (occt_solid.cpp): BRepAlgoAPI Fuse / Cut / Common with the tools in turn, no solid -> 658, more than one -> 668 / 671 / 672, same-domain faces merged (UnifySameDomain), result unnamed.
Command: the fillet's code with `fl_cham = FL_BOOL` (cui_fillet.c): the first click picks the target, the next ones the tools (toggle), End Selection -> the panel (Type, Non-associative, the two Keep checks,
tool list with Add Selection / Reselect All / Remove, OK / OK-New / OK-Regen / Cancel, preview, edit, undo); one feature per op (FilFeat: type = overflow, keep target = mitered, keep tool = propagate,
non-associative = flip, tools = frec); replay: the target body is replaced by the result (Keep original target: a new body), the tools get `Body.tool` (hidden: no mesh / edges / picks / AutoCursor / manager row)
unless Keep original tool. The Keep options only act with Non-associative on [ASSUMED]. Tests: sld_boolean_test.sh (add 10000, remove 6000, common 2000, hole 7400, disjoint 668, empty / destroying 658, two tools 5400),
boolean_scene.sh (the command, tools hidden, keep options, two tools, failure, validator, edit + undo).
A stored op: Edit Parameters with its type, name and tool list, and the tools' own ops: solid_history.md 10.13.
## 3. Not done / not verified
- Saving: the result has no face / edge names (Parasolid's tracking through PK_BODY_boolean_2 and FUN_18004be00 / ps_handle_imprinted_entities are NOT DECODED), so the save refuses a Boolean and says why;
  the tool solids' nesting under the op (SldBooleanOp's tool list) is not written.
- The failure text of the message boxes needs the user's mcgeomsld resources (not on this machine); the panel's Preview.
- Parasolid's merge / imprint behaviour differs from OCCT's in the faces it leaves; not compared (pskernel.dll oracle plan: status_2026-11-23.md).
