# Solids > Modify > Trim by Plane (2026-11-25) - port status

Sources: decomp (local) sld_newTrimByPlane 0x180111950 -> sld_trim 0x180110e80 -> ps_trim_to_sheet 0x180056780; formats/occt_3d_plan.md S15 (the panel's BAML: Name, "Split solid", "Make associative to plane", Target Bodies, Plane; sld 2064-2066).
Rule 1; ASSUMED / NOT DECODED marked. This is a first port of the geometry and command, not a full decode.

## What the decompile shows
- sld_trim: the plane = SLD_TRIM_PARAMS (+0x10 / +0x18 a point, +0x20 .. +0x30 the normal), scaled to metres; `PK_PLANE_create` -> a sheet; per target body `ps_trim_to_sheet(op id, body, sheet, split flag (+0x40), ...)` (PK_BODY_section_with_sheet_2),
  the usual name lists (FUN_18004a4b0, FUN_180265420 / FUN_1802656b0) and a `SldTrimOp` (FUN_180290ba0; type 26) that stores the params (+0x100 ..). One op per target body.

## Port
- Command (ribbon Solids > Modify > Trim by Plane, FT sld_newTrimByPlane; the Solids menu): on the fillet's pick / panel / preview code (core_ui cui_fillet.c, FL_TRIM = 6): pick whole bodies (toggle), End Selection, the panel: Name, "Split solid", "Keep the
  other side", the plane as a typed **origin and normal** (default origin 0, normal +Z), OK / OK-New / Cancel, preview, edit, undo; one feature per body (FilFeat.pl; project lines CHAMFER 6 ... + XPLANE).
- Kernel `ocs_trim_plane` (occt_solid.cpp): the body's common with a large box on the kept side; Split solid adds the other side as a second body. A plane that leaves nothing: "Failure generating boolean operation." (sld 559, ours).
- Tests: tools/tests/trim_scene.sh (closed-form volumes 40000 / 10000 / split / 25000 / 20000, refusals, undo / redo).

## Settled 2026-11-25 (decompile + the real kernel)
- Trim by Plane is sld_trim's type 1: PK_PLANE_create(point, normal) then `ps_trim_to_surf` -> `PK_BODY_section_with_surf` with token **0x4718** (the Split's second piece: 0x4719 on a copy); a per-target flag negates the normal first. On the real kernel 0x4718 keeps
  the **normal side**, 0x4719 the other (tools/tests/ps_oracle_solid.sh). The port's kept side and Split are right.

## ASSUMED / NOT done
- The plane choice: Mastercam takes a plane (plane manager / C-plane, "Make associative to plane"); here it is typed. The default name "Trim by Plane" and the validator texts are ours.
- Trim to Surface / Sheet is not ported. The face / edge names and the SldTrimOp record are NOT DECODED: a trimmed body is saved as a brick. Qt app only.

## Checked against the original resources (2026-11-25: strings + BAML)
- Panel: "Split solid", "Make associative to plane", "Target Bodies" with **Reverse All** (the port's flip, renamed) / Add / Reselect; "Plane" with three buttons: plane by line, by entities, named plane (not ported: the plane is typed). Name 942 "Trim by Plane",
  validators 2065 "Trim by plane requires at least one target body", 2066 "Plane required for trim to plane".
