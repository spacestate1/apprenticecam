# Lathe Groove: "Use stock for outer boundary" (GrvOuterBdryCtour) - mclathe.dll 2017

Port: viewer/lathe_appbdry.c (+ the hooks in viewer/lathe_groove.c, viewer/cam2d.c gen_lathe_groove / gen_lathe_groove_new). Decomp:
decomp/mclathe_all.c. The shared reading of CAppBdry (EEBoundary.cpp) for the rough types is formats/lathe_rough_rest.md 13 (R13.n below);
this file gives what is different or new for the groove types (opcodes 0x3e / 0x44 / 0xd4; ported: 0x44 with op +0x11d8 != 4).
Decoded 2026-12-02.

## 1 Where it runs

bnci_plunge_rough_single 0x180079df0 (decomp l.86182..): bVar7 = op +0xb68 (the stock flag: 0 off, 3 Parallel = entry / exit angle -3, 4 Tangent
= -2; formats/lathe_groove_new.md 5); when set, GrvOuterBdryCtour(op id, op, op +0x1468 (the lead block), op +0x11e0 (lintol), NULL, 0, &n,
this+0x40c8, this+0x40c9) BEFORE build_lctour. NULL -> bVar7 false; a chained stock (count > 0) -> bVar7 false; bVar7 -> the stock ctour = the
returned records, else when op +0xb68 was set its local copy := 0 (the rest of the bnci sees 0), and with no stock records the stock line from the
chain's top (the earlier port). build_lctour's AdjustCtourRec adds the lead lines below. groove_nc (l.88493): this+0x40ca / 0x40cb (skip the first /
last plunge line) = !this+0x40c8 / !this+0x40c9 unless (op +0xb68 == 0 && prm +0x30 > 0) or prm +0xb0.

## 2 GrvOuterBdryCtour 0x180036090

CAppBdry::Start 0x180039e30 (entry / exit / tan angles -1, int points none); OpOuterBdryCtour; *param_8 / *param_9 = AngleValid(entryAngle) /
AngleValid(exitAngle); End.

## 3 OpOuterBdryCtour 0x180037a50 (groove differences from R13.3)

- InitVars 0x1800366c0, opcode 0x44 (op +0x11d8 != 4): as the 0x3c path (chains_from_db_op + build_lctour type 1) except odOp = ODTool(tool, 1)
  (the switch's default), rhOp = Orient(0, 1, 0) in {1, 4, 5, 8}; bdryIndex = OpActiveSpindle ? 0x1d : 0x1b, + 1 if (top && YStatus == -1) ||
  (!top && YStatus == 1); PolygonDefined else fail; fail unless the part count > 0 and no chained stock; ctourStart / End = part rec 1 / rec n
  minus the WCS origin (op +0x720); entry / exit = op +0xb58 / +0xb60 (>= 0: restricted to [0, 2 pi), ~2 pi -> 0; both ~0 -> -1); stockBdry =
  ExportBdryEnts(bdryIndex); chainBdry = CtourRecs2BdryEnts(part, n + 1, 1, 3), XlateBdryEnt by - origin; ImportBdryEnts(0x19); FindOuterBdryPts
  (R13.7) && AdjustStockBdry (R13.9) -> varsInit.
- AdjustStockBdry 0x1800328f0: for 0x3e / 0x44 with op +0x11f0 strictly within tol of 0 or 180: ax := -1 (the probe line is then along X).
- InitEntryAngleFromOp 0x1800363e0 / InitExitAngleFromOp 0x180036550, groove: op +0xb68 == 3 ? -3 : -2.
- DecodeAngle 0x180033770: -2 -> entryTan / exitTan; -3 -> GetTanCutAngleFromOp 0x180035d00 (groove 0x3e / 0x44 / 0xd4: op +0x11f0 in radians,
  restricted, 2 pi -> 0); -4 -> GetPerpCutAngleFromOp 0x180035970 (groove: -1).
- InitEETanAngles 0x1800362a0: the arc special case is only for 0x3e.
- GetOpDir (groove): op +0x4b8 1..4 -> top ? 0 : 1; 5, 8 -> 2; else 3 (not read on the 0x44 path ported).
- FindOuterBdry 0x180034830 / CalcBdryPtsNAngles 0x180033360 / CalcEEAngle 0x180033650 / MakeOuterBdryCtour 0x1800373e0: R13.7 / 13.10 / 13.12.
- DrawOuterBdry 0x180033b50: FindOuterBdry again when lastOuterBdryRec < 2 (the drawing left out).
- entry valid -> record 1 dropped; exit valid -> for the groove types the last record is ALWAYS dropped (the exit-direction test is only for 0x3c /
  0xd2 / 0xca); the records 1 .. last + AddWCSOriginToPt (point and arc centre).
- SetLeadInOutLines -> SetGrvLeadInOutLines 0x180039200: bdryEntry / ExitAng = -1, Lgth 0; entry valid -> Ang = DecodeAngle(1, entryAngle), Lgth
  = |entryLn end - start|; else TestPoint(bdryIndex, ctourStart, tol, 1.0, 1) == 1 (on) -> Ang = DecodeAngle(1, chainBdry[0] a line ? -2 : -3),
  Lgth 0. The exit alike with chainBdry[n - 1] and DecodeAngle(0, ..).
- Write-back: op +0xb58 / +0xb60 := entryAngle / exitAngle (the whole working copy is copied back; nothing else changes on this path).

## 4 AdjustCtourRec 0x180010bd0 / AddLineToCtourRec 0x1800106a0

AdjustCtourRec: the op +0x888 extensions need one of the lead block's four flags (op +0x14b0 / +0x14f8 / +0x1550 / +0x1598 for the groove: refused
when set, as before); then the bdry lines: bdryEntryAng >= 0 && |Lgth| >= tol -> AddLineToCtourRec(Lgth, Ang, entry), the exit alike.
2026-12-17 (lathe_appbdry.c `lab_adjust_ctour_ee`): the op's own extensions are ported. Lead block at P (0x11e8 finish, 0x1218 rough, 0x11e8 canned
rough), entry vec P, exit vec P + 0xa0, only with op +0x888: +0x48 on -> the end point moved along the contour's tangent by +0x40 (calc_ext_pt;
negative: ShortenCtourRec); then the lines in the order bdry entry, the entry vec's own (+0x90 on, +0x80 length > tol, +0x88 angle), the exit vec's
own, bdry exit. Checked: TUTORIAL #1 op 3 (exit +0.05), tien ids 7 / 12 (exit +2).
AddLineToCtourRec: n < 2 -> nothing; Q = (entry ? rec 1 : rec n) + L (cos a, sin a); d = 1e30, and when the neighbour record (entry: rec 2; exit:
rec n) is a line d = dist_pt_l(the end point, the line Q -> (entry: rec 2 / exit: rec n - 1)); d > tol -> one record more; exit: rec n = Q 'L';
entry: rec 1 = Q 'L', followed by the old records from index (d <= tol ? 2 : 1). dist_pt_l mccore 0x1804b32a0 (decomp/mdef_bdry_core.c): a line
shorter than tol -> the distance to its start, else the distance to the infinite line.

## 5 Inputs (ours)

- The stock: the BOUNDARYCLASS polygons the op sees = GetPrvOpBdrys 0x18010dc40 over GetActiveLatheGroup's ops (lathe_rapid.c lathe_touch_open /
  load_components; polygons 0x1b.. in world units). GetActiveLatheGroup 0x1801c4000 (decomp l.320028): OMgetCurrentGroup() when op_group +0x19e8
  is 1 OR 6 - mill-turn groups are lathe groups here (lathe_stock.c lathe_active_group; lathe_op_stock / lathe_touch_open / lathe_rapid_apply now
  accept 6).
- ODTool 0x180153810 (lathe_tool.c lt_od_tool), Orient(0, 1, 0), ActiveTurret 0x18014c2d0 / is_turret_top, OpActiveSpindle (lathe_axis.c
  la_combo_spindle of op +0x11bc).
- The WCS origin = op +0x720 (the view origin). On the groove path it is read only by CAppBdry (Remove / AddWCSOriginToPt) and by
  ToolTouchesComponent (lathe_rapid.c rem_org): lathe_groove_gen no longer refuses a view origin (the tool plane origin still is).

## 6 Oracle

TUTORIAL #1 TURNING TOOLPATHS.mcam op 4 (b68 = 3, b58 = b60 = -3, view origin -1.5434): the stock = op 3's LBDRY 9436; both chain ends lie on
the stock top (1.17499993 vs 1.175) -> intersections at both ends, entry / exit angles -1, S = the stock top between the crossings, lead lines of
length 0. All 58 moves equal the stored NCI with max dev 0 (the earlier --rp 0xbd0:00 stand-in gave 6.6e-8) - tools/tests/lathe_groove_test.sh.
Stand-ins still used: LATHE_NEWOP_TEST_MILLTURN=1 (PENDING LGN-2: which group is current), LATHE_GROOVE_TOUCH_NONE=1 (MakeGroovingToolGeo NOT
PORTED). The view origin stand-ins (--rp 0x788:0, LATHE_GROOVE_TEST_ORIGIN0) are gone.

## 7 The groove engine with arcs and components (2026-12-02, viewer/lathe_groove.c / lathe_rapid.c)

- intersect_hline_ctour 0x18007e510, arc records: constr_arc_new(rec i - 1, rec i, centre, direction, nc_tol) -> la_ints(the hline, arc) (mccore
  0x1804b6d90: foot of the centre, h^2 >= -2 r tol) -> each of the two points kept when pt_on_arc(nc_tol), the smallest x wins (strict <). Neither
  flag is tested by the DLL: a failed constr_arc_new / la_ints would use stale stack values - refused (NOT DECODED). TruncCtourAtY alike.
- line_ctour_intersect 0x18007ec30, arc records: la_ints(the line, arc) (flag tested); the first point on the arc (nc_tol) and on the line, else the
  second; only that point meets the ignore-the-ends tests.
- wr_contour_groove_finish 0x1801d0e00: an arc record -> wr_arc_move(point, centre, the finish feed, direction).
- TestPointWRTCtour 0x1801cdc50: polygon 0x18 through BOUNDARYCLASS::CtourRecsToBdryEnts (arcs: PtsTo2DArc); fewer than 3 records -> -1.
- add_rapid_pts 0x1800be1a0 with components: CalcRapidPts (lathe_rapid.c, CalcRapidPtsOdId / RhLh); -1 -> FUN_1801147c0 (NOT DECODED,
  refused); 1 / 2 points written as G0. Needs LATHEPROJECTCLASS::OpType for the groove opcodes 0x3e / 0x44 / 0xd0 / 0xd4 (op +0x11f0) and 0xe0 /
  0xe1 (op +0x11d8): OpTypeFromGrooveAngle 0x18010fdf0 (outside (-135, -45) by tol: [45, 135] -> TopTurret == 0; else p1: (-45, 45) -> 2, else 3;
  !p1: top -> Orient(0, 1, 0) in {1, 2, 5, 6} ? 0 : 1, bottom the opposite; inside: TopTurret != 0), and GetPlungeDirection 0x1800bcb30's groove
  branch (angle -90 / 90 / 0 / 180 -> 0 / 1 / 2 / 3, else op +0x4b8: 1, 2 -> 1; 3, 4 -> 0; 5, 8 -> 2; 6, 7 -> 3).
- check_backoff_collision 0x1801ce1e0 with components: the tool polygon (TopTurret == 0) + 0xc and the stock polygon (spindle 0: top ? YStatus(0)
  != 1 : == 1; spindle 1: 2 + the same on polygon 2); both defined -> P turned by the groove angle, origin removed, * MathScale, + RThetaToXY(2 tol)
  -> Translate(0x12), Stretch(0x12, 0x13, RThetaToXY(d) * MathScale), clear = !B2TouchesB1(0x13, stock). With b9 && b10 the backoff goes to q2
  when not clear (was: none). Then CheckGrooveBackoffMove 0x1801cbde0: Translate(tool, 0x13, B * MathScale) - the view point WITHOUT
  RemoveWCSOriginFromPt - and RapidPointClear.
- UNVERIFIED (no stored NCI): op scene lgrv_gen_lathe (a new Groove on lathe.mcam_8, tool T1, components loaded). The grooving tool's outline
  is ported since 2026-12-02 (section 9): with it ToolTouchesComponent and the paths above run for TUTORIAL #1 op 4 (LATHE_GROOVE_TOUCH_NONE gone).

## 8 Not ported / not decoded

- opcodes 0x3e (points) / 0xd4 / 0xe0 / 0xe1 and op +0x11d8 == 4 (multiple chains): refused.
- A view other than Top is still refused by lathe_groove_gen.

## 9 The grooving tool's outline (2026-12-02, branch lathe-grvtool; viewer/lathe_toolgeo.c)

`LATHETOOLCLASS::MakeGeo 0x180184c70` takes tool type 2 (ToolType 0x18015cd60: this +0x1f8, 5 when +0x760) to `MakeGroovingToolGeo 0x180185db0`:
- the centre: `GetCenter` (lt_get_center), mapped by `Orient(1, 1)` (2: (-x, y); 3: (-x, -y); 4: (x, -y); 5: (y, x); 6: (y, -x); 7: (-y, -x);
  8: (-y, x); else as is); `HOLDERCLASS::CheckPrm`; `HOLDERCLASS::SetGroovingPrm 0x18018f980`; `GRVINSERTCLASS::MakeGeo 0x180184940`;
  `HOLDERCLASS::MakeGeo` -> `MakeGroovingHolder 0x180185cf0` (its p2Equal check of the insert's holder point) -> by the holder letter.
  `RotateInsert`'s Xform(0) changes nothing for holder 'O'.
- GRVINSERTCLASS (INSERTCLASS layout: edges +0x538 stride 0x20, arcs +0x7b8 stride 0x28 (cx, cy, r, sa, sw), NumEdges +0x948, NumRads +0x94a;
  the groove values at +0x158: CutLgth +0, ShankWd +8, EndLgth +0x10, PointLoc +0x18, Angle +0x20 (degrees); the holder point +0x970 / +0x978).
  Shape string "GRVPnrpu" (index = insert +0x58): 'n' / 'r' -> `MakeSvk5NRGeo 0x180188f60` (ported as read: the outline, both corner fillets,
  the mirror in x, the translate); 'p' (`MakeSvk4PGeo 0x180188950`), 'u' (`MakeSvk4UGeo 0x180188c00`) and the others (`MakeTNGeo 0x18018a1e0`):
  refused, NOT PORTED.
- HOLDERCLASS (edges +0x498 stride 0x20, NumEdges +0x698, holder point +0x6a0 / +0x6a8; Length +0x70, Width +0x78, ShankWd +0x80, HeadLen +0x90,
  HeadWd +0x98, EndCE +0xb0, SideCE +0xb8): 'O' -> `MakeOffsetGroovingHolder 0x180187530` (ported in full); 'S' (`MakeStraightGroovingHolder
  0x180188100`), 'I' / 'F' (`MakeIDFaceGroovingHolder 0x180185f50` + RotateInsert's Xform(-pi / 2)): refused.
- `CalcToolCenter` for type 2 (lt_calc_center): with compensation 4 the offset is 0 for the shapes in "RVPrpu", else the corner radius - Width / 2;
  the P / H / O insert branches of the turning tools do not apply; the orientation / quadrant part is the same code as types 0 / 3.
- Check: TUTORIAL #1 op 4's tool (T0245 OD GROOVE RIGHT - MEDIUM: insert 'n', Length 0.5, Width 0.25, CR 0.01, CutLgth 0.25, ShankWd 0.144,
  PointLoc 0.118, Angle 0; holder 'O', Length 6, Width 0.5, ShankWd 1, HeadLen 1, HeadWd 0.1406, SideCE 45; lower turret). With the outline and
  the components, op 4 regenerates its 58 stored moves (max dev 0), and so does the X9 twin (TUTORIAL #1 TURNING Toolpaths.mcx-9 op 6): no
  ToolTouchesComponent hit, no clearance split, no extra start / end rapid - the stored NCI has none either.

### 9.1 The rapids' frame (lathe_rapid.c lathe_rapid_apply)
The generators hand lathe_rapid_apply NCI-frame moves (x = lathe Z, y = lathe X: XY_to_lathe with the tool plane rows op +0x578..). Mastercam's
start / end-of-operation code (add_rapid_from_prev_pt, update_boundaries_*, SendLToolHome) works on prev_nc_pt, a view-frame point. For the
upper-turret plane (rows (0,1,0) (0,0,1) (1,0,0)) the two frames are the same, which hid the mix-up; op 4's lower-turret plane (row 0 = (0,-1,0):
lathe X = -view y) is not: the tool polygon at the NCI point (X +1.275) met the stock, at the view point (-1.275) it does not. lathe_rapid_apply now
turns the moves NCI -> view (M^T, M = ((B6 B7) (B0 B1)) a signed permutation; other planes refused), runs, and turns them back (arc direction flipped
when det M < 0). lathe.mcam_8 / millturn.mcam_8 (upper turret) unchanged.

### 9.2 Q-LGR7 (the finish's LATHETOOLCLASS +0xb80): kept refused
+0xb80 is written only by `SetToolClearanceValues(double, double) 0x18015acd0` (kept when below 0.001 in / 0.02 mm), called from
`SetToolClearanceValues(operation *) 0x18015ade0` (op +0xb69 ? op +0xb78 : group +0x16a0). Its callers: MakeLToolGeo 0x1801c1400 (pinch turn,
FUN_180113580 / AdjustHomeClearanceMoves, CTpLatheClearance AddApproachFromHome / FromPrev / AddRetractToHome - the post-pass clearance moves),
FUN_1801154a0 and CDefLToolDlg. None runs inside CLGrooveTp::bnci_* / lathe_toolpaths_start (read: lathe_toolpaths_start 0x18019fe10 calls
GetPrvOpBdrys / ShowOpGeometry / set_prev_tool_info / BackupComponents; TOOLPATHOPCLASS::CheckToolChange 0x1801da1b0 only MakeGeo). So during the
groove finish +0xb80 holds what the last of those calls (for whichever op, or the dialog) left: NOT DECODED as a function of this op. The two
refusals (check_groove_finish_backoff without op +0x15b8, finish_one_pass with one half) stay.


### 9.3 Goal C look (2026-12-02): FUN_1801147c0, add_rapid_pts' "-1" branch, is interactive
FUN_1801147c0(from, to, o1, o2, out, *ok) (decomp/mclathe_all.c, 159 lines, read in full): FUN_180115be0(from) = `ToolDiffLin(0, from, from) < 0`
(the tool at the start touches nothing); if it touches -> *ok = 1, return 0 (no detour). Else a loop: SaveGeoAtPt(to) draws the tool, a rapid line
and point (StoreLine / StorePoint in the rapid colour), ShowBoundaries, then FUN_18000b3c0 (a message box: answer 0x464 -> pick, 0x52c -> cancel:
*ok = 0) and point_proc_2d with prompt 0x2c1 - **the user picks an intermediate point**; then (prompt 0x127e) CalcRapidPts(from, picked) without the
origin, -1 again -> repeat (the picked point becomes the new target; a 1e30 corner falls back to o1 / from); 1 / 2 -> the picked point and the corner(s)
with the origin added. So it is not an automatic detour: regenerating such an op needs the user. Kept refused (ours has no prompt during
regeneration); a Qt prompt would be a new UI flow (TODO Q-LGR8). CalcRapidPtsRhLh (215 lines) not read this run.
