# 2D High Speed "Preview chains" - the three region lists

Decode-only note (2026-12-09). Sources: `decomp/mcmill_hst2d.c` (mcmill.dll CHST2DProcess), `decomp/mcmill_all.c`,
`decomp/mcce_all.c` (mcce.dll), `decomp/hst2d_regions/packagechains.asm` (disassembly of PackageChains), new raw dump
`decomp/chn_prvw/mccore_tpbase.c` (mccore FUN_180917ad0 / FUN_180917bf0, Ghidra headless, log `decomp/chn_prvw/ghidra2.log`).
Builds on formats/hst2d_regions_decode.md (field table §0, PackageChains §1.3) and formats/mcce_engines.md §3 B.3.
"NOT DECODED" = not read from code or data. "D" = tool diameter this+0x60.

## 0. Entry: how preview reaches PackageChains

- `run_hst2d_chn_prvw` (decomp/chn_prvw/run_hst2d_chn_prvw.c) builds an MC2DHSTToolPath with `FUN_180917ad0`
  (mccore_tpbase.c l.3-15: TPToolPathBase ctor, vtable MC2DHSTToolPath, +0x20 dword = 0, CHST2DProcess at +0x28), sets
  +0x20 = 1, +0x21 = From outside (param_5), +0x22 = extension (param_6), runs `FUN_180917bf0`, then `GetPocks`.
- **`FUN_180917bf0` (mccore_tpbase.c l.20-47) is the copy site that was NOT DECODED before**: this[0] = base+0x20 (preview),
  this[1] = base+0x21, *(u16)(this+2) = base+0x22 (l.27-29); then SetOperationID -> SetupTpFiles -> PrepareChains ->
  PackageChains, each must succeed; ReportErrorWarning always (l.30-45).
- `GetPocks` (mcmill_hst2d.c l.3035-3046): out1 = copy(+0x360), out2 = copy(+0x368), out3 = copy(+0x370).

## 1. CHST2DProcess::CalcPockUnion (mcmill_hst2d.c l.628-658, @18029b460)

```
CalcPockUnion(L, &out, flags, d):
  T = MCCECalcOffset(1, d, L, flags, 0.0, 1e-6, 1e-6)          // l.648 (pock_bound overload)
  r = MCCECalcPockUnion(T, &U, flags)                          // l.649
  if r == 0: out = MCCECalcOffset(1, -d, U, flags, 0.0, 1e-6, 1e-6)   // l.650-651
  else:      out = copy(L)                                      // l.653 (never taken: MCCECalcPockUnion always returns 0, mcce_all.c l.5741)
  free T, U
```
With d > 0 (0.01 D) it is a morphological closing (grow, union, shrink back: pieces closer than 2d merge); with d < 0
(-0.01 D) an opening (shrink, union, grow: necks / slivers thinner than 2|d| go). (Reading of the data flow; follows from
the code.) Every call site in the preview path passes flags 0x141.

## 2. Flag bits of the wrappers

| wrapper | bits tested | 0x141 means | port |
|---|---|---|---|
| MCCECalcPockUnion (mcce_all.c l.5679-5741) | 0x40: FUN_1801126b0 before / FUN_1801125a0 after (l.5701-5703, 5710-5712); 0x400: FUN_1800da1c0 (l.5704-5707) | only 0x40 (bits 0x1 / 0x100 are not tested) | core `sl_bool_dll(MCCE_RB_UNION, 1e-6)` (viewer/mcce_dyn.c l.1118); reorders not ported |
| MCCECalcPockAMinusB (l.6137-6205) | 0x40 only (both inputs reordered l.6178-6181, output l.6184-6186) around FUN_180153b30(1e-6) | only 0x40 | `sl_bool_dll(MCCE_RB_MINUS, 1e-6)`; reorders not ported |
| MCCECalcPockIntersect(flags, A, B, out) (l.9396-9488, the 4-argument overload used here) | 0x40 only (l.9444-9452) around FUN_18015b530(1e-6) | 0x40 | NOT PORTED as such (see below) |
| MCCECalcOffset pock_bound overload (l.6692-6760) | 0x40: reorders (l.6727-6733); all bits passed to the CVe core | | `sl_offset_dllf(x, d, z, 0, flags, out)` (mcce_dyn.c l.1177) = mcce_offset.inc |
| MCCECalcOffset CVe core (l.7804-7960) | flags & 0xfff8ffff (l.7915) -> FUN_1800da1c0 (l.117939-118048: bits 1, 2, 4, 8, 0x10, 0x20, 0x20000) and the tail FUN_1800d8d90 (bit 0x100) | bit 1 = clean-up (FUN_18012c2b0 short-entity removal tol 1e-4 + FUN_18012c740 gap close 1e-10); bit 0x100 = skip FUN_1800d62d0 / FUN_1800d7100 tail; 0x40 is not tested in the core | both handled in mcce_offset.inc (bit 1 l.240-249, bit 0x100 l.354) |

- FUN_1801126b0 / FUN_1801125a0 (mcce_all.c l.147923-148040): reorder every nest group islands-first / outer-first
  (+0x54 bit 0), already decoded in hst2d_regions_decode.md §2.
- FUN_18015b530 (l.187083-187429): for each nest group of A (a group = leading islands then the first outer, loop
  l.187402-187411) and each group of B: FUN_18015be30(1e-6, groupA ++ groupB) appended to out (l.187396). That is why the
  0x40 islands-first order is passed. FUN_18015be30 = mcce_engines.md §6.5.6. Port: only the pairwise FUN_18015b2e0
  (`MCCE_RB_ISECT`); `mcce_contain_regions` (mcce_dyn.c l.8631-8690) uses it for one-shape groups only.
- The pock_bound MCCECalcOffset overload also runs FUN_1800d9960 (copies bound +0x18 z and first-entity +0x68 from the
  source, formats/mcce_ctour_offset.md l.15) and FUN_1800d9830(out, 1) (l.6745-6746). Not in `sl_offset_dllf`.

## 3. TranslateInput (mcce_all.c l.1538-1700, @18000171c)

```
TranslateInput(parm, A = param_2, B = param_3, &M, &AIR, f):
  Der = defaults (FUN_180068ff0, l.1612); derive(Der, parm) (FUN_180069560, l.1628); Der.flags |= 0x2000000 (l.1629)
  SA = CopyPockBndsToShAr(A); SB = CopyPockBndsToShAr(B)         // l.1630-1631
  if f & 0x40: FUN_1801126b0(SA), FUN_1801126b0(SB)                // l.1632-1635
  FUN_180012000(SA, chn); FUN_180012000(SB, chn)                   // l.1636-1637
  FUN_180090290(Der, SA, SB, -> SM, -> SAIR)                        // l.1638-1641
  if f & 0x40: FUN_1801125a0(SM), FUN_1801125a0(SAIR)              // l.1642-1645
  M = CopyShArToPockBnds(SM); AIR = CopyShArToPockBnds(SAIR)       // l.1646-1651
```
- **FUN_180012000** (l.15444-15530): for every shape, every entity of type 'P' (point) is moved to the pock_chn list
  `chn` (thunk_FUN_180013d00) and erased from the shape; a shape left with no entity is erased from the list. Lines and
  arcs are untouched. (chn is discarded by TranslateInput.)
- PackageChains passes **A = local_2cc0** (containment-or-region minus avoidance) and **B = local_2cd0** (region material
  minus air) (call l.5209-5211; asm 0x1802b0d01-0x1802b0d25: RDX = [RBP+0x28] = local_2cc0, R8 = [RBP+0x18] = local_2cd0).
- FUN_180090290 (l.79775-79863): A' = copy(SA), FUN_18008f970(Der, A') (UpdMinMaxShAr; with 0x200000 the open-shape split;
  unless IsEaShSepCtour FUN_18008fb30: if every shape is an island the largest |area| one becomes outer), FUN_18012c200(A',
  1e-10, 1e-10); B' = copy(SB), FUN_18012c200(B'); B' non-empty -> **FUN_180091100** (l.80274-80393):
  ```
  M   = FUN_180090fa0(A')                    // union(outers) - union(islands)
  (Bx, Bi) = FUN_1800900c0(B')               // Bx = shapes FUN_180162010 finds meeting another B' shape
  E   = FUN_180090fa0(Bx) ++ Bi; DetNestLvlShAr(E)
  AIR = FUN_180153b30(1e-6, M, MCCECalcOffset(1, Der+0x60, E, 0x127))     // Der+0x60 = first pass offset (P->first_off)
  ```
  B' empty -> flags decide (0x200000 / 0x10 / 0x40; mcce_engines.md §3 B.3).
- **Flag 0x2000000 changes nothing inside TranslateInput.** The only flag tests in FUN_180090290 and its preprocessing
  callees are 0x200000 / 0x10 / 0x40 (l.79510, l.79824-79827); FUN_180091100 tests no flag and passes explicit offset flags
  (0x127); FUN_180069560 runs before the bit is set (l.1628-1629). The bit's consumers (FUN_18002b840 l.28160, FUN_18002ae40,
  FUN_18006ef10 l.62904, mcce_engines.md l.419) are all in the engine run FUN_1800125a0, which TranslateInput never calls.
- Port comparison, `prep_material` (viewer/mcce_dyn.c l.1677-1692): same data flow, so nothing is missing for 0x2000000.
  Differences: it uses our model booleans / offset (`sl_minus_m`, `sl_union_evenodd_m`, `sl_offset_m`) instead of the DLL
  ports (`sl_bool_dll`, `sl_offset_dllf(…, 0x127)`), only `prep_inside` switches to the DLL ports (MCCE_DLLRG bit 8); the
  Bx/Bi split uses `isect1` as a stand-in for FUN_180162010 (marked inferred there); `dyn_pock_run` (l.8780-8794) does not
  apply FUN_18008f970 / FUN_18012c200 (no reference in mcce_dyn.c). FUN_180012000's point removal is not done there either.

## 4. FUN_1802a94f0 in the From-outside branch

- Call (l.5184; asm 0x1802b0bce-0x1802b0bd8): `FUN_1802a94f0(&restmat /*local_2c88*/, 0, &local_2d00)` - Ghidra dropped
  the third argument (R8 = RBP-0x18 = local_2d00, the 0x3a24 copy target at 0x1802b0be7).
- Body (mcmill_hst2d.c l.15503-15513): if restmat+0x59 == 0 and `FUN_1802a6280(restmat, 0)` fails -> return 0 (local_2d00
  stays NULL); else `FUN_1801aeb90(&local_2d00)` = `FUN_1801aec30(&out, TEMP/"tmptc2D.tmp")` (mcmill_all.c l.299247-299270)
  reads the rest-material file back into pock_bounds.
- FUN_1802a6280 (mcmill_all.c l.461866ff) copies level record `param_2` of the multi-level file named by restmat+0x60 into
  tmptc2D.tmp.
- restmat+0x59 = 1 when FUN_18029f320's first FUN_1802caa70 found material and there is one depth level (l.15297-15300),
  or +0x58 = 0x102 (l.15337); FUN_1802b77a0 likewise (its l.94 / l.165 relative). **In preview there is always one depth
  level**: PackageChains passes 0 instead of this[0x59] to FUN_1802ca970 (l.5073-5077, depthcuts+0x11 = 0), and
  FUN_1802ca5f0 / FUN_1802ca490 (mcmill_hst2d.c l.15560ff, mcmill_all.c l.486414-486445) give n = 1 when +0x11 == 0.
- So **local_2d00 is not a copy of the region whenever the restmat was filled**: it is the rest material of the region =
  the containment piece minus each air bound (FUN_1802caa70, hst2d_regions_decode.md §1.4) or FUN_1802b77a0's material
  (user rest mode), written as polylines (arcs chorded) and read back. This branch requires this[1] and +0x358, i.e. path A,
  which always produces a piece and therefore runs FUN_18029f320 through the internal rest switch (l.5100-5149).
  It falls back to copy(region) (l.5191 -> 5179) only when FUN_1802a6280 fails (restmat+0x59 == 0 and the file named at
  restmat+0x60 does not open; that name is set to DAT_180309308 by FUN_180297600, mcmill_hst2d.c l.15217-15238) or the read
  returns nothing.
- From outside **without** containment (l.5185-5190): this+0x358 := MCCECalcOffset(1, 2 D, region, 0x101, 0.0, 1e-6, 1e-6)
  (asm 0x1802b0b98-0x1802b0bc3), bVar7 = 1 so it is freed after the region (l.5218-5220); local_2d00 stays NULL ->
  copy(region).

## 5. Preview-mode differences (all `*this` / this[0] tests)

| site | non-preview | preview |
|---|---|---|
| SetOperationID l.9182-9184 / SetParams l.9267-9272, 9294 | this[1] = rec 0x1567; +0x55 = rec 0x1567 (style < 2) | both = base+0x21 (dialog From outside) |
| SetupTpFiles l.9371-9373 | FUN_1802aae30 opens the tp files | returns 1, nothing opened |
| PrepareChains l.6183-6191 | any open air bound -> this[1] = 1 | same (also overrides the dialog value) |
| PrepareOpenMachPockBounds l.6379-6384 | ext = rec 0x17c9 | ext = *(u16)(this+2) |
| CloseOpenMachPockBounds l.1997-2002 | CloseWithAir(fromOutside = rec 0x1567) | = this[1] |
| CloseOpenMachPockBounds l.2023-2028, l.2063-2068 | ext = rec 0x17c9 (stock shape, Tangent if 1) | ext = *(u16)(this+2) |
| PackageChains Path B l.4852-4854 | wall stock +0x150 as set | **+0x150 := 0** (only in Path B; Path A has no stock offset anyway, §1.3 of the regions note; +0x16d piece offset l.5106 still reads +0x150) |
| PackageChains l.5072-5077 | depth cuts on per this[0x59] | 0: one level |
| PackageChains l.5159-5228 | PackageMachiningRegion | the preview branch (§6) |
| PackageChains l.5364-5378 | - | final unions into +0x360 / +0x368 / +0x370 |

- Containment: path A / path B selection (l.4723-4741) has no preview test: path A when style < 2 && this[1] && containment
  (unless the rest/0x16e exception), else path B.
- Air list in preview: **local_2ce8 = the whole +0x350 list**, taken at l.5084-5094 (z := first depth when !this[0x56]) and
  put back at l.5326-5339 every region. So it is the same list.
- Regions visited: the same loop as non-preview (FUN_1802a7cf0 = highest z first, l.4996ff); the preview branch is reached
  only when cVar9 is true: depth setup succeeded, and in the internal / user rest path the rest material existed (noMat ->
  region skipped, hst2d_regions_decode.md §1.3). Avoidance local_2d20 = +0x330 (l.5078-5082) only if depth setup succeeded.
  Entry lists +0x338/+0x340/+0x348 are taken and put back unchanged (l.5157-5162, l.5251-5299).
- this[1]: From outside for the whole run (path A, PrepareOpenMachPockBounds' synthetic air line, the preview branch's
  local_2d00 / local_2cf0 choice). *(u16)(this+2): extension None/Tangent/Shortest for open machining chains.
- LoadDynPockParm in the preview branch reads the op record (GetOperation(this+8), l.5193-5194), not the dialog values;
  its flags only matter if B is empty (§3).

## 6. Algorithm in port terms

Per region R (z = R.z) that reaches the preview branch:
```
MAT  = this[1] == 0                 ? copy(R)
     : containment (+0x358) present ? rest material of R (FUN_1802caa70 / FUN_1802b77a0 output, read back from tmptc2D.tmp;
                                       = hst_air_level / mcce_air_material + the polyline round trip of cam2d_dyn.c)  [§4]
     :                                copy(R); CONT := MCCECalcOffset(1, 2D, R, 0x101)  (temporary +0x358)
LIM  = no +0x358 ? copy(MAT)
     : this[1] == 0 ? MCCECalcPockIntersect(0x40, MAT, +0x358)      (FUN_18015b530)
     : copy(+0x358)                                                 (path A: the user containment list; else CONT)
AIRc = CalcPockUnion(airList, +0.01 D, 0x141)
AVc  = CalcPockUnion(avoidList, +0.01 D, 0x141)
Bm   = MCCECalcPockAMinusB(MAT, AIRc, 0x141)        // material minus air
Am   = MCCECalcPockAMinusB(LIM, AVc, 0x141)         // allowed area minus avoidance
(Mr, AIRr) = TranslateInput(parm(op), Am, Bm, 0x40)   // = reorder + point removal + FUN_180091100 (§3)
K2  += MCCECalcPockIntersect(0x40, Bm, Mr)          // local_2cd8
K0  += Mr                                           // local_2cb0
K1  += CalcPockUnion(AIRr, -0.01 D, 0x141)          // local_2ce0
```
After the loop (l.5364-5378):
```
+0x370 (kind 2) = MCCECalcPockUnion(K2, 0x40)
+0x360 (kind 0) = MCCECalcPockUnion(K0, 0x40)
T   = CalcPockUnion(K2, -0.01 D, 0x141)
U   = MCCECalcPockUnion(K1, 0x40)
+0x368 (kind 1) = CalcPockUnion(MCCECalcPockAMinusB(U, T, 0x141), -0.01 D, 0x141)
```
Primitives: CalcPockUnion = sl_offset_dllf(+d, 0x141) -> sl_bool_dll UNION -> sl_offset_dllf(-d, 0x141), each with the
0x40 reorders; AMinusB = sl_bool_dll MINUS; Union = sl_bool_dll UNION; constants 2.0 / 0.01 / -0.01 from
[0x18030a818] / [0x18030db78] / [0x180351a08] (asm l.420-424 of packagechains.asm; values as Ghidra prints them l.5187,
5205, 5369).

## 7. Not ported yet (needed by this path)

- CalcPockUnion wrapper (trivial composition of ported pieces).
- FUN_1801126b0 / FUN_1801125a0 reorders (0x40 on every call here).
- MCCECalcPockIntersect 4-argument = FUN_18015b530 + FUN_18015be30 group iterator (only FUN_18015b2e0 ported).
- MCCECalcOffset pock_bound wrapper post-steps FUN_1800d9960 / FUN_1800d9830 (z / links).
- A DLL-port variant of prep_material (FUN_180091100) plus FUN_18008f970, FUN_18012c200, FUN_180012000 before it.
- The From-outside rest material read back for the preview (exists for NC in cam2d_dyn.c, needs exposing).
- The preview driver itself (region loop with the preview branch, per-region temporary +0x358).

## 8. NOT DECODED

- FUN_180162010 (the "meets another shape" test splitting B into Bx / Bi in FUN_1800900c0).
- The string DAT_180309308 (restmat+0x60 initial file name) - so whether FUN_1802a6280 can ever succeed with +0x59 == 0
  in preview is not read.
- Whether open air bounds can still be in +0x350 when PackageChains runs (CloseOpenMachPockBoundWithAir unlinks matched
  ones; their fate after the join was not traced here) and what MCCECalcOffset / CalcPockUnion do with an open (dir 0) shape.
- FUN_18012c200 internals (only its call and tolerances 1e-10 were read).
- FUN_1800d9830's exact effect with param 1 (only "clears links" known from formats/contour_3d_tabcutoff.md l.91).
- How the mcmill button handler draws kinds 0/1/2 (colours) - not read in this pass.

## 9. Drawing (FUN_1802cd780, decomp/mcmill_all.c l.488396; CncGaf::GrMachineRegion, decomp/chn_prvw/grmachineregion.c) - added 2026-12-09

- Draw mask (+0x128, default 7, SetDrawMask(m & 7)): Tessellate draws bit 2 the fill polygon (+0x2d8), bit 4 DrawHatch, bit 1 DrawOutline,
  in that order. Kind 0: SetDrawMask(1) = outline only.
- Outline: prop set 0 = UtColor(Wd[+0xc2fd], alpha 0xff for kind 0, 0 for kinds 1 / 2), line style +0xc2fe, width +0xc300 (5.0); prop set 1
  = the same with width 0 (SetPropSetIdx's use NOT DECODED).
- Fill: SetFillColor(UtColor(Wd[c2f8 | c2f9 kind 1], Wd[c2fa | c2fb], alpha c308 | c309 = 200)).
- Hatch (kind 2): SetHatchSpace(2) (space 2 = the HatchInfo distances scaled by 1 / the pixel size: GenHatchLines, i.e. pixels),
  AddHatch({ 45.0 deg, 0, 2 x +0xc300 }) with UtColor(Wd[+0xc2fc], 0xff) and UtLineWidth(+0xc300).
- Port: core_ui cui_hstprvw.c hpv_upload -> scene.c scene_set_hpv (the hatch from gl_FragCoord: its phase is ours).
