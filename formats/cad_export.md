# Save As STEP / IGES (2026-11-26) - ours

Not a port: Mastercam's converters are not decompiled for export; OpenCASCADE's writers are used, as its readers are for import (formats/cad_import.md).

- File > Save As, types "STEP Files (*.stp *.step)" and "IGES Files (*.igs *.iges)" (core_ui cui_doc.c cui_cad_export, occt_cad.cpp occt_cad_write).
- Written: every solid of the document - made here (a Boolean's hidden tool solids not), imported, and the part's own (Parasolid XT converted by viewer/occt/xt_occt.cpp). If one cannot be
  converted nothing is written (no file with a solid silently missing).
- Not written: wireframe, surfaces, toolpaths, colours, levels, names, history.
- Units: STEP in millimetres (an inch part is scaled; OCCT's "INCH" setting wrote unconverted coordinates), IGES in the part's units, BRep entities.
- The document is not marked saved by an export.

## Tests
`tools/tests/export_scene.sh`: each file read back with OpenCASCADE alone (step_volume.cpp): unit, solid count, volume, box, validity; metric and inch, two bodies, a loft, a Boolean,
a re-imported file, the test part's solid, and the two refusals. Not checked in any other CAD program.
