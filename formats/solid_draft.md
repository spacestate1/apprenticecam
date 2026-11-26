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
- Names and SldDraftFaceOp are NOT DECODED: a drafted body is saved as a brick. Qt app only.

## Checked against the original resources (2026-11-25: mcgeomsldres.dll strings and the BAML of mcgeomsld.ui.dll, extracted locally from the install image)
- Panel (solidsdrafttofacemanagerview.baml): Operation "Propagate along tangencies"; "Faces to Draft" with Reverse / Add / Reselect all; **"Reference Face" with its own Select button**; "Angle" (EvaluatorBox); Preview.
  The port now has these (Reference Face selector, Reverse = the angle negated, Propagate over tangent faces).
- Strings: op name 945 "Draft to Face" (946 Plane, 947 Edge, 948 Extrude), title 901 "Draft", prompts 445 "Select faces to draft", 436 "Select planar face specifying draft plane", 920 "Use dialog to modify draft settings", validators 2006 "Draft faces requires at least one
  face to draft", 2007 "Reference face required for draft faces", 2008 "Draft angle must be between 0 and 90 degrees" (so the angle is positive; Reverse flips it), 303 "Draft input edge(s)/face(s) not found.".
- Still ours: the initial angle (5) and Propagate on (the session defaults are not read); a reference face must be planar.
