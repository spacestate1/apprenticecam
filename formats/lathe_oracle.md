# Lathe ports checked against Mastercam-stored toolpaths (2026-11-26, local parts 2026-11-27)

## 2026-12-17: the local lathe parts, all ops (branch lathe-engines)
Suite: `tools/tests/lathe_stored_test.sh` (lathe_oracle.py over local/test-parts/lathe-with-toolpaths against a list of expected results; in
regress_par.sh). lathe_oracle.py now reads 2018 parts (record length 0x2940, NCI records 8 bytes longer) and prints `SKIPPED` with the reason for a part
it cannot read; it adds the tool plane's origin to the stored side (the NCI is written without it, lathe_nci_records.md 1.1) and compares the profile
section of a canned rough. tien.mcam was posted by Mastercam to codetien.NC (diameter X) as well.

| part: op | before | after |
|---|---|---|
| lathe.mcam_8 1 Rough | MATCH 107 | MATCH 107 |
| lathe.mcam_8 2 Rough | DIFFERS 84 / 85 | the same (user decision Q-LR5, see below) |
| millturn.mcam_8 1, 2, 3, 4, 5, 8, 14 | MATCH | MATCH |
| millturn.mcam_8 7 Rough | refused | refused (remaining stock mode); later that day MATCH 63, max 1.6e-10 |
| tien 1 - 6 Canned rough | refused | MATCH 11, 271, 211, 133, 90, 49 (+ profiles), max 5.5e-13 |
| tien 7 Finish (face) | refused | MATCH 4 |
| tien 8 - 11 Finish, 13 Cutoff, 14 Groove, 16 Thread | MATCH (read by hand before) | MATCH |
| tien 12 Finish | refused | MATCH 7 |
| tien 15 Groove | refused | stored 30 / ours 31: MATCH after the clearance pass with only this op selected |
| TUTORIAL #1 .mcam 1 Face | refused | MATCH 11 |
| TUTORIAL #1 .mcam 2 Rough | refused | MATCH 24 |
| TUTORIAL #1 .mcam 3 Finish | refused | MATCH 5 |
| TUTORIAL #1 .mcam 4 Groove, 6 Point | MATCH | MATCH 58, 1 |
| TUTORIAL #1 .mcam 16 Cutoff | DIFFERS 8 / 9, max 8.625 | MATCH 8 |
| TUTORIAL #1 .mcam 21 Face | refused | MATCH 3 |
| TUTORIAL #1 .mcx-9 1, 2, 4, 23 | refused | MATCH 11, 24, 5, 11 |
| TUTORIAL #1 .mcx-9 6, 8, 18 | MATCH | MATCH 58, 1, 6 |

- The stock each op leaves is compared too (the copies Mastercam stores with the op, op +0xb40 .. +0xb50, +0xb84): 38 ops have the same entities within 1e-12.
  Not compared: millturn 8 (2026-12-17: its computed end rapid, which the stored op does not have, is cut too). tien 16 (a thread) and millturn 7 are.
- Cutoff op 16: the stored toolpath has been through Mastercam's lathe clearance pass (lathe_nci_records.md 4.9), which takes the corner of the first
  rapid away after a forced tool change. Ported.
- tien 15: as generated (op 14 before it, the same tool) the op starts with a 0x200 corner; the stored one has none, which is what the clearance pass
  leaves when op 15 is selected, with op 14 or without (it is not in codetien.NC either): the two ops have different NC files (op +0x170), so CompareOpsTC
  makes a tool change of it. Neither op is stored as selected, so the test asks for the pass by hand: result MATCH-ALONE.
  Its pull-backs (0.05 mm, flush with the slot) count as a tool collision in DiffB1B2; Mastercam asks, the port goes on with a warning.
- lathe.mcam_8 op 2: ours writes one more rapid to the home position at the end (Z 3.76439 X 4.032, flag 0x800). WriteHomePosPts, CalcHomePosPts,
  SendLToolHome and the clearance pass with this part's data all give it. The pass would leave it out with a following operation of the same tool
  selected (retract mode 5); whether that was so when the part was saved cannot be seen in the file.
- The C-axis drill ops of millturn.mcam_8 (9, 10, 11) stay refused. `bnci_drill 0x180067cf0` sends a drill with rotary axis type 2 / 3 (op +0x958, +0x95a) to
  its own engine FUN_1800698a0 (1100 lines: a tool plane per hole from get_drill_direction 0x18006f650, retracts between holes, records 1018 / 1019 / 1025),
  NOT PORTED. FUN_1800733d0 / FUN_180076750, named here before, are the point picking's test for a hole already chosen, not part of the generation.
- millturn.mcam_8 op 8: since the ID end moves are computed (2026-12-17) one end rapid more than stored, as lathe.mcam_8 op 2 (lathe_nci_records.md 4.8).

## 2026-11-28: Lathe Groove (Chain) (branch lathe-groove, from lathe-new-cutoff)
Run: as below (the three parts), after `make -C viewer -j4 cam_cli`. lathe.mcam_8 1 / 2 and millturn 1 / 2 / 3 / 4 / 5 / 8 / 14 MATCH, millturn 7 refused
(unchanged). lathe_oracle.py now lists opcode 68 ("Groove (chain)"): the tutorial's op 4 is REFUSED unpatched (the stock boundary op +0xb68:
GrvOuterBdryCtour NOT PORTED; also its view origin and its mill-turn machine group). The stored Groove ops on this machine: formats/lathe_groove_cutoff.md 4.1
(op 4 is the only one with NCI; no opcode 62 op with NCI exists here).
tools/tests/lathe_groove_test.sh: op 4 with the view origin patched to 0, op +0xb68 patched to 0 and ToolTouchesComponent / CalcRapidPts taken as "no
components" (LATHE_GROOVE_TOUCH_NONE=1) - all three EXPLICIT stand-ins - gives **all 58 stored moves** (47 rough + 11 finish; kind, point, feed; max
dev 6.6e-8: the chain's top 1.17499993 against the stock's 1.175 in the rough's clearance X). lathe_axis / face / tool / cutoff tests OK;
lathe_newop_oracle.py --save unchanged (rgh1 CUT-MATCH / MATCH, rgh2 CUT-MATCH (after reopen the context G0, 13.8), rgh_mt2 / fin5 / fin8 CUT-MATCH,
fin4 / drl3 / drl14 MATCH, fin4_copy / drl14_copy / cut16 refused).

## 2026-11-28: Lathe Thread (branch lathe-thread)
No stored Thread (opcode 63) with NCI exists on this machine: searched every part file (0x98 header) under ~/mastercam-re/files, the shared Mcam2017
folder, <mastercam-samples> (912 parts) and tools/tests/screenshots/PARTS - opcode 63 only in the LATHE_INCH / LATHE_MM defaults /
operations files (and hashed copies of them), which carry no NCI; no .nci file anywhere. So the Thread engine (lathe_thread.c) has **no oracle**:
UNVERIFIED. lathe_oracle.py now also compares records 200 / 201 field by field for a Thread (cam_cli --lthread), ready for a stored op. The local run
(lathe.mcam_8, millturn.mcam_8, the Mill-Turn tutorial) is unchanged: lathe.mcam_8 1 / 2 and millturn 1 / 2 / 3 / 4 / 5 / 8 / 14 MATCH, millturn 7
refused, the tutorial's six ops refused as before.

## 2026-11-28: Lathe Cutoff (branch lathe-new-cutoff)
Run: `ulimit -v 4000000; python3 tools/tests/lathe_oracle.py OUT ~/mastercam-re/files/lathe.mcam_8 ~/mastercam-re/files/millturn.mcam_8
"<mastercam-samples>/net/emastercam-training/2017/Mastercam 2017 Mill-Turn Training Tutorial Files/TUTORIAL #1 TURNING TOOLPATHS.mcam"`
(the tutorial part added: the only stored Cutoff found on this machine, op 16). lathe.mcam_8 1 / 2 and millturn 1 / 2 / 3 / 4 / 5 / 8 / 14 MATCH, millturn
7 refused (unchanged). The tutorial's ops: 1 / 21 Face and 16 Cutoff refused (planes with an origin; op 16 also op +0xb80 = 2 and op +0x292), 2 Rough
(stock polygon), 3 Finish (lead out extension), 6 Point - all refused. Open item 5 (Cutoff end shape and retract): the retract and the end shapes
are ported (lathe_groove_cutoff.md 2.9); op 16 with its planes' origin / +0x292 / +0xb80 record-patched gives the stored cut moves bit for bit
(tools/tests/lathe_cutoff_test.sh); the end shapes have no stored op (UNVERIFIED).

## 2026-11-28: the start / end-of-operation rapids (branch lathe-rapids)
`ulimit -v 4000000; python3 tools/tests/lathe_oracle.py OUT ~/mastercam-re/files/lathe.mcam_8 ~/mastercam-re/files/millturn.mcam_8` after
`make -C viewer -j4 all` (lathe_rapid.c, formats/lathe_nci_records.md 4.8):

| part | op | type | 2026-11-27 | now | how the start / end moves are made |
|---|---|---|---|---|---|
| lathe.mcam_8 | 1 | Rough | CUT-MATCH | MATCH | start: at home, CalcHomePosPts gives none; end: the 0x800 G0 to X 5.0 = RapidAroundOtherSpindle (the right spindle's stock / chuck) |
| lathe.mcam_8 | 2 | Rough | CUT-MATCH | MATCH | start: at home (tool change), CalcHomePosPts' corner (Z 3.44334, X 4.032) flag 0x1000; end: **refused** (needs the stock as cut by the op); the stored op has none |
| millturn.mcam_8 | 1 | Face | MATCH | MATCH | at home, no points; end: none |
| millturn.mcam_8 | 2 | Rough | CUT-MATCH | MATCH | start: op 1's stored end point -> QuickTestRapidMoveOdId both types clear -> BreakRapidMove's corner (0x200); end: none |
| millturn.mcam_8 | 5 | Finish | CUT-MATCH | MATCH | start: op 4's stored end (op 4 itself is refused) -> corner (Z 1.132, X 0.71534); end: **refused** (cut stock); stored has none |
| millturn.mcam_8 | 8 | Finish | CUT-MATCH | MATCH | start: ID boring bar; both OdId QuickTests hit the stock, QuickTestRapidMoveRhLh (type 2) passes with +0x250 = 0 -> corner (Z 1.00595, X 0.35914); end: **refused** (ComputeWeirdIDCase); stored has none |
| millturn.mcam_8 | 3, 14 | Drill | MATCH | MATCH | the rapids refused (drill tool outline MakeDrillingToolGeo not ported): moves as before; stored has no start / end G0 |
| millturn.mcam_8 | 4 | Finish | REFUSED | MATCH (after merging master d309012, lathe-subloops) | start: at home (tool change from the drill), no points; end: **refused** (cut stock); stored has none |
| millturn.mcam_8 | 7 | Rough | REFUSED | REFUSED | remaining-stock mode (user decision Q-LSL1: stays refused) |

Re-run after the merge of master d309012: lathe.mcam_8 1 / 2 and millturn 1 / 2 / 3 / 4 / 5 / 8 / 14 MATCH, 7 refused.
So 4 of the 9 compared ops have their end moves refused (lathe 2, millturn 4 / 5 / 8); their stored ops have none, which is why they match - the port does not claim Mastercam
writes none there. The lathe unit tests (lathe_axis / lathe_face / lathe_tool) pass.

### 2026-11-28 later: the stock cut by the op (user decisions Q-LR1..4, lathe_nci_records.md 4.8)
With update_boundaries_linear / _arc -> ToolDiffLinArc ported, SendLToolHome works on the stock as cut by the op's own moves (no refusal):

| part | op | type | now | end-of-op moves |
|---|---|---|---|---|
| lathe.mcam_8 | 1 | Rough | MATCH | made: the 0x800 G0 to X 5.0 (as stored) |
| lathe.mcam_8 | 2 | Rough | **DIFFERS** (was MATCH with the end refused) | made: one 0x800 G0 to (Z 3.76439, X 4.032); **the stored op has none**. Start (0x1000 point) still matches; the cut stock has the stored after-stock's entity count (5). Not explained yet (open item, TODO.md) |
| millturn.mcam_8 | 1 | Face | MATCH | rapids refused then: SetCutoffState of a Face feed move (LHTool); ported 2026-12-17 |
| millturn.mcam_8 | 2 | Rough | MATCH | made: none (as stored) |
| millturn.mcam_8 | 3, 14 | Drill | MATCH | rapids refused (drill tool outline) |
| millturn.mcam_8 | 4 | Finish | MATCH | made: none (as stored) |
| millturn.mcam_8 | 5 | Finish | MATCH | made: none (as stored) |
| millturn.mcam_8 | 7 | Rough | REFUSED | remaining-stock mode (Q-LSL1) |
| millturn.mcam_8 | 8 | Finish | MATCH | refused: GetVirtualPoint for an ID move (ComputeWeirdIDCase, not ported); stored has none |

The cut stock was checked by entity count against each op's stored after-stock (lathe_nci_records.md 4.8: all six equal).

## 2026-11-28: lthcc1 (make_subloops) ported, Finish through lathe_toolcomp.c (branch lathe-subloops)
Run: `ulimit -v 4000000; python3 tools/tests/lathe_oracle.py OUT ~/mastercam-re/files/lathe.mcam_8 ~/mastercam-re/files/millturn.mcam_8` after
`make -C viewer -j4 all`. Changes: lthcc1 in full (formats/lathe_toolcomp.md 17) for Finish ('F') and Rough (part 'R' 0.0, stock copy 'R' -1 / +1)
instead of refusing a segment behind the tool's edges; Finish's offset = OffsetContour's lthcc0 'F' in lathe_toolcomp.c (18: the mcce substitute
for ccomp_pock_from_ctour first, OffsetCtourInfo when it fails, ShiftCtourInfo, the second lthcc0 for a negative stock, unbreak_ctour_arcs).

| part | op | type | before (bb7d79c) | now | detail |
|---|---|---|---|---|---|
| millturn.mcam_8 | 4 | Finish | refused (lthcc1 make_subloops) | **MATCH** | 7 moves, max dev 8.95e-16 (the run behind the back edge moved by (-0.0602, -1.1496), the loop cut) |
| millturn.mcam_8 | 7 | Rough | refused (remaining stock) | refused | decoded (lathe_rough_rest.md 12 / 13), not ported: MCMachineDef intersections unread, OptimizeCompInControl on the stock, multi-section part |
| lathe.mcam_8 1 / 2, millturn 2 | | Rough | CUT-MATCH | CUT-MATCH | unchanged (same max dev) |
| millturn 5 / 8 | | Finish | CUT-MATCH | CUT-MATCH | unchanged (1.29e-15 / 1.30e-15) |
| millturn 1 / 3 / 14 | | Face / Drill | MATCH | MATCH | unchanged |
tools/tests/lathe_axis_test.sh, lathe_face_test.sh, lathe_tool_test.sh: OK.

## 2026-11-27: the local parts (~/mastercam-re/files), branch lathe-rough-cc
`tools/tests/lathe_oracle.py` was missing in this checkout and is rewritten: for every stored lathe op (opcodes 60 .. 67, 71, 72) of the given parts /
directories it reads the op's NCI section (from its -2 record, +0x1c = op id; llin / larc / l81 layouts of formats/lathe_nci_records.md 2.1 / 2.4, the
l81 drill cycle expanded to the G0 Zc / G0 Zr / G1 depth moves) and compares it with `viewer/cam_cli PART fileop ID --moves-full F` (new option: the
moves with arc tags and feeds at 17 digits; `--movesf` prints the feed with 4 decimals, which made -0.00315 / -0.01181 look different). A move matches
when its kind (G0 / G1 / G2 / G3), end point and arc centre agree within 1e-4 and, for feed moves, the feed within 1e-9. Results: MATCH, CUT-MATCH
(the same once up to 3 leading / trailing stored G0 are set aside: the start / end-of-operation moves, shown with their NCI flag words), DIFFERS (first
differing move, max deviation), REFUSED (cam_cli's message). Run:
`ulimit -v 4000000; python3 tools/tests/lathe_oracle.py OUT ~/mastercam-re/files/lathe.mcam_8 ~/mastercam-re/files/millturn.mcam_8` (summary in OUT/summary.tsv,
one OUT/PART_ID.cmp listing per compared op).

| part | op | type | cc | before (gh-sync 2c8b816) | now | detail |
|---|---|---|---|---|---|---|
| lathe.mcam_8 | 1 | Rough | 0 | refused (cc 0) | CUT-MATCH | 106 cut moves, max dev 2.9e-13; stored ends with a G0 to X 5.0 (flag 0x800, WriteHomePosPts) not made |
| lathe.mcam_8 | 2 | Rough | 0 | refused (cc 0) | CUT-MATCH | 83 cut moves, max dev 1.4e-14; stored starts with a G0 at the home position (flag 0x1000) not made |
| millturn.mcam_8 | 2 | Rough | 0 | refused (cc 0) | CUT-MATCH | 65 cut moves, max dev 9.0e-13 (stock X 0.01 / Z 0.005: ShiftCtourInfo); stored starts with the add_rapid_pts corner G0 (flag 0x200) from op 1's end, not made |
| millturn.mcam_8 | 7 | Rough | 0 | refused (cc 0) | refused | remaining-stock mode (op +0xb68 = 1 with prm +0x2e8: FindOverlapAreas) and the stock from the op's stock polygon (OuterBdryCtour): NOT DECODED |
| millturn.mcam_8 | 1 | Face | 0 | match | MATCH | 3 moves |
| millturn.mcam_8 | 3 | Drill | 0 | match (feed shown as differing by the 4-decimal output) | MATCH | 2 moves |
| millturn.mcam_8 | 14 | Drill | 0 | match | MATCH | 3 moves |
| millturn.mcam_8 | 4 | Finish | 0 | refused | refused | a segment behind the tool's edges (lthcc1 make_subloops: NOT PORTED) |
| millturn.mcam_8 | 5 | Finish | 0 | cut moves match | CUT-MATCH | 13 cut moves; the add_rapid_pts corner G0 (0x200) from op 4's end not made |
| millturn.mcam_8 | 8 | Finish | 0 | cut moves match | CUT-MATCH | 13 cut moves; the same leading 0x200 G0 |

What changed for Rough (formats/lathe_toolcomp.md 16): lthcc0 'R' through OffsetCtourInfo / OffsetLatheCtour (start / end rays, fillets, loop removal),
ShiftCtourInfo, lthcc2_rough, WriteCutList's tool-tip shift, the exact quadrant breaking (break_arcs_into_q / break_arc_q). The one difference left on all
three matching ops is the start / end-of-operation rapid (open item 6 below).

## 2026-11-26: the web parts (another checkout)

First oracle for the lathe ports: public tutorial parts with stored NCI (Mastercam's lathe tutorial "Hose Nozzle", mill-turn CHAP parts, custom-tool exercises), outside git in
`~/mastercam-re/webparts/` (formats/solid_oracle.md). Run: `tools/tests/lathe_oracle.py OUT ~/mastercam-re/webparts` (build viewer/cam_cli first).

## Result (files deduplicated by content; the lesson files repeat the same operations)
| op | stored ops | match | differ | refused | distinct ops matching |
|---|---|---|---|---|---|
| Face (66) | 29 | 8 | 0 | 21 | 2 |
| Finish (61) | 39 | 13 | 2 | 24 | 4 (Hose Nozzle ops 3 and 6, two custom-tool exercises) |
| Drill (64) | 9 | 4 | 0 | 5 | 2 |
| Rough (60) | 32 | 0 | 0 | 32 | - |
| Cutoff (67) | 8 | 0 | 0 | 8 | - |

Before this day's changes no stored Finish regenerated (lead in/out refused behind an OptimizeCompInControl refusal).

## Changed
- Finish: the "optimise compensation in control" box is no longer refused (the routine runs for compensation type 1 only; lathe_plunge_lthcc1.md 7).
- Face and Finish: lead in / out vectors ported for the one form the parts use (user vector, mode 0, op feed): start = point - v, end = point + v; with a lower-turret tool
  (op +0x540 not 1 / 3 / 4) X is mirrored. Checked by matching toolpaths for Finish with an upper-turret tool. The mirroring is measured on the stored moves of every lower-turret
  Face / Finish op, but none of those regenerates yet (their view planes are refused), so no regenerated lower-turret or Face lead has been compared.
- Finish: lthcc2_finish's end handling (0x1800b03d0, special_case 0x1800b11f0): a first / last line along Z or X keeps its free end on the part (it was shifted a tool radius short).

- Plunge / undercut removal ported (viewer/lathe_plunge.c: apply_maximum_plunge_angle and the four RemoveLatheCtour* functions; Finish and Rough). Before, Finish cut into a groove that
  Mastercam skips; the six stored ops with that groove now match move for move (50 moves each). A chain with a segment behind the tool's edges after that step is refused
  (lthcc1's make_subloops is not ported). Checked on real parts: selection 0 (the groove case) and selection 1 where the tilted passes change nothing; the Back / Front angle edits
  actually changing a contour have not been compared (tools/tests/lathe_plunge_test.sh covers selections 0-3 in closed form).

## Open, by number of stored ops
1. Views / tool planes other than Top + the measured lathe plane (21 Face, 16 Finish, 4 Drill): e.g. view 1 with an origin (-145, 0, 0) and tool plane rows (0,-1,0)(0,0,-1)(1,0,0);
   view 19 with tool planes 20 / 21. XY_to_lathe is decoded (lathe_nci_records.md 1.1); the contour side of the chain, entry points and the stock are not re-checked for them.
2. Rough with compensation in the computer (26) - lthcc0 / 1 / 2_rough; spline chains (6). 2026-11-27: ported (lathe_toolcomp.md 16); the 3 local ops give
   the stored cut moves; the web parts were not re-run (not on this machine). Still refused: (lthcc1 with a flagged segment: ported 2026-11-28), a cut ending on the
   stock with cc in the computer (FindCutPoints 'S'), remaining-stock mode.
3. Finish: compensation in control (8).
4. Finish, the 2 differing: one rapid that depends on the previous operation's end (op 16: the first move in one lesson file, the last in another).
5. Cutoff end shape (6) and retract (2).
6. (2026-11-27) The start / end-of-operation rapids, on every local op that otherwise matches: (a) flag 0x200: `add_rapid_from_prev_pt` -> `add_rapid_pts`
   (BreakRapidMove corner) from the previous operation's last NCI point when the previous op of the machine group leaves it (`init_prev_lathe_prms`;
   decoded, lathe_nci_records.md 4.1 / 4.4 / 4.6, not ported: fileop regenerates one op without the previous op's end point); (b) flags 0x1000 / 0x800 /
   0x400: the home-position moves of `WriteHomePosPts` / `SendLToolHome` when components (chuck / tailstock) are defined - `CalcHomePosPts`,
   `GetClearInitPoint` NOT DECODED (lathe_nci_records.md 4.4 / 4.5).
   2026-11-28 (user decision Q-LRC1: port (a)): stopped at a decode gap, not ported - lathe_nci_records.md 4.7. (a) applies to millturn ops 2 / 5 / 8 (no
   tool change); lathe.mcam_8 op 2 changes tool, so its leading G0 is case (b). With a stock defined ComponentsDefined is 1 and CalcRapidPts takes the
   component branch (CalcRapidPtsOdId / QuickTestRapidMoveOdId / GetYCoord / CheckRapidMove: NOT DECODED); BreakRapidMove's tolerance is decoded
   (1e-4 in / 0.001 mm). The table above is unchanged on 2026-11-28 (re-run: same results).
   2026-11-28 later (branch lathe-rapids): decoded and ported (lathe_nci_records.md 4.8), table "2026-11-28" at the top. Still open: the end
   moves that need the stock as cut by the op (update_boundaries_linear / ToolDiffLin / DiffB1B2), ID GetVirtualPoint (ComputeWeirdIDCase),
   drill / groove / thread tool outlines.
7. (2026-11-27) tools/tests/lathe_face_test.sh case 3 "entryexit: not refused" failed on gh-sync (lathe_face.c ports the entry / exit vectors since
   2026-11-26). 2026-11-28 (user decision Q-LRC2): the case now checks the vector moves; LATHE FACE TEST OK.
