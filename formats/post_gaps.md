# Posting gaps - the "100 %" yardstick (branches post-full, post-full-2, 2026-12-18)

User: "let's focus on posting and get it 100 percent done". Goal: every toolpath the app can make or load posts exactly as
Mastercam 2017 would - the NCI writer (viewer/nci_write.c, viewer/mp/nci_ascii.c) and the MP post engine (viewer/mp) - with no
refusal left except those the user approves. The LinuxCNC post (viewer/nc_post.c, the default) is ours by design (formats/post.md);
its refusals are listed in section 3 for completeness, its output is guarded by tools/tests/postreg.sh (0/16, never blessed here).

## 1. The yardstick (tools/tests/post_coverage.sh, post_coverage_made.sh)

**Stored toolpaths** (`post_coverage.sh OUTDIR [JOBS]`): every part of local/test-parts (mine = the user's 17 parts, mastercam-samples,
mill-downloaded, lathe-with-toolpaths) and of the emastercam training collection (local/test-parts/emastercam-training-all, X9 / 2017 /
2018 parts) - 1143 distinct files, 303 with stored operations. For each: our ASCII NCI of every operation (`mp_cli PART MPFAN.pst
--nci-out`: nci_ascii.c with the part's machine / control definition, RenumberWorkOffsets, AssignToolChanges, Tplanes relative to WCS),
then every post of its family on disk posted by **our engine** (`mp_cli NCI POST`) and by **Mastercam's own mp.dll + mcpost.dll**
(tools/peloader `--mcpost`, the same NCI and .pst; the oracle has no machine / control definition, so ours runs without the part here
too). Mill family: shared Mcam2017/mill/Posts (Generic Fanuc 3X / 4X, Generic Haas 3X / 4X, Generic Fadal Format_1 / Format_2 4X,
Dynapath 4X, MPFAN; the 5X .pst are fronts of encrypted .psb, out of scope) + the router posts ~/mastercam-re/files/generic_fanuc_3x_router,
generic_fanuc_4x_router, generic_techno_4x_router. Lathe family: shared lathe/Posts (MPLFAN, Generic Fanuc 2X Lathe, Generic Haas TL 2X,
Generic Fanuc 4X MT_Lathe, Generic Haas ST 4X MT_Lathe). An NCI larger than 2 MB goes through Generic Fanuc 3X, MPFAN, the 3X router post
(and MPLFAN) only (run time: about a minute per post and engine at 14 MB). Compared: the whole program but the lines holding the date,
time and file names.

**Ops made here** (`post_coverage_made.sh COVDIR`): every stored mill op regenerated here (`cam_cli PART nciw-replace`: our engine's
moves, the op's own record) and its section written by nci_write.c as the app's post does for an op made or edited here; the copy's NCI
through Generic Fanuc 3X, MPFAN, Haas 3X and the 3X router post, ours vs mp.dll.

RESULTS: section 2 (before = master 2f9ccde0, after = this branch).

## 2. Coverage table

Stored toolpaths, every run (part x post): ours vs mp.dll.

**Before** (master 2f9ccde0): parts 1143 listed, 303 posted, 11 refused by the NCI conversion; 3039 runs.

| post | same | differs | refused-ours | fail-ours | oracle-fail |
|---|---|---|---|---|---|
| Dynapath_System_10_20_Conversational_4X_Mill | 206 | 27 | 15 | 0 | 17 |
| Generic_Fadal_Format_1_4X_Mill | 0 | 250 | 15 | 0 | 0 |
| Generic_Fadal_Format_2_4X_Mill | 220 | 30 | 15 | 0 | 0 |
| Generic_Fanuc_2X_Lathe | 2 | 1 | 0 | 2 | 0 |
| Generic_Fanuc_3X_Mill | 242 | 41 | 15 | 0 | 0 |
| generic_fanuc_3x_router | 242 | 41 | 15 | 0 | 0 |
| Generic_Fanuc_4X_Mill | 219 | 30 | 15 | 0 | 1 |
| Generic_Fanuc_4X_MT_Lathe | 2 | 1 | 0 | 2 | 0 |
| generic_fanuc_4x_router | 220 | 30 | 15 | 0 | 0 |
| Generic_Haas_3X_Mill | 220 | 30 | 15 | 0 | 0 |
| Generic_Haas_4X_Mill | 220 | 30 | 15 | 0 | 0 |
| Generic_Haas_ST_4X_MT_Lathe | 0 | 3 | 0 | 2 | 0 |
| Generic_Haas_TL_2X_Lathe | 0 | 3 | 0 | 2 | 0 |
| generic_techno_4x_router | 220 | 30 | 15 | 0 | 0 |
| MPFAN | 242 | 41 | 15 | 0 | 0 |
| MPLFAN | 3 | 0 | 0 | 2 | 0 |
| **all** | 2258 | 588 | 165 | 10 | 18 |

- the 588 "differs": chord_tol$ / tolerance defaults (Generic Fanuc / Haas / MPFAN / router posts, every op with arcs or helixes,
  including 136 of the 176 runs of the user's own parts), Fadal Format_1 (its peof$ rewrites the NC file), the block drill, the
  metric output unit, the lathe 1013 / comment_fx.
- the 165 refused: tool_op$ 28 (5-axis drill, Setup5axisLegacyDrill); 10 fail: NCI op type 56 (Mill-Turn C-axis op in a lathe run).

**After** (this branch, 1cb0f733): parts 307 posted, 7 refused by the NCI conversion (3.1); 3059 runs (the whole corpus run with
5974b7fe, every row that was not identical re-run with the final build).

| post | same | differs | refused-ours | fail-ours | oracle-fail |
|---|---|---|---|---|---|
| Dynapath_System_10_20_Conversational_4X_Mill | 251 | 0 | 0 | 0 | 14 |
| Generic_Fadal_Format_1_4X_Mill | 265 | 0 | 0 | 0 | 0 |
| Generic_Fadal_Format_2_4X_Mill | 265 | 0 | 0 | 0 | 0 |
| Generic_Fanuc_2X_Lathe | 7 | 0 | 2 | 0 | 0 |
| Generic_Fanuc_3X_Mill | 298 | 0 | 0 | 0 | 0 |
| generic_fanuc_3x_router | 298 | 0 | 0 | 0 | 0 |
| Generic_Fanuc_4X_Mill | 265 | 0 | 0 | 0 | 0 |
| Generic_Fanuc_4X_MT_Lathe | 7 | 0 | 2 | 0 | 0 |
| generic_fanuc_4x_router | 265 | 0 | 0 | 0 | 0 |
| Generic_Haas_3X_Mill | 265 | 0 | 0 | 0 | 0 |
| Generic_Haas_4X_Mill | 265 | 0 | 0 | 0 | 0 |
| Generic_Haas_ST_4X_MT_Lathe | 6 | 1 | 2 | 0 | 0 |
| Generic_Haas_TL_2X_Lathe | 6 | 1 | 2 | 0 | 0 |
| generic_techno_4x_router | 265 | 0 | 0 | 0 | 0 |
| MPFAN | 298 | 0 | 0 | 0 | 0 |
| MPLFAN | 7 | 0 | 2 | 0 | 0 |
| **all** | 3033 | 2 | 10 | 0 | 14 |

- 2 differ: lathe-with-toolpaths tien.mcam through the two Haas lathe posts - the lathe canned rough cycle (G71 P.. Q.., the NCI 60000
  contour flag of MakeContourFlags @180100c60, NOT DECODED); the other three lathe posts are identical.
- 10 refused: millturn.mcam_8 (two copies) x the five lathe posts: the C-axis drill (3.2).
- 14 oracle failures: Dynapath 4X on 13 multiaxis parts (mp.dll stops with c0000417, a CRT invalid parameter, under peloader) + 1
  earlier; ours posts them; not compared.
- Ops made here (post_coverage_made.sh, every stored mill op of the corpus regenerated by our engines and written by nci_write.c):
  348 ops written (440 not regenerated here: N-axis / multiaxis / lathe, an engine gap, not a posting one), 0 refused by the writer;
  146 / 150 runs identical (2026-12-19, post-full-5, re-run after the made ops' 20010-20019 / material records: 340 / 344 runs, 86 parts
  x 4 posts). The 4 that differ are the 2018 Handbook BLOCK.mcam drill ops, regenerated with heights of -1e20 (an
  engine gap: both programs are nonsense there).
- postreg (the user's 16 programs through the LinuxCNC post): 0 / 16 at every commit.

**After 2** (branch post-full-2, 7c653728 for the corpus run; FALSE FLOOR x2 re-run with d019b8f4): parts 1146 listed (CONTROL
HORN x3 converted once per machine group, ID__gN), 315 posted, 2 refused by the NCI conversion (METRIC_TUTORIAL_9 2018: view 55;
wire.mcam_8: out of scope); 3131 runs.

| post | same | differs | refused-ours | fail-ours | oracle-fail |
|---|---|---|---|---|---|
| Dynapath_System_10_20_Conversational_4X_Mill | 265 | 0 | 0 | 0 | 6 |
| Generic_Fadal_Format_1_4X_Mill | 271 | 0 | 0 | 0 | 0 |
| Generic_Fadal_Format_2_4X_Mill | 271 | 0 | 0 | 0 | 0 |
| Generic_Fanuc_2X_Lathe | 8 | 1* | 0 | 0 | 0 |
| Generic_Fanuc_3X_Mill | 306 | 0 | 0 | 0 | 0 |
| generic_fanuc_3x_router | 306 | 0 | 0 | 0 | 0 |
| Generic_Fanuc_4X_Mill | 271 | 0 | 0 | 0 | 0 |
| Generic_Fanuc_4X_MT_Lathe | 8 | 1* | 0 | 0 | 0 |
| generic_fanuc_4x_router | 271 | 0 | 0 | 0 | 0 |
| Generic_Haas_3X_Mill | 271 | 0 | 0 | 0 | 0 |
| Generic_Haas_4X_Mill | 271 | 0 | 0 | 0 | 0 |
| Generic_Haas_ST_4X_MT_Lathe | 9 | 0 | 0 | 0 | 0 |
| Generic_Haas_TL_2X_Lathe | 9 | 0 | 0 | 0 | 0 |
| generic_techno_4x_router | 271 | 0 | 0 | 0 | 0 |
| MPFAN | 306 | 0 | 0 | 0 | 0 |
| MPLFAN | 9 | 0 | 0 | 0 | 0 |
| **all** | 3123 | 2* | 0 | 0 | 6 |

- \* tien.mcam's G71 P.. Q.. block: mp.dll's own output changes from run to run when the corpus runs four posts at a time (the
  Haas rows differed in the first run, the Fanuc rows in this one); run one at a time, ours = mp.dll on all five lathe posts (twice
  each, 2026-12-18). So the "MakeContourFlags NOT DECODED" reading of the first run is not confirmed: the oracle is not stable there.
- millturn.mcam_8 x the five lathe posts: same (were refused, POST-ROT1); CONTROL HORN groups: same on the 11 mill posts (POST-MG1);
  FALSE FLOOR x2: same (MPFAN, Generic Fanuc 3X, the Fanuc 3X router: big NCI, BIGPOSTS only).
- 6 oracle failures: Dynapath 4X on multiaxis parts (mp.dll c0000417 under peloader; 14 in the first run, also load-dependent).


## 3. Inventory of refusals and NOT DECODED / NOT PORTED behaviour

Columns: what triggers it - which part / op / post hits it (corpus = the 1143 files above) - machine kind (mill = the user's router
too, lathe, mill-turn, wire, multiaxis) - status.

### 3.1 NCI conversion of stored toolpaths (viewer/mp/nci_ascii.c `refusef`: no program)
| refusal (nci_ascii.c line) | trigger | corpus hits | kind | status |
|---|---|---|---|---|
| l.603 several machine groups | an op in a machine group other than the active one | CONTROL_HORN x3 (X9 / 2017 / 2018 Handbook) | mill | FIXED 8914b984 (POST-MG1): each group converted / posted with that group active (CBatch::PostSelectedOperations, mcmill_all.c l.26100-26330): app post_ops_mp_groups, mp_cli --group, post_coverage ID__gN; = mp.dll |
| l.1054 / l.1466 RenumberWorkOffsets: no machine group | op +0x5bc = 0 | 5 parts before | mill | FIXED 5974b7fe: the op's group through the operations tree (OMgetOpMachineGroup @1803237f0) |
| l.1359 Tplanes relative to WCS: view not in the part | tool / construction plane view 55 is a session view | METRIC_TUTORIAL_9 (2018) | mill | FIXED post-lnci-24 / -25 (6.1 items 57 / 58 / 62: the session view table after File > Open, DbViewMap::Build; TUTORIAL 9 converts with 0 NOT DECODED lines) |
| l.1746 1003 home: view not reserved | op home view 19 / 21 | MULTIAXIS_ROUGHING_FALSE_FLOOR x2 | multiaxis | FIXED d019b8f4: world_to_view @180341b30 on the session's view table (the part's stored views); = mp.dll. A view neither reserved nor stored is still refused |
| l.1720 1003 home of a lathe op from the tool | op +0x868 = 2 (LATHETOOLCLASS::GetHomePos) | none in the corpus | lathe | PORTED post-lnci-25 (6.1 item 60; no Mastercam NCI to compare) |
| l.1523 / l.1608 / l.314 wire | a wire op / record | wire.mcam_8 | wire | OUT OF SCOPE (brief) |
| l.1662 / l.1668 subprogram / lathe canned 60000 records | a mill subprogram record; a lathe canned cycle without product bits 0x120 | METRIC Multiaxis TUTORIAL 9 (2018) op 3 | mill / lathe | mill FIXED post-lnci-22 e4a69303 (FUN_180085a80, objdump: written when +0x2a == 0, as lathe); lathe canned FIXED post-lnci-25 (6.1 item 61: GetProdEnableBits 0x120 = the group's machine type 2) |
| l.322 record 20701 | | none | - | PORTED post-lnci-27 (6.1 item 64: FUN_1808cb150, the "20701\n" prefix overwritten by CString::Format) |
| l.610 / l.612 max spindle speed unknown / 0 | machine definition without a max rpm | none | all | by design (Mastercam clamps every S) |
| l.695 tap without pitch | a tapping op whose toolpath holds no pitch | none | mill | ours, approved earlier (safety) |

### 3.2 MP engine (viewer/mp/mp_nciloop*.c `mp_rt_refuse`: the run goes on, no program)
| refusal | trigger | corpus hits | kind | status |
|---|---|---|---|---|
| tool_op$ 28 (5-axis drill) | Setup5axisLegacyDrill @1800f7480 | 165 runs before (15 per mill post) | multiaxis drill | FIXED 95fdc42d: all same as mp.dll |
| NCI op type 56 in a lathe run | a Mill-Turn C-axis op in a lathe program | millturn.mcam_8 x2, 10 runs before | mill-turn | FIXED 95e12dcc: the reader's posttype per op (rd1011 / InitReadLoop -> GetPosttypeToolOp); those runs now stop at the next row |
| rotary positioning of a drill point (rd100_proc l.20652-20908) | rotary_type$ 2 / 3 and ra_translated$ 0 | millturn.mcam_8 x2 (all 5 lathe posts) | mill-turn / 4th axis | FIXED 7c653728 (POST-ROT1): BlockCall's tool-change blocks follow +0x39e and the tool table pass's rd1011 takes the next 1016's op type; = mp.dll on the five lathe posts; posted with a warning (not proved on a machine) |
| (no refusal) block drill NCI 83 | an aggregate-head block drill | mastercam-samples router.mcam_8, all 11 mill posts | mill / router | FIXED 1cb0f733 (every hole was at the 100's own point) |
| tilt$ / rhtilt$ (sturtz @1801204c0) | a post with the Sturz tilt on a multiaxis move | none on disk | 5-axis | NOT DECODED |

### 3.3 NCI writer for ops made here (viewer/nci_write.c: the app's "Not posted")
All in viewer/nci_write.c (the app's "Not posted: ..."); `post_coverage_made.sh` over the corpus: 348 ops written, 440 not regenerated
here (the engine, not the post: N-axis / multiaxis / lathe ops), 0 refused by the writer.

| refusal (line) | trigger | kind | status |
|---|---|---|---|
| drill with a rotary axis of type 1 | op +0x958, +0x95a 1 | 4th axis | PORTED post-lnci-23 (6.1 item 56: unroll_x / unroll_y in the point and the incremental depth; = mcmill.dll bnci_drill, drill_dll_oracle.py) |
| drill with a rotary axis of type 2 / 3 (or another type) | op +0x95a 2 / 3 | 4th axis | PORTED post-lnci-26 (6.1 item 63: FUN_1800698a0 / get_drill_direction on the session's mcViews; = mcmill bnci_drill, drill_dll_oracle rot23 / rot23s). post-lnci-27 (item 64): a source found by idn (fill_in_ent_idn), an arc view by GetNewViewNo, a bolt / grid view by FindByOldViewNo (not yet DLL-checked). Still refused: other types, an old view number with two matrices |
| block drill with a rotary axis | op +0x958 | 4th axis | NOT DECODED (bnci_multi_drill) |
| drill subprogram | op +0x1298 | mill | PORTED post-lnci-23 (6.1 item 56: set_n1018, bnci_wr_1018 / 1019, the tp +0x92 cycle restart; = bnci_drill) |
| block drill subprogram | op +0x1298 | mill | NOT DECODED (bnci_multi_drill) |
| l.964 / l.1200 points from another op | op +0x28b | mill | PORTED post-lnci-27 (6.1 item 64); reachable since post-lnci-28 (item 65: the save keeps the kind 0x17 tp records): = mcmill bnci_drill (drill_dll_oracle opid / opids on BLOCK op 5 refs 4 / 6) |
| l.978 approach point | op +0x150 | mill | FIXED 612658dc (post-lnci-19): FUN_180096820 approach / retract reference points + bnci_drill's G0 (6.1 item 32) |
| feature-based point of an op whose parent is 0x68; a solid arc point (kind 0x1c) not in Top | | mill | FIXED post-lnci-22 63689058: get_solid_arc_point @180070a10 / FUN_180066990 (0x88 parent: view_to_world(tp +0x98, tp +0x302); 0x68: its Z rule; no parent: tp +0x98), also in the incremental depth; a session view other than the op's Tplane still refused |
| not a point / bolt circle source missing / view-dependent with tp +0xec | | mill | NOT DECODED (no corpus op, no app path) |
| l.1208 block drill Tplane other than Top; l.1231 solid hole; l.1242 hole arc in another view; l.1255 group with stock; l.1300 | | mill | NOT DECODED |
| (no refusal) a 2018 part's drill points | the TP records read in the 2018 layout | BLOCK.mcam 2018 ops 4-6 | mill | FIXED post-lnci-20 (6.1 item 39) |
| lathe ops made here | P4 (no lathe NCI writer but the misc ops) | lathe | IN PROGRESS (POST-LNCI: tool records and section start done, section 6) |

### 3.4 NOT DECODED without a refusal (output may differ)
Behaviour left out without a refusal (the output can differ from Mastercam's when a post uses it). None of these is hit by the
posts on disk with the corpus (every remaining "differs" row of section 2 is listed there).

- (ported post-lnci-28: FindMoveAngle @1800bc310 -> find_angle @1800c3790, move_ang$ / move_ang3$ = mp.dll; 6.1 item 66.)
- (ported post-lnci-29: round_opt$ ones digit > 0 -> arcrad$ / arcrad_end$ from the unformatted points; 6.1 item 69.) breaks() with a
  user postblock (BreakLines pbreaks_in$ / pbreaks_out$): no post on disk uses it. (Linked variables: ported post-lnci-16 / -18.)
- (ported post-lnci-19, 2c1d099e: a variable declared twice keeps its first fmt / initialisation, as mp.dll; 6.1 item 30.)
- (ported post-lnci-28: GetValue on a string = 0, GetString on a number = ""; 6.1 item 67.) GetStringValue (mp_eval_fn.c l.1731).
  (ported post-lnci-29: the parser's typing - undeclared postblock labels, WriteFormula's type checks, failed booleans; 6.1 item 68.)
  Left: a number glued to letters (`1e3 + 2`): the number now ends at the letter as in ParsePostDouble (1), but mp.dll then drops the
  formula when an operator follows (`vb = 1e3 + 2` keeps vb) and ours keeps `vb = 1` and outputs the rest; no post on disk writes one.
- comment_fx mode 1 with a string longer than the field (FUN_180084d70, PathCompactPathExA); mode 2 ported for a missing mptrans.tbl
  (item 69); modes 3 / 4 ported post-lnci-30 (item 71); slout label lists.
- drill5$ tool-axis geometry for rotaxtyp$ >= 6 (CPostProcessDrill::peck: ported post-lnci-18).
- BreakLines for 5-axis moves (gnci$ 11), SetArcMinMax quadrant points, rd11 min / max.
- TranslateNcString (transchr$), c_msng$ / c_mmlt$, incremental companions, LegacyUpdateOnXr, the underflow walk.
- (ported post-lnci-29: $I10_OUTPUT inf / nan text; item 69.)
- Initial values: pst_mode$ ported post-lnci-30 (item 72: the app 2, mp_cli 1); param_read$ / nc_lout$ ported before;
  ApplyControlDefaultTypeValue / SetNciArrayEnum NOT DECODED.
- Wire branches of rd1000 / rd1013 / rd1010w / MotionTest: out of scope.

### 3.5 The app (core_ui cui_ops.c post_ops_mp)
core_ui/cui_ops.c post_ops_mp: the MP path takes every refusal above as "Not posted: <reason>" and writes no NC file (an NC file of
the same name is left untouched: post_oracle_test "the sentinel OUT.NC is untouched").

### 3.6 The LinuxCNC post (viewer/nc_post.c; ours, the default; approved refusals)
Ours by design (formats/post.md), every refusal approved earlier; listed so the gaps are in one place. Its output is guarded by
postreg (0/16 at every commit of this branch).

| refusal (nc_post.c line) | trigger | status |
|---|---|---|
| l.1357 (POST-WO1) Automatic work offset for a WCS other than Top | WCS not Top with Work offset = Automatic (-1) | FIXED 8914b984 (POST-WO2): numbered by nci_ascii's pre-pass (Tplanes relative to WCS + RenumberWorkOffsets, mp_nci_work_offsets). Two ops in different WCS that get one number: posted with Mastercam's number and a warning (POST-WO3, post-full-3) |
| l.1536 lathe ops | any lathe op | by design (3-axis mill post) |
| check_drill_dwell (POST-G82) | a Drill/Counterbore op with a dwell | FIXED post-lnci-21: posted as G82 ... P (default); still refused: a Peck Drill / Chip Break that pecks with a dwell (G83 / G73 have no P) |
| l.1544 threads | NCI 200 / 201 | NOT DECODED |
| l.1553 / 1561 probe ops | | refused by name |
| l.1589 units change | the part's units changed in the session | no conversion decoded (formats/units.md) |
| l.1514 tilted plane | the plane tilts the tool axis | by design (3-axis post) |
| l.1620 work offset -1 made by Start / Increment | | NOT DECODED |
| l.1693 transform comment at end of file | | NOT DECODED |
| l.1723 / 1737-1783 arcs out of plane, cutter compensation rules | | LinuxCNC rules, approved (cutter_comp_audit.md) |

## 4. Fixes on this branch (each has a check in tools/tests/post_oracle_test.sh or lathe_post_test.sh, both in regress_par.sh)

| commit | fix | decomp | runs it fixed |
|---|---|---|---|
| 6fb34dfd | the tolerance defaults (chord_tol$ 0.0005 etc. and the met_ forms), wire tolerances; mp_cli takes the part's IsMetric | CPostVariable::SetDefaultValues @1801b9960 | most of the 588 |
| 61f27f4e | Fadal Format_1: its peof$ reads the NC file back, writes the .aux, removes and renames - in memory, a file of that name is never touched | mp_out / CPostFileIO | 250 |
| 95fdc42d | 5-axis drill points (tool_op$ 28) | Setup5axisLegacyDrill @1800f7480 | 165 refused |
| 5974b7fe | NCI record 926 (misc ops); the machine group of an op through the operations tree | FUN_1808cc6a0, OMgetOpMachineGroup @1803237f0 | 4 parts refused |
| 0596fea3 | the output unit from each 1016's met_tool$; SetMtolerance once | rd1016 @18010c240 | metric-tool runs |
| 7c57819b | lathe 1013 fields (the 4th value is not a field); comment_fx mode 1 | rd1013 @18010ba50 | lathe |
| 95e12dcc | the reader's post type per operation (Mill-Turn C-axis ops read with the mill tables) | rd1011 @18010b870, InitReadLoop, GetPosttypeToolOp @180126d10 | type 56 refusal |
| e909ede7 | rotary positioning of a drill point ported (still refused, see 3.2) | rd100_proc l.20652-20908 | - |
| 1cb0f733 | block drill: rd83, the lead record, bdrl_use_lead$, the 83 read ahead at a tool change | rd83 @1801100b0, ReadLoop l.24758, case100_proc @1800f7bc0, GetNextMove l.22986 | 11 |
| 8914b984 (post-full-2) | POST-WO2: LinuxCNC automatic work offsets of a non-Top WCS from nci_ascii's pre-pass; POST-MG1: each machine group posted with that group active (app, mp_cli --group, coverage per group) | FUN_18003add0, RenumberWorkOffsets FUN_180039940, CBatch::PostSelectedOperations FUN_180023fa0 | CONTROL_HORN x3 (refused-nci) |
| 7c653728 (post-full-2) | POST-ROT1: tool-change blocks by the post type +0x39e; the tool table pass's rd1011 from the next 1016; rotary drill posted with a warning | BlockCall @180129c70, CPostNciPreProcess::rd1011 @1800cd070, GetPosttypeToolOp @180126d10 | millturn x2 x 5 lathe posts (10 refused) |
| d019b8f4 (post-full-2) | the 1003 home in a stored (non-reserved) view | FUN_1800a0d70, world_to_view @180341b30 | FALSE_FLOOR x2 (refused-nci) |
| 625f2521 (post-full-3) | POST-WO3: one work offset for two WCS posted with a warning; POST-MG3: LinuxCNC one NC file per machine group | RenumberWorkOffsets FUN_180039940, CBatch::PostSelectedOperations FUN_180023fa0 | LinuxCNC only: the mp.dll table is unchanged (After-2 stands: 3131 runs, 3123 same) |
| 9c2ef4f6 (post-full-3) | mp_spindle_test horn and planes pl_refuse_auto_nontop follow POST-MG1/2/3 and WO2 (tests only) | - | - |

## 5. Open questions for the user

Q1-Q4 were answered (formats/user_decisions.md POST-WO2, POST-MG1, POST-LNCI, POST-ROT1), Q5-Q7 too (POST-WO3, POST-MG2,
POST-MG3), done on branch post-full-3:
- POST-WO3: the refusal is a warning ("Warning: operations N and M have Automatic work offsets in different WCS ... gives both G54").
- POST-MG2: nothing to change. Each group's program goes through nc_target with the active group's control settings
  (post_dlg_settings [2] keep / [3] Overwrite, control page 2 +0xdc9 in 2017 parts, mcam_load ctl_post; X9 parts: the default, Ask;
  CBatch::PostSelOps FUN_180023500 l.25854-25880): Overwrite -> the file is replaced, Ask -> the app's save dialog (a test script:
  askyes). CONTROL HORN's controls have Overwrite: the second group's program replaces the first, as in Mastercam.
- POST-MG3: the LinuxCNC post writes one file per machine group, each posted with its group active (cui_ops.c post_ops ->
  post_ops_lcnc), named "<part> - <machine group name>.nc" (POST-MG4, an approved deviation); one group: <part>-mcamui.nc
  as before. cam_cli's post splits the same way (POST-MG5: OUT's stem + " - <group name>"). The material line: ours reads it from the stored sections (20016) only, so a
  group with only ops made here takes it from the other groups' stored ops, as the one program did (NcPostOpts.mat_from).
- POST-NEXT 1 (post-full-4): an op made here gets its section's material (wr_views 20016 = its machine group's +0x11d0,
  bnci_wr_views @180099bf0) = the active group's, posted with it active. The save of a new part (or one with machine groups made /
  changed here) wrote no 20010 .. 20019 at all (its writers read the groups / planes from the base file, which has not those
  groups); they now come from the save's image without ops (mcam_post_image), in the save and in nciw_view (the MP post of made ops).
- POST-NEXT 2 (post-full-4): an op on chains picked on a solid: the save still leaves it out of the file (its SldToolPOp in the
  solid's history is NOT DECODED for writing), but the record capture the posts read (nciw_view -> mcam_op_records_tp) now writes
  its OP_ID record without chain records, so its Automatic work offset is numbered and it posts (planes scene
  pl_refuse_auto_nontop: G54).

## 6. POST-LNCI (the lathe NCI writer) - in progress (2026-12-19, branch post-full-5)
What exists: formats/lathe_nci_records.md (record layouts 2.1-2.5, the start chain 3.1, rapids 4.x - all decoded), the lathe
engines' LfinMove output (lathe_nci.h), nciw_misc_section (the misc ops), and decomp/nciw/core_lathe_wr.c (Ghidra of mccore
bnci_wr_l1002 .. l1027, l200, l201, l20800, bnci_wr_lin, bnci_wr_eos).
Done (tools/tests/lathe_toolnci_test.sh, in regress_par):
1. The tool records 20001 20002 20100 .. 20112 (lathe_tool.c lt_bnci_records = LATHETOOLCLASS::SetBNciInfo 0x180156570 and its accessors,
   on the classes' state after MakeGeo: lathe_toolgeo.c LtgTool.cls; lathe_nci_records.md 2.5.1): 40 stored lathe ops of 5 parts
   (tool types 0-4, inch / mm, 2017 / X9 / older), 15 / 15 records byte-identical (cam_cli PART ltoolnci). Custom tools refused.
2. The section start up to the first 1002 (nci_write.c nciw_lathe_sof: -2, 1011 1012 1013 1014 1016 1017 1025 1027 1020, the tool records,
   20010 .. 20019, 20800, 1002): the 30 ops of the 2017 / X9 parts, 37 / 37 records identical (cam_cli PART lsof-nci). 20017 (the
   material comment) now comes from the part's material records (also for mill ops made here). Still taken from the stored records in
   that check: the 1002's first point (the first move: add_rapid_to_tool_change), its home (get_lhome_pos_nci: op[0x868] 0 = the machine's
   tool change position), the 1011 / 1012 post text values (InitToPostText: page 0x26 when PickLathePage, else 0x25 - the part's own
   post; at post time bnci_to_string takes them from the post anyway when op[0x780] = 0), the 20112 tool folder (ToolPrefix; since
   computed by lt_tool_prefix, see (f) below).
   The older parts (lathe.mcam_8, millturn.mcam_8) differ only in their release's 0xfe fill after text NULs and 1016 +0x64 = 0.
3. The whole section (nci_write.c nciw_lathe_moves: 0 / 1 bnci_wr_llin 0x180094fb0, 2 / 3 bnci_wr_larc 0x180094ce0 - Ghidra DecompAt
   2026-12-19 -, then -3; cam_cli PART lsec-nci [OPID] computes the op and compares through the -3). Decoded and ported on the way:
   get_lhome_pos_nci (lathe_rapid.c lr_home_nci; op +0x868 = 2, the tool's GetHomePos, refused), RapidFeedrate 0x1800ffaa0 (lathe_axis.c
   la_rapid_feedrate: the smallest MaxFeedrate = UParams +0x1a0 of linear axes 1 .. 2), AddCtourFlagsLathe 0x1800bc7b0 (0x4000 on the first
   feed record of the range, 0x8000 on the last: Face, Rough, Cutoff = the whole op, Finish = per chain; lathe_finish.c lnw_ctour_flags),
   enter_contour / exit_contour's 0x100 on the lead lines (Finish, Cutoff), wr_lin_move's corner flags (flag & 1 / flag & 0x2080).
   FixClearanceCFlags 0x180209bf0 (run on every lathe op after it is made: mccore FUN_180103fb0 l.3710; not opcodes 0x3f..0x41 / 0x43):
   between the first and the last tool point every G0 with flag word 0 or 0x200 / 0x800 / 0x1000 gets 0x400 instead (nciw_lathe_moves) -
   Face's between-pass rapids and part of Rough's.
   Whole sections identical (lathe_toolnci_test.sh): TUTORIAL 2017 ops 1 (Face), 6 (Point), 16 (Cutoff), 21 (Face), X9 ops 1, 8, 18
   (X9 op 23, a Face: only X's last bit, (d)).
   Rough: enter / exit_contour's 0x100 on each pass's lead lines (lathe_rough.c write_pass_body). Groove (plunge_rough_single 0x180079df0):
   the flag short this+0x40e6 every wr_lin_move passes (= 1 before groove_nc: the first plunge's 1; make_one_cut saves it, writes its own
   moves with 0 / 0x400, restores it), add_end_cut_at_fpos 0x1800bd760's 2 on the last peck move's record, AddCtourFlagsLathe from lwr_sof
   (lathe_groove.c). Flag words identical: TUTORIAL op 2 (Rough; its other 16 records differ in other bytes), op 4 records 38..84 (Groove's
   rough block; lathe_toolnci_test.sh flags()).
   Left (by effect): (a) the flag words of Groove's finish blocks (finish_one_cut, finish_one_groove) and of the multi-chain Groove
   (rough_all_grooves_multi_chain);  (b) the multi-block ops: Groove's finish (CLGrooveTp::finish_one_cut 0x180063f90, decomp l.71217-71262): per finish
   cut lwr_sof_opcode(opcode 0x3d, 1) with op +0x30c / +0x328 (rpm from +0x15e4, signed) / +0x32d (+0x15e8) swapped in, a whole
   1011 .. 20800 + 1002 block (no -2 / -3) inside the op's section, then enter_contour, wr_contour_groove_finish, GrooveFinishRetract and
   AddCtourFlagsLathe over the cut (TUTORIAL op 4: blocks at records 85 and 127, our 11 finish moves = the stored ones in number; cam_cli
   lsec-nci LTN_G=1 lists the record sequence); tien's canned rough writes 1040 records and new start chains - our Move list has no block
   marks for either yet; (c) the records that are not moves: 200 / 201
   (Thread), 82 / 81 (Drill), canned 1025 / 4 / 1009, the canned rough's profile records; (d) float noise: some Finish coordinates differ in
   the last 1-2 bits (the engines' offset arithmetic order), Rough's Z by 1 / 16 ulps (TUTORIAL op 2: its only differences left); the
   Y (+0x28)'s sign is done: XY_to_lathe's IEEE sum (nci_write.c lathy, lathe_nci_records.md 2.1); (e) RapidFeedrate on tien's machine: its axis combination's component lists as
   read here hold no linear axis (InitAxisCombinationsFromDb's lists for that machine NOT DECODED): since the merge with int-m66 one
   RapidFeedrate (lathe_axis.c la_rapid_feedrate, shared with Verify) gives Mastercam's default 7500 there, with a note (stored: 25000); (f) the 1011 / 1012
   post text values: decoded and ported for page 0x26 (post_text.c, lathe_nci_records.md 2.5.2, post_text_test.sh); not yet used by
   default (cam_cli LTN_PT=1): the tutorials' MC-extensions machines give 0 as Mastercam's part open leaves them (decoded, = stored) and
   tien's machine definition does not read; (the 20112 ToolPrefix is decoded and ported:
   lathe_tool.c lt_tool_prefix, lathe_nci_records.md 2.5.1, 32 ops identical; ltoolnci / lsof-nci keep the stored one unless LTN_MCAMDIR is
   set); (g) the older-release parts.
   Then every stored lathe op through mp.dll, and the app's post calling the writer (lathe ops are still "Not posted").

### 6.1 Handoff (2026-12-21, end of post-lnci-22)
Done on post-lnci-10 (cam_cli PART lsec-nci [OPID]: LTN_V bytes, LTN_F flags, LTN_G record sequence, LTN_D doubles, LTN_X=N record N's
bytes, LTN_APP=1 the app's own path lnciw_section):
1. Groove finish blocks (CLGrooveTp::finish_one_cut 0x180063f90: lwr_sof_opcode(0x3d) per finish cut with the op overrides; the flag
   words of wr_contour_groove_finish 0x1801d0e00 / GrooveFinishRetract 0x180063210 / enter_contour): TUTORIAL op 4 168 / 168 identical.
   LfinMove.blk -> Move.sof; nci_write.c groove_finish_rec + lsof_body.
2. Thread 200 / 201 (wr_thread_cycle 0x1800c2c50; LfinMove.aft 200 -> Move.dent, CamOp.lthr_rec): tien op 16 41 records, only the G0's
   rapid feed differs (item 4). Drill 82 / 81 (wr_ldrill_cycle 0x1800c2150; the Zc -> Zr / Zr -> depth lines are draw_llin_move only:
   Move.dent -1, not written; CamOp.ldrl_hz for the A / R sign rule): millturn ops 3 / 14 identical but for the older release's text
   fill. Canned rough's profile section (write_canned_profile 0x1801d12a0, lathe_nci_records.md 2.5.3; bnci_wr_1040 / 1041 decompiled:
   decomp/nciw/core_wr_1040.c; CamOp.lcan, not displayed) + AddCtourFlagsLathe over both sections (lathe_rough.c).
3. The app's post calls the lathe writer (nci_write.c nciw_view -> lathe_nciw.c lnciw_section: the tool records, misc values from
   InitToPostText, RapidFeedrate, home; 20112 with Mastercam 2017's %MCAMDIR%). cam_cli nciw-replace writes lathe ops the same way.
   The Qt app linked the writer only weakly (a static library: the weak reference pulled nothing in, "the lathe NCI writer is not in
   this program"): now a plain reference; InitToPostText's machine read uses the writers' part image (a new part has no file).
   New ops made in the app (Finish, Rough, Groove, Thread, Cutoff on a new Lathe Default MM part) post with MPLFAN (G76 for the thread);
   a new Drill with a library drill tool too (since post-lnci-12: INSERTCLASS::Shape, 6.1 item 7).
   mp.dll oracle (every stored lathe op through nciw-replace, then mp_cli and tools/peloader --mcpost: tools/tests/lathe_nciw_oracle.sh
   OUTDIR, last column = mp.dll on our NCI vs on the stored NCI): TUTORIAL 2017 / X9: mp.dll on our NCI = mp.dll on the stored NCI, mp_cli ours = mp_cli stored (0 lines).
   mp_cli vs mp.dll differ on those parts in the coolant words (M8 / M9: mp_cli writes them, mp.dll not) - an MP engine difference, not
   the writer. tien: refused (the 2018 machine definition, item 4). lathe.mcam_8 / millturn.mcam_8: one G0 more at the end of the X8 Rough.
   Since post-lnci-12 the save writes the lathe NCI of new ops and of regenerated stored ops (2017 parts), and the app posts
   regenerated stored lathe ops (6.1 item 6).
Done on post-lnci-12 (2026-12-19, from post-lnci-11 b25d9585 + master):
4. tien posts (cdb9239a, POST-2018): the 2018 ASSOC 38 schema 2 / ASSOC 42 archives read from the records (formats/machine_def.md
   2.4, every field "from 2018 records, no decompile"): RapidFeedrate 25000, InitToPostText 1011 / 1012 = stored; tien ops 13 / 14 / 16
   identical. mp.dll on tien's 16 ops: our NCI = the stored NCI (0 lines).
5. tien Groove op 15 (2e5a1298): FixClearanceCFlags 0x180209bf0 runs when the op is made (lathe_rapid.c lathe_fix_clearance_cflags,
   before the clearance pass), not in the NCI writer; op 15 is in an NC file of its own (the post's pass with it alone:
   LATHE_CLEARANCE_SELECT=15): 140 records 0 differ.
6. The save writes lathe NCI (dc961b72): new lathe ops (all seven types) and regenerated stored lathe ops of 2017 parts (the old section
   dropped, the new one at the block's end); a section the writer refuses (a Mill-Turn group's setup stock) keeps the stored one and the
   op dirty; 2018 bases: saved dirty as before. The app's post capture takes the kept record (no "type not exported yet"). The writers'
   part image holds the lathe Tplanes made here (20012 .. named "Lathe lower left"). New ops on a new Lathe Default MM part: lsec-nci 0
   differ, mp.dll on the saved NCI = mp_cli but for the N numbers (mp.dll without the part's CD: sequence numbers, canned drill on).
   MP engine fixes found by it: G76 P = thread depth (LonghandThread SetVarValue k 1 = the previous value), block "ldrill$".
7. Library drill tool (dc961b72): INSERTCLASS::Shape returns 'D' for insert type 4 before reading the index: no refusal.
8. The X8 parts' extra final G0: user decision Q-LR5 (lathe_nci_records.md 4.11: the 2017 code writes it): stays.
Done on post-lnci-13 (2026-12-20, from 5dfad7a2 + master 5b8f9933):
10a. e6458d41: lathe NCI in 2018 parts. New lathe ops and regenerated stored ones: the record narrowed to 2017 for the writer
     (mcam_op_rec), the section widened (mcam_nci_widen), u64 -2 / -3 at +0xe8 / +0xf0, dirty +0x104 cleared (POST-2018). The
     NCI pending records' places after buf_2018 count only OP_ID records as growing (a new lathe op's boundary records in opb do
     not: before, its record was not found and the op was written without NCI). tien.mcam: op 13 regenerated -> mp.dll on the saved
     NCI = on tien's (1044 lines, 0 differ); a new Finish saved with its section (lsec-nci 0 differ), mp.dll posts it.
10b. 42a1896d: Mill-Turn groups. The refusal was not the setup stock size: a regenerated stored op is core_ui's op in its place
     (Op.lf_raw / lf_id, raw NULL), so lmisc_components took it for a new op and asked for the active lathe group. The save's
     and the app post's lnciw_section now read cam_lathe_part_now (cam2d.c, the engines' copy). TUTORIAL op 1 (Integrex group)
     regenerated and saved: mp.dll on the saved NCI = on the stored part's (186 lines, 0 differ). New ops in a Mill-Turn group
     are still refused (lfn_lathe_group: GetActiveLatheGroup wants type 1; LGN-2 pending).
Done on post-lnci-14 (2026-12-20, from cf1e0f1b; master already in):
12. a15d6016: CLRoughTp::ExtendBufferedPassStart 0x1801f1c50 ported as decompiled (CalcTanVector 0x1801d99a0, calc_ext_pt 0x180016dc0
    in its arithmetic order, calc_ext_pt_cutdir 0x180017040, the 'L' record put in front of a pass that starts on an arc: was refused).
    Corpus sections unchanged. Rough's Z noise is NOT from here: the pass records it gets already differ (TUTORIAL op 2: the part
    contour's point at Z 0 is 1.0998e-15 in ours, -6.87574e-16 stored; -0.2450000000000031 vs -0.24500000000000266) - the noise is in
    the part contour as it comes to the engine (chain -> lathe contour with the tool plane origin -1.5434, then lthcc1 / the
    cc_in_computer shift 0.03125): next, trace that conversion's arithmetic (item 9 below).
13. f44937d7: LGN-2 (b) as Mastercam: GetActiveLatheGroup 0x1801c4000 takes types 1 and 6; MENU 1119's "Turning toolpaths" popup
    has MENU 780's command ids (pe_menus.py opmanres.dll), so a new op in a Mill-Turn group is made by the same commands; the
    Mill-Turn tool step (the op's own axis combination, la_from_mcx) was ported. lfn_lathe_group takes type 6, the stand-in is
    gone. The new op's Tplane is the active one (InitOperationViewsToActivePlanes): with Top active the Finish engine refuses it
    (NOT PORTED for that plane); picking a combination in dialog 6461 gives the lathe plane.
14. c8eeab97: the writers' part view (cam_lathe_part_now_op) holds the op being written under its record id, so its 1020 setup stock
    is the stock before it (GetPrvOpBdrysOpIdn 0x18010deb0), not after it (42a1896d had it after it for new ops).
    TUTORIAL #1 new Finish (Upper Left) in the Integrex group and tien (2018) new Finish: lsec-nci 0 differ.
15. mp.dll checks: peloader's mp.dll has no control definition; mp_cli on a part reads it (mp_prm.c). With the same NCI file,
    mp_cli = mp.dll (0 lines) on every case run: TUTORIAL new Finish, the new mill ops below, BRACKET4's stored ops. Every
    "mp_cli vs dll" difference seen through a part (M8 / M9, arcs broken at quadrants, the drill cycles, N numbers) is the
    control definition. To check those values against mp.dll, peloader would have to give mp.dll the control definition
    (NOT DONE: next for the oracle).
16. New mill ops (tools/tests/newop_audit_scenes.txt scenes, saved as 2017 .mcam, MPFAN and Generic Fanuc 3X): made and saved with
    their toolpath here: Contour, Drill (x2), Face, Pocket, Slot Mill, Circle Mill, Thread Mill, Dynamic Mill - all = mp.dll on
    the saved NCI (mp_cli on the NCI file); saved without toolpath (engine not here): Dynamic Contour, Area Mill, Plunge, Blend;
    not made by the scene (gallery audit only, no op): Peel, Blend Mill, Engrave, FBM Mill / Drill, Swept 2D / 3D, Revolved,
    Ruled, Helix Bore, Auto Drill, Start Hole, Manual Entry, Point, multiaxis (nam_*). The drill cases nci_write.c refuses (3.3)
    are not reached by these scenes (a plain drill on a circle): still NOT DECODED.
Done on post-lnci-15 (2026-12-20, from 10baab2e + master):
17. b50623bf / 3f3568b7: mp.dll WITH the part's control definition (6.1 item 15's next step). mp_cli --cd-blob FILE writes the part's
    machine (sub 22) / control (sub 23) / group records, the control pages (sub 24, data at +0x80), our rd_md$ / rd_cd$ / group / per-
    component / per-op parameter lists, the op records, and the machine's components / axis combinations; tools/peloader --mcpost
    --cd FILE sets mcpost's pPostCncMach / pPostGroup and answers CCNCMachine / CCNCControl (pages at the getters' offsets,
    mccontrol_all.c), the Prm* parameter objects (MCMpParameters PrmAppBase getters on OUR lists), GetOperationPtr (the op record),
    CAxisCombination / CMachineComponent stand-ins (mcmachinedef_all.c accessors). X9 control page 2 has another layout (converter
    NOT DECODED): only its +0 / +2 are given. tools/tests/post_coverage.sh CD=1 runs both engines that way (ours: mp_cli NCI --part).
18. 8524c127: found with it on the user's thread-test.mcx-9 (MPFAN / Generic Fanuc 3X / 3X router): a helix broken at quadrants had Z
    .156 where mp.dll writes .157 (N410 `X28.622 Y31.918 Z.156 I0. J.675`, N482 `X28.747 Y31.793 Z.156 I0. J.8`): the arc start / end
    angles are CPostMath::atn2 @1800c2590 (0..2pi, |x| < 1e-12 -> 4.712388980384688 / 1.570796326794896), not atan2. Now 0 lines on
    all 16 user parts x MPFAN / Generic Fanuc 3X / 3X router (buckle1 has no toolpaths: both engines write nothing).
    New mill ops (6.1 item 16's 60 saved parts) x MPFAN / Generic Fanuc 3X with the CD: 0 lines where both post.
    The corpus with CD=1 (1146 parts, 315 posting, 3131 runs): 2465 same, 665 differ, 1 oracle fail. 3X posts (MPFAN, Generic Fanuc
    3X, 3X router) and Dynapath: 0 differ. The differences:
    a. Rotary / 4X posts (Haas 3X / 4X, Fanuc 4X, Fadal, 4X router: ~620): ours writes the rotary word (C0. / A0. / B0.) from rd_md$
       of the op's axis combination, mp.dll gets nothing for it: mcpost's id -> uid maps come from the NCI's 20600 / 20601 lines
       (CCNCMachine::WriteComponentUIDsToNCI @18006eda0 / WriteAxisCombinationsToNCI @18006ec10, written by mccore before the first
       op's 999: mccore_nciwriters.c l.968) and OUR NCI WRITER DOES NOT WRITE THEM (mp_engine.md). Next: port those two writers
       (WriteComponentUIDToNCI per tree component, CAxisCombination::WriteToNCI @180018df0 + MappedAxisCombo) into nci_ascii.c;
       then this class can be compared. Until then the oracle cannot say which side is right here.
    b. generic_techno_4x_router on the user's buckle-v6..v12 / NAKTO-BRAKE-BRACKET (8 runs, 1-4 lines each, NOT the user's
       LinuxCNC post: postreg 0/16): after an arc broken at its 270 degree quadrant, the last tiny piece is a line: ours
       `N290 G1 X71.995 Y24.794`, mp.dll `N290 G1 X71.995` (the NCI end is Y 24.79312537: mp.dll's Y is unchanged at .793, ours
       says .794). Next: trace mp_nciloop's quadrant break + CheckArc @180031c30 (ltol$) for buckle-v9 NCI line 20858.
    c. Lathe posts on the Mill-Turn TUTORIAL / millturn (6 per post): mp.dll writes `( MAZAK INTEGREX 100-IV ST )` / `( INTEGREX )`
       and a `G1 Z0. F.0032` / `G0 Z1.2` pair that ours does not (read from the CD / MD: not looked at yet).
    d. An MP output detail seen while tracing: `"PSET", syncaxis$, e$` prints `PSET syncaxis$ 20.` in mp.dll and `PSET 20.` in ours
       (a variable with no format statement, first output): not in a shipped post's normal path; not looked at.
Done on post-lnci-16 (2026-12-20, from 3cb7e83b + master 371039d6):
19. 1082080b: the NCI's 20600 / 20601 lines as mccore writes them (nci_ascii.c before the first op's 999, mp_prm.c
    mp_prm_nci_machine_lines): CCNCMachine::WriteComponentUIDsToNCI @18006eda0 -> WriteComponentUIDToNCI @18006ecc0 (tree pre-order,
    vtable +0x50 first child / +0x70 next sibling), CMachineComponent::WriteUIDToNCI @180090380 (not Type 2):
    `20600` / `%d %s "%s" "%s" %s` = Ent_idns (+0x298), uid (+0x280), the axis labels (Linear @1800a9c70: +0x628 / +0x664; Rotary
    @1800afcf0: +0x508 / +0x544; others DAT_1801f05c0 ""), Name (+0x68); WriteAxisCombinationsToNCI @18006ec10 ->
    CAxisCombination::WriteToNCI @180018df0 (IsValidForCutting only): `20601` / `%d %s %d %s` = Id, uid (+0x1e58), IsMapped,
    Descriptor @180013280 (Name). A mapped combination (MappedAxisCombo @180015f10, object +0x3db0, not in the record): NOT
    DECODED - no 20601 lines are written then, with a warning. peloader serves mp.dll's GetPostAxisCombo (LACB lists) and
    PrmAppExtendedMachineHeader::GetHeaderG19959 / G19958. CHGREC_EX1_REV-A x Haas 4X: 67 lines -> 0 (ours was right).
20. 1082080b + 5dbb6d24 (syncaxis$, 18d): a post's own variable without a fmt statement is output "name value"
    (CPostVariable::CheckAndAddDecVariable @180160f70: CPostFmt::AddAssignment(name + " ", "")); a predefined variable keeps the
    label PreDefineVar @18016a940 gave it, which is mp_variables.tsv other_names VERBATIM (tools/mp_gen_tables.py kept only 1-2
    capital letters): `*mi1$` -> `mi1$ 2.`, `*x$` -> `X-.589215`, `*mtol$` (no label) -> `.0001` (= mp.dll, debug post).
21. 5dbb6d24 (18b): linked variables: an assignment to a +0x68 0x20 variable with linktolvar$ == 1 calls
    CPostMath::SetLinkedVarTolerance @1800c0cd0 (SolveFormulaMathOperator @18008e100): the met_ twin gets the value. The techno 4X
    router's `ltol$ = ltol_m` makes met_ltol$ .05: the last arc piece is a line to the arc end. buckle-v9 x techno: 0 lines.
    SetLinkedVarPlanes @1800c0890 / SetLinkedVarLathe @1800c0050: NOT DECODED.
22. ddd2c68d (18c): the CD's comment-filter flags go into comm_filter$ (InitialAssignFromCD l.102757: UnAssembleCommentFilter
    @180052190, outputs 3 / 4 / 5 / 7 = nc_output_ctrl [0x12b] / [0x12a] / [0x12d] / [0x129] == 0, AssembleCommentFilter
    @18004af40): Mill-Turn TUTORIAL_1 x MPLFAN identical to mp.dll + CD (the machine / group name comments and the Z lines).
    User parts x MPFAN / GF3X / 3X router after each step: 48 / 48 = mp.dll, our output unchanged; postreg 0/16.
23. CD=1 corpus at b10e685a: 3111 / 3131 identical, every mill / router post 0 differ. Our mill output changed only on the 8
    techno 4X router runs (item 21, now = mp.dll). Left (lathe, 20): 8 Haas lathe `()` for the MCX / NC FILE comments (comment_fx
    mode 1 = PathCompactPathExA, a Win32 shell function: ours empty, peloader's stand-in copies; only long paths); 10 millturn.mcam_8
    x 5 lathe posts: mp.dll writes `G1 Z0. F.0032` / `G0 Z1.2` after line 92 (not traced); 2 tien (Fanuc 2X / 4X MT: G0 X11. / Z.5
    lines, not traced).
Done on post-lnci-17 (2026-12-20, from d3bbbc16 + master):
24. bc2105f9 (POST-PCP): comment_fx mode 1 = PathCompactPathExA by Microsoft Learn's documented rule (PathCompactPathExA: cchMax
    counts the NUL, a too-long file name -> "My Fil..."; PathCompactPathA's example "C:\pat...\sample.txt" / "...\sample.txt": start
    of the directory part + "..." + separator + file name; "...\name" too long -> the file name rule: ours, not documented); peloader's
    p_Compact uses the same function. Haas TL 2X x TUTORIAL #1: the MCX FILE comment = mp.dll (was `()`). postreg 0/16.
25. tien x Fanuc 2X / 4X MT (item 23): 0 lines when run one at a time - mp.dll's canned G71 block is not stable when the corpus runs
    posts in parallel (known since post-full-2; the dll output there is garbled: `XG3 X14G3 X28.`). Not an engine difference.
26. millturn.mcam_8 x 5 lathe posts (item 23): lusecandrill$ 0 (the part's CD) -> long-hand drill: mp.dll writes the feed to depth
    and the rapid out (`G1 Z0. F.0032` / `G0 Z1.2` for the lathe drill at line 92; `Z.48` / `G99 G1 Z-.1822 F10.` / `G0 Z1.3` for the
    later C-axis drill), ours nothing: CPostProcessDrill::peck @1800f93f0 (+ peckxyz @1800fa8e0, peckz @1800fac00; decomp
    mcpost_all.c l.141975-142900) is NOT DECODED (mp_nciloop.c drill(), "!N->candrl" branch). Next: port those three.
Done on post-lnci-18 (2026-12-20, from 8f8441fd; master already in):
27. b14a63c3: long-hand drill = CPostProcessDrill::peck @1800f93f0 / peckxyz @1800fa8e0 / peckz @1800fac00 (mp_nciloop.c; the way-out
    moves to the whole initial / reference point are from the disassembly 1800fa655..1800fa6f5: Ghidra lost those movups copies).
    millturn.mcam_8 x 5 lathe posts = mp.dll + CD. Synthetic (BLOCK / DRILL_OUTPUT_FORMAT / DRILL_TIP x cycles x MPFAN / GF3X / Haas 3X
    with rpd_typ_v7$ 0/1, rtnrefht$ 0/1, usecan*$ 0): 216 / 216 = mp.dll (post_oracle_test lh00..lh11). No shipped mill post turns
    canned cycles off with the corpus' CDs: no mill NC change.
    Linked variables (same commit): SetLinkedVarPlanes @1800c0890 / SetLinkedVarLathe @1800c0050 (mp_eval.c link_planes / link_lathe,
    caller SolveFormulaMathOperator l.77543-77551): post_oracle_test lk00..lk11 = mp.dll. post_coverage.sh re-runs every differing run
    alone (SERIAL_RERUN=1; tien's 2 rows were parallel-run noise of mp.dll, item 25).
    Found, not ported: mp.dll keeps the FIRST declaration of a variable declared twice (ours the last); no shipped post redeclares.
28. bee42612: NcMotion.peck2 / cb_retract (NCI 81 +0x50 / +0x60; ops made here: CamParams.drill_peck2 / drill_cb_retract from record
    0x1238 / 0x1248 or the tool's Peck2 / ChipBreak) for Verify's chip-break expansion. Posted output unchanged (postreg 0/16).
29. (this commit) IsValidForCutting for a type-2 (Mill-Turn) machine: the EnoughMachineAxes(0x3d) lathe test (both axis counts != 0)
    -> the 9 lathe / Mill-Turn parts now write their 20601 axis combinations (they warned "no valid combination"). updstr() now selects
    (CPostFormulaSolver::SolveFormulaStringSelect @180091c80 op_updstr -> CPostFstrsel::SelectString @18009a2e0, mp_out.c
    mp_fstrsel_update: the hook was declared but never defined, so updstr selected nothing: MPLFAN's psw_str_mult sg17 / sg18 stayed
    empty, the missing `G18` once y_axis_mch$ = 1). CD=1 on the 9 parts x every post: 51 / 51 = mp.dll (27 / 51 with the validity fix
    alone). Our output changes: lathe posts (`G28 U0. V0. W0.`, `G50 X10. Y0. Z10.`, `G18`) and CAMSHAFT (X9 Handbook 3, a Mill-Turn
    machine) on the 4X mill posts (B axis written: `G0 G90 G54 X-5.3137 Y5.8972 S1528 M3` -> `G0 G90 G54 X-7.7941 Y5.8972 B34.584 S1528 M3`,
    all 8426 motion lines) - both = mp.dll on the new NCI.
    Not ported: MappedAxisCombo @180015f10 (WriteAxisCombinationsToNCI writes it last, made by GenerateMappedAxisCombo @180013770 from
    the combo of MappedUid +0x1ea8): no corpus part has a mapped combo.
    Leads, not ported: item 4 of the post-lnci-18 list (new Mill-Turn ops with Top as the Tplane): CAxisCombination::MtOpAxisSubTplane
    @180016090 (mcmachinedef). Item 5 (the writer's refused drill cases): FUN_180096820 (core_wr.c l.2554) = the approach / retract
    reference points (op +0x150 point +0x158, feed field -3.0 / op +0x292 point +0x298, -4.0), written only while the file position -
    op +0x80 <= bnci_bytes(0) + DAT_1813755a4 (a static set once to the first sof size); drill skips wr_0 with +0x150.
Done on post-lnci-19 (2026-12-20, from ce2b36e2 + master):
30. 2c1d099e: a variable declared twice keeps its first declaration (mp.dll, test posts dup1..dup4 in post_oracle_test.sh): a second fmt
    statement is not taken (ParseFmt's caller mcpost_all.c l.66841-66940: the variable's assignment +0x40 is replaced only without type
    message 8 - the predefined variables' label assignment of CheckAndAddDecVariable @180160f70 is what the first fmt replaces); a second
    ':' / ':=' initialisation is not taken (numbers and strings); '=' is a formula, not an initialisation (`vc : 3` `vc = 4` -> 4); a
    string with a global formula initialised on a later line: the initialisation becomes its formula (still the value after a postblock
    assignment; where mcpost does it: NOT DECODED). No shipped post declares twice (all mill / lathe / router posts scanned): no output change.
31. ce7d2718: the op keys save drill_peck2 / drill_cb_retract (PKEYS_X: PX lines when not the loader's values; Mastercam's op record
    0x1238 / 0x1248 = op +0x11d0 / +0x11e0, NCI 81 +0x50 / +0x60). cam_cli params-load (test tooling); post_oracle_test round trip.
    Open: the .mcam save of a NEW drill op writes 0x1238 / 0x1248 from the defaults' record, not CamParams (mcam_saveops.c l.2081: "not in
    CamParams, the copied op's kept"), so its NCI 81 +0x50 / +0x60 are the defaults' while Verify reads the tool's (question Q-PK below).
32. 612658dc: FUN_180096820 (approach / retract reference points, feed -3 / -4, wpt_to_op) + bnci_drill's G0 for opcodes 2 / 0x37; the
    writer's "drill with an approach point" refusal is gone. BLOCK op 5 patched (cam_cli nciw --rp): the records where the decomp puts
    them; mp_cli = mp.dll on that NCI (MPFAN, GF3X). No stored op in the corpus has either point (no Mastercam NCI to compare).
33. 11004655: the user's PCR parts (local/test-parts/pcr-sorter): tools/tests/post_projects.sh (the two projects through the app: the
    LinuxCNC post, export, then CD=1 x MPFAN / GF3X / 3X router); pcr-sorter is in post_coverage's corpus. Table in item 36.
34. post_coverage: oracle failures are re-run alone (SERIAL_RERUN). The Dynapath failures (mp.dll c0000417 under peloader on multiaxis
    parts) are load-dependent: Dynapath alone over the corpus, CD=1, 4 jobs: 273 / 273 identical, 0 failures.
35. Item 3 of the brief (MtOpAxisSubTplane @180016090) - investigated, NOT ported: its only caller is CCNCMachine::OpMillingTplane
    @180080490 (mcmachinedef_all.c l.98481-98697), for opcodes 0x35 / 0x39 (C-axis contour) and, by default, for an op with
    op_supports_mt_axis_sub, op[0x958] and op +0x95a = 1 (axis substitution) on an MC-extensions machine; its callers in mcmill are the
    C-axis / rotary code (FUN_180061aa0 / FUN_180061d50 / FUN_18026c4c0, decomp/mcmill_all.c l.65256 / 65461 / 424203). The app makes
    neither kind of op, so nothing would call it. A NEW LATHE op in a Mill-Turn group with Top active is a different path: its Tplane is
    the active one (InitOperationViewsToActivePlanes) and lathe_rapid.c refuses a non-lathe plane; what Mastercam does there (the tool
    step's combination plane: CCNCMachine::OpTurningTplane @180080b50 -> AxisComboTurningTplane, or keep Top) is NOT DECODED - next.
36. Item 6 (MappedAxisCombo @180015f10) - NOT ported, no data: MappedAxisCombo(0) = AxisCombinationFromUID(MappedUid) where MappedUid
    is the combination's +0x1e10 uid (MappedUid @180015fe0) and the copy is made by GenerateMappedAxisCombo @180013770 (+0x3db0, with the
    tool storage / part holding components added); IsMapped (a group of class 0x65 / 100) is 0 on every corpus part's combinations, so
    there is no part to make a test with (Mastercam cannot be run here to make one).
Done on post-lnci-20 (2026-12-20, from 625edb63 + master cc3b0327):
37. (Q-PK answered: "do as Mastercam") A new drill op's cycle / pecks: mccore init_op_tool_info @18004c100 (decomp/mccore_toolfilt.c
    l.5577-5609), called by InitOperation for a new op's default tool with param_5 = the machine group's +0x11c0 ("Use tool's step,
    peck, coolant"): only with that flag, for opcode 2 / 0x37..0x39 and is_drill_tool(op +0x2e4), op +0x11c0 = tool +0x3d0 (cycle),
    op +0x11c8 / +0x11d0 / +0x11d8 / +0x11e0 = tool Peck1 / Peck2 / PeckClear / ChipBreak (+0x3d8 / +0x3e0 / +0x3e8 / +0x3f0, in % of D:
    the tool libraries hold 30 / 30 / 15 / 15) / 100 x D, op +0x11e8 = Dwell, op +0x11f0 = the boring Shift % x D. Without the flag the
    defaults file's op keeps its values; a tool picked on the Tool page (GetToolProperty @1808850f0, mccore_toolpage.c l.5380-5433)
    assigns to a copy and leaves them. Ours before: cam_params_from_tool copied the tool's cycle and its % values AS DISTANCES on every
    tool choice (a Peck Drill tool: G83 with Q30.). Now cam2d.c cam_init_op_tool_drill (from cui_opdlg.c pf_newop_tool_steps, the new
    op's default tool) and record patches 0x1230..0x1258, so the saved 0x1238 / 0x1248 (NCI 81 +0x50 / +0x60) and Verify's
    CamParams.drill_peck2 / drill_cb_retract agree. The drill page's own UWM_TOOL_CHANGED handling (if any): NOT DECODED.
38. (brief item 2, (a) answered) A new lathe op's Tplane: the page's own OnInitDialog - CLToolProp::OnInitDialog 0x1801a6eb0
    (mclathe_all.c l.297093-297096, Lathe group) / CLToolPropMt::OnInitDialog 0x1802678b0 (l.438996-438999, Mill-Turn) - sets op
    +0x570 = 1, op +0x11bc = the page's combination and calls CLtlPgCmn::SetOpDefaultTplane 0x1801af890 (l.303914-303945) with newOp,
    BEFORE InitLTool (l.297146 / l.439042): the op's Tplane = its combination's default lathe Tplane (GetDefaultACTplaneId ->
    GetACTplanePtr -> LatheTplane::GetOpTplane), whatever plane is active. Ported in lathe_newop.c lnop_build_st (la_default_tplane);
    the app takes that plane's own origin (cui_lface.c; it took the active Tplane's). TUTORIAL #1 with Top active: a new Groove is made
    (was refused "not a lathe plane"); with op 4's combination picked (6461 Lower Left) its 58 moves = op 4's stored NCI
    (lathe_groove_new_test lgrv_new_oracle: the plact:1,56 stand-in is gone).
39. (brief item 3) The 4 BLOCK.mcam 2018 drill differences were the NCI writer reading the op's TP point records of a 2018 part in
    place (0x398 bytes, the fields from +0x98 on 0x10 later): nci_write.c tp_push narrows them (mcam_tp_rec). BLOCK 2018 ops 4-6
    regenerated (nciw-replace) x MPFAN: the NC = the stored ops' NC (was Z-100000000000000000000. and garbage comments).
40. (37 continued) Auto Drill / Start Hole ops (cui_autodrill.c make_op): FUN_18000d0f0 (mcmill l.10884) calls init_op_tool_info
    with param_5 = 1, so they always take the tool's cycle / pecks / dwell. With the Handbook mill_mm library the NC SPOT DRILL's
    0.5 s dwell now reaches the op, and the LinuxCNC default post refuses it (op suite ad_lcnc*: "Not posted: operation 1 has a
    dwell of 0.5 s", MCAM_DRILL_CYCLES=1 posts G82 P). A new part's group flag (+0x11c0) is the operation defaults library's group
    (cui_grpprops.c grp_ensure, tl6410_mach) until the part has its own: cui_opdlg.c pf_grp_tool_steps.
41. (coordinator) Stored drill cycles for Verify: NcMotion.peck_clr (NCI 81 +0x58) / dwell (+0x38), and an NCI 100 point takes its
    81's cycle / pecks (mcverify FUN_18001b6f0 sets them only at the 81, @18002128f); before a 100 point was cycle 0 with no pecks.
    cam_cli bpinfo with BPINFO_DRILL=1 lists them (ours).
Done on post-lnci-21 (2026-12-21, from 12484b12 + master 8d1f5318):
42. POST-G82 (user approved): nc_post.c check_drill_dwell / post_drill_point: a Drill/Counterbore op with a dwell (and a peck cycle posted
    as plain drilling, POST-P0b) is posted as `G99 G82 ... P<dwell> F..` without MCAM_DRILL_CYCLES=1 (the switch's block, Generic Fanuc
    3X Mill.pst sg81d); a Peck Drill / Chip Break that pecks, with a dwell, is still refused without the switch (G83 / G73 have no P).
    The dialog's Dwell (1089) is live for cycle 0 (and Bore #1 with the switch). Op goldens ad_lcnc / ad_lcnc_mcam / ad_lcnc_prj post
    again: the NC = the programs of before 91f5c180 but `N110 G99 G81 Z-5. R25. F318.` -> `N110 G99 G82 Z-5. R25. P.5 F318.`.
    post_rules_test g82_dwell / peck0_dwell_def / peck_dwell. postreg 0/16.
43. (6.1 item 13) The mill drill page and a tool change: neither DrillCyclePageBase (message map 0x180373720) nor HSTDrillCyclePage
    (0x18033e3d0) handles one (only control notifications); OnSetActive_Page @18028c6e0 re-reads the op (MapToDlg). The op itself
    changes on the Tool page: ToolPageBase::GetToolProperty @1808850f0 (OnItemSelect @180888460 / SetSelectedTool @18088cc00, after
    InitPage cleared +0x359f0) copies the op (0x28d0 bytes, asm 0x1808854e2), calls the tool system +0x118 = FUN_180a96b50 ->
    +0x110 FUN_180a979e0 -> init_op_tool_info(op copy, tool, 1, 1, group +0x11c0 == 1, group +0x119c, true) (asm 0x1808856e6..
    0x18088571d) and copies the op back (asm 0x1808857e7..0x180885873). So item 37's "assigns to a copy and leaves them" was wrong:
    with the group's "Use tool's step, peck, coolant" on, the picked tool's cycle / pecks / dwell (and 0x86 steps) replace the op's.
    Ported: cui_opdlg.c pf_pick_tool_steps (tp_pick, tp_new_tool_done, tl6410_ok). With the flag off (a new part's default) nothing
    changes: rt_drill_b8_tap_noswitch keeps G81 with the tap, as Mastercam. New scenes rt_drill_toolsteps_tap (flag on, the tap
    picked: Rigid Tapping, refused "Misc. #2") / rt_drill_toolsteps_spot (tap, then the spot drill: Drill/Counterbore with its
    0.5 s dwell, posted `G99 G82 Z0. R25. P.5 F398.`).
44. (item 14) METRIC_TUTORIAL_9 view 55: view_to_world @mastercam 180341520 (decomp/mastercam_viewtrans.c l.1510) treats a view
    number >= the session table's count (DAT_1809ac030) as the identity after an _MCAssert("OpmanGUI.cpp", 0x41c) - decoded; the count
    after File > Open (DbViewMap renumbering, duplicate matrices merged) is still NOT DECODED, so whether 55 is past it is unknown.
    The part's op 3 (a Transform) also has six other NOT DECODED refusals (its machine group 0 is not in the part, subprogram 1018 /
    1019, the transform 1003 home, 1000-1002 sequence): it stays refused even with the view answered. Left as is.
45. (item 12) The string ':' after '=' case, leads (no output change: dup3 / dup4 = mp.dll): ProcessPostFormula @1800f3a50
    (decomp/mcpost_parse.c l.49814) turns a string's ':' line record (0x8000) into post table 0x260 (op_colon; op_assign with string
    +0x48 & 4; op_qq) and '=' (0x10000) into 0x261 (op_eq); InitializeOnFind @18007a710 sets the string's value +0x18 and +0x48 |= 0x80.
    Where the 0x260 entry replaces the string's +0x38 formula: still NOT DECODED.
46. (coordinator) tap_pitch_test: a Drill op given a tap tool stays Drill/Counterbore since post-lnci-20 - decoded (items 37 / 43: the
    tool's cycle only through init_op_tool_info with the group flag; a new part's group has it off). tap_rigid now turns the flag on
    (Rigid Tapping, the tool's cycle 7), new tap_rigid_off keeps it off (Drill/Counterbore); both checked; the suite's 10 goldens
    blessed (it had none). 4660d207.
47. Made-ops run (post_coverage_made, all 11 mill / router posts, 3 jobs, chunks by PARTRX - scratch made_all.sh): chunk A (mine /
    pcr-sorter / samples / downloaded, 21 parts) 231 / 231 same; chunk B (2017 training) stopped for time after 20 of 80 parts:
    220 / 220 same (2 load-dependent oracle failures, identical re-run alone). ~15 s per mp.dll run on a loaded machine: the whole
    corpus is ~2900 runs (~11 h at 3 jobs). Resume with PARTRX='^emastercam-training-all_2017_' / _2018_ / _X9_ and MADE=made_B/C/D.
    Ops: 262 written, 0 refused by nci_write, 118 not regenerated here (engine).
Done on post-lnci-22 (2026-12-21, from f8c47b68 + master 20b5e6f8):
48. (brief item 1, 3.3) 63689058: the writer's kind 0x1c (feature-based / solid arc) drill points - get_solid_arc_point @180070a10
    (mcmill_all.c l.75371-75486) and FUN_180066990 (l.68484): only with the op's parent (op +0xd0) of opcode 0x68 / 0x88; 0x88 ->
    view_to_world(tp +0x98, tp +0x302), 0x68 -> the same with Z = op +0x138 (op[0x140] 0), else tp +0x2e8 (parent +0x11ec 0 and tool
    type != 2), else tp +0x2e0; no such parent -> tp +0x98 whatever tp +0x302 says. Also bnci_drill_depth's incremental depth (l.70360).
    The refusals "feature-based op of opcode 0x68" and "solid arc point in view N (not Top)" are gone; a session view (> 8) other
    than the op's Tplane is still refused (its matrix is not read here). Not ported, with reasons: the rotary axis (type 1 unroll in
    bnci_drill l.69768-69820 + unroll_x / unroll_y + get_drill_direction; types 2 / 3 FUN_1800698a0, l.70454-71560), the drill
    subprogram (set_n1018 / bnci_wr_1018 / 1019, mccore), points from another op (tp_get_just_opid + bnci_drill_section of the
    referenced ops' binary NCI, l.69683-69726), and the block drill cases (RBD-1 is PENDING for the non-Top cases): the app makes none
    of these ops (no rotary / subprogram / "points from operation" UI), and no stored op of the corpus hits them (the made-ops run:
    0 refused by nci_write over every chunk run), so a port could not be checked against a Mastercam NCI.
49. (brief item 4) e4a69303: nci_ascii writes a MILL op's 1018 / 1019 by FUN_180085a80's rule (objdump mccore 180085a80..180085b72:
    GetProdEnableBits & 6 -> 0; op not found -> 1; else rec +0x2a == 0 - the drill branch at 180085b28 gives the same), as the lathe
    ones; the refusal is gone. METRIC Multiaxis TUTORIAL 9 (2018) op 3 still refused: view 55 (session view count NOT DECODED), the
    transform 1003 home (FUN_1800a0d70's transform branch, objdump 1800a0e2a..: OpByID over the transform's source list 0x1802ed7c0,
    the home of each source op recursively, then the transform - NOT PORTED), the maximum spindle speed (op 3's machine group: neither
    +0x5bc nor the toolpath-group tree gives one; Mastercam's OMgetOpMachine for a transform op NOT DECODED), the 1000-1002 sequence
    numbers / 1051-1053 comments of an undecoded group (kept, no refusal). Nothing can be compared while view 55 refuses the NCI.
50. (brief item 5) the ':' replacing a string's '=' formula - decoded (comment, no behaviour change): CPostBuildTable::Process
    @180040990 (mcpost_parse.c l.10390-10393) stores ProcessPostFormula's new table entry into the object's +0x38 for both line kinds
    0x8000 (':') and 0x10000 ('='), unconditionally, so the later ':' entry replaces the '=' formula that GetString / op_updgbl solve
    (SolveFormulaVariable l.29439-29441). mp_parse.c cites it.
51. (brief item 6, Left 9) f57df12e: the rough's cut angle cos / sin through the CRT as CRoughTpGeometry::GetAllGeometry 0x1801ed430
    (mclathe_all.c l.348306-348314): for 0 + pi sin is 1.2246467991473532e-16 (ours had 0). TUTORIAL #1 TURNING op 2 (.mcam / .mcx-9):
    16 -> 13 records differ (the 4 pass starts now identical); every other lathe-with-toolpaths section unchanged. The 13 left: the
    pass ends on the part (the shoulder Z -0.245, the arc end, the Z ~ 0 face pass) are off by a constant ~4.3e-16 (ours more
    negative: 2 ulps at |v| ~ 1.8, the plane's origin -1.5434 included) - not the rotation (unchanged by this fix); suspect the order of
    the stock-to-leave shift (ShiftCtourInfo / TranslateCtourInfo, lathe_toolcomp.c) against the origin; not traced further.
52. (brief item 2) The made-ops run is complete (post_coverage_made, all 11 mill / router posts, 2-3 jobs, chunks by PARTRX; scratch
    made_all.sh): A (mine / pcr-sorter / samples / downloaded, re-posted with this branch's cam_cli) 231 / 231, B (2017) 230 / 231,
    C (2018) 231 / 231, D (X9) 273 / 275 - 968 runs, 965 same, 0 differ, 3 oracle failures, all Dynapath and deterministic when
    re-run alone (mp.dll c0000417 / a CFileException on the made NCI of SWARF_METRIC 2017 / X9 and X9 TOOL_AXIS_CONTROL
    RELITIVE_TO_DIRECTION-1_LINE; the stored NCIs of the same parts post with mp.dll; ours writes the program). 805 stored ops: 355
    written, 0 refused by nci_write, 450 not regenerated (6.3: 381 multiaxis, 19 4-axis rotary, 34 surface / 3D, 12 cam2d, 1 block
    drill regen, 3 solids without a Parasolid schema).
Done on post-lnci-23 (2026-12-21, from 385fb0f1 + master ee7353cb):
53. (brief item 1, Left 9) Rough's Z noise - traced, NOT fixed: the 13 records are the pass ends on the shoulder / face (NCI +0x30, e.g.
    stored -0.24500000000000266, ours -0.2450000000000031; face stored -6.88e-16, ours -1.10e-15). ShiftCtourInfo is not in it (op 2's
    stock to leave X = Z, so LatheCutterComp0 does not call it). The part chain's entities (cam2d.c gen_lathe_rough, ent 294 / 295) hold
    x = -0.2500000000000031 = -0x1.0000000000038p-2 exactly as the file stores it (the byte pattern is in the part 6 times; the
    stored NCI's value appears 8 times), and our contour keeps it through the plunge removal / lthcc1 (Praw = Pc = that value); lthcc0
    adds r + min(stock) = 0.03625 (-0.2137500000000031) and the writer takes r off again: -0.2450000000000031. Mastercam's value needs a
    raw -0.25000000000000266 (8 ulps of 0.25 = 2 ulps at |v| 1..2). Ruled out by brute force (scratch python): any order of + / - stock,
    nose, stock + nose on the raw value; a round trip through the cut frame (cos / sin of 0 + pi, either sign, before or after the
    offset); a round trip through an origin (x - o) + o for o any 4-decimal double of the part's records. Where Mastercam's 2 ulps come
    from (build_lctour's conversion of the chain into the lathe frame, or an intermediate frame of the pass-end intersection) is still
    NOT DECODED. No NC output is affected (the posts print 4 decimals).
54. (brief item 3, Left 14) METRIC Multiaxis TUTORIAL 9 op 3 - decoded, NOT ported: FUN_1800a0d70's transform branch (decomp/b11/
    core_b11b.c): CInterrogateMastercamFile::LoadForDependencies, CDependentOperations::GetXformDependents(op id, 1, ids), then for each
    dependent op that is not a transform the home of that op (the mill branch: world_to_view(op +0x870 - op +0x5c0, op +0x572)), kept
    in a list when no listed home is within tol (sqrt of the squared differences < tol); the 1003 home = the LAST listed home,
    make_reals_0; no dependents: the caller's point unchanged. Needs GetXformDependents' order (CDependentOperations, not in the
    decomp set) and still cannot be compared: view 55 refuses the NCI first (the session view count after File > Open, item 44) and
    the max spindle speed of a transform op (OMgetOpMachine for a transform, item 49) is not decoded. Left as is.
55. (brief item 4, 6.3) the cam2d refusals of 6.3 are all engine-side (none is in the post or the NCI writer): "a view on one of the
    part's planes (id > 7)" cam2d.c l.6590 (the contour engine's plane handling), "pocket Remachining, Machine complete finish passes"
    cam2d_pock_rem.c l.325 (sort_pock_bounds' +0x50 parents), "needs closed chains" cam2d_area.c l.1043 / 1061 / 1290 (Area Mill's
    regions from open chains), "a 3D chain in another tool plane with absolute depth" cam2d.c l.4753 (adjust_depths_3d), "pocket
    finish lead ramp / helix heights" cam2d_pock_fin.c l.91, "Dynamic Contour on open chains" cam2d_dyn.c l.350 (mcce FUN_1800930c0),
    "this operation type does not take spline curves" cam2d.c l.6617, and "operation 3" (Mill Essentials Mach op 3: the chain rebuild).
    Each needs its engine decoded (cam2d owner); nothing to do on the posting side.
56. (brief item 2) The Drill writer's rotary axis of type 1 and subprograms, ported from mcmill bnci_drill and checked against it:
    - tools/peloader/mcmill_drl.c (peloader --drill) runs mcmill.dll's own bnci_drill @180067cf0 (with bnci_drill_depth,
      get_drill_direction, drill_view_to_op_view, tp_pt_is_viewdep, get_solid_arc_point and mccore's writers) on an op ent and its tp
      list; bnci_write_to_disk prints each record; bnci_wr_sof, the session's views / machine (FromMCExtensions 0, RotAxisZeroAngle
      none) and get_ent_from_eptr (the case's ENT records) are answered. tools/tests/drill_dll_oracle.py makes N ops from a stored
      Drill op (families plain / heights / rot1 / rot1u (unroll, points on a cylinder) / sub (op +0x1298 / +0x1299, tp +0x92)),
      regenerates each here (cam_cli fileop --mcam, MCAMUI_SAVE_NCI=all) and compares the records after the section start byte for
      byte (+0x10 / +0x14 / the op id / IDN8 masked). MUTATE=1 (our diameter) goes red. Not answered (so not run): FUN_1800698a0
      (types 2 / 3: done, item 63), points from another op (TpOpList / bnci_drill_section).
    - nci_write.c: unroll_xy = unroll_x @1805fd620 / unroll_y @1805fd8d0 (decomp/xform/mccore_roll.c l.392-620), applied in drill_pt
      (bnci_drill l.69767-69820: the point less the WCS origin op +0x720, radius +0x990 / 2, direction +0x998, zero +0x9a0, view
      +0x572, negated by +0xc1c, the angle kept between points from 0) and in drill_depth's incremental depth (bnci_drill_depth
      l.70374-70404, its own angle from 0); only with op +0x9a8 (without it only an MCExtensions machine moves the point).
      The subprogram: set_n1018 @mccore 1800a4a60 (decomp/xformop/wo.c), bnci_wr_1018 @18008f440 / bnci_wr_1019 @18008f590
      (decomp/nciw/core_wr.c l.1101-1257) at bnci_drill's places (l.70046 / 70177 / 70194 / 70237) and its cycle restart at the same
      height when tp +0x92 (l.69900).
    - Results: buckle-v12 op 16 (2 points) 60 / 60 identical (seed 2), tramming-rod op 3 (1 point, incremental depth) 30 / 30 after
      the depth unroll (before it: rot1u 0 / 6, the depth only), test-cube-10mm op 2 2 / 2 (plain).
    No mill NC output changes: no op of the corpus or of the app has a rotary axis or a subprogram (postreg 0 / 16).
Done on post-lnci-24 (2026-12-21, from b684180b + master):
57. (brief item 1, 3.1 view 55) The session view table after File > Open - decoded (Ghidra mc2017 / mccore 2026-12-21; viewer/mp/nci_ascii.c
    tpv_init / tpv_nci_nodes cite it): dbinit @mccore 1802c4770 sets n_views = 18 (decomp/levels/mccore_dbinit_open.c l.51); the loader
    FUN_1802b19a0 (mccore; it calls DbViewMap::Build / GetNewViewNo, Plane::ConvertNoWorkOffset, ...) runs DbViewMap::Build @mastercam
    1803eaac0 over the whole file first: nodes for the view records (DB_ID 0x200 sub 0, number >= 1: type 1), each op's three op_views
    (op +0x570 / +0x620 / +0x6d0: type 3), the planes archive's planes (type 4), each binary-NCI 1014 / 1017 with the number of the 1013 /
    1016 before it (types 6 / 7; byte +0xc == 2: none), the groups (0xd), the reserved views 0..18 (type 4); one node per matrix
    (FindByMatrix @1803ed510 after Matrix33::RemoveNoise); a node matching a table view when made keeps that number (DbViewMapNode ctor
    @1803e81b0, FindView add false: the reserved ones); the rest are sorted by their old number (FUN_1803e5570, comparator FUN_1803e9610:
    node +0xe0 <) and numbered Matrix33::FindView(add true) (first match of 1..n_views, else AddMCView n_views + 1) - pass 0 the view
    records, pass 1 every other node. Then mccore FUN_1802a9560 (decompiled) rewrites the ops' view numbers by their matrices (l.37-55)
    and each NCI 1014's 1013 +0x32 / 1017's 1016 +0x20 with the session view of that matrix (FindByMatrix, else find_view_m create).
    Corpus: 104 parts store their views in an order / with gaps that renumber them (survey: scratch views.py / survey.py; e.g. TUTORIAL 6
    170 -> 19, ...). mcViews holds max_n_views + 7 = 107 MCView (max_n_views 100 = mccore 0x1812ab020's initial value; CMastercamApp::
    InitInstance 18028d2c0; reallocate_max_n_views 18033d0c0), MCView::MCView @1802eb2d0 = the identity, so an unassigned number below
    107 reads as the identity in a fresh session (no assert; a slot left by an earlier file of the same session would keep its matrix -
    not modelled). Ported: pass 0, pass 1's NCI nodes (the op / plane / group nodes of pass 1: NOT PORTED - their matrices are the
    part's planes, as a rule stored or reserved views), the FUN_1802a9560 1013 / 1016 rewrite (the refusal "names view N, which the part
    does not store" is gone), op views not stored -> their own matrix's view (home_pos / lathe_home_nci). TUTORIAL 9 (2018) op 3: 55 ->
    the 1014 matrix's view, 53 (stored 19..52); mp_tplane_rel_test t9_view55 now checks 55 -> 53.
58. (brief item 3) Transform op 1003 home and max spindle speed: FUN_1800a0d70's transform branch ported (nci_ascii.c xform_home) with
    CDependentOperations::GetXformDependents @mccore 1802ed7c0 (decompiled: the op's TP kind 0x17 records' +0x98 ids, no duplicates, the
    op excluded, insertion order, transforms among them expanded breadth first; IDArray::Add @1803b81f0, the caller's array unsorted);
    each non-transform dependent's home (home_pos), kept when none kept is within tol 5e-05; the LAST kept one, make_reals_0. The 1020's
    MaxToolSpindleRPM now takes the machine of OMgetOpMachineGroup(op id) @1803237f0 (the tree, wo_op_group) instead of the record's
    +0x5bc (0 in a Transform op).
Done on post-lnci-25 (2026-12-21, from e6755f56 + master eb8ee4a2; user answers: (1a) one part per session, (2b) port pass 1):
59. (brief item 1) DbViewMap::Build @mastercam 1803eaac0 ported whole (viewer/mp/nci_ascii.c tpv_build, once per conversion from
    conv_prepare on the stored records; the callers copy it - tpv_init): the reserved views 1..18 as type-4 entries first, then the
    view records (type 1), each op's three op views (0x4000 sub 1 without op_has_no_view: op +0x6d0 / +0x570 / +0x620, type 3), the old
    planes entity (sub 6, type 2), the planes archive's planes of class 1 (GetPlanes(.., 0) @1802b7460 = every plane incl. the unnamed
    PlaneBase objects - wo_planes_ex(all); their number = GetViewNo(true): a temporary FindView(add true) for that read only, kept as the
    node's new number), the NCI 1014 / 1017 nodes (types 6 / 7) and the 1027 list (std::map by 1027 +0x10, "added matrix from WCS in
    NCI"); DbViewMap::Add's order (type 1, then not 6..8, then the rest), old 0 -> 1, one entry per matrix (Matrix33::operator<
    @180428220: IsEqual 2e-7 else rows lexicographic - P3D::operator< @18042fc90), RemoveNoise(1e-7) (DbViewMap +0x48, P3D::RemoveNoise
    @1804301d0); pass 0 / pass 1 over the unnumbered entries in map order stable-sorted by number. The session's toolpath groups at
    Build time: none (the loader FUN_1802b19a0 calls Build at 1802b22a4, after DeleteAllSheets / FUN_1802ae890; the file's groups are
    stored after it and renumbered by FUN_1802a9560 - its group FindByMatrix calls are NOT PORTED: no posting reads a group's view).
    The op views are now renumbered as FUN_1802a9560 does (FindByOldViewNo(V) @1803ed7c0: the first map entry with number V; tpv_old)
    in home_pos and lathe_home_nci (was: by the op_view matrix when the number was not in the session); an unassigned number < 107
    reads as the identity (item 57). Corpus survey (105 renumbering parts): no op / plane entry takes a new number (every op view
    matrix is a stored or reserved view, every class-1 plane a reserved one), so no NCI changes. Test: mp_tplane_rel_test
    viewmap_pass1 (tools/tests/viewmap_patch.py: a copy of WCS_EX-0 with op views 77 at 30 degrees and the identity planes at 45
    degrees -> "type 3 old 77 -> new 19" and "type 4 old 19 -> new 19": both 19, as decoded - the plane's temporary number is not
    re-reserved). NCI_VIEWMAP_DEBUG=1 lists the entries. Not decoded: CheckAndFixMatrix's repair tolerance (ours: a zero row = bad),
    std::sort's order for ties past 32 entries (ours stable).
60. (brief item 6, 3.1 l.1720) The lathe 1003 home from the tool (op +0x868 = 2): get_lhome_pos_sys (mclathe_all.c l.132013-132021):
    SetInfo(op +0x544) + LATHETOOLCLASS::GetHomePos(p, IsMetric()) @18014e950 = class +0x780 / +0x788 = the part's tool body +0x778 /
    +0x780 (LATHETOOL = class +8), x 25.4 when metric, V2ToV3(p, 0.0), AddWCSOriginToPt3D(op +0x6d0); the refusal is gone (nci_ascii.c
    lathe_home_nci). No corpus op has +0x868 = 2: no output change. Not checked against Mastercam NCI (user 2026-12-21: keep it with the
    decompile as the source - no lathe, no Mastercam save available).
61. (brief item 6, 3.1 l.1668) Lathe canned 1018 / 1019 with +0x2a != 0: GetProdEnableBits @mastercam 18010a480 is set by
    SetProdEnableBitsFromMachineType @180258560 (Ghidra 2026-12-21) from the active group's machine type (1 mill 8, 2 lathe 0x20 /
    Mill-Turn 0x100, 3 router 0x40, 5 wire 0x10; the others cleared), so & 0x120 = the op's machine group's CCNCMachine::Type 2: written
    then (the decoded group, McamFile.mach_type); refused only for an undecoded group. Test: lathe_canned1018_test.sh (tien.mcam's
    1018 / 1019 patched to +0x2a 1: the same NCI text).
62. (brief item 5) TUTORIAL 9 op 3's 1000-1002 sequence numbers / 1051-1053 comments: op_in_decoded_group now asks OMgetOpMachineGroup
    (wo_op_group: +0x5bc, else the tree - a Transform op has +0x5bc 0, as item 58's spindle limit): op 3 is in the decoded group, its
    sequence numbers are the control's (= the stored ones) and the 1051 "Mill Default MM" / 1053 "Machine Group-1" lines are written
    (were missing: "NOT DECODED ... undecoded group"); TUTORIAL 9 now converts with 0 NOT DECODED lines.
Done on post-lnci-26 (2026-12-21, from 19c3d123 + master cce9fa5a):
63. (brief item 1) The Drill writer's rotary types 2 / 3: mcmill FUN_1800698a0 @1800698a0 (l.70449-71560) ported whole as nci_write.c
    drill_section_rot, with get_drill_direction @18006f650 (l.74498-74725: the axis op +0x978 - op +0x960 normalised, FUN_18006de60 l.73463 -
    view_to_world by the WCS view op +0x6d2 and its row of the Tplane, sign flipped to it; the point's source by tp +0xd0 (FUN_18007a550);
    an arc source with type 2: the arc's view +0xc8 unless the axis lies in its plane, else rows (axis, n x axis, n) or (axis x n, axis, n)
    turned 180 degrees about the axis (SysTypes operator* @180002a10, objdump: diag(1,-1,-1) . M) when the point is below; any other source:
    the radial direction (RemoveWCSOriginFromPt3D @MCMachineDef 1800edc50, the axis letter +0x95c zeroed) with rows (axis, r x axis, r) /
    (axis x r, axis, r); find_view_m(create) each time; no source: view 1; axis along the Tplane Z or no radius: op +0x572),
    get_bolt_grid_view_n, get_drill_depth @18006f430 (its own depth rule, not bnci_drill_depth's), drill_view_to_op_view's rotary branch
    (view_to_world, find_view_m(op +0x578) resets op +0x572, world_to_view). The first point's view becomes the op's Tplane / Cplane (op
    +0x570 / +0x620: number + mcViews matrix, origins kept); a new cycle in another view rewrites them and starts a section again
    (bnci_wr_sof: 1011 .. 1002 inside the op's section); type 2 starts a cycle at the same height when the tool axis turns (l.70847-70907).
    The views: the session's mcViews after File > Open (nci_ascii.c mp_session_views_*: tpv_build + tpv_init, one table per loaded part,
    views find_view_m adds stay as in Mastercam's session; the op view numbers renumbered by FindByOldViewNo as FUN_1802a9560 does). The
    caller re-reads the op (DatabaseRetrieve, mccore_filter.c l.3530-3546) before the retract point and the end of section, so the
    rewritten views end with bnci_drill (ours: a copy of the record). Refused (NOT DECODED): a point source whose idn differs / not by
    its eptr (fill_in_ent_idn), an arc / bolt-grid view number the session renumbers (FindByOldViewNo for entities is not decoded).
    Also: make_reals_0 = mccore 18013ac10 (objdump: 0 < |v| < 1e-9 or |v| > 1e64 -> +0; an exact -0 stays) for the writer's points and
    the 100's matrix (was |v| < 5e-5, -0 -> +0: found by the oracle on the rotary matrices' -0 entries).
    Oracle: tools/peloader/mcmill_drl.c answers mcViews as data (CTypedPtrArray<CObArray, MCView*>, 107 MCView, VIEW / NVIEWS lines),
    find_view_m with create + mccore n_views, RemoveWCSOriginFromPt3D, and prints the op's views at every section start;
    drill_dll_oracle.py families rot23 / rot23s (types 2 / 3, axis X / Y / skew, points about the axis, subprogram, op +0x292), the
    session table from ours (NCIW_SESSION_VIEWS), every section start compared (point, Tplane / Cplane number + matrix), the caller's
    retract point left out. buckle-v12 op 16, tramming-rod op 3, test-cube-10mm op 2: 70 / 70 identical each (seed 2, all 7 families);
    rot23 + rot23s seed 5: 60 / 60 on buckle-v12 and tramming-rod (views 20 / 21 added); MUTATE=1 (the axis end) goes red.
Left:
9. Rough's Z noise: 13 records of TUTORIAL op 2 (item 53: the 2 ulps are between the file's chain value and Mastercam's contour;
   next: Ghidra build_lctour / CRoughTpGeometry::GetAllGeometry 0x1801ed430's chain conversion for a Top view with a lathe plane
   origin, or the pass-end intersection (RoughArea's section ends) for an intermediate frame).
11. every mill row of the corpus is identical to mp.dll (stored ops: post-lnci-20; made ops: item 52). Open mill items, none hit by
   the user's programs (postreg 0/16): the writer's rotary types 2 / 3 are done (item 63); points from another op (item 16 below), the
   block drill rotary / subprogram cases (RBD-1: keep Top only, refuse other views). The 3 Dynapath oracle failures are a known oracle
   gap (user 2026-12-21; formats/oracle_results.md), not worked on.
14. METRIC Multiaxis TUTORIAL 9 op 3: done (items 57 / 58 / 62).
15. 6.3's cam2d refusals: engine work (item 55), not posting.
16. Not started on post-lnci-26 (context): the brief's items 2 (drill points from another op), 3 (Rough's Z noise, Left 9), 4 (3.4 /
   3.1 with synthetic lathe parts). Notes for 2 (points from another op, op_is_opid @mccore 1800c6f30: op +0x28b), from bnci_drill
   l.69665-69712 / FUN_1800698a0 l.70624-70675 and mccore decomp/ncidrill/core_opid.c: tp_get_just_opid(op id, 1, 1, ent, &list, &n, &ok)
   @180037690 walks the op's ASSOC tp records (get_ent_assoc, +0x60 == op id) of kind +0x90 == 0x17 and lists them (the referenced op id
   at tp +0x98; with param_3 duplicates skipped, id_exists_in_array; an id whose op is gone: FUN_1800b6b00 on a Mill-Turn product). For
   each: TpOpList::OpByID must be a drill op (op_is_drill) else the write fails; a referenced op without its subprogram (op[0x1298] 0)
   is switched on (DatabaseRetrieve, op +0x94 dirty = 1, +0x1298 = 1, +0x1299 = subs_get_status(this op) == 2, rewrite_ent_assoc) and
   THIS write fails (*ok = 0: Mastercam regenerates the referenced op and comes back - the order is the caller's, not decoded). Else
   bnci_drill_section(id, &recs, &n) @18006b510 (l.71566-71700): the referenced op regenerated first when dirty (bnci_regenerate_op),
   then its section read (bnci_read_sos / bnci_read_from_disk) and every record from each 81 up to the next 80 (80 not kept) appended.
   The point loop then walks those records beside the points (local_2c50 / local_2bb0, index iVar30): 0x3fb (1019) / 0x51 (81) / 100
   / 0x3fa (1018) decide where a cycle restarts, and the 1018 / 1019 written are the referenced op's (+0x1c = subpgm_n1018 +4, +0x2c =
   its +0x1c) - this op calls the other op's subprogram. Harness: answer tp_get_just_opid / TpOpList::OpByID / bnci_drill_section (or
   bnci_read_sos + bnci_read_from_disk) from the case (the referenced op's stored section); ours: the referenced op's NCI records
   (stored, or the ones written in the same save) and its op record. No corpus op has +0x28b.
Done on post-lnci-27 (2026-12-22, from 673ff0d7 + master):
64. (brief items 1 / 2) Points from another op (op +0x28b) in the Drill writer: tp_get_just_opid (kind 0x17 tp records, +0x98 ids without
    duplicates), OpByID (op_is_drill; a referenced op without its subprogram or dirty: refused, Mastercam switches it on / regenerates it
    first), bnci_drill_section @18006b510 (the referenced section from its -2: bnci_restore @mccore 180133f40 gives the op's +0xe8 the
    -2's place in the session NCI file - FUN_1802cfb60 sets the stored value to -1 - so ours takes the part's first -2 with +0x18 and
    +0x1c == the id; 81 .. 80 kept; a section not found before any record: local_2c68 cleared, the points drilled as the op's own;
    after another op's records: refused - Mastercam frees the list twice), and bnci_drill's walk of those records beside the points
    (iVar27 / iVar26 / iVar28, local_2c5b / local_2c62 / bVar10, the list's 1018 / 1019 written with +0x1c = this op, +0x2c = the list
    op's +0x1c; LAB_1800692d4 *ok = 0). Harness: mcmill_drl.c REFOP / REFSEC lines answer OpByID / tp_get_just_opid (Win64 long is 32
    bit: a 64-bit *n overwrote bnci_drill's local_2bf4 = the point count - every earlier opid run wrote nothing) / bnci_read_sos /
    bnci_read_from_disk; drill_dll_oracle.py families opid / opids (CASES=opid,opids, DRILL_REF=ids; stage A regenerates each reference
    with its subprogram). Result on Handbook BLOCK.mcx-9 (op 5, refs 4 / 6): NOT VERIFIED - ours never sees the kind 0x17 records (Left 17);
    the cases where both sides fail agree, the others are "ours refused".
    Rotary drill (item 63's refusals): an arc source's view by GetNewViewNo @mastercam 1803ee1e0 (nci_ascii.c mp_session_views_gnv: the
    m_MapByOldViewNo copies DbViewMap::Add keeps, Build's numbering; two matrices under one old number: FUN_1803e56c0's order NOT DECODED,
    refused), as FUN_1802d3ad0 reads the arc (mccore_dbread.c l.3555-3568, not valid -> 1); a bolt / grid source's +0xd8 by FindByOldViewNo
    (FUN_1802a9560 rewrites tp kinds 2 / 3 +0xd8, 0x1c +0x302, 0x27 +0x184, 0x28 +0xb0 as the op views: post-lnci-24 scratch core_remap.c
    l.363-375 / 450-460); a source found only by idn: fill_in_ent_idn @mccore 180033fc0 -> find_ent_idn @180033fd0 / get_db_ent @1802c8450
    (decomp/ncidrill/core_fillidn.c, core_getdbent.c: the first DB entity of mask 0x19058f, not 0x4000, sel bit +4 & 1, +0x34 == idn; ours
    the part's records in file order). Not run against the DLL yet (the rot23 families have no such sources).
    Record 20701 (nci_ascii.c b2s): FUN_1808cb150 at 18008b551 with r8b = sil = bnci_to_string's param_4 (objdump: movzx esi,r9b at
    180089bb2, rsi not written on the path to it); Empty, "20701\n" when param_4, then Ordinal_4604 = CString::Format("%d", +0x18) replaces
    it (Format: mccore_dbread.c's one log CString takes 7 Formats, never emptied), append_long +0x1c .. +0x28, FUN_1808c97c0(+0x2c). No
    corpus record has 20701.
    Checks (2ebb797f): postreg 0/16; post_projects 6 / 6 (LinuxCNC programs identical but the date line); drill_dll_oracle 60 / 60 x 3;
    regress_par list: op 2/1219 (area_tool_recalc x2, baseline), the rest clean (mp_tplane_rel_test needs viewer/mp nci_dump built:
    `make -C viewer/mp` - a fresh worktree has none; PASS once built).
Done on post-lnci-28 (2026-12-22, from 72b050b7; master already in):
65. (Left 17, option (a)) da375c83: a stored hole op's TP kind 0x17 records ("points from operation", tp_get_just_opid @mccore 180037690)
    are kept through load and save. cam_fileop.c: CamOp.opref_at / opref_id (the number of holes before each record, its +0x98; more than
    16: the op stays as stored). mcam_saveops.c: the stored-records copy (nptrec) keeps them in file order; the fresh writer (holes edited)
    copies the op's own J-th 0x17 record back before hole opref_at[J] (opref_copy); +0xf0 counts them; after the op loop a kept record's
    +0x98 is renumbered when the op it names was written under a new id (opid0, as the FBM children's); tp_nci_order permutes only the
    point records. Project files: OPREF lines (cam2d.c). A Drill Point Manager Sort / Reverse: item 70 (DPM-17, Mastercam's slot rule);
    an Add / Delete keeps a reference before the hole that had its place (those writers are not FUN_18006cdc0: NOT DECODED).
    Checks: tools/tests/tp17_roundtrip.py (post_oracle_test): BLOCK op 5 with two 0x17 records, regenerated and saved twice: 6 records,
    0 differ (all bytes but eptr / time / idn / op id / op eptr); master's cam_cli: 4 records. drill_dll_oracle CASES=opid,opids DRILL_OP=5
    DRILL_REF=4,6 on BLOCK.mcx-9: seed 2 40 / 40 (10 with records compared, 30 where both sides write none: bnci_drill's *ok = 0), seed 5
    60 / 60 (24 with records); MUTATE=1: the 10 with records go red. The oracle now prints how many same cases compared records. The
    standard families: buckle-v12 op 16, tramming-rod op 3, test-cube-10mm op 2: 60 / 60 each (seed 2). No mill NC output change.
66. ab0b19ac (3.4): move_ang$ / move_ang3$ - CPostMath::FindMoveAngle @1800bc310 -> find_angle @1800c3790 (decomp/mcpost_run.c l.2590 /
    l.7622, plane_map @1800c73d0, vlh / vrh @1800c8a90 / 1800c8ab0, restrict_angle) as decompiled, called where mcpost calls it
    (LegacyLinearPostCall, LegacyCircularPostCall, drill (both cycle blocks), fiveax_motion_data). post_oracle_test: a post of ours that
    prints them at every move with move_ang_pln$ 1 / 2 / 3 / -1: BRACKET4 (23081 moves), router (39), BLOCK (222), TUTORIAL #1 TURNING
    (110; 100 distinct arc angles in XZ) = mp.dll; the old engine differs (router: 72 lines). No shipped post reads them.
67. (3.4) GetValue on a string operand = 0 (CPostFormulaSolver::GetValue @1800858e0, mcpost_parse.c l.22020: no case for the string
    kinds) and GetString on a number = "" (GetString @1800855b0, l.21916): mp_eval.c val_d / val_s; post_oracle_test gv.pst = mp.dll.
Rough's Z noise (Left 9 / 18), not fixed: the op's WCS origin is -1.5434000000000019 (not -1.5434: op +0x6d0 matrix identity, origin
    +0x50); our lathe-frame value of the shoulder is x - o = 1.2933999999999988, Mastercam's (stored + its origin) 1.2933999999999992 -
    2 ulps at 1.29, still not reproduced by any order of origin / stock / nose shifts tried; next: Ghidra chain_to_ctour_array_break
    @mccore 180283120 (decomp/cs10_chain_area.c l.301: the chain into the view +0x6d2 frame, called by lchain_to_ctour_array @1800188f0 with
    an ActivePlaneSaveRestore of that view) - its point conversion's arithmetic.
Left (post-lnci-28):
17. Done (item 65).
   records from its holes, so the kind 0x17 references (and their place in the list) are dropped; needs a CamOp list entry for them
   (cam_fileop.c ~l.1057, mcam_saveops.c drill tp writer ~l.3615) - then re-run drill_dll_oracle CASES=opid,opids on a BLOCK copy
   (DRILL_OP=5 DRILL_REF=4,6) and MUTATE=1 (moves the first reference 1018: must go red).
18. Rough's Z noise (Left 9): lead above. 3.4: items 66 / 67 done; the rest of 3.4 (round_opt$ of arcrad$, breaks() with a user
   postblock, comment_fx modes 2-4, $I10_OUTPUT inf / nan, the initial values) and 3.1 l.1720 (synthetic lathe parts: no DLL harness for
   get_lhome_pos_sys yet) not started.
Done on post-lnci-29 (2026-12-22, from 78497b5a + master):
68. (3.4, the user's answer 2: decode the parser's typing) mp_parse.c / mp_run.c. CPostFindVars::Process @18007ab00 declares only at
    column 0 (cases 4 / 0x1d): a postblock body line creates no variable, so a formula to an undeclared label is UnreadableFormula
    @1800f5ba0 (ParseFormulaItem @18014c510 finds no label; message 0x138a; dropped) and an output element naming one is dropped
    (UnreadableElement @1800f5730). WriteFormula @180081780's type checks (operator words of AddOperator @1800d0e50: A +0x24 = the
    tsv's 2nd word - 0x2 operands match, 0x10 / 0x20 result type; B +0x28 = the 1st - operand types 0x10 / 0x20, 0x1000 / 0x2000) ->
    RemoveFormulaInstructionsOnFail (instruction 6000, refused by SolveFormula @1800893f0 / SetLevelOffsetAndValidate @180086bd0): a
    string formula with a number operand, a number into a string and the reverse are dropped and the target keeps its value (tc_op /
    tc_expr). A failed if / while condition uses the boolean's result byte +0x3a (1 at the start; SetNextLinkedBoolean @18012b2f0 sets
    the next boolean's byte to this one's result: MpItem.bslot / bfail, MpRun.bres); a lone string condition is true when not empty
    (SolveFormulaMathOperator @18008e100, Ordinal_7744). post_oracle_test ty2 / ty4 / ty7 / ty8 / ty9 = mp.dll (ty6, `while` on an
    unreadable condition, loops forever in mp.dll: not used). mp_parsecheck over every shipped post: no formula dropped (the names the
    old pass 1 created - toolend_flg, prev_spindle, cutoff_proc, toolend_flag, sav_n, gcode2 - are all declared later at column 0).
69. (3.4) round_opt$ of arcrad$: LegacyCircularProcess @180034b80 (decomp/mcpost_nciread.c l.2053-2069, UnAssembleRoundOption
    @1800c1b50): with its ones digit > 0, arcrad$ / arcrad_end$ are the distances of the unformatted start / end to the unformatted
    centre (sqrt(dy*dy + dx*dx)), else of the formatted ones (mp_nciloop.c legacy_circular_process). post_oracle_test ro1 = mp.dll
    (round_opt$ 0 / 1 / 2 / 11 / 102 checked in scratch: all = mp.dll, 1.. differ from 0). $I10_OUTPUT inf / nan (msvcr120.dll
    18007e90b-18007e9d5): mantissa text "1#INF" / "1#IND" / "1#QNAN" / "1#SNAN", exp 1, through _fptostr as digits (mp_fmt.c
    i10_output17; the old empty output for nan removed): inf - inf prints -1., inf is clamped to 1e20 by ValidateNumber already.
    Numbers in a post (ParsePostDouble @18014d170): digits and one '.', no exponent (`1e3` = 1, then the label e3; mp_parse.c). post_oracle_test
    ti2 = mp.dll. comment_fx mode 2: ReadTranslationTable @18011d960 reads <application directory>\mptrans.tbl (256 "%hd" lines,
    TranslateString @18014e410); ours has no application directory, so the read fails as with no file: result "", first argument 0
    (post_oracle_test cf2 = mp.dll, whose harness directory has no table either). Question for the user: where ours should look for
    mptrans.tbl (no Mastercam install on this disk has one).
DPM edits on an op with kind 0x17 records (the user's answer 1 (c): decode Mastercam's Drill Point Manager first). Decoded (mcmill,
    decomp/mcmill_all.c), NOT implemented - put to the user: the DPM tree (FUN_180085bf0 l.89997) lists only TP kinds 1 / 0x1b and
    'B' / 'G' patterns, so a 0x17 record is never shown or edited (tp_ent_is_control @1800799c0: kinds 2, 3, 5, 6, 0x16, 0x17, 0x29 are
    control records). The sorts (dispatcher FUN_180076d20 -> e.g. FUN_180077970) and Reverse (FUN_180087f20 -> FUN_180077290) write back
    through FUN_18006cdc0 (l.72673): FUN_180071a70 (l.76216) gathers the eptrs of ALL control and point records and sorts them by pointer
    value; the sorted points take those slots in order, a view-dependent point first giving a slot to its own control (FUN_18006dab0).
    The free 0x17 controls are never rewritten, so their slots are overwritten by points and the last slots keep stale copies of points:
    after a sort / reverse Mastercam's list has no 0x17 record left where it was and a duplicate point (by the decode; not run).
    Ported on post-lnci-30 (item 70, the user's DPM-17).
Left (post-lnci-29): Rough's Z noise (lead above: chain_to_ctour_array_break / lchain_to_ctour_array @1800188f0, not traced further;
   world_to_view @mastercam 180341b30 is a pure rotation, so the origin subtraction is in the chain conversion); 3.4: breaks() with a
   user postblock (BreakLines param_5 0 / 1), comment_fx modes 3 / 4, the initial values (pst_mode$ = GetMcamPostMode: the app's
   runtime), the `1e3 + 2` formula extent; 3.1 l.1720 (lathe home from the tool: no DLL harness for get_lhome_pos_sys); the DPM
   question above. Checks of 880f518d: post_oracle_test 97 ok, postreg 0/16, CD=1 user parts 165 / 165, post_projects 6 / 6,
   drill_dll_oracle 60 / 60, regress_par list op 2/1221 (baseline) and the rest clean.
Done on post-lnci-30 (2026-12-22, from 062fc461 + master a92902fc):
70. 30b1b07a DPM-17 (user 2026-12-22, "Copy Mastercam exactly"): FUN_18006cdc0 @18006cdc0 (decomp/mcmill_all.c l.72673-72760) is the
    write of every DPM sort (FUN_180077480 / 77970 / 77ba0 / 77fd0 / 78490, called by FUN_180076d20 for a method > 0, moved or not) and
    of Reverse (FUN_180077290 l.80262). FUN_18006caf0 (l.72508) reads the op's points (kinds 1 / 0x1b / 0x1c) and controls
    (tp_ent_is_control @1800799c0: 2, 3, 5, 6, 0x16, 0x17, 0x29); FUN_180071a70 (l.76216) sorts all their eptrs ascending; the k-th sorted
    point gets the k-th eptr (rewrite_ent_assoc); the slots past the points are not written (l.72721: only when op +0xf0 = points +
    controls or op type 0x1c / 0x71). So a 0x17 record in a last slot stays a reference, one in a first slot is overwritten, and a last
    slot that held a point keeps a stale copy: the list has a point twice. Ours: mcam_load.c tp_slots_write / mcam_tp_reorder (stored op,
    F.tp) with McamFile.tpord now a slot map over point + control records (repeats; project TPORDER lines the same, mcam_tp_slots_apply),
    mcam_saveops.c tp_order_apply over the same records; the DPM list and CamOp.opref_* by cui_dirty.c holes_slot_write (changed ops,
    pending edits: op_points_slots); cui_drillpm.c (the thread-mill agent's file, 4 small hooks): dpm17_write in the sort tail and in
    Reverse, the references into the op at close, a "dpm ref" dump line. Not ported (a message, the sort not stored): an op with control
    records other than 0x17 or a view-dependent point ('B' / 'G', FUN_18006dab0) with controls; the depth filter / Add / Delete writers.
    Test: tools/tests/dpm17_slots.py (post_oracle_test, the Qt app offscreen): BLOCK op 5 with 0x17 at slots 2 / 4 -
    before P1 R4 P2 R6 P3 P4; Reverse -> P4 P3 P2 P1 P3 P4 (the op dirty, saved fresh); Sort (method 2) -> its 4 points then P3 P4 (the
    op clean, records rewritten in place, id kept); the saved records = the rule = the DPM list. No mill NC output change.
71. bea7d2ec (3.4) comment_fx modes 3 / 4: SolveFormula (mcpost_parse.c l.29622-29733; objdump 18009320a-180093496): the head of components
    +0x20 (the comment list at +0x18) for 3, +0x90 (the probe comment list at +0x88) for 4; an empty list -> "" (je 1800935d7), else the
    walk ends, found or not, at 180093496: status 0x80000 and return (the found text is dropped). mp_eval_fn.c + mp_nciloop_probe.c
    mp_nci_comment_list. post_oracle_test cf3 = mp.dll (mode 3 fails already at pheader$: the comments are read ahead).
72. bea7d2ec (3.4, initial values) pst_mode$ = GetMcamPostMode (CPostRun l.15648; CPostComponents +0xe2 = mp.dll's post_mode, decomp/mp_driver.c
    l.1402 / 1865): Mastercam's Operations Manager Post passes 2 (COpMgrTree::PostSelected / OMpostOperations -> OpMgrPostX(.., 1, 2, ..),
    decomp/mastercam_post_dirty.c l.693; OpMgrPostX l.25467 writes post_mode). MpEnv.post_mode: the app 2, mp_cli 1 (= tools/peloader's
    ?post_mode@@3FA, so every oracle compares alike; --post-mode N). Was 0. No shipped post reads pst_mode$ (mprint's message box is not
    shown here either way). nc_lout$ (SetPostBlockWrote) and param_read$ were ported before. cf3 checks pst_mode$ 1 = mp.dll.
73. (brief: the unreadable-condition while) already the decoded behaviour since item 68: a dropped while condition reads its +0x3a
    (mp_run.c mp_bool), so it loops as mp.dll does (ty6 hangs mp.dll); ours stops at its old runaway guard ("while loop runaway") -
    kept out of the suite.
Left (post-lnci-30): Rough's Z noise (no NC change: 4 decimals; next as before: chain_to_ctour_array_break @mccore 180283120's point
   conversion); breaks() with a user postblock (BreakLines @1800aa450 param_5 0 / 1, BreakLinesOperationPostCall, pbreaks_in$ /
   pbreaks_out$, GetPostBreaksActive, xresult$ / t1$ / t2$: decode read, not ported - no post on disk uses it); `vb = 1e3 + 2`
   (GetFormulaEnded @1800eb900 decides the formula's extent: not traced); 3.1 l.1720 lathe home from the tool (no DLL harness);
   ApplyControlDefaultTypeValue / SetNciArrayEnum. Checks of e3c06086: post_oracle_test 99 ok, postreg 0/16, CD=1 user parts 165 / 165,
   post_projects 6 / 6, drill_dll_oracle 60 / 60 (test-cube-10mm op 2), mp_tplane_rel / lathe_canned1018 PASS, regress_par list op
   2/1221 (baseline) and the rest clean. A fresh worktree needs `make -C tools/peloader` (post_oracle_test / drill_dll_oracle use the
   tree's own peloader) and DRILL_PART=<a copy of test-cube-10mm.mcx-9> DRILL_OP=2 for drill_dll_oracle.
post-lnci-31 (2026-12-22, from post-lnci-30 81ec3620 + master b8709efb; session wound down before any code change): user answers - (1) (b)
   port the bolt / grid handling of the DPM sort and the other control records, then the depth filter / Add / Delete writers; (2) keep
   the runaway guard (POST-LOOP). Read for (1), NOT implemented yet (next agent starts here):
   - FUN_18006cdc0 (mcmill_all.c l.72678-72775) with the view-dependent points: the slots = FUN_180071a70's ascending eptrs of points
     + controls; walking the sorted points (puVar6 = point +0x80), a point with tp_pt_is_viewdep(point +0x98, 0) (= nci_write.c
     viewdep0: +0xb0 'B' / 'G' and +0xe8 > 0) first calls FUN_18006dab0 (l.73324: local = the +0x20 of the first control whose +0x34
     (idn) == the point's +0xc8, else 0), then the first control with that idn and its +0x92 placed flag clear takes the next slot
     (+0x20 = slot eptr, rewrite_ent_assoc, +0x92 = 1, slot++); the point's +0x80 and +0xd0 = that control's eptr (its new one; 0
     when none matched); then the point takes the next slot. Controls never matched (0x17 and any other kind) are not written, so the
     slots used = points + placed controls and the rest keep their records (item 70's rule is the case of no view-dependent point).
   - Where it goes: mcam_load.c mcam_tp_reorder (today returns -1 for "nc && (vd || other)") + tp_slots_write need the point's +0xc8,
     the control's +0x34 and +0xe8 (TpRef has none of them: add, read in mcam_load.c), and McTpOrd needs per-slot link values (the slot
     whose eptr goes into +0x80 / +0xd0, or 0) that mcam_saveops.c tp_order_apply writes; a second sort composes them (an unwritten
     slot keeps its old link). The CamOp path (cui_dirty.c holes_slot_write / op_points_slots, cam_fileop.c ~l.1057) keeps only 0x17
     records: kinds 2 / 3 (bolt circle / grid controls) and the 'B' / 'G' points' links must become CamOp entries too ("keep those
     controls in our op model"), and the fresh drill tp writer (mcam_saveops.c ~l.3615) must write them back. Note cam_fileop.c reads
     a 'B' / 'G' point's +0x98 as world (it is in the view frame: view_to_world(op +0x572) as nci_write.c does).
   - No corpus op is known to hold kind 2 / 3 records: a test needs a synthetic part (as tp17_roundtrip.py / dpm17_slots.py patch BLOCK
     op 5) - make one point 'B' with +0xe8 1 and a kind 2 control whose +0x34 = the point's +0xc8.
   Then the brief's order: the depth filter / Add / Delete writers (decode), Rough's Z noise, breaks() with a user postblock,
   `vb = 1e3 + 2` (GetFormulaEnded), ApplyControlDefaultTypeValue / SetNciArrayEnum, 3.1 l.1720 DLL harness.
Re-run the op suite before reporting (lathe_canned1018_test is in regress_par's list since post-lnci-26).
Rules for the runs: XDG_CONFIG_HOME = a scratch folder with COPIES of ~/.config/mcamui/paths.conf and icons.pack (check before each run:
an empty one changes misc / tool results); GOLDEN_EXT a scratch folder (its MISSING lines are not failures: compare the outputs read-only
with ~/mastercam-re/regress/golden/<suite>).

### 6.3 Stored mill ops not regenerated here (engine gaps, post-lnci-22 made-ops run, every chunk)
post_coverage_made over the whole corpus (chunks A mine / pcr-sorter / samples / downloaded, B 2017, C 2018, D X9 training): 450 stored
mill ops (235 parts) are FAILED by cam_cli fileop - the engine cannot regenerate them, so nci_write never sees them. Not posting gaps;
the engine each needs is the first column (no engine was ported here). Op ids in brackets.

| engine | op type / reason | ops | parts (op ids) |
|---|---|---|---|
| cam2d (2D: contour / pocket / dynamic) | a view on one of the part's planes | 2 | 2017_2017_Handbook_Volume_3_Files_MULTIAXIS_ROUGHING_FALSE_F (6); 2018_2018_Handbook_Volume_3_Files_MULTIAXIS_ROUGHING_FALSE_F (6) |
| cam2d (2D: contour / pocket / dynamic) | pocket Remachining, Machine complete fin | 2 | 2018_2018_ATP_Tutorial_Files_3D_Door_Machined (2); 2018_2018_ATP_KCD_Tutorial_Files_KCD__Door (8) |
| cam2d (2D: contour / pocket / dynamic) | needs closed chains | 2 | 2018_2018_Mill_Essentials_Professional_Courseware_Files_Mach (1,2) |
| cam2d (2D: contour / pocket / dynamic) | a 3D chain in another tool plane with in | 2 | X9_X9_Handbook_Volume_3_Files_TOOL_AXIS_CONTROL_-RELITIVE_TO (5,6) |
| cam2d (2D: contour / pocket / dynamic) | pocket finish lead ramp / helix heights | 1 | 2018_2018_ATP_KCD_Tutorial_Files_KCD__Door (1) |
| cam2d (2D: contour / pocket / dynamic) | operation 3 | 1 | 2018_2018_Mill_Essentials_Professional_Courseware_Files_Mach (3) |
| cam2d (2D: contour / pocket / dynamic) | Dynamic Contour on open chains | 1 | 2018_2018_Mill_Essentials_Professional_Courseware_Files_Mach (4) |
| cam2d (2D: contour / pocket / dynamic) | this operation type does not take spline | 1 | X9_X9_Handbook_Volume_3_Files_CONVERT_TO_5_AXIS (10) |
| multiaxis (mcmultiaxis / mx_*) | 5-Axis Multi Surface | 218 | 2017_2017_Handbook_Volume_3_Files_ALONG_CURVE (3); 2017_2017_Handbook_Volume_3_Files_AREA_TYPE (1,2,3,7); 2017_2017_Handbook_Volume_3_Files_COLLISION_CONTROL_SET_TO_T (1,2); 2017_2017_Handbook_Volume_3_Files_CUSTOM_APPLICATION_PORT_EX (1,4,5,7); 2017_2017_Handbook_Volume_3_Files_CUT_TOLERANCE (1,2,3); 2017_2017_Handbook_Volume_3_Files_GAP_SETTINGS (1,2,3,4,5,6,7); 2017_2017_Handbook_Volume_3_Files_MORPH_BETWEEN_2_CURVES_AND (1,2); 2017_2017_Handbook_Volume_3_Files_MORPH_BETWEEN_2_SURFACE_GE (1,2); 2017_2017_Handbook_Volume_3_Files_MULTIAXIS_ROUGHING_FALSE_F (1,2,4,5); 2017_2017_Handbook_Volume_3_Files_PARALLEL_TO_ANGLE (1,2,3); 2017_2017_Handbook_Volume_3_Files_PARALLEL_TO_CURVE_AND_MORP (1,2); 2017_2017_Handbook_Volume_3_Files_PARALLEL_TO_SURFACE (10); 2017_2017_Handbook_Volume_3_Files_PROJECT_CURVES (4); 2017_2017_Handbook_Volume_3_Files_SIDE_TILT_DEFINITIONS (1,4); 2017_2017_Handbook_Volume_3_Files_SWARF_4-AXIS (1); 2017_2017_Handbook_Volume_3_Files_TILTING_STRATEGIES (1,2,3,4,5,6,7); 2017_2017_Handbook_Volume_3_Files_TRIANGULAR_MESH_TOOLPATHS (1,2,3,4,5); 2018_2018_Handbook_Volume_3_Files_ALONG_CURVE (1); 2018_2018_Handbook_Volume_3_Files_AREA_TYPE (1,2,3,4); 2018_2018_Handbook_Volume_3_Files_COLLISION_CONTROL_SET_TO_T (1,4); 2018_2018_Handbook_Volume_3_Files_CUSTOM_APPLICATION_BLADE_E (1,4,5,7); 2018_2018_Handbook_Volume_3_Files_CUSTOM_APPLICATION_PORT_EX (1); 2018_2018_Handbook_Volume_3_Files_CUT_TOLERANCE (1,2,3); 2018_2018_Handbook_Volume_3_Files_GAP_SETTINGS (1,2,3,4,5,6,7); 2018_2018_Handbook_Volume_3_Files_MORPH_BETWEEN_2_CURVES_AND (1,2); 2018_2018_Handbook_Volume_3_Files_MORPH_BETWEEN_2_SURFACE_GE (1,2); 2018_2018_Handbook_Volume_3_Files_MULTIAXIS_ROUGHING_FALSE_F (1,2,4,5); 2018_2018_Handbook_Volume_3_Files_PARALLEL_TO_ANGLE (1,2,3); 2018_2018_Handbook_Volume_3_Files_PARALLEL_TO_CURVE_AND_MORP (1,2); 2018_2018_Handbook_Volume_3_Files_PARALLEL_TO_SURFACE (1); 2018_2018_Handbook_Volume_3_Files_PROJECT_CURVES (1); 2018_2018_Handbook_Volume_3_Files_SIDE_TILT_DEFINITIONS (1,2); 2018_2018_Handbook_Volume_3_Files_SWARF_4-AXIS (1); 2018_2018_Handbook_Volume_3_Files_TILTING_STRATEGIES (1,3,4,5,6,7,8); 2018_2018_Handbook_Volume_3_Files_TRIANGULAR_MESH_TOOLPATHS2 (1,2,3,4,5); 2018_2018_Handbook_Volume_3_Files_TRIANGULAR_MESH_TOOLPATHS (1,2,3,4,5); 2018_2018_Multiaxis_Professional_Courseware_Files_Propeller (1,3); X9_X9_Handbook_Volume_3_Files_ANGLE_RANGE (2); X9_X9_Handbook_Volume_3_Files_AREA_TYPE (1,2,3,7); X9_X9_Handbook_Volume_3_Files_CAMSHAFT (14,16); X9_X9_Handbook_Volume_3_Files_COLLISION_CONTROL_SET_TO_TILTI (1,2); X9_X9_Handbook_Volume_3_Files_CONVERT_TO_5_AXIS (11); X9_X9_Handbook_Volume_3_Files_CUTS_ALONG_CURVE (3); X9_X9_Handbook_Volume_3_Files_CUT_TOLERANCE (1,2,3); X9_X9_Handbook_Volume_3_Files_FROM_START_TO_END (2,3); X9_X9_Handbook_Volume_3_Files_GAP_SETTINGS (1,2,3,4,5,6); X9_X9_Handbook_Volume_3_Files_GRADUAL_ANGLE_CHANGE (1,2); X9_X9_Handbook_Volume_3_Files_IMPELLER (1,2,3,5,6,7); X9_X9_Handbook_Volume_3_Files_LIMITS (2,5); X9_X9_Handbook_Volume_3_Files_MACHINE_BY_LANES_REGIONS (1,2); X9_X9_Handbook_Volume_3_Files_MAXIMUM_ANGLE_STEP (2,3); X9_X9_Handbook_Volume_3_Files_MESH_TOOLPATHS (1,2,3,4,5); X9_X9_Handbook_Volume_3_Files_MOPH_BETWEEN_2_CURVE_PATTERN (1,2); X9_X9_Handbook_Volume_3_Files_MORPH_BETWEEN_2_SURFACE_GEOMET (1,2); X9_X9_Handbook_Volume_3_Files_MORPH_BETWEEN_2_SURFACE_PENCIL (2,3); X9_X9_Handbook_Volume_3_Files_MORPH_BETWEEN_TWO_SURFACES (1); X9_X9_Handbook_Volume_3_Files_MOVE_TOOL_AWAY (1,2,3); X9_X9_Handbook_Volume_3_Files_PARALLE_CUTS (1,2,3); X9_X9_Handbook_Volume_3_Files_PARALLEL_CUTS (1,2,3); X9_X9_Handbook_Volume_3_Files_PARALLEL_TO_SURFACE (10); X9_X9_Handbook_Volume_3_Files_PORT_WITH_CURVE (1,2); X9_X9_Handbook_Volume_3_Files_PROJECT_CURVES (4); X9_X9_Handbook_Volume_3_Files_PROJECT_CURVES_TOOLPATH (3); X9_X9_Handbook_Volume_3_Files_RUN_TOOL (2,3,4,5,6,8); X9_X9_Handbook_Volume_3_Files_SIDE_TILT_DEFINITIONS (1,4); X9_X9_Handbook_Volume_3_Files_SWARF_4-AXIS (1); X9_X9_Handbook_Volume_3_Files_TILTED_FROM_CURVE (1); X9_X9_Handbook_Volume_3_Files_TILTED_THROUGH_CURVE (1,2); X9_X9_Handbook_Volume_3_Files_TILTED_THROUGH_LINES (1,2); X9_X9_Handbook_Volume_3_Files_TILTING_STRATEGIES (1,2,3,4,5,6,7); X9_X9_Handbook_Volume_3_Files_TILTING_STRATEGIES_POINT (1,2); X9_X9_Handbook_Volume_3_Files_TOOL_BOX_BLADE_ROOT_MACHINING (2); X9_X9_Handbook_Volume_3_Files_TOOL_BOX_CAVITY_TILT_CURVE (1,2); X9_X9_Handbook_Volume_3_Files_TOOL_BOX_ELECTRODE (1); X9_X9_Handbook_Volume_3_Files_TOOL_BOX_IMPELLER_BLADE (1,2); X9_X9_Handbook_Volume_3_Files_TOOL_BOX_IMPELLER_FLOOR (1,2,3,4); X9_X9_Handbook_Volume_3_Files_TOOL_BOX_PORT_EXPERT (4); X9_X9_Handbook_Volume_3_Files_TOOL_BOX_PROJECTION (5); X9_X9_Handbook_Volume_3_Files_TOOL_BOX_SWARF_MILLING (2,3); X9_X9_Handbook_Volume_3_Files_TRIM_EXTEND_OPTIONS (1); X9_X9_Handbook_Volume_3_Files_TURBINE_BLADE (2,4,6,7); X9_X9_Handbook_Volume_3_Files_TUTORIAL_5_COLLISION_CONTROL_S (2,4,5,6) |
| multiaxis (mcmultiaxis / mx_*) | Multiaxis Curve | 58 | 2017_2017_Handbook_Volume_3_Files_5X_TEST_PIVOT_LOCATION (2); 2017_2017_Handbook_Volume_3_Files_CURVE_5_AXIS_CURVE_TYPE_3D (1,3,5); 2017_2017_Handbook_Volume_3_Files_CURVE_5_AXIS_SPLIT_TRIMMED (2); 2017_2017_Handbook_Volume_3_Files_CURVE_5_AXIS_SURFACE_EDGE_ (1); 2017_2017_Handbook_Volume_3_Files_CURVE_5_AXIS_TOOL_AXIS_CON (1); 2017_2017_Handbook_Volume_3_Files_CURVE_5_AXIS_TOOL_AXIS_CON (1); 2017_2017_Handbook_Volume_3_Files_CURVE_5_AXIS_TOOL_AXIS_CON (1); 2017_2017_Handbook_Volume_3_Files_CURVE_5_AXIS_TOOL_AXIS_CON (1); 2017_2017_Handbook_Volume_3_Files_CURVE_5_AXIS_TOOL_AXIS_CON (1); 2017_2017_Handbook_Volume_3_Files_CURVE_TYPE_SURFACE_EDGE_AL (1,3); 2017_2017_Handbook_Volume_3_Files_CURVE_TYPE_SURFACE_EDGE_ON (1); 2017_2017_Handbook_Volume_3_Files_OUTPUT_FORMAT (1,3,5); 2018_2018_Handbook_Volume_3_Files_CURVE_5_AXIS_CURVE_TYPE_3D (1,3,5); 2018_2018_Handbook_Volume_3_Files_CURVE_5_AXIS_SPLIT_TRIMMED (2); 2018_2018_Handbook_Volume_3_Files_CURVE_5_AXIS_SURFACE_EDGE_ (1); 2018_2018_Handbook_Volume_3_Files_CURVE_5_AXIS_TOOL_AXIS_CON (1); 2018_2018_Handbook_Volume_3_Files_CURVE_5_AXIS_TOOL_AXIS_CON (1); 2018_2018_Handbook_Volume_3_Files_CURVE_5_AXIS_TOOL_AXIS_CON (1); 2018_2018_Handbook_Volume_3_Files_CURVE_5_AXIS_TOOL_AXIS_CON (1); 2018_2018_Handbook_Volume_3_Files_CURVE_5_AXIS_TOOL_AXIS_CON (1); 2018_2018_Handbook_Volume_3_Files_CURVE_5_AXIS_TOOL_AXIS_CON (1); 2018_2018_Handbook_Volume_3_Files_CURVE_TYPE_SURFACE_EDGE_AL (1,3); 2018_2018_Handbook_Volume_3_Files_CURVE_TYPE_SURFACE_EDGE_ON (1); 2018_2018_Handbook_Volume_3_Files_OUTPUT_FORMAT (1,3,5); X9_X9_Handbook_Volume_3_Files_5X_TEST_PIVOT_LOCATION (2); X9_X9_Handbook_Volume_3_Files_CURVE_5_AXIS_CURVE_TYPE_3D_CUR (1,3,5); X9_X9_Handbook_Volume_3_Files_CURVE_5_AXIS_TOOL_AXIS_CONTROL (1); X9_X9_Handbook_Volume_3_Files_CURVE_5_AXIS_TOOL_AXIS_CONTROL (1); X9_X9_Handbook_Volume_3_Files_CURVE_5_AXIS_TOOL_AXIS_CONTROL (1); X9_X9_Handbook_Volume_3_Files_CURVE_5_AXIS_TOOL_AXIS_CONTROL (1); X9_X9_Handbook_Volume_3_Files_CURVE_5_AXIS_TOOL_AXIS_CONTROL (1); X9_X9_Handbook_Volume_3_Files_CURVE5AX_SPLIT_TRIMMED_SURFACE (2); X9_X9_Handbook_Volume_3_Files_CURVE_5AX_SURFACE_EDGE_ONE_MUL (1); X9_X9_Handbook_Volume_3_Files_CURVE5AX_TOOL_AXIS_CONTROL_SUR (1); X9_X9_Handbook_Volume_3_Files_CURVE_TYPE_SURFACE_EDGE_ALL (1,3); X9_X9_Handbook_Volume_3_Files_CURVE_TYPE_SURFACE_EDGE_ONE (1); X9_X9_Handbook_Volume_3_Files_ENTRY_EXIT (1); X9_X9_Handbook_Volume_3_Files_FILTER (1,3); X9_X9_Handbook_Volume_3_Files_LASER_TRIM_CUT (4); X9_X9_Handbook_Volume_3_Files_OUTPUT_FORMAT (1,3,5); X9_X9_Handbook_Volume_3_Files_TOOL_AXIS_CONTROL_-RELITIVE_TO (1,10) |
| multiaxis (mcmultiaxis / mx_*) | Flow 5 Axis | 36 | 2017_2017_Handbook_Volume_3_Files_AIRFOIL_FLOW_5_AXIS (1); 2017_2017_Handbook_Volume_3_Files_FLOW_TOOL_AXIS_CONTROL_BOU (3,5); 2017_2017_Handbook_Volume_3_Files_FLOW_TOOL_AXIS_CONTROL_CHA (1,3,5,7); 2017_2017_Handbook_Volume_3_Files_FLOW_TOOL_AXIS_CONTROL_LIN (1); 2017_2017_Handbook_Volume_3_Files_FLOW_TOOL_AXIS_CONTROL_SUR (1); 2017_2017_Handbook_Volume_3_Files_Z_AXIS_LIMITS (1); 2018_2018_Handbook_Volume_3_Files_AIRFOIL_FLOW_5_AXIS (1); 2018_2018_Handbook_Volume_3_Files_FLOW_TOOL_AXIS_CONTROL_BOU (3,5); 2018_2018_Handbook_Volume_3_Files_FLOW_TOOL_AXIS_CONTROL_CHA (1,3,5,7); 2018_2018_Handbook_Volume_3_Files_FLOW_TOOL_AXIS_CONTROL_LIN (1); 2018_2018_Handbook_Volume_3_Files_FLOW_TOOL_AXIS_CONTROL_SUR (1); 2018_2018_Handbook_Volume_3_Files_Z_AXIS_LIMITS (1); X9_X9_Handbook_Volume_3_Files_AIRFOIL_FLOW_5_AXIS (1); X9_X9_Handbook_Volume_3_Files_CUT_PATTERN_SURFACE (4); X9_X9_Handbook_Volume_3_Files_FLOW_TOOL_AXIS_CONTROL_BOUNDAR (3,5); X9_X9_Handbook_Volume_3_Files_FLOW_TOOL_AXIS_CONTROL_CHAIN (1,3,5,7); X9_X9_Handbook_Volume_3_Files_FLOW_TOOL_AXIS_CONTROL_LINES (1); X9_X9_Handbook_Volume_3_Files_FLOW_TOOL_AXIS_CONTROL_SURFACE (1); X9_X9_Handbook_Volume_3_Files_FLOW_TOOL_AXIS_CONTROL_TO_AND_ (1,2,4,6); X9_X9_Handbook_Volume_3_Files_TOOL_AXIS_CONTROL_SURFACE (1); X9_X9_Handbook_Volume_3_Files_Z_AXIS_LIMITS (1) |
| multiaxis (mcmultiaxis / mx_*) | Drill 5 Axis | 30 | 2017_2017_Handbook_Volume_3_Files_DRILL_ENTITY_TYPE_POINTS_L (1,3); 2017_2017_Handbook_Volume_3_Files_DRILL_OUTPUT_FORMAT (1,3,5); 2017_2017_Handbook_Volume_3_Files_DRILL_TIP_CONTROL_ORIGINAL (1); 2017_2017_Handbook_Volume_3_Files_DRILL_TIP_CONTROL_PROJECTE (1); 2017_2017_Handbook_Volume_3_Files_DRILL_TOOL_AXIS_CONTROL_PL (3,5,6); 2018_2018_Handbook_Volume_3_Files_DRILL_ENTITY_TYPE_POINTS_L (1,3); 2018_2018_Handbook_Volume_3_Files_DRILL_OUTPUT_FORMAT (1,3,5); 2018_2018_Handbook_Volume_3_Files_DRILL_TIP_CONTROL_ORIGINAL (1); 2018_2018_Handbook_Volume_3_Files_DRILL_TIP_CONTROL_PROJECTE (1); 2018_2018_Handbook_Volume_3_Files_DRILL_TOOL_AXIS_CONTROL_PL (3,5,6); X9_X9_Handbook_Volume_3_Files_DRILL_ENTITY_TYPE_POINTS_LINES (1,3); X9_X9_Handbook_Volume_3_Files_DRILL_OUTPUT_FORMAT (1,3,5); X9_X9_Handbook_Volume_3_Files_DRILL_TIP_CONTROL_ORIGINAL_POI (1); X9_X9_Handbook_Volume_3_Files_DRILL_TIP_CONTROL_PROJECTED_PO (1); X9_X9_Handbook_Volume_3_Files_DRILL_TOOL_AXIS_CONTROL_PLANE (3,5,6) |
| multiaxis (mcmultiaxis / mx_*) | Multisurface 5 axis | 13 | 2017_2017_Handbook_Volume_3_Files_CUT_PATTERN_BOX (1); 2017_2017_Handbook_Volume_3_Files_CUT_PATTERN_CYLNDER (1); 2017_2017_Handbook_Volume_3_Files_CUT_PATTERN_SPHERE (1); 2018_2018_Handbook_Volume_3_Files_CUT_PATTERN_BOX (1); 2018_2018_Handbook_Volume_3_Files_CUT_PATTERN_CYLNDER (1); 2018_2018_Handbook_Volume_3_Files_CUT_PATTERN_SPHERE (1); X9_X9_Handbook_Volume_3_Files_CUT_PATTERN_BOX (1); X9_X9_Handbook_Volume_3_Files_CUT_PATTERN_CYLNDER (1); X9_X9_Handbook_Volume_3_Files_CUT_PATTERN_SPHERE (1); X9_X9_Handbook_Volume_3_Files_CUT_PATTERN_SURFACE (1,3); X9_X9_Handbook_Volume_3_Files_MSURF_CUT_PATTERN_SURFACE (1); X9_X9_Multiaxis_Essentials_METRIC_TUTORIAL_10 (1) |
| multiaxis (mcmultiaxis / mx_*) | Swarf 5 Axis | 12 | 2017_2017_Handbook_Volume_3_Files_SWARF_5_AXIS_WALLS_CHAINS (1); 2017_2017_Handbook_Volume_3_Files_SWARF_OUTPUT_FORMAT_4_AXIS (1); 2017_2017_Handbook_Volume_3_Files_SWARF_OUTPUT_FORMAT_5_AXIS (1); 2017_2017_Handbook_Volume_3_Files_SWARF_TIP_CONTROL_LOWER_RA (1); 2018_2018_Handbook_Volume_3_Files_SWARF_5_AXIS_WALLS_CHAINS (1); 2018_2018_Handbook_Volume_3_Files_SWARF_OUTPUT_FORMAT_4_AXIS (1); 2018_2018_Handbook_Volume_3_Files_SWARF_OUTPUT_FORMAT_5_AXIS (1); 2018_2018_Handbook_Volume_3_Files_SWARF_TIP_CONTROL_LOWER_RA (1); X9_X9_Handbook_Volume_3_Files_SWARF_5_AXIS_WALLS_CHAINS (1); X9_X9_Handbook_Volume_3_Files_SWARF_OUTPUT_FORMAT_4_AXIS_HOR (1); X9_X9_Handbook_Volume_3_Files_SWARF_OUTPUT_FORMAT_5AXIS (1); X9_X9_Handbook_Volume_3_Files_SWARF_TIP_CONTROL_LOWER_RAIL (1) |
| multiaxis (mcmultiaxis / mx_*) | Port 5 Axis | 9 | 2017_2017_Handbook_Volume_3_Files_PORT_ADD_EXIT_BLEND (1); 2017_2017_Handbook_Volume_3_Files_PORT_MACHINING (1); 2017_2017_Handbook_Volume_3_Files_PORT_TOOL_AXIS_CONTROL_CHA (1); 2018_2018_Handbook_Volume_3_Files_PORT_ADD_EXIT_BLEND (1); 2018_2018_Handbook_Volume_3_Files_PORT_MACHINING (1); 2018_2018_Handbook_Volume_3_Files_PORT_TOOL_AXIS_CONTROL_CHA (1); X9_X9_Handbook_Volume_3_Files_PORT_ADD_EXIT_BLEND (1); X9_X9_Handbook_Volume_3_Files_PORT_MACHINING (1); X9_X9_Handbook_Volume_3_Files_PORT_TOOL_AXIS_CONTROL_CHAIN_G (1) |
| multiaxis (mcmultiaxis / mx_*) | Circle 5 Axis | 3 | 2017_2017_Handbook_Volume_3_Files_DRILL_TOOL_AXIS_CONTROL_PL (7); 2018_2018_Handbook_Volume_3_Files_DRILL_TOOL_AXIS_CONTROL_PL (7); X9_X9_Handbook_Volume_3_Files_DRILL_TOOL_AXIS_CONTROL_PLANE (7) |
| multiaxis (mcmultiaxis / mx_*) | Merged NCI | 2 | 2017_2017_Handbook_Volume_3_Files_ROTARY_4_AXIS_AXIAL_CUT (2); X9_X9_Handbook_Volume_3_Files_ROTARY_4_AXIS_AXIAL_CUT (2) |
| multiaxis 4-axis rotary (mcmsurf rotary, mx_rotary4) | Rotary 4-Axis | 19 | 2017_2017_Handbook_Volume_3_Files_ROTARY_4_AXIS_AXIAL_CUT (1); 2017_2017_Handbook_Volume_3_Files_ROTARY_4_AXIS_DAMPENING_LE (5,7,9); 2017_2017_Handbook_Volume_3_Files_ROTARY_4_AXIS_NORMAL_TO_SU (1); 2017_2017_Handbook_Volume_3_Files_ROTARY_4_AXIS_THROUGH_A_PO (1); 2018_2018_Handbook_Volume_3_Files_ROTARY_4_AXIS_AXIAL_CUT (1); 2018_2018_Handbook_Volume_3_Files_ROTARY_4_AXIS_DAMPENING_LE (5,7,9); 2018_2018_Handbook_Volume_3_Files_ROTARY_4_AXIS_NORMAL_TO_SU (1); 2018_2018_Handbook_Volume_3_Files_ROTARY_4_AXIS_THROUGH_A_PO (1); X9_X9_Handbook_Volume_3_Files_ROTARY_4_AXIS_AXIAL_CUT (1); X9_X9_Handbook_Volume_3_Files_ROTARY_4_AXIS_AXIAL_DAMPENING_ (5,7,9); X9_X9_Handbook_Volume_3_Files_ROTARY_4_AXIS_NORMAL_TO_SURFAC (1); X9_X9_Handbook_Volume_3_Files_ROTARY_4_AXIS_THROUGH_A_POINT (1); X9_X9_Handbook_Volume_3_Files_ROTARY_4_AXS_THROUGH_A_POINT (1) |
| router block drill (bnci_multi_drill regen) | Router Block Drill | 1 | mastercam-samples_router_8 (1) |
| solids (Parasolid schema) | solid 1 | 3 | 2018_2018_Handbook_Volume_2_Files_MCX_Files_HORIZONTAL (4); 2018_2018_Handbook_Volume_2_Files_MCX_Files_RASTER (2,4) |
| surface / 3D (cam3d_*, mcmsurf, HST 3D) | Area Roughing | 10 | 2017_2017_Handbook_Volume_2_Files_MCX_Files_WATERLINE (2); 2017_2017_Multiaxis_Advanced_TUTORIAL_2_SWARF (1); 2017_2017_Multiaxis_Advanced_METRIC_TUTORIAL_2_SWARF_METRIC. (1); 2018_2018_Handbook_Volume_2_Files_MCX_Files_WATERLINE (2); 2018_2018_Multiaxis_Advanced_TUTORIAL_2_SWARF (1); 2018_2018_Multiaxis_Professional_Courseware_Files_MOLD_BOTTL (1); X9_X9_Handbook_Volume_2_Files_MCX_Files_WATERLINE (2); X9_X9_Multiaxis_Advanced_TUTORIAL_2_SWARF (1); X9_X9_Multiaxis_Advanced_METRIC_TUTORIAL_2_SWARF_METRIC (1); X9_X9_Multiaxis_Professional_Courseware_Files_MOLD_BOTTLE (1) |
| surface / 3D (cam3d_*, mcmsurf, HST 3D) | Surface Rough Pocket | 6 | 2017_2017_Handbook_Volume_2_Files_MCX_Files_RESTMATERIAL (10,14); 2018_2018_Handbook_Volume_2_Files_MCX_Files_RESTMATERIAL (10,14); X9_X9_Handbook_Volume_2_Files_MCX_Files_RESTMILL (10,14) |
| surface / 3D (cam3d_*, mcmsurf, HST 3D) | Surface High Speed | 6 | 2017_2017_Multiaxis_Essentials_METRIC_TUTORIAL_7 (6); 2017_2017_Multiaxis_Essentials_TUTORIAL_7 (6); 2018_2018_Multiaxis_Essentials_METRIC_TUTORIAL_7 (6); 2018_2018_Multiaxis_Essentials_TUTORIAL_7 (6); X9_X9_Multiaxis_Essentials_METRIC_TUTORIAL_7 (6); X9_X9_Multiaxis_Essentials_TUTORIAL_7 (6) |
| surface / 3D (cam3d_*, mcmsurf, HST 3D) | Scallop | 5 | 2017_2017_Multiaxis_Advanced_TUTORIAL_2_SWARF (5); 2018_2018_Multiaxis_Advanced_TUTORIAL_2_SWARF (5); 2018_2018_Multiaxis_Professional_Courseware_Files_MOLD_BOTTL (6); X9_X9_Multiaxis_Advanced_TUTORIAL_2_SWARF (5); X9_X9_Multiaxis_Professional_Courseware_Files_MOLD_BOTTLE (6) |
| surface / 3D (cam3d_*, mcmsurf, HST 3D) | Surface Finish Constant Scallop | 3 | 2017_2017_Multiaxis_Professional_Courseware_Files_CURVE_5_AX (2); 2018_2018_Multiaxis_Professional_Courseware_Files_CURVE_5_AX (2); X9_X9_Multiaxis_Professional_Courseware_Files_CURVE_5_AXIS_R (2) |
| surface / 3D (cam3d_*, mcmsurf, HST 3D) | Pencil | 2 | 2017_2017_Handbook_Volume_2_Files_MCX_Files_PENCILSEAMS (1); 2018_2018_Handbook_Volume_2_Files_MCX_Files_PENCILSEAMS (1) |
| surface / 3D (cam3d_*, mcmsurf, HST 3D) | Surface Finish Pencil | 1 | X9_X9_Handbook_Volume_2_Files_MCX_Files_PENCILSEAMS (1) |
| surface / 3D (cam3d_*, mcmsurf, HST 3D) | Surface Rough Pocket here needs the Top  | 1 | X9_X9_Handbook_Volume_3_Files_TOOL_AXIS_CONTROL_-RELITIVE_TO (7) |
