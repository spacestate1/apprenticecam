# Solids > Create > From Surfaces (Mastercam 2017, mcgeomsld.dll) - decode and port (2026-12-04, branch sld-next)

Decoded from the Ghidra project `~/mastercam-re/ghidra_sld` (DecompAt / MemDump / DisasmAt; local dumps `~/mastercam-re/work/sldnext/d1.c`,
`d2.c`, `d3.c`, `mem1.txt`, `mem2.txt`, `dis1.txt`; not committed). Strings: mcgeomsldres (exports/mcgeomsldres_strings.tsv). Help:
`mcsolids/Solids_fromSurfaces.htm`. Panel: BAML `solidsfromsurfacesmanagerview`. Rule 1: every statement cites a function or data;
**NOT DECODED / [inferred] / ours** are marked.

## 1. Command
- Ribbon 53593 "From Surfaces" (Solids > Create) = FT `sld_do_stitching` 0x1801d5f70.
- `sld_solids_ok`, then `select_ents` with mask 0x10100 (surfaces + solids) and prompt sld 897 "Select one or more surfaces to stitch into
  solid(s),\nPress Ctrl+A to select all visible surfaces.\nPress Enter when done selecting.".
- Selection filter FUN_1801d5a20: keeps surfaces and **sheet** solids (`is_solid_a_sheet`); a closed solid in the selection is unselected.
- Panel `SolidsFromSurfacesManagerDialog` (FUN_1801d4620 / 4c60 / 5160 / 4b70), title sld 894 "From Surfaces"; list rows "%s %d" with sld 0x37f.
  Struct: {f64 tolerance +0, i16 Original surface +8, u8 Create curves on open edges +0xa, u8 curve colour +0xb}.
  BAML: Original surface Keep / Blank / Delete, Tolerance, Create curves on open edges, Curve color.
- Defaults: `sld_stitch_tol` 0.005 (.data 0x1803baa90), `sld_stitch_dispose` 2 = Delete (0x1803baa88); curves / colour from bss bytes 0x1803e980a / b
  (0 = off, colour 0 = the main colour). OK stores them back. The only other writer of the globals is FUN_18005a210 (the old doStitchDlg).
- Validators: sld 2046 "Solids from surfaces requires at least one surface", 2047 "Edge tolerance must be greater than 0"; no input reaching the
  kernel: sld 276 "There are no surfaces on the screen or none have been selected".

## 2. Kernel (StitchSurfaces 0x1800f2dd0)
- StitchSurfaces struct: allsurfs 0, tol, +0x10 = 1 (keep the main level), +0x14 main level, +0x18 dispose, +0x1a 0 (no offset), +0x20 0.02, +0x28 = 1.
- FUN_1800f2af0 = `ps_surf_to_ps_sheet` per surface (a trimmed surface brings its trim curves).
- FUN_1800f2290: each input checked by FUN_1800f3d90(2, {0x35ea, 0x3602}); `bs_body_heal_and_sew` with tol / 1000 (mm) or / 39.37007874015748 (inch);
  per result `PK_TOPOL_delete_redundant` + `bs_body_heal_edges`. A result failing the check -> `message_box_yes_no(sld 527 "A solid with at least one
  serious fault has been created. Keep it anyway?" + "\n" + 528 "(note: the surfaces being stitched will not be deleted or blanked)", caption 227
  "Body Fault Error:")`; No deletes that result. The originals are disposed (`delete_ent(ent, 1, dispose == 1 (blank), ..)` after
  put_special_undo) only when no result was bad. Each result -> `sld_import_add_mc` (a new solid: one SldBodyOp, as an import).
- Then, with Create curves on open edges: FUN_1800a4dc0(results, colour, 0) (param_3 = 0 from the disassembly: no message box): when any result
  is a sheet, every result's `PK_BODY_find_laminar_edges` -> `ps_edge_to_mc_curve`.
- Help: all surfaces closing within the tolerance give a solid, otherwise a sheet solid.

## 3. Port (viewer/sld_modelprep.cpp `mpk_stitch`; core_ui cui_modelprep.c `fs_apply`, MP_STITCH)
- `mpk_stitch`: each untrimmed NURBS surface (mcsrfcrv.c `mcsc_open_surf`, kind 0) -> a B-spline face; selected sheet solids add their faces;
  `BRepBuilderAPI_Sewing(tol, ..)` (ours for bs_body_heal_and_sew); per shell `ShapeUpgrade_UnifySameDomain` (ours for PK_TOPOL_delete_redundant);
  a closed shell -> MakeSolid + ShapeFix_Solid (kept when its volume > 0), else a sheet; `bad` = BRepCheck_Analyzer not valid (ours for
  FUN_1800f3d90's check).
- `fs_apply`: the selection as FUN_1801d5a20, the messages above, the yes / no per bad result (script: askyes), dispose Keep / Blank / Delete of
  surfaces in one undo step (U_ENTS_MOD: the new solids in xs, a deleted sheet solid in sl), new solids at the main level in the solid colour
  (mp_new_solid = the imported-brick path, saved by cui_sldsave.c add_imported -> one SldBodyOp, written by viewer/occt/occt_xt.cpp, sheets
  as body_type 3: occt_xt.md 12), the laminar edges as curves (cui_cedge.c `ce_sld_edges`).
- NOT PORTED (refused with a message): trimmed surfaces (kind 10; decision N9-28: the true trim curves are needed), other surface kinds
  (ps_surf_to_ps_sheet of kinds 1 / 2 / 4 / 6 / 7 / 8), Blank of a sheet solid input (kept).
- The panel: section 5 (SLN-1, 2026-12-05). Before it, the values came from script steps only.

## 4. Tests (solid suite)
- `fs_block`: Surfaces > Block 40 x 20 x 15 (6 surfaces) -> From Surfaces -> one closed solid, volume 12000 exactly, 6 faces / 12 edges; saved and
  reopened (the SOLIDXMT XT read back: same volume).
- `fs_sheet`: 5 of the 6 surfaces -> a sheet (5 faces), the 4 open edges as curves; saved and reopened (a sheet body in the XT).
- `fs_checks`: sld 2046 (nothing selected), 2047 (tolerance 0), a one-face B-surface sheet; its Thicken refused (SLN-4, solid_thicken.md 4).
- viewer/mp_kernel_test: mpk_stitch on six bilinear patches (12000, 6 / 12, valid), five (sheet, 2600), a 0.01 gap vs tolerance 0.005 (two bodies) / 0.02 (one solid).

## 5. The panel (2026-12-05, branch sld-next2, decision SLN-1; core_ui cui_sldpnl.c, Qt GeoPanel over `mpp_src`)
Sources: sld_do_stitching 0x1801d5f70 (its event loop), the panel ctor FUN_1801d4620 (FunctionPanelDialog, title sld 0x37e = 894 "From
Surfaces"), the rows FUN_1801d4c60 ("%s %d" with sld 0x37f = 895 "Surface" and the 1-based index), the values FUN_1801d5160 (load) /
FUN_1801d4b70 (store), the validator FUN_180224010 / FUN_180224240, the view model MCGeomSld.Interop.SolidsFromSurfacesManagerViewModel
(ilspycmd: commands Apply 120, OK 128, Cancel 136, Help 144, RemoveEntity 152, AddSelection, ReselectAll, SelectColor) and the layout
solidsfromsurfacesmanagerview.baml. Decompiles: ~/mastercam-re/work/sldnext2/fs1.c (not committed).
- Flow: select_ents (prompt sld 897, mask 0x10100) -> Enter: the selection filtered by FUN_1801d5a20 (surfaces + sheet solids; a closed solid
  unselected). Nothing selected: the command ends. Else the panel opens; set_clr_sel_bits_all clears the highlight; get_event(.., 0x208, ..)
  = panel events and keys only (ours: `mpp_blocks_click`, graphics picks ignored while the panel is up).
- Codes: 0x325 Add Selection (lparam 0: the list re-selected, select_ents again, the new selection replaces the list; lparam 1 = Reselect All:
  the manager clears the list first, FUN_1801d2c40), 0x326 Cancel, 0x327 OK-New (OK, then post_FT_command sld_do_stitching), 0x328 OK; Enter
  without a modifier in the loop = OK-New [the get_event flag for it: inferred]. Esc while re-selecting = the list as it was.
- Validator: sld 2046 "Solids from surfaces requires at least one surface" (EntityReferences), sld 2047 (EdgeTolerance < tol_exref); OK / OK-New
  greyed while either is set; the WPF error template that shows the text is NOT PORTED (PENDING SLN-7). Enter = OK-New: PENDING SLN-9.
- Rows (BAML): Selection group (the list, Add Selection, Reselect All, Original surface Keep / Blank / Delete), Edges group (Tolerance, Create
  curves on open edges, curve colour). Buttons OK, OK-New, Cancel (HasOKNewButton).
- NOT PORTED (shown greyed / "(not ported)"): the list's Remove (0x324) and hover highlight (0x321 / 0x322), the colour dialog (0x323,
  sel_color_dialog; the colour is shown as its number), Help.
- Script steps: `mpok` (End Selection, then the panel's OK), `mpenter` (Enter), `mppbtn:N` (MPP_* codes: 0 OK, 1 OK-New, 2 Cancel, 3 Add
  Selection, 4 Reselect All), `mppdump`, `mppanel` (the Qt panel's controls), `mpset:fstol= ...` (into the panel while it is up).
- Scenes: fs_block / fs_sheet / fs_checks updated (an extra OK: the panel); new `fs_panel` (Add Selection, Reselect All, Cancel, OK-New by Enter).
