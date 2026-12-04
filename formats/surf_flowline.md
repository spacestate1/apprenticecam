# Surface Finish Flowline (classic op 14 = 0xe, mcmsurf msurf_flow) - decode and port (2026-12-03)

Port: viewer/cam3d_sflow.c `gen_sfinish_flowline` (CAM_SFFLOW = 36, cam_cli `sfflow`), the list engine `plm_raw_flowlines` /
`plm_trim_loops` in viewer/mcpartline_mesh.c (make_raw_flowlines, mccore 0x18058bf80), oracle tools/tests/sfflow_oracle.sh.
"l.N" = decomp/mcmsurf_all.c (2017 mcmsurf.dll); "asm @X" = objdump of ~/mastercam-re/files/mcmsurf.dll / mccore.dll (no Ghidra
needed); "core l.N" = ~/mastercam-re/work/sc3/flow_core.c. Appendices A-G are the decode notes in full, cited "fl A.x" etc.
Appendix H: the join keys and the oracle file order (5 of 6 runs predicted). Appendices I-L (srf-flowline2, 2026-12-03): I the surface
topology (FUN_180063620 / FUN_180056ef0 / FUN_180053540 / FUN_18005cb60 / FUN_180067260, ported: cam3d_sflow_topo.inc), J the gouge
check slice / envelope (FL-3), K the new-op flow (ribbon, Flowline data dialog 141, page 1041, defaults), L the FL-2 row-order search. This extends formats/surf_classic3.md 6 / 8 and corrects 2.3a there (FUN_1805851e0 is not the scallop step, see 3).

## 0. Status
- Regenerates the corpus' only stored Flowline op with NCI (PROJECTBLEND.mcam op 12, 2017 Handbook Volume 2; the X9 copy holds the same
  op, record identical; the 2018 copy has no NCI; opcode 8 (Flowline rough) has no NCI anywhere; corpus scan = the 2026-12-02 survey's
  tools/mcam_walk.py table, 2232 rows). Result section 10: every reference point within 0.0007 of our path, every point of ours within
  0.0009 of Mastercam's.
- srf-flowline2: the surface topology is decoded and ported (4.1, appendix I; FL-1 now covers only the labelled helper approximations),
  the op-14 pages 999 / 1041 and the defaults op 14 are wired (11). srf-flowline3: the Flowline data step (dialog 141) is ported.
- 2026-12-03 (branch dec-1203): the user's FL-4 answer "Accept overlay" closes FL-4 - the 3D Mill / Router gallery item "Flowline"
  and the menu Surface finish > Flowline start a new op 14 (11). FL-1 / FL-2 / FL-3 / FL-5 / FL-6 stay as recorded (labelled ours).

## 1. Record fields (record = op + 0x68; oracle values, 2017 = X9, raw length 10552)
| rec | meaning | oracle | source |
|---|---|---|---|
| 0x1240 | total tolerance (msurf_chord_dev; cur_op +0x11d8 = FUN_18059c680's minimum step) | 0.001 | l.340017; mccore 18059c907 |
| 0x2e0 | stock to leave | 0 | |
| 0x1300 | cutting method (msurf_cutting_method): 0 Zigzag, 1 One way | 0 | msurf_map case 0xe l.340226 |
| 0x1302 | cut control by distance (byte); 0 = chord 0.9 x tol | 0 | l.45405-45407 |
| 0x1308 | cut control distance | 0.01 | |
| 0x1310 | stepover by distance (byte); 0 = scallop | 0 | l.45408-45413 |
| 0x1318 | stepover distance | 0.05 | |
| 0x1320 | scallop height | 0.002 | |
| 0x1328 | gouge check | 1 | FUN_180076030 l.78519-78523 |
| 0x1340 | G: the seed's orientation signs (bit 0 -> +0x82 = -1, bit 1 -> +0x84 = -1) | 2 | FUN_180062d00 l.67464-67539 |
| 0x1342 | F: bit 0 cut direction (1 = lines along v), bit 1 reverse | 1 | FUN_180058390 l.59352; asm 180044605 |
| 0x1348 | edge tolerance (FUN_180047e00: used when > the tolerance) | 0 | fl A 1.1 |
| 0x1350 | Single row only (control 1147, dialog 1041): on = the classic msurf_flow body | 0 | FUN_18004fca0 l.52338 |
| 0x1358 | link extension (FUN_1801300f0 -> op +0x12f0) | 0 | fl G 2 |
| 0x1360 / 0x1362 / 0x1368 | Rib cut (control 686) 0x1362; its count 0x1360 (s16, page 1041 MCInt 1..32000, no control) and resolution
0x1368 (control 691, % of D shown x 100) are read only with 0x1362 set (FUN_18012a310 l.197488-197491: DAT_1804e6377 = 0x1362, F := 1 - F,
both steps = 0x1368 x D; FUN_18003cd50 l.41596-41609) | 0 / 0 / 0 (defaults 1 / 0 / 0.5) | K 3 |
| 0x12e8 | depth limits | 0 | |
| 0x1239 | tip comp (1 Tip) | 1 | |
| 0x1288 / 0x1290 / 0x1298 | short gap as % / distance / % | 1 / 0.15 / 3.0 | FUN_18007abe0 l.81150-81193 |
| 0x12a0 | short-gap type (% 100 % 10): 1 = Broken | 51 -> 1 | l.340025-340027 |
Tool 1/4 BALL ENDMILL D 0.25 r 0.125 (inch); heights clearance 5.0, retract 2.0, feed plane 0.25 (incremental).

## 2. Which engine
msurf_flow (FUN_18004fca0 l.52338): DAT_1804bf6c6 = (rec 0x1350 == 0). Single row only ON -> the classic body (FlowUtl.cpp: boundary
segment files, chaining, per-surface windows, FUN_180043530 / FUN_180045e60; fully described in appendix A, NOT PORTED). OFF (the oracle,
and Mastercam's default) -> FUN_1800666b0 -> FUN_180066740 = CFlowToolPath (FLOWUTL2.cpp), fl C 1:
```
SetFlowSurfs (FUN_18005efc0) -> E = FUN_180047e00 -> FUN_180056e50 (connections, orientation) -> FUN_180058390 (4 boundary passes per surface)
-> AlignAndFlowSurfs FUN_180054120 (zones, bands, rows, the lines) -> FUN_18005b280 (join) -> FUN_180044a10((F >> 1) & 1, flowit.tmp)
-> stage 2 FUN_180041d90 -> FUN_18007abe0 -> FUN_180076030 (order, zigzag, links) -> FUN_180136670 (NCI)
```

## 3. Parameter lists: make_raw_flowlines (mccore 0x18058bf80; fl B)
FUN_180040a90 (per boundary pass, args (0, ent, direction, steps, 1, r, R - r)) runs make_raw_flowlines in passes: A = mode 0 with both
steps the chord step (0.9 x tol) - the along-cut list; B = the stepover mode (2 scallop) with (steps[dir], steps[1 - dir]); C = mode 1.
side = !(ent +0x6e bit 2) XOR reverse (asm 180040b50..180040b6c). make_raw_flowlines: find_base_surface; the parameter box (kind 10:
the trim loops' boxes FUN_180591650 with tol 0, else the surface's own range); get_evaluation_grid; L = 0, S = 1; FUN_180581f00 on the
base offset by side ? +(p3 + p4) : -(p3 + p4); counts ceil(L / S) (sum < 1 -> S[0] = max(S[0], tol)); FUN_18058e2a0 merge; FUN_18057e440
params. FUN_180581f00 with a mode != 0: inset 0.05 x span; FUN_18059c680 at the corners (u: A, C, B, D with chords |AB|, |CD|; v: A, B,
C, D with |AC|, |BD|); diag_len / flat cells / strip merge only with both modes 0. FUN_18059c680 (core_tess.c l.9771): ball w =
2 sqrt(R^2 - (R - h)^2) (h >= R: D), min(w, D), max(w, cur_op +0x11d8); L = max(chord, |S_k| span / 0.9). FUN_1805851e0 runs only when
R - r > 2 step (a flat) - never for a ball (correction of surf_classic3 2.3a). Port: steps_581f00's mode branches + sc_step,
plm_raw_flowlines (also returns the spans and their counts). Mode 1 (FUN_18057e630) not ported -> refused.

## 4. Rows: zones and bands (fl C 5, fl D)
### 4.1 Topology (appendix I; ported in viewer/cam3d_sflow_topo.inc)
- Boundaries FUN_180063620: an untrimmed surface = one outer counter-clockwise loop (umin,vmin) -> (umax,vmin) -> (umax,vmax) -> (umin,vmax)
  of chord polylines; a kind 10 surface = one loop per trim loop (outer = find_outer_bndno, cw = signed turning sum < -1e-6), points
  bisected until the 3D chord midpoint is within 0.8 E.
- Connections FUN_180056ef0 for each pair whose 3D boxes overlap (+E): FUN_1800641e0's covered edges (both ends within t = min(t_e) of
  the other loop; t_e = E, or half the box diagonal of an edge smaller than 2E), maximal cyclic runs -> FUN_180053540's records (neighbour,
  neighbour loop, key per loop pair, (s, e), reversed when the 3D directions oppose) with the fields 7a = |dv| <= |du|, 7c (the inward
  normal's sign, flipped by cw / inner loop / reversed), 7e (the run's direction sign).
- Orientation: the seeds (FUN_180062d00, first unset surface in list order: dir = F & 1, +0x82 / +0x84 from G) and the flood
  FUN_18005cb60 (the sign rules I 3; a disagreement = error 1 -> warning 0x1bc, refused).
- Processing order: FUN_1800674d0's insertion sort with the vote FUN_180067260 (the connections across the row direction only).
- Bands are carried through the edge map (FUN_180061f10 -> FUN_1800627a0: uv interpolation on the run, the 3D point, nearest point on
  the twin run). On the oracle: every surface dir 1, +0x82 = 1, +0x84 = -1 (1131 too: its shared edge runs against 982's, the flood flips
  its sign twice), the comparator votes 0 everywhere (all the connections run along u) so the order is the list order 983, 984, 985,
  1131, 1134, 982 - the file order of appendix H.
- Ours in the topology (FL-1, labelled): the boundary steps (8 per side, then the chord test; FUN_180062ec0's curvature step NOT
  DECODED), a run's partly shared end edges (FUN_1800550f0's split NOT DECODED), the pairing of the two sides' runs by 3D proximity,
  the edge map's last step (the perpendicular foot instead of FUN_1800621d0's secant search), one band per zone carried through every
  connection of its surface (the oracle's merged rows share one (A, B) on all six surfaces, L 3; FUN_18005bda0's per-connection
  numbering not settled). A shared edge that turns back in the row parameter (FUN_180055800's split) is refused.
### 4.2 Zones and the choice
- Orientation (FUN_180062d00): the first unset surface in selection order is the seed: dir = F & 1, +0x82 = (G & 1) ? -1 : 1,
  +0x84 = (G & 2) ? -1 : 1, propagated through the connections by FUN_18005cb60 (sign rules fl C 3).
- Zones (FUN_180054120 phase 1): each u knot span k of the surface (pass 0's span list) with step = span / pass-2 count[k] (count <= 0:
  the span), clipped to the surface's uv extent. Every connection overlap makes a banded copy; PropagateSurfBreaks FUN_18005bda0 carries
  every banded zone to every connected surface with the same number of divisions rescaled (l.62688).
- Choice (FUN_1800588b0 / FUN_180058bc0): at each u the covering zone with the smallest step (smaller by more than 0.001; ties: banded
  over own, then the lower band); rows of a zone lo, lo + step, .., hi (FUN_180059360; +0x84 == -1: from hi down, renumbered); then
  FUN_1800597c0 removes neighbours closer than min(0.001, 0.9 x the smallest step).
- The other parameter's list (+0x1b8, FUN_180059c10): the surface's own pass-2 list (for dir 1 the v list), not shared.
- Oracle: 982 / 983 / 1131 (8 u divisions) and 984 / 985 / 1134 (10) -> every surface gets u = 0, 0.1, .., 1 (the finest zones), which is
  what the NCI shows (rows at x = -k width / 10 on every surface).

## 5. The lines: FUN_18003cd50 through FUN_1800442a0 (fl E 1)
Per surface in processing order (insertion sort FUN_1800674d0 / FUN_180067260 voting with the connections' sides): lines at the row values
(increasing when +0x84 == 1, else decreasing), each walking the own v list (increasing when +0x82 == 1; no zigzag here). A kind 10
surface: the first / last line constant moved 1e-6 inside; the line (c, v0)-(c, vN) is intersected with the trim loops (hit_polygon),
hits clamped to the uv box and sorted; an odd count -> in_polygon at the first midpoint decides; each inside piece = entry hit, the v
values strictly between (+-1e-6), exit hit; fewer than 2 hits -> nothing. Each sample: P, N = calc_surf_unit_norm, s = -1 if (ent +0x6e
bit 2) XOR reverse, C = P + s (r + stock) N (+ s (R - r) unit(N - (N.A)A) for a flat), comp to tip: tip = C - r A (fl B 5).
flowit.tmp: pairs {point x y z i16 flag, param_connect}; flags 0 sample, -1 trim break, -2 line end, -13 surface end.

## 6. The join (FUN_18005b280 -> FUN_180045570 -> FUN_180064f90 loop, FUN_18003bf50, FUN_180045620; fl E 2)
Lines are matched by their band row (param_connect A, B); the pieces of one band row are chained last(i) -> first(j) where the 3D gap is
under E (the edge tolerance); junction duplicates collapse; unjoined gaps become -1 breaks, the last point -2; then -100. FUN_180046950 is
a no-op for op 14 (DAT_1804e38d3 = 0).

## 7. Stage 2 and links (fl F 7, fl G)
FUN_180076030: chains (-2 delimited) in file order; zigzag (method 0, not the first chain): reverse iff (|d2 - d1| <= 2 a60 and the
previous chain not reversed) or (|d2 - d1| > 2 a60 and d2 < d1); one way never. a60 = 0.9 tol, a70 = 0.01 a60, a78 = min(tol, 1e-4 a60).
Max short gap = pct (0x1298) x 2 sqrt((D - h) h) with h = scallop when 0x1288 and scallop stepover and h < R (FUN_18007abe0
l.81150-81193; the % used as the factor: 3.0 x 0.04454 = 0.134 - the oracle's row links at 0.04 are short, its 0.49 jumps long), else 0x1290.
Chain start (FUN_180140d80): XY > max short gap -> retract FUN_180142de0 + approach FUN_180142330 (= blend_gap_planes' functions: up the
feed plane, to the retract plane, over, down to the feed plane, feed); else the type 1 link: A -> (A.xy, max z) -> (B.xy, max z) -> B
(FUN_180136160(1, ..), fl G 2). Inside a chain (a -1 break): t = max(a78, min(max short gap, 10 a60)); XY > t -> FUN_180140d80, else a
straight feed when the 3D gap > a70. First move FUN_1801408c0 (clearance, feed plane, plunge feed); last FUN_180140820 (feed plane, clearance).
FUN_180136670 filters nothing (each record at most 2 gr_lin_mill moves).

## 8. Gouge check (0x1328; fl G 1, fl F 5)
FUN_18003c9d0 -> FUN_18007a1b0 -> FUN_180078180: the drive surfaces' machine-model triangles offset by (r + stock - 2.01 chord) on the
tool side (check surfaces: r + check stock, both sides when the normals straddle horizontal), sliced by each segment's vertical plane;
the result = the upper envelope of the segment's own line and the slices (FUN_180074370), breakpoints = the NCI points. The drive's own
slice sits 2.01 chord below the line, so it lifts only where a neighbour would gouge.

## 9. Ours, refusals, NOT DECODED
Ours (labelled in cam3d_sflow.c; PENDING FL-1..FL-3 in user_decisions.md):
- FL-1 topology: decoded and ported (4.1); what remains ours is listed in 4.1 (helper steps, not rules).
- FL-2 the join / file order: one chain per row in line order, the pieces of the surfaces in processing order, joined where the gap < E
  (write_surfs_prior_to_band ported as the partner flush; Mastercam's oracle file cuts the first row of 984 / 985 / 1134 twice and the
  1131 boundary rows last: the extra u ~= 1 line with A == -1 reproduces all 6 runs in a simulation, but its origin is NOT DECODED,
  appendix L; the 982 -> 983 junction (gap 0.0022 > E = 0.001) stays a separate piece after the chain).
- FL-3 gouge: the line points lifted onto the drive model's height field (cam3d_srough.c sr_hf_tip of the ball at r + stock - 2.01 tol)
  instead of the triangle-slice envelope (no breakpoints between line points). Appendix J decodes the slice and the envelope
  (FUN_18007d780, FUN_1800723a0, FUN_180074370, every branch) but not the boundary edge / corner pieces (FUN_18006b400 / FUN_18006d7f0 /
  FUN_18006d320, FUN_180071770) nor the merge of several tmpedg2 blocks; a surface never lifts its own line (2.01 chord low), only a
  neighbour at a concave joint steeper than ~10.3 deg (r 0.125, chord 0.001) or stacked faces - none on the oracle (gouge on / off give
  identical moves), so the port stays the height field. The trim hit search is a plain segment / loop-edge
  intersection (hit_polygon / in_polygon bodies not read).
Refused with a message: Single row only on; tool types other than flat / ball / bull (record 0x34c not 0 / 10 / 11 / 19); cut control /
stepover by distance (mode 1); F bit 1 (Offset) together with the gouge check (FUN_18007b660's DAT_1804e6614 NOT DECODED, N 4); methods
other than 0 / 1; Rib cut 0x1362 (0x1360 / 0x1368 alone are inert); depth limits; short-gap types other than Broken; a link extension
0x1358; check surfaces; drives that are not part surfaces; drive surfaces with disjoint u ranges.
srf-flowline3 (appendices M, N): bull / flat tools are ported - make_raw_flowlines' FUN_18059c680 mode 2 with every branch (the angle
terms of the corner chords e1 / e2 against the tool axis, the class 1 blend) and the FUN_1805851e0 pass when R - r > 2 step
(mcpartline_mesh.c sc_step / pass_5851e0), the tool class by correct_mill_type's rule (D - tol <= 2 r ball, r > tol bull, else flat),
FUN_18003cd50's tip C = P + s (r + stock) N + s (R - r) unit(N - (N.A) A), Tip comp Tip C - r A / Center nothing (0x1239), and
FUN_18003f070's 2e-6 tilt toward the neighbours' horizontal normals where N is parallel to A (cam3d_sflow.c sf_tip / sf_tilt). The max
short gap with h >= D / 2 is pct x D / 2 (was pct x h). Offset (F bit 1) without the gouge check: the tool centre on the other side
(sg flipped) and the step lists from the rev = 1 make_raw_flowlines runs (N 4 points 1 / 2). Ours (FL-3): the gouge height field for a
bull is a torus of flat R - r and tube r + stock - 2.01 tol (sr_hf_tip(Fo = R - r, Rb = r)), Center adds r back.
(Superseded: a non-ball tool, tip comp Center and F bit 1 without gouge are no longer refused.)
(Superseded: F bit 0 = 0 is no longer refused - the row parameter follows each surface's dir.)
NOT DECODED: FUN_1800550f0, FUN_180062ec0's step clamps, FUN_1800621d0, the band_zone lo / hi lines lost in FUN_180053ac0 (l.55953-55960), the
contact helpers FUN_180070d60 / FUN_180071770 / FUN_180070bc0, gr_lin_mill, FUN_180293d80 (short gap check), op +0x570 / +0x5c0 and
FUN_18012fee0's op +0x12c8 / +0x12d0 (off in the oracle).

## 10. Oracle (tools/tests/sfflow_oracle.sh; PROJECTBLEND op 12)
tools/oracle3d.py (samples every 0.1, both ways):
`ref->ours p50 0.000 p95 0.026 max 0.125 | ours->ref p50 0.000 p95 0.053 max 0.125 | cut length ref 50 ours 47`;
cutting moves only: `ref->ours p50 0.000 p95 0.026 max 0.053 | ours->ref p50 0.000 p95 0.053 max 0.053 | cut length ref 48 ours 47`
(the 0.125 = the rapids; the 0.053 = the 0.1 sampling: nearest sample to nearest sample).
Exact (tools/tests/sfflow_pointdev.py, every feed end point to the other side's feed segments):
`ref->ours p95 0.0000 max 0.0005 | ours->ref p95 0.0000 max 0.0001 | feed moves ref 450 ours 438`.
The 0.0005 = Mastercam's two-step chain-start links at the 982 / 983 and 1134 boundaries where ours is a straight in-row feed (rule 3
of 7; FL-2: in Mastercam's file those boundaries are chain starts). Cut length 48 vs 47 = Mastercam's duplicated rows (FL-2). The X9
copy (PROJECTBLEND.mcx-9 op 12) gives the same numbers. The gouge check changes no point here (0x1328 = 0 gives identical moves).
Accepted: the same oracle3d tolerance the other classic ops pass at (Finish Contour cut p95 0.057 / 0.022, max 0.080 / 0.060).
srf-flowline2 (decoded topology, 4.1): cut `ref->ours p95 0.027 max 0.053 | ours->ref p95 0.053 max 0.053 | cut length ref 48 ours 47`,
pointdev `ref->ours max 0.0004 | ours->ref max 0.0001 | feed moves ref 450 ours 438`; the rows now come in Mastercam's order (each row:
983 .. 1134 chained, the 1131 / 982 pieces after it), the extra duplicated u ~= 1 lines and 982's place at the row start are FL-2.
### 10.2 Internal consistency (tools/tests/sfflow_consistency.sh; no other corpus op 14 has NCI, nothing invented)
The X9 (.mcx-9) and 2018 copies regenerate to identical moves; the Start / Step direction variants G = 0 / 1 / 3 (--rec 1340) cut the
same 438 feed points as G = 2 (max distance 0.0000 both ways; only the order / directions change); F = 0 (Cut direction along the other
parameter) generates (325 feed points; nothing to compare it with).

## 11. Menu state
**Enabled 2026-12-03** (branch dec-1203; user decision FL-4 "Accept overlay": the overlay lines / arrows / Plot edges, the arrow length
and the one-line case as ported): cam_type_from_gallery (viewer/cam2d.c) maps the 3D Mill / Router gallery item "Flowline" to
CAM_SFFLOW (ribbon ID 53892 -> msurf_flowline_toolbar -> msurf_assoc(0xe), 1.1; the Lathe / Mill-Turn milling galleries' classic
items stay greyed as for the other classic ops); core_ui/cui_ops.c Surface finish > Flowline = CM_OP "Surface Finish Flowline"
(Surface rough > Flowline = op 8, not ported, stays greyed). Conditions checked: the regeneration oracle (tools/tests/sfflow_oracle.sh)
as master (pointdev ref->ours max 0.0004, ours->ref 0.0001; cut length 48 / 47 = FL-2); the new-op flow end to end in the app,
scene gen_sfflow_gal (op_scenes.txt): gallery item -> drive surface -> the defaults op 14's dialog (Tool, Surface parameters 999,
Finish flowline parameters 1041; the same dialog as gen_sfflow_one) -> Flowline data (dialog 141) -> 56 points; saved as .mcamui and
.mcx-9, reopened, regenerated: the same moves. Without a tool in the part the op gets "Tool assigned to operation does not exist!"
as every new op here.
Before 2026-12-03:
Wired (srf-flowline2, appendix K): ms_opcode CAM_SFFLOW -> 0xe (cui_chain.c); the defaults record = the first op 14 of the defaults
library (cui_ops.c default_op; Mill_Inch op 38 / Mill_MM op 32; init_operation_surface NOT DECODED, the repo rule); the pages Tool,
Surface parameters 999 and Finish flowline parameters 1041 (tab string 117, caption mccoreres 4339; formats/opdlg_fields.tsv s1041,
custom 833 = 0 / 1 / 5, 691 x 100, 760 / 767 |stored|); live fields SFFL. No containment / start point steps (0xe is in neither list).
srf-flowline3: the Flowline data step is ported (viewer-qt/src/flowdlg.cpp FlowDataDlg, cui_chain.c ms_flow_data, script step
`flowdata:F,G[,E]` / `flowdata:cancel`): the 141 template, the four toggles, the edge tolerance (0x1348 written when changed by > 1e-6;
the analysis and the dialog again with >= 2 drives), and the display - the boundary-pass file f's lines (colour 8) and per surface the
long / short arrows of G (colour 0x56) from cam_sflow_preview (cam3d_sflow.c; appendix N 1-2). Ours there: lines / arrows are overlay,
not stored splines / GrTemp arrows; arrow length 0.1 / 0.05 of the view height (Mastercam: get_x_scr_scl x len x view +0x760, the
view field NOT DECODED); a block with fewer than 2 lines draws no arrows (Mastercam reads stale buffers). Plot edges (N 3.1) draws
the boundary edges in colour 12 (inside a connection) / 9 and colour-9 crosses at the connection ends (cam_sflow_plot_edges): ours as
overlay instead of stored line / point entities, on our sft_loops edges (FL-1), and without the re-analysis for a changed edge
tolerance (the stored 0x1348 until OK). Help stays greyed. MCAMUI_FLOW_DUMP=1 prints the scripted display and the Plot edges counts.
Before srf-flowline3: Gallery "Flowline" (cam_type_from_gallery, cui_ops.c) stays greyed: the Flowline data step (msurf_assoc l.16164 -> set_flow_surf ->
FUN_180045b20, dialog 141 CEditFlow: Cut direction F bit 0, Offset F bit 1, Start G bit 0, Step direction G bit 1, Edge tolerance
0x1348) is decoded (K 2) but not ported - its arrows come from the four boundary-pass files whose content in the new engine is NOT
DECODED, Plot edges NOT DECODED - and FL-2 / FL-3 are PENDING. The MM defaults tool is a bull nose (D 10, r 4): refused by the engine.
Regeneration of stored ops works through cam_fileop / cam_cli (opcode 14 -> CAM_SFFLOW).

---

# Appendix A (decode notes notes_topo.md, 2026-12-03; headings demoted)

## msurf_flow (op 14, multi-surface Flowline) - topology / ordering decode (2026-12-03)

All line numbers are decomp/mcmsurf_all.c. "lost" = the Ghidra decompile drops arguments at that call (Win64 stack / xmm
arguments); what they are is then inferred and labelled. Nothing below was run; READ-ONLY decode.

### 0. FIRST: the only oracle does NOT run this code (finding, verified)

`msurf_flow` @18004d4d0 begins (l.50955-50960):
```
FUN_18004fca0();                       // sets DAT_1804bf6c6
if (DAT_1804bf6c6 != 0) { *param_10 = 0; *param_7 = (FUN_1800666b0(...) == 0); return; }
```
FUN_18004fca0 @18004fca0 (l.52338-52360): op 0xe -> `DAT_1804bf6c6 = (op[0x12e8] == 0)` (op 8: op[0x13b8]; op 0x2d: op[0x12f8];
other ops: 1).

- op+0x12e8 (byte) is written by the Flowline page OK handler from the checkbox whose HWND is at page+0x518 (l.146686-146687), i.e. the
  CWnd at +0x4d8 = control **1147**. Dialog 1041 in mcmsurfres.dll (parsed the RT_DIALOG template with a throw-away script,
  scratchpad/fl/dlg.py): control 1147 = **"Single row only"** (BUTTON). So the table in surf_classic3.md 2.1 (record 0x1350 = op+0x12e8
  = single row only) is right, and:
  **"Single row only" OFF -> DAT_1804bf6c6 = 1 -> msurf_flow returns at once through FUN_1800666b0 (the "new" multi-surface engine).**
  **"Single row only" ON -> the classic FlowUtl.cpp topology body decoded below.**
- PROJECTBLEND.mcam (2017) op 12 and the X9 copy: record bytes 0x1340.. = `02 00 01 00 | 00.. (0x1348 = 0.0) | 00.. (0x1350 = 0)`
  (read with tools/mcam_ops.load, raw record). Record 0x1350 = 0 -> op+0x12e8 = 0 -> **the oracle takes FUN_1800666b0**, not the body of
  msurf_flow. (Mapping record = op + 0x68 checked on 0x1300 = 0 Zigzag, 0x1328 = 1 gouge, 0x1340 = 2, 0x1342 = 1, all as documented.)
  (2018 copy: record is 8 bytes longer and shifted; 0 moves anyway.)

#### 0.1 What the oracle runs instead: FUN_1800666b0 @1800666b0 (l.69802) -> FUN_180066740 @180066740 (l.69818-69905)
Only the skeleton was read (body of the callees is NOT DECODED, ~15k lines l.54199-69800):
```
FUN_1800666b0(p1..p6): do { FUN_180066740(p1..p6, &again); } while (again);              // l.69802-69815
FUN_180066740(short *p1, short *p2, char interactive(p3), p4, p5, p6, p7):
  FUN_1800522b0(ctx /*local_258, 200 bytes*/, p4, p5, p6);                                 // l.69854 init (p4/p5 list end/start, p6 list - inferred)
  ctx.interactive(+0xc8 local_190) = p3;
  tol = FUN_180047e00(cur_op, *tol_exref);                                                 // same edge tolerance as below (1.1)
  ok = FUN_180056e50(ctx, tol) && FUN_180058390(ctx, p1, p2);                              // l.69858-69859
  if (!ok || !interactive) {                                                               // non-interactive path (oracle: msurf_flow passes p3 = 0)
     unlink_flow_files(); unlink "flowit.tmp"; DAT_1804e3960 = 1;
     if (ok) ok = FUN_180054120(ctx, p1, p2) && FUN_18005b280(ctx);                        // l.69867-69870
     DAT_1804e3960 = 0;
     if (ok) FUN_180044a10((DAT_1804e6378 >> 1) & 1, "<temp>/flowit.tmp", p4, p5);        // l.69872-69883  NOTE: bit1 shifted to 0/1 here
     unlink flowit.tmp;
  } else { ... interactive flowline-data dialog path (FUN_180045b20 at l.~69940 ...) }
  FUN_180052a30(ctx);                                                                      // free
```
Callee sizes (by function header spacing): FUN_1800522b0 l.54199, FUN_180054120 l.56012, FUN_180056e50 l.58279, FUN_180058390 l.59352,
FUN_18005b280 l.61695. No "FlowUtl.cpp" strings in that range; it writes "flowit.tmp" (6 hits). A port that must match the oracle has to
decode THIS engine; everything in sections 1-6 is the "Single row only" engine.

The single-surface path FUN_180044c70 does not test DAT_1804bf6c6 (l.45396-45430), but FUN_180045570 (used in the tail below) does
(l.45557: 0 -> FUN_18003fe30, 1 -> FUN_180064f90 / FUN_18003bf50).

### 1. msurf_flow control flow (l.50801-51727), "Single row only" on

Signature (mangled name l.50945): `msurf_flow(double p1, double p2, char interactive(p3), long end(p4), long start(p5),
DB_LIST_ENT **list(p6), char *err(p7), char p8, char p9, short *status(p10))`. Caller FUN_180044c70 l.45385:
`msurf_flow(param_1, param_2, 0, local_2ca4, local_2ca0, list, &err, 1, 1, param_3)` -> non-interactive (local_56a8 = 0).
local_5684 = p4 - p5 = number of drive surfaces (l.50971). Outer `do { ... } while (local_56c3)` = retry after the interactive repair
dialog FUN_18004ed30 (l.51043) only.

#### 1.1 Tolerances (l.50977-50981), FUN_180047e00 @180047e00 (l.47152-47186)
```
FUN_180047e00(op, t = *tol_exref):  e = op 8: op+0x13b0 | op 0xe: op+0x12e0 | op 0x2d/0x70: op+0x12f0 | op 0x6e: op+0x1510 | else return t*1000
                                    return (t < e) ? e : op+0x11d8 /* total tolerance */
DAT_1804e6308 = FUN_180047e00(cur_op, *tol_exref)        // "edge tolerance" E
DAT_1804e6310 = min(*tol_exref, E * 1e-4)                 // e
```
op+0x12e0 = record 0x1348 ("Edge tolerance:" of the Flowline data dialog, resource string 280 next to "Flowline data" 278 - the string
link is inferred from the resource string order, not from code). Oracle: record 0x1348 = 0.0 -> E = op+0x11d8 = 0.001.

#### 1.2 Phase A: boundary segments of every surface (l.50987-51023)
```
DAT_1804e62fc = 0                                         // running segment index
open surfhead.tmp (FUN_18004ee80 l.51813, FlowUtl.cpp 0x22e) -> local_5650; fail -> *status = -12
open surfedge.tmp (FUN_18004edd0 l.51785, FlowUtl.cpp 0x222) -> local_5658; fail -> *status = -12
for k = p5 .. p4-1: if list[k] && get_ent_from_eptr(list[k], ent) == 0:
    FUN_18004cb50()                                       // l.50399: seg count 62f8 = 0, bbox accumulators 62a8..62f0 = +-1e38
    FUN_180048b70(surfedge, ent, E, 0 /*decompile*/, err) // write the surface's boundary as 0xb8 segment records
    if *err: *status = -1; break
    FUN_180050d80(list[k], surfhead)                      // write the surface's 0x78 header
close both (FUN_180049f90 l.48523 / FUN_180049f60 l.48510)
```
Segment record (0xb8, written by FUN_180050900 @180050900 l.52851-53034, one per consecutive point pair of a boundary piece):

| off | type | content |
|---|---|---|
| +0x00 | p3 | P0 (3D) |
| +0x18 | p3 | P1 (3D) |
| +0x30 | p2 | uv0 (surface parameters of P0) |
| +0x40 | p2 | uv1 |
| +0x50..+0x78 | 6 d | 3D bbox of the segment expanded by E: xmin,xmax,ymin,ymax,zmin,zmax |
| +0x80 | short | 0xffff |
| +0x84 | int | -1 |
| +0x88 | short | 0 |
| +0x90 | d | length \|P1-P0\| |
| +0x98 | p3 | unit (P1-P0) only if length > e, else **left stale from the previous record** (l.53003) |
| +0xb0 | int | -1 |
| +0xb4 | short | iso direction, written later by FUN_18004f960 (1.3) |
Also accumulates the surface's 3D bbox (+-E) into 62a8..62d0 and uv bbox (min/max of u, of v) into 62d8..62f0; count 62f8 += n-1.

Header record (0x78, FUN_180050d80 @180050d80 l.53037-53083):
+0x00 eptr; +0x08..+0x30 3D bbox xmin,xmax,ymin,ymax,zmin,zmax (already +-E); +0x38 umin, +0x40 umax, +0x48 vmin, +0x50 vmax;
+0x58 int segment count; +0x60 int first segment index (62fc before); +0x64 int last index (62fc after - 1); +0x68 qword -1; +0x70 int 0x10001.

FUN_180048b70 @180048b70 (l.47714-48112): param (file, ent, E(param_3), angle_deg(param_4; the call passes literal 0 - possibly a lost
xmm argument), err).
- Trimmed surface (ent+0x68 == 10): for each trim loop (count ent+0x128, loop table at ent+0x110 + 2*ent+0x10c*8; outer loop =
  find_outer_bndno): FUN_18004ef30 (l.51841) reverses the loop's uv points so that **the outer loop is CCW and holes CW** (is_bdy_ccw).
  Walk the loop points (closing back to the first), eval_surf(base, uv), check_edge(base, uv, P) (edge-bit code). Pieces are flushed
  (FUN_180050900) when: the 3D direction turns by more than angle (acos of consecutive unit chords > param_4 rad), the piece's
  edge-code changes (uVar10 != 0), or the spline-node buffer is full. Points closer than *tol_exref to the previous one are skipped;
  collinear points (check_colinear) replace the last point; if the chord midpoint misses the surface midpoint by more than 0.8 E
  (l.47993-47999) the step is bisected in uv (linear interpolation) until it fits. When the code says the point lies on an
  untrimmed edge (0 < code), FUN_180048050 samples that iso edge between the two uv values (l.47920-47960).
- Untrimmed surface: 4 iso edges, bit codes 1,2,4,8 (l.48092-48110), each FUN_180048050(file, ent, mode 2, ...) with the fixed
  parameter = surf+0x10 for codes 1 and 4, surf+0x20 for codes 2 and 8 as the decompile shows (`local_2a10._16_8_` / `_32_8_`);
  the reversal flag, direction and range are lost arguments: NOT DECODED.
- FUN_180048050 @180048050 (l.47277-47574) = sample one iso edge: fixed parameter param_8 in direction param_7, the other parameter
  walked from param_9[0] to param_9[1] (reversed when param_6); step from curvature: k = curv(S', S''), |S'|:
  `k < 0.001 -> step = range/10; k <= 2/t -> step = 2 sqrt((2/k - t) t) / |S'|; else 1/(k |S'|)` (t = param_5 = tolerance), negated
  when reversed; mode 2: if calc_chord_ht > 1.05 t the step is halved and retried; points within *tol_exref of the last are merged;
  |S'| < tol -> stop. Output via FUN_180050900.

#### 1.3 FUN_18004f960 @18004f960 (l.52242-52335): iso direction of every segment
For each surface header: if (umax-umin) < tol or (vmax-vmin) < tol -> warning 0x63c2 + FUN_180050150 (sets DAT_1804e3962 = error).
For every segment of the surface: `seg+0xb4 = (|du| / (umax-umin) <= |dv| / (vmax-vmin))` with du, dv = uv1 - uv0.
So **0xb4 = 1: the segment runs mainly along v (u ~ const); 0: mainly along u.**

#### 1.4 Record array: calloc(n, 0x178) + FUN_18004ca80 (l.50346-50396) initial values
+0x08 prev = -1, +0x0c next = -1, +0x10 visited = 0, +0x12 dir = -1 (short), +0x14/+0x18/+0x1c/+0x20 = -1, +0x24 = 0, +0x25 = 1,
+0x26 = 1, +0x28..+0xdf = 0. (+0x25 / +0x26 are never read in the functions decoded here: use NOT DECODED.)

#### 1.5 Chaining: FUN_180049730 @180049730 (l.48115-48245)
Call l.51037: `FUN_180049730(local_56a7 (=interactive), n, recs, &local_5640 /*head out*/, err /*lost, param_5*/)`. Reads all headers
(surfhead.tmp) into memory, opens surfedge.tmp. (param_5's stack slot is then reused as the "current surface" int `cur`.)
```
rec[0].visited = 1;  FUN_18004b950(0, hdr, segf, &cur, recs, n, forward=1, first=1, &found, err)
if !found: warning 0x63c5 (non-interactive) / 0x63c6 (interactive), error.            // surface 0 has no neighbour at all
while found: rec[cur].visited = 1; FUN_18004b950(cur, ..., forward=1, first=0, &found, err)   // walk "forward" from surface 0
cur = 0; rec[0].visited = 1; FUN_18004b950(0, ..., forward=0, first=0, &found, err)
while found: rec[cur].visited = 1; FUN_18004b950(cur, ..., forward=0, first=0, &found, err)   // walk "backward" from surface 0
FUN_180049be0(hdr, cur, recs, n, &ok); if ok: *head = cur
```
FUN_180049be0 (l.48313-48352): head must be visited, prev == -1, next != -1; walks next links copying the eptr of header i into rec
i +0x00; every record must be visited and the count must equal n, else warning 0x63c5 (0x63c2 for a bad head) + error.
**So: the first surface of the chain is the far end of the backward walk from selection index 0; the chain is linear (no branching,
no loops); every surface must be in it.** Error -> DAT_1804e3962 -> msurf_flow l.51040-51048 stops (interactive: repair dialog).

FUN_18004b950 @18004b950 (l.49582-49705): neighbour of surface i (param_1):
- Its boundary is split into "sides": FUN_18004be30 (l.49784) finds the first segment where a new side starts, FUN_18004bd20
  (l.49738) the last segment of a side; side membership = FUN_18004ce40 (l.50494): same seg+0xb4 iso direction and monotone u and v
  signs (sign of du / dv of the uv segment, components with |d| <= tol ignored; the state is 3 shorts (su, sv, iso) passed by
  pointer - lost in the calls).
- For every side of i: FUN_18004f310 (below) -> best neighbour of that side with a shared length score; keep the side with the largest
  score (> 0).
- none -> found = 0. Else `cur = neighbour`; i's dir: if first, rec[i].dir must still be -1, else must already be set (otherwise warning
  0x63c2); dir_own = seg(own first matched)+0xb4, dir_nbr = seg(nbr first matched)+0xb4 (FUN_180049a90 l.48248 reads +0xb4).
  rec[i].dir = dir_own if unset, else must equal dir_own (warning 0x63c5 if not). **So both shared edges of a surface must have the
  same iso direction: the chain crosses each surface between two opposite edges, and rec.dir = 1 means the shared edges are u = const
  lines.**
- forward (param_7 = 1): requires rec[i].next == -1 and rec[nbr].prev == -1; sets rec[i].next = nbr, rec[nbr].prev = i,
  rec[nbr].dir = dir_nbr, rec[i]+0x1c = own first matched seg, +0x20 = own last matched seg, rec[i]+0x24 = order flag,
  rec[nbr]+0x14 = nbr first matched seg, +0x18 = nbr last matched seg.
- backward (param_7 = 0): requires rec[i].prev == -1 and rec[nbr].next == -1; rec[i].prev = nbr, rec[nbr].next = i,
  rec[nbr].dir = dir_nbr, rec[i]+0x14 / +0x18 = own first / last seg, rec[nbr]+0x1c / +0x20 = nbr first / last seg,
  rec[nbr]+0x24 = order flag (computed from i's point of view).
- link already taken -> warning 0x63c2, error.

FUN_18004f310 @18004f310 (l.51984-52183): best neighbour of one side [*p6 .. *p7] of surface i:
- candidates j != i, rec[j].visited == 0, header 3D bboxes overlapping (closed comparisons, l.52048-52060);
- for each segment of j (starting at j's first side start, wrapping in [first, last]) whose bbox overlaps i's header bbox, scan i's side
  segments from *p6 to *p7: FUN_18004a5e0(t, seg_j, seg_i) (l.48789) with t = E, or half a segment length when that segment is shorter
  than 2 sqrt(3) E (l.52088-52094). FUN_18004a5e0 = bbox overlap of the two segments, then FUN_18004cbe0 (l.50440) projects each
  endpoint onto the other segment (returns 0 / 1 when within t of an endpoint, else t in (0,1) when the perpendicular distance < t
  and the segment length > e, else -1, counting hits); match when >= 2 hits and the projections overlap.
- consecutive matching segments that also stay on one side of i (FUN_18004ce40) accumulate the length of the j segments; the longest
  run wins: j index -> *param_10, own run first/last seg (local_208 / local_210), nbr run first/last seg (local_200 / local_204),
  score = run length (*param_11).
- output: own range = (min, max) of the run's own seg indices into *p6 / *p7; order flag *param_12 = 1 if own index at run start <
  own index at run end, 0 if greater; equal -> FUN_180050710(i) vs FUN_180050710(j) results differ (FUN_180050710 l.52778 not read).
  Then FUN_18004b490(...) (l.49388, not read).

#### 1.6 FUN_18004fcf0 @18004fcf0 (l.52363-52525): corner parameters, edge ratio, and local_56c0
Called l.51054 `FUN_18004fcf0(recs, head, &local_56c0)` with local_56c0 = 0. For every record r with a next q (the last record of the
chain is not visited: its +0x100..+0x168 stay 0):
```
f = r+0x24
FUN_18004bf50(r+0x1c, f ? q+0x14 : q+0x18, end=1, f, &P_r1(3D), &P_q1(3D), A1 = uv on r, B1 = uv on q)      // l.52424
FUN_18004bf50(r+0x20, f ? q+0x18 : q+0x14, end=0, f, &P_r0, &P_q0, A0 = uv on r, B0 = uv on q)               // l.52432
```
(local_100[0..1] = A1, [2..3] = A0, [4..5] = B1, [6..7] = B0.) FUN_18004bf50 (l.49839-50082) reads the two segment records,
projects their endpoints onto each other (FUN_18004cbe0 with the same t rule as 1.5; fewer than 2 hits -> warning 0x63c2) and returns
the endpoint of the **overlap of the two segments** on the requested end, as 3D points and uv on both surfaces (FUN_180049b30 l.48271 =
linear interpolation of P0..P1 at t, FUN_180049ba0 l.48295 = of uv0..uv1 at t). Which endpoint is chosen per case: the branch table
l.49918-50073 (not restated; port it literally).

local_56c0 (l.52435-52453), only while it is still 0:
```
cq = (q.dir != 0) ? 0 /*u*/ : 1 /*v*/ ;  cr = (r.dir != 0) ? 0 : 1
if |B1[cq] - B0[cq]| <= 1e-6 && |A1[cr] - A0[cr]| <= 1e-6 : leave 0      // both edge copies are const in the dir parameter
else *local_56c0 = 1
```
i.e. **local_56c0 = 1 iff some shared edge is not iso in the parameter its surface's dir says is constant** (dir 1 -> u const,
dir 0 -> v const).

Then: if |S_r(A1) - S_q(B1)| > tol -> FUN_18004ad90(recs, r, A1, P, B1, P, segs) (l.49095, ~265 lines, NOT DECODED; refines the
matching parameters); same for the 0 end (l.52455-52470). FUN_18004b3f0 (l.49361) = eval_surf(rec's surface, uv).

Writes on r:
| off | value |
|---|---|
| +0x110 | A1 (u,v) on r |
| +0x120 | B1 (u,v) on q |
| +0x130 | A0 on r |
| +0x140 | B0 on q |
| c_r | = 1 (v) if r.dir == 1 else 0 (u): the parameter that VARIES along the shared edge |
| m | = 1 if A0[c_r] <= A1[c_r] else 0 (index of the end with the smaller own parameter; end 1 = A1/B1, end 0... note: m indexes the local_100 pairs, m = 0 -> (A1,B1), m = 1 -> (A0,B0)) |
| +0x100 | A_m[c_r] (smaller own parameter) |
| +0x108 | A_(1-m)[c_r] |
| +0x160 | B_m[c_q] (c_q = 1 if q.dir == 1 else 0) |
| +0x168 | (B_(1-m)[c_q] - B_m[c_q]) / (A_(1-m)[c_r] - A_m[c_r]) - **sign = whether the two surfaces' varying parameters run the same way along the shared edge** |

#### 1.7 First chain loop (l.51052-51247): per-surface flags, boundary passes and parameter data
```
c = local_56c0 (from 1.6);  flags = local_56c8 = {1, 1}  (bytes [0], [1]);  first = head
for r = head; r != -1; r = r.next:
   ent = list[r + local_5698 (p5)]; missing -> warning 0x63c2 (LAB_18004df43), error
   d = r.dir; p = r.prev
   ---- reversal flags (same rule as 2.2, with b := c) ----
   FUN_180045440()                                  // l.45490: flat tool (type 0xe, op not 0x2d/0x70/0x6e) -> D - 2 r_corner else 0; result lost
   FUN_1800448f0(r + p5, list, d, &flags  [lost: with-grids flag, &G (local_5528, 0xb8 bytes), &ok (local_56c4)])
        // l.45159: comp_to_tip, DAT_1804e38d3, msurf_disp_inters cleared around FUN_18003c360 (l.40933)
   !ok -> error;  copy G into the record (table 3);  find_base_surface(ent) -> r+0xe0..+0xf8 = base surf +8,+0x10,+0x18,+0x20
   Esc -> error
```
FUN_18003c360 @18003c360 (l.40933-41117) with the stack args (in_stack_50 = with-grids flag, in_stack_58 = G (memset 0xb8),
in_stack_60 = ok): 4 passes, each a FUN_18003cd50 run into its own temp file (l.41025-41082):
| pass k | file | direction arg sVar5 | grid |
|---|---|---|---|
| 0 | flowuup.tmp | 1 - d | FUN_180040870 first (l.41033), then FUN_180040a90(0, ent, 1-d, ...) |
| 1 | flowudw.tmp | 1 - d | FUN_180040a90(0, ent, 1-d, ...) |
| 2 | flowvup.tmp | d | FUN_180040870, FUN_180040a90(0, ent, d, ...) |
| 3 | flowvdw.tmp | d | FUN_180040a90(0, ent, d, ...) |
(the "flags" bytes are copied into local_2c54 / local_2c53 before each pass and passed to FUN_18003cd50 l.41078.)
FUN_180040a90's output zone_break_data (its param_8) is a lost argument; the 4 outputs land in an array zb[4] of 0x40-byte
zone_break_data at local_288 + 0x40 k - **that pass k writes zb[k] is inferred** (array order = pass order; the pointer argument is lost).

zone_break_data layout (from FUN_180040a90's writes, l.43466-43530):
+0x00 int nu, +0x04 int nv, +0x08 double* u[nu+1], +0x10 double* v[nv+1], +0x18 int nsu (u spans), +0x1c int nsv,
+0x20 double* su[nsu+1] (span knots), +0x28 double* sv[nsv+1], +0x30 short* cu[nsu] (divisions per u span), +0x38 short* cv[nsv].

### 2. Per-surface record (0x178) - complete list of what was seen

| off | type | written by | meaning |
|---|---|---|---|
| +0x00 | eptr | FUN_180049be0 l.48333/48337 | surface DB_LIST_ENT* (from header +0) |
| +0x08 | int | FUN_18004b950 | prev index in chain (-1 = first) |
| +0x0c | int | FUN_18004b950 | next index (-1 = last) |
| +0x10 | byte | FUN_180049730 | visited |
| +0x12 | short | FUN_18004b950 | dir: iso direction of both shared edges (1 = edges along v, u const; 0 = along u) |
| +0x14/+0x18 | int | FUN_18004b950 | first / last boundary segment of the edge shared with prev |
| +0x1c/+0x20 | int | FUN_18004b950 | first / last boundary segment of the edge shared with next |
| +0x24 | byte | FUN_18004b950 | order flag of the (this, next) match (1.5) |
| +0x25/+0x26 | byte | FUN_18004ca80 = 1 | not read here |
| +0x28 | short* | G (l.51209) | zb[0].cu |
| +0x30 | short* | G | zb[0].cv |
| +0x38 | short* | G | zb[2].cu |
| +0x40 | short* | G | zb[2].cv |
| +0x48 | short* | G | zb[1].cu |
| +0x50 | short* | G | zb[1].cv |
| +0x58 | short* | G | zb[3].cu |
| +0x60 | short* | G | zb[3].cv |
| +0x68 / +0x6c | int | G | zb[0].nsu / zb[0].nsv |
| +0x70 / +0x78 | double* | G | zb[0].su / zb[0].sv |
| +0x80 / +0x84 | int | G | zb[0].nu / zb[0].nv |
| +0x88 / +0x8c | int | G | zb[2].nu / nv |
| +0x90 / +0x94 | int | G | zb[1].nu / nv |
| +0x98 / +0x9c | int | G | zb[3].nu / nv |
| +0xa0 / +0xa8 | double* | G | zb[0].u / v |
| +0xb0 / +0xb8 | double* | G | zb[2].u / v |
| +0xc0 / +0xc8 | double* | G | zb[1].u / v |
| +0xd0 / +0xd8 | double* | G | zb[3].u / v |
| +0xe0..+0xf8 | 4 d | find_base_surface l.51238-51241 | base surface +8,+0x10,+0x18,+0x20 (domain; FUN_18004c9c0 l.50292 uses (+0xe0,+0xe8) with count +0x68 and (+0xf0,+0xf8) with +0x6c, so u-range, v-range - inferred names) |
| +0x100 / +0x108 | d | FUN_18004fcf0 | own varying parameter at the two ends of the next-shared edge (min end first) |
| +0x110 / +0x130 | p2 | FUN_18004fcf0 | own uv at shared-edge end 1 / end 0 (edge with next) |
| +0x120 / +0x140 | p2 | FUN_18004fcf0 | next surface's uv at end 1 / end 0 |
| +0x150 | int | FUN_180047e70 / FUN_18004f8a0 | count of the merged break list (bit 0 = 0 only) |
| +0x158 | ptr | FUN_180048780 l.47621 | merged break list, 0x18 entries {d x, d y, byte +0x10 valid, byte +0x11 hard} |
| +0x160 | d | FUN_18004fcf0 | next's varying parameter at the min end |
| +0x168 | d | FUN_18004fcf0 | d(param next)/d(param own) along the shared edge (sign = same / opposite orientation) |
| +0x170 | double* | FUN_180050160 l.52540 | per interval of +0x158: number of divisions (real) |

Flow-data bit 1 (l.51260-51288, before anything else in phase C): for every record copy +0x48..+0x60 -> +0x28..+0x40,
+0x90..+0x9c -> +0x80..+0x8c, +0xc0..+0xd8 -> +0xa0..+0xb8, i.e. **bit 1 replaces zb[0], zb[2] (the "up" passes) by zb[1], zb[3]
(the "dw" passes)** - with the pass->zb mapping inferred as above. +0x68..+0x78 (zb[0] spans) are not swapped.

### 3. Phase C: non-interactive second loop (l.51250-51708), flow flags F = DAT_1804e6378 (record 0x1342)

```
FUN_18022d070()
b  = F & 1          (uVar26; uVar1 = uVar2 = uVar3 = uVar4 = the same bit)
b2 = F & 0xff02     (uVar24 / local_5694; its low byte = 0 or 2)
if F & 2: swap as in section 2
local_56c0 = b; local_5694 = b2
if b == 0: FUN_180048780(recs, head, n, &local_56c0)             // shared break lists (3.3)
FUN_18004bcc0(recs, head, &cnt, b)                                // l.49708: cnt = 2 * sum over chain (1 + (r.dir == b ? r+0x68 : r+0x6c))
local_5638 = get_storage(cnt * 0x18)                              // scratch for FUN_18004b690; fail -> warning 0x143c, status -8
flags = {1, 1}; local_56c0.lo = 1; flip = 1 (cVar10); k = 1 (local_5680)
for r = head; r != -1; r = r.next:
   ent = list[p5 + r]; missing -> warning 0x63c2, error
   --- sizes ---
   X = (b != 1) ? sum_{s < r+0x150 - 1} r+0x170[s] : 0;  X += 5 * p4                      // l.51348-51361
   if (char)r.dir == b:  nU = (b==1) ? 1 + sum_{s<r+0x68} r+0x38[s] : (int)X
                         nV = 1 + sum_{s<r+0x6c} (b==1 ? r+0x40 : r+0x30)[s]
   else:                 nV = (b==1) ? 1 + sum_{s<r+0x6c} r+0x40[s] : (int)X
                         nU = 1 + sum_{s<r+0x68} (b==1 ? r+0x38 : r+0x28)[s]
   U = local_5678 = get_storage(nU * 8); V = local_5670 = get_storage(nV * 8)   (fail -> status -8, return)
   if r.prev != -1 && rec[r.prev]+0x168 < 0:  flip = !flip; local_56c0.lo = flip      // l.51435-51440
   --- lists ---
   if b == 1:  U[0..m] = r+0xb0 (zb[2].u), m = min(r+0x88, nU-1);  V[0..m'] = r+0xb8 (zb[2].v), m' = min(r+0x8c, nV-1)
   elif r.dir == 1:  U[0..] = r+0xa0 (zb[0].u), count min(r+0x80, nU-1)+1;  FUN_18004b690(recs, r, scratch, local_56c0.lo) -> V (lost args)
   else:             FUN_18004b690(recs, r, scratch, flip) -> U (lost args);  V[0..] = r+0xa8 (zb[0].v), count min(r+0x84, nV-1)+1
   --- reversal flags: rule 2.2 with b ---
   s = 1 - (r.dir ^ b)         (local_562c / uVar9)
   --- parameter window (b == 0 only, l.51611-51685) ---
   W_prev = W_next = [1e38, -1e38];  i = 1 - s  (component: 1 = v, else u)
   if b == 0:
      if p != -1: W_prev = [min(p+0x120[i], p+0x140[i]) - 1e-6, max(..) + 1e-6]     // the prev edge on THIS surface's params
      if r.next != -1: W_next = [min(r+0x110[i], r+0x130[i]) - 1e-6, max(..) + 1e-6]
   FUN_180045440(i, 1e38)      // decompile shows these args; the function takes none (flat radius, result lost)
   FUN_1800442a0(ent_surf (local_2aa0 = ent + 0x68), s, &flags, (byte)b2)        // + lost stack args, see 3.4
   !ok -> error
   edge_return(V bytes); edge_return(U bytes)      // the two lists are freed after each surface
   k++
tail (3.5)
```
For the oracle's value F = 1: **b = 1, no swap, no FUN_180048780, no shared lists**: each surface uses its own zb[2] u / v parameter
lists (the pass-2 "flowvup" grid built with direction d = r.dir), copied whole (nu+1 / nv+1 values; nU / nV = 1 + total divisions of
the zb[2] spans, so the copy is capped only if the two disagree); the window stays [1e38, -1e38] (no clipping);
`s = 1` when r.dir == 1, `0` when r.dir == 0. (Again: the oracle never gets here, section 0.)

#### 3.1 local_56c0 (two meanings)
- l.51054: FUN_18004fcf0 output c (1.6), used only by the first loop (rule 2.2 with b := c), and in the interactive branch as the
  default flow flags: l.51710 `DAT_1804e6378 = uVar2 (= c)` before FUN_180045b20(p4, p5, p1, p2) (the flowline-data dialog).
  So the dialog's default bit 0 is "some shared edge is not iso in the dir parameter".
- l.51290: overwritten with b; then its low byte = the running orientation flip (1, toggled at every prev with +0x168 < 0); passed to
  FUN_18004b690 when r.dir == 1 (b == 0); the dir == 0 branch passes `flip` (same value: both are set together at l.51438-51439 and
  l.51697).

#### 3.2 Reversal flags local_56c8 (bytes f[0], f[1]); identical rule in loop 1 (b := c) and loop 2 (b := F & 1)
```
d = r.dir; p = r.prev; s = 1 - (d ^ b)
if p == -1:   Vd = r+0x130 - r+0x110                          // own uv along the next-shared edge, end1 -> end0
else:
   f[d] = (rec[p]+0x168 >= 0) ? f[rec[p].dir] : !f[rec[p].dir]
   Vd = (rec[p]+0x24 == 0) ? rec[p]+0x120 - rec[p]+0x140 : rec[p]+0x140 - rec[p]+0x120   // this surface's uv along the prev-shared edge
// Vd = (du, dv)   (FUN_180021350(&v, 1) = &v.y, (&v, 0) = &v.x  - l.23620)
if b == 0:
   if s == 0:  f[1-d] = (dv >= 0) ? 0 : 1
   else:       f[1-d] = (du > 0)  ? 1 : 0
else:
   if s == 0:  f[1-d] = (du < 0)  ? 0 : 1
   else:       f[1-d] = (dv > 0)  ? 0 : 1
if p == -1:  f[1-d] = !f[1-d]
```
(l.51069-51196 and l.51482-51609; the `__report_rangecheckfailure` branches are bounds checks on 1-d.) f[d] on the first surface
stays 1 (initial 0x101). The pair is passed by pointer to FUN_18003c360 (loop 1, copied to local_2c54 / 2c53 per pass) and to
FUN_1800442a0 -> FUN_18003cd50 (loop 2). What each byte does inside FUN_18003cd50 is the generator agent's scope (index d = the
direction whose iso edges are shared, 1-d = the other).

#### 3.3 Shared break lists, only when bit 0 == 0 (not the oracle)
FUN_180048780 @180048780 (l.47577-47711), skipped when *param_4 == 1: per record allocates +0x158 (cnt entries, cnt from
FUN_18004bcc0); seeds it with the own span knots (FUN_18004c8a0 l.50226: (r.dir == b ? +0x70/+0x68 : +0x78/+0x6c), entries .x);
maps knots across the shared edges (FUN_18004d180 l.50643, NOT DECODED) in both directions (FUN_180047f60 l.47247 walks prev links);
inserts with FUN_180047e70 (l.47189: append, qsort by LAB_18004a580, FUN_18004f8a0 l.52186 merges entries closer than 1e-6 keeping the
hard bit, FUN_180049ca0 not read); adds the 2 shared-edge corners as hard entries (x = own +0x110 / +0x130 [v if r.dir == 1 else u],
y = +0x120 / +0x140 [v if next.dir == 1 else u], +0x10 = +0x11 = 1). Then FUN_18004c610 (l.50085: bubble the .y values monotone in the
direction given by sign(+0x168)), FUN_18004c720 (l.50149: FUN_180049d40 / FUN_18004aba0 iterated to a fixed point, NOT DECODED),
FUN_180050160 (l.52540: +0x170[k] = cnt_span * (x[k+1]-x[k]) / span_len, span index = (int)((mid - lo) / ((hi-lo)/n)) from
FUN_18004c9c0 (lo subtracted only when |lo| > tol), cnt_span from short list (b == 0: r.dir == 0 ? +0x28 : +0x30); then FUN_1800503f0
(l.52632, not read) forward and backward along the chain).
FUN_18004b690 @18004b690 (l.49451-49579): emits the parameter list from +0x158 / +0x170: walk entries forward (param_4 != 0) or
backward; X += +0x170[k]; when X >= 1 emit n = floor(X) values (n-1 if the entry is hard and X - n < 0.2) equally spaced from the last
emitted value towards entry.x (step (x - last)/X); a hard entry is emitted exactly and resets X; the last entry is appended if not
hard; backward -> qsort ascending (LAB_18004a5c0); *count = number of intervals. Output list pointer / capacity / count are lost
arguments in msurf_flow's calls (inferred: U or V as listed above, capacity nU / nV).

#### 3.4 FUN_1800442a0 @1800442a0 (l.45011-45046), first lines only
`FUN_1800442a0(param_1 = surf (ent+0x68), param_2 = s, param_3 = &flags, [4th = (byte)b2 not used in the visible body],
in_stack_a8 = ok flag)`: opens "<temp>/flowit.tmp" with SysFile::Open mode 0x40 (same mode as the boundary passes) and calls
`FUN_18003cd50(file, surf, &flags, s)` (the line walker, surf_classic3.md 2.2 step 6); the U / V lists (local_5678 / local_5670 with
counts local_567c / local_5688) and the windows W_prev / W_next do not appear in the visible arguments - **inferred** to reach
FUN_18003cd50 as lost stack arguments (they are computed right before the call and freed right after it).

#### 3.5 Tail (l.51310-51339), after the last surface (also reached directly when head == -1)
```
path = GetTempDirectory() + "flowit.tmp"
if b == 0: FUN_180045570(...)          // l.45548: loops FUN_18003fe30 while DAT_1804bf6c6 == 0 (always on this path)
else:      FUN_180043530(&ok)          // l.44583 (joins the line files)
if DAT_1804e637c (record 0x1340) != 0: FUN_180045e60(DAT_1804e637c, &ok)
FUN_180046950(1, 1, &ok)               // single-surface path uses (0, 0), l.45423
FUN_180044a10(b2 & 0xff /* 0 or 2 */, path, p4, p5)
unlink flowit.tmp; Esc -> *err = 1, *status = -1
```
(the single-surface path passes `F & 2` too, l.45429; the new engine FUN_180066740 passes `(F >> 1) & 1`.)
free(recs) at l.51717.

### 4. NOT DECODED / open
- Everything of FUN_1800666b0's engine (the oracle's path): FUN_1800522b0, FUN_180056e50, FUN_180058390, FUN_180054120, FUN_18005b280.
- Lost arguments: FUN_180048b70's 4th (angle) and the untrimmed-edge FUN_180048050 arguments; FUN_180040a90's output pointer (pass k ->
  zb[k] inferred); FUN_18004b690's output / capacity; the U / V / window arguments of FUN_1800442a0 -> FUN_18003cd50.
- FUN_18004ad90 (parameter refinement when the two shared-edge points differ by > tol), FUN_18004b490, FUN_180050710, FUN_18004d180,
  FUN_180049ca0, FUN_18004c720's callees, FUN_1800503f0.
- Use of +0x25 / +0x26.
- FUN_18004bf50's endpoint case table (l.49918-50073) is read but not restated: port literally.

---

# Appendix B (decode notes notes_gen.md, 2026-12-03; headings demoted)

## Flowline (op 14) line generator: make_raw_flowlines + FUN_18003cd50 (2026-12-03)

Sources: "l.N" = decomp/mcmsurf_all.c; "core l.N" = ~/mastercam-re/work/sc3/flow_core.c; "tess" = decomp/partline/tess_asm.txt
(mccore FUN_180581f00 disassembly); "mrf" = objdump of mccore make_raw_flowlines (18058bf80..18058ce80; I disassembled
~/mastercam-re/files/mccore.dll and mcmsurf.dll with x86_64-w64-mingw32-objdump, no Ghidra). Ghidra loses most stack arguments
in this family, so every argument below comes from the disassembly at the address given.
Port = viewer/mcpartline_mesh.c (Curve Parting Line / make_surf_model; bit-exact against the DLL).

Extends and corrects formats/surf_classic3.md 2.2 step 5-6 and 2.3a. **Main correction:** FUN_1805851e0 is not the scallop step. It runs
only when (R - r) > 2 x step (a tool with a flat), so it never runs for a ball. The scallop stepover is FUN_18059c680 (mode 2), which FUN_180581f00
calls. The 0.9 x chord rule is confirmed.

### 0. Argument values for the oracle (ball D 0.25, r 0.125, tol 0.001, scallop 0.002, 0x1302 = 0, 0x1310 = 0, 0x1342 = 1, 0x1340 = 2, stock 0)

| item | value | source |
|---|---|---|
| R = param_1 of FUN_180044c70 | D/2 = 0.125 (op+0x2e8 x 0.5; a tool of type 0xc (chamfer?) gets a modified D) | l.197529-197545 |
| r = param_2 | op+0x2f0 = 0.125 | l.197530 |
| F (flat) = FUN_180045440() | tool_manager type == 0xe -> D - 2 op+0x2f0, else 0 -> **0** for a ball (type 11) | l.45490-45518 |
| msurf_chord_dev | record 0x1240 = op+0x11d8 = 0.001 (op 14 is not one of the x0.3 cases l.340312/325/415) | l.340017 |
| step along (steps[0]) | DAT_1804bf6c8 (= rec 0x1302 byte == 0) ? msurf_chord_dev x 0.9 (const 0x1803eb818 = 0.9) : rec 0x1308 -> **0.0009** | l.45405-45407, asm 180045166..18004517f |
| stepover (steps[1]) | DAT_1804bf6c9 (= rec 0x1310 byte == 0) ? rec 0x1320 (scallop, op+0x12b8) : rec 0x1318 (distance) -> **0.002** | l.45408-45413, l.340231-340233 |
| dir = flags & 1 | rec 0x1342 bit 0 = **1** | asm 180044605 |
| rev = (flags > 1) (signed word compare) | **0** | asm 180044609 setg |

Modes (FUN_180040a90 l.43472-43479, asm 180040b10..180040b4d): mode 0 = chord tolerance (sagitta), 1 = fixed distance, 2 = scallop.
- dir 0: umode = (6c8 == 0) [0 tolerance / 1 distance] (u = along-cut), vmode = (6c9 != 0) + 1 [1 distance / 2 scallop] (v = stepover).
- dir 1: umode = (6c9 != 0) + 1 (u = stepover), vmode = (6c8 == 0) (v = along-cut).
- u step = steps[dir], v step = steps[1 - dir] (asm 180040f0b..180040f50). So dir 0: lines run along u, stepping over in v; dir 1 the reverse.
- Oracle: umode 2 (scallop 0.002), vmode 0 (chord 0.0009).

### 1. Call chain (single surface, FUN_180044c70 l.45244; the "new" multi-surface engine also calls FUN_1800442a0 / FUN_1800448f0)

FUN_180044510(idx, list, surfdata = ent+0x68, flags, R, r, F, double steps[2], short rec0x1340, 1, 1, short* err, char* ok)
(asm 1800451b3..180045205). It runs:
1. get_ent_from_eptr; then **FUN_180040a90(1, ent, dir, steps, rev, r, R - r, &zb, &fail)** (asm 1800445dc..18004463a: xmm6 = r, xmm7 = R).
2. Opens flowit.tmp mode "wb+" (string 0x1803f3ec4) and calls
   **FUN_18003cd50(file, surfdata, start = {1,1} (word 0x101), dir, rev, R, r, F, stock, ulist = zb+8, vlist = zb+0x10, nu = zb+0, nv = zb+4,
   rangeA = {1e38, -1e38}, rangeB = {1e38, -1e38}, 0, rec0x1340, 1(arg10), 1(arg11), 1, 1, 0, err, ok)** (asm 180044705..1800447d8;
   1e38 / -1e38 = consts 0x1803ea528 / 0x1803eb890).

FUN_1800442a0 (l.45011; asm 1800442a0..1800444ba) is a pass-through: it opens flowit.tmp with **"ab+"** (append, string 0x1803f3ed4) and
calls FUN_18003cd50(file, rcx = surf, r8 = start flags, dx = dir, r9b = rev, its stack args 5..20 passed on as cd50's p6..p22, stock_to_leave
inserted as p9, **p23 (err) = NULL**, p24 = its last argument). It has no make_raw_flowlines call: the caller gives the u / v lists, counts,
R, r, F and the p16 / p20 / p21 / p22 flags. Differences from FUN_180044510: append rather than create, no list generation, the caller's
p16 / p20..p22 (FUN_180044510 always passes 0 / 1 / 1 / 0), and err = NULL. What the multi-surface caller passes: NOT DECODED here (see
the topology agent).

FUN_1800448f0 (l.45159): saves comp_to_tip, DAT_1804e38d3 and msurf_disp_inters, clears them, calls FUN_18003c360 (the four boundary passes),
then restores them. Its arguments pass through on the stack (asm 180045103..180045153: idx, list, 1, &0x101, count, idx, ent, R, r, F, 0, ...).

### 2. FUN_180040a90 (l.43413) - three make_raw_flowlines passes and the list files

Signature from the mangled name: `int make_raw_flowlines(int, int, double p3, double p4, ent*, char side, double ustep, double vstep, short umode,
short vmode, double p11, FILE*, char* fail, zone_break_data*)`.
side = bVar12 = !(ent byte +0x6e bit 2) XOR rev (l.43480-43483; asm 180040b50..180040b6c).

- **Pass A** (only when a mode is 0; asm 180040b93..180040c12): make_raw_flowlines(-1, -1, **r, R - r**, ent, side, a, b, **0, 0**, 0.0, NULL, fail, zb).
  The two steps: x = steps[dir], y = steps[1-dir]; if umode != 0 then x = y; if vmode != 0 then y = x (applied in that order). Only one mode
  can be 0 here, so both steps equal the mode-0 step (for the oracle both are 0.0009). It writes only the mode-0 direction's file:
  flowitu.tmp if umode == 0, flowitv.tmp if vmode == 0 (l.43496-43560).
- **Pass B** (when a mode is 2; asm 180040f01..180040f70): make_raw_flowlines(-1, -1, **r, R - r**, ent, side, steps[dir], steps[1-dir], umode, vmode, ...).
  Writes only the mode-2 file or files (l.43746-43800).
- **Pass C** (when a mode is 1; asm 18004125e..1800412d0): make_raw_flowlines(-1, -1, **0.0, 0.0**, ..., umode, vmode). Writes the mode-1 files.
  **Note:** distance stepover runs on the base surface (offset 0), while tolerance and scallop run on the offset surface (section 3).
- Each pass is bracketed by edge_mark_temp / edge_unmark_temp. A pass returning 0 segments in either direction posts core string 0x17a9 and
  sets *fail = 1 (l.43811-43818).
- flowitx.tmp (only when param_1 != 0, which FUN_180044510 passes as 1, and the file exists; FUN_18003b700 builds its name with tmp_suffix;
  l.43640-43720). It opens the **stepover** file (dir 0: flowitv, dir 1: flowitu), reads its count N, first parameter a and last parameter b,
  the span table and the counts. It then reads flowitx: an int32 n, then n records of 0x18 bytes plus 0x10 bytes. Each record's parameter is
  the second double of the 0x10 part for dir 0, the first for dir 1. A parameter in [a, b] that FUN_18003fde0 does not find already present
  is appended (FUN_18003be70). The stepover file is then rewritten as (count - 1, params, the old span table, the old counts). So the
  **stepover list is replaced by one shared through flowitx** (from neighbouring surfaces). **The writer of flowitx: NOT FOUND** (the literal
  "flowitx.tmp" occurs only here).
- Finally both files are read back into zb (l.43728-43760) and **deleted** (l.43822-43830).

**flowitu.tmp / flowitv.tmp format** (l.43500-43519):
`int32 N` (segments) ; `double params[N+1]` ; `double spanbounds[nspans+1]` ; `int16 counts[nspans]`.

**zone_break_data** (make_raw_flowlines tail, mrf 18058cd78..18058cdb5):
- +0 int Nu, +4 int Nv (segments);
- +8 double* u params, +0x10 double* v params;
- +0x18 int nsu, +0x1c int nsv (evaluation spans);
- +0x20 / +0x28 double* span bounds (nsu+1 / nsv+1);
- +0x30 / +0x38 short* per-span counts.

### 3. make_raw_flowlines (core l.19-595; mrf)

1. find_base_surface(ent, &off0, ..., &base_ent, &base) (core l.707-739): follows kind 8 (offset; adds its +0xb0 distance into off0) and
   kind 10 (trimmed -> its +0x98 base). **Ported: base_of()** in mcpartline_mesh.c.
2. FUN_180591650(p11 = 0.0, ...) (mrf 18058c242): the trim loops. For kind 10 the box (u0b, u1b, v0b, v1b) is the min / max over the loops'
   box arrays; untrimmed, it is surf +8..+0x20 (mrf 18058c24f..18058c2e7). **Ported: plt_read()** (mcpartline_mesh.c l.894 / 1234).
3. get_evaluation_grid(base, &nsu, &nsv, &uK, &vK) (**ported: eval_grid()**). Span bounds: uniform (u1-u0) i / nsu, or FUN_18058aa60 per
   knot span (**ported: span_of()**). Arrays: L[] = 0, S[] = 1.0 (core l.312-388).
4. **FUN_180581f00(side, offset, base_ent, ustep, vstep, umode, vmode, nsu, nsv, uK, vK, u0b, u1b, v0b, v1b, Su, Sv, Lu, Lv, FILE)**
   (mrf 18058c700..18058c7ca). Here offset = (side ? +(p3+p4) : -(p3+p4)) + off0, which is **±R** for passes A and B and 0 for pass C. The
   surface evaluated is a kind 8 copy of the base at that offset distance, i.e. the **tool-centre surface for a ball**. The decompile's names:
   Su = local_2b60 ([rbp-0x48]), Lu = local_2b70 ([rbp-0x58]), Sv = [rbp-0x50], Lv = [rbp-0x60].
5. If p4 > 2.0 x ustep (const 0x180cf3b08 = 2.0): FUN_1805851e0(side, ±p3 + off0, base_ent, ustep, nsu, nsv, ...) (mrf 18058c7df..18058c87c).
   This needs (R - r) > 2 x step, so **it never runs for a ball**; it is the flat-tool case.
6. counts[i] = (short)ceil(Lu[i] / Su[i]) (ceil = FUN_18058f140). If the sum is < 1: Su[0] = max(Su[0], tol (?tol@@3NA 0x1812b5b58)),
   Lu[0] = Su[0], recount (mrf 18058c903..18058c962).
7. umode != 1: **FUN_18058e2a0(counts, Lu, Su, nsu, uK, u1, u0, (ent+0x68)+8, u0b, u1b)** (mrf 18058c98b..18058c9ce; **ported: merge_counts()**).
   Note the start argument is the drive surface's own +8 (ent+0x68+8), not the base's.
   umode == 1: FUN_18057e630(ustep, nsu, uK, Lu, u0, u1, u0b, u1b, &Nu, NULL) gives the count only.
8. The same for v (mrf 18058ca4d..18058cc08).
9. get_storage((N + local_2b2c) x 8 + 8) for each list. local_2b2c = [rbp-0x14], FUN_180591650's int* output (its meaning NOT DECODED; it
   only enlarges the storage).
10. The parameters: mode != 1 -> **FUN_18057e440(nsu, uK, counts, u0, u1, u0b, u1b, Nu, out)** (mrf 18058cca4..18058ccde; **ported: params_of()**):
    each span is cut into counts[i] equal parameter parts, and out[0] / out[N] are moved to the span ends that bracket the box. Mode 1 ->
    FUN_18057e630(... , out) (section 3.3). **No dedup** here (make_surf_model's FUN_180599580 is not called).

#### 3.1 FUN_180581f00 per cell (core l.1017-; tess; ported as steps_581f00() for umode = vmode = 0)

For each span cell (u-span i, v-span j) that meets the box:
- Evaluate at the cell centre (order 1).
- Inset: mode 0 -> e = step / |S_k| clamped to [1e-5, span / 3]; **mode != 0 -> e = span x 0.05** (core l.1350-1376).
- Evaluate the four corners A (uA, vA), B (uB, vA), C (uA, vC), D (uB, vC) at order 2, with uA = u + eu, uB = u + du - eu, and so on.
- Unit normals at the corners (FUN_180164290 = calc_surf_unit_norm: A -> [rbp+0x228], B -> 0x240, C -> 0x1c8, D -> 0x1b0; tess 1805825f7..1805826ca).
- Edge vectors: AB = A - B ([rbp+0x198]), CD = C - D (0x1e0), AC = A - C (0x1f8), BD = B - D (0x210) (tess 180582821..180582917).
- **u, mode 0**: FUN_180585d10 = **corner_len()** at A, C (dir (1,0)), then B, D (dir (-1,0)), with h = du - 2 eu, step = ustep, chord = |AB| / |CD|.
- **u, mode != 0**: **FUN_18059c680(eval, N_corner, h = du - 2eu, k = 0, mode, ustep, chord, surf, e1, e2, &best, &S, &L)** (tess 180582b8e..180582d31):
  - A: N 0x228, e1 = AB, e2 = AC;
  - C: N 0x1c8, e1 = CD, e2 = AC;
  - B: N 0x240, e1 = AB, e2 = BD;
  - D: N 0x1b0, e1 = CD, e2 = BD.
  The v direction is the same with k = 1 (tess 180582fee..180583141).
- Only when both modes are 0: FUN_180585fd0 (diag_len) and FUN_18059a450 (flat_cells) run (core l.1490-1520), and so does the strip-merge
  pass after the cells (core l.1640-; ported).
- Per span: if best > L[i] / S[i] then S[i] = S and L[i] = L (as the port does at l.534).

#### 3.2 FUN_18059c680 - **the scallop / distance stepover** (decomp/partline/core_tess.c l.9771-9866; NOT ported)

Globals: cur_op is at mccore 0x181377a10 (export ?cur_op@@3Uoperation@@A), so DAT_181377cf4 = op+0x2e4 (tool type), cf6 = op+0x2e6
(shape class), cf8 = op+0x2e8 (D), d00 = op+0x2f0 (r).
Shape class at op+0x2e6: correct_mill_type (mccore 18052c930, decomp/mccore_tooladd.c) writes the int at op_tool_info+4 as
- 0x2000b (ball: D - tol <= 2r; it also sets r = D/2);
- 0x10013 (bull: r > tol);
- 10 (flat).
So **+0x2e6 = 2 ball, 1 bull, 0 flat**. That the stored oracle op holds 0x2000b: inferred (a ball, D = 2r).

```
w = step (param_6 = the stepover distance or the scallop height)
if mode == 2:
    A = tool-plane Z (GetActiveMatrix row +0x68; default (0,0,1)); R = D/2
    w0 = 0
    if cls != 0: w0 = D; if h < R and R^2-(R-h)^2 > 0: w0 = 2*sqrt(R^2-(R-h)^2)
    wt = w0
    if cls != 2 or type == 0xe:                          # not taken for a ball (cls 2, type 11)
        a = angle(e1, A) (FUN_18023a2c0); wt = D
        if |cos a| >= tol and |sin a| >= tol: wt = (tan^2 a + 1) * h / |tan a|
        b = angle(e2, A); if |cos b| >= tol and h/|cos b| < R and c = R^2-(R-h/|cos b|)^2 > 0: wt = min(wt, 2 sqrt c)
        if (cls == 1 or (type == 0xe and cls == 2)) and |w0 - wt| > tol:
            d = r * |w0 - wt| / R;  wt = (w0 <= wt) ? w0 + d : wt + d
    w = min(wt, D)
w = max(w, DAT_181378be8)          # a .bss global; its setter is NOT DECODED
Lc = |S_k| * h / 0.9                # h = 0.9 span, so this is |S_k| x span
L = max(chord, Lc)
if L / w > *best: *best = L/w, *S = w, *L = L
```

- **Ball (the oracle):** w = 2 sqrt(R^2 - (R - h)^2) = 2 sqrt(0.125^2 - 0.123^2) = **0.044542** (independent of the surface; matches the
  ~0.04 X step in 8.4).
- Per u-span: count = ceil(max over cells and corners of L / w). L is measured on the ±R offset surface: the larger of the inset corner
  chord and |Su| x du.
- Then merge_counts and equal parameter division per span.
- Mode 1 (distance): w = the distance. The rest is the same, but the parameters come from FUN_18057e630.

#### 3.3 FUN_18057e630 (mode 1 params; core l.2609-2760; args mrf 18058ca0e..18058ca42)

Arguments: (step, nspans, K, L[], lo, hi, blo, bhi, int* count, double* out).
- total = sum over the spans inside [max(lo, blo), min(hi, bhi)] of L[i] x (the clipped span part / the span width).
- n = ceil(total / step); n -= 1 when total / (n - 1) is within 1e-12 of step.
- Points are placed every total / n of accumulated L, linearly in parameter within each span.
- out[0] = the clipped start.
- *count = 1 + the points written.

#### 3.4 Mode 0 (the along-cut step, chord tolerance)

This is FUN_180581f00 with both modes 0 (pass A), ported **bit for bit** as steps_581f00 + merge_counts + params_of (the partline path),
with step = 0.9 x tol = 0.0009 used as the sagitta:
- chord_of(k, h) = 2 sin(acos(1 - k h)) / k, at least 2 h;
- k = |surf_curv_dir| or curv(S_k, S_kk), or found by marching (FUN_180589880);
- plus FUN_180585fd0, FUN_18059a450 (flatness to within the step) and the strip-merge pass.

Reuse needs these changes to the port:
- (a) Ctx offset = side ? +R : -R (plus off0), through the existing off_eval / ev8_off. The port sets c.use_off / c.off the same way for
  make_surf_model.
- (b) stepu != stepv (in pass B only the mode-0 direction's file is kept, so pass A always has stepu == stepv).
- (c) The FUN_18059c680 branch for mode != 0: a new function plus the 0.05 inset; it skips diag / flat_cells / the strip merge.
- (d) The merge_counts start = the drive surface's +0x70.
- (e) No dedup.

### 4. FUN_18003cd50 (l.41246; 1374 lines) - the tool positions

Signature (Ghidra, matches the asm):
`(file, surf, char start[2], short dir, char rev, double R(p6), double r(p7), double F(p8), double stock(p9), double* ulist(p10),
double* vlist(p11), int Nu(p12), int Nv(p13), double rangeA[2](p14), double rangeB[2](p15), p16, short rec0x1340(p17), char p18, char p19,
int p20, int p21, char p22, short* err(p23), char* ok(p24))`

Setup (l.41536-41548):
- DAT_1804e38d8 = R, DAT_1804e38e0 = r, DAT_1804e38e8 = R - r;
- **rho = local_1788 = r + stock**, **Fr = local_1940 = R - r**;
- **A = local_1910 = view_to_world((0,0,1), GetActiveViewNo(1))** (the tool axis);
- flat = (1e-6 < F) (l.41517).

Line set (l.41660-41700):
- dir 0: the lines are at the v values (index 1 = 1 - dir constant) and walk u over ulist.
- dir 1: the lines are at the u values and walk v over vlist.
- Kind 10: the constant range is shrunk by 1e-6 at both ends.
- start[k] != 0 -> start from the first parameter, else from the last (0x101 = both from the first).
- local_1995 (normal flip) = (surf byte +6 bit 2) XOR rev (l.41658-41661).
- The along-line samples are exactly the list parameters (param_10[i] / param_11[i], l.41950-41975).
- Trimmed: each line is cut at its intersections with the trim loops (local_15c8 / local_11c8, ±1e-6 tests): partly read, NOT DECODED in detail.
- Rib cut: rec 0x1360 (op+0x12f8) is read only when DAT_1804e6377 && p19 (l.41598-41609), with fractions local_18d0 / (count + 1).
- p22 != 0 interpolates between lines by (p20, p21) fractions (l.42160-42171): FUN_180044510 passes p22 = 0.

Per sample (l.42174-42345):
```
P, Su, Sv = eval_surf(surf, 1, u, v); N = calc_surf_unit_norm(...)    # surf = the drive surface itself (no offset)
s = local_1995 ? -1 : +1
if DAT_1804e38d3 == 0:
    if (R - r) > 1e-6:                     # dVar35 still R - r
        Np = N - (N.A) A
        if |Np| <= 1e-6: FUN_18003f070(surf, eval, uv, N)   # degenerate (N parallel to A); if it sets DAT_1804e38d3 -> rho = R below
    rho = r + stock
else: rho = R                              # DAT_1804e38d3 mode: centre at R, no further terms
C = P + s*rho*N
if DAT_1804e38d3 == 0:
    Np = N - (N.A) A; if |Np| > 1e-6: C += s*(R - r)/|Np| * Np      # the torus centre circle
    if comp_to_tip: C -= r*A
if flat and DAT_1804e38d3 == 0:
    d = N.A; if |d| >= 1e-6: (d = -d if local_1995); if d < 0: C -= F*A
    else: C -= (F/2)*A
```
- **Ball, stock 0: C = P ± 0.125 N** (the ball centre), then - 0.125 A when comp_to_tip (record 0x1239 = op+0x11d1, l.340016). R - r = 0
  and F = 0, so those terms vanish.
- The sign is + unless surf+6 bit 2 (normal reversed) XOR (rec 0x1342 > 1).
- The FUN_1800448f0 boundary passes clear comp_to_tip.
- DAT_1804e38d3: cleared by FUN_1800448f0; its other setters are NOT DECODED (FUN_18003f070 / elsewhere). When set, FUN_180044a10 takes
  FUN_18003cba0 (l.45216).

Output (l.42350-42358): FUN_180269140(file, C, flag) (or FUN_180046840 when DAT_1804e3960 is set).
- **flowit.tmp record = 0x20 bytes: double x, y, z; int16 flag; 6 bytes padding** (mcmsurf l. "FUN_180269140", SysFile::Write 0x20).
- A point equal to the previous one (each coordinate |diff| < tol) with the same flag is skipped.
- flag 0 becomes -4 when DAT_1804e6376 is set.
- flag = 0, or -11 (0xfff5) when the line constant lies in rangeA (l.41678-41684). FUN_180044510 passes {1e38, -1e38}, so it is always 0
  for a single surface.
- Other flags (-2 ...): the line ends, NOT DECODED.
- FUN_180046840 also writes a second 0x20 record (the p4 data, or -1s) after a written point.
- Line / zigzag ordering in this function: NOT DECODED (the 0x1340 / p17 test at l.41820 `local_1995 == (p17 - 1 < 2)` is a start-side choice).

### 5. Ported pieces vs needed (summary)
- Ported in mcpartline_mesh.c and reusable as is:
  - find_base_surface (base_of), FUN_180591650 (plt_read), get_evaluation_grid (eval_grid), FUN_18058aa60 (span_of);
  - FUN_180581f00 for modes (0,0) (steps_581f00, with its FUN_180585d10 / 180585fd0 / 18059a450 / 180589880 / 1805869d0 / surf_curv_dir / curv);
  - FUN_18058e2a0 (merge_counts), FUN_18057e440 (params_of);
  - the kind 8 offset evaluation (off_eval / ev8_off).
- To write:
  - FUN_18059c680 (section 3.2; small);
  - the mode != 0 inset (0.05 span) and the skips in steps_581f00;
  - FUN_18057e630 (mode 1);
  - the three-pass driver (section 2) and the flowitx merge (refuse when the file is present);
  - FUN_18003cd50's sample loop (section 4; the trim cutting partly decoded).
- NOT DECODED: DAT_181378be8 (min step, .bss); the flowitx writer; local_2b2c; the trim cutting in cd50; line ordering / ends; FUN_1805851e0
  (flat tools only); FUN_18003f070.

---

# Appendix C (decode notes notes_new.md, 2026-12-03; headings demoted)

## The Flowline engine the oracle runs: FUN_1800666b0 -> FUN_180066740 (FLOWUTL2.cpp, class CFlowToolPath) - decode 2026-12-03

Line numbers = decomp/mcmsurf_all.c. Where the decompile drops arguments I read the **disassembly** of the 2017 DLL
(`objdump -d -M intel ~/mastercam-re/files/mcmsurf.dll`, addresses match the decompile; not Ghidra). "asm @X" = instruction address.
Type names come from MFC RTTI vtable names in the decompile (CArray<T,T>::vftable) and _MCAssert strings
("FLOWUTL2.cpp", "CFlowToolPath::SetFlowSurfs" l.64900, "CFlowToolPath::AlignAndFlowSurfs" l.56647, "write_surfs_prior_to_band" l.70611).

### 1. Pipeline (FUN_180066740 @180066740, l.69818-69905)
```
ctx = FUN_1800522b0(&ctx, p4 = end, p5 = start, p6 = list)            // l.69854 -> SetFlowSurfs FUN_18005efc0
ctx+0xc8 = interactive (p3; msurf_flow passes 0 from FUN_180044c70)    // l.69855
E = FUN_180047e00(cur_op, *tol)                                        // edge tol (notes_topo 1.1; oracle 0.001)
ok = FUN_180056e50(ctx, E)            // pairwise surface connections + cut-direction / orientation propagation (sec. 3)
  && FUN_180058390(ctx, p1, p2)       // per-surface boundary passes + parameter grids (sec. 4)
non-interactive: unlink_flow_files(); unlink flowit.tmp; DAT_1804e3960 = 1
  ok = FUN_180054120(ctx, p1, p2)     // AlignAndFlowSurfs: bands, shared lists, order, the flowline passes (sec. 5, 6)
    && FUN_18005b280(ctx)             // join / link (sec. 7)
DAT_1804e3960 = 0
if ok: FUN_180044a10((F >> 1) & 1, "<temp>/flowit.tmp", p4, p5); unlink flowit.tmp
FUN_180052a30(ctx)                    // destructor
```
F = DAT_1804e6378 = record 0x1342 (op+0x12da); G = DAT_1804e637c = record 0x1340 (op+0x12d8). Oracle: F = 1, G = 2.
p1, p2 = msurf_flow's two doubles (FUN_180044c70's param_1 / param_2); they reach FUN_18003cd50 as its params 6 / 7 and
FUN_180040a90 as (p2, p1 - p2) (sec. 4.2). Their meaning is outside this scope (generator agent).

### 2. Structures

#### 2.1 ctx (CFlowToolPath; constructor FUN_1800522b0 l.54199, destructor FUN_180052a30 l.54662)
MFC CArray = {vtbl +0, data +8, size +0x10, max +0x18, grow +0x20} (0x28 bytes).
| off | type | content |
|---|---|---|
| +0x00 | CArray<DB_LIST_ENT*> | list[0 .. start-1] (the entries before the drive surfaces; SetFlowSurfs l.64785-64800) |
| +0x28 | CArray<CFlowSurf> (0x1e0 each; data +0x30, count +0x38) | one per drive surface, list[start + i], in selection (TP) order |
| +0x50 | CArray<CArray<band_element>> (0x28 each; data +0x58, count +0x60) | bands (sec. 5.1) |
| +0x78 | CArray<edge_overlap_data> | |
| +0xa0 | CArray<edge_overlap_data> | |
| +0xc8 | byte | interactive |
| +0xd0 | CArray<band_line_range> | (FUN_180056ba0(ctx+0xd0) l.56502, not read) |
The caller's buffer is `local_258[200]` (l.69845) but the destructor touches +0xd0..+0xf7: the struct is >= 0xf8 bytes (Ghidra's 200 is
just the gap to the next local).

#### 2.2 CFlowSurf (0x1e0; per-element destructor FUN_1800529e0 l.54648)
| off | type | written by | content |
|---|---|---|---|
| +0x00 | DB_LIST_ENT* | SetFlowSurfs l.64817 | surface |
| +0x08 / +0x20 | 3D boxes (FUN_180066640 / FUN_180064f20 extend) | SetFlowSurfs l.64878-64879 | union of its boundaries' boxes |
| +0x38 | 2D uv box {umin, vmin, umax, vmax} (FUN_180066610) | l.64880 | uv extent of all boundaries (used as clip range, FUN_180054120 l.56197-56233: v range = +0x40..+0x50, u range = +0x38..+0x48) |
| +0x48 | (FUN_180064f00) | l.64881 | not decoded |
| +0x58 | CArray<CBoundary> (0xa8 each; data +0x60, count +0x68) | FUN_180063620(+0x58, ent, E, 0) l.64826 (not read) | trim / edge loops |
| +0x80 | short dir | FUN_180062d00 / FUN_18005cb60 | **cut-direction parameter of the surface (0 / 1), -1 = unset** |
| +0x82 | short +-1 | same | orientation sign of the dir parameter |
| +0x84 | short +-1 | same | orientation sign of the other parameter |
| +0x88..+0x13f | 0xb8 block G | FUN_18003c360 via FUN_1800448f0 (sec. 4) | the 4 boundary-pass zone_break_data (layout notes_topo 1.7 / 2) |
| +0x140 | CArray<CZoneBreak> (0x58; data +0x148, count +0x150) | FUN_180054120 phase 1 | zones of the dir parameter (sec. 5.1) |
| +0x168 | CArray<band_zone> (0x18; data +0x170, count +0x178) | not traced | {int zone index, qword, qword} (FUN_180059010 l.59951-59961) |
| +0x190 | CArray<break_data> (0x28; data +0x198, count +0x1a0) | FUN_180059010 / FUN_180059360 / FUN_1800597c0 | **the dir-parameter line list (shared through bands)**; entry +0 = parameter, +8 = band ref (-1 = not banded), +0x10..+0x27 copied to the param_connect list |
| +0x1b8 | CArray<double> (data +0x1c0, count +0x1c8) | FUN_180059c10 l.60509 | **the other parameter's sample list (own, not shared)** |

G inside CFlowSurf (asm @18003c83b-18003c95d confirms pass k -> zb[k] = rbp+0x2950 + 0x40 k, so the notes_topo inference is now
verified): +0x88 zb0.nu, +0x8c zb0.nv, +0x90 zb2.nu, +0x94 zb2.nv, +0x98 zb1.nu, +0x9c zb1.nv, +0xa0 zb3.nu, +0xa4 zb3.nv,
+0xa8 zb0.u, +0xb0 zb0.v, +0xb8 zb2.u, +0xc0 zb2.v, +0xc8 zb1.u, +0xd0 zb1.v, +0xd8 zb3.u, +0xe0 zb3.v,
+0xe8 zb0.nsu, +0xec zb0.nsv, +0xf0 zb0.su, +0xf8 zb0.sv,
+0x100 zb0.cu, +0x108 zb0.cv, +0x110 zb2.cu, +0x118 zb2.cv, +0x120 zb1.cu, +0x128 zb1.cv, +0x130 zb3.cu, +0x138 zb3.cv.
(pass 0 flowuup / 1 flowudw use direction 1-s, pass 2 flowvup / 3 flowvdw use s; s = the 3rd argument, sec. 4.)

#### 2.3 CBoundary (0xa8): +0x02 byte, +0x03 byte (orientation flags used in FUN_18005d8e0 l.63464 / 63473), +0x08.. boxes,
+0x58 CArray<flow_edge2> (0xa0 each; data +0x60, count +0x68): +0 P0, +0x18 P1, +0x30 uv0, +0x40 uv1, +0x50 3D box, +0x68, +0x80 uv box,
+0x90 (SetFlowSurfs l.64856-64873); +0x80 CArray<surf_connect_data> (0x80 each; data +0x88, count +0x90).

#### 2.4 surf_connect_data (0x80; filled by FUN_18005d8e0 @18005d8e0 l.63339-63501 for the geometry part; the matching that creates
it is in FUN_180056ef0 l.58311, not read)
+0x00 int neighbour surface; +0x08 qword neighbour's boundary index; +0x10 int pairing key (the two halves of one connection carry
the same key, FUN_18005cb60 l.62894); +0x18 / +0x20 first / last flow_edge2 index of the shared run (walked with step +-1, wrapping);
+0x28..+0x50 3D box; +0x58 / +0x60 / +0x68 / +0x70 uv box {umin, vmin, umax, vmax}; +0x78 byte reversed (step -1);
with d = uv(edge +0x20 end) - uv(edge +0x18 start) (ends swapped when +0x78), (du, dv):
- **+0x7a = (|dv| <= |du|)**: 1 = the shared edge runs along u (v ~ const), 0 = along v;
- n = (dv, -du), negated once for CBoundary+3 != 0, once for CBoundary+2 == 0, once for +0x78;
  **+0x7c = sign(+0x7a ? n.v : n.u)** (+1 / -1) - the side, corrected by loop orientation;
- **+0x7e = sign(+0x7a ? du : dv)** (unflipped running sign).

### 3. Ordering / orientation of the surfaces (FUN_180056e50 @180056e50 l.58279)
```
for i < n: for j = i+1 .. n-1 while ok: ok = FUN_180056ef0(ctx, i, j, E)    // connections between i and j (not read, 542 lines)
if ok: return FUN_180062d00(ctx)
```
**FUN_180062d00 @180062d00 (l.67464-67539)**: for i = 0 .. n-1 (CFlowSurf order = selection order), while no error:
```
if CFlowSurf[i].dir == -1:                      // first surface of each connected group = seed
    dir = F & 1;  +0x82 = (G & 1) ? -1 : +1;  +0x84 = (G & 2) ? -1 : +1
    err = FUN_18005cb60(ctx, i)                 // flood to its neighbours
```
errors 1..4 -> warnings 0x1bc..0x1bf (skipped when interactive) -> fail.
**FUN_18005cb60 @18005cb60 (l.62786-63033)**, recursive (depth counter DAT_1804e6320 > n -> error 4; FUN_18005b1b0(ctx, A) first,
l.61656, not read). For surface A and every connection c of every boundary of A, B = c.+0, find c' on B's boundary c.+8 with
c'.+0 == A and c'.+0x10 == c.+0x10 (none -> error 3):
```
B.dir = (c.7a == c'.7a) ? A.dir : (A.dir == 0)
if A.dir == c.7a:
    s = c'.7c; if (c.7c == A.82) s = -s
    B.82 = s;  B.84 = (c.7e == c'.7e) ? A.84 : -A.84
else:
    r = c'.7e; if (c.7e != A.82) r = -r
    B.82 = r;  B.84 = (c.7c != c'.7c) ? A.84 : -A.84
if B.dir == -1: store the three, recurse FUN_18005cb60(ctx, B)   (B passed in a dropped register - inferred from the recursion)
else if any of the three differs from what is stored: error 1
```
(transcribed from l.62909-62997; the decompile interleaves the bounds checks - re-check against asm @18005cb60 when porting.)
**Oracle (inferred from the rules, not run):** seed = surface 0 of the list (982); dir = F & 1 = **1**, +0x82 = +1 (G bit 0 clear),
+0x84 = -1 (G bit 1 set). All shared edges of the stacked surfaces are v-const lines (c.7a = c'.7a = 1), so every surface gets
dir = 1; +0x82 / +0x84 follow the sign rules.

**Processing order: FUN_1800674d0 @1800674d0 (l.70450-70527)**, called with (ctx, &order) (asm @180054b7f-180054b86; order is
initialised to 0..n-1 at l.56515-56527): an insertion sort driven by FUN_180067260(ctx, a, b) (l.70337-70443):
`sa = sum over A's connections c to b with c.7a == (A.dir == 0) of (A.84 == c.7c ? -1 : +1)`, `sb` the same from b to a;
returns -1 if sb > sa, +1 if sb < sa, 0 if equal. In the sort, for i and each later unmarked j: r = cmp(order[j], order[i]);
r = -1 -> move order[j] to position i (before); r = +1 -> move it to i+1 (right after); both mark j; 0 -> leave.
Only connections across edges of the "other" parameter (c.7a == (dir == 0), i.e. edges that the flowlines cross) vote; +0x7c vs
+0x84 says on which side the neighbour lies relative to the cut progression. So the surfaces are chained in stepping order.

### 4. FUN_180058390 @180058390 (l.59352-59485): boundary passes and grids, per surface
List L = ctx list[0..start-1] + all CFlowSurf eptrs. For each surface i (index start + i in L):
```
dir = max(+0x80, 0);  s = ((F & 1) == dir)
flags[dir]   = (+0x82 == ((G & 1) ? -1 : +1))
flags[1-dir] = (+0x84 == ((G & 2) ? -1 : +1))
FUN_1800448f0(start + i, L, s, flags, |L|, start, surf (ent+0x68), p1, p2, flat = FUN_180045440(), 1, &CFlowSurf+0x88, &ok)
```
(the 9 stack arguments are the locals local_2a48 .. local_2a08 in address order, l.59469-59476). For a seed surface (and every
surface oriented like it) flags = {1, 1}. The oracle: s = 1 for all (dir = 1 = F & 1).

#### 4.1 FUN_1800448f0 @1800448f0 is not the void stub the decompile shows (asm @1800448f0-180044a09)
It saves / clears / restores comp_to_tip, DAT_1804e38d3, msurf_disp_inters (as l.45168-45177) and also builds a 2-double array on its
stack: `steps[0] = DAT_1804bf6c8 ? [0x1804d6f98] * [0x1803eb818] : DAT_1804bf6d0` (cut control: chord-based vs distance - notes 2.2 step 5
says 0.9 x msurf_chord_dev; the constant at 0x1803eb818 was not read) and `steps[1] = DAT_1804bf6c9 ? DAT_1804bf6e0 (scallop) :
DAT_1804bf6d8 (distance)`. Then
`FUN_18003c360(a1, a2, a3, a7, a4, a8, a9, a10, &steps, a11, a12, a13)` (wrapper args a1..a13), i.e.
FUN_18003c360(idx, list, s, surf, flags, p1, p2, flat, steps, with_grids, G, ok).

#### 4.2 FUN_18003c360 (asm @18003c360; params 6.. at rbp+0x2c08..)
Per pass k = 0..3: copies flags[0..1] (asm @18003c490); direction = k < 2 ? 1 - s : s; for k = 0 and 2 FUN_180040870(ent, &U, &V,
&nU, &nV, ok) first (l.43313: U = max(15, nu_grid) equal steps over ent u range +0x70..+0x78, V over +0x80..+0x88, counts returned
- 1); with_grids: `FUN_180040a90(0, ent, direction, steps, 1, p2, p1 - p2, &zb[k], &ok)` (asm @18003c4e0-18003c525); then
`FUN_18003cd50(file "flow?{up,dw}.tmp", surf, flags_copy, direction, 1, p1, p2, flat, *tol, U, V, nU, nV, &A, &B, 0, 0, 0, 0, 1, 1, 0,
0, ok)` (asm @18003c758-18003c80d). After the 4 passes G is filled from zb[0..3] (asm @18003c83b..).

### 5. FUN_180054120 @180054120 (l.56012-56658) - CFlowToolPath::AlignAndFlowSurfs
Real signature (ctx, p1, p2) (asm @1800541ab: xmm1 -> xmm12, xmm2 -> xmm13).

#### 5.1 Phase 1: zones of the dir parameter, per surface i (l.56114-56484)
```
if dir == 0: n = +0xec (zb0.nsv), K = +0xf8 (zb0.sv), C = (F&1)==0 ? (F&2 ? +0x128 zb1.cv : +0x108 zb0.cv) : (F&2 ? +0x138 zb3.cv : +0x118 zb2.cv)
else:        n = +0xe8 (zb0.nsu), K = +0xf0 (zb0.su), C = (F&1)==dir ? (F&2 ? +0x130 zb3.cu : +0x110 zb2.cu) : (F&2 ? +0x120 zb1.cu : +0x100 zb0.cu)
for k < n: lo = K[k], hi = K[k+1], step = (hi - lo) / C[k] (C[k] > 0, else hi - lo)
   clip [lo, hi] to the surface's uv extent in the dir parameter (+0x38/+0x48 for u, +0x40/+0x50 for v); if hi_clip > lo_clip + 1e-6:
   InsertAt(+0x140, 0, CZoneBreak{surf i, -1, -1, lo, hi, step}) (FUN_18005ad90 index 0 = front)          // l.56235-56249
```
**Oracle (F = 1, dir = 1): the zones are zb0's u spans (knot spans of the surface) with division counts from zb2.cu (pass 2's
make_raw_flowlines u divisions, direction s = 1).** Then (l.56259-56398) every zone is split at the uv ranges of the surface's
connections (+0x58/+0x60 or +0x68/+0x70 component by dir): a new CZoneBreak {i, lo', hi', step = zone +0x28} is inserted for each
overlap, and the zone / connection indices are recorded in two int arrays. Each inserted zone (l.56403-56451) gets band number
ctx+0x60 (zone +8 = band, +0x10 = 0), a new band is appended to ctx+0x50 holding band_element {surf i, connection, edge}
(FUN_18005e9d0), then FUN_18005b360(ctx) and `FUN_18005bda0(ctx, i, zone)` (l.62200, 586 lines, NOT DECODED) - presumably carries
the band through the connected surfaces (it compares connection +0x7c with CFlowSurf+0x82, l.62742); errors 1..4 -> 0x1bc..0x1bf.

#### 5.2 Phase 2 (l.56495-56530), all surfaces in index order, stop on failure
FUN_180058760(ctx, i) (l.59528, 55 lines) for all i; FUN_1800588b0(ctx, i) (l.59583, 131) for all i (asm @180054a85 / 180054aa7 show
rdx = i); FUN_180056ba0(ctx+0xd0); per i: FUN_180059010(ctx, i) then FUN_180059c10(ctx, i, dir); then the order sort (sec. 3).
- **FUN_180059010 @180059010 (l.59913-60055)** builds +0x190: for each band_zone of +0x168 (in its order): zone not banded
  (+8 == -1) -> FUN_180059360 (l.60059, own division, not read); banded -> **FUN_1800597c0** (l.60292-60458): copies the zone's
  break_data list (CZoneBreak +0x30 CArray, data +0x38, count +0x40) entries inside [lo - 1e-6, hi + 1e-6] (clamped to [lo, hi]) and
  adds lo / hi when missing (|diff| >= 1e-6). Then removes near-duplicates: across a zone boundary when the gap < min(step of both
  zones); finally any neighbour pair closer than d = min(0.001, 0.9 x smallest zone step) - which of the two is removed depends on
  +0x84 (== 1: the earlier unless it is the banded one) and on the band ref (-1 entries removed first).
  **Where the per-band division count is chosen (whether it is the max / the widest surface's count) is in FUN_18005bda0 /
  FUN_180058760 / FUN_1800588b0 / FUN_180059360 - NOT DECODED.** The oracle's "10 equal u divisions on every surface" is consistent
  with a band-shared count, but that is not shown by code read here.
- **FUN_180059c10 @180059c10 (l.60509-60584)**: +0x1b8 = copy of one boundary-pass parameter list:
  dir == 0 -> a u list: (F&1)==dir ? zb0.u (+0xa8, count +0x88)+1 : zb2.u (+0xb8, +0x90); with F&2 the zb1 / zb3 versions (+0xc8/+0x98,
  +0xd8/+0xa0);
  dir == 1 -> a v list: (F&1)==dir ? zb2.v (+0xc0, +0x94) : zb0.v (+0xb0, +0x8c); with F&2: +0xe0/+0xa4, +0xd0/+0x9c.
  **Oracle: +0x1b8 = zb2.v (pass-2 make_raw_flowlines v list, direction 1), nv+1 values - per surface, not shared.**

#### 5.3 Phase 3: the flowline pass per surface, in sorted order (l.56541-56656; asm @180054bba-180054f13)
For surface i = order[k]: get_ent; if +0x1a0 (break count) > 0:
```
flags[dir] = (+0x82 == 1); flags[1-dir] = (+0x84 == 1)            // absolute signs here (sec. 4 used them relative to G)
W1 = W2 = {1e38, -1e38}  (16-byte constants at 0x1803eb8d0 into rbp+0x118 / +0x128 - "no clip" windows; values from the decompile l.56571-56577)
P  = doubles from +0x190 entries' +0           (CArray at rbp+0x60)
PC = 32-byte entries from +0x190 entries' +8..+0x27 (CArray<param_connect> at rbp+0x90)
(Ulist, Vlist) = dir == 0 ? (+0x1b8, P) : (P, +0x1b8)     (asm @180054df6-180054e19; dir not 0/1 -> both P)
assert count(P) == count(PC)  (FLOWUTL2.cpp 0xdd0)
flat = FUN_180045440()
FUN_1800442a0(surf (ent+0x68), dir, flags, (F >> 1) & 1, p1, p2, flat, Ulist.data, Vlist.data, |Ulist|-1, |Vlist|-1, &W1, &W2,
              PC.data, 0, 0, 0, 0, 0, 1, &ok)                      // asm @180054e5b-180054f00
```
**FUN_1800442a0 @1800442a0 (asm @1800442a0-180044505)** opens <temp>/flowit.tmp (SysFile mode 0x40) and calls
`FUN_18003cd50(file, surf, flags, dir, (F>>1)&1, p1, p2, flat, *tol_exref, Ulist, Vlist, nU, nV, &W1, &W2, PC, 0, 0, 0, 0, 0, 1, 0, ok)`
(its args 1..20 map to FUN_18003cd50 params 2,4,3,5,6,7,8, then *tol, then 9..20, then 0, then ok). Compared with the boundary-pass
call (sec. 4.2): param 5 (byte) = (F>>1)&1 instead of 1, U / V = the flow lists instead of the 15+ point grids, params 14 / 15 =
windows, param 16 = the param_connect list (0 in the boundary passes), param 21 = 1 instead of 0... (param 20/21 order: boundary
call has ..., 1, 1, 0, 0, ok; this call 0, 0, 0, 0, 1, 0, ok - see the asm lists for exact slots).
**Oracle: dir = 1 -> U = the band-shared u breaks (+0x190) = the row (stepover) positions, V = own zb2.v = sampling along each row;
flags = {f[1] = (+0x82 == 1), f[0] = (+0x84 == 1)}; byte 5 = (1 >> 1) & 1 = 0.**
The 2nd FUN_1800442a0 call in the range (l.66854, inside FUN_1800616d0 @1800616d0) and FUN_180063620 / FUN_180056ef0 were not read.

### 6. Answers to the brief
1. ctx: sec. 2.1. 2. Order: TP order for the seed and propagation (sec. 3, FUN_180062d00 / FUN_18005cb60); processing order: the
   insertion sort FUN_1800674d0 / FUN_180067260; orientation: +0x80 / +0x82 / +0x84 propagated through connection +0x7a / +0x7c / +0x7e.
   No classic FlowUtl.cpp helper (FUN_180049730 etc.) is used; only FUN_180047e00, FUN_1800448f0 -> FUN_18003c360, FUN_1800442a0 ->
   FUN_18003cd50, FUN_180045440 are shared.
3. Lists: the dir parameter (u for the oracle) comes from zone breaks of the knot spans with zb2's division counts, merged into
   bands across connected surfaces (shared); the other parameter is each surface's own zb2 list. Exact count-sharing rule: NOT DECODED
   (FUN_18005bda0, FUN_180058760, FUN_1800588b0, FUN_180059360).
4. No FUN_180043530 and **no FUN_180045e60** on this path (record 0x1340 is used instead as the two orientation signs, sec. 3/4).
   FUN_18005b280 (l.61695): `ok = 1; FUN_180045570(&ok); if ok FUN_180045620(&ok); saved = DAT_1804e3960; DAT_1804e3960 = 0;
   if ok FUN_180046950(1, 1, &ok); DAT_1804e3960 = saved`. FUN_180045570 (l.45548) with DAT_1804bf6c6 = 1 loops
   `FUN_180064f90(&done, &ok)` (l.68936, 804 lines, not read) and calls FUN_18003bf50 when done.
5. flowit.tmp: written by FUN_18003cd50 through FUN_1800442a0 (one call per surface, in sorted order), then rewritten by
   FUN_180064f90 / FUN_18003bf50 / FUN_180045620 / FUN_180046950 (bodies not read: other agent / NOT DECODED), then FUN_180044a10.

---

# Appendix D (decode notes notes_band.md, 2026-12-03; headings demoted)

## Bands and the shared row (dir-parameter) list of the new Flowline engine (FLOWUTL2.cpp) - decode 2026-12-03

Line numbers = decomp/mcmsurf_all.c. Builds on notes_new.md (CFlowSurf / CZoneBreak layouts). Read: FUN_18005b360, FUN_18005bda0
(PropagateSurfBreaks), FUN_18005d1f0 (PropagateZoneBreakArray), FUN_180058760, FUN_1800588b0, FUN_180058bc0, FUN_180053ac0,
FUN_180056ba0, FUN_180059360, FUN_180059580, FUN_180059ba0, FUN_180061dd0, FUN_180059010 / FUN_1800597c0 (notes_new 5.2).
NOT read: FUN_180056ef0 (connection creation; time), FUN_180061f10 / FUN_1800627a0 (the 3D map / edge projection used to carry a
parameter across a connection), FUN_18005b1b0, FUN_1800671a0 / LAB_18004... sort comparators.

### 0. Records
- **CZoneBreak (0x58)** in CFlowSurf+0x140 (data +0x148, count +0x150): +0x00 qword surface, **+0x08 qword band (-1 = own, unbanded)**,
  +0x10 qword index of this zone inside its band (band element number; 0 = the creator), **+0x18 lo, +0x20 hi** (dir-parameter of this
  surface), **+0x28 step**, +0x30 CArray<break_data> (data +0x38, count +0x40).
- **break_data (0x28)**: +0x00 parameter, +0x08 qword band, **+0x10 int line number** (1-based, ascending in parameter), +0x18 qword,
  +0x20 qword 0 (FUN_180059ba0 l.60478 fills {band, line, surface, 0}; FUN_18005d1f0 overwrites +0x18 with the band element, l.63306).
- **band** = ctx+0x50 element = CArray<band_element> (0x28 each): {+0 surface, +8 boundary, +0x10 connection, +0x18 zone index in that
  surface, +0x20 byte} (FUN_18005e9d0 appends; element 0 = the creating surface; FUN_180058760 tests `band[0].surface == i`, l.59567).
- **band_zone (0x18)** in CFlowSurf+0x168 (data +0x170, count +0x178): {int zone index, double lo, double hi} - the pieces of the
  surface's dir range and which zone supplies their rows.
- **band_line_range (0x10)** in ctx+0xd0 (data +0xd8, count +0xe0): {qword band, int first line, int last line}.
- connection +0x14 byte = "being propagated" mark (set / restored in FUN_18005bda0 l.62447-62448 / 62770-62771); FUN_18005b360 @18005b360
  (l.61741-61807) clears it on every connection of every surface (called before each PropagateSurfBreaks, l.56445).

### 1. Zones and bands (FUN_180054120 phase 1, notes_new 5.1, plus PropagateSurfBreaks)
Per surface i in index order (= selection order):
1. own zones: one per dir-parameter knot span k of zb0 (oracle dir = 1: zb0.su / zb0.nsu, i.e. the base surface's u knot spans),
   clipped to the surface's uv extent: `{i, band -1, lo_k, hi_k, step_k = (hi_k - lo_k) / C_k}` with **C_k = zb2.cu[k]** (F = 1; with
   F bit 1: zb3), inserted at the front of +0x140 (l.56166-56256). (step uses the unclipped span: lo/hi are read before the clip and
   step is computed from K[k+1]-K[k] at l.56192-56196.)
2. for every connection c of every boundary of i and every own zone z: overlap [max(z.lo, c.min), min(z.hi, c.max)] in the dir
   component of c's uv box (+0x58/+0x68 for u, +0x60/+0x70 for v); if longer than 1e-6 -> a **banded copy** `{i, lo', hi', step = z.step}`
   inserted after the own zones (l.56297-56376).
3. each banded copy gets a new band number b = ctx+0x60 (zone+8 = b, zone+0x10 = 0), band b = [element {i, ...}] (l.56403-56443),
   then FUN_18005b360(ctx); **FUN_18005bda0(ctx, i, zone)** = `CFlowToolPath::PropagateSurfBreaks` (l.62200-62782, recursive,
   depth > 10 n -> error 4; a stack DAT_1804e6328 of surfaces on the current path prevents revisiting, l.62375-62382):
   for each connection c of i (not marked) to surface B with its twin c' on B (key +0x10; missing -> error 3):
   - [a, b] = zone [lo, hi] clipped to c's dir range (l.62409-62438); if non-empty: mark c, c';
   - the two ends are carried to B: if an end coincides (1e-6) with an end of c's flow_edge run, the run end's uv is used, else
     FUN_180061f10 (not read) gives the point; both are evaluated on i (FUN_180062e60 = eval_surf) and projected on B's connection edge
     (FUN_1800627a0, not read) -> B parameters (l.62511-62591); asserts 0x7b9 / 0x7ba / 0x7d1 / 0x7f8 if this fails;
   - B zone `{band surface/band copied from the source zone, lo_B, hi_B}` = the mapped interval clipped to c' 's uv range, with
     **step_B = (hi_B - lo_B) / (|b - a| / z.step)** (l.62687-62688) - **the same number of divisions as the source**, rescaled;
     asserts 0x829-0x82b (positive, inside B's range); appended to B's +0x140 (FUN_18005ebb0) and a band element {B, boundary,
     connection, zone, flag = (c'.7a == B.dir && c'.7c == B.82)} appended to the band (l.62741-62758);
   - recurse PropagateSurfBreaks(ctx, B, new zone) (l.62766).
   So **every span of every surface becomes a band that is carried, with its own division count, across every connected surface**
   (the whole chain for the oracle: 6 surfaces x (1 or 2 connections) x spans bands).

### 2. Rows of each band: FUN_180058760 @180058760 (l.59528-59579), per surface i (phase 2, all i first)
For every zone z of i with z.band != -1, if **band[z.band][0].surface == i** (i created the band) and z has no breaks yet:
- **FUN_180059360(ctx, i, z, z.lo, z.hi, &z.breaks)** (l.60059-60167):
  CFlowSurf.+0x84 != -1: `p = lo; add(p, line 1); while p + 1e-6 < hi: p += z.step; p = min(p, hi); add(p, line 2, 3, ...)`;
  CFlowSurf.+0x84 == -1 -> **FUN_180059580** (l.60174-60285): the same from the top: `p = hi; add; while lo < p - 1e-6: p -= step;
  p = max(p, lo); insert at front`, then line numbers renumbered 1.. ascending.
  So z gets lo, lo + step, ..., hi (or hi, hi - step, ..., lo); with step = span / C exactly this is C + 1 equal rows (round-off only;
  a short last piece only when the zone was clipped).
- **FUN_18005d1f0(ctx, i, z)** = `PropagateZoneBreakArray` (l.63037-63335): for band elements 1..m-1 in order, every break of the
  previous element's zone is mapped through the connection (FUN_180061f10 point on the source, FUN_180062e60 eval, FUN_1800627a0
  project on the target edge) and appended to the target element's zone (same line number), then the list is sorted
  (LAB_180067210). So all members of a band carry the creator's rows, mapped point-for-point.

### 3. Which zone supplies the rows where (FUN_1800588b0 @1800588b0 l.59583-59710, per surface i in index order, after all of sec. 2)
```
smin = min over i's zones of step;  [L, H] = i's uv extent in the dir parameter (dir 1: +0x38/+0x48 u; dir 0: +0x40/+0x50 v)
FUN_180053ac0(ctx, i)                 // band_zones inherited from surfaces done earlier (sec. 3.2)
fill the gaps of +0x168 with FUN_180058bc0: [L, first.lo] if > 0.001; between consecutive band_zones when the gap > smin;
[last.hi, H] if > 0.001; whole [L, H] when +0x168 is empty
```
#### 3.1 FUN_180058bc0 @180058bc0 (l.59714-59909): cover [a, b] choosing the densest zone
```
p = a; runs = []
loop:
   best = 1e38, bestband = -1, pick = -1; next = b
   for each zone z of i:
      if z.lo < p + 1e-6 < z.hi:                       // z covers p
          d = |z.step - best|
          if (bestband == -1 ? (d < 0.001 && z.band != -1) : (d < 0.001 && z.band < bestband)):
               pick = z, bestband = z.band             // tie (within 0.001): prefer a banded zone, then the LOWER band number; best unchanged
          elif z.step < best - 0.001: pick = z, bestband = z.band, best = z.step      // otherwise strictly smaller step wins
      next = min(next, every z.lo, z.hi that is > p + 1e-6)
   if best == 1e38: stop
   if pick differs from the previous run's zone and p - run_start > 0.001: close the run [run_start, p] with the previous zone
   p = min(p + best, next)
while p + 1e-6 < b;  close the last run if longer than 0.001
drop inner runs shorter than (their zone's step) / 10 (l.59858-59890)
for each run: FUN_180061dd0(ctx, i, run)   // l.66921: ctx+0xd0 += {zone.band, min line, max line of z's breaks inside the run} (banded zones only)
insert the runs into +0x168 at the gap position (FUN_18005af40)
```
**So at every parameter position the surface takes the zone with the smallest step (finest division, > 0.001 smaller); steps equal
within 0.001 -> banded beats own, then the lowest band number (= earliest created: surface index order, then connection, then span).**
The tolerance 0.001 is absolute in parameter units.

#### 3.2 FUN_180053ac0 @180053ac0 (l.55735-55978): inheriting the earlier surfaces' choice
FUN_180056ba0(ctx+0xd0) (l.58133-58275) first merges the band_line_range list (per band: union of the line numbers, split into
consecutive runs, sorted by band). Then for each range {b, first, last} and each zone z of i with z.band == b: the lines of z's breaks
inside [first, last] are grouped into consecutive runs -> candidate {b, run first, run last, zone}; candidates of the same band that
overlap are trimmed / dropped (l.55862-55922); each survivor becomes a band_zone of +0x168 whose lo / hi are the parameters of its
first / last line (the assignment lines are elided in the decompile at l.55953-55960 - inferred from the comparisons with the line
numbers), sorted (FUN_1800671a0). **So a later surface keeps exactly the rows (by band and line number) that earlier surfaces chose,
and only fills the remaining gaps with its own densest-zone choice (3.1).**

#### 3.3 The list itself: FUN_180059010 (notes_new 5.2)
+0x190 = for each band_zone in order: banded -> its zone's breaks inside [lo - 1e-6, hi + 1e-6] (clamped) plus lo / hi if missing
(FUN_1800597c0); unbanded -> FUN_180059360 rows lo + j step (from hi if +0x84 == -1); then near-duplicates removed (gap < min(0.001,
0.9 smallest zone step), and across a zone boundary gap < min of the two steps; the unbanded / non-band entry goes first, direction
by +0x84). This list (u for the oracle) is FUN_1800442a0's U list.

### 4. The rule for the oracle (dir = 1, u rows; F = 1 -> counts zb2.cu, spans zb0.su)
Let surface s have u knot spans [K_s,k, K_s,k+1] and pass-2 division counts C_s,k (= zb2.cu[k], make_raw_flowlines' per-span
count for this tool / scallop; that computation is the generator agent's FUN_180040a90 / FUN_1805851e0 scope).
1. Every span of every surface is carried to every other surface through the shared edges with the same count C_s,k
   (step = mapped span length / C_s,k).
2. On each surface, at each u the zone with the smallest step wins (ties within 0.001: lowest band number). With the six surfaces
   sharing the same u parametrisation along their common edges (u = 0 at x = -w, 1 at x = 0 on both sides, so the 3D map is u -> u),
   every surface sees the same set of zones, so **every surface ends with the same rows**:
   rows over a span are those of the surface with the **largest C_s,k / (K_s,k+1 - K_s,k)** for that u stretch (finest step), i.e. the
   row list is `{K + j (K' - K) / C}` of the winning span, with the run boundaries at the winning spans' ends.
3. Surface 0 (982) decides first (3.1) and records its choice per band; 983..1134 inherit it (3.2), so ties are settled by the
   lowest band number = 982's own spans first, then in surface order.
4. Rows are generated from the low end (lo + j step) if the band's creator has +0x84 = +1, from the high end if -1; for the seed 982
   +0x84 = -1 (record 0x1340 bit 1), others by propagation. With step = span / C the two give the same C + 1 points (round-off).
**Oracle check:** if the finest surface (widest, 985 or 1131 at ~0.4167) has spans whose counts are proportional to the span length -
e.g. two spans [0, 0.5], [0.5, 1] with C = 5 each (step 0.1) - its step 0.1 is smaller than the others' (a 0.27-wide surface needs
~7 divisions over [0, 1], step ~0.14), so its zones win on all six surfaces: rows u = 0, 0.1, ..., 1.0 (11 rows, 10 divisions) on every
surface. If the counts of the widest surface are not proportional (say 4 + 6 over two equal spans), the rows would be 0.125-spaced on
one half and 0.0833-spaced on the other - unequal; so "10 equal divisions" also requires the winning spans to share one step. The
per-span counts C_s,k themselves are not computed here (they need make_raw_flowlines / the scallop step).
Caveat: if 1131 / 1134 (trimmed, base u 0..1) have different u knots from the four NURBS, their zones are carried by 3D mapping and
the densest-step rule applies piece by piece (run boundaries at every winning zone's ends).

### 5. NOT DECODED
FUN_180056ef0 (which connections exist, the +0x10 keys), FUN_180061f10 / FUN_1800627a0 (the cross-edge map; identity assumed for the
oracle only because the edges are shared curves with matching u - inferred), FUN_180053ac0's band_zone lo / hi assignment lines
(elided), the comparators, FUN_18005b1b0.

---

# Appendix E (decode notes notes_join.md, 2026-12-03; headings demoted)

## Flowline new engine: FUN_18003cd50 per-line output and the join stage FUN_18005b280 (2026-12-03)

Line numbers = decomp/mcmsurf_all.c. "asm @X" = objdump of ~/mastercam-re/files/mcmsurf.dll (cd50.asm / f64f90.asm in this folder).
Continues notes_gen.md section 4 (the tool-position formula) and notes_new.md 5.3 / 6.4-5.

### 0. Records

**flowit.tmp, new engine (DAT_1804e3960 = 1): pairs of 0x20-byte records.**
- Point record (FUN_180269140): double x, y, z; int16 flag; 6 bytes padding.
- PC record (FUN_180046840 l.46295): it follows the point record only when the point was actually written (FUN_180269140 skips a point
  equal within tol, per coordinate, to the last written one when the flag is the same).
  - +0 qword A; +8 int B; +0x10 qword C; +0x18 byte D (processed); +0x19..+0x1f the rest of the copied entry.
  - The source is a param_connect entry, i.e. a +0x190 break_data entry's +8..+0x27.
  - break_data default (FUN_180064d50 l.68743): {param 0, A -1, B -1 (int), C -1, D 0}.
  - With a NULL entry, FUN_180046840 writes {A -1, B -1, C -1, D 0}.
- Who sets A / B / C: copied from the zones' break lists by FUN_1800597c0 (l.60340-60380); the values themselves come from
  FUN_18005bda0 (NOT DECODED).
- What the join code does with them:
  - **(A, B) = the band-line identity:** matched across surfaces by find_band_lines.
  - **C = the block / surface key:** the first record with C == K starts surface K's block (FUN_180064bb0).
  - **D = processed.**
- FUN_1800455c0 (l.45571) reads a pair back: rd_temp_pt plus 0x20 bytes.

The duplicate test in FUN_180269140 uses one global "last point" (_DAT_180503368..80) shared by every file it writes. Port: keep one last
point for each writer, reset where the DLL's state would carry over. Inferred from the code: the global is never reset in these functions.

### 1. FUN_18003cd50 with the new engine's arguments

Arguments (notes_new 5.3):
- p3 = flags[2], with flags[dir] = (+0x82 == 1) and flags[1-dir] = (+0x84 == 1);
- p4 dir = 1, p5 = (F >> 1) & 1 = 0;
- p10 Ulist = the shared u rows (nU + 1 values), p11 Vlist = own zb2.v;
- p14 = p15 = {1e38, -1e38};
- p16 = PC (32-byte entries, one per Ulist value);
- p17 .. p22 = 0, 0, 0, 0, 1, 0;
- p23 err = NULL.

Names below: lc = 1 - dir = the index of the line's constant (0 = u for the oracle); a = dir = the index walked along the line (1 = v).

#### 1.1 Line order and direction (l.41611-41680, 41905-41911, 42557-42580)
- **Lines** are at the Ulist values (dir 1; dir 0: the Vlist values).
  - flags[lc] != 0 (oracle: flags[0] = (+0x84 == 1)): from Ulist[0] upward; else from Ulist[nU] downward.
  - The first line is at the first / last value. On kind 10 that value is moved 1e-6 inward (l.41651-41655).
  - The line counter then steps ±1 through the list (l.42559-42578).
  - When the counter leaves [0, nU], the constant is clamped to the range end: the last line.
  - bVar6 = the last line reached (l.41744-41752). After it: "rib" count local_1930 = 1 (DAT_1804e6377 && p19 is false: p19 = 0), so the
    pass ends.
- **Along each line**: flags[a] != 0 (oracle flags[1] = (+0x82 == 1)) -> from Vlist[0] to Vlist[nV]; else in reverse.
  - Every line of a surface runs the same way: **cd50 itself makes one-way lines, no zigzag.**
- Untrimmed surface: the samples are exactly Vlist[0..nV] (with the end clamps of l.42061-42071).

#### 1.2 Flags written (DAT_1804e3960 = 1; asm @18003ea7e-18003eb11, 18003ec99-18003ecd1, 18003ed9d-18003edc7, 18003efc1-18003efd2)

| point | flag | PC record |
|---|---|---|
| every sample (C from notes_gen 4) | 0 (local_196c: forced 0 when DAT_1804e3960, l.42583; with W = {1e38, -1e38} it would be 0 anyway: l.41678 tests `c < 1e38`) | PC[line index] |
| trim exit with more segments on the line (bVar4 without bVar5) | the last point again with **-1** | PC[line index] |
| line end (bVar5) | the last point again with **-2** (l.42530-42532: 3960 mode always -2; -12 only in the old mode when c is inside W2) | PC[line index] |
| after the last line | the last point again with **-13** | NULL -> {-1, -1, -1, 0} |

- -11 / -12 are not produced in this mode. -3 / -4: only when DAT_1804e6376 (from a -3 record) is set, not here.
- The DAT_1804e38d3 branch (l.42363-42431: three records P, C and a unit tangent with flag -55 per sample) is the other output format.
  Whether the new engine ever sets 38d3: NOT DECODED.
- **Line index for PC** (asm @18003eaa9-18003eae9): idx = counter + (flags[lc] != 0 ? -1 : +1), where counter is the line counter after
  its post-increment, i.e. **the index into Ulist of the current line's constant**. Entry = p16 + 32 x idx.
  - A clamped last line (counter out of range) gets idx = nU or 0, the end entry.
- A line with fewer than 2 trim hits writes nothing: no point, no -2 (bVar31 = bVar3 = true, l.41867; l.42531 skips the -2).

#### 1.3 Trimmed (kind 10) lines (l.41756-41899 setup; l.41930-42060 / 42446-42476 the walk)

Inputs:
- surf_type kind 10: +0xc0 = number of loops (local_1920); +0xa8 = p_2d* loop points; +0xa4 = total point count.
- The per-loop counts follow the points: local_1838 = +0xa8 + 16 x +0xa4 (l.41593-41596). [The counts' element type is long, from
  hit_polygon's signature.]
- +8..+0x20 = the trimmed surface's uv box.

Per line with constant c:
1. Segment S = (c, Vlist[0]) -> (c, Vlist[nV]) in uv (for dir 1: u = c, v from first to last; l.41759-41785).
2. `hit_polygon(nloops, pts, counts, 1, &S0, &S1, &n, hits)`. The hits are p_2d (u, v), at most 0x100 kept. hit_polygon itself is
   NOT DECODED here (mccore / mcmsurf export); for a quad loop it is the segment-edge intersections.
3. With DAT_1804e6377 && n > 3 && (err || p22): an error. Not taken: err = NULL, p22 = 0.
4. n >= 2: if n is odd and n == 3, then n = 2. Then:
   - `clip_uv_to_minmax(n, hits, box)` (clamp into the kind 10 box);
   - `masort_2d_real_index(hits, n, 2, dir, order)` (sort by the walked coordinate, i.e. hits[k][a]);
   - start hit index h = forward ? 0 : n-1;
   - n odd: m = (hits[order[0]][a] + hits[order[1]][a]) / 2; if `in_polygon(..., (c, m))` == -1, then h ±= 1.
   - The first sample is hits[order[h]][a] (l.41893); local_1984 = 1 ("just entered").
5. The walk. The list counter j runs through Vlist in the line direction.
   - **Entering** (local_1984 / bVar4 set; l.41935-42028): skip Vlist values up to hit[order[h]] + 1e-6 (forward; reverse: down to - 1e-6).
     The sample is the hit itself. Then h++ (forward) / h-- (reverse), and j is stepped back one so the first list value after the hit
     comes next.
   - **Inside** (l.42030-42058): the next value is Vlist[j]. Once it passes hit[order[h]] - 1e-6 (forward; reverse + 1e-6), the hit itself
     is emitted instead, then h steps on and bVar4 = 1 (exit).
     - If h has run past the hits (forward: h >= n; reverse: h < 0): bVar5 = 1, the line ends after this point (-2).
     - Otherwise: the exit point is written, then rewritten with -1, and the walk re-enters at the next hit (step "Entering").
6. So each inside piece is: entry hit, the Vlist values strictly inside, exit hit. With the pieces separated by -1 and the line ended by -2.
   For a simple quad loop that is one piece per line: entry, interior Vlist values, exit, -2.
   - Not handled by this pass: the 1e-6 dedup of a list value next to a hit (the hit test is +-1e-6, so a list value within 1e-6 of a hit
     is replaced by the hit).
   - FUN_1800407a0 / the second hit_polygon run only with local_1934 (Spiral): not taken.

### 2. The join stage FUN_18005b280 (l.61695)

`ok = 1; FUN_180045570(&ok); if ok FUN_180045620(&ok); FUN_180046950(1, 1, &ok) with DAT_1804e3960 = 0`

#### 2.1 FUN_180045570 (l.45548)
DAT_1804bf6c6 = 1:
```
do { FUN_180064f90(&done, &ok); if done: FUN_18003bf50(); } while (ok && !done)
```

#### 2.2 FUN_180064f90 (l.68936-69740, asm f64f90.asm) - one "merge_surfs" pass
1. Rename flowit.tmp -> flowit2.tmp (input I, opened with mode 0x40, read / write) and create a new flowit.tmp (output O).
2. **Seed** (asm @180065251-1800652a8): read pairs until one has D == 0 and A != -1; K = its C. At EOF without one: **done = 1**, and the pass
   only copies (step 6).
3. pos0 = the first pair with C == K (FUN_180064bb0 l.68652: a rewind and scan). Every pair before pos0 is copied to O unchanged.
4. **Loop over the chains of block K**, from pos0 (asm @180065408-1800654a3). A chain = FUN_180066b10 (l.69964): pairs up to and
   including the first flag -2. It stops without a chain at -13 / -100 / EOF (eof = 1: seek back to the chain's start, leave the loop).
   - Assert: a chain has at least 2 points ("merge_surfs", FLOWUTL2.cpp 0x15b5).
   - If the chain's first PC has A == -1 (not banded) or D != 0: it is taken alone (groups = {it}).
   - Otherwise:
     - a. **find_band_lines** FUN_180064640 (l.68430): from the current position to EOF, every chain that contains a pair with
       **(A, B) == the seed's first (A, B) and D == 0** is added as a group (0x30 each: +0 file position, +8 CArray of 0x40 entries
       = point + PC). **The match is by param_connect (A, B), not by distance.**
     - b. FUN_180066d90 (l.70131): rewrites every group's pairs in I with D = 1.
     - c. **write_surfs_prior_to_band** FUN_180067690 (l.70531): for each other group g (1..), take g's block (first pair with C == g's C).
       Every pair with D == 0 from that block's start up to g's position is written to O with **C replaced by K**, and marked D = 1 in I.
       This flushes the lines that come before the band line on the other surfaces, in group order.
     - d. Join, with E = FUN_180047e00(cur_op, tol), the edge tolerance (0.001 for the oracle):
       - Groups whose first and last points are closer than E are removed (zero-length), from the last group back.
       - **Chaining:** for i = 0.. and each unused j > i (l.69220-69395):
         - |last(i) - first(j)| < E: flag(last(i)) = 0 and flag(first(j)) = 0 (the -2 at the junction is cleared); j is moved to i+1.
         - else |last(j) - first(i)| < E: flag(last(j)) = flag(first(i)) = 0; j is moved before i.
         - **So the pieces are put in order end-to-start by 3D distance < E.** The direction of a piece is never reversed: the surfaces'
           line directions must already agree (FUN_180056e50 / the +0x82 signs).
       - **Trim breaks** (l.69398-69480): for each point with flag -1 in a group, look for another group whose first point is within E.
         Its points are spliced in after the -1 point, that flag is set to 0, and the group is emptied. This repeats while the spliced
         piece ends with flag 0. Then the junction flag = 0 if the next point is within E, else -1.
       - The groups' entries are appended to the merged list M (FUN_180054fc0).
   - Flag rewrite on M (l.69507-69525):
     - D = 1, C = K;
     - -11 -> 0;
     - **-12 / -2 -> -1 when not the last entry, -2 for the last.** So an unjoined gap inside the row becomes a -1 break.
   - The cVar5 block (FUN_180045520 true: 4 records per point, the 38d3 format) merges the -55 triples. It does not apply to the
     1-record format.
   - M is written to O (FUN_180046840: equal consecutive points with equal flags are dropped). That is how the junction duplicates
     (end of row piece i = start of piece j, both flag 0) collapse into one point.
   - The pass then seeks to the end of the seed chain and goes on with the next chain of block K.
5. bVar3 = something merged or removed.
6. Tail (asm @1800664a0-180066544): copy every remaining pair with **D == 0** until -100 / EOF, then write **-100** (point (0, 0, 0)).
   - Pairs consumed by the merge (D = 1 in I) are not copied again.
   - The -13 records (PC {-1,-1,-1,0}) are copied through.
7. No merge (bVar3 false): done = 1. Otherwise the old file is deleted and the new flowit.tmp kept (l.69728-69737).
   **Inferred: each call merges block K's band lines with their partners; FUN_180045570 repeats until no banded unprocessed pair is left.**

#### 2.3 FUN_18003bf50 (l.40825) - finalise
flowit -> flowit2; copy pairs to flowit until **-100**:
- -11 -> 0; -12 -> -2; **-13 dropped**; the rest as is (FUN_180046840: with the PC, duplicate test);
- then a (0, 0, 0) -100 pair.

#### 2.4 FUN_180045620 (l.45589) - strip the PC records
flowit -> flowit2; copy every pair as a **point record only** (FUN_180269140 with the duplicate test) until the read fails. The -100 record
is copied too (it is just a point with flag -100).

#### 2.5 flowit.tmp before FUN_180044a10 (after FUN_180046950, a no-op per the post agent)
0x20-byte point records, one stream:
- **rows = merged band lines** in the order of the merge passes. For the seed block K: the lines before the band line of the other surfaces
  (write_surfs_prior_to_band), then K's chains with their band partners chained end-to-start;
- **flags:** 0 = a feed point; **-1 = a break inside a row** (a trim gap or an unjoined piece); **-2 = row end**;
- the stream ends with (0, 0, 0, -100).

The -13 surface ends are gone, and the PC data is gone.

**Zigzag:** nothing in cd50 or in the join reverses a row, so every row runs the same way.
- The NCI's alternating rows must come from FUN_180044a10 / FUN_18003c9d0 (gouge on) or FUN_180046950.
- Inferred: the post agent should check FUN_18003c9d0 for the -2 row handling and the msurf_cutting_method zigzag.

### 3. Oracle check, quick
ref.txt (474 lines): rows along Y at constant X, X stepping in -X. That is consistent with lines at constant u (the shared rows) walked
in v and chained across the 6 surfaces by band key + end-point distance.
- Row direction alternation: not explained here (see 2.5).
- Not checked point by point (needs the surface data).

### 4. NOT DECODED / open
- How A / B / C are assigned (FUN_18005bda0 and the band builders).
- hit_polygon / in_polygon / clip_uv_to_minmax / masort_2d_real_index bodies (helpers; for quad loops the geometry is plain
  segment-edge intersection).
- FUN_180045520's condition (the 4-record format).
- The 38d3 output branch.
- The order of groups beyond the chaining rule (find_band_lines adds them in file order).

---

# Appendix F (decode notes notes_post.md, 2026-12-03; headings demoted)

## Flowline (op 14) post-generation stages - decode notes (2026-12-03)

Source: decomp/mcmsurf_all.c (line numbers "l.N"), Mastercam 2017 mcmsurf.dll. Read-only pass. Anything not read from code is
marked **NOT DECODED** or **inferred (reason)**. Oracle = PROJECTBLEND op 12 (scratchpad fl/ref.txt: idx, motion 0 rapid / 1 feed,
x, y, z, flag).

### 0. Pipeline after the per-surface lines (msurf_flow @18004d4d0, l.51308-51336)

Globals set by msurf_map case 0xe (l.340226-340237): msurf_cutting_method = op+0x1298 (rec 0x1300), DAT_1804e6373 = op+0x12c0
(rec 0x1328 gouge check), DAT_1804e6378 = op+0x12da (rec 0x1342 flags), DAT_1804e637c = op+0x12d8 (rec 0x1340 short),
**DAT_1804e6370 = 1** (constant for op 14, l.340227). DAT_1804e38d3 = 0 for op 14 (set to 1 only for op types 0x2d / 0x6e / 0x70,
bnci_surface l.12108-12114 / l.13317-13323 via FUN_180045920 l.45686).

msurf_flow l.51253-51258: uVar4 = flags & 1, uVar24 = flags & 0xff02. Then (l.51316-51328):
```
if (flags & 1) == 0 : FUN_180045570()            // l.51317  (FUN_18003fe30 loop; not the oracle path)
else                : FUN_180043530(&ok)          // l.51320  oracle: 0x1342 = 1 -> this one
if (rec 0x1340 != 0): FUN_180045e60(rec0x1340,&ok)// l.51323  oracle: 2
FUN_180046950(1, 1, &ok)                          // l.51325  NO-OP for op 14 (see 3)
FUN_180044a10(flags & 0xff02 & 0xff, "<temp>\flowit.tmp", param_4, param_5) // l.51328 oracle: first arg 0
unlink flowit.tmp
```
Single-surface path (FUN_180044c70 l.45419-45431) is the same chain but always FUN_180043530, FUN_180046950(0,0), and
FUN_180044a10(flags & 2, ..).

Stage 2 is FUN_180044830 (l.45125) -> FUN_18007d600 + FUN_180041d90, called by the caller of FUN_180044c70 (not traced here; notes
2.2 step 9).

### 1. Temp point file format (flowit.tmp / flowit2.tmp / flow.tmp)

rd_temp_pt @18025fcc0 (l.400253): record = **0x20 bytes {f64 x, f64 y, f64 z, i16 code, 6 bytes pad}**; EOF = short read.
(FUN_180046840 l.46295 writes an extra 0x20 block after each point; it is used only when DAT_1804e3960 = 1, which only
FUN_180066740 sets (l.69866) - not this path.)

Writer FUN_180269140 @180269140 (l.405317), with GLOBAL "last written" state (DAT_180503368/70/78 xyz, DAT_180503380 code,
DAT_1804e6376 flag; reset by FUN_180229610 l.363465 to 1e38 / -10000):
- **drop** the record if |dx|,|dy|,|dz| < tol (strict, tol_exref) to the last written AND code == last code;
- code 0 written as **-4** when the previous code was -3; code -2 when flag set -> written twice (second copy code -3);
  code -3 sets the flag; anything else clears it. (-3/-4 do not occur on the op 14 path as far as read.)

Codes produced by the line generator FUN_18003cd50 (l.42420-42615):
| code | meaning (as read) | where |
|---|---|---|
| 0 | point | l.42430-42436 |
| -1 | break inside a line (trim gap): duplicate of the last point before the gap | l.42487 / 42491 |
| -2 | end of line (duplicate of the last point) when the line parameter is OUTSIDE param_15 [lo, hi] | l.42535-42541 |
| -12 (0xfff4) | end of line when the line parameter is INSIDE param_15 [lo, hi] | l.42537 |
| -11 (0xfff5) | first point when the line parameter is inside param_14 [lo, hi] (else 0) | l.42592-42598, 42427-42430 |
| -55 (0xffc9) | extra (normal) record after point pairs - only in the DAT_1804e38d3 branch | l.42437 |
| -13 | end of the surface's run (last point) | l.42611 |
| -100 | end of file (written by the join / order stages) | l.44661, 46277 |
param_14 / param_15 come from msurf_flow l.51611-51680: the [min, max] parameter range (±1e-6) of the shared edge with the
previous / next surface of the chain (inferred from the code shape: two neighbour records, iVar27 != -1 / +0xc != -1). So **-11/-12
mark line ends lying on a shared surface edge** (inferred, same reason).

### 2. FUN_180043530 @180043530 (l.44583-44671): strip the surface separators

1. unlink flowit2.tmp; rename flowit.tmp -> flowit2.tmp; open flowit2 (read), flowit (write).
2. Copy every record in order **except code -13** (inner loop writes until a -13 is read; the -13 record is skipped; outer loop
   continues) through FUN_180269140 (so exact duplicates with equal code are dropped).
3. At EOF write the last read point with code **-100**.
Result: one stream, all surfaces' lines in file order, lines still terminated by -2 or -12.

FUN_180045570 (l.45548, the flags-bit-0-clear path): loops FUN_18003fe30 (l.42998, ~280 lines) which rebuilds lines from the -11 /
-12 boundary codes with FUN_1800422b0 (l.43987). Not the oracle path: **NOT DECODED**.

### 3. FUN_180045e60 @180045e60 (l.45898-46292): rec 0x1340 (oracle 2) = reverse the ORDER of the lines

"line" here = records up to and including a **-2** record (only -2 splits; -12 / -11 / -1 stay inside, so a run of lines ending in
-12 is ONE "line" here). File = flowit (renamed to flowit2 as input, flowit output).
- Pass 1 (l.46060-46075): count records per line (incl. the -2), max -> buffer size; count of lines.
- **param 1** (l.46063-46128): lines kept in order, each line written **reversed**: for k = n-1..0 write (P_k, 0); if k == 0 or
  rec[k-1].code == -1 also write (P_k, -1), or (P_k, -2) for k == 0 (i.e. -1 breaks are moved to the right side of the gap).
  (DAT_1804e38d3 branch with -55 triplets: not op 14.)
- **param 2** (local_314 = (param != 2) = 0, l.46147): build a table of the file offsets of every line start (l.46150-46168), then
  walk lines **from last to first** (l.46176-46181) and copy each line **unchanged** (codes kept, l.46196-46210).
- **param other (e.g. 3)**: last to first AND each line reversed (same rule as param 1, l.46211-46231).
- End: write the last read point with code -100 (l.46277).
So the oracle's 0x1340 = 2 only reverses the order of the -2-delimited lines. (Which user choice this is - "start corner" / "step
direction" - is NOT DECODED; set_flow_surf / FUN_180045b20 write it.)

### 4. FUN_180046950 @180046950 (l.46347-47150): no-op for op 14

l.46468-46470: `if (DAT_1804e38d3 == 0) { *ok = 1; }` and the else-block holds all the work; then destructors and return
(l.46652-46654). DAT_1804e38d3 is 0 for op 14 (section 0), so **nothing happens**. The else branch (ops 0x2d / 0x6e / 0x70)
re-orders / joins lines (uses DAT_1804e6370 == 5 spiral, DAT_1804e6377 closed): not read further.
=> The zigzag / one-way handling for op 14 is NOT here; it is in stage 2 (section 7).

### 5. FUN_180044a10 @180044a10 (l.45182-45241): gouge-check dispatch

Decompiled signature lost the doubles. Call sites: msurf_flow (flags, path, param_4, param_5); its own use: param_5 * 2.0 and param_6
(XMM) -> **inferred D = 2R and r** (msurf_flow's caller FUN_180044c70 gets (D/2, op+0x2f0 corner radius), l.197530-197545).
1. unlink flow.tmp; **rename flowit.tmp -> flow.tmp** (l.45205-45214).
2. If levels off (DAT_1805034a2 == 0, true for op 14) AND ((gouge off (rec 0x1328 == 0) AND param_4 < 1) OR DAT_1804e38d3):
   **FUN_18003cba0(D, r, stock)** (l.45216-45218). param_4 = msurf_flow param_5 = local_2ca0 of FUN_180044c70 = the number of list
   entries FUN_180226970 moved to the front (selection flag byte != 0 and bit 1 clear, l.361943-361950); the drive surfaces start at
   that index in msurf_flow (param_6[param_5 + i]) -> **inferred: param_4 = number of CHECK surfaces**.
3. Else (oracle: gouge on): save the active plane, set active plane = the plane of GetActivePlaneID(1) (l.45222-45224), create empty
   flow2.tmp, **FUN_18003c9d0(flags, D, r, stock)** (l.45235).

FUN_18003c9d0 (l.41120): frame copy (DAT_1804e38f0 origin row / 3908 / 3920 with two components negated), FUN_18025dd50 (machine model
reframe/reuse, l.399269 - plumbing per surf_classic3 1.2.4); if it returned a count != 0 and no error: FUN_180266780 (frame), 
**FUN_18007a1b0(r)**, **FUN_180078180(flags, stock, r, D, flat?, frame.., msurf_chord_dev, 0, comp_to_tip, ..)** where
flat? = 1 iff op+0x2e4 in {0xe, 0x10, 0x12} (l.41163-41167; op+0x2e4 meaning NOT DECODED).
FUN_18003cba0 (l.41180, gouge off): only when short/long gap check is on does it run FUN_18025dd50; then FUN_18007a1b0(r) and
**FUN_18007a4b0** (not read: the non-projected path).

#### 5.1 FUN_18007a1b0(r) @18007a1b0 (l.80787): flow.tmp -> msproj.tmp segments
- FUN_180229610 (reset writer state); open_mem flow.tmp; write msproj1.tmp then rename to msproj.tmp.
- Segment reader **FUN_18007d060** (l.82296): p0 = previous p1; read records (memfile reader FUN_18025fd30): code >= 0 -> world_to_view
  (active view = the plane set in step 3) and counts; any code < 0 resets ("need 2 fresh points", no segment bridges a break);
  code -2 additionally sets the "new chain" flag; code < -99 = EOF. Note: -1, -11, -12 (and -4) are negative -> break without new chain.
  -11 is the START point of a line: as a negative code that point itself is NOT used (inferred consequence of l.82337-82350; check
  against FUN_18003cd50 whether the -11 record is a duplicate - NOT CHECKED).
- Each segment -> 0x38 record **{p0 xyz, p1 xyz, i32 -1, u8 1, u8 cont}** with cont = 0 for the first segment after a -2 (or the
  first in file), else 1 (l.80840-80851). **comp_to_tip on -> z += r on both points** (l.80843-80848; undoes the tip comp of
  FUN_18003cd50 l.42280: the projection works on the ball centre, inferred).

#### 5.2 FUN_180067fa0 (l.70900): spatial buckets
Reads msproj.tmp (0x38 recs), XY bbox -> DAT_1804e6750/6760; grid 1x1 if count < 1000 else 10x10 (FUN_18007cf40 assigns cells);
the i32 at +0x30 becomes a per-cell linked list (LIFO), then msproj1.tmp gets 0x48 records in cell order and each msproj record's +0x30
= its byte offset in msproj1. **msproj.tmp keeps the original segment order** (records rewritten in place). Count -> DAT_1804e6504.

#### 5.3 FUN_180078180 @180078180 (l.79735-80785): the gouge check = drop-cutter along each segment over the machine model
Same engine family as Rough Project's FUN_180290fb0 (surf_classic3 1.2.5), older copy:
- requires tmpmm2.tmp (machine model: header line, int count, int first index; l.79968-79975); tool_manager reads the tool.
- tolerances (l.80001-80007): **a60 = 0.9 chord, a68 = (chord - a60)/2, a70 = 0.01 a60, a78 = min(tol, 1e-4 a60)**.
- tool model (l.80020-80060): stock' = max(stock, -r); tube = r + stock' (0 if <= a70); flat = (2 stock' + D)/2 - tube
  (0 if <= a70, then tube = D/2 + stock'); corner subdivision n = ceil(pi / (4 acos(1 - a60/R))) + 1 (l.80047-80071).
  Check surfaces use msurf_chk_offset instead of stock (l.80082-80140, DAT_1805034a1 branch and the per-surface switch l.80430-80500).
- **per machine-model surface** (get_mmsurf loop l.80400-80700): mach_model_surf +0x6a (sStack_33f2) == 1 -> check-surface tool
  (a08 = tube - chk'); else drive (a08 = tube - stock'); +0x6c (sStack_33f0) = kind: 2 -> FUN_18007c660 (mesh), 1 -> FUN_18007b660.
  A kind-1 surface is processed only if its bbox overlaps the segments' bbox (l.80572-80590) AND
  **(op != 14 OR rec 0x1328 set OR it is a check surface)** (l.80591-80592). So: **gouge check on = drop onto the drive surfaces
  too; gouge check off = check surfaces only.**
- FUN_18007b660 (l.81360): tessellates the surface (FUN_180070d60 / FUN_180071770 / FUN_180072a50), offsets the triangle vertices
  (FUN_18007d780), and per triangle **FUN_1800727a0** (l.76361): cull against the current segment's XY window
  (DAT_1804e6730/6738/6740/6748) and the current floor z (DAT_1804e66c8), transform the 3 vertices into the segment frame
  (origin = segment start 6698/66a0/66a8, rotate by cos/sin 66b0/66b8 -> (along, across, z)), then FUN_180072740 (the contact
  solve: NOT READ). Results become profile edges per segment.
- profile = linked list (DAT_1804e65c0) of **0x28-byte edges {f64 a0, z0, a1, z1, i16 type, i16 next}** sorted along the segment;
  FUN_180074370 (l.77177) inserts an edge clipped to [0, L] (L = DAT_1804e66c0 = segment length); the merge rule is **inferred
  upper envelope** (the overlap resolution FUN_180070590 / FUN_18006fe20 not read).
- written to **tmpsurf.tmp**: per segment profile blocks {i16 count, i32 next} + count x **0x18 {f64 along, f64 z, i16 type}**
  (reader l.78998-79032); then header (l.80281-80330): frame 3x0x18 (6510, 6528, 6540), a60, a68/5, a70, a78, D, a08, i16 tool type,
  3 f64 (flat-related: 0x12/0x10/0xe tool types), i32 1, u8 DAT_1804e38d0, u8 DAT_1804e38d1, i32 count, then all MSPROJ 0x38 records
  (copied from MSPROJ.TMP = msproj.tmp, case-insensitive FS); FUN_180229640(-0x38, 4, 0x1f) for op 14 (op 8: 9 / 0x1e), FUN_18022c850.
**What a gouge does to the points: the point is LIFTED** - the final z along each segment is the profile (surface drop) merged with the
segment's own line (see 7.2: FUN_180074370(0, {0, L}, {z0, z1}) inserted at stage 2, l.79045-79053); nothing is skipped or
retracted at this stage. Pieces of the profile become separate moves (type < 8 vs > 7, 0x10 = skipped edge, l.71264-71290; the
exact type meanings NOT DECODED).

### 6. Stage 2: FUN_180044830 (l.45125) -> FUN_18007d600 (l.82518) -> FUN_180041d90 (l.43857)
- FUN_180044830: absolute depths -> top = max(min, max depth), bottom = min (l.45139-45149); FUN_18007d600(levels=DAT_1805034a2 (0 for
  op 14), posz, negz, plunge, inc, top, bottom, zdist): stores them (DAT_1804e657f = levels flag), step = (top - bottom)/n with
  st = max(zdist, 2 a60, tol, 1e-10) (l.82534-82568). Levels off -> unused.
- FUN_180041d90: with the plane save/restore: **FUN_18007abe0(nc, comp_to_tip, err)** (l.43892) = links into cut.tmp; then the frame
  = active view rotated 90 deg (l.43897-43945), and (not ops 0x2d/0x6e/0x70) if FUN_180140630() > 0: FUN_180227b60, exact model
  FUN_180226c30(0x15c, chord, r, D) + **FUN_180290fb0(2, stock, tool type, r)** (gouge check of the gap / link moves, as op 7
  l.206493-206518); then FUN_18022f700(1, nc, **0xc** for op 14 else 0xd) and **FUN_180136670(nc)** (the NCI writer, l.203958:
  NOT DECODED here; per surf_classic3 12.4 it re-opens cut / msproj and writes gr_lin_mill / gr_arc_mill).

### 7. FUN_18007abe0 @18007abe0 (l.81092-81344) and FUN_180076030 @180076030 (l.78350-79225): order, zigzag, links

#### 7.1 FUN_18007abe0
- FUN_18025d6d0(2) opens tmpsurf; reads the header back (a60, a68/5 -> DAT_1804e6560, a70, a78, a08...).
- **max short gap** (l.81150-81193), when msurf_use_short_gap_pct (op+0x1220 = rec 0x1288): for op 14 c = op+0x12a8 (rec 0x1310),
  s = op+0x12b0 (rec 0x1318 stepover), h = op+0x12b8 (rec 0x1320 scallop); if c == 0 and h < R (R = op+0x2e8 / 2):
  **s = 2 sqrt((D - h) h)**; msurf_max_short_gap = pct (op+0x1230, rec 0x1298) x s. (pct unit as stored: NOT CHECKED here.)
  Else msurf_max_short_gap = op+0x1228 (rec 0x1290) from msurf_map l.340022. Short-gap type msurf_short_gap = (op+0x1238 % 100) % 10
  (l.340025-340027).
- local_204 == 1 (written by FUN_180078180): MSPROJ records -> msprox.tmp (read handle); flow.tmp re-opened for WRITE (output);
  FUN_180141e20(1, a08, frame) (cut.tmp / msproj stream); levels off -> **FUN_180076030(nc, reverse = 0, msurf_cutting_method,
  DAT_1804e38d0 == 0)** once (l.81262-81264); levels on: per level L (top -> bottom, step, 0.4 step slack) with the one-way
  second pass (l.81266-81292). FUN_180140600 closes.

#### 7.2 FUN_180076030 (oracle: reverse 0, method 0 zigzag, spiral/closed flags 0)
- local_2c6 = 1 iff (op 14 and rec 0x1328) or (op 8 and op+0x1390) (l.78519-78523): the "gouge" flag passed down to FUN_180068690.
- Segments are walked **in file order** (index 0 .. count-1, l.78530-78533 with param_2 = 0).
- **chain** = segment i plus every following segment whose `cont` byte (+0x35) != 0 (l.78586-78601); i.e. a chain = one -2-delimited
  line of flow.tmp (with -1 / -11 / -12 breaks inside).
- per chain: cumulative 3D length / normalised parameter (spiral only, l.78638-78690).
- **direction (zigzag only: method == 0 and not the first chain)** (l.78704-78755): P = end of the previous output; d1 = |P - chain
  start|, d2 = |P - chain end| (3D). Reverse the chain (walk from its last segment backwards, take p1 as start) iff
  `(|d2 - d1| <= 2 a60 and previous chain NOT reversed) or (|d2 - d1| > 2 a60 and d2 < d1)`; remember "reversed".
  So: nearest end wins; if both ends are (within 1.8 chord) equally far, alternate. One-way (method 1): never reversed here.
  The first chain is never reversed (local_2cf = 1 until the first output).
- per segment of the chain (l.78830-79100): read its profile from tmpsurf (linked blocks via +0x30, l.78995-79032, FUN_18006ffb0),
  insert the segment's own line FUN_180074370(0, {0, L}, {z0, z1}) (l.79030-79038), FUN_180067df0 / FUN_180067f60 by
  FUN_180067a50 type; reversed chains reverse the edge list (FUN_18039d280, l.79067-79069); then **FUN_180068690** writes it.
- after all chains: FUN_180140820 (l.79211-79212): final retract (FUN_180142de0 to clearance when on, else retract) + marker 0x12.

#### 7.3 FUN_180068690 @180068690 (l.71189-71851): one segment's profile -> moves (z limits off, levels off)
Edges with type < 8 next to a type > 7 edge and shorter than nc_tol become type 8 (l.71255-71290). Walk the edges (FUN_180069860
groups); edges of type 0x10 are skipped; consecutive edges whose ends differ by <= 100 a70 in (along, z) merge into one straight
piece (l.71360-71470). For each piece start S (3D via FUN_18007d200), with prev = last output point (in_stack_40):
1. **first move of the op** (local_2cf): clear first/gap flags, rate = plunge rate, **FUN_1801408c0** = approach (FUN_180142330(0, ..)
   with the clearance plane when op+0x111 on, else retract plane op+0x121/0x120/0x118) (l.71590-71598; l.209663).
2. **first piece of a chain** (local_2bc = 1 set per chain, l.78771): **FUN_180140d80(S, dir, prevdir, a70, feed, max short gap,
   msurf_short_gap)** (LAB_1800695c3, l.71532-71537) - no corner trim.
3. other pieces: t = max(a78, min(max short gap, 10 a60)) (l.71539-71548); XY |S - prev| > t -> (gouge flag: FUN_180140950) then
   FUN_180140d80; else (gouge flag: FUN_180140950) and, if 3D |S - prev| > a70, **feed FUN_180141720(1,1, prev, S, feed)**.
4. feed to the piece end: FUN_180141720(1, 1, prev, E, feed) (l.71607-71613).
- When DAT_1804e6634 == 2 (FUN_180067a50 type of the segment) the second half (l.71700-71851) writes the segment as one piece
  from its (z-limit-clamped) end z values with the same rules 1-4 (FUN_180140d80 l.71789, FUN_1801408c0 l.71822).
- **FUN_180140950** (l.209679, the op-14-gouge-only corner trim): if |dir_prev . dir_new| <= 0.99985, intersect the last written
  cut.tmp move (0x48 record before the current file position) with the new piece line S + t dir (t in [0, piece length]); if both
  closest points lie inside both segments, are <= 2 chord apart, and the intersection is >= 0.1 chord from the last move's start and
  from the new piece end: **replace the last move's end AND the new start by the intersection** (rewrites that record).
- **FUN_180140d80** (l.209786): extends both ends by FUN_1801300f0() along the directions, d = XY distance; **type 4 or d > max short
  gap -> FUN_180142de0 (retract: plane = retract op+0x118 unless retract off and clearance on -> clearance op+0x108) then
  FUN_180142330(1, ..) (approach)**; else marker 0x15, short-gap type 0 -> tag 0x10005, 1 -> 0x10006, 2 -> FUN_180143630 (smooth),
  else 0x10008 (10 / 11 / 13 remapped to 0 / 1 / 3, l.209880-209890); FUN_1801417c0 pieces; marker 0x16. The tags' geometry is built
  later (FUN_180136670): NOT DECODED (blend.md / surf_rough 8 say the same).
The approach / retract geometry FUN_180142330 / FUN_180142de0 (feed plane incremental, rapid to the plane) is shared with Parallel
(surf_rough.md 8, audit_2026-11-09_highspeed_surface2.md l.27/79).

### 8. Oracle check (PROJECTBLEND op 12, ref.txt)
| observed | explained by |
|---|---|
| start rapid (0, 0.4958, 5.0) then (.., 0.2369) = start + 0.25, feed down | FUN_1801408c0 approach (clearance on -> 5.0, feed plane 0.25 incremental) |
| 6 runs; between runs: retract to end + 0.25, rapid to 2.0, traverse, down to start + 0.25, feed | FUN_180140d80 long gap (XY > max short gap) -> FUN_180142de0 retract plane 2.0 + FUN_180142330 |
| end: rapid to z = end + 0.25 then 5.0 | FUN_180140820 final retract to clearance |
| zigzag rows joined by one straight feed at row ends (e.g. (0,3.99474) -> (-0.04016,3.99474)) | chain start link FUN_180140d80 short gap (XY < max short gap), direction by the nearest-end rule 7.2 |
| inside a row across a surface boundary, one point at the crossing (e.g. row X=-0.0295: (2.16872, 0.13806), idx 89) | FUN_180140950 corner trim (gouge flag on) on a non-first piece of a chain: the computed intersection of the two lines is (2.16878, 0.13808) at X=0 (my arithmetic on idx 9-13) |
| two-step at a boundary: (2.17009, .13831) -> (2.16790, .13831) -> (2.16790, .13790) (idx 10-12, also 428-430) | **inferred**: a chain START link (no trim, rule 2) with a short-gap type that moves XY first at the higher z then down (type 0x10005/0x10006 geometry NOT DECODED) |
| z lifted only where the tool would gouge | 5.3: drop onto drive+check surfaces merged with the line (upper envelope inferred) |
| the X=0 rows of surfaces 4/5/6 are cut twice (idx 2-37, 42-44, 49-63) and rows run continuously across all 6 surfaces | **NOT EXPLAINED by these stages**: all of them keep the flow.tmp line order (only rec 0x1340 = 2 reverses it, and per-chain direction flips). The interleaving of surfaces row by row and the duplicated edge rows must already be in flowit.tmp (msurf_flow's per-surface loop / FUN_18003cd50 with the -11 / -12 windows) or be done by FUN_180136670 (not read). |
| tiny moves like (2.51933,.29486) -> (2.51901,.29466), (3.40575) -> (3.40736) | consistent with chain-start short-gap links between adjacent surfaces' line ends (overlap / gap of the edge rows); not verified numerically |

### 9. NOT DECODED / open
- FUN_180072740 (triangle contact), FUN_18007c660 (mesh), FUN_180074370's overlap rule, FUN_180067a50 / FUN_180067df0 types.
- FUN_1801300f0 (the end-extension distance in FUN_180140d80), the short-gap tag geometry, FUN_180142330 / FUN_180142de0 details
  (see the Parallel port viewer/cam3d_srough.c and the hst link notes).
- FUN_180136670 (NCI writer) - whether it reorders; FUN_180290fb0(2) on the link moves.
- FUN_18003fe30 / FUN_1800422b0 (flags bit 0 clear join), FUN_18003cba0's FUN_18007a4b0 (gouge off).
- which UI choice 0x1340 = 1 / 2 / 3 is.

---

# Appendix G (decode notes notes_post2.md, 2026-12-03; headings demoted)

## Flowline op 14 post stages, part 2: projection slice, envelope, short-gap link, NCI writer (2026-12-03)

Source decomp/mcmsurf_all.c (l.N). Labels: NOT DECODED / inferred (reason). Continues notes_post.md.
**Correction to notes_post.md 5.3:** the "gouge check" is not a drop-cutter: it is a vertical-plane SLICE of the
tool-centre offset of the tessellated surfaces (below), merged as an upper envelope with the segment's own line.

### 1. The projection (FUN_18007b660 per kind-1 model surface) - what a port must do

#### 1.1 The tessellation
- Triangles come from the machine model buffer: setup_mach_model_buffer / fill_mach_model_buffer (mccore; l.81481-81487,
  81564-81567): per batch local_3d8 = vertex points (0x18 each), local_3e0 = vertex unit normals, local_3b8 = triangle index
  triples, local_3f4 = triangle count, local_3e4 = vertex count. These are the mccore make_surf_model grids (surf_classic3 12.9:
  point + unit normal per grid / loop point, cells -> triangles). The model is built by build_machine_model(0x15c,
  msurf_chord_dev, r, D, 0, 0, 0, kind 1, stock, chk, ..) in FUN_18012a310 (l.197413; op 14 takes the sVar9 = 1 arm,
  l.197403); per 12.9 FUN_180229ba0 uses **tol = 0.9 x chord** for make_surf_model. That this exact call builds op 14's tmpmm2 is
  inferred (FUN_18012a310 is the shared classic setup; FUN_18003c9d0's FUN_18025dd50 then reuses / re-frames it).
  The points are on the surface (12.9: re-evaluated point + normal); the offset is applied here (1.2).
- FUN_180070d60 / FUN_180071770 (l.81521-81524, args = segment index range, model +0x3c) handle the surface's boundary edges /
  corners (tmpedg1.tmp is written there; FUN_180070bc0 l.81828 consumes it per segment). **NOT READ** (edge tubes / corner
  spheres of the offset are the expected content - inferred from the file names tmpedg / tmpcrn of 12.9).
- FUN_180072a50 (l.76422) is called per triangle only in the first pass (l.81527-81535) and only acts for tool types 0x12 and 0xe
  (prism of the triangle offset by +-(flat + ..) -> FUN_1800738b0(8, ..)); for other tool types it does nothing. Whether the ball
  tool of the oracle has type 0x12/0xe: NOT CHECKED (the flat radius is 0 for a ball anyway).

#### 1.2 Vertex offset FUN_18007d780 (l.82581-82660), per vertex P with unit normal N
1. if DAT_1804e657d (set for DRIVE surfaces, l.80520 branch "local_35e4"; 0 for check surfaces): P += s * 2.01 chord * N with
   s = +1 when DAT_1804e6614 == 2, else -1 (DAT_1804e65e0 = msurf_chord_dev * 2.01, l.80025).
2. if DAT_1804e6614 > 0: N = -N when (6614 == 2 or N.z < 0); and N = -N again when 6614 == 4.
3. if tube flag (DAT_1804e657a): P += tube * N (tube = DAT_1804e6580 = r + stock', or r + chk' for check surfaces).
4. if flat flag (DAT_1804e657b): P += flat * unit(N.x, N.y, 0) (DAT_1804e6588 = flat radius; components below a70 ignored).
DAT_1804e6614 for a drive surface (l.81487-81496): 2 when (flags arg param_1 XOR ent +0x6e bit 2 "normal reversed") else 0
(oracle: param_1 = 0, so 0 unless the surface is reversed). Net for a drive surface: **P' = P + (tube - 2.01 chord) * N_toolside
(+ flat * N_xy)**: the drive surface is offset by the tool radius MINUS 2.01 x chord, so its own slice lies ~2 chord below the
flowline and lifts the tool only where it would gouge by more than ~2 chord (inferred effect; the arithmetic is read).
Check surfaces (6614 == 1 from setup_mach_model_buffer): every triangle is offset up to three times (l.81664-81815): if not all 3
vertex normals have N.z <= -1e-5: 6614 = 0 (as given); if not all N.z >= 1e-5: 6614 = 2 (flipped); if both: 6614 = 4 and then the
plain offset again - i.e. both sides of a check surface are used when its normals straddle horizontal.

#### 1.3 The slice FUN_1800727a0 (l.76361) -> FUN_180072740 (l.76335) -> FUN_1800723a0 (l.76157)
- Cull: the offset triangle must overlap the current segment's XY box (DAT_1804e6730..6748) and reach z >= DAT_1804e66c8.
- Transform the 3 vertices into the segment frame: origin = segment start (6698, 66a0, 66a8), rotation (cos 66b0, sin 66b8):
  **c = (dx cos - dy sin)** (the across-coordinate, stored first), **a = (dy cos + dx sin)** (along), z' = z - z_start
  (l.76396-76412).
- FUN_1800723a0: intersect the triangle with the plane c = 0: for each edge whose |c| difference >= a70, the sign change of c
  gives a point (a, z) by linear interpolation (l.76186-76215). 2 crossings -> return 2. Else vertices with |c| < a70 are taken as
  on-plane points (a vertex lying in the plane, an edge lying in the plane: the two extreme a are kept, l.76225-76330).
- FUN_180072740: when 2 points: **FUN_180074370(DAT_1804e65dc, {a0, a1}, {z0, z1})** - one profile edge of type 8 (65dc = 8 set
  at l.81480 for kind-1 surfaces).
So per segment: the profile = the cross-section of the triangulated tool-centre offset along the segment's vertical plane. For a
ball this is the exact centre locus up to the tessellation / vertex-normal offset approximation.

#### 1.4 The envelope FUN_180074370 (l.77177-77673) + FUN_180070590 (l.75002) + FUN_18006fe20 (l.74747)
- Edge list: DAT_1804e65c0 array of 0x28 {f64 a0, z0, a1, z1, i16 type, i16 next}, head DAT_1804e65c8, free list DAT_1804e65d0
  (count DAT_1804e65d4). FUN_180070590 = take a free record, fill it, link it between param_6 and param_7.
- FUN_180074370(type, a[2], z[2]): order the edge by a; clip it to [0, L] (L = DAT_1804e66c0 the segment length) with linear z
  (l.77215-77250). In stage 1 (DAT_1804e657e = 1) a surface edge lying within a78 of the segment's own line (byte +0x40 == 1) is
  snapped to it (l.77252-77266). Then walk the list (l.77300-77660): for each overlap with an existing edge E it computes both
  lines at the overlap ends (z_new, z_E), the crossing a* = a_s + len * (z_E - z_new)/(..) (l.77462-77464) and keeps, piece by
  piece, **the higher line**: the lower parts are cut (E's ends rewritten, new pieces inserted by FUN_180070590); equal within a78
  -> the type rule at l.77600-77612 decides ((type & 0xfff7) == 0 = own line / plain surface types). **So it is a piecewise-linear
  upper envelope** with tolerance a78 and splits at the crossings (structure read; every branch of the 17 cases was not traced).
- FUN_18006fe20: flush the segment's list in order to tmpedg2.tmp (0x28 records, then a type-0x12 terminator, then the i32 offset
  of the previous block), keep the offset in the segment's msproj1 record +0x38; no merging, no point reduction.
- Stage 2 (FUN_180076030 l.79030-79038, DAT_1804e657e = 0): the stored profile is re-read and **the segment's own line {0, L} x
  {z0, z1} is inserted with type 0** -> final profile = upper envelope of {own line, surface slices}.
**Port answer: yes - z(along) = max(own flowline segment, slice of every overlapping (drive offset by tube - 2.01 chord, check offset
by r + chk') triangle), as a piecewise-linear envelope; the output points are the envelope breakpoints.** Not decoded: the boundary
edge / corner contributions (FUN_180070d60 / FUN_180071770 / FUN_180070bc0) and the mesh kind FUN_18007c660.

### 2. The short-gap link (oracle: rec 0x12a0 = 51 -> msurf_short_gap = 1)

#### 2.1 FUN_180140d80 (l.209786-209964) for type 1
- e = FUN_1801300f0() (l.200544): op 14 -> **op+0x12f0** (record 0x1358; meaning for op 14 NOT DECODED), 0 when < tol.
  The previous end is moved FORWARD by e along the previous direction and the next start BACK by e along its direction
  (l.209839-209842: local_118 = last written point + e*dirPrev, local_130 = nextStart - e*dirNext), each passed through FUN_18013fe70 (not
  read). XY distance d between the two processed points.
- d > max short gap (or type 4) -> retract / approach (notes_post 7.3). Else: marker **0x15** (l.209870); gap check flag = msurf_short_gapchk
  (op+0x123a) except types 0/1/3 with d < 0.01 a70 (l.209874); kinds: uVar8 = 5 with gap check else 1.
  If e > 0: marker 0x10018 + FUN_1801417c0(kind, prevEnd -> extended point) (l.209893-209899) - the extension move.
  FUN_180140370(a70, A, B) (l.209505): for op 14 (not 0xb follow-boundary) just stores A, B and mode 2; FUN_180141460 (l.209982)
  then yields exactly ONE piece A -> B (first call: mode 2 -> piece (A, B), state = -1; second call returns 0).
  Type 1 -> marker **0x10006** + FUN_1801417c0(kind 1 or 5, 1, A, B, feed) (l.209925-209930). Then the mirrored extension (0x10018,
  extended point -> nextStart) when e > 0, marker **0x16** (l.209956).
- The oracle shows no extension pieces, so e = 0 for it (inferred from the NCI).

#### 2.2 cut.tmp format (FUN_1801417c0 l.210116; FUN_180141720 l.210101)
Stream DAT_1804e8d98: i32 marker, then (marker >> 16) records of 0x48 bytes **{f64 from[3], f64 to[3], f64 feed, i32 gap index,
i16 motion (param_2, 1 = feed), i16 param_6, i16 param_7}**. Feed moves: marker 0x10009 (case 9, count 1). Kinds 2 / 3 / 5 (gap
checked) also append {from, to, i32 -1, u8 1 (kind 3) / 3 (kind 5) / 0, u8 0} to the gap file DAT_1804e8db8 (gap index = its file
position, DAT_1804e8ea0 counts them; FUN_180140630 returns that count -> FUN_180290fb0(2) gouge-checks them in FUN_180041d90),
unless both ends are above DAT_1804e8ec8 - tol (then kind 1).

#### 2.3 FUN_180136670 (l.203958-206225) handling
Loop (l.204489-204502): read i32 marker; **switch on its low short, count = high short**:
- 0x15 (l.205756): NCI marker -7 (bnci_wr_marker(0xfffffff9)) unless already in a link (cVar26); 0x16 (l.205769): sets local_b95
  and falls to the common tail (l.206140) - the link end.
- 5 (0x10005, l.204725): for each record: if gap-checked (index != -1) FUN_180293a50 + FUN_180292d50 (the checked version) ;
  then **FUN_180136160(0, from, to)**.
- **6 (0x10006, l.204778): index == -1 -> FUN_180136160(1, from, to)** ("broken"); gap-checked -> FUN_180293a50,
  FUN_180293d80(from, to) (not read), FUN_180136160(0, ..).
- 8 (0x10008): FUN_180293180 / FUN_180290d10 + FUN_180293720 loop (follow surface; not read). 9 (0x10009): plain feed records
  -> FUN_180136160(0, ..). Before the first move of 5/6/7/8/9/10 after a link, NCI marker -6 (0xfffffffa).
- **FUN_180136160(mode, from, to, motion, feed, .., plunge feed, ..)** (l.203835-203956): from / to are rotated by the frame rows
  into world; when comp_to_tip or mode 1 they go to the active view: **mode 1 sets both z to max(z_from, z_to)** (l.203889-203892);
  **comp_to_tip subtracts param_13 (r) from both z** (l.203893-203896; cut.tmp holds the ball centre, notes_post 5.1); back to
  world. Then: if `from` differs from the last NCI point (DAT_1804e8e68..78) by more than tol, write a move to `from`
  (FUN_18012ea90 -> gr_lin_mill; rate: param_5, or param_7 (plunge) when the XY step < tol and the z drop > tol (+ op+0x2b8 when
  op+0x2d2), l.203913-203933; motion 0 -> rapid colour); then write the move to `to` if it differs by more than tol (l.203937-203953).
**Broken link = A -> (A.xy, zmax) -> (B.xy, zmax), then the next piece starts at B (its first FUN_180136160 writes (B.xy, zB)).**
Oracle idx 10-12: A = (2.17009, 0.13831), B = (2.16790, 0.13790): zmax = 0.13831 = zA so the first move is skipped (< tol), then
(2.16790, 0.13831), then (2.16790, 0.13790). **Exact match.** This is the same rule as the ported Blend short gap
(viewer/cam3d_blend.c l.383-386: "up first when the next start is higher, else across then down").

### 3. Approach / retract heights
FUN_180142330 (l.210517) -> **FUN_180142420**; FUN_180142de0 (l.210817) -> **FUN_180142ee0** (after FUN_18012f560). These are the two
functions viewer/cam3d_blend.c `blend_gap_planes` (l.253-268) ports (its comment cites FUN_180142420 l.210545-210720 and
FUN_180142ee0, and the plane choice of FUN_180140d80 l.209853). **Same functions, same port applies.** Extra inputs of the wrappers:
op+0x570 / +0x5c0 / +0x572 (a point taken into a view: NOT DECODED) and FUN_18012fee0(1 / 0) (l.~200450): when op+0x11e8 is set,
for op 14 op+0x12c8 / op+0x12d0 (records 0x1330 / 0x1338, meaning NOT DECODED, probably entry / exit values) - the oracle shows a
plain feed-down, so these are off / zero there (inferred from the NCI). First approach FUN_1801408c0: plane = clearance op+0x108
when on (op+0x111), else retract (op+0x121 / 0x118). Final FUN_180140820: same plane choice, retract.

### 4. Point reduction
- FUN_180136670 does **no filtering**: every cut.tmp record becomes at most two gr_lin_mill calls; moves shorter than tol to the
  last NCI point are skipped (FUN_180136160). gr_lin_mill (mccore) not read - whether it filters: NOT DECODED.
- Upstream: FUN_180269140 drops exact duplicates; FUN_180068690 skips a link whose 3D gap <= a70 and treats edges shorter than
  nc_tol next to surface edges as type 8 (notes_post 7.3); FUN_18006fe20 / FUN_180074370 do not merge collinear edges.
- So the along-row points are the envelope breakpoints, which on unlifted rows are the flowline points of flowit.tmp: **the
  ~0.22 spacing comes from the line generator's along step**, not from a filter (inferred by elimination: no reducing step found
  between flowit.tmp and the NCI besides the unread gr_lin_mill).

### 5. NOT DECODED / open
FUN_180070d60 / FUN_180071770 / FUN_180070bc0 (edges / corners), FUN_18007c660 (mesh), FUN_18013fe70 (link end processing),
FUN_180293d80 / FUN_180293a50 (gap-checked links), the 0x10008 follow-surface link, gr_lin_mill filtering, op+0x12f0 / op+0x12c8 /
op+0x12d0 / op+0x11e8 meanings for op 14.

---

# Appendix H (decode notes notes_topo2.md, 2026-12-03: param_connect A / B / C, write_surfs_prior_to_band, the edge map; headings demoted)

## Flowline new engine: param_connect A/B/C, the edge map, write_surfs_prior_to_band, oracle file order - decode 2026-12-03

Line numbers = decomp/mcmsurf_all.c. Builds on notes_band.md / notes_join.md. Order of work as asked: (3) first, then (2). (1) FUN_180056ef0
NOT read (time).

### 0. Correction to notes_band.md
band_element (0x28) = {+0 surface, +8 boundary on that surface, +0x10 connection index on that boundary (the twin c'), **+0x18 PARENT
element index** (the element it was propagated from; FUN_18005bda0 l.62325 local_260 = band count - 1 at entry, stored l.62739),
+0x20 byte flag}. Not "zone index". FUN_18005d1f0 (l.63123-63135) uses it: source surface = band[band[j].+0x18].surface.

### 1. param_connect A / B / C / D (the 0x20 PC record in flowit.tmp = +0x190 entry bytes +8..+0x27)
| source of the +0x190 entry | A (+8) | B (+0x10 int) | C (+0x18) | D |
|---|---|---|---|---|
| creator rows: FUN_180059360 / FUN_180059580 -> FUN_180059ba0 (l.60478-60502) | zone.band (+8 of the CZoneBreak) | line number (1.. ascending in parameter; FUN_180059580 renumbers l.60271-60283) | the surface index (param_3 of 59ba0) | 0 |
| rows propagated across a band: FUN_18005d1f0 (l.63271-63307) | copied from the source break (same band) | copied (same line number) | **overwritten with band[j].surface = the target surface** (l.63306) | 0 |
| unbanded zone rows: FUN_180059010 -> FUN_180059360 with zone.band == -1 | -1 | line number in that zone | the surface | 0 |
| **zone end fillers** FUN_1800597c0 l.60394-60456: lo / hi added when no copied break is within 1e-6 | **-1** | **-1** | **-1** (FUN_180064d50 default, l.68743) | 0 |
After the near-duplicate pass (FUN_180059010 l.59966-60053): of two entries closer than min(0.001, 0.9 x smallest zone step) the one with
A == -1 is dropped; if both banded / both not, +0x84 == 1 drops the earlier, else the later (l.59992-60008, 60036-60048).
So **A = band, B = line within the band, C = the surface the line lies on, except end fillers (A = B = C = -1)**.

### 2. Edge map (how a parameter on A becomes a parameter on B) - PropagateSurfBreaks / PropagateZoneBreakArray
1. **FUN_180061f10 @180061f10 (l.66989-67103)** (ctx, A, boundary, connection c, p, &uv): d = (A.dir == 0) ? v : u component.
   Requires c.box.min_d - 1e-6 <= p <= c.box.max_d + 1e-6. Walks c's flow_edge2 run from +0x18 to +0x20 (step -1 when c.+0x78, wrapping
   modulo the boundary's edge count); first edge whose uv box (+0x80..+0x98) contains p (closed, no tolerance): if |p - uv0_d| <= 1e-6
   -> uv0 exactly; else **linear interpolation along the edge's uv segment**: t = (p - uv0_d) / (uv1_d - uv0_d), uv = uv0 + t (uv1 - uv0)
   (l.67073-67086). Returns 0 when no edge contains p.
2. **FUN_180062e60 @180062e60 (l.67543)**: eval_surf(A, uv) -> xyz.
3. **FUN_1800627a0 @1800627a0 (l.67283-67454) = UVFromXYZOnSharedBoundary** (ctx, B, boundary, c', xyz, &uv): over c' 's edge run, the
   edges whose 3D box contains xyz within E (FUN_180066ad0, E = FUN_180047e00) and whose 3D segment P0->P1 has the orthogonal foot inside
   [0, len] (1e-6 snapping) -> the nearest one (distance to the foot). None: the edge with the nearest end point (P0 or P1). Then
   **FUN_1800621d0 @1800621d0 (l.67107-67279) = UVFromXYZOnEdge**: s0 = |foot - P0| / len along the 3D segment; iterate (<= 1000, secant)
   on s with uv(s) = uv0 + s (uv1 - uv0), eval_surf(B, uv(s)) and its distance from P0 until that distance matches |foot - P0| within
   tol / 1000 (or two iterates within tol); uv = uv0 + s (uv1 - uv0). Assert 0x706 on failure.
   **Formula:** p_B = d-component of the point on B's matching edge whose 3D arc distance from that edge's P0 equals the arc distance of
   A(p) from it, per flow_edge2 segment (piecewise linear in uv between edge vertices).
4. **Reversal:** none explicit. The map is geometric; if B's parameter runs the other way along the shared edge, the mapped values
   descend and FUN_18005d1f0 re-sorts the target zone's breaks (qsort LAB_180067210, l.63317-63319) - the line numbers (B) travel with the
   points, so on B the line numbers then descend with the parameter. PropagateSurfBreaks maps only the zone ends the same way (l.62511-62591)
   and sets step_B from the division count (notes_band 1).
For the oracle (shared iso-v edges, u = 0 at x = -w on both sides) the map is u -> u up to edge-polyline chord error (inferred).

### 3. write_surfs_prior_to_band FUN_180067690 @180067690 (l.70531-70666) and the merge pass it belongs to
(I = flowit2.tmp read/write, O = new flowit.tmp; merge_surfs = FUN_180064f90 l.68936-69736.)
- K = groups[0].entries[0].C (the seed chain's C, l.70594).
- For each group g = 1 .. n-1 (in find_band_lines order = file order after the seed):
  pos = FUN_180064bb0(I, g.entries[0].C) = **the first pair in the whole file with C == g's C** (rewind + scan, l.68652-68689);
  read pairs from pos while position < g.position: **each pair with D == 0** is rewritten in I with D = 1 (FUN_180229610 resets the
  writer's duplicate-point memory before each write) and written to O **with C replaced by K** (l.70628-70651). Pairs with D = 1 are skipped.
  -> the lines of g's surface that precede g's band line and are not consumed yet go to O **before** the merged band line.
  Fillers (C = -1) are never the "block start" of any surface, so a surface whose first line is a filler starts its block at line 2.
- find_band_lines FUN_180064640 (l.68430-68513) searches only **after** the seed chain (current position to EOF): a chain is taken
  if any of its pairs has (A, B) == seed's first pair (A, B) and D == 0; group position = the start of that chain (position after the
  previous pair whose flag is not 0 / -1). Partners earlier in the file than the seed are never found.
- Seed (l.69082-69088): the first pair in the file with D == 0 and A != -1; K = its C; pos0 = first pair with C == K; pairs before pos0
  are copied to O verbatim (any D, l.69103-69111). The pass then reads K's chains from pos0 until -13 / -100 / EOF. A chain whose first PC
  has A == -1 or D != 0 is written as it is (l.69141-69144); a banded D == 0 chain gets find_band_lines -> FUN_180066d90 (marks all group
  pairs D = 1 in I, l.70131-70213) -> write_surfs_prior_to_band -> join -> M written to O with D = 1, C = K.
- Join (l.69200-69366, exact): for i = 0.. ; for each j > i not used:
  `if count(i) >= 1 and |first(j) - last(i)| < E`: used[j] = 1, flag(last(i)) = flag(first(j)) = 0, j moved to i+1 (if not already
  there; when moved, the j loop for this i stops). `else if |last(j) - first(i)| < E`: used[j] = 1, flags cleared, j moved to position i,
  and i is re-examined (the j loop restarts from the new i). Pieces are never reversed. Group 0 (the seed) is never marked used.
- Tail (l.69704-69716): every remaining pair with D == 0 to O, then -100. Pass repeats (FUN_180045570) until no seed.

### 4. Oracle prediction (TP order 983, 984, 985, 1131, 1134, 982)
Inputs used:
- Processing order: FUN_180067260 votes only through connections with c.7a == (A.dir == 0) (notes_new 3). With dir = 1 all six shared
  edges are iso-v (c.7a = 1), so every vote is 0 and the insertion sort leaves the order = **TP order: 983, 984, 985, 1131, 1134, 982**
  (inferred from the vote rule; FUN_180056ef0's connection list not read).
- flowit.tmp blocks in that order; per block the lines from u = 1 (x = 0, row 0) down to u = 0 (row 10) (flags[0] = (+0x84 == 1) = 0 for
  the seed sign -1, l.41611-41680), each line ending -2, the block ending -13.
- One band family on all six (notes_band 4: a band crosses every connection of every surface it reaches, so the lowest-numbered band of
  the finest step reaches all six) -> rows 1..9 carry the same (A, B) on all six.
- **1131 rows 0 and 10 are fillers (A = B = C = -1).** Inferred from the NCI: if they carried C = 1131, write_surfs_prior_to_band would
  flush 1131 row 0 into O before merged row 1 (the first pair with C == 1131 would be row 0); the NCI cuts them last. A filler is what
  FUN_1800597c0 adds when the band's mapped breaks stop short of 1131's u range by > 1e-6 (trimmed surface; the connection to 982 is
  a trim edge).
Simulation (pass 1, K = 983, seed 983 row 0):
| O order | from |
|---|---|
| row 0 of 982, 983, 984, 985, 1134, joined (982 prepended by the last(j) -> first(i) rule) | merged group of 983 row 0 |
| rows 1..9 joined over 1131, 982, 983, 984, 985, 1134 | merged groups of 983 rows 1..9 |
| row 10 of 982..985 (+1134 if not zero-length) | merged group of 983 row 10 |
| 1131 row 0, 1131 row 10 (+ -13s, -100) | tail (D == 0) |
Pass 2 finds no seed. Stage 2 (notes_post) then gives: row 0 forward, rows 1..9 zigzag (row 1 reversed from (0, 3.995)), row 10, 1131 row 0
reversed, 1131 row 10 forward - **this matches ref.txt runs 1, 3 (from idx 64), 4, 5, 6 and their directions.**

**Not reproduced:** ref.txt idx 42-44 (984 row 0 again, reversed) and idx 49-63 (985 + 1134 row 0 again) between merged row 0 and row 1.
Under the decoded code the only way to put lines of 984 / 985 / 1134 between M(row 0) and M(row 1) is write_surfs_prior_to_band while
983 row 1 is processed: it flushes every D == 0 pair of g's surface from its first C == g pair up to g's row-1 chain. The duplicates are
exactly 984, 985, 1134 (not 982: its block start is row 0, consumed; not 1131: filler) - so the observation fits **a second, unconsumed
line at u ~= 1 on 984, 985 and 1134** (D == 0, C = own surface, (A, B) different from 983 row 0's), placed before their row 1. Which
+0x190 entries make that line is NOT DECODED: the near-duplicate pass (sec. 1) would drop an entry within min(0.001, 0.9 step) of
another, and x is 0.00000 for both copies, so the two u values would have to come from different band_zones that are not adjacent
in the list, or from FUN_18003cd50's line loop (the first / clamped line, notes_join 1.1). Check: dump the oracle's +0x190 lists of
984 / 985 / 1134 (or flowit.tmp before the join) to settle it.
Alternative also consistent with the pattern: rows 0 of 982 and 983 carry one key and rows 0 of 984 / 985 / 1134 another, with stage 2
linking the pieces - ruled out because each of 984 / 985 / 1134 row 0 is still cut twice.

### 5. NOT DECODED
FUN_180056ef0 (which pairs get connections, edge-match tolerance, the +0x10 key) - not read. FUN_180066ad0 (3D box test, assumed
box +- E). The cause of the three duplicated row-0 pieces (sec. 4). FUN_180067260 not re-read (vote rule taken from notes_new).

# Appendix I (decode notes notes_conn.md, 2026-12-03: the surface topology FUN_180056ef0 and friends; headings demoted)

## Flowline new engine: surface topology (boundaries, connections, orientation, order) - decode 2026-12-03

Line numbers = decomp/mcmsurf_all.c. asm = objdump of ~/mastercam-re/files/mcmsurf.dll (f63620.asm, fcb60.asm in this folder).
E = FUN_180047e00(cur_op, tol) (the edge tolerance; 0.001 for the oracle per notes_join 2.2).

### 1. Boundaries: FUN_180063620 @180063620 (l.67853-68255), called from SetFlowSurfs l.64826 as (CFlowSurf+0x58, ent, E, 0)
Args: p1 = CArray<CBoundary>, p2 = ent, p3 = chord tolerance (= E), p4 = angle in degrees (0; converted to radians l.67957).

#### 1.1 Untrimmed surface (ent+0x68 kind != 10; l.68231-68253, asm @1800636c0-1800637e0)
One CBoundary: +0 = 0, +2 = 1 (outer). Four parameter edges, appended in this order by FUN_180062ec0(bnd+0x58, ent, 2, &n, tol,
reverse, which, fixed, range) (stack args from asm @180063703-1800637d8; surf box at ent+0x68+8.. read as [+8, +0x10, +0x18, +0x20]):
| code | which (p7) | fixed | walked range | reverse (p6) |
|---|---|---|---|---|
| 1 | 1 (v fixed) | surf+0x18 | surf+8 .. surf+0x10 | no |
| 2 | 0 (u fixed) | surf+0x10 | surf+0x18 .. surf+0x20 | no |
| 4 | 1 (v fixed) | surf+0x20 | surf+8 .. surf+0x10 | yes |
| 8 | 0 (u fixed) | surf+8 | surf+0x18 .. surf+0x20 | yes |
p7 = 1 stores `fixed` in uv[1] (l.67621-67627; uv[0] is eval_surf's u argument, l.67673), so the surf box layout is
**{umin, umax, vmin, vmax}** (inferred from that usage). The loop is therefore
**(umin,vmin) -> (umax,vmin) -> (umax,vmax) -> (umin,vmax) -> (umin,vmin)**: counter-clockwise in (u, v).
FUN_180062ec0 @180062ec0 (l.67563-...): walks the free parameter with a curvature-based step (curv(); step from
sqrt((2/k - tol) tol) l.67774-67778), halving while calc_chord_ht > 1.05 tol (l.67701-67711), dropping a point within tol (op tol, 3D)
of the previous one (l.67713-67727); the points (3D + uv) become consecutive flow_edge2 (FUN_180066c10, below). Not read in full:
the step's lower / upper clamps (rest of the function after l.67780) - NOT DECODED.

#### 1.2 Trimmed surface (kind 10; l.67949-68229)
**One CBoundary per trim loop** (count trim+0x28 = ent+0x128): +0 = loop index, +2 = (loop == find_outer_bndno) (outer flag).
Loop points: the trim's uv polyline (ent+0x110, per-loop start / count at ent+0x10c.. l.67961, 67980-67983), walked in stored order,
closing back to the first point (l.67987-67996, local_2b78 == count).
Per point: 3D = eval_surf(uv); code = check_edge(surf, uv, xyz) (nonzero when the point lies on an edge of the base surface).
- Two consecutive points on the same base edge (code & previous code > 0): the piece is built with FUN_180062ec0 (the iso-parameter
  walker of 1.1; codes 1 / 4 -> v fixed, else u fixed, l.68059-68097) between the two uv values.
- Otherwise: skip if within op tol (3D) of the previous point; if the previous two and this one are colinear (check_colinear) replace the
  last point; else bisect in uv until the 3D midpoint of the chord is within 0.8 x E of the surface (l.68125-68174).
- The current polyline is flushed into flow_edge2s (FUN_180066c10) when the turn angle between consecutive chords exceeds p4 (0 -> every
  turn, l.68025-68037), when CSplineNodeMgr max points is reached, or at a base-edge point (l.68190-68202), and at the loop end.

#### 1.3 flow_edge2 (0xa0) and boxes
FUN_180066c10 @180066c10 (l.70033-70127): n points -> n-1 edges, edge k = {+0 P0 = pt[k], +0x18 P1 = pt[k+1], +0x30 uv0 = uv[k],
+0x40 uv1 = uv[k+1]}. SetFlowSurfs l.64856-64881: edge +0x50/+0x68 = 3D min / max of P0, P1; +0x80/+0x90 = uv min / max;
CBoundary +8/+0x20 3D box, +0x38/+0x48 uv box = union of its edges; CFlowSurf +8/+0x20 3D box, +0x38/+0x48 uv box = union of its
boundaries ({umin, vmin} at +0x38, {umax, vmax} at +0x48).
**CBoundary +3 = loop is clockwise in uv**: FUN_18005ecc0 @18005ecc0 (l.64735, called per boundary l.64828-64833) sums the signed
turning angles between consecutive edge uv directions; +3 = 1 when the sum < -1e-6. Untrimmed (1.1) -> +3 = 0.

### 2. Connections: FUN_180056ef0 @180056ef0 (l.58311-58849) for surfaces i < j (called from FUN_180056e50 for every pair)
Helpers:
- **FUN_180067950 @180067950 (l.70670)** box overlap: boxes {min xyz, max xyz}, true when they overlap after growing by t on every axis.
- **FUN_180064c90 @180064c90 (l.68693)** edge tolerance: t_e = half the 3D box diagonal if every box side <= 2E and that is >= 1e-8,
  else E. (Tiny edges get a smaller tolerance.)
- **FUN_1800641e0 @1800641e0 (l.68259-68426)** segment overlap test (S1 = P0P1, S2 = Q0Q1, t): for each end point X of one segment
  against the other segment's line: s = (X - base) . dir (unit), accepted when -t <= s <= len + t and |X - (base + s dir)| < t; bits:
  **0x100 P0 on S2, 0x200 P1 on S2, 0x400 Q0 on S1, 0x800 Q1 on S1**; low byte = number of ends on; **0x1000 = directions opposite**
  (d1 . d2 < 0). Returns 0 if exactly 2 ends are on and both at an end of the other segment (s snapped to 0 or len), or 3 and 3
  (touching only at a vertex). "Overlap" = (result & 0xff) >= 2.

Algorithm (per surface pair, l.58428-58843):
```
if !overlap(Si.box3d, Sj.box3d, E): no connection (l.58429)
for bi in Si.boundaries (last to first), bj in Sj.boundaries (last to first):
  if !overlap(bi.box3d, bj.box3d, E) continue                    (l.58457; args dropped in the decompile - inferred)
  markA[bi.nedges] = markB[bj.nedges] = 0  (ctx+0x78 / ctx+0xa0, 0xc each: +0 bits, +4 reversed byte, +8 key)
  key = -1
  for a in bi.edges (0..):
    if markA[a].bits == 0x300 (fully matched) or !overlap(a.box, Sj.box3d, E) continue
    ta = t_e(a)
    for b in bj.edges (0..):
      if markB[b].bits == 0xc00 or !overlap(b.box, Si.box3d, E) or !overlap(a.box, b.box) continue
      r = FUN_1800641e0(a, b, min(ta, t_e(b)));  if (r & 0xff) < 2 continue
      // back up to the start of the shared run (l.58576-58760): repeat
      //   a-1 (wrapping to the last edge) while it overlaps the current b (same tests);
      //   b+1 (wrapping) while it overlaps the current a when r has 0x1000 (opposite), the same-direction branch is the mirror
      //   (b-1) - elided in the decompile at l.58669-58674, NOT checked in asm
      // until neither end moves
      key += 1
      FUN_18005b480(ctx, r, i, bi, a_start, j, bj, b_start, key, E)       (l.58774)
      break                                                     (back to the next a)
  FUN_180053540(ctx, bi, j, bj, markA, 0x300)   -> bi.connections += runs (l.58791)
  FUN_180053540(ctx, bj, i, bi, markB, 0xc00)   -> bj.connections += runs (l.58792)
  if any markA / markB entry still != 0: post_warning(0x1c0), return false (l.58795-58835)  // a partial overlap that was not a full run
```
**FUN_18005b480 @18005b480 (l.61811-62196)** walks the run forward from (a_start, b_start): b steps +1 (same direction) or -1 (r & 0x1000);
markA[a] |= r & 0x300, markB[b] |= r & 0xc00, markB[b].reversed = (r & 0x1000) != 0, both keys = key. Next a when 0x200 (a's P1 lies
on b), next b when 0x800 (same) / 0x400 (opposite); re-test with FUN_1800641e0 and stop when < 2 ends or neither of those bits.
At the run's ends, an edge only partly covered is **split** (FUN_1800550f0 @1800550f0, not read: called with the other edge's end point
and the bit 0x100 / 0x200 / 0x400 / 0x800, l.62005-62098; inferred: it inserts a vertex at that point so the run is whole edges).
**FUN_180053540 @180053540 (l.55443-55731)** turns marks into surf_connect_data: find an edge with bits == full; extend to the maximal
cyclic run of edges with bits == full and the same key (backwards across index 0 too); start s, end e; reversed = mark[s].+4;
**+0x18 / +0x20 = (s, e), swapped to (e, s) when reversed** (walked with step -1 then), +0x78 = reversed; +0x00 = the other surface,
+0x08 = the other boundary, **+0x10 = key** (the counter of the (bi, bj) pair: 0, 1, ... in discovery order; the twin on bj gets the same
key); 3D / uv boxes = union over the run (l.55671-55688); then
`d = uv_end - uv_start` with uv_start = edge(+0x18).uv0 and uv_end = edge(+0x20).uv1 (uv1 / uv0 swapped when reversed, l.55618-55627);
**+0x7a = (|dv| <= |du|)**; n = (-du, dv) negated once for CBoundary+3 != 0, once for CBoundary+2 == 0, once for reversed;
**+0x7c = (7a ? n[0] : n[1]) > 0 ? +1 : -1**; **+0x7e = (7a ? du : dv) < 0 ? -1 : +1** (l.55630-55664). The marks of the run are cleared.
(This replaces the earlier attribution of these fields to FUN_18005d8e0.)

So: **two surfaces are connected wherever a boundary polyline of one overlaps a boundary polyline of the other in 3D within E** (end
points within t of the other segment, t = E except for tiny edges), one surf_connect_data per maximal overlapping run per boundary
pair, on both sides, with a shared key.

### 3. Orientation flood FUN_18005cb60 @18005cb60 - re-checked against asm (fcb60.asm @18005cca0-18005d048): the notes_new rules hold
```
FUN_18005b1b0(ctx, A)      // first; sec. 4.2
for every connection c of every boundary of A (last to first):
  B = c.+0; on B.boundaries[c.+8] find c' (last to first) with c'.+0 == A and c'.+0x10 == c.+0x10   // asm @18005cd99-18005cda4
  none, or c'.7a == -1: error 3
  Bdir = (c.7a == c'.7a) ? A.dir : (A.dir == 0)                                                   // @18005cdef-18005ce4e
  if A.dir == c.7a:                                                                                // @18005ce70
     B82 = (c.7c == A.82) ? -c'.7c : c'.7c                                                         // @18005ce92-18005ceb1
     B84 = (c.7e == c'.7e) ? A.84 : -A.84                                                          // @18005ceb5-18005cf08, cf93
  else:
     B82 = (c.7e == A.82) ? c'.7e : -c'.7e                                                         // @18005cf20-18005cf44
     B84 = (c.7c == c'.7c) ? -A.84 : A.84                                                          // @18005cf48-18005cf9a
  if B.dir == -1: B.dir, B.82, B.84 = Bdir, B82, B84; err = FUN_18005cb60(ctx, B) (recursion, B in edx)   // @18005cfbd-18005d040
  elif (B.dir, B.82, B.84) != (Bdir, B82, B84): error 1                                             // @18005d06f-18005d0b9
recursion depth > n: error 4
```
Seed (FUN_180062d00, notes_new 3): every surface still at dir -1 in list order: dir = F & 1, .82 = (G & 1) ? -1 : 1, .84 = (G & 2) ? -1 : 1.

### 4. Processing order
#### 4.1 FUN_180067260 @180067260 (l.70337-70443) comparator cmp(a, b)
```
sa = sum over connections c of a (all boundaries) with c.+0 == b and c.7a == (a.dir == 0) of (a.84 == c.7c ? -1 : +1)
sb = the same over b's connections to a, with b.84 / b.dir
return sb > sa ? -1 : sb < sa ? +1 : 0
```
#### 4.2 FUN_18005b1b0 @18005b1b0 (l.61656-61691): for every boundary / connection of A, FUN_180055800 @180055800 (l.57164-...)
Walks the connection's edge run (step +-1 by +0x78) and looks at the sign of the uv delta of each edge in **u when A.dir != 0, v when
A.dir == 0** (l.57283, 57306-57327; deltas within 1e-6 ignored). No sign change -> nothing (return 1). At the first sign change the
connection is **split**: its +0x18 moves to the turning edge (l.57357), a second connection is made for the rest with key = (largest key
of A's connections to the same neighbour) + 1 (l.57389-57391), and the twin on B is found (same neighbour / boundary / key, l.57450) and
split at the matching 3D point (vertex within E, else FUN_1800562f0 inserts one, l.57538) - the rest of FUN_180055800 (after l.57590) not
read. **Effect: every connection becomes monotonic in A's row parameter** (u for dir 1).
#### 4.3 FUN_1800674d0 (l.70450-70527) insertion sort of order = 0..n-1
```
for i = 0 .. n-1:
  for j = i+1 .. n-1 with !marked[j]:
    r = cmp(order[j], order[i])
    r == -1: marked[j] = 1; move order[j] (and its mark) to position i; restart at the same i (j loop ends)
    r == +1: marked[j] = 1; if j != i+1: move it to i+1 and restart at the same i; else continue with j+1
```
Only connections whose 7a == (dir == 0) vote, i.e. edges that run along the row parameter's other direction: for dir 1 (rows at constant
u) these are the edges with |dv| > |du| (iso-u sides), which the stepping crosses. Iso-v shared edges (the oracle's) never vote.

### 5. Port recipe (C, on uv boxes + plm_trim_loops)
```
E = edge tolerance (FUN_180047e00); chord = E
// boundaries
for each surface S:
  if untrimmed: loop = [walk v=vmin, u: umin->umax] [u=umax, v: vmin->vmax] [v=vmax, u: umax->umin] [u=umin, v: vmax->vmin]
                (each walked with a chord-tolerance step; vertices = (xyz, uv)); outer = 1
  else for each trim loop L (stored order, closed): vertices = refined uv polyline (bisect until the 3D chord midpoint is within 0.8 E of
                the surface; drop points within tol; colinear merge; base-edge stretches walked as iso-parameter edges); outer = (L is the outer)
  edges = consecutive vertex pairs {P0, P1, uv0, uv1}; boxes
  cw = (sum of signed uv turning angles < -1e-6)
// connections (i < j), edge-run overlap in 3D
for each boundary pair (bi of i, bj of j) with overlapping boxes (+E):
  key = 0
  for each not-yet-matched edge a of bi, each not-yet-matched edge b of bj with box overlap:
    if seg_overlap(a, b, t = min(t_e(a), t_e(b))) has >= 2 end hits (and is not a vertex touch):
       back up a (and b, the other way if opposite) to the run start; walk forward marking pairs, splitting partial end edges at the
       other's end point; record run on bi: (start, end) [, reversed], and the twin run on bj with reversed = (directions opposite)
       key++
  partial (unfinished) marks -> fail like warning 0x1c0
  connection fields on each side: neighbour, neighbour boundary, key, (s, e) (swapped if reversed), reversed, boxes,
    du, dv = uv(e end) - uv(s start); 7a = |dv| <= |du|; n = (-du, dv) * (cw ? -1 : 1) * (outer ? 1 : -1) * (reversed ? -1 : 1);
    7c = sign+(7a ? n.u : n.v) (0 -> -1); 7e = (7a ? du : dv) < 0 ? -1 : +1
// orientation: seeds in list order (dir = F&1, 82 = G&1 ? -1 : 1, 84 = G&2 ? -1 : 1), flood with sec. 3 (split non-monotonic
//   connections first, 4.2), errors 1/3/4 -> warnings 0x1bc..0x1bf
// processing order: sec. 4.3 with cmp 4.1
```
Uv conventions used throughout: uv[0] = u (eval_surf's first parameter), uv[1] = v; surf box read as {umin, umax, vmin, vmax} (1.1);
CFlowSurf / CBoundary uv boxes as {umin, vmin} / {umax, vmax}; "dir" 1 = rows at constant u (lines walk v).
For the oracle (inferred from the rules, not run): every shared edge is an iso-v run, 7a = 1 on both sides, Bdir = A.dir = 1; the B82 / B84
signs come from 7c / 7e of each side through the sec. 3 rules (first branch, since A.dir == c.7a == 1), so FL-1's "every surface takes the
seed's signs" is a special case - compute them from the connection fields rather than assume it (not evaluated for the oracle here).

### 6. NOT DECODED
FUN_1800550f0 (edge split), the same-direction back-up branch in FUN_180056ef0 (l.58669-58674 elided), FUN_180062ec0's step clamps,
check_edge's codes (assumed 1/2/4/8 = the edges of 1.1), FUN_180055800 after l.57590 and FUN_1800562f0, the CBoundary box test's
arguments at l.58457 (dropped by the decompile).

# Appendix J (decode notes notes_fl3.md, 2026-12-03: FL-3: the gouge check slice / envelope; headings demoted)

## Op 14 gouge check (record 0x1328): what a port needs (FL-3) - decode 2026-12-03

Source: decomp/mcmsurf_all.c, cited as l.N plus the address. Read-only. "NOT DECODED" means I did not read it. "inferred (..)" means
it is not read directly from the code, and the reason is given. This file supersedes notes_post.md 5.3 and corrects or extends
notes_post2.md 1.

### 0. Tolerances (FUN_180078180 @180078180, l.80001-80007). c = param_9 = msurf_chord_dev (notes_post2)

| name | global | value |
|---|---|---|
| T | DAT_1804e6558 | 0.9 c (the tessellation step, also the probe length of 5.1) |
| G | DAT_1804e6560 | (c - T) / 2 = 0.05 c |
| P | DAT_1804e6568 | 0.01 T = 0.009 c (plane / box / normal tolerance) |
| E | DAT_1804e6570 | min(tol, 1e-4 T) (envelope equality tolerance) |
| K | DAT_1804e65e0 | 2.01 c (msurf_chord_dev * 2.01, l.80025, set when the segment file opens) |

### 1. The machine model op 14 slices

**Call chain.** All of this is read except the step marked "inferred".
1. FUN_1800135a0 @1800135a0 (l.13212). After ValidateGlobalCurOp it calls FUN_18012a310 (l.13346).
2. FUN_18012a310 @18012a310 (l.197252).
   - Its msurf_use_emm == 0 branch (l.197295) applies to op 14. msurf_use_emm is cleared for op 0xe at l.11979: op 0xe is in the mask
     0x1f80000079e0 (l.11981), and none of the emm_* exceptions at l.12000-12030 names 0xe. The only way it stays set is the stock / tool
     condition at l.12001-12008.
   - ms_tp_type is not 0xf / 0x6b / 9 / 10 / 0x83, so the else arm runs (l.197355-197361): dVar10 = op+0x2f0 (corner radius r) and
     dVar1 = op+0x2e8 (diameter D).
   - sVar9 = 1 (l.197403).
   - bVar2 is false for a ball, which reaches **build_machine_model(0x15c, msurf_chord_dev, r, D, 0, 0, 0, 1,
     stock_to_leave, msurf_chk_offset, ...)** (l.197413).
3. build_machine_model @180220d90 (l.358190) passes everything on to FUN_180229ba0(.., param_5 = chord, param_6 = r, param_7 = D,
   param_9 = 0, param_13 = stock, param_14 = chk, param_3 = param_4 = 0).
4. FUN_180229ba0 @180229ba0 (l.363765).
   - **tol = param_5 * 0.9 = 0.9 c** (l.364101). **Confirmed.**
   - The surfaces come from tp_get_all(op) (l.364185) and are kept when the entry type is 4 with +0x18 == 0x100 (l.364193-364194).
   - These are **the operation's own drive and check surfaces**. The +0x66 flag (local_7fa2 = uVar29, l.364552) is the check-surface bit,
     (bStack_7e9d & 4) (l.364199). The other bits used are bit 0x20 (skip) and param_19 masks. The exact meaning of each bit is
     inferred (the variable names): drive = 0, check = 1.
   - **Per surface** (l.364553-364557, 364680-364706):
     - **The model kind.** param_4 = 0, so local_824c = 0 and the kind is +0x68 = 1. The exception is a surface where
       check_for_ridge(ent, 5.0) is true: that one gets kind 2 (l.364684-364685).
     - **The make_surf_model call for kind 1** (l.364700):
       `make_surf_model(.., d = r + (check ? chk : stock), h = D/2 - r, param_9 = 0, .., tol = 0.9 c, ..)`.
       By surf_classic3.md 12.9, d and h only shape the steps: they are counted on the offset surface. The stored vertices are surface
       points plus unit normals (12.9 item 4).
     - **The make_surf_model call for a ridge surface** (l.364690): `make_surf_model(.., 0, 0, 0, .., tol = 0.45 c, ..)`.
5. **Inferred:** that FUN_180078180 reads this model through setup_mach_model_buffer / fill_mach_model_buffer (l.81481, l.81523). Reason:
   it is the only machine-model build on the classic setup path. FUN_18003c9d0 -> FUN_18025dd50 -> FUN_18007a1b0 -> FUN_180078180 is
   reached later, from FUN_180044a10 (notes_post2).

**Surfaces that are sliced** (l.80591-80613):
- op != 14, or record 0x1328 (op+0x12c0) set, or the surface is a check surface (sVar11 == 1).
- In every case the model surface's box must overlap the segments' box (bVar13, l.80575-80589).
- Kind 2 goes to FUN_18007c660 (l.80597); kind 1 goes to FUN_18007b660 (l.80613).
- **With the gouge check off, op 14 slices only its check surfaces.** With it on, it slices every drive surface, its own included.

**What to port.** The triangles of plm_model (viewer/mcpartline_mesh.c) at tol 0.9 c, for every drive surface, from points and normals.
For ridged surfaces (check_for_ridge, 12.9 NOT DECODED), the kind 2 model at 0.45 c goes through FUN_18007c660, which slices 6-vertex
prisms (l.82180-82185). NOT DECODED.

### 2. The vertex offset FUN_18007d780 @18007d780 (l.82581-82660), exactly

Inputs: P (the model vertex), N (the unit normal). The side value s6614 is DAT_1804e6614.

```
if (D657d)                      // drive surfaces: set at l.80495 per drive group, cleared at l.80441 for check surfaces
    P += (s6614 == 2 ? +K : -K) * N            // N not yet flipped (l.82587-82596)
if (s6614 > 0) {
    if (s6614 == 2 || N.z < 0) N = -N          // l.82598-82604
    if (s6614 == 4) N = -N                     // l.82605-82611
}
if (D657a) P += tube * N                       // DAT_1804e6580 (l.82612-82618)
if (D657b) {                                   // DAT_1804e6588 = flat (l.82619-82645)
    nx = |N.x| > P_ ? N.x : 0;  ny = |N.y| > P_ ? N.y : 0   // P_ = DAT_1804e6568 = 0.009 c
    if (nx or ny nonzero) P.xy += flat * (nx, ny) / |(nx, ny)|
}
```

**Drive surface.** The side comes from FUN_18007b660 l.81494-81500:

    s6614 = ((param_1 XOR (ent+0x6e bit 2)) ? 2 : 0)

Net offset: **P + (tube - 2.01 c) * sN**, where sN = N for s6614 = 0 and -N for s6614 = 2.

param_1 is the caller's side argument (FUN_18007b660(local_35cf, ..), l.80613). Where local_35cf comes from is NOT DECODED. Inferred
(name and use): it is "the tool is on the normal side".

**Check surfaces.** s6614 = 1, set by setup_mach_model_buffer.
- For each triangle the vertex normals' z are counted (l.81662-81680): neg = number of N.z <= -1e-5, pos = number of N.z >= 1e-5.
- neg < 3: the triangle is sliced with s6614 = 0 (no flip) (l.81681-81710).
- pos < 3: it is sliced with s6614 = 2 (flipped) (l.81711-81743).
- Both: it is also sliced with s6614 = 4 and with s6614 = 1 (l.81744-81806). Under 1 each vertex is flipped when N.z < 0, so the
  normal points up.
- D657d = 0, so there is no K term.
- tube = r' + check stock. flat as below.

**tube and flat** (l.80032-80056; drive values l.80504-80507):
- tube = r + stock', clamped to 0 if <= P_.
- flat = (2 stock' + D) / 2 - tube, clamped to 0 if <= P_. If flat is clamped, tube = (2 stock' + D) / 2.
- D657a = tube > P_; D657b = flat > P_.
- **For a ball, flat = 0, so D657b = 0.**
- stock' = max(stock, -r) (notes_post2). The exact uVar35..40 to r / stock mapping is inferred from notes_post2. I did not re-read it.

**Arc counts** (l.80057-80075):
- DAT_1804e6610 = ceil(pi / (4 acos(1 - T / (flat + tube)))) + 1, when T < flat + tube.
- DAT_1804e660c is the same for the other radius.
- Inferred (name / use): these are the polygon counts per quarter for the edge / corner arcs of 4.4.

### 3. The slice: FUN_1800727a0 / FUN_180072740 / FUN_1800723a0

**The segment frame**, FUN_18007e570 @18007e570 (l.83224) for the stored segment and FUN_18007e390 (l.83140) for a given one:
- Origin (x0, y0) = p0.xy. z is **absolute** (DAT_1804e66a8 = 0).
- L = |p1.xy - p0.xy| (DAT_1804e66c0).
- cs = dy / L (66b0), sn = dx / L (66b8: sign of dx, magnitude sqrt(1 - cs^2)).
- Cull box = the segment's xy min/max +- P_ (6730..6748). Floor zf = min(z0, z1) - P_ (66c8).

**FUN_1800727a0** @1800727a0 (l.76361-76420), per triangle (v0, v1, v2) after the offset:
- Skip the triangle if all three x < xmin, all > xmax, the same for y, or all z < zf.
- Otherwise map each vertex: c = (x - x0) cs - (y - y0) sn (signed distance from the plane), a = (x - x0) sn + (y - y0) cs (along),
  z' = z.
- Then FUN_180072740 (l.76335): if FUN_1800723a0 returns 2, call FUN_180074370(type = DAT_1804e65dc = 8 (l.81480), (a0, a1),
  (z0, z1)).

**FUN_1800723a0** @1800723a0 (l.76157-76333), on the three edges (0,1), (1,2), (2,0):
- An edge with |c_i - c_j| >= P_:
  - c_i <= 0 < c_j: a crossing at t = -c_i / (c_j - c_i). (a, z) is interpolated from i toward j.
  - c_i >= 0 > c_j: a crossing interpolated from j.
  - An edge can give two crossings only in degenerate cases.
- Two crossings: return 2.
- Otherwise, if min c > P_ or max c < -P_: return the count (no segment).
- Otherwise, the vertices with |c| < P_ are "on the plane":
  - v0 on the plane goes to slot 0.
  - v1 on the plane: if v0 is too, the two are put in slot order by a, smaller first; else v1 goes to slot 0 (count 1).
  - v2 on the plane: with count 1 it goes to slot 1 (count 2). With count 2 it widens [slot0, slot1] when its a lies outside.
  - If the on-plane count is not 2, return it (l.76286-76290 / 76293-76296).
- A single crossing (uVar11 == 1) together with two on-plane points widens the interval to include the crossing (l.76313-76331).

**Result.** The segment's vertical plane cuts every offset triangle. The cut is a 2D segment (a, z) in that plane, and it goes into the
envelope as type 8.

### 4. The envelope (the per-segment edge list)

#### 4.1 Storage

- **Edge record** (0x28 bytes): {f64 a0, z0, a1, z1; i16 type; i16 next}.
- **The pool** is DAT_1804e65c0 (edge_fit(0x28) entries, count DAT_1804e65bc, l.81251).
- **List pointers**: head DAT_1804e65c8, tail DAT_1804e65cc, free list DAT_1804e65d0, free count DAT_1804e65d4. Overflow is
  DAT_1804e65d8 = 2.
- **The list is sorted by a and its pieces do not overlap.**
- **FUN_180070590** @180070590 (l.75002), insert(type, a0, z0, a1, z1, prev, next): links a free node between prev and next.
  - prev = -1 makes it the head; next = -1 makes it the tail.
  - With no free node it sets overflow = 2 and **drops the piece**.
- **FUN_18006f9e0** @18006f9e0 (l.74580), unlink(prev, cur): moves cur to the free list and fixes the head and tail.
- **FUN_18006fe20** @18006fe20 (l.74747), flush. Called when the free count is < 4 (DAT_1804e6578 = 1) or at the end of a model chunk.
  - Writes the list to tmpedg2 (DAT_1804e6460) as 0x28 records, then a terminator record with type 0x12, then the i32 previous block
    offset taken from seg+0x38.
  - Sets seg+0x38 = this block's offset. The blocks form a chain per segment.
  - Resets the list (FUN_1800751d0) unless overflow is set.

#### 4.2 FUN_180074370 @180074370 (l.77177-77673): insert(type, (a0, a1), (z0, z1)) as an upper envelope

1. **Order and clip** (l.77187-77266).
   - Swap the ends so a0 <= a1.
   - If a1 > 0 and a0 < L, clip to [0, L], interpolating z: a0 < 0 gives a0 = 0, and a1 > L gives a1 = L.
   - Otherwise the piece is kept unclipped; inferred (it falls outside and is dropped by step 3).
2. **Stage-1 drop** (l.77267-77291).
   - Applies when D657e is set (stage 1, l.80024; cleared for stage 2 at l.81248), seg+0x40 == 1, and a0 < a1.
   - (local_f0, L) = normalize(z_p0 - z_p1, L) by FUN_18005b2e0. Inferred: a unit normal of the segment's own line in (a, z).
   - If both ends satisfy (z - z_p0) * nL + nz * a <= E, the piece is collapsed (a0 = a1). In words: both ends are on or below the
     segment's own line (within E). This step is read; that the formula is that signed height is inferred.
   - Then, if a1 - a0 <= 1e-12, return (l.77292-77294).
   - **So in stage 1 a slice that is not above the line is discarded before it is inserted.**
3. **Make room** (l.77296-77306). If D6578 is set and the free count is <= 3, flush (4.1). With the free count < 4 and no overflow,
   overflow = 2.
4. **Append fast path** (l.77310-77326). If the tail exists and tail.a1 <= new.a0, the piece is appended after the tail (when a0 < a1).
5. **Walk** (joined_r0x00018007460d, l.77328 onward), over cur = head... while cur != -1 and the free count > 3.
   - o = cur, [o0, o1], z (oz0, oz1); n = [n0, n1], (nz0, nz1).
   - **n1 <= o0**: insert n before cur, then stop (l.77336-77347, LAB_18007469a).
   - **o1 <= n0**: move on (LAB_1800746c2).
   - **Overlap.** Let w0 = max(n0, o0) and w1 = min(n1, o1).
     - Interpolate new at w0 and w1 to get nzA and nzB. When n1 - n0 <= E it uses the end values (l.77363-77367).
     - Interpolate old at w0 and w1 to get ozA and ozB, with the same rule (l.77370-77381).
     - d0 = ozA - nzA (local_res20). d1 = ozB - nzB.
   - **The winner on [w0, w1]:**
     - |d0| <= E and |d1| <= E (coincident; l.77627-77642), decided by type. Class X = type & 0xfff7 == 0, i.e. the line (0) or a
       triangle slice (8).
       - Old is X and new is not: old wins.
       - Old is not X and new is X: new wins.
       - Same class: old wins when (n1 - n0) < (o1 - o0); otherwise new wins.
     - |d0| <= E only: new wins iff nzB >= ozB (l.77385-77388).
     - |d1| <= E only: new wins iff ozA <= nzA (l.77390-77391).
     - Old above at both ends: old wins. New above at both ends: new wins (l.77412-77413).
     - **Crossing.** a* = w0 + (w1 - w0) d0 / ((nzB - nzA) - (ozB - ozA)), and z* is the new line at a*. If w1 - w0 <= E, a* is the
       midpoint and z* = max(nzA, ozA) (l.77414-77424).
       - If ozA < nzA, new wins on [w0, a*] and old on [a*, w1].
       - Otherwise old wins on [w0, a*] and new on [a*, w1].
   - **Node surgery** (l.77425-77665):
     - The parts of old outside the new winner's range are kept. One is re-inserted as a node of old's type (FUN_180070590(old.type,
       ...)); the other is kept by editing cur's a0 / z0 or a1 / z1 in place.
     - The new winner's parts are inserted with the caller's type.
     - The part of new to the right of w1 carries on to the next cur as the new (n0, nz0) = (w1, nzB) or (a*, z*).
     - An old node that is fully covered is unlinked (FUN_18006f9e0, LAB_180074cfd).
     - **Every branch only does this.** I followed each label: 1800749ba / 1800749c7 / 180074a07 old wins; 180074a3d / 180074a8a /
       180074a91 new wins; 180074caa / 180074c6b / 180074bd6 / 180074e3a / 180074ec0 / 180074f08 the crossing split.
     - I found no branch that leaves an overlap or keeps a lower piece. Neighbours are **not** coalesced: one straight run can be
       stored as several pieces.
6. **The rest of new** goes after the last node once the walk ends (l.77330-77336, LAB_180074779; when a0 < a1 and the free count > 0).

**Port statement.** After all inserts, the list is the piecewise-linear upper envelope of the inserted (a, z) pieces on [0, L].
- Each piece is tagged with the type of its source.
- Breakpoints sit at the sources' ends and at their crossings.
- Within E, ties go by the type rule above.

#### 4.3 Who inserts, per segment (FUN_18007b660 @18007b660, l.81360-81886)

For each model chunk (fill_mach_model_buffer), for each segment in the chunk's box (FUN_18007f080) (l.81644-81843):
1. Set up the frame (FUN_18007e570).
2. If seg+0x40 == 1 and **not** stage 1 (D657e == 0), insert the segment's own line (0, z0) -> (L, z1) as **type 0** (l.81651-81659).
3. Every triangle of the chunk goes through FUN_1800727a0, with the offset of 2 (check surfaces 3 or 4 times).
4. If seg+0x34 or seg+0x30 != -1, replay the precomputed edge and corner pieces of this segment with FUN_180070bc0 (4.4).
5. If this is not the last chunk, or seg+0x38 != -1 (a block already stored): flush the list to tmpedg2 (l.81825-81832).
6. Otherwise: FUN_180068620 (simplify, 5.2); FUN_180070660 (display only); FUN_18006fa70 (write the points, 5.3); reset.
7. **After the chunks** (l.81846-81880), segments with stored blocks are visited again by FUN_18007f280. If seg+0x38 == -1 they are
   simplified and written; otherwise they are flushed again.
   - How the tmpedg2 blocks of one segment are merged back together is NOT DECODED. Inferred: FUN_180078180 after l.80613 re-inserts
     them through FUN_180074370, because blocks hold envelope pieces with their types.

#### 4.4 Boundary edges and corners: FUN_180070d60 / FUN_180071770 / FUN_180070bc0

**FUN_180070d60** @180070d60 (l.75334-75647). Called from FUN_18007b660 l.81521, before the triangles.
- Reads param_3 edges from **tmpedg0** with read_edge (each: P1, P2, the plane normal, N1, N2, plus a flag local_438).
- Drive (D657d): the edge points are moved by -K N (s6614 = 0) or +K N (s6614 = 2) (l.75528-75539). Copies of P1 / P2 go through
  FUN_18007d780 with N1 / N2, i.e. the full offset of 2.
- Then **FUN_18006b150(1, edge, ids, offset points)** (l.75506, 75525, 75543).
- **Check surfaces whose flag is set** are done twice: s6614 = 2 first, then 1 (l.75485-75526).
- Then **tmpcrn0** (0x70-byte corner records, l.75556-75637): the same per corner with **FUN_18006b150(0, ..)**.

**FUN_18006b150** @18006b150 (l.72574-72651). Every output is inferred to go to the per-segment buckets that FUN_180070bc0 replays.
- **Edge (param 1)**, with d = P2 - P1:
  - |dx| > P_ or |dy| > P_, and |dz| <= P_ (a horizontal edge): **FUN_18006b400**.
  - |dx| > P_ or |dy| > P_, and |dz| > P_: **FUN_18006d7f0**.
  - A vertical edge: two FUN_180075760 calls of type 8 + 2 = **10**.
- **Corner (param 0)**: the two normals are normalised.
  - Skipped when both are vertical-up: |nx|, |ny| <= P_ and nz > P_ (l.72582-72590).
  - Otherwise **FUN_18006d320** (l.72591).

The cylinder / sphere geometry inside FUN_18006b400, FUN_18006d7f0, FUN_18006d320 and FUN_180075760 is **NOT DECODED**. Inferred (the
arc counts of 2 and the radius tube): the tool envelope around a boundary edge (a cylinder of radius tube about the K-shifted edge line)
and around a corner (a sphere), polygonised. Types 10 and 11 (FUN_1800722d0 l.76126: DAT_1804e65dc + 3) are read; others are NOT
DECODED.

**FUN_180071770** @180071770 (l.75649). Called only when param_5 of FUN_18007b660 is set (l.81522-81523).
- A second pass over tmpedg0 / tmpcrn0 through FUN_1800802e0, FUN_18007f340, FUN_18007f9d0 and FUN_18007e770 / FUN_18007eb20.
- NOT DECODED. Inferred (it is gated like the flat term): the non-ball part.

**FUN_180070bc0** @180070bc0 (l.75275-75332). Replays the pieces of this segment into FUN_180074370 (type from the record):
- First the memfile chain DAT_1804e6380 from seg+0x34. Each record is 0x28 bytes {a0, z0, a1, z1 as a0 / a1 at +0, +0x10 and z0 / z1
  at +8, +0x18; type at +0x20; next offset at +0x24}.
- Then the in-memory chain DAT_1804e6618 from seg+0x30 (next at +0x24).

### 5. From the envelope to points

#### 5.1 FUN_180067a50 @180067a50 (l.70702-70746): the probe types (DAT_1804e6634, set at l.78971)

The segment (p0, p1) is changed in place. It returns:
- **0**: |dx| >= T or |dy| >= T. Unchanged.
- **1**: |dx| < T, |dy| < T and (|dx| > E or |dy| > E). p1 = p0 + (p1 - p0) * (T / |p1 - p0|_xy): the 3D direction is kept and the xy
  length becomes exactly T.
- **2**: both <= E (a vertical or zero segment). p0.z = p1.z = min(z0, z1) and p1 = (x0 + T, y0, min z): a horizontal probe of length
  T along +x.

#### 5.2 Stage 2 per segment (FUN_180076030 @180076030 l.78960-79100)

1. Classify (5.1) and set up the frame on the changed segment (FUN_18007e390).
2. Rebuild the list from the stage-1 point blocks in DAT_1804e6480 (the file of 5.3) (l.78983-79022).
   - Consecutive points (a, z, t) become pieces through FUN_18006ffb0 (an **append** at the tail, not an envelope insert, l.74801).
   - A point with t >= 0x13 is a joint, and the next piece takes type t - 0x13.
   - A point with t < 0x13 ends a run.
3. Type 2: FUN_180067f60 (l.79029). If head.a0 <= E + 1e-12, set head.a0 = 0.
4. Insert the segment's own line (0, z_p0) -> (L, z_p1) as type 0 through FUN_180074370 (l.79030-79038).
5. Type 1: **FUN_180067df0**(the original segment) (l.79051), which truncates the list to the original xy length L0.
   - Frees every node with a0 >= L0.
   - The last node with a1 > L0 gets a1 = L0. z1 is interpolated, or z1 = z0 if L0 - a0 <= E.
6. Reverse the list when local_2c4 < 0 and !local_2d7 (FUN_18039d280, l.79069). Inferred: a reversed chain.
7. FUN_180068690 (5.4), then reset.

#### 5.3 The stage-1 output (FUN_180068620 then FUN_18006fa70)

**FUN_180068620** @180068620 (l.71166):
- **FUN_18007d960** (l.82662). A run of consecutive pieces each shorter than E and touching within E becomes one flat piece:
  - z = the run's max z; the type is taken from the run's longest piece.
  - The ends are snapped to the neighbours within E.
  - Read only as far as l.82800; the rest NOT DECODED.
- Then, per group FUN_180070af0 (l.75221): consecutive pieces with gaps <= G of one class. The classes are: type 0; types 1..7;
  types >= 8.
- **FUN_18006fd20**(0, group) (l.74697) merges collinear runs using **FUN_1800752a0** (l.77806).
  - Run [first..k] is tested against the chord from first.a0 to k's start (when the gap * 1000 > G) or to k's end.
  - Every interior vertex must be within G = 0.05 c (dist_pt_l) of it.
  - A failing run is collapsed by FUN_1800704e0 (l.74966): one node spans the run, and the others become type 0x10 (deleted).

**FUN_18006fa70** @18006fa70 (l.74609-74695) writes 0x18-byte points {a, z, i16 t} to DAT_1804e6480:
- Pieces of type 0x10 are skipped.
- The first piece gives its start.
- Between pieces:
  - If |prev.a1 - cur.a0| > E or |prev.z1 - cur.z0| > E: write prev's end and cur's start (2 points, a jump).
  - Otherwise write their midpoint with t = cur.type + 0x13.
- The last piece's end is written, then a trailer {i16 count, i32 the previous block offset from seg+0x3c}.

#### 5.4 FUN_180068690 @180068690 (l.71189-71868): pieces to moves

- **Retype** (l.71207-71317), unless the probe type is 2. A piece of type < 8 that is shorter than nc_tol (|a1 - a0|) and is the last
  piece, or the first, or sits between a type >= 8 neighbour on the relevant side, becomes type 8.
- Then per run (FUN_180069860 l.71870):
  - Consecutive pieces of type < 8 with gaps <= G. With DAT_1804e6500 == 1, only type 0.
  - A piece shorter than E takes the previous piece's end z.
  - Then the z-limit or D657f variants (FUN_1800773f0 / FUN_180071bf0, NOT DECODED; off for the oracle), and FUN_18006fd20(flag).
- **"100 * DAT_1804e6568" = 100 P_ = T = 0.9 c** (l.71392, 71424). This is **not a point merge**.
  - It picks the **direction vector** (da, dz) of the current move: the first piece whose a- or z-extent is > 0.9 c sets it, normalised.
  - Shorter pieces look ahead through the list for one that is (l.71418-71470). With none, it is (+-1, 0) by the direction flag.
  - Near-vertical vectors are clamped when entry_r and entry_a > tol (l.71500-71516).
  - FUN_18007d200(0, ..) maps the vector to 3D, and FUN_18007d200(1, (0, a, z)) maps the piece start to 3D (l.71517-71524). Inferred:
    the inverse of the 3 frame.
- Each piece start becomes a point, then the link / feed decisions of notes_post2 follow (FUN_180140d80 / FUN_180141720 /
  FUN_1801408c0).
- What the vector is used for downstream is NOT DECODED. Inferred: the entry / exit direction.

### 6. Port recipe (ball; a single kind 1 model per drive surface; no check surfaces; no z limits)

```
T = 0.9c; G = 0.05c; P = 0.009c; E = min(tol, 1e-4*T); K = 2.01c
tube = r + max(stock, -r)                     // flat = 0 for a ball
model = for each drive surface (gouge on): plm_model(surf, tol = T) -> vertices V, normals N, triangles
         side s = (param_1 xor ent.flag4) ? -1 : +1      // param_1 NOT DECODED: take +1 = the tool on the normal side
         V' = V + s*(tube - K)*N                         // FUN_18007d780, drive
         (ridged surfaces: kind 2 model at 0.45c, prisms - NOT DECODED, refuse)
         boundary edges / corners: NOT DECODED (refuse or skip, label)
for each segment S = (p0, p1) of the line (centre points; comp-to-tip: z + r):
    // stage 1: slices
    frame(S); list = []
    for each triangle t with V' in the box of S (+-P) and some z >= min(z0,z1) - P:
        (a,z)[2] = slice(t)                               // 3 (FUN_1800723a0, tolerance P)
        if two points: env_insert(list, 8, a, z, stage1 = true)   // drops pieces not above S's own line (within E)
    simplify(list); pts = emit(list)                      // 5.3
    // stage 2
    probe = classify(S)                                   // 5.1; frame on the probe
    list = rebuild(pts); if probe == 2: snap head
    env_insert(list, 0, (0, L), (z_probe0, z_probe1), stage1 = false)
    if probe == 1: truncate(list, L0)
    retype short type<8 pieces next to >=8 pieces (nc_tol); runs; collinear merge (G)
    output: each piece start (and the last end) mapped back: xyz = p0 + a*(dx,dy)/L, z
env_insert = 4.2: clip to [0,L]; keep max(new, old) piecewise, split at crossings; ties within E by the class rule.
```

The ported result: the line wherever nothing pokes above it, with breakpoints where the offset triangles of other faces rise above the
line, followed exactly along their slices.

### 7. A ball on the oracle (stacked drive surfaces, neighbour normals within about 30 deg): can the result differ from the line?

**A surface's own model can never lift its own line**:
- The model is offset by tube - 2.01 c, i.e. 2.01 c below the line's offset surface.
- Its tessellation error is <= 0.9 c, measured on the offset surface (12.9 item 2).
- The line's own chord error is <= c.
- Worst case, the triangles reach true offset - 1.11 c (concave). The line's chords are >= true offset on a concave surface and
  >= true - c on a convex one, where the triangles stay <= true - 2.01 c.
- With stage 1's drop (4.2 step 2), such slices are not even inserted. **The output is the line's own points** (stage 2's type-0 piece,
  one per segment).

**A neighbour drive surface lifts only where its offset rises above the line by more than 2.01 c:**
- **Convex or tangent joints.** The ball standing at the shared edge on face A is at distance r * cos(theta) + ... from B's tangent
  plane, but on B's convex side B's offset goes away from it. No lift (inferred geometry; the arithmetic of 2 and 4 is read).
- **Concave joints of angle theta.** At the edge the ball of face A dips r(1 - cos theta) into B. That lifts when
  r(1 - cos theta) > 2.01 c, i.e. theta > acos(1 - 2.01 c / r). For the oracle's r = 0.125 and c = 0.001 (notes_new 0) that is
  **theta > about 10.3 deg**. At 30 deg the dip is 0.0167, so the line is lifted by up to ~0.0147 near concave joints, and the slices
  bring new breakpoints there.
- **Surfaces stacked in z over the same xy** (one face above the line of another). Every segment under the upper face's offset is lifted
  onto that face's offset, entirely.
- **Boundary edges** (4.4, NOT DECODED) are 2.01 c lower too. Inferred: they add nothing at shared edges between faces within 90 deg.

**So:** for the oracle the result equals the line unless one face's offset sits above another face's line. That happens at concave
joints over about 10 deg, or with overlapping (stacked) faces. Whether the oracle part has either cannot be decided from the decompile.
It needs the part geometry. Inferred check: compare ref.txt against our height-field run at the joints.

# Appendix K (decode notes notes_newop.md, 2026-12-03: the new-op flow: ribbon, Flowline data dialog 141, page 1041, defaults; headings demoted)

## New Surface Finish Flowline op (classic op 14 = 0xe): the new-op flow - decode notes (2026-12-03)

Read only. "l.N" = decomp/mcmsurf_all.c (2017 mcmsurf.dll). "asm @X" = `x86_64-w64-mingw32-objdump -d -M intel` of
~/mastercam-re/files/mcmsurf.dll (mccore.dll where said). Dialog templates: RT_DIALOG of mcmsurfres.dll parsed with
scratchpad/fl/newop/dlg2.py (= fl/dlg.py + style / rect); message maps (AFX_MSGMAP_ENTRY, 32 bytes) with scratchpad/fl/newop/msgmap.py;
strings with tools/pe_strings.py (mcmsurfres -> scratchpad/fl/newop/ms_strings.tsv); defaults with scratchpad/fl/newop/dflt.py
(tools/mcam_ops.load). "op+N" = the operation struct; record = op + 0x68, so record R = op+(R-0x68). Labels: **NOT DECODED**,
**inferred (reason)**.

### 1. Ribbon entry and the selection steps

#### 1.1 Entry
- Ribbon 3D gallery "Flowline" (ID 53892, surf_classic3.md 0.1) -> `msurf_flowline_toolbar` @180144740 (l.211670-211703):
  `IsMillOpSupported(4, 0xe)` then `msurf_assoc(0xe, -1)` (l.211696). `msurf_flowline_1_toolbar` @1801446d0 (l.211634-211667) is
  identical (l.211660); which UI entry uses it is NOT DECODED. In viewer/ui/layout.txt each 3D gallery (Mill l.~670, Router l.~870,
  Lathe Milling l.~589) has one "Flowline" item (Finishing group). (FUN_180045350 l.45449-45463 is another op-14 starter:
  `ms_tp_type = 0xe; init_operation_surface(cur_op, 0xe, 1, ..)` - its caller is NOT DECODED; not the ribbon path.)
- op_is_flowline (mccore @1800c5ed0, asm): true for opcode 8, 0xe, 0x2d (bit mask 0x200000004100 for < 0x2e) and 0x70, 0x6e.

#### 1.2 msurf_assoc(0xe) in order (l.15838-16263; the generic flow is formats/surface_selection.md 1.3 - only op-14 specifics here)
1. `DAT_1804e3750 = 0` (l.15940): the "flowline data already set" guard.
2. Boss/Cavity dialog: only for opcodes 5..8 (`(short)param_1 - 5U < 4`, l.15956) - **not op 14**.
3. `init_operation_surface(cur_op, 0xe, 1, -1, &ok)` (l.15988) - body in mccore, NOT DECODED here (see 4).
4. `FUN_180010560(-1)` (l.15991): returns at once for op 0xe (only 5 / 6 / 7 / 8 branches, l.11172-11223) - nothing patched.
5. Drive / check selection FUN_18001bcf0 (l.15993; surface_selection.md 1.4): flowline ops 8 / 0xe use select mask 0x10100 (surfaces +
   solids, no meshes). Drive record flags 0, check record flags 4 (already ported: cui_chain.c ms_drive_end / ms_check_end).
6. Containment (l.16001-16025): only if `msurf_op_has_tcbs` - opcode 0xe is **not** in that list (mccore @1800c4850; the port's
   cui_chain.c ms_has_tcbs) -> no containment step for Flowline.
7. OMrefreshOperation, EditAllGeom if msurf_show_selection_dlg (l.16031-16033), **the op dialog** `edit_operation` (l.16038; Cancel ->
   keep-or-delete, as every surface op).
8. After OK: no op-14 fix-up (the 7 / 0xd / 0x2c fix-ups l.16053-16075 test other opcodes); `msurf_map()` (l.16078; case 0xe
   l.340226-340236 loads F = op+0x12da -> DAT_1804e6378, G = op+0x12d8 -> DAT_1804e637c, the step flags; it does **not** set
   msurf_prompt_st_pt, reset at l.339990) -> **no start-point pick**.
9. The source-picks block is only for 7 / 0xd / 0x2c (mask 0x100000002080, l.16101); op 0xe falls to LAB_180017119 (l.16163):
   **the flowline-data step** (section 2) when `op_is_flowline(opcode) && DAT_1804e3750 == 0` (l.16164-16165).
10. CAD-file pick (msurf_mach_stl ...; l.16189-16219; not op-14 specific), then **generation** `bnci_section` when drive + check +
    solid + CAD refs > 0 (l.16228), else message 241 once per session (l.16232-16240).

So the order is: **drive surfaces -> check surfaces (config) -> [no containment] -> [selection dialog] -> op dialog -> flowline data
dialog -> generate.**

### 2. The flowline-data step

#### 2.1 In msurf_assoc (l.16164-16187; asm 180017119-180017250)
```
tp_get_all(op id, ..., &list, &n, &ok, 1);
surf_sel_bits(list, n, 1, 0, 0, 1, &total, &nchk, &ok);   // @18001e7f0 -> @18001e150 with param_7 = 1 (l.21674-21686); asm 180017161-180017193
if (!ok) goto end (l.16168);            // never 0 with param_3 = 1 (l.21572: only a solid temp-file failure with param_3 == 0)
save = msurf_disp_inters (DAT_1804d6f80); msurf_disp_inters = 0;          // asm 1800171b8-1800171bf
set_flow_surf(op+0x2e8 * 0.5, op+0x2f0, (short)total, (short)nchk, &changed, &ok);   // l.16177; asm 1800171c6-180017201
msurf_disp_inters = save;
if (ok) { DAT_1804e3750 = 1;
          if (changed) { op+0x94 = 1 (dirty, formats/align_geo.md 26); op+0x97 = 0; }
          operation_manager(op, 2, ..) }                                    // l.16179-16187; asm 180017213-180017250
```
surf_sel_bits @18001e150 (l.21408-21670): clears selection bit 4 on all surfaces / meshes (set_clr_sel_bits_all(.., 0x100100, ..)),
then for every kind-4 ref of the op: turns bit 4 on for the entity, `total += 1` (surfaces) and `nchk += 1` when the ref's flag
byte has bit 4 (check) (l.21548-21550); solid refs go through sld_toolp_surfs_to_temp_file_whole_or_partial (l.21568-21576). It also
rewrites the entity's own bits 4 / 0x20 to match the ref's (l.21515-21537; their meaning NOT DECODED). **total = drive + check, nchk =
check count.**

#### 2.2 set_flow_surf @18001d270 (l.20915-21146; asm in scratchpad/fl/newop/sfs.asm)
Arguments: (R = D/2, r = op+0x2f0 corner radius, total = param_3, nchk = param_4, changed* = param_5, ok* = param_6).
1. `*changed = 0` (l.21006); `E0 = FUN_180047e00(cur_op, tol_exref)` (l.21008) = the **edge tolerance**: for op 0xe rec 0x1348 if
   tol_exref < rec 0x1348, else rec 0x1240 (FUN_180047e00 l.47152-47186).
2. F* = op+0x12da (**rec 0x1342**), G* = op+0x12d8 (**rec 0x1340**) for op 0xe (l.21014-21017; asm 18001d3dd-18001d3f1); other
   non-flowline opcodes: ok = 1, return (l.21028). Saved: F0 = *F, G0 = *G (asm 18001d437-18001d441).
3. `*ok = 0` (l.21036). **No drive surface (nchk == total): return** (l.21037) - op untouched, ok = 0 (so msurf_assoc does not set
   the guard, goes on to generation, which then has only check refs).
4. Globals DAT_1804e6378 = F, DAT_1804e637c = G (l.21038-21039); FUN_180043840 (nc list alloc, l.44673-44686) - failure -> return;
   unlink_flow_files; FUN_18007d600(levels flags) (l.21043); the construction view turned 90 deg (frame FUN_180266780, as in
   FUN_180044c70); FUN_180226970 builds the entity list, check surfaces first (fl A section 5 item 2) (l.21075). (asm 18001d47d calls
   FUN_180050820 - not in the decompile, NOT DECODED.)
5. **Two or more drive surfaces** (`nchk + 1 < total`, l.21077): `msurf_flow(R, r, interactive = 1, total, nchk, list, &err, 0, 0,
   &status)` (l.21078). If err == 0 and status == 0: **op F := DAT_1804e6378, op G := DAT_1804e637c** (l.21081-21082; asm
   18001d77a-18001d78b), then ok = 1 (LAB_18001d9cf, asm 18001d9cf-18001d9e7). Else op untouched, ok = 0.
   - msurf_flow (l.50955-50960): FUN_18004fca0 sets DAT_1804bf6c6 = (rec 0x1350 == 0) (l.52338-52360). **Single row only off (the
     default) -> FUN_1800666b0** (the new engine, section 2.4); on -> the classic body, which sets DAT_1804e6378 = c before calling
     FUN_180045b20 with &DAT_1804e6378 / &DAT_1804e637c (l.51710-51711; asm 18004df89-18004dfe1; c is fl A 3.2).
6. **One drive surface** (l.21089-21132): FUN_180045440, FUN_1800448f0(nchk, list, 1, &0x101) (the four boundary passes
   flowuup / flowudw / flowvup / flowvdw.tmp, surf_classic3.md 2.2 step 4), then
   `FUN_180045b20(total, nchk, R', r', F*, G*, &E0, &changed_local?, &st, &ok2)` - asm 18001d896-18001d8cc: arg5 = rsi = **op+0x12da
   itself**, arg6 = rdi = **op+0x12d8 itself**, arg7 = &E0, arg8 = &[rbp-0x7c], arg10 = &[rsp+0x70]; R' = op D/2, or 0.5 (inch) / 12.0
   (metric) when D <= 0; r' = op+0x2f0, or R' when <= 0 (l.21095-21109; asm 18001d84f-18001d893, constants .rdata 0x1803eb810 = 0.5,
   0x1803eb858 = 12.0). So with one surface **the dialog writes F / G straight into the op**. Then (l.21112-21131) FUN_180044510 ->
   FUN_180043530 -> FUN_180045e60(G) when G != 0 -> FUN_180046950(0, 0) are run (the single-surface line generation of
   surf_classic3.md 2.2 steps 5-7; why set_flow_surf runs them here - their output files are not read by msurf_assoc - is NOT DECODED),
   then ok = 1.
   - DAT_1804bf6c6 is **not** set on this path (only FUN_18004fca0 writes it, l.52347-52358, called only by msurf_flow l.50955): it
     holds the value of the last msurf_flow run, initial .data value 1 (read from the PE at 0x1804bf6c6). So the dialog's "classic"
     rules of 2.3 (G forced 0, Cut direction refused) apply to a one-surface op only when the previous msurf_flow ran with Single row
     only on.
7. End (l.21136-21137; asm 18001d9ea-18001da00): **changed = (F != F0 || G != G0)**. (An edge-tolerance change alone does not set it;
   FUN_180045b20 saves the op itself then, 2.3.)

#### 2.3 FUN_180045b20 @180045b20 - the "Flowline data" dialog driver (l.45780-45896; args from asm 180045b20-180045c10)
Arguments (Win64; the decompile lost them): ecx = total, edx = nchk, xmm2 = R, xmm3 = r, then stack: **F*** (rsi), **G*** (r15),
**E*** (r13, the edge tolerance in / reference), **again*** (r14; "edge tolerance changed"), arg9 (unused here), **ok*** (rdi).
```
UndoTransStart(); *again = 0;                                            // l.45810-45811
if (DAT_1804bf6c6 == 0) { *G = 0; f = (*F == 1); }  else f = *F;         // l.45812-45820 (asm 180045b95-180045baf): classic engine: G forced 0
E = *E*;                                                                 // l.45822
dlg = new CEditFlow (FUN_180036f70: MCDialog(0x8d = **dialog 141**), l.37399-37410);  // asm 180045bc4-180045be0
FUN_180037430(dlg, *F, f, *G, total - nchk, E);                         // l.45827; asm 180045bf1-180045c10 / 180037430-18003746b:
     // dlg+0x1554 = F (as entered), +0x1556 = f (working cut-dir/offset flags), +0x1558 = G, +0x155c = number of drive surfaces,
     // +0x2168 = E (= the MCReal of control 518, value at MCReal +0xc00: +0x1568 + 0xc00), +0x1560 = 1
dlg->Create(0x8d, NULL) (vtable +0x2d0)  -> **modeless**                // l.45828
loop get_event(.., 0x8200, ..) until an event of type 0x200 whose value is 0 (Cancel) or 1 (OK)   // l.45833-45843
     // the dialog's OK / Cancel post message 0x8028 with wParam 1 / 0 (FUN_1800371d0 / FUN_1800371a0, l.37511-37546); that event type
     // 0x200 / value local_140 are that message is inferred (MCEvent's layout NOT DECODED). get_event returning 2 or clearing its flag
     // leaves the loop with "accept" still set (l.45837, l.45846-45849): treated as OK (meaning of 2 NOT DECODED).
if (accepted) FUN_180037130(dlg, F*, G*, &E): *F* = dlg+0x1556, *G* = dlg+0x1558, E = dlg+0x2168     // l.45849; l.37483-37493
destroy dlg (vtable +8)
if (|*E* - E| <= 1e-6) { undo_go_back(); EraseArrows(0); repaint; }      // l.45855-45859: tolerance unchanged -> rec 0x1348 NOT written
else { *again = 1; undo_go_back(); EraseArrows(1);
       op 0xe: op+0x12e0 (**rec 0x1348**) = E;  (op 8 +0x13b0, 0x2d / 0x70 +0x12f0, 0x6e +0x1510)          // l.45861-45880
       operation_manager(op, 2, ..); operation_manager(op, 0x15, ..); }                                    // l.45882-45883
*ok = 1;                                                                 // l.45885 (always)
DAT_1804e6378 = *F*, DAT_1804e637c = *G* (unless F* / G* are those globals); unlink_flow_files(); UndoTransTerminate();  // l.45886-45893
```

#### 2.4 The new engine's interactive path (Single row only off, >= 2 drive surfaces)
FUN_1800666b0 (l.69804-69815; asm 1800666b0-18006673b): `again = 0; do r = FUN_180066740(.., &again); while (again); return r` (al of
the last call). FUN_180066740 (l.69822-69905):
- ctx = CFlowToolPath (FUN_1800522b0), E = FUN_180047e00; ok = FUN_180056e50(ctx, E) && FUN_180058390(ctx, ..) (l.69856-69859; the
  analysis, fl C 1). **Analysis failed -> no dialog**: the non-interactive branch runs (and with ok = 0 does nothing more); returns 0
  -> msurf_flow err (l.50959) -> set_flow_surf leaves the op unchanged, ok = 0.
- Else (interactive): copies Fl = DAT_1804e6378, Gl = DAT_1804e637c, El = FUN_180047e00(..); DAT_1804e6318 = ctx;
  `FUN_180045b20(total, nchk, R, r, &Fl, &Gl, &El, again*, &x, &ok)` (l.69890-69903; asm 180066817-1800668a1); DAT_1804e6318 = 0.
  FUN_180045b20 copies Fl / Gl back into the globals at its end (2.3), set_flow_surf then copies them into the op (2.2 step 5).
- **Edge tolerance changed -> again = 1 -> the whole analysis and the dialog run again** with the new rec 0x1348 (op saved).

#### 2.5 Dialog 141 "Flowline data" (mcmsurfres; class CEditFlow; message map 0x1803f0390)
Controls (template; all visible): 1 OK, 2 Cancel, 9 Help, 558 "Flip" (group box, BS 7; no handler), 520 "Offset", 522 "Cut
direction", 524 "Step direction", 526 "Start" (push buttons inside the Flip box), 559 "Edge tolerance:" (static), **518** edit
(MCReal), 637 "Plot edges".

| control | handler (msg map) | effect | record |
|---|---|---|---|
| 522 Cut direction | FUN_180037240 (l.37548-37585) | classic engine (DAT_1804bf6c6 == 0) **and** dlg+0x1554 (F as entered) != 0: warning **283** "Surface touch edges (seams/joins) are not straight in UV space; cutting can only be parallel to touch edges (not perpendicular)." and no change; else **f ^= 1**; then redraw | **rec 0x1342 bit 0** |
| 520 Offset | asm @180037300 (l.37587-37596) | **f ^= 2**; redraw | **rec 0x1342 bit 1** |
| 526 Start | asm @180037370 (l.37599-37608) | **G ^= 1**; redraw | **rec 0x1340 bit 0** |
| 524 Step direction | asm @1800373a0 (l.37611-37620) | **G ^= 2**; redraw | **rec 0x1340 bit 1** |
| 518 Edge tolerance | DDX_ProcessEditReal(518, MCReal +0x1568) (FUN_1800370d0 l.37457-37467); EN_KILLFOCUS -> asm @180037420 = Ordinal_13906(dlg, 1) (UpdateData(TRUE), inferred: CMsFlowFinishPg::OnTolerPb uses the same ordinal around DoModal, l.146575-146605) | value -> dlg+0x2168 | **rec 0x1348**, written only when it differs from the initial E by > 1e-6 (2.3) |
| 637 Plot edges | asm @180037330 | DAT_1804bf6c6 == 0: FUN_18004efc0(dlg+0x155c = surface count) (NOT DECODED); else FUN_180066a30(E (dlg+0x2168), op D x 0.5, op+0x2f0) (l.69911-69930): if the ctx exists and |E - FUN_180047e00| > 1e-6 re-runs FUN_180056e50(ctx, E) / FUN_180058390, then FUN_180057d50(ctx) (NOT DECODED; by the button's name it draws the edges - inferred) | none |
| 1 OK | FUN_1800371d0 (l.37524-37546) | focus not on OK (Enter in the edit): UpdateData(TRUE) only; else post 0x8028(1) + UIDialog::OnOK | - |
| 2 Cancel | FUN_1800371a0 (l.37511-37521; not in the map: the OnCancel override, inferred from its UIDialog::OnCancel tail) | post 0x8028(0) -> nothing copied | - |
OnInitDialog FUN_1800373d0 (asm 1800373d0-18003741f): UpdateData(FALSE) and the first arrow drawing. No range is set on 518's MCReal
in this dialog (NOT DECODED: MCReal's own defaults).

**Arrows** (FUN_180037b90 l.37927-37980 -> FUN_180037470 l.37658-37920): the file is chosen by f: 0 flowuup.tmp, 1 flowvup.tmp,
2 flowudw.tmp, 3 flowvdw.tmp (the four boundary-pass files: FUN_1800448f0 for one surface, FUN_180058390 in the new engine, fl
section 2). From it the first line (spline nodes 1) and the next line (nodes 2) are collected; with G >= 2 collection continues so
they become the last-but-one and the last line (l.37714-37760). Arrows (FUN_180037080: DisplayArrow, length 0.1 when its flag is 1,
else 0.05, l.37445-37451):
- G = 0: at line 1's first point, a long arrow along line 1 and a short one toward line 2's first point (l.37766-37828);
- G = 1: at line 1's last point, long arrow backward along line 1, short one toward line 2's last point (l.37830-37851);
- G = 2: at the last line's first point, long along it, short toward the previous line's first point (l.37854-37895);
- G = 3: at the last line's last point (l.37897-37915).
So **bit 0 of G = which end of the lines starts (Start), bit 1 = start from the first or the last row (Step direction)**; long
arrow = cut direction, short = step direction (inferred from the geometry above). f bit 0 picks lines along u or v (Cut direction),
bit 1 the "dw" files (Offset). The read loop restarts after each -13 record until -100 (l.37714): one pair of arrows per
-13-delimited block - that a block is one surface is inferred.
Cross-check with the ported engine (viewer/cam3d_sflow.c l.165): dir = F & 1, s82 = G bit 0 ? -1 : 1 (along-line direction), s84 =
G bit 1 ? -1 : 1 (row order) - the same meanings. **F bit 1 = the Offset button**: the engine refuses it today (cam3d_sflow.c l.90,
"reverse flag NOT DECODED"); its effect in the generator is FUN_180044a10's first argument (fl A 5) - the button's name now known.

#### 2.6 No interaction (dialog opened, OK at once; or Cancel)
- F (rec 0x1342), G (rec 0x1340): unchanged from the op (new op: the defaults file's 0 / 0, section 4) - except: classic engine forces
  G = 0 (written through G*, which is the op field itself on the one-surface path, l.45813); the classic multi-surface body sets F = c
  before the dialog (l.51710).
- rec 0x1348: not written (stays 0); the effective edge tolerance stays rec 0x1240 via FUN_180047e00.
- ok = 1 -> DAT_1804e3750 = 1, operation_manager(op, 2); dirty only if F / G changed.
- Cancel: same as OK-without-change for the op (FUN_180037130 skipped); the step still counts as done (ok = 1).

### 3. The op 14 parameter pages
CSurfaceSheet ctor FUN_1802b6550 (l.450036-450530): tab 1 Tool parameters (CToolProp), tab 2 **Surface parameters** (CMsSurfacePg,
dialog 999; init FUN_1800dc360 has no op-14 case: l.143603 / l.144220 test only 10 / 0x83), tab 3 for case 0xe (l.450308-450321):
**CMsFlowFinishPg** (ctor FUN_1800dffb0 l.145588: MCPropertyPage(0x411 = **dialog 1041**)), title string **117 "Finish flowline
parameters"**, FUN_1800e2460(page, ..) stores the sheet value at +0x7ad8. (Assert string "MSFlowPg.cpp" / "CMsFlowFinishPg::OnTolerPb",
l.146583.)
Page functions: DDX FUN_1800e0620 (l.145795-145817), OnInitDialog FUN_1800e15a0 (l.146276-146330: FUN_1800e2480 combo fill, FUN_1800e0980
init, enables), init **FUN_1800e0980** (l.145898-145942), OK **FUN_1800e1f20** (l.146649-146693, called by FUN_1800e19c0 l.146409-146416), Enter =
UpdateData(TRUE) (FUN_1800e1ea0 l.146611-146626), OnSetActive FUN_1800e1a40 (l.146431-146465: sheet +0xad90 = 0x411). Message map
0x18040ad10 (msgmap.py). Ctor defaults: +0x34a8 = -1, +0x5e9c = 0, +0x6b70 = 1, +0x78e0 = 50.0 (l.145636-145640).

| ctrl | label (template) | kind / DDX | init (FUN_1800e0980) | OK (FUN_1800e1f20) | record |
|---|---|---|---|---|---|
| 25458 | Total tolerance (edit, label = button 665) | MCReal +0x50a0 | value = op+0x11d8 (+ op+0x2b8 when op+0x2d2; + op+0xc30 when op+0xc40); min = tol_exref (l.145911-145920) | op+0x11d8 = value, or prorated with the filter tolerance op+0x2b8 when op+0x2d2 (ProRateTolerances when the refine registry switch is 1) (l.146656-146670) | **0x1240** (+ filter 0x320 when 0x33a; + 0xc98 when 0xca8) |
| 864 | Cut control: Distance | check (Control +0x2350) | BM_SETCHECK op+0x129a (l.145904) | op+0x129a = BM_GETCHECK (l.146673-146674) | **0x1302** |
| 760 | (cut control distance) | MCReal +0x34b0 | value = \|op+0x12a0\|, min 0 (l.145905-145910) | op+0x12a0 = value (l.146675) | **0x1308** |
| 778 | Check flowline motion for gouge | check (+0x2500) | op+0x12c0 (l.145921) | op+0x12c0 (l.146676-146677) | **0x1328** |
| 764 / 766 | Stepover control: Distance / Scallop height | DDX_Radio(764) int +0x34a8 | index = (op+0x12a8 == 0) (l.145922) | op+0x12a8 = (index == 0) (l.146678) | **0x1310** (1 = Distance) |
| 767 | (stepover distance) | MCReal +0x26b0 | value = \|op+0x12b0\|, min 0 (l.145923-145928) | op+0x12b0 (l.146679) | **0x1318** |
| 768 | (scallop height) | MCReal +0x42a8 | value = op+0x12b8 (no range set here) (l.145929) | op+0x12b8 (l.146680) | **0x1320** |
| 833 | Cutting method | combo (+0x2428); items mcmsurfres 313 Zigzag, 314 One way, 316 Spiral (FUN_1800e2480 l.146800-146810) | CB_SETCURSEL(op+0x1298, minus 3 when > 2) (l.145930-145934) | op+0x1298 = CB_GETCURSEL, 2 -> 5 (l.146681-146685) | **0x1300** (0 / 1 / 5) |
| 1147 | Single row only | check (+0x4d8) | op+0x12e8 (l.145935) | op+0x12e8 (l.146686-146687); BN_CLICKED handler asm @1800e1a30 = `ret` | **0x1350** |
| 944 | (Depth limits on) | DDX int +0x5e9c (Ordinal_3547) | = (op+0x1280 != 0) (l.145936) | op+0x1280 = (int != 0) (l.146688) | **0x12e8** |
| 686 | Rib cut | check (+0x5ea0) | op+0x12fa (l.145937) | op+0x12fa (l.146689-146690) | **0x1362** |
| (none) | - | MCInt +0x5f78 (no DDX, no control) | MCInt::Init(op+0x12f8, 1, 32000) (l.145938) | op+0x12f8 = +0x6b70 (l.146691; that +0x6b70 is the MCInt's value is inferred: the ctor sets it to 1) | **0x1360** (short; kept 1..32000) |
| 691 | Resolution (% of tool diam) | MCReal +0x6ce0 | value = op+0x1300 x 100, min tol_exref, max 1e38 (vtable +0x348 call, l.145939-145941) | op+0x1300 = value x 0.01 (l.146692) | **0x1368** |
| 762 / 904 / 906 / 665 | Depth limits... / Gap settings... / Advanced settings... / Total tolerance... | buttons | - | FUN_1800e10f0 (DoModal FUN_18002f5e0) / jmp FUN_180081cb0 / jmp FUN_1800335a0 / FUN_1800e1d10 (l.146562-146607) | the sub-dialogs (surf_rough.md 4) |

Enables (OnInitDialog l.146276-146330 and handlers): 762 enabled iff 944 on (FUN_1800e10a0 l.146091-146106 toggles +0x5e9c); 760 iff
864 on and Rib cut off (FUN_1800e1180 l.146142-146157); 767 iff Distance (index 0) and not rib, 768 iff Scallop height and not rib
(radio handlers FUN_1800e0ee0 l.146002 / FUN_1800e0f80 l.146034); Rib cut on (FUN_1800e1260 l.146180-146223) enables 693 / 691 and
disables 864, 760, 767, 768, 764, 766. EN_KILLFOCUS of 767 / 760 / 768 / 25458 -> UpdateData(TRUE) (asm 1800e1930-1800e19a5). No other
validation found (OnKillActive not overridden in the map; MCReal ranges as listed).
(Generation also reads Rib cut: FUN_18012a960 l.197488-197491: op 0xe takes op+0x12fa / op+0x1300 and joins op 8's code at l.197480-197486:
with Rib cut on F := 1 - F and both steps = op+0x1300 x D.)

Shared pages: Tool parameters and Surface parameters 999 exactly as the other classic ops (the port's PG_TOOL / PG_CUT = 999,
opdlg_fields.tsv s999). Defaults op 14 needs nothing op-specific on 999.

### 4. Defaults
- msurf_assoc patches nothing for op 14 before or after the dialog (1.2 items 2, 4, 8).
- The record comes from `init_operation_surface` (mccore; NOT DECODED in this pass - formats/surface_selection.md 1.3 item 3 also leaves
  it). Repo convention for every classic op: the defaults library's first op of that opcode (viewer/core_ui/cui_ops.c default_op
  l.~226-258; viewer/cam_fileop.c default_op l.894-912 already maps CAM_SFFLOW -> opcode 14; Router groups: the control's OpDfltsFile,
  mcam_defaults_library).
- Measured (dflt.py, <windows>/Users/Public/Documents/shared Mcam2017/mill/Ops/): **Mill_Inch op 38, Mill_MM op 32**, opcode 14,
  raw length 10552:

| rec | Inch | MM |
|---|---|---|
| 0x350 / 0x358 tool D / r | 0.5 / 0.25 (ball) | 10 / 4 (bull) |
| 0x1240 tol, 0x2e0 stock, 0x1239 tip | 0.001, 0, 1 | 0.025, 0, 1 |
| 0x1300 method, 0x1302, 0x1308 | 0, 0, 0.01 | 0, 0, 2.0 |
| 0x1310, 0x1318, 0x1320 scallop | 0, 0.01, 0.002 | 0, 2.0, 0.5 |
| 0x1328 gouge | 1 | 1 |
| **0x1340 G / 0x1342 F / 0x1348 edge tol** | **0 / 0 / 0** | **0 / 0 / 0** |
| 0x1350 single row, 0x1358 | 0, 0 | 0, 0 |
| **0x1360 / 0x1362 / 0x1368** | **1** / 0 / 0.5 | **1** / 0 / 0.5 |
| 0x12e8 / 0x12e9 / 0x12f0 / 0x12f8 depth limits | 0 / 1 / -1 / 0 | 0 / 1 / -10 / 0 |
| 0x1288 / 0x1290 / 0x1298 / 0x12a0 gap | 1 / 0.01 / 3.0 / 11 | 1 / 2.5 / 3.0 / 11 |
| 0x33a filter on / 0x320, 0xca8 | 0 / 0.001, 0 | 0 / 0.00125, 0 |

### 5. After the flowline-data step
- operation_manager(op, 2) (save; l.16186) when ok; op dirty (+0x94 = 1, +0x97 = 0) only when F / G changed. FUN_180045b20 itself saves
  (operation_manager 2 and 0x15, l.45882-45883) when the edge tolerance changed.
- Generation `bnci_section(op id, 0, 1, ..)` (l.16228) when refs > 0: stage 1 FUN_18012a960 -> FUN_180044c70 (surf_classic3.md 0.2),
  msurf_map re-reads F / G / the flags from the op (l.340235-340236).
- TP references: unchanged by this step (drive flag 0, check flag 4 from FUN_18001bcf0; set_flow_surf only reads them through
  surf_sel_bits / FUN_180226970; the entity bits of 2.1 are entity data, not refs).

### 6. Port checklist (repo mechanism -> what to add)
| piece | mechanism | add | status |
|---|---|---|---|
| gallery / menu | viewer/cam2d.c cam_type_from_gallery l.1196-1228; core_ui/cui_ops.c cm_items Surface finish > Flowline (l.~67) | `mr && "Flowline" -> CAM_SFFLOW`; menu CM_OP "Surface Finish Flowline" | decoded (1.1); **enabled 2026-12-03** (user decision FL-4, section 11) |
| opcode | cui_chain.c ms_opcode l.144-150 | CAM_SFFLOW -> 0xe | decoded |
| containment / start point | ms_has_tcbs / ms_wants_point | nothing (0xe not in either) | decoded (1.2 items 6, 8) |
| defaults | cui_ops.c default_op (list l.~252) | CAM_SFFLOW -> opcode 14 (falls to the cam_fileop_type rule today) | decoded (4); init_operation_surface NOT DECODED (repo convention) |
| pages | cui_opdlg.c pg_has l.83, pf_dlg PG_CUT l.920 (999) / PG_ROUGH l.936 (1041), tree titles l.630-640, caption l.~600 | add CAM_SFFLOW; tab "Finish flowline parameters" (117); caption "Surface Finish Flowline" (mccoreres 4339, cam2d.h l.110) | decoded (3) |
| page 1041 fields | formats/opdlg_fields.tsv section s1041 -> tools/gen_opdlg_fields.py -> cui_opfields.inc; pf_custom_get / pf_custom_set (l.~2017-2100) for 833 (2 <-> 5), 691 (x100), 760 / 767 (abs at init); enables like the 240 rule (l.2544) | table 3 | decoded; 0x1360 has no control (round-trip only) |
| live fields | cui_opdlg.c live-field lists (l.~1240-1285, e.g. RADF / SFPN) | SFFL[] = the record fields cam3d_sflow.c reads (0x1240, 0x1300, 0x1302, 0x1310, 0x1320, 0x1328, 0x1340, 0x1342, 0x1348, 0x1350, 0x1358, 0x1360-0x1368, 0x12e8, 0x1239, 0x2e0, 0x1288-0x12a0) | - |
| flowline-data step | cui_chain.c ms_post_next step 3 (l.521-523, "no port type") | after the dialog's OK: count drive refs (role drive) / check refs; none -> skip; else open dialog 141 through a cui_hooks entry (Qt) + a script answer for tests; OK -> pf_field_set(0x1342, s16), (0x1340, s16), 0x1348 only when \|new - E\| > 1e-6 (E = FUN_180047e00 rule); Cancel -> nothing; then ms_generate | decoded (2.3-2.6) |
| arrows | the overlay (as plg_pick markers) | 2 arrows per surface from the first / last row line of the boundary pass file selected by F | the boundary-pass files' content in the new engine (FUN_180058390) NOT DECODED; the port could draw from cam3d_sflow's own rows (would be **ours**) |
| edge tolerance re-run | - | multi-surface: re-run the analysis and reopen the dialog after a tolerance change (2.4) | decoded |
| Plot edges | - | FUN_180057d50 / FUN_18004efc0 | NOT DECODED |
| engine refusals hit by a new default op | cam3d_sflow.c l.86-96 | **l.92 refuses rec 0x1360 != 0, but both defaults ops hold 0x1360 = 1 and page 1041 keeps it in 1..32000 -> every new op 14 would be refused.** 0x1360 is read by FUN_18003cd50 (l.41609, classic generator); whether the new engine reads it NOT DECODED. MM default is a bull nose -> refused (l.87). Offset (F bit 1) refused (l.90) | needs a decision / decode |

### 7. NOT DECODED (this pass)
- init_operation_surface (mccore) - possible post-load patches of op 14.
- MCEvent layout (event type 0x200 / value = 0x8028's wParam: inferred); get_event return 2 (treated as accept).
- FUN_180050820 (asm 18001d47d, missing from the decompile); FUN_18004efc0, FUN_180057d50 (Plot edges); MCReal defaults of control 518.
- Content of flowuup / flowvup / flowudw / flowvdw in the new engine; whether one -13 block = one surface (inferred).
- Why set_flow_surf's one-surface path generates lines after the dialog (FUN_180044510 .. FUN_180046950).
- DAT_1804bf6c6 staleness on the one-surface path (literal reading: last msurf_flow's value; initial 1).
- surf_sel_bits' entity bits 4 / 0x20 (l.21515-21537).
- The MCInt value offset +0x6b70 (inferred).

# Appendix L (decode notes notes_fl2.md, 2026-12-03: FL-2: the extra u ~= 1 lines and the row order; headings demoted)

## FL-2: the second u ~= 1 line on 984 / 985 / 1134 (ref.txt idx 42-44, 49-63) - decode 2026-12-03

Line numbers = decomp/mcmsurf_all.c. The simulator is in sim/ (join_sim.py, search3.py, try1.py, try2.py). It models
merge_surfs FUN_180064f90, find_band_lines FUN_180064640, the mark pass FUN_180066d90, write_surfs_prior_to_band FUN_180067690
and the join. Each unit it handles is one cd50 line or one -13 marker.

### 1. Candidates (a)-(d)

**(a) FUN_18003cd50's first / clamped line or the 1e-6 shift: RULED OUT.**
- Read: l.41593-41722 and l.42546-42590.
- The p19 argument is 0, so cVar29 = 0 and local_1930 = 1 (l.41593-41600): one pass over the lines.
- The p18 argument is 0, so local_1934 = 0 (l.41708-41716), and bVar6 is never reset at l.42548.
- Line constants with flags[0] = 0:
  - The first line is at Ulist[nU], or at hi - 1e-6 on kind 10 (l.41651-41655, 41658-41662).
  - The next lines are at Ulist[nU-1], Ulist[nU-2], ... (l.42559-42567).
  - When the counter reaches -1, Ulist[0] is replaced by lo (l.42576-42581).
  - At the next loop top that value is <= lo + 1e-6, so bVar6 ends the pass (l.41723-41733).
- So the constants are Ulist[nU], ..., Ulist[1], lo: exactly nU + 1 lines and no repeated line.
- On kind 10, Ulist entries at or above the shifted start are skipped (l.41690-41697).

**(b) Zone-end fillers next to a banded row: RULED OUT as a source of a duplicate at the same u.**
- FUN_1800597c0 (l.60292-60458) adds a lo / hi filler only when no copied break lies within 1e-6 of it.
- FUN_180059010 then runs two passes:
  - Pass 1 (l.59955-59996) compares the two entries on each side of each band_zone junction against min(step of the two zones).
  - Pass 2 (l.60018-60053) is **global, not per zone**. It runs over the whole +0x190 list from the end and compares every adjacent
    pair against thr = min(0.001, 0.9 x the smallest step of the zones used in +0x168), the running min at l.60010-60015.
- In each pair closer than the threshold, the A == -1 entry is dropped (rule as in notes_topo2 1).
- So two adjacent entries within thr never both reach cd50.

**(c) Rows of an own (unbanded) zone at u = 1 next to the banded copy:** the same pass-2 rule drops them when they are adjacent
and within thr. An own-zone row SURVIVES only if it is >= thr away in u. Section 2 shows that the join needs a line of exactly
this kind (A == -1) right after the banded u = 1 line.

**(d) Second FUN_1800442a0 call (l.66854): RULED OUT.**
- It sits in FUN_1800616d0 = `CFlowToolPath::ShowBandLines` (assert string l.66859).
- The function writes flowit.tmp for one band, displays it ("Band index = %d, id range %d - %d"), then calls undo_go_back and
  unlinks flowit.tmp (l.66868-66897).
- There is no direct call to 1800616d0 in the disassembly, and no absolute pointer to it in the DLL. The only 32-bit RVA hits are
  probably .pdata entries (inferred). So it is debug only.
- FUN_1800442a0 is called once per surface, with the whole +0x190 list, from FUN_180054120 (l.56570-56650).
- FUN_180059c10 (called after FUN_180059010, l.56490) only refills +0x1b8, the other-direction list.

### 2. What the join does with an extra line (new: retag / re-read)

Facts read:
- **Everything the main loop writes gets C = K and D = 1**: merged lines and as-is chains alike (l.69528-69548). The flags are
  rewritten too: -11 becomes 0; -12 and -2 become -1, except that the last stays -2.
- write_surfs_prior_to_band writes its flushed pairs to O with **C = K and D = 0**, keeping A and B (l.70640-70651: local_78 = K,
  D taken from the pair read, which was 0).
- It flushes **every D == 0 pair** from the first pair with C == g.C up to g's chain, whatever that pair's A or C is. This
  includes fillers (C = -1) and unbanded rows that lie between the block start and g (l.70613-70651).
- The file swap and termination (l.69042-69075, 69722-69738):
  - Each pass renames flowit.tmp to flowit2.tmp (I) and writes a new flowit.tmp (O).
  - If the pass changed nothing (bVar3 false; bVar3 is set by joins or zero-length drops, l.69188/69288/69352/69485), O is deleted,
    I is renamed back, and the loop stops.
- A chain read in the main loop whose first PC has A == -1 or D != 0 is copied as-is (l.69141-69151, LAB_180065dd7). So in a pass
  >= 2 the main loop re-copies any group member that lies in the K region after the seed (everything there has C == K).
  That path does not trigger with the inputs below; it only matters if a pass >= 2 finds a seed.

**Simulation result (sim/try1.py, try2.py)**, with:
- block order 983, 984, 985, 1131, 1134, 982;
- each block's lines running u = 1 to u = 0;
- rows 1..10 with one shared (A, B) per row;
- 1131 rows 0 and 10 as fillers;
- rows 0 of 982, 983, 984, 985 and 1134 with one shared key.

| per-block row 0 on 984 / 985 / 1134 | result |
|---|---|
| one banded line (notes_topo2) | no duplicates (5 of 6 runs) |
| banded line, **then a line with A == -1 (unbanded 'U': C = own; or filler 'F': C = -1)** | **row 0 merged, then 984 r0, 985 r0, 1134 r0 as three separate lines, then rows 1..9, row 10, 1131 r0, 1131 r10: all 6 runs** |
| A == -1 line first, then the banded line | the duplicates come BEFORE merged row 0 (wrong) |
| banded line, then a second banded line with another key | a second merged chain 984+985+1134 (wrong) |

Mechanism, pass 1:
1. While 983 row 1 is processed, write_surfs_prior_to_band handles g = 984 / 985 / 1134 row 1.
2. For each g it starts at the first C == g pair, which is row 0 (consumed, D = 1, skipped).
3. It then flushes the unconsumed A == -1 line that sits between row 0 and row 1 into O, before M(row 1).
4. These lines are separate -2 lines in g order, i.e. file order 984, 985, 1134.
5. Because a filler also has D == 0, a C = -1 filler there is flushed as well. The two types give the same output.

Pass 2 finds no D == 0 && A != -1 pair. What the seed loop l.69082-69088 does at EOF is NOT DECODED: it has no EOF exit as
decompiled. The simulator ends the passes there.

**982's position:**
- The observed row 0 (and row 10) starts with 982 and continues 983 -> 1134.
- That needs the prepend rule last(982) -> first(983) < E. E = FUN_180047e00 (l.47152): op 14 uses op+0x12e0 (record 0x1348 = 0.0 in
  PROJECTBLEND), so E = op+0x11d8 (record 0x1240, value not checked).
- With E smaller than that gap the line comes out [983..1134 | 982] (sim, "E small"), which does not match.
- The NCI's two-step at 982/983 in rows 0 and 10 (idx 10-12, 428-430) still reads like a link between separate pieces. Joined vs -1
  piece at that one junction: open (inferred conflict; stage-2 behaviour on a joined 0.0022 segment not decoded).

### 3. Oracle line list rule (flowit.tmp, per block, in file order 983, 984, 985, 1131, 1134, 982)

| block | lines in file order (u descending, flags[0] = 0) | keys |
|---|---|---|
| 982, 983 | u = 1.0, 0.9, ..., 0.0 (11 lines) | (A, B) = (band of the row, line); C = own |
| 984, 985, 1134 | u = 1.0 (banded), **then one extra line at u ~= 1 with A == -1** (B = own line no., C = own; or a filler with C = -1), then 0.9 .. 0.0 | as 982 for the banded lines |
| 1131 | u = 1.0 filler, 0.9 .. 0.1 banded, 0.0 filler | fillers A = B = C = -1 |

Notes on the rule:
- Every banded row k has the same (A, B) on all six surfaces (row 0 on five; 1131 row 0 is a filler).
- 1134's row 10 is zero length: the observed row 10 ends at 985, and the zero-length drop is at l.69156-69196.
- The simulator reproduces the line structure of all 6 runs (try2.py "E big", U or F).
- The simulator gives no geometry. The directions and links come from stage 2 (notes_post 7.2).

**Origin of the extra line: NOT DECODED.**
- The geometry needs |du| x w < 5e-6 (x prints 0.00000). That is far below min(0.001, 0.9 step).
- So pass 2 of FUN_180059010 can keep it only if:
  - thr has collapsed, i.e. a zone with a tiny step is in this surface's +0x168 (for example a sliver band_zone at the top end of
    the u range); or
  - the extra line does not come from +0x190 at all.
- That it occurs only on the three 10-division surfaces (the winning 0.1 step) points to their own zones (inferred).

Next check: dump +0x190 / +0x168 / the zone steps of 984 in the oracle (or flowit.tmp before the join).

**Dependence on the span assumption** (2 x 4 and 2 x 5 equal spans):
- The join result depends only on the keys and the block order.
- The spans decide which band wins and therefore the shared keys: equal steps of 0.1 are needed for one key family (notes_band 4).
- The extra line's origin probably depends on the spans (sliver zones and their steps), but that is not decoded.

---

# Appendix M (decode notes notes_bull.md, 2026-12-03: non-ball tools: make_raw_flowlines FUN_1805851e0 / FUN_18059c680, FUN_18003cd50 tip, gouge; headings demoted)

## Flowline (op 14) with a non-ball tool (bull D 10 r 4, flat r 0) - decode notes (2026-12-03, complete for Q1-Q4; open items at the end of Q4)

Sources: "l.N" = decomp/mcmsurf_all.c; "core l.N" = ~/mastercam-re/work/sc3/flow_core.c; "asm X" = x86_64-w64-mingw32-objdump of
~/mastercam-re/files/mccore.dll (addresses 18xxxxxxx in mccore) or mcmsurf.dll (1800xxxxx in mcmsurf); dumps kept in this folder
(a51e0.s = FUN_1805851e0, c680.s = FUN_18059c680, mrf_c700.s = make_raw_flowlines' calls, f6740.s = FUN_1800666b0/FUN_180066740).
Constants read from the DLL file (.rdata): 0x180cf3ae8 = 0.5, 0x180cf3af8 = 1.0, 0x180cf3b08 = 2.0, 0x180cf3b10 = 3.0,
0x180cf3b70 = abs mask, 0x180cf3b80 = -0.0 (sign flip), 0x180d06378 = 0.9; ?tol@@3NA 0x1812b5b58 initial 5e-05 (.data, runtime value
may differ); 0x181378be8 = .bss (= cur_op 0x181377a10 + 0x11d8, i.e. op record 0x1240 total tolerance, as the port already has).
IAT: thunk 180b930bc = cos, 180b930ce = sin, 180b93748 = tan, 180b930d4 = sqrt (names read from the import table).

### Q1. make_raw_flowlines for a tool with R - r > 0

#### 1.1 How p3 / p4 enter (asm mccore 18058bf80.., 18058c700..18058c88c)
- Prologue asm 18058c00b / 18058c00f: xmm15 = p4 (= R - r), xmm10 = p3 (= r).
- FUN_180581f00's offset (asm 18058c700..18058c720): xmm1 = p4 + p3, negated (xorps -0.0) when side == 0, + [rbp+0x48] (off0)
  -> **offset = (side ? +1 : -1) (r + (R - r)) + off0 = +-R + off0** for any tool: the scallop / chord measure runs on the R offset of
  the base, not on a tool-centre surface, for a bull too.
- Then (asm 18058c7df..18058c7f0) **if p4 > 2.0 x ustep** (comisd xmm0 = ustep x 2.0 vs xmm15; jbe skips): FUN_1805851e0 is called
  (asm 18058c7f6..18058c87c) with
  cl = side, **xmm1 = (side ? +p3 : -p3) + off0 = +-r + off0**, r8 = the base ent ([rbp-8]), xmm3 = ustep (only ustep - no vstep, no
  modes), [0x20] nsu, [0x28] nsv, [0x30] u knots ([rbp-0x20]), [0x38] v knots ([rbp-0x40]), [0x40] u0b, [0x48] u1b, [0x50] v0b,
  [0x58] v1b (xmm13/14/11/12 = the box, asm 18058c255..18058c2dc), [0x60] Su, [0x68] Sv, [0x70] Lu, [0x78] Lv (the same arrays
  FUN_180581f00 just filled), [0x80] [rbp+0x28] (not read by FUN_1805851e0, see 1.2).
  A 0 return (Esc pressed) sets *fail = 1 and leaves (asm 18058c881..18058c88c).
- The condition does not test the modes: it runs in pass A (ustep = the mode-0 step 0.9 tol) and pass B (ustep = steps[dir]; dir 1:
  ustep = the scallop height, dir 0: 0.9 tol). Pass C (p3 = p4 = 0) never runs it. For D 10 r 4: p4 = 1 > 2 x step always -> it runs.
- For a flat end (r = 0): p3 = 0, p4 = R: FUN_180581f00 on the +-R offset, FUN_1805851e0 on the +-0 (+ off0) offset = the base surface.

#### 1.2 FUN_1805851e0 (asm mccore 1805851e0..180585850; core l.742-1016 - the decompile loses the stack args, the asm is used)
Args: cl side (unused), xmm1 offset, r8 base ent, xmm3 step, stack 5.. = rbp+0x3a0.. (nsu 0x3a0, nsv 0x3a8, uK 0x3b0, vK 0x3b8,
u0b 0x3c0, u1b 0x3c8, v0b 0x3d0, v1b 0x3d8, Su 0x3e0, Sv 0x3e8, Lu 0x3f0, Lv 0x3f8).
```
EnableEvalSurfBaseSurfCache(true)                           # 1805852a8
S8 = kind 8 copy of base ent+0x68 (0xe8 bytes), +0 = 8, +0xb0 = offset, +0xb8 = ent+0x20   # 1805852ae..180585345
U0, U1, V0, V1 = S8 +8, +0x10, +0x18, +0x20 (the base's own range); du = (U1-U0)/nsu, dv = (V1-V0)/nsv
for i < nsu:   (uK: FUN_18058aa60 = span_of -> ucur, du)                      # 1805853d3
  for j < nsv: (vK: span_of -> vcur, dv)                                       # 180585431
    if KeyPress(0x1b): return 0                                                 # 180585469
    if u1b < ucur or ucur + du < u0b or v1b < vcur or vcur + dv < v0b: next     # 18058547c..1805854c8
    a = du/3, b = dv/3, uc = ucur + a, vc = vcur + b                            # 1805854ce..1805854ed
    P0 = eval_surf(S8, 2, uc, vc); P1 = eval_surf(S8, 0, uc + a, vc); P2 = eval_surf(S8, 0, uc, vc + b)   # 180585518 / 545 / 572
    c1 = |P1 - P0|, c2 = |P2 - P0|                                              # 180585577..18058560d
    best = 0, S = 1.0, L = 0; dir = (1, 0)
    FUN_180585d10(P0, dir, a, k 0, step, c1, S8, uc, vc, &best, &S, &L)          # 1805856ab (= the port's corner_len)
    LU = 3 L, rU = LU / S, SU = S                                               # 1805856b0..1805856c8
    best = 0, L = 0, S = 1.0; dir = (0, 1)
    FUN_180585d10(P0, dir, b, k 1, step, c2, S8, uc, vc, &best, &S, &L)          # 180585755 (step = the same ustep)
    LV = 3 L; if LV / S > Lv[j] / Sv[j]: Sv[j] = S, Lv[j] = LV                  # 18058575a..180585795
    if rU > Lu[i] / Su[i]:               Su[i] = SU, Lu[i] = LU                 # 18058579a..1805857c1
ClearEvalOffsetSurfBaseSurfCache; return 1                                     # 180585831
```
So: a chord-tolerance (sagitta = step) count on the middle third of every cell of the +-r offset surface (the corner-circle-centre
offset), scaled x 3, that only raises a span's L / S ratio. It is FUN_180585d10 for both directions (never FUN_18059c680), step =
ustep for both, no corner insets, no diag / flat_cells. It writes Su/Lu/Sv/Lv in place: the following counts (ceil(L/S), merge_counts,
params_of) see max(FUN_180581f00's ratio, this ratio). The port's corner_len(c, D, dir, span, k, step, chord, u, v, best, S, L) has
the same argument list; it needs a Ctx whose offset is +-r (+ off0) instead of +-R.

#### 1.3 FUN_18059c680, every branch (asm mccore 18059c680..18059c9e0; tess_asm.txt for the calls)
Args (asm): rcx eval (D[0..]), rdx corner normal (**never read**), xmm2 h = the inset span (spilled to [rsp+0x1c0]), r9w k,
[0x1d0] mode, [0x1d8] w = step, [0x1e0] chord, [0x1e8] surf (not read), [0x1f0] e1, [0x1f8] e2, [0x200] best, [0x208] S, [0x210] L.
Globals: cf4 = cur_op+0x2e4 tool type (MCToolType, formats/tooltypes_mill.tsv: 10 flat, 11 ball, 14 Slot Mill, 19 bull),
cf6 = +0x2e6 shape class, cf8 = +0x2e8 D, d00 = +0x2f0 corner r.
Shape class: correct_mill_type (decomp/mccore_tooladd.c l.8663-8685) acts only on types 10 / 11 / 19 ((t-10) & 0xfff6 == 0, t != 0x12):
D - tol <= 2r -> int 0x2000b (type 11, class 2, r := D/2); else r > tol -> 0x10013 (type 19, class 1); else 10 (type 10, class 0).
**D 10 r 4 -> type 19, class 1; r 0 -> type 10, class 0.** Other types keep their stored class.
Which e1 / e2 (tess_asm.txt 180582b8e..180582d31 k 0, 180582f99..180583141 k 1):
- k 0 (u): A (AB, AC), C (CD, AC), B (AB, BD), D (CD, BD)
- k 1 (v): A (AC, AB), B (BD, AB), C (AC, CD), D (BD, CD)
i.e. **e1 = the corner's edge chord in the direction being counted (k), e2 = its edge chord in the other direction** (on the +-R offset,
AB = A - B etc.). For the stepover direction (mode 2): e1 = across the cut, e2 = along the cut.
```
if mode == 2:                                                       # 18059c700
    A = P3D::Convert(GetActiveMatrix(Planes, out, 1) + 0x68)        # 18059c70f..18059c73d (r8d = 1; default (0,0,1) at [rsp+0x20])
    D = cf8; R = 0.5 D; h = w                                       # 18059c743..18059c758
    w0 = 0                                                          # xmm6 = xmm10 = 0 (18059c6dc)
    if cls != 0:                                                    # 18059c769
        w0 = (h < R and (q = R^2 - (R-h)^2) > 0) ? 2 sqrt(q) : D    # 18059c76e..18059c7ac  (R = D/2, NOT r)
    wt = w0
    if cls != 2 or type == 0xe:                                     # 18059c7b0..18059c7be
        a = FUN_18023a2c0(e1, A)          # acos(clamp(e1.A / (|e1||A|), -1, 1)) (mccore_filter.c l.3924; tail jmp asm 18023a3af)
        if |cos a| < tol or |sin a| < tol: wt = D                   # 18059c7d9..18059c80c, 18059c834
        else: t = |tan a|; wt = (t^2 + 1) * (h / t)                 # 18059c80e..18059c82e  (= h / (|sin a| |cos a|))
        b = FUN_18023a2c0(e2, A); c = |cos b|                       # 18059c838..18059c84f
        if c >= tol and (h' = h / c) < R and (q = R^2 - (R - h')^2) > 0 and 2 sqrt(q) < wt: wt = 2 sqrt(q)   # 18059c853..18059c897
        if cls == 1 or (type == 0xe and cls == 2):                  # 18059c89a..18059c8ae
            d = |w0 - wt|
            if d > tol:                                             # 18059c8bc
                e = r * d / R                                       # 18059c8c3..18059c8cf (r = cur_op+0x2f0)
                wt = (w0 > wt) ? wt + e : w0 + e                    # 18059c8d3..18059c8e3 (i.e. min(w0, wt) + e)
    w = min(wt, D)                                                  # 18059c8e8..18059c8f8
else:
    w = step                                                        # 18059c8fe
w = max(w, [0x181378be8])                                           # 18059c907 (op+0x11d8)
Lc = |D[k+1]| * h_span / 0.9; L = max(chord, Lc)                    # 18059c918..18059c96b
if L / w > *best: *best = L/w, *S = w, *L = L                       # 18059c96e..18059c998 (strict >)
```
"tol" = the global ?tol@@3NA (0x1812b5b58). Note the comparisons: |cos a| < tol (ja on comisd tol, |cos|) -> D; the second test
is c >= tol (jb skips when c < tol).
- **Bull (class 1, type 19)**: w0 = the ball formula with the full R = D/2; then the two angle terms; then the blend
  w = min(w0, wt) + r |w0 - wt| / R (when |w0 - wt| > tol), at most D.
  Horizontal stepover chord (e1 perpendicular to A: |cos a| < tol) -> wt = D unless the e2 term applies. If e2 is horizontal too
  (|cos b| < tol), no e2 term: wt = D -> w = w0 + r (D - w0) / R (the bull on a flat floor: almost D).
- **Flat (class 0, type 10)**: w0 = 0 (no ball term), wt from the angle terms, no blend, w = min(wt, D).
- **Ball (class 2, type 11)**: skips the angle block: w = min(w0, D) (what the port has).
- **Slot mill (type 14) with class 2**: takes the angle block and the blend (not our case).
- The corner normal (rdx) is not used in any branch.
- The port's sc_step: correct for class 2 / type != 14; for the bull it needs the angle block + blend, with A = the tool axis
  (Top plane: (0, 0, 1)), e1 / e2 per the table above, tol = the system tol, r = corner r, R = D/2.
- GetActiveMatrix(.., 1): the plane number 1 and the row +0x68 = "the tool plane Z": taken from formats/surf_flowline.md B 3.2,
  not re-checked here (the default (0,0,1) is overwritten by the Convert). For the Top tool plane both give (0,0,1).

#### 1.4 Where R and r come from (the CFlowToolPath path the port follows)
- l.197529-197545: FUN_180044c70(R = op+0x2e8 x 0.5, r = op+0x2f0) (D modified only for tool type 0xc, chamfer mill).
- msurf_flow keeps xmm0 / xmm1 in xmm9 / xmm10 (asm mcmsurf 18004d559 / 18004d55d) and calls FUN_1800666b0 (18004d5aa) without
  reloading them; FUN_1800666b0 passes xmm0 / xmm1 to FUN_180066740 (1800666e4..1800666f8), which keeps p1 = xmm6, p2 = xmm7 and calls
  FUN_180058390(.., xmm1 = p1, xmm2 = p2) (1800667f3..1800667fe), FUN_180045b20(.., xmm2 = p1, xmm3 = p2) (180066896..1800668a1),
  FUN_180054120(ctx, p1, p2) (1800668f8..180066903) and FUN_180044a10(.., [0x20] = p1, [0x28] = p2) (18006699b..1800669b4).
  (That msurf_flow's xmm0 / xmm1 are FUN_180044c70's R / r: through FUN_180044c70, not re-read here.) So p1 = R, p2 = r, and
  FUN_180040a90(.., p2, p1 - p2) gives make_raw_flowlines **p3 = r, p4 = R - r** (fl C 4.2, as the port has).

#### 1.5 What the port needs (mcpartline_mesh.c plm_raw_flowlines / steps_581f00 / sc_step)
1. Drop the "!in->ball" and "p4 > 2 ustep" refusals.
2. sc_step: add the class != 2 (or type 14) angle block and the class 1 blend exactly as 1.3 (inputs: type, class, D, r, the tool
   axis A, tol = mc_systol.tol, the corner's e1 / e2 = the edge chord vectors per the table in 1.3 - steps_581f00 computes dAB etc.
   as lengths only; it needs the vectors A - B, C - D, A - C, B - D of the inset corner points on the +-R offset).
3. After steps_581f00 and before the counts, when p4 > 2 x ustep: the FUN_1805851e0 pass (1.2) on a Ctx whose offset is
   (side ? +p3 : -p3) + off0, step = ustep for both directions, updating Su/Lu/Sv/Lv in place.
4. Class: the record's int at 0x34c (= op+0x2e4) is type | class << 16 (edit_operation calls correct_mill_type on cur_op+0x2e0 for any
   tool op: decomp/mccore_edit_operation.c l.1212); 0x34e = the class. Or recompute with correct_mill_type's rule (1.3). Whether the
   defaults' op-14 record already holds 0x10013 for the MM bull: not checked (read 0x34c..0x34f of the default op).

### Q2. FUN_18003cd50 tip for a non-ball tool (l.41536-41548, l.42174-42345; asm mcmsurf cd50.s)
Setup: rho = r + stock (local_1788 = p7 + p9), Fr = R - r (local_1940; also [rbp-0x58], asm 18003cfc0..18003cfd9), A = view_to_world
((0,0,1), GetActiveViewNo(1)) (the tool axis), flat = (1e-6 < F) with F = FUN_180045440() = (tool type 0xe = Slot Mill and op not
0x2d / 0x70 / 0x6e) ? tp_tool D - 2 op+0x2f0 : 0 (l.45490-45518) -> **F = 0 for the bull (19) and the flat (10).**
DAT_1804e38d3: set only through FUN_180045920 (l.45686), called by bnci_surface (l.12114) and FUN_1800135a0 (l.13323) with
(op type == 0x2d / 0x70 / 0x6e) -> **0 for op 14**; FUN_1800448f0 clears it for the boundary passes (l.45172).
Per sample (op 14, DAT_1804e38d3 = 0):
```
P, Su, Sv = eval_surf(surf, 1, u, v); N = calc_surf_unit_norm(...)        # l.42178-42180
if R - r > 1e-6:                                                         # l.42183
    Np = N - (N.A) A
    if |Np| <= 1e-6: FUN_18003f070(surf, eval, uv, &N, 0.1 (R - r), &A, u0, u1, v0, v1)   # may replace N (below)
s = local_1995 ? -1 : +1          (local_1995 = surf+6 bit 2 XOR rev)
C = P + s (r + stock) N                                                  # l.42234-42239 (stock in the normal term only)
Np = N - (N.A) A; if |Np| > 1e-6: C += s (R - r) Np / |Np|                # l.42241-42262 (no stock in the flat term)
if comp_to_tip: C -= r A                                                 # l.42263-42272 (p7 = r, no stock)
if flat (F > 1e-6): d = N.A (negated when local_1995); |d| >= 1e-6: if d < 0: C -= F A; else (|d| < 1e-6) C -= (F/2) A   # l.42292-42322
```
- **Tip comp Center** (record 0x1239 = op+0x11d1 = 0 -> comp_to_tip = 0, l.340016): C is not lowered: the output is the point on the
  tool axis at the corner-circle plane (tip + r). Tip: C - r A. Nothing else changes.
- **N parallel to A (|Np| <= 1e-6)**: FUN_18003f070 (l.42620-42972, decompile; args from asm 18003e11a..18003e194: rcx surf,
  rdx eval, r8 uv, r9 &N, [0x20] = 0.1 x (R - r) (const 0x1803f04d8 = 0.1), [0x28] = &A, [0x30..0x48] = (u0, u1, v0, v1) = the
  first / last of the u and v lists (the line-constant range shrunk by 1e-6 for kind 10, asm 18003d288..18003d2e6)):
  ```
  H = 0, any = 0
  for each probe (u + du, v), (u - du, v), (u, v + dv), (u, v - dv)  (only when u + 1e-6 < u1 / u - 1e-6 > u0 / ...):
      du = |Su| > 1e-6 ? max(0.1 (R - r) / |Su| x (u1 - u0), 1e-6)
                       : 0.1 (R - r) / max(|P(u +- 1e-6, v) - P|, 1e-6) x 1e-6      (dv the same with Sv and v0 / v1)
      if du > u1 - u0: du = 0.1 (u1 - u0)
      probe inside (u + du < u1 / u - du > u0): N' = unit(calc_surf_unit_norm at the probe);
          if |N' - (N'.A) A| > 1e-6: H += N', any = 1
  if !any: return (N unchanged)
  if |H.x| > 1e-6 or |H.y| > 1e-6 or |H.z| > 1e-6:
      a = (A.N < 0) ? -A : A;  H = unit(H) (FUN_18002dcd0);  Hh = H - (A.H) A
      if |Hh| > 1e-6: h = unit(Hh); N = sqrt(0.999999999996) a + 2e-6 ((a x h) x a)     # (a x h) x a = h
  ```
  So N becomes +-A tilted by 2e-6 toward the mean horizontal direction of the neighbouring normals; back in cd50 |Np| = 2e-6 > 1e-6
  and the flat term s (R - r) h applies (the rho term uses the tilted N, ~ +-A). With no usable neighbour, N stays and the sample gets
  no flat term (C = P + s rho N). The probe-step arithmetic is from the decompile only (not re-checked in the asm).
- **Flat end (r = 0)**: rho = stock, flat term R, comp_to_tip subtracts 0 (C is already the tip).
- The port's sf_tip (cam3d_sflow.c l.46-54) has only P + s (rc + stock) N and z -= rc: it needs the Np flat term, the FUN_18003f070
  case and a comp_to_tip switch (Center = no subtraction); A = (0,0,1) for Top.

### Q3. Stage 2 / gouge check with a non-ball tool
- **Max short gap** (FUN_18007abe0 l.81162-81193): op 14 takes the else arm (flag op+0x12a8 = rec 0x1310, dist op+0x12b0 = rec 0x1318,
  h op+0x12b8 = rec 0x1320). `if flag == 0: X = D/2 (op+0x2e8 x 0.5); if h < X: X = 2 sqrt((2X - h) h)` -> **gap = pct x
  2 sqrt((D - h) h) with the full D for every tool shape** (no r, no class). Port detail: when h >= D/2 the gap is pct x D/2 (X keeps
  D/2: the assignment is inside the condition), not pct x h as cam3d_sflow.c l.149 has; distance stepover: pct x rec 0x1318.
- FUN_180076030 (l.78350-79226), FUN_180140d80 (l.209786-209965), FUN_180064f90, FUN_180054120, FUN_180058390, FUN_18003c360,
  FUN_180040a90: a token scan (op+0x2e4 / 0x2e6 / 0x2e8 / 0x2f0, tool_manager, stock, the R / r globals) finds only
  msurf_max_short_gap (l.79169) - no tool-shape branch seen. (Scan, not a full read.)
- **Machine model for the gouge check** (FUN_18012a310 l.197295-197414): op 14 takes the else arm (r = op+0x2f0, D = op+0x2e8),
  build_machine_model(0x15c, chord, r, D, 0, 0, 0, 1, stock, chk, ..) for every tool -> make_surf_model(d = r + stock, h = D/2 - r)
  (fl J 1). For a bull h = 1 > 2 x tol: make_surf_model also reaches FUN_1805851e0 (the port refuses it at mcpartline_mesh.c
  l.1390, "h > 2 tol"); 1.2 decodes that function (its caller-side arguments inside make_surf_model were not re-read here).
- **FUN_180078180 tool model** (l.80020-80060): stock' = max(stock, -r); tube = r + stock' (0 when <= P_ = DAT_1804e6568);
  flat = (2 stock' + D)/2 - tube (0 when <= P_, then tube = (2 stock' + D)/2). D657a = tube > P_, D657b = flat > P_.
  Bull D 10 r 4 stock 0: tube 4, flat 1. Flat end: tube 0 (D657a off), flat = R + stock'. The uVar -> r / D mapping there is fl J's
  inference (not re-read). FUN_18003c9d0 gets (side, D = 2 p1, r = p2, stock) (l.45235; p1 / p2 from 1.4).
- **FUN_18007d780** (l.82581-82661), drive vertex: P += -+K N (K = 2.01 chord); N flipped per the side; P += tube N (D657a);
  **flat (D657b): nx = |N.x| > P_ ? N.x : 0, ny likewise; if either: P.xy += flat (nx, ny) / |(nx, ny)|; z untouched** (no flat shift
  for a vertical-normal vertex). The ball has flat = 0.
- FUN_180071770 (the second edge / corner pass, NOT DECODED) runs only when FUN_18007b660's 5th argument is set: FUN_18003c9d0 passes
  param_5 = (type in {14, 16, 18}) (l.41166-41172), and FUN_180078180 narrows it (asm mcmsurf 18007849a..18007852b: [rbp-0x20] =
  param_5 && tool found && type 0xe / 0x12 with radius tests, else 0; op 8 -> r12d; passed at 180079330) -> **0 for flat (10),
  ball (11), bull (19)**.
- Edge / corner tubes (FUN_180070d60 -> FUN_18006b150 / 18006b400 / 18006d7f0 / 18006d320) use tube / flat but their geometry is
  NOT DECODED (fl J 4.4). The slice / contact solve FUN_180072740: NOT READ.
- Port: the gouge height field call sr_hf_tip(H, x, y, Fo = 0, Rb = R, stock - 2.01 tol) (cam3d_sflow.c l.321) models a ball of R;
  the Mastercam-shaped analogue for a bull is Fo = flat = R - r, Rb = tube = r + stock' (FL-3 is ours anyway; label it).

### Q4. Other non-ball special cases on the op-14 path
- No refusal of non-ball tools found: FUN_1800135a0's tool-shape warning is for op 0x2e only (l.13274-13277); msurf_flow,
  FUN_180044c70, FUN_180044510, FUN_18004fca0 have no tool-field reads (scan).
- Tool type 0xc (chamfer mill): R from tool_manager's D and the angle (l.197533-197543).
- Tool type 0xe (Slot Mill): F = D - 2r (FUN_180045440), the C -= F A / (F/2) A term (Q2), FUN_18059c680's angle block + blend with
  class 2, the FUN_180071770 pass. Types 16 / 18 (dove / lollipop): FUN_18003c9d0 param_5.
- Flat end (type 10, class 0): FUN_18059c680 w0 = 0 (no ball term; the step comes from the angle terms only, <= D); p3 = 0 so
  FUN_1805851e0 runs on the base surface (+ off0); tip = C.
- Open: the GetActiveMatrix(.., 1) row +0x68 identity (taken from fl B); whether the default MM op-14 record holds class 1 at 0x34e;
  make_surf_model's own FUN_1805851e0 call arguments; FUN_180072740 and the edge / corner tube geometry for tube + flat.

---

# Appendix N (decode notes notes_arrows.md, 2026-12-03: dialog 141: the boundary-pass files, the arrows, Plot edges, Offset; headings demoted)

## Flowline data dialog (141): boundary-pass files, arrows, Plot edges, Offset - decode 2026-12-03

l.N = decomp/mcmsurf_all.c. asm @X = objdump -d -M intel of ~/mastercam-re/files/mcmsurf.dll (c360.asm / msurf_ann.asm in this
folder); "core @X" = mccore.dll. Constants were read from the DLL file bytes (python, PE section map). Read-only pass.
Continues notes_newop.md 2.5 (dialog), notes_new.md 3/4 (the engine), notes_gen.md 4 / notes_join.md 1 (FUN_18003cd50).

### 0. Short answers
1. FUN_180058390 writes, for each CFlowSurf in index (selection) order, one FUN_18003cd50 run into each of the four files: a grid
   "toolpath" over the whole surface (>= 15 lines x >= 15 samples, equal parameter steps), **tool-centre points** (comp_to_tip forced
   off), flags 0 / -1 / -2, closed by one **-13** record. No -100, no -11 / -12, no param_connect records. "up" = normal side as the
   surface's normal flag says, "dw" = the other side (cd50 rev = 1). Files are opened **"ab+"** (append). Details 1.1-1.6.
2. Arrows: DisplayArrow(P, unit dir, reversed = false, 0.1 (cut dir) / 0.05 (step dir), colour -2, true, false); screen-scaled length,
   colour 4 (backgrounds 2 / 10) else 0x56. Plus every line of the file is stored as a **colour 8 spline** on the main level
   (FUN_180045930, missing from notes_newop). Section 2.
3. Plot edges (new engine): every boundary edge of every surface as a **line entity** (store_ent via crate_line), colour
   edge_motion_color (default 9), or surface_motion_color (default 12) when the edge lies inside one of the boundary's connections;
   **point entities** at connection ends (edge_motion_color). Classic: surfhead / surfedge lines by edge type + 4 points per shared
   edge pair. Section 3.
4. Yes. F bit 1 changes the new-engine toolpath in three places: the tool side (cd50 rev), the step lists (zb1 / zb3 instead of
   zb0 / zb2), and the gouge-check pass (FUN_18007b660's side). Section 4.

### 1. The boundary-pass files in the new engine (Q1)

#### 1.1 Who writes and when
- FUN_180066740 (l.69856-69859): `ok = FUN_180056e50(ctx, E) && FUN_180058390(ctx, R, r)` runs in **both** branches; the
  non-interactive branch then deletes the four files (unlink_flow_files l.69861; the function l.52823-52848 unlinks exactly
  flowuup / flowvup / flowudw / flowvdw.tmp). The interactive branch keeps them for the dialog; FUN_180045b20 unlinks at its end
  (l.45892). set_flow_surf unlinks before the analysis (l.21042).
- R, r = FUN_180058390's xmm1 / xmm2 = R = D / 2, r = corner radius op+0x2f0: FUN_180066a30 is called from the Plot edges button
  with xmm1 = op+0x2e8 x 0.5 (constant 0x1803eb810 = 0.5), xmm2 = op+0x2f0 (asm @180037344-18003736b) and passes them on as
  FUN_180058390's (param_2, param_3) (l.69924); the analysis call passes FUN_180066740's own (param_1, param_2) (l.69859), = msurf_flow's
  (D/2, corner radius) per notes_post 5 (l.197530-197545, not re-read).
- **Files are appended**: FUN_18003c360 opens each with mode string 0x1803f3ed4 = **"ab+"** (Ordinal_310(local_2c38, &DAT_1803f3ed4),
  l.41069; SysFile::Open(.., 0x40) asm @18003c6e1-18003c727). Nothing in FUN_180058390 / FUN_18003c360 / FUN_180056e50
  (l.58279-59005 has no unlink) clears them. So each surface adds one block per file, and a **re-run appends again** (see 3.1:
  Plot edges with a changed edge tolerance re-runs FUN_180058390 without unlinking - literal reading; I found no unlink on that path).

#### 1.2 Per-surface loop (FUN_180058390 l.59357-59485, verified)
For CFlowSurf i = 0 .. n-1 (ctx+0x28 array order = selection order; list index start + i), stop at the first failure (`while ok`):
```
dir = max(CFlowSurf+0x80, 0)                                      // l.59446-59450
s   = ((DAT_1804e6378 & 1) == dir)                                 // F = generation-time rec 0x1342 global, l.59451
flags[dir]   = (+0x82 == ((DAT_1804e637c & 1) ? -1 : +1))          // l.59457-59461
flags[1-dir] = (+0x84 == ((DAT_1804e637c & 2) ? -1 : +1))          // l.59462-59466
FUN_1800448f0(start+i, L, s, flags, |L|, start, surf = ent+0x68, R, r, flat = FUN_180045440(), 1, &CFlowSurf+0x88, &ok)   // l.59467-59477
```
FUN_1800448f0 (asm @1800448f0-180044a09, the decompile's void stub is wrong): saves comp_to_tip / DAT_1804e38d3 / msurf_disp_inters
(0x1804d6f80), **sets all three to 0**, calls FUN_18003c360(a1, a2, a3, a7 surf, a4 flags, R (a8), r (a9), flat (a10), &steps,
a11 = 1, a12 = G block, a13 = ok) (asm @180044943-1800449dc), restores them (asm @1800449e1-1800449fe). a5 / a6 unused.

**Seed orientation makes the flags G-independent.** FUN_180062d00 sets every seed (dir == -1) to dir = F & 1, +0x82 = (G & 1) ? -1 : +1,
+0x84 = (G & 2) ? -1 : +1 (l.67497-67507) and FUN_18005cb60 propagates both signs relative to the neighbour's (notes_new 3: B.82 / B.84
flip with A.82 / A.84). So in FUN_180058390 every seed gets flags = {1, 1} and every other surface gets its orientation relative to its
seed, whatever G is. **The files are written in the G = 0 frame; G only acts in the arrow drawing (2.2).** They do depend on the
generation-time F (dir assignment, s).

#### 1.3 The four passes (FUN_18003c360 l.40933-41117; asm @18003c360-18003c983 = c360.asm)
Pass order and arguments (asm dispatch @18003c4b9-18003c4d2; file names = strings at 0x1803f0490 / 04b0 / 04a0 / 04c0):

| pass k | file | rev (r12b) = cd50 p5 | cd50 p4 = walked parameter | U / V grid | asm |
|---|---|---|---|---|---|
| 0 | flowuup.tmp | 0 | 1 - s | FUN_180040870 (new) | @18003c63c-18003c6c4 |
| 1 | flowudw.tmp | **1** | 1 - s | pass 0's (not recomputed) | @18003c5d4-18003c630 |
| 2 | flowvup.tmp | 0 | s | FUN_180040870 (new; same values) | @18003c540-18003c5cf |
| 3 | flowvdw.tmp | **1** | s | pass 2's | @18003c4d8-18003c534 |

(walked parameter = di: k < 2 -> 1 - s, else s, asm @18003c4a4-18003c4b5; l.41027-41031.) Before each cd50 the flags are copied
(asm @18003c490-18003c4a1). With with_grids (a11 = 1) FUN_180040a90(0, ent, di, steps, rev = r12b, r, R - r, &zb[k], &fail) runs
first (asm @18003c4e0-18003c525 etc.); its output zb[k] is **not** passed to cd50 (it only fills CFlowSurf+0x88.., asm
@18003c83b-18003c95d); its failure (fail byte [rbp-0x80]) -> ok = 0 and the pass is skipped (asm @18003c52a / 18003c97b).
The cd50 call (asm @18003c758-18003c80d):
```
FUN_18003cd50(file, surf, flags_copy, p4 = walked, p5 = rev, p6 = R, p7 = r, p8 = flat, p9 = stock_to_leave (import 0x1803e6968),
              p10 = U, p11 = V, p12 = nU, p13 = nV, p14 = &{1e38, -1e38}, p15 = &{1e38, -1e38}, p16 = NULL, p17 = 0, p18 = 0, p19 = 0,
              p20 = 1, p21 = 1, p22 = 0, p23 = NULL, p24 = ok)
```
(windows: 0x1803ea528 = 1e38, 0x1803eb890 = -1e38, asm @18003c421-18003c440.)
**DAT_1804e3960 = 0 here** (it is set to 1 only after FUN_180058390, l.69866; .data initial value 0 read from the file), so cd50 uses
the plain writer FUN_180269140: no PC records.

U / V (FUN_180040870 l.43313-43412, read): find_base_surface + get_evaluation_grid(base) -> (nu, nv); Nu = max(15, nu), Nv = max(15, nv);
U[i] = umin + i (umax - umin) / (Nu - 1), i = 0..Nu-1, with umin / umax = ent+0x70 / +0x78 (surf +8 / +0x10); V the same over
ent+0x80 / +0x88 (surf +0x18 / +0x20); returned counts nU = Nu - 1, nV = Nv - 1 (last index).

So for a file: walked parameter a = p4, line-constant parameter lc = 1 - a; constants come from V when a = 0, from U when a = 1
(notes_gen 4 "Line set"; l.41622-41641).
**Which parameter a file walks:** f (dialog flags) bit 0 = 0 -> u file (pass 0 / 1) walks 1 - s; bit 0 = 1 -> v file walks s. With
f bit 0 = generation F bit 0 this is always the surface's own dir (the toolpath's cut parameter); toggling Cut direction shows the file
that walks 1 - dir.

#### 1.4 Lines and samples (FUN_18003cd50 with these arguments)
Spiral / rib paths are off: p18 = 0 -> local_1934 = 0 (l.41723-41740), p19 = 0 -> local_1996 = 0, rib count local_1930 = 1
(l.41593-41606), so one line set and then -13. p17 = 0 only matters in those paths (l.41820, 42152) and in 38d3 mode (l.42415).
- **Line order**: flags[lc] != 0 -> first line at list[0], then upward; else from list[n] downward (l.41643-41655, 42559-42590;
  notes_join 1.1). Untrimmed: the constants are exactly the list values. Kind 10 (trimmed): the first / last constants are moved 1e-6
  inward (l.41646-41649) and a counter leaving the range clamps to the end value (l.42584-42590). The line whose constant reaches the
  far end (within 1e-6, l.41749-41760) is the last one.
- **Along a line**: flags[a] != 0 -> samples list[0] .. list[n] of the walked list; else reversed. Every line of a block runs the same
  way (no zigzag). Untrimmed: exactly the list values. Kind 10: cut by the trim loops (notes_join 1.3: entry hit, the list values
  strictly inside, exit hit; extra pieces separated by -1).
- For the seed (flags {1, 1}) the block is: lines at increasing constants, each walked with increasing parameter.

#### 1.5 Point = tool centre, not tip, not the raw surface point (l.42174-42330)
With comp_to_tip = 0 and DAT_1804e38d3 = 0 (both forced by FUN_1800448f0):
```
P = eval_surf(surf, u, v); N = calc_surf_unit_norm(...)              // l.42176-42178 (the drive surface itself)
sg = -1 if ((surf byte +6 bit 2) XOR rev) else +1                    // local_1995, l.41658-41661
C = P + sg (r + stock_to_leave) N                                     // l.42238-42243 (local_1788 = r + stock, l.41539)
if (R - r) > 1e-6:  Np = N - (N.A) A;  if |Np| > 1e-6: C += sg (R - r) / |Np| Np     // l.42245-42277; A = view_to_world((0,0,1), active view) l.41543-41545
                    else FUN_18003f070(...) (degenerate; may set DAT_1804e38d3 -> later samples rho = R, NOT DECODED)   // l.42198-42199
if flat > 1e-6:     d = N.A (negated when sg = -1); |d| >= 1e-6 and d < 0: C -= flat A; |d| < 1e-6: C -= flat/2 A   // l.42304-42330
```
flat = FUN_180045440() (D - 2 r for tool type 0xe, else 0; notes_gen table). **Ball: C = P + sg (r + stock) N** (the ball centre).
**dw files: same with sg negated** -> the tool centre on the other side of the surface (offset by r + stock the other way).

#### 1.6 Record format and flags (FUN_180269140 l.405317-405366)
Each record 0x20 bytes: double x, y, z; int16 flag; 6 bytes (whatever the stack held: local_10 is a short in a 0x20 write).
A record is **skipped** when every coordinate differs from the last written one by < tol (strict, *tol_exref) **and** the flag is the
same (l.405330-405336). cd50 resets that "last written" to (1e38, 1e38, 1e38, flag 0xd8f0) at its start (FUN_180229610 called
l.41546; FUN_180229610 body read), so dedup works within one surface's block. Flag 0 becomes -4 when DAT_1804e6376 is set
(l.405349-405351; that global is cleared by any write other than -3 / a -2 with it set; not set by cd50 in this mode - but its value on
entry is whatever the previous writer left: NOT CHECKED).

Flags in a boundary file (DAT_1804e3960 = 0):
| record | flag | where |
|---|---|---|
| each sample | 0 (the -11 test `W[0] <= c <= W[1]` cannot hold with W = {1e38, -1e38}) | l.41684-41690, 42345, 42596-42599 |
| trim piece exit, more pieces follow | the last point again, **-1** | l.42487 |
| line end | the last point again, **-2** (-12 only if c inside W2: impossible) | l.42535-42540 |
| after the last line | last written point, **-13** | l.42611 |
| 38d3 mode only (FUN_18003f070 set it) | per sample 3 records P, C, tangent, flag -55 (0xffc9) | l.42420-42437 |
A line with < 2 trim hits writes nothing (notes_join 1.2). No -100 anywhere (the readers stop at EOF). One block per surface per file.

#### 1.7 What the arrow code then sees (port recipe)
For each surface i in CFlowSurf order, for the file chosen by f:
1. a = walked parameter (1.3), lc = 1 - a; flags from 1.2 (seed {1, 1});
2. grid lists from FUN_180040870 (15+ equal steps over the surface's (trimmed surface's) uv box);
3. lines in the 1.4 order, points by 1.5 with sg from the surface normal flag XOR (f bit 1);
4. dedup, -1 / -2 / -13 as 1.6.
"First line" = the first written line of the block (lowest constant for the seed); "second" = the next; "last-but-one / last" = the
last two written lines. Lines that write nothing (trim) are not lines. The arrow code dedups again with dist > tol (2.2).

### 2. The dialog drawing (Q2)

#### 2.1 FUN_180037b90 (l.37927-37980) per redraw
File by dlg+0x1556 (f): 0 flowuup, 1 flowvup, 2 flowudw, 3 flowvdw (l.37946-37962); opened with mode DAT_1803ee55c (not read),
SysFile::Open(.., 0x40). Then:
1. **FUN_180045930(file, &ok)** (l.45694-45775) - missing from notes_newop: reads every record (rd_temp_pt l.400253, 0x20 bytes)
   and collects points (skipping a point within <= tol of the previous, l.45750-45757); a flag -1 / -2 ((flag + 2) unsigned < 2) or
   -13, or the spline-node capacity, ends the run; a run of >= 2 points becomes **make_spline_from_pts(pts, n, colour 8, main_level,
   0, .., 0, .., 0, &eptr, ok)** (l.45739-45742; signature from the mccore export ?make_spline_from_pts@@YAXQEAVp_3d@@JEHFAEAV1@F1D..).
   I.e. every line (and every trim piece) of the file is stored as a **colour 8 spline entity on the main level**. At capacity
   (get_max_n_spline_pts) warning 0x14e4 once (l.45731-45735). Esc stops (l.45760-45764).
2. If the open failed: Close + FUN_180037110 (undo_go_back + EraseArrows(true), l.37470-37480).
3. SetPosition(0); **FUN_180037470(dlg, file, G = dlg+0x1558, &ok)**; Close.
Every toggle handler calls FUN_180037110 (undo_go_back = removes the previous splines, EraseArrows(true)) then FUN_180037b90
(l.37578 / 37594 / 37606 / 37618); OnInitDialog calls FUN_180037b90 (l.37635). The dialog runs inside UndoTransStart (FUN_180045b20 l.45810),
which is how undo_go_back removes the stored splines (inferred from the pairing; undo internals not read).

#### 2.2 FUN_180037470 (l.37658-37920) - arrows
set_disp_mult_arrows(1) (l.37704). Buffers: nodes1 = CSplineNodeMgr::get_spline_nodes1 ("prev"), nodes2 = get_spline_nodes2 ("cur").
Per block (until -13; the outer loop restarts after each block and ends at EOF: rd_temp_pt leaves the flag at its last value -13 and
clears ok, l.37706-37714 / 37758-37765):
- record flag != -2 while collecting: append to cur if cur is empty or dist to cur's last point > tol (strict, l.37716-37742).
  -1 records are therefore ordinary points (normally the duplicate exit point -> dropped by the dist test); the next trim piece continues
  the same polyline.
- flag -2 (or cur at capacity): cur with < 2 points is discarded (count 0); else if a previous line exists and G < 2: stop collecting
  for this block; else mark "shift" - the next point first copies cur to prev (l.37719-37728, 37744-37755).
  Result: G < 2 -> prev = line 1, cur = line 2; G >= 2 -> prev = last-but-one, cur = last line.
- At -13, with P = position, d = unit direction (normalised; zero vector stays 0, FUN_18002dcd0):
  | G | P | long arrow (0.1) dir | short arrow (0.05) dir | count check |
  |---|---|---|---|---|
  | 0 | prev[0] | prev[1] - prev[0] | cur[0] - P | none (l.37766-37828) |
  | 1 | prev[n-1] | prev[n-2] - P | cur[m-1] - P | n > 1 and m > 0 (l.37830-37851) |
  | 2 | cur[0] | cur[1] - cur[0] | prev[0] - P | none (l.37854-37895) |
  | 3 | cur[m-1] | cur[m-2] - P | prev[n-1] - P | m > 1 and n > 0 (l.37897-37915) |
  G = 0 / 2 have no count check: a block with one line (or none) reads whatever the buffers hold from earlier (stale) - literal reading.
  With G < 2 and only one line, prev is never filled for this block (count 0) and the old buffer is used.

#### 2.3 FUN_180037080 / DisplayArrow
FUN_180037080(dlg, P, d, long) = DisplayArrow(P, d, false, long ? 0.1 : 0.05, -2, true, false) (l.37441-37453).
DisplayArrow (mastercam @1801fda20, decomp/surfedit/mc_arrows.c l.175-215): colour -2 is not in the erase range (-4 / -3), so: an
identical arrow (FUN_1801feed0 match) gets its refcount + 1 and nothing is drawn; else FUN_1801ff3a0 (mc_arrows.c l.881-986):
- direction as given (reversed flag false);
- colour -2 -> **4 when gr_back_color is 2 or 10** ((gr_back_color - 2) & 0xf7 == 0), else **0x56**; Wd_colors palette index;
  alpha 0xff (param 7 false);
- **length = get_x_scr_scl() x (0.1 or 0.05) x view +0x760** (screen-relative, not model units);
- head size parameter 8 - (int)(len x -5 / 0.1) -> 13 for 0.1, 10 for 0.05 (cap 0x12) (GrArrow ctor arg);
- a GrTemp object (AddGrObject), not a database entity; erased by EraseArrows.
The arrow drawing is per block = per surface (1.1: one block per surface per file).

### 3. Plot edges (Q3)

#### 3.1 New engine: FUN_180066a30 (l.69913-69930) -> FUN_180057d50
Handler asm @180037330-18003736b: DAT_1804bf6c6 != 0 -> FUN_180066a30(xmm0 = E = dlg+0x2168, xmm1 = op+0x2e8 x 0.5, xmm2 = op+0x2f0).
It does not call FUN_180037110 or FUN_180037b90 (no undo, no arrow redraw).
FUN_180066a30: only when DAT_1804e6318 (the live ctx, set around the dialog l.69895 / 69903) != 0; if |E - FUN_180047e00(cur_op, tol)|
> 1e-6: FUN_180056e50(ctx, E) and, if ok, FUN_180058390(ctx, R, r) (appends new blocks, 1.1); then FUN_180057d50(ctx).

FUN_180057d50 (l.59005-59016): for surface i = n-1 down to 0: FUN_180057d90(ctx, i) (l.59018-59130; asm @180057d90-180058060):
```
saved = main_color
for boundary b = last .. 0 of CFlowSurf+0x58 (CBoundary 0xa8; data +0x60, count +0x68):
  for edge k = last .. 0 of b+0x58 (flow_edge2 0xa0; data +0x60, count +0x68):
    main_color = edge_motion_color
    for each connection c of b+0x80 (surf_connect_data 0x80; data +0x88, count +0x90), last first:
        if FUN_180064ec0(k, c): main_color = surface_motion_color; break
    crate_line(edge+0 (P0), edge+0x18 (P1))                       // asm @180057ef8-180057f02
    s = any c with FUN_180064e90(k, 0, c);  e = any c with FUN_180064e90(k, 1, c)
    main_color = edge_motion_color
    if s: crate_pt(edge P0);  if e: crate_pt(edge P1)
main_color = saved
```
- FUN_180064ec0(k, c) (l.68839-68866): k inside the connection's edge range, cyclic: with c+0x78 == 0 the range is c+0x18 .. c+0x20,
  else c+0x20 .. c+0x18; when the end index is below the start it wraps (k >= start or k <= end).
- FUN_180064e90(k, e, c) (l.68818-68836): (k == c+0x18 and e == c+0x78) or (k == c+0x20 and e != c+0x78) -> the connection's two end
  points (its first edge's start and its last edge's end, swapped when reversed +0x78; notes_conn: +0x18 / +0x20 = (s, e), +0x78 =
  reversed).
- crate_line (core @180578d80): builds an ent type 2 (line) and, when |P1 - P0| > core `tol` (export ?tol@@3NA @1812b5b58), calls
  store_ent(ent, .., 0, main_color, main_level, main_attrib ..) (core @180578dbf-180578e95; store_ent = export at core RVA 0x2c6240).
  crate_pt (core @180578ec0) the same with ent type 1 (point), no length test. **So these are database entities** (removed by the
  dialog's undo_go_back on the next toggle / at exit, 2.1 - inferred as for the splines).
- Colours: edge_motion_color default **9**, surface_motion_color default **12** (mccore FUN_1803ba970, decomp/xform/
  mccore_xf_colors_join.c l.425 / 451; user-configurable, config ids 0x138e / 0x13ad, decomp/mccore_sldchain_misc.c l.19 / 42).
- So: free (unshared) boundary edges in colour 9, edges shared with a neighbour (inside a connection) in colour 12, colour-9 points at
  each connection's ends. Edge geometry = the CBoundary edge P0 / P1 (3D) built by FUN_180063620 / FUN_180066c10 (notes_conn).

#### 3.2 Classic engine: FUN_18004efc0(n = dlg+0x155c) (l.51883-51895)
Only when n > 1: fnd_shared_edges(n, DAT_1804e6308, DAT_1804e6310, DAT_1804e62f8, DAT_1804e62fc) (mccore/mcmsurf export, not read);
FUN_18004a7e0() (l.48838-48956); then if DAT_1804e3940 (surface tree) != 0: FUN_18004f020(DAT_1804e3940, head DAT_1804e6300)
(l.51898-51980).
- FUN_18004a7e0: reads surfhead.tmp (0x78-byte surface records, FUN_18004ee80, "FlowUtl.cpp" 0x22e) and surfedge.tmp (0xb8-byte
  edge records, FUN_18004edd0, 0x222); for each surface header its count (header +0x58) of edges: store_ent(line ent type 2, P0 =
  edge +0, P1 = edge +0x18, colour by edge +0x88: 0 -> 2, 1 -> tp_linear_color, 2 -> edge_motion_color, 3 / 4 ->
  surface_motion_color, else warning 0x63c2 and colour 7; main_level, main_attrib). Who writes surfhead / surfedge: NOT DECODED.
- FUN_18004f020: walks the surface chain (0x178-byte records, next at +0xc); for each consecutive pair (cur, next) with side byte
  cur+0x24: FUN_18004bf50 twice (corner points of the shared edge on both surfaces, NOT DECODED), FUN_18004b3f0 evaluates them
  (eval_surf), FUN_18004ad90 when the two evaluations differ by > tol (NOT DECODED; uses main_color), then 4 crate_pt: cur's two points
  in edge_motion_color, next's two in surface_motion_color (l.51966-51976).

### 4. F bit 1 (Offset) in the new engine (Q4)
Yes; precisely:
1. **Tool side.** FUN_180054120 phase 3 loads r12b = (DAT_1804e6378 >> 1) & 1 (asm @180054ca3-180054cae) and passes it as
   FUN_1800442a0's r9b (asm @180054eed) = FUN_18003cd50 p5 rev (notes_gen 1). In cd50 rev flips local_1995 (l.41658-41661), i.e. sg in
   1.5: **the tool centre is computed on the opposite side of the surface normal** (C = P - (r + stock) N_eff ...), and the flat-bottom
   test uses -N.A (l.42309-42311). Nothing else in cd50 reads p5 (grep of l.41246-42625: only l.41659).
2. **Step lists.** Zone division counts: F & 2 picks zb1 / zb3 (the dw passes' FUN_180040a90 output) instead of zb0 / zb2 (FUN_180054120
   l.56133-56165, notes_new 5.1). The along-line list CFlowSurf+0x1b8: F & 2 picks +0xc8 / +0xd0 / +0xd8 / +0xe0 (zb1 / zb3 lists)
   instead of +0xa8 / +0xb0 / +0xb8 / +0xc0 (FUN_180059c10 l.60521-60575, verified). zb1 / zb3 are made by FUN_180040a90 with rev = 1
   (asm @18003c5d4-18003c621 / 18003c4d8-18003c525), whose make_raw_flowlines side = !(ent +0x6e bit 2) XOR rev (notes_gen 2,
   l.43480-43483): scallop / chord steps evaluated on the offset surface on the other side. The span knots K / counts n stay zb0's
   (l.56114-56130 per notes_new 5.1).
3. **Gouge check.** FUN_180066740 passes (F >> 1) & 1 to FUN_180044a10 (l.69881; the classic msurf_flow passes F & 2). FUN_180044a10
   (l.45182-45241): the gouge-off path FUN_18003cba0 (taken when levels are off and (gouge off and no check surfaces, or
   DAT_1804e38d3)) does **not** receive it. Otherwise FUN_18003c9d0(flag, ..) -> FUN_180078180(flag, ..) (l.41166) stores it
   (local_35cf, l.79908) and uses it only in FUN_18007b660(flag, ..) (l.80613), for machine-model surfaces with mach_model_surf
   short +0x68 == 1 (l.80599); there, when DAT_1804e657d is set (set 1 for a machine-model surface whose short +0x66 != 1, 0 when it is 1:
   l.80439-80441 / 80493-80495), `side = flag XOR (ent byte +0x6e bit 2)` and DAT_1804e6614 = side ? 2 : 0 (l.81491-81500). The flag is
   tested as a char (!= 0), so the new engine's 1 and the classic 2 act the same. What DAT_1804e6614 0 / 1 / 2 mean in the drop-cutter,
   and which surfaces (drive / check) have +0x66 != 1: NOT DECODED.
So a port that refuses F bit 1 is right to; to support it: flip sg in the tool position, take the step lists from the rev = 1
make_raw_flowlines runs, and (gouge on) pass the side to the machine-model check.

### 5. NOT DECODED / caveats
- FUN_18003f070 (degenerate normal for bull-nose tools) and the 38d3 three-record output in boundary files.
- DAT_1804e6376 on entry to the boundary passes (would turn the first sample's flag 0 into -4; harmless for the arrows).
- The mode string DAT_1803ee55c used by FUN_180037b90 (read side; not needed).
- undo_go_back's scope (that it removes the splines / Plot-edges entities is inferred from UndoTransStart in FUN_180045b20).
- Whether a Plot-edges re-run (changed E) leaving old blocks in the files is intended: literal reading only; no unlink found on
  FUN_180066a30 -> FUN_180056e50 / FUN_180058390 (l.58279-59485).
- Classic plot helpers FUN_18004bf50, FUN_18004ad90, fnd_shared_edges; surfhead / surfedge writers.
- FUN_18007b660's DAT_1804e6614 semantics; mach_model_surf +0x66 / +0x68 meanings.
