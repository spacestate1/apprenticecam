# Machine definition files and the machine records of a machine group

Mastercam 2017 machine definitions (`.mcam-mmd` mill, `.mcam-lmd` lathe, `.mcam-rmd` router, `.mcam-wmd` wire; the X-era `.mmd-9` /
`.lmd-9` are the same format, older versions) and the records a machine group gets from one (user decision MD-1 part 1).

- Code: `viewer/mdef_read.[ch]` (reader + port of the save), `viewer/mdef_dump.c` (dump / oracle; `make mdef_dump`).
- Addresses: mcmachinedef.dll (2017) unless named. Decompile: `~/mastercam-re/work/lathe/mdef/mdef_all.c`. The mastercam.dll path
  helpers were decompiled from `~/mastercam-re/ghidra` (project mc2017).
- Related: lathe_machine_group.md 149-244 (op_group +0x355 / +0x1170, LMG-1), machine_group.md, router_machine_group.md 1.1 / 1.9.
- The control (.mcam-control, ASSOC 23 / 24) is branch mdef-control's. Here it is only a path and an id slot (section 4, step 6).

## 1. Container

A definition file is an ordinary Mastercam database (formats/mcam.md): `u32 length` + ent records, header record (cls 0x200 type 8;
+0x6a / +0x6b version, +0x6f units 1 = mm). The machine is a tree of ASSOC records (cls 0x4000, type at ent +0x2c, ent idn at +0x34):

| ASSOC | record | used by |
|---|---|---|
| 22 CNC_MACHINE | the machine, body 0x1320 at ent +0x68 (= CCNCMachine +0xd8; ent = object - 0x70) | InitFromFile @1800581d0 |
| 12 MACHCOMP | a component, body 0xa10 (machine_component_type = CMachineComponent::Params, object +0x20) | InitComponentsFromFile @180056b70 |
| 38 | a ClassEnt component (ent +0x56 set): an MFC archive (section 2.2) | same |
| 37, 39, 40 | ClassEnt components too: CCNCMachine's component-ent switches (mcmachinedef l.62111-62118, l.195105-195108) take 0xc and 0x25..0x28 alike; 39 measured in the 2017 Mill-Turn tutorial parts (read since lathe-parthandling4, `MDEF_CLASSENT_SUB`) | same |
| 13 MACHGRP | a component group (component_group_type = object +8) | InitGroupsFromFile @180058970 |
| 21 | a group's parameter list entry (component_group_params, object +8) | CComponentGroup::InitParamListFromFile @1800a04c0 |
| 26 AXIS_COMBO | an axis combination, body 0x1e90 (object +8; ent = object + 0x60) | CAxisCombination::GetFromFile @180013ec0 |
| 15 ENTLIST | a list of ids: count +0x68, ids from +0x70 | combinations' component lists, the list of combinations |
| 29 DATA_STREAMS | 8 stream names, 0x50 each from +0x68 (record 0x2e8) | CDataStreams |
| 23 / 24 | control and its pages | not in a definition file; mdef-control |

Only the records reached from the A22 count. Definition files hold dead records too (old axis combinations, extra A29s).

The machine type is cnc_machine_type +0 (ent +0x68; CCNCMachine::Type @18007bb20): **1 mill, 2 lathe, 3 router, 5 wire**.
ProductType @180077f90 maps these to the products 0 / 1 / 5 / 2.

## 2. The graph (links)

### 2.1 Machine record (ASSOC 22)

| ent offset | object | field |
|---|---|---|
| +0x6e | +0xde | DefaultLatheWCS (i16; DefaultLatheWCS @180073730 zeroes it for a non-lathe machine when called) |
| +0x8ac | +0x91c | control definition (CtrlDefFile @180072ce0), 0x105 |
| +0x9b1 | +0xa21 | post (PostProcFile @180077dd0) |
| +0xab6 / +0xbbb | +0xb26 / +0xc2b | tool library inch / mm (ToolLibFile @18007bb00) |
| +0xcc0 | +0xd30 | material library (MatlLibFile @180076a10) |
| +0xdc5 | | comment |
| +0xe3d / +0xe8d | +0xead / +0xefd | TbState (0x50) / UseTbState (FixTbState @180075cb0) |
| +0xe90 | +0xf00 | own id (Machine_ent_idn; store_ent_assoc case 0x16) |
| +0xe94 | +0xf04 | control id (Ctrl_ent_idn) |
| +0xe98 | +0xf08 | base component |
| +0xe9c | +0xf0c | first component group |
| +0xea0 | +0xf10 | reference positions (ASSOC 15 / 20) |
| +0xea4 | +0xf14 | list of axis combinations (ASSOC 15) |
| +0xea8 | +0xf18 | machining modes |
| +0xeac / +0xfb1 | +0xf1c / +0x1021 | insert catalog inch / mm (InsertCatalogFile @1800760e0) |
| +0x10b6 / +0x11bb | +0x1126 / +0x122b | holder catalog inch / mm (HolderCatalogFile @1800760b0) |
| +0x1330 | +0x13a0 | machine MdComponentId: uid[16], group id +0x1340 |
| +0x1358 | +0x13c8 | byte, InitFromFile sets 0 |
| +0x135c | +0x13cc | DataStreams_ent_idn (@180061a30) |
| +0x1360 | +0x13d0 | DisplayMappedParams (InitFromFile sets 0) |
| +0x158 | +0x1c8 | FromMCExtensions |

No definition file on the disc has reference positions or machining modes (+0xea0 / +0xea8 = 0 in all 224 files). The port refuses
them.

### 2.2 Components

- ASSOC 12: `ent_idn_type` at +0x298 (params +0x230) holds own, next sibling, previous sibling, first child, machine (+0x2a8).
- MdComponentId (params +0x218 = ent +0x280): uid[16], group id +0x290, pad.
- Component type: params +0x7c (= ent +0xe4; CMachineComponent::Type @18008fec0). 0x12d is CToolSpindleComponent, which has a second
  MdComponentId at UParams +8 (UParams = params +0x4a0, @1800ca9e0), so its group id is at ent +0x520 (ctor @1800c8990 / @1800c8bf0).
- Traversal (InitComponentsFromFile @180056b70): self, then the first child (+0xc), then the next sibling (+4).
  - If a record's +0x49 is below 0x25, ent +0x2ad ^= 8. No file on the disc has such a record.
- ASSOC 38 (ClassEnt): the body is the archive MdComponent::Serialize writes (@180186b70, store branch). Its fields, in order:

  | # | field |
  |---|---|
  | 1 | class tags `ffff 0000 1100 "CMachineComponent"` and `ffff 0000 0b00 "MdComponent"` |
  | 2 | CString @+0xa50 |
  | 3 | CString name |
  | 4 | u32 +0x78, u32 +0x7c, u8 +0x80 |
  | 5 | 9 doubles +0x88..+0xc8, then the 3x3 doubles +0xd0 |
  | 6 | u8 +0x181, u16 +0x182 (view), u8 |
  | 7 | MdComponentId [24] |
  | 8 | ent idns (FUN_1801862e0): own, prev, next, child |
  | 9 | u32 machine |
  | 10 | the rest |

  `mdef_a38_uid_off` walks to the MdComponentId. The walk is checked: the own id there equals ent +0x34 in all 44 ClassEnt records on
  the disc.

### 2.4 Mastercam 2018 archives (ASSOC 38 schema 2, ASSOC 42) - from 2018 records, no decompile (user decision POST-2018)

Measured on tien.mcam (the one 2018 part with a lathe machine): ASSOC 38 turrets 382 / 388 and ASSOC 42 linear axes 374, 377 .. 379,
383 .. 385 ("Lathe Left Spindle Z Axis (-->+)", ...). Every field below is **from 2018 records, no decompile**; each is put at its 2017
offset (2.2, the CLinearAxisComponent accessors of mcmachinedef 2017, mdef_all.c l.132860-134729) where the 2017 layout has one.
Read by mdef_read.c `a42_params` (through `mdef_a38_params`, which returns 2 when the UParams were read); 2017 archives (schema 0) keep
the 2017 walk. ASSOC 42 is taken as a component subtype like 0x25..0x28 (`MDEF_CLASSENT_SUB`; the combinations' lists name these ids).

| # | field (2018 records) | 2017 counterpart |
|---|---|---|
| 1 | class tags `CMachineComponent` (schema 0), `MdComponent` **schema 2** (2017: 0) | - |
| 2 | CString (empty in every record) | this +0xa50 |
| 3 | CString name | Params +0 |
| 4 | u32, u32 type, u8 | +0x78, +0x7c, +0x80 |
| 5 | 9 doubles, 3x3 doubles | +0x88 .. +0xc8, +0xd0 |
| 6 | u8, u16 | +0x181, +0x182 view; 2017's u8 +0x184 is **not there** |
| 7 | MdComponentId [24], ent idns own / prev / next / child, u32 machine | +0x218, +0x230, +0x240 (the own idn = the record's in all 9) |
| 8 | 5 bytes (0 in every record) | 2017 writes 6 (u8 +0x244, u8 +0x245, u32 +0x248): which one is missing does not show - not mapped |
| 9 | u32 count + bytes (0x250) | the +0x250 blob (not read, as 2017) |
| 10 | f64 (0.1 in every record) | none (2018 only) - not mapped |
| 11 | class tag `CLinearAxisComponent` (schema 0); UParams = Params +0x4a0: | |
| 11a | CString, CString (the same letter twice: "Z", "X", "Y") | AxisLabel(0) +0x120, AxisLabel(1) +0x15c |
| 11b | per k = 0, 1: i32 (Z 1, X 2, Y 3), 33 bytes (0), i32 (2), 4 f64 (-1000, 1000, -1000, 1000) | Common(k) = UParams + 0x90 k: +0 WCSAxis / AxisDir (the 2017 records' values: Z 1, X 2, Y 3); the 33 bytes and the i32 not mapped; +0x18 .. +0x30 TravelLimits (inch min, max, metric min, max) |
| 11c | 2 bytes (0) | not mapped |
| 11d | i32 (Z 3, X 1, Y 2) | +0x198 MachineAxis (2017 records: Z 3, X 1, Y 2) |
| 11e | f64 1000, f64 25000; the archive ends here | +0x1a0 / +0x1a8 MaxFeedrate inch / metric |

Check: RapidFeedrate (lathe_axis.c la_rapid_feedrate) of tien's combination 412 (list 1 = 377 378 379 380 382) = 25000 = the G0 feed
of every stored tien op; InitToPostText's machine read (mdef_machine_read_ro) goes through 374: 1011 / 1012 = the stored ones
(lathe_toolnci_test.sh). The 2018 turrets (CTurretComponent after field 10) give their MdComponent part only.

### 2.3 Groups, parameter lists, combinations

- ASSOC 13 group, ent offsets: +0xe4 first parameter list, +0xe8 first component, +0xec own, +0xf0 next, +0xf4 previous.
  - uid +0xfd, group id +0x10d (MdComponentId at object +0x9d).
- ASSOC 21 parameter list: +0x70 own, +0x74 next, +0x78 previous, +0xec own (see 4).
  - Every group on the disc has exactly one entry (805 groups).
- ASSOC 26 combination:
  - groups at +0x1e40 / +0x1e44 (Group_ent_idn @180014510);
  - component lists at +0x1e48 / +0x1e4c (CompList_ent_idn @180012960);
  - wire (Type 5) also has the third group +0x1e50 and list +0x1e54;
  - five MdComponentIds at +0x1e58 / +0x1e70 / +0x1e88 / +0x1ea4 / +0x1ec0, with group ids 0x10 after each.

## 3. Loading (GroupMachineFromMDFile)

ReplaceTpGroupMachineDef → GroupMachineFromMDFile @1800f6340 → NewCNCMachineFromTpGroup(grp, 0, 2, 1) → CCNCMachine ctor
@180050830 → InitFromFile(grp +0x355, grp +0x1170, saveToDb, importGeo = 1). InitFromFile @1800581d0 does these steps in order:

1. SetUnitConversionType @18005c1a0: the first header record (cls 0x200, +0x68 = 8, +0x6a > 8, +0x6f < 2): +0x6f against IsMetric();
   different → m_UnitConversionType 3, else 0. Then ConvertUnits (section 3.1). **Ported** (`mdef_save_opts.units`).
2. Read the A22 (idn 0 = the first). Then:
   - +0x13c8 = 0, DisplayMappedParams = 0;
   - FixPathsAndFiles(!FromMCExtensions) (section 5);
   - FixTbState;
   - InitUid if the uid is undefined;
   - DataStreams_ent_idn = 0 (not FromMCExtensions): the file's A29 is not read.
3. InitNamedViewsFromFile, then the components, groups, combinations, reference positions and modes.
4. Per component, CMachineComponent::InitFromFile @18008ce10 runs ImportMCGeometry @1800b2520, then SaveViewToDb @18008ec80 (the
   view number at params +0x182), then the class's ConvertUnits (vtable +0x120). SaveViewToDb's plane search (decoded, not ported:
   the part's planes are not modelled; the oracle shows no +0x1ea difference where the part has the standard planes):
   1. view id > 0 and GetPlanePtrByID(id) exists: its matrix equal to the component's → kept; else CollectParallel → the first
      parallel plane's ShortID;
   2. else FindViewFromMDFileList(matrix, id): found, and the part's plane with that id exists and is equal → kept;
   3. else SearchPlanePtr(matrix) → its ShortID;
   4. else MakeInitXformViewName → FindNamedView / find_view_m makes a new view.
   CAggregateComponent::InitFromFile @180084730 and CDrillBlockComponent's then import the component's entities: an ASSOC 16 list
   (UParams +0 = ent +0x508) with its ASSOC 17 stations and their ASSOC 3 tools (ImportAggregateEntities @1800840d0: import_assoc_ent_
   ent_idn, the tool through Cnc::Tool::GetInternalToolSystem() vtable +0x130, one of its fields set to 9999). **NOT PORTED**: the tool store is the
   tool system's; ent +0x508 keeps the definition's id (12 corpus groups, section 6.3).
5. InitCtrl, FixCtrlNCPaths (control: mdef-control), InitializeAllEntIdnsUsedByMachine (all ids 0), MdComponentId::InitGroupId(the
   group's id) - every MdComponentId gets the op_group id. Also InitDynamics when Dynamics +0x40 <= 1e-12, FixMTPathsAndFiles and
   SaveChuckJawOrigins: not modelled (no difference traced to them).

### 3.1 ConvertUnits

Convert @1800f57d0: type 1 × 0.03937007874015748, type 2 × 25.4, type 3 × 25.4 if IsMetric() else × 0.03937007874015748, type 4 the
reverse; p_2d / p_3d per coordinate. The fields (object X = Params X - 0x20 = ent X + 0x48; UParams / GeoParams = Params + 0x4a0.. =
ent + 0x508..). Each class's ConvertUnits is the vftable{for_ClassEnt} slot +0x120 (read for all 30 component classes):

| class (type) | address | ent offsets (doubles; p_3d = 3) |
|---|---|---|
| CCNCMachine | @1800531c0 | A22 +0x100 (Dynamics +0x38) |
| CMachineComponent (all) | @1800884b0, if object +0xae8 (1 from the constructor @180086d00) | RefPt +0xf0, AnchorPt +0x108, InitPt +0x120, CurPos +0x1c8 (p_3d), +0x1e0 |
| CLinearAxisComponent (4) | @1800a7b50 | +0x550, +0x5e0 (PhysicalDir / ProgrammedDir +0x48) |
| CAggregateComponent (0x130) | @180083a40 | p_3d +0x510, +0x528; +0x550, +0x560, +0x578, +0x568 |
| CDrillBlockComponent (0x131) | @18009a5f0 | p_3d +0x510, +0x528 |
| CMultiHeadComponent (0xcb) / Piggy (0xcc) | @1800abab0 / @1800ac7a0 | p_3d +0x510 |
| CRectTableComponent (100) | @1800ad500 | +0x590 +0x580 +0x5a0 +0x598 +0x570 +0x588, TSlot +0x520 +0x510 +0x508 +0x528 +0x518 |
| CToolComponent (0xc9) | @1800c0ca0 | +0x578 (ToolLoc +0x68) |
| CLatheCenterComponent (0x192) | @1800a4f80 | +0x510 +0x520 +0x508 |
| CTailstockComponent (0x191) | @1800bcf80 | +0x548 +0x560 +0x550 +0x558 +0x530 +0x540 +0x538, +0x508 +0x510 |
| CChuckComponent (0x6a) | @180091100 | +0x518, Geo +0x540 +0x538 +0x528 +0x520 +0x530, +0x550 +0x558 +0x560 |
| CChuckJawsComponent (0x6b) | @1800941f0 | +0x580, p_2d +0x588, Geo +0x5a8 +0x5a0 +0x5c8 +0x5b0 +0x5b8 |
| CTurretComponent (0x12f) | @1800cd5b0 | +0x5b8 +0x5a0 +0x5a8, Geo +0x520 +0x538 +0x528 |
| CLowerGuideComponent (0xce) / Upper (0xcd) | @1800a9f60 / @1800d0460 | +0x520 +0x508 +0x510 / +0x530 +0x518 +0x520 |
| the others (stock, misc, base, rotary axis, guide bushing, wire table, fixture, ATC, steady rest; tool spindle @1800c8ef0, gang tool @18009d150 are copies of the base) | @1800884b0 | the base fields only |
| MdToolLocator / MdMTTailstock / MTTurretComponent (ClassEnt) | @180189fd0 / @1801a79c0 / @1801a8420 | **NOT PORTED** (archive fields); a note is written |

The session's IsMetric() when the group was made is the caller's (`units`). The oracle uses the part file's units, except where the
part's A22 +0x100 equals the definition's unconverted value (the part's units were changed after the group was made): 5 groups.
6 corpus groups are converted and get closer (CUBE 69 → 48 diffs, TUTORIAL 10 49 → 33, TUTORIAL 1_CYLINDRICALHELIX 39 → 28).

## 4. Saving: CCNCMachine::SaveToDb(1) @18005b2c0

The records are written in this order. Ids are the database's next ids in this order.

| step | records | rules |
|---|---|---|
| 1 | A29 | CDataStreams::SaveToDb @1800d4af0 → SaveToEnt @1800d4c30: zeroed ent, 0x4000, type 0x1d, names from Init @1800d4870 = "Stream %d (not used)" k = 1..8. The text is MCMachineDefRes.dll string 0x8c3; Init loads id 0x964, and that id link is NOT DECODED. The text is the same in every file. Length 0x2e8 measured. |
| 2 | components (A12 / A38), pre-order | ResolveRelationPtrsToEntIdsAndSaveToDb @18008df10: own; next set when the next sibling saves; prev = the previous sibling (AddToTree @180087920 sets the pointer to the last child); the parent's child = the first child; machine = 0 (zeroed id, the A22 is stored last). Group ids: +0x290 (+0x520 Tool Spindle). |
| 3 | per group: A21 then A13 | CComponentGroupParams::SaveToDb @1800a3760 and CComponentGroup::SaveToDb @1800a1cb0. next = the next one's id. **prev**: the code takes Params(prev) + 0x8c / + 0x10, which is the previous entry's *in-memory* prev (always 0), and corrects only the database copy of the entry being saved. So only the last group of a chain keeps a previous id. This matches the measured parts (g1 prev 0, g2 prev = g1). A21 +0xec = own (local_2870, record only). Group id +0x10d. |
| 4 | per combination: its component lists (A15), then the A26; then the A15 list of combinations | SaveAxisCombinationsToDb @180064060; CAxisCombination::SaveToDb @180017dc0. Group ids at the five MdComponentIds. With no combination, MakeDefaultAxisCombination @180063ad0 first builds one: the first IsToolStorage group (SetGroup 0) and the first IsPartHolding group (SetGroup 1), wire also an IsClassAndType(2, 3000) group (group 3); AddMachineComponents of each group's first component; AddAxisCombination. Not ported: CAxisCombination(this, -1, NULL)'s defaults are NOT DECODED, and all 224 disc files have a combination (160 one, 34 two, 30 four). |
| 5 | reference positions, machining modes | none |
| 6 | control | SaveControlToDb @18005ae70 → CCNCControl::WriteControlToDB: A23 + A24 pages, +0xe94 = GetBaseEntIdn. **mdef-control**: `mdef_save_opts.save_control` |
| 7 | A22 | SaveParamsToDb @18005b130: PathsToTokens, store, TokensToPaths; group +0x1170 = the machine id. |

Every record (store_ent_assoc, mccore @180034c80):

- +4 = 0, then sel_bit_turn_on 1 / 0x100 → `01 01`;
- +0x20 = 0 (the file position, written by the database);
- colour +6 and level +8 = the session's (store_ent);
- the version stamp (store_ent FUN_1802c4010 @1802c4010, mccore): +0x48 / +0x49 = 0x13 / 0x45, +0x4b / +0x4c = 1 / 5, +0x4d =
  IsMetric(), +0x4e = 0 - the globals FUN_1808c4ce0 @1808c4ce0 sets once (0x4513, 0x501, IsMetric(), 0); +0x4a = product_number()
  (@1808c4d20: licence bits 0x20 → 1 lathe, 0x10 → 2 wire, 0x40 → 5 router, 4 → 3, 2 → 4, 0x100 → 6, else 0) only while the
  CEntityIdNumbering state (DAT_1812d8368, SetState @1802c37e0) is on, else the zeroed buffer's 0. Ported: `product` / `metric` are the
  caller's session values. The part file writer FUN_1802c72c0 @1802c72c0 stamps every record again at each file save (all but +0x4a)
  and sets an A22's +0x1350 to the double 19.0 (ported).

The own-id slot per type is set by store_ent_assoc's switch: 0xc +0x298, 0xd +0xec, 0x15 +0x70, 0x16 +0xe90, ClassEnt Ent_idns.

## 5. Paths (FixPathsAndFiles @180075520, PathsToTokens @1800779c0, TokensToPaths @18007b880)

All rewrites are in place in the 0x105 buffers. The bytes after the new NUL stay as they were, and the oracle compares them too.

1. **TokensToPaths.** TokenToPath (mastercam.dll @180161300 / @1801611f0) turns a leading `%MCAMDIR%` into AppDir(3). It is applied
   to the control, post, material, and the tool, insert and holder files (inch and mm).
2. **Libraries** (tool, insert, holder × inch / mm, then material). MakeLibSearchPaths @1800767a0 builds the folder list:
   1. the file's own folder;
   2. the default's folder;
   3. GetDbFileFolder (@180157890), only if the part has a name;
   4. AppDir(1).

   FindFileInSearchPaths (@1801577e0) takes the first folder for which CFindMCFile::FileFound (@1801575b0) finds
   folder + PathFindFileName(file). If none does, the field becomes the default's FullPath. The write is strcpy_s.
3. **Control.** The name with MCCDFileExtension(0x13) `.mcam-control` is searched (MakeCDPostSearchPaths @1800764b0) in:
   1. GetDbFileFolder;
   2. the file's folder;
   3. GetPath(machDefFile);
   4. the default control folder;
   5. AppDir(1).

   If it is not found, the name as written is searched. If neither is found, the field is kept. The write is strcpy0, which zeroes
   the rest of the 0x104 bytes (measured: mc-test01 machine 79).
4. **Post.** The same folder list with GetPath(postProc). FindPostFileInSearchPaths @180074ec0 gives an index:
   - index < 2: the found path is used;
   - not found, or index >= 2 with m_ReplacePostOpt 1: GetPath(dfltPostProc) + name + extension.

   m_ReplacePostOpt is reset to 1 after every call; its registry read is NOT DECODED.
5. **PathsToTokens.** PathToToken (@18015d220) compares in upper case and turns AppDir(3) into `%MCAMDIR%` + the rest. The second
   pass: the project folder (geo_filename without its file name; empty → geo_prefix; PathAddBackslash) → prjToken (mastercam.dll
   @1808720b0, static `%PROJDIR%`) on the material library, the tool libraries and the insert / holder catalogs (not the control /
   post). TokensToPaths does the same two passes back. Ported (`mdef_env.projdir`, NULL = no pass). No part on the disc has
   `%PROJDIR%`; the oracle gives no project folder.

The environment (`mdef_env`) is the caller's: AppDir(3), AppDir(1), the db folder, the default files and folders, and exists().

- The user's defaults: config 2301 / 2351 / 2401 (tool libraries; mcamx.config inch, mcamxm.config mm), 2304 (material), 2305
  (post), 2502 (control), 25000-25003 (machine definition).
- The config labels: 2301 + 50 k + slot (0 tool library, 1 operation library, 2 defaults, 3 material, 4 post, 5 post exe, 6 setup
  sheet), k = 0 Mill, 1 Lathe, 2 Router, 3 Wire (the PTToIdx order); 2501 component library, 2502 control, 25000-25003 machine
  definitions. The code that reads them into the dflt* objects is **NOT FOUND** (no immediate 0x8fd.. in mastercam.dll; the SetValue
  callers FUN_18015f340 / FUN_1801e0a40 set the session values from a machine group, FUN_1802a07c0 sets machDefFile). The oracle's
  choice stays.
- The insert / holder catalog defaults (decoded; no config item): InitDefaultFilesAndPaths @180159350 → CSystemProductFile::
  InitDefaults @180159ff0 (kind 0x16 inserts, 0x17 holders) → CSystemFile::InitDefaults @180453b30 / @180453cb0: MCDir
  (ReadMCDirFromRegistry) + `Mill\` / `Lathe\` / `Router\` / `Wire\` (0x18086b0f0) + `Tools\` (`Power\` for wire, 0x18086b500) +
  `<Prod>_Inch` / `<Prod>_mm` (0x18086d580 inserts, 0x18086dda0 holders) + `.lic` / `.lhc` (mccore linsert_ctlg_suffix @1812efd70,
  lholder_ctlg_suffix @1812efe70); the product by PTToIdx @18015d0b0 (1, 6 → Lathe; 2 → Wire; 5 → Router; else Mill). PathExists,
  else ForcePathToCurrentDir (the session's current folder: NOT DECODED). The oracle gives them where the file exists (Lathe only on
  the disc); the parts' strings (`%MCAMDIR%Mill\Tools\Mill_mm.lic` ...) follow this pattern.

## 6. Results

### 6.1 All definition files on the disc

- 224 files under `<windows>/Users/Public/Documents/shared Mcam2017/CNC_MACHINES` and `CONFIG`.
- They parse to the end, and their machine graphs are read: `mdef_dump FILE...`.
- Versions: 140 files are v12.41 (X-era: .mmd-9 / .lmd-9 / .rmd-9 / .wmd-9 contents under 2017 names) and 84 are v13.45.
- Types: mill, lathe, router, wire.
- 24 lathe files have ClassEnt turrets (44 ClassEnt records). All 44 are walked.

### 6.2 Oracle: `mdef_dump --oracle PART`

Each machine group of the part is checked as follows:

1. Its definition (+0x355) is read and saved with the part's first id, group id, colour and level.
2. The result is compared, record by record, with the part's own records.
3. Ids are mapped:
   - components by uid;
   - everything else by position;
   - the control id by the slot.

The ids and the file position / time (+0x20..+0x27, +0x30..+0x33) are not compared as bytes; everything else is.

| part | result |
|---|---|
| user's `cad/mc-test01.mcam` machine 79 (Mill Default) | **equal except the Stock component the user added later** (Machine Table +0x2a4 → it). Every other byte matches: all components, groups, lists, combination, A29, and the machine record including every path and its stale bytes. |
| `mc-test01.mcam` machine 116 | the same, plus three differences. Components +0x2a8 = 116 (machine id). A22 +0x6e DefaultLatheWCS = 0. A22 +0x135c = 0 (its A29 is still stored first). This block was saved again after it was made, by a path that sets the machine id (an edit: Stock added). Which caller zeroes +0x6e / +0x135c is NOT DECODED. |
| 3 corpus parts (2017 Mill Advanced PC: ROUGH POCKET_ FINISH FLOWLINE, ROUGH POCKET V HS AREA ROUGHING; Multiaxis PC: CURVE 5 AXIS TOOL AXIS CONTROL TO POINT) | equal except one added component, as in machine 79 |
| 228 corpus groups | differ; every difference has a cause, section 6.3 |
| 109 corpus groups | made from another definition: component uids / names do not match the file on the disc (X-era copies, older LATHE DEFAULT) |
| 93 corpus groups | skipped: the machine record is beyond the part walk (89), or the definition is not on the disc (4) |

The full per-group list: `~/mastercam-re/work/mdef_read/orclass.tsv` (raw output `oracle_both.txt`, the file dump `dump_all.txt`).

### 6.3 Causes of the 228 differing groups (mdef-read2, 2026-12-03)

Every diff run of every differing group gets one cause (a group counts under each cause it shows):

| cause | what | groups | diff runs |
|---|---|---|---|
| re-saved after creation (RESAVE) | the group was stored again by a later session (below): component prev 0, machine id, added components, A22 +0x135c 0, A22 +0x6e 0, stamps of the later session, path tails rewritten in place | 228 | 1618 |
| user edit (USER) | a rotary axis setting (+0x508 letter, +0x544..+0x630) found in no definition / library on the disc under that component name | 25 | 216 |
| another definition revision (REVISION) | the value equals the shipped defaults library's machine (made by CNC Software's build) but not the disc's definition; +0x2ad ^ 8 (records older than 0x25); A26 group ids 0 (the library's pattern); the rotary values of a same-named axis of another disc definition | 186 | 2341 |
| older Mastercam (OLDVER) | no data streams record (2017's SaveToDb always stores one): the fields of those 64 groups | 64 | 3166 |
| install path (INSTALL) | a path of the same file name in another folder / spelling | 158 | 1075 |
| our port (PORT) | the aggregate / drill block entity import (section 3, NOT PORTED): ent +0x508 | 12 | 60 |

Combinations: 76 INSTALL+RESAVE+REVISION, 47 +OLDVER, 33 RESAVE+REVISION, 32 RESAVE only, 15 INSTALL+OLDVER+RESAVE+REVISION+USER,
6 INSTALL+RESAVE, 6 INSTALL+RESAVE+REVISION+USER, 4 PORT+RESAVE, 3 INSTALL+PORT+RESAVE+REVISION, 3 the same +USER, 2 INSTALL+OLDVER+
PORT+RESAVE+REVISION, 1 RESAVE+REVISION+USER. Each of the 12 PORT groups also has a RESAVE cause, so the import would not make one
equal. The exact count stays 4 (EXACT-BUT-USER-ADDED-COMPONENT); 109 other definition, 93 skipped.

Fixes this round (citations above): the stamp rule, A22 +0x1350, ConvertUnits (6 groups closer), the session's product as most of the
group's components have it (37 groups closer). No other our-port cause remains.

The re-save on open: ValidateMachineDefinitions @1800fb4c0 runs per op_group on open: GroupMachineIsValid → OMsetGrpMachine →
SaveParamsToDb @18005b130 rewrites the A22 from InitFromDb's params. CCNCMachine::InitFromDb @180057e30 copies the A22, +0x13c8 = 0,
FixPathsAndFiles in the opener's environment (the path tails), DataStreams_ent_idn = 0 unless FromMCExtensions (+0x135c 0), then
FixCtrlNCPaths, CreateComponentsFromMGData(this, 1) (stock / fixtures), SaveChuckJawOrigins. CMachineComponent::RewriteToDb
@18008e380 zeroes next / prev / child when the in-memory pointers (+0xa98 / +0xa90 / +0xaa0) are null and sets +0x2a8 = the machine's
id. DefaultLatheWCS @180073730 zeroes A22 +0x6e on a non-lathe machine. 144 of the groups fit the shipped Mill_Inch.mcam-defaults
(2016-05-27, like the definitions) better in components / groups / combinations than the disc's definition.

Tools: `mdef_dump --oracle` prints `INFO` (versions, stamps), `PATH` (each differing path in full) and `UNITS` lines. The classifier,
its inputs and this round's output: `~/mastercam-re/work/mdef_read2/` (oracle.txt, orclass.tsv, causes.txt; cause.py ORACLE
alllibs.tsv, with rotv.tsv from rotv.py and the library fits alllibs.tsv from alllibs.py).

## 7. Rewriting an existing group: Machine Group Properties' OK (MD-3, branch mdef-read3, 2026-12-03)

The only caller in mastercam.dll that rewrites a machine in place is CGroupPg0::OnOK FUN_1801e0a40 @1801e0a40 (callers of the
mcmachinedef imports, CallersOf.java): `SaveControlToDb; SaveParamsToDb; SaveGroupsToDb(1); SaveComponentsToDb(MachineBase, 1);
DeleteUnusedEnts; SaveEntInds`, then the op_group copy and the libraries' CSystemProductFile values. CCNCMachine::SaveToDb is not a
rewrite (it starts with DeleteEntsFromDb and stores everything fresh: section 4). Each step:

| step | what it writes | source |
|---|---|---|
| SaveControlToDb @18005ae70 | WriteControlToDB(ctrl file, the stored Ctrl_ent_idn (if its ASSOC 23 exists), post, type): RewriteEntControlFileDB + RewriteUpdateEnt per page | ported on mdef-read4: ctrl_write.c `ctrl_rewrite_db` (control_def.md 6.2); the app's (cui_grpprops.c mg_rewrite -> ctl_rewrite): the in-memory control = the part's own pages, the post list from the machine's control definition file (none when it cannot be opened) |
| SaveParamsToDb @18005b130 | the A22 exists: PathsToTokens, GetParams over ent +0x68, `rewrite_ent_assoc(ent, 1)`, TokensToPaths | ported |
| SaveGroupsToDb(1) @18005b0d0 | CComponentGroup::RewriteToDb @1800a1900: ent +0x8c != 0 -> object +8 (0x130 bytes) over ent +0x68, `rewrite_ent_assoc(ent, 1)` (no idn: SaveToDb). The parameter lists (21) are not rewritten | ported |
| SaveComponentsToDb(base, 1) @18005ad90 | pre-order, vftable +0x138 = CMachineComponent::RewriteToDb @18008e380 (MdComponent::RewriteToDb @180186930 for a ClassEnt: the archive from the object, vftable +0x78) | ported |
| DeleteUnusedEnts @180055850 | deletes the ids of the machine's list (+0x1408) that no component / group / combination / position / the machine uses any more | nothing to delete for an unchanged tree (no edit removes components here) |
| SaveEntInds @18005b000 | the list in memory | - |

`rewrite_ent_assoc` (mccore @1800347e0) with its second argument set stamps ent +0x30 with `_time32()`, then `rewrite_ent(ent, 2)`
(@1802c5800 -> write_ent): the record keeps its id, length and place. CMachineComponent::RewriteToDb (disassembly @18008e423..
@18008e488): Ent_idns (params +0x230 = ent +0x298) +0xc child = 0 when +0xaa0 is null, +8 prev = 0 when +0xa90 is null, +4 next = 0
when +0xa98 is null; the others are left as stored (not renumbered); Machine_ent_idn (params +0x240 = ent +0x2a8) = the machine's
(A22 +0xe90). Then, unless the record holds a ClassEnt (ent +0x56), Params (0x14 x 0x80 + 0x10 = 0xa10 bytes) over ent +0x68. The
ClassEnt's MdComponentId (section 2.2: own +0x18, prev +0x1c, next +0x20, child +0x24, machine +0x28) carries the same ids.

Port: `mdef_rewrite` (viewer/mdef_read.c; opts: `now`, `keep_time` for the check, `edit_machine` = the dialog's edits over the A22),
`mdef_file_patch` (the records over the file's), `mdef_mem_load` (a part in memory). The app: mcam_saveops.c grp_patch (the Machine
Group Properties OK with a changed field, the existing rule) calls the UI's hook (core_ui cui_grpprops.c mg_rewrite, X9 / 2017
parts) after the op_group patch: +0x30 = now, the components' machine id set. No A22 field is editable yet (the library paths change
only through the browse dialogs, NOT PORTED; the control-page fields need WriteControlToDB), so `edit_machine` is NULL in the app.

### 7.1 Round trip: `mdef_dump --rewrite PART...` (stored +0x30 times kept)

Corpus: the 1431 parts of the Y18-5 list (`~/mastercam-re/work/y18_5/y18parts.txt` = the round-2 parts + <cad-files> +
~/mastercam-re/files + the shared libraries). Every machine group (op_group +0x10c = 0, +0x1170 > 0) read and written back unchanged:

| result | groups |
|---|---|
| EQUAL (the file byte-identical) | 19 |
| differ only in the components' machine id (+0x2a8 / the archive's +0x28: 0 -> the A22 id) | 903 |
| differ in next / prev / child | 0 |
| differ anywhere else | 0 |
| not read: 2018 parts, the ClassEnt components are ASSOC 42 (mcam_2018.md 7: unknown) | 232 |
| not read: other (1 2017 group with a component not in the file, 2 no machine record, 1 reference positions / machining modes) | 4 |

Output, part list, scripts: `~/mastercam-re/work/mdef_read3/` (rw2.txt, rwparts.txt, rwrun.sh, rwcheck.py; rw_mc.c = the OnOK decompile).

The 903: groups whose components Mastercam stored with SaveToDb (machine id 0: ResolveRelationPtrsToEntIdsAndSaveToDb) and never
rewrote - the OK sets the id, as decoded. In the 19 EQUAL groups the components already hold the machine id, i.e. Mastercam rewrote
them, and the stored times agree with the decode: in 9 the groups (13), the components and the A22 carry one time; in 10 the A22 is
later than its groups (its params rewritten again alone: SaveParamsToDb's other callers ReplaceMachine @18015e410, FUN_18015f340); in
3 of these the components span more than one time (SaveComponentsToDb(.., 1) alone: mcmachinedef FUN_1801701f0); the parameter lists
and axis combinations are older than the groups in all 19 (never rewritten). Corpus check of the prev rule (rwcheck.py): of 64
components with a machine id, all 50 first children have prev 0, and of the 14 with a previous sibling 11 hold it, 3 hold 0 (kept).
`mdef_part_load` now walks past a 2018-or-older part's solids (the frame mcam_load.c reads: XT bytes, id + name, 18 header bytes, the
history entries) instead of stopping there.

## 8. New groups: which path (MD-2, decoded on mdef-read3)

COpMgrTree::CreateGroup @1803949e0 (mastercam.dll): list_grp_add_empty, then `ReplaceTpGroupMachineDef(&grp, NULL, 0, 1, this, 0, 1)`
(mcmachinedef @1800f8bd0), then CreateNewMachine, SetGroupViews. ReplaceTpGroupMachineDef with a NULL path takes
`CSystemProductFile::FullPath(machDefFile, grp +0x19e8)` (config 25000 + the product slot), GroupMachineFromMDFile(.., path, ..),
the wire checks (Agie / Mitsubishi / Makino), deletes the old machine, and when GroupMachineIsHiddenDefault(path, product) @1800f68b0
(the file name equals hiddenMachDefFile's GetName) sets MatlLibFile = dfltMatlLib, ToolLibFile(0 / 1) = dfltInch / dfltMetricToolLib,
SetOpDfltsFile(dfltInch / MetricOps), SetOpLibFile(dfltInch / MetricOpLib); then CreateComponentsFromMGData(0), the machine positions
(FromMCExtensions), the active chuck clamp values, **SaveToDb(1)** (section 4, with the control), grp +0x355 = path, OMrefreshGroup,
SetWCSToLatheDefault (VTL), UpdateAxisCombinations, AutoLoadTools -> LoadToolsUsedInOps. So a new group is made **from the definition
file**, not from the defaults library's machine; the 144 library-fit groups of 6.3 reflect another definition revision at CNC Software.
COpMgrTree::CreateNewMachine @180352d80 is the recovery path (NewCNCMachineFromTpGroup fails -> the definition file, with the
DEFAULTMILL.MMD -> "MILL DEFAULT.MMD" fallback -> SaveToDb(1) -> FixOpAxisComboIDs).

Not switched in the app yet (the new group still copies the library's machine, LMG-1): SaveToDb(1) needs the control records, and
CCNCControl::WriteControlToDB @18003d840 is not ported - with no stored control it runs AddBase (the ASSOC 23) and AddNewData for the
12 pages from the in-memory CCNCControl, which ReadControlTypePostFromFile filled and ControlTokensToPaths / SetFileCommon /
DetermineFilePathName normalised (control_def.md 5: compared by stem only, the byte rule is NOT DECODED). mdef-control's ctrl_read
reads the sets but has no writer. Remaining for MD-2: that writer (or the decode of the page-2 normalisation), the hidden-default
library settings above, CreateComponentsFromMGData / FromMCExtensions, the items still open from mdef-read2 (the config binding of
the definition path: NOT FOUND; ForcePathToCurrentDir; the aggregate entity import ImportAggregateEntities @1800840d0), and the
switch of new_base (mcam_saveops.c) to mdef_save. The oracles named for it (mc-test01 machine 79, the 3 exact groups, the lmg_* /
mmg_* / rmg_* scenes) therefore did not run against a switched app this round; the scenes ran unchanged in the suites (section 9).

### 8.1 Switched (mdef-read4, 2026-12-03)

The control writer (control_def.md 6) closes the gap above. mcam_saveops.c `new_machine` (called from new_base, the group builder of
both new-part paths): config 25000 + slot's definition file -> mdef_machine_read -> mdef_save with `save_control` =
`ctrl_write_machine` (the definition's control file, fixed by FixPathsAndFiles first: X-era `DEFAULT.CONTROL-5` -> `DEFAULT.mcam-control`;
MachTypeToCtrlType; the machine's post). The library's machine, its data streams, components, groups, combinations and control
records are dropped and the new records inserted where they were; ids from the base's largest + 1, eptrs past the base's, +0x30 the
save time, colour 0x9f / level 1 / +0x4a 0 (the save's ASSOC rule, head()). If the definition or the library machine cannot be read,
the library's records stay (LMG-1's base) and the note says why. The host: mcam_saveops.c mcam_ctrl_host_env (paths.conf shared /
user in their Windows form through drive_x; the program folder has no key: its fields kept; user decision MD-4a PENDING).
Not modelled (as before): the hidden-default library settings (GroupMachineIsHiddenDefault; hiddenMachDefFile's name NOT DECODED),
CreateComponentsFromMGData / FromMCExtensions, the aggregate import.

Oracle `MDEF_CONTROL=1 mdef_dump --oracle PART`: mc-test01 machine 79 equal with the control (13 records; only the user-added Stock);
machine 116: the control differs only in page 3's post id / status (it was rewritten later: control_def.md 6.2); the 3 exact groups:
the control equal but for the page-2 NC / NCI slack (their hosts' UserDir).

### 8.2 The hidden default definition (MD-4b (a), decoded 2026-12-03)

hiddenMachDefFile / hiddenMetricMachDefFile (mastercam.dll exports; InitDefaultFilesAndPaths @180159350 -> InitDefaults(5)
@180159ff0): MCDir + "Mill(Read-only)" / "Mill(Read-only) mm" / "Lathe(Read-only)" ... "Wire(Read-only) mm" (0x180870230, 0x104 apart,
[metric + 2 * PTToIdx]) + MachDefSuffix(g_prodTypes[i]) (@180163d20: ProductTypeToMachineType -> MCMDFileExtension). HiddenMachDefFile(char)
@1801590a0 picks one by IsMetric. GroupMachineIsHiddenDefault @1800f68b0 (mcmachinedef): reduce_filename's name of the path,
_stricmp with CSystemProductFile::GetName(hiddenMachDefFile, product) (@180158660 -> PTToIdx -> CSystemFile::GetName @180453940: the
name without folder / extension) - the inch object only, so the name alone decides ("Mill(Read-only)" ...). mcam_saveops.c new_machine
tests it; a hidden default keeps the library's machine with a note, since ReplaceTpGroupMachineDef's library settings for it
(SetOpDfltsFile / SetOpLibFile on the group) are not ported. The user's config 25000-25003 name "Mill Default" ... "Wire Default mm".

## 9. Status in the app

New machine groups take the definition file's machine and the control written from its control file (MD-2, 8.1). Machine Group
Properties' OK rewrites the active group's control and machine in place on every OK (MD-3 / MD-3a, section 7; the unchanged OK
marks the group for the save's patch, the document's modified flag is not set: NOT DECODED). user_decisions.md MD-2 / MD-3 / MD-4a.
