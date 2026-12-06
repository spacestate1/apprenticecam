# Home > Analyze: the measuring commands (mccadutil.dll)

Analyze Entity is in formats/analyze.md. This file covers the other Analyze commands. The port is viewer/core_ui/cui_anmeas.c
and the Qt dialog is AnMeasDialog in viewer-qt/src/dialogs8.cpp.
Dumps (gitignored) are in decomp/an2/:
- starts.c: the Analyze*Start functions.
- range.c: mccadutil 0x18006f000-0x1800a0000.
- vt.txt: the CAnalyze* vtables.
- core_close.c: the mccore closest_3d_curves kernels.
- dist.c: the Distance command loop and its ctor.

## The Start functions (layout.txt FT names, MCCADUTIL.DLL)
| FT | Start | Command / class (vtable) |
|---|---|---|
| AnalyzeBtwnPtStart | 0x18008cc20 | FUN_180089c70; CAnalyzeDistance 0x180184058 |
| AnalyzeAngleStart | | FUN_180089010; CAnalyzeAngle 0x180180578, ctor FUN_180070f80, dialog 6496 "Analyze Angle", loop FUN_180071270 (PORTED 2026-12-03, cui_anangle.c) |
| Analyze2dAreaStart | 0x18008cb40 | FUN_180088f00; CAnalyze2dArea 0x1801819a8, ctor FUN_180074e20, dialog 6502 (decoded, below; PORTED 2026-12-03, cui_anarea.c) |
| AnalyzeChainStart | | FUN_18008a1d0; CAnalyzeChain 0x180193068 |
| AnalyzeCheckSolidStart | | sld_check_solid_dlg if !(GetProdEnableBits & 2), else warn_not_avail |
| AnalyzeContourStart | | analyze_contour; CAnalyzeContour 0x180182b00 |
| AnalyzePtStart | 0x18008cf60 | FUN_18008a900; CAnalyzePosition 0x180188188, ctor FUN_180086640, dialog 6478 (ported, below) |
| AnalyzeDynoStart | 0x18008ce80 | FUN_18008a280; CAnalyzeDynamic 0x180184fb0 |
| AnalyzeNumberStart | 0x18008cef0 | FUN_18008a6e0 (Statistics) |
| AnalyzeSolidPropsStart | 0x18008cfd0 | FUN_18008ab40 (sld_select_one_solid, then the dialog); CAnalyzeSolidProperties 0x180189068 |
| AnalyzeSurfaceAreaStart | 0x18008d0d0 | FUN_18008aec0; CAnalyzeSurfaceArea 0x180181d70 |
| AnalyzeTestSurfacesStart | 0x18008d150 | FUN_18008b2b0; CAnalyzeTestSurfaces 0x180192550 |
| AnalyzeDbStart / AnalyzeStart | 0x18008ce00 / 0x18008d050 | FUN_180089150(FUN_18008b570 / FUN_18008b600) (Analyze Entity, analyze.md) |
| SurfaceCurvatureAnalysis / SurfaceDraftAngleAnalysis / AnalyzeToolpath | 0x18009ed90 / 0x18009ef00 / 0x18009f840 | not read |

All of these derive from CAnalyzeDlg (ctor FUN_18007d920). The ctor sets:
- +0x4ea8 = 0x930, the message posted on close.
- +0x1550 = the closing flag.

The vtable slots are:
- 112: end the dialog.
- 113: Apply (+0x388).
- 114: OnInitDialog extras.
- 115: entity to dialog (+0x398).
- 116: dialog to entity (+0x3a0).
- 117: close (+0x3a8).

## Analyze Distance
**The command loop (FUN_180089c70):**
- It calls ps_reset_all_hilights and set_clr_sel_bits.
- It prompts with mccadutilres 6330 "Select a point or curve", then 6331 "Select a second point or curve". Each prompt calls
  `get_event(prompt, ev, 0x4203, mask 0x40248e, 1)`.
- Event 1 is a position. It gives a temp point and a rubber band from it.
- Event 2 is an entity, read with get_ent_from_eptr. If that fails, the loop prompts again.
- A second pick of the first entity is ignored: the same eptr for two type-2 events, or the same tag for 0x4000 events.
- After the second pick, it builds a new CAnalyzeDistance (FUN_18007b4e0, IDD 6479), then calls Create and Show. The dialog is
  modeless.
- The loop then prompts for a first pick again:
  - A pick while the dialog is open ends it (slot 112) and starts a new measurement.
  - Esc, or event 0x200 carrying 0x930 (OK / close), ends the command.

**The click (mccore get_event FUN_1804e3b90, message 0x8030)** is resolved in this order:
1. An AutoCursor point (FUN_1804e27d0 / get_AC_point) gives event 1.
2. Otherwise, the solid modes (0x7000) give a solid event. NOT PORTED.
3. Otherwise, an entity hit (FUN_1804dff70) gives event 2. The pick's curve parameter is MCEvent +0x10.
4. Otherwise, the cursor point (map_cursor_to_3d) gives event 1.

**The ctor (FUN_18007b4e0)** sets these fields:
- ent1 = +0x4ef8 and ent2 = +0x4f00. Each is NULL for a position.
- MCEvent1 = +0x4f08 (t at +0x4f18) and MCEvent2 = +0x5150 (t at +0x5160).
- P1 = +0xfbd8 and P2 = +0xfbf0.
- The GrTemp id at +0x4ef0 = -1.

**DDX (FUN_18007ca50)** maps the controls:
- The point edits are 892 / 893 / 894 (X1 / Y1 / Z1) and 437 / 441 / 873 (X2 / Y2 / Z2).
- The read-only edits are 25056 (angle), 874 / 878 / 880 (dX / dY / dZ), 899 (2D) and 897 (3D).
- The combos are 3749 Units and 3751 Precision.

**The message map (0x180184410):**
- EN_KILLFOCUS on the six point edits calls slot 113.
- CBN_SELCHANGE on 3749 calls FUN_18007ef20; on 3751 it calls FUN_18007ee90.
- WM_CLOSE calls slot 117. IDOK calls FUN_18007ee50, which ends in slot 117.

**Slot 115 (FUN_18007c2a0)** computes the values:
- The point edits get EM_SETREADONLY = (the point is an entity).
- If both picks are entities, two special cases come first:
  - Two lines with no intersection: FUN_18007bac0 tests this with intersect_ents. In 2D mode it uses l_ints in the active view;
    in 3D mode it uses ll_ints_3d with a gap of tol or more. Then FUN_18007bfe0 runs:
    1. It takes the line-1 pick point and finds its perpendicular foot on line 2 (t_on_line in the active view).
    2. If the foot is not inside line 2, it projects the line-2 pick point onto line 1 instead.
    3. The foot keeps the view depth of line 2's pick point.
  - Two concentric arcs: FUN_18007b940 needs both radii at least tol apart, parallel views, and the same centre. Then
    FUN_18007bc30 runs, the same steps with t_on_arc / t_to_pt_arc.
- Otherwise it calls `closest_3d_curves(0, e1, e2, curve_chord_dev * 0.5, 0.0, &t1, &t2, &ok)` (mccore 0x18022e2b0):
  - A position stands in as a temp point entity (store_ent_nodraw), deleted afterwards.
  - Then P = eval_curve(e, t).
- 3D = |P2 - P1|.
- The converted points come from ConvertPoint (FUN_18007dfb0). This is the identity in Top; see analyze.md.
- dX, dY, dZ = c2 - c1. 2D = sqrt(dX² + dY²).
- Angle = atan2(dY, dX) for coordinate display mode 0. It is 0 when dX² + dY² < 1e-12, and 2π is added when it is negative.
  It is shown in degrees.
- dX / dY / dZ / 2D / 3D are formatted by FUN_18007e840(value, power 1). X / Y / Z and the angle use MCRealAn (n_places_an).

**Slot 116 (FUN_18007d170):** if any of the six coordinates changed (CheckChanges), P1 / P2 = UnConvertPoint(fields).

**Slot 113 (FUN_18007d010):**
1. The base Apply (FUN_18007f130): UpdateData(1), then slot 116, then slot 115.
2. FUN_18007d090 draws the markers and the temp line:
   - Markers (FUN_18007f220): GrMarker3d 0x1b at P1 and 0x1c at P2, only when |P2 - P1| >= tol. The marker shapes are NOT DECODED.
   - The GrTemp line P1-P2 is drawn in auto_highlight_color.
3. UpdateData(0).

**Slot 117 (FUN_18007cf40):** the base close (FUN_18007e960: posts 0x930), then GrTemp_Erase / Remove.

**Units combo (FUN_18007f990):**
- The items are the mccoreres strings 6342 Inches, 6343 Feet Inches Decimal, 6344 Feet Inches Fractional, 6345 Millimeters,
  6346 Centimeters and 6348 Meters.
- The selection is an_dist_units - 1.

**Precision combo (FUN_18007f790):**
- Units 3: "1/2" .. "1/64", selection = an_dist_frac_prec.
- Other units: "N." .. "N.12345678", selection = an_dist_dec_prec.

**The config items:** 29000 an_dist_frac_prec, 29001 an_dist_dec_prec, 29002 an_dist_units, 29003 n_places_an.
- The shipped mcamx.config sets 5 / 4 / 1 / 4.
- mcamxm.config sets 4 / 3 / 4 / 3.

**Combo handlers:**
- FUN_18007ef20 sets units = sel + 1 and refills the Precision list when units switch to or from 3. Then Apply.
- FUN_18007ee90 sets the precision of the shown list. Then Apply.

**FUN_18007e090 (units other than 3)** formats value v at power p. x = |v|; IsMetric means the part is metric.

| Units | Conversion of x | Text |
|---|---|---|
| 1 Inches | if metric: / 25.4^p | "%.*f" with dec_prec |
| 2 Feet Inches Decimal | if metric: / 25.4^p; then / 12^p | see below |
| 4 Millimeters | if not metric: × 25.4^p | "%.*f" with dec_prec |
| 5 Centimeters | if not metric: × 25.4^p; then / 10^p | "%.*f" with dec_prec |
| 6 Meters | if not metric: × 25.4^p; then / 1000^p | "%.*f" with dec_prec |

For units 2:
- feet = floor(x). Add 1 when the fraction is > 0.99999.
- inches = |feet - x| × 12^p.
- The inches text is "%.*f\"". When dec_prec > 0 and the text starts with '0', TrimLeft('0') runs (ordinal 13812).
- The output is "%ld' " + inches when feet > 0, else the inches text alone.

A negative value gets '-' inserted at 0.

**FUN_18007e600 (units 3)** builds the same feet and inches.
- The inches go through FUN_18007f5d0:
  1. whole = (short)inches; den = 2 << frac_prec.
  2. num = |round((inches - whole) × den)|. If num == den, then whole ± 1 and num = 0.
  3. "%d" whole is written when whole != 0 or num == 0. A " " follows when num != 0.
  4. While den > 2 and num is even, both are halved. Then "%hd/%hd" num / den is written.
- The output is "%ld' %s\"" when feet > 0, else "%s\"". A negative value gets '-'.

**closest_3d_curves (view 0) as ported:**

| Case | Kernel | Port |
|---|---|---|
| line-line | close_3d_lines 0x18022db60 | ported |
| point-point | t = 0, 0 | ported |
| point-line / line-point | close_3d_pt_line 0x18022e0a0 | ported |
| point-arc in view 1 | FUN_180230360 | ported |
| line-arc in the same view (the line's find_view_from_ent view = the arc's; Top here) | FUN_18022fe20(line, arc, &t_line, &t_arc), the calls at 0x18022e615 / 0x18022e648 | ported |
| arc-arc in the same view (0x18022e65b: view 1 == view 2) | FUN_18022f3a0(arc 1, arc 2, &t1, &t2), the call at 0x18022e67b | ported (same-centre pairs that reach unset locals are refused) |
| everything else | the polyline method (below): splines, arcs outside Top, lines whose view is not the arc's | decoded 2026-12-03 (decomp/an2/core_close2.c), NOT PORTED (SA-1) |

**The polyline method** (closest_3d_curves 0x18022e2b0 after the kernels; decomp/an2/core_close2.c l.218-561; decoded 2026-12-03,
NOT PORTED):
1. curve_t1t2 (0x1803fc9a0) gives each curve's range: [0, 1] for types 1, 2, 4; +0x98 / +0xa0 for spline 8, NURBS 0x80 and 0x400;
   [0, n - 1] for 0x800.
2. The outer loop converts curve 1 from its start t, the inner loop curve 2 (convert_curve_to_polyline 0x1802308c0, chord dev =
   param_4 = curve_chord_dev / 2 in Analyze; the buffers CSplineNodeMgr nodes1 / nodes2, at most get_max_n_spline_pts = DAT_1813c8000
   points a chunk - a full buffer sets the "more" flag and the next chunk starts at the last t):
   - a point: one node; a line (2) or 0x400: t steps of 1 (the two ends); an arc (4): n = (short)(|sweep| / (0.000384 / (r · 5))^0.25)
     + 1, at least 4, steps of 1 / n; a spline: brk_spline_const_err(ent, dev / 2, IsMetric ? 25 : 1, dev, rev, &t) - each node is
     eval_curve(ent, 0, t); the last t is clamped to the end within 1e-8; Esc (KeyPress 0x1b) stops with the "escaped" flag.
3. The distance: one node each -> the 3D (view < 1) or view-2D node distance; one node vs a polyline -> closest_3d_pt_to_polyline
   (0x18022f250: close_3d_pt_line per segment, the first below tol returns, else the least; the index + t); two polylines ->
   closest_3d_polylines (0x18022f040: close_3d_lines per segment pair, likewise; the start value 1e38 = 0x47d2ced32a16a1b1).
4. Each polyline answer index.frac is refined to the curve: frac < 1e-5 at index 0 -> the curve's start t; at the last segment
   (index n - 2 with 1 - frac < 1e-5, or n - 1 with frac < 1e-5) -> the chunk's end t; else the segment point is projected with
   proj_pt_on_ent (0x1800184e0: Newton on pt_on_ent_from_t / tan_on_ent_from_t from the seed t = (index.frac / (n + 1)) · (t_end -
   t_start) + t_start, step dot / |tan|^2, 2e-7 / tol stops, damped after 30 steps, clamped / wrapped at the range ends).
5. The refined points' distance d (3D, or in the view for view > 0); when d < 2 · dev, or the polyline distance < 2 · dev, both ents
   are copied and intersect_ents (0x180016100) runs under ActivePlaneSaveRestore(view param_1's matrix) with the two t's as seeds:
   splines / NURBS -> intersect_ents_spl; 3D construction with two lines -> ll_ints_3d closer than tol; else find_view_from_ents +
   check_ents_in_plane (3D) -> ent_to_gt per ent (an arc in another view turned into the common view, its start angle by atan2 and
   restrict_angle, the sweep negated for a reversed parallel view), gp_ints from the seeds' midpoint, t_on_gt; not in one plane ->
   intersect_ents_spl. A hit sets both t's and d = 0.
6. The best (d < param_5 = 0, or d below the best so far) is kept with ok = 1. The loops go on while d > param_5 and a chunk is left.
Porting needs: brk_spline_const_err for splines (viewer mcs_brk_spline_const_err exists), pt_on_ent_from_t / tan_on_ent_from_t,
intersect_ents' tree (gp_ints is ported in viewer/mcfillet.c; find_view_from_ents, check_ents_in_plane, ent_to_gt, t_on_gt,
intersect_ents_spl are not), and an oracle with views (tools/peloader/mccore_close.c answers views 0 / 1 only).

The kernels in detail:
- **close_3d_lines:**
  1. ll_ints_3d. If both parameters (FUN_1804b47c0) lie in [-1e-8, 1.00000001], use them.
  2. Otherwise compare the end points in this order, each replacing the best only when strictly closer: a1 to line 2 (t1 = 0),
     b1 (t1 = 1), a2 to line 1 (t2 = 0), b2 (t2 = 1).
- **close_3d_pt_line:** the projection parameter, clamped to 0 below -1e-8 and to 1 above 1.00000001.
- **FUN_180230360:**
  1. XY t_on_arc, then FUN_180230bd0: below 1e-6 gives 0, above 0.999999 gives 1.
  2. Compare the distances at t, at the start and at the end. The middle t is kept when both ends are farther. Else t = 0 when
     the start is the nearest. Else t = 1.

- **FUN_18022fe20** (line L, arc A, in the view's x, y):
  1. If both line ends lie inside the circle, each end gives the arc point at t_on_arc, clamped by FUN_180230bd0. The nearer end
     wins: t_line 0 when d1 < d2 (strict), else 1.
  2. Otherwise t_line = the foot of the centre on L (t_on_line, clamped), at distance dc.
  3. If dc >= r: la_ints of the ray from the centre to the foot gives the arc point. It is the answer when its t_on_arc lies in
     [1e-6, 0.999999].
  4. If dc < r: la_ints(L, A) gives two points. The first one with both t inside [-1e-6, 1.000001) is the answer (an
     intersection), both clamped.
  5. Otherwise FUN_180230550 runs on the end points, each replacing the best only when strictly nearer: the arc start onto L
     (t_arc 0), the arc end (t_arc 1), the line start onto A (t_line 0), the line end (t_line 1).
  - la_ints (0x1804b6d90) uses proj_pt_ln (0x180002780), the root sqrt(r² - d²), and accepts d² down to -2·r·tol.
- **The line's view (find_view_from_ent 0x1800151b0):** in 2D construction mode it is the active view. In 3D mode it is
  find_view_orth_k of the normalised direction (Top first: |dz| < 2e-7). The arc's view is its own: in 2D mode it must be
  views_parallel with the active view.
- **FUN_18022f3a0** (arcs A1, A2; arc_3d_to_2d 0x1804b4d90 takes the centre x, y, r, sa, sw). The answer starts at 1e38:
  1. If the centre distance <= r1 + r2: aa_ints (0x1804b4a60) gives the intersections. Take the first one whose t_on_arc on
     both arcs passes FUN_180230c10 (-1e-6 <= t <= 1.000001). Clamp both t (FUN_180230bd0) and return.
     - aa_ints for centres closer than tol: if |r1 - r2| < tol, it returns arc 1's arc_endpoints. Otherwise it reports none.
  2. Otherwise la_ints of the line through both centres against each circle gives a1, a2 (on A1) and b1, b2 (on A2). Try the
     pairs (a1, b1), (a1, b2), (a2, b1), (a2, b2). A pair counts when both t pass, and is kept when strictly nearer.
  3. Arc 1's start, then arc 1's end, each projected onto circle 2 (proj_pt_ar 0x1804b41b0). Each counts when its t on A2
     passes, and is kept when strictly nearer. When |sw1| or ||sw1| - 2π| is <= 1e-6, the end is the start and is not
     projected.
  4. The same for arc 2's start and end onto circle 1. Mastercam stores the arc-2 point in the arc-1 slot and the projection in
     the arc-2 slot (local_1b0 / local_1c0). The port does the same; the oracle agrees.
  5. The four end-to-end pairs (s1-s2, s1-e2, e1-s2, e1-e2), each kept when strictly nearer.
  6. If the answer is below 1e38: t1 = t_on_arc(the arc-1 slot, A1) and t2 = t_on_arc(the arc-2 slot, A2), both clamped.
  - Same centre: la_ints fails and writes nothing, so Mastercam reads unset locals. The analyze code catches concentric arcs
    with different radii first (FUN_18007b940). Any other pair that reaches this point is refused by the port.
- **eval_curve (0x1803fcd10)** evaluates a line as (1 - t)·a + t·b. The port evaluated a + t·(b - a) at first, which caused the
  3-ulp differences in the first run.

The port refuses a pair with no ported kernel. It shows a message and the pick starts again.

**Oracle:** `peloader mccore.dll --close CASES OUT` (tools/peloader/mccore_close.c) runs mccore's closest_3d_curves.
- The app's script step `ancase:CASES,OUT` writes the port's answers for the same cases.
- `tools/an_close_cmp.py` compares the two outputs.
- Result (2026-12-03, third run): 1169 cases, all bit-exact. The added cases are 300 seeded arc-arc pairs plus 14 hand cases
  (crossing, apart, nested, full circles, negative sweep).
- Result (second run): 855 cases, all bit-exact. The added cases are 300 line-arc / arc-line pairs in 2D construction
  mode plus hand cases. The --close hook answers GetActiveViewNo 1, ActiveOriginIsOn false, constr_view_3d from the case file's
  "M" line, and views_parallel. systypes.dll is loaded for proj_pt_ln.
- Result (first run): the seeded set had 541 cases (point-point, point-line, line-point, line-line, point-Top arc, Top
  arc-point, and hand cases: parallel, colinear, crossing, shared end, a degenerate line, a point at the centre, a point on the
  circle, a point off the ends).
  - All 541 agree within 1e-12, and 539 are bit-exact.
  - Two line-line endpoint cases differed by 3 ulp in t1. The cause was the line evaluation (eval_curve, above); fixed in the
    second run.
  - The first run found one tie in FUN_180230360: the port used hypot, but the DLL uses sqrt(dy² + dx²). Fixed.
  - In the first run the DLL could not run line-arc / arc-arc, which reached mastercam.dll ActiveOriginIsOn; it is answered now.

## Analyze Position (ported)
AnalyzePtStart (0x18008cf60) calls FUN_18008a900:
- The prompt is mccadutilres 6332 "Select a position". Each prompt calls `get_event(prompt, ev, 0x201, 0, 0)`, so only positions
  are taken.
- Every event first ends an open dialog (slot 112, then delete).
- A position (event 1) builds a new CAnalyzePosition (ctor FUN_180086640, vtable 0x180188188, dialog 6478 "Analyze Position").
  The ctor stores the point at +0x4ef0 and calls the marker FUN_18007f220(point, 0).
- Event 0x200 carrying 0x930 (OK / close), or Esc, ends the command.

Slot 115 (FUN_1800867a0):
1. ConvertPoint (FUN_18007dfb0) fills three MCRealAn (+0x7708 / +0x6908 / +0x5b08).
2. UpdateData(0) (FUN_18007e8c0).
3. The texts of 413 / 419 / 869 (X / Y / Z) are set to FUN_18007e840(value, 1): the Units / Precision format, the same as
   Distance's lengths.
4. UpdateData(1).

Slot 116 is FUN_18007f5c0, which is empty. The three edits are ES_READONLY in the RC.

The message map (GetMessageMap 0x1800869f0 returns 0x1801885a0): 3749 calls FUN_18007ef20 and 3751 calls FUN_18007ee90, the
same handlers as Distance; the base map is 0x18007e8f0.

Distance's map is 0x180184550, reached through GetMessageMap 0x18007cbe0.

## Analyze Angle (PORTED 2026-12-03: viewer/core_ui/cui_anangle.c; 3D matrix oracle 278 / 278 bit-exact)
Sources: decomp/an2/range.c (FUN_180089010, the loop FUN_180071270 l.1202-1496, the compute FUN_180071e40 l.1666-2112, FUN_180072870,
FUN_180071d70, FUN_180072b10, FUN_1800727f0, the radio handlers), decomp/an2/plane2l.c (mastercam.dll Plane::Plane(ent, ent, p_2d,
PlaneType, int &) 0x1803d3680, CheckFlat2lines 0x1803d7f70, GetMatrixFrom2lines 0x1803da0d0), decomp/an2/plane_view.c (Matrix33::GetViewNo,
FindView 0x180428d00, AddMCView), decomp/an2/mcevent.c (MCEvent::SameItem 0x1802ef3e0 / SamePoint 0x1802ef440), decomp/an2/dataentr_ep.c
(mccore 0x180289010).

AnalyzeAngleStart calls FUN_180089010:
1. ps_reset_all_hilights.
2. new CAnalyzeAngle (ctor FUN_180070f80, dialog 6496).
3. The modes are set from DAT_1802557d4 / d8 into +0x4ef0 / +0x4ef4. These are .bss, so 0 / 0 at the start: 2 Lines and Cplane.
4. Create, then Show: the dialog is up for the whole command.
5. The loop FUN_180071270 runs.
6. The modes are saved back (the next run starts with them).

**OnInitDialog (FUN_180072b10):** both ent images get type 2, the events / pointers / texts are reset, the temp line ids are -1,
+0x4ef8 = -1, 967 / 968 disabled and empty. **DDX (FUN_1800727f0):** 967 / 968 MCRealAn at +0x4f40 / +0x5d40; the radio groups 1285 ->
+0x4ef0 (mode) and 1315 -> +0x4ef4 (3D).

**The loop (FUN_180071270):**
- 2 Lines: get_event(6334 "Select line " + "1", 0x4002 | 0x200, mask 0x400002 = lines; solid edges 0x4000 NOT PORTED).
  - The first pick clears the last result (FUN_180071d70), copies the line into the ent1 image (geometry +0x6c10) and the temp line 1
    (+0x6b40), keeps the pick point eval_curve(line, t) at +0xc2b8 and the event at +0xbe18 (its t at +0xbe28), FUN_180072870(1).
  - "Select line 2": the same line again (MCEvent::SameItem: type 2 and the same eptr at +0x20) gives MessageBeep and the prompt
    again. Otherwise ent2 (+0x9548), the point +0xc2e8, FUN_180072870(2), event 2 at +0xc060 (t at +0xc070).
  - Then clear_rubber_band, slot 115 (vtable +0x398) and the loop restarts at "Select line 1": the result stays shown until the next
    first pick.
- 3 Points: get_event(6335 "Select point " + "1", 0x201), then "Select intersection point" (0x201 | rubber band), then 6335 + "3".
  Line 1 = P1 -> P2, line 2 = P2 -> P3 (P2 at +0xc2d0). A point equal to an earlier one is refused with MessageBeep
  (MCEvent::SamePoint: type 1 and every coordinate within tol; its flag = (3D mode == 0) picks the +0xe0 or +0x110 copy of the
  point). After P3: FUN_180072870(3), compute, restart.
- Esc ends: slot 115 once more, FUN_180071d70, return. OK (slot 117 FUN_180072af0 = the base close + FUN_180071d70) ends too.

**FUN_180072870(n)** draws the temp lines (GrTemp_AddLine in auto_highlight_color, width 2; the ids at +0x6ba0 / +0x6ba4; +0x4ef8 = n):
line 1 when (2 Lines and n > 0) or (3 Points and n > 1), line 2 when (2 Lines and n > 1) or (3 Points and n > 2); the others removed.

**The radios** (message map 0x180180a00 -> entries 0x180180960; FUN_180072c20 / bf0 / ac0 / a90) do UpdateData(1), then
PostMessage(0x8028, code):

| Radio | Code | Effect in the loop |
|---|---|---|
| 1285 "2 Lines" | 2 | the picks restart (FUN_180071d70 clears the events and texts and disables 967 / 968) |
| 1286 "3 Points" | 3 | the picks restart |
| 1315 "Cplane" | 4 | at the first prompt: recompute (slot 115); at the others: nothing, the prompt waits |
| 1316 "3D" | 5 | the same |

**Slot 115 (FUN_180071e40)** computes the angle. It does nothing when (2 Lines and an ent pointer +0xc2a8 / +0xc2b0 is null) or
(3 Points and a temp line id is -1).

In 3D mode (+0x4ef4 == 1) it builds Plane::Plane(ent1 image, ent2 image, (t1, t2), 0, &ok) (mastercam.dll 0x1803d3680):
- two lines give creation method 5; CheckFlat2lines(0, ..) (0x1803d7f70): both lines at least tol long and GetMatrixFrom2lines
  succeeds (the flatness test is skipped with the flag 0);
- **GetMatrixFrom2lines (0x1803da0d0):** each direction d = normalise(b - a) (FUN_180130980: |v| = sqrt((x x + y y) + z z), a zero
  vector stays 0), negated when dist_pt_l_3d(b, other line) < dist_pt_l_3d(a, other line). n = d1 x d2; when |n| > 2e-7, n is
  normalised and row 1 = n x d1 must have |row 1| within 2e-7 of 1 (strictly); the matrix is the rows (d1, n x d1, n). A failure
  is retried once with line 2's start replaced by line 1's start (L3D::GetPoint1); else false;
- SetMatrix33, LinesAreParallel, Matrix33::GetViewNo(true) > 0: IsValid, then FindView(GetTol = 2e-7): Top when IsEqual to the
  identity, else an existing view (operator==), else AddMCView - a new view in the part (viewer mcam_add_view);
- the origin: the intersection FUN_1801af3f0 (ok = 'I') or dataentr_ep (mccore 0x180289010: a line's end by the pick t; ok = 'E').
  For two lines one of them always answers, so ok = 0 only when the matrix fails. The angle uses only the matrix.

On success the plane becomes the active plane (ActivePlaneSaveRestore) for the 2D path below. Otherwise (DebugPlaneStr):
1st = 180 - acos(clamp(v2·v1 / (|v2| |v1|))) · 57.29577951308233 (FUN_180071a20), v = b - a; 2nd = 360 - 1st; the temp lines are the
lines; FUN_180072870(+0x4ef8); 967 / 968 enabled; UpdateData(0).

The 2D path works in the active view (GetActiveViewNo):
1. Both lines go to the view in place; z = 0.
2. l_ints(l1, l2, &X, &t1, &t2, &ok) on the infinite lines.
3. No intersection: FUN_180071b20(a1, b1, a2) is true when |b1 - a1| <= tol, or |a2 - b1| <= tol, or (|cos(b1 - a1, a2 - b1)| >=
   0.99985 and dist(b1, line a1 - a2) < 2 tol). True gives 180 for both fields, else 0. The lines are restored and drawn as they are.
4. Otherwise X goes back to world (view_to_world(X.x, X.y, 0)); 2 Lines stores it at +0xc2d0. The lines are restored. Temp line 1 =
   (+0xc2b8, X), temp line 2 = (+0xc2e8, X).
   - 2 Lines only: temp line 1 starts at line 1's b when t1 <= the event 1 t (MCEvent +0x10), else at a; line 2 likewise. Both ends
     of each leg take the view z of its start (world_to_view, then back).
   - 3 Points: the legs are P1 -> X and P3 -> X (X = P2 for three points that are not collinear).
5. Draw; a1 / a2 = the atan2 in the view of (leg b - leg a), in [0, 2π), 0 when the squared length < 1e-12.
6. 1st = a2·deg - a1·deg, + 360 when a2·deg <= a1·deg. 2nd = 360 - 1st.
7. 967 / 968 enabled, UpdateData(0) (MCRealAn: n_places_an, trailing zeros cut).

**The port (cui_anangle.c):** an_angle_start / an_angle_pick / an_angle_radio / an_angle_end; the dialog is AnMeasDialog with the
6496 template (radios: an_radio / an_checked; 967 / 968 an_enabled); Qt's click takes an entity hit (2 Lines) or the AutoCursor
point (3 Points); a refused pick beeps. The 3D-mode view goes through mcam_add_view (AddMCView). Script steps: anangle, anradio:ID,
anent:E,T, anpt:X,Y,Z, andump, anesc; agcase:IN,OUT (the oracle cases).
- Oracle: `tools/tests/an_angle_oracle.sh OUTDIR`: peloader mastercam.dll --plane2l (tools/peloader/mastercam_plane.c: the DLL's own
  GetMatrixFrom2lines over the L3D(l_3d) constructor and mccore's dist_pt_l_3d) against the port's ag_matrix_2lines: 278 / 278
  bit-exact (2026-12-03), including the parallel (retry) and degenerate cases.
- NOT PORTED: Cplane with an active plane other than Top (SA-4); solid edges (the 0x4000 picks); the 3 Points rubber band
  (init_rubber_band) is not drawn (SA-8).

## Analyze 2D Area (PORTED 2026-12-03: viewer/core_ui/cui_anarea.c; oracle 120 / 120 bit-exact)

Sources: decomp/an2/range.c (the dialog) and decomp/an2/area2d.c / area2d_b.c (compute_area_chains and its helpers,
mccadutil.dll).

**FUN_180088f00:**
1. chain_it(0x1089, &chains).
2. When it returns 0 with chains: CAnalyze2dArea(chains, dialog 0x1966 = 6502) is constructed (FUN_180074e20), shown with DoModal,
   and destroyed (FUN_1800750d0).
3. free_chains.

**Ctor FUN_180074e20:**
- Nine MCRealAn fields.
- +0x8690 = tol; +0x86a8 = 0x14.
- +0xdce8 the chains.
- +0x4ec0 the mode, 1 = 2D area. The same class code serves mode 2 (surface area) and mode 3 (solid properties); see the save
  slot.

**Vtable 0x1801819a8 (CAnalyzeDlg slots):**

| Slot | Function | What it does |
|---|---|---|
| 113 | FUN_180076540 | reads the registry value "ch_tol" (atof) into +0x86a0; the default is 0x3f60624dd2f1a9fc = 0.002 |
| 114 | FUN_180077330 | writes "ch_tol" back |
| 115 | FUN_180075c20 | the compute and display; see below |
| 116 | FUN_1800769a0 | Save: see below |
| 118 | FUN_1800770b0 | the save body (called through vtable +0x3b0) |
| 119 | FUN_1800774c0 | the registry section "2DArea" |

**The save body (slot 118):** the mccadutil strings 0x1805-0x1809, each followed by its values:
- 0x1805: "%f" area.
- 0x1806: "%f" perimeter.
- 0x1807: "%f, %f" the centroid.
- 0x1808: "%f, %f" r+0x28 / r+0x30.
- 0x1809: "%f, %f" r+0x38 / r+0x40.

**Save (FUN_1800769a0):**
- The path comes from the registry "area_path"; the default is "area.txt". Mode 2 uses surfarea_path / surfarea.txt; mode 3 uses
  solidprops_path / solidprops.txt.
- "append" is a DWORD with default 1. Append mode opens with "a+" and writes a dashed line first; otherwise "w".
- The header is string 0x180e and the time "%H:%M:%S %A, %B %d, %Y". Then slot 118 writes the body.

**Slot 115 (FUN_180075c20):**
1. compute_area_chains(chains, ch_tol, 1, &r), where r is a chain_area_type at +0xdca0.
2. The fields are formatted by FUN_180075bd0(value, power). It is the same unit formatter pair as the Distance dialog:
   an_dist_units 3 goes to FUN_180075990, the others to FUN_180075420 (the same 25.4 / 12 conversions as FUN_18007e090).

| Control | Value | Power |
|---|---|---|
| 0x3ca | area r+0 | 2 |
| 0x3d7 | perimeter r+0x20 | 1 |
| 0x3d6 / 0x3d0 | centroid x r+8 / y r+0x10 | 1 |
| 0x3cd / 0x3d1 | r+0x28 / r+0x30 | 1 |
| 0x3cf / 0x3d3 | r+0x38 / r+0x40 | 1 |

The power is 1 even for the moments; that is what the code passes.

**compute_area_chains (mccadutil 0x18006e120, export ?compute_area_chains@@YANPEAUCHAIN@@NDPEAUchain_area_type@@@Z):**
1. Each chain becomes a pock_bound: chain_to_pock_bound(chain, curve_chord_dev), then pock_bounds_bbox.
2. For each chain, FUN_18006d8e0 writes its boundary points (p_2d, 16 bytes each) to the temp file boundary.dat in the temp
   directory:
   - The chain goes through chain_to_ctour_array in the active view (GetActiveViewNo), with the depth stored in DAT_180255758.
   - An 'L' record writes its point.
   - An 'A' record gets its arc from constr_ns_arc(the previous point, the end point, the centre, the direction byte, 2·nc_tol).
     It is split into n = round(|sweep| / sqrt(8·ch_tol / r)) steps. n = 1 when the root is <= 1e-6 or n < 1.
   - The angle accumulates: n times `a = a + sweep / n`, then cos / sin(a)·r + the record's centre is written (not a + k·sweep / n:
     the rounding differs). The start angle a is constr_ns_arc's start angle, or the atan2 of the record's point about the centre
     when record byte +0x48 (full circle) is set.
   - The ctour array: alloc_nc(1, {0x60}, &recs, &max, &ok). The 500 in max is overwritten: alloc_nc (mccore 0x1800200b0,
     decomp/curvesurf/cs5.c l.23-70) sets max = the NC work buffer's size / 0x60 - 1. That buffer (mccore 180020050) is 0x117fba0
     bytes, or 0x80000 with GetProdEnableBits() & 6 (surf_classic3.md 12.7); the port takes the large one (N13-28):
     191144 records. Past them chain_to_ctour_array posts 0x149c (mccoreres 5276 "Toolpath allocation exceeded") and fails.
   - When chain_to_ctour_array reports the chain not planar (FUN_180013090: the view z of the first five lines / arcs' ends and
     arc middles, highest - lowest > chain_plane_tol), the result is post_warning 0x180a and the chain fails. 0x180a = 6154 is
     "Bad construction plane." in mccadutilres; the core resources are current here and mccoreres has no 6154, so MFC's string
     lookup falls through to mccadutil's (inferred). It is not an "open contour" test: an open chain is summed as it is.
   - A failed chain is left out of the sums; the centroid and the CG moments are only written when the LAST chain went through,
     so a failed last chain leaves the values of the previous call (the statics DAT_180255748 .. 768).
3. The sign of each chain:
   - If its bound intersects any other chain's bound (pock_bound_intersect), the sign is +1.
   - Otherwise count the other bounds it is nested inside (IsContourNested, nc_tol): +1 when the count is even, -1 when odd.
     The sign is negated when FUN_18006f200 returns 2.
   - FUN_18006f200 reads the boundary's direction at its highest-y point. It compares the unit vectors to the previous and next
     points there and returns 1 or 2.
4. FUN_18006e710 sums FUN_18006eae0 over consecutive points P1 -> P2. An edge whose y values change sign (each beyond 1e-12) is
   split where it crosses y = 0.
5. FUN_18006eae0 computes, with dx = x2 - x1 and dy = y2 - y1:
   - L = |P2 - P1|.
   - If |dx| < 1e-12, or both |y| < 1e-12, everything else is 0.
   - Otherwise, with r = y1·dx and t = dx·dy·0.5:
     - A = t + r;
     - Mx = (x1 + 2dx/3)·t + (x1 + dx/2)·r;
     - My = (y1 + dy/3)·t + (y1/2)·r;
     - Ixx = ((y1³·dx)/12 + (y1/2)²·r) + ((dy³·dx)/36 + (y1 + dy/3)²·t);
     - Iyy = ((x1 + 2dx/3)²·t + (dx³·dy)/36) + ((x1 + dx/2)²·r + (dx³·y1)/12).
     The grouping is the code's (0x18006ed4f-0x18006edf4); Ghidra prints the sums flat, which is 1-2 ulp off.
   - The cubes use pow(·, 3.0). The third argument (1 here) also draws each edge (view_to_world, drw_3d_line color 4).
6. The totals: area += sign·A, perimeter += L, and the moments ΣMx, ΣMy, ΣIxx, ΣIyy each get sign times their value.
7. Then cx = ΣMx / area and cy = ΣMy / area. +0x38 = ΣIxx - cy²·area and +0x40 = ΣIyy - cx²·area.
8. The chain_area_type layout: +0 area, +8 cx, +0x10 cy, +0x18 the depth, +0x20 perimeter, +0x28 ΣIxx, +0x30 ΣIyy, +0x38 / +0x40.

**The dialog's handlers** (message maps 0x1801823e0 + base 0x180182260, read from the image):
- OnInitDialog FUN_180076820: slot 112 (bitmap 0x15a8 on Save Data 846), the Units / Precision combos, slot 113 (ch_tol), slot 115,
  UpdateData(0).
- 971 Chord Height EN_KILLFOCUS -> FUN_180076710: UpdateData(1); a change of more than tol recomputes (slot 115). Enter
  (PreTranslateMessage FUN_180077060): UpdateData(1), slot 115, UpdateData(0). The edit's lower bound is tol (ctor, +0xbf0).
- 3749 / 3751 CBN_SELCHANGE -> FUN_180076e50 / FUN_180076dc0: the Distance dialog's units / precision handlers, then slot 115.
- 12321 Make Center of Gravity Point -> FUN_1800768b0: store_point(view_to_world(cx, cy, depth)) with the main attributes.
- 846 Save Data -> slot 116 (above). Its file dialog FUN_1800813e0 (with the append check box) is NOT DECODED: SA-5.
- IDOK -> FUN_180076950 (UpdateData(1), slot 114, OnOK); WM_CLOSE -> slot 117 FUN_1800767d0 (the same, EndDialog).

**The port (viewer/core_ui/cui_anarea.c):**
- Analyze2dAreaStart (mainwindow.cpp) -> an_area_start: the shared chaining (chain_begin_geo, geo_chaining with an_chaining);
  OK -> an_chains_done -> slot 115 and the dialog (the AnMeasDialog with template AN_6502); Esc -> an_chain_end: no dialog.
- chain_to_ctour_array for lines and Top arcs (aa_ctour, the rules above), FUN_18006d8e0 (aa_bpts), FUN_18006e710 / eae0 / f200
  (aa_sum / aa_edge / aa_dir), the bounds through cam2d_remach's pock_bound ports (rm_bound_intersect, rm_contour_nested).
- The edges are drawn (colour 4) while the dialog is up; ch_tol is kept for the session (no registry; the user's hive has no
  2DArea key).
- NOT PORTED (the command refuses with a message): splines in the chain, arcs outside the Top view, Dynamic chain ends
  (CHAIN +0x28 / +0x30), planes other than Top (SA-4). Save Data refused (SA-5); its body (slot 118) is ported for the script step
  aasave.
- Script steps: anarea, anbtn:ID, anenter:971=V, aasave:FILE, aacase:IN,OUT (the oracle). Scenes an_area_rects / an_area_circles /
  an_area_esc (misc suite).

**Oracle:** `tools/tests/an_area_oracle.sh OUTDIR` - tools/tests/an_area_cases.py (120 cases: rectangles, circles, rounded
rectangles, slots, star polygons, nested / crossing / separate chains, shapes across y = 0, reversed chains, non-planar chains,
open chains, 600-record chains, several chord heights) through mccadutil.dll's own compute_area_chains (`peloader mccadutil.dll
--area`, tools/peloader/mccadutil_area.c; the real mccore.dll / systypes.dll / mcce.dll underneath) and the port's aacase step;
tools/an_area_cmp.py compares the nine results and the post_warning ids. 2026-12-03: 120 / 120 bit-exact.
