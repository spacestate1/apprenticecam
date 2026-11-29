# Lathe Rough (opcode 60): how one pass is made (decode of the undecoded part of lathe.md 5.6, 2026-11-24)

Read-only decode of `mclathe.dll` (decomp/mclathe_all.c, local only). Continues formats/lathe.md section 5 (call path 5.1, inputs 5.3, depths 5.4,
oracle numbers 5.5); the NCI move writers are in 6.5. Labels: **[D]** = read in the code, **[U]** = by use (inferred from how a value is used),
**[N]** = NOT DECODED / not read. Addresses are the `Name 0xaddr` of the dump. Nothing here was run against a sample: **the Lathe.mcam /
millturn.mcam samples are not on this machine** (no .mcam of the lathe ops under the repo or `/`; MEMORY: test drives not mounted), so the checks
in section 10 are against the numbers quoted in lathe.md 5.5, by rule, not by recomputation from the part.

Target case (all rules below are for it unless a branch is named): OD / ID rough (prm+0 = 0 / 1), one-way (prm+0x30 = 0, `this[0x90] = 0`),
no tilt (prm+0x2e0 = 0, `this[0x91] = 0`), equal steps + overlap, no semi finish / chip break / inspection / pinch turn, no cutting boundary
(prm+0x310 = 0), cutter comp in control (op+0x568 = 1) or off (4), part contour of lines and arcs, entry / exit vectors on (op+0x888 != 0).

Conventions: `tol` = the global `tol_exref`; `doc` = prm+8; `ov` = prm+0x18; the **cut frame** is the part contour rotated by -a (5.3), x along
the cut direction (sign `this+0x220`), y = the pass depth (NCI X, 5.3); buffers hold **world** points (rotated back by +a, `this+0x180/0x188` =
cos a / sin a; `this+0x170/0x178` = cos / sin of -a).

## 1 Records

| record | size | layout [D] |
|---|---|---|
| `l_inters_rec` (`add_inters 0x1801feea0`) | 0x20 | +0 x, +8 y, +0x10 type u8 ('P' part, 'C' stock, 'I' implied boundary), +0x14 i32 part ctour rec index, +0x18 i32 section number. **Only 'P' records get index and section** (section = `this+0x1c8` rec -> section map); 'C' / 'I' get 0 / 0. |
| section (`this+0xd8`, 0x40, 1-based, count `this+0xf8` = nSec) | 0x40 | +0 u8 rising flag (1 = rising, skipped by RoughArea), +8 min y, +0x10 max y, +0x18 / +0x20 end point (x, y), +0x28 u8 'P', +0x2c i32 ctour index, +0x30 i32 section no., +0x38 u8 done. (5.3) |
| `CutDepthsType` | 0x20 | +0 entry height E, +8 cut depth D, +0x10 exit height X, +0x18 critical flag; records 1..n (n = `local_e8`), one record per pass. |
| `CutListType` (buffer `this+0x198`, count `this+0x1b8`, `add_to_list 0x1801f7f40`) | 0x28 | +0 x, +8 y, +0x10 type u8, +0x14 i32 ctour idx, +0x18 i32 section, +0x1c u8 **along-contour flag**, +0x1e i16 gcode (always 1 here), +0x20 f64 (copied, unused). 1-based. |
| `RoughPassType` (`BufferPass` output) | 0x50 | +0 u8 'L' / 'A' / ('T' tool inspection, 'C' chip break), +2 u16 gcode, +8 end (x, y) **world**, +0x18 centre (x, y), +0x28 u8 CW, +0x2a i16 NCI flag word (= `this+0x1bc` at push time, then `this+0x1bc = 0`), +0x2c i16 cc gcode (0), +0x30 f64 feed. |
| horizontal-line list (`this+0x98` / count `this+0xc0`, built in RoughArea) | 8 | +0 u8 done, +4 i32 part ctour index i of a rec i (2..count) that is 'L', longer than tol, with |dy| <= tol. |

State flags (CLRoughTp, all u8): `0x1e9` pass reached the part end (set at the end of RoughOnePass when `cutEnd.type == 'P'` and the exit record's point is within
tol of the part's last point); `0x1ea` buffer holds a pass (zigzag use; one-way sets it to 1 after each written pass); `0x268` "start on the
part": entry / cut start is a 'P' point away from the part start -> **no start extension and `op+0x1370` is zeroed for the pass** (WriteCutList);
`0x269` "end on the part": no end extension (set by RoughOneSection to `section != nSec`, by RoughOnePass when the exit / cut end is a 'P' point
away from the part end, and at the end of RoughOnePass when `0x1e9 || prm+0x30 != 0 || prm+0x2b8 <= tol`); `0x26a` / `0x26b` multi-section
bridge (section 7); `0x1ba` zigzag only.

## 2 Driver state for one-way (RoughArea 0x1802016b0, RoughOneSection 0x180201ff0) [D]

- `this[0x218] = 0` at the start of every section (the "back pass" flag; one-way never sets it).
- Section 1: `this+0x228` (saved "section start" l_inters_rec) = part rec 1 point (type 'P', idx 1, section 1), `this[0x268] = 0`, and
  `sections[1].+0x10` (section 1's max y, at base+0x50) is overwritten with `this+200` (top). Section s > 1: `this+0x228` = end point of section s-1 (type, idx, section from that
  record) with its section field set to `sections[s-1].+0x30 + 1`, `this[0x268] = 1`, `this[0x519] = 0`.
- `this[0x269] = (s != nSec)`. `*next = s` then advanced to the next section with flag 0 (or nSec).
- Depths (5.4): `FindSectionCutDepths` -> records 1..n. **One-way + use overlap (prm+0x20 = 1): `add_cut_depths 0x1801fe700` stores E = X = Dprev + ov
  and D = the new depth, with Dprev = the previous record's depth and, for record 1, Dprev = the section top (= first critical depth = section max).**
  Use overlap off: E = Dprev, X = D. Hence for equal steps (levels L_0 = top, L_j = top - j * step, L_n = section min):
  `E_k = X_k = L_{k-1} + ov`, `D_k = L_k`.
- Loop k = 1..n: Esc aborts; one-way: `this+0x1f0` copy of the last cut-list item is taken only for zigzag use; then
  `RoughOnePass(k, n, E, D, 1e38, X, ...)` (p6 = 1e38 except cut method 2). Failure of RoughOnePass aborts the op.
- After each section (RoughArea): `this[0x26b] = 1`; `this+0x280` = `this+0x248` (previous buffered point); next non-rising section found; if one exists:
  `this+0x290 = this+0x270 = get_prev_pt` x, `this+0x298 = max(sections[prev].end y ... , prev y) + 0.25*doc`, `this[0x26a] = 1` (the bridge
  of section 7); one-way does **not** call `CLatheToolpath::RetractMove` (only the zigzag path does). After the last section: section 8.

## 3 RoughOnePass 0x1801f4720 for the target case

Parameters (names mine): k = pass index, n = number of depth records, E / D / X, s = section, part = p12 (count `*p13`), stock-C = p16 (count
`*p17`; the intersections' 'C' list, tool-centre stock), third = p14 / p15 (the raw stock, used only for 'S' lines and cc-computer branches), prm,
op. `find_inters_4_boundary(part, stock-C, y)` = the sorted list of 5.3 at height y (count `m`, records 1..m).

**The last record (k == n) is not a horizontal cut**: FindCutPoints is skipped (`cutFound = 1` with no points) and `make_cut_moves` is not called; the
pass is entry point -> contour following -> exit (the bottom level follows the part). **[D]** `if (k != n) {FindCutPoints...} else cutFound = 1`.

### 3.1 Entry
```
this[0x1b8] = 0 (buffer empty); *tilt_out = 0; entryFound = cutFound = exitFound = 0
inters = find_inters(E)
if (s == 1 && m >= 2 && inters[1].type != 'P'):  entry = inters[1]; entryFound = 1
else:
    filter_by_section_entr(inters, m, s, lastPass = (k == n), part, &entry, &entryFound)   // 4.2
    if (!entryFound && sections[s].maxY - tol < E && sections[s].maxY - tol < this+0x230 (= y of this+0x228)):
        entry = this+0x228; entryFound = 1
```
(`E` above everything -> `find_inters` returns only implied-boundary hits -> usually entryFound = 0 for pass 1.)

### 3.2 Cut points (k != n only)
`inters = find_inters(D); FindCutPoints(k, D, ...)` -> (cutStart, cutEnd, cutFound) (section 4). p6 < 1e38 (cut method 2) and the tilt branch
(`param_11`, prm+0x2e0) are skipped here. FindCutPoints always returns 1; `cutFound` carries the result.

### 3.3 Exit
```
exitFound = 0
if (|X - D| >= 1e-12 || k == n):
    inters = find_inters(X)
    if (s == 1 && m >= 2 && !(inters[1].type == 'P' && sections[1].rising == 0)):
        // s == 1, first hit is stock (or a part hit on a rising section 1):
        if (inters[1].type == 'P'):  exit = (m > 2 && |inters[2]-inters[1]| < tol) ? inters[3] : inters[2]   // m > 2 test only for the 'P' case
        else:                        exit = (m >= 3 && |inters[2]-inters[1]| < tol) ? inters[3] : inters[2]
        exitFound = 1
    else (general):
        if (m > 1 && inters[m].type != 'P' && sNonRising is the last: (sections[nSec].rising && s == nSec-1) || (!sections[nSec].rising && s == nSec)):
            exit = inters[m]; exitFound = 1                       // last hit is stock and s is the last non-rising section
        else:
            filter_by_section_retr(inters, m, s, &exit, &exitFound)   // 4.3
    if (k == n && |X - D| <= tol && (s != nSec || !exitFound || exit.type == 'P')):          // overlap off, last record
        exitFound = 1; exit = (sections[s].rising ? (s == 1 ? part rec 1 point 'P' : sections[s-1].end) : sections[s].end)
```
(The `exit = inters[3]` skip avoids a stock hit coinciding with the previous hit.) **[D]** lines 306-442; the `m > 2` and `m >= 3` forms are as read:
for `inters[1].type == 'P'` the test is `m > 2 && dist(inters[2], inters[1]) < tol -> inters[3]`, else `inters[2]`.

### 3.4 k == n consistency (one-way) [D]
```
if (k == n):
    if (entryFound && exitFound && |exit - entry| < 1e-12) entryFound = exitFound = 0
    if (!entryFound && exitFound && exit.type == 'P'):
        entry = (s == 1 ? (sections[1].rising ? none : sections[1].end) : sections[s-1].end); entryFound = !(none)
    if (!exitFound && entryFound && entry.type == 'P'):
        exitFound = 1; exit = (s == nSec ? sections[s].end : sections[s+1].end)
    if (!(entryFound && exitFound)) { entryFound = exitFound = 0 }       // the pass produces nothing (count stays < 2)
```
For k != n entry and exit are independent (entry is optional; `goto 0x1f5581` skips this block).

Worked reading of the last record [U, from the rules above] for an OD shaft, s == 1: E_n = X_n = L_{n-1} + ov; `inters[1]` is the stock edge (type 'C') -> entry = it; the exit is the wall point
(`inters[2]`, 'P'). 3.5a: `entry.type != 'P'` and `k == n` -> entry := part rec 1 (the section start); the stock hit at that height is added first, then the part start. 3.6: L = part rec 1 ('P', section 1), `secNext = 2`
= `exitSec` -> FINAL: the exit wall point is added with flag 1 = the part contour from rec 1 (the bottom flat) up the wall to X_n. So the pass at the bottom level is made by following the contour, not by a horizontal cut.
(`set_steps_between_depths` with equal steps adds exactly n records and `goto`s past its final `add_cut_depths(prev, bottom)`; that final record exists only for span <= doc and the non-equal remainder cases, 5.4.)

### 3.5 Building the cut list (k != n or k == n)
```
if (entryFound):
    if (cutFound) make_entry_moves(...)                                // 3.5a
    if (entry.type == 'P' && |part rec1 point - entry| > tol) this[0x268] = 1
if (cutFound):
    if (k != n) make_cut_moves: add_to_list(gcode 1, cutStart, type, idx, section, flag = (cutStart.idx > 0)); add_to_list(1, cutEnd, ..., flag 0)
    if (cutStart.type == 'P' && (!entryFound || |part rec1 - entry| > tol)) this[0x268] = 1
if (exitFound && cutFound) make_retract_moves(...)                    // 3.6 (skipped when no exit)
if (exitFound && exit.type == 'P' && |part last point - exit| >= tol) this[0x269] = 1
if (!exitFound && cutFound && cutEnd.type == 'P' && |part last point - exit record| >= tol) this[0x269] = 1   // the code tests the exit record, which is the zero-initialised (0, 0) here: a quirk, read as is
```
`flag = (idx > 0)` is 0 for 'C' / 'I' starts (idx 0), 1 for a 'P' start.

**3.5a `make_entry_moves 0x1801f8990`, one-way [D]:**
```
if (entry.type == 'P' || (cutStart.type != 'P' && k != n)):  goto bdf
else:   // entry is stock / implied and the cut starts on the part (or last pass)
    entry = this+0x228 (section start rec)
    if (s == 1):
        h = find_inters(entry.y); if (m >= 1 && h[1].type != 'P' && |entry - h[1]| > tol && |entry.y - top(this+200)| > tol):
            add_to_list(1, h[1], its type/idx/section, 0)         // first the stock hit at the section-start height
        add_to_list(1, entry (section start), its type, idx, section, 0); return
bdf: if (entry.type == 'P') add_to_list(1, entry, 'P', idx, section, flag 0)      // an entry on the part is the first buffer point
     else add nothing
```
So the common case (entry = stock 'C' hit) adds nothing; the first buffer point is the cut start.

### 3.6 `make_retract_moves 0x1801f8d90` (the contour following up to the exit), one-way [D]
Inputs: `L` = the last cut-list element at each step, `exit` (found, p_exit), `tailFlag = exitFound` (the `flag` of the points it adds), `zeroY = 0.0`.
```
if (k < n && cutEnd.type != 'P'):                      // the cut goes stock to stock: no climb
    if (s == 1) { exit.x = cutEnd.x; exit.y = cutEnd.y + 0.0; add_to_list(1, exit, exit.type, exit.idx, exit.section, tailFlag) }   // a duplicate point, dropped later
    return OK
exitOnPart = (exit.type == 'P'); exitSec = exitOnPart ? exit.section : 0
loop:
    if (L.type == 'P'):  secNext = (!sections[L.section].rising && L.section < nSec) ? L.section + 1 : L.section; onPart = 1
    else:                secNext = 0; onPart = 0
    if (!exitOnPart):
        if (L.type == 'P'):
            if (L.section == nSec):  add_to_list(1, sections[secNext].end, its type/idx/section, flag 1); added = 1; goto FINAL
            goto CLIMB
        goto FINAL
    if (!(onPart && secNext < exitSec)) goto FINAL
CLIMB:
    add_to_list(1, sections[secNext].end, type, idx, section, flag 1); added = 1      // follow the part contour to the end of that section
    if (sections[secNext].done) return OK                                            // no FINAL
    if (!((sections[nSec].rising && s < nSec-1) || (!sections[nSec].rising && s < nSec))) goto FINAL
    y = sections[secNext].end.y;  I = find_inters(part, stock-C, y)  (count c)
    if ((sections[nSec].rising && secNext+2 == nSec) || (!sections[nSec].rising && secNext+1 == nSec)):
        found = (c >= 1); rec = I[c]                                                 // the next section is the last: its last hit
    else:
        filter_by_section_retr(I, c, secNext, &rec, &found)                          // 4.3
    if (found && rec.type == 'C' && !(zigzag && back)):                              // a stock hit: use the far stock hit on the raw stock
        J = find_ctour_hline_inters(third, y, 'S')  (count n2);  if (n2 == 0) found = 0
        else b = L(last buffered, = the section end just added):
             replace rec by J[n2] iff  (b.x < rec.x ? b.x <= J[n2].x : (b.x >= J[n2].x || b.x == rec.x))    // [U] "J is on the same side of b as rec"
    if (found):
        added = 1; add_to_list(1, rec, rec.type, rec.idx, rec.section, flag 0); retrFromList = 1       // a straight move, not along the contour
        sections[secNext].done = 1
        for j = secNext+1 .. nSec: if |sections[j].end.y - sections[secNext].end.y| < tol and sections[j].end.x lies between
                                        sections[secNext].end.x and rec.x (+- tol): sections[j].done = 1
        continue loop                                                                // L is now rec
    // not found
    if (!exitOnPart && c > 0 && I[c].type != 'P'):  retrFromList = 1; add_to_list(1, I[c], type, idx, section, 0); added = 0
    goto FINAL
FINAL:
    if (!exitOnPart):
        if (k == n && onPart):  add_to_list(1, sections[secNext].end, ..., flag 1); added = 1       // last record: follow the part to the section end
        else if (L.type == 'P' && (!added || k == n)): added = 0
        else: added = 1; exit.x = L.x; exit.y = L.y + 0.0; add_to_list(1, exit, exit.type, exit.idx, exit.section, tailFlag)   // duplicate, dropped later
    else:                                                                                           // exit on the part
        added = 1; add_to_list(1, exit, 'P', exit.idx, exit.section, tailFlag)     // flag 1 when exitFound: BufferCutAlongCtour climbs the contour to it
    if (retrFromList && added && count > 1 && buf[count-1].y > buf[count].y) count--    // drop a final point lower than the one before
    return OK
```
Reading notes: `tailFlag` is 1 for every call from RoughOnePass (it is `exitFound`, which is true here). The `FINAL` "exit on the part" point is therefore **flagged
along-contour**: the move from the previous buffer point to it is the part contour between ctour indices (section 5.2). Zigzag-only parts of the
function (`this[0x218]`, `*param_10`, `param_13` copy) are not part of the one-way flow.

**Pass 1 / the "clip" of lathe.md 5.5 [U]:** X_1 = top + ov lies above the section top, so `find_inters(X_1)` has no part hit on the wall: `exit`
(for s == 1: `inters[2]` = the far stock hit, type 'C') is not on the part -> `CLIMB` adds the end vertex of the rising section (the wall top, the
`sections[].+0x18` point) and then, via the retr filter / stock hit, a straight move at that height to the stock edge. So the "stops at the stock
top, not top + 0.01" of 5.5 is this section-end vertex (the wall's top, equal to the stock top in Lathe 1 / Lathe 2 / mt 2 / mt 7 as quoted). Whether
the extra move to the stock edge exists in those NCI files cannot be checked here (no sample). For passes k >= 2, X_k = L_{k-1} + ov hits the wall
(`inters[2]`, type 'P'), no CLIMB happens, FINAL adds the wall point at X_k, flag 1: the move up the wall is the part contour from the cut end to
height X_k (5.5 "exits 2.2584 = 2.24842 + 0.01").

### 3.7 After the lists (one-way) [D]
1. Sections done: for j = s .. nSec: if |sections[j].end.y - cutEnd.y| <= tol and sections[j].end.x lies between cutStart.x and cutEnd.x (+-tol): `sections[j].done = 1` (only when cutFound).
2. Buffer clean-up (count c = `this[0x1b8]`): (a) for i = 2..c delete element i when dist(elem i-1, elem i) < tol (repeat on the shifted list); (b) for i = 2..c-1
   delete element i when |y_i - y_{i-1}| <= tol and |y_i - y_{i+1}| <= tol and elements i and i+1 both have flag(+0x1c) = 0 (merges collinear horizontals).
3. If c > 1: (multi-section bridge, section 7) ; `this[0x269] = 1` if `this[0x1e9] || prm+0x30 != 0 || prm+0x2b8 <= tol`; `this[0x1e9] = 1` if `cutEnd.type == 'P'` and
   |part last point - exit record point| < tol (the code compares the exit record, not the cut end); `this[0x26a] = 0`; `WriteCutList` (section 6). On success one-way: `this[0x1ea] = 1`.
   If c <= 1 nothing is written for this record.

## 4 The selection helpers [D]

**4.1 FindCutPoints 0x1801f2a90** (k, D, `inters` of count m): nP / nC = the numbers of 'P' / 'C' records. `found = 0`.
```
if (s == 1):
    if (m < 2)                                  -> filter_by_section_cut
    if (nP != 0 || nC != 2):
        if (inters[1].type == 'P')              -> general path
        else                                      start = inters[1]; end = inters[2]; found = 1
    else:   // no part hit, two stock hits
        start = first 'C', end = second 'C'; found = 1 (none -> return)
else general path
general path:
    if (m < 2 || inters[m].type == 'P') -> filter_by_section_cut
    if ((sections[nSec].rising && s == nSec-1) || (!sections[nSec].rising && s == nSec)):  start = inters[m-1]; end = inters[m]; found = 1
    else -> filter_by_section_cut
common: if (found && |end - start| < tol) found = 0
        (then, only for cc computer / wear / reverse wear (op+0x568 in {0,2,3}, `cc_in_computer` [U], not the target) with start.type == 'C' (resp. end.type 'C')
         and not (zigzag && back): the 'C' end is replaced by the farthest raw-stock hit `find_ctour_hline_inters(third, D, 'S')` on its side;
         found = 0 again if |end - start| < tol.)
returns 1 always
```
`filter_by_section_cut 0x1801fefa0` [D]: i = first record in 1..m-1 with `rec.section == s` (only 'P' records can match); start = rec i, end = rec i+1. Rejected
(`found = 0`) when `start.type == 'P' && sections[start.section].rising` or `end.type == 'P' && !sections[end.section].rising`.

**4.2 `filter_by_section_entr 0x1801ff110`** (inters, m, s, lastPass, part): entry = the first record i in 1..m with `rec.section == s` (only 'P'). If it is 'P' and
`sections[rec.section].rising`: kept only when `s == 1 && lastPass && |part rec 1 point - rec| < tol`, else `found = 0`.

**4.3 `filter_by_section_retr 0x1801ff260`** (inters, m, s): for i = 1..m: if `rec.section > s` and `sections[rec.section].rising` -> take rec i, stop;
else if i == m and `rec.type != 'P'` -> take it, stop. After: a taken 'P' record whose section is **not** rising is dropped (`found = 0`).
(A record with `section > s` on a non-rising section is skipped.)

`FindEntryDirection 0x1801f33d0` / `FindRetractDirection 0x1801f3720`: **no call site exists in mclathe_all.c** (searched by name and address); they are unused
helpers (FindEntryDirection builds two ctour recs from cut-list elements 1 and 2, rotated by +a). Not part of the flow.

## 5 From the cut list to the pass buffer (BufferPass 0x1801f1100)

### 5.1 BufferPass [D]
```
if (count == 0) return OK
buf[0] = RoughPassType{ 'L', gcode 1, pt = rotate(cutlist[1], +a), feed = op+0x310, flag word 0 }      // the pass's first point
this+0x248 = cutlist[1].pt (cut frame);  this+0x25c = cutlist[1].idx
for i = 2..count:
    e = cutlist[i];  this+0x1bc = 0 after each push
    if (e.flag == 0):  BufferMoveLinear(e.gcode, e.pt, e.idx)                                          // straight G1
    else:
        if (one-way && i == count):  find_end_of_along_cut(op, part, nPart, this+0x100, prev = (this+0x248, this+0x25c), hlines, &e)   // may pull e back; written back to cutlist[count]
        BufferCutAlongCtour(e.gcode, part, nPart, e)                                                    // follow the part contour
```
`BufferMoveLinear 0x1801f0b80`: push `{'L', gcode, pt = rotate(p, +a), feed = FindFeedrate(op, gcode, 0, prev buffered pt, pt)}` (with `gcode == 0` the feed
is 0); then `this+0x248 = p` (cut frame), `this+0x25c = idx`; for gcode 1 and a horizontal move (length > tol and |dy| <= tol) the horizontal-line records on that
level whose flat the move overlaps get `done = 1` (the four tolerance comparisons of the move ends against the flat's two vertices are in the code; not simplified [N]).

`BufferCutAlongCtour 0x1801efff0` (one-way) [D]: `i0 = this+0x25c` (0 -> 1); for i = i0 .. end.idx-1: `BufferCutAlongEnt(rec i, point = part[i].end)`; then
`BufferCutAlongEnt(rec i, point = end.pt)` with i the loop variable after the loop (= end.idx when i0 <= end.idx; the odd `nPart < end.idx` case calls BufferMoveLinear instead).
`BufferCutAlongEnt 0x1801f0230(rec i, point P)`: skipped when |P - this+0x248| <= tol (still `this+0x25c = i`); 'L' rec: push 'L' (gcode, feed from FindFeedrate, pt
rotated back) + the flat marking; 'A' rec: if |P - last buffered pt| >= nc_tol: `constr_arc_new(last pt, P, centre rotated back, cw = rec CW)`, `break_arc_q(arc, pi/2)`, and one 'A' entry per
quadrant piece (end pt, centre, cw, feed from FindFeedrate); `this+0x25c = i` at the end. Arc details (the exact `this+0x248` update after the pieces) [N].

`find_end_of_along_cut 0x1801f7fc0` (default prm+0x1b9 = 0, overlap-angle off; `this+0x100` = pi if the part runs towards +x (`x(rec1) <= x(rec n)`) else 0
(`set_overlap_angle 0x1801fa230`)) [D, wording U]: it walks the contour from the previous buffered point to the last cut-list point and gets the direction angle of the
last element (0..2pi, tangent for arcs). It then **returns without change unless that last direction is horizontal along the part's run (angle within 1e-6 of 0 when the part runs +x,
of pi when it runs -x)** and the end point lies (within tol) on a vertex of a horizontal-line record whose `done` is 1 (a flat already cut by an earlier move of this section); in that case the end
point is moved back to the previous ctour vertex (idx - 1) and the test repeats until it stops or the point reaches the previous buffered point. (With prm+0x1b9 = 1 `this+0x100`
is the angle 90 deg -+ prm+0x1c0, and the 89.9 / 90.1 deg tests at 1.56905 / 1.57254 rad take part; [N] not needed for the samples: prm+0x1b9 = 0.)

`FindFeedrate 0x1801f3620` = 5.5.

### 5.2 Shorten / Extend (WriteCutList) [D]
- `ShortenBufferedPass 0x1801f6440`: does nothing unless prm+0x310 != 0 and the cutting-boundary polygons (`BOUNDARYCLASS::PolygonDefined` of `this[0x168]`, `this[0x169]`) exist. Target: no-op. The clipping itself [N].
- `ExtendBufferedPassStart 0x1801f1c50`: skipped when `this[0x268]` or prm+0x30 != 0 or prm+0x1b0 <= tol. Else the first buffered point moves **backwards along the first element** by `prm+0x1b0`:
  line: `P0 - unit(P1 - P0) * len`; arc: rotated about its centre by `len / r` further (clamped to pi; cc-direction rule of `calc_ext_pt 0x180016dc0`: arcs are skipped when
  op+0x568 != 4 and the CW flag disagrees with op+0x56a). If the result equals the old point (p2Equal tol) the fallback `calc_ext_pt_cutdir` (direction prm+0 / angle prm+0x28) is tried;
  an arc start is replaced by an inserted 'L' (gcode 1, feed op+0x310) to the new point. Lathe 1 / 2: prm+0x1b0 = 0.1 (the pass starts 0.1 before the stock edge); mt 2 / 7: 0 (no extension).
- `ExtendBufferedPassEnd 0x1801f1920`: needs `this[0x269] == 0`, one-way and prm+0x2b8 >= tol; extends the last point forward along the last element by prm+0x2b8 (same method). Target: prm+0x2b8 = 0, nothing.
- Tool inspection (`FUN_1801efc80`, prm+0x210) and chip break (`PreprocessBufferedPass`, prm+0x318) are only called; off in the target.

## 6 WriteCutList 0x1801f6c60 (one-way, cc off / control) [D]
```
if (count == 0) return OK
cc in {0, 2, 3} ((op+0x568 & 0xfffc) == 0 && != 1): shift every cut-list point by -(ltool_rec+0x30, +0x38) rotated into the frame, and the part ctour by the same (restored after the pass)   // ported 2026-11-27 (lathe_toolcomp.md 16.4)
if (this[0x268]) { save op+0x1370; op+0x1370 = 0 }
BufferPass -> ShortenBufferedPass -> ExtendBufferedPass -> inspection -> chip break preprocess; any failure = fail
this+0x1bc = 0
p1 = first 'L' / 'A' buffer element's end point; p2 = the next element that is 'L' with |end - p1| > tol, or an 'A' with |end - p1| > tol (its centre / CW kept)
if (buf[0].type == 'T') {...}                                                      // tool inspection, not the target
saved = op+0x1370; op+0x1370 = 0
one-way: if (this[0x518]) TOOLPATHOPCLASS+0x250 (byte, also toggled in CalcRapidPtsOdId) = 0 around the call, back to 1 after it
CLEntryExit::enter_contour(op, machine, gcode 0, p1, p2, cc = op+0x568, op+0x56a, vec = op+0x1218, &ok)     // section 7.1
op+0x1370 = saved
if (ok && PinchTurnStartOfPass(...)):                                              // no pinch turn: succeeds without output [U]
    for i = (0, or 1 when buf[0] is 'T') .. nBuf-1:
        'L': this+0x1bc = e.+0x2a; wr_lin_move(fmt, op, machine, e.gcode, e.pt, e.feed, e.cc (0), 1, &this+0x1bc, &ok)
        'A': this+0x1bc = e.+0x2a; wr_arc_move(fmt, op, machine, e.pt, e.centre, e.feed, e.cw, e.cc, &this+0x1bc, &ok)
        'T' / 'C': inspection / chip break (not the target); anything else asserts (RoughTpOnePass.cpp 0x8af)
    saved2 = op+0x1478; op+0x1478 = 0                         // prm+0x2b8, zeroed for the exit
    fmt.force_rapid_between_pts(1)                            // fmt+0x292a = 1; no reader found in mclathe_all.c [N]
    q2 = last 'L' / 'A' element's end point; q1 = the last earlier 'L' / 'A' element with |end - q2| >= tol
    CLEntryExit::exit_contour(op, machine, q2, q1, cc, op+0x56a, vec = op+0x12b8, &ok)                         // section 7.2
    on success: prev_nc_pt -> this+0x248 (rotated by this+0x170/0x178), op+0x1478 = saved2, cc shift undone, (op+0x1370 = saved if this[0x268])
```
Moves are written in this order for one pass: the entry moves of enter_contour (rapid(s) + the lead-in G1 to p1), the buffer moves (the first, identical to p1, is shorter than tol
and is not written, 6.5), the exit moves. The G1 buffer moves carry `FindFeedrate` feeds (plunge feed prm+0x50 / op+0x32f for a move into the cut side, else op+0x310 / op+0x32e, 5.5).

## 7 Entry / exit vectors and the rapid between passes

`prm_lathe_ee` layout [D] (from `FUN_1800c5560`, NCI ids 11001 + (0x3e9 .. 0x406 - 0x3e9) = the MP "Lathe finish toolpaths" names in formats/opparams/param_reference.tsv; lead-in at op+0x1218 = prm+0x58, lead-out
at op+0x12b8 = prm+0xf8 = lead-in + 0xa0; offsets below are within one 0xa0 block):

| ee+ | meaning |
|---|---|
| +0x00 / +0x08 | vector (dZ, dX) (ids 11001 / 11002; MP text "angle cosine / sine"; read as the vector itself, see 7.1) |
| +0x20 / +0x30 | arc radius / sweep (11007 / 11008), used when +0x39 |
| +0x38 | vector on (read by enter / exit as "vector defined"; only written to the NCI when set) |
| +0x39 | arc on (11006) |
| +0x40 / +0x48 | extend amount / extend enabled (11021 / 11022) |
| +0x49 | rapid flag: 1 = the vector move is a rapid, 0 = feed (11003) |
| +0x4a | vector direction mode: 0 user vector, 1 tangent, 2 perpendicular (11023) |
| +0x50 / +0x58 | vector feed value / type ('S' same as toolpath, 'R' per rev, 'M' per minute) (11004 / 11005) |
| +0x59 | 0 = take the vector, != 0 = `TOOLPATHOPCLASS::CalcEEPoints` (auto) (11025; MP text says 0 = auto, the code uses != 0 for CalcEEPoints) |
| +0x60 | minimum auto entry length (11024) |
| lead-out: +0xf9 = prm+0x151 | "use auto entry/exit" (11030), passed to `add_end_cut_position` |

Values in the samples (flags +0x38, +0x39, +0x49, +0x4a, +0x58, +0x59) are **not read here** (no sample); the 5.5 skeleton (vector applied as a G1, no arcs) implies, [U]:
+0x38 = 1, +0x39 = 0, +0x49 = 0, +0x4a = 0, +0x59 = 0, feed type 'S' or a value; the rules below are given for exactly that, the other cases are listed as read.

### 7.1 `CLEntryExit::enter_contour 0x18003f7d0` (p0 = first buffer point, p1 = second distinct point) [D]
```
bVec = op+0x888 && (ee+0x38 || ee+0x39 || ee+0x48)
cc gcode sVar3 = cc_control_gcode_2(cc, side)           // 0 for cc off; the "in control" code [N value]
tangent t = CalcTanVector(p0, p1, 1) = p1 - p0 for a line; for an arc: the radius vector at p0 rotated -+90 deg
op+0x1370 extension: calc_ext_pt(p0, ..., op+0x1370) only for opcode 60 with prm+0x30 == 0 or 0xd2 -- WriteCutList zeroes op+0x1370 before the call: no effect
if (!bVec): target = p0, no vector
else (no arc, ee+0x59 == 0, ee+0x38 != 0):
    if |ee vector| < tol or |t| < tol:  no vector
    else  v = (mode 0: ee vector as is; mode 1: t * |v| / |t|; mode 2: rot(t, +-90 deg) * |v| / |t|);  Q = p0 - v
add_rapid_from_prev_pt(prev_nc_pt, target = Q or p0)    // 7.3: the first G0 move(s); the move to Q itself follows
feed f = (ee+0x58 == 'S') ? op+0x310 (type op+0x32e) : |ee+0x50| (negated for 'R')
if (vector):
    wr_lin_move(gcode 0, Q, feed 0, cc sVar3, ...)            // normally shorter than tol (add_rapid_from_prev_pt got there): not written; sVar3 dropped [U]
    wr_lin_move(gcode = ee+0x49 ? 0 (rapid) : 1, p0, f)        // THE LEAD-IN: G1 from Q to p0 at feed f (rapid when +0x49)
else:
    wr_lin_move(gcode 0 (fmt+0x293e == 0xffff -> the call's 0), p0, 0)   // plain G0 to p0
(arc branch ee+0x39 != 0: an arc from Q' to p0 via wr_arc_move with radius ee+0x20, sweep ee+0x30; the CalcEEPoints branch (sVar4 > 1, two points): [N])
```
So the lead-in is `Q = p0 - v` -> `p0`: for Lathe 1, v = (-0.1, 0): rapid to p0 + (0.1, 0) (Z 0.4916 when p0.z = 0.3916), G1 to p0, matching lathe.md 5.5.
(`v` is added in **world** (Z, X); no rotation by the pass angle: WriteCutList passes world points.)

### 7.2 `exit_contour 0x180040080` (q2 = last point, q1 = previous distinct point) [D]
```
t = CalcTanVector(q1, q2, 0) (line: q2 - q1; arc: radius vector at q2 rotated -+90 deg)
vector as in 7.1 with the lead-out block (op+0x12b8): R = q2 + v          // note + here, - for the lead-in
feed f = lead-out feed (ee+0x58 'S' -> op+0x310 / op+0x32e, else |ee+0x50| ('R' negated))
(arc ee+0x39 != 0: wr_arc_move first)
wr_lin_move(gcode = (ee+0x59 == 0 && ee+0x49) ? -1 (G0) : 1 (G1), R, f)   // THE LEAD-OUT: G1 to q2 + v at feed f
```
Lathe 1: v = (+0.0707, +0.0707): G1 to q2 + (0.0707, 0.0707) (5.5). With no lead-out vector (+0x38 = 0) nothing is written.

### 7.3 The rapid pair between passes
`add_rapid_from_prev_pt 0x1800bdc90` -> (home branches only after `lwr_sof`: first move of the op, see 6.7a / [N]) -> `add_rapid_pts 0x1800be1a0(prev, target)` ->
`TOOLPATHOPCLASS::CalcRapidPts 0x1801d8dd0`: **when no components are defined (`ComponentsDefined == 0`)** -> `BreakRapidMove 0x1801d7a80(op, p1 = prev, p2 = target)` [D]:
```
if (|p1.y - p2.y| < tol || |p1.x - p2.x| < tol || p2Equal(p1, p2, TOOLPATHOPCLASS+0x1b8) || |p1.x - p2.x| < 2 * (TOOLPATHOPCLASS+0x1b8)) return 0       // one move
dir = GetPlungeDirection(op, p1.y, p2.y)                  // 0..3, below
bX  = (dir == 0) ? (p2.y <= p1.y) : (dir == 1) ? (p1.y < p2.y) : (dir == 2) ? (p2.x <= p1.x) : (dir == 3) ? (p1.x < p2.x)
      : [dir == -1: turret / OpType rule, not needed]
via = bX ? (p1.x, p2.y) : (p2.x, p1.y);   return 1       // one G0 to `via`, then the caller's G0 to p2
```
(`x` = Z, `y` = X; "(p2.x, p1.y)" = move in Z first, then X.) `GetPlungeDirection 0x1800bcb30` for opcode 60 with prm+0 = 0 (OD): tool orientation `op+0x4b8` in {1, 2} -> 1; in {3, 4} -> 0; else (0 / >= 5) |y1| <= |y2| ? (y2 > 0) : (y1 > 0); for prm+0 = 1 (ID) the same with `<= 0`; prm+0 = 2 -> 2, 3 -> 3
(y values with the WCS origin removed). So an OD pass to a lower level (y2 < y1, y1 > 0) with orientation 1 / 2 or the computed branch gives dir 1 -> bX false -> **Z first, then X**: the 5.5 skeleton ("rapid along Z back to 0.4916, rapid in X to the next level"). Orientation 3 / 4 gives X first. The TOOLPATHOPCLASS+0x1b8 value (a clearance) [N]. With components defined (`ComponentsDefined != 0`: chuck / tailstock zones): `CalcRapidPtsOdId` / `CalcRapidPtsRhLh` + `QuickTestRapidMove` are used, **[N] not read**.
When `CalcRapidPts` returns 0 the single G0 to the target goes through `wr_lin_move`'s own split (6.5): both coordinates changing -> via (p.x, prev.y) (Z first) unless the plunge-direction-2 exception.

## 8 End of the operation [D]
After the last section (RoughArea): `CLNciFmt::add_end_cut_position(prm+0x151, lead-out vector prm+0xf8/+0x100)` rewrites the **last written NCI move** (the record before the lead-out when the lead-out vector is non-zero or prm+0x151 != 0, else the last record): bit 2 (value 2) is ORed into the move's flag word (word at the type < 2 / >= 2 offset of the NCI record, set to 2 when negative). It is skipped when the last two NCI record types are both >= 4. Then, with no part defined (`PartDefined(OpActiveSpindle) == 0`) and `param_8 == 0`: a G0-class `move_lin` (gcode 0) to (prev x, max(top `this+200`, prev y) + 0.25*doc) (cut frame -> world). Finally `force_rapid_between_pts(0)` and `SendLToolHome` (5.1; home move [N]).

## 9 Multi-section bridge (sections after the first) [D, short]
When a next non-rising section exists after RoughOneSection: `this+0x290 = get_prev_pt` (x), `this+0x298 = max(sections[sec].end.y, prev y) + 0.25*doc`, `this[0x26a] = 1`. In the next section's first pass
(`this[0x26b] && this[0x26a]`, buffer count > 1), if |buffer element 1 - `this+0x280`| >= tol, `move_lin(gcode = (this[0x110] != 0), point = (this+0x290, this+0x298) rotated to world and shifted by -(ltool_rec+0x30, +0x38))` is written
before that pass: a lift to 0.25*doc above the end of the previous section. `this[0x110]` = "rough angle not a multiple of 90 deg" (5.1), so for the samples (angle 0) gcode = 0 = G0.
(`move_lin 0x1801f9d60` = rotate to world, FindFeedrate, `wr_lin_move`, set `this+0x248 / 0x25c`, flat marking.)

## 10 Check against lathe.md 5.5 (by rule; no sample available) 
| item (5.5) | rule | result |
|---|---|---|
| passes = floor(span/doc)+1, step const | 5.4 `set_steps_between_depths` | unchanged; the n records are n passes including the last (k = n: contour following to the bottom, 3.5) |
| exit of pass k >= 2 = L_{k-1} + 0.01 | X_k = L_{k-1} + ov, exit rec = `inters[2]` at X_k on the wall, FINAL (3.3, 3.6) | agrees: 2.24842 + 0.01 = 2.2584, 2.15387 + 0.01 = 2.1639, Lathe 2 2.06685 + 0.01 = 2.0768 |
| pass 1 exit = stock top, not top + 0.01 | X_1 = top + ov above the wall -> exit not on the part -> CLIMB ends at the section end vertex (3.6) | agrees if that vertex's height is the quoted 2.3430 / 2.1640 / 0.8365 / 0.1200 (stock top = wall top there) - not checkable here |
| lead-in (-0.1, 0): rapid to start+0.1, G1 -0.1 to the start | `Q = p0 - v`, G0 Q, G1 p0 (7.1) | agrees (Z 0.4916 -> 0.3916) |
| lead-out (+0.0707, +0.0707) G1 | `q2 + v`, G1 (7.2) | agrees |
| rapid along Z back to 0.4916, then X to the next level | BreakRapidMove, dir 1, bX false -> (p2.x, p1.y) (7.3) | agrees for the OD tool orientations 1 / 2 (or the computed branch with y1 > 0); orientation 3 / 4 would give X first |
| mt 7 (ID): in-pass moves with dX > 0 at plunge feed | FindFeedrate 'U' (5.5) | unchanged |
| start of the cut 0.1 before the stock edge (Lathe 1 / 2) | `ExtendBufferedPassStart`, prm+0x1b0 = 0.1 (5.2) | explains "lead-in starts at Z 0.4916": p0 = stock edge - 0.1 along the cut direction, Q = p0 - v; mt 2 / 7 (prm+0x1b0 = 0) have no extension |

## 11 Port plan: what is ready, what blocks it
Ready to port (target case, with the samples' flags [U] as in 7): sections 1-3.7 and 4 (FindCutPoints, filters, make_entry/cut/retract), 5.1 (BufferPass, MoveLinear, CutAlongCtour/Ent
for lines; arcs with the quadrant break), 5.2 start extension (line + arc), 6, 7.1 / 7.2 (vector, no arc), 7.3 BreakRapidMove + GetPlungeDirection (OD / ID), 8 (end-cut flag, rapid), 9.
Blocks / not decoded (each is a refusal condition for the port):
1. Whether the NCI X of a rough is radius or diameter, and `XY_to_lathe` for planes other than the measured one (lathe.md 5.3 / 6.5); the stored NCI move flags (this+0x1bc, end-cut bit 2 position in the record).
2. `CompBoundaries` / `lthcc0/1/2_rough` / `remove_stock_undercuts` / `build_lctour` (the part, stock and stock-C contours themselves; 5.6) - the pass generator above needs them as input (stock-C = `lthcc` offset by r, cc in control).
3. `HandleImpliedStockBoundaries` / the `'I'` records (implied boundary) - sample prm+0x198 = 1 and mt 7 enable it; `find_inters_implied_boundary` not read.
4. `TOOLPATHOPCLASS+0x1b8` (the clearance in BreakRapidMove), `ComponentsDefined` rapid logic (`CalcRapidPtsOdId` / `RhLh`), first-move home branch (`lwr_sof`, fmt+0x2940), `SendLToolHome`, `cc_control_gcode_2` values for cc in control (the cc gcode is dropped at the vector move, see 7.1).
5. The horizontal-line `done` marking tolerance details and the arc case of `BufferCutAlongEnt` / `find_end_of_along_cut` (arc part contours with flats at the exit); `this+0x1bc` flag values.
6. The flags `ee+0x38/0x39/0x49/0x4a/0x58/0x59` and prm+0x310 / prm+0x1b9 in the samples (not read here).
Not part of the target and left NOT DECODED: zigzag (`InvertCutList`, `GetSectionCriticalDepthsZigZag`, back-pass flag paths), cut method 2, tilt (`RotateAllBoundaries`), `ShortenBufferedPass` clipping, tool inspection, chip break, `PinchTurnStartOfPass`, semi finish cut, CalcEEPoints (auto entry), ee arcs, cc computer / wear branches of FindCutPoints beyond the summary, `CLatheToolpath::RetractMove` (zigzag between sections only), `FindEntryDirection` / `FindRetractDirection` (no callers).
