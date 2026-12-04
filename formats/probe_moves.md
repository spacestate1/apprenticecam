# Probe op moves: Renishaw statement toolpaths + mcprobe's NCI conversion (phase 3; branch probe-moves, 2026-12-02)

Port: `viewer/probe_moves.c` / `.h`. Oracle: `tools/tests/probe_moves_test.sh` - **11 / 11 stored probe ops MATCH** (the 6 ops with
moves bit-identical or within 1.2e-13, sin / cos; the 5 one-rapid ops exact). Rules as in formats/probe.md: every rule cites its
source; what is not established says **NOT DECODED**.

Citation keys: **prg FUN_x** = PP_prgProgram.dll 2.1.0.26, Ghidra dump `~/mastercam-re/work/probe/dump/PP_prgProgram_all.c`
(objdump `work/probe/props/prg.asm` where Ghidra drops arguments or globals); **mcprobe l.N** = `work/probe/dump/mcprobe_all.c`
line N; **pdb FUN_x** = PP_pdbProbeDatabase dump; **typelib** = `work/probe/tlbdump/*.txt`. Field names `[0xNN]` = qword index
into the statement object (as Ghidra prints `param_1[0xNN]`), `+0xNNN` = byte offset. Property ids = the stored ids (probe.md 3.1.2);
their names are in the local table (`probe_data.py --props`), not repeated here.

## 1. mcprobe: from statements to NCI (decoded)
- **make_path** (mcprobe 0x18001c400, l.18974): SToolGenInfo = {first = 1, x 0, y 0, z 0xc16312cfe0000000 (-9999999)}; walks the
  op's top-level statements (IprgProgram::GetNextStatement +0xd8 with (-2, prev)) and calls GenerateStatementToolpathRecursive for
  each. When nothing was written (first still 1): NCI 1040, WriteOpHeader, **one rapid to op +0x870** (in-memory op = record
  +0x8d8, the op's home point; viewer/lathe_rapid.c reads the same field as home), NCI 1041 (l.19080-19087) = the stored one rapid
  (250, 250, 250) of the Label / If ops. (The stored NCI has no 1040 / 1041 records - probe.md 5.2; the X9 mcprobe.dll may differ.)
- **GenerateStatementToolpathRecursive** (0x180014f70, l.13894): two renMemoryStreams, `IprgStatement::GenerateToolPath(path,
  points, 2)` (typelib IprgStatement slot 20, +0xa0; EprgToolpathUsage 2), AddToolpathToMastercam(path), then every child
  (GetNextStatement(id, prev, 1)) recursively: **preorder, one stream per statement**.
- **AddToolpathToMastercam** (0x180012bc0, l.12801): the stream is a list of 0x198-byte toolpath elements; +0x104 = kind,
  +0x128 / +0x130 / +0x138 = x y z. While `first` is set it pre-scans the stream: the first element of kind 1 or 3..8 sets the
  current position (WriteOpHeader uses it as the tool change's first position and clears `first`, mcprobe 0x18001ad10). Then per
  element:

| kind | NCI | "feed" field | rule |
|---|---|---|---|
| 1, 3 | (G0 when the point is higher than the current z: G0 at the current xy to the new z) then **G1** | **10** | x y = the element's; **z = the current z** (raised by the G0 only - a kind 1 / 3 never lowers z) |
| 2 | **G0** | **-2** | only z changes (x y kept) |
| 4, 6, 7, 8 | **G1** | **11** | x y z |
| 5 | **G1** | **12** | x y z (no sample statement writes kind 5) |
| 0x1c | none | - | IprgProgram::GetCoordinateSystemManager (+0x3a0) -> +0x80 / +0x108 with the element's name (the Cycle's CS) |
| others | none | - | markers 0x1a / 0x1b, probe / CS / warning elements |

  **So the stored "feed" values 10 / 11 / 12 (probe.md 5.2) are mcprobe's move codes, not feed rates**: 10 = positioning (kinds 1 /
  3), 11 = protected / measure / backoff (4, 6, 7, 8), 12 = kind 5; -2 = rapid. The Renishaw feed rates (element +0x188, from the
  RenMF via prg FUN_18007ae60 -> program +0x4a0) are not written to the NCI.
- Element layout (prg FUN_18003d150, FUN_180043950): +0x000 256-byte text (kinds 0x1c / 0x23 / 0x27 ...), +0x100 statement id
  (+0x40), +0x104 kind, +0x108, +0x110 start xyz (kind 6), +0x128 xyz, +0x140 touch xyz (kind 6), +0x188 feed rate.

## 2. Renishaw side, common (decoded)
- **COM wrapper** prgStatement::GenerateToolPath = `CComObject<CprgStatement>` vtable 0x180313698 slot 20 = prg FUN_1800c8490:
  runs only when the inner statement's +0x55 (PostProcess, put_PostProcess FUN_1800cbcc0 = slot 48; base ctor FUN_1800543d0 sets it
  to 1) is set, then calls the inner object's vtable slot 9 (+0x48) with (path, points, ..., usage). Inner classes / vtables:
  probe.md 3.1.2 (tools/probe_props.py); slot 9 per type below.
- **Measured-statement fields** (base ctor CprgMeasuredStatement FUN_1801349e0) loaded by **prg FUN_180136b20** from the parent
  Cycle (FUN_18004deb0 -> IprgProgram::GetParentStatement(id, 2), typelib slot 25):
  a = Cycle prop 1 -> [0x50] +0x280 (standoff); c = prop 2 -> [0x53] +0x298 (backoff) - **but the Cycle's property update
  (CprgInspectionCycleStatement vtable 0x18035a918 slot 55 = prg FUN_1801e0820, for property 1 or 0x80, when the statement's +0x6c
  >= 5; it runs on load) sets prop 2 = prop 1, so the backoff is the standoff** (Wine: stored backoff 1, standoff 5 -> backs off at
  5; the port uses c = a); b = [0x52] +0x290 (overtravel) = prop 3
  for usage 0, 0 for usage 1, **-0.1 for usage 2** (constant -0x4046666666666666 = 0xBFB999999999999A; / 25.4 when the unit mode is 2)
  - this is why every stored measure move stops 0.1 short of the touch point; d = prop 8 -> [0x51] +0x288 (safety plane).
  Props 0x15 / 0x16 (percentages) -> [0x5b] / [0x5c] and 0x13 -> [0x5d]: read, not used by any move below.
  Feature statements (type 0x10xxxxxx): +0x2c8 = prop 0x82 != 1 (pre-moves in the safety plane), +0x2c9 = prop 0x83 != 1 (retract
  to the safety plane).
- **Tip radius** r = [0x54] +0x2a0 = IpdbProbe::GetNominalRadius (typelib IpdbProbe slot 16) of the Cycle's tip (prop 0xa) of
  the probe named by prop 9; [0x55] +0x2a8 = r unless the tip's calibration type has bit 0x10 (then the scanning calibrated radius,
  FUN_180136b20) - not the case in the samples. In the part's probe database the tip line is written by **pdb FUN_180065260**
  `"%X;%g;%g;..."`: field 1 = tip id (+0x18), field 2 = **+0x120 = the nominal radius** (CpdbTip::get_NominalRadius returns
  COM-this +0x118, pdb l.63603; COM this = object + 8 - the r = 3 of the samples reproduces every move).
- **Validation**: FUN_180136b20 / the class's property reader (vtable slot 101, +0x328) / FUN_180137200 (probe present in the DB)
  return failure on invalid values (FUN_180050970 / FUN_180050480 range checks: standoff >= 0.1 mm, ...) -> no path. **Not ported**
  (the sample values are valid); the port generates as if valid.
- **Tolerances**: point equality prg FUN_1801030f0 with DAT_18044af70 = **1e-4** (bss, set by the static initialisers 0x18030a430
  (1.0 / 10.0^4 -> DAT_18044af80) and 0x18030a470 (copy)). Rounded compares: FUN_1800405d0 rounds half away from zero to p decimals;
  FUN_1800406b0 (a > b), FUN_180040760 (a < b), FUN_1800408b0 (a == b; mode 1: 4, 3: 6, else 4 / 5 for inch) at 0.5 * 10^-p.
- **Vector helpers**: |v| = FUN_180104e70 sqrt(y^2 + x^2 + z^2), normalise FUN_180104ef0 (divide when non-zero); FUN_180200d80 =
  OOMaths CMaVector(b - a).Normalise(); FUN_180200be0 = OOMaths `CMaVector::operator*(const CMaVector&) const` returning a vector
  (`??DCMaVector@@QEBA?AV0@AEBV0@@Z`; the dot product is `operator%` `??LCMaVector@@QEBANAEBV0@@Z`) = **cross product u x v** (order
  pinned by the Web side offsets of Ex1 op 7 / Ex2 op 1); FUN_180200e40 = OOMaths CMaVector::AngleWith (degrees; port: acos of the
  normalised dot - OOMaths' own code NOT DECODED, only used against a 105 degree threshold).
- **Move builders** (prgMeasuredStatement.cpp); P = point, d = retract direction (unit, from the surface towards the probe), rad =
  [0x55]; every "- rad" is on z only (the NCI point is the ball's bottom: tool length to the ball's south pole):
  - **premove** FUN_180134b30: only when +0x2c8: kind 2 z = d (safety plane), kind 1 at (P + (rad + a) d).xy, z = safety plane.
  - **protected** FUN_180134ff0: kind 4 (kind 7 when +0x2b0 == 1) to P + (rad + a) d, z - rad.
  - **measure** FUN_180135ad0: kind 6 to P - (b - rad) d, z - rad (start P + (rad + a) d, touch P + rad d); then **backoff**
    FUN_180135190 when +0x2b0 == 2 or +0x2b4 == 3: kind 8 to P + (rad + c) d, z - rad.
  - **measure + retract** FUN_180135da0(hrel): measure as above, then kind 3 to (P + (rad + a) d).xy, z = P.z + max((rad + a) d.z,
    hrel) (no - rad).
  - **retract-height positioning** FUN_180134da0(hrel): kind 4 to (P + (rad + a) d).xy, z = P.z + max(hrel, (rad + a) d.z); then
    kind 4 (7) to P + (rad + a) d, z - rad.
  - **retract** FUN_180136110: when +0x2c9: kind 2 z = safety plane; else with a height argument kind 3 to (0, 0, h) (no caller in
    the decoded paths passes one).
  - markers FUN_18003ec00 (0x1a) / FUN_18003ed10 (0x1b) around each path.

## 3. Per statement type
### 3.1 Point 0x10010000 (CprgMeasuredPoint; slot 9 prg FUN_180132350, props slot 101 FUN_180130b90) - DECODED, oracle Ex1 op 7, Ex2 op 1
Props: P1 = 7 ([0x61..0x63]), P2 = 8 (approach, [0x64..0x66]); stock s = prop 6 when prop 5 == 2 ([0x5a]); +0x2b0 = 2 (always a
backoff). P1 == P2 (1e-4) -> error, no path. v = normalise(P1 - P2) ([0x13..0x15]); P1 -= s v, P2 -= s v; d = -v. If |P2 - P1|
(before the shift) <= a + r: premove(P1, d); else with a = 0: premove(P2, 0), protected(P2, 0), a restored. Then protected(P1, d),
measure(P1, d) (+ backoff), retract. (The angle test of v against Z, 15 degrees, FUN_1800406b0 / CMaLine::AngleWith, only sets
messages; one branch returns without a path when program +0x484 == 0 - NOT DECODED what sets it; not hit by the samples.)

### 3.2 Plane 0x10040000 (CprgMeasuredPlane; slot 9 prg FUN_1801306f0, props FUN_18012cb30, three points FUN_18012b610) - types 1-3 DECODED, oracle Ex1 op 9, Ex2 op 8 + Wine
Props: measurement type = 5 (+0x40c; 1 three points, 2 grid, 3 circular); P1 / P2 / P3 = 0x24 / 0x25 / 0x26; direction 0x13
([0x8b]); +0x2b0 = prop 6; use-retract [0x8d] = prop 0x15 and h [0x8c] = prop 0x16 only when type 1..3 and +0x2b0 == 2 (else 1 / 0);
stock = 0x23 when 0x22 == 2. Path (type 1): coincident points (or collinear, FUN_180202be0 - not ported) -> no path;
n = normalise(normalise(P1 - P2) x normalise(P3 - P2)); flip n when AngleWith(Z, n) > 105, else by direction 1: n.x > 0, 2: n.x < 0,
3: n.y > 0, 4: n.y < 0, 5: n.z < 0 (rounded compares, p = 4 / 5 inch); P += s n. premove(P1, n); protected(P1, n) with +0x2b0
forced 2; with use-retract 2: FUN_180127d60(P1) = measure (+ backoff) then, when |h| >= 1e-4, kind 3 to (P + (r + a) n), z - r + h;
FUN_1801280f0(P2) = when |h| >= 1e-4 kind 4 to q + (0, 0, h), then kind 4 (7) to q = P2 + (r + a) n, z - r; FUN_180127d60(P2);
FUN_1801280f0(P3); else measure(P1), protected(P2), measure(P2), protected(P3) (from the code; no oracle). Last: measure(P3) with
+0x2b0 forced 2, retract. **The between-point z 46.4689 / 2.9997 of the samples = standoff start z + h (h = 50).**
Collinear P1 / P2 / P3 (FUN_180202be0: distance of P3 to the line P1P2 < 1e-4) -> no path.
- **Gates** (FUN_18012cb30, any failure = no path): h < 0; grid n1 (prop 8) or n2 (prop 9) <= 1, the 1000-point limit (q = 1000 / n
  checks), corner distance d (prop 7) missing or < 0; circular R (prop 0xa) <= 0, edge distance e (prop 0x21) >= R, N (prop 0x14)
  outside 3..100; circular prop 0xf -> +0x2b0 / +0x2b4 (0 -> 0/0, 1 -> 1/1, 2 -> 2/2, 3 -> 0/3).
- **Grid** (type 2; validation FUN_18012d420, moves FUN_18012eac0): P1..P4 = props 0x24..0x27. Validation: 6 coincidence and 8
  same-direction checks (tol 0.01), P4 within 0.001 of the plane P1 P2 P3 (FUN_18012c190), d < half the shortest side
  (FUN_18012c9f0); a self-intersecting quad is reordered by OOMaths CMaCompositeCurve::IsSelfIntersecting (**NOT DECODED**: the port
  refuses such a quad). Normal = least-squares fit of the 4 points (fit type prop 0xb: 1 CMaPlane::Fit, OOMaths 0x1800aa130 = SVD +
  SymmetricAxis; 2 FitMinZone, ported only for coplanar points), flipped to z >= 0, then against the probing-direction axis (prop
  0x13: 1 -x, 2 +x, 3 -y, 4 +y) when AngleWith > 90. **The 4th fit point is (P4.x, P4.y, P3.z)** (d420 reads [0x7d] [0x7e] [0x7c];
  Renishaw's code, reproduced; Wine pg_tilt confirms). Points: u = unit(P2 - P1), w = unit(P4 - P1); rows from A = P1 + d u + d w ..
  B = P2 - d u + d w to C = P4 + d u - d w .. D = P3 - d u - d w, n1 rows of n2 points, alternating direction (zigzag). Premove at
  the first point; per point as type 1 (first point protected with +0x2b0 = 2, retract-height variants FUN_1801280f0 /
  FUN_180127d60 when [0x8d] == 2, last point +0x2b0 = 2); retract.
- **Circular** (type 3, FUN_18012a340): n = unit(P2 - P1) (P1 / P2 = props 0x24 / 0x25), centre P1 (+ stock n); OOMaths
  CMaCircle(R - e, P1, n) (0x18004e540; frame X = OrthonormalX(n) 0x1800a0980, Y = Z x X) .ToPolyline(N + 1) (0x18005c3e0: N
  points from X, incremental rotation with OOMaths' snaps, which matter only at N = 4 and 8). Premove with r; **every point move
  uses tip radius 0** (asm 0x18012a48f xorpd xmm8 passed as the radius), as Renishaw's code does (Wine pc_circ / pc_z8 confirm).

### 3.3 Circle 0x10030000 (CprgMeasuredArc; slot 9 prg FUN_180118fe0, props FUN_1801177b0, point FUN_180115680, moves FUN_1801159d0) - measurement type 1 DECODED, oracle Ex1 op 10, Ex2 op 13
Props: centre 2 (+0x350), inside / outside 0xc (+0x37c; 1 inside), depth 8 (+0x340), use-retract 0x1e ([0x6d]), start / end angle
3 / 4 ([0x62] / [0x61]), points 6 ([0x69]), diameter 0x23 (+0x328), measurement type 0xf (+0x370), toolpath type 5 (+0x2b4), stock
0x21 when 0x20 == 2. +0x2b0 = 1 for toolpath type 1, 2 for 2 / 4 / 5, else 0; types 4 / 5 on an outside circle force use-retract 2,
types 1 / 3 force 1; type 4 -> 3 points, type 5 -> 4 points; D -= 2s (inside) / += 2s. Angles: start -= 360 until start - end < 1e-4;
end -= 360 until end - start - 360 < 1e-4 (and not within 1e-11 of the bound). Gate: D/2 * 2 pi > 0 (rounded). Point i
(FUN_180115680): step = 360 / n when start == end (rounded), n + 1 when end - start == 360, (end - start) / (n - 1) when start < end,
(360 - (start - end)) / (n - 1) when end < start; angle = i step + start, - 360 when > 180 (4 decimals); P = centre + D/2 (cos, sin),
z = centre z + depth; d = -(cos, sin, 0) inside, +(cos, sin, 0) outside. Type 5 (FUN_1801183b0): start = end = 0, points in the order
0, 2, 1, 3. Moves: premove(point 0); per point FUN_1801159d0: protected (point 0 with +0x2b0 forced 2), measure (+ backoff; the last
point with +0x2b0 forced 2) - points are linked straight at depth; retract. (Type 3 inside with D/2 <= a + r: +0x2b4 = +0x2b0 = 2.)
- **Outside + toolpath type 1**: the class's property update (CprgMeasuredArc vtable 0x18033df08 slot 55 = prg FUN_180114c00, also
  run on load) disables item 1 of prop 5 for measurement type 1 outside circles and changes a stored 1 to 2 (Wine: the re-saved
  program has prop 5 = 2) -> handled as type 2.
- **Use-retract 2** (hrel = [100] prop 7 retract height - [0x68] prop 8 depth): in FUN_1801159d0 point i != 0 (toolpath type != 3)
  is approached with FUN_180134da0(P_i, d_i, hrel) (kind 4 up at P.z + max(hrel, (rad + a) d.z), then the protected move), and every
  point but the last is measured with FUN_180135da0 (measure, backoff, kind 3 to the retract height); the last with
  FUN_180135ad0, +0x2b0 forced 2.
- **Toolpath type 3** (prg FUN_1801376c0, in place of the protected move for i != 0): out = P_i + (rad + a) d_i, z - rad; prev =
  the same of point i - 1. Nothing when out == prev or prev == the centre (1e-4). Scanning probe (IpdbProbe::ProbeType == 1 = probe
  DB property 2; pdb FUN_18002d230 -> FUN_180024830): one kind 5 record (G1 "12" to out; NOT oracle-checked: no scanning probe in
  the samples). Else: OOMaths CMaCircularArc(centre', prev, out).ToPolyline(n) for n = 2, 3, ... until the polyline's distance to
  the arc through the points (CMaPolyline::DistanceTo) exceeds 0.8 a + rad scaled by |d.xy| (rounded compare FUN_1800406b0) and the
  first segment's midpoint lies within 1.2 a + rad; kind 4 records to the polyline points 1 .. n - 1. OOMaths functions:
  ~/mastercam-re/work/probe/ghoom/OOMaths_all.c (ToPolyline 0x18007c560, DistanceTo 0x18007fb10 / 0x18007add0 / 0x18007a6d0);
  the port computes the intersections exactly (OOMaths' 1e-4 tolerance handling not ported: matters only within ~1e-4 of a
  threshold). With several probes in the DB the Cycle's probe is not resolved: type 3 reports NOT DECODED.

### 3.4 Web / Pocket 0x10070000 + Side 0x10090000 + End 0x100A0000 - DECODED for 4 children, oracle Ex1 op 7, Ex2 op 1
- **Web / Pocket** (CprgMeasuredWebPocket; slot 9 prg FUN_18013ca70, props FUN_18013bc60) writes **no element**; with exactly 4
  children it sets their properties (SetData* vtable +0x100 / +0x108 / +0x110) in child order Side 1, Side 2, End 3, End 4 - the
  children's stored properties are not used (Side stores none). Props: P1 / P2 = 0x21 / 0x22, depth 3, toolpath type 4 (+0x2b0),
  points per side 5, inside / outside 0x13 (1 pocket, 2 web), width 0x23, clearances 7 / 8, use-retract 0x16 (forced 2 for a web),
  retract height 0xa, measure ends 0x12, stock 0x20 when 0x1f == 2 (w -= 2s pocket, += 2s web; with ends: P1 / P2 moved by s along
  P1 -> P2, outwards for a web). e = unit(P2 - P1), v = e x (0, 0, -1). Side 1 = P1 + w/2 v .. P2 + w/2 v, premove flag = the Web's,
  no retract; Side 2 = P1 - w/2 v .. P2 - w/2 v, no premove, retract = (ends == 1 and the Web's retract); End 3 at P1, End 4 at P2, no
  premove, End 4 retract = the Web's.
- **Side** (slot 9 prg FUN_180133bf0, props FUN_1801331e0): side 1 u = unit(B0 - A0), A = A0 + (r + l1) u, B = B0 - (r + l2) u;
  side 2 u = unit(A0 - B0), A = B0 + (r + l2) u, B = A0 - (r + l1) u; z += depth; n = u x (0, 0, -1 pocket / +1 web), d = -n; rh = 0
  when use-retract 1. Points FUN_180135460: A + ((B - A) / (n - 1)) i. First point: side 1 premove; side 2 with use-retract 2: kind 4
  to (p0 + (r + a) d).xy, z = (rh - depth) + p0.z + (r + a) d.z. Loop: protected (+0x2b0 forced 2 for the first), +0x2b0 = toolpath
  type after the first, forced 2 at the last; last point with use-retract 2: measure + retract (FUN_180135da0, hrel = rh - depth),
  else measure (+ backoff when +0x2b0 == 2). **So toolpath type 1 backs off only at each side's last point (Ex2 op 1), type 2 at
  every point (Ex1 op 7).** Then retract when set.
- **End** (slot 9 prg FUN_18011b040, props FUN_18011add0): no path unless measure ends == 2. u = unit(P1 - P2) for (pocket, end 2)
  and (web, end 1), else unit(P2 - P1); +0x2b0 = 2; P = P1 / P2 with z + depth; use-retract 2: FUN_180134da0 then FUN_180135da0
  (hrel = rh - depth); else protected + measure. Retract when set and the End is the Web / Pocket's **last child** (FUN_18011b040 0x18011b51a-0x18011b54f: parent +0xf8 ->
  CList tail FUN_1800d0530 / GetPrev FUN_1800d0550 -> FUN_18003d570 = its id (+0x40) compared with the End's) = End 4.

### 3.5 Types with no move element (decoded)
Cycle 0x12010000 (slot 9 FUN_1801e00b0: 0x1a, 0x1c CS name prop 0x28, 0x23 probe, 0x20, 0x1d, 0x27, 0x1b); Update 0x12030000
(FUN_1801ee910 and its callees FUN_1801e5420 / FUN_1801e59e0 / FUN_1801e3700 / FUN_180055020: 0x0d / 0x0e / 0x10 / 0x11 / 0x12 /
0x18 / 0x19 / 0x2a); GCodeBlock 0x12050000 (FUN_1801de690: 0x21); Report 0x12060000 / Reference 0x12070000 / If 0x13000000 / Goto
0x13070000 (FUN_18015b3d0: 0x1a, 0x1b); Then 0x13010000 (FUN_18015c780: 0x2a warnings); Else 0x13020000 / Label 0x13080000
(FUN_1801db380: returns -1, nothing). GenerateToolPath is static: an If's branches all generate, whatever the condition.

## 4. NOT DECODED / not ported
- Plane: the grid quad reorder (OOMaths IsSelfIntersecting), FitMinZone of non-coplanar points, normal components between 1e-12
  and 1e-5 (OOMaths MaGetTol not read), circular with P1 == P2 and +0x2b0 == 0 (zero normal) - all report NOT DECODED.
- Circle measurement types 2-4 (arcs: FUN_180118780, FUN_180115380, FUN_1801167f0, FUN_18010f930, the arc-length / start-end
  distance code of FUN_180118fe0) - the port reports NOT DECODED.
- The Cycle's +0x6c (the backoff = standoff rule of 2 needs it >= 5); which DB probe a Cycle uses when there are several.
- Web / Pocket with other than 4 children; End's [0x61] != 0 branch (position from side midpoints); FUN_18003d280 (measure ends 1).
- Every other statement type (Line, 2D / 3D Corner, PCD, constructed features, scans, calibration, tool setting, custom macro ...).
- Validation failures (no path) and the warning-only checks; the scanning calibrated radius; kind 5.
- Branches modelled from the code but not oracle-checked (5): inch (unit mode 2), scanning probes (kind 5), Plane's three points
  without retract height in other orders, the Point angle-warning branch.

## 5. Oracle (tools/tests/probe_moves_test.sh, inputs tools/tests/probe/ from tools/probe_moves_input.py)
| op | statements | moves | result |
|---|---|---|---|
| Ex1 7 | Cycle[Point], Update, Cycle[Web(4 children)], Update | 44 | MATCH (exact) |
| Ex1 9 | Cycle[Plane], Cycle[Report[Reference]] | 18 | MATCH (exact) |
| Ex1 10 | Cycle[Circle type 4: 3 points], If[Then[Update, Goto], Else[Goto]] | 12 | MATCH (2e-14) |
| Ex1 11, 12 / Ex2 9, 10 | Label | 1 | MATCH (home rapid) |
| Ex2 1 | Cycle[Point], Update, Cycle[Web, toolpath type 1, clearances 30], Update | 40 | MATCH (exact) |
| Ex2 8 | Cycle[Plane], If[Then[Update, Goto]] | 18 | MATCH (exact) |
| Ex2 13 | Cycle[Circle type 5: 4 points] | 15 | MATCH (1.1e-13) |
| Ex2 15 | If[Then[Update, Goto], Else[GCodeBlock]] | 1 | MATCH (home rapid) |
The same 11 / 11 from the parts through the C reader (viewer/probe_regen.c: probe_data.c -> probe_moves.c, tips and probe type from
the DB text, home op +0x8d8), in the same script.

**Edited ops vs Renishaw itself** (tools/tests/probe_wine_cases.sh + probe_wine_cases.txt; the Wine harness of branch probe-wine,
formats/probe.md 13, runs PP_prgProgram's GenerateToolPath + mcprobe's conversion on archives with property edits; outputs in
~/mastercam-re/work/probe/oracle/cases, not in git): **42 / 42 MATCH** (max |dxyz| 5e-13) - Point: approach beyond / inside a + r,
horizontal approach, stock, no pre-moves, no retract; Cycle standoff / backoff / safety plane (the backoff = standoff rule of 2);
Web: toolpath type 1, pocket, measure ends 1, stock, clearances, pocket without retract height, 2 / 5 points, depth + retract
height; Plane type 1: no retract height, toolpath type 1 (kind 7), stock, other retract height; Plane grid flat / tilted, circular tilted / +Z 8 points; Plane grid flat / tilted,
circular tilted / +Z 8 points; Circle: toolpath types 1-4, outside
(types 1 / 2 / 3 / 4 / 5), retract height, partial arcs, stock, 6 points, type 3 arcs (polyline). (The Wine oracle also reproduces
the 11 stored ops: its own comparison, probe.md 13.5, and ours of its moves files: 6 / 6 with moves identical, 5 no path.)

## 6. Side findings
- The op text's "v25 N ..." N (probe.md 3.1) = the number of top-level statements of the op: 4 / 2 / 1 / 2 / 1 (Ex1 7 / 9 / 11 / 10
  / 12) and 4 / 1 / 2 / 1 / 1 / 1 (Ex2 1 / 9 / 8 / 10 / 13 / 15) - measured; branch probe-props' probe_data.h cites SaveOperation
  FUN_1800b2430 for it.
- The statement header's child count (probe_data.py `n`) gives the tree; GenerateToolPath runs on all statements of an op.
