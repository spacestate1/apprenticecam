# Lathe Rough (opcode 60): the rest of the decode - pass 1, retract tail, contour following, intersection clean-up, trims, flags, tolerance (2026-11-24)

Read-only decode of `mclathe.dll` (decomp/mclathe_all.c, local only). Continues `formats/lathe_rough_passes.md` (P) and
`formats/lathe_rough_geometry.md` (G); section numbers below like "P 3.6" / "G 10.6" refer to them. Labels: **[D]** = read in the
code, **[U]** = by use, **[N]** = not decoded. `tol` = `*tol_exref`. Cut frame, `ctour_rec` 0x60, `CutListType` 0x28, `l_inters_rec` 0x20 as in P / G.
Nothing was run (no lathe sample on this machine).

## 0 What changed against P / G (read this first)

1. **The pass-1 contradiction (G 10.6 / P 3.6) is resolved, and both notes were wrong in the same place.** At a height above `top + tol`
   `find_inters_4_boundary` returns **the implied-boundary hits ('I' records), not an empty list and not stock hits**. The implied boundary
   is **always built** (section 1), so for pass 1 (entry = exit = top + overlap) both entry and exit are 'I' records and the exit IS found.
   The climb is `make_retract_moves`' CLIMB branch and it ends at the **end vertex of the part section** (the part's last point for a one-section part),
   not at top + overlap and not at the stock top as such (section 2).
2. `SetImpliedBoundary` is **not** conditional (G 3.2 step 10 / G 12 say "only acts when prm+0x1a8 in {1,2} ..."): it is called unconditionally from
   `CompBoundaries`; the condition (`prm+0x1a8 in {1,2} && prm+0x1a9 && prm+0x198`) only selects *where* the two lines are put.
3. `remove_extra_stock_inters` (G 8.1) is not "forward then reverse": it is the same forward state machine run twice (section 4.3).
4. `make_retract_moves` CLIMB: the section-done marking compares x **exactly** (no tolerance), only y uses `tol` (P 3.6 says "+- tol").
5. `add_end_cut_position` puts the end bit on the **last written NCI move when that is a move (type < 4)**, i.e. on the lead-out G1; P 8 had it the other way (section 6).
6. `tol_exref` = 5e-5 in both units (section 7).

## 1 The implied boundary (always present) [D]

`CLRoughTp::CompBoundaries` step 10 calls `SetImpliedBoundary 0x1801fb750` -> `HandleImpliedStockBoundaries 0x1801fb050` every time
(args: prm, rawStart, rawEnd, enable, part P, ..., max point, min point, op_view). `enable = (prm+0x1a8 in {1,2}) && prm+0x1a9 != 0 && prm+0x198 != 0`
(default settings: 0x1a9 = 0, so **enable = 0**). It fills two vertical lines (each an `l_2d` = x1, y1, x2, y2) at `this+0x128` (line A) and `this+0x148` (line B),
in the **cut frame**. P here is the compensated, trimmed part (steps 6 - 8), still in the world frame at this point; the max / min points are the
world-frame (xmax, ymax) / (xmin, ymin) of part + stock (G 3.1).

Direction dir = prm+0 (0 / 1 = OD / ID; faces dir 2 / 3 use the y extents instead, not needed). `startRun = (rawStart.x <= rawEnd.x)` in the world frame.

```
enable == 0 (default):
  startRun:   A.x = min.x                       else  A.x = max.x          // the stock/part extent on the part's START side
  A runs from (A.x, P rec1.y) to (A.x, +-1e5);   B runs from (P recn.x, P recn.y) to (P recn.x, +-1e5)
enable != 0:
  A.x = P rec1.x                                 // the part's own first point
  (B as above)
the sign of 1e5: +1e5, flipped to -1e5 when [dir 0 and |ymax'| < |ymin'|] or [dir 1 and |ymin'| < |ymax'|] (y' = RemoveWCSOriginFromY; when |ymax-ymin| < tol:
  dir 0 and ymax' < 0, or dir 1 and ymax' > 0). After the rotation into the cut frame the lines always point to +y (up, towards the first pass) [U].
then (cut frame):  startRun' = (rotated A start x <= rotated B start x)
  enable == 0:  A.x := A.x - r when startRun'  else  A.x + r         // r = ltool_rec + 8 (nose radius), applied also for cc off / in control
  enable != 0:  no offset
  B.x unchanged (the part's last-point x).
```
So the implied boundary is two vertical walls: one `r` beyond the stock (or part) extent on the start side, one at the part's last point. They exist for every pass.

`find_inters_implied_boundary 0x1801ffef0(P, n, h, list, &count)` [D]: line A gives one hit `(A.x, h)` type 'I' (idx 0, section 0) iff `P rec1.y - h <= 1e-12`
(h at or above the part's first point); line B gives one iff `P recn.y - h <= 1e-12`. (The code intersects a horizontal line y = h with the two
segments through `l_ints`; the gate is the height test, because the lines point up.) A first, then B.

Consequences at normal heights (h <= top + tol): the 'I' hits are mixed into the list and sorted; with a stock `K` the end 'I's next to a 'C' are removed again by
`remove_duplicate_inters` / `remove_extra_inters` (section 4), so the usual list is [C, P ..., C]; **without stock** (no K, `kn == 0`) the list is [I_A, P, ...]
and the cut starts on the line A (that is the use of the implied boundary: a cut that starts `r` before the part start with no stock).

## 2 RESOLVED: RoughOnePass for pass 1 (one-way, OD, equal steps + overlap, stock K present, one non-rising or rising section)

Given: `E_1 = X_1 = top + ov` (top = `this+200`), `D_1 = L_1`, `ov = prm+0x18 > tol`, n > 1, `P rec1.y <= E_1` and `P recn.y <= E_1` (always true: top >= every y).
`find_inters_4_boundary(h)` [D, G 8.1 re-read]: `if (h > top + tol) { count = 0; find_inters_implied_boundary only; return (count even) }` - no sort, no stock, no part.

| step | what the code does | result |
|---|---|---|
| entry E | `find_inters(E_1)` = [I_A, I_B] (m = 2). `s == 1 && m >= 2 && inters[1].type != 'P'` | **entry = I_A = (A.x, top + ov), type 'I', found** |
| cut | `find_inters(D_1)` normal, `FindCutPoints` | e.g. [C_left, P_wall] (cut stock edge -> wall) or [C, C] when D_1 is above the part |
| exit | `|X - D| >= 1e-12`: `find_inters(X_1)` = [I_A, I_B]; `s == 1 && m >= 2 && !(inters[1].type == 'P' && ...)`; inters[1] is 'I' (not 'P') -> `m >= 3 && |i2 - i1| < tol ? i3 : i2` | **exit = I_B = (P recn.x, top + ov), type 'I', found** |
| entry moves | `make_entry_moves` (cutFound): entry is 'I', cutStart is 'C' (k != n) -> `bdf`: entry not 'P' -> **adds nothing** | buffer empty; `this[0x268]` untouched |
| cut moves | cutStart (flag 0), cutEnd (flag 0) | [C_left, P_wall] |
| retract | exitFound && cutFound -> `make_retract_moves` (section 3). Case A: cutEnd is 'P' (cut ends on the wall). Case B: cutEnd is 'C' (D_1 above the part). | see below |

**Case A** (cut ends on the wall, section s of the wall = L.section): `k < n && cutEnd.type != 'P'` is false -> loop. exit.type = 'I' so `exitOnPart = 0`.
L = cutEnd ('P', section sec); `secNext = (!rising[sec] && sec < nSec) ? sec + 1 : sec`.
- If `L.section == nSec` (one-section parts, or the wall is in the last section): `add_to_list(sections[secNext].end, type 'P', idx = its +0x2c, section, flag 1)`; FINAL.
- else CLIMB: the same add, then the multi-section walk of 3 (`done` check, `find_inters` at the end height, `filter_by_section_retr` ...).
FINAL (`!exitOnPart`, k != n, L is 'P', `added = 1`): adds one more point at (L.x, L.y + 0.0) with exit's type 'I' and flag 1 - a **duplicate of the section end**,
removed by the buffer clean-up P 3.7(a) (distance < tol to the previous element, the earlier element and its flag stay).
Buffer = [C_left, P_wall (idx w), section_end (idx e, flag 1)].
`BufferPass`: the last element has flag 1 and one-way -> `find_end_of_along_cut` (section 5: no change for a wall, its last direction is not horizontal) ->
`BufferCutAlongCtour`: from `this+0x25c = w` the contour is followed record by record up to record e's end point. **That is the climb: the part contour from the wall hit up to the end vertex of the
part section.** It does not stop at `top + ov` (there is no part there) and does not use the stock.

**Case B** (`D_1` above the part, cut is [C, C]): `k < n && cutEnd.type != 'P'`: `s == 1` and one-way -> `add_to_list(1, (cutEnd.x, cutEnd.y + 0.0), exit.type 'I', exit.idx, exit.section, tailFlag)`,
return. The point equals the cut end -> removed in the clean-up. **No climb**: the pass is the stock-to-stock cut, then the lead-out vector.

**Where "2.3430 = 2.24842 + 0.09455" comes from [U]:** `L_1 = 2.24842` is where the pass-1 cut meets the wall; the climb ends at the section end vertex = the part's last point (Case A, one section).
The quoted 2.3430 is therefore the **y of the part's last vertex**, which equals `top` in Lathe 1 / Lathe 2 / mt 2 / mt 7 only if the part's last vertex is its highest point. If the part's last vertex
is lower than the stock top the pass-1 climb stops at that vertex (by the code), and the "stock top" reading of lathe.md 5.5 would not hold. Not checkable here (no sample).
Passes k >= 2 are unchanged (P 3.6 last paragraph): `E_k = X_k = L_{k-1} + ov <= top + tol` -> normal list -> exit = `inters[2]` on the wall ('P') -> `exitOnPart`, FINAL adds the wall point at X_k with flag 1.

Variants (all [D]):
- `ov <= tol` (overlap off, or below 5e-5): `E_1 = X_1` is then not above `top + tol` (for use-overlap off `E_1 = top`, `X_1 = D_1`); the normal list is used. Not the target.
- nSec > 1: Case A takes the CLIMB branch (section 3) instead of the direct FINAL.
- `n == 1` / k == n: P 3.4 rules (no cut points).

## 3 `make_retract_moves 0x1801f8d90` - complete (one-way) [D]

(P 3.6 is right except the points marked **corr**.) Inputs: part, part n, raw stock (third), stock-C (K), s, k, n, `back` out flag (zigzag), `this[0x1ea]`, `cutList copy` (unused one-way),
cutStart (unused), cutEnd, `exit` record (found), `tailFlag = exitFound`, `zeroY = 0.0`. Let `L` = `buf[count]` re-read at every loop top; `sec[j]` = section j; `end(j)` = `sec[j].+0x18/0x20, type +0x28, idx +0x2c, section +0x30`.

```
if (k < n && cutEnd.type != 'P'):  { if (!zigzag && s == 1) add(exit.x = cutEnd.x, exit.y = cutEnd.y + zeroY; exit.type/idx/section; tailFlag); return OK }
exitOnPart = (exit.type == 'P'); exitSec = exitOnPart ? exit.section : 0;  retrFromList = 0
LOOP:
  onPart = (L.type == 'P'); secNext = onPart ? ((!rising[L.section] && L.section < nSec) ? L.section + 1 : L.section) : 0
  if (!exitOnPart):
      if (onPart) { if (L.section != nSec) goto CLIMB; add(end(secNext), flag 1); added = 1; goto FINAL }
      goto FINAL
  else:  if (!onPart || secNext >= exitSec) goto FINAL          // exit on the part: climb only while the next section is before the exit's section
CLIMB:
  add(end(secNext), flag 1); added = 1
  if (sec[secNext].done) return OK                              // no FINAL
  if (!((rising[nSec] && s < nSec - 1) || (!rising[nSec] && s < nSec))) goto FINAL
  y = end(secNext).y;  I = find_inters(part, K, y)  (count c)
  if ((rising[nSec] && secNext + 2 == nSec) || (!rising[nSec] && secNext + 1 == nSec)): found = (c >= 1); rec = I[c]
  else filter_by_section_retr(I, c, secNext, &rec, &found)
  if (found && rec.type == 'C' && !(zigzag && back)):           // stock hit: re-intersect the RAW stock
        J = find_ctour_hline_inters(third, y, 'S')  (count n2); if (n2 == 0) found = 0
        else  b = L:   replace rec by J[n2]  iff  (b.x < rec.x ? b.x <= J[n2].x : (b.x >= J[n2].x || b.x == rec.x))
  if (found):
        retrFromList = 1; add(rec, flag 0)                      // a straight move
        sec[secNext].done = 1
        for j = secNext+1 .. nSec: if (|end(j).y - end(secNext).y| < tol && end(j).x lies in the closed x interval between end(secNext).x and rec.x)  sec[j].done = 1   // corr: exact x compare, no tol
        (zigzag && k != n: *back = 1)
        goto LOOP                                                // L is now rec
  not found:  if (!exitOnPart && c > 0 && I[c].type != 'P') { retrFromList = 1; add(I[c], flag 0); added = 0 }     // (after a failed raw-stock re-intersection c is 0: nothing added)
              goto FINAL
FINAL:
  if (!zigzag):
      if (!exitOnPart):
          if (k == n && onPart) { add(end(secNext), flag 1); added = 1 }
          else if (L.type == 'P' && (!added || k == n)) added = 0
          else { added = 1; add((L.x, L.y + zeroY), exit.type, exit.idx, exit.section, tailFlag) }       // duplicate, dropped by the clean-up
      else:  added = 1; add(exit, 'P', exit.idx, exit.section, tailFlag)                                  // flag 1: BufferCutAlongCtour climbs to it
  if (retrFromList && added && count > 1 && buf[count-1].y > buf[count].y) count--                      // drop a final point lower than its predecessor
  return OK
```
The raw-stock rule `replace rec by J[n2] iff ...` reads: J's last hit replaces the stock hit when it lies on the far side of the current point `b` or at `rec.x` ([U]: "do not
shorten the move to a stock hit that is behind b"). `find_ctour_hline_inters` with type 'S' = G 8.2.
FINAL with `!exitOnPart`, `k == n`, `L` not on a part (e.g. after a stock hit): the third branch adds the duplicate.

## 4 Intersection clean-up [D]

Order in `find_inters_4_boundary` (G 8.1): implied hits, part hits ('P'), stock hits ('C'); `sort_inters`; the (I, C, I) count-3 reset; `remove_duplicate_inters`;
`remove_extra_stock_inters`; `remove_extra_inters`; count even test. `remove_inter(i)` deletes record i (shift down) and `count--`.

### 4.1 `sort_inters 0x180200c00(sign, list, count)` - complete
`sign = -1` when `P rec1.x <= P recn.x` else `+1`. If count < 2 return. Exchange sort: for i = 1..count-1, for j = i+1..count: if `|x_j - x_i| >= tol`: swap iff `sign*x_i < sign*x_j` (so x increases along the part's run);
else (equal x within tol): swap iff (j is 'C' and i is 'P') or (j is 'P' and i is 'P' and `idx_j < idx_i`) ('I' never swaps on a tie; i 'C' / j 'C' no swap).
**Tail:** if count > 2 and `dist(r[n-1], r[n]) < tol` and `dist(r[n-2], r[n-1]) < tol`: swap `r[n-2]` and `r[n]`, return. Else if count >= 2 and `dist(r[n-1], r[n]) < tol`: swap `r[n-1]` and `r[n]`.
(So the order of the last two coincident hits is reversed after the sort; a coincident last triple has its outer two exchanged.) The tail is a no-op unless the last 2 hits coincide.

### 4.2 `remove_duplicate_inters 0x180200080` - complete
Loop i = 2..count (i not advanced after a removal): only when `dist(r[i-1], r[i]) < tol`, otherwise i++. Rows (first match wins), `Pn = P`'s records, `y1 = P rec1.y`, `y2 = P rec2.y`, `yn = P recn.y`, `yn1 = P rec(n-1).y`:
1. r[i-1] 'I' and r[i] 'C': remove i-1.
2. r[i] 'I' and r[i-1] 'C': remove i.
3. r[i-1] 'I' and r[i] 'P': `cond = (i != 2) || (y2 - tol <= y1)`. If `cond`: if `i == count && yn < yn1 - tol` remove i (the P), else nothing; if not `cond` (i == 2 and the part's first record rises by more than tol): remove 2 (the P). Then in every case remove i-1 (the 'I').
4. r[i] 'I' and r[i-1] 'P': if `(i != 2) || (y2 - tol <= y1)`: { if `i != count || yn1 - tol <= yn` remove i (the 'I') else { remove i; remove i-1 } } else { remove 2; remove 1 }.
5. else i++ (P/P, C/P, C/C, I/I pairs are NOT touched here).
Effect: an 'I' hit coinciding with a stock or part hit is dropped (the part or stock wins); the P next to it is dropped too only when the part's first record rises (i == 2) or its last record falls (i == count).
No-op when no 'I' lies within tol of its neighbour: with nose radius r > tol the line A is never that close to stock; line B (at the part's last point x) coincides with a P hit only for h = P recn.y.

### 4.3 `remove_extra_stock_inters 0x2009b0` - complete
State machine scanning records 1..count: state 0 waits for a 'P' -> 1; state 1 waits for a 'C' -> 2 and remembers that index; state 2 waits for a 'P' -> 3. After the scan, if state == 3, remove the remembered 'C'.
**The scan is run twice** (same code), the second on the shortened list. Effect: the first 'C' after the first 'P' is removed provided a 'P' follows it; done at most twice (a stock hit between part hits = stock under the part's outline).
No-op unless a stock hit lies between two part hits in the sorted list (not for a part contained in its stock: [C, P, ..., P, C]).

### 4.4 `remove_extra_inters 0x180200420` - complete
Only if count != 0. Using the current list at each step (types by position; `n = count`):
- (a) count > 1: r1 'I' and r2 'C': remove 1.   (b) count > 1: r2 'I' and r1 'C': remove 2.   (c) count > 1: r[n] 'I' and r[n-1] 'C': remove n.   (d) count > 1: r[n-1] 'I' and r[n] 'C': remove n-1.
  (the end 'I' next to a 'C' is dropped; this is what turns [I_A, C, P] into [C, P].)
- (e) count == 4 and r1 != 'P', r2 = 'P', r3 = 'P', r4 != 'P': `(xmax, xmin, ymax, ymin) = find_ctour_range(P)`; if `dist(r2, P rec1) < tol && dist(r3, P recn) < tol && |r2.y - ymax| < tol && |r3.y - ymax| < tol`: remove 2 twice
  (the cut touches the part only at its first and last point, both at the part's top height: the part is passed over entirely).
- (f) count > 2 and r1 != 'P', r2 = 'P', r3 = 'P': if `dist(r2, P rec1) < tol && y2 < y1 + tol` (the part's first record does not rise): remove 2.
- (g) (re-read count) count > 2 and r[n] != 'P', r[n-1] = 'P', r[n-2] = 'P': if `dist(r[n-1], P recn) < tol && yn1 < yn + tol` (the part's last record does not fall): remove n-1.
No-op when there is no end 'I' beside a 'C', and no P hit sits on the part's first / last vertex with the stated slopes.

### 4.5 When all of 4.1 - 4.4 together change nothing (port refusal / skip rule)
For a part where every cut height gives a list of the form [C, P(wall), ...] or [C, C] or [C, P, P, ..., C] with no hit within tol of the part's first / last vertex, no 'I' next to 'C' beyond the ones removed by (a)-(d),
and no 'C' between two 'P's, only the plain sort and the (a)-(d) deletion of the end 'I's act. A port may reproduce exactly 4.1 and 4.4 (a)-(d) and refuse (or implement 4.2, 4.4 e-g, 4.3) for lists that hit the other rows.

## 5 Contour following of the climb [D]

### 5.1 `BufferCutAlongCtour 0x1801efff0(gcode, part, nPart, end)` one-way (`this[0x218] == 0`)
`i = this+0x25c (0 -> 1)`. If `i < end.idx`: for i .. end.idx-1: `BufferCutAlongEnt(rec i, point = part[i].end)`. Then (i now = end.idx after a loop run, or the original i when the loop did not run):
if `nPart < end.idx`: `BufferMoveLinear(end.pt, end.idx)` else `BufferCutAlongEnt(rec i, end.pt)`. (The first call, for the record the tool already stands at, is skipped as zero length.) The reverse branch (`this[0x218] != 0`) is zigzag.

### 5.2 `BufferCutAlongEnt 0x1801f0230(rec i, point P)`
Skipped (only `this+0x25c = i`) when `dist(P, this+0x248) <= tol`. Else `Pw = rotate(P, +a)`:
- 'L' record: push RoughPassType 'L' {gcode = the call's gcode (asserts if 0), pt = Pw, feed = `FindFeedrate(op, 1, 0, previous buffered point, Pw)`, flag word +0x2a = `this+0x1bc`}; then `this+0x1bc = 0`; `this+0x248 = P`. Then the flat marking (5.4) with prev = last buffered point rotated by -a and cur = P.
- 'A' record (asserts if the buffer is empty): `start = last buffered point (world)`, `centre = rec centre rotated by +a`; if `dist(start, Pw) >= nc_tol_exref`: `constr_arc_new(start, Pw, centre, cw = rec+0x20, nc_tol)`; if it succeeds `break_arc_q(arc, pi/2)`; for each piece after the first point: push 'A' {end = piece end (world), centre, cw, feed = FindFeedrate(op, 1, 0, previous buffered point, Pw) (**the feed is taken against the final end point for every piece**), flag word = `this+0x1bc`}, `this+0x1bc = 0` (so only the first piece carries the flag word),
  and `this+0x248 = rotate(piece end, +0x180 / +0x188)` (**as read, rotated by +a again, not by -a**: correct only for a in {0, 180 deg}; for the samples a = 0 / pi [U], a probable source quirk).
- no skip: `this+0x25c = i` at the end. (With `this[0x218]` (zigzag back) the cw flag is inverted.)

### 5.3 `BufferMoveLinear 0x1801f0b80(gcode, p, idx)` and `move_lin 0x1801f9d60`
`BufferMoveLinear` pushes {'L', gcode, Pw = rotate(p, +a), feed = FindFeedrate(op, gcode, 0, prev buffered pt, Pw) (0 if the buffer is empty), +0x2a = this+0x1bc}, then `this+0x1bc = 0`, `this+0x25c = idx`, `this+0x248 = p`; asserts if gcode == 1 and the buffer is empty.
`move_lin` (used for the section bridge, P 9): `Pw = rotate(p, +a)`, `feed = FindFeedrate(op, gcode, 0, prev_nc_pt (the global last NCI point), Pw)`, `wr_lin_move(fmt, op, machine, gcode, Pw, feed, cc 0, 1, &this+0x1bc, &ok)`; on success `this+0x25c = idx (= 0 for the bridge)`, `this+0x248 = p`; then the same flat marking with prev = `prev_nc_pt` rotated by -a.

### 5.4 The flat marking ("done" of the horizontal-line list) - exact [D from `BufferCutAlongEnt`; `BufferMoveLinear` / `move_lin` have the same shape]
Applies only for gcode 1. prev = (px, py), cur = (cx, cy) in the cut frame, hl = the list built in RoughArea (P 1: entries {done, idx i}, for the flat record i = part[i-1] -> part[i]).
Guard: `dist(prev, cur) > tol && |py - cy| < tol && hlCount > 0`. For each entry with `V1 = part[i].end`, `V0 = part[i-1].end`:
1. require `|py - V1.y| < tol`.
2. `T1(V1x) = (V1x <= cx - tol) ? (px - tol < V1x) : ((px + tol <= V1x) ? (V1x < cx + tol) : true)`; require T1.
3. `T2 = (V0x <= cx - tol) ? (V0x < cx + tol && px - tol < V1x) : ((px + tol <= V1x) ? (V0x < cx + tol && px - tol < V1x) : true)`; require T2.
4. then `done = 1`.
(Meaning [U]: the horizontal move overlaps the x extent of the flat.) Caveat: the decompiled `BufferMoveLinear` / `move_lin` overwrite the prev slot with `cur.x - prev.x` / `prev.y - cur.y` before the loop, which would make test 1 compare with ~0; `BufferCutAlongEnt` keeps separate variables and gives the rule above, which is the one to port (the aliasing looks like a decompiler artefact [U]).
Reader of `done`: `find_end_of_along_cut` only (5.5).

### 5.5 `find_end_of_along_cut 0x1801f7fc0(op, part, nPart, ang0 = this+0x100, prev (x, y, idx), hlist, &hlCount, end)` - complete (default prm+0x1b9 = 0)
`runsPlus = (P rec1.x <= P recn.x)`; `ang0 = pi` when runsPlus else 0 (`set_overlap_angle`, P 5.1). Repeat:
1. `cur = prev.pt`, `i = prev.idx (0 -> 1)`, `A` = the last direction angle seen (kept across repeats). For `i < end.idx`: for each record i .. end.idx-1: if `dist(cur, part[i].end) > tol`: line: `A = atan2(dy, dx)` in [0, 2pi) (0 when the squared length < 1e-12; `A + tol > 2pi` -> 0); arc: arc from `cur` to `part[i].end` (`constr_arc_new`, nc_tol; stop on failure), reference point = `end.pt` if it lies on that arc (1e-6) else the record end, tangent angles at the reference point and at `cur` (CCW: atan2(rx, -ry), CW: atan2(-rx, ry) of the radius vector, [0, 2pi)); `A = min(startTangent, refTangent)` when runsPlus else `max(...)`. `cur = part[i].end`.
2. Last piece: if `nPart >= end.idx` and `dist(cur, end.pt) > tol`: the direction from `cur` to `part[end.idx].end` (line) or the arc tangent (same min / max rule, with the order of the rule swapped for runsPlus as read) replaces `A`. Otherwise `A` stays.
3. Default `ang0` makes the angle-window tests (89.9 / 90.1 deg = 1.56905 / 1.57254 rad) always take the "horizontal" path, so: **proceed only if `A` is horizontal along the run** - `|A| < 1e-6` when runsPlus, `|A - pi| < 1e-6` when not. Else return unchanged.
4. Proceed: scan the flat list; found iff some entry has `dist(part[idx].end, end.pt) < tol` and `done != 0`. Not found -> return unchanged.
5. Found: `end.idx -= 1`, `end.pt = cur` (the previous contour vertex, `cur` of step 1), and if `dist(prev.pt, end.pt) <= tol` return, else repeat from 1 (the pull-back continues vertex by vertex while the end sits on a done flat and the direction is horizontal along the run).
Effect: a climb that ends with a flat already cut by an earlier move of this pass is shortened to before the flat. **No-op for a climb whose last piece is not horizontal (a wall)** - the pass-1 case of section 2.

## 6 `add_end_cut_position` and the NCI flag word [D]

`CLNciFmt::add_end_cut_position 0x1800bd970(useAuto = prm+0x151, leadOutVec = prm+0xf8 / +0x100)`; `fmt+0x292e` / `+0x2930` = the types of the last / second-last NCI record written
(0 rapid, 1 feed, 2 / 3 arc, 4 dwell, 0x3ea = marker; set by `wr_lin_move`, `wr_arc_move`, `wr_dwell_ss`, `add_rapid_from_prev_pt`):
```
if (type_last < 4 || type_2nd < 4):                       // else nothing
    seek back over the last record;
    if ((!useAuto && |vec.x| < tol && |vec.y| < tol) || type_last < 4):  target = the LAST record, t = type_last
    else:                                                    seek back over one more record; target = the second-last record, t = type_2nd
    flag word of the target:  t < 2 (line)  : the i32/i16 flag at the line's contour-flag field (+0x40, nci_decode.py);  else (arc) the arc's (+0x60)
    if (flag < 0 as i16) flag = 2 else flag |= 2
```
So the end-of-cut bit (**value 2**) goes onto **the last written move when it is a move** - in a normal rough that is the lead-out G1 (or the last cut move when there is no lead-out) - and onto the second-last record only when the last one is not a move (a dwell etc.) and a lead-out vector or `useAuto` exists. The sign-bit rule (a word with bit 15 set is replaced by 2) is as read.

Flag word values (`this+0x1bc`, CLRoughTp): **1** is set once at the start of `RoughArea` (`this+0x1bc = 1`, also `fmt+0x2940 = 1`); it lands on the first pushed `RoughPassType` that reads it - the first `BufferMoveLinear` / `BufferCutAlongEnt`
push of the operation (the first cutting move after the pass start point; the first buffer element itself is built with flag 0) - and is cleared by that push (`+0x2a = this+0x1bc; this+0x1bc = 0`);
`WriteCutList` then writes each element with `this+0x1bc = element.+0x2a` and `wr_lin_move` / `wr_arc_move` (when it splits a move for a rapid via-point the first half gets only `flag & 1`, the second half `flag & 0x2000` and `flag & 0x80`, `wr_lin_move 0x1800c27c0`).
So **bit 0 (1) = first cut of the operation, bit 1 (2) = last cut, 0x80 / 0x2000 are carried but never set by the rough code** (same convention as lathe_finish.md: "rec 2 |= 1 (first cut), rec n |= 2 (last)").
`WriteCutList` zeroes `this+0x1bc` after `BufferPass`; with a buffer of <= 1 element nothing is written and the "first" flag stays 1 for the next pass.
Not decoded: the value of `+0x2a` for the arcs' later pieces (always 0), per-record contour flags (`AddCtourFlagsLathe`).

## 7 `tol_exref` / `nc_tol_exref` [D]

Both are **imports of mccore globals** (`tol`, `nc_tol`; `mclathe.dll` never writes them: no assignment in the dump). They are the system tolerances of the current configuration (config items 1000 and 1008, `FUN_1801bab70`),
defaults from `FUN_1803bc7d0` (decomp/mccore_systol.c), identical to `mc_systol` in viewer/mcam_load.h (`mc_systol_units(metric)`):

| global | config item | inch | metric |
|---|---|---|---|
| `tol_exref` | 1000 | **5e-5** | **5e-5** (same in both units; raised to 2e-8 only if it were < 1e-8) |
| `nc_tol_exref` | 1008 | 0.0001 | 0.002 |
| (`chain_tol` for reference) | 1001 | 0.0001 | 0.002 |
| (`min_arc_length`) | 1003 | 0.0002 | 0.02 |

There is no separate lathe tolerance. All 1e-12 / 1e-5 / 1e-4 / 1e-6 literals in the rough code are unit-blind (the retry offsets of `find_inters_4_boundary` are +-1e-5 and +-1e-4 part units, the arc-on test 1e-6, the "crossing" tests 1e-12).
`FindCtourSections` uses 0.001 as a separate unit-blind threshold (G 4). With `ov` (prm+0x18) = 0.01 in the samples, `ov > tol` holds for inch and metric.

## 8 `trim_ctour_start 0x1800196b0` / `trim_ctour_end 0x1800192f0` (clip the stock copy K to the part ends) [D]

Call (G 3.2 step 13, cut frame, after break arcs): `trim_ctour_start(P rec1 point, K, &kn)` and `trim_ctour_end(P recn point, K, &kn)`, only when `kn > 0`. Let `p` = that part point, `ymaxIdx` = the **first** record index of K whose y is the strict maximum over 1..kn.
**start:** act only if `ymaxIdx != 1 && K[1].y + tol < K[ymaxIdx].y && K[1].y + tol < p.y` (K starts lower than both p and its own peak). Then find the first j = 2..ymaxIdx with `p.y < K[j].y - tol` (none: nothing). Delete the first `j - 2` records (rec 1 deleted each time), so the new rec 1 is the old rec j-1's end point and rec 2 is the old rec j. If `p.y <= K[1].y + tol` return. Else move rec 1 onto the height `p.y` along rec 2:
line: `x1 += (p.y - y1) * (x2 - x1) / (y2 - y1)`, `y1 = p.y`; arc: `ra = (|centre - rec1| + |centre - rec2|) / 2`, `dx = ra * cos(asin((p.y - cy) / ra))`, `x1 = cx + dx` if `cx <= (x1 + x2) / 2` else `cx - dx`, `y1 = p.y`.
**end** (mirror): act only if `ymaxIdx != kn && K[kn].y + tol < K[ymaxIdx].y && K[kn].y + tol < p.y`; find the last j = kn-1 down to ymaxIdx with `p.y < K[j].y - tol`; delete the last `kn - j - 1` records; if `p.y <= K[kn].y + tol` return; else move the last point onto `y = p.y` along the last record (line: `x = xn + (xn - x(n-1)) / (yn - y(n-1)) * (p.y - yn)`; arc: `x = cx - dx` if cw == 0 else `cx + dx`, `ra` mean of the two centre distances).
**No-op when:** K's maximum is at the end being trimmed, or K's end point is within tol of / above `p.y`, or K's peak is not above its end point by more than tol, or no record above `p.y`. For a bar K that already starts / ends at (or above) the part's end heights it does nothing.

## 9 `remove_stock_undercuts 0x1800b3570` (+ `_right_to_left` / `_left_to_right`) [D structure, removal edit D]

`remove_stock_undercuts(K, &n)` (G 3.2 step 3, cut frame): **no-op if `|x_1 - x_n| < tol`**. Else `runsMinus = (x_n < x_1)`; `right_to_left(0, K, n, runsMinus)` then `left_to_right(0, K, n, runsMinus)` (the second works on the mirrored contour via `mirror_ctour`, then mirrors back).
Core (both run the same loop on a contour traversed towards -x: right_to_left reverses K first when it runs +x; left_to_right mirrors): arcs are broken at quadrants first (`break_ctour_arcs_q`, rejoined at the end by `rejoin_ctour_arcs`); with the sentinel option (param 1 = 1, used by the section critical depths, G 7) a record (x_n, 1000.0) is appended and removed again.
For i = 2..n (flags `b3 = b2 = true` initially; `up = (y_{i-1} - tol <= y_i)` = not descending; `fwd = (x_i < x_{i-1})` = moves in the traversal direction when `|dx| >= tol`):
- `up`: `b3 = true`, nothing else.
- descending and `|dx| >= tol` and `fwd`: trigger if `i == 2`, or (`b3` and (`b2` or `angle(rec i-2, i-1, i) >= 0`)); if `b3` and not triggered: `b3 = false`.
- descending and (`!fwd` or `|dx| < tol`): trigger if `i == 2` or (`b3 && b2 && angle >= 0`) else `b3 = b2' = false`.
- trigger: `find_end_of_undercut_forward(K, n, i)`: a horizontal ray from the start point of record i, (x_{i-1}, y_{i-1}), to x = -10000 (traversal towards -x; +10000 in the other direction) is intersected with records i+1..n (line: `l_ints` + point on both; arc: `la_ints` with `pt_on_arc(tol)`), the first record hit gives (point, index j). Found -> `RemoveLatheCtourUndercutForward`: rec i becomes an 'L' ending at the hit point P, records i+1..j-1 are deleted (and j as well when P is within tol of rec j's end; otherwise rec j stays as the remaining piece), `n -= removed`.
(`angle` = `get_angle_between_ctour_moves`, not read; used only inside the trigger conditions.)
**No-op exactly when no triggered search finds a crossing.** Sufficient safe rule for a port: K (cut frame) with `|x_1 - x_n| < tol`, or K unimodal in y along its run (non-decreasing up to its maximum, non-increasing after it) - then every descending record has only lower records after it and no ray at `y_{i-1}` crosses a later record (the ray at the start height of a descending piece cannot meet a later piece that is lower). Refuse a K whose y returns to the start height of an earlier descending piece (a hook, an overhang, a re-rising stock outline) or that has a vertical drop followed by a rise to the same height.
The same function is applied to the part remainder `R` in `GetSectionCriticalDepthsOneWay` (G 7) - there the unimodal rule is applied to R as well (a rising R, or any R whose y never returns to a level it left).

## 10 What a port can now rely on

- Pass 1 of a one-way OD / ID section (section 2): entry and exit are 'I' records from the implied boundary (section 1), the climb is the part contour from the wall hit to the end vertex of the section; for stock-only cuts nothing is climbed; the whole retract (section 3), buffer clean-up (P 3.7), contour following (section 5) and the along-cut end rule (5.5) are specified.
- Intersection list construction is now exact: implied hits (section 1), sort (4.1 complete), duplicate / extra-stock / extra clean-ups (4.2 - 4.4 complete) and the exact conditions under which they are no-ops.
- NCI flag word: bit 0 first cut (first buffered move), bit 1 last cut (last written move), section 6.
- tol = 5e-5 (inch and metric), nc_tol = 0.0001 in / 0.002 mm (section 7).

## 11 Still open (each is a refusal for a port)

1. `lthcc1` with `cc = 0` in `HandleImpliedStockBoundaries` is read as identity (it returns at once unless cutter comp is in computer, per formats/lathe_toolcomp.md); not re-verified. The `enable != 0` line placement (prm+0x1a9 != 0, face dirs 2 / 3 use y) is transcribed but untested.
2. Whether the quoted oracle y of the pass-1 climb (2.3430 etc.) is the part's last vertex: only checkable with the sample part (the code says: section end vertex, section 2).
3. `get_angle_between_ctour_moves` (sign convention) for `remove_stock_undercuts`; `OuterBdryCtour` internals (2026-11-28: decoded, section 13), `apply_maximum_plunge_angle` family, `OptimizeCompInControl` (unchanged from G 12).
4. The section-end `done` marking uses exact x comparisons (3) and the flat marking (5.4) the tolerance tree as read; whether the aliasing in `BufferMoveLinear` / `move_lin` is real (5.4) is not decidable from the C dump (the machine code would settle it).
5. `BufferCutAlongEnt`'s `this+0x248` update after an arc piece rotates by +a (5.2); harmless for a in {0, 180 deg}.
6. add_end_cut_position when the last record is not a move and there is no lead-out vector (writes into a non-move record's field: undefined by the code); `FindFeedrate` of arc pieces uses the final end point (5.2).
7. The NCI record offsets of the flag word beyond lines +0x40 / arcs +0x60 (nci_decode.py), the 0x80 / 0x2000 bits' meaning, and the posted effect of bit 0 / bit 1 for lathe posts.
8. Zigzag, cut method 2, tilt, semi finish, tool inspection, chip break, pinch turn: not read (as in P / G).


## 12 / 13: remaining-stock mode and the stock from the op's stock polygon (decoded 2026-11-28, branch lathe-subloops; 13 ported 2026-12-17)

**2026-12-17**: section 13 is ported for opcode 0x3c with op +0xb68 = 1 and no remaining-stock mode (lathe_appbdry.c `lab_rough_outer_bdry`, the lead
lines through `lab_adjust_ctour_ee`; debug LATHE_ROUGH_DEBUG=1) and the lower turret's tool plane (rows (0,-1,0) (0,0,-1) (1,0,0): the view-frame moves
turned by XY_to_lathe at the end). Checked: TUTORIAL #1 op 2 (.mcam / .mcx-9). Section 12 is ported too (2026-12-17, branch lathe-engines): FindOverlapAreas with its callees,
CompStock's OptimizeCompInControl (lathe_finish.c lathe_opt_comp over ccomp_pock_from_ctour), the loop over the areas (the second and later ones approached with
CalcRapidPts) and over the sections with the bridge (lathe_rough_passes.md 9; also for a Rough without remaining stock). millturn.mcam_8 op 7 = its stored NCI
(63 moves, max 1.6e-10) and leaves the stored stock. Still refused: a stock that is not unimodal in y (remove_stock_undercuts).
`LATHE_ROUGH_DEBUG=1` prints the areas.

Read-only decode for millturn.mcam_8 op 7 (ID Rough, op +0xb68 = 1, prm +0x2e8 = 1, no chained stock). Section 12 = the area finder and every
reader of `this[0x120]`; section 13 = `OuterBdryCtour` (the stock ctour from the op's stock polygon). Section / subsection numbers inside them
("section 6.1", "(5.2)") refer to their own subsections (12.6.1, 13.5.2 ...). Labels and citations as above.

**Correction to both lists of NOT DECODED callees below** (checked 2026-11-28 with `objdump -p mclathe.dll`): `line_arc_ints`, `arc_arc_ints`,
`ln_ln_ints2`, `C3dLine::LineIntersect`, `RotatePt`, `PtsTo2DArc` and `BOUNDARYCLASS::CheckPointOnBoundary` are **MCMachineDef.dll** exports, and
all of them are in its dump `~/mastercam-re/work/lathe/mdef/mdef_all.c` (`C3dLine::LineIntersect @ 0x18002acc0`, `CheckPointOnBoundary @ 0x1800311a0`,
`PtsTo2DArc @ 0x180046440`, `RotatePt @ 0x1800edd70`, `arc_arc_ints @ 0x180158bc0`, `line_arc_ints @ 0x180159630`, `ln_ln_ints2 @ 0x180159bf0`):
dumped, **not read yet** [N]. `arc_2d_to_3d`, `IsMetric`, `is_turret_top`, `restrict_angle` are MCCore.dll, `world_to_view` Mastercam.dll: [N].

(Ported 2026-12-17, see above; the global g_distTol of the intersection primitives is taken as the system tolerance: inferred [U], the symbol's
initialisation was not read.)

Scope: everything that `this[0x120] != 0` changes in Mastercam 2017 lathe Rough (mclathe.dll), and the area finder
`CRoughTpGeometry::FindOverlapAreas` with all its callees. Source: `decomp/mclathe_all.c` (main checkout, local only) and
`objdump` of `~/mastercam-re/files/mclathe.dll` where noted. Citations are `Name 0xaddr` (mclathe image addresses).
Labels: **[D]** read in the code, **[D-asm]** read in the disassembly, **[U]** by use (inferred), **[N]** NOT DECODED.
`tol` = `*tol_exref` (IAT 0x1802dd078), `nctol` = `*nc_tol_exref`. Ctours are 1-based arrays of 0x60-byte `ctour_rec`
(+0 / +8 end point x / y, +0x10 / +0x18 arc centre, +0x20 CW byte, +0x21 type 'L' / 'A'; rec 1 = start point) as in
`formats/lathe_rough_geometry.md` 1. "Record i" = the element from vertex i-1 to vertex i; "vertex i" = rec i's end point.
`R` = raw part (geom +0x30, n at +0x38), `RS` = raw stock (+0x50, +0x58), `P` = comp part (+0x40, n +0x48, capacity +0x4c),
`S` = comp stock (+0x60, m +0x68, capacity +0x6c). All capacities are 2000 (`InitVariables 0x1801ed8b0` [D]: each buffer
`AllocCtourRecMemNormal(0x7d1)`, the i32 after each count = 2000).
Corrections / refinements of `formats/lathe_rough_geometry.md` are collected in section 12.

### 12.0. Summary

- Mode flag [D] `bnci_lrough 0x180126a80`: `this[0x120] = 1` iff op type (ent+0x6c) in {0x3c, 0xd2, 0xdc} and op+0xb68
  (ent+0xbd0) == 1 and prm+0x2e8 (ent+0x1510) == 1; otherwise 0. Passed as the `char` argument of `GetAllGeometry`, which
  forwards it to `DefineStockCtour` (gate), `CompPart`, `CompStock`, `FindRemainingStock`.
- Fully decoded: `FindRemainingStock`, `FindOverlapAreas`, `FindFirstOverlapArea`, `FindNextOverlapArea`,
  `CheckCompDirection` / `Forward` / `Reverse`, `RemoveAreasOfNoStock`, `RemoveAreasOfAir`, `FindAllSurfaceAreas`,
  `FindRemainingStockArea`, `CtourToPts`, `PolylineArea2D` (+ `GetNextPolylineIndex`, `TriangleArea2D`), `FindTangentVector`,
  `ValidateCtour`, `IntersectionCtourCtour`, `IntersectionLineCtour`, `IntersectionArcCtour` (rules per result code),
  `LineLineIntersect` (code mapping), `insert_ctour_rec`, `delete_ctour_rec`, `delete_ctour_coincident_pts`, `copy_ctour`,
  the area CArray (append / remove), and every `this[0x120]` reader (bnci_lrough, CompBoundaries, RoughArea, SemiFinish).
- Blocks / risk for a port: the mccore intersection primitives behind the splitting step (`C3dLine::LineIntersect` result
  types, `line_arc_ints`, `arc_arc_ints` return codes / parameter layout, `constr_ns_arc` / `a_2d` layout, `RotatePt` sign)
  are [N] - the crossing case (one proper intersection) is unambiguous by use, the tangent / collinear-overlap cases are not;
  `IsMetric` [N] (trivial); `CompStock` in this mode always calls `OptimizeCompInControl(.., compType 1, ..)` (decoded in
  `formats/lathe_plunge_lthcc1.md` 7, runs on the mccore `ccomp_pock_from_ctour` substitute); the stock itself for op 7
  (`OuterBdryCtour`, other agent).

### 12.1. Data: the area list (CRoughTpGeometry +8, CArray of 0x28-byte `OneArea`) [D]

CArray header at geom+8: +0x10 data pointer (= geom+0x10), +0x18 count (i64, = geom+0x18), 0-based.

| off | type | meaning | written by |
|---|---|---|---|
| +0x00 | i32 | first part vertex (index into P) | append |
| +0x04 | i32 | last part vertex | append |
| +0x08 | i32 | first stock vertex (index into S) | append |
| +0x0c | i32 | last stock vertex | append |
| +0x10 | f64 | area of the region (>= 0) | FindAllSurfaceAreas |
| +0x18 | f64 | y range (ymax - ymin) of part range + stock range, cut frame | FindAllSurfaceAreas |
| +0x20 | f64 | x range (xmax - xmin), cut frame | FindAllSurfaceAreas |

- Append `FUN_1801edf40(arr, count, &rec)` [D]: SetAtGrow at index = count (grows via `FUN_1801edfb0`), copies 0x28 bytes from
  the caller's stack record. The callers fill only +0..+0xf (`CONCAT44(last, first)` pairs: low dword = first); +0x10..+0x27 are
  whatever is on the stack until `FindAllSurfaceAreas` writes them [D].
- Remove `FUN_1801edbe0(arr, idx, 1)` [D]: RemoveAt(idx) (memmove of the tail, count - 1).
- bnci_lrough reads +0 / +4 / +8 / +0xc only [D].
- "Range" of an area: part records first+1 .. last (vertices first .. last) and stock records likewise; both ranges start and end at
  points the part and the stock share (within tol) [U from 4 / 5].

### 12.2. FindRemainingStock 0x1801ed1e0 (op, tool, char mode) [D]

```
delete_ctour_coincident_pts(P, &n, tol); delete_ctour_coincident_pts(S, &m, tol)
if mode == 0: append {1, n, 1, m}; return 1          (one area: the whole part and stock)
else:          return FindOverlapAreas(op, tool)      (0 -> GetAllGeometry fails)
```

### 12.3. FindOverlapAreas 0x1801ecff0 (op, tool) [D]

```
ValidateCtour(P, n) == 0 -> assert 0x4ba (continue)        ValidateCtour(S, m) == 0 -> assert 0x4bb (continue)
if !IntersectionCtourCtour(P, &n, cap = geom+0x4c, S, &m)  return 0     (P split at every crossing with S, 6.1)
if !IntersectionCtourCtour(S, &m, cap = geom+0x6c, P, &n)  return 0     (S split at every crossing with the split P)
delete_ctour_coincident_pts(P, &n, tol); delete_ctour_coincident_pts(S, &m, tol)
done = 0; a = 0; b = 0
if !FindFirstOverlapArea(op, tool, &a, &b, &done) return 0
if !done:
    k = 0 (i16)
    loop: if k > 9999 break; k++; if !FindNextOverlapArea(op, tool, &a, &b, &done) return 0; until done
    if k == 10000: assert 0x4ee, return 0
if !RemoveAreasOfNoStock(op) return 0
return RemoveAreasOfAir(op) != 0
```
Note: P and S stay modified (split, coincident points removed) in the geometry object; bnci_lrough copies the area ranges
out of these modified arrays [D].
Note: P and S are walked in increasing index together (4, 5); nothing here reverses S. The code assumes both run from the same
side (part start side) [U]. (`DefineStockCtour` builds the stock that way [D]; the `OuterBdryCtour` stock [N here].)

### 12.4. FindFirstOverlapArea 0x1801ec770 (op, tool, long &a, long &b, char &done) [D]

```
found = 0
if n > 1:
    for ip = 1 .. n-1, while !found:              (vertex n and vertex m are NOT tested)
        for js = 1 .. m-1, while !found:
            if |S[js] - P[ip]| < tol: found = 1; a = ip; b = js
if found:
    if a > 1 and b > 1 and |RS[1] - R[1]| < tol:                        (RAW stock start == RAW part start)
        if !CheckCompDirection(op, a, b, reverse = 1, &air): assert 0x3cc; return 0
        if !air: append {1, a, 1, b}; return 1                            (done stays 0; a, b unchanged)
    return FindNextOverlapArea(op, tool, &a, &b, &done)
else (no shared vertex, or n <= 1):
    if |RS[1] - R[1]| >= tol or |RS[nRS] - R[nR]| >= tol: done = 1; return 1     (no area at all)
    if !insert_ctour_rec(P, &n, 1, cap 2000): return 0          (P = [old rec 1 copy, old rec 1, old rec 2, ...])
    P[1].xy = S[1].xy                                           (P now starts at the stock start)
    if !CheckCompDirection(op, 1, 1, reverse = 0, &air): assert 0x3ac; return 0
    delete_ctour_rec(P, &n, 1)                                  (P restored exactly)
    if !air: append {1, n, 1, m}
    done = 1; return 1
```
Meaning [U]: the part and the stock share no vertex (e.g. the comp part was offset by the stock to leave away from a stock
that touched the raw part at both ends): if the raw part and raw stock meet at both ends the whole part / stock is one area,
unless the stock lies on the "air" side.

### 12.5. FindNextOverlapArea 0x1801ecb20 (op, tool, long &a, long &b, char &done) [D]

```
i = a; sStart = b
loop:                                                   -- phase 1: skip the run of coincident LINE records
    if i >= n or b >= m: done = 1; return 1
    a = i + 1; b = b + 1
    if |S[b] - P[a]| >= tol or P[a].type == 'A' or S[b].type == 'A': break
    sStart = b; i = a
pStart = i                                              (last shared vertex of the run; a = pStart+1, b = sStart+1)
found = 0                                               -- phase 2: next shared vertex
for ip = a .. n (inclusive), while !found:
    for js = b .. m (inclusive; b fixed = sStart+1), while !found:
        if |S[js] - P[ip]| < tol: found = 1; endP = ip; endS = js
if found:
    if pStart < endP and sStart < endS:                 (always true given the loop bounds)
        append {pStart, endP, sStart, endS}; a = endP; b = endS; return 1
    return 1                                            (unreachable)
if |RS[nRS] - R[nR]| < tol and pStart < n and sStart < m:   (RAW ends meet)
    append {pStart, n, sStart, m}; a = n; b = m
return 1                                                (done not set: the next call ends at phase 1)
```
(The inner phase-2 loop is unrolled by 4 in the binary; the order of tests is js ascending, identical to the plain loop [D].)
A coincident pair of records that is an arc on either side is not skipped: phase 2 then finds the very next vertices and the
two records bound an area of their own (an arc against a line / arc between the same two points) [D].
Area order = order of discovery: FindFirst's {1, a, 1, b} (if any), then by increasing part index [D].

### 12.6. Splitting the two contours at their intersections

#### 12.6.1 CLChainAndCtour::IntersectionCtourCtour 0x180013450 (A, long &na, long capA, B, long &nb) [D]
```
delete_ctour_coincident_pts(B, &nb, tol)
for i = 2 .. nb (nb re-read each time):
    delete_ctour_coincident_pts(A, &na, tol)
    ValidateCtour(A) / ValidateCtour(B) failures: asserts 0xcf9 / 0xcfa only
    if na + 2 == capA: assert 0xd00; return 0
    B record i is 'L': L = (B[i-1] -> B[i]); if |L| >= tol: if !IntersectionLineCtour(L, A, &na, capA) return 0
                       (|L| < tol: skipped)
    B record i is 'A': arc = constr_ns_arc(B[i-1], B[i], centre B[i].+0x10, cw B[i].+0x20, nctol)
                       failure: assert 0xd25, skipped; else if !IntersectionArcCtour(arc, A, &na, capA) return 0
    other type: assert 0xd30; return 0
return 1
```
Only A is modified (vertices inserted); B is only cleaned of coincident points.

#### 12.6.2 Splitting primitive (insert_ctour_rec 0x1800186e0 [D] + overwrite)
`insert_ctour_rec(c, &n, k, cap)`: fails (assert 0x5e2, returns 0) if cap > 0 and n == cap - 1; if k <= n records k..n move to
k+1..n+1 (rec k is duplicated); n += 1. The callers then overwrite only the x / y of rec k with the intersection X, so record k
becomes (vertex k-1 -> X) and record k+1 (X -> old vertex k), both keeping the original type, centre and CW flag (an arc is
split into two arcs on the same centre) [D].
Notation below for one A record i: Sv = vertex i-1, Ev = vertex i; R(t) = -1e-7 <= t <= 1.0000001; far(X) = |X - Sv| > tol
and |X - Ev| > tol (strict, both). X1 / X2 = the intersection points (stack p_2d[2]), p0..p3 = the double[4] parameter
array the primitive fills. "insert X at k" = 6.2.

#### 12.6.3 IntersectionLineCtour 0x1800136e0 (l_2d L, A, &na, cap) [D, D-asm]
ValidateCtour(A) assert 0xa44 only. If |L| < tol: return 1 (nothing). For i = 2 .. na (na re-read; i is advanced past
inserted records as stated):
- A record i is 'L' with |Ev - Sv| >= tol: code = `LineLineIntersect(L, seg(Sv, Ev), X, p, tol)` (6.6). Codes <= -4 and the
  codes -1, 1..4 do nothing.
  - code 0 (one point): if R(p0) and R(p1) and far(X1): insert X1 at i.
  - code -2 / -3 (two points) [D-asm 0x180013a7b..0x180013e6f]:
    - if R(p0) and R(p2) and R(p1) and R(p3) and far(X1) and far(X2): insert the one nearer to Sv at i and the other at i+1
      (`|X1 - Sv| <= |X2 - Sv|` -> X1 first); i += 1 extra.
    - else: first = 0; if R(p0) and R(p2) and far(X1): insert X1 at i, first = 1. Then if R(p1) and R(p3) and far(X2):
      insert X2 at i + first (first: i += 1).
      (Pairing read from the disassembly: X1 needs p0 and p2, X2 needs p1 and p3 - unlike the arc branches below, which pair
      (p0, p1) / (p2, p3). Ported literally; given the parameter layout of 6.6 this looks like a slip in the original.)
- A record i is 'A': arc = constr_ns_arc(Sv, Ev, centre, cw, nctol) (failure: assert 0xaf4, skip); code =
  `LineArcIntersect(L, arc, X, p, tol)` (= `arc_2d_to_3d` + mccore `line_arc_ints`).
  - code -1 or +1 (one point): R(p0) and R(p1) and far(X1) -> insert X1 at i.
  - code 2 (two points): both (all four in R, far both) -> nearer to Sv first, i += 1 extra; else X1 alone if R(p0), R(p1),
    far(X1) (then: if |X2 - Sv| < tol or |X2 - Ev| < tol stop for this record); X2 if R(p2), R(p3), far(X2), at i + first.
  - other codes: nothing.
- other type: assert 0xb83; return 0.
- i += 1. After the loop ValidateCtour assert 0xb89 only. Return 1 (0 only on insert failure / bad type).

#### 12.6.4 IntersectionArcCtour 0x1800124e0 (a_2d arc, A, &na, cap) [D]
Same loop and rules with the roles swapped:
- A record i 'L' (|Ev - Sv| >= tol): `LineArcIntersect(seg(Sv, Ev), arc, X, p, tol)`: code -1 / +1 one point (p0, p1, far);
  code 2 two points: both if all four in R and far both (nearer to Sv first, i += 1); else X1 if R(p0), R(p1), far(X1); then
  stop if X2 within tol (`<`) of Sv or Ev; X2 if R(p2), R(p3), far(X2) at i + first.
- A record i 'A': constr_ns_arc (failure: assert 0xc54, record skipped, loop continues); `ArcArcIntersect(arc, a2, X, p, &cnt,
  &flag, tol)` (= two `arc_2d_to_3d` + mccore `arc_arc_ints`): code 5 and flag == 0: one point (R(p0), R(p1), far) ; code 6
  and flag == 0: two points, same both / X1 (p0, p1) / X2 (p2, p3) structure; anything else (incl. flag != 0): nothing.
- other type: assert 0xcd8, return 0. Final ValidateCtour assert 0xcde. Validation asserts (0xc21, 0xc3d, ...) after an insert are asserts only; the loop continues.

#### 12.6.5 What the splitting means for a port [U]
For contours that cross properly (one transversal intersection per element pair) the effect is exact and simple: every
crossing point of A with an element of B that is not within tol of an existing A vertex becomes a new A vertex. After both
calls (P split by S, then S split by the split P) every crossing is a vertex of both, so the shared-vertex walk of 4 / 5 sees
it. Tangencies and collinear overlaps follow the two-point rules above, whose codes depend on mccore (6.6, [N]).

#### 12.6.6 LineLineIntersect 0x1800147c0 (l_2d l1, l_2d l2, p_2d X[2], double p[4], tol) [D]
Builds two `C3dLine(l, 10, 1)` and calls `C3dLine::LineIntersect` (mccore / shared, [N]) which returns a type and a vector of
`CIntersectionPoint` (0x40 bytes: point at +0x18, `TThis` / `TOther` = parameter on l1 / l2). Type -> code:
1 -> -4; 2 -> 2; 3 -> 4; 4 -> -1; 5 -> -2; 6 -> -3; 7 -> 0 (X1 = point 0, p0 = TThis, p1 = TOther); 8 -> 3; other -> -5.
Types 4 / 5 (two points): X1 = the point nearer (Euclid) to l1's start, p = [TThis(X1), TOther(X1), TThis(X2), TOther(X2)].
Type 6: of four points it picks one with TOther in (-1e-7, 1.0000001) (index 0 or 1; assert 0x9ba if neither) and one with
TThis in that range (index 2 or 3; assert 0x9c5), ordered by distance to l1's start, same p layout. Meaning of types 1..8
[N] (by use: 7 = single crossing point; 4 / 5 / 6 = overlap variants).

### 12.7. CheckCompDirection 0x1801eb4e0 (op, long ip, long js, char reverse, char &air) [D]
`reverse ? CheckCompDirectionReverse(op, ip, js, &air) : CheckCompDirectionForward(op, ip, js, &air)`. Returns 0 only when
`FindTangentVector` fails (null pointer) or an allocation fails. `air = 1` means: the stock leaves the shared vertex on the
wrong side of the part for the comp side op+0x56a (no material there) [U from its use in 4 / 8].

#### 12.7.1 FindTangentVector 0x180011950 (rec a, rec b, char atStart, p_2d &v) [D]
v = 0. Null a or b: assert 0x406, return 0. b.type 'L': v = b.xy - a.xy (NOT normalised: |v| = segment length).
b.type 'A': q = (atStart ? a.xy : b.xy) - b.centre; v = RotatePt(q, about z, b.CW ? -pi/2 : +pi/2) (|v| = radius;
RotatePt is mccore [N]; by use the usual counter-clockwise rotation, so v is the direction of travel). Other type: v = 0,
returns 1.

#### 12.7.2 CheckCompDirectionForward 0x1801eb510 [D]
```
air = 0
p = FTV(P[ip], P[ip+1], 1)                      (fail: assert 0x2fa)
if |p| < 0.001: for k = ip+1 while k < n: p = FTV(P[k], P[k+1], 1) (fail 0x308); if |p| >= 0.005 break
s = FTV(S[js], S[js+1], 1)                      (fail: assert 0x316)
if |s| < 0.001: for k = js+1 while k < m: s = FTV(S[k], S[k+1], 1) (fail 0x325); if |s| >= 0.005 break
c = p.x * s.y - p.y * s.x
if |c| < 1e-6:
    if S record js+1 is not 'A': return 1                       (air = 0)
    s = FTV(S[js], S[js+1], 0)  (tangent at the arc's END; fail 0x33f); c = p.x * s.y - p.y * s.x   (same p)
    if |c| < 1e-6: return 1
air = (op+0x56a == 0) ? (c < 0) : (c > 0)
return 1
```
(The 0.001 test starts the search, 0.005 ends it; if no vector reaches 0.005 the last one computed is used.)

#### 12.7.3 CheckCompDirectionReverse 0x1801eb8f0 [D]
```
air = 0
Pr = copy of P records 1..ip (AllocCtourRecMemNormal(ip + 2); fail assert 0x265), rec 1 type 'L', lreverse_ctour
Sr = copy of S records 1..js (fail 0x26c), rec 1 type 'L', lreverse_ctour          (copy fail: 0x273 / 0x27b)
p = FTV(Pr[1], Pr[2], 1)  (fail 0x289)
if |p| < 0.001: k = 2; while k < nPr: p = FTV(Pr[k], Pr[k+1], 1) (fail 0x297); k++; stop when |p| >= 0.005
s = FTV(Sr[1], Sr[2], 1)  (fail 0x2a7)
if |s| < 0.001: k = 2; while k < nSr: s = FTV(S[k], S[k+1], 1) (fail 0x2b5); k++; stop when |s| >= 0.005
      ^^^ the fallback reads the ORIGINAL comp stock S (geom+0x60), not the reversed copy Sr (literal; looks like a bug)
c = p.x * s.y - p.y * s.x
if |c| >= 1e-6: air = (op+0x56a == 1) ? (c < 0) : (c > 0)
return 1                        (no arc retry, unlike Forward; the copies are freed only on this success path)
```
copy_ctour 0x180017330 [D]: n < 2 -> out n = 0, returns 1; else memcpy of records 0..n, out n = n.
lreverse_ctour 0x180018a50 [D]: the usual 1-based reverse (types / centres / CW flags shifted one record, arc CW flags
inverted, rec 1 'L').

### 12.8. RemoveAreasOfAir 0x1801ed950 (op) [D]
```
if count == 0 return 1
for idx = 0 .. count-1 (count re-read):
    ok = CheckCompDirection(op, area[idx].firstP, area[idx].firstS, 0 (forward), &air)
    if !ok: if !CheckCompDirection(op, area[idx].lastP, area[idx].lastS, 1 (reverse), &air) return 0
    if air: RemoveAt(idx); idx -= 1
return 1
```
So in practice (the forward check never fails): an area is dropped when, at its first shared vertex, the stock's first record
turns to the "air" side of the part's first record (7.2).

### 12.9. RemoveAreasOfNoStock 0x1801eda90 (op) [D]
```
if count == 0 return 1
if !FindAllSurfaceAreas(op) return 0
thrA = thrL = IsMetric() ? 0.025 : 0.001          (0x3f9999999999999a / 0x3f50624dd2f1a9fc)
if op type (op+4, i16) == 0x48 and op+0x11f8 < 0.01: thrA *= 0.01; thrL *= 0.01      (not a rough op type)
idx = 0
while idx < count:
    if area[idx].+0x10 < thrA or area[idx].+0x18 < thrL or area[idx].+0x20 < thrL: RemoveAt(idx)
    else idx += 1
return 1
```
(Strict `<`; the area threshold and the length threshold are the same number: 0.025 mm(^2) metric, 0.001 in(^2) inch.)

### 12.10. FindAllSurfaceAreas 0x1801ec350 (op) [D]
```
if count == 0 return 1
rotate_lctour(P, (cos -a, sin -a) = geom+0xd18/+0xd20); rotate_lctour(S, same)          (to the cut frame, IN PLACE)
for k = 0 .. count-1:
    nP = lastP - firstP + 1; nS = lastS - firstS + 1
    tP = AllocCtourRecMemNormal(nP + 2) (fail: assert 0x209, return 0); tS = Alloc(nS + 2) (fail 0x210)
    copy_ctour(base = P + (firstP-1) records, tP, nP) -> tP rec 1 = P vertex firstP, records firstP+1..lastP; (fail 0x219)
    tP rec 1 type = 'L'; same for S -> tS (fail 0x223), tS rec 1 type 'L'
    if !FindRemainingStockArea(tP, nP', tS, nS', &area[k].+0x10): free, return 0
    find_2_ctour_range(tP, nP', tS, nS', &xmax, &xmin, &ymax, &ymin)
    area[k].+0x20 = xmax - xmin; area[k].+0x18 = ymax - ymin
    free tP, tS
rotate_lctour(P, geom+0xd28/+0xd30); rotate_lctour(S, same)                              (back to the world, IN PLACE)
return 1
```
Port note [D]: P and S are rotated to the cut frame and back in place, so their coordinates change by the rounding of the two
rotations (exact when a = 0, i.e. side 'D' with angle 0: cos 1, sin -0; not exact for 'U' (a = pi)). bnci_lrough later copies
the area ranges from these round-tripped arrays.

#### 12.10.1 FindRemainingStockArea 0x1801ed2c0 (tP, nP, tS, nS, double &area) [D]
```
pts = CArray<p_2d> (grow-by 100)
if !CtourToPts(tP, nP, pts) -> return 0
lreverse_ctour(tS, nS); ok = CtourToPts(tS, nS, pts) (appends); lreverse_ctour(tS, nS)  (restored);  !ok -> return 0
area = PolylineArea2D(pts); return 1
```
The polygon = the part range from its first to its last shared vertex, then the stock range backwards (its first point equals
the part's last point, a zero-length edge; the polygon closes implicitly back to the start).

#### 12.10.2 CtourToPts 0x1800112a0 (c, n, CArray<p_2d> &pts) [D]
```
if n < 2: assert 0x26a; return 1   (no points added, success)
append c[1].xy
for i = 2 .. n:
    c[i].type == 'L': append c[i].xy
    else (any other type, sampled as an arc): arc = constr_ns_arc(c[i-1], c[i], c[i].centre, c[i].CW, nctol); failure: assert 0x28c, return 0
         r = arc+0x10, a0 = arc+0x18, sw = arc+0x20  (a_2d layout [U]: radius, start angle, signed sweep)
         d = sqrt(0.016 / r)
         if |d| <= 1e-6: k = 1 else k = (i16) round_half_away(|sw / d|); if k < 1: k = 1
         t = 0; repeat k times: t += sw / k; append (c[i].cx + r cos(a0 + t), c[i].cy + r sin(a0 + t))
return 1
```
(The centre comes from the record, r / angles from constr_ns_arc. d is the chord
angle for a sagitta of about 0.002 (sqrt(8 * 0.002 / r)) [U]; t is accumulated, the last sample is the arc end up to rounding.)

#### 12.10.3 PolylineArea2D 0x180014e40 -> 0x180014e60 (pts, short &sign) [D]
N = point count; i5 = next(0) = 1; i6 = next(1) = 2; sum = 0; repeat N - 2 times: sum += TriangleArea2D(pts[0], pts[i5],
pts[i6]); i5 = next(i5); i6 = next(i5). next(j) = j + 1, or 0 when j + 1 > N - 1 (`GetNextPolylineIndex 0x180012280`).
TriangleArea2D 0x180015ad0 = ((c.y - a.y)(b.x - a.x) - (b.y - a.y)(c.x - a.x)) / 2. sign = -1 if sum < -tol, 0 if sum >= tol,
1 otherwise (unused here). Returns |sum| (fan triangulation from point 0 = the shoelace area of the closed polygon).

### 12.11. Helpers [D]
- `delete_ctour_coincident_pts 0x1800173d0 (c, &n, eps)`: i = 1; while i < n: if |v[i+1] - v[i]| >= eps: i++ else
  delete_ctour_rec(c, &n, i+1) (the LATER record goes, with its type / centre; i stays).
- `delete_ctour_rec 0x180017630 (c, &n, k)`: if k < n: records k+1..n move to k..n-1; n -= 1 (k >= n: n -= 1 only).
- `ValidateCtour 0x180015b10 (c, n)`: n == 0 ok; n == 1 fail (assert 0x912); rec 1 'A' fail (0x919); |rec 1 x| > 999999 or
  |y| > 999999 fail (0x924); for i = 2..n: 'L' with |x| or |y| > 999999 fail (0x933); 'A' with |x|, |y|, |cx|, |cy| > 999999
  (0x93f) or constr_ns_arc(v[i-1], v[i], centre, cw, nctol) failing (0x948) fail; other type fail (0x94e). In this mode its
  result only produces asserts (3, 6.1, 6.3, 6.4).

### 12.12. Every place this[0x120] changes behaviour

#### 12.12.1 bnci_lrough 0x180126a80 [D]
- Sets the flag (0 first, then 1 under the condition of 0). No other test before GetAllGeometry.
- Area count == 0 after GetAllGeometry (possible only in this mode, e.g. all areas removed, or FindFirst's "no shared vertex
  and raw ends do not meet"): `post_warning(0x6410)` and the op fails (no NCI; FreeCtourRecMem, returns 0).
- Per area idx (0 .. count-1, same loop as the normal mode): c8 = copy of P vertices firstP..lastP (`copy_ctour` from base
  P + (firstP-1) records, count lastP - firstP + 1; rec 1 type 'L'); c0 = copy of S firstS..lastS (rec 1 type 'L';
  count < 2 -> 0). Then:

| item | this[0x120] == 0 | this[0x120] != 0 |
|---|---|---|
| rawStart / rawEnd (CompBoundaries p5 / p6) | raw part R rec 1 / rec nR | c8 rec 1 / rec n (the area's comp part ends) |
| max / min points (p7 / p8) | `find_2_ctour_range(c8, c0)` when the RAW stock count (geom+0x58) >= 2, else `find_ctour_range(c8)` | `find_2_ctour_range(c8, c0)` when c0 count >= 2, else `find_ctour_range(c8)` |
| `top` (CompBoundaries p4) | ymax of c8 in the cut frame; with c0 when c0 count > 1 (max, strict `<` replace) | same, with c0 when c0 count > 0 |

  (The c0 count is 0 or >= 2 after copy_ctour, so the two `top` tests are equivalent; the min / max test differs only if the
  raw stock has >= 2 records while the area's stock range is empty, which cannot happen for a FindNext area [U].)
- Everything else in the loop (CompBoundaries, RoughArea with pdef, SemiFinish, assert 0x286 / 0x28d) is identical; there is
  no extra logic between areas in bnci_lrough [D]; each area runs RoughArea's own end-of-area moves.

#### 12.12.2 GetAllGeometry 0x1801ed430 [D] (confirms lathe_rough_geometry.md 2.1 step 6)
`if mode && !DefineStockCtour() fail`; then vtable +8 CompPart(op, prm, tool, mode), +0x10 CompStock(.., mode),
`FindRemainingStock(op, tool, mode)`. DefineStockCtour acts only when the raw stock count < 2 (no chained stock and no
OuterBdryCtour ctour). For millturn op 7 (stock polygon present) it does nothing [U: depends on OuterBdryCtour succeeding].

#### 12.12.3 CompPart 0x1801ebd30 [D]
After apply_maximum_plunge_angle and lthcc1 (both modes): mode != 0 -> `lthcc0(op, 'R', P, 1, &n, &arcs, r = 0.0,
stockX = prm+0x38, stockZ = prm+0x40, side op+0x56a, 0, 1, 0, angle = -geom+0xd10, hint = v_z_exref (as p_2d: (0,0)), &ok)`;
ok == 0 -> CompPart fails (GetAllGeometry fails). So the overlap areas are computed between the part offset by the stock to
leave and the stock. Then (both modes) OptimizeCompInControl if cc_in_control(op+0x568) and op+0x56c.

#### 12.12.4 CompStock 0x1801ebf60 [D]
Raw stock count < 2: nothing. Else copy RS -> S; **mode != 0: `OptimizeCompInControl(S, &m, compType = 1 (constant),
op+0x56a, op+0x4c0)`** - not gated by the op's cc type or op+0x56c, so it runs whenever op+0x4c0 >= tol
(`lathe_plunge_lthcc1.md` 7: offset out then back by d = op+0x4c0, identity unless the stock has features narrower than d);
then (both modes) cut frame, break_ctour_arcs_q, back.

#### 12.12.5 CompBoundaries 0x1801fa550 [D] (three tests)
- lthcc0 on the part P: stockX / stockZ = (0.0, 0.0) instead of (prm+0x38, prm+0x40) (other arguments unchanged: r =
  *param_3, flags (0, 1, K count > 0), angle -this+0x108).
- lthcc0 on the stock copy K (when K count > 0): stocks (0.0, 0.0) likewise (flags (0, 0, 0)).
- After the stock translation `xlate_lctour(S, ..)`: mode != 0 -> `prm+0x198 = 1` (byte written into the op's prm copy; it
  then enables SetImpliedBoundary when prm+0x1a8 in {1,2} and prm+0x1a9 != 0, and disables RoughArea's implied-boundary start
  record (`lathe_rough_geometry.md` 3.2 step 10 / 5 step 4)). It stays 1 for the following areas [U: same prm object].

#### 12.12.6 RoughArea 0x1802016b0 [D] (top, this+200 / this+0x360)
top = ymax(P). If K count (param_7) > 0:
- mode 0: y = ymax(S) (param_4 = translated stock); if top + tol < y: top = y.
- mode != 0: yK = ymax(K) (param_6), yS = ymax(S); if top < yS: top = yS; then if top < yK: top = yK (strict, no tol).
this+0x360 = top. (S's ymax is read only when K count > 0 in both modes.)

#### 12.12.7 SemiFinish 0x1802029e0 [D] (not target)
Stock to leave passed to `CLFinishTp::OffsetContour`: mode 0: (prm+0x1e8, prm+0x1f0); mode != 0: (prm+0x1e8 - prm+0x38,
prm+0x1f0 - prm+0x40) (the rough stock to leave already applied in CompPart).

#### 12.12.8 Other readers
Grep of the dump (`this[0x120]` in CLRoughTp / CRoughTpGeometry / unnamed rough helpers) and of the disassembly of
0x1801eb000-0x180204000 (`BYTE PTR [reg+0x120]`) finds only the sites above (CompBoundaries 0x1801fa7eb / 0x1801fa92d /
0x1801fad0c, RoughArea 0x180201969, SemiFinish 0x180202b8e) plus bnci_lrough [D]. The other `+0x120` accesses in that range
are stack slots or other objects (e.g. `FUN_1801eebd0`, CToolInspection). The geometry object has no flag of its own: the
mode reaches it only as the `char` argument [D]. (`CLathePinchTurnTp::bnci_pinch_turn 0x1800decc0` passes its own this[0x120]
to GetAllGeometry - other toolpath.)

#### 12.12.9 Refinements of formats/lathe_rough_geometry.md
- 1 `OneArea`: add +0x10 area, +0x18 y range, +0x20 x range (cut frame), written by FindAllSurfaceAreas (1 here).
- 2.4 "FindOverlapAreas ... NOT DECODED": decoded here (3-11). CompStock's OptimizeCompInControl call in this mode is
  unconditional with compType 1 (12.4). CompPart's lthcc0 failure fails the geometry (12.3).
- 3.1: rawStart / rawEnd confirmed; the max / min test uses the area stock count, not the raw one, in this mode (12.1).
- 5 step 5: exact comparisons for the remaining mode (strict `<`, no tol; S then K) (12.6).
- 12 item 7 "remaining-stock areas": done except the [N] list below.

### 12.13. NOT DECODED callees (address, DLL; plain path?)

| callee | where | DLL | on the plain path? |
|---|---|---|---|
| `C3dLine::LineIntersect` (+ `C3dLine::C3dLine(l_2d, 10, 1)`, `CIntersectionPoint::TThis / TOther`) | LineLineIntersect 0x1800147c0 | imported (mccore / shared geometry; not in the mclathe dump) | yes for every line-line pair; only type 7 (single point) is clear by use |
| `line_arc_ints` (after `arc_2d_to_3d`) | LineArcIntersect 0x180014740 | mccore | yes when either contour has arcs; codes -1 / 1 (one point) and 2 (two points) by use only |
| `arc_arc_ints` (after `arc_2d_to_3d`) | ArcArcIntersect 0x1800110f0 | mccore | yes for arc-arc pairs; codes 5 / 6 and the char flag by use only |
| `constr_ns_arc` (and the `a_2d` layout: +0x10 r, +0x18 start angle, +0x20 sweep) | CtourToPts, ValidateCtour, IntersectionCtourCtour / LineCtour / ArcCtour | mccore | yes (arcs) |
| `RotatePt` (sign of the rotation) | FindTangentVector 0x180011950 | mccore | yes when the first record after a shared vertex is an arc |
| `IsMetric` | RemoveAreasOfNoStock | mccore | yes (thresholds) |
| `AllocCtourRecMemNormal` / `FreeCtourRecMem` | several | mccore / mclathe export, not read | trivial |
| `ccomp_pock_from_ctour` (inside OptimizeCompInControl) | CompStock in this mode | mccore | yes when op+0x4c0 >= tol (substitute exists, lathe_toolcomp.md 3.1) |
| `OuterBdryCtour` internals (CalcEEAngle, AdjustStockBdry, InitEETanAngles, SetLeadInOutLines) | GetAllGeometry | mclathe (not read here) | yes for op 7 (other agent) |
| `apply_maximum_plunge_angle`, `lthcc1`, `lthcc0`, `lthcc2_rough`, `find_2_ctour_range`, `rotate_lctour`, `break_ctour_arcs_q` | CompPart / CompStock / CompBoundaries / FindAllSurfaceAreas | mclathe, decoded in other notes (lathe_plunge_lthcc1.md, lathe_toolcomp.md, lathe_rough_geometry.md) | yes |

Port assessment: everything from `FindRemainingStock` to the area list (including the area / range filters and the air test)
is portable now on top of the existing ctour helpers (viewer/lathe_rough.c already has ct_delete_coincident, ct_reverse,
ct_range, ct_ins / ct_del, ct_rot) plus an intersection routine that reproduces the crossing case of 6.3 / 6.4. The
tangent / overlap cases of the splitting (codes -2 / -3 / 2 / 6) depend on mccore result codes and should be refused or flagged
in a port until checked against an oracle; for op 7 the blocker remains the op stock polygon (OuterBdryCtour).

Status: DECODE only. Refines / corrects `formats/lathe_rough_geometry.md` 2.1 / 2.6 (read those first).
Sources: `decomp/mclathe_all.c` (mclathe.dll, base 0x180000000), `~/mastercam-re/work/lathe/mdef/mdef_all.c`
(mcmachinedef.dll), objdump of `~/mastercam-re/files/mclathe.dll` where Ghidra hid a value.
Labels: **[D]** read in the code, **[U]** by use / by name, **[N]** not decoded. `tol` = `*tol_exref` (IAT 0x1802dd078),
value not read here. "strict <" below means the code's `|a| <= |tol| && |tol| != |a|` (= `|a| < |tol|`).
p_2d x = lathe Z, y = lathe X (radius), as in lathe.md 5.3.

### 13.0. Summary

- Fully decoded [D] for the rough case (op type 0x3c): OuterBdryCtour, OpOuterBdryCtour (incl. the exit direction test),
  InitVars (0x3c branch), FindOuterBdry, FindOuterBdryPts, CalcBdryPtsNAngles, CalcEEAngle, DecodeAngle, AngleValid,
  InitEETanAngles, AdjustStockBdry, MakeOuterBdryCtour, SetLeadInOutLines -> SetRghLeadInOutLines, the angle helpers
  (Init/Get Entry/Exit/TanCut/PerpCut AngleFromOp, GetOpDir, OpIsValid), and from mcmachinedef: TestPoint, IntersectBdrys,
  IntersectLineBdry, IntersectArcBdry, AddIntPt, GetEntPt2d, TanToBdryEnt, CtourRecs2BdryEnts, XlateBdryEnt, ReverseBdryEnt,
  RotatePt, p3Equal, Odd, AddWCSOriginToPt / RemoveWCSOriginFromPt, Export / ImportBdryEnts, GetBdryEnt, NumRec, OpActiveSpindle.
- **Corrections to lathe_rough_geometry.md 2.6:**
  1. `TestPoint` returns **0 outside, 1 on the boundary, 2 inside**, -1 when the polygon has < 3 entities (2.6 said "2 on").
     FindOuterBdryPts is re-read below with the right codes.
  2. `SetLeadInOutLines` does **not** rewrite the op's lead block for rough. It sets four mclathe globals
     (`bdryEntryAng`, `bdryEntryLgth`, `bdryExitAng`, `bdryExitLgth`) and returns. Those globals are read by
     `CLChainAndCtour::AdjustCtourRec 0x180010bd0`, which `build_lctour` calls (vtable +0x28) on the **part** contour in
     GetAllGeometry step 3. So the part gets a straight line from its start out to the stock, and from its end out to the
     stock. `ResetEELinePrm` clears the globals right after build_lctour. The op write-back (2.1 step 2) copies the
     whole op from mclathe's working copy. The only fields that change are op+0xb58 / op+0xb60 (the entry / exit angle
     as resolved, e.g. -1, -3, -4 or an angle in [0, 2pi)).
  3. MakeOuterBdryCtour's first / last optional records are the **part's own start / end point** (the start of the lead
     line `entryLn` / `exitLn`), not a separate lead-in point. OpOuterBdryCtour drops the first one always (when the entry
     angle is valid) and the last one unless the exit direction test (5.2) keeps it.
  4. InitVars **fails when the op has a chained stock** (build_lctour stock count >= 1). OuterBdryCtour then returns NULL:
     no stock ctour, no bdry* globals, no op write-back. This is the real reason "a chained stock wins".
  5. AdjustOuterBdryEnds 0x180031ea0 is **not** on this path. It is called only from `CAppBdry::AdjustBdry 0x180031ba0`.
- Blocks a port (details in 12): the mccore geometry kernels (`ln_ln_ints2`, `line_arc_ints`, `arc_arc_ints`, `PtsTo2DArc`,
  `arc_2d_to_3d`, `restrict_angle`, `is_turret_top`, `world_to_view`) are [N] but all are plain geometry or a convention that
  can be taken as the geometric result. `CheckPointOnBoundary` (mdef 0x1800311a0) was not read. The part-side
  extension in AdjustCtourRec (`calc_ext_pt`, `ShortenCtourRec`, `FindTangentVector`, the rest of `AddLineToCtourRec`) is [N]
  or partly read, and it runs only when op+0x888 != 0. `LATHETOOLCLASS::Orient` is taken as an input (op 7: 8).
  `TpPartOpList::UpdateListAndDB` is a DB store, not geometry.

### 13.1. Globals (mclathe .data; addresses from `CAppBdry::Start 0x180039e30` disassembly and the users)

| name | addr | notes |
|---|---|---|
| `op` | 0x1804a12e0 | working copy of the op, 0x28d0 bytes. `op+4` (0x1804a12e4) = op type (i16) |
| `entryLn` / `exitLn` | 0x1804a11a0 / 0x1804a1220 | tp_ent (0x78) lead lines: +0x10 start p_3d (= part start / end), +0x28 end p_3d (= the stock hit) |
| `entryAngle` / `exitAngle` | 0x1804a1218 / 0x1804a1298 | doubles. -1 = none, -2 = tangent, -3 = tan-cut, -4 = perp-cut, >= 0 = radians |
| `startIntPt` / `endIntPt` | 0x1804a3bc0 / 0x1804a3bf0 | intpt_type (0x30) |
| `intPts[100]` | 0x1804a3c20 | intpt_type x 100 (0x12c0). `nIntPts` is a global count |
| `ctourStart` / `ctourEnd` | 0x1804aacb0 / 0x1804aacc0 | p_2d: part rec 1 / rec n, WCS origin removed |
| `bdryIndex` | 0x1804a12d6 | stock polygon index (0x1b..0x1e) |
| `activeSpdl`, `activeTrt` | 0x1804a119e, 0x1804a119f | spindle (0 left), turret id |
| `chainBdry`/`nChainEnts`, `stockBdry`/`nStockEnts` | 0x1804a12b8 / 0x1804a12c0, ... | tp_ent arrays |
| `bdryEntryAng`, `bdryExitAng` | 0x180435e28, 0x180435e30 | outputs to AdjustCtourRec. -1 = none |
| `bdryEntryLgth`, `bdryExitLgth` | 0x1804a1180, 0x1804a1188 | 0 = none |

Op fields used (offset into `op`, = global - 0x1804a12e0): +0 op id, +4 type, +0x568 i16 (cutter comp, SetLeadInOutLines
2nd arg), +0x56a comp side, +0x6d0 op_view (+0x6d2 view number, +0x720 WCS origin p_3d), +0x888 u8 (contour-extension
gate, 9), +0xb3c u8, +0xb58 / +0xb60 entry / exit angle, +0xb68 use-stock flag, +0x11bc axis combination id, prm = op+0x11c0:
prm+0 i16 direction (0 OD, 1 ID, 2 / 3 face), prm+0x28 rough angle (rad), prm+0x30 u8 (entry-angle selector, 4.3; meaning [N]),
prm+0x198 / prm+0x1a8 (plunge prm and its selector, used only in the no-op branch of 7), prm+0x58 = op+0x1218 the
`prm_lathe_ee` lead block.

intpt_type (0x30) [D] `AddIntPt 0x18003e9b0`: +0 / +8 point, +0x10 t on entity of boundary 1 (the stock),
+0x18 t on entity 2 (chain or probe line), +0x20 i32 entity index in boundary 1, +0x24 i32 entity index in boundary 2
(-1 for a probe line), +0x28 u8 kind (1 crossing, 2 tangent, 3 overlap). "No intersection" = +0x20 == -1 (both i32 set to -1
by the 0xffffffffffffffff store).

tp_ent (0x78), lathe.md 7.2: +0 i32 type 2 line / 4 arc, +0x10 start p_3d, +0x28 end p_3d, arc +0x40 centre,
+0x58 radius, +0x60 start angle, +0x68 sweep (signed, rad).

### 13.2. Call site: CRoughTpGeometry::GetAllGeometry 0x1801ed430 [D]

`param_1` = ent (op record), op = ent+0x68.
```
if ent+0xbd0 (= op+0xb68) != 0:
    S = OuterBdryCtour(op_id = *(long*)op, op, lead = ent+0x1280 (= op+0x1218 = prm+0x58),
                       tol2 = *(double*)(ent+0x1270) (= op+0x1208 = prm+0x48), chain = NULL, ctour = NULL, n = 0, &sn)
    if S: UpdateListAndDB(main op list, ent, 1, 1)  (fails -> assert 0x5a7, return 0)
build_lctour(this+0xd38, op, ent+0x1280, chains, 1, part buf, stock buf, ..., ent+0x1270, ...)
    -> AdjustCtourRec(part, &n, op, lead) uses the bdry* globals set by S (section 9)
ResetEELinePrm()            (bdry*Ang = -1, bdry*Lgth = 0)
if op type != 0xca && op+0xb68 == 1 && chained stock count < 1 && S: stock buf = S[0..sn] (count sn)
```
The CRoughTpGeometry member at +0xd38 is built by `CLChainAndCtour::CLChainAndCtour` (`CRoughTpGeometry::CRoughTpGeometry 0x1801eb250` calls `CLChainAndCtour(this+0xd38)`),
vtable 0x1802e4d68, slot +0x28 = 0x180010bd0 = AdjustCtourRec [D: rdata dump]. The vcall at 0x180016d10 passes 5 args
(this, part, &n, op, lead block at 0x20(%rsp)) [D: disassembly. Ghidra showed 4].
S is never freed [D] (irrelevant).

### 13.3. OuterBdryCtour 0x1800381a0 / OpOuterBdryCtour 0x180037a50 [D]

`OuterBdryCtour(id, op, lead, tol2, chain, ctour, n, &out_n)`: `CAppBdry b; b.Start(); r = b.OpOuterBdryCtour(same args);
b.End(); return r`.
- `Start 0x180039e30`: ResetEELinePrm; zero `op`, intPts, start / endIntPt (their +0x20 = -1), entryLn, exitLn, polyPts;
  entryAngle = exitAngle = entryTan = exitTan = -1; activeTrt = 1; counts -1; lastOuterBdryRec = -1; varsInit = 0;
  this+8 = BdryMgr (BOUNDARYCLASS), +0x10 ProjectMgr, +0x18 TCAMgr. (+0x20 = `pvLatheTool` from `CLToolpathBase` ctor 0x1801cb720.)
- `End 0x180033fa0`: frees stockBdry, chainBdry, restBdry. It does **not** reset the bdry* globals.

OpOuterBdryCtour(id, op_in, lead, tol2, chain, ctour, n, &out_n):
```
if !op_in || !out_n: return NULL
fresh = (op_in[0xb3c] == 0)
if fresh: LATHEPROJECTCLASS::GetPrvOpBdrys(project, id)      (loads the stock polygons this op sees, lathe.md 7.2)
if !InitVars(chain, ctour, n, id, op_in, lead, tol2) or !FindOuterBdry(): goto fail
DrawOuterBdry()                                         (display; see 3.1)
dExit = DecodeAngle(exit, exitAngle)                    (computed before the drops)
if AngleValid(entryAngle): drop record 1 (records 2..last move down by one); last -= 1
keepEnd = false
if AngleValid(exitAngle):
    if type in {0x3c, 0xd2, 0xca} and ExitDirKeepsEnd(dExit): keepEnd = true      (5.2)
    if !keepEnd: last -= 1                              (drop the part end point)
*out_n = last
R = AllocCtourRecMemNormal(last + 1)
if R:
    for i in 1..last: R[i] = pOuterBdry[i]; AddWCSOriginToPt(R[i].pt, op.view); if R[i].type == 'A': same for the centre
    SetLeadInOutLines(lead, op+0x568)                   (7)
    if keepEnd: bdryExitAng = -1; bdryExitLgth = 0
    if fresh: GetCurOpBdrys(project, id)
    op[0xb58] = entryAngle; op[0xb60] = exitAngle; copy the whole working `op` (0x28d0 bytes) over op_in
    return R
fail: if fresh: GetCurOpBdrys(project, id); return NULL
```
- [D] The entry drop is unconditional (no type test). The exit drop is unconditional for types other than 0x3c / 0xd2 / 0xca.
- [D] R == NULL (alloc failure) also returns NULL, without the write-back.

#### 13.3.1 DrawOuterBdry 0x180033c40 -> 0x180033b50 (side effect)
If varsInit and lastOuterBdryRec < 2: **`FindOuterBdry()` runs again** [D]. Then it draws (DrawOuterBdryCtour 0x180033cd0:
CtourRecs2BdryEnts + DisplayBdryEnts, display only). A port can skip the drawing. Port the re-run as a second FindOuterBdry
when last < 2. It starts from the angles the first run left, so CalcEEAngle takes those instead of the op defaults.

### 13.4. InitVars 0x1800366c0 (0x3c path) [D]

Args (chain, ctour, n, id, op_in, lead, tol2). From OuterBdryCtour: chain = NULL, ctour = NULL, n = 0.
```
if varsInit: return 1
fail if this+8 / +0x10 / +0x18 NULL; o = main op list OpByID(id) (NULL -> fail); DatabaseRetrieve(o, &dbent) (fail -> fail)
op = *op_in (0x28d0 bytes)                 (the working copy is the CALLER's op, the DB record only gives the chain list)
fail unless OpIsValid()                     (bit masks 0x1907 from 0x3c and 0xc00f11 from 0xca: types
                                             0x3c,0x3d,0x3e,0x44,0x47,0x48, 0xca,0xce,0xd2,0xd3,0xd4,0xd5,0xe0,0xe1)
activeSpdl = OpActiveSpindle(NULL)          (NULL -> cur_op and the active machine: axis combo op+0x11bc -> part group ->
                                             ActiveSpindle != 0; mdef 0x1800f7b50)
activeTrt  = LATHETOOLCLASS::ActiveTurret(pvLatheTool)
odOp: type 0x3c / 0x47 / 0x48 / 0xd2: d = prm+0 (op+0x11c0); 0x3d / 0xd3: op+0x1348; 0xca: op+0x11c2.
      d < 2 -> odOp = (d == 0); else (or other types) odOp = ODTool(tool, 1)
o = Orient(tool, 0, 1, 0); rhOp = (o in {1, 4, 5, 8})
bdryIndex = activeSpdl ? 0x1d : 0x1b
ys = YStatus(bdryIndex); top = is_turret_top(activeTrt)
if (top && ys == -1) || (!top && ys == 1): bdryIndex += 1
fail if !PolygonDefined(bdryIndex)
alloc_nc(5, {0x60,0x60,0x60,0x10,0x10}, &bufs, &cap, &ok)   (part, stock, pOuterBdry, entry pts, exit pts; cap [N])
type 0x3c: chains_from_db_op(dbent list, 0xff); none -> fail
           build_lctour(this, &op, lead, chains, 1, part, stock, &pn, &sn, cap - 0x14, 1, tol2, ...)  (AdjustCtourRec runs
           here too, with bdry* = -1: only the op+0x888 extensions of 9 apply)
fail unless ok && pn > 0 && sn < 1                          (**a chained stock -> fail**)
pn += 1
ctourStart = RemoveWCSOrigin(part[1]); ctourEnd = RemoveWCSOrigin(part[pn - 1]) (= rec n)
entryAngle = op+0xb58; exitAngle = op+0xb60
for a in (entryAngle, exitAngle): if a >= 0: restrict_angle(0, 2pi, &a); if |a - 2pi| strict< tol: a = 0
if |entryAngle| strict< tol and |exitAngle| strict< tol: entryAngle = exitAngle = -1      (both 0 = "not set")
stockBdry = ExportBdryEnts(bdryIndex, &nStockEnts)          (copy of polygon bdryIndex, lathe.md 7.2)
chainBdry = CtourRecs2BdryEnts(part, pn, 1, 3, &nChainEnts)   (n - 1 entities, one per record 2..n, 6.6)
o3 = world_to_view(op+0x720, op+0x6d2); shift = (-o3.x, -o3.y, -0.0)
for each chain entity: XlateBdryEnt(e, shift)               (skipped when |shift| < tol, 6.7)
fail unless ImportBdryEnts(0x19, chainBdry, nChainEnts, 1.0, select_color, 1)   (polygon 0x19 = the part, SetExtents)
fail unless FindOuterBdryPts() and AdjustStockBdry()
varsInit = 1; return 1
```
Other types: 0x3d / 0x48 / 0xd3 use the given ctour or chain (lathe_rough_geometry 2.6). Not the rough path.

### 13.5. Exit direction test (in OpOuterBdryCtour) [D]

`P0` = chainBdry[0] start (GetEntPt2d t = 0), `P1` = chainBdry[nChainEnts-1] end (t = 1); dx = P1.x - P0.x, dy = P1.y - P0.y;
d = dExit (DecodeAngle(exit, exitAngle), in [0, 2pi)); top = is_turret_top(activeTrt); dir = GetOpDir() (prm+0 for 0x3c);
`near(a, b)` = |a - b| strict< tol. Returns keepEnd:
```
if (top && dir == 0) || (!top && dir == 1):
    keep = (dx <= 0 && (near(d, 0) || (3pi/2 < d && d <= 2pi))) || (dx > 0 && (near(d, pi) || (pi <= d && d < 3pi/2)))
elif (top && dir == 1) || (!top && dir == 0):
    keep = (dx <= 0 && (near(d, 0) || (0 <= d && d < pi/2))) || (dx > 0 && (near(d, pi) || (pi/2 < d && d <= pi)))
elif dir == 2:
    keep = (dy <= 0 && (near(d, pi/2) || (pi/2 <= d && d < pi))) || (dy > 0 && (near(d, 3pi/2) || (pi < d && d <= 3pi/2)))
elif dir == 3:
    keep = (dy <= 0 && (near(d, pi/2) || (0 < d && d <= pi/2))) || (dy > 0 && (near(d, 3pi/2) || (3pi/2 <= d && d < 2pi)))
else: keep = false
```
(Constants pi = 3.141592653589793, pi/2 = 1.570796326794896, 3pi/2 = 4.71238898038469, 2pi = 6.283185307179586. Note the
two-sided open / closed bounds differ per branch exactly as written.) keepEnd: the part's end point stays the last
stock-ctour record (a segment from the end intersection back to the part end) and the exit line is not added to the part.
[U]: this is the case where the exit direction points back along the part.

### 13.6. mcmachinedef helpers used (all [D] from mdef_all.c unless marked)

6.1 **TestPoint(idx, pt, tol, scale, raw) 0x18003ccb0** (the 3-arg form 0x18003cc70 = (idx, pt, tol, boundary's own +0x10 scale, raw)):
scale < tol -> 1.0. raw == 0 -> SubtractWCSOrigin first (here always raw = 1). n entities < 3 -> -1.
`CheckPointOnBoundary(idx, tol, pt)` (0x1800311a0, [N]) true -> **1**. Outside the extents (x < minX, y < minY, x >= maxX,
y >= maxY; boundary +0x30..+0x48) -> **0**. Else a ray cast: target = midpoint (t = 0.5) of entity 0; theta = direction pt -> target
(`XYToRTheta`); R = 1.1 * extents diagonal; e = scale * 0.01 (x5 when `IsMetric()`). Repeat up to 100 times: ray pt -> pt + R(cos theta,
sin theta) (`IntersectLineBdry`, <= 100 hits). The cast is redone with theta += 1 deg (0.01745329251994329) when any hit has
kind 2 or 3, or two hits are p2Equal within e. The last cast's count k > 0 and odd -> **2** (inside), else **0**.

6.2 **IntersectBdrys(A, na, B, nb, max, out) 0x180045da0**: for each entity j of B (in order) until count >= max: line ->
`IntersectLineBdry(A, na, B[j], j, ...)`, arc -> `IntersectArcBdry(A, na, B[j], j, ...)`. Returns the count.
**IntersectLineBdry(A, na, L, j, max, out, &cnt) 0x180045e80**: for each entity i of A until cnt >= max: line-line `ln_ln_ints2(A_i, L, tol)`
[N, mccore]: codes -4..-1 (overlap) -> add both points kind 3; 0 -> one point kind 1. Line-arc `line_arc_ints(L, A_i arc, tol)` [N]:
< 0 -> one point kind 2 (tangent); > 0 -> first point kind 1; == 2 -> second point kind 1. IntersectArcBdry 0x180044e10 is the same
for an arc of B (arc_arc_ints [N] codes 1 / 2 / 7 -> kind 3 pair, 6 -> kind 1 pair, 5 -> one kind 1).
**AddIntPt 0x18003e9b0** (ents a (of A), b, p, ta, tb, check_a = 1, check_b = 1, i, j, kind, max, out, &cnt): only if cnt < max - 1.
p p2Equal(tol) a.start -> ta = 0, p = a.start; a.end -> ta = 1, p = a.end. Reject ta outside [0, 1]. Reject tb < 0 unless p == b.start
(tol), tb > 1 unless p == b.end. Reject when p equals (tol) an already stored point. Store {p, ta, tb, i, j, kind}.
The t values for arcs are [U] fractions of the sweep (AdjustStockBdry uses them so).

6.3 **GetEntPt2d(e, t) 0x180044a60**: |t| < tol -> start; |1 - t| < tol -> end; line -> start + t(end - start); arc -> centre +
r(cos, sin)(sa + t * sweep).

6.4 **TanToBdryEnt(e, t, &v) 0x180047100**, returns atan2 of the unit vector in [0, 2pi) (0 when |v|^2 < 1e-12):
line: t < 0.5 -> start - end, else end - start. Arc: q = GetEntPt2d(e, t) - centre, rotated (RotatePt about (0,0), CCW positive)
by: sweep > 0: t < 0.5 -> -pi/2, else +pi/2; sweep <= 0: t < 0.5 -> +pi/2, else -pi/2.
So at a start-side parameter it points backwards (out of the part), at an end-side parameter forwards. The 0.5 switch also
applies to an intersection in the middle of an entity [D].

6.5 **RotatePt(p, c, a) 0x1800edd70**: standard CCW rotation about c. **p3Equal(a, b, tol) 0x1800ee3e0**: componentwise |d| <= tol (z
test reuses dy, a code quirk) and |d|^2 < tol^2. **Odd(n) 0x1800edb90**: n != 0 && n & 1.

6.6 **CtourRecs2BdryEnts(recs, n, first, kind, &cnt) 0x180041ee0**: n < 2 -> NULL. cnt = n - first - 1. Entity k (0-based) from rec
first+k to rec first+k+1: 'L' -> line (start, end, z 0); else arc via `PtsTo2DArc(start, end, centre, rec.cw, tol)` [N, mdef 0x180046440 not
read] + `arc_2d_to_3d(view 1)` [N], then start / end set exactly to the record points. Byte +6 = kind (3).
Called here as (part, pn = n + 1, 1, 3) -> n - 1 entities from records 1..n.

6.7 **XlateBdryEnt(e, v, out) 0x180047820**: copy, and if |v| >= tol: line ends += v; arc -> `FUN_180158ab0` (arc translate, [U]).
**ReverseBdryEnt(out, e) 0x180046600**: line: swap start / end; arc -> `FUN_180158970` ([N], [U] = reversed arc: swapped ends,
sweep negated).

6.8 **AddWCSOriginToPt / RemoveWCSOriginFromPt (pt, view)** 0x1800ed6c0 / 0x1800edcc0: o = world_to_view(view+0x50, view+2);
pt +/- (o.x, o.y). With view = op+0x6d0: origin op+0x720, view op+0x6d2. Same shift as the XlateBdryEnt in 4.

6.9 **ExportBdryEnts(idx, &n) 0x180032f80**: copy of polygon idx's entity array. **ImportBdryEnts(idx, ents, n, scale, color, flag)
0x180036fb0**: replace polygon idx (copy), +0x10 = scale, SetExtents. **GetBdryEnt(idx, k) 0x180033b70**: copy of entity k
(zero when k >= n). **NumRec(idx)**. **MinX / MaxX / MinY / MaxY(idx, 1)**: the extents (lathe.md 7.2).

### 13.7. FindOuterBdryPts 0x180034940 [D]

```
startIntPt = endIntPt = 0 with +0x20/+0x24 = -1
s0 = TestPoint(bdryIndex, ctourStart, tol, 1.0, 1); s1 = TestPoint(bdryIndex, ctourEnd, tol, 1.0, 1)
nIntPts = IntersectBdrys(stockBdry, nStockEnts, chainBdry, nChainEnts, 100, intPts)
if nIntPts == 0:
    if s0 == 0: return 0                       (part start outside, no crossing -> fail)
elif nIntPts == 1:
    e = chainBdry[intPts[0].+0x24]; a = TestPoint(e start)
    if a == 0: goto START
    if a != 2:                                 (a = on or -1)
        b = TestPoint(e end)
        if b == 2: goto START
        if b != 0: assert EEBoundary.cpp 0x438; return 0
    END:   endIntPt = intPts[0]; exitAngle = -1;  (a == 2 or b == 0)
    START: startIntPt = intPts[0]; entryAngle = -1
else (>= 2):
    for k in 0..n-1 (in list order, strict < so the first of equal distances wins):
        if s0 != 2 and |ctourStart - intPts[k]| < bestS: startIntPt = intPts[k]
        if s1 != 2 and |ctourEnd   - intPts[k]| < bestE: endIntPt = intPts[k]      (bests start at 1e30)
    if s0 != 2: entryAngle = -1
    if s1 != 2: exitAngle = -1
InitEETanAngles(); return 1
```
So: a part end that is **inside** the stock (2) gets no intersection and keeps its angle (it is reached by a ray, 8). An end
that is outside or on the stock takes the nearest crossing, and its angle becomes -1 (no lead line).
The function runs twice: in InitVars on the raw polygon, and in FindOuterBdry on the polygon after AdjustStockBdry. The second
run gives the indices that MakeOuterBdryCtour uses. The -1 angles of the first run carry over.

### 13.8. InitEETanAngles 0x1800362a0 [D]

```
if startIntPt.+0x24 == -1: k = 0 (0x3e with chainBdry[0] an arc: 1); t = 0  else k = startIntPt.+0x24; t = startIntPt.+0x18
entryTan = TanToBdryEnt(chainBdry[k], t)
if endIntPt.+0x24 == -1:   k = nChainEnts - 1 (0x3e with chainBdry[0] an arc: n - 2); t = 1  else k = endIntPt.+0x24; t = endIntPt.+0x18
exitTan = TanToBdryEnt(chainBdry[k], t)
```

### 13.9. AdjustStockBdry 0x1800328f0 [D] (opens the closed stock loop on the side away from the cut)

```
S = (MinX, MinY, MaxX, MaxY) of bdryIndex; P = the same of polygon 0x19 (the part)   (all "raw" = 1)
f = GetBdryEnt(0x19, 0); l = GetBdryEnt(0x19, NumRec(0x19) - 1)
ax = |l.end.x - f.start.x|; ay = |l.end.y - f.start.y|
(types 0x3e / 0x44 with op+0x11f0 (double) near 0 or 180: ax = -1)
if ax < ay:   a = y (along), b = x (across); wantMin = rhOp; best = rhOp ? 1e30 : -1e30
else:         a = x, b = y; wantMin = (top && odOp) || (!top && !odOp); best = wantMin ? 1e30 : -1e30
lo = max(P.min[a], S.min[a])   (code: P.min[a] <= S.min[a] ? S.min[a] : P.min[a])
hi = min(P.max[a], S.max[a])   (code: S.max[a] <= P.max[a] ? S.max[a] : P.max[a])
m = (hi + lo) * 0.5
probe line Lp: start[a] = m, start[b] = S.min[b] - 10 tol; end[a] = m, end[b] = S.max[b] + 10 tol   (z 0)
nIntPts = 0; IntersectLineBdry(stockBdry, nStockEnts, Lp, -1, 100, intPts, &nIntPts)
if nIntPts < 1: assert 0x366; return 0
for i in 0..n-1: v = intPts[i].p[b]; if (wantMin ? v < best : v > best): best = v; k = intPts[i].+0x20; h = i
old = copy of stockBdry; stockBdry = AllocBdryEntMemNormal(nStockEnts + 1)
if k == -1 or h == -1: assert 0x389; return 0
H = intPts[h].p; t = intPts[h].+0x10
-- first entity = the part of old[k] from H to its end
new[0] = old[k]; new[0].start = (H, 0)
  line: j = (p3Equal(new[0].start, new[0].end, tol) ? 0 : 1)
  arc:  sw = old.sweep; new.sweep = (1 - t) * sw; new.sa = (old.sa + sw) - new.sweep; restrict_angle(0, 2pi);
        if |sa - 2pi| strict< tol: sa = 0; j = (|new.sweep| * r > min_arc_length ? 1 : 0)   (strict >)
-- then old[k+1], ..., old[n-1], old[0], ..., old[k-1] copied to new[j], new[j+1], ...  (wrap at nStockEnts)
-- last entity = the part of old[k] from its start to H
new[j'] = old[k]; new[j'].end = (H, 0)
  line: count = j' + (p3Equal(start, end, tol) ? 0 : 1)
  arc:  new.sweep = t * old.sweep (sa kept); count = j' + (|sweep| * r > min_arc_length ? 1 : 0)
nStockEnts = count; free old; clear intPts; nIntPts = 0; return 1
```
`min_arc_length` = mccore global `?min_arc_length@@3NA` (IAT 0x1802dd4b0), value [N].
[U] meaning: for OD with the turret on top (stock at y > 0) the loop is cut at its lowest y on the probe x (the bore / axis
side), for ID at its highest y. The walk from the start crossing to the end crossing (10) then goes around the side that
holds the material to remove. Note: the wantMin rule for the `ax < ay` case uses rhOp, not odOp.

### 13.10. FindOuterBdry 0x180034830 / CalcBdryPtsNAngles 0x180033360 / CalcEEAngle 0x180033650 [D]

```
FindOuterBdry: return varsInit && FindOuterBdryPts()
       && CalcBdryPtsNAngles(1, ctourStart, &startIntPt, &entryLn, &entryAngle)
       && CalcBdryPtsNAngles(0, ctourEnd,   &endIntPt,   &exitLn,  &exitAngle)
       && MakeOuterBdryCtour()

CalcBdryPtsNAngles(isEntry, P, &I, &ln, &ang):
    L = 2 * ((MaxY - MinY) + (MaxX - MinX)) of bdryIndex
    if I.+0x20 != -1: return 1                          (the part crosses the stock here: nothing to do)
    a = *ang; if !CalcEEAngle(isEntry, &a): return 0
    *ang = a
    ln = 0; ln.type = 2; ln.start = (P, 0)
    d = DecodeAngle(isEntry, a); ln.end = P + L (cos d, sin d)
    nIntPts = 0; IntersectLineBdry(stockBdry, nStockEnts, ln, -1, 100, intPts, &nIntPts)
    if nIntPts == 0: return 0
    I = the hit nearest P (Euclid, strict <, best from 1e30); ln.end = (I.p, 0); return 1

CalcEEAngle(isEntry, &a):  a = -1
    if isEntry ? startIntPt.+0x20 == -1 : endIntPt.+0x20 == -1:
        a = AngleValid(cur) ? cur : (isEntry ? InitEntryAngleFromOp() : InitExitAngleFromOp())   (cur = entryAngle / exitAngle)
        return AngleValid(a)
    return 1
```
Note: the rays go into the adjusted (opened) stock entities. I.+0x20 is then an index into the new stockBdry.

### 13.11. Angles [D]

- **AngleValid(a) 0x1800332a0**: |a+2| < tol or |a+3| < tol or |a+4| < tol (strict, |tol|) or a >= 0.
- **DecodeAngle(isEntry, a) 0x180033770**: a near -2 (strict) -> entryTan / exitTan; near -3 -> GetTanCutAngleFromOp(isEntry);
  near -4 -> GetPerpCutAngleFromOp(); else a. Then if r >= 0: restrict_angle(0, 2pi); |r - 2pi| strict< tol -> 0. (-1 passes as -1.)
- **InitEntryAngleFromOp 0x1800363e0**: 0x3c / 0xca / 0xd2 -> **-3**; 0x3e/0x44/0xd4/0xe0/0xe1: op+0xb68 (byte, DAT_1804a1e48) == 3 -> -3 else -2;
  0x3d/0x47/0x48/0xce/0xd3/0xd5 -> -2; other -1.
- **InitExitAngleFromOp 0x180036550**: 0x3c / 0x3d / 0x47 / 0x48 / 0xca / 0xce / 0xd2 / 0xd3 / 0xd5 -> **-4**; groove types: (== 3) ? -3 : -2; other -1.
  (DAT_1804a1e48 = op+0xb68 = the use-stock byte; read here only for the groove types.)
- **GetOpDir 0x180035770**: 0x3c / 0x48 / 0xd2 -> prm+0 (op+0x11c0); 0x3d / 0xd3 -> op+0x1348; 0xca -> op+0x11c2; groove types from
  op+0x4b8 (1..4 -> top ? 0 : 1; 5, 8 -> 2; else 3); other: assert 0x74c, -1.
- **GetEntryAngleFromOp 0x180035250** (o = Orient(tool, 0, 1, 0)):
  0x3c / 0xd2: prm+0x30 (op+0x11f0, u8) != 0 -> r = GetExitAngleFromOp() and skip the adjustment; else r = prm+0x28 (op+0x11e8)
  then adjust; 0xca: r = 0 then adjust. Adjustment: GetOpDir() < 2: if o in {2, 3, 6, 7} r += pi; else (dir >= 2): if o in {1, 2, 5, 6}
  r += pi/2 else r += 3pi/2. (Code: `((o - 2) & 0xfffa) == 0` / `((o - 1) & 0xfffa) == 0`, unsigned.)
  Finish: restrict_angle(0, 2pi); |r - 2pi| strict< tol -> 0.
- **GetExitAngleFromOp 0x1800354f0**, 0x3c / 0xca / 0xd2: dir < 2: o in {1, 2, 5, 6} -> pi/2 else 3pi/2; dir >= 2: o in {1, 4, 5, 8}
  (mask 0x132, o < 9) -> 0 else pi. Then restrict / 2pi -> 0.
- **GetTanCutAngleFromOp(isEntry) 0x180035d00**, 0x3c / 0xca / 0xd2: GetEntryAngleFromOp() (+ pi when !isEntry), restrict / 2pi -> 0.
- **GetPerpCutAngleFromOp 0x180035970**, 0x3c / 0xca / 0xd2: GetExitAngleFromOp().
So for rough with no user angles: entry ray = DecodeAngle(-3) = GetEntryAngleFromOp (the rough angle, maybe + pi), exit ray =
DecodeAngle(-4) = GetExitAngleFromOp (straight up / down in y for OD / ID, by tool orientation).

### 13.12. MakeOuterBdryCtour 0x1800373e0 [D]

```
last = -1; if !pOuterBdry: return 0      (pOuterBdry = the 3rd alloc_nc buffer; no capacity check below)
rec[0] = rec[1] = 0; rec[1].type = 'L'; p = 1 (index of the last written record)
if AngleValid(entryAngle): rec[1].pt = entryLn.start (= ctourStart); p = 2
rec[p] = 0, 'L', pt = startIntPt.p; q = p + 1 (next free)
s = startIntPt.+0x20; e = endIntPt.+0x20; step = +1; t = 1.0
if s == e: if endIntPt.+0x10 <= startIntPt.+0x10: t = 0.0
elif e < s: step = -1; t = 0.0
if s != e:
    k = s
    do:
        if k < 0 or k >= nStockEnts: break
        E = stockBdry[k]
        if E line: P = GetEntPt2d(E, t); if !p2Equal(P, rec[p], tol): rec[q] = 'L' P; p++, q++
        else: F = (|t - 0| >= tol) ? E : ReverseBdryEnt(E)      (strict: |t| > tol or == tol keeps E)
              P = F end; if !p2Equal(P, rec[p], tol): rec[q] = 'A', pt P, centre F.centre, cw = (F.sweep < 0); p++, q++
        k += step
    while k != e
if !p2Equal(rec[q-1], endIntPt.p, tol):
    E = stockBdry[e] (e as an i32 index)
    line: rec[q] = 'L' endIntPt.p
    arc:  F = (t != 0 by the same test) ? E : ReverseBdryEnt(E); rec[q] = 'A', pt endIntPt.p, centre F.centre, cw = F.sweep < 0
    q++
if AngleValid(exitAngle): rec[q] = 'L' exitLn.start (= ctourEnd); q++
last = q - 1; return 1
```
- [D] Each record cleared to 0 before writing. A rejected (duplicate) point leaves the slot for the next write.
- [D] When s == e there is no walk: [start int] -> [end int] on the same entity. For an arc, the arc runs forwards when
  t_end > t_start, else reversed.
- [D] The comparison `rec[q-1]` vs the end point uses the last written record, i.e. rec[p].
- The records are in the WCS-removed frame. OpOuterBdryCtour adds the origin back (3).

### 13.13. SetLeadInOutLines 0x180039490 -> SetRghLeadInOutLines 0x180039640 (rough types 0x3c / 0x47 / 0xca / 0xd2 / 0xd5) [D, disassembly-checked]

```
bdryEntryAng = bdryExitAng = -1; bdryEntryLgth = bdryExitLgth = 0
dir = GetOpDir(); if dir == 0xffff: return
isCA = (type == 0xca); eeDef = EEDefined(lead)          (EEDefined 0x180033df0 [N]; only matters in no-op branches)
mid = n == 1 ? GetEntPt2d(chainBdry[0], 0.5) : GetEntPt2d(chainBdry[n/2], Odd(n) ? 0.0 : 1.0)       (n = nChainEnts)
bump = false
if !isCA:  c = (dir <= 1) ? y : x
    if |mid.c - ctourStart.c| >= tol and |mid.c - ctourEnd.c| >= tol and (prm+0x1a8 (op+0x1368) - 1) in {0, 1} and prm+0x198 (op+0x1358) != 0:
        dir 0, 1: bump = top && ((ctourStart.y > mid.y && ctourEnd.y > mid.y) || (mid.y > ctourStart.y && mid.y > ctourEnd.y))
        dir 2:    bump = ctourStart.x > mid.x && ctourEnd.x > mid.x
        else:     bump = mid.x > ctourStart.x && mid.x > ctourEnd.x
-- entry
if AngleValid(entryAngle): bdryEntryAng = DecodeAngle(1, entryAngle); bdryEntryLgth = |entryLn.end - entryLn.start| (3D)
elif TestPoint(bdryIndex, ctourStart, tol, 1.0, 1) == 1 and !eeDef: bdryEntryAng = GetEntryAngleFromOp(); bdryEntryLgth = 0
-- exit
if AngleValid(exitAngle): bdryExitAng = DecodeAngle(0, exitAngle); bdryExitLgth = |exitLn.end - exitLn.start|; return
if bump and TestPoint3(bdryIndex, ctourEnd, 1) == 1: bdryExitAng = GetExitAngleFromOp(); (if !eeDef && lead[0xe8] == 0: Lgth = 0); return
if !isCA: return
(0xca only: TestPoint(ctourEnd) != 2 -> bdryExitAng = GetExitAngleFromOp; bdryExitLgth from GetBdryEntBounds of the outer ctour
 vs ctourEnd per dir; assert 0x854 for dir > 3. Not the rough path.)
```
**Net effect for 0x3c**: only the two "angle valid" branches give a length != 0, and AdjustCtourRec needs |L| >= tol (14).
So: entry line = (DecodeAngle(entryAngle), |entryLn|) when the part start is inside the stock. Exit line = (DecodeAngle(exitAngle),
|exitLn|) when the part end is inside and keepEnd is false (OpOuterBdryCtour resets it to (-1, 0) when keepEnd).
The `bump` / TestPoint / EEDefined branches give length 0. That has no geometric effect (14).
Ghidra's decompile of this function says "unreachable blocks removed / heritage after dead removal". The `bump` predicate above is
from the disassembly 0x180039770..0x180039a37, not from Ghidra (Ghidra's form is equivalent for dir 0 but was garbled).

### 13.14. Consumer: CLChainAndCtour::AdjustCtourRec 0x180010bd0 (part ctour, inside build_lctour) [D, callees partly N]

```
if !op or n < 2: return 0
if op[0x888] || bdryEntryAng >= 0 || bdryExitAng >= 0:
    in = lead, out = lead + 0xa0 (the exit half of prm_lathe_ee)
    side = op[0x56a]; if side == 2: side = TOOLPATHOPCLASS::ToolComp(part, n + 1); if side == 3: side = 4
    if in[0x48] && op[0x888]:  extend (in+0x40 >= 0: calc_ext_pt [N]) or shorten (< 0: ShortenCtourRec [N]) the start
    if out[0x48] && op[0x888]: same at the end
    if bdryEntryAng >= 0 and |bdryEntryLgth| >= tol: AddLineToCtourRec(part, &n, bdryEntryLgth, bdryEntryAng, tan, 1)
    if op[0x888] && in[0x90] && in+0x80 > tol: AddLineToCtourRec(part, &n, in+0x80, in+0x88, tan, 1)
    if op[0x888] && out[0x90] && out+0x80 > tol: AddLineToCtourRec(part, &n, out+0x80, out+0x88, tan, 0)
    if bdryExitAng >= 0 and |bdryExitLgth| >= tol: AddLineToCtourRec(part, &n, bdryExitLgth, bdryExitAng, tan, 0)
return 1
```
`AddLineToCtourRec 0x1800106a0` (first half read): Q = rec1 + L(cos a, sin a) (entry) or rec n + L(...) (exit). If the end
record next to it is a line and Q lies on that line (`dist_pt_l` <= tol), the end point is moved to Q. Otherwise a new 'L'
record Q is added (n + 1, records shifted for the entry). The rest of the copy loop was not read [N, partly]. With
op[0x888] == 0 only the two bdry lines apply. Then the part runs from the stock crossing (= stock ctour rec 1) to the stock
crossing at the end, and its two ends match the stock ctour's ends.

### 13.15. The op-7 case (millturn.mcam_8 op 7: ID rough, op+0xb68 = 1, no chained stock, Orient 8) - which fields decide

- 2: op+0xb68 != 0 -> OuterBdryCtour runs. op+0xb3c decides GetPrvOpBdrys (0 -> the previous op's stored stock, lathe_op_stock).
- 4: type 0x3c; odOp = (prm+0 == 0): ID (prm+0 = 1) -> odOp = 0. rhOp = 1 (Orient 8). bdryIndex = 0x1b (left spindle, OpActiveSpindle
  correlated 0 in lathe.md), +1 if YStatus(0x1b) disagrees with the turret (top: ys == -1). No chained stock -> InitVars continues.
  op+0xb58 / +0xb60: both 0 (within tol) -> -1 / -1. op+0x888 decides whether the build_lctour extensions of 14 apply.
- 7: depends on the part / stock geometry (s0, s1, crossings): not readable here.
- 9: ax vs ay of the part (first entity start to last entity end). For a bore longer in Z than in X: a = x, b = y,
  wantMin = (top && odOp) || (!top && !odOp) -> top + ID -> false -> the loop is opened at its **highest** y crossing of x = m.
- 10/11 with no user angles: entry ray (only if the part start is inside the stock) = GetEntryAngleFromOp: prm+0x30 != 0 -> exit
  angle; else prm+0x28 (rough angle), + pi only for o in {2, 3, 6, 7} (o = 8: no add). Exit ray (only if the end is inside) =
  GetExitAngleFromOp: dir 1 < 2, o = 8 not in {1, 2, 5, 6} -> **3pi/2** (towards -y).
- 5: top && dir == 1 -> the second branch: keepEnd = (dx <= 0 && (d ~ 0 || 0 <= d < pi/2)) || (dx > 0 && (d ~ pi || pi/2 < d <= pi)).
  With d = 3pi/2 keepEnd = false -> the part end record is dropped and the exit line is added to the part.
- 13: type 0x3c -> SetRghLeadInOutLines. Only the AngleValid branches matter.

### 13.16. NOT DECODED (callee, address, DLL; P = on the plain rough path)

| callee | where | P | note |
|---|---|---|---|
| `ln_ln_ints2`, `line_arc_ints`, `arc_arc_ints` | mccore / mcmachinedef imports (IAT 0x1802de5e8 / 0x1802de5e0) | P | intersection kernels: take the geometric result; return-code -> kind mapping is in 6.2 [D] |
| `BOUNDARYCLASS::CheckPointOnBoundary` | mdef 0x1800311a0 (in the dump, not read) | P | "on" test of TestPoint within tol |
| `PtsTo2DArc`, `arc_2d_to_3d` | mdef 0x180046440 (in the dump) / mccore | P (arcs only) | record -> arc entity |
| `FUN_180158ab0` (arc translate), `FUN_180158970` (arc reverse) | mdef | P (arcs; translate only when the WCS origin != 0) | [U] |
| `restrict_angle(lo, hi, &a)` | mccore IAT 0x1802dd0f8 | P | [U] wrap into [lo, hi) |
| `is_turret_top(char)` | mccore IAT 0x1802dd230 | P | [U] top turret test of activeTrt |
| `world_to_view` | Mastercam.dll | P | view transform of the WCS origin |
| `LATHETOOLCLASS::Orient 0x180153db0`, `ODTool 0x180153810`, `ActiveTurret 0x18014c2d0` | mclathe (in the dump, not read here) | P | Orient taken as input (op 7: 8). Which tool `pvLatheTool` holds at this time: [N] |
| `XYToRTheta`, `RThetaToXY`, `IsMetric` | mdef 0x1800ee070 / mccore | P (TestPoint inside test) | [U] polar helpers |
| `min_arc_length` value | mccore global IAT 0x1802dd4b0 | P (arc stock only) | value [N] |
| `tol_exref` value | IAT 0x1802dd078 | P | value [N] (other repo notes: 5e-5 at config 1000) |
| `alloc_nc` (buffer count `cap`) | mccore IAT 0x1802dd4a0 | P | capacity only |
| `TpPartOpList::DatabaseRetrieve`, `UpdateListAndDB`, `chains_from_db_op`, `chain_regen_op` | Mastercam / mclathe | P | DB plumbing |
| `LATHEPROJECTCLASS::GetPrvOpBdrys / GetCurOpBdrys` | mclathe 0x18010dc40 / 0x18010d770 | P | in lathe.md 7.2 already |
| `CLChainAndCtour::lchain_to_ctour_array` | mclathe | P | lathe_rough_geometry 2.2 |
| `calc_ext_pt`, `ShortenCtourRec`, `FindTangentVector`, `TOOLPATHOPCLASS::ToolComp` | mclathe / mdef | only if op+0x888 != 0 | part contour extension |
| `AddLineToCtourRec` second half | mclathe 0x1800106a0 | P | record shift for the entry line |
| `CAppBdry::EEDefined 0x180033df0` | mclathe | no effect for 0x3c (13) | |
| `GetBdryEntBounds` | mdef 0x180044930 | 0xca only | |
| `DisplayBdryEnts`, `DrawChainBdryCtour` | | no (display) | |
