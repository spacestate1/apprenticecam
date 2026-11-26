# Solids > Modify > Shell (Mastercam 2017, mcgeomsld.dll) - decode and port

Decoded 2026-11-24 (Ghidra project `~/mastercam-re/ghidra_sld`, `DecompAt.java`; local dumps `decomp/solidshell/`, not committed). Rule 1: every statement cites a function;
**NOT DECODED / [inferred]** marked. Same app shape as the fillet / chamfer (formats/solid_fillet.md, formats/solid_chamfer.md).

## 1. Command, parameters, record
- FT `sld_do_shell` 0x180166b30: `sld_solids_ok(1)`, `SolidsShellApp` ctor FUN_180167590, run FUN_180165170, dtor FUN_180167810. The app's P (`SLD_SHELL_PARAMS`, 0x20 bytes at app+0x2b8):
  P+0 int (0), P+8 byte (set to 1 by the ctor), P+0xc int direction (0 Direction 1, 1 Direction 2, 2 Both; default 0), P+0x10 thickness 1, P+0x18 thickness 2
  (`RegisterVariable(&DAT_1803e8ff8 / e9000, 2.0, 0.1)`: metric 2.0 / inch 0.1; the static defaults DAT_1803b9768 hold 0.1 / 0.1 and zero ints). Name: sld 0x2d1 = 721 "Shell".
  Prompts: pick sld 444 "Select body or face(s) to be left open", panel sld 868 "Use dialog to modify shell settings". Validator strings: sld 2061 "Shell requires at least one solid
  face or body", 2062 "Direction 1 must be greater than 0", 2063 "Direction 2 must be greater than 0" (which direction each guards: [inferred] 1 / 2 / both as the radio).
- `SldShellOp` (type 0x14 = 20; ctor FUN_180289bc0, 0x110 bytes; vtable 0x1802e... slots: read FUN_180289ed0, write FUN_18028a1b0, size FUN_180289c60, replay FUN_18028a010):
  McSldEntOp base (formats/solid_fillet.md 6.1) + P 0x20 bytes at op+0xf0 (packed 0x19 bytes {int, u8, int, double, double} below file version 10); the picked faces are list A
  (`FUN_180275970`), no edges, whole body = op+0x90. Replay: faces not found -> sld 301 "Shell input face(s) not found."; sld 338 "Cannot shell body with all faces open." when
  the picked faces are all the faces.
## 2. The kernel (sld_shell 0x180166370, ps_shell_body 0x1800510b0)
`PK_BODY_hollow_2(body, offset, tol, options, ...)` with the picked faces as pierce faces (none for a body pick). offset (part units / 1000 or / 39.37 = metres): Direction 1 and Both's
first pass: -thickness 1 (inward); Direction 2: +thickness 2 (outward); Both: the body is copied, the original hollowed by -thickness 1, the copy by +thickness 2 and the two united
(`ps_boolean_union`). Names (ps_shell_body, FUN_180051510): a face made from a source face = kind 0x32 with ref1 = the source face's record (0x3a without one); every edge without a
name = kind 0x1c with its two faces; failure: sld 169 "Error shelling solid.".
## 3. Port (2026-11-24)
`ocs_shell` (viewer/occt_solid.cpp): BRepOffsetAPI_MakeThickSolid::MakeThickSolidByJoin (Skin, sharp corners GeomAbs_Intersection - PK's corner rule NOT DECODED) for faces; a closed cavity =
the body minus its inward MakeOffsetShape; Both = the two shells fused. Names as above for Direction 1 / 2 with open faces; the cavity and Both are built but UNNAMED (the save refuses
them and says why). Command: the fillet's code with `fl_cham = FL_SHELL` (cui_fillet.c `fl_start_shell`; faces and bodies only, Direction 1 / 2 / Both combo, thickness per direction;
session `sh_sess`); op written by cui_sldsave.c (type 20, `sld_shellp_put`), read / written by sld_ops.c (`SLD_CLS_SHELL`). Tests: sld_shell_test.sh (closed-form volumes: inward 3392,
outward 7548, cavity 4544, both 4008, all-open refused), shell_scene.sh (the command, history op, validator, edit + undo; wall volumes).
Not verified against Mastercam / Parasolid: corner shapes, which direction is "Direction 1" inside the panel (taken from sld_shell's offset signs), the record bytes of a saved part.
