# 2D High Speed: a new op's values when its tool is picked (decode of the hst2d_other_video_compare.md "check against decode" rows)

Decode only (2026-12-09). "l.N" = decomp/mcmill_all.c line N. Record offset = op offset + 0x68; the pages' local op copy
(page +0x1560) holds op +X at +X + 0x20f0 (e.g. local +0x3608 = op +0x1518 = record 0x1580; local +0x23d8 = op +0x2e8 = tool D).
Ghidra dumps: decomp/newopdef/vt_corerough.txt (VtableDump, HSTCoreRoughPage vftable @18033b118), vt_hst_all.txt.

## 0. What the defaults records hold (measured, shared Mcam2017/mill/Ops, opcode 0x86)

| file / op | style | D | 0x1580 % | 0x1588 | 0x1590 Min | 0x1598 Max | 0x15a0 / 0x15a8 / 0x15b0 | 0x15cd / 0x1600 / 0x1608 |
|---|---|---|---|---|---|---|---|---|
| Mill_MM op 81 (Area) | 1 | 20 | 45 | 55 | 4.95 | 9 | 0 / 0 / 0 | 1 (%) / 75 / 500 |
| Mill_MM op 4 (Dynamic Contour) | 2 | 20 | 25 | 55 | 4.95 | 9 | 1.0 / 0.2 / 1.2 | 1 / 75 / 500 |
| Mill_Inch op 59 (Area) | 1 | 0.75 | 45 | 55 | 0.185625 | 0.3375 | 0.05 / 0.001 / 0.005 | 1 / 0.5 / 500 |

9 / 4.95 are 0.45 x 20 and 0.55 x 9: the defaults op's own tool (D 20), not the new op's tool.

## 1. The decoded trigger (Area Mill cut page 379 = HSTCoreRoughPage)

1. Tool page: ToolPageBase::GetToolProperty (mccore 0x1808850f0, decomp/mccore_toolpage.c l.5426-5433; called from OnItemSelect
   l.7538 and SetSelectedTool l.10743) posts UWM_TOOL_CHANGED to the dialog when `HSTRecalculateValues != 0` and the tool page is
   initialised (+0x1570) and `op_tool_info_changed(new tool, op +0x2e0)`. AddNewTool l.2900-2903 and OnKillfocusToolDiameterEdit
   l.7979-7982 post it too; OnRecalcValuesPb l.8171 posts it unconditionally (button 5782).
   HSTRecalculateValues defaults to 1 (decomp/mccore_tooledit.c l.11976), config id 0x4281 (l.12101), System Config checkbox (l.12019).
2. ToolpathDlg::OnToolChanged (0x180894a20, decomp/b12/tpdlg_all.c l.4532-4555) re-posts it to every page whose +0x1570 is set
   (set at the end of the page's MapToDlg, e.g. FUN_180188b20 l.273122).
3. HSTCoreRoughPage message map FUN_1801886e0 (l.272941-272942): UWM_TOOL_CHANGED -> FUN_180189520 (l.273499-273514):
   - active machine group +0x11c0 == 0 ("use tool's step..." off): vtable +0x418 = FUN_180189aa0 (l.273764-273780);
   - else: page % / Max / Min = op +0x1518 / +0x1530 / +0x1528 (the op's own values; who fills them for a non-FBM op: **NOT DECODED**).
4. FUN_180189aa0, D = op tool D (local +0x23d8), via vtable slots (decomp/newopdef/vt_corerough.txt [131]-[137]):
   - +0x420 FUN_180189b40 (l.273785): % (page +0xca30, ctrl 2216) = **45.0** (constant 0x4046800000000000, not the record's 0x1580);
   - +0x428 FUN_1801899a0 (l.273706): Max (page +0xe620, 2207) = % / 100 x D;
   - +0x430 FUN_1801899c0 (l.273716): Min (page +0xd828, 2206) = Max x 0.55;
   - +0x438 FUN_180189980 (l.273696): Max radius (page +0x9b70, 2211) = **0.05 x D**;
   - +0x440 FUN_180189b60 (l.273795): Profile tolerance (page +0xad68, 313) = **0.01 x D**;
   - +0x448 FUN_1801899e0 (l.273726-273760): Offset tolerance (page +0xbc38, 315) = min(0.2 x r, IsMetric ? 5.0 : 0.2) with
     r = 0.15 x corner radius (tool type 11), D/2 - corner radius (types 10 / 19), else 0.15 x D/2;
   - page +0x105da = 1, page +0x105d0 = D.
   Page-member -> control: DoDataExchange l.272828-272837 (MCReal at +0x8f70 / +0xa168 / +0xb038 / +0xbe30 / +0xcc28 / +0xda20,
   value at +0xc00). MapToOp FUN_1801897f0 (l.273652-273690) writes them to op +0x1538 / +0x1540 / +0x1548 / +0x1518 / +0x1528 /
   +0x1530 (records 0x15a0 / 0x15a8 / 0x15b0 / 0x1580 / 0x1590 / 0x1598) and, with +0x105da set, 0x1588 = Min / Max x 100.
5. Neither FUN_180189aa0 nor any other UWM_TOOL_CHANGED handler touches the gap / keep-tool-down fields. Area MapToDlg
   FUN_180188b20 (l.273092-273098) and Dynamic page MapToDlg FUN_180167720 (l.251823-251827) copy 0x15cd / 0x1600 / 0x1608 from
   the op; MapToOp writes them back (l.273684-273686; l.251899-251901). The Dynamic page's tool handler FUN_1801689d0
   (l.252488-252498, message map FUN_180166400 l.251237) only copies op +0x1518 / +0x11e8 when group +0x11c0 != 0.

Whether the Cut page has been mapped (+0x1570) when the Tool page posts on a fresh op: **DECODED 2026-12-10** - TreeStyleDlgBase::InitPage
(mccore 0x18090a480, decomp/b12/tpdlg_all.c l.8634) inits a page only if IsWindow, so a page never shown is not mapped and gets no message
(it shows the record's values on first display); Recalc itself (ToolPageBase case 0x86) runs on a tool pick. The tool
preselected at opening is not a pick: the handler is NM_CLICK (2026-12-10, area_mill.md 11.56), and a click on the selected row recalculates.

## 2. Rows

| # | field | decoded rule | ours wrong? | port change |
|---|---|---|---|---|
| 1 | 379 2216 / 2206 / 2207 XY stepover | on a tool change with HSTRecalculateValues on and group +0x11c0 == 0: % = 45, Max = 0.45 D, Min = 0.55 Max, 0x1588 = 55 (section 1.4) | **yes**: we keep the defaults op's 45 / 4.95 / 9 (computed for D 20) after picking D 10 | viewer/core_ui/cui_toolpage.c `tp_pick` / `tp_new_tool_done` / the tl6410 add (l.556-626) and cui_opdlg.c: when `pending.p.type == CAM_AREA`, the tool's op_tool_info changed and `g11c0 == 0`, run a port of FUN_180189aa0 that writes record patches 0x1580 / 0x1598 / 0x1590 / 0x1588 (`pf_put`) and `p->stepover_pct = 45`. HSTRecalculateValues: a config bool, default 1 |
| 2 | 379 2346-2352 Keep tool down | 0x15cd / 0x1600 / 0x1608 copied from the op, never recomputed on tool change (section 1.5) | **no** (Mill_MM: % mode, 500, 75). The video's 100 % comes from another defaults / op source: **NOT DECODED** | none |
| 3 | 379 2211 / 313 / 315 Corner rounding values | same trigger: 0.05 D, 0.01 D, offset tolerance min(0.2 r, 5 mm / 0.2 in) | **yes** (ours 0 = Mill_MM record) | same function as row 1: patches 0x15a0 / 0x15a8 / 0x15b0. Note: the rule gives 315 = 1.2 for a D 12 flat; the video shows 0.0 (video not a source; unexplained) |
| 4 | 3205 3203 / 3204 / 986 / 3205 Dynamic Contour gap | copied from the op (FUN_180167720 l.251823-251827); tool handler FUN_1801689d0 does not touch it | **no** (Mill_MM op 4: %, 500, 75). 986 shows the stored distance 0x1600 (75), as ours | none |
| 5 | 3205 3418 first-pass feed reduction enable; 2833 637 presence; 2833 1290 compensation type | not new-op / tool-change values: **NOT DECODED** here (enable rules FUN_180167720 / FUN_180167a40, page ShowWindow lists) | unknown | none from this decode |

The "use tool's step" branch (group +0x11c0 != 0): FUN_180189520 keeps the op's values; FUN_1801243a0 (l.206369-206470: 0x1580 =
tool +0x3f0, Max = that % x D, Min = 0.55 Max) is called only from FBM (callers l.203756-205670). The non-FBM writer (2026-12-10, area_mill.md 11.56): SetOpStepover for a
new op's default tool.
