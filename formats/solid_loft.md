# Solids > Loft (2026-11-26) - port status

Sources: decomp (local, decomp/solidloft/) sld_newLoft 0x18010c330, sld_loft 0x18010b560, ps_analyse_loft_chains 0x1800f6180, ps_loft_chains 0x1800f7a00, FUN_1800f7fe0 (the section
curves), FUN_1800f8d70 / FUN_1800f9470 (surface and caps), FUN_1800f7190 (duplicates); mcgeomsld.ui.dll solidsloftmanagerview.baml, mcgeomsldres strings. Not run against Mastercam or Parasolid.

## Decoded and ported
- Checks, in order: planar chains (sld 657), closed (645), at least two (646 warning), the same sync count (647), no chain twice (252: equal entity lists). Failure: sld 219.
- One body from all chains, in list order. Types Create / Cut / Boss (op types 23 / 21 / 22); SLD_LOFT_PARAMS +0 type, +8 target, +0x10 "Create as ruled".
- Each chain's curves become B-curves (PK_CURVE_make_bcurve) combined to one per sync segment (PK_BCURVE_combine), matched (PK_BCURVE_make_matched); two chains: one surface per
  segment; more: one surface through all; ruled: the pairs one by one, united; planar caps on the first and last chain. The chain's start point and direction are used as picked.
- Panel: Operation (no single-operation box) with Create as ruled, Chains (Add / Rechain all, context Remove), Preview. Prompts sld 472 / 866; validator 2050.

## Ours (OpenCASCADE)
- GeomConvert_CompCurveToBSplineCurve per chain (parameter range 0..1), BRepOffsetAPI_ThruSections with CheckCompatibility off, so the start points are not re-matched
  (occt_solid.cpp loft_tool). The smooth surface through three or more sections is OpenCASCADE's parametrisation: it will differ from Mastercam's between the sections.
- Volumes of bodies with B-spline faces use VolumePropertiesGK (the default quadrature was 12% low on a ruled square frustum).
- The initial "Create as ruled" value (off) and the single visible body as the starting target.

## NOT done
- Sync points (sld 647 never occurs here: each chain is one segment). Moving a chain's start point from the panel. Face chains.
- Saving the history (SldLoftOp, FUN_180282db0): a lofted solid is saved as a brick. Qt app only.

## Tests
`tools/tests/loft_scene.sh`: closed-form volumes (square frustum, cones, Front plane, cut, boss), the three refusals, save / reopen, editing "ruled".
