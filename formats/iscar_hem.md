# ISCAR HEM (High Efficiency Machining) - Mastercam 2017 decode

Decoded 2026-12-09. Decode only: nothing here is ported yet. Sources:

- `decomp/mccore_toolpage.c` (ToolPageHEM, mccore.dll).
- `decomp/hem/mccore_calc.c`: CalcHemFeedSpeed and prm_hem::OverrideFeedsAndSpeeds. Ghidra project ghidra_core/mccore
  (DecompAt), 2026-12-09.
- `decomp/hem/vt448.txt`: VtSlot of ToolPageHEM +0x448.
- `decomp/mcmill_all.c` (HST2DCutParametersPageBase and the engines).
- `decomp/mcmill_hst2d_dyn.c`, `decomp/mcmill_hst2d.c`.
- tlcore.dll disassembly: objdump, 2026-12-09.
- Resource tables: tools/pe_dialogs.py on mccoreres / mcmillres, and the mcmillres string table.

"Line" means a line of the decomp file named. "op" is the `operation` struct. The record (the stored ent) = op + 0x68:
mccore MapToOpEnt 0x180880c40 (l.1495-1570) uses ent offsets that are exactly the op offsets + 0x68. The Tool page and
the HST pages address the op as page +0x1560 -> "local" + 0x20f0. For example, `MaxToolSpindleRPM(local + 0x20f0)`
(l.586-588) and the opcode at local +0x20f4 = op +4. So page-level offset 0x3788 = op +0x1698 = record 0x1700.

## 1. Overview

1. **What it is.** HEM is a feed and speed calculator owned by the Tool page (mccore ToolPageHEM, dialog 25524). It
   writes its results into a per-op struct `prm_hem` (0x38 bytes).
2. **What it changes.** It never changes the op's own feed and spindle fields in the dialog. Instead, every engine
   swaps in `prm_hem` feed and rpm while the toolpath is generated, and restores its own values afterwards
   (section 5).
3. **2D HST stepover.** For 2D HST Dynamic Mill and Dynamic Contour (style 0 / 2) with HEM on, the Cut Parameters page
   swaps its stepover edits for a 5 / 7 / 10 % combo. The engine's stepover then comes from that combo
   (LoadDynPockParm).
4. **Two modes** feed `OverrideFeedsAndSpeeds`:
   - **HEM.** Needs an ISCAR tool and an HST op: [0] avail and [1] on.
   - **RCTF.** "Use RCT only" (`OnBnClickedHemUseRctOnly`): any mill tool that is not a full-radius end mill, on any
     op that has the Tool page with HEM controls. Flags [3] avail and [2] on.

   The meaning "radial chip thinning factor" is an inference from the handler name and the formula in section 4.
5. **Availability.** HEM is available only if the selected tool's assembly-item manufacturer is
   `TlManufacturer::s_Iscar`. That ID is the GUID `76DB21324179DF1197C77490DFD72085`: the "ISCAR" row of every
   2017 .tooldb (section 6).

## 2. prm_hem layout

| off | type | meaning | written by | source |
|---|---|---|---|---|
| +0x00 | u8 | **HEM available** = IsHemAvail() | GetHemCtrls (every Map/Kill), UpdateHemPrmsOnExit clears it | l.535-537, l.2462-2470 |
| +0x01 | u8 | **HEM on** = check 10156 (page +0x35e18) | GetHemCtrls l.551-554; cleared with +0 by UpdateHemPrmsOnExit (2-byte store) | l.551, l.2468 |
| +0x02 | u8 | **RCTF on** = check 10158 (page +0x35e1c) | GetHemCtrls l.555-558 | |
| +0x03 | u8 | **RCTF available** = IsRctAvail() && check 10156 == 0 | GetHemCtrls l.538-546; UpdateHemPrmsOnExit l.2474-2478 (with stored +1) | |
| +0x04 | 4 bytes | padding (InitHemVars does not test or write it) | | l.877-882 |
| +0x08 | double | **HEM factor** (1.0-5.0): input in HEM mode, written back by CalcHemFeedSpeed | edit 10160 (MCReal page +0x35ef8, value +0x36af8), trackbar 10165 | l.559-562 |
| +0x10 | double | **chip thickness** (feed per tooth) | HEM mode: edit 10210 (MCReal +0x36cf0, value +0x378f0). RCTF mode: the page's FPT 3747 (+0x2dbc8 value +0x2e7c8) | l.563-582 |
| +0x18 | double | **SFM / CS** | HEM mode: edit 10211 (MCInt +0x37ae8, value +0x386e0, stored as double). RCTF mode: SFM 3743 (+0x2caf8 value +0x2d6f8) | l.567-581, DDX l.3273-3277 |
| +0x20 | double | **feed** (output) | CalcHemFeedSpeed out 2 | l.611-617 |
| +0x28 | double | **spindle rpm** (output, rounded where it is used) | CalcHemFeedSpeed out 3 | |
| +0x30 | double | **HEM stepover %** (5 / 7 / 10): the "k" selector and, on 2D HST, the stepover | HST page combo 3242 (data) | mcmill l.229468-229475 |

`OverrideFeedsAndSpeeds()` = `([3] && [2]) || ([0] && [1])`. Source: mccore 0x1806c85b0,
decomp/hem/mccore_calc.c.

### Location per op type

From ToolPageHEM::InitHemVars / ShowHideHemCtrls / OnSetActive_Page. The stepover % that GetHemCtrls passes as
`param_2` comes from SetHemCtrls l.2016-2046 / MapToOp l.1405-1449.

| opcode | op | op offset | record (0x2938-byte record) | stepover % passed (record) |
|---|---|---|---|---|
| 3 | Pocket | +0x1418 | 0x1480 | 0x1248 (Pocket Roughing "Stepover percentage" 25329) |
| 0x66 | Facing | +0x1260 | 0x12c8 | 0x1240 (Face "Max. stepover %" 1730) |
| 0x69 | Slot Mill | +0x1280 | 0x12e8 | 0x1268 |
| 0x12 | Circle Mill | +0x12d8 | 0x1340 | 0x1268 |
| 0x86 | 2D HST | +0x1698 | 0x1700 | 0x1580 (Stepover %, 12971) |
| 0x84 | 3D HST | +0x1688 | 0x16f0 | (op +0x1258 or +0x11c8 when +0x1654) / D x 100; record 0x12c0 / 0x1230 / D in MapToOpEnt |

- **Newer records.** In 10560-byte (0x2940) OP records, the whole block sits **8 bytes later**. The corpus records of
  that length show the flag bytes at +8 and the factor at +0x10: 10 sample ops. This is observed data; which field grew is
  **NOT DECODED**.
- **3D surface code.** mcmsurf uses `prm_hem` at cur_op +0x13a0 (ms_tp_type 5) and +0x1638 (ms_tp_type 10)
  (decomp/mcmsurf_all.c FUN_180136670 l.204385-204391). How that relates to +0x1688 for 0x84 is **NOT DECODED** (out
  of scope).

### Defaults

1. **When the page opens.** `ToolPageHEM::InitHemVars` 0x18087fee0 (l.816-938) runs from OnInitDialog. It acts only
   when all of [0..3] and the six doubles are 0. It then sets:
   - [0..3] = 0
   - factor = 2.5
   - chip = 0.004 (inch) or 0.1 (metric, IsMetric())
   - SFM = 600 (inch) or 182 (metric)
   - feed = rpm = 0
   - stepover % +0x30 = 10.0
2. **Defaults ops.** In Mastercam's defaults files (Users/Public/.../shared Mcam2017/mill/Ops):
   - Pocket / Facing / Slot / Circle `prm_hem` blocks are all zero. InitHemVars fills them when the Tool page first
     opens.
   - The 2D HST ops carry filled blocks with [0..3] = 0.
   - Mill_MM: factor 2.5, chip 0.004, SFM 182, stepover 10.
   - Mill_Inch: factor 2.1, chip 0.004, SFM 600, stepover 10, plus one op at factor 2.5.

   Each stored feed and rpm equals CalcHemFeedSpeed of that op's D and flutes. Mill_Inch D 0.5, z 4: feed 500,
   rpm 9375, factor 2.1. That is exactly the feed-limited branch with max feed 500 (check script
   `hemcheck.py`, below).

## 3. Controls

### 3.1 Tool page

Template mccoreres 25524, `ToolPageHEM` (ctor 0x18087e850). Positions are in dialog units from the template.
Controls 10208-10211 are created at run time by `CreateHemCtrls` 0x18087eeb0 (l.263-420; disassembly 0x18087f1de /
0x18087f2df gives ids 0x27e0 / 0x27e1).

| id | template | what | shown / enabled (ShowHideHemCtrls 0x180881690, l.2074-2194) | writes |
|---|---|---|---|---|
| 10156 | 235,107 57x10 "Iscar HEM" check | HEM on | S = E = [0] && HSTok | +0x01 |
| 10159 | 328,108 "HEM Factor:" | label | S = E = H | |
| 10160 | 386,105 40x14 edit | factor; MCReal range 1.0-5.0, last arg 2 (InitHemCtrls l.785-786; "2 = decimals" is an inference, display format "%.2f" DAT_180df8e00) | H | +0x08 |
| 10165 | 235,120 191x12 trackbar | factor x 100: SetRange(100, 500) (Ordinal_13318, inference CSliderCtrl::SetRange), TBM_SETPOS round(f x 100), TBM_SETPAGESIZE 100, TBM_SETLINESIZE 1 (l.796-806). OnHScroll 0x180880ec0: edit 10160 := "%.2f" of pos x 0.01, then MapToOp | H | via 10160 |
| 10210 | created over FPT 3747 (its rect, style and ex-style) | chip thickness; MCReal 0 to 1e38, last arg 4 | H; FPT 3747 shown only when !H | +0x10 |
| 10211 | created over SFM 3743 | SFM; MCInt 0 to 0x7fffffff | H; SFM 3743 shown only when !H | +0x18 |
| 10208 | CStatic (page +0x38850): x / w of Feed 3575, y / h of label 3301 | feed text "%.4f" (DAT_180df8e48) of +0x20 | V; Feed 3575 shown only when !V | |
| 10209 | CStatic (+0x38928): x / w of Spindle 3577, y / h of label 3303 (corrected 2026-12-09: as 10208, not 3577's full rect) | rpm text "%i" (DAT_180df8e44) of round(+0x28) | V; Spindle 3577 shown only when !V | |
| 10207 | 238,132 "* Machine limited" | hidden at creation (l.403-404) | ShowEnableCtrl(10207, L, L) in GetHemCtrls l.693-695, hidden again when !V | |
| 10158 | 243,144 57x10 "RCTF" check | RCT only | shown when !H, enabled when [3] | +0x02 |
| 3303 label | | moved to x / width of label 9009 (CreateHemCtrls l.405-419) | | |

**Conditions:**

- HSTok = (opcode 0x86 && (op +0x11c0 & 0xfd) == 0) || (opcode 0x84 && op +0x1654 == 1). op +0x11c0 is the 2D HST
  style: 0 Dynamic Mill, 2 Dynamic Contour.
- H = [0] && [1] && HSTok.
- V = H || ([3] && [2]).
- L = the machine limited the result (GetHemCtrls l.639-695):
  - rpmL = |rpm - maxRpm| < 1e-5.
  - feedL = |feed - maxFeed| < 1e-5.
  - If either is true: feed asterisk if |feed - maxFeed| <= |rpm - maxRpm|, else rpm asterisk.
- The asterisk is shown only when the override is active, `([3]&&[2]) || ([0]&&[1])`. `PrefixOrTrimAsterisk`
  0x1808812f0 puts "* " (DAT_180df8e40) before label 3301 "Feed rate:" (feed asterisk) or label 3303 "Spindle speed:"
  (rpm asterisk), or trims it.
- Fonts: `SetFontForCtrl(3301 / 10208, IsAsterisk(3301))` and the same for 3303 / 10209; 10207 always. The font
  switches on LOGFONT byte 20 = lfItalic: an asterisked label gets the font at page +0x33110, the others +0x33100. That
  this is italic vs normal is an inference from the lfItalic test.

**Handlers.** OnBnClickedHemOn, OnBnClickedHemUseRctOnly, the kill-focus handlers (factor / chip / SFM; Enter is routed
to them by PreTranslateMessage l.1867-1879), OnChangedFPTEdit / OnChangedSFMEdit, OnToolChanged, OnKillActive_Page and
UpdateLocalOp all call vtable +0x448 = `ToolPageHEM::MapToOp` 0x180880940 (decomp/hem/vt448.txt). MapToOp runs DDX,
then GetHemCtrls(prm, stepover %).

**GetHemCtrls** 0x18087f6a0 (l.482-700) does, in order:

1. Fills [0] and [3], then [1], [2], factor, chip and SFM (above).
2. D = tool diameter op +0x2e8. If it is <= tol: 0.25 (inch) or 6.0 (metric).
3. maxFeed = `CCNCMachine::OpFeedPerMin(metric)` +8. That is machine +0x220 (inch) or +0x260 (metric):
   mcmpparameters_mdcd_sources.c l.2341-2393, the y of a p_2d. With no machine it is FLT_MAX. **Resolved 2026-12-09:** the
   machine's record body starts at this +0xd8 (as viewer/lathe_axis.c la_machine_feed_limits), so it is body +0x148 (inch) /
   +0x188 (metric) - viewer/lathe_axis.c la_machine_feed_max. Checked: `cam_cli PART hem` on the user parts A001, BRACKET4,
   buckle-v11, NAKTO-BRAKE-BRACKET gives 12500 and reproduces all 11 stored blocks, A001's Pocket and BRACKET4's Facing
   limited at 12500.
4. maxRpm = `MaxToolSpindleRPM(op)` (formats/feeds_speeds.md). With no machine it is FLT_MAX.
5. Runs CalcHemFeedSpeed.
6. Writes the factor back to 10160 and to the trackbar, and the feed / rpm into 10208 / 10209.
7. Sets the asterisks, runs UpdateQuickView, then ShowHideHemCtrls.

**OK.** OnOK_Page -> `UpdateHemPrmsOnExit(page not made)` 0x1808819d0 (l.2196-2486), for opcodes 3, 0x12, 0x66, 0x69,
0x84 and 0x86:

1. Recalculates CalcHemFeedSpeed into the op's block with rct = [3]&&[2].
2. When the page was made, clears [0] and [1] unless the op is 0x86 / 0x84 with HSTok and IsHemAvail. For Pocket,
   Facing, Slot and Circle that means **HEM itself can never be on: only RCTF**.
3. Sets [3] = IsRctAvail && ![1].

**IsRctAvail** 0x180880320: the selected list tool (or op +0x544 slot) is a mill tool (GetToolBySlot) and not a
TlToolEndmill whose +0x978 is 3 (full radius). This comes from cui_toolpage.c l.462, batch 12.

### 3.2 2D HST Cut Parameters page

`HST2DCutParametersPageBase` (mcmill): Dynamic Mill 3205; the same base for the page on template 2784.

| id | what | shown / enabled | writes |
|---|---|---|---|
| 3242 (0xcaa) | combo created at stepover-% edit 2078's rect with tip-comp combo 1310's style (CreateHemCtrls 0x180146940, l.229300-229384). Items: mcmillres 325 "5 %" (data 5), 326 "7 %" (data 7), 327 "10 %" (data 10) | S = E = op 0x86 && [0] && [1] (ShowHideHemCtrls 0x1801478d0, l.230045-230073) | +0x30 = data (GetHemCtrls l.229466-229475) |
| 3243 (0xcab) | static at stepover-distance edit 615's rect, 3 px lower | as 3242 | text "%.5f" (mcmill DAT_180334060) of D x [+0x30] x 0.01 (l.229503-229505) |
| 2078 / 615 | Stepover % / distance edits | hidden and disabled while 3242 shows | |

- **Combo handlers.** In the Dynamic Mill page's message map (FUN_180166400 l.251419-251430), 3242 CBN_SELCHANGE ->
  LAB_180167de0, which calls GetHemCtrls(op 0x86 ? op +0x1698 : NULL, op stepover % op +0x1518). CBN_SETFOCUS ->
  LAB_180167e30, which shows picture 0x640d (style 2) or 0xcbf. Source: objdump of mcmill 0x180167de0-0x180167e50.
- **HST2DCutParametersPageBase::GetHemCtrls** 0x180146cc0 (l.229424-229522) uses the same inputs as the Tool page,
  with stepover % = op +0x1518. Its last step, FUN_180147a20 (l.230100), only updates the dialog Quick View: item 3
  feed, item 4 rpm. Those are `prm_hem` feed / rpm when OverrideFeedsAndSpeeds, else op feed +0x310 / rpm +0x328. It
  writes nothing to the op.
- **Callers.** SetHemCtrls 0x180147690 runs from OnInitDialog (FUN_180167e60), MapToDlg (FUN_180167720) and
  OnSetActive (FUN_180168640). GetHemCtrls runs from MapToOp (FUN_180167a40). This page never writes op +0x1518.

## 4. CalcHemFeedSpeed

mccore 0x18087eb40, export `?CalcHemFeedSpeed@@YAXDNHNNNDNNNAEAN00@Z` (decomp/hem/mccore_calc.c).

```
CalcHemFeedSpeed(metric, D, z, so, maxFeed, maxRpm, rct, fz, sfm, hemSo, &factor, &feed, &rpm)
  callers: metric = op +0x538, z = (short) op +0x332 (flutes), so = stepover % (table in section 2),
           rct = [3] && [2], fz = +0x10, sfm = +0x18, hemSo = +0x30, factor = +0x08, feed = +0x20, rpm = +0x28

  if !rct:  k = 0.1452966 if |hemSo - 5| < 1e-5
              = 0.2041176 if |hemSo - 7| < 1e-5
              = 0.3       otherwise                     (factor stays the input)
  else:     ae = D * so * 0.01
            k  = so < 50 ? sqrt((D - ae) * ae) / (D * 0.5) : 1.0
            factor = 1.0
  C   = metric ? 318.057 : 3.82
  r0  = sfm * factor * C / D
  rpm = min(r0, maxRpm)
  z   = max(z, 1)
  feed = fz * rpm * z / k
  if feed > maxFeed:
      feed = maxFeed
      rpm  = min(k * maxFeed / (z * fz), maxRpm)
  else if r0 <= maxRpm:
      return                                            (factor unchanged)
  factor = clamp(ceil(D * rpm / (C * sfm) * 10) * 0.1, 1.0, 5.0)
```

- **Not a hand-derived check.** Running this on stored records reproduces them (script
  `<scratch>`, scratch):
  - All 41 user-part 2D HST ops and the Mill_MM defaults ops: factor / feed / rpm exact, no limit.
  - Mill_Inch op 1: maxFeed = 500.
  - The pocket / facing blocks written by UpdateHemPrmsOnExit (A001, bracket4, buckle-v8: rpm 12500 or feed 12500)
    match a 12500 clamp. That the user's machine limits are 12500 is an inference.
- The origin of the 5 / 7 / 10 % constants is **NOT DECODED**. They are not sqrt((D - ae) ae) / (D / 2) at 5 / 7 %.

## 5. Engine effects

Every engine follows the same pattern:

1. If `OverrideFeedsAndSpeeds(prm)`, save op feed +0x310 and rpm +0x328.
2. Set feed = prm +0x20 and rpm = (int) round(prm +0x28) (half away from zero).
3. Generate.
4. Restore.

So the NCI and post see the HEM feed and rpm; the stored op keeps its own (inference from the swap and restore).

| op | function (decomp/mcmill_all.c) | extra |
|---|---|---|
| Pocket 3 | bnci_pock 0x1801c5fa0 l.314036-314047 (also `init_feedrate` := feed), restore l.314111; wr_pock_toolpath 0x1801c7fe0 l.316565 | |
| Facing 0x66 | bnci_face 0x180097230 l.101566-101576, restore l.102199 | |
| Slot 0x69 | bnci_slotmill 0x180216f80 l.366671-366684, restore l.366718-366724 | also `TpPartOpList::UpdateListAndDB` after the swap and after the restore |
| Circle 0x12 | bnci_circmill 0x18003f980 l.45293-45304, restore l.45600 | |
| 2D HST 0x86 | FUN_1800349c0 l.37494 / 37838 (NCI writer); FUN_1801b58f0 l.303942 / 304245 (Dynamic Contour driver); FUN_18029cb90 l.455777 / 455899 (work item); FUN_1802a5760 l.461458 (executor, on the op re-read by DatabaseRetrieve); FUN_1802abad0 l.466441-466858 (kernel output -> toolpath, the feed); CHST2DProcess::OutputMotionToBnci (decomp/mcmill_hst2d.c l.4308) | stepover, below |

**Stepover (2D HST only).** LoadDynPockParm FUN_1801af380 (decomp/mcmill_hst2d_dyn.c l.1612-1624): engagement uses
D x (op +0x1698 && op +0x1699 ? op +0x16c8 : op +0x1518) % (record 0x1730 vs 0x1580). It tests only [0] and [1], not
RCTF. Nothing else in the HST path reads prm_hem: grep of decomp/ for `+ 0x16c8` / `0x1698` (2026-12-09).

No other engine change was found: depths, links and the stepover of Pocket / Facing / Slot / Circle are untouched.

## 6. Availability (the ISCAR rule)

**IsHemAvail** 0x180880130 (l.964-1080):

1. The op must pass HSTok.
2. The tool is the list's selected row's slot, or op +0x544 (local +0x2634).
3. GetToolBySlot must give a tool whose byte +0x86a != 0. **Resolved 2026-12-09:** +0x86a = `TlToolMill::GetIsVariablePitch`
   (decomp/part_tools/getters.c l.1990-2000) = the .tooldb column TlToolMill.IsVariablePitch, part archive TlToolMill item 27.
   All 39 tools of the X9 `ISCAR HEM -MM.tooldb` have it set.
4. `TlAssemblyItem::HasManufacturer` (tlcore 0x18000f880: shared_ptr at +0xf0 non-null) must be true.
5. `GetManufacturerCPtr()->GetID() == TlManufacturer::s_Iscar`.

**s_Iscar.** Exported by tlcore.dll (ordinal 1550, RVA 0x2aecf8, .bss). Its static initialiser at 0x180020a90 builds a
TlID from 16 bytes at 0x1801e5ba0 (ctor 0x1800fd060: vtable + movups of the GUID). Those bytes are
`76 DB 21 32 41 79 DF 11 97 C7 74 90 DF D7 20 85`. That equals TlManufacturer.ID of the "ISCAR" row ("ISCAR Tool Data")
in every 2017 .tooldb (InsertBaseData, formats/toollib_net.md 2.5). The next 16 bytes (0x1801e5bb8) are `82FA6C09...`,
the "Mastercam" row.

**How Mastercam gives a tool that manufacturer:**

- **From a library.** `TlAssemblyItem.TlManufacturerID` -> SetManufacturer (formats/toollib_net.md l.260).
  - No 2017 mill library on disk has an ISCAR item: all 26 under shared Mcam2017/mill/Tools have 0.
  - Mastercam X9 ships `ISCAR HEM -MM.tooldb` (39 tools) and `ISCAR HEM -IN.TOOLDB` (34), in Program
    Files/mcamX9/common/SharedDefaults/mill/Tools and Users/Public/Documents/shared mcamx9/mill/Tools. Every item has
    the ISCAR TlManufacturerID. The names are ISCAR catalog codes, e.g. "CHATTERFREE_EC-E4L 08-18/26C08CF63 90".
  - Schema version: X9 `_Header` is 19, 2017 is 20.
- **By hand.** The Tool Wizard (Define Tool) properties page has a "Manufacturer name:" row
  (PropertiesPageViewXaml.resx `GeneralMfgNameTextBlock_Text`). It is a CatalogDataManagerView bound to
  `ManufacturerManager` = ItemManufacturerDataManagerViewModel, which sets `TlAssemblyItemViewModel.TlManufacturerID`:
  - toolmanager.toolwizard PropertyPageViewModel.cs l.32;
  - toolmanager.database ItemManufacturerDataManagerViewModel.cs l.16-21;
  - toolpropertiesview.baml.

  The view's own controls (combo and add / edit) are **NOT DECODED**.
- **Part tools in the .mcam.** **Resolved 2026-12-09** (formats/part_tools.md): TlAssemblyItem v7 holds four GUIDs, the
  4th (the V2 tail) is the manufacturer; v9 / v12 hold a bool and then WriteObject(TlManufacturer v1), whose TlObject level
  carries the ID. viewer/part_tools.c reads both. Our part writer does not write tools into the TlMgr archive, so a tool
  added here keeps its manufacturer only for the session (an existing limitation of the writer, not of this port).

**In our app (2026-12-09).**

- Tool (mcam_load.h) has `mfr[16] / has_mfr / var_pitch`. viewer/toollib.c reads TlAssemblyItem.TlManufacturerID and
  TlToolMill.IsVariablePitch and writes them back; viewer/part_tools.c reads them from part archives.
- The X9 schema-19 ISCAR HEM libraries load (scenes hem_dyn_tool / hem_pocket_rctf use a copy of `ISCAR HEM -MM.tooldb`).
- Tool Wizard "Manufacturer name:" row: **decoded and ported 2026-12-09** (cui_toolwiz.c id 138, toollib.c
  toollib_catalog_manufacturers). toolpropertiesview.baml General grid row 4 (between Description row 2 and Manufacturer's tool
  code row 6): TextBlock GeneralMfgNameTextBlock_Text + CatalogDataManagerView (DataContext ManufacturerManager).
  catalogdatamanagerview.baml (tools/baml_dump.py): ComboBox SelectionBox (DisplayMemberPath Name, SelectedValuePath ID,
  ItemsSource Items, SelectedValue = SelectedItem two-way), item template with Edit / Remove buttons, Add button (Button_3).
  ItemManufacturerDataManagerViewModel: SelectedItem = TlAssemblyItemViewModel.TlManufacturerID. Items =
  CatalogDataManager.GetManufacturers (CatalogDataManager.cs l.29-34, l.241-273): the active library's rows, the session's
  local rows, then DatabaseCatalog.tooldb rows not in UserCatalog.tooldb by ID and UserCatalog.tooldb rows not equal in
  (ID, Name) to a catalog row (shared common/ToolData, DatabaseConnectionManager l.70-74), ordered by Name with the
  culture comparer (ported as Windows NLS word sort for ASCII: documented OS behaviour, not a Mastercam decode).
  Not ported: the Add / Edit / Remove buttons (CatalogDataEditor), the active-library and local lists (which library is
  "active" for a wizard opened from a part is NOT DECODED).
- Our project file (.mcamui TOOL line, ours) keeps `mfr=` / `var_pitch=1` (only when set), so a saved and reopened project
  keeps an ISCAR tool (scene hem_reopen).
- **The .mcam part writer does not add new tools to the TlMgr archive** (formats/part_tools.md 10.2: new tools take the
  TL_ID route and Mastercam's load builds their assembly with SetupNewAssembly, without a manufacturer). Writing a library
  tool's assembly into the archive needs its objects built as Mastercam's library -> part copy builds them; the store layouts
  are decoded, but these members are not: TlCoolant's 21 i32 (part_tools.c L_TlCoolant), the TlToolMill v10 16 discarded
  bytes / the +0x8f0 block, the model-data blob and GUID lists, TlLocator / collections (2018). **NOT DECODED -> not
  ported**: an ISCAR tool exported to .mcam loses its manufacturer there. 2026-12-10: TlCoolant's 21 i32, TlAssemblyItem(), the model
  blob and the v10 16 bytes are decoded (part_tools.md 3.8 / 10.4); the port of the library -> part assembly is not done (question LT-1).

So a user could get an ISCAR tool by:

- (a) loading one of the X9 ISCAR HEM libraries, once we read TlManufacturerID and check that the schema-19 files load;
- (b) the Tool Wizard's Manufacturer name row, once ported;

plus the part round-trip, which is NOT DECODED.

## 7. Ported (branch iscar-hem, 2026-12-09)

| item | where |
|---|---|
| tool manufacturer / IsVariablePitch | mcam_load.h Tool; toollib.c (read + write); part_tools.c (v7 GUID, v9 / v12 TlManufacturer object, TlToolMill item 27) |
| prm_hem model, InitHemVars, OverrideFeedsAndSpeeds, CalcHemFeedSpeed, IsHemAvail tool test, IsRctAvail | feedspeed.c hem_* |
| the op's block (record + dialog patches at the 0x2938 record's offset) | cam_fileop.c params_from_record / cam_hem_get |
| engine swap (feed, rpm; 2D HST stepover prm +0x30 with [0] && [1]) | cam2d.c cam_generate; cam2d_dyn.c hst_record (refusal lifted); nci_write.c w_init; nc_post.c (the tool change's S) |
| record 0x1580 kept when the 2D HST stepover comes from prm +0x30 | mcam_saveops.c |
| Tool page 10156 / 10158 / 10159 / 10160 / 10165 / 10207-10211, asterisks, MapToOp on every handler, SetHemCtrls on page activation, UpdateHemPrmsOnExit at OK | core_ui/cui_toolpage.c; Qt trackbar (TPK_TRACK) in viewer-qt/src/opdlg.cpp |
| HST Cut Parameters combo 3242 / static 3243 (3205 / 2784), 2078 / 615 hidden | core_ui/cui_opdlg.c |
| machine max feed | lathe_axis.c la_machine_feed_max |
| `cam_cli PART hem` (stored block vs CalcHemFeedSpeed) | cam_cli.c |
| Tool Wizard "Manufacturer name:" (id 138) | cui_toolwiz.c, toollib.c toollib_catalog_manufacturers, viewer-qt/src/toolwiz.cpp |
| scenes | op_scenes hem_reopen (project save / reopen keeps the ISCAR tool; the wizard row shows ISCAR, choosing another manufacturer hides Iscar HEM), hem_defaults_made, hem_dyn_tool (HEM on, factor / chip / SFM / trackbar, combo 7 %, regenerate, reopen, post: F12500 / S7973), hem_pocket_rctf (RCTF on a Pocket: feed 1067.18 / rpm 3813 posted, reopen keeps it) |

Not ported: the HST page's Quick View feed / rpm update (FUN_180147a20); the label font switch; 3D HST (0x84); the .mcam
TlMgr archive entry of a new tool (section 6).

**Save parameters to defaults** (decoded 2026-12-09): OnWriteToDefaultsPb -> ToolpathDlg::OnUpdateLocalOp 0x180894da0
(decomp/b12/tpdlg_all.c l.4694-4722) calls every page's vtable +0x3b8 (slot 119, decomp/b12/vt_tpdlg.txt l.392 =
ToolPageHEM::UpdateLocalOp 0x180881dc0, decomp/mccore_toolpage.c l.2490-2505): only a made page (+0x1570) runs
ToolPageBase::UpdateLocalOp and MapToOp (GetHemCtrls with the page's values); a page never shown leaves prm_hem as it is.
Ported in cui_toolpage.c hem_exit (tp_hem_local_update, set by cui_ops.c pp_dialog_op); UpdateHemPrmsOnExit runs only on OK.
Scenes: hem_defaults_made; dfl_pocket_dynamic is back to its base output. Inference: InitHemVars runs before the first GetHemCtrls (every corpus block filled at a
first opening has InitHemVars' values). The max rpm uses the machine's first combination (the op's combination id is not
kept in the dialog), as fs_max_rpm.

## 8. NOT DECODED

- The origin of the k constants 0.1452966 / 0.2041176 / 0.3.
- The machine-definition UI of the max feed (record body +0x148 / +0x188; its .mmd text name).
- The Tool Wizard's active library for the manufacturer list. (The .mcam TlMgr objects of a library tool: decoded and ported for 2017 parts by LT-1, part_tools.md 13; X9 / 2018 parts NOT DECODED.)
- The 8-byte shift of prm_hem in 0x2940-byte OP records (which field grew).
- The 3D surface prm_hem (0x84 +0x1688 vs mcmsurf +0x13a0 / +0x1638) and op +0x1654.
- The Tool page font objects +0x33100 / +0x33110: italic is an inference.
- The message map ids of the Tool page handlers. The names map to the controls; 10160 / 10210 / 10211 are confirmed
  by PreTranslateMessage.
- mcmill CToolProp (old page, mcmill_ctoolprop.c l.8403) is not used (formats/mcamui_dialogs.md).

## 9. Port plan

1. **Tool manufacturer.**
   - Add `unsigned char mfr[16]; int has_mfr;` to Tool.
   - Read `TlAssemblyItem.TlManufacturerID` in toollib.c load_tooldb and write it back.
   - Verify that the X9 ISCAR HEM schema-19 libraries load. If not, report that and do not guess a conversion.
   - Add `tool_is_iscar()` = memcmp with the s_Iscar GUID.
   - Part round-trip: blocked on the CArchive layout. Until then, only an ISCAR tool picked in this session counts.
2. **prm_hem model.**
   - A struct at record 0x1480 / 0x12c8 / 0x12e8 / 0x1340 / 0x1700, by record length (0x2940: +8).
   - InitHemVars defaults, OverrideFeedsAndSpeeds, and CalcHemFeedSpeed exactly as in section 4. Unit test against
     the 41 user HST ops and the defaults ops.
3. **Tool page** (cui_toolpage.c, both UIs):
   - Controls 10156 / 10159 / 10160 / 10165 / 10210 / 10211 / 10208 / 10209 / 10207 / 10158 with the show / enable
     table of section 3.1.
   - MapToOp recalculation on every edit, the asterisks and italic labels.
   - UpdateHemPrmsOnExit at OK, as record patches.
   - Machine max feed: blocked on the CCNCMachine +0x220 / +0x260 source. Use FLT_MAX until then and say so.
   - Max rpm: fs_max_rpm exists.
4. **HST Cut Parameters page.** Combo 3242 (325-327 / data 5, 7, 10) and static 3243 "%.5f", replacing 2078 / 615
   when H. A selection change runs the GetHemCtrls recalculation. Quick View feed / rpm.
5. **Engines.**
   - Swap feed / rpm for the five op families in section 5 (with Slot's DB update).
   - Lift the cam2d_dyn.c refusal.
   - Pocket also sets init_feedrate.
6. **Tool Wizard.** "Manufacturer name:" row: blocked on the CatalogDataManagerView decode.
7. **Oracle.** None in the corpus. A Mastercam run with an ISCAR tool on a Dynamic Mill op would be needed to
   compare the NCI.
