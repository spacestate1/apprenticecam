# Solids > Revolve (2026-11-25) - port status

Sources: decomp (local) sld_revolve 0x1800e8fc0 / sld_new_revolve 0x1800e8ec0 / SolidRevolveWithUI 0x1800e8aa0 / ps_swing_sheet 0x1800549d0 (-> FUN_180039730), formats/occt_3d_plan.md S7 (the panel's BAML, the strings, the spin).
Rule 1; ASSUMED / NOT DECODED marked.

## Decoded and ported
- `sld_revolve` is `sld_extrude`'s twin: chains -> sheets (`ps_sort_chains_for_sheets`, `ps_chains_to_sheet_bodies`), **`ps_swing_sheet(op id, sheet, axis point, axis vector, start, end, ...)`** instead of the sweep, then Create
  (`sld_solid_from_tag`) or Boss / Cut (`ps_boolean_union` / `ps_boolean_cut`) with the same name pipeline (`FUN_1800c6580`, `FUN_18004a8f0`, `FUN_18004a4b0`, lists n3 / n2 / n1) and a `SldRevolveOp` (FUN_1802881d0, 0x130 bytes).
  Messages: sld 682 "Chains must be closed to revolve into a solid body." (open chains / thin wall: thin revolve is NOT ported), sld 310 "Invalid swing angle." (end - start ~ 0), sld 311 "Invalid swing axis."
- The command is the Extrude command in a mode (`ex_p.rev`, core_ui cui_extrude.c `ex_start_revolve`; FT `sld_newRevolve`, ribbon Solids > Create > Revolve, the Solids menu "Revolve..."): the chaining, Operation (Create / Cut / Boss, target), Chains,
  Preview and the OK / Apply / Cancel buttons are the Extrude panel's; the panel shows **Axis of Rotation** (text + Select Axis: a line entity only - decoded 2026-11-30, "Axis, Reverse Axis, flags"; the two-point mode was removed, SPE-8) and **Angle**
  (Start / End, -360 .. 360 as sld 2000) instead of Distance / Trim / Draft / Thin Wall / Plane Orientation (sld 2057 / 2060 / 2000 validator texts). Title "Solid Revolve" (sld 853). Apply restarts the Revolve command.
- Kernel (`group_tool`, occt_solid.cpp, OcsParams.rev / rax / ra0 / ra1): `BRepPrimAPI_MakeRevol(profile face, axis, angle)` (a full turn: the two-argument form), a negative sweep turns the other way, the start angle rotates the result about the axis
  (FUN_180039730: PK_BODY_spin, then PK_TRANSF_create_rotation by the start angle); Cut / Boss through the Extrude's `named_boolean`. Closed forms in tools/tests/revolve_scene.sh: a 20 x 10 rectangle about the line through its edge = 6283.185,
  90 degrees = 1570.796, 45 .. 135 = 1570.796, -90 = 1570.796, the Cut of a 100 x 50 x 10 block = 48429.204, the Boss = 54712.389.
- The feature: `ExFeat.p.rev` (+ `rax`, `ra0`, `ra1`), the project line `XREV ax0..az1 a0 a1` after its EXTRUDE line; the manager row "Revolve" / "Revolve Cut" / "Revolve Boss" (sld 712 / 713; the Create name is ours), op type 5 / 3 / 4.

## Settled 2026-11-25
- FUN_180039730: sweep = end - start (start - end with the reverse flag, SLD_REVOLVE_PARAMS +0x30), brought into -(2 pi + tol) .. 2 pi + tol by whole turns (so 450 degrees = 90, -90 stays -90: the other way); the start angle rotates the result (sign flipped by
  the flag). The first port treated any sweep >= 360 as a full turn: fixed. PK_BODY_spin's positive angle is the right hand rule about the axis vector (tools/tests/ps_oracle_solid.sh), as OCCT's.

## NOT done
- The panel's initial angles (0 / 360 decoded 2026-11-30, "Axis, Reverse Axis, flags"; their session carry-over not ported), the arrows / preview drag, thin-wall revolve (`ps_swing_wire`, `ps_chains_to_wire_bodies`), the "Create a single operation" variants beyond Extrude's. (Axis picks other than a line: Mastercam 2017 has none, below.)
- **Saving** (done 2026-11-30, SPE-6: formats/solid_history.md 10.9 - an axis picked as a line is saved with the history; since SPE-5 also after
  Reverse Axis; the two-point axis mode removed by SPE-8). Before: the SldRevolveOp (FUN_1802881d0, params FUN_180289450, SLD_REVOLVE_PARAMS: +8 target solid, +0x10 / +0x18 axis, +0x20 / +0x28 angles, +0x30 thin ...) and `ps_swing_sheet`'s record kinds are not decoded: a revolved solid is saved as a brick
  (the message says so). The command is in the Qt app (there is no other front end in the tree now).

## Axis, Reverse Axis, flags (SPE-5, 2026-11-30; branch sld-rev-axis)
Sources: the C++/CLI bridge `mcgeomsld.interop.dll` decompiled with ilspycmd 9.1 (scratch <scratch>,
`MCGeomSld.Interop/SolidsRevolveManagerViewModel.cs`: every WPF property / command -> a vtable offset of the native model), mcgeomsld.dll in
Ghidra (~/mastercam-re/ghidra_sld, read-only; VtableDump / DumpDecomp / DisasmAt / MemDump / RefsTo / FindImm; the decompiles are in
decomp/revolve/: `vt.txt`, `app.c` (SolidsRevolveApp slots), `app2.c` / `app3.c` (handlers, dialog Get / SetParams), `init.s`, `defp.txt`, `refs.txt`, `SolidsRevolveManagerViewModel.cs`).

Classes: `SolidsRevolveApp` (vtables 0x1802e6d98 / 0x1802e6de8; ctor FUN_18014e490, P = SLD_REVOLVE_PARAMS at app+0x230), `SolidsRevolveManagerDialog`
(vtable 0x1802e20e8, at app+0x2cb8, model at dialog+0x1698), `SolidsRevolveManager` (the model, vtable 0x1802e19f0). Slot 4 FUN_18014ecf0 is the panel
loop (FUN_18014fc40), slot 6 FUN_180150280 = panel -> P (GetParams FUN_1801388b0), slot 7 FUN_180151f90 = P -> panel (SetParams FUN_1801394c0).
The view model's commands call model slots that post `PostMessageA(0, 0x8028, code, 0)` (FUN_1801364e0); get_event returns them as event 0x200
with the code at MCEvent +0x158, dispatched by FUN_180150ed0 (code - 0x2c1).

| P+ | type | meaning | panel / code |
|---|---|---|---|
| 0x00 | int | operation type 0 Create / 1 Cut / 2 Boss | model get 0x58 / set 0x60 (WPF OperationType +88 / +96) |
| 0x08 | DB_LIST_ENT* | target body | model 0x68 (ps_get_eptr of its tag) |
| 0x10 | DB_LIST_ENT* | the axis **line** | dialog +0x16c0 (not a model field: the text "AxisField" shows its name) |
| 0x18 | double | the pick parameter on it (FUN_180111cb0: >= 0.5 the axis runs from the line's second end) | dialog +0x16c8 |
| 0x20 / 0x28 | double | start / end angle, radians (panel degrees x 0.01745329251994329) | model 200 / 0xd8 (StartAngle / EndAngle) |
| 0x30 | byte | reverse: FUN_180039730 sweeps start - end and rotates by -start | **no panel field**: written by no app code (below) |
| 0x38 | byte | Thin Wall (!= 0: sld_revolve takes the wire path, ps_swing_wire) | model 0xe8 / 0xf0 (ThinWall) |
| 0x3c | int | thin wall direction (0 / 1 / 2 as the Extrude's) | model 0x118 / 0x120 (ThinWallDirection) |
| 0x40 / 0x48 | double | Direction 1 / Direction 2 thickness | model 0xf8 / 0x108 (ThinWallInwardDistance / OutwardDistance) |
| 0x50 | byte (+ padding) | default of the per-chain flag FUN_18014f5e0 uses for the arrows; the low byte cleared when saved (FUN_18014ea80) | - |

- **Select Axis** (SelectAxisCommand -> model +496 = slot 62 FUN_180136440 -> code 0x324 -> FUN_180151660; the same at the start when P+0x10 is 0:
  FUN_180151ce0 -> FUN_180150490): `get_event(sld 456 "Select line to be used as axis of rotation", ev, 2, 2, 1, &got)` - entity picks of type mask 2
  = **lines only**; the event's eptr (MCEvent +0x20) -> +0x10 and its pick parameter (+0x10, formats/plane_selection.md: t_on_line, unclamped) -> +0x18
  (FUN_1801392f0). sld 917 "Select axis of rotation (edge, face, line, arc, or spline)" is loaded by no instruction of mcgeomsld (FindImm 0x395: none).
  So a Mastercam 2017 revolve axis is always a line; there is no two-point axis (the port's former two-point mode was removed, SPE-8).
- **Reverse Axis** (ReverseAxisCommand -> +472 = slot 59 FUN_180136420 -> code 0x322 -> FUN_180151030): when the axis line is set (and its eptr byte
  +0x18 is 0), `+0x18 = (+0x18 <= 0.5) ? 1.0 : 0.0` and the arrow is redrawn - the line stays, the parameter moves to the other side of 0.5, so
  FUN_180111cb0 starts the axis at the other end. It is **not** a flag. (A parameter of exactly 0.5 becomes 1.0: still the second end - the axis
  does not turn; as decoded.)
- **+0x30**: references to its session copy DAT_1803e8f90 (RefsTo): the static initialiser FUN_1800036f0 (copies the image 0x1803b96b0.. to
  DAT_1803e8f60..0x1803e8fb7), the ctor FUN_18014e490 (session -> P) and FUN_18014ea80 (P -> session after OK). No handler writes app+0x260. The
  byte reaches the kernel only from a caller's SLD_REVOLVE_PARAMS (the C-Hook exports `sld_new_revolve` / `sld_revolve_from_chain`). Corpus: 0 in
  185 / 185 ops.
- **Defaults** (MemDump 0x1803b96b0, 0x58 bytes): all 0 except +0x28 = 2 pi (end angle 360) and +0x40 / +0x48 = 0.1 / 0.1; the ctor then calls
  RegisterVariable(&DAT_1803e8fa0 / fa8, 1.0, 0.1) (metric 1.0 / inch 0.1) and clears the axis (DAT_1803e8f70 / f78). The angles of the last OK
  carry to the next Revolve (FUN_18014ea80) - NOT PORTED (every Revolve starts at 0 / 360 here).
- Kernel with the flag (FUN_180039730, ~/mastercam-re/work/occt/plan/sld_help.c): `param_8` = +0x30: sweep = start - end (else end - start), the
  start rotation's angle has its sign bit flipped (`uVar21 ^ 0x80000000` before PK_TRANSF_create_rotation) - the same PK calls as with -start /
  -end.

Ported:
- Reverse Axis on a line axis = FUN_180151030 (cui_extrude.c ex_reverse_axis); Select Axis's prompt sld 456.
- Revolve edits of part solids (cui_pedit.c pe_rv_patch): a new axis line or Reverse Axis writes +0x10 (the line's eptr) / +0x18, then the
  replay / save of solid_history.md 10.7. Refused: a line made after the part was opened (ours: no eptr before save).
- Revolves made here: after Reverse Axis the op is saved with the history (+0x18 = 1.0 / 0.0); +0x30 / +0x38 / +0x3c 0, +0x40 / +0x48 0.1.
- Replay (sld_names.cpp replay_revolve): +0x30 != 0 -> the angles negated (exact, above); +0x38 != 0 (thin wall) refused - ps_swing_wire's replay
  and names are NOT PORTED; +0x3c only matters with +0x38 and the other bytes of +0x30..+0x3f are padding (no code reads them).
NOT DECODED / NOT PORTED: thin-wall revolve (ps_swing_wire, its names); the session carry-over of the angles; the pick parameter as Mastercam
computes it (t_on_line of the cursor, unclamped - ours: the pick point's projection, clamped to 0 .. 1); the axis line projected to the active
plane when it is one of the chain's entities (FUN_180111cb0 -> FUN_18000d480 / FUN_18000b300) - not ported.
SPE-8 (user, 2026-11-30): the two-point axis mode is removed (core cui_extrude.c ex_click / ex_reverse_axis / ex_rev_axis_ok, the test
commands, cui_snap.c); a project with an older two-point revolve still regenerates but saves as a brick. Thin-wall thicknesses written 0.1 / 0.1
in both units, from the stored data (185 / 185 ops, the 5 metric parts included). Not ported: the axis selection right after the chaining when no
axis is held (FUN_180151ce0 -> FUN_180150490).

## Checked against the decompile and resources (2026-11-25)
- The axis from a line: FUN_180111cb0(line, pick parameter) - **from the end nearest the pick** (parameter >= 0.5: from the second end) towards the other. Ported (it decides which way a partial sweep turns). The Chains expander's button in this panel is **Reverse Axis** (ported).
- Strings 707-713 / 846 / 853 / 917 / 2000 / 2057 / 2060 / 310 / 311 / 682 match the port's.
