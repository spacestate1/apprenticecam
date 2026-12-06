# Surfaces > Fillet to Surfaces / Curves / Plane: decode (started 2026-12-03, branch srf-fillet)

Sources (gitignored dumps, decomp/surffillet/):
- `apps.c`: mccad.dll DumpDecomp `^(fillet_surface_1|fillet_surface_2|fillet_surface_3)$` depth 2 (project ghidra_cad, 11 367 lines).
- `app_srf.asm`: DisasmAt 0x1800a3860 .. 0x1800a5d90 (the Fillet to Surfaces app; the build calls' stack arguments).
- `dlgs.c`: DumpRange 0x1800a5d90 .. 0x1800ab900 (CFilSurfOptDlg, CSurfFilDlg1/2/3: ctors, DoDataExchange, handlers).
- `dlg_vt.txt`: VtableDump of the dialog classes; `mem_defaults.txt`: MemDump 0x18064d1a0:96, 0x1806a4840:128 (the option statics).
- `core_fillet0.c`: mccore.dll DumpDecomp `^(MaSurfFillet|MaSurfSurfFillet|MaPlaneSurfFillet|MaCurveSurfFillet|MaFilletSurf)::` depth 0
  (204 functions, 18 447 lines).
- `core_path.c`: mccore.dll DumpDecomp of the default build path (list in 3), depth 1 (110 functions, 4 816 lines).
- Dialog templates: tools/pe_dialogs.py on mccadres.dll: 6516 "Fillet to Surfaces"
  (6514 the older layout without Variable fillet), 1111 "Fillet - Surface Options".

## 1. Entry points (formats/ui_commands.tsv: mastercam.ft, MCCAD.DLL)

| Ribbon | export | address | new path (default) | old path |
|---|---|---|---|---|
| Fillet to Surfaces | fillet_surface_1 | 0x18009a9f0 | FUN_1800a3860 | the X3 body inline (fillet_surf_to_surf_pair / fillet_multiple_surfs) |
| Fillet to Curves | fillet_surface_2 | 0x18009aa10 | FUN_18009c350 | inline (crv_srf_fil) |
| Fillet to Plane | fillet_surface_3 | 0x18009aa30 | FUN_18009f470 (inside an ActivePlaneSaveRestore(Planes, 0, 1, false)) | FUN_180097280 |

The switch is `use_old_fillet_surf_creation` (mccore; configuration item 0x2774 "Use X3 Fillet Surface Creation", decomp/surfedit/core_backdraw.c
l.312, set by decomp/xform/mccore_xf_colors_join.c l.1209). Zero is the new path; the old path is NOT PORTED (the item is not in our
configuration).

## 2. Fillet to Surfaces: the app FUN_1800a3860

- Panel CSurfFilDlg1 (FUN_1800a6ab0: MCVertDialog 0x1974 = dialog 6516 of mccoreres.dll), the options dialog CFilSurfOptDlg (FUN_1800a5d90:
  MCDialog 0x457 = 1111). Panel state: puVar3 = the session block DAT_1806a4888 under enable_dialog_modality, else the statics DAT_18064d1c8:
  +0x08 radius (RegisterVariable(5.0 mm, 0.25 in)), +0x18 the second radius (Variable fillet: RegisterVariable(5.0, 0.25)), +0x20 / +0x21 /
  +0x22 the Trim / Join / Auto preview check boxes (panel +0x17e0 / +0x18c8 / +0x19b0), +0x23 the panel's state byte (SetState).
  Statics (mem_defaults.txt): radius 0.25, second radius 0.25, the three check boxes 0 (Trim off, Join off, Auto preview off).
- The options (FUN_1800a67b0 copies them to a byte struct; DoDataExchange in dlgs.c l.103-116; defaults FUN_1800a5d90 + mem_defaults.txt):

| byte | control | label | default (static) |
|---|---|---|---|
| [0] | 1017 | Fillet | 1 (DAT_18064d1b8) |
| [1] | 1018 | Rails | 0 (DAT_1806a4849) |
| [2] | 1019 | Center | 0 (DAT_1806a4848) |
| [3] | 1020 | Surface Curve | 0 (DAT_1806a484a) |
| [4] | 1021 | Find Multiples | 1 (DAT_18064d1b9) |
| [5] | 1022 | Fillet Both Sides | 0 (DAT_1806a484b) |
| [6] | 1023 | Extend Surfaces | 0 (DAT_1806a484c) |
| [9] | 1025 | Roll Over Edges | 0 (DAT_1806a484e) |
| [10] | 10140 | Chamfer | 0 (DAT_1806a484f) |
| [7] | 3002 | Trim Surface: Yes | 0 (DAT_1806a484d) |
| [8] | 3029 | Delete surfaces on other side of plane | 1 (DAT_18064d1ba) |
| +0x10 | 1024 | Join results (tolerance) | 0.01 in / 0.2 mm (DAT_18064d1b0, RegisterVariable(0.2, 0.01)) |
| +0x18 | radio 1494 / 1297 | Original Surface Keep / Delete | 1 = Delete (DAT_18064d1bc) |
| +0x1c | radio 1314 / 1323 / 25078 | Trim Surface(s) 1 / 2 / Both | 2 = Both (DAT_18064d1c0) |

- Selection: select_multi_surfs (two sets; the byte local_d886 says whether the second set is the first one again) or reselect_surfs; fewer
  than 2 surfaces in all: post_warning(0x1d1a) and select again.
- Build (multiple sets) FUN_1800a2760 (call at 0x1800a3d3d / 0x1800a42a2; stack arguments read from app_srf.asm l.225-291):
  (A, B, radius = panel +8, join tol = options +0x10, R12B, Trim = panel +0x20, which = options +0x1c + 1, keep = (options +0x18 == 0),
  one-set = local_d886, opt[0] Fillet, opt[1] Rails, opt[2] Center, opt[3] Surface Curve, opt[5] Both Sides, opt[4] Find Multiples,
  opt[6] Extend, opt[9] Roll Over Edges, opt[10] Chamfer, Join = panel +0x21, the panel, the out arrays).
  Per surface MaSurface::LoadSurf(eptr, true, 30.0), SubsetToFace(0.05) when trimmed (+0x11 == 1 and a face); Fillet Both Sides adds a
  copy of every surface with SetNormalReversed. MaSurfSurfFillet(0x158 bytes) is built once (DAT_1806a4820) and GenFilletSurfs; non-zero:
  post_warning(0x1d26) and the object deleted. Later rebuilds (panel changes): SetFilletDirty + RegenFilletSurfs. The results:
  GetNewFilletSrfPtrs / GetNewTrimmedSrfPtrs / GetNewTrimmedSrfMap. FUN_1800a2d80 is the Pick Pair build (one surface per set, the same
  arguments).
- trimA = Trim and which in {1, 3}; trimB = Trim and which in {2, 3} (FUN_1800a2760: (p7 - 1 & ~2) == 0, p7 - 2 < 2).

## 3. The kernel (mccore.dll)

MaSurfSurfFillet::MaSurfSurfFillet 0x18049a2a0 (A, B, oneSet, r, joinTol, trimA, trimB, join, fillet, center, rails, surfCurve, findMult,
bothSides, extend, roll, chamfer, keep) -> MaSurfFillet::MaSurfFillet 0x180491610 + InitData 0x180492430. Fields:
+0x10 the A surfaces (count +0x20), +0x38 the fillets (count +0x48), +0x60 the new entities, +0xe8 radius, +0xf0 / +0xf8 surf_step_chord_dev,
+0x100 1e-4 in / 0.0025 mm, +0x108 0.5 in / 12 mm, +0x110 join tol, +0x118 Fillet, +0x119 Center, +0x11a Rails, +0x11b Surface Curve,
+0x11c trimA, +0x11d Find Multiples (the intersector's flag), +0x11e Extend, +0x11f keep, +0x120 Join, +0x121 Roll Over Edges, +0x122 Chamfer,
+0x128 one set, +0x129 Both Sides, +0x12a trimB, +0x130 the B surfaces (count +0x140).

GenFilletSurfs 0x180491fd0: GenFillets (vtable +0x18) -> SnapFillets (only with >= 2 fillets: MaFilletSurf::SnapFillets(list, join tol)) ->
JoinFillets when Join -> OrientFillets -> ModelFillets. Returns 0 / 2 (interrupted) / GenFillets' code.

MaSurfSurfFillet::GenFillets 0x18049e600: one MaSurfSurfIntersect(0, 0, +0xf0, +0xf8, +0x100, +0x108, +0x11d) (0x1804a21f0); for each A
surface i (a MaFace when untrimmed) an MaOffsetSurf(A_i, r) (not deleting its base); for each B surface j (one set: the A surfaces after i)
other than A_i and not of the same entity (+8): MaOffsetSurf(B_j, r); IsCurve on either -> ComputeConcaveCornerFillet (NOT DECODED here);
else SetPartSrf / SetDriveSrf + ComputeFillets. Status text mccoreres 0x1d2b / 0x1a22 ("%s %s %d %s %d"). After the loop: no fillet -> 1;
Roll Over Edges -> GenConvexCornerFillets / GenCurveSurfFillets / GenCurveCurveFillets (NOT DECODED); trimA -> TrimPartSurfaces; trimB ->
TrimDriveSurfaces (NOT DECODED).

ComputeFillets 0x18049b960: ComputeIntersections (vtable +8, argument 0); none and a single pair (no fillet yet, one A, at most one B or Both
Sides): TryNextQuadrant 0x1804a2120 (1: A reversed; 2: A and B reversed; 3: A reversed; IsCurve stops) up to 4 times; the offsets reversed
back at the end. For each unioned intersection k: the part loop's pcurve 0 -> GetEdgeSplineNoFit (the spine, on the offset surface A); a copy
of it put on A's base (SetSurface) -> GetEdgeSplineNoFit (rail A); the drive loop's pcurve on B's base -> rail B; Refit3Splines 0x180493140;
MaFilletSurf(spine, railA, railB, baseA, baseB, r, part loop copy, drive loop copy) (0x140 bytes) + AddFillet; trimA / trimB: the keep points
(GenV0KeepPoint / GenV1KeepPoint) and the loops for the trims.

Refit3Splines: the three splines truncated when trimmed; their segment counts made equal (SetNumSegs to the smallest); the spine's nodes
(UList) evaluated (point + unit tangent) and refitted as MaCubicSpline(n, 0.01 x chord, P, T, kept indices) -> the rails re-made through their
nodes except those dropped by the spine's fit (MaCubicSpline(n, P, T)); the three ULists replaced by their average.

Modelling (ModelFillets 0x180492bf0): Fillet -> Make_MC_Ent (vtable +0x90; Chamfer: Make_MC_Ent_Chamfer); Center -> ModelCenterCurve; Rails /
Surface Curve -> ModelRailCurves. MaFilletSurf::Make_MC_Ent 0x180425dc0: surface_type 2 (configuration 10014, factory 2 = NURBS) ->
MakeNURBFilletSurf 0x180424da0 + the NURBS' Make_MC_Ent; otherwise MakeMCFilletSurf 0x180424910 (a kind 7 record over the three spline
entities, header +6 = |0x40 and bit 0 when all three are planar - NOT PORTED).

MakeNURBFilletSurf: the three splines must have the same segment count; each ConvertToG0NURB; a rational surface of ncu = the spine's
control points x 3, orders 4 x 3 (MaNURBSurf(ncu, 3, 4, 3, true, P, W, knots u = the spine's, knots v = 0 0 0 1 1 1)): per u column
row 0 = rail A's vertex, row 2 = rail B's vertex (weight 1), row 1 = C + (1 + tan^2(t / 2)) (M - C) with C the spine vertex, M the rails'
midpoint, t the angle between (railA - C) and (railB - C); its weight cos(t / 2).

OrientFillets 0x180492dc0: per fillet, the surface normal at the parametric middle (MaSurface::Evaluate order 1 -> MaFilletSurf::EvaluateSrf
0x18041f360, 1 271 lines) against (spine(u mid) - S(u mid, v mid)): negative dot -> MaFilletSurf::Reverse.

## 4. The record (MaFilletSurf::Make_MC_Ent 0x180425dc0, surface_type 2)

MakeNURBFilletSurf -> MaNURBSurf(ncu, 3, 4, 3, true, P, W, knots, ..) 0x180455cd0 -> InitSurfData 0x18045cdd0 (the points stored weighted,
the knots normalised to 0..1); the range is MaSurface::InitSurfData's 0x180486660 (0..1 x 0..1), +0x10 (normal reversed) 0. Then the
NURBS' Make_MC_Ent 0x18045e7a0 -> Make_nbs_type 0x18045e7f0(main_color) -> create_nurb_surf_new 0x180267f60 (type 4, rational,
IsUPeriodic, IsVPeriodic, orders, knots, ncu, ncv, points, the range, 0, main_color, +0x10): header flags 0x70 | u periodic | v periodic << 1
| reversed << 2; nbs +0x10 4 values per point, +0x11 / +0x12 order - 1, +0x13 bit 0 non-rational, bits 1 / 2 u / v periodic; the points
(w x, w y, w z, w) -> (w, w x, w y, w z); put_surf_in_db(main level, the colour). Ported as viewer/mcsurf_build.c mcsb_nurb_new. Corpus
check: 0x70-based headers are the commonest kind 0 flags (4 122 x 0x70, 5 400 x 0x74 in 899 sample parts). IsU/VPeriodic
0x180486b30 = MaSurface::GetEdgeInfo on the new surface = mcsrfint.c is_edges (mcsrftrim.c fil_periodic). No Mastercam-saved record of this path was found to byte-compare: the
corpus's fillet-shaped records (ROUGHPROJNCI, TUTORIAL 2-4 .mcam) carry unnormalised u knots and flags 0x78 / 0x7c - another origin
(decision SF-5). Save / reopen: scene srf_fillet_surfs exports srf_fils.mcam (the record walks, its box is the fillet's).

## 5. Status (2026-12-03)
- Ported (viewer/mcsrftrim.c mi_fillet_surfs, the command cui_srftrim.c G_SFILS + cui_geo.c): the default path - MaSurfSurfFillet with
  Fillet, Find Multiples, Both Sides; GenFillets / ComputeFillets / TryNextQuadrant; MaOffsetSurf with a face copy; IsCurve 0x1804866d0 (from
  the disassembly: the decompile's loops are wrong - all five constant-u isos degenerate, else all five constant-v ones; step range / 4,
  tolerance 0.005 in / 0.125 mm); GetEdgeSplineNoFit's cubic branch (the final Trim takes (t_a, t_b), asm 0x1804660ad; the closed snap
  strict < 1e-6); Refit3Splines with CurveFit's kept list (0x1803f3f40); SnapFillets 0x180426810 (its local_1f8 quirk kept); OrientFillets
  via MaFilletSurf::EvaluateSrf 0x18041f360 order 1 (+0x90 = 0: no radius derivative term); MakeNURBFilletSurf (middle row weight cos(t / 2));
  the record (4). MaSurface::PointMinDist's iteration count and GenPartSrfUnionedLoop's (0x1804a4940) retry on the offset's base when the
  count is > 0x31 (shared with Trim to Surfaces: gen_unioned).
- Oracle: tools/peloader --srffil (mccore_srffil.c) + tools/tests/srffil_oracle.sh (srffil_test.c, srffil_cmp.py; pairs from srftrim_test
  gens at radii 0.1 / 0.25 / 0.5). Hand set (36 cases): 30 within 1e-12, 6 refused (ComputeConcaveCornerFillet). SURFACING_* (270 cases,
  6 pairs per part): 231 within 1e-9, 246 within 1e-6; the rest (24) are four surface pairs whose spines differ in node count or fillet
  count (54-62, 64-71 but 66 / 69, 181 / 184 / 187, 254 / 257 / 260; 63 / 66 / 69 differ only in a dumped derivative at a zero-length first segment): the offset / offset march (mcsrfint.c) takes other steps there - the march-level
  differences known from Trim to Surfaces (surfaces_trim_decode.md "The surface / surface march"); 15 more differ at 1e-9..1e-6 on two
  pairs (163-170, 199-215): the march points agree to ~1e-9. Not traced further (decision SF-4). A reversed fillet's curves are dumped
  as Mastercam leaves them (MaCurve::Reverse is lazy: the node list unflipped, evaluated on the reversed curve).
- The command: select_multi_surfs (set 1, Enter; set 2, Enter; fewer than 2 in all: mccadres 7450 and again), the build, the panel
  (6516 with the Options dialog 1111 as a section), the build in the live colour (sktcher_live_color), a panel change rebuilds, OK (100) / Apply (0x6d) commit in the main colour (sktcher_main_color; Apply selects again; delete_unwanted_fillets with Both Sides NOT PORTED, SF-6), no fillet:
  mccadres 7462 "No fillets found". Refused with a message (NOT PORTED): Trim, Join, Fillet off, Rails / Center / Surface Curve, Extend,
  Roll Over Edges, Chamfer, ComputeConcaveCornerFillet (an offset surface collapsing to a curve). Greyed: Select First / Second Surface,
  Flip Normal, Pick Pair, Analyze Max Radius, Preview, Variable fillet (SF-3).
- Not decoded / not ported: Trim (TrimPartSurfaces / TrimDriveSurfaces, the keep points), Join (JoinFillets), the corner fillets
  (ComputeConcaveCornerFillet, GenConvexCornerFillets, GenCurveSurfFillets, GenCurveCurveFillets), Variable fillet (radius markers),
  ModelRailCurves / ModelCenterCurve, Make_MC_Ent_Chamfer, MakeMCFilletSurf (surface_type other than 2), the piecewise-linear branch of
  GetEdgeSplineNoFit, the X3 path, Fillet to Curves (MaCurveSurfFillet::GenFillets 0x180410c40) and Fillet to Plane (MaPlaneSurfFillet
  0x18046a3d0): both stay greyed.
- Next (read, not ported): Fillet to Plane FUN_18009f470 (apps.c l.3704-4745, the panel CSurfFilDlg3 via FUN_1800a7000, the options
  FUN_1800a5d90(.., 2)): select_ents mask 0x100 (prompt 0x1d46; none: post_warning 0x1d45), get_plane_info, the builds FUN_18009e620 /
  FUN_18009eae0 (MaPlaneSurfFillet); kernel MaPlaneSurfFillet::GenFillets 0x18046a3d0 = the surface version with a MaSurfPlaneIntersect
  (the plane moved by the radius: d + r) and ComputeFillets 0x1804681b0 (the same TryNextQuadrant / GetEdgeSplineNoFit / Refit3Splines /
  MaFilletSurf path; CheckForSurfOnNegativeSideOfPlane, RemoveDeletedSrfsFromDatabase). Fillet to Curves FUN_18009c350 /
  MaCurveSurfFillet::GenFillets 0x180410c40 (tube surfaces BuildTubeSweptSurf: a different kernel).

## 6. Fillet to Plane (fillet_surface_3; decoded and ported 2026-12-04, branch srf-next)

Decompiles (main checkout, gitignored): decomp/surffillet/apps.c l.3704-4745 (FUN_18009f470), app_pln.asm (its disassembly: the build's
stack arguments), dlgs.c (the panels), msgmap_dlg3.txt (CSurfFilDlg3's message map 0x18064d740), mem_plane.txt (the statics),
core_xform.c (ProjectToPlane and the 4x3 matrix helpers).

- Entry fillet_surface_3 0x18009aa30: ActivePlaneSaveRestore(Planes, 0, 1, false) around FUN_18009f470 (use_old_fillet_surf_creation 0).
- Panel CSurfFilDlg3 (FUN_1800a7000: MCVertDialog 0x197c = mccadres dialog 6524 "Fillet to Plane"): group Geometry (2944 Select First
  Surface, 991 Select Plane, 2949 Flip Normal), a group whose resource text is "Static" (588 / 740 the radius combo, 993 Pick Pair, 25323
  Options, 2950 Trim, 2951 Join), the check group 3666 Variable fillet (850 Insert Dynamic, 1026 Insert Mid, 862 Modify, 1027 Remove, 1028
  Cycle, 591 / 3015 the marker radius), 25344 Auto_preview, 25324 Preview, "Maximum Recommended Radius" (994 Analyze Max Radius, 10455 the
  readout); OK 1 / Apply 12321 / Help 9 (no Cancel).
- Statics DAT_18064d210 (mem_plane.txt; the session copy DAT_1806a48c8 under enable_dialog_modality): +8 radius 0.25
  (RegisterVariable(5.0, 0.25)), +0x18 the marker radius 0.25, +0x20 Trim 0, +0x21 Join 0, +0x22 Auto preview 0, +0x23 the state byte.
  The options dialog (CFilSurfOptDlg 1111, FUN_1800a6410 with +0x2d4c = 2) uses Fillet to Surfaces' statics (table in 2).
- Options enables in mode 2: Fillet Both Sides (1022) disabled (enabled only in mode 0), Extend Surfaces (1023) disabled, Delete surfaces
  on other side of plane (3029) enabled (only in mode 2), Roll / Chamfer enabled (use_old_fillet_surf_creation 0); FUN_1800a62a0: Trim Yes
  enables Keep / Delete (1494 / 1297); 1 / 2 / Both (1314 / 1323 / 25078) disabled when the mode is not 0.
- Message map: 740 CBN_KILLFOCUS -> FUN_1800a90a0 (0x6b only when the radius moved by more than tol), 3015 EN_KILLFOCUS -> 0x73, 2944 -> 0x65,
  991 -> 0x68, 993 -> 0x69, 25323 -> 0x6c, 2949 -> 0x6a, 994 -> 0x74, 2950 / 2951 -> 0x6b, 25344 FUN_1800a8470 (+0x28f0 = the box, Preview
  enabled when it is off, 0x6b), 25324 FUN_1800a9ab0 (+0x28f0 = 1, 0x6b), 12321 -> 0x6d, 358 -> FUN_1800a8890 (the Variable group),
  850 / 1026 / 862 / 1027 / 1028 -> 0x6e..0x71 / 0x67; OK -> 100.
- FUN_1800aa7c0 (panel -> struct): +0x20 Trim, +0x21 Join, +0x22 = the panel's +0x28f0 and then +0x28f0 = Auto preview (+0x19b0), +0x11 the
  Variable group, +8 radius, +0x18 the marker radius, +0x23 state. FUN_1800ab580 (struct -> panel, also after the Options dialog): +0x28f0 =
  +0x22. So the preview flag cVar25 is Auto preview, or 1 for the one read after Preview, or kept over an Options change.
- The loop FUN_18009f470: select_ents(mccadres 7494, mask 0x100) with the panel hidden (Ordinal_13643(panel, 0)); none: post_warning 7493
  and again; get_plane_info(0, PLANE_sf: origin 0, normal (0, 0, 1) at the start) with the panel disabled; cancelled -> the loop ends;
  FUN_18009d760 (the Maximum Recommended Radius readout, FUN_1800aa360: "%.*f" of 1 / curvature or string 0x1597 - its analysis
  AnalyzeMaxOffsetForIntersection / MinMaxPrincipalNormalCurvatures NOT DECODED). A build is due (cVar3) once surfaces and plane are in:
  preview flag 0 -> only Apply enabled; 1 -> UndoTransStart, FUN_18009eae0, sktcher_live_color. get_event with the prompt "".
  Enter (event 8, key 0xd): 0x6d when (not previewing and a build due) or (previewing and a result). Codes: 0x6b UndoTransTerminate, a build
  due, the preview flag read again (radius changed: the fillet object deleted); 0x6c the Options dialog modal, then 0x6b; 100 / 0x6d: not
  previewing and due -> UndoTransStart + FUN_18009eae0 + UndoTransCommit (Terminate when nothing made); previewing -> sktcher_main_color +
  UndoTransCommit; erase_plane, surfaces and plane again (100: the loop ends); 0x65 UndoTransTerminate, the surfaces again (plane kept);
  0x68 UndoTransTerminate + erase_plane, the plane again; 0x6a acts only in the Pick Pair mode (local_af88); 0x69 Pick Pair (FUN_18009e620,
  NOT DECODED); 0x74 FUN_18009d760. The loop end (Esc, OK): a result committed in the main colour.
- The build FUN_18009eae0 (stack arguments app_pln.asm l.280-350): (surfaces, plane, r = panel +8, join tol = options +0x10, Trim = panel
  +0x20, delete-other-side = opt[8], keep = (options +0x18 == 0), opt[0] Fillet, opt[1] Rails, opt[2] Center, opt[3] Surface Curve, opt[4]
  Find Multiples, opt[6] Extend, opt[9] Roll, opt[10] Chamfer, Join = panel +0x21, ...). Per surface LoadSurf(eptr, true, 30) +
  SubsetToFace(0.05); the plane p_4d = (unit normal, d = n0 o0 + n1 o1 + n2 o2); MaPlaneSurfFillet(surfaces, plane, r, join tol, trim, join,
  fillet, center, rails, surface curve, find multiples, extend, roll, chamfer, keep, delete-other-side) 0x180467a70 (plane +0x130,
  delete-other-side +0x128); GenFilletSurfs non-zero -> post_warning 0x1d26 (mccadres 7462 "No fillets found").
- Kernel MaPlaneSurfFillet::GenFillets 0x18046a3d0: the plane moved to d + r; MaSurfPlaneIntersect(NULL, plane', +0xf0, +0xf8, +0x100, +0x108,
  find multiples); per surface: a MaFace when it has none, MaOffsetSurf(r); IsCurve -> ComputeConcaveCornerFillet 0x180467df0 (NOT PORTED),
  else SetPartSrf (the loops cleared) + ComputeFillets 0x1804681b0; no fillet from it and +0x128 -> CheckForSurfOnNegativeSideOfPlane
  0x180467cb0 (the face's outer loop start uv, or the range middle, against the unmoved plane: d < -1e-6 in / -2.5e-5 mm -> the delete list
  +0x150); no fillet at all -> 1; Roll -> GenConvexCornerFillets / GenCurvePlaneFillets; Trim -> TrimPartSurfaces; +0x128 ->
  RemoveDeletedSrfsFromDatabase 0x18046b990 (delete_ent of the face's +0x58 or the surface's +8 entity).
- ComputePlaneFillets 0x1804681b0: TryNextQuadrant allowed when !(fillets > 0 || surfaces > 1); MaSurfFillet::TryNextQuadrant 0x180494580
  (q = 1: the offset reversed, IsCurve -> q = 2; q = 2: reversed back) while q < 2; per unioned part loop: spine = GetEdgeSplineNoFit,
  rail A = a copy of the pcurve on the base surface, rail B = a copy of the spine ProjectToPlane(drive plane, true, unit normal) 0x180408460
  (ProjectionMatrix4x3 0x1808ec960 (point d n, normal n, direction n) -> 4x4 -> MaCubicSpline::Transform 0x1803fc2f0 -> MaCubicCurve::
  Transform 0x1803eecd0); Refit3Splines; MaFilletSurf ctor 0x18041dd60 with type +0x90 = 1 (EvaluateSrf unaffected).
- MaSurfPlaneIntersect::BuildTrimmedModelSpaceIntersectionCurves 0x180495a90: on a face CheckUVEndPointsClose,
  BuildTrimmedModelSpacePartCurves, per part curve AddIntersectionCurve(copy) + GenPartSrfUnionedLoop (viewer/mcsrfint.c plane_one ->
  mi_ss_hook with no drive surface; viewer/mcsrftrim.c pl_hook).
- Ported: viewer/mcsrftrim.c mi_fillet_plane (Fillet, Find Multiples, Delete on the other side; the rest of GenFilletSurfs as Fillet to
  Surfaces: fil_finish), the command cui_srftrim.c G_SFILP + cui_geo.c (the loop, codes, preview flag, panel 6524 + the options section in
  mode 2). Refused at the build with a message (NOT PORTED): Trim, Join, Fillet off, Rails / Center / Surface Curve, Extend, Roll Over
  Edges, Chamfer, ComputeConcaveCornerFillet. Greyed: Flip Normal, Pick Pair, Analyze Max Radius (the readout empty), Variable fillet,
  Options (its controls are the section).
- Oracle: tools/peloader --srffilp (mccore_srffil.c mccore_srffilp_run: MaPlaneSurfFillet with Fillet 0, the fillets dumped as --srffil,
  plus the delete list) + tools/tests/srffilp_oracle.sh (srffilp_test.c, srffilp_cases.py: the SURFACING groups of srftrim_test gens 4,
  each surface alone and each group, four planes through the control box middle (z up / down, x up, y down), radii 0.1 / 0.25, delete on
  the other side on). 2026-12-04: 352 cases, 344 within 1e-9, 347 within 1e-6; 5 differ (239: 12 / 11 fillets, 261: 1 / 3, 262 / 277:
  spine node counts, 278: a value drift) - the plane / surface march (mcsrfint.c) takes other steps there, as the surface / surface march
  differences of Fillet to Surfaces (SF-4). The delete lists agree in every case.

## 7. The preview flag of Fillet to Surfaces and the Options dialog 1111 (2026-12-05, branch srf-next2; user decisions SN-1 / SN-2 / SF-3)

New dumps (main checkout, gitignored): decomp/surffillet/msgmap_dlg12.txt (MemDump mccad 0x18064d200:1344: the message maps of CSurfFilDlg1 at
0x18064d240 and CSurfFilDlg2 at 0x18064d540); the options dialog's map 0x180418280 and the handlers below were read with objdump on mccad.dll.

- Message maps (entries {msg, code, id, last, sig, pfn}): CSurfFilDlg1 (6516): 358 -> FUN_1800a8800 (the Variable group), 740 CBN_KILLFOCUS ->
  FUN_1800a8fc0, 3015 EN_KILLFOCUS -> FUN_1800a9200, 2944 -> FUN_1800a9c00 (0x65), 2945 -> FUN_1800a9c90 (0x66), 993 -> FUN_1800a9a20 (0x69),
  25323 -> 0x1800a99c0 (PostMessage(0, 0x8028, 0x6c, 0)), 2949 -> FUN_1800a8a10, 994 -> FUN_1800a82f0, 2950 -> FUN_1800a9cc0, 2951 ->
  FUN_1800a8f30, 25344 -> FUN_1800a8470, 25324 -> FUN_1800a9ab0, 3666 -> FUN_1800a9d50, 850 / 1026 / 862 / 1027 / 1028 -> FUN_1800a87a0 /
  92d0 / 9330 / 9b40 / 8740, 12321 -> FUN_1800a8410. CSurfFilDlg3 (6524, map 0x18064d740, msgmap_dlg3.txt): 25344 -> FUN_1800a8570, 25324 ->
  FUN_1800a9b10, 25323 -> 0x1800a9a00 (0x6c) - section 6 named FUN_1800a8470 / 9ab0 there: those are dialog 6516's (the bodies are the same
  at the same offsets).
- OnInitDialog of 6516 (FUN_1800a8a70) and of 6524 (FUN_1800a8d90): Apply (12321) disabled, then +0x19b0 (the Auto preview box) = 0 and
  UpdateData(FALSE): the box starts unchecked in every run, whatever the statics' +0x22 hold. Ported for both commands (cui_geo.c geo_begin).
- Fillet to Surfaces' loop (apps.c l.2140-2231, 2534-2604, 2766-2878) now as Fillet to Plane's: the panel hidden during select_multi_surfs
  (Ordinal_13643(panel, 0)); with both sets in, cVar7 = 1 (a build is due) and at the loop's top: preview flag cVar24 off -> FUN_1800aa420(panel,
  1) only (Apply enabled); on -> UndoTransStart + FUN_1800a2760 + (fillets made) sktcher_live_color + Apply enabled. cVar24 = the panel struct
  +0x22 that FUN_1800aa690 reads from +0x28f0 before it sets +0x28f0 to the box: Preview (FUN_1800a9ab0) +0x28f0 = 1, the box (FUN_1800a8470)
  +0x28f0 = the box and Preview enabled only while it is off, the Options dialog (FUN_1800ab460) +0x28f0 = +0x22. Enter (event 8, key 0xd):
  0x6d when (off and due) or (on and fillets made). 100 / 0x6d: off and due -> UndoTransStart, the build, UndoTransCommit (nothing made:
  UndoTransTerminate); on and made -> sktcher_main_color + UndoTransCommit; the sets emptied and select_multi_surfs again (0x6d:
  FUN_1800aa420(panel, 0); 100 ends the loop). 0x6b: FUN_1800aa690, UndoTransTerminate, cVar7 = 1, back to the top.
- CFilSurfOptDlg (FUN_1800a5d90, dialog 1111, 143 x 254 du): DoDataExchange FUN_1800a6160 (11 check boxes, the real 1024, DDX_Radio 1494 /
  1314); OnInitDialog FUN_1800a6410 + FUN_1800a62a0 (enables: 1022 only in mode 0, 1023 not in mode 2, 3029 only in mode 2, 1025 / 10140
  while use_old_fillet_surf_creation is 0, 1494 / 1297 by Trim Yes, 1314 / 1323 / 25078 by Trim Yes in mode 0 and disabled otherwise - ids
  0x5d6 / 0x511 / 0x522 / 0x52b / 0x61f6 from the disassembly); its map 0x180418280: 3002 BN_CLICKED -> vtable +0x380 = FUN_1800a6610
  (UpdateData(TRUE) + FUN_1800a62a0), 1024 EN_KILLFOCUS -> 0x1800a6530 (UpdateData(TRUE): mfc120 ordinal 13906), NM 0xfff4 -> FUN_1800a63f0
  (tool tips); OK FUN_1800a6540 (UpdateData(TRUE), the join tolerance into its static when >= the lower bound +0x2b38 = 0, FUN_1800a6700 = the
  statics, UIDialog::OnOK); no Cancel in the template (the close box = IDCANCEL). Each run constructs it once from the statics and copies it
  into the app's struct (FUN_1800a67b0; l.2147 / l.3928): the builds use that struct; 0x6c (l.2737-2752 / 4428-4445): opt[7] = the panel's
  Trim, FUN_1800a6920 (struct -> members), DoModal, FUN_1800a67b0 (members -> struct; no exchange after DoModal, so a Cancel keeps what the
  last UpdateData(TRUE) - a Trim Yes click or the edit's kill focus - took), the panel's Trim = opt[7], struct -> panel, then 0x6b.
- Ported (cui_srftrim.c filopt_*: FILOPT_1111 + the state; Qt chaindlg.cpp FilOptDialog; steps filopt:ID / filopt:edit=T / filopt:close /
  filoptdump and, through the widgets, filoptdlg / filoptdlgset:ID|edit=T): the Options buttons of both panels open it (code 7); the panel's
  options section is gone; the gpset oN / jtol / del / which keys are gone (the statics change only through OK, as in Mastercam). NOT PORTED:
  Help, selection cues / expressions in 1024 (they fail Validate like other text), the kept window position (SN-3).
