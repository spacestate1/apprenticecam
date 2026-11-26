# Solids > Create > Rectangular / Circular Pattern (2026-11-25) - port status

Sources: formats/occt_3d_plan.md S16 (the panels' BAML: rect = Name, "Solid body boss" / "Solid body cut", Target, Selection, Results, Direction 1 / 2 (Instances, Distance, Angle, Reverse, Both, "Relative to direction 1"); circ = Instances, Center point,
Full circle / Arc, Angle, "Limit to total sweep angle", Reverse; sld 2002-2005, 2051-2055; `sld_pattern`, `PK_FACE_instance_tools`, SldPatternOp). The first port was rebuilt from the panel; the instance transforms were decompiled afterwards (below).

## Port
- Commands (ribbon Solids > Create > Rectangular / Circular Pattern, FTs sld_pattern_rect / sld_pattern_circ; the Solids menu) on the Boolean's pick code (core_ui cui_fillet.c, FL_PATR 8 / FL_PATC 9): pick the target body, then the source body(s), End Selection;
  the panel: Name, Type "Solid body boss" / "Solid body cut"; rect: Instances / Distance / Angle (degrees from +X, in XY) for Direction 1 and 2; circ: Instances, Center X / Y (the axis is +Z), Angle (the step) or Full circle.
- Every instance is a moved copy of the source bodies (the instance counts include the one at the source's own place); all copies are united to / cut from the target in one Boolean (`ocs_moved` + `ocs_boolean`); the sources become hidden tool bodies.
  A result that would be disjoint or destroy the target: "Failure generating boolean operation." (the Boolean's own messages are not shown). Limit 512 copies.
- The feature: FilFeat.pat[8] (project lines CHAMFER 8 / 9 ... + XPAT). Tests: tools/tests/pattern_scene.sh (closed forms 46000 / 54000 / 42000 / 46000 / 48000, refusals, undo / redo).

## Settled 2026-11-25 (the instance transforms: FUN_1800e4400 rect, FUN_1800e3fa0 circ)
- rect: n1 x n2 instances (i, j); direction k = (distance k, 0) rotated by angle k in the construction plane (angle 2 + angle 1 with "Relative to direction 1"); mode 1 reverses a direction, mode 2 (Both) repeats it negated; (0, 0) is skipped when params[0] == 1.
- circ: step = 360 / n (full circle), else the angle, or angle / (n - 1) with "Limit to total sweep angle" (n >= 2); Reverse negates; instance 0 (angle 0) skipped when params[0] == 1.
- Ported: all of the above for the body boss / cut case (the instance at the source's own place included, as params[0] != 1); the panel's checkboxes (FilFeat.pat[6] bits). Closed forms in pattern_scene.sh.

## NOT done
- Feature (face) patterns (PK_FACE_instance_tools; which params[0] value is which is read only as "== 1 skips the original"), Manual Pattern, Results / instance suppression, patterns in a construction plane other than Top, the initial values, names and validator texts.
- SldPatternOp (FUN_180283970, params at +0x100) is not ported: the target is saved as a brick. Qt app only.

## Checked against the original resources (2026-11-25: strings + BAML)
- Names 878 "Rectangular Pattern" / 877 "Circular Pattern" (876 Manual); prompts 879 "Select the target body for the pattern operation.", 880 "Picking tool bodies to pattern...", 881 "Use dialog to modify the pattern settings."; validators 2002-2005 (rectangular:
  target body, result, instances at least 1, distance at least 0) and 2051 / 2053 (circular: a solid feature, instances greater than 0). Circular panel: Full circle / Arc, Angle, "Limit to total sweep angle", "Reverse direction", a Results list.
- The original selects "one or more solid **operations** or tool bodies" (sld 883) and refuses tool body operations (882): the port patterns bodies only.
