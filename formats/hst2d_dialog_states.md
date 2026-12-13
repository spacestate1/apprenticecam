# 2D HST toolpath dialog: tree states, enables, shown controls (decode, 2026-12-09, branch hst-ui)

Decodes for the mismatches of formats/hst2d_other_video_compare.md 4 / 5 (the videos only said what to look for). Sources:
decomp/mcmill_all.c (mcmill.dll), decomp/mccore_toolpage.c, Ghidra (mcmill.dll project mc2017, mccore.dll project ghidra_core)
with tools/ghidra_scripts VtSlot.java / SymList.java / DisasmAt.java / DumpDecomp.java. Offsets: the page pointer +0x1560 is
the toolpath dialog, whose op starts at +0x20f0; an op offset X is record offset X + 0x68; the HST style byte is op +0x11c0 =
record 0x1228 = dialog +0x32b0 (0 Dynamic, 1 Area, 2 Dynamic Contour, 3 Peel, 4 Blend). Code: viewer/core_ui/cui_opdlg.c.

## 1. Tree "disabled" images at open (video item 4.4) - DONE

ToolpathDlg::InitializeTreeStates 0x180892490 posts state 2 for every page whose IsPageDisabled (vtable +0x3e8) is true; the
HST2D page factory is FUN_18026e210 (slot -> class). The +0x3e8 slot of every HST vftable was read with VtSlot.java:

| page (slot) | class (ctor) | IsPageDisabled | disabled when |
|---|---|---|---|
| Stock (4) | HST2DRestMaterialPage (FUN_180149f70) | FUN_18014a220 | rec 0x17b8 (Rest material) == 0 |
| Depth Cuts (6) | HST2DDepthCutsPage (FUN_180147b90) | FUN_180148140 | rec 0x868 (Depth cuts) == 0 and rec 0x1740 (Island facing) == 0 |
| Finish Passes (7) | HST2DPeelFinishPassesPage (FUN_180148bb0) | FUN_180149890 | style 3 / 4: rec 0x1241 (Finish pass) == 0; other styles: always |
| Trochoidal Motion (8) | HST2DTrochoidalMotionPage (FUN_18014eaf0) | import thunk 0x1802d2ec2 = MCCORE HSTTrochoidalMotionPage::IsPageDisabled 0x1803b6230 (SymList) | dialog +0x3768 == 0, i.e. the first byte of rec 0x16e0 |
| Transitions (9) | HSTRoughTransitionPage (FUN_180189d50) | base ToolpathPageBase (0) | never |
| Lead In/Out (10, styles 1-4) | HSTContourLeadIOPage (FUN_180158ef0) | FUN_180171300 | rec 0x8f0 (Lead In/Out) == 0 |
| Break Through (0xb) | HSTBreakThruPage | 0x180150dd0, case 0x86 | rec 0x13d0 (Break through) == 0 |
| Entry Motion (0x1d) | HSTEntryMotionPage (FUN_180168fc0) | base (0) | never |
| Contour Wall (0x1f) | HSTCtourWallPage | 0x18015d0c0 | style != 2 |
| Finishing (0x20) | HSTFinCtourPage | 0x18016d640 | style 2: rec 0x1241 == 0; other styles: always |
| HST Leads (0x21) | HSTLeadPage (FUN_1802746c0) | base (0) | never |

Trochoidal Motion - evidence chain (re-checked 2026-12-09 on the question "wrong struct base?"):
1. The caller: ToolpathDlg::InitializeTreeStates 0x180892490 (decomp/mccore_tpdlg_frame.c) calls `(*page->vtbl[1000/8])(page, this + 0x20f0)`:
   the argument is the dialog's op (dialog +0x20f0).
2. The callee: the 2D page HST2DTrochoidalMotionPage has no override; its slot +0x3e8 is the import thunk 0x1802d2ec2 ->
   [0x180304260] = MCCORE.DLL::HSTTrochoidalMotionPage::IsPageDisabled (SymList on mcmill.dll). That function (0x1803b6230)
   ignores the argument and reads `*(page + 0x1560) + 0x3768`.
3. page +0x1560 = the dialog (ToolpathPageBase member): DepthCutsPageBase::MapToDlg reads `*(page + 0x1560) + 0x28f0` for the field
   whose IsPageDisabled reads op +0x800 (0x28f0 - 0x20f0 = 0x800); the 2D Stock page FUN_18014a230 reads its Corner radius at
   `*(page + 0x1560) + 0x3768` (l.231685) and IsPageDisabled FUN_18014a220 reads op +0x1750 = the group it maps from +0x3840.
   So +0x3768 = op +0x1678 = rec 0x16e0 in the 2D dialog: Stock's Corner radius (f64).
4. Why: the mccore check is built for the surface-HST layout. mcmsurf's trochoidal page MapToDlg FUN_180085630
   (decomp/mcmsurf_all.c l.86987-86996, write-back l.87020) keeps its on/off radio at dialog +0x3768; the 2D page's MapToDlg
   FUN_18014eb90 keeps it at +0x3656 (rec 0x15ce) but does not override IsPageDisabled.
Conclusion: the 2D tree state really follows the first byte of rec 0x16e0 (a Mastercam 2017 quirk, not our base error); kept as
decoded. With Corner radius 0 (new op) the page shows disabled whatever the trochoidal radio says.
Break Through: HSTBreakThruPage is slot 0xb of all three factories (ChainBased FUN_18026c800 except Facing 0x66, PointBased
FUN_18026f760 opcode 0x12, HST2D FUN_18026e210); 0x180150dd0 is ported for every opcode (= cam_bt_offset; others: disabled),
2026-12-09.

## 2. Peel Cut Parameters 2784: 615 / 3198 / 3199 (item 4.5) - DONE

HSTPeelTrochoidalPage (ctor FUN_180178cc0, dialog 0xae0). Its InitPage FUN_180179370 and OnSetActive FUN_18017a6e0 never disable 615
or 3198. The focused-edit commit at OnOK FUN_18017aa30 names the kill-focus handlers: 0x81e 2078 FUN_18017a3e0 (dist = D x % / 100),
0x267 615 FUN_18017a340 (% = dist / max(D, tol) x 100, no clamp; then the picture FUN_180179100), 0xc7f 3199 FUN_18017a520 and
0xc7e 3198 FUN_18017a460 (the same rules as 3205's FUN_180168370 / FUN_1801682b0: dist raised to GetMinRadK(D / 2)). OnSetActive
shows 615 = % x D x 0.01 and 3198 = % x D x 0.01 raised to GetMinRadK. Tip comp 1310 was already live (commit 037d6076).

## 3. Remove buttons at count 0 (item 4.6) - DONE

FUN_1802ce0b0 (l.488718) enables 1187 / 1188 / 3414 / 3419 by its argument (styles 0 / 1, l.489475) and the dialog's +0x729c;
1186 is never touched. No chain-count condition (the count was ours). A click with no chain: FUN_1802cf420 = delete_op_chain(op,
role) of nothing, the count refresh FUN_1802cf8d0.

## 4. Dynamic Contour 3418 First pass feed reduction (item 4.9) - DONE

MapToDlg FUN_180167720 l.251798-251801: ShowWindow(0xd5a, 8) + EnableWindow(0xd5a, 1) for every style; no other EnableWindow of
0xd5a. The engine (LoadDynPockParm, mcce_dyn.c fp_red) applies it for styles 0 / 3 only, so for Dynamic Contour it is stored with
no effect in Mastercam too: now live (pf_honoured DCT).

## 5. Shown controls (item 4.10) - DONE

- HST2DDepthCutsPage init FUN_180147e30 (l.230275-230345), ShowWindow (Ordinal_13643) 0 / 8: 0xc9e 3230, 0x7bb 1979, 0x7bc 1980
  hidden for opcode 0x86; 0xbc5 3013, 0x4d7 1239, 0xce8 3304, 0x4d8 1240, 0x626f 25199, 0x4d5 1237, 0x626c 25196, 0xb67 2919,
  0x57b 1403, 0x5ba 1466, 0x5bc 1468 hidden for styles 2-4; 0x4e0 1248, 0x4e4 1252, 0x565 1381 hidden for style 4; 0x561 1377
  hidden for 0x86 styles 0-4. Ours lacked 1239 / 1240 / 1237 / 1468 / 2919 and 1248.
- 3205: FUN_180168b70 (l.252576-252600) hides 0xd6d 3437 with the edit 3438 for style 2 (ours hid only 3438).
- 2833: MapToDlg FUN_180149450 l.231168-231169 ShowWindow(GetDlgItem(0x27d 637), SW_HIDE): Keep tool down never shown.

## 6. Section 5 rows (item 5)

- **2833 1290 Compensation type** - DONE. The combo is a CCutterCompComboBox (ctor FUN_180148bb0 +0x5480); FUN_180149dd0 calls
  its vtable +0x308 = mccore CCutterCompComboBox::InitMill 0x18016b8e0 (VtSlot on mccore: +0x300 InitLathe, +0x308 InitMill).
  InitMill adds mccoreres 0x11ed / 0x11ef / 0x11f1 / 0x11f3 / 0x11f5 (4589 Computer, 4591 Control, 4593 Wear, 4595 Reverse Wear,
  4597 Off) and marks Control / Wear / Reverse Wear disabled (CB_SETITEMDATA 1, CComboBoxDisabledItems) when the machine lacks
  SupportsCtrlComp / SupportsWearComp / SupportsReverseWearComp. MapToDlg l.231170-231191: index = rec 0x5d0 (s16) for 0..3, any
  other value 4. The page stays greyed (finish passes refused, FUN_180094540 NOT DECODED). The same InitMill fills the other
  pages' 1290 combos (2938 / 3025 / 2944 / 25592, 2824 1665) whose tsv rows still say "strings NOT DECODED" (TODO.md).
- **ToolPageBase::Recalc** (mccore 0x18088adc0, decomp/mccore_toolpage.c l.9132-9372) explains the other rows. GetToolProperty
  (l.5411-5414) calls it for a picked tool with |D| > tol, before posting UWM_TOOL_CHANGED (l.5427); OnKillfocusToolDiameterEdit
  (l.7957) and RunDBToolUpdate (l.9702) too. Case 0x86, when HSTRecalculateValues (default 1): rec 0x1250 = rec 0x1598 = rec 0x1580
  / 100 x D, rec 0x1590 = 0.55 x that, rec 0x15a0 = 0.05 D, rec 0x15a8 = 0.01 D, rec 0x1600 = D, rec 0x1608 = 0x1600 / D x 100 (when
  D > tol), then RecalcOffsetTol 0x18088b210 (dialog +0x3350 = rec 0x12c8 = min(0.2 r, 5.0 / 0.2); its meaning for 0x86 NOT DECODED).
  This is the video's 379 Max radius 0.05 D, Profile tolerance 0.01 D, Keep tool down 100 % / Distance = D and 3205 Gap 100 % / 5.0
  = D. Ported as `pf_tool_recalc` on a tool pick (tp_pick, a new tool, the 6410 list add), before the Area page's UWM_TOOL_CHANGED
  handler (pf_area_tool_changed). Still NOT DECODED: whether a new op's dialog runs GetToolProperty at open (InitPage does not call
  SetSelectedTool; an LVN_ITEMCHANGED at the list fill would call OnItemSelect), so the new-op defaults stay the record's.
- 2784 3438 Conventional feed rate: agrees (no action). 2833 637: section 5. 3205 3418: section 4.

## 7. Area Cut 379: Recalculate values 5782 and the tool diameter kill focus (item 7)

- 5782: ToolPageBase InitControls (l.5631-5641) sets its text when HSTRecalculateValues == 0, else ShowWindow(0x1696, SW_HIDE).
  Ours has HSTRecalculateValues = 1 (the default, no setting), so the button is now hidden (it was drawn greyed). With the global on,
  a tool pick already does what the button would (OnRecalcValuesPb 0x1808894d0 posts UWM_TOOL_CHANGED).
- Tool diameter 3561: OnKillfocusToolDiameterEdit 0x180889020 = Recalc(D) + op tool D + UWM_TOOL_CHANGED (HSTRecalculateValues)
  + UpdateDbTool. Ours keeps 3561 read-only (cui_toolpage.c: UpdateDbTool / regen_ops_for_tool NOT DECODED), so not reachable.

## 8. Page pictures (item 4.11) - DONE (branch leftovers, 2026-12-10)

Message maps read from mcmill.dll: the static AFX_MSGMAP_ENTRY tables (2784: 0x180343490), or the run-time ones the decompiler shows
as `_DAT_` writes (3205: FUN_180166400 l.251225, table 0x180467220; 2826: l.274040-274160, table 0x180474a60). The one-instruction
EN_SETFOCUS handlers (`mov edx, id; jmp setter`) were disassembled (objdump on the DLL). Record = op + 0x68; the pages hold the op at
page pointer +0x1560 + 0x20f0. Ported in core_ui cui_opdlg.c (pf_pic, pf_pic_event, pf_focus); the Qt front end calls pf_focus on a
template edit / combo's FocusIn and on a click of the selected radio (the BN_CLICKED a click on it still sends); test step `pffocus:ID`.

| page | static | rule (source) |
|---|---|---|
| 2784 Peel Cut Parameters (HSTPeelTrochoidalPage) | 617 | InitPage FUN_180179370 l.262939: 0xb20. Setter FUN_18017a980 (+0x14a80). EN_SETFOCUS: 953 0x7937, 616 0xb23, 625 0xb24, 623 0xb25, 3200 0x1ef, 618 0xb2e, 615 / 2078 0xb2f, 3198 / 3199 0x7940. BN_CLICKED: 633 0xb2b (FUN_180179fa0), 631 0xb2c (FUN_18017a5f0), 634 0xb2d (FUN_18017a690), 1447 0xb24 (FUN_180179ff0), 1452 0xb25 (FUN_18017a030). OnSetActive FUN_18017a6e0 does not touch it |
| 3205 Dynamic Mill / Dynamic Contour Cut Parameters | 617 | Setter FUN_180168a20 (+0x18f40). Base FUN_180168ad0 (MapToDlg FUN_180167720 l.251829; set-focus of 1310 / 927 / 928 / 3328 and 3328 CBN_SELCHANGE FUN_180167cf0): flag +0x7050 = style 0 and record 0x1567 (From outside): style 0 with record 0x17b8 (rest) 0x6411, style 2 0x640b, else 0xcbb; flag clear: 0x6410 / 0x640b / 0xcba. Set focus: 953 0x640f (style 0 with 0x17b8) else 0xcb7; 2078 / 615 / 3242 style 2 0x640d else 0xcbf; 3199 / 3198 0x640e / 0xcc0; 3200 0xcb9; 616 0xcb8; 986 / 3205 and clicks 3203 / 3204 0x640a / 0xcbc; 3202 (set focus FUN_1801687f0, CBN_SELCHANGE FUN_180168480) by its index (record 0x16b9): != 0 0x640c / 0xcbe, 0 0x640b / 0xcbd (style 2 first) |
| 3205 | 3329 | FUN_180166d30 l.251506-251540: shown for style 2 only, 0xb2 Left / 0xb5 Right (record 0x5d2); FUN_180167cf0 l.251948 on a change |
| 2833 Peel / Blend Finish Passes | 617 | FUN_180149450 l.231140: style 4 0x7934, else 0xb28 (once, at the first map) |
| 3299 Contour Wall | 3305 | HSTCtourWallPage::InitPage 0x18015ced0: SetTransparent, 0xc0c0c0, 0x6403 |
| 2826 Area Mill Transitions (HSTRoughTransitionPage) | 1009 | SetControlBitmap FUN_18018af80 (index +0x1580; 0 0x6478, 1 0x6480, 2 0x6481, 3 0x6483, 4 / 7 0x6482, 5 0x6479, 6 0x647a; transparent, InitPage l.274223). OnSetActive l.274458: index = (helix radio +0x6ba8 == 0), +0x6ba8 = (record 0x15ca == 1). Set focus: 1005 ramp 2 / helix 5, 1006 3 / 6, 1007 4 / 7 (LAB_18018ada0 / ad40 / ad60); 1004 / 1008 back to the base when the index is > 1. Clicks: 25173 Profile ramp 1 (FUN_18018a9a0), 25164 Entry helix 0 (FUN_18018a8e0), 25168 / 25161 the base when > 1 |

Inferred / ours: 2784's InitPage is taken to run once per dialog (0xb20 at the open; whether it runs again later: NOT DECODED); 3205's
base picture is recomputed at each activation of the page (MapToDlg = the page's load, inferred). The guard `index != 8` of
FUN_18018af80 is ignored (the start value of +0x1580: NOT DECODED, the ctor FUN_180189d50 does not set it). Windows' own focus on a
page's first tab stop at activation is not modelled. The keyed (transparent) pictures 0x6403 / 0x6478-0x6483 were added to
tools/extract_icons.py KEYED: an icon pack built before 2026-12-10 lacks their _BMPK_ files (the frame is drawn blank until the pack is
rebuilt). The video's value-dependent stock picture (379 2908, BtVxIGBvNmo 04:34) already followed 927 / 928 (SetStockToLeaveBmp,
pp_stock_bmp): scene hst_pic_area checks it. Not done: 379's 2215 / 2217 (FUN_180189610 l.273550: 2217 by the corner rounding group
0x6344 and its argument - 0x462 off, 0x45f / 0xccf / 0xcce; its callers not traced).

Scenes (op suite): hst_pic_peel, hst_pic_dctour, hst_pic_dyn, hst_pic_area. Re-blessed (only added `tctl pic` lines, and our "Unverified (ours)" statics renumbered
91041 -> 91042 / 91042 -> 91044 because the new picture statics come first): dyn_chopt_avoid, dyn_tipcomp, gen_dynamic_contour,
gen_dynamic_mill, gen_peel_mill, hem_dyn_tool, pw_area_mill, pw_dynamic_contour, pw_dynamic_mill, pw_peel_mill, rt_area_b9_cut,
rt_area_helix, rt_area_skip, rt_area_skip_all, rt_area_trans, rt_blendmill_finish(_2p / _alldepth / _depth), rt_dctour_b9_pages,
rt_dctour_hst, rt_peel_finish(_2p / _depth / _last / _two).
