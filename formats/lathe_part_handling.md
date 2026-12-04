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
