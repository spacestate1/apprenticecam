# Mastercam Simulator (Verify) - launch, window, player, settings; apprenticeCAM's copy

Status: **partial**. The launch, the window's layout and the player model are decoded and ported. The window runs
apprenticeCAM's own stock-removal engine (`viewer/verify.c`, **ours**). ModuleWorks is not ported. Every control the
engine cannot back is greyed (section 7).

User decision: Q33 in formats/user_decisions.md.
Code: `viewer-qt/src/simwin.{h,cpp}` (the window), `viewer/core_ui/cui_verify.c` (player, settings, Move List),
`viewer/verify.c` (the engine, ours), `tools/dotnet_resources.py` (icons).

## 1. What the Simulator is (format of its UI)

Mastercam 2017's Verify window is the **Mastercam Simulator**, internally **UBVS**. It is made of four parts:

- **The window.** `ubvs.dll` is a .NET 4 WPF assembly. It uses the **Actipro** controls: Ribbon, Docking and PropertyGrid
  (`actiprosoftware.*.wpf.dll`). Its layout is compiled XAML (BAML) inside `UBVS.g.resources`.
- **The labels.** They are in `ubvsresources.dll`, a .NET satellite: `UbvsResources.MainWindowXaml.resx`,
  `OptionsXaml.resx`, `Resources.resx`, and others.
- **The player.** `mwsimstreammanager.dll` is a C++/CLI ModuleWorks layer. It holds `MachineSimulationPlayer` and
  `SimulationSettings`. `mwubvsproxy.dll` is the C++/CLI bridge to the native side.
- **The engine.** The native ModuleWorks DLLs (`mwverifier`, `mwcncsim`, `mwmsim*`, ...) do the cutting. They are not
  ported.

It is **not** an MFC ribbon. `machsim_res.dll`, `mwmachsim_res.dll`, `mwmsimdefgui.dll` and `mwmachsimcustom_icons.dll`
belong to the old MFC/BCG MachSim GUI, the "Machine Simulation" product. Mastercam's Verify does not use them; see 2.

Extraction:
- **C# code.** `ilspycmd -p` → `~/mastercam-re/dotnet/{ubvs,ubvsresources,mwubvsproxy,mwsimstreammanager}`. It needs
  `DOTNET_ROOT=~/.dotnet` and `DOTNET_GCHeapHardLimit=0x80000000`. Do not use `ulimit -v`: CoreCLR fails under it.
- **BAML.** `tools/baml_dump.py`. The labels are resolved from the .resx files.
- **Icons.** `tools/dotnet_resources.py` reads `resources/icons/*.png|ico` (188 files) from the assembly in pure Python.
  `tools/extract_icons.py` packs them as `ubvs_<name>.png` into the user's local `icons.pack`; they are never committed.
  `setup_from_install.py` now also pulls `ubvs.dll` out of the installer.

Help: `machsim.chm` is the MachSim product's help (not read further). The Simulator's help page is opened by
`HelpCommand` (`HelpPage.BackplotAndVerify`) and is NOT DECODED.

## 2. The launch (mcverify.dll / MachSim.DLL / mwUbvsProxy)

Decoded 2026-10-24 by Ghidra on `mcverify.dll` (project `ghidra_bp`) and `MachSim.DLL` (a scratch import). The dumps are in
`~/mastercam-re/work/sim_decomp/` (Ghidra project of MachSim.DLL: `~/mastercam-re/ghidra_machsim`; the resolved XAML dumps: `sim_decomp/xaml/*.res.xaml`): exports.c, launch2.c, sess.c, mc_verify.c, ms1-5.c, mcverifyres_strings.tsv.

**The path from the button to the window:**
1. Toolpaths manager "Verify selected operations" → `OMverifySelectedOperations` (mastercam.dll @18034fba0).
2. → `COpMgrTree::VerifySelected` @180368c80.
3. → `UseUBVSPrototype(1)` (mcverify @18003d870). It returns **true without reading the registry**. "Use Classic
   Backplot" only steers Backplot (`UseUBVSPrototype(0)`, formats/backplot.md). Verify **always** opens the Simulator,
   and no classic Verify is left.
4. → `startUpUBVS` @1800388e0, then `runVerifyDlg(info, 0, 0, 1, 0)` @18000d110.

**Modes in `UBVSInfo`** (+0 = mode, +4 = byte):

| Path | mode | +4 |
|---|---|---|
| Verify | 1 | 0 |
| Backplot (Simulator path) | 1 | 1 |
| Machine Simulation (`startUpUBVSForMachSim`) | 5 or 6 | - |
| file dumps | 2 / 3 / 7 | - |

The launcher `FUN_18003b1e0`:
- loads `chooks\MachSim.DLL`, which loads `mwUbvsProxy.dll`;
- calls `m_startup` and `m_getListenerPtr`;
- fills the info block (+4 = the current MCX file name);
- calls the listener's start. That builds `McamStartupInfo` (MachSim `FUN_1801f1020`).

**What is passed** (fields of `McamStartupInfo` / `mwMachsimObjectBVListenerStartupParameters`):

| What | Source |
|---|---|
| ops | the selected ops of the main op list (`FUN_180030940`: op+0x95 set, type ≠ 0x8b, not ghosted unless `verify_include_ghosted_ops`) |
| stock | the active machine group's Job Setup (`GetStockSetupValuesInForUBVS`, `FUN_1800260a0`): shape (group +0x1264), cylinder axis / diameter / length / centred (+0x126c / +0x1230 / +0x1238 / +0x1270), box from `stock_calc_geom`, STL name +0x1271 |
| session resolution | 0.03 in / 0.75 mm (`FUN_180022ac0`) |
| fixtures | `FindDatabaseFixtureEntities` |
| tools / holders | per-op encoding NOT DECODED (only the MachSim log strings "SetHolderFromProfile ...") |
| units | `2 - IsMetric()` |
| settings file | `GetDir(AppDir 4)` + `"MastercamSimulatorDefaults.xml"` = `<My Documents>\my mcam2017\MastercamSimulatorDefaults.xml`, `CreateXmlFile` = true (see 5) |
| key bindings | Mastercam's keymap (`GetKeymapFromFunction`); the fallback file format is NOT DECODED |
| registered user / company / serial / type / maintenance / version / build / copyright | `GetMastercamHelpAboutInfo` (shown on the Help backstage) |
| `MotionControllerRotPoint` | `SbGetRotationPoint()` |

**Messages:**

| Condition | Text |
|---|---|
| no op selected | 3964 "No operations were selected.  Please select at least one operation." (already used by ours) |
| selected ops not in the active machine group | mccore 33010 + checkbox 33011 |
| stock extents fail | mcverifyres 163 "Unable to estimate stock extents. Please use Stock Setup." |
| progress title | 182 "Processing NCI data..." |
| an already-running Backplot / Verify | silent no-op: `runVerifyDlg` @18000d110 runs only when `!BackplotActive() && !*verify_active` (sim_decomp/exports.c l.158-162), else returns 0 with no message. Ours (2026-12-20): Verify does nothing while our (classic) Backplot is on (`bp_on`, after the selection and dirty-op checks as in `VerifySelected`) |

**Return.** The NCI is streamed synchronously under the progress dialog, then EndSession, then `m_shutdown`. Mastercam
takes control back while the WPF window **stays open (not modal)**. Session values are copied back into the `verify_*`
globals (`FUN_180031f10`). "Save Toolpath / Tool as geometry" goes through `SaveDataFromUBVS`.

**Ours.** The launch goes through `vf_start` (cui_verify.c). It keeps the decoded no-selection message. It builds our
motions (`nc_motions_fr`, section 13) and the stock (section 11), then opens the window. Operations it cannot cut: section 10.
- Not ported: the machine-group warning 33010, the progress dialog, fixtures (neither cut nor checked).
- The window is a separate, non-modal top-level window, as in Mastercam.

## 3. The window (ubvs.dll mainwindow.baml + MainWindowXaml.resx)

| Item | Source |
|---|---|
| title | "Mastercam Simulator" (debranded: "apprenticeCAM Simulator") |
| size | 1290 x 768 at (200, 200) (`UbvsPersistant` defaults) |
| layout | `DockPanel` = Ribbon `ubvsRibbon` + `DockSite` (Workspace + a right `SplitContainer` of tool windows) |

### 3.1 Ribbon

The tables list every control in order. Each row is `Id` "Label" (icon) and its binding. Contextual tabs are shown for
the current mode.

**Backstage (File):**
- `SaveStockAsStlCommand` "Save Stock as STL";
- the "Help" tab: Support (Help, Export Support Data), License Information, About;
- `PrintCommand` "Print";
- `ShowOptionsCommand` "Options";
- `CloseCommand` "Exit".

**Home:**

| Group | Controls |
|---|---|
| **Mode** | `Backplot` (Backplot32, `IsBackplotEnabled`, `SwitchToBackplotCommand`), `Verify` (Verify32, `IsVerificationEnabled`), `MachineSimulation` "Simulation" (`Visibility = IsCNCSimVisible`) |
| **Playback** | `ColorLoop` "Color Loop"; split button `StopConditions` "Stop Conditions" (`IsStopConditionsEnabled`) with menu: Operation Change, Tool Change, Collision, Tool Inspection, sep "XYZ Change", X / Y / Z Change (`CheckChange?Delta`), sep "Specific Values", "Specify Values"; popups "Collision Checking" and "Material Cutting" (Milling: Holder / Shank / Shoulder / Cutting Length; Turning: Holder / Insert) |
| **Visibility** | popup "Tool Components" (same items), checkboxes Toolpath (IsEnabled `IsStockEnabled`), Tool, Workpiece (IsEnabled `IsWorkpieceSet`), Stock, Initial Stock, Fixtures, Wireframe, Gnomon, Axes |
| **Focus** | Tool / Workpiece / Multiple Workpiece (`ComponentFocus` CF_TOOL / CF_STOCK / CF_NONE; keys T / W / M) |
| **Defaults** | "Read from Defaults" (Open dialog → Deserialize), "Save to Defaults" (`WriteSimulationSettingsXmlCommand`), "Reset to Defaults" (`SimulationSettingsProvider.ToDefaults`) |
| **Video** | "Record", "Recording Options" (Quality High / Medium / Low, Full Window, Audio) |

**View:**

| Group | Controls |
|---|---|
| **Show** | "Collision Report", "Move List", "Axis Control" (CNC sim only) |
| **3D View** | Fit, Isometric (Alt+7), Top (Alt+1), Right (Alt+5), Front split (Alt+2) with Bottom (Alt+4) / Left (Alt+6) / Back (Alt+3) |
| **Viewports** | Single View, 2 Views in Rows, 2 Views in Columns, 4 Views, Restore default view |
| **Utilities** | Motion Controller, Sync views |

**Debug Tools:** `Visibility = DebugUiVisibility` (hidden).

**Contextual tab groups:**
- **Simulation**: Operations, Toolpath, Display, Vectors, Clipping, Quality.
- **Backplot**: Operations, Toolpath, Display (+ Quick Verify, Interpolate Mode), Vectors, Geometry (Save Tool / Save Toolpath).
- **Verify**, in order:

| Group | Controls |
|---|---|
| Operations | All Operations / Current Operation / Segment |
| Toolpath | Trace / Follow / Both |
| Display | Restrict Drawing, Stop Restrict Drawing, Points, Leads |
| Vectors | Enable Vectors |
| Analyze | Compare, Keep Chips, Remove Chips, Points, Distance, Clear All |
| Clipping | 3/4 (quadrants / Off), XY / YZ / ZX Clipping Plane (Clip Top / Bottom ...) |
| Quality | Accurate Zoom, Reset Zoom, Show Edges, Turbo Mode, True Thread |

**QAT:** `CustomSettings.QuickAccessToolbarItems` = Backplot, Verify, Simulation.

### 3.2 Workspace

The workspace is a grid with three rows (`*`, `22`, `Auto`):

1. **Viewport.** The `ViewportContainer` (Mode = `ViewportMode`) on a white grid.
2. **Progress row**, background #F7F7F7 with a #CCC top border:
   - `GrayOutColorProgressBar` (`SimulationProgressValue`, colour intervals);
   - the position slider: Minimum 1, Maximum `OverallToolpathLength`, Value `SliderValueOneBased`, tick frequency
     length * 0.1, IsEnabled `CanDragSlider`.
3. **Playback bar.** Gradient #FFFFFF / #F1F1F1 0.5 / #E1E1E1 0.5 / #F3F3F3, columns 1* 2* 1*:
   - **Left:** "Precision: " + `LazySlider` (width 100, ticks 1, `PrecisionIndex`, IsEnabled `IsPrecisionSliderEnabled`).
   - **Centre:** GlassButtons, Background #FF1D5BBA, 32 x 32, Play 48 x 48 (images below).
   - **Right:** "Speed: " + slider (width 100, TickFrequency 2, `PerformanceIndex`, Min / Max `Min/MaxPerformanceIndex`).

| Button | Command | Image | Tip |
|---|---|---|---|
| Start | `ResetCommand` | UBVSStart16 | "Start" |
| Previous Operation | `PrevOperationCommand` | UBVSFirst16 | "Previous Operation (P)" |
| Step Backward | `PrevStepCommand` | UBVSPrevious16 | "Step Backward (B)" |
| Play | `PlayStopCommand` | UBVSPlay16 / UBVSStop16 while running | "Play (R)", "Click to play or pause." |
| Step Forward | `NextStepCommand` | UBVSNext16 | "Step Forward (S)", "Step forward to next entity. Press and hold (S) to step quickly." |
| Next Operation | `NextOperationCommand` | UBVSLast16 | "Next Operation (N)" |
| End | `EndCommand` | UBVSEnd16 | "End" |
| Loop | toggle `LoopSimulation` | UBVSLoop16 | "Loop" |

### 3.3 Tool windows

The tool windows sit in one `StylingToolWindowContainer`, right of the workspace:

- **"Move List"** (`twMoveInfo`), a PropertyGrid. Rows and formats (VM `UpdateMoveInfoPropertyGrid`):

| Row | Format |
|---|---|
| Move ID | "{0} of {1}" |
| Move Type | Rapid / Feed Linear / Arc / Thread Move (`TypeToText.MoveTypeToText`) |
| Operation Name | text |
| Operation Number | "ID: {0} ({1} of {2})" |
| Tool Number | "#{0} - {1}" |
| Tool Orientation, Tool Tip Position | "{0:N3}; {1:N3}; {2:N3}" |
| Feed Length | F3 |
| Feed Time | `TimeToText` "1h 2min 3.45s" |
| Min/Max X/Y/Z | "lo / hi" F3 |
| Rapid Length, Rapid Time, Total Length, Total Time | as above |
| Coolant | On / Off |
| Compensation Type / Direction | text |
| Feed Rate | F3 |
| NC Code | "G" + gCode |
| Spindle Speed | F3 |

  A second debug grid (`DebugUiVisibility`) is hidden.
- **"Collision Report"** (`twCollisions`): columns Move / Collision.
- **"Compare"** (`twStockCompare`): `IsOpen` False; it opens with Verify's Compare.
- **"Axis Control"**: CNC sim only.

### 3.4 Keys

`MainWindow.SetContext` binds these keys:

| Key | Command |
|---|---|
| S / B / R / N / P | Mastercam's keymap (`McamUbvsKeyBindings` m_stepForward / m_stepBackwards / m_runAndPause / m_nextStop / m_previousStop), as the tips say |
| Home (Key 22) | Reset |
| Space (Key 18) | End |
| Numpad + / - (Keys 85 / 87) | speed up / down |
| F1 | Help |
| F10 / F11 / F12 | Backplot / Verify / Simulation |
| T / W / M | focus |
| Alt+1..7 | views |

## 4. The player (mwsimstreammanager MachineSimulationPlayer, ubvs Regulator) - ported in cui_verify.c

**Commands:**

| Command | Job (`SimulationParameters.JobType`) / action |
|---|---|
| Play | `RUN_PLAY` |
| Stop | `RequestStop`, i.e. Play again while running (`ApplyPlayStop`) |
| Next Operation | `RUN_SINGLE_OPERATION` |
| End | `RUN_FASTFORWARD`; `Regulate(fastForward)` does no pacing |
| Step Forward | `RUN_SINGLE_STEP` (`NextMove`) |
| Step Backward | moves iterator `MoveBack` + `JumpTo(.., simulateForwardMotion false)` |
| Previous Operation | `StepContextOperationIterator.MoveBack`: inside an op → its first move; at its first move → the first move of the previous op that has moves |
| Start | `ResetThisViewModel` |

**The run loop** (`rst_StandardPlay`). After each `DoNextStep` it compares the previous step context with the new one:
- operation change = `pOperationIter` differs, or there was no previous context;
- tool change = `ToolId` differs.

It stops when any of these holds:
- mode `RUN_SINGLE_STEP`;
- mode `RUN_SINGLE_OPERATION` and the operation changed;
- the `GoToPosition` was reached;
- a stop condition fired. Stop conditions apply only when `GetStopConditionsEnabled()`:
  - OperationChange;
  - ToolChange;
  - Collision (ModuleWorks);
  - ToolInspection;
  - StepMatch / OpNo / ToolNo / X / Y / Z value matches (`CheckChange?Value`, tolerance 0.001);
  - X / Y / Z Change (`CheckChange?Delta`: `|new - old| > 0.001`).

At the end of the toolpath: when `LoopSimulation` is on and (no step yet, or `RUN_PLAY`), the run resets and goes on; a
single-operation job stops after that reset.

**Speed** (`UBVS.Regulator`; base ModuleWorks `Regulator(minSpeed 0, maxSpeed 20, initialSpeed 10)`):
- `k = min(TotalMoveCount * Multiplicator(1) * 2 / 3000, 1)`;
- moves/s = `5k + (3000k - 5k) / 400 * speed^2`;
- frames/s = `20 - 0.75 * speed`;
- `PerformanceIndex` = `CustomSettings.PerformanceIndexVerification` (default 10) in Verify;
- Numpad + / - step it by 1 within [0, 20].

**Ours:**
- one step = one of our motions; tool-change markers (NCM_TOOL) count as steps too;
- whether the first step after Start counts as an operation change depends on the reset context, which is NOT DECODED;
  ours says yes;
- pacing uses our wall-clock budget per 20 ms timer tick. The moves/s and frames/s are the decoded ones; the
  Regulate / Flush / Render scheduling is not copied;
- the Collision stop works (section 12); not ported: the Tool Inspection and Specify Values stops.

## 5. Settings (SimulationSettings XML)

UBVSLauncher builds the settings in this order:
1. `Instance = Helper.CreateDefaults(units)`, i.e. `SimulationSettings.SetDefaults` + the `UbvsCustomSettings` field
   initialisers + `UpdateUnits`.
2. If `PathToXmlSettings` is missing, `TryCreateDefaultsFileIfRequired` writes it (`CreateXmlFile` = true).
3. `Deserialize(file)` over the defaults.
4. The result is kept in `settingsGlobal` for the rest of the Mastercam session: it is read only at the first launch.

The shipped `mastercamsimulatordefaults.x` (install root, May 2016) holds the same values as `CreateDefaults` for every
key used here. The user's own `Documents/my mcam2017/MastercamSimulatorDefaults.xml` (on <windows>) is that same file:
same size and date (8843 bytes, 27 May 2016), byte-identical after CR stripping. So the installer places the `.x` as the
per-user file [inferred; the installer step is not traced]. Mastercam X9 has the template at
`common/UserDefaults/MastercamSimulatorDefaults.xml`. `mwmachsim.ini` belongs to the MachSim
product (layout file names).

**Used here** (default → our use):

| Key | Default | Our use |
|---|---|---|
| StopConditions Enabled / OperationChange / ToolChange / Collision / ToolInspection / CheckChange?Delta | false | stop conditions (4) |
| CustomSettings PerformanceIndexVerification | 10 | speed |
| RenderingSettings Tool | CV_SHOW | tool drawn |
| StockVis | CV_SHOW | stock mesh |
| ToolpathVis | CV_HIDE | `show_tp` |
| ShowWireframeGeometries | True | `show_geom` |
| ShowCoordinateSystem | True | `show_axes` |
| InitialStockVis / WorkpieceVis | CV_HIDE | Initial Stock drawn when on / translucent (15.4); Workpiece when set (8) |
| FixtureVis / ShowGnomon | CV_SHOW / True | greyed: no fixtures, gnomon not separate |
| StockColor | #F66D6D | the uncut stock's colour (section 9) |
| MillingFluteColor | #DDBB00 | cutter colour (the tool only, not the cut stock) |
| CustomSettings IsColorLoop / drawMode / Scheme | false / Operation / Yellow, Blue, ... (12) | the cut colours (section 9) |
| MillingHolderColor | #336699 | the holder |
| VerifySettings PrecisionIndex | 5 | shown on the greyed Precision slider |
| BackplotSettings showOperation / showToolpathSegment / showRapidMoves / showPoints | AllOperations / Follow / True / False | read; the Verify tab's buttons are greyed |
| CustomSettings Viewports | SingleView | Single View checked |

`LoopSimulation` is the player's field (default false), not a setting.

**Ours:**
- Path: `MCAMUI_SIM_DEFAULTS` (tests), else `<config dir>/MastercamSimulatorDefaults.xml`. Our config dir stands in
  for `my mcam2017`. Without the file the built-in values apply.
- The file is never written: Save to Defaults is greyed.
- Reset to Defaults is greyed: ModuleWorks `ToDefaults` is not in the managed code.

## 6. apprenticeCAM's window (viewer-qt/src/simwin.cpp) - live vs greyed

Live (wired to cui_verify.c):
- **Color Loop** (section 9).
- **Playback:** all 8 bar buttons, the position slider, the Speed slider (0..20), keys S / B / R / N / P / Home / Space /
  Numpad + and -.
- **Stop Conditions:** the toggle, Operation Change, Tool Change, X / Y / Z Change.
- **Visibility:** Toolpath, Tool, Stock, Fixtures (a lathe's, section 14), Wireframe, Axes.
- **Collision Checking:** the Milling items (section 12) and the Turning ones, Holder and Insert (section 14).
- **View tab:** Fit, Isometric, Top, Right, Front, Bottom, Left, Back. These run our `view_std` / `view_fit` on the
  camera shared with the main window (ours; Mastercam syncs the view through `UpdateViewFromMcam`).
- **Mode:** Verify (checked).
- **Other:** Move List (show the dock), Read from Defaults, File > Exit, the window's close box (ends the session).
- **The Move List rows** (3.3) that our motions carry: Move ID, Move Type, Operation Name (ours: comment, else type),
  Operation Number, Tool Number, Tool Tip Position, Feed Length, Feed Time, Min/Max X/Y/Z, Rapid Length, Total Length,
  Feed Rate, NC Code (G0-G3), Spindle Speed.
- **Blank rows:** Tool Orientation, Rapid / Total Time (the rapid rate is NOT DECODED), Coolant, Compensation.

Greyed, with tips saying "not supported by apprenticeCAM's Verify engine (ours)" or "NOT DECODED":
- **Backstage:** Save Stock as STL, Help, Print, Options.
- **Home:** Backplot mode (apprenticeCAM's Backplot is the classic one), Tool Inspection stop,
  Specify Values, Material Cutting, Tool Components, Workpiece / Gnomon,
  Focus x3, Save / Reset to Defaults, Record, Recording Options.
- **View:** the 2 / 4 viewport modes, Restore default view, Motion Controller, Sync views.
- **Verify tab:** everything except Analyze > Compare (section 8): Operations, Toolpath, Display, Vectors, the other Analyze
  buttons, Clipping, Quality.
- **Other:** the Precision slider.
- **Hidden as in Mastercam:** MachineSimulation (`IsCNCSimVisible` false), Axis Control, Debug Tools.

**Ours** (beyond the engine):
- The viewport draws the main window's scene off-screen at its own size (`renderSceneImage` in viewwidget.cpp). Only the
  **camera** is shared with the main window (Mastercam shares it too: below).
- **The main graphics window while the Simulator is open (decoded 2026-12-20).** Mastercam's main view goes on drawing the
  part and its toolpaths as before; the stock, the cut result and the Simulator's tool appear only in the Simulator's own
  viewport. Sources:
  - `COpMgrTree::VerifySelected` @180368c80 (`~/mastercam-re/work/sim_decomp/mc_verify.c` l.1-100): `startUpUBVS` +
    `runVerifyDlg(info, 0, 0, 1, 0)`, then only for a lathe machine group (+0x19e8 = 1 / 6) `ShowCurrentLatheBoundaries` +
    `rebuild_graphics`. Nothing hides, dims or repaints the main view: the classic Backplot path in `backplot` @1800f8bb0
    (same file l.330-460) is the one that clears `repaint_toolpath`, sets `graphics_support` / `disableRepaint` and restores
    them; the UBVS branch of that function skips all of it.
  - `runVerifyDlg` @18000d110 (sim_decomp/exports.c l.98-250): the progress dialog, the NCI stream, the planes saved and
    restored (`MakeNewActivePlaneSaveRestoreAll`); no graphics call.
  - The Simulator draws in its own WPF window with its own ModuleWorks renderer (`ubvs` MainWindow `viewportContainer`,
    `McamDataProviderTag.Rendering`, `~/mastercam-re/dotnet/ubvs/UBVS/MainWindow.cs` `CleanupOld`). Its only links back to
    the main view are the camera (`IMcamUbvsEventListener.UpdateViewToMcam` / `SetUpdateViewFromMcamCallback`, MainWindow.cs
    `UpdateViewFromMcam` / `mainViewport_CameraViewChanged`, gated by `IsEnabledSyncViewFromMcam` / `IsEnabledSyncViewToMcam`)
    and the explicit "Save Toolpath / Tool as geometry" (`SaveToolpath` / `SaveTool`, mwsimstreammanager
    `IMcamUbvsEventListener.cs`). No stock or mesh goes to Mastercam's view.
  - **Ours, the same:** the verify stock mesh, its edge lines and its tool are drawn only in the Simulator's pass
    (`scene_sim_pass` / `scene_tool_sim`, viewer/scene.c `draw_scene`). The Simulator's Toolpath / Wireframe / Axes boxes
    apply to its pass only (`simPass` in simwin.cpp; also around its View tab's Fit / standard views); the main view keeps its
    own `show_tp` / `show_geom` / `show_axes` / `solid_mode`, so nothing needs restoring at close (before 2026-12-20 the main
    view drew the Simulator's stock and toggles: "a mirror of the verify behind the verify window").
  - **The part in the Simulator** comes only through its Workpiece box: MachSim sends the part's surfaces, solids and polygon
    meshes as the workpiece (`mcamMachSimParams::GetWorkpieceAllEnts` -> `AddWorkpiece`, cui_verify.c `vf_wp_build`, drawn with
    the verify mesh while WorkpieceVis is on). So the Simulator's pass draws none of the part's own solids, surfaces, polygon
    meshes or their wireframe (`parts` in `draw_scene`); our old rule (the part solid hidden while verifying, `solid_mode = 0`)
    is gone. The pass changes no display mode, so the surface wireframe (`build_surf_wire`) is built for the main view only and
    is not rebuilt per frame.
  - **The Wireframe box (decoded 2026-12-20, MachSim.DLL; Ghidra project `~/mastercam-re/ghidra_machsim`, functions created
    by a scratch script):** `FUN_18082fb70` walks `get_ent(.., 0x8f, level FUN_180817e10)` = points, lines, arcs, splines and
    NURBS curves (the chaining mask, formats/chaining.md), skips hidden ones (`FUN_1808336e0`) and hands each to
    `FUN_18082e870`: a line width over 5 shows a message box once (its text: resource strings, NOT DECODED, not ported), then
    `FUN_18082e2d0` makes the geometry by class (1 point, 2 line, 4 arc, 8 spline only when ent +0xb5 == 3, 0x80 NURBS only
    when its +0xd1 / +0xd2 order test passes - ours: every spline / NURBS curve, those tests NOT DECODED) with the colour
    `FUN_180817cf0(ent +6)` and width ent +0x10. They reach the window through `AddGeometries` as `mcamWireframeGeo` (curve,
    mwColor +16, width +28: **no line style**; mwubvsproxy `MachsimObjectBVListenerSimulationStream.AddGeometries`) and
    `WireframeRendering.Draw` draws them as plain polylines grouped by colour and width while `GetShowWireframeGeometries`.
    So the Simulator's pass draws the visible wireframe entities in their colour and width, dashed styles **solid**, and none
    of: drafting entities, lathe setup boundaries, the Stock Setup display, the grid, the F9 axes, previews, the selection
    overlay, the gnomon (`parts` in `draw_scene`). This also settles the dashes: they are baked for the main view's size
    (core_ui `build_overlay`) and the Simulator never draws dashes, so no layout per viewport is needed.
    `get_wire_on_sim` / `get_wire_level` (FUN_180804460 / FUN_1808044b0 / FUN_180804640) gate something by level: NOT DECODED.
  - **Backplot and the Simulator together:** classic `backplot` @1800f8bb0 (reached from `BackplotSelected` @180352030 through
    `post_FT_command("Mastercam", "backplot")`, mc_verify.c l.102-280) checks only its own running flag (DAT_1808d6a58), not
    Verify: Backplot runs in the main view with the Simulator left open. The reverse is refused (section 2). Ours: both may be
    open; the shared tool globals are synced per view (`vf_sync_tool` before the Simulator's pass, `bp_sync_tool` after it;
    `scene_tool_sim`), and a refused Verify launch leaves the open Simulator as it was (`vf_stop` after the checks).
  - Test step `simview[:PNG]` prints what each view last drew; scene `sim_mainview`.
- The status line under the bar (removed volume, rapid-collision warnings).
- A menu instead of the Backstage page.
- The Qt look (SARibbon Office 2013 theme, QDockWidget tabs).
- The dock width of 300 px.
- The viewport background: our gradient. MW's GL background is NOT DECODED; the WPF grid behind it is #FFF.

Test steps (testhooks.cpp, cui_verify.c):
- `simdump`;
- `simset:ID=V` (a control by its UBVS Id; V empty = press; also `speed=N`, `slider=N`, a VCR tip);
- `simshot:PNG`;
- `vfkey:K`;
- `vfwait`: runs the job to its stop, unpaced;
- `vfmoves`;
- `vfset:NAME=V`;
- `vfbar` (the position bar's intervals and value).

- `simview[:PNG]` (what the main view and the Simulator's viewport last drew; PNG = the main view's image).

Scenes: tools/tests/misc_scenes.txt `sim_window`, `sim_runmodes`, `sim_stops`, `sim_visibility`, `sim_mainview`.

## 7. NOT DECODED / not done
- The ModuleWorks engine: cutting, collision, the true 3D Compare distance (ours: vertical, section 8), precision, chips, clipping, Accurate Zoom, Turbo, True
  Thread, edges. Not to be ported (user brief); ours stands in for cutting.
- Per-op tool / holder encoding passed by MachSim; fixtures.
- The reset step context (4), the rapid rate (Rapid / Total Time), the Options window (options.baml: decodable, not
  ported), the Help page, the Backplot and Simulation modes of the Simulator, the `mastercamsimulatordefaults.x` reader,
  the keymap fallback file.

## 8. Compare (ubvs.dll twStockCompare; ported 2026-10-28)

**Decoded.**
- **Tool window** (mainwindow.baml `twStockCompare`, `IsOpen` False, Background #F0F0F0). Grid rows Auto / Auto / * / Auto:
  - Row 0 (`TopRowButtons`):
    - image StockToLeave16 (tip "Stock to leave") + a DoubleEditBox bound to `StockToLeave`;
    - Refresh (`RefreshCommand`, Refresh16);
    - Show Stock (`ToggleStockVisibilityCommand`, ShowStock16, checked = StockVisibility);
    - Show Model (`ToggleStlCompareVisibilityCommand`, ShowModel16);
    - Compare Options (`ShowStockCompareOptionsCommand`, Options16; label `StockCompareDynamicRangesCommandButton_Label`).
  - Row 1: the target combo (`StockCompareComboBoxSource`, DisplayMemberPath Content).
  - Row 2: the colour grid (`StockCompareColors`): an unlabelled colour column, Start, End; single full-row selection.
  - Row 3: an empty button row.
- **Opening it:** Verify tab > Analyze > Compare (`ShowStockCompareCommand`: ShowStockCompare toggles the tool window).
- **The combo** (MainWindowViewModel):
  - At setup it holds "Browse..." (`CreateBrowse`). "Workpiece" is inserted at 0 and selected when MachSim sent a workpiece
    (`OnSetupCompleted`, `e.WorkpieceSet`).
  - Browse... opens an OpenFileDialog (`Resources.StockCompareBrowseTitle` "Open STL model for the stock comparison", filter
    "STL files(.stl)|*.stl|All Files (*.*)|*.*"). The file is added once, at the end, and selected (`SetStockCompareStl`).
  - Selecting an item sets the target (`OnUpdateStockCompareComboBoxSelectedItem`): the workpiece mesh, or
    `ManagedFactory.CreateMesh(units, file)` moved by the inverse step context. Then NeedRefresh = true.
- **Refresh** (`ApplyRefresh`):
  - Enabled when verification is on, NeedRefresh is set and the item is not Browse.
  - Sets `DeviationOffset` = StockToLeave, updates the colour scheme, and clears NeedRefresh.
  - Editing StockToLeave sets NeedRefresh; so does any band change (`NeedRefreshRequired`).
- **Bands** (`UbvsCustomSettings.StockCompareColors`; the shipped XML holds the same; values in `ToleranceUnit`, Imperial,
  converted by `UpdateUnits`):

  | EndValue | Colour |
  |---|---|
  | -0.04 | DarkRed |
  | -0.02 | Red |
  | -0.01 | Yellow |
  | 0.01 | Green |
  | 0.02 | LightBlue |
  | 0.04 | Blue |
  | INF | DarkBlue |

  - Item k covers (EndValue[k-1], EndValue[k]].
  - The grid lists them last first. A row's Start is the previous item's End ("Min" for the first item), and its End is its
    own ("Max" for the last). Both are read-only at the ends.
  - Editing a value pushes the neighbours to keep the order (`StockCompareGrid.Increase` / `Decrease`).
- **Compare Options** (compare.xaml, title "Compare Options"):
  - "Tolerance:" (DoubleEditBox, Minimum 0, Format G7, Width 125), Help / OK / Cancel (Width 70). Tolerance starts at 0.
  - OK with Tolerance > 0 (`CompareWindowViewModel.ApplyOk`) keeps the band count N. It sets the first N/2 ends to
    -tol·2^(N/2-1-i), the next N - N/2 - 1 to tol·2^j, and the last to +INF. With N = 7 and tol = 0.01 this is the default.
  - The resx also has Steps / Model / Display stock / Display model / Stock to leave labels, which the xaml does not use.
  - Remove Color (`ApplyRemoveStockCompareColor`) only edits the view's collection and has no button in the baml: not ported.

**Ours.**
- **The deviation through the port (mw-engine-36, mw_engine.md 10.bc).** While the ported field holds the stock, Compare is
  ModuleWorks' own: SetTarget (slot 51) builds the field comparer; per nail top P (@1803bffa0) the signed 3D distance to the target
  (CalcDistance @1803bf830: the closest point @1808873a0 over every triangle, + when P is on or above the highest target surface
  under it, - below; at or below the stock bottom none), packed into the nail's +4 word (@18005eb50); the colour = the band of
  (deviation - Stock to leave) (@1801b42d0 type 16). `mw_mesh.c mw_target_build / mw_field_deviations`, `verify.c mw_mesh_out`.
  The previous rule below stays for our engine's columns (a cut that went through our engine).
- **The deviation (our engine's columns).** ModuleWorks' `McamVerification.SetTarget` / `DeviationOffset` were not ported here.
  - Ours is per cell of our height-map: stock top minus (the target's highest triangle at the cell centre (`vf_target_top`) +
    the applied offset).
  - No target under a cell gives +inf.
  - So it is vertical only: hole walls and undercuts are not measured as ModuleWorks would.
- **The Workpiece.** machsim.dll builds it in `mcamMachSimParams::CreateWorkpiece` (@1800c9f10), by `GetWorkpieceDefinition`
  (+0x118, @1800d2830; `DefaultMachSimSettings` @1800cb090 sets it from 0x18132ef74 = 0, a zeroed global no code writes):
  - 0: `GetWorkpieceAllEnts` (@1800d24b0) -> FUN_180832d30, the walk the fixtures use (simulator.md 15.4): every entity of mask 0x110100
    (surfaces, solids, polygonal meshes), not blanked, a solid not a Boolean's tool (FUN_180833710), minus an id list and a level list,
    each meshed by FUN_180831560 at the mesh tolerance (`ComputeMeshTolerance`); with +0x298 clear it is written as an STL instead
    (`WriteSTLFile` @1800dc3f0 -> wr_stl);
  - 1: the selected entities (`GetSelectedWorkpieceParts` -> FUN_180832500 by id; `WriteWorkpice` @1800dcf60);
  - 2: a level (FUN_1808328a0; `WriteSTLFileFromSelectedLayer`); 3: (not read); 4: an STL file (`GetWorkpieceStlFileName`).
  - CreateWorkpiece is Machine Simulation's (`ExtractMeshes` @1800cb990; slot 45 of the mwMachsimObject* vtables, FUN_180146870, is never
    called through +0x168). **Verify / Backplot (SIM-WP1, decoded 2026-12-19, round 6):** the session handler (mwSessionHandler vtable
    0x180ce1788 slot 7 = FUN_180195290, the session's run) calls FUN_1801958d0 -> mwMachsimObjectBVNet slot 122 (+0x3d0) = FUN_1801efb40,
    next to the fixtures' slot 124 (FUN_1801ef5b0):
    - +0x4e8 (BVNet slot 72 reads it) clear: `GetWorkpieceAllEnts(spindle 1, flag 0, tol = +0x2b8 the workpiece tolerance, excluded ids =
      the fixture list when its kind is 2, excluded levels = the fixture list when its kind is 1, no level list)` -> FUN_180832d30 with
      get_ent (type 1 from the stub FUN_180817e10, mask 0x110100) = mccore get_ent_univ @1802c0ee0: a visible level
      (LevelData::isVisible), mask_level 0 or the entity's level, not blanked (`UnBlanking() == sel bit 0x100`), the mask's types; then
      not hidden (FUN_1808336e0: eptr_to_dl +0 == 1 skipped), not a Boolean's tool solid (FUN_180833710); each meshed by FUN_180831560.
    - +0x4e8 set (session start FUN_1801967d0 via BVNet slot 73: the start parameters' flag or the ini value `ForceDumpModeOn`, read
      at 0x1800b0f93): an STL file (+0x4f0) instead - the dump / replay mode, not a user setting.
    - FUN_1801f1290 moves each mesh as the fixtures' (slot 0x270 matrix), FUN_18017cd30 splits them by spindle, and each goes to the
      listener's AddWorkpiece = mwMachsimObjectBVListener slot 31 (+0xf8; mwubvsproxy's vtable slot 31 thunk 0x1804d0cb0 -> method token
      0x60003cf = mwMachsimObjectBVListenerProxy.AddWorkpiece, the 31st of its methods after the destructor) unless its box is degenerate:
      volume (FUN_1801f0a40) and 2 x the faces' area (FUN_1801f0900) both below the STL mesh tolerance (+0x2b0, BVNet slot 44).
    - Managed: SimulationStream.AddWorkpiece -> KinematicTree.AddWorkpiece; MachineSimulationPlayer.TryToSetTargets: Workpieces.Count != 0
      -> SetTargets, IsWorkpieceSet (SetupCompletedEventArgs). Drawn by CNCSimHelper (l.7108-7139) in WorkpieceColor (#BFBFBF), hidden at
      CV_HIDE (the default WorkpieceVis), WorkpieceAlpha (0.5) at CV_TRANSPARENT.
  - Ours (`cui_verify.c vf_wp_build`): built once at the session's start for a mill session; the Workpiece box is live when it is set and
    the Compare item "Workpiece" is that mesh (it was the part's solids plus the solids made here). Solids keep the display's facets (as the
    fixtures), the solids made here are included, surfaces / meshes hidden here (Surf / McMesh .off) are left out. Not done: a turning
    session (its spindle split), the dump mode's STL.
- **The colours.**
  - They show while the window is open, after a Refresh (the applied scheme is kept until the next Refresh).
  - Walls take the high side's colour.
  - The depth tint is off while comparing.
- **Show Model** is greyed: the model is not drawn.
- The colour cell opens a QColorDialog (Actipro's colour editor in Mastercam).
- STL files are read in part units, world coordinates (`cam3d_stl_load`).

**Code.**
- `viewer/verify.c`: `vf_mesh` (per-cell colours, 9 floats per vertex) and `vf_target_top`.
- `viewer/scene.c`: the mesh shader's vertex colour, attribute 2, white for the other meshes.
- `viewer/core_ui/cui_verify.c`: `vf_cmp_*` and the XML keys StockToLeave / ToleranceUnit / StockCompareColors.
- `viewer-qt/src/simwin.cpp`: `buildCompare` / `fillCompare` / `compareOptions`.
- Test steps:
  - `vfcmp:show|hide|refresh|sel=N|stl=PATH|tol=V|opt=V|start=ROW,V|end=ROW,V|dump`;
  - `simset:` with RefreshCommand / ToggleStockVisibilityCommand / ShowStockCompareOptionsCommand / StockToLeave /
    StockCompareComboBox (an index, or a path) / StockCompareColors:ROW,COL.

## 9. The cut colour and Color Loop (decoded 2026-11-14)

The user asked for the cut area in yellow; Mastercam's default cut colour **is** yellow, so this is Mastercam's behaviour, not a
deviation.

**Decoded** (ilspy output in `~/mastercam-re/dotnet/`):
- **The uncut stock** is the verifier's mesh colour, RenderingSettings `StockColor` (#F66D6D):
  `mwsimstreammanager SimStreamAbstractRenderer.UpdateRenderSettings` sets `verifier.MeshColor = paramAdapter.GetStockColor()`.
- **The cut faces** are coloured by the colour scheme `ubvs MainWindowViewModel.UpdateColorScheme` hands to the verifier
  (`SimStreamColorScheme.UpdateVerifierColorScheme` -> the native `mwThreadSafeMachsimVerifier` draw mode + scheme):
  - Compare on (`ShowGouges`, a target selected): draw mode 13 with the StockCompareColors bands (section 8). Wins over the rest.
  - **Color Loop off** (the default, `UbvsCustomSettings.IsColorLoop` false): draw mode 12 with one entry,
    `Scheme[0]`. The Options resx says it outright: `GraphicsOptionsDefaultCutColorTextBlock_Text` "First color used as material
    removal color in verification mode if color loop is disabled."
  - **Color Loop on**, `drawMode` Operation (the default): draw mode 3, operation k -> `Scheme[k % n]`.
  - **Color Loop on**, `drawMode` Toolnumber: draw mode 2, keyed by the operation's tool id -> `Scheme[toolColorIdx % n]`.
    `toolColorIdx` is `ToolpathInfo.ComputeToolColorIndex`: an operation whose tool `IsTheSameTool` as an earlier operation's (the
    first such from 0) takes that one's index, else 1 + the highest index so far. The start value is `NoTool`
    (`?NoTool@VerificationOperation@ModuleWorks@@2HB`, -Module-.cs: data FF FF FF FF = -1), so the first tool gets 0.
- **`Scheme`** (`UbvsCustomSettings` initialiser; the shipped `mastercamsimulatordefaults.x` and the user's
  `MastercamSimulatorDefaults.xml` hold the same, with Aqua for Cyan): Yellow, Blue, DarkMagenta, Green, Pink, Cyan, Orange, Lime,
  Maroon, Navy, Gold, Fuchsia (System.Windows.Media.Colors). **So the default cut colour is Yellow #FFFF00**, not
  MillingFluteColor #DDBB00 (that is the cutter's flute mesh: `RenderableMillingToolFluteMesh`, `WireToolToRenderWire`).
- **The button:** Home > Playback > Color Loop, `ToggleIsColorLoopCommand` (CanExecute `IsStockEnabled`) toggles `IsColorLoop`;
  tip "Changes the color of the cut stock by operation or by tool change. Choose File, Options to set the colors." The setting
  change re-runs UpdateColorScheme (`updateColorSchemeAction`, 250 ms delayed) and the operation slider's colour intervals.
- The position bar's colours (`UpdateOperationSlider` -> `ColorIntervals` of the `GrayOutColorProgressBar`): per operation,
  `Scheme[0]` (loop off), `Scheme[i % n]` (Operation) or `Scheme[max(toolColorIdx, 0) % n]` (Toolnumber).
- NOT DECODED: which faces ModuleWorks counts as "cut" and how it keys them per operation / tool (native mwverifier). The
  Options page that edits Scheme / drawMode (options.baml: Loop by Operation / Tool number, Loop colors) is not ported (section 7).

**Ours** (`viewer/verify.c`, `viewer/core_ui/cui_verify.c`):
- Each height-map cell keeps the verified operation's index of the last cut that lowered it (`VF.cut`, -1 = never cut;
  saved in the backward-seek snapshots). The operation index counts operation changes along the verified motions.
- Cut cells: their top and the inner wall on their low side (the wall the cut exposed: `vf_mesh_ex` wall_low) get the cut colour;
  uncut tops and the stock box's outer sides get StockColor. Compare keeps its rule (walls take the high side).
- `IsTheSameTool` -> the same tool number.
- The depth tint (ours) is no longer applied to the Verify stock: the colours are drawn as Mastercam's.
- **Shading: the user-approved look** (2026-11-14, "brighter, near pure yellow"). ModuleWorks' stock lighting is NOT DECODED:
  the managed code only toggles `glLightModelf(GL_LIGHT_MODEL_TWO_SIDE)` (Rendering.cs, RenderableVerifier.cs,
  RenderableToolPartMesh.cs) and sets the mesh colour (MeshRenderer `glColor4fv(meshFrontDiffuse)`); the lights themselves are set
  natively. Ours (`viewer/scene.c` mesh shader, `tintz` = 1): the height map's tops are drawn unshaded, so cut tops are exactly
  #FFFF00 and uncut tops #F66D6D; walls keep a light headlight shade (0.55 + 0.45 x |n.light|) so the shape reads.
- Read from the XML: `IsColorLoop`, `drawMode`, `Scheme/SchemeColor` (names or #RRGGBB).
- The position bar's colour intervals: ported 2026-12-18 (video c2Yh0e5WCF8; formats/sim_video_compare.md "Fixed"): `vf_bar` (cui_verify.c,
  UpdateOperationSlider) and `SimColorBar` (simwin.cpp, ColorProgressBar + ModuleWorks.Util.ColorConversion for the light shade) under the
  slider; GrayOutPosition (Restrict Drawing) stays null. Step `vfbar`, scene `sim_posbar`. Not ported: the Options page.
- Test steps: `vfcolors` (cells per drawn colour), `simset:ColorLoop=1` / `vfset:IsColorLoop=1`.
- Scenes: tools/tests/misc_scenes.txt `sim_cutcolor`, `sim_colorloop`.

## 10. What Verify refuses or warns about (VFY-1; ours: Mastercam's ModuleWorks engine cuts every operation)

Our engine cannot cut everything that can be selected, so `vf_start` (viewer/core_ui/cui_verify.c) sorts the selected
operations first. An operation that cannot be cut is **left out whole** and named with its reason; the others run.

| left out | found by |
|---|---|
| a lathe operation whose tool shape is not known, with rotary moves or moves outside the lathe's X-Z plane; the ones that move the part, a chuck, the tailstock or the steady rest (opcodes 214-219, records 900-905) | `lv_unsup` (section 14) |
| turning, spindle clamping (232) and spindle move (233) **after** a milling operation | their order in the selection (ours: the milling stock cannot go back to the turning engine) |
| C-axis operations (51-57), wire EDM (op_is_wire 0x1800c76c0), probing (150) | opcode |
| 5-axis moves | any motion with has_ax (g 11, formats/mx_display.md 3) |
| rotary-axis moves | the tool change record's +0x80 rotary code, `mcam_nci_rot_type` (formats/mx_display.md 10) |
| a view that is not decoded | McamNciView.bad |
| no toolpath; a tool without a usable definition | no motions; no diameter |

- A Stock model operation (0x8b: mcverify FUN_180030940 skips it too) and a Manual entry have nothing to cut: no warning.
- Some left out: a **red bar at the top of the Simulator window**, there as long as the window is open (`vf_warning`, QLabel
  `simWarning`): "INCOMPLETE: N of the M selected operations are not cut here - the stock shown is not the finished part" and
  one line per operation. `simdump` prints it ("simulator warning shown").
- All left out: a message with the same lines, and no window.
- Reproduced before the fix (2026-12-10): TUTORIAL #1 TURNING ops 1 + 2 and SWARF 5 AXIS op 1 opened a normal Simulator
  window, "removed 0.00 in3", no word; the two-plane drill part cut 1.28 in3 of nonsense.
- Scenes: misc_scenes.txt `verify_lathe` (section 14), `verify_5ax_refused`, `verify_5ax_mixed`.

## 11. The stock (VFY-1 step 3)

`vf_stock_setup` (viewer/core_ui/cui_verify.c) takes the active machine group's Stock Setup, the source Mastercam passes
(section 2: GetStockSetupValuesInForUBVS):

| shape | built from |
|---|---|
| box, stock plane Top .. Left (views 1-6) | `stock_calc_lines`' 12 lines: exact, along the axes |
| box in Iso, cylinder, solid, STL | the model the main window shades (`stock_model`, the port of CreateShadedStockModel 0x180158770: cylinder facets within gl_tolerance, the solid's or the STL file's triangles in the stock plane) turned into columns (`vf_stock_mesh`: each column's vertical line crosses the mesh in pairs) |
| none set | a box around the toolpaths, **ours**; the status line says "stock: a box around the toolpaths (no Stock Setup)" |

- **Set but not usable** (STL file missing or empty, solid gone, a plane that is not a standard one): a box around
  the toolpaths, and the red bar says so with the reason. Never silently.
- A model that is not closed: the columns with an odd number of crossings are left out and the bar says how much is missing.
- No extents at all: mcverifyres 163 "Unable to estimate stock extents.  Please use Stock Setup."
- **The stock's bottom is the real one now.** Before, a box was stretched down past the deepest cut (the height map needed a
  floor), which also counted the stretched part as removed. Through holes go through, columns may be empty. The box around the
  toolpaths still reaches below the deepest cut (it is an estimate anyway).
  This alone moved the removed volumes of sim_* / verify_end: with only the stretch put back (bottom -25.4 -> -27 and -13 -> -14.5) the old
  numbers return to the last digit (tramming-rod 34408.42 -> 34425.43, BRACKET4 3040.00 -> 3054.25; checked 2026-12-11).
- Reproduced before the fix: a 40 x 30 cylinder was cut as a box around the moves (8965 mm3 removed; the cylinder: 1912.5).
- **Checks:** scenes tools/tests/stockplanes_scenes.txt. `st_verify_cyl` (a 10 x 5 slot beside the axis: by hand 1913.2, measured 1912.5),
  `st_verify_cyl_x` (lying: 3305.8 / 3297.8), `st_verify_stl` (500 / 500.00), `st_verify_solid` (a finished part as its own stock: 0
  removed), `st_verify_iso`, `st_verify_nostock`; volumes of cylinders and a turned box in tools/tests/verify_test.sh.
- A lathe or mill-turn machine group's stock: section 14.
- NOT DECODED: which group's stock Mastercam takes when the operations are in another group than the active one.

## 12. Tool collisions (VFY-1 step 4)

Mastercam (managed code; the geometry test itself is ModuleWorks):

| rule | source |
|---|---|
| menu Milling Holder / Shank / Shoulder / Cutting Length = VerifySettings TurningHolder / Arbor / Shaft / FluteCollCheck | ubvs MainWindowViewModel l.2507-2694 |
| defaults: Holder on, Shank off, Shoulder off, Cutting Length on | SimulationSettings.SetDefaults l.775-833 |
| Cutting Length means: the cutter in material on a **rapid** (the flute has isCollisionChecked false and only its rapid report is switched) | McamSimStreamParameterAdapter.GetToolbehaviour l.475, McamVerification.SetToolBehavior l.14139 |
| the names in the report; "Holder - In-Progress-Stock" | VerificationHelper_CollisionReported l.878-915 |
| rows are ranges of moves, "From - To" | CollisionSummary.StoreCollision l.414 |
| double click: go to the move before From | MainWindow.ApplyRunToSelectedCollision l.5786 |
| the Collision stop | MachineSimulationPlayer l.1202 / 1253 / 1509 |
| tolerances CollisionTolerance 0.006 in, HolderCollisionTolerance 0: what ModuleWorks does with them | NOT DECODED; ours reports any overlap above cell / 1000 |
| "The collision displays in red": the shade | NOT DECODED; ours #FF0000 |

**Ours.** `stamp_hits` (verify.c) tests each checked section against the columns along the move. Shoulder: flute length to shoulder
length; shank: up to the overall length (made one cell thinner, so that it does not hit its own hole's wall); holder: its
outline on top of the overall length, where Backplot draws it. The colliding part also cuts (the *Cut settings are all True).
- The cells touched are shown in the collision colour. The holder is drawn in MillingHolderColor.
- A changed check re-cuts the run so far, so that the list is complete. Mastercam applies it only to the moves that follow: an **approved
  deviation** (VFY-2, the user, 2026-12-11: keep ours).
- **What is not checked is said** in an amber bar (`vf_notes`): tools without holder data, Holder switched off, Shank / Shoulder on
  for a tool without lengths, tools cut as a plain cylinder because their shape is not known.
- Turning Holder / Insert: section 14. Not live: Material Cutting, collisions with fixtures, tool against the finished part.
- **Checks:** tools/tests/verify_test.sh (holder 1 mm and 0.1 mm in: found; touching, 0.1 mm above, 0.5 mm beside: not; the same
  in the Front plane; shank; rapid). Scenes `verify_holder_crash`, `verify_holder_miss`, `verify_holder_unknown`,
  `verify_stop_collision`. Breaking the rule turns the unit test red: never hitting 9 lines, hitting 1 mm early 3, shank not thinned 2.

## 13. The engine's stock: columns of intervals; tilted tool planes (VFY-1 step 2; ours)

**Why not the height map any more.** One height per XY cell cannot hold a hole in a side wall, a T slot or a stock with air in
it. Choices looked at (2026-12-10), for the grid in use (stock diagonal / 400, at most about 80 000 columns):

| | memory | time | undercuts, side cuts | Top-plane numbers |
|---|---|---|---|---|
| height map (before) | 12 B / column | 1 | no | exact in Z |
| **columns of Z intervals** (chosen) | 48 B / column, + 24 B per extra interval | 0.3 - 0.7 (below) | yes | the same, to the last digit |
| tri-dexel (the same in X, Y and Z) | x 3 | x 3 | yes, sharp side walls too | same |
| voxels / distance field | 400^3 x 1..4 B = 64..256 MB | x 100 | yes | Z rounded to a voxel |

So each column (`VfCol`) is a list of [lo, hi] intervals, bottom to top, each end with the key of the operation that cut it.
Z stays exact. XY resolves to one cell: a side cut's floor, and any vertical wall, is right within half a cell (0.3% of the
stock's diagonal / 2; a 5 mm deep side slot in a 100 x 50 part measured 5.03). That is the price of not going to tri-dexel.

- **Top plane:** the tool's lower surface (zsurf) upward without end, as before. An undercut tool (T slot, dovetail, lollipop,
  a neck thinner than the cutter) removes the heights its outline fills at that radius; the interval that reaches the top of the
  tool still goes on upward.
- **A tilted plane** (`NcFrame`, `nc_motions_fr` in viewer/nc_post.c): the motion is turned into the world, the tool stands along
  the plane's Z. Where a vertical line crosses the tool depends only on its XY offset from the tip, so one table per (tool, axis)
  holds the Z intervals at offsets of 1/3 cell (`stamp_make`: each outline line revolved is a cone, the crossings are a quadratic).
  Cutting looks up the nearest offset.
- **Which frame:** a stored operation's moves are in the NCI's tool plane: the 1013 / 1014 view (formats/mx_display.md 7, world =
  view_to_world(p + origin)). An operation made here: its Tplane (`cam_plane_matrix`, torg), asked for as tool-plane events.
  Motions of different planes are not joined by a line (mx_display.md 7.1).
- The drawn tool is turned with the plane (viewer/scene.c bp_tool_m). Tool Tip Position, Min / Max and the
  X / Y / Z Change stops use world values.
- **Compare** looks at the top of each column only (section 8: vertical distance): it does not see undercuts or side walls.

**Measured** (cam_cli vsim, removed volume identical to the height map's on every part without an undercut tool):
tramming-rod 35862.11, buckle-v12 15997.93, NAKTO 20005.28 mm3. BRACKET4: 9067 before, 8700 now: its two Thread Mill operations
(op for op the rest is identical) - the height map cleared everything over the cutter's widest point.
Whole run, before -> now: tramming-rod 0.11 -> 0.08 s, BRACKET4 1.03 -> 0.34 s, buckle-v12 0.31 -> 0.15 s, NAKTO 0.20 -> 0.10 s; peak
memory 33 -> 31, 42 -> 38, 41 -> 38, 38 -> 35 MB (the columns are small beside the part).

**Check:** `tools/tests/verify_test.sh` (no GUI): volumes worked out by hand - Top slots, drill, side slots and holes (Front, Right,
Bottom), a 45 degree plunge (pi r^2 x axis length), T slot, lollipop, several planes in one run, snapshot / reset, the mesh's own
volume by the divergence theorem (closed, faces outward). Scenes `verify_side_plane` (10 x 15 x 100 slot: 15000 mm3),
`verify_planes` (+ a Top pocket), `verify_tilted_stored` (AEROSPACE, view 25).

**Backplot** shows these operations through the same planes since 2026-12-11: formats/backplot.md 16.
## 14. Turning (2026-12-17)

Verify cuts lathe operations from their toolpaths (stored or made here). **The material removal is ours**; what is cut from what, the shapes of the tools,
the fixtures, the colours and what the part handling steps do are Mastercam's.

| file | what |
|---|---|
| viewer/turnsim.c (ours) | the stock as a profile in the Z-X half plane: slabs along Z, each a list of [inner, outer] radius with straight sides. A convex polygon is taken away exactly (faces that cross a cut split the slab). Volumes by cone frustums |
| viewer/lathe_simtool.c | insert and holder outline of the op's stored tool (lathe_toolgeo.c `LtgIn.more`), the components an op sees (GetPrvOpBdrys) |
| viewer/lathe_thdsim.c | thread records 200 / 201 as passes: CSimulateThread::MakeThreadPoints 0x180259d90 |
| viewer/lathe_verify.c | the run: stock per spindle, cuts, clamp / move records, cutoff, what is drawn |
| viewer/core_ui/cui_verify.c | the window's model: turning first, then the milling engine |

### 14.1 Decoded (mcverify.dll, ubvs.dll, mwsimstreammanager.dll)
- **Stock and fixtures:** components 0..5 (left / right stock, left / right chuck, tailstock, steady rest) as the first selected operation sees them
  (FUN_18000f460, FUN_180007600 -> LATHEPROJECTCLASS::GetPrvOpBdrys), turned around the axis (FUN_180008370). Palette colours chuck 109, tailstock 178,
  steady rest 40. At the start each chuck holds its own stock, closed (FUN_18000fda0).
- **No lathe stock:** a cylinder along the axis around the toolpaths, diameter = twice the greatest radius (FUN_180029e80, FUN_180028e40).
  Which moves count is ours (the feeds). The red bar says so.
- **The insert and the holder both cut** (LatheFluteCut / LatheHolderCut, SetDefaults l.795-803); the holder is checked against the stock
  (LatheHolderCollCheck), the insert only on a rapid (LatheFluteCollCheck): GetToolbehaviour l.474. Both on by default. They are the menu's Turning Holder
  and Insert. Tool colours LatheInserterColor #DDBB00, LatheHolderColor #336699.
- **Part handling** (dispatch FUN_18000fff0): 922 Spindle Clamping (FUN_180010900: close / open, eject the stock, take over the stock), 923 Spindle Move
  (FUN_180010af0: the chuck, and what it holds while it is closed, move by +0x38, **only in modes 0 and 2**: it returns when (+0x1a & 0xfffd) != 0, so the
  approaches 3 and 4 move nothing, though the toolpath side FUN_1802114f0 moves the chuck there; decision LV-2); 924 Sync, 925, 926 Turret Park do nothing (FUN_180010d20 / d30 / d40).
- **Cutoff** (opcode 67, at its end) with op +0xb80 = 1: the pieces that touch no fixture's bounding box go, tolerance half of d = the stock's greatest side / 50
  (FUN_180024f00 -> FUN_180038e40; VerificationHelper.cs l.476-640). A chuck counts only while it is closed.
- **Cutoff with +0xb80 = 2 (the part goes to the other spindle): nothing** (FUN_180024f00 is true for 1 alone, and it is the one test before the only call of
  FUN_180038e40: exports.c l.4071). Both pieces stay one stock; a chuck that holds it moves both (decision LV-3). The toolpath side does hand the piece over
  (+0xb40 / +0xb44 of the op and the next ones), so the operations after it are out of step with the picture, see 14.6.
- **Threads:** one turn per lead (FUN_18002bd50).

### 14.2 Ours
- Chords within 0.001 mm / 0.00004 in; a contact below 0.0025 mm / 0.0001 in is no collision.
- **Threads are cut as rings one lead apart**, not as a helix (an amber line says so). At one angle of the part the profile is the real one.
- A cutoff where no chuck, tailstock or steady rest is there: both pieces stay and an amber line says so. Mastercam calls DeleteChunksNotTouching there too, with
  an empty list (VerificationHelper.cs l.629); the managed wrapper (McamVerification.cs l.8890) hands it as it is to ModuleWorks' native verifier. What that does
  with it is NOT DECODED (third-party engine, not to be decompiled).
- **Milling after turning:** the first milling motion turns the stock as it is then into the columns of section 13 (the turned faces keep their cut colours).
  A round side then shows the grid's steps. The grid has about 80000 columns whatever the bar's proportions (a square box: section 13's diagonal / 400). Turning after milling is refused (section 10).
- **Operations made or regenerated here:** their entry in the operation list has no record. Verify and Backplot take the tool, the tool plane and the feeds from
  the record the toolpath was computed from (`CamOp.lrec`). Their moves are the NCI's points (x = lathe Z, y = lathe X); the tool plane's rows 2 and 0
  turn them into the world (a lower turret's lathe X is -Y). Before, such a groove was shown on the other side and its feeds per revolution as rapids.
- The tool is a plate of our own thickness (only its outline is decoded); a drill is drawn round.
- Compare while turning: a grid made for the display.

### 14.3 The moves (viewer/nc_post.c, also Backplot)
- In a lathe operation's NCI the record tells rapid (0) from feed (1). A feed below 0 is per revolution. Before, the sign of the feed decided: rapids were shown
  as feeds and feeds as rapids. The tool change record 1002 has its own offsets there (speed +0x40, feed +0x48, first point +0x58; formats/lathe_nci_records.md 2.2).
- Feeds per revolution are turned into feeds per minute; at a constant surface speed from the mean radius of the move. The machine's greatest rpm is
  not looked at (ours), so Feed Time is too short near the centre.
- Posting lathe operations stays refused (decision P4).

### 14.4 Checks
- `tools/tests/turnsim_test.sh`: face, OD turn, taper, groove, cutoff, nose radius, L-shaped holder, a thread with finished crests, the mesh; against volumes worked out
  by hand, each at Z above and below 0, under the sanitizers. A tool 1 % too small fails it.
- `tools/tests/lathe_verify_test.sh`: the stored toolpaths of five parts. After each operation our stock against **the stock Mastercam stored for that
  operation**: TUTORIAL #1 and lathe.mcam_8 within 0.00004 in, millturn.mcam_8 within 0.0012 in. tien.mcam finished: every step, groove and thread crest on
  its drawing. Inserts moved out by 0.02 in / 0.5 mm fail it.
- The same suite checks TUTORIAL #1's pick-off op by op: where the stock and the chucks are, the number of pieces, the last op's hits (14.6).
- tien.mcam's stored stocks are not compared whole. Its canned roughs (opcode 202) differ by 0.14 mm at the fillets: that is
  Mastercam's stored stock, not the toolpath. Mastercam's own stock engine (BOUNDARYCLASS::ArcStretch + DiffB1B2, ported in lathe_bdry.c), run on the same
  moves, gives exactly its stored stock; its sweep of the insert along an arc leaves 0.14 mm more at the ends of a fillet than the insert really does. After the thread (op 16)
  Mastercam stored only six grooves, at z -43, -41, -39, -37 and -30, -28; ours has all of them. Root radius (16.6675) and lead (2) are the same, and the
  root is checked.
- Scenes: misc_scenes.txt `verify_lathe`, `verify_lathe_tut`, `verify_millturn`, `verify_lathe_cutoff`, `verify_lathe_regen`, `verify_lathe_new`, `verify_mill_after_turn`.

### 14.5 Not done
Records 900-905 (part / chuck / tailstock / steady rest moves: no sample part); collisions with the chucks, tailstock and steady rest (shown only); C-axis
operations 51-57; grooving inserts G R P V p u, grooving holders I / F, general holders a / b / X, custom tools.

### 14.6 What that does to TUTORIAL #1 (decisions LV-2, LV-3)
| op | Verify shows |
|---|---|
| 9, 10 Spindle Move (modes 3, 4) | nothing moves. The right chuck stays at its home, away from the bar |
| 11 Spindle Clamping, take over | the right chuck holds the bar without touching it |
| 13 Spindle Move (pull, mode 0) | bar and right chuck move by 4.95 |
| 16 Cutoff | the groove is cut through; one stock, two pieces |
| 18 Spindle Move (clearance, mode 2) | both pieces move by 22.8167 with the right chuck: the bar leaves the left chuck (which is closed) |
| 21 Lathe Face on the right spindle | the part is faced where it should be, but the bar is 0.125 in beside it: insert and holder cut 5.30 in3 off the bar's end, one rapid hit, holder collisions |

Where the right chuck is at the end: 27.7667 from its home (the approaches' -27.7667 are missing). No operation is refused.

## 15. Backplot/Verify Options and the fixtures (SIM-OPT1, SIM-FIX1; 2026-12-18)

Toolbar 800 button 33521 "Backplot/Verify Options" -> `OMUBVSOptions` (opman_toolbar.c case 0x82f1) -> mccore `RunUBVSOptionsDlg` @180a1e2f0.
Ported in `viewer/core_ui/cui_vfopts.c` (state, rules, storage) and `viewer-qt/src/vfoptsdlg.cpp` (the dialog). Decompiles:
`~/mastercam-re/work/sim_decomp/ubvsopt/` (mccore_ubvsopt_all.c, mccore_fixt.c, mccore_stockcalc.c, mcverify_opts.c, mcverify_fixmesh.c, ms_move.c).

### 15.1 The sheet
Dialog 10455 (388 x 387): property sheet UBVSOptionsSheet at +0x1550 in the frame static 10583 (OnInit FUN_180a1e0c0), OK FUN_180a1e280 (each page's
vtbl+0x308 OK, then UIDialog::OnOK), Help not ported. Message map 0x180e43d80. The pages' own OK / Cancel / Help (1 / 2 / 9) are not shown.

### 15.2 Stock page (UBVSOptionsStock, dialog 25615)
- Radios (DDX_Radio 0x1f6 -> +0x4e0): Stock Setup 502, Box 2253, Cylinder 2255, Solid 256, File 2678, Stock model 482. +0x4e0 = (+0xa224 "use Stock
  Setup") ? 0 : shape + 1, shape +0x4e4: 0 box, 1 cylinder, 2 solid, 3 file, 4 stock model.
- Edits (DDX FUN_180a1e770, MCReal value at +0xc00): min / max / margin X 372 / 322 / 380, Y 323 / 374 / 406, Z 376 / 378 / 407 (the box +-1e38, the
  margins 0..1e38), diameter 511 (0..1e38), tolerances curve 230, STL 232, workpiece 235. Cylinder axis 2257-2259 (DDX_Radio 0x8d1), Center on axis 512,
  solid button 255 (bitmap 0xe74), file 509 + Browse 510, stock-model combo 480, Cutter comp in control 10454 (`verify_cc_in_control`).
- Init FUN_180a20b10: the stored values (the +-1e38 "not set" become 0); the tolerances of the part's unit clamped (out of range -> the top of the range):
  inch curve [5e-6, 0.008], STL [1e-4, 0.1], workpiece [2e-5, 0.02]; metric [1e-4, 0.2], [0.0025, 2.5], [5e-4, 0.5]. Radio 0 or values saved for
  another part (FUN_180a20a20: "MCX file name" != geo_filename) -> the Stock Setup's values (FUN_180a21220 = GetStockSetupValuesInForUBVS(.., 1)).
- Enable FUN_180a1f750 + FUN_180a205c0: Stock Setup: everything off; Box: the edits, statics 513-518, Scan / Use Stock Setup values / Pick; Cylinder: those
  plus axis, diameter, centre, and only the edits of the axis' row; Solid: 255; File: 509 / 510; Stock model: combo 480. No stock-model operation: radio
  482 and combo 480 off. (The Mill-Turn branch, FromMCExtensions: no such machine here.)
- Buttons: Scan toolpath(s) = CalculateStockBoundariesFromNCIData (get_bnci_extents; ours: the end points of every op's motions in the world - the stock WCS
  when the WCS is not Top is NOT DECODED here), Use Stock Setup values = CalculateStockBoundariesFromJobSetup (the Stock Setup's box), Pick stock corners =
  CalculateStockBoundariesFrom2Points (two points, min / max sorted). The cylinder variants give the diameter from the box across the axis (X: max(dY, dZ) ..).
- OK FUN_180a21460: the values -> verifyVars, "MCX file name" = the part, cutter comp, the tolerances of the unit; WriteVerifyVarsToRegistry,
  SetUseVerifyRegistryValuesFlag(1), SetMachineGroupEntIDNWithRegistryValues(0).
- **Storage (ours, the BPT2-1 precedent):** `verify.conf` in our config folder, one `Configurations\Variables\Verify\<value name>=<value>` line per
  registry value of FUN_18002f750 ("Initial stock source", "Stock shape", "Stock solid IDN", "Stock model IDN", "Cylinder axis", "Cylinder diameter",
  "Cylinder centered", "Stock min X" .. "Margin Z", "STL file name", "MCX file name", the six tolerances, "Use values from options dialog"). Defaults
  FUN_18002f650: source 1, ids -1, shape 0, centred, tolerances 0.001 / 0.025, 0.001 / 0.025, 0.002 / 0.05.

### 15.3 What Verify does with them (mcverify FUN_1800260a0, FUN_18002de40, FUN_180031bc0, FUN_18002aca0)
- FUN_18002de40: used when the key reads, "MCX file name" equals geo_filename and the saved machine group is 0 or the active one; else the flag is cleared.
- Source 2 (Options): Box = min / max as they are. **The margins are not applied:** FUN_180031bc0 reads them into +0x590.. and later overwrites them from its
  third argument (0x180060690 +0x60..), whose writers are NOT DECODED. Cylinder: diameter, axis, centred; ours: the axis through the box's centre of the
  other two coordinates (0 when centred: GetStockSetupValuesInForUBVS's mapping). **Facets (decoded 2026-12-19, replaces the 64 sides of round 2):**
  mcverify FUN_18003dad0 hands the cylinder (origin, axis, length, radius ID / OD; log text FUN_180037a40) to the listener's stock interface
  (machsim object +0x30, vtable 0x180ce2070, slot +0x10 = FUN_1801985c0) -> FUN_1801a2020 -> FUN_1801a25a0 (OD and length >= 0.001, else an error)
  -> FUN_180191730: the (r, z) profile [ID,0] (OD,0) (OD,len) [ID,len] revolved in steps of 360 / n degrees, n = FUN_1803bcf30(tol): R = the largest
  radius, a = 2 acos(1 - tol / R) (FUN_18042c5e0, tol / R clamped to 0..1, a >= 1e-12), n = max(10, (int)(2 pi / a) * 5), then (int)(2 pi R / tol)
  when smaller and > 0, at most 360; 10 when R <= tol. tol = the project's +0x2b0 (FUN_1801f0820 -> FUN_1800983b0), set by FUN_1801f1540 from the
  reset session's STL mesh tolerance (machsim FUN_180195bd0: xmm2 = struct +0x18; mcverify FUN_18003aea0 <- FUN_180022ac0: +0x798 + metric * 8 =
  "Tolerance - STL mesh"). `cui_vfopts.c vfo_rev_segments`. E.g. R 1 in, tol 0.001: n = 350. **The cylinder to machsim (decoded 2026-12-21,
  mw-engine-35):** FUN_180029e80 (shape 1): with "centred" (+0xc6) the box's other two coordinates become -1 .. 1; FUN_180028420: both
  ends at the centre of the other two coordinates (the axis coordinate min / max kept), a diameter (+0x470) of 0 -> twice the corner's
  distance from the axis; a diameter < nc_tol -> nc_tol; FUN_18003dad0(base = min, direction = (max - min) / |max - min|, length
  |max - min|, inner 0, radius = diameter * 0.5). machsim's mesh (mw_engine.md 10.ba) goes to the engine as floats: FUN_18024ebf0 ->
  FUN_18017a420 -> FUN_18017b240 -> FUN_180178a80 (cvtpd2ps per coordinate and normal component = a C cast; FUN_180387840 drops a mesh
  with no triangle of half cross product > 1e-6). Ported: `cui_vfopts.c vfo_cyl_stock` for Options and for Stock Setup (a Top stock
  plane: GetStockSetupValuesInForUBVS's box = origin .. origin + length along the axis, +- diameter / 2 across), the port's field from
  it (verify.h `mw_mesh_mc`). Every stock plane the same way (mw-engine-36): GetStockSetupValuesInForUBVS never rotates the origin or the
  axis by the stock view, so a non-Top stock plane's cylinder reaches Verify unrotated, as in Mastercam (the main window draws it rotated).
  **Solid (MW-SOLID, user decision 2026-12-21):** FUN_180029bc0 -> FUN_18002e400 / FUN_18002e260: wr_stl(tol = 0.001 in / 0.02 mm, at
  least nc_tol, %TEMP%\STL_stock_for_<part>.stl, the solid's idn, ..) -> sld_to_stl -> Parasolid PK_TOPOL_render_facet with mcgeomsld
  FUN_180052730's options (chord / plane tolerance = tol, chord angle pi / 2, plane angle 1.0 rad, max facet width / chord 1000 m,
  triangles), then FUN_18003e050 hands machsim the file. Ours: OCCT BRepMesh at those tolerances (`occt_mesh_xt_stock`, edges Deflection /
  Angle = chord tol / angle, faces DeflectionInterior / AngleInterior = plane tol / angle) - **an approved approximation of Parasolid's
  faceting, not Mastercam's triangles** - through the ported engine (`vfo_solid_stock_tris`; a solid OCCT cannot mesh whole keeps the
  display's facets and our engine). File: the STL.
  Stock model: **ours** - the stock model's initial stock (cui_stockmodel.c smop_stock) cut by its source operations with our Verify engine
  (`vf_precut`, the faces keep the stock colour), then the selected operations; an amber line says so. Mastercam reads its stock model engine's result.
- The tolerances and Cutter comp in control are stored and shown; our engine does not use them (its resolution is its own, section 13).
- FUN_180031bc0 also overwrites the solid / stock-model IDN (+0x480 / +0x484) from 0x180060690 +0x24 / +0x28 and limits shape 3 by FUN_180018cf0 /
  GetProdEnableBits: NOT DECODED; ours uses the stored ones.

### 15.4 Fixtures page (UBVSOptionsFixtures, dialog 25616) and FixtureEnt
- Controls: Fixtures check 10597 (+0x4e0), radios Levels 10593 / Solids 10585 / File 10587 (+0x4e4 0/1/2), list view 10595 (grid lines, check boxes;
  "Number", "Name": every level of the level table sorted by number), solids button 10586, file 10588 + Browse 10589. Enable FUN_180a21fe0.
- Init FUN_180a221d0 = FindDatabaseFixtureEntities (mcverify @18002e5d0): kind 1 -> levels, 2 -> entity ids, 3 -> file, kind 4's +0x30 = on.
- Solids... (FUN_180a21d10 -> FUN_1803606e0): select_ents, mask 0x110100 (surfaces, solids, meshes), prompt "Select surfaces, solids or polygonal meshes";
  unless cancelled SaveSelectedFixturesToDB FUN_180360260 at once: a kind-2 entity per selected entity, the ones no longer selected deleted. Ours: click
  toggles a surface / mesh / part solid, Enter ends, Esc cancels; the selection is not highlighted (ours).
- OK FUN_180a22700: on / off changed -> the kind-4 entity (FUN_180360a80); Levels: kinds 1-3 deleted, one kind 1 per checked row; Solids: kinds 1 and 3
  deleted; File: kinds 1-3 deleted, a kind 3 when the file exists (FUN_180360190).
- **FixtureEnt** (ClassEnt, ASSOC class 0x4000 sub 0x29, object 0x38): +0x1c kind, +0x20 level, +0x24 entity IDN, +0x28 CString file, +0x30 enabled
  (default 1). Serialize @18035f430: WriteClass ("FixtureEnt", schema 2), i32 kind, i32 level, i32 id, CString, u8 enabled; load: schema 0 = the three
  ints, 1 + the file, 2 + enabled. Read in mcam_load.c (`mcam_fixture_parse`). **Not written (SIM-FIX2, 2026-12-19):** no part written by Mastercam
  with a FixtureEnt was available (none of local/test-parts has one), so the save keeps the part's own FixtureEnt records as read and writes none
  (`mcam_saveops.c FIX_WRITE 0`; the writer stays in the code, off); the fixtures set here live for the session, and the save's message says
  so. Switch it on when a Mastercam-saved part with fixtures confirms the record.
- **How a fixture becomes meshes (SIM-FIX3, decoded 2026-12-19):** FUN_18003f070's virtual call is the machsim listener (SetPtrToModuleWorksListenerFunc
  <- machsim m_getListenerPtr; object FUN_18018ee20, vtable 0x180cdf388; +0x10 -> FUN_180193770 object, vtable 0x180ce0dd8, +0x10 -> FUN_180193320
  object, vtable 0x180ce08a8, slot 0 = +0x18 = the fixture interface FUN_1800afb40, vtable 0x180cbd050, slot 0 = FUN_1800b0060): it only keeps
  kind + list + file in the project settings (+0x238 of FUN_1801f4ce0). FUN_1801ef5b0 makes the meshes: kind 1 FUN_180832fc0 -> FUN_180832d30 walks the
  database (get_raw_ent, mask 0x110100 = surfaces, solids, polygonal meshes), skips blanked entities (sel bit 0x100), keeps those whose level is in the
  list, drops a solid with SOLID_ID +0x70 bit 4 (FUN_180833710: a Boolean's tool solid / rolled back), and tessellates each (FUN_180831560: solid
  FUN_180831c00, mesh FUN_180831a00, surface FUN_180831e00) at the settings' +0x2b8 = the reset session's workpiece tolerance; kind 2 FUN_180832500
  the same mask by entity id, not blanked; kind 3 FUN_180832c10 the STL. Ours (`vf_fix_build`): the same choice of entities; a blanked solid is
  skipped too since 2026-12-19 (the loader keeps the SOLID_ID record's sel word +0x04 - the entity header every record shares, as the surfaces'
  and meshes' - `McSolid.blanked`). Since round 5 (2026-12-19) a blanked solid is not drawn or picked in the main view either: draw_ent
  (mastercam.dll 0x1803312e0, decomp/surfdraw/drawent.c l.52-54) tests `UnBlanking() != !(sel & 0x100)` before its solid branch (type 0x10000 ->
  sld_draw_solid), as for the wireframe, surfaces and meshes (scene.c `solid_hidden`: draw, highlight, face / edge picks, the hidden-point test;
  UnBlank's selection inverts it while it runs, cui_delhome.c ub_swap). Blank / Unblank of a solid itself is still not ported.
- **The mesher (SIM-MESH1, decoded 2026-12-19):** FUN_180831560(mesh, ent, tol) branches on the entity: a solid (FUN_180833c40) -> FUN_180831c00, a
  polygonal mesh (FUN_180833c30) -> FUN_180831a00, else a surface -> FUN_180831e00.
  - Solid and mesh: FUN_180832430(ent +0x34 idn, tol) -> FUN_180833730 builds a temp file name and calls mccore
    `wr_stl(tol, file, name, idn, 0 = binary, 1 = quiet, 0 = no view, 1, 0)` (import 0x180ca09a0, call at 0x18083399a), then FUN_180832c10 reads that
    STL back (the kind-3 reader). In wr_stl (decomp/interfacial/mccore_wr_stl.c) the filter idn takes the one entity; a solid goes to sld_to_stl
    (mcgeomsld ps_stl_output -> Parasolid PK_TOPOL_render_facet at tol): the Parasolid kernel, **not portable** - ours keeps the display's facets
    and the amber note says so per solid. A polygonal mesh goes to copyPmeshToStlFile (mccore @1806cfbd0 -> 0x1806cf480): each polygon of
    MCLoadSTLMesh::GetSTLPoly, as floats, the tolerance unused - ours: the mesh's own triangles (the same).
  - Surface: init_poly_space, `generate_surf_triangles(ent, tol, &idx, &pts)` (mccore @1806fbc60 = make_surf_polygons(1, 0, ent, tol, 0, 0, ..)
    @1806fbda0, 0 triangles when it reports a failure), free_poly_space; FUN_180830f10 makes the mesh from the index triples. Ours: plm_mesh
    (mcpartline_mesh.c, the make_surf_polygons port, oracle-checked by tools/tests/ifk_surfpoly_oracle.sh) for untrimmed NURBS surfaces and
    trimmed surfaces on a NURBS base; another surface kind keeps the display's facets, counted in the amber note.
  - tol = the reset session's workpiece tolerance ("Tolerance - workpiece" of the job's units, `vfo_workpiece_tol`). The mesh is cached
    (`vf_fix_build`) until the fixture list, the tolerance or the part changes. Script step `vffixdump` (tests).
- **Drawing (decoded 2026-12-19):** FixtureRendering.cs draws each fixture node through RenderableMesh.Draw: alpha = GetAlpha() = FixtureVisAlpha only
  while the visibility is CV_TRANSPARENT, else 1; CV_TRANSPARENT items go to the transparent list drawn after the rest (RenderingComponent.RenderItem).
  The ribbon's Fixtures box is three-state (mainwindow.baml IsThreeState="True", bound to FixtureVisibility bool?: MainWindowViewModel.ConvertVisibility
  true = CV_SHOW, null = CV_TRANSPARENT, false = CV_HIDE; a click cycles on -> translucent -> off, WPF ToggleButton.OnToggle). The shipped default is
  CV_SHOW, so a fixture is **opaque** by default; the middle state draws it at FixtureVisAlpha 0.5. Ours: `vf_set.fixture_vis` 0 / 1 / 2 (FixtureVis
  CV_TRANSPARENT read from the defaults file), the fixtures go last in the verify mesh and `scene_set_verify_alpha` draws them blended without depth
  writes after the opaque part; the lathe chucks / tailstock / steady rest (AddFixture) too. Hiding the stock no longer hides the fixtures.
- **Tool / Workpiece / Stock / Initial Stock (SIM-VIS1, 2026-12-19):** three-state as Fixtures (mainwindow.xaml l.210-215 IsThreeState, their
  ScreenTipDescription texts from UbvsResources.MainWindowXaml.resx; ToolVisibility / StockVisibility / InitialStockVisibility / WorkpieceVisibility
  -> RenderingSettings Tool / StockVis / InitialStockVis / WorkpieceVis through ConvertVisibility). Alphas (SimulationSettings.SetDefaults
  l.1067-1088, all 0.5): MillingToolAlpha (RenderableMillingToolPartMesh.GetAlpha, WireToolToRenderHolder), LatheToolAlpha
  (RenderableLatheToolPartMesh), StockAlpha (SimStreamAbstractRenderer.UpdateRenderSettings: the verifier's mesh colour alpha only at
  CV_TRANSPARENT), InitialStockAlpha / WorkpieceAlpha (RenderableKinematicNode). Ours: the stock, the initial stock, the lathe tool and the
  fixtures are ranges of the verify mesh, each translucent at its own alpha (`scene_set_verify_alpha(first, n, alpha)`, drawn after the opaque
  items with the milling tool when that is translucent: the transparent list). Initial Stock: the IsStock kinematic node (KinematicTree.AddStock's
  mesh = the stock before cutting) in InitialStockColor Goldenrod; ours meshes our engine's stock at the start once (after a stock model's
  precut). Its box has no IsEnabled binding: live now. Workpiece (IsEnabled = IsWorkpieceSet) is live since round 6 (section 8 "The
  Workpiece"; WorkpieceColor #BFBFBF, WorkpieceAlpha), three-state. The Compare window's Show Stock (ApplyToggleStockVisibility: a value -> its negation,
  translucent -> off) was already so.

### 15.5 Check against fixture (SIM-FIX1): decoded only up to ModuleWorks
UbvsCustomSettings.MwSimCollCheckAgainstFixture (Simulator Options window). CollisionCheckerHelper.Init adds every kinematic node mesh that is not stock
or workpiece to McamCollisionChecker; pairs tool / holder vs fixture, checked in MoveToPosition (Move +96 flag), between moves, tolerance
GetCollisionTolerance. The intersection itself is native ModuleWorks (McamCollisionChecker): NOT DECODED, so not ported, and no check of ours (SIM-FIX1).

### 15.6 Rapid / total time (SIM-TIME1)
- Backplot Info (4602 / 4603): RapidMoveTime @1800ffc80 per op from its machine group's machine: axis n's MaxFeedrate (LinAxComp UParams +0x1a0 inch /
  +0x1a8 mm, the type-4 component whose MachineAxis +0x198 is n or n+6), machine Type (body +0), control `nc_path_linear_ctrl` first short
  (ctl_prm.linear0[Type == 2]) - `lathe_axis.c la_rapid_rates`, `cui_backplot.c bp_machine_fill`. An op whose machine has no such component, or a part
  without the control page: the times stay blank (`bp_rate_why`).
  On the test parts (generic mill machines) the rapids come out at about 12 500 mm/min = 500 in/min, the rate the video's Move List shows
  for its rapids (23:45). Goldens bp_info_tab, w_bp_tab, bp_tilted_* re-blessed for the new Rapid / Total values.
- `avg_tool_change` (mccore ?avg_tool_change@@3NA, RVA 0x142bb28) lies past .data's raw size: a zero-filled BSS double. No writer in the install: mccore's
  only RIP references are the two reads in FUN_18038f370, the importers backplotbnci (FUN_67dbb350) and mcpost (0x180006688) only read it. So a tool
  change adds 0.
- Simulator Move List Rapid / Total Time (SIM-TIME2, decoded 2026-12-19): ToolpathInfo.cs adds, per move, its geometry's length /
  EnrichedMove::GetFeedRate to RapidLength / RapidTime (IsRapid) or FeedLength / FeedTime, and to TotalLength / TotalTime. GetFeedRate (the mixed-mode
  body in -Module-.cs) = the move's mwCNCMove +0x30 (+48), 0 without one. For a rapid move that is the feed mcverify sends: FUN_180019400 keeps
  `RapidFeedrate(op, OMgetOpMachine(op))` per operation at +0x860; FUN_18002c360 / FUN_180025320 copy it to the sim object's +0x58 (the feed to +0x60),
  and FUN_1800398a0 sends a linear move with +0x58 when rapid, else +0x60 (the move struct's +0x38 "Feedrate", log text FUN_180035fc0).
  RapidFeedrate (mcmachinedef @1800ffaa0, decomp/mdef_lrapid.c l.195-262): no machine or no axis combination -> 300 in/min / 7500 mm/min; else the
  smallest CLinearAxisComponent::MaxFeedrate of LinAxComp(1..2) (lathe) or (1..3) (op_is_mill), from 1e30, an axis that is not there skipped; still
  1e30 -> 300 / 7500. Ours: `lathe_axis.c la_rapid_feedrate`, `cui_verify.c vf_rapid_feed` / `vf_moveinfo` (Rapid Time, Total Time, and a rapid
  move's Feed Rate row); the test parts' generic mill gives 12 500 mm/min. Left: a machine whose axis is stored as an archive (its UParams are not
  read) leaves the rows blank; the move geometry's length is ours (`vf_mlen`: arcs sampled).
