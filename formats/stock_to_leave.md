# Stock to leave - inventory and port status (branch stock-leave, 2026-12-10)

Top priority from the user (2026-12-10): stock to leave decoded and ported for every toolpath op. This file lists, per op the app
generates, the stock-to-leave fields and how our generator applies each one. Record offset = op offset + 0x68.

Classes: **DECODED** (from the decompile, cited), **MEASURED** (fitted to Mastercam's output), **INFERRED** / ours (labelled in the
code), **REFUSED** (the op is not generated, with a message), **IGNORED** (the field is read nowhere / not applied).

Corpus (2026-12-10 scan of the 1,381 .mcam / .mcx-* parts under <user-parts> and <mastercam-samples>, 843
ops read): non-zero wall stock 0x2e0 in ops of opcode 3 (1), 10 (15), 110 (6), 132 (1), 134 (37); non-zero floor stock 0x888 in
opcode 1 (22), 2 (5), 3 (10), 102 Facing (3, all X9-made), 45 / 46 (18), 112 / 113 (4), 134 (41). Op 132 (XY 0x13c0 / Z 0x13c8):
mostly XY >= Z; no Horizontal Area op with XY < Z and no op with a negative stock.

## 1. Common 2D fields

| Field | Record | Where | Class |
|---|---|---|---|
| Stock to leave on walls (927) | 0x2e0 (op +0x278) | cam_fileop.c params_from_record `p->stock_xy = D(0x2e0)`; new ops: mcam_saveops.c writes it (not Drill / Thread) | read; applied per engine (2) |
| Stock to leave on floors (928) | 0x888 (op +0x820) | cam_fileop.c params_from_record: mccore set_depths (decomp/mccore_depths.c l.363-403; disassembly 0x18089f76a-0x18089f849): depth + floor stock, and the break-through amount only when the floor stock < tol (cam_bt_eff). Same rule in core_ui/cui_ops.c (op dialog heights) and mcam_saveops.c (depth written back without the stock) | DECODED |
| Facing (opcode 0x66) floor stock | - | set_depths takes the mccore global DAT_181378c50 instead of op +0x820. It is in .data's uninitialised part and nothing writes it (Ghidra RefsTo: one READ, in set_depths) = 0: **Facing's depth ignores 0x888** | DECODED; fixed 2026-12-10 (2.1) |

## 2. 2D ops

| Op | Walls / XY | Floors / Z | Class |
|---|---|---|---|
| Contour 2D | pass offset = finish / rough spacings + R + stock (cam2d.c gen_contour; decomp/mcmill_ctour.c l.1643-1668: dVar42 += op +0x278) | set_depths | DECODED |
| Contour tapered walls | ct_taper_stock = tan(a)(Zc - z) + (rc + stock)/cos a - rc (FUN_1800569a0 / FUN_180056a70) | set_depths | DECODED |
| Contour 3D (gen_contour3d) | taken only with \|stock\| <= tol (bnci_ctour mcmill_ctour.c l.413-421), else the contour loop | floor stock + depth (FUN_18005ef90) | DECODED |
| 2D chamfer | the offset includes op +0x278 like every contour (mcmill_ctour.c l.1650-1668: R of the chamfer + stock) | tip = set_depths depth - width / tan - tip offset (l.1105-1112); the reader puts the top at that depth | DECODED |
| Pocket (standard, islands, open, taper, finish) | tool-centre bound R + stock (FUN_1801d4620; islands FUN_1801c68e0 l.313551; open FUN_1801e6970 l.334785; taper FUN_1801e5de0 l.334347); control-only finish adds it (l.317960-317968); stock above islands 0x1398 (FUN_1801c7970 l.314966) | set_depths | DECODED (taper: "not checked against Mastercam") |
| Pocket remachining | FUN_1801ec130(chains, r, stock) l.338251 (display-stock band l.338594-609 not done: no effect on the cuts) | set_depths | DECODED |
| Contour remachining | cam2d_remach_gen.c (l.58410-58422, l.58134-58160) | set_depths | DECODED |
| Facing | none (page hides 927; the engine has no wall stock) | none (1, Facing) | DECODED |
| Slot | b0 = D/2 + s + nf fs; Wr < 0 refused (mcmill_2d_engines.md 1 step 7) | set_depths | DECODED |
| Helix Bore | rr = rh - stock - R (2.1.4) | set_depths | DECODED |
| Circle Mill | MPass base = stock (3.2, FUN_1800412d0) | set_depths | DECODED |
| Thread Mill | no wall stock (0x2e0 not used); diameter allowance 0x1268 (FUN_1802374d0) | depth from 0x1248 (its own page), no 0x888 | DECODED |
| Dynamic Mill | containment mcce_contain_regions; region wall FUN_1801ac7e0 + vtable +0x38 FUN_1802a70d0 (sign by +0x16c); islands grown by the stock; +0x16d flag (stock <= 1e-12, l.2204); open-chain extension \|stock\| + 4D + .. (l.1975) | set_depths | DECODED. REFUSED: a containment piece offset into several bounds / an island from the wall-stock offset with containment (cam2d_dyn.c ~l.1800, mcce_dyn.c ~l.8785, NOT PORTED) |
| Dynamic Contour | per chain MCCECalcContourOffset(0x105, sign 0x5d2 x stock) (FUN_1801ac7e0 l.17528-17545); Contour Wall "stock thickness" 0x1748 / 0x1750 / 0x1758 (mcce_dyn.c ct_t0..2) | set_depths | DECODED. REFUSED: finish passes (FUN_180045770's roughing -> finish link) |
| Peel | this+0x150; < -tol: the side curves offset by \|stock\| then 0 (l.6823-6834); finish n x spacing (l.6849-6852); wall region (PackageSomething l.5703-5733) | set_depths | DECODED. REFUSED: finish passes with several wall-stock pieces (cam2d_dyn.c ~l.611) |
| Blend Mill | style 4, or style 3 when > 0 (l.4683-4693); compensation s + n x spacing (l.36695-36771) | set_depths | DECODED |
| **Area Mill** | cam2d_area.c: the region offset by R + stock_xy (ToolThicknessXY / Z = 0 in the macro, area_mill.c). Mastercam applies 0x2e0 in PackageSomething's bound sets (ComputeOffsetsAtDepth / FUN_1801ac7e0, area_mill.md 4): **NOT DECODED** there; ours is MEASURED (outer pass clearance 4.000 for R 3 / stock 1) | set_depths | MEASURED - owned by the area-link agent (branch area-link), not changed here |
| Engrave | its own field S+0xc8 (not 0x2e0): tip and major radius + s, overlap corrected (FUN_18004aea0 core6.c l.307-330); a radius <= 1e-12 is Mastercam's error | heights S+0x58 / +0x60, no floor stock | DECODED (engrave_engine.md l.1917 "refused" is stale) |
| 2D HST tapered walls | - | - | REFUSED (cam_fileop.c ~l.1081, record 0x136a) |
| 2D HST island depths, stock above islands 0x1778 | - | - | REFUSED (island depths: cam2d_dyn.c ~l.60) |

Negative wall stock: Peel, Dynamic, Blend Mill and Engrave handle it as decoded; Contour, Pocket, Slot, Helix Bore and Circle Mill pass
it into their offsets as the decompile does (no special branch there).

`CamParams.wall_stock` (cam2d.h, CLI `--wall`) is read by no generator: a leftover of the Dynamic Contour stand-in, the real field is
0x1748 (mcce_dyn.c). IGNORED (harmless).

### 2.1 Facing floor stock (fixed here)

Before 2026-12-10 params_from_record added 0x888 for every opcode; core_ui/cui_ops.c (the dialog's heights) already left it out for
Facing. Now both follow set_depths: Facing's depth = depth (+ chain Z when incremental) minus the break through when on. The three
stored Facing ops with floor stock (BRACKET4 op 8, bracket4-dashed op 8, buckle-v8 op 41; floor stock 1, all **X9-made**) cut at
depth + 1 in their NCI: Mastercam X9 added the floor stock for Facing, 2017 does not. Their oracle moves from 0.000 to 1.000 (the
Z of every pass). Question **SL-1** (below).

The op dialog: the Face Cut page's "Stock to leave on floors" (2942 / 928) is now live - it shows the record's 0x888 (the defaults op's
for a new op) and writes 0x888 without moving the bottom; hf_apply writes the depth 0x1a0 without it for Facing (core_ui/cui_opdlg.c).
Before, the control was not live and a new Facing op's dialog took 0.

## 3. 3D classic surface ops

One stock for walls and floors (0x2e0), check stock 0x1230 (surf_rough.md l.83).

| Op | Drive | Check | Class |
|---|---|---|---|
| Rough Pocket 10 / Multisurface Pocket 131 | sp = max(stock, -rc); Rb = rc + sp, flat Fo; levels bottom + stock (cam3d_srough.c; sr 2.3, ms l.493058-493094) | refused (mcmsurfres 249 / FUN_180290fb0 NOT DECODED) | DECODED (a stock below -rc is clamped as decoded) |
| Rough / Finish Parallel, Finish Radial | 0x2e0 (cam3d_srough.c sr_parallel) | refused | DECODED |
| Finish Contour 15 | 0x2e0, depth flag 0x144e (surf_classic2 3.1, ms l.438263) | refused | DECODED |
| Rough / Finish Project | 0x2e0 (gen_project_x, ms l.429071-429095, argument order inferred) | refused | DECODED / partly INFERRED |
| Rough Plunge | 0x2e0 | refused | DECODED |
| Finish Pencil 39 | XY = Z = 0x2e0 + l (FUN_18007a988, mk l.91071-91199); a negative stock as it is (the +0x38 flag is 0, 4) | refused | DECODED; since 2026-12-10 a negative stock is generated; corner radius + stock < -tolerance (record 0x1240 = K+8, K = TP+0x60; FUN_18007bb48 mk l.91655-91660 -> FUN_1800f1860) REFUSED |
| Finish Flowline 14 | tube C = P + s(r + stock)N (FUN_18003cd50 l.42174-42345); gouge check stock - 2.01 tol ours (FL-3) | refused | DECODED / gouge INFERRED |
| Blend | ball R + stock (ball tools only; stock < -R refused) | refused | INFERRED (the projection FUN_18028e8b0 is a substitute) |
| Scallop op 43 (cscallop) | stages ported (cs_port.c), no generator | - | DECODED, not wired |

Check stock 0x1230 is never applied because every classic op refuses check surfaces (their contact solvers are NOT DECODED).

## 4. 3D High Speed (op 132)

XY 0x13c0 = TP+0x318, Z 0x13c8 = TP+0x320 - decoded 2026-12-10: **Decoded 2026-12-10 (stock-leave)**: mccore FUN_180923f60 (decomp/proj/d4.c l.62-255) copies the op into the TPHSTToolPath T: T+0x280 = op +0x1238 (l.91), T+0x378 / T+0x380 = op +0x1358 / +0x1360 (l.122-123); mckernel's TP block is K = T + 0x60 (FUN_18006dd68 mk l.84691 param_1[3] = param_2 + 0x60; K+0 = the opcode FUN_1809232b0 writes at T+0x60, decomp/poszlo/setup.c l.57-58), record = op + 0x68. So TP+0x318 / +0x320 = record 0x13c0 / 0x13c8 and TP+0x220 = record 0x12a0 (FUN_180922ad0 d4 l.262-272 adds op +0x2b8 / +0xc30 to it with rest material, record 0x166f / 0x15f4) (hst3d_port_plan.md 6.6); check stock 0x12a8. McHmm's
ToolThicknessXY / ToolThicknessZ come from the macro builder FUN_180071314 (mk l.87496-87611):

- Horizontal Area (TP+0x45c = 3): XY = TP+0x318, Z = min(XY, Z); a negative stock below the corner radius: XY = max(0, XY - Z) - t,
  Z = -t (horizontal_area.md 1).
- every other style: FUN_18006e7cc (mk l.85023) sorts the stock into a mode: m = min(XY, Z), r = corner radius (FUN_180096984 =
  tool +0x10), T = TP+0x220 if > 1e-12 else 0.001 (inch) / 0.025 (mm):
  - mode 1: r + m < -T (also every negative stock below -T with a flat end mill): FUN_18006f2e8 / FUN_18006f3a4 turn the stocks into
    XY = max(0, XY - Z) - (r - T) (r > T), Z = max(0, Z - XY) - (r - T) (r > T) or + T, and the negative part goes to the other path
    path (mk l.91648): FUN_1800f1860 (mk l.186094) is decoded 2026-12-10: it only reads the 0x168-byte header tmpmmlu.tmp (mcmsurf FUN_18025bde0 ms l.398069 writes it) and returns header +0x60 (local_res8) and +0x10 (local_res20). The header comes from FUN_18022d0d0 (ms l.365449, called by FUN_180223410 l.359876): +0x10 = the drive bbox's min Z (param_11[2], ms l.365778 / l.366131), +0x60 = the Z of the artificial floor triangle below it (ms l.366198: min Z - 2 (10 chord + 0.5 in / 10 mm + stock + ...)). Then FUN_18007bb48 (mk l.91646-91672) clears job flag param_1[10] so the drive tmpmm5.tmp is reloaded through FUN_1800f211c (mk l.186532): FUN_1800688f8 (mk l.81667) drops every triangle with a vertex below r + header+0x60 + tol (the floor triangle), FUN_1801343a0 gives PosZLo / PosZHi = the model's Z range, PosZLo = header +0x10 when that is <= PosZHi (mk l.91745-91747). **What stays NOT DECODED is the drive model itself**: with op 132 mcmsurf writes tmpmm5.tmp from the stock (FUN_180220fe0 ms l.358672-358700: local_3060 = XY - max(Z, 0) and the OptiRough 0x1654 == 7 branches; FUN_18022d0d0 l.365686-365696 the larger |stock|), i.e. a stock-dependent machine model that the port's bare mesh does not reproduce - so mode 1 stays refused. **The drive model in mode 1 (decoded 2026-12-10)**: FUN_18007bb48 clears job +0x50 (param_1[10], mk l.91620 / l.91670), so FUN_18006eac0 (mk) reads **tmpmm5.emm** instead of tmphardmillraw.stl: mcmsurf's machine model. build_machine_model_enhanced (FUN_180220fe0, ms l.358275; _MCAssert name l.358630) fills a tool record with FUN_1802669e0 (ms; the interfacial tool: corner max(0, r + m), flat D/2 - r, taper / tool types 0x11 / 0xc / 0x15 / 0xd / 0x19 / 0x17 / 0xe) from m = min(XY, Z) and local_3060 = XY - max(Z, 0) (l.358672-358700, OptiRough 0x1654 == 7 branches), then FUN_1802638f0 (ms l.402008) offsets the drive mesh tmpmm4.tmp with **run_mctutl_offset** (mccore 0x180597e40 = a wrapper of **runIFKernelOffset**, the interfacial ifoffset DLL: IFOffset with Surfer / Facet / ... - interfacial.md 1 table), and for a negative stock offsets by 10 tol, strips (mutl_strip_emm), inverts (mutl_invert_emm), offsets again and inverts back (l.402160-402240). **So mode 1 needs the IFOffset mesh offset kernel (not decoded; several interfacial DLLs) - refused**; the rest of mode 1 (the floor-triangle filter, the Z range, the ToolThickness values) is decoded above;
  - mode 2: \|D/2 + m\| < 1e-5 in / 0.001 mm (a stock of minus the tool radius): both + that epsilon (decoded, not ported: refused by
    the mode-1 test for any tool with r < D/2 - T, i.e. only a ball tool can reach it);
  - modes 3 / 4 / 5 (negative above -r, positive, zero): ToolThicknessXY = max(XY, Z) + l, ToolThicknessZ = Z + l (l = (tol - r) / 2
    for Pencil with r < tol, mk l.87400-87407, else 0);
  - then with the flag *(param_1 +0x10) +0x38 set, a negative XY / Z is cleared to 0 (mk l.87584-87594). **Decoded 2026-12-10: 0 for
    every mcmsurf job.** param_1 +0x10 = TPHSTToolPath +0x20 (FUN_18006dd68 mk l.84690), which mccore FUN_1809251c0 fills from
    hstJobIdDat (decomp/poszlo/setup.c l.15-35), so the flag = hstJobIdDat +0x38. mcmsurf's job block (local_e8, ms l.13232-13262) is
    zeroed (local_b0 = +0x38 = 0, l.13259); FUN_1800199d0 (ms l.18034-18325) writes +0x08 .. +0x30 only and run_mchardmill_macro
    (decomp/poszlo/hardmill.c l.67-135) only +0x10 .. +0x27 (FUN_180a178e0, Project style 15). A negative stock is never cleared:
    our generators (no clamp) are right. The same flag gates the clear in FUN_18007a988 (classic Pencil op 39, mk l.91094) and the
    corner radius term of FUN_18007bb48 (mk l.91637-91640).

| Style | Passes | Check | Class |
|---|---|---|---|
| OptiRough (cam3d_rough.c) | sxy = max(XY, Z), Rb = Rc + Z, Fo = (R - Rc) + sxy - Z, weave at z - Z; PosZHi / PosZLo by Z (mk l.91783-91790) | merged into the drive (warning 282) | DECODED; mode 1 REFUSED |
| Area Roughing | as OptiRough; core offset ar_core_offset(XY raw, Z) | merged | DECODED; mode 1 REFUSED |
| Waterline | as OptiRough | 0x12a8 (c3_chk_open) | DECODED. XY > Z with the Voronoi offset DECODED 2026-12-10 (ToolShaftRadius = R + XY - Z, 6.3). REFUSED: mode 1 |
| Raster | as OptiRough, tip = drop + Z | 0x12a8 | DECODED; mode 1 REFUSED since 2026-12-10 (before: cut with our flat-tip tool) |
| Spiral / Radial / Scallop / Project (hst_grid_open2) | as Raster | 0x12a8 (Scallop: merged, warning 287) | DECODED; mode 1 REFUSED since 2026-12-10 |
| Pencil | max(XY, Z), Z, + l (mk l.87400-87407, l.87625-87655) | merged | DECODED; unequal XY / Z ported 2026-12-10 (the grown bull); REFUSED: Overthickness with stock below -Rc |
| Horizontal Area | XY, Z = min(XY, Z) (mk l.87501-87535); with XY < Z the near-flat triangles raised by Z - XY (FUN_180258310 ms l.395652-395661, l.395939-395947) | merged | DECODED. 2026-12-10: the raise now also on the default drive mesh (c3_mesh_op without MCAM_HST_MESH; before only with MCAM_HST_MESH=1, so the floors were left at the XY stock). Negative stock REFUSED |
| HST checks | tool R + t, Rc + t, t = 0x12a8 (ms l.359092-359109) | - | DECODED; a negative check stock REFUSED (tmpmmlu.tmp +0x160) |

Linker (not the passes; owned by the 3D HST linker agent): the linking tool profile S = R + XY - Z etc. (cam3d_finish.c, measured with
mchmm.dll), the layer-0 drop + ToolThicknessZ, the protect model with checks (P = check stock); the +0x1258 retract-height offset
(ToolThicknessZ + LinkClearSurfaceBy + LinkMinThinningTolerance) is NOT PORTED (kept safe).

## 5. Lathe

| Op | Stock | Class |
|---|---|---|
| Lathe Rough | X 0x11f8 / Z 0x1200; unequal via ShiftCtourInfo | DECODED; negative REFUSED ("NOT PORTED") |
| Lathe Finish | X 0x11d0 / Z 0x11d8 (OffsetContour 0x180057d10), negative two-step and X != Z ported | DECODED, not checked (no stored op with stock) |
| Lathe Groove finish | F+0x10 / +0x18 | DECODED; a negative stock larger than the offset REFUSED |
| Lathe Face | prm+0x28 (RoughStrategy0 / FinishStrategy0) | DECODED |

## 6. Gaps (open), most used first

1. Area Mill: 0x2e0 in PackageSomething's bound sets (ComputeOffsetsAtDepth / FUN_1801ac7e0) - the area-link agent's.
2. 3D HST mode 1 (negative stock below the corner radius, any negative stock with a flat end mill) and classic Pencil with corner
   radius + stock < -tolerance: the passes' ToolThickness values are decoded (4) FUN_18007bb48's other path (FUN_1800f1860, decoded 2026-12-10, 4)
   needs mcmsurf's stock-dependent drive model tmpmm5.tmp (FUN_180220fe0 / FUN_18022d0d0), NOT DECODED - refused in every style.
   Mode 2 (stock = minus the tool radius, ball tools only): the + epsilon is decoded but not ported (our flat-tip branch runs).
3. (done) Waterline XY > Z with the Voronoi offset: decoded 2026-12-10 (stock-leave): ToolShaftRadius is the plan default "ToolShaftRadiusUnAdjusted + (ToolThicknessXY - ToolThicknessZ)" (dis 1802fbf06, hst_linker.md 11.2; mckernel's tool writer FUN_180131b70 mk l.239491 writes only ToolShaftRadiusUnAdjusted), so VorProfileFlatRad = max(0, R + XY - Z - Rc) = Fo; gen_waterline takes Ra = R + XY - Z for VorProfileFlatRad, the profile Eva +0x208, BoundaryOutwardsOffsetRad, WeaveSubdivision and WeaveResolveAmbiguous. SWARF_METRIC op 3 (XY 1, Z 0; refused before) now runs: cut ref->ours p95 0.446 | ours->ref p95 0.530 | length ref 10239 ours 10289 (2026-11-12, before the refusal: ours->ref p95 1.237, 10519). Left: VorProfileFlatRad clamped at 0 (R + XY - Z < Rc) refused.
4. (done) HST Pencil unequal XY / Z and bull tools: bull-nose tools and unequal XY / Z stock (2026-12-10, stock-leave): the profile is FUN_18013e330(FUN_18013e200(ToolShaftRadius, corner), .., ToolThicknessZ) - shaft and corner both + Z, ToolShaftRadius = UnAdjusted + XY - Z (hst_linker.md 11.2); FUN_18013e200 sets the tool type +0x10 = 1 (corner 0), 3 (corner = shaft), else 2 (bull): only type 1 takes FUN_180253d20's |dz| test, so a bull runs the ball's step tests. Contact normal: (0, 0, 1) on the flat, (tube centre - contact) / corner on the torus (FUN_1802538d0 segment 0); contact height corner x (1 - n_z). The drop: ours, the exact bull drop (pc_bull_tri: facet touching point, vertex, edge by golden section on the concave lift), as the ball drop (FUN_180222a90 NOT DECODED); checked against a dense sampling (20000 random triangles, worst 0.00046 = the sampling step) and a corner 1e-7 below the ball giving the ball's 240 moves. Flat tips (corner + Z <= 0) stay refused (pencil.md 8).
5. Peel finish with several wall-stock pieces; Dynamic Contour finish passes; Dynamic containment offsets in pieces - refused.
6. Classic surface check stock 0x1230 - unused while check surfaces are refused.
7. 2D HST island depths (stock above islands 0x1778) and tapered walls - refused Both run through PackageSomething / ComputeOffsetsAtDepth 0x18029f010 + FUN_1801ac7e0 (island depths: l.5669-5702 and the per-level FUN_1801b33b0; taper: FUN_180050910 per depth), which the area-link agent owns since 2026-12-10 - left to it.

## 7. Questions

- **SL-1** ANSWERED 2026-12-10 (user_decisions.md): 2017 behaviour kept.

- **SL-2** (found on the way, not changed): our Linking page's Depth shows the bottom (record depth + floor stock + break through,
  opdlg_port_audit.md 9.3) where Mastercam's Depth edit is the record's 0x1a0; so typing -3 with a floor stock of 1 gives the record
  -4 here (scenes sl_slot_stock / sl_circle_stock / sl_helix_stock: depth -3, stock 1 -> 0.3, bottom -3.7; Mastercam would cut at
  -2.7). Change the page to Mastercam's convention?

## 8. Tests

- op suite scenes (tools/tests/op_scenes.txt, sl_*): sl_face_floor (new Facing, depth -3, floor stock 1: bottom -3), sl_face_stored
  (BRACKET4 op 8 regenerated), sl_slot_stock / sl_circle_stock / sl_helix_stock (wall 0.5, floor 0.3).

- Classic Pencil (PENCILSEAMS.mcx-9 op 1, offsets off with --rec 1324=s:0): stock 0 -> 240 moves, -0.01 -> 246 moves, -0.2 (below the
  0.125 ball radius) refused. No stored op with a negative stock and no DLL oracle for op 39: unchecked against Mastercam.

- Facing: tools/oracle.py BRACKET4.mcx-9 op 8 (X9 NCI): 1.000 after the fix (was 0.000) - expected, X9 vs 2017.
- Horizontal Area: tools/tests/horiz_test.sh scene "XY 0 / Z 0.01" (levels as the stock-0.01 scene); the harness's link list was
  stale on master (rg_m47 horiz_test.log: undefined lathe / probe / ifk symbols) and is fixed here.
