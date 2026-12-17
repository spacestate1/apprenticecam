# The Probing Post Tool (mcprobe dialog 102) - decode + port (2026-12-16, branch prb-post)

The second half of posting a part with Probe ops. Stage 1 (probe_post1.md) is the MP post's NC with `(PRB_PST ... PRB_PST)` lines; the
Post Tool turns that file into the final NC with Renishaw's Productivity+ post processor.

Sources (local, not in git): mcprobe.dll `~/mastercam-re/work/probe/dump/mcprobe_all.c` (line numbers "l."); strings / dialogs
`~/mastercam-re/work/probe/res/mcproberes_{strings,dialogs}.tsv`, `ppres_en_strings.tsv`; mcmill `decomp/mcmill_all.c`; the .RenMF
reader `PP_ncpNCPostProcessor_all.c`; the units check `PP_pstPostProcessor_all.c`. The `.RenPP` files (encrypted) were not opened.

## 1. When it opens
mcmill CBatch::PostSelOps FUN_180023500 (l.25560-25860), for each NC file after the MP post has written it: ProbeThunk +0x38
CheckForProbeInfo(NC) (mcprobe l.1698: any line holding `PRB_PST`; a missing file = no) -> true -> +0x28 RunPostProcessDlg(NC). The NC
editor is opened after all of that (edit_filename_list), the Save As question comes before.

## 2. RunProbePostProcessDlg (l.2201-2410)
- Base folder: shared folder + `common\PROBEDATA\`; missing -> a message (core string 0x1438 + the path, caption string 204 "Probe"), and
  the dialog still opens.
- .RenMF: HKCU `<REG_KEY>\Mastercam Probing V2.1\Configuration\Folder-System\Page-FileLocations\Filename-ProbeMachineFilePath`, value
  `Value`; empty or missing -> base + `Default - Metric.RenMF` / `Default - Inch.RenMF` (IsMetric()).
- **Mastercam 2017 preselects a file it does not ship**: only `Haas Macro Mode - Metric.RenMF` / `- Inch.RenMF` are in its PROBEDATA
  folder, so a first run needs Browse (else error 103 below).
- Catalogue: base + `Probe Database\` + GetProbeCatalog() (`ProbeCatalogue.RenPC`).
- Testing-system mode: Process runs without the dialog.

## 3. Dialog 102 "Probing Post Tool" (CPostDlg, l.19400-20505)
320 x 300 du. Edit 1000 + "..." 1001 = the .RenMF, edit 1002 + "..." 1003 = the NC; check 3000 "Run Macro File Wizard"; 1005 = the log
control (tabs "Log Output" / "Errors List", list column "Description"); 1006 Strip NC, 1004 Process, 2 Exit (texts from strings 200-202).
- Browsing the .RenMF writes the registry value; typing in the edit does not. Filters: strings 150 / 151.
- Process (FUN_18001d680): the wizard first when ticked (a Renishaw COM object), then JoinContinuedLines and PostProcess, ShowLog.
- After Process / Strip NC with 0 errors and 0 warnings both buttons are greyed and Exit reads "Done" (203); else the Errors List tab.
- Log text (GetLogAsPlainText l.21717): one line per item, a child one TAB deeper, "Error: %s" / "Warning: %s" (123 / 124). Errors List:
  all errors, then all warnings, without the prefix.

## 4. The steps (CPostingEngine)
| Step | What it does | Without Renishaw |
|---|---|---|
| ValidatePostOptions l.24634 | 117; NC, .RenMF, catalogue exist (103), NC opens (102) and is not empty (104); 115 | ported |
| StripNC l.24527 | Validate (no catalogue), 125, the file without its PRB_PST lines, 115 | ported |
| JoinContinuedLines l.23443 / JoinLinesNCFile l.23550 | each PRB_PSTC run -> one PRB_PST line, written back to the NC | ported |
| PostProcess l.23913: InitialisePPSystem l.23078 | 118; Renishaw's system, licence and catalogue objects (113, 114) | no |
| ExtractCSandPrbDBInfo l.22507 | 119; the header and database blocks (105, 106, 107, 108, 109, warning 116) | tag checks ported |
| LoadProbingProgram l.23658 | 120; the coordinate systems, database and operations into Renishaw's program (110, 111, 112; 105) | tag checks ported |
| InitialisePPPostProcessor l.22896 | 121; opens the .RenMF and its .RenPP | .RenMF reading ported |
| the final file | 122; Renishaw's post processor writes it | **no** |
| StripFinalNCFile l.24414 | 125; the PRB_PST lines left over are removed | as Strip NC |

.RenMF (plain text; PP_ncp l.55925, l.54480, l.54830): the version line "Renishaw Machine Definition File Version a.b.c" (the spelling
"Defininition" is accepted), `[Section]` and `NAME value` lines, `;` comments, names without case. [General] UNITS Metric / Imperial and
POSTPROCESSOR = the .RenPP name. A program whose UnitMode is not the .RenMF's UNITS is refused (PP_pst l.137095, string 6082).

## 5. Port
- `viewer/mp/probe_posttool.{c,h}`: the rows marked ported, the log and its text, the first .RenMF choice.
  `mp_cli --posttool strip|join|check NC RENMF [CATALOGUE]` runs them.
- `viewer-qt/src/posttooldlg.{h,cpp}`: the dialog. "Run Macro File Wizard" is greyed.
- Process makes every check it can, then logs an error that the final step needs Renishaw's post processor. It never writes the NC
  (Mastercam joins the lines in the file first; ours joins a copy in memory, so the file stays as posted).
- Ours, not Mastercam's: the remembered .RenMF is `probe_post.conf` in the app's settings folder (Mastercam: the registry value); the
  written file keeps the line ends of the old one (Mastercam: CR LF); the reason in message 102 is this system's text.

## 6. The app's posting path
The Mastercam post writes a Probe op as the stage-1 NC (on by default: PRB-8, user decision 2026-12-16) and the Post Tool opens after
each file that holds PRB_PST lines (core_ui cui_ops.c post_ops_mp -> cui_hooks.probe_posttool). Script step:
`posttool:strip|process|exit[,RENMF]`.

A Probe op edited in the dialog posts its new text (nci_ascii_probe.c reads McamFile.probe_body) and its regenerated moves; "Output
Tplanes relative to WCS" is applied to a copy of its section (nci_ascii.c Ctx.own; the other op types regenerated here stay refused there).
The sample parts' machine names the post `NONE.pst`: a real post must be chosen in Machine Group Properties > Files first. Test:
tools/tests/probe_postapp_test.sh. Ours: the status line starts with "NOT READY TO RUN" while the file holds PRB_PST lines, and it and the Process log say what to do next (PRB-36: the
Probing Post Tool of the user's own Mastercam, this file, Process; not tested with Mastercam yet). A Probe op that was changed and whose
toolpath cannot be made here (a part that is NOT DECODED) is not posted: the post stops with the reason; a saved part marks the op dirty.
mp_cli still needs `--probe-stage1` (oracle runs).

**A stage-1 NC is not a program to run.** The probing is in comments, and the probe op's own moves are suppressed by the post. Stripped of
its PRB_PST lines the file has no probing at all (that is also what Mastercam's Strip NC leaves).

## 7. What the final step needs, and the options
Needed: Renishaw's PP_* DLLs (they read the operations and compute the output), their licence, the probe catalogue, the .RenMF and the
encrypted .RenPP it names. The macro output itself is in the .RenPP: it cannot be ported without opening it, which is out of scope.
- (a) **Recommended.** The app writes the stage-1 NC; the user finishes it with the Post Tool of their own licensed Mastercam. The only
  caller found is PostSelOps, after a post, so: post any part with a Probe op in Mastercam, and in the dialog use the NC File "..." (1003)
  to choose the app's file, then Process. From the code; not tried on Windows.
- (b) The app starts the user's own installed, licensed Renishaw DLLs through a helper program on Windows (or Wine). Needs the user's
  licence to allow it, and work on the licence question first.
- (c) Leave probe ops refused in the app.
- Not offered: writing our own macro output in the style of Renishaw's. There is no readable source for it.

## 8. NOT DECODED
- InitialisePPSystem's licence steps (out of scope), the macro file wizard, the content of .RenPP.
- The message boxes Renishaw's engine itself raises during Process; which of its messages reach the log as children.
- Whether 2017 has a command that opens dialog 102 without posting: ProbeThunk +0x28's callers were searched in mcmill, mccore and
  mastercam.dll only.
