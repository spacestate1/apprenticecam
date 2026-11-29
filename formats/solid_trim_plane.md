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
- The plane choice: Mastercam takes a plane (plane manager / C-plane, "Make associative to plane"); here it is typed. (2026-11-28: the default name "Trim by Plane" is sld 943,
  FUN_18019e100; the validator texts are sld 2065 / 2066, FUN_1802384a0.)
- (2026-11-28) Trim to Surface / Sheet is ported, and the names and the SldTrimOp record are decoded: a trimmed body is saved with its history (section
  "Trim to Surface/Sheet, the SldTrimOp record, names" below). Qt app only.

## Checked against the original resources (2026-11-25: strings + BAML)
- Panel: "Split solid", "Make associative to plane", "Target Bodies" with **Reverse All** (the port's flip, renamed) / Add / Reselect; "Plane" with three buttons: plane by line, by entities, named plane (not ported: the plane is typed). Name 942 "Trim by Plane",
  validators 2065 "Trim by plane requires at least one target body", 2066 "Plane required for trim to plane".

## Trim to Surface/Sheet, the SldTrimOp record, names (decoded 2026-11-28, branch solid-trim-draft2)

Sources: Ghidra `~/mastercam-re/ghidra_sld` (headless, read-only), dumps (gitignored) `decomp/sld_trimdraft/`: `core.c` (sld_trim 0x180110e80,
sld_newTrimToSurfSheet 0x180111a10, SolidTrimWithUI 0x180110970, ps_trim_to_sheet 0x180056780, ps_trim_to_surf 0x180057000, the SldTrimOp vtable functions),
`trimapp.c` (SolidsTrimApp 0x18019e100 .. 0x1801a1600), `valid2.c` (the two managers' validators), `dis.txt` / `dis2.txt` (the app's sld_trim calls, the body
prompt), `mem.txt` (the static P blocks), `vt.txt`; the BAML outline `~/mastercam-re/work/occt/plan/baml/solidstrimtosurfacemanagerview.txt` and its tooltips resx.

### The command (sld_newTrimToSurfSheet; SolidsTrimApp, shared with Trim by Plane)
- `sld_newTrimToSurfSheet`: `sld_solids_ok(1)`, `DAT_1803b9be0 = 2`, the app. The ctor `FUN_18019e100`: P (SLD_TRIM_PARAMS, app+0x228) from the static block
  DAT_1803e92d0 (zero in the image), `P.type = DAT_1803b9be0`; "Split solid" (app+0x2c00) = DAT_1803e92c2 (0); the name sld 943 "Trim by Plane" (type 1) /
  **951 "Trim to surface/sheet"**; the panel title 942 / **936 "Trim to Surface/Sheet"**.
- Start (`FUN_18019edc0`): the bodies (`FUN_1801a0420`: sld_array_pick, prompt **sld 447 "Select body to trim"** - `MOV EDX,0x1bf` at 0x1801a0512 - through
  the Solid Selection dialog 1413 = 0x585), then (surface mode) the surface: `FUN_1801a05d0` -> `select_ent` mask 0x10100 (a surface or a solid), **sld 453
  "Select surface or sheet to trim to"**; cancelled: the command ends. `FUN_1801a0af0`: a non-sheet pick -> P.type 2; a sheet solid -> 3, unless it is one of
  the targets: **sld 899** "The sheet solid trim tool cannot be the same as one of the bodies to be trimmed." (caption 900 "Trim tool").
- Panel events (`FUN_18019f740`): 0x321 remove a body, 0x322 flip one body, 0x323 **Reverse All** (new op: every body's flip; edit: plane - the normal negated,
  surface - P+0x40 toggled), 0x324 reselect bodies, 0x325 **Select Surface/Sheet** (`FUN_18019fe80`: a good pick resets P+0x40 to 0), 0x326 the plane (Trim by
  Plane). Prompt in the panel **sld 937 "Use dialog to modify trim settings."**.
- OK (`FUN_18019e780`, call at 0x18019eafd): `sld_trim(targets, P, orig flips, flips, name, NULL, param_7 = (Split solid != 0), param_8, false)`; **the preview
  (call at 0x18019ecbe) runs only while Split solid is off** (`CMP byte [app+0x2c00],0 / JNZ`). Exit `FUN_18019e5d0`: accepted -> the session keeps P.type,
  the u64 at P+0x40 (flip / parent / associative) and Split solid; OK-New re-posts the command.
- Validators (`FUN_1802361c0`): sld 2001 "Name cannot be blank", **2064 "Trim to surface / sheet requires at least one target body"**; no surface check.

### sld_trim for types 2 / 3 and ps_trim_to_sheet
- Per target body: type 2 the surface entity (P+0x38) as a sheet: `FUN_1800f3150(ent)` (StitchSurfaces + bs_body_heal_and_sew), with P+0x41 set
  `ps_surf_untrimmed_to_ps_sheet` (the parent surface); type 3 the sheet solid's own body. A flipped body toggles P+0x40 (type 1: the normal is negated instead).
- `ps_trim_to_sheet(op, body, sheet, flip = P+0x40, mode, ...)`: `PK_BODY_section_with_sheet_2` with token **0x4718 + flip**; result 0x54f6 = sectioned: no
  piece on the kept side, or (mode != 3) more than one -> **sld 673 "Solid trim operation would destroy solid."** (caption 201); not sectioned -> **sld 674
  "Probable cause: surface does not completely bisect solids"** (caption 552 "Solid trim operation failed") - for a new type-2 op with P+0x41 = 0 instead the
  question **sld 807** "Unable to trim solid to selected surface. Would you like to try trimming to the un-trimmed parent surface?" (yes / no, caption 552; in
  a preview the text 940): Yes sets P+0x41 = 1 and retries with the parent surface. Mode 1 (Split solid): the copy of the body is sectioned with 0x4719 - flip
  and every other-side piece `PK_ENTITY_copy`'d (new solids). Regen (`FUN_180291b80`, vtable slot 25): the surface gone (or not selectable) -> **sld 305
  "Invalid or missing surface"** (caption 201); then `sld_trim(.., op, mode 0, op version)`.
- **Names** (both ps_trim_to_sheet and ps_trim_to_surf, the plane case): every face of the section and every face with neither CNC/mcEntinfoPtr nor
  CNC/mcEptrPtr -> `FUN_180050bb0(face, 0x40, op, 0, 0)`; the section faces' edges lose both attributes (`FUN_180041d20` / `FUN_180041de0` =
  PK_ENTITY_delete_attribs of attdefs DAT_1803daa8c / DAT_1803daa88 = mcEntinfoPtr / mcEptrPtr by h4_attdefs.c's order); every edge without a name
  `0x800003f` (refs = its two faces, `ps_get_edge_faces`); `FUN_18004b900` / `FUN_18004b9b0` (split pieces 0x2d / 0x33). sld_trim: `FUN_18004a4b0`, then
  `FUN_180265420` (n3) and `FUN_1802656b0` (n1); no n2. **Kinds: 0x40 = 64 a trim's face, 0x3f = 63 a trim's edge.** Corpus: ROTARY ADVANCED (2018, both
  copies) sld_32 op 6 n1 = 8 x 0x3f + 1 x 0x40, n3 39; op 7 (the plane on an existing face) n1 0, n3 12.

### SldTrimOp (type 0x1a; ctor FUN_180290ba0, 0x138 bytes)
McSldEntOp (FUN_180274c80; for a trim op 0x90 = 0 and both lists empty - sld_trim never fills them; all 4 corpus ops), then SLD_TRIM_PARAMS raw, 0x48 bytes
(read `FUN_180291860` / write `FUN_1802921e0` / size `FUN_1802913c0`: + 0x48 for file ops version > 0x14 in a 64-bit file; 0x40 / 0x39 older):

| P+ | type | meaning | source |
|---|---|---|---|
| 0x00 | i32 | type 1 plane, 2 surface, 3 sheet solid | sld_trim's switch; the ctor `P.type = DAT_1803b9be0` |
| 0x04 | i32 | the plane's id (Make associative to plane) | FUN_180291680 / FUN_180292190 (FUN_1802663c0 with &+0x132, &+0xf4) |
| 0x08 | 3 x f64 | the plane's point (part units; sld_trim scales by 1/1000 or 1/39.37 for PK) | sld_trim |
| 0x20 | 3 x f64 | its normal - stored negated for a flipped body | sld_trim; corpus `-1 -0 -0` |
| 0x38 | u64 | the surface / sheet solid's DB eptr (0 for a plane) | FUN_180291b80 get_ent_from_eptr(op+0x128); FUN_180292140 sld_get_new_eptr |
| 0x40 | u8 | flip (token 0x4718 + flip) | ps_trim_to_sheet param_4 |
| 0x41 | u8 | Use parent surface | sld_trim (sld 807 Yes), ps_surf_untrimmed_to_ps_sheet |
| 0x42 | u8 | Make associative to plane | FUN_180291680 (op+0x132) |
| 0x43.. | | 0 | 4 / 4 corpus ops |

Proof: `tools/tests/sld_ops_test.sh` with the corpus parts holding the ops: the 4 trim ops (ROTARY ADVANCED x2) re-serialise byte-identical (sld_ops.c
SLD_CLS_TRIM); corpus values: type 1, plane id 55 / 56, assoc 1. Static defaults: the op ctor copies DAT_1803b9be0 (type 1, +0x42 = 1); the app's session
DAT_1803e92d0 is zero.

### Port (2026-11-28)
- Command: ribbon Solids > Trim to Surface/Sheet (FT sld_newTrimToSurfSheet) and the script step `trimsurf` (core_ui cui_fillet.c, FL_TRIM with fl_sub 2 / 3):
  the bodies (prompt 447), End Selection, the surface (453; a click on a surface, or a sheet body of this session; script `flset:surf=ENT` / `sheet=BODY`),
  the panel (Name, Split solid, Use trimmed / parent surface, Target Bodies with Reverse All / Add / Reselect, Surface/Sheet with its Select button, preview
  with the Split rule), OK / OK-New / Cancel, edit, undo; the sessions as decoded; validator 2064; 807 / 673 / 674 / 305 / 899.
- Kernel `ocs_trim_sheet` (occt_solid.cpp): the tool face (an untrimmed NURBS from the surface's net, `mcsc_open_surf`; a trimmed surface's base with Use
  parent surface) splits the body (`BRepAlgoAPI_Splitter`); a piece is on the front side when its outward normal at a tool face is against the tool's normal
  (the plane case settled 0x4718 = the normal side); front kept, back with flip; Split solid: the other pieces as new bodies. Names `name_td` mode 0 (0x40 /
  0x3f / 0x2d / 0x33, n3) through the splitter's history. Trim by Plane (`ocs_trim_plane`) now names its result the same way (BRepAlgoAPI_Common + the
  UnifySameDomain history).
- Save: Trim by Plane and Trim to Surface are written as SldTrimOp with their names (cui_sldsave.c; the surface's eptr resolved by mcam_saveops.c) - **no
  longer a brick**. The other side of a Split solid is a new solid whose history is NOT DECODED: saved as a brick (SldBodyOp), as before.
- Tests: solid scenes td_trim_plane_save (plane z = 3: 35000, saved with 0x3f x 4 + 0x40, n3 5; reopened with its two rows), td_trim_surf (a Draft surface
  at y = 20 moved to z -5: 20000 kept, Reverse All 30000, undo / redo, saved and reopened), td_trim_surf_split (20000 + 30000, the project and the part
  reopened), td_trim_surf_nobisect (a surface across part of the block: 807 No -> nothing, Yes -> 674).

### NOT DECODED / not ported (questions in formats/TODO.md "Day run 2026-11-28: Solids")
- The sheet a Mastercam surface becomes (FUN_1800f3150 -> StitchSurfaces / ps_surf_to_ps_sheet): which side is its front (ours: the NURBS's du x dv; the
  surface's normal flag is not looked at); kinds other than NURBS (refused, NOT PORTED); "Use trimmed surface" on a trimmed surface (refused: the true trim
  curves are needed, as decision N9-28).
- Trim to a sheet solid: sheet bodies cannot be made in this program yet, and the tool solid's eptr is not written (the save refuses with the reason).
- The other side of a Split solid: its solid's history (PK_ENTITY_copy pieces) - written as a brick.
- The plane pickers (plane by line / by entities / named plane) and Make associative to plane (CreateNamedPlane): the plane stays typed, +0x42 / +0x04 0.
- The order of the names inside a kind group (Parasolid's), as for every op.
