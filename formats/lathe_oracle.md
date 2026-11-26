# Lathe ports checked against Mastercam-stored toolpaths (2026-11-26)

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
2. Rough with compensation in the computer (26) - lthcc0 / 1 / 2_rough; spline chains (6).
3. Finish: compensation in control (8).
4. Finish, the 2 differing: one rapid that depends on the previous operation's end (op 16: the first move in one lesson file, the last in another).
5. Cutoff end shape (6) and retract (2).
