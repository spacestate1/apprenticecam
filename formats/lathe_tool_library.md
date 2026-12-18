# Lathe tool libraries and the lathe tool list (Mastercam 2017)

Addresses: mccore.dll (0x1803xxxxx - 0x180bxxxxx) unless "mclathe" is written. Code: `viewer/lathe_lib.c`. Test: `tools/tests/lathe_lib_test.sh`.

## 1. A .tooldb as LATHETOOL bodies (the LTL_ID record, 0xa48 bytes)

Reader: `crib_list_ltool_list 0x1803cc580` -> `TlToolLibraryX::GetTools 0x1807b4300` (class by extension, `MakeLibrary 0x1807b4480`) ->
`TlToolLibrarySQL` (vftable 0x180dd7328) slot 7 `FUN_1807f2f80`: all IDs of `TlToolLathe` (`FUN_1807f01a0`), each object through
`FUN_1807f4de0` into a TlMgr, then copied to the caller's. `TlToolLathe::SetToOldTool 0x1807a1780` (memset 0xa48) makes the body.

- **Order**: a TlMgr is a map keyed by the GUID; `GetLatheTools 0x180741fd0` returns GUID order. `TlID::operator<` (tlcore 0x1800fd390): Data1,
  Data2, Data3 as unsigned numbers, then the last 8 bytes by memcmp.
- **Version** (`_Header.version`): < 7 a LATHETOOL blob, < 15 metric lengths still in mm (`FUN_1807ff400`), < 17 `FixPreX8LatheTools`. Not ported:
  a library below 17 is refused. All 41 shared libraries are version 20.
- **Lengths are inches**, also for a metric tool; the units flag is body +0x808.
- **TlAuxData** (ID, Class, Tag): one row per field that has no column; a field without a row stays 0. `uSlot` is the slot in the library.
- **Custom tools** (`TlToolLatheCustom`) are left out: their geometry file is NOT DECODED. No shared library has one.

| body | source |
|---|---|
| +0 slot, +0x76c number, +0x770 / +0x774 offsets, +0x9d8 station, +0x9dc group | aux uSlot, ToolNumber (else TlTool.ToolNumber), lToolOfs, lToolStation (else TlTool.ToolStation), group |
| +4 name, +0x54 manufacturer code | TlAssemblyItem.Name, aux szMfgCode |
| +0xa8 INSERT (0x1f0) | TlInsert + TlInsertGrooving / LatheDrill / Threading / TurningBoring, `SetToOldInsert 0x180973c50` and the four overrides |
| +0x318 LHOLDER | TlHolderLathe + its class table, `SetToOldHolder 0x18095fef0` |
| +0x760 turret angle, +0x768 inverted, +0x778 home, +0x788 feed, +0x7b8 plunge feed, +0x7e8 speed, +0x7ec CSS, +0x7f0 / +0x7f8 material percents, +0x800 CCW, +0x804 coolant | aux |
| +0x810 clearance angle, +0x818 rake, +0x820 width, +0x828 height | TlToolLathe |
| +0x830 tool centre, +0x840 comp type, +0x848 insert icon, +0x910 holder icon, +0x9e0 canned text, +0xa08 / +0xa10 coolant, +0xa18 holder direction | aux |

The shape letter becomes its place in the class's letter string. One trap: a drill insert's place comes from a switch (0x180983fe0: F G L P Q U X =
0..6), not from its string "FGKLPQUX", so L is 2 there, not 3.

Checked: the tools the shared LATHE_INCH defaults hold equal our conversion in every dimension, code and type; the button tool in every byte but
slot and group. The metric defaults agree but for the last digit (they were converted by an older release); one button tool is stored rounded to 6
places. The other differing fields (names, pictures, numbers, feeds, coolant, a units flag) are explained only by assumption: edits or older libraries.

## 2. The tool page of a new lathe op (mclathe CLtlPgCmn / CLToolPropBase; code: `viewer/core_ui/cui_ltoollib.inc`)

### 2.1 The list
- `OnInitDialog 0x180263a50` -> `SetToolFilter`, `InitToolList 0x1801ac400`: the tool system = the part's tools; with "Show library tools" (2229) the tools
  of the library in use join it, each under an open slot, unless a similar tool is there (`DoIsSimilar 0x18079ec00` mode 6: same class, group, name
  without case, and op_tool_info +0x1e0 .. +0x210 within the system tolerance).
- The check is stored: `ReadToolPageDisplayInfo 0x180177900` / `0x180178630` (registry "GUI\Lathe Tool Page Display", "Show Library", default 1; read when
  the page opens, written by OK and Cancel). Ours: `lathetoolpage.conf`.
- The library: the one picked in Tool Selection, else the one the group's machine definition names.
- Shown: group 0 or the op's group, and the filter (276). `SetToolFilter` gives the types per op: Finish / Rough general + boring, Face general, Drill drill,
  Cutoff and Groove groove, Thread thread; plus the type of the previous op's tool; custom always. `MatchFilter 0x18016c7e0`.
- Order: number * 10000 + offset (`SortLItems 0x1801b0d20`); ties stay as they were: an assumption (the CListCtrl sort is not stable by contract).
- `SetToolOffsetsFromToolNum 0x1801b0690`: a tool an op uses shows offset TlOfsAmt(0) + number when the control has AddToToolRegister(0) = 0 (control page 9
  +0x18a, +0x18c, +0x192, i16 each).

### 2.2 Picking a row
The row is the op's tool through the code the part's tools already used (lathe.md 8.1): number, offset, station, feeds, speed, CSS / RPM, maximum spindle
speed, comment, coolant.

### 2.3 OK
`CLtlPgCmn::OnOK 0x1801ad840`: a library tool the op uses is stored in the part (LTL_ID record, the op's group); the other library tools go. When no other
op uses the tool, the page's tool number, offset and station go into the tool as well. No tool at all (`fLToolDefined` 0): `edit_lathe_operation
0x1801c7480` ends as Cancel, so no op is made.

### 2.4 The check boxes
2229 `ShowLibraryTools 0x180266220`: the list again, the current tool kept if it or a similar one is listed, else the first row. 276
`UpdateFilteredTools 0x1802662f0`: the same by slot.

### 2.5 "Select library tool..." (1755): CLatheToolSelectDlg, template 2542
- `OnInitDialog`: the library's tools with the page's filter; columns as on the page plus the type.
- OK: `SetToolLibrary`, the list again, the tool checked against the tool system; a similar one asks mccoreres 5254 (its "do not show again" check is left
  out). Then an open slot, and `FUN_180170380`:
  - `CalcToolNum 0x18014d650`: group "Assign tool numbers sequentially" (+0x11b8) -> 1 and up, the first number no tool has that another op of the **same
    turret** uses (`FUN_180a9c610`; `edit_lathe_operation` sets in_operation_mgr, so it is always the variant with the current op and its turret +0x540);
    else the library's number stays;
  - `CalcToolOfs 0x18014d870`, `CalcToolStation 0x18014d8e0`.
  - `store_ent_assoc(.., 8)`: the tool is in the part at once, even when the sheet is cancelled.
- Not ported: the Filter... dialog (`FUN_18016e5a0`; the button is grey), Help. FUN_180a9c610 also skips some mill assemblies (tool type 3 / 0x16 with a
  field 3); here they count.
- The library picked is kept for the session: where Mastercam keeps it is NOT DECODED.

## 3. What a new lathe part needed besides the tool

### 3.1 Turrets stored as archives
The shared "Lathe Default MM" machine keeps its two turrets as ClassEnt components (ASSOC 38, machine_def.md 2.2). They were not loaded, so its axis
combinations had no tool list and every new lathe op was refused ("axis combination ... has no spindle / turret group"). `lathe_axis.c arch_params` reads
them. Their UParams are not read: the live tool speed limit of such a turret is "not read", no clamp.

### 3.2 The lathe Tplane
- `LatheACTplanes::InitAll 0x1802b41d0`: an axis combination none of whose planes is in the part gets one: `GenerateDefaultLatheTplane 0x1802b36d0`. Matrix =
  `TurningTplaneFromComponents 0x180082210` (X row LinAxComp(2), Z row LinAxComp(1)); origin the active Cplane origin; work offset -1; PlaneType 1.
- Name: `GetReservedName(TypeID)`; `ReservedPlanes::BuildLatheTplaneNames 0x18041fce0`: 0x1b "Lathe upper left" (opmanres 3185), 0x1d "Lathe lower left"
  (3186), 0x1c "Lathe upper right" (3187), 0x1e "Lathe lower right" (3188).
- The combinations (spindle, turret) are taken in the order (0,0) (0,1) (1,0) (1,1); a later one whose matrix equals an earlier one's shares its list, and the
  list is filled through the earlier one. On the shared "Lathe Default MM" machine all four matrices are equal, so the upper turret's plane is called "Lathe
  lower left" there; on a machine whose lower turret is mirrored (lathe.mcam_8, millturn.mcam_8) the upper turret's is "Lathe upper left".
- Id: GetNextID(2), 52 in a new part. `CLToolPropBase::OnOK 0x180264530` removes the generated planes the op does not use, `OnCancel 0x1802632d0` all.
- Save: the plane is added to the part's MastercamPlanes archive (`viewer/planes_write.c`). The fields besides name, matrix, origin, id and type are
  `Plane::Init 0x1803daf20`'s; +0x374 = 2 (`Plane(Matrix33, PlaneType) 0x1803d66e0`); +0x344 = config 5055.
- A new part's file starts from the operation defaults library, whose own named planes would clash with id 52: they are left out when a plane is added.

### 3.3 The records
- `.mcam`: one LTL_ID record per tool (head: colour 0x0b, level 1, as in the shared defaults and lathe.mcam_8). No TlMgr entry is needed (mcam_write.md).
- `.mcamui`: `LTOOL` / `LTH` lines (the body in hex) and `LTPLANE` (ours).

## 4. Pictures and unit labels
- `LATHETOOLCLASS::MakeBitmap 0x180180bc0`: the holder polygon (body +0x910) and the insert (+0x848), byte pairs up to 0xff, scale size / 254 * 0.9 plus a
  margin of 5 %; insert colour by `InsertUp 0x1801801a0`; colours config 5014 / 5016 / 5018; a red square without polygons; a green tick on a tool another op
  uses (page only). Size 16 in the report view.
- Mastercam opens the page in its icon view (96 pixels, display type 0). Ours is always the report view.
- Labels: the page shows mm/rev, mm/min and microns in a metric part (mclatheres 747 / 749 / 736; controls 405 / 416 / 419, 5192-5194
  on opcodes 0x3e, 0x42, 0x44, 0xd0 and 1304-1306 on 0x3c, 0xd8).

## 5. Checks and open points

### 5.1 Checked against Mastercam's data
- `lathe_lib_test.sh`: the library reading against the stored tools of the shared defaults files (1).
- `planes_write_test.sh`: the planes archives of 7 parts Mastercam saved, written again without a change: the same bytes.
- `lathe_newop_oracle.py --save`: the stored Rough / Finish / Drill ops rebuilt give the same moves as before this change.

### 5.2 Checked only against our own code
- `lathe_lib_newop_test.sh`: Finish, Rough, Groove, Cutoff, Drill, Thread on new metric and inch parts: the stored tool equals the library's; the same moves after
  `.mcam` + regenerate and from the project. There is no part made by Mastercam 2017 this way, so the generated plane's record and the question for a similar
  tool follow the decompiled code only. Scenes `ltl_*`.

### 5.3 Open
- Face on a new part: without stock it needs Select Points (`GetFaceBoundary`, NOT DECODED): refused at OK.
- A tool on the bottom turret with a mirrored plane: Groove works; the Drill / Cutoff / Thread pages and the Face / Rough / Finish engines refuse the plane.
- Vertical lathes: plane names not read, refused. Custom library tools are left out of the list (1).
- A new part saved without a lathe op still holds the defaults library's planes (9 "LATHE UPPER LEFT [TOP] 1" ..); after reopening a new op takes that plane.
- `SetWCSToLatheDefault`'s extra plane "LATHEZ = WORLD Z" is not made.
- Undo does not remove a tool or plane an op added.
