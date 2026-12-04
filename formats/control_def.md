# Control definitions (.mcam-control) and the control a part stores

MD-1 part (2) (formats/user_decisions.md, 2026-12-03). Reader: `viewer/ctrl_read.[ch]`. Dump / oracle tool: `viewer/ctrl_dump`
(`make -C viewer ctrl_dump`). Sources: mccontrol.dll (`~/mastercam-re/work/mp/prm/mccontrol_all.c`), mcmachinedef.dll
(`mcmachinedef_all.c`), mccore InitOperation (`decomp/mccore_ops.c`). Addresses are the Mastercam 2017 DLLs' image addresses.

## 1. Framing

A .mcam-control file is the same entity database as a part: records of `u32 length` + the record (ent). The reader walks the
records with the part reader's skips (0x200 sub 0xF group table, sub 0xE blocks, 0x20000 solid blobs) and collects:

| record | ent +0x2c sub | size | what |
|---|---|---|---|
| CNC_MACHINE_ID | 22 | 5000 | a part's machine (record = CCNCMachine - 0x70): +0x68 Type, +0x8ac CtrlDefFile, +0x9b1 PostProcFile, +0xe94 Ctrl_ent_idn (formats/mcam.md) |
| CNC_CONTROL_ID | 23 | 0x22c | the control (one per file / per machine in a part) |
| control page | 24 | 0xed0 | one page; its struct at ent +0x80 (ReadEntToControl @18003ae00) |

Control record (sub 23): +0x34 ent id; +0x68 control_type and the manufacturer name at +0x78 (CCNCControl::SetMainPageManufacturer:
struct +0x10 of the block at +0x68); +0x6c self id; +0x70 first page's ent id; +0x74 i16 control type; +0xf4 = this+0x208.

Page record (sub 24) header:

| ent | type | meaning |
|---|---|---|
| +0x68 | i32 | page number 0..11 |
| +0x6c | i32 | post id: the page-3 post record +0 of the set (0 = the "NONE" set) |
| +0x70 | i32 | previous ent id (page 0: the control) |
| +0x74 | i32 | next ent id (page 11: itself) |
| +0x78 | i16 | control type |

The bytes after each page's struct inside the 0xed0 record are stale (e.g. pages 4 / 7 data +0xbdc): not read, not compared.

## 2. Page sets and how Mastercam picks one

A file holds one 12-page set per (post id, control type) - default.MCAM-CONTROL holds 10 (posts 0x4cd44e / 0x4e22ff / 0x4defb9 /
0x48c3fe with types 0 / 1 / 2 / 4 / 3, and the post-0 sets of types 0 / 2 / 4 / 1 / 3). A part holds one set per machine.

- Control type: CCNCMachine::MachTypeToCtrlType @180076420 - machine type 2 (lathe) -> 4 when NumRotaryAxes > 0 else 2; 3
  (router) -> 1; 5 (wire) -> 3; anything else -> 0 (`ctrl_type_of_machine`).
- NumRotaryAxes(NULL op, 0) @18006c0b0 = FindComponentsByType(this, list, 5, -1, NULL) @180069090 =
  CMachineComponent::FindComponentsByType(MachineBase, list, 5, 5, 0, 1) @18008aca0: the base component, then its subtree (children
  via vtable +0x50 and the siblings +0x70 of every descendant; not the base's own siblings); a component counts when
  CMachineComponent::Type @18008fec0 (params +0x7c) is 5. Type in the file: ASSOC 12 ent +0xe4; ClassEnt (ASSOC 38) the second u32 of
  archive field 4, 153 bytes before the MdComponentId (machine_def.md 2.2). Ported: viewer/ctrl_mdef.[ch] (`ctrl_mdef_num_rotary_axes`,
  `ctrl_mdef_ctrl_type`, on an mdef_read machine). Checks (tools/tests/ctrl_mdef_test.c): the 619 corpus machines whose stored
  control set was found - the type it gives = the stored set's +0x78 type, 619 / 619 (22 lathes, all 4); the 92 disc definitions
  (CNC_MACHINES): each one's control file (A22 ent +0x8ac with .mcam-control) has a post list for the type it gives, 92 / 92 - the
  2-axis lathes (0 rotary axes) -> 2, their controls hold only type-2 sets; C-axis / mill-turn lathes (1, 2, 4, 6) -> 4.
- Post list: GetInternalPostListFromFile @180037360 - the page-3 records of the type, "NONE" paths skipped. Page 3's struct is
  file_postlist_ctrl (0x21c): +0 id, +4 status short (SetControlPostStatus), +0x14 path (TokenToPath) (`ctrl_posts`).
- File rule: ReadControlTypePostFromFile @18003a690 reads the pages whose +0x6c = post id and +0x78 = type. The post id comes from
  GetRecordFromPost @180038950: the post-list entry whose path matches the name over strlen(name) (_mbsnicmp), else the zero
  record (id 0) (`ctrl_select_file`). CCNCMachine::InitCtrlFromFile passes "NONE" (mcmachinedef.dll .rdata DAT_1801f29b4).
  Measured: parts store the set of the machine's own post (MPFAN -> 0x4cd44e), so the oracle selects by the machine's post.
- Part rule: WriteControlToDB @18003d840 writes the set with post id 0 (this+0x20c = 0) and the type at +0x78. Its pages are
  found by the chain - control +0x70 -> page 0, page +0x74 -> next, the last page's next = itself, page 0's +0x70 = the control
  (`ctrl_select_db`, `by_link = 1`) - or by the id rule ent id = control id + 1 + page. Corpus: the chain and the id rule
  agree for all 1525 controls in parts / defaults / templates / operation libraries (the "link field NOT DECODED" note in
  mcam_load.c / mp_prm.c now cites this). Inside .mcam-control files the sets are not laid out by the id rule (50 files):
  there only the +0x6c / +0x78 keys count.

## 3. Page map (ReadEntToControl @18003ae00; sizes from the CCNCControl::Set* copy loops, (k-1)*0x80 + tail)

| page | struct (offset in the page struct) | size | setter |
|---|---|---|---|
| 0 | tolerance_ctrl | 0x1b8 | SetTolerance @18003d130 |
| 1 | communication_ctrl | 0x220 | SetCommunication @18003c1b0 |
| 2 | file_ctrl | 0xe50 | SetFileCommon @18003c7b0 (after ControlTokensToPaths) |
| 3 | file_postlist_ctrl | 0x21c | ReadEntToControl default case / GetRecordFromPost |
| 4-7 | nc_dialog_{mill,router,lathe,wire}_ctrl | 0x10a each | SetNcdialog_M / _R / _L / _W @18003cb00 / cb80 / ca80 / cc00 |
| 8 | nc_output_ctrl | 0x238 | SetNcoutput @18003cca0 |
| 9 | worksys +0 (0x10a), tool +0x10a / toolMT +0x21e (0x114), linear +0x332 / MT +0x440 (0x10e), arc +0x54e / MT +0x66e (0x120), rotary +0x78e (0x106), feed +0x894 / MT +0x9a8 (0x114), comp +0xabc (0x10e), subs +0xbca (0x116), misc +0xce0 / +0xce2 / +0xce3 | | SetWorksys @18003d2b0, SetTool @18003d1c0, SetToolMT @18003d230, SetLinear(MT) @18003c8d0 / c950, SetArc(MT) @18003bfe0 / c060, SetRotary @18003cf90, SetFeed(MT) @18003c6d0 / c740, SetComp @18003c230, SetSubprogram @18003d020, SetMisc* @18003ca20 / ca30 / c9f0 |
| 10 | gen cycles +0 (0x10e), drill +0x10e / MT +0x21a (0x10c), lathe cycles +0x326 (0x128) | | SetCyclesGen @18003c490, SetDrill(MT) @18003c5e0 / c660, SetCycles_L @18003c520 |
| 11 | wire lead +0 (0x110), cut +0x110 (0x106), corner +0x216 (0x10e), reverse +0x324 (0x128), aux rev +0x44c (0x122), taper +0x570 (0x120), nocore +0x690 (0x88) | | SetLead / SetCut / SetCorner / SetReverse / SetRevAux / SetTaper / SetNocore |

The "MT" structs are the ones CCNCMachine hands to mill ops on a lathe machine (CtrlToolInfo(1) = GetToolMT; InitOperation
mccore_ops.c l.1667-1685); the others serve every other op.

### Decoded fields (ctrl_read.c FIELDS; `ctrl_dump FILE TYPE` lists them with values)

- Tolerances (page 0): mtol / chord / vert / xtol / ltol / minarc / minrad / maxrad / helix / arc tolerances, inch + metric
  doubles at +0..+0x98; atol +0xa0, max_atol +0xa8, trunc_mtol +0xb0 (post variable names from CPostMachineInfo::InitialAssignFromCD
  @1800b32b0, mp_prm.c OVR).
- Files (page 2, file_ctrl): +0 error_msg, +2 err_file, +4 short (CallReadOpInfo & 0xfffd), strings of 0x104: +6 NC folder,
  +0x10a NCI folder, +0x20e setup sheet, +0x312 post executable, +0x416 / +0x51a operation library inch / metric, +0x61e /
  +0x722 operation defaults inch / metric (the defaults-library pointer), +0x826 misc values chook, +0x92a wire aux chook,
  +0xa2e / +0xb32 tool library inch / metric, +0xc36 NC suffix; +0xd3a run components, +0xd4a quiet re-initialisation.
- Post (page 3): +0 id, +4 status, +0x14 path.
- NC output (page 8): +0 / +8 / +0x10 seqno / seqinc / seqmax doubles, +0x18 maxnccomment, +0x1a / +0x1c dec_seq left / right,
  +0x1e spaces, +0x20 eob, +0x128 absinc, +0x129 output operation comments (CCNCMachine::OutputOpComment @180077910),
  +0x12a..+0x132 comm filters, fastmode, omitseq, sub_seq_typ, use_dec_seq, omitcrlf, use_alt_eob.
- NC path (page 9): worksys +0 workcoord / +2 tplanemode / +4 maptomachview; tool registers (+0x10a / +0x21e): +0 register type
  (AddToToolRegister), +4 length offset add, +6 diameter offset add, +0xa home position source, +0xc use head number; linear:
  +0 rapid mode, nobrk / cutmode shorts; arc: arctype - 1, breakarcs, helix_arc, arccheck, do_*_arcs, do_full_arc*; feed:
  feedtype3 / 4 / 5, rotfeed4 / 5, inversefeed, convert_rpd, +0xd adjust arc feedrates (AdjustArcFeedrates(1), mill feed only);
  comp: +8 / +9 (section 4); subs: sub_level sources.
- Cycles (page 10): rtnrefht, peckacel x 100, bdrl_use_lead, has polar / cylinder / high-speed cycle, usecan_lathe; usecan*
  flags of both drill structs.
- Wire (page 11): +0x21e g60_mode.

NOT DECODED (raw bytes, compared but not named): communication_ctrl (page 1), the nc_dialog structs (4-7), the rest of
rotary / subs / misc / wire structs, FileNameIsNone's exact rule (ours: a file name NONE or NONE.<ext>).

## 4. Values the ops use (ctrl_read.h CtrlParams, McamFile.ctl_prm)

GetToolChgPos (for tool +0xa = 2 or a new op without a defaults op): CCNCMachine::GetToolChgPos(op, out, 0, NULL) @180069b20 -
AxisCombinationFromID(op +0x11bc, 0) (not found: index 0), CAxisCombination::GetToolChgPos(out, IsMetric) @1800143b0 =
MachinePosition this +0x1ec8 + 0x308 * (metric ? 1 : 0) (VerifyUnitsAndIndex), AxisCoordinateValue 1 / 2 / 3 = +0x100 / +0x120 /
+0x140; then AddWCSOriginToPt3D(op +0x6d0) and view_to_world(op +0x6d2). In the file (CAxisCombination::GetFromFile @180013ec0,
SetParams @180118740): the A26 record's ent +0xe0 + 0x2f0 * idx is the position's params, X / Y / Z at +0xf8 / +0x118 / +0x138 (the
same bytes viewer/lathe_axis.c la_tool_chg_pos reads for the lathe rapids). Disc definitions: mill / router (10, 10, 10) inch,
(250, 250, 250) mm; lathes (10, 5, 0) / (250, 125, 0); wire (0, 0, 10) / (0, 0, 250). Not wired into cam_defaults: no control in
the corpus or on the disc takes that branch, and every op type made here has a defaults op (CD-2).

| value | where | user | source |
|---|---|---|---|
| comp +9 | page 9 +0xac5 (ent +0xb45) | a new op's +0x56c (record 0x5d4 "Optimize cutter comp in control"), set after the defaults op is read (default_ops_get, l.1400-1410) - ported in cam2d.c cam_defaults, on (CD-5 answered 2026-12-03) | InitOperation mccore_ops.c l.1463-1476, CCNCMachine::CtrlToolComp @1800734d0 -> CCNCControl::GetComp |
| comp +8 | page 9 +0xac4 | a new op's +0x1309, only with GetProdEnableBits & 0x10 (not set here) | same |
| tool +0xa | page 9 +0x114 / +0x228 | a new op's home position: 2, or no defaults op copied (default_ops_get's out flag, set only when it copies the defaults op, decomp/mccore_grpsettings.c l.5180) -> GetToolChgPos into op +0x870, +0x868 = !lathe machine; 1 -> +0x868 = 2; else (0) the defaults op's home position stays. Every control in the corpus (1360 part controls) and on the disc (54 sets) holds 0 - so a new op keeps the defaults op's home position (cam_defaults), as Mastercam. GetToolChgPos: see below | InitOperation l.1660-1693 |
| output op comment | page 8 +0x1a9 (+0x129) | the 1008 comment of Transform ops' copies (cam_xformop.c) and the post's comments | CCNCMachine::OutputOpComment @180077910 |
| seq / dec_seq / arc / feed | pages 8 / 9 | the post (mp_prm.c reads them itself through the OVR table) | InitialAssignFromCD @1800b32b0 |

## 5. Oracle: our parse of the file = the part's stored set

`ctrl_dump --compare DIR -q PART...`: for each machine of each part naming a *.mcam-control found in DIR (here the shared
`CNC_MACHINES`), the file set chosen by (the part's stored type, the machine's post) against the part's set, struct by struct.
Normalisations (the stored copy went through ControlTokensToPaths, SetFileCommon's existence checks and DetermineFilePathName's
suffixes, e.g. `MILL_MM.OPERATIONS-7` -> `...\Mill_mm.mcam-operations`): page-2 paths by upper-case stem without the extension,
folders by their last component, the NC suffix exactly; page 3 by the post's file name; other pages byte-wise inside the struct
extents.

Corpus (the 4914 non-.mcx files of the corpus, 2026-12-03): 903 machines name a control file found on the disc.

| source | machines | identical | note |
|---|---|---|---|
| the user's parts (`<windows>/Users/<user>/Documents/cad/mc-test01.mcam`, 2 machines) | 2 | 2 | made on this install |
| <cad-files> samples | 616 | 197 | the rest: other installs' settings |
| ~/mastercam-re/files | 216 | 0 | other installs |
| shared Mcam2017 libraries (CNC Software's tool / ops / defaults files) | 69 | 0 | the same few fields every time: quiet flag (+0xd4a), comm +8 / +9, seqinc, atol / ltol, err_file, nc_dialog M +0 / W +6, arc settings - made from another version of the control files |

The differing fields across the corpus are settings (seqinc, comm baud, atol / ltol, dec_seq, helix / breakarcs / arctype, tool
registers), not layout: every differing part's set parses into the same structs. Run on 2026-12-03: the reader moved into the
build unchanged, 903 / 199 again.


## 6. Writing the control into a part (mdef-read4: viewer/ctrl_write.c)

CCNCMachine::SaveControlToDb @18005ae70 (mcmachinedef) calls CCNCControl::WriteControlToDB @18003d840 (mccontrol) with the machine's
CtrlDefFile, its Ctrl_ent_idn (0 when it has none), PostProcFile and MachTypeToCtrlType @180076420 (mill 0, router 1, wire 3; lathe 2,
or 4 when NumRotaryAxes(NULL, 0) @18006c0b0 counts a component of type 5 = A12 ent +0xe4; a ClassEnt component's type is NOT DECODED and
is not counted). WriteControlToDB sets this +0x18 = the post, +0x144 = the type, memsets this +0x4280 (0x21c, the active post record)
and copies the post to +0x4294, post id 0. Then one of two paths.

### 6.1 No stored control: AddBase + AddNewData + RewriteLink (`ctrl_write_db`)

- Each record is a zeroed 0x2938-byte ent, 0x4000, stored by StoreEntControlFileDB @18003d330 in mode 2 (store_ent_assoc): +4 = 0,
  sel bits 1 / 0x100, +0x20 = 0, the session's colour / level, the version stamp +0x48..+0x4e; +0x2c the ASSOC type, +0x34 the
  next id. RewriteEntControlFileDB in mode 2 runs rewrite_ent_assoc(ent, 1): +0x30 = the time.
- AddBase @180031390 (ASSOC 23): +0x78 = GetMainPageManufacturer (strcpy_s 0x78), +0xf0 / +0xf4 = this +0x204 / +0x208 (in-memory:
  +0x208 is the stored control record's +0xf4 on a load from a part; set from a file, NOT DECODED: taken from the file's control
  record).
- AddNewData @180032950, one Add* per page 0..11 (AddTolerance, AddCommunication, AddFileCommon, AddPostToDB, AddNcdialog_M / R / L
  / W, AddNcoutput, AddNcPath, AddNcCycles, AddNcWirePath): each a zeroed ASSOC 24 with +0x68 = the page and the page's struct
  copied in by its Get* (the extents of section 3; the rest of the record stays zero - so the file's +0xc5c on pages 4 / 7 is 0 in
  the part).
- Page 3, AddPostToDB @180032bb0: +0x68 = 3, GetActivePostFile @1800361f0 (+0x80 = the id 0, +0x94 = strcpy_s(0x104) of the post),
  PathToToken(+0x94, 0, 0, 3) when get_user_type() == 2 (2 on the user's install: the parts' tokenised post paths).
- RewriteLink @18003b860: the control +0x6c = its id, +0x70 = the first page, +0x68 = this +0x20c (0), +0x74 = the type; each
  page +0x70 = the previous (page 0: the control), +0x74 = the next (the last page: itself), +0x6c = 0, +0x78 = the type. The
  control's +0xf8 + 4 page = the page ids.

### 6.2 A stored control: RewriteUpdateEnt (`ctrl_rewrite_db`)

The control record found (FindBaseDB): GetMainPageManufacturer and +0xf0 / +0xf4 over it, RewriteEntControlFileDB. Each page along
the chain (at most 0x32): RewriteUpdateEnt @18003b950 writes the page's Get* over the record **as read back** (bytes beyond the
struct stay as stored), then RewriteEntControlFileDB (mode 2: +0x30 = the time). Page 11 in mode 2 zeroes ent +0x4ea..+0x52a.
Page 3 (param_3 0): this +0x4280 = GetRecordFromPost(post) @180038950 - the first record of the post list whose path matches the
post over strlen(post) (_mbsnicmp); none -> zeroed, +0x14 = the post, +4 = 0 - copied over +0x80 (0x21c bytes), then PathToToken
for user type 2. The post list is GetInternalPostListFromFile @180037360 over the control definition file (opened by OpenControlRead
in ReadControlTypePostFromDB @18003a260, i.e. on a part's load): each page-3 record of the type, its 0x21c-byte file_postlist_ctrl,
TokenToPath(+0x14, 0, 0, 3) in place, +4 = SetControlPostStatus("NONE", path) @18003c300 (1 if the file exists; else 9 for a NONE
name or one starting "NONE"; else 8); NONE entries left out unless this +0x140 & 0x80 (not modelled). With all 12 pages present
neither AddNewData nor RewriteLink runs: ids and links are kept.

### 6.3 Page 2 byte by byte (CD-3's normalisation)

The record's 0xe50-byte file_ctrl goes through, in place in its 0x104-byte fields (so the bytes after each new NUL stay):

1. ControlTokensToPaths @1800498f0: TokenToPath (mastercam.dll @180161300 -> @1801611f0: "%MCAMDIR%" at index 0 -> GetDir(id) + the
   rest, strcpy back) with the AppDirIDs NC +6 / NCI +0x10a: 4; setup sheet +0x20e: 3; post exe +0x312: 7; op libraries +0x416 /
   +0x51a, op defaults +0x61e / +0x722: 3; misc values / wire aux chooks +0x826 / +0x92a: 7; tool libraries +0xa2e / +0xb32: 3; then
   the project folder (prjToken) on NC, NCI, the op libraries / defaults and the tool libraries.
2. SetFileCommon @18003c7b0 (copied to this +0x3430): dir_exists(NC / NCI) else dfltNCPrefix / dfltNCIPrefix; file_exists(setup sheet
   / post exe / misc chook / wire aux chook / tool libraries) else the default's FullPath; DetermineFilePathName @180035e90 for the
   op libraries (op_suffix ".mcam-operations", mccore @1812e87f0) and defaults (dflt_suffix ".mcam-defaults", @1812eb030):
   reduce_filename (mccore @1806f4180) + build_filename_s (@1806f1f00) -> folder + name + suffix; that file if it exists, else the
   field if it exists, else "" (e.g. `MILL_INCH.OPERATIONS-7` -> `MILL_INCH.mcam-operations`). The defaults are
   CSystemProductFile::FullPath(dflt*, ConvertTypeToProdType @180035340) - the type this +0x144 (the argument is not used): 0 -> Mill,
   1 -> Router, 2 / 4 -> Lathe, 3 -> Wire - i.e. the user's config 2301 + 50 k + slot (0 tool library: inch mcamx.config, mm
   mcamxm.config; 5 post exe; 6 setup sheet). dfltNCPrefix / dfltNCIPrefix / dfltMiscValsChook / dfltWireAuxRegChook have no
   config item (MD-4b, decoded 2026-12-03): InitDefaultFilesAndPaths @180159350 -> CSystemProductFile::InitDefaults @180159ff0
   case 0x14 / 0x13: Format("%s%s", "Mill\" | "Lathe\" | "Router\" | "Wire\" (0x18086b0f0), "NC\" (0x18086c540) / "NCI\"
   (0x18086c130)); case 10: "Chooks\" (0x18086aed0) + "None" (0x180871a90) + ".dll"; dfltWireAuxRegChook (a CSystemFile):
   "Chooks\" + "None" (0x18086ab80) + ".dll". CSystemFile::InitDefaults @180453b30 puts MCDir in front - ReadMCDirFromRegistry
   @180163fb0: "Software\CNC Software, Inc.\Mastercam 2017" value Directory (HKCU, then HKLM), else the app's GetDir(2); the
   user's NTUSER.DAT: "C:\Program Files\mcam2017\" - and checks PathExists (the folder, PathIsDirectoryA), else
   ForcePathToCurrentDir @1804537a0 (the process's current folder + the name: not modelled, the field is kept with a note).
   Ordinal_1502 (mfc140) is CString operator= (ReadMCDirFromRegistry assigns preXMR1Keys' full key names with it), so case 10's
   folder is "Chooks\" in every slot. Ours: ctrl_write.c, CtrlWriteEnv.mcdir (the app: paths.conf `program`, MD-4a).
3. AddFileCommon @180031600 / RewriteUpdateEnt case 2: GetFileCommon back, ControlPathsToTokens @1800495f0: PathToToken
   (@18015d220, upper-case compare) with the AppDirIDs of step 1, except the post exe: 2.

AppDirs (InitAppDirsToDefault @18028c230, ReadAppDirsFromRegistry @1802929e0): 2 = the current folder after SetCurrentDirectory
(the program folder), 7 = the exe's folder, 3 = SharedDir, 4 = UserDir (HKCU), 5 = UserDir + "config\". The user's: 2 / 7
`C:\Program Files\mcam2017\`, 3 `C:\Users\Public\Documents\shared Mcam2017\`, 4 `C:\Users\<user>\Documents\my mcam2017\`.

Example (mc-test01 NC folder): file `%MCAMDIR%MILL\NC\|MDIR%MILL\NC\|ts\my mcamx7\MILL\NC\` -> expanded `C:\Users\<user>\Documents\
my mcam2017\MILL\NC\` -> part `%MCAMDIR%MILL\NC\|uments\my mcam2017\MILL\NC\|ILL\NC\` ('|' = NUL).

### 6.4 Oracle: `ctrl_dump --write DIR [-q] PART...`

Each machine of each part naming a control file in DIR: the file's set written as above with the part's control id, the session
values (colour, level, stamp, units) of the part's control record, on this install's host (the registry folders above, files on
the Windows disc; the program folder `C:\Program Files\mcam2017` is not on the disc: paths under it count as found - the parts keep
them). The path: a page 3 with a post id was written by the rewrite (6.2), else by 6.1. Compared byte by byte except +0x20 / +0x30.

| machines (corpus of section 5, 2026-12-03) | result |
|---|---|
| the user's mc-test01 machine 79 (6.1) and 116 (6.2) | **byte-exact, every byte of all 13 records** |
| the other 197 identical machines (other installs) | 186 equal but for the bytes after the page-2 / page-3 path strings (the expanded remnant holds that host's folders, e.g. `...endel\Documents\my mcam2017\`); 11 also the inch tool library's default name (`Mill_Inch.Tooldb`: that host's config 2301; ours `Mill_Inch.tooldb`) |
| any other field | 0 |
| 704 non-identical machines | 702 differ in settings (section 5), 2 in a path string |

The machine group oracle (`MDEF_CONTROL=1 mdef_dump --oracle PART`, machine_def.md 6.2) now writes the control too (6.1, through
`ctrl_write_machine`): mc-test01 machine 79 equal with all 13 control records (only the user-added Stock component differs); the 3
exact corpus groups equal but for the NC / NCI slack of their hosts' UserDir.
