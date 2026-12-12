# The status bar (footer)

Mastercam 2017's ribbon status bar, ported to the Qt UI.
- Code: `viewer-qt/src/statusbar.cpp` (the Z group, the plane popups, the separators, test steps); `MainWindow::buildStatus` /
  `syncHome` / `updateStatusShade` (mainwindow.cpp); `cui_planes.c` `sbp_*`; `scene.c` render_cfg 2.
- Sources: ribbonuires `IDR_BCGP_RIBBON_XML` `<STATUS_BAR>`; ribbonui.dll (Ghidra project `~/mastercam-re/ghidra_ribbon`, analysed
  2026-12-06); mastercam.dll, mcgeomsld.dll, gafgr.dll.

## 0. Layout (IDR_BCGP_RIBBON_XML)

| Element | Id | Tooltip | Runtime class (RibbonStatusBar FUN_1800931f0) |
|---|---|---|---|
| IDC_XCoordStatusBarPane | 54193 | | RibbonStatusBarPane, SetAlmostLargeText "X:   0000.00000" |
| IDC_YCoordStatusBarPane | 54194 | | RibbonStatusBarPane, "Y:   0000.00000" |
| Group: IDC_StatusBarSelectZDepthButton | 54195 | Select Z Depth | CBCGPRibbonButton, FT OnScreenZDepth |
| Group: IDC_StatusBarSetZDepthButton | 54196 | Set Z Depth | RibbonPopupButton (+0x308 = 0) |
| Separator (HORZ FALSE) | | | |
| Group: IDC_StatusBarCPlane2D3DButton | 54189 | CPlane 2D/3D | RibbonCPlane2D3DButton, face DAT_1800d33b8 "3D" / "2D" (FUN_180088290) |
| Group: IDC_StatusBarCPlanePopupButton | 54190 | CPLANE | RibbonPlanePopupButton, +0x310 = 1 |
| Group: IDC_StatusBarTPlanePopupButton | 54191 | TPLANE | RibbonPlanePopupButton, +0x310 = 2 |
| Group: IDC_StatusBarWCSPopupButton | 54192 | WCS | RibbonPlanePopupButton, +0x310 = 3 |
| Separator (HORZ FALSE) | | | |
| Group: the display buttons | 54197-54202 | Wireframe, Dimmed, No Hidden, Outline Shaded, Shaded, Translucency | IDR_BCGP_IMAGE_STATUS_GROUP_5 |

## 1. The Z group

- **Select Z Depth (54195)**: a plain button; a click = FT `OnScreenZDepth` (the Home tab's 53421: `zd_start`, "Select point for
  new construction depth").
  - Face: mastercam.dll FUN_1803b2f40 sets each label to the AutoCursor bar's button text + ":" (DAT_1805b5e78) with '&' removed.
  - The third label is the Z one, so the face is **"Z:"**.
- **Set Z Depth (54196)**: a RibbonPopupButton.
  - FUN_1800931f0 copies the Home tab's Z combo 53422 (0xd0ae) into a RibbonZDepthComboBox (+0x7c0 = 1) and adds it with
    AddSubItem.
  - SetDefaultCommand(0): a click opens the popup holding the combo.
  - The combo is Cnc::ZDepthComboBoxManager (mastercam vtable 0x1805b9030):
    - text: make_mcreal_str(ConstrDepth) (FUN_1800d50b0);
    - a typed value: ConstrDepth = value, then NotifyUserApp(0xd) (FUN_1800d5c70). Ours: `zd_set`.
  - Not ported, the same as on the Home tab:
    - the ExpressionEvaluator (FUN_1800d59e0);
    - the context menu (core menu 0x63b0, FUN_1800d5570);
    - the MRU list "ZDepth" (FUN_1800d5d10).
- **Face texts**: mastercam FUN_1803b2d90(statusbar, double pt[3]) reaches ribbonui through controller slot +0x68 (FUN_18007ad10 →
  FUN_180093840):
  - X / Y: `"%s   %.5f"` with the labels at +0x528 / +0x530.
  - Select Z: the +0x538 label.
  - Set Z: `"%.5f"` (DAT_18062ed6c) of pt[2], or 0 when |z| <= tol.
  - Callers:
    - FUN_1800f2420 (the AutoCursor update) passes the AutoCursor point (+0x17e8);
    - FUN_1800f7840 handles cursor point updates;
    - FUN_1803aefb0 passes 0, 0, 0.
  - Ours: the view's cursorWorld point (decision SB-1).

## 2. The CPLANE / TPLANE / WCS popups

- **Face** (ribbonui FUN_1800769f0):
  - The raw label is kept at +0x308.
  - A label longer than 13 characters becomes its first 12 + "\x85" (an ellipsis) (FUN_180076b60, DAT_1800cc828).
  - The face is then formatted with ribbonuires 205 "CPLANE: %1!s!", 207 "TPLANE: %1!s!" or 206 "WCS: %1!s!".
- **Label**: MastercamPlanes::RepaintActivePlaneInfo 0x1802c8f00.
  - It calls GetPlaneDescription(active id, 0, 0, 0) (0x1802b6cf0) for C, T and WCS.
  - The result is the plane name, or opmanres 4016 "Undefined" when the id is not found.
  - It goes through controller slot +0x70 = FUN_18007ad20 → FUN_1800937c0(c, t, wcs).
  - Ours: `sbp_label`.
- **Menu** (FUN_180076c20 on a click; FUN_180076980 adds the empty sub-item that makes the dropdown):
  - The menu holds, in order:
    1. ribbonuires 204 "Named": an MF_POPUP of the class-2 planes after the first seven (manager slot 1 FUN_1800a9000, in id order).
       It is greyed (EnableMenuItem by position, 0x401) when that list is empty.
    2. A separator.
    3. The first seven class-2 planes (slot 2 FUN_1800a9420).
  - The item whose name equals the label is checked.
  - The menu opens with TrackPopupMenu(TPM_RETURNCMD | TPM_NONOTIFY) at (pane left, top - 4). Ours: Qt's placement (SB-4).
  - Ours: `sbp_rows` (the Planes manager row order, `pmgr_row_ids`).
- **Pick**: slots 3 / 4 / 5 (FUN_1800a98d0 / FUN_1800a9cd0 / FUN_1800a9ea0) call FUN_1800a9870(type 0 / 1 / 3, id).
  - That is MastercamPlanes::SetActivePlane(type, id) 0x1802cb1d0, which also sets the origin when type != Gview.
  - Then PlanesFollowRules::Apply(type, plane) 0x1803ff0b0, then update_graphics.
  - Ours: `sbp_select`.
- **PlanesFollowRules** (constructor 0x1803feee0):
  - Flags default to 0x13. The registry copy ("GUI\Settings\Plane Manager Bar" "Follow Rules") is absent from the user's hive.
  - CplaneWasChanged (0x1803ff0f0): with bit 4 set, Tplane = Cplane (0x1802c9b40).
  - TplaneWasChanged (0x1803ff930): nothing.
  - WcsWasChanged (0x1803ff940): bits 3 / 2 (Cplane / Gplane follow WCS) are both clear in 0x13, so nothing changes.
- Not relevant: InitStatusBarPlaneLabels 0x180433d80 and PopupStatusBarPlanesMenu 0x1803b1a00 are the old CBCGPStatusBar's.

## 3. Dimmed / No Hidden (render_cfg 2)

- **Commands** (decomp/shade15/handlers.c):
  - DoShadeWireDimmed 0x18046d7d0: render_cfg 2, RENDER_CFG+8 |= 3.
  - DoShadeWireHidden 0x18046d8f0: render_cfg 2, +8 &= ~3.
  - DoShadeWire (decomp/chain_srfedge_dl3.c:2626): render_cfg = (+8 & 4) ? 2 : 1, +8 = +8 & ~2 | 1.
  - The status bar's OnStatusDisplayWireDimmed / Hidden post OnShadeWireDimmed / OnShadeWireHidden.
  - Check states:
    - OnUpdateDisplayWireDimmed 0x180472500: render_cfg 2 and +8 bit 1 set.
    - OnUpdateDisplayWireHidden 0x180472520: render_cfg 2 and bit 1 clear.
  - OnShadeToggle 0x180471590 restores the wireframe of LastWireFlags.
  - Start value: mcgeomsld's render_cfg export 0x1803b9c50 .data = {4, 5, 1, ...}, so +8 = 1. ReadCfgFile copies +8 into
    LastWireFlags (decomp/units/core_cfgcallers.c:253).
- **Drawing**: CallPipeOnList FUN_1801bcb90 (UseSequencedHiddenLines, mcgeomsld .data 0x1803baa8a = 1, no writer).
  - Draw mode 4 (No Hidden) uses sequence DAT_18099fe68; mode 2 (Dimmed) uses DAT_18099fe88.
  - Both are built in FUN_1801c11d0 (decomp/gafhl/mc_sequence.c 3035-3212).
  - Command flags (gafgr OglItem::CmdFlags 0x10eb2090):

    | Flag | Meaning |
    |---|---|
    | 0x1-0x8 | colour writes off |
    | 0x10 | depth test off |
    | 0x20 | depth writes off |
    | 0x80 | blend |
    | 0x200 | lighting off |

  - **No Hidden**:
    1. The faces with 0xf: depth only.
    2. The edge-blur pass DAT_18099ff48.
    3. The lines with 0x200: drawn, depth-tested.
  - **Dimmed**: GrAlphaOp 0.25 and GrBlendFunc(6, 7) = SRC_ALPHA / ONE_MINUS_SRC_ALPHA, then:
    1. The lines with 0xa0: blended, no depth writes.
    2. The faces with 0xf: depth only.
    3. The edge-blur pass DAT_18099ff48.
    4. The lines with 0: drawn normally.
  - Ours (scene.c draw_scene, `scene_wire_hidden`):
    - the same passes over the solids' mesh, surfaces and polygon meshes, with polygon offset (1, 1);
    - Dimmed's 0.25 is a constant blend alpha.
  - NOT PORTED: the edge-blur shader pass (FBO post-process, cosmetic) (SB-2, accepted).
  - The precondition pipe+0x268 == 0 in FUN_1801bcb90 (decomp/gafhl/mc_bcb90.c l.194-221): FUN_1801bcb90 sets it itself, 0 on
    screen and 1 when in_hardcopy, in_page_setup or in_black_white. So printing and black-and-white output fall back to draw
    mode 1 (plain wireframe); the screen uses the sequences.

### 3.1 The other draws in render_cfg 2 (SB-3, decoded 2026-12-06)

- The sequences apply to one list only. FUN_1801bcb90 picks draw mode 2 / 4 only when param_2 is the view's main list +0x45d0
  (mc_bcb90.c l.292-306). Every other list is drawn in the default mode 5 (graphics_support 1) with no sequence.
- The repaint order (FUN_1801dadd0, decomp/mastercam_hidezoom.c l.1340-1349, then FUN_1801dbc80 decomp/mastercam_hlpaint.c):
  1. GrTemp_DrawAll(2), at the start of FUN_1801dbc80: the temporary objects (chain arrows: DisplayArrow / GrTemp,
     decomp/surfedit/mc_arrows.c). They are drawn before any face depth exists, so they are always seen.
  2. Dimmed or translucency: repaint_nc(1), the non-GAF toolpath painter (l.74-79).
  3. The entity loop FUN_18031f5c0 / FUN_18031f620 (entities drawn outside the GAF lists). Skipped in No Hidden. In Dimmed with
     GAF solids it runs with view+0x3958 = 0.25, so these entities are drawn at alpha 0.25 (l.91-108).
  4. drawAllSolids.
  5. Dimmed only, and not while backplotting (FUN_1800f88b0): the toolpath list +0x45c8 at
     GrToolpath::SetAlpha(type 7, 0.5) (FUN_1801d0c80), then alpha back to 1.0 (l.141-147).
  6. The main list +0x45d0 with the Dimmed / No Hidden sequence (l.173): lines dimmed or hidden, faces depth only.
  7. GAF solids and render_cfg 2: the entity loop again, drawn normally and depth-tested against the faces (l.195-207).
  8. After FUN_1801dbc80: FUN_1801be830(view, 0, 0, 0). It draws list +0x45b8, then the toolpath list +0x45c8 (set_gl_wireframe,
     mode 5, no sequence) unless backplotting, then +0x45c0 (highlights) (mastercam_hlpaint.c FUN_1801be830).
- Result:
  - Toolpaths are drawn last and depth-tested against the faces, so in both modes a toolpath behind a solid face is hidden.
  - In Dimmed, the hidden parts still show at alpha 0.5 from step 5.
  - Wireframe entities follow the main list's sequence; entity-loop entities follow steps 3 and 7.
  - Chain arrows and temporary objects are always visible.
- Ours (scene.c draw_scene):
  - The toolpaths are in the last pass, depth-tested, as before.
  - Dimmed adds a pass before the faces' depth that draws the toolpaths at constant alpha 0.5. The depth writes of that pass
    are NOT DECODED; ours has them off.
  - The selection / chaining overlay is drawn without a depth test, as before.

## 4. The separators

- Two `<ELEMENT_NAME>Separator</ELEMENT_NAME><HORZ>FALSE</HORZ>` elements: one after the Z group and one after the WCS group.
- Ours: QFrame VLines.

## 5. Test steps (testhooks.cpp → MainWindow::statusTest)

| Step | Effect |
|---|---|
| `sbdump` | Print the pane texts and the display buttons' checked state |
| `sbzsel` | Click Select Z Depth |
| `sbzset:V` | Type V in the Set Z combo, then Enter |
| `sbplane:I` | Dump the menu of popup I (0 C / 1 T / 2 WCS) |
| `sbplane:I,ID` | Pick plane ID in popup I |
| `sbshade:K` | Click display button K |

Scenes: `tools/tests/misc_scenes.txt` `statusbar_*`.

## 6. Regression (2026-12-06, vs rg_m35)

- op 91/889, chain 0/129, solid 2/425, misc 5/171 (163 + the 8 new statusbar_* scenes): each failing set is the same as rg_m35's.
  After SB-3 (the Dimmed toolpath pass): misc 5/171, op 91/889, ui_text_check 36, the same sets again.
  No NC output changed. ui_text_check: 36, the same set.
- scenes_compare.py: the golden shots in ~/mastercam-re/regress/golden/scenes were already stale against master (dumps 37/48,
  shots 47/48 differ with master's own binary as well). The comparison used here is master's binary (70331321) against this
  branch's, on the same scenes:
  - all 48 dumps are identical;
  - 45 shots differ only in the status bar row (the bottom 30 px);
  - backstage_info and tool_list_report also differ in their clock text.
  - The goldens were not re-blessed: GOLDEN_EXT is shared with master.
  - The 45 shots: about analyze_arc analyze_line autocursor_settings autohighlight autohighlight_stripes backplot_options backplot backstage_convert backstage_help backstage_open chaining_dialog chaining_options chamfer_first_pick chamfer_live colors_picker dyn_gnomon_drag dyn_gnomon_iso edit_common_parameters extrude_chaining extrude_edit extrude_interactive extrude_open_chain extrude_panel extrude_preview_wireframe home_tab levels_picker op_parameters part_toolpaths renumber_tools rightclick_menu selection_stripes solids_tab startup_empty tool_filter tool_manager_menu tool_manager toolpaths_gallery toolpath_simulation toolpaths_tab tool_wizard_geometry tool_wizard_properties tool_wizard_type view_tab wireframe_tab 
