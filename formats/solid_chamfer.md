# Solids > Modify > Chamfer (One Distance / Two Distance / Distance and Angle) - decode (Mastercam 2017, mcgeomsld.dll)

Decoded 2026-11-24 (Ghidra project `~/mastercam-re/ghidra_sld`, `DecompAt.java`; local dump `decomp/solidchamfer/chamfer1.c`, not committed).
Rule 1: every statement cites a function. **NOT DECODED** = not read yet. Companion: formats/solid_fillet.md (same app shape),
formats/occt_3d_plan.md S9 (the earlier survey this refines).

## 1. Command flow
- FT `sldChamferOneDist` / `TwoDist` / `DistAngle` = `sldChamfer(int)` 0x18010ab80 (PARAM 0 / 1 / 2): `sld_solids_ok(1)`; DAT_1803b9720 = type (anything else -> 0);
  `SolidsChamferApp` ctor FUN_1801b9b50, run FUN_180165170, dtor FUN_1801b9dd0; returns 0 when the app ran OK, else 3.
- App ctor FUN_1801b9b50 (new, not editing an op): P = app+0x228 (struct `SLD_CHAMFER_PARAMS`, 0x20 bytes):
  | off | type | meaning | default |
  |---|---|---|---|
  | +0x00 | int | type 0 One Distance, 1 Two Distance, 2 Distance and Angle (= DAT_1803b9720) | the FT's PARAM |
  | +0x08 | double | distance 1 | `RegisterVariable(&DAT_1803e9640, 2.0, 0.1)` (metric 2.0 / inch 0.1, session variable) |
  | +0x10 | double | distance 2 (types 0 / 1) or the angle in degrees (type 2) | `RegisterVariable(&DAT_1803e9648, 2.0, 0.1)`; type 2: DAT_1803bac28 (= 45.0 per formats/occt_3d_plan.md S9) |
  | +0x18 | byte | NOT DECODED name; ps_chamfer: 0 = every edge set in one go then ONE fix-blends, non-zero = edge by edge (ps_is_tag test, fix blends after each) | NOT DECODED |
  | +0x19 | byte | blend option: 0x47ea, or 0x47eb when set (the fillet's "propagate" token: formats/solid_fillet.md 5) = Propagate along tangencies [inferred from the same token] | NOT DECODED |
  The name (app+0x61, 0x40 bytes) = string mcgeomsldres 0x390 / 0x391 / 0x392 ("One Distance Chamfer" / "Two Distance Chamfer" / "Distance and Angle Chamfer");
  `set_clr_sel_bits(0, 4, 0, 4, 0x1f1fff, 0, 0)` + `ps_reset_all_hilights()` clear the selection; the FT name re-posted by OK-New is the command's own.
- `sld_chamfer` 0x18010a260 (lists: bodies, faces, edges as CArray<int>, the per-edge byte array CArray<char> = the reference-face side of each edge,
  P, name, SldChamferOp*, version, replay flag): per body (the list built by FUN_180096530 from the picks, last first): the body's picked faces / edges; a body picked
  as a whole (flag byte +4 of the entry) = all its edges (`PK_BODY_ask_edges`, side 0); picked faces = their edges (`PK_FACE_ask_edges`), the side byte = whether the
  edge's `ps_get_edge_faces` face 2 is the picked face. New op (not replay): op = `SldChamferOp` (ctor FUN_180277a60, 0x118 bytes), name, the face list
  (FUN_180275970), the edge list (FUN_1802757d0), the per-edge side array (FUN_1802756d0); a whole body: op+0x90 = 1. Then `ps_chamfer(body, op version,
  P, n edges, edges, sides, version)`; success: `sld_dirty`, the op's records (FUN_18004a4b0 -> FUN_180265420 / FUN_1802656b0, as fillet 5.3 / 6.2),
  P copied to op+0xf0 (0x20 bytes: +0 int, +4 .., +8, +0xc, +0x10 .., +0x14.. - the four 16-byte blocks, i.e. the whole struct), `FUN_180262b50` appends the op.
  Failure: the op is deleted, result 0.
- `ps_chamfer` 0x18003ff90: per edge (or all at once, +0x18) `FUN_180032890`; then `FUN_180036580` (PK_BODY_fix_blends, as fillet) and `FUN_18004b9b0`.

## 2. The kernel call per edge (FUN_180032890 (edge, side flag, P, out list)) - literal
1. `PK_EDGE_ask_blend`; an edge that already carries a blend of kind 0x47e0 is skipped (return true); `PK_EDGE_is_smooth(edge, 0x88e368f1)` true: skipped (true).
2. `ps_get_edge_angle(edge, &theta)` (the dihedral angle between the faces); failure -> message 0x13d. Type 2 with `theta - tol < angle_degrees * pi / 180` -> message 0x13f
   (the chamfer angle must be smaller than the faces' angle).
3. Units: d = P+0x08 / 1000 (metric) or / 39.37007874015748 (inch) = metres. Type 0: d1 = d2 = d. Type 1: d1 = P+0x08 / u, d2 = P+0x10 / u (u as above: 1000 / 39.37...).
   Type 2: d1 = P+0x08 / u, a = P+0x10 degrees: d2 = sin(a) * d1 / cos((a - theta) + pi / 2).
4. The 2D solve: phi = pi - theta; point Q = (d2 cos phi, d2 sin phi); the line through (d1, 0) along (-1, 0) meets the line through Q along (-cos phi, sin phi);
   r_a = |s| along the second line, r_b = |t| (the code: dVar14 = cross of the two unit directions; if |cross| < tol the intersection fails -> message 0x141).
   Ranges (range1, range2) = (|r_b|, |r_a|), swapped when the side flag byte is non-zero.
5. `PK_EDGE_set_blend_chamfer(1, &edge, range1, range2)` with the blend options: type tag 1, 0x47ea (0x47eb with +0x19), setback/overflow tokens 0x47f4 / 0x47fe,
   0x4809 / 0x4813 / 0x481c / 0x4827, tolerance 1e-5 (when both ranges <= 2e-5: max(range) / (tol + 2)); the faces created are collected into the out list.
   Failure: message 0x158 unless one of 0x13d / 0x13f / 0x141 was set (box, caption 0xc9).
For the perpendicular case (theta = pi / 2) type 0 gives ranges (d, d) (checked by hand: the two lines meet at distance d from the edge on both faces).

### 2a. The ranges worked out (2026-11-24; the 2D solve of step 4 in closed form)
With phi = pi - theta: t = (d1 - d2 cos phi) / sin phi, s = (d1 cos phi - d2) / sin phi; (range1, range2) = (|t|, |s|), swapped when the side byte is set.
Right angle: (d1, d2). Type 0 at other angles: both d tan(phi / 2) - Parasolid's "distance" is not the length along the faces off a right angle.
## 2b. The record (SldChamferOp, type 10; vtable 0x18030a6a8, ctor FUN_180277a60 = 0x118 bytes)
Read FUN_180277f10 (slot 20), write FUN_1802783d0 (slot 21), size FUN_180277bb0 (slot 19), replay FUN_180278010 (slot 25), edit FUN_180277c70.
= fillet's McSldEntOp base (read FUN_180274c80, size FUN_180274ad0: formats/solid_fillet.md 6.1) + P (0x20 bytes at op+0xf0; 0x16 bytes packed
{int, double, double, u8, u8} when the SysFile version is 1..9) and **no variable-radius trailer**; size check = base + 0x20 (0x16). The per-edge side
bytes are the base's op+0xc0 flag (1) + op+0xc8 array (FUN_1802756d0 SetInputEdgeRefs, one byte per list-B edge) - the "u8 (+ nB bytes if set)" of 6.1,
which is cleared in every fillet op and set here. Replay: faces / edges not found -> sld 299 (box, caption 0xc9).
NOT verified against a real file: no part with a chamfer op is on this machine.
## 2c. Port status
`ocs_chamfer` (viewer/occt_solid.cpp, occt_solid.h): BRepFilletAPI_MakeChamfer through the fillet's step (same names / provenance);
tools/tests/sld_chamfer_test.sh = closed-form volumes (one / two distances, distance + angle, angle >= face angle refused, all 12 edges valid).
SETTLED on the real kernel (formats/solid_ps_oracle.md 3.1): Distance 1 lies on the picked face (range1 = the first fin's face, the side byte swaps); ranges are not along-face lengths off a right angle - the user's distances are (3.2, port fixed);
a whole-body pick uses side 0; the faces' order from OCCT stands for Parasolid's.
## 2d. The command (ported 2026-11-24, on the Constant Fillet's code)
`fl_start_cham(type)` (cui_fillet.c; `fl_cham` = type + 1; one session block `ch_sess`: distance 1 / 2 2.0 mm / 0.1 inch, the angle 45 at every start of type 2) with the
fillet's pick (Body / Face / Edge, Shift tangents), list, preview, OK / OK-New / OK-Regen / Cancel, edit and undo; panel (filpanel.cpp): no Overflow, One "Distance", Two
"Distance 1" / "Distance 2" + Switch All Reference Faces, Distance and Angle "Distance" / "Angle" + Switch; validator sld 2038-2045; prompts sld 449 / 506; names sld 912-914.
Sides (sld_chamfer): edges of a picked face: 1 when the picked face is the edge's second face; picked edges: the Switch toggle (stored as op+0xc8 side bytes, SldChamferOp);
bodies: 0. Failure: sld 344 (the specific 317 / 321 are not mapped from OCCT). The op is written by `build_op` (cui_sldsave.c: type 10, P via sld_champ_put, side bytes) and
read back by the test step `sldnew`; the project file keeps the feature as a `CHAMFER` line (cui_feat.c).
ASSUMED (needs OK / a real part): P+0x18 = Mitered corners, P+0x19 = Propagate along tangencies (defaults 0 / 1 as the fillet); Mitered is stored but built as one batch;
Propagate off is refused (as the fillet's SOL-F1). Tests: tools/tests/chamfer_scene.sh (closed-form volumes, history ops, validator, edit + undo; no saved part: the part save
needs the user's operation defaults library, absent here, so the written .mcam of a chamfer is NOT checked against Mastercam).
Not ported: a chamfer on a solid read from the part (as the fillet: no names until its history is replayed).

## 2e. Panel title, messages, the round case (2026-12-12, branch vid-solids; dumps decomp/vid_solids/cham1-4.c, Ghidra project ghidra_sld, read-only)
- **Panel title** (`FUN_1801ba9a0` = SolidsChamferApp vtable slot 3 `FUN_1801ba3f0`'s panel step; vtable 0x1802f8cd8): by P+0 type the model
  `ISolidsChamferOneDistanceManager` / `TwoDistance` / `DistanceAndAngle` (dialogs FUN_180246020 / FUN_18024bcd0 / FUN_1802402a0), then
  `Ordinal_8010(title, 0x390 / 0x391 / 0x392)` and `CreateInFunctionPnl(dialog, title)`: the dock title is **sld 912 "One Distance Chamfer" /
  913 "Two Distance Chamfer" / 914 "Distance and Angle Chamfer"** (the same strings as the op name of the ctor FUN_1801b9b50). The Qt dock showed the
  fillet's sld 823 "Constant Radius Fillet" for every chamfer: fixed (mainwindow.cpp syncFillet; test hook `fldock`).
- **Message texts** (exports/mcgeomsldres_strings.tsv): 0x13d = sld 317 "Angle between faces varies, cannot chamfer", 0x13f = 319 "Specified angle too
  large", 0x141 = 321 "Chamfer ill-defined", 0x158 = 344 "General Failure creating chamfer", 299 "Chamfer input edge(s)/face(s) not found." -
  ex_sld had none of them, so the 344 box had no text ("(no text)" in the log, no box). Added; the 344 box carries OpenCASCADE's reason under it
  ("apprenticeCAM: ...", as the fillet's SOL-F4 538 + 665 box).
- **The TITAN 1M case** (tutorial video bs5zE-IUq14 t=1000-1060 s, guide only): R0.01 fillets on the block's four vertical corners, then One Distance
  Chamfer 0.01 along the top edges with Shift (the tangent chain runs over the fillets' top arcs). Reproduced (solid_scenes `vid_cham_titan_in`:
  4 x 1.9 x 0.75 in, R0.01 on the four corners, the closed top chain of 8 edges): 0.01 -> BRepFilletAPI_MakeChamfer has no result ("reports no
  place"); 0.011 / 0.02 -> a body BRepCheck rejects ("the chamfered body is not valid"); 0.009 / 0.0099 -> built. The same in mm (100 x 50 x 10,
  four R5 corners): 4 built, 5 no result, 6 not valid. One R5 corner, the open chain of 3 edges (`vid_cham_round_eq` / `_gt` / `_lt`): 5 built,
  6 not valid, 4 built - distance = radius fails only on the closed chain here. On the top face the chamfer's edge is the arc offset toward its centre
  by the distance: radius R - d = 0 (a point) or below. Mastercam (Parasolid) builds it (the video); OCCT does not - **not fixed** (no OCCT option
  found; a different construction would not be Parasolid's). The failure now names the cause (occt_solid.cpp `cham_arc_why`: a picked circular
  edge whose distance on a face on the arc's centre side is >= its radius) in the 344 box.
## 3. NOT DECODED yet (next)
- The panel (`SolidsChamferManagerView` BAML; fields known from formats/occt_3d_plan.md S9), the validator ranges (angle 0..90: sld 2045), the +0x18 byte's panel option.
- `SldChamferOp` read / write / size (vtable of FUN_180277a60) and whether the record equals fillet's 6.1 layout with the extra side array. No corpus part with a
  chamfer op exists on this machine (the 2025 samples' solids do not read), so a writer cannot be checked against a real file here.
- OCCT mapping: `BRepFilletAPI_MakeChamfer::Add(d1, d2, edge, face)` with the reference face = the face on the side flag; the distance-angle case needs the Parasolid
  ranges of step 4 above (they are the OCCT distances along the two faces).
