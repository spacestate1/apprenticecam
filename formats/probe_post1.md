# Probe ops, stage-1 post (probe.md 4 step 5, 8 phase 4) - decode + port (2026-12-02, branch probe-post1)

Status: decoded from the dumps below; ported TEST-ONLY (`mp_cli --probe-stage1`, MpNciEnv.probe_stage1). The output is **UNVERIFIED**:
no Mastercam stage-1 NC of the sample parts exists yet (formats/windows_checklist.md 15 waits on the user; branch probe-wine had no
outputs on 2026-12-02). Enabling it on the app's posting path is question PRB-8 (user_decisions.md, PENDING).

Sources (all local, not in git):
- mcprobe: `~/mastercam-re/work/probe/dump/mcprobe_all.c` (Ghidra, mcprobe.dll); Renishaw COM slots from the type libraries
  (`~/mastercam-re/work/probe/tlbdump/`).
- mccore: `~/mastercam-re/work/mp/mccore_nciwriters.c` (bnci_to_nci @180088920 = l.1-675, FUN_180083560 bnci_convert_section from l.676).
- mcpost: `~/mastercam-re/work/mp/mcpost_all.c`.
- Post: `~/mastercam-re/files/generic_haas_4x_mill.pst`; parts `~/mastercam-re/work/probe/parts/Probing Example {1,2}_MM.MCX-9`.

No key material, OEM string or RenPP detail is involved anywhere in stage 1 (PRB-4 / PRB-5).

## 1. Who writes what (mccore -> ProbeThunk -> mcprobe)

mccore calls the probe interface through `GetProbe()` and the ProbeThunk vtable (vt @0x180cff928): +0x48 ProbeWriteHeader, +0x50
ProbeWriteFooter, +0x58 ProbeWriteOperation, +0x60 ProbeWriteOperationStart. They forward to the mcprobe exports, which call
CProbeInterface::WriteProbingHeader @18001b110, WriteProbingTrailer @18001b7c0, WriteProbeOperationData @18001ada0,
WriteNCOperationStart @18001ad00. mcprobe writes with `SysFile::Printf("%u\n", code)` + `Printf("%s\n", text)` (not bnci_to_string).

### 1.1 bnci_to_nci @180088920 (file level)
- `bVar7` (l.250-266): any op of the main list that is selected (+0x95), enabled (+0xe8 == 0) and of opcode 0x96.
- After every NC file open (both "wt" and "at"; after FUN_1800a1c00's 1050 header in "w" mode): if bVar7, ProbeWriteHeader(file, op id
  of the op that opened it) (l.326-331, call @18008907a).
- At the file end, after the 1003 record: if bVar7, ProbeWriteFooter (l.643-646, call @1800894ec).
- DAT_1813755a3: 0 at the start (l.251), set by a probe op's section (below), cleared after a non-probe op with NCI that is not
  op_is_no_nci and is enabled (l.375-378).

### 1.2 FUN_180083560 (op level) for an op of opcode 0x96
1. After WriteComponentUIDs / WriteAxisCombinations: ProbeWriteOperationStart(file, op id) (l.973).
2. The op's 999 record with type 0x97 (151) instead of 0x96, the op +0x11b8 byte and the op id (l.995-1003).
3. ProbeWriteOperation(file, op id); local_6d34 = 1; DAT_1813755a3 = 1 (l.1031-1053).
4. After the first record of the op's section is read: a 1042 record with text "" (bnci_to_string, so `1042` / empty line); if that
   first record is not 0x410: a 999 record with type 0x96 (150), +0x11b8, op id (l.1061-1078). Then the record is converted normally.
5. At the -3 record (LAB_180084f54, l.2025): a 1043 record with text "" when local_6d34 was cleared (i.e. step 4 ran).
6. 1020 (case 0x3fc, l.1933): when DAT_1813755a3 is set and the op is not 0x96: record +0x70 (the 1020 line's 12th field,
   force_tlchg) = 1 and the flag is cleared - the first 1020 after a probe op forces a tool change.

### 1.3 mcprobe writers
`probe_nci_line(file, 0x420, text)` @18001ca10: length (a short) < 0xfb -> `1056` + `(PRB_PST <text> PRB_PST)` (an empty text gives
`(PRB_PST  PRB_PST)`). Longer: characters appended one by one (index di, counter si): when di == len-1 (tested first) the chunk goes out
as `(PRB_PSTC <chunk> PRB_PST)`, else when si == 250 as `(PRB_PSTC <chunk> PRB_PSTC)`; after a flush the chunk is emptied, si = 0, then
both increment. So the first chunk has 251 characters, the next ones 250, the last one ends in ` PRB_PST)`. Strings: `"(PRB_PST "`
@0x1800378c8, `" PRB_PST)"` @0x180037890, `"(PRB_PSTC "` @0x1800378a0, `" PRB_PSTC)"` @0x1800378b8.

| Writer | Records |
|---|---|
| probe_start @18001cc90 / WriteNCOperationStart | `1042` / `" "` (DAT_180037094) |
| probe_end @18001c920 | `1043` / `" "` |
| probe_header_line @18001c990 | `999` / `152 0 0` (DAT_1800378d4 "0 0") |
| probe_trailer_line @18001cd00 | `999` / `151 0 0` |
| WriteProbingHeader @18001b110 (false when program this+0x38 is NULL) | UpdateWcs(true); 1042; 999 152; 1056 PP_START_OF_PROG_HEADER_DATA; 1056 `UnitMode=Metric` (mcproberes 208, UnitMode 1) or `UnitMode=Imperial` (207, UnitMode 2); one 1056 per line of IprgCSManager::Save(stream) (GetCoordinateSystemManager +0x3a0, Save +0x40, read back with IrenStream Seek +0x28 / ReadString +0x38); 1056 PP_END_OF_PROG_HEADER_DATA; stream cleared (+0x50); IpdbProbeDatabase::SaveToStream (+0x40; database from IprgProgram +0x250); 1056 PP_START_OF_PROBE_DB_DATA; one 1056 per line; 1056 PP_END_OF_PROBE_DB_DATA; 1056 PP_PROBING_HEADER_PLACEHOLDER; 1056 PP_START_OF_NC_OP; 1043; UpdateWcs(false) |
| WriteProbeOperationData @18001ada0 (op id) | 1056 PP_END_OF_NC_OP; 1056 PP_START_OF_PROBING_OPERATION_DATA; StartTransactionEx(2,0) +0x88, SetCurrentOperationNum(op id) +0x168, SaveOperation(stream) +0x100, EndTransaction +0x98; one 1056 per stream line; 1056 PP_END_OF_PROBING_OPERATION_DATA; 1056 PP_START_OF_NC_OP; 1043 |
| WriteProbingTrailer @18001b7c0 | 1042; 999 151; 1056 PP_END_OF_NC_OP; 1056 PP_PROBING_FOOTER_PLACEHOLDER; 1043 |

UnitMode: InitProgram @180015ac0 (l.14480-14495) sets IprgProgram::UnitMode (+0x300) from IsMetric(): 1 metric, 2 inch.
make_path's `(PRB_PST PP_END_OF_NC_OP PRB_PST)` (l.19060-19090) goes to a CString buffer (MFC120 ordinal 4846 GetBuffer), not to the
file - consistent with the stored NCI holding no 1056 records.

### 1.4 Resulting NCI order (Ex1, measured from our writer)
```
1050 header
1042 " " / 999 "152 0 0" / 1056 x N (header, DB) / 1043 " "            <- WriteProbingHeader
1042 " " / 999 "151 0 <id>" / 1056 x N (op data) / 1043 " "         <- op start, 999 0x97, WriteProbeOperationData
1042 "" / 999 "150 0 <id>" / <the op's own records> / 1043 ""       <- FUN_180083560 steps 4-5
... non-probe ops ...
1003
1042 " " / 999 "151 0 0" / 1056 PP_END_OF_NC_OP / 1056 PP_PROBING_FOOTER_PLACEHOLDER / 1043 " "
```

### 1.5 NOT DECODED / UNVERIFIED on the NCI side
- **The op text.** SaveOperation re-serialises the op (format "v26"); the part stores the save-time text ("v25", CProbeInterface::
  Serialize @180017fe0 -> SaveOpToArchive). Re-serialisation lives in PP_prgProgram: NOT DECODED. Ours writes the stored v25 text (one
  1056 per CR LF line) and warns. Question PRB-9.
- **IprgCSManager::Save lines** (the work coordinate systems): not stored in the part; NOT DECODED, left out (warning).
- **The probe database text**: the part embeds the database file saved to a temp file (Serialize, this+0x40 vtable +0x30 =
  IpdbProbeDatabase::SaveAsDatabase); whether SaveToStream gives the same text: UNVERIFIED (ours: the stored file's lines).
- **ReadString line splitting** (Renishaw's IrenStream): ours splits at CR LF / LF and writes no line after a final line end - UNVERIFIED.
- UpdateWcs(true / false) around the header: Mastercam WCS state, no NCI output.

## 2. The MP engine (mcpost.dll)

### 2.1 The probe option word (CPostRunComponents +0x1150)
- ValidatedProbeOn1042 @18011b740, called by BuildEnhancedToolTable @18013b100 case 0x412 (after FUN_180157120, tool list +0xf8 = 1):
  if GetMcamPostReturnMode() & 1 (CPostComponents +0xe4) is 0: SetMcamPostReturnMode(1) @180051520 (pst_return_mode$ =
  UnAssemblePostReturnMode(1) @1800522f0 = 1.0), UnAssembleProbeOption(x_probe_opt$), return 0 -> then CheckPreventStartOfFile(tool list
  +0xf9) @180117530 and, when 0x1150 has 0x100000 or 0x400000 and bldnxtool$ != 0, +0x1154 |= 0x10000000 (CPostRun::Run's end
  message 0x2711). Case 0x413: FUN_180157130 (+0xf8 = 0).
- UnAssembleProbeOption @18011b3f0: requires the version line's O field bit 0 (GetVersionLineMastercamOptionSupported(1) @1801efad0 on
  CPostVersion +0x38, the field GetPostFileVersionLine @1801ef870 writes as `O%llu`) and GetMastercamOptionMp() & 1 (sx_support_mc$ read
  with sscanf "%u"); otherwise +0x1154 |= 0x800 / 0x1000 / 0x204 and 0x1150 stays 0. Digits of x_probe_opt$: 10^7: 1/2/3 -> 0x4000000 /
  0x8000000 / 0xc000000; 10^6: !=0 -> 0x2000000 else 0x1000000; 10^5: 1/2/3 -> 0x200000 / 0x400000 / 0x800000 else 0x100000; 10^4: 1/2 ->
  0x40000 / 0x80000 else 0x20000; 10^3: !=0 -> 0x10000 else 0x8000; 10^2: 1/2/3 -> 0x1000 / 0x2000 / 0x4000 else 0x800; 10^1: 1..6 ->
  0x20 / 0x40 / 0x80 / 0x100 / 0x200 / 0x400 else 0x10; 10^0: 1 -> 2, 2 -> 0xa, 3 -> 4 else 1.
- Haas (`[POST_VERSION] ... O1`, sx_support_mc$ "1", x_probe_opt$ 1022) -> **0x113084A** = 0x1000000 0x100000 0x20000 0x10000 0x800
  0x40 0xA.
- PostSupportsProbe @1801187f0 = 0x1150 != 0. GetProbeActiveOutputOption @180117db0: 0x1150 == 0 -> -1; p == 0: bit 4 -> 2, bit 2 -> 1,
  else 0; p != 0: bit 0x10000 -> 2 else 0. Haas: 1 (ReadNci +0x394 at each 1042).
- Run end (CPostRun::Run @180111a50): !PostSupportsProbe -> pst_return_mode$ = 0.

Ordering in our port: mcpost builds the tool table (BuildEnhancedToolTable) before ReadNciData; ours reads first, so read_all calls
ValidatedProbeOn1042 at the first 1042 and build_tool_table finishes the case 0x412 part. Nothing before the first 1042 reads 0x1150,
so the result is the same.

### 2.2 Reading (ReadNciData @180106df0, CaptureCommentParameter @1800fcc40, MarkNciCommentParameterTrigger @1801010b0)
- 1040..1043: flag 1. 0x412: +0x394 = GetProbeActiveOutputOption(0), +0x393 = 1. 0x413: with probe support and +0x115a == 0 run message
  0x2714; +0x393 = 0. Markers skip MarkNci.
- 999: +0x24d0 = tool_op; +0x115a = !(+0x393 && tool_op == 0x96). 1000..1002: +0x115a = 1.
- In a probe block every record gets flag 4; without probe support also flag 1 (skipped) at the end.
- Parameters in a probe block: dropped without probe support or with 0x1150 & 1; else flag 0x8000.
- 1056: flag 4 (+0x8000 in a block). Dropped without probe support or with 0x10. Without 0x400: if 0x40 is clear or the block type
  (+0x24d0) is not 0x98 / 0x99: appended to the probe list (RunComponents +0x88; flag 0x10000 unless ReadNci +0x50 has 0x1000000);
  pending in ReadNci +0x54 bit 0x1000000 (first node +0x78) when 0x80 or 0x40, else in +0x50 bit 0x1000000. Type 0x98 -> head list
  (+0x50), other (0x99) -> tail list (+0xc0). With 0x400: a normal comment (code 0x3ee when 0x2000000).
- MarkNci(rec, +0x393): +0x54 pending and param_2 == 0 (outside a block): returns early when +0x392 (1003 read) and the record is not a
  1003; else rec flag |= +0x54, the probe list's last node |= 0x20000, rec +0xbf0 = +0x78, +0x54 = 0. In the +0x50 part, bit 0x1000000
  with param_2 == 0 does the same (without clearing). The past-the-end record does it with +0x392 = 0 (ReadLoop LAB_1801023d6).

So for Haas: the header's 1056 lines (type 0x98) go to the head list; the op data, the op blocks and the trailer (type 0x97 / 0x96) go
to the probe list and ride on the next record outside a probe block (the next op's first record, or the past-the-end record).

### 2.3 Read loop (ReadLoop @180101990)
Per record: a 999 first updates +0x24d2 / +0x24d4 (IsManualEntryOp @1801275a0: types 0x11 / 0x45 / 0x4d excluded; +0x24d4 only for
non-probe types or 0x96) and +0x24d6; ReadContinue @1801017c0 (flag-1 records: 0x412 -> +0x1148 = +0x1149 = 1, +0x114a = 0,
probe_active$ = 1; 0x413 -> 0 / 0 / 1, probe_active$ = 3 if +0x114c is 0x96 / 0x97 and 0x1150 & 8 else 0, then
ProbeSectionEndProcess(+0x114a)); else ProbeSectionProcess @1801014c0, ReadLoopCommentsParametersOutput @180106510 (order by +0x24d8:
1 comment-param-probe, 2 probe-comment-param, 3 probe-param-comment, 4 param-comment-probe, 5 param-probe-comment, other
comment-probe-param), and ScanForNextMove unless PostSupportsProbe and GetOutputNcProbe() == 2.
- ProbeSectionProcess: outside a block -> ProbeSectionEndProcess(+0x114a) (with support). Inside: 999 with +0x1149 -> +0x114c =
  +0x24d6; +0x394 != 1: 2 -> +0x1149 = 0, SetOutputNcProbe(0), else SetOutputNcProbe(2); +0x394 == 1: nothing when +0x114c is 0x96 /
  0x97 and 0x1150 & 8, else SetOutputNcProbe(1), +0x1149 = 0.
- ProbeSectionEndProcess @1801013e0 (see the code: +0x394 1 / 2 branches, SetOutputNcProbe(0)).
- Tool changes: ProbeForceToolChange @1801012b0 first (record flag 0x4000000 -> force_tlchg$ 2 / 3 / 4 for the record's original
  1000 / 1001 / 1002, previous value kept in slot 1); +0x1159 = +0x1148.
- 1003: with +0x1159 and 0x1150 bit 13 / 14 (and OutputNcProbe 0 or +0x24dc == 1) the end of file postblocks are skipped (not Haas).
- Past the end, after the 1003 was processed (+0x39b): with pending comments: +0x115c = 0, +0x39a = 1, 0x1150 |= 0x20, probe_active$ =
  0, ReadLoopCommentsParametersOutput.
- GetNextNextNci: ReadContinueOnProbe @180101940 (+0x1158) skips records in a block when +0x394 == 2.

### 2.4 Output
- OutputToNcOnEob @1800dc620: a line goes out when no_nc_out$ == -1, or 0 with GetOutputNcProbe() < 1 and GetOutputNcSubs() < 1.
- ReadLoopCommentProbeOutput @180105d40 (record +0xbf0 set, flag 0x1000000, first node without 0x2000): "now" when 0x20 is set and
  (probe_active$ == 0 or the record is a 999), or (0x20 clear) when 0x80 is set and not (probe_active$ != 0 and (not a 999 or
  synctool_op$ == 150)). Now: SetOutputNcProbe(0), start at +0x80 if set, each node |= 0x3000, gcode$ / gnci$ / +0x38a / scomm$ /
  commlng$ / nci_line$ set, pcomment_probe$, scomm$ = ""; stops at the 0x20000 node once the record's own first node was passed;
  then +0x80 = +0x88 = 0, comm_cnt_probe$ = 0. Otherwise: comm_cnt_probe$ += 1 per node without 0x1000 up to the 0x20000 node; +0x80 /
  +0x88 = first / last when +0x80 was 0. Before each node, without 0x40 / +0x396 / 0x4000000: pheader$ once. OutputNcProbe restored.
- CommentProbeOutput @1800fe1a0: when +0x80 and comm_cnt_probe$ > 0: OutputNcProbe 0, nodes without 0x1000 through
  CommentOutputPostCall (pcomment_probe$ for flag 4 unless 0x1150 & 0x200 / 0x400), marked 0x1000, stop at the end, at +0x88 with the
  count reached, or at comm_cnt_probe$ nodes; then comm_cnt_probe$ = 0, +0x80 = +0x88 = 0, OutputNcProbe restored.
- CommentProbeHeadTailOutput @1800fe080: returns 1 when OutputNcProbe != 0; head (+0x58) or tail (+0xc8) list, nodes without 0x1000
  (unless param_2) through CommentOutputPostCall(.., 1), marked 0x1000.
- ProbeCommentBufferCallOnPath @180101270: +0x382 == 0 and 0x1150 & 0x40 clear -> CommentProbeOutput(0).
- CommentOutput / ReadLoopCommentOutput / ReadLoopParameterOutput save and restore OutputNcProbe; CommentOutput sets 0 when 0x1150 & 2
  is clear or 0x8000000 is set; ReadLoopCommentOutput sets 0 per comment output, and skips (flag 0x4000) a comment that is neither probe
  (4) nor in a block (0x8000) when ReadContinueOnProbe(+0x1148) is 0; ReadLoopParameterOutput turns 2 into 0.
- Command variables (CommandVariableOutput @1800d9960): comment_probe$ -> CommentProbeOutput(1) with 0x100 / 0x200, else return 2
  (output as a value: NOT DECODED here); probe_head$ -> CommentProbeHeadTailOutput(1, 0) with support; inhibit_probe$ -> with +0x1149:
  SetOutputNcProbe(1), probe_active$ = 2, +0x1149 = 0; uninhibit_probe$ -> with +0x114a: SetOutputNcProbe(0), probe_active$ = 0,
  +0x114a = 0, +0x114c = synctool_op$, CommentProbeOutput(1) when 0x40 / 0x80; else CommentProbeOutput(1) when 0x40 / 0x80 and
  probe_active$ == 0; uninhibit_eof_probe$ -> with support: SetOutputNcProbe(0), CommentProbeHeadTailOutput(0, 0).

### 2.5 Tool changes (CPostValidateToolChanges)
With PostSupportsProbe, ValidateToolChange1000_1002 @1801f0fb0 / FilterRedundant1001 @1801f0b40 compare the tool with the previous probe
tool (+0x30) when +0x28 < +0x38, else with +0x20; TT_FORCED (0x4000000) is cleared only when the current tool is a probe (+0x1c) or
without support. ValidateFirstToolChange @1801f0cc0 in a probe block: 0x1150 == 0 -> 1001 no flag, need-start 0; else by
GetProbeActiveOutputOption(0) and bits 12 / 14 (code). ProcessNeedStartToolChange @1801f0c70 passes `0x1150 == 0` as the no-flag
argument. BuildAddToolTableRecord passes probe = tool list +0xf8 and popt = GetProbeActiveOutputOption(0).
NOT DECODED: the tool list's probe maps (FUN_180156ef0's probe entries, the tl_query probe modes FUN_180157fa0) and wrtt's probe
branches (tool table output with probe tools) - taken as 0.

### 2.6 What the Haas post does with it (generic_haas_4x_mill.pst)
psof$: probe_head$ (header lines), ..., inhibit_probe$ (after the first lines; suppresses NC output of the probe op's own moves),
uninhibit_probe$ (end of psof$); ptlchg$ / ptlchg0$: inhibit_probe$; pretract: `if pst_return_mode$ ... G49`, uninhibit_probe$ (end);
pwcs null tool change: uninhibit_probe$; peof$: uninhibit_eof_probe$, and `(PRB_PST MC_EOF_TEXT % PRB_PST)` instead of `%`.
pcomment_probe$ = `scomm$, e$`.

## 3. Port
| File | What |
|---|---|
| viewer/mp/nci_ascii_probe.c (new, #included by nci_ascii.c) | the mcprobe writers (1.3) and the minimal PROBE_DATA_ID reader (probe_arc_*, isolated so that probe-props' viewer/probe_data.h can replace it; its own record walk measures the group block with mcam_grp_block) |
| viewer/mp/nci_ascii.c / .h | MpNciEnv.probe_stage1 (default 0 = a probe op is skipped as before); bVar7, header / footer calls, op start / 999 0x97 / op data / 1042 "" / 999 0x96 / 1043 "", DAT_1813755a3 and the 1020 +0x70 |
| viewer/mp/mp_cli.c | `--probe-stage1` (TEST-ONLY) |
| viewer/mp/mp_nciloop_probe.c (new, #included by mp_nciloop.c) | 2.1-2.4 |
| viewer/mp/mp_nciloop.c | the call sites (capture, MarkNci, read_all markers, ReadContinue, ProbeSectionProcess, comment / parameter output, lookahead, tool changes, 1003, past-the-end record, command variables, run end) |
| viewer/mp/mp_nciloop_tt.c | 2.5 (validator) and the tool table's 0x412 / 0x413 |
| viewer/mp/mp_out.c / mp_int.h | OutputToNcOnEob with out_nc_probe; MpRun probe fields |

Without a 1042 record 0x1150 stays 0 and every added rule is inert: non-probe posting is unchanged (step 4 of the task, section 5).

## 4. Test
`tools/tests/probe_post1_test.sh`: posts Ex1 / Ex2 with generic_haas_4x_mill.pst (`--metric 1 --probe-stage1`) and checks the NCI
record order (1.4), the 250 / 251 split of every long line (re-joined text = the stored line), the NC's PRB_PST lines (every 1056 text
of the NCI appears in the NC, in order, nothing else tagged), the MC_EOF_TEXT line, and that without `--probe-stage1` the probe ops are
still refused. Output marked UNVERIFIED.

## 5. Known differences / open points
- Op text v25 vs v26 (1.5), CS manager lines, DB equality, ReadString splitting: UNVERIFIED / NOT DECODED.
- The sample parts' machine group is not a decoded one (their 1020 lines are written empty by nci_ascii, so the 1020 force_tlchg field
  of 1.2 step 6 cannot show there; existing NOT DECODED warnings).
- Past-the-end comments: mcpost sets +0x115c = 0 / +0x39a = 1 whenever comments are pending there; the existing port did not, and this
  branch applies it only when probe comments are pending (to keep non-probe posting byte-identical) - TODO 2026-12-02.
- ReadNci +0x24da (CommentsBufferCallOnPath order) is taken as != 1 (not decoded where it is set).
- comment_probe$ without 0x100 / 0x200 (CommandVariableOutput returns 2): not ported.

### 5.1 Cross-check with the probe-wine harness (2026-12-02; branch probe-wine 3cd00d18, formats/probe.md 13 there)
The probe-wine harness drives Renishaw's DLLs under Wine and writes its own stage-1 PRB_PST text
(~/mastercam-re/work/probe/oracle/ex1_stage1.nc; NOT Mastercam output - the harness's writer, so this is no oracle). Compared with the
PRB_PST lines of our Ex1 NC (MC_EOF_TEXT left out, "v25" / "v26" equated):
- identical: every tag line and its order, UnitMode, the probe DB lines, the 250 / 251 split, the op data of ops 9, 10, 11, 12.
- different: (a) the 10 CS manager lines after UnitMode ("3|9|8", then one line per view: name|...|origin|matrix) - ours has none
  (PRB-10); (b) op 7's RENCDS text (713 vs 724 characters): SaveOperation re-serialises it, ours writes the stored text (PRB-9).
Ex2: the harness stops at IprgCSManager (hr 0xc1acb4f0), no stage-1 text to compare.

### 5.2 Non-probe posting unchanged (2026-12-02)
mp_cli of probe-port 8b0fdd2c vs this branch, without `--probe-stage1`, generic_haas_4x_mill + generic_fanuc_3x_mill, on 169 parts
(150 samples of <mastercam-samples> by path hash, the 17 user parts, the 2 probing parts), NC (DATE / file-name
lines out), NCI and messages compared: 328 / 338 identical in all three; 6 = 3 parts neither build loads (same message); 4 = the
probing parts: NCI and NC identical, only the refusal warning names the switch ("...; TEST-ONLY: MpNciEnv.probe_stage1").
postreg 0/16, mp_oracle_parts unchanged (mp_engine.md l.527), mpint_cmp MPINT OK.
Suites (2026-12-02, this branch's full build, `ulimit -v 4000000`) against <scratch>: wf 1/545,
misc 5/129, op 91/780 - the same DIFF lists as rg_m8, and every failing output identical to rg_m8's once the output folder path is
equated (the projects' PART line, the NC's MCX FILE line).
