# 2D High Speed (op 134) - Custom entry chains (P7), Center helix on point (P8), entry feeds / speeds

Decode-only note (2026-12-09). Unblocks steps P7 / P8 of `formats/hst2d_regions_decode.md` §4 and replaces the NOT DECODED
items "FUN_180132200, FUN_1801270c0" and "the writer of mcce C+0x648..0x660" in its §3 / §5.

Sources: `decomp/mcce_all.c` (mcce.dll, cited "mcce l.N"), `decomp/mcmill_all.c` ("mm l.N"), `decomp/mcmill_hst2d.c`
("hst l.N"), `decomp/mcmill_hst2d_dyn.c` ("dyn l.N"), `decomp/mccore_pock.c`, `decomp/cs10_break_append.c` (mccore).
New Ghidra dumps (gitignored): `decomp/hst2d_regions/vt_hst2d.txt` (VtableDump of the CHST2D* classes, mcmill.dll),
`decomp/hst2d_regions/dyn_cb90.asm` (DisasmAt 18029cb90-18029d3e0 and 1802b1e60-1802b2a00, mcmill.dll).
Conventions as in `formats/mcce_engines.md` §6.7: `C+x` = CCePock offset, `P+x` = CDynPockParm offset, C+x = P+(x-8),
RG = C+0x298 (region object). "Entity X" = op entity offset X; mcmill's `operation` pointer is entity + 0x68
(`formats/dynamic.md`), so mm "op+0x1654" = entity 0x16bc. CeFlags / records as in `formats/mcce_engines.md`.
Anything not read from code is **NOT DECODED**; inferences are labelled **inference**.

## 1. P7 - Custom entry (entity 0x16bb = 5, kernel flag 0x8000)

### 1.1 Call tree

```
mcmill
  CHST2DProcess::PrepareChains (mm l.470810-)                   role-5 chains -> this+0x20 (chains_from_db_op(.., 5, ..), mm l.470819)
    ConvertChainsToPockBounds(this+0x20, tol, F, F, T) -> this+0x338   (hst l.6170-6173: no size drop, no single-line drop,
                                                                         full-circle arcs split in two)
  PackageChains -> PackageMachiningRegion(.., this+0x338 as param_3, ..) (hst l.5152-5162)
    PackageSomething: entry list copied (copy_pock_bound), prepended = reversed (hst l.5616-5633)
      CHST2DDynamic vtable[1] (vtable 1803775c8 slot 1 = FUN_18029cb90, vt_hst2d.txt)(base, S3, 0, S2) (hst l.5802)
        FUN_18029cb90: flag 0x8000 && S3 == NULL -> flag 0x8000 cleared (dyn l.140-142)
        FUN_1802b1430(.., S1 = base+0x90, S2, S3, ..): S3 is the 5th argument ([RSP+0x20] = R13 = RDX on entry,
            dyn_cb90.asm 18029cbe3 / 18029cf7e) -> work-item slot 2 (+0x78) (FUN_1802a1580(item, S3, 2), mm l.469603)
  CHST2DWorkItemDyn vtable[1] = FUN_1802a5760 (vt_hst2d.txt)
    FUN_1802a4430 reads slots +0x28 (S1), +0x50 (S2), +0x78 (S3), +0xa0 (S2 when +0x50 is empty) (mm l.461487-461495)
    FUN_1802b7e80 = CHST2DWorkItemDyn::PreprocessEntryChains (assert string, mm l.473861): point bounds S3 -> S1 (§2.2)
    MCCECalcDynPock(parm, S1, S2, S3, NULL, file, NULL) (mm l.461506)
mcce
  MCCECalcDynPock (pock_bound overload, mcce l.12159-12388): S3 shapes +0x50 = 0 (open) (l.12277-12286)
    FUN_1800125a0 -> FUN_180011710 -> FUN_1800124d0 -> FUN_18002b840: RG+0x218 = S3 with dir 0 (FUN_1800292c0, l.28116)
      = C+0x4c0 (mcce_engines.md §3 B.6)
  per region: FUN_18006fc70 plunge entries (mcce l.63421-63601), flag 0x8000 ->
    FUN_180074560(C, &E, &loopsLocal, ..)  (call l.63492; E = local_d8, the loops list is the local local_b0, not the
                                            caller's list as for Helix / Profile, l.63492 vs l.63514)
      FUN_1800752c0  pick the S3 chain K                       (l.66264-66377)
      FUN_180132200  remove self-intersection loops of K       (l.164690-164828)   NEW §1.3
        FUN_18012f3b0 (crossings, mode 0)                      (l.163223-163301)   ported: viewer/mcce_ctour.c isis_build
        FUN_180131740 (loop test)                              (l.164328-164346)   NEW
        FUN_180131240 (rebuild)                                (l.164180-164312)   NEW (pieces ported in mcce_ctour.c)
      FUN_180074940  closed loop or retrace                    (l.65960-66053)
        FUN_1801270c0 = direction from FUN_180126ac0           (l.158722-158729)   NEW §1.4
      MCCECalcOffset(1, C+0xa8, L, 0x105, 0, 1e-6, 1e-6)        (l.65898-65900)
      FUN_180074d50  clip by the tool-centre region            (l.66056-66261)
      RevSh for the cut direction, FUN_18007bc00 ramp          (l.65911-65919)
    no entry shape && flags & 0x8700 -> FUN_18007cb70 Profile  (l.63516-63519)
    FUN_18007c700 / FUN_180070b60 / FUN_1800707b0 / FUN_180071df0 (common tail, mcce_engines.md §1.4 / §1.8)
```

### 1.2 FUN_180074560 (mcce l.65827-65957) - the custom entry

```
clear E (param_2), clear loops (param_3)                                   65875-65890
if !FUN_1800752c0(C, &K): return                                            65891
FUN_180132200(1e-6, K[0])         // loop removal, §1.3                     65893
if |K| == 1:
   L = FUN_180074940(C, K)        // §1.5                                   65895
   if |L| == 1:
      O = MCCECalcOffset(1, C+0xa8, L, 0x105, 0.0, 1e-6, 1e-6)                 65897-65900
      if |O| > 1: erase O[0 .. |O|-2]  (only the LAST shape kept)               65902-65909
      if FUN_180074d50(C, O, -> loops):                                         65910
         want = (C+0x10 & 1) ? +1 : -1 ; if loops[0].dir (+0x50) != want: RevSh(loops[0])   65911-65918
         FUN_18007bc00(C, loops[0], -> E)    // ramp                                         65919
```
C+0xa8 = P+0xa0 = entity 0x1690 "Additional slot width" (dynamic.md table); C+0x10 = P+8 flags, bit 1 = climb
(LoadDynPockParm mm l.299612-299620: bit 1 set when op+0x14fc (op+0x56a for style 2) is 0).

### 1.3 FUN_180132200(tol = 1e-6, K) - remove the loops of a self-crossing chain (mcce l.164690-164828)

```
I = FUN_18012f3b0(K, mode 0)                                                164738
n = |I| (0x38-byte ISIS records)                                            164739
if n == 0: return (K unchanged)
S = empty int stack
for i = 0 .. n-2:                                                            164755-164787
   push i
   if FUN_180131740(I, S, -> k): erase S[k .. end]   (S keeps k entries)     164775-164784
out = FUN_180131240(0, tol, K, I, S)                                         164789-164790
if |out| != 0: K = out[0]  (CSh::operator=)                                  164791-164792
```
- **FUN_18012f3b0(K, list, mode 0)** (l.163223-163301): the crossings of K's entities with each other, every entity pair
  i < j with no wrap (mode 0 = neither the "next 4 entities" limit of mode 1 nor the stop-at-first of mode 2,
  FUN_18012f620 l.163304-163463); a crossing within 1e-6 along the chain of the shared joint is dropped (FUN_18012ff20).
  Each crossing gives two records (+0x10 entity, +0x18 t, +0x30 partner = the other record); then sorted along the chain
  (FUN_180130060 + comparator FUN_18012e7d0: entity, then t), duplicates removed (FUN_18012ed20), renumbered
  (FUN_18012e930). **Ported** as `isis_build(s, 0, out)` in viewer/mcce_ctour.c l.1335-1389 (static).
- **FUN_180131740(I, S, &k)** (l.164328-164346):
  ```
  k = |S| - 1
  target = I[(S[k] + 1) % n].partner          // +0x30 of the record after the top section's start
  while k >= 0 && S[k] != target: k--
  return k >= 0
  ```
  Reading: S holds the indices i of the kept sections I[i] -> I[i+1] (the chain between consecutive crossings along it).
  When the crossing I[i+1] has its partner p on the stack, the sections from p up to i+1 form a closed loop (I[p] and I[i+1]
  are the same point) and are dropped. The walk then goes on from I[i+1].
- **FUN_180131240(0, tol, K, I, S, out)** (l.164180-164312):
  ```
  new CSh R (0x98 bytes, zeroed); R+0x68 child list = copy of K's; R+0x54 = K+0x54                 164201-164277
  FUN_180146e20(K, 0, 0.0,           I[0].ent,   I[0].t,   R, 0)   // start -> first crossing       164278-164279
  for each j: FUN_180146e20(K, I[S[j]].ent, I[S[j]].t, I[S[j]+1].ent, I[S[j]+1].t, R, 0)         164281-164294
  FUN_180146e20(K, I[n-1].ent, I[n-1].t, |K|-1, 1.0, R, 0)         // last crossing -> end        164296-164302
  FUN_1800c7f00(0, tol, out)                                                                       164304
  if out still holds R: R+0x50 = 0  (open)                                                         164305-164309
  ```
  FUN_1800c7f00 (l.108015-108050): drops R when its box is under tol in both x and y (FUN_1801239f0 l.156732-156740), or
  when FUN_180126ac0(0.001) finds it closed (dir != 0) with |area| < tol^2; otherwise R stays with dir from FUN_180126ac0
  (bit 0x800 is not set in param_1 = 0). FUN_180146e20 with param_7 0 = `sec_append` (viewer/mcce_ctour.c l.1546-1583);
  FUN_1800c7f00 = `shape_kept` (l.1584-1592) - both static and ported, `shape_kept` takes its tolerance from St.
- When R is dropped, K is left as it was (the chain with its loops).

### 1.4 FUN_1801270c0(tol, sh) (mcce l.158722-158729)

`FUN_180126ac0(tol, sh, NULL, &dir); return dir` - the direction of FUN_180126ac0 (l.158542-158719):
walk the entities, sum the area terms (lines: (y1+y0)(x0-x1); arcs: FUN_1801270e0); if a joint gap (previous end to next
start, the first start against the last end) is larger than tol, stop: **dir = 0** (open); else dir = +1 if the sum > 0,
otherwise -1 (a zero sum gives -1). Ported as `sh_orient_t` (viewer/mcce_ctour.c l.920-941, static).
Detail of the DLL not in the port: an entity that is neither 'L' nor 'A' takes its start from +0x18 and does not move the
running end point (l.158629-158637, 158663-158677).

### 1.5 FUN_180074940(C, K, -> L) (mcce l.65960-66053) - closed vs open entry chain

```
S = start of K[0], E = end of K[0]       // 'L' e1/e2, 'A' c + r(cos, sin)(sa or sa+sw), else +0x18      65993-66027
if |S - E| >= 10 * C+0x118  or  C+0xa8 >= 1e-7:                                                     66028-66030
    L = copy of K[0] (FUN_18011f2e0); Retrace(L[0]) (FUN_18011d800: append the reversed entities
        in reverse order, +0x50 = -1, l.153632-153871)                                               66031-66032
else:
    L = copy of K[0] + 'L' E -> S (SetChnMinMax)                                                     66034-66048
    L[0].dir = FUN_1801270c0(2 * C+0x118, L[0])                                                       66049-66050
```
C+0x118 = P+0x110 = chain tolerance. So:
- **Open chain** (ends 10 x chain tolerance or more apart), **or any chain when an additional slot width is set**: the path is
  the chain there and back (a zero-area loop, dir -1).
- **Closed chain and no slot width**: the chain closed by a line from its end to its start (a zero-length line when the ends
  coincide; it is appended anyway), dir by its signed area at tolerance 2 x chain tol.

### 1.6 Offset 0x105 and the clip FUN_180074d50

- **MCCECalcOffset** (mcce l.7804-7960): flags 0x105 & 0xfff8ffff = 0x105 -> FUN_1800da810 (entity +0x70 links), then
  FUN_1800da1c0(0x105) (l.117939-118125): bit 4 UpdMinMaxSh; bit 0x20000 clear -> FUN_1800d99e0 (a shape whose entities all
  equal the first reduced to it); bit 1: the gap test is skipped (param_2 = (iStack_170 == 0) is true, l.7930-7931),
  FUN_18012c2b0(sh, 1e-4), FUN_18012c740(sh, 1e-10, 1e-10). Then:
  - |C+0xa8| < 1e-6 (no slot width): O = that cleaned copy, no offset (l.7957-7959).
  - otherwise the region offset by +C+0xa8 (one pass, FUN_1800da180 / FUN_1800d50d0 / FUN_1800d3b60, l.7932-7956).
- **FUN_180074d50(C, O, -> out)** (l.66056-66261): X = FUN_18015b2e0(0.001, O, C+0x340) (the pairwise boolean, used as
  MCCECalcPockIntersect's primitive; C+0x340 = current tool-centre region); split X into nest groups = runs of shapes with
  +0x54 bit 0 set (islands) followed by the first shape with it clear (the outer) (l.66118-66222); value =
  FUN_18010f0e0(group) (l.66224); keep the group with the strictly largest value (start -1.0); out = copy of that group's
  outer shape (FUN_18011f2e0, l.66233-66235). Returns out non-empty.

### 1.7 FUN_1800752c0(C, -> K) (mcce l.66264-66377) - which entry chain

For each S3 shape s of C+0x4c0 (list order): I = FUN_180134690(s, C+0x340) (crossings with the region, 0x50-byte records:
entity +0x14, t +0x18). For i = 0..|I| (i = |I| means the end: last entity, t = 1.0): if the section of s from
(entity 0, t 0.0) to point i is inside C+0x340 (FUN_1801130f0(.., 1e-5) == 2) add that section's length
(FUN_180149d80(s, 0, 0.0, ..)) to Lin. The shape with the largest Lin (> -1.0, strict, at least one inside section) is
copied to K (FUN_18011f2e0). Every region tests every S3 chain; a region where no chain has an inside prefix gets no
custom entry and falls back to Profile (flag 0x8000 is in 0x8700, l.63516-63519).

### 1.8 What goes to the toolpath (common tail, decoded before - mcce_engines.md §1.4-§1.8, §6.7.8)

- Ramp FUN_18007bc00 (l.69718-69986) along the loop from §1.6: H = max(0, top - depth + Z clearance), pitch = P+0x70
  (entity 0x1680) or tan(plunge angle P+0x68) x loop length with flag 0x2000, X = H/|pitch| + 1 laps, the start moved
  back so that the path ends at the loop start, z linear over the first X-1 laps, then one flat lap at the cut level.
- Direction: the loop is turned (RevSh) so that its dir is +1 with the climb bit (flags & 1), else -1 (§1.2). The direction
  the user chained the entry curve in is therefore not kept for the loop; for a closed chain the loop starts at the chain's
  start (after the boolean, the start is whatever FUN_18015b2e0 outputs: **NOT DECODED** which entity comes first).
- Short entry: length < P+0x1e0 (march step) -> FUN_18007c700 appends a spiral (or the entry is dropped).
- FUN_180070b60 removes the material swept; FUN_1800707b0 emits: from the last position L(last->last), L(last->S) with
  CeFlags 1; a plunge line S->S at the first entity's z with CeFlags 8 when that entity is longer than 1e-5; every entity
  with CeFlags 8.
- Feed: CeFlags 8 records take P+0xc0 (rec_feed, viewer/mcce_dyn.c l.1420-1427, FUN_18008a0a0 / FUN_18008a190) = entity
  0x1668 Ramp feed rate when entry feeds / speeds (entity 0x16bc) is on and > 1e-5, else the feed (LoadDynPockParm
  mm l.299787-299799). See §3.
- Flag 0x40000000 (entity 0x16bc) also runs FUN_180071df0 after the entry (mcce_engines.md §6.7.9).

### 1.9 Port checklist (P7)

| piece | exists in viewer/ | new | size (rough) |
|---|---|---|---|
| role-5 open / closed chains -> S3 bounds: ConvertChainsToPockBounds(F,F,T) (true lines / arcs, full circles split in two), reversed order, given as `s3` | `mcce_calc_dyn_pock(.., s3, n3, ..)` parameter and `C->s3` exist (mcce_dyn.c l.8952, 8968); `dyn_pock_run` already sets T3 dir 0 (l.8941); `hst_input_refused` refuses role 5 (cam2d_dyn.c l.36) | cam2d_dyn.c: build the list, lift the refusal for Dynamic Mill (style 0) | ~60 |
| flag 0x8000 cleared without S3 (FUN_18029cb90 dyn l.140-142) | flag set from 0x16bb (mcce_dyn.c l.1284) | the clear | 2 |
| FUN_1800752c0 | `isect1` (FUN_180134690), `sec_in_list` (FUN_1801130f0), `sec_len` (FUN_180149d80) in mcce_dyn.c l.564-600 | the loop | ~30 |
| FUN_180132200 / FUN_180131740 / FUN_180131240 | `isis_build`, `sec_append`, `shape_kept` (mcce_ctour.c, static, St-based tolerance) | stack walk + rebuild; expose or copy the three helpers | ~50 |
| FUN_180074940 + FUN_1801270c0 | `sh_retrace` (mcce_dyn.c l.224), `sh_orient_t` (mcce_ctour.c l.921) | closing line + test | ~25 |
| MCCECalcOffset 0x105 | one-pass offset (mcce_offset.inc) refuses clean-up bits 1 / 4; bit-1 / 4 / FUN_1800d99e0 pieces exist in mcce_ctour.c l.2567-2597 | d = 0: the cleaned copy (~15); d > 0: allow bits 1 / 4 in mcce_offset.inc | 15 + ? |
| FUN_180074d50 | `mcce_region_bool` ISECT = FUN_18015b2e0 (mcce_dyn.c l.1095-), `sl_area` (FUN_18010f0e0 reading, l.722) | grouping + pick | ~30 |
| direction + ramp + tail | `ramp_loop` (FUN_18007bc00), `short_entry_ext`, `entry_removal`, `entry_emit`, profile fallback (mcce_dyn.c l.8115-8140) | replace the 0x8000 refusal (l.8131-8134) | ~15 |

Total about 230 lines plus the offset clean-up bits. Risks (need an oracle, no guessing): FUN_18015b2e0 and MCCECalcOffset on a
**zero-area retraced loop** (open chain): see §5.

## 2. P8 - Center helix on point (entity 0x16be, kernel flag 0x100000)

### 2.1 The path of the point (writer of C+0x648 found)

```
mcmill
  PrepareChains: role-5 chains -> this+0x20 (mm l.470819)
    FUN_1802b8d50 = ReadStartHintPointFromChains_NoModify(this+0x20, this+0x38) (assert string; hst l.18218-18257,
        call mm l.470822-470824): hint = (-10000, -10000) (0xc0c3880000000000); the FIRST chain (list order, next = +0x20)
        whose first and last curve are the same entity of type 1 (point) -> hint = world_to_2d(its point, active view)
    ConvertChainsToPockBounds(this+0x20, tol, F, F, T) -> +0x338 (hst l.6170-6173): p3 false, so a point chain (length 0)
        is NOT dropped; chain_to_pock_bound -> break_and_append_ent writes one 'P' (0x50) record, point at +0x18
        (decomp/cs10_break_append.c l.180-191); build_pock_bound_info sets +0x48 = total length (mccore_pock.c l.2079-2098)
  -> S3 (as §1.1) -> CHST2DWorkItemDyn slot +0x78
  FUN_1802b7e80 PreprocessEntryChains(item, parm, S1, &S3) (dyn l.3611-3650, mm l.473829; call mm l.461502):
        every S3 bound with count (+0xc) == 1 and length (+0x48) == 0.0 is unlinked from S3 and appended at the END of S1
        (S1's tail found first; S3 order kept). Same test as FUN_1802ab2a0 (hst l.18282-18289).
  MCCECalcDynPock(parm, S1, S2, S3, ..) (mm l.461506)
mcce
  MCCECalcDynPock pock_bound overload (l.12159-12388):
    A = CopyPockBndsToShAr(S1), B = CopyPockBndsToShAr(S2), T = CopyPockBndsToShAr(S3)          l.12277-12279
    FUN_180012000(A, chn); FUN_180012000(B, chn)                                                  l.12289-12290
       (l.15444-15519): every 'P' entity of every shape is appended to chn (CVe<pock_chn>) and erased from its shape
       (l.15478-15500); a shape left with no entity is erased from the list (l.15502-15528)
    FUN_180090290(Der, A, B, -> M, AIR); FUN_1800125a0(Der, M, AIR, T, chn, ..)                  l.12291-12296
  FUN_18002b840(RG, pock, M, AIR, S3, chn) (l.28004-28199): RG+0x3b0 := chn entities (FUN_180015140 = clear + range copy,
       l.28069-28100, 17153-17164); an empty chn clears it.   RG+0x3b0 = C+0x298+0x3b0 = **C+0x648** (CVe<pock_chn>:
       entity array begin C+0x658, end C+0x660 - exactly what FUN_180077e70 reads)
  FUN_180078840 helix only (flag 0x100, l.68086-68104): flag 0x100000 && FUN_180077e70(C, -> c) ? centre c
       : FUN_180079050 (max-clearance medial point); then the helix loop FUN_1800788d0.
```
Why the displacement search missed it: the write goes through RG (C+0x298) with displacement 0x3b0 / 0x3c0 / 0x3c8, not
0x648. FUN_180012000 is also called at mcce l.1636-1637, 15797-15798, 79957-79958 (the other MCCECalcDynPock-family entry
points; not read here). C+0x648 is read only by FUN_180077e70 (mcce_disp648.txt), and FUN_180077e70 is called only from
FUN_180078840 (l.68097): **the point is used only by entry method 0 (Helix only) with 0x16be set**. With any other method
the point is still taken out of S1 (FUN_180012000 always runs) and is unused.

The pock_bound lists cross from CHST2DDynamic to the work item through files (FUN_1802a1580 -> FUN_1802b9670 writer,
FUN_1802a4430 reader, mm l.469593-469608, 461487-461495); the record format of that file is not read here. **Inference:**
the 'P' bound survives the round trip, since PreprocessEntryChains tests for exactly that shape (count 1, length 0).

### 2.2 FUN_180077e70(C, -> c) (mcce l.67772-67865) - the helix centre

```
if |C+0x648 entities| == 0: return 0                                     67817-67819
if !FUN_1801103a0(C+0x340, C+0x648, -> i, -> score): return 0           67820-67821
O = MCCECalcOffset(1, -C+0x98, C+0x340, 0x100, 0.0, 1e-6, 1e-6)          67822-67824   (C+0x98 = P+0x90 helix radius, entity 0x16c0)
p = point of entity i (+0x18 / +0x20)
if FUN_180112e80(O, 1e-5, p) == 2: c = p                                 67825-67839
else: c = nearest point of O to p (FUN_18013d010)                        67841-67849
return 1
```
If O is empty, FUN_18013d010 finds nothing and c keeps its initial value (0, 0) (local_48 / dStack_40 = 0.0, l.67812-67813;
port `sl_nearest` also answers (0, 0)). Then FUN_1800788d0 requires the full helix circle about c to lie inside C+0x340
(FUN_18007b130); if not, no helix, and FUN_18006fc70 falls back to Profile (0x100 is in 0x8700, l.63516-63519).

**FUN_1801103a0(list, pts, &i, &score)** (mcce l.146831-146916): best = -FLT_MAX (0xc7efffffe0000000); for each point k
in list order: in = FUN_180112a00(list, 1e-5, pt_k); d = distance from pt_k to its nearest point on the list
(FUN_18013d010); score = d, negated when in == 4 (outside); the strictly largest score wins (ties -> the earlier point).
So: the point deepest inside the tool-centre region; when none is inside, the outside point closest to it. Returns
i != -1 (always true for a non-empty list with finite distances).
**FUN_180112a00(list, tol, p)** (l.148133-148166): over the shapes in list order, PtInSh: on a boundary -> 1; inside a
shape with +0x54 bit 0 set (island) -> 4; inside one with it clear -> 2; none -> 4.

### 2.3 Several regions / several points

chn is one list for the whole run (copied into RG once, FUN_18002b840); every region's helix entry picks again from all
points with its own C+0x340 (§2.2). Points come in S1 order: S1's own 'P' entities first (none from mcmill as far as read),
then the moved S3 point bounds in S3 order (= entry chains reversed, hst l.5616-5633), then S2's.

### 2.4 Area Mill (style 1, CHST2DStandard) - the hint, not the point list

- CHST2DStandard vtable[1] = FUN_18029d3e0 (vt_hst2d.txt) takes only the base (no S3 argument). It passes base+0x78
  (= CHST2DProcess+0x38, the hint of §2.1, stored by FUN_1802ba330 mm l.475424-475438) as param_13 of FUN_1802b30f0
  (local_178, mm l.456092-456104; stack-argument order of the Ghidra call), which stores it in the new
  CHST2DWorkItemStd at +0x68 / +0x70 (mm l.470624-470625).
- CHST2DWorkItemStd vtable[1] FUN_1802a5ca0 passes item+0x68 as param_13 of FUN_1802a1670 (mm l.461752-461769), which
  copies it into hmmCoreAreaMillDat +0xc8 / +0xd0 (mm l.460112-460113) -> mccore run_mchutl_coreareamill (l.460117) ->
  T+0xe8 / +0xf0 -> macro parameters **LinkStartX / LinkStartY**, skipped when both are -10000 (formats/area_mill.md §2-§3,
  mckernel FUN_18006af68).
- So in Area Mill the point is a start hint for McHmm, independent of 0x16be (FUN_1802b8d50 runs whenever there are
  role-5 chains, mm l.470822). What McHmm does with LinkStartX / Y: **NOT DECODED** (McHmm.dll, area_mill.md §3).

### 2.5 Port checklist (P8)

| piece | exists in viewer/ | new | size |
|---|---|---|---|
| hint = first role-5 chain that is a single point (FUN_1802b8d50), else (-10000, -10000) | role 5 refused (cam2d_dyn.c l.36) | cam2d_dyn.c | ~15 |
| Dynamic: point bounds (one 'P' entity) appended at the end of S1, after the machining bounds, in S3 order | `bnds_to_sl` (mcce_dyn.c l.1557-1575) has no 'P' entity | McceBnd point entity, or pass the points as their own list | ~15 |
| FUN_180012000: 'P' entities of S1 then S2 -> chn, empty shapes erased | - | mcce_dyn.c, before `prep_*` in `dyn_pock_run` (l.8943) | ~15 |
| FUN_180077e70 + FUN_1801103a0 + FUN_180112a00 | `sl_offset` / ct_off (0x100 offset), `FUN_180112e80` (l.634), `sl_nearest` (FUN_18013d010, l.357), PtInSh | the three functions | ~50 |
| hook in `plunge_entry` (mcce_dyn.c l.8118-8119): flag 0x100000 && FUN_180077e70 -> centre, else max clearance | `max_clearance`, `helix_entry` | 3 lines | - |
| Area Mill: LinkStartX / Y = hint, unless both -10000 (area_mill.c l.119-120 says "-10000 always") | macro writer in viewer/area_mill.c | ~5 (+ the McHmm use: NOT DECODED) | - |

## 3. Entry feeds / speeds (entity 0x16bc) - what was met

- LoadDynPockParm FUN_1801af380 (mm l.299589-): op+0x1654 (entity 0x16bc) set -> flag 0x40000000 (l.299680-299682);
  P+0xc0 = op+0x1600 (entity 0x1668 Ramp feed rate) when 0x16bc and > 1e-5, else the feed op+0x310 (l.299787-299799).
  Ported (mcce_dyn.c l.1291, 1318; rec_feed l.1423: CeFlags 8 records). In the kernel, 0x40000000 also runs FUN_180071df0
  after the entry (mcce_engines.md §6.7.9; partly NOT DECODED, mcce_dyn.c l.8140) and is the air-dwell fallback of the
  micro lift (mcce_dyn.c l.8202).
- The optional third argument of FUN_1801af380 (l.299849-299868): [0] = op+0x11e0 (entity 0x1248 Back feedrate),
  [1] = op+0x1608 (entity 0x1670), [2] = op+0x1600 (entity 0x1668), [3] (int) = op+0x1630 (entity 0x1698),
  [4] = op+0x1748 (entity 0x17b0) for styles 0 / 3; with 0x16bc off, [1], [2], [3] = 0.
- CHST2DProcess::OutputMotionToBnci (mm l.468074-): FUN_1801af380(op, NULL, local_e8) (l.468269); local_520 = [3]
  (l.468296), local_510 = the op rpm; per motion record, when local_520 != 0 and != the op rpm, the record kind
  (local_458 from FUN_1802a8200) != 1 and the previous record's kind == 1, it writes NCI 4: `bnci_wr_4([1], op rpm)`
  (l.468490-468494); when kind == 1 follows a kind != 1 it writes `bnci_wr_marker(-10, pt)` (l.468486-468488).
  Kind 1, the labels and the -10 consumer: decoded in §3.1.
- Not the entry page: `prm_hem::OverrideFeedsAndSpeeds(op+0x1698)` (entity 0x1700; FUN_18029cb90 mm l.455777-455785 and
  l.455899-455903, FUN_1802a5760, OutputMotionToBnci l.468278-468293) replaces the op feed / rpm by op+0x16b8 /
  round(op+0x16c0) for the whole run and restores them after. **Inference** from the class name: the ISCAR HEM override
  (formats/dynamic_video_compare.md row "ISCAR HEM").

### 3.1 Entry spindle speed / feed in the NCI (decoded 2026-12-09)

New Ghidra dumps (gitignored, mccore.dll, project ~/mastercam-re/ghidra_core): `decomp/entryspd/core_wr_sof.c` (wr_sof
@1808ce6d0, cancel_q_1000 @1808c9b20), `decomp/entryspd/core_q1000.c` (FUN_1808cd860, wr_1000 @1808cd850, plunge_move
@18089ed00). Export addresses from `objdump -p mccore.dll` (ordinals 12662 / 9992 / 12640 / 11781).

**Labels (Entry Motion page, mcmillres dialog 3219).** `tools/pe_dialogs.py mcmillres.dll`: group 3219 "Entry feeds / speeds",
statics 3220 "Ramp feed rate", 3221 "Ramp spindle speed", 3222 "Dwell before cut spindle speed" beside edits 986 / 3212 / 3213.
Edit -> entity (formats/ui_fields_mcmill.tsv l.678-679, viewer/core_ui/cui_opfields.inc l.1083-1089, MapToDlg FUN_180169e40
mm l.253075): 986 = entity 0x1668 Ramp feed rate, **3212 = entity 0x1698 "Ramp spindle speed"** (int, cui_opfields type 4),
**3213 = entity 0x1670 "Dwell before cut spindle speed"** (real). So FUN_1801af380's third argument is [1] = Dwell before cut
(0x1670), [2] = Ramp feed rate (0x1668), [3] = Ramp spindle speed (0x1698).

**Record kind (+0x80 of the 0x88-byte motion record).** OutputMotionToBnci reads the records with FUN_1802a8200 (mm
l.463220-463273: copies 0x88 bytes from the buffer at +8, index +0x24c; refilled by FUN_18029d9c0 / FUN_1802a6760 l.462066-462086
from the stream at +0x120); local_458 = record +0x80, local_45c = +0x7c, local_460 = +0x78. For op 134 the records are written by
FUN_1802b8010 (dyn l.2997-; the "ProcessDynamicMillExt" of its assert, dyn l.3390) from each mcce record (MCCEReadDynPockEnt,
dyn l.3200: pock_chn + feed local_530):
- bVar18 = CeFlags & 1 (dyn l.3204), bVar12 = CeFlags & 8 (l.3205; CeFlags 8 = entry ramp, mcce_engines.md §4.3).
- bVar4 = true only on the record where the previous record had CeFlags 1 (or for the first record) and this one does not:
  FUN_1801afb60 (the plunge) is written and bVar4 set (l.3226-3241); bVar4 is cleared after every record (l.3413).
  bVar15 = the previous record's CeFlags & 1 (l.3432).
- kind (l.3242-3264): if bVar4 and CeFlags 8 -> latch on, **kind 1**; else if the latch is on: CeFlags 8 -> **kind 1**,
  otherwise latch off; then CeFlags 1 clear -> **kind 2**, set -> **kind 0**. The same kind goes on every line piece of an
  arc linearised by ApxArcWithLnSegs (l.3337).
- So **kind 1 = the entry**: the run of CeFlags-8 records that starts on the first feed record after a rapid / retract, up
  to the first record without CeFlags 8. Kind 0 = CeFlags-1 records (written G0: local_5c0 = kind != 0, mm l.468416),
  kind 2 = all other feed records. (ConvertBinaryNciToTranslateFormat FUN_18029f830 mm l.457650-, the other writer of this
  format, writes only kinds 0 and 2: l.457847, l.457895.)
- +0x7c: 1 = line, no own feed (mcce feed 0); 4 = line with its own feed at +0x00 (dyn l.3355-3381). OutputMotionToBnci uses
  the record's feed for +0x7c = 4 (mm l.468361) and the op feed otherwise (l.468366). With 0x16bc on, the entry records carry
  P+0xc0 = Ramp feed rate (§3, mcce_engines.md §4.3), so **the ramp feed reaches the NCI as the feed of each entry G1**.

**NCI 4 = dwell.** bnci_wr_4 @180090e30 (decomp/nciw/core_wr.c l.1463-1521): gcode 4, +4 cur_op, +0xc FUN_18007bc90(..),
**+0x18 = argument 1, +0x20 = argument 2**. The lathe NCI 4 (bnci_wr_l4, formats/lathe_nci_records.md l.93-96) has +0x18 = time in
seconds, +0x20 = spindle speed. OutputMotionToBnci's call `bnci_wr_4(local_e0 = [1], op rpm)` (mm l.468490-468494; op rpm =
local_5a0[0] = op+0x328 or the HEM override, l.468280-468295) therefore writes **+0x18 = Dwell before cut spindle speed
(entity 0x1670), +0x20 = the op spindle speed**. **Inference** (label + layout): a dwell of that many seconds at the cutting
rpm, i.e. the spindle comes back to the cutting speed after the entry. What mcpost does with mill NCI 4: **NOT DECODED**.

**Who consumes -10: FUN_180045770** (mm l.48854-49976 = decomp/mcmill_ctour.c l.5904-, the pass replay writer that
OutputMotionToBnci calls at the end, mm l.468576). For every record read from CNTRNCI.TMP (mm l.49151-49226):
`dynEntry = 0; if (gcode == -10 (0xfff6)) { dynEntry = 1; read the next record }` (mm l.49227-49232 = ctour l.6277-6281). The
-10 is never written on (bnci_convert_section FUN_180083560 would reject it: its switch has no -10, default = "unknown gcode",
decomp/mccore_bnci_nci.c l.1110-1158 / 1452-1459). **dynEntry is read in mccore bnci_wr_1002** (decomp/nciw/core_wr.c
l.7696-7705; also b11/core_b11.c l.235): 1002 +0x38 (spindle) = op+0x1630 (**entity 0x1698 Ramp spindle speed**) when opcode
0x86, op[0x11c0] == 0 (entity 0x1228 style 0 = Dynamic Mill, formats/hst2d_regions_decode.md l.25), dynEntry and op[0x1654]
(entity 0x16bc) are set; [opcode 0x84 with op[0x1654] == 1 and op[0x1682]: op+0x1510]; else op+0x328. +0x40 feed = op+0x310.
The 1002 comes from the pass's section-start block: at a pass's first record (bVar14, set at the 0xffa0 header, mm l.49137)
FUN_180045770 calls mccore wr_sof (mm l.49682) -> wr_1000(file, 0x3e9) (core_wr_sof.c l.50-51) -> wr_1000 sets the queue flag
DAT_18143d5be (core_q1000.c l.33-44) -> the next move: gr_lin_mill -> ct_lin_mill (decomp/nciw/core_grmill.c l.179;
core_ct_lin_mill.c l.24-56) -> FUN_1808cd860 -> **bnci_wr_sof(cur_op, point)** (core_q1000.c l.24-25, binary NCI) ->
bnci_wr_1002 (core_wr.c l.2706). The move is plunge_move / gr_lin_mill / gr_arc_mill in the same pass of the loop (mm
l.49684-49760), before the next read clears dynEntry. cancel_q_1000 (stay down at the same height, mm l.49724) clears the
queue: then no 1002 and no ramp speed.

**The NCI around an entry (Dynamic Mill style 0, 0x16bc on, Ramp spindle speed != 0 and != op rpm, pass type local_53a == 0).**
OutputMotionToBnci writes to CNTRNCI.TMP (mm l.468243-468296):
```
0xffa0 pass header (bnci_wr_ctour_marker, l.468476)   - at a pass start
-10 (bnci_wr_marker, at the first kind-1 record, l.468486-468488)
G1 ... (each kind-1 record: gr_lin_mill / gr_arc_mill at the record's feed = Ramp feed rate)
4  (+0x18 Dwell before cut, +0x20 op rpm)   - before the first non-kind-1 record after kind 1 (l.468490-468494)
G1 ... (cut, op feed or the record's own feed)
```
FUN_180045770 turns it into the final NCI: when the -10 / entry is the first thing of a pass:
`[markers] 1011 .. 20800, 1002 (S = Ramp spindle speed, F = op feed, first point) [plunge] G1 entry ... 4 (dwell, S = op rpm) G1 cut`.
An NCI 4 that is the first record of a pass is held (local_b28) until after the block / plunge (mm l.49236-49305, re-read
l.49151-49200).

**NOT DECODED / limits:**
- An entry that does **not** start a pass (kind 1 after a kind-0/2 record with no 0xffa0 header in between): the -10 is
  dropped and dynEntry set, but no wr_sof is queued for that record, so (as far as read) the ramp spindle speed is **not**
  written; only the NCI 4 afterwards. Whether FUN_180045770 queues a block on another path (look-ahead read mm l.49367 / ctour
  l.6417, the bVar14 branches l.49720-49760) was not traced record by record.
- The ASCII path of FUN_1808cd860 (output_binary_nci == 0: FUN_1808cd920) and write_prm_to_nci.
- The second bnci_wr_4 call (local_53a == 2, op[0x145d]: `bnci_wr_4(0, op+0x1458)`, mm l.468496-468499) - not the entry.
- What the post (mcpost nciread) does with a mid-op 1002 and NCI 4 (S word, G4 P): NOT DECODED.
- No corpus evidence: all 41 opcode-134 ops in <user-parts>/*.mcx-9 and the net corpus have entity 0x16bc = 0
  (scan 2026-12-09 with tools/mcam_ops.py; the TRIAGE_ops_detail.tsv 2D HST ops have moves=0 anyway).

## 4. Constants

| value | where | meaning |
|---|---|---|
| 1e-6 | FUN_180074560 l.65893 | FUN_180132200 tolerance (FUN_1800c7f00 drop test) |
| 0.001 | FUN_180126ac0 call in FUN_1800c7f00 l.108029 | closedness gap for the rebuilt chain |
| 10 x C+0x118 | FUN_180074940 l.66029 | open vs closed entry chain |
| 1e-7 | FUN_180074940 l.66030 | slot width "set" |
| 2 x C+0x118 | FUN_180074940 l.66049 | gap tolerance of the closed loop's direction |
| 0x105, 1e-6, 1e-6 | l.65898-65900 | entry loop offset flags / tolerances |
| 0.001 | FUN_180074d50 l.66117 | clip boolean tolerance |
| 1e-5 | FUN_1800752c0 l.66336 | inside test of the chain prefixes |
| -10000, -10000 | FUN_1802b8d50 hst l.18241-18242 (also the ctor, hst l.159-160) | no hint point |
| -FLT_MAX | FUN_1801103a0 l.146864-146865 | initial best score |
| 1e-5 | FUN_1801103a0, FUN_180077e70 | point-in-region tolerances |
| 0x100, 1e-6 | FUN_180077e70 l.67822-67824 | region shrunk by the helix radius |

## 5. NOT DECODED

- The behaviour of FUN_18015b2e0 (clip, §1.6) and of MCCECalcOffset 0x105 with d > 0 on a **retraced open chain**
  (a zero-area loop with dir -1): what Mastercam's custom entry looks like for an open chain follows from these and must be
  checked with the DLL (tools/tests/sobool_oracle.sh / off_oracle.sh) before porting; with no slot width the clip of the
  zero-area loop decides whether an open entry chain gives any entry at all.
- Which entity the clipped loop starts at (FUN_18015b2e0 output order) - the ramp starts there.
- The pock_bound file round trip (FUN_1802a1580 / FUN_1802b9670 / FUN_1802a4430) entity by entity; the 'P' survival is an
  inference (§2.1).
- FUN_180012000's other callers (mcce l.1636, 15797, 79957) - not needed for op 134.
- Area Mill: what McHmm does with LinkStartX / Y.
- Entry feeds / speeds: the limits listed at the end of §3.1; FUN_180071df0's leaves (mcce_engines.md §6.7.9).

## 6. Port status (branch hst-p578, 2026-12-09; all unverified - no Mastercam oracle yet)

- **P7 custom entry, closed entry chain without a slot width: PORTED.** mcce_ctour.c `mcce_remove_loops` (FUN_180132200, §1.3, with
  isis_build); mcce_dyn.c `entry_pick` (FUN_1800752c0), `custom_entry` (FUN_180074560: loop removal 1e-6, the closing line, the
  direction by gp_area_dir, MCCECalcOffset 0x105 through sl_offset_dllf, the clip FUN_18015b2e0 against C+0x340, the largest piece,
  the direction by climb, ramp_loop); fallback to Profile as before (plunge_entry, flags & 0x8700). cam2d_dyn.c passes the entry
  chains as S3 in chain order (points: count 1, length 0 -> C+0x648); PrepareChainsReview W2 (370) / W3 (371) / E4 (316).
  **Refused NOT DECODED:** an open entry chain (gap >= 10 x chain tol) or a slot width (the retrace FUN_180074940 and the 0x105 /
  clip of the zero-area loop, §5), a dir-0 chain, a clip with no outer piece; Area Mill entry chains; chains other than whole
  lines / arcs / one point.
- **P8 center helix on a point: PORTED** (helix only). mcce_dyn.c `helix_point_centre` (FUN_180077e70 + FUN_1801103a0 /
  FUN_180112a00): C+0x648 = the point entry chains; the region shrunk by the helix radius (0x100); the point when inside, else the
  nearest point of the shrunk region. The dialog's 3226 is live (cui_opdlg.c).
- **Entry spindle speed in the NCI (§3.1): PORTED for Dynamic Mill (style 0).** cam2d_dyn.c `hst_rec_kinds` (FUN_1802b8010's record
  kind) and Move.dent marks; nci_write.c: 1002 +0x38 = op +0x1630 when dynEntry (the -10 before a pass's first record, the op's first
  block or a region link's block), NCI 4 (op +0x1608, op rpm) before the first record after an entry when 0x1698 != 0 and != rpm.
  Checked by hand: `cam_cli PART nciw 1 OUT` on a custom-entry op with 0x16bc / 0x1698 = 5000 / 0x1670 = 1.5 (recpatch) gives 1002
  rpm 5000 and one NCI 4 (1.5, 10790) after the helix. **Left out (ND notes):** an entry that does not start a pass (its -10 / the
  dynEntry of FUN_180045770 without wr_sof), an NCI 4 that is a pass's first record, opcode 0x84. The air dwell FUN_180071df0 stays
  NOT DECODED, so 3219 (0x16bc) stays greyed and 3212 / 3213 with it (also greyed for the posted-NC F / S rule).
