# Lathe cutter compensation engine (class CLToolComp, LatheCC1..4.cpp): decode notes (2026-11-24)

Scope: the tool-nose-radius compensation shared by all Mastercam 2017 lathe toolpaths (mclathe.dll). Source dump
`decomp/mclathe_all.c` (local only). Addresses are mclathe image addresses. Labels: **decoded** = read in the dump;
**by use** = inferred from how a value is used; **NOT DECODED** = not read. Ported 2026-11-27 for the Rough path: section 16 (viewer/lathe_toolcomp.c).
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
- **make_subloops** (442 lines) and **find_inters_subloops** (178 lines, a state machine with states 0xb..0x17 / 0x1f..0x21 over the 2-byte table, calling `intersect_sub_loop` and shifting records) were READ ONLY in outline: for each record flagged back/front they `insert_line` and `move_ctour_pt` by the tool front (`tool+0x40`) or back (`tool+0x50`) edge vector, carry the +0x28..+0x38 attributes, and for mode 'R' handle the first record specially (`tool+0x68`/`+0x28` equal pi/2 within 1e-6). Full rules: decoded 2026-11-28, section 17.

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
(2026-11-27: item 1 for the primitives listed in 16.1, item 3 (flag unused), item 7 TranslateCtourInfo and item 9 (SetSize(100) zero-fills) are closed: section 16.)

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

## 16. Rough path: decoded and ported 2026-11-27 (viewer/lathe_toolcomp.c, viewer/lathe_rough.c)

Labels as above: [D] read in code, [U] by use, [N] not decoded. New dumps (local only, `decomp/` is git-ignored): `decomp/mccore_lathecc.c` (mccore:
`compute_tv`, `construct_fillet`, `ents_adjacent`, `ofs_gt`, `get_ep`, `constr_ns_arc`, `compute_fillet_ep`, `l_offset`, `constr_arc_new`,
`FUN_18000f270`, `pt_on_gt`, `pt_on_gt_new`, `cc_in_computer`, `set_min_fil_angle`, `Equal`, `rotate_pt`, `dist_to_finite_line`, `pt_on_line2`,
`pt_on_line`) and `decomp/systypes_ints.c` (systypes.dll: `ints_gt` and its callees `l_ints_tol`, `la_ints_new`, `aa_ints_new`, `pt_on_arc`,
`pt_on_gt_tol`, `pt_on_line_tol`, `t_on_line_tol`, `l_hv_ints`, `arc_endpoints`). Command: `flock ~/mastercam-re/ghidra.lock analyzeHeadless
~/mastercam-re/ghidra_core mccore -process mccore.dll -noanalysis -readOnly -scriptPath tools/ghidra_scripts -postScript DumpDecomp.java OUT 'REGEX' 60 0`
(`ints_gt` is imported by mccore from SYSTYPES.DLL: project `~/mastercam-re/ghidra_systypes`). The JVM needs `ulimit -v 8000000` (4 GB is too
little for its address-space reservation) with `GHIDRA_HEADLESS_MAXMEM=2G`.

### 16.1 The mccore / systypes primitives (section 12 item 1 closed for these) [D]
- `ofs_gt 0x180169a90`: a line is moved by `d` towards the point `start + s (dy, -dx)` (`l_offset 0x1804b3980`: unit vector from the foot of the
  perpendicular `proj_pt_ln` [U: not dumped, used as its name says] to that point; nothing moved when `Equal` (tol) - a degenerate line); **ok = 1 for
  every line** (ofs_gt overwrites l_offset's flag). An arc: `r += d s`, negated for a CW arc (sweep < 0); ok = `r >= nc_tol`. So s = +1 is the right of
  the travel direction.
- `construct_fillet 0x180167bd0(g1, g2, P, d, s, cosLimit, fil, ok, corner)`: `t1` = g1's end tangent, `t2` = g2's start tangent (`compute_tv`); only
  when `cross(t1, t2) * s >= tol` (the turn goes away from the offset side, i.e. the corner is convex on that side): `dot(t1, t2) <= cosLimit` -> the arc
  about P from `P + d s (t1.y, -t1.x)` to `P + d s (t2.y, -t2.x)` (`compute_fillet_ep`), CW when s < 0 (`constr_ns_arc`, nc_tol), `ok = 1`; else
  `corner = 1`. **A concave corner gets neither** (ok = corner = 0): the two offsets are left overlapping and the loop removal (7) cuts them
  (intersect_subloops -> trim_link_cc_info). Section 14's "concave corner: trimmed at the intersection" happens there, not in the element loop.
- `compute_tv 0x180167ae0` (flag 0 = end, 1 = start; arcs `(-sin a, cos a)`, negated for CW, normalised); `get_ep 0x1804b3370` (flag 0 = end,
  1 = start); `constr_arc_new 0x1804b5830` (CCW from p1 to p2 about c - swapped for cw -, radius |start - c|, fails when the two radii differ by more
  than the tolerance argument; chord < tol: full circle; sweep normalised to (1e-8, 2 pi]); `constr_ns_arc 0x1804b5c00` (then for cw: start + sweep,
  -sweep); `ents_adjacent 0x180168170` (end of g1 / start of g2 within nc_tol in x and y); `ints_gt` (systypes 0x180001670: line-line one point -
  `l_ints_tol` with the axis-parallel cases `l_hv_ints` and the near-parallel midpoint rule -, line-arc / arc-arc two, the nearer to the hint first).
- `CLToolComp::TrimEnts 0x1800baf00`: two lines with a common end point (tol) are left alone **and the caller's flag stays uninitialised**
  (`trim_cc_info`'s local) [D]; the port reads it as 0 - only OffsetLatheCtour's line / arc retry reads that flag, and two lines never get there [U].

### 16.2 OffsetLatheCtour / GetCtourDirStartEnd details (5, 5.4) [D]
- `GetCtourDirStartEnd`: startDown is decided by the first element ending at rec 2 .. n-1 (never the last element) of length >= 2 tol; endUp by the
  first, from the end, of the elements ending at rec n .. 3 (never the first element). A one-element contour has neither.
- The end ray `Le` (end point -> + (1e6, 0) rotated by cutAngle) is appended, offset and trimmed **whatever endUp says** (endUp only gates the arc
  case `Le2`); then dropped. The start ray is inserted only with startDown. For Rough (opcode 0x3c) the start ray stays in `out` and OffsetCtourInfo
  deletes ctour rec 1 after SetLatheCtourInfo.
- 4.1 confirmed in the element loop: OffsetLatheCtour never reads its `flag` argument.

### 16.3 ShiftCtourInfo (8) - decoded in full [D]
`ShiftCtourInfo 0x1800b9740`: delete_ctour_coincident_pts (1e-12); sign by side; `diff = max - min` of the two stocks, nothing unless `diff > tol`;
`axis = stockZ < stockX` (1 = y = lathe X: the larger X stock is the extra shift); `break_arcs_into_q`; `OffsetLatheCtour(dist 0, hasCut 0)` (the
contour as elements, no fillets since dist < tol); `TranslateCtourInfo`; `ShiftCloseGaps`; the loop removal and `SetLatheCtourInfo` of 4 (without
OffsetCtourInfo's iteration limit). The arcs stay broken at the quadrants (no unbreak).
`TranslateCtourInfo 0x1800b9ac0(arr, n, axis, dist, sign, angle)`, with `v` the current move vector, `run` = the first element not yet moved (0 at the
start) and `next` = the element after the last moved one:
- per element i: a line of length >= 1e-5 whose normal `nr = (sign dy, -sign dx)` is not parallel to the other axis (for axis 0: angle(nr) within
  1e-6 of pi/2 or 1e-5 of 3 pi/2, or |nr.x| < 1e-5 with |nr.y| > 0.001; axis 1 the same about 0 / pi / 2 pi) and whose normalised component on the axis
  exceeds 1e-6 is **moved**: `v[axis] = sgn(component) dist`; every arc is moved by `sgn` of its chord normal's component (0 when it is 0). A moved
  element: `TranslateCtourInfoEnt(i, v, start, end)`, mark (+0x40) = sgn(v[axis]), and the pending run `run .. i-1` goes with the same `v`: element 1
  with its start kept, the run's first element (when > 1) moved whole and trimmed to the element before it (`trim_cc_info(k-1, k)`), the others moved
  whole; `run = next = i + 1`.
- after the loop, the elements `next .. n` go with the last `v` (element 1 start kept, element n end kept, the first of them trimmed to the one before);
  when nothing moved at all: all elements by `+dist` (angle 0 / 2 pi / pi/2 within 1e-5) or `-dist` (pi / 3 pi/2), else MCAssert 0x6f8.
- `TranslateCtourInfoEnt 0x1800ba9d0`: an arc's centre moves; a line's start / end move as asked, both when a partial move is asked but |v| exceeds the
  line's length.
`ShiftCloseGaps 0x1800b92d0`: for neighbours i, i+1 with marks (-1, +1) or (+1, -1): no change when `ints_gt` (hint (0, 0), tol) finds a point on one
of them (`pt_on_gt2`); else, when |`get_angle_between_gt(e_i, e_i+1, sign)`| < pi (0x1800bb550: the two END tangents' angle difference, signed by
`sign`, 0 when both are horizontal-ish) and the gap end(e_i) -> start(e_i+1) exceeds tol: a line is **inserted at i+1** (MCAssert 0x89a when the gap is
not axis-parallel; the port refuses that case). The inserted record's mark copies an unset stack slot [U: read as 0].
`break_arcs_into_q 0x180016760` (and `break_ctour_arcs_q 0x180016970`, the same code: 16 bytes before `build_lctour`): `reconstruct` (constr_arc_new,
nc_tol), `break_arc_q 0x180016500` (start, `k pi/2` for `k = floor(sa / (pi/2) + 1)` - skipped when within tol of the start -, then every pi/2 while
`ang - end <= -1e-6`, the end; reversed for CW; a point closer than nc_tol to its neighbour dropped: the first pair drops its second point, a later pair
its first), `filter_points 0x180017690` (nc_tol), the record replaced by copies with the piece end points. `BufferCutAlongEnt` uses
`constr_arc_new` + `break_arc_q` the same way on the world-frame arc.

### 16.4 The Rough callers (formats/lathe_rough_geometry.md 3.2, cc in the computer) [D]
- `CompPart`: `lthcc1(part, 'R', 0.0)` - ported as its identity test (`lathe_backside`, lathe_plunge_lthcc1.md 5.4): a flagged segment is refused.
- `CompBoundaries 0x1801fa550` (read again in full): `r = ltool +8` when `cc_in_computer`; the first / last element types of P are taken before the
  offset; K: `lthcc1(K, 'R', -1.0)` (identity test again); `lthcc0(P, 'R', r, prm +0x38, prm +0x40, side, -, 1, m > 0, -this+0x108)` and for K
  `(..., 0, 0, ...)`; `lthcc2_rough(P, this[0x112], rawStart, rawEnd, firstIsArc, lastIsArc)` (rawStart / rawEnd are only read); trims at
  `max(raw y, top) + r`; S translated by `(0, +-r)` (the sign table of 3.2 step 9); OptimizeCompInControl only for `cc_in_control` and op +0x56c.
- `WriteCutList 0x1801f6c60`: for `cc_in_computer` every cut-list point and the part contour are moved by `-(ltool +0x30, +0x38)` rotated into the cut
  frame (`rotate_pt` with this+0x170 / +0x178); the part is moved back after the pass.
- Not decoded (refused): `FindCutPoints`' cc-computer replacement of a 'C' (stock) cut end by the farthest raw-stock hit `'S'` (lathe_rough_passes.md 3.2,
  only reached with a stock chain whose cut ends on the stock).

### 16.5 Port and check
`viewer/lathe_toolcomp.c` ports sections 3 - 8 for modes other than 'F' (LatheCutterComp0 with OffsetCtourInfo, the loop removal 7 including
`intersect_subloops` / `ints_on_gt2` / `LineLineIntersect`, ShiftCtourInfo) and lthcc2_rough with AdjustRoughCtourStart / End (10). Refused (message):
mode 'F' (ccomp_pock_from_ctour first), OffsetCtourInfo failing (the ccomp_pock fallback), a one-arc contour (break / unbreak), GetCutAngle for other
opcodes, a non-axis-parallel ShiftCloseGaps gap. Since 2026-11-27 Rough with compensation off goes through the same lthcc0 (r = 0) instead of the
earlier ccomp_pock stand-in (`offset_ct`, removed); kept by user decision Q-LRC3 (2026-11-28).
Result (tools/tests/lathe_oracle.py, formats/lathe_oracle.md): lathe.mcam_8 ops 1 / 2 (stock 0.01 / 0.01) and millturn.mcam_8 op 2 (stock X 0.01 /
Z 0.005: ShiftCtourInfo) give the stored NCI's cut moves, max deviation 1e-12; their start / end-of-operation rapids are not made
(lathe_nci_records.md 4: `add_rapid_from_prev_pt` from the previous operation's end - decoded but not ported; `WriteHomePosPts` / `SendLToolHome` with
components - NOT DECODED).

## 17. lthcc1: make_subloops and its helpers - decoded and ported 2026-11-28 (viewer/lathe_toolcomp.c `ltc_lthcc1`)

Closes section 9 / 12 item 6 and formats/lathe_plunge_lthcc1.md 5.3 for the parts listed. Labels [D] / [U] / [N] as in 16.

### 17.1 lthcc1 0x1800b5480 [D] (corrections to 9 / lathe_plunge_lthcc1.md 5.1)
- The flag table is `calloc(4 n, 2)` (8 n bytes, 2 bytes per record, room for the records make_subloops adds): **[2 j] = back flag, [2 j + 1] = front
  flag** of the element ending at record j (`test_if_backside(.., &front, &back)` -> table[2 j + 1] = front, table[2 j] = back); record 1's pair is 0.
- With n < 2 the test loop is skipped and make_subloops runs at once. The identity case is n == 2 with both flags of element 2 at 0.
- After `make_subloops(tool, c, n, table, mode, extra, &flagA, &flagB)` and `find_inters_subloops(c, n, table)`: flagA -> records 2 .. n shift down by one
  (record 1 dropped), n - 1; flagB -> n - 1; then the re-reversal. (The variable that holds "reversed" is saved before make_subloops reuses its slot.)
- The side argument: bnci_lfinish passes the chain's side byte (OneChain +0x18), which it also copies to op +0x56a (l.64905 / 64919); CompPart
  (l.347359) and CompBoundaries (l.357591) pass op +0x56a; the stock copy K gets `extra = (prm +0 < 2) ? -1.0 : +1.0`.

### 17.2 break_arcs_tool_a 0x1800b4750 / break_arc_angles 0x1800b4580 / CheckAngleBetweenAngles 0x1800b3ef0 [D]
`theta = FUN_180015a70(edge vector)` (angle in [0, 2 pi), 0 for |v|^2 < 1e-12). Per arc record i: `reconstruct` (constr_arc_new, nc_tol: CCW a_2d);
`break_arc_angles(a, theta - pi/2, theta + pi/2, cw)`: points = start; `theta - pi/2` if `CheckAngleBetweenAngles` holds, else `theta + pi/2` if it holds;
end (start + sweep) - each through `insert_pt` (centre + r (cos, sin)), the list reversed for CW. `CheckAngleBetweenAngles(ang, arc, lo, hi, tl)`: ang
reduced while > hi, raised while < lo (2 pi steps), true when `tl < (ang - lo) r` and `tl < (hi - ang) r`; the call passes lo = start, hi = start +
sweep, tl = tol_exref (disassembly 0x1800b4603 .. 0x1800b463b: stack slots 0x20 / 0x28). Three points -> the record becomes two copies with the end
points pts[1], pts[2] (the second end recomputed from its angle). A failed reconstruct leaves the gt uninitialised [N]: refused.

### 17.3 insert_line 0x1800b4c30 [D]
`n += 1`; records m - 1 .. n - 1 move up by one **including record m - 1 itself** (the copy loop stops after `rec[m] = rec[m - 1]`), the table pairs
with them; `rec[m].type = 'L'`. So the new record m is a zero-length line at record m - 1's point (it keeps that record's centre / direction bytes).

### 17.4 make_subloops 0x1800b5890 [D] (transcribed in `make_subloops`, labels in the comments)
Loop `i = 1; do { j = i + 1; ... } while (i < n)` with the flags of element j (b, f), of j - 1 (pb, pf; only j >= 3) and j + 1 (nb, nf; only j < n), read
before any insert. `cur = b || f`, `prev`, `next` likewise; `S = !prev || (b != pb && f != pf)`.
- `cur && S` (a run starts): for modes 'F' / 'G' with j == 2: flagA = 1; mode 'R' with j == 2: `b14 = 1` when (table back(3) == 0 or |tool +0x68 -
  pi/2| >= 1e-6) and |tool +0x28 - pi/2| < 1e-6, or when back(3) != 0 and |tool +0x68 - pi/2| < 1e-6. `insert_line(j)`, record j moved by the back vector
  (tool +0x50) when back(j + 1) != 0 else the front vector (+0x40) (`move_ctour_pt`), table(j) = table(j + 1), i = j + 1; then, if prev, the end block.
- `!cur`: i = j; if prev the end block.
- end block at m = i (when `!cur || S`): `insert_line(m)`, record m - 1 moved by back / front by back(m - 1), record m 'L', i = m + 1.
- then for `cur`: if next: when (b && nb) or (f && nf) and i < n: record i moved (vector by back(i)); when b != nb and f != nf and i < n: `insert_line(i + 1)`,
  record i moved (vector by back(i + 1)), table(i) = table(i + 1), table(i + 1) = 0, i += 1. If i == n: a copy of record n appended ('L'); back(i) == 0 ->
  record i moved by the front vector and front(n) = 1, else by the back vector; i = n.
- (the attribute copies +0x28 / +0x30 / +0x38 between the records: not carried in the port, their meaning [N]; not geometry.)
Net effect: each run of flagged elements is translated by the tool's edge vector and joined to the unmoved contour by lines along that vector.
After the loop: `k` = the first element of length >= tol. Branch A when `tool +0x28 <= pi/2` or `>= pi` or back(k) == 0: the first flagged record k; if
`3 < n`, `k < n`, back(k) != 0: `insert_line(1)` (copies the unused record 0), record 1 = record 2 (the start) with type 'L', then moved by the back
edge across one axis: y +- back.y when extra == 1.0 or (extra != -1.0 and orientation > 4) (+ when tool +0x28 <= pi/2), else x: extra == -1.0: + when
+0x28 <= pi/2 else -; extra 0: + when +0x28 > pi/2 else -; flagA = 1. Otherwise flagA = 0 unless the mode is 'F' / 'G', and flagA = 1 when b14.
Branch B (+0x28 in (pi/2, pi) and back(k) != 0): `insert_line(1)` leaves record 1 a copy of the unused **record 0**, of which only one coordinate is then
set (from record k / 3): **[N] (refused)** - the caller's record 0 contents are not known.
Tail: `tool +0x20` in [0, pi/2) and front(n): a copy of record n appended, flags 0, with y (extra == 1.0, or extra != -1.0 and orientation > 4) or x set to
record n - 2's; flagB = 1. Else when (+0x20 <= -pi/2 or >= 0 or front(n) == 0): mode 'G': n > 3 and record n unflagged -> v = front(n - 1); other modes:
m = the last flagged record, n > 3, 1 < m < n -> v = front(m); v != 0: a copy of record n appended, flags 0, x += front.x (orientation < 5) or y +=
front.y; flagB = 1; else flagB = 0. Else (+0x20 in (-pi/2, 0) with front(n)): flagB = 1.

### 17.5 find_inters_subloops 0x1800b4960 / intersect_sub_loop 0x1800b4cc0 [D]
State: 0xb when front(2), else 0xc when back(2), else 0xd; `idx = 2 .. n` (n re-read in the loop test, cached for the `idx == n` tests and refreshed after
each cut). In 0xb / 0xc / 0xd (and idx != n): the run goes on while element idx + 1 is of the same kind (0xb: front, 0xc: back, 0xd: unflagged); when it
changes: i = idx, j = idx + 1, state 0x15 (idx + 1 front), 0x16 (back only) or 0x17 (unflagged). In 0x15 / 0x16 / 0x17 the run of that kind goes on likewise;
when it ends (or idx == n): k = idx, state + 10 and at once: `intersect_sub_loop(c, 2, i, j, k, &P, &a, &b, &found)`. Found: record a's point = P,
records a + 1 .. b - 1 deleted (n -= b - a - 1, the table with them), i = a, j = a + 1, idx = a. Not found: i = k, j = k + 1. Then state 0x15 / 0x16 /
0x17 by element idx + 1 when idx < n, else state - 10.
`intersect_sub_loop`: for b = j .. k (element b reconstructed), a = i, i - 1, .. down to lo = 2 (the test `a <= lo` comes before the decrement), skipping
a = b - 1 and b + 1: `ints_on_gt2(' ', element a, element b, v_z, nc_tol)`; the first point found is P; if P lies within tol of record
b and b < k, b += 1. (When ints_gt2 fails, ints_on_gt2 does not write its count: the stale count is read as 0 [U].)

### 17.6 test_if_backside 0x1800b64c0 [D]
As lathe_plunge_lthcc1.md 5.2 (re-read: the windows match; the default case covers orientation 1 and any other value: clear back when `a <= ang`).
`lreverse_ctour 0x180018a50` [D]: each record k < n takes record k + 1's type / CW / centre (an arc's CW inverted), record n becomes 'L', then the order is
reversed.

### 17.7 Check
`tools/tests/lathe_oracle.py`: millturn.mcam_8 op 4 (Finish, tool orientation 1 with both edges, a chain whose second arc lies behind the back edge)
now regenerates its stored NCI move for move (7 moves, max dev 9e-16): the run is moved by the back vector (-0.0602, -1.1496), the loop cut where the
moved run meets the offset arc. Every other local op unchanged (formats/lathe_oracle.md "2026-11-28"). Rough calls the same lthcc1 for the part and the
stock copy (no local Rough op has a flagged segment).

## 18. Finish (mode 'F') through lathe_toolcomp.c - 2026-11-28 [D]
Call path: `CLFinishTp::CutOneChain 0x180054340` -> `OffsetContour 0x180057d10` (l.62552 / 62574) -> `lthcc0 'F'` -> `LatheCutterComp0 0x1800b74e0`:
`ccomp_pock_from_ctour` first, `OffsetCtourInfo` (flag 0) only when it fails, then `unbreak_ctour_arcs` (a one-arc contour was split by
break_arcs_into_q) and `ShiftCtourInfo` for |stock X - stock Z| > tol. So the ported OffsetCtourInfo is Finish's **fallback**, not its engine; the
primary engine stays the mcce substitute (`lathe_finish.c fin_pock` -> `mcce_contour_offset`, passed to `ltc_lthcc0` as the `pock` callback).
OffsetContour [D]: `d = m * step + r` (m = N - k for step >= 0); one `lthcc0('F', d, stock X, stock Z, side)` when (stock X >= 0 or -stock X <= d) and
(stock Z >= 0 or -stock Z <= d); else `lthcc0('F', d, 0, 0, side)` then `lthcc0('F', 0, -stock X, -stock Z, side')` with side' = 0 for side 1, 1 for side
0 (another side: 0 without negating); then lthcc2_finish. Ported in lathe_finish.c; unequal and negative stocks are no longer refused (no stored op with
either: unverified). `unbreak_ctour_arcs 0x180019a60` [D]: records i, i + 1 both arcs with the same CW byte and centres within 1e-12: record i deleted.
