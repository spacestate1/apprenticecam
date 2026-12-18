# Lathe Thread (opcode 63), Lathe Drill (64), Lathe Point (65): decoded from mclathe.dll (2026-11-24)

Status: Drill PORTED (formats/lathe.md 14), Thread PORTED 2026-11-28 (section 7: UNVERIFIED, no stored Thread NCI on this machine), Point decode only. Source: `decomp/mclathe_all.c` (local-only dump of mclathe.dll),
functions cited as `Name 0xaddr`; print with `python3 tools/decomp_fn.py decomp/mclathe_all.c 'REGEX'`. Style and the op
frame (op = ent+0x68, `FixLatheToolOrigin`, `lwr_sof`, `SendLToolHome`, feed op+0x310 neg = per rev, rpm op+0x328, view
op+0x6d0 / +0x6d2 = WCS, +0x570 / +0x572 = Tplane) as formats/lathe.md sections 5 / 6. Labels: **by use** = inferred
from how the code uses a field; **NOT DECODED** = not read.

Oracle: **none on hand.** No Thread op with stored NCI exists in any known file (formats/lathe.md section 3: "Still wanted
from Mastercam: Groove, Thread, Cutoff"). The Lathe Drill ops (millturn.mcam_8 ops 3 / 14) are listed in lathe.md section 3
but **no numbers from them are quoted anywhere in formats/** and `millturn.mcam_8`, `LATHE_INCH.mcam-defaults`,
`Lathe.mcam` are not mounted in this session (`find /` finds none), so no default values and no NCI check below. Every
value that needs one is marked.

## 0 What the engine writes (the key fact)

mclathe.dll does **not** generate the thread passes, nor the drill peck steps. For all three ops the NCI of an op is only:

| op | NCI of the op (records written by mclathe.dll) |
|---|---|
| Thread 63 | `lwr_sof` (tool change etc.), one rapid move to the thread start point (`wr_lin_move`, G0), **`bnci_wr_l200` + `bnci_wr_l201`** (the thread cycle: two records), `SendLToolHome` |
| Drill 64 | `lwr_sof`, one rapid move (`wr_lin_move`, G0; only when the point differs from the previous NC point), **`bnci_wr_l82` + `bnci_wr_l81`** (the drill cycle), `SendLToolHome` |
| Point 65 | `lwr_sof`, one `wr_lin_move` per point (rapid / feed, 5.3), `SendLToolHome` |

The pass-by-pass thread cuts (long hand G32 or canned G76) and the peck / chip-break / dwell motion are made by the **post**
from the cycle records (the NC-output-type field of the thread, the cycle index of the drill). `bnci_wr_l200`,
`bnci_wr_l201`, `bnci_wr_l81`, `bnci_wr_l82` are **mccore.dll** exports (`decomp/proj/core_exp.txt`: `bnci_wr_l200@@YAXFNNFNNDFPEAD@Z`
ordinal 9786, `l201@@YAXNNNNNNNNNNFDNPEAD@Z` 9787, `l81@@YAXPEAUent@@AEAVp_2d@@1NNPEAD@Z` 9790,
`l82@@YAXPEAUent@@PEANPEAD@Z` 9791); **they are not in any dump here, so the byte layout of records 200 / 201 / 81 / 82 of a
lathe op is NOT DECODED.** What is decoded below is every argument that reaches them (the "port the engine" part).
The long-hand point list `CLNciFmt::calc_thd_pts` is computed in `wr_thread_cycle` but only feeds the boundary update /
display (`update_boundaries_linear`, `draw_llin_move`); it writes no NCI (the boundary update is ported 2026-12-17: 1.7).

## 1 Thread (opcode 63)

### 1.1 Call path (`CLThreadTp::bnci_lthread 0x18013ea80`)
| step | what (as read) |
|---|---|
| load | `FixLatheToolOrigin`, `SetMtHomePos`, `DatabaseRetrieve` the op ent into a 0x2938 stack copy; op = ent+0x68; **prm_lthread = ent+0x1228 = op+0x11c0**. DB failure -> return with no NCI. |
| guard | taper (prm+0x38 = op+0x11f8, **radians**) with abs > pi/2 -> return silently (no NCI, no error). |
| radii | the table 1.3 (crest / root radii, start / end Z with overrun, accel clearance) |
| machine | `GetOpLatheMachine`; failure -> `*ok = 0`. `lwr_sof(op, machine, 1)`. |
| first cut | op+0x12ab (cut count mode) == 0: first cut depth = op+0x1240 as stored (`prm_thread_cut`+8); else `find_first_cut_from_ncuts` (1.4) gives it from the cut count op+0x12a8, and `ncuts` (sVar6) = op+0x12a8 is passed on; mode 0 passes ncuts = 0. |
| start point | `find_thread_rapid_pt 0x18013f280` (1.5) -> p_2d. If it is within `tol` of `prev_nc_pt` the previous-point global is set to the 1e38 sentinel (0x47d2ced32a16a1b1) so the move is written. Flags short = 0x1000 when `fmt+0x293c` (the formatter's own flag, name NOT DECODED) is set. |
| move | `wr_lin_move(op, machine, 0 = G0, start point, feed op+0x310, 0, 1, flags)` |
| cycle | `CLNciFmt::wr_thread_cycle 0x1800c2c50(op, crest r, root r, root r at end, Z start, Z end, accel, ncuts, first cut, prm_lthread)` (1.6): writes `bnci_wr_l200` then `bnci_wr_l201`. |
| end | `SendLToolHome`. |

### 1.2 prm_lthread (op+0x11c0 = ent+0x1228)
Written for the post's parameter file by `bnci_wr_lthread_prm 0x1800c7460` (`bnci_wr_prm`, [lthread]; **MP number = id + 10400**:
400 -> 10800 ... 440 -> 10840; formats/opparams/param_reference.tsv). Dialog source: `CLThreadShape::MapToOp 0x180139de0`
(shape page) and `CLThreadCut::MapToOp 0x180136b70` (cut page). Names are the MP reference's unless marked by use.
All "length" values are op units; angles noted.

| op+ | prm+ | type | id / MP | meaning (source) |
|---|---|---|---|---|
| 0x11c0 | 0x00 | i16 | 422 / 10822 | thread name index (table row; Shape MapToOp +0xb758) |
| 0x11c2 | 0x02 | i16 | 423 / 10823 | allowance name index |
| 0x11c8 | 0x08 | i16 | 419 / 10819 | thread cut type: combo index 0 ID, 1 OD, 2 face / back (`bnci_lthread` branches on 0 / 1 / other; MP text agrees; unlike Rough's direction the MP text matches the code) |
| 0x11d0 | 0x10 | f64 | 400 / 10800 | **lead**: >= 0 = lead (length per rev); < 0 = -(threads per length) (Shape MapToOp: pitch radio 0 -> stored `-edit`, 1 -> `+edit`). Pitch p = lead if lead >= 0 else abs(1 / lead) (`wr_thread_cycle`, `find_first_cut_from_ncuts`, `bnci_lthread`). |
| 0x11d8 | 0x18 | f64 | 411 / 10811 | major diameter |
| 0x11e0 | 0x20 | f64 | 412 / 10812 | minor diameter |
| 0x11e8 | 0x28 | f64 | 413 / 10813 | start position (view coordinate: Z for cut type 0 / 1, X for face; `MapPointsToTplane` axis index 2 vs 0). Shape MapToOp: edit + the view offset (this+0xb768/770/778 by type). |
| 0x11f0 | 0x30 | f64 | 414 / 10814 | end position (same) |
| 0x11f8 | 0x38 | f64 | 415 / 10815 | taper angle, **radians** (dialog degrees x 0.01745329251994329, only rewritten when it differs > 1e-12) |
| 0x1200 | 0x40 | u8 | 416 / 10816 | cut side of axis (Negx checkbox): 1 = negative side; negates the radii (type 0 / 1 only) |
| 0x1208 | 0x48 | f64 | 417 / 10817 | major allowance |
| 0x1210 | 0x50 | f64 | 418 / 10818 | minor allowance |
| 0x1218 | 0x58 | f64 | 424 / 10824 | allowance tolerance |
| 0x1220 | 0x60 | f64 | 405 / 10805 | lead angle a1, **degrees** (written to MP x 0.017453); infeed flank |
| 0x1228 | 0x68 | f64 | 440 / 10840 | included angle a2, degrees (Shape MapToOp: forced >= a1); written x 0.017453; id 406 / 0x196 writes (a2 - a1) x 0.017453 |
| 0x1230 | 0x70 | u8 | none | flag = (dialog this+0xb744 != 0), the "diameter at large / small end" radio (`OnDiaAtLargeEndRb`); with the taper sign it decides whether the radii are shifted (1.3) |
| 0x1231 | 0x71 | u8 | 430 / 10830 | stored = NOT(allowance checkbox). **== 0: allowances + tolerance are applied** (`bnci_lthread`); MP name "Use allowance" is the opposite sense of the stored byte |
| 0x1238 | 0x78 | i16 | 409 / 10809 | **NC output type**: combo index 0 long hand (G32), 1 canned (G76), 2 / 3 further canned forms (the combo's item checks are `CCNCMachine::DoThreadLonghandPulloff / DoThreadCanPulloff / DoThreadBoxPulloff / DoThreadAlternatePulloff` for 0 / 1 / 2 / 3, so by use 2 = box, 3 = alternate); `find_thread_rapid_pt` tests == 2 |
| 0x1240 | 0x80 | f64 | 401 / 10801 | first cut depth (used when op+0x12ab == 0; with the minimum tol enforced by the dialog init) |
| 0x1248 | 0x88 | f64 | 402 / 10802 | last cut depth |
| 0x1250 | 0x90 | i16 | 420 / 10820 | number of starts (multi-start) |
| 0x1252 | 0x92 | u8 | 421 / 10821 | auto-compute acceleration clearance (forced 0 for face; Shape / Cut `ComputeThreadZClearance`) |
| 0x1258 | 0x98 | f64 | 403 / 10803 | acceleration clearance (Z run-up). Auto: abs(rpm op+0x328) x p / 450 when abs(lead) >= tol, else 0; dialog "revolutions" units (op+0x1260 == 1) store dialog value x p (`LeadToLength`) |
| 0x1260 | 0xa0 | u8 | 431 / 10831 | units flag of +0x1258: 1 = dialog value is in revolutions (MP writes it as %lf of a byte) |
| 0x1268 | 0xa8 | f64 | 432 / 10832 | clearance above the threads between passes (radial retract above the crest; `find_thread_rapid_pt` dVar10, `l200` arg) |
| 0x1270 | 0xb0 | f64 | 433 / 10833 | clearance added at the end of the thread pass (overrun after the end position; dialog "revolutions" units via op+0x1278) |
| 0x1278 | 0xb8 | u8 | 434 / 10834 | units flag of +0x1270 |
| 0x1280 | 0xc0 | f64 | 404 / 10804 | anticipated pulloff distance (stored 0 unless the machine offers the chosen output type's pulloff: `DoThread*Pulloff`; units via op+0x1288) |
| 0x1288 | 0xc8 | u8 | 435 / 10835 | units flag of +0x1280 |
| 0x1290 | 0xd0 | f64 | 408 / 10808 | amount of stock to leave for the spring cuts |
| 0x1298 | 0xd8 | i16 | 407 / 10807 | number of spring cuts |
| 0x12a0 | 0xe0 | f64 | 410 / 10810 | feed rate (`UpdateFeedrate 0x18013c990`, below) |
| 0x12a8 | 0xe8 | i16 | 437 / 10837 | number of cuts (used when op+0x12ab != 0) |
| 0x12aa | 0xea | u8 | 438 / 10838 | determine cut depths: nonzero = equal depth, 0 = equal area |
| 0x12ab | 0xeb | u8 | 436 / 10836 | determine cut number: 1 = by number of cuts (op+0x12a8), 0 = by first cut depth (op+0x1240) |
| 0x12b0 | 0xf0 | f64 | 439 / 10839 | tool lead-in angle at the start of the thread, **degrees**, dialog range -89.9 .. 89.9; written x 0.017453 |
| 0x12b8 | 0xf8 | u8 | none | multi-start flag (Cut MapToOp `this[0x937c]`; name by use) |
| 0x12b9 / 0x12ba | 0xf9 / 0xfa | u8 | none | multi-start direction / enable flags (by use, 1.3) |
Feed (`UpdateFeedrate`): t = edit (threads per length) if the pitch radio is TPI, 1 / edit if lead; if t >= tol the op feed
op+0x310 = (old feed > 0 ? spindle rpm : -1) / t, i.e. rpm x pitch per minute, or **-pitch per rev** (the per-rev sign
convention of section 5.2 of lathe.md). Op fields read besides the prm: op+0x310 feed (to `wr_lin_move`), op+0x328 rpm.

### 1.3 Radii, Z extent and accel clearance (`bnci_lthread`, all as read; "radius" = diameter x 0.5)
Let M = op+0x11d8, m = op+0x11e0, Ma = op+0x1208, ma = op+0x1210, tolA = op+0x1218, applied only if op+0x1231 == 0.
- type 0 (ID): d1 = m (+ ma + tolA), d2 = M (+ Ma + tolA); type 1 (OD): d1 = M (- Ma - tolA), d2 = m (- ma - tolA);
  crest radius R1 = d1 / 2 (start of the cut), root radius R2 = d2 / 2. (ID: the crest is the minor, OD: the major.)
- Taper t = op+0x11f8. bVar = (op+0x1230 == 0) ? t < 0 : t > 0. If not bVar and t != 0: add abs(Zstart - Zend0) x tan(-t) to R1 and R2
  (Zend0 = op+0x11f0, the end position **before** the overrun).
- type 2 (face): R1 = d1, R2 = d2 are the **diameters, not halved**, taken in the order (minor <= major ? (M - Ma - tolA, m - ma - tolA)
  : (M + Ma + tolA, m + ma + tolA)); the face case is read only this far.
- Zend = op+0x11f0 - overrun when op+0x11f0 <= op+0x11e8 (cutting toward -Z), else + overrun (overrun = op+0x1270): the overrun
  extends past the end position away from the start. R3 (root radius at the end) = abs(Zstart - Zend) x tan(t) + R2.
- cut side 1 (op+0x1200) and type < 2: R1, R2, R3 negated.
- accel = op+0x1258; multi-start (op+0x12b8 != 0 and starts (op+0x1250) > 1 and op+0x12ba != 0): accel +/- (starts - 1) x p / starts
  (+ when op+0x12b9 == 0, - otherwise; p = pitch).
Passed on: (R1, R2, R3, Zstart = op+0x11e8, Zend, accel, ncuts, first cut).

### 1.4 First cut from the cut count (`find_first_cut_from_ncuts 0x18013f0d0`)
Used only when op+0x12ab != 0. n = op+0x12a8 (0 -> first = 0). T = abs(R1 - R2) - spring stock (op+0x1290) - last cut (op+0x1248).
- equal depth (op+0x12aa != 0): first = T / n.
- equal area: w = p / 12 if (R2 < R1 or type 2) else p / 6; k = (tan(abs(a2 - a1)) + tan(abs(a1))) / 2 (degrees x 0.017453);
  area(d) = (k d + w) d; A = area(T); first = quad(k, w, -A / n), `quad 0x18013fb40(a, b, c)` = -c / b when abs(a) <= 1e-4 else
  (sqrt(b^2 - 4 a c) - b) / (2 a).
(`thdarea 0x18013fbd0(k, w, d)` = (k d + w) d.) Note: `find_thread_rapid_pt` picks w = p / 6 for root <= crest (the OD case) where this
function picks p / 12: **a real difference in the code as decompiled** (the sign-normalised comparison there; cannot be tested without an
oracle). Only the equal-area mode uses w.

### 1.5 The start point (`find_thread_rapid_pt 0x18013f280`; arguments R1, R2, R3, Zs, Ze, accel, ncuts, first cut)
Simple case OD, + side, not face, view origin o (Z component of `world_to_view(op+0x5c0, view op+0x6d2)`; type > 1 uses the second):
- zs = Zs - o, ze = Ze - o; sgn = +1 if ze <= zs else -1 (both negated otherwise); depth T = abs(R1 - R2).
- taper angle recovered X = atan((R2 - R3) / (zs - ze)).
- spring stock s = op+0x1290, taken as 0 if spring cuts (op+0x1298) < 1; last cut L = op+0x1248; clearance c = op+0x1268;
  lead-in angle q = op+0x12b0 x 0.017453.
- number of passes n (this decides only the first pass depth d1 here, the post cuts them):
  - equal area (op+0x12aa == 0): k, w as 1.4 (w from `find_thread_rapid_pt`'s own rule); Atot = area(T - s - L); if ncuts == 0:
    base = first cut == 0 ? area(T) - Atot : area(first cut); base >= 1e-8; n = floor(Atot / base + 1), max 1000; Aper = Atot / n.
  - equal depth: D = T - s - L; if ncuts == 0: n = int(D / first cut), >= 1; per = D / n.
  - L > 1e-12: n += 1.
  - d1 = first pass depth: n == 1 with L > 1e-12 -> L (equal area: quad(k, w, 0) + L); equal area -> quad(k, w, -Aper); equal depth -> per.
- radial rapid: taper X <= 0: c + R3 + T (= crest + clearance for a straight thread); X > 0: T / (1 - tan(q) tan(X)) + tan(X) x accel + c + R2.
- Z of the rapid: NC output type == 2: zs + accel; else (T - d1) tan(q) / (1 - tan(X) tan(q)) + zs + accel (q < 0 adds tan(-q) x T on top).
- output p_2d: face: (o + radial x sign, second origin comp + Z x sgn...); otherwise (o_x + Z x sgn, o_y + radial). The face branch is read only
  roughly; NOT DECODED beyond that.
**Straight OD thread, + side, no lead-in angle (q = 0), no taper: the rapid is (Z = Zstart + accel, radius = crest + clearance)**; whether NCI X is
radius or diameter is the unresolved XY_to_lathe question of lathe.md 5.3 (the dump does not show the conversion).

### 1.6 The cycle records (`CLNciFmt::wr_thread_cycle 0x1800c2c50`)
`bnci_wr_l200(short spring cuts op+0x1298, spring stock op+0x1290, pulloff op+0x1280, starts, clearance op+0x1268, lead-in angle rad
op+0x12b0 x 0.017453, char equal depth op+0x12aa, short ncuts, ok)`; starts = op+0x1250 only if multi-start (op+0x12b8 and count != 0) else
1, **negated when multi-start and op+0x12b9 == 0**.
`bnci_wr_l201(a, b, c, d, lead op+0x11d0, first cut, last cut op+0x1248, accel, a1 rad, a2 rad, NC type op+0x1238, face flag, e, ok)`;
a..e are the view-transformed (view op+0x6d2 -> world -> Tplane op+0x572) coordinates of the three points A = (Zs, R1), B = (Ze, R2),
C = (Ze, R3) (radial axis index = !face, Z axis index = face), picked as a = A[axis0], b = B[axis0], c = A[axis2], d = B[axis2], e = C[axis0]
(as the decompile selects them; the axis-index bookkeeping `local_222` / `local_224` is read, not verified). Also
`wr_thread_cycle` runs `calc_thd_pts 0x1800be7c0` (long-hand infeed zigzag points per pass, number n = 2 x depth span / (p / starts)) for
the stock / boundary update only. Record byte layouts: NOT DECODED (mccore).

### 1.7 The stock a Thread cuts (2026-12-17) [D, ported: lathe_thread.c lathe_thread_cuts]
`wr_thread_cycle 0x1800c2c50` before the records, with the previous point put back after it: the root at the start, and one pitch further when the thread is
longer than a pitch + the pull-off (op +0x1280), each with `update_boundaries_linear(1, point - V, point)`, V = calc_thd_pts' step from outside to the root
along the lead-in side (angle a1; straight for the infeed type 2 or a1 = 90); then the zigzag's root points among its last six that lie past those two,
`(1, p, p)`; then the last point to the point off the thread. The tool outline is THDINSERTCLASS::MakeGeo 0x180185690; OpType 0x18010f9c0 for opcode
63: IDTool 0x18014ffb0 of a threading tool. Oracle: the stock tien.mcam op 16 leaves.

## 2 Lathe Drill (opcode 64)

### 2.1 Call path (`CLDrillTp::bnci_ldrill 0x18002aa30`)
| step | what (as read) |
|---|---|
| load | `FixLatheToolOrigin`, `SetMtHomePos`, `GetOpLatheMachine`, `tp_get_all(op, ent copy, &tp array, &count)`; **only the first drill point is used** (tp + 0x98; the array is freed after reading it). No point -> no NCI. |
| point | `world_to_lathe(tp+0x98, view op+0x570 ...)` -> (x, y, z) and `world_to_view(.., op+0x6d2)` -> `RemoveWCSOriginFromPt3D`; the view y +- tool diameter / 2 (op+0x2e8) is the band used for the stock-face search |
| stock face | `BOUNDARYCLASS::PolygonDefined(poly)` with poly = {0x1b, 0x1c, 0x1d, 0x1e}[2 x (op+0x541 != 0)], then `YStatus` picks the neighbouring polygon id (by the sign of the view y); top turret (op+0x541 == 0): `GetMaxX(poly, y - d/2, y + d/2)`, bottom: `GetMinX`; the -1e30 / +1e30 "none" result falls back to `MaxX` / `MinX` of the polygon; -> `wcsX_to_latheZ` = stock face Z at the hole. No polygon: 0. |
| R | feed plane Zr (param to the writer): op+0x130 (R incremental) == 0: `wcsX_to_latheZ(op+0x128)`; else hole z (third coordinate of `world_to_lathe`) + op+0x128, or, with the polygon defined and op+0x126a set, op+0x128 + stock face Z |
| clearance | op+0x111 == 0: Zc = Zr; else Zc: op+0x110 == 0 -> `wcsX_to_latheZ(op+0x108)`; else op+0x108 + hole z, or + stock face Z when the polygon is defined and op+0x1269 set |
| depth | op+0x140 == 0 -> `wcsX_to_latheZ(op+0x138)`, else hole z + op+0x138; **tip comp (op+0x1200 != 0)**: depth -= tip + op+0x11f8 (breakthrough) for the top turret, += for bottom (op+0x541), tip = `ToolTipLength(dia op+0x2e8, point angle op+0x300)` = tan((90 - angle / 2) deg) x dia / 2 when both > tol (else 0) |
| write | `lwr_sof`, `wr_ldrill_cycle(tp, machine, (x, y), Zc, Zr, depth)`, `SendLToolHome` |
(the stack offsets of the ent copy map to op: local_2838 = op+0x108, +0x110, +0x111, +0x128, +0x130, +0x138, +0x140, +0x541, +0x11f8, +0x1200, +0x1269 / +0x126a, as the formats/nci_writer.md mill drill uses +0x108 / +0x111 / +0x128 / +0x138 / +0x11f8 / +0x1200.)
Which of the third coordinate / second coordinate of `world_to_lathe` is the hole's Z: `wr_ldrill_cycle` compares `param_3[1]` against the Z values
(sign test below) and `bnci_ldrill` adds the **third** coordinate as hole z: **NOT RESOLVED** (by use: both are the hole's Z).

### 2.2 prm_ldrill and the writer (`bnci_wr_ldrill_prm 0x1800c6200`, MP number = id + 10000)
| op+ | type | id / MP | meaning |
|---|---|---|---|
| 0x11c0 | i16 | 500 / 10500 | **drill cycle** (combo index 0..19, `OnSelchangeCycleCombo`: names are the post's text page 40 entries 12 x index + k, so the cycle names are post-defined: NOT DECODED here; formats/opdlg_fields.tsv row 25595 for the mill page: same index scheme) |
| 0x11c8 | f64 | 507 / 10507 | first peck increment (text entry k = 7 by the mill page; same control scheme here) |
| 0x11d0 | f64 | 508 / 10508 | subsequent peck increment |
| 0x11d8 | f64 | 509 / 10509 | peck clearance |
| 0x11e0 | f64 | 510 / 10510 | retraction distance for chip break |
| 0x11e8 | f64 | 503 / 10503 | dwell |
| 0x11f0 | f64 | 520 / 10520 | shift value |
| 0x11f8 | f64 | none | breakthrough amount (read by `bnci_ldrill`, tip comp) |
| 0x1200 | u8 | 511 / 10511 | adjust depth per drill tip (tip comp) |
| 0x1208 | f64 | 519 / 10519 | drill point in Z (reference Z: in `bnci_wr_ldrill_prm` the written R / retract / depth are `value - op+0x1208` when their incremental flag is set); not read by `bnci_ldrill` |
| 0x1210 | f64 | 502 / 10502 | drill X position (written only; position comes from the tp point) |
| 0x1218.. | f64 x 10 | none | `bnci_wr_l82` argument block (ent+0x1280 = op+0x1218): NOT DECODED, layout in the writer |
| 0x108 / 0x110 / 0x111 | f64 / u8 / u8 | none | clearance value / incremental / enable (read by `bnci_ldrill`, **not** written to the param file) |
| 0x118 / 0x120 | f64 / u8 | 505 / 10505 | "retract plane" + incremental flag; written to the param file, **not read** by `bnci_ldrill` |
| 0x128 / 0x130 | f64 / u8 | 504 + 513 / 10504 | feed plane (R) + incremental flag (id 514 = flag, 513 = value minus op+0x1208 when incremental) |
| 0x138 / 0x140 | f64 / u8 | 506 + 517 / 10506 | depth + incremental flag (518 flag) |
| 0x300 | f64 | 512 / 10512 | tool tip angle (degrees; `ToolTipLength`) |
| 0x1269 / 0x126a | u8 | none | "measure from stock" flags for clearance / feed plane (by use, 2.1) |
Defaults: NOT AVAILABLE (LATHE_INCH defaults and millturn.mcam_8 not mounted). (2026-11-28: measured since - formats/lathe.md 14.2; the
Drill page's controls -> these fields: formats/drill_dialog_fields.tsv; the new Drill command: lathe.md 14.)

### 2.3 The cycle (`CLNciFmt::wr_ldrill_cycle 0x1800c2150(ent, machine, p_2d (x, y), Zc, Zr, depth)`)
- Esc (`KeyPress(0x1b)`) -> ok = 0. The point converted back: X = `latheX_to_wcsY(x)`, Zc / Zr / depth via `latheZ_to_wcsX`.
- If the point (Zc, X) equals `prev_nc_pt` (tol): prev := 1e38 sentinel and only a graphics move (`gr_lin_move`, rapid feed `RapidFeedrate`);
  else **`wr_lin_move(op, machine, 0 = G0, (Zc, X))`**.
- Boundary / display: Zc -> Zr line, then the feed line Zr -> depth through `update_boundaries_linear`; the depth is nudged by 1e-7 toward the stock when
  within 1e-7 of the stock face (`GetMinX` / `GetMaxX` of polygon 0 / 2 by op+0x5a9).
- Then **`bnci_wr_l82(ent, ent+0x1280)`** and **`bnci_wr_l81(ent, (depth, X), (Zc, X), A, R)`**; A = Zc, R = Zr with this sign rule when
  `GetProdEnableBits() bit 8 == 0`: take the absolute value, then flip the sign when (value - y) x (value - depth) <= -1e-12 (`as read`, meaning NOT
  DECODED; y = `param_3[1]`).
- After: fmt+0x250 := 1, `prev_nc_pt` := the rapid point, fmt+0x292e := 0x51 (last-NCI-id marker, by use; the previous value moved to +0x2930).
  The cycle's feed, peck / dwell values and tool tip: read by `bnci_wr_l81` from the ent (not in the dump).
- No drill motion beyond the G0 is written by mclathe.dll; the canned cycle is the **post's**, as for mill drills (formats/nci_writer.md section 10: mill
  81 = first point, 82 = parameters, 100 = further points; the lathe writers `l81` / `l82` are separate exports, so the layout may differ: NOT DECODED).

## 3 Lathe Point (opcode 65)

### 3.1 `CLPointTp::bnci_lpoint 0x180108290` (global wrapper `bnci_lpoint 0x1801081d0`; interactive `lpoint 0x180109750`, `tp_pt_*`)
- `tp_get_all` (tp ent stride 0x388; point = tp+0x98, **motion code = (short)(double at tp+0xd8)**); `iStack_28a8` = count 0 -> `*ok = 0`.
- `lwr_sof`; for each point, world -> view (op+0x6d2), then by the code:
  - **-1** (first point of the toolpath marker; by use "move to first position"): first point -> `wr_lin_move` with gcode **-1 (0xffffffff)** (meaning NOT
    DECODED); later -> rapid pair via `TOOLPATHOPCLASS::CalcRapidPts` (components defined) then `update_boundaries_point(0)` and `wr_lin_move(.., 0 = G0, .., feed)`.
  - **0** (rapid): first point -> `wr_lin_move(-1)`; later -> `gr_lin_move` / `wr_lin_move(-1)` after a `ToolDiffRapid` safe-path check (extra rapids from
    `CalcRapidPts`); plain case: **one `gr_lin_move` (graphics, rapid)**: i.e. a rapid between points writes the move through the -1 / 0 path only when the
    tool path needs a detour; the plain case (no components defined) shown in the dump calls only `gr_lin_move` (graphics move, `RapidFeedrate`-less, feed 0), no `wr_lin_move`
    (by use; **NOT DECODED**: whether a plain rapid reaches the NCI some other way).
  - **1** (feed): `update_boundaries_point(1, prev, point)`; ok -> `wr_lin_move(.., 1 = G1, point, feed op+0x310, 0, 1)`.
  - other values -> ok = 0.
- `SendLToolHome`. No params file section content (`bnci_wr_lpoint_prm 0x1800c70f0` writes only the common header via `FUN_1800c7960`).
So the only decoded Point rule: **a feed-coded point (tp+0xd8 == 1) is one G1 at the op feed op+0x310**; rapid / first-position handling NOT DECODED.

### 3.2 Re-read 2026-12-02 (decomp/mclathe_all.c l.179633-179960 and l.181423)
- bVar2 = "no move written yet" (true until the first wr_lin_move / gr_lin_move). Code -1: first -> `wr_lin_move(gcode -1, P, op feed, 0, 1)`
  (the rapid "as is", lathe_nci.h lnw_wr_lin -1); later: with components CalcRapidPts(prev_nc_pt, P) (origin removed / added) -> 0..2 `gr_lin_move`
  G0 at feed 0.0, then `update_boundaries_point(0)`; ok -> `wr_lin_move(gcode 0, P, ..)`, not ok -> the point is skipped (RestoreComponents).
- Code 0: first -> `wr_lin_move(-1, P)`; later: with components ToolDiffRapid(prev, P) (HideBoundaries) and, when it returns >= 0 or < -2
  (`1 < iVar7 + 2U`), CalcRapidPts' corners + update_boundaries_point(0) -> ok: `wr_lin_move(-1, P)`; else (and always without components) **one
  `gr_lin_move(G0, P, feed 0.0)`** - the plain rapid IS written (gr_lin_move writes the NCI record, as lnw_gr_lin). This settles 3.1's open point.
- Code 1: update_boundaries_point(1) ok -> `wr_lin_move(1, P, op feed)`; not ok -> skipped. Other codes -> ok = 0.
- `CLPointTp::update_boundaries_point 0x18010aa80`: *ok = 1; only when ComponentsDefined && op +0xb3c: the start moved 0.002 in / 0.05 mm towards P for a
  rapid (none when closer); BackupGrComponents; ToolDiffRapid / ToolDiffLin(1, start, P); >= -1 -> ErasePrevBoundaries / Show; >= 0 (a component
  hit) -> FUN_18000b8e0(.., 0x2c3) (a warning dialog, NOT DECODED) and *ok = (its answer == 0).
- Port status: see 3.3 (ported 2026-12-02 on lathe-grvtool, components refused). Without components the rules above are complete (lwr_sof / SendLToolHome as lathe_rapid.c);
  TUTORIAL #1 op 6 / X9 op 8 have components (mill-turn group, LGN-2) -> ToolDiffLin / ToolDiffRapid (stock-model update) would be needed.

### 3.3 PORTED 2026-12-02 (branch lathe-grvtool): cam2d.c gen_lathe_point, cam_fileop.c opcode 65 -> CAM_LFACE
- The points: the op's TP references of kind 1 in file order (mcam_load.c TpRef: xyz = tp +0x98, pt_code = the double at tp +0xd8). The code is
  `(short)(int)` of it: cvttsd2si gives 0x80000000 outside the int range, so -> 0 (TUTORIAL #1 op 6 stores -1e38: a rapid).
- world_to_view (op +0x6d2 = Top only, the view matrix; the view origin is not applied here - op 6's view origin is -1.5434 and its point (0.125,
  2.4) is the stored NCI (Z, X)); XY_to_lathe with the tool plane rows (B6, B7 / B0, B1) as lathe_groove.c; a tool plane origin or a plane whose
  Y axis is not the view normal: refused.
- First point: `lnw_wr_lin(-1, P, op feed +0x310)` (a G0 carrying the feed). Later points without components (update_boundaries_point: *ok = 1,
  nothing else): -1 -> wr_lin_move(gcode 0) (refused when the move would change both axes: wr_lin_move's GetPlungeDirection corner for opcode 65
  NOT DECODED), 0 -> one gr_lin_move(G0, P, feed 0.0), 1 -> wr_lin_move(1, P, op feed). Other codes -> refused (bnci_lpoint *ok = 0). No points -> refused.
- With components (ComponentsDefined, lathe_touch_open) any point after the first is refused: CalcRapidPts / ToolDiffRapid / ToolDiffLin in
  update_boundaries_point and the warning 0x2c3 (FUN_18000b8e0) are NOT PORTED for this op.
- Then lathe_start_end_rapids (lwr_sof / SendLToolHome) as the other lathe engines.
- Oracle: TUTORIAL #1 TURNING TOOLPATHS.mcam op 6 (2017) and TUTORIAL #1 TURNING Toolpaths.mcx-9 op 8 (X9): 1 / 1 move MATCH (G0 Z0.125 X2.4 /
  Z0.125 X5), with and without LATHE_NEWOP_TEST_MILLTURN. Without it the start / end rapids warn "current group not lathe / mill-turn"; with it
  they warn at the cutoff tool's outline (ModifyToolOrientAutomatic with a turret / B angle NOT PORTED). Both oracles are a single first point, so
  the later-point rules above are UNVERIFIED (no stored op has them).

## 4 Common header written to the parameter file (`FUN_1800c7960`)
For all three: ids 1 (op +0x336), 2 (+0x2e0), 3 (+0x30c), 4 (+0x4b8 short = tool no.), 5 / 6 (+0x4c0 / +0x4c8), 7 / 8 (+0x870 / +0x878), 0x14 / 0x15
(cc chars of op+0x568), 0x16 (+0x330), 0x1e / 0x1f (abs of feed +0x310 / +0x318), 0x20 / 0x21 ('R' if negative = per rev else 'M'), 0x22 (rpm +0x328), 0x23 ('R' + (op+0x32d != 0): spindle
dir), 0x24 (+0x548), 0x28 / 0x29 / 0x2a (+0xfc / +0x100 / +0xf8), 0x37 (post file name, upper case), 0x50..0x52 when op+0x150 (+0x158 / +0x160 / +0x168).

## 5 What is decoded well enough to port
- **Thread: the engine's own work** (not the post's passes): guard, the radii / extent / accel rules (1.3), the first cut depth from the count (1.4),
  the start rapid point (1.5, simple case exact: `(Zstart + accel, crest + clearance)`), the argument lists of `l200` / `l201` (1.6), the feed (1.2).
  Checkable only once the record layout and an oracle exist.
- **Drill: the position, R / clearance / depth rules (2.1)** incl. the stock-face lookup, tip comp and the G0 move; the argument lists of `l81` / `l82` (2.3).
- **Point**: the feed-coded point (3.1).

## 6 NOT DECODED / functions still to read
1. **mccore `bnci_wr_l200`, `bnci_wr_l201`, `bnci_wr_l81`, `bnci_wr_l82`** (ordinals 9786 / 9787 / 9790 / 9791; addresses not in the exports file): the record
   ids, sizes and field layout; without them no thread or lathe-drill NCI can be written. Next step: dump these four (Ghidra DumpDecomp on mccore) and compare with the
   mill `bnci_wr_81 / 82` layout in decomp/nciw/core_wr.c.
2. A reference NCI for a Thread op (canned and long hand) and the millturn.mcam_8 drill ops 3 / 14 (files not mounted here): the rapid point, the 200 / 201 fields,
   whether NCI X is radius or diameter (`XY_to_lathe`, mccore).
3. `find_thread_rapid_pt` face branch (type 2); the w = p / 6 vs p / 12 difference (1.4 / 1.5); `calc_thd_pts` internals (only used for the boundary update);
   `CCNCMachine::DoThread*Pulloff` (when the machine allows each output type and what the stored pulloff becomes); the thread table `CLThreadTable` (name -> major / minor);
   `CLThreadFml` (formula); the fields +0x12b8 / +0x12b9 / +0x12ba and +0x1230 (1.2).
4. Drill: the cycle names / which controls each cycle enables (post text page 40 via `CPostText::GetTextFromPageIndex`, `CLDrillProp::OnSelchangeCycleCombo`, around line 29230 of the dump; address not noted); the `wr_ldrill_cycle` sign rule and the second / third coordinate of `world_to_lathe`; `wr_lin_move` with gcode -1; fmt+0x292e / +0x2930, fmt+0x250.
5. Point: `wr_lin_move` gcode -1, `TOOLPATHOPCLASS::CalcRapidPts` / `ToolDiffRapid`, the meaning of tp+0xd8 values, what a plain rapid point writes.
6. Defaults of all three ops (LATHE_INCH / LATHE_MM `.mcam-defaults`, not mounted): none quoted.

## 7 Thread PORTED (2026-11-28, branch lathe-thread on lathe-new-cutoff): viewer/lathe_thread.c
Status: the engine is ported; **UNVERIFIED against Mastercam** - no Thread op with stored NCI exists on this machine.
- Searched for opcode 63 (every file with the 0x98 part header): ~/mastercam-re/files (incl. the hashed copies), `<windows>/Users/Public/Documents/
  shared Mcam2017`, <mastercam-samples> (912 parts, all .mcam there), tools/tests/screenshots/PARTS. Thread records only in
  LATHE_INCH / LATHE_MM `.mcam-defaults` / `.mcam-operations` (op 3 inch, op 6 mm) and four hashed copies of those files in ~/mastercam-re/files -
  none carries NCI. No `.nci` file anywhere on the machine. So nothing below is checked against Mastercam's output.
- Record layouts: 200 / 201 are decoded since this doc was written (formats/lathe_nci_records.md 2.3: `bnci_wr_l200 0x1800943b0`, `bnci_wr_l201
  0x180094520`), so section 0's "NOT DECODED" for them is superseded.
- What the port does, as 1.1 - 1.6 read (every expression in the decompile's order): bnci_lthread's guard (taper beyond +/- 1.570795326794896 rad:
  no NCI - refused here with that reason), the radii for ID / OD (halved) and face (not halved) with the allowances when op +0x1231 == 0, the taper
  shift by op +0x1230 and the sign of the taper, the overrun away from the start, R3, the negative side; the multi-start accel shift (op +0x12b8 /
  +0x1250 > 1 / +0x12ba; +/- by op +0x12b9) **which also rewrites the stack copy's lead into the positive pitch** (local_17e0: the copy is what
  find_first_cut_from_ncuts, find_thread_rapid_pt and wr_thread_cycle read, so record 201's lead is then the pitch); the first cut (op +0x1240, or
  find_first_cut_from_ncuts with its w = p / 12 for R2 < R1 / face); find_thread_rapid_pt in full incl. the face branch (output (radial, Z) swapped)
  and the `(short)(int)` truncations of the pass count (x86: out of range -> 0); the one G0 (`wr_lin_move` gcode 0 at op +0x310: lathe_nci.h
  lnw_wr_lin, the first move of the op); record 200 (starts: 1, or op +0x1250 when op +0x12b8 and != 0, negated when > 1 and op +0x12b9 == 0 -
  the 200 test does not read op +0x12ba) and 201 (the points A = (Zs, R1), B = (Ze, R2), C = (Ze, R3) with the third component left over from the
  previous point, view_to_world(op +0x6d2) -> world_to_view(op +0x572), a / b / c / d / e picked by local_222 / local_224).
- `calc_thd_pts` returns >= 1 unless calloc fails (read in full): wr_thread_cycle then writes 200 / 201 whatever the zigzag; the zigzag itself is only
  drawn / used for update_boundaries_linear (the stock): **not ported** (no display of the passes; the toolpath shown is the G0 alone).
- Refused: planes other than the measured ones (view Top with the identity matrix, Tplane rows (0,1,0) (0,0,1) (1,0,0), both origins 0: as
  lathe_drill_gen), start = end (find_thread_rapid_pt's atan of x / 0), a start point that is not a number.
- The start / end-of-operation rapids (lathe_rapid.c) are applied to a stored op as for the other engines; for opcode 63 they refuse at
  LATHEPROJECTCLASS::OpType / the threading tool outline (THDINSERTCLASS: NOT PORTED) and the op keeps its moves with that warning. After the cycle
  Mastercam sets prev_nc_pt to the start point (local_1f8; FUN_180166910 with components: NOT DECODED) and fmt+0x292e / +0x2930 = 0xc9 / 0xc8.
- Hooks: cam_fileop.c opcode 63 -> CAM_LFACE; cam2d.c gen_lathe_thread (the record alone: a Thread op has no geometry) -> CamOp.m (the G0) and
  CamOp.lthr / lthr_rec (200's 8 fields, 201's 13, in the writers' argument order); cam_cli `--lthread F` prints them; tools/tests/lathe_oracle.py
  compares 200 / 201 field by field (within its tol) when a stored Thread has them (a difference -> DIFFERS).
- The post (viewer/mp): rd200 / rd201 and the pthread0$ / CPostThread machinery are NOT DECODED there (mp_nciloop.c 2925, nci_ascii.c 607 warns
  "lathe thread record"); our NCI writer does not write lathe ops at all (nci_write.c: "lathe / wire operations are not written"), so nothing reaches
  the post from a regenerated thread: no post output format changed.
- Checks: tools/tests/lathe_thread_test.sh - LATHE_INCH.mcam-defaults op 3 worked out by hand (G0 Z0.210944 X0.225, first cut 0.0120487, records
  200 / 201) and 21 record edits (ID, equal depth / area by first cut, first cut 0, last cut + spring cuts, taper both ends, negative X, allowances,
  overrun toward +Z, multi-start both directions and not enabled, negative lead-in, NC type 2, pitch lead, face) against a separate Python reading of
  1.3 - 1.6, plus the refusals: LATHE THREAD TEST OK.
