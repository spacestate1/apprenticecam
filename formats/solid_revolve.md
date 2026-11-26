# Solids > Revolve (2026-11-25) - port status

Sources: decomp (local) sld_revolve 0x1800e8fc0 / sld_new_revolve 0x1800e8ec0 / SolidRevolveWithUI 0x1800e8aa0 / ps_swing_sheet 0x1800549d0 (-> FUN_180039730), formats/occt_3d_plan.md S7 (the panel's BAML, the strings, the spin).
Rule 1; ASSUMED / NOT DECODED marked.

## Decoded and ported
- `sld_revolve` is `sld_extrude`'s twin: chains -> sheets (`ps_sort_chains_for_sheets`, `ps_chains_to_sheet_bodies`), **`ps_swing_sheet(op id, sheet, axis point, axis vector, start, end, ...)`** instead of the sweep, then Create
  (`sld_solid_from_tag`) or Boss / Cut (`ps_boolean_union` / `ps_boolean_cut`) with the same name pipeline (`FUN_1800c6580`, `FUN_18004a8f0`, `FUN_18004a4b0`, lists n3 / n2 / n1) and a `SldRevolveOp` (FUN_1802881d0, 0x130 bytes).
  Messages: sld 682 "Chains must be closed to revolve into a solid body." (open chains / thin wall: thin revolve is NOT ported), sld 310 "Invalid swing angle." (end - start ~ 0), sld 311 "Invalid swing axis."
- The command is the Extrude command in a mode (`ex_p.rev`, core_ui cui_extrude.c `ex_start_revolve`; FT `sld_newRevolve`, ribbon Solids > Create > Revolve, the Solids menu "Revolve..."): the chaining, Operation (Create / Cut / Boss, target), Chains,
  Preview and the OK / Apply / Cancel buttons are the Extrude panel's; the panel shows **Axis of Rotation** (text + Select Axis: a line entity, or two points; ours - the original also takes edges, faces, arcs, splines) and **Angle**
  (Start / End, -360 .. 360 as sld 2000) instead of Distance / Trim / Draft / Thin Wall / Plane Orientation (sld 2057 / 2060 / 2000 validator texts). Title "Solid Revolve" (sld 853). Apply restarts the Revolve command.
- Kernel (`group_tool`, occt_solid.cpp, OcsParams.rev / rax / ra0 / ra1): `BRepPrimAPI_MakeRevol(profile face, axis, angle)` (a full turn: the two-argument form), a negative sweep turns the other way, the start angle rotates the result about the axis
  (FUN_180039730: PK_BODY_spin, then PK_TRANSF_create_rotation by the start angle); Cut / Boss through the Extrude's `named_boolean`. Closed forms in tools/tests/revolve_scene.sh: a 20 x 10 rectangle about the line through its edge = 6283.185,
  90 degrees = 1570.796, 45 .. 135 = 1570.796, -90 = 1570.796, the Cut of a 100 x 50 x 10 block = 48429.204, the Boss = 54712.389.
- The feature: `ExFeat.p.rev` (+ `rax`, `ra0`, `ra1`), the project line `XREV ax0..az1 a0 a1` after its EXTRUDE line; the manager row "Revolve" / "Revolve Cut" / "Revolve Boss" (sld 712 / 713; the Create name is ours), op type 5 / 3 / 4.

## Settled 2026-11-25
- FUN_180039730: sweep = end - start (start - end with the reverse flag, SLD_REVOLVE_PARAMS +0x30), brought into -(2 pi + tol) .. 2 pi + tol by whole turns (so 450 degrees = 90, -90 stays -90: the other way); the start angle rotates the result (sign flipped by
  the flag). The first port treated any sweep >= 360 as a full turn: fixed. PK_BODY_spin's positive angle is the right hand rule about the axis vector (tools/tests/ps_oracle_solid.sh), as OCCT's.

## NOT done
- The panel's initial angles (ASSUMED 0 / 360), the axis picks other than a line / two points, the arrows / preview drag, thin-wall revolve (`ps_swing_wire`, `ps_chains_to_wire_bodies`), the "Create a single operation" variants beyond Extrude's.
- **Saving**: the SldRevolveOp (FUN_1802881d0, params FUN_180289450, SLD_REVOLVE_PARAMS: +8 target solid, +0x10 / +0x18 axis, +0x20 / +0x28 angles, +0x30 thin ...) and `ps_swing_sheet`'s record kinds are not decoded: a revolved solid is saved as a brick
  (the message says so). The command is in the Qt app (there is no other front end in the tree now).

## Checked against the decompile and resources (2026-11-25)
- The axis from a line: FUN_180111cb0(line, pick parameter) - **from the end nearest the pick** (parameter >= 0.5: from the second end) towards the other. Ported (it decides which way a partial sweep turns). The Chains expander's button in this panel is **Reverse Axis** (ported).
- Strings 707-713 / 846 / 853 / 917 / 2000 / 2057 / 2060 / 310 / 311 / 682 match the port's.
