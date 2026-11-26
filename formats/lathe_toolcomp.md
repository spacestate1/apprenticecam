# Lathe cutter compensation engine (class CLToolComp, LatheCC1..4.cpp): decode notes (2026-11-24)

Scope: the tool-nose-radius compensation shared by all Mastercam 2017 lathe toolpaths (mclathe.dll). Source dump
`decomp/mclathe_all.c` (local only). Addresses are mclathe image addresses. Labels: **decoded** = read in the dump;
**by use** = inferred from how a value is used; **NOT DECODED** = not read. No code was changed; nothing here is ported yet.
Companion docs: `formats/lathe.md` (5.3, 6.4: callers), `formats/mcce_ctour_offset.md` (the mccore offset engine that
`ccomp_pock` ends in), `formats/mcmill_2d_engines.md`.

## 0. One-paragraph summary

`lthcc0` is a thin wrapper: it stores the mode char and a hint point in the object and calls `LatheCutterComp0`. That
function offsets the contour (`ctour_rec` array, 1-based) by `|r| + min(stockX, stockZ)` to side 'L' or 'R' and then, if the
two stocks differ by more than tol, shifts the result a second time (`ShiftCtourInfo`) by the difference along one axis.
The offset is done by **two engines**, tried in an order that depends on the mode: (a) mccore `ccomp_pock_from_ctour` (the
generic pocket/contour offset, not in this dump) and (b) the lathe's own `OffsetCtourInfo` -> `OffsetLatheCtour` (per-element
offset + fillet corners + self-intersection removal, decoded below). Mode 'F' (finish) tries (a) first and falls back to (b)
only if (a) reports failure; every other mode tries (b) first and falls back to (a). `lthcc1` (back-side removal) and
`lthcc2_*` (tool-tip reference shift, rough/finish end adjusts) are separate passes the callers run around it.

## 1. Call graph (decoded)

```
lthcc0 0x1800bc0b0            (also sets this[0x50] = mode char, this+0x58 = hint p_2d)
 -> LatheCutterComp0 0x1800b74e0
     delete_ctour_coincident_pts(ctour, &n, 1e-12) ; n == 1 -> fail
     n == 2 && rec2 is an arc -> break_arcs_into_q (undone later: unbreak_ctour_arcs on the success path)
     set_min_fil_angle(op[0x56b]) -> minfil
     mode 'F':  ccomp_pock_from_ctour  --(flag 0 = failed)--> GetCutAngle? + OffsetCtourInfo
     other   :  GetCutAngle? + OffsetCtourInfo --(flag 0 = failed)--> ccomp_pock_from_ctour
     success -> unbreak arcs; if |stockX - stockZ| > tol: ShiftCtourInfo
 OffsetCtourInfo 0x1800b7b60 -> OffsetLatheCtour 0x1800b7ed0 (GetCtourDirStartEnd 0x1800b6a50, MakeExtraTrimLines 0x1800b7880,
     ofs_gt*, construct_fillet*, constr_ns_arc*, trim_cc_info 0x1800bc230, FUN_1800b73a0 = CArray<cc_rec>::InsertAt,
     FUN_1800b8db0 = RemoveAt)
   -> init_nxt_prv 0x1800bb710 -> loop { intersect_cc_info 0x1800bb860 (find_subloop 0x1800bb280, intersect_subloops 0x1800bba30
      (ints_on_gt2 0x1800b5150, trim_link_cc_info 0x1800bc3b0)) ; find_subloop } -> find_lowest_index 0x1800bb190
   -> SetLatheCtourInfo 0x1800b8eb0 (GetEntEndPoint 0x1800b72b0)
 ShiftCtourInfo 0x1800b9740 -> OffsetLatheCtour(dist 0) -> TranslateCtourInfo 0x1800b9ac0 (TranslateCtourInfoEnt 0x1800ba9d0)
     -> ShiftCloseGaps 0x1800b92d0 -> same loop-removal tail as OffsetCtourInfo
lthcc1 0x1800b5480 -> break_arcs_tool_a, test_if_backside 0x1800b64c0, make_subloops 0x1800b5890, find_inters_subloops 0x1800b4960
lthcc2_rough 0x1800b1060 -> AdjustRoughCtourStart 0x1800af300 / AdjustRoughCtourEnd 0x1800aeed0
lthcc2_finish 0x1800b03d0, lthcc2_groove_finish 0x1800b0840, lthcc2_groove_rough 0x1800b0e80 -> special_case 0x1800b11f0, move_ctour_pt
stock_to_leave_shift 0x1800b1340 ; RemoveLatheCtour{Undercut,BackPlunge,FrontPlunge}Angle 0x1800b2400 / 0x1800b13d0 / 0x1800b1880
```
`*` = mccore exports, not in this dump (section 9).

## 2. Data layouts

### 2.1 ctour_rec (0x60 bytes; array is 1-based: rec i at base + i*0x60, rec 1 = start point; slot 0 unused)
| off | meaning |
|---|---|
| +0x00 / +0x08 | end point x (= lathe Z), y (= lathe X). Rec 1: the start point. (decoded; move_ctour_pt adds a vector to it) |
| +0x10 / +0x18 | arc centre x, y (arcs only; move_ctour_pt also moves it for type 'A') |
| +0x20 | CW flag byte (arc direction; 0 = CCW; **by use**: OffsetLatheCtour tests `!= 0` as clockwise; SetLatheCtourInfo writes `sweep < 0`) |
| +0x21 | type 'L' (0x4c) or 'A' (0x41). Rec 1's type byte is 'L' (SetLatheCtourInfo writes it; lthcc0 asserts rec 1 is not 'A' when n > 1) |
| +0x28 (qword), +0x30 (double), +0x38 (qword/double) | per-record attributes carried through the offset unchanged; the +0x30 value is stored in cc_rec as `abs(1.0 - v)` for records made from an element (decoded: `OffsetLatheCtour`, `make_subloops`); meaning **NOT DECODED** (by use: a 0/1 style flag) |
| +0x40 .. +0x5f | read (copied into locals) but not used by the engine. NOT DECODED |
| +0x48 (byte) | SetLatheCtourInfo writes 0 for every arc it emits (decoded) |
Element i (i >= 2) is the segment from rec i-1's end point to rec i's end point; type/centre/CW are rec i's.

### 2.2 gt (0x38 bytes, a geometric element) and a_2d
- +0x00 type 'L' / 'A' (byte; 8 byte slot), +0x08 unused (copied only).
- Line: +0x10 start (x,y), +0x20 end (x,y), +0x30 double (set by `ofs_gt`, copied; NOT DECODED). Decoded from `GetEntEndPoint`.
- Arc (a_2d at gt+0x10, 0x28 bytes): +0x10 centre (x,y), +0x20 radius, +0x28 start angle (rad), +0x30 sweep (rad, signed, < 0 = CW).
  End point = centre + radius*(cos(a), sin(a)), a = start (flag 1) or start + sweep (flag 0). (decoded: `GetEntEndPoint`;
  note `GetEntEndPoint` flag 1 = START point, flag 0 = END point; `trim_*` / `compute_tv` use the same convention by use.)

### 2.3 cc_rec (0x70 bytes; CArray<cc_rec>, 1-based, entries 1..n; `FUN_1800b9150(arr,100,100)` = SetSize/SetGrowBy, the exact CArray fields are +8 data, +0x10 count)
| off | meaning |
|---|---|
| +0x00 .. +0x37 | gt (the offset element) |
| +0x38 int | nxt: index of the linked next element or -1 (init_nxt_prv sets it; trim_link_cc_info sets it) |
| +0x3c int | prv: index of the linked previous element or -1 |
| +0x40 short | scratch: 'visited' mark 0/1 in find_subloop / find_lowest_index; **also** the shift sign -1 / 0 / +1 written by TranslateCtourInfo and read by ShiftCloseGaps (the two uses never overlap in time) |
| +0x48 / +0x50 / +0x58 | copies of ctour rec +0x28 / +0x30 (as `abs(1-v)`) / +0x38; written back by SetLatheCtourInfo to rec +0x28 / +0x30 / +0x38 |
| +0x68 byte | TranslateCtourInfo stores the element type here (scratch) |
Append = `InsertAt(index = ++count, rec)`: the code indexes with the 1-based count, i.e. slot 0 is never used.

### 2.4 Fields of op / ltool_rec / this used here (decoded as used)
- op+0x568 (s16) compensation type: `cc_in_computer` true for {0, 2, 3} (mccore 0x18009de10: `(v & 0xfffc) == 0 && v != 1`); `cc_in_control` for 1..3.
  `lthcc2_*` do nothing unless `cc_in_computer`; `lthcc1` likewise.
- op+0x56a (u8) side: 0 -> 'L', 1 -> 'R' (LatheCutterComp0 param side, and OffsetCtourInfo sign -1 / +1).
- op+0x56b (u8) corner mode -> `set_min_fil_angle` (mccore 0x1802c8930, **decoded in decomp/mccore_cc.c**): 0 -> pi (3.141592653589793),
  1 -> 0.785398, else 0.01.
- op s16 at +0x08 (the `*(short*)(op+4)` index: operation type code): 0x3c rough, 0x47 / 0x48 / 0xca / 0xd2 rough-like, 0x3e / 0x44 / 0xd0 / 0xd4 finish-like, 0x3d / 0xd3 no cut angle,
  0xc9 indirect (op+0x11c0 = id of the real op), 0xe0 / 0xe1 use the rough angle argument; others assert (GetCutAngle).
- op+0x11c0 (s16) cut direction 0..3; op+0x11e8 (f64) rough angle (rad) for 0x3c / 0xd2 / 0xca; op+0x11f0 (f64) finish angle in DEGREES for 0x3e / 0x44 / 0xd0 / 0xd4;
  op+0x540 turret byte; op+0x6d0 op_view (WCS origin removal).
- ltool_rec (`lathe.md` 6.2): +0 orientation s16 (1..8), +8 nose radius, +0x10 / +0x18 width / height, +0x20 / +0x28 tool angles (rad), +0x30 / +0x38 tool centre vector,
  +0x40 / +0x48 front-edge vector, +0x50 / +0x58 back-edge vector, +0x60 front edge defined, +0x61 back edge defined. Orientation masks used below:
  `0xb4` = {2,4,5,7}, `0x14a` = {1,3,6,8}.
- this+0x50 char: mode ('C','F','G','P','R'); this+0x58: p_2d hint point (v_z = (0,0) in every non-groove caller; the groove-rough call passes a real point).
- Globals: `tol_exref` (the model tolerance, **value not read here**; used as `tol`), `nc_tol_exref` (NC tolerance), `v_z_exref` = (0,0) p_2d.

## 3. lthcc0 0x1800bc0b0 and LatheCutterComp0 0x1800b74e0

```
lthcc0(this, op, mode, ctour, long first (always 1), long* n, short* arcCount(out), double r, double stockX, double stockZ,
       u8 side, char (unused: not forwarded), char useCutAngle, char flag, double angle, p_2d& hint, char* ok_out)
LatheCutterComp0(this, op, mode, ctour, long* n, short* arcCount, double r, double stockX, double stockZ,
                 u8 side, char useCutAngle, char flag, double angle, char* ok_out)
```
Parameter meaning (by use): `r` signed tool nose radius (callers pass ltool_rec+8, or 0 for compensation-in-control; 'R' rough passes `*param_3`); `stockX/stockZ` stock
to leave in the two axes (lathe Y / X, Z); `side` 0 = left, 1 = right of the contour direction; `useCutAngle` (rough calls pass 1, finish calls 0) enables the
extra start/end rays; `flag` (rough: `0 < *count`, finish second call: `d > tol`) is OffsetCtourInfo's param_10 (see 4.1) ; `angle` = rough / absolute angle (rough passes
-this+0x108, i.e. -(absolute rough angle)); lthcc0 asserts (LatheCC4.cpp 0xb5b) if n > 1 and rec 1 is 'A'.
Also: lthcc0 swaps the TLS resource handle around the call (Ordinal_2165 + GetLatheResourceHandle); irrelevant to the maths.

LatheCutterComp0 steps (decoded):
1. `cside = 'R'` if side == 1 else `'L'`. `ok_out` is set by the engines (below).
2. `delete_ctour_coincident_pts(ctour, n, 1e-12)`. If n == 1: `*ok_out = 0`, return.
3. If n == 2 and rec 2 is an arc: `break_arcs_into_q(ctour, n)` (arcs split at quadrants) and remember `broke = true`.
4. `minfil = set_min_fil_angle(op[0x56b])`. `d = min(stockX, stockZ)`; (if stockX < stockZ d = stockX).
5. Mode 'F':
   a. `ccomp_pock_from_ctour(ctour, 1, n, |r| + d, cside, 1, minfil, ok_out)`.
   b. If `*ok_out != 0` goto 7.
   c. Else: `cutAng = 0; hasCut = useCutAngle ? GetCutAngle(op, ctour, n, angle, &cutAng) : 0`; call `OffsetCtourInfo(op, ctour, n, arcCount, r, stockX, stockZ, side, hasCut, 0 (flag forced 0), cutAng, angle, ok_out)`; `ok = *ok_out`.
6. Other modes: `hasCut` as above; `OffsetCtourInfo(..., hasCut, flag, cutAng, angle, ok_out)`; if `*ok_out != 0` goto 7; else `ccomp_pock_from_ctour(ctour, 1, n, |r| + d, cside, 1, minfil, ok_out)`; `ok = *ok_out`. If `ok == 0` return (failure, no shift, arcs stay broken).
7. If `broke`: `unbreak_ctour_arcs(ctour, n)`. If `|stockX - stockZ| > tol_exref` (strict): `ShiftCtourInfo(op, ctour, n, arcCount, stockX, stockZ, side, angle, ok_out)`.
   Note: in case 5b-success the `ok_out` stays 1 (ccomp_pock's own success flag, see 3.1).
Note the asymmetry: in 'F' mode OffsetCtourInfo gets `flag = 0` always.

### 3.1 ccomp_pock_from_ctour 0x1805d5e50 (mccore): contract expected by mclathe
Not in the lathe dump. **It IS decoded elsewhere in the repo**: `decomp/mccore_ccomp_pock.c` (wrapper) and `decomp/mccore_ccomp_pock2.c` (ccomp_pock), engine
notes `formats/mcce_ctour_offset.md` (MCCECalcContourOffset, partial port `viewer/mcce_ctour.c` verified against the DLL). What the wrapper does (read this session):
```
void ccomp_pock_from_ctour(ctour_rec* c, long first, long* n, double d, char side, char lookAhead, double minfilAngle, char* ok)
```
- `side` must be 'L' or 'R' and `|d| > 1e-12`, else `*ok = 1` and the contour is **left unchanged** (so a zero offset counts as success for the caller).
- Else `*ok = 0`; `ctour_to_pock_bound(c, first, *n, &bound)`; if `lookAhead` (= 1 from mclathe) uses `UseOldOffset(2)`; calls `ccomp_pock(bound, &out, d, side, minfilAngle, lookAhead, 0, 0)`.
  Only if it returns 0, `out` is non-null and has > 0 entities (`out+0xc` count): `*n = count + 1`, `pock_bound_to_ctour(out, c, first)` overwrites the contour from record 1, `*ok = 1`. Anything else: `*ok = 0`, contour unchanged.
- mclathe expectations: input = the ctour in lathe coordinates (x = Z, y = X) as a single open path; d >= 0 is the distance to the 'L' (left) or 'R' (right) of the travel
  direction; output = ONE open offset path in the same array, rec 1 = start; failure (`ok == 0`) must leave the array intact (OffsetCtourInfo / the caller then treats it as
  failure or falls back). The result for one line is the line moved d to its left/right (`lathe.md` 6.4, CORRELATED against a real NCI).
- `minfilAngle` (rad) is the `set_min_fil_angle` value (None pi, Sharp 0.785398, All 0.01). Which corners become arcs vs mitres inside ccomp_pock: see `mcce_ctour_offset.md` section 2
  (outside corner: mitre when `cos(turn) > cos(angle)`, else an arc of radius |e| about the vertex; inside corner: trim to the intersection).
- NOT DECODED here: ccomp_pock's behaviour that is not in `mcce_ctour_offset.md` (several-ring results, near-180 degree corners; see that file's section 5).

## 4. OffsetCtourInfo 0x1800b7b60 (lathe-specific offset + loop removal)

```
OffsetCtourInfo(this, op, ctour, long* n, short* arcCount, double r, double stockX, double stockZ, u8 side,
                char hasCut, char flag, double cutAngle, double roughAngle, char* ok)
```
Steps (decoded):
1. `*ok = 1`; `*arcCount = 0`; `minfil = set_min_fil_angle(op[0x56b])`; `cosMF = cos(minfil)`.
2. `sign = (side == 0) ? -1.0 : (side == 1) ? +1.0 : <return unchanged>`. (sign < 0 = left of the travel direction, sign > 0 = right: by use, the arc test in 5 says an arc is
   concave towards the offset side exactly when (CW and sign > 0) or (CCW and sign < 0).)
3. `dist = r`; if `r < 0`: `dist = -r`, `sign = -sign`. `dist += min(stockX, stockZ)`; if `dist < 0`: `dist = -dist`, `sign = -sign`.
4. `OffsetLatheCtour(op, ctour, n, ccArr, &n2, &startInserted, dist, sign, cosMF, hasCut, flag, cutAngle, roughAngle)`.
5. If `n2 == 0`: `*ok = 0`, return.
6. `init_nxt_prv(ccArr, n2)`. `limit = max(10000, n*n, n*1000)` (n = the ctour count). Loop (counter `it` from 0; at `it == limit` MCAssert 0x7e9 and `*ok = 0`, return):
   - `intersect_cc_info(ccArr, n2, &s, &e, &len, &closed)` with `s` starting at 1.
   - If `s == 1 && e == n2`: break (nothing to cut out).
   - If `len > bestLen`: `bestLen = len; bestStart = s`.
   - If `e >= n2` break. `find_subloop(ccArr, n2, e+1, &s2, &e2, &len, &closed, &found)`; if not found, or `(s2 == s && e2 == e)` (no progress): break; else `s = s2`.
7. `start = bestStart` (or the last `s` if none); `*ok = (start != 0)`. If `start != 0`: if `closed` (the byte that find_subloop wrote last): `find_lowest_index(ccArr, n2, start, &start)`; `SetLatheCtourInfo(ctour, n, arcCount, ccArr, start)`; `*ok = (*n > 1)`.
8. If `startInserted`: `delete_ctour_rec(ctour, n, 1)` (removes rec 1 = the extra start ray point, see 5.3).

### 4.1 flag (OffsetCtourInfo p10 / OffsetLatheCtour p11): by use
In OffsetLatheCtour it is `param_11`; the decompiled body never reads it (only `param_10` = hasCut and `param_12` / `param_13` are read). By use it is unused; confirm in the disassembly (NOT DECODED).

## 5. OffsetLatheCtour 0x1800b7ed0

```
OffsetLatheCtour(this, op, ctour, long* n, CArray<cc_rec>& out, long* outCount, char& startInserted,
                 double dist, double sign, double cosMF, char hasCut, char unused, double cutAngle, double roughAngle)
```
Output `out` = the sequence of offset elements (lines / arcs, fillet arcs between), `outCount` = number, `startInserted` = an extra ray record was put at ctour rec 1.

### 5.1 Local state (decoded)
`prevValid` (local_646) = a previous element exists; `prev` (local_118) = previous un-offset gt; `prevPt` = end point of the previous record (starts as rec 1);
`conc` (sVar11, s16) = "concave arc seen" down-counter, starts 0; `cornerFlag` (local_645) = a corner needs trimming; `filOk` (local_648).

### 5.2 Element loop `i = 2 .. n` (n re-read each pass from *n)
For each record i, with `P = prevPt`, `E = rec i end point`:
1. `conc = conc - 1` (s16; so `conc > 0` is only true during the iteration that set it to 2 and the next one).
2. Build the element `cur` (gt):
   - rec i type 'L': `cur = line(P -> E)`; valid.
   - rec i type 'A': `constr_ns_arc(P, E, centre = rec i +0x10, CW = rec i +0x20, nc_tol, &cur.a_2d, &valid)`. If not valid the element is skipped (prevPt = E, next i).
     If valid and `cur.radius < dist - tol` and `((cur.sweep < 0 && sign > 0) || (cur.sweep > 0 && sign < 0))` (an arc whose offset side is its inside and whose radius is smaller than the offset): `conc = 2`.
   - any other type: MCAssert (LatheCC4.cpp 0x1fc), return.
3. **Corner** between `prev` and `cur` (not executed in the special case below):
   - if `!prevValid`: `cornerFlag = 0`.
   - else if `dist >= tol`: `c = (conc > 0) ? cos(0.01) : cosMF`; `construct_fillet(prev, cur, vertex = prevPt, dist, sign, c, &fil, &filOk, &cornerFlag)`.
     If `filOk`: discard it (`filOk = 0`) when `fil.radius(+0x20) <= tol` or `|fil.sweep(+0x30)| >= 6.283184307179586`; otherwise append `fil` to `out` (with attributes of rec i, section 2.3).
   - else (`dist < tol`): `filOk = 0` (cornerFlag keeps its last value).
   - **special case**: `hasCut && i == 3 && startInserted`: instead of the corner, if `local_641` (5.3) then offset the second start line (`ofs_gt(line, dist, sign)`), append it, `trim_cc_info(out, count-1, count)`; then `cornerFlag = 1`.
4. Offset the element: `ofs_gt(cur, dist, sign, &ok)` (cur is copied first; **ofs_gt is not in this dump**: by use it moves the line sideways / changes the arc radius by dist to the side given by sign, and `ok = 0` when the element collapses).
   - **ok**: append (attributes of rec i). If `cornerFlag` and `count > 1`: `trim_cc_info(out, count-1, count)` (trim the previous element's end and this element's start to their intersection, 5.4). If the trim fails and one of (cur, prev) is a line and the other an arc and `conc < 1` and `cosMF - cos(0.01) < tol` (true for every set_min_fil_angle value): rebuild the corner as a fillet with `cos(0.01)` (all corners rolled): delete the just-appended element (`RemoveAt(count)`, count--), `construct_fillet(prev, cur, prevPt, dist, sign, cos(0.01), ...)`, append the fillet if `fil.radius >= tol`, then offset `cur` again and append it.
   - **not ok**: if `cur` is an arc and `filOk == 0` and `conc < 1` and `cosMF - cos(0.01) < tol`: `construct_fillet(... cos(0.01) ...)`; append if `fil.radius >= tol` else `filOk = 0`.
5. If the element was valid: `prevValid = 1`, `prev = cur` (un-offset), then `prevPt = E`.

### 5.3 Start / end rays (only when hasCut != 0), decoded
Before the loop: `GetCtourDirStartEnd(ctour, n, roughAngle, &startDown, &endUp)`, `MakeExtraTrimLines(ctour, n, dist, cutAngle, roughAngle, L1, L2, &hasL2, Lend, Lend2, &hasEnd2)`.
- `startDown` (6.1) true: `insert_ctour_rec(ctour, n, 1, 0)` (records shift up by one, rec 2 = old rec 1); rec 1 +0x21 = 'L'; rec 1 end point = L1.p0 (the far point, 1e6 behind the start); `startInserted = 1`.
  Order in the code: FIRST `local_641 = 1` if rec 2 (the first real element, tested BEFORE the insert) is an arc and `hasL2` and ((`sign < 0` and rec 2 CW == 0) or (`sign > 0` and rec 2 CW != 0)); THEN the insert, so after it the first real element is rec 3 (hence the `i == 3` special case in 5.2).
- `endUp` true and the last record is an arc and `hasEndSecond` and ((`sign > 0` and its CW != 0) or (`sign < 0` and its CW == 0)): `local_643 = 1`.
After the loop:
- if `local_643`: offset line `Lend2` (a short line `end -> end + d'`), append, `trim_cc_info(count-1, count)`.
- always: offset the end ray (`Lend`: `end -> end + (1e6,0) rotated by cutAngle`), append, `trim_cc_info(count-1, count)`, then `count = count - 1` (the ray itself is dropped; only its trimming effect stays).
- if `startInserted` and op type (`*(short*)(op+4)`) != 0x3c: `startInserted = 0`, `delete_ctour_rec(ctour, n, 1)`, `RemoveAt(out, 1)`, `outCount--` (for 0x3c the start ray stays in `out` and the caller deletes ctour rec 1 after SetLatheCtourInfo).

### 5.4 Helpers (decoded)
- **GetCtourDirStartEnd(ctour, n, a, &startDown, &endUp)**: `rotate_lctour(ctour, n, cos a, sin a)`; first segment (j = 1..n-2, rec j -> rec j+1) with length >= 2*tol: `startDown = (y[j+1] <= y[j] + tol)`; from the end (rec n-1 -> rec n, then backwards, while j >= 2) first segment with length >= 2*tol: `endUp = (y[j-1... prev] <= y[last] + tol)`, i.e. previous y <= this y + tol; both default 0; then `rotate_lctour(ctour, n, cos -a, sin -a)` back.
- **MakeExtraTrimLines(ctour, n, dist, cutAngle, rough, L1, L2, &has2, Le, Le2, &hasE2)** (lines are l_2d = p0 x,y then p1 x,y): `R = (1e6, 0)` rotated by `cutAngle + pi`; `L1 = (start + R) -> start` (start = rec 1). If `dist > tol`: `d' = (0, dist)` rotated by `-rough`; `L2 = (start + d') -> start`, `has2 = 1`; `Le2 = end -> end + d'` (end = rec n), `hasE2 = 1`. `Le = end -> end + (1e6, 0) rotated by cutAngle`. (cutAngle and rough are both rotated about the origin; start/end absolute.)
- **trim_cc_info(arr, i, j)** -> char: `TrimEnts(arr[i].gt, arr[j].gt, &ok)`; if ok write both back (gt only). `TrimEnts`: gets the end/start points of both (`get_ep` flags 0 = end of the first, 1 = start of the second); if both are lines and any endpoint pair (end of i or start of i with start / end of j) is within `tol` -> return (ok unchanged = nothing to do); else hint = midpoint of (end of i, start of j); `ints_gt(a, b, hint, tol, &p1, &p2, &ok)`; if ok: `TrimEnt(a, p1, 0, &ok)` and `TrimEnt(b, p1, 1, &ok)` (TrimEnt, ints_gt: mccore/lathe helpers not read: by use cut a's END and b's START at the intersection nearest the hint).
- **GetEntEndPoint / SetLatheCtourInfo**: see 7.

## 6. GetCutAngle 0x1800b6c50 (decoded)
`char GetCutAngle(this, op, ctour, long* n, double roughAngle, double* out)`: returns 1 and sets `*out` (the direction the tool travels, rad) or returns 0 with `*out = 0`.
Switch on op type `s = *(short*)(op+4)`:
- `0x3c, 0xd2, 0xca` base `a0 = op+0x11e8` ; `0x47, 0x48` base `a0 = 0`; (`0x3c/0x47/0x48/0xca/0xd2` share the rest). Direction `dir = op+0x11c0` (s16):
  - dir 0 or 1: `x1 = RemoveWCSOriginFromX(rec 1.x)`, `x2 = RemoveWCSOriginFromX(rec n.x)` (`is_turret_top(op[0x540])` is evaluated but both turret paths give the same result): `x1 < x2` -> `a0`; `x2 < x1` -> `a0 + pi`; equal -> return 0.
  - dir 2 or 3: `y1 = RemoveWCSOriginFromY(rec 1.y)`, `y2 = ... (rec n.y)`: `y1 < y2` -> `a0 + pi/2`; `y2 < y1` -> `a0 - pi/2`; equal -> return 0.
  - else MCAssert (LatheCC4.cpp 0xa1f), return 0.
  (comparisons are strict, no tolerance.)
- `0x3e, 0x44, 0xd0, 0xd4`: `P1 = RemoveWCSOriginFromPt(rec 1)`, `P2 = (rec n)`; `a = op+0x11f0 * 0.01745329251994329` (degrees!); rotate both about (0,0) by `-a`; `y1' < y2'` -> `a + pi/2`, `y2' < y1'` -> `a - pi/2`, else return 0.
- `0x3d, 0xd3`: return 0 (no cut angle).
- `0xc9`: loads the referenced op (op+0x11c0 = id) via `TpOpMgr` DatabaseRetrieve; if its type is 0xca or 0xce recurse with that op (else assert 0xa3e / 0xa36 / 0xa2e).
- `0xe0, 0xe1` (n > 1): rotate ctour by `-roughAngle`; `dx = (rec n.x > rec 1.x) ? +1 : -1`; rotate back; vector `(dx, 0)` rotated by `roughAngle`; `*out = atan2` normalised to [0, 2pi) (if the vector is shorter than 1e-6, 0); return 1.
- `0x42, 0xce, 0xd5, 0x3f, 0x40, 0x41, 0x43, 0xd6..0xdb, 0xe2` and the default: MCAssert, return 0.

## 7. Loop removal and result copy (decoded structure)

- **init_nxt_prv(arr, n)**: nxt = prv = -1 for 1..n; for i = 1..n-1: `if ents_adjacent(arr[i].gt, arr[i+1].gt) { arr[i].nxt = i+1; arr[i+1].prv = i }`. (`ents_adjacent` mccore: NOT DECODED; by use: the end of i touches the start of i+1 within a tolerance.)
- **find_subloop(arr, n, startIdx, &head, &tail, &len, &closedFlag, &endFlag)**: clears the +0x40 marks of 1..n; `closedFlag = endFlag = 0; len = 0`; if `startIdx < 1 || > n` -> 1. Phase 1: from startIdx: element type must be 'L'/'A' (else `len = 0; endFlag = 0; return`); mark; if `prv == -1` { endFlag = 1; next = idx } else { next = nxt; if nxt == -1: next = idx + 1 (> n -> 1) }; `len++`; repeat until endFlag or `next` is already marked. `head = next`. If endFlag == 0 (stopped on an already-marked element: a cycle): `tail = head; closedFlag = 1; endFlag = 1`; done. Else phase 2: clear marks, `len = 0`, from `head` walk nxt (mark, `nxt == -1` -> endFlag = 1 and stay, `len++`) until endFlag or a marked element; `tail = last`; `closedFlag = (endFlag == 0)` (ended on a cycle).
  So (head, tail, len, closed) describes one linked fragment of the offset chain.
- **intersect_cc_info(arr, n, &start, &end, &len, &closed)**: repeatedly `find_subloop` from `start`; a fragment that is closed -> return its (head, tail); an open fragment: look at the next fragment (`find_subloop` from `tail1 + 1`), if it is closed return it; if no progress or no next fragment -> `closed = 0`, `find_subloop(start)` and return; else `intersect_subloops(arr, &tail1, &head2, n, ...)` (join the two fragments) and repeat.
- **intersect_subloops(arr, &i, &j, n, &ok)**: for window pairs `(wi, wj)` in the order (10,10) (20,10) (10,20) (20,50) (50,20) (40,100) (100,40) (100,100) (n,n): a runs from `i` back along `prv` at most `wj` elements... (the code walks `a = i, prv...` for up to `local_180` steps and `b = j, nxt...` for up to `local_184`); for each pair skip when `a == b`, `a == nxt(b)`, `a == prv(b)`, `b == nxt(a)` or `b == prv(a)`; `ints_on_gt2(mode this[0x50], a, b, hint = (mode == 'G') ? this+0x58 : (0,0), nc_tol, &pts, &cnt, &found)` (all intersections lying on BOTH elements); first hit -> `trim_link_cc_info(arr, pt, a, b, n, &ok)`; on success `i = a; j = b`; return. After all windows, if `|i - j| == 1`: take unit tangents (`compute_tv`) of a at its end and b at its start; if `dot > 0.95` (nearly tangent, `ints_gt` with hint = midpoint of the two end points gives p1, p2): if `|p1 - p2| > tol` and p1 is on neither element, and one element is a line and the other an arc, use p2 when it lies on the arc; `trim_link_cc_info(arr, p, i, j, ...)`.
- **ints_on_gt2**: `ints_gt2` -> up to 1 (line-line) or 2 intersections; keeps those for which `pt_on_gt2` holds on both elements; `found = (kept > 0)`.
- **trim_link_cc_info(arr, p, i, j, maxIdx, &ok)**: requires `maxIdx >= i, j` (else assert 0x3f9, ok = 0); both types 'L'/'A' (else assert 0x405); `TrimEnt(arr[i].gt, p, 0 /*end*/)`, `TrimEnt(arr[j].gt, p, 1 /*start*/)`; on success write both gt back, `arr[i].nxt = j`, `arr[j].prv = i`.
- **find_lowest_index(arr, n, start, &low)**: if `0 < start <= n`: clear marks, `low = start`; walk nxt from `start` marking, `low = min(low, nxt)`, until `nxt == -1` or a marked element. (Used only when the chosen fragment is closed, to rotate the start to the lowest index.)
- **SetLatheCtourInfo(ctour, &n, short* arcs, arr, start)**: asserts (0x752) on null outputs; `ctour rec 1 +0x21 = 'L'`; rec 1 end point = start point of `arr[start]` (`GetEntEndPoint(..., 1)`); `*arcs = 0; *n = 1;` then for `k = start`, following `nxt` until `-1` or back to `start`: `*n += 1`; rec n gets: type = element type; end point = `GetEntEndPoint(gt, 0)`; attributes rec +0x28 / +0x30 / +0x38 = cc +0x48 / +0x50 / +0x58; for an arc: if `radius * |sweep| < nc_tol` or `|sweep| >= 6.2657` -> type 'L' (collapsed to a line); else `*arcs += 1`, rec +0x48 byte = 0, CW = `(sweep < 0)`, centre = gt+0x10.
  NOTE the walk uses `nxt`, so elements cut out by the loop removal are simply skipped.

## 8. ShiftCtourInfo 0x1800b9740 (second shift when stockX != stockZ)

```
ShiftCtourInfo(this, op, ctour, n, arcCount, double stockX, double stockZ, u8 side, double angle, char* ok)
```
Only called when `|stockX - stockZ| > tol` (strict). Decoded steps: `*ok = 1`; `delete_ctour_coincident_pts(ctour, n, 1e-12)`; `*arcCount = 0`; `cosMF = cos(set_min_fil_angle(op[0x56b]))`; `sign = side == 0 ? -1 : side == 1 ? +1 : return`; `diff = max(stockX, stockZ) - min(stockX, stockZ)`; if `diff > tol`: `axisZ = (stockZ < stockX)` (bool; param_3 of TranslateCtourInfo), `break_arcs_into_q(ctour, n)`, `OffsetLatheCtour(op, ctour, n, arr, &n2, &startIns, dist = 0, sign, cosMF, hasCut = 0, 0, 0.0, 0.0)` (offset by 0 = just convert the contour to cc_recs), then `TranslateCtourInfo(arr, n2, axisZ, diff, sign, angle)`, `ShiftCloseGaps(arr, &n2, sign)`, `init_nxt_prv`, the same loop-removal / `find_lowest_index` / `SetLatheCtourInfo` tail as OffsetCtourInfo (steps 6-8 of section 4, `ok = n > 1`).
`TranslateCtourInfo(arr, n, axisFlag, dist, sign, ...)` (read, partially understood): `axisFlag == 0` moves elements along **x** (= lathe Z), `1` along **y**; `axisFlag` other -> return. For each element (lines: ignored when shorter than 1e-5): normal `nrm = (sign*vy, -sign*vx) / |v|` (arcs: the chord vector); the element is moved by `dist * sgn(nrm component on the shift axis)` along the axis (`sgn(0) = 0`; x = `+1 if comp >= 0`), only when its normal has a component on that axis (|comp| > 1e-6 test; elements with `angle(nrm)` within 1e-6 of pi/2 or 3pi/2 (axis 0) / 0, pi, 2pi (axis 1) are NOT moved); `cc.+0x40 = sign` of the move (-1 / 0 / +1). A moved line is translated as a whole (`TranslateCtourInfoEnt(arr, i, vec, moveStart, moveEnd)`: lines move start / end per flags, arcs move the centre); runs of unmoved elements between moved ones are handled with only one end flag set and `trim_cc_info` is called between neighbours. The exact run bookkeeping (variables `local_158`, `local_164`, the tail after the loop with calls at ctour positions 1 / `n`) is **NOT DECODED in full**.
`ShiftCloseGaps(arr, &n, sign)` (decoded): for i = 1..n: only if `(mark[i] == -1 && mark[i+1] == +1)` or `(mark[i] == +1 && mark[i+1] == -1)` (neighbours moved in opposite directions): `ints_gt(e_i, e_{i+1}, hint (0,0), tol, ...)`; if they intersect and the point is on either element (`pt_on_gt2`) skip; else if `|get_angle_between_gt(e_i, e_{i+1}, sign)| < pi`: `p = end(e_i)`, `q = start(e_{i+1})`; if `|p - q| > tol` insert a connecting line `p -> q` at index i+1 (attributes 0), `n++`. If both |dx| and |dy| of the gap are >= tol the code asserts (LatheCC4.cpp 0x89a) and continues: gaps are expected to be axis-aligned.

## 9. lthcc1 0x1800b5480 (back-side removal, run before lthcc0 by the callers)

```
lthcc1(this, ctour, long* n, ltool_rec* tool, short compType (op+0x568), u8 side, char mode, double extra)
```
Decoded skeleton: returns at once unless `cc_in_computer(compType)` and `tool[0x60]` (front edge defined). `break_arcs_tool_a(ctour, n, tool+0x40 vector's angle)` and, if `tool[0x61]`, again with the back-edge vector `tool+0x50`. `d = rec n end - rec 1` ; `proj = d . (orientation < 5 ? tool+0x40 : tool+0x48 swapped)` (decompile: for `tool[0] < 5` the pair is (0, front.x) else (front.y, 0); the dot is `d.y * v1 + d.x * v0`); if `|proj| >= tol^2` then `reverse = proj < 0` else `reverse = (side != 1)`, inverted again when orientation in {2,4,5,7} (mask 0xb4); `reverse` -> `lreverse_ctour(ctour, n)`. `dirFlag` from side, `reverse` and the 0x14a mask. Per segment (j = 2..n) `test_if_backside(tool, rec j, rec j-1, dirFlag, &front_j, &back_j)` into a 2-byte-per-record table; if n == 2 and neither flag is set: only the re-reversal, free, return. Else `make_subloops(tool, ctour, n, table, mode, extra, &flagA, &reverseTail)`, `find_inters_subloops(ctour, n, table)`; if `flagA` the first record is dropped (records shifted down, n--); if `reverseTail` n--; the contour is re-reversed if it was reversed.
- **test_if_backside(tool, A, B, dirFlag, &frontHit, &backHit)** decoded: `v = dirFlag ? B - A : A - B` (components with |c| < tol zeroed); `c1 = v.y * tool[0x40] - v.x * tool[0x48]` (cross with the front-edge vector); if `|c1| >= 1e-12`: `frontHit = (c1 > 1e-12)`, inverted (`c1 <= 1e-12`) for orientation in {2,4,5,7}; else 0. If `tool[0x61] == 0` `backHit = 0` return. Else same with `tool+0x50 / +0x58` for `backHit`. If both set: if `tool angle +0x28 > pi/2` `frontHit = 0`; else compute `ang = atan2(v)` in [0, 2pi) (0 for a null vector) and clear `backHit` when the direction lies inside a per-orientation window built from `tool+0x20` (orientations 2..8, constants pi, 3pi/2, pi/2, 2pi - tol and `tool+0x20`; read: lines `LAB_1800b6702` ff.) : exact windows **not transcribed**.
- **make_subloops** (442 lines) and **find_inters_subloops** (178 lines, a state machine with states 0xb..0x17 / 0x1f..0x21 over the 2-byte table, calling `intersect_sub_loop` and shifting records) were READ ONLY in outline: for each record flagged back/front they `insert_line` and `move_ctour_pt` by the tool front (`tool+0x40`) or back (`tool+0x50`) edge vector, carry the +0x28..+0x38 attributes, and for mode 'R' handle the first record specially (`tool+0x68`/`+0x28` equal pi/2 within 1e-6). Full rules: **NOT DECODED**.

## 10. lthcc2_* and the end adjusts

All run only when `cc_in_computer(op+0x568)` and only act on the already offset contour.
- **move_ctour_pt(ctour, i, v)** (decoded, `CLChainAndCtour 0x180018d00`): `rec i end += v`; if rec i is an arc `rec i centre += v`.
- **special_case(ctour, n, P3, P4, idx, v, code)** (0x1800b11f0): `zero = (0,0)`. If `code != -1` and `|P3.x - P4.x| < tol` and `|P3.y - P4.y| < tol`: `move_ctour_pt(idx, code < 5 ? v : zero)`. Else if `|P3.y - P4.y| < tol` (horizontal segment): `move_ctour_pt(idx, zero)`. Else `move_ctour_pt(idx, v)` (the code picks `v` or a local copy of `v`: the same vector). So the zero vector is used only for a horizontal segment, or (code >= 5) a degenerate one.
- **lthcc2_finish(ctour, &n, short compType, double d, p_2d& v)** (0x1800b03d0): `w = -v` (negated). If n < 2 return. Save rec 1 and rec 2 end points. If element 2 is a line: `special_case(ctour, n, rec1, rec2, 1, w, -1)` (moves rec 1 by `w` unless the segment is horizontal... see special_case) else `move_ctour_pt(1, w)`. Last record: if it is a line: with `n == 2` special_case on the pair; else `seg = rec n - rec n-1`: if `|seg.y| >= tol`: if `|seg.x| >= tol` -> end moves by `w`; if `seg.y * w.y > 0` and `|seg.y| <= |w.y| + tol` the last record is DELETED (`delete_ctour_rec(n)`) then the new last is moved by `w`; else `|seg.y| < tol` branch symmetric on x with `w.x` (zero vector or `w`). Every middle record is moved by `w`. Finally, if the first segment (rec 1 -> rec 2) after the moves is nearly axis-parallel (`|d.x| < tol` or `|d.y| < tol`) and `dot(old first direction, new first direction) <= 0` (it flipped), rec 1 is deleted. Used with `v` = the tool-tip reference (ltool_rec +0x30 / +0x38 in the callers; the callers pass `v_z` or the tool centre p_2d: see lathe.md 6.4 "OutputOnePass moves the contour by -(ltool+0x30,+0x38)").
- **lthcc2_groove_finish(ctour, &n, compType, double d, double angle, p_2d& v)** (0x1800b0840): rotates the contour by `angle`, rotates `v` by the same, `w = -rotated v`; rec 1: if element 2 is a line and `|dy| >= tol` it is extended along its direction until its y moves by `d` (`x += (dy + d) * (dx / dy) - dx; y += d`) else moved by `w`/zero; last record and middle records as lthcc2_finish; (rest of the tail beyond the first 140 lines was not read). Rotation back is in the unread tail: **NOT DECODED (tail)**.
- **lthcc2_groove_rough(ctour, &n, compType, double d, ltool_rec* tool)** (0x1800b0e80): `w = -(tool+0x30, tool+0x38)`; rec 1 and rec n via `special_case(..., code = *(short*)tool)` when the first / last element is a line else `move_ctour_pt(w)`; middle records moved by `w`.
- **lthcc2_rough(ctour, &n, op, ltool_rec* tool, char dir, p_2d& limStart, p_2d& limEnd, char noStart, char noEnd)** (0x1800b1060): if `cc_in_computer`: if element 2 is a line and `noStart == 0`: `AdjustRoughCtourStart(limStart, ctour, rec1, rec2, op, tool, dir, 1)`; if the last element is a line and `noEnd == 0`: `AdjustRoughCtourEnd(limEnd, ctour, rec n, rec n-1, op, tool, dir, n)`.
- **AdjustRoughCtourStart(L, ctour, P3 = start, P4 = second point, op, tool, dir char, idx)** (decoded; `r = tool+8`, `tol = tol_exref`): extend the first segment backwards along its own direction up to a limit line, or push a degenerate one out by `r`. Cases by `dir`:
  - 'D' (limit on y): `dy = P3.y - P4.y`. If `|dy| >= tol`: return if `dy < tol`; `t = P3.y - r`; return if `L.y <= t + tol`; else `d = L.y - t`; `rec idx += ( (dy + d) * ((P3.x - P4.x) / dy) - (P3.x - P4.x),  d )`. If `|dy| < tol` (horizontal): `v = (r, 0)`, `v.x = -r` when `P3.x < P4.x`, `move_ctour_pt(idx, v)`.
  - 'U': `dy = P4.y - P3.y`; if `|dy| >= tol`: return if `dy < tol`; `t = P3.y + r`; return if `t - tol <= L.y`; `d = L.y - t` (negative), x shift uses `(P3.y - P4.y)`: `rec += ((P3.y-P4.y + d... ` same formula with `local_20 = P3.y - P4.y`: `(( (P3.y-P4.y) + L.y - t) * ((P3.x-P4.x)/(P3.y-P4.y)) - (P3.x - P4.x), L.y - t)`; horizontal case as 'D'.
  - 'L' (limit on x): `dx = P3.x - P4.x`; if `|dx| >= tol`: return if `dx < tol`; `t = P3.x - r`; return if `L.x <= t + tol`; `d = L.x - t`; `rec += (d, ((dx + d) * ((P3.y-P4.y)/dx)) - (P3.y - P4.y))` ... i.e. `(L.x - t, (L.x - t) * dy/dx)`. If `|dx| < tol` (vertical): `v = (0, r)`, `v.y = -r` when `P3.y < P4.y`.
  - 'R': `dx = P4.x - P3.x`; if `|dx| >= tol`: return if `dx < tol`; `t = P3.x + r`; return if `t - tol <= L.x`; same extension formula with `d = L.x - t`; vertical case as 'L'.
  - any other char: return. (`L` here is the first argument `param_1`; for 'D'/'U' its y is read (`+8`), for 'L'/'R' its x (`+0`).)
  Net effect: the first segment's start is extended along its direction until it reaches limit coordinate `L +- r` (so the nose just clears the limit), only if it is currently short of it by more than tol and only if it moves in the extending direction; a segment parallel to the limit is pushed by `r` along itself.
- **AdjustRoughCtourEnd(L, ctour, P3 = last point, P4 = previous point, op, tool, dir, idx)** (decoded): mirror of the above with the same extension formula but with prerequisites: `'D'`: `dy = P3.y - P4.y`, return if `dy < tol` (so the last segment must rise); also return when `atan2(dy, dx)` (`dx = P3.x - P4.x`) lies in (0, 0.001), (2pi - 0.001, 2pi) or (pi - 0.001, pi + 0.001) (nearly horizontal: the tolerance windows are 1e-3 wide, the literal constants are 3.1405926535897932 .. 3.142592653589793 and 6.282185307179586 .. 6.283185307179586); `t = P3.y - r`; extend only if `L.y > t + tol`: `rec += (((L.y + dy) - t) * (dx / dy) - dx, L.y - t)`. `'U'`: needs `P4.y - P3.y >= tol`, same angle windows, `t = P3.y + r`, extend only if `t - tol > L.y`. `'L'`: needs `dx = P3.x - P4.x >= tol`; angle windows near pi/2 (1.569796 .. 1.571796) and 3pi/2 (4.711389 .. 4.713389); `t = P3.x - r`; extend only if `L.x > t + tol`: `rec += (L.x - t, ((L.x + dx) - t) * (dy / dx) - dy)`. `'R'`: needs `P4.x - P3.x >= tol`, `t = P3.x + r`, extend only if `t - tol > L.x`. Horizontal / vertical degenerate segments are NOT pushed (unlike the Start version).
- **stock_to_leave_shift(ctour, &n, double a, double b, u8 s)** (decoded): if n >= 2: `ex = (rec n.x > rec 1.x) ? +1 : -1` (`<=` -> -1), `ey = (rec n.y > rec 1.y) ? +1 : -1`; `vec = (ex * b, ey * a)`? precisely `local_10 = ex * a`, `local_18 = ey * b`; if `s == 1` `local_10 = -local_10` else `local_18 = -local_18`; `xlate_lctour(ctour, n, (local_18, local_10))` (the p_2d built as (x = local_18, y = local_10)). So: x shift = `ey * b` (negated unless s == 1), y shift = `ex * a` (negated when s == 1).
- **RemoveLatheCtour{Undercut,BackPlunge,FrontPlunge}Angle** (0x1800b2400 / 0x1800b13d0 / 0x1800b1880; `(op, ltool_rec* tool, prm_lathe_plunge* prm, short dir, ctour, long* n)`; Front also takes `(double extra, char skip)` and reverses the contour around the call): these are NOT cutter-radius compensation: they clip a rough contour so the tool's clearance angles are respected. Decoded skeleton: gate (`prm[0x10]` flags: Undercut needs `(prm[0x10] & 0xfd) != 0`, Back / Front need `prm[0x10] != 0` (Back also `prm[0x11] == 0`, Front `skip == 0`)); `if is_ctour_negative(ctour, n, op+0x6d0)`: swap dir 0 <-> 1; `a1 = find_absolute_angle1(dir)` (dir 2 -> -pi/2, 3 -> +pi/2, 0 -> 0, else pi); rotate by `-a1`; `find_ctour_range` -> (xmax, xmin, ymax?, ...) ; if `xmax - xmin < 1e-12` rotate back, return; remember whether the end x is left of the start (`rec n.x <= rec 1.x && !=`); rotate back; `a2 = find_absolute_angle2(dir)` (dir 2 -> +pi/2, 3 -> -pi/2, 0 -> 0, else pi); an extra angle `e` is computed from `tool+0x20 / +0x28` (front / side clearance angles) and `prm+8` (plunge angle), clamped at 0 (Back: with the pi / pi/2 branches by orientation `tool[0]` against the 0x14a mask; Front same plus `extra`); `rotate(a2 +- e)`; `find_ctour_range`; if the contour still spans in y (`|rec1.y - ymin| >= tol` or `|rec n.y - ymin| >= tol`) call `remove_stock_undercuts_right_to_left` / `_left_to_right(1, ctour, n, flag)` (by which side), else replace the contour by the 2-record line (rec 2 = (rec n.x, rec 1.y), type 'L', n = 2); finally rotate back. The branch tables (which tool angle `+0x20` / `+0x28` and which sign for each orientation / direction) are transcribed only as far as listed; the per-orientation formulas: **NOT FULLY TRANSCRIBED** (read the three functions for the exact `e` expression). `remove_stock_undercuts_*` themselves: NOT DECODED here.

## 11. Callers (decoded argument patterns)

| caller (lines in dump) | mode | r | stockX / Z | side | useCutAngle | flag | angle |
|---|---|---|---|---|---|---|---|
| CompRough (`CLRoughTp`, ~357585) | 'R' | `*param_3` (tool r) | prm+0x38 / +0x40, or 0 / 0 when `this[0x120]` | op+0x56a | 1 | `0 < *count` (second call: 0) | `-this+0x108` |
| finish (~62552 / 71550 / 79842) | 'F' | tool r (`iVar*param_8 + param_11`), first 'F' call r with stock 0 / 0 then the stock call | 0 / 0, then param_9 / param_10 | param_14 / op+0x56a | 0 | 0 | 0 |
| groove (~91475, 91694, 86516) | 'G' / 'P' | `r` | prm+0x18 / +0x20 | 0 | 0 | 1 (once) | `pi/2 - a`, hint = real point |
| cut-off / face (~24714) | 'C' | param_4 | 0 / 0 | param_5 | 0 | 0 | 0 |
| face / others | 'F' / 'R' / 'G' | see source | | | | | |
(the double-call pattern in finish: first `lthcc0(r = tool r + something, stock 0, 0)`; second `lthcc0(r = 0, stockX, stockZ)` when a stock is negative, then `lthcc2_finish`.)

## 12. NOT DECODED / unread (checklist)

1. mccore: `ofs_gt` (element offset), `construct_fillet` (corner arc / mitre decision and its flag outputs `filOk`, `cornerFlag`), `ents_adjacent`, `ints_gt`, `compute_tv`, `TrimEnt`, `get_angle_between_gt`, `get_ep` (a copy of get_ep is in decomp/mccore_pock.c, flag convention not verified for lathe use), `constr_ns_arc` (decomp/mccore_filter.c, not read), `pt_on_gt2`, `ints_gt2`, `arc_endpoints`, `break_arcs_into_q`, `unbreak_ctour_arcs`, `delete_ctour_coincident_pts` (names and uses known).
2. `ccomp_pock_from_ctour` / `ccomp_pock`: wrapper contract above is decoded; ccomp_pock's full behaviour is only partly decoded (`mcce_ctour_offset.md`).
3. `flag` (OffsetCtourInfo p10) appears unused in OffsetLatheCtour: confirm in the disassembly.
4. In OffsetLatheCtour 5.3: the end-side test `local_643` reads the last record's type / CW (`param_2[n*0x60 + 0x21 / 0x20]`) after the loop; by use it is the last real element.
5. `ctour_rec +0x28/+0x30/+0x38/+0x40..+0x5f` meanings; `gt +0x30` for lines.
6. windows in `test_if_backside` (orientation 2..8 angle window constants), `make_subloops`, `find_inters_subloops`, `insert_line`, `intersect_sub_loop`, `remove_stock_undercuts_*`, `break_arcs_tool_a`.
7. `TranslateCtourInfo` run bookkeeping tail; `lthcc2_groove_finish` tail; `corner_break_ctour` (546 lines, not read); `RemoveLatheCtourPlunge` / `RemoveLatheCtourUndercut` (non-Angle versions); `apply_maximum_plunge_angle`.
8. Numeric value of `tol_exref` / `nc_tol_exref` (the model / NC tolerance: not read here; other repo notes use the tolerance constants of cam2d).
9. CArray<cc_rec> internals (`FUN_1800b9150` / `FUN_1800b6960` / `FUN_1800b6980`): treated as SetSize / ctor / dtor.
10. Whether `lthcc0` modes 'C' / 'G' / 'P' differ in the maths: only `this[0x50] == 0x47 ('G')` is tested (intersect_subloops hint point); everything else is mode-independent except the 'F' vs other engine order.

## 13. Recommended re-implementation order

1. `set_min_fil_angle`, `cc_in_computer`, element helpers (`GetEntEndPoint`, line / arc gt build from a ctour record with `constr_ns_arc` replaced by the closed-form arc from end points + centre + CW).
2. `LatheCutterComp0` skeleton + `ShiftCtourInfo` gate, with `ccomp_pock_from_ctour` substituted by the existing `viewer/mcce_ctour.c` (`mcce_contour_offset`, closed and open chains verified against the DLL) wrapped to the contract in 3.1 (ok = 1 with unchanged contour when `|d| <= 1e-12`; ok = 0 leaves the contour intact). For mode 'F' (every lathe finish) this alone reproduces the shipped behaviour in the cases where mccore succeeds, since `OffsetCtourInfo` is only the fallback.
3. `OffsetLatheCtour` for `hasCut = 0` (steps 2-5 of 5.2) with simple `ofs_gt` / `construct_fillet` implementations (needs the mccore ones decoded to be exact; the arithmetic of a line / arc offset and a vertex arc is standard) + `trim_cc_info` (line-line / line-arc / arc-arc intersection nearest the hint).
4. `init_nxt_prv` + `find_subloop` + `intersect_cc_info` + `trim_link_cc_info` + `find_lowest_index` + `SetLatheCtourInfo` (only needed when the offset self-intersects: skip at first, `nxt = i+1` chain).
5. `GetCutAngle`, `GetCtourDirStartEnd`, `MakeExtraTrimLines` and the 5.3 rays (rough passes).
6. `lthcc2_finish` / `special_case` (tool-tip reference shift), then `AdjustRoughCtourStart/End`.
7. `ShiftCtourInfo` (`TranslateCtourInfo`, `ShiftCloseGaps`) after finishing its decode; `lthcc1` last.

## 14. Simplest closed-form test (lines + arcs, one side, nose radius r)

Case A (mode 'F' path): ctour = polyline of lines only, no cut angle, `stockX == stockZ == s`, `d = |r| + s`:
- each line moves `d` to its left (side 0) / right (side 1) of its direction (lathe.md 6.4 correlation: (0.982, 0.8365)->(0.982, 0) moved +0.03125 in x for d = 0.03125);
- convex corner on the offset side (outside corner): with `minfil = 0.01` (op+0x56b >= 2, "All") an arc of radius `d` about the vertex joins the two offset lines (centre = the vertex, sweep = the turning angle; CCW / CW as the turn); with `minfil = pi` ("None", op+0x56b 0) and `cos(turn) > cos(minfil)` always true, a mitre (the two offset lines extended to their intersection); with 0.785398: arc when the turn exceeds 45 degrees, mitre otherwise (rule taken from `mcce_ctour_offset.md`, not re-verified in mclathe because `construct_fillet` is unread);
- concave corner: both offset lines trimmed at their intersection (distance from the vertex `d / cos(turn/2)` along the bisector).
Case B: a straight line + a tangent arc of radius R >= d: offset arc has radius R + d (arc centre on the other side) or R - d, concentric with the original (this is `ofs_gt`'s decoded use in 5.2: radius < dist - tol with CW/CCW vs sign => the "concave arc" counter `conc`).
Case C (closed-form for the end rays, mode 'R'): a single descending line with `hasCut = 1`: start ray direction `cutAngle + pi`, end ray `cutAngle`; offset result = the line moved by `d` with ends trimmed at the intersections with the offset rays (for a ray parallel to the line there is no intersection: `trim_cc_info` returns 0 and the rays are not used).
Check with the numbers of the millturn op 1 face line in lathe.md 6.4.

## 15. Summary: ready to port vs blocking
- **Ready (decoded fully enough to port from these notes)**: LatheCutterComp0 control flow, OffsetCtourInfo, the OffsetLatheCtour element loop and the start / end ray construction, GetCutAngle, GetCtourDirStartEnd, MakeExtraTrimLines, init_nxt_prv / find_subloop / intersect_cc_info / find_lowest_index / SetLatheCtourInfo / trim_link_cc_info (structure), ShiftCloseGaps, lthcc2_rough with AdjustRoughCtourStart / End, stock_to_leave_shift, set_min_fil_angle, move_ctour_pt.
- **Blocks exactness**: mccore `ofs_gt`, `construct_fillet`, `ents_adjacent`, `ints_gt` / `TrimEnt` (the geometric primitives; they are standard 2D line / arc offset, intersection and trimming but the tolerances and the filleting decision are in mccore); `ccomp_pock` full behaviour (mode 'F' primary engine) beyond `mcce_ctour_offset.md`; the unread `lthcc1` internals (`make_subloops`, `find_inters_subloops`, `test_if_backside` windows) and `TranslateCtourInfo` bookkeeping (needed only for stockX != stockZ, `lthcc1` only for tools with a back edge / compensation in computer).
