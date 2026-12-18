# Lathe posting (LATHE-POST-1, branch lathe-post, 2026-12-17)

User decision LATHE-POST-1: lathe and Mill-Turn operations are posted as Mastercam 2017 posts them. Chain as for mill
(formats/mp_engine.md): the stored binary NCI -> viewer/mp/nci_ascii.c (mccore bnci_to_nci / bnci_to_string) -> the ASCII
NCI -> our MP engine (viewer/mp/mp_*.c, mcpost.dll) with the machine group's .pst. The app (cui_ops.c post_ops_mp) takes
lathe machines (CCNCMachine::Type 2) with product 2 (posttype 2: the lathe tables of mcpost's readers).
The user has no lathe: the output follows Mastercam's lathe post as it is.

## 1. Post files (step 1)

| part | post / machine / control it names | on disk |
|---|---|---|
| tien.mcam (2018) + codetien.NC | %MCAMDIR%lathe\Posts\MPLFAN.PST, Lathe Default mm.mcam-lmd, DEFAULT.mcam-control | the 2017 ones in paths.conf `shared`: lathe/Posts/MPLFAN.pst (V19.00), CNC_MACHINES/LATHE DEFAULT MM.MCAM-LMD, default.MCAM-CONTROL. The 2018 MPLFAN that wrote codetien.NC is NOT on disk (`shared Mcam2018` holds a .lnk only) |
| lathe.mcam_8, millturn.mcam_8 | %MCAMDIR%Lathe\Posts\NONE.pst | NONE.pst MISSING (lathe/Posts has Generic Fanuc 2X Lathe, Generic Fanuc 4X MT_Lathe, Generic Haas ST 4X MT_Lathe, Generic Haas TL 2X Lathe, MPLFAN, LATHE.SET, LATHE2.SET); the checks use MPLFAN.pst |
| TUTORIAL #1 TURNING (.mcam, .mcx-9) | NONE.pst; machine Mill Turn\machines\Mazak Integrex 100-IV ST\... | NONE.pst and the Mill Turn/machines folder (empty) MISSING |

## 2. NCI (nci_ascii.c)

Lathe records ported from mccore bnci_to_string (formatter per record, each cited in the code): tool records 20100-20111
(FUN_1808cbf20 / cbd80 / cbe60 / cba00 / cb350 / ccc30 / cb270 / cb730 / cb6a0 / cb840), stock / misc 900-905, thread
200 / 201, lathe tool change 1000-1002 (FUN_1808cd410, call 18008a669), 1018 / 1019 (FUN_1808ccaf0 / FUN_1808cca70; for a
lathe section written when record short +0x2a == 0 (FUN_180085a80); a canned op 0xc9 / 0xca otherwise needs the product
bits 0x120 of GetProdEnableBits: NOT DECODED, refused), and the lathe home position of the 1003 record
(LATHETOOLCLASS home: op +0x868 mode 1 the op's point, mode 2 GetHomePos NOT PORTED (refused), else the machine's tool change
position, mapped to the lathe plane; decomp/mclathe_all.c l.131957-132030, decomp/mdef_toolchgpos.c).
viewer/nci_write.c still refuses lathe ops made or edited here (no lathe NCI writer: the app posts stored lathe toolpaths).

## 3. MP engine

- rd1000 lathe (mcpost @18010a1f0): the 17 fields (sscanf_s at 18010a4b8-18010a57e; the 15 table slots of 0x18029c7c0 bind
  progno t tloffno maxss orient ss fr coolant xr yr zr xh yh zh spdir, formats/mp/nci_slot_binds.tsv), then GetSpeed's lathe
  branch (css_actv$).
- CPostArc::LegacyCircularProcess @180034b80, lathe: statement 0 gets one more decimal and round 5 in each unit whose round
  is 0 while the arc's points are rounded (was 19.952 for Mastercam's 19.953).
- Lathe canned cycles (step 2, 2026-12-17; G71 / G72 / G73 / G74-G75 through the post's prcc_* / pfcc_* postblocks):
  - contour flag 60000 (MakeContourFlags @180100c60, rpd_typ 6) -> LatheCannedContourFlag60000 @1800a9fd0: rcc_flg$ + 1 while
    the sub mode (+0x1210, OverrideInitializeFromPprep from sub_level$) is not -1; rcc_flg$ 6 calls prcc_jump_move$;
  - after ScanForNextMove (not wire): LatheCannedIncrementFirst60000 @1800aa050 (rcc_flg$ 1 -> 2; sub mode != 0 -> NC lines
    suppressed, SetOutputNcSubs(1));
  - ReadNciProcessInhibitsSkips @180107660 replaces the plain next-record read: rcc_flg$ 3 at tool_op$ 208 (groove) ->
    SetOutputNcSubs(0), prcc_call_st$, prcc_call_end$; otherwise SaveNciArray and shift forward to the 1018 (rcc_flg$ 4; none:
    RestoreNciArray), the record skipped; rcc_flg$ 4 shifts forward (window end: restore); rcc_flg$ 5 RestoreNciArray (the
    second 60000 move is read again -> rcc_flg$ 6). The NCI window is SetBufferedNciSize @180119740 (max(nci_buffer_size$, 250)).
  - c_rcc_setup$ (CommandVariableOutput, mcpost_run.c l.11570): rcc_flg$ 1 -> prcc_setup$;
  - LatheCannedOn1018 / On1019 (mp_nciloop_sub.c, phase 1).
  - sub / aux / ext / lcc files: SetDefaultSubFileNames @18011e020 (empty spathXX$ / snameXX$ / sextXX$ take spathnc$ / snamenc$ /
    .spg .sub .aux .ext .lcc); the stream of subout$ 1..4 (NewSubAuxExtLcc @18014fdc0; subprg$ .. lccprg$ 2 appends) is a
    temporary file; fclose("name") keeps its text in memory (ours: nothing is written beside the part), mergeXX$ copies it,
    an fbuf read-at-open buffer whose file (sbufnameN$, empty: spathnci$ + snamenci$ + ".txN"; OpenBufferFile @180113e10) is
    that stream's name reads its lines (ConvertTextToBinaryBuffer @1801134a0: CR / LF stripped, string records cut to the record
    size, number records sscanf'd), remove("name") drops it. MPLFAN's prcc_call_end$: fclose(sbufname3$), rbuf(three, zero) ->
    the profile lines, G71 P.. Q.. from them, remove(sbufname3$).
  - fprm inside pparameter$ / pmachineinfo$ / pwrttparam$ uses the standard method (GetStandardFprmMethod, set around those calls):
    CPostMath::TableParameter @1800c1960 (the table row whose code is prmcode$ takes sparameter$: MPLFAN's depthcc / clearcc /
    xstckcc / zstckcc ...). Before, the 1-argument form fell to the source path and wrote -99999.
- Threads (step 3, 2026-12-17; mp_nciloop_thd.c): rd200 @18010e920 (nstarts$ sign -> nstartdir$), rd201 @18010ea60 (add_thdzclr$
  shift, negative lead = threads per unit, thdtype$ >= 10 = face thread, GetFeed(-|lead|) -> per-rev feed), ReadLoop case 200 /
  201: pthread0$, CPostThread::ProcessThread (InitThreadPrm, pthdface$ / pthdint$ / pthdext$, ResetThreadPrm with
  SetEqualAreaData / SetEqualDepthData, LonghandThread -> pthrg32_1..4$ (thdtype$ 0 / 3) or pthrg92_1..4$ (1 / 2) + pg32$ per
  pass, spring passes, pg32e$; thdtype$ 1: pthrg76_1$ then pg76$), ZeroAfterOutput, pthd_end$ (or the delayed tool change end);
  wrtt reads 200 / 201 and takes x1 / x2 / x3, z1 / z2 into x_max$ / x_min$. The CPostThread object lives for the run.
- Refused (mp_rt_refuse: no program, mp_cli exit 3, the app's "Not posted" message):
  - a mill / C-axis op in a lathe program (GetPosttypeToolOp @180126d10 classes the op; the per-op posttype switch of its
    callers is NOT DECODED).
- One NCI with several NC names (mp_cli, a part whose ops name more than one NC file): written as one stream (nci_ascii's "NOT
  DECODED: op N switches to NC file"); the tool-table pre-read (wrtt) ends at the first 1003, so the later programs' null tool
  changes are posted as full tool changes - mp.dll does the same on that NCI. The app posts one program per NC name (Q24) and
  is not affected.

## 4. Checks (tools/tests/lathe_post_test.sh, suite lathe_post_test)

- Same NCI, both engines (ours vs mp.dll through tools/peloader --mcpost, 2017 MPLFAN, no machine / control definition in the
  oracle): tien whole (canned rough / profile ops 1-6, thread, 6 OD finish, groove, cutoff; 1036 lines), tien's thread alone
  (21 lines), tien ops 8-14 + 16 (103 lines) and lathe.mcam_8 (2 rough ops, 214 lines) equal but for header lines 1-8 (program
  name, date, file names).
- millturn.mcam_8 with --metric 0 (an inch part): equal up to op 11 (the first C-axis op, type 56); from there mp.dll switches to
  the mill tables (M23 / C0. / G81 / M51-M55): ours refuses.
- codetien.NC (2018, the user's) vs ours: the finish ops posted from the part (mp_cli): every move equals; tien posted whole from
  the app (five programs, one per NC name): each tool section equals codetien.NC's line for line (canned G71 / G70 blocks with
  U.3 R.2 / U.2 W.1 from the op parameters, the G92 thread passes, groove, cutoff, M8 / M9, null tool changes) but for:
  the 2018 MPLFAN's own words (G18 lines, G28 U0. V0. W0.; that post is not on disk, changed by its owner: no header comments,
  no N numbers) and op 1's cycle: codetien G72 W.3 R.2, ours G71 U.3 R.2 - the op is stored as type 202 (turn rough) and the 2017
  MPLFAN's pcut_cctyp gives gcodecc 2 (G72) only for tool_op$ 204 / 205; mp.dll on the same NCI writes G71 as ours.
  codetien.NC holds all ops in one program and lacks op 15 (groove at Z-47): the part's NC names were changed after it.
