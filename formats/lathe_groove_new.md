# The new Lathe Groove (stage B, chain definition) - 2026-12-02, branch lathe-groove-new

Lathe toolpaths > Groove as a NEW op (TODO.md "Lathe Groove", Q-LGR5). The engine is lathe_groove.c (formats/lathe_groove_cutoff.md 4,
opcode 68 = 0x44, one chain). This file covers the command, the Grooving Options dialog, the chain picks, the op's defaults, the tool pick
and the three groove pages. Only the chain definition is ported. Code: viewer/core_ui/cui_lgroove.inc (with cui_lface.c), lathe_newop.c,
lathe_tool.c, cam2d.c gen_lathe_groove_new, mcam_saveops.c, viewer-qt/src/lfacedlg.cpp. Control -> op field maps, one row per control:
formats/groove_shape_dialog_fields.tsv (63 rows), groove_rough_dialog_fields.tsv (56), groove_finish_dialog_fields.tsv (41).

## 1 Command path (mclathe.dll)

- Menu 780 Lathe toolpaths > Groove (3679) and the Turning gallery's Groove (cmd label "lathe_groove") -> FT lathe_groove 0x1801a3530:
  IsLatheOpSupported(1, 0x3e), MtJobSetupComplete, CheckInsertInLockedGroup (these three NOT DECODED: taken as passed, as for the other new
  lathe ops), newOp = 1, `init_operation(op, 0x3e)`, lathe_toolpaths_start, FUN_18007e870 = CLGrooveTp, then CLGrooveTp::lgroove 0x18007e900.
- lgroove: this +0x40e8 = CGrooveShape (vtable 0x1802f5f78), its slot +0x48 = get_groove_geometry 0x180085070(op, 0, &ok). On success:
  DatabaseRetrieve, cur_op := op, edit_lathe_operation(0, op, 1, ..) (the CLTpSheet). Sheet OK -> UpdateListAndDB + bnci_section.
  A failure anywhere -> DeleteListAndDB (lgroove), then error_return (lathe_groove). No message.
- The op starts as opcode 0x3e; the chain definition changes it to 0x44 (below). Ours: lathe_newop.c lnop_init_opcode (0x44 -> 0x3e) picks the
  defaults record and the init opcode; the op is 0x44 from the chain on.
- The command is enabled on a lathe machine group (type 1), as the other new lathe ops (cui_ops.c CM_LGROOVE, lfn_lathe_group).

## 2 Grooving Options (CLGrooveOpt, mclatheres dialog 2476) and the chain picks

get_groove_geometry 0x180085070 for a new op:
- op +0x11d8 := 3; DAT_1804aaf84 := op +0x11d8 + 1 = 4.
- FUN_180072970 -> FUN_180072990: the dialog. Definition radios 1141 1 Point / 1142 2 Points / 1143 3 Lines / 1144 Chain / 5211 Multiple chains,
  index = DAT_1804aaf84 - 1 (> 4 -> 0), so Chain. Point selection 1146 Manual / 1147 Window, index = DAT_1804aaf88 - 1 clamped 0..1.
  DAT_1804aaf88 is .bss (0 at the start of the session) -> Manual. IDOK writes both globals back (+1); IDCANCEL -> ok = 0 -> the op is deleted,
  no message.
- OnInitDialog 0x180072cf0 disables 1144 / 5211 only for opcode 0xd0. For 0x3e nothing is greyed. The point selection is enabled with
  1 Point only (On1ptRb / UpdateBmp).
- Definition Chain (index 3): op +0x11d8 = 3, opcode 0x3e -> 0x44, sld_init_solid_lathe_chains_selection, CLChainAndCtour::get_valid_chain(chains,
  0x44, type 1, ok) (RunLatheChainDlg + analyze_lchains, the same state machine as Rough), sld_clear; op +0x8c = 0; save_chain_op; free_chains.
  No chain -> ok = 0 -> no op, no message.
- Prompts (GetLatheChainPrompts case 0x44, mode != 2): states 0 / 1 -> 2151 "Select the entry point or chain the inner boundary"; 2 / 3 / 4 ->
  5223 "Select the inner boundary or select the retraction point or select done".
- CLChainAndCtour::GetNumberOfGrooves 0x1800122a0: definition 3 -> 1 groove (pages hide their multi-groove controls).
- op_is_lathe_canned (mccore 0x1800c6080) is true for 0xc9..0xd1 only, OpIsEasy for 0xd2..0xd4: 0x44 is neither.

NOT PORTED: 1 Point / 2 Points / 3 Lines / Multiple chains (get_groove_pts1 / get_groove_pts2 / get_groove_chain(3 lines) / get_valid_chain(.., 3, ..)).
The dialog has no greyed state for them, so they are shown enabled and refused at OK with a message - **PENDING LGN-1** (user_decisions.md).

## 3 Defaults

- The op record = the defaults file's 0x3e op (config 2353 lathe defaults; measured: `shared Mcam2017/lathe/Ops/LATHE_INCH.mcam-defaults`,
  one 0x3e op), as InitOperation default_ops_get. MCAMUI_TEST_CFG17028 = y (copy the previous op) works as for the other new ops; the
  previous-op class of 0x44 has no prev-tool slot (lathe_newop.c returns 0 for 0x43 / 0x44).
- reset_lathe_op_prm_defaults 0x1801d3170 writes op +0x1468 from block 0x1804b37d0 (the lead in / out block), op +0x14b2 = 1, op +0x1552 = 1
  (lathe_newop.c groove_ee_defaults). TUTORIAL #1 op 4 holds the same.
- Measured: the defaults' 0x3e op against TUTORIAL #1 TURNING TOOLPATHS.mcam op 4 (the only stored Groove with NCI). Same in both: op +0xf4 = 3
  (the sheet opens on the Finish page), op +0x1431 = 1 (CW), op +0x15b8 = 1, op +0x15b9 = 0 and every page field the engine reads except:
  - op +0x11d8 3 (the chain definition sets it); op +0x11f0 90 / -90 (the tool pick, 4); op +0x1468 / +0x1470 and +0x1508 / +0x1510 signs (the
    tool pick, IntelliSetEEVector);
  - op +0x1460 (finish overlap, control 1095) 0 / 0.1 - the one page value the oracle types;
  - op +0x56c 0 / 1 (not read by the engine); op +0xb68 0 / 3 (Use stock for outer boundary: the shape page's MapToOp, 5); op +0xb78 0.02 / 0.015;
  - the tool, the feeds (op +0x310 -0.004: the tool's feed), home, the planes (WCS / Cplane origin -1.5434 at op +0x670 / +0x720, op +0xc98).

## 4 The tool pick (the pages' PgPrm UpdateCtrlData)

- Shape, GrooveShapePgPrm::UpdateCtrlData 0x1801b5fb0 -> CalcGrooveAngle 0x1801b32b0, on every pick (not gated by ToolOrientChanged):
  orient 1 / 2 -> 90, 3 / 4 -> -90, 5 / 8 -> 0, 6 / 7 -> 180, others unchanged; + TurretAngle(0, 1) (the degrees of tool body +0x768); wrapped;
  -> op +0x11f0. Ours: lathe_tool.c lt_groove_angle. T0245 (op 4's tool, slot 28) gives -90 = op 4.
- Finish, GrooveFinishPgPrm::UpdateCtrlData 0x1801b5ec0: ToolOrientChanged -> SetEEVectors(op +0x1468, op +0x1508) -> IntelliSetEEVector
  0x1801b4860, groove branch: k = op +0x1431 * 10 + which; k 0 / 11: orient 1->2, 3->4, 8->5, 6->7; k 1 / 10: 2->1, 4->3, 5->8, 7->6; scale 1.
  Ours: lt_intelli_ee_vector (opcode 0x44) with LtCtx.grv_dir.
- Rough: UpdateCutParams changes only page members for a lathe group.
- The finish feed / spindle rows of the tool page are the groove's own fields: CLToolPropBase::MapToDlg / MapToOp cases 0x3e / 0x44: op +0x15d0
  (check) / +0x15d8 (value) / +0x15e0 (mode) / +0x15e1 (rpm check) / +0x15e4 (rpm) / +0x15e8 (CSS); Face's are +0x139a.. (lathe_newop.c
  lnop_ffeed). The feed limits clamp them as Face's.
- ToolPrmBase::GrooveRapidRetract 0x1801b3a60: m_rapRetrSel == 0 (OnInitDialog: newOp == 0 -> 0) and the angle not within tol of 0 / 90 / 180 /
  270 -> op +0x11c0 = 0 (feed retract).

## 5 The pages (CLTpSheet case 0x3e / 0x44: tool page 3911 + 2467 / 2468 / 2469; tab texts 2109 / 2113 / 2116)

Every control and its field are in the three tsv files. What the port does on top of the record edits (cui_lgroove.inc):
- InitTabPages: the first page shown = op +0xf4 (1 shape, 2 rough, 3 finish, else the tool page); a page's OnInitDialog runs at its first
  activation; from the second activation OnSetActive sets op +0xf4 to the page (Rough 2, Finish 3) - shape page 1.
- Shape 2467 (TurnShapePropertyPageBase::OnInitDialog 0x180288570; CLGrooveShape::MapToDlg 0x180089060 / MapToOp 0x1800896a0, SetRestCtrls
  0x180089a40):
  - definition 3..4: hidden 1022 1027 1026 866 931 1029 1030 868 871 1108 1117 1111 1121 873 875 876 878 1109 1119 1114 1123 1021 1024 1023 1025
    1037 1374 1038 1036 1033 1032 1034 1035; shown 1192 1191 1195 1194. 1047 / 1048 (linearization) only for spline chains (check_chains_spline).
  - MapToDlg: op +0x12f8 := 0 (definition != 0); lintol op +0x11e0 raised to tol; height op +0x1200 ~0 -> 1.0; width op +0x11f8 ~0 -> 1.0.
  - 468 Use stock for outer boundary: enabled when PolygonDefined(op +0x541 ? 2 : 0) (ours: the op's stock boundary as lfn_finish_z finds it);
    a new op's first activation checks it. MapToOp: checked -> op +0xb68 = 3 (b58 / b60 = -3.0, 1377 Parallel) or 4 (-2.0, 1378 Tangent);
    unchecked -> 0. MapToOp runs only when the page was shown.
  - OD / ID / Face / Back buttons: OD = -90 if TopTurret == 0 else +90, ID the opposite, Face 0, Back 180. The dial resolution 238 is a session
    global 0x180436cf8 (45, 1..90).
  - NOT DECODED, greyed: Plunge... / Floor... (the line pick), Adjust Start / End Of Contour (CLAdjCtour FUN_180003be0; their checks can only be
    cleared), VerifyCorner's rules for the hidden corner slots (the record's values stay).
- Rough 2468 (CLGrooveRgh::OnInitDialog 0x180075540, MapToDlg 0x1800744d0, MapToOp 0x180074c20):
  - MapToDlg: op +0x1322 > 2 -> 1; op +0x13f8 < 2 tol -> 0.005 in / 0.1 mm; op +0x1418 < 0.1 or op +0x1420 < 0 -> 200 / 5000 and 0.
  - 1071 Rough enables the page; 5447 / 5448 (face groove diameters) only for angle 0 or 180; dwell greyed with Peck; edit 1053 shows op +0x1318
    or +0x13e8 by the step type (1058 for Number of steps); MapToOp writes the steps from the page's stored values.
  - Combos: 1134 cut direction 4756..4759 (Chain Direction for definitions 2..4), 1286 rough step 4760..4762.
  - NOT DECODED, greyed: Peck Groove..., Depth Cuts..., Parameters (CLGrvSteps), Filter..., Tool Inspection....
- Finish 2469 (CLGrooveFin::OnInitDialog 0x18006e6e0, MapToDlg 0x18006d780, MapToOp 0x18006dd50):
  - MapToDlg: op +0x1311 -> op +0x1455 = 1; op +0x1432 < 1 -> 1; op +0x15b8 not 1 / 2 -> the wall backoff default (op +0xb78 when op +0xb69 and
    > tol, else the group's +0x16a0) and mode 2; GrooveRapidRetract.
  - 1050 / 1051 direction radios swap the two lead blocks op +0x1468..+0x1507 / +0x1508..+0x15a7. MapToOp: op +0x56a = 2.
  - Combos: 908 roll 813..815, 1699 wall backoff 4754 / 4755.
  - NOT DECODED, greyed / refused: the corner dwell (AnalyzeGrooveFloorCorners), Tool back offset 1118 / 1106 (ToolOfs, post text), Select
    Overlap..., Lead In..., Filter..., the comp type items (CCutterCompComboBox), a change of the wall backoff mode (the value's conversion with
    the tool width, 0x18006ecf0).
- Not ported (as for the other new lathe ops): the OpFeedPerRev minimum, the pages' RunMachineDefChecks.

## 6 Generation and save

- cam2d.c gen_lathe_groove_new: the op's chains (one part chain; a second chain / point chains refused as gen_lathe_groove does), ToolTouchesComponent
  through lathe_touch_open(f, NULL, ..) (the new op is appended after every stored op), lathe_groove_gen. No start / end-of-operation rapids (a new
  op is not in the stored op list - as the new Finish / Rough).
- Save (mcam_saveops.c): the new Finish / Rough branch. TUTORIAL #1 op 4 (one chain of 3 entities): op +0x88 / +0x8c / +0x90 / +0xd4 = 4 / 1 / 1 / 3,
  record +0xf0 / +0xf4 / +0xf8 the same; a kind 6 chain header + one kind 7 record per entity. The stock-after-op copies are not written (L-11).
- Engine refusals met on real lathe parts (not new): lathe.mcam_8's Rough chains give "an arc in a groove contour met by a plunge line
  (intersect_hline_ctour la_ints / pt_on_arc): NOT PORTED" and "the rapid to a finish pass with components defined (CalcRapidPtsOdId / RhLh)
  NOT PORTED"; with a stock polygon the default Use stock for outer boundary gives op +0xb68 = 3 -> "the stock boundary (GrvOuterBdryCtour)
  NOT PORTED" (2026-12-02: ported, formats/lathe_groove_bdry.md).

## 7 Oracle (tools/tests/lathe_groove_new_test.sh, lgrv_new_*)

TUTORIAL #1 TURNING TOOLPATHS.mcam: a new Groove on op 4's chain (picked Partial: near the start of 9136 and the end of 9134 -> 9136r 9135r 9134r,
op 4's own order), op 4's tool (slot 28, T0245 OD GROOVE RIGHT - MEDIUM; its feed 0.004 in/rev, finish feed 0.002, angle -90 come from the
pick), finish overlap 1095 = 0.1, Use stock unchecked by default here (no stock polygon on the Mill-Turn group: 468 greyed).
**Result: all 58 moves equal op 4's stored NCI (MATCH, max dev 6.6e-8 - the stock line, as lathe_groove_test.sh), feeds equal.**
The save check reads the exported op back (opcode 0x44, +0x11d8 3, angle -90, counts, chain).

Stand-ins (tests only; Q-LGR1 is open, so they stay in the test):
- `LATHE_NEWOP_TEST_MILLTURN=1` (lathe_newop.c lfn_lathe_group / lfn_tool_step, **PENDING LGN-2**): the part's groups are 1 (Mill-Turn, type 6,
  ops 1..21) and 3 (type 0, the last top-level group = the insert arrow by our LoadTree rule). The switch takes the first top-level type-6 group as
  the active lathe group and skips the tool pick's axis-combination / SetOpDefaultTplane branch (the machine comes from MC extensions: NOT DECODED).
- `plact:1,56` (a script step, ours): the active Tplane = "Integrex.Turning.Left.Lower 1" (rows 0 -1 0 / 0 0 -1 / 1 0 0, origin 0) = op 4's tool
  plane, which SetOpDefaultTplane gave Mastercam; InitOperationViewsToActivePlanes puts it on the new op.
- (2026-12-02: `LATHE_GROOVE_TEST_ORIGIN0` removed - the view origin is read only by CAppBdry / ToolTouchesComponent on this path,
  formats/lathe_groove_bdry.md 5; the new op keeps op +0xb68 = 0 here: the shape page is not shown, so MapToOp does not run.)
- `LATHE_GROOVE_TOUCH_NONE=1`: no tool touch (lathe_groove_test.sh's, Q-LGR6: MakeGroovingToolGeo NOT PORTED).
The op / dialog scenes (op_scenes.txt lgrv_new / lgrv_opts / lgrv_nochain / lgrv_mill_grey) run on lathe.mcam_8 and BRACKET4 without stand-ins.

## 8 Not decoded / left

- The other four definitions (LGN-1); Mill-Turn groups (LGN-2, L-17); the shape page's line picks and CLAdjCtour; VerifyCorner; the rough page's
  Peck / Depth / Steps / Filter / Inspection sub-dialogs; the finish page's corner dwell, back offset, Select Overlap, Lead In, the comp combo
  items, the wall backoff conversion. (GrvOuterBdryCtour, op +0xb68 3 / 4: ported 2026-12-02, formats/lathe_groove_bdry.md.)
