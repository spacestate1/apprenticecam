# Lathe Part Handling / misc ops (decode, 2026-12-02, branch lathe-decode2)

Status: DECODE. Lathe misc ops 214..219 (class `CLMiscOpsTp`): command, checks, parameter block, dialog, defaults, NCI and
component moves decoded; no sample holds one (no oracle). Mill-Turn misc ops 232 / 233 / 234 / 236 (`CMtSpindleGripTp`,
`CMtSpindleMoveTp`, `CMtSpindleSyncTp`, `CMtTurretTp`): the op's own NCI record decoded and **checked byte for byte against 26
stored ops** (section 6.3). Nothing ported (no viewer/ code changed).

Sources: `~/mastercam-re/work/lathe/dump/mclathe_all.c` (functions cited `Name 0xaddr`), objdump of `mclathe.dll` (cited
`asm 0xaddr`), `exports/mclatheres_dialogs.tsv` (templates), `tools/pe_strings.py mclatheres.dll` (strings), the defaults files
`shared Mcam2017/lathe/Ops/LATHE_INCH.mcam-defaults` / `LATHE_MM.mcam-defaults` (measured), the emastercam 2017 / X9 Mill-Turn
"TUTORIAL #1 TURNING TOOLPATHS" parts (measured). Offsets: **op** = OP_ID record + 0x68. Inside `CLMiscOpsTp` the op copy is
at this+0x150 (`InitParams 0x1800cec90` copies the op there), so **this+N = op+(N-0x150)**: this+0x154 = op+4 opcode, this+0x1310 =
**op+0x11c0 = the misc parameter block "prm"** (record +0x1228), this+0x710 = op+0x5c0, this+0x820 = op+0x6d0 (view).

## 1 Commands (all the same shape)
| opcode | menu (opman_create_map.tsv) | FT command | function | cmd_labels |
|---|---|---|---|---|
| 214 0xd6 Stock Transfer | 3691 | lathe_stock_xfer | `lathe_stock_xfer 0x1801a41d0` | Create Lathe Stock Transfer... |
| 215 0xd7 Stock Flip | 3692 | lathe_stock_flip | `lathe_stock_flip 0x1801a4050` | Create Lathe Stock Flip... |
| 216 0xd8 Stock Advance | 3693 | lathe_barfeed | `lathe_barfeed 0x1801a1ca0` | Create Lathe Stock Advance... |
| 217 0xd9 Chuck | 3694 | lathe_chuck_clamp | `lathe_chuck_clamp 0x1801a26e0` | Create Lathe Chuck... |
| 218 0xda Tailstock | 3695 | lathe_tailstock | `lathe_tailstock 0x1801a4350` | Create Lathe Tailstock... |
| 219 0xdb Steady Rest | 3696 | lathe_steadyrest | `lathe_steadyrest 0x1801a3ed0` | Create Lathe Steady Rest... |

Each: `IsLatheOpSupported(1, opcode)`, `MtJobSetupComplete(1)`, `CheckInsertInLockedGroup` (abort if set),
`lathe_product_level_ok(k)` (**k = 1 for Stock Flip and Stock Advance, 0 for the others**; the product-level rule itself NOT
DECODED), `MiscOpComponentsOK(opcode) 0x1800cf530` (2.), `newOp = 1`, `init_operation(op, opcode, 1, ok)`,
`ActivePlaneSaveRestoreAll`, `lathe_toolpaths_start(op id)`, `FUN_1800d35f0` = `CLMiscOpsTp` ctor + **`CLMiscOpsTp::lmiscops
0x1800d36e0`**, then `succf_return` / `error_return`. No chaining, no point pick in the command (positions are picked from the
dialog's Select... buttons: `OnZOriginPb`, `OnChucksrcPb`, ... NOT DECODED).

`lmiscops`: `edit_lathe_operation(0, op, 1, ..)` (the sheet, 4.) -> on OK `DatabaseRetrieve`; in the defaults dialog
(`in_defaults_dlg`) the position fields are cleared (0xd6: op+0x123c, op+0x1228 (sic, byte), op+0x11d8, op+0x11d0; 0xd7: op+0x1214,
op+0x11d0; 0xd8: op+0x121c, op+0x11d8, op+0x11d0); `UpdateListAndDB`, `TurnOffToolpathDisplay`, **`bnci_section(op id, 0, 1, ok, 1)`**
(-> `bnci_lmiscops`, 5.); failure -> `DeleteListAndDB`.

## 2 Component checks (`CLMiscOpsTp::ComponentsOK 0x1800cce90`; skipped in the defaults dialog)
| opcode | rule (LATHEPROJECTCLASS) | refusal (mclatheres string) |
|---|---|---|
| 0xd6 | stock (`PartDefined`) in exactly one spindle | 665 "Stock defined in both spindles. Stock must be defined in 1 spindle only." / 666 "Stock not defined in either spindle. Stock must be defined in 1 spindle." |
| 0xd7, 0xd8 (and 0xe6 / 0xe7) | stock in at least one spindle | 667 "Stock not defined in either spindle. Stock must be defined in at least 1 spindle." |
| 0xd9 (and 0xe8 / 0xe9) | `ChuckDefined(0)` or `ChuckDefined(1)` | 668 "Chuck not defined in either spindle. A chuck must be defined for at least 1 spindle." |
| 0xda (and 0xeb) | `TailstockDefined` | 669 "Tailstock not defined. The tailstock must be defined before programming it." |
| 0xdb | `SteadyRestDefined` | 670 "Steady rest not defined. The steady rest must be defined before programming it." |
| 0xea | both chucks | 5447 "Chuck not defined in both spindles. The chuck must be defined for both spindles." |

**Dependency on the machine group (branch lathe-mgroup)**: every check reads the group's components through LATHEPROJECTCLASS
(the six group boundary ids +0x16ac..+0x16d4 -> LBDRY records -> BOUNDARYCLASS polygons, formats/lathe.md 7.2; the tailstock and
steady rest are components too: `LATHEPROJECTCLASS::TailstockDefined 0x180111640`, `SteadyRestDefined 0x180111360`,
`COMPONENTCLASS::MakeTailstock 0x18000d0e0` / `MakeSteadyRest 0x18000cf70`). Without a lathe machine group carrying stock / chuck /
tailstock / steady-rest components no misc op can be made (and Mastercam refuses with the strings above). The positions written
at init (3.) come from those components too.

## 3 Parameter block (prm = op+0x11c0) and init (`CLMiscOpsTp::init_lmiscop 0x1800d2f00`, `InitParams 0x1800cec90`)
`init_lmiscop` (called by `FUN_1800d2e10` with the opcode): `InitParams` (op copy, ComponentsOK, the geometry-transfer pointers),
`this[0x3d9] = this[0x244] = 1`, view this+0x820 := the active plane + origin (`CombineActivePlaneAndOrigin`, `Plane::Convert`), then
per opcode a `memset` of prm and its fields; finally the copy goes back into the op. Spindle: `PActiveSpindle 0x1800cf610` = prm+0
for 0xd6..0xd9; set to 0 (left), 1 (right) when only the right stock polygon (2) is defined (`PolygonDefined(2) && !PolygonDefined(0)`).
Positions are p_2d (x = lathe Z, y = lathe X **radius**; the dialogs show the diameter = 2|y|), WCS added (`AddWCSOriginToPt`/`ToX`).

Geometry-transfer group (0xd6 / 0xd7 / 0xd8; pointers this+0x88..0xb8 set by InitParams): transfer geometry (u8, init 1), level
(i32, init `main_level`), level offset (i16, init 10), level option (i32 radio, init 2 = "Offset by:"), blank original geometry
(u8, init 1); the selected entity ids are kept by `Save_ent_idns_ToOp` / `Init_ent_idns_FromOp` (NOT DECODED: where).

### 3.1 Stock Transfer 0xd6 (memset 0x140; dialog 2525 "Lathe Stock Transfer")
| prm+ | type | meaning (control) | init (newOp) | LATHE_INCH op 99 / MM op 102 |
|---|---|---|---|---|
| 0x00 | u8 | active spindle (source) | 0, 1 if only right stock | 0 |
| 0x08 | f64 | stock Original Position Z (1514) | PartMinX(left) / PartMaxX(right) + WCS | 0 |
| 0x10 | f64 | NOT DECODED (cleared in defaults) | 1e30 | 0 |
| 0x18 | u8 | From stock back face (1629) | 0 | 0 |
| 0x20 | f64 | stock Transferred Position Z (1515) | (0x48.x - 0x58.x) + 0x08 | 0 |
| 0x28 / 0x38 | p_2d | source chuck Original / Final position (Z 1555 / D 1553; Z 1559 / D 1557) | `GetSourceChuckRefPos 0x1800ce7b0` (both) | 0 |
| 0x48 | p_2d | destination chuck Original position (Z 1564 / D 1562) | `GetDestinationChuckInitPos 0x1800cd860` | 0 |
| 0x58 | p_2d | destination chuck Pick-off position (Z 1569 / D 1567) | `GetDestinationChuckPickoffPos 0x1800cda80` | 0 |
| 0x68 | u8 | Get dia. from stock (1649) | 0 | 0 |
| 0x6b / 0x6c / 0x70 / 0x74 / 0x78 | u8 / i32 / i16 / i32 / u8 | transfer geometry (1524) / level (1522) / offset (1523) / level option radio (1530..1532) / blank original (1537) | 1 / main level / 10 / 2 / 1 | 1 / 1 / 10 / 2 / 1 |
| 0x88 | custom block (5.2) | Custom Parameters (check 1651, button 766) | 0 | 0 |
MapToOp `CLStockXfer::MapToOp 0x18012d2b0` (page +0xa838 -> prm, ctor 0x18012c1b0; template 0x9dd = 2525).

### 3.2 Stock Flip 0xd7 (memset 0x118; dialog 2526 "Lathe Stock Flip"; `CLStockFlip::MapToOp 0x18012b340`)
| prm+ | type | meaning (control) | init | defaults op 101 / 104 |
|---|---|---|---|---|
| 0x00 | u8 | active spindle (radio 1539 Left / 1540 Right) | as 3. | 0 |
| 0x08 / 0x18 | f64 | stock Original / Transferred position Z (1514 / 1515) | 0 | 0 |
| 0x10 | f64 | NOT DECODED | 1e30 | 0 |
| 0x20 / 0x30 | p_2d | chuck Original / Final position (Z 1544 / D 1543; Z 1548 / D 1547) | GetSourceChuckRefPos (both) | 0 |
| 0x42 / 0x44 / 0x48 / 0x4c / 0x50 | u8 / i32 / i16 / i32 / u8 | transfer geometry / level / offset / level option / blank original | 1 / main / 10 / 2 / 1 | 1 / 1 / 10 / 2 / 1 |
| 0x60 | custom block | (1651 / 766) | 0 | 0 |
"Diameter only" (1551) is a page member only (MapToDlg sets it 0, MapToOp does not store it; its use `OnChuckXonlyCb` NOT DECODED).

### 3.3 Stock Advance 0xd8 (memset 0x140, prm+0x64 = 0; dialog 2527 "Lathe Stock Advance"; `CLBarFeed::MapToOp 0x180006130`)
| prm+ | type | meaning (control) | init | INCH op 103 / MM op 106 |
|---|---|---|---|---|
| 0x00 | u8 | active spindle (1539 / 1540) | as 3. | 0 |
| 0x08 / 0x20 | f64 | stock Original / Transferred position Z (1514 / 1515) | 0 | 0 |
| 0x10 | f64 | NOT DECODED | 1e30 | 0 |
| 0x18 | u8 | From stock face (1629) | 0 | 0 |
| 0x28 / 0x38 | p_2d | chuck original / final (Chuck Position... 1650 sub-dialog; NOT DECODED) ; when prm+0x48 == 0 MapToOp copies 0x28 into 0x38 | GetSourceChuckRefPos (both) | 0 |
| 0x48 | u8 | chuck position on (check 1652) | 0 | 0 |
| 0x4b / 0x4c / 0x50 / 0x54 / 0x58 | | transfer geometry / level / offset / level option / blank original | 1 / main / 10 / 2 / 1 | 1 / 1 / 10 / 2 / 1 |
| 0x64 | u8 | 2 = Pull stock (radio 1631 Push / 1632 Pull), else Use tool stop (1587) | 0 | INCH 0, **MM 1** |
| 0x68 | f64 | Stock clearance (1052) | 0 | 0 |
| 0x70 | f64 | Grip length (1634) | 0 | 0 |
| 0x78 | u8 | selects the feed op+0x318 instead of op+0x310 in the 902 record (control NOT DECODED) | 0 | 0 |
| 0x80 | custom block | (1651 / 766) | 0 | 0 |
| 0x100 | f64 | Tool X position (1635, + WCS Y) | active plane origin's view y | 0 |
Op feed: INCH op 103 op+0x310 = -0.01, MM op 106 = -0.25 (per rev).

### 3.4 Chuck 0xd9 (memset 0xe0; dialog 2528 "Lathe Chuck Clamp / Unclamp / Re-position"; `CLChuckClamp::MapToOp 0x1800097f0`)
prm+0 u8 spindle (1539 / 1540); prm+1 u8 mode: radio 1571 Clamp = 0, 1572 Un-clamp = 1 (**3 with Eject stock 5301**), 1574
Re-position = 2; prm+8 p_2d chuck Original position (Z 1544 / X 1543 shown as diameter), prm+0x18 p_2d Final position (1548 /
1547) - each coordinate written only when it differs from the dialog by >= tol; prm+0x28 custom block (1651 / 766). Init: both
positions = GetSourceChuckRefPos. Defaults (ops 105 / 108): all 0. "Diameter only" (1551): page member only.

### 3.5 Tailstock 0xda (memset 0xd8, prm+0 = 1; dialog 2529 "Lathe Tailstock Position"; `CLTailstock::MapToOp 0x180133fb0`)
prm+0 u8 = 1 Advance / 0 Retract (radio 1573 / 1326); prm+8 / +0x10 f64 Original / Transferred position Z (1514 / 1515); prm+0x18 /
+0x19 u8 the two Auto checks (1598 / 1599; written only when page+0x2a48 is set - its meaning NOT DECODED; Retract: +0x18 = the
second Auto, +0x19 = 0); prm+0x20 custom block. Defaults (107 / 110): prm+0 = 1.

### 3.6 Steady Rest 0xdb (memset 0xc0; dialog 2530 "Lathe Steady Rest Position"; `CLSteadyRest::MapToOp 0x180129f90`)
prm+0 / +8 f64 Original / Transferred position Z (1514 / 1515); prm+0x10 custom block. Defaults (109 / 112): 0.

## 4 Dialog
`edit_lathe_operation` with a single page per opcode (templates 0x9dd..0x9e2 = 2525..2530 above; `MCPropertyPage(.., id, 0, 4)` in each
ctor; the page's block pointer = `DAT_1804b15c0 + 0x1310`, the running CLMiscOpsTp's prm, set in the ctor; MapToOp copies that prm
block into `cur_op + 0x11c0`). Control ids above are from DoDataExchange (`CLStockFlip 0x18012a960`, `CLStockXfer`, `CLBarFeed
0x1800055d0`, `CLChuckClamp`, `CLTailstock`, `CLSteadyRest 0x180129de0`) joined to the templates. No tool page (no tool; see 5).
Enable rules (`EnableDlgCtrls`, `EnableGeoCtrls`, ...), the Select... picks, the geometry selection (`OnPartSelectPb`) and the
Custom Parameters dialog (`GetMiscOpCustomParams 0x1800ca3e0`): NOT DECODED.

## 5 NCI (`CLMiscOpsTp::bnci_lmiscops 0x1800d2560`)
1. `OMgetOpMachine` (assert MiscOpsTp.cpp 0xa62), `FixLatheToolOrigin`, `SetMtHomePos`, `DatabaseRetrieve`, `InitParams`.
2. `CLNciFmt::lwr_sof` -> `lwr_sof_miscops 0x1800c0180` (formats/lathe_nci_records.md 3.2): without a tool 1016, 1025, 1020.
3. 0xd8 with prm+0x64 in {1, 2}: prev_nc_pt := home (`get_lhome_pos_sys`); `add_rapid_from_prev_pt(home -> (StockFaceZ(spindle)
   + (spindle ? -1 : +1) * prm+0x68 + WCS, prm+0x100))`.
4. **`TransferBoundaries 0x1800d07b0`** (5.3), **`EjectStock 0x1800cd5b0`** (0xd9 with prm+1 == 3 and stock in that spindle:
   `UnDefinePart(spindle)`).
5. Three records, each 0x370 bytes, header +0 gcode, +4 = +8 = op id, +0xc u8 1: **911** (+0x18: the custom block's 10 f64),
   **912** (+0x18: its 10 i32), then the op's record (below). With the custom flag 0 both are zero.
6. 0xd8 with prm+0x64 in {1, 2}: prev_nc_pt := (StockFaceZ +- prm+0x68 + WCS, prm+0x100); `SendLToolHome`.
7. op+0xb3c ("stock update"; the ent copy's `local_1e04` = ent+0xba4) := 1, `UpdateListAndDB`.

p = `world_to_view(op+0x5c0, view op+0x6d2)` (x, y); every position below is minus p.
| opcode | gcode | +0x18 | +0x20 / +0x28 | +0x30 .. | custom block |
|---|---|---|---|---|---|
| 0xd6 | **900** | u8 spindle | prm+0x08, prm+0x20 | +0x30 prm+0x28-p, +0x40 prm+0x38-p, +0x50 prm+0x48-p, +0x60 prm+0x58-p (p_2d each) | prm+0x88 |
| 0xd7 | **901** | u8 spindle | prm+0x08, prm+0x18 | +0x30 prm+0x20-p, +0x40 prm+0x30-p | prm+0x60 |
| 0xd8 | **902** | u8 spindle, +0x19 u8 prm+0x64 | prm+0x08, prm+0x20 | +0x30 prm+0x28-p, +0x40 prm+0x38-p, +0x50 prm+0x68, +0x58 prm+0x70, +0x60 prm+0x100-p.y, +0x68 feed (op+0x318 if prm+0x78 else op+0x310), +0x70 op+0x310 | prm+0x80 |
| 0xd9 | **903** | i16 prm+0 (spindle, mode) | +0x20 prm+0x08-p (p_2d) | +0x30 prm+0x18-p | prm+0x28 |
| 0xda | **904** | u8 prm+0 | prm+0x08-p.x, prm+0x10-p.x | | prm+0x20 |
| 0xdb | **905** | f64 prm+0-p.x | +0x20 prm+0x08-p.x | | prm+0x10 |
(The 0xd6 x / y subtraction uses p.x for the first and p.y for the second coordinate of every p_2d; 0xd8's +0x30 / +0x40 likewise.)
Custom block (`pCVar12`): +0 u8 on, +4 10 x i32 -> 912 +0x18, +0x30 10 x f64 -> 911 +0x18.

### 5.3 Component moves (`TransferBoundaries`, then `ErasePrevBoundaries` / `ShowBoundaries`)
BOUNDARYCLASS polygons (formats/lathe.md 7.2; scaled copies k + 0x1b of the raw ones): 0x1b / 0x1c left stock + mirror, 0x1d / 0x1e
right stock, 0x1f / 0x20 left chuck, 0x21 / 0x22 right chuck, 0x23 / 0x24 tailstock, 0x25 / 0x26 steady rest. `BackupGrComponents`
first. **`TransferComponent 0x1800d0fe0`(opcode, delta, src pair, dst pair)**: `BdryEntsToCtourRecs(src)` (needs > 2 recs), Flip
only: `MirrorCtour 0x1800cf3d0`; `TranslateCtour 0x1800d1850` by delta; `CtourRecsToBdryEnts(dst)`; `Mirror(dst -> dst mirror)`;
`Scale` the result back into the raw polygon (dst - 0x1b, x MathScale) - Flip the other way (raw -> +0x1b, / MathScale);
`ValidateComponents(0)`; 0xd6: the source polygons and their raw copies are freed (the stock leaves that spindle).
| opcode | moves |
|---|---|
| 0xd6 | stock src spindle -> other spindle by dZ = prm+0x20 - prm+0x08 (group +0x16dd or +0x16dc := 1 and TOOLPATHOPCLASS +0x246/+0x247 or +0x244/+0x245 := 1 when the part is defined); source chuck (0x1f or 0x21) by `CalcChuckOffset(prm+0x28 -> prm+0x38)`; destination chuck by the offset to (prm+0x58.x - prm+0x48.x) + prm+0x48.x + dZ, prm+0x60 (as read) |
| 0xd7 | the stock of the spindle mirrored about Z and moved by MathScale * (Z1 + Z2) (prm+0x08 and prm+0x18, WCS removed); the chuck by CalcChuckOffset(prm+0x20 -> prm+0x30) |
| 0xd8 | stock by dZ = prm+0x20 - prm+0x08 (with From stock face prm+0x18 and a part: prm+0x08 := PartMaxX(left) / PartMinX(right) first); chuck (if prm+0x48) by CalcChuckOffset(prm+0x28 -> prm+0x38), else prm+0x38 := prm+0x28 |
| 0xd9 | chuck of the spindle: clamp (prm+1 0) -> d = `CalcChuckAutoClampDist 0x1800cbf80`, unclamp (1 / 3) -> d = `CalcChuckAutoUnClampDist 0x1800cc1d0`; both then prm+0x08 = 0, prm+0x10 = 2 abs(d), prm+0x18 = 0, prm+0x20 = d + prm+0x10 (the positions the record carries) and the move below; re-position (2): CalcChuckOffset(prm+0x08 -> prm+0x18); a clamped chuck moving drags the stock of the spindle `ChuckIsClamped` names |
| 0xda | tailstock 0x23 by prm+0x10 - prm+0x08 (Auto: `TailstockMinX` / `CalcTailstockZPos 0x18010b990` replace the start / end) |
| 0xdb | steady rest 0x25 by prm+0x08 - prm+0x00 |
Whether / where these moved polygons are saved as the op's stock-after copies (op +0xb40.. via `SaveComponentsToDb`) is the same
open trace as formats/lathe.md 10 (the caller after bnci_section): NOT TRACED. Later ops see the moved stock through
`GetPrvOpBdrys` (lathe.md 7.2) only if they are saved.

Port status of the helpers: viewer/lathe_bdry.c already has BdryEntsToCtourRecs, CtourRecsToBdryEnts, Mirror, Scale, Translate
(mcmachinedef); not ported: CLMiscOpsTp (TranslateCtour, MirrorCtour, CalcChuckOffset, CalcChuckAuto*Dist, ChuckIsClamped,
Get*ChuckPos, StockFaceZ, CalcTailstockZPos) and the NCI 900..905 / 911 / 912 writers.

## 6 Mill-Turn misc ops (Pickoff / Pull / Cutoff; opcodes 232..236)
### 6.1 Commands
`MtMiscOpMgr 0x1801a03f0` (cmd "Pickoff/Pull/Cutoff"), `MtPOCO 0x1801a0470` ("Pickoff/Cutoff"), `MtPickoff 0x1801a0500`: `FUN_18019fc00`
(MtValidatePreviousOps), `FUN_18019fb20` (MtJobSetupComplete + `MTPg3Params::PickoffValid`, POCO / Pickoff only),
`lathe_product_level_ok(0)`, `RunMiscOpMgr(2 or 3) 0x18022c2e0`: **requires `GetProdEnableBits() & 0x100` (the Mill-Turn product)**
and not running in SolidWorks; then the MtMiscOpMgr wizard (NOT DECODED) that makes the ops (`CMtSpindleGripTp::NewOperation
0x180210330` etc.: `edit_lathe_operation` -> UpdateListAndDB). This app does not take the Mill-Turn product (formats/lathe.md 8.3 /
12.4: the 0x100 branches are not taken), so these commands stay out unless the user decides otherwise.
Pages: Spindle Clamp 5363 (`CMtSpindleGripPg`, 0x14f3), Spindle Sync 5343 (0x14df), Turret Park 5344 (0x14e0), Common Parameters
5345 (0x14e1), Bar Feed 6454 (0x1936), 0x14f4 / 0x14f5 (CMtTailstockPg / CMtBarFeedPg).

### 6.2 Op fields -> NCI (Regen functions; `lwr_sof_mt_miscops_no_tool` writes 1016 + 1020 first)
| opcode | gcode | writer | record (+0x18 ..) |
|---|---|---|---|
| 232 Spindle Clamping | **922** | `CMtSpindleGripTp::RegenOperation 0x1802108c0` (asm 0x180210a82) | +0x18 i16 op+0x11c0 spindle (radio 1539 / 1540), +0x1a u8 op+0x11c2 clamp (combo index 0), +0x1b u8 op+0x11c3 eject stock (5301), +0x20 f64 op+0x11c8 (edit 5392; handler name `OnEnChangeDwellEd`), +0x28 u8 op+0x11d0 transfer stock (5391), **+0x30 f64 computed** (`ProcessChuck 0x180210570`: CalcChuckAutoClampDist / CalcChuckUnclampDist, then MoveChuck, CheckChuckInStock), +0x38 i16 op+0x11d2 |
| 233 Spindle Move | **923** | `FUN_180211790` (CMtSpindleMoveTp, asm 0x1802118db) | +0x18 i16 op+0x11c0, +0x1a i16 mode op+0x11c2, +0x1c u8 op+0x11c4 (missing in the decompile, asm 0x18021191e), +0x40 i16 op+0x11fa; mode 1: +0x20 op+0x11d0, +0x28 op+0x11e0, +0x30 i16 op+0x11f8, +0x38 0; else: +0x20 op+0x11c8, **+0x28 / +0x38 computed** (`FUN_1802114f0`), +0x30 0 |
| 234 Spindle Sync | **924** | `FUN_180211c90` (CMtSpindleSyncTp, asm 0x180211dd6) | +0x18 i16 mode op+0x11c0, +0x20 16 bytes op+0x11c8, +0x30 u8 op+0x11d8, +0x38 f64 op+0x11e0, +0x40 i32 op+0x11e8, +0x44 / +0x46 / +0x4a i16 op+0x11ec / +0x11ee / +0x11f2, +0x48 u8 op+0x11f0 (0 in mode 2), +0x49 u8 op+0x11f1 (mode 1 only) |
| 236 Turret Park | **926** | `FUN_180213a60` (CMtTurretTp, asm 0x180213ba2) | +0x18..+0xd8 = op+0x11c0..+0x1280 copied, except the low dwords of +0x80 / +0xc0 (always 0), +0x20 / +0x40 / +0x60 (0 unless op+0x1289), +0xa0 (0 unless op+0x1288); +0xd8 u8 op+0x1280, +0xdc i32 op+0x1284, +0xe0 / +0xe1 u8 op+0x1288 / +0x1289, +0xe2 i16 op+0x128a, +0xe4 0x18 bytes op+0x128c, +0xfc i16 op+0x12a4 |
(925 = `CMtTailstockTp::RegenOperation 0x180212870`, opcode not in any sample: not checked.) The component side (MoveChuck,
TransferStock 0x180210b60, `ProcessTransferStock` -> group +0x16dc / +0x16dd, `MtChuckPrm::MakeOperation 0x18021f150` /
`MtPointPrm::MakeOperation 0x18023c610` -> SaveComponentsToDb, formats/lathe.md 10): NOT DECODED here.

### 6.3 Oracle (`tools/tests/lathe_misc_oracle.py PART..`)
Rebuilds the 922 / 923 / 924 / 926 record of every stored op of those opcodes from its op record and compares the whole record
(+0x18 .. end; header op ids / flag too). Result 2026-12-02: **MATCH on all 26** (2017 "TUTORIAL #1 TURNING TOOLPATHS.mcam" ops 5,
7..15, 17..20; X9 "TUTORIAL #1 TURNING Toolpaths.mcx-9" ops 7, 9..17, 19..22). The computed fields are taken from the stored
record (922 +0x30 = +-0.047; 923 +0x28 / +0x38 e.g. 2.5434 / -25.7667) - their engines (ProcessChuck, FUN_1802114f0) are NOT
DECODED, so these are the only unchecked bytes.

## 7 Oracle availability
- Opcodes 214..219: **none** with NCI in any sample scanned (1588 files: ~/mastercam-re/files, <mastercam-samples>,
  shared Mcam2017, tools/tests/screenshots/PARTS); only the defaults records (LATHE_INCH ops 99..109, LATHE_MM 102..112).
- Opcodes 232 / 233 / 234 / 236: the two Mill-Turn tutorials above (6.3). 235 / 925: none.

## 8 Next
1. Port needs (a) the lathe machine group with its components (lathe-mgroup), (b) the misc-op NCI writers 900..905 / 911 / 912 and
   lwr_sof_miscops (lathe_nci_records.md 3.2), (c) TransferBoundaries' moves on lathe_bdry.c, (d) the SaveComponentsToDb trace
   (lathe.md 10) - and an oracle: a Mastercam part with a Stock Flip / Transfer / Advance / Chuck / Tailstock / Steady Rest op and
   its NCI (to be made on Windows).
2. NOT DECODED: prm+0x10 (init 1e30), the Select... picks, the geometry transfer (Save_ent_idns_ToOp, TransferSelectedGeometry,
   BlankEntListGeometry), CalcChuckOffset / CalcChuckAuto*Dist / ChuckIsClamped, the Custom Parameters dialog, lathe_product_level_ok,
   the Mill-Turn wizard and its computed fields.

## 9 Port (2026-12-03, branch lathe-parthandling)
Code: `viewer/lathe_misc.c` / `.h` (checks, new-op record, NCI records, the section), `viewer/nci_write.c` `nciw_misc_section` (+ the
lathe start writers `bnci_wr_l1016` / `bnci_wr_l1020`), `viewer/core_ui/cui_lmisc.c` (menu command, page, OK, stored-op regeneration),
`viewer/core_ui/cui_lmisc_tpl.inc` (templates 2525..2530, generated by `tools/gen_lmisc_tpl.py`), `viewer-qt/src/lmiscdlg.cpp` (the sheet),
hooks in cam2d.c (gen), mcam_saveops.c (save), cui_dirty.c (regeneration), cui_ops.c (menu), cam_cli.c (`lmisc-nci`).

### 9.1 Decoded here (in addition to 1..8)
- **`bnci_wr_l1016 0x180093900`** (decomp/nciw/core_wr.c l.2032): the lathe 1016 is not the mill one: +0xc = 1, no origin at +0x28..+0x38,
  +0x42 = op+0x602 as read; the rest as the mill 1016.
- **`bnci_wr_l1020 0x180093fe0`** (Ghidra DecompAt on ghidra_core, 2026-12-03): +0xc = 1, +0x18 length / +0x20 = +0x28 diameter / +0x30
  centre x of `LATHEPROJECTCLASS::GetSetupStockSize 0x18010e090` (polygon 0x1b / 0x1d by op[0x541]: MaxX - MinX, 2 MaxY (YStatus 1) or
  -2 MinY, (MinX + MaxX) / 2; not defined: 0), +0x70 (char)op[0x289], +0x74 op+0x548, +0x96 material name ("NONE").
- The material: `OMgetOpMaterialName` (body not dumped) - the stored misc ops have op+0x554 = 0 and carry their machine group's material
  (the root of op+0x28c, group +0x11d0): taken so, checked on the 28 ops.
- **The 1020's components of a Mill-Turn op**: `CMtSpindleGripTp::RegenOperation 0x1802108c0` runs ProcessChuck / EjectPart /
  ProcessTransferStock **before** `lwr_sof_mt_miscops_no_tool`, so GetSetupStockSize reads the state after the op's own moves = the op's
  saved stock copies (op+0xb40 / +0xb44). The lathe misc ops write lwr_sof before TransferBoundaries: GetPrvOpBdrys' state.
- `CLMiscOpsTp::TransferBoundaries 0x1800d07b0` changes the prm copy the records read: 0xd8 From stock face (prm+0x08 := PartMaxX(left)),
  0xd8 no chuck position (prm+0x38 := prm+0x28), 0xd9 clamp / unclamp (computed positions), 0xda Auto (TailstockMinX / CalcTailstockZPos).
- `lwr_sof_miscops 0x1800c0180`: Stock Advance with prm+0x64 in {1, 2} writes 20800 + 1002 in the start block too (besides the rapids
  of bnci_lmiscops).
- MapToOp of the pages: `CLStockFlip::MapToOp 0x18012b340` (prm+0 = radio index != 0; Z = AddWCSOriginToX(edit); p_2d = (Z, D * 0.5) +
  AddWCSOriginToPt; then the 0x118-byte copy), `CLBarFeed::MapToOp 0x180006130` (prm+0x64 = Pull ? 2 : (Use tool stop != 0); prm+0x54 the
  level radio byte; prm+0x100 = Tool X * 1.0 + AddWCSOriginToY). Enable rules `CLStockFlip::EnableDlgCtrls 0x18012ab20`, `EnableGeoCtrls
  0x18012ac30`, `EnableLevelCtrls 0x18012adf0`, `EnableSpdlCtrls 0x18012ae90` (read in outline; applied to the six pages alike).
- Correction to 6.3: the stored Mill-Turn misc ops are **28** (14 per part), not 26.

### 9.2 Oracle: the stored Mill-Turn misc ops (`cam_cli PART lmisc-nci all`, `tools/tests/lathe_misc_test.sh`)
The whole section (-2, 1016, 1020, the op record, -3) regenerated by the app's code and compared record by record with the stored one
(all bytes but the time stamps and the file offsets): **28 / 28 IDENTICAL** (2017 ops 5, 7..15, 17..20; X9 ops 7, 9..17, 19..22). Stand-ins
(counted, 26 per part): the 12 computed fields (922 +0x30, 923 +0x28 / +0x38: ProcessChuck / FUN_1802114f0 NOT DECODED) and the op's
own stock copies for the 1020 (14). In the app: a stored misc op is regenerated as a Probe op (cui_dirty.c regen_prep -> `lmisc_regen_index`:
the section replaced, the op record unchanged); `lmnci:N` (script) does it for one op.
Post: the app's post refuses lathe ops (decision P4); viewer/mp's NCI reader (nci_ascii.c) reads 922 / 923 / 924 but not 926 (NOT DECODED
there) nor 901..905; no stored NC exists for the tutorials - not posted.

### 9.3 New Lathe misc ops (menu Lathe toolpaths > Misc Ops > Stock transfer .. Steady rest; script `lmisc:0xd7`, `lmset:ID=V`, `lmok`)
- Command: the active lathe group (as the other new lathe ops: a Mill-Turn group is refused, LGN-2), `ComponentsOK` with the components
  GetPrvOpBdrys gives a new op (`lmisc_components`), Mastercam's refusal texts 665..670; InitOperation source (config 17028, lnop_source).
  IsLatheOpSupported / MtJobSetupComplete / CheckInsertInLockedGroup taken as passed (as Face); lathe_product_level_ok: decoded and ported
  in lathe-parthandling2 (10.1), the SIM taken as Lathe product / Lathe level (PENDING LPH-1).
- Record: the defaults file's op (or list_op_get_prev's), comment cleared, stock copies cleared, reset_lathe_op_prm_defaults' head (no
  misc case), the active planes, home + WCS; the page's values as record patches.
- Page: the template's controls at their positions; bindings from DoDataExchange / MapToOp (3.1..3.6). Greyed (their actions NOT DECODED):
  every Select... (the point / geometry picks), Custom Parameters..., Chuck Position... (Stock Advance), Diameter only (the Tailstock Auto
  checks: ported in 10.3). A WCS origin other than 0 is refused at OK (AddWCSOriginToX).
- Generation (cam2d.c -> `lmisc_gen`) refuses what bnci_lmiscops would do with a NOT DECODED / NOT PORTED branch: Stock Advance with Use
  tool stop / Pull stock (tool-less rapids around the records), a Tplane origin in a view other than Top (Chuck Clamp / Un-clamp,
  Tailstock Auto, the right spindle: ported in 10.2). Allowed: Stock Transfer, Stock Flip, Stock Advance (Push, no tool
  stop), Chuck Re-position, Tailstock (no Auto), Steady Rest.
- Save: the op record (no NCI written, as every op saved here; no TP records). NOT PORTED (noted by the save): the component moves
  (TransferBoundaries / TransferComponent, MirrorCtour / TranslateCtour) and their stock-after copies (UpdateOpStock / SaveComponentsToDb
  NOT TRACED), the group +0x16dc / +0x16dd flags Stock Transfer sets, the geometry transfer (Save_ent_idns_ToOp).
- **No Mastercam oracle** for 214..219 (7.): the records are checked against the decode only (scenes lph_*); the NCI of a new misc op is
  built by `lmisc_section` (the same writers as the 28 stored ops) but not saved.

### 9.4 Mill-Turn 232..236 as new ops: NOT DECODED (out)
RunMiscOpMgr needs the Mill-Turn product (GetProdEnableBits & 0x100) and its MtMiscOpMgr wizard is NOT DECODED: the menu item
Pickoff/Pull/Cutoff stays greyed.

## 10 Port, second part (2026-12-03, branch lathe-parthandling2 from 4c000824 + master 4464beba)
### 10.1 lathe_product_level_ok (LPH-1)
mastercam.dll export 4050 `lathe_product_level_ok(k)` @0x1801103b0 = `lathe_product_level_ok_no_warn` @0x1801105c0 and, refused, the
warning (opmanres 3193 "Warning - SIM upgrade required to access selected function\n%s%s\n%s%s", 3242 "\tCurrent Lathe level: ", 3245
"\tRequired level: ", level names 3246 "Entry" / 923 "Lathe" / 3158 "Invalid level"). no_warn: refused unless product bits (0x1808d6be4)
& 0x20 or & 0x100, or FUN_18010e8f0 (SIM version 0x1808d6b28 >= 0x190 and SIM type FUN_18010b190 2, or 3 / 4 with seats 0x1808d6b78 +
0x1808d6b7c > 0); Lathe level L = (type 2 ? u16 0x1808d6b2c : s16 0x1808d6bd4), 0 Lathe, 1 Entry; k 1 needs L in {0, 1}, k 0 needs L 0.
Ported: `lmisc_product_level_ok` (lathe_misc.c) with the SIM as `LMISC_SIM` = Lathe product, Lathe level (PENDING LPH-1).

### 10.2 The components and the distances TransferBoundaries computes (lathe_misc.c `lpc_*`)
- Components: `lmisc_components`' LBDRY ids loaded into a BOUNDARYCLASS (lathe_bdry.c) as lathe_rapid.c load_components does.
  COMPONENTCLASS Defined / MinX / MaxX / MinRad / MaxRad (0x18000d6d0 / 0x18000d360: GetMinY / GetMaxY on k or its mirror by YStatus,
  -1e30 none) and LATHEPROJECTCLASS Part / Chuck / Tailstock MinX / MaxX / MinRad / MaxRad (scaled: x * MathScale, result / MathScale
  unless +-1e30; the one-x forms take x -+ tol (/ MathScale)).
- BOUNDARYCLASS::MinYDistB1ToB2 0x1800398d0 / MinYDistB1PtsToB2 0x1800395b0 (mcmachinedef): B1 copied to 0x16 + QuadrantArcs, the
  entity start points strictly inside (x1, x2) and the ends x1 / x2; the least magnitude; B2 -> B1 negated when not larger.
- Chuck Clamp: CLMiscOpsTp::CalcChuckAutoClampDist(sp, 0) 0x1800cbf80; Un-clamp / Re-position: CalcChuckAutoUnClampDist(sp) 0x1800cc1d0
  with the machine's chuck jaws (CCNCMachine::ActiveChuckJaws 0x180066140 = ActiveComp(0x6b, sp): FindComponentsByType in tree order, the
  first whose group (CMachineComponent::Group: the group whose first component is its top ancestor) has the spindle's class / type;
  CChuckJawsComponent::UParams 0x180098200 = Params +0x4a0, +0x90 in {4, 5, 6} the collet rules) - lathe_axis.c `la_active_chuck_jaws`
  (mdef_read's tree). Then prm +0x08 = 0, +0x10 = |2d|, +0x18 = 0, +0x20 = d + |2d| (TransferBoundaries 0xd9, LAB_1800d0d3f).
  lathe.mcam_8: Clamp d = 0 (the jaws touch the stock), Un-clamp d = 0.08 (jaws type 0: PartMaxRad 2 + 2 / 25 - ChuckMinRad 2) - scene
  lph_clamp (`lmrec:N` prints the record).
- Stock Advance From stock face: PartMaxX(0, 1) left / PartMinX(1, 1) right (lph_advance_right: right 4.0).
- Tailstock: TailstockMinX(1) (prm +0x19 with Advance) and LATHEPROJECTCLASS::CalcTailstockZPos 0x18010b990 (prm +0x18: the 30 degree
  line of the stock's centre hole; z = s.x - s.y / tan 30). No part on the disc has a tailstock (1366 parts searched for an LBDRY of
  polygon 8): not exercised.
- GetSetupStockSize: the right-spindle stock (component 1) for an op of spindle 1 (op +0x541).

### 10.3 Tailstock page Auto checks
CLTailstock::OnInitDialog 0x1801341e0 (CalcTailstockZPos, TailstockMinX), MapToDlg 0x180133e00 (a new op: the checks on where allowed),
EnableZPosCtrls 0x180133b80 (Advance: 1598 with a tailstock -> 1514 = TailstockMinX, 1599 with z -> 1515 = z; Retract: 1598 with z ->
1514 = z, 1599 off; the Z edits greyed under a checked Auto), OnAdvanceRb / OnRetractRb (1599 := 1598), MapToOp 0x180133fb0 (only when z
was found: Retract prm +0x18 = 1598, +0x19 = 0; Advance +0x18 = 1599, +0x19 = 1598).

### 10.4 Traced, NOT PORTED (left)
- The stock-after copies: mccore FUN_180103fb0 (decomp/mccore_filter.c l.3719-3738) after a lathe op with GetProdEnableBits & 0x120:
  copy_prev_lathe_op_boundaries (when the op has none), ValidateComponents, then LATHEPROJECTCLASS::SaveComponentsToDb 0x180110b60: per
  component polygon the old LBDRY deleted, FillInDbEnt (mdef 0x180033060: lathe_bdry +0 count, +4 polygon, +5 valid, +8 op id, +0x28
  scale 1000, +0x30 i16 1, +0xa8 1; 0x90 header + 0x78 per entity on disk) and store_ent_assoc sub 10 -> op +0xb40 / b44 / b48 / b4c /
  b50 / b84, op +0xb3b = 1 unless a polygon is invalid; bnci_regenerate (decomp/dirty/core_regen.c l.900-916) the same after
  LatheOpsToBdrys. The moves themselves: TransferBoundaries 0x1800d07b0 (0xd6 stock to the other spindle + group +0x16dc / +0x16dd and
  TOOLPATHOPCLASS +0x244..+0x247, chucks by CalcChuckOffset 0x1800cc690; 0xd7 mirror + translate; 0xd8 stock by prm +0x20 - +0x08 and the
  chuck; 0xd9 the chuck, the clamped stock with it (ChuckIsClamped 0x1800ccd70), warning 0x1580; 0xda / 0xdb by the Z difference) through
  TransferComponent 0x1800d0fe0 (BdryEntsToCtourRecs, MirrorCtour 0x1800cf3d0, TranslateCtour 0x1800d1850, CtourRecsToBdryEnts, Scale).
  lathe_bdry.c now exports the record conversions (`lb_bdry_ents_to_ctour_recs`, `lb_ctour_recs_to_bdry_ents_k`); the save notes the
  copies as not written.
- Stock Advance Use tool stop / Pull stock (lwr_sof_miscops 20800 / 1002, add_rapid_from_prev_pt, SendLToolHome 243 lines,
  get_lhome_pos_sys), the Select picks / TransferSelectedGeometry, the Custom Parameters dialog (GetMiscOpCustomParams 0x1800ca3e0: a
  CBCGPDialog FUN_1800c9ef0 whose data exchange is not read), Chuck Position..., Diameter only.


## 11 Component moves and the stock-after copies (lathe-parthandling3, 2026-12-03)

### 11.1 Ported (viewer/lathe_misc.c "the component moves", viewer/mcam_saveops.c the misc-op save branch)
- `CLMiscOpsTp::TransferBoundaries 0x1800d07b0` (`transfer_boundaries`) on the prm copy lathe_records leaves (the Auto values), all six
  opcodes as in 10.4, through `TransferComponent 0x1800d0fe0` (`xfer_comp`: BdryEntsToCtourRecs, n > 2; 0xd7 `MirrorCtour 0x1800cf3d0`;
  `TranslateCtour 0x1800d1850`; CtourRecsToBdryEnts(dst, 0.0); Mirror(dst -> dst + 1); 0xd7 Scale(dst -> dst + 0x1b, 1 / MathScale), the
  others Scale(dst -> (uint8)(dst + 0xe5), MathScale); `LATHEPROJECTCLASS::ValidateComponents(0) 0x180112e40`; 0xd6 frees the source),
  `CalcChuckOffset 0x1800cc690` (`chuck_offset`), `ChuckIsClamped 0x1800ccd70` (`chuck_clamped`). Stock Flip's RemoveWCSOriginFromPt is
  the identity (the page refuses a WCS origin, lmisc_ok).
- `CLMiscOpsTp::EjectStock 0x1800cd5b0` (bnci_lmiscops after TransferBoundaries): Chuck Un-clamp with Eject stock (prm +1 == 3) and the
  part defined: `UnDefinePart 0x180111cd0` = `COMPONENTCLASS::UnDefine(.., 0) 0x18000e320` (k, k + 0x1b, the mirror, + 0x1b freed).
- `LATHEPROJECTCLASS::SaveComponentsToDb 0x180110b60` for a new misc op on save (mccore FUN_180103fb0, decomp/mccore_filter.c
  l.3719-3738): per bCompBdrys {0, 2, 4, 6, 8, 10} not defined -> id 0, else `BOUNDARYCLASS::FillInDbEnt` (mdef 0x180033060,
  `lmisc_lbdry_body`: k < 0xe and mask 0x3555, the polygon defined; +0 n, +4 k, +5 valid (polygon f50[0x10], set to 1 for op 0x7fffffff),
  +8 op id, +0x28 f10, +0x30 i16 1; the entities 0x78 each from +0x90) + store_ent_assoc(sub 10) -> op +0xb40 / b44 / b48 / b4c / b50 /
  b84; op +0xb3b = 1 unless a written polygon's valid byte is 0. The LBDRY record head: colour 0x9f, the main level, +0x4a = 1 and i16
  +0x18 = 1 (measured: the 20 LBDRY records of lathe.mcam_8). The op saved before it in the same save is the one GetPrvOpBdrys reads:
  the next new misc op loads that op's six bodies (`lmisc_components_after` PREV).

### 11.2 Oracle (`cam_cli PART lbdry-check`)
For every stored op with copies (op +0xb40 / +0xb44 nonzero): the components it saw (GetPrvOpBdrys) written back with its own id by
`lmisc_lbdry_body`, compared with its stored LBDRY bodies. A component the op does not change must come out byte for byte.
- 2017 "TUTORIAL #1 TURNING TOOLPATHS.mcam": **50 equal, 26 differ** (X9 the same); lathe.mcam_8: 6 / 2; millturn.mcam_8: 8 / 8. Every equal copy is
  a component the op leaves alone (the chucks and the other stock after turning ops, the components after a Turret Park / Spindle Sync).
- The differences, all explained: (a) the turning ops' own stock (slot 0 / 1 after Lathe Rough / Finish / Face / Groove / Drill: the
  stock after cutting, UpdateOpStock / the stock model, not part of the misc moves); (b) tutorial ops 1..7 slot 1: the stored record is
  an older writer's (k = 0xfe, op id 0, a 3x3 identity at +0x40: FillInDbEnt refuses k >= 0xe, so Mastercam 2017 never writes one; those
  ops were not re-saved); (c) the Mill-Turn misc ops 232 / 233 (CMtSpindleGripTp / CMtSpindleMoveTp: MoveChuck, TransferStock - not
  ported, LPH-2 / LPH-3) move their chuck / stock. No sample holds a lathe misc op 214..219 (section 7): the moves themselves have no
  stored oracle.
- The app's saves (scene lph_copies, lph_flip, lph_chuck_repos; `cam_cli lph_copies.mcam lbdry-check`): the new ops' copies are written,
  the components they do not move equal to the previous op's byte for byte (lph_copies: op 4 reads op 3's new copies); the moved ones
  differ in their coordinates and the entity fields CtourRecsToBdryEnts rebuilds (lph_copies: Re-position X 1.5 moves the chuck alone
  (|dy| >= tol), Re-position Z -0.25 moves the clamped chuck and the stock with it (ChuckIsClamped), Flip mirrors and translates the
  stock).

### 11.3 Not ported (left)
- 0xd6 Stock Transfer's group flag (op_group +0x16dd / +0x16dc = 1: a group-record patch) - the save notes it.
- A new non-misc lathe op saved before the misc op: its own copies are NOT DECODED (UpdateOpStock), so the misc op's copies are not
  written (the save notes it). The in-session NCI (lmisc_gen) of a second new misc op still reads the stored components, not the first
  new op's (only the save chains them).
- Stock Advance Use tool stop / Pull stock: bnci_lmiscops writes get_lhome_pos_sys 0x1800bf540 (op +0x868: 1 op +0x870 world_to_view,
  2 the tool's GetHomePos + WCS origin, else CCNCMachine::GetToolChgPos) -> add_rapid_from_prev_pt 0x1800bdc90 (WriteHomePosPts,
  ToolIntersectsComponent, calc_lathe_ref_pt, add_rapid_pts) before the records and SendLToolHome after them - the same home-position
  machinery every lathe op's start / end rapids need (lathe.md 6.5, NOT DECODED there either): NOT PORTED.
- LPH-2 / LPH-3 engines: `CMtSpindleGripTp::ProcessChuck 0x180210570` = 922 +0x30 = CalcChuckUnclampDist 0x18020f810 (op +0x11c2 == 0)
  or CalcChuckAutoClampDist 0x18020f3e0 (the CLMiscOpsTp rule with the part of the other spindle when the own is not defined, and with
  no overlap the machine chuck's UParams +0x58 / ChuckMinRad), then MoveChuck 0x1802102a0 and CheckChuckInStock 0x18020fef0; 923 +0x28 /
  +0x38 FUN_1802114f0. Traced, not ported (the stored values stay, as answered).
- The Select picks, TransferSelectedGeometry, Custom Parameters, Chuck Position, Diameter only: unchanged (10.4).


## 12 Mill-Turn engines, the chain, the group flag, Custom Parameters (lathe-parthandling4, 2026-12-04)

### 12.1 The Mill-Turn misc engines (LPH-2 / LPH-3: computed now)
`mt_process` / `mt_after` (viewer/lathe_misc.c) on the components GetPrvOpBdrys gives the op (`lpc_load`):
- 232 Spindle Clamping, `CMtSpindleGripTp::RegenOperation 0x1802108c0`: `ProcessChuck 0x180210570`. Its parts:
  - `CalcChuckUnclampDist 0x18020f810` (op +0x11c2 == 0) or `CalcChuckAutoClampDist 0x18020f3e0`.
  - `MoveChuck 0x1802102a0`. `CheckChuckInStock 0x18020fef0` gives a message only.
  - The result is 922 +0x30.
  - Then Un-clamp + Eject (op +0x11c3): `EjectPart 0x180210160`.
  - Or Clamp + Transfer stock (op +0x11d0): `ProcessTransferStock 0x180210710` -> `TransferStock 0x180210b60`, through `CMtMiscOpsBase::TransferComponent 0x18020ed70` (TranslateCtourZeroIndex 0x18020efc0; Scale dst -> dst + 0xe5 by MathScale; no ValidateComponents). It also sets the OMgetOpMachineGroup flag (+0x16dd from spindle 0, +0x16dc from spindle 1).
- 233 Spindle Move, `FUN_180211790`: `FUN_1802114f0` -> ComputeOffset `FUN_180210e10`.
  - Modes: 0 op +0x11d8, 3 op +0x11e8, 4 -op +0x11f0, 2 GetCurOpBdrys(0x7fffffff) (the group's own components), 1 nothing.
  - pos -> 923 +0x28, off -> +0x38. The chuck and the spindle's stock are moved by (off, 0).
- The machine data: the active chuck / jaws (ActiveComp 0x6a / 0x6b of the spindle; `la_active_comp_params` in lathe_axis.c, generalised from `la_active_chuck_jaws`). Each one's Params block holds:
  - UParams +0x88 / +0x90 (jaws type) and chuck UParams +0x58.
  - GeoParams +0 / +8 / +0x10 / +0x18 and the byte +0x20.
  - `CChuckJawsComponent::GetZPosition 0x1800957b0` (CalcRefPtVec 0x180093f00, GetStepValues 0x180095550).
- 234 Spindle Sync / 236 Turret Park move nothing. Their 1020 is now the GetPrvOpBdrys stock (FillInDbEnt body -> `ls_from_lbdry`), not the op's own copies.
- The machine read: the Mill-Turn tutorial parts' machines have ClassEnt components stored as ASSOC **39**, not 38.
  - CCNCMachine's component-ent switches (mcmachinedef l.62111-62118, l.195105-195108) treat 0xc and 0x25..0x28 alike. `MDEF_CLASSENT_SUB` (mdef_read.h) now reads 0x25..0x28 as ClassEnt archives.
  - Those machines also hold reference positions / machining modes (+0xea0 / +0xea8, NOT PORTED). `mdef_machine_read_ro` reads such a machine without them, for the lathe component lookups only. `mdef_machine_read` (the save / mdef writer path) still refuses them.
- Oracle: `tools/tests/lathe_misc_test.sh`. 2017 / X9 "TUTORIAL #1 TURNING TOOLPATHS.mcam": **14 / 14 identical per part, 0 stand-in fields** (before: 26 stand-ins per part).
  - The computed values match the stored ones (op 8 0.047, op 9 2.5434 / -25.7667, op 10 0.5434 / -2.0, op 13 5.4934 / 4.95, op 18 28.3101 / 22.8167, ops 11 / 14 -0.047, op 12 0.047).
  - When the machine cannot be read, the stored record is kept as before (LPH-2 / LPH-3 fallback, counted as stand-ins).
- `cam_cli PART lbdry-check` now runs the MT ops through mt_after. Tutorial: **60 equal, 16 differ** (was 50 / 26).
  - Ops 8, 9, 10, 12, 13, 18 copies are equal byte for byte.
  - Ops 11 / 14 (Clamp + Transfer stock) differ only in the transferred stock's +0x28 (the polygon scale f10: stored 1000.0, ours 0). CtourRecsToBdryEnts(dst, 0.0) keeps the destination polygon's old +0x10. Mastercam's LATHEPROJECTCLASS persists across commands (LPH-4), so it still holds the value an earlier op loaded; ours is a fresh class per op. **LPH-6 PENDING.**
  - The other 14 are the explained (a) / (b) of 11.2.

### 12.2 The new misc ops' chain in session (lmisc_gen, lmisc_can_start)
- A second new misc op reads the first one's after-state, as the save does (11.1). `lmisc_chain` walks the session ops (`cam_get_prev_ops_fn`; CamPrevOp gained `cop`), and before `lmisc_records` / `setup_stock_size` it sets g_prev / g_prevn.
- A new non-misc lathe op in between breaks the chain (its copies are NOT DECODED, UpdateOpStock). The file's components are used then, with a warning on the op.
- `lmisc_can_start` checks the chain's components (MiscOpComponentsOK). Scene **lph_chain_xfer**: Chuck Un-clamp + Eject on the right spindle, then Stock Transfer is accepted (it was refused: "Stock defined in both spindles").

### 12.3 Stock Transfer's group flag
- TransferBoundaries' gflag on a new 0xd6 op is patched into the lathe group's record on save (`grp_flag_patch`, mcam_saveops.c): bit 1 -> +0x16dd, bit 2 -> +0x16dc.
- The group is found by `lfn_lathe_group`. When it is not found, the save notes it (_MCAssert MiscOpsTp.cpp 0x263 / 0x278).
- Checked on a copy of lathe.mcam_8 with both flags zeroed: lph_chain_xfer's export has +0x16dd = 1 (left -> right) and +0x16dc = 0. The real lathe.mcam_8 already holds 1 / 1.

### 12.4 Custom Parameters... (766)
- `GetMiscOpCustomParams 0x1800ca3e0` (opcode, op_misc *).
  - Asm 0x1800ca42e / 0x1800ca435: dialog +0x12710 = opcode, +0x12718 = the block. Then DoModal, and IDOK -> 1.
  - The dialog is a CBCGPDialog FUN_1800c9ef0, template 0x9ec = 2540.
- OnInitDialog FUN_1800ca960:
  - FUN_1800caa00 sets the labels: CPostText::SetDlgControlTextFromIndex page 0x35, entries 0x15 x (opcode - 0xd6) + 1..20.
  - The part's post text is NOT DECODED, so the template's "Custom integer #n:" / "Custom real #n:" are shown, as cui_ldrill.inc does.
  - Then FUN_1800ca4c0: MCLong 1654..1675 from block +4 + 4k (range +-0x7fffffff), MCReal 1679..1698 from +0x30 + 8k.
- OnOK FUN_1800ca9a0 -> FUN_1800ca7f0 writes them back. Cancel leaves the block.
- The callers pass the 1651 check's block. CLStockXfer 0x18012d590 +0x88, CLStockFlip 0x18012b750 +0x60, CLBarFeed 0x1800064e0 +0x80, CLChuckClamp 0x180009d50 +0x28, CLTailstock 0x1801341a0 +0x20, CLSteadyRest 0x18012a0d0 +0x10.
- The button is enabled with the check (EnableDlgCtrls: this +0x74ec = DDX_Check 0x673).
- The values reach 911 / 912 as before (section 10).
- Ours: cui_lmisc.c `LB_CUST`, `lmc_open` / `lmc_text` / `lmc_set` (script `lmset:766`, `lmcset:ID=V`, `lmcset:1` OK, `lmcset:2` Cancel). Qt: a second LmiscDialog (cust) over the disabled sheet. Help (9) NOT DECODED.
- Scenes: lph_custom, lph_custom_open.

### 12.5 Left
- Select 1516..1519 / 1526 / 1528 / 1565 / 1570 (point picks: lathe-cutoff4's pick, not merged here), Chuck Position... 1513 / 1650, Diameter only 1551: still greyed.
- Stock Advance Use tool stop / Pull stock (home / rapid code: lathe-cutoff4).
- LPH-6.

## 13 Parameters of stored part handling operations (2026-12-17)
Turret Park, Spindle Sync, Spindle Clamping, Spindle Move and the six lathe misc ops open on their stored record and are saved: formats/lathe.md 19.3.
Greyed, value kept: Turret Park's turret 5489 and Destination 2099 (their lists NOT DECODED), an axis whose type is a travel limit or none, Spindle Move's
Select... 776; the lathe misc ops' Z / diameter values with a WCS origin other than 0. CAxisCombination::StationMax (the station's upper limit) is not checked.
