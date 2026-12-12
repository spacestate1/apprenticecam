# 2D High Speed Area Mill (op 134, style 0x1228 = 1): where it is computed and what is decoded

Sources:
- `decomp/mcmill_all.c` (cited **mm l.N**);
- `decomp/mckernel_all.c` (cited **mk l.N**);
- mccore.dll from Ghidra `~/mastercam-re/ghidra_core` / `mccore`, a DumpDecomp of `run_mchutl_coreareamill|MutlConvertRawToEMMWithToolOffset|MutlZrestAddTrochoidalMovesMill`, depth 1 (cited **core FUN_x**);
- mcmill vtables and references from Ghidra `~/mastercam-re/ghidra` / `mc2017` (VtableDump `CHST2D|HST2D`, RefsTo, StringRefs);
- the disassembly of `~/mastercam-re/files/mcmill.dll` (cited **dis ADDR**);
- export and import tables (`objdump -p`) of mccore.dll, mckernel.dll and mchmm.dll.

Offsets follow two conventions:
- "record 0xNNN" is the op record offset, the one `cam_fileop.c` uses: the op struct offset + 0x68 (formats/mcmill_2d_engines.md 0.1);
- names such as `S+x`, `WI+x`, `dat+x`, `T+x`, `P+x` are object offsets defined where they first appear.

## 0. Summary: the pattern is not in mcmill (and not in mcce)

The work item `CHST2DWorkItemStd` only:
- writes the machining region as **layered 2D boundaries**;
- turns them into a **triangle model**;
- asks Mastercam's NCG CAM kernel to rough that model.

The kernel is **McHmm.dll**, the `CNCGDCInterface` class. It gets a "Machining Passes" macro built by mckernel.dll. The pass pattern lives inside McHmm.dll, and so do the stepover logic, cut order, climb, entries, linking, smoothing and finish. McHmm.dll is now imported (section 11): the Area Clearance pass positions and the profile-ramp parameters are decoded there; Core Roughing passes and the linker are not. What is decoded on the Mastercam side (sections 2-8):
- the parameter plumbing from the op record to the macro;
- the plan graph;
- the region / layer / model preprocessing;
- the trochoidal post-step conditions;
- how the depth passes call the engine;
- how the kernel output is read back.

Call chain (each line cited):
```
CHST2DProcess::PackageSomething (mm 1802b1e60)                          per depth / island-top level
  -> CHST2DStandard vtable[1] = FUN_18029d3e0 (VtableDump 180377610 [1])    writes "areaclear2b<n>.tmp" layers
       FUN_1802bc670 per layer (mm l.456063, 456074); FUN_1802b30f0 creates CHST2DWorkItemStd (mm l.456104)
  -> CHST2DWorkItemStd vtable[1] = FUN_1802a5ca0 (VtableDump 1803774f0 [1])
       FUN_1802a7010 (l.461690), FUN_1802ba330 (l.461698), rename the layer file to "areaclear2b..." (l.461748)
       FUN_1802a1670 (l.461767): layers -> polygons -> triangle model "tmpCoreMill<s>.raw" -> hmmCoreAreaMillDat
            -> mccore run_mchutl_coreareamill / _ext (mm l.460117 / 460132)
                 core: MC2DHSTCoreAreaMill (TP2DHSTCoreAreaMill + input files), copies dat (core FUN_180917530),
                 TP2DHSTCoreAreaMill::Compute (mckernel export 0x47) -> output copied to "tmpCoreMill<s>.tmp"
                   mk TP2DHSTCoreAreaMill::Compute (mk l.225623) -> HSTCoreAreaMill FUN_18006ad24 / FUN_18006adf4:
                   FUN_18006bd90 builds the macro "// Mastercam X - Machining Passes Macro" (mk l.83366)
                   FUN_18006ae1c: CNCGDCInterface::Open / RunMacro / ReadTag (mk FUN_1800f14c0, FUN_1800f155c,
                   FUN_1800f0e10) -> "tmpCoreMillmco.tmp"
                   CNCGDCInterface is exported by McHmm.dll (objdump -p mchmm.dll: RunMacro, Open, ReadTag, ...);
                   mckernel delay-loads "McHmm.dll" (strings mckernel.dll)               <-- pattern computed here
            optional trochoidal post-step (section 6)
       FUN_1802abad0 (l.461796): kernel motion records -> toolpath file (section 8)
       FUN_1802a66c0 (l.461801): appends to the op (NOT DECODED)
```

The earlier note "NOT DECODED, separate mcmill-side engine" in formats/mcce_engines.md section 0 is resolved: it is this kernel chain. mckernel does import `MCCECalcOffset` and `MCCECalcDynPock` (objdump -p mckernel.dll), but HSTCoreAreaMill does not use them. It drives McHmm through `CNCGDCInterface` (mk l.82945-83000).

## 1. Op record -> CHST2DProcess -> CHST2DStandard -> work item

`CHST2DProcess::SetOperationID` (mm l.475267) reads the record into `local_2958`, so record offset = 0x2958 − local. Its call to `SetParams` (mm l.475366) maps:

| SetParams arg -> process field | record | used here as |
|---|---|---|
| p1 -> +0x48 | 0x1288 (12553) | **tolerance**; < 1e-12 -> 0.001 inch / 0.025 mm (mm l.475476-475483) |
| p2 -> +0x54 | 0x1228 | style (1 = Area Mill) |
| p8 -> +0x55 | 0x1567 (12984) for style < 2 (mm l.475501-475506: p8 = p47) | |
| p47 -> +1 | 0x1567, or the previous +1 when process byte +0 is set (mm l.475347-475349; where +0 is set: NOT DECODED) | |
| p48 -> +0x16a | 0x17b8 (41142) | trim-boundary option |
| +0x56 | 1 when ((0x868 depth cuts and 0x892) or 0x1740) and style != 2 (mm l.475537-475541) | island-top levels |

The rest of SetParams (p3-p46 -> record 0x868, 0x870, 0x878, 0x880, 0x16d8-0x16fe, 0x1760, 0x1778, heights 0x170-0x1a8, stock 0x2e0 / 0x2e8 / 0x2f0, ...) is listed in the call at mm l.475366. Those fields are used by the depth / offset code (section 7), not by the kernel macro.

`PackageMachiningRegion` (mm l.469713) creates the `CHST2DStandard` object S with `FUN_1802ba330` (mm l.475424):

| S field | value |
|---|---|
| S+8 | op id |
| S+0x60 | style |
| S+0x68 | tol (0x1288) |
| S+0x70 | process +0x56 |
| S+0x71 | process +0x55 (0x1567) |
| S+0x78 / +0x80 | process +0x38 / +0x40 (source **NOT DECODED**) |
| S+0x88 | process +1 (0x1567) |
| S+0x89 | +0x16a (0x17b8) |

The work item `FUN_1802b30f0` (mm l.470508; field stores l.470612-470629) receives these from FUN_18029d3e0 (mm l.456028-456104):

| WI field | value | FUN_1802a1670 parameter |
|---|---|---|
| +0xb0 | number of layers written | param_2 |
| +0xb8 | (in_stack_28 == 0) | param_3 = **horizontal** (mode 5) |
| +0xb9 | (S+0x60 == 1 && S+0x88); with S+0x89: S+0x71 | param_4 |
| +0xba | 1 if S+0x60 == 1 && S+0x89, else 0 | param_5 |
| +0xbb | S+0x71 | param_6 |
| +0x78 | S+0x68 = tol | param_8 |
| +0x80 / +0x88 / +0x90 | **0 / 0 / 0** (l.456098-456100) | param_9 / 10 / 11 |
| +0x98 | in_stack_30 − in_stack_38 (l.456103) | param_12 |
| +0x68 / +0x70 | S+0x78 / +0x80 | param_13 |
| +0xbc | S+0x70 | param_14 |
| +0xa0 | in_stack_38 | param_15 = floor Z of this pass |
| +0xb4 | in_stack_48 | pass index |
| +0xa8 | in_stack_30 | |

FUN_1802a5ca0 passes these to FUN_1802a1670 (mm l.461752-461769).

## 2. Kernel input record hmmCoreAreaMillDat (FUN_1802a1670 mm l.460030-460115)

The op is re-read into `local_3258` (`DatabaseRetrieve`) and copied to `local_5b48` (mm l.459218-459258), so record offset = 0x5bb0 − local. The dat is copied into TP2DHSTCoreAreaMill T by core FUN_180917530.

| dat | from | record / value | T |
|---|---|---|---|
| +0x00 | local_5860 | 0x350 tool diameter | +0x20 |
| +0x08 | local_4620 | 0x1590 (12973) | +0x30 = P[0] |
| +0x10 | local_4618 | 0x1598 (12974) | +0x38 = P[1] |
| +0x18 | local_4608 | 0x15a8 smoothing tolerance | +0x40 |
| +0x20 | uStack_4600 | 0x15b0 smoothing corner tolerance | +0x48 |
| +0x28 | local_4610 | 0x15a0 smoothing max radius | +0x50 |
| +0x30 | param_8 | tol (0x1288) | +0x28 |
| +0x38 | from param_9 / 10 (l.460036-460071) | **0** on this path (both 0) | +0x58 |
| +0x40 | local_45e0 | 0x15d0 helix radius | +0x60 |
| +0x48 | \|param_12\| + local_45d8 | \|in30 − in38\| + 0x15d8 | +0x68 |
| +0x50 / 58 / 60 / 68 | local_45d0 .. uStack_45b8 | 0x15e0 ramp angle / 0x15e8 / 0x15f0 / 0x15f8 | +0x70 .. +0x88 |
| +0x70 / +0x78 | 1.0 / 1.0 (l.460073); mode 0: FUN_1802a9c60 (l.460083) | | +0x90 / +0x98 |
| +0x80 / 81 / 82 | local_45e7 / e6 / e5 | 0x15c9 / **0x15ca entry style** / 0x15cb | +0xa0 / a1 / a2 |
| +0x83 | local_464a | 0x1566 smoothing on | +0xa3 |
| +0x84 (int) | **mode** (l.460074-460093) | see below | +0xa4 |
| +0x88 | param_6 in mode 4, else 0 | | +0xa8 |
| +0x89 | local_45e3 | 0x15cd gap by distance / % | +0xa9 |
| +0x90 / +0x98 | local_45b0 / uStack_45a8 | 0x1600 / 0x1608 | +0xb0 / +0xb8 |
| +0xa0 | local_464c | 0x1564 | +0xc0 |
| +0xa8 | local_5838 | 0x378 | +0xc8 |
| +0xb0 / +0xb8 | local_4570 / uStack_4568 | 0x1640 / 0x1648 | +0xd0 / +0xd8 |
| +0xc0 | local_44f6 | 0x16ba | +0xe0 |
| +0xc8 / +0xd0 | *param_13 | S+0x78 / +0x80 | +0xe8 / +0xf0 |
| +0xd8 / +0xe0 | local_4418 / uStack_4410 | 0x1798 / 0x17a0 | +0xf8 / +0x100 |

**Mode** (dat+0x84) is set as follows:
- param_3 (horizontal) -> **5**;
- else param_5 (record 0x17b8) -> **4**, with dat+0x88 = param_6 (0x1567);
- else param_4 (0x1567) == 0 -> **1**;
- else -> **0**.

For style 1, param_4 and param_6 are both record 0x1567. So:
- **"from outside" (0x1567 = 1) runs Core Roughing**;
- **"stay inside" (0x1567 = 0) runs Area Clearance** (section 3).

In the user's parts, NAKTO op 3 has 0x1567 = 1 (mode 0) and the buckle ops have 0x1567 = 0 (mode 1).

## 3. The NCG macro (mckernel FUN_18006bd90 mk l.83366-83580; parameters FUN_18006b750, FUN_18006af68)

HSTCoreAreaMill H (FUN_18006ad24 mk l.82894) has these fields:
- H+0x40 = system context. Its +8 = IsMetric and +0x10 = system `tol` (core MCSystemContext::MCSystemContext).
- H+0x48 = &T+0x20, which holds D, then T+0x28 = tol.
- H+0x50 = P = &T+0x30.
- **H+0x38 = unit scale**: 25.4 inch, 1.0 metric (mk l.83399-83405).

Every length is written as value × scale with "%19.9f" (FUN_1800edd8c), so the kernel works in mm.

Plans (`FUN_1800ef300(comment, name, type id, inputs, ...)`):
1. Mode 4 only: `ekPlanTcb3` = Boundaries Plan 0x1427 from `tmptc2D.tmp` (FUN_18006c4f8 mk l.83581).
2. `ekPlan0` = Database Loader Plan 0x1421.
3. `ekPlan1` = Detect Top Surfaces Plan 0x1423.
4. `ekPlan2` = Surface Tessellation Plan 0x1424.
5. Modes 0 / 4+core: OffsetDistance = 0.03937 inch / 1.0 metric (mk l.83444-83459).
6. `ekPlan3` = Bounding Box Plan 0x1425.
7. Modes 0 / 4+core: `ekPlan3s` = Silhouette Boundary Plan 0x140b.
8. Tool and pass parameters (FUN_18006b750, table below).
9. **Passes plan** `ekPlan4`:

   | mode | passes plan |
   |---|---|
   | 5 | Horizontal Passes 0x143a |
   | 0 | **Core Roughing Passes 0x1460** |
   | 1 | **Area Clearance Passes 0x1435** |
   | 4 | `ekPlan4a` = Area Clearance 0x1435 (or Core Roughing 0x1460 when dat+0x88), then OverThickness 0, EnableTrimToZRange false, TrimBoundaryThickness 0.005, then `ekPlan4` = Edit Passes to Boundaries 0x1416 |

10. Ramp and link parameters (FUN_18006af68).
11. **Linking plan** `ekPlan5`:

    | mode | linking plan |
    |---|---|
    | 5 | Horizontal Linking 0x144c |
    | 0 | Core Roughing Linking 0x1461 |
    | 1 | Area Clearance Linking 0x141d |
    | 4 | 0x141d or 0x1461 |

FUN_18006b750 (mk l.83223-83364):

| macro parameter | value | line |
|---|---|---|
| ToolCornerRadius | D × 0.05 | 83247 |
| ToolCutterDiameter | D | 83253 |
| ToolThicknessXY | max(0, T+0x58) = 0 on this path | 83258 |
| ToolThicknessZ, PosZLo, PosZHi | 0 | 83263-83283 |
| StepMachTolerance | tol (record 0x1288) | 83268 |
| ToolToolType | 1 | 83284 |
| **MinOffset / MaxOffset** | P[0] = 0x1590 / P[1] = 0x1598, written when P[1] > tol and P[0] ≤ P[1]; P[1] ≤ tol -> Max = 0.45 D; Min = 0.55 Max when replaced | 83286-83310 |
| ProfileSmoothing | 0x1566; on: CornerTolerance 0x15a8, MaxRadius 0x15a0, CornerOffsetTolerance 0x15b0 | 83311-83337 |
| CoreRoughingTrimOffset | D/2 − 10 tol, if > tol (core modes) | 83339-83349 |
| CoreRoughingExpansionX / Y | T+0x90 / +0x98 (core modes) | 83351-83360 |

In the user's parts, 0x1590 = 1.485 and 0x1598 = 2.7 (D 6, 0x1580 = 45 %, 0x1588 = 55 %). So 0x1598 is the maximum stepover and 0x1590 the minimum, contrary to the MP texts of 12973 / 12974.

FUN_18006af68 (mk l.83010-83221):

| macro parameter | value |
|---|---|
| ProfileRampStyle | P+0x71 = **0x15ca** (1 helix / 0 profile ramp) |
| helix: HelixDiameter | 2 × 0x15d0, else 0.3 inch / 6.0 metric |
| ramp: MinProfileRampDiameter | 0x15f0, else 0.3 / 6.0 |
| MaxRampAngle | 0x15e0 in radians -> degrees, else 3° |
| RampHeightOffset | \|in30 − in38\| + 0x15d8 |
| LinkRetractStyle | 2 |
| **LinkClimbMilling** | record **0x1564 == 0** |
| LinkMaxStayOnSurface | 0x15cd = 1: 0x1608 % × D; 0x15cd = 0: 0x1600; else 0.15 inch / 2.5 mm |
| ProfileLinkRadius | 0x1590 / 4, written when 0x1590 > tol and 0x1590 / 4 ≤ 0.5 mm (0.019685 inch) |
| MinProfileDiameter | 0x15f8 |
| EnableMaxCuttingDist / MaxCuttingDist | 0x16ba = 1: 0x1640; 0x16ba = 2: 0x1648 × 0x378 |
| LinkStartX / Y | T+0xe8 / +0xf0, skipped when both are −10000 |
| LinkVerticalLeadIn / OutRadius | 0x1798 / 0x17a0 |

**What the plans do with these (pass shape, stepover choice between MinOffset and MaxOffset, cut order, entry placement, link moves, smoothing): NOT DECODED.** That code is in McHmm.dll.

## 4. Region preprocessing: layer file and triangle model

**Layer file `areaclear2b<s>.tmp`** (FUN_1802bc670 mm l.476882-477045). Each layer is:
1. int32 count = entities + 1 (l.476952);
2. double Z;
3. count records of 0x60 bytes:
   - +0 end x, y;
   - +0x10 arc centre;
   - +0x20 cw flag (sweep < 0, l.476991);
   - +0x21 type 'L' / 'A';
   - +0x48 full circle (\|\|sweep\| − 2π\| < tol, l.476988).

The first record is an 'L' holding the start point.

The source is a pock_bound with:
- +0xc = count;
- +0x10 = entities of 0x88 bytes: +8 type; line start +0x18 / +0x20, end +0x28 / +0x30; arc centre +0x18 / +0x20, r +0x28, start angle +0x30, sweep +0x38;
- +0x18 = Z.

**Layers written per pass** (FUN_18029d3e0 mm l.456047-456074):
1. For each bound in S+0xa0 (count S+0xa8):
   - Z = S+0x68 × 2 + in38 when S+0x70 = 0;
   - Z = in40 + bound Z otherwise;
   - the bound is written when Z > in38 + S+0x68 (l.456057-456063).
2. Then the machining region S+0x90 is written at in38, always last.

The first write uses "wb", the others append. What S+0x90 / S+0xa0 hold is set by CHST2DBase vtable slots 2-6 (PackageSomething mm l.470180-470189). The bound sets come from ComputeOffsetsAtDepth / FUN_1801ac7e0 offsets in PackageSomething. Their exact contents are **NOT DECODED**: the stock to leave (0x2e0) is applied there, not in the macro, because ToolThicknessXY = 0.

**FUN_1802a1670** (mm l.458963-460320) processes the layer file as follows:
1. **Read** each layer (l.459357-459393).
2. **Skip** layers below the floor when param_14 is set (l.459373-459386).
3. **Arcs become chords.** Half-angle h = acos((r − tol) / r), with r = \|start − centre\| and tol = param_8. Then n = ceil(sweep / 2h) when 2h < sweep, else 1 (l.459488-459496).
4. **Sweep and direction** come from FUN_18029caf0 (mm l.455621): normalise both angles to [0, 2π]; ccw: end += 2π if end < start, dir +1; cw: end −= 2π if start < end, dir −1. A full circle is 2π, +1.
5. **Clean the polygon.** Points closer than tol to the previous point are dropped (l.459560-459580), and so is a closing point equal to the first (l.459590-459613).
6. **Bounding boxes** per layer and overall: FUN_1802a9bb0 (mm l.464457), read by FUN_1802a9b70 (mm l.464434).
7. **Last layer in mode 1** (l.459615-459650): an outer frame polygon is built by FUN_1801b28c0 (mm l.301692). Its margin is 50 mm (1.9685 inch) + \|param_11\| (0) + 2 × max(box width, box height) (l.459205, 459637-459641). The frame is written as a surface. **The exact frame shape is NOT DECODED.**
8. **Stock offsets.** With param_9 = param_10 = 0, the stock-offset helpers FUN_1801ae0e0 / FUN_1801afbb0 are never reached on this path (l.459617-459631, 459651-459680).
9. **Write the model.** Each layer polygon goes to "tmpCoreMill<s>.raw" through FUN_1801b4b80 (mm l.303151-303420):
   - "Surface %d" (l.303353);
   - the polygon is made ccw;
   - the top face is cut into triangles by `TessellatePolygon` (l.303314);
   - every edge becomes two wall triangles;
   - x, y are scaled by 25.4 for inch (l.303216).

   **The Z values of these triangles are XMM varargs that Ghidra dropped: NOT DECODED** (needs dis of FUN_1801b4b80).
10. **Out-parameters** (l.459687-459694): param_17 = the last (floor) layer Z; param_16 = the lowest island layer Z above the floor.

## 5. Mode-0 expansion (CoreRoughingExpansionX / Y)

FUN_1802a9c60 (mm l.464506) runs only for mode 0 (l.460083). It sets dat+0x70 / +0x78 to the maximum over layers of FUN_1802a9e80 / FUN_1802a9d80 ratios. DECODED 2026-12-10 (section 11.11 item 1;
ported as `area_mill_core_expansion`).

## 6. Trochoidal post-step (FUN_1802a1670 mm l.460139-460275)

It runs when all of these hold:
- the kernel output exists;
- param_5 (0x17b8) = 0;
- record **0x15ce** ≠ 0.

What it does:
1. `MutlConvertRawToEMMWithToolOffset` (l.460234) gets tool offset (2·min(p9, p10) + D) / 2 = D/2 and an angle field of 90.0 (l.460229-460232).
2. A "RawInfo" file stores the overall box.
3. `MutlZrestAddTrochoidalMovesMill` (l.460260) runs with:
   - initial loop = 0x1618 % × D if 5-100, else 0.3 D;
   - minimum loop = 0x1620 % × D if 1-100, else 0.03 D; the initial loop is raised to the minimum;
   - retry = 0x1628 if 5-95, else 50;
   - 0x1598 × (0x1630 + 100) / 100 when 0x1630 is 0-100;
   - 0x358 × 0x1638 / 100 when 0x1638 is 5-100, else 0.5 × 0x358;
   - 0.01 inch / 0.25 mm;
   - climb = 0x1564 == 0;
   - flag 0x15cf when the style byte is non-zero.

The internals of both Mutl functions are **NOT DECODED** (correction 2026-12-09: both are exported by mcmsurf.dll, not mccore; structure in 11.8 item 7). All 4 user Area Mill ops have 0x15ce = 0, so the step does not run.

## 7. Depth handling (PackageSomething mm l.469868-470508)

The outer loop runs over the CHST2DDepthCuts levels (count `*(short*)(dc+2)`); each depth Z is FUN_1802ca590(dc, i) (l.470048). For each level:
- ComputeOffsetsAtDepth gives the XY offsets (l.470091);
- the bound lists are rebuilt;
- vtable[1] (FUN_18029d3e0) is called (l.470190, **dis 1802b25f6-1802b262d**) with in_stack_28 = 1, so the pass is not horizontal;
- in30 = xmm11, in38 = xmm13, in40 = process +0x88 (record 0x1778), in48 = the pass number.

When process +0x56 is set, island-top levels are also machined (l.470300-470440). There, vtable[1] is called with in_stack_28 = 0, so **mode 5 Horizontal** passes (dis 1802b2e52-1802b2e80), with in38 = xmm8 and in40 = xmm12.

What xmm11 / xmm13 / xmm8 / xmm12 hold (top / floor of each step) is **NOT DECODED**. It needs the register flow of PackageSomething. So RampHeightOffset's \|in30 − in38\| is also NOT DECODED.

## 8. Kernel output -> toolpath (FUN_1802abad0 mm l.466022)

1. **Input.** It reads "tmpCoreMill<s>.tmp" records of 0x88 bytes (l.466373). The motion type is at +0x84: 1, 3, 4 or 6, each with its point at a different offset. It tracks the lowest Z.
2. **Arcs.** They are kept when `TP::Utilities::IsHMMArcMCCompatible` (l.466554) accepts them. `GetHMMArcCreationStyle()` (l.466344) controls this:
   - 1 = no arcs;
   - 2 = arc radius limits from op 0x328 / 0x330;
   - otherwise 0.0001 / 9999.99 (l.466232-466233).
3. **Feed.** The plunge feed 0x380 replaces the passed feed when 0x15c9 = 0 and 0x380 > 0 (l.466339).
4. **Output.** It appends to the toolpath file (l.466370) through FUN_1802bd100. The NCI written by FUN_1802a66c0 is **NOT DECODED**.

## 9. Port (viewer/area_mill.c)

- `area_mill_macro()`: everything in sections 1-3, the NCG plan choice and every macro parameter with its value. `cam_cli PART areaparams ID` prints it. For the user's ops:
  - NAKTO op 3: mode 0 Core Roughing, MinOffset 1.485, MaxOffset 2.7, ProfileRampStyle 0, LinkClimbMilling 1, LinkMaxStayOnSurface 6, ProfileLinkRadius 0.371, CoreRoughingTrimOffset 2.75.
  - buckle-v10 / v11 / v12 op 2: mode 1 Area Clearance, same offsets.
- `area_mill_arc_segments()` and `area_mill_arc_sweep()`: the boundary tessellation in section 4.
- **Generator (2026-10-15):** Area Clearance (0x1567 = 0, mode 1) now uses the McHmm pass rule of section 11
  (`area_mill_passes`, motion in `cam2d_area.c`); Core Roughing (mode 0): passes and trim ported 2026-12-10 as geometry
  (section 11.11), its linker 0x1461 NOT DECODED, so since 2026-10-16
  (improvisation_review.md CAM item 7), is not generated: cam2d_dyn.c `gen_dynamic` returns the error "Area Mill Core
  Roughing (from outside) is NOT DECODED here; not generated" and a stored op stays as Mastercam made it. Oracle in
  section 11.6.

## 10. NOT DECODED (to finish Area Mill)

1. **McHmm.dll** is now in Ghidra (`~/mastercam-re/ghidra_hmm`, section 11). Decoded: the Area Clearance pass
   positions and pass curves, the profile-ramp parameters. Still NOT DECODED: see section 11.7.
2. The Z values of the triangle model (FUN_1801b4b80 varargs), the frame shape (FUN_1801b28c0), and the mode-0 expansion helpers FUN_1802a9e80 / FUN_1802a9d80.
3. The source of process +0x38 / +0x40 (LinkStartX / Y), and where process byte +0 is set.
4. The XMM step heights at the vtable[1] call sites (section 7), and the bound-list builders (CHST2DBase vtable slots 2-6, ComputeOffsetsAtDepth, FUN_1801ac7e0).
5. The kernel output record layout beyond the motion types, and FUN_1802a66c0. The two mccore Mutl trochoid functions.

## 11. McHmm pattern (McHmm.dll, 2026-10-15)

### 11.0 Sources and import

- `~/mastercam-re/files/mchmm.dll` (11 213 824 bytes) imported into the new Ghidra project `~/mastercam-re/ghidra_hmm` /
  `hmm` with auto-analysis: **Analysis succeeded (228 s), Save succeeded**, no OOM (GHIDRA_MAXMEM=4000M, scope
  MemoryMax=5G; log `~/mastercam-re/logs/hmm_import.log`).
- McHmm exports only the 12 `CNCGDCInterface` members (objdump -p). The rest was found through RTTI names + VtableDump,
  wide-string references (`tools/ghidra_scripts/StringRefsW.java`, StringRefs.java changed to UTF-16LE), immediate
  operands (`tools/ghidra_scripts/FindImm.java`; the session's copy was a variant of it) and structure displacements
  (`tools/ghidra_scripts/FindDisp.java`); address / range dumps with `tools/ghidra_scripts/DumpAt.java` /
  `DumpRange.java`.
- Decompile dumps in `decomp/` (cited **hmm-FILE l.N**):
  `hmm_params_reg.c` (FUN_1800ab4b0, the NCG parameter registry: `Ordinal_286(tmp, L"Name")` then `FUN_1800b5690(this, ID, tmp)`;
  `hmm_params.tsv` = the 750 ID -> name pairs extracted from it), `hmm_plans1.c`, `hmm_pass0.c`, `hmm_zprofile.c`
  (FUN_180407c10), `hmm_zplan.c` (0x1803f9000-0x180416000, the Z-profile evaluators), `hmm_vorlib.c` (0x180540000-
  0x180560000, the Voronoi library), `hmm_ac1.c`, `hmm_vor1.c`, `hmm_link.c` (0x180396000-0x1803c8000, linking plans),
  `hmm_linker.c` (0x180190000-0x1801c8000, the general linker), `hmm_lk1.c`, `hmm_ramp1.c`, `hmm_meas.c`; vtables
  `hmm_vt_plans.txt`, `hmm_vt2.txt`, `hmm_vt3.txt`.
- Parameter defaults are expressions set by FUN_18038b890(this, ID, type, flag, default, validation, ...).

### 11.1 Parameter IDs used here (hmm_params_reg.c line)

| ID | name | | ID | name |
|---|---|---|---|---|
| 0x1a92 | MinOffset (1466) | | 0x1aaa | MaxOffset (1499) |
| 0x1c47 | RadExtra (2498) | | 0x1bcc | RadAvoidBottleneck (2462) |
| 0x1bcf | ProfileSmoothing (2471) | | 0x1bd7 | ProfileSmoothingCornerOffsetTolerance (2135) |
| 0x1bd0 | ProfileSmoothingCornerTolerance (2114) | | 0x1bd2 | ProfileSmoothingMaxRadius (2120) |
| 0x1e5e / 0x1e5f | AntiVibration / AntiVibrationStepin (2864 / 2867) | | 0x1bca / 0x1bcb | RadPushUp / RadPushUpLimit |
| 0x1a58 | ProfileRampStyle (2201) | | 0x1a4b | MinProfileRampDiameter (2288) |
| 0x1a4e | MaxRampAngle (2297) | | 0x1a54 | RampHeightOffset (2189) |
| 0x1a76 | ProfileRampScanForward (884) | | 0x1a79 | ProfileRampDropPerStep (890) |
| 0x1abe | ToolShaftRadius (1544) | | 0x1a7c | ProfileLinkRadius (896) |
| 0x1c9e | LinkClimbMilling (2618) | | 0x1b1f | LinkMaxStayOnSurface (1841) |

### 11.2 Plans and evaluators

- `CAreaClearancePassesPlan` (vftable 1807a1010), `CCoreRoughingPassesPlan` (1807a1880), `CAreaClearanceLinkingPlan`
  (1807987b0), `CCoreRoughingLinkingPlan` (180798bb0) (hmm_vt_plans.txt). The plans only hold parameters and their
  defaults; slot [10] checks the inputs (hmm-plans1 l.1-33).
- `EvaAreaClearancePlan` and `EvaCoreRoughingPassesPlan` share the slots of `EvaZProfilePlan`: [2] FUN_18040cf60 (Z levels:
  Stepdown / AdaptiveStepdown, log "non-adaptive Stepdown") and [3] FUN_18040da70 (hmm_vt3.txt, hmm-plans1 l.75-437).
- Evaluate: Area Clearance / waterline FUN_1803fabf0 calls FUN_1803fae40 with pass kind **2 when Eva +0xff0 is set,
  else 0** (hmm-zplan l.880); FUN_180413b40 (OptiRough, NOT Core Roughing - correction 2026-10-23, formats/hst3d_port_plan.md; Core Roughing passes still NOT DECODED) calls it with **kind 1** after FUN_180414620 (hmm-zplan l.16503).
  FUN_1803fae40 -> FUN_1803faee0 ("DoPockets", per pocket slice FUN_18040b6f0 then FUN_180407c10), then FUN_1803ffdb0
  (ordering of the slices, NOT DECODED).
- FUN_180407c10 (hmm_zprofile.c): Voronoi diagram of the slice (FUN_1805475b0 / FUN_18054a440 with the Voronoi*
  tolerances, l.180-258), offset radius moved in by RadPushUp / RadPushUpLimit (FUN_18054a640, l.592-602), regions at that
  radius counted (FUN_18054b480, l.635), and per region FUN_180406b00 (l.654).
- FUN_180406b00 (hmm_pass0.c l.1717-2277): `bVar3 = kind - 2 < 3` (l.1811). Only for kinds 2-4 it reads MinOffset,
  RadExtra (l.1861-1870), and when ProfileSmoothing CornerOffsetTolerance (l.1879) and CornerTolerance (l.1898-1900);
  AntiVibration replaces the first step by AntiVibrationStepin (l.1925-1947). FUN_180555f60 places the passes (l.1948),
  FUN_180557f60 turns each into a curve with ProfileSmoothingMaxRadius (l.2030 / 2048). **For kind 1 (Core Roughing)
  MinOffset = RadExtra = 0, so this step only outputs the boundary loops: the Core Roughing passes come from elsewhere
  (FUN_180414620 / FUN_1804109a0 loops): NOT DECODED.**
- RadExtra default = `MaxOffset - MinOffset` (FUN_180312970, hmm-pass0 l.1338-1344).
- Voronoi tuning defaults (FUN_180310790, hmm-pass0 l.679-1278): RadAvoidBottleneck 0.00022, RadRadialPrecision 0.0002,
  VoronoiPolyEpsilon 2e-5, RadPushUp 0.002, RadPushUpLimit 0.02. McHmm works in mm; the port uses RadAvoidBottleneck
  = 0.00022 mm x unit (unit = part units per mm, 1/25.4 for inch parts; area_mill.c area_mill_passes).

### 11.3 Area Clearance pass positions (DECODED) — `voronoi\xoipositionoffsets.cpp`

The tool region T = machining region shrunk by R + stock. FUN_18054ec00 (hmm-vorlib l.10416) copies the region's Voronoi
graph with every radius shifted by −R, so a **position t** is a distance from T's boundary, and its pass is the offset of
T by t (FUN_180557f60, hmm-vorlib l.16248-16923: the loop is built from FUN_180556de0 offset spans of the boundary sites at
the record radius, trimmed by FUN_180557c80 / FUN_180557d20).

Inputs (FUN_180406b00 -> FUN_180555f60 hmm-vorlib l.15123): S1 = first step (MinOffset, or AntiVibrationStepin), S =
MinOffset, E = RadExtra, τ = CornerOffsetTolerance when ProfileSmoothing else 0, m = min((hi − lo) / 3,
RadAvoidBottleneck) (hmm-vorlib l.14994). The port computes m exactly so per chain (area_mill.c am_chain:
`m = fmin((hi - lo) / 3, RadAvoidBottleneck)`, lo / hi = the grid component's lower threshold and its largest
clearance); the earlier review note "fixed 0.00022 in area_mill.c" is out of date.

1. MinOffset = RadExtra = 0: only the boundary loops (t = 0) are output (hmm-vorlib l.15164-15182).
2. Otherwise each boundary loop is output at t = 0 (FUN_180556530, l.15219), then FUN_180555960 (l.14866-15123) runs along
   the chain of Voronoi edges from the loop (radius lo) to its end node (radius hi: a maximum, or a node where loops merge or
   split):
   - start r = S1 for a boundary loop (l.14934), else the value stored at the start node;
   - r = max(r, lo + m); while r < hi − m (l.15004-15011):
     - for every Voronoi edge of the chain crossing radius r (FUN_180554c70 l.14394, FUN_180554a20 l.14276), take the point
       P at clearance r (FUN_180555130, xoiEdge evaluation), walk along the edges towards higher radius while the next vertex
       is closer to P than E and is not a node of type 2 / 3 (FUN_180555800 l.14828-14866), and bisect the radius where the
       distance to P is exactly E (FUN_180555490, tolerance RadRadialPrecision). A chain that reaches a node first gives no
       limit;
     - g = the smallest of these radii, starting from hi − m (l.15016-15030);
     - **pass at t = max(lo + m, g − τ)** (l.15034-15051);
     - **next r = t + S** (l.15070); from the second pass on E and τ are the regular values (l.15090).
   - At the end r = max(r, end-node radius) is stored at the node (l.15095-15110).
3. Nodes with two incoming chains (loops merging, e.g. an island loop meeting the outer one; node +0x60 ≠ 0) wait for both
   and continue with the smaller stored radius; split nodes continue both outgoing chains from the stored radius
   (l.15250-15260, l.14951-14960).
4. In words: each next pass sits where the medial axis, followed for RadExtra from the point MinOffset beyond the previous
   pass, has climbed to; the step is MinOffset + the clearance gained over that walk. Where the axis rises 1:1 (round
   islands, open sides) the step is MaxOffset; along a corner bisector of angle α it is MinOffset + RadExtra·sin(α/2).

Check on buckle-v10 op 2 (Area Clearance, D 6, stock 1, MinOffset 1.485, RadExtra 1.215; clearance from the chains on a
0.03 mm grid, `tools/tests/area_mat.py` / `tools/tests/area_walk.py`): outer pass clearance 4.000; predicted 5.485 -> 5.99-6.03, **Mastercam 6.0154**;
predicted 7.5004 -> 7.9985, **Mastercam ≈ 8.00**; next 9.485 > max clearance 8.28: no more. Mastercam has exactly these
three loops.

### 11.4 Profile ramp entry (partly DECODED)

- Linker parameters (FUN_18039d850 hmm-link l.5070-5191): +0x11ad = (ProfileRampStyle == 0), +0x11b4 =
  MinProfileRampDiameter, +0x11a4 = RampHeightOffset, +0x11b8 = ProfileRampDropPerStep, +0x11c0 = ProfileRampScanForward.
- Defaults (FUN_180037920, hmm-lk1 l.1-258): ProfileRampScanForward = 1.1 × ToolShaftRadius (l.122),
  ProfileRampDropPerStep = ScanForward × tan(MaxRampAngle) (l.128-134).
- FUN_1801a9740 (hmm-linker l.16624-16979): profile ramp (l.16783) -> FUN_1801af630 picks the fragment (l.16795):
  the target fragment, or when its **MeasureCurveDiameter** < MinProfileRampDiameter (hmm-ramp1 l.501) another candidate
  that reaches it (candidate order: NOT DECODED). MeasureCurveDiameter (FUN_18004cf60 / FUN_18004cb90, hmm-meas l.1-206,
  609-800) = the largest distance between antipodal points = the curve's diameter.
- **n = int((z_start − z_frag) / DropPerStep + 1)**, at least 1 (hmm-linker l.16904); FUN_180174910 (hmm-ramp1 l.1-325)
  places n positions ScanForward apart along the fragment before its start (FUN_18027a130 steps the fragment iterator).
- Check (buckle-v10 op 2): ramp on the second loop (the triangle's diameter ≈ 1.3 < 6); horizontal step 3.3 = 1.1 × 3;
  the drop per step 0.17037 = 4.6 / 27 with n = int(4.6 / (3.3 tan 3°) + 1) = 27, so the ramp starts 4.6 above the level
  (RampHeightOffset = |in30 − in38| + record 0x15d8, 0x15d8 = 0: in30 is NOT DECODED, measured: level + 4.6 = top + 0.1).
- NOT DECODED: how z is spread along the path (the reference has flat stretches at three places per lap), the plunge
  height (0.0379), the end point.

### 11.5 Port (viewer/area_mill.c, viewer/cam2d_area.c)

- `area_mill_passes` (area_mill.c): rule 11.3 on a clearance grid (spacing max(0.01 mm x unit, √(box area / 2e6)), the
  floor is OURS and scaled for inch parts since CAM small items part 1 (b)): exact distance
  to T's boundary per cell (bucket ring search from the bucket's distance to the nearest non-empty bucket, B1 2026-11-19: same result, no empty rings walked), medial-axis cells = cells whose neighbour's nearest boundary point is > 6 cells away, the E walk
  = breadth-first search along axis cells (upwards) to the first cells E away (our approximation of McHmm's exact
  Voronoi; buckle: t = 2.009 / 3.99 against 2.0154 / 4.00). Components are followed with flood fills: a split continues
  every part from r. **Islands: McHmm keeps separate radii per loop until loops merge (rule 3); the port treats a
  component (outer + islands) as one chain — NOT PORTED.** Passes = cl_offset of T by t (standard offset semantics).
- `area_mill_curve_diameter` = MeasureCurveDiameter.
- `gen_area_hmm` (cam2d_area.c), used only for mode 1 (Area Clearance):
  - region = closed chains − avoidance chains; T = region offset by −(R + stock);
  - order **inner passes first** and loops **CCW for climb** (reversed when LinkClimbMilling = 0): MEASURED (buckle NCI),
    McHmm's ordering (FUN_1803ffdb0 / FragOrderer) NOT DECODED;
  - entry: profile ramp on the first pass whose diameter ≥ MinProfileRampDiameter, n and drop per 11.4, from 0.1 above the
    previous level (measured), z linear along the path, ending at the ramp loop's point nearest the first pass start;
  - links between passes (improvisation_review.md CAM item 8, SAFE neutral link, McHmm's EvaGeneralLinkerPlan /
    CLinkMovementConnect NOT DECODED): a straight feed at the level only when `seg_inside` finds the segment inside the
    tool-centre region T grown by 0.002 (sampled every 0.05); otherwise up to the feed plane, across at rapid, and down
    at the plunge feed;
  - depth cuts (dynamic.md "Depth cuts"): the passes are computed once at the first level of `hst_depths`; every
    further level is the same motion shifted down by d (d += rough step for the first nr - 1 copies, += record 0x880
    after them, as FUN_1802b11f0 / FUN_1802bb260); between levels: rapid above the ramp start at the clearance, feed
    plane, then the copy; the final retract goes to the clearance;
  - tolerances: chord tol = max(op tol, 0.002 D) x 0.25 for the offsets; MinOffset / MaxOffset fall back to the
    FUN_18006b750 replacement rule (Max = 0.45 D, Min = 0.55 Max) when the record gives none; ramp angle 3 deg when
    MaxRampAngle is 0; the ramp start 0.1 above the top is a measured constant in part units (buckle is metric);
  - Core Roughing (mode 0) and the other modes: `gen_dynamic` refuses them (NOT DECODED, not generated).
- Dialog edits (batch 9, 2026-10-23): an op with record patches in the HST block gets its am_* re-derived at generation from the
  record with the patches (cam2d_dyn.c `hst_record`, cam_fileop.c `cam_area_macro_params`): 379 cutting method 0x1564, XY stepover
  % / Min / Max (0x1580 / 0x1590 / 0x1598, the page's handlers), corner rounding 0x1566 + offset tolerance 0x15b0, 2826 1007
  0x15f0. formats/opdlg_port_audit.md 13.
- Dispatch: in `cam_generate` (cam2d.c) `case CAM_AREA: ok = op->p.am_ok && op->p.am_mode == 1 ? gen_area_hmm(f, op,
  &b) : gen_dynamic(f, op, &b);`. CamParams `am_*` fields (cam2d.h) are filled by cam_fileop.c `params_from_record`
  from `area_mill_macro` (macro values / scale = part units; system tol 5e-5).

### 11.6 Oracle and regressions (2026-10-15)

`ORACLE_FILEOP=1 tools/oracle.py <the 4 parts> --type area` (p95 of the worse direction, mm):

| op | before | after |
|---|---|---|
| buckle-v10 op 2 | 2.616 | 0.928 |
| buckle-v11 op 2 | 2.669 | 0.914 |
| buckle-v12 op 2 | 2.669 | 0.914 |
| NAKTO op 3 (Core Roughing, unchanged generator) | 8.677 | 8.677 |
| **median / worst** | **2.669 / 8.677** | **0.928 / 8.677** |

Since 2026-10-16 NAKTO op 3 is not regenerated at all (Core Roughing NOT DECODED, improvisation_review.md CAM item 7;
the fileop base holds a FAIL entry for it). The inch Area Clearance ops 3 / 7 of the shared SST Samples Mill.mcam are
oracle references too (CAM item 7: p95 0.389 / 0.245 in). The remaining buckle deviation is the ramp's Z phase (11.4
NOT DECODED part) and the links. Fileop regression
(`regress/new_hmm` vs the refreshed `base`): 186/189 identical, the 3 differences are the buckle Area Clearance ops.
Post regression (16 parts, DATE lines removed): 0/16 differ.

### 11.7 NOT DECODED

1. Core Roughing passes (kind 1: FUN_180414620, FUN_1804109a0, FUN_180411bd0 horizontal levels): the NAKTO rings are about
   2.65-2.7 apart with a 3.25 last gap. **2026-10-25 (formats/hst3d_port_plan.md 9):** EvaCoreRoughingPassesPlan runs the same kind-2
   Area Clearance evaluator (its ctor FUN_1800c7b80 sets Eva +0xff0 = 1); kind 1 is OptiRough's. What differs is the region (open
   towards the outside) and the trim - the HST 3D port keeps its passes inside the constraint boundary grown by FUN_180071120's offset.
   2026-12-09: the 2D macro's Core inputs and FUN_1802ef450's Core branch read further (11.8 item 6); still NOT DECODED.
2. The general linker (EvaGeneralLinkerPlan FUN_1803a0c50, CLinkMovement*, FUN_1803ffdb0 weave / FragOrderer): pass order,
   start points, stay-down links with ProfileLinkRadius, the ramp's Z spreading and seam flats, retracts.
3. Islands (per-loop chains, rule 3) in the port; profile smoothing (FUN_180557f60 with MaxRadius) in the port.
4. AntiVibration, Horizontal Area (kind 4 / FUN_18040fb90), the material-model trims.

### 11.8 hst-area pass (2026-12-09): Transitions page 2826, Core Roughing and Trochoidal Motion - what was read

Citation keys as above; hk = decomp/hmm_linker.c, hl = decomp/hmm_link.c, hp = decomp/hmm_pass0.c, hz = decomp/hmm_zplan.c,
ms = decomp/mcmsurf_all.c; "dis" = objdump of ~/mastercam-re/files/mcmill.dll. New Ghidra dumps (ghidra_hmm / hmm, DecompAt, scratch,
not kept): FUN_18027b0b0, FUN_1803a3bf0, FUN_1802793e0; FindImm 0x1b3f.

**PORTED**
1. **Plunge angle 1006 (record 0x15e0) is shown in degrees.** HSTRoughTransitionPage ctor FUN_180189d50 (mm l.273872) sets page
   +0x414c = 1 = MCReal(+0x33c8) +0xd84, the MCReal angle flag; DDX FUN_18018a060 binds that MCReal to control 0x3ee (1006); MapToDlg
   FUN_18018a6d0 loads +0x3fc8 (= its value +0xc00) from the op's 0x15e0. DDX_ProcessEditReal (mccore 0x1804dbd20,
   decomp/planesel/core_misc.c l.160-206): with +0xd84 set the value is shown x 57.29577951308233 and stored x 0.01745329251994329.
   The engine already takes it: MaxRampAngle = deg(0x15e0), 3 when 0 (section 3). Port: cui_opdlg.c pf_rad (2826 / 1006) and the
   AREA live list.
2. **Plunge rate / Feed rate radios 25168 / 25161 (record 0x15c9).** FUN_1802abad0 (mm l.466022-467160) gets the op feed in XMM2
   (op struct +0x310 = record 0x378, call l.461796) and keeps it (local_5700, l.466225); l.466339-466342: record 0x15c9 == 0 and
   0x380 > 0 -> XMM2 := 0x380 (the plunge rate). Every record type it writes (1, 3, 4, 6) takes the op feed (or the override feed
   0x16b8, OverrideFeedsAndSpeeds) except a record whose McHmm move type (+0x80) is 1, which takes the current XMM2 (type 1
   l.466448-466451, type 3 l.466530-466534, types 4 / 6 likewise). So "Feed rate" = no record at the plunge rate; "Plunge rate" =
   the move-type-1 records at 0x380. Which McHmm moves have type 1 is NOT DECODED (hst_linker.md 9.1): the port keeps its entry ramp
   and SAFE-link plunges as those (inference, unchanged). Port: cam2d_area.c gen_area_hmm; scene rt_area_trans.

**DECODED, not ported (the controls stay greyed)**
3. **RampHeightOffset's |in30 - in38|** (section 3 / 7): PackageSomething's vtable[1] call (dis 1802b25f6-1802b262d) passes
   [rsp+0x28] = xmm11 (in30) and [rsp+0x30] = xmm13 (in38). xmm13 = FUN_1802ca590(depth cuts, level) (dis 1802b21b8-1802b21bd), the
   level's Z; xmm11 = mccore's `top_of_stock` (IAT 0x180302ce8, dis 1802b201e-1802b2025) before the first level and the previous
   level's Z after each (dis 1802b2f17 `movaps xmm11, xmm13`). So RampHeightOffset = (previous level or top of stock) - level +
   record 0x15d8 (Z clearance 1005). buckle-v10 op 2: top 0 (0x2e8), level -4.5 (depth -5.5 + stock 1.0) -> 4.5; the measured ramp
   start level + 4.6 is then RampHeightOffset + 0.1. Where McHmm's profile ramp takes its start Z from (FUN_1801a9740 hk l.16795
   uses param_4 +0x30, set by its caller) is NOT DECODED; FUN_1801af3d0 (hk l.20858-20863) has the form RampHeightOffset + linker
   +0x1240 + the frag's z for a toolpath with no parent, which would make the 0.1 = +0x1240 - not followed for this plan (inference).
   So the ramp keeps its measured start and 1005 stays greyed.
4. **Entry helix (0x15ca = 1, HelixDiameter = 2 x 0x15d0).** FUN_1801a9740 (hk l.16624-16979): when the linker's +0x11ad
   (ProfileRampStyle == 0, hl l.5112) is clear it first tries FUN_1801ac1c0 (hk l.18635): radius r = HelixDiameter (+0x11c8, param
   0x1a49, hl l.5099-5104) x 0.5, side = +0x1061 (LinkReverseDirection, hst_linker.md 3); FUN_1801ac350 (hk l.18721-18842): the
   centre = the fragment's start point (+0x88, or +0xb0 when frag +0x79) + r x its unit start tangent turned +90 deg (-90 when the side
   byte is 0); unless (+0x1248 && +0x1058 == 3) the centre is accepted when FUN_1802887a0 (MeasureInterior2D, ported as
   cam3d_finish.c l.2620) with limit r + 1.0 against the linker's region set (+0x3b8 indexed by FUN_1801795d0 of the frag's region)
   is >= r - 0.012, else the mirrored centre is tried, else no helix (-> the profile ramp). The helix: FUN_1801af010 (hk l.20647) ->
   FUN_18011a350 (decomp/hst3d_weave_drop.c l.6537-6700, ported for Waterline in cam3d_finish.c) from the start Z local_4d8 to the
   frag Z, around that centre, pitch = DropPerHelixRevolution (+0x11b0, param 0x1a69, hl l.5115-5120); then FUN_180194140 /
   FUN_1801a56d0 (move tag 0x13d6). NOT DECODED: DropPerHelixRevolution's default expression (the 2D macro does not write it), which
   branch the 2D plan takes (+0x1058 / +0x1248), the region set's content in 2D, and the start Z (item 3). Not ported: an op
   with 0x15ca != 0 is refused NOT DECODED (user decision HST-AREA-a, cam2d_dyn.c hst_input_refused).
5. **Skip pockets smaller than 1008 (0x15f8 = MinProfileDiameter, param 0x1a91).** FUN_180193bf0 (hk l.2346-2530, called per
   fragment from FUN_1803a03e0 hl l.6971): a fragment whose toolpath type (frag +0x98 -> +0x68) - 0x13cd is bit 0 / 44 / 45 / 48 of
   0x1300000000001 (types 0x13cd, 0x13f9, 0x13fa, 0x13fd) is dropped (FUN_1803a3bf0: added to the plan's 0x1c80 boundary collection
   instead of being linked) when FUN_18027b0b0(frag) <= MinProfileDiameter; type 0x13fb is dropped when MeasureCurveDiameter
   (FUN_1802793e0) <= it. The Z-profile pass builder FUN_180406b00 (hp l.2060-2066) gives pass kind 0 -> 0x13fb, kinds 3 / 4 ->
   0x13fa, other kinds (2 = Area Clearance) -> 0x13f9 (that this is the type FUN_180193bf0 reads: inference from the numbers).
   FUN_18027b0b0 returns the CTessToolpathAreaClear's +0x128 (CTessToolpathHorizontalArea's for 0x13fa); its writer is NOT
   DECODED. Not ported: an op with 0x15f8 != 0 is refused NOT DECODED (user decision HST-AREA-b; new ops get 2.2 x (D/2 - r)
   from FUN_18018b3b0 on a tool change, so those are refused too).
   **2026-12-09 follow-up (the +0x128 producer; Ghidra ghidra_hmm DecompAt / RefsTo, objdump of mchmm.dll, scratch):**
   - CTessToolpathAreaClear (vftable 0x1807aa4d0, 0x130 bytes, factory FUN_18007de90 for type 0x13f9; Core Roughing 0x13fd
     FUN_18007df10, ZImported 0x13cd FUN_18007e500) derives from CTessToolpathHorizontalArea; +0x128 is a HorizontalArea field,
     zeroed by the ctor FUN_1804a9680 (param_1[0x25] = 0) and copied by the clone FUN_1804aa520 (l.218 of its dump).
   - Its only writer found: FUN_18011b050 (decomp/hst3d_weave_drop.c l.6965, the pass-entity writer of a CTessToolpath builder),
     for types 0x13f9 / 0x13fa / 0x13fd: +0x128 = FUN_18004cf60 (MeasureCurveDiameter) of the builder's loop at index
     builder +0xf0. +0xf0 (-1 from the builder ctor FUN_180118870) is set by the add-loop FUN_1801192a0 to the loop's index when
     the loop's role is 0x1e. FUN_180406b00 (dis 18040731c-1804073f1) gives role 0x1e to a boundary-loop spec (no child list)
     whose value in the Voronoi copy's +0x48 array equals its +0x60, 0x1f to the other boundary loops, 0x20 to the offset
     passes; FUN_1805540e0 (hmm_vorlib l.13836, called at the end of FUN_18054ec00) fills +0x48 per boundary loop with a
     three-sweep farthest-point distance over its sites (p0 -> farthest p1 -> farthest p2 -> farthest p3, value |p2 p3|) and
     +0x60 with the largest. So for an entity written by FUN_18011b050, +0x128 = the diameter of the region's largest boundary loop.
   - But FUN_18011b050's callers that hold a builder pass type 0x13d4 (dis 18031c4a8, 18033578f, FUN_18040dc80 hz l.13445) or the
     linker's own; the Area Clearance passes reach their entities through FUN_1803ffdb0 -> FUN_18026fb30 -> FUN_18026fec0
     (type = the record's +0x170 = 0x13f9), which writes the grids (FUN_1804a9d80) and +0x110 (FUN_180270470) but not +0x128.
     Read that way +0x128 stays 0, and FUN_180193bf0 (hk l.2442-2490: with ExcludeFirstLevel 0x1a8e off or fewer than 2 frags,
     a 0x13f9 frag is linked only when MinProfileDiameter < FUN_18027b0b0) would drop every Area Clearance pass even at
     MinProfileDiameter 0 - which Mastercam does not do. A writer is missing from this reading: NOT DECODED, HST-AREA-b stays
     (an oracle run of mchmm.dll's Area Clearance + linker plans under tools/peloader would settle it).

**Still refused (NOT DECODED)**
6. **From outside / Core Roughing (mode 0).** Read further: the 2D macro (mk l.83440-83480) gives the Core plan ConstraintBoundaries =
   the Silhouette Boundary Plan 0x140b over the triangle model (ekPlan3s, after OffsetDistance 1 mm) and Surfaces (ekPlan2); no
   trim boundaries. The evaluator's slice FUN_1803fb4f0 (hz l.1098-1143) calls FUN_1802ef450 only when EnableTrimToBoundaries (0x1b3f) is
   set; its registration default is not in the dumps (FindImm 0x1b3f: readers FUN_1803fb4f0, FUN_18040dc80, FUN_180401e90, ...,
   registry FUN_1800ab4b0). FUN_1802ef450's Core branch (hp l.3557-3640): the trim set = input 0x1d65 (CoreRoughingTrimBoundaries) or,
   without it, a null key; EvaToolBoxBoundaries of the 0x1b41 plan's 0x1b44 input; FUN_1802efdd0 offsets it by
   CoreRoughingTrimOffset (0x1d64). The pass region (the weave slice of the silhouette-constrained model, FUN_18040b6f0 / FUN_1803fb4f0
   -> FUN_1802f0250) and the trim are NOT DECODED; the linker (Core Roughing Linking 0x1461) is not ported either. Stays refused.
   (2026-12-10: region box, expansion and trim decoded and ported, section 11.11; the linker still NOT DECODED.)
7. **Trochoidal Motion (record 0x15ce).** `MutlZrestAddTrochoidalMovesMill` is exported by **mcmsurf.dll** (ordinal 84, RVA
   0x21b440), not mccore: a tail call to FUN_1802ce470 (ms l.463420-463698, "ZRest.cpp"): FUN_1802d1bc0 reads the EMM / raw input,
   then per record FUN_1802cf7f0 / FUN_1802d3660, with FUN_1802cfe10 (ms l.464344-464860) adding the loops: ZrestIsToolBuried
   against a pbmap3 burial map built by FUN_1802d1060, loop radius shrunk by the retry % down to the minimum (dVar2 = (param_16 /
   100) x dVar2 while >= param_15), FUN_1802cefc0 / FUN_1802d29d0 / FUN_1802d24f0 write the loop moves. 47 functions, about 4000
   decompiled lines, plus MutlConvertRawToEMMWithToolOffset (ms 0x218350) and mccore's ZrestIsToolBuried / pbmap3: NOT DECODED.
   Stays refused (cam2d_dyn.c hst_input_refused).

### 11.9 The DLL oracle for 2D Area Mill (2026-12-09, tools/hmm_area_oracle.py)

`tools/hmm_area_oracle.py PREFIX MODEL [--params AREAPARAMS] [P:NAME=V] [L:NAME=V] [--passes]` runs mchmm.dll's own plans under
tools/peloader (`--hmm`, formats/hst_linker.md 16) with mckernel's 2D plan chain for mode 1 (FUN_18006bd90 mk l.83420-83570: Database
Loader 0x1421, Detect Top Surfaces 0x1423, Surface Tessellation 0x1424, Bounding Box 0x1425, Area Clearance Passes 0x1435 on
"ConstraintBoundaries", "Surfaces", Area Clearance Linking 0x141d on "MachiningPasses"). `--params` takes `cam_cli PART areaparams ID`
(area_mill_macro = FUN_18006b750 before the passes plan, FUN_18006af68 from ProfileRampStyle on before the linking plan). The MODEL is
ours (a plate with rectangular pockets / islands as an STL): mckernel's own model writer FUN_1801b4b80 has Z values NOT DECODED (4);
with the macro's PosZLo = PosZHi = 0 the DLL cuts the level at Z 0, so the test models put the pocket floor at Z 0 (a model with
the floor at -5 gave only the plate top). `tools/hmm_area_sum.py PREFIX.hmm` summarises a run. Cost: about 1 s, < 300 MB.

**Skip pockets smaller than (0x15f8 -> MinProfileDiameter) - PORTED.** Runs (scratch; model: plate 200 x 120, pockets 60 x 60,
14 x 14, 9 x 9, floor Z 0, top 5; buckle-v10 op 2's areaparams, D 6, so tool regions 54 x 54, 8 x 8, 3 x 3), the linked toolpath's
moves per pocket against L:MinProfileDiameter:
- 0 and 4.2: all three pockets cut; 4.25 .. 11.30: the 3 x 3 region gone; 11.35: also the 8 x 8 region gone.
- So a region's passes are kept or dropped together, and the value compared is the diameter of the region's boundary loop at t = 0
  (3 x 3: 4.243, 8 x 8: 11.314; FUN_180193bf0 links when MinProfileDiameter < value). With the plan defaults (ProfileSmoothing on,
  no areaparams) the t = 0 loop has corner arcs (r 0.1449) and the thresholds moved to 4.10-4.15 / 11.0-11.2 / 76.0-76.3 = the
  curve diameters with those arcs (4.122 / 11.195 / 76.25): the measure is the curve's own diameter.
- This agrees with the static reading of FUN_18011b050 (+0x128 = FUN_18004cf60 of the role-0x1e loop = the largest boundary loop,
  FUN_1805540e0) - the writer of +0x128 for the Area Clearance entities is still not located (11.8 item 5), the DLL settles the value.
Port: cam2d_area.c gen_area_hmm drops the passes of each outer loop of the tool region T0 whose area_mill_curve_diameter is <=
0x15f8 (a pass belongs to the smallest outer loop holding its first point or within tol of it); every pass dropped -> the existing
"no Area Clearance passes" error (ours: what Mastercam shows for an empty kernel output is NOT DECODED). HST-AREA-b lifted; control
1008 live. Scenes rt_area_skip (1008 = 95.8 < 95.854 = the 88 x 38 tool region's diagonal (D 10, stock 1): cut as before) and rt_area_skip_all (95.9: no passes).

**Entry start Z (Z clearance 1005 -> RampHeightOffset) - PORTED.** Oracle (pocket 60 x 60, floor Z 0, buckle-v10 op 2's areaparams,
L:RampHeightOffset): the ramp (and the helix) start at level + RampHeightOffset + 0.1 (4.6005 for 4.5; 0.1005 for 0). The 0.1 is the
linker's +0x1240 = max(Stepdown 0x1ada, MachStepover 0x1ad9) (decomp/hmm_link.c l.4892-4899; oracle: L:Stepdown=0.3 -> + 0.3, 0.02 ->
+ 0.02); the 2D macro writes neither, so the plan default 0.1 mm. With RampHeightOffset = |in30 - in38| + 0x15d8 (11.8 item 3, in30 =
top_of_stock at the first level) the port starts the entry at level + |top - level| + 0x15d8 + 0.1 mm (cam2d_area.c; buckle-v10 op 2:
4.6 above the level as measured before). `cam_cli areaparams` still prints RampHeightOffset with |in30 - in38| = 0 (it has no levels):
give L:RampHeightOffset to the oracle.

**Entry helix (0x15ca = 1) - PORTED.** Oracle runs (scratch, 2026-12-09; pocket models m3 / m4 / m5, ProfileRampStyle 1):
- the helix enters the first pass in cutting order (the innermost) at its start point S and ends there at the level (not the profile
  ramp's fragment); its arcs are move type 1 (plunge feed: 8);
- centre = S + r x the pass's start tangent turned towards its inside: climb (ccw pass) -> +90 deg, arcs ccw (normal +z);
  conventional (cw pass) -> -90 deg, arcs cw - as FUN_1801ac350 (11.8 item 4) with +0x1061;
- clearance: the centre is kept when its distance to the tool region's boundary >= r - 0.012 (pocket 54 x 54, S 28.214 from the
  wall: r 14.11 helix, 14.12 none; limit 14.113); otherwise the ramp (D 30 / 50 / 60 in that pocket, and D 18+ in a 34-wide one). A
  case where only the mirrored centre fits was not produced by the models: its direction is NOT DECODED, refused;
- revolutions N = max(1, ceil(drop / (2 pi r tan MaxRampAngle))): (r, angle, drop) = (5, 3, 4.6) -> 3, (5, 5, 4.6) -> 2, (3, 3, 4.6) -> 5,
  (5, 3, 2.1) -> 2, (5, 3, 0.1) -> 1, (30, 3, 50.1) -> 6, (50, 3, 50.1) -> 4, (90, 3, 50.1) -> 2, (90, 10 / 20, 50.1) -> 1;
  DropPerHelixRevolution (not written by the macro) did not bind up to 50.1 mm per revolution (L:DropPerHelixRevolution=1 -> 5
  revolutions for (5, 3, 4.6): it is a cap); a helix that could need more is refused (its default NOT DECODED);
- the helix is written as 3N + 1 equal arcs (4, 7, 10, 16, 19 arcs for N = 1, 2, 3, 5, 6), Z linear in the angle.
Constants tied to the code (2026-12-09):
- r - 0.012: FUN_1801ac350 hk l.18792 (first centre) and l.18798 (mirrored centre): `FUN_1802887a0(C, r + 1.0) < r - 0.012` ->
  rejected. Code-tied.
- N: FUN_18011a350 decomp/hst3d_weave_drop.c l.6595 `N = (int)((z_start - z_end) / param_9 - sweep / 2pi + 1.0)`, with sweep = 0
  (the helix starts and ends at S), clamped to >= 0 (l.6596-6599). This is floor + 1: it equals the oracle's ceil except when
  drop / pitch is an exact integer (then one more revolution); the port follows the code. Code-tied.
- pitch param_9: traced to the caller FUN_1801a9740 hk l.16948-16949, `FUN_1801af010(..., (double)*(float *)(linker + 0x11b0))`;
  +0x11b0's only writer is hl l.5113-5120 = parameter 0x1a69 DropPerHelixRevolution (FUN_180139b70, else the default through
  FUN_180139cd0 / FUN_180139dc0). The macro does not write 0x1a69, so the value is that default; its value 2 pi r tan MaxRampAngle is
  oracle-measured, FUN_180139cd0 / FUN_180139dc0's default expression for 0x1a69 not traced.
- 3N + 1 arcs: FUN_18011a350 l.6619 `pieces = (int)(sweep_total / (2pi / 3) + 1.0)` with sweep_total = 2 pi N; each piece goes
  to FUN_1801195f0 (l.6636, last l.6643) with Z interpolated linearly (l.6626-6629). Code-tied.
Port: cam2d_area.c gen_area_hmm (arcs tagged for the post, copied per depth level); HST-AREA-a lifted; 25173 / 25164 / 1004 / 1005
live, 1004 iff the helix radio (FUN_18018a150 l.274003). Scene rt_area_helix (radius 5, Z clearance 2: start 4.1, 7 arcs, G3).

### 11.10 From outside / Core Roughing (mode 0) under the DLL oracle (2026-12-09) - still refused (superseded by 11.11)
Chain (mckernel FUN_18006bd90, mk l.83443-83565, mode P+0x74 == 0): "OffsetDistance" = 1.0 (metric, `+0x40+8 != 0`) or
0x3fa42850a142850a = 0.03937 (inch) written before the Bounding Box plan 0x1425; Silhouette Boundary 0x140b (5131) on
("ConstraintBoundaries", "Surfaces") = (ekPlan3, ekPlan2); Core Roughing Passes 0x1460 (5216) on (ekPlan3s, ekPlan2) with the
FUN_18006b750 parameters; Core Roughing Linking 0x1461 (5217) on ekPlan4 with the FUN_18006af68 parameters.
`tools/hmm_area_oracle.py PREFIX MODEL --core [--inch]` runs it (the CoreRoughingTrimOffset / ExpansionX / Y of a real mode-0 op are
not written: cam_cli areaparams has no mode-0 part, so these runs use the plans' defaults for them).
Oracle runs (scratch, buckle-v10 op 2 areaparams, D 6, stepover 1.485 .. 2.7):
- c1 (pocket 180 x 100 at Z 0 in a plate at Z 5, island 40 x 20 to Z 5): 33 passes, like Area Clearance: the pocket wall bounds them
  (outer pass at 87 x 47 = wall - r);
- c2 (open floor 120 x 80 at Z 0 = the whole model, island 40 x 20 to Z 5): 29 passes; Area Clearance on the same model gives 21 with
  an outer pass at the floor's edge - r + 0.003 (59.997). Core Roughing's passes are island offsets 23.005, 25.705, ... (r + 0.005,
  then MaxOffset 2.7) growing outwards and clipped at x = +-60.000 / y = +-40.000 (within 0.003; the tool CENTRE on the model box edge),
  ending in single-point passes at the box edge (pass 26-28); the link output is 944 moves (Area Clearance: 336).
Reading (inference, labelled): the region is not the floor minus r but the stock box (the silhouette, OffsetDistance-expanded) with
the passes trimmed to the model box (FUN_1802ef450 / FUN_1802efdd0's trim); which box expression (model box, + OffsetDistance,
+ r) the evaluator's region uses is NOT DECODED - the run only shows the clip line. The Core Roughing linker 0x1461 is a separate
plan (not ported). Kept refused (cam2d_dyn.c gen_dynamic): porting needs (1) the region-setting box decoded, (2) the 0x1461 linker
decoded; the oracle runs (c1 / c2) only check that port (fitting to them would be curve-fitting, not decoding).



### 11.11 Core Roughing (mode 0): region box, expansion, trim - DECODED and ported as geometry (2026-12-10, branch area-core)
1. **Expansion (mcmill, the 2D macro).** FUN_1802a9c60 (mm l.464506, called l.460083 for mode 0 only): the layer boxes (islands
   first, the machining region's floor last, index count-1); for every other box, each of its 4 margins m inside the floor box
   (FUN_1802a9d80 mm l.464584-464626) with m >= tol_exref gives `(int)((m + D) / rec0x1590 + 1.0) * rec0x1598` (cvttsd2si: out of
   range -> INT_MIN); e = the largest; FUN_1802a9e80 (l.464629-464637) X = e / floor width, Y = e / floor height; result = the max
   over boxes, starting at 1.0. The plan validates DDV_MinDistance(%1, 1.0) (oracle: ERR 5216 100 for 0.5). Port:
   `area_mill_core_expansion` (viewer/area_mill.c).
2. **Region box (McHmm).** FUN_1802e9fb0 (hp l.2667; box code hp l.2995-3010), from the EvaMachBoundaryBasePlan ctor FUN_1802e9de0
   (EvaMachLocBasePlan ctor FUN_1802f2340): for plan 0x1460 the ConstraintBoundaries plan's "Boundaries" (0x1b44) = the silhouette,
   its box (+0x58..+0x70) -> [xmin - Ex W, xmax + Ex W] x [ymin - Ey H, ymax + Ey H] = the evaluator toolbox +0x108 / +0x118 that the
   slice FUN_1803fb4f0 uses. Oracle check: Ex 1.5 / Ey 1.25 on c2 gives the box at +-240 / +-140.
3. **Passes.** The Area Clearance evaluator, kind 2 (EvaCoreRoughingPassesPlan ctor FUN_1800c7b80 sets Eva +0xff0) on box - (avoid
   offset by R + stock), with rule 3 of 11.3 (a chain per boundary loop until they merge): `area_mill_passes_loops`. The grid
   realisation is OURS (inference): a cell's loop = its nearest boundary point's loop; the merge radius = the least clearance on the
   zones' border; the walk limited to the group's zone; the walk value = r + E x (the steepest climb along the axis band), capped at
   r + E (the convex-vertex Voronoi edges the grid does not see climb 1:1). Checked by the oracle only. Area Clearance / Area
   Roughing still call `area_mill_passes` (unchanged).
4. **Trim.** FUN_1803fb4f0 (hz l.1138-1143) calls FUN_1802ef450 when EnableTrimToBoundaries 0x1b3f is set; Core branch: input 0x1d65
   CoreRoughingTrimBoundaries if given, else EvaToolBoxBoundaries of the silhouette; FUN_1802efdd0 offsets it on the weave by
   CoreRoughingTrimOffset 0x1d64 (FUN_180131810 fibres, FUN_180124580 extraction) -> EvaToolBoxFrags Eva +0x120 (hp l.3770-3785);
   FUN_18040dc80 (hz l.13397-13409) clips with +0x120 instead of +0x108 when 0x1b3f is set. CoreRoughingTrimOffset = D/2 - 10 tol
   when > the system tol (mckernel FUN_18006b750 mk l.83339-83349); otherwise refused (that path's default NOT DECODED).
   EnableTrimToBoundaries' registered default was not found (FindImm 0x1b3f); MEASURED: the default run equals =true (=false: the
   passes fill the expanded box). Read further 2026-12-10: the registry FUN_1800ab4b0 / FUN_1800b5690 (hmm_params_reg.c l.1934)
   stores only the name (no default value). The read (dis 1803fb587-1803fb5d2) is FUN_180139ef0 (the evaluator's cache, hash at
   Eva +0xd8) -> FUN_18013a050 -> FUN_180388fc0: the plan's own parameter map (*(plan +0x10) +0x20), and when the id is not in it
   the input plans in turn (plan +0xb0 .. +0xb8, recursive); the value comes from the macro store (plan +0xa8, FUN_1802916c0). The
   2D mode-0 macro writes no EnableTrimToBoundaries (mk l.83443-83565; only other macros do, mk l.90795, 92280, 104863). When no
   plan holds it the bool is NOT written: it is [RBP + 0x428] = the r9 home slot of FUN_1803fb4f0 (entry RSP + 0x20), which the
   prologue (dis 1803fb4f0-1803fb550) never stores - a caller's stack byte. So the default is an input plan's map entry (which plans
   declare 0x1b3f: NOT DECODED - the maps are filled at plan creation, no 0x1b3f in .rdata / .data) or an uninitialised byte.
   Still NOT DECODED; the port trims only as measured, and the op stays refused. The port trims: the silhouette offset (round) by the trim offset, the passes clipped open.
5. **Model.** Mode 0 has no frame (the frame is mode 1 only, mm l.459615-459650); island layers sit at level + 2 tol.
   tools/hmm_area_oracle.py has `TOP none` for this model.
6. **Oracle** (tools/tests/areacore_oracle.sh, models tools/tests/areacore/*.model, NAKTO op 3's parameters D 6 / 1.485 / 2.7 /
   trim 2.75; distances both ways): c2 (one island) p95 0.06 max 0.42; c3 (island near a corner) p95 0.12 max 0.35; c5 (no island)
   p95 0.10; c6 (L region) p95 0.12 max 0.82; c4 (two islands merging) p50 0.16 max 2.56 and one piece fewer - the grid merge of
   three loops is not exact (open). No licence query is on this path (LIC-1 not used).
7. **Still NOT DECODED -> the op stays refused** (cam2d_dyn.c gen_dynamic): the Core Roughing linker 0x1461 (EvaGeneralLinkerPlan
   FUN_1803a0c50 with +0x1058 == 4; FUN_18039dc40 hl l.5432-5478 offsets its toolbox by CoreRoughingExtensionOffset 0x1d66 into
   CoreRoughingExtensionBoundaries 0x1d67). The oracle shows the outermost pieces first, plunges outside the trim, lead-in / out arcs,
   retract to the clearance; the piece order and the plunge points are not decoded. Also refused: stock to leave on walls != 0 (how
   the mode-0 region applies it NOT DECODED). `cam_cli PART areacore ID` / `cam_cli areacore-model MODEL D MIN MAX [TOL]` print the
   geometry. Scenes rt_area_core / rt_area_core_reopen show the refusal.

### 11.12 Area Clearance links (EvaGeneralLinkerPlan, kind 2) - DECODED and ported (2026-12-10, branch area-link)
Sources: hl = decomp/hmm_linker (plans), hk = the linker kernel (FUN_1801c05c0 and callees), Ghidra dumps of FUN_180055790 / FUN_180283e60.
1. **Linker kind.** FUN_1803ab250 (hl l.12905) sets EvaGeneralLinkerPlan +0x1058 from the source passes plan: 0x1435 Area Clearance -> 2,
   0x1460 Core Roughing -> 4, 0x1436 Waterline -> 0. For kind != 0 FUN_18039d850 (hl l.5070-5191) reads LinkMaxStayOnSurface (+0x1118),
   ProfileLinkRadius 0x1a7c (+0x11d0), ProfileLinkAdvanceRound 0x1c7d (+0x11d8), ProfileLinkClearance 0x1a83 (+0x11a8),
   LinkForceRetractRampMotion 0x1a9f (+0x124b), EnableZProfileRamp 0x1eb9 (+0x124a, hl l.4913; default "true": FUN_1803b6e50 hl l.16864, called by the CAreaClearanceLinkingPlan ctor FUN_1803b5160 hl l.16278; the 2D macro does not write it - no "EnableZProfileRamp" in mckernel_all.c), RampHeightOffset (+0x11a4),
   +0x11ad = (ProfileRampStyle == 0), +0x1240 = max(Stepdown, MachStepover).
2. **Defaults** (CAreaClearanceLinkingPlan, vftable 1807987b0, slot [16] FUN_1803b6390 hl l.16611): ProfileLinkRadius =
   max(0.5, 0.25 x EvaluateR(MachiningPasses, MinOffset)) (hl l.16700-16718); ProfileLinkAdvanceRound = 3.0 x ProfileLinkRadius
   (l.16721-16726); ProfileLinkClearance 1.0; LinkMaxStayOnSurface 1e6. The 2D macro writes LinkMaxStayOnSurface and ProfileLinkRadius
   (cam_area_macro_params: am_stay, am_link_r; 0 = not written -> the default).
3. **Entry of the next closed pass** (FUN_1801c05c0 hk l.33405-33433): FUN_18027a590 = the point of the pass nearest the previous end,
   FUN_180279f90 moves it on by +0x11d8 along the pass (kinds 2-4 and 7 only), FUN_180281580 re-splits the loop there. Port: am_enter_at.
4. **Link kind** (hk l.33380-33900): kind 1 when the XY distance < LinkMaxStayOnSurface (then overridden); two 0x13f9 passes -> kind
   5 - bVar6, bVar6 = same toolpath (+0x70) and FUN_180283e60 (toolpath set, +0x78 = +0x80 = 0) on both; kinds 4/5 with start height
   (frag z + 0x1240 + RHO) below z -> kind 2. FUN_1801a9e50 emits kind 4 by FUN_1801aa2a0, kind 5 by FUN_1801aabe0.
5. **FUN_1801aa2a0** (hk l.17168): FUN_1801adee0, else FUN_1801ae2d0, else FUN_1801ae890 (twice); all failing: the retract
   (kind 2, FUN_1801a1d70) when !EnableZProfileRamp (or 0x13fa / 0x13cd with RHO <= 0), else the helix FUN_1801ac1c0 when !+0x11ad,
   then the profile ramp FUN_1801ab9a0.
6. **FUN_1801adee0** (hk l.19820): same point -> done; XY distance <= LinkMaxStayOnSurface -> FUN_1801acc30 in the region set
   +0x3b8[FUN_1801795d0(+0x280, region)]; else fails.
7. **The profile link FUN_1801acc30** (hk l.19068): 16 candidates, start arc radius +-PLR or +-PLR/2 tangent to the arriving
   direction at E, end arc +-PLR or +-PLR/2 tangent to the leaving direction at S, joined by the common tangent FUN_180055790; the
   first candidate whose length <= LinkMaxStayOnSurface and whose path stays inside the region (FUN_1801ac680, tolerance
   StepMachTolerance capped at 0.012 = DAT_18074b560) is emitted (tag 0x13d4, cut feed). Port: am_profile_link (am_tan2, am_sweep,
   am_arc_in_T / am_line_in_T).
8. **Port** (gen_area_hmm): the next pass entered at am_enter_at's point; dxy <= LinkMaxStayOnSurface -> am_profile_link; otherwise
   the retract with a ramp (or helix) re-entry on the target pass ending at its entry point. The retract's moves (up 0.1 feed, to the
   clearance, across, down to level + 0.2, plunge to level + 0.1) are mcmill FUN_1802abad0's translation - NOT DECODED: ours, a rapid to
   the feed plane then the ramp. MCAM_AREA_LINKS=1 prints the link counts.
9. **SAFE / NOT DECODED.** FUN_1801ae2d0 (closest points between two closed same-Z loops flagged +0xb9, then a profile link there) and
   FUN_1801ae890 (link via a third fragment) are NOT DECODED: when the profile link fails within LinkMaxStayOnSurface (or the loops are
   that close) the SAFE neutral link (ours) stays. The toolpath grouping (+0x70) is NOT DECODED: all passes are one toolpath. Where the
   first pass starts, and the link from the profile ramp to the first pass (FUN_1801a9740 -> FUN_1801aa2a0, hk l.16918-16922: no
   advance), are NOT DECODED beyond that: the first vertex (ours). The pass order stays MEASURED (FragOrderer FUN_1803ffdb0: task 2).
10. **Oracle.** tools/tests/arealink_oracle.sh (models tools/tests/arealink, buckle-v10 op 2's parameters, PLR 0.37125 and 1.2):
   `cam_cli arealink-check` rebuilds every DLL profile link from the DLL's own end / start points: 88 / 88 links identical (centres
   and end points, dev 0.000000). Entry rule: 80 / 88 entries within 0.001 (the check read the DLL passes' A2 arcs wrongly before: 47 / 58); the 8 others are links from the ramp end (2 of them = the nearest point, no advance) / the ramp loop
   (FUN_1801a9740's path) and thin (zero-width) passes - not decoded. buckle-v10/11/12 op 2 (stored NCI, tools/oracle.py --type area):
   p95 unchanged 0.928 / 0.634 (v10), 0.914 / 0.624 (v11, v12); retract counts equal (2 / 2); 3 profile links, 0 SAFE. At the last
   level the link positions differ from the NCI because the first pass's start point is not decoded (ref (63.1832, 8.2505), ours
   Clipper's first vertex): every later entry shifts with it. No licence query on this path (LIC-1 not used).

### 11.13 Area Clearance pass order (FragOrderer, OrderingType 2) - partly DECODED, traced (2026-12-10, branch area-link); ported in 11.15
hk = decomp/hmm_linker.c; d3 / d4 = Ghidra DecompAt of FUN_1801caf20, 1801ca170, 1801c9080, 1801c5ca0, 1801b7700, 1801cc450, 1801cbb50,
1801cb6a0 (scratch). Traced with HMM_TRACE on model tools/tests/arealink/l1.model (buckle-v10 op 2 parameters): keys 0x74.. = the TAG 1
passes in order.
1. **Graph.** FUN_1803ffdb0 (hz l.3923) makes one CTessToolpathHorizontalArea per region (traced on l1: 1 node, no edges; FUN_18026fb30 ->
   FUN_18026fec0 copies the slice's item list into +0xa8 (0x40 bytes, type at +8: 0x1e / 0x1f boundary loops, 0x20 passes) and its
   int pair list into +0x110 (FUN_180270470)); every frag's +0x98 +0xd0 = its item index.
2. **Per-toolpath lists** (FUN_1801bb970 hk l.29801): with OrderingType (+0x10e0) == 2 and kind 2-4 or 7 on a HorizontalArea toolpath, the
   frags are grouped (FUN_1801b7030 / 7200 / 7360 / 7430 / 7700: union of the items joined by +0x110 pairs; l1: one group of 22); for each
   frag i of a group and each later frag j, the lambda FUN_1801bc1a0 (via FUN_1801caf20; FUN_1801ca170 without the filter when +0x10e4
   is off) adds j to i's list and i to j's list when FUN_1801c2940 (overlap at +0x10e8 LinkORAdjacentLevelOverlap, +0x1100 / +0x1101)
   holds. The map is +0x398 (per toolpath, then per frag).
3. **Prerequisites** (FUN_1801be7b0 hk l.31849 -> FUN_1801bf080, all items 0x1e / 0x1f checked by FUN_1801bef20, else FUN_1801becc0):
   of the list from FUN_1801c1df0, frag N is a prerequisite of P when the pair (N.item, P.item) is in +0x110 (param_4 = 1, traced).
   Traced on l1 (index = key - 0x74): 0 <- 1 <- 2 <- 3 <- {8, 15}; 4 <- 5 <- 6 <- 7 <- {8, 15}; 8 <- 9 <- ... <- 14; 15 <- ... <- 21; 14
   and 21 free - the passes nearer the medial axis come first.
4. **Next pass** (FUN_1801b90d0 hk l.27841, OrderingType != 0): candidates FUN_1801c2d70 (l1: every remaining pass), FUN_1801b9820 the
   nearest, FUN_1801b9490 a blocked choice replaced by its nearest free prerequisite (the Waterline rule, hst_linker.md 21.3); the first
   pass from FUN_1801c0320's list (l1: {14, 21}, the free passes; 14 taken). DLL order on l1: 14..8, 21..15, 3..0, 7..4.
5. **The pair list's writer DECODED (2026-12-10).** FUN_180406b00 (hmm_pass0.c l.1717-2277) gets the pass specs (0x50 bytes each, +0x38 /
   +0x40 an int vector of spec indices) from FUN_180555f60 (hmm_vorlib.c l.15123): FUN_180555960 (l.14866-15122) runs one chain per
   Voronoi start; each spec it appends (FUN_180556530, l.15040) gets as its list the chain's current list (FUN_18010a060 into
   param_2[1] - 0x18 = the new spec's +0x38), which is then reset to the new spec alone (l.15045-15052). The current list starts as the
   chain's start node's stored list (param_3 record +0x10, l.14905; a type-4 start: the boundary loop's own spec, l.14893-14900) and the
   chain's last list is appended to its end node's record (FUN_18013a550, l.15112): so a pass's list = the previous pass of its chain
   (the next lower offset), and the first pass after a node = the last passes of every chain that ended at that node. Per spec, after
   FUN_180557f60 has emitted its loop, FUN_180406b00 (l.2079-2230 of the function: local_230 maps spec -> emitted pass id) calls
   FUN_18026dde0 (Ghidra d5.c: for every entry c of the list push the pair (this pass, c) onto the slice's +0x158 vector, then sort it,
   FUN_18014c8b0). With 11.13 item 3 (N a prerequisite of P when (N, P) is a pair): **every pass is a prerequisite of the pass(es) just
   below it in offset on its chain**, and the first pass of every chain leaving a node is a prerequisite of the last pass of every chain
   ending there - the inner passes are cut first. Matches the l1 trace (3 <- {8, 15} and 7 <- {8, 15}: the chains 0..3 / 4..7 end at the
   node the chains 8..14 / 15..21 leave).
6. **Still NOT DECODED** (the port, 11.15, takes the traced behaviour, labelled): the grouping functions in detail; the Area Clearance values of OrderingType
   / +0x10e4 / LinkORAdjacentLevelOverlap (not in the plan's own defaults FUN_1803b6390: the base plan's); the first-pass list
   (FUN_1801c0320 / FUN_1801bfbd0). The FragOrderer port (rp_prereq / rp_next) is in cam3d_finish.c (hst-linker3d agent's code).

### 11.14 First pass start DECODED and ported (2026-12-10, branch area-link)
- FUN_1801c05c0 (hk l.33371-33376): with no previous pass (+0xf08 = 0) the reference point is FUN_1803a3ae0 = (LinkStartX, LinkStartY,
  LinkSafeZ); the closed pass is entered at its point nearest it (FUN_18027a590) moved on by ProfileLinkAdvanceRound (FUN_180279f90),
  hk l.33405-33433 - the same block as for the later passes. FUN_1801a9740 (the profile ramp / helix, and the kind-4 link from a ramp on
  another fragment, hk l.16918-16922) runs after that, so the ramp's link targets that start.
- LinkStartX / Y: the 2D macro writes them only for an entry point (mk l.83192-83207: param +0xb8 / +0xc0 != -10000). Otherwise the base
  plan's default (FUN_1803aa170 hl l.12620-12695): `RoundUp((GetXPosition(GetSinglet(E, 0)) + GetXPosition(GetSinglet(E, 1))) / 2)`, E =
  GetExtentsEx(GetPlanOutputByIndex(Surfaces 0x1aaf, 0), 0, 0, 0) (Y the same). RoundUp = ceil: the expression function table entry
  1809a16d0 ("real RoundUp(const real& r);" -> FUN_1802974d0 -> FUN_180296bf0(arg, result, ceil)).
- The Surfaces model's extents: the frame around the last layer (FUN_1801b28c0 mm l.301692: corners at xmin - m, xmax + m, ymin - m,
  ymax + m of that polygon, m = 50 mm + 2 max(w, h), l.459637-459641), so the centre = the machining region's box centre; the model is in
  mm (l.303216), so RoundUp works in mm. [Inference] several outer region chains: their common box.
- Port (gen_area_hmm): the first pass is entered at am_enter_at(ceil(cx mm), ceil(cy mm), 3 PLR). The ramp still ends on the ramp loop at
  the point nearest that start (MEASURED). The first pass itself is still the measured order's (11.13).
- Checked (cam_cli arealink-check, the DLL's first pass): l1, l2, l4 (frame centre 0) and l1s / l2s (frame off centre: references (-14, 12),
  (12, 8)) - 5 / 5 first passes start at the decoded point (l4 also matches two 4-point passes by coincidence). buckle-v10/11/12 op 2:
  ref->ours p95 0.928 -> 0.874, 0.914 -> 0.861; ours->ref 0.634 -> 0.656, 0.624 -> 0.648 (the remaining order / ramp differences); the
  first pass at the last level now starts at (63.242, 8.258), the NCI's at (63.183, 8.251).

### 11.15 Area Clearance pass order DECODED and ported (2026-12-10, branch area-link)
- **Rule** (11.13 items 3-5): the prerequisites are the chain pairs (FUN_180555960 -> FUN_18026dde0): a pass waits for the pass(es) just
  above it in offset on its chain and, at a node, for the first pass of every chain leaving it. First pass: the free pass nearest the
  reference (LinkStartX / Y, 11.14) - FUN_1801c0320's list traced = the free passes; FUN_18027a4f0 scores a closed pass by its nearest
  point (hst_linker.md 21.3) and a closed candidate ends FUN_1801b9820's walk. Next: the pass nearest the previous entry point among all
  not taken (FUN_1801c2d70's list traced on l1 = every remaining pass: **[inference]** for other parts - the overlap test behind it,
  LinkORAdjacentLevelOverlap for this plan, is NOT DECODED); a blocked choice -> FUN_1801b9490: the nearest free prerequisite followed down
  the chains. Equal distances: the lower index ([inference] key order = pass order).
- **Checked** (tools/tests/arealink_order.py in arealink_oracle.sh: the rule on the DLL's own passes with the prerequisites traced by
  HMM_TRACE=1801be7b0:k:3, each step from the DLL's previous entry point): 166 / 166 passes over l1 / l1s / l2 / l2s / l4 at PLR 0.37125
  and 1.2 (the PLR 1.2 runs take other orders, e.g. l1: ... 15 3 7 6 5 4 2 1 0 - also predicted).
- **Port** (viewer/area_mill.c records AreaMillPass.id / below in am_chain: each pass below its chain's previous one, a split's chains below
  the parent chain's last pass, a component's first chain below the boundary pass t = 0; viewer/cam2d_area.c am_order). Our passes are the
  grid chain's (area_mill.c): one chain per component - the DLL's separate chains per boundary loop around islands (rule 3) are not in
  the Area Clearance port (11.5), so on island parts the chains (and so the order) still differ; a pass with several loops (outer + holes)
  gives one fragment per loop sharing the pass's prerequisites (ours). buckle-v10/11/12 op 2: unchanged (one chain, already inner first).

### 11.16 The ramp's end on another pass (2026-12-10, branch area-link): checked against the DLL, code path partly read
- FUN_1801a9740 (hk l.16795-16922): the ramp fragment from FUN_1801af630(linker, &frag, first pass, ..., MinProfileRampDiameter +0x11b4)
  (hmm_ramp1.c): the first pass itself when its MeasureCurveDiameter (FUN_1802793e0) >= the minimum, else candidates from FUN_180193ab0 (the
  frags of the first pass's toolpath, map +0x48) given points by the parallel lambda a18c975c (FUN_1801b4ff0, **not read**) and tested with
  FUN_1801adee0 (a profile link FUN_1801acc30 from the candidate's point to the first pass's start within LinkMaxStayOnSurface), sorted by
  diameter. The fragment is then fetched through the evaluator (vtable +0x40) and FUN_180174910 places the ramp before its start (5th
  argument: the ramp is not on the first pass); FUN_1801aa2a0 kind 4 links its end to the first pass's start.
- **Checked** (DLL oracle runs l4 at PLR 0.37125 / 1.2, the only ones whose ramp is on another pass; arcs evaluated exactly): the ramp ends at
  the ramp pass's point nearest the first pass's start S (11.14) - dev 0.00001 / 0.00000. That is the port's rule (cam2d_area.c: rotate_to
  of the ramp loop to S). It stays labelled MEASURED (DLL-checked) until the lambda's point is read.

### 11.17 The next-pass candidate list (queue item a) - parameters DECODED, the list still traced only (2026-12-10)
- The Area Clearance linking plan's own defaults (FUN_1803b5420 hl l.16334-16570, called from the ctor FUN_1803b5160 hl l.16273):
  LinkORLimitRangeSameLevel 0x1b0f `true` (+0x10e4), LinkORSameLevelOverlap 0x1b10 = `2.0 * EvaluateR(MachiningPasses, MinOffset 0x1a92)
  * 1.1` (+0x10e8; = 3.267 mm for buckle-v10 op 2), LinkORLimitRangeAdjacentLevel 0x1b12 `true`, LinkORAdjacentLevelOverlap 0x1b13 = 0x1b10's
  value, LinkORMeasureInUV 0x1b14 true, LinkORAccurateClosestPair 0x1b15 true (the base plan FUN_1803acd10 has false), 0x1b16-0x1b1a false.
- FUN_1801c2940 (hk) = FUN_1801c2300 (the overlap test, hst_linker.md 19.1 / cam3d_finish.c rp_overlap) with a pair cache (param 7 / 8).
  FUN_1801bb970's lambda FUN_1801bc1a0 (hk l.30180-30215) runs it with +0x10e8 because +0x10e4 is true (l.30083: false -> FUN_1801ca170,
  no filter).
- **Contradiction, not resolved**: the traced list of FUN_1801c2f40 (HMM_TRACE=1801c2f40:3 on l1) is every remaining pass of the group at
  every step (21, 20, ... 1), although with d = 3.267 mm the outer passes cannot pass the overlap test with the inner ones - so the list
  FUN_1801c2d70 uses is not (only) that adjacency. FUN_1801c2d70 / FUN_1801c2f40's bodies are the next to read. Until then the port keeps
  "every remaining pass" (labelled inference, 11.15); with LinkORAccurateClosestPair true the overlap test also differs from rp_overlap's
  (its accurate branch is not read).
- Tie rule: not decoded yet (FUN_1801b9820's ordered map keyed by score; equal scores keep the first inserted - the insertion order is the
  candidate list's order, i.e. FUN_1801c2f40's: entity key order in the trace above).

### 11.18 The next-pass candidate list DECODED (resolves 11.17's contradiction) and ported (2026-12-10, branch area-link)
hk = decomp/hmm_linker.c; ov1 / ov2 = Ghidra DecompAt scratch dumps (FUN_18027a8d0, 18027aaa0, 1801bc1a0, 1801bb970, 1801caf20; FUN_1801b7030,
7200, 7360, 7430, 7700, 1801c9080, 18001c3d0) - decomp/ is not committed.
- **The branch.** FUN_1801c2d70 (hk l.34938) -> FUN_1801c2f40 (hk l.35009) tests plan +0x10d0 = LinkORWholeLevelBeforeNext 0x1b0e, **true** in the
  Area Clearance plan's own defaults (FUN_1803b5420 hl l.16415). So the else branch runs: FUN_1801bd030(prev) -> FUN_1801ca390 keeps the
  not-taken ones; when none remain, the other-level path (linker +0x380 == 0: FUN_1801c4730 / FUN_1801c3cb0 / FUN_1801c2b50 at +0x10f8
  LinkORAdjacentLevelOverlap; else the +0x110 list); +0x1107 (LinkORUsePrerequisiteStack) only matters in FUN_1801c2d70 (false).
- **FUN_1801bd030** (hk l.30818): with linker +0x5c8 or +0x10e4 (LinkORLimitRangeSameLevel, true) set, a **closure**: start from {prev},
  repeatedly add FUN_1801c1f00(x) for every new x until nothing is new (cap 99999 rounds). FUN_1801c1f00 (hk l.34259) with +0x5c8 set reads
  the +0x398 map (toolpath -> frag -> list) that FUN_1801bb970 filled.
- **The +0x398 lists** (FUN_1801bb970, ov1): with OrderingType 2 on a HorizontalArea toolpath, the items are grouped (ov2):
  FUN_1801b7030 puts pair.second into item[pair.first]'s list L for every +0x110 pair (11.13 item 5: L[N] = the passes N is a prerequisite
  of); FUN_1801c9080 maps frags to items (+0xd0) and sets item +0x68 = (frag +0x78 == 0); FUN_1801b7200 merges item u into the first earlier
  root v whose L shares an element with L[u] (union of L and of the members); FUN_1801b7360 marks every partner m of a root u (+0x6c = u);
  FUN_1801b7430 merges, for an item with +0x68 != 0 and a mark, the marked group into its own (not reached for closed passes: +0x68 = 0);
  FUN_1801b7700 makes one group per root = members + L + extras (+0x20), as frag keys, sorted. Then for each group, each frag i and every
  later frag j (TBB loop FUN_1801caf20, lambda FUN_1801bc1a0): if FUN_1801c2940(i, j, d = +0x10e8 = LinkORSameLevelOverlap 0x1b10 = 2 x 1.1 x
  MinOffset, +0x1100, +0x1101) holds, j goes into i's list and i into j's. With single-partner chains the group of a pass P = {P} + the passes
  whose `below` is P (siblings at a node share P): traced on l1, 24 overlap tests = the consecutive pairs of the four chains (18) + the 6
  pairs of {3, 7, 8, 15} at the node.
- **The overlap test here** (FUN_1801c2300 hk l.34418-34540): with OrderingType 2 and kinds 2-4 / 7, FUN_18027a8d0's param_6 (skip the exact
  closest pair) = both frags' +0x98 +0xf flags set - **not** LinkORAccurateClosestPair (0x1b15 is not read on this path). FUN_18027aaa0 (ov1:
  CFragAlgorithmsConcurrent FUN_18001c3d0 on EvaToolBoxFrags +0x1090) was never called on l1 / l4 (traced), so the flags are set and the test
  is the start / end closest-pair test of hst_linker.md 19.1 with d = 0x1b10 (XY: LinkORMeasureInUV true). The flag's writer is NOT DECODED.
- **Why 11.17 saw "every remaining pass":** the closure of a region's passes over these lists is the whole region (consecutive offsets are
  <= MaxOffset apart, d = 2.2 MinOffset). Traced FUN_1801c1f00 lists (HMM_TRACE=1801c1f00:k:3): one component per region on l1 / l1s / l2 /
  l2s / l4 (one region each) and on l5 (2 regions) / l6 (3 regions): 1 / 1 / 1 / 1 / 1 / 2 / 3 components.
- **Next pass, with the component exhausted:** FUN_1801b90d0 (hk l.27841) step 2 FUN_1801bfbd0, step 3 FUN_1801c0320 (the free passes),
  step 4 all passes. Step 2 is NOT DECODED for this plan; on l5 / l6 "nearest free" (step 3) and "nearest of all, then FUN_1801b9490" give the
  same DLL order.
- **Ties** (queue item 3): **NOT DECODED.** FUN_1801c2f40 hands FUN_1801ca390 the closure as an EntityList; no sort call appears in
  FUN_1801c2f40, and FUN_1801b9d70 (hk l.28442) is a sorted insert over FUN_1801c38a0 results, not the nearest choice. Which of two
  equidistant candidates wins is unread; the port keeps its first-found (lowest index in our order) as before, labelled [inference].
- **Checked** (tools/tests/arealink_order.py, now with the traced same-level lists; keys mapped to passes by their place among the traced
  keys - one key per region is not a pass, so "key - first key" was wrong for l5 / l6): order 266 / 266 over l1 l1s l2 l2s l4 (oracle, 166)
  and l5 / l6 (scratch models, 100) at PLR 0.37125 / 1.2. No model was found where the closure changes the order from "every remaining pass"
  (8 placements of a second pocket next to l1 tried): the closure is decoded and DLL-traced but not yet shown to matter on a case.
- **Port** (viewer/cam2d_area.c am_order, am_overlap / am_npt): the components (union-find over the groups' overlap pairs, d = 2.2 mn);
  step 1 = the previous fragment's component; then the nearest free fragment; then any. Area Mill op scenes: see 11.20.

### 11.19 The entry point of the next pass: the advance stops at the fragment's end (2026-12-10, branch area-link)
- FUN_1801c05c0 (hk l.33405-33433): only for a closed fragment (frag +0x98 +0x78): FUN_18027a590 -> FUN_18027d4e0 (decomp/hmm_linker_x12.c):
  the location nearest the **previous fragment's end** (+0xb0, +0x88 when reversed - the previous pass in the order, i.e. its entry), then
  FUN_180279f90 (x2) with the (float) ProfileLinkAdvanceRound +0x11d8: a frag iterator (FUN_18027f4e0 from that location, forward) walked
  by FUN_18027ca10 (Ghidra ov3.c), whose loop ends when the iterator does (+0x160): **the walk stops at the fragment's end** - for a closed
  fragment its first vertex P0 as the passes plan wrote it - and returns the distance left.
- **Traced** (HMM_TRACE=180279f90:O, ret 1801c08fb): l6 PLR 1.2 call 22 left 0.5764, result = P0 (41.0, -15.0323) = the DLL's entry; l4
  PLR 1.2 call 2 left 2.6486, result = P0 (-17.3615, 12.8404); l1 PLR 1.2 call 9 left 2.1998. The previous fragment is the previous pass
  in the order also across a retract: l6 call 6 starts from call 5's result, not from the ramp's end E the toolpath links from - which is
  why 11.12's check (from E) missed the first pass after a ramp.
- **Checked:** tools/tests/arealink_order.py "entry" line: the rule applied from the previous traced entry gives the DLL's entry for 252 /
  252 passes (l1 .. l6, both PLR; within 0.005 - the script's arcs are chords). cam_cli arealink-check (from E, exact arcs; P0 now the arc's
  start when a pass begins with an arc): 145 / 148 on the oracle models (was 139 / 148); the 3 left are links from a ramp's end (l4: the
  ramp on another pass, 11.16), where E is not the previous entry.
- **Port:** am_enter_at walks from the nearest point and stops at the loop's first vertex (replaces the modulo "ours"). Our P0 is our
  passes' first vertex (area_mill.c / Clipper), not the passes plan's - its start vertex is NOT DECODED, so where the stop lands can differ.
- **Open:** the first fragment of the order after a ramp on another pass (11.16) is entered from the reference (11.14), already checked.

### 11.20 Lambda a18c975c (FUN_1801b4ff0): the ramp-end candidates (queue item 6) - partly DECODED (2026-12-10, branch area-link)
- FUN_1801b4ff0 (hk l.24962, Ghidra scratch ov4.c) is only the tbb::parallel_for_each wrapper over a CEntityKey vector; the body is
  **FUN_1801b0190** (hk l.21443; do_iteration_task execute FUN_1801b5570 -> FUN_1801b0190). Traced on l4 PLR 1.2 (HMM_TRACE=1801b4ff0,
  1801b0190,18027a590:O): one FUN_1801b4ff0 call from FUN_1801af928's caller (hk l.21116), FUN_1801b0190 once per fragment.
- Body, per fragment key K (skipped when K is one of the two keys at param_1[0] / param_1[1]): it collects the +0x200 keys before K
  (sorted insert) plus the +0x250 and +0x440 lists (FUN_18000d620); **only when that list is empty** it takes K's fragment, calls
  FUN_18027a590 (the nearest location, 11.19) from param_1[3]'s fragment end (+0x88, or +0xb0 when its +0x79 is set) and appends
  {K, squared 3D distance, location, K's +0x78 closed flag} to param_1[5] (FUN_1801b4aa0).
- Traced: the reference point was (-15.0203, -13.7235) = the first pass's entry (11.19 call 1) on every call; results e.g. (-15.4502,
  5.1966) d^2 838.63, (-17.3615, 11.8891) d^2 705.64.
- The caller (hk l.21119-21200): FUN_1801b4780(list, 0) - sort, its key NOT READ - then walks the list and takes the first entry for which
  FUN_1801adee0 (NOT DECODED: the ramp test, called with -1.0) succeeds.
- So 11.16's "point nearest the first pass start" is the measure; "nearest first" (the sort order) and the FUN_1801adee0 rejection are
  not decoded. The port is unchanged (am_* uses the nearest point, 11.16).

### 11.21 Test results for 11.18-11.20 (2026-12-10, a7b7d904)
- arealink_oracle.sh: links 148 / 148 identical (dev 0.000000); cam_cli entry check 145 / 148 (was 139; the 3 left are links from a
  ramp's end or reference: l4 0.37125 1.011787 and 0.713589, l4 1.2 2.629817 - the check measures from E, not the previous entry); order 166 / 166; in-order entry check 156 / 156 (+ l5 / l6
  scratch models: order 100 / 100, entry 96 / 96).
- arearough_oracle.sh: identical to rg_m28 / rg_m29 (p50 0.138 p95 1.608 | 0.273 / 1.613).
- op_compare.sh on the 12 Area Mill scenes (gen_area_mill, pw_area_mill, rt_area_b9_cut / trans / skip / skip_all / helix / core /
  core_new, gen_arearough, gen_horizarea, op_areamill_reopen_regen, area_tool_recalc): 0 / 24 differ from the goldens - the closure
  and the P0 stop change nothing on these one-pocket parts. Nothing blessed.
- Queue item 5 (island parts: one chain per boundary loop) not worked on in this pass.

### 11.22 Island parts: one chain per boundary loop in Area Clearance (queue item 5) - chains and prerequisites PORTED, the last pass before a merge NOT DECODED (2026-12-10, branch area-link)
- **The DLL** (l1, traced prerequisites HMM_TRACE=1801be7b0:k:3; tools/tests/arealink_port.py): the island loop and the outer loop are each
  a t = 0 pass of their own and start their own chain (11.3 rule 3; hmm-vorlib l.14934): l1 island chain 0-3 (areas -564 / -836 / -1146 /
  -1492), outer chain 4-7 (6156 / 5390 / 4669 / 3991); the loops merge at the node and the merged region splits at once into chains
  8-14 and 15-21. Prerequisites: each pass waits for its chain's next inner pass (0 waits for 1, 4 for 5, ...); **both** chains' last
  passes (3 and 7) wait for the first pass of every chain leaving the node (8 and 15) - the sibling group {3, 7, 8, 15} of 11.18.
- **Port** (viewer/area_mill.c area_mill_passes_chains = am_passes rule3 2, used by gen_area_hmm and cam_cli arealink-model):
  am_chain_r3 (rule 3, already ported for Core Roughing, area_mill_passes_loops unchanged) now numbers its passes: a group's pass
  `below` = its chain's previous (outer) pass; with bnd each boundary loop of the component is its own t = 0 pass (the outermost of
  its loop's chain); at a merge the two chains' last passes take one id, and the chain leaving the node (am_chain from the merge,
  below0 = that id; a split hands it to every part) points at it - so both wait for every leaving chain's first pass, as traced.
- **Checked** (tools/tests/arealink_port.py: our passes from cam_cli arealink-model, matched to the DLL's by box within 0.5 mm, then the
  order compared on the matched passes): see 11.24.
- **NOT DECODED - the island chain's last pass:** the DLL's l1 pass 3 (t ~ 8.04, box -21.04 -19.00 21.04 19.15) is no offset loop: a
  straight run at y = -18.9998 and arcs of r 10.70 / 12.21 / 791.84 / 11.23 / 325.49 (bulging to y = 19.15) - a loop along the medial
  ring at the merge node (FUN_180557f60's spans of the group's sites trimmed by FUN_180557c80 / FUN_180557d20, then fitted; hmm-vorlib
  l.16248-16923). Ours stops at t 5.4 (the next r 6.885 + E reaches the saddle 8.0 and the full offset at 8.0 has no island loop left).
  This missing pass changes the pass after the merged chains on l1 / l1s PLR 0.37125 (the DLL goes to the island chain, ours to the outer).

### 11.23 The entry check's reference (queue a) and our passes' start vertex (queue b) (2026-12-10, branch area-link)
- **(a) The 3 l4 misses were the checker's.** Traced (HMM_TRACE=1801c05c0,18027a590:O,180279f90:O on l4, scratch al9): FUN_18027a590 inside
  FUN_1801c05c0 measures from the previous fragment's end = the previous pass's entry, and for the first pass from (0, 0) = the 11.14
  reference. The misses: l4 PLR 1.2 S (-15.0203, -13.7235) = call 1 (from (0, 0)); l4 PLR 0.37125 S (-14.6204, -11.2717) = call 1 (from
  (0, 0)) and S (-17.3615, 12.8404) = call 2 (from call 1's result) - the checker measured all three from the ramp's end E.
  cam_cli arealink-check now measures from the entry of the pass before in the DLL's order (the start of its first level move with both
  ends on it); for a pass entered by a ramp (the move before changes z) from the rule itself in that order, accepted only where it lands
  on a DLL move point (11.14's check for the first pass). Result: l4 14 / 14 at both PLR (was 12 + 13); the totals are in 11.24.
- **(b) The start vertex P0 (where the entry advance stops, 11.19) - measured, NOT DECODED.** tools/tests/arealink_port.py (AREALINK_P0=1)
  against the DLL's passes plan: ours (Clipper's first vertex) is within 0.5 mm of the DLL's on 2 / 45 matched passes (l1 0 / 21, l2 0 /
  12, l4 2 / 12). The DLL's on the rectangles: l1 / l2 every loop around a centre at (0, y min) - the bottom side's middle ([inference, not
  ported] the boundary's first site: the oracle writes HOLE / ISLAND from (x0, y0) to (x1, y0)); l1's split chains at (48.19, 0) / (-21.81, 0) - the middle of the outer's
  right side and of the island's left side, offset; l4 hole 3's chain at (-3.00, 40.02), not a middle. The rule is in FUN_180557f60's loop
  build (the first span's start) - not read; the port keeps its first vertex. Where the advance reaches P0 (traced: l6 call 22, l4 call 2,
  l1 PLR 1.2 call 9) our entry differs from Mastercam's.

### 11.24 Test results for 11.22-11.23 (2026-12-10, 8d7092a8)
- **Ours vs the DLL** (arealink_port.py, PLR 0.37125 / 1.2): l2 12 / 12 passes, order 12 / 12 (both); l1 21 / 22 passes matched (box
  worst 0.195; DLL pass 3 missing, 11.22), order 0 / 21 and 7 / 21 - the first pass is a tie: the split chains' innermost passes sit at
  x = +-35 from the reference (0, 0); ours are -34.928 / 34.932 (the grid), so ours starts left where the DLL starts right (14) and the
  whole order mirrors; l1s 21 / 22, order 14 / 21 and 21 / 21 (the 0.37125 difference: the missing pass 3); l4 12 / 15 matched (three thin
  passes near the neck differ by 0.5-1.2 mm), order 4 / 12 both. Before (one chain): the island loops shared the outer passes' t
  (l1 outer areas 5398 / 4694 / 4021 against the DLL's 5390 / 4669 / 3991; rule 3 gives 5390 / 4669 / 3991).
- **Start vertex** (11.23 b): 2 / 45 within 0.5 mm.
- **arealink_oracle.sh** (cam_cli arealink-check with the 11.23 reference): links 148 / 148 identical; entries 147 / 148 (l4 0.37125: one
  at 0.001029); scratch l5 / l6 84 / 86 (two first passes of l6's later regions: the rule's result for a ramp-entered pass is no DLL move
  point there, so the checker keeps the level move's start); order 166 / 166; in-order entry 156 / 156.
- **arearough_oracle.sh** identical (p50 0.138 p95 1.608 | 0.273 / 1.613); **areacore_oracle.sh** identical to c2b28dc5 (c2..c6).
- **buckle-v10 / v11 / v12 op 2 against Mastercam's stored NCI** (tools/oracle.py --type area): p95 ref->ours 0.872 / 0.860 / 0.860,
  ours->ref 0.657 / 0.655 / 0.655 (was 0.874 / 0.861 / 0.861, 0.656 / 0.648 / 0.648): no island, one chain.
- **op_compare.sh, the 12 Area Mill scenes: 9 / 24 differ - BLESSED with the user's OK (a8de8184).** The 100 x 50 rectangle with the circle island: the outer
  chain's passes now come from the rule-3 group walk instead of one chain for outer + island. gen_area_mill, rt_area_helix, rt_area_skip,
  rt_area_trans, op_areamill_reopen_regen (x2 files): the same moves, coordinates moved by up to 0.008 mm (e.g. X21.62 -> X21.628);
  rt_area_b9_cut and area_tool_recalc (.nc and .txt, 209 -> 207 points): the inner passes move by up to 0.2 mm (X24.033 -> X24.232) and
  the point counts change. No Mastercam NCI exists for these scenes.

### 11.25 The island chain's last pass before the merge (item 1 of 2026-12-10's second queue) - DONE; start vertex, near-tie, ties (items 2-4) (2026-12-10, 97f63f22)
- **Traced** (HMM_TRACE=180555960:O:S:s2,180556530:O on l1, scratch al11; `:S` = three doubles at the end node param_5 = {x, y, radius}):
  FUN_180555960 runs each chain from node param_4 to node param_5 with the upper bound min(param_5 +0x10, param_5 +0x68) and lo =
  max(param_4 +0x70, param_4 +0x10) (hmm-vorlib l.14866-15123); every pass goes to FUN_180556530 as {start node, end node, t, ...}.
  l1: island chain to node (0, -19) r 8: t 0, 2.6998, 5.3996, **7.99978** (= 8 - m, m = 0.00022); outer chain to the same node: 0,
  2.3441, 4.6884, 7.0326; node (0, -19) -> (0, 19) r 8: no pass; the merged region's two chains to nodes (+-35, 0) r 22: 8.8083 ..
  19.8509, 21.99978 (7 each). So the DLL pass 3 (box -21.04 .. 21.04) is the pass at 7.99978 - its loop, built from the island chain's
  sites (FUN_180557f60) and arc-fitted, bulges past the offset (to 21.04 / 19.15); its t follows 11.3 rule 2 exactly.
- **Port:** ours reached t = 7.98886 (hi = the grid saddle 7.98908) but am_group_loops gave the loop to the outer zone (the grid cell by
  the loop's first point, beside the merge line). Area Clearance (rule3 2) now assigns a group's loops by their boundary sites: a hole of
  the offset to the T0 holes it encloses, an outer loop to the smallest T0 outer loop holding it (am_loop_group). Core Roughing keeps the
  grid rule (areacore identical).
- **Result** (arealink_port.py in arealink_oracle.sh): l1 / l1s 22 / 22 passes matched (was 21 / 22); l1s order 22 / 22 at both PLR (was
  14 / 21 and 21 / 21); l1 8 / 22 - the whole order is the DLL's mirrored (left split chain first), from the first-pass tie below;
  l2 / l2s 12 / 12; l4 12 / 15 passes, order 4 / 12 (unchanged: three thin passes near the neck, and the pass after 9).
- **Item 3, the l1 near-tie:** the DLL's split chains end at t = 22 - m (node radius 22 exact), passes 14 / 21 degenerate segments at
  x = +-35, an exact tie from (0, 0) - the DLL takes 14 (right). Ours end at the grid's best cell (t 21.93: loops at -34.928 / 34.932),
  so ours is not a tie and goes left. Both causes are open: the node radius on the grid (our approximation of the Voronoi node, used by
  every area_mill_passes caller - not changed here) and the tie rule.
- **Item 4, the tie rule - NOT DECODED.** FUN_1801b9820 (hk l.28139-28371) walks the candidates FUN_1801c9500 returns as an ordered tree
  (in-order successor walk) and tests the fragment-end distance against plan +0x1118 (l.28280-28284) - the tree's key and so the order of
  equal distances is in FUN_1801c9500 (not read). FUN_1801bfbd0, the frag +0x98 +0xf flag's writer and the ramp-end sort FUN_1801b4780 /
  test FUN_1801adee0 not worked on.
- **Item 2, the start vertex - NOT DECODED** beyond 11.23: FUN_180557f60 collects the chain's edges crossing t (FUN_180554c70), one offset
  span per edge (FUN_180556de0), trims them (FUN_180557c80 / FUN_180557d20) and writes the loop from the span list's tail (+0x58,
  FUN_1801192a0, l.16570) - P0 is the start of a span in FUN_180554c70's edge order, not a geometric rule (l1's left split piece starts on
  its short inner side, (-21.81, 0)). Matching it needs that edge order (the Voronoi build) - not attempted. Still 2 / 46 within 0.5.
- **Tests** (97f63f22): arealink_oracle.sh links 148 / 148, entries 147 / 148, in-order 156 / 156, port lines above; arearough identical;
  areacore identical; buckle-v10 / 11 / 12 op 2 vs NCI unchanged (p95 0.872 / 0.860 / 0.860, 0.657 / 0.655 / 0.655); op_compare Area Mill
  0 / 24 differ (nothing to bless).

### 11.26 The chain end at the node's exact radius (shared chain code) - DONE; the tie rule's key - DECODED; split-child order NOT DECODED (2026-12-10, 7ca13906)
- **Source:** FUN_180555960 (hmm-vorlib l.14866-15123) bounds a chain by min(end node +0x10, +0x68) (l.14946-14960) - the radius of the
  Voronoi node itself; m = min((hi - lo) / 3, 0.00022) (l.14994); the last pass at hi - m (l.15016). Traced on l1 (11.25, HMM_TRACE
  180555960:S): merge node (0, -19) r 8.0000, maxima (+-35, 0) r 22.0000; last passes 7.99978 / 21.99978.
- **Port (area_mill.c, every area_mill_passes* caller: Area Clearance, Core Roughing, 3D Area Roughing, Horizontal Area):** the grid
  only brackets a node (l1: 21.93 / 7.989). am_refine takes it to the exact clearance: a maximum node = the local maximum of the
  distance to T0's boundary from the deepest cell; a merge node of loops u, v = the local minimum of max(d_u, d_v) from the grid saddle.
  The search (ours: the numerical method only) steps inside the clearance disc so it cannot leave the region. A walk that reaches the
  top cell has no limit (FUN_180555800, 11.3) so the last pass is hi - m; the pass loop is picked by the node point; the merge flood
  keeps the grid saddle as its threshold (the cells on the merge line lie at or below the exact radius).
- **The tie rule's key - DECODED** (Ghidra DecompAt FUN_1801c9500, scratch ov6.c; FUN_1801b4e40 hk l.24858-24935): FUN_1801c9500 walks
  the candidate key array [param_1, param_2) in array order, skips keys already in the done set (hash at +0x80 / +0x90), scores each with
  FUN_18027a4f0 and inserts {distance, key} (FUN_1800db4b0) with FUN_1801b4e40 into a std::map keyed by the distance with UNIQUE keys:
  an equal distance frees the new node (l.24924-24927, `dVar1 < puVar4[4] || dVar1 == puVar4[4]`). So of equal distances the first
  candidate in the array wins; the array is the candidate list in the passes plan's output order (FUN_180556530 push order).
- **l1 tie:** with the exact radius the split chains' last passes (14 at x = +35, 21 at x = -35) are now an exact tie from (0, 0) in
  ours too. The DLL pushes the right chain first (FUN_180555960 runs the node's +0x48 child before the +0x50 child) so 14 < 21 and it
  goes right; ours runs the split children in grid raster order (left first) and goes left. Which Voronoi child is +0x48 - NOT DECODED
  (the Voronoi build's edge order, the same unknown as the start vertex). l1 order stays 8 / 22 (mirrored).
- **Start vertex (item 2) - NOT DECODED.** FUN_180557f60 -> FUN_180554c70 takes its site list from FUN_180554a20 and, site by site,
  walks each site's edges up to the one crossing t: the loop starts at the first site's span. The DLL's P0s sit at side midpoints
  (inference: the oracle's sliced boundary has mid-side vertices; ours come from Clipper, which reorders them). Not ported.
- **Tests (7ca13906; arealink / arearough / areacore / finish / waterline / hst3d / buckle run before the clearance-disc step limit was
  added, arealink re-run after it: identical):** arealink_oracle.sh links 148 / 148, entries 147 / 148, port l1 / l1s 22 / 22, l1s order
  22 / 22, l1 8 / 22, l2 12 / 12, l4 12 / 15 order 4 / 12, start vertex 2 / 46 - all unchanged; arearough p95 1.608 / 1.613, areacore
  c2-c6, buckle-v10/11/12 op 2, finish_oracle, waterline_oracle, hst3d_oracle, horiz_test (TOTAL 8 levels, 0.0017 in; the worktree's
  copy took master 40ab56dc's build lists, e60b8f2c) - all equal to oracle_history.
- **op_compare** (Area Mill + Horizontal Area + finish subset, 26 scenes): 2 / 26 differ, NOT BLESSED (for the user):
  gen_arearough (BRACKET4 3D Area Roughing) 17682 -> 56510 pts: the same 7 passes per level; the four innermost passes on levels
  -0.975 / -2.975 are 3-point near-point loops whose t moves 5.069-5.080 -> 5.0843-5.0845 (the exact node radius minus m); cam3d_finish
  ramps onto each (am_ramp, the 2D port's measured ramp) and the ramp along a far shorter loop takes far more revolutions. How Mastercam
  enters such a pass in 3D Area Roughing is NOT DECODED. gen_horizarea (Horizontal Area) 2660 -> 2628 pts: the same code path (innermost
  passes nearer their node); not traced pass by pass.

### 11.27 Entry-helix refusals (queue item 2) - two lifted, one kept (2026-12-10, branch area-link)
- **DropPerHelixRevolution - DECODED (DLL trace), refusal lifted.** HMM_TRACE=180139dc0:O (the default writer FUN_180139dc0, hl l.5113-5120
  for 0x1a69) on l2: 0x1a69 = pi x 0x1a49 (HelixDiameter's value) x tan MaxRampAngle, no cap: D 6 / 3 deg 0.84462 (0x1a49 5.13),
  D 6 / 60 deg 27.9144, D 50 / 60 deg 255.365, D 50 / 85 deg 1685.19 (0x1a49 46.93). = the port's pitch 2 pi r tan(angle); the 50.1 mm
  per revolution refusal is gone (N = (int)(drop / pitch + 1.0) then gives 1 revolution, as FUN_18011a350).
- **The mirrored centre - DECODED, refusal lifted.** FUN_1801ac350 (hk l.18721-18843): the first centre is S + r n, n the start tangent
  turned by the direction flag (param_5); when MeasureInterior2D(C, r + 1) < r - 0.012 it tries S - r n (l.18792-18801) with no other
  change. The direction is linker +0x1061, read by FUN_1801ac1c0 (hk l.18697-18700) into *param_5 before either try and handed to the helix
  FUN_1801af010 unchanged (FUN_1801a9740 hk l.16784-16785, l.16948): the helix on the mirrored centre turns the same way.
- **No start tangent - kept (NOT DECODED).** The tangent is FUN_18027ad40 -> FUN_18027e920 (Ghidra dump, scratch ov7.c): a line piece's
  end - start, an arc's radial turned; FUN_1801ac350 divides by its length or by 1 when it is 0 (l.18767-18770), so a zero tangent puts both
  centres at S. What the helix FUN_1801af010 makes about a centre at its own start, and FUN_18027e920's flags-0 branch for a fragment
  without pieces, are not read: still refused (message names the centre).

### 11.28 Role-5 entry chains in Area Mill (queue item 3) - DECODED and ported (2026-12-10, branch area-link)
- mcmill PrepareChains (decomp/mcmill_hst2d.c l.6150-6159) reads the role-5 chains into this+0x20 and calls FUN_1802b8d50
  (ReadStartHintPointFromChains_NoModify, l.18223-18257): the first chain whose first and last curve are one entity of type 1 (a point) ->
  world_to_2d in the active view -> this+0x38, else (-10000, -10000). The Area worker passes it on (formats/hst2d_entry_decode.md 2.4) to
  LinkStartX / Y, written by the 2D macro when either is not -10000 (mk l.83192-83207). McHmm takes (LinkStartX, LinkStartY) as the first
  pass's reference (FUN_1801c05c0 hk l.33371-33376, 11.14) - the RoundUp is only in the default expression, not applied to a written value.
- Other entry chains in Area Mill: no other use (the Area worker FUN_18029d3e0 takes no S3), only PrepareChainsReview's warnings (ported).
- **Port:** cam2d_area.c am_entry_hint + gen_area_hmm: the hint replaces the RoundUp reference in am_order and am_enter_at; role-5 chains
  are left out of the machining region (they are in their own list in mcmill). hst_input_refused now refuses entry chains only for Core
  Roughing (record 0x1567, its linker 0x1461 is not decoded) and for a tool plane other than Top (world_to_2d: not ported).
- Not DLL-checked with a written LinkStartX (the oracle models have no entry point) - the reference rule is 11.14's (checked 5 / 5).

### 11.29 How McHmm enters a pass below MinProfileRampDiameter (3D Area Roughing's near-point passes, 11.26) - DECODED, DLL-checked; port open
Area Roughing links with the Area Clearance linking plan 0x141d (hst3d_port_plan.md, mk FUN_18007d028), so its entries are 11.16's path.
- A re-entry (FUN_1801aa2a0 hk l.17458-17500) tries the helix (FUN_1801ac1c0, when ProfileRampStyle != 0: +0x11ad) and otherwise calls
  FUN_1801ab9a0 (hk l.18289) -> FUN_1801af630(linker, out, target, from, MinProfileRampDiameter +0x11b4) for the fragment to ramp on; the
  first pass of a level goes through FUN_1801a9740 -> the same FUN_1801af630 (11.16).
- **FUN_1801af630 (decomp/hmm_ramp1.c l.325-869):** the target itself when MeasureCurveDiameter (FUN_1802793e0) >= the minimum. Else:
  1. candidates = the fragments at linker +0x450..+0x458, each scored by the lambda FUN_1801b0190 (Ghidra dump, scratch ov10.c; run through
     FUN_1801b4ff0's parallel_for_each): skipped when it is the target or the fragment linked from; kept only when every fragment before
     it in the list +0x200 is in the done set +0x250 or in the target's toolpath group +0x440 (FUN_180193ab0: the frags of the target's
     CTessToolpath, map +0x48); its point P = FUN_18027a590 (the candidate's point nearest the target's start S), its key d = |P - S|^2,
     its flag = closed (+0x78);
  2. sorted by FUN_1801b4780 = std::list::sort with the merge FUN_1801b4b30 (scratch ov8.c): closed before open, then ascending d (stable);
  3. walked in that order: FUN_1801adee0 (hk l.19820-20025) passes when P = S, or when |P - S| <= plan +0x1118 and the profile link
     FUN_1801acc30 from P to S is made; the first passing candidate with diameter >= the minimum is the ramp fragment; a passing one
     below it goes into a map by diameter (closed and open apart, the first of equal diameters kept);
  4. none at the minimum: the largest-diameter closed one, else the largest open one, else the target itself.
  The chosen closed fragment is rotated to start at P (FUN_180281580), an open one split there (FUN_1802829c0); FUN_180174910 places the
  ramp before that start and FUN_1801aa2a0 kind 4 links P to S (11.16).
- **DLL check** (scratch tiny/t1: FRAME, pockets -60..-10 x -30..30 and 20..34 x -10..4, D 6, MinProfileRampDiameter 6, MaxRampAngle 3):
  the small pocket is cut first; its first pass is the near-point square at (27, -3) (+-0.00022). The DLL ramps 0.1005 -> 0.0005 on that
  pocket's outer pass (the 8 x 8 square, diameter >= 6) from (30.3, 1) to (27, 1) - P, its point nearest S (the middle 3.31 square is
  nearer but below the minimum) - then links (27, 1) -> (27, -3) with arcs and cuts the near-point square, then the middle and outer passes.
  So such a pass gets no ramp of its own.
- **Port: DONE 2026-12-10 (11.31).** Before it both callers ramped on the pass itself or refused: cam2d_area.c (first pass: "the first pass in cutting order
  reaching the minimum", re-entries: SAFE plunge below the minimum) and cam3d_finish.c / cam3d_horiz.c am_ramp (every pass entered from
  above, whatever its size - gen_arearough's 17682 -> 56510 points). Needed for the port: the candidate availability (+0x200 order, +0x250,
  the CTessToolpath grouping - NOT DECODED, 2D treats the op as one toolpath), the 3D macro's MinProfileRampDiameter / ProfileRampStyle /
  LinkMaxStayOnSurface (mk FUN_180075b48 l.89231-89545, from TP +0x2b8 / +0x46b / +0x45c), and the profile link in the 3D generator.
  Horizontal Area links with 0x144c (not this plan).
- **gen_horizarea 2660 -> 2628 pts, pass by pass** (MCAM_HZ_DUMP, old = 7ca13906^ area_mill.c, new = 7ca13906): flat Z -3.5: both passes
  (t 0, 285 / 296 vertices) identical; flat Z 1.0: t 0 (401 vertices) and t 8.522451 (176) identical; the innermost pass t 13.490386 ->
  13.499780 (= 13.5 - m: the exact node radius), still 6 vertices, a sliver whose perimeter goes 2.0238 -> 1.9509 and whose start moves
  (28.00255, 7.50001) -> (27.98764, 7.5). The 32 points are that pass's own entry ramp, cut and the link to it; how they split was not
  counted. Not DLL-checked (linker 0x144c).
- **Tests** (2026-12-10, final code incl. 11.27 / 11.28): arealink, arearough, areacore, finish, waterline, hst3d, horiz_test, buckle
  v10/11/12 equal to oracle_history; op_compare 2 / 26 (gen_arearough 56510, gen_horizarea 2628 - held, not blessed).

### 11.30 The pass positions, start vertices and order from McHmm's own Voronoi chain - PORTED, DLL-checked on the DLL's pocket loops (2026-12-10, branch area-link)
- **What was missing.** The start vertex of a pass and the split order (which chain is +0x48) come from mchmm's Voronoi library, which
  viewer/hmm_voronoi.c already ports record for record (construction, regions, the compact copy with its +0x48 / +0x50 tree, FUN_180557f60
  for one spec, FUN_180555f60 at t = 0 only - Waterline's flat-radius offset). Extended, not rewritten:
  - **hv_passes = FUN_180555f60 at t > 0** (hv l.15127-15295): per loop its t = 0 spec then FUN_180555960 from the vertex node to +0x48; then
    every bottleneck node whose chains in have arrived (state FUN_1805566b0 / FUN_180556c20: r0 / r1 = -1, list, count) runs +0x48, and
    +0x50 when +0x60 is empty. FUN_180555960 (hv l.14870-15123: start radius, bounds min(+0x10, +0x68) / max(+0x70, +0x10), m = min(1/3
    span, RadAvoidBottleneck), the assert bound 0xba, the spec {B, best, t = max(lo + m, g - tau), g, list}); FUN_180555800 /
    FUN_180555490 from their disassembly (180555800-180555957, 180555490-1805557f5: arguments, the stall return g, kinds 3 / 6 return lo,
    min(g, x)); FUN_180554c70 / FUN_180554a20 = loop_sites + the crossing walk, with FUN_1805549c0 for a bottleneck B (was refused).
  - **hv_offset_specs = FUN_180406b00's spec loop for the pass kinds 2-4** (hp l.1999-2050): a spec without prerequisites as the t = 0
    loops (MaxRadius, kind 0x1e / 0x1f), the others kind 0x20 with MaxRadius -1.
- **DLL check 1, the library** (tools/tests/hmm_voronoi_oracle.sh, new modes pass / passc: random cases with a VPASS line, FUN_180555f60
  in the DLL through tools/peloader/hmm_vor.c, disassembly 180555fd9: S1 / E1 in xmm2 / xmm3): seeds 1-3, 1503 specs (B, best, t, g,
  prerequisites) and their offset loops identical, Corner rounding included; every older mode unchanged.
- **The Area Clearance inputs, traced** (HMM_TRACE on l1: FUN_18054a640 / FUN_180555f60 / FUN_180557f60): VorProfileFlatRad 2.7
  (shaft - corner), RadPushUp 0.002 / -Limit 0.02 (the plan defaults; mckernel's 3D macro writes 0.0002 / 0.002 for Waterline), S1 = S =
  MinOffset 1.485, E1 = E = RadExtra 1.215, tau 0, CornerTolerance spec field 0, MaxRadius 0.3 (0.05 D), MinDeviation 0.001, MinRadius
  0.0001, MinArcChordLength 0.00015, param_9 1 (bVar3), copy +0x78 / +0x80 / +0x88 = 2e-5 / 0.0002 / 0.00022. The pocket loops reach
  FUN_18040b6f0 as the weave's (the oracle's model is an STL: the loops are the 0.17 mm weave of the HOLE / ISLAND walls, offset by the
  corner 0.3), so the Area Clearance passes run through exactly Waterline's chain (cam3d_finish.c wlvor_pocket) with the pass kinds 2-4.
- **DLL check 2, the chain on the DLL's loops** (tools/tests/vorpass_oracle.sh: cam_cli vorpass-replay reads the trace's W< loops with
  their keep bytes - each loop from its head node, where FUN_18040b6f0 starts; tr_wloops prints from the head's next - and runs
  wlvor_pocket with WlVor.pass, then am_order with the specs' prerequisites): **start vertex 83 / 83** (l1 22, l1s 22, l2 12, l2s 12,
  l4 15; every pass's first point within 1e-6, the t values bit-equal), **order identical on all five** (l1 22 / 22 - no longer mirrored,
  l1s 22 / 22, l2 12 / 12, l2s 12 / 12, l4 15 / 15). A merge spec waits for every chain that arrived (l1 passes 8 and 15 each wait for
  3 and 7): AreaMillPass.xbelow / nxbelow carry the further prerequisites (NULL / 0 for the grid passes, am_order unchanged for them).
- **Not yet in the generators.** cam2d_area.c / cam3d_finish.c still make their passes with area_mill.c's grid chain (byte-identical,
  as the instruction asked, until the oracles show the change). Missing for the switch: our own pocket loops as McHmm sees them - 3D
  Area Roughing: the weave (cam3d_rough.c c3_slice with c3_weave_pk, as gen_waterline) and the angle-filter keep bytes (wl_angle_keep);
  2D Area Mill: what mcmill_hst2d hands McHmm for the chains (if it is a weave of an extrusion as the oracle's STL, the same path) - NOT
  DECODED; and PosContactOnly (writer +0x114) for this plan - not traced (no effect on the starts on these models).

### 11.31 The ramp fragment (FUN_1801af630, 11.29) - PORTED in 2D and 3D, DLL-checked in 2D (2026-12-10, 1e4173a1 / e7f6123d)
- area_mill.c **area_mill_ramp_pick** (shared): the target when its MeasureCurveDiameter reaches the minimum; else the candidates other than
  the target and the pass linked from, P = the nearest point to S, stable sort by |P - S|^2 (closed passes only here), the walk with
  FUN_1801adee0's test (P = S, or |P - S| <= LinkMaxStayOnSurface and the profile link P -> S is made: cam2d_area.c am_pick_link builds
  am_profile_link into a scratch buffer), the first passing one at the minimum, else the largest-diameter passing one, else the target.
  The candidate filter (every fragment before it in +0x200 done or in the target's group +0x440) is taken as always true: the group = the
  op's passes (2D) / the level's passes (3D, [inference], NOT DECODED).
- **2D** (cam2d_area.c): the first pass's ramp fragment and every re-entry go through it; a ramp on another pass is rotated to start at
  P and followed by the kind-4 profile link P -> S (FUN_1801aa2a0; a failed link: the straight move, SAFE as before).
- **3D** (cam3d_finish.c gen_arearough): the same, with FUN_180075b48's settings: MinProfileRampDiameter = TP+0x2b8 (record 0x1340) when
  above the system tolerance else 6 mm / 0.3 in (mk l.89521-89548); LinkMaxStayOnSurface from the gap radio 0x16cd / 0x1308 / 0x1310
  (mk l.89207-89231, as Waterline); ProfileLinkRadius = MinOffset / 4 when <= 0.5 mm / 0.019685 in (mk l.89600-89611) else the plan
  default max(0.5 mm, MinOffset / 4) (11 item 2). Record offsets by the block shift TP = record - 0x1088 [inferred, like its anchors
  0x1328 / 0x1330 / 0x1338 = TP+0x2a0 / +0x2a8 / +0x2b0].
- **DLL check** (arealink-check "ramp fragments", the pass picked and the ramp's end on the DLL's own passes and moves): **26 / 26** over
  l1 / l1s / l2 / l2s / l4 x PLR 0.37125 / 1.2 (18 on the target itself, 8 on another pass), + tiny/t1 2 / 2.
- **Goldens (held):** gen_arearough 17682 (golden) -> 10959 pts: on levels -0.975 / -2.975 the four 3-point near-point passes (diameter
  0.006-0.010) now ramp on the level's 33.2-diameter outer pass from its point nearest S (about 5.1 away) and link to S, instead of a
  spiral of many turns on the pass itself (56510 at 7ca13906); the 0.97-diameter pass ramps on itself (no linkable candidate);
  passes at or above the minimum unchanged (MCAM_AR_RAMPDUMP lists every ramp). gen_horizarea 2660 -> 2628: unchanged by this (11.29;
  Horizontal Area links with 0x144c).

### 11.32 The helix about a centre at its start (zero start tangent) - partly decoded, still refused (2026-12-10)
- FUN_1801af010 (hk l.20651) hands the helix record to FUN_18011a350 (hwd l.6537-6700) with start P, end Q, centre C, radius r (the
  record's own, not |P - C|), the direction and the drop per turn. With C = P = Q both angles are atan2(0, 0) = 0, the sweep is 0, so
  N = (int)(drop / pitch + 1) whole turns (at least 1 for a drop >= 0) and 3N + 1 arc pieces at radius r about P: the first
  from P itself (the centre) to the circle, the last back from the circle to P.
- FUN_18027e920 (scratch ov7.c): a line piece gives end - start, an arc its radial turned, a piece of neither kind (1, 1); its param_4
  branch (FUN_180280bb0 / FUN_18002d030 / FUN_180280990, frag +0x160) returns (0, 0) - when that happens is not read.
- NOT DECODED: how the pass writer (FUN_1801195f0 and its flush) treats an arc that starts at its centre, and which fragments give the
  zero tangent; no DLL case reaches it (our passes: a pass whose first two points coincide). Kept refused, message unchanged.

### 11.33 Our pocket loops against the DLL's (item (g), step 1) - loops DONE to 2.5e-11, chain on them tie-limited; generators NOT switched (2026-12-10)
- **Where the 2D Area Clearance loops come from.** tools/hmm_area_oracle.py runs mckernel's 2D HST macro (FUN_18006bd90 mode 1): McHmm loads an
  STL of the part (Database Loader 0x1421), and the Area Clearance passes plan 0x1435 slices it with the Z-profile weave at the level. So its
  pocket loops at FUN_18040b6f0 are the same weave loops as Waterline's (cam3d_rough.c c3_slice with c3_weave_pk, the boundary fill, wv_loops),
  with the tool's ball (corner 0.3) and VorProfileFlatRad 2.7 left to the Voronoi offset. In Mastercam the STL is written by FUN_1801b4b80
  (its Z values and the arc tessellation are NOT DECODED, 4), so the 2D generator cannot build McHmm's model yet; on the oracle's models the STL
  is the harness's own.
- **Parameters, traced and cited.** PosContactOnly = false: FUN_180303660's default for plan 0x1435 (hst3d_port_plan.md 7; the 2D macro does
  not write it). The W> trace agrees: the fill's outline at the box + 2.7 = BoundaryOutwardsOffsetRad without the PosContactOnly term
  (FUN_180310790), and the fibre range at the box + 3.8695 = MachWeaveResolution 0.16953 + 2.7 + 1.0. The constraint box = the FRAME, the
  Bounding Box plan 0x1425 on the STL with no OffsetDistance written (traced). WeaveSubdivision off (2.7 >= 1.5 x 0.1695; traced b1001 0).
  Default contact window (traced win -0.1 / 1.1).
- **Check 1, the loops** (tools/tests/areaweave_oracle.sh: cam_cli areaweave + areaweave_cmp.py; models l1 / l1s / l2 / l2s / l4 and the new
  asymmetric a1 / a4, tools/tests/arealink_asym): **every pocket, every loop, every vertex count identical** (2 pockets per model;
  10260 / 12004 / 9344 / 9548 / 11012 / 10234 / 10128 vertices), positions within **2.5e-11**, keep bytes **identical**, each loop starting at
  the DLL's head node. Contact words differ on the walls only: the DLL gives layer 1 (the cylinder band, 0x02000000) where ours gives the ball
  at its equator (0x01ffffff). FUN_180128800 runs the bands before the ball and a tie keeps the first. This does not change a keep byte here,
  but it would with contact angle limits.
- **Check 2, the chain on our loops** (areaweave_splice.py puts our loops into the trace; vorpass-replay): on the DLL's loops 116 / 116 starts
  and 7 / 7 orders identical. On ours: start vertex l1 8 / 22, l1s 0 / 22, l2 0 / 12, l2s 0 / 12, l4 4 / 15, a1 6 / 21, a4 11 / 12; order
  identical on l2 / l2s / a4 only. Every miss is a mirror tie: a rectangle is symmetric about its own axes, so McHmm's start vertex and split
  order are decided by the last bits of the vertices. l2's starts are (0, -y) in the DLL and (0, +y) in ours; a1's passes 14-19 are mirrored
  about x = 36.5, and passes 8-13 match. The DLL's wall vertices are not the exact offsets: -60.300000000000004 and -59.70000000000064 where ours
  gives -60.3 / -59.7. They come from the band facet contact FUN_1801275c0 (wd l.15836: the triangle cut by the band plane (FUN_1801273f0),
  then a quadratic in the fibre frame), and the fill's corner arcs differ by 1e-12 as well.
- **What is needed for exact passes:** the weave drop float for float. That means FUN_180128800 (wd l.16379) with its band functions
  FUN_180125dd0 (vertex) / FUN_180126340 (edge) / FUN_1801275c0 + FUN_1801273f0 (facet) / FUN_180126b10, the ball functions FUN_180126130 /
  FUN_180126e90 / FUN_180127d50, the caller's fibre frame and the profile table (+0x88 +0x40: (radius, z) per band), and the fill arcs of
  FUN_18012bf60. Our push_tri is a closed form of the same contacts (ball below the centre, cylinder above), equal to about 1e-11 and not
  bit-equal. NOT PORTED yet.
- **Generators: not switched.** cam2d_area.c needs FUN_1801b4b80's STL (NOT DECODED). cam3d_finish.c gen_arearough could take Waterline's
  path (weave pockets + wlvor_pocket with the pass kinds), but until the drop is bit-exact its starts would follow our ties, not the DLL's,
  on any axis-symmetric pocket. The grid chain stays, byte-identical. Open: (g1) the bit-exact drop; (g2) FUN_1801b4b80; (g3) the switch,
  once (g1) gives the DLL's starts.
- **Handoff (2026-12-10, context limit).** Next: (g1) port the drop float for float. Start from wd l.16379 FUN_180128800, keep push_tri as the
  fallback, and check with areaweave_oracle.sh: the target is loops bit-equal (max gap 0) and then starts 116 / 116 on our loops. The
  harnesses are cam_cli areaweave (cam3d_finish.c cam_area_weave), areaweave_cmp.py and areaweave_splice.py. (h), the zero-tangent helix
  (11.32), is unchanged this round: it still needs a DLL case that reaches FUN_18011a350 with C = P, and FUN_1801195f0's arc-from-centre
  branch read from the disassembly.

### 11.34 The weave drop float for float (item (g1), part 1) - DONE, DLL-checked; the chain on our loops = the DLL's (2026-12-10, branch area-link)
- **Port** (viewer/hmm_weavedrop.h, header-only: cam3d_rough.c and the peloader harness include it). FUN_180128800 (wd l.16375; the call order
  and arguments from dis 180128800-180128afa - the callees keep rcx / rdx / r8, so Ghidra lost several arguments): the profile table searched for
  the first point above the triangle's z max; from that band down to band 1: stop when z min is above the band's top; the band's vertices
  FUN_180125dd0 and edges FUN_180126340 (P Q, P R, Q R) unless the band has zero height (FUN_1800082c0 = exact equality, dis 1800082c0); then,
  except at band 1 of a ball (type 3), when z min is at or below the band's bottom, the rim of the point below: the edges through it FUN_180126b10
  and the facet's cut FUN_1801275c0 (+ FUN_1801273f0: the cut points of (P, Q), (P, R), (Q, R), dis 1801275c0-18012773f); finally (no stop, a
  ball, z min <= R) the ball FUN_180126130 / FUN_180126e90 / FUN_180127d50. Each function transcribed with the DLL's operand order. FUN_180125b70
  (wd l.15072) + FUN_180253420 (tb2 l.2056, the word; the direction code at +0 not ported): the ends clipped to the set's extent and their words.
- **DLL check** (tools/peloader: `peloader mchmm.dll --hmmvor --drop N SEED`, hmm_vor.c drop_test: the DLL's FUN_180128800 and FUN_180125b70 on
  random triangles - free, on a 0.1 grid, walls across / along the fibre, horizontal and vertical edges - with 4 profiles: the weave's {(R, R)}
  ball, a 3-point ball with and without the last-band flag, a 4-point non-ball): seeds 1-4, **3 280 000 triangles, the 0x88-byte accumulator
  and both ends / words bit-identical, 0 differences** (2 616 000 hits).
- **The fibre push** (cam3d_rough.c c3_weave_drop, used when c3_weave_exact): FUN_1801295b0 (h = z max - z weave; r = FUN_18013fff0 hst3d_grid.c
  l.4060 for the table {(R, R)}, flat 0) and FUN_180130b40 (set +0x10 then +0x58; the fibres of FUN_1801314e0 (wd, ported as wv_frange) over
  [min - (r + 0.003), r + 0.003 + max]; d, r r - d d >= 0; the covered test (dis 180130c86-180130cda: the first interval ending at or after
  s + the along max starting at or before the along min - s); the triangle in the fibre frame (along, across - position, z - z weave); the union
  when lo < hi, wd l.23090). The fibres are built with the fill first (as FUN_18012bf60 runs before the model) and handed to wv_loops (wv_pre).
  Not ported (not reached by the oracle): FUN_1801295b0's cull against the weave box +0x168..+0x180 and the work-plane transform.
- **Check** (areaweave_oracle.sh, cam_cli areaweave now with c3_weave_exact; MCAM_AW_OLDDROP=1 gives the old push_tri): every inner loop
  (islands, holes) bit-identical (gap 0); the pocket's outer loop differs only on the boundary fill's corner arcs (up to 2.5e-11: wv_fill is a
  closed form of FUN_180289d90, not float for float - part 2). **The Voronoi chain on our loops: start vertex 116 / 116 (l1 22, l1s 22, l2 12,
  l2s 12, l4 15, a1 21, a4 12), order identical 7 / 7** (was 29 / 116, 3 / 7): the mirror ties are now decided as in the DLL. Words differ on
  20 fill / wall vertices (keep bytes identical).
- **Waterline unchanged**: gen_waterline keeps push_tri (c3_weave_exact is set only by cam_area_weave), byte-identical.

### 11.35 FUN_1801b4b80, the model writer of the 2D chain (item (g2)) - the triangle layout DECODED; the layers' Z NOT DECODED (2026-12-10)
mm = decomp/mcmill_all.c; dis = objdump -d of ~/mastercam-re/files/mcmill.dll (scratch). The Z arguments Ghidra dropped (4 above) are read from dis.
- **Signature** (dis 1801b4b80-1801b5340; the call sites 1802a25b4-1802a25e7 and 1802a27c0-1802a27fa): FUN_1801b4b80(int *surface_no, polygon,
  FILE *, double *area, double a5, double a6, double a7) with a5 = xmm14 = 0.0 (zeroed at 1802a1783, never written after), a6 = xmm15 (below),
  a7 = 50.0 (the constant at 0x18031b130). s = 25.4 for inch, else 1.0 (the constants 0x18030a810 / 0x18030a840 into xmm13 / [rsp+0x68]).
- **The triangles** (text, "%f %f %f %f %f %f %f %f %f\n", so every coordinate rounded to 6 decimals; "Surface %d\n" before the first):
  top face: each TessellatePolygon triangle (i, j, k) as (s x_i, s y_i, T), (s x_j, s y_j, T), (s x_k, s y_k, T), T = s a5 + a6 (dis 1801b4ed6-
  1801b4ee9, 1801b5040-1801b5098); its area (Heron, 0.5 (a + b + c), the constant at 0x18030a800) summed into *area; each polygon edge
  (P = vertex i - 1, Q = vertex i, the last edge back to vertex 0) as two wall triangles (P, T), (Q, T), (P, B) and (P, B), (Q, B), (Q, T),
  B = (s a5 - a7) + a6 (dis 1801b5196-1801b5240). So each layer is a 50-unit-high extrusion of its polygon whose top is at a6.
- **NOT DECODED** (next): a6 per layer - xmm15 is set at 1802a1c03 (= xmm12), 1802a1c22 / 1802a1cb5 (= 0.0 under the flags [rbp-0x7e] /
  [rbp-0x7b] / the layer index = r15w and a tolerance test against [rbp+0x88]), 1802a1cd2 (the constant 1e-12 at 0x18030f380) and 1802a2225
  ([rbp-0x30]); which polygons are the layers (S+0x90 / S+0xa0, 4 "Layers written per pass", the CHST2DBase slots 2-6); the frame polygon
  FUN_1801b28c0 (mm l.301692) of the last layer; TessellatePolygon's triangle order (an import; only the top faces use it, which are horizontal
  and lie above the weave plane, so they reach the weave through their edges only). Until these are read, cam2d_area.c cannot build McHmm's model
  and the 2D generator keeps the grid chain.

### 11.36 The boundary fill float for float (item (g1), part 2) - mostly DONE; correction to 11.34; HANDOFF (2026-12-10, branch area-link)
- **Correction to 11.34**: "every inner loop bit-identical" held on l2 / l2s only. On l1 / l1s / l4 / a1 / a4, 1-7 wall vertices per model
  (20 of 72530) still differ by up to 4.4e-13, with the DLL's band word 0x02000000 where ours is the ball at its equator 0x01ffffff - from the
  drop input, not the fill (below). The chain results of 11.34 stand.
- **Port** (viewer/hmm_weavefill.h, used by wv_fill only when c3_weave_exact - Waterline keeps the closed form): FUN_180289390 (the fibre's
  extension s and P1' = s d + P0; a zero-length fibre takes s = 1.0), FUN_180056040 + FUN_180055b50 (the range within r of a segment, both
  square-end flag branches; dis 180055e8c / 180055f36: the disc at A first, then B), FUN_180057040 + FUN_18000b4e0 (the crossing and its t),
  FUN_180289d90's element box (P0 / P1' +- 1.1 r) and FUN_18028a970's call order (the r range when r != 0, the crossing when |P1' - P0| != 0),
  FUN_180131810's t -> (1 - t) lo + hi t (dis 180131a1f-180131a58: the equality test compares the extent's lo and hi). Ghidra dumps: scratch.
- **DLL check** (`peloader mchmm.dll --hmmvor --fill N SEED`, hmm_vor.c fill_test: FUN_180289390, FUN_180055b50 flag 0 / 1, FUN_180057040 with its
  vector entry, random and 0.1-grid / axis-parallel segments): seeds 1-3, 900 000 cases, 0 differences. --drop unchanged (80 000 / 80 000).
- **areaweave_oracle.sh**: the pockets' outer loops now gap 0 on every model; max gap l1 2.3e-14, l1s 1.6e-14, **l2 0, l2s 0**, l4 1.9e-13,
  a1 2.8e-14, a4 4.4e-13 (was up to 2.5e-11); keep bytes identical; the chain on our loops starts 116 / 116, orders 7 / 7.
- **NOT DECODED / not ported**: FUN_180289520's mode-1 combine (ours: the union of the inside ranges and the r ranges - the same endpoints here;
  its rule for touching ranges not read); FUN_18023ada0's grid walk order (not needed: union + sorted crossings); the collection's +0x128 square
  ends (taken 0, as before; the flag-1 branch is ported and DLL-checked but not called); FUN_18028ab70 arcs (the boundary is lines here).
- **HANDOFF - next steps** (context limit):
  1. (g1) the last 20 wall vertices (<= 4.4e-13): ruled out - the triangle's vertex order (3 rotations + a swap) and the covered test. Candidates:
     the triangles as McHmm's STL loader (Database Loader 0x1421) stores them (float -> double, order, dropped degenerates), FUN_1801295b0's
     weave-box cull (+0x168..+0x180, not ported), the consistency rounds FUN_180130300 moving an end. Find one vertex (areaweave_cmp words
     differ), dump that fibre in the DLL (peloader HMM_WFIB) and in ours (MCAM_WL_FIBDUMP) and compare per triangle.
  2. (g2) 11.35: a6 per layer (dis 1802a1c03 / 1c22 / 1cb5 / 1cd2 / 2225 in FUN_1802a1670), the layer polygons (S+0x90 / S+0xa0), the frame
     FUN_1801b28c0, TessellatePolygon. Then cam2d_area.c writes the model as 6-decimal text values, slices it with c3_weave_exact.
  3. (g3) NOT STARTED. gen_arearough (cam3d_finish.c l.2337-2350): replace area_mill_passes on the cl_bool region by the weave pockets
     (c3_weave_mc + c3_weave_exact + c3_weave_pk + c3_weave_fill as cam_area_weave does; keep bytes from wl_angle_keep) and wlvor_pocket
     with WlVor.pass (the pass kinds 2-4 parameters as cam_vorpass_replay passes them: S1 = S = MinOffset, E1 = E = RadExtra, MaxRadius 0.05 D,
     RadPushUp 0.002 / Limit 0.02, prec 0.0002, rab 0.00022; 11.30), then the AreaMillPasses with xbelow / nxbelow for am_order as in
     cam_vorpass_replay. The Core / Horizontal paths share the chain only where they call area_mill_passes. Run op_compare (gen_arearough,
     sx4_gen_arearough, gen_horizarea) and report every moved golden - do not bless. cam2d_area.c waits for (g2).
  4. (h) unchanged (11.32): FUN_18011a350 with C = P needs a DLL case; FUN_1801195f0's arc-from-centre branch from dis. Refused, NOT DECODED.

### 11.37 The last wall vertices: McHmm's STL loader decides the triangles' order (item (g1), part 3) - DONE, DLL-checked; gap 0 on all 7 models (2026-12-10, branch area-link)
Ghidra DecompAt dumps (ghidra_hmm, scratch, not kept) of the functions named; dis = objdump -d of mchmm.dll; bh = decomp/hst3d_boxset.c.
- **Cause** (traced, a4 fibre 565 of set +0x58: HMM_WFIB vs MCAM_WL_FIBDUMP + a per-triangle dump): the interval end -21.884134448796342 (DLL, band
  word 0x02000000) vs ...313 (ours, ball 0x01ffffff) comes from two triangles of the same wall: ours dropped the one touching the ball first; the DLL
  drops the other first, and the second is then skipped by FUN_180130b40's covered test (11.34). HMM_TRACE=1801295b0:v (the triangle the weave gets)
  shows McHmm's triangles are the STL's, but welded, reoriented, in runs reversed and with rotated vertices: not the file order. So the 11.36
  candidates were the right family (the loader's storage); the weave-box cull and FUN_180130300 are not involved.
- **Decoded** (viewer/hmm_stlmesh.h, the head comment cites each step): the Database Loader (FUN_1803446b0, file type 3 -> FUN_180346650 ->
  FUN_1804566f0 -> FUN_180456b90 / 180456ce0 / 180456e10 / 180457010) reads each number with McHmm's own parser FUN_180110480 (digits summed as
  doubles, fraction / FUN_1802e6740 10^n - its table at 18074b9b0 read from the DLL - then int + frac, exponent marks D E d e from CSTLRecordPtr's
  vftable slot 3), not strtod ("2.75674" -> 2.7567399999999997). The parallel_for lambda (FUN_180458670 -> 180458b10) makes one CTessRawSurface per
  solid by FUN_1804e7360 -> FUN_1804e7ad0: weld by sorting the vertex records (exact ==), degenerate (0) / duplicate (1) / non-manifold (6) triangles,
  neighbours from the sorted edge list, orientation by a stack walk from each unvisited triangle in file order (3 kept, 4 flipped, 5 mixed), then
  the strip / fan encoder FUN_18005e080 / 18005e150 / 18005e5a0 (all six vertex orders tried, flag +0x20 = 1) with 5 / 6 triangles as fresh vertex
  copies at the end. The weave reads the encoded stream through FUN_1801fcfe0 (bh l.13774: type 1 (i-2 i-1 i), strip (i-2 i-1 i) / (i-1 i-2 i) by
  parity, fan (first i-1 i)) and FUN_180208330's parallel_for (FUN_18021d090 -> FUN_18021dd50 -> FUN_1801295b0; RefsTo chain). All four sorts are
  MSVC's std::sort (dis 18047a0a0 / 18047a1e0 / 18047a820 / 18047aca0 / 18047ab60 / 18047a900 / 18047aab0 and the vertex / triangle twins
  1804e99b0 / 1804eaa00 / 1804e9af0 / 1804eaf50), ported as hsm_sort: being unstable, it decides which duplicate survives and which fins become 6.
- **DLL check** (tools/tests/stlmesh_oracle.sh, new: cam_cli stlmesh vs every FUN_1801295b0 call, per Z level): the 7 Area Clearance models and 60
  random meshes of tools/tests/stlmesh_rand.py (6-decimal coordinates, random diagonals / flips / rotations / order, degenerates, duplicates
  reversed or not, non-manifold fins, Moebius strips): **67 / 67 identical, 3880 triangles** (all three vertices, %.17g). Before the parser and the
  sort port: 12 / 30 random meshes differed.
- **areaweave_oracle.sh** (cam_cli areaweave now reads the STL through hmm_stlmesh.h; MCAM_AW_OLDDROP=1 keeps the old reader and push_tri):
  **every loop of every model identical: max gap 0, words differ 0, keep differ 0** (l1 4 / 4, l1s 4 / 4, l2 3 / 3, l2s 3 / 3, l4 4 / 4, a1 4 / 4,
  a4 4 / 4; was 20 wall vertices <= 4.4e-13); the chain on our loops: starts 116 / 116, orders 7 / 7. (g1) is DONE.
- **Note on Mastercam itself**: FUN_180208330 is a TBB parallel_for. Under the harness (one thread) the triangles run in stream order; with several
  threads the order - and through the covered test the last bits of a wall vertex - can vary from run to run in Mastercam too. We follow the
  sequential order (the DLL oracle's).
- **NOT DECODED** (refused by hsm_read): binary STL (FUN_180456440 / FUN_180457340), several solids in one file (one surface each; their order at the
  weave not read), more than 0x177000 vertex records (FUN_1804e7360's chunks). FUN_180289520's mode-1 combine (11.36) stays unread: with the
  triangles in McHmm's order nothing depends on it in the 7 models.
- Waterline unchanged (gen_waterline keeps c3_mesh_stl / push_tri; hmm_stlmesh.h is used only on the c3_weave_exact path of cam_area_weave).

### 11.38 FUN_1801b4b80's model reaches McHmm as a .raw file (item (g2)) - the loader DECODED by DLL oracle; the layers' Z and polygons still NOT DECODED (2026-12-10, branch area-link)
mm = decomp/mcmill_all.c (FUN_1802a1670 = mm l.458963-460300).
- **What FUN_1802a1670 writes**: FUN_1801b4b80's text goes to `tmpCoreMill<s>.raw` (mm l.459263-459301: fopen "wb"; a second pass reopens it "rb+" and
  appends, l.459711); the layers come from `areaclear2b<s>.tmp` (l.459275): per record an int count, a double Z (local_5d70) and count 0x60-byte
  entities ('L' line / 'A' arc at +0x21); each arc tessellated into n = ceil(sweep / (2 acos((r - param_8) / r))) chords by a running angle
  (sin / cos per step, the last point the arc's end), consecutive points within tol_exref merged and the closing point dropped (l.459552-459588);
  the last record (sVar27 == count) also gets the frame FUN_1801b28c0 (its size + 2 x the frame margin from FUN_1802a9b70) and the FUN_1801ae0e0 /
  FUN_1801afbb0 writers under the param_9 / param_10 sign cases (walls of tapered / sloped cases - NOT READ). Each FUN_1801b4b80 call is one
  "Surface n" block (local_5e58 counts them).
- **How McHmm reads it** (DLL oracle, tools/hmm_area_oracle.py --stl FILE.raw now keeps the extension): the Database Loader takes ".raw" as file type 7
  (FUN_1803470b0 -> FUN_180454cd0 / FUN_180454e70, HMM_TRACE: case 7, not the STL case 3) and builds **each Surface block** with the same
  FUN_1804e7360 -> FUN_1804e7ad0 as the STL (11.37); the blocks reach the weave **in file order**; the numbers read as McHmm's FUN_180110480 (a %f file
  with 28 values where that parser and strtod differ: the DLL agrees with the parser). Ported: hmm_stlmesh.h hsm_read_raw + hsm_build_raw (cam_cli
  stlmesh FILE.raw); stlmesh_oracle.sh now also runs 15 two-block .raw models: **82 / 82 identical, 5553 triangles**.
- **Still NOT DECODED for (g2)**: the areaclear2b records' producer (which chains / Z each layer gets), a6 (xmm15) per layer (dis 1802a1c03 / 1c22 /
  1cb5 / 1cd2 / 2225, 11.35), FUN_1801b28c0's frame polygon, FUN_1801ae0e0 / FUN_1801afbb0, the second (rb+) pass's layers (Z 50 / 0 / -25 by
  local_5e73 / local_5e76, l.459733-459740), TessellatePolygon's triangle order (an import: the top faces' triangles now matter, since the strip
  encoder orders every triangle of a block, 11.37). So cam2d_area.c still cannot write McHmm's model and keeps the grid chain.
- **Handoff (2026-12-10, context limit)**: (g1) DONE (11.37, f168de8d); (g2) partly done (this section, dd351ac9). Next, in order:
  1. (g2) rest: objdump mcmill.dll 1802a1c00-1802a2260 for xmm15 (a6) per layer; the producer of areaclear2b*.tmp (grep "areaclear2b" in
     decomp/mcmill_all.c); FUN_1801b28c0 (mm l.301692); FUN_1801ae0e0 / FUN_1801afbb0; the rb+ pass from mm l.459711; TessellatePolygon's import.
  2. (g3) gen_arearough (cam3d_finish.c l.2263+): replace c3_slice + area_mill_passes per level with the weave as cam_area_weave sets it up
     (c3_weave_mc / c3_weave_pk, hmm_stlmesh for the triangle order) and wlvor_pocket per pocket as gen_waterline does (l.1980-2010; WlVor
     setup l.1893-1925, the pass-kind params V.pass / S1 / E1 / tau1 / S / E / tau2 per 11.36 step 3, read from vorpass_oracle.sh's eva lines).
     Report moved goldens; do not bless. cam2d_area.c waits on (g2).
  3. (h) zero-tangent helix: DLL case with FUN_18011a350 C = P, read FUN_1801195f0's arc-from-centre branch.
  4. The final suite (areaweave, vorpass, arealink, arearough, areacore, waterline, hst3d oracles, horiz_test, op_compare on Area Mill /
     Horizontal / Waterline) against the last oracle_history.tsv rows.

### 11.39 The 2D model writer complete (item (g2)) - layer Z, frame, TessellatePolygon DECODED and DLL-checked; the layers' contents still NOT DECODED (2026-12-10, branch area-link)
mm = decomp/mcmill_all.c; dis = objdump -d -M intel of mcmill.dll / mccore.dll (scratch); Ghidra DecompAt dumps of mccore 180575600 / 180592030 /
180592ce0 / 180592f60 / 18058aea0 / 180599690 / 1805999f0 (scratch; wrong on 18058aea0 / 180592f60 / 180599690 - those read from dis only).
- **Who writes areaclear2b*.tmp**: CHST2DStandard vtable[1] FUN_18029d3e0 (mm l.455934; dis 18029d543-18029d642) through FUN_1802bc670 (mm l.476886,
  the record format of 4): for each bound of S+0xa0 Z = S+0x70 ? in40 + bound Z : 2 S+0x68 + in38, written when Z > in38 + S+0x68; then S+0x90 at
  in38, last (section 4 confirmed from dis). FUN_1802a5ca0 (mm l.461577) renames the file the work item wrote (+0x28) to areaclear2b<s>.tmp and runs
  FUN_1802a1670 on it. What S+0x90 / S+0xa0 hold (CHST2DBase slots 2-6, PackageSomething) stays NOT DECODED.
- **a6 (xmm15) per layer** (FUN_1802a1670, dis 1802a1bfc-1802a1cb5; r15w = param_2 the layer count, di = the 1-based layer index, [rbp-0x7e] =
  param_3 horizontal, [rbp-0x7b] = param_4, xmm7 = param_15 the floor Z, [rbp+0x88] = the layer's Z): **a6 = 50.0** (0x18031b130), except **0.0**
  (xmm14) for the last layer when !param_3 && param_4 (1c0d-1c26), and, with param_14, for a layer whose Z < floor + tol: the last layer of a
  horizontal pass, or any layer of a horizontal pass with Z > floor - tol (1c4a-1cb5); other layers below floor + tol under param_14 are skipped
  ([rbp-0x7d] = 1, 1c8b; 25f4 -> 27c9). xmm15 is borrowed as 1e-12 in the entity loop (1cd2) and restored from [rbp-0x30] (2225). a5 = xmm14 = 0.0,
  a7 = 50.0. So every layer is a 50-high extrusion with its top at 50 (or 0): the layers' own Z never reaches the model - it only selects / skips.
- **The order of the writes** (dis 1802a238f-1802a27fa): a non-last layer: FUN_1801b4b80(polygon, 0, a6, 50) when it has > 2 points (27cd-27fa). The
  last layer (di == r15w), when !param_4 && !param_3: the overall box FUN_1802a9b70 (254a), margin = xmm6 + 2 max(w, h) (2554-2584; xmm6 = 50.0
  metric / 1.968503937007874 inch (17c1-17d4) + |param_11| (section 4)), FUN_1801b28c0(polygon, frame, margin) (259a), FUN_1801b4b80(frame piece a)
  if > 2 points (25a7-25e7) with an extra surface-number increment (25ec), then FUN_1801b4b80 on rbp+0x10 - which FUN_1801b28c0 has replaced by
  piece b (2729 -> 27cd). With param_4 or param_3 the last layer is written as it is (27b5 -> 27cd).
- **FUN_1801ae0e0 / FUN_1801afbb0 are not reached**: they run only when param_9 / param_10 (WI+0x80 / +0x88) are not both within -0.5 tol
  (0x18030dba8 = -0.5): dis 1802a23b2-1802a23dd (last layer) and 1802a25fe-1802a263f (others) take the plain path when |p9 - p10| < tol and p9, p10
  >= -0.5 tol, and FUN_18029d3e0 sets both to 0 (mm l.456098-456100). Their bodies stay unread (not needed). **The rb+ second pass** (mm l.459699-459711)
  runs only when param_11 > tol; param_11 = WI+0x90 = 0 (l.456100): not reached either.
- **FUN_1801b28c0, the frame** (mm l.301694-302040): the polygon is cut at its lowest vertex (first strict minimum of y) and its highest (first strict
  maximum); piece a = P[lo .. hi] + (P[hi].x, ymax + m), two far box corners, (P[lo].x, ymin - m); piece b = P[hi .. lo] + (P[lo].x, ymin - m), the
  other side's corners, (P[hi].x, ymax + m). The side: d1 = to the previous vertex, d2 = to the next vertex of a different y, both normalised;
  d2.y d1.x - d2.x d1.y <= 0 -> piece a goes round x max. Together the pieces are the box with the region as its hole.
- **TessellatePolygon** (mccore 180575600 -> FUN_180592030 with one contour {0, n - 1}, identity indices, room for n triangles): an ear clipper.
  A B C = three consecutive live vertices; cross = (C - B).x (A - B).y - (A - B).x (C - B).y; an ear when cross > 0 and no live vertex from C + 1 to
  A - 1 is inside or on the triangle - FUN_180592f60 with FUN_18058aea0 (a crossing-count point-in-polygon with tolerances 9.9e-11 / 9.801e-11 that
  skips the runs of vertices outside the point's box, so it is ported branch for branch); a cut writes (A, B, C), kills B and continues with
  A = C; a miss moves A B C one on. After a sweep without a cut: first the boundary test is relaxed (a point on the ear's boundary blocks only when
  its neighbours cross the ear: FUN_180599690 - which normalises the same edge twice, its 3rd argument unread - and FUN_1805999f0), then collinear
  ears (|cross| < 1e-6, B on A C by FUN_180592ce0) are allowed, then it stops. A cw polygon gets no triangle. FUN_1801b4b80 makes the copy ccw first
  (its turn test at the lowest vertex, 11.35), but writes the walls from the original order.
- **Port**: viewer/mc_rawmodel.h (header-only; mcr_pip / mcr_onseg / mcr_side / mcr_ang / mcr_blocked / mcr_tess / mcr_frame / mcr_layer, every
  rule cited to its dis address). FUN_1801b4b80's nine values per line: top (s x_i, s y_i, T) x 3 per triangle (i, j, k), T = s a5 + a6; walls per
  edge P = orig[i - 1], Q = orig[i] (wrapping): (P T, Q T, P B), (P B, Q B, Q T), B = (s a5 - a7) + a6 (dis 1801b4ea4-1801b5264); the Heron area.
- **DLL check** (tools/tests/rawmodel_oracle.sh, new; `peloader mccore.dll --rawm CASE`, tools/peloader/mcmill_raw.c): mcmill.dll's FUN_1801b4b80 /
  FUN_1801b28c0 and mccore.dll's TessellatePolygon called in the process on the same polygons as the port; mcmill's fprintf answered by the harness
  so the doubles handed to "%f" are compared bit for bit (the %f text itself is MSVCR120's, ported and checked as ifk_msvc_f, interfacial.md 12.5).
  Fixed cases + 3 x 3000 random polygons (star, 0.1-grid ties, rectangles with points on the edges, arc chords, combs, pinched, keyhole; both
  orientations, rotated; metric and inch): **9002 tessellations (94059 triangles), 9002 frames, 9003 layers - 0 differences**; the relaxed sweeps ran
  16370 / 6115 times, the relaxed boundary test 13069 times, collinear ears 14496 times.
- **Still NOT DECODED for the 2D generator**: the bounds S+0x90 / S+0xa0 (which offset chains and islands become layers at each depth - PackageSomething,
  CHST2DBase slots 2-6), param_4 (S+0x88 = process +1, whose setter is NOT DECODED, section 1), and the Z the Area Clearance passes plan slices this
  model at (McHmm's Detect Top Surfaces 0x1423 on tops at 50 / 0). So cam2d_area.c still cannot build Mastercam's model: it keeps the grid chain
  (11.40 below / (g3)).

### 11.40 Generators switched where the chain's inputs are ours (g3), and the helix about its own start (h) (2026-12-10, branch area-link)
- **HST Area Roughing (gen_arearough, Area Clearance) now runs McHmm's own pass chain**: per level the weave of the Area Clearance plan 0x1435 (the
  same Z-profile weave as Waterline: c3_slice with c3_weave_mc / c3_weave_exact, boundary fill = the constraint boundary, fibre range box + spacing +
  BoundaryOutwardsOffsetRad + 1 mm), its pockets with their keep bytes (wl_angle_keep, the default contact window: PosContactOnly false for 0x1435,
  11.33), then wlvor_pocket with pass kind 2 (V.pass = 1, p9 = 1: FUN_180406b00 hp l.1811-1820) - the chain DLL-checked in 11.30 / 11.33-11.37.
  Parameters, each cited in the code (viewer/cam3d_finish.c gen_arearough): RadPushUp 0.0002 / RadPushUpLimit 0.002 (mckernel's style-0 branch mk
  l.87810-87818), mindev 0.001 / minrad 0.0001 / minchord 0.00015, VoronoiPolyEpsilon 2e-5, RadRadialPrecision 0.0002, RadAvoidBottleneck 0.00022,
  S1 = S = MinOffset, E1 = E = RadExtra = MaxOffset - MinOffset (hp l.1336-1344), tau 0, MaxRadius 0.05 D; writer templates as Waterline's.
  The passes keep the specs' prerequisites (below / xbelow) and go through am_order (FragOrderer, 11.15) as cam_vorpass_replay does.
- **Direction**: the Area Clearance plan sets LinkReverseDirection = !LinkClimbMilling (hmm_link.c l.15693-15702), so the linker keeps the
  generator's direction for Climb. The Voronoi passes come out with the material on their left (the same records as Waterline's, which Climb runs
  reversed - gen_waterline, waterline_oracle.sh); so Climb reverses them (outer loops CCW, as the 2D measurement, 469 above).
- **Still on area_mill.c's grid chain, labelled (NOT DECODED)**: a flat tip (our slice has no weave fibres for a zero ball), WeaveSubdivision
  (VorProfileFlatRad < 1.5 x MachWeaveResolution, FUN_18040af10 - as Waterline refuses), XY stock other than Z stock, Core Roughing (plan 0x1460,
  its own chain: areacore), the smoothing diagnostic (MCAM_AR_SMOOTH_DIAG, so arearough_oracle.sh's first metric line is unchanged); MCAM_AR_GRID=1
  forces the grid chain (testing).
- **Not switched**: cam2d_area.c (2D Area Clearance) - McHmm slices the model of 11.39, whose layer bounds S+0x90 / S+0xa0, param_4 (S+0x88) and
  slice Z are NOT DECODED, so our pocket loops for it cannot be built as McHmm gets them; Horizontal Area (cam3d_horiz.c) - its pocket is weave 2
  with the edge pushes (ha 3.2.1), and the keep bytes of the pushed loops (what FUN_18040b6f0 sees after FUN_180412ea0) are NOT DECODED.
- **LinkStartX / Y for the 3D op**: mckernel writes *(K + 0x10) + 0x10 / + 0x18 (mk l.90180-90190), an object NOT DECODED (hst_linker.md Raster
  (b)). The port takes the base plan's default RoundUp(the extents' centre) (hl l.12680-12695) of the constraint box in mm - LABELLED, open question.
- **Check** (arearough_oracle.sh, new diagnostic lines: TUTORIAL 2 SWARF_METRIC op 1 run as Area Clearance - Core and smoothing off - at its
  20.8 level against the stored Core op's 20.831 level, a closeness check only): Voronoi chain ref->ours p50 0.815 p95 1.802 | ours->ref p50
  0.803 p95 1.691, cut length 12462.6; grid chain p50 0.899 p95 1.942 | 0.899 / 1.912, cut length 12707.5. The DLL's axis crossings 29.22 33.23
  37.10 40.93 ...; ours (Voronoi) 28.79 33.36 37.88 42.29 ...; grid 30.22 34.60 38.99 43.31 ... (the stored op is Core with Corner rounding, so
  neither can match exactly).
- **(h) The helix about its own start - DONE.** FUN_18011a350 (hwd l.6537-6700) DLL-checked: tools/tests/hmmhelix_oracle.sh (peloader --hmmvor
  --helix: the move-to FUN_180118ee0, arc FUN_1801195f0 and end FUN_180121900 recorded) - 30000 / 30000 random helices identical to the decoded
  sequence, 10000 of them with C = P = Q, max |d| 6.4e-14 (the harness puts 2 pi in the static 0x1809bf198 whose dynamic initializer it does not
  run). With C = P both angles are atan2(0, 0) = 0: N turns, na = 3N + 1 pieces about P. The first piece FUN_1801195f0(circle point, C = pen): the
  pseudo-angle of (0, 0) is 0 (hmm_pipethin.c pseudo), so one arc, whose element FUN_180115fb0 is a line (|start - centre|^2 < 5e-05 in float, dis
  1801160bb-180116132); the last piece back to P the same (end at the centre). So: P -> line to the circle, arcs, line back to P.
  FUN_1801ac350 divides a zero tangent by 1 (hk l.18766-18770): both centre tries are at S and run the same tests. Ported (cam2d_area.c
  am_helix_find / am_helix_emit); the refusal is lifted. A one-point pass (FUN_18027e920's flags-0 branch) stays refused (NOT DECODED).

### 11.41 LinkStartX / LinkStartY of the 3D op (item 1 of 2026-12-10's fourth queue) - DECODED, ported, DLL-checked (2026-12-10, branch area-link)
ms = decomp/mcmsurf_all.c; mccore exports from Ghidra DecompAt (ghidra_core, scratch, not kept): msurf_op_has_start_pt 1800c46d0,
msurf_op_could_have_start_pt 1800c3ed0, msurf_op_has_hmmpoint 1800c4500.
- **The object at *(K + 0x10)** (mk l.90180-90190, also FUN_18007b240 / FUN_18007b604 mk l.91316 / 91417) is the hstJobIdDat; +0x10 / +0x18 are
  written by mcmsurf process_3rd_party_algorithm FUN_1800199d0 (ms l.18086-18103, l.18265-18268; hst_linker.md l.820 had it already): for op 0x84
  with msurf_op_has_hmmpoint (op +0x1657 = record **0x16bf "Use approximate start point"** set and op +0x1654 = record 0x16bc (style) != 15), else
  msurf_op_has_start_pt (classic styles 5 / 9 / 0xb / 0xf / 0x27-0x2b / 0x6b), the point DAT_1805138b0 world_to_view'd in the active view; else
  **-9999 / -9999** (0xc0c3878000000000). FUN_1800edd8c writes it x the job factor (25.4 inch). DAT_1805138b0 = FUN_1800135a0's param_3 (ms
  l.13340-13343) = GetStartPointOfOperation FUN_180008e70 (ms l.5569-5610): the first of the op's TP records of type 1 (tp_entity +0x28) whose
  msurf_process_pt (tp_get_assoc_ent + tp_calc_pt with the mode byte +0xb0, ms l.16898-16913) succeeds; with none and 0x16bf set Mastercam asks
  for a point (the loop ms l.12328-12397).
- **Port**: gen_arearough (cam3d_finish.c) takes (-9999, -9999) part units, or with 0x16bf (style != 15) the first TP type-1 record's point
  entity (cam_fileop.c op_from_file_3d keeps it in op->holes for CAM_AREAROUGH); refused: 0x16bf with no point (Mastercam prompts), a point
  record on another entity type (tp_calc_pt's modes NOT DECODED). The very first pass of the toolpath is now entered at its point nearest
  (LinkStartX, LinkStartY) moved on 3 ProfileLinkRadius (11.14; FUN_1801c05c0 with no previous pass), in the cutting direction.
- **DLL check** (tools/tests/linkstart_oracle.sh, new; mchmm.dll's Area Clearance Linking plan with L:LinkStartX / Y; cam_cli arealink-check,
  arealink_order.py, arealink_port.py now take the start from MCAM_AL_START / AREALINK_START): 5 models x 4 starts (-9999 / -9999, 9999 /
  9999, -40 / 25, the frame default). The DLL's order moves with the start (l1: 21 20 ... vs 14 13 ... 21 ...; l4: 9 14 13 ... / 13 12 11 ... /
  14 13 ... / 11 13 ...); the decoded order rule from the written start: **19 / 20 runs identical, l4 at 9999 / 9999 14 / 15** (one swap at the
  4th pass, the blocked-choice rule, not the start); "first pass start" = the DLL's first pass entered at the point nearest the start + 3 PLR in
  every run. The remaining entry misses are the known ramp-to-first-pass links (FUN_1801a9740's link, as in arealink_oracle.sh).
- **Moved goldens (NOT blessed)**: op/gen_arearough 4241 -> 4058 pts, op/sx4_gen_arearough 52 -> 57 pts (the start -9999 / -9999 instead of the
  box centre stopgap, and the first-pass entry); gen_waterline / sx4_gen_waterline / gen_horizarea unchanged.

### 11.42 XY stock other than Z stock on McHmm's chain (item 4, case 3) - DECODED by DLL trace, ported, DLL-checked (2026-12-10, branch area-link)
- **Trace** (tools/hmm_area_oracle.py, the b10 parameters with ToolThicknessXY / Z changed, model l2, D 6 r 0.3; HMM_TRACE=18040b6f0:W "eva ff8"
  and 18054a640:X / 180557f60:X / 180555f60:X): Eva +0xff8 (VorProfileFlatRad, the Voronoi push radius r0) = 2.7 (XY / Z 0 / 0), 3.2 (0.5 / 0),
  3.0 (0.5 / 0.2), 2.5 (0 / 0.2), 0 (r 2.9, XY -0.1) = **max(0, R - Rc + ToolThicknessXY - ToolThicknessZ)** (the Fo of our code; mckernel writes
  ToolThicknessXY = max(XY, Z): tools/hmm_macro.py thickness, mk l.87573-87610, so XY - Z >= 0 for the 3D op); the weave profile stays the ball
  Rc + Z ("prof 0.5" for 0.5 / 0.2 and 0.2 / 0.2); the fibre range grows with it (W> sets +-103.92 -> +-104.22); FUN_180555f60's S1 / E1
  unchanged (1.485 / 1.215); FUN_180557f60's MaxRadius = **0.05 (D + 2 ToolThicknessXY)** (0.30 / 0.35 / 0.29 - "ToolCutterDiameterAdjusted").
- **Port**: gen_arearough takes VorProfileFlatRad = max(0, Fo) (BoundaryOutwardsOffsetRad and the fibre range with it) and MaxRadius 0.05 (D + 2
  sxy); the XY != Z gate is lifted. cam_cli areaweave takes MCAM_AW_STOCK=XY,Z (testing).
- **DLL check** (tools/tests/areaweave_stock_oracle.sh, new): XY / Z 0.5 / 0 on l1 l1s l2 l2s l4: **pockets identical (max gap 0, words 0, keep
  0), McHmm's chain on our loops: start vertices 20/20, 20/20, 12/12, 12/12, 13/13, orders identical**; 0.5 / 0.2 and 0.3 / 0.3: pockets
  identical on all 5 (2 loops each); their passes are not comparable on these flat 2D models (the DLL's 5 passes match no replayed pass also on
  its own loops: the Z stock lifts the tool off the model's only floor). Waterline keeps its own XY != Z refusal (its plan 0x1436 not traced).
- op_compare gen_arearough / sx4 / gen_waterline / sx4_gen_waterline / gen_horizarea: no change from 11.41's outputs (no scene has XY != Z).

### 11.43 The flat tip on McHmm's chain (item 4, case 1) - DECODED by DLL trace, ported, DLL-checked (2026-12-10, branch area-link)
- **Trace** (b10 parameters with ToolCornerRadius 0, model l2; HMM_TRACE=18040b6f0:W / 18054a640:X / 180557f60:X): Eva +0xff8 (VorProfileFlatRad) =
  0 and FUN_18054a640 is not called (no Voronoi push); +0x1001 WeaveSubdivision 0 (its default "(VorProfileFlatRad < 1.5 x ...)" does not turn
  it on for a flat tip - the rest of that expression NOT DECODED); the weave's profile object (CWeave +0x98): "prof R", table "(R 0)", +0x10
  **type 1** with ball radius 0 - a disc of radius **R + ToolThicknessXY** (3 / 3.5 (XY 0.5) / 4 (D 8)); W+0x168 = **0.005** for any tolerance
  (a ball tool has -ToolThicknessZ there); MachWeaveResolution on the disc radius (fibre range 101.546 = 100 + 1.414 sqrt(3^2 - 2.975^2) + 1);
  MaxRadius 0.05 (D + 2 XY) as 11.42. A negative Z stock on a flat tip: the DLL's passes plan fails (ERR 5173 100) - ours refuses earlier.
- **Port**: cam3d_rough.c c3_weave_flatR (thread-local): c3_slice takes the exact weave for Rb = 0, c3_weave_drop runs hwd_drop with the profile {R
  0, type 1, table {(R, 0)}} (hmm_weavedrop.h already handles every type != 3 - DLL-checked with type 0, 11.34), the reach = R; wv_probe_full
  uses the same drop. gen_arearough: a flat tip with Z stock 0 runs the Voronoi chain (weave 0.005 mm above the level, spacing on R + XY).
  cam_cli areaweave handles a flat tip (MCAM_AW_RESOLVE: testing).
- **DLL check** (tools/tests/areaweave_flat_oracle.sh, new): XY 0 / 0.5 on l1 l1s l2 l2s l4 a1 a4: **pockets identical 14 / 14 (gap 0, words 0,
  keep 0)**; McHmm's chain on our loops: start vertices all equal 225 / 225 (22 22 12 12 15 21 12 / 20 20 12 12 13 20 12), orders 13 / 14 identical (a4 XY
  0.5 differs on the DLL's own loops too: the order rule, not the weave).
- Still on the grid chain in gen_arearough: a ball / bull tool with WeaveSubdivision (FUN_18040af10), the smoothing diagnostic, Core Roughing. No
  op_compare scene runs a flat tip with Z stock 0 (checked on TUTORIAL 2 SWARF_METRIC op 1, r 0, stock 0, at 20.831: 17
  Voronoi passes / 11 grid passes, planar cutting 4496 / 3260 mm per level; not checked against the DLL on that part). CORRECTION: commit 37c1e3d4's message
  says 223 / 223 starts and an unmeasured grid length; the counts here are right.

### 11.44 2D Area Mill on McHmm's weave + Voronoi chain (item 2) - DECODED, ported, DLL-checked (2026-12-10, branch area-link)
mm = decomp/mcmill_all.c, mk = decomp/mckernel_all.c.
- **Layers**: CHST2DStandard (vtable 180377610): slot 2 FUN_1802b9ea0 (mm l.475257) S+0x90 = the machining piece, slot 3 FUN_1802b9ce0 (mm l.475190)
  S+0xa0 / +0xa8 = the island list. PackageSomething (mm l.469868): d = s = the wall stock (ComputeOffsetsAtDepth mm l.457369; -d when
  this+0x16c); FUN_1801ac7e0 (mm l.297784) takes the region in by d and each island out by s (no tool radius: McHmm compensates); one McHmm
  run per resulting region piece, every island in it.
- **param_4** = S+0x88 = record 0x1567 (From outside), also 1 with an open air chain (mm l.470848-470856).
- **Model** (param_4 = 0): the islands as 50 mm blocks + the frame FUN_1801b28c0 (margin 50 mm / 1.9685 in + 2 max(w, h), dis 1802a2554-2584), no floor.
- **Slice Z**: PosZLo = PosZHi = 0 (mk l.83272-83284). That it is the Z the passes come out at was not read in Detect Top Surfaces; the DLL
  runs below give the same passes as our weave at z 0.
- **Tool**: the 2D macro always writes ToolCornerRadius 0.05 D (mk l.83247), so a 2D op never is a flat tip.
- **Port**: cam3d_finish.c am2d_vor_passes (mc_rawmodel.h -> hmm_stlmesh.h -> c3_slice weave -> wl_angle_keep -> wlvor_pocket), wl_area_vor /
  wl_vor_to_passes shared with gen_arearough; cam2d_area.c gen_area_hmm uses it for its passes; order / links / ramps / T0 unchanged. Core
  (am_core_*) untouched.
- **DLL check** (tools/tests/areamill2d_oracle.sh, new: OUR model file through mchmm.dll's plans): start vertices buckle-v10 / v11 / v12 op 2 3 / 3 each;
  by hand from the app (D 10, Min 2.475, Max 4.5, stock 1): 100 x 50 rectangle 6 / 6, with a circular avoidance island 10 / 10. vorpass_cmp compares count,
  order and first vertex of each pass, not every vertex. The model is ours, so this does not check region / stock / margin. Stored NCI
  (oracle.py --type area, ORACLE_FILEOP=1): p95 0.872 -> 0.871, 0.860 -> 0.858, 0.860 -> 0.858 - dominated by the ramp, no real change.
- **Still on the grid chain**: the region splitting into several pieces, a nested island hole, a tool with VorProfileFlatRad < 1.5 x spacing
  (WeaveSubdivision). Labelled differences: our arc chords (chain_paths) and Clipper's offset by the stock instead of MCCECalcOffset's.
- **Parameter validity** (hmm_pass0.c l.140-154: the MaxOffset rule "DDV_MinDistance(MinOffset) && DDV_MaxDistance(2.0 * MinOffset)"): the DLL refuses (ERR 5173
  100) Max > 2 Min, seen in every such run (D 10: 3 / 8, 2 / 5, 1 / 4.5 ...; 4 / 8 and 3 / 6 run). It also refused Max = 9 with D 10 at Min 4.5 / 4.55 /
  4.95 while 4.95 / 8.95 ran; the source of that second limit (9 = 2 x VorProfileFlatRad? one diameter tested) is NOT DECODED. Ours generates both:
  QUESTION. The old Area Mill scenes sit exactly there (4.95 / 9, kept from the D 20 default after picking D 10).

### 11.45 Final suite and handoff (2026-12-10, area-link)
- Final code: areaweave, stlmesh 82 / 82, rawmodel, hmmhelix 30000 / 30000, vorpass 83 / 83, arealink links 148 / 148 + entries 147 / 148, areacore c2-c6, waterline, hst3d
  (metric only), horiz: equal to the last rows. Moved: arearough Voronoi lines (cut 12462.6 -> 12483.9, ours->ref p95 1.691 -> 1.663): 11.41's start / first entry.
- op_compare (33 goldens, Area / Horizontal / Waterline): 17 differ in 9 scenes, NOT blessed: gen_arearough 4241 -> 4058, sx4_gen_arearough 52 -> 57 (11.41); gen_area_mill,
  op_areamill_reopen_regen, rt_area_skip, rt_area_trans 92 -> 95, rt_area_b9_cut 287 -> 294, rt_area_helix 237 -> 240, area_tool_recalc 207 -> 213 (11.44).
  Use an EMPTY output folder: op_compare re-reads old scene files left in it.
- **Horizontal Area (item 3): NOT STARTED.** Needed: the keep bytes FUN_18040b6f0 sees after FUN_180412ea0 (decomp/hmm_zplan.c l.16050-16104). tools/hmm_macro.py
  writes no kernel style 3, so the DLL check needs that writer first; then cam3d_horiz.c l.170-205.
- **WeaveSubdivision: NOT DECODED.** FUN_18040af10 (hmm_zplan.c l.11453, called l.12309) read in part only: it compares the weave crossings' normals
  (FUN_18040adc0) and, where they differ too much, drops a new fibre between the two (FUN_180112410 + FUN_180225ba0) and splits again. Next: FUN_18040adc0,
  FUN_1801344c0, FUN_180111ea0, FUN_18040ced0. It is what a ball end mill needs (VorProfileFlatRad 0).

### 11.46 The first-pass entry misses (item 1 of 2026-12-10's fifth queue) - the CHECKER's errors, 20 / 20 runs now; the generator was right (2026-12-10, branch area-link)
CORRECTION to 11.41: "the remaining entry misses are the known ramp-to-first-pass links" was an inference from one run and is wrong. All runs of
linkstart_oracle.sh examined: **8** (not 7) missed an entry by 5.4-13 mm - l1 at -9999 / 9999 / (-40, 25), l1s at -9999, l2 at -9999 / 9999, l2s at
-9999, l4 at -9999 (13.045 + a second entry 1.11 + a "ramp fragment" DIFF) - and two more by 0.001029. In every one the missed entry is the pass AFTER
the first one, whose rule starts from the first pass's entry, and `cam_cli arealink-check` (cam_area_link_check) had that start point wrong:
- **l1 x 3, l1s, l2 x 2, l2s (7 runs)**: when the check rebuilds the entry of a ramped first pass (its first level move starts at the ramp's end), it
  measured from the RoundUp(frame centre) default even when MCAM_AL_START gave another start; no DLL point matched, so the ramp's end was kept (l1
  -9999: (-35.0002, -5.0002) instead of the DLL's (-34.9998, -3.8869) = the printed "first pass start") and the next entry came out 5.44 off.
  The runs at the frame default had no miss, as 11.41 already showed.
- **l4 at -9999**: a level move was given to the first pass within 2e-3 of it; l4's chains run passes 4e-4 apart along y = -20 (pass 3 at -20.0002,
  pass 7 at -19.9998), so pass 7 got pass 3's move. Both misses and the ramp DIFF came from that. Now the nearest pass.
- **l4 at (-40, 25) and (0, 0)**: 0.001029 = the rule's own entry (0.0008 off the DLL's point) used as the next reference; now the DLL's point.
- **Check**: linkstart_oracle.sh 20 / 20 runs: entries all within 0.001 (worst 0.000986), links all reproduced, ramp fragments all as FUN_1801af630.
  The order is unchanged: 19 / 20 (l4 at 9999 / 9999, the blocked-choice swap: not a first-pass matter, still NOT DECODED). No generator code changed.

### 11.47 The Min / Max offset limits - the DLL's two checks; Mastercam passes the values unclamped, so the refusal is real (2026-12-10, area-link)
**The checks** (parameter validation of the passes plans, before any pass is made):
1. MaxOffset: `DDV_MinDistance(%1, MinOffset) && DDV_MaxDistance(%1, 2.0*MinOffset)` (FUN_18030b160 hp l.140-154; plans 0x1435 / 0x143a / 0x1460 /
   0x1478). Max = 2 x Min accepted, 6.0000001 with Min 3 refused.
2. AreaClearStockCuspAvoidOffset 0x1eee <= ToolCornerRadius (hp l.1182-1233): refused when MaxOffset **==** 2 x ToolFlatRadius (an exact double
   compare: the 2D macro writes corner = 0.05 D, so Max = 0.9 D) or MaxOffset > 2 (ToolFlatRadius + ToolCornerRadius). ToolFlatRadius = R - Rc + XY - Z,
   ToolCornerRadius as given; Rc = 0: no limit. That is why "Max 9 on a D10" was refused (Min 4.95): 8.9999999, 9.0000001, 9.05 and 10 are accepted.
   **DLL runs**: D10 9 values; 22 diameters at Max = 0.9 D: accepted / refused as the double compare 22 / 22 (8.3 and 9.7 accepted: rounding); XY 1;
   Rc 2 XY 0.5 Z 0.3; XY = Z = 0.5; ball Rc 5 with XY / Z; Rc 0 - all as the formula.
**Does Mastercam pass such values? Yes.** The Cut page's DoDataExchange (FUN_180188390) has no range check on 2206 / 2207 / 2216, the kill-focus handlers
(FUN_180189120 / 1801891d0 / 1801892a0) and UpdateLocalOp (FUN_1801897f0) clamp nothing; mckernel only replaces Max <= tol (0.45 D) and Min > Max
(0.55 Max) (mk l.83286-83310). A failed kernel run makes mcmill's region run return false (work item +0x1c = 3, FUN_1802a5ca0, mm l.461767-461830).
**PORTED**: am_offsets_refused (cam2d_area.c) - Area Mill (both checks), HST Area Roughing (both; Core: not called, plan 0x1460 has check 1), Horizontal Area
(check 1). The op gets an error as Mastercam's does. Core Roughing 0x1460's check 1 is left to branch area-core (the function can be called there).
**Scenes** (op_compare, run): error now - gen_area_mill, op_areamill_reopen_regen, rt_area_skip, rt_area_skip_all, rt_area_trans, rt_area_helix (all: a D10 tool
with Min 4.95 / Max 9 = exactly 0.9 D). Not affected - rt_area_b9_cut (1.65 / 3), area_tool_recalc (2.475 / 4.5), gen_arearough, sx4_gen_arearough, gen_horizarea.
How those scenes get 4.95 / 9 on a D10: the part's D10 tool is preselected at opening while the new op keeps the D20 default's stepovers; the Recalc of
formats/hst2d_newop_defaults.md runs on a tool pick only. **QUESTION / NOT DECODED**: whether Mastercam's dialog also recalculates for the tool it preselects
(the list fill's LVN_ITEMCHANGED -> OnItemSelect -> GetToolProperty). If it does, the six scenes get D10 values (4.5 max) and do not error.

### 11.48 The stored-NCI gap, part 1: the profile ramp's stations and Z DECODED (2026-12-10, branch area-link)
The 3D p95 of 0.87 mm on buckle-v10 / v11 / v12 was NOT a wrong pass: in 2D the passes matched to 0.10. It was our entry ramp, whose Z ran linearly.
- FUN_18027e400 (hmm_meas.c l.1175): the ramp's stations lie ScanForward (1.1 R) apart as the STRAIGHT XY distance, walking back along the pass: the first
  crossing of the circle of that radius; a crossing within 1e-5 of an entity end is that end. FUN_180174910: their number n.
- FUN_1801753f0 (hmm_ramp1.c l.3433) + FUN_180174ff0: station k has Z = z0 + (z - z0) k / n; an entity end p between stations A, B gets Z between
  theirs by min(1, |p - A| / |B - A|).
- PORTED: am_ramp_x (cam2d_area.c). CHECK (area2dramp_cmp.py): 61 entity ends of the DLL's ramp on buckle-v10's model, largest difference 0.012 mm
  (was 0.919).

### 11.49 Passes after the first are thinned with ThinOffsetCurveTolerance - the curves were never compared before (2026-12-10, area-link)
areamill2d_oracle.sh and the arealink oracles compared the passes' START vertices only. Compared whole (vorcurve_cmp.py: every vertex and arc centre), the
passes with prerequisites (kind 0x20) differed: they use the writer's second template (+0x70) with ThinOffsetCurveTolerance 0x1e70, whose default for the
plans 0x1435 / 0x143a / 0x1478 / 0x1460 is min(10 x ThinCurveTolerance, MinOffset / 3) (dis 1803078a9-180307956), ThinCurveTolerance for the others; in
2D ThinCurveTolerance = min(Tolerance's default 0.02 mm, StepMachTolerance) (traced "tpl 2 0.02").
- PORTED: hpt_set_offset_tol, WlVor.toff (wl_area_vor, am2d_vor_passes). NOT CHECKED: whether 0x1a9d is 0.02 for 3D Area Roughing too (kept = tol).
- CHECK: buckle-v10 3 / 3 curves (1.7e-13), l1 22 / 22 (5e-12). Core Roughing (0x1460) has the same rule: branch area-core must take it.
- buckle-v10 vs the stored NCI (with 11.48): 3D p95 0.871 / 0.654 -> 0.105 / 0.151 (ref->ours / ours->ref).

### 11.50 The stored-NCI gap, part 2: the model's bounds are ENTITIES; several pieces = one McHmm run each (2026-12-10, area-link)
**Model bounds.** The machining region and the islands handed to McHmm are lines and arcs (pock_bound), not our chord polyline offset by Clipper: chain -> wall
stock by MCCECalcOffset (FUN_1801ac7e0 = mcce_wall_region / mcce_grow_islands) -> chords by FUN_1802a1670 (mm l.459437-459613): an arc in n = ceil(sweep /
2h), h = acos((r - tol) / r), tol = record 0x1288; points within the system tolerance of the one before dropped. PORTED: am_bounds / am_bnd_poly.
Result, buckle-v10 / v11 / v12 stored NCI vs ours in 2D: p95 0.089 -> 0.030 (worst 0.178 -> 0.129) on v10; the gap WAS partly the model input. The
passes on that model are the DLL's: vorcurve_oracle.sh buckle 3 / 3, Mill.mcam op 3 4 / 4, op 7 2 / 2 curves.
What is left (p95 0.03 mm) is not explained; buckle is an X9 file, so its NCI came from an older McHmm than the 2017 DLL (a guess, not checked).
**Pieces.** PackageSomething (mm l.470380-470450) runs McHmm once per piece of the machining region (islands = the later pieces + the islands), then copies
the runs for the depth levels (FUN_1802b11f0). PORTED: gen_area_hmm = am_gen_run per piece, each with its own LinkStart default (the piece's box),
order, ramp and links; the later pieces lie outside a piece and are left out of its model. The depth copies follow the runs of one machining chain (g..ge).
- Ours, labelled in the code: the move between pieces (up to the clearance; FUN_1802abad0 NOT DECODED); a piece the tool does not fit is skipped when another
  one does (what Mastercam does: NOT DECODED); chains inside other chains, and an open chain, keep the even-odd region and the grid passes.

### 11.51 Several machining chains: no longer refused (2026-12-10, branch area-link)
The op was refused with "several machining chains ... NOT DECODED". DECODED: PackageChains' loop (hst2d l.4996-5362) takes the not yet done region of the
highest z, the first in chain order among those within 1e-12 (FUN_1802a7cf0 l.15138), runs it (PackageMachiningRegion) and goes on while the runs succeed;
with no air / containment / rest there is nothing else between regions. PORTED for Stay inside (mode 1): one McHmm run per piece (11.50), chains in order.
Checked by scene only (two rectangles, a D10 tool: both are cut, both start from their own ramp); no stored Mastercam op with several chains was compared.
Still refused: From outside (Core Roughing), chains at different Z, chains inside other chains, air / containment as before.

### 11.52 Horizontal Area: a DLL oracle, the passes on McHmm's Voronoi chain; the region NOT yet McHmm's (2026-12-10, branch area-link)
- **Oracle**: hmm_macro.py horizontal_params / horizontal_macro = the kernel style 3 writer (mk l.87992-88067 values, l.87501-87573 stock, l.93456 the plan
  0x143a; no OffsetDistance: style 3 is in the mask 0x209); gen_horizarea writes MCAM_HMM_DUMP, hmm_oracle.py PREFIX --passes runs it, horizarea_cmp.py
  compares with MCAM_HZ_DUMP per level. RASTER.mcam op 2: the DLL makes 78 passes on 8 levels.
- **Switched**: hz_vor_passes = the pass chain of 11.30 on our region (polygon 0 clockwise and first, the holes counter-clockwise: FUN_180406660), kind 4 = 2;
  ThinOffsetCurveTolerance as 11.49. MCAM_HZ_GRID=1 = the old grid passes. Pass counts (DLL / grid / now): 5/5/5 2/3/3 3/4/4 11/11/11 11/11/11 11/18/11
  10/11/11 25/34/26. DLL -> ours p50 0.0001-0.0009 in on the levels 1.4, 0.65, 0.55, 0.5, 0.45, 0.125, 0.0026 at 0.6574 and **0.0317 at Z 0** (grid 0.0276).
  horiz_test.sh vs the stored NCI: median of the level p50 0.0017 -> 0.0015 in; Z 0 got worse (0.0274 -> 0.0315).
- **The region is wrong in two ways, now visible** (cause of the rest): at Z 0 our hole reaches x 4.3118 where the DLL's passes show 3.91-4.03 (and the passes
  lie at another spacing for it); at 0.6574, 0.65 and 0.125 we cut a small pocket each that the DLL does not (2.2-2.6 in from any DLL pass).
- **NOT DECODED / not ported**: the keep bytes after FUN_180412ea0. Read: it walks the first weave's runs and drops each as an FGridC into a second weave
  (Eva +0x1260) with FUN_180318bf0 - so the edge pushes are weave drops, not the 2D offsets of cam3d_horiz.c; FUN_1804109a0 (hz l.14885-14960) builds the weaves
  at z - PosZ +- HorizontalWeave offsets 0x1c6f / 0x1c70. Next: FUN_180318bf0, then what FUN_18040b6f0 reads of +0x1260; the small pockets: FUN_1803fc9b0.
  The order is Area Clearance's am_order (plan 0x144c's own rule NOT DECODED), the links are still ours.

### 11.53 WeaveSubdivision (ball / bull tools): FUN_18040af10 DECODED in part, NOT ported (2026-12-10, branch area-link)
Read: FUN_18040b6f0 (hz l.12255-12340) calls FUN_18040af10 between two successive nodes A, B of a pocket loop when Eva +0x1001 (WeaveSubdivision), node A's
+0x14 is -1 and A's or B's keep byte (+0x18) is set.
- **Test** FUN_18040adc0(p = Eva +0xcb8, A, B, flag, window): returns "subdivide" - no when |AB| <= p[0]; else yes when the keep window (+0x678, +0x680)
  holds one end's normal Z (the contact-angle window) and not the other (flag = Eva +0x670 and both contact words >= 0); else yes when p[4] != -1 and the squared distance of the
  two NORMALS > p[4]^2; else no when p[2] != 0 and (p[3] = -1 or |AB| <= p[3]) and (p[2] = -1 or FUN_180252a70(p, |AB|^2) <= p[2]^2); else yes.
  The normals are FUN_1802538d0 of the weave crossing's contact word, (0, 0, 1) for a clipped one.
- **Insertion**: a list starting as A, B with parameters t (0 / 1, or the projection on the SideProfileSegment line FUN_180111ea0 when the node carries a segment).
  While (tB - tA) |segment| > p[0] and the test holds on the pair: a fibre at the middle parameter, perpendicular to the segment (FUN_180112410), dropped on
  the model (FUN_180225ba0); when its first interval starts at the fibre's start and its last one ends before the fibre's end, the last interval's end is a new
  node (its point from the fibre, its normal, its keep byte from the contact word: bits 25-30 nonzero and (limit 0, or the value above the limit, or equal with
  +0x6e4 set and bit 24)) inserted between the two; the pair A .. new is tried again. Then every node between A and B goes to FUN_1801194d0 with A's keep
  byte when A and B agree, else by its own contact word and its normal Z in the window.
- **NOT DECODED**: where Eva +0xcb8 (p[0] .. p[4]) is filled; FUN_180111930 / FUN_180112410 (the fibre's frame and ends), FUN_180252a70, FUN_1802538d0
  (a normal from a contact word). Next: FUN_180111930, FUN_180112410, then c3_weave_drop for a fibre in any direction. FUN_180225ba0 is the model's drop.

### 11.54 Z stock > 0: flat tip and XY != Z - DLL-checked, 30 / 30 (2026-12-10, branch area-link)
CORRECTION to 11.42: areaweave_stock_oracle.sh's chain check says nothing for Z stock > 0: its level (PosZ 0) lies on the models' floor, where the DLL makes
no passes (its weave loops are still compared). areaweave_flatz_oracle.sh (new) puts the level one Z stock above the floor: corner radius 0 and 0.3, XY / Z
0.2 / 0.2, 0.5 / 0.2, 0.5 / 0.5, 5 models: weave loops 30 / 30 identical (gap 0, words 0, keep 0), start vertices 474 / 474 on our loops, orders 30 / 30.
A flat tip with Z stock is a ball of radius Z stock (nothing to port). A negative Z stock on a flat tip is refused by the DLL itself (11.43).

### 11.55 Test results for 11.46-11.54 (2026-12-10, branch area-link)
Equal to the last rows: areaweave, stlmesh 82 / 82, rawmodel, hmmhelix 30000 / 30000, vorpass 83 / 83, arealink links 148 / 148, areacore c2-c6, waterline p95 0.517 /
17.800, hst3d p95 1.020 / 1.032 and inch 0.149 / 0.042. linkstart 20 / 20 entries, orders 19 / 20.
- **arearough** Voronoi: cut length 12483.9 -> 13631.1, grid 12707.5 -> 13892.3; level p95 1.802 -> 1.805 / 1.663 -> 1.652. Measured: the cutting at the
  levels is unchanged (3500 / 3639 mm each); all of it is the entry ramps of 11.48 (sloped 5353 -> 5680 mm, level stretches above the level 96 -> 918 mm).
  The stepped ramp is DLL-checked in 2D only.
- **horiz_test** median 0.0017 -> 0.0015 in, Z 0 0.0274 -> 0.0315 (11.52).
- **op_compare** 21 / 28 outputs differ, NOT blessed: errors now (11.47) gen_area_mill, op_areamill_reopen_regen, rt_area_skip, rt_area_skip_all, rt_area_trans,
  rt_area_helix; moved rt_area_b9_cut 287 -> 297 pts, area_tool_recalc 207 -> 216 (ramp, 11.48-11.50), gen_arearough 4241 -> 5814, sx4_gen_arearough 52 -> 104
  (ramp + 11.49), and NEW gen_horizarea 2628 -> 566 (the Voronoi chain, 11.52). No Waterline scene moved.

### 11.56 Min / Max of a new Area Mill op: the tool recalculation is a CLICK in the tool list (item 1 of 2026-12-10's sixth queue) - DECODED, ported (2026-12-10, branch area-link)
**Answer to 11.47's question**: Mastercam does NOT recalculate for the tool the dialog opens with; it recalculates on every click on a tool row, the selected one included.
- ToolPageBase's message map (mccore.dll data 0x180df98c0, read from the PE): OnItemSelect 0x180888460 is WM_NOTIFY code **-2 = NM_CLICK** of list 25463; no LVN_ITEMCHANGED
  entry. Opening (InitPage 0x1808864a0, OnSetActive_Page 0x1808898b0, decomp/mccore_toolpage.c l.5922-6270 / 8421-8610) only fills the list; GetToolProperty is not called.
- A click: OnItemSelect -> GetToolProperty -> Recalc(D) whenever |D| > tol (l.5411-5414, no changed-tool test): Max = % x D, Min = 0.55 Max, ...; UWM_TOOL_CHANGED (the mapped Cut
  page's 45 %) only when op_tool_info_changed (l.5426-5433).
- A new op's values: the defaults file's record (Mill_MM: D 20, 45 %, 4.95 / 9). The one other writer: InitOperation's three tool assignments (asm 0x180048c6f, 0x180048ebd,
  0x1800491c8) pass "machine group +0x11c0 == 1" to init_op_tool_info 0x18004c100 (decomp/mccore_toolfilt.c l.5586-5592) -> **SetOpStepover** 0x180049950 (decomp/newopdef/setop.c): the
  tool's own Rough XY % -> op +0x1518, Max, Min. Byte scan of mccore.dll / mcmill.dll for stores to +0x1530 / +0x3620: no writer besides these, FBM and the Cut page.
- So in Mastercam too: a D10 tool preselected, OK without a click = 4.95 / 9 = the kernel's refusal (exactly 2 x ToolFlatRadius; any D <= 10). One click on the tool = 2.475 / 4.5.
**Ours was wrong**: a click on the tool already selected did nothing. PORTED: tp_pick (cui_toolpage.c) runs on any click; pf_newop_tool_steps (cui_opdlg.c, not exercised by a scene); the
test steps usetool / libtool + gen now click the tool.
**Scenes**: all six of 11.47 had `tppick:0` (a click) or `usetool` - values no Mastercam user would have had; with the click ported none errors: gen_area_mill, op_areamill_reopen_regen,
rt_area_skip 92 -> 216 pts, rt_area_trans 92 -> 215, rt_area_helix 237 -> 358, rt_area_skip_all as its golden (all pockets skipped). No scene needs a change.
**Stored ops**: every Area Mill / 3D Area Roughing / Horizontal Area op of a 2017 or X9 file here (6 Area Mill: buckle v10 / v11 / v12, NAKTO op 3, Mill.mcam ops 3 and 7; 14 3D) satisfies the
rule: nothing Mastercam generated errors. (2018 files have another record layout: read with shifted offsets only, not checked.)

### 11.57 Horizontal Area: the region (item 2 of 2026-12-10's sixth queue) - FIXED, DLL-checked; plan 0x144c's order - partly (2026-12-10, branch area-link)
- **Cause found by tracing** (mchmm.dll FUN_18040b6f0:W on RASTER.mcam op 2 against our slices): the wall / tip run code (FUN_180318bf0, FUN_1804031a0 /
  1804039a0) is NOT what was wrong. Our weave at zA had spikes: at Z 0 two sliver wedges ran from x 3.8125 to 4.218 / 4.15 in (no triangle above zA there).
  They come from the old drop / quads (push_tri + fibres_quads) c3_slice uses when c3_weave_exact is off; which of the two makes them was not looked
  into. They closed the pocket (Z 0) and left the extra pockets on the other levels.
- **Fix** (cam3d_horiz.c): the three slices use the weave float for float (c3_weave_drop 11.34 + wv_loops), fibre range = the constraint box + spacing + VorProfileFlatRad + 1 mm
  (traced sets -77.484..115.902 / -75.007..128.272 mm). A flat tip keeps the polygon slice, as before.
- **Result** against mchmm.dll's passes: pass counts 5 2 3 11 11 11 10 25 = the DLL's on all eight levels (was 5 3 4 11 11 11 11 26); p50 0.0001-0.0004 in (Z 0: 0.0317 -> 0.0004),
  p95 <= 0.0027, max 0.046 (Z 0.55). Against the stored NCI: Z 0 0.0315 -> 0.0009 in.
- **Order**: 0x144c's ordering options (hl FUN_1803b95f0: 0x1b0e.. ) are Area Clearance's (hl l.16400-16480). mckernel's 0x144c parameters are now written by tools/hmm_macro.py
  (mk l.89475-89640), so hmm_oracle.py runs the linker too. The DLL orders the passes of ALL flats together from LinkStartX / Y (-9999): levels come out 0, 0.125, 0, 0.55, 0.657, ...
  Ours went level by level from the region's box centre; now am_order runs once over all flats from (-9999, -9999). Our order differs from the DLL's from the
  4th pass on (Z 0: after 3 passes the DLL goes to the lower-right chain, ours to the upper-left one); the level sequence is the same.
- **NOT DECODED**: the rest of the order. The rule of 11.15 / 11.18 on the DLL's own passes and traced prerequisites: 60 / 74 steps ("nearest free of the component": 61 / 74). The misses
  are mostly jumps between levels (FUN_1801bfbd0, FUN_1801c3cb0 / FUN_1801c2b50 and the traced second list of FUN_1801be7b0, not read). The links are still ours.

### 11.58 buckle v11 / v12 on the final model; the 3D entry ramp against mchmm.dll (item 3) - the ramp's start Z was wrong, fixed (2026-12-10, branch area-link)
- **buckle** op 2 against the stored NCI (oracle.py --type area), worse direction p95: v10 0.115, v11 0.125, v12 0.125 mm (3D).
- **3D ramp** (TUTORIAL 2 SWARF_METRIC.mcam op 1's drive as Area Clearance, D 12 r 3, levels 30.8 .. 20.8, Stepdown 2; gen_arearough now writes MCAM_HMM_DUMP; the DLL run by
  hmm_area_oracle.py --stl with OffsetDistance 12.7 for the containment). Our ramp started 0.1 above the level before, and the first one 0.1 above the top of stock (76.3): that is
  what made the cut length grow in 11.55. Mastercam (FUN_1801af3d0, hk l.20850-20890): no toolpath listed above -> level + max(Stepdown, MachStepover) + RampHeightOffset; else the
  toolpath above's own Z. DLL: first level 28.817 -> 35.817 (= + 2 + 5); lower levels start at exactly the level above (28.817, 26.817, 24.820, 22.810). Ported in ar_cut_level.
- Ours after it: ramp starts at 37.800 / 30.800 / 28.803 / 26.804 / ... the same rule on our levels.
- **Approach**: the DLL's rapid ends RampHeightOffset-like further up; measured LinkRampHeightOffset + Stepdown above the ramp start (within 0.01 mm on 12 entries), then plunge feed; used
  so, the rule itself not read. Before, we rapided to the ramp start.
- [inference] which toolpath is "listed above": ours takes the last cut level's region when it holds the entry point.
- **Found, not fixed**: (a) gen_arearough always ramps along the profile; the record's helix (0x16d0 = 1, as in this op) is ignored without a message. (b) it cuts level by level; this op
  has LinkByZLevel false (0x16c0 = 1) and the DLL finishes each pocket down all levels first. (c) the pocket the DLL starts with (lower right) is not ours (lower left). (d) our levels
  differ by up to 0.014 mm (28.803 / 28.817). (e) the DLL did not cut the PosZHi level 30.8; ours does when the top of stock is above it.
  Core Roughing's ramps (0x1461) keep the old start.

### 11.59 Several chains, the moves between pieces, a piece the tool does not fit (item 4); WeaveSubdivision's block +0xcb8 (item 5, part) (2026-12-10, branch area-link)
**Chains (Stay inside).** PackageChains (hst2d l.4986-5398) is the same code for Dynamic and Area Mill: one region per machining chain, whatever lies inside it.
- CORRECTION to 11.51: equal-z chains run in REVERSE chain order, not chain order (ConvertChainsToPockBounds prepends, as the Dynamic port already had it: facing_regions).
- Chains at different z: FUN_1802ca5f0 (region z) -> FUN_1802ca790 (mm l.486527): incremental depth / top on the region's own z. A chain inside another is cut as its own region and
  its top of stock is the outer one's z (HasOuterPocket). Containment (path B) and an open chain closed by its line come from the same code. PORTED (Dynamic's helpers), no longer refused.
- Still refused: From outside (several chains, containment, open), air chains, open chains extended to the stock. From outside needs area-core's Core generator: after the merge.
- Checked by scenes only (two at one z, two at 0 / -2, nested 0 / -2, a 5 mm strip with a D10, an open chain): no stored Mastercam op with several chains was found to compare.
**The moves.** FUN_1802abad0 (mm l.466373-467100) copies every kernel record, only its Z shifted. OutputMotionToBnci (hst2d l.4340-4600) does not write rapid records (l.4437-4499): each
only starts a new contour marker before the next feed record. So every feed after a rapid, every piece, depth copy and region starts a group, and FUN_180045770 links the groups
(retract or clearance height, across, feed plane, plunge feed: hst_group_link). A feed record is written as its END point, so a ramp or helix begins at the end of its first record.
- Seen in stored NCI: NAKTO-BRAKE-BRACKET op 3 (retract 6, feed plane +3): all re-entries listed (12) are G0 to 6, across, down to 3, G1 down. buckle-v10 op 2 starts at Z 0.0379, not at the ramp's 0.1.
- The depth copies: each copy has its own header (FUN_1802bb260 mm l.476440-476475: depth - d, top = the copy before's depth), so an incremental feed plane follows the copy.
- PORTED (am_emit_run). buckle op 2 vs stored: max v10 1.219 -> 0.845, v11 / v12 3.314 -> 3.007 mm; p95 0.114 / 0.124 / 0.124 (was 0.115 / 0.125 / 0.125).
- Labelled: "first record" of a ramp = our first chord (Mastercam's may be a longer arc: it starts at Z 0.038 where ours starts at 0.081 on buckle-v10).
- Dynamic Mill keeps its own depth-copy links (dynamic.md: "whether each copy is its own group was not read"): the answer above says it is; NOT changed here.
**A piece the tool does not fit**: mchmm.dll on buckle-v10's model with D 20 / 40 / 200 runs without error and writes no moves; mccore run_mchutl_coreareamill_ext (0x1805978f0) then
copies the file, FUN_1802abad0 translates nothing. So the piece is left out silently, as ours did. [inference] that the run's Compute returns true on an empty result (mckernel, not read);
if false, FUN_1802b9580 -> FUN_1802b9370 would stop the whole op.
**WeaveSubdivision** (11.53): Eva +0xcb8 DECODED (mchmm.dll 1802eba0e-1802ebb6b, hst_linker.md 12): p[0] = StepMinHorizontalChange 0x1acf, p[1] its square, p[2] = StepMachTolerance 0x1acc,
p[3] = MaxHorizontalStepChange 0x1bd9, p[4] = StepContactPointChordChange 0x1ace, p[5] = StepMaxVerticalChange 0x1b3b. FUN_180111930 = the side profile segment's constructor (empty bounds
99999.99 / -2.147e30); FUN_180112410(seg, t): position t x length + start (+0x220 / +0x228), the fibre's ends clipped to the box +0x238..+0x250, length stored, ready for the drop. The
insertion loop (hz l.11725-11790) is as 11.53 says. STILL NOT PORTED, so a ball / bull tool's weave is unchanged: needs FUN_180252a70, FUN_1802538d0 (a contact word's normal), the frame of
FUN_180111ea0, and our drop for a fibre in any direction. l4's 9999 / 9999 order mismatch: fixed in 11.60.

### 11.60 The blocked choice DECODED and ported (l4's order at 9999 / 9999); the order across levels part read (items 2 and 5) (2026-12-10, branch area-link)
(hk = decomp/hmm_linker.c; FUN_1801c9500, FUN_1801c9390, FUN_18000ed10, FUN_180183b80 from a Ghidra dump.)
- **Blocked choice** FUN_1801b9490 (hk l.27988) - CORRECTION to 11.15: its param_4 is FUN_1801b90d0's local_70 = the candidates of step 1 (the previous pass's component), not
  the prerequisites. It takes the blocked choice off that list (FUN_18000ed10), scores the rest by FUN_18027a4f0 from the previous pass's end (FUN_1801c9500) and takes the first
  that is not blocked (FUN_1801c9390): **the nearest free pass of the component**. Ported in am_order and arealink_order.py. When none of them is free the old rule (nearest free
  prerequisite down the chains) stays: that is FUN_1801c34d0's place, not read [inference].
- **Step 1b**, the component is used up (FUN_1801c2f40, linker +0x380 == 0): the passes of the neighbouring toolpaths (FUN_1801c4730 = the previous pass's toolpath, FUN_1801c3cb0 =
  its neighbours' passes, FUN_1801c2b50 = those that overlap at LinkORAdjacentLevelOverlap).
- **Step 2** FUN_1801bfbd0 (hk l.32698) = FUN_1801bfd80 -> FUN_1801bff00: the passes reached from the previous one by walking neighbouring toolpaths breadth first, in direction linker
  +0xf40 and then the other, without the taken ones (+0xfb0); of them the free ones (FUN_1801bf440 = blocked), or all when none is free; the nearest by FUN_1801b9820.
- **NOT DECODED**: what makes two toolpaths neighbours (FUN_180183b80 walks an index tree, +0x70 / +0x80 / +0xc8 of the object at linker +0x1028; its builder not read), FUN_1801c2b50's
  overlap lambda, the direction +0xf40, FUN_1801c34d0. So Horizontal's order across flats (11.57) stays open.
- **Checked**: linkstart_oracle.sh (5 models x 4 starts, mchmm.dll's passes): the rule 20 / 20 runs (was 19; l4 at 9999 / 9999 14 -> 15 / 15); arealink_oracle.sh 10 / 10. buckle op 2 unchanged.

### 11.61 Core Roughing linker 0x1461 (kind 4): piece order DECODED and DLL-checked, entries partly decoded - op still refused (2026-12-10, branch area-core)
hl = decomp/hmm_link.c, hk = decomp/hmm_linker.c. DLL runs: tools/tests/areacore_oracle.sh (models c2-c6, NAKTO op 3 parameters, LinkClimbMilling
on), now with HMM_TRACE=1801be7b0:k:3,1801c1f00:k:3 and tools/tests/areacore_order.py.
1. **Prerequisite direction DECODED.** FUN_1801bd390 (hk l.31377-31385, call dis 1801bdd66) and FUN_1801be2b0 (hk l.31792-31800) pass
   FUN_1801be7b0 param_4 = 0 when the linker kind (+0x1058) is 4 and the fragment's +0x98 +0x79 (its reversed flag, the start / end
   choice of FUN_180194140 hk l.2866-2871) equals LinkReverseDirection (+0x1061, hst_linker.md 3); else 1. FUN_1801bf080 (hk, the
   pair test at its l.96-112) then looks the pair up as (P, N) instead of (N, P): for Core Roughing the pair list's direction is
   reversed against Area Clearance (11.13 item 5) - **every piece waits for the piece just outside it on its chain; the outer pieces are
   cut first** ("From outside"). Traced: r9 = 0 in every FUN_1801be7b0 call on c2-c6 (climb). c5 (no island): piece i <- piece i - 2 (the
   same side of the next outer loop; the two innermost wait for both of the loop outside them); c2: the closed loops round the island
   wait for the loop outside them, the innermost open pieces for the first closed loop ... the outermost (corner) pieces free.
   With LinkClimbMilling off (scratch run on c5) r9 is still 0 but the traced lists differ (the pieces' keys / reversed flags change):
   NOT CHECKED - the rule below was only checked with climb.
2. **Next piece DECODED (rule) and DLL-checked.** The 11.15 FragOrderer rule with kind-4 pieces: the first piece nearest the reference
   (RoundUp of the frame centre, 11.14), then each step the free piece nearest the previous piece's end; an open piece is scored by the
   distance to its start (it is entered there: it is not reversed or rotated), a closed one by its nearest point (FUN_18027a4f0,
   hst_linker.md 21.3); an open piece ends at its last point. On the DLL's own pieces with the traced prerequisites (areacore_order.py):
   **c2 34 / 34, c3 30 / 30, c4 33 / 33, c5 24 / 24, c6 42 / 42** (163 / 163; no candidate restriction of 11.18 was needed on these
   models; no equal scores occurred - c5's first step differs by 0.0004).
3. **CoreRoughingExtensionOffset (0x1d66) default DECODED.** The linking plan's defaults function FUN_1803b89d0 (hl l.17501-17517):
   `max(ToolCutterDiameterAdjusted (0x1d23) * 0.55, CoreRoughingTrimOffset (0x1d64))`, validated DDV_MinDistance(%1, TrimOffset). The
   mode-0 macro writes no 0x1d66 (FUN_18006af68's list, 11.10), so D 6 / trim 2.75 -> 3.3. FUN_18039dc40 (hl l.5432-5478) makes
   CoreRoughingExtensionBoundaries 0x1d67 from it, and FUN_1803a0c50 (hl l.7343-7430) widens the linker's working box to that
   collection's box (min / max of +0x58 .. +0x70).
4. **The plunge test DECODED.** FUN_180194140 (hk l.2860-2878): for kind 4, a fragment whose +0x68 type is not 0x13d5 / 0x13d6 and whose
   +0x78 flag is 0 is entered without a ramp when FUN_1803a3310 (hl l.8892-9250) says so: for every boundary of the trim collection
   (0x1d65 of the plan named by 0x1ab0) the nearest point to the entry point (FUN_18027a590) is closer than CoreRoughingTrimOffset / 2
   (hl l.9218-9219: `d^2 < (0.25 * off) * off`) - an entry on (near) the trim boundary, i.e. in the air outside the stock.
5. **Entries / exits MEASURED (not decoded).** c5 (all pieces open): rapid at LinkSafeZ (5) above a point outside the trim, rapid down to
   level + 1.0, feed (move type 1) to the level, a type-1 line to the piece start on the trim boundary, the cut (type 2), a type-3 line out,
   up 0.1 at feed, rapid to LinkSafeZ. The lead lines are 0.55 = ExtensionOffset - TrimOffset long on 20 / 22 pieces (0.537 on the two
   pieces 1.57 from the silhouette's corners), the two outermost pieces (touching the trim's rounded corners) get ProfileLinkRadius lead
   arcs instead. On c2-c6 (arc-fitted pieces round islands) the entries are mostly single type-1 moves then arcs, with in-piece retracts
   and re-plunges (`0000` in areacore leads output) and closed loops linked as in Area Clearance. Which construction makes the lead
   (the pass continued to the extension boundary vs a tangent extension) and the arc case: NOT DECODED (next: FUN_18039dc40's consumers
   of 0x1d67, FUN_1803a2e90 hl l.8654-8730, and the kind-4 branches of FUN_180197b80 hk l.5228).
6. **Still refused** (cam2d_dyn.c gen_dynamic): the pair list for trimmed pieces (which piece of the outer loop a piece waits for: the
   traced lists pair pieces on the same side, the writer FUN_18026dde0 runs per pass spec before / after the trim - NOT DECODED), the
   lead construction (item 5), the links inside the stock (as Area Clearance's, with its SAFE cases). EnableTrimToBoundaries (11.11
   item 4) and the CoreRoughingTrimOffset fallback's ToolFlatRadius (11.11 item 4) unchanged: NOT DECODED.

### 11.62 Core Roughing (kind 4) leads DECODED and DLL-checked; conventional order DLL-checked; pair lists on the trimmed pieces; op still refused (2026-12-10, branch area-core)

**CORRECTED by 11.75: returns 2 and 3 are swapped below, return 3 is an arc then a line, and "256 / 256" did not test it.**
1. **The lead DECODED** (replaces 11.61 item 5's "NOT DECODED" for the XY shape). FUN_1801a73c0 (hk l.15101; the lead-in call at
   l.15316, the lead-out at l.15669) takes the piece end P (fragment +0x80 / +0xa8 chosen by +0x79, l.15290-15297), the end tangent
   D pointing away from the cut (FUN_18027ad40, normalised l.15298-15303) and r = ProfileLinkRadius 0x1a7c (plan +0x11d0, hl l.5162-5169)
   and calls FUN_1801a6f70 (hk l.14944-15098):
   - E = FUN_1803a2e90(P) (hl l.8654-8890): over every fragment of the CoreRoughingExtensionBoundaries collection 0x1d67 (the trim's
     source boundaries offset by CoreRoughingExtensionOffset 0x1d66, FUN_1802efdd0 at hl l.5437-5478), the nearest point
     (FUN_18027a590), keeping the smallest d^2.
   - u = unit(E - P). r == 0 -> a line P -> E (return 1, l.14990-14995).
   - `cos(LinkMinSmoothingAngle) < -D.u` (plan +0x1150 = 0x1b26 read as an angle, hl l.4872-4873; default 175 degrees, hl l.17180-17186,
     FUN_1803b7c10, a slot of the vtable that also holds the Core linking plan's FUN_1803b89d0, mchmm.dll file offsets 0x797e38 / 0x797e28):
     an arc. The side: s = u.x D.y - u.y D.x (l.15008); centre C = P + r (-D.y, D.x) when s <= 0, else P + r (D.y, -D.x) (l.15009-15018).
     The tangent point T from E to that circle (FUN_18019b180, hk); T == P (FUN_18000b940: both coordinates `==`, objdump 18000b940 /
     1800082c0) -> return 3: a line P -> E (l.15073-15084). Otherwise (return 2, l.15030-15071): E2 = FUN_1803a2e90(C + r unit(E - C)),
     the arc ends at Q = C + r unit(E2 - C) and the lead goes on to the extension boundary from there.
   - Otherwise (the extension point within 180 - 175 = 5 degrees of straight ahead): a line P -> E (return 1, l.15091-15095).
   So the 0.55 lines of 11.61 item 5 are the distance from the trim to the extension boundary (3.3 - 2.75) straight ahead, 0.537 where
   the nearest extension point is on its rounded corner, and the outermost pieces' ProfileLinkRadius arcs are the return-2 case (the
   extension point beside, not ahead of, the piece end).
   **DLL check** (tools/tests/areacore_leads.py, in areacore_oracle.sh, HMM_TRACE=1801a6f70:O:X,1803a2e90:O): the predicted lead end (E,
   or Q for arcs) is a point of mchmm.dll's own moves: c2 43 / 43, c3 49 / 49, c4 43 / 43, c5 48 / 48, c6 73 / 73 (256 / 256: line 44,
   arc 103, return-3 line 109), c5 conventional 48 / 48.
   The Z part (rapid to LinkSafeZ over the lead end, down to level + 1.0, feed down, the lead, the cut, the lead out, up 0.1 at feed)
   stays MEASURED (11.61 item 5).
2. **Conventional (LinkClimbMilling 0) order: DLL-checked, mechanism NOT DECODED** (corrected in 11.63 item 3). c5 conventional: the 11.61 rule with the
   prerequisite direction NOT reversed (a piece waits for the pieces listed under it, instead of the reverse) gives 24 / 24; the climb
   rule gives 2 / 24 (areacore_order.py --conventional, the c5 conventional run in areacore_oracle.sh). The pair-lookup direction argument is not the cause: FUN_1801bf080 is called from 1801be916 with r9 = 0 in both runs
   (168 calls each, HMM_TRACE=1801bf080); the difference is in the traced lists themselves, i.e. in what the pass writer registers.
3. **The pair list is written on the final (trimmed) pieces.** FUN_18026dde0 (Ghidra DecompAt on ghidra_hmm, scratch; not in decomp/):
   appends (pass id, id) for every id of the given list to the vector at +0x158 and sorts it (FUN_18014c8b0). Its caller FUN_180406b00
   (hp l.2221, hz l.9210) does that once per pass spec with the spec's +0x38 / +0x40 id list. The traced keys map 1:1 onto TAG 1's
   pieces on c2-c6 (163 keys = 163 pieces, the assertion in areacore_order.py), so the ids are the trimmed pieces'. Which trimmed piece
   lists which (the +0x38 lists of the Core Roughing Passes plan 0x1460): NOT DECODED - the port cannot make the lists, so the order rule
   (11.61) cannot run on the port's own pieces yet.
4. **Still refused** (cam2d_dyn.c gen_dynamic): the pair lists (item 3), the conventional mechanism (item 2), the Z part of the lead
   (measured only), the links inside the stock (Area Clearance's rules not yet checked on Core runs: NOT DONE), EnableTrimToBoundaries' default and the
   ToolFlatRadius fallback (11.11 item 4: unchanged, NOT DECODED). End-to-end vs the DLL / stored NCI: not run (op refused).

### 11.63 Core Roughing prerequisite lists: rule DLL-checked 163 / 163 (direction NOT DECODED); conventional's lists explained; lead Z narrowed; op still refused (2026-12-10, branch area-core)
hl / hk / hp / hz / hv = decomp/hmm_link.c / hmm_linker.c / hmm_pass0.c / hmm_zplan.c / hmm_vorlib.c; **decomp/hmm_pairs.c** = the Ghidra
DecompAt of FUN_18026dde0 (local, decomp/ is not committed). No corpus NCI has an Area Mill / Core Roughing operation
(<mastercam-samples>/net/TRIAGE_ops_detail.tsv lists none), so every check here is against mchmm.dll under peloader.
1. **The writer runs on Core.** HMM_TRACE=180406b00,180555f60,18054ec00,18026dde0 on c5: FUN_180406b00 (hp l.1717) runs once, FUN_180555f60
   once, FUN_18026dde0 33 times = once per pass spec (33 = the port's 33 passes before the trim). FUN_18026dde0 (hmm_pairs.c): for each id c
   of the spec's list push (this pass, c) onto +0x158, then sort (FUN_18014c8b0). The pass writer clips each spec's loop to the trim (11.11
   item 3: FUN_18040dc80 hz l.13397-13409 against +0x120), so the pieces of one spec share its item and its pairs.
2. **The lists.** FUN_1801be7b0 (hk l.31849) takes the candidates from FUN_1801c1df0 = the +0x398 lists FUN_1801bb970 fills with the overlap
   test FUN_1801c2940 -> FUN_1801c2300 (hk l.34418-34738: FUN_18027a8d0 at d^2 with d = plan +0x10e8) and keeps those joined by a pair
   (11.13 items 2-3). +0x10e8 = LinkORSameLevelOverlap 0x1b10 = `2.0 * EvaluateR(MachiningPasses, MinOffset) * 1.1` (FUN_1803b5420 hl
   l.16440-16456): the Core Roughing linking plan's ctor FUN_1803b8890 calls FUN_1803b5420 (call at 1803b896a, objdump), so Core has
   Area Clearance's ordering defaults: 2 x 1.1 x 1.485 = 3.267 on c2-c6.
   **Rule (DLL-checked):** piece P lists the pieces N of its pass's chain neighbour on the outer loop's side whose closest points are within
   0x1b10: without islands (c5: the outer loop's chain) N's pass is P's chain predecessor (port `below`); with islands (c2, c3, c4, c6: the
   pieces inside the trim are on the islands' chains) P's pass is N's predecessor. Each boundary loop is its own t = 0 pass at the start of
   its chain (as Area Clearance's type-4 start, hv l.14893-14900): the island loops' t = 0 pieces list the next pass (traced; c4's two
   islands: each lists its own). tools/tests/areacore_pre.py (in areacore_oracle.sh) builds the lists from **our** pieces (cam_cli
   areacore-model with AREACORE_IDS=1) and compares them with the traced ones: c2 34 / 34, c3 30 / 30, c4 33 / 33, c5 24 / 24, c6 42 / 42.
   **NOT DECODED:** why the islands' chains list the other way: the writer (11.13 item 5) gives a pass its chain's previous pass, which on
   an island's chain (run outward from the island, hv l.14893-14934) is the inner one - the traced lists have the outer one. So the rule
   is labelled DLL-checked, not decoded; a case with outer-loop and island pieces both inside the trim (or a merged chain's pieces) is not
   in the oracle set.
   Port change (viewer/area_mill.c, rule 3 without bnd = Core Roughing only): each boundary loop's t = 0 pass gets its own id, and its
   chain starts from it (am_chain_r3's gl[u], am_passes splits the t = 0 loops per loop); the pieces are unchanged (c2-c6 dumps equal but
   for the pass count, e.g. c2 78 -> 79 passes, 34 pieces).
3. **Conventional (LinkClimbMilling 0) - 11.62 item 2 corrected.** In the conventional run the linker's fragment keys run in the reverse of
   TAG 1's piece order: mapped by rank as in climb, the traced lists would have the outermost piece list two pieces 49 mm apart, which the
   overlap test (item 2) excludes; mapped in reverse, the lists are the climb run's, and the climb order rule (11.61, reversed pair
   direction) gives 24 / 24. areacore_order.py --conventional now maps the keys in reverse instead of turning the prerequisites round.
   Why the keys reverse (the linker reversing every fragment, +0x79): not traced further.
4. **Lead Z: narrowed, NOT DECODED.** The entry's rapid down to level + 1.0 then feed to the level does not move with: OffsetDistance on the
   Bounding Box (2 -> still 1.0), L:ProfileLinkClearance=2 (0x1a83, default 1.0 in FUN_1803b6390 hl l.16730-16735 - a slot of the Core
   linking plan's vtable), L:LinkZClearance=3, LinkRetractStyle 1 (which moves the retract top from LinkSafeZ to 2.2). L:LinkSafeZ=7 moves
   the rapid top (5 -> 7). The 1.0's source stays NOT DECODED; the exit's +0.1 likewise.
5. **Still refused**: the lead Z (item 4), the island-chain direction (item 2), in-stock links on Core runs (not checked), EnableTrimTo-
   Boundaries' default / the ToolFlatRadius fallback (11.11 item 4, unchanged). The refusal in cam2d_dyn.c gen_dynamic stays.
6. **Lead Z DECODED in part, DLL-checked (2026-12-10, later).** FUN_1801a73c0 (hk l.15101; lead-in block hk l.15455-15484, lead-out
   the same at l.15900-15930): h = d + LinkRampHeightOffset (linker +0x1170 = 0x1b2c, hl l.4883; the 2D macro's RampHeightOffset), d = 0 when
   plan +0x1108 is set, else the value from FUN_1801af3d0 minus the fragment's +0xb0 (l.15451-15457); when h > 0 the approach point is
   lifted to z + max(1.0, h) (the constant 0x3ff0000000000000, l.15480-15484) - the rapid-down height - and the lead-out ends at z + h.
   DLL runs on c5 (scratch rh3 / rh05): RampHeightOffset 0 -> approach level + 1.0, exit level + 0.1; 0.5 -> 1.0 / 0.6; 3 -> 3.1 / 3.1. So
   h = RampHeightOffset + 0.1 here; the 0.1 is d - which term of FUN_1801af3d0 gives it (11.9's +0x1240 = max(Stepdown, MachStepover) = 0.1
   with the 2D macro is the likely one) is NOT DECODED; the port may use h = RampHeightOffset + 0.1 as DLL-checked (3 values) only.
7. **Handoff (what is next, exact places).**
   - Island-chain direction (item 2): read FUN_180555f60 hv l.15123-15260 (the start loop: l.103 / l.131 / l.134 of the function call
     FUN_180555960 with the node's +0x48 / +0x50 edge) and FUN_180555960 hv l.14866-15122 (type-4 start l.14893-14900, type-3 node list
     l.14905, the end node append FUN_18013a550 l.15112): find whether island chains run node -> island (the start order sorted by radius
     in FUN_180555f60) - that would make the outward lists the writer's "previous pass". Trace: HMM_TRACE=180555960:k on c2 with
     r9 / [rdx] = the start node; compare its +0x18 type (3 / 4) with the spec order.
   - Lead Z: the d term (FUN_1801af3d0, hk; plan +0x1108 = ?, set in FUN_1803a0c50's reader hl l.4700-4900).
   - In-stock links on Core runs: run tools/tests/arealink_oracle.sh's arealink-check on a Core .hmm (c2 / c6 have closed pieces and
     in-piece retracts) - not started.
   - Port: AmCore (viewer/cam2d_area.c am_core_geometry) has pieces + piece_id / piece_below; the order rule = tools/tests/
     areacore_order.py (prerequisites from areacore_pre.py's rule, reversed for climb, FUN_1801bd390 hk l.31377-31385), leads =
     areacore_leads.py's rule (FUN_1801a6f70 hk l.14944), the extension boundary = trim source offset by 0x1d66 (hl l.17501-17517). Then
     lift the refusal in cam2d_dyn.c gen_dynamic and compare with hmm_area_oracle.py --core moves.
   - EnableTrimToBoundaries default / ToolFlatRadius: unchanged (11.11 item 4).

### 11.64 Core Roughing: the prerequisite direction DECODED; the lead heights' 0.1 = linker +0x1240 DECODED (2026-12-10, branch area-core)
hk / hl / hv = decomp/hmm_linker.c / hmm_link.c / hmm_vorlib.c; **d2** = Ghidra DecompAt of FUN_1802ed680, **d1** = of FUN_18026fb30 /
FUN_18026fec0 / FUN_180270470 / FUN_1801af3d0 (ghidra_hmm, scratch; not in decomp/). DLL runs: hmm_area_oracle.py --core with
areacore_oracle.sh's nakto3.params; tracer additions (tools/peloader/hmm_link.c): `:I` = the int vector {int *p; n} at r8, and `:n` lines now
also print r9 / r10.
1. **Island chains list outward - DECODED** (11.63 item 2 / item 7's first point). Three facts, each traced:
   - The writer is the same on every chain. HMM_TRACE=18026dde0:I on c2: 79 specs; spec 0 and 24 list nothing (the two loops' t = 0
     specs), every other spec lists its chain predecessor (n=1, i - 1), the specs after the merge node list both chain ends (45, 58: {23, 44}),
     71 / 73 list 57, 75 / 77 list 70. HMM_TRACE=180555960:O: the chain of specs 0..23 starts at the vertex node (179.99, 123.69) = the
     expanded box's corner, 24..44 at (22.47, 11.71) = the island's corner. So the island chain runs from the island outward (hv l.14893-
     14900 as 11.13 item 5) and lists its inner neighbour, as the box chain does; FUN_18026fb30 / FUN_18026fec0 (d1) copy the pairs
     unchanged (FUN_180270470: a vector copy; Eva +0xff0 only selects CTessToolpathHorizontalArea).
   - The lookup is per piece (FUN_1801bd390 hk l.31377-31385, dis 1801bdd2d-1801bdd55): param_4 = 0 when the linker kind is 4 and the
     fragment's +0x98 +0x79 equals LinkReverseDirection (+0x1061), else 1; FUN_1801bf080 (dis 1801bf2a9-1801bf32e) then finds the pair
     as (P.item, N.item) for 0, as (N.item, P.item) for 1. Traced (:n at 1801bdd48 = +0x79, 1801bf2ae / 1801bf2f0 = the loop taken,
     1801bf335 = a match with r9 = N.item, r10 = P.item): c5 climb +0x79 = 0 on all 168 calls, r9 = 0; c2 climb +0x79 = 1 (217), r9 = 1,
     only the (N, P) loop runs and the matches are (P, N) = (24, 25), (25, 26), ... (the island's t = 0 piece waits for spec 25); c4 r9 = 1
     (211); c5 conventional +0x79 = 1, r9 = 0 (11.63), so +0x1061 = 0 for climb and 1 for conventional.
   - Where +0x79 differs: FUN_1802ed680 (d2, the passes plan's output; the reverse at its call 1802edfd3): for a plan of type 0x1460,
     when **no** output fragment lies on an item of type 0x1e / 0x1f (a boundary loop = a loop's t = 0 spec, hv_offset_specs) every
     fragment is replaced by its reverse (FUN_180281840 hmm_linker_x2.c l.3584-3660: a copy with +0x79 = !+0x79); otherwise none.
     HMM_TRACE=180281840: c5 (the box's t = 0 loop lies outside the trim) 24 calls, all from 1802edfd3; c2 none.
   So: **P waits for its chain predecessor when the Core output was reversed (no t = 0 piece), else for its successor** - both the next
   pass outward on these models (c5: the box chain; c2-c4, c6: the island chains). Conventional flips +0x79 and +0x1061 together, so the
   direction does not change with LinkClimbMilling (11.63 item 3's key reversal is separate). areacore_pre.py now takes the direction from
   this rule (a t = 0 piece in our output) instead of "the model has islands": c2 34 / 34, c3 30 / 30, c4 33 / 33, c5 24 / 24, c6 42 / 42.
   The same reversal sets the cut direction: the DLL cuts every piece in its TAG 1 order with climb (cutdir check on c2 / c4 / c5 / c6,
   scratch) and against it with conventional (c5); TAG 1 pieces run clockwise about the island (c2-c4, c6) and about the box centre (c5).
2. **The 0.1 of the lead heights = linker +0x1240 - DECODED, and 11.63 item 6 corrected.**
   - FUN_1801af3d0 (d1): for a fragment of type 0x13fa: LinkRampHeightOffset (+0x1170) + frag z; otherwise, when the toolpath's parent list
     (+0x430 +0x70 map) is empty: (float) RampHeightOffset (+0x11a4, param 0x1a54, hl l.5096) + **+0x1240** + the z of the fragment's end
     (+0xb0 / +0x88 by +0x79); else max(frag z, the parent toolpath's +0x88). +0x1240 = max(Stepdown 0x1ada, MachStepover 0x1ad9) (hl
     l.4892-4899); the 2D macro FUN_18006af68 writes neither (its list: ProfileRampStyle, HelixDiameter, MaxRampAngle, RampHeightOffset,
     MinProfileRampDiameter, LinkRetractStyle, LinkClimbMilling, LinkMaxStayOnSurface, ProfileLinkRadius, MinProfileDiameter,
     EnableMaxCuttingDist, MaxCuttingDist, LinkStartX / Y, LinkVerticalLeadIn / OutRadius - no LinkRampHeightOffset either), so the plan
     default 0.1 mm (11.9). Traced (HMM_TRACE=1801af3d0, :n at 1801a793f / 1801a864e): only the lead-in (call 1801a793a) and lead-out
     (1801a8649) call it, returning level + 0.1 (RampHeightOffset 0) and level + 0.6 (0.5).
   - The lead-in (dis 1801a7946-1801a79f0): h_in = (+0x1108 ? 0 : FUN_1801af3d0 - z) + LinkRampHeightOffset; +0x1108 = (LinkRetractStyle
     != 0) (dis 18039cedc-18039cee4; 0x1b1b = LinkRetractStyle, hmm_params_reg.c l.1829-1830), set by the macro's 2: traced branch
     1801a795c (24 / 24) and h_in = 0 (:n 1801a7985 xmm1) with the Core plan's LinkRampHeightOffset default 0 (FUN_1803b7c10 hl
     l.17234-17238): the lead-in is **not** lifted (branch 1801a79ec: its start at the level). With L:LinkRampHeightOffset=0.7 h_in = 0.7
     and the lead start goes to level + max(1.0, 0.7) (:n 1801a79c6 = 1.0005) - that is 11.63 item 6's max(1.0, h); it is not the
     rapid-down height.
   - The lead-out (dis 1801a8649-1801a866b): h_out = FUN_1801af3d0 + LinkRampHeightOffset - z, no +0x1108 test: **exit = level +
     RampHeightOffset + +0x1240 (+ LinkRampHeightOffset)**. DLL runs on c5 (scratch z/): Stepdown 0.3 -> exit + 0.3 (24 / 24); with
     LinkRampHeightOffset 0.7 the lead-out itself climbs to + 1.0 and the exit is + 1.1 (RampHeightOffset 0) / + 1.6 (0.5) - not on the
     2D macro's path (it writes no LinkRampHeightOffset), not ported.
   - The rapid-down height before each lead-in (level + 1.0 in the 2D macro's runs) is therefore **not** made by FUN_1801a73c0. Measured on
     c5 over 6 runs: level + max(1.0, RampHeightOffset + +0x1240 + LinkRampHeightOffset) (RHO 0 / 0.5 / 3 -> 1.0 / 1.0 / 3.1; Stepdown
     0.3 -> 1.0; LRHO 0.7 -> 1.0, with RHO 0.5 -> 1.3). Its source (the function that writes that point and its 1.0) is NOT DECODED; it is
     not ProfileLinkClearance / LinkZClearance / OffsetDistance (11.63 item 4). LinkRetractStyle 0 changes the whole retract (approach
     3.29 / exit 3.31 on c5): only LinkRetractStyle 2 (the macro's value for Area Mill, area_mill.c) is checked.
   For the port (2D macro values): exit = level + RampHeightOffset + 0.1 mm (decoded); rapid down to level + max(1.0, RampHeightOffset +
   0.1) (DLL-checked, source NOT DECODED).

### 11.65 Core Roughing links inside the stock: Area Clearance's rules checked on Core DLL runs (2026-12-10, branch area-core)
1. **Which link each transition gets** (HMM_TRACE=1801a1d70,1801aa2a0,1801aabe0,1801a9e50,1801a9740,1801ab9a0,1801a73c0 on c2 / c4):
   FUN_1801a9e50 runs once per transition (c2 33 = 34 pieces - 1; c4 32); it calls the retract FUN_1801a1d70 (kind 2, from 1801aa1a0) 21
   times on both, and FUN_1801aa2a0 (kind 4, 11.12 item 5) 12 / 11 times; FUN_1801aabe0 (kind 5) never. Every retract calls the lead
   FUN_1801a73c0 (from 1801a276d: the lead-out of the piece left and the lead-in of the next), and the first piece's entry calls it once
   from FUN_180194140 (180194679). The kind-4 links are the transitions onto a closed piece (c2: 12 closed pieces, 12 kind-4 links); the
   retracts join open pieces (their ends lie on the trim, 51 mm and more apart on c5). Move signatures between cut runs (scratch trans.py):
   every retract = lead-out arcs (type 3), up at feed (to level + h, 11.64 item 2), to LinkSafeZ, across, down to level + max(1.0, h),
   feed (type 1) to the level, lead-in (type 1).
2. **The kind-4 links reproduce** with cam_cli arealink-check in a Core mode (AREALINK_CORE=1: the region is everything but the islands
   grown by D / 2 - the Core region box is far larger than these links -, a link counts only when both ends lie on TAG 1 pieces, and after an
   open piece the entry reference is that piece's last point, 11.61 item 2): profile links (FUN_1801acc30, am_profile_link) c2 12 / 12, c3
   5 / 5, c4 10 / 11, c6 5 / 5; entry points (nearest point + ProfileLinkAdvanceRound, am_enter_at) c2 12 / 12, c3 5 / 5, c4 10 / 11, c6
   5 / 5 (32 / 33 each). The c4 miss is one link 0.0012 mm long onto the next loop's first vertex P0 (the DLL enters at P0 - the advance
   stops at the fragment's end, 11.19 -; the checker's orientation of that loop puts ours 1.11 past it). c5 has none (no closed piece).
3. **In-stock entry (c4, one case)**: a piece whose start is not on the trim (the merge piece between c4's islands) is reached by kind 4,
   FUN_1801aa2a0's profile link fails, and McHmm's fallback is the ramp re-entry FUN_1801ab9a0 (from 1801aaa54): the piece left ends with
   a vertical move up h (type 3, no lead: its end is not on the trim), retract, and a profile ramp on the fragment FUN_1801af630 picks (the
   checker's ramp-fragment test: 1 / 1). That is Area Clearance's rule (11.12 item 5, 11.29) unchanged.
4. **SAFE cases left**: none occurred on c2-c6. Those that can occur are Area Clearance's: FUN_1801ae2d0 / FUN_1801ae890 (the profile link
   between the loops' closest points / via a third fragment, after FUN_1801acc30 fails) NOT DECODED, and a kind-2 retract from or onto a
   piece end that is not on the trim (not seen: FUN_1801a73c0's lead from such an end is NOT CHECKED) - the port refuses or keeps those as
   in 11.66.

### 11.66 Core Roughing linker PORTED, the op generated (DLL-checked only); EnableTrimToBoundaries' value and the trim-offset fallback DLL-measured (2026-12-10, branch area-core)
1. **Port** (viewer/cam2d_area.c am_core_link / gen_area_core; the refusal in cam2d_dyn.c gen_dynamic lifted for mode 0). Every step
   cites its source in the code: piece direction (the passes plan's loop direction, kept through the trim clip - the clipper handed open
   pieces back reversed; FUN_1802ed680's all-reverse when no t = 0 piece, 11.64 item 1; conventional reverses again, 11.63 item 3),
   prerequisites (0x1b10 = 2.2 MinOffset + the chain neighbour by that direction, 11.63 / 11.64), order (11.61 item 2; the key order is our
   piece order in both modes - DLL-checked on c5conv's first piece; scores equal within 1e-6 mm = a tie, our offsets' rounding), link kind
   (kind 4 = am_profile_link onto a closed piece entered at am_enter_at's point, kind 2 = lead-out, up h, retract, across, down to
   level + max(1.0 mm, h), feed, lead-in; DLL-measured 11.65 item 1), leads FUN_1801a6f70 (11.62), extension boundary = silhouette offset by
   max(0.55 D, trim offset) (FUN_18039dc40 / FUN_1803b89d0), h = RampHeightOffset + 0.1 mm (11.64 item 2), depth copies as gen_area_hmm.
   Refused with NOT DECODED / NOT PORTED messages: a piece starting inside the stock (kind 4 fails -> the ramp re-entry FUN_1801ab9a0 on
   the Core path), a failed kind-4 profile link (FUN_1801ae2d0 / ae890), a closed piece farther than LinkMaxStayOnSurface, a retract from
   a piece end not on the trim, Skip pockets smaller than (MinProfileDiameter), entry chains (unchanged), stock to leave (unchanged).
2. **End to end against mchmm.dll** (tools/tests/areacore_e2e.py, run by areacore_oracle.sh "e2e" lines; cam_cli areacore-run on the
   oracle's models, PLR 0.37125, LinkMaxStayOnSurface 6). DLL-ONLY: no Mastercam NCI with a Core Roughing op exists in the sample corpus
   (rt_area_core / rt_area_core_new are our own scenes). Plunge points in order (0.1 mm / 0.5 mm), retracts, level path both ways
   p50 / p95 / max, approach / exit heights:
   - c2 14 / 22 of 22, retracts 22 / 22, path 0.012 / 0.230 / 0.410 and 0.006 / 0.178 / 0.427, approach 1.0 exit 0.1 both;
   - c3 16 / 24 of 25, retracts 25 / 25, path 0.009 / 0.315 / 0.781 and 0.006 / 0.153 / 0.696;
   - c4 0 / 11 of 23 (ours 21), retracts 23 / 21 - the pass geometry's known c4 difference (three loops merging, 32 vs 33 pieces, 11.11
     item 6): our merge piece differs, so the DLL's in-stock ramp re-entry does not arise in ours;
   - c5 22 / 22 of 24, retracts 24 / 24, path 0.003 / 0.004 / 0.004 and 0.049 / 0.500 / 0.547; c5 conventional the same 22 / 22;
   - c6 7 / 34 of 37, retracts 37 / 37, path 0.010 / 0.593 / 1.183 and 0.008 / 0.156 / 0.650.
   The piece order matches wherever the pieces do; the 0.1 - 0.5 mm plunge offsets are the lead ends. Their cause, measured: the DLL's
   extension boundary (traced FUN_1803a2e90 returns on c5) lies 3.300 from the stock along the sides but 2.66 from the corners - a chordal
   polyline from the weave extraction (FUN_1802efdd0 -> FUN_180131810 fibres, FUN_180124580), where the port offsets round. That
   extraction is NOT DECODED here (next: FUN_180124580's fibre spacing on 0x1d67); it moves the corner leads (c5's 2 misses) and, with
   the pieces' own 0.05 - 0.3 mm (11.11 item 6), the rest.
3. **Rapid-down height** level + max(1.0 mm, h): DLL-measured (11.64 item 2), its writer NOT DECODED.
4. **EnableTrimToBoundaries 0x1b3f** (11.11 item 4): traced in the DLL's own Core run (c5, HMM_TRACE=1803fb59b:n,1803fb5b3:n,1803fb5cb:n,
   180388fc0): the evaluator cache misses (FUN_180139ef0 al = 0), FUN_18013a050 finds 0x1b3f in the evaluator plan's own map (FUN_180388fc0
   returns 1 at the top level - not from an input plan) and the value is true (FUN_1802ef450 called from 1803fb5d7). The macro passes no
   EnableTrimToBoundaries (CreatePlan 5216's list, the same names as Mastercam's 2D mode-0 macro, mk l.83443-83565), so it is the plan's
   creation-time default: true, not an uninitialised byte. DLL-measured; the code that fills the map at plan creation is NOT DECODED (the
   only .rdata hit of the id, 0x18086a898, is a (id, 0x0b, n) table, not read). The port always trims (as before), now cited.
5. **CoreRoughingTrimOffset fallback** (D / 2 - 10 tol <= the system tolerance: the macro writes no 0x1d64, mk l.83339-83349):
   McHmm's default max(0, MaxOffset - ToolFlatRadius) (FUN_1803132a0 hp l.1497-1508) with ToolFlatRadius = D / 2 - ToolCornerRadius,
   DLL-measured on c5 without CoreRoughingTrimOffset (D 6, MaxOffset 2.7): corner 1 -> the cuts reach 0.700 past the stock, corner 0.3
   -> 0.000 (with 2.75 given: 2.750). Ported (am_core_geometry); the refusal is gone. Where ToolFlatRadius is computed is not read (the
   value is measured on a flat-bottom bull tool, ToolToolType 1).
6. **Final checks after merging area-link 786a5aa2** (218d365a + this commit): areacore_oracle.sh geometry / order / leads / pre unchanged
   (c2 34 / 34 ... c6 42 / 42; leads 43 / 49 / 43 / 48 / 73 all equal), e2e as item 2; arealink_oracle.sh links 148 / 148, entries
   147 / 148 (= area-link); arearough_oracle.sh level 20.831 / 20.800, p95 1.608 / 1.613 (unchanged); op_compare on the 25 Area Mill
   scenes: 2 differ, not blessed - rt_area_core and rt_area_core_new: the message is now the existing stock-to-leave refusal (both
   scenes - NAKTO op 3 and the new-part scene - have stock to leave on walls, NOT DECODED for mode 0, 11.11) instead of the lifted
   linker refusal. gen_arearough no longer differs (area-link blessed it, 39cc9d78). So no stored or scene op generates a Core toolpath
   yet; the op generates when stock to leave is 0.
7. **Handoff (2026-12-10, context full) - the coordinator's next queue for area-core, in order, with starting points:**
   (1) Stock to leave on walls in mode 0 (blocks NAKTO op 3 and rt_area_core_new; refusal in am_core_geometry, "with stock to leave on
       walls"). formats/stock_to_leave.md is NOT on area-core: it is on branch stock-leave (67199291). Its row "Area Mill" says
       Mastercam applies 0x2e0 in PackageSomething's bound sets (ComputeOffsetsAtDepth 0x18029f010 / FUN_1801ac7e0, area_mill.md 4) and
       marks it "owned by the area-link agent" (open items 1 and 7 there) - check with the coordinator that area-core may take it. For the
       Core path: the macro writes ToolThicknessXY / Z = 0 (11.11), so the stock must reach McHmm through the region / island layers
       (FUN_18029d3e0 layers -> FUN_1802a9c60 expansion; the silhouette and trim are built from them). DLL check: hmm_area_oracle.py
       --core takes the model's layers, so offset the HOLE / ISLAND inputs as the decoded rule says and compare with areacore_oracle.sh.
   (2) The Core ramp re-entry: FUN_1801ab9a0 (called from 1801aaa54 in FUN_1801aa2a0 after the profile link fails); c4's DLL run has
       one (11.65 item 3: vertical type-3 up 0.1, retract to LinkSafeZ, down to 0.2 rapid, feed 0.1, ramp arc r 5.23 onto the piece at
       55.23, 23.55; ramp fragment by FUN_1801af630 = area-link's area_mill_ramp_pick). Port into am_core_link where it now refuses
       "a piece starting inside the stock". c4's pieces differ from the DLL's (item 5) so check it on the DLL's own c4 pieces first.
   (3) FUN_1801ae2d0 / FUN_1801ae890 (profile link between the loops' closest points / via a third fragment; refused in am_core_link and
       in gen_area_hmm).
   (4) Read the writers that replace two DLL measurements: the rapid-down height level + max(1.0 mm, h) (not FUN_1801a73c0; look in
       FUN_1801a1d70's retract after 1801aa1a0, and FUN_180194140 for the first entry) and the link-kind branch in FUN_1801a9e50
       (closed piece -> FUN_1801aa2a0, open -> FUN_1801a1d70 from 1801aa1a0).
   (5) c4's pass geometry where three loops merge (32 vs 33 pieces, 11.11 item 6): area-link's hv_passes (Voronoi chain, 11.30) may now
       give the exact merge; am_core_geometry still calls area_mill_passes_loops (grid).
   NOT for area-core: the weave / extension-boundary corners (item 2 above) - area-link ports the weave drop float for float (11.33 (g1));
   when it lands, merge area-link and build the chordal extension boundary on it (FUN_180124580's fibre spacing on 0x1d67).
   Do not bless rt_area_core / rt_area_core_new (the coordinator puts them to the user).

### 11.67 Core Roughing: stock to leave on walls DECODED (mcmill FUN_1801ac7e0 with From outside) and ported; DLL-checked on the offset layers (2026-12-10, branch area-core)
mm = decomp/mcmill_all.c, mh = decomp/mcmill_hst2d.c, dis = objdump of ~/mastercam-re/files/mcmill.dll. Ownership: this is the Area Mill row of
formats/stock_to_leave.md (branch stock-leave, open items 1 / 7: "owned by the area-link agent") - for Core Roughing (mode 0) area-core owns it now.
1. **Where the stock goes.** The 2D macro gives McHmm ToolThicknessXY / Z = 0 (11.11), so the stock reaches McHmm only through the layers. CHST2DProcess::
   PackageSomething (mm l.469868; the per-level part l.470091-470110, dis 1802b22e0-1802b2396), for every machining region:
   - ComputeOffsetsAtDepth (mm l.457369) with the taper flag this[0x98] clear: both values = the wall stock +0x150 (record 0x2e0); the first
     x -1 when +0x16c (set only by open machining / air chains, hst2d_regions_decode.md 1.7-1.8);
   - plus the CHST2DBase vtable +0x38 term: CHST2DStandard's slot [7] = FUN_1802a70c0 (decomp/hst2d_regions/vt_hst2d.txt), dis 1802a70c0
     `xorps xmm0, xmm0; ret` = 0.0 (CHST2DDynamic's FUN_1802a70d0 is the rest-material term, not Area Mill's);
   - base+0x5a -> 0, base+0x5b -> x -1 (containment / open chains only, PackageMachiningRegion, hst2d_regions_decode.md 1.3);
   - so with closed chains d = +s; the islands get the second value s (xmm3 = [rbp-0x40] at 1802b2364); FUN_1801ac7e0(&region, &islands, d, s,
     1e-12) (xmm10 = the 1e-12 tolerance) is called when |d| or |s| > 1e-12.
2. **FUN_1801ac7e0** (mh l.17164-17550) with Area Mill's style 1 (op +0x11c0 = record 0x1228 != 2) and record 0x1567 = 1 (op +0x14ff, From
   outside = Core Roughing, 11.11):
   - region, d > tol: MCCECalcOffset(1, d, region, 0x101, ..) and the piece of greatest pock_ccw kept (mh l.17427-17476) = the region grown by s
     (as the ported mcce_wall_region's "(d > 0) == from_out" case, viewer/mcce_dyn.c);
   - region, d < -tol: FUN_1801abf80's dummy box + MCCECalcOffset(|d|), every piece but the box kept (mh l.17372-17420) = inset by |s|;
   - islands, s > tol: each island MCCECalcOffset(1, s, island, 0x101) (mh l.17281-17321) = grown by s (mcce_grow_islands, the DLL's own offset
     measured there); s < -tol: the dummy box (mh l.17194-17278) = inset by |s|.
   The layer file (FUN_18029d3e0, 4) then holds those polygons, arcs chorded at record 0x1288 (FUN_1802a1670 mm l.459488-459496), and every
   McHmm input built from the layers moves with them: the expansion boxes (FUN_1802a9c60), the silhouette, the region box, the trim and the
   extension boundary, the islands' avoid region.
3. **Port** (viewer/cam2d_area.c am_core_geometry, the refusal "with stock to leave on walls" removed): the region (the union of the machining
   chains) offset by s with round joins, the largest piece kept (s < 0: several pieces = several work items, PackageSomething l.470153-470200 -
   refused NOT PORTED); each island offset by s on its own; arc tolerance = record 0x1288 (the layer chord tolerance); then the geometry as before
   with ToolThicknessXY 0 (the islands' tool-centre offset R only). Ours: Clipper's round offset for MCCECalcOffset's arcs.
4. **DLL check** (areacore_oracle.sh, new runs `cNsS`): the DLL gets the layers the rule gives, built independently by tools/tests/areacore_stock.py
   (the rectangles with quarter arcs of radius s at the corners, chorded by the layer rule) through hmm_area_oracle.py's new PFLOOR / PISLAND model
   (a floor fan + island prisms; checked against the grid model on c2: identical passes, areacore_cmp 0.0519 / 0.0605 both); the port runs on the
   raw rectangles with AREACORE_STOCK = s (cam_cli areacore-model / areacore-run). Results (pieces DLL / ours, distances both ways p95; rules on
   the DLL's own pieces; e2e plunges 0.1 / 0.5 mm):
   - s 1: c2 34 / 34, 0.111 / 0.092, order 34 / 34, leads 45 / 45, pre 34 / 34, e2e 17 / 20 of 23 (ours 22); c3 31 / 30, 0.173 / 0.165, order
     31 / 31, leads 51 / 51, pre 29 / 31, e2e 9 / 18 of 26; c4 33 / 31 (the three-loop merge, 11.11 item 6), order 29 / 33, leads 47 / 47, e2e
     refused (a piece starting inside the stock: the ramp re-entry, 11.68); **c5 24 / 24, 0.011 / 0.011, order 24 / 24, leads 48 / 48, pre 24 / 24,
     e2e 22 / 24 of 24**;
   - s 0.5: c2 34 / 34, 0.165 / 0.150, order / leads / pre all equal, e2e 0 / 0 of 22 (the symmetric model's first-piece tie falls the other way:
     DLL and ours start at mirrored corners); c3 31 / 30, e2e 0 / 0 (the missing piece changes the first piece); c4 32 / 32, e2e 0 / 15 of 22;
     c5 26 / 24, ref->ours max 1.48: the DLL's two extra pieces are the box's innermost pass collapsed onto the medial axis (y 24.995, the
     box 81 x 51) - the grid passes (area_mill_passes_loops, 11.11 item 3, ours) drop a zero-area pass.
   The order / lead / prerequisite rules hold on every stock run on the DLL's own pieces (c4s1's 29 / 33 is the merge); the remaining
   differences are the pass geometry's known ones (11.11 item 6, 11.66 item 2), not the stock rule. No licence query (LIC-1 not used).
5. **Effect on the stored op / scenes**: NAKTO op 3 (stock on walls) now generates (cam_cli PART areacore 3: 76 passes, 29 pieces, before the
   refusal); rt_area_core / rt_area_core_new: see the final checks.

### 11.68 Core Roughing links: the link-kind branch read; FUN_1801ae2d0 DECODED and ported; FUN_1801ae890 and the ramp re-entry NOT DECODED; the rapid-down writer not found (2026-12-10, branch area-core)
hk = decomp/hmm_linker.c; d_closest = Ghidra DecompAt of FUN_18001d060 (ghidra_hmm, scratch, not kept).
1. **The link-kind branch FUN_1801a9e50** (hk l.16996-17167, replaces 11.65 item 1's measurement): target closed (+0x78): kind 4 ->
   FUN_1801aa2a0, else FUN_1801aabe0 (kind 5). Target open: kind 4 -> FUN_1801adee0 from the previous end (+0x80 / +0xa8 by +0x79) to the
   target's start, param -1.0; success = the stay-down link; otherwise (and for any other kind) the retract FUN_1801a1d70 with kind 2
   (call 1801aa19b). **Checked against the DLL and NOT taken over:** built with the port's link region (T0), FUN_1801adee0 would stay down on
   3 of c5's open -> open transitions (and 1 on c6, 3 / 21 retracts lost) where mchmm.dll retracts every one (c5 24 / 24). So on Core either
   the kind passed is not 4 for these transitions (FUN_1801c05c0's kind, 11.12 item 4) or FUN_1801adee0's region set +0x3b8
   [FUN_1801795d0(+0x280, region)] rejects them - NOT DECODED; am_core_link keeps the DLL-measured retract (comment in the code).
2. **FUN_1801ae2d0** (hk l.20025-20297) - DECODED: both fragments flagged +0xb9, the same z (+0xb0), both toolpath frags closed (+0x78), else
   fails (l.20107-20110); FUN_18001d060 (d_closest: every piece of A against every piece of B through FUN_18001e560's parallel lambda, the
   best pair kept) gives P_A / P_B; FUN_1801adee0(from, P_A, to, P_B, .., -1.0) makes the profile link; with param_6 = 1 and A's end != P_A
   (FUN_18048c640) the part of A from its end to P_A (FUN_1802829c0) goes before the link; the list longer than LinkMaxStayOnSurface
   (FUN_1801a8c20 vs +0x1118) fails. FUN_1801aa2a0 then re-splits the target at P_B (FUN_180281580, l.17414). **Ported** in am_core_link
   (am_core_closest_link) for a closed -> closed link whose profile link fails; the closest pair's tie rule (FUN_18001e560's lambda) not read
   (ours: the first least distance). NOT DLL-CHECKED: no c2-c6 run reaches it (0 uses on c2-c6, stock or not). Area Clearance's gen_area_hmm
   (area-link's code) keeps its SAFE link; the helper can be shared.
3. **FUN_1801ae890** (hk l.20298-20646) - partly read: a third fragment F = FUN_1801b3f90(linker, frag, the toolpath group + the done set
   +0x250 + FUN_1803a3cd0's list), F != from / to; FUN_1801ae2d0(from, F, param_6 1) and FUN_1801ae2d0(F, to, 0), F cut between the two
   closest points (FUN_1802829c0); FUN_1801aa2a0 calls it with the from frag's group, then the target's (l.17435 / l.17456). **NOT DECODED:**
   FUN_1801b3f90's pick (a tbb lambda via FUN_1801b5130; next: Ghidra DecompAt of FUN_1801b5130 and its lambda). Stays refused (message names
   FUN_1801b3f90).
4. **The Core ramp re-entry FUN_1801ab9a0** - reached deterministically after an open piece: FUN_1801ae2d0 needs both fragments closed and
   FUN_1801ae890 starts with FUN_1801ae2d0(from, F), so both fail; with EnableZProfileRamp (default true) and ProfileRampStyle 0 (+0x11ad set:
   no helix FUN_1801ac1c0) FUN_1801ab9a0 runs with kind 5 (hk l.17480-17512). **Checked on the DLL's own c4 case** (11.65 item 3: previous piece
   ends in the stock at (46.43, 17.00): up 0.1 type 3, LinkSafeZ, across, rapid down to level + 0.2, feed to level + 0.1, the ramp on the
   target's last arc r 5.234 ending at its entry (55.2323, 23.5547)): the ramp is 3.337 along the arc + 0.023 line = 3.36, not n x
   ScanForward = 3.3 (n = 1: drop 0.173 per 3.3 > 0.1), and its descent is not linear (0.0298 / mm on the arc, 0.0246 on the line);
   am_ramp_x's start would lie 0.06 from the DLL's. So FUN_180174910's placement on arc fragments is NOT DECODED (next: FUN_180174910 in
   decomp/hmm_ramp1.c with the arc piece's parameterisation) and the re-entry stays refused (message names it). The same gap applies to Area
   Clearance's am_ramp_x (only ramp ends were DLL-checked there, 11.31).
5. **The rapid-down height level + max(1.0 mm, h)** - not found: FUN_1801a73c0 is not its writer (11.64 item 2). FUN_1801a1d70's lead block
   (hk l.12090-12290) builds the departure / approach through FUN_18019d5d0 (fragment tag 0x13d5) / FUN_18019db50 (0x13d6) with
   FUN_1801186d0 records initialised to (.., -1.0, .., 1.0) at l.12119 / l.12129 / l.12215 - the next place to read (and FUN_180194140 for the
   first entry, hk l.2572). Stays DLL-measured.
6. **Checks** (areacore e2e on c2-c6 and the stock runs, unchanged from 11.67 with the final code; closest-point links used 0 times).
7. **Not done in this pass** - (a) c4's three-loop merge with area-link's Voronoi chain (hv_passes) in am_core_geometry: not attempted.
   wlvor_pocket (cam3d_finish.c) needs the pocket loops as McHmm's weave gives them (keep bytes), and area-link's own switch of the 2D / 3D
   generators to it ((g2) / (g3), 11.35 / 11.36 handoff) is not done; trying it on Clipper loops would not be a DLL-backed result. (b) The
   chordal extension boundary: area-link's float-exact weave has landed in part (11.34 drop: 3.28M triangles bit-identical; 11.36 fill:
   outer loops gap 0, 20 wall vertices <= 4.4e-13 open) and is merged here (9715793a); building 0x1d67 on it (FUN_180124580's fibre
   spacing, the extraction) is NOT started.
8. **Final checks after merging area-link 9715793a** (renumbered then: area-core's 11.34-11.62 became 11.37-11.65; since the merge of area-link a3e28265 they are 11.61-11.68): areacore_oracle.sh c2-c6
   unchanged (e2e 14/22, 16/24, 0/11, 22/22, 7/34; c5 conventional 22/22), the stock runs as 11.67; arealink_oracle.sh links 148 / 148,
   entries 147 / 148; arearough_oracle.sh level 20.831 / 20.800, p95 1.608 / 1.613; op_compare on the Area scenes (15 lines of
   op_scenes.txt naming area): 3 / 25 files differ, not blessed - rt_area_core (.txt + posted .nc) and rt_area_core_new: NAKTO op 3 and the
   new-part From outside op now GENERATE a Core Roughing toolpath (no refusal message; NAKTO's posted NC 15219 -> 15220 lines vs the
   golden's stored-path post) - held for the user with the earlier rt_area_core* differences.

### 11.69 Core Roughing ramp re-entry FUN_1801ab9a0: the ramp placement and descent DECODED, ported, DLL-checked (2026-12-10, branch area-core)
hr = decomp/hmm_ramp1.c, hm = decomp/hmm_meas.c; Ghidra DecompAt dumps on a scratch copy of ghidra_hmm (not kept): d1.c (FUN_180174ff0,
18027f780, 1801b0e90, 180175c10).
1. **Placement FUN_180174910** (hr l.1-324, called by FUN_1801b0690 hk l.21672-21930 with n and the step linker +0x11c0): from the entry P it
   walks n times against the fragment's direction (closed fragment: the step's sign flipped, l.95-98) with FUN_18027a130 -> FUN_18027e400
   (hm l.1175-1391). FUN_18027e400 iterates the pieces from the current position and returns the first point whose STRAIGHT distance from
   it is the step: a line piece by the circle's roots (FUN_180059310, t- first, else t+, in [0, 1]), an arc piece by the circle-circle
   crossing (FUN_180051ab0) with its parameter in [0, 1]. So the ramp spans n chords of ScanForward, not n x ScanForward of path: c4's
   ramp (n = 1) is 3.337 along an r 5.234 arc + 0.023 of line = chord 3.300 (11.68 item 4's "3.36"). The positions (piece, point,
   remaining count) are pushed and the list reversed (l.305-313): F_0 the farthest (count 0) ... F_n = P (count n).
   n = (int)((top - level) / ProfileRampDropPerStep + 1.0), at least 1, with the drop as a float (FUN_1801b0690, (double)fVar4).
2. **Descent FUN_1801af140 -> FUN_1801753f0** (hr l.869-913, l.3433-3690; the 2D branch, frag +0xb9 = 0): F_i's height = frag z +
   (1 - count / n) (top - frag z); between F_i and F_i+1 FUN_180174ff0 (d1.c) writes every piece end v at z_i + (z_i+1 - z_i) x
   clamp(|v - F_i|_XY / |F_i+1 - F_i|_XY) - arcs as helical arcs. So the descent is linear in XY distance from the step's start, not in path
   length (c4: 0.0298 / mm on the arc, 0.0246 on the line, 11.68 item 4). The three-in-a-row branch (equal counts: an open fragment's end,
   the walk bouncing) is not reached on a closed fragment.
3. **The moves around it** (DLL-measured, writer NOT DECODED - 11.72): the piece left goes up h at feed (McHmm type 3) - no lead-out, also when
   it ends on the trim (11.70) -, to LinkSafeZ, across to F_0, rapid down to level + 2h, feed (type 1) to the ramp top level + h, the ramp
   (type 1) to P, then the piece. c4: h 0.1 -> 0.2005 / 0.1005; RampHeightOffset 0.5 (h 0.6, n 4) -> 1.2005 / 0.6005.
4. **Port** (viewer/cam2d_area.c am_core_ramp, called from am_core_link when FUN_1801aa2a0's earlier links fail): our fragment is a polyline
   (arcs chorded); the ramp fragment is the target when its MeasureCurveDiameter reaches MinProfileRampDiameter (FUN_1801af630, 11.29);
   other candidates (open Core pieces, FUN_180175c10's open-fragment ramp) and the helix re-entry (ProfileRampStyle 1) stay refused. The
   refusals "a piece starting inside the stock ... ramp re-entry", "a closed piece farther than LinkMaxStayOnSurface" and "the profile ramp
   re-entry ... NOT DECODED" are gone (kind 4 holds whatever the distance: the DLL's c4 re-entry follows an open piece 11 mm away).
5. **DLL check** (tools/tests/areacore_ramp.py, cam_cli areacore-ramp on the DLL's own target loops, arcs chorded at 1e-6; in
   areacore_oracle.sh): c4 n 1 start 5.5e-7, move ends 6.9e-11; c4 RampHeightOffset 0.5 n 4 start 3.4e-7, ends 5.5e-7; c4s1 / c4s0.5 1 / 1
   each; c2 12, c3 5, c6 5 re-entries with LinkMaxStayOnSurface 1-3 (11.70) all within 1.1e-6 (the chord error). Approach heights 2h in all.
6. **Area Clearance** (area-link's am_ramp_x, not edited here): places the ramp by n x ScanForward of path and descends linearly in path
   length - the same gap on arc pieces (TODO.md, for area-link); am_core_ramp is the decoded rule.

### 11.70 FUN_1801ae890's third fragment FUN_1801b3f90 DECODED and ported; FUN_1801ae2d0's tie rule read; DLL runs reaching them (2026-12-10, branch area-core)
1. **FUN_1801ae890** (hk l.20298-20646) with the group frag g (FUN_1801aa2a0 calls it with g = from, hk l.17435, then g = the target, l.17456):
   candidates = FUN_180193ab0(g's CTessToolpath frags) ∩ the done set +0x250 (FUN_18000da40 = set intersection: sorted merge keeping equal
   keys, Ghidra d2.c) minus FUN_1803a3cd0's list and g (FUN_18000d620 = set difference, d2.c; FUN_1803a3cd0 hl: the CTessBoundaryCollection
   of parameter 0x1c80, boundary frags). **FUN_1801b3f90** (hk l.24120-24295): tbb parallel_for_each FUN_1801b5130 over the candidates,
   lambda body FUN_1801b4340 (hk l.24296-24420, called by the task bodies FUN_1801b55a0 / FUN_1801b5a00): a candidate flagged +0xb9 at g's z
   goes into a std::map<double, key> by the squared distance of its closest pair with g (FUN_18001d060); lower_bound then node[5] = key, so
   an equal distance OVERWRITES - the last candidate processed wins (tbb's scheduling order: NOT DECODED; ours: piece order, the last of
   equals); F = the map's first entry. F = from or = to fails (l.20383); FUN_1801ae2d0(from, F, 1), FUN_1801ae2d0(F, to, 0), F cut from
   the first call's P_B to the second's P_A (FUN_1802829c0 with F's direction), the whole list > LinkMaxStayOnSurface fails (FUN_1801a8c20),
   else the target re-split at its point (FUN_180281580). Ported: am_core_third_link (both calls in that order, then the ramp re-entry).
2. **FUN_1801ae2d0's closest pair** (FUN_18001d060 on CFragAlgorithmsConcurrent; vtable 180760738 = [FUN_18001c340, FUN_18001dcc0,
   FUN_18027ec90], Ghidra VtableDump): A's pieces in order, B's pieces through tbb (lambda 6f8849b4: FUN_18001d280); every candidate pair goes
   to FUN_18001dcc0 (mutex) -> FUN_18027ead0, which keeps it when the best is -1.0 or the squared XY distance is STRICTLY less. So the first
   candidate offered wins a tie: within one A piece that is tbb's order over B's pieces (NOT DECODED), and FUN_18001d280 offers each pair's
   candidates in a fixed order (interior pair, A's end against B, B's end against A, the two ends, the first pieces' starts). The port
   (am_core_closest_pair) keeps strict < in its own candidate order; an exact tie between the two orders is NOT DECODED (comment in code).
3. **DLL runs that reach them** (HMM_TRACE 1801ae2d0 / 1801ae890 / 1801ab9a0, areacore models with LinkMaxStayOnSurface 1 / 2 / 2.75 / 2.85 /
   3 / 3.2 / 3.5): with <= 3 (2.85 on c2) every profile link onto a closed piece fails and FUN_1801ae2d0 is called 24 (c2) / 10 (c3, c6)
   times - every call returns 0 (the piece left is open: both must be closed), FUN_1801ae890 likewise 0, then FUN_1801ab9a0 12 / 5 / 5;
   with >= 3.2 the profile links succeed. **No traced call succeeded**, so our success path (closest-point link, third-fragment link) is
   NOT DLL-CHECKED; the failure routing is (end to end, item 4). A model with a closed piece following a closed piece at more than the
   stay distance is needed (next: a small island far inside a large stock, or two islands).
4. **End to end with LinkMaxStayOnSurface 2** (areacore_oracle.sh "LinkMaxStayOnSurface 2" lines; our am_core_link routes adee0 -> ae2d0 ->
   ae890 -> ramp): c2 retracts 34 / 34 (12 ramp re-entries + 22 kind 2), c3 30 / 30 (5 + 25); with 1 / 2 the same, c6 (stay 1 / 2) 41 / 41;
   with 3 c3 29 / 30 and c6 41 / 42 (one link at the stay limit: our entry point's distance differs, the pass geometry). The ramps on the
   DLL's own targets: 12 / 12 and 5 / 5 within 1.0e-6.

### 11.71 The open-piece stay-down rule DECODED: the link kind is 5 onto an open piece (2026-12-10, branch area-core)
- FUN_1801c05c0 (hk l.33657-33740): the kind of two 0x13f9 frags is 5 - bVar6 (l.33738-33740). For the Core linker (+0x1058 = 4) with
  +0x1249 clear: bVar6 = false when the target (lVar16) is open (+0x78 = 0, l.33673-33676) -> kind 5. With a closed target: true, except
  after an open piece whose direction flag +0x79 equals +0x1061 / not, where FUN_1804aa4c0 / FUN_1804aa460 on both frags' +0xd0 (through
  the CTessToolpathHorizontalArea FUN_1801c5620 builds) must agree (l.33677-33686) - those two NOT DECODED.
- FUN_1801a9e50 (11.68 item 1) tries the stay-down FUN_1801adee0 onto an open piece only for kind 4, so with kind 5 it always retracts
  (FUN_1801a1d70 kind 2). That is why porting the try naively broke c5 (plunges 22 -> 19): the try is never made.
- **DLL-traced** (HMM_TRACE 1801a9e50:S, the 5th argument's int; 1801adee0): c5 23 transitions, all kind 5, FUN_1801adee0 0 calls; c2 33
  transitions: kind 4 x 12 (the 12 closed targets), kind 5 x 21. Every closed target on c2-c6 is kind 4 (11.65), so the FUN_1804aa4c0 test
  passed on every run; kind 5 onto a closed piece (FUN_1801aabe0) is not ported. am_core_link's rule is now cited (no code change).

### 11.72 The rapid-down heights: NOT DECODED (2026-12-10, branch area-core)
**DECODED since: 11.76.**
- Measured (DLL): after a kind-2 retract the approach rapids to level + max(1.0 mm, h) (11.64; RampHeightOffset 0 / 0.5: 1.0005 x 22); before
  a ramp re-entry to level + 2h (h 0.1 -> 0.2005; h 0.6 -> 1.2005), i.e. the ramp top + h.
- Writers: FUN_1801a1d70's approach / departure FUN_18019db50 (tag 0x13d6) / FUN_18019d5d0 (0x13d5) (hk l.8532-8970) and the ramp
  re-entry's FUN_1801b0e90 (d1.c, the closed-fragment branch of FUN_1801b0690) all build a connect FUN_1801d1e70 with the linker's
  +0x1158 / +0x1168 / +0x1120 / +0x110c / +0x1148 / +0x1150 / +0x116c / +0x1180 / +0x1188 and then FUN_1801db250 / FUN_1801dab60 - the
  connect graph of hst_linker.md 15.2 (FUN_1801cece0, FUN_1801e0ee0, FUN_1801d76a0, FUN_1801daf90 NOT DECODED there either); the
  LinkRampHeightOffset node (+0x1170 + path height - top) is the likely source of the "+ h", the 1.0 mm is hst_linker.md 12.1's open
  constant. Stays DLL-measured in the code (both cited).

### 11.73 Test results for 11.69-11.72 (2026-12-10, branch area-core, before merging area-link)
- areacore_oracle.sh: c2-c6, the stock runs and c5 conventional unchanged from 11.67 (order / leads / pre on the DLL's pieces equal, e2e c2 14/22,
  c3 16/24, c4 0/11 of 23, c5 22/22, c6 7/34; c4s1 still refused - now named for what it is: our first piece is closed and starts inside the stock, FUN_1801a9740's first entry for that case not seen on a DLL run); new lines: ramp
  re-entries on the DLL's targets c4 / c4s1 / c4s0.5 1 / 1 each, c4 RampHeightOffset 0.5 1 / 1 (n 4), c2 / c3 with LinkMaxStayOnSurface 2
  12 / 12 and 5 / 5, all within 1.1e-6; e2e with stay 2: c2 retracts 34 / 34, c3 30 / 30. FUN_1801ae2d0 / ae890 traced: 34 calls, none
  succeeds. No licence query on this path (LIC-1 not used).
- After merging area-link a3e28265 (sections renumbered: area-core's 11.37-11.69 became 11.40-11.72; after merging area-link 74bf5f83 they are 11.61-11.73): areacore_oracle.sh identical to the
  run above (ramp errors within 1.1e-6); arealink_oracle.sh links 148 / 148, entries 147 / 148; arearough_oracle.sh level 20.831 / 20.800,
  p95 1.608 / 1.613; op_compare.sh on the 15 Area scenes: 0 / 26 files differ (nothing blessed after c1944f85).
- HANDOFF (next, in order): a DLL model where FUN_1801ae2d0 succeeds (two closed pieces farther apart than the stay distance); the c4s1
  closed first piece (FUN_1801a9740); the rapid-down writers (11.72); kind 5 onto a closed piece (FUN_1801aabe0); the weave extension
  boundary's corners and c4's three-loop merge wait for area-link's Voronoi chain (not switched at a3e28265).

### 11.74 Core Roughing passes on McHmm's Voronoi chain; the chordal extension boundary; merge prerequisites (2026-12-10, branch area-core)
hk = decomp/hmm_linker.c, hl = decomp/hmm_link.c, hx2 = decomp/hmm_linker_x2.c. The viewer code cites these sections.
1. **Passes.** The DLL's Core slice goes through FUN_18040b6f0 as Area Clearance's does (HMM_TRACE=18040b6f0:W on c4: one pocket of 3 loops,
   vertex counts and keep bytes equal to ours, largest gap 5.9e-4 mm). am_core_geometry0 now builds its passes with cam_core_vor
   (cam3d_finish.c: the weave of mcmill's model layers + wlvor_pocket, pass kind 2) instead of the grid chain. The 5.9e-4: the DLL's region box
   comes from the silhouette plan 0x140b's own weave, ~1e-4 inside the exact box - NOT DECODED.
   Still NOT DECODED: the height setter of the model's layers (param_4; cam_core_mesh_layers puts the islands 50 high, the region at 0).
2. **Extension boundary** (FUN_1802efdd0, Ghidra DecompAt; not in decomp/): the weave of the linker plan's MachWeaveResolution =
   max(4.0, 1.1 x ProfileLinkClearance) = 4 mm (FUN_1803b6390 hl l.16745-16752), DLL-traced on c5 (FUN_18012bc80 from 1802efedb: 3.3, 4; the
   trim's call 2.75, 0.16953): a chordal polygon through fibre crossings 4 mm apart (cam_core_ext). NOT PORTED: the writer's thinning (linker +0x4a8).
3. **Merge passes** wait for every chain that arrives (the spec's prerequisite list): piece_pass / xbelow, am_core_isbelow.
4. **The trim clip**: Clipper 6's open-path clip returned overlapping pieces on horizontal runs with collinear vertices (c5, 0.5 mm wall
   stock: 39 pieces where the DLL has 26); replaced by an exact clip (am_core_clip).

5. **A t = 0 loop's direction**: the port chose each loop's direction by the clearance on its sides; a boundary loop lies on T0's edge within
   the chord tolerance, so the choice was arbitrary (ring model e3: the island's own loop came out reversed). Now by which side is inside T0.
6. **areacore_e2e.py's plunge count misjudges ramp re-entries** (it samples the last point above the level: chords against arcs).
   areacore_land.py compares the landing points: e3 with LinkMaxStayOnSurface 2, 9 / 9 within 0.31 mm (with item 5; 8 / 9 before).
7. **c2's first piece is a tie**: the model is symmetric by 180 degrees; the DLL's pieces 30 and 32 start at d^2 5412.7473699087541 and
   ...7514, so it takes 32 by a rounding digit and we take 30 (lower index): every position comes out turned by 180 degrees. Turning the
   DLL's moves, the stay-2 run's landings agree 34 / 34 within 0.060 mm. Before am_core_clip the clipper's output order hid this.

8. **ToolCornerRadius = D x 0.05** (mckernel_all.c l.83247), whatever the tool's own corner: gen_area_core passed the tool's, which made
   the weave chain refuse every flat end mill (found by op_compare: the NAKTO op 3) and, with a D / 2 - 10 tol trim <= 0, skewed the trim.

### 11.75 The lead rule CORRECTED (11.62's return 3 was inverted) (2026-12-10, branch area-core)
- **11.62 item 1 was wrong.** FUN_18000b940 is operator != (dis 18000b993-18000b995, sete), so: E inside the circle (T == P) -> return 2, the arc
  P -> Q; E outside -> return 3, the arc P -> T **and then the line T -> E** (the caller hk l.15330: an arc for 2 / 3; "(rv - 1 & ~2) == 0":
  a line for 1 / 3). The port had 2 and 3 swapped and 3 as a bare line P -> E.
- **11.62's "256 / 256" did not test this**: areacore_leads.py took the DLL's return code as its input and checked only the end point E. It
  now predicts the code and checks T too. On the same 256 leads: the corrected rule gives the DLL's code 256 / 256, the old one 44 / 256.

### 11.76 The rapid-down heights DECODED (2026-12-10, branch area-core)
- After a kind-2 retract, level + max(1.0, h): FUN_1801a73c0 hk l.15456-15484 - h = FUN_1801af3d0 - z (0 with +0x1108) + LinkRampHeightOffset
  (+0x1170); h > 0: the point goes up by h, or by the constant 0x3ff0000000000000 = 1.0 when h < 1.0. (11.64 item 2 / 11.72 called the
  1.0 undecoded; it is this constant.) The lead-out has the same block (hk l.15910-15940).
- Before a ramp re-entry, level + 2h: FUN_1801db250's tail (hx2 l.1204-): node Z = path top + LinkRampHeightOffset + (FUN_1801af3d0(frag) -
  frag z); called once on c4 (ret 1801b1e98, in FUN_1801b0e90), the path top being the ramp top level + h, FUN_1801af3d0 - z = h. Traced at
  RampHeightOffset 0 / 0.5: 0.1005 / 0.6005 -> 0.2005 / 1.2005. FUN_18019db50 is not called.

### 11.77 A closed first piece (FUN_1801a9740) DECODED and ported (2026-12-10, branch area-core)
- hk l.16624-16977. An open first piece: FUN_180194140. A closed one: the helix FUN_1801ac1c0 (+0x11ad clear; style 1), else the ramp
  fragment FUN_1801af630, n = max(1, (int)((top - z) / drop + 1)), FUN_180174910 / FUN_1801af140, then FUN_1801aa2a0 if the fragment is not
  the piece. The approach rapids straight to the ramp top level + h (no 2h).
- DLL: a ring model (round floor r 40, round island r 10): RampHeightOffset 0 / 0.5 / 1.5 -> rapid to 0.1005 / 0.6005 / 1.6005, n 1 / 4 / 10.
- c4s1's refusal (11.73) was not this case: our own order was wrong there (the missing merge prerequisite, 11.74 item 3); the DLL starts c4s1
  on an open piece. Refused still: a helix, or a first piece below MinProfileRampDiameter.

### 11.78 FUN_1801ae2d0 succeeding on the DLL: the closest pair runs over line / arc ENDS (2026-12-10, branch area-core)
- Ring models with L:ProfileLinkAdvanceRound 6 / 9 and LinkMaxStayOnSurface 3.2-5 are the first DLL runs where FUN_1801ae2d0 returns 1
  (one link used, r1 6 / 4; on r2 it succeeds only inside FUN_1801ae890, which then fails). FUN_1801ae890 never succeeded.
- r1: the DLL links A's split point (-15.266, -3.648) to B's (-12.645, -3.022), 2.6947 mm. Evaluating the DLL's own pieces, that is the least
  distance among the line / arc END points of either piece against the other; points inside the arcs lie closer. Our search took every
  chord vertex: am_core_closest_pair now takes only the records' own vertices (AmCore.pe) and the split. ONE DLL case.
- Equal distances: still the tbb order (NOT DECODED); no DLL run ties at the chosen pair.

### 11.79 Link kind 5 onto a closed piece DECODED and ported; no DLL run reaches it (2026-12-10, branch area-core)
- FUN_1804aa4c0 / FUN_1804aa460 (Ghidra DecompAt): does the area's int-pair list +0x110 hold (param_2, param_3) / (param_3, param_2). With the
  caller (hk l.33640-33650) that is the prerequisite lookup of 11.64 item 1: an open piece -> a closed target is kind 4 only when the piece
  left is the target's chain neighbour.
- Otherwise kind 5: FUN_1801aabe0 (hk l.17577) -> FUN_1801aae70 (hk l.17732) = the ramp re-entry straight away, without trying to stay down.
  FUN_1801af250 (the other branch, FUN_1801ab030) read as 0 for passes of one op - not traced. DLL-unchecked.

### 11.80 Test results for 11.74-11.79 (2026-12-10, branch area-core)
- areacore_oracle.sh, e2e plunges within 0.1 / 0.5 mm (before -> after): c3 16 / 24 -> 25 / 25 of 25; c4 0 / 11 -> 21 / 23 of 23; c5 22 / 22 ->
  24 / 24 of 24; c6 7 / 34 -> 34 / 36 of 37; c2 14 / 22 -> 0 / 0 of 22 (the symmetric tie, 11.74 item 7; 22 / 22 with the DLL turned by 180
  degrees); stock: c5s0.5 refused -> 26 / 26, c4s1 refused -> 19 / 21 of 25, c4s0.5 -> 17 / 21 of 22; c3s1 16 / 18 of 26 (30 pieces against
  31), c2s1 the tie (turned: 19 / 22 of 23, one retract short). pre lists equal except c3s1 29 / 31, c4s1 30 / 33; leads 256 / 256 (predicted).
- arealink 148 / 148 links, entries 147 / 148; arearough, vorpass, areaweave unchanged.
- op_compare.sh, 14 Area scenes: 5 / 25 files differ, NOT blessed: gen_arearough and sx4_gen_arearough (area-link's, its 11.40);
  rt_area_core (2564 -> 2174 pts, and its NC) and rt_area_core_new (82 -> 86 pts): the Voronoi passes and the corrected leads.

### 11.81 AUDIT of every Area Mill check: what runs our port, what is fed by the DLL's answer, what can fail (2026-12-10, branch area-core)
Why: 11.62's "leads 256 / 256" took the DLL's return code as input; the rule it claimed to check was inverted (11.75: really 44 / 256). Each check was
broken on purpose in a scratch copy of viewer/ (never in this tree): the mutation is named, with what the check then said.

| check | what it runs | inputs taken from the DLL's result | mutation -> result | verdict |
|---|---|---|---|---|
| areacore_order.py 163 / 163 | Python restatement | pieces, prerequisites, every previous piece | C order rule broken -> unchanged | NOT our port: replaced by areacore_port.py `choice` / `order` |
| areacore_leads.py 256 / 256 | Python restatement | extension E, P, D, r | C codes 2 / 3 swapped -> unchanged | NOT our port; hid wrong extension boundaries: the C scored 247 / 256 |
| areacore_pre.py 163 / 163 | rule in Python on C pieces | the DLL's pieces (matched many-to-one, so missing pieces hide) | C overlap x 0.3 / direction -> unchanged 33 / 33 | NOT our port; `pre` of areacore_port.py falls to 4 / 33, 0 / 33 |
| arealink_order.py 266 / 266 | Python restatement | prerequisites, entries, previous passes | C aorder / adv -> unchanged 22 / 22 | NOT our port; the "port order" lines are: l1 8 / 22, l4 4 / 12, l1s / l2 / l2s full |
| hmmhelix | the sequence restated inside tools/peloader/hmm_vor.c, not am_helix_emit | - | cannot see am_helix_emit | NOT our port (and needs a current peloader: a stale one prints "bad argument") |
| areacore_cmp.py: region expansion | C | OUR expansion X / Y is fed to the DLL | expansion broken -> p95 hardly moves | CIRCULAR for the expansion; sound for the passes (trim broken -> 2.6 mm) |
| areacore_stock.py runs | C | the DLL's layers are built from the same decoded FUN_1801ac7e0 | (not mutated) | CIRCULAR for the stock rule itself; sound for what McHmm makes of the layers |
| closed first piece (11.77) | nothing scripted | - | - | NOT A CHECK |
| areacore_ramp.py 24 / 24 | C am_core_ramp | target loop and entry point | scan x 1.2 -> 0.785 mm; drop x 1.5 NOT seen where n = 1 | partial; said "equal" with 0 re-entries (now "nothing checked") |
| areacore_e2e.py plunges | C end to end | none | order -> 1 / 23; lead side -> 13 / 23; lead codes NOT seen (21 / 23) | partial: blind to the lead code |
| lead heights, approach, exit | C end to end | none | exit / approach broken -> values differ, but printed, not scored | partial |
| small-pass ramp 26 / 26 | C area_mill_ramp_pick | target, from, entry | pick broken -> 18 / 26 | partial: only 8 of the 26 can fail |
| "first pass start" lines (arealink) | C am_enter_at | any DLL move accepted | - | partial: not scored |
| links 148 / 148 | C am_profile_link | end points, tangents; only links the DLL made | PLR x 1.01, PLR / 2, order -> 0 | sound (a link the DLL did not make is not counted) |
| entries 147 / 148 | C am_enter_at | previous entry, direction | advance x 1.2 -> 1 / 19, 3 / 14 | sound |
| vorpass | C chain on the DLL's loops | pocket loops, Eva parameters | hvS / hvE -> 7 / 22; order -> DIFF | sound; the count's denominator is min(DLL, ours), so only the order line shows missing passes |
| areaweave | C weave | none (STL) | fill 1e-6 -> 3 / 4 | sound |
| stlmesh | C hmm_stlmesh.h | none | -> 10 / 14 | sound |
| rawmodel | viewer/mc_rawmodel.h | none | frame, mcr_blocked -> 602, 185 diffs | sound |

Fixed for Core: tools/tests/areacore_port.py (in areacore_oracle.sh) compares what our C decides - `pieces`, `pre` (prerequisite lists), `choice` (next
piece when forced through the DLL's order so far), `order` (free), `entries`, `leads` (am_core_lead, our own extension). Its inputs: the model, and for
`choice` / `leads` the DLL's order / end points. It matches pieces one to one; mutations make it red (above). The Python rows are now labelled
"rule (Python, not our C)" in the oracle's output. The expansion, stock rule and closed first piece are still without an independent check.

### 11.82 Silhouette, trim and extension boundaries on the model weave (2026-12-10, branch area-core)
The audit's `leads` misses were the extension polygon (up to 0.08 mm off). cam3d_finish.c cam_core_bound now makes all three on the dropped-tool weave and
thins them with the DLL's writer templates (DLL-traced, FUN_180118ee0): trim {2, 0.02, cos 45, 0.0005, -1, -1}, extension {1, 0.02, ..}; the silhouette in
its two passes {1, 0.005, ..} then {2, 0.03, ..} (FUN_18032fbf0, FUN_180318bf0). Deviation: the silhouette's 0.1 mm tool outline comes from Clipper, not
the DLL's drop. Effect on the port check, no wall stock (before -> after): leads 247 / 256 -> 256 / 256; c2 order 12 / 34 -> 34 / 34 (the tie of
5412.7473699087541 vs ...7514 mm^2 is settled by the silhouette's 5e-4 mm asymmetry, which moves the box), c5 choice 23 -> 24 of 24.
Still off: c6 41 of 42 pieces - the unmatched one grazes the trim edge x = 102.75 and ends 0.77 mm short of the DLL's (y 12.65 vs 13.42); chording the
passes finer before the trim fixes its neighbour's ends to 1e-3 but not this one, cause NOT DECODED. Wall stock: see the suite numbers (11.83).
NEW FAULT, found by areacore_port.py `entries` (the point each closed pass is entered at, linking from OUR previous end): c2 5 / 12, c3 0 / 5, c4 0 / 11
within 0.01 mm, 0.014 to 0.47 mm off, growing from link to link on c3. arealink-check (12 / 12, 5 / 5) and the e2e plunges cannot see it: the first
starts every link at the DLL's own previous point, and these links have no plunge. Measured on c3: (a) our closed passes start at another vertex
(DLL P0 (71.941, y), ours (81.853, y)), where am_enter_at's walk stops; (b) passes 1-3 lie 0.04-0.16 mm off the DLL's at the entries, with the
chords at 0.025 mm and at 0.0025 alike; (c) our chords: at 0.0025 (AREACORE_CH=0.1, testing) pass 4's entry is right and the score is 1 / 5. What
makes (a) and (b) is NOT DECODED.

### 11.83 Test results for 11.81-11.82 (2026-12-10, branch area-core, code 699af499)
End to end plunges within 0.1 mm (before -> after): c2 0 -> 22 of 22, c3 25 -> 25 of 25, c4 21 -> 22 of 23, c5 24 -> 24 of 24, c6 34 -> 36 of 37; c5
conventional 24 of 24; LinkMaxStayOnSurface 2: c2 0 -> 27 of 34, c3 26 of 30. Wall stock 1: c2 0 -> 19 of 23, c3 16 of 26, c4 19 -> 20 of 25, c5 24 of
24; stock 0.5: c2 12 of 22, c3 0 of 26, c4 17 of 22, c5 26 of 26. areacore_port.py, no stock: pieces 162 of 163, choice all where it runs (c6 does not),
leads 256 / 256, closed-pass entries 5 / 28. Wall stock: leads 336 of 378 (c2s1 40/45, c3s1 47/51, c4s1 45/47, c5s1 44/48, c2s0.5 35/43, c3s0.5 45/51,
c4s0.5 35/41, c5s0.5 45/52); on the DLL's own layers 45/45, 51/51, 48/48 at stock 1 (c2, c3, c5): those lead misses are our
stock offset, which chords the corners otherwise than the DLL's layers. The piece misses stay on the DLL's layers (c3s1 27 of 31, c3s0.5 29 of 31,
c2s0.5 33 of 34), so they are not the offset.
arealink links 148 / 148, entries 147 / 148; vorpass and areaweave identical. op_compare on the 14 Area scenes: 5 of 25 files differ, none blessed:
rt_area_core.txt / its NC / rt_area_core_new.txt (the boundaries of 11.82), gen_arearough, sx4_gen_arearough (differing before this work, 11.40).

### 11.84 The merge blockers, the 3D multi-level linker, From outside with several chains, Dynamic's depth copies (2026-12-11, branch area-3)
hk = decomp/hmm_linker.c, mk = decomp/mckernel_all.c, mm = decomp/mcmill_all.c, hst2d = decomp/mcmill_hst2d.c.
**(a) gen_arearough 4241 -> 12746 points: which commit.** Built fe4ee368, 68fa454f, f39f58c7, f6a3a5c0, cb64216d and ran one op on each (BRACKET4, D 4; TUTORIAL 2 SWARF_METRIC's drive
at 20.831 / 20.8, the closeness run of arearough_oracle.sh):
| commit | BRACKET4 cut length / moves | SWARF cut length |
|---|---|---|
| fe4ee368 | 3640 / 3984 | 12484 |
| 68fa454f, f39f58c7 | 3898 / 5740 | 13631 |
| f6a3a5c0, cb64216d | 7687 / 12672 | 7893 |
The jump is f6a3a5c0 (11.58, the entry ramp's start Z): flat cutting 1922 -> 2571 mm, ramps 1976 -> 5116 mm on BRACKET4 (ramps longer: from the level above + RampHeightOffset), ramps 5680 -> 731
on SWARF (there its first ramp came down from the top of stock 76.2 before). The rule is Mastercam's (FUN_1801af3d0 hk l.20850-20890, DLL ramp starts equal); what was a guess - which
toolpath lies above - and the cut at PosZHi are fixed in (b). sx4_gen_arearough's 77 was not bisected (its project file was not run on the old builds).
**(b) 3D Area Clearance over several levels** (gen_arearough, cam3d_finish.c). It went level by level with a profile ramp whatever the record said; every default op has LinkByZLevel false
(record 0x16c0 = 1, mk l.89587-89592) and ProfileRampStyle 1 = helix (0x16d0, mk l.89479-89551), so this was every new op. PORTED:
- ar_order: the FragOrderer over all levels. Blocked (FUN_1801bf440 hk l.32396) = the region's prerequisites + passes of ancestor toolpaths overlapping it (FUN_180184920) + with
  LinkByZLevel every pass above (FUN_180170520). Choice (FUN_1801b90d0): the component; else the passes of child toolpaths overlapping the last one (FUN_1801c3cb0); else the connected
  toolpath tree, the free ones first (FUN_1801bfbd0 / FUN_1801bfd80); else the free ones (FUN_1801c0320); else all; then FUN_1801b9490, FUN_1801c34d0.
- ar_toolpaths: one toolpath per region and level; its parent = the one above holding most of its outer loop ([inference]: decoded and replaced in 11.85).
- ar_cut_passes: entry am_enter_at; within a level the profile link; else the helix of HelixDiameter = 2 x record 0x1328 (6 mm / 0.3 in when 0) where am_helix_find takes it, else the
  profile ramp (FUN_1801af630's pass), from the parent's Z, or level + max(Stepdown, MachStepover) + RampHeightOffset without one. A ramp starting at the last pass's own Z within
  LinkMaxStayOnSurface is reached by the profile link, tool down (FUN_1801ab9a0 hk l.18289); else up, across, rapid to 11.58's height.
- [WRONG, corrected in 11.85: it is the linker's ExcludeFirstLevel, which keeps a region nothing lies below] The level at PosZHi is never cut (the DLL on both parts; the stored NCI of TUTORIAL 2 SWARF_METRIC op 1: PosZHi 48.394, stock top 76.2, first cut 47.195).
- **CHECK tools/tests/area3d_order.sh** (our C run against mchmm.dll on the mesh and parameters our C writes): pass order 40/40, 40/40 (LinkByZLevel), 128/128, 40/40, 128/128 (helix);
  toolpath within 0.2 mm both ways: ramp D 6 99.1-99.9 %, ramp D 3 90-98 %, helix 83-99 %. Went red first: before the PosZHi rule order 0 / 40; helix switched off on the helix case entries
  31521 -> 25184 of 37811.
- Left: the very first pass is entered one entity too far along in the DLL (here 4 mm; 11.14's known miss); D 3: 18 rapids down against 10 (ours lifts more); FUN_1801ae2d0 / FUN_1801ae890;
  the DLL's first approach rapids right down to the ramp start, ours stops Stepdown + LinkRampHeightOffset above it and feeds (kept: SAFE).
- The grid chain (ball / bull with WeaveSubdivision) and Core Roughing still go level by level through ar_cut_level, with the profile ramp.
**(c) Pass order "8 / 22" vs "20 / 20"**: the 20 / 20 was Python on the DLL's own passes; the 8 / 22 was cam_cli arealink-model, which ran the RETIRED grid chain, not the app's. Neither ran
the app's code. tools/tests/arealink_run.sh does (cam_area_run_model = am_gen_run; the DLL on the .raw model our C writes): l1, l1s, l2, l2s, l4 x 4 (2 radii, 3 starts): order and passes
all equal, except l4's two passes that miss the 0.01 mm box. Found red: every start vertex was wrong in conventional (0 / 22), because the loop was reversed without keeping vertex 0:
reverse_loop. The whole path within 0.2 mm in sequence: 15 of 20 runs (misses: l1 / l1s at radius 1.2; l4 at two starts - guess: a tie on a tiny pass). The "port" lines of
arealink_oracle.sh / linkstart_oracle.sh still run the retired chain.
**(d) A click on a tool row recalculating Dynamic's gap 500 % -> 100 %**: Mastercam does it. mm l.425386-425392 makes ToolPageHEM for EVERY 2D High Speed style; its OnItemSelect
(0x180888460) -> Recalc (0x18088adc0) case 0x86 sets record 0x1600 = D and 0x1608 = 100. Kept, refined: a Cut page already shown writes its own values back at OK; a right click does
not recalculate.
**(e) From outside, several chains**: PackageChains' loop is the same in both directions (hst2d l.4996-5362): one region per chain, each with ALL the islands (param_3 = this+0x330). PORTED:
gen_area_core runs once per chain (heights and nesting as 11.59; between them up to the clearance). No stored op to compare. STILL REFUSED, with a message: containment From outside; air
chains (this+0x388 = 1, rest material, kernel mode 4: plan "Edit Passes to Boundaries" 0x1416 has to be ported first); open chains From outside or extended to the stock (same path).
**(f) Dynamic Mill's depth copies**: each has its own header (FUN_1802bb260 mm l.476435-476475: depth - d, top = the copy before's depth), so each is linked as a region is (hst_group_link), its
incremental heights on that top. RISK: with an incremental feed plane / retract the crossing between two depths is at the last depth + the feed plane or retract. All stored Dynamic ops
regenerate unchanged: none has depth cuts, so there is no NCI check.
**(g) Horizontal Area's order**: ar_order instead of am_order. RASTER.mcam op 2: the Z 0 flat as the DLL up to the 24th of 74 (was 3), then it differs. NOT DECODED: which toolpath of a
(2026-12-11: what blocks is decoded, 11.99.)
higher flat blocks one in plan 0x144c (tried and worse: every overlapping higher pass; distances without Z). Next: FUN_180184920 / FUN_180184200 on the DLL's own toolpaths (trace).
**(h) WeaveSubdivision**: not started here. Next: Ghidra dump of FUN_180252a70 and FUN_1802538d0, then c3_weave_drop for a fibre in any direction, then FUN_18040af10 in the pocket walk.
**(i) Final suite** (code 924bb1eb): areaweave, vorpass orders identical; stlmesh 82 / 82; rawmodel all identical (with this branch's own tools/peloader: the main checkout's build of it is too
old); hmmhelix 30000 / 30000; arealink links / entries as 11.83; waterline and hst3d run; horiz_test median p50 0.0015 -> 0.0012 in; arearough_oracle 7893 -> 4290 mm (its upper level is PosZHi,
no longer cut). op_compare on 84 Area / Horizontal / Dynamic scenes: 90 of 136 files differ from the goldens, 44 of them already with the main checkout's app of 2026-12-10. Compared file by file with
that app: every Dynamic / Dynamic Contour scene keeps its point count except rt_dyn_b9_cut 6371 -> 5606 (its gap 500 -> 100 %, (d)); the Area scenes moved with area-link / area-core
(gen_area_mill 25 -> 214 ...); gen_arearough 17682 -> 7370; **sx4_gen_arearough 38 -> 0: "nothing to cut (17 levels)"** - all it ever cut was the PosZHi level (that was the wrong rule: 11.85). NONE BLESSED.
Dynamic depth cuts (scratch scene, 3 depths): between depths G0 to the retract 6 and an approach, where it was G0 to the feed plane 3.

### 11.85 The first level of 3D Area Clearance / Core Roughing: ExcludeFirstLevel, and which region lies above (2026-12-11, branch area-3)
hk = decomp/hmm_linker.c, hl = decomp/hmm_link.c, hz = decomp/hmm_zplan.c, mk = decomp/mckernel_all.c.
**(a) PosZHi itself is right** (mk l.87320-87356, 87700-87716; hst3d_port_plan 6.7): drive top + floor stock + TP+0x220, or record 0x1238 / 0x1240 + job +0x28 with Use Z depths. The top
of stock is NOT used; the rest model (FUN_18006f158) only raises PosZLo.
**(b) The passes plan cuts PosZHi; the LINKER drops it.** CZProfileWeave's node flag +0x2b9 (FUN_180270d10) makes FUN_18040da70 (hz l.13173-13250) return PosZHi as the first level. The
linker's ExcludeFirstLevel (0x1a8e, +0x11ac; FUN_18039d850 hl l.5145-5155) then, with >= 2 toolpaths, drops a toolpath that has NO toolpath above (FUN_1801851d0) and ONE below
(FUN_1801854e0 == 0): FUN_180193bf0 hk l.2442. So a region at PosZHi that nothing below continues, and a single-level op, ARE cut. 647d0027's "never cut" lost those.
Default (FUN_1803b5420 hl l.16334-16405, plan 0x141d and Core 0x1461): true when the passes come straight from a passes plan without a simultaneous surface trim = every op here.
Horizontal Area 0x144c, Waterline: false (stored Waterline ops cut PosZHi). mckernel writes it only for kernel style 9 (mk l.89643-89777: = not the rest flag K+0x463).
mchmm.dll (BRACKET4, D 6): PosZHi -4 = PosZLo: cut; PosZHi -6 / PosZLo -8: the two regions with nothing below cut, the others not; PosZHi 1.025 / 0 / -4 to the bottom: none of it.
**(c) The toolpath above (parents)**, FUN_1803ffdb0 / FUN_1803fe090 (hz l.3903...): every toolpath of the level just above that holds a test point of this region's boundary: the middle of each
boundary segment moved in 0.1 mm (halved while > 0.01) till inside the region (FUN_1803fedb0); several parents are possible. Ported: ar_parents on the weave's pockets (the region), ar_region_of.
Before: the one whose largest loop holds most points. [OURS: a pocket whose passes fall apart is several toolpaths here (arp_pre); DLL not traced on that.]
**(d) Ported**: ar_exclude_first (the Voronoi chain), ar_first_kept (the grid chain and Core: passes of the first level only). The "cut the first level only when the top of stock is above it" rule
of the grid / Core chain is gone. OptiRough (cam3d_rough.c l.1579) still has that rule - Mastercam: ExcludeFirstLevel there = not rest (mk l.89777); NOT changed, no stored op tells
(TUTORIAL 7 METRIC op 5: first cut PosZHi - stepdown, stock at PosZHi).
**(e) Stored ops**: first cut = PosZHi - stepdown in every Core / OptiRough op checked: SWARF_METRIC op 1 48.394 -> 47.195 (stepdown 1.2, stock top 76.2), TUTORIAL 7 METRIC op 5 1.025 -> -16.975
(18); SWARF / MOLD BOTTLE op 1 (Add cuts, inch): PosZHi 1.905, levels 1.8688 and 1.8326 (a stepdown 0.075 below it); the moves above 1.9 are links, not cuts: every XY move there is at the high feed F500 (SWARF 117 moves, 485.9 in; MOLD BOTTLE 92, 457.7 in), and what is at a cutting feed there (7.8 / 8.0 in) always changes Z (entry helices, vertical leads). Their height over the level cut before varies (0.19-0.35 in): that rule is not decoded. Waterline: SWARF_METRIC op 3 cuts 40.8256 = PosZHi.
**(f) arearough_oracle.sh** used PosZHi 20.831 (a middle level of the stored op, 18 levels below its top) and PosZLo 20.8, our own choice: so 20.831 became the excluded level and 20.8
was left. The script now sets PosZHi 23.2231 / PosZLo 20.8306 (three stored levels): the two lower are both measured, and a line FAIL is printed when the top one is cut. Core: 20.831 p95 1.608 /
1.613 (as before 647d0027), 22.023 p95 1.607 / 1.617.
**(g) CHECK tools/tests/area3d_first.sh** (our C run against mchmm.dll's linked toolpath, passes per level, order, first cut <= one stepdown below PosZHi): 5 / 5 PASS; red with
MCAM_AR_KEEPFIRST=1 (nothing dropped): 0 / 5. area3d_order.sh stays 40/40 40/40 128/128 40/40 128/128. Open: case top0 (PosZHi 0) has every pass per level but the order 12 / 34 - guess: the
known miss at the first pass's entry point (11.84 (b)) changes which region is nearest.
**(h) sx4_gen_arearough** (golden 52 pts): cuts again, 287 pts. Its only passes are at PosZHi 31.025 (17 levels, nothing below), one toolpath, so nothing is dropped: mchmm.dll on the mesh and
parameters our app wrote cuts the same 4 passes in the same order. The 52 / 57 / 104 / 77 / 0 history: 52 -> 57 the start point (11.41), 57 -> 104 and 77 the entry ramp (11.48-11.50, 11.58; the
77 was not bisected), 0 = 647d0027 (wrong), 287 now: guess, the helix entry (ProfileRampStyle 1). gen_arearough stays 7370.
**(i) Merge of core-3**: gen_area_core per region (11.84 (e)) and core-3's am_core_bounds (entities, wall stock) combined: am_core_bounds takes the region's index. RISK: several chains From outside
has no test.
Left: Core's first ramp starts at the top of stock here; the DLL rule is level + stepdown + RampHeightOffset (stored SWARF_METRIC op 1 feeds down from 50.195 = 47.195 + 3): ours is longer and
higher = SAFE, kept.

### 11.91 Core pieces: arcs kept exact, the entry of a closed piece, the wall stock's offset (2026-12-11, branch core-3)
The 11.82 fault "closed passes entered at the wrong point" had three causes, all in our chain (the linker's own rule, am_enter_at, was right):
- **Chords.** Our passes are chorded; the nearest point of an arc is up to 0.1 mm off round the arc when taken on its chord. The pieces now carry each
  span's arc (AmCore.piece_arc / arcc): the trim's crossings, the entry point, the links' tangents and the written arc records use the arc itself.
- **The reversed record keeps its first vertex.** A pass written with the higher clearance on the other side runs the other way round from the same start
  (TAG 1 of the DLL's run, c2); reversing the array had moved it.
- **ThinOffsetCurveTolerance** (V.toff = min(10 x ThinCurveTolerance, MinOffset / 3), dis 1803078a9-180307956, 11.49) does hold for 0x1460: with it our
  chain on the DLL's own weave loops gives its passes bit for bit (c2, c3); without it they lie 0.04-0.16 mm off - the "(b)" of 11.82.
Wall stock: FUN_1801ac7e0's offset is MCCECalcOffset; am_core_geometry now uses our port of it (mcce_wall_region / mcce_grow_islands, the arcs chorded by
am_bnd_poly at record 0x1288) in place of Clipper's rounding.
e2e caution: areacore_e2e.py reads an arc at its END's z, so a re-entry ramp ending on an arc scores as one plunge off (c4s0.5, 21 of 22: the moves agree).

### 11.92 The entry / re-entry helix and the ramp on another piece DECODED and ported (2026-12-11, branch core-3)
- **Entry helix** FUN_1801ac1c0 / FUN_1801ac350 (hk l.18635-18830): centre = start + hr x the normal of the exact start tangent; side by linker +0x1061
  (climb: left, ccw; conventional: right, cw), else the mirrored side with the same turn; taken when the clearance is >= hr - 0.012.
- **Re-entry**: FUN_1801ab9a0 -> FUN_1801b0b60 -> FUN_1801b3c30 -> FUN_1801b2760: after an OPEN piece the tool lifts h at feed first; after a closed one it
  goes up at rapid from the level; rapid down to level + h, then the helix. A profile-ramp re-entry lifts h in both cases.
- **A piece below MinProfileRampDiameter** FUN_1801af630 (decomp/hmm_ramp1.c l.325-869): the ramp runs on another piece (closed first, nearest,
  profile-linkable, of that diameter, else the widest) and its end is joined to the piece by the profile link.
- "Link kind 5 onto a closed piece" (FUN_1801aabe0 -> FUN_1801aae70) is the same code path as the above; no DLL run has reached it.
- REFUSED still: a ramp that would run on an OPEN piece (FUN_180175c10 NOT DECODED).
- The piece before c4's re-entry is closed (the "open piece 11 mm away" of 11.64 is wrong).
Checked: tools/tests/areacore_helix_oracle.sh (our C against the DLL's moves in 3D, 11.96).

### 11.93 The silhouette's two passes as McHmm pushes them (2026-12-11, branch core-3)
FUN_1801298f0 -> FUN_180130f00 -> FUN_180128b00 (decomp/hst3d_weave_drop.c): the second pass pushes each segment of the first outline with a flat tool of
radius 0.1 at z -10 (the profile's k = 1 branch: both end vertices, then the edge); the first drops the model's triangles with the same tool inside the
constraint box grown by 0.1. Ported (cam3d_rough.c c3_weave_push, cam3d_finish.c cam_core_bound kind 0). Clipper's outline is gone. The second outline
equals the DLL's to its last digits (c2, c3s0.5, c4s0.5, c5s0.5, c4s1, given the same region vertices). **The thinning is sensitive to the last digit**:
the same region written with 12 and with 17 digits (areacore_stock.py's file against our own offset) can get an arc fitted over another corner, 0.01 mm
of difference in the trim's bottom edge. So on a stock run the scores "on the DLL's layers" are the ones to read.

### 11.94 The trim's arcs (2026-12-11, branch core-3)
The silhouette's, trim's and extension's arcs were chorded at tol / 40 (0.0025 mm) before use, so the pieces' ends lay up to 8e-4 mm off and grazing
crossings moved by millimetres. They are now chorded within 2.5e-6 mm; the trim of c4 + 1 mm stock equals the DLL's to 1e-6.
LEFT, c4 + 1 mm stock: the pass at t 19.75 dips 0.004 mm outside the trim's bottom edge between x 19.78 and 23.15; the DLL ends one piece and starts the
next at x 23.15 and keeps the dip, we cut both crossings (the piece starts 3.4 mm apart). What in the pass writer keeps a 0.004 mm excursion is NOT
DECODED (its trim classification, Eva +0x120). Two of 33 pieces differ there.

### 11.95 am_offsets_refused holds for Core Roughing (2026-12-11, branch core-3)
DLL runs of c5 (D 6, corner 0.3): Min 3 with Max 5.4 (twice the flat radius) ERR 5216; 5.3999999, 5.4001 and 6 run; 6.0001 refused; Min 1.485 with Max 2.98
(over twice Min) refused; corner 0: Max 6 and 6.3 run. gen_area_core now refuses these as Area Mill does. With ToolThicknessXY 0.2 the refusal at
exactly twice the flat was not seen, and XY 0.2 with Z 0.1 gave no moves (cause not checked); the op does not meet either, the stock being in the layers.
Not changed: the 3D Area Roughing core (`!core`).

### 11.96 Test results for 11.91-11.95 (2026-12-11, branch core-3)
areacore_oracle.sh, our C (areacore_port.py), before -> after: pieces 162 / 163 -> 163 / 163 no stock, stock 243 / 245 (c4s1: 31 of 33,
11.94); closed-pass entries 5 / 28 -> 33 / 33 (c2 12, c3 5, c4 11, c6 5); leads 256 / 256 no stock; stock 336 / 378 -> 376 / 378 (the 2: our own stock
offset's last digits, 11.93; on the DLL's layers 378 / 378). e2e plunges 0.1 mm: c3 25 / 25, c4 23 / 23, c5 24 / 24, c6 37 / 37; stock 1: c2 23 / 23, c3
26 / 26, c4 23 / 25, c5 24 / 24; stock 0.5: c2 22 / 22, c3 26 / 26, c4 18 / 22 (21 / 22 on the DLL's layers; the one left is the scorer's, 11.91), c5
26 / 26; conventional 24 / 24; c3 stay-2 29 / 30.
**c2 without stock: order 22 / 22 -> 0 / 22**, as before 11.82: its first piece is an exact point-symmetric tie (pieces 30 and 32, squared distances equal
to 4e-12) that the previous, less exact silhouette happened to settle the DLL's way. Everything else of c2 is equal (pieces, entries 12 / 12, leads 43 / 43);
the same start is why c2's stay-2 and helix runs do not compare. c4s0.5 on our own stock polygon: passes up to 0.5 mm off the DLL's (p95 0.17 mm) where its own
layers give 0.006 mm - the region's last digits move the weave (11.93); how Mastercam's own digits fall there is not measured.
areacore_helix_oracle.sh: off-level groups within 0.01 mm: ring 2 / 2 x 4 (HelixDiameter 60: 1 / 2, 0.027 mm), c4 46 / 46 x 4, c3 60 / 60 x 2.
FUN_1801ae2d0: one more DLL success, areacore_ring/e3 with LinkMaxStayOnSurface 3 (1 of 11 calls): ours 15 of 16 off-level groups within 0.01 mm, the other
0.051. FUN_1801ae890 and FUN_1801aabe0 (kind 5 onto a closed piece) are reached successfully by none of 35 runs (c3, c4, c6, e3, r1 x
LinkMaxStayOnSurface 1 / 3 / 5 / 9 / 14 / 25 / 60).
arealink links 148 / 148; vorpass and areaweave identical; arearough cuts 7892.8 / 8160.4 as before. op_compare on 14 Area scenes: 24 of 25 files differ from
the goldens; run again with the app built at the branch's starting merge 4f1367d6, 22 of the 24 are identical to ours, so they come from the merged
branches; core-3 moves rt_area_core.txt (2202 -> 2203 points) and rt_area_core's NC (NAKTO op 3, the Core op only). Nothing blessed.

### 11.90 Trochoidal Motion (record 0x15ce): the file chain and FUN_1802ce470's top level (2026-12-10, branch msurf-troch) - history, see 11.97
(Superseded: ported in 11.97.)
Read this session (ms = decomp/mcmsurf_all.c, mm = decomp/mcmill_all.c); nothing ported, page 1343 stays greyed, cam2d_dyn.c's
refusal stays.
- **Where it runs.** mcmill FUN_1802a1670 (mm l.458963, the Area / Core Mill driver behind hmmCoreAreaMillDat) works on temp files
  named GetTempDirectory + "tmpCoreMill" + param_18 + suffix: `.raw` (written "wb" by FUN_1801ae0e0 / FUN_1801afbb0 / FUN_1801b4b80
  from the op's chains, reopened "rb+"), `.tmp` (local_7e8: the kernel toolpath, input of the trochoidal step), `Troch.tmp` (local_4e8:
  its output, renamed over `.tmp` on success, l.460263-460268), `Buffer.tmp` (local_3e8), `TC.tmp` (local_5e8), `RawInfo.tmp` (local_6e8:
  six doubles, the two box corners of MutlConvertRawToEMMWithToolOffset's output, l.460246-460251) and `EMM.tmp` (local_2e8, the stock
  as EMM from the `.raw` file, l.460234-460236). The op is read by TpPartOpList::DatabaseRetrieve(param_7) into an ent, and the
  operation (ent +0x68) copied to local_5b48 (l.459225-...), so a local at -X is record offset 0x5b48 - X + 0x68: local_5860 = record
  0x350, local_5858 0x358, local_5838 0x378, local_4618 0x1598, local_4598..4578 = 0x1618 / 0x1620 / 0x1628 / 0x1630 / 0x1638, local_45e1
  0x15cf, local_4988 0x1228, local_464c 0x1564 (the argument list of section 6; offsets here derived from the copy, the field names
  of 0x350 / 0x358 / 0x1598 / 0x1228 NOT DECODED). Correction to section 6: its "0x358 x 0x1638 / 100, else 0.5 x 0x358" is local_5838
  = record 0x378 by this copy (op +0x310 = record 0x378, the feed rate of 11.8 item 2); local_5858 (record 0x358) is the 12th argument.
- **MutlZrestAddTrochoidalMovesMill** (ms l.354158, export 84) is a tail call to FUN_1802ce470 (ms l.463420) with all 21 arguments.
  FUN_1802ce470: DAT_18051cf58 = tol^2; param_11 (D) x 25.4 when inch; FUN_1802d1bc0 (294 lines) loads the EMM / raw input; then
  "rb" param_2 (the kernel toolpath), "wb" param_3 (the output), "wb" param_4 (a per-level buffer). Records are 0x88 bytes
  (FUN_1802d2640 fread, FUN_1802d3660 = FUN_1802d35c0 + fwrite). The loop (l.463588-463679): each record goes through FUN_1802cf7f0
  (ms l.464133): for a record whose int +0x80 == 2 and whose kind (int +0x7c) is 1 (line: the previous point's z equal within tol,
  and xy different) or 2 / 3 (arc: previous z = the record's double [5]), it returns 1 with the level z. Records of one level go to the
  buffer file; when the level z changes by >= tol, the buffer is closed, reopened "rb" and FUN_1802cfe10 (ms l.464344, 516 lines)
  adds the loops for that level, writing to the output, then a new buffer starts; other records are copied to the output directly.
- **FUN_1802cfe10** (per level, skimmed): FUN_1802d1940 reads the buffer, FUN_1802d1060 (318 lines) builds the burial map, then per
  record FUN_1802d2850 / FUN_1802d2b60 split the move into steps, ZrestIsToolBuried (ms 1802cf8d0, in mcmsurf) tests each tool
  position against the map; a buried step is replaced by loops: FUN_1802cefc0 (187 lines) tries a loop of the current radius, which
  shrinks by param_16 % (retry) while >= param_15 (minimum) (l.282-285 of the function), and FUN_1802d24f0 / FUN_1802d29d0 / FUN_1802d3660
  write the loop moves.
- **NOT DECODED** (needed before a port): the 0x88-byte record's fields beyond +0x7c / +0x80 / [0..5], FUN_1802d1bc0's input format,
  MutlConvertRawToEMMWithToolOffset (ms l.352374, 362 lines) and the `.raw` format it reads (mcmill FUN_1801ae0e0 / FUN_1801afbb0 /
  FUN_1801b4b80), FUN_1802d1060's map, ZrestIsToolBuried, FUN_1802cefc0's loop geometry and the writers. Our Area Mill port
  (cam2d_area.c gen_area_hmm) runs mchmm's plans directly, not this file chain, so a port also needs the kernel toolpath in this
  record form (or the loop step redone on our moves - only once the above is decoded).
- **The driver's entry (2026-12-10, for the harness mode).** FUN_1802a1670 has one caller, mcmill FUN_1802a5ca0(ctx, p2) (mm l.461577,
  no direct callers: a vtable method of the toolpath-generator object ctx). It renames ctx +0x28 (a std::string file) to
  "...areaclear2b..." and calls FUN_1802a1670(local_188, ctx +0xb0 (u32), ctx +0xb8, +0xb9, +0xba, +0xbb, lVar3 = the op id, ctx +0x78,
  +0x80, +0x88, +0x90, +0x98, ctx +0x68 (param_13), ctx +0xbc, ctx +0xa0, &.., &.., suffix) (mm l.461747-461770; the order of the stacked
  arguments read from the decompile, to be checked in the asm), then FUN_1802abad0 (the NCI writer of 11.8 item 2). Inside, the
  kernel is mccore run_mchutl_coreareamill(hmmCoreAreaMillDat *, raw, out, &ok) (mm l.460117), or run_mchutl_coreareamill_ext when
  ctx +0x138 is set (mm l.460132), which runs mchmm.dll. A harness mode therefore maps mcmill + mccore + mcmsurf + mchmm, builds ctx
  and the op (TpPartOpList::DatabaseRetrieve, l.459214) from the case, and answers LIC-1 calls as the --lmm mode does.
- **Oracle plan (not built):** a tools/peloader mcmsurf_lmm.c unit mode calling MutlConvertRawToEMMWithToolOffset and
  MutlZrestAddTrochoidalMovesMill on a `.raw` + `.tmp` pair. Neither file exists in the corpus (temp files), and producing them needs
  mcmill FUN_1802a1670's writers (or their formats decoded), so the oracle waits for that decode. The whole-op harness of
  surf_classic3.md 12.7 (LIC-1) does not reach this code: it runs mcmsurf's bnci_surface, not mcmill's Area Mill driver.

### 11.97 Trochoidal Motion (record 0x15ce): decoded and ported (2026-12-11, branch area-troch)
Replaces 11.90's "NOT DECODED" list. ms = decomp/mcmsurf_all.c, mm = decomp/mcmill_all.c. Port: viewer/am_troch.c (the step on record lists, mm),
viewer/am_troch_op.c (an op's moves to records and back), called once per kernel run in gen_area_hmm and gen_area_core (cam2d_area.c) after the passes
are linked and before they are written - where Mastercam runs it (on the kernel's file, before FUN_1802abad0). Check: tools/tests/areatroch_oracle.sh.
- **Driver** (mm l.460139-460275), D = record 0x350: initial loop radius r0 = 0.3 D, or 0x1618 % of D when 5..100; minimum = 0.03 D, or 0x1620 % of D
  when 1..100 (then r0 is raised to it); retry % = 0x1628 when 5..95, else 50; depth p18 = 0x1598 (Max stepover) x (100 + 0x1630) / 100 when 0x1630
  is 0..100; loop feed = 0x378 x 0x1638 / 100 when 5..100, else half; cell 0.25 mm / 0.01 in; climb = (0x1564 == 0). The record stream is in mm;
  `tol` (mccore) is used in part units unscaled.
- **Records** (0x88 bytes): kind +0x7c (1 line: end; 3 arc: start, end, centre, normal, radius; 4 / 6 = the same with a feed first), McHmm move type
  +0x80 (0 rapid, 1 ramp / lead-in, 2 cutting, 3 lead-out / retract). Types DLL-measured (hmm_area_oracle.py, l1 / c3 / c4): Area Clearance - passes
  and all same-level links 2, the ramp 1; Core - passes and stay-down links 2, lead-in 1, lead-out 3 (am_core_emit_lead marks its moves).
- **Cut record** (FUN_1802cf7f0): type 2 at one level. Records before the first cut are copied; then one group per level. The first group starts at
  the position before its first cut, **a later group at its first cut's END** (ms l.463653-463661): a line that begins a later level gets no loop.
- **Per group** (FUN_1802cfe10): depth d = p18 + 2 tol + cell. Map (FUN_1802d1060): the box of the cutting records + R + tol + R + r0, all material
  except cells outside the raw model's XY box (RawInfo). Along each cut record: advance by FUN_1802cf4f0(r); is the tool at the advanced point
  buried - a material cell under it deeper than d from its leading side (ZrestIsToolBuried: left side climb, right side conventional)? Then a full
  circle of radius r (two half circles, ccw climb / cw conventional) at the point before the advance, when it fits (FUN_1802cefc0: the offset
  model's section at least r - tol from its centre); else r x retry % until below the minimum: then no loop and the next record written gets
  the loop feed (kind 4 / 6). Each written piece cuts the map (radius R + cell + tol).
- **Quirks kept** (all DLL-checked): a cut whose box reaches past the map's is not made at all (FUN_1800227a0's error, dropped by FUN_1802d24f0):
  loops of r0 > R - cell at the edge of the cuts; an arc's pieces cut the map from the arc's own start angle; arcs over 3.173 rad in two halves.
- **DLL check**: mcmsurf.dll's own exported function (`peloader mcmsurf.dll --lmm` case line TRO, tools/peloader/mcmsurf_troch.h) on the same
  records: 100 random cases (lines, arcs, levels, pockets, raw boxes; a quarter inch) + 5 kernel streams = **105 / 105, every record within 2e-5 mm**.
  No licence query on the path. With the depth's `2 tol` broken on purpose to `tol`: 4 / 17.
- **Given to both sides, not checked**: the section contours (FUN_1802d1940: the raw model -> tpiftools' offset mesh -> its section). The port
  measures from the model's own walls less R, which is the same for walls and inside corners; round an outside corner the DLL's mesh arc is faceted
  within 0.5 tol: a loop whose fit is that close is generated with a warning on the op (its count). Also by reading only: the raw box (layers' box;
  Area Clearance + the frame, 11.62 ff), no floor in the section (From outside: the level is above it).
- **Refused**: "Keep loop inside machining region" (0x15cf, hidden on the 2D page) - FUN_1802d1bc0 reads tmptc.tmp / tmphardmillrawi.tmp, files another
  operation leaves in the temp directory.
- **Dialog** page 1343: live (mccore HSTTrochoidalMotionPage: edits with Minimize burial, "=" both ways); the tree still shows the page disabled by
  record 0x16e0 as Mastercam 2017 decodes (hst2d_dialog_states.md). The edits clamp to the page's ranges (Mastercam: message 9895-9899).
  Scenes: tools/tests/op_scenes_area_troch.txt.
- **App check** (2026-12-11): a 100 x 50 pocket, D 10: loops posted, tool centre stays inside 6 .. 94 x 6 .. 44 (R + 1 stock); From outside with
  a circle as the avoidance: 5.988 from its wall (R + 1 - tol). Posted loops are two 180-degree R arcs (as the post writes every full circle): the
  3-decimal rounding leaves R up to 0.0011 mm below half the chord in these programs; LinuxCNC's limit for that is not checked here.

### 11.98 INTERIM, PENDING the user (G0-1): no G0 into uncut stock (2026-12-11, branch area-3)
Not Mastercam's behaviour (user_decisions.md G0-1). viewer/cam_g0guard.c, after the generator and before the arc filter, for CAM_AREA and CAM_AREAROUGH: a G0 that reaches material the
op has not cut stops at top + clearance (3D 0.1 mm, 2D the feed plane) and feeds on at the plunge rate; XY and order unchanged. Top: 2D the region's Top of stock; 3D max(Stock Setup's top,
op top, PosZHi). No Stock Setup: max(op top, PosZHi); so stock higher than both is NOT seen. Material is taken as infinite in XY, and earlier operations are not looked at (both conservative). Tools other
than end mill / ball / bull-nose: nothing counts as cut. MCAM_G0_AS_MASTERCAM=1 turns it off; the DLL / stored-NCI comparison scripts set it.
tools/tests/g0_stock.sh (posted NC against a 0.1 mm height map): with the switch off FAIL sx4_gen_arearough (1 G0, 1.475 mm below Z 40) and gen_arearough (2 G0, 1.5 mm below 1.025); with the
rule both PASS. It changes 16 rapids of gen_arearough: 14 more than the map test finds (its rim is taken 0.15 mm in, the rule's 0.01 mm; guess: slivers). No 2D scene triggers the rule, and none
of their NC changes. Other ops that fail the scan, NOT changed: gen_horizarea (4 G0, to Z -2.4) and rt_dctour_finish_depth (1 G0, 0.333 mm below Z 0); both are finishing cuts, and
the scan starts from uncut stock.

### 11.99 Horizontal Area's order - DECODED, in the DLL's order on RASTER.mcam op 2 (2026-12-11, branch area-3)
mchmm.dll traced on RASTER.mcam op 2 (hk = decomp/hmm_linker.c).
- FUN_180184920 (all ancestors) is never called there: FUN_1801bf440 runs it only for pass category (linker +0x1058) 1, 2, 4, 7 (mask 0x96, hk l.32520-32523); Horizontal Area is 3.
- The block is FUN_1801bd390 (categories 2, 3, 4, 7): pass f waits for every unused pass g of the toolpaths DIRECTLY above (FUN_1801c3cb0 with the opposite direction, FUN_180183b80) that overlaps f at
  +0x10f8 = LinkORAdjacentLevelOverlap, and for g's whole component (FUN_1801bd030). FUN_1801be7b0's own lists stay inside one flat (traced, 72 of 78 passes). Ported: ar_order ANCB 0. Seen in the
  trace at step 24: pass 55 (Z 0) waits for 46 45 44 43 (Z 3.175), the passes of Z 0's parent.
- The toolpaths (FUN_1803ff7b0 traced, HMM_TRACE option :P prints its point and its regions): one per piece of the region the tool reaches at the flat's Z inside the containment = the containment minus
  the section the model blocks (cam3d_horiz.c FA); also a piece without any pass. Parents = the pieces of the flat above that hold it (FUN_1803fe090, ar_parents). RASTER op 2: 20 toolpaths and one
  parent each, the DLL's tree. Ported: hz_toolpaths.
- A toolpath without passes links nothing: the passes below it are a tree of their own (traced: at FUN_1801b90d0's 30th call the list of the previous pass's tree lacks exactly the passes below the
  DLL's a0 / a1 / a2). Which function drops them was not found.
- Result: the 74 passes the DLL cuts are in its order (before: 24 of 74). Test: tools/tests/horiz_order.sh. Without the last point 32 of 74; with "walked through" instead also 32.
- NOT DECODED: 4 of the 78 planned passes (DLL numbers 9, 42, 47, 52: small pockets, 0.5 to 4.5 mm across) are never cut by the DLL; we cut them. CORRECTED by 11.103: it IS "Skip pockets smaller than" (record 0x13e8; 0x15f8 is the 2D one). Not only
  their size: pass 18 (4.25 mm) and 45 (1.4 mm) are cut, but both lie inside a larger pass. The linker does choose them (FUN_1801b90d0); next: FUN_1801c48d0's limits 0x1b06 .. 0x1b09 (hl l.4645-4664)
  and the entry in FUN_1801c05c0. Horizontal Area does not read "Skip pockets smaller than" (0x15f8) at all: an op with it set cuts those pockets without a message.

### 11.100 Test: Core Roughing From outside with several chains (2026-12-11, branch area-3)
tools/tests/areacore_multi.sh: two rectangles in one op = the two one-chain ops, move for move (92 + 97 cutting moves), one chain after the other, no crossing at or below Z 0. Red when the
region's index is broken on purpose. Covers the risk of 11.85 (i) for two chains without islands; islands, containment and nested chains are not in it. No stored Mastercam op to compare.

### 11.101 WeaveSubdivision: a contact word's normal DECODED; the chord test's number only partly (2026-12-11, branch area-3)
Ghidra dumps (dec.sh hmm) of FUN_1802538d0 and FUN_180252a70; nothing run against the DLL, nothing ported.
- **FUN_1802538d0(node, out, tool)**: word w = node +8; f = (w & 0xffffff) x 2^-24; k = w >> 25 & 0x3f. (h, v) = the normal's horizontal / vertical part:
  k = 0, bit 24 clear: tool[0x12] = 0 -> (0, 0, 1); else a = f x tool[0], h = -a x tool[0x14], v = sqrt(max(0, tool[0x13]^2 - a^2)).
  k > 0, bit 24 clear: the profile's segment k (tool[8] = points of 16 bytes): h = -(y_k - y_k-1), v = x_k - x_k-1; k past the last point: h = -1, v = 0.
  Bit 24 set: h = -f, v = 1 - f. Then out = (u x h / |h, v|, v / |h, v|), u = the unit vector FUN_18005bd20 gives for node +0's low 32 bits (a packed direction; NOT read).
- **FUN_180252a70(p, d2)**: uses the tool block p[7] (+0x38): radius [1], flat part [3], [0]; a circle's sagitta over the chord sqrt(d2) and a second length (its third argument).
  Ghidra loses the returned value (it goes through XMM0): NOT DECODED, read the asm.
- Left for the port: those two, FUN_18005bd20, our drop for a fibre in any direction (c3_weave_drop knows X and Y only), then 11.53's insertion.

### 11.102 G0-1 interim guard: wider (2026-12-11, branch area-3; still PENDING the user)
- viewer/cam_g0guard.c now also covers the other HST 3D styles (cam_hst_style >= 0, Blend included) and Dynamic Contour. Not OptiRough (its passes are not mchmm's; sx4_gen_optirough passes the test without it).
  3D material top = max(Stock Setup top, the drive model's top). The switch is unchanged.
- Dynamic Contour's 0.333 mm G0 (rt_dctour_finish_depth) IS Mastercam's: FUN_1800451f0 (mcmill_all.c l.48759-48768) sets copy k's top to the copy before's depth; FUN_180045770 (l.49101-49103,
  plunge_move l.49717) then puts the incremental feed plane 3 above -3.333. Guarded the same way; its clearance is the feed plane.
- g0_stock.sh with the guard off: FAIL rt_dctour_finish_depth, gen_raster (8 G0, 3.739 mm), gen_horizarea (4, 2.4), gen_blend, gen_blend_across, gen_blend_spiral (34, 14.73), sx4_gen_raster. With it: PASS.

### 11.103 Horizontal Area: "Skip pockets smaller than" - DECODED, ported (2026-12-11, branch area-3)
- The record is 0x13e8 for 3D (0x15f8 is the 2D record): mckernel writes it as MinProfileDiameter for kernel styles 0 and 3 (mk l.89596). RASTER.mcam op 2 has 0.20625 in there: 11.99's "the op's is 0" was wrong.
- FUN_180193bf0 (hmm_linker.c l.2442-2460) drops a Horizontal Area pass unless MinProfileDiameter < the diameter of its region's boundary loop. That is why the DLL plans but never cuts passes 9, 42, 47, 52.
- Ported: cam3d_horiz.c, after ar_order. DLL sweep on RASTER op 2 (tools/tests/horiz_skip.sh): 0 -> 78 of 78 cut; 0.1 -> 2 dropped; 0.20625 -> 4; 0.8 -> 6; the same passes as ours each time.
- Left: Area Roughing (style 0) gets MinProfileDiameter from the same record; our gen_arearough does not read it (not checked whether the page can set it).

### 11.104 Ball / bull-nose Area Roughing: no WeaveSubdivision there - ported (2026-12-11, branch area-3)
- WeaveSubdivision 0x1bc2 defaults to "VorProfileFlatRad < 1.5 x MachWeaveResolution" only for plan 0x1436 (Waterline); every other plan, Area Clearance 0x1435 included, has "false" (hmm_pass0.c l.811-833).
  mckernel never writes it. Traced on the DLL with a ball D 6: Eva +0x1001 = 0, FUN_18040adc0 never called. So 11.42 / 11.53 / 11.101's blocker was not one for Area Roughing: the grid chain's
  gate is gone, and WeaveResolveAmbiguous 0x1bef (hp l.1112-1120) is on for these tools.
- Checks: areaweave_ball_oracle.sh (corner 3, 2.9, 2.99 on seven models): all loops, start vertices and orders identical. area3d_ball.sh (BRACKET4, our run against the DLL's): ball D 6 42 / 42 passes,
  order 42 / 42; ball D 3 124 / 128 (104 with WeaveResolveAmbiguous off); D 6 corner 2.95: 40 / 40 passes, order 14 / 40 (the DLL takes pocket pass 19 before 20, we 20 before 19; cause NOT found).
  The old grid chain printed no comparable order; its path was 33 rapids down against 14, now 14.
- D 3's other 4 passes differ by 0.06 to 0.09 mm in their box, in pockets hardly wider than the weave's spacing (4.6 .. 8.2, 7.3 .. 8.7 and their mirror images); the larger one is ours. Cause NOT found.
- A pocket made only of two-node rings whose Voronoi fails gives no passes (before: the op was refused).
- Left: FUN_18040af10 (Waterline's subdivision; still refused there). Decoded for it: FUN_18040adc0: length <= p0 no; window differs yes; normals differ by more than p4 yes; else only when length > p3.
  FUN_18005bd20 unpacks a direction (inverse pseudo-angle in [0, 4): (1-f, f), (-f, 1-f), (f-1, -f), (f, f-1)); FUN_18004d7e0 packs it. FUN_180252a70 returns 0 for its call here. New fibre =
  perpendicular to the edge (FUN_180111ea0 / FUN_180112410).
- Core Roughing (cam_core_vor) and 2D Area Mill (am2d_vor_passes) keep the same gate, by reading wrong for their plans too; not lifted, no oracle run.

### 11.105 Air chains / trim to rest material (kernel mode 4): NOT STARTED, still refused
Plan 0x1416's evaluator: FUN_1802ed680 tests the plan type (decomp/pencil/d2.c l.391) and reads EnableTrimToBoundaries 0x1b4e, 0x1ce7, and for 0x1416 alone 0x1e61 with the lists 0x1e62 / 0x1e63. It also
needs the link of OPEN Area Clearance passes (trimming opens them), which our linker refuses. Start there.

### 11.106 Area Roughing: "Skip pockets smaller than" - DECODED, ported (2026-12-11, branch area-3)
- Record 0x13e8 -> MinProfileDiameter (mk l.89596-89600, the same record as Horizontal Area, 11.103). FUN_180193bf0 (hk l.2412-2460) drops a 0x13f9 / 0x13fd pass when FUN_18027b0b0 <=
  MinProfileDiameter, after ExcludeFirstLevel. The diameter: MeasureCurveDiameter of the Voronoi region copy's loop with the largest three-sweep value (FUN_1805540e0, ported in hv_copy;
  new hv_copy_loop_dia), i.e. at the clearance r' AFTER the VorProfileFlatRad push, per region (a pocket the push splits gives several). Taken per pass in wlvor_pocket (WlVorOut.rdia),
  dropped after ar_order (cam3d_finish.c gen_arearough). A dropped pass is not a ramp candidate (guess: FUN_1803a3bf0 takes it out of the toolpath group). The grid chain (Core, flat tip
  with Z stock) uses 2D's measured region rule (ar_skip_small; ours, labelled).
- Check tools/tests/area3d_skip.sh (BRACKET4, our C against mchmm.dll with the same MinProfileDiameter): bull D6 r1 at 0 / 6 / 12 / 20 / 30: 40 / 36 / 12 / 12 / 12 passes cut, ours the
  same, order in place; ball D6 at 0 / 12 / 30: 42 / 16 / 12, the same. RED first: the diameter of the weave pocket's loops BEFORE the push: FAIL at 6 / 12 / 20 (36 / 36 / 36 against 36 / 12 / 12).
- [CORRECTED in 11.109: there is no such checkbox for op 132; ms l.109040 is a classic surface page indexing the op struct, not the record] The page's checkbox is record 0x13f0 (mcmsurf ms l.109040-109047 / l.109274-109279: the value is written back only when it is set, else left stale); mckernel reads
  K+0x330 without it (mk l.89596-89600, no K+0x338 test there). Checked on Mastercam's stored NCI: RASTER.mcam op 2 has 0x13f0 = 0 and 0x13e8 = 0.20625 in, and its NCI has no
  cut in any of the 4 pockets we drop (0 of our 65 cut points there have an NCI G1 point within 0.02 in at the same Z; kept pockets: 319 of 400 sampled). So the stale value
  counts with the box off, as ported. BRACKET4's records (default and the test op) hold 13.2 with the box off: gen_arearough there now drops pockets below 13.2 mm (op scene
  gen_arearough 7385 -> 2930 points). Not checked: whether Mastercam resets 0x13e8 on a tool change for 3D (FUN_18018b3b0 is 2D's 0x15f8 rule).

### 11.107 Core Roughing / 2D Area Mill: the WeaveSubdivision gate lifted (2026-12-11, branch area-3)
- 0x1bc2 is "false" for every plan but 0x1436 (hp l.810-834), so cam_core_vor and am2d_vor_passes no longer refuse VorProfileFlatRad < 1.5 x MachWeaveResolution; WeaveResolveAmbiguous
  0x1bef (hp l.1112-1120, every plan) is set by that test. Core still refuses a flat tip / a ball (not checked for 0x1460).
- With the 2D macro's ToolCornerRadius 0.05 D the case never arises in the app: MachWeaveResolution <= 1.414 x 0.05 D, so 1.5 x it <= 0.106 D < 0.45 D = VorProfileFlatRad. Only the cam_cli
  oracle commands (corner 0.3) reach it.
- Check tools/tests/areacore_subdiv_oracle.sh (cam_cli areacore-model, corner 0.3, D 1 / 0.8, against mchmm.dll's 0x1460 passes): c4 D1 192 / 192 pieces, ref->ours p50 0.0037 max 0.0065
  (D6 baseline c4: 0.0039 / 0.0062); c5 D1 130 / 130 exact; c4 D0.8 241 / 241 p50 0.0041; c5 D0.8 162 / 162 exact. RED before: all four refused NOT DECODED. 2D: no oracle can reach the case (above).

### 11.108 Bull D6 r2.95 order 14 / 40 (area3d_ball.sh n6): cause FOUND, not fixed (2026-12-11, branch area-3)
- The DLL's entries follow our rule (nearest point + 3 x ProfileLinkRadius, stopping at P0, am_enter_at / FUN_180279f90) on its own chain except 14 -> 13 (-2.975): there it enters at P0
  of pass 13 (7.1110, 4.6750), the advance stopping at the fragment's end. The DLL's passes 13 / 14 / 15 start at y 4.675045, ours at y 10.32495: the mirror points about the part's
  symmetry line y 7.5. Our entries thus differ; on the ring at -6.585 (DLL 27) we enter at y 7.600 against 7.433, and the next pass is the nearest of two mirror pockets: ours the upper.
- Checked: MCAM_AR_ENTRY="6 7.6138 6.4228" (testing hook in ar_order: the DLL's entry on the 7th pass) -> order 40 / 40; the DLL's first entry alone (11.84's known first-pass miss)
  -> still 14 / 40. Guess (NOT checked): the start vertex comes from the region's highest top node (FUN_1805540e0's +0x68 / +0x70, strict >), a near-tie of the two mirror nodes decided
  by last-bit clearances. Next: dump the top nodes' clearances (ours: hv_copy; DLL: HMM_TRACE on FUN_1805540e0) at Z -2.975 for n6.
- Ball D3's 4 passes 0.06 - 0.09 mm off (11.104): NOT looked at further (next: areaweave_cmp.py on BRACKET4 at Z -0.975 / -6.585 with the D3 parameters, to see whether the weave
  pockets already differ there).

### 11.109 Skip pockets 0x13e8 on a 3D op: no checkbox, never reset - PROVEN from the decomp (2026-12-11, branch area-3)
- 11.106's "checkbox 0x13f0" was a misread. FUN_1800a5d80 / FUN_1800a66d0 (ms l.108918-109280) index cur_op_exref, the op struct = record - 0x68 (tool diameter op +0x2e8 =
  record 0x350, hmm_macro.py), and branch on the opcode at op +4 (10 / 0x83, else): a classic surface page whose fields are records 0x1450 / 0x1458 (0x1670 / 0x1678 for
  opcodes 10 / 0x83). On op 132, record 0x13f0 is Spiral / Radial's RadialFocalPointX (cam3d_finish.c l.4420, mk l.88158-88340).
- Op 132's page for UI styles 0 (Area Roughing) and 4 (Horizontal Area) is HSTRoughTransitionsPage (dialog 0x534, ctor FUN_18009edf0 ms l.104078; chosen by the page
  factory ms l.570373-570380, case 8, switch on local op +0x3744 = record 0x16bc). Its init FUN_18009f270 calls FUN_1800a3800 (l.107379-107390): edit 668 = local op +0x3470 = record 0x13e8 (local op = record + 0x2088).
  Its OK FUN_18009f970 calls FUN_1800a3b10 (l.107550-107557), which writes it back whenever the page was shown (+0x1570), with no checkbox. The only other writer of local
  +0x3470 is OptiRough's page (FUN_180095d60, l.97704). No tool-change rule for 3D: FUN_18018b3b0 (mcmill l.274736) is the 2D page's rule for record 0x15f8.
- The op -> kernel copy FUN_180923f60 (decomp/proj/d4.c l.125: TP+0x390 = op +0x1380 = record 0x13e8, i.e. K+0x330) is unconditional. mckernel reads K+0x330 at l.89596
  (MinProfileDiameter), l.90173 and l.203900. Nothing in mckernel reads K+0x338. So the stored value reaches the kernel unchanged, and BRACKET4's 13.2 applies as ported.
- Corpus (scan of every op 132 with UI style 0 in <cad-files>, 2017 / X9 layouts): RASTER / HORIZONTAL op 4 have 0. TUTORIAL 2 SWARF (2017 / X9, inch) op 1 has
  0.4125, MOLD BOTTLE X9 op 1 0.55, TUTORIAL 2 SWARF_METRIC op 1 14.3, WATERLINE (2017 / X9) op 2 1.1 in. All are Core (grid chain, ar_skip_small) with Add cuts or Corner
  rounding on, which we refuse. Run with Add cuts off and MCAM_AR_SMOOTH_DIAG (fileop, MCAM_AR_SKIP stored vs 0):
  inch SWARF and MOLD BOTTLE drop nothing (identical moves). WATERLINE fails in OCCT (surface 128). SWARF_METRIC drops one strip
  (x 62.06 .. 63.26, y -33.8 .. 33.8, our levels 10.159 / 10.484 and its ramp from 11.457). In the stored NCI, the level just below (10.072) has no feed point within
  0.3 mm of any of the 50 dropped flat points. The level above (11.268) cuts along it (48 / 50). Our level set is not Mastercam's (Add cuts off), so this does not
  contradict the port, but it does not prove it. The proof is the decomp above, plus RASTER op 2's NCI (11.106, style 4, same page).

### 11.110 Bull D6 r2.95 order 14 / 40 (area3d_ball.sh n6): both causes FOUND, not fixed (2026-12-11, branch area-3)
- Testing hooks in gen_arearough: MCAM_AR_WDUMP=PFX writes each level's weave loops to PFX.<level> in cam_cli areaweave's format. MCAM_AR_WLOAD="k:FILE,..." replaces
  level k's loop vertices with given ones. "arentry" lines (MCAM_AR_ORDER) print each pass's entry and P0.
- Ours vs the DLL's loops (HMM_TRACE=18040b6f0:W on n6, areaweave_cmp.py per level): the same loops and vertex counts, keep bytes equal, positions within 1.0e-10 to
  1.7e-10, some contact words differ (-2.975: 36). Not bit-exact for this tool (VorProfileFlatRad 0.05, WeaveResolveAmbiguous on), unlike the r1 models of 11.34-11.37.
- Cause 1, the mirror start vertex: with the DLL's loops at -2.975 (MCAM_AR_WLOAD), our passes 6 / 7 / 8 start at y 4.67505, the DLL's P0 (pass 13: 7.11103, 4.67505).
  So the tie is decided by the weave's last bits (1e-10). The three-sweep diameter / far vertex of FUN_1805540e0 is the guess for where. The fix is a bit-exact weave
  drop for corner radii near R (FUN_180128800 band / ball contacts, 11.36).
- Cause 2, one entry: with every level's loops the DLL's, the order is still 14 / 40. Our entry on pass 6 (-2.975) is (7.8312, 2.1850): the nearest point to the previous
  entry (7.4673, -0.0060) plus 3 PLR. The DLL enters at P0 (7.1110, 4.6750). Forcing that (MCAM_AR_ENTRY="5 7.111032 4.675045") gives 40 / 40, and our next entry becomes
  (7.6172, 6.4213), within 0.003 of the DLL's (7.6138, 6.4228). Why the DLL enters a pass at P0 here is NOT DECODED. Next: trace FUN_1801c05c0 / FUN_18027a590 /
  FUN_180279f90 (:O) on n6 at the 14 -> 13 link to read the point they are given.

### 11.111 Bull D6 r2.95 (n6): the "P0 entry" is the ordinary rule; ExcludeFirstLevel's passes stay in the entry chain - DECODED, ported (2026-12-11, branch area-3)
- **Correction to 11.110 cause 2.** Traced (HMM_TRACE=1801c05c0,18027a590:O,180279f90:O on n6, <scratch> entr.py): every pass, the P0 one included,
  goes through FUN_18027a590 + FUN_180279f90. Call 12 (DLL pass 13, Z -2.975): reference (5.27758, 3.85391) = call 11's result, nearest (7.12883, 4.05170), advance
  1.11375 stops at the fragment's end = P0 (7.11103, 4.67505) (11.19's rule). Our reference there was (7.4673, -0.0060): our earlier entries differed.
- **Cause:** FUN_1801c05c0 is called on the 7 passes ExcludeFirstLevel drops too (calls 0-6, Z 1.025), and call 7 (the first kept pass) takes call 6's result
  (21.29603, -6.0) as its reference. So the dropped passes are ordered and entered with the rest and only leave at their turn (FUN_180193bf0 hk l.2412-2421).
  This is 11.84's "known first-pass miss".
- **Port** (cam3d_finish.c gen_arearough / ar_first_mask / ar_order's new ENT output / ArP.hasref): ar_order runs over all the passes. A kept pass whose predecessor
  in that order was dropped is entered from the dropped pass's entry (ar_cut_passes). Then P / PAR are compacted as before. MCAM_AR_FIRSTREF0=1 (testing) keeps the old rule.
- **The tree (step 2) with the dropped level in the order:** ar_order's root[] joined every parent link. In area3d_first "two" / "mid4" a ring below two separate strips has
  both as parents (ar_parents), so the strips became one tree: 1 / 6 and 10 / 22. The DLL (traced, the same hooks) goes from the first strip's child to the nearest free pass. Now a
  parent link joins two trees only where a pass of each overlaps (am_overlap at DOV, the test step 1b uses). This is a GUESS: FUN_1801bff00's neighbour relation is still NOT
  DECODED (11.60). MCAM_AR_ROOTPAR=1 (testing) keeps the old rule. The filter is applied for Area Clearance only (ar_order's ANCB). With it on Horizontal Area,
  horiz_order.sh fell from 74 / 74 to 32 / 74 and horiz_skip.sh failed 6 / 6. Gated, both are back to 74 / 74 and 6 / 6 PASS.
- **Checks** (<scratch>): n6 with the DLL's weave loops (MCAM_AR_WLOAD, 11.110): 40 / 40, and the entries are the DLL's to 1e-6 (the old rule: 14 / 40).
  area3d_first: part_top 40 / 40, **top0 34 / 34 (was 12 / 34)**, mid4 22 / 22, mid6 6 / 6, two 6 / 6. Before the tree filter: mid4 10 / 22, two 1 / 6 (the red case).
  area3d_order 40 / 40, 40 / 40, 128 / 128, 40 / 40, 128 / 128. area3d_skip 8 / 8 PASS. op_compare: gen_arearough / sx4_gen_arearough moves unchanged.
- **Left (links, NOT DECODED):** rapids down per run. b6: DLL 14, ours 12 (was 14 / 14). n6: DLL 12, ours 10 (was 13). b3: 9 / 20 (was 22). Traced n6: after pass 13 (-2.975) ends at P0, the DLL
  goes up to clearance 9 and back down to -0.975 at (7.530, 6.261), then ramps from -2.975. We link down at the level (ar_cut_passes stat[3], z0 = the parent's Z, distance
  1.64 <= LinkMaxStayOnSurface). FUN_1801ae2d0 / FUN_1801ae890 (the stay-down test) are not read. The old equal counts came from different (wrong) entries.

### 11.112 The weave on corner 2.95 / ball D3 is bit-exact: the 1e-10 came from the mesh, not the weave (2026-12-11, branch area-3)
- gen_arearough slices its own mesh M (doubles, our triangle order). The DLL oracle reads the dumped STL (%.12g text) through McHmm's Database Loader (its number parser,
  weld and strip order, hmm_stlmesh.h, 11.37). Near tangency (corner 2.95 of R 3) the last-bit differences of the input grow to 1e-10 in the weave vertices.
- Testing hook MCAM_AR_HSM=1 (with MCAM_HMM_DUMP): M is replaced by the dumped STL read through hsm_read / hsm_build, i.e. the DLL's triangles. Production is unchanged
  (in Mastercam the mesh is Mastercam's own; ours is our tessellation either way).
- **Checks:** n6 with MCAM_AR_HSM, MCAM_AR_WDUMP against the DLL's W< loops (areaweave_cmp.py, levels 0-8): **every loop identical, max gap 0, words differ 0, keep differ 0**
  (without the hook: 1.56e-10 at -2.975, the red case). New tools/tests/area3d_ball_hsm.sh (area3d_ball.sh with the hook): b6 42 / 42 order 42 / 42, b6h 42 / 42,
  **b3 128 / 128 passes, order 128 / 128 (was 124 / 128: the 4 ball D3 passes 0.06 - 0.09 mm off, 11.104 / 11.108, had the same cause)**, **n6 40 / 40, order 40 / 40
  (was 14 / 40)**. n6 path: DLL cuts on ours 18021 / 18021, DLL entries on ours 26988 / 27022.
- So 11.108's guess (top-node clearances, a near-tie of mirror nodes) is settled: the tie is decided by input bits. Our C weave is the DLL's when given the same triangles.

### 11.113 Air chains / trim to rest (11.105): still NOT STARTED (2026-12-11, branch area-3)
- Read only: FUN_1802ed680 for plan 0x1416 (decomp/pencil/d2.c l.391-450) reads EnableTrimToParametricValues 0x1e61 and, when it is set, the int list 0x1e62 and the real
  list 0x1e63, then calls FUN_180276d70(set, frag database +0xa8 +0x180, out, ints, reals). The same block is in decomp/proj/h5.c l.2112, proj/h2.c l.3335 and raster/tb.c l.812.
  Next: FUN_180276d70, then the boundary trim with EnableTrimToBoundaries 0x1b3f (pencil.md 2.4 item 3), then the links of open Area Clearance passes.

### 11.114 Step 2's set (FUN_1801bff00) DECODED; the toolpath and its region are McHmm's Voronoi region - the overlap-filter guess of 11.111 replaced (2026-12-11, branch area-3)
hk = decomp/hmm_linker.c, hx18 = decomp/hmm_linker_x18.c, hz = decomp/hmm_zplan.c.
- **FUN_1801bff00** (hk l.32836-32960, via FUN_1801bfbd0 l.32698 / FUN_1801bfd80): a breadth-first closure from the previous pass. With plan +0x10d0 = WholeLevelBeforeNext (true for Area
  Clearance, 11.18) each frontier pass adds FUN_1801c3cb0(dir +0xf40) and FUN_1801c3cb0(!dir) of its frag (FUN_1801c4730); the frontier minus what is already in the set (FUN_18000d620) is the
  next frontier, until empty; then minus +0xfb0 (taken). (Without +0x10d0: the +0x110 map and the +0x340 hash lists.) FUN_1801bfd80 caches each set in +0xe90 and reuses it for a pass inside it.
- **FUN_1801c3cb0** (hk l.35609): the toolpath of the frag (FUN_180283c20), then FUN_180183b80 (dir 0) / FUN_180184200 (hx18 l.1327 / l.1650) on the graph +0x1028, then FUN_1801ca490 copies those
  toolpaths' passes. FUN_180183b80: BFS from the toolpath's node over the edge map +0x80; a reached node with a toolpath key (+0xc8) is a result and is not expanded, a key-0 node (no passes) is
  walked through. The graph's pairs are FUN_1803ffdb0's (toolpath, parent) list (hz l.4279-4420, FUN_1803fe090's parents, or (toolpath, 0) without one) added by FUN_180400db0 (hz l.4506-4560:
  FUN_1802ed200 node, FUN_1802ed2c0(&parent, &toolpath) edge; hst_linker.md 19.1: that is pair (toolpath, parent), the parent a successor). So step 2 = every pass of the connected toolpath
  tree, over every parent link - 11.111's "join only where passes overlap" was a guess and is gone (MCAM_AR_TOVF=1: testing, the guess).
- **Why the old rule (every parent link) failed area3d_first "two" / "mid4":** our parents were wrong, not the closure. Traced (HMM_TRACE=1801bff00:k:3,1801c3cb0:4 on "two"): after 74 -> 80 the
  closure from 80 is {74, 80} - one parent. Ours gave the strip at Z -4.5 both strips at Z -4 as parents, because ar_toolpaths took each toolpath's region from the WEAVE pocket (W), and one
  pocket (weave loop 0, x -2..23) holds both strips. In McHmm one CTessToolpath is one Voronoi region of the pocket (the strips are regions 0 and 1 of hv_regions, MCAM_VOR_SPECDUMP), and
  FUN_1803fe090 takes its test points from the toolpath's own 0x1e / 0x1f items (hz l.2924: item type - 0x1e < 2) = the region's t = 0 loops (written with kinds 0x1e / 0x1f by FUN_180557f60).
- **Port** (cam3d_finish.c): WlVorOut.rgn = the Voronoi region of each record (wlvor_pocket); gen_arearough keeps each region's t = 0 loops (Rg, outer CCW, islands CW) and ArP.rg; ar_toolpaths
  joins the passes of a region into one toolpath and runs ar_parents on Rg (the weave pocket only where a region has no t = 0 record). ar_order joins every parent link (ANCB or not).
  MCAM_AR_WREG=1 (testing): the old regions.
- **Checks** (ours against the kept DLL runs of <scratch>, same meshes): area3d_first part_top 40 / 40, top0 34 / 34, mid4 22 / 22, mid6 6 / 6, two 6 / 6; area3d_order
  40 / 40 / 128 / 40 / 128; area3d_ball b6 42 / 42, b6h 42 / 42 (b3 124 / 128, n6 14 / 40: the mesh bits, 11.112); area3d_ball_hsm b3 128 / 128, n6 40 / 40. Every move file identical to the
  baseline's. RED: MCAM_AR_WREG=1 with the overlap filter gone: mid4 10 / 22, two 1 / 6. Horizontal Area (hz_toolpaths, ANCB 0) is not touched: horiz_order / horiz_skip in the final suite.
- Not covered: a region without passes between two levels (the key-0 walk-through): ar_toolpaths only knows toolpaths with passes.

### 11.115 The retract-or-stay-down choice between toolpaths: the rule DECODED (= ours); the n6 / b6 differences are the ramp start on arcs (2026-12-11, branch area-3)
- **The choice** (traced on n6 with MCAM_AR_HSM: HMM_TRACE=1801a9e50,1801aa2a0,1801ab9a0,1801b0690,1801b0e90,1801adee0,1801ab030,1801af630:x,1801adee0:O:S). FUN_1801a9e50 kind 5 (another
  toolpath) -> FUN_1801aabe0 (hk l.17577): unless LinkForceRetractRampMotion (+0x124b), FUN_1801af250 (hk l.20737): both passes 0x13f9 (or both 0x13fd / 0x13fa / 0x13cd) and the target's toolpath in
  FUN_180184200(graph +0x430, the previous pass's toolpath) = its children (11.114's pair direction). True -> FUN_1801ab030 (hk l.17806): the ramp fragment FUN_1801af630, its start S
  (FUN_180174910), FUN_1801adee0(previous end E, S) = the profile link at the previous level; it failing -> FUN_1801ab9a0 (up and across, FUN_1801b0690 -> FUN_1801b0e90). False ->
  FUN_1801aae70 (hk l.17732) -> FUN_1801ab9a0. Ours (ar_cut_passes) already did this except that it asked "a parent at the previous pass's Z" instead of "the previous pass's toolpath is the parent":
  now the latter (MCAM_AR_DOWNZ=1: testing, the old test). No test moved (the two coincide on every case).
- **Where we differ (n6, HSM):** 39 links; the DLL: 8 kind 4 (= ours), 21 profile links down, 5 FUN_1801adee0 failures -> retract, 4 + 1 FUN_1801aae70 retracts. Ours: the same at every link but
  two (our passes 6 and 26, the targets after the P0 entries): FUN_1801adee0 fails in the DLL because its S is (7.53036, 6.26083), 1.64 from E (7.11103, 4.67505); ours is (5.306, 8.477), 4.21
  from E, and our profile link succeeds. Same ramp fragment (the target), same n (18), same direction; the DLL's F_i alternate between two points of the small loop (F_0 = F_2 = (7.5304, 6.2608),
  F_1 = (5.9991, 9.1841), chord 3.30), ours do not. So the ramp placement FUN_180174910 / FUN_18027e400 differs on this loop of arcs: our passes are chorded polylines and am_ramp_x takes the
  earlier crossing along the walk; the DLL's arc branch takes the circle-circle crossing FUN_180051ab0 "with its parameter in [0, 1]" (11.69) - which root first is NOT DECODED. Next: keep
  the Voronoi passes' arcs (WlVorOut.arc / arcc exist) into ArP, and read FUN_180051ab0's root order (decomp/hmm_meas.c l.1175-1391 calls it). The rapids-down counts (DLL / ours, HSM): n6 11 / 9.
- The approach heights of the rapids (ours 0.5 to 0.9 above the DLL's: level + max(1, h) vs our lrho + Stepdown) are the open 11.68 item 5, not this one.

### 11.116 Air chains / trim to rest (plan 0x1416): FUN_180276d70 read; it is not on the air-chain path (2026-12-11, branch area-3)
- FUN_180276d70 (Ghidra DecompAt, scratch <scratch>): for each frag of the set (param_3) it walks the frag's pieces (FUN_18027f1d0 / FUN_180280eb0) counting
  them over the whole set (iVar25), and where the int list (TrimSegmentIndices 0x1e62) names that count it takes the point at the real (0x1e63): 0 = the piece's start, 1 = its end, else
  interpolated (arc pieces by angle, flags & 10); the frags are then cut there (FUN_1802829c0). It runs only when EnableTrimToParametricValues 0x1e61 holds (decomp/pencil/d2.c l.391-450).
- The 2D macro's air-chain branch (mk l.83495-83527) makes plan 0x1416 "Edit Passes to Boundaries" over TrimBoundaries (ekPlanTcb3) and MachiningPassesIn (ekPlan4a) and writes only
  EnableTrimToZRange false and TrimBoundaryThickness 0.005; nothing in mckernel writes 0x1e61..0x1e63 (grep). So the parametric trim is reached only if 0x1e61's plan default is true - the
  default function of plan 0x1416 is NOT READ. The boundary trim (EnableTrimToBoundaries 0x1b3f, FUN_1802ed680's main path; pencil.md 2.4 item 3) and the links of open Area Clearance passes are
  the work left. Still refused (gen_area_core: "air chains ... plan 0x1416").

### 11.117 The profile ramp's placement on a closed fragment of lines and arcs DECODED and ported (am_ramp_frag); n6 links 6 / 26 now = the DLL (2026-12-11, branch area-3)
hr = decomp/hmm_ramp1.c, hm = decomp/hmm_meas.c. Decompiled for this (tools/ghidra_scripts/DecompAt.java on ghidra_hmm, scratch <scratch>): FUN_180051ab0,
180051e00, 180052110, 180051d20, 18027d740, 18027f1d0, 1802804e0, 180280ce0, 180280990. Traced: HMM_TRACE=180174910:X,18027a130:O on area3d_ball_hsm n6 (tr.py in that scratch).
- **FUN_18027e400's arc branch (hm l.1175-1391)**: the piece (centre +0x110, radius +0x128, start +0xe0 = the position for the first piece (FUN_1802804e0), end +0xf8, direction byte
  FUN_180280ce0 = (flags & 0xf000000) == 0x4000000 xor the iterator's reversal) is tried when the circles meet (|c - C| <= r + s, max(r, s) <= |c - C| + min(r, s)). FUN_180051ab0 gives
  the two crossings' parameters, min first; each FUN_180052110 = the angle from the start in the walking sense (atan2; the nearer of a and a + 2 pi to [0, sweep]) / the sweep
  FUN_180051d20 (in [0, 2 pi)). **The root chosen** (disassembly 18027e677-18027e6ad): xmm2 = t[1] (the larger); if t[1] is not in [0, 1], t[0]. The point FUN_180051e00 = the start
  turned by sweep x t about the centre (byte 0 = counter-clockwise). Arcs are not snapped to their ends (lines are, 1e-5, start or end).
- **FUN_180174910 (hr l.1-324) on a closed fragment**: start at the fragment's end position, the step's sign flipped (walking back). No crossing before the fragment's start (FUN_18027e400
  returns the iterator's end, param_6 = 1) -> the LAB_180174bb9 branch: if no station was placed since the last such hit (iVar20 == local_154), one count is used up and FUN_18027a6a0 ->
  FUN_18027d740 gives **the piece end farthest from the start point** (strict >, pieces in fragment order, the first piece's start too); it is pushed with that count and becomes the centre;
  the start position is pushed with the same count; the walk resumes from the fragment's end position (FUN_18027b050). So on a loop smaller than ScanForward the stations jump to the
  far vertex and around: n6's pass 14 (Z -4.975 -> -6.585, n 14): the DLL's 14 walks all end at the start, the stations alternate P / X = (5.835137, 7.708167); pass 13's (n 18):
  P -> (hit) X = (5.999100, 9.184053) -> B (7.530364, 6.260831, the crossing at 3.3 from X on the arc through P) -> X' -> (hit) -> B ... - the trace's points.
- **The descent FUN_1801753f0 (hr l.3433-3690)**, the branch taken (frag +0xb9 set; checked on the DLL's Z): z(c) = (1 - c / n) top + (c / n) z. Where F_i+1 and F_i+2 have equal counts
  (the hit pushes) the drop z(c_i) -> z(c_i+2) is split at F_i+1 by t = |F_i+1 - F_i| / |F_i+2 - F_i| (d1 / (d1 + d2) when 0); FUN_180174ff0 as 11.69 item 2 (clamped XY distance from the
  span's start). Checked on n6's DLL moves: P's Z -2.981134 = -2.975 - 0.1111 x 0.18219 / 3.3, v0's -2.998447, v6 at the full step (|v6 - v16| = 3.368 > 3.3), flat to B.
- **Port**: viewer/cam2d_area.c am_ramp_frag (the helpers hm_arc_*); gen_arearough keeps each Voronoi pass's span arcs (ArP.ai from WlVorOut.arc, centres ar_arcc) through
  reverse_loop_ai / rotate_to_ai / am_enter_at_ai; ar_cut_passes calls am_ramp_frag (MCAM_AR_RAMPX=1: testing, the old chord walk am_ramp_x). The 2D callers (cam2d_area.c) still use
  am_ramp_x. Not covered: open fragments (the bounce, bVar21), FUN_18027d740's call FUN_18027e040 (not read, its result unused there).
- **Checks** (area3d_ball_hsm n6, <scratch> against red/): DLL entries on ours 27022 / 27022 (old 26988), our cuts on DLL 21492 / 21492 (23293 / 23448), our
  entries on DLL 21619 / 21684 (20115 / 20168); order 40 / 40. Links 6 / 26 now go up as the DLL (S = (7.5358, 6.2637), DLL (7.5304, 6.2608): our entry is 0.0037 off, 11.110).
  RED: MCAM_AR_RAMPX=1 gives the old numbers. **Left**: links 7 / 27 (to the n 14 loop): the ramp start is now the DLL's (our (8.068815, 7.434874), DLL (8.068815, 7.433204)) and the DLL
  stays down with a profile link (arc r 0.37125 - line - arc); ours fails am_profile_link: the line / the end arc are not in our tool-centre region T (am_line_in_T) for all 16
  radius choices. Rapids down (area3d_path.py) DLL 12, ours 14 (old 10, the two links 6 / 26 the other way). Next: compare our T at Z -4.975 near (7.6-8.07, 6.4-7.5) with the DLL's
  (the stay-down test FUN_1801adee0's region).

### 11.118 Plan 0x1416's defaults: EnableTrimToParametricValues 0x1e61 = "false", EnableTrimToBoundaries 0x1b3f = "true" (2026-12-11, branch area-3)
- FUN_180303a20 (decomp/scallop/d3.c l.149, called from FUN_1802f5dc0 d2.c l.375 for every plan but 0x1439 when iVar2 != 7 and local_res10 == 0) declares inside its
  `if (param_2 == 0x1416)` block (d3.c l.544-) FUN_18038b890(0x1e61, type 2/2, default L"false") (l.641-644); 0x1b3f is "true" for 0x140d / 0x140f / 0x1416 / 0x1460 / 0x146f
  (l.425-431, mask 0x205 on param_2 - 0x140d). The 2D macro's air-chain branch writes neither (11.116), so FUN_180276d70 (the parametric trim) is never reached there; the boundary
  trim of FUN_1802ed680 runs. Air chains stay refused (gen_area_core): the boundary trim (FUN_1802ed680's main path, pencil.md 2.4 item 3) and the links of open Area Clearance passes
  are NOT DECODED / not ported in this pass.

### 11.119 DAT_1809bf198 (the arc helpers' 2 pi) read at run time (2026-12-12, branch area-3)
- The slot is in .data's uninitialised tail (raw size 0x1d200 < virtual 0x1ff98: RVA 0x9bf198 has no file bytes) and no decompiled function writes it (grep); a static constructor
  sets it. Read under peloader with the new reading aid HMM_PEEK (tools/peloader/hmm_link.c hmm_peek: the 8 bytes at each address after mchmm's DllMain and after the last macro,
  stderr): on the n6 case (area3d_ball_hsm) both reads give 0x401921fb54442d18 = 6.2831853071795862 = 2.0 * M_PI exactly. hm_arc_sweep / hm_arc_param's 2 pi are therefore the DLL's.
  (DAT_1809c0558, the degree factor, is 0 after load and 2 pi / 360 = 0x3f91df46a2529d39 after the run: set lazily, hst3d_grid.c l.4038.)

### 11.120 The rapids down of area3d_ball_hsm = mchmm.dll's on n6 / b6 / b3: the link region, two-point passes, entries on the arcs, the arc far point of the ramp wrap (2026-12-12, branch area-3)
Traces (scratch <scratch>, tools/peloader HMM_TRACE): 1801adee0:O:S (each stay-down try: E at r8 +8, S at stack arg 0 +8, result), 1801acc30 / 1801ac680 /
1802887a0:r (the region tests), 180174910:X / 18027a130:O / 18027d740:O (the ramp walk). Ghidra DecompAt (scratch g4-g6.c): FUN_18027e040, 18027de50, 18027e370, 1800523d0.
- **The region of the profile link** (hk l.19947-19949): FUN_1801acc30's last argument = linker +0x3b8[FUN_1801795d0(+0x280, FUN_180283c20(frag +0x98))] where frag = FUN_1801adee0's
  param_2 = the FROM fragment (FUN_1801aa2a0 l.17389 / FUN_1801ab030 l.18019 pass their "from"; the "to" is the one FUN_1801ac1c0 / FUN_1801af630 get) - the region of the toolpath
  the link leaves. A toolpath = one Voronoi region (11.114), so ours: that region's t = 0 loops (Rg[pass.rg]); before, the level's weave-pocket region T, which on n6 at Z -4.975
  stopped at x 7.977 where the passes (and the DLL's region: MeasureInterior2D(S) = -5.6e-17, S on its boundary) run on the wall x 8.0688. The helix centre's test FUN_1801ac350
  (l.18788-18790) uses the target's region the same way. FUN_1801ac680 (hk l.18843-19066) read: FUN_180273e70 (MeasureRadSegs2D) gives the parts of the link within e (StepMachTolerance,
  <= 0.012) of the region's curves; none: the start point must measure >= -1.19e-6; else each part's ends (unless the link's own start / end) and, for one part, the link's
  midpoint - i.e. the link may dip outside by less than e, as am_in_T. Port: cam3d_finish.c ar_link_region (MCAM_AR_LINKT=1: the old T). n6 links 7 / 27 now stay down as the DLL.
- **Two-point passes**: the Voronoi's degenerate loops (b6: a triangle 0.0013 mm across at (6.5169, 7.5) / (48.4827, 7.5), Z -4.975; ours keeps 2 of its 3 points) are fragments of
  their own: entered with a ramp on the pass FUN_1801af630 picks, cut, left by a level link (b6 trace: calls 7-10 / 35-38). ar_cut_passes skipped c->n < 3; now c->n < 2
  (MCAM_AR_SKIP2=1: the old skip).
- **Entries and the ramp pick's P on the arcs**: FUN_18027a590's nearest point and FUN_180279f90's advance run on the fragment's arcs; on the chords b6's entry from the degenerate
  pass was 0.028 off ((47.7120, 5.7265) vs the DLL's (47.68820, 5.74155) = exactly the arc walk from the arc's nearest point (47.20246, 6.74269), also the DLL's ramp-pick P).
  Port: area_mill.c area_mill_span_near (the radial projection on a span's arc within its sector), area_mill_ramp_pick_ai, cam2d_area.c am_enter_at_arc / am_rotate_at
  (MCAM_AR_CHORDENTRY=1: the chords).
- **FUN_18027d740's FUN_18027e040** (the call 11.117 left unread): per piece, before the piece's end, an arc offers its point farthest from the reference - FUN_18027de50: C + r (C - Q)
  / |C - Q| when its FUN_180052110 parameter is in [0, 1] (snapped to an end within (m(end) - m(start)) / |end - start| x 0.0003 of FUN_1800523d0's measure), else the farther end;
  a line its farther end (FUN_18027e370); kept when strictly farther. n6 link 26's ramp: the wrap point is (49.044857, 5.843905), inside an arc (the trace's centre), not the
  piece end (49.4279, 6.1585) - the stations then alternate (47.4684, 8.7430) / (48.4651, 5.5971) as the DLL's. Port: hm_arc_far / hm_arc_meas (MCAM_AR_FARENDS=1: ends only).
- **Result** (one.sh runs, rd.py: each rapid that descends, matched by XY): n6 12 / 12, b6 14 / 14, b3 9 / 9 rapids down (area3d_path counts), every descent position within
  0.02 mm of the DLL's (heights: 11.68 item 5, open). b6 DLL entries on ours 26469 / 26469 (was 25505), cuts 19242 / 19242 (18942); b3 cuts 50783 / 52160 (50091). Red: each
  MCAM_AR_* switch above gives back the old numbers (LINKT: n6 14; SKIP2: b6 13 and 25519 entries; FARENDS: n6 link 26 0.12 off; CHORDENTRY: b6 0.85 off).
- **2D Area Clearance ramps**: FUN_1801a9740 (first pass) and FUN_1801ab9a0 (re-entry) both place the profile ramp with FUN_180174910 (11.48), so gen_area_hmm now calls
  am_ramp_frag_x on its passes (am_ramp2d; MCAM_AM_RAMPX=1: am_ramp_x). Its passes carry no arcs (area_mill_passes_loops), so every span is a line piece: on loops larger than
  ScanForward the walk is am_ramp_x's; on smaller ones the decoded wrap replaces am_ramp_x's seam station. Not DLL-compared in 2D (no 2D ramp oracle; the moves of op_compare are
  the check that nothing else moved).
- **Not done**: the open-fragment bounce of FUN_180174910 (bVar21; no open pass reaches the ramp: Area Clearance passes are closed, air chains refused); air chains (plan 0x1416's
  boundary trim FUN_1802ed680 with 0x1b3f true, the links of open passes) - NOT DECODED, still refused in gen_area_core.
