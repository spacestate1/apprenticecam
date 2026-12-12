# Cutter compensation audit (2026-12-06, branch ccomp-audit)

User request: "Cutter compensation is important; review that we have it right everywhere." Every place compensation exists in
apprenticeCAM against decoded Mastercam 2017 and the corpus' stored NCI. Statuses: **OK** (ours = Mastercam, cited / checked),
**WRONG** (ours differs from decoded Mastercam), **NOT DECODED** (Mastercam's behaviour not read; ours refuses or leaves it out),
**NOT PORTED** (decoded, not in ours), **DEV** (an approved deviation, decision cited). Earlier decode notes this builds on:
formats/post.md "Cutter compensation in control", formats/mcmill_2d_engines.md 0.3a / 1.3 / 4.4, formats/contour_100_plan.md,
formats/x9_contour_flow_compare.md, formats/lathe_toolcomp.md, formats/opdlg_port_audit.md 9.

## 1. The common rules (mccore, decoded)

| item | Mastercam 2017 | ours | status |
|---|---|---|---|
| type record 0x5d0 (op +0x568) | 0 Computer, 1 Control, 2 Wear, 3 Reverse wear, 4 Off | `ct_comp` / `mc_comp` (cam_fileop.c) | OK |
| direction 0x5d2 (op +0x56a) | 0 left, 1 right of the chain's direction | `side` + `side_rel` (contour), `mc_comp_right` (slot / circle / helix / thread) | OK |
| offset | `cc_in_computer` 0x18009de10: `(t & 0xfffc) == 0 && t != 1` (0 / 2 / 3: the path offset by D/2) | cam2d_ops.c `cc_in_computer`, cam2d.c (R = 0 for Control), lathe_toolcomp.c `ltc_cc_in_computer` | OK |
| codes in the NCI | `cc_in_control` 0x18009de30 (1 / 2 / 3); `cc_control_gcode_2` 0x18009dde0: Control / Wear left 41, right 42, Reverse wear swapped; stop 140 (0x8c) | nci_write.c `cc_control_gcode` (the 1013 record), the engines' tags (sections 2, 3) | OK |
| `stop_cc` 0x1808cd7b0 (decomp/mccore_cc.c l.325) | writes NCI 1004 when `cc_in_control(type)`; the contour loop calls it after **every** pass (decomp/mcmill_ctour.c l.1763), the circle / helix / pocket writers after their 140 | nci_write.c: 1004 after a 140 and after a `Move.stopcc` move | OK (fixed, 3.1) |
| roll cutter 0x5d3 | `set_min_fil_angle`: 0 None = pi, 1 Sharp = 0.785398, 2 All = 0.01 (mccore 0x1802c8930) | cam2d.c ct_offset / ctoff_port, pocket `pk_roll` | OK (contour oracle: 135 / 149 user contour ops exact, oracle_results.md) |
| optimize cutter comp in control 0x5d4 (op +0x56c) | FUN_180051990 l.56077-56150: Control, D > tol, types 2D / chamfer / ramp / remachining | cam2d.c ct_optimize (closed; open through the port) | OK (no corpus op: unverified) |
| infinite look ahead 0x1238 | ccomp_pock_from_ctour flag 0x20000 to MCCECalcContourOffset | off: refused when the offset is not the port's | NOT DECODED (MCCE flag), refused |
| tip comp | op_is_tip_comp 0x1800c7380 (the 1013 +0x30 byte); contour 0x1231 Tip / Center | nci_write.c tip_comp, cam2d.c ct_tipcomp | OK |

## 2. Matrix per operation

Columns: type handling (Computer / Control / Wear / Reverse wear / Off), side, codes in the NCI, leads with control comp, failure
message, posted NC. Evidence: the oracle named, or "decomp" when only the code was read.

| op | types | side / direction | NCI codes (41 / 42 / 140, 1004) | lead / control | failure | post | evidence |
|---|---|---|---|---|---|---|---|
| Contour 2D | OK all 5 (Control on the chain, Wear / Rev on the D/2 path) | OK (free side = 0x5d2 along the chain, `pass_cc_tag`) | **WRONG -> fixed**: 140 at every pass end where Mastercam leaves it off ("Exit on last depth cut only", 3.1) | ours: Control needs an exit line (refused otherwise; the G40 move); CC-2: Control with enter-on-first-depth-only alone refused by the post | OK: "Cutter compensation not successful" (mcmillres 2388, x9_contour_flow_compare.md) | G41 / G42 D / G40, **WRONG -> fixed**: modal (3.2) | ccomp_nci_oracle.py: 12 / 12 (was 8 / 12); nciw_oracle |
| Contour 2D chamfer | OK (Control at R - D/2, contour_100_plan.md "2D chamfer with Control") | OK | OK (pass_cc_tag) | as 2D | as 2D | as 2D | decomp only (no corpus op) |
| Contour Ramp / Oscillate | OK (drivers' cc_in_computer) | OK (side flipped per open lap, rmp_cc_tag) | OK (FUN_1801fe8d0 record 2 / last, contour_100_plan.md) | as 2D | ours refusals | as 2D | decomp only |
| Contour Remachining | OK (cam2d_remach_gen.c bv7 / pass_cc) | OK ('L' / 'R' of the remachining chain) | OK (pass_cc_tag) | as 2D | rm_ccomp_pock refusals | as 2D | decomp only |
| Contour 3D | Computer / Off | OK | NOT DECODED with compensation (connect_3d_moves, contour_100_plan.md) - refused | - | - | - | TODO.md 1043 |
| Contour Tab Cutoff | Control / Wear / Rev refused | - | NOT DECODED (the cutoff writer's records 2 / 3 / last, l.8164-8177) | - | - | - | refused, message |
| Pocket (rough) | Computer only (GeneratePocketToolpath l.313553) | OK (pk climb) | OK: none (1013 +0x18 = 0 outside the finish, nci_write.c l.394) | - | pocket's own | - | ccomp_nci_oracle BLOCK op 3 |
| Pocket finish 0x13a8 | OK all 4 (Control on the boundary + stock) | OK (`climb` = 'L' -> 41, FUN_1801cd200 l.318650-318663) | OK (first entity 41 / 42, last 140) | ours: Control needs a kept exit line | NOT DECODED for the finish offset | as Contour | ccomp_nci_oracle: BLOCK op 3 (2017 / X9) MATCH |
| Slot Mill | Computer / Off; Control / Wear / Rev with MCAM_CUTTER_COMP=1 | OK (`mc_comp_right`) | OK with the switch (FUN_180218410 record 2 / last on the finish passes); without it Wear is cut as computer with **no codes** - DEV (B7-4) | arc entry refused by the post | "offset failed" warning 0x954 | as Contour | decomp only |
| Thread Mill | as Slot | OK (FUN_1802374d0 side byte: ID !cw, OD cw) | OK with the switch (FUN_180236810); DEV without (as Slot) | code on an arc refused by the post | - | as Contour | thread_oracle 7 ops computer; control: decomp only |
| Circle Mill | Computer / Wear / Rev cut; Control with MCAM_CUTTER_COMP=1 (CC-1), else refused | OK (`mc_comp_right` = cw) | OK (ported 2026-12-06, CC-1, 3.3): FUN_180042070's code on record `*param_8` and 140 on record n - `*param_8` of the finish circles, with the switch; without it none - DEV (B7-4, as Slot / Thread) | Mastercam's lead radius for control only (`D/4 + R/2`, ours cm_circle) OK | warning 0xa56 | as Contour | ccomp_nci_oracle RULE 4 / 4 (Wear motion = Mastercam's stored); scene cm_cc_ctl |
| Helix Bore | as Circle Mill | OK | **NOT DECODED**: FUN_180145ba0 writes cc_control_gcode at record `param_6` (`param_4`) and 140 on the last (`param_5`); the callers' arguments not read (mcmill_2d_engines.md 6) | lead 0.55 D for control only (hb_lead_r) OK | warning 0xa56 | as Circle Mill | decomp |
| Facing | no compensation (bnci_face) | - | - | - | - | - | mcmill_2d_engines.md 8 |
| Engrave | Compensation Off (cam_contour_engrave_compat) | - | - | - | - | - | TODO.md 2126 |
| Chamfer (Contour type 2D chamfer) | see Contour 2D chamfer | | | | | | |
| Dynamic / Area Mill / Peel | not read by our engines | - | NOT DECODED (finish pass compensation 2833 / 3301 combos: record offsets not decoded, opdlg_port_audit.md) | - | - | - | corpus: 43 2D HS ops, none with codes |
| Dynamic Contour | direction 3328 = ours "Outside / Inside" | NOT DECODED (opdlg_port_audit.md 832) | NOT DECODED (3324 finishing compensation) | - | - | - | - |
| Blend / Model Chamfer | no compensation in our engines | - | NOT DECODED | - | - | - | - |
| Lathe Rough | Computer / Off ported (lathe_toolcomp.c); Control / Wear / Rev refused | OK (op +0x56a) | NOT PORTED (enter_contour's G41 / G42 words) | - | lthcc refusals | - | lathe_oracle (lathe_oracle.md) |
| Lathe Finish | Computer / Off; others refused | OK | NOT PORTED | - | - | - | lathe_oracle |
| Lathe Groove finish | Computer only; others refused | OK | NOT PORTED | - | - | - | lathe_groove tests |
| Lathe Cutoff | Computer only (set_cutoff_cutter_comp 0x1800242d0); others refused | OK | NOT PORTED | - | - | - | lathe_cutoff_dll_oracle |
| Lathe Face | Computer / Off; others refused | OK | NOT PORTED | - | - | - | lathe_face_test |
| Lathe Thread | no compensation | - | - | - | - | - | - |
| Stored NCI with codes (any op, not regenerated) | - | - | - | - | - | refused by the post (Q32) | post.md |

Tally of the findings (one per item that is not OK; everything else in the tables is OK):
- **WRONG 3, all fixed here**: Contour's 140 with "Exit on last depth cut only" (3.1); the post's non-modal G41 / G42 (3.2); the
  first / last depth only checks ignored on an op made in the dialog (3.2a).
- **NOT PORTED 5**: the control words of Lathe Rough / Finish / Groove / Cutoff / Face (refused with a message). (Circle Mill
  codes, 3.3: ported 2026-12-06, CC-1.)
- **NOT DECODED 8**: Contour 3D with compensation; Tab Cutoff codes; Helix Bore writer arguments (3.4); Infinite look ahead off (the
  MCCE flag); Peel / Dynamic / Area finish compensation records; Dynamic Contour direction; Dynamic Contour finishing compensation;
  Blend / Model Chamfer (no compensation read). Each is refused or left out, none silently cut wrong except Helix Bore / Circle Mill
  Wear (computer path, no codes - the toolpath itself is right).
- **DEV 3** (approved, B7-4 / CC-1): Slot Mill / Thread Mill / Circle Mill codes only with MCAM_CUTTER_COMP=1.

## 3. Findings

### 3.1 WRONG (fixed): Contour - a G40 at every pass end with "Exit on last depth cut only"
**Mastercam.** The contour pass writer FUN_180056be0 (decomp/mcmill_all.c l.59875-59890) puts 140 on the pass's last record only
when its `param_11` is 0. FUN_18005b340 passes `param_11 = op +0x908 && !(depth == depth count && pass == pass count)` at all three
of its calls (mcmill.dll 0x18005d0d4-0x18005d11f, 0x18005d81f-0x18005d875, 0x18005ed16-0x18005ed65; the registers r12w = depth,
`*0x180303310` = depth count, si = pass, r13w = pass count, the same ones as the lead application's 0x18005ccb7-0x18005cd41).
op +0x908 = record 0x970 "Exit on last depth cut only" (cui_opfields.inc 3013 / 25179). So a pass that skips its exit stays in
compensation into the next pass; every pass still writes its 41 on record 2, and `stop_cc` (1004) follows every pass (l.1763).
**Corpus.** Handbook Volume 1 BLOCK (2017 .mcam and X9 .mcx-9), ops 1 and 2 (Wear, 0x970 = 1, two passes / five depths): stored
codes 41 at records 2, 14 (op 2: 2, 14, 25, 35, 45) and one 140 at the last record; 1004 after every pass.
**Ours (before).** `pass_cc_tag` (viewer/cam2d.c) put 140 on every pass's last move: 4 ops of the oracle differed.
**Risk on a machine (high).** With MCAM_CUTTER_COMP=1 and Control: those passes have no exit lead (lead_skip), so the G40 was on the
last *cut* move - LinuxCNC applies G40 to that block's own move, the tool centre goes to the programmed point on the part outline:
a gouge of one tool radius at every intermediate pass end.
**Fix.** pass_cc_tag leaves the 140 off when `lead_skip & 2` (the same expression) and marks the move `Move.stopcc` (new field,
viewer/mcam_load.h): nci_write.c writes the 1004 after it (also when the record itself is dropped as a repeat); the Line/Arc filter
(cam_filter.c) and Smoothing (cam_smooth.c) carry the flag and break at it as at any 1004 record (mccore FUN_180944830: a record
other than 0-3 / 1000-1002 / -6 / -7 flushes the list, decomp/mccore_filter.c l.462-470 / 548-549; the filter now also flushes
after a 140 move - the 1004 that follows it - which matters only when a feed move follows; no user op has compensation codes).
**Check.** tools/tests/ccomp_nci_oracle.py: 12 / 12 corpus ops MATCH (codes by position and XY, 1004 positions); before 8 / 12.

### 3.2 WRONG (fixed): the post wrote G41 / G42 on every 41 / 42 record
The stock post's `pccdia` (generic_fanuc_3x_mill.pst l.997-1001): `sccomp` is a string select on `cc_pos$` (`fstrsel scc0 cc_pos$
sccomp 3 -1`) - written when `cc_pos$` changes; D is forced only then (`prv_cc_pos$ <> cc_pos$`). Checked with our MP interpreter
(viewer/mp mp_cli + generic_fanuc_3x_mill.pst) on BLOCK.mcam's stored NCI: `N112 G41 D1 X-.4436 Y-1.6414 F20.` ... `N158 G1 G40
X-.575 Y-1.1972` - op 1's second 41 is not written; op 2: one G41 D1, one G40. Ours (nc_post.c post_line) wrote every 41: after
3.1, the second pass would have posted `G41 D1` while compensation is on - LinuxCNC refuses a G41 / G42 while compensation is on.
**Fix.** nc_post.c tracks the compensation in force (`Post.ccpos`, the pst's prv_cc_pos$): G41 / G42 D only when it changes, G40 only
when on. check_cutter_comp follows the same state: the entry-length and arc checks apply to the codes that are written; a 41 <-> 42
change while on (the pst would write it; LinuxCNC refuses it) is refused (ours - no Mastercam op found that does it).
**NC diffs.** None on existing output: every 41 / 42 our engines wrote before this branch followed a 140 or the op's start. The
user's programs: no user op has compensation codes (149 contour ops Computer / Off, opdlg_port_audit.md 9) and MCAM_CUTTER_COMP is
off by default - `post_identity.sh` / postreg unchanged (section 5).

### 3.2a WRONG (fixed): "Enter / Exit on first / last depth cut only" ignored on an op made in the dialog
The checks 25159 / 25179 (and 25333 / 25375: plunge after first / retract before last move) are generic record fields
(cui_opfields.inc: 0x928 / 0x970 / 0x992 / 0x993). The dialog stored them as record edits, but gen_contour reads `lead_xflags`,
which only cam_params_from_patches (cam_fileop.c) set from those edits - when the part was read again. A Contour made or edited
in the app ignored them until a save / reopen: with Control compensation each depth got its own G41 entry and G40 exit (found by
the scene ct_cc_lastdepth). Fix: cui_opdlg.c pf_put mirrors the four bytes into `lead_xflags` (the bits of cam_fileop.c LEADS).
NC changes only for ops whose dialog sets one of those checks (no user op does: the stored ops are read through LEADS, unchanged).

### 3.3 PORTED 2026-12-06 (CC-1, decoded here): Circle Mill compensation codes
FUN_180042070 (decomp/mcmill_all.c l.46421, the circle writer): with `param_4` set, the record `uVar7 == param_5` gets
`cc_control_gcode` when `cc_in_control(op +0x568)`, the record `n - param_5` gets 0x8c and `stop_cc` follows (l.46580-46603).
Callers (mcmill.dll): the finish circles at 0x180040558 pass `param_4 = 1` (r9b), `param_5 = -0x74(%rbp)`, which FUN_1800409f0
fills (its `param_8`, dis 0x180040441): 0, +1 for the start-at-centre line (`local_227`), +1 for the perpendicular entry line
(`local_228`), at least 1 (l.45855-45870); the roughing spiral at 0x180041fbd passes `param_4 = 0` (no codes). So Mastercam writes
41 / 42 on the first entry record after the start point and 140 on the matching exit record for Wear / Reverse wear (and Control)
circle mills; ours writes none (Wear / Reverse wear cut as computer, Control refused). No corpus circle mill op has compensation
other than Computer (3 ops). **CC-1 answered (b), ported:** cam2d_ops.c cm_cc_tag / cm_out (the entry lead count CmState.lc as
param_8; mw_out's per-record move indices g_mw_recs: the code on the record's first move, the 140 on its last, then the 1004), with
MCAM_CUTTER_COMP=1 only (as Slot / Thread Mill, B7-4); Control then allowed (mc_common_ok) and offered on the Circle Mill page
(cui_opdlg.c 25592 / 1290; Helix Bore, which shares the page, keeps Computer / Off). Without the switch nothing changes. The
writer's tests are `else if` (l.46582-46590): when n = 2 param_5 (a circle without leads: [start point, circle]) the one record
gets the code and no 140 - Mastercam's output, which our post then refuses (G41 on an arc, LinuxCNC). Check:
ccomp_nci_oracle.py part 2 (RULE): CONTROL HORN op 2 (2017 / X9) regenerated with Wear - motion = Mastercam's stored records, 41
on the line out of the centre, 140 on the line back, 1004 after it - and with Control (same positions); op scene cm_cc_ctl.

### 3.4 NOT DECODED: Helix Bore compensation codes
FUN_180145ba0 (l.228768) writes cc_control_gcode at record `param_6` when `param_4`, 140 on the last record when `param_5`
(l.228872-228880); its callers' `param_4..6` are not read (mcmill_2d_engines.md 6 "writer flags of FUN_180145ba0"). Ours: none.

### 3.5 Caveat (Mastercam's behaviour, LinuxCNC): Control with "Enter on first depth cut only" alone
With 0x928 set and 0x970 clear, Mastercam writes 41 on record 2 of every pass (the writer does not test 0x928) and 140 on each
pass's exit: a later pass turns compensation on with its first *cut* move (no entry lead). LinuxCNC then ramps the compensation in
along that cut. Ours follows Mastercam in the NCI. **CC-2 answered (b), ported:** nc_post.c check_cutter_comp refuses such a
Contour (0x928 set, 0x970 clear, Control) at its second written G41 / G42, with the reason and the ways out (op scene
ct_cc_firstonly). A single pass posts as before.

## 4. Corpus scan (2026-12-06)
1388 part files (<mastercam-samples>, <user-parts>, ~/mastercam-re/files), 891 operations read:
record 0x5d0 by opcode - Contour 164 Computer / 12 Wear / 23 Off; Pocket 13 / 2 Wear / 6 Off (finish 0x13a8: 2 Wear); Circle Mill 3
Computer; Thread Mill 7 Computer; no Control, no Reverse wear, no right-hand (0x5d2 = 1) compensation with codes in any mill op.
Stored NCI with codes: the 12 ops of ccomp_nci_oracle.py (Handbook Vol 1 BLOCK ops 1 / 2 / 3, CONTROL HORN op 1, WCS_EX-0_PROGRAMMED
ops 1 / 3, 2017 and X9) and wire.mcam_8 op 1 (Wire Contour, not ported). CHAIN BREAKER op 1 (Wear) has no NCI.
Not covered by any Mastercam output: Control, Reverse wear, right-hand codes, Slot / Thread / Circle / Helix codes, Ramp / Oscillate /
Remachining codes, lathe control compensation.

## 5. Checks
- `python3 tools/tests/ccomp_nci_oracle.py OUTDIR` (new): 16 / 16 MATCH - 12 / 12 against Mastercam's stored codes (master
  4db2afeb: 8 / 12) + 4 / 4 RULE cases (Circle Mill, CC-1).
- op scenes ct_cc_firstonly (CC-2: the post's refusal) and cm_cc_ctl (CC-1: Circle Mill Control, MCAM_CUTTER_COMP=1).
- op scene `ct_cc_lastdepth` (op_scenes.txt, MCAM_CUTTER_COMP=1): Control, two depths, Exit on last depth cut only - one
  `G41 D`, one `G40` on the exit line.
- post_identity.sh (master vs branch, all post switches incl. MCAM_CUTTER_COMP=1): 10105 / 10105 runs identical.
- Suites against rg_m37 (op / misc / tool failing sets, fileop, ui_text_check, lathe tests, 3D oracles): unchanged - formats/TODO.md "ccomp-audit".
