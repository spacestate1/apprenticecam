# Probe toolpath (opcode 150) + Renishaw Productivity+ - survey and plan (2026-11-19, branch probe-survey)

User decision PRB-1 (2026-11-19, `user_decisions.md`): decode and port Mastercam 2017's Probe toolpath **exactly** as Mastercam does,
including the Renishaw Productivity+ engine and its macro output; no LinuxCNC / Probe Basic output. This round is a survey + plan only
(no port); the user decides the scope from it (section 9 questions).

Rules as everywhere: every statement cites its source; what is not established says **NOT YET KNOWN**. Nothing derived from the
Mastercam / Renishaw binaries is in git: the dumps and scratch files are in `~/mastercam-re/work/probe/` (listed in 10).

Citation keys used below:
- **mcprobe l.N** = `~/mastercam-re/work/probe/dump/mcprobe_all.c` line N (Ghidra 2026-11-19, project `~/mastercam-re/work/probe/gh`,
  name `probe`, full auto-analysis of mcprobe.dll + prob2spl.dll; DumpDecomp ".", 1495 functions). Function names come from
  mcprobe.dll's own MSVC-mangled exports (171, `work/probe/mcprobe_exports.txt`).
- **manifest** = `Renishaw.ProdPlus.Core.manifest` (`~/mastercam-re/files/AssemblyManifest.5840E082_...`), summary in
  `work/probe/core_manifest_summary.txt`.
- **MSI** = the installer's File / Registry tables (`~/mastercam-re/msi`, read with tools/msi_tables.py; probe rows in
  `work/probe/msi_files.tsv`).
- **mcproberes S/D id** = string / dialog resource of mcproberes.dll (`work/probe/res/mcproberes_{strings,dialogs}.tsv`, tools/pe_strings.py,
  pe_dialogs.py); **PPres S id** = PP_resResources_EN.dll string (`work/probe/res/ppres_en_strings.tsv`).
- **Ex1 / Ex2** = Mastercam's sample parts `Probing Example 1_MM.MCX-9` / `Probing Example 2_MM.MCX-9` (copies in `work/probe/parts/`).

## 0. Summary

- **Two layers.** Mastercam's own part is small: mcprobe.dll (201 KB code, x64 native, CNC Software, named exports) holds the op glue,
  the NCI writer, the NC-file "Probing Post Tool" and the Renishaw configuration. Everything that knows about probing - the program /
  statement model, the cycle moves, the probe database, the post processor that writes the macros - is **Renishaw Productivity+ 2.1.0.26**:
  14 native x64 COM DLLs (9.7 MB code, no symbols except RTTI + type libraries) plus three native libraries (GML 6.5 MB code,
  OOMaths 1.1 MB, RubyOffset 0.4 MB, exported C++ names). Nothing is .NET.
- **The NC dialect rules are data, and that data is encrypted.** The Renishaw post is an interpreter (PP_pstPostProcessor: classes
  pstInterpreterPost / pstMacroModePost) driven by `.RenPP` post files named "... Encrypted.RenPP" (7 distinct files: Fanuc / Haas,
  Heidenhain, Siemens, Okuma, Matrix Mill-Turn Macro Mode; Fanuc and Siemens 840D "CNC Plugin"). Their body is obfuscated (section 3.6).
  Decrypting encrypted posts is out of scope (NOTES.md). **An exact port of the macro output is blocked on this** (question Q1).
- **The stored ops are not the user's.** The "12 stored Probe ops" are 6 ops of `Probing Example 2_MM.MCX-9` counted twice (two
  identical copies on <windows>, md5 044186b0...). Ex1 adds 5 more: **11 distinct ops in 2 Mastercam sample parts (X9)**. No user
  part, no internet-corpus part and no NC file anywhere on disk contains probing data (section 5.3).
- **What the part stores per op** is a Renishaw serialisation ("v25" text + a `RENCDS;1;<n>;PCO...` payload, compressed and 5-bit
  encoded by Renishaw's `CppuCompressor`) inside one extra part record, plus the probe database as plain text. The moves in the stored
  NCI were computed by Renishaw code (IprgStatement) and copied by mcprobe.
- **Oracles available now:** the stored NCI moves of the 11 ops. **No NC (macro) oracle exists**: it needs either Mastercam 2017 on the
  user's Windows PC or a Wine test harness (Q3; EG-2 covers only estamp7).
- **Licensing:** Productivity+ has its own activation system (PP_secSecurityCtrl, demo / licence checks in the program, viewer and post
  DLLs); mcprobe passes Renishaw an OEM product string + key at start-up (section 7). A port that reimplements behaviour needs none of it;
  a Wine oracle would run the vendor code with Mastercam's own OEM string (Q4).

## 1. Component map

Sizes = file size / `.text` size (objdump -h), `work/probe/dll_summary.tsv`; description = the DLL's VERSIONINFO; role = from names /
CLSIDs (manifest) / strings as cited. All x64 native (pe_inventory.tsv; manifest `processorArchitecture="amd64"`), except the two
resource-only Mastercam DLLs (x86 PE, no code).

| Component | Size (file / code) | Kind | Role (source) |
|---|---|---|---|
| **mcprobe.dll** (CNC Software 17.0) | 337 KB / 201 KB | native, 171 named exports | The Probe op: `probe_interface` command (mcprobe.ft), CProbeInterface (op life cycle, NCI generation `make_path`, part save / load), CMCProbeDlg (Probing dialog hosting Renishaw ActiveX), CPostingEngine (NC post-processing), CPostLog. Imports Mastercam / MCCore / MCMill / MCGeomSld / MCMachineDef / TlCore / UICtrls; **no static import of any PP_ DLL** - all Renishaw use is COM (CoCreateInstance, table 1.1). |
| mcproberes.dll | 6.1 MB / - | resources | Dialogs 101 Probing Dialog, 102 Probing Post Tool, 103 Probe Configuration, 104 Probing File Dialog; 25 string tables (mcproberes S 102-3102, 32783-32822 statement menu); 28 bitmaps, 8 toolbars. |
| mcprobe.ft | 320 B | text | `FUNCTION CPP "probe_interface"`, FUNC_DLL MCPROBE.DLL, RES_DLL OPMANRES.DLL, category 3365, FNAME "Probe", tip 33385. |
| mcprobe.chm | 307 KB | help | 3 topics only (Probe_process_overview, Probing_Dialog_box, Probe_Configuration_dialog_box; extracted to work/probe/chm/). |
| prob2spl.dll + prob2splres.dll | 59 KB / 35 KB; 10 KB | native C-hook (`m_main`) | Unrelated to Renishaw: "Machine Probe to Points - Rev 6" (prob2splres dialog 3070): reads a text file of probed machine positions (3D / 5D / 8D formats `%lf ...`), applies A / B offsets, probe diameter, machine type (A on B table, A table / B head, ...), writes points; settings in prob2spl.prm (prob2spl strings). Installed in chooks/ (MSI). |
| **PP_prgProgram** | 4.78 MB / 3.20 MB | COM | prgProgram, prgStatement, prgProgramExecution, prgCoordinateSystem, prgCSManager, prgCSListCtrl, prgCMMenuItem, prgUpgradeLog (manifest). The program / statement model, cycle moves (IprgStatement, 4.2), program serialisation (`RENCDS;1;`, `CppuCompressor::FiveBitEncode / FiveBitUnEncode`, `v%d %X %X %X`, `RENGCODE_START%d` - strings). Imports GML, OOMaths, RubyOffset, mfc100u. Also imports CryptAcquireContextA / CryptDeriveKey / CryptEncrypt (use NOT YET KNOWN). |
| **PP_pstPostProcessor** | 2.44 MB / 1.45 MB | COM | pstPostProcessor, pstInterpreterPost, pstMacroModePost, pstPostDlg, pstOutputMacrosDlg (manifest); `IsDemoPost`, `E_INT_MTA_INTERPRETER_INTERNAL_ERROR_LICENCE_NOT_VALID` (strings). The macro / NC writer. Imports OOMaths. |
| **PP_ncpNCPostProcessor** | 1.53 MB / 0.99 MB | COM | ncpNCPostProcessor, ncpRenMF, ncpMachineKinematics, ncpKinematicElement, ncpBody (manifest): the `.RenMF` machine file and kinematics; names the RenPP files (strings "Fanuc CNC Plugin Encrypted.RenPP", "Okuma Macro Mode Encrypted.RenPP", "CNC Simulator Encrypted.RenPP"); `get_DemoPost`. |
| PP_prsParser | 102 KB / 50 KB | COM | prsExpression, prsDefaultExpressionEvaluator (manifest): expression parser (used for If / conditions - role from class names). |
| **PP_pdbProbeDatabase** | 1.19 MB / 0.71 MB | COM | pdbProbeDatabase, pdbProbe, pdbTip, pdbProfileViewer, pdbQualDataViewer: `.RenPD` probe database, `.RenPC` catalogue. |
| PP_FileUtilities | 126 KB / 66 KB | COM | renFileStream, renMemoryStream (IrenStream) - every mcprobe <-> Renishaw data exchange goes through renMemoryStream (table 1.1). |
| PP_cfgConfiguration | 653 KB / 319 KB | COM | cfgConfig, cfgOptionTreeCtrl, cfgOptionViewerCtrl: configuration store (registry "Folder-System / Page-FileLocations ..." keys, mcprobe strings). |
| PP_prpPropCollection | 1.48 MB / 0.91 MB | COM | property collection + viewer ActiveX (prpCollectionViewerCtrl, prpPositionViewer, prpLinearTolViewer, prpGDTViewer, prpHelpInfo, prpVisibilityInfo, ...). |
| PP_pvwProgViewer | 1.61 MB / 0.95 MB | COM | pvwProgramViewer, pvwStatementViewer (the Probing dialog's panes, 4.4), pvwDlgMgr, pvwPropertySelector, pvwUpgradeDlg, **pvwDemoTimeoutManager**. |
| PP_dlgStandardDialogs | 294 KB / 51 KB | COM | DialogManager. |
| PP_lgLog / PP_errPostErrorLog | 312 / 223 KB; 168 / 120 KB code | COM | lgLog, lgLogItem, lgLogViewer, lgCustomAttrib; errPostErrorLog (post error log). |
| PP_rocReportOutput | 476 KB / 151 KB | COM | rocReportOutput, rocProgramEventSink (reporting statements). |
| **PP_secSecurityCtrl** | 728 KB / 516 KB | COM | secSecurityCtrl: Productivity+ activation (section 7). Not CoCreated by mcprobe (table 1.1). |
| PP_resResources_{EN,DE,FR,IT,ES,JP,KO,SC,TC,CZ} | 2.6-3.0 MB each | resources | Renishaw UI: EN = 40 dialogs, 232 string tables (3342 strings), 204 icons, 12 XML_SCHEMA (pe_resources.py). |
| PP_mtaMetafiles / PP_tsToolSettingRes | 18.7 MB / 2.2 MB | resources | 622 / 33 METAFILE pictures (help images of every property). |
| GML_2.10.1.11273.dll | 12.3 MB / 6.5 MB | native, 20752 exports | "Geometric Modelling Library" (Renishaw). Imports OPENGL32 / GLU32 / WININET / IPHLPAPI / pdh. Carries Renishaw licence text (section 7). Used by PP_prgProgram (import). |
| OOMaths_vc2010.dll | 1.44 MB / 1.09 MB | native, 1404 exports | "Object Oriented Mathematical Library" 3.2.3.0 (Renishaw). |
| RubyOffset.dll | 751 KB / 388 KB | native, 1075 exports | "RubyOffset Toolpath Generation Library" 1.6.1 (Renishaw; Offset3D classes - scanning paths, role from export names). |
| VC2010 runtime | - | - | mfc100(u), msvcr100, msvcp100, atl100 ship in the installer (MSI keys F_CENTRAL_*_x64, present in ~/mastercam-re/files). |

The Renishaw files form three side-by-side assemblies (manifests): **Renishaw.ProdPlus.Core** (the 14 COM DLLs, 114 comClass entries),
**Renishaw.ProdPlus.CoreRes** (resource DLLs + metafiles), **Renishaw.ProdPlus.OOMaths** (OOMaths, GML, RubyOffset); all version
2.1.0.26, publicKeyToken bedfdd48b022db26. mcprobe.dll's own manifest depends on all three (mcprobe strings l.1115 of
`work/probe/mcprobe_strings.txt`). The X9 install on <windows> has the same three assemblies, version 2.1.0.26 only
(`<windows>/Windows/WinSxS/amd64_renishaw.prodplus.*_2.1.0.26_*`), so **X9 and 2017 use the same Renishaw engine**; only mcprobe.dll
differs (X9 325 632 bytes, 2017 336 896 bytes).

### 1.1 What mcprobe.dll instantiates (CoCreateInstance CLSIDs resolved against the manifest; `work/probe/cocreate.txt`)
| CLSID class | used in |
|---|---|
| renMemoryStream | 18 functions: SaveOpToArchive, Serialize, WriteProbingHeader, WriteProbeOperationData, GenerateStatementToolpathRecursive, PostProcess, CreateFinalNCFile, LoadProbingProgram, ... |
| prgProgram | InitialiseProbingProgram, MakePostingProgram, CPostingEngine::InitialisePPSystem |
| pdbProbeDatabase | InitialiseProbingProgram, InitialisePPSystem |
| cfgConfig | InitPPConfiguration, InitProgram, InitialisePPSystem, InitialisePPPostProcessor |
| pstPostProcessor | CPostingEngine::InitialisePPPostProcessor |
| pstOutputMacrosDlg | FUN_18001d680 |
| prgUpgradeLog | Serialize, LoadProbingProgram |
| DialogManager | InitProgram, LoadBasicPrbDB |
ActiveX in dialog 101: control 1001 = pvwProgramViewer, 1002 = pvwStatementViewer (CMCProbeDlg::CreatePPActiveXControls, mcprobe
l.5357-5390, CLSIDs at mcprobe.dll 0x1800346e0 / 0x180034b20); control 1003 "Probe Property Help Ctrl Placeholder" (l.5401) NOT YET KNOWN.

## 2. Mastercam side: registration, entry points, op

- **Command:** mcprobe.ft `FUNCTION CPP "probe_interface"` (category 3365, tip 33385) -> `probe_interface` @180003940 (mcprobe l.2413).
  Opcode 150 = 0x96 "Probe" (formats/opcodes.tsv, opmanres 4468).
- **mccore glue:** mccore.dll class `ProbeThunk` (exports/mccore.dll.tsv) loads `\MCProbe.dll` and forwards AttachMCProbeDll,
  BNCIProbe(long, char*), CheckForProbeInfo(char const*), LoadProbeInterface(DB_LIST_ENT*), ProbeToolDialog, ProbeWrite{Header,
  OperationStart, Operation, Footer}(SysFile&, long), RunProbeDialog(CWnd*, long), RunPostProcessDlg(char const*), FreeProbeResourceHandle;
  `chk_probe_ok(char)` is an mccore export (licence / product gate - out of scope). Callers of the ProbeThunk methods in mccore: NOT YET
  KNOWN (not traced).
- **Op regeneration** = `BNCIProbe` @1800028c0 (l.1642): operation_manager(5), UpdateOperationWCS, operation_manager(2), then
  `CProbeInterface::make_path` @18001c400 (l.18974): walks the op's top-level statements through the IprgProgram interface (vtable +0xd8
  next, +0xb8 get) and calls `GenerateStatementToolpathRecursive` @180014f70 (l.13894) for each; a statement with an error flag gets a
  message box instead. GenerateStatementToolpathRecursive asks the Renishaw statement for its path (IprgStatement vtable +0xa0 into two
  renMemoryStreams, l.13952) and `AddToolpathToMastercam` @180012bc0 writes it as NCI points (`wr_nci_3d_pt`, l.12964 / 12973), then
  recurses into child statements. **The moves are computed by Renishaw code, not by mcprobe.** When no statement produced a path, make_path
  writes NCI 1040 (0x410), WriteOpHeader, one rapid, NCI 1041 (0x411) (l.19080-19087).
- **Toolpath display / tool:** the probe is a Mastercam tool (Ex2 TL record near file offset 3634883: TlToolMill named "Renishaw",
  lollipop profile `LOLLIPOP.MCX-6`); NCI 20001 = "SampleProbe", 20002 = "Renishaw" (tools/nci_decode.py on Ex1). InitializeTool
  @180016850 (l.14930) builds it - not read in detail (NOT YET KNOWN).
- **Op record:** a standard 10552-byte op record (all 11 ops, tools/mcam_ops.py); op comment = the statement name (Ex2 op 1 "Pick-up the
  top of part as Z zero", op 15 "Circle1.Diameter LT .75"; GetOperationComment @1800151f0). Probe-specific fields of the op record: NOT
  YET KNOWN (the program itself is not in it, section 3.1).

## 3. File formats

### 3.1 In the part: the CProbeInterface archive (measured Ex1 / Ex2 + decoded writer)
- One extra record after the op records: Ex2 at file offset 3650842, length 0x2000 (8192), class 0x4000 with +0x2c = 0x22 (measured;
  its record-type name NOT YET KNOWN).
- Payload (CProbeInterface::Serialize @180017fe0 l.16062, SaveOpToArchive @180017bc0 l.15856): `i32 count` (6 in Ex2), then per op the
  8-byte SProbeOpHeader `{i32 op_id, i32 byte_len}` + `byte_len` bytes = the BSTR that IprgProgram (vtable +0x100) wrote into a
  renMemoryStream (Ordinal 149 = SysStringByteLen, l.15856 ff.). Then the probe database as plain text (`;Renishaw Productivity+ Probe
  Database`, `ProbeDatabase~Version 2 2`, ...) and a binary tail (probe "SampleProbe", "Renishaw", tool path LOLLIPOP.MCX-6) - tail layout
  NOT YET KNOWN.
- Per-op text (UTF-16LE, CRLF): line 1 `v25 N 0 1 2` (Renishaw writer format `v%d %X %X %X %X`, PP_prgProgram strings; N = the op's
  number of top-level statements, below), `0`, empty, then `RENCDS;1;<n>;PCO...` = the statements, compressed and written with a 32-symbol
  alphabet (A-Z, 0-5) by `CppuCompressor::FiveBitEncode` (PP_prgProgram strings "Error 17 in CppuCompressor::FiveBitEncode", "RENCDS;1;",
  "Error 2 in CppuCompressor::FiveBitUnEncode"). G-Code Block statements append their text in clear: `RENGCODE_START26 / (MAKE SOME
  COFFEE) / RENGCODE_END` (Ex2 op 15). **RENCDS decoded 2026-11-30 (phase 1): compression + encoding only, no key.** Read = FUN_180214470 (FiveBitUnEncode: symbols
  `A-Z0-5`, MSB first, the line is refused unless floor(symbols * 5 / 8) == n) + FUN_180214780 -> FUN_180234090 (zlib inflate, window
  bits 15, zlib header; the DLL carries zlib's own messages); written = FUN_180234490 (deflateInit2 level -1, method 8, bits 15, memLevel 8,
  strategy 0, version "1.2.3") + FUN_1802141d0 (FiveBitEncode). The bytes are UTF-16LE statement text (3.1.1). Ported in
  tools/probe_data.py (rencds_decode / rencds_encode): all 11 stored lines decode and re-encode **byte-identical** with Python's zlib 1.4
  at level 6 (`probe_data.py PART --check`).
  CryptDeriveKey / CryptEncrypt in PP_prgProgram's imports are not on this path (their callers still not traced).
- Dump helper (ours, survey only): `work/probe/probe_blob.py PART`.

**The op text's first line** `v25 N 0 1 2` = IprgProgram::SaveOperation (typelib slot 32, +0x100) -> FUN_1800b0100 (prgProgram.cpp):
`swprintf "v%d %X %X %X %X"` with 0x1a, the function's 5th argument, 0, this+0x22c, 2 (disassembly 0x1800b0203-0x1800b0243; Ghidra
dropped the varargs). The reader FUN_1800b6490 accepts versions <= 0x1a (else error 3), reads a 4th hex field only for versions > 0xd,
stores the version at +0x230. **The X9 sample parts store v25; this PP_prgProgram writes v26** - a re-save in Mastercam would rewrite the
line, so our writer keeps a stored op's text verbatim until an edit (then: what v26 adds over v25 is NOT YET KNOWN).
**N decoded 2026-12-02:** SaveOperation = FUN_1800b2430 (prgProgram.cpp, "CprgProgram::SaveOperation" in its own error text) counts
the statements of the program's top-level list (+0x170) whose +0x34 equals the op being saved (+0x21c; every statement when -2) and
passes the count as FUN_1800b0100's 5th argument (decompile l.107538-107556 of dump/PP_prgProgram_all.c). So N = **the op's number
of top-level statements** (not all statements: Ex1 op 7 has 10 statements, 4 of them top level). Measured: N = the top-level count
in 11 / 11 ops (tools/tests/probe_data_test.sh checks it).

### 3.1.1 The statement text inside RENCDS (decoded 2026-11-30, phase 1; tree / unit mode / G-Code Block 2026-12-02)
Two lines per statement: a header and the statement's property line, then the statement's children, depth first (the writer
FUN_18004b890 writes the header, then the property collection's SaveToStream (IrenPropertyCollection slot 14, +0x70), then calls
vtable +0xa0 (= itself for the base class) on each entry of its child list +0xf8). The header's count (` %d%s|`) = FUN_1800d0480(+0xf8)
= that list's count (the MFC list's +0x18), i.e. **the number of children**; 0 is not written. The If / Then / Else / Goto / Label,
Cycle -> feature, WebPocket -> Side / End and Report -> Reference nesting of the 11 ops follows from it (probe_data_test.sh: every
op's text parses to whole trees, nothing left over). **G-Code Block** (0x12050000, class CprgGCodeBlock) has its own writer
FUN_1801deaa0 (prgGCodeBlock.cpp, vtable +0xa0): `%X|%03X%X` + ` %s|` (never a count) + the ` %X` extras + CRLF - no property line, no
children; its G-code text goes to the program's list (FUN_18007d3d0) and appears in the op text outside RENCDS as
`RENGCODE_START<statement id>` / text / `RENGCODE_END` (Ex2 op 15: id 0x1A = 26). **Header** - written by FUN_18004b890 (prgBaseStatement.cpp),
read by FUN_180052f50:
`%X|%03X%X` (or `%X|%1X%03X%05X%X`, first digit F, when the statement's +0x48 is set), then ` %d%s|` (the %d = FUN_1800d0480(+0xf8),
only when non-zero) or ` %s|`, optionally ` %X` per entry of +0x70, then CRLF. The reader's type = (T + 0x1000) << 16; for types
0x13xxxxxx except 0x13080000, and 0x120c0000 / 0x120d0000, the writer empties the name and the reader takes "%d" only; for 0x12050000
(GCodeBlock) the reader zeroes the number. The reader FUN_180052f50 scans `%X|%01X` first (digit F -> the long form), then the
name field with `%l[^|]`, then for the ordinary types `swscanf "%d%s"`: two conversions = count + name (the name stops at white
space), else the whole field is the name. **The leading %X** (decoded 2026-12-02) = the object at +0xf0 (the statement's
IrenPropertyCollection) method +0xf8 = slot 31 **GetUnitMode** (PP_prpPropCollection typelib): EprpUnitMode 0 none, 1 E_METRIC,
2 E_IMPERIAL - 1 (metric) in all 11 ops (the parts are `_MM`).
**Type names** - FUN_1800bf210 (prgResourceMap.cpp) loads one PP_resResources_EN string per type (table STATEMENT_TYPES in
tools/probe_data.py: 0x1001.. features Point / Line / Circle / Plane / Corner / WebPocket / PCD / Side / End / Sphere, 0x1101.. the
constructed ones, 0x1201.. Cycle / Subprogram / Update / NCBlock / GCodeBlock / Report / Reference / Print / Save / CustomMacro /
Toolsetting ..., 0x1300.. If / Then / Else / ElseIf / For / Goto / Label, 0x1400.. calibration, 0x1600.. profiles); a new statement is
named "%s%d" (FUN_18007c480). **The 11 stored ops use** Cycle, Point, Update, WebPocket (+ Side / End), Plane, Circle, Report,
Reference, If / Then / Else / Goto, Label, GCodeBlock (`probe_data.py PART --statements`). **Property line** (decoded 2026-11-30; PP_prpPropCollection, Ghidra project `work/probe/ghpp`): one token per property, written
by FUN_18004e810 (prpPropertyCollection.cpp): `~` + `%x` property id + chr('g' + bits) + [`%X|` edit flags] + type char + value.
Bits: 1 = IrenProperty::IsVisible, 2 = IsReadOnly (when the collection's SaveReadOnlyStates), 4 = SaveEditFlags (then GetEditFlags as
`%X|`); the constructor FUN_180054860 turns both Save flags on and sets the precision to 4. Type char = EprpPropDataType (typelib):
`'0' + t` below 10, else `'a' + t` (ENUM 10 = `k`, STATEMENT 13 = `n`). Values: angle / linear / double / position / vector / form via
FUN_180040700 -> FUN_18001ad20 (`%.*f`, then trailing zeros and a bare `.` removed; angle always 4 decimals, the others the collection
precision; position / vector `x;y;z`); enum `%x`; long / string / tolerance / category ... = GetPropertyString with `~` -> `\$` and
`|` -> `\&`; multi-string also `#` -> `#1`, CRLF -> `#2`. The **probe database text uses the same tokens** (3.2). Ported in
tools/probe_data.py (parse_props / build_props / prop_number): 53 / 53 property lines of the two parts (statements + probe DB) rebuild
byte-identical, 269 / 269 stored numbers re-format identical at precision 4. The 11 ops use ENUM, TOLERANCE, LINEAR, STRING_ANSI, LONG,
POSITION, DOUBLE, STRING_UNICODE, ANGLE, VECTOR in their statements (CATEGORY only in the probe database). What each property id is:
3.1.2.
**TOLERANCE values** (decoded 2026-11-30, prpTolerance.h): reader FUN_18003f6d0 splits on `#`; header `%X` = kind | 0x100 | 0x200;
kind 0 none, 1 / 2 one element A, 3 three A, 4 one B, 5 three B. A = FUN_18003e280 `%X¬%X¬%lg¬%lg¬%lg` (flags, an int, three doubles);
B = FUN_18003de70 `%X¬%g` (a packed word of four byte fields + flag bits, one double) + up to three `¬`-strings (FUN_18003db80 reads).
tools/probe_data.py parse_tolerance / build_tolerance: 122 / 122 stored tolerances rebuild byte-identical (kinds 1 / 2 / 3 / 4,
with and without 0x100).
**TOLERANCE fields** (decoded 2026-12-02 from the PP_prpPropCollection type library records, field order and offsets as the writers
read them): the kind = **EprpToleranceType** (0 NONE, 1 LINEAR, 2 ANGULAR, 3 RECTANGULAR, 4 GDT_LINEAR, 5 GDT_RECTANGULAR); header
0x100 = SprpTolerance.bMarkAsDefault, 0x200 = bMarkAsNone. Element A = **SprpLinearTolInfo**: flags 1 = bActive (+4), 2 =
bAbsoluteBounds (+0x30); the int = nEditFlags (+0x34; EprpLTVEditOptions 1 nominal / 2 upper / 4 lower editable); the doubles =
dbNominalValue (+8), dbUpperBound (+0x10), dbLowerBound (+0x18). Kind 3 holds X / Y / Z (LinearTolInfo_X / _Y / _Z). Element B =
**SprpGDTInfo**: word = eMaterialModifier (+0xc; EprpGDTMatMod 0 none, 1 MMC, 2 LMC, 3 RFS) << 24 | nEditFlags (+0x44;
EprpGDTEditOptions) << 16 | eType (+8; EprpGDTType 1 true position, 2 concentricity, 3 / 4 line / surface profile, 5 angularity,
6 perpendicularity, 7 parallelism, 8 runout, 9 total runout, 10 flatness, 11 straightness, 12 circularity, 13 cylindricity) << 8 |
flags (1 bActive +4, 2 bRadial +0x40, 4 / 8 / 0x10 bDatum1..3Active +0x41..+0x43, 0x20 / 0x40 / 0x80 = datum plane string 1..3 +0x28 /
+0x30 / +0x38 not empty, appended in that order); the double = dbToleranceValue (+0x10). Kind 5 = X / Y / Z. Consistent with the
stored values: e.g. Cycle 0x1f "Default Parallelism Tolerance" = `4#40701¬0.25` (GD&T linear, type 7 parallelism, edit 4 = value,
active, 0.25), Cycle 0x1b "Default Angular Tolerance" = kind 2. Units: FUN_18004be20 (a property's unit conversion) scales kinds 1 / 3
(FUN_18003e450: the five doubles from +8) and 4 / 5 (FUN_18003e240: +0x10 / +0x18 / +0x20) by 25.4, not kind 2 (FUN_180040490) - so
linear / GD&T tolerances are lengths, angular ones angles.

### 3.1.2 What each property is (decoded 2026-11-30; unnamed ids, enum items, units, tables 2026-12-02)
All from the code (tools/probe_props.py rebuilds it from the user's PP_prgProgram.dll into the local
~/mastercam-re/work/probe/props/statement_props.json, read by `probe_data.py PART --props OP`; tools/probe_props_c.py turns its ids /
types / name ids / enum items - no strings - into viewer/probe_props_tab.inc):
type -> constructor (factory FUN_18008a410) -> the last vtable the constructor stores -> RTTI class (49 types: CprgMeasuredPoint,
CprgMeasuredArc (Circle), CprgMeasuredPlane, CprgMeasuredWebPocket, CprgInspectionCycleStatement (Cycle), CprgMachineUpdate (Update),
CprgReportingStatement, CprgCtrlIfStatement ...) -> vtable slot 16 = the class's property registration -> its calls to the property-add
helpers (AddProperty, typelib slot 6; helper data types from each helper's own store; ids / parents / name ids read from the
disassembly by constant tracking, since Ghidra drops the arguments) -> names = PP_resResources_EN strings. 892 registrations.
**Check: all 610 properties of the 11 stored ops are registered by their own class with the same id and data type.**
**Unnamed properties (2026-12-02):** the ids shown "?" until now (Update's 0x26 / 0x27 / 0x28 / 0x87 / 0x88 / 0x98, End's 0x87, ...)
ARE registered by the class's own init - with name resource id 0 (`xor r9d,r9d` before the helper call, e.g. Update FUN_1801ef190:
0x87 @1801ef22f, 0x26 @1801efe07 / 0x27 @1801efe39 under the unnamed category 0xbd registered with name 0 @1801ef1fc). 46 of the 610
stored properties are such unnamed ones, every one stored with the visible bit off (probe_data_test.c checks it). What the program
does with them: NOT DECODED (no name, not shown).
**Enum items (2026-12-02):** the names of ENUM values come from IrenProperty::AddEnumItem (typelib slot 51, +0x198, SprpEnumItem
{eEnumValue, StringResID, bShow}). 47 helper functions take the property id as their 2nd argument (GetProperty(+0x60) with param_2)
and add a fixed item set (e.g. FUN_180046410: 2 -> PPres 0x30e, 1 -> 0x30f; FUN_180046850: the seven values 1..7); their call sites
(edx = property id) in a class's init or a function it calls give 165 (class, property) tables, 436 items. 19 functions add items
inline with a constant property id: not read (NOT DECODED for those properties; none of them is an ENUM of the 11 ops).
**Check: 179 / 179 stored ENUM values are items of their class's table** (probe_data_test.c).
**Units (2026-12-02):** a statement's values are in its collection's unit mode (the header's leading %X, 3.1.1: 1 = metric = mm).
PP_prpPropCollection FUN_18004be20 (the per-property conversion, run on every property of a collection when its unit mode changes)
scales LINEAR, POSITION, VECTOR, FULL_PRECISION, SCAN_PATH_LIST and TOLERANCE (kinds 1 / 3 / 4 / 5) by 25.4 / (1 / 25.4) unless the
property's NoUnitConvert (+0x3c) is set; ANGLE, DOUBLE, LONG, ENUM, strings never. NoUnitConvert is set by FUN_180043820(statement,
id, TRUE) (IrenProperty slot 47) from the class inits: Plane 0x10 / 0xd (@1801305ec / 1801305fa: the plane normal 0x10 = (0, 0, 1) in
Ex1 op 9), constructed Plane 0x5 / 0x2, constructed Point 0xe / 0xf / 0x13 - 0x17, profile Plane 0x1 / 0x17. ANGLE values are degrees
(measured: Circle End Angle 180 > 2 pi; no conversion code touches them).
**Names in this document (PENDING PRB-7, user_decisions.md):** the tables below quote the PP_resResources_EN names (with their
resource ids) as the docs quote Mastercam's UI strings; the C code carries no names (prb_names_load reads them at run time).

The tables (`tools/probe_props_md.py PART...`; one per statement type of the 11 ops; "parent" = the registered parent property, a
category; values = those stored in Ex1 / Ex2, ENUM values with their item names):

**Point** (type 10010000, CprgMeasuredPoint, init FUN_180132c40; 2 statements in the parts)

| id | name (PPres id) | type | unit | parent | stored values |
|---|---|---|---|---|---|
| 0x4 | Position Tolerance (317) | TOLERANCE | length | 0xaf | `103#1¬7¬0.01¬0.05¬-0.05#1¬7¬0.01¬0.05¬-0.05#1¬7¬0.01¬0.05¬-0.05` |
| 0x5 | Use stock allowance (2091) | ENUM | - | 0xb2 | 1 No |
| 0x6 | Stock allowance (s) (942) | LINEAR | length | 0xb2 | 0.0 |
| 0x7 | [MACRO REPORT PROP]Position (P1) (487) | POSITION | length | 0xb2 | (-66.0, 51.0, 0.0); (486.216, 13.9593, -0.0003) |
| 0x8 | Approach Point (P2) (340) | POSITION | length | 0xb2 | (-66.0, 51.0, 1.0); (486.216, 13.9593, 4.9997) |
| 0x82 | Pre-moves in Safety Plane (378) | ENUM | - | 0xa5 | 2 Yes |
| 0x83 | Retract to Safety Plane (379) | ENUM | - | 0xa5 | 2 Yes |
| 0x84 | Output points (380) | ENUM | - | 0xb0 | 1 No |
| 0x85 | Calculate Actuals (381) | ENUM | - | 0xb0 | 2 Yes |

**Circle** (type 10030000, CprgMeasuredArc, init FUN_180119ea0; 2 statements in the parts)

| id | name (PPres id) | type | unit | parent | stored values |
|---|---|---|---|---|---|
| 0x2 | [MACRO REPORT PROP]Centre (P) (335) | POSITION | length | 0xb2 | (37.7241, 2.8659, -12.0); (-470.0, 440.0, -47.0003) |
| 0x3 | Start Angle (a) (336) | ANGLE | deg | 0xa4 | 0.0 |
| 0x4 | End Angle (b) (337) | ANGLE | deg | 0xa4 | 0.0 |
| 0x5 | Toolpath Type (345) | ENUM | - | 0xa5 | 4 Macro 3 Point; 5 Macro 4 Point |
| 0x6 | Number of Points (341) | LONG | - | 0xa4 | 5; 4 |
| 0x7 | Retract Height (h) (349) | LINEAR | length | 0xa5 | 5.0 |
| 0x8 | Inspection Depth (d) (355) | LINEAR | length | 0xa4 | -2.0; -0.75 |
| 0xa | Start Distance (l1) (342) | LINEAR | length | 0xa5 | 0.0 |
| 0xb | Arc Direction (351) | ENUM | - | 0xb2 | 1 Clockwise |
| 0xc | Inside/Outside (352) | ENUM | - | 0xb2 | 1 Inside |
| 0xd | Arc Start Point (P1) (353) | POSITION | length | 0xb2 | (0.0, 0.0, 0.0) |
| 0xe | Arc End Point (P2) (354) | POSITION | length | 0xb2 | (0.0, 0.0, 0.0) |
| 0xf | Measurement Type (348) | ENUM | - | 0xb2 | 1 Circle |
| 0x10 | Fit Type (339) | ENUM | - | 0xae | 1 Least Squares |
| 0x14 | Toolpath Direction (394) | ENUM | - | 0xa5 | 1 Start at P1 |
| 0x15 | Toolpath Type (345) | ENUM | - | 0xa5 | 4 Macro 3 Point |
| 0x16 | End Distance (l2) (343) | LINEAR | length | 0xa5 | 0.0 |
| 0x18 | Position Tolerance (317) | TOLERANCE | length | 0xaf | `104#40101¬0.1` |
| 0x19 | Radius Tolerance (323) | TOLERANCE | length | 0xaf | `101#1¬6¬0¬0.25¬-0.25` |
| 0x1a | Diameter Tolerance (324) | TOLERANCE | length | 0xaf | `101#1¬6¬0¬0.5¬-0.5` |
| 0x1b | Circularity Tolerance (320) | TOLERANCE | length | 0xaf | `104#40C01¬0.25` |
| 0x1c | Start Angle (a) (336) | ANGLE | deg | 0xb2 | 0.0 |
| 0x1d | End Angle (b) (337) | ANGLE | deg | 0xb2 | 180.0 |
| 0x1e | Use Retract Height (456) | ENUM | - | 0xa5 | 1 No |
| 0x1f | Edge Distance (d) (344) | LINEAR | length | 0xa4 | 5.0 |
| 0x20 | Use stock allowance (2091) | ENUM | - | 0xb2 | 1 No |
| 0x21 | Stock allowance (s) (942) | LINEAR | length | 0xb2 | 0.0 |
| 0x22 | [MACRO REPORT PROP]Radius (r) (2500) | LINEAR | length | 0xb2 | 10.0; 37.5 |
| 0x23 | [MACRO REPORT PROP]Diameter (D) (2499) | LINEAR | length | 0xb2 | 20.0; 75.0 |
| 0x82 | Pre-moves in Safety Plane (378) | ENUM | - | 0xa5 | 2 Yes |
| 0x83 | Retract to Safety Plane (379) | ENUM | - | 0xa5 | 2 Yes |
| 0x84 | Output points (380) | ENUM | - | 0xb0 | 1 No |
| 0x85 | Calculate Actuals (381) | ENUM | - | 0xb0 | 2 Yes |

**Plane** (type 10040000, CprgMeasuredPlane, init FUN_18012f870; 2 statements in the parts)

| id | name (PPres id) | type | unit | parent | stored values |
|---|---|---|---|---|---|
| 0x5 | Measurement Type (348) | ENUM | - | 0xb2 | 1 3 Points |
| 0x6 | Toolpath Type (345) | ENUM | - | 0xa5 | 2 Linear |
| 0x7 | Corner Distance (356) | LINEAR | length | 0xa4 | 0.0 |
| 0x8 | Number of Points on Side 1 (n1) (357) | LONG | - | 0xa4 | 3 |
| 0x9 | Number of Points on Side 2 (n2) (358) | LONG | - | 0xa4 | 4 |
| 0xa | Grid Radius (r) (359) | LINEAR | length | 0xa4 | 0.0 |
| 0xb | Fit Type (339) | ENUM | - | 0xae | 1 Least Squares |
| 0xf | Toolpath Type (345) | ENUM | - | 0xa5 | 2 Linear |
| 0x10 | [MACRO REPORT PROP]Vector Norm to Plane (280) | VECTOR | - (NoUnitConvert) | 0xb2 | (0.0, 0.0, 1.0) |
| 0x11 | Point on Plane (including stock) (2501) | POSITION | length | 0xb2 | (50.8, -37.7333, -6.5311); (0.2106, -448.7545, -50.0003) |
| 0x12 | Flatness Tolerance (318) | TOLERANCE | length | 0xaf | `104#40A01¬0.25` |
| 0x13 | Probing Direction (347) | ENUM | - | 0xb2 | 5 Negative Z |
| 0x14 | Number of Points on Circumference (485) | LONG | - | 0xa4 | 3 |
| 0x15 | Use Retract Height (456) | ENUM | - | 0xa5 | 2 Yes |
| 0x16 | Retract Height (h) (349) | LINEAR | length | 0xa5 | 50.0 |
| 0x1a | Angle Error in A Tolerance (325) | TOLERANCE | deg | 0xaf | `102#1¬6¬0¬1¬-1` |
| 0x1b | Angle Error in B Tolerance (326) | TOLERANCE | deg | 0xaf | `102#1¬6¬0¬1¬-1` |
| 0x1c | Angle Error in C Tolerance (327) | TOLERANCE | deg | 0xaf | `102#1¬6¬0¬1¬-1` |
| 0x21 | Edge Distance (d) (344) | LINEAR | length | 0xa4 | 0.0 |
| 0x22 | Use stock allowance (2091) | ENUM | - | 0xb2 | 1 No |
| 0x23 | Stock allowance (s) (942) | LINEAR | length | 0xb2 | 0.0 |
| 0x24 | [MACRO REPORT PROP]Point 1 (P1) (360) | POSITION | length | 0xb2 | (-25.4, 8.4201, -6.5311); (-266.1368, -448.972, -50.0003) |
| 0x25 | [MACRO REPORT PROP]Point 2 (P2) (361) | POSITION | length | 0xb2 | (127.0, 8.4201, -6.5311); (3.0843, -451.1848, -50.0003) |
| 0x26 | [MACRO REPORT PROP]Point 3 (P3) (362) | POSITION | length | 0xb2 | (50.8, -130.0402, -6.5311); (263.6844, -446.1068, -50.0003) |
| 0x27 | [MACRO REPORT PROP]Point 4 (P4) (363) | POSITION | length | 0xb2 | (0.0, 0.0, 0.0) |
| 0x82 | Pre-moves in Safety Plane (378) | ENUM | - | 0xa5 | 2 Yes |
| 0x83 | Retract to Safety Plane (379) | ENUM | - | 0xa5 | 2 Yes |
| 0x84 | Output points (380) | ENUM | - | 0xb0 | 2 Yes; 1 No |
| 0x85 | Calculate Actuals (381) | ENUM | - | 0xb0 | 2 Yes |

**WebPocket** (type 10070000, CprgMeasuredWebPocket, init FUN_18013d5d0; 2 statements in the parts)

| id | name (PPres id) | type | unit | parent | stored values |
|---|---|---|---|---|---|
| 0x3 | Inspection Depth (d) (355) | LINEAR | length | 0xa4 | -5.0 |
| 0x4 | Toolpath Type (345) | ENUM | - | 0xa5 | 2 Linear; 1 Shortest Distance |
| 0x5 | Points per Side (375) | LONG | - | 0xa4 | 3 |
| 0x7 | Start Clearance (l1) (503) | LINEAR | length | 0xa4 | 0.0; 30.0 |
| 0x8 | End Clearance (l2) (504) | LINEAR | length | 0xa4 | 0.0; 30.0 |
| 0xa | Retract Height (h) (349) | LINEAR | length | 0xa5 | 10.0; 100.0 |
| 0xb | Fit Type (339) | ENUM | - | 0xae | 1 Least Squares |
| 0x12 | Measure Ends (448) | ENUM | - | 0xa4 | 2 Yes |
| 0x13 | Inside/Outside (352) | ENUM | - | 0xb2 | 2 Outside |
| 0x16 | Use Retract Height (456) | ENUM | - | 0xa5 | 1 No |
| 0x17 | [MACRO REPORT PROP]Midpoint (457) | POSITION | length | 0xb2 | (0.0, 0.0, 0.0); (0.0, 0.0, -13.912) |
| 0x1a | Parallelism Tolerance (486) | TOLERANCE | length | 0xaf | `104#40701¬0.25` |
| 0x1b | Width Tolerance (328) | TOLERANCE | length | 0xaf | `101#1¬6¬0¬0.25¬-0.25` |
| 0x1c | Length Tolerance (329) | TOLERANCE | length | 0xaf | `101#1¬6¬0¬0.25¬-0.25` |
| 0x1d | Midpoint Tolerance (330) | TOLERANCE | length | 0xaf | `104#40101¬0.1` |
| 0x1f | Use stock allowance (2091) | ENUM | - | 0xb2 | 1 No |
| 0x20 | Stock allowance (s) (942) | LINEAR | length | 0xb2 | 0.0 |
| 0x21 | [MACRO REPORT PROP]Point 1 (P1) (360) | POSITION | length | 0xb2 | (-71.7321, 0.0, 0.0); (375.0, 0.0, -13.912) |
| 0x22 | [MACRO REPORT PROP]Point 2 (P2) (361) | POSITION | length | 0xb2 | (71.7321, 0.0, 0.0); (-375.0, 0.0, -13.912) |
| 0x23 | [MACRO REPORT PROP]Width (w) (373) | LINEAR | length | 0xb2 | 112.0; 750.0 |
| 0x26 | Angle Tolerance (319) | TOLERANCE | deg | 0xaf | `102#1¬7¬0¬1¬-1` |
| 0x2e | First Side Straightness Tolerance (1458) | TOLERANCE | length | 0xaf | `104#40B01¬0.1` |
| 0x2f | Second Side Straightness Tolerance (1459) | TOLERANCE | length | 0xaf | `104#40B01¬0.1` |
| 0x82 | Pre-moves in Safety Plane (378) | ENUM | - | 0xa5 | 2 Yes |
| 0x83 | Retract to Safety Plane (379) | ENUM | - | 0xa5 | 2 Yes |
| 0x84 | Output points (380) | ENUM | - | 0xb0 | 1 No |
| 0x85 | Calculate Actuals (381) | ENUM | - | 0xb0 | 2 Yes |

**Side** (type 10090000, CprgMeasuredSide, init FUN_180134500; 4 statements in the parts)

No property stored.

**End** (type 100A0000, CprgMeasuredEnd, init FUN_18011bf20; 4 statements in the parts)

| id | name (PPres id) | type | unit | parent | stored values |
|---|---|---|---|---|---|
| 0x87 | (registered without a name) | LONG | - | top | 1 |

**Cycle** (type 12010000, CprgInspectionCycleStatement, init FUN_1801e1540; 9 statements in the parts)

| id | name (PPres id) | type | unit | parent | stored values |
|---|---|---|---|---|---|
| 0x1 | Standoff Distance (a) (222) | LINEAR | length | 0xa6 | 3.0 |
| 0x2 | Backoff Distance (c) (220) | LINEAR | length | 0xa6 | 3.0 |
| 0x3 | Overtravel Distance (b) (215) | LINEAR | length | 0xa6 | 5.0 |
| 0x8 | Safety Plane Height (d) (216) | LINEAR | length | 0xa7 | 50.0 |
| 0x9 | Probe Name (212) | STRING_ANSI | - | 0xa7 | 'SampleProbe' |
| 0xa | Probe Tip (214) | LONG | - | 0xa7 | 1 |
| 0x13 | Gross Error Checking Recovery Action (270) | ENUM | - | 0xaa | 1 No Action |
| 0x14 | Gross Error Inspection Cycle to Call (265) | STRING_ANSI | - | 0xaa | '' |
| 0x15 | Percentage Standoff (260) | DOUBLE | - | 0xaa | 100.0 |
| 0x16 | Percentage Overtravel (261) | DOUBLE | - | 0xaa | 100.0 |
| 0x19 | Default Linear Tolerance (237) | TOLERANCE | length | 0xab | `1#1¬6¬0¬0.05¬-0.05` |
| 0x1a | Default Positional Tolerance (238) | TOLERANCE | length | 0xab | `3#1¬6¬0¬0.05¬-0.05#1¬6¬0¬0.05¬-0.05#1¬6¬0¬0.05¬-0.05` |
| 0x1b | Default Angular Tolerance (239) | TOLERANCE | deg | 0xab | `2#1¬6¬0¬1¬-1` |
| 0x1c | Default Circularity Tolerance (241) | TOLERANCE | length | 0xab | `4#40C01¬0.25` |
| 0x1d | Default Straightness Tolerance (242) | TOLERANCE | length | 0xab | `4#40B01¬0.25` |
| 0x1e | Default Flatness Tolerance (246) | TOLERANCE | length | 0xab | `4#40A01¬0.25` |
| 0x1f | Default Parallelism Tolerance (245) | TOLERANCE | length | 0xab | `4#40701¬0.25` |
| 0x20 | Default True Position Tolerance (243) | TOLERANCE | length | 0xab | `4#40101¬0.25` |
| 0x28 | CS Index (2133) | STRING_UNICODE | - | 0xa7 | 'MIDDLE OF PART'; 'TOP' |
| 0x2a | Default Angularity Tolerance (1452) | TOLERANCE | length | 0xab | `4#40501¬0.25` |
| 0x2b | Default Perpendicularity Tolerance (1453) | TOLERANCE | length | 0xab | `4#40601¬0.25` |

**Update** (type 12030000, CprgMachineUpdate, init FUN_1801ef190; 7 statements in the parts)

| id | name (PPres id) | type | unit | parent | stored values |
|---|---|---|---|---|---|
| 0x1 | [MACRO REPORT PROP]Position in Ref WCS (637) | POSITION | length | 0xbb | (0.0, 0.0, 0.0) |
| 0x2 | [MACRO REPORT PROP]Value (313) | STRING_ANSI | - | 0xbb | '' |
| 0x3 | [MACRO REPORT PROP]Angle (314) | STRING_ANSI | - | 0xbb | '' |
| 0x5 | [MACRO REPORT PROP]Feature (307) | STRING_ANSI | - | 0xbb | 'Point1'; 'WebPocket1a'; 'Circle1'; 'WebPocket1'; ... |
| 0xb | Update Type (298) | ENUM | - | 0xbb | 1 WCS Update; 3 Tool Diameter; 2 Tool Length |
| 0xc | [MACRO REPORT PROP]Machine Variable (309) | STRING_ANSI | - | 0xbb | '' |
| 0xd | [MACRO REPORT PROP]Update/Set (301) | ENUM | - | 0xbb | 2 Update; 3 Set from Feature |
| 0xf | Offset (302) | POSITION | length | 0xbb | (0.0, 0.0, 0.0) |
| 0x10 | Use X (303) | ENUM | - | 0xbb | 1 No; 2 Yes |
| 0x11 | Use Y (304) | ENUM | - | 0xbb | 1 No; 2 Yes |
| 0x12 | Use Z (305) | ENUM | - | 0xbb | 2 Yes; 1 No |
| 0x13 | Axis to Align (316) | ENUM | - | 0xbb | 1 X |
| 0x14 | Rotate Around (315) | ENUM | - | 0xbb | 3 Z |
| 0x15 | [MACRO REPORT PROP]Tool Offset ID (310) | STRING_ANSI | - | 0xbb | ''; '3'; '2' |
| 0x16 | [MACRO REPORT PROP]Tool Offset Register (449) | ENUM | - | 0xbb | 1 Geometry; 2 Wear |
| 0x17 | Null Band Value (B) (266) | LINEAR | length | 0xbb | 0.0 |
| 0x18 | Percentage Feedback (262) | DOUBLE | - | 0xbb | 100.0 |
| 0x19 | Update around X (2061) | ENUM | - | 0xbb | 1 No |
| 0x1a | Update around Y (2062) | ENUM | - | 0xbb | 1 No |
| 0x1b | Update around Z (2063) | ENUM | - | 0xbb | 1 No |
| 0x1c | Index/Edge Number (1363) | LONG | - | 0xbb | 0 |
| 0x1d | [MACRO REPORT PROP]WCS to Update (396) | STRING_ANSI | - | 0xbb | 'MIDDLE OF PART'; 'TOP' |
| 0x1f | [MACRO REPORT PROP]Reference WCS (393) | STRING_ANSI | - | 0xbb | 'MIDDLE OF PART'; 'TOP' |
| 0x26 | (registered without a name) | POSITION | length | 0xbd | (0.0, 0.0, 0.0) |
| 0x27 | (registered without a name) | ENUM | - | 0xbd | 1 No |
| 0x28 | (registered without a name) | LONG | - | 0xbd | 0 |
| 0x87 | (registered without a name) | LONG | - | top | 1 |
| 0x88 | (registered without a name) | LONG | - | top | 1 |
| 0x98 | (registered without a name) | LONG | - | top | 1 |

**GCodeBlock** (type 12050000, CprgGCodeBlock, init FUN_1801df450; 1 statements in the parts)

No property stored. Header only (CprgGCodeBlock FUN_1801deaa0).

**Report** (type 12060000, CprgReportingStatement, init FUN_1801fa570; 1 statements in the parts)

| id | name (PPres id) | type | unit | parent | stored values |
|---|---|---|---|---|---|
| 0x2 | Actuals (223) | ENUM | - | top | 2 Yes |
| 0x4 | Tolerance (227) | ENUM | - | 0xbb | 1 No |
| 0x5 | In Tolerance (225) | ENUM | - | 0xbc | 1 No |
| 0x8 | Header (229) | STRING_ANSI | - | 0xbc | '' |
| 0x9 | Header Justification (230) | ENUM | - | 0xbc | 2 Centre |
| 0xa | Footer (232) | STRING_ANSI | - | 0xbc | '' |
| 0xb | Footer Justification (233) | ENUM | - | 0xbc | 2 Centre |
| 0xc | Decimal Places (231) | LONG | - | top | 3 |
| 0xd | Header Type (236) | ENUM | - | 0xbc | 0 None |
| 0xe | Footer Type (235) | ENUM | - | 0xbc | 0 None |
| 0xf | Report Type (1397) | ENUM | - | 0xbc | 1 Results |

**Reference** (type 12070000, CprgStatementReference, init FUN_1801fc1f0; 1 statements in the parts)

No property stored.

**If** (type 13000000, CprgCtrlIfStatement, init FUN_18015c510; 3 statements in the parts)

| id | name (PPres id) | type | unit | parent | stored values |
|---|---|---|---|---|---|
| 0x1 | Condition (292) | STRING_ANSI | - | top | 'Circle1.Diameter LT 19.5'; 'Plane1.VectorNormtoPlane.Z GT -50'; 'Circle1.Diameter LT .75' |

**Then** (type 13010000, CprgCtrlThenStatement, init FUN_18015cc10; 3 statements in the parts)

No property stored.

**Else** (type 13020000, CprgCtrlElseStatement, init FUN_18003ce70; 2 statements in the parts)

No property stored.

**Goto** (type 13070000, CprgCtrlGotoStatement, init FUN_18015b270; 4 statements in the parts)

| id | name (PPres id) | type | unit | parent | stored values |
|---|---|---|---|---|---|
| 0x1 | Label (447) | STRING_ANSI | - | top | 'Label2'; 'Label4'; 'Label1' |

**Label** (type 13080000, CprgCtrlLabelStatement, init FUN_18003ce70; 4 statements in the parts)

No property stored.


### 3.2 Probe database `.RenPD` (plain text)
`;Renishaw Productivity+ Probe Database`, `ProbeDatabase~Version 0.8` (install files `ProbeDatabase 1.91 / 2.0 / 2.1.RenPD`, 400 bytes;
in the part `Version 2 2`), then `~key,type|value` tokens (e.g. `~1c,0|SampleProbe`) and one `;`-separated qualification line ending `%`.
Field meanings NOT YET KNOWN (PP_pdbProbeDatabase).
### 3.3 Probe catalogue `.RenPC` (plain text, 13 727 bytes)
`; Renishaw Productivity+ Catalogue File`, `; Version 1.04`, `[Probes]` lines `Name=ID|Type|Transmission|TwoDebounceTimes|
ShortDebounceTime|LongDebounceTime|DwellTime|Profile` (header comment in the file), profile = `{1#x,y,z#x,y,z}` line / `{2#...}` arc
segments (MP1s, MP7, ... OMP / RMP / LP2 probes).
### 3.4 Machine file `.RenMF` (plain text, INI-like; "Haas Macro Mode - Metric / Inch.RenMF", 29 KB, 825 lines)
`Renishaw Machine Definition File Version 1.00.019`, sections `[General]` (`POSTPROCESSOR Haas Macro Mode Encrypted.RenPP`, UNITS,
UPPERCASE_*), `[OutputMacros]`, `[MachineKinematics]` (XML, schema `Renishaw.Prod+.MCKinematics.XMLSchema_V1`), `[Mode] Macro`,
`[EditorTemplateFilename] Macro.Haas.Metric.xml`, `[Variables] #100-#130 #131-#147`, `[Sections]` with machine code blocks
(TOOL_CHANGE_CODES `T#20M6`, SPINDLE_ORIENTATE_CODES `M19`, PROBE_SWITCH_ON / OFF, SKIP_MOVE, FIND_CURRENT_WCS, READ_AHEAD_*, ...,
TOOLSETTING_CUSTOMMACRO), `[MACRO_START_TAGS]`, ... Only Haas RenMF files ship; mcprobe falls back to "Default - Metric / Inch.RenMF"
(mcprobe strings) which the install does not contain (MSI).
### 3.5 Tool setting `.RenTS` (167 files, UTF-16LE INI) and custom macros `.RenCM` (XML) / `.RenCMA` (zip)
RenTS: per controller (Fanuc / Okuma / Siemens / Heidenhain) and language: `[MachineType]`, `[Toolsetting Type]`, `[Custom Macro]`
name + ID, `[MacroID]` (e.g. 9862), `[Properties]` (name, ID, datatype, default, range, output parameter `CM_B` ..., metafile, help),
`[Visibility]`, `[Enums]`, `[Post Section] TOOLSETTING_CUSTOMMACRO`. RenCM: XML `customMacros` (schema `Renishaw.Prod+.CustomMacros.
XMLSchema_V1`). RenCMA: zip of `.RenCM` + per-language `.RenCMT` + `.emf` pictures (7z l TouchTest.RenCMA). All readable as data.
### 3.6 Post processors `.RenPP` ("Encrypted")
MSI File table: `F-4007-5000-01.RenPP` (merge-module key Fanuc_Macro_Mode; byte-identical to "Haas Macro Mode Encrypted.RenPP", md5
d4012422...), `F-4007-5001-01` (Heidenhain_Macro_Mode, 913 158 B), `F-4007-5002-01` (Siemens_Macro_Mode, 594 983 B), "Okuma Macro Mode
Encrypted" (567 066), "Matrix Mill Turn Macro Mode Encrypted" (659 009), "Fanuc CNC Plugin Encrypted" (703 833), "Siemens 840d CNC
Plugin Encrypted" (332 142); installed to common/PROBEDATA/Post Processors. Format: line 1 `1`, line 2 = remaining byte count, then
`; Productivity+ PostVersion 9.99.999` in clear, then an obfuscated body; the obfuscation keeps line breaks, tabs, punctuation and
`{ }` layout (observed in the file text). **Not analysed and not decrypted** (NOTES.md: decrypting encrypted posts is out of scope).
The engine that reads them: PP_ncpNCPostProcessor (names the files) / PP_pstPostProcessor (interpreter classes); the decrypting
routine was not looked for.

## 4. Data flow (op dialog -> Renishaw program -> NCI -> MP post -> Renishaw post -> NC)

1. **Create / edit** (`probe_interface` -> RunProbeDialog / CProbeInterface::ShowProbingDialog @180018cd0): dialog 101 hosts Renishaw's
   pvwProgramViewer (statement tree) and pvwStatementViewer (properties); statement menu = mcproberes S 32791-32822: Measure Point / Line
   / Circle / Plane / 2D Corner / 3D Corner / Web Pocket, Constructed Point / Line / Circle / Plane, Inspection Cycle, Machine Update,
   G-Code Block, Probe Calibration, Tool Setting (Fanuc / Siemens / Okuma / Heidenhain menus: CMCProbeDlg::Add*ToolSettingMenuItems;
   types mcproberes S 134-148), Reporting, Custom Macro, If / Else If / Else, GoTo, Label; Select Point / Select Solid Edge Arc/Line
   (picks from the Mastercam model, CMCProbeDlg::DoCAMScalarPick). Renishaw's own statement list is larger (PPres S 101-181: Measured PCD /
   sphere, Constructed Angle / Distance, Print, Save, Subprogram, For, Find Artefact, Calibrate Radius / Offsets / Length, Scanned Arc /
   Line / Profile, ...); which of them the Mastercam menu can reach beyond the list above: NOT YET KNOWN. Each top-level statement = one
   Mastercam op (Ex1 / Ex2 op comments). Help: mcprobe.chm Probe_process_overview ("The operation is a snapshot of your model ...
   Updating your part model will not mark a probe operation dirty").
2. **Configure** (dialog 103 Probe Configuration): RenMF, NC file, custom macro path, probe database, approach distance, safety plane;
   paths under `common\PROBEDATA\` (mcprobe strings; MSI install dirs).
3. **Regenerate** -> NCI moves from the Renishaw statements (section 2).
4. **Save** -> the CProbeInterface archive (3.1).
5. **Post, stage 1 (Mastercam MP post).** mccore ProbeThunk::ProbeWriteHeader / OperationStart / Operation / Footer -> mcprobe
   WriteProbingHeader @18001b110 (l.18157), WriteNCOperationStart (l.17982), WriteProbeOperationData @18001ada0 (l.18041),
   WriteProbingTrailer: NCI records 1042 (0x412, probe start) / 1043 (0x413, end) and a 999 record followed by a `152 <text>` line (probe_start /
   probe_end / probe_header_line l.19181-19326; WriteProbingTrailer @18001b7c0 not read), and **1056 (0x420) comment records** `(PRB_PST <text> PRB_PST)` carrying, between tags
   PP_START_OF_PROG_HEADER_DATA / PP_END_..., PP_START_OF_PROBE_DB_DATA / PP_END_..., PP_START_OF_PROBING_OPERATION_DATA / PP_END_...,
   PP_START_OF_NC_OP / PP_END_OF_NC_OP, the same renMemoryStream text as the part (program header, probe DB, per-op "v25 / RENCDS"
   lines); lines over 250 characters are split into `(PRB_PSTC ... PRB_PSTC)` continuations (probe_nci_line l.19224). The .pst outputs
   them through `pcomment_probe$` (generic_haas_4x_mill.pst l.845: `scomm$, e$`; probe variables `sx_support_mc$ "1"`, `x_probe_opt$
   1022`, l.434-436; it calls probe_head$ / inhibit_probe$ / uninhibit_probe$ / uninhibit_eof_probe$). Shipped posts with these postblocks
   (grep of ~/mastercam-re/files): generic_haas_4x_mill.pst, generic_haas_3x_mill.pst1, generic_haas_vf_tr_series_5x3 (Haas only).
   **Decoded and ported (TEST-ONLY) 2026-12-02: formats/probe_post1.md** (record order, the 250-character split - first chunk 251,
   then 250 -, the MP engine's +0x1150 option word, probe comment lists and command variables; mp_cli --probe-stage1). The op data
   Mastercam writes is SaveOperation's re-serialised text, not the stored one (NOT DECODED, PRB-9); the CS manager lines are not in
   the part (NOT DECODED).
6. **Post, stage 2 (Probing Post Tool, dialog 102).** CheckForProbeInfo @180002a10 scans the NC file for `PRB_PST` (l.1745); if found,
   RunProbePostProcessDlg @180003380 -> CPostingEngine::PostProcess @180023910 (l.23913): ValidatePostOptions, ExtractCSandPrbDBInfo,
   InitialisePPSystem (cfgConfig + prgProgram + pdbProbeDatabase), LoadProbingProgram, InitialisePPPostProcessor (pstPostProcessor with the
   RenMF), CreateFinalNCFile (replaces each PP section by the Renishaw output), Strip / Join helpers; progress texts mcproberes S
   117-125, errors S 102-116, 126. Help: "click Process to create a modified NC file that contains probe data" (Probe_process_overview).
   The Renishaw post (PP_pstPostProcessor + PP_ncpNCPostProcessor) turns the program into macro code using the RenMF and the RenPP named
   in it.

## 5. The stored ops (oracles)

### 5.1 The 11 distinct ops (Ex1 5, Ex2 6; X9 parts, Mastercam samples, files dated 2015-05-15; the stored NCI path points to a CNC Software user folder)
| part | op | comment | "v25" N | RENCDS n | NCI moves | extra |
|---|---|---|---|---|---|---|
| Ex1 | 7 | Cycle1 | 4 | 724 | 44 | |
| Ex1 | 9 | Cycle3 | 2 | 517 | 18 | |
| Ex1 | 10 | Cycle4 | 2 | 665 | 12 | |
| Ex1 | 11 | Label2 | 1 | 40 | 1 (rapid to 250,250,250) | |
| Ex1 | 12 | Label4 | 1 | 41 | 1 | |
| Ex2 | 1 | Pick-up the top of part as Z zero | 4 | 738 | 40 | |
| Ex2 | 8 | Cycle3 | 2 | 663 | 18 | |
| Ex2 | 9 | Label1 | 1 | 39 | 1 | |
| Ex2 | 10 | Label2 | 1 | 41 | 1 | |
| Ex2 | 13 | Cycle4 | 1 | 438 | 15 | |
| Ex2 | 15 | Circle1.Diameter LT .75 | 1 | 297 | 1 | G-Code Block text "(MAKE SOME COFFEE)" |
Sources: tools/mcam_ops.py (comment, moves), work/probe/probe_blob.py (v25 / RENCDS), ~/mastercam-re/work/hst3d/scan.tsv (Ex2 in two
copies = the "12"; Ex1 was not in that scan). The statement trees (2026-12-02, `cam_cli PART probe`, section 13): Ex1 op 7 = Cycle1
(Point1), Update2, Cycle2a (WebPocket1a: 2 Side + 2 End), Update6; op 9 = Cycle3 (Plane1), Cycle6 (Report1 (Reference Plane1)); op 10 =
Cycle4 (Circle1), If (Then (Update5, Goto), Else (Goto)); ops 11 / 12 = Label; Ex2 op 1 = Cycle1 (Point1), Update1, Cycle2 (WebPocket1:
2 Side + 2 End), Update2; op 8 = Cycle3 (Plane1), If (Then (Update3, Goto)); ops 9 / 10 = Label; op 13 = Cycle4 (Circle1); op 15 = If
(Then (Update4, Goto), Else (GCodeBlock1)). Ex1 / Ex2 also hold other ops (Helix Bore, 2D HS, Contour) and the machine "Haas Renishaw Post" (part strings).
### 5.2 What the stored NCI shows (tools/mcam_walk.py / nci_decode.py)
- Moves: G0 with feed -2 (rapid) and G1 with "feed" 10.0 / 11.0 (Ex1 op 7 starts: G0 to (-66, 51, 50), G1 10.0 at the same point, G1
  11.0 down to Z 3 and Z 0.1). **Decoded 2026-12-02 (formats/probe_moves.md 1):** 10 / 11 / 12 are mcprobe's move codes per
  Renishaw toolpath element kind (10 positioning kinds 1 / 3, 11 protected / measure / backoff kinds 4 / 6 / 7 / 8, 12 kind 5), not
  feed rates; the measure moves end 0.1 short of the touch point (usage 2 overtravel -0.1, prg FUN_180136b20).
- No 1040-1043 / 1056 records in either part's stored NCI (codes counted: only -96..-2, 1002, 1011-1029, 20001-20019, 20800). The
  1040 / 1041 pair of the no-path branch (l.19080) is absent although the Label ops have one rapid; the X9 mcprobe.dll that wrote them may
  differ - NOT YET KNOWN.
### 5.3 Searches (2026-11-19)
- `RENCDS` (UTF-16) in every .mcam / .mcx* / .emcam under <mastercam-samples> (1460 files), <user-parts>,
  <windows>/Users/Public/Documents, <windows>/Program Files/mcamX9/common: only the four Ex1 / Ex2 copies
  (`work/probe/rencds_utf16.txt`). The internet scan has no opcode 150 (netscan/scan.tsv).
- NC files: no `PRB_PST`, `G65 P9xxx`, `P981x`, "Renishaw" or "Productivity" in <posts>/gcode (61 MB) or in the 31 NC-like
  files of the corpus. **No posted probing NC exists on this machine.**

## 6. Oracle strategy
- **Moves (phase 3):** the 11 stored NCI sections, after the RENCDS decode gives each op's statements. Same Renishaw version as 2017
  (section 1). 6 ops have moves (Ex1 7 / 9 / 10, Ex2 1 / 8 / 13), 5 have only the one rapid (Labels, the If op).
- **Part data (phase 1):** our reader must reproduce every stored op's text byte for byte on write-back (round trip), and decode ->
  re-encode RENCDS to the same string.
- **NC output (phases 4-5):** none on disk. Options (Q3): (a) the user posts Ex1 / Ex2 in Mastercam 2017 on Windows with Generic Haas 4X
  Mill + "Haas Macro Mode - Metric.RenMF" and keeps both the stage-1 NC (with PRB_PST lines, before Process) and the final NC - a new
  formats/windows_checklist.md item; (b) a Wine test-only harness (needs the user's permission; EG-2 covers estamp7 only): a small Win64
  program with the three assembly manifests and the VC2010 runtime, doing what mcprobe does (cfgConfig with Mastercam's product / version /
  OEM string as in InitPPConfiguration l.14310-14385, prgProgram load from the "v25 / RENCDS" text, pdbProbeDatabase, pstPostProcessor with
  the RenMF) on stage-1 NC text, writing the final NC. Inputs: the PRB_PST sections (or the part archive + our own stage-1 writer),
  RenMF, RenPP, RenPC, RenPD, RenTS. Feasibility under Wine (registration-free COM through activation contexts, ActiveX not needed for
  posting) is NOT YET KNOWN - not tried. (c) our own PE loader (tools/peloader, N-2) is a poor fit: 17 DLLs, COM / OLE automation /
  MFC100 - not recommended.
- Stage-1 (MP side) can be checked without Renishaw: our MP engine on the generic_haas_4x_mill.pst vs an (a)-type stage-1 NC.

## 7. Licensing / protection (out of scope, user 2026-10-13 - noted only)
- PP_secSecurityCtrl: Productivity+ activation (CsecActivationDlg, CsecSerialNumbersDlg, "Productivity+ Activation File Version",
  E_PRODPLUS_LICENSE_INVALID_* incl. BAD_HARDWARE_ID / EXPIRED / TAMPER10 / TAMPER20 / TIME_CHANGED, "Demo License", "Full License").
  Licence checks also in PP_prgProgram / pstPostProcessor / pvwProgViewer (`E_INT_MTA_INTERPRETER_INTERNAL_ERROR_LICENCE_NOT_VALID`,
  "Productivity+ 1 Year Demo", IsDemoPost, pvwDemoTimeoutManager).
- Mastercam's unlock: CProbeInterface::InitPPConfiguration @180015880 passes cfgConfig the product name "Mastercam Probing", version
  "2.1" and a hard-coded OEM licence string (mcprobe l.14362-14385; the string is in mcprobe.dll .rdata, deliberately not copied here);
  Configure_Registry @180013860 writes `String-APISecurityCode` under "Mastercam Probing V2.1" (l.13470 / 13527).
- **Port (reimplementing behaviour):** needs none of this - no check is reproduced, nothing is bypassed. **Except the RenPP rules**:
  reproducing the macro output exactly needs the content of the encrypted RenPP files, i.e. decrypting them (or porting the decryption
  routine) = bypassing a protection, not reimplementing behaviour. Flagged (Q1).
- **Wine oracle:** runs the vendor code unmodified with Mastercam's own OEM string, as Mastercam does (comparable to N11-5's tpiftools
  token); whether the Renishaw code then accepts it without an activation file: NOT YET KNOWN. The user should decide whether using that
  OEM string in a test harness is acceptable (Q4).
- GML_2.10 carries Renishaw's licence text ("Licensee shall not reverse engineer, decompile or modify the Product", clause 2.4, GML
  strings). Noted for the user; not a technical blocker.

## 8. Phased plan (rough effort in agent-days; D = decodable now, B = blocked on a decision)
| Phase | Content | Decodable? | Effort |
|---|---|---|---|
| 0 Tooling | Ghidra projects for PP_prgProgram, PP_pstPostProcessor, PP_ncpNCPostProcessor, PP_pdbProbeDatabase, PP_FileUtilities, PP_prsParser (+ OOMaths / RubyOffset / GML exports); a type-library reader (MSFT format) giving every Renishaw interface's methods and vtable slots (the TYPELIB resources, e.g. IprgProgram / IprgStatement / IrenStream / IpdbProbeDatabase names in PP_prgProgram's typelib); RTTI class map. | D | 2-3 |
| 1 Part data | Reader / writer of the CProbeInterface archive; RENCDS decode / encode (CppuCompressor in PP_prgProgram) and the "v25" statement serialisation -> statement tree with property values; RenPD / RenPC / RenMF / RenTS / RenCM(A) readers. Show probe ops (name, statements) in the Toolpaths manager; round-trip save. | D, unless RENCDS turns out keyed (then Q1 applies) | 4-8 |
| 2 mcprobe port | Op life cycle (probe_interface, new / edit / delete / move / renumber ops, attach / import 104), BNCIProbe / make_path / AddToolpathToMastercam -> NCI, WCS update, probe tool from the probe DB, Configure dialog 103. | D | 5-8 |
| 3 Renishaw cycle moves | The IprgStatement path generation for each statement type (PP_prgProgram, GML / OOMaths, RubyOffset for scans). Start with what the 11 ops use. Oracle 5.2. **2026-12-02: the 11 ops' statement types ported (viewer/probe_moves.c, formats/probe_moves.md), 11 / 11 MATCH.** | D (large, no symbols) | 15-40 (subset) |
| 4 Stage-1 post (DONE as TEST-ONLY 2026-12-02, probe_post1.md; UNVERIFIED) | mcpost probe paths in our MP engine (PostSupportsProbe, CommentProbeOutput, 1040-1043 / 1056, probe_head$ / inhibit_probe$ ...), mcprobe WriteProbingHeader / OperationData / Trailer. | D | 4-6 |
| 5 Renishaw post | CPostingEngine (extract, CreateFinalNCFile, strip / join) - D, 3-5. The Renishaw interpreter (PP_pstPostProcessor + prsParser + ncpNCPostProcessor + program execution in PP_prgProgram) - D as code, 20-40. **Its rules (RenPP) - B (Q1).** Without them the interpreter produces nothing exact. | D / **B** | 25-45 |
| 6 UI | Probing dialog 101 = Renishaw's program / statement viewers + property collection (PP_pvwProgViewer, PP_prpPropCollection; PPres 40 dialogs, 3342 strings, 622 metafiles), Post Tool 102, Configuration 103. | D | 15-30 |
| 7 Tool setting / custom macros | RenTS / RenCM statements and their macro sections (post side again needs RenPP). | D / B | 5-10 |
| (x) prob2spl | The independent "Machine Probe to Points" C-hook (35 KB code). | D | 1-2 |
Total roughly 70-150 agent-days; phases 1-2 and 4 give a usable read / regenerate / stage-1 path without touching the RenPP question.

## 9. Open questions for the user (each with a recommendation)
**Answered 2026-11-19 (user_decisions.md PRB-2..PRB-5):** Q1 (a) - port up to stage-1 NC, RenPP out of scope; Q2 as recommended; Q3 (a) =
windows_checklist.md 15 and (b) Wine test-only harness allowed; Q4 yes (key read at run time from the user's mcprobe.dll, never in git /
logs / docs); Q5, Q6 as recommended; Q7 - Renishaw DLLs may be decompiled (user's call), no licence / activation work ever ported.
Work continues on branch probe-port (section 11).
**PRB-5 (later the same day) replaces the Q1 answer:** decrypting the .RenPP files is in scope, through a local-only module that never
enters git (section 12); the port may go to the final Renishaw macro output.

- **Q1 Encrypted RenPP post rules.** Exact macro output needs the content of the "... Encrypted.RenPP" files; decrypting posts is out of
  scope (NOTES.md), and porting the decryption routine is the same thing. Options: (a) keep it out of scope: port up to stage 1 (NC with
  the PRB_PST sections, as Mastercam's own post writes before "Process") and stop there; (b) the user obtains unencrypted posts from
  Renishaw / supplies their own; (c) the user explicitly extends scope to decrypting the RenPP files. **Recommended: (a) now**, decide (b) /
  (c) after phases 1-4; it keeps the project's standing rule and every earlier phase is useful either way.
- **Q2 Scope order.** **Recommended:** phases 0 -> 1 -> 2 -> 4 first (read, show, regenerate, save probe ops; stage-1 post), then phase 3
  for the cycles the 11 ops use, then UI (6); phase 5's interpreter only after Q1.
- **Q3 NC oracle.** **Recommended (a):** a windows_checklist item - post Ex1 / Ex2 on the Windows PC (Generic Haas 4X Mill, Haas Macro Mode
  Metric RenMF), keep the stage-1 NC and the final NC. Add (b) Wine only if the user extends EG-2's "testing only" permission to the
  Renishaw DLLs.
- **Q4 Wine harness with Mastercam's OEM string.** If Q3 (b) is allowed: may the harness pass mcprobe's hard-coded "Mastercam Probing"
  OEM licence string to cfgConfig, exactly as mcprobe does (nothing patched)? **Recommended: yes, test-only, the string read from the
  user's own mcprobe.dll at run time, never stored in git** - same footing as N11-5.
- **Q5 Probe-enabled post.** Only the Haas generic posts (4X mill, 3X mill, VF TR 5X) have the probe postblocks. **Recommended:** use generic_haas_4x_mill.pst as the
  reference post for stage 1; other machines need the user's own probe-enabled .pst.
- **Q6 prob2spl.** **Recommended:** a separate small item (not part of the Renishaw work), after phase 2.
- **Q7 Renishaw's EULA text in GML** (no reverse engineering). **Recommended:** the user's call; the survey only notes it.

## 10. Scratch files (not in git; `~/mastercam-re/work/probe/`)
`dump/mcprobe_all.c`, `dump/prob2spl_all.c` (Ghidra), `gh/` (project), `mcprobe_exports.txt`, `mcprobe_strings.txt`,
`core_manifest_summary.txt`, `cocreate.txt`, `dll_summary.tsv`, `msi_files.tsv` (+ `msi_probe_files.py`), `res/` (dialogs / strings of
mcproberes, prob2splres, PP_resResources_EN), `tlb/` (TYPELIB resources of 4 PP DLLs), `chm/` (mcprobe.chm extracted), `rencma/`,
`parts/` (Ex1 / Ex2 copies), `ex1_nci.txt` / `ex2_nci.txt`, `probe_blob.py`, `rencds_*.txt`.
Re-dump: `analyzeHeadless ~/mastercam-re/work/probe/gh probe -process mcprobe.dll -noanalysis -readOnly -scriptPath tools/ghidra_scripts
-postScript DumpDecomp.java OUT.c REGEX` (under `flock ~/mastercam-re/ghidra.lock`, `systemd-run --user --scope -p MemoryMax=4G`,
GHIDRA_MAXMEM=2500M).

## 13. Wine oracle harness (TEST ONLY; PRB-3 (b), PRB-4; branch probe-wine, 2026-12-02)
Runs the vendor Renishaw Productivity+ 2.1.0.26 DLLs, unmodified, under Wine the way mcprobe.dll drives them, to produce oracles
(moves, and later final NC) for the port. Nothing here is shipped or called by apprenticeCAM. Code: `tools/probe_wine/`.

### 13.1 Feasibility (result: works)
- Wine 64-bit is installed. A dedicated prefix `~/mastercam-re/work/probe/wineprefix` (graphics driver `null`, no crash debugger, no
  DISPLAY / WAYLAND_DISPLAY in the environment: nothing is ever shown). Wine does not start under `ulimit -v` (the preloader fails), so
  every Wine process runs in `systemd-run --user --scope -p MemoryMax=3G -p MemorySwapMax=0` plus `timeout` (env.sh `pw_run`), as EG-2.
- DLLs / manifests / runtime from the Mastercam 2017 installer's MSI-keyed files in `~/mastercam-re/files` (setup.sh): PP_*.dll,
  OOMaths_vc2010, RubyOffset, GML (renamed GML_2.10.1.11273.dll as the OOMaths manifest names it), the three assembly manifests
  (Renishaw.ProdPlus.Core / CoreRes / OOMaths 2.1.0.26), VC2010 x64 runtime (F_CENTRAL_*_x64: msvcr100, msvcp100, atl100, mfc100(u),
  mfcm100(u), mfc100enu; `n` overrides). PROBEDATA (RenMF / RenPP / RenPD / RenPC / macros) copied from the user's shared Mcam2017 folder
  into the prefix's `C:\Users\Public\Documents\shared Mcam2017\common\PROBEDATA` (the folder Configure_Registry points at).
- Registration-free COM: the harness calls CreateActCtxW on the user's **mcprobe.dll** (resource id 2 = its manifest, which depends on
  the three assemblies), assembly directory = the app folder, and activates it, exactly as mcprobe's GetModuleActCtx. No registry COM
  entries are made.
- **Licence gate, found and passed without any change:** prgProgram's CoCreateInstance first returned E_ACCESSDENIED 0x80070005.
  CprgProgram::FinalConstruct (FUN_1800b5980, prgProgram.cpp) -> FUN_1800b11a0 -> FUN_1800aed50 -> FUN_1800aa440(0, 9999, 0x238c); a
  status other than 0x78 gives 0x80070005. Cause under Wine: the prefix had no `C:\ProgramData` (GML keeps `C:\ProgramData\GML\GML.ini`
  there). Every Windows has that folder; setup.sh creates it (environment fidelity). With it the check passes with Mastercam's own
  configuration (13.2). Nothing is patched, skipped or emulated; no activation file is used.
- The OEM licence string is read at run time from the user's mcprobe.dll (the one NUL-preceded `"Mastercam, "` string in .rdata), passed
  to IcfgConfig::SetAPILicense as InitPPConfiguration does, and zeroed after use. It is in no file of the repo / logs / outputs:
  `run.sh` runs `oem_guard.py` (ASCII, UTF-16LE and key-part search) over every log and output after each run (rc 9 on a hit).

### 13.2 What the harness does (each step = an mcprobe function; mcprobe l.N = dump/mcprobe_all.c)
1. Configure_Registry @180013860 (l.13470 ff.): HKCU `Software\CNC Software, Inc.\Mastercam 2017\Mastercam Probing V2.1\Configuration`
   keys (shared folder, DAT "1.0" / "25.0", database version "2.1"), metric or `--inch`.
2. InitPPConfiguration @180015880 (l.14310-14385): cfgConfig SetSystemKey, SetApplicationName "Mastercam Probing", SetApplicationVersion,
   SetAPILicense (OEM string), SetAPIMultiAxisLevel.
3. InitialiseProbingProgram / InitAndLoadPrbDB @180015530 (l.14164): prgProgram, pdbProbeDatabase Initialise(catalogue), prg Initialise,
   AttachProbeDatabase, UnitMode, InitialiseCustomMacros.
4. Serialize load (CProbeInterface::Serialize): tx(1) NewProgram tx-end; UpdateWcs; per op ClearStream, WriteString(text), tx(3),
   SetCurrentOperationNum(id), LoadOperation(stream, upgradeLog, -1, &ok); then the database bytes to a temp file + LoadDatabase.
5. UpdateWcs: one Renishaw coordinate system per Mastercam plane of the part (name, origin, matrix, work offset) from `ARCHIVE.planes`.
   Identity planes are exact; for rotated planes fixMatrix / FUN_18001c120 are not decoded, so they are passed as stored and flagged
   `approx` in the log (none of the 11 ops' paths depends on one). Active WCS = TOP (option `--wcs NAME`).
6. make_path @l.19080 (BNCIProbe): top-level statements by GetNextStatement(-2, prev, 3), ValidateStatement each,
   GenerateStatementToolpathRecursive (children GetNextStatement(id, prev, 1)), GenerateToolPath(toolpath, points, usage 2 =
   visualisation); AddToolpathToMastercam (l.12801) turns the 0x198-byte toolpath records into NCI points (13.3).
7. SaveOperation (IprgProgram +0x100) of each op back to text (`opN.saved.txt`).

### 13.3 Output format `opN.moves` (v1; read by probe-moves)
One line per item, space separated, numbers `%.15g`:
```
# probe_wine moves v1 op=N
S depth id typehex name          statement (depth 0 = top level)
I type TYPENAME x y z            one raw toolpath record (EprgToolpathItem at +0x104, xyz at +0x128)
H x y z 0 sof                    WriteOpHeader start point (SToolGenInfo first point)
M x y z feed G0|G1               one NCI point as AddToolpathToMastercam writes it
E text                           invalid statement / error (GetStatementErrorBasic)
N no path ...                    no point written: mcprobe's no-path branch (1040, rapid to the op's own point, 1041)
```
`M` = the moves to compare: types 1 / 3 (safety plane / retract) -> `G0` feed -2 when Z rises, then `G1` feed 10 to the new XY at the
same Z; type 2 -> `G0` to the new Z; types 4 / 6 / 7 / 8 -> `G1` feed 11; type 5 (circular) -> `G1` feed 12; 0x1c = ACTIVATE_WCS (no
point). So the "feeds" 10 / 11 of 5.2 are mcprobe's markers for "move to position" / "probing move", not feed rates.
Also written: `opN.raw` (each 0x198-byte record in hex), `opN.saved.txt` (SaveOperation text), `probedb.RenPD`, and `OUTDIR.log`.

### 13.4 Running it
```
tools/probe_wine/setup.sh                                  # once: prefix + app folder (~/mastercam-re/work/probe/wine/app)
tools/probe_wine/build.sh                                  # mingw-w64 -> probe_wine.exe in the app folder
tools/probe_wine/make_input.py PART IN.archive [--op ID] [--set OP:STMT:PROPID=VALUE]
tools/probe_wine/run.sh paths IN.archive OUTDIR            # -> OUTDIR/opN.moves ..., OUTDIR.log, OEM guard
tools/probe_wine/run.sh stage1 IN.archive STAGE1.nc        # minimal stage-1 NC (13.7)
tools/probe_wine/run.sh post STAGE1.nc "Haas Macro Mode - Metric.RenMF" FINAL.nc   # Renishaw post (13.7)
tools/probe_wine/compare_nci.py PART OUTDIR [--tol T]      # vs the part's stored NCI
```
Outputs go to `~/mastercam-re/work/probe/oracle/` (not in git); the 11 stored ops' `.moves` (small, no key material, not
RenPP-derived) are also in `tools/tests/golden/probe/ex{1,2}/` for probe-moves. `WINEPREFIX=...` overrides the prefix (env.sh); runs in one prefix
may overlap (run.sh waits for the wineserver with `-w`, never `-k`, which would kill another run).

### 13.5 Result: the 11 stored ops (2026-12-02)
`compare_nci.py --tol 1e-12` (G0 / G1 x y z feed, in order):

| Part | Op | Name | stored | Wine | |
|---|---|---|---|---|---|
| Ex1 | 7 | Cycle1 | 44 | 44 | identical |
| Ex1 | 9 | Cycle3 | 18 | 18 | identical |
| Ex1 | 10 | Cycle4 | 12 | 12 | identical |
| Ex1 | 11 | Label2 | 1 | 0 | no path in both (stored = the one rapid to (250, 250, 250) of the no-path branch) |
| Ex1 | 12 | Label4 | 1 | 0 | no path in both |
| Ex2 | 1 | Pick-up the top of part as Z zero | 40 | 40 | identical |
| Ex2 | 8 | Cycle3 | 18 | 18 | identical |
| Ex2 | 9 | Label1 | 1 | 0 | no path in both |
| Ex2 | 10 | Label2 | 1 | 0 | no path in both |
| Ex2 | 13 | Cycle4 | 15 | 15 | identical |
| Ex2 | 15 | Circle1.Diameter LT .75 | 1 | 0 | no path in both |

All 6 ops with moves (137 points) are bit-identical; the 5 others have no path in Renishaw's output either. This proves the harness
reproduces Mastercam 2017's stored probe NCI and can produce new move oracles (13.6). SaveOperation re-writes every op as `v26` (the
stored text is `v25`); the decoded statements differ only in that header line (2 diff lines per op): the upgrade log of LoadOperation.

### 13.6 Limits
- Rotated planes approximate (13.2 step 5); the WCS / plane order of GetPlanes is not decoded (planes in file order).
- UpdateWcs(true) (WriteProbingHeader) takes the base axes from the active machine's linear axes; the harness has no machine
  and uses UpdateWcs(false)'s TOP base, identical for a machine with X / Y / Z axes (every Mastercam mill default).

### 13.7 Renishaw post: `stage1` and `post` (task (c))
- `stage1` writes the stage-1 NC that Mastercam's MP post would write for the probe records, **minimal and hand-built**: only the
  `(PRB_PST ... PRB_PST)` lines, in the order and with the content of WriteProbingHeader (unit line, IprgCSManager::Save,
  IpdbProbeDatabase::SaveToStream), WriteProbeOperationData per op (SaveOperation; archive order) and WriteProbingTrailer, split by
  probe_nci_line's 250-character rule. No MP output (program start, tool change, the 1042 / 1043 / 999 records, other ops) - the
  Renishaw post copies lines without PRB_PST unchanged, so they cannot change its output; a real stage-1 NC (windows_checklist 15)
  would only add those lines around it.
- `post` re-implements CPostingEngine as RunProbePostProcessDlg runs it (JoinContinuedLines, then PostProcess: ExtractCSandPrbDBInfo,
  InitialisePPSystem, LoadProbingProgram, InitialisePPPostProcessor, CreateFinalNCFile, UpdateBlockNumbers, copy over the NC file);
  each step cites its mcprobe function / line in probe_wine.cpp. mcprobe.dll itself cannot be loaded (it imports Mastercam's core).
  All Renishaw work (program load, ValidateAndGenerateScopingMap, PostHeader / PostOperation / PostGCodeStart / End / PostFooter,
  UpdateBlockNumbers) is the vendor code. The RMF names the encrypted RenPP; Renishaw reads it itself - the harness never touches it.
- **Licence:** no refusal. GetIsDemoPost = 0; ValidateAndGenerateScopingMap "Validation Successful"; Renishaw reports 0 errors /
  0 warnings. Needed for fidelity (not bypasses): MSXML6 registered in the prefix (CustomMacrosEx_LoadFromFolder CoCreates
  XMLSchemaCache60; the first setup.sh ran wineboot under the atl100=n override, which left Wine's own COM classes unregistered -
  setup.sh now re-runs `wineboot -u` without it).
- Wine quirk: releasing the post objects / a normal exit blocks (a worker thread), so the harness ends with TerminateProcess after
  every file is closed. (Before MSXML6 / Wine's classes were registered, some Renishaw code also failed to CoCreate cfgConfig -
  "class not registered"; with the re-registered prefix that is gone: 0 such messages in both posts.)
- Results (2026-12-02, "Haas Macro Mode - Metric.RenMF", metric): Ex1 2314 lines, Ex2 2093 lines, each post 8 s; PostHeader /
  every PostOperation / PostFooter result 1, UpdateBlockNumbers success (ops asked for renumbering), Renishaw errors 0 / warnings 0.
  Files: `~/mastercam-re/work/probe/oracle/ex{1,2}_stage1.nc`, `ex{1,2}_final.nc` (+ `.log`). **Not in git:** the final NC
  carries the macro subprograms the encrypted RenPP generates (PRB-5: RenPP-derived content stays local). Spot check: Ex1 op 7's
  first probe moves (`G65P2002X-66.Y51.Z50.`, ...) are the stored NCI points of 13.5.
- Output: the final NC replaces the stage-1 sections: `#149=0 (RENPROGSTART)` header, per G-code section `(_RENGCODE_START00nn)` /
  `(_RENGCODE_END)`, per probe op `(PRODPLUS_BEGIN)` ... `(PRODPLUS_END00nn)` with the G65 P20xx macro calls, and the footer
  appends the macro subprograms (O2001 ... ) the program uses. Operation numbers count NC sections and probe sections together
  (op 1 = the first NC section, 2 = the first probe op, ...) as LoadProbingProgram / CreateFinalNCFile do.

- Guard list: `tools/probe_wine/make_local_secrets.sh [REPO]` writes the OEM string (read from the user's mcprobe.dll, never printed)
  to `REPO/local/secrets.txt` (mode 600) for tools/export_public.sh; it refuses unless `local/` is git-ignored (`/local/` added to
  .gitignore on probe-wine).

### 13.8 Edited statements: `make_input.py --set` (task (d))
`--set OP:STMT:PROPID=VALUE` (repeatable) rewrites one property token of one statement and re-encodes the RENCDS line; the edited op
then goes through `paths` / `stage1` / `post` like a stored one. Checked: Ex1 op 7 `Point1` property 0x7 (`-66;51;0` -> `-60;45;0`):
Renishaw loads it (success 1) and the moves change from the 3rd point on (the touch now runs along the new direction), i.e. the
oracle answers for statements that exist in no stored part. Property ids / meanings: probe.md 3.1.1 and the probe-props work.
## 14. The C reader / writer (viewer/probe_data.c, 2026-12-02, branch probe-props)
Port of tools/probe_data.py; API in viewer/probe_data.h (kept stable for the probe-moves / probe-post1 branches).
- **Input:** mcam_load keeps the first PROBE_DATA_ID record (ASSOC subtype 34; read only with its selection bit on, as every ASSOC
  record) as `McamFile.probe_body / probe_n / probe_idn` (body = ent +0x68). Nothing else in mcam_load depends on probe_data.c.
- **prb_archive_parse(body, n, &PrbArchive)**: count + per op {op_id, byte_len, UTF-16LE text} + probe DB + rest (3.1). Each op text
  -> `PrbOp` (version + the 4 `%X` fields of line 1: [0] = number of top-level statements) and its CRLF lines (`PrbLine`); a RENCDS line
  is decoded (prb_rencds_decode: FiveBitUnEncode + zlib inflate) and parsed into a statement tree (`PrbStatement`: unit mode, type, id,
  +0x48, name, extras, children; `PrbProp` per property token: id, bits, edit flags, type, raw value, decoded value - number, x;y;z,
  enum / long, unescaped string, `PrbTolerance` - and the class registration: parent, name id, registered type). Strings are UTF-8.
- **prb_archive_build(&PrbArchive)**: the record body from the tree - statement text rebuilt (FUN_18004b890 / FUN_1801deaa0 formats),
  re-deflated (zlib level -1, window 15, memLevel 8, strategy 0 = FUN_180234490; the system zlib) and FiveBitEncoded (FUN_1802141d0).
  Property values are written from their stored text (`raw`); prb_number / prb_tolerance_build re-format numbers / tolerances as the
  DLLs do (`%g` with msvcr100's 3-digit exponent - no stored value has an exponent).
- **Table** viewer/probe_props_tab.inc (generated, tools/probe_props_c.py): per class the registrations {type, id, parent, name id,
  data type} with the helper call site, and the enum items {type, id, value, name id}; prb_prop_reg, prb_type_class, prb_enum_*.
  prb_prop_unit: the unit rule of 3.1.2 (FUN_18004be20 + the NoUnitConvert list). Names (PP_resResources_EN) are loaded at run time
  by prb_names_load ($PROBE_STRINGS or ~/mastercam-re/work/probe/res/ppres_en_strings.tsv, tools/pe_strings.py of the user's DLL).
- **Dumps:** prb_dump_op (statement tree, with properties: name, type, value, unit, hidden / read-only); `cam_cli PART probe [--props]`;
  the app step `probedump[:props]` (core_ui cui_ops.c probe_dump: each Probe op's Toolpaths manager row + its tree).
- **Test** tools/tests/probe_data_test.sh (C binary probe_data_test.c + mcam_load): on Ex1 / Ex2 - 2 / 2 records rebuild byte-identical
  from the tree, 11 / 11 RENCDS lines re-encode identical, 11 / 11 statement texts and 53 / 53 property lines (statements + probe DB)
  rebuild identical, 263 / 263 numbers re-format identical, 122 / 122 tolerances rebuild identical, 610 / 610 properties registered
  by their class with the same type (46 unnamed, all hidden), 179 / 179 ENUM values among the class's items, 11 / 11 v-line counts =
  top-level statements; then the C tree (`--canon`) == tools/probe_data.py --canon (661 lines).
- **In the app (phase 2 start):** a Probe op's Toolpaths manager row is InitTvOpText's as for every op (`N - Probe - [WCS: ..] -
  [Tplane: ..] - comment`; op_has_no_view (mccore @1800c58e0) is false for opcode 150). The comment is the op record's own: mcprobe
  RunProbeDialog @180003080 (l.2118) and probe_interface @180003940 (l.2651) set it after the Probing dialog's OK to
  CProbeInterface::GetOperationComment @1800151f0 = IprgProgram::SetCurrentOperationNum(op) + GetNextStatement(-2, -1, 2) (the first
  top-level statement) + IprgStatement::GetName (slot 3) - so the stored comment is what Mastercam shows; our tree shows it unchanged
  (Ex2 op 15's comment is the If's condition text: CprgCtrlIfStatement's GetName is not decoded, the comment is not recomputed here).
  The stored NCI moves are displayed / backplotted as before (generic op path). Mastercam shows the statements only inside the
  Probing dialog 101 (Renishaw's ActiveX viewers): NOT PORTED (phase 6); regeneration (BNCIProbe / make_path, Renishaw path generation)
  is phase 3.
- **Not decoded / left:** the +0x48 field of the long header form; the probe DB text's field meanings (3.2) beyond the token syntax;
  the 19 inline AddEnumItem functions; CprgCtrlIfStatement::GetName; the v26 format a 2017 re-save writes.

## 15. Regenerate, edit, new op in the app (branch probe-ui, 2026-12-02)

### 15.1 Regenerate (phase A): the op's whole NCI section
Mastercam: Regenerate -> mccore bnci_regenerate (-2 sos ... -3 eos frame) -> ProbeThunk::BNCIProbe -> mcprobe BNCIProbe @1800028c0 ->
CProbeInterface::make_path @18001c400 (mcprobe l.18974). make_path walks the op's top-level statements (Renishaw GenerateToolPath,
viewer/probe_moves.c) and writes:
- with moves: AddToolpathToMastercam @180012bc0 (l.12801) calls WriteOpHeader @18001ad10 (l.18006) once before its first point =
  bnci_wr_sof(op, the SToolGenInfo point); then each point through mccore wr_nci_3d_pt @1808ce600 -> ll_lin_move @1808ca690 ->
  bnci_wr_lin(gcode, zeroed ent, cc 0, feed code, p, 0) (decomp: work/probe/dump/core_wr3d.c, core_llmove.c). No tolerance filter.
- no path (l.19080-19087): bnci_wr_1005(op, 0x410, "") = one **1040** record, WriteOpHeader at home (op +0x870 = OP_ID record +0x8d8),
  bnci_wr_lin(0, zeroed ent, 0, -2.0, home, 0), bnci_wr_1005(op, 0x411, "") = one **1041** record (lathe_nci_records.md: hidden-path
  markers). Both writers are gated by GetProdEnableBits() & 6 == 0 (Mill / Design bits).
Port: viewer/probe_nci.c probe_regen_section = probe_regen.c's moves (pmv_op_moves2 reports the no-path branch) written by
nci_write.c nciw_probe_section on the op's own OP_ID record (sos / sof / eos are the nci_writer.md writers). In the app: Regenerate
of a stored Probe op (core_ui cui_dirty.c probe_regen_index: the job is a probe job, done in regen_finish) replaces the op's section
(mcam_op_set_nci, Op.nci_regen = 1: the save writes the section and leaves the record's +0x148 / +0xfc as read). A statement type /
branch probe_moves.c does not decode refuses (the op stays dirty, its stored section kept, the message names it).

### 15.2 Oracle: the stored sections (`cam_cli PART probe-nci ID|all`, tools/tests/probe_nci_test.sh)
Record by record against each op's stored section (not compared: +0x10 file offsets beyond the shift of records ours adds; -2 +0x24 /
-3 +0x1c time stamps). Result, all 11 ops of Ex1 / Ex2 (tools/tests/probe/probe_nci.expected): **not byte-identical**; every
difference is a writer-version difference, measured:
- **The stored sections were written by an older Mastercam, not by X9 / 2017.** 1013 +0x52 (the tool library path, op +0x3ae) is
  `...mcamx8\MILL\TOOLS\LOLLIPOP.mcx-8` in every stored section while the op records (and so ours) hold `...mcamx9\...mcx-9`; 1016
  +0x64 is 0 and +0x78 holds stale text in the stored sections, where the 2017 writer puts the op id (nci_writer.md 3).
- **Motion records**: 103 / 103 equal for Point / Plane / Web-Pocket ops and the no-path rapids; the circle ops (Ex1 op 10, Ex2 op
  13) differ in the last 1 - 4 bits of the circle points (17 records). Renishaw 2.1.0.26 itself (the Wine oracle, section 13, raw
  toolpath records +0x128 of `opN.raw`) computes exactly **our** bits: 141 / 141 Renishaw-computed motion points of the 11 ops are
  bit-identical to Renishaw 2017's (13.5's "bit-identical" was `--tol 1e-12`; at the bit level the stored circle points come from an
  older Renishaw).
- 20004 / 20006 / 20007: the X9-era layout of the tool records (nci_writer.md 6: 0 / 205 also for every other op type); 20020 / 20021:
  2017 records the older writers do not write.
- **1040 / 1041**: ours writes them for the 5 no-path ops (make_path l.19080-19087, and X9's MCProbe.dll make_path, asm
  0x18001becc..0x18001bf85, writes them too); the stored sections lack them. Why: NOT DECODED - consistent with the older writer
  above (no X8 mcprobe.dll here to read). Mastercam parts do keep 1040 records (1 of 1460 corpus parts, a lathe part). The port
  follows the 2017 code (PRB-12 records the difference for the user).

### 15.3 Edit (phase B): the Probing dialog (mcproberes dialog 101)
(2026-12-16: the panes, editors, toolbars and menus are decoded and ported: formats/probe_dialog.md replaces what is said here about them.)
Mastercam: Toolpaths manager edit of a Probe op -> RunProbeDialog @180003080 (l.2036) -> CProbeInterface::ShowProbingDialog
@180018cd0 (l.16541: the program's current operation set, CMCProbeDlg FUN_1800046c0, DoModal); OK: op +6 comment =
GetOperationComment @1800151f0 (the first top-level statement's name), operation_manager 5 / 2, then the regeneration (15.1).
Scenes (stockplanes suite, the sample copied in when it is here): prb_regen, prb_edit, prb_edit_cancel, prb_edit_wp.
Port: core_ui cui_probe.c (model, app steps `probedlg:N` (N = op index + 1), `pdsel:ROW`, `pdset:PROPHEX=VALUE`, `pdok`, `pdcancel`,
`pddump`) + viewer-qt/src/probedlg.cpp (layout from dialog 101: tree 1001 at 7,32 240x238, grid 1002 at 265,32 173x107, help pane
1003 at 266,147 172x97, OK / Cancel / Apply / Help at y 252). What Renishaw's ActiveX controls draw (pvwProgramViewer /
pvwStatementViewer: icons, columns, ordering, value display, in-place editors, context menus, the help text) is NOT DECODED: ours
(marked in probedlg.cpp) shows the statements by name in program order and each statement's visible properties (token bit 1) under
their registered parent's name, names from PP_resResources_EN at run time (prb_names_load; PRB-7), ids without the local strings.
Editable: LINEAR / DOUBLE / ANGLE / LONG / ENUM / POSITION values whose token is visible and not saved read-only (bit 2);
the value is written as PP_prpPropCollection writes it (probe_data.c prb_prop_set: FUN_18001ad20 precision 4, ENUM "%x", POSITION
"%s;%s;%s"). Read-only here: TOLERANCE / string / the other types, hidden or read-only tokens. Renishaw's dialog-time property handlers
(CprgStatement vtable slot 55: e.g. a Circle's measurement type unlocking its arc angles, the Cycle's standoff -> backoff copy) are NOT
DECODED: a property the stored state keeps read-only stays read-only even after the edit that would unlock it in Renishaw's dialog.
OK writes the op's program back (prb_archive_build: RENCDS re-encoded; the op text keeps the stored "v25" lines, PRB-9), sets the
comment, regenerates. Apply / Help / the toolbars (statement insert, phase C) are disabled / left out.
**Oracle** (tools/tests/probe_edit_test.sh, cases tools/tests/probe_wine_cases.txt; `cam_cli PART probe-edit OUT --op ID --set
OP:STMT:PROPHEX=VALUE` runs prb_prop_set as the dialog does): of the 42 Wine cases 22 are edits the port allows; 22 / 22 archives are
byte-identical to tools/probe_wine/make_input.py's, and with `--run` (the Wine harness on **our** archives, a copy of the prefix,
2026-12-02, outputs in ~/mastercam-re/work/probe/oracle/edit) our moves == Renishaw's in **22 / 22** fresh runs (Cycle 1, Point 2,
Plane 3, Circle 9, Web-Pocket 7; 28 property edits of 16 distinct properties; max |dxyz| 4.5e-13). The other 20 are refused: they set a property
that is hidden / read-only in the stored state (the unlock is a slot-55 handler, NOT DECODED). (probe_wine_cases.sh's `eval "set -- $rest"`
cut a position value "x;y;z" at its first ';' on `--run`; fixed 2026-12-02 (no eval, as probe_edit_test.sh). Re-run with the fix:
pg_grid / pc_circ / pg_tilt / pc_z8 MATCH (74 / 38 / 39 / 50 moves, max |dxyz| 2.6e-13) and their archives are byte-identical to
the ones already in the cases folder - those had been made without the bug, so f935f97c's 42 / 42 stands.)
**Saved text** (step 5 of probe_edit_test.sh, report only; tools/tests/probe_savecmp.py): our archive's op text vs Renishaw's
SaveOperation text of the same run, after RENCDS decoding, the v25 / v26 line left out (PRB-9) and statement ids renumbered in order
(a one-op archive is loaded with ids 1..n: Ex2 op 13 / Ex1 op 9 unedited are identical after that, `paths` on one-op archives,
2026-12-02). **7 / 22 identical**; the 15 others differ only in property tokens Renishaw's slot-55 handlers change after the edit:
the visible bit of dependent properties (Circle 0x3 / 0x4 / 0x6 / 0x7 / 0x1e, Plane 0x15 / 0x16, Update 0x10 / 0x12, Web-Pocket
0x10 / 0x1c / 0xa) and two derived values (cyc_a: Cycle 0x2 23 -> 25 after 0x1 = 5; wp_ends1: End 0x87 31 -> 30 after the
Web-Pocket's 0x12 = 1; also Update 0x10 / 0x12 values in pt_side). So the record we would write after an edit is **not** the one
Renishaw (and so Mastercam) writes - PRB-13 stays as it is; the moves are unaffected (22 / 22). The dialog likewise keeps the stored
visibility after an edit (Renishaw's shows / hides those properties).

### 15.4 New Probe op (phase C) and save (phase D)
New op (Toolpaths > Utilities > Probe, live since 2026-12-16: probe_newop.md): Mastercam's path is probe_interface @180003940 (l.2560-2650):
init_operation(0x96), the op's tool = the main tool slot op +0x544 from the internal tool system, else CProbeInterface::ShowToolDialog
@180019050; operation_manager 2; edit_operation -> the Probing dialog on an empty program; the comment; bnci_regenerate, the op deleted
when that fails. NOT DECODED / not ported: the new op record's defaults for opcode 150, ShowToolDialog's probe tool selection, the
statement insert commands (CMCProbeDlg toolbar 32791-32822) and above all each statement class's **default property values** (the
class init functions of probe_props_tab.inc register ids / types only) and the dialog-time handlers. Without them no new op can be
made, edited and generated end to end, so the menu item stays disabled. What was decoded since: 15.5.
Save: the regenerated section of a stored op is written (Op.nci_regen, 15.1; the save message counts "Probe op(s) regenerated").
Round trip (scene prb_regen; `cam_cli SAVED probe-nci all`): Ex1 saved after Regenerate of ops 7 / 9 / 11 (with the X9 tool manager
warning: the part does save) and reopened - the three sections are IDENTICAL to a new regeneration, the two others as 15.2.
An edited program was refused here until 2026-12-03 (PRB-13): the PROBE_DATA record's
length rule was not decoded. It is now (15.7), and since the user's PRB-13 answer "On by default" (2026-12-03) the save writes the
edited program's record. The project file (.mcamui) does not replay probe edits.

### 15.5 Phase C decode: new op, statement insert, defaults (2026-12-02)
> Superseded 2026-12-16 for the statements (defaults, children, checks, moves of every insert-menu type): formats/probe_statements.md.
- **Statement insert** = mcprobe FUN_1800080a0 (l.5451-5930; the handler of the statement menu / toolbar 32791-32822, param_2 = the
  statement type): an undo group "Statement creation" (IprgProgram +0x360), StartTransactionEx(1) (+0x88); the insertion point =
  the program viewer's selection (+0x168 / +0x160: none -> index -2 = the main program, location 4 = E_INSERT_CHILD_LAST; one or
  more -> the last selected, location 2 = E_INSERT_AFTER); GetDefaultParentType(type) (+0x2b0). Parent 0x12000000 (top level):
  CreateStatement(type, index, location) (+0xa8). With nothing selected and another parent type: CreateStatement(parent, -2, 4),
  then, for a Cycle parent (0x12010000), FUN_1800115a0 (l.11768): Cycle prop 8 (SetDataDouble +0x88) = the dialog's +0x4dc0 = the
  Probing configuration's "Safety plane" (FUN_18000b1f0 l.7580-7630: CProbeInterface +0x58 when +0x50 is set, else the registry
  value `...\Mastercam Probing V...\Configuration\Folder-Mastercam Application\Page-General\Safety plane` Value / MetricValue),
  prop 9 (SetDataString +0x78) = CProbeInterface +0x60 = GetSelectedProbe; then CreateStatement(type, parent id, 4). With a selected
  statement of the parent type: a Cycle whose prop 0x28 (its CS name, `pTOP`) equals the program's current CS (+0x3a0 -> +0xf0) gets
  it as first child (location 3), otherwise a new Cycle is made first (l.5690-5730); the other selection cases not traced. Point / Plane / Circle / Web-Pocket: default parent = Cycle (measured below); Cycle: top level.
- **Statement defaults**: CreateStatement -> the factory FUN_18008a410 -> the class constructor -> the class's slot-16 init
  (probe_props_tab.inc). The default VALUES are arguments of the same AddProperty helper calls the init makes (stack arguments
  tools/probe_props.py does not read yet): e.g. Point FUN_180132c40 - ENUM 0x82 / 0x83 / 0x85 default 2, 0x84 default 1, TOLERANCE
  4 = kind 3 with (1, 7, 0.01, 0.05, -0.05) metric / (0.0005, 0.002, -0.002) inch (corrected 15.8: the constants at 0x18033de80 / de88 / de78) - the same as Renishaw's text below
  (`82k1|k2`, `84l1|k1`, `4l203|7103#1¬7¬0.01¬0.05¬-0.05`x3). **Not ported**: reading every class's default arguments (and its
  edit flags / visibility arguments) - the next step; the names "Cycle%d" / "Point%d" (program-wide counters, GetDefaultName +0x150)
  and the statement ids (program-wide).
- **Oracle**: `probe_wine.exe newop ARCHIVE OPID TYPE SAFETY PROBE OUTDIR` (tools/probe_wine/run.sh newop) does the insert above on
  a loaded part (Ex1, new op 20, safety 50 / SampleProbe = the stored Cycles' values) and writes Renishaw's moves and SaveOperation
  text; tools/tests/probe_newop_test.sh [--run] compares our moves on Renishaw's text. Result (2026-12-02): Point, Plane, Circle,
  Web-Pocket each come as Cycle7 + the statement (`Point2` ... - the counters continue the part's names); **every default
  single-feature op has no path** in Renishaw (default positions 0;0;0, widths 0), the Cycle alone is invalid ("must contain at
  least one child statement"). Ours: Point / Plane / Circle / Cycle MATCH (no path); Web-Pocket: Renishaw's property reader
  FUN_18013bc60 fails (width 0), ours made moves - the reader's checks are now ported as a gate (probe_moves.c wp_valid: 0x84 / 0x85 /
  0x12 combination, P1.z != P2.z, outside width <= 0, clearances 7 / 8 < 0, hidden properties skipped as FUN_1800435f0 does) and the
  failure is refused NOT DECODED (Renishaw then lets the Side / End children generate from their own stored properties, which the port
  does not read). Our writer re-encodes Renishaw's five new-op texts byte-identical (RENCDS + every property line), so a new program
  built from decoded defaults can be checked against this text token by token.
- **Mastercam side, still NOT DECODED**: the op record init_operation(0x96) fills (Mastercam core), ShowToolDialog's probe tool
  (@180019050), the safety plane / selected probe of the Probing configuration (registry keys above - the user's hive may hold them,
  mastercam registry notes), operation_manager 2 / edit_operation for opcode 150. **Verdict**: phase C does not check out end to end
  - Toolpaths > Utilities > Probe stays disabled. Real-Mastercam oracle requested: windows_checklist 17.

### 15.6 Renishaw's load step: handlers + visibility rules (2026-12-02)
> Superseded 2026-12-16: Update 0xb == 5, Cycle copy, Plane axes and Calibration are ported; see formats/probe_statements.md 1 and 3.
What PP_prgProgram does to an op's properties when it reads the op text - so the text we write for an edited op is the text
Renishaw's SaveOperation writes after reading it, and the Probing dialog shows / hides properties as Renishaw does.
Port: probe_data.c `prb_op_renishaw_load` (cam_cli probe-edit on every edited op; core_ui cui_probe.c pd_set_prop after each edit -
the grid lists the visible properties only).
- **Handlers**: the reader FUN_180052f50 calls every statement's vtable slot 55 (+0x1b8) as (0x80, load = 1, 0). DAT_180433ea0 (show
  the tolerance properties) = 0 as measured. Ported effects: measured base FUN_1801359c0 hides 0x82 / 0x83; 0x84 == 1 -> 0x85 = 2
  (Point / Arc / Plane / Web-Pocket); Cycle FUN_1801e0820 hides 0x1c 0x1e 0x1d 0x1f 0x2a 0x2b and (class version >= 5, on 1 / 0x80)
  sets prop 2 = prop 1 (cyc_a); Point FUN_180131610 hides 0xb; Arc FUN_180114c00 hides 0x10 (value 1) and 0x1b, and prop 5 1 -> 2
  when 0xf == 1 and 0xc is visible and == 2 (c_out_tt1); Plane FUN_18012aba0 hides 0xb (value 1) and 0x12, prop 0xf / 6 value 3 ->
  2; Web-Pocket FUN_180138830 hides 0x1a 0xb (value 1) 0x2e 0x2f and FUN_180138510 sets the last two children's (Ends) 0x87 = (0x12
  == 2) (wp_ends1); Side FUN_1801334b0 hides 6; Machine Update FUN_1801ebe90 -> FUN_1801e6440 (prop 0xd from 0xb: 1 -> 0xd 0/1 ->
  3; 4 -> 0xd 0/3/4 -> 2; 2/3/5 -> 2) and FUN_1801e9bc0 / FUN_1801e62a0 (axis props 0x10 0x11 0x12 0x19 0x1a 0x1b shown / hidden by
  the named statement's slot 75 axis flags: Point FUN_180132ac0 = |probing vector| components > 0 at 4 / 5 decimals; Web-Pocket
  FUN_18013bb00; Arc FUN_1801244e0 x / y; a hidden one keeps its value in +0x2b0 (init 2) and gets 1, a shown one gets it back) -
  pt_side, wp_ends1. NOT ported (refused NOT DECODED by the step): Update 0xb == 5 (the 0x19..0x1b branch), Update 0xb == 1 naming a
  Plane (slot 75 FUN_18012c650 uses its +0x428 normal); the handlers' other branches (prop-specific edits, CS names, strings) do not
  change the written text of the 33 programs below.
- **Visibility rules**: each class's slot-16 init calls a rule function (Point FUN_180131470, Arc FUN_18010fdc0, Plane FUN_1801284f0,
  Web-Pocket FUN_180138c20, Update FUN_1801e3a70; Cycle / Side / End none) of FUN_1800475e0(stmt, prop, ctrl[], vals[], nctrl, nrows)
  calls: a CprpVisibilityInfo with the control properties and rows of their values (-1 = any); CprpVisibilityInfo::IsVisible
  (PP_prpPropCollection FUN_180063210) = some row matches every control property's GetPropertyLong; CprpPropertyCollection::
  EndTransaction (FUN_180051bc0) re-applies every rule. 70 rules, read by tools/probe_visrules.py (simulates the immediate / 16-byte
  constant stores of the disassembly up to each call) into viewer/probe_visrules.inc (numbers only). A rule whose control property is
  not stored is refused NOT DECODED (none in the parts).
- **Oracle** (Wine SaveOperation text, probe_savecmp.py): 22 / 22 edited programs IDENTICAL (were 7 / 22); the 11 stored ops of Ex1 /
  Ex2 unchanged by the step and IDENTICAL to Renishaw's saved text. Save of an edited op stays refused: the PROBE_DATA record's length
  rule is still NOT DECODED (PRB-13 (a)); the text itself is no longer a reason (both lifted: 15.7, PRB-13 2026-12-03).

### 15.7 The PROBE_DATA record writer (save of an edited program, 2026-12-02)
- **Store branch** of CProbeInterface::Serialize (mcprobe @180017fe0, l.16300-16400): u32 = the number of the main op list's opcode
  0x96 ops (TpOpMgr::GetMainOpList, in list order); per op SaveOpToArchive (@180017bc0): IprgProgram::SetCurrentOperationNum (+0x168),
  SaveOperation (+0x100) into a stream, SProbeOpHeader { op id, SysStringByteLen } + the text; then the probe database:
  IpdbProbeDatabase::SaveAsDatabase (+0x30) to a temp file, u32 length + the file's bytes. The list order is the Operations Manager
  order (OP_ID +0xe6): both stored records list their ops that way (Ex1 7 9 11 10 12, Ex2 1 9 8 10 13 15).
- **Length**: FUN_1802c72c0 writes bytes_per_ent(ent, 1) + bytes_per_ent(ent, 2); bytes_per_ent (decomp/mccore_entdebug.c l.492-500)
  for ASSOC subtypes 0x22..0x29: no fixed part, the +0x68 archive object's size (vtable +0x58), + 0x68 header - no padding. Both stored
  records: u32 = 0x68 + body exactly (7271 / 8192). Header: the part's own 0x68 bytes (as the level / TlMgr records are rewritten).
- **Text**: SaveOperation's text of a loaded op = the stored text with "v25" written "v26" (Wine `paths` on the whole archive, as
  Mastercam loads every op into one program: all 11 ops of Ex1 / Ex2 raw-identical but that byte) - PRB-9's re-serialisation is
  therefore the stored text with v26 for these parts. Database: SaveAsDatabase's file (harness `paths` now writes dbsaved.RenPD) ==
  the stored database bytes for both parts (PRB-11's database part confirmed).
- **Port**: probe_data.c prb_record_body + mcam_saveops.c (the record replaced). Since the user's PRB-13 answer "On by default"
  (2026-12-03) always; before, only with MCAMUI_PRB13_WRITE=1 (removed - no opt-out: the refusal it restored has no Mastercam
  counterpart).
- **Oracles**: tools/tests/probe_record_test.sh - the writer on the unedited parts == the stored records with v25 -> v26 (5 / 6 bytes),
  length and header identical. Whole-part edits (the 22 saved-text cases, `cam_cli probe-edit` without --op, Wine `paths` on the whole
  archive, tools/tests/probe_fullcmp.py): 22 / 22 parts, every op raw-identical to Renishaw's SaveOperation text (no id renumbering
  needed: the edited op keeps its ids in the whole program) and the database identical to SaveAsDatabase's. App save (Qt, offscreen,
  then with MCAMUI_PRB13_WRITE=1: pt_side, cyc_a, wp_ends1 on Ex1, c_out_tt1 on Ex2): reopened records parse, u32 = 0x68 + body, header
  identical, every op == Renishaw's text of the same edit (tools/tests/probe_savedrec.py + probe_fullcmp.py); Wine load of the reopened
  records -> SaveOperation == the record text and the same moves (round trip stable); probe-nci: the edited op's section == a new
  regeneration. Before 2026-12-03, flag off: "waits for your decision PRB-13 - not saved" (scene prb_edit now saves, 2026-12-03).

### 15.8 New statements: write order, defaults, names (2026-12-02)
> Superseded 2026-12-16: all insert-menu types but Tool Setting / Custom Macro, and inch with an oracle; formats/probe_statements.md.
- **Property write order** (CprpPropertyCollection::SaveToStream, PP_prpPropCollection FUN_180051550): it walks the map at +0x38
  with GetNextAssoc (FUN_18004d3c0) from position -1. The map is an MFC CMap: hash FUN_180041280 / FUN_18004fec0 = Park-Miller
  (ldiv by 0x1f31d, 0x41a7 * rem - 0xb14 * quot, + 0x7fffffff when negative = key * 16807 mod 2^31-1), bucket = hash % 17 (the
  default table size; the only small size that fits). Order: buckets 0..16, in each the property added last first. Checked: 397 /
  397 statement property lines of 88 oracle saved texts (registration order of statement_props.json).
- **Defaults** = the arguments of the prgBaseStatement AddProperty helpers each class's slot-16 init calls. Common signature
  (stmt, id, parent, name, linked, Visible, ReadOnly, AlwaysSave, default...), IrenPropertyCollection::AddProperty (+0x30) with
  EditFlags 1 and the helper's data type: FUN_180044f10 ENUM, 44d90 LONG (+0x80 SetValue p9), 45210 LINEAR / 453e0 FORM (+0x90, p9
  metric / p10 inch: the collection's unit mode +0xf8 == 2 = inch), 45730 ANGLE, 455b0 DOUBLE (p9), 44930 POSITION / 44b60 VECTOR
  (+0x1d0 SetPosition, *p9 / *p10), 45b40 TOLERANCE kind 1 (SprpLinearTolInfo p9 / p10, header bit 0x100 = p11), 45dd0 kind 2 (p9,
  p10), 45fe0 kind 3 (p9..p11 / p12..p14, p15), 458b0 kind 4 (GD&T, FUN_18003c250 copy of p9 / p10, p11), 44820 / 53e60 strings
  (linked, data type, Visible, ReadOnly, AlwaysSave, BSTR *); then SetEditFlags FUN_180047310 (+0x168), SetReadOnly 43710 (+0x108),
  SetVisible 43570 (+0xe8), SetNoUnitConvert 43820 (+0x178, not in the text), the class's visibility rule function (15.6).
  A new statement's init gets (op number, class version 0x1a) from the factory FUN_18008a410 (prgProgram.cpp); Cycle FUN_1801e1540
  adds 0xb..0xf only for versions < 5. tools/probe_x64sim.py simulates each init's stores (rsp / rbp frame, constants from the DLL,
  forward branches on known registers); tools/probe_defaults.py builds every class's saved tokens (AlwaysSave) in the write order
  and writes viewer/probe_defaults.inc (metric and inch values). Strings: Cycle 0x14 = L"" (0x180313be8); Cycle 9 = the name of
  item 0 of the program's probe list and 0x28 = the program's current plane name (FUN_18003e820) - program values (and mcprobe then
  sets 8 = the safety plane, 9 = the selected probe, 15.5). Plane: its GenerateToolPath (slot 9, FUN_1801306f0) first makes 0x10 /
  0x11 read-only - the newop text is saved after it.
- **Oracle** (`newop` texts of 15.5): Point 9 / 9, Arc 33 / 33, Plane 29 / 29, Web-Pocket 27 / 27, Cycle 19 / 21 + the two program
  strings, Side 0 / 0, End 1 / 1 tokens identical, order identical, each class's line the same in every oracle case.
- **Names** (FUN_18007c480, GetDefaultName): the type's base name (FUN_1800bf210, prb_type_key) + (1 + N), N = the largest number of
  the program's statement names matching `<base>%d%c` with one conversion only (FUN_18003e450 builds the pattern, FUN_1800d2c20
  scans the statement container +0x188), case-insensitive. Ex1 (Cycle1 / 2a / 3 / 6 / 4, Point1, Plane1, Circle1, WebPocket1a) ->
  Cycle7, Point2, Plane2, Circle2, WebPocket1, as the oracle names them. Header of a new statement: "%X|%03X%X" = unit mode (the
  collection's +0xf8), type, statement id (+0x40).
- **Port**: probe_data.c prb_default_props_line / prb_new_name / prb_new_statement. tools/tests/probe_newstmt_test.sh: the
  generator == the newop tokens, probe_defaults.inc as generated, and Cycle / Point / Circle / Plane new ops built on Ex1 == Renishaw's
  decoded RENCDS text byte for byte (4 / 4).
- **Ids**: FUN_18008a410 gets id -1 from CreateStatement and asks FUN_1800d3ba0 on the statement container (+0x188, ordered by
  id): 1 when empty, else the last id + 1 (the base constructor FUN_1800543d0 stores it at +0x40). Ex1's 25 -> 0x1a, 0x1b, ...
- **Web-Pocket children**: FUN_1801382d0 (Web-Pocket vtable slot 69) creates Side, Side, End, End as its last children
  (CreateStatement +0xa8, location 4); FUN_18013a7d0 names them "%s%s%d" = parent name + base name + child index (WebPocket1Side1,
  WebPocket1Side2, WebPocket1End3, WebPocket1End4). Port: prb_new_id, prb_new_webpocket_children; probe_newstmt_test.sh now 5 / 5
  (Web-Pocket included) byte-identical to Renishaw's statement text.
- **The new op's whole text** (SaveOperation FUN_1800b2430 -> FUN_1800b0100): `v26 <top-level count> 0 1 2` (0x1a; program +0x22c
  = 1 from the constructor FUN_1800b1430 l.106994), `0` (FUN_1800ae040: "%X" count of the program's 0x120E0000 / 0x12120000 entries,
  then one line each - none in a new op), an empty line (FUN_180077cc0: program CString +0x430, empty from the constructor), the
  RENCDS line; CRLF after each. Port prb_new_op_text; probe_newstmt_test.sh: **5 / 5 whole op texts byte-identical** to Renishaw's
  op20.saved.txt (Cycle / Point / Circle / Plane / Web-Pocket).
- **NOT DECODED**: inch values have no oracle (only the metric part was run).

### 15.9 The Mastercam side of a new Probe op (2026-12-02/03)
- **Op record defaults (opcode 150 = 0x96)**: mcprobe probe_interface calls `init_operation(op, 0x96, 1, ok)` (mcprobe decomp
  l.2502) = mccore InitOperation (decomp/mccore_ops.c): memset 0x28d0, +0x11b0 = 20.0, `set_op_prm_defaults(0x96, op, 1)`; with an
  empty op list (or param 6) `default_ops_get(0x96, ...)`, else `list_op_get_prev` (config 17028). The user's defaults files
  (shared Mcam2017/mill/Ops/Mill_MM and Mill_Inch.mcam-defaults) hold **no op 150** (opcodes listed by tools/probe_data.py walk: 1 ..
  451, no 0x96), and default_ops_get (decomp/mccore_grpsettings.c, 0x18004a600) explicitly skips its "no defaults" path for 0x96. So
  the record = set_op_prm_defaults(0x96) + InitOperation's common steps. set_op_prm_defaults (mccore 0x18004de40, decompiled
  2026-12-03 to work/probe/dump/mccore_set_op_prm_defaults.c, 3574 lines): for 0x96 only the common head runs (l.100-200: opcode at
  +4, +0x56a / +0x568 = 0, +0x56b = +0x141 = 1, +0xf8 = 100, +0x100 = 2, +0x8d8 = +0x890 = 1, +0x1150 = chain_tol, +0x95a = 2,
  +0x95c = 1, +0x978 = 1.0, +0x998 = 0x20000, +0x9a0 = -pi/2 (product bits), +0x9a8 = 1, +0x9b0 = 0.01, ...; the contour / msurf /
  lathe / wire / router blocks are skipped) and its last lines set +0x11c0 = 0 (8 bytes), +0x11c8 = 0. **Not ported / not checked**:
  the head's remaining fields, InitOperation's steps after it (planes, WCS, tool / machine-group fields) and probe_interface's fill
  before edit_operation - no new-Probe-op record exists to check them against. No real-Mastercam new Probe op
  record exists to measure (windows_checklist 17).
- **The probe tool (ShowToolDialog @180019050)**: used when the op has no main tool (op +0x544 via the internal tool system).
  SetProbeSelected(index); the probe DB (CProbeInterface +0x40, slot +0x48) returns the probe by name (+0x60); when the dialog's
  choice differs, a transaction on the program (+0x38, +0x88) stores the new name in +0x60 and writes it into **every Cycle prop 9**
  (0x12010000) and **prop 1 of every 0x14000000** statement (slot +0x78), then commits (+0x98). The tool (tp_tool 0x698) is built
  from the probe: number = the probe's +0x38 string (`%d`), an int from +0x140 (stored twice, tool +0x20 / +0x24), the stylus profile from the probe's geometry
  stream (records 1 = line 0x30 bytes, 2 = arc 0x58 bytes -> prof_ent list; diameter / length = their extents, radius = dia * 0.5),
  manufacturer "Renishaw", tool type field 2, +0x52 = 4, the machine group id, a flag = (program slot +0x2f8 == 1, meaning not decoded);
  TlToolMill::CreateNewFromOldTool + MakeProfile, display type 3; then it looks the tool up in the tool system by name (_mbscmp),
  else adds it (+0x140). **Not ported** (the probe DB reader and the tool-system add are not ours yet).
- **Probing configuration**: safety plane FUN_18000b1f0 / approach distance FUN_18000afb0 (15.5) read
  `<REG_KEY>\Mastercam Probing V<ver>\Configuration\Folder-Mastercam Application\Page-General\...`. The user's NTUSER.DAT
  (copied, tools/regf.py) has **no Mastercam Probing key**, so Mastercam would keep the dialog's own +0x4dc0 / +0x4db8 values -
  their initial values (the CMCProbeDlg constructor) are **NOT FOUND** yet. -> found: 15.10. The selected probe = CProbeInterface +0x60 (the probe DB's
  selection, above).
- **Verdict (task 3)**: the program side checks out end to end on Ex1 (statements, names, ids, children, whole op text byte-identical
  to Renishaw's; moves: Point / Plane / Circle / Cycle have no path in Renishaw and ours, 15.5). The Mastercam side does not:
  missing (1) set_op_prm_defaults(0x96) / the op record fill, (2) the probe DB read + tool creation of ShowToolDialog, (3) the
  safety-plane / approach fallback values with no registry key, (4) a Wine or real-Mastercam oracle of the record + NCI of a new
  op, (5) Web-Pocket's child generation (15.5). Toolpaths > Utilities > Probe: live since 2026-12-16 (PRB-8).

### 15.10 The new-op record: port + oracle against the stored Probe ops (2026-12-03, branch probe-newop)
- **Port** (viewer/probe_newop.c / .h, not linked into the app yet): `prb_op_prm_defaults` = set_op_prm_defaults(0x96) (mccore
  0x18004de40, work/probe/dump/mccore_set_op_prm_defaults.c l.100-147 + l.3567-3570; every opcode-gated block in between is skipped
  for 0x96); `prb_newop_op` = InitOperation's steps for 0x96 (decomp/mccore_ops.c: l.259, the copy branch l.698-748 / l.1388-1396,
  NC name l.1419-1424, l.1453, l.1480, the from-defaults block l.1648-1656, l.1662-1665, l.1698-1701, init_operation_db
  core_oplib.c 0x18004c790, l.1725-1728, l.1735-1738) + probe_interface's tool step (mcprobe @180003940); `prb_db_probe` = the probe
  DB read ShowToolDialog does (CarrouselNumber prop 3, ToolOffsetIndex prop 0x1a, GetStylusParameters props 0x12-0x17);
  `prb_tool_block_from_probe` = ShowToolDialog's block fill (mcprobe l.17065-17150); the tool-system lookup by name (l.17180-17330:
  a tool whose +0x56 name is the probe's -> its old-format tool copied back) is the `found_tool` input (the caller passes the
  part's TL_ID body of that name). Every field set is listed with its source in `prb_newop_fields[]`.
- **Oracle** (tools/tests/probe_newop_rec_test.sh -> _test.py; fails below 44 rows equal everywhere): no new-Probe-op record exists, so every stored Probe op
  of Ex1 / Ex2 (11) is rebuilt the way it was created - the first one per part from defaults (+ ShowToolDialog, with and without
  the part's tool = 13 rows), every later one as InitOperation's copy of the previous Probe op (17028 = y) - and compared field by
  field with the stored op (inputs taken from the part: op id, group +0x28c, machine group +0x554, newest prior op, probe name +0x336).

| op + | ours | equal | verdict |
|---|---|---|---|
| +0 id, +4 opcode, +0xcc, +0xdc, +0xf2, +0x141, +0x28a, +0x28c, +0x32c | InitOperation / init_operation_db / set_op_prm_defaults | 13/13 | match |
| tool block +0x2e0 .. +0x568 (number, 0x12, 2, stylus dia / radius, offset index x2, 4, probe name, +0x538 UnitMode, +0x550, +0x554) | ShowToolDialog | 13/13 | match |
| +0x54c (tool +0x26c display type) | 3 | 11/13 | the "new tool" rows (block from the probe alone) give 3, stored 0 = the part tool's value (the lookup rows copy it: equal) |
| whole block +0x2e0, 0x288 bytes | found tool | 6/13 | defaults rows: only the tool file path +0x3f0 differs (19-20 bytes: the stored TL_ID keeps the X6 path, the op the X9 one - re-pathed on conversion, NOT DECODED where); copy rows: ex2 +0x540 (1 byte: op 1 has 1, its copies 0 - a later edit, NOT DECODED); "new tool" rows: 71 bytes (+0x330 = 8 and the tool file path +0x3ae: CreateNewFromOldTool, NOT PORTED) |
| +0x568, +0x56a, +0x56b, +0x890, +0x8d8, +0x938-0x950, +0x958-0x9b0 (incl. +0x9a0 = -pi/2 bit-exact), +0xb98, +0xc1c, +0x1150, +0x11c0, +0x11c8 | set_op_prm_defaults / InitOperation | 13/13 | match |
| +0x170 NC name | newest op's | 11/13 | ex2 op 1 is the part's first op: init_operation_nci_path (NOT PORTED) names it |
| +0xf8 / +0xfc / +0x100 | 100 / seq / 2 | 9/13 | the 4 defaults rows: stored 0 / 100 / 10 = config seq_num / seq_num_inc (input NOT PORTED); +0xf8 = 0 vs set_op_prm_defaults' 100: NOT EXPLAINED |
| +0x930, +0x9b8 | 1 (from defaults only) | 9/13 | defaults rows: stored 0 (copies inherit 0) - a later write NOT DECODED |
| +0x6 comment | empty | 0/13 | probe_interface sets it after edit_operation (GetOperationComment, mcprobe l.2650-2656) - later path, expected |
| +0x7e, +0x80, +0x94 (stored 00 01), +0xd8 | 0, -1, 1, 1 | 0-1/13 | written by the NCI regenerate / op-manager paths after creation (+0x7e = 1 / 9, +0x80 a pointer-like value, +0x95 = 1); expected to differ, the writer NOT DECODED per field |
| +0x868 | !(Type == 2) / 2 / 1 | 4/13 | l.1662-1696 ported (inputs: machine Type = 2, the control's CtrlToolInfo +10 unknown): the defaults rows match (0); the copy rows match only if the control's +10 == 2 (consistent with all 9 stored, not read - the control definition is NOT PORTED); +0x870 = GetToolChgPos (stored 250, 250, 250) NOT PORTED |
| +0xc17 | 1 (l.1728) | 0/13 | stored 0: a later write NOT DECODED |

  Not ported (stored ops have values there our record leaves 0): CtrlToolComp +0x56c, init_operation_nci_path, the seq config,
  FUN_18004c890 / FUN_18004b6c0 (op +0x2b8 region), GetToolChgPos (+0x868 / +0x870), init_misc_values (+0x784 / +0x7b0), the planes
  (+0x57e .. +0x764, +0xc98), timestamps +0xcb8, version +0x11b0, CreateNewFromOldTool / tool-system add (+0x140), and the X9-vs-2017
  code differences (the parts are X9 files, our decomp is 2017).
- **Initial safety plane / approach distance (task 3, closes 15.9's NOT FOUND)**: the dialog (CMCProbeDlg) has no initial value of
  its own - mcprobe writes +0x4db8 / +0x4dc0 only in FUN_18000afb0 / FUN_18000b1f0 (l.7501 / l.7623) and the edit paths. They read
  `...\Mastercam Probing V2.1\Configuration\Folder-Mastercam Application\Page-General\Approach distance|Safety plane`, "Value"
  (inch) / "MetricValue" (metric), which CProbeInterface::Configure_Registry (@180013860, run at every interface init l.14386)
  creates when missing with **1.0 / 25.0** for both (.rdata 0x1800371cc / 0x1800371d0, l.13483-13501; written only on
  REG_CREATED_NEW_KEY). The user's hive has no such key, so a first run gets 25.0 mm / 1.0 in (`prb_cfg_safety_plane_default` /
  `prb_cfg_approach_default`). Exception: the safety plane is CProbeInterface +0x58 when +0x50 is set (exports SetHasUserSafetyPlane /
  SetUserSafetyPlane, no caller in mcprobe - NOT DECODED who calls them).
- **Status of the 15.9 list**: (1) op record fill - ported as far as decoded, 44 of the 60 table rows equal on all 13 rebuilds, the rest above is NOT PORTED / NOT
  DECODED; (2) ShowToolDialog - DB read + block + lookup ported, the new-tool add (CreateNewFromOldTool) NOT PORTED; (3) safety /
  approach - closed; (4) real-Mastercam oracle (windows_checklist 17) - open; (5) Web-Pocket child generation - unchanged (15.8:
  ids / names ported; 15.5: the children's own properties / moves NOT DECODED); (6) inch newop oracle - open. The Probe menu: live since 2026-12-16 (PRB-8).

> **2026-12-16: the tool add (AddTool), the flow in the app and the machine Type given to the test (1 = mill) are in probe_newop.md 1, 5, 7.**

### 15.11 More of the new-op record ported (2026-12-03, branch probe-newop; supersedes 15.10's rows below)
probe_newop_rec: **44 -> 51 fields equal on all 13 rebuilds** (tools/tests/probe_newop_rec_test.sh EXPECT = 51). The test now
reads the machine group, control pages and axis combination from the part (one control / combination in each sample part).

| op + | ported from | equal | note |
|---|---|---|---|
| +0xf8 / +0xfc / +0x100 | OMsetOperationToMachine (mastercam.dll @1803259d0, decomp/mastercam_opsettomachine.c, called by InitOperation l.2437): program # = machine group op_group +0x1178, (int)StartSeqNum / (int)SeqNumInc = control page 8 ent +0x80 / +0x88 (100 / 10 in both parts) | 13/13 | explains the stored +0xf8 = 0 (the group's program # is 0; set_op_prm_defaults' 100 is overwritten) |
| +0xae8 | same: the 20 coolant shorts +0xaea summed != 0 (ValidateCoolant itself NOT PORTED) | 13/13 | |
| +0x56c | InitOperation l.1463-1477: CtrlToolComp()[9]; the control's nc_path_comp_ctrl = control +0xcf4 (mccontrol AddNcPath: control +0x238.. -> page 9 ent +0x80..) = page 9 ent +0xb3c, byte 9 = ent +0xb45 (1 in both parts) | 13/13 | |
| +0x870 | GetToolChgPos (decomp/mdef_toolchgpos.c): the axis combination (ASSOC sub 26) body +0x368 (metric) + 0xf8 / 0x118 / 0x138 = 250 / 250 / 250 (as viewer/lathe_axis.c la_tool_chg_pos), AddWCSOriginToPt3D / view_to_world with the op's WCS view at l.1688 - before InitOperationViewsToActivePlanes (l.1773), so set_op_prm_defaults' zero view (defaults) or the copied op's | 13/13 | only an identity view (view 0 / 1, no origin) is ported; copies keep the previous op's value (the control's GetToolMT +10 = 0, page 9 ent +0x2a8) |
| +0x330 | ShowToolDialog's new tool: CreateNewFromOldTool / AddTool -> GetOpToolInfo, ported as the app's toollib.c tool_op_info on the block (prb_new_tool_block): coolant old style 8 | 13/13 | the new-tool rebuilds now differ only in the tool number (ex1: the DB's carousel 2 vs the stored 1) and GeometryFile +0xce (the install's MILL\TOOLS\LOLLIPOP.mcx-9: NOT DECODED where it is chosen); +0x54c DisplayType: ShowToolDialog's 3 vs the stored tool's 0 (GetOpToolInfo's DisplayType NOT DECODED) |
| +0x96 | InitOperation l.1989: FUN_1800b73e0 (decomp/xformop/xform_assoc.c) = 1 when the op list is empty or an op has +0x96 | 11/13 | ex2 op 1 (the part's first op) stores 0: a later write, NOT DECODED |
| +0xc98 | l.1860-1862 = the Tplane origin +0x5c0 after the plane step (prb_newop_planes; the views are an input - the active planes at creation are not in the file, the test passes the stored op's) | 12/13 | ex1 op 9 stores op 7's Tplane origin while its own Tplane is at 0: its Tplane was changed after creation (+0xc98 keeps the creation value) |
| +0x868 (copies) | l.1666-1696 with the control's GetToolMT +10 (page 9 ent +0x29e + 10) = 0 in both parts: a copy keeps l.1662's 1 | 4/13 | the 9 copies store 0: a later write NOT DECODED (or the X9 control layout differs - page 9 offsets are the 2017 ones) **Corrected 2026-12-16: 1 for a mill machine; probe_newop.md 1** |

**Still not ported, with the reason:** (2026-12-16: superseded by probe_newop.md: arc filter block 2, misc values and NC name 3, planes and GetMatchingWorkOffset 6)
- **The arc filter block** op +0x2b8 .. +0x2e0 (FUN_18004c890 -> FUN_18004b6c0, decomp/mccore_filter.c l.3030): the values are the
  globals filter_max_error / _min_radius / _max_radius / _look_ahead / _create_arcs_* / _one_way / _reduce_tol_*; their only writer in
  mccore is FUN_18004dd30 (l.3067: an op's block -> the globals, run when an op's NCI is filtered), so a new op gets the block of the
  last op filtered in the session - not in the file. Measured: Ex1 0.0127 / 0.12 / 2500 / look ahead 100, Ex2 0.001 / 0.005 / 100 / 100,
  neither found in the part's control or machine records.
- **init_misc_values** (mcmill CMiscInit::InitMiscVals 0x1801a2790): SetMiscValuesFrom = |control GetMiscIntRealFromOpDefs - 1| = 1
  (page 9 ent +0xd60 = 0) -> InitToPostText, the post's misc values; the machine's post field reads "...\Mill\Posts\NONE.pst" (an earlier name's
  tail "...Renishaw 4X Mill.pst" follows in the field) - no post to read: Ex1's ops store misc int 1 = 2, Ex2's 0. NOT PORTED (no post).
- **init_operation_nci_path**: the first op's NC name = COpMgrTree::InitFileName(2, ..) (mastercam.dll, the user's naming rules) with
  the creating user's NCI folder (Ex2 op 1: C:\Users\...\my mcamx9\Mill\NCI\PROBING EXAMPLE 2_MM.NCI); the general naming rules are
  NOT PORTED (as mcam_saveops.c). FUN_1801df580 (the NCIPrefix rewrite of a non-empty name in OMsetOperationToMachine) NOT DECODED.
- **The planes themselves**: InitOperationViewsToActivePlanes = the active planes (the app's cam_planes_to_record writes system planes
  only); GetMatchingWorkOffset (BuildWorkOffsetMap) NOT DECODED.
- **Web-Pocket with invalid values** (the default new Web-Pocket; DONE in 15.12): Renishaw writes no record for its Side / End children (newop oracle).
  Decoded so far: Side's GenerateToolPath FUN_180133bf0 returns 0 with no record when the statement whose id is its +0x44 (set by
  FUN_180041450) has errors (FUN_180043450 -> FUN_18003e960: the error list +0x200 .. count +0x218, appended by FUN_180048570);
  FUN_18013bc60's failures set property errors (FUN_1800430f0 -> FUN_180043010), which FUN_18004cb40 / FUN_18004c6c0 copy into that
  list after a validation pass (FUN_180051510: clear, vtable +0x68, collect). NOT ESTABLISHED: that +0x44 is the parent's id and that
  the validation pass runs on the new Web-Pocket before generation - so the case stays refused (probe_moves.c), not ported.

### 15.12 The new-op record, session state and the Web-Pocket error chain (2026-12-05, branch probe-newop2)
probe_newop_rec: **51 -> 53 fields equal on all 13 rebuilds** (EXPECT = 53; commit 1ca69304). The test now also passes the op's
PROBE_DATA body (probe_interface's steps after edit_operation) and a File > Open step. Dumps cited below are in
~/mastercam-re/work/probe/dump/.

| op + | decoded from | port / equal |
|---|---|---|
| +0x6 comment | mcprobe probe_interface l.2645-2660: after edit_operation(op, 1, ..) GetOperationComment (@1800151f0, l.14004: StartTransactionEx(2), SetCurrentOperationNum, GetNextStatement(-2, -1, E_ITERATE_ALL) = the first statement, its GetName = IprgStatement +0x18) -> strcpy_s into op +6 when not empty; then bnci_regenerate(op, 0, 1, 1, 1) (failure: OMdeleteOperation) | prb_newop_after_edit; 10/13 (compared as a C string: strcpy_s leaves an older comment's tail after the NUL, as Ex2 op 8 / 13 store). Ex2 op 1 x2: a user comment ("Pick-up the top of part as Z zero"); Ex2 op 15 starts with an If (stored name empty): the If's GetName NOT DECODED (refused, comment kept) |
| +0x95 | mccore edit_operation (decomp/mccore_edit_operation.c l.3136-3138): set after OMselectOperation = selected; list_op_select / list_op_set_by_nci / LoadOperations also use it | ported, 13/13 |
| +0x94 | init_operation_db writes the short +0x94 = 1 (dirty, +0x95 = 0); the stored ops have 0 | the write of 0 after regeneration NOT DECODED (candidates list_op_set_by_nci, FUN_180944830, FUN_180948750, FUN_1809566d0, mastercam.dll FUN_180145b50 bnci_update branch) - 0/13 **Decoded 2026-12-16: probe_newop.md 1** |
| +0x9b8 .. +0xae7 | op_paths_ok (mccore 0x1800d3a70, mccore_op_paths_ok.c l.510-526), run on every op at each File > Open: get_db -> FUN_1802d5c80 -> FUN_1802d1b60 (mccore_file_open_finish.c l.413) -> FUN_1802cc350 (mccore_open_ops_paths.c l.123) -> op_paths_ok(op, 0, .., 1). Non-wire op with the aux name +0x9b9 empty, or +0x9b8 == 0 and opcode not 0x11 / 0x4d -> memset(+0x9b8, 0, 0x130) | prb_newop_file_open (the creation value 1 survives only until the next open); 13/13. The NC name re-path (l.156-195: the folder does not exist -> path_exists, file-system state) NOT PORTED |

**Session / UI state, documented (not comparable with a stored op):**
- +0x7e = the Toolpaths Manager position: AddListAndInit (0x180905b70, mccore_op_slot_select.c l.240) = the insert position (1 for
  an empty list, count + 1 when out of range); list_op_nslot (0x1800bf340, l.62-63) renumbers 1..n in main-list order and runs in
  save_db, list_op_move and bnci_to_nci - the stored value is the position at the last save.
- +0x96 = the tree item's expanded state: COpMgrTree::OnItemexpanded, LoadOperations, LoadTree write it; at creation FUN_1800b73e0
  (15.11). Ex2 op 1's 0 = collapsed later.
- +0xd8 = the toolpath display flag: init_operation_db = 1; DisplayOperationBnci, ToolpathDisplaySelectedOperations, LoadOperations
  (cleared when not selected and this +0x7598) write it.
- SetHasUserSafetyPlane / SetUserSafetyPlane (CProbeInterface +0x50 / +0x58; the constructor sets +0x50 = 0, mcprobe l.12501; only
  SetHasUserSafetyPlane l.276-286 sets 1): no binary of the install names these exports (only mcprobe.dll holds the strings); mccore's
  ProbeThunk binds ProbeWriteHeader / Footer / Operation / OperationStart, LoadProbeInterface, BNCIProbe, RunProbeDialog(- New
  Operation), probe_tool_dialog, RunProbePostProcessDlg, CheckForProbeInfo, AttachMCProbeDll, FreeProbeResourceHandle only. So in
  Mastercam 2017 the safety plane is always the Configure_Registry default (15.9). Closed.

**NOT DECODED (searched; evidence in the dumps):** (2026-12-16: +0xc17, +0x868, +0x80, the tool slot / GeometryFile / DisplayType: probe_newop.md 1 and 5)
- +0xc17: the only 2017 writer is InitOperation l.1728 (= 1); the only reader mclathe MTPg3Params::UpdateOpTplanes (with +0xc18 =
  a tplane id; mclathe_updateoptplanes.c). No clearing writer in mccore / mastercam / mcmill / mcprobe / mclathe / mcmsurf
  (mccore_disp_c17_930_9b8_868.txt, mastercam_disp_*, mcmill_disp_*, mclathe_disp_c17.txt, mcmsurf_disp_c17.txt); the stored ops have 0.
- +0x930: mastercam.dll FUN_180145b50 (multi-op Edit common parameters, mastercam_edit_common.c) copies +0x930 .. +0x958 from the
  current op and sets +0x930 = (combo == 1); the writer of a Probe op's 0 NOT DECODED (9/13).
- +0x868 for copies: needs CtrlToolInfo +10 == 2 (CCNCMachine::CtrlToolInfo mdef 0x1800735a0 -> GetToolMT control +0x4d1e or GetTool
  +0x4c0a; AddNcPath snapshots control +0x456 into page 9 ent +0x29e; both parts read 0 there, mdef_ctrltoolinfo.c /
  mccontrol_gettool.c); the copies' stored 0 unexplained (4/13).
- +0x80, the tool's slot / GeometryFile / DisplayType (15.11), the arc filter block, init_misc_values, the NC naming and the planes:
  as 15.11 (session globals / no post / the user's naming rules / the active planes).

**Web-Pocket error chain (ported, probe_moves.c wp_errors; PP_prgProgram_all.c):**
1. +0x44 = the parent statement's id (ESTABLISHED). Every statement class's vtable slot 99 (+0x318) = FUN_180041450 sets +0x44
   (asserts >= 0 or -2 / -3). The insertion helper FUN_18007b780 (prgProgram.cpp 0x16df-0x171a) calls it with the parent's id for
   E_INSERT_CHILD_FIRST / LAST (3 / 4) and the sibling's +0x44 (FUN_18003cd30) for BEFORE / AFTER (1 / 2); CreateStatement =
   FUN_180091bb0 (factory FUN_18008a410, GetDefaultName FUN_18007c480, FUN_18007b780); the paste path FUN_1800a42e0 and the reader
   FUN_180052f50 do the same (-2 = top level). The Web-Pocket's FUN_1801382d0 creates its 4 children with location 4.
2. The validation pass runs before every statement's generation (ESTABLISHED). mcprobe's recursion calls IprgStatement::
   GenerateToolPath (+0xa0) = FUN_1800c8490 (CprgStatement COM vtable 0x180313698 slot 20; prgStatement.cpp 0x166-0x19c): when the
   statement's +0x55 is set (else nothing is generated) it runs FUN_180051510(stmt, &valid, 1) before the class's slot 9 (+0x48), in
   both branches (the measured / calibration / profile families 0x10 / 0x14 / 0x16 first need FUN_18004deb0, else return 0). FUN_180051510: FUN_18004deb0; the error lists cleared (FUN_18003f070 / FUN_18003efe0); the class's slot 13 (+0x68) - for
   the Web-Pocket (vtable 0x1803416c8) FUN_18013a660 = its own slot 9 FUN_18013ca70 into scratch streams, so FUN_18013bc60 sets its
   property errors; then FUN_18004c500 + FUN_18004cb40 -> FUN_18004c6c0: every visible property (+0xe0) with an error (+0xc0 / +0xd0)
   adds "%s : %s" to the statement's error list (FUN_180048570, list +0x200, count +0x218) or warnings (FUN_180048340). (When the
   program's +0x1dc - 4 < 3 an invalid statement raises error 0x59e instead - a mode the paths oracle does not use.) The other caller
   FUN_180096320 is a deferred queue from FUN_18009dcf0 (program +0x148 stream), not needed for this chain.
3. Side (vtable 0x1803406f8) slot 9 FUN_180133bf0 and End slot 9 FUN_18011b040: FUN_180137200, then FUN_18007aec0(program, +0x44) =
   the parent, FUN_180043450 -> FUN_18003e960 = its error count; > 0 -> return 0, no record.
4. FUN_18013bc60's checks (all ported, in its order; precision 4 / 5 decimals, FUN_180049540): 0x84 == 2 && 0x85 == 1 && 0x12 == 2 ->
   0x843 on 0x12 (return); P1.z != P2.z -> 0x25f on 0x21 / 0x22 (return); inside: w - 2 s <= max(standoff, backoff) + 2 tip radius
   -> 0x2e0 / 0x83c on 0x23; outside: w <= 0 (FUN_180050970) on 0x23; ends == 2: l1 + l2 > |P2 - P1| (moved by s) -> 0x2b6 on 7 / 8;
   l1 / l2 < 0 (FUN_180050480) on 7 / 8; inside: |P2 - P1| < that tip size -> 0x81c on 0x21 / 0x22; outside: |P2 - P1| < 0.01
   (inch 0.01 / 25.4; FUN_1802011e0 = CMaVector(P2 - P1).Magnitude) -> FUN_180049370 on 0x21 / 0x22 (return). NOT PORTED:
   FUN_1801381a0 (prop 3) and FUN_1800505a0 (prop 5, 2 .. 1000): a Web-Pocket failing only those generates in the port.
   Errors only on hidden properties are not collected: the children would then generate from their own stored properties
   (FUN_18013ca70 did not set them) - refused NOT DECODED. FUN_180136b20 failing (no cycle / tip): the reader does not run.
Oracle (tools/tests/probe_wpvar_test.sh, Wine `paths` on Ex1 + Renishaw's default new Web-Pocket with edited values,
~/mastercam-re/work/probe/oracle/wpvar): web_ok 34 / 34 moves, pocket_ok 23 / 23 moves (max |dxyz| 0), web_p1p2 / pocket_nar /
web_neg7 no path = no path: **5 / 5 MATCH**; probe_newop_test.sh 4 / 5 -> **5 / 5** (the default Web-Pocket: no path, as Renishaw).
## 16. Probing dialog gaps + posting decode (branch probe-dlgpost, 2026-12-05)

### 16.1 The string and TOLERANCE property editors (PP_prpPropCollection)
- **String rows** (CprpPropString; the row factory FUN_180002490 makes it for STRING_ANSI 5, STATEMENT 13, STRING_UNICODE 15): the
  edit box FUN_18005be80 (control id 0x1fb, EM_LIMITTEXT 500) is made when the row is not read-only and the edit flags have bit 1
  (value 1). Stored ops: Update 0x15 / 0x14 / 0x1d / 0x1f, Cycle 0x8 / 0xa / 0xc have edit 1; names / Feature / Probe (0x5, 0x9,
  Label names: edit 2 / 0x402) are picked through the "..." button (probe database for Cycle 0x9, CS selection for Cycle 0x29 /
  Update 0x1e / 0x20; those pickers are NOT PORTED - the rows stay read-only). Keys (FUN_18002d2e0): ANSI mode (STRING_ANSI) rejects a
  character >= 0x80; the property's invalid-character list (GetInvalidCharacters +0x1e0, set by FUN_180047450) rejects
  `!£$%^&*()+="/|<>`¬?;:'@#~[{}]` (PP_prgProgram l.303324) on Update 0x15 (init FUN_1801ef190) and Toolsetting 0xb (FUN_1800d9bf0;
  also LatheToolUpdate 0x15, FUN_1800756f0, not a stored type). Enter / focus loss commits (FUN_18005c320: SetPropertyString +0xa0
  only when the text changed), Esc cancels. The text is stored as typed; '~' / '|' are escaped by the token writer FUN_18004e810.
  Port: probe_data.c prb_prop_editable (bit-4 saved edit flags & 1) / prb_string_set (characters typed one by one: a rejected one is
  dropped; how a paste is filtered: NOT DECODED); the grid edits the value text (pd_set_prop).
- **TOLERANCE rows** (CprpPropTolerance FUN_1800619b0, edited in the grid row): kinds 1 / 2 / 3 get the linear viewer
  (prpLinearTolViewer, ShowNominal off: upper box 0x322, lower box 0x323; kind 3 = X / Y / Z), kinds 4 / 5 the GD&T viewer (the value;
  type / material menus by the edit-flag bits: NOT PORTED). Box commit FUN_18002ea30: swscanf "%lg", a failed parse keeps the old
  value. FUN_18005df90 (change code 2 / 4): upper := new when |new - old| >= DAT_180147f70, the same for lower, then lower - upper >=
  DAT_180147f70 swaps them; DAT_180147f70 = 1 / 10^4 (static initialisers 0x1800df080 -> 0x180147f80 -> 0x1800df0c0; 1e-11 slack). GD&T
  value FUN_180061530 case 4: unchanged when FUN_180035bb0(new, old, 1e-4). Stored by FUN_1800600c0 -> FUN_18005e170 ->
  SetPropertyTolerance (+0xb0); the token text by the tolerance writer (prb_tolerance_build). A row marked Default (0x100) / None (0x200)
  shows "<< %s >>" (Default Rectangular 32009 / Default True Position 32001 / Default 32007) / "<< None >>" (32008); how it leaves that
  state: NOT DECODED, read-only here. A field whose element nEditFlags lack its bit (2 upper, 4 lower; GD&T 4 = value) is refused.
  Port: prb_tol_set ("E:upper|lower|value=V"); the Qt grid gives an editable tolerance one child row per field (labels ours; the
  viewers' own layout NOT DECODED).
- **Oracle** (tools/tests/probe_dlg_cases.txt, run with `probe_edit_test.sh --run`, Wine on OUR archive; outputs copied to
  ~/mastercam-re/work/probe/oracle/cases so the default run checks them): Update 0x15 "4", "4!5~|x" (-> "45x"), Ex2 "7"; Cycle 0x19
  upper 0.1 / lower -0.2 / lower 0.3 (swap) / upper 0.05005 (no change), 0x1a Z upper, 0x1b lower, 0x20 GD&T value 0.3: moves MATCH
  and SaveOperation text IDENTICAL on all 11 (Renishaw reads and re-writes our tokens unchanged; the swap / threshold rules themselves
  are from the decode above). Point 0x4 (a Default tolerance): refused.

### 16.2 Apply, Help and the panes
(2026-12-16: tree labels, icons, grid order, position display and the help texts: formats/probe_dialog.md 4, 5.)
- **Apply (12321)**: enabled in dialog 101's resource; no command handler for it in the message map chain (CMCProbeDlg 0x180035d10 ->
  MCDialog -> UIDialog): clicking does nothing. Ported so (enabled, no action).
- **Help (9)**: MCDialog OnHelp -> LaunchHelp -> get_dialog_help(26, 101) = "MCProbe.chm", HH_HELP_CONTEXT 101 (the chm's #IVB map:
  McProbe\Probing_Dialog_box.htm). The app has no help viewer (like the backplot Help, cui_backplot.c): NOT PORTED, disabled.
  FUN_180001370's inside: NOT DECODED.
- **Tree pane** (pvwProgramViewer): an item's fields FUN_180089bb0 = GetNameOfStatementType (+0x158; string 0xbe9 when it fails) and
  GetName (+0x18); icons from bitmap 104 of PP_resResources_EN by GetStatementIconIndex (Point 1, Line 2, Circle 3, Plane 4,
  WebPocket 7, Cycle 0x10, GCodeBlock 0x11, Report 0x12, Update 0x13, If 0x1a, Else 0x1c, Goto 0x1d, Label 0x1e). How the label is
  composed from them (the "%s: %s" / ": " concatenations at l.57737 / 79413 / 80965 / 81167 of the dump belong to other items): NOT
  ESTABLISHED - the tree keeps the name (ours). Icons: NOT PORTED (the bitmap would come from the user's DLL at run time).
- **Grid pane**: a row's name = the full property name, "a|b" shown "a : b" (PP_prpPropCollection l.47404 / 47462 "%s : %s"); the value
  = the token text without units. Grid order / grouping, POSITION display: NOT DECODED (ours as before).
- **Help pane 1003** (CprpInfoViewer): group box "Help information" (32005) + rich text + a metafile picture, the text by (state,
  property id) registered per class (e.g. Point 4 -> 928 rectangular / 1125 GD&T, 7 -> 930, Cycle 0x1b -> 2022). The registration
  table is not extracted and the paint is NOT DECODED: the pane stays empty.

### 16.3 Load step: Update 0xb == 5 and the Plane axis flags
> Superseded 2026-12-16: the Cycle copy and the Plane axes below are ported (an Update naming a Plane is no longer refused; upd_pl_b5
> matches a new Wine run, moves and text). Still refused: an angle Update that needs the CS's rotation. formats/probe_statements.md.
- **Update 0xb == 5** (FUN_1801e9bc0 l.299931-300050, FUN_1801ebe90): 0xd := 2 (FUN_1801e6440); T = the statement prop 5 names; its
  slot 75 gives a / b / c for 0x19 / 0x1a / 0x1b (0 when not found: Point 0, Arc 0, Web-Pocket c); SetReadOnly(0x19..0x1b, 0); a or b:
  the CS prop 0x1d names, |GetRotationAngle| > DAT_18044af68 turns both on (GetRotationAngle = acos((X.x + Y.y + Z.z - 1) / 2) 180 / pi;
  CS manager state: NOT PORTED - refused; only a Plane sets a / b); exactly one on: that prop SetLong 2 + SetReadOnly(1); 0x10..0x12
  flags 0; FUN_1801e62a0 per prop (0x19..0x1b visibility only). FUN_1801ebe90 then: 0x1e SetReadOnly(-1). 0xb == 1: 0x20 read-only =
  (original 0xd == 3), 0x1e read-only 0 (added for 0xb 1 too).
- **Cycle copy** (FUN_1801ebe90, 0xb 1 / 5): P = the statement whose id is F +0x44 (F = the one prop 5 names; +0x44's meaning NOT
  ESTABLISHED, cf. 15.11); when P is a Cycle and the original 0xd is 2 / 3: 0x1f := Cycle 0x28 and 0x20 := FUN_18003cd40(0x1f) (the CS
  manager's WCS text of that name, FUN_1800f91d0; "<< %ls >>" of string 0x879 when not found); 0xb 5 with original 0xd 2 also 0x1d /
  0x1e. Not a Cycle: a probe-database lookup (type 0x120e0000, +0x298). Ported only where it changes nothing: every Cycle of the op
  names (0x28) what 0x1f (and 0x1d) hold; otherwise refused.
- **Plane slot 75** (FUN_18012c650 l.179896): p = 4 + inch; |+0x98| == 0 regenerates the Plane (FUN_1801306f0: +0x428 = +0x98 = the
  gen_plane normal; it also rewrites props 0x10 (= n), 0x11 (read-only), 0x13 and 0x24..0x27 - partly NOT DECODED); flags 0x10..0x12
  = |n_i| > 0 at p decimals; 0x19..0x1b on when the angle between n and that axis is within [60, 120] at 4 decimals. Because the load
  always regenerates (+0x98 is a run-time field) and the rewrites are not decoded, an Update naming a Plane stays refused (0xb 1 and 5).
- **Oracle** (Wine, `--run`): upd_pt_b5 (Ex1 op 7 Update2 -> 5) and upd_wp_b5 (Update6, Web-Pocket: 0x1b = 2 read-only) moves MATCH,
  SaveOperation text IDENTICAL; upd_pl_b5 (Ex2 op 8, a Plane): our load step refuses (the dialog says NOT DECODED); Renishaw's text
  differs in 7 visibility bits (0x15..0x18, 0x1c hidden, 0x19 / 0x1a shown). The 42 earlier cases unchanged (22 / 22 MATCH, saved text
  22 / 22).

### 16.4 Posting (PRB-9 / 10 / 11)
SaveOperation's "v26" text, the CS manager lines (UpdateWcs, fixMatrix, OrthoNormalize, CprgCSManager::Save) and the Wine stage1 oracle:
formats/probe_post1.md 1.5 / 1.6 / 5.3; the mcpost probe items (tool list probe entries, wrtt 1056, comment_probe$ return 2, ReadNci
+0x24da, the past-the-end record): probe_post1.md 2.4 / 2.5 / 5. Posting: on since 2026-12-16 (PRB-8).
