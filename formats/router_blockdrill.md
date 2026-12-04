# Router Block Drilling (opcode 306 = 0x132) - mcmill bnci_multi_drill

Branch router-blockdrill (2026-12-02, from ctour-tab-rapid c188d0bd). Port: viewer/nci_write.c `blockdrill_section`,
`bd_place`, `bd_htl`, `wr_83`, `wr_20300` (nciw_section for op_is_router, from the op's points and head - no cam2d moves);
`cam_cli PART nciw ID OUT` writes the section. In the app, Regenerate (Toolpaths manager) of a stored 306 op writes its section on save
(section 5); the op's parameters (params / fileop) stay refused ("can't be regenerated here yet", cam_fileop.c: the CamOp path would
save it as a plain Drill - tried 2026-12-02: reopened with T0 and no toolpath).
Oracle part: `~/mastercam-re/files/router.mcam_8` (= SST Samples Router/Router.mcam, X9), op id 1 (Block Drilling).

Decompile line numbers: decomp/mcmill_all.c (main checkout); mccore decomp/nciw/core_wr.c; bnci_wr_83 from a Ghidra run of
2026-12-02 (`~/mastercam-re/work/blockdrill/core_wr83.c`, log ghidra_wr83.log; mccore.dll).

## 1. The data

### 1.1 The op record (op offsets = ent - 0x68), router.mcam_8 op 1

| op | value | meaning (use in bnci_multi_drill) |
|---|---|---|
| +4 | 306 | opcode; `op_is_router` @1800c6fe0 = opcode == 0x132 |
| +0xb0 | 1124 | the head entity's idn (ASSOC sub 0x10) |
| +0x108 / +0x110 / +0x111 | 2.0 / 1 / 0 | clearance (C), incremental, on |
| +0x118 | 10.0 | (not read by bnci_multi_drill) |
| +0x128 / +0x130 | 0.25 / 1 | retract (R), incremental (+ top) |
| +0x138 / +0x140 | 0 / 1 | depth, incremental (bnci_drill_depth) |
| +0x280 / +0x288 | -1e38 / - | top of stock (unset -> 0), incremental (+ the point's z) |
| +0x2b1 | 0 | "use clearance only at start and end" |
| +0x2e0 / +0x2e8 | 2 / 1.0 | |
| +0x310 / +0x328 | 10 / 1000 | feed, rpm (1002) |
| +0x53c | 0 | compared with each head tool's +0x25c |
| +0x544 | 19 | tool slot = the block itself (type 0x14, diameter 1.0) |
| +0x570 / +0x572 | 1 / 1 | Cplane / Tplane Top; +0x578 identity matrix |
| +0x958 / +0x1298 / +0x28b | 0 | rotary, subprogram, points from another op: refused when set |

The op's tp records (sub 2, +0x68 = op id): 100, kind 1, each on a full-circle arc (A_ID 4, r 0.125, view 1, z 0) on a 1.0 grid,
x -0.7723 .. 8.2277, y 9.3401 .. 18.3401; every override unset (+0xd8 / +0xe0 / +0x140 / +0x148 / +0x150 / +0x158 = -1e38, +0x160 -1).

### 1.2 The head (aggregate) - htl_list

mccore `get_htl_list_ent_idn` @18003be60 (core_wr.c l.4815-4990): op +0xb0 -> ASSOC sub 0x10 record (the head; +0x168 the first link,
+0x190 the diameter tolerance, kept by bnci_multi_drill in DAT_18047afb0) -> links (ASSOC sub 0x11: +0x130 next, +0x134 previous,
+0x138 the tool's idn, +0xe4 -> htl +0x6dc, +0xf0 -> htl +0x698, +0x108 the spindle offset -> htl +0x6b0) -> tool (ASSOC sub 3,
selection bit 1 on; its ent body ent +0x68, 0x698 bytes, is the htl entry's +0). htl +0x6c8 = running number of the tools not of
type 0x14; +0x6e8 next.

Tool fields used: +4 type (0x14 = the block, skipped), +8 diameter, +0x25c (compared with op +0x53c; 83 +0x64), +0x43c active,
+0x440 view (0 = any).

router.mcam_8, head 1124 (tolerance 0.005):

| link | tool | type | diameter | offset (x, y, z) |
|---|---|---|---|---|
| 1105 | 1104 | 0x14 (block) | 1.0 | 0 |
| 1107 | 1106 | 3 | 0.25 | (0, 0, 0) |
| 1109 | 1108 | 3 | 0.25 | (1.2598, 0, 0) |
| 1111 | 1110 | 3 | 0.25 | (2.5196, 0, 0) |
| 1113 | 1112 | 3 | 0.25 | (3.7794, 0, 0) |
| 1115 | 1114 | 3 | 0.25 | (5.0392, 0, 0) |
| 1117 | 1116 | 3 | 0.25 | (0, -1.2598, 0) |
| 1119 | 1118 | 3 | 0.25 | (0, -2.5196, 0) |
| 1121 | 1120 | 3 | 0.25 | (0, -3.7794, 0) |
| 1123 | 1122 | 3 | 0.25 | (0, -5.0392, 0) |

Every drill: +0x43c 1, +0x440 1 (all equal -> zeroed, l.358-369), +0x25c 0, link +0xe4 0; tool slots 19..28.
The .mcam-rmd machine definition's components are not read by the NCI writer: the head is the part's ASSOC 0x10 / 0x11 / 3 records.

## 2. The algorithm

### 2.1 bnci_multi_drill @18019d680 (mcmill_all.c l.287066-288657)

- Refused here: rotary (op +0x958), subprogram (+0x1298), op_is_opid (+0x28b), solid holes (0x10000 entities), arcs in a view other
  than the active one, a Tplane other than Top, a machine group with stock (2.2), an empty head (Mastercam: post_warning 0x96d).
- Setup: htl from op +0xb0; when every htl +0x440 equals the first, all are set to 0 (l.358-369). A tp whose entity no spindle can
  drill is deleted from the op (delete_ent_assoc, l.373-417): a full circle, op +0x53c == tool +0x25c, type != 0x14, +0x43c set,
  FUN_18019d610(diameter, 2r, tol), +0x440 == the arc's view or 0. Ours: such a tp is skipped and counted as a stand-in (the op is
  not changed).
- FUN_18019fbd0 (2.2) gives the blocks (head positions). Per block: the master spindle = the first with zero x / y offset, else 0;
  mask = FUN_1801a0ae0 = sum of 2^(htl +0x6c8); s2 = FUN_1801a0c40 (l.289641-289770: the first entry's htl +0x6dc, replaced when an entry's |off.x| + tol < the first's off.x and
  likewise y; the replacing value is the decompile's reused uVar6, read as that entry's +0x6dc - UNVERIFIED, 0 in every sample entry).
  Point i = 0 writes the 83 (master), later points take spindle / point i (when i is the master index the copies stay).
- Per point: tp of the point's idn; dia = 2 x arc r; p = world_to_op(tp); pz = p.z; top = op +0x280 (unset 0, + pz when +0x288);
  R = tp +0x148 or op +0x128 (+ top when +0x130); C = R, or with op +0x111 tp +0x140 or op +0x108 (+ top when +0x110);
  depth = bnci_drill_depth; A = tp +0xd8, else R, else C when op +0x111 and (!op +0x2b1 or the first point).
  - First point: a new cycle; B = A. Later: |B - A| < tol -> the next point of the cycle (100); else up = B <= A, down = !up, a new cycle.
  - 100 (LAB_18019f4cd): 1025 when tp[0xed]; q = (x, y, A); [83]; bnci_wr_100(..., flag 2, ..., the op +0x578 matrix, dia).
  - New cycle (LAB_18019e9d4): first -> sof at (x, y, A) and, when C == A, B = C and (!op +0x111 || op +0x2b1) and |R - C| >= tol: rapid
    to R. Later -> 80; not up: q = cur.xy (down: rapids at B then A); up: rapids at prev.xy and cur.xy at A. Then (LAB_18019f251) 1025,
    [83], bnci_wr_81(p, q, ..., dia).
  - End (l.288585-288618): 80; with (op +0x111 && op +0x2b1) or up: rapid to C, then to A when up.

### 2.2 FUN_18019fbd0 @18019fbd0 (l.288658-289520): the head positions

Points = the tps' arcs (centre ent +0x98, r +0xb0, view +0xc8 - converted to the active view when they differ; the tp idn kept).
Stock test (l.288738-288746): machine group +0x1264 == 0, stock +0x1230 / +0x1238 / +0x1240 > tol and DAT_1804f1840 > 0 -> a hole at or
below -stock z needs tool type 3, above it type 0x16. DAT_1804f1840 NOT DECODED: refused when the group has stock (the sample has none).
Loop while points remain: point0 = the first left; for each anchor spindle a (non-0x14 from the first): ref = point0.xy - a.off; for
each spindle s (+0x440 == active view or 0) the first point j left with s active, FUN_18019d610(s.dia, 2r, tol), ref + s.off == pt.xy
(FUN_18019d610 each), |pt.z - point0.z| < tol -> (pt, s), count++, sum += j. dx / dy = prevref - ref. Best: larger count; on equal
counts, in order against the current best: |dx| smaller, |dy| smaller, sum smaller. count 0 -> post_warning 0x95d, stop. The block's
points leave the list; prevref = pts[0] - sp[0].off.
FUN_18019d610 (l.287046): t < 1e-4 -> 0.0001 inch / 0.002 mm; |a - b| < t.

### 2.3 Records

- 20300 (bnci_wr_20300 @180090a20, core_wr.c l.1262-1305; written by bnci_wr_sof for op_is_router): "%f " (@0x180d00a4c) of every head
  tool's diameter but type 0x14; +0x18 text, NUL, 0xFE to +0x11c (measured).
- 83 (bnci_wr_83 @180091600): +4 op id, +8 ent +0x34, +0x18 p - off, +0x30 q - off, +0x48 off (world_to_view of the spindle offset),
  +0x60 int mask, +0x64 short tool +0x25c, +0x68 int s2. Written only when (GetProdEnableBits & 6) == 0 (ours: always).
- 81: +0xa8 = the hole's diameter (bnci_wr_81 param_18; bnci_drill writes 0). 100: +0xc8 = the diameter (param_20).
- 1028 / 1029 (bnci_wr_1028 @18008fd30, bnci_wr_1029 @1800900f0, decomp/b11/core_b11b.c; ported 2026-12-02): with op +0xb0 the head
  (ASSOC 0x10) and its first link (+0x168, ASSOC 0x11). 1028: +0x18 head +0xe1, +0x1c link +0xe4, +0x20 (0,0,1) and +0x38 the link's
  direction (cos rot +0x140 x sin tilt +0x148, sin rot x sin tilt, cos tilt) - both through view_to_world(GetActiveViewNo(1)) when head
  +0xe1 == 3 (ours Top, RBD-1) - +0x50 head +0x188, +0x54 link +0x15b, +0x5c head +0x18c. 1029: +0x30 head +0xe8 (3 doubles), +0x48
  link +0xf0, +0x60 head +0x148 (short), +0x62 head +0xe3. router.mcam_8 op 1: both equal (head +0xe1 = 3). The axis-combination
  path (op +0xa0, ASSOC 0x12) stays a stand-in.
- NCI product 5 (init_nci_product_code @1800a13a0): not in any record of the op's section (measured: every record's +0xc is 0).

## 3. Oracle

`tools/tests/nciw_drill_oracle.py OUT ~/mastercam-re/files/router.mcam_8:1` (records after the 1002, byte for byte but +0x10..+0x13):
**204 / 204 records equal**; moves **101 / 101** (G0 + 81 + 99 x 100; kind, XYZ, feed); 99 x 83 + the first (mask, spindle, offsets)
equal. 20300, 20800 and 1002 equal byte for byte. Before the 1002 the generic sof records differ as for every op (stand-ins: 1012 +0x2c,
1013 / 1020 / 20001-20019 tail fills 0xFE vs 0, 1016, 20004-20007 / 20020 / 20021 tool-assembly records - nci_writer.md; not
block-drill code; 1028 / 1029 equal since the head port, 2.3).
fileop: unchanged (refused). App regenerate + save: section 5.

## 5. The app: Regenerate + save (2026-12-02, after the merge of master 0a7f87d0+int-m12)

Mastercam's Regenerate (bnci_regenerate -> bnci_section) deletes the op's NCI section and writes the new one at the end of the session NCI
file; save_db copies the valid sections in that order; the op's record keeps everything but the section positions (op +0x80 / +0x84 =
record +0xe8 / +0xec, bnci_wr_sos / bnci_wr_eos) and the dirty byte (+0xfc = 0, FUN_180103fb0); its tp records and the head records are
not touched (formats/nci_save.md 4). Ours:
- core_ui cui_dirty.c regen_prep: a stored op with opcode 0x132 (no CamOp) -> nciw_section from its record as stored (the writer's refusals
  are the regenerate's); OK -> Op.nci_inplace = 1, Op.regen = 0. Refused: a 2018 part (its NCI layout), a tool changed here (Op.stale).
- mcam_saveops.c: the op's old section left out (as a replaced op's), its record kept with +0xe8 / +0xec = the new section's -2 / -3
  offsets and +0xfc = 0, the new section (nciw_section with the right base: records +0x10 = their file offsets) appended after the other
  new sections; message "N stored Router Block Drill toolpath(s) regenerated".
- The displayed toolpath stays the stored one until the part is reopened (RBD-3).

Oracle `tools/tests/blockdrill_save_cmp.py STORED SAVED 1` (scene op rbd_regen_save: open router.mcam_8, selops:2, tpregen, export,
reopen, tpregen again): **9 / 9** - OP_ID record equal but +0xe8 / +0xec / +0xfc, +0xfc = 0, opcode 306, tp records 100 / 100 equal,
head records (subs 0x10 / 0x11 / 3, 115) equal, **204 / 204 records after the 1002**, +0xe8 / +0xec = the section's offsets, every
record's +0x10 = its offset. The section holds 239 records against Mastercam's 237: the section-start block's known stand-ins (20005 vs
20006, 20020 / 20021; nci_writer.md). Op 2 (Contour) in the saved part: record and section equal (+0xe8 / +0xec stale as in Mastercam's
own file - the loader resets them).

## 6. A new Block Drill op (the gallery item): what Mastercam does, what is missing

- mcmill multi_drill_assoc @18007b420 (mcmill_all.c l.83284): (GetProdEnableBits & 6) == 0, IsRouterOpSupported(4, 0x132),
  init_operation(cur_op, 0x132) (the defaults library's op 306), FUN_180071ee0 (l.76451): tp_pt_mgr(cur_op, 0x10) (the drill point
  manager), FUN_180071070 (l.75712: from the first point, op +0x138 depth when +0x140 is off, calc_top_of_stock when +0x288 is off),
  InitOperationViewsToActivePlanes, edit_operation (the parameter pages: HSTMultiDrillPage l.260375-260600, the Tool page).
- The head: op +0xb0. The defaults' op 306: Router_Inch +0xb0 = 486, a head in the defaults file (block tool type 20 + 9 drills,
  Ø0.19685, the same offsets 1.2598 as router.mcam_8); Router_MM +0xb0 = 0 (no head: bnci_multi_drill would refuse, post_warning
  0x96d). The Tool page with a block tool (MC type 0x14): CToolProp::GetAggregateBlockIdn @18023d5e0 (l.390282) sets op +0xb0 to the
  part's head whose first link's tool has the block's slot (0 if none) and opens BlockselectpgDlg (mccore export @180ce96c0, not in
  the decomp) - the dialog that edits the block's spindles.
- Feature-based drilling makes 306 ops itself (FUN_1800b8740 l.129366): with no head it builds one from the machine definition's
  CDrillBlockComponent (component type 0x131 in group class 2 / type 2000): FUN_1800a4e50 (l.112004-112519, store_ent_assoc 0x11 / 0x10).
- default_ops_get @18004a600 (decomp/mccore_grpsettings.c l.4256-5291, called by InitOperation, mccore_ops.c l.275 / 1404) imports the
  defaults op's tool but has no head import (no ASSOC 0x10 / 0x11 code): op +0xb0 keeps the defaults file's value (Router_Inch 486, an
  idn of that file). The Tool page's GetAggregateBlockIdn then sets it to the part's head of the chosen block tool, or 0. So a new op
  needs a head already in the part, made on the tool side.
- NOT DECODED, so the gallery item stays greyed: where a part's head comes from when its block tool is added (the tool system's import
  of a type-20 assembly from the defaults / a library - Router_Inch's head 486 belongs to its block tool, slot 20); BlockselectpgDlg (creating / editing a head and its type-20 tool; Router_mm.tooldb holds no
  type-20 tool); the HSTMultiDrillPage fields; the drill point manager's mode 0x10 differences from Drill's. Router_Inch's op 306 against
  router.mcam_8 op 1 differs in 36 runs (measured; the head, tool slot +0x544 20 vs 19, rpm, feeds, NCI name, +0x330.. coolant text,
  ...) - which of them come from the dialog is not traced.

## 4. Not done

- The op's parameters in the app (its dialog): section 6.

- New op: the gallery item stays greyed - section 6.
- GetActiveViewNo(1) is session state: ours Top (1) - RBD-1 PENDING.
- The stock-depth tool-type test (DAT_1804f1840), rotary, subprograms, solids, non-Top Tplanes: refused.
