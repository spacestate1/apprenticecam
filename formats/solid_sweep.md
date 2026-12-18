# Solids > Sweep (2026-11-26) - port status

Sources: decomp (local, decomp/solidsweep/) sld_newSweepV8 0x180110300, sld_sweep_v8 0x18010f230, ps_analyse_sweep_chains 0x1800f6300, ps_flow_sheet_v8 0x1800f73a0,
FUN_1800f5860 / FUN_1800f59b0 (moving the section), FUN_1800f9680 (spline path segment), FUN_18028a430 / b960 / b9a0 (SldSweepOpV8); resources mcgeomsld.ui.dll
solidssweepmanagerview.baml and mcgeomsldres.dll strings. Not run against Mastercam or Parasolid.

## Decoded and ported
- Sections: every chain planar (sld 657) and closed (sld 645), in any plane; message caption sld 201. Grouped and nested per plane like Extrude's (our nesting rule).
- Path (the "Along Chain", open or closed): neighbouring entities tangent within 5 degrees, a closed path's last and first too (sld 659).
- The section plane must meet the path (sld 660). Of all the pierce points, the one nearest the centre of the section's bounding box is used; the path's ends count within the system tolerance.
- FUN_1800f5860: the section is carried from the pierce point back to the path's start: a line segment translates it, an arc rotates it about the circle's axis, segment by segment.
- ps_flow_sheet_v8: from there each segment sweeps the section: a line = PK_BODY_sweep by its vector, an arc = PK_BODY_spin about the circle's axis; the end face is the next
  segment's section; the pieces are united and the redundant edges deleted. Failure: sld 250.
- Types Create / Cut / Boss, a single operation or one per group, as sld_sweep_v8 (same shape as sld_extrude's).
- Op types 6 / 7 / 8 (Sweep Cut / Boss / Sweep). Panel: Operation, Chains (Add Chains / Rechain All), Along Chain, Preview. Prompts sld 471 / 469 / 865.

## Ours (OpenCASCADE)
- BRepPrimAPI_MakePrism / MakeRevol per segment, BRepAlgoAPI fuse (occt_solid.cpp sweep_tool; until 2026-12-17 also ShapeUpgrade_UnifySameDomain, see below).
- The command is the Extrude command in a mode (ExtrudeParams.sweep, ExFeat.path; project line XSWEEP). Chaining takes every line / arc while it runs (cam_chain_space).
- The target of a Cut / Boss: the single visible body, else picked (the ray search needs a distance).
- A failed chain check removes only the new chains (as Extrude).

## NOT done
- Spline / NURBS path segments (FUN_1800f9680 / FUN_1800f5180): refused with sld 243.
- Saving the history: SldSweepOpV8 (types 6-8; op +0xd8 SLD_SWEEP_PARAMS_V8 {type, target}, +0xe8 path entity eptrs, +0xf0 count, +0xf4 first entity's i16 +0x18) is read
  only as far as its setters; read / write / size and ps_flow_sheet_v8's face / edge names are not decoded: a swept solid is saved as a brick.
- Mastercam splits a one-segment closed path in two; not needed on OpenCASCADE.
- Qt app only.

## Tests
`tools/tests/sweep_scene.sh` (projects written by sweep_parts.py): closed-form volumes for a straight path, a section half way along, arcs in the Front plane, a
line-arc-line path (section at either end), a torus, a section with a hole, cut and boss (the position checked by a cut), editing, save / reopen, undo / redo, and the three refusals.

## Names and replay (2026-12-17, branch solid-edit)
ps_flow_sheet_v8 0x1800f73a0, per path segment (ps_analyse_sweep_chains 0x1800f6300); names by FUN_1800fa300 after PK_BODY_sweep / _spin:
- the section's edges where the path starts 1 (2 with the piece number for a spline), its face 0x38; per segment and section entity the copy at the segment's end 0xa (NURBS curve 0xb, parametric
  spline 0xc) and the side face 0x25 (0x26, 0x27), ref1 = the entity; the end face 0x36; an edge with no name 0x15 | 0x8000000, refs = its two faces.
- FUN_1800f7210 unites the segments (PK_BODY_unite_bodies, the first with the others); only edges with one face on both sides go away: the side faces of two segments stay apart.
- A closed path of one entity is cut in two at the middle of its range. Measured (TUTORIAL 3, a circle path): 8 x 0xa, 8 x 0x15, 8 x 0x25 stored, no 1: an entity of two segments keeps
  the later one's name.
- Until this date the port joined the segments' faces (ShapeUpgrade_UnifySameDomain): not what Mastercam does, taken out, for new Sweeps too.
Checked on every Sweep of the samples: TUTORIAL 3 (2 solids, 2017 and X9) and WIREFRAME_SWEPT replay to the stored names, all faces on the stored XT's (sld_names_test). WORM GEAR (20 sweep cuts; 2017, 2018, X9): not replayed - the swept
groove has the right place and volume (0.0361 in3), but OpenCASCADE finds no intersection between it and the body's cylinder; not solved, stays refused. PORT 5 AXIS: a spline path.
Seen, not followed up: name_revol writes 7 / 0x35 at the start of a partial turn; FUN_1800fa300 writes 0xa / 0x36 at a segment's end.

## Loft, not replayed
SldLoftOp (types 0x15 - 0x17) is kept as its bytes. ps_loft_chains 0x1800f7a00: with sync points one piece per pair of syncs (FUN_1800f7fe0), with two sections one ruled piece per sync
(FUN_1800f8d70) and united (FUN_1800f7210), with more the pieces' curves combined (PK_BCURVE_combine) and one smooth body through all. The only Loft of the samples (the airfoil of AIRFOIL FLOW,
DRILL TIP CONTROL PROJECTED POINT, Z AXIS LIMITS, DRILL ENTITY POINTS; six ops, the Loft Boss second) has several sections: Parasolid's own smooth surface, which OpenCASCADE does not make the same, and
its stored XT is refused by our reader too (a blend, xt_occt), so nothing could be compared.
