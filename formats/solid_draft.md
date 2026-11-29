# Solids > Modify > Draft Faces (2026-11-25) - port status

Sources: decomp (local) sld_newDraftFace_0 -> sld_draftface 0x180113b60 -> ps_draft_faces 0x180042260; formats/occt_3d_plan.md S14 (the panel's BAML: Name, Propagate, Faces to Draft, Reference Face, Angle; sld 2006-2013). Rule 1; ASSUMED / NOT DECODED marked.
A first port of the geometry and command, not a full decode.

## What the decompile shows
- ps_draft_faces(op, n, faces, references, direction, angle (radians), flag): angle 0 does nothing; the direction is normalised, a **negative angle negates it** (and the angle becomes |angle|); then
  `PK_FACE_install_surfs_isocline(n, faces, refs, direction, angle, tol, 1)` - the faces are replaced by surfaces at the angle through their isocline with the reference; faces made get name kind 0x41 / 0x42, edges 0x1b; SldDraftFaceOp.

## Port
- Command (ribbon Solids > Modify > Draft Faces, FT sld_newDraftFace_0; the Solids menu): on the fillet's pick / panel code (core_ui cui_fillet.c, FL_DRAFT = 7): pick faces of one body - **the first is the reference face**, the rest the faces to draft; the panel:
  Name, Angle (degrees, -90..90, not 0), preview, edit, undo. FilFeat.frec[0] = the reference, radius = the angle (project lines CHAMFER 7 ...).
- Kernel `ocs_draft`: BRepOffsetAPI_DraftAngle with the neutral plane = the reference face's plane (planar only) and the direction into the body. A failure: sld 555 "Failure drafting faces."
- Tests: tools/tests/draft_scene.sh (closed forms on a 100 x 50 x 10 block: four sides 5 deg = 51322.536, -5 deg = 48697.876, one side 10 deg from the top = 50440.82; only a reference refused; undo / redo).

## Settled 2026-11-25 (decompile + the real kernel)
- sld_draftface, type 0 (Faces): direction = the **reference face's outward normal** (FUN_1801137c0: the plane's normal, negated when the face is reversed), negated by the params' +0x71 flag; the reference plane is made with PK_PLANE_create (FUN_180113960) and
  passed as the reference surface of every face; angle = degrees at params +8 -> radians, a negative one negates the direction; +0x70 = propagate along tangencies.
- The sign (tools/tests/ps_oracle_solid.sh, PK_FACE_install_surfs_isocline on a block): **a positive angle widens the part going away from the reference face**. The first port had it backwards (it removed material); fixed.

## ASSUMED / NOT done
- The reference by pick order (Mastercam has its own Reference Face selector), Propagate along tangencies, the reverse flag (+0x71: use a negative angle), non-planar references, Draft Plane / Edge / Extrude (types 1 / 2 / 3: Extrude takes the direction from the extrude op),
  the default name and initial angle (5), the validator texts.
- (2026-11-28) The names and SldDraftFaceOp are decoded and written; Draft Plane / Edge / Extrude are ported (section below). Qt app only.

## Checked against the original resources (2026-11-25: mcgeomsldres.dll strings and the BAML of mcgeomsld.ui.dll, extracted locally from the install image)
- Panel (solidsdrafttofacemanagerview.baml): Operation "Propagate along tangencies"; "Faces to Draft" with Reverse / Add / Reselect all; **"Reference Face" with its own Select button**; "Angle" (EvaluatorBox); Preview.
  The port now has these (Reference Face selector, Reverse = the angle negated, Propagate over tangent faces).
- Strings: op name 945 "Draft to Face" (946 Plane, 947 Edge, 948 Extrude), title 901 "Draft", prompts 445 "Select faces to draft", 436 "Select planar face specifying draft plane", 920 "Use dialog to modify draft settings", validators 2006 "Draft faces requires at least one
  face to draft", 2007 "Reference face required for draft faces", 2008 "Draft angle must be between 0 and 90 degrees" (so the angle is positive; Reverse flips it), 303 "Draft input edge(s)/face(s) not found.".
- (2026-11-28) The initial angle 5.0 is the session's RegisterVariable(5.0, 5.0) and Propagate starts off (DAT_1803e96f0 is zero); a reference face must be planar
  (FUN_1801137c0: sld 592 otherwise).

## Draft to Plane / Edge / Extrude, the SldDraftFaceOp record, names (decoded 2026-11-28, branch solid-trim-draft2)

Sources: Ghidra `~/mastercam-re/ghidra_sld` (headless, read-only), dumps (gitignored) `decomp/sld_trimdraft/`: `core.c` (sld_draftface 0x180113b60,
sld_newDraftFace 0x1801147e0, FUN_1801137c0 / FUN_180113960, ps_draft_faces 0x180042260, ps_draft_extrude_faces 0x180041f20, the SldDraftFaceOp vtable
functions), `draftapp.c` (SolidsDraftApp 0x1801c8d80 .. 0x1801cc200), `valid.c` (the managers' validators), `misc.c` (FUN_180112f10, FUN_1802663c0),
`extr.c` (FUN_18027b1a0 / FUN_18027b1f0), `mem.txt` (DAT_1803b9b60, DAT_1803e96f0); the BAML outlines `solidsdrafttoplane/edge/extrudemanagerview.txt`
(`~/mastercam-re/work/occt/plan/baml/`) and the tooltips resx.

### The command (sld_newDraftFace(mode) 0x1801147e0; one app SolidsDraftApp for the four modes)
- `DAT_1803b9b60 = param_1` (0 Face, 1 Plane, 2 Edge, 3 Extrude; FT sld_newDraftFace_0 .. _3), the ctor `FUN_1801c8d80`: P (SLD_DRAFTFACE_PARAMS) = the
  session block DAT_1803e96f0 (zero in the image) with `RegisterVariable(&DAT_1803e96f8, 5.0, 5.0)` - **the angle starts at 5.0 (metric and inch)**,
  Propagate / Reverse / associative 0 - and the type; the name **sld 945 .. 948** ("Draft to Face / Plane / Edge / Extrude"); the panel title 719 / 946 / 947 /
  948; the prompt in the panel sld 920. Exit `FUN_1801c9270` (accepted): the session keeps the angle, the direction (+0x10), the x axis (+0x58) and the
  flags +0x70.. ; the plane's origin / normal zeroed.
- Picks (`FUN_1801cb6d0`): Face / Plane / Extrude - faces (**sld 445** "Select faces to draft"; Face and Extrude: of one body); Face then its reference face
  (sld_select_ref_face, 436). **Edge**: a face (`sld_pick_one_ent(4)`, 445), then its edge on the same body (`FUN_1800c2af0(body, 2)`, **sld 434** "Select
  reference edges for highlighted face"), in turn (list A face i pairs with list B edge i); an edge pick cancelled aborts; at the end the direction
  (`FUN_1801cbba0`, **sld 435** "Select edge or face to specify draft direction"): a planar face -> its oriented normal (`FUN_1801c9e40`: PK_PLANE_ask,
  negated when the face is reversed), a line edge -> PK_LINE_ask's axis (negated against the edge's sense), anything else beeps.
- Plane (`FUN_1801cb330`, button 0x327): `get_plane_info` -> P.type 1, +0x28 origin, **+0x40 normal and +0x10 = the same normal**, +0x58 x axis; the plane id
  for a named plane (event 0x6d). The new op is not previewed / applied before a plane is picked. Make associative to plane (+0x72): `CreateNamedPlane`
  (name sld 901) on OK (`FUN_1801c9430`).
- **Reverse** (0x322, `FUN_1801cb260`): +0x71 toggled; type 2 also negates +0x10, type 3 negates the angle.
- Validators: Plane (`FUN_18020b400`) **2013** "Draft to plane requires at least one face to draft", **2012** "Plane required for draft to plane" (the plane name
  is sld 858 "(None)"), **2008** angle 0 <= a <= 90 (`FUN_18020b840`); Edge (`FUN_180206c40`) **2009**, 2008 (`FUN_180206f70`); Extrude (`FUN_180209020`)
  **2010**, **2011** "Draft angle must be between -90 and 90 degrees" (`FUN_180209350`); each 2001 for the name.

### sld_draftface by type, ps_draft_faces, ps_draft_extrude_faces
- The direction starts as P+0x10; the reference plane is P's (+0x28 origin scaled to metres, +0x40 axis, +0x58 ref direction) for every type but 2, made with
  `PK_PLANE_create` and given to every face as its reference; type 2 gives each face its edge of list B. Type 0: the direction = the reference face's
  oriented normal (FUN_1801137c0) and the plane its plane (FUN_180113960); types 0 / 1: +0x71 negates the direction. **Type 3**: the first face's
  mcEntinfoPtr record followed through kinds 0x33 / 0x3e / 0x44 (a Boolean Remove op on the way negates) to the op that made it; it must be an Extrude Cut /
  Boss / Extrude (McOperation+0x30 < 3) - else no draft; the direction = that op's P vector (`FUN_18027b1a0` copies P), negated by P+0x44, by P+0x39
  (Reverse) and for an Extrude Cut; the plane = the chain data's PLANE_sf of the chain holding the record's entity (`FUN_18027b1f0`; default the Top plane).
  Propagate (+0x70, type 0 only): `FUN_180112f10` adds the tangent neighbours. The angle in degrees -> radians; negative: |angle| and the direction negated.
  `ps_draft_faces(op, n, faces, refs, dir, angle, type == 2)`.
- **Names** (`ps_draft_faces`): before PK_FACE_install_surfs_isocline each face gets `FUN_180050bd0(face, 'A' + edge mode, op, its record (mcEptrPtr), 0)`
  and loses its mcEptrPtr; after it every 0x41 / 0x42 face's edges lose their mcEptrPtr and get `0x800001b` (refs = the two faces); for type 2 a 0x42
  face's ref2 = the record of its list-B edge; every edge still without a record 0x800001b; `FUN_18004b900` / `FUN_18004b9b0`. sld_draftface:
  `FUN_18004a4b0` -> `FUN_180265420` (n3) / `FUN_1802656b0` (n1). **Kinds: 0x41 = 65 a drafted face (ref1 = its old record), 0x42 = 66 the same by edge
  (ref2 = the hinge edge's record), 0x1b = 27 an edge of a drafted face.** Corpus: Draft Face (RASTER / HORIZONTAL / Benchmark, op version 10) n1 = 4 x 0x1b
  + 1 x 0x41, n3 5; Draft to Edge (Swarf Milling, version 31) 20 x 0x1b + 6 x 0x42 and 14 x 0x1b + 4 x 0x42, each 0x42 with both refs set.
- `ps_draft_extrude_faces` (0x180041f20) is not used by the Draft command: its callers are `ps_sweep_sheet` (the Extrude's own Draft option). It normalises
  the direction, negates it for a negative angle, calls `PK_FACE_install_surfs_isocline(n, faces, refs, dir, |angle|, tol, 1)` and names every edge of the
  drafted faces without a name `0x800001b` (refs = its faces); failure: sld 555.

### SldDraftFaceOp (type 0x19; ctor FUN_180279b00, 0x168 bytes)
McSldEntOp (FUN_180274c80: op+0x90 0; **list A** = the faces to draft, type 0 with the reference face **appended last** (sld_draftface FUN_180275970 /
FUN_180030c00), each the record id + its bbox centre; **list B** = type 2's edges (FUN_1802757d0), else empty; op+0xc0 0; no 0x48 / 0x60 items), then
SLD_DRAFTFACE_PARAMS raw, 0x78 bytes (read `FUN_18027a270` / write `FUN_18027a7d0` / size `FUN_180279bf0`: + 0x78, 0x6e for file version 1..9). Regen
(`FUN_18027a460`, slot 25): list A / B resolved by their records (`FUN_180269310`), one missing -> **sld 303**; type 0 takes the last face as the reference.

| P+ | type | meaning |
|---|---|---|
| 0x00 | i32 | type 0 face, 1 plane, 2 edge, 3 extrude |
| 0x04 | i32 | the plane's id (association; FUN_18027a770 -> FUN_1802663c0) |
| 0x08 | f64 | angle, degrees (type 3: negated by Reverse) |
| 0x10 | 3 x f64 | direction (type 1 = the plane's normal; type 2 = the picked one; types 0 / 3 computed at run time, the stored value is the session's) |
| 0x28 / 0x40 / 0x58 | 3 x f64 each | the plane: origin (part units), normal, x axis |
| 0x70 / 0x71 / 0x72 | u8 | propagate (type 0), reverse, make associative to plane |
| 0x73.. | | 0 |

Proof: `tools/tests/sld_ops_test.sh` on the corpus parts holding them: the 5 Draft Face / Draft to Edge ops re-serialise byte-identical (sld_ops.c
SLD_CLS_DRAFT); corpus values: Draft Face type 0, angle 5, dir (0,0,1), plane 0, flags 0; Draft to Edge type 2, angle 8 / 3, dir (0,0,1) / (0,-1,0),
associative 1. Static default (the op ctor's DAT_1803b9b60): type 0, angle 5.0, +0x72 = 1.

### Port (2026-11-28)
- Commands: ribbon Solids > Draft Plane / Edge / Extrude (FT sld_newDraftFace_1 / _2 / _3) and the script step `draft:MODE` (core_ui cui_fillet.c FL_DRAFT with
  fl_sub): the picks as decoded (Edge: face / edge in turn, End Selection, the direction pick - script `flpickat:1|2,...`), the panel (Name; Plane: the plane
  typed as origin / normal, Make associative to plane shown greyed; Edge: the direction with its Select button; Faces to Draft with Reverse; Angle; Propagate
  only for Face), validators 2008 .. 2013, Reverse per type, the session (angle 5.0 / flags), edit, undo. Draft to Face now starts from the same session
  (Propagate off, not the earlier "on (ours)").
- Kernel `ocs_draft2` (occt_solid.cpp; ocs_draft = mode 0): BRepOffsetAPI_DraftAngle with Add(face, -direction, -angle, neutral plane) per face - the plane
  (types 0 / 1 / 3) or, for type 2, the plane through the hinge edge at right angles to the direction; history by Modified / ModifiedShape; names `name_td`
  (0x41 / 0x42 / 0x1b, splits, n3). Type 3: the face's record -> op -> the Extrude feature (cui_fillet.c draft_extrude_ref), direction from its first chain's
  direction negated by draft_rev / Reverse / Cut, plane = the Top plane (as cui_sldsave.c writes every chain's plane); different ops -> sld 679.
- Save: SldDraftFaceOp with the names, lists A / B and P (cui_sldsave.c) - **no longer a brick**. Project lines `XDRAFT mode dir org nrm xax` (+ EREC).
- Tests (solid scenes; 100 x 50 x 10 block, one side face y = 0 drafted 5 deg about z = 0: 50000 - 0.5 x 10 x 10 tan 5 x 100 = **49562.557**): td_draft_plane
  (validators 2013 / 2012 / 2008, the closed form, edit to 10 deg, undo, saved 0x1b x 4 + 0x41, n3 5, reopened), td_draft_edge (two faces with their bottom
  edges and the top face as direction: 49346.386 = 50000 - 437.443 - 218.722 + 10^3 tan^2 5 / 3; 0x1b x 7 + 0x42 x 2; project and part reopened),
  td_draft_extrude (validators 2010 / 2011, 49562.557, Reverse -> 50437.443, undo; then Draft to Face from the shared session).

### NOT DECODED / not ported (questions in formats/TODO.md "Day run 2026-11-28: Solids")
- The plane pickers (get_plane_info's plane by line / entities / named plane) and Make associative to plane (CreateNamedPlane, the plane id): the plane is
  typed here, +0x04 / +0x72 written 0.
- Draft to Edge with a hinge edge not lying in a plane at right angles to the direction: PK's isocline takes any edge, OCCT's DraftAngle needs a neutral
  plane - refused (kernel message). The faces of several bodies (Plane mode makes one op per body): one body only.
- Draft to Extrude: records of kinds 0x3e / 0x44 and Boolean Remove ops on the way are not made here; the chain plane is the Top plane at the origin as the
  save writes it.
- The stored +0x10 of types 0 / 3 (the corpus Draft Face ops hold (0,0,1); the session's value here). CSldDraftDirDlg is not referenced by the draft app.
