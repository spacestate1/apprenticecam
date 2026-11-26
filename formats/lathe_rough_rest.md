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
3. `get_angle_between_ctour_moves` (sign convention) for `remove_stock_undercuts`; `OuterBdryCtour` internals, `apply_maximum_plunge_angle` family, `OptimizeCompInControl` (unchanged from G 12).
4. The section-end `done` marking uses exact x comparisons (3) and the flat marking (5.4) the tolerance tree as read; whether the aliasing in `BufferMoveLinear` / `move_lin` is real (5.4) is not decidable from the C dump (the machine code would settle it).
5. `BufferCutAlongEnt`'s `this+0x248` update after an arc piece rotates by +a (5.2); harmless for a in {0, 180 deg}.
6. add_end_cut_position when the last record is not a move and there is no lead-out vector (writes into a non-move record's field: undefined by the code); `FindFeedrate` of arc pieces uses the final end point (5.2).
7. The NCI record offsets of the flag word beyond lines +0x40 / arcs +0x60 (nci_decode.py), the 0x80 / 0x2000 bits' meaning, and the posted effect of bit 0 / bit 1 for lathe posts.
8. Zigzag, cut method 2, tilt, semi finish, tool inspection, chip break, pinch turn: not read (as in P / G).
