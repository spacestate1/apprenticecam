# 2D High Speed (op 134, CHST2DProcess) - containment / air / entry chains and open machining chains

Decode-only note (2026-12-09). Sources: `decomp/mcmill_hst2d.c` (CHST2DProcess + helpers, mcmill.dll), `decomp/mcmill_all.c`,
`decomp/mcmill_hst2d_dyn.c`, `decomp/mcce_all.c` (mcce.dll), raw dumps in `decomp/hst2d_regions/` (gitignored:
`packagechains.asm` = disassembly 1802afdc0-1802b1a00, `restair.asm` = 1802caa70-1802cb260 + 18029f320-18029f830,
`mccore_nearest.c` = mccore GetNearestPockBndPt, `mcce_disp640.txt` / `mcce_disp648.txt` = Ghidra displacement searches).
Message numbers are mcmillres string ids (`exports/mcmillres_strings.tsv`), mapped by `CHST2DProcess::ReportErrorWarning`
(l.8996-9100). "NOT DECODED" marks anything not read from code or data. Videos are not cited.

Chain roles (TP_CHN +0xe0, `viewer/cam2d.h` l.16-17): 0 machining, 4 avoidance, 5 entry, 6 air, 7 containment.

## 0. CHST2DProcess state used below

Set in `SetOperationID` (l.9101-9208) / `SetParams` (l.9211-9358); "rec X" = op record offset X.

| field | meaning | source |
|---|---|---|
| this[0] | preview mode (TPToolPathBase+0x20) | formats/dynamic.md; copy site NOT DECODED |
| this[1] | "From outside" = rec 0x1567; set to 1 by PrepareChains if any air bound is open | SetParams; l.6183-6191 |
| *(u16)(this+2) | open-chain extension (preview); otherwise rec 0x17c9 read directly (0 None, 1 Tangent, 2 Shortest) | l.6380-6390, CloseOpenMachPockBounds l.1990-2000 |
| +4 / +6 | error / warning slot (single slot each, last write wins) | LogError l.3683, LogWarning l.3696 |
| +0x10/+0x18/+0x20/+0x28/+0x30 | CHAIN lists roles 0/4/5/6/7 | PrepareChains l.6152-6156 |
| +0x38 | entry hint point (default -10000,-10000) | ctor l.159; FUN_1802b8d50 l.18218 |
| +0x48 | tolerance rec 0x1288 (default 0.025 mm / 0.001 in) | SetParams |
| +0x54 | style rec 0x1228 (0 Dynamic Mill, 1 Area Clearance, 2.. ) | SetParams |
| +0x55 | rec 0x1567 for style < 2 | SetParams |
| +0x57 | custom entry = style 0 && rec 0x16bb == 5 | l.9197 |
| +0x58 | rest mode = style < 2 && rec 0x17b8 | SetParams |
| +0x60 | tool diameter D (rec 0x350) | SetParams |
| +0x150 | wall stock (rec 0x2e0) | SetParams |
| +0x16a | rec 0x17b8; set to 1 when PackageChains switches to rest mode internally | l.5100-5149 |
| +0x16c / +0x16d / +0x16e / +0x16f / +0x170 | wall-stock sign flip (ComputeOffsetsAtDepth l.2269) / stock<0 piece offset / open chain closed / containment processed / "not from outside" closing | see §1 |
| +0x328 | machining pock_bounds | PrepareChains |
| +0x330 / +0x338 / +0x350 / +0x358 | avoidance / entry / air / containment pock_bounds | PrepareChains l.6165-6209 |
| +0x388 | Area air offset flag (restmat +0x49) | PackageChains l.5100-5149 |
| +0x38a | machining region came from the stock boundary | l.6200-6204, l.2090-2213 |

`ConvertChainsToPockBounds` (l.2276-2470): p3 = drop a bound whose size is <= tolerance (+0x48), p4 = drop single-line
chains, p5 = split a full-circle arc into two halves; every chain is prepended (the list ends up in reverse chain order).

## 1. Per role: what PrepareChains / PackageChains do

### 1.1 PrepareChains @1802b3730 (l.6120-6246) - order of operations

1. `chains_from_db_op` for roles 0, 4, 5, 6, 7 into +0x10..+0x30 (l.6152-6156).
2. Entry chains present: `FUN_1802b8d50` (l.18218, "read start hint point from chains"): the first entry chain whose single
   curve is a point entity (type 1) gives this+0x38 = point mapped world -> active-view 2D.
3. style < 2: `PrepareChainsReview` (§1.2) - may stop with an error.
4. Conversion (l.6165-6209); roles 4/5/6/7 only for style < 2:
   - role 4 avoidance: `ConvertChainsToPockBounds(T,T,F)` -> +0x330
   - role 5 entry: `(F,F,T)` -> +0x338
   - role 6 air: `(T,F,F)` -> +0x350; any air bound open (`IsPockBoundOpen`) -> this[1] = 1 (l.6183-6191)
   - role 7 containment: `(T,T,F)` -> +0x358
   - role 0 machining: `(T,F,F)` -> +0x328. No role-0 chain and style < 2: `FUN_1802c4530` (=GetMachBoundaryFromMachStockDef,
     §2.4) puts the stock boundary into +0x328 and this[0x38a] = 1 (l.6200-6204).
5. `CheckPockBoundsForSelfOverlap` on +0x328 and +0x330 -> error 1 (368 "A chain overlaps itself.") (l.1482; `IsBndSelfCoin`
   mcce l.10247 -> BoundSelfOverlaps l.264, tol 1e-5, 20.0).
6. style < 2: `PrepareOpenMachPockBounds` (§1.5), `OpenClosedMachPockBounds` (§1.6), `CloseOpenMachPockBounds` (§1.7)
   (l.6222-6227). style 3: `PreparePockBoundsPeel`.
7. style 1 && rec 0x15ce (trochoidal) && (air chains || rec 0x17b8) -> warning 9 (387 "Trochoidal milling is not supported
   with rest milling or air chains.", shown once per session via FUN_180072bf0) (l.6234-6237).

### 1.2 PrepareChainsReview @1802b3ac0 (l.6249-6334)

| condition | result |
|---|---|
| a point entry chain and (style != 0 or rec 0x16bb (op[0x1653]) != 0 or rec 0x16be (op[0x1656]) == 0) | W2 (370 "Point chains will be ignored ...") l.6313 |
| not custom entry (+0x57 == 0) and a non-point entry chain | W3 (371 "Open/closed entry chains will be ignored ...") l.6317 |
| custom entry and no non-point entry chain | E4 (316 "Custom entry is chosen but no open/closed (Entry) chains ...") -> stop, l.6321 |
| an open avoidance chain | W4 (369); stop unless style in 2..4 (l.6324) |
| an open air chain | W5 (381) only for styles 2..4 (l.6328) |
| an open containment chain | W6 (382); stop unless style in 2..4 (l.6330) |

So for Dynamic Mill / Area Clearance an open avoidance or containment chain is a hard stop; an open air chain is accepted.

### 1.3 Role 7 containment - PackageChains @1802afdc0 (l.4631-5397)

- Path A (style < 2 && From outside && containment present, l.4742-4835): this[0x16f] = 1; containment bounds unioned
  (`MCCECalcPockUnion` when > 1) into a list; every machining bound is intersected with every outer containment bound
  (`MCCECalcPockIntersect(0, [c, m])`), pieces get z = m.z.
- Path B (any other case with containment, l.4836-4993): this[0x16f] = 1; if wall stock != 0 (forced 0 in preview) every
  machining bound is first offset `MCCECalcOffset(1, -stock, 0)` (islands -> +0x330); then the same intersections; the
  containment list is freed.
- Region loop: `FUN_1802a7cf0` (picks the not-done region with the highest z, `+0x18` compared with 1e-12) (mcmill_hst2d.c
  after l.2554 dump). Path A: region := the first outer containment c with `IsPockBoundNested(piece, c)` (l.3268: union is
  a single piece), c.z := piece z, the piece is kept (l.5038-5065).
- Air list (+0x350) is taken; z of each air bound := first depth when !+0x56 (l.5085-5095).
- Internal switch to rest mode (l.5100-5149): when this[0x58] == 0 and (air bounds or a containment piece) and style < 2 and
  !+0x16a: 0x58 = 1; piece offset by -stock if +0x16d; style := 0 unless Area Clearance (then +0x388 = 1); +0x16a = 1;
  `FUN_1802ba2c0` builds the rest-material descriptor; `FUN_18029f320(restmat, region, avoidance, AIR, piece, depthcuts,
  &noMat)` (arguments from the disassembly 0x1802b0a39-0x1802b0a72). noMat -> region skipped and local_2d57 = 1
  (0x1802b0a7b-0x1802b0a84; same on the 0x17b8 rest path 0x1802b0882-0x1802b088b). At the end: E10 (391 "All machining
  regions have no remaining material.") if no region succeeded, else W0xb (383) (l.5388-5394).
- Otherwise (user rest milling rec 0x17b8): `FUN_1802b77a0` (already ported, source 0).
- Non-preview: `PackageMachiningRegion(region, avoid, entry +0x338, +0x340, +0x348, restmat, depthcuts)`.
- `PackageMachiningRegion` @1802b1a00 (l.5400-5478): base+0x5a = this[0x16f] when !+0x16e; else if (!+0x16c || +0x170)
  base+0x5b = 1; `FUN_1802ba270` / `FUN_1802ba330` copy the hint this+0x38 into base+0x78 / +0x80.
- `PackageSomething` @1802b1e60 (l.5480-6117): region offset = stock + vtable+0x38 value; base+0x5a -> 0, base+0x5b ->
  offset sign negated (l.5710-5717). (The wall offset itself is `FUN_1801ac7e0`, already ported as `mcce_wall_region`,
  viewer/mcce_dyn.c l.8593.)

### 1.4 Role 6 air - the rest-material path

Air chains never become a separate kernel input; they are subtracted from a "remaining material" region:

- `FUN_18029f320` (l.15244-15437): same level / depth logic as the ported `FUN_1802b77a0` (l.14854-15137: identical callee set
  FUN_1801b1440, FUN_1802a6280, FUN_1802a82c0, FUN_1802aa210, FUN_1802ae390, FUN_1802ba9d0, FUN_1802ca590) except it
  calls `FUN_1802caa70` where FUN_1802b77a0 calls `FUN_1802cb260`.
- `FUN_1802caa70` (mcmill_all.c l.486628-486926, asm `restair.asm`):
  1. material = the containment piece when given (copy / union); otherwise
     `MCCECalcFinToolBurial(0x11, 0.55 * min(w, h), -1.0, region, &out, 1e-4)` (asm 1802cabfe-1802cac4d: ECX = 0x11, XMM1 =
     min(w,h) * [0x180329c58], XMM2 = [0x18030dbb0], 6th = [0x180329c10]; values 0.55 / -1.0 / 1e-4 from the constants).
  2. for each air bound with z <= depth + nc_tol: material := `FUN_1802cc5f0(material, air)` = tail jump to
     `MCCECalcPockAMinusB` (l.487674); flags argument = 0 (asm 1802cacd9 `MOV [RSP+0x20], EAX` with EAX = 0, 1802cacc2); the air
     bound is unlinked (+0x58/+0x60 cleared and restored, 1802cacc9-1802cacf6) so it is subtracted one at a time.
  3. restmat+0x49 (= this[0x388], Area Clearance): `MCCECalcOffset(1, D/2, material, 0x3f, 0.5729577951308232)`.
  4. written as polylines (arcs chorded with param_6) to `tmptc2D.tmp`; empty -> *param_10 = 1 (no material).
- `FUN_1802ba2c0` (restmat descriptor, from disassembly): +0x48 = this[0x158], +0x49 = this[0x388], +0x50 = this+0x150
  (stock), +8 = tol, +0x10 = this+0x378, +0x18 = this+0x380, +0x20 = D.
- `MCCECalcFinToolBurial` (mcce l.1398): CopyPockBndsToShAr; flag 1 -> FUN_18012c740 gap close 1e-10; flag 0x10 ->
  FUN_18012d040 (NOT DECODED here); 0x40 reorders; -> `FUN_18010d7a0((char)flags, ...)` (l.145430): flags 0x11 is >= 0 so
  the else branch: `FUN_18010db00(r, p3, region, EMPTY, out, p6)` (l.145497-145498; local_108 empty, l.145470-145474).
- `FUN_18010db00` (l.145550-145733): O = MCCECalcOffset(1, r, MCCECalcOffset(1, -r, region)) (an opening by r);
  A = region - O (FUN_180153b30, 1e-5); (B empty here so no second subtraction); p3 = -1.0 <= -0.999: if
  MCCECalcOffset(1, -p6, A) is non-empty, out = A, else out empty. With r = 0.55 * min(w, h), -r empties the region, so
  O is empty and the material is the whole region (follows from the code; not checked on an oracle).
- Port: viewer/cam2d_dyn.c `gen_dynamic_mcce` (l.861-1062) already runs the level logic of FUN_1802b77a0 with S2 = rest
  material; S3 is passed NULL. The new pieces are FUN_1802caa70's material and the AMinusB loop.

### 1.5 PrepareOpenMachPockBounds @1802b3c80 (l.6337-6472)

Only when this[1] (From outside). If an open machining bound exists: ext = rec 0x17c9 (or this+2 in preview); if ext != 0 and
FUN_1802c4530 returns a stock boundary -> return true (nothing more here). Otherwise for each open machining bound: look for an
open air bound whose two ends match the machining bound's ends within tol (either direction); if none, create a 1-line air
bound from the machining start to its end (`RecordBoundaries_Add_PockBnd` 'L' (0x4c), z = machining z) and prepend it to
+0x350 (l.6405-6431).

### 1.6 OpenClosedMachPockBounds @1802af0a0 (l.4058-4100) / OpenClosedMachPockBound @1802aec70 (l.3772-4055)

Each open air bound vs each closed machining bound: the air entities are matched (`EntMatch` @1802a50b0 l.2473-2551: same
type, 'L' ends / 'A' centre, radius, start, sweep within 1e-12, either direction - the reversed flag is set) to consecutive
entities of the closed bound; matched entities are removed and the remainder rotated so the bound becomes open. An open air
bound that matches no closed bound -> error 7 (212 "Unable to match open air chain to machining region.") (l.4093).

### 1.7 CloseOpenMachPockBounds @18029e9c0 (l.1942-2239)

- d = |stock| + 4 D + rec 0x1650 (minimum toolpath radius distance) + tol.
- open air && open machining -> `CloseOpenMachPockBoundWithAir(d, fromOutside)` (§1.8).
- remaining open machining bounds: ext (0x17c9) != 0 -> FUN_1802c4530 stock boundary. Per bound:
  - no stock: `CloseOpenMachPockBoundWithLine`; not closable -> error 9 (386 "Open machining chain cannot be closed
    automatically", l.1766). `OpenBoundaryCanBeClosedWithStraitLine` (l.3739): true for > 1 entity, or a single arc that is
    not collinear (single line -> false).
  - stock and open air -> warning 10 (385 "Cannot use open air chains and extend to stock ...", l.2060) and stop.
  - else `CloseOpenMachPockBoundWithStockShape(d, bound, stock, ext == 1 /*Tangent*/)` (§1.9).
- With stock (l.2090-2213): containment +0x358 (if present and !+0x16e) is unioned (MCCECalcPockUnion when > 1); each closed
  bound is intersected with the containment (`MCCECalcPockIntersect(0, [closed, containment...])`): outer pieces -> new
  containment list, islands -> avoidance +0x330; no containment: containment := the closed bounds. The stock boundary is
  appended to +0x328; this[0x38a] = 1; +0x16d = 1 when stock < 1e-12 (l.2204: `<= 1e-12 && != 1e-12`, so a wall stock of 0
  sets it too); +0x16e = 1; if !From outside: +0x16c = 1, +0x170 = 1. Details (P6, 2026-12-09): the open bounds are taken in list
  order (reverse chain order) and each closed result is prepended to local_res10's list (so it ends in chain order); after each
  one the stock list's HEAD gets that bound's z (l.2084-2086: the last one processed = the first open chain in chain order);
  the containment union is only built when there is more than one bound (l.2097-2101); the intersection's pieces are
  prepended (outer -> new containment local_res20, island -> ppVar14, then put in front of +0x330); with no containment the
  closed list itself becomes +0x358 (l.2187-2190); the stock list is appended to +0x328 after whatever is there (the closed
  machining bounds). The return value is the last Close* call's (true here).
- What the flags change downstream (P6):
  - PackageChains l.4733-4737: path A (`local_2d08`) = style < 2 && From outside, cleared when this+0x16a (rest) and +0x16e
    are both set (rest with an extension is refused in the port).
  - PackageMachiningRegion l.5450-5455: +0x16e clear -> base+0x5a = this+0x16f (the port's `contained` -> wall offset 0);
    +0x16e set -> base+0x5a keeps the constructor's 0 (FUN_180297270: u32 +0x58 = 0x100, FUN_1802ba930 then clears +0x59)
    and base+0x5b = 1 when !+0x16c || +0x170 (always, after the stock tail).
  - PackageSomething l.5703-5718: the region's wall offset = ComputeOffsetsAtDepth's first value (the wall stock +0x150,
    `* -1.0` when +0x16c, l.2269) + the vtable +0x38 value (0 on these paths: a containment piece or Stay inside), then
    `* -1.0` when base+0x5b (0 when base+0x5a). So Stay inside: -(-s + 0) = s; From outside: -(s + 0) = -s; FUN_1801ac7e0
    (mcce_wall_region) then grows / dummy-boxes the region by that. The islands use the second value (param_8 = the stock,
    unsigned): unchanged.
  - PackageChains l.5100-5113 (asm 0x1802b0939-0x1802b0984): with +0x16d and a path A piece, the piece is offset by
    MCCECalcOffset(1, -stock, piece, &out, 0, 0.0, 1e-6, 1e-6); a non-empty result (each bound given the piece's z) replaces
    it, an empty one leaves it; FUN_18029f320 gets it as its 5th argument (asm 0x1802b0a5f: [RSP + 0x20] = RDI).
  - this+0x38a: only UpdateStockDefBndyAssoc (l.9549, the op's stored association flag; no effect on the toolpath) and
    PrepareChains l.6203.
- Without stock: the closed bounds are appended to +0x328 (l.2216-2233).

### 1.8 Open air joined to an open machining chain

- `CloseOpenMachPockBoundWithAir` @18029df60 (l.1487-1649): for each open air bound, an open machining bound whose ends match
  (same or reversed); both are unlinked; no containment -> `JoinOpenAirOpenMachA`, else `JoinOpenAirOpenMachB`; no match ->
  error 7 (l.1644).
- `JoinPockBounds` (l.3466-3676): loop = air entities then machining entities (machining reversed unless matched reversed).
- `JoinOpenAirOpenMachA` (l.3340-3414): `BuildAirEntryPockBound` -> keep the last piece, union with the joined loop (must be a
  single piece) -> prepended to containment +0x358; the loop -> +0x328; +0x16c = 1 (and +0x170 = 1 if !From outside);
  +0x16d if stock < 0; +0x16e = 1.
- `JoinOpenAirOpenMachB` (l.3417-3463): `BuildHalfCaterpillar(machining)` -> prepended to avoidance +0x330; loop -> +0x328.
- `BuildAirEntryPockBound` @18029a4e0 (l.280-597): A = BuildHalfCaterpillar(air) (`MCCECalcEncasedOffset` ±d; sign from
  joined[3] and the flag, l.600-625) ∪ `OffsetOpenPockBound(0.005 d, air)` (`TraceOpenPockBound` l.9379-9523 there-and-back
  + `MCCECalcOffset(1, |r|, 0x301)` l.3705-3736) via MCCECalcPockUnion (single piece required); B =
  BuildHalfCaterpillar(d, machining); two full circles (±2π) of radius D/2 + nc_tol at the machining chain's start and end,
  shifted sideways by that radius (`arc_to_pock_bound`); out = ((A − B) ∪ circles) − B (AMinusB flags 0x101, Union 0).

### 1.9 Extension to stock (rec 0x17c9 Tangent / Shortest distance)

`CloseOpenMachPockBoundWithStockShape` (l.1771-1939) + `GetExtensionPoints` @1802a7410 (l.2574-2792) + `GetNearestPtStockDirs`
(l.2795-2848):
- a square centred on the stock bbox centre, side = max(w, h) + 2 d, enlarged to contain the open bound's bbox;
- rays of length √2·side + tol from the end point along the end direction and from the start point backwards along the start
  direction. Tangent: end / start tangents (`GetPockBoundStartEnd` l.2863-3026). Shortest: the direction to the nearest point
  of the stock boundary (`GetNearestPockBndPt`, mccore @1805e0c20, `decomp/hst2d_regions/mccore_nearest.c`: per entity the
  nearest point - lines `GetNearestLineSegPt`, arcs FUN_1805e0a00 (angle clamped to the sweep, else the nearer end), points
  themselves - smallest squared distance, first wins on ties);
- rays crossing inside the box -> one point; otherwise each ray hits a box edge, the corners (x+,y-), (x+,y+), (x-,y+), (x-,y-)
  are walked from the end-ray edge to the start-ray edge (max 6 points, else failure). Closed bound = chain + lines end ->
  P1..Pn -> start. The meaning of the `l_ints` result parameters is taken from its use here (sys.dll body not read; the port's
  remark in viewer/cam2d_remach.c l.1499 says the same).
- The stock boundary `FUN_1802c4530` (l.12126-12502, asserts in CHST2DUtls.cpp): machine group stock (op_group +0x19e8 must be 0
  or 5; `stock_ok`); +0x1264 shape 0 rectangular: 8 corners mapped to the view -> `run_mctutl_silbndy` (mctutl.dll) ->
  FUN_1802c54b0; 1 cylinder: axis parallel to the view -> FUN_1802c3e20 circle, else silbndy; 2/3 solid / file: bbox
  (FUN_1802c4e30) -> rectangle (FUN_1802c4210). The silbndy output now comes from the ported Silhouette kernel (below).

Details read for the port (P6, 2026-12-09; decomp/mcmill_hst2d.c, decomp/mcmill_all.c):
- `GetPockBoundStartEnd` @1802a8e00: start = get_gt_endpoints(first entity)[0], end = [1] of the last; the direction at each
  end: a line (x2 - x1, y2 - y1); an arc: the radius vector at that end ((cos a r + cx) - cx, ...; a = sweep x 0.0 + sa at the
  start, sa + sweep at the end) times |sweep|, turned +90 degrees for sweep > 0 and -90 for sweep < 0 (0 sweep / other types:
  0); normalised (length 0 -> 0).
- `GetExtensionPoints` @1802a7410: w, h, centre of the stock HEAD's bbox (+0x20..+0x38); side = max(w, h) + 2 d, then for each
  of the open bound's bbox xmin / ymin / xmax / ymax outside the square `side += 2 (cx - xmin)` (resp. ...) as decompiled
  (the square is not re-centred); L = sqrt(2) side + tol_exref. Shortest (param_8 false): `GetNearestPtStockDirs` (end
  direction = unit(nearest - end), start direction = unit(start - nearest), the nearest point on the stock HEAD). End ray
  end -> end + L ed, start ray start -> start - L sd; `l_ints` of the two rays with t1 > 0, t2 > 0 and the point strictly
  inside the square -> one point. Else each ray against the edges right (x+, y-) -> (x+, y+), top -> (x-, y+), left ->
  (x-, y-), bottom -> (x+, y-) in that order (first with flag, t_ray > 0, 0 <= t_edge <= 1; none -> false); points: the end
  ray's hit, then while not (same edge and t_end <= t_start) the end of the current edge (t_end := 0, next edge, wraps),
  failing at 6 points or more than 4 corners; then the start ray's hit. `l_ints` = mccore 0x1804b3480 (decomp/pocket_b6/
  zigzag_decomp_zz_core2.c, ported as cam2d_pock_zz.c zz_l_ints; its flag = the 6th argument).
- `CloseOpenMachPockBoundWithStockShape` @18029e5b0 (l.1771-1939): a new bound of n + points + 1 entities: the chain's, then
  lines end -> P0 -> ... -> P(k-1) -> start, z = the chain's; build_pock_bound_info + pock_bound_bbox. GetExtensionPoints false
  -> false (CloseOpenMachPockBounds returns false with no LogError; what the user then sees: NOT DECODED).
- `FUN_1802c6680` (mcmill_all.c l.484286): CheckGroupView(+0x8a8), view_to_world(origin +0x1248, view +0x8aa), P3D
  WorldToViewSub with the plane origin +0x8f8 (which argument is changed: NOT DECODED - the port runs only with origin 0),
  then by +0x1690: 0 z - Z/2; 1 x + X/2, y - Y/2, z - Z/2; 2 x - X/2, y - Y/2, z - Z/2; 3 x - X/2, y + Y/2, z - Z/2; 4 x + X/2,
  y + Y/2, z - Z/2; 5 x + X/2, y - Y/2, z + Z/2; 6 x - X/2, y - Y/2, z + Z/2; 7 x - X/2, y + Y/2, z + Z/2; 8 x + X/2, y + Y/2,
  z + Z/2 = the box centre (matches job_setup_stock_corners, core_ui/cui_stock.c corner_off, case 8 = its default).
- `FUN_1802c69a0` (l.484363): corners about that centre: top (x-, y-), (x-, y+), (x+, y+), (x+, y-), then the same four at the
  bottom; each view_to_world(+0x8aa) + the plane origin +0x8f8. FUN_1802c4530 maps them world_to_view(the active view) and
  takes lo / hi over the 8 (box for SetBoundingBox).
- `FUN_1802c3390` (l.482121): "binary surface" (14 bytes), 8 nodes, 12 triangles: (2,1,4) (2,3,4) (8,5,6) (8,7,6) (1,5,8)
  (1,4,8) (4,8,7) (4,3,7) (2,3,7) (2,6,7) (1,5,6) (1,2,6), each followed by the byte 8; nodes as given (shared).
- `run_mctutl_silbndy(tmpi, tmpo, op +0x1288, lo, hi)` (mccore 180597ec0, decomp/hst2d_regions/silbndy.c) = TPSilhouette with
  SetBoundingBox / SetSilhouetteTolerance -> Compute (formats/interfacial.md 3, 6.1, 11): ported as viewer/ifk
  (ifk_mc_transform + ifk_silhouette_run + the reverse transform, in memory).
- `FUN_1802c54b0` (l.483532, "IffBinTreeCurvToPockBnds"): seek 0x12, int32 nodes, int32 edges (both > 0, else NULL), nodes
  from 0x1a; per curve 12 bytes (count + two tree ids), RecordBoundaries_Add_PockBnd(count), per segment two 1-based node
  numbers -> a line 'L' from the first node's (x, y) to the second's; every bound z = param_2 = the box's hi z (local_3b0);
  the bounds in file order.

### 1.10 Role 5 entry

- Conversion `(F,F,T)` (full circles split), list +0x338 (l.6165-6209); PackageSomething copies it reversed to local_4b0 =
  the kernel's S3 (vtable+8, l.5802).
- Point entry chain: only the hint this+0x38 (FUN_1802b8d50) -> base+0x78/+0x80 (PackageMachiningRegion) -> the Area worker
  FUN_18029d3e0 (mcmill_all.c l.456092) passes base+0x78 to the kernel. The Dynamic driver FUN_18029cb90
  (mcmill_hst2d_dyn.c l.3-262) does not read base+0x78; no entry chains (param_2 == 0) clears flag 0x8000; param_5 == 0 sets
  0x40 and clears 0x10.

### 1.11 Open air with From outside off: what the forced this[1] changes (P5b, 2026-12-09)

PrepareChains l.6183-6191: this[1] clear (record 0x1567 = 0) and any bound of the air list +0x350 open (`IsPockBoundOpen`, after
ConvertChainsToPockBounds(T, F, F): an open air chain dropped by p3 does not count) -> this[1] = 1. Record 0x1567 and the field read
from it in SetParams are not changed. So the code splits by what it reads:

- reads this[1] (now 1, as From outside): PrepareOpenMachPockBounds (l.6373: the whole routine, §1.5); PackageChains path A
  (l.4724-4737, `local_2d08` = style < 2 && this[1]: the JoinA piece in +0x358 is a path A containment, §1.3); the rest switch
  l.5116-5123 (+0x55 := 0, then := this[1] only when there is no piece - with open air joined there is always a path A piece, so
  +0x55 ends 0 as with From outside); CloseOpenMachPockBounds' stock tail l.2208 (not reached with open air: an open bound left with
  the stock found and open air stops with W10 first, l.2058-2061; with no stock the tail l.2090 is skipped); FUN_1802ba270 /
  FUN_1802ba330 param_8 -> base+0x88 (PackageMachiningRegion l.5434 / l.5442); PackageSomething l.5599 and l.5982; the preview
  (l.5177, l.5199).
- reads record 0x1567 or +0x55 (still Stay inside): CloseOpenMachPockBounds l.1996-2001 passes `*(param_1 + 0x1567)` to
  CloseOpenMachPockBoundWithAir when this[0] (preview) is clear, so JoinA's caller sets +0x170 = 1 (l.1607-1610) and
  PackageMachiningRegion sets base+0x5b (l.5452-5455: +0x16e set, +0x170 set): the wall offset is the stock negated twice
  (ComputeOffsetsAtDepth l.2269 with +0x16c, then base+0x5b, PackageSomething l.5710-5717) = +s, against -s From outside;
  SetParams l.9272 / l.9333 (+0x55 = 0, +0x378 = 0); CHST2DDynamic vtable +0x38 FUN_1802a70d0 (base+0x71 = +0x55 = 0: no addition);
  LoadDynPockParm's kernel flag 0x40 and FUN_1801ac7e0's "from outside" (both read the op record: 0).
- BuildHalfCaterpillar's flag is `!param_4` (the reversed match: JoinOpenAirOpenMachA l.3366 via BuildAirEntryPockBound, B l.3439), not the From outside flag.

The three pieces named as not ported in P5:
- path A l.4724: as above, the same path A as From outside (§1.3, P4 port).
- base+0x88 (FUN_1802ba270 @1802ba270, hst2d l.15619-15636: `*(u8 *)(base + 0x88) = param_8` = this[1]): its only reader for a
  CHST2D object is the CHST2DStandard (Area Mill) worker FUN_18029d3e0 (mcmill_all.c l.456030: `+0x60 == 1 && +0x88`). Ghidra
  FindDispIns on "+ 0x88]" over mcmill.dll (2026-12-09): the byte reads off a register are FUN_180129b80, FUN_18012c550,
  FUN_18012ff40, FUN_1801fcc30 (not CHST2D), FUN_180297e20 (a stream object) and FUN_18029d3e0. The CHST2DDynamic vtable
  (1803775c8, decomp/hst2d_regions/vt_hst2d.txt: FUN_18029cb90, FUN_1802b9e90, FUN_1802b9c80, FUN_1802b9da0, FUN_1802b9ae0,
  FUN_1802b9bb0, FUN_1802a70d0) and the other users of the base (FUN_1802a9680, FUN_1802ba930, FUN_18029dc70, PackageSomething:
  base+0x5a / 0x5b and the vtable) do not read it. So for Dynamic Mill base+0x88 has no effect; Area Mill with air chains stays
  refused (FUN_1802caa70 with this+0x388).
- PackageSomething l.5597-5601: `local_4d5 = this[0x5b]`, cleared when !this[0x389] && ((style < 2 && this[1]) || (+0x16a && +0x55));
  `local_4d5` is read only by the island-depth loop l.5837 (`this[0x56] && local_4d5 && ...`), and l.5982 (FUN_1801b33b0 when
  !this[1] || (+0x16a && !+0x55)) lies inside that loop. this[0x56] = island depths (SetParams l.9303), refused by the port. No
  effect otherwise.

So with From outside off and open air, Mastercam runs the From outside chain preparation and path A, with the Stay inside wall-offset
sign (+0x170) and kernel / FUN_1801ac7e0 flags. Port: cam2d_dyn.c hst_open_air (HstExt.this1) and gen_dynamic_mcce (path A =
facing || this1).

## 2. mcce / mccore routines called and their port status

| routine | used by | port | size | decode |
|---|---|---|---|---|
| MCCECalcPockUnion (mcce l.5674): CopyPockBndsToShAr, [0x40 FUN_1801126b0], [0x400 FUN_1800da1c0], SoPockUnionAr(1e-6), [0x40 FUN_1801125a0], CopyShArToPockBnds; returns 0 | containment union, BuildAirEntryPockBound, JoinA | core SoPockUnionAr ported DLL-exact (viewer/mcce_sobool.inc, `mcce_region_bool` mcce_ctour.h l.42, `sl_bool_dll` mcce_dyn.c ~l.1095); wrapper + reorder not ported | wrapper ~40 lines | decoded (0x400 path: FUN_1800da1c0 partly ported in mcce_offset.inc) |
| MCCECalcPockAMinusB (l.6131) = FUN_180153b30(1e-6) + 0x40 reorders | air subtraction (flags 0), BuildAirEntryPockBound (0x101) | FUN_180153b30 ported DLL-exact (mcce_sobool.inc) | wrapper small | decoded |
| MCCECalcPockIntersect(flags, list, out) (l.11558) = FUN_18015be30(1e-6) (nest-group iterator over FUN_18015b2e0, mcce_engines.md §6.5.6, ~190 lines) | containment ∩ machining (PackageChains A/B, l.2090-2213) | FUN_18015b2e0 ported; FUN_18015be30 not | ~190 | decoded in mcce_engines.md §6.5.6 |
| MCCECalcPockIntersect(flags, A, B, out) (l.9396) = FUN_18015b530 (l.187083-187429: each group of A × each group of B -> FUN_18015be30 on the concatenation, l.187396) | (not on the CHST2D paths above - listed because it is the other overload) | no | ~346 | decoded (structure) |
| FUN_1801126b0 / FUN_1801125a0 (l.147923-148040) | 0x40 bit of every wrapper | no | ~50 each | decoded: islands-first <-> outer-first group order (+0x54 bit 0) |
| MCCECalcOffset | Path B stock offset, Area air offset (0x3f), OffsetOpenPockBound (0x301), FinToolBurial core | DLL-exact for one pass, flags without 1/2/4/8/0x10/0x20 clean-up bits (viewer/mcce_offset.inc l.1-13, l.197-262) | - | 0x3f and 0x301 need clean-up bits 1/2/4/8/0x10/0x20 -> refused today |
| MCCECalcEncasedOffset (l.3335) -> FUN_1800d0da0 (l.112667-112854, one-sided band, mcce_engines.md §6.5.3), FUN_1800d9960, FUN_1800d9830 | BuildHalfCaterpillar (open air join, JoinB avoidance) | no | ~190 + helpers | partly: FUN_180113300 bit 4, FUN_18013d200, FUN_1800d1ca0 NOT DECODED |
| MCCECalcFinToolBurial (l.1398) -> FUN_18010d7a0 (l.145430) -> FUN_18010db00 (l.145550-145733) | air without containment piece (FUN_1802caa70) | no | 183 (+149 FUN_18010d2a0 for negative flags, not used here) | flags 0x11 path decoded (§1.4) except FUN_18012d040 (bit 0x10) NOT DECODED |
| TranslateInput (mcce l.1538) = FUN_180090290 with 0x2000000 (returns M and AIR) | preview only (l.5165-5229) | engine prep ported (prep_inside / prep_facing) ; wrapper not | - | preview only, not needed for NC |
| IsBndSelfCoin (l.10247) / BoundSelfOverlaps (l.264) | error 1 | NOT checked in this decode | - | - |
| mccore IsPockBoundNested / IsContourNested | Path A region pick | IsContourNested = `rm_contour_nested` (viewer/cam2d_remach.c l.1482) | small | decoded |
| mccore GetNearestPockBndPt @1805e0c20 | Shortest extension | ported (cam2d_dyn.c hst_nearest_pt, P6) | ~60 | decoded (§1.9) |
| mctutl run_mctutl_silbndy | stock boundary (rectangular / tilted cylinder) | rectangular: the viewer/ifk Silhouette port in memory (cam2d_dyn.c hst_stock_boundary, P6) | external DLL | formats/interfacial.md 3 / 6.1 / 11 |
| CHST2D helpers (§1.5-1.9: PrepareOpen/OpenClosed/CloseOpen*, Join*, BuildAirEntryPockBound, GetExtensionPoints, EntMatch) | open chains | no | ~1500 lines in total | decoded (this note) |
| FUN_18029f320 / FUN_1802caa70 | air / containment material | FUN_1802b77a0 twin ported | 190 + 300 | decoded (§1.4) |

## 3. Entry chains (rec 0x16bb = 5 Custom; rec 0x16be Center helix on point; kernel flag 0x100000)

- Custom entry with open / closed entry chains: the list reaches the kernel as S3 (§1.10). The mcce side: `FUN_1800752c0`
  picks the S3 chain, `FUN_180074560` (mcce l.65827, 133 lines, mcce_engines.md §6.7.6) builds the custom entry; its callees
  `FUN_180132200` and `FUN_1801270c0` were decoded later (hst2d_entry_decode.md §1). Port (2026-12-09, hst-p578): mcce_dyn.c
  custom_entry for closed entry chains; open chains / a slot width refused NOT DECODED (hst2d_entry_decode.md §6).
- Point entry (Center helix on point): Mastercam only stores the point as the hint this+0x38 -> base+0x78 (§1.10). The kernel
  flag 0x100000 (from OPB(0x1656), mcce_dyn.c l.1287) makes the kernel use the list C+0x648..0x660 (`FUN_180077e70`, mcce
  l.67772). Ghidra displacement search in mcce.dll for 0x640/0x648/0x650/0x658/0x660 (`decomp/hst2d_regions/mcce_disp6*.txt`)
  finds only the constructor FUN_180015970 and the reader FUN_180077e70 (FUN_180016cb0 / FUN_18001aa70 touch 0x660 of other
  structures). Superseded: the writer is FUN_180012000 from S1's point bounds (hst2d_entry_decode.md §2.1); ported 2026-12-09
  (hst-p578, mcce_dyn.c helix_point_centre).
- Area Clearance (FUN_18029d3e0) passes base+0x78 directly to its kernel (§1.10): decodable from there.

## 4. Port plan (by value / risk) and recipe mapping

Recipe: formats/oracle_recipes/hst2d_regions.md (parts in ~/mastercam-re/oracle/hst2d/, empty as of 2026-12-09).

| step | what | needs | risk |
|---|---|---|---|
| P1 **DONE 2026-12-09** (cam2d_dyn.c hst_contain, mcce_dyn.c mcce_contain_regions; scenes dyn_contain / dyn_contain_stock / dyn_contain_outside; no oracle yet - the toolpath of dyn_contain stays exactly 15..65 x 15..45 = G2 less R; the wall-stock offset's island case refused) | containment, Stay inside (Path B, §1.3): Path B offset (ported `mcce_wall_region`) + intersection + region loop + rest material = the piece (FUN_18029f320 / FUN_1802caa70 with a piece) | FUN_18015be30 wrapper (decoded, §6.5.6), 0x40 reorders, MCCECalcPockUnion wrapper, FUN_18029f320 twin of the ported FUN_1802b77a0 | low: booleans already DLL-exact |
| P2 **DONE 2026-12-09** (cam2d_dyn.c facing_regions + hst_input_refused: Dynamic Mill only; list +0x328 = closed bounds reversed, then the closed-off open ones in chain order; a single-line chain dropped (p4); one arc whose midpoint lies on its chord within tol_exref 5e-5 -> 386; From outside / Tangent / Shortest / Area Mill refused. Radios 636 / 632 / 635 live (panel +0xc2c4 in 25671, written at OK). Scenes dyn_open_inside / dyn_open_outside / dyn_open_tangent; no oracle yet) | open machining chain closed by a line (Stay inside, ext None, §1.7) + errors 9 / W4 / W6 / E-stop paths | OpenBoundaryCanBeClosedWithStraitLine, CloseOpenMachPockBoundWithLine | low |
| P3 **DONE 2026-12-09** (cam2d_dyn.c hst_air_level + mcce_dyn.c mcce_air_material: Dynamic Mill; every region in rest mode with the flags of the 0x17b8 path; material = FinToolBurial(0x11) of the region (FUN_18010db00 ported with its two offsets and the 1e-4 check) minus each air bound (FUN_180153b30 1e-6), written as points with arcs chorded at rec 0x1288 and read back as FUN_1801aec30 does + sort_pock_bounds; the z filter is moot (air z = the deepest level, l.5085-5092). Open air / Area Mill / with 0x17b8 refused. Scenes dyn_air / dyn_air_outside; no oracle yet) | air chains, closed (§1.4) | FinToolBurial 0x11 path (FUN_18010db00: two MCCECalcOffset + FUN_180153b30), AMinusB flags 0, Area: MCCECalcOffset 0x3f (needs clean-up bits) | medium (FUN_18012d040 NOT DECODED; offset clean-up bits) |
| P4 **DONE 2026-12-09** (hst_contain path_a + mcce_contain_union / mcce_bnd_nested: pieces without the wall-stock offset; each piece, in region-loop order, takes the first unused outer union bound it is nested in = the machining region (z of the piece), the piece = the rest material (FUN_1802caa70 param 5), this+0x55 = 0 so no FUN_1802a70d0 addition, wall offset 0 (0x16f). Follows from the code: no wall stock at all with path A. A second piece in an already-used bound is refused (Mastercam dereferences NULL). Scenes dyn_contain_outside / dyn_contain_cross_out / dyn_contain_cross_in; no oracle yet) | containment, From outside (Path A) | P1 + IsPockBoundNested (ported) | low after P1 |
| P5 **PORTED 2026-12-09** (branch hst-p5; cam2d_dyn.c hst_open_air + facing_regions / hst_contain / islands through HstExt; mcce_dyn.c mcce_hst_join_a / mcce_hst_join_b on the encased offset port (DLL-exact on its unit oracle). Dynamic Mill with From outside (rec 0x1567 = 1) only: PrepareOpenMachPockBounds' 1-line air bound, OpenClosedMachPockBound + EntMatch, CloseOpenMachPockBoundWithAir (same / reversed match, E7 text), JoinA (piece -> +0x358 = path A containment, +0x16c / 0x16d / 0x16e / 0x170) and JoinB (band -> +0x330 in front of the islands). Open air with From outside off (this[1] forced, l.6183-6191): decoded §1.11 and ported 2026-12-09 (branch hst-p5b, dyn_air_edge = recipe Part 1 op 4). Refused: Area Mill, 0x17b8, other tool planes, OpenClosed's E7-then-continue (NOT DECODED), a backward multi-entity OpenClosed match (l.3936-3966 overruns), an opened closed bound left open, an open air bound left with no open machining bound, W10 (stock + open air + open bounds left), the uninitialised circle gt (zero machining end direction, NOT DECODED), the preview. JoinA / JoinB false -> our message (Mastercam: none). Scenes dyn_open_outside (recipe Part 2 op 2), dyn_air_edge (Part 1 op 4), dyn_air_edge_outside, dyn_open_air_outside, dyn_open_outside_contain; no oracle part yet) | open air chain on a closed region's edge (OpenClosedMachPockBound + EntMatch) and from-outside synthetic air line (§1.5, §1.6), join (JoinA/B, BuildAirEntryPockBound) | MCCECalcEncasedOffset / FUN_1800d0da0 (partly NOT DECODED), MCCECalcOffset 0x301 | high: biggest missing primitive |
| P6 **DONE 2026-12-09** (branch hst-p6; cam2d_dyn.c hst_stock_pred / hst_stock_boundary / hst_ext_points / hst_open_ext, facing_regions + hst_contain with the HstExt state, mcce_dyn.c mcce_ext_contain / mcce_offset_bnd; Dynamic Mill only. Rectangular machine-group stock in the Top plane (origin 0) and a Top tool plane: the box through the ported Silhouette kernel (viewer/ifk, in memory), Tangent / Shortest closing (§1.9), the with-stock tail (§1.7) with the containment chains when their union is one outer bound and no island piece, the flags +0x16c / 0x16d / 0x16e / 0x170 into the wall offset (base+0x5b) and the path A piece offset. Extension with no stock found = the line closing (P2), so dyn_open_tangent (no stock) now generates. Refused: cylinder / solid / file stock, other stock / tool planes, From outside with no stock (P5), open air (W10 sits behind CloseOpenMachPockBoundWithAir, P5), 0x17b8, Area Mill, the preview's extension. Scenes dyn_open_ext_tangent / dyn_open_ext_shortest / dyn_open_ext_inside (recipe Part 2 ops 3 / 4 / 5 stock); no oracle yet) | extension to stock Tangent / Shortest (§1.9) | GetExtensionPoints, GetNearestPockBndPt, FUN_1802c4530 | medium |
| P7 **PORTED 2026-12-09** (branch hst-p578, closed entry chains with no slot width; open chains / slot width refused NOT DECODED; hst2d_entry_decode.md §6; scenes dyn_entry_custom / dyn_entry_custom_open / dyn_entry_ignored; unverified) | custom entry chains (method 5) | FUN_180074560 + FUN_180132200 / FUN_1801270c0 (decoded in hst2d_entry_decode.md §1) | medium-high |
| P8 **PORTED 2026-12-09** (branch hst-p578, helix only; hst2d_entry_decode.md §2, §6; scene dyn_entry_point; unverified) | center helix on a point (0x100000) | writer of C+0x648 decoded (hst2d_entry_decode.md §2.1) | - |

Recipe ops -> steps:

| recipe op | path | step |
|---|---|---|
| Part 1 op1 baseline (Stay inside, G1) | ported today | - (reference) |
| Part 1 op2 containment G2 | §1.3 Path B (Stay inside) | P1 |
| Part 1 op3 air G3 (closed, crossing G1's right side) | §1.4 (no containment: FinToolBurial material − G3) | P3 |
| Part 1 op4 air = G1's right edge (open, single line) | open air -> this[1] = 1 (l.6183-6191), OpenClosedMachPockBound turns G1 open (§1.6), then CloseOpenMachPockBoundWithAir + JoinOpenAirOpenMachA (§1.8) | P5 (and P4 because From outside is forced) |
| Part 1 op5 entry point G5, center helix | §3 point entry | P8 (Area Clearance variant: hint only) |
| Part 1 op6 entry line G6, Custom (method 5) | §3 S3 | P7 |
| Part 2 op1 open U, Stay inside / None | this[1] = 0 -> PrepareOpenMachPockBounds skipped; no air / no stock -> CloseOpenMachPockBoundWithLine (U has 3 entities, closable) | P2 |
| Part 2 op2 From outside / None | synthetic 1-line air bound across the opening (l.6405-6431) -> CloseWithAir -> JoinA (containment = loop ∪ air entry band) | P5 |
| Part 2 op3 From outside / Tangent | ext 1, stock found -> PrepareOpenMachPockBounds returns early; CloseWithStockShape (Tangent); machining region := stock, closed U := containment (§1.7) | P6 (+P1/P4 for the containment) |
| Part 2 op4 From outside / Shortest | as op3 with GetNearestPockBndPt directions | P6 |
| Part 2 op5 Stay inside / Tangent | as op3; plus +0x16c / +0x170 = 1 (wall stock sign flip, base+0x5b) | P6 |

## 5. NOT DECODED (summary)

- The site that copies preview mode into this[0].
- FUN_18012d040 (FinToolBurial flag 0x10).
- FUN_1800d1ca0 (MCCECalcEncasedOffset mode 0x200; not reached from CHST2D). (FUN_1800d0da0 and its helpers: decoded and ported, P5.)
- What the user sees when JoinOpenAirOpenMachA / B return false (CloseOpenMachPockBoundWithAir l.1619-1621: no LogError).
- What happens after OpenClosedMachPockBounds' LogError(7) (l.4093): PrepareChains does not test it (l.6224-6226).
- BuildAirEntryPockBound's circle when the machining chain's end direction is zero (l.445-509: the gt is left unset).
- run_mctutl_silbndy output (entity order / start) for the stock boundary: taken from the ported Silhouette kernel (viewer/ifk,
  not checked against the DLL for a stock box; Shortest distance picks the first of equally near stock entities, so this order
  matters when an open chain's end is as near two stock sides - recipe Part 2 op 4 is such a case).
- P3D::WorldToViewSub's argument roles in FUN_1802c6680 (only matters with a stock plane origin other than 0).
- What the user sees when CloseOpenMachPockBoundWithStockShape fails (GetExtensionPoints false: no LogError).
- FUN_180132200, FUN_1801270c0 (custom entry).
- The writer of mcce C+0x648..0x660 (center helix on point, flag 0x100000).
- IsBndSelfCoin / BoundSelfOverlaps details (error 1) - not read in this decode.
