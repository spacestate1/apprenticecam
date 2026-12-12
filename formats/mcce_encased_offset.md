# MCCECalcEncasedOffset (mcce.dll) - one-sided band along an open chain ("half caterpillar")

Decoded 2026-12-09 for step P5 of formats/hst2d_regions_decode.md §4 (open air chains: `BuildHalfCaterpillar` /
`BuildAirEntryPockBound`). Sources: `decomp/mcce_all.c` (mcce.dll, "l." below), `decomp/mcmill_hst2d.c` (mcmill.dll CHST2D,
"h." below), `decomp/mccore_pock.c` (mccore, "c." below). Every statement cites the decompile; inferences are labelled
**inference**. No Ghidra run was needed: every constant on this path is a literal in the decompile (DAT_1801c0050 is the
stack cookie).

Supersedes the "partly / NOT DECODED" entries for MCCECalcEncasedOffset in hst2d_regions_decode.md §2 and §5 and in
mcce_engines.md §6.5 NOT DECODED: FUN_180113300 and FUN_18013d200 are decoded and already ported (below), and FUN_1800d1ca0
is decoded in mcce_engines.md §6.5.2 but is **not reached** on the CHST2D path (mode bit 0x200 is never set there).

## 1. Purpose

Given open chains `sh` and a signed distance `d`, build for each chain the closed region between the chain and the side
`d` of its "caterpillar" (the |d| offset of the chain traced there and back). The region is bounded by the chain, two
straight caps from the chain's ends to the offset ring, and the part of the ring on side `d`. It is returned as one
pock_bound list. If the ring has holes that are not outside that region, they come first in the list, then the band.
Side: `d > 0` is the left of the chain direction (normal (−T.y, T.x), l.112400-112480 / l.111992-111995), and the band then runs
CCW (dir +1).

## 2. Call tree (CHST2D path, mode 0)

```
CHST2DProcess::BuildHalfCaterpillar @18029afb0 (h.600-626)
 └ MCCECalcEncasedOffset(d', chain, &out, 0, 0.0, 1e-6, 1e-6) @180001e24 (l.3335-3410)
    ├ CopyPockBndsToShAr (l.418-560)                                   ported (mcce_sobool.inc l.771 / mcce_dyn.c l.191)
    ├ FUN_1800d0da0 (l.112667-112854)                                  NEW (~30 lines)
    │  ├ CSh::operator= (l.4297-)                                      trivial copy
    │  ├ FUN_18011d800 Retrace (l.153632-153871)                      ported: mcce_dyn.c sh_retrace l.225
    │  ├ MCCECalcOffset CVe overload (l.7804-7960), flags 0            ported: mcce_offset.inc mcce_offset / mcce_dyn.c sl_offset_dllf l.1177
    │  ├ FUN_1800d0480 cap point, ×2 (l.112333-112591)                NEW (~50 lines)
    │  │  ├ FUN_1801204a0 / FUN_18011ffd0 tangents                     ported: mcce_dyn.c gp_tan_out / gp_tan_in (l.~4759 / ~4774)
    │  │  └ FUN_18013d7d0 candidates (l.170728-170865)                NEW (~25 lines)
    │  │     └ FUN_18013d200 → FUN_18013d280 nearest (l.170447-170586) ported: mcce_dyn.c sh_nearest l.347
    │  └ FUN_1800cf5b0 band (l.111917-112330)                          NEW (~70 lines)
    │     ├ FUN_180146e20 section copy, flag 0                         ported: mcce_dyn.c sh_section_full l.447
    │     ├ RevSh, FUN_180146b10 append                                ported: mcce_dyn.c sh_rev l.220, sh_append l.490
    │     ├ UpdMinMaxShAr                                              ported (sh_upd_bbox / sh_box)
    │     ├ ReconfigSelfIsectSh(0x820, |d|/2) (l.878-1124)            ported for 0x80020 only: mcce_ctour.c self_split l.2293 - needs a 0x820 variant
    │     │  └ FUN_180133130 → FUN_18012f3b0, FUN_1800c6c90 / FUN_180131240 → FUN_1800c7f00   ported in mcce_ctour.c (shape_kept l.1585 handles bit 0x800)
    │     ├ UpdDirShAr(0.001) (l.5106-5125) = FUN_1801270c0 → FUN_180126ac0   ported: mcce_dyn.c gp_area_dir l.4517 (or mcce_ctour.c sh_orient_t l.921)
    │     ├ [mode & 0x200: FUN_1800d1ca0 round caps - NOT on this path]
    │     └ FUN_180113300(ring[i], {band}, 1e-5) (l.148467-148567)     ported: mcce_dyn.c sh_vs_list l.613 (+ sec_in_list l.583, FUN_1801130f0)
    ├ CopyShArToPockBnds (l.2890-2952)                                 trivial (inverse of the input copy)
    ├ FUN_1800d9960 (l.117710-117726) + FUN_1800da090 (l.117886-117915)   z / parameter copy - NEW (~10 lines, or just set z)
    └ FUN_1800d9830(out, 1) (l.117650-117675)                          pointer clean-up only - nothing to port
```

## 3. Per function

### 3.1 BuildHalfCaterpillar(flag, d, chain, ref, &out) (h.600-626)
```
d' = d
if ref[3] != 0: d' = −d'          // ref's ccw byte                                   h.615-617
if flag:        d' = −d'                                                              h.618-620
MCCECalcEncasedOffset(d', chain, &out, 0, 0.0, 1e-6, 1e-6)                           h.622
return out != NULL                                                                    h.623-624
```
- pock_bound byte +3 = `pock_ccw` (build_pock_bound_info c.2042-2110, set at c.2105). `pock_ccw` (c.2419-2605) returns
  `area < 0.0` of its own signed sum (a lone full circle: −sign(sweep)·π r², c.2470-2500), i.e. +3 = 1 for a CCW loop.
- Callers (hst2d_regions_decode.md §1.8): BuildAirEntryPockBound (h.280-597) calls it as `(false, d, air, joined)` (h.365)
  and `(param_1, d, machining, joined)` (h.384); JoinOpenAirOpenMachA passes `param_1 = !reversedMatch` (h.3366);
  JoinOpenAirOpenMachB calls `(!reversedMatch, d, machining, joined)` (h.3439). `joined` = JoinPockBounds' loop (h.3466-3676:
  air entities, then machining entities, reversed unless matched reversed; +3 from build_pock_bound_info h.3670).
  d = |stock| + 4 D + rec 0x1650 + tol (CloseOpenMachPockBounds h.1976, hst2d_regions_decode.md §1.7).
- Both chains are unlinked (+0x58 / +0x60 = 0) before the join (CloseOpenMachPockBoundWithAir h.1570-1601), so the
  pock_bound given to MCCECalcEncasedOffset is one bound.
- **inference** (geometry, not a code statement): with a CCW joined loop d' = −d puts the air band on the right of the air
  chain, which is outside the loop. The machining chain runs reversed in the loop unless matched reversed. `flag = !reversed`
  flips d' once more in that case. So both bands lie outside the joined loop.

### 3.2 MCCECalcEncasedOffset(d, pb, &out, mode, a, t1, t2) (l.3335-3410)
```
out = NULL
S = CopyPockBndsToShAr(pb, onlyFirst = (mode >> 18) & 1)     // l.3374-3375; CHST2D mode 0: every bound linked by +0x60
for s in S: s.dir(+0x50) = 0                                 // l.3376-3384: every input treated as OPEN
R = FUN_1800d0da0(d, S, mode & 0xfffdff07, a, t1, t2)        // l.3385-3386: clears 0x8,0x10,0x20,0x40,0x80 and 0x20000
out = CopyShArToPockBnds(R)                                  // l.3387
FUN_1800d9960(pb, out); FUN_1800d9830(out, 1)                // l.3388-3389
return 0                                                     // l.3409 (always 0)
```
- CopyPockBndsToShAr (l.418-560): per bound with count +0xc > 0: entities memcpy'd (0x88 each), CSh box +0x30..+0x48 from
  pb +0x20..+0x38, +0x50 = pb[3] ? 1 : −1, +0x54 = (pb[2] != 0), +0x60 = pb+0x18 (z); each entity's +0x60 = the address of
  its pb entity (l.546-555). The loop walks +0x60 unless the bool is set (l.557-558).
- CopyShArToPockBnds (l.2890-2952): one calloc'd bound per CSh, linked in list order (built backwards, l.2913-2924):
  entities copied, +0xc = count & 0xffff, +0x8 = count >> 16, box pb+0x20..+0x38 = CSh +0x30..+0x48, pb[3] = (dir == 1),
  pb[2] = +0x54 & 1, pb+0x18 = CSh+0x60.
- FUN_1800d9960(in, out) (l.117710-117726): for each out bound, FUN_1800da090 (l.117886-117915) takes its first entity whose
  +0x60 is non-zero and points into some in bound's entity array (in bounds walked by +0x60); if found: out+0x18 (z) := that
  in bound's +0x18, and out entity[0]+0x68 := in entity[0]+0x68. Entity +0x60 = chain entity, +0x68 = parameter
  (formats/contour_3d_tabcutoff.md §1.1). The band's entities 0..n−1 are copies of the chain (§3.6), so their +0x60 point
  into the input. The offset pieces also carry +0x60 from their source (FUN_1800db950 l.118749, FUN_1800db4b0 l.118616), and
  the retraced copy keeps it (FUN_18011d800 copies the whole record). **inference**: every output bound gets the input's z.
- FUN_1800d9830(out, 1) (l.117650-117675): for every entity of every out bound: byte +0x12 = 0, +0x70 = 0, +0x60 = 0. No
  geometric effect.

### 3.3 FUN_1800d0da0(d, S, out, mode, a, t1, t2) (l.112667-112854)
```
out = []                                                         // l.112737-112742
for sh in S:                                                     // l.112743-112818
    r = copy(sh) (CSh::operator=, l.112771); Retrace(r)          // l.112779: r = sh ++ reverse(sh), r.dir = −1 (l.153868)
    ring = MCCECalcOffset(1, |d|, {r}, mode, a, t1, t2)          // l.112780-112782 (CVe overload, clears ring first)
    if mode & 0x10000: out += ring                               // l.112783, l.112813
    elif (capS = FUN_1800d0480(d, 1, sh, ring)) and (capE = FUN_1800d0480(d, 0, sh, ring))
         and FUN_1800cf5b0(d, sh, ring, mode, capS, capE, → band):          // l.112784-112795
         out += band                                             // swap l.112796-112808, AppendByMove l.112813
    else: nothing for this sh
```
CHST2D path: mode = 0, so MCCECalcOffset runs with flags 0 (no clean-up bits, bit 0x100 clear, so the tail
FUN_1800d62d0 / FUN_1800d7100 runs, Infinite look ahead). Inside MCCECalcOffset `d = |d| > 0`, so the frame FUN_1800d92f0 is
added and the result is a ring around the retraced chain: after DetNestLvlShAr, [holes..., outer]. Only `ring.last` is
used as the outer (§3.4, §3.6). That r is the input of the ported `mcce_offset` is a plain fact. That the port reproduces
the DLL on such a zero-area there-and-back input: **checked 2026-12-09** (hst-p5) - tools/tests/off_oracle.sh on six retraced
chains (line, L, quarter arc, quarter arc d 12, line + half arc, the recipe's U; "OFF 1" with "s -1 0 2n", flags 0): identical
to mcce.dll stage by stage.

### 3.4 FUN_1800d0480(d, isStart, sh, ring, → PTA) (l.112333-112591) - cap end on the ring
PTA = {int shape +0, int ent +4, double t +8, CPt2 pt +0x10} (0x20 bytes).
```
k = isStart ? 0 : n−1;  tk = isStart ? 0.0 : 1.0                                    // l.112392-112399
P = point of sh entity k at tk: 'L' lerp, 'A' c + r(cos, sin)(sa + tk·sw), 'P' its point, else (0,0)   // l.112424-112451
T = isStart ? FUN_1801204a0(sh, 0, 0.0) : FUN_18011ffd0(sh, n−1, 1.0), tol 1.0000000000000002e-10        // l.112452-112459
nrm = d > 0 ? (−T.y, T.x) : (T.y, −T.x)                                             // l.112460-112480
fail if |nrm.x| ≤ 1e-12 and |nrm.y| ≤ 1e-12; φ = atan2(nrm.y, nrm.x); fail if ring is empty   // l.112481-112483
(near, cand) = FUN_18013d7d0(P, ring.last, 1e-6)                                    // l.112489-112493
cand.push_back(near)                    // near goes LAST                           // l.112494-112531
best = −1
for i, c in cand:                                                                   // l.112535-112561, fail test l.112543
    c.shape = n(ring) − 1
    fail (return 0) if |c.pt.x − P.x| ≤ 1e-12 and |c.pt.y − P.y| ≤ 1e-12
    δ = atan2(c.pt − P) − φ; if δ < −π: δ += 2π elif δ > π: δ −= 2π                // l.112544-112553
    if i == 0 or |δ| < |δbest| (strict): best = i                                    // l.112554-112560
out = cand[best]; return 1                                                          // l.112568-112579
```
`sh.dir` is 0 here (§3.2), so the tangent routines do not wrap round to the other end of the chain. The candidate list
is checked in order: entity ends first, the nearest point last. On ties the earlier candidate wins.

### 3.5 FUN_18013d7d0(P, shp, tol, → near, → list) (l.170728-170865)
```
list = []; near = FUN_18013d200(P, shp) = {shape 0, ent, t, pt}                 // l.170756-170762
D = (|near.pt − P| + tol)²                                                       // l.170763-170769
for each entity i of shp:                                                        // l.170771-170861
    S = start: 'A' c + r(cos sa, sin sa), every other type +0x18/+0x20          // l.170775-170786
    if |S − P|² < D: list += {ent i, t 0.0, S}                                   // l.170787-170803
    E = end: 'L' +0x28/+0x30, 'A' c + r(cos, sin)(sa + sw), other +0x18/+0x20    // l.170804-170830
    if |E − P|² < D: list += {ent i, t 1.0, E}                                   // l.170831-170847
```
**FUN_18013d200 / FUN_18013d280 (l.170447-170586)**: over the entities in order. The squared distance from P to the
entity box (+0x40 minx, +0x48 miny, +0x50 maxx, +0x58 maxy; 0 inside) is a pre-filter, and only an entity whose box
distance is ≤ the best so far is examined. Each examined entity gets GetNearestEntPt. It is taken when it is the first or
its squared distance ≤ the best, so ties go to the later entity (l.170555-170567). Output {+0 = 0, +4 ent, +8 t, +0x10 pt}.
The box test only prunes: an accepted entity also passes it, so the result is the same without it. Ported as `sh_nearest`
(mcce_dyn.c l.347, ties to the later entity, squared compare by default).

### 3.6 FUN_1800cf5b0(d, sh, ring, mode, capS, capE, → out) (l.111917-112330) - the band
s = (d > 0) ? 1 : −1 (l.111992-111995). Let `last` = ring.last.
```
S = start point of sh (entity 0: 'A' computed, else +0x18/+0x20)              // l.112038-112050
E = end point of sh (last entity: 'L' +0x28/+0x30, 'A' at sa+sw, else +0x18/+0x20)   // l.112052-112082
out = [B]; B = copy(sh) (CSh::operator=: entities, box, dir 0, +0x54, +0x60)    // l.112084-112109
B += 'L'(E → capE.pt)                                                           // l.112110-112127
B += section(last, (capE.ent, capE.t) → (capS.ent, capS.t)), FUN_180146e20 flag 0   // l.112128-112132
B += 'L'(capS.pt → S)                                                           // l.112133-112150
UpdMinMaxShAr(out)                                                              // l.112151
ok = n(ReconfigSelfIsectSh(0x820, |d|·0.5, out)) == n(out)                     // l.112154-112156 (count only)
     and (UpdDirShAr(0.001, out); B.dir == s)                                   // l.112157-112158
if !ok:                                                                         // l.112159-112215: the other way round the ring
    B = copy(sh) + 'L'(E → capE.pt)                                             // l.112160-112177
    T = section(last, capS → capE, flag 0); RevSh(T); B += T (FUN_180146b10)    // l.112178-112184
    B += 'L'(capS.pt → S); UpdMinMaxShAr ×2                                     // l.112185-112204
    same test; on failure return 0                                              // l.112205-112214
if mode & 0x200: FUN_1800d1ca0(...) ×2                 // l.112216-112222 - NOT on the CHST2D path
K = []
i = 0; while i < n(ring) − 1:                          // bound re-read every pass; ring.last is never tested   l.112225-112251
    if (FUN_180113300(ring[i], out, 1e-5) & 4) == 0: move ring[i] from ring to K (erase, i not advanced)
    else i++
if K non-empty: out = K ++ [B]                         // K in ring order, B last           l.112252-112271
return 1
```
- New entities are 'L' records whose endpoints are set at +0x18..+0x30 (l.112120-112127, l.112143-112150). Their entity boxes come from
  UpdMinMaxShAr.
- ReconfigSelfIsectSh(0x820, tol, in, out) (l.878-1124): bits 1 / 2 / 4 / 0x80000 are clear, so there is no gap closing,
  no box update and no union. Each input shape is copied to the output (l.968-1015). With bit 0x20, FUN_180133130(flags, tol,
  copy, pieces, &split) runs (l.1026). If split is set, the copy is replaced by the pieces (l.1101-1119). FUN_180133130
  (l.165177-165300) takes the shape's own dir, which is 0 for B (copied from sh). So B is cut as an open shape: the
  self-crossing records of FUN_18012f3b0 mode 0, the closed loops FUN_1800c6c90, and the open remainder FUN_180131240
  (l.165283-165286). split is reset when nothing came out (l.165287-165291). Every piece goes through FUN_1800c7f00
  (l.108013-108053). It is dropped when FUN_1801239f0 (l.156732-156740) finds its box narrower than tol = |d|/2 in both x
  and y. Because bit 0x800 is set, the area test is skipped (l.108029-108033). So the test reads: B has no self-crossing that
  leaves a second piece with a box of at least |d|/2.
- UpdDirShAr (l.5106-5125): each shape's +0x50 = FUN_1801270c0(0.001) = the direction of FUN_180126ac0's signed area. Only
  `out` (= {B}) is re-directed; the ReconfigSelfIsectSh output is used only for its size.
- FUN_180113300(X, L, tol) (l.148467-148567). X is cut at its crossings with L: FUN_180134690, ISAB records sorted by
  (shape, ent, t). The first record's leading piece counts only if it is longer than tol, by FUN_180149d80 (l.148525-148533);
  likewise the trailing piece (l.148528-148532, l.148539-148544). With no crossing, the whole of X is used (l.148520-148522). The result ORs
  FUN_1801130f0 over consecutive cut positions (l.148545-148555). **FUN_1801130f0** (l.148390-148438): FUN_1801489a0 against
  each shape of L in order. Result 1 marks "on the boundary". Result 2 on an island (+0x54 bit 0) marks "in hole". Result 2
  on a non-island returns 2 unless a hole or boundary mark is pending, and clears both marks either way. The end result is
  1 if any boundary mark was seen, else 4. So the bits are **1 = on a boundary, 2 = inside, 4 = outside**, and
  `(r & 4) == 0` means "no piece of ring[i] lies outside B". Ported: `sh_vs_list` (mcce_dyn.c l.613-631) with
  `sec_in_list` (l.583-595, checked line by line against l.390-438 here).
- **inference**: B's +0x54 is the input bound's island byte (pb[2] via CopyPockBndsToShAr and CSh::operator=). For a chain
  with pb[2] = 1, B would count as a hole in FUN_1801130f0 and no ring hole would be kept. The CHST2D open chains are not
  islands (not traced here).

### 3.7 FUN_1800d1ca0 (round cap) - not on this path
It runs only when mode & 0x200 (l.112216). MCCECalcEncasedOffset passes the caller's mode, keeping 0x200 (mask 0xfffdff07),
and BuildHalfCaterpillar passes 0 (h.622). So it never runs on the CHST2D path. Its body is decoded in mcce_engines.md
§6.5.2 (l.113184-113438). It needs CalcLnLnIntersectPt and SoPockUnionAr; only the Dynamic contour piece FUN_1800918c0
(mode 0x300) uses it.

## 4. Constants

| value | where | meaning |
|---|---|---|
| 0xfffdff07 | l.3386 | mode mask into FUN_1800d0da0 (clears 0x8-0x80, 0x20000) |
| bit 18 (0x40000) | l.3375 | CopyPockBndsToShAr: first bound only |
| 0x10000 | l.112783 | return the full ring instead of the band |
| 0x200 | l.112216 | round caps FUN_1800d1ca0 |
| 1.0000000000000002e-10 | l.112455, 112458 | tangent tolerance (FUN_1801204a0 / FUN_18011ffd0) |
| 1e-12 | l.112479, 112543 | zero normal / candidate equal to the chain end (fail) |
| 1e-6 | l.112492 | FUN_18013d7d0 slack on the nearest distance |
| 0x820, \|d\|·0.5 | l.112154, 112207 | ReconfigSelfIsectSh flags (0x20 split, 0x800 keep small-area pieces) and box tolerance |
| 0.001 | l.112157, 112210 | UpdDirShAr tolerance |
| 1e-5 | l.112230 | FUN_180113300 tolerance for the ring-hole filter |
| π, 2π (3.141592653589793, 6.283185307179586) | l.112546-112552 | δ wrap |
| 0, 0.0, 1e-6, 1e-6 | h.622 | CHST2D mode, angle, t1, t2 |

## 5. Port checklist

**PORTED 2026-12-09 (branch hst-p5)**: viewer/mcce_dyn.c `enc_offset_sl` (FUN_1800d0da0 loop, `enc_cap` FUN_1800d0480, `enc_cands`
FUN_18013d7d0, `enc_band` FUN_1800cf5b0) + mcce_ctour.c `mcce_self_isect_count` (ReconfigSelfIsectSh with any flags; 0x820 here);
unit entry `cam_cli encoff IN OUT` ("ENC 1": d, flags = mode, X n bounds "s CCW ISL N" + entities; modes with 0x10200 refused).
Oracle: tools/peloader `--encoff` (the export, mode 0, 0.0, 1e-6, 1e-6) and tools/tests/encoff_oracle.sh on tools/encoff_gen.py's
18 cases (line, L, quarter arcs ccw / cw, d 12, line + half arc, the recipe's U, a 1-line air bound across it, U's right edge;
both signs of d): **identical** to mcce.dll (gp_cmp 1e-6). The table below is the pre-port plan.

Port target: mcce_dyn.c (the Sh / Ent types that sh_nearest, sh_vs_list, gp_tan_*, sh_section_full, sh_retrace,
sl_offset_dllf already use), called from cam2d_dyn.c's CHST2D code.

| piece | status | size |
|---|---|---|
| CopyPockBndsToShAr / dir := 0 / CopyShArToPockBnds | trivial in the port's types; z = input z (§3.2, inference for the holes) | ~15 |
| Retrace FUN_18011d800 | **ported** `sh_retrace` (mcce_dyn.c l.225) | - |
| MCCECalcOffset(1, \|d\|, {r}, 0, 0, 1e-6, 1e-6) | **ported** `sl_offset_dllf(x, \|d\|, z, 0, 0, out)` → mcce_offset (flags 0 allowed: no refusal for it, mcce_offset.inc l.198-201) | - ; check a retraced input on off_oracle |
| FUN_1800d0da0 loop | new | ~30 |
| FUN_1800d0480 | new (uses gp_tan_out / gp_tan_in, atan2) | ~50 |
| FUN_18013d7d0 | new (uses sh_nearest) | ~25 |
| FUN_18013d200 | **ported** `sh_nearest` (mcce_dyn.c l.347) | - |
| FUN_1800cf5b0 | new (uses sh_section_full l.447, sh_rev, sh_append, sh_upd_bbox) | ~70 |
| ReconfigSelfIsectSh(0x820) piece count | **ported core** `self_split` (mcce_ctour.c l.2293), but it hard-codes st.flags = 0x80020 and lives in the McceShape world: needs a flags parameter (0x820: no union, bit 0x800 → shape_kept l.1590 keeps small-area pieces) and an exported wrapper (like mcce_dir_nest in mcce_ctour.h) | ~20 |
| UpdDirShAr(0.001) | **ported** `gp_area_dir` (mcce_dyn.c l.4517) - not mcce_dir_nest, which also runs DetNestLvlShAr | ~3 |
| FUN_180113300 bit 4 | **ported** `sh_vs_list` (mcce_dyn.c l.613) | - |
| FUN_1800d9960 / FUN_1800d9830 | only z matters for the port: set out z = input z | ~3 |
| BuildHalfCaterpillar sign | new (pock_ccw of the joined loop: cam2d_pock_medax.c l.884 has a signed-area version, "ours") | ~10 |
| FUN_1800d1ca0 | not needed (mode 0x200 never set on this path) | - |

Total new code: about 220 lines. Test: add a cam_cli unit entry such as `encoff`, compared against the DLL through
tools/peloader. This is the same pattern as `sooff` / `sobool`, and it does not exist yet.

The other primitive of BuildAirEntryPockBound, `OffsetOpenPockBound` (h.3705-3736), is TraceOpenPockBound (h.9379-9523):
entities 0..n−1 copied, the reversed copies stored at 2n−1−i ('L' ends swapped, 'A' sa += sw, sw = −sw), z copied,
build_pock_bound_info. It is followed by the pock_bound MCCECalcOffset(1, |r|, 0x301, 0.0, 1e-6, 1e-6) (l.6692-6760:
CopyPockBndsToShAr, [0x40 reorders], CVe core, CopyShArToPockBnds, FUN_1800d9960, FUN_1800d9830). In the CVe core, bit 1
(clean-up) and bit 0x100 are handled by mcce_offset.inc (hst2d_preview_decode.md §2 table; code l.226-241, l.354). Within
mcce_all.c l.105000-120000 bit 0x200 is tested only at l.112216 and l.113165 (the band routines), not in the offset core.
**inference**: 0x301 is portable through `sl_offset_dllf`, which drops dir-0 shapes only (the traced bound is closed:
dir ±1 from pb[3]). The ccw byte of the zero-area traced loop is `pock_ccw` = (sum < 0.0) (c.2604). That makes it depend
on rounding, and so does the frame-relative reversal FUN_1800da5e0 / FUN_1800d3cc0 (mcce_offset.inc l.300, l.344).

## 6. NOT DECODED

- (closed 2026-12-09: the retraced-shape offset matches the DLL on off_oracle, §3 note.)
- The island byte pb[2] of the CHST2D open air / machining chains reaching BuildHalfCaterpillar was not traced. It only
  matters for the ring-hole filter (§3.6, inference that it is 0).
- Nothing else on the MCCECalcEncasedOffset path (mode 0) is undecoded.
